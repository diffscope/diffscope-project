// SPDX-FileCopyrightText: Team OpenVPI
// SPDX-License-Identifier: LGPL-3.0-or-later

#include "SynthesisProjectAddOn.h"
#include "SynthesisProjectAddOn_p.h"

#include <algorithm>
#include <exception>
#include <limits>
#include <memory>
#include <optional>
#include <ranges>
#include <utility>

#include <QEventLoop>
#include <QFileInfo>
#include <QFutureWatcher>
#include <QJsonArray>
#include <QJsonObject>
#include <QLoggingCategory>
#include <QMetaObject>
#include <QMutex>
#include <QPointer>
#include <QPromise>
#include <QQmlComponent>
#include <QQuickItem>
#include <QQuickWindow>
#include <QRegularExpression>
#include <QSet>
#include <QStringList>
#include <QThread>
#include <QTimer>
#include <QVariant>
#include <QVariantMap>

#include <CoreApi/runtimeinterface.h>

#include <QAKCore/actionregistry.h>
#include <QAKCore/actioncontext.h>

#include <SVSCraftGui/DesktopServices.h>
#include <SVSCraftQuick/MessageBox.h>

#include <TalcsCore/MixerAudioSource.h>
#include <TalcsCore/FutureAudioSourceClipSeries.h>

#include <uishell/DialogPositioner.h>

#include <dspxproject/Document.h>
#include <dspxproject/DocumentProblemManager.h>
#include <dspxproject/EditSourcesScenario.h>
#include <dspxproject/ProjectDocumentContext.h>
#include <dspxproject/ProjectTimeline.h>
#include <dspxproject/SourcesSelection.h>
#include <coreplugin/CoreInterface.h>
#include <coreplugin/ProjectWindowInterface.h>
#include <coreplugin/SourcesPickerModel.h>

#include <audio/AudioExporter.h>
#include <audio/GlobalAudioContext.h>
#include <audio/ProjectAudioContext.h>
#include <dini/engine.h>
#include <dspxmodelCore/Document.h>
#include <dspxmodelORM/Clip.h>
#include <dspxmodelORM/ClipSequence.h>
#include <dspxmodelORM/Model.h>
#include <dspxmodelORM/Note.h>
#include <dspxmodelORM/NoteSequence.h>
#include <dspxmodelORM/Parameter.h>
#include <dspxmodelORM/ParameterMap.h>
#include <dspxmodelORM/SingingClip.h>
#include <dspxmodelORM/Track.h>
#include <dspxmodelORM/TrackList.h>
#include <dspxmodelPiece/ClipChange.h>
#include <dspxmodelPiece/ClipWatcher.h>
#include <dspxmodelPiece/Piece.h>
#include <dspxmodelPiece/PieceDivider.h>
#include <dspxmodelSelectionModel/ClipSelectionModel.h>
#include <dspxmodelSelectionModel/NoteSelectionModel.h>
#include <dspxmodelSelectionModel/SelectionModel.h>
#include <synth/ProjectSynthesisContext.h>
#include <synth/SynthInterface.h>
#include <synth/SynthesisPiece.h>
#include <synth/SynthesisTask.h>
#include <synth/SynthesisTaskManager.h>
#include <synth/internal/OtherSingersScenario.h>
#include <synth/internal/SynthService.h>
#include <synth/internal/SynthesisAudioController.h>
#include <synth/internal/SynthesisDocumentWriter.h>
#include <synth/internal/SynthesisProjectInput.h>
#include <synth/private/ProjectSynthesisContext_p.h>
#include <synth/private/SynthesisPiece_p.h>
#include <transactional/TransactionController.h>

namespace Synth::Internal {

    Q_STATIC_LOGGING_CATEGORY(lcSynthesisScheduler, "diffscope.synth.scheduler")

    using namespace ProjectInput;

    namespace {

        const auto synthesisFailureType = QStringLiteral("org.diffscope.synth.failure");
        const auto editSingersKey = QStringLiteral("editSingers");
        const QVariant editSingersProblemData = QVariantMap{{editSingersKey, true}};

        QList<qsizetype> dsspErrorNoteIndexes(const QJsonValue &payload) {
            const auto problem = payload.toObject();
            const auto type = problem.value(QStringLiteral("type")).toString();
            QList<qsizetype> indexes;
            if (type == QStringLiteral("urn:dssp:error:validation")) {
                static const QRegularExpression notePointer(QStringLiteral(R"(^/input/notes/([0-9]+)(?:/|$))"));
                for (const auto &issue : problem.value(QStringLiteral("errors")).toArray()) {
                    const auto match = notePointer.match(issue.toObject().value(QStringLiteral("pointer")).toString());
                    bool ok = false;
                    const auto index = match.capturedView(1).toLongLong(&ok);
                    if (ok && index <= std::numeric_limits<qsizetype>::max())
                        indexes.append(static_cast<qsizetype>(index));
                }
            } else if (type == QStringLiteral("urn:dssp:error:invalid-input")) {
                static const QRegularExpression noteDetail(QStringLiteral(
                    R"(^(?:Note|音符|延音音符) ([0-9]+)(?: |$))"));
                const auto match = noteDetail.match(problem.value(QStringLiteral("detail")).toString());
                bool ok = false;
                const auto index = match.capturedView(1).toLongLong(&ok);
                if (ok && index <= std::numeric_limits<qsizetype>::max())
                    indexes.append(static_cast<qsizetype>(index));
            }
            return indexes;
        }

        void synchronizePieceTask(SynthesisPiece *piece, const SynthesisTask *task) {
            auto d = SynthesisPiecePrivate::get(piece);
            d->state = SynthesisPiece::Queued;
            d->progress = task && task->isActive() ? task->progress() : 0;
            if (!task)
                return;
            if (task->state() == SynthesisTask::AwaitingResponse) {
                d->state = SynthesisPiece::AwaitingResponse;
            } else if (task->state() == SynthesisTask::StreamingQueued) {
                d->state = SynthesisPiece::StreamingQueued;
            } else if (task->state() == SynthesisTask::Synthesizing) {
                d->state = SynthesisPiece::Synthesizing;
            }
        }

    }

    class SynthesisExportListener : public Audio::AudioExporterListener {
    public:
        static SynthesisExportListener &instance() {
            static SynthesisExportListener listener;
            return listener;
        }

        void attach(Core::ProjectWindowInterface *window, SynthesisProjectAddOn *addOn) {
            QMutexLocker locker(&m_mutex);
            m_addOns.insert(window, addOn);
        }

        void detach(Core::ProjectWindowInterface *window, SynthesisProjectAddOn *addOn) {
            QMutexLocker locker(&m_mutex);
            if (m_addOns.value(window) == addOn) {
                m_addOns.remove(window);
            }
        }

        bool prepareCallback(Audio::AudioExporter *exporter) override {
            return waitForSynthesis(exporter);
        }

        bool willStartCallback(Audio::AudioExporter *exporter) override {
            QString errorMessage;
            if (!refreshAudioRanges(exporter, exporter->config().formatSampleRate(), &errorMessage)) {
                exporter->cancel(
                    true,
                    errorMessage.isEmpty()
                        ? Synth::Internal::SynthesisProjectAddOn::tr("Synthesized audio could not be prepared for the export sample rate")
                        : errorMessage
                );
                return false;
            }
            return true;
        }

        void willFinishCallback(Audio::AudioExporter *exporter) override {
            const auto projectAudioContext = exporter
                                                 ? Audio::ProjectAudioContext::of(exporter->windowHandle())
                                                 : nullptr;
            const auto sampleRate = projectAudioContext
                                        ? projectAudioContext->preMixer()->sampleRate()
                                        : 0.0;
            refreshAudioRanges(exporter, sampleRate);
        }

    private:
        SynthesisExportListener() {
            Audio::AudioExporter::registerListener(this);
        }

        QPointer<SynthesisProjectAddOn> addOnFor(Audio::AudioExporter *exporter) {
            QMutexLocker locker(&m_mutex);
            return m_addOns.value(exporter ? exporter->windowHandle() : nullptr);
        }

        bool refreshAudioRanges(Audio::AudioExporter *exporter, double sampleRate, QString *errorMessage = nullptr) {
            const auto addOn = addOnFor(exporter);
            if (!addOn || qFuzzyIsNull(sampleRate)) {
                return true;
            }
            bool succeeded{};
            const auto refresh = [addOn, sampleRate, errorMessage, &succeeded] {
                if (addOn) {
                    succeeded = addOn->refreshAudioRanges(sampleRate, errorMessage);
                }
            };
            if (QThread::currentThread() == addOn->thread()) {
                refresh();
            } else if (!QMetaObject::invokeMethod(addOn, refresh, Qt::BlockingQueuedConnection)) {
                if (errorMessage) {
                    *errorMessage = Synth::Internal::SynthesisProjectAddOn::tr("Synthesized audio positions could not be updated before export");
                }
                return false;
            }
            return succeeded;
        }

        bool waitForSynthesis(Audio::AudioExporter *exporter) {
            const auto addOn = addOnFor(exporter);
            if (!addOn) {
                return true;
            }
            bool accepted{};
            QString errorMessage;
            const auto wait = [addOn, exporter, &accepted, &errorMessage] {
                if (addOn) {
                    accepted = addOn->waitForAudioSynthesis(exporter, &errorMessage);
                }
            };
            if (QThread::currentThread() == addOn->thread()) {
                wait();
            } else if (!QMetaObject::invokeMethod(addOn, wait, Qt::BlockingQueuedConnection)) {
                errorMessage = Synth::Internal::SynthesisProjectAddOn::tr("The synthesis state could not be checked before audio export");
                accepted = false;
            }
            if (!accepted && exporter && (!errorMessage.isEmpty() || !addOn)) {
                exporter->cancel(true, errorMessage.isEmpty() ? Synth::Internal::SynthesisProjectAddOn::tr("Audio synthesis did not complete successfully") : errorMessage);
            }
            return accepted;
        }

        QMutex m_mutex;
        QHash<Core::ProjectWindowInterface *, QPointer<SynthesisProjectAddOn>> m_addOns;
    };

    class SynthesisRenderPreparationProvider : public Audio::RenderPreparationProvider {
    public:
        explicit SynthesisRenderPreparationProvider(SynthesisProjectAddOn *addOn)
            : RenderPreparationProvider(addOn), m_addOn(addOn) {
        }

        QFuture<Audio::RenderPreparationResult> prepare(const Audio::ProjectAudioRenderConfig &) override {
            struct Work {
                QPromise<Audio::RenderPreparationResult> promise;
                QSet<dspx::Handle> requestedClips;
                bool scheduled = false;
                bool finished = false;
            };
            auto work = std::make_shared<Work>();
            auto *observer = new QObject(this);
            auto *watcher = new QFutureWatcher<Audio::RenderPreparationResult>(observer);
            work->promise.start();
            const auto future = work->promise.future();
            const auto finish = [observer, work](Audio::RenderPreparationResult result) {
                if (work->finished)
                    return;
                work->finished = true;
                work->promise.addResult(std::move(result));
                work->promise.finish();
                observer->deleteLater();
            };
            const auto schedule = [this, observer, work, finish] {
                if (work->scheduled || work->finished)
                    return;
                work->scheduled = true;
                QTimer::singleShot(0, observer, [this, work, finish] {
                    if (work->finished)
                        return;
                    work->scheduled = false;
                    if (work->promise.isCanceled()) {
                        finish({Audio::RenderPreparationResult::Cancelled});
                        return;
                    }
                    if (m_addOn->m_closing) {
                        finish({Audio::RenderPreparationResult::Cancelled});
                        return;
                    }
                    if (m_addOn->documentTransactionActive())
                        return;
                    m_addOn->processPendingWork();
                    if (m_addOn->documentTransactionActive())
                        return;
                    m_addOn->synchronizeDocument();
                    auto readiness = SynthesisProjectAddOn::AudioReadiness::Pending;
                    qsizetype previouslyRequested = 0;
                    do {
                        previouslyRequested = work->requestedClips.size();
                        readiness = m_addOn->audioReadiness(&work->requestedClips, nullptr);
                        if (readiness == SynthesisProjectAddOn::AudioReadiness::Pending &&
                            previouslyRequested != work->requestedClips.size())
                            m_addOn->processPendingWork();
                    } while (readiness == SynthesisProjectAddOn::AudioReadiness::Pending &&
                             previouslyRequested != work->requestedClips.size());
                    switch (readiness) {
                        case SynthesisProjectAddOn::AudioReadiness::Ready:
                            finish({});
                            break;
                        case SynthesisProjectAddOn::AudioReadiness::Failed:
                            finish({Audio::RenderPreparationResult::Failed,
                                    SynthesisProjectAddOn::tr("Audio synthesis did not complete successfully")});
                            break;
                        case SynthesisProjectAddOn::AudioReadiness::Pending:
                            break;
                    }
                });
            };
            connect(m_addOn->m_context, &ProjectSynthesisContext::pieceChanged, observer, schedule);
            connect(m_addOn->m_context, &ProjectSynthesisContext::piecesChanged, observer, schedule);
            connect(m_addOn->m_taskManager, &SynthesisTaskManager::taskChanged, observer, schedule);
            if (auto *controller = m_addOn->m_transactionController.data())
                connect(controller, &Core::TransactionController::accessStateChanged, observer, schedule);
            connect(watcher, &QFutureWatcher<Audio::RenderPreparationResult>::canceled, observer, [finish] {
                finish({Audio::RenderPreparationResult::Cancelled});
            });
            watcher->setFuture(future);
            schedule();
            return future;
        }

        bool isReady(const Audio::ProjectAudioRenderConfig &) const override {
            return m_addOn->audioReadiness(nullptr, nullptr) == SynthesisProjectAddOn::AudioReadiness::Ready;
        }

    private:
        SynthesisProjectAddOn *m_addOn;
    };

    SynthesisProjectAddOn::SynthesisProjectAddOn(QObject *parent)
        : Core::WindowInterfaceAddOn(parent) {
    }

