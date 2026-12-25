// SPDX-FileCopyrightText: Team OpenVPI
// SPDX-License-Identifier: Apache-2.0

#ifndef DIFFSCOPE_COREPLUGIN_FILEOPENDISPATCHER_P_H
#define DIFFSCOPE_COREPLUGIN_FILEOPENDISPATCHER_P_H

#include <coreplugin/FileOpenDispatcher.h>

#include <QMetaObject>
#include <QPointer>
#include <QQueue>
#include <QSharedPointer>
#include <QWindow>

#include <coreplugin/FileOpenConflictGroup.h>
#include <coreplugin/FileOpenContext.h>
#include <coreplugin/FileOpenSelectionRequest.h>
#include <coreplugin/IFileOpenHandler.h>
#include <coreplugin/IFileOpenSelector.h>

namespace Core {

    class FileOpenHandlerRegistration {
    public:
        QPointer<IFileOpenHandler> handler;
        QMetaObject::Connection destructionConnection;
        bool active = true;
    };

    class FileOpenRequest {
    public:
        QStringList filePaths;
        QPointer<QWindow> parentWindow;
        bool hadParentWindow = false;
        bool planned = false;
        FileOpenContext context;
        QList<QSharedPointer<FileOpenHandlerRegistration>> registrations;
        QList<QSharedPointer<FileOpenHandlerRegistration>> referencedHandlers;
        QList<QSharedPointer<FileOpenHandlerRegistration>> owners;
        QList<QList<QSharedPointer<FileOpenHandlerRegistration>>> surviving;
        QList<QList<QSharedPointer<FileOpenHandlerRegistration>>> conflictRegistrations;
        QList<FileOpenConflictGroup> conflictGroups;

        bool isValid() const;
    };

    class FileOpenDispatcherPrivate {
        Q_DECLARE_PUBLIC(FileOpenDispatcher)
    public:
        FileOpenDispatcher *q_ptr = nullptr;
        QList<QSharedPointer<FileOpenHandlerRegistration>> handlers;
        QList<QPointer<FileOpenPlan>> plans;
        QQueue<QSharedPointer<FileOpenRequest>> pendingRequests;
        QPointer<IFileOpenSelector> defaultSelector;
        QMetaObject::Connection defaultSelectorDestroyedConnection;
        QPointer<FileOpenSelectionRequest> activeSelection;
        QSharedPointer<FileOpenRequest> activeRequest;
        bool selectionCompleted = false;
        bool selectionAccepted = false;
        QList<int> selectionResult;
        bool continuationScheduled = false;
        bool ready = true;
        bool processing = false;

        void unregisterRegistration(QSharedPointer<FileOpenHandlerRegistration> registration);
        void scheduleProcessing();
        void processRequests();
        void collectAndFilter(FileOpenRequest &request);
        void beginSelection(const QSharedPointer<FileOpenRequest> &request);
        void applySelection(FileOpenRequest &request, const QList<int> &selectedOptionIndexes);
        void execute(const QSharedPointer<FileOpenRequest> &request);
        bool submit(const QSharedPointer<FileOpenRequest> &request);
    };

}

#endif // DIFFSCOPE_COREPLUGIN_FILEOPENDISPATCHER_P_H
