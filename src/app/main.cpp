// SPDX-FileCopyrightText: Team OpenVPI
// SPDX-License-Identifier: Apache-2.0

#include <cstdlib>

#include <QtCore/QDebug>
#include <QtCore/QDir>
#include <QtCore/QLocale>
#include <QtCore/QProcess>
#include <QtCore/QSettings>
#include <QtCore/QLoggingCategory>
#include <QtCore/QRegularExpression>
#include <QtCore/QTranslator>
#include <QtGui/QFont>
#include <QtGui/QFontDatabase>
#include <QtGui/QWindow>
#include <QtNetwork/QNetworkProxyFactory>
#include <QtWidgets/QApplication>
#include <QtWidgets/QAbstractButton>
#include <QtWidgets/QMessageBox>
#include <QtWidgets/QStyleFactory>
#include <QtQml/QQmlEngine>
#include <QtQml/QQmlComponent>
#include <QtQuickControls2/QQuickStyle>

#include <CkLoader/loaderspec.h>
#include <CoreApi/applicationinfo.h>
#include <CoreApi/runtimeinterface.h>
#include <CoreApi/logger.h>
#include <CoreApi/translationmanager.h>

#include <extensionsystem/pluginmanager.h>
#include <extensionsystem/pluginspec.h>

#include <qjsonsettings.h>

#include <SVSCraftFluentSystemIcons/FluentSystemIconsImageProvider.h>

#include <loadapi/initroutine.h>

#include <application_config.h>
#include <application_buildinfo.h>

#include <extensionsystem/pluginspec.h>

#ifdef APPLICATION_ENABLE_BREAKPAD
#  include <QBreakpadHandler.h>
#endif

using namespace Core;

static QSettings::Format getJsonSettingsFormat() {
    static auto format = QJsonSettings::registerFormat();
    return format;
}

static void createApplicationDirectories() {
    constexpr ApplicationInfo::ApplicationLocation locations[] = {
        ApplicationInfo::Config,
        ApplicationInfo::Data,
        ApplicationInfo::State,
        ApplicationInfo::Cache,
        ApplicationInfo::Logs,
        ApplicationInfo::UserPlugins,
        ApplicationInfo::SystemPlugins,
    };
    for (const auto location : locations) {
        const auto path = ApplicationInfo::applicationLocation(location);
        if (QDir::isAbsolutePath(path)) {
            QDir().mkpath(path);
        }
    }
}

static QQmlEngine *engine{};
static QTranslator *applicationTranslator{};

static void installApplicationTranslator() {
    const auto translationsDir = ApplicationInfo::applicationLocation(ApplicationInfo::BuiltinResources) +
                                 QStringLiteral("/translations");
    auto *translator = new QTranslator(qApp);
    if (!translator->load(QLocale::system(), QStringLiteral("DiffScope"), QStringLiteral("_"),
                          translationsDir)) {
        delete translator;
        return;
    }
    QCoreApplication::installTranslator(translator);
    applicationTranslator = translator;
}

static void loadBundledFonts() {
    const auto fontId = QFontDatabase::addApplicationFont(
        QStringLiteral(":/diffscope/fonts/Rubik-VariableFont_wght.ttf"));
    if (fontId < 0) {
        qWarning() << "Failed to load the bundled Rubik font";
        return;
    }
    const auto families = QFontDatabase::applicationFontFamilies(fontId);
    if (!families.isEmpty() && !families.contains(QStringLiteral("Rubik"))) {
        QFont::insertSubstitution(QStringLiteral("Rubik"), families.constFirst());
    }
}

static constexpr char kNoWarningLastInitialization[] = "--no-warning-last-initialization";
static constexpr char kShowScriptWatchdogDialog[] = "--show-script-watchdog-dialog";

class MyLoaderSpec : public Loader::LoaderSpec {
public:
    MyLoaderSpec() {
        userSettingsPath = ApplicationInfo::applicationLocation(ApplicationInfo::Config);
        userStatePath = ApplicationInfo::applicationLocation(ApplicationInfo::State);
        systemSettingsPath =
            ApplicationInfo::applicationLocation(ApplicationInfo::BuiltinResources);
        Logger::setLogsLocation(QDir(ApplicationInfo::applicationLocation(ApplicationInfo::Logs)).filePath(QStringLiteral("diffscope")));
        QSettings::setPath(QSettings::IniFormat, QSettings::UserScope, userSettingsPath);
        QSettings::setPath(QSettings::IniFormat, QSettings::SystemScope, systemSettingsPath);

        single = true;
        allowRoot = false;
        pluginIID = QStringLiteral(APPLICATION_PLUGIN_IID);
        splashConfigPath = ApplicationInfo::applicationLocation(ApplicationInfo::BuiltinResources) +
                           QStringLiteral("/config.json");
        pluginPaths << ApplicationInfo::applicationLocation(ApplicationInfo::BuiltinPlugins) << ApplicationInfo::applicationLocation(ApplicationInfo::SystemPlugins) << ApplicationInfo::applicationLocation(ApplicationInfo::UserPlugins);
        coreName = QStringLiteral("org.diffscope.core");
        extraArguments << Argument{
            {kNoWarningLastInitialization},
            {},
            QStringLiteral("Suppress warning about 'Last initialization was aborted abnormally'")
        };
        extraArguments << Argument{
            {kShowScriptWatchdogDialog},
            {},
            QStringLiteral("For internal use only")
        };
    }

