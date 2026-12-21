// SPDX-FileCopyrightText: Team OpenVPI
// SPDX-License-Identifier: LGPL-3.0-or-later

#ifndef DIFFSCOPE_BATCHPROCESS_BATCHPROCESSRUNTIME_H
#define DIFFSCOPE_BATCHPROCESS_BATCHPROCESSRUNTIME_H

#include <memory>

#include <QAbstractListModel>
#include <QHash>
#include <QJSValue>
#include <QList>
#include <QPointer>
#include <QSet>
#include <QString>
#include <QVector>

#include <batchprocess/BatchProcessInterface.h>

class QJSEngine;

namespace Core {
    class ActionWindowInterfaceBase;
}

namespace BatchProcess {

    class BatchProcessInterfacePrivate;
    class Script;
    class ScriptAction;
    class ScriptExecutionContext;
    class ScriptMethod;

    namespace Internal {

        class RequireBridge;
        class BuiltinRequireBridge;
        class DefineScriptBridge;

        class ScriptActionModel : public QAbstractListModel {
        public:
            enum Role {
                NameRole = Qt::UserRole + 1,
                DescriptionRole,
                ActionRole,
                SeparatorRole,
                RequiresProjectRole,
            };

            explicit ScriptActionModel(QObject *parent = nullptr);

            int rowCount(const QModelIndex &parent = {}) const override;
            QVariant data(const QModelIndex &index, int role) const override;
            QHash<int, QByteArray> roleNames() const override;

            void setScripts(const QList<Script *> &scripts);

        private:
            QList<ScriptAction *> m_actions;
        };

        class BatchProcessRuntime {
        public:
            explicit BatchProcessRuntime(BatchProcessInterfacePrivate *interfacePrivate);
            ~BatchProcessRuntime();

            bool initialize(const QString &scriptDirectory);
            bool executeAction(ScriptAction *action, Core::ActionWindowInterfaceBase *windowInterface);
            ScriptMethodResult executeMethod(ScriptMethod *method, const QJsonObject &params, Core::ActionWindowInterfaceBase *windowInterface);
            ScriptMethodResult translate(Script *script, const QList<QJsonValue> &arguments);
            void removeOwner(QObject *owner);

            QList<Script *> scripts() const;
            Script *currentScript() const;
            ScriptExecutionContext *executionContext() const;

        private:
            struct BuiltinScriptRegistration;
            struct ModuleRegistration;
            struct GlobalObjectRegistration;
            struct EngineExtensionRegistration;
            struct ExecutionCallbackRegistration;
            struct DefinitionRecord;
            struct ModuleRecord;
            struct ScriptCandidate;
            struct CapturedError;

            friend class RequireBridge;
            friend class BuiltinRequireBridge;
            friend class DefineScriptBridge;

            QJSValue require(Script *script, const QString &currentPath, const QString &specifier);
            QJSValue requireBuiltin(const QString &specifier);
            QJSValue defineScript(Script *script, const QJSValue &definition);
            QJSValue loadFileModule(Script *script, const QString &filePath, CapturedError *errorInfo);
            QJSValue loadRegisteredModule(const QString &name, QString *errorMessage);

            bool resolveCandidate(const QString &path, const QString &scriptDirectory, ScriptCandidate *candidate, ErrorInfo *errorInfo) const;
            bool loadCandidate(const ScriptCandidate &candidate, QSet<QString> *loadedIds);
            bool loadBuiltinScript(const BuiltinScriptRegistration &registration, QSet<QString> *loadedIds);
            bool commitScript(std::unique_ptr<Script> script, const DefinitionRecord &definition, QSet<QString> *loadedIds);
            void loadScriptPanels(Script *script);
            bool applyEngineExtensions();
            void installBuiltinRequire();
            static bool isFileAllowed(const Script *script, const QString &canonicalPath);
            static QString resolvePanelComponent(const Script *script, const QString &component);
            bool resolveFile(const Script *script, const QString &currentPath, const QString &specifier, QString *resolvedPath, QString *errorMessage) const;
            void setCurrentScript(Script *script);
            void rejectScript(Script *script, const ErrorInfo &errorInfo);
            void purgeScriptModules(Script *script);
            void reportLoadError(const QString &scriptPath, const ErrorInfo &errorInfo, bool builtin = false) const;
            void reportRuntimeError(const QString &component, const ErrorInfo &errorInfo) const;
            void reportExecutionError(ScriptAction *action, Core::ActionWindowInterfaceBase *windowInterface, const ErrorInfo &errorInfo) const;
            CapturedError errorInfo(const QJSValue &error, const QString &fallbackFilePath = {}) const;
            QString errorText(const QJSValue &error, const QString &fallbackFilePath = {}) const;
            void clearExecutionContext();
            void runExecutionCallbacks(bool starting);

            BatchProcessInterfacePrivate *m_interfacePrivate;
            std::unique_ptr<QJSEngine> m_engine;
            std::unique_ptr<ScriptExecutionContext> m_context;
            QList<Script *> m_scripts;
            QVector<BuiltinScriptRegistration> m_builtinScriptRegistrations;
            QVector<ModuleRegistration> m_moduleRegistrations;
            QVector<GlobalObjectRegistration> m_globalObjectRegistrations;
            QVector<EngineExtensionRegistration> m_engineExtensionRegistrations;
            QVector<ExecutionCallbackRegistration> m_executionStartedCallbacks;
            QVector<ExecutionCallbackRegistration> m_executionFinishedCallbacks;
            QHash<QString, QJSValue> m_registeredModules;
            QHash<Script *, QHash<QString, std::shared_ptr<ModuleRecord>>> m_fileModules;
            QHash<Script *, QVector<DefinitionRecord>> m_definitions;
            QJSValue m_runtimeHelpers;
            bool m_executing{};
        };

    }

}

#endif // DIFFSCOPE_BATCHPROCESS_BATCHPROCESSRUNTIME_H
