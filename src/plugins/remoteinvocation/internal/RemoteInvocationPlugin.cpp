// SPDX-FileCopyrightText: Team OpenVPI
// SPDX-License-Identifier: GPL-3.0-only

#include "RemoteInvocationPlugin.h"

#include <QLoggingCategory>
#include <QQmlComponent>

#include <CoreApi/runtimeinterface.h>
#include <CoreApi/settingcatalog.h>
#include <CoreApi/translationmanager.h>

#include <extensionsystem/pluginspec.h>

#include <QAKCore/actionregistry.h>
#include <QAKQuick/quickpresentation.h>

#include <coreplugin/CoreInterface.h>
#include <coreplugin/HomeWindowInterface.h>
#include <coreplugin/ProjectWindowInterface.h>

#include <batchprocess/BatchProcessInterface.h>
#include <remoteinvocation/internal/McpServer.h>
#include <remoteinvocation/internal/McpServerAddOn.h>
#include <remoteinvocation/internal/McpServerPage.h>

#include <org.diffscope.remoteinvocation_actions.qak.h>

namespace RemoteInvocation::Internal {

    Q_STATIC_LOGGING_CATEGORY(lcRemoteInvocationPlugin, "diffscope.remoteinvocation.plugin")

    RemoteInvocationPlugin::RemoteInvocationPlugin() = default;
    RemoteInvocationPlugin::~RemoteInvocationPlugin() = default;

    bool RemoteInvocationPlugin::initialize(const QStringList &, QString *) {
        qCInfo(lcRemoteInvocationPlugin) << "Initializing remote invocation plugin";
        Core::RuntimeInterface::translationManager()->addTranslationPath(pluginSpec()->location() + QStringLiteral("/translations"));
        m_mcpServer = new McpServer(this);
        Core::RuntimeInterface::instance()->addObject(m_mcpServer);
        Core::CoreInterface::actionRegistry()->addExtension(::remoteinvocationActionExtension());
        auto welcomeWizardPage = new QQmlComponent(Core::RuntimeInterface::qmlEngine(), QStringLiteral("DiffScope.RemoteInvocation"), QStringLiteral("McpServerWelcomeWizardPage"), this);
        if (welcomeWizardPage->isError()) {
            qFatal() << welcomeWizardPage->errorString();
        }
        QAK::registerQuickComponent(Core::CoreInterface::actionContext(), QStringLiteral("org.diffscope.remoteinvocation.welcomeWizard.mcpServer"), welcomeWizardPage, this);
        Core::HomeWindowInterfaceRegistry::instance()->attach<McpServerAddOn>();
        Core::ProjectWindowInterfaceRegistry::instance()->attach<McpServerAddOn>();
        return true;
    }

    void RemoteInvocationPlugin::extensionsInitialized() {
        auto page = new McpServerPage(m_mcpServer);
        auto catalog = Core::CoreInterface::settingCatalog();
        if (auto batchProcessPage = catalog->page(QStringLiteral("org.diffscope.batchprocess.BatchProcess"))) {
            batchProcessPage->addPage(page);
        } else {
            catalog->addPage(page);
        }
        m_mcpServer->initialize(BatchProcess::BatchProcessInterface::instance());
    }

    ExtensionSystem::IPlugin::ShutdownFlag RemoteInvocationPlugin::aboutToShutdown() {
        m_mcpServer->shutdown();
        return SynchronousShutdown;
    }

}

#include "moc_RemoteInvocationPlugin.cpp"
