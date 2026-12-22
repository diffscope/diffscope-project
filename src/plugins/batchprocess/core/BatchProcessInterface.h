// SPDX-FileCopyrightText: Team OpenVPI
// SPDX-License-Identifier: LGPL-3.0-or-later

#ifndef DIFFSCOPE_BATCHPROCESS_BATCHPROCESSINTERFACE_H
#define DIFFSCOPE_BATCHPROCESS_BATCHPROCESSINTERFACE_H

#include <functional>

#include <QJSValue>
#include <QJsonObject>
#include <QList>
#include <QObject>
#include <QPointer>
#include <QString>

#include <batchprocess/ScriptMethodResult.h>
#include <batchprocess/batchprocessglobal.h>

class QJSEngine;

namespace Core {
    class ActionWindowInterfaceBase;
}

namespace BatchProcess {

    namespace Internal {
        class BatchProcessAddOn;
        class BatchProcessPlugin;
        class BatchProcessRuntime;
        class ScriptPanelContext;
    }

    class BatchProcessInterfacePrivate;
    class Script;
    class ScriptAction;
    class ScriptExecutionContext;
    class ScriptMethod;

    struct BATCH_PROCESS_EXPORT DocLink {
        QString name;
        QString description;
        QString url;
    };

    class BATCH_PROCESS_EXPORT BatchProcessInterface : public QObject {
        Q_OBJECT
        Q_DECLARE_PRIVATE(BatchProcessInterface)
    public:
        using BuiltinScriptFactory = std::function<QJSValue(ScriptExecutionContext *context)>;
        using ModuleFactory = std::function<QJSValue(ScriptExecutionContext *context)>;
        using GlobalObjectFactory = std::function<QJSValue(ScriptExecutionContext *context)>;
        using EngineExtension = std::function<void(QJSEngine *engine, ScriptExecutionContext *context)>;
        using ExecutionCallback = std::function<void(ScriptExecutionContext *context)>;

        ~BatchProcessInterface() override;

        static BatchProcessInterface *instance();

        /** Creates a built-in script in each newly created engine. The factory returns an object from that engine which is accepted by defineScript(). */
        bool registerBuiltinScript(QObject *owner, BuiltinScriptFactory factory);
        /**
         * Registers a JavaScript file or a directory containing index.js as a built-in script.
         * Relative paths are resolved at registration. Loading occurs in each newly created engine while owner exists.
         * Returns true if registration succeeds, or false if owner is null or the path is invalid.
         */
        bool registerBuiltinScriptPath(QObject *owner, const QString &path);
        /** Registrations are replayed when the next engine is created. File-like and operating-system absolute names are rejected. */
        bool registerModule(const QString &name, QObject *owner, ModuleFactory factory);
        /** Installs a read-only property on each newly created engine global object. */
        bool registerGlobalObject(const QString &name, QObject *owner, GlobalObjectFactory factory);
        bool registerEngineExtension(QObject *owner, EngineExtension extension);
        /** Registers a callback for action and method execution. Registrations apply to newly created engines. */
        bool registerExecutionStartedCallback(QObject *owner, ExecutionCallback callback);
        /** Registers a cleanup callback for action and method execution, including failed calls. */
        bool registerExecutionFinishedCallback(QObject *owner, ExecutionCallback callback);
        /**
         * Records a documentation link associated with owner.
         * The entry is returned by docLinks() in registration order and is removed when owner is destroyed.
         * A resolvable file URL grants all scripts read access to the referenced path, recursively for directories.
         */
        bool registerDocLink(QObject *owner, const QString &name, const QString &description, const QString &url);
        /** Returns the registered documentation links in registration order. */
        QList<DocLink> docLinks() const;

        /** Returned objects remain valid only until the next successful reload. */
        QList<Script *> scripts() const;
        /** Returns the built-in or user script while it is loading or while an action or method is executing. */
        Script *currentScript() const;
        ScriptExecutionContext *executionContext() const;

        bool reloadScripts();
        bool executeAction(ScriptAction *action, Core::ActionWindowInterfaceBase *windowInterface = nullptr);
        /**
         * Executes a method synchronously on the interface thread and returns its result or error without displaying a dialog.
         * Passes params directly as a named parameter object without schema validation.
         * Returns an internal error if execution cannot start.
         */
        ScriptMethodResult executeMethod(ScriptMethod *method, const QJsonObject &params, Core::ActionWindowInterfaceBase *windowInterface = nullptr);
        /** Requests a one-shot interruption of the currently executing script. This method may be called from another thread. */
        void interruptCurrentExecution();

        class BATCH_PROCESS_EXPORT ScopedWatchdogPause {
        public:
            ScopedWatchdogPause();
            explicit ScopedWatchdogPause(BatchProcessInterface *batchProcessInterface);
            ~ScopedWatchdogPause();

            ScopedWatchdogPause(const ScopedWatchdogPause &) = delete;
            ScopedWatchdogPause &operator=(const ScopedWatchdogPause &) = delete;
            ScopedWatchdogPause(ScopedWatchdogPause &&other) noexcept;
            ScopedWatchdogPause &operator=(ScopedWatchdogPause &&other) noexcept;

            void resume();

        private:
            QPointer<BatchProcessInterface> m_interface;
            bool m_active{};
        };

        /** Pauses script watchdog timing until a matching resumeWatchdog() call. Calls may nest and may be made from any thread. */
        void pauseWatchdog();
        /** Resumes script watchdog timing after a matching pauseWatchdog() call. */
        void resumeWatchdog();

    Q_SIGNALS:
        void scriptsReloaded();

    private:
        friend class Internal::BatchProcessAddOn;
        friend class Internal::BatchProcessPlugin;
        friend class Internal::BatchProcessRuntime;
        friend class Internal::ScriptPanelContext;

        explicit BatchProcessInterface(QObject *parent = nullptr);

        QScopedPointer<BatchProcessInterfacePrivate> d_ptr;
    };

}

#endif // DIFFSCOPE_BATCHPROCESS_BATCHPROCESSINTERFACE_H
