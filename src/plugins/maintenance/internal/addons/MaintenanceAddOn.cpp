// SPDX-FileCopyrightText: Team OpenVPI
// SPDX-License-Identifier: Apache-2.0

#include "MaintenanceAddOn.h"

#include <application_config.h>

#include <QApplication>
#include <QDesktopServices>
#include <QDir>
#include <QFileDialog>
#include <QLoggingCategory>
#include <QPointer>
#include <QQmlComponent>
#include <QQuickItem>
#include <QWindow>

#ifdef Q_OS_WIN
#  include <QByteArray>
#  include <QWinEventNotifier>
#  include <qt_windows.h>
#  include <shellapi.h>
#  undef MessageBox
#elif defined(Q_OS_MACOS) || defined(Q_OS_LINUX)
#  include <QProcess>
#endif

#include <CoreApi/applicationinfo.h>
#include <CoreApi/runtimeinterface.h>

#include <QAKCore/actioncontext.h>

#include <SVSCraftGui/DesktopServices.h>
#include <SVSCraftQuick/MessageBox.h>

#include <coreplugin/ActionWindowInterfaceBase.h>

#include <maintenance/internal/MaintenancePlugin.h>

namespace Maintenance {

    Q_STATIC_LOGGING_CATEGORY(lcMaintenanceAddOn, "diffscope.maintenance.maintenanceaddon")

    MaintenanceAddOn::MaintenanceAddOn(QObject *parent) : Core::WindowInterfaceAddOn(parent) {
    }

    MaintenanceAddOn::~MaintenanceAddOn() = default;

    static QPointer<QQuickWindow> m_window;
    static MaintenancePlugin *m_plugin = nullptr;

    void MaintenanceAddOn::setPlugin(MaintenancePlugin *plugin) {
        m_plugin = plugin;
    }

    void MaintenanceAddOn::initialize() {
        auto windowInterface = windowHandle()->cast<Core::ActionWindowInterfaceBase>();
        QQmlComponent component(Core::RuntimeInterface::qmlEngine(), "DiffScope.Maintenance", "MaintenanceActions");
        if (component.isError()) {
            qFatal() << component.errorString();
        }
        auto o = component.createWithInitialProperties({{"addOn", QVariant::fromValue(this)}});
        if (!o) {
            qFatal() << component.errorString();
        }
        o->setParent(this);
        o->setProperty("context", QVariant::fromValue(windowInterface->actionContext()));
    }

    void MaintenanceAddOn::extensionsInitialized() {
    }

    bool MaintenanceAddOn::delayedInitialize() {
        return WindowInterfaceAddOn::delayedInitialize();
    }

    static const QUrl ISSUE_URL("https://github.com/diffscope/diffscope-project/issues");
    static const QUrl CONTRIBUTE_URL("https://diffscope.org/contribute");
    static const QUrl COMMUNITY_URL("https://diffscope.org/community");
    static const QUrl RELEASE_LOG_URL("https://github.com/diffscope/diffscope-project/releases/tag/v" APPLICATION_SEMVER);

    void MaintenanceAddOn::reveal(RevealFlag flag) const {
        qCInfo(lcMaintenanceAddOn) << "Reveal" << flag;
        switch (flag) {
            case Config:
                SVS::DesktopServices::reveal(Core::ApplicationInfo::applicationLocation(Core::ApplicationInfo::Config));
                break;
            case Data:
                SVS::DesktopServices::reveal(Core::ApplicationInfo::applicationLocation(Core::ApplicationInfo::Data));
                break;
            case State:
                SVS::DesktopServices::reveal(Core::ApplicationInfo::applicationLocation(Core::ApplicationInfo::State));
                break;
            case Cache:
                SVS::DesktopServices::reveal(Core::ApplicationInfo::applicationLocation(Core::ApplicationInfo::Cache));
                break;
            case Logs:
                SVS::DesktopServices::reveal(Core::ApplicationInfo::applicationLocation(Core::ApplicationInfo::Logs));
                break;
            case BuiltinPlugins:
                SVS::DesktopServices::reveal(Core::ApplicationInfo::applicationLocation(Core::ApplicationInfo::BuiltinPlugins));
                break;
            case SystemPlugins:
                revealSystemPluginsDirectory();
                break;
            case UserPlugins:
                SVS::DesktopServices::reveal(Core::ApplicationInfo::applicationLocation(Core::ApplicationInfo::UserPlugins));
                break;
            case Issue:
                QDesktopServices::openUrl(ISSUE_URL);
                break;
            case Contribute:
                QDesktopServices::openUrl(CONTRIBUTE_URL);
                break;
            case Community:
                QDesktopServices::openUrl(COMMUNITY_URL);
                break;
            case ReleaseLog:
                QDesktopServices::openUrl(RELEASE_LOG_URL);
                break;
        }
    }

