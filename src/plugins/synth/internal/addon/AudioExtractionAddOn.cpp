// SPDX-FileCopyrightText: Team OpenVPI
// SPDX-License-Identifier: LGPL-3.0-or-later

#include "AudioExtractionAddOn.h"

#include <algorithm>
#include <cmath>
#include <limits>
#include <memory>
#include <optional>
#include <utility>

#include <QDateTime>
#include <QDir>
#include <QFileDialog>
#include <QFileInfo>
#include <QList>
#include <QLoggingCategory>
#include <QMap>
#include <QQmlComponent>
#include <QQuickItem>
#include <QQuickWindow>
#include <QRegularExpression>
#include <QStandardPaths>
#include <QVariant>

#include <CoreApi/filelocker.h>
#include <CoreApi/runtimeinterface.h>

#include <QAKCore/actioncontext.h>

#include <SVSCraftCore/MusicTimeSignature.h>
#include <SVSCraftCore/MusicTimeline.h>
#include <SVSCraftCore/SVSCraftNamespace.h>
#include <SVSCraftQuick/MessageBox.h>

#include <dspxmodelORM/ClipSequence.h>
#include <dspxmodelORM/Model.h>
#include <dspxmodelORM/Track.h>
#include <dspxmodelORM/TrackList.h>
#include <dspxmodelSelectionModel/SelectionModel.h>

#include <uishell/DialogPositioner.h>

#include <coreplugin/ProjectWindowInterface.h>
#include <dspxproject/Document.h>
#include <dspxproject/ProjectDocumentContext.h>
#include <dspxproject/ProjectTimeline.h>
#include <transactional/TransactionController.h>

#include <audio/AudioClipAudioContext.h>
#include <audio/EmbeddedAudio.h>
#include <synth/AudioExtractionService.h>
#include <synth/AudioExtractionTypes.h>
#include <synth/SynthInterface.h>
#include <synth/TempoExtraction.h>
#include <synth/internal/TempoExtractionPreview.h>

namespace Synth::Internal {

    Q_STATIC_LOGGING_CATEGORY(lcAudioExtractionScenario, "diffscope.synth.extraction.scenario")

    namespace {

        QString safeName(QString name) {
            name.replace(QRegularExpression(QStringLiteral("[<>:\"/\\\\|?*\\x00-\\x1f]")), QStringLiteral("_"));
            name.remove(QRegularExpression(QStringLiteral("[ .]+$")));
            if (name.isEmpty())
                name = QStringLiteral("audio");
            static const QRegularExpression reserved(QStringLiteral("^(CON|PRN|AUX|NUL|COM[1-9]|LPT[1-9])(?:\\..*)?$"), QRegularExpression::CaseInsensitiveOption);
            if (reserved.match(name).hasMatch())
                name.prepend(u'_');
            return name;
        }

        QString fileKey(const QString &path) {
#ifdef Q_OS_WIN
            return path.toCaseFolded();
#else
            return path;
#endif
        }

    }

    struct AudioExtractionAddOn::Operation {
        Core::TransactionController::ScopedReadLock readLock;
        QPointer<DspxProject::Document> document;
        QPointer<dspx::AudioClip> source;
        QPointer<dspx::Track> track;
        AudioExtractionTask::Type type{};
        QString name;
        QString directory;
        dspx::AudioPathInfo sourcePath;
        AudioExtractionInput input;
        int position{};
        int clipStart{};
        int clipLength{};
        int length{};
        QMap<int, double> tempi;
        QMap<int, SVS::MusicTimeSignature> timeSignatures;
        qint64 fileSize{};
        QDateTime fileModified;
        QMap<QString, QPair<qint64, QDateTime>> overwriteFiles;
    };

    AudioExtractionAddOn::AudioExtractionAddOn(QObject *parent) : WindowInterfaceAddOn(parent) {
    }

    AudioExtractionAddOn::~AudioExtractionAddOn() {
        if (m_task)
            m_task->cancel();
        delete m_pendingDialog.data();
        delete m_dialog.data();
    }

