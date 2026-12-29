// SPDX-FileCopyrightText: Team OpenVPI
// SPDX-License-Identifier: Apache-2.0

#include "CorePlugin.h"

#include <algorithm>

#include <QApplication>
#include <QColor>
#include <QDirIterator>
#include <QFontDatabase>
#include <QImage>
#include <QImageReader>
#include <QLoggingCategory>
#include <QMainWindow>
#include <QNetworkProxy>
#include <QNetworkProxyFactory>
#include <QPushButton>
#include <QQmlComponent>
#include <QQuickImageProvider>
#include <QQuickWindow>
#include <QSplashScreen>
#include <QThread>
#include <QTimer>
#include <QUrl>
#include <QUrlQuery>

#include <CoreApi/FileOpenEventSource.h>
#include <CoreApi/applicationinfo.h>
#include <CoreApi/runtimeinterface.h>
#include <CoreApi/settingcatalog.h>
#include <CoreApi/translationmanager.h>
#include <CoreApi/windowsystem.h>

#include <extensionsystem/pluginmanager.h>
#include <extensionsystem/pluginspec.h>

#include <QAKCore/actioncontext.h>
#include <QAKCore/actionregistry.h>
#include <QAKQuick/quickpresentation.h>

#include <SVSCraftCore/MusicPitch.h>
#include <SVSCraftFluentSystemIcons/FluentSystemIcons.h>
#include <SVSCraftQuick/MessageBox.h>
#include <SVSCraftQuick/Theme.h>

#include <colorscheme/ColorSchemeManager.h>

#include <dspxproject/CheckerRegistry.h>
#include <dspxproject/DocumentPersistenceHookRegistry.h>
#include <loadapi/initroutine.h>

#include <notifications/NotificationCenter.h>

#include <uishell/ActionIconProvider.h>

#include <coreplugin/CoreInterface.h>
#include <dspxproject/Clipboard.h>
#include <coreplugin/FileOpenDispatcher.h>
#include <coreplugin/HomeWindowInterface.h>
#include <dspxproject/ProjectDocumentContext.h>
#include <dspxproject/ProjectLifecycleScenario.h>
#include <coreplugin/ProjectWindowInterface.h>
#include <coreplugin/internal/ActionConfiguration.h>
#include <coreplugin/internal/AfterSavingNotifyAddOn.h>
#include <coreplugin/internal/AppearancePage.h>
#include <coreplugin/internal/BehaviorPreference.h>
#include <coreplugin/internal/CloseSaveCheckAddOn.h>
#include <coreplugin/internal/ColorSchemePage.h>
#include <coreplugin/internal/CoreColorSchemeProvider.h>
#include <coreplugin/internal/DocumentPage.h>
#include <coreplugin/internal/EditActionsAddOn.h>
#include <coreplugin/internal/FileBackupPage.h>
#include <coreplugin/internal/FileDropAddOn.h>
#include <coreplugin/internal/FillLyricsAddOn.h>
#include <coreplugin/internal/FindActionsAddOn.h>
#include <coreplugin/internal/GeneralPage.h>
#include <coreplugin/internal/HistoryAddOn.h>
#include <coreplugin/internal/HomeAddOn.h>
#include <coreplugin/internal/InsertItemAddOn.h>
#include <coreplugin/internal/ItemSelectorAddOn.h>
#include <coreplugin/internal/KeymapPage.h>
#include <coreplugin/internal/LogPage.h>
#include <coreplugin/internal/MenuPage.h>
#include <coreplugin/internal/MessageBoxFileOpenSelector.h>
#include <coreplugin/internal/NotificationAddOn.h>
#include <coreplugin/internal/PlatformJumpListHelper.h>
#include <coreplugin/internal/ProblemsAddOn.h>
#include <coreplugin/internal/ProjectEditorChecker.h>
#include <coreplugin/internal/ProjectEditorPersistenceHook.h>
#include <coreplugin/internal/ProjectFileOpenHandler.h>
#include <coreplugin/internal/ProjectLifecycleAddOn.h>
#include <coreplugin/internal/ProjectStartupTimerAddOn.h>
#include <coreplugin/internal/ProjectWindowNavigatorAddOn.h>
#include <coreplugin/internal/PropertiesAddOn.h>
#include <coreplugin/internal/RecentFileAddOn.h>
#include <coreplugin/internal/ShortNoteProblemAddOn.h>
#include <coreplugin/internal/SourcesProblemAddOn.h>
#include <coreplugin/internal/TimeIndicatorPage.h>
#include <coreplugin/internal/TimelineAddOn.h>
#include <coreplugin/internal/UndoAddOn.h>
#include <coreplugin/internal/ViewVisibilityAddOn.h>
#include <coreplugin/internal/WorkspaceAddOn.h>
#include <coreplugin/internal/WorkspacePanelHistory.h>
#include <singercatalog/DefaultLyricManager.h>

