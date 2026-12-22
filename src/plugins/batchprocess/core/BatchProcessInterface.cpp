// SPDX-FileCopyrightText: Team OpenVPI
// SPDX-License-Identifier: LGPL-3.0-or-later

#include "BatchProcessInterface.h"
#include "BatchProcessInterface_p.h"

#include <algorithm>
#include <utility>

#include <QDir>
#include <QFileInfo>
#include <QJSEngine>
#include <QLoggingCategory>
#include <QThread>
#include <QUrl>

#include <batchprocess/ErrorInfo.h>
#include <batchprocess/FileSystemAccessInterface.h>
#include <batchprocess/Script.h>
#include <batchprocess/ScriptExecutionContext.h>
#include <batchprocess/internal/BatchProcessRuntime.h>
#include <batchprocess/internal/BatchProcessSettings.h>
#include <batchprocess/internal/ScriptWatchdog.h>
#include <batchprocess/private/ScriptMethodResult_p.h>

namespace BatchProcess {

    Q_STATIC_LOGGING_CATEGORY(lcBatchProcessInterface, "diffscope.batchprocess.interface")

    static BatchProcessInterface *m_instance = nullptr;

    namespace {

        bool reservedGlobalName(const QString &name) {
            return name == QStringLiteral("defineScript") || name == QStringLiteral("require") || name == QStringLiteral("module");
        }

    }

    BatchProcessInterfacePrivate::BatchProcessInterfacePrivate(BatchProcessInterface *q) : q_ptr(q) {
        actionModel = new Internal::ScriptActionModel(q);
        watchdog = std::make_unique<Internal::ScriptWatchdog>();
    }

    BatchProcessInterfacePrivate::~BatchProcessInterfacePrivate() = default;

    void BatchProcessInterfacePrivate::watchOwner(QObject *owner) {
        const auto alreadyWatched = std::ranges::any_of(watchedOwners, [owner](const QPointer<QObject> &item) {
            return item.data() == owner;
        });
        if (alreadyWatched) {
            return;
        }
        watchedOwners.append(owner);
        QObject::connect(owner, &QObject::destroyed, q_ptr, [this](QObject *destroyedOwner) {
            removeOwner(destroyedOwner);
        });
    }

    void BatchProcessInterfacePrivate::removeOwner(QObject *owner) {
        if (runtime) {
            runtime->removeOwner(owner);
        }
        if (loadingRuntime && loadingRuntime != runtime.get()) {
            loadingRuntime->removeOwner(owner);
        }
        auto belongsToOwner = [owner](const auto &registration) {
            return !registration.owner || registration.owner.data() == owner;
        };
        erase_if(builtinScriptRegistrations, belongsToOwner);
        erase_if(moduleRegistrations, belongsToOwner);
        erase_if(globalObjectRegistrations, belongsToOwner);
        erase_if(engineExtensionRegistrations, belongsToOwner);
        erase_if(executionStartedCallbacks, belongsToOwner);
        erase_if(executionFinishedCallbacks, belongsToOwner);
        erase_if(docLinkRegistrations, belongsToOwner);
        erase_if(watchedOwners, [owner](const QPointer<QObject> &item) {
            return !item || item.data() == owner;
        });
        qCDebug(lcBatchProcessInterface) << "Removed registrations for destroyed owner" << owner;
    }

    void BatchProcessInterfacePrivate::refreshActionModel() {
        actionModel->setScripts(runtime ? runtime->scripts() : QList<Script *>{});
    }

    void BatchProcessInterfacePrivate::beginExecution(QJSEngine *engine) {
        const auto timeoutMilliseconds = Internal::BatchProcessSettings::instance()
                                             ? Internal::BatchProcessSettings::scriptTimeoutMilliseconds()
                                             : Internal::BatchProcessSettings::DefaultScriptTimeoutMilliseconds;
        watchdog->beginExecution(engine, timeoutMilliseconds);
    }

    bool BatchProcessInterfacePrivate::endExecution(QJSEngine *engine) {
        return watchdog->endExecution(engine);
    }

