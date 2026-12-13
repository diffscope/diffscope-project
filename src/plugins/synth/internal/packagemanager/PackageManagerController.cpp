// SPDX-FileCopyrightText: Team OpenVPI
// SPDX-License-Identifier: LGPL-3.0-or-later

#include "PackageManagerController.h"

#include <initializer_list>
#include <memory>
#include <utility>
#include <vector>

#include <QByteArray>
#include <QDir>
#include <QFileInfo>
#include <QFutureWatcher>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QJsonValue>
#include <QLocale>
#include <QLoggingCategory>
#include <QPromise>
#include <QQmlComponent>
#include <QRegularExpression>
#include <QScopeGuard>
#include <QSet>
#include <QStandardItem>
#include <QTimer>
#include <QUrl>
#include <QtConcurrentRun>

#include <CoreApi/runtimeinterface.h>

#include <SVSCraftQuick/MessageBox.h>

#include <uishell/USDef.h>

#include <synth/internal/DsspServerManager.h>
#include <synth/internal/PackageInstallModel.h>
#include <synth/internal/PackageManagerSettings.h>
#include <synth/internal/PackageManagerUtils.h>

namespace Synth::Internal {

    Q_STATIC_LOGGING_CATEGORY(lcPackageManager, "diffscope.synth.packagemanager")

    struct PackageReadResult {
        QString directory;
        QString error;
        std::vector<std::unique_ptr<QStandardItem>> items;
    };

    namespace {

        QStandardItem *createItem(std::initializer_list<std::pair<int, QVariant>> roles) {
            auto item = new QStandardItem();
            for (const auto &[role, value] : roles) {
                item->setData(value, role);
            }
            return item;
        }

        QStandardItem *createSubtree(const QString &name) {
            return createItem({
                {UIShell::USDef::PR_NameRole, name},
            });
        }

        void addPackageSubtrees(QStandardItem *packageItem) {
            packageItem->setChild(UIShell::USDef::PI_Dependencies, createSubtree(Synth::Internal::PackageManagerController::tr("Dependencies")));
            packageItem->setChild(UIShell::USDef::PI_OtherContributions, createSubtree(Synth::Internal::PackageManagerController::tr("Other Contributions")));
            packageItem->setChild(UIShell::USDef::PI_Singers, createSubtree(Synth::Internal::PackageManagerController::tr("Singers")));
        }

        QString resourcePath(const QJsonValue &value, const QString &directory, const QLocale &locale) {
            const auto path = localizedPackageText(value, locale);
            if (path.isEmpty()) {
                return {};
            }
            const auto url = QUrl(path);
            if (url.isLocalFile())
                return url.toLocalFile();
            if (url.isValid() && url.scheme().size() > 1) {
                return path;
            }
            return QDir::toNativeSeparators(QDir(directory).absoluteFilePath(path));
        }

        QString imageSourcePath(const QJsonValue &value, const QString &directory, const QLocale &locale) {
            const auto path = resourcePath(value, directory, locale);
            if (path.isEmpty())
                return {};
            const auto url = QUrl(path);
            return url.isValid() && url.scheme().size() > 1 ? path : QUrl::fromLocalFile(path).toString();
        }

        QString dspmTarget(const QString &id, const QString &version) {
            return id + QStringLiteral("=") + version;
        }

        struct RemovalResult {
            bool ok{};
            QStringList targets;
            QString errorMessage;
        };

