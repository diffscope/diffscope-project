// SPDX-FileCopyrightText: Team OpenVPI
// SPDX-License-Identifier: Apache-2.0

#include "FileImportExportAddOn.h"

#include <algorithm>
#include <iterator>
#include <ranges>
#include <vector>

#include <QDir>
#include <QEventLoop>
#include <QFileInfo>
#include <QLoggingCategory>
#include <QPointer>
#include <QQmlComponent>
#include <QWindow>
#include <QFileDialog>
#include <QSettings>
#include <QStandardPaths>

#include <CoreApi/filelocker.h>
#include <CoreApi/runtimeinterface.h>

#include <QAKCore/actioncontext.h>
#include <QAKQuick/quickpresentation.h>

#include <opendspx/model.h>

#include <SVSCraftQuick/MessageBox.h>

#include <dspxmodelORM/Model.h>
#include <dspxmodelORM/TempoSequence.h>
#include <dspxmodelORM/TimeSignatureSequence.h>
#include <dspxmodelORM/Track.h>
#include <dspxmodelORM/TrackList.h>

#include <coreplugin/CoreInterface.h>
#include <coreplugin/HomeWindowInterface.h>
#include <coreplugin/ProjectWindowInterface.h>
#include <coreplugin/SingerSettings.h>
#include <dspxproject/ProjectDocumentContext.h>
#include <dspxproject/ProjectLifecycleScenario.h>
#include <dspxproject/Document.h>

#include <importexportmanager/ConverterCollection.h>
#include <importexportmanager/FileConverter.h>
#include <importexportmanager/internal/DspxFileImporter.h>

#include <transactional/TransactionController.h>

namespace ImportExportManager::Internal {

    Q_STATIC_LOGGING_CATEGORY(lcFileImportExportAddOn, "diffscope.importexportmanager.fileimportexportaddOn")

    FileImportExportAddOn::FileImportExportAddOn(QObject *parent) : WindowInterfaceAddOn(parent) {
    }

    FileImportExportAddOn::~FileImportExportAddOn() = default;

    void FileImportExportAddOn::initialize() {
        auto windowInterface = windowHandle()->cast<Core::ActionWindowInterfaceBase>();
        {
            QQmlComponent component(Core::RuntimeInterface::qmlEngine(), "DiffScope.ImportExportManager", "ImportActions");
            if (component.isError()) {
                qFatal() << component.errorString();
            }
            auto o = component.createWithInitialProperties({
                {"addOn", QVariant::fromValue(this)},
            });
            if (!o) {
                qFatal() << component.errorString();
            }
            o->setParent(this);
            o->setProperty("context", QVariant::fromValue(windowInterface->actionContext()));
        }
        {
            QQmlComponent component(Core::RuntimeInterface::qmlEngine(), "DiffScope.ImportExportManager", "ImportPanel", this);
            if (component.isError()) {
                qFatal() << component.errorString();
            }
            auto o = component.createWithInitialProperties({
                {"addOn", QVariant::fromValue(this)},
            }, component.creationContext());
            if (!o) {
                qFatal() << component.errorString();
            }
            o->setParent(this);
            QAK::registerQuickComponent(windowInterface->actionContext(), QStringLiteral("org.diffscope.importexportmanager.panel.import"),
                                    o->property("importPanelComponent").value<QQmlComponent *>(), this);
        }
        if (qobject_cast<Core::ProjectWindowInterface *>(windowInterface)) {
            QQmlComponent component(Core::RuntimeInterface::qmlEngine(), "DiffScope.ImportExportManager", "ProjectImportExportActions");
            if (component.isError()) {
                qFatal() << component.errorString();
            }
            auto o = component.createWithInitialProperties({
                {"addOn", QVariant::fromValue(this)},
            });
            if (!o) {
                qFatal() << component.errorString();
            }
            o->setParent(this);
            o->setProperty("context", QVariant::fromValue(windowInterface->actionContext()));
        }
    }

    void FileImportExportAddOn::extensionsInitialized() {
    }

    bool FileImportExportAddOn::delayedInitialize() {
        return WindowInterfaceAddOn::delayedInitialize();
    }

