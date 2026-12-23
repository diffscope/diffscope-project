// SPDX-FileCopyrightText: Team OpenVPI
// SPDX-License-Identifier: GPL-3.0-only

#include "McpServerWelcomeWizardPageHelper.h"

#include <CoreApi/runtimeinterface.h>

#include <remoteinvocation/internal/McpServer.h>

namespace RemoteInvocation::Internal {

    McpServerWelcomeWizardPageHelper::McpServerWelcomeWizardPageHelper(QObject *parent)
        : QObject(parent), m_server(Core::RuntimeInterface::instance()->getFirstObject<McpServer>()) {
        Q_ASSERT(m_server);
        connect(m_server, &McpServer::configurationChanged, this, &McpServerWelcomeWizardPageHelper::configurationChanged);
    }

    McpServerWelcomeWizardPageHelper::~McpServerWelcomeWizardPageHelper() = default;

    bool McpServerWelcomeWizardPageHelper::enabled() const {
        return m_server->enabled();
    }

    void McpServerWelcomeWizardPageHelper::setEnabled(bool enabled) {
        m_server->setConfiguration(enabled, m_server->port());
    }

    QString McpServerWelcomeWizardPageHelper::promptText() const {
        return m_server->promptText(m_server->port());
    }

}

#include "moc_McpServerWelcomeWizardPageHelper.cpp"