        RemovalResult parseRemovalResult(const CommandResult &command, bool dryRun) {
            RemovalResult result;
            const auto mutation = parseDspmMutationResult(command, QStringLiteral("remove"), dryRun);
            if (!mutation.ok) {
                result.errorMessage = mutation.errorMessage;
                return result;
            }
            const auto actions = mutation.data.toObject().value(QStringLiteral("actions"));
            const auto invalidResult = [&] {
                result.ok = false;
                result.errorMessage = PackageManagerController::tr("The package manager returned an invalid uninstall result.");
                return result;
            };
            static const QRegularExpression idPattern(QStringLiteral("\\A[A-Za-z0-9_-]+(?:/[A-Za-z0-9_-]+)*\\z"));
            static const QRegularExpression versionPattern(QStringLiteral("\\A(?:0|[1-9][0-9]*)(?:\\.(?:0|[1-9][0-9]*)){3}\\z"));
            QSet<QString> seen;
            for (const auto &value : actions.toArray()) {
                const auto action = value.toObject();
                const auto operation = action.value(QStringLiteral("action")).toString();
                const auto package = action.value(QStringLiteral("package")).toObject();
                const auto id = package.value(QStringLiteral("id")).toString();
                const auto version = package.value(QStringLiteral("version")).toString();
                const auto target = dspmTarget(id, version);
                if ((operation != QStringLiteral("remove") && !(dryRun && operation == QStringLiteral("cascade"))) || !idPattern.match(id).hasMatch() || !versionPattern.match(version).hasMatch() || seen.contains(target))
                    return invalidResult();
                seen.insert(target);
                result.targets.append(target);
            }
            result.ok = true;
            return result;
        }

        QStringList baseDspmArguments(const QString &directory) {
            return {
                QStringLiteral("--json"),
                QStringLiteral("--packages-dir"),
                directory,
            };
        }

        QString itemTarget(const QStandardItem *item) {
            return dspmTarget(item->data(UIShell::USDef::PR_IdRole).toString(), item->data(UIShell::USDef::PR_VersionRole).toString());
        }

        std::unique_ptr<QStandardItem> createPackageSummary(const QJsonObject &package, const QJsonObject &installation, const QString &root, const QLocale &locale) {
            const auto packagePath = QDir(root).absoluteFilePath(installation.value(QStringLiteral("directory")).toString());
            auto packageItem = std::unique_ptr<QStandardItem>(createItem({
                {UIShell::USDef::PR_IdRole, package.value(QStringLiteral("id")).toString()},
                {UIShell::USDef::PR_VersionRole, package.value(QStringLiteral("version")).toString()},
                {UIShell::USDef::PR_PathRole, QDir::toNativeSeparators(packagePath)},
                {UIShell::USDef::PR_InstallationTimeRole, installation.value(QStringLiteral("installedAt")).toInteger()},
                {UIShell::USDef::PR_NameRole, localizedPackageText(package.value(QStringLiteral("name")), locale)},
                {UIShell::USDef::PR_DescriptionRole, localizedPackageText(package.value(QStringLiteral("description")), locale)},
                {UIShell::USDef::PR_VendorRole, localizedPackageText(package.value(QStringLiteral("vendor")), locale)},
            }));
            addPackageSubtrees(packageItem.get());
            return packageItem;
        }