#include <org.diffscope.core_actions.qak.h>

namespace Core::Internal {

    Q_STATIC_LOGGING_CATEGORY(lcCorePlugin, "diffscope.core.coreplugin")
    Q_STATIC_LOGGING_CATEGORY(lcAppIconImageProvider, "diffscope.core.appiconimageprovider")

    class AppIconImageProvider : public QQuickImageProvider {
    public:
        AppIconImageProvider() : QQuickImageProvider(Image) {
            for (const auto &subDirName : m_iconDir.entryList(QDir::Dirs | QDir::NoDotAndDotDot)) {
                QDir subDir(m_iconDir.filePath(subDirName));
                qCDebug(lcAppIconImageProvider) << "Processing icon directory:" << subDir.path();
                QList<int> sizes;
                for (const auto &fileInfo : subDir.entryInfoList(QDir::Files)) {
                    qCDebug(lcAppIconImageProvider) << "Processing icon file:" << fileInfo.fileName();
                    static const auto pattern = QRegularExpression(R"(^(\d+)x\d+\.png$)");
                    const auto match = pattern.match(fileInfo.fileName());
                    if (match.hasMatch()) {
                        qCDebug(lcAppIconImageProvider) << "Found icon size:" << match.captured(1);
                        sizes.append(match.captured(1).toInt());
                    }
                }
                std::ranges::sort(sizes);
                m_iconMap.insert(subDirName, sizes);
            }
        }

        QImage requestImage(const QString &id, QSize *size, const QSize &requestedSize) override {
            qCDebug(lcAppIconImageProvider) << "Requesting icon:" << id << requestedSize;
            const QUrl url(id);
            const auto iconId = url.path();
            if (iconId == QStringLiteral("banner")) {
                QImageReader reader(QStringLiteral(":/diffscope/coreplugin/logos/Banner.png"));
                auto image = reader.read();
                if (image.isNull()) {
                    qCWarning(lcAppIconImageProvider) << "No banner found";
                    return {};
                }
                const auto foregroundColor = QColor(QUrlQuery(url).queryItemValue(QStringLiteral("color")));
                if (foregroundColor.isValid()) {
                    image = image.convertToFormat(QImage::Format_ARGB32);
                    constexpr int maskLeft = 1024;
                    for (int y = 0; y < image.height(); ++y) {
                        auto *line = reinterpret_cast<QRgb *>(image.scanLine(y));
                        for (int x = maskLeft; x < image.width(); ++x) {
                            const auto pixel = line[x];
                            const auto alpha = qAlpha(pixel) * foregroundColor.alpha() / 255;
                            if (alpha == 0)
                                continue;
                            line[x] = qRgba(foregroundColor.red(), foregroundColor.green(), foregroundColor.blue(), alpha);
                        }
                    }
                }
                if (requestedSize.isValid())
                    image = image.scaled(requestedSize, Qt::KeepAspectRatio, Qt::SmoothTransformation);
                if (size)
                    *size = image.size();
                return image;
            }
            auto sizes = m_iconMap.value(iconId);
            if (sizes.isEmpty()) {
                qCWarning(lcAppIconImageProvider) << "No icon found for:" << id;
                return {};
            }
            if (!requestedSize.isValid()) {
                size->setWidth(1024);
                size->setHeight(1024);
            } else {
                *size = requestedSize;
            }
            auto pTargetSize = std::ranges::lower_bound(sizes, qMax(size->width(), size->height()));
            auto targetSize = pTargetSize == sizes.end() ? sizes.last() : *pTargetSize;
            QDir subDir(m_iconDir.filePath(iconId));
            QImageReader reader(subDir.filePath(QString::number(targetSize) + "x" + QString::number(targetSize) + ".png"));
            return reader.read();
        }