    SynthesisProjectAddOn::~SynthesisProjectAddOn() {
        m_closing = true;
        m_subscription.disconnect();
        auto window = windowHandle() ? windowHandle()->cast<Core::ProjectWindowInterface>() : nullptr;
        SynthesisExportListener::instance().detach(window, this);
        if (m_context) {
            ProjectSynthesisContextPrivate::get(m_context)->controller = nullptr;
        }
        cancelAll();
        const auto clips = m_clips.keys();
        for (auto clip : clips) {
            removeClip(clip);
        }
        qDeleteAll(m_retiredClips);
        qDeleteAll(m_taskWritebacks);
        qDeleteAll(m_pendingManualRequests);
    }

    void SynthesisProjectAddOn::initialize() {
        auto window = windowHandle()->cast<Core::ProjectWindowInterface>();
        m_taskManager = SynthInterface::instance()->taskManager();
        m_audioController = new SynthesisAudioController(this);
        connect(m_audioController, &SynthesisAudioController::statusChanged, this, [this](SynthesisPiece *piece) {
            if (!piece) {
                return;
            }
            Q_EMIT m_context->pieceChanged(piece);
            if (!m_audioController->isLoaded(piece)) {
                return;
            }
            queueFinalizer([this, piece = QPointer<SynthesisPiece>(piece)] {
                if (!piece || !m_audioController->isLoaded(piece)) {
                    return;
                }
                auto d = SynthesisPiecePrivate::get(piece);
                d->state = SynthesisPiece::Ready;
                d->errorMessage.clear();
                publishPieceState(piece);
                updateCounts();
            });
        });
        m_context = new ProjectSynthesisContext(window, this);
        ProjectSynthesisContextPrivate::get(m_context)->controller = this;
        window->addObject(m_context);
        auto document = window->projectDocumentContext()->document();
        m_transactionController = document->transactionController();
        m_problemManager = document->problemManager();
        m_problemManager->registerAction(
            this, synthesisFailureType, tr("View Diagnostics"),
            [](const DspxProject::DocumentProblem &problem) {
                return SVS::DesktopServices::reveal(problem.info.data.toString());
            },
            [](const DspxProject::DocumentProblem &problem) {
                return QFileInfo(problem.info.data.toString()).isFile();
            });
        connect(document->model(), &dspx::Model::globalCentShiftChanged, this, [this] {
            if (!m_internalCommit) {
                m_globalCentShiftPending = true;
            }
        });
        if (m_transactionController) {
            connect(m_transactionController.data(), &Core::TransactionController::accessStateChanged, this, [this] {
                if (!m_processingPendingWork && !m_transactionController->hasReadLocks() && m_transactionController->canAcquireReadLock() &&
                    (m_commitPending || !m_pendingTaskWritebacks.isEmpty())) {
                    schedulePendingWork();
                }
            });
            connect(m_transactionController.data(), &Core::TransactionController::transactionActiveChanged, this, [this](bool active) {
                if (!active)
                    schedulePendingWork();
            });
            connect(m_transactionController.data(), &Core::TransactionController::transactionAborted, this, [this] {
                // Rollback restores the values tracked by the clip observers.
                m_globalCentShiftPending = false;
            });
        }
        if (auto service = SynthService::instance()) {
            connect(service, &SynthService::retryFailedTasksRequested, this, [this] {
                m_retryFailedPiecesPending = true;
                schedulePendingWork();
            });
            connect(service, &SynthService::managedArchitecturesChanged, this, [this] {
                m_architectureSyncPending = true;
                schedulePendingWork();
            });
        }
        SynthesisExportListener::instance().attach(window, this);

        QQmlComponent actions(Core::RuntimeInterface::qmlEngine(), QStringLiteral("DiffScope.Synth"), QStringLiteral("SynthesisProjectActions"), this);
        if (actions.isError())
            qFatal() << actions.errorString();
        auto actionObject = actions.createWithInitialProperties({
            {QStringLiteral("addOn"), QVariant::fromValue(this)},
        });
        if (!actionObject)
            qFatal() << actions.errorString();
        actionObject->setParent(this);
        actionObject->setProperty("context", QVariant::fromValue(window->actionContext()));

        auto engine = document->model()->document()->engine();
        m_subscription = engine->subscribe([this](const dini::EngineEvent &event) {
            if (event.kind != dini::EventKind::AfterCommit || m_internalCommit) {
                return;
            }
            m_commitPending = true;
            schedulePendingWork();
        });
        connect(window->projectTimeline(), &DspxProject::ProjectTimeline::positionChanged, this, &SynthesisProjectAddOn::updatePriorities);
        if (auto audioContext = Audio::ProjectAudioContext::of(window)) {
            m_audioController->registerRenderPreparationProvider(audioContext, new SynthesisRenderPreparationProvider(this));
            connect(audioContext, &Audio::ProjectAudioContext::sampleRateChanged,
                    this, [this](double sampleRate) { refreshAudioRanges(sampleRate); });
            connect(audioContext, &Audio::ProjectAudioContext::pendingSourcePolicyChanged, this, [this](Audio::ProjectAudioContext::PendingSourcePolicy policy) {
                const auto mode = policy == Audio::ProjectAudioContext::PendingSourcePolicy::BufferTransport
                    ? talcs::FutureAudioSourceClipSeries::Notify
                    : talcs::FutureAudioSourceClipSeries::Skip;
                for (auto *runtime : m_clips) {
                    if (runtime && runtime->audioSeries)
                        runtime->audioSeries->setReadMode(mode);
                }
            });
            connect(audioContext, &Audio::ProjectAudioContext::statusChanged, this, &SynthesisProjectAddOn::updatePriorities);
            connect(audioContext, &Audio::ProjectAudioContext::playbackSuppressedClipChanged, this, [this](dspx::SingingClip *clip) {
                for (auto runtime : m_clips) {
                    if (runtime && !m_audioController->setPlaybackEnabled(runtime->audioTrackContext, runtime->audioSeries, !clip || runtime->clip != clip))
                        qCCritical(lcSynthesisScheduler) << "Synthesized audio could not be restored to the track.";
                }
            });
        }
        synchronizeDocument();
        QTimer::singleShot(0, this, [this] {
            resynthesizeProject(SynthesisTaskType::Pronunciation, {});
        });
    }

    void SynthesisProjectAddOn::extensionsInitialized() {
        auto *window = windowHandle()->cast<Core::ProjectWindowInterface>();
        const auto action = Core::CoreInterface::actionRegistry()->actionInfo(QStringLiteral("org.diffscope.core.edit.editSingers"));
        m_problemManager->registerAction(
            this, synthesisFailureType, action->text().toString(),
            [this, window](const DspxProject::DocumentProblem &problem) {
                return QMetaObject::invokeMethod(this, [this, window, id = problem.id] {
                    if (!m_problemManager)
                        return;
                    const auto current = m_problemManager->problem(id);
                    if (!current || !current->info.data.toMap().value(editSingersKey).toBool())
                        return;
                    auto *clip = qobject_cast<dspx::SingingClip *>(current->info.entity.data());
                    if (!clip)
                        return;
                    Core::SourcesPickerModel picker;
                    picker.fromSources(clip->sources());
                    window->editSourcesScenario()->editSources(qobject_cast<QQuickWindow *>(window->window()), picker.sourcesSelection(), {clip});
                }, Qt::QueuedConnection);
            },
            [this](const DspxProject::DocumentProblem &problem) {
                return problem.info.data.toMap().value(editSingersKey).toBool() && m_transactionController &&
                       m_transactionController->canBeginTransaction() && m_transactionController->canAcquireReadLock();
            });
    }

    bool SynthesisProjectAddOn::delayedInitialize() {
        return Core::WindowInterfaceAddOn::delayedInitialize();
    }

    ProjectSynthesisContext *SynthesisProjectAddOn::synthesisContext() const {
        return m_context;
    }

    QList<SynthesisPiece *> SynthesisProjectAddOn::pieces() const {
        QList<SynthesisPiece *> result;
        for (auto runtime : m_clips) {
            if (!runtime || !runtime->clip) {
                continue;
            }
            for (auto piece : runtime->pieces) {
                if (piece && piece->singingClip()) {
                    result.append(piece);
                }
            }
        }
        std::sort(result.begin(), result.end(), [](SynthesisPiece *left, SynthesisPiece *right) {
            const auto leftClip = left ? left->singingClip() : nullptr;
            const auto rightClip = right ? right->singingClip() : nullptr;
            if (!leftClip || !rightClip) {
                return leftClip != nullptr;
            }
            const double leftStart = leftClip->start() + left->position();
            const double rightStart = rightClip->start() + right->position();
            return leftStart < rightStart;
        });
        return result;
    }

    QList<SynthesisPiece *> SynthesisProjectAddOn::piecesForClip(dspx::SingingClip *clip) const {
        const auto runtime = runtimeForClip(clip);
        if (!runtime || !runtime->divider)
            return {};
        QList<SynthesisPiece *> result;
        for (auto piece : runtime->divider->pieces()) {
            auto synthesisPiece = runtime->pieces.value(piece);
            if (synthesisPiece && synthesisPiece->singingClip())
                result.append(synthesisPiece);
        }
        return result;
    }

    QList<SynthesisPiece *> SynthesisProjectAddOn::piecesInRange(dspx::SingingClip *clip, double position, double length) const {
        const auto runtime = runtimeForClip(clip);
        if (!runtime || !runtime->divider)
            return {};
        QList<SynthesisPiece *> result;
        for (auto piece : runtime->divider->slice(position, length)) {
            auto synthesisPiece = runtime->pieces.value(piece);
            if (synthesisPiece && synthesisPiece->singingClip())
                result.append(synthesisPiece);
        }
        return result;
    }

    int SynthesisProjectAddOn::synthesizingPieceCount() const {
        return static_cast<int>(std::ranges::count_if(pieces(), [](SynthesisPiece *piece) {
            return piece->state() == SynthesisPiece::AwaitingResponse ||
                   piece->state() == SynthesisPiece::Synthesizing;
        }));
    }

    int SynthesisProjectAddOn::queuedPieceCount() const {
        return static_cast<int>(std::ranges::count_if(pieces(), [](SynthesisPiece *piece) {
            return piece->state() == SynthesisPiece::Queued ||
                   piece->state() == SynthesisPiece::StreamingQueued;
        }));
    }

    QList<dspx::SingingClip *> SynthesisProjectAddOn::synchronizeDocument() {
        if (documentTransactionActive()) {
            m_documentSyncPending = true;
            schedulePendingWork();
            return {};
        }
        auto window = windowHandle()->cast<Core::ProjectWindowInterface>();
        auto model = window->projectDocumentContext()->document()->model();
        QSet<dspx::Handle> live;
        QList<dspx::SingingClip *> added;
        for (auto track : model->tracks()->items()) {
            for (auto clip : track->clips()->asRange()) {
                if (clip->kind() == dspx::Clip::Singing) {
                    auto singing = static_cast<dspx::SingingClip *>(clip);
                    if (!isManagedClip(singing))
                        continue;
                    const auto handle = singing->handle();
                    live.insert(handle);
                    if (auto runtime = m_clips.value(handle)) {
                        if (runtime->clip != singing)
                            rebindClip(runtime, singing);
                    } else {
                        addClip(singing);
                        added.append(singing);
                    }
                }
            }
        }
        for (const auto handle : m_clips.keys()) {
            if (!live.contains(handle))
                removeClip(handle);
        }
        return added;
    }

    SynthesisProjectAddOn::ClipRuntime *SynthesisProjectAddOn::runtimeForClip(dspx::SingingClip *clip) const {
        if (!clip)
            return nullptr;
        auto runtime = m_clips.value(clip->handle());
        return runtime && runtime->clip == clip ? runtime : nullptr;
    }

    SynthesisProjectAddOn::ClipRuntime *SynthesisProjectAddOn::runtimeForPiece(SynthesisPiece *piece) const {
        if (!piece)
            return nullptr;
        for (auto runtime : m_clips) {
            if (runtime && runtime->pieces.values().contains(piece))
                return runtime;
        }
        return nullptr;
    }

    void SynthesisProjectAddOn::addClip(dspx::SingingClip *clip) {
        if (!clip || m_clips.contains(clip->handle())) {
            return;
        }
        auto runtime = new ClipRuntime;
        runtime->clipHandle = clip->handle();
        runtime->clip = clip;
        runtime->divider = new dspx::PieceDivider(this);
        runtime->watcher = new dspx::ClipWatcher(this);
        configureDivider(runtime->divider);
        runtime->divider->setSingingClip(clip);
        runtime->watcher->setSingingClip(clip);
        runtime->divider->update();
        runtime->synthesisContextSnapshot = buildSynthesisContext(clip);
        runtime->defaultLanguageSnapshot = clip->defaultLanguage();
        m_clips.insert(runtime->clipHandle, runtime);
        watchClipLifetime(runtime);
        synchronizePieces(runtime);
    }

    void SynthesisProjectAddOn::rebindClip(ClipRuntime *runtime, dspx::SingingClip *clip) {
        if (!runtime || !clip || runtime->clipHandle != clip->handle() || runtime->clip == clip)
            return;
        runtime->clip = clip;
        runtime->rebound = true;
        for (auto piece : runtime->pieces) {
            if (piece)
                SynthesisPiecePrivate::get(piece)->clip = clip;
        }
        configureDivider(runtime->divider);
        runtime->divider->setSingingClip(clip);
        runtime->watcher->setSingingClip(clip);
        runtime->divider->update();
        synchronizePieces(runtime);
        for (auto piece : runtime->pieces) {
            m_audioController->rebindClip(clip, piece);
        }
        watchClipLifetime(runtime);
    }

    void SynthesisProjectAddOn::watchClipLifetime(ClipRuntime *runtime) {
        if (!runtime || !runtime->clip)
            return;
        auto watchedClip = runtime->clip.data();
        connect(watchedClip, &QObject::destroyed, this, [this, runtime, watchedClip] {
            if (m_clips.value(runtime->clipHandle) != runtime)
                return;
            if (runtime->clip && runtime->clip != watchedClip)
                return;
            runtime->clip = nullptr;
            for (auto writeback : std::as_const(m_taskWritebacks)) {
                if (writeback->clipHandle == runtime->clipHandle)
                    discardTaskWriteback(writeback);
            }
            m_documentSyncPending = true;
            schedulePendingWork();
        });
    }