        std::unique_ptr<QStandardItem> createPackageDetails(const QJsonObject &package, const QJsonObject &installation, const QString &root, const QLocale &locale) {
            auto packageItem = std::make_unique<QStandardItem>();
            addPackageSubtrees(packageItem.get());
            const auto packagePath = QDir(root).absoluteFilePath(installation.value(QStringLiteral("directory")).toString());
            packageItem->setData(localizedPackageText(package.value(QStringLiteral("readme")), locale), UIShell::USDef::PR_ReadmePathRole);
            packageItem->setData(localizedPackageText(package.value(QStringLiteral("license")), locale), UIShell::USDef::PR_LicensePathRole);
            packageItem->setData(package.value(QStringLiteral("url")).toString(), UIShell::USDef::PR_UrlRole);

            auto dependencies = packageItem->child(UIShell::USDef::PI_Dependencies);
            for (const auto &dependencyValue : package.value(QStringLiteral("dependencies")).toArray()) {
                const auto dependency = dependencyValue.toObject();
                dependencies->appendRow(createItem({
                    {UIShell::USDef::PR_IdRole, dependency.value(QStringLiteral("id")).toString()},
                    {UIShell::USDef::PR_VersionRole, dependency.value(QStringLiteral("version")).toString()},
                }));
            }

            auto otherContributions = packageItem->child(UIShell::USDef::PI_OtherContributions);
            auto singers = packageItem->child(UIShell::USDef::PI_Singers);
            for (const auto &contributionValue : package.value(QStringLiteral("contributions")).toArray()) {
                const auto contribution = contributionValue.toObject();
                const auto category = contribution.value(QStringLiteral("category")).toString();
                const auto path = contribution.value(QStringLiteral("path")).toString();
                const auto contributionPath = path.isEmpty() ? QString{} : QDir(packagePath).absoluteFilePath(path);
                auto item = createItem({
                    {UIShell::USDef::PR_IdRole, contribution.value(QStringLiteral("id")).toString()},
                    {UIShell::USDef::PR_CategoryRole, category},
                    {UIShell::USDef::PR_PathRole, QDir::toNativeSeparators(contributionPath)},
                });
                if (category != QStringLiteral("singer")) {
                    otherContributions->appendRow(item);
                    continue;
                }
                const auto singer = contribution.value(QStringLiteral("singer")).toObject();
                const auto directory = QFileInfo(contributionPath).absolutePath();
                item->setData(localizedPackageText(contribution.value(QStringLiteral("name")), locale), UIShell::USDef::PR_NameRole);
                item->setData(contribution.value(QStringLiteral("interface")).toString(), UIShell::USDef::PR_InterfaceRole);
                const auto level = contribution.value(QStringLiteral("level"));
                item->setData(level.isDouble() ? locale.toString(level.toInteger()) : QString{}, UIShell::USDef::PR_LevelRole);
                item->setData(contribution.value(QStringLiteral("variant")).toString(), UIShell::USDef::PR_VariantRole);
                item->setData(contribution.value(QStringLiteral("metadataError")).toString(), UIShell::USDef::PR_MetadataErrorRole);
                item->setData(imageSourcePath(singer.value(QStringLiteral("avatar")), directory, locale), UIShell::USDef::PR_AvatarPathRole);
                item->setData(imageSourcePath(singer.value(QStringLiteral("background")), directory, locale), UIShell::USDef::PR_BackgroundPathRole);
                item->setData(resourcePath(singer.value(QStringLiteral("demoAudio")), directory, locale), UIShell::USDef::PR_DemoAudioPathRole);
                singers->appendRow(item);
            }

            return packageItem;
        }

        bool validInstallation(const QJsonObject &installation) {
            static const QRegularExpression directoryPattern(QStringLiteral("^[0-9a-f]{64}$"));
            return directoryPattern.match(installation.value(QStringLiteral("directory")).toString()).hasMatch()
                   && installation.value(QStringLiteral("installedAt")).isDouble();
        }

        void readPackages(QPromise<PackageReadResult> &promise, const QString &executable, const QString &directory, int timeout, const QLocale &locale, const QString &target) {
            auto arguments = baseDspmArguments(directory);
            const auto command = target.isEmpty() ? QStringLiteral("list") : QStringLiteral("info");
            arguments.append(command);
            if (!target.isEmpty())
                arguments.append({QStringLiteral("--installed"), QStringLiteral("--"), target});
            auto response = parseDspmQueryResult(runCommandLineTool(executable, arguments, timeout, [&promise] { return promise.isCanceled(); }));
            if (promise.isCanceled())
                return;

            PackageReadResult result;
            result.directory = directory;
            const auto invalidData = [&] { result.error = PackageManagerController::tr("The command returned invalid package data."); };
            if (!response.ok) {
                result.error = std::move(response.errorMessage);
            } else if (response.command != command) {
                invalidData();
            } else if (target.isEmpty()) {
                if (!response.data.isArray()) {
                    invalidData();
                } else {
                    QSet<QString> identities;
                    const auto packages = response.data.toArray();
                    result.items.reserve(packages.size());
                    for (const auto &value : packages) {
                        if (promise.isCanceled())
                            return;
                        const auto package = value.toObject();
                        const auto id = package.value(QStringLiteral("id")).toString();
                        const auto version = package.value(QStringLiteral("version")).toString();
                        const auto identity = dspmTarget(id, version);
                        if (id.isEmpty() || version.isEmpty() || identities.contains(identity) || !validInstallation(package)) {
                            invalidData();
                            break;
                        }
                        identities.insert(identity);
                        result.items.push_back(createPackageSummary(package, package, directory, locale));
                    }
                }
            } else {
                const auto data = response.data.toObject();
                const auto package = data.value(QStringLiteral("package")).toObject();
                const auto installation = data.value(QStringLiteral("installation")).toObject();
                if (dspmTarget(package.value(QStringLiteral("id")).toString(), package.value(QStringLiteral("version")).toString()) != target
                    || !package.value(QStringLiteral("dependencies")).isArray()
                    || !package.value(QStringLiteral("contributions")).isArray()
                    || !validInstallation(installation)) {
                    invalidData();
                } else {
                    result.items.push_back(createPackageDetails(package, installation, directory, locale));
                }
            }
            promise.addResult(std::move(result));
        }

    }

