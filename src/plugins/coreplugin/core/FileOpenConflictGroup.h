// SPDX-FileCopyrightText: Team OpenVPI
// SPDX-License-Identifier: Apache-2.0

#ifndef DIFFSCOPE_COREPLUGIN_FILEOPENCONFLICTGROUP_H
#define DIFFSCOPE_COREPLUGIN_FILEOPENCONFLICTGROUP_H

#include <QList>
#include <QStringList>

#include <coreplugin/FileOpenOption.h>
#include <coreplugin/coreglobal.h>

namespace Core {

    struct CORE_EXPORT FileOpenConflictGroup {
        QList<qsizetype> fileIndexes;
        QStringList filePaths;
        QList<FileOpenOption> options;
    };

}

#endif // DIFFSCOPE_COREPLUGIN_FILEOPENCONFLICTGROUP_H