    void SynthesisProjectAddOn::removeClip(dspx::Handle clipHandle) {
        auto runtime = m_clips.take(clipHandle);
        if (!runtime)
            return;
        runtime->clip = nullptr;
        for (auto writeback : std::as_const(m_taskWritebacks)) {
            if (writeback->clipHandle == clipHandle)
                discardTaskWriteback(writeback);
        }
        for (auto piece : runtime->pieces) {
            if (!piece) {
                continue;
            }
            auto d = SynthesisPiecePrivate::get(piece);
            d->clip = nullptr;
            ++d->revision;
            if (auto task = m_pieceTasks.value(piece); task && task->isQueued()) {
                discardTaskWritebacks(task);
                m_taskManager->cancel(task);
            }
            m_pieceTasks.remove(piece);
            removeAudio(piece);
            if (m_problemManager)
                m_problemManager->replaceProblems(piece, {});
            piece->deleteLater();
        }
        runtime->pieces.clear();
        detachAudioSeries(runtime);
        delete runtime->divider;
        delete runtime->watcher;
        runtime->divider = nullptr;
        runtime->watcher = nullptr;
        m_retiredClips.append(runtime);
        Q_EMIT m_context->piecesChanged();
        updateCounts();
    }

    QList<SynthesisPiece *> SynthesisProjectAddOn::synchronizePieces(ClipRuntime *runtime) {
        if (!runtime || !runtime->clip || !runtime->divider) {
            return {};
        }
        const auto sourcePieces = runtime->divider->pieces();
        QSet<dspx::Piece *> live(sourcePieces.cbegin(), sourcePieces.cend());
        QList<SynthesisPiece *> changedPieces;
        bool changed{};
        for (auto source : sourcePieces) {
            auto piece = runtime->pieces.value(source);
            const bool added = !piece;
            if (!piece) {
                piece = new SynthesisPiece(runtime->clip, m_context);
                runtime->pieces.insert(source, piece);
                connect(piece, &QObject::destroyed, this, [this, piece] {
                    m_pieceTasks.remove(piece);
                    m_audioController->discard(piece);
                });
                changed = true;
            }
            auto d = SynthesisPiecePrivate::get(piece);
            if (d->position != source->position() || d->length != source->length()) {
                qCDebug(lcSynthesisScheduler) << "The synthesis piece range changed." << piece->id()
                                            << "oldPosition" << d->position << "oldLength" << d->length
                                            << "position" << source->position() << "length" << source->length();
                if (!added) {
                    ++d->revision;
                    if (auto task = m_pieceTasks.value(piece);
                        task && task->type() > SynthesisTaskType::Phoneme) {
                        discardTaskWritebacks(task);
                        if (task->isQueued())
                            m_taskManager->cancel(task);
                        m_pieceTasks.remove(piece);
                    }
                    removeAudio(piece);
                    d->state = SynthesisPiece::Stale;
                    d->progress = 0;
                    d->errorMessage.clear();
                }
                d->position = source->position();
                d->length = source->length();
                changedPieces.append(piece);
                Q_EMIT piece->rangeChanged();
                if (!added)
                    publishPieceState(piece);
            }
        }
        for (auto source : runtime->pieces.keys()) {
            if (live.contains(source))
                continue;
            auto piece = runtime->pieces.take(source);
            if (!piece) {
                continue;
            }
            auto d = SynthesisPiecePrivate::get(piece);
            d->clip = nullptr;
            ++d->revision;
            // A language task owns an immutable range and remains useful when a
            // phoneme writeback replaces its SynthesisPiece projection.
            if (auto task = m_pieceTasks.value(piece);
                task && task->type() > SynthesisTaskType::Phoneme) {
                discardTaskWritebacks(task);
                if (task->isQueued())
                    m_taskManager->cancel(task);
            }
            m_pieceTasks.remove(piece);
            removeAudio(piece);
            m_problemManager->replaceProblems(piece, {});
            piece->deleteLater();
            changed = true;
        }
        for (auto piece : runtime->pieces) {
            if (piece && !isPieceInSynthesisRange(runtime, piece)) {
                deactivatePiece(piece);
            }
        }
        if (changed)
            Q_EMIT m_context->piecesChanged();
        updateCounts();
        return changedPieces;
    }

    bool SynthesisProjectAddOn::isPieceInSynthesisRange(const ClipRuntime *runtime, const SynthesisPiece *piece) const {
        if (!runtime || !runtime->clip || !piece || piece->singingClip() != runtime->clip) {
            return false;
        }
        const double visibleStart = runtime->clip->clipStart();
        const double visibleEnd = visibleStart + runtime->clip->clipLength();
        return piece->position() + piece->length() > visibleStart &&
               piece->position() < visibleEnd;
    }

    QList<SynthesisPiece *> SynthesisProjectAddOn::synthesisPiecesForClip(const ClipRuntime *runtime) const {
        if (!runtime || !runtime->clip || !runtime->divider) {
            return {};
        }
        QList<SynthesisPiece *> result;
        for (auto source : runtime->divider->pieces()) {
            auto piece = runtime->pieces.value(source);
            if (isPieceInSynthesisRange(runtime, piece)) {
                result.append(piece);
            }
        }
        return result;
    }

    QList<SynthesisPiece *> SynthesisProjectAddOn::synthesisPiecesIn(const ClipRuntime *runtime, const QList<SynthesisPiece *> &pieces) const {
        QList<SynthesisPiece *> result;
        result.reserve(pieces.size());
        for (auto piece : pieces) {
            if (isPieceInSynthesisRange(runtime, piece)) {
                result.append(piece);
            }
        }
        return result;
    }

    void SynthesisProjectAddOn::deactivatePiece(SynthesisPiece *piece) {
        if (!piece) {
            return;
        }
        auto d = SynthesisPiecePrivate::get(piece);
        auto task = m_pieceTasks.take(piece);
        const bool changed = d->state != SynthesisPiece::Idle ||
                             !d->errorMessage.isEmpty() ||
                             !d->audioFilePath.isEmpty() ||
                             task;
        if (!changed) {
            return;
        }
        ++d->revision;
        const quint64 revision = d->revision;
        const bool running = task && task->isActive() && !task->isQueued();
        if (task && task->type() > SynthesisTaskType::Phoneme)
            discardTaskWritebacks(task);
        if (task && task->isQueued()) {
            discardTaskWritebacks(task);
            m_taskManager->cancel(task);
        }
        removeAudio(piece);
        d->errorMessage.clear();
        if (running) {
            connect(task, &SynthesisTask::finished, this, [this, piece = QPointer<SynthesisPiece>(piece), revision] {
                queueFinalizer([this, piece, revision] {
                    if (!piece || SynthesisPiecePrivate::get(piece)->revision != revision)
                        return;
                    auto runtime = runtimeForPiece(piece);
                    if (isPieceInSynthesisRange(runtime, piece))
                        return;
                    auto d = SynthesisPiecePrivate::get(piece);
                    d->state = SynthesisPiece::Idle;
                    publishPieceState(piece);
                    updateCounts();
                });
            });
        } else {
            d->state = SynthesisPiece::Idle;
        }
        publishPieceState(piece);
    }

    bool SynthesisProjectAddOn::documentTransactionActive() const {
        if (m_transactionController && m_transactionController->isTransactionActive())
            return true;
        auto window = windowHandle() ? windowHandle()->cast<Core::ProjectWindowInterface>() : nullptr;
        auto document = window && window->projectDocumentContext()
                            ? window->projectDocumentContext()->document()
                            : nullptr;
        return document && document->hasActiveModelTransaction();
    }

    void SynthesisProjectAddOn::schedulePendingWork() {
        if (m_closing || m_pendingWorkScheduled)
            return;
        m_pendingWorkScheduled = true;
        QMetaObject::invokeMethod(this, [this] {
            m_pendingWorkScheduled = false;
            processPendingWork(); }, Qt::QueuedConnection);
    }

    void SynthesisProjectAddOn::processPendingWork() {
        if (m_closing || m_processingPendingWork)
            return;
        pruneDiscardedWritebacks();
        if (documentTransactionActive())
            return;
        const auto writeDocument = [this](const std::function<void()> &callback) {
            if (m_transactionController)
                return m_transactionController->withWriteAccess(callback);
            callback();
            return true;
        };
        m_processingPendingWork = true;
        while (!m_closing && !documentTransactionActive()) {
            bool processed{};
            if (m_commitPending) {
                processed = writeDocument([this] {
                    m_commitPending = false;
                    m_documentSyncPending = false;
                    processCommittedChanges();
                });
            } else if (m_documentSyncPending) {
                m_documentSyncPending = false;
                synchronizeDocument();
                processed = true;
            }
            if (m_architectureSyncPending) {
                m_architectureSyncPending = false;
                const auto addedClips = synchronizeDocument();
                for (auto clip : addedClips)
                    resynthesizeClip(clip, SynthesisTaskType::Pronunciation, {});
                processed = true;
            }
            if (!m_pendingManualRequests.isEmpty()) {
                const auto requests = std::exchange(m_pendingManualRequests, QList<ManualRequest *>{});
                for (auto request : requests) {
                    processManualRequest(request);
                    delete request;
                }
                processed = true;
            }
            if (!m_pendingFinalizers.isEmpty()) {
                const auto finalizers = std::exchange(m_pendingFinalizers, QList<std::function<void()>>{});
                for (const auto &finalizer : finalizers)
                    finalizer();
                processed = true;
            }
            if (!m_pendingTaskWritebacks.isEmpty()) {
                const bool wroteBack = writeDocument([this] {
                    const auto batchSize = m_pendingTaskWritebacks.size();
                    for (qsizetype index = 0; index < batchSize && !m_pendingTaskWritebacks.isEmpty(); ++index) {
                        auto writeback = m_pendingTaskWritebacks.takeFirst();
                        if (writeback) {
                            auto runtime = m_clips.value(writeback->clipHandle);
                            m_taskWritebacks.remove(writeback);
                            processTaskWriteback(writeback);
                            delete writeback.data();
                            finalizeLanguageWave(runtime);
                        }
                        if (m_closing || documentTransactionActive() || m_commitPending || m_documentSyncPending ||
                            m_architectureSyncPending || !m_pendingManualRequests.isEmpty() || !m_pendingFinalizers.isEmpty()) {
                            break;
                        }
                    }
                });
                processed = processed || wroteBack;
            }
            if (!processed && std::exchange(m_retryFailedPiecesPending, false)) {
                retryFailedPieces();
                processed = true;
            }
            if (!processed)
                break;
        }
        m_processingPendingWork = false;
        const bool canWriteDocument = !m_transactionController ||
            (!m_transactionController->hasReadLocks() && m_transactionController->canAcquireReadLock());
        if (!documentTransactionActive() &&
            ((canWriteDocument && (m_commitPending || !m_pendingTaskWritebacks.isEmpty())) ||
             (!m_commitPending && m_documentSyncPending) || m_architectureSyncPending || m_retryFailedPiecesPending ||
             !m_pendingManualRequests.isEmpty() || !m_pendingFinalizers.isEmpty())) {
            schedulePendingWork();
        }
    }

    void SynthesisProjectAddOn::queueFinalizer(std::function<void()> finalizer) {
        if (m_closing)
            return;
        m_pendingFinalizers.append(std::move(finalizer));
        schedulePendingWork();
    }

    bool SynthesisProjectAddOn::ensureParameterNodes(ClipRuntime *runtime, const QStringList &parameterIds) {
        if (!runtime || !runtime->clip || parameterIds.isEmpty())
            return true;
        auto model = runtime->clip->model();
        auto window = windowHandle() ? windowHandle()->cast<Core::ProjectWindowInterface>() : nullptr;
        auto document = window && window->projectDocumentContext() ? window->projectDocumentContext()->document() : nullptr;
        if (!document || document->model() != model || document->hasActiveModelTransaction())
            return false;
        QStringList missing;
        for (const auto &id : parameterIds) {
            if (!id.isEmpty() && !runtime->clip->parameters()->containsKey(id))
                missing.append(id);
        }
        missing.removeDuplicates();
        if (missing.isEmpty())
            return true;

        m_internalCommit = true;
        bool succeeded = false;
        try {
            succeeded = document->withNonUndoableTransaction([&] {
                for (const auto &id : missing) {
                    auto *parameter = model->createParameter();
                    if (!runtime->clip->parameters()->insertItem(id, parameter)) {
                        model->destroyItem(parameter);
                        return false;
                    }
                }
                return true;
            });
        } catch (const std::exception &error) {
            qCWarning(lcSynthesisScheduler) << error.what();
        } catch (...) {
            qCWarning(lcSynthesisScheduler) << "Failed to create parameter nodes";
        }
        m_internalCommit = false;
        if (!succeeded) {
            qCWarning(lcSynthesisScheduler) << "Failed to create document parameter nodes for synthesis output";
            return false;
        }
        if (runtime->watcher) {
            runtime->watcher->takeChanges();
        }
        return true;
    }

    bool SynthesisProjectAddOn::prepareAudio(ClipRuntime *runtime, SynthesisPiece *piece, QString *errorMessage) {
        if (!runtime) {
            if (errorMessage) {
                *errorMessage = tr("The synthesis piece is no longer available");
            }
            return false;
        }
        return m_audioController->prepare(
            windowHandle()->cast<Core::ProjectWindowInterface>(), runtime->clip,
            piece, runtime->audioTrackContext, runtime->audioSeries, errorMessage
        );
    }

    void SynthesisProjectAddOn::removeAudio(SynthesisPiece *piece) {
        m_audioController->remove(piece);
    }

    void SynthesisProjectAddOn::detachAudioSeries(ClipRuntime *runtime) {
        if (runtime) {
            m_audioController->detachSeries(runtime->audioTrackContext, runtime->audioSeries);
        }
    }

    bool SynthesisProjectAddOn::installAudio(ClipRuntime *runtime, SynthesisPiece *piece, const QString &filePath, QString *errorMessage) {
        if (!runtime) {
            if (errorMessage) {
                *errorMessage = tr("The synthesis piece is no longer available");
            }
            return false;
        }
        return m_audioController->install(
            windowHandle()->cast<Core::ProjectWindowInterface>(), runtime->clip,
            piece, runtime->audioTrackContext, runtime->audioSeries, filePath, errorMessage
        );
    }