    private:
        static const QDir m_iconDir;
        QHash<QString, QList<int>> m_iconMap;
    };
    const QDir AppIconImageProvider::m_iconDir = QDir(":/diffscope/icons");

    CorePlugin::CorePlugin() {
        RuntimeInterface::qmlEngine()->addImageProvider("appicon", new AppIconImageProvider);
    }

    CorePlugin::~CorePlugin() = default;

    static constexpr char kOpenSettingsArg[] = "--open-settings";
    static constexpr char kNewProjectArg[] = "--new";
    static constexpr char kNoWarningLastRun[] = "--no-warning-last-run";
    static constexpr char kFatalWithoutPlugins[] = "--fatal-without-plugins";
    static constexpr char kNoWarningPluginError[] = "--no-warning-plugin-error";

    static WindowInterface *initializeGui(const QStringList &options, const QString &workingDirectory, const QStringList &args, bool fromRemoteCommand) {
        qCDebug(lcCorePlugin) << "Initializing GUI" << options << args;
        if (options.contains(kOpenSettingsArg)) {
            qCInfo(lcCorePlugin) << "Open settings dialog with command line args";
            CoreInterface::execSettingsDialog("", nullptr);
        }
        if (!args.isEmpty()) {
            QStringList filePaths;
            for (const auto &arg : args) {
                filePaths.append(QDir(workingDirectory).absoluteFilePath(arg));
            }
            CoreInterface::fileOpenDispatcher()->openFiles(filePaths);
            if (auto windowInterface = CoreInterface::windowSystem()->firstWindow()) {
                return windowInterface;
            }
        }
        auto windowInterface = CoreInterface::windowSystem()->firstWindow();
        if (!windowInterface || options.contains(kNewProjectArg) || (fromRemoteCommand && args.isEmpty())) {
            windowInterface = nullptr;
            if (options.contains(kNewProjectArg) || (BehaviorPreference::startupBehavior() & BehaviorPreference::SB_CreateNewProject)) {
                qCInfo(lcCorePlugin) << "Create new project on startup";
                if (auto context = CoreInterface::projectLifecycleScenario()->newProject()) {
                    windowInterface = qobject_cast<ProjectWindowInterface *>(context->parent());
                }
            }
            if (!windowInterface) {
                qCInfo(lcCorePlugin) << "Open home window on startup";
                CoreInterface::showHome();
                windowInterface = HomeWindowInterface::instance();
            }
        }
        auto win = windowInterface->window();
        if (win->visibility() == QWindow::Minimized) {
            win->showNormal();
        }
        win->raise();
        win->requestActivate();
        return windowInterface;
    }

    bool CorePlugin::initialize(const QStringList &arguments, QString *errorMessage) {
        RuntimeInterface::translationManager()->addTranslationPath(pluginSpec()->location() + QStringLiteral("/translations"));
        RuntimeInterface::splash()->showMessage(tr("Initializing core plugin..."));
        qCInfo(lcCorePlugin) << "Initializing";

        initializeSingletons();
        CoreInterface::fileOpenDispatcher()->setReady(false);
        initializeBehaviorPreference();
        initializeActions();
        initializeSettings();
        initializeWindows();
        initializeJumpList();
        initializeHelpContents();
        initializePropertyEditors();

        QApplication::setQuitOnLastWindowClosed(false);

        qCInfo(lcCorePlugin) << "Initialized";

        return true;
    }

    void CorePlugin::extensionsInitialized() {
        RuntimeInterface::instance()->addObject(new WorkspacePanelHistory(this));
        RuntimeInterface::splash()->showMessage(tr("Plugins loading complete, preparing for subsequent initialization..."));
        initializeColorScheme();
        ActionConfiguration::get()->load();
        for (auto plugin : ExtensionSystem::PluginManager::plugins()) {
            qCInfo(lcCorePlugin) << "Plugin" << plugin->name() << "enabled =" << plugin->isEffectivelyEnabled() << "enabledBySettings =" << plugin->isEnabledBySettings() << "hasError =" << plugin->hasError();
        }
        checkLastRun();
        checkPlugins();
        auto *fileOpenDispatcher = CoreInterface::fileOpenDispatcher();
        fileOpenDispatcher->registerHandler(new ProjectFileOpenHandler(this));
        fileOpenDispatcher->registerHandler(new ExternalProjectFileOpenHandler(this));
        fileOpenDispatcher->setDefaultSelector(new MessageBoxFileOpenSelector(this));

        auto fileOpenEventSource = RuntimeInterface::fileOpenEventSource();
        const auto openPendingFiles = [fileOpenEventSource] {
            const auto filePaths = fileOpenEventSource->takePendingFiles();
            if (filePaths.isEmpty()) {
                return;
            }
            auto firstWindow = CoreInterface::windowSystem()->firstWindow();
            CoreInterface::fileOpenDispatcher()->openFiles(filePaths, firstWindow ? firstWindow->window() : nullptr);
        };
        connect(fileOpenEventSource, &FileOpenEventSource::filesAvailable, this, openPendingFiles);
        openPendingFiles();
    }