    PackageManagerController::PackageManagerController(QObject *parent)
        : QObject(parent), m_reader(new QFutureWatcher<PackageReadResult>(this)) {
        auto server = Core::RuntimeInterface::instance()->getFirstObject<DsspServerManager>();
        Q_ASSERT(server);
        connect(server, &DsspServerManager::stateChanged, this, &PackageManagerController::packageOperationActiveChanged);
        connect(server, &DsspServerManager::stateChanged, this, &PackageManagerController::schedulePending);
        connect(m_reader, &QFutureWatcherBase::finished, this, &PackageManagerController::finishRead);
        auto settings = PackageManagerSettings::instance();
        connect(settings, &PackageManagerSettings::packageDirChanged, this, &PackageManagerController::configurationChanged);
        connect(settings, &PackageManagerSettings::dspmPathChanged, this, &PackageManagerController::configurationChanged);
        connect(settings, &PackageManagerSettings::timeoutSecondsChanged, this, &PackageManagerController::configurationChanged);
    }

    PackageManagerController::~PackageManagerController() {
        shutdown();
        const auto windows = findChildren<QWindow *>(Qt::FindDirectChildrenOnly);
        for (auto window : windows) {
            disconnect(window, nullptr, this, nullptr);
            delete window;
        }
    }

    QStandardItemModel *PackageManagerController::packageModel() {
        return &m_packageModel;
    }

    bool PackageManagerController::refreshing() const {
        return m_refreshPending || (m_reading && m_readTarget.isEmpty());
    }

    QString PackageManagerController::refreshError() const {
        return m_refreshError;
    }

    bool PackageManagerController::detailsReady() const {
        return m_loadedDetails.contains(m_selectedPackage);
    }

    QString PackageManagerController::detailError() const {
        if (!detailsReady() && !m_listCurrent && !refreshing())
            return m_refreshError;
        return m_detailError;
    }

    bool PackageManagerController::canUninstall() const {
        return m_listCurrent && !m_reading && !m_refreshPending;
    }

    bool PackageManagerController::uninstalling() const {
        return m_uninstalling;
    }

    bool PackageManagerController::installing() const {
        return m_installing;
    }

    void PackageManagerController::shutdown() {
        if (m_shuttingDown)
            return;
        m_shuttingDown = true;
        m_installRequests.clear();
        m_mutationCompletion = {};
        m_reader->cancel();
        m_reader->waitForFinished();
    }