    bool SynthesisProjectAddOn::refreshAudioRanges(double sampleRate, QString *errorMessage) {
        if (qFuzzyIsNull(sampleRate)) {
            return true;
        }
        bool succeeded = true;
        for (auto runtime : std::as_const(m_clips)) {
            if (!runtime || !runtime->clip) {
                continue;
            }
            const auto pieces = runtime->pieces.values();
            for (auto piece : pieces) {
                if (!piece || !m_audioController->hasBinding(piece)) {
                    continue;
                }
                QString pieceError;
                if (!m_audioController->refreshRange(
                        windowHandle()->cast<Core::ProjectWindowInterface>(), runtime->clip,
                        piece, runtime->audioTrackContext, runtime->audioSeries,
                        sampleRate, &pieceError)) {
                    if (errorMessage && errorMessage->isEmpty()) {
                        *errorMessage = pieceError;
                    }
                    notifyFailure(piece, pieceError);
                    succeeded = false;
                }
            }
        }
        return succeeded;
    }

    bool SynthesisProjectAddOn::waitForAudioSynthesis(Audio::AudioExporter *exporter, QString *errorMessage) {
        QEventLoop eventLoop;
        auto *window = windowHandle()->cast<Core::ProjectWindowInterface>();
        bool cancelled = false;
        const auto cancelWait = [&] {
            cancelled = true;
            eventLoop.quit();
        };
        connect(exporter, &Audio::AudioExporter::cancellationRequested, &eventLoop, cancelWait);
        connect(window, &Core::ProjectWindowInterface::managedCloseRequested, &eventLoop, cancelWait);
        connect(window, &Core::ProjectWindowInterface::loadingStateChanged, &eventLoop, [cancelWait](Core::ExecutiveInterface::State state) {
            if (state >= Core::ExecutiveInterface::Exiting)
                cancelWait();
        });
        connect(window->projectDocumentContext(), &DspxProject::ProjectDocumentContext::aboutToReload, &eventLoop, cancelWait);
        connect(m_context, &ProjectSynthesisContext::pieceChanged, &eventLoop, &QEventLoop::quit);
        connect(m_context, &ProjectSynthesisContext::piecesChanged, &eventLoop, &QEventLoop::quit);
        connect(m_taskManager, &SynthesisTaskManager::taskChanged, &eventLoop, &QEventLoop::quit);
        if (m_transactionController)
            connect(m_transactionController.data(), &Core::TransactionController::accessStateChanged, &eventLoop, &QEventLoop::quit);

        QSet<dspx::Handle> requestedClips;
        while (true) {
            if (cancelled || window->isEffectivelyClosed())
                return false;
            if (documentTransactionActive()) {
                if (errorMessage)
                    *errorMessage = tr("Audio export cannot continue while an edit is in progress. Finish or cancel the current edit and try again");
                return false;
            }
            processPendingWork();
            synchronizeDocument();
            const auto previouslyRequested = requestedClips.size();
            switch (audioReadiness(&requestedClips, errorMessage)) {
                case AudioReadiness::Ready:
                    return true;
                case AudioReadiness::Failed:
                    return false;
                case AudioReadiness::Pending:
                    if (m_transactionController && m_transactionController->hasReadLocks())
                        return false;
                    if (requestedClips.size() == previouslyRequested)
                        eventLoop.exec();
                    break;
            }
        }
    }

    SynthesisProjectAddOn::AudioReadiness SynthesisProjectAddOn::audioReadiness(QSet<dspx::Handle> *requestedClips, QString *errorMessage) {
        bool waiting = documentTransactionActive() || m_commitPending || m_documentSyncPending ||
                       !m_pendingTaskWritebacks.isEmpty() || !m_pendingFinalizers.isEmpty();
        QSet<dspx::Handle> clipsToStart;
        for (auto *runtime : m_clips) {
            for (auto *piece : synthesisPiecesForClip(runtime)) {
                auto *clip = piece ? piece->singingClip() : nullptr;
                if (!clip)
                    continue;
                switch (piece->state()) {
                    case SynthesisPiece::Idle:
                    case SynthesisPiece::Stale:
                        if (requestedClips && requestedClips->contains(runtime->clipHandle)) {
                            if (errorMessage)
                                *errorMessage = tr("Audio synthesis could not be started for clip \"%1\"").arg(clip->name());
                            return AudioReadiness::Failed;
                        }
                        clipsToStart.insert(runtime->clipHandle);
                        break;
                    case SynthesisPiece::Queued:
                    case SynthesisPiece::AwaitingResponse:
                    case SynthesisPiece::StreamingQueued:
                    case SynthesisPiece::Synthesizing:
                        waiting = true;
                        break;
                    case SynthesisPiece::Ready:
                        if (!m_audioController->hasBinding(piece) || piece->audioFilePath().isEmpty()) {
                            if (errorMessage)
                                *errorMessage = tr("Audio export was stopped because clip \"%1\" contains a synthesis piece without completed audio").arg(clip->name());
                            return AudioReadiness::Failed;
                        }
                        if (m_audioController->isCanceled(piece)) {
                            if (errorMessage)
                                *errorMessage = tr("Audio export was stopped because audio synthesis was canceled for a synthesis piece in clip \"%1\"").arg(clip->name());
                            return AudioReadiness::Failed;
                        }
                        if (!m_audioController->isLoaded(piece))
                            waiting = true;
                        break;
                    case SynthesisPiece::Failed:
                        if (errorMessage) {
                            const auto &message = SynthesisPiecePrivate::get(piece)->errorMessage;
                            const auto detail = message.isEmpty() ? tr("Unknown synthesis error") : message;
                            *errorMessage = tr("Audio export was stopped because synthesis failed for a synthesis piece in clip \"%1\": %2")
                                                .arg(clip->name(), detail);
                        }
                        return AudioReadiness::Failed;
                }
            }
        }
        if (!waiting && clipsToStart.isEmpty())
            return AudioReadiness::Ready;
        if (requestedClips && m_transactionController && !m_transactionController->hasReadLocks() && !documentTransactionActive()) {
            for (const auto clipHandle : clipsToStart) {
                requestedClips->insert(clipHandle);
                auto *runtime = m_clips.value(clipHandle);
                if (runtime && runtime->clip)
                    resynthesizeClip(runtime->clip, SynthesisTaskType::Pronunciation, {});
            }
        }
        return AudioReadiness::Pending;
    }

    void SynthesisProjectAddOn::notifyFailure(SynthesisPiece *piece, const QString &message, const QVariant &problemData,
                                              const QList<dspx::Handle> &errorNotes, const QJsonValue &payload,
                                              const QList<dspx::Handle> &inputNotes) {
        if (!piece)
            return;
        removeAudio(piece);
        auto d = SynthesisPiecePrivate::get(piece);
        d->state = SynthesisPiece::Failed;
        d->errorMessage = message;

        auto *clip = piece->singingClip();
        QList<DspxProject::DocumentProblemReport> reports;
        if (clip && clip->clipSequence() && clip->clipSequence()->track()->trackList()) {
            QSet<dspx::Handle> handles(errorNotes.begin(), errorNotes.end());
            for (const auto index : dsspErrorNoteIndexes(payload)) {
                if (index < inputNotes.size())
                    handles.insert(inputNotes.at(index));
            }
            const auto addReport = [&](dspx::EntityObject *entity) {
                reports.append({
                    QString::number(entity->handle().d),
                    {synthesisFailureType, DspxProject::DocumentProblemSeverity::Error,
                     message, entity, problemData},
                });
            };
            for (const auto handle : handles) {
                auto *note = clip->model()->find<dspx::Note>(handle);
                if (note && note->noteSequence() == clip->notes() &&
                    (errorNotes.contains(handle) ||
                     (note->position() >= piece->position() && note->position() < piece->position() + piece->length()))) {
                    addReport(note);
                }
            }
            if (reports.isEmpty())
                addReport(clip);
        }
        m_problemManager->replaceProblems(piece, reports);
        publishPieceState(piece);
        updateCounts();
    }

    using namespace ProjectInput;

    void SynthesisProjectAddOn::invalidate(ClipRuntime *runtime, SynthesisTaskType fromType, const QList<SynthesisPiece *> &affected, const SynthesisTaskOptions &options, const std::optional<QStringList> &requestedParameters) {
        const auto synthesisAffected = synthesisPiecesIn(runtime, affected);
        if (synthesisAffected.isEmpty()) {
            updateCounts();
            return;
        }
        if (fromType <= SynthesisTaskType::Audio) {
            for (auto piece : synthesisAffected) {
                removeAudio(piece);
            }
        }
        QList<SynthesisPiece *> toSchedule;
        for (auto piece : synthesisAffected) {
            if (!piece || !piece->singingClip()) {
                continue;
            }
            auto d = SynthesisPiecePrivate::get(piece);
            d->errorMessage.clear();
            if (fromType <= SynthesisTaskType::Audio) {
                QString audioError;
                if (!prepareAudio(runtime, piece, &audioError)) {
                    d->currentTaskType = fromType;
                    d->taskOptions = options;
                    notifyFailure(piece, audioError);
                    continue;
                }
            }
            const auto old = m_pieceTasks.value(piece);
            ClipRuntime::LanguageContinuation *completedLanguageCoverage{};
            ClipRuntime::LanguageContinuation *blockedLanguageCoverage{};
            if (fromType > SynthesisTaskType::Phoneme) {
                for (auto &continuation : runtime->languageContinuations) {
                    if (!rangesOverlap(
                            piece->position(), piece->length(),
                            continuation.position, continuation.length
                        )) {
                        continue;
                    }
                    if (continuation.failed || continuation.canceled) {
                        blockedLanguageCoverage = &continuation;
                    } else {
                        completedLanguageCoverage = &continuation;
                    }
                }
            }
            TaskWriteback *languageCoverage{};
            if (fromType > SynthesisTaskType::Phoneme) {
                for (auto candidate : m_taskWritebacks) {
                    if (!candidate || candidate->discarded || !candidate->task ||
                        candidate->scope != TaskWriteback::Language ||
                        candidate->clipHandle != runtime->clipHandle ||
                        candidate->type >= fromType ||
                        !rangesOverlap(
                            piece->position(), piece->length(),
                            candidate->piecePosition, candidate->pieceLength
                        )) {
                        continue;
                    }
                    if (!languageCoverage || candidate->type < languageCoverage->type ||
                        (candidate->type == languageCoverage->type &&
                         candidate->task->isActive())) {
                        languageCoverage = candidate;
                    }
                }
            }
            if (blockedLanguageCoverage) {
                if (old && old->isQueued()) {
                    discardTaskWritebacks(old);
                    m_taskManager->cancel(old);
                }
                ++d->revision;
                m_pieceTasks.remove(piece);
                if (!blockedLanguageCoverage->errorMessage.isEmpty()) {
                    d->currentTaskType = blockedLanguageCoverage->failedType;
                    d->taskOptions = blockedLanguageCoverage->options;
                    notifyFailure(piece, blockedLanguageCoverage->errorMessage, blockedLanguageCoverage->diagnosticFilePath, {},
                                  blockedLanguageCoverage->errorPayload, blockedLanguageCoverage->errorInputNotes);
                    continue;
                }
                removeAudio(piece);
                d->state = SynthesisPiece::Stale;
                d->errorMessage.clear();
                publishPieceState(piece);
                continue;
            }
            if (languageCoverage || completedLanguageCoverage) {
                auto coverageTask = languageCoverage ? languageCoverage->task.data() : nullptr;
                if (old && old != coverageTask && old->isQueued()) {
                    discardTaskWritebacks(old);
                    m_taskManager->cancel(old);
                }
                ++d->revision;
                synchronizePieceTask(piece, coverageTask);
                d->currentTaskType = languageCoverage
                                         ? languageCoverage->type
                                         : nextStage(completedLanguageCoverage->pipeline, SynthesisTaskType::Phoneme);
                d->taskOptions = languageCoverage ? languageCoverage->options : completedLanguageCoverage->options;
                if (coverageTask) {
                    m_pieceTasks.insert(piece, coverageTask);
                } else {
                    m_pieceTasks.remove(piece);
                }
                publishPieceState(piece);
                continue;
            }
            const bool activeUpstreamTask = old && hasUnprocessedWriteback(old) &&
                                            old->type() < fromType;
            const bool coveredByCurrentPipeline = activeUpstreamTask;
            if (!coveredByCurrentPipeline) {
                ++d->revision;
                d->state = SynthesisPiece::Stale;
                if (old && old->isQueued()) {
                    m_taskManager->cancel(old);
                }
                toSchedule.append(piece);
                publishPieceState(piece);
            } else {
                Q_EMIT m_context->pieceChanged(piece);
            }
        }
        if (fromType <= SynthesisTaskType::Phoneme) {
            for (auto piece : toSchedule)
                schedulePieceLanguage(runtime, piece, fromType, options);
        } else {
            for (auto piece : toSchedule)
                schedulePieceStage(runtime, piece, fromType, options, requestedParameters);
        }
        updateCounts();
    }

    void SynthesisProjectAddOn::schedulePieceLanguage(ClipRuntime *runtime, SynthesisPiece *piece, SynthesisTaskType fromType, const SynthesisTaskOptions &options) {
        if (!runtime || !runtime->clip || !runtime->divider || !piece || piece->singingClip() != runtime->clip)
            return;
        if (!isPieceInSynthesisRange(runtime, piece)) {
            deactivatePiece(piece);
            return;
        }
        scheduleLanguageRange(runtime, piece->position(), piece->length(), fromType, options);
    }