    bool CorePlugin::delayedInitialize() {
        RuntimeInterface::splash()->showMessage(tr("Initializing GUI..."));
        qCInfo(lcCorePlugin) << "Initializing GUI";
        CoreInterface::fileOpenDispatcher()->setReady(true);
        // TODO plugin arguments
        auto args = QApplication::arguments();
        auto windowInterface = initializeGui(args, QDir::currentPath(), ExtensionSystem::PluginManager::arguments(), false);
        auto win = windowInterface->window();
        class ExposedListener : public QObject {
        public:
            explicit ExposedListener(QObject *parent) : QObject(parent) {
            }

            bool eventFilter(QObject *watched, QEvent *event) override {
                if (event->type() == QEvent::Expose && static_cast<QWindow *>(watched)->isExposed()) {
                    RuntimeInterface::splash()->close();
                    deleteLater();
                }
                return QObject::eventFilter(watched, event);
            }
        };
        if (win->isExposed()) {
            RuntimeInterface::splash()->close();
        } else {
            auto listener = new ExposedListener(win);
            win->installEventFilter(listener);
        }
        QApplication::setQuitOnLastWindowClosed(true);
        return false;
    }

    QObject *CorePlugin::remoteCommand(const QStringList &options, const QString &workingDirectory, const QStringList &args) {
        initializeGui(options, workingDirectory, args, true);
        return nullptr;
    }

    void CorePlugin::initializeSingletons() {
        new CoreInterface(this);
        auto *colorSchemeManager = CoreInterface::colorSchemeManager();
        colorSchemeManager->setUserPresetsDirectory(
            QDir(ApplicationInfo::applicationLocation(ApplicationInfo::Data)).filePath(QStringLiteral("colorschemes"))
        );
        colorSchemeManager->registerProvider(new CoreColorSchemeProvider(this));
        colorSchemeManager->registerBuiltInPreset(QStringLiteral("dark"), QStringLiteral(":/diffscope/coreplugin/colorschemes/dark.json"));
        colorSchemeManager->registerBuiltInPreset(QStringLiteral("light"), QStringLiteral(":/diffscope/coreplugin/colorschemes/light.json"));
        colorSchemeManager->registerBuiltInPreset(QStringLiteral("high-contrast"), QStringLiteral(":/diffscope/coreplugin/colorschemes/high-contrast.json"));
        colorSchemeManager->registerBuiltInPreset(QStringLiteral("cozy"), QStringLiteral(":/diffscope/coreplugin/colorschemes/cozy.json"));
        colorSchemeManager->registerBuiltInPreset(QStringLiteral("soft"), QStringLiteral(":/diffscope/coreplugin/colorschemes/soft.json"));
        colorSchemeManager->registerBuiltInPreset(QStringLiteral("neutral"), QStringLiteral(":/diffscope/coreplugin/colorschemes/neutral.json"));
        auto *checkerRegistry = CoreInterface::dspxCheckerRegistry();
        checkerRegistry->registerChecker(new ProjectEditorChecker(checkerRegistry));
        auto *persistenceHookRegistry = CoreInterface::dspxPersistenceHookRegistry();
        persistenceHookRegistry->registerHook(new ProjectEditorPersistenceHook(persistenceHookRegistry));
        new BehaviorPreference(this);
        new DspxProject::Clipboard(this);
    }

