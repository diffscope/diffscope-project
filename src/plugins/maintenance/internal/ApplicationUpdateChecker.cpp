// SPDX-FileCopyrightText: Team OpenVPI
// SPDX-License-Identifier: Apache-2.0

#include "ApplicationUpdateChecker.h"

#include <compare>
#include <utility>

#include <QCoreApplication>
#include <QDesktopServices>
#include <QLoggingCategory>
#include <QQmlEngine>
#include <QSettings>
#include <QStringList>
#include <QUrl>

#include <CoreApi/runtimeinterface.h>

#include <appinstall/ReleaseCatalog.h>
#include <coreplugin/CoreInterface.h>
#include <notifications/NotificationMessage.h>

namespace Maintenance {

    Q_STATIC_LOGGING_CATEGORY(lcApplicationUpdateChecker, "diffscope.maintenance.applicationupdatechecker")

    namespace {
        ApplicationUpdateChecker *m_instance = nullptr;
        const QString applicationName = QStringLiteral("DiffScope");
        const QString settingsGroup = QStringLiteral("org.diffscope.maintenance.update/");
        const QUrl catalogUrl(QStringLiteral("https://catalogs.diffscope.org/v1/diffscope/"));

        ApplicationUpdateChecker::UpdateChannel defaultChannel(const SVS::Semver &version) {
            const auto preRelease = version.preRelease();
            if (preRelease.contains(QStringLiteral("nightly")))
                return ApplicationUpdateChecker::Nightly;
            if (preRelease.contains(QStringLiteral("beta")))
                return ApplicationUpdateChecker::Beta;
            return ApplicationUpdateChecker::Stable;
        }

        QList<AppInstall::CatalogChannel> catalogChannels(ApplicationUpdateChecker::UpdateChannel channel) {
            using AppInstall::CatalogChannel;
            switch (channel) {
                case ApplicationUpdateChecker::Stable:
                    return {CatalogChannel::Stable};
                case ApplicationUpdateChecker::Beta:
                    return {CatalogChannel::Stable, CatalogChannel::Beta};
                case ApplicationUpdateChecker::Nightly:
                    return {CatalogChannel::Nightly};
            }
            Q_UNREACHABLE();
        }

        std::partial_ordering compareVersions(const SVS::Semver &left, const SVS::Semver &right) {
            const auto leftPreRelease = left.preRelease();
            const auto rightPreRelease = right.preRelease();
            // Nightly catalogs order builds by date and sequence before the base version.
            if (leftPreRelease.startsWith(QStringLiteral("nightly")) && rightPreRelease.startsWith(QStringLiteral("nightly"))) {
                const auto order = SVS::Semver(0, 0, 0, leftPreRelease) <=> SVS::Semver(0, 0, 0, rightPreRelease);
                if (order != 0)
                    return order;
            }
            return left <=> right;
        }
    }

    ApplicationUpdateChecker::ApplicationUpdateChecker(QObject *parent)
        : QObject(parent), m_currentVersion(QCoreApplication::applicationVersion()) {
        Q_ASSERT(!m_instance);
        m_instance = this;

        const auto *settings = Core::RuntimeInterface::settings();
        const auto fallback = defaultChannel(m_currentVersion);
        bool validChannel = false;
        const auto savedChannel = settings->value(settingsGroup + QStringLiteral("updateChannel"), static_cast<int>(fallback)).toInt(&validChannel);
        m_updateChannel = validChannel && savedChannel >= Stable && savedChannel <= Nightly ? static_cast<UpdateChannel>(savedChannel) : fallback;
        m_autoCheckForUpdates = settings->value(settingsGroup + QStringLiteral("autoCheckForUpdates"), true).toBool();
        m_ignoredVersion = SVS::Semver(Core::RuntimeInterface::state()->value(settingsGroup + QStringLiteral("ignoredVersion")).toString());
        qCDebug(lcApplicationUpdateChecker) << "Update settings loaded." << "channel" << m_updateChannel << "automatic" << m_autoCheckForUpdates << "ignoredVersion" << m_ignoredVersion.toString();
    }

    ApplicationUpdateChecker::~ApplicationUpdateChecker() {
        m_instance = nullptr;
    }

    ApplicationUpdateChecker *ApplicationUpdateChecker::instance() {
        return m_instance;
    }

    ApplicationUpdateChecker *ApplicationUpdateChecker::create(QQmlEngine *, QJSEngine *) {
        auto *checker = instance();
        QQmlEngine::setObjectOwnership(checker, QQmlEngine::CppOwnership);
        return checker;
    }

