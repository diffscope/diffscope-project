// SPDX-FileCopyrightText: Team OpenVPI
// SPDX-License-Identifier: Apache-2.0

#ifndef DIFFSCOPE_COREPLUGIN_FILEOPENSELECTIONREQUEST_P_H
#define DIFFSCOPE_COREPLUGIN_FILEOPENSELECTIONREQUEST_P_H

#include <coreplugin/FileOpenSelectionRequest.h>

#include <functional>

namespace Core {

    class FileOpenSelectionRequestPrivate {
        Q_DECLARE_PUBLIC(FileOpenSelectionRequest)
    public:
        FileOpenSelectionRequest *q_ptr = nullptr;
        FileOpenContext context;
        QList<FileOpenConflictGroup> conflictGroups;
        bool active = true;
        std::function<void(const QList<int> &)> accepted;
        std::function<void()> canceled;
    };

}

#endif // DIFFSCOPE_COREPLUGIN_FILEOPENSELECTIONREQUEST_P_H