    void CorePlugin::initializeActions() {
        auto configuration = new ActionConfiguration(this);
        RuntimeInterface::instance()->addObject(ActionConfiguration::staticMetaObject.className(), configuration);
        auto actionRegistry = CoreInterface::actionRegistry();
        actionRegistry->addExtension(::corepluginActionExtension());
        for (const auto &iconName : SVS::FluentSystemIcons::getAllIconNames()) {
            auto icon = UIShell::actionIconFromUrl(QUrl(QStringLiteral("image://fluent-system-icons/") + iconName), RuntimeInterface::qmlEngine());
            icon.setThemeTint();
            actionRegistry->addIcon({}, iconName, icon);
        }
    }

    void CorePlugin::initializeSettings() {
        GeneralPage::setCorePluginTranslationsPath(pluginSpec()->location() + QStringLiteral("/translations"));
        auto sc = CoreInterface::settingCatalog();
        auto generalPage = new GeneralPage;
        generalPage->addPage(new LogPage);
        generalPage->addPage(new FileBackupPage);
        sc->addPage(generalPage);
        sc->addPage(new DocumentPage);
        auto appearancePage = new AppearancePage;
        appearancePage->addPage(new ColorSchemePage);
        sc->addPage(appearancePage);
        sc->addPage(new MenuPage);
        sc->addPage(new KeyMapPage);
        sc->addPage(new TimeIndicatorPage);
    }

    void CorePlugin::initializeWindows() {
        HomeWindowInterfaceRegistry::instance()->attach<ProjectLifecycleAddOn>();
        ProjectWindowInterfaceRegistry::instance()->attach<ProjectLifecycleAddOn>();
        HomeWindowInterfaceRegistry::instance()->attach<HomeAddOn>();
        HomeWindowInterfaceRegistry::instance()->attach<FileDropAddOn>();
        ProjectWindowInterfaceRegistry::instance()->attach<FileDropAddOn>();
        ProjectWindowInterfaceRegistry::instance()->attach<WorkspaceAddOn>();
        ProjectWindowInterfaceRegistry::instance()->attach<ViewVisibilityAddOn>();
        ProjectWindowInterfaceRegistry::instance()->attach<NotificationAddOn>();
        HomeWindowInterfaceRegistry::instance()->attach<FindActionsAddOn>();
        ProjectWindowInterfaceRegistry::instance()->attach<FindActionsAddOn>();
        ProjectWindowInterfaceRegistry::instance()->attach<EditActionsAddOn>();
        ProjectWindowInterfaceRegistry::instance()->attach<ShortNoteProblemAddOn>();
        ProjectWindowInterfaceRegistry::instance()->attach<SourcesProblemAddOn>();
        ProjectWindowInterfaceRegistry::instance()->attach<ProblemsAddOn>();
        ProjectWindowInterfaceRegistry::instance()->attach<ItemSelectorAddOn>();
        ProjectWindowInterfaceRegistry::instance()->attach<FillLyricsAddOn>();
        ProjectWindowInterfaceRegistry::instance()->attach<InsertItemAddOn>();
        ProjectWindowInterfaceRegistry::instance()->attach<UndoAddOn>();
        ProjectWindowInterfaceRegistry::instance()->attach<HistoryAddOn>();
        ProjectWindowInterfaceRegistry::instance()->attach<TimelineAddOn>();
        ProjectWindowInterfaceRegistry::instance()->attach<ProjectStartupTimerAddOn>();
        HomeWindowInterfaceRegistry::instance()->attach<RecentFileAddOn>();
        ProjectWindowInterfaceRegistry::instance()->attach<RecentFileAddOn>();
        HomeWindowInterfaceRegistry::instance()->attach<ProjectWindowNavigatorAddOn>();
        ProjectWindowInterfaceRegistry::instance()->attach<ProjectWindowNavigatorAddOn>();
        ProjectWindowInterfaceRegistry::instance()->attach<AfterSavingNotifyAddOn>();
        ProjectWindowInterfaceRegistry::instance()->attach<CloseSaveCheckAddOn>();
        ProjectWindowInterfaceRegistry::instance()->attach<PropertiesAddOn>();

        auto windowSystem = CoreInterface::windowSystem();
        connect(windowSystem, &WindowSystem::windowAboutToDestroy, this, [](WindowInterface *windowInterface) {
            if (RuntimeInterface::exitInProgress() || !qobject_cast<ProjectWindowInterface *>(windowInterface)) {
                return;
            }

            const auto startupBehavior = BehaviorPreference::startupBehavior();
            const bool closeHomeAfterOpening = startupBehavior & BehaviorPreference::SB_CloseHomeWindowAfterOpeningProject;
            const bool reopenHomeOnLastProjectClosed = startupBehavior & BehaviorPreference::SB_OpenHomeWindowWhenLastProjectClosed;

            if (closeHomeAfterOpening && !reopenHomeOnLastProjectClosed) {
                return;
            }

            const bool hasOtherProjectWindow = std::ranges::any_of(CoreInterface::windowSystem()->windows(), [](auto w) {
                return qobject_cast<ProjectWindowInterface *>(w);
            });

            if (!hasOtherProjectWindow) {
                CoreInterface::showHome();
            }
        });
    }

