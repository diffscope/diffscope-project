// SPDX-FileCopyrightText: Team OpenVPI
// SPDX-License-Identifier: Apache-2.0

#ifndef DIFFSCOPE_COREPLUGIN_PROJECTFILEOPENHANDLER_H
#define DIFFSCOPE_COREPLUGIN_PROJECTFILEOPENHANDLER_H

#include <coreplugin/IFileOpenHandler.h>

namespace Core::Internal {

    class ProjectFileOpenHandler : public IFileOpenHandler {
        Q_OBJECT
    public:
        explicit ProjectFileOpenHandler(QObject *parent = nullptr);
        ~ProjectFileOpenHandler() override;

        FileOpenMatch match(const QStringList &filePaths, const FileOpenContext &context) const override;
        void open(const QStringList &filePaths, const FileOpenContext &context) override;
    };

    class ExternalProjectFileOpenHandler : public IFileOpenHandler {
        Q_OBJECT
    public:
        explicit ExternalProjectFileOpenHandler(QObject *parent = nullptr);
        ~ExternalProjectFileOpenHandler() override;

        FileOpenMatch match(const QStringList &filePaths, const FileOpenContext &context) const override;
        void open(const QStringList &filePaths, const FileOpenContext &context) override;
    };

}

#endif // DIFFSCOPE_COREPLUGIN_PROJECTFILEOPENHANDLER_H
