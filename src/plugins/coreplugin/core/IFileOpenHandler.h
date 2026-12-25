// SPDX-FileCopyrightText: Team OpenVPI
// SPDX-License-Identifier: Apache-2.0

#ifndef DIFFSCOPE_COREPLUGIN_IFILEOPENHANDLER_H
#define DIFFSCOPE_COREPLUGIN_IFILEOPENHANDLER_H

#include <QObject>
#include <QScopedPointer>
#include <QSet>
#include <QStringList>

#include <coreplugin/FileOpenContext.h>
#include <coreplugin/FileOpenMatch.h>
#include <coreplugin/coreglobal.h>

namespace Core {

    class IFileOpenHandlerPrivate;

    class CORE_EXPORT IFileOpenHandler : public QObject {
        Q_OBJECT
        Q_DECLARE_PRIVATE(IFileOpenHandler)
    public:
        explicit IFileOpenHandler(QObject *parent = nullptr);
        ~IFileOpenHandler() override;

        virtual FileOpenMatch match(const QStringList &filePaths, const FileOpenContext &context) const = 0;
        virtual void open(const QStringList &filePaths, const FileOpenContext &context) = 0;

    private:
        QScopedPointer<IFileOpenHandlerPrivate> d_ptr;
    };

}

#endif // DIFFSCOPE_COREPLUGIN_IFILEOPENHANDLER_H