    void SynthesisProjectAddOn::supersedeLanguageRequests(ClipRuntime *runtime, const std::function<bool(double, double)> &overlaps) {
        QList<ClipRuntime::LanguageContinuation> preservedContinuations;
        for (const auto &continuation : runtime->languageContinuations) {
            if (!overlaps(continuation.position, continuation.length))
                continue;
            for (auto piece : synthesisPiecesIn(runtime, piecesInRange(runtime->clip, continuation.position, continuation.length))) {
                if (overlaps(piece->position(), piece->length()))
                    continue;
                auto preserved = continuation;
                preserved.position = piece->position();
                preserved.length = piece->length();
                preservedContinuations.append(preserved);
            }
        }
        runtime->languageContinuations.erase(
            std::remove_if(
                runtime->languageContinuations.begin(), runtime->languageContinuations.end(),
                [&overlaps](const ClipRuntime::LanguageContinuation &continuation) {
                    return overlaps(continuation.position, continuation.length);
                }
            ),
            runtime->languageContinuations.end()
        );
        runtime->languageContinuations.append(preservedContinuations);
        QHash<SynthesisPiece *, TaskWriteback *> deferredLanguagePieces;
        for (auto oldWriteback : m_taskWritebacks) {
            if (!oldWriteback || oldWriteback->discarded ||
                oldWriteback->scope != TaskWriteback::Language ||
                oldWriteback->clipHandle != runtime->clipHandle ||
                !overlaps(oldWriteback->piecePosition, oldWriteback->pieceLength)) {
                continue;
            }
            for (auto piece : synthesisPiecesIn(runtime, piecesInRange(runtime->clip, oldWriteback->piecePosition, oldWriteback->pieceLength))) {
                if (overlaps(piece->position(), piece->length()))
                    continue;
                const auto existing = deferredLanguagePieces.value(piece);
                if (!existing || oldWriteback->type < existing->type)
                    deferredLanguagePieces.insert(piece, oldWriteback);
            }
            discardTaskWriteback(oldWriteback);
            if (oldWriteback->task && oldWriteback->task->isQueued())
                m_taskManager->cancel(oldWriteback->task);
        }
        for (auto it = deferredLanguagePieces.cbegin(); it != deferredLanguagePieces.cend(); ++it) {
            auto piece = it.key();
            auto oldWriteback = it.value();
            if (!piece || !oldWriteback)
                continue;
            schedulePieceLanguage(
                runtime, piece, oldWriteback->type, oldWriteback->options
            );
        }
    }

    void SynthesisProjectAddOn::scheduleLanguageRange(ClipRuntime *runtime, double position, double length, SynthesisTaskType fromType, const SynthesisTaskOptions &options) {
        if (m_closing || !runtime || !runtime->clip || !runtime->divider || length <= 0.0 || documentTransactionActive())
            return;
        if (!isManagedClip(runtime->clip)) {
            removeClip(runtime->clipHandle);
            return;
        }
        const auto affectedPieces = synthesisPiecesIn(
            runtime, piecesInRange(runtime->clip, position, length)
        );
        if (affectedPieces.isEmpty())
            return;
        for (auto piece : affectedPieces) {
            auto d = SynthesisPiecePrivate::get(piece);
            d->currentTaskType = fromType;
            d->taskOptions = options;
        }
        const auto context = buildSynthesisContext(runtime->clip);
        if (!context) {
            for (auto piece : affectedPieces)
                notifyFailure(piece, tr("The clip has no valid singer source"), editSingersProblemData);
            return;
        }
        const auto pipeline = pipelineFor(*context);
        if (pipeline.architecture.id().isEmpty()) {
            const auto data = canResolveWithDifferentSinger(*context) ? editSingersProblemData : QVariant{};
            for (auto piece : affectedPieces)
                notifyFailure(piece, tr("No healthy service supports the singers selected for this clip"), data);
            return;
        }
        supersedeLanguageRequests(runtime, [position, length](double start, double duration) {
            return rangesOverlap(position, length, start, duration);
        });
        fromType = executableStage(pipeline, fromType);
        if (fromType >= SynthesisTaskType::Duration) {
            for (auto piece : affectedPieces)
                schedulePieceStage(runtime, piece, fromType, options);
            return;
        }
        const auto built = buildLanguageRequest(runtime->clip, position, length, fromType, *context);
        if (built.noteHandles.isEmpty()) {
            const auto next = nextStage(pipeline, fromType);
            if (next < SynthesisTaskType::Duration)
                scheduleLanguageRange(runtime, position, length, next, options);
            else
                for (auto piece : affectedPieces)
                    schedulePieceStage(runtime, piece, next, options);
            return;
        }
        for (auto piece : affectedPieces) {
            const auto oldTask = m_pieceTasks.value(piece);
            if (oldTask && oldTask->isQueued()) {
                discardTaskWritebacks(oldTask);
                m_taskManager->cancel(oldTask);
            }
            if (!m_audioController->hasBinding(piece)) {
                QString audioError;
                if (!prepareAudio(runtime, piece, &audioError)) {
                    notifyFailure(piece, audioError);
                    return;
                }
            }
        }
        auto writeback = new TaskWriteback(this);
        auto task = m_taskManager->enqueue(built.request, options, writeback);
        if (!task) {
            delete writeback;
            for (auto piece : affectedPieces)
                notifyFailure(piece, tr("The synthesis task could not be queued"));
            return;
        }
        for (auto piece : affectedPieces) {
            auto d = SynthesisPiecePrivate::get(piece);
            ++d->revision;
            synchronizePieceTask(piece, task);
            d->currentTaskType = fromType;
            d->errorMessage.clear();
            m_pieceTasks.insert(piece, task);
            publishPieceState(piece);
        }
        writeback->scope = TaskWriteback::Language;
        writeback->task = task;
        writeback->clipHandle = runtime->clipHandle;
        writeback->type = fromType;
        writeback->options = options;
        writeback->pipeline = pipeline;
        writeback->request = built.request;
        writeback->noteHandles = built.noteHandles;
        writeback->piecePosition = position;
        writeback->pieceLength = length;
        m_taskWritebacks.insert(writeback);
        const auto updateTask = [this, clipHandle = runtime->clipHandle, task = QPointer<SynthesisTask>(task), fromType, position, length] {
            if (!task || !task->isActive())
                return;
            queueFinalizer([this, clipHandle, task, fromType, position, length] {
                auto runtime = m_clips.value(clipHandle);
                if (!runtime || !runtime->clip || !task || !task->isActive() ||
                    !hasUnprocessedWriteback(task)) {
                    return;
                }
                for (auto currentPiece : synthesisPiecesIn(
                         runtime, piecesInRange(runtime->clip, position, length)
                     )) {
                    auto d = SynthesisPiecePrivate::get(currentPiece);
                    synchronizePieceTask(currentPiece, task);
                    d->currentTaskType = fromType;
                    m_pieceTasks.insert(currentPiece, task);
                    publishPieceState(currentPiece);
                }
                updateCounts();
            });
        };
        connect(task, &SynthesisTask::stateChanged, this, updateTask);
        connect(task, &SynthesisTask::progressChanged, this, updateTask);
        connect(task, &SynthesisTask::finished, writeback, [this, writeback = QPointer<TaskWriteback>(writeback)] {
            if (writeback)
                queueTaskWriteback(writeback);
        });
        if (task->isFinished())
            queueTaskWriteback(writeback);
        updatePriorities();
        updateCounts();
    }

    void SynthesisProjectAddOn::schedulePieceStage(ClipRuntime *runtime, SynthesisPiece *piece, SynthesisTaskType type, const SynthesisTaskOptions &options, const std::optional<QStringList> &requestedParameters) {
        if (m_closing || !runtime || !runtime->clip || !piece || piece->singingClip() != runtime->clip)
            return;
        if (documentTransactionActive())
            return;
        if (!isManagedClip(runtime->clip)) {
            removeClip(runtime->clipHandle);
            return;
        }
        if (!isPieceInSynthesisRange(runtime, piece)) {
            deactivatePiece(piece);
            return;
        }
        auto d = SynthesisPiecePrivate::get(piece);
        d->currentTaskType = type;
        d->taskOptions = options;
        QString audioError;
        if (!prepareAudio(runtime, piece, &audioError)) {
            notifyFailure(piece, audioError);
            return;
        }
        const auto context = buildSynthesisContext(runtime->clip);
        const auto pipeline = context ? pipelineFor(*context) : SynthesisPipeline{};
        if (!context || pipeline.architecture.id().isEmpty()) {
            const auto data = !context || canResolveWithDifferentSinger(*context) ? editSingersProblemData : QVariant{};
            notifyFailure(piece, tr("No healthy service can synthesize this synthesis piece"), data);
            return;
        }
        const auto executableType = executableStage(pipeline, type);
        if (executableType != type) {
            schedulePieceStage(runtime, piece, executableType, options, requestedParameters);
            return;
        }
        const bool forAudio = type == SynthesisTaskType::Audio;
        auto built = buildScore(windowHandle()->cast<Core::ProjectWindowInterface>(), runtime->clip, piece, pipeline, forAudio, requestedParameters);
        if (!built.error.isEmpty()) {
            notifyFailure(piece, built.error, {}, built.errorNoteHandles);
            return;
        }
        if (type == SynthesisTaskType::Parameter && built.score.requestedParameters.isEmpty()) {
            schedulePieceStage(runtime, piece, SynthesisTaskType::Audio, options);
            return;
        }
        SynthesisTaskRequest request;
        request.type = type;
        request.context = *context;
        request.score = built.score;
        request.displayName = runtime->clip->name();
        const quint64 revision = SynthesisPiecePrivate::get(piece)->revision;
        if (auto old = m_pieceTasks.value(piece); old && old->type() > SynthesisTaskType::Phoneme)
            discardTaskWritebacks(old);
        auto writeback = new TaskWriteback(this);
        auto task = m_taskManager->enqueue(request, options, writeback);
        if (!task) {
            delete writeback;
            notifyFailure(piece, tr("The synthesis task could not be queued"));
            return;
        }
        m_pieceTasks.insert(piece, task);
        bindPieceTask(runtime, piece, task, revision, options);
        writeback->scope = TaskWriteback::Piece;
        writeback->task = task;
        writeback->clipHandle = runtime->clipHandle;
        writeback->piece = piece;
        writeback->type = type;
        writeback->options = options;
        writeback->pipeline = pipeline;
        writeback->request = request;
        writeback->noteHandles = built.noteHandles;
        writeback->requestedParameters = requestedParameters;
        writeback->revision = revision;
        writeback->piecePosition = piece->position();
        writeback->pieceLength = piece->length();
        m_taskWritebacks.insert(writeback);
        connect(task, &SynthesisTask::finished, writeback, [this, writeback = QPointer<TaskWriteback>(writeback)] {
            if (writeback)
                queueTaskWriteback(writeback);
        });
        if (task->isFinished())
            queueTaskWriteback(writeback);
        updatePriorities();
    }

    void SynthesisProjectAddOn::bindPieceTask(ClipRuntime *runtime, SynthesisPiece *piece, SynthesisTask *task, quint64 revision, const SynthesisTaskOptions &options) {
        auto d = SynthesisPiecePrivate::get(piece);
        synchronizePieceTask(piece, task);
        d->currentTaskType = task->type();
        d->taskOptions = options;
        d->errorMessage.clear();
        publishPieceState(piece);
        const auto updateTask = [this, clipHandle = runtime->clipHandle, piece = QPointer<SynthesisPiece>(piece), task = QPointer<SynthesisTask>(task), revision] {
            if (!task || !task->isActive())
                return;
            queueFinalizer([this, clipHandle, piece, task, revision] {
                if (!m_clips.contains(clipHandle) || !piece || !task ||
                    SynthesisPiecePrivate::get(piece)->revision != revision ||
                    !task->isActive()) {
                    return;
                }
                synchronizePieceTask(piece, task);
                publishPieceState(piece);
                updateCounts();
            });
        };
        connect(task, &SynthesisTask::stateChanged, this, updateTask);
        connect(task, &SynthesisTask::progressChanged, this, updateTask);
        updateCounts();
    }

    void SynthesisProjectAddOn::retryFailedPieces() {
        QList<QPointer<SynthesisPiece>> failedPieces;
        for (auto piece : pieces()) {
            if (piece->state() == SynthesisPiece::Failed)
                failedPieces.append(piece);
        }
        for (const auto &piece : failedPieces) {
            if (!piece || piece->state() != SynthesisPiece::Failed)
                continue;
            const auto d = SynthesisPiecePrivate::get(piece);
            const auto fromType = d->currentTaskType;
            const auto options = d->taskOptions;
            resynthesizePiece(piece, fromType, options);
        }
    }

    void SynthesisProjectAddOn::resynthesizeProject(SynthesisTaskType fromType, const SynthesisTaskOptions &options) {
        if (documentTransactionActive()) {
            auto request = new ManualRequest;
            request->scope = ManualRequest::Project;
            request->fromType = fromType;
            request->options = options;
            m_pendingManualRequests.append(request);
            schedulePendingWork();
            return;
        }
        synchronizeDocument();
        for (auto runtime : m_clips) {
            if (!runtime || !runtime->clip || !runtime->divider) {
                continue;
            }
            configureDivider(runtime->divider);
            runtime->divider->update();
            const auto changedPieces = synchronizePieces(runtime);
            auto unchangedPieces = synthesisPiecesForClip(runtime);
            for (auto piece : changedPieces)
                unchangedPieces.removeOne(piece);
            invalidate(runtime, fromType, unchangedPieces, options);
            invalidate(runtime, std::min(fromType, SynthesisTaskType::Duration), changedPieces, options);
        }
        updatePriorities();
    }

    void SynthesisProjectAddOn::resynthesizeClip(dspx::SingingClip *clip, SynthesisTaskType fromType, const SynthesisTaskOptions &options) {
        if (!clip)
            return;
        if (documentTransactionActive()) {
            auto request = new ManualRequest;
            request->scope = ManualRequest::Clip;
            request->clipHandle = clip->handle();
            request->fromType = fromType;
            request->options = options;
            m_pendingManualRequests.append(request);
            schedulePendingWork();
            return;
        }
        if (!isManagedClip(clip)) {
            removeClip(clip->handle());
            return;
        }
        if (auto runtime = runtimeForClip(clip); runtime && runtime->divider) {
            configureDivider(runtime->divider);
            runtime->divider->update();
            const auto changedPieces = synchronizePieces(runtime);
            auto unchangedPieces = synthesisPiecesForClip(runtime);
            for (auto piece : changedPieces)
                unchangedPieces.removeOne(piece);
            invalidate(runtime, fromType, unchangedPieces, options);
            invalidate(runtime, std::min(fromType, SynthesisTaskType::Duration), changedPieces, options);
        }
        updatePriorities();
    }