    void CorePlugin::initializeBehaviorPreference() {
        auto behaviorPreference = BehaviorPreference::instance();
        auto notificationCenter = RuntimeInterface::instance()->getFirstObject<Notifications::NotificationCenter>();
        QObject::connect(behaviorPreference, &BehaviorPreference::notificationAutoHideTimeoutChanged, notificationCenter, [notificationCenter] {
            notificationCenter->setAutoHideTimeout(BehaviorPreference::notificationAutoHideTimeout());
        });
        auto defaultLyricManager = CoreInterface::defaultLyricManager();
        QObject::connect(behaviorPreference, &BehaviorPreference::fallbackLyricTextChanged, defaultLyricManager, [defaultLyricManager] {
            defaultLyricManager->setFallback(BehaviorPreference::fallbackLyricText());
        });
        const auto updateFont = [=] {
            if (!BehaviorPreference::useCustomFont()) {
                auto font = QFontDatabase::systemFont(QFontDatabase::GeneralFont);
                QApplication::setFont(font);
                SVS::Theme::defaultTheme()->setFont(font);
            } else {
                auto font = QApplication::font();
                font.setFamily(BehaviorPreference::fontFamily());
                font.setStyleName(BehaviorPreference::fontStyle());
                QApplication::setFont(font);
                SVS::Theme::defaultTheme()->setFont(font);
            }
        };
        QObject::connect(behaviorPreference, &BehaviorPreference::useCustomFontChanged, updateFont);
        QObject::connect(behaviorPreference, &BehaviorPreference::fontFamilyChanged, updateFont);
        QObject::connect(behaviorPreference, &BehaviorPreference::fontStyleChanged, updateFont);
        const auto updateAnimation = [=] {
            auto v = 250 * BehaviorPreference::animationSpeedRatio() *
                     (BehaviorPreference::isAnimationEnabled() ? 1 : 0);
            SVS::Theme::defaultTheme()->setColorAnimationDuration(static_cast<int>(v));
            SVS::Theme::defaultTheme()->setVisualEffectAnimationDuration(static_cast<int>(v));
        };
        QObject::connect(behaviorPreference, &BehaviorPreference::animationEnabledChanged, updateAnimation);
        QObject::connect(behaviorPreference, &BehaviorPreference::animationSpeedRatioChanged, updateAnimation);
        const auto updateProxy = [] {
            switch (BehaviorPreference::proxyOption()) {
            case BehaviorPreference::PO_None:
                QNetworkProxyFactory::setUseSystemConfiguration(false);
                QNetworkProxy::setApplicationProxy(QNetworkProxy::NoProxy);
                break;
            case BehaviorPreference::PO_System:
                QNetworkProxy::setApplicationProxy(QNetworkProxy::DefaultProxy);
                QNetworkProxyFactory::setUseSystemConfiguration(true);
                break;
            case BehaviorPreference::PO_Manual:
                QNetworkProxyFactory::setUseSystemConfiguration(false);
                QNetworkProxy::setApplicationProxy({
                    BehaviorPreference::proxyType() == BehaviorPreference::PT_Socks5 ? QNetworkProxy::Socks5Proxy : QNetworkProxy::HttpProxy,
                    BehaviorPreference::proxyHostname(),
                    BehaviorPreference::proxyPort(),
                    BehaviorPreference::proxyHasAuthentication() ? BehaviorPreference::proxyUsername() : QString(),
                    BehaviorPreference::proxyHasAuthentication() ? BehaviorPreference::proxyPassword() : QString(),
                });
                break;
            }
        };
        QObject::connect(behaviorPreference, &BehaviorPreference::proxyOptionChanged, updateProxy);
        QObject::connect(behaviorPreference, &BehaviorPreference::proxyTypeChanged, updateProxy);
        QObject::connect(behaviorPreference, &BehaviorPreference::proxyHostnameChanged, updateProxy);
        QObject::connect(behaviorPreference, &BehaviorPreference::proxyPortChanged, updateProxy);
        QObject::connect(behaviorPreference, &BehaviorPreference::proxyHasAuthenticationChanged, updateProxy);
        QObject::connect(behaviorPreference, &BehaviorPreference::proxyUsernameChanged, updateProxy);
        QObject::connect(behaviorPreference, &BehaviorPreference::proxyPasswordChanged, updateProxy);
        QObject::connect(behaviorPreference, &BehaviorPreference::commandPaletteClearHistoryRequested, [] {
            auto state = RuntimeInterface::state();
            state->beginGroup(QStringLiteral("org.diffscope.core.findActions"));
            state->remove(QStringLiteral("priorityActions"));
            state->endGroup();
        });
        behaviorPreference->load();
        switch (BehaviorPreference::centralCName()) {
            case BehaviorPreference::CCN_C3:
                SVS::MusicPitch::setDisplayOctaveBase(-2);
                break;
            case BehaviorPreference::CCN_C4:
                SVS::MusicPitch::setDisplayOctaveBase(-1);
                break;
            case BehaviorPreference::CCN_C5:
                SVS::MusicPitch::setDisplayOctaveBase(0);
                break;
        }
        updateProxy();
        if (!(behaviorPreference->graphicsBehavior() & BehaviorPreference::GB_Hardware)) {
            QQuickWindow::setGraphicsApi(QSGRendererInterface::Software);
        }
        if (behaviorPreference->graphicsBehavior() & BehaviorPreference::GB_Antialiasing) {
            auto sf = QSurfaceFormat::defaultFormat();
            sf.setSamples(8);
            QSurfaceFormat::setDefaultFormat(sf);
        }
    }

