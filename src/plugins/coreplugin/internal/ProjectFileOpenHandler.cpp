// SPDX-FileCopyrightText: Team OpenVPI
// SPDX-License-Identifier: Apache-2.0

#include "ProjectFileOpenHandler.h"

#include <QPointer>
#include <QWindow>

#include <coreplugin/CoreInterface.h>
#include <coreplugin/ProjectWindowInterface.h>
#include <dspxproject/ProjectLifecycleScenario.h>

namespace Core::Internal {

    ProjectFileOpenHandler::ProjectFileOpenHandler(QObject *parent) : IFileOpenHandler(parent) {
    }

    ProjectFileOpenHandler::~ProjectFileOpenHandler() = default;

    FileOpenMatch ProjectFileOpenHandler::match(const QStringList &filePaths, const FileOpenContext &) const {
        FileOpenMatch result;
        for (qsizetype index = 0; index < filePaths.size(); ++index) {
            if (filePaths.at(index).endsWith(QStringLiteral(".dspx"), Qt::CaseInsensitive)) {
                result.indexes.insert(index);
            }
        }
        if (!result.indexes.isEmpty()) {
            result.title = tr("Open Project");
            result.description = tr("Open the project file in a project window");
            result.rank = FileOpenMatchRank::Primary;
        }
        return result;
    }

    void ProjectFileOpenHandler::open(const QStringList &filePaths, const FileOpenContext &context) {
        const QPointer<QWindow> parent(context.parentWindow());
        auto *scenario = CoreInterface::projectLifecycleScenario();
        auto *projectWindow = qobject_cast<ProjectWindowInterface *>(context.windowInterface());
        for (const auto &path : filePaths) {
            if (context.origin() == FileOpenOrigin::Drop && filePaths.size() == 1 && projectWindow && !projectWindow->isManaged()) {
                scenario->openProjectForWindow(projectWindow->projectDocumentContext(), path, parent);
            } else {
                scenario->openProject(path, parent);
            }
        }
    }

    ExternalProjectFileOpenHandler::ExternalProjectFileOpenHandler(QObject *parent) : IFileOpenHandler(parent) {
    }

    ExternalProjectFileOpenHandler::~ExternalProjectFileOpenHandler() = default;

    FileOpenMatch ExternalProjectFileOpenHandler::match(const QStringList &filePaths, const FileOpenContext &context) const {
        FileOpenMatch result;
        if (context.origin() != FileOpenOrigin::External) {
            return result;
        }
        for (qsizetype index = 0; index < filePaths.size(); ++index) {
            result.indexes.insert(index);
        }
        if (!result.indexes.isEmpty()) {
            result.title = tr("Open as Project");
            result.description = tr("Open the file as a project");
            result.rank = FileOpenMatchRank::CatchAll;
        }
        return result;
    }

    void ExternalProjectFileOpenHandler::open(const QStringList &filePaths, const FileOpenContext &context) {
        auto *scenario = CoreInterface::projectLifecycleScenario();
        const QPointer<QWindow> parent(context.parentWindow());
        for (qsizetype index = 0; index < filePaths.size(); ++index) {
            scenario->openProject(filePaths.at(index), parent);
        }
    }

}

#include "moc_ProjectFileOpenHandler.cpp"
