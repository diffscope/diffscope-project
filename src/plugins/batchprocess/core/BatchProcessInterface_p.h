// SPDX-FileCopyrightText: Team OpenVPI
// SPDX-License-Identifier: LGPL-3.0-or-later

#ifndef DIFFSCOPE_BATCHPROCESS_BATCHPROCESSINTERFACE_P_H
#define DIFFSCOPE_BATCHPROCESS_BATCHPROCESSINTERFACE_P_H

#include <batchprocess/BatchProcessInterface.h>

#include <memory>
#include <variant>

#include <QPointer>
#include <QString>
#include <QVector>

namespace BatchProcess {

    namespace Internal {
        class BatchProcessRuntime;
        class ScriptActionModel;
        class ScriptWatchdog;
    }

    class BatchProcessInterfacePrivate {
        Q_DECLARE_PUBLIC(BatchProcessInterface)
    public:
        struct BuiltinScriptRegistration {
            QPointer<QObject> owner;
            std::variant<BatchProcessInterface::BuiltinScriptFactory, QString> source;
        };

        struct ModuleRegistration {
            QString name;
            QPointer<QObject> owner;
            BatchProcessInterface::ModuleFactory factory;
        };

        struct GlobalObjectRegistration {
            QString name;
            QPointer<QObject> owner;
            BatchProcessInterface::GlobalObjectFactory factory;
        };

        struct EngineExtensionRegistration {
            QPointer<QObject> owner;
            BatchProcessInterface::EngineExtension extension;
        };

        struct ExecutionCallbackRegistration {
            QPointer<QObject> owner;
            BatchProcessInterface::ExecutionCallback callback;
        };

        struct DocLinkRegistration {
            QPointer<QObject> owner;
            QString name;
            QString description;
            QString url;
        };

        explicit BatchProcessInterfacePrivate(BatchProcessInterface *q);
        ~BatchProcessInterfacePrivate();

        void watchOwner(QObject *owner);
        void removeOwner(QObject *owner);
        void refreshActionModel();
        void beginExecution(QJSEngine *engine);
        bool endExecution(QJSEngine *engine);
        void interruptCurrentExecution();
        void pauseWatchdog();
        void resumeWatchdog();

        BatchProcessInterface *q_ptr;
        QVector<BuiltinScriptRegistration> builtinScriptRegistrations;
        QVector<ModuleRegistration> moduleRegistrations;
        QVector<GlobalObjectRegistration> globalObjectRegistrations;
        QVector<EngineExtensionRegistration> engineExtensionRegistrations;
        QVector<ExecutionCallbackRegistration> executionStartedCallbacks;
        QVector<ExecutionCallbackRegistration> executionFinishedCallbacks;
        QVector<DocLinkRegistration> docLinkRegistrations;
        QList<QPointer<QObject>> watchedOwners;
        std::unique_ptr<Internal::ScriptWatchdog> watchdog;
        std::unique_ptr<Internal::BatchProcessRuntime> runtime;
        Internal::BatchProcessRuntime *loadingRuntime{};
        Internal::ScriptActionModel *actionModel{};
        bool reloading{};
        bool creatingPanel{};
    };

}

#endif // DIFFSCOPE_BATCHPROCESS_BATCHPROCESSINTERFACE_P_H
