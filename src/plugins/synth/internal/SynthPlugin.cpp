// SPDX-FileCopyrightText: Team OpenVPI
// SPDX-License-Identifier: LGPL-3.0-or-later

#include "SynthPlugin.h"

#include <QLoggingCategory>
#include <QQmlComponent>
#include <QSplashScreen>

#include <CoreApi/runtimeinterface.h>
#include <CoreApi/settingcatalog.h>
#include <CoreApi/translationmanager.h>

#include <extensionsystem/pluginspec.h>

#include <QAKCore/actionregistry.h>
#include <QAKQuick/quickpresentation.h>

#include <colorscheme/ColorSchemeManager.h>

#include <coreplugin/CoreInterface.h>
#include <coreplugin/FileOpenDispatcher.h>
#include <coreplugin/HomeWindowInterface.h>
#include <coreplugin/ProjectWindowInterface.h>
#include <singercatalog/SingerRegistry.h>

#include <synth/DsspServerInterface.h>
#include <synth/PackageManagerInterface.h>
#include <synth/SynthInterface.h>
#include <synth/internal/ArchitecturePage.h>
#include <synth/internal/AudioExtractionAddOn.h>
#include <synth/internal/DsspServerAddOn.h>
#include <synth/internal/DsspServerManager.h>
#include <synth/internal/DsspServerPage.h>
#include <synth/internal/PackageFileOpenHandler.h>
#include <synth/internal/PackageManagerAddOn.h>
#include <synth/internal/PackageManagerController.h>
#include <synth/internal/PackageManagerPage.h>
#include <synth/internal/PackageManagerSettings.h>
#include <synth/internal/ServicesPage.h>
#include <synth/internal/SynthColorSchemeProvider.h>
#include <synth/internal/SynthService.h>
#include <synth/internal/SynthTheme.h>
#include <synth/internal/SynthesisPage.h>
#include <synth/internal/SynthesisProjectAddOn.h>
#include <synth/internal/SynthesisServicePanelAddOn.h>

#include <org.diffscope.synth_actions.qak.h>

namespace Synth::Internal {

    Q_STATIC_LOGGING_CATEGORY(lcSynthPlugin, "diffscope.synth.plugin")

    SynthPlugin::SynthPlugin() = default;
    SynthPlugin::~SynthPlugin() = default;

    bool SynthPlugin::initialize(const QStringList &, QString *errorMessage) {
        Core::RuntimeInterface::translationManager()->addTranslationPath(
            pluginSpec()->location() + QStringLiteral("/translations")
        );
        Core::CoreInterface::actionRegistry()->addExtension(::synthActionExtension());
        Core::RuntimeInterface::splash()->showMessage(tr("Initializing synthesis plugin..."));

        qCInfo(lcSynthPlugin) << "Initializing";
        new SynthTheme(this);
        Core::CoreInterface::colorSchemeManager()->registerProvider(new SynthColorSchemeProvider(this));
        m_service = new SynthService(this);
        if (!m_service->initialize(errorMessage)) {
            qCCritical(lcSynthPlugin) << "Initialization failed"
                                      << (errorMessage ? *errorMessage : QString{});
            return false;
        }
        initializeControlPanels();

        new PackageManagerSettings(pluginSpec()->location(), this);
        m_dsspServer = new DsspServerManager(pluginSpec()->location(), this);
        Core::RuntimeInterface::instance()->addObject(m_dsspServer);
        SynthInterface::instance()->setDsspServer(new DsspServerInterface(m_dsspServer, this));
        m_dsspServer->initialize();

        m_packageManager = new PackageManagerController(this);
        Core::RuntimeInterface::instance()->addObject(m_packageManager);
        SynthInterface::instance()->setPackageManager(new PackageManagerInterface(m_packageManager, this));
        Core::CoreInterface::fileOpenDispatcher()->registerHandler(new PackageFileOpenHandler(m_packageManager, this));

        auto rootPage = new SynthesisPage;
        rootPage->addPage(new ArchitecturePage);
        rootPage->addPage(new ServicesPage(m_service));
        rootPage->addPage(new DsspServerPage(m_dsspServer));
        rootPage->addPage(new PackageManagerPage(m_dsspServer));
        Core::CoreInterface::settingCatalog()->addPage(rootPage);

        Core::ProjectWindowInterfaceRegistry::instance()->attach<SynthesisServicePanelAddOn>();
        Core::ProjectWindowInterfaceRegistry::instance()->attach<SynthesisProjectAddOn>();
        Core::ProjectWindowInterfaceRegistry::instance()->attach<AudioExtractionAddOn>();
        Core::HomeWindowInterfaceRegistry::instance()->attach<DsspServerAddOn>();
        Core::ProjectWindowInterfaceRegistry::instance()->attach<DsspServerAddOn>();
        Core::HomeWindowInterfaceRegistry::instance()->attach<PackageManagerAddOn>();
        Core::ProjectWindowInterfaceRegistry::instance()->attach<PackageManagerAddOn>();
        qCInfo(lcSynthPlugin) << "Initialized";
        return true;
    }