    void MaintenanceAddOn::revealSystemPluginsDirectory() const {
        const auto path = Core::ApplicationInfo::applicationLocation(Core::ApplicationInfo::SystemPlugins);
        if (!QDir::isAbsolutePath(path)) {
            return;
        }
        if (QDir(path).exists() || QDir().mkpath(path)) {
            SVS::DesktopServices::reveal(path);
            return;
        }

        const QPointer<QWindow> window(windowHandle()->window());
        if (SVS::MessageBox::question(
                Core::RuntimeInterface::qmlEngine(), window,
                tr("Create System Plugins Directory?"),
                tr("Try creating the system plugins directory with administrator privileges?"),
                SVS::SVSCraft::Yes | SVS::SVSCraft::No, SVS::SVSCraft::No
            ) != SVS::SVSCraft::Yes) {
            return;
        }

        [[maybe_unused]] const auto revealDirectory = [path] {
            if (QDir(path).exists()) {
                SVS::DesktopServices::reveal(path);
            }
        };

#ifdef Q_OS_WIN
        wchar_t systemDirectory[MAX_PATH];
        const auto length = ::GetSystemDirectoryW(systemDirectory, MAX_PATH);
        if (length == 0 || length >= MAX_PATH) {
            return;
        }
        const auto executable = QString::fromWCharArray(systemDirectory, length)
                                    + QStringLiteral("\\WindowsPowerShell\\v1.0\\powershell.exe");
        const auto arguments = QStringLiteral(
            "-NoProfile -NonInteractive -Command "
            "\"[void][IO.Directory]::CreateDirectory([Text.Encoding]::UTF8.GetString([Convert]::FromBase64String('%1')))\""
        ).arg(QString::fromLatin1(path.toUtf8().toBase64()));
        SHELLEXECUTEINFOW invocation{};
        invocation.cbSize = sizeof(invocation);
        invocation.fMask = SEE_MASK_NOCLOSEPROCESS | SEE_MASK_FLAG_NO_UI;
        invocation.hwnd = window ? reinterpret_cast<HWND>(window->winId()) : nullptr;
        invocation.lpVerb = L"runas";
        invocation.lpFile = reinterpret_cast<LPCWSTR>(executable.utf16());
        invocation.lpParameters = reinterpret_cast<LPCWSTR>(arguments.utf16());
        invocation.lpDirectory = systemDirectory;
        invocation.nShow = SW_HIDE;
        if (!::ShellExecuteExW(&invocation) || !invocation.hProcess) {
            return;
        }
        auto *notifier = new QWinEventNotifier(invocation.hProcess, qApp);
        connect(notifier, &QObject::destroyed, [handle = invocation.hProcess] { ::CloseHandle(handle); });
        connect(notifier, &QWinEventNotifier::activated, notifier, [notifier, revealDirectory] {
            notifier->setEnabled(false);
            notifier->deleteLater();
            revealDirectory();
        });
#elif defined(Q_OS_MACOS) || defined(Q_OS_LINUX)
        auto *process = new QProcess(qApp);
        connect(process, &QProcess::finished, process, [process, revealDirectory] {
            process->deleteLater();
            revealDirectory();
        });
        connect(process, &QProcess::errorOccurred, process, [process](QProcess::ProcessError error) {
            if (error == QProcess::FailedToStart) {
                process->deleteLater();
            }
        });
#  ifdef Q_OS_MACOS
        process->start(QStringLiteral("/usr/bin/osascript"), {
            QStringLiteral("-e"),
            QStringLiteral(
                "on run argv\n"
                "    do shell script (\"/bin/mkdir -p -- \" & quoted form of (item 1 of argv)) with administrator privileges\n"
                "end run"
            ),
            path,
        });
#  else
        process->start(QStringLiteral("/usr/bin/pkexec"), {
            QStringLiteral("--disable-internal-agent"),
            QStringLiteral("/bin/mkdir"),
            QStringLiteral("-p"),
            QStringLiteral("--"),
            path,
        });
#  endif
#endif
    }