    void PackageManagerController::openPackageManager(QWindow *parent) {
        if (m_shuttingDown)
            return;
        if (m_window) {
            m_window->show();
            m_window->raise();
            m_window->requestActivate();
            return;
        }

        qCInfo(lcPackageManager) << "Opening package manager";
        QQmlComponent component(Core::RuntimeInterface::qmlEngine(), "DiffScope.Synth", "PackageManagerWindow");
        if (component.isError()) {
            qFatal() << component.errorString();
        }
        auto object = component.createWithInitialProperties({{"packageManager", QVariant::fromValue(this)}});
        if (!object) {
            qFatal() << component.errorString();
        }
        auto window = qobject_cast<QWindow *>(object);
        if (!window) {
            qFatal("PackageManagerWindow in DiffScope.Synth is not QWindow");
        }
        m_window = window;
        window->QObject::setParent(this);
        connect(window, &QWindow::visibleChanged, this, [this, window](bool visible) {
            if (visible || m_window != window)
                return;
            m_window = nullptr;
            selectPackage(-1);
            window->deleteLater();
        });
        window->setTransientParent(parent);
        window->show();
        refresh();
    }

    void PackageManagerController::refresh() {
        if (m_shuttingDown || refreshing())
            return;
        m_refreshError.clear();
        m_refreshPending = true;
        if (m_reading)
            m_reader->cancel();
        Q_EMIT readStateChanged();
        schedulePending();
    }

    void PackageManagerController::refreshAfterMutation(std::function<void(const QString &)> completion) {
        if (m_shuttingDown)
            return;
        Q_ASSERT(!m_mutationCompletion);
        m_mutationCompletion = std::move(completion);
        m_listCurrent = false;
        m_refreshError.clear();
        m_refreshPending = true;
        Q_EMIT readStateChanged();
        schedulePending();
    }

    void PackageManagerController::selectPackage(int row) {
        const auto item = m_packageModel.item(row);
        const auto target = item ? itemTarget(item) : QString{};
        if (target == m_selectedPackage)
            return;
        m_selectedPackage = target;
        m_detailError.clear();
        if (m_reading && !m_readTarget.isEmpty() && m_readTarget != target)
            m_reader->cancel();
        Q_EMIT readStateChanged();
        schedulePending();
    }

    void PackageManagerController::retryDetails() {
        if (!m_listCurrent) {
            refresh();
            return;
        }
        m_detailError.clear();
        Q_EMIT readStateChanged();
        schedulePending();
    }

    void PackageManagerController::schedulePending() {
        if (m_shuttingDown || m_dispatchScheduled)
            return;
        m_dispatchScheduled = true;
        QMetaObject::invokeMethod(this, [this] {
            m_dispatchScheduled = false;
            processPending();
        }, Qt::QueuedConnection);
    }

    void PackageManagerController::processPending() {
        if (m_shuttingDown || m_reading || packageOperationActive())
            return;
        if (!m_mutationCompletion) {
            if (m_installing || m_uninstalling)
                return;
            if (!m_installRequests.isEmpty()) {
                openInstallDialog(m_installRequests.dequeue());
                return;
            }
        }
        if (m_refreshPending) {
            m_refreshPending = false;
            startRead({});
        } else if (m_window && m_listCurrent && !m_selectedPackage.isEmpty() && !detailsReady() && m_detailError.isEmpty()) {
            startRead(m_selectedPackage);
        }
    }

    void PackageManagerController::startRead(const QString &target) {
        m_readTarget = target;
        m_reading = true;
        m_reader->setFuture(QtConcurrent::run(readPackages, PackageManagerSettings::dspmPath(), PackageManagerSettings::packageDir(), PackageManagerSettings::timeoutSeconds(), QLocale(), target));
        Q_EMIT readStateChanged();
    }