    QSettings *createExtensionSystemSettings(QSettings::Scope scope) override {
        const QString &dir = scope == QSettings::UserScope ? userSettingsPath : systemSettingsPath;
        return new QSettings(QStringLiteral("%1/%2.extensionsystem.ini")
                                 .arg(dir, QCoreApplication::applicationName()),
                             QSettings::IniFormat);
    }

    QSettings *createChorusKitSettings(QSettings::Scope scope) override {
        const QString &dir = scope == QSettings::UserScope ? userSettingsPath : systemSettingsPath;
        return new QSettings(
            QStringLiteral("%1/%2.plugins.json").arg(dir, QCoreApplication::applicationName()),
            getJsonSettingsFormat());
    }

    QSettings *createChorusKitState() override {
        const QString &dir = userStatePath;
        return new QSettings(
            QStringLiteral("%1/%2.plugins.json").arg(dir, QCoreApplication::applicationName()),
            getJsonSettingsFormat());
    }

    void splashWillShow(QSplashScreen *screen) override {
        Q_UNUSED(screen);
        if (!QApplication::arguments().contains(kShowScriptWatchdogDialog)) {
            return;
        }
        QMessageBox box;
        box.setIcon(QMessageBox::Question);
        box.setStandardButtons(QMessageBox::Abort | QMessageBox::Ignore);
        box.setText(QApplication::translate("Application", "The script has been running longer than expected."));
        box.setInformativeText(QApplication::translate("Application","Choose %1 to stop it now, or %2 to keep letting it run.")
                        .arg(box.button(QMessageBox::Abort)->text(), box.button(QMessageBox::Ignore)->text()));
        std::exit(box.exec() == QMessageBox::Abort ? 1 : 0);
    }

    void splashShown(QSplashScreen *screen) override {
        QMetaObject::invokeMethod(screen, "setText", QStringLiteral("appVersion"), QApplication::translate("Application", "Version %1").arg(APPLICATION_SEMVER));
        QMetaObject::invokeMethod(screen, "setText", QStringLiteral("copyright"), QApplication::translate("Application", "Copyright \u00a9 %1-%2 %3. All rights reserved.").arg(
            QLocale().toString(QDate(QStringLiteral(APPLICATION_DEV_START_YEAR).toInt(), 1, 1), "yyyy"),
            QLocale().toString(QDate(QStringLiteral(APPLICATION_BUILD_YEAR).toInt(), 1, 1), "yyyy"),
            APPLICATION_VENDOR_NAME
        ));
    }

