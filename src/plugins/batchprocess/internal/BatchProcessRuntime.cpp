// SPDX-FileCopyrightText: Team OpenVPI
// SPDX-License-Identifier: LGPL-3.0-or-later

#include "BatchProcessRuntime.h"

#include <algorithm>
#include <exception>
#include <utility>
#include <variant>

#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QJSEngine>
#include <QJSManagedValue>
#include <QJsonObject>
#include <QJsonParseError>
#include <QJsonValue>
#include <QLoggingCategory>
#include <QQmlComponent>
#include <QStringList>
#include <QUrl>
#include <QVariant>
#include <QWindow>

#include <CoreApi/runtimeinterface.h>

#include <SVSCraftCore/SVSCraftNamespace.h>
#include <SVSCraftQuick/MessageBox.h>

#include <coreplugin/ActionWindowInterfaceBase.h>
#include <coreplugin/CoreInterface.h>
#include <dspxproject/ProjectDocumentContext.h>
#include <coreplugin/ProjectWindowInterface.h>

#include <batchprocess/JavaScriptConsoleInterface.h>
#include <batchprocess/Script.h>
#include <batchprocess/ScriptAction.h>
#include <batchprocess/ScriptExecutionContext.h>
#include <batchprocess/ScriptMethod.h>
#include <batchprocess/internal/JavaScriptEngineHelper.h>
#include <batchprocess/internal/RuntimeModuleExtension.h>
#include <batchprocess/internal/ScriptPanel.h>
#include <batchprocess/private/BatchProcessInterface_p.h>
#include <batchprocess/private/ScriptAction_p.h>
#include <batchprocess/private/ScriptExecutionContext_p.h>
#include <batchprocess/private/ScriptMethod_p.h>
#include <batchprocess/private/Script_p.h>

namespace BatchProcess::Internal {

    Q_STATIC_LOGGING_CATEGORY(lcBatchProcessRuntime, "diffscope.batchprocess.runtime")

    namespace {

        QString quoted(const QString &value) {
            return QStringLiteral("\"") + value + QStringLiteral("\"");
        }

        QString callbackExceptionText() {
            return QStringLiteral("A registered callback threw an unknown C++ exception.");
        }

        QString builtinScriptFactoryExceptionText() {
            return BatchProcessInterface::tr("A built-in script factory threw an unknown C++ exception.");
        }

        constexpr Qt::CaseSensitivity pathCaseSensitivity() {
#if defined(Q_OS_WIN)
            return Qt::CaseInsensitive;
#else
            return Qt::CaseSensitive;
#endif
        }

        QString normalizedComparisonPath(const QString &path) {
            return QDir::cleanPath(QDir::fromNativeSeparators(path));
        }

        bool pathsEqual(const QString &left, const QString &right) {
            return normalizedComparisonPath(left).compare(normalizedComparisonPath(right), pathCaseSensitivity()) == 0;
        }

        bool isWithinDirectory(const QString &directory, const QString &path) {
            if (pathsEqual(directory, path)) {
                return true;
            }
            auto prefix = normalizedComparisonPath(directory);
            if (!prefix.endsWith(QLatin1Char('/'))) {
                prefix.append(QLatin1Char('/'));
            }
            return normalizedComparisonPath(path).startsWith(prefix, pathCaseSensitivity());
        }

        bool isFileSpecifier(const QString &specifier) {
            return specifier.startsWith(QLatin1Char('.')) || QDir::isAbsolutePath(specifier);
        }

        QString canonicalFilePath(const QString &path) {
            const QFileInfo fileInfo(QDir::cleanPath(path));
            return fileInfo.isFile() ? fileInfo.canonicalFilePath() : QString();
        }

        QString nativeScriptPath(const QString &path) {
            return path.startsWith(QLatin1String(":/")) ? path : QDir::toNativeSeparators(path);
        }

        QList<JavaScriptConsoleStackFrame> consoleStackTrace(const QList<JavaScriptStackFrame> &stackTrace) {
            QList<JavaScriptConsoleStackFrame> result;
            result.reserve(stackTrace.size());
            for (const auto &frame : stackTrace) {
                result.append({frame.functionName, frame.fileUrl, frame.line, frame.column});
            }
            return result;
        }

        const JavaScriptStackFrame *consoleSourceFrame(const QList<JavaScriptStackFrame> &stackTrace) {
            const JavaScriptStackFrame *firstFallbackFrame{};
            const JavaScriptStackFrame *firstLocatedFrame{};
            const JavaScriptStackFrame *firstSourceFrame{};
            for (const auto &frame : stackTrace) {
                const auto hasSource = !frame.fileUrl.isEmpty();
                if (hasSource && !firstSourceFrame) {
                    firstSourceFrame = &frame;
                }
                if (frame.line > 0 && !firstLocatedFrame) {
                    firstLocatedFrame = &frame;
                }
                if (!hasSource || frame.fileUrl.isLocalFile()) {
                    if (frame.line > 0) {
                        return &frame;
                    }
                    if (!firstFallbackFrame) {
                        firstFallbackFrame = &frame;
                    }
                }
            }
            return firstFallbackFrame ? firstFallbackFrame : (firstLocatedFrame ? firstLocatedFrame : firstSourceFrame);
        }

        void appendConsoleError(const QString &message, const QList<JavaScriptStackFrame> &stackTrace) {
            const auto console = JavaScriptConsoleInterface::instance();
            if (!console) {
                return;
            }
            const auto sourceFrame = consoleSourceFrame(stackTrace);
            console->appendMessage(
                JavaScriptConsoleInterface::Error,
                message,
                sourceFrame ? sourceFrame->fileUrl : QUrl{},
                sourceFrame ? sourceFrame->line : -1,
                sourceFrame ? sourceFrame->column : -1,
                consoleStackTrace(stackTrace)
            );
        }

    }

    class RequireBridge : public QObject {
        Q_OBJECT
    public:
        RequireBridge(BatchProcessRuntime *runtime, Script *script, QString currentPath, QObject *parent)
            : QObject(parent), m_runtime(runtime), m_script(script), m_currentPath(std::move(currentPath)) {
        }

        Q_INVOKABLE QJSValue load(const QString &specifier) {
            return m_runtime->require(m_script.data(), m_currentPath, specifier);
        }

    private:
        BatchProcessRuntime *m_runtime;
        QPointer<Script> m_script;
        QString m_currentPath;
    };

    class BuiltinRequireBridge : public QObject {
        Q_OBJECT
    public:
        explicit BuiltinRequireBridge(BatchProcessRuntime *runtime, QObject *parent)
            : QObject(parent), m_runtime(runtime) {
        }

        Q_INVOKABLE QJSValue load(const QString &specifier) {
            return m_runtime->requireBuiltin(specifier);
        }

    private:
        BatchProcessRuntime *m_runtime;
    };

    class DefineScriptBridge : public QObject {
        Q_OBJECT
    public:
        DefineScriptBridge(BatchProcessRuntime *runtime, Script *script, QObject *parent)
            : QObject(parent), m_runtime(runtime), m_script(script) {
        }

        Q_INVOKABLE QJSValue defineScript(const QJSValue &definition) {
            return m_runtime->defineScript(m_script.data(), definition);
        }

    private:
        BatchProcessRuntime *m_runtime;
        QPointer<Script> m_script;
    };

    struct BatchProcessRuntime::BuiltinScriptRegistration {
        QPointer<QObject> owner;
        std::variant<BatchProcessInterface::BuiltinScriptFactory, QString> source;
    };

    struct BatchProcessRuntime::ModuleRegistration {
        QString name;
        QPointer<QObject> owner;
        BatchProcessInterface::ModuleFactory factory;
    };

    struct BatchProcessRuntime::GlobalObjectRegistration {
        QString name;
        QPointer<QObject> owner;
        BatchProcessInterface::GlobalObjectFactory factory;
    };

    struct BatchProcessRuntime::EngineExtensionRegistration {
        QPointer<QObject> owner;
        BatchProcessInterface::EngineExtension extension;
    };

    struct BatchProcessRuntime::ExecutionCallbackRegistration {
        QPointer<QObject> owner;
        BatchProcessInterface::ExecutionCallback callback;
    };

    struct BatchProcessRuntime::DefinitionRecord {
        struct ActionDefinition {
            QString name;
            QString description;
            bool requiresProject{};
            QJSValue execute;
        };

        struct MethodDefinition {
            QJsonObject metadata;
            QJSValue execute;
        };

        QJSValue definition;
        ScriptMetadata metadata;
        QVector<ActionDefinition> actions;
        QVector<MethodDefinition> methods;
        QList<Script::Panel> panels;
    };

    struct BatchProcessRuntime::ModuleRecord {
        QString moduleId;
        QJSValue moduleObject;
        QJSValue factory;
        QJSValue requireFunction;
        QJSValue defineScriptFunction;
    };

    struct BatchProcessRuntime::ScriptCandidate {
        QString scriptPath;
        QString rootPath;
        QString entryPath;
        QString sortName;
        bool singleFile{};
        bool builtin{};
        QPointer<QObject> owner;
    };