    void PackageManagerController::finishRead() {
        if (m_shuttingDown)
            return;
        m_reading = false;
        auto future = m_reader->future();
        if (!future.isCanceled()) {
            auto result = future.takeResult();
            if (m_readTarget.isEmpty()) {
                if (result.error.isEmpty()) {
                    m_listCurrent = true;
                    m_refreshError.clear();
                    replacePackages(result);
                } else {
                    m_refreshError = tr("Failed to refresh packages:\n\n%1").arg(result.error);
                    qCWarning(lcPackageManager) << m_refreshError;
                }
                if (auto completion = std::exchange(m_mutationCompletion, {}))
                    completion(result.error);
            } else if (m_readTarget == m_selectedPackage) {
                if (result.error.isEmpty()) {
                    applyDetails(result.items.front().get());
                    m_loadedDetails.insert(m_readTarget);
                } else {
                    m_detailError = tr("Failed to get package information for %1:\n%2").arg(m_readTarget, result.error);
                    qCWarning(lcPackageManager) << m_detailError;
                }
            }
        }
        Q_EMIT readStateChanged();
        schedulePending();
    }

    void PackageManagerController::replacePackages(PackageReadResult &result) {
        Q_EMIT packageModelAboutToChange();
        m_loadedDetails.clear();
        m_detailError.clear();
        m_packageDirectory = result.directory;
        m_packageModel.clear();
        QList<QStandardItem *> rows;
        rows.reserve(result.items.size());
        for (auto &item : result.items)
            rows.append(item.release());
        m_packageModel.invisibleRootItem()->appendRows(rows);
        Q_EMIT packageModelChanged();
    }

    void PackageManagerController::applyDetails(QStandardItem *details) {
        QStandardItem *package = nullptr;
        for (int row = 0; row < m_packageModel.rowCount(); ++row) {
            const auto item = m_packageModel.item(row);
            if (itemTarget(item) == m_readTarget) {
                package = item;
                break;
            }
        }
        Q_ASSERT(package);
        for (const auto role : {UIShell::USDef::PR_ReadmePathRole, UIShell::USDef::PR_LicensePathRole, UIShell::USDef::PR_UrlRole})
            package->setData(details->data(role), role);
        for (int row = 0; row < details->rowCount(); ++row) {
            const auto subtree = details->child(row);
            QList<QStandardItem *> children;
            children.reserve(subtree->rowCount());
            for (int child = 0; child < subtree->rowCount(); ++child)
                children.append(subtree->takeChild(child));
            package->child(row)->appendRows(children);
        }
    }

    void PackageManagerController::configurationChanged() {
        if (m_shuttingDown)
            return;
        m_refreshPending = refreshing() || m_window || bool(m_mutationCompletion);
        if (m_reading)
            m_reader->cancel();
        m_listCurrent = false;
        m_refreshError.clear();
        if (!m_packageDirectory.isEmpty() && m_packageDirectory != PackageManagerSettings::packageDir()) {
            PackageReadResult empty;
            replacePackages(empty);
        }
        Q_EMIT readStateChanged();
        schedulePending();
    }