    void SynthPlugin::extensionsInitialized() {
        connect(Core::CoreInterface::singerRegistry(), &SingerCatalog::SingerRegistry::refreshRequested, m_service, &SynthService::refreshAll);
        m_dsspServer->enableNotifications();
        auto component = new QQmlComponent(Core::RuntimeInterface::qmlEngine(), QStringLiteral("DiffScope.Synth"), QStringLiteral("SynthesisEnvironmentWelcomeWizardPage"), this);
        if (component->isError())
            qFatal() << component->errorString();
        QAK::registerQuickComponent(Core::CoreInterface::actionContext(), QStringLiteral("org.diffscope.synth.welcomeWizard.synthesisEnvironment"), component, this);
        auto packageManagerComponent = new QQmlComponent(Core::RuntimeInterface::qmlEngine(), QStringLiteral("DiffScope.Synth"), QStringLiteral("PackageManagerWelcomeWizardPage"), this);
        if (packageManagerComponent->isError())
            qFatal() << packageManagerComponent->errorString();
        QAK::registerQuickComponent(Core::CoreInterface::actionContext(), QStringLiteral("org.diffscope.synth.welcomeWizard.packageManager"), packageManagerComponent, this);
    }

    void SynthPlugin::initializeControlPanels() {
        auto engine = Core::RuntimeInterface::qmlEngine();
        auto architecturePanel = new QQmlComponent(engine, QStringLiteral("DiffScope.Synth"), QStringLiteral("DiffSingerArchitectureControlPanel"), this);
        if (architecturePanel->isError())
            qFatal() << architecturePanel->errorString();
        auto singerPanel = new QQmlComponent(engine, QStringLiteral("DiffScope.Synth"), QStringLiteral("DiffSingerSingerControlPanel"), this);
        if (singerPanel->isError())
            qFatal() << singerPanel->errorString();
        if (!SynthInterface::instance()->registerBuiltInArchitecture(QStringLiteral("diffsinger"), architecturePanel, singerPanel))
            qCWarning(lcSynthPlugin) << "The built-in DiffSinger control panels could not be registered.";
    }

    bool SynthPlugin::delayedInitialize() {
        qCInfo(lcSynthPlugin) << "Starting delayed initialization and initial DSSP refresh";
        m_service->startDelayedInitialization();
        return IPlugin::delayedInitialize();
    }

    ExtensionSystem::IPlugin::ShutdownFlag SynthPlugin::aboutToShutdown() {
        qCInfo(lcSynthPlugin) << "Shutting down";
        if (m_packageManager)
            m_packageManager->shutdown();
        if (m_dsspServer)
            m_dsspServer->shutdown();
        if (m_service)
            m_service->shutdown();
        qCInfo(lcSynthPlugin) << "Shut down";
        return SynchronousShutdown;
    }

}