    struct BatchProcessRuntime::ErrorInfo {
        ErrorInfo() = default;

        explicit ErrorInfo(QString text) : message(text), diagnosticText(std::move(text)) {
        }

        ErrorInfo &operator=(QString text) {
            message = text;
            diagnosticText = std::move(text);
            errorValue = {};
            hasErrorValue = false;
            stackTrace.clear();
            return *this;
        }

        bool isEmpty() const {
            return diagnosticText.isEmpty();
        }

        QString message;
        QString diagnosticText;
        QJSValue errorValue;
        bool hasErrorValue{};
        QList<JavaScriptStackFrame> stackTrace;
    };

    ScriptActionModel::ScriptActionModel(QObject *parent) : QAbstractListModel(parent) {
    }

    int ScriptActionModel::rowCount(const QModelIndex &parent) const {
        return parent.isValid() ? 0 : m_actions.size();
    }

    QVariant ScriptActionModel::data(const QModelIndex &index, int role) const {
        if (!index.isValid() || index.row() < 0 || index.row() >= m_actions.size()) {
            return {};
        }
        const auto action = m_actions.at(index.row());
        if (role == SeparatorRole) {
            return !action;
        }
        if (!action) {
            return {};
        }
        switch (role) {
            case NameRole:
                return action->name();
            case DescriptionRole:
                return action->description();
            case ActionRole:
                return QVariant::fromValue(static_cast<QObject *>(action));
            case RequiresProjectRole:
                return action->requiresProject();
            default:
                return {};
        }
    }

    QHash<int, QByteArray> ScriptActionModel::roleNames() const {
        return {
            {NameRole, "name"},
            {DescriptionRole, "description"},
            {ActionRole, "scriptAction"},
            {SeparatorRole, "separator"},
            {RequiresProjectRole, "requiresProject"},
        };
    }

    void ScriptActionModel::setScripts(const QList<Script *> &scripts) {
        beginResetModel();
        m_actions.clear();
        QList<ScriptAction *> builtinActions;
        QList<ScriptAction *> userActions;
        for (const auto script : scripts) {
            if (script->isBuiltin()) {
                builtinActions.append(script->actions());
            } else {
                userActions.append(script->actions());
            }
        }
        m_actions.append(builtinActions);
        if (!builtinActions.isEmpty() && !userActions.isEmpty()) {
            m_actions.append(nullptr);
        }
        m_actions.append(userActions);
        if (!builtinActions.isEmpty() || !userActions.isEmpty()) {
            m_actions.append(nullptr);
        }
        endResetModel();
    }

    BatchProcessRuntime::BatchProcessRuntime(BatchProcessInterfacePrivate *interfacePrivate) : m_interfacePrivate(interfacePrivate) {
        m_builtinScriptRegistrations.reserve(interfacePrivate->builtinScriptRegistrations.size());
        for (const auto &registration : interfacePrivate->builtinScriptRegistrations) {
            m_builtinScriptRegistrations.append({registration.owner, registration.source});
        }
        m_moduleRegistrations.reserve(interfacePrivate->moduleRegistrations.size());
        for (const auto &registration : interfacePrivate->moduleRegistrations) {
            m_moduleRegistrations.append({registration.name, registration.owner, registration.factory});
        }
        m_globalObjectRegistrations.reserve(interfacePrivate->globalObjectRegistrations.size());
        for (const auto &registration : interfacePrivate->globalObjectRegistrations) {
            m_globalObjectRegistrations.append({registration.name, registration.owner, registration.factory});
        }
        m_engineExtensionRegistrations.reserve(interfacePrivate->engineExtensionRegistrations.size());
        for (const auto &registration : interfacePrivate->engineExtensionRegistrations) {
            m_engineExtensionRegistrations.append({registration.owner, registration.extension});
        }
        m_executionStartedCallbacks.reserve(interfacePrivate->executionStartedCallbacks.size());
        for (const auto &registration : interfacePrivate->executionStartedCallbacks) {
            m_executionStartedCallbacks.append({registration.owner, registration.callback});
        }
        m_executionFinishedCallbacks.reserve(interfacePrivate->executionFinishedCallbacks.size());
        for (const auto &registration : interfacePrivate->executionFinishedCallbacks) {
            m_executionFinishedCallbacks.append({registration.owner, registration.callback});
        }
    }

    BatchProcessRuntime::~BatchProcessRuntime() {
        clearExecutionContext();
        for (const auto script : std::as_const(m_scripts)) {
            for (const auto action : script->actions()) {
                action->d_func()->executeFunction = {};
            }
            for (const auto method : script->methods()) {
                method->d_func()->executeFunction = {};
            }
        }
        m_definitions.clear();
        m_fileModules.clear();
        m_registeredModules.clear();
        m_runtimeHelpers = {};
        qDeleteAll(m_scripts);
        m_scripts.clear();
        m_context.reset();
        m_engine.reset();
    }

    bool BatchProcessRuntime::initialize(const QString &scriptDirectory) {
        qCInfo(lcBatchProcessRuntime) << "Creating JavaScript engine";
        m_engine = std::make_unique<QJSEngine>();
        m_context = std::unique_ptr<ScriptExecutionContext>(new ScriptExecutionContext);
        m_context->d_func()->engine = m_engine.get();

        QFile runtimeFile(QStringLiteral(":/diffscope/batchprocess/internalscripts/runtime/module-context.js"));
        if (!runtimeFile.open(QIODevice::ReadOnly)) {
            qFatal() << "Failed to open the embedded Batch Process module context:" << runtimeFile.errorString();
        }
        m_runtimeHelpers = m_engine->evaluate(QString::fromUtf8(runtimeFile.readAll()), runtimeFile.fileName());
        if (m_runtimeHelpers.isError()) {
            qFatal() << "Failed to evaluate the embedded Batch Process module context:" << errorText(m_runtimeHelpers, runtimeFile.fileName());
        }
        if (!m_runtimeHelpers.isObject()) {
            qFatal("The embedded Batch Process module context did not return an object");
        }
        static const QStringList requiredHelpers{
            QStringLiteral("defineReadOnlyGlobal"),
            QStringLiteral("invokeAction"),
            QStringLiteral("invokeMethod"),
            QStringLiteral("invokeModule"),
            QStringLiteral("makeDefineScript"),
            QStringLiteral("makeModule"),
            QStringLiteral("makeRequire"),
            QStringLiteral("methodDefinitions"),
        };
        for (const auto &helper : requiredHelpers) {
            if (!m_runtimeHelpers.property(helper).isCallable()) {
                qFatal() << "The embedded Batch Process module context is missing helper:" << helper;
            }
        }

        installBuiltinRequire();
        applyEngineExtensions();

        const auto absoluteDirectory = QFileInfo(scriptDirectory).absoluteFilePath();
        QDir directory(absoluteDirectory);
        if (!directory.exists() && !QDir().mkpath(absoluteDirectory)) {
            const auto message = BatchProcessInterface::tr("Failed to create the script directory:\n%1").arg(nativeScriptPath(absoluteDirectory));
            qCCritical(lcBatchProcessRuntime) << message;
            reportLoadError(absoluteDirectory, ErrorInfo(message));
            return false;
        }

        const auto rootCanonicalPath = QFileInfo(absoluteDirectory).canonicalFilePath();
        if (rootCanonicalPath.isEmpty()) {
            const auto message = BatchProcessInterface::tr("The script directory cannot be resolved:\n%1").arg(nativeScriptPath(absoluteDirectory));
            qCCritical(lcBatchProcessRuntime) << message;
            reportLoadError(absoluteDirectory, ErrorInfo(message));
            return false;
        }

        QVector<ScriptCandidate> candidates;
        const auto entries = directory.entryInfoList(QDir::AllEntries | QDir::NoDotAndDotDot, QDir::Name | QDir::IgnoreCase);
        for (const auto &entry : entries) {
            if (!entry.isDir() && (!entry.isFile() || entry.suffix().compare(QStringLiteral("js"), Qt::CaseInsensitive) != 0)) {
                continue;
            }
            ScriptCandidate candidate;
            ErrorInfo error;
            if (!resolveCandidate(entry.absoluteFilePath(), rootCanonicalPath, &candidate, &error)) {
                qCWarning(lcBatchProcessRuntime) << "Ignoring script candidate" << entry.absoluteFilePath() << error.diagnosticText;
                continue;
            }
            qCDebug(lcBatchProcessRuntime) << "Discovered script" << candidate.scriptPath << "singleFile" << candidate.singleFile;
            candidates.append(std::move(candidate));
        }

        std::ranges::stable_sort(candidates, [](const ScriptCandidate &left, const ScriptCandidate &right) {
            const auto insensitive = QString::compare(left.sortName, right.sortName, Qt::CaseInsensitive);
            return insensitive == 0 ? left.sortName < right.sortName : insensitive < 0;
        });

        QSet<QString> loadedIds;
        auto failedBuiltinCount = 0;
        const auto builtinScriptRegistrations = m_builtinScriptRegistrations;
        for (const auto &registration : builtinScriptRegistrations) {
            if (registration.owner && !loadBuiltinScript(registration, &loadedIds)) {
                ++failedBuiltinCount;
            }
        }
        qCInfo(lcBatchProcessRuntime) << "Built-in script loading completed" << "registered" << builtinScriptRegistrations.size() << "failed" << failedBuiltinCount;

        auto failedUserCount = 0;
        for (const auto &candidate : std::as_const(candidates)) {
            if (!loadCandidate(candidate, &loadedIds)) {
                ++failedUserCount;
            }
        }
        qCInfo(lcBatchProcessRuntime) << "Script scan completed" << "candidates" << candidates.size() << "loaded" << m_scripts.size() << "failed" << failedUserCount;
        clearExecutionContext();
        return true;
    }