    void PackageManagerController::uninstallPackage(int index) {
        if (m_shuttingDown || !canUninstall() || m_uninstalling || m_installing || packageOperationActive() || index < 0 || index >= m_packageModel.rowCount())
            return;
        const auto item = m_packageModel.item(index);
        const auto target = itemTarget(item);
        setUninstalling(true);
        auto guard = qScopeGuard([this] { setUninstalling(false); });

        const auto executablePath = PackageManagerSettings::dspmPath();
        const auto arguments = baseDspmArguments(PackageManagerSettings::packageDir());
        const auto timeoutSeconds = PackageManagerSettings::timeoutSeconds();
        const auto packageLabel = [this](const QString &selector) {
            for (int row = 0; row < m_packageModel.rowCount(); ++row) {
                const auto item = m_packageModel.item(row);
            if (itemTarget(item) != selector)
                    continue;
                const auto name = item->data(UIShell::USDef::PR_NameRole).toString();
                return name.isEmpty() ? selector : tr("%1 (%2)").arg(name, selector);
            }
            return selector;
        };
        QQmlComponent progressComponent(Core::RuntimeInterface::qmlEngine(), "DiffScope.Synth", "PackageUninstallProgressDialog");
        if (progressComponent.isError())
            qFatal() << progressComponent.errorString();
        auto progressObject = progressComponent.createWithInitialProperties({
            {QStringLiteral("packages"), QStringList{packageLabel(target)}},
            {QStringLiteral("transientParent"), QVariant::fromValue(m_window.data())},
        });
        if (!progressObject)
            qFatal() << progressComponent.errorString();
        auto progressDialog = std::shared_ptr<QObject>(progressObject);
        auto progressWindow = qobject_cast<QWindow *>(progressObject);
        if (!progressWindow)
            qFatal("PackageUninstallProgressDialog in DiffScope.Synth is not QWindow");

        const auto runRemoval = [&](const QStringList &targets, bool dryRun) {
            auto commandArguments = arguments;
            commandArguments.append(QStringLiteral("remove"));
            if (dryRun) {
                commandArguments.append(QStringLiteral("--dry-run"));
                commandArguments.append(QStringLiteral("--cascade"));
            }
            commandArguments.append(QStringLiteral("--"));
            commandArguments.append(targets);
            QByteArray pendingOutput;
            const auto outputReceived = [&](const QByteArray &output) {
                pendingOutput.append(output);
                qsizetype lineEnd;
                while ((lineEnd = pendingOutput.indexOf('\n')) >= 0) {
                    const auto line = pendingOutput.first(lineEnd);
                    pendingOutput.remove(0, lineEnd + 1);
                    const auto document = QJsonDocument::fromJson(line);
                    if (!document.isObject())
                        continue;
                    const auto record = document.object();
                    if (record.value(QStringLiteral("command")).toString() != QStringLiteral("remove") || record.value(QStringLiteral("event")).toString() != QStringLiteral("progress"))
                        continue;
                    const auto phase = record.value(QStringLiteral("data")).toObject().value(QStringLiteral("phase")).toString();
                    if (phase == QStringLiteral("resolve"))
                        progressDialog->setProperty("statusText", tr("Checking package dependencies..."));
                    else if (phase == QStringLiteral("commit"))
                        progressDialog->setProperty("statusText", tr("Uninstalling packages..."));
                }
            };
            const QPointer<DsspServerManager> server = Core::RuntimeInterface::instance()->getFirstObject<DsspServerManager>();
            return parseRemovalResult(runCommandLineTool(executablePath, commandArguments, timeoutSeconds, [server, dryRun] {
                return !server || server->isShuttingDown() || (!dryRun && !server->packageOperationActive());
            }, outputReceived), dryRun);
        };

        qCInfo(lcPackageManager) << "Preparing package removal" << target;
        progressWindow->show();
        auto plan = runRemoval({target}, true);
        progressWindow->hide();
        if (!plan.ok || !plan.targets.contains(target)) {
            const auto message = plan.ok ? tr("The package manager returned an invalid uninstall result.") : plan.errorMessage;
            showError(tr("Failed to prepare package uninstallation:\n\n%1").arg(message));
            return;
        }
        plan.targets.removeAll(target);
        plan.targets.prepend(target);
        QStringList labels;
        for (const auto &selector : std::as_const(plan.targets))
            labels.append(packageLabel(selector));

        QQmlComponent component(Core::RuntimeInterface::qmlEngine(), "DiffScope.Synth", "PackageUninstallDialog");
        if (component.isError())
            qFatal() << component.errorString();
        auto object = component.createWithInitialProperties({
            {QStringLiteral("packageName"), packageLabel(target)},
            {QStringLiteral("packages"), labels},
            {QStringLiteral("transientParent"), QVariant::fromValue(m_window.data())},
        });
        if (!object)
            qFatal() << component.errorString();
        std::unique_ptr<QObject> dialog(object);
        if (SVS::MessageBox::customExec(dialog.get()).toInt() != SVS::SVSCraft::Yes)
            return;

        if (arguments.at(2) != PackageManagerSettings::packageDir() || executablePath != PackageManagerSettings::dspmPath()) {
            showError(tr("The package manager settings have changed. Retry the operation."));
            return;
        }
        const QPointer<DsspServerManager> server = Core::RuntimeInterface::instance()->getFirstObject<DsspServerManager>();
        QString stopError;
        if (!server->beginPackageOperation(m_window, &stopError)) {
            if (!stopError.isEmpty())
                showError(stopError);
            return;
        }
        auto operationGuard = qScopeGuard([server] {
            if (server)
                server->endPackageOperation();
        });
        qCInfo(lcPackageManager) << "Removing packages" << plan.targets;
        progressDialog->setProperty("packages", labels);
        progressDialog->setProperty("statusText", tr("Uninstalling packages..."));
        progressWindow->show();
        auto result = runRemoval(plan.targets, false);
        const QSet<QString> expected(plan.targets.cbegin(), plan.targets.cend());
        const QSet<QString> removed(result.targets.cbegin(), result.targets.cend());
        if (result.ok && removed != expected) {
            result.ok = false;
            result.errorMessage = tr("The package manager returned an invalid uninstall result.");
        }
        operationGuard.dismiss();
        if (server)
            server->endPackageOperation();
        progressDialog->setProperty("statusText", tr("Refreshing package information..."));
        guard.dismiss();
        refreshAfterMutation([this, progressWindow, progressDialog = std::move(progressDialog), result = std::move(result)](const QString &refreshError) {
            progressWindow->hide();
            QString message;
            if (!result.ok)
                message = tr("Failed to uninstall packages:\n\n%1").arg(result.errorMessage);
            if (!refreshError.isEmpty()) {
                if (!message.isEmpty())
                    message.append(QStringLiteral("\n\n"));
                message.append(tr("Failed to refresh packages:\n\n%1").arg(refreshError));
            }
            if (!message.isEmpty())
                showError(message);
            setUninstalling(false);
        });
    }

