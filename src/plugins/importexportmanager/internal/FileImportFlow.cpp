// SPDX-FileCopyrightText: Team OpenVPI
// SPDX-License-Identifier: Apache-2.0

#include "FileImportFlow.h"

#include <QFileInfo>
#include <QLoggingCategory>
#include <QPointer>
#include <QWindow>

#include <CoreApi/runtimeinterface.h>

#include <opendspx/model.h>

#include <SVSCraftQuick/MessageBox.h>

#include <coreplugin/CoreInterface.h>
#include <coreplugin/ProjectWindowInterface.h>
#include <coreplugin/SingerSettings.h>

#include <dspxmodelORM/Model.h>
#include <dspxmodelORM/TempoSequence.h>
#include <dspxmodelORM/TimeSignatureSequence.h>
#include <dspxmodelORM/Track.h>
#include <dspxmodelORM/TrackList.h>
#include <dspxproject/Document.h>
#include <dspxproject/ProjectDocumentContext.h>
#include <dspxproject/ProjectLifecycleScenario.h>
#include <importexportmanager/FileConverter.h>
#include <importexportmanager/internal/DspxFileImporter.h>
#include <transactional/TransactionController.h>

namespace ImportExportManager::Internal {

    Q_STATIC_LOGGING_CATEGORY(lcFileImportFlow, "diffscope.importexportmanager.fileimportflow")

    bool FileImportFlow::importToModel(FileConverter *converter, const QString &path, QWindow *parentWindow, opendspx::Model &model) {
        if (!converter || path.isEmpty()) {
            return false;
        }
        if (!converter->execImport(path, model, parentWindow)) {
            qCInfo(lcFileImportFlow) << "Import failed or canceled";
            return false;
        }
        if (!qobject_cast<DspxFileImporter *>(converter)) {
            const auto sources = Core::SingerSettings::defaultSinger().toOpenDSPX();
            if (sources) {
                for (const auto &track : model.content.tracks) {
                    for (const auto &clip : track.clips) {
                        if (!clip || clip->type != opendspx::Clip::Type::Singing) {
                            continue;
                        }
                        auto &singingClip = static_cast<opendspx::SingingClip &>(*clip);
                        if (!singingClip.sources) {
                            singingClip.sources = sources;
                        }
                    }
                }
            }
        }
        return true;
    }

    void FileImportFlow::presentImportedProject(const opendspx::Model &model, const QString &path, QWindow *parentWindow, Core::WindowInterface *targetWindow) {
        auto *scenario = Core::CoreInterface::projectLifecycleScenario();
        const auto name = QFileInfo(path).baseName() + QStringLiteral(".dspx");
        if (auto *project = qobject_cast<Core::ProjectWindowInterface *>(targetWindow); project && !project->isManaged()) {
            scenario->newProjectFromModelForWindow(project->projectDocumentContext(), model, name, parentWindow);
        } else {
            scenario->newProjectFromModel(model, name, parentWindow);
        }
    }

    void FileImportFlow::importTracksFromModel(const opendspx::Model &importedModel, Core::ProjectWindowInterface *projectWindow) {
        if (!projectWindow) {
            return;
        }
        const QPointer<Core::ProjectWindowInterface> projectGuard(projectWindow);
        auto document = projectWindow->projectDocumentContext()->document();
        Core::TransactionController::ScopedReadLock readLock(document->transactionController());
        if (!readLock) {
            qCWarning(lcFileImportFlow) << "Could not acquire a document read lock.";
            projectWindow->sendOperationConflictNotification();
            return;
        }
        auto model = document->model();
        auto trackList = model->tracks();
        const bool replaceTimeline = SVS::MessageBox::question(
                                         Core::RuntimeInterface::qmlEngine(),
                                         projectWindow->window(),
                                         tr("Replace tempo and time signature"),
                                         tr("Do you want to replace the current tempo and time signature with those from the imported file?")
                                     ) == SVS::SVSCraft::Yes;

        if (!readLock) {
            return;
        }
        readLock.release();
        document->transactionController()->beginScopedTransaction(
            tr("Importing %Ln track(s)", nullptr, static_cast<int>(importedModel.content.tracks.size())),
            [&importedModel, model, trackList, replaceTimeline] {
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
            },
            [projectGuard] {
                qCWarning(lcFileImportFlow) << "Failed to import tracks because the transaction could not start.";
                if (projectGuard) {
                    projectGuard->sendOperationConflictNotification();
                }
            }
        );
    }

    bool FileImportFlow::importAsNewProject(FileConverter *converter, const QString &path, QWindow *parentWindow, Core::WindowInterface *targetWindow) {
        opendspx::Model model;
        if (!importToModel(converter, path, parentWindow, model)) {
            return false;
        }
        presentImportedProject(model, path, parentWindow, targetWindow);
        return true;
    }

    bool FileImportFlow::importTracks(FileConverter *converter, const QString &path, Core::ProjectWindowInterface *projectWindow) {
        if (!projectWindow) {
            return false;
        }
        opendspx::Model model;
        if (!importToModel(converter, path, projectWindow->window(), model)) {
            return false;
        }
        importTracksFromModel(model, projectWindow);
        return true;
    }

}
