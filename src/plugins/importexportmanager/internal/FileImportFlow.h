// SPDX-FileCopyrightText: Team OpenVPI
// SPDX-License-Identifier: Apache-2.0

#ifndef DIFFSCOPE_IMPORT_EXPORT_MANAGER_FILEIMPORTFLOW_H
#define DIFFSCOPE_IMPORT_EXPORT_MANAGER_FILEIMPORTFLOW_H

#include <QCoreApplication>
#include <QString>

class QWindow;

namespace opendspx {
    struct Model;
}

namespace Core {
    class ProjectWindowInterface;
    class WindowInterface;
}

namespace ImportExportManager {

    class FileConverter;

    namespace Internal {

        class FileImportFlow {
            Q_DECLARE_TR_FUNCTIONS(ImportExportManager::Internal::FileImportFlow)
        public:
            static bool importToModel(FileConverter *converter, const QString &path, QWindow *parentWindow, opendspx::Model &model);
            static void presentImportedProject(const opendspx::Model &model, const QString &path, QWindow *parentWindow, Core::WindowInterface *targetWindow);
            static void importTracksFromModel(const opendspx::Model &model, Core::ProjectWindowInterface *projectWindow);
            static bool importAsNewProject(FileConverter *converter, const QString &path, QWindow *parentWindow, Core::WindowInterface *targetWindow = nullptr);
            static bool importTracks(FileConverter *converter, const QString &path, Core::ProjectWindowInterface *projectWindow);
        };

    }

}

#endif // DIFFSCOPE_IMPORT_EXPORT_MANAGER_FILEIMPORTFLOW_H