    void AudioExtractionAddOn::initialize() {
        auto windowInterface = windowHandle()->cast<Core::ProjectWindowInterface>();
        windowInterface->addObject(this);
        QQmlComponent component(Core::RuntimeInterface::qmlEngine(), "DiffScope.Synth", "AudioExtractionActions");
        if (component.isError())
            qFatal() << component.errorString();
        auto actions = component.createWithInitialProperties({{QStringLiteral("addOn"), QVariant::fromValue(this)}});
        if (!actions)
            qFatal() << component.errorString();
        actions->setParent(this);
        actions->setProperty("context", QVariant::fromValue(windowInterface->actionContext()));
    }

    void AudioExtractionAddOn::extensionsInitialized() {
    }

    void AudioExtractionAddOn::extractNotes(dspx::AudioClip *clip) { open(clip, AudioExtractionTask::Notes); }
    void AudioExtractionAddOn::extractTempo(dspx::AudioClip *clip) { open(clip, AudioExtractionTask::Tempo); }
    void AudioExtractionAddOn::extractPitch(dspx::AudioClip *clip) { open(clip, AudioExtractionTask::Pitch); }
    void AudioExtractionAddOn::separateAudio(dspx::AudioClip *clip) { open(clip, AudioExtractionTask::Separation); }

    QString AudioExtractionAddOn::defaultOutputDirectory() const {
        const auto *windowInterface = windowHandle()->cast<Core::ProjectWindowInterface>();
        const auto *locker = windowInterface->projectDocumentContext()->fileLocker();
        const auto projectPath = locker ? locker->path() : QString();
        return normalizedPath(projectPath.isEmpty()
            ? QStandardPaths::writableLocation(QStandardPaths::DocumentsLocation)
            : QFileInfo(projectPath).absolutePath());
    }

    QString AudioExtractionAddOn::chooseDirectory(const QString &directory) {
        auto windowInterface = windowHandle()->cast<Core::ProjectWindowInterface>();
        const auto startDirectory = normalizedPath(directory);
        return normalizedPath(QFileDialog::getExistingDirectory(windowInterface->invisibleCentralWidget(), tr("Choose Separated Audio Directory"),
            startDirectory.isEmpty() ? defaultOutputDirectory() : startDirectory));
    }

    QString AudioExtractionAddOn::normalizedPath(const QString &path) const {
        if (path.isEmpty())
            return {};
        const QFileInfo info(QDir::fromNativeSeparators(path));
        const auto canonicalPath = info.canonicalFilePath();
        return QDir::toNativeSeparators(QDir::cleanPath(canonicalPath.isEmpty() ? info.absoluteFilePath() : canonicalPath));
    }

