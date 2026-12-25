// SPDX-FileCopyrightText: Team OpenVPI
// SPDX-License-Identifier: Apache-2.0

#ifndef DIFFSCOPE_COREPLUGIN_FILEOPENSELECTIONREQUEST_H
#define DIFFSCOPE_COREPLUGIN_FILEOPENSELECTIONREQUEST_H

#include <QList>
#include <QObject>
#include <QScopedPointer>

#include <coreplugin/FileOpenConflictGroup.h>
#include <coreplugin/FileOpenContext.h>
#include <coreplugin/coreglobal.h>

namespace Core {

    class FileOpenDispatcherPrivate;
    class FileOpenSelectionRequestPrivate;

    class CORE_EXPORT FileOpenSelectionRequest : public QObject {
        Q_OBJECT
        Q_DECLARE_PRIVATE(FileOpenSelectionRequest)
        Q_PROPERTY(bool active READ isActive NOTIFY activeChanged)
    public:
        ~FileOpenSelectionRequest() override;

        FileOpenContext context() const;
        QList<FileOpenConflictGroup> conflictGroups() const;
        bool isActive() const;

        Q_INVOKABLE void accept(const QList<int> &selectedOptionIndexes);
        Q_INVOKABLE void cancel();

    Q_SIGNALS:
        void activeChanged();
        void canceled();

    private:
        explicit FileOpenSelectionRequest(FileOpenSelectionRequestPrivate &d, QObject *parent = nullptr);
        QScopedPointer<FileOpenSelectionRequestPrivate> d_ptr;

        friend class FileOpenDispatcherPrivate;
    };

}

#endif // DIFFSCOPE_COREPLUGIN_FILEOPENSELECTIONREQUEST_H
