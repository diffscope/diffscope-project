// SPDX-FileCopyrightText: Team OpenVPI
// SPDX-License-Identifier: Apache-2.0

#ifndef DIFFSCOPE_COREPLUGIN_FILEOPENDISPATCHER_H
#define DIFFSCOPE_COREPLUGIN_FILEOPENDISPATCHER_H

#include <qqmlintegration.h>

#include <QList>
#include <QObject>
#include <QScopedPointer>
#include <QStringList>
#include <QUrl>

#include <coreplugin/FileOpenPlan.h>
#include <coreplugin/coreglobal.h>

class QWindow;

namespace Core {

    namespace Internal {
        class CorePlugin;
    }

    class IFileOpenHandler;
    class IFileOpenSelector;
    class FileOpenDispatcherPrivate;

    class CORE_EXPORT FileOpenDispatcher : public QObject {
        Q_OBJECT
        QML_ELEMENT
        QML_UNCREATABLE("")
        Q_DECLARE_PRIVATE(FileOpenDispatcher)
    public:
        explicit FileOpenDispatcher(QObject *parent = nullptr);
        ~FileOpenDispatcher() override;

        bool registerHandler(IFileOpenHandler *handler);
        bool unregisterHandler(IFileOpenHandler *handler);

        void setDefaultSelector(IFileOpenSelector *selector);
        IFileOpenSelector *defaultSelector() const;

        Q_INVOKABLE void openFiles(const QStringList &filePaths, QWindow *parentWindow = nullptr);
        Q_INVOKABLE FileOpenPlan *prepareDrop(const QList<QUrl> &urls, QWindow *parentWindow = nullptr);

    private:
        void setReady(bool ready);

        QScopedPointer<FileOpenDispatcherPrivate> d_ptr;

        friend class FileOpenPlan;
        friend class Internal::CorePlugin;
    };

}

#endif // DIFFSCOPE_COREPLUGIN_FILEOPENDISPATCHER_H