    void CorePlugin::initializeColorScheme() {
        auto *colorSchemeManager = CoreInterface::colorSchemeManager();
        CoreColorSchemeProvider::loadPersistedState(colorSchemeManager);
        colorSchemeManager->apply();
    }

    void CorePlugin::initializeJumpList() {
        PlatformJumpListHelper::initializePlatformJumpList();
    }

    void CorePlugin::initializeHelpContents() {
        auto component = new QQmlComponent(RuntimeInterface::qmlEngine(), "DiffScope.Core", "ColorSchemeWelcomeWizardPage", this);
        if (component->isError()) {
            qFatal() << component->errorString();
        }
        QAK::registerQuickComponent(CoreInterface::actionContext(), QStringLiteral("org.diffscope.core.welcomeWizard.colorScheme"), component, this);
    }

    void CorePlugin::initializePropertyEditors() {
        const auto f = [=, this](const QString &typeName, const QString &id) {
            auto component = new QQmlComponent(RuntimeInterface::qmlEngine(), "DiffScope.Core", typeName, this);
            if (component->isError()) {
                qFatal() << component->errorString();
            }
            RuntimeInterface::instance()->addObject(id, component);
        };
        f("MetadataPropertyEditor", "org.diffscope.core.propertyeditor.document");
        f("MasterControlPropertyEditor", "org.diffscope.core.propertyeditor.document");
        f("LoopPropertyEditor", "org.diffscope.core.propertyeditor.document");

        f("ClipPropertyEditor", "org.diffscope.core.propertyeditor.clip");
        f("VirtualSingerPropertyEditor", "org.diffscope.core.propertyeditor.clip");
        f("ControlPropertyEditor", "org.diffscope.core.propertyeditor.clip");
        f("ClipTimePropertyEditor", "org.diffscope.core.propertyeditor.clip");

        f("LabelPropertyEditor", "org.diffscope.core.propertyeditor.label");

        f("NotePropertyEditor", "org.diffscope.core.propertyeditor.note");
        f("NoteLyricPropertyEditor", "org.diffscope.core.propertyeditor.note");
        f("NotePitchPropertyEditor", "org.diffscope.core.propertyeditor.note");
        f("NoteTimePropertyEditor", "org.diffscope.core.propertyeditor.note");
        f("NotePhonemePropertyEditor", "org.diffscope.core.propertyeditor.note");

        f("TempoPropertyEditor", "org.diffscope.core.propertyeditor.tempo");

        f("TrackPropertyEditor", "org.diffscope.core.propertyeditor.track");
        f("ControlPropertyEditor", "org.diffscope.core.propertyeditor.track");
        f("TrackDisplayPropertyEditor", "org.diffscope.core.propertyeditor.track");

        f("KeySignaturePropertyEditor", "org.diffscope.core.propertyeditor.keysignature");

        f("AnchorNodeParameterPropertyEditor", "org.diffscope.core.propertyeditor.anchornode");

        f("DynamicMixingAnchorPropertyEditor", "org.diffscope.core.propertyeditor.dynamicmixinganchor");

    }