    void ApplicationUpdateChecker::checkForUpdates() {
        checkForUpdates(CheckMode::Manual);
    }

    void ApplicationUpdateChecker::clearSkippedVersion() {
        if (hasSkippedVersion())
            setIgnoredVersion({});
    }

    bool ApplicationUpdateChecker::hasSkippedVersion() const {
        return m_ignoredVersion.isValid();
    }

    void ApplicationUpdateChecker::checkForUpdates(CheckMode mode) {
        if (mode == CheckMode::Automatic && !m_autoCheckForUpdates) {
            qCInfo(lcApplicationUpdateChecker) << "Automatic update check skipped because it is disabled.";
            return;
        }
        if (m_checkMode != CheckMode::Idle) {
            if (mode == CheckMode::Manual && m_checkMode == CheckMode::Automatic) {
                qCInfo(lcApplicationUpdateChecker) << "The pending automatic update check will provide a manual result.";
                m_checkMode = mode;
            }
            return;
        }
        if (!m_currentVersion.isValid()) {
            qCWarning(lcApplicationUpdateChecker) << "The installed version could not be determined.";
            if (mode == CheckMode::Manual) {
                auto *message = createResultNotification(SVS::SVSCraft::Warning, tr("Update Check Failed"), tr("The installed version could not be determined."));
                Core::CoreInterface::sendNotification(message, Core::CoreInterface::AutoHide);
            }
            return;
        }

        m_checkMode = mode;
        const auto channel = m_updateChannel;
        qCInfo(lcApplicationUpdateChecker) << (mode == CheckMode::Automatic ? "Automatic update check started." : "Manual update check started.")
                                           << "channel" << channel << "installedVersion" << m_currentVersion.toString();
        AppInstall::queryLatestCatalogVersions(catalogUrl, catalogChannels(channel), this, [this, channel](const AppInstall::CatalogVersions &versions, const QString &error) {
            const auto completedMode = std::exchange(m_checkMode, CheckMode::Idle);
            if (completedMode == CheckMode::Automatic && !m_autoCheckForUpdates) {
                qCInfo(lcApplicationUpdateChecker) << "The automatic update check result was discarded because automatic checks were disabled.";
                return;
            }
            if (channel != m_updateChannel) {
                qCInfo(lcApplicationUpdateChecker) << "Restarting the update check because the channel changed." << "previousChannel" << channel << "channel" << m_updateChannel;
                checkForUpdates(completedMode);
                return;
            }
            if (!error.isEmpty()) {
                qCWarning(lcApplicationUpdateChecker) << "Release catalog query failed." << "channel" << channel << "error" << error;
                if (completedMode == CheckMode::Manual) {
                    auto *message = createResultNotification(SVS::SVSCraft::Warning, tr("Update Check Failed"), error);
                    Core::CoreInterface::sendNotification(message, Core::CoreInterface::AutoHide);
                }
                return;
            }
            using AppInstall::CatalogChannel;
            qCDebug(lcApplicationUpdateChecker) << "Release versions retrieved."
                                               << "stableVersion" << versions.value(CatalogChannel::Stable)
                                               << "betaVersion" << versions.value(CatalogChannel::Beta)
                                               << "nightlyVersion" << versions.value(CatalogChannel::Nightly);
            SVS::Semver latestVersion;
            for (const auto &value : versions) {
                const SVS::Semver version(value);
                if (!latestVersion.isValid() || compareVersions(version, latestVersion) > 0)
                    latestVersion = version;
            }
            handleLatestVersion(latestVersion, completedMode);
        });
    }

    void ApplicationUpdateChecker::handleLatestVersion(const SVS::Semver &version, CheckMode mode) {
        if (version.isValid() && m_ignoredVersion.isValid() && compareVersions(version, m_ignoredVersion) > 0)
            setIgnoredVersion({});

        const bool updateAvailable = compareVersions(version, m_currentVersion) > 0;
        if (!updateAvailable) {
            qCInfo(lcApplicationUpdateChecker) << "No update is available." << "latestVersion" << version.toString();
            if (mode == CheckMode::Manual) {
                auto *message = createResultNotification(SVS::SVSCraft::Information, tr("No Updates Available"), tr("No newer version of %1 was found.").arg(applicationName));
                Core::CoreInterface::sendNotification(message, Core::CoreInterface::AutoHide);
            }
            return;
        }
        if (mode == CheckMode::Automatic && version == m_ignoredVersion) {
            qCInfo(lcApplicationUpdateChecker) << "The update reminder was suppressed for a skipped version." << "version" << version.toString();
            return;
        }
        qCInfo(lcApplicationUpdateChecker) << "An update is available." << "version" << version.toString();
        showUpdateNotification(version, mode);
    }