    QList<FileConverter *> FileImportExportAddOn::importConverters(const QString &path) {
        auto converters = ConverterCollection::fileConverters();

        auto filtered = converters | std::views::filter([&](const FileConverter *converter) {
            if (converter->mode() != FileConverter::Import) {
                return false;
            }

            if (path.isEmpty()) {
                return true;
            }

            const auto filters = converter->heuristicFilters();
            return !filters.isEmpty() && QDir::match(filters, QFileInfo(path).fileName());
        });

        QList imports(filtered.begin(), filtered.end());

        if (!path.isEmpty()) {
            std::ranges::stable_sort(imports, [](const FileConverter *a, const FileConverter *b) {
                return a->heuristicPriority() < b->heuristicPriority();
            });
        }

        return imports;
    }

    QList<FileConverter *> FileImportExportAddOn::exportConverters() {
        auto converters = ConverterCollection::fileConverters();
        auto filtered = converters | std::views::filter([&](const FileConverter *converter) {
            return converter->mode() == FileConverter::Export;
        });
        return QList(filtered.begin(), filtered.end());
    }

    void FileImportExportAddOn::execImport(FileConverter *converter) const {
        qCInfo(lcFileImportExportAddOn) << "Exec import" << converter << converter->name();
        const QPointer<Core::WindowInterface> origin(windowHandle());
        opendspx::Model model;
        QString path;
        if (!execImportToModel(converter, model, path) || !origin) {
            return;
        }
        auto *scenario = Core::CoreInterface::projectLifecycleScenario();
        const auto name = QFileInfo(path).baseName() + QStringLiteral(".dspx");
        auto *window = origin->window();
        if (auto *project = qobject_cast<Core::ProjectWindowInterface *>(origin.data()); project && !project->isManaged())
            scenario->newProjectFromModelForWindow(project->projectDocumentContext(), model, name, window);
        else
            scenario->newProjectFromModel(model, name, window);
    }

    void FileImportExportAddOn::execImportTracks(FileConverter *converter) const {
        qCInfo(lcFileImportExportAddOn) << "Exec import tracks" << converter << converter->name();
        opendspx::Model importedModel;
        QString path;
        if (!execImportToModel(converter, importedModel, path)) {
            return;
        }

        Q_ASSERT(qobject_cast<Core::ProjectWindowInterface *>(windowHandle()));
        auto projectWindow = windowHandle()->cast<Core::ProjectWindowInterface>();
        auto document = projectWindow->projectDocumentContext()->document();
        Core::TransactionController::ScopedReadLock readLock(document->transactionController());
        if (!readLock) {
            qCWarning(lcFileImportExportAddOn) << "Could not acquire a document read lock.";
            projectWindow->sendOperationConflictNotification();
            return;
        }
        auto model = document->model();
        auto trackList = model->tracks();
        const bool replaceTimeline = SVS::MessageBox::question(
                                         Core::RuntimeInterface::qmlEngine(),
                                         windowHandle()->window(),
                                         tr("Replace tempo and time signature"),
                                         tr("Do you want to replace the current tempo and time signature with those from the imported file?")
                                     ) == SVS::SVSCraft::Yes;

        if (!readLock)
            return;
        readLock.release();
        document->transactionController()->beginScopedTransaction(tr("Importing tracks"), [=, &importedModel] {
            if (replaceTimeline) {
                model->tempos()->fromOpenDSPX(importedModel.content.timeline.tempos);
                model->timeSignatures()->fromOpenDSPX(importedModel.content.timeline.timeSignatures);
            }

            const int insertionIndex = trackList->size();
            int offset = 0;
            for (const auto &trackData : importedModel.content.tracks) {
                auto track = model->createTrack();
                track->fromOpenDSPX(trackData);
                if (!trackList->insertItem(insertionIndex + offset, track)) {
                    model->destroyItem(track);
                    return false;
                }
                ++offset;
            }
            return true;
        }, [projectWindow] {
            qCWarning(lcFileImportExportAddOn) << "Failed to import tracks because the transaction could not start.";
            projectWindow->sendOperationConflictNotification();
        });
    }