    void AudioExtractionAddOn::open(dspx::AudioClip *clip, AudioExtractionTask::Type type) {
        auto windowInterface = windowHandle()->cast<Core::ProjectWindowInterface>();
        auto window = qobject_cast<QQuickWindow *>(windowInterface->window());
        if (m_dialog || m_pendingDialog || !window || !clip || !clip->clipSequence() || clip->clipLength() <= 0)
            return;
        auto operation = std::make_unique<Operation>();
        operation->document = windowInterface->projectDocumentContext()->document();
        if (!operation->document)
            return;
        if (!operation->readLock.acquire(operation->document->transactionController())) {
            qCWarning(lcAudioExtractionScenario) << "Could not acquire a document read lock.";
            windowInterface->sendOperationConflictNotification();
            return;
        }
        const bool separation = type == AudioExtractionTask::Separation;
        auto outputMode = LinkToFile;
        if (separation && !clip->path().embeddedKey.isEmpty()) {
            const auto *audioContext = Audio::AudioClipAudioContext::of(clip);
            outputMode = audioContext && audioContext->embeddedLossless() ? EmbedLossless : EmbedLossy;
        }
        m_operation = std::move(operation);
        m_operation->source = clip;
        m_operation->type = type;
        m_task = new AudioExtractionTask(type, this);
        QQmlComponent component(Core::RuntimeInterface::qmlEngine(), "DiffScope.Synth", "AudioExtractionDialog");
        if (component.isError())
            qFatal() << component.errorString();
        m_dialog = component.createWithInitialProperties({
            {QStringLiteral("parent"), QVariant::fromValue(window->contentItem())},
            {QStringLiteral("addOn"), QVariant::fromValue(this)},
            {QStringLiteral("task"), QVariant::fromValue(m_task.data())},
            {QStringLiteral("separation"), separation},
            {QStringLiteral("directory"), separation ? defaultOutputDirectory() : QString()},
            {QStringLiteral("outputMode"), static_cast<int>(outputMode)},
        });
        if (!m_dialog)
            qFatal() << component.errorString();
        if (type == AudioExtractionTask::Tempo)
            m_dialog->setProperty("title", tr("Extract Tempo"));
        else if (type == AudioExtractionTask::Pitch)
            m_dialog->setProperty("title", tr("Extract Pitch"));
        m_task->setParent(m_dialog);
        UIShell::DialogPositioner::positionPopup(m_dialog, window);
        connect(m_task, &AudioExtractionTask::succeeded, this, &AudioExtractionAddOn::finish);
        connect(m_task, &AudioExtractionTask::changed, this, [this, task = m_task.data()] {
            if (m_operation && m_task == task && !task->busy() && !task->error().isEmpty())
                m_operation->readLock.release();
        });
        QMetaObject::invokeMethod(m_dialog, "open");
        m_task->refresh();
        qCDebug(lcAudioExtractionScenario) << "Entered pending state";
    }

    bool AudioExtractionAddOn::sourceAvailable() const {
        if (!m_operation || !m_operation->source || !m_operation->document)
            return false;
        auto windowInterface = windowHandle()->cast<Core::ProjectWindowInterface>();
        auto clip = m_operation->source.data();
        return windowInterface->projectDocumentContext()->document() == m_operation->document
            && clip->model() == m_operation->document->model() && clip->clipSequence()
            && m_operation->document->model()->tracks()->items().contains(clip->clipSequence()->track());
    }