    void BatchProcessInterfacePrivate::interruptCurrentExecution() {
        watchdog->interruptCurrentExecution();
    }

    void BatchProcessInterfacePrivate::pauseWatchdog() {
        watchdog->pause();
    }

    void BatchProcessInterfacePrivate::resumeWatchdog() {
        watchdog->resume();
    }

    BatchProcessInterface::BatchProcessInterface(QObject *parent)
        : QObject(parent), d_ptr(new BatchProcessInterfacePrivate(this)) {
        Q_ASSERT(!m_instance);
        m_instance = this;
    }

    BatchProcessInterface::~BatchProcessInterface() {
        Q_D(BatchProcessInterface);
        d->actionModel->setScripts({});
        d->runtime.reset();
        m_instance = nullptr;
    }

    BatchProcessInterface *BatchProcessInterface::instance() {
        return m_instance;
    }

    bool BatchProcessInterface::registerBuiltinScript(QObject *owner, BuiltinScriptFactory factory) {
        Q_D(BatchProcessInterface);
        if (!owner || !factory) {
            qCWarning(lcBatchProcessInterface) << "Rejected built-in script registration";
            return false;
        }
        d->builtinScriptRegistrations.append({owner, std::move(factory)});
        d->watchOwner(owner);
        qCDebug(lcBatchProcessInterface) << "Registered built-in script";
        return true;
    }

    bool BatchProcessInterface::registerBuiltinScriptPath(QObject *owner, const QString &path) {
        Q_D(BatchProcessInterface);
        const QFileInfo pathInfo(path);
        const auto singleFile = pathInfo.isFile() && pathInfo.suffix().compare(QStringLiteral("js"), Qt::CaseInsensitive) == 0;
        const auto package = pathInfo.isDir() && QFileInfo(QDir(pathInfo.absoluteFilePath()).filePath(QStringLiteral("index.js"))).isFile();
        if (!owner || path.isEmpty() || (!singleFile && !package)) {
            qCWarning(lcBatchProcessInterface) << "Rejected built-in script path registration" << path;
            return false;
        }
        const auto absolutePath = pathInfo.absoluteFilePath();
        d->builtinScriptRegistrations.append({owner, absolutePath});
        d->watchOwner(owner);
        qCDebug(lcBatchProcessInterface) << "Registered built-in script path" << absolutePath;
        return true;
    }

    bool BatchProcessInterface::registerModule(const QString &name, QObject *owner, ModuleFactory factory) {
        Q_D(BatchProcessInterface);
        if (!owner || !factory || name.trimmed().isEmpty() || name != name.trimmed() || name.startsWith(QLatin1Char('.')) || name.startsWith(QLatin1Char('/')) || QDir::isAbsolutePath(name)) {
            qCWarning(lcBatchProcessInterface) << "Rejected module registration" << name;
            return false;
        }
        if (std::ranges::any_of(d->moduleRegistrations, [&name](const auto &registration) {
                return registration.name == name;
            })) {
            qCWarning(lcBatchProcessInterface) << "Rejected duplicate module registration" << name;
            return false;
        }
        d->moduleRegistrations.append({name, owner, std::move(factory)});
        d->watchOwner(owner);
        qCDebug(lcBatchProcessInterface) << "Registered module" << name;
        return true;
    }

    bool BatchProcessInterface::registerGlobalObject(const QString &name, QObject *owner, GlobalObjectFactory factory) {
        Q_D(BatchProcessInterface);
        if (!owner || !factory || name.trimmed().isEmpty() || name != name.trimmed() || reservedGlobalName(name)) {
            qCWarning(lcBatchProcessInterface) << "Rejected global object registration" << name;
            return false;
        }
        if (std::ranges::any_of(d->globalObjectRegistrations, [&name](const auto &registration) {
                return registration.name == name;
            })) {
            qCWarning(lcBatchProcessInterface) << "Rejected duplicate global object registration" << name;
            return false;
        }
        d->globalObjectRegistrations.append({name, owner, std::move(factory)});
        d->watchOwner(owner);
        qCDebug(lcBatchProcessInterface) << "Registered global object" << name;
        return true;
    }