    bool FileImportExportAddOn::execImportToModel(FileConverter *converter, opendspx::Model &model, QString &path) const {
        const QPointer<QWindow> parentWindow(windowHandle()->window());
        if (!converter->runPreExecCheck()) {
            qCInfo(lcFileImportExportAddOn) << "Import pre-exec check failed";
            return false;
        }
        auto state = Core::RuntimeInterface::state();
        state->beginGroup(QStringLiteral("org.diffscope.importexportmanager.fileDialog"));
        auto defaultDir = state->value(QStringLiteral("defaultImportExportDir"), QStandardPaths::writableLocation(QStandardPaths::DocumentsLocation)).toString();
        state->endGroup();
        path = QFileDialog::getOpenFileName(nullptr, tr("Import File"), defaultDir, converter->fileDialogFilters().join(";;"));
        if (path.isEmpty()) {
            qCInfo(lcFileImportExportAddOn) << "Import canceled: file not selected";
            return false;
        }
        state->beginGroup(QStringLiteral("org.diffscope.importexportmanager.fileDialog"));
        state->setValue(QStringLiteral("defaultImportExportDir"), QFileInfo(path).absolutePath());
        state->endGroup();
        if (!parentWindow || !converter->execImport(path, model, parentWindow)) {
            qCInfo(lcFileImportExportAddOn) << "Import failed or canceled";
            return false;
        }
        if (!qobject_cast<DspxFileImporter *>(converter)) {
            const auto sources = Core::SingerSettings::defaultSinger().toOpenDSPX();
            if (sources) {
                for (const auto &track : model.content.tracks) {
                    for (const auto &clip : track.clips) {
                        if (!clip || clip->type != opendspx::Clip::Type::Singing)
                            continue;
                        auto &singingClip = static_cast<opendspx::SingingClip &>(*clip);
                        if (!singingClip.sources)
                            singingClip.sources = sources;
                    }
                }
            }
        }
        return true;
    }

    void FileImportExportAddOn::execExport(FileConverter *converter) const {
        qCInfo(lcFileImportExportAddOn) << "Exec export" << converter << converter->name() << "from window" << windowHandle();
        if (!converter->runPreExecCheck()) {
            qCInfo(lcFileImportExportAddOn) << "Export pre-exec check failed";
            return;
        }
        Q_ASSERT(qobject_cast<Core::ProjectWindowInterface *>(windowHandle()));
        auto projectDocumentContext = windowHandle()->cast<Core::ProjectWindowInterface>()->projectDocumentContext();
        auto model = projectDocumentContext->document()->model()->toOpenDSPX();
        auto state = Core::RuntimeInterface::state();
        state->beginGroup(QStringLiteral("org.diffscope.importexportmanager.fileDialog"));
        auto defaultDir = state->value(QStringLiteral("defaultImportExportDir"), QStandardPaths::writableLocation(QStandardPaths::DocumentsLocation)).toString();
        state->endGroup();
        auto fileLocker = projectDocumentContext->fileLocker();
        auto defaultFileName = fileLocker ? fileLocker->path() : QString();
        if (defaultFileName.isEmpty()) {
            defaultFileName = projectDocumentContext->defaultDocumentName();
        }
        auto defaultPath = QDir(defaultDir).filePath(QFileInfo(defaultFileName).baseName());
        auto path = QFileDialog::getSaveFileName(nullptr, tr("Export File"), defaultPath, converter->fileDialogFilters().join(";;"));
        if (path.isEmpty()) {
            qCInfo(lcFileImportExportAddOn) << "Export canceled: file not selected";
            return;
        }
        state->beginGroup(QStringLiteral("org.diffscope.importexportmanager.fileDialog"));
        state->setValue(QStringLiteral("defaultImportExportDir"), QFileInfo(path).absolutePath());
        state->endGroup();
        if (!converter->execExport(path, model, windowHandle()->window())) {
            qCInfo(lcFileImportExportAddOn) << "Export failed or canceled";
            return;
        }
    }

    bool FileImportExportAddOn::isHomeWindow() const {
        return static_cast<bool>(qobject_cast<Core::HomeWindowInterface *>(windowHandle()));
    }

}

#include "moc_FileImportExportAddOn.cpp"