    void AudioExtractionAddOn::start(int extractorIndex, int outputMode, const QString &directory, int outputTrackCount, const QList<int> &outputRoutes) {
        if (!m_task || m_task->busy() || m_task->refreshing())
            return;
        if (!sourceAvailable()) {
            showError(tr("The original audio clip is no longer available."));
            return;
        }
        m_dialog->setProperty("scenarioError", QString());
        auto &operation = *m_operation;
        if (!operation.readLock.acquire(operation.document->transactionController())) {
            qCWarning(lcAudioExtractionScenario) << "Could not acquire a document read lock.";
            windowHandle()->cast<Core::ProjectWindowInterface>()->sendOperationConflictNotification();
            return;
        }
        auto clip = operation.source.data();
        auto windowInterface = windowHandle()->cast<Core::ProjectWindowInterface>();
        QString inputError;
        const auto builtInput = AudioExtractionInput::fromAudioClip(windowInterface, clip, &inputError);
        if (!builtInput) {
            showError(inputError);
            return;
        }
        operation.overwriteFiles.clear();
        std::optional<Audio::EmbeddedAudio::Compression> compression;
        if (operation.type == AudioExtractionTask::Separation && outputMode != LinkToFile) {
            compression = outputMode == EmbedLossy ? Audio::EmbeddedAudio::Compression::Lossy : Audio::EmbeddedAudio::Compression::Lossless;
        } else if (operation.type == AudioExtractionTask::Separation) {
            const auto outputDirectory = normalizedPath(directory);
            m_dialog->setProperty("directory", outputDirectory);
            const QFileInfo directoryInfo(outputDirectory);
            if (!directoryInfo.isDir() || !directoryInfo.isWritable()) {
                showError(tr("Choose a writable directory for the separated audio."));
                return;
            }
            operation.directory = directoryInfo.absoluteFilePath();
            const auto prefix = safeName(clip->name()) + u'_';
            QStringList conflicts;
            const auto entries = QDir(operation.directory).entryInfoList(QDir::Files | QDir::Hidden | QDir::System | QDir::NoDotAndDotDot);
            for (const auto &entry : entries) {
                if (entry.fileName().startsWith(prefix, Qt::CaseInsensitive) && entry.suffix().compare(QStringLiteral("wav"), Qt::CaseInsensitive) == 0) {
                    conflicts.append(normalizedPath(entry.absoluteFilePath()));
                    operation.overwriteFiles.insert(fileKey(entry.absoluteFilePath()), {entry.size(), entry.lastModified()});
                }
            }
            if (!conflicts.isEmpty()) {
                const auto answer = SVS::MessageBox::warning(Core::RuntimeInterface::qmlEngine(), windowInterface->window(),
                    tr("Overwrite Separated Audio"),
                    tr("The following files may be replaced by the separated tracks. Overwrite matching files?\n%1").arg(conflicts.join(u'\n')),
                    SVS::SVSCraft::Yes | SVS::SVSCraft::Cancel, SVS::SVSCraft::Cancel);
                if (answer != SVS::SVSCraft::Yes)
                    return;
                if (!sourceAvailable()) {
                    showError(tr("The original audio clip is no longer available."));
                    return;
                }
            }
        }
        auto timeline = windowInterface->projectTimeline()->musicTimeline();
        operation.track = clip->clipSequence()->track();
        operation.name = clip->name();
        operation.position = clip->position();
        operation.clipStart = clip->clipStart();
        operation.clipLength = clip->clipLength();
        operation.length = clip->length();
        operation.sourcePath = clip->path();
        operation.tempi = timeline->tempi();
        operation.timeSignatures = timeline->timeSignatures();
        const QFileInfo sourceFileInfo(builtInput->filePath);
        operation.fileSize = sourceFileInfo.size();
        operation.fileModified = sourceFileInfo.lastModified();
        operation.input = *builtInput;
        if (operation.type == AudioExtractionTask::Tempo) {
            QString tempoError;
            if (!buildTempoExtractionInput(windowInterface, clip, {}, &tempoError)) {
                showError(tempoError);
                return;
            }
        }
        qCDebug(lcAudioExtractionScenario) << "Entered progressing state";
        m_task->start(extractorIndex, operation.input, outputTrackCount, outputRoutes, compression);
    }

    void AudioExtractionAddOn::showError(const QString &message) {
        if (m_dialog)
            m_dialog->setProperty("scenarioError", message);
    }

    bool AudioExtractionAddOn::sourceUnchanged() const {
        if (!sourceAvailable())
            return false;
        const auto &operation = *m_operation;
        const auto source = operation.source.data();
        const auto window = windowHandle()->cast<Core::ProjectWindowInterface>();
        const auto timeline = window->projectTimeline()->musicTimeline();
        const QFileInfo file(operation.input.filePath);
        return source->clipSequence()->track() == operation.track && source->position() == operation.position
            && source->clipStart() == operation.clipStart && source->clipLength() == operation.clipLength
            && source->length() == operation.length && source->path() == operation.sourcePath
            && timeline->tempi() == operation.tempi && timeline->timeSignatures() == operation.timeSignatures
            && file.isFile() && file.size() == operation.fileSize && file.lastModified() == operation.fileModified;
    }

    void AudioExtractionAddOn::applyTempo() {
        if (!m_tempoPreview || !m_tempoPreview->valid())
            return;
        m_tempoPreview->pause();
        if (!sourceUnchanged()) {
            if (m_operation)
                m_operation->readLock.release();
            showError(tr("The audio clip or project timeline changed. Extract the tempo again."));
            return;
        }
        auto &operation = *m_operation;
        auto *windowInterface = windowHandle()->cast<Core::ProjectWindowInterface>();
        if (!operation.readLock.acquire(operation.document->transactionController())) {
            qCWarning(lcAudioExtractionScenario) << "Could not acquire a document read lock.";
            windowInterface->sendOperationConflictNotification();
            return;
        }
        operation.readLock.release();
        const auto applyResult = applyTempoExtractionPlan(windowInterface, operation.source.data(), m_tempoPreview->plan());
        if (applyResult.status == AudioExtractionApplyResult::TransactionConflict) {
            windowInterface->sendOperationConflictNotification();
            return;
        }
        if (applyResult.status != AudioExtractionApplyResult::Applied && applyResult.status != AudioExtractionApplyResult::NoChange) {
            showError(applyResult.errorMessage);
            return;
        }
        qCDebug(lcAudioExtractionScenario) << "Entered completed state";
        QMetaObject::invokeMethod(m_dialog, "accept");
    }

