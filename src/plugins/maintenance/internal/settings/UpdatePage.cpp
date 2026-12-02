// SPDX-FileCopyrightText: Team OpenVPI
// SPDX-License-Identifier: Apache-2.0

#include "UpdatePage.h"

#include <QApplication>
#include <QLoggingCategory>
#include <QQmlComponent>
#include <QVariant>

#include <CoreApi/runtimeinterface.h>

#include <maintenance/internal/ApplicationUpdateChecker.h>

namespace Maintenance {

    Q_STATIC_LOGGING_CATEGORY(lcUpdatePage, "diffscope.maintenance.updatepage")

    UpdatePage::UpdatePage(QObject *parent) : Core::ISettingPage("org.diffscope.maintenance.Update", parent) {
        setTitle(tr("Update"));
        setDescription(tr("Configure update settings for %1").arg(QApplication::applicationDisplayName()));
        auto *checker = ApplicationUpdateChecker::instance();
        connect(checker, &ApplicationUpdateChecker::autoCheckForUpdatesChanged, this, [this, checker] {
            if (m_widget)
                m_widget->setProperty("autoCheckForUpdates", checker->autoCheckForUpdates());
        });
    }

    UpdatePage::~UpdatePage() {
        delete m_widget;
    }

    bool UpdatePage::matches(const QString &word) {
        return Core::ISettingPage::matches(word) || widgetMatches(word);
    }

    QString UpdatePage::sortKeyword() const {
        return QStringLiteral("Update");
    }

    QObject *UpdatePage::widget() {
        if (m_widget)
            return m_widget;

        qCDebug(lcUpdatePage) << "Creating widget";
        QQmlComponent component(Core::RuntimeInterface::qmlEngine(), "DiffScope.Maintenance", "UpdatePage");
        if (component.isError()) {
            qFatal() << component.errorString();
        }
        m_widget = component.createWithInitialProperties({{"pageHandle", QVariant::fromValue(this)}});
        if (!m_widget) {
            qFatal() << component.errorString();
        }
        m_widget->setParent(this);
        return m_widget;
    }

    void UpdatePage::beginSetting() {
        qCInfo(lcUpdatePage) << "Beginning setting";
        widget();
        const auto *checker = ApplicationUpdateChecker::instance();
        m_widget->setProperty("autoCheckForUpdates", checker->autoCheckForUpdates());
        m_widget->setProperty("updateChannel", static_cast<int>(checker->updateChannel()));
        Core::ISettingPage::beginSetting();
    }

    bool UpdatePage::accept() {
        qCInfo(lcUpdatePage) << "Accepting";
        auto *checker = ApplicationUpdateChecker::instance();
        checker->setAutoCheckForUpdates(m_widget->property("autoCheckForUpdates").toBool());
        checker->setUpdateChannel(static_cast<ApplicationUpdateChecker::UpdateChannel>(m_widget->property("updateChannel").toInt()));
        return Core::ISettingPage::accept();
    }

    bool UpdatePage::widgetMatches(const QString &word) {
        widget();
        auto matcher = m_widget->property("matcher").value<QObject *>();
        bool ret = false;
        QMetaObject::invokeMethod(matcher, "matches", qReturnArg(ret), word);
        return ret;
    }

}