    void SynthesisProjectAddOn::resynthesizePiece(SynthesisPiece *piece, SynthesisTaskType fromType, const SynthesisTaskOptions &options) {
        if (!piece)
            return;
        auto runtime = runtimeForPiece(piece);
        auto clip = piece->singingClip();
        if (documentTransactionActive()) {
            if (!runtime && !clip)
                return;
            auto request = new ManualRequest;
            request->scope = ManualRequest::Piece;
            request->clipHandle = runtime ? runtime->clipHandle : clip->handle();
            request->position = piece->position();
            request->length = piece->length();
            request->fromType = fromType;
            request->options = options;
            m_pendingManualRequests.append(request);
            schedulePendingWork();
            return;
        }
        if (!clip)
            return;
        if (!isManagedClip(clip)) {
            removeClip(clip->handle());
            return;
        }
        runtime = runtimeForClip(clip);
        if (!runtime || !runtime->clip || !runtime->divider)
            return;
        const double position = piece->position();
        const double length = piece->length();
        configureDivider(runtime->divider);
        runtime->divider->update();
        auto changedPieces = synchronizePieces(runtime);
        for (auto currentPiece : piecesInRange(clip, position, length)) {
            const bool topologyChanged = changedPieces.removeOne(currentPiece);
            const auto stage = topologyChanged ? std::min(fromType, SynthesisTaskType::Duration) : fromType;
            invalidate(runtime, stage, {currentPiece}, options);
        }
        invalidate(runtime, SynthesisTaskType::Duration, changedPieces, options);
        updatePriorities();
    }

    void SynthesisProjectAddOn::resynthesizeSelectedItems(bool otherSingers) {
        resynthesizeSelection(otherSingers, nullptr);
    }

    void SynthesisProjectAddOn::resynthesizeWithOtherSingers(SynthesisPiece *piece) {
        if (piece)
            resynthesizeSelection(true, piece);
    }

    void SynthesisProjectAddOn::resynthesizeSelection(bool otherSingers, SynthesisPiece *explicitPiece) {
        QPointer<SynthesisPiece> requestedPiece(explicitPiece);
        if (otherSingers) {
            processPendingWork();
            if (!m_transactionController || !m_transactionController->canBeginTransaction() || m_commitPending || (explicitPiece && !requestedPiece))
                return;
        }
        auto *windowInterface = windowHandle()->cast<Core::ProjectWindowInterface>();
        auto *window = qobject_cast<QQuickWindow *>(windowInterface ? windowInterface->window() : nullptr);
        auto *document = windowInterface ? windowInterface->projectDocumentContext()->document() : nullptr;
        auto *selectionModel = document ? document->selectionModel() : nullptr;
        if (!window || !selectionModel)
            return;
        Core::TransactionController::ScopedReadLock readLock(document->transactionController());
        if (!readLock) {
            qCWarning(lcSynthesisScheduler) << "Could not acquire a document read lock.";
            return;
        }
        const auto selectionType = selectionModel->selectionType();
        if (!explicitPiece && selectionType != dspx::SelectionModel::ST_Clip && selectionType != dspx::SelectionModel::ST_Note)
            return;

        QList<dspx::SingingClip *> clips;
        QList<dspx::Note *> notes;
        dspx::NoteSequence *noteSequence{};
        if (explicitPiece) {
            if (!runtimeForPiece(explicitPiece))
                return;
            clips.append(explicitPiece->singingClip());
        } else if (selectionType == dspx::SelectionModel::ST_Clip) {
            const auto selectedClips = selectionModel->clipSelectionModel()->selectedItems();
            clips.reserve(selectedClips.size());
            for (auto *item : selectedClips) {
                if (auto *singingClip = qobject_cast<dspx::SingingClip *>(item)) {
                    clips.append(singingClip);
                }
            }
        } else {
            auto *noteSelectionModel = selectionModel->noteSelectionModel();
            noteSequence = noteSelectionModel->noteSequenceWithSelectedItems();
            if (!noteSequence)
                return;
            if (auto *singingClip = noteSequence->singingClip()) {
                clips.append(singingClip);
            }
            notes = noteSelectionModel->selectedItems();
            if (notes.isEmpty())
                return;
        }
        if (clips.isEmpty())
            return;

        QStringList unmanagedNames;
        for (auto *clip : clips) {
            if (!isManagedClip(clip)) {
                unmanagedNames.append(clip->name());
            }
        }
        if (!unmanagedNames.isEmpty()) {
            readLock.release();
            SVS::MessageBox::warning(
                Core::RuntimeInterface::qmlEngine(),
                window,
                tr("Resynthesize"),
                tr("The following clips cannot be resynthesized because their sources are not managed by a synthesis service:\n%1").arg(unmanagedNames.join(", "))
            );
            return;
        }

        const auto selectedPieces = [&] {
            QSet<SynthesisPiece *> pieces;
            if (!noteSequence)
                return pieces;
            std::sort(notes.begin(), notes.end(), [](const dspx::Note *lhs, const dspx::Note *rhs) {
                return lhs->position() < rhs->position();
            });
            const auto collect = [&](double position, double length) {
                const auto found = piecesInRange(noteSequence->singingClip(), position, length);
                for (auto *piece : found) {
                    pieces.insert(piece);
                }
            };
            int intervalStart = -1;
            int intervalEnd = -1;
            for (const auto *note : std::as_const(notes)) {
                const int start = note->position();
                const int end = note->position() + note->length();
                if (intervalStart < 0 || start > intervalEnd) {
                    if (intervalStart >= 0) {
                        collect(intervalStart, intervalEnd - intervalStart);
                    }
                    intervalStart = start;
                    intervalEnd = end;
                } else if (end > intervalEnd) {
                    intervalEnd = end;
                }
            }
            if (intervalStart >= 0) {
                collect(intervalStart, intervalEnd - intervalStart);
            }
            return pieces;
        };
        if (otherSingers) {
            const auto pieces = selectedPieces();
            QList<SynthesisPiece *> targets;
            for (auto clip : std::as_const(clips)) {
                for (auto piece : synthesisPiecesForClip(runtimeForClip(clip))) {
                    if ((!explicitPiece || piece == explicitPiece) && (!noteSequence || pieces.contains(piece)))
                        targets.append(piece);
                }
            }
            if (!targets.isEmpty()) {
                OtherSingersScenario scenario(this, windowInterface, targets);
                scenario.exec(window, readLock);
            }
            return;
        }

        QQmlComponent component(Core::RuntimeInterface::qmlEngine(), QStringLiteral("DiffScope.Synth"), QStringLiteral("ResynthesizeDialog"));
        if (component.isError()) {
            qFatal() << component.errorString();
        }
        std::unique_ptr<QObject> dialog(component.createWithInitialProperties({
            {QStringLiteral("parent"), QVariant::fromValue(window->contentItem())},
            {QStringLiteral("resynthesizeFrom"), 0},
            {QStringLiteral("disableCache"), false},
        }));
        if (!dialog) {
            qFatal() << component.errorString();
        }
        UIShell::DialogPositioner::positionPopup(dialog.get(), window);
        QEventLoop eventLoop;
        QObject::connect(dialog.get(), SIGNAL(accepted()), &eventLoop, SLOT(quit()));
        QObject::connect(dialog.get(), SIGNAL(rejected()), &eventLoop, SLOT(quit()));
        QMetaObject::invokeMethod(dialog.get(), "open");
        eventLoop.exec();
        if (!readLock || dialog->property("result").toInt() != 1)
            return;

        const auto fromType = static_cast<SynthesisTaskType>(std::clamp(dialog->property("resynthesizeFrom").toInt(), 0, static_cast<int>(SynthesisTaskType::Audio)));
        const SynthesisTaskOptions options{!dialog->property("disableCache").toBool(), true, 0};

        if (!noteSequence) {
            for (auto *clip : clips) {
                resynthesizeClip(clip, fromType, options);
            }
            return;
        }
        for (auto *piece : selectedPieces())
            resynthesizePiece(piece, fromType, options);
    }

    void SynthesisProjectAddOn::refreshPredictedPieces(const QList<SynthesisPiece *> &pieces, const QHash<SynthesisPiece *, PredictionInterruption> &interruptions) {
        QHash<dspx::SingingClip *, QList<SynthesisPiece *>> byClip;
        for (auto piece : pieces)
            byClip[piece->singingClip()].append(piece);
        for (auto it = byClip.cbegin(); it != byClip.cend(); ++it) {
            auto runtime = runtimeForClip(it.key());
            runtime->watcher->takeChanges();
            const auto overlaps = [&](double start, double length) {
                return std::ranges::any_of(it.value(), [&](auto piece) {
                    return rangesOverlap(start, length, piece->position(), piece->length());
                });
            };
            supersedeLanguageRequests(runtime, overlaps);
            QSet<SynthesisTask *> superseded;
            for (auto writeback : std::as_const(m_taskWritebacks)) {
                if (writeback->scope == TaskWriteback::Piece && writeback->clipHandle == runtime->clipHandle &&
                    overlaps(writeback->piecePosition, writeback->pieceLength)) {
                    discardTaskWriteback(writeback);
                    if (writeback->task)
                        superseded.insert(writeback->task);
                }
            }
            QList<PredictionInterruption> interruptedRanges;
            for (auto piece : it.value()) {
                const auto interruption = interruptions.constFind(piece);
                if (interruption != interruptions.cend())
                    interruptedRanges.append(interruption.value());
                ++SynthesisPiecePrivate::get(piece)->revision;
                m_pieceTasks.remove(piece);
            }
            for (auto task : superseded) {
                if (!task->isFinished())
                    m_taskManager->cancel(task);
            }
            configureDivider(runtime->divider);
            runtime->divider->update();
            auto affected = synchronizePieces(runtime);
            for (auto piece : it.value()) {
                if (piece->singingClip() && !affected.contains(piece))
                    affected.append(piece);
            }
            QList<SynthesisPiece *> completed;
            for (auto piece : synthesisPiecesIn(runtime, affected)) {
                std::optional<SynthesisTaskType> resumeFrom;
                const PredictionInterruption *failure = nullptr;
                for (const auto &range : std::as_const(interruptedRanges)) {
                    if (!rangesOverlap(piece->position(), piece->length(), range.position, range.length))
                        continue;
                    if (!resumeFrom || range.resumeFrom < *resumeFrom)
                        resumeFrom = range.resumeFrom;
                    if (!failure && !range.error.isEmpty())
                        failure = &range;
                }
                if (!resumeFrom) {
                    completed.append(piece);
                    continue;
                }
                auto d = SynthesisPiecePrivate::get(piece);
                d->currentTaskType = *resumeFrom;
                d->taskOptions = {};
                d->progress = 0;
                if (failure) {
                    notifyFailure(piece, failure->error, failure->diagnosticFilePath);
                } else {
                    removeAudio(piece);
                    d->state = SynthesisPiece::Stale;
                    d->errorMessage.clear();
                    publishPieceState(piece);
                }
            }
            invalidate(runtime, SynthesisTaskType::Audio, completed, {});
        }
        updatePriorities();
    }

    bool SynthesisProjectAddOn::cancelPiece(SynthesisPiece *piece) {
        if (!piece)
            return false;
        QSet<SynthesisTask *> tasks;
        bool canceledContinuation{};
        if (auto task = m_pieceTasks.value(piece);
            task && (!task->isFinished() || hasUnprocessedWriteback(task))) {
            tasks.insert(task);
        }
        const auto runtime = runtimeForPiece(piece);
        if (runtime) {
            for (auto &continuation : runtime->languageContinuations) {
                if (!rangesOverlap(
                        piece->position(), piece->length(),
                        continuation.position, continuation.length
                    )) {
                    continue;
                }
                continuation.canceled = true;
                continuation.errorMessage.clear();
                continuation.errorPayload = QJsonValue::Undefined;
                continuation.errorInputNotes.clear();
                continuation.diagnosticFilePath.clear();
                canceledContinuation = true;
            }
            for (auto writeback : m_taskWritebacks) {
                if (!writeback || writeback->discarded || !writeback->task ||
                    writeback->scope != TaskWriteback::Language ||
                    writeback->clipHandle != runtime->clipHandle ||
                    !rangesOverlap(piece->position(), piece->length(), writeback->piecePosition, writeback->pieceLength)) {
                    continue;
                }
                runtime->languageContinuations.append({
                    writeback->piecePosition,
                    writeback->pieceLength,
                    writeback->options,
                    writeback->pipeline,
                    true,
                    false,
                    {},
                });
                discardTaskWriteback(writeback);
                tasks.insert(writeback->task);
            }
        }
        if (tasks.isEmpty() && !canceledContinuation)
            return false;
        for (auto writeback : m_taskWritebacks) {
            if (writeback && tasks.contains(writeback->task))
                discardTaskWriteback(writeback);
        }
        QSet<SynthesisPiece *> affectedPieces{piece};
        for (auto writeback : m_taskWritebacks) {
            if (!writeback || writeback->scope != TaskWriteback::Language ||
                !tasks.contains(writeback->task)) {
                continue;
            }
            auto taskRuntime = m_clips.value(writeback->clipHandle);
            if (!taskRuntime || !taskRuntime->clip)
                continue;
            const auto current = synthesisPiecesIn(taskRuntime, piecesInRange(taskRuntime->clip, writeback->piecePosition, writeback->pieceLength));
            for (auto currentPiece : current)
                affectedPieces.insert(currentPiece);
        }
        for (auto affected : affectedPieces) {
            if (!affected)
                continue;
            auto d = SynthesisPiecePrivate::get(affected);
            ++d->revision;
            d->state = SynthesisPiece::Stale;
            d->errorMessage.clear();
            removeAudio(affected);
            if (tasks.contains(m_pieceTasks.value(affected)))
                m_pieceTasks.remove(affected);
            publishPieceState(affected);
        }
        bool canceled = canceledContinuation;
        for (auto task : tasks) {
            if (task->isFinished()) {
                canceled = true;
            } else {
                canceled = m_taskManager->cancel(task) || canceled;
            }
        }
        finalizeLanguageWave(runtime);
        updateCounts();
        return canceled;
    }

    bool SynthesisProjectAddOn::cancelPieceTask(SynthesisPiece *piece) {
        if (!piece)
            return false;
        auto task = m_pieceTasks.value(piece);
        if (!task || task->isFinished())
            return false;
        return m_taskManager->cancel(task);
    }