    void AudioExtractionAddOn::finish() {
        if (!sourceAvailable()) {
            if (m_operation)
                m_operation->readLock.release();
            showError(tr("The original audio clip is no longer available."));
            return;
        }
        auto &operation = *m_operation;
        auto source = operation.source.data();
        auto windowInterface = windowHandle()->cast<Core::ProjectWindowInterface>();
        auto timeline = windowInterface->projectTimeline()->musicTimeline();
        if (source->clipSequence()->track() != operation.track || source->position() != operation.position
            || source->clipStart() != operation.clipStart || source->clipLength() != operation.clipLength
            || source->path() != operation.sourcePath || timeline->tempi() != operation.tempi) {
            operation.readLock.release();
            showError(tr("The original audio clip or project tempo changed during extraction. Try again."));
            return;
        }
        const auto &result = m_task->result();
        if (operation.type == AudioExtractionTask::Tempo) {
            if (!sourceUnchanged()) {
                operation.readLock.release();
                showError(tr("The audio clip or project timeline changed. Extract the tempo again."));
                return;
            }
            QString tempoError;
            const auto tempoInput = buildTempoExtractionInput(windowInterface, source, result.beats, &tempoError);
            if (!tempoInput) {
                operation.readLock.release();
                showError(tempoError);
                return;
            }
            m_tempoPreview = new TempoExtractionPreview(*tempoInput, operation.input, windowInterface, this);
            auto window = qobject_cast<QQuickWindow *>(windowInterface->window());
            QQmlComponent component(Core::RuntimeInterface::qmlEngine(), "DiffScope.Synth", "TempoExtractionPreviewDialog");
            if (component.isError())
                qFatal() << component.errorString();
            auto dialog = component.createWithInitialProperties({
                {QStringLiteral("parent"), QVariant::fromValue(window->contentItem())},
                {QStringLiteral("addOn"), QVariant::fromValue(this)},
                {QStringLiteral("preview"), QVariant::fromValue(m_tempoPreview.data())},
            });
            if (!dialog)
                qFatal() << component.errorString();
            m_pendingDialog = dialog;
            m_tempoPreview->setParent(dialog);
            UIShell::DialogPositioner::positionPopup(dialog, window);
            QMetaObject::invokeMethod(m_dialog, "accept");
            return;
        }
        qCDebug(lcAudioExtractionScenario) << "Entered committing state";
        dspx::Clip *firstClip = nullptr;
        const bool committed = result.embeddedStems.isEmpty()
            ? commitExtractedTracks(result, firstClip)
            : commitEmbeddedSeparation(result, firstClip);
        if (!committed)
            return;
        if (firstClip)
            operation.document->selectionModel()->select(firstClip, dspx::SelectionModel::Select | dspx::SelectionModel::SetCurrentItem | dspx::SelectionModel::ClearPreviousSelection);
        qCDebug(lcAudioExtractionScenario) << "Entered completed state";
        QMetaObject::invokeMethod(m_dialog, "accept");
    }

