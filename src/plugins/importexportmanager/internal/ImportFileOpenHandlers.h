// SPDX-FileCopyrightText: Team OpenVPI
// SPDX-License-Identifier: Apache-2.0

#ifndef DIFFSCOPE_IMPORT_EXPORT_MANAGER_IMPORTFILEOPENHANDLERS_H
#define DIFFSCOPE_IMPORT_EXPORT_MANAGER_IMPORTFILEOPENHANDLERS_H

#include <QPointer>

#include <coreplugin/IFileOpenHandler.h>

#include <importexportmanager/FileConverter.h>

namespace ImportExportManager::Internal {

    class ImportProjectFileOpenHandler : public Core::IFileOpenHandler {
        Q_OBJECT
    public:
        explicit ImportProjectFileOpenHandler(FileConverter *converter, QObject *parent = nullptr);
        ~ImportProjectFileOpenHandler() override;

        Core::FileOpenMatch match(const QStringList &filePaths, const Core::FileOpenContext &context) const override;
        void open(const QStringList &filePaths, const Core::FileOpenContext &context) override;

    private:
        QPointer<FileConverter> m_converter;
    };

    class ImportTracksFileOpenHandler : public Core::IFileOpenHandler {
        Q_OBJECT
    public:
        explicit ImportTracksFileOpenHandler(FileConverter *converter, QObject *parent = nullptr);
        ~ImportTracksFileOpenHandler() override;

        Core::FileOpenMatch match(const QStringList &filePaths, const Core::FileOpenContext &context) const override;
        void open(const QStringList &filePaths, const Core::FileOpenContext &context) override;

    private:
        QPointer<FileConverter> m_converter;
    };

}

#endif // DIFFSCOPE_IMPORT_EXPORT_MANAGER_IMPORTFILEOPENHANDLERS_H