    void SynthesisProjectAddOn::cancelAll() {
        for (auto piece : pieces())
            cancelPiece(piece);
        for (auto writeback : m_taskWritebacks) {
            if (!writeback || writeback->discarded || !writeback->task)
                continue;
            discardTaskWriteback(writeback);
            if (!writeback->task->isFinished())
                m_taskManager->cancel(writeback->task);
        }
        for (auto runtime : m_clips)
            finalizeLanguageWave(runtime);
        updateCounts();
    }

    void SynthesisProjectAddOn::updatePriorities() {
        if (!m_taskManager || documentTransactionActive())
            return;
        const int playhead = windowHandle()->cast<Core::ProjectWindowInterface>()->projectTimeline()->position();
        const auto priorityForRange = [playhead](double start, double end) {
            if (playhead >= start && playhead < end)
                return 1000000000;
            if (start >= playhead)
                return 500000000 - static_cast<int>(start - playhead);
            return 100000000 - static_cast<int>(playhead - end);
        };
        for (auto writeback : m_taskWritebacks) {
            if (!writeback || writeback->discarded || !writeback->task ||
                writeback->scope != TaskWriteback::Language ||
                writeback->task->state() != SynthesisTask::Queued) {
                continue;
            }
            auto runtime = m_clips.value(writeback->clipHandle);
            if (!runtime || !runtime->clip) {
                continue;
            }
            const double start = runtime->clip->start() + writeback->piecePosition;
            const double end = start + writeback->pieceLength;
            m_taskManager->setPriority(writeback->task, priorityForRange(start, end));
        }
        for (auto it = m_pieceTasks.cbegin(); it != m_pieceTasks.cend(); ++it) {
            auto piece = it.key();
            auto task = it.value();
            if (!piece || !task || task->state() != SynthesisTask::Queued)
                continue;
            if (task->type() <= SynthesisTaskType::Phoneme)
                continue;
            auto clip = piece->singingClip();
            if (!clip) {
                continue;
            }
            const double start = clip->start() + piece->position();
            const double end = start + piece->length();
            m_taskManager->setPriority(task, priorityForRange(start, end));
        }
    }

    void SynthesisProjectAddOn::updateCounts() {
        Q_EMIT m_context->pieceCountsChanged();
    }

    void SynthesisProjectAddOn::publishPieceState(SynthesisPiece *piece) {
        if (!piece) {
            return;
        }
        if (piece->state() != SynthesisPiece::Failed) {
            m_problemManager->replaceProblems(piece, {});
        }
        Q_EMIT piece->stateChanged();
        Q_EMIT m_context->pieceChanged(piece);
    }

    using namespace DocumentWriter;
    using namespace ProjectInput;

    void SynthesisProjectAddOn::queueTaskWriteback(TaskWriteback *writeback) {
        if (m_closing || !writeback || writeback->queued || writeback->discarded)
            return;
        writeback->queued = true;
        if (writeback->task && writeback->task->state() == SynthesisTask::Succeeded) {
            const int expected = writeback->noteHandles.size();
            const auto result = writeback->task->result();
            if (writeback->type == SynthesisTaskType::Pronunciation &&
                result.pronunciations.size() != expected) {
                writeback->responseShapeError = tr("The pronunciation result does not match the requested score");
            } else if (writeback->type == SynthesisTaskType::Phoneme && result.phonemes.size() != expected) {
                writeback->responseShapeError = tr("The phoneme result does not match the requested score");
            } else if (writeback->type == SynthesisTaskType::Duration && result.phonemes.size() != expected) {
                writeback->responseShapeError = tr("The duration result does not match the score for the requested synthesis piece");
            }
        }
        m_pendingTaskWritebacks.append(writeback);
        schedulePendingWork();
    }

    void SynthesisProjectAddOn::discardTaskWriteback(TaskWriteback *writeback) {
        if (!writeback || writeback->discarded)
            return;
        writeback->discarded = true;
        schedulePendingWork();
    }

    void SynthesisProjectAddOn::pruneDiscardedWritebacks() {
        QList<TaskWriteback *> discarded;
        QSet<ClipRuntime *> runtimes;
        for (auto writeback : std::as_const(m_taskWritebacks)) {
            if (writeback->discarded)
                discarded.append(writeback);
        }
        for (auto writeback : discarded) {
            if (auto runtime = m_clips.value(writeback->clipHandle))
                runtimes.insert(runtime);
            m_taskWritebacks.remove(writeback);
            m_pendingTaskWritebacks.removeAll(QPointer<TaskWriteback>(writeback));
            delete writeback;
        }
        for (auto runtime : runtimes)
            queueFinalizer([this, runtime] { finalizeLanguageWave(runtime); });
    }

    void SynthesisProjectAddOn::discardTaskWritebacks(SynthesisTask *task) {
        if (!task)
            return;
        for (auto writeback : m_taskWritebacks) {
            if (writeback && writeback->task == task)
                discardTaskWriteback(writeback);
        }
    }

    bool SynthesisProjectAddOn::hasUnprocessedWriteback(SynthesisTask *task) const {
        if (!task)
            return false;
        return std::ranges::any_of(m_taskWritebacks, [task](const TaskWriteback *writeback) {
            return writeback && !writeback->discarded && writeback->task == task;
        });
    }

    bool SynthesisProjectAddOn::validateTaskWriteback(const TaskWriteback *writeback) const {
        if (!writeback || !writeback->task || writeback->discarded || documentTransactionActive())
            return false;
        auto runtime = m_clips.value(writeback->clipHandle);
        if (!runtime || !runtime->clip || !runtime->divider || !isManagedClip(runtime->clip))
            return false;
        const auto context = buildSynthesisContext(runtime->clip);
        if (!context || context->architectureId != writeback->pipeline.architecture.id())
            return false;
        if (writeback->scope == TaskWriteback::Language) {
            const auto current = buildLanguageRequest(
                runtime->clip, writeback->piecePosition, writeback->pieceLength,
                writeback->type, *context
            );
            return current.noteHandles == writeback->noteHandles &&
                   sameSynthesisInput(current.request, writeback->request) &&
                   !synthesisPiecesIn(runtime, piecesInRange(runtime->clip, writeback->piecePosition, writeback->pieceLength)).isEmpty();
        }
        auto piece = writeback->piece.data();
        if (!piece || piece->singingClip() != runtime->clip ||
            SynthesisPiecePrivate::get(piece)->revision != writeback->revision ||
            m_pieceTasks.value(piece) != writeback->task ||
            piece->position() != writeback->piecePosition ||
            piece->length() != writeback->pieceLength ||
            !isPieceInSynthesisRange(runtime, piece)) {
            return false;
        }
        const auto current = buildScore(
            windowHandle()->cast<Core::ProjectWindowInterface>(), runtime->clip, piece,
            writeback->pipeline, writeback->type == SynthesisTaskType::Audio,
            writeback->requestedParameters
        );
        if (!current.error.isEmpty() || current.noteHandles != writeback->noteHandles)
            return false;
        SynthesisTaskRequest request;
        request.type = writeback->type;
        request.context = *context;
        request.score = current.score;
        request.displayName = runtime->clip->name();
        return sameSynthesisInput(request, writeback->request);
    }

    void SynthesisProjectAddOn::processTaskWriteback(TaskWriteback *writeback) {
        if (!writeback)
            return;
        if (!validateTaskWriteback(writeback)) {
            if (writeback->discarded || !writeback->queued ||
                (writeback->task && !writeback->task->isFinished()) || documentTransactionActive()) {
                return;
            }
            auto runtime = m_clips.value(writeback->clipHandle);
            if (!runtime || !runtime->clip || !runtime->divider || !isManagedClip(runtime->clip))
                return;
            QList<SynthesisPiece *> recoveryPieces = piecesInRange(
                runtime->clip, writeback->piecePosition, writeback->pieceLength
            );
            auto model = runtime->clip->model();
            for (const auto handle : writeback->noteHandles) {
                auto note = model ? model->find<dspx::Note>(handle) : nullptr;
                if (!note || note->noteSequence() != runtime->clip->notes())
                    continue;
                recoveryPieces.append(piecesInRange(
                    runtime->clip, note->position(), std::max(1, note->length())
                ));
            }
            QSet<SynthesisPiece *> uniqueRecovery(
                recoveryPieces.cbegin(), recoveryPieces.cend()
            );
            if (writeback->scope == TaskWriteback::Piece) {
                QList<SynthesisPiece *> orphanPieces;
                for (auto piece : synthesisPiecesIn(runtime, uniqueRecovery.values())) {
                    const auto owner = m_pieceTasks.value(piece);
                    if (owner && owner != writeback->task &&
                        (!owner->isFinished() || hasUnprocessedWriteback(owner))) {
                        continue;
                    }
                    orphanPieces.append(piece);
                }
                if (!orphanPieces.isEmpty()) {
                    invalidate(
                        runtime, writeback->type, orphanPieces, writeback->options,
                        writeback->requestedParameters
                    );
                }
                updateCounts();
                return;
            }
            for (auto piece : synthesisPiecesIn(runtime, uniqueRecovery.values())) {
                TaskWriteback *coverage{};
                for (auto candidate : m_taskWritebacks) {
                    if (!candidate || candidate->discarded || !candidate->task ||
                        candidate->scope != TaskWriteback::Language ||
                        candidate->clipHandle != runtime->clipHandle ||
                        !rangesOverlap(
                            piece->position(), piece->length(),
                            candidate->piecePosition, candidate->pieceLength
                        )) {
                        continue;
                    }
                    if (!coverage || candidate->type < coverage->type ||
                        (candidate->type == coverage->type &&
                         candidate->task->isActive())) {
                        coverage = candidate;
                    }
                }
                if (coverage) {
                    auto d = SynthesisPiecePrivate::get(piece);
                    synchronizePieceTask(piece, coverage->task);
                    d->currentTaskType = coverage->type;
                    d->taskOptions = coverage->options;
                    d->errorMessage.clear();
                    m_pieceTasks.insert(piece, coverage->task);
                    publishPieceState(piece);
                } else {
                    schedulePieceLanguage(
                        runtime, piece, writeback->type, writeback->options
                    );
                }
            }
            updateCounts();
            return;
        }
        auto runtime = m_clips.value(writeback->clipHandle);
        auto task = writeback->task.data();
        auto piece = writeback->piece.data();
        const auto fail = [this, runtime, piece, writeback, task](const QString &message, const QJsonValue &payload = QJsonValue::Undefined) {
            const auto diagnosticFilePath = task->diagnosticFilePath();
            const auto inputNotes = payload.isUndefined() ? QList<dspx::Handle>{} : writeback->noteHandles;
            if (writeback->scope == TaskWriteback::Language) {
                runtime->languageContinuations.append({
                    writeback->piecePosition,
                    writeback->pieceLength,
                    writeback->options,
                    writeback->pipeline,
                    true,
                    false,
                    message,
                    writeback->type,
                    payload,
                    inputNotes,
                    diagnosticFilePath,
                });
                const auto affectedPieces = synthesisPiecesIn(runtime, piecesInRange(runtime->clip, writeback->piecePosition, writeback->pieceLength));
                for (auto affected : affectedPieces) {
                    for (auto candidate : m_taskWritebacks) {
                        if (!candidate || candidate->discarded ||
                            candidate->scope != TaskWriteback::Language ||
                            candidate->clipHandle != runtime->clipHandle ||
                            !rangesOverlap(
                                affected->position(), affected->length(),
                                candidate->piecePosition, candidate->pieceLength
                            )) {
                            continue;
                        }
                        if (candidate != writeback) {
                            runtime->languageContinuations.append({
                                candidate->piecePosition,
                                candidate->pieceLength,
                                candidate->options,
                                candidate->pipeline,
                                true,
                                false,
                                message,
                                candidate->type,
                                payload,
                                inputNotes,
                                diagnosticFilePath,
                            });
                        }
                        discardTaskWriteback(candidate);
                        if (candidate->task && candidate->task->isQueued())
                            m_taskManager->cancel(candidate->task);
                    }
                    auto d = SynthesisPiecePrivate::get(affected);
                    d->currentTaskType = writeback->type;
                    d->taskOptions = writeback->options;
                    notifyFailure(affected, message, diagnosticFilePath, {}, payload, inputNotes);
                }
                return;
            }
            notifyFailure(piece, message, diagnosticFilePath, {}, payload, inputNotes);
        };
        if (task->state() != SynthesisTask::Succeeded) {
            fail(task->errorMessage().isEmpty() ? tr("Synthesis was canceled") : task->errorMessage(), task->errorPayload());
            return;
        }
        if (!writeback->responseShapeError.isEmpty()) {
            fail(writeback->responseShapeError);
            return;
        }

        auto model = runtime->clip->model();
        QList<dspx::Note *> notes;
        notes.reserve(writeback->noteHandles.size());
        for (const auto handle : writeback->noteHandles) {
            auto note = model->find<dspx::Note>(handle);
            if (!note || note->noteSequence() != runtime->clip->notes())
                return;
            notes.append(note);
        }
        const auto result = task->result();
        switch (writeback->type) {
            case SynthesisTaskType::Pronunciation:
                processPronunciationWriteback(runtime, writeback, notes, result);
                break;
            case SynthesisTaskType::Phoneme:
                processPhonemeWriteback(runtime, writeback, notes, result);
                break;
            case SynthesisTaskType::Duration:
                processDurationWriteback(runtime, writeback, notes, result);
                break;
            case SynthesisTaskType::Parameter:
                processParameterWriteback(runtime, writeback, result);
                break;
            case SynthesisTaskType::Audio:
                processAudioWriteback(runtime, writeback, result);
                break;
        }
        synchronizeContinuationPronunciations(runtime->clip);
    }

    void SynthesisProjectAddOn::processPronunciationWriteback(ClipRuntime *runtime, TaskWriteback *writeback, const QList<dspx::Note *> &notes, const SynthesisTaskResult &result) {
        for (int index = 0; index < notes.size(); ++index) {
            notes.at(index)->setOriginalPronunciation(result.pronunciations.at(index).pronunciation);
        }
        scheduleLanguageRange(
            runtime, writeback->piecePosition, writeback->pieceLength,
            nextStage(writeback->pipeline, SynthesisTaskType::Pronunciation), writeback->options
        );
    }