    bool BatchProcessInterface::registerEngineExtension(QObject *owner, EngineExtension extension) {
        Q_D(BatchProcessInterface);
        if (!owner || !extension) {
            qCWarning(lcBatchProcessInterface) << "Rejected engine extension registration";
            return false;
        }
        d->engineExtensionRegistrations.append({owner, std::move(extension)});
        d->watchOwner(owner);
        qCDebug(lcBatchProcessInterface) << "Registered engine extension";
        return true;
    }

    bool BatchProcessInterface::registerExecutionStartedCallback(QObject *owner, ExecutionCallback callback) {
        Q_D(BatchProcessInterface);
        if (!owner || !callback) {
            qCWarning(lcBatchProcessInterface) << "Rejected execution-start callback registration";
            return false;
        }
        d->executionStartedCallbacks.append({owner, std::move(callback)});
        d->watchOwner(owner);
        qCDebug(lcBatchProcessInterface) << "Registered execution-start callback";
        return true;
    }

    bool BatchProcessInterface::registerExecutionFinishedCallback(QObject *owner, ExecutionCallback callback) {
        Q_D(BatchProcessInterface);
        if (!owner || !callback) {
            qCWarning(lcBatchProcessInterface) << "Rejected execution-finished callback registration";
            return false;
        }
        d->executionFinishedCallbacks.append({owner, std::move(callback)});
        d->watchOwner(owner);
        qCDebug(lcBatchProcessInterface) << "Registered execution-finished callback";
        return true;
    }

    bool BatchProcessInterface::registerDocLink(QObject *owner, const QString &name, const QString &description, const QString &url) {
        Q_D(BatchProcessInterface);
        if (!owner) {
            qCWarning(lcBatchProcessInterface) << "Rejected doc link registration";
            return false;
        }
        d->docLinkRegistrations.append({owner, name, description, url});
        d->watchOwner(owner);
        const QUrl parsedUrl(url);
        if (parsedUrl.isValid() && parsedUrl.isLocalFile()) {
            FileSystemAccessInterface::instance()->grantDocumentationReadPermission(owner, parsedUrl.toLocalFile());
        }
        qCDebug(lcBatchProcessInterface) << "Registered doc link" << name;
        return true;
    }

    QList<DocLink> BatchProcessInterface::docLinks() const {
        Q_D(const BatchProcessInterface);
        QList<DocLink> result;
        result.reserve(d->docLinkRegistrations.size());
        for (const auto &registration : d->docLinkRegistrations) {
            result.append({registration.name, registration.description, registration.url});
        }
        return result;
    }

    QList<Script *> BatchProcessInterface::scripts() const {
        Q_D(const BatchProcessInterface);
        if (!d->runtime) {
            return {};
        }
        return d->runtime->scripts();
    }

    Script *BatchProcessInterface::currentScript() const {
        Q_D(const BatchProcessInterface);
        const auto activeRuntime = d->loadingRuntime ? d->loadingRuntime : d->runtime.get();
        return activeRuntime ? activeRuntime->currentScript() : nullptr;
    }

    ScriptExecutionContext *BatchProcessInterface::executionContext() const {
        Q_D(const BatchProcessInterface);
        const auto activeRuntime = d->loadingRuntime ? d->loadingRuntime : d->runtime.get();
        return activeRuntime ? activeRuntime->executionContext() : nullptr;
    }