    void BatchProcessRuntime::installBuiltinRequire() {
        auto bridge = new BuiltinRequireBridge(this, m_engine.get());
        const auto requireFunction = m_runtimeHelpers.property(QStringLiteral("makeRequire")).call({m_engine->newQObject(bridge)});
        if (requireFunction.isError()) {
            qFatal() << "Failed to create the built-in Batch Process require function:" << errorText(requireFunction);
        }
        const auto result = m_runtimeHelpers.property(QStringLiteral("defineReadOnlyGlobal")).call({m_engine->globalObject(), QStringLiteral("require"), requireFunction});
        if (result.isError()) {
            qFatal() << "Failed to install the built-in Batch Process require function:" << errorText(result);
        }
    }

    bool BatchProcessRuntime::applyEngineExtensions() {
        const auto globalObject = m_engine->globalObject();
        const auto defineReadOnlyGlobal = m_runtimeHelpers.property(QStringLiteral("defineReadOnlyGlobal"));

        const auto globalObjectRegistrations = m_globalObjectRegistrations;
        for (const auto &registration : globalObjectRegistrations) {
            if (!registration.owner || !registration.factory) {
                continue;
            }
            try {
                const auto value = registration.factory(m_context.get());
                if (m_engine->hasError()) {
                    const auto error = errorInfo(m_engine->catchError());
                    qCCritical(lcBatchProcessRuntime) << "Global object factory failed" << registration.name << error.diagnosticText;
                    reportRuntimeError(registration.name, error);
                    continue;
                }
                if (!registration.owner) {
                    const ErrorInfo error(BatchProcessInterface::tr("The owner was destroyed while the global object factory was running."));
                    qCCritical(lcBatchProcessRuntime) << "Global object owner was destroyed" << registration.name;
                    reportRuntimeError(registration.name, error);
                    continue;
                }
                const auto result = defineReadOnlyGlobal.call({globalObject, registration.name, value});
                if (result.isError()) {
                    const auto error = errorInfo(result);
                    qCCritical(lcBatchProcessRuntime) << "Failed to install global object" << registration.name << error.diagnosticText;
                    reportRuntimeError(registration.name, error);
                    continue;
                }
                qCDebug(lcBatchProcessRuntime) << "Installed global object" << registration.name;
            } catch (const std::exception &error) {
                const ErrorInfo errorInfo(QString::fromLocal8Bit(error.what()));
                qCCritical(lcBatchProcessRuntime) << "Global object factory threw" << registration.name << errorInfo.diagnosticText;
                reportRuntimeError(registration.name, errorInfo);
            } catch (...) {
                const ErrorInfo error(callbackExceptionText());
                qCCritical(lcBatchProcessRuntime) << "Global object factory threw" << registration.name << error.diagnosticText;
                reportRuntimeError(registration.name, error);
            }
        }

        const auto engineExtensionRegistrations = m_engineExtensionRegistrations;
        for (const auto &registration : engineExtensionRegistrations) {
            if (!registration.owner || !registration.extension) {
                continue;
            }
            try {
                registration.extension(m_engine.get(), m_context.get());
                if (m_engine->hasError()) {
                    const auto error = errorInfo(m_engine->catchError());
                    qCCritical(lcBatchProcessRuntime) << "Engine extension failed" << error.diagnosticText;
                    reportRuntimeError(BatchProcessInterface::tr("Engine extension"), error);
                    continue;
                }
                qCDebug(lcBatchProcessRuntime) << "Applied engine extension";
            } catch (const std::exception &error) {
                const ErrorInfo errorInfo(QString::fromLocal8Bit(error.what()));
                qCCritical(lcBatchProcessRuntime) << "Engine extension threw" << errorInfo.diagnosticText;
                reportRuntimeError(BatchProcessInterface::tr("Engine extension"), errorInfo);
            } catch (...) {
                const ErrorInfo error(callbackExceptionText());
                qCCritical(lcBatchProcessRuntime) << "Engine extension threw" << error.diagnosticText;
                reportRuntimeError(BatchProcessInterface::tr("Engine extension"), error);
            }
        }
        return true;
    }

    QJSValue BatchProcessRuntime::require(Script *script, const QString &currentPath, const QString &specifier) {
        if (!script) {
            m_engine->throwError(QJSValue::GenericError, BatchProcessInterface::tr("The script package that created this require() function is no longer active."));
            return QJSValue(QJSValue::UndefinedValue);
        }
        if (!isFileSpecifier(specifier)) {
            QString errorMessage;
            const auto value = loadRegisteredModule(specifier, &errorMessage);
            if (!errorMessage.isEmpty()) {
                m_engine->throwError(QJSValue::TypeError, errorMessage);
                return QJSValue(QJSValue::UndefinedValue);
            }
            return value;
        }

        QString resolvedPath;
        QString resolveError;
        if (!resolveFile(script, currentPath, specifier, &resolvedPath, &resolveError)) {
            m_engine->throwError(QJSValue::TypeError, resolveError);
            return QJSValue(QJSValue::UndefinedValue);
        }
        ErrorInfo error;
        const auto value = loadFileModule(script, resolvedPath, &error);
        if (!error.isEmpty()) {
            if (error.hasErrorValue) {
                JavaScriptEngineHelper::throwError(m_engine.get(), error.errorValue, error.stackTrace);
            } else {
                m_engine->throwError(QJSValue::GenericError, error.message);
            }
            return QJSValue(QJSValue::UndefinedValue);
        }
        return value;
    }

    QJSValue BatchProcessRuntime::requireBuiltin(const QString &specifier) {
        const auto script = currentScript();
        if (!script || !script->isBuiltin()) {
            m_engine->throwError(QJSValue::GenericError, BatchProcessInterface::tr("The global require() function is only available while a built-in script is loading or executing."));
            return QJSValue(QJSValue::UndefinedValue);
        }
        if (isFileSpecifier(specifier)) {
            m_engine->throwError(QJSValue::TypeError, BatchProcessInterface::tr("The global require() function may only load registered modules: %1.").arg(quoted(specifier)));
            return QJSValue(QJSValue::UndefinedValue);
        }

        QString errorMessage;
        const auto value = loadRegisteredModule(specifier, &errorMessage);
        if (!errorMessage.isEmpty()) {
            m_engine->throwError(QJSValue::TypeError, errorMessage);
            return QJSValue(QJSValue::UndefinedValue);
        }
        return value;
    }

    QJSValue BatchProcessRuntime::loadRegisteredModule(const QString &name, QString *errorMessage) {
        const auto cached = m_registeredModules.constFind(name);
        if (cached != m_registeredModules.cend()) {
            qCDebug(lcBatchProcessRuntime) << "Using cached registered module" << name;
            return cached.value();
        }

        const auto registration = std::ranges::find_if(m_moduleRegistrations, [&name](const ModuleRegistration &item) {
            return item.owner && item.name == name;
        });
        if (registration == m_moduleRegistrations.end()) {
            *errorMessage = QStringLiteral("Unknown registered module %1.").arg(quoted(name));
            return {};
        }

        const auto owner = registration->owner;
        const auto factory = registration->factory;
        try {
            const auto value = factory(m_context.get());
            if (m_engine->hasError()) {
                const auto error = m_engine->catchError();
                *errorMessage = QStringLiteral("Factory for module %1 failed:\n%2").arg(quoted(name), error.toString());
                qCCritical(lcBatchProcessRuntime) << "Registered module factory failed" << name << errorText(error);
                return {};
            }
            if (!owner) {
                *errorMessage = QStringLiteral("The owner of module %1 was destroyed while its factory was running.").arg(quoted(name));
                return {};
            }
            m_registeredModules.insert(name, value);
            qCDebug(lcBatchProcessRuntime) << "Created registered module" << name;
            return value;
        } catch (const std::exception &error) {
            *errorMessage = QStringLiteral("Factory for module %1 failed:\n%2").arg(quoted(name), QString::fromLocal8Bit(error.what()));
        } catch (...) {
            *errorMessage = QStringLiteral("Factory for module %1 failed:\n%2").arg(quoted(name), callbackExceptionText());
        }
        qCCritical(lcBatchProcessRuntime) << "Registered module factory threw" << name << *errorMessage;
        return {};
    }

    bool BatchProcessRuntime::isFileAllowed(const Script *script, const QString &canonicalPath) {
        if (script->d_func()->singleFile) {
            return pathsEqual(canonicalPath, script->filePath());
        }
        const auto rootPath = script->rootPath();
        return !rootPath.isEmpty() && isWithinDirectory(rootPath, canonicalPath);
    }