    void SynthesisProjectAddOn::processPhonemeWriteback(ClipRuntime *runtime, TaskWriteback *writeback, const QList<dspx::Note *> &notes, const SynthesisTaskResult &result) {
        for (int index = 0; index < notes.size(); ++index) {
            DocumentWriter::replacePhonemes(notes.at(index), result.phonemes.at(index), false);
        }
        runtime->languageContinuations.append({
            writeback->piecePosition,
            writeback->pieceLength,
            writeback->options,
            writeback->pipeline,
            false,
            false,
            {},
        });
        const auto next = nextStage(writeback->pipeline, SynthesisTaskType::Phoneme);
        for (auto affected : synthesisPiecesIn(runtime, piecesInRange(runtime->clip, writeback->piecePosition, writeback->pieceLength))) {
            auto d = SynthesisPiecePrivate::get(affected);
            d->state = SynthesisPiece::Queued;
            d->progress = 0;
            d->currentTaskType = next;
            d->errorMessage.clear();
            if (m_pieceTasks.value(affected) == writeback->task) {
                m_pieceTasks.remove(affected);
            }
            publishPieceState(affected);
        }
        updateCounts();
    }

    void SynthesisProjectAddOn::processDurationWriteback(ClipRuntime *runtime, TaskWriteback *writeback, const QList<dspx::Note *> &notes, const SynthesisTaskResult &result) {
        for (int index = 0; index < notes.size(); ++index) {
            DocumentWriter::replacePhonemes(notes.at(index), result.phonemes.at(index), false);
        }
        // Leading padding depends on the timed phonemes and can change the duration input.
        configureDivider(runtime->divider);
        runtime->divider->update();
        const auto changedPieces = synchronizePieces(runtime);
        if (!changedPieces.isEmpty()) {
            invalidate(runtime, SynthesisTaskType::Duration, changedPieces, writeback->options);
        }
        auto piece = writeback->piece.data();
        if (piece && piece->singingClip() == runtime->clip && !changedPieces.contains(piece)) {
            schedulePieceStage(runtime, piece, nextStage(writeback->pipeline, SynthesisTaskType::Duration), writeback->options);
        }
    }

    void SynthesisProjectAddOn::processParameterWriteback(ClipRuntime *runtime, TaskWriteback *writeback, const SynthesisTaskResult &result) {
        if (!ensureParameterNodes(runtime, result.parameters.keys()) || !validateTaskWriteback(writeback)) {
            return;
        }
        writeParameterOrigins(
            windowHandle()->cast<Core::ProjectWindowInterface>(), runtime->clip,
            writeback->piece, result.parameters
        );
        schedulePieceStage(runtime, writeback->piece, nextStage(writeback->pipeline, SynthesisTaskType::Parameter), writeback->options);
    }

    void SynthesisProjectAddOn::processAudioWriteback(ClipRuntime *runtime, TaskWriteback *writeback, const SynthesisTaskResult &result) {
        QString error;
        if (!installAudio(runtime, writeback->piece, result.audioFilePath, &error)) {
            notifyFailure(writeback->piece, error);
        }
    }

    void SynthesisProjectAddOn::processManualRequest(ManualRequest *request) {
        if (!request)
            return;
        if (request->scope == ManualRequest::Project) {
            resynthesizeProject(request->fromType, request->options);
            return;
        }
        auto runtime = m_clips.value(request->clipHandle);
        if (!runtime || !runtime->clip)
            return;
        if (request->scope == ManualRequest::Clip) {
            resynthesizeClip(runtime->clip, request->fromType, request->options);
            return;
        }
        const auto affected = piecesInRange(runtime->clip, request->position, request->length);
        if (affected.isEmpty())
            return;
        for (auto piece : affected)
            resynthesizePiece(piece, request->fromType, request->options);
    }

    void SynthesisProjectAddOn::processCommittedChanges() {
        if (documentTransactionActive()) {
            m_commitPending = true;
            schedulePendingWork();
            return;
        }
        const bool globalCentShiftChanged = std::exchange(m_globalCentShiftPending, false);
        const auto addedClips = synchronizeDocument();
        const QSet<dspx::SingingClip *> addedClipSet(addedClips.cbegin(), addedClips.cend());
        for (auto runtime : m_clips) {
            if (!runtime || !runtime->clip || !runtime->divider || !runtime->watcher) {
                continue;
            }
            synchronizeContinuationPronunciations(runtime->clip);
            if (addedClipSet.contains(runtime->clip))
                continue;
            const bool rebound = std::exchange(runtime->rebound, false);
            const auto clipSequence = runtime->clip->clipSequence();
            const auto track = clipSequence ? clipSequence->track() : nullptr;
            const bool audioTrackChanged = runtime->audioSeries &&
                                           runtime->audioTrackContext != (track ? Audio::TrackAudioContext::of(track) : nullptr);
            const auto currentContext = buildSynthesisContext(runtime->clip);
            const auto currentDefaultLanguage = runtime->clip->defaultLanguage();
            const bool synthesisContextChanged = currentContext != runtime->synthesisContextSnapshot ||
                                                 currentDefaultLanguage != runtime->defaultLanguageSnapshot;
            runtime->synthesisContextSnapshot = currentContext;
            runtime->defaultLanguageSnapshot = currentDefaultLanguage;
            const auto change = runtime->watcher->takeChanges();
            if (!rebound && !audioTrackChanged &&
                !synthesisContextChanged && change.isEmpty() && !globalCentShiftChanged)
                continue;
            SynthesisTaskType from = SynthesisTaskType::Audio;
            if (rebound || synthesisContextChanged || change.contains(dspx::ClipChange::Sources) || change.contains(dspx::ClipChange::Lyric) ||
                change.contains(dspx::ClipChange::Score) || change.contains(dspx::ClipChange::ClipTiming)) {
                from = SynthesisTaskType::Pronunciation;
            } else if (change.contains(dspx::ClipChange::Pronunciation)) {
                from = SynthesisTaskType::Phoneme;
            } else if (change.contains(dspx::ClipChange::Note) || change.contains(dspx::ClipChange::Phoneme)) {
                from = SynthesisTaskType::Duration;
            } else if (change.contains(dspx::ClipChange::Vibrato) || change.contains(dspx::ClipChange::Parameter)) {
                from = SynthesisTaskType::Parameter;
            }
            if (globalCentShiftChanged && from > SynthesisTaskType::Duration) {
                from = SynthesisTaskType::Duration;
            }
            const bool wholeClipAffected = rebound || audioTrackChanged ||
                                           synthesisContextChanged || globalCentShiftChanged ||
                                           change.contains(dspx::ClipChange::ClipTiming) ||
                                           change.contains(dspx::ClipChange::Sources);
            const auto affectedPieces = [this, runtime, &change, wholeClipAffected] {
                // Clip timing and source changes affect every piece even if the content length is zero.
                if (wholeClipAffected || change.ranges().isEmpty()) {
                    return piecesForClip(runtime->clip);
                }
                QList<SynthesisPiece *> result;
                for (const auto &range : change.ranges()) {
                    result.append(piecesInRange(runtime->clip, range.position(), range.length()));
                }
                QSet<SynthesisPiece *> unique(result.cbegin(), result.cend());
                return unique.values();
            };

            const auto oldAffected = affectedPieces();
            QList<QPair<double, double>> invalidatedRanges;
            for (auto piece : oldAffected) {
                if (piece) {
                    invalidatedRanges.append({piece->position(), piece->length()});
                }
            }
            QList<QPair<double, double>> languageTopologyRanges;
            for (const auto &continuation : runtime->languageContinuations) {
                if (continuation.failed)
                    continue;
                for (auto piece : piecesInRange(
                         runtime->clip, continuation.position, continuation.length
                     )) {
                    if (piece)
                        languageTopologyRanges.append({piece->position(), piece->length()});
                }
            }
            for (auto writeback : m_taskWritebacks) {
                if (!writeback || writeback->discarded ||
                    writeback->scope != TaskWriteback::Language ||
                    writeback->clipHandle != runtime->clipHandle) {
                    continue;
                }
                for (auto piece : piecesInRange(
                         runtime->clip, writeback->piecePosition, writeback->pieceLength
                     )) {
                    if (piece)
                        languageTopologyRanges.append({piece->position(), piece->length()});
                }
            }
            std::optional<QStringList> requestedParameters;
            if (from == SynthesisTaskType::Parameter &&
                change.contains(dspx::ClipChange::Parameter) &&
                !change.contains(dspx::ClipChange::Vibrato) &&
                !change.parameterNames().isEmpty()) {
                const auto context = buildSynthesisContext(runtime->clip);
                const auto pipeline = context ? pipelineFor(*context) : SynthesisPipeline{};
                if (!pipeline.architecture.id().isEmpty()) {
                    requestedParameters = downstreamIndirectParameters(pipeline, change.parameterNames());
                }
            }

            configureDivider(runtime->divider);
            runtime->divider->update();
            const auto changedPieces = synchronizePieces(runtime);
            if (!changedPieces.isEmpty() && from > SynthesisTaskType::Duration) {
                from = SynthesisTaskType::Duration;
                requestedParameters.reset();
            }
            auto affected = affectedPieces();
            affected.append(changedPieces);
            for (const auto &[position, length] : invalidatedRanges)
                affected.append(piecesInRange(runtime->clip, position, length));
            QSet<SynthesisPiece *> uniqueAffected(affected.cbegin(), affected.cend());
            affected = uniqueAffected.values();
            for (auto piece : affected) {
                if (piece) {
                    invalidatedRanges.append({piece->position(), piece->length()});
                }
            }
            for (const auto &[position, length] : languageTopologyRanges)
                affected.append(piecesInRange(runtime->clip, position, length));
            uniqueAffected = QSet<SynthesisPiece *>(affected.cbegin(), affected.cend());
            affected = uniqueAffected.values();
            if (from <= SynthesisTaskType::Parameter) {
                clearParameterOrigins(runtime->clip, invalidatedRanges, requestedParameters);
            }
            invalidate(runtime, from, affected, {}, requestedParameters);
            QList<SynthesisPiece *> idlePieces;
            for (auto piece : synthesisPiecesForClip(runtime)) {
                if (piece && piece->state() == SynthesisPiece::Idle)
                    idlePieces.append(piece);
            }
            if (!idlePieces.isEmpty())
                invalidate(runtime, SynthesisTaskType::Pronunciation, idlePieces, {});
            finalizeLanguageWave(runtime);
        }
        for (auto clip : addedClips)
            resynthesizeClip(clip, SynthesisTaskType::Pronunciation, {});
        updatePriorities();
    }

    void SynthesisProjectAddOn::finalizeLanguageWave(ClipRuntime *runtime) {
        if (!runtime || m_clips.value(runtime->clipHandle) != runtime ||
            !runtime->clip || !runtime->divider || documentTransactionActive()) {
            return;
        }
        const bool hasActiveLanguageTask = std::ranges::any_of(
            m_taskWritebacks, [this, runtime](const TaskWriteback *writeback) {
                return writeback && !writeback->discarded && writeback->task &&
                       writeback->scope == TaskWriteback::Language &&
                       writeback->clipHandle == runtime->clipHandle &&
                       !synthesisPiecesIn(runtime, piecesInRange(
                           runtime->clip, writeback->piecePosition, writeback->pieceLength
                       )).isEmpty();
            }
        );
        if (hasActiveLanguageTask || runtime->languageContinuations.isEmpty()) {
            return;
        }

        const auto continuations = std::exchange(
            runtime->languageContinuations, QList<ClipRuntime::LanguageContinuation>{}
        );
        const bool hasSuccessfulPhoneme = std::ranges::any_of(
            continuations, [](const ClipRuntime::LanguageContinuation &continuation) {
                return !continuation.failed;
            }
        );
        QSet<SynthesisPiece *> changedPieces;
        if (hasSuccessfulPhoneme) {
            configureDivider(runtime->divider);
            runtime->divider->update();
            const auto changed = synchronizePieces(runtime);
            changedPieces = QSet<SynthesisPiece *>(changed.cbegin(), changed.cend());
        }

        for (auto piece : synthesisPiecesForClip(runtime)) {
            const bool topologyChanged = changedPieces.contains(piece);
            const ClipRuntime::LanguageContinuation *successful{};
            const ClipRuntime::LanguageContinuation *failed{};
            for (const auto &continuation : continuations) {
                if (!rangesOverlap(
                        piece->position(), piece->length(),
                        continuation.position, continuation.length
                    )) {
                    continue;
                }
                if (continuation.failed || continuation.canceled) {
                    failed = &continuation;
                } else {
                    successful = &continuation;
                }
            }
            if (topologyChanged && !successful && !failed) {
                double nearestDistance = std::numeric_limits<double>::max();
                const double pieceEnd = piece->position() + piece->length();
                const ClipRuntime::LanguageContinuation *nearest{};
                for (const auto &continuation : continuations) {
                    const double continuationEnd = continuation.position + continuation.length;
                    const double distance = pieceEnd <= continuation.position
                                                ? continuation.position - pieceEnd
                                            : continuationEnd <= piece->position()
                                                ? piece->position() - continuationEnd
                                                : 0.0;
                    if (distance < nearestDistance) {
                        nearestDistance = distance;
                        nearest = &continuation;
                    }
                }
                if (nearest && (nearest->failed || nearest->canceled)) {
                    failed = nearest;
                } else {
                    successful = nearest;
                }
            }
            if (failed) {
                m_pieceTasks.remove(piece);
                if (failed->errorMessage.isEmpty()) {
                    auto d = SynthesisPiecePrivate::get(piece);
                    ++d->revision;
                    d->state = SynthesisPiece::Stale;
                    d->errorMessage.clear();
                    removeAudio(piece);
                    publishPieceState(piece);
                } else {
                    auto d = SynthesisPiecePrivate::get(piece);
                    d->currentTaskType = failed->failedType;
                    d->taskOptions = failed->options;
                    notifyFailure(piece, failed->errorMessage, failed->diagnosticFilePath, {}, failed->errorPayload, failed->errorInputNotes);
                }
                continue;
            }
            if (!successful) {
                continue;
            }
            const auto next = nextStage(successful->pipeline, SynthesisTaskType::Phoneme);
            schedulePieceStage(runtime, piece, next, successful->options);
        }
        updatePriorities();
        updateCounts();
    }

}

#include "moc_SynthesisProjectAddOn.cpp"