    Notifications::NotificationMessage *ApplicationUpdateChecker::createResultNotification(SVS::SVSCraft::MessageBoxIcon icon, const QString &title, const QString &text) {
        if (m_resultNotification)
            m_resultNotification->close();
        auto *message = new Notifications::NotificationMessage(this);
        m_resultNotification = message;
        message->setIcon(icon);
        message->setTitle(title);
        message->setText(text);
        connect(message, &Notifications::NotificationMessage::closed, this, [this, message] {
            if (m_resultNotification == message)
                m_resultNotification = nullptr;
            message->deleteLater();
        });
        return message;
    }

    void ApplicationUpdateChecker::showUpdateNotification(const SVS::Semver &version, CheckMode mode) {
        const auto versionText = version.toString();
        auto *message = createResultNotification(SVS::SVSCraft::Success, tr("Update Available"), tr("%1 %2 is available.").arg(applicationName, versionText));
        const bool automatic = mode == CheckMode::Automatic;
        QStringList buttons{tr("Download")};
        if (automatic) {
            buttons.append(tr("Skip This Version"));
            message->setAllowDoNotShowAgain(true);
            connect(message, &Notifications::NotificationMessage::doNotShowAgainRequested, this, [this, message] {
                setAutoCheckForUpdates(false);
                message->close();
            });
        }
        message->setButtons(buttons);
        connect(message, &Notifications::NotificationMessage::buttonClicked, this, [this, message, version, versionText, automatic](int index) {
            if (index == 0) {
                qCInfo(lcApplicationUpdateChecker) << "Opening the release download page." << "version" << versionText;
                if (!QDesktopServices::openUrl(QUrl(QStringLiteral("https://diffscope.org/downloads/#diffscope/") + versionText)))
                    qCWarning(lcApplicationUpdateChecker) << "The release download page could not be opened." << "version" << versionText;
            } else if (index == 1 && automatic) {
                setIgnoredVersion(version);
            }
            message->close();
        });
        Core::CoreInterface::sendNotification(message);
    }

    bool ApplicationUpdateChecker::autoCheckForUpdates() const {
        return m_autoCheckForUpdates;
    }

    void ApplicationUpdateChecker::setAutoCheckForUpdates(bool enabled) {
        if (m_autoCheckForUpdates == enabled)
            return;
        m_autoCheckForUpdates = enabled;
        Core::RuntimeInterface::settings()->setValue(settingsGroup + QStringLiteral("autoCheckForUpdates"), enabled);
        qCInfo(lcApplicationUpdateChecker) << "Automatic update check setting changed." << "enabled" << enabled;
        Q_EMIT autoCheckForUpdatesChanged();
    }

    ApplicationUpdateChecker::UpdateChannel ApplicationUpdateChecker::updateChannel() const {
        return m_updateChannel;
    }

    void ApplicationUpdateChecker::setUpdateChannel(UpdateChannel channel) {
        if (m_updateChannel == channel)
            return;
        m_updateChannel = channel;
        Core::RuntimeInterface::settings()->setValue(settingsGroup + QStringLiteral("updateChannel"), static_cast<int>(channel));
        qCInfo(lcApplicationUpdateChecker) << "Update channel changed." << "channel" << channel;
    }

    void ApplicationUpdateChecker::setIgnoredVersion(const SVS::Semver &version) {
        const bool hadSkippedVersion = hasSkippedVersion();
        auto *state = Core::RuntimeInterface::state();
        const auto key = settingsGroup + QStringLiteral("ignoredVersion");
        if (version.isValid()) {
            state->setValue(key, version.toString());
            qCInfo(lcApplicationUpdateChecker) << "Automatic update reminders were disabled for this version." << "version" << version.toString();
        } else {
            state->remove(key);
            qCInfo(lcApplicationUpdateChecker) << "The skipped version record was cleared." << "version" << m_ignoredVersion.toString();
        }
        m_ignoredVersion = version;
        if (hadSkippedVersion != hasSkippedVersion())
            Q_EMIT hasSkippedVersionChanged();
    }

}