    QString BatchProcessRuntime::resolvePanelComponent(const Script *script, const QString &component) {
        if (!script || component.contains(QChar::Null)) {
            return {};
        }
        if (component.startsWith(QLatin1String(":/"))) {
            if (!script->isBuiltin()) {
                return {};
            }
            const auto path = canonicalFilePath(component);
            return path.startsWith(QLatin1String(":/")) ? path : QString();
        }
        const auto rootPath = script->rootPath();
        if (rootPath.isEmpty()) {
            return {};
        }
        const auto path = canonicalFilePath(QDir(rootPath).absoluteFilePath(component));
        return !path.isEmpty() && isFileAllowed(script, path) ? path : QString();
    }

    bool BatchProcessRuntime::resolveFile(const Script *script, const QString &currentPath, const QString &specifier, QString *resolvedPath, QString *errorMessage) const {
        QString basePath;
        if (QDir::isAbsolutePath(specifier)) {
            basePath = specifier;
        } else if (specifier.startsWith(QStringLiteral("./")) || specifier.startsWith(QStringLiteral("../"))) {
            basePath = QDir(QFileInfo(currentPath).absolutePath()).filePath(specifier);
        } else {
            *errorMessage = BatchProcessInterface::tr("Invalid file module specifier %1.").arg(quoted(specifier));
            return false;
        }

        QStringList pathsToTry;
        const QFileInfo requestedInfo(basePath);
        if (requestedInfo.suffix().isEmpty()) {
            pathsToTry.append(basePath + QStringLiteral(".js"));
            pathsToTry.append(basePath + QStringLiteral(".json"));
        } else if (requestedInfo.suffix().compare(QStringLiteral("js"), Qt::CaseInsensitive) == 0 || requestedInfo.suffix().compare(QStringLiteral("json"), Qt::CaseInsensitive) == 0) {
            pathsToTry.append(basePath);
        } else {
            *errorMessage = BatchProcessInterface::tr("Unsupported module extension in %1.").arg(quoted(specifier));
            return false;
        }

        for (const auto &path : std::as_const(pathsToTry)) {
            const auto canonicalPath = canonicalFilePath(path);
            if (canonicalPath.isEmpty()) {
                continue;
            }
            if (!isFileAllowed(script, canonicalPath)) {
                *errorMessage = BatchProcessInterface::tr("Module %1 resolves outside the script package.").arg(quoted(specifier));
                return false;
            }
            *resolvedPath = canonicalPath;
            qCDebug(lcBatchProcessRuntime) << "Resolved module" << specifier << "to" << canonicalPath;
            return true;
        }

        *errorMessage = BatchProcessInterface::tr("Cannot find module %1.").arg(quoted(specifier));
        return false;
    }

    QJSValue BatchProcessRuntime::loadFileModule(Script *script, const QString &filePath, ErrorInfo *errorMessage) {
        auto &scriptModules = m_fileModules[script];
        const auto cached = scriptModules.constFind(filePath);
        if (cached != scriptModules.cend()) {
            qCDebug(lcBatchProcessRuntime) << "Using cached file module" << cached.value()->moduleId;
            return cached.value()->moduleObject.property(QStringLiteral("exports"));
        }

        const auto moduleId = nativeScriptPath(filePath);
        const auto exportsObject = m_engine->newObject();
        const auto makeModule = m_runtimeHelpers.property(QStringLiteral("makeModule"));
        const auto moduleObject = makeModule.call({moduleId, exportsObject});
        if (moduleObject.isError()) {
            *errorMessage = errorInfo(moduleObject, filePath);
            return {};
        }

        auto record = std::make_shared<ModuleRecord>();
        record->moduleId = moduleId;
        record->moduleObject = moduleObject;
        scriptModules.insert(filePath, record);

        QFile file(filePath);
        if (!file.open(QIODevice::ReadOnly)) {
            *errorMessage = BatchProcessInterface::tr("Failed to read module %1.").arg(quoted(moduleId));
        } else if (QFileInfo(filePath).suffix().compare(QStringLiteral("json"), Qt::CaseInsensitive) == 0) {
            QJsonParseError parseError;
            const auto value = QJsonValue::fromJson(file.readAll(), &parseError);
            if (parseError.error != QJsonParseError::NoError) {
                *errorMessage = BatchProcessInterface::tr("Failed to parse JSON module %1 at offset %L2: %3").arg(quoted(moduleId)).arg(parseError.offset).arg(parseError.errorString());
            } else {
                record->moduleObject.setProperty(QStringLiteral("exports"), m_engine->toScriptValue(value.toVariant()));
            }
        } else {
            const auto source = QString::fromUtf8(file.readAll());
            record->factory = m_engine->evaluate(QStringLiteral("(function(module, require, defineScript) {") + source + QStringLiteral("\n})"), filePath);
            if (record->factory.isError()) {
                *errorMessage = errorInfo(record->factory, filePath);
            } else {
                auto requireBridge = new RequireBridge(this, script, filePath, m_engine.get());
                auto defineScriptBridge = new DefineScriptBridge(this, script, m_engine.get());
                record->requireFunction = m_runtimeHelpers.property(QStringLiteral("makeRequire")).call({m_engine->newQObject(requireBridge)});
                record->defineScriptFunction = m_runtimeHelpers.property(QStringLiteral("makeDefineScript")).call({m_engine->newQObject(defineScriptBridge)});
                if (record->requireFunction.isError()) {
                    *errorMessage = errorInfo(record->requireFunction, filePath);
                } else if (record->defineScriptFunction.isError()) {
                    *errorMessage = errorInfo(record->defineScriptFunction, filePath);
                } else {
                    const auto result = m_runtimeHelpers.property(QStringLiteral("invokeModule")).call({record->factory, record->moduleObject, record->requireFunction, record->defineScriptFunction});
                    if (result.isError()) {
                        *errorMessage = errorInfo(result, filePath);
                    } else if (!result.property(QStringLiteral("ok")).toBool()) {
                        *errorMessage = errorInfo(result.property(QStringLiteral("error")), filePath);
                    }
                }
            }
        }

        if (!errorMessage->isEmpty()) {
            qCCritical(lcBatchProcessRuntime) << "Failed to load file module" << moduleId << errorMessage->diagnosticText;
            scriptModules.remove(filePath);
            if (scriptModules.isEmpty()) {
                m_fileModules.remove(script);
            }
            return {};
        }

        qCDebug(lcBatchProcessRuntime) << "Loaded file module" << moduleId;
        return record->moduleObject.property(QStringLiteral("exports"));
    }