    void MaintenanceAddOn::generateDiagnosticReport() const {
        qCInfo(lcMaintenanceAddOn) << "Generate diagnostic report";
        auto windowInterface = windowHandle()->cast<Core::ActionWindowInterfaceBase>();
        SVS::MessageBox::information(
            Core::RuntimeInterface::qmlEngine(),
            windowInterface->window(),
            tr("Disclaimer"),
            tr(
                "<p>The diagnostic report may contain <b>sensitive information</b> (e.g., usernames, hostnames, network addresses, personalized configurations).</p>\n"
                "<p>If you do not wish to make such information public, please <b>do not</b> share this report on public platforms like GitHub Issues or online chat rooms.</p>\n"
                "<p>You may follow the feedback guidelines to send the report privately via email to the DiffScope development team.</p>\n"
                "<p>Please note that the DiffScope development team <b>does not guarantee</b> that the report will not be disclosed to third parties. It is your decision whether to send the report.</p>\n"
            )
        );
        auto reportId = QUuid::createUuid().toString(QUuid::WithoutBraces);
        auto path = QFileDialog::getSaveFileName(windowInterface->invisibleCentralWidget(), tr("Save Diagnostic Report"), reportId + ".json", "*.json");
        if (path.isEmpty()) {
            return;
        }
        QFile file(path);
        if (!file.open(QIODevice::WriteOnly)) {
            qCWarning(lcMaintenanceAddOn) << "Failed to open the file for writing:" << path;
            SVS::MessageBox::warning(
                Core::RuntimeInterface::qmlEngine(),
                windowInterface->window(),
                tr("Error"),
                tr("Failed to open the file for writing:\n\n%1").arg(path)
            );
            return;
        }
        QJsonObject report;
        report.insert("$id", reportId);
        auto objects = Core::RuntimeInterface::instance()->getObjects("org.diffscope.maintenance.diagnosisproviders");
        for (auto object : objects) {
            auto key = object->objectName();
            QJsonValue value;
            if (!QMetaObject::invokeMethod(object, "generate", Q_RETURN_ARG(QJsonValue, value))) {
                qCWarning(lcMaintenanceAddOn) << "Failed to invoke `QJsonValue generate()` on" << object;
                continue;
            }
            report.insert(key, value);
        }
        file.write(QJsonDocument(report).toJson());
        QQmlComponent textFieldComponent(Core::RuntimeInterface::qmlEngine(), "SVSCraft.UIComponents", "TextField");
        if (textFieldComponent.isError()) {
            qFatal() << textFieldComponent.errorString();
        }
        std::unique_ptr<QObject> textField(textFieldComponent.createWithInitialProperties({
            {"readOnly", true},
            {"text", reportId},
        }));
        if (!textField) {
            qFatal() << textFieldComponent.errorString();
        }
        QQmlComponent dialogComponent(Core::RuntimeInterface::qmlEngine(), "SVSCraft.UIComponents", "MessageBoxDialog");
        if (dialogComponent.isError()) {
            qFatal() << dialogComponent.errorString();
        }
        std::unique_ptr<QObject> dialog(dialogComponent.createWithInitialProperties({
            {"text", tr("Diagnostic Report Generated")},
            {"informativeText", tr("The identifier of report is:")},
            {"icon", SVS::SVSCraft::Success},
            {"content", QVariant::fromValue(textField.get())},
            {"transientParent", QVariant::fromValue(windowInterface->window())},
        }));
        if (!dialog) {
            qFatal() << dialogComponent.errorString();
        }
        SVS::MessageBox::customExec(dialog.get());
    }

}