    bool AudioExtractionAddOn::commitExtractedTracks(const AudioExtractionResult &result, dspx::Clip *&firstClip) {
        auto &operation = *m_operation;
        auto *windowInterface = windowHandle()->cast<Core::ProjectWindowInterface>();
        auto *service = SynthInterface::instance()->audioExtractionService();
        operation.readLock.release();

        AudioExtractionApplyResult applyResult;
        if (operation.type == AudioExtractionTask::Notes) {
            applyResult = service->applyExtractedNotes(windowInterface, operation.source.data(), result);
        } else if (operation.type == AudioExtractionTask::Pitch) {
            applyResult = service->applyExtractedPitch(windowInterface, operation.source.data(), result);
        } else {
            SeparatedTrackApplyOptions options;
            options.outputMode = SeparatedTrackApplyOptions::LinkToFile;
            options.directory = operation.directory;
            options.approvedOverwrites = operation.overwriteFiles;
            applyResult = service->applySeparatedAudio(windowInterface, operation.source.data(), result, options);
        }

        if (applyResult.status == AudioExtractionApplyResult::TransactionConflict) {
            windowInterface->sendOperationConflictNotification();
            return false;
        }
        if (applyResult.status != AudioExtractionApplyResult::Applied) {
            showError(applyResult.errorMessage);
            return false;
        }
        if (!applyResult.outputs.isEmpty())
            firstClip = applyResult.outputs.first().clip.data();
        return true;
    }

    bool AudioExtractionAddOn::commitEmbeddedSeparation(const AudioExtractionResult &result, dspx::Clip *&firstClip) {
        using EmbeddedAudio = Audio::EmbeddedAudio;

        const auto window = QPointer(windowHandle()->cast<Core::ProjectWindowInterface>());
        const auto store = QPointer(EmbeddedAudio::of(window->projectDocumentContext()));
        QList<EmbeddedAudio::Conflict> conflicts;
        for (const auto &audio : result.embeddedStems)
            conflicts.append(store->conflict(audio));
        const bool downgrade = std::ranges::any_of(conflicts, [](const auto &conflict) {
            return conflict.action == EmbeddedAudio::Conflict::Downgrade;
        });
        if (downgrade) {
            const auto guard = QPointer(this);
            const auto task = m_task;
            const auto answer = SVS::MessageBox::warning(Core::RuntimeInterface::qmlEngine(), window->window(),
                tr("Replace Lossless Audio"),
                tr("Some separated audio matches lossless audio in this project. Replace the lossless copies with lossy copies for all clips that use them?"),
                SVS::SVSCraft::Yes | SVS::SVSCraft::Cancel, SVS::SVSCraft::Cancel);
            if (!guard || !task || m_task != task)
                return false;
            if (answer != SVS::SVSCraft::Yes || !window || !store || !sourceAvailable()) {
                m_operation->readLock.release();
                return false;
            }
        }

        m_operation->readLock.release();
        SeparatedTrackApplyOptions options;
        options.outputMode = SeparatedTrackApplyOptions::Embed;
        options.allowDowngrade = downgrade;
        const auto applyResult = SynthInterface::instance()->audioExtractionService()->applySeparatedAudio(
            window.data(), m_operation->source.data(), result, options);
        if (applyResult.status == AudioExtractionApplyResult::TransactionConflict) {
            window->sendOperationConflictNotification();
            return false;
        }
        if (applyResult.status != AudioExtractionApplyResult::Applied) {
            showError(applyResult.errorMessage.isEmpty() ? tr("Could not commit the extracted tracks.") : applyResult.errorMessage);
            return false;
        }
        if (!applyResult.outputs.isEmpty())
            firstClip = applyResult.outputs.first().clip.data();
        return true;
    }

    void AudioExtractionAddOn::closeDialog() {
        if (m_pendingDialog) {
            if (m_task) {
                m_task->cancel();
                m_task = nullptr;
            }
            m_dialog->deleteLater();
            m_dialog = m_pendingDialog;
            m_pendingDialog = nullptr;
            QMetaObject::invokeMethod(m_dialog, "open", Qt::QueuedConnection);
            qCDebug(lcAudioExtractionScenario) << "Entered previewing state";
            return;
        }
        if (m_tempoPreview) {
            m_tempoPreview->pause();
            m_tempoPreview = nullptr;
        }
        if (m_task) {
            m_task->cancel();
            if (!m_dialog)
                m_task->deleteLater();
            m_task = nullptr;
        }
        if (m_dialog) {
            m_dialog->deleteLater();
            m_dialog = nullptr;
        }
        m_operation.reset();
        qCDebug(lcAudioExtractionScenario) << "Entered idle state";
    }

}

#include "moc_AudioExtractionAddOn.cpp"