    QJSValue BatchProcessRuntime::defineScript(Script *script, const QJSValue &definition) {
        auto throwDefinitionError = [this](const QString &message) {
            m_engine->throwError(QJSValue::TypeError, message);
            return QJSValue(QJSValue::UndefinedValue);
        };
        if (!script) {
            return throwDefinitionError(BatchProcessInterface::tr("The script package that created this defineScript() function is no longer active."));
        }
        auto requiredString = [&throwDefinitionError](const QJSValue &object, const QString &propertyName, bool allowEmpty, QString *result, QJSValue *error) {
            const auto value = object.property(propertyName);
            if (!value.isString()) {
                *error = throwDefinitionError(BatchProcessInterface::tr("Script property %1 must be a string.").arg(quoted(propertyName)));
                return false;
            }
            if (!allowEmpty && value.toString().trimmed().isEmpty()) {
                *error = throwDefinitionError(BatchProcessInterface::tr("Script property %1 must be a non-empty string.").arg(quoted(propertyName)));
                return false;
            }
            *result = value.toString();
            return true;
        };

        if (!definition.isObject() || definition.isNull()) {
            return throwDefinitionError(BatchProcessInterface::tr("defineScript() requires an object."));
        }

        DefinitionRecord record;
        record.definition = definition;
        QJSValue validationError;
        if (!requiredString(definition, QStringLiteral("id"), false, &record.metadata.m_id, &validationError) ||
            !requiredString(definition, QStringLiteral("name"), false, &record.metadata.m_name, &validationError) ||
            !requiredString(definition, QStringLiteral("version"), false, &record.metadata.m_version, &validationError) ||
            !requiredString(definition, QStringLiteral("description"), true, &record.metadata.m_description, &validationError)) {
            return validationError;
        }

        const auto author = definition.property(QStringLiteral("author"));
        if (!author.isUndefined()) {
            if (!author.isString()) {
                return throwDefinitionError(BatchProcessInterface::tr("Script property %1 must be a string when provided.").arg(quoted(QStringLiteral("author"))));
            }
            record.metadata.m_author = author.toString();
        }

        const auto actions = definition.property(QStringLiteral("actions"));
        if (!actions.isArray()) {
            return throwDefinitionError(BatchProcessInterface::tr("Script property %1 must be an array.").arg(quoted(QStringLiteral("actions"))));
        }

        QSet<QString> actionNames;
        const auto actionCount = actions.property(QStringLiteral("length")).toUInt();
        record.actions.reserve(static_cast<qsizetype>(actionCount));
        for (quint32 index = 0; index < actionCount; ++index) {
            const auto action = actions.property(index);
            if (!action.isObject() || action.isNull()) {
                return throwDefinitionError(BatchProcessInterface::tr("Script action %L1 must be an object.").arg(index + 1));
            }

            DefinitionRecord::ActionDefinition actionDefinition;
            if (!requiredString(action, QStringLiteral("name"), false, &actionDefinition.name, &validationError) ||
                !requiredString(action, QStringLiteral("description"), true, &actionDefinition.description, &validationError)) {
                return validationError;
            }
            if (actionNames.contains(actionDefinition.name)) {
                return throwDefinitionError(BatchProcessInterface::tr("Script action name %1 is duplicated.").arg(quoted(actionDefinition.name)));
            }
            actionNames.insert(actionDefinition.name);

            const auto requiresProject = action.property(QStringLiteral("requiresProject"));
            if (!requiresProject.isUndefined() && !requiresProject.isBool()) {
                return throwDefinitionError(BatchProcessInterface::tr("Action property %1 must be a boolean when provided.").arg(quoted(QStringLiteral("requiresProject"))));
            }
            actionDefinition.requiresProject = requiresProject.isBool() && requiresProject.toBool();
            actionDefinition.execute = action.property(QStringLiteral("execute"));
            if (!actionDefinition.execute.isCallable()) {
                return throwDefinitionError(BatchProcessInterface::tr("Action property %1 must be a function.").arg(quoted(QStringLiteral("execute"))));
            }
            record.actions.append(std::move(actionDefinition));
        }

        const auto methodDefinitions = m_runtimeHelpers.property(QStringLiteral("methodDefinitions")).call({definition});
        if (m_engine->hasError()) {
            const auto error = m_engine->catchError();
            m_engine->throwError(error);
            return QJSValue(QJSValue::UndefinedValue);
        }
        if (methodDefinitions.isError()) {
            m_engine->throwError(methodDefinitions);
            return QJSValue(QJSValue::UndefinedValue);
        }
        if (!methodDefinitions.property(QStringLiteral("ok")).toBool()) {
            m_engine->throwError(methodDefinitions.property(QStringLiteral("error")));
            return QJSValue(QJSValue::UndefinedValue);
        }
        const auto methods = methodDefinitions.property(QStringLiteral("value"));
        const auto methodCount = methods.property(QStringLiteral("length")).toUInt();
        record.methods.reserve(static_cast<qsizetype>(methodCount));
        for (quint32 index = 0; index < methodCount; ++index) {
            const auto method = methods.property(index);
            DefinitionRecord::MethodDefinition methodDefinition;
            QJsonParseError parseError{};
            const auto metadata = QJsonValue::fromJson(method.property(QStringLiteral("metadata")).toString().toUtf8(), &parseError);
            if (parseError.error != QJsonParseError::NoError || !metadata.isObject()) {
                return throwDefinitionError(BatchProcessInterface::tr("Method metadata cannot be represented as JSON."));
            }
            methodDefinition.metadata = metadata.toObject();
            methodDefinition.execute = method.property(QStringLiteral("execute"));
            record.methods.append(std::move(methodDefinition));
        }

        const auto panels = definition.property(QStringLiteral("panels"));
        if (!panels.isUndefined()) {
            if (!panels.isArray()) {
                return throwDefinitionError(BatchProcessInterface::tr("Script property %1 must be an array.").arg(quoted(QStringLiteral("panels"))));
            }

            QSet<QString> panelNames;
            const auto panelCount = panels.property(QStringLiteral("length")).toUInt();
            record.panels.reserve(static_cast<qsizetype>(panelCount));
            for (quint32 index = 0; index < panelCount; ++index) {
                const auto panel = panels.property(index);
                if (!panel.isObject() || panel.isArray() || panel.isCallable()) {
                    return throwDefinitionError(BatchProcessInterface::tr("Script panel %L1 must be an object.").arg(index + 1));
                }

                Script::Panel panelDefinition;
                QString component;
                if (!requiredString(panel, QStringLiteral("name"), false, &panelDefinition.name, &validationError) ||
                    !requiredString(panel, QStringLiteral("description"), true, &panelDefinition.description, &validationError) ||
                    !requiredString(panel, QStringLiteral("component"), false, &component, &validationError)) {
                    return validationError;
                }
                if (panelNames.contains(panelDefinition.name)) {
                    return throwDefinitionError(BatchProcessInterface::tr("Script panel name %1 is duplicated.").arg(quoted(panelDefinition.name)));
                }
                panelNames.insert(panelDefinition.name);

                const auto componentPath = resolvePanelComponent(script, component);
                if (componentPath.isEmpty()) {
                    return throwDefinitionError(BatchProcessInterface::tr("Panel component %1 does not resolve to a file the script can access.").arg(quoted(component)));
                }
                panelDefinition.component = nativeScriptPath(componentPath);
                record.panels.append(std::move(panelDefinition));
            }
        }

        if (!script->d_func()->metadata.isValid()) {
            script->d_func()->metadata = record.metadata;
        }
        m_definitions[script].append(std::move(record));
        qCDebug(lcBatchProcessRuntime) << "Accepted script definition" << script->d_func()->metadata.id();
        return definition;
    }

    bool BatchProcessRuntime::resolveCandidate(const QString &path, const QString &scriptDirectory, ScriptCandidate *candidate, ErrorInfo *error) const {
        const QFileInfo pathInfo(path);
        const auto scriptPath = pathInfo.canonicalFilePath();
        if (scriptPath.isEmpty() || (!scriptDirectory.isEmpty() && !isWithinDirectory(scriptDirectory, scriptPath))) {
            *error = BatchProcessInterface::tr("The script path cannot be resolved within its root directory:\n%1").arg(nativeScriptPath(path));
            return false;
        }

        if (pathInfo.isFile() && pathInfo.suffix().compare(QStringLiteral("js"), Qt::CaseInsensitive) == 0) {
            candidate->scriptPath = scriptPath;
            candidate->rootPath = scriptDirectory.isEmpty() ? QFileInfo(scriptPath).absolutePath() : scriptDirectory;
            candidate->entryPath = scriptPath;
            candidate->singleFile = true;
        } else if (pathInfo.isDir()) {
            const QFileInfo indexFile(QDir(pathInfo.absoluteFilePath()).filePath(QStringLiteral("index.js")));
            if (!indexFile.isFile()) {
                *error = BatchProcessInterface::tr("The script directory does not contain a regular index.js:\n%1").arg(nativeScriptPath(path));
                return false;
            }
            const auto entryPath = indexFile.canonicalFilePath();
            if (entryPath.isEmpty() || !isWithinDirectory(scriptPath, entryPath)) {
                *error = BatchProcessInterface::tr("Module %1 resolves outside the script package.").arg(quoted(nativeScriptPath(indexFile.absoluteFilePath())));
                return false;
            }
            candidate->scriptPath = scriptPath;
            candidate->rootPath = scriptPath;
            candidate->entryPath = entryPath;
            candidate->singleFile = false;
        } else {
            *error = BatchProcessInterface::tr("The script path is not a JavaScript file or a script package directory:\n%1").arg(nativeScriptPath(path));
            return false;
        }
        candidate->sortName = pathInfo.fileName();
        return true;
    }

    bool BatchProcessRuntime::loadCandidate(const ScriptCandidate &candidate, QSet<QString> *loadedIds) {
        std::unique_ptr<Script> script(new Script(nativeScriptPath(candidate.scriptPath), nativeScriptPath(candidate.rootPath), candidate.builtin));
        script->d_func()->singleFile = candidate.singleFile;
        setCurrentScript(script.get());

        ErrorInfo error;
        m_interfacePrivate->beginExecution(m_engine.get());
        const auto entryExports = loadFileModule(script.get(), candidate.entryPath, &error);
        const auto wasInterrupted = m_engine->isInterrupted();
        const auto terminatedByWatchdog = m_interfacePrivate->endExecution(m_engine.get());
        if (terminatedByWatchdog && (wasInterrupted || !error.isEmpty())) {
            if (m_engine->hasError()) {
                m_engine->catchError();
            }
            error = BatchProcessInterface::tr("The script execution was terminated because it exceeded the timeout.");
        }
        if (!error.isEmpty()) {
            rejectScript(script.get(), error);
            return false;
        }

        auto definitionsIt = m_definitions.find(script.get());
        if (definitionsIt == m_definitions.end()) {
            error = BatchProcessInterface::tr("The entry module did not call defineScript().");
            rejectScript(script.get(), error);
            return false;
        }
        auto &definitions = definitionsIt.value();

        QJSValue exportedDefinition = entryExports;
        auto selected = std::ranges::find_if(definitions, [&exportedDefinition](const DefinitionRecord &record) {
            return record.definition.strictlyEquals(exportedDefinition);
        });
        if (selected == definitions.end()) {
            m_interfacePrivate->beginExecution(m_engine.get());
            exportedDefinition = entryExports.property(QStringLiteral("default"));
            const auto defaultWasInterrupted = m_engine->isInterrupted();
            const auto defaultTerminatedByWatchdog = m_interfacePrivate->endExecution(m_engine.get());
            if (defaultTerminatedByWatchdog && (defaultWasInterrupted || m_engine->hasError())) {
                if (m_engine->hasError()) {
                    m_engine->catchError();
                }
                error = BatchProcessInterface::tr("The script execution was terminated because it exceeded the timeout.");
            } else if (m_engine->hasError()) {
                error = errorInfo(m_engine->catchError(), candidate.entryPath);
            } else {
                selected = std::ranges::find_if(definitions, [&exportedDefinition](const DefinitionRecord &record) {
                    return record.definition.strictlyEquals(exportedDefinition);
                });
            }
        }

        if (error.isEmpty() && candidate.builtin && !candidate.owner) {
            error = BatchProcessInterface::tr("The owner was destroyed while the built-in script was loading.");
        }
        if (error.isEmpty() && selected == definitions.end()) {
            error = BatchProcessInterface::tr("The entry module must export the object returned by defineScript(), either directly or as module.exports.default.");
        }
        if (!error.isEmpty()) {
            rejectScript(script.get(), error);
            return false;
        }

        return commitScript(std::move(script), *selected, loadedIds);
    }