    void beforeLoadPlugins() override {
        RuntimeInterface::setQmlEngine(engine);
        SVS::FluentSystemIconsImageProvider::addToEngine(engine);
        auto settings = RuntimeInterface::settings();
        auto state = RuntimeInterface::state();

        QLocale locale;

        settings->beginGroup(QStringLiteral("org.diffscope.core.behavior"));
        if (settings->value(QStringLiteral("useSystemLanguage"), true).toBool()) {
            locale = QLocale::system();
        } else {
            locale = QLocale(settings->value(QStringLiteral("localeName"), QLocale().name()).toString());
        }
        settings->endGroup();
        locale.setNumberOptions(QLocale::OmitGroupSeparator);
        RuntimeInterface::setTranslationManager(new TranslationManager(RuntimeInterface::instance()));
        RuntimeInterface::translationManager()->setLocale(locale);
        auto translationBaseDir =
#ifdef Q_OS_MAC
            ApplicationInfo::systemLocation(ApplicationInfo::Resources) + QStringLiteral("/share");
#else
            ApplicationInfo::systemLocation(ApplicationInfo::Resources);
#endif
        const auto qtTranslationsDir = translationBaseDir + QStringLiteral("/Qt/translations");
        for (const auto &catalog : {QStringLiteral("qtbase"), QStringLiteral("qtdeclarative")}) {
            auto translator = new QTranslator(qApp);
            if (!translator->load(locale, catalog, QStringLiteral("_"), qtTranslationsDir) ||
                !QCoreApplication::installTranslator(translator)) {
                delete translator;
            }
        }

        RuntimeInterface::translationManager()->addTranslationPath(translationBaseDir + QStringLiteral("/ChorusKit/translations"));
        RuntimeInterface::translationManager()->addTranslationPath(translationBaseDir + QStringLiteral("/svscraft/translations"));
        RuntimeInterface::translationManager()->addTranslationPath(translationBaseDir + QStringLiteral("/uishell/translations"));
        RuntimeInterface::translationManager()->addTranslationPath(translationBaseDir + QStringLiteral("/appinstall/translations"));
        RuntimeInterface::translationManager()->addTranslationPath(translationBaseDir + QStringLiteral("/singercatalog/translations"));
        RuntimeInterface::translationManager()->addTranslationPath(translationBaseDir + QStringLiteral("/dspxproject/translations"));
        RuntimeInterface::translationManager()->addTranslationPath(
            ApplicationInfo::applicationLocation(ApplicationInfo::BuiltinResources) +
            QStringLiteral("/translations"));
        if (applicationTranslator) {
            QCoreApplication::removeTranslator(applicationTranslator);
            delete applicationTranslator;
            applicationTranslator = nullptr;
        }

        for (auto pluginSpec : ExtensionSystem::PluginManager::plugins()) {
            static QRegularExpression rx("^([a-z_][a-z0-9_]*)(\\.[a-z_][a-z0-9_]*)+$");
            if (!rx.match(pluginSpec->name()).hasMatch()) {
                qFatal() << "Refused to load due to an invalid plugin name:" << pluginSpec->name() << "Plugin name should match" << rx.pattern();
            }
        }

        bool lastInitializationWarningSuppressed = QApplication::arguments().contains(kNoWarningLastInitialization);
        state->beginGroup(QStringLiteral("org.diffscope.core.startup"));
        if (state->value(QStringLiteral("lastInitializationAbortedFlag")).toBool() && !lastInitializationWarningSuppressed) {
            qInfo() << "Last initialization was aborted abnormally";
            QQmlComponent component(engine, "DiffScope.UIShell", "InitializationFailureWarningDialog");
            if (component.isError()) {
                qFatal() << component.errorString();
            }
            std::unique_ptr<QObject> dialog(component.createWithInitialProperties({
                {"logsPath", Logger::logsLocation()}
            }));
            if (!dialog) {
                qFatal() << component.errorString();
            }
            auto win = qobject_cast<QWindow *>(dialog.get());
            if (!win) {
                qFatal("InitializationFailureWarningDialog in DiffScope.UIShell is not QWindow");
            }
            QEventLoop eventLoop;
            QObject::connect(dialog.get(), SIGNAL(done(QVariant)), &eventLoop, SLOT(quit()));
            win->show();
            eventLoop.exec();
        }
        state->setValue(QStringLiteral("lastInitializationAbortedFlag"), true);
        state->endGroup();
    }

    void afterLoadPlugins() override {
        // Do nothing
    }

    QString userSettingsPath;
    QString userStatePath;
    QString systemSettingsPath;
};

#ifdef APPLICATION_ENABLE_BREAKPAD
static void crashHandler() {
    // TODO: execute another process to report the crash

#  ifdef Q_OS_WINDOWS
    ApplicationInfo::messageBox(
        nullptr, ApplicationInfo::Critical, QStringLiteral(APPLICATION_NAME),
        QStringLiteral(
            "This application will exit immediately because an unrecoverable error has occurred."));
#  endif
}
#endif

int main(int argc, char *argv[]) {
    // Make sure Qt uses the plugin path in qt.conf
    if (qEnvironmentVariableIsSet("QT_PLUGIN_PATH")) {
        qputenv("QT_PLUGIN_PATH", {});
    }

    // Frameless window requires it
    QGuiApplication::setAttribute(Qt::AA_DontCreateNativeWidgetSiblings);

#if defined(Q_OS_MACOS) || defined(Q_OS_LINUX)
    // Qt caches the first Linux registrar check in the native menu bar factory.
    QGuiApplication::setAttribute(Qt::AA_DontUseNativeMenuBar);
#endif

    QApplication a(argc, argv);
    a.setApplicationName(QStringLiteral(APPLICATION_NAME));
    a.setApplicationDisplayName(QStringLiteral(APPLICATION_DISPLAY_NAME));
    a.setApplicationVersion(QStringLiteral(APPLICATION_SEMVER));
    a.setOrganizationName(QStringLiteral(APPLICATION_ORG_NAME));
    a.setOrganizationDomain(QStringLiteral(APPLICATION_ORG_DOMAIN));

    loadBundledFonts();

    createApplicationDirectories();
    installApplicationTranslator();

    QQmlEngine m_engine;
    engine = &m_engine;

#ifdef APPLICATION_ENABLE_BREAKPAD
    QBreakpadHandler breakpad;
    breakpad.setDumpPath(ApplicationInfo::applicationLocation(ApplicationInfo::State) +
                         QStringLiteral("/crashes"));
    breakpad.UniqueExtraHandler = crashHandler;
#endif

    // Make sure we honor the system's proxy settings
    QNetworkProxyFactory::setUseSystemConfiguration(true);

    // Don't show plugin manager debug info
    QLoggingCategory::setFilterRules(QLatin1String("qtc.*.debug=false"));

    QQuickStyle::setStyle("SVSCraft.UIComponents");
    QQuickStyle::setFallbackStyle("Basic");
    QApplication::setStyle(QStyleFactory::create("Fusion"));

    // Check QML import
    {
        QQmlComponent component(engine, "DiffScope.UIShell", "Action");
        if (component.isError()) {
            qFatal() << component.errorString();
        }
    }

    return MyLoaderSpec().run();
}