    void CorePlugin::checkLastRun() {
        auto state = RuntimeInterface::state();
        state->beginGroup(QStringLiteral("org.diffscope.core.startup"));
        state->setValue(QStringLiteral("lastInitializationAbortedFlag"), false);
        bool lastRunWarningSuppressed = QApplication::arguments().contains(kNoWarningLastRun);
        if (state->value(QStringLiteral("lastRunTerminatedAbnormally")).toBool() && !lastRunWarningSuppressed) {
            qCWarning(lcCorePlugin) << "Last run terminated abnormally";
            SVS::MessageBox::warning(RuntimeInterface::qmlEngine(), nullptr, tr("Last run terminated abnormally"), tr("%1 did not exit normally during its last run.\n\nTo check for unsaved files, please go to Recovery Files.").arg(QApplication::applicationDisplayName()));
        }
        state->setValue(QStringLiteral("lastRunTerminatedAbnormally"), true);
        state->endGroup();
        RuntimeInterface::addExitCallback([](int exitCode) {
            if (exitCode == 0) {
                auto state = RuntimeInterface::state();
                state->beginGroup(QStringLiteral("org.diffscope.core.startup"));
                state->setValue(QStringLiteral("lastRunTerminatedAbnormally"), false);
                state->endGroup();
            }
        });
    }

    void CorePlugin::checkPlugins() {
        auto args = QApplication::arguments();
        if (auto i = args.indexOf(kFatalWithoutPlugins); i != -1) {
            QList<QString> pluginIdList;
            for (auto j = i + 1; j < args.size(); ++j) {
                if (args[j].startsWith('-'))
                    break;
                pluginIdList.append(args[j]);
            }
            QList<QString> requiredPluginsWithError;
            for (auto plugin : ExtensionSystem::PluginManager::plugins()) {
                if (pluginIdList.contains(plugin->name())) {
                    pluginIdList.removeAll(plugin->name());
                    if (plugin->hasError()) {
                        requiredPluginsWithError.append(plugin->name());
                    }
                }
            }
            if (!pluginIdList.isEmpty()) {
                qFatal() << "Missing plugins specified by" << kFatalWithoutPlugins << ":" << pluginIdList;
            }
            if (!requiredPluginsWithError.isEmpty()) {
                qFatal() << "Plugins specified by" << kFatalWithoutPlugins << "have errors:" << requiredPluginsWithError;
            }
        }

        QList<ExtensionSystem::PluginSpec *> errorPlugins;
        std::ranges::copy(
            ExtensionSystem::PluginManager::plugins() | std::views::filter([](auto *plugin) {
                return plugin->hasError();
            }),
            std::back_inserter(errorPlugins)
        );
        bool isPluginErrorSuppressed = QApplication::arguments().contains(kNoWarningPluginError);
        if (!errorPlugins.isEmpty() && !isPluginErrorSuppressed) {
            static auto errorMessage = tr("Errors occurred while loading some plugins:\n\n%1\n\nPlease go to Plugins to see more details.");
            QStringList pluginErrorMessages;
            std::ranges::transform(errorPlugins, std::back_inserter(pluginErrorMessages), [](auto plugin) {
                return tr("%1 (%2)").arg(plugin->displayName(), plugin->name());
            });
            SVS::MessageBox::critical(RuntimeInterface::qmlEngine(), nullptr, tr("Plugin Error"), errorMessage.arg(pluginErrorMessages.join("\n")));
        }
    }

}