    bool BatchProcessRuntime::loadBuiltinScript(const BuiltinScriptRegistration &registration, QSet<QString> *loadedIds) {
        if (const auto path = std::get_if<QString>(&registration.source)) {
            ScriptCandidate candidate;
            ErrorInfo error;
            if (!resolveCandidate(*path, {}, &candidate, &error)) {
                qCCritical(lcBatchProcessRuntime) << "Rejected built-in script path" << *path << error.diagnosticText;
                reportLoadError(*path, error, true);
                return false;
            }
            candidate.builtin = true;
            candidate.owner = registration.owner;
            return loadCandidate(candidate, loadedIds);
        }

        std::unique_ptr<Script> script(new Script(QString(), QString(), true));
        setCurrentScript(script.get());

        ErrorInfo error;
        QJSValue definition;
        const auto owner = registration.owner;
        const auto factory = std::get<BatchProcessInterface::BuiltinScriptFactory>(registration.source);
        try {
            definition = factory(m_context.get());
            if (m_engine->hasError()) {
                error = errorInfo(m_engine->catchError());
            } else if (definition.isError()) {
                error = errorInfo(definition);
            } else if (!owner) {
                error = BatchProcessInterface::tr("The owner was destroyed while the built-in script factory was running.");
            }
        } catch (const std::exception &exception) {
            error = QString::fromLocal8Bit(exception.what());
        } catch (...) {
            error = builtinScriptFactoryExceptionText();
        }
        if (!error.isEmpty()) {
            rejectScript(script.get(), error);
            return false;
        }

        auto defineScriptBridge = new DefineScriptBridge(this, script.get(), m_engine.get());
        const auto defineScriptFunction = m_runtimeHelpers.property(QStringLiteral("makeDefineScript")).call({m_engine->newQObject(defineScriptBridge)});
        if (m_engine->hasError()) {
            error = errorInfo(m_engine->catchError());
        } else if (defineScriptFunction.isError()) {
            error = errorInfo(defineScriptFunction);
        }

        QJSValue validatedDefinition;
        if (error.isEmpty()) {
            validatedDefinition = defineScriptFunction.call({definition});
            if (m_engine->hasError()) {
                error = errorInfo(m_engine->catchError());
            } else if (validatedDefinition.isError()) {
                error = errorInfo(validatedDefinition);
            }
        }

        auto definitionsIt = m_definitions.find(script.get());
        const DefinitionRecord *selected = nullptr;
        if (definitionsIt != m_definitions.end()) {
            const auto &definitions = std::as_const(definitionsIt.value());
            const auto selectedIt = std::ranges::find_if(definitions, [&validatedDefinition](const DefinitionRecord &record) {
                return record.definition.strictlyEquals(validatedDefinition);
            });
            if (selectedIt != definitions.cend()) {
                selected = &*selectedIt;
            }
        }
        if (error.isEmpty() && !selected) {
            error = BatchProcessInterface::tr("The built-in script factory did not return a valid script definition.");
        }
        if (!error.isEmpty()) {
            rejectScript(script.get(), error);
            return false;
        }

        return commitScript(std::move(script), *selected, loadedIds);
    }

    bool BatchProcessRuntime::commitScript(std::unique_ptr<Script> script, const DefinitionRecord &definition, QSet<QString> *loadedIds) {
        if (loadedIds->contains(definition.metadata.id())) {
            rejectScript(script.get(), ErrorInfo(BatchProcessInterface::tr("Script ID %1 is already loaded.").arg(quoted(definition.metadata.id()))));
            return false;
        }

        script->d_func()->metadata = definition.metadata;
        for (const auto &actionDefinition : definition.actions) {
            auto action = new ScriptAction(script.get(), script.get());
            action->d_func()->name = actionDefinition.name;
            action->d_func()->description = actionDefinition.description;
            action->d_func()->requiresProject = actionDefinition.requiresProject;
            action->d_func()->executeFunction = actionDefinition.execute;
            script->d_func()->actions.append(action);
        }

        for (const auto &methodDefinition : definition.methods) {
            auto method = new ScriptMethod(script.get(), script.get());
            method->d_func()->metadata = methodDefinition.metadata;
            method->d_func()->executeFunction = methodDefinition.execute;
            script->d_func()->methods.append(method);
        }
        script->d_func()->panels = definition.panels;
        loadScriptPanels(script.get());

        loadedIds->insert(definition.metadata.id());
        qCInfo(lcBatchProcessRuntime) << "Loaded script" << definition.metadata.id() << script->filePath() << "actions" << script->actions().size() << "methods" << script->methods().size() << "panels" << definition.panels.size();
        m_definitions.remove(script.get());
        m_scripts.append(script.release());
        clearExecutionContext();
        return true;
    }

    void BatchProcessRuntime::loadScriptPanels(Script *script) {
        const auto scriptId = script->metadata().id();
        for (auto &panel : script->d_func()->panels) {
            auto component = new QQmlComponent(Core::RuntimeInterface::qmlEngine(), script);
            panel.qmlComponent = component;

            const auto path = resolvePanelComponent(script, panel.component);
            if (path.isEmpty()) {
                ScriptPanel::reportError(scriptId, panel.name, JavaScriptEngineHelper::filePathToSourceUrl(panel.component),
                                         BatchProcessInterface::tr("Panel component %1 does not resolve to a file the script can access.").arg(quoted(panel.component)));
                continue;
            }

            const auto source = JavaScriptEngineHelper::filePathToSourceUrl(path);
            const auto reportError = [component, scriptId, name = panel.name, source] {
                if (!component->isReady()) {
                    ScriptPanel::reportError(scriptId, name, source, component->errorString().trimmed());
                }
            };
            component->loadUrl(source);
            if (component->isLoading()) {
                QObject::connect(component, &QQmlComponent::statusChanged, component, reportError, Qt::SingleShotConnection);
            } else {
                reportError();
            }
        }
    }

    void BatchProcessRuntime::setCurrentScript(Script *script) {
        auto contextPrivate = m_context->d_func();
        contextPrivate->script = script;
        contextPrivate->action = nullptr;
        contextPrivate->method = nullptr;
        contextPrivate->windowInterface = nullptr;
        contextPrivate->projectWindowInterface = nullptr;
        contextPrivate->projectDocumentContext = nullptr;
    }

    void BatchProcessRuntime::rejectScript(Script *script, const ErrorInfo &error) {
        qCCritical(lcBatchProcessRuntime) << (script->isBuiltin() ? "Rejected built-in script" : "Rejected script candidate") << script->filePath() << error.diagnosticText;
        reportLoadError(script->filePath(), error, script->isBuiltin());
        purgeScriptModules(script);
        m_definitions.remove(script);
        clearExecutionContext();
    }

    void BatchProcessRuntime::purgeScriptModules(Script *script) {
        m_fileModules.remove(script);
    }

