// SPDX-FileCopyrightText: Team OpenVPI
// SPDX-License-Identifier: Apache-2.0

#ifndef DIFFSCOPE_MAINTENANCE_APPLICATIONUPDATECHECKER_H
#define DIFFSCOPE_MAINTENANCE_APPLICATIONUPDATECHECKER_H

#include <QObject>
#include <QPointer>
#include <qqmlintegration.h>

#include <SVSCraftCore/Semver.h>
#include <SVSCraftCore/SVSCraftNamespace.h>

class QJSEngine;
class QQmlEngine;

namespace Notifications {
    class NotificationMessage;
}

namespace Maintenance {

    class ApplicationUpdateChecker : public QObject {
        Q_OBJECT
        QML_ELEMENT
        QML_SINGLETON
        Q_PROPERTY(bool hasSkippedVersion READ hasSkippedVersion NOTIFY hasSkippedVersionChanged)

    public:
        enum UpdateChannel { Stable, Beta, Nightly };
        Q_ENUM(UpdateChannel)

        static ApplicationUpdateChecker *instance();
        static ApplicationUpdateChecker *create(QQmlEngine *, QJSEngine *);

        Q_INVOKABLE void checkForUpdates();
        Q_INVOKABLE void clearSkippedVersion();

        bool hasSkippedVersion() const;
        bool autoCheckForUpdates() const;
        void setAutoCheckForUpdates(bool enabled);
        UpdateChannel updateChannel() const;
        void setUpdateChannel(UpdateChannel channel);

    Q_SIGNALS:
        void hasSkippedVersionChanged();
        void autoCheckForUpdatesChanged();

    private:
        enum class CheckMode { Idle, Automatic, Manual };

        explicit ApplicationUpdateChecker(QObject *parent);
        ~ApplicationUpdateChecker() override;

        void checkForUpdates(CheckMode mode);
        void handleLatestVersion(const SVS::Semver &version, CheckMode mode);
        Notifications::NotificationMessage *createResultNotification(SVS::SVSCraft::MessageBoxIcon icon, const QString &title, const QString &text);
        void showUpdateNotification(const SVS::Semver &version, CheckMode mode);
        void setIgnoredVersion(const SVS::Semver &version);

        friend class MaintenancePlugin;
        const SVS::Semver m_currentVersion;
        SVS::Semver m_ignoredVersion;
        QPointer<Notifications::NotificationMessage> m_resultNotification;
        CheckMode m_checkMode{CheckMode::Idle};
        UpdateChannel m_updateChannel{Stable};
        bool m_autoCheckForUpdates{true};
    };

}

#endif // DIFFSCOPE_MAINTENANCE_APPLICATIONUPDATECHECKER_H