    bool BatchProcessInterface::reloadScripts() {
        Q_D(BatchProcessInterface);
        if (d->reloading || d->creatingPanel || (d->runtime && d->runtime->currentScript())) {
            qCWarning(lcBatchProcessInterface) << "Rejected reentrant script reload";
            return false;
        }

        d->reloading = true;
        qCInfo(lcBatchProcessInterface) << "Reloading scripts from" << Internal::BatchProcessSettings::scriptDirectory();
        auto nextRuntime = std::make_unique<Internal::BatchProcessRuntime>(d);
        d->loadingRuntime = nextRuntime.get();
        const auto initialized = nextRuntime->initialize(Internal::BatchProcessSettings::scriptDirectory());
        d->loadingRuntime = nullptr;
        if (!initialized) {
            d->reloading = false;
            return false;
        }

        auto oldRuntime = std::move(d->runtime);
        d->runtime = std::move(nextRuntime);
        d->refreshActionModel();
        oldRuntime.reset();
        d->reloading = false;
        qCInfo(lcBatchProcessInterface) << "Scripts reloaded" << d->runtime->scripts().size();
        Q_EMIT scriptsReloaded();
        return true;
    }

    bool BatchProcessInterface::executeAction(ScriptAction *action, Core::ActionWindowInterfaceBase *windowInterface) {
        Q_D(BatchProcessInterface);
        if (d->reloading || !d->runtime) {
            qCWarning(lcBatchProcessInterface) << "Rejected script action execution while runtime is unavailable";
            return false;
        }
        return d->runtime->executeAction(action, windowInterface);
    }

    void BatchProcessInterface::interruptCurrentExecution() {
        Q_D(BatchProcessInterface);
        d->interruptCurrentExecution();
    }

    BatchProcessInterface::ScopedWatchdogPause::ScopedWatchdogPause()
        : ScopedWatchdogPause(BatchProcessInterface::instance()) {
    }

    BatchProcessInterface::ScopedWatchdogPause::ScopedWatchdogPause(BatchProcessInterface *batchProcessInterface)
        : m_interface(batchProcessInterface) {
        if (m_interface) {
            m_interface->pauseWatchdog();
            m_active = true;
        }
    }

    BatchProcessInterface::ScopedWatchdogPause::~ScopedWatchdogPause() {
        resume();
    }

    BatchProcessInterface::ScopedWatchdogPause::ScopedWatchdogPause(ScopedWatchdogPause &&other) noexcept
        : m_interface(other.m_interface), m_active(std::exchange(other.m_active, false)) {
        other.m_interface = nullptr;
    }

    BatchProcessInterface::ScopedWatchdogPause &BatchProcessInterface::ScopedWatchdogPause::operator=(ScopedWatchdogPause &&other) noexcept {
        if (this != &other) {
            resume();
            m_interface = other.m_interface;
            m_active = std::exchange(other.m_active, false);
            other.m_interface = nullptr;
        }
        return *this;
    }

    void BatchProcessInterface::ScopedWatchdogPause::resume() {
        if (!m_active) {
            return;
        }
        m_active = false;
        if (m_interface) {
            m_interface->resumeWatchdog();
        }
        m_interface = nullptr;
    }

    void BatchProcessInterface::pauseWatchdog() {
        Q_D(BatchProcessInterface);
        d->pauseWatchdog();
    }

    void BatchProcessInterface::resumeWatchdog() {
        Q_D(BatchProcessInterface);
        d->resumeWatchdog();
    }

    ScriptMethodResult BatchProcessInterface::executeMethod(ScriptMethod *method, const QJsonObject &params, Core::ActionWindowInterfaceBase *windowInterface) {
        Q_D(BatchProcessInterface);
        const auto failure = [](const QString &name, const QString &message) {
            auto result = ScriptMethodResult::internalError(name, message);
            ErrorInfo info(message);
            info.name = name;
            ScriptMethodResult::privateData(result)->setErrorInfo(info);
            return result;
        };
        if (QThread::currentThread() != thread()) {
            return failure(QStringLiteral("Error"), QStringLiteral("Script methods must be called on the interface thread."));
        }
        if (d->reloading || !d->runtime) {
            return failure(QStringLiteral("Error"), QStringLiteral("No script runtime is available."));
        }
        return d->runtime->executeMethod(method, params, windowInterface);
    }

}

#include "moc_BatchProcessInterface.cpp"