    bool BatchProcessRuntime::executeAction(ScriptAction *action, Core::ActionWindowInterfaceBase *windowInterface) {
        if (m_executing || currentScript()) {
            qCWarning(lcBatchProcessRuntime) << "Rejected reentrant action execution";
            return false;
        }

        const auto script = action ? action->script() : nullptr;
        if (!script || !m_scripts.contains(script) || !script->actions().contains(action)) {
            qCWarning(lcBatchProcessRuntime) << "Rejected action from an inactive runtime";
            return false;
        }

        auto projectWindowInterface = qobject_cast<Core::ProjectWindowInterface *>(windowInterface);
        if (action->requiresProject() && !projectWindowInterface) {
            qCWarning(lcBatchProcessRuntime) << "Action requires a project" << script->metadata().id() << action->name();
            SVS::MessageBox::warning(
                Core::RuntimeInterface::qmlEngine(),
                windowInterface ? windowInterface->window() : nullptr,
                BatchProcessInterface::tr("Project Required"),
                BatchProcessInterface::tr("The action %1 requires an open project.").arg(quoted(action->name()))
            );
            return false;
        }

        m_engine->setInterrupted(false);
        m_executing = true;
        auto contextPrivate = m_context->d_func();
        contextPrivate->script = script;
        contextPrivate->action = action;
        contextPrivate->method = nullptr;
        contextPrivate->windowInterface = windowInterface;
        contextPrivate->projectWindowInterface = projectWindowInterface;
        contextPrivate->projectDocumentContext = projectWindowInterface ? projectWindowInterface->projectDocumentContext() : nullptr;

        qCInfo(lcBatchProcessRuntime) << "Starting script action" << script->metadata().id() << action->name();
        runExecutionCallbacks(true);

        bool succeeded = true;
        ErrorInfo error;
        m_interfacePrivate->beginExecution(m_engine.get());
        const auto result = m_runtimeHelpers.property(QStringLiteral("invokeAction")).call({action->executeFunction()});
        const auto wasInterrupted = m_engine->isInterrupted();
        const auto terminatedByWatchdog = m_interfacePrivate->endExecution(m_engine.get());
        if (terminatedByWatchdog && (wasInterrupted || result.isError() || !result.property(QStringLiteral("ok")).toBool())) {
            if (m_engine->hasError()) {
                m_engine->catchError();
            }
            succeeded = false;
            error = BatchProcessInterface::tr("The script execution was terminated because it exceeded the timeout.");
        } else if (result.isError()) {
            succeeded = false;
            error = errorInfo(result);
        } else if (!result.property(QStringLiteral("ok")).toBool()) {
            succeeded = false;
            error = errorInfo(result.property(QStringLiteral("error")));
        } else {
            const auto returnValue = result.property(QStringLiteral("value"));
            if (returnValue.isObject() || returnValue.isCallable()) {
                m_interfacePrivate->beginExecution(m_engine.get());
                const auto then = returnValue.property(QStringLiteral("then"));
                const auto thenWasInterrupted = m_engine->isInterrupted();
                const auto thenTerminatedByWatchdog = m_interfacePrivate->endExecution(m_engine.get());
                if (thenTerminatedByWatchdog && (thenWasInterrupted || m_engine->hasError())) {
                    if (m_engine->hasError()) {
                        m_engine->catchError();
                    }
                    succeeded = false;
                    error = BatchProcessInterface::tr("The script execution was terminated because it exceeded the timeout.");
                } else if (m_engine->hasError()) {
                    succeeded = false;
                    error = errorInfo(m_engine->catchError());
                } else if (then.isCallable()) {
                    succeeded = false;
                    error = BatchProcessInterface::tr("The action returned a Promise or another thenable. Batch Process actions must complete synchronously.");
                }
            }
        }

        runExecutionCallbacks(false);

        if (!succeeded) {
            qCCritical(lcBatchProcessRuntime) << "Script action failed" << script->metadata().id() << action->name() << error.diagnosticText;
            reportExecutionError(action, windowInterface, error);
        }
        qCInfo(lcBatchProcessRuntime) << "Finished script action" << script->metadata().id() << action->name() << "success" << succeeded;

        m_engine->setInterrupted(false);
        clearExecutionContext();
        m_executing = false;
        return succeeded;
    }

    ScriptMethodResult BatchProcessRuntime::executeMethod(ScriptMethod *method, const QJsonObject &params, Core::ActionWindowInterfaceBase *windowInterface) {
        if (m_executing || currentScript()) {
            return ScriptMethodResult::internalError(QStringLiteral("Error"), QStringLiteral("A script is already loading or executing."));
        }
        Script *script{};
        for (const auto candidate : std::as_const(m_scripts)) {
            if (candidate->methods().contains(method)) {
                script = candidate;
                break;
            }
        }
        if (!script) {
            return ScriptMethodResult::internalError(QStringLiteral("TypeError"), QStringLiteral("The method does not belong to the active runtime."));
        }

        QString moduleError;
        const auto runtimeModule = loadRegisteredModule(QStringLiteral("diffscope:runtime"), &moduleError);
        if (!moduleError.isEmpty()) {
            return ScriptMethodResult::internalError(QStringLiteral("Error"), moduleError);
        }

        m_engine->setInterrupted(false);
        m_executing = true;
        setCurrentScript(script);
        auto contextPrivate = m_context->d_func();
        contextPrivate->method = method;
        contextPrivate->windowInterface = windowInterface;
        contextPrivate->projectWindowInterface = qobject_cast<Core::ProjectWindowInterface *>(windowInterface);
        contextPrivate->projectDocumentContext = contextPrivate->projectWindowInterface ? contextPrivate->projectWindowInterface->projectDocumentContext() : nullptr;

        qCInfo(lcBatchProcessRuntime) << "Starting script method" << script->metadata().id() << method->name();
        runExecutionCallbacks(true);

        m_interfacePrivate->beginExecution(m_engine.get());
        const auto invocation = m_runtimeHelpers.property(QStringLiteral("invokeMethod")).call({
            method->executeFunction(),
            m_engine->toScriptValue(params.toVariantMap()),
            runtimeModule.property(QStringLiteral("MethodLogicError")),
        });
        const auto wasInterrupted = m_engine->isInterrupted();
        const auto terminatedByWatchdog = m_interfacePrivate->endExecution(m_engine.get());

        ScriptMethodResult result;
        ErrorInfo error;
        if (terminatedByWatchdog && (wasInterrupted || m_engine->hasError() || invocation.isError() || !invocation.property(QStringLiteral("ok")).toBool())) {
            if (m_engine->hasError()) {
                m_engine->catchError();
            }
            const auto message = BatchProcessInterface::tr("The script execution was terminated because it exceeded the timeout.");
            result = ScriptMethodResult::internalError(QStringLiteral("Error"), message);
            error = message;
        } else if (m_engine->hasError() || invocation.isError()) {
            const auto errorValue = m_engine->hasError() ? m_engine->catchError() : invocation;
            const auto name = errorValue.property(QStringLiteral("name")).toString();
            const auto message = errorValue.property(QStringLiteral("message")).toString();
            result = ScriptMethodResult::internalError(name, message);
            error = errorInfo(errorValue);
        } else if (invocation.property(QStringLiteral("ok")).toBool()) {
            const auto value = invocation.property(QStringLiteral("value"));
            QJsonParseError parseError{};
            const auto jsonValue = value.isUndefined() ? QJsonValue(QJsonValue::Undefined) : QJsonValue::fromJson(value.toString().toUtf8(), &parseError);
            if (parseError.error == QJsonParseError::NoError) {
                result = ScriptMethodResult::success(jsonValue);
            } else {
                const auto message = QStringLiteral("Failed to parse the method result as JSON (error %1 at offset %2).").arg(static_cast<int>(parseError.error)).arg(parseError.offset);
                result = ScriptMethodResult::internalError(QStringLiteral("TypeError"), message);
                error = message;
            }
        } else {
            const auto name = invocation.property(QStringLiteral("name")).toString();
            const auto message = invocation.property(QStringLiteral("message")).toString();
            if (invocation.property(QStringLiteral("logicError")).toBool()) {
                const auto data = invocation.property(QStringLiteral("data"));
                result = ScriptMethodResult::logicError(name, message, data.isUndefined() ? QJsonValue(QJsonValue::Undefined) : QJsonValue::fromJson(data.toString().toUtf8()));
            } else {
                result = ScriptMethodResult::internalError(name, message);
            }
            error = errorInfo(invocation.property(QStringLiteral("error")));
        }

        JavaScriptEngineHelper::takeExceptionStackTrace(m_engine.get());
        runExecutionCallbacks(false);
        if (result.status() != ScriptMethodResult::Success) {
            qCCritical(lcBatchProcessRuntime) << "Script method failed" << script->metadata().id() << method->name() << error.diagnosticText;
            appendConsoleError(error.message, error.stackTrace);
        }
        qCInfo(lcBatchProcessRuntime) << "Finished script method" << script->metadata().id() << method->name() << "status" << result.status();
        m_engine->setInterrupted(false);
        clearExecutionContext();
        m_executing = false;
        return result;
    }

    ScriptMethodResult BatchProcessRuntime::translate(Script *script, const QList<QJsonValue> &arguments) {
        if (!m_scripts.contains(script)) {
            return ScriptMethodResult::internalError(QStringLiteral("ReferenceError"), BatchProcessInterface::tr("The panel script is no longer active."));
        }

        QString errorMessage;
        loadRegisteredModule(QStringLiteral("diffscope:runtime"), &errorMessage);
        if (!errorMessage.isEmpty()) {
            return ScriptMethodResult::internalError(QStringLiteral("Error"), errorMessage);
        }

        QJSValueList values{QJSValue(RuntimeModuleExtension::scriptIdentity(script))};
        values.reserve(arguments.size() + 1);
        for (const auto &argument : arguments) {
            values.append(argument.isUndefined() ? QJSValue() : m_engine->toScriptValue(argument.toVariant()));
        }
        const QJSManagedValue translate(m_context->d_func()->translate, m_engine.get());
        const auto value = translate.call(values);
        if (m_engine->hasError()) {
            const auto error = m_engine->catchError();
            JavaScriptEngineHelper::takeExceptionStackTrace(m_engine.get());
            if (error.isError()) {
                return ScriptMethodResult::internalError(error.property(QStringLiteral("name")).toString(), error.property(QStringLiteral("message")).toString());
            }
            return ScriptMethodResult::internalError({}, error.toString());
        }
        return ScriptMethodResult::success(value.isUndefined() ? QJsonValue(QJsonValue::Undefined) : QJsonValue::fromVariant(value.toVariant()));
    }