    void PackageManagerController::installPackages(const QList<QUrl> &files) {
        installPackages(files, m_window.data());
    }

    void PackageManagerController::installPackages(const QList<QUrl> &files, QWindow *parent) {
        if (m_shuttingDown || files.isEmpty())
            return;
        m_installRequests.enqueue({files, parent});
        if (m_reading && !m_readTarget.isEmpty())
            m_reader->cancel();
        processPending();
    }

    void PackageManagerController::openInstallDialog(const InstallRequest &request) {
        setInstalling(true);
        const auto guard = qScopeGuard([this] { setInstalling(false); });
        PackageInstallModel model(this);
        const auto parent = m_window ? m_window.data() : request.parent.data();
        QQmlComponent component(Core::RuntimeInterface::qmlEngine(), "DiffScope.Synth", "PackageInstallDialog");
        if (component.isError())
            qFatal() << component.errorString();
        auto object = component.createWithInitialProperties({
            {QStringLiteral("installModel"), QVariant::fromValue(&model)},
            {QStringLiteral("transientParent"), QVariant::fromValue(parent)},
        });
        if (!object)
            qFatal() << component.errorString();
        std::unique_ptr<QObject> dialog(object);
        QTimer::singleShot(0, &model, [&model, files = request.files] { model.addFiles(files); });
        SVS::MessageBox::customExec(dialog.get());
    }

    bool PackageManagerController::packageOperationActive() const {
        return Core::RuntimeInterface::instance()->getFirstObject<DsspServerManager>()->packageOperationActive();
    }

    void PackageManagerController::setUninstalling(bool uninstalling) {
        if (m_uninstalling == uninstalling)
            return;
        m_uninstalling = uninstalling;
        Q_EMIT uninstallingChanged();
        if (!uninstalling)
            schedulePending();
    }

    void PackageManagerController::setInstalling(bool installing) {
        if (m_installing == installing)
            return;
        m_installing = installing;
        Q_EMIT installingChanged();
        if (!installing)
            schedulePending();
    }

    void PackageManagerController::showError(const QString &message) const {
        SVS::MessageBox::critical(Core::RuntimeInterface::qmlEngine(), m_window.data(), tr("Package Manager"), message);
    }

}
