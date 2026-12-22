// SPDX-FileCopyrightText: Team OpenVPI
// SPDX-License-Identifier: GPL-3.0-only

#include "McpServerPage.h"

#include <QDir>
#include <QQmlComponent>
#include <QVariant>

#include <CoreApi/applicationinfo.h>
#include <CoreApi/runtimeinterface.h>

#include <remoteinvocation/internal/McpServer.h>

namespace RemoteInvocation::Internal {

    McpServerPage::McpServerPage(McpServer *server, QObject *parent)
        : Core::ISettingPage(QStringLiteral("org.diffscope.remoteinvocation.McpServer"), parent), m_server(server) {
        setTitle(tr("MCP Server"));
        setDescription(tr("Configure local invocation of batch processing methods through MCP"));
    }

    McpServerPage::~McpServerPage() {
        delete m_widget;
    }

    QString McpServerPage::skillsDirectory() const {
#ifdef Q_OS_MACOS
        const QString resourceDir = Core::ApplicationInfo::systemLocation(Core::ApplicationInfo::Resources) + QStringLiteral("/share");
#else
        const QString resourceDir = Core::ApplicationInfo::systemLocation(Core::ApplicationInfo::Resources);
#endif
        return QDir(resourceDir).filePath(QStringLiteral("skills"));
    }

    bool McpServerPage::matches(const QString &word) {
        if (Core::ISettingPage::matches(word)) {
            return true;
        }
        widget();
        auto matcher = m_widget->property("matcher").value<QObject *>();
        bool result{};
        return matcher && QMetaObject::invokeMethod(matcher, "matches", qReturnArg(result), word) && result;
    }

    QObject *McpServerPage::widget() {
        if (m_widget) {
            return m_widget;
        }
        QQmlComponent component(Core::RuntimeInterface::qmlEngine(), QStringLiteral("DiffScope.RemoteInvocation"), QStringLiteral("McpServerPage"));
        if (component.isError()) {
            qFatal() << component.errorString();
        }
        m_widget = component.createWithInitialProperties({{QStringLiteral("pageHandle"), QVariant::fromValue(this)}});
        if (!m_widget) {
            qFatal() << component.errorString();
        }
        m_widget->setParent(this);
        return m_widget;
    }

    void McpServerPage::beginSetting() {
        widget();
        m_widget->setProperty("mcpEnabled", m_server->enabled());
        m_widget->setProperty("port", m_server->port());
        m_widget->setProperty("started", true);
        Core::ISettingPage::beginSetting();
    }

    bool McpServerPage::accept() {
        m_server->setConfiguration(m_widget->property("mcpEnabled").toBool(), m_widget->property("port").toInt());
        return Core::ISettingPage::accept();
    }

    void McpServerPage::endSetting() {
        m_widget->setProperty("started", false);
        Core::ISettingPage::endSetting();
    }

}

#include "moc_McpServerPage.cpp"