    void BatchProcessRuntime::runExecutionCallbacks(bool starting) {
        const auto callbacks = starting ? m_executionStartedCallbacks : m_executionFinishedCallbacks;
        for (const auto &registration : callbacks) {
            if (!registration.owner || !registration.callback) {
                continue;
            }
            try {
                registration.callback(m_context.get());
                if (m_engine->hasError()) {
                    qCCritical(lcBatchProcessRuntime) << "Execution callback failed" << "starting" << starting << errorText(m_engine->catchError());
                }
            } catch (const std::exception &error) {
                qCCritical(lcBatchProcessRuntime) << "Execution callback threw" << "starting" << starting << error.what();
            } catch (...) {
                qCCritical(lcBatchProcessRuntime) << "Execution callback threw" << "starting" << starting << callbackExceptionText();
            }
        }
    }

    void BatchProcessRuntime::removeOwner(QObject *owner) {
        auto belongsToOwner = [owner](const auto &registration) {
            return !registration.owner || registration.owner.data() == owner;
        };
        erase_if(m_builtinScriptRegistrations, belongsToOwner);
        erase_if(m_moduleRegistrations, belongsToOwner);
        erase_if(m_globalObjectRegistrations, belongsToOwner);
        erase_if(m_engineExtensionRegistrations, belongsToOwner);
        erase_if(m_executionStartedCallbacks, belongsToOwner);
        erase_if(m_executionFinishedCallbacks, belongsToOwner);

        for (auto it = m_registeredModules.begin(); it != m_registeredModules.end();) {
            const auto stillRegistered = std::ranges::any_of(m_moduleRegistrations, [&it](const ModuleRegistration &registration) {
                return registration.name == it.key();
            });
            if (!stillRegistered) {
                it = m_registeredModules.erase(it);
            } else {
                ++it;
            }
        }
    }

    QList<Script *> BatchProcessRuntime::scripts() const {
        return m_scripts;
    }

    Script *BatchProcessRuntime::currentScript() const {
        return m_context ? m_context->script() : nullptr;
    }

    ScriptExecutionContext *BatchProcessRuntime::executionContext() const {
        return m_context.get();
    }

    void BatchProcessRuntime::reportLoadError(const QString &scriptPath, const ErrorInfo &error, bool builtin) const {
        appendConsoleError(error.message, error.stackTrace);
        if (builtin) {
            Core::CoreInterface::sendNotification(
                SVS::SVSCraft::Critical,
                BatchProcessInterface::tr("Batch Process"),
                BatchProcessInterface::tr("Failed to load a built-in script:\n\n%1").arg(error.diagnosticText)
            );
            return;
        }
        Core::CoreInterface::sendNotification(
            SVS::SVSCraft::Critical,
            BatchProcessInterface::tr("Batch Process"),
            BatchProcessInterface::tr("Failed to load script %1:\n\n%2").arg(quoted(nativeScriptPath(scriptPath)), error.diagnosticText)
        );
    }

    void BatchProcessRuntime::reportRuntimeError(const QString &component, const ErrorInfo &error) const {
        appendConsoleError(error.message, error.stackTrace);
        Core::CoreInterface::sendNotification(
            SVS::SVSCraft::Critical,
            BatchProcessInterface::tr("Batch Process"),
            BatchProcessInterface::tr("Failed to initialize %1:\n\n%2").arg(quoted(component), error.diagnosticText)
        );
    }

    void BatchProcessRuntime::reportExecutionError(ScriptAction *action, Core::ActionWindowInterfaceBase *windowInterface, const ErrorInfo &error) const {
        appendConsoleError(error.message, error.stackTrace);
        SVS::MessageBox::critical(
            Core::RuntimeInterface::qmlEngine(),
            windowInterface ? windowInterface->window() : nullptr,
            BatchProcessInterface::tr("Batch Process"),
            BatchProcessInterface::tr("Script %1, action %2 failed:\n\n%3").arg(quoted(action->script()->metadata().name()), quoted(action->name()), error.diagnosticText)
        );
    }

    BatchProcessRuntime::ErrorInfo BatchProcessRuntime::errorInfo(const QJSValue &error, const QString &fallbackFilePath) const {
        auto javaScriptStackTrace = JavaScriptEngineHelper::stackTrace(error);
        const auto exceptionStackTrace = JavaScriptEngineHelper::takeExceptionStackTrace(m_engine.get());
        if (javaScriptStackTrace.isEmpty()) {
            javaScriptStackTrace = exceptionStackTrace;
        }

        QString message;
        QString fileName;
        auto stack = JavaScriptEngineHelper::formatStackTrace(javaScriptStackTrace);
        auto lineNumber = 0;

        if (error.isError()) {
            const auto name = error.property(QStringLiteral("name")).toString();
            message = error.property(QStringLiteral("message")).toString();
            if (!name.isEmpty() && name != QStringLiteral("Error")) {
                message = message.isEmpty() ? name : QStringLiteral("%1: %2").arg(name, message);
            }
            fileName = error.property(QStringLiteral("fileName")).toString();
            lineNumber = error.property(QStringLiteral("lineNumber")).toInt();
            if (stack.isEmpty()) {
                stack = error.property(QStringLiteral("stack")).toString();
            }
        } else if (error.isString() || error.isNumber() || error.isBool() || error.isNull() || error.isUndefined()) {
            message = error.toString();
        } else if (error.isCallable()) {
            message = BatchProcessInterface::tr("The script threw a function value.");
        } else if (error.isObject()) {
            message = BatchProcessInterface::tr("The script threw a non-Error object.");
        } else {
            message = error.toString();
        }
        if (message.isEmpty()) {
            message = BatchProcessInterface::tr("The script threw an unidentified value.");
        }
        const auto hasErrorFileName = !fileName.isEmpty();
        const auto fileUrl = hasErrorFileName ? QUrl(fileName) : JavaScriptEngineHelper::filePathToSourceUrl(fallbackFilePath);

        QString location;
        if (!fileUrl.isEmpty()) {
            const auto displayPath = JavaScriptEngineHelper::sourceDisplayPath(fileUrl);
            location = lineNumber > 0 ? QStringLiteral("%1:%2").arg(displayPath).arg(lineNumber) : displayPath;
        } else if (lineNumber > 0) {
            location = QStringLiteral("<anonymous>:%1").arg(lineNumber);
        }

        QStringList parts;
        parts.append(message);
        if (!location.isEmpty() && !message.contains(location)) {
            parts.append(BatchProcessInterface::tr("Location: %1").arg(location));
        }
        if (!stack.isEmpty() && stack != message) {
            parts.append(stack);
        }

        ErrorInfo result;
        result.message = message;
        result.diagnosticText = parts.join(QLatin1Char('\n'));
        result.errorValue = error;
        result.hasErrorValue = true;
        result.stackTrace = std::move(javaScriptStackTrace);
        if (!fileUrl.isEmpty()) {
            auto matchingFrame = std::ranges::find_if(result.stackTrace, [&fileUrl](const JavaScriptStackFrame &frame) {
                if (frame.fileUrl.isLocalFile() && fileUrl.isLocalFile()) {
                    return pathsEqual(frame.fileUrl.toLocalFile(), fileUrl.toLocalFile());
                }
                return frame.fileUrl == fileUrl;
            });
            if (matchingFrame != result.stackTrace.end()) {
                if (matchingFrame->line < 1 && lineNumber > 0) {
                    matchingFrame->line = lineNumber;
                }
            } else if (result.stackTrace.isEmpty() || hasErrorFileName) {
                result.stackTrace.prepend({{}, fileUrl, lineNumber, -1});
            }
        } else if (result.stackTrace.isEmpty() && lineNumber > 0) {
            result.stackTrace.prepend({{}, {}, lineNumber, -1});
        }
        return result;
    }

    QString BatchProcessRuntime::errorText(const QJSValue &error, const QString &fallbackFilePath) const {
        return errorInfo(error, fallbackFilePath).diagnosticText;
    }

    void BatchProcessRuntime::clearExecutionContext() {
        if (!m_context) {
            return;
        }
        auto contextPrivate = m_context->d_func();
        contextPrivate->script = nullptr;
        contextPrivate->action = nullptr;
        contextPrivate->method = nullptr;
        contextPrivate->windowInterface = nullptr;
        contextPrivate->projectWindowInterface = nullptr;
        contextPrivate->projectDocumentContext = nullptr;
    }

}

#include "BatchProcessRuntime.moc"
#include "moc_BatchProcessRuntime.cpp"
