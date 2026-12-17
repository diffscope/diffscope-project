// SPDX-FileCopyrightText: Team OpenVPI
// SPDX-License-Identifier: Apache-2.0

#include "CoreProjectLifecycleStrategy.h"

#include <memory>

#include <QDebug>
#include <QDir>
#include <QFileInfo>
#include <QImage>
#include <QQmlComponent>
#include <QQmlEngine>
#include <QQuickWindow>
#include <QVariant>
#include <QWindow>

#include <CoreApi/applicationinfo.h>
#include <CoreApi/filelocker.h>
#include <CoreApi/recentfilecollection.h>
#include <CoreApi/runtimeinterface.h>
#include <CoreApi/windowsystem.h>

#include <SVSCraftQuick/MessageBox.h>

#include <coreplugin/CoreInterface.h>
#include <coreplugin/FileOpenDispatcher.h>
#include <coreplugin/HomeWindowInterface.h>
#include <coreplugin/ProjectFileDialogs.h>
#include <coreplugin/ProjectWindowInterface.h>
#include <coreplugin/SingerSettings.h>
#include <coreplugin/internal/BehaviorPreference.h>
#include <coreplugin/internal/ProjectStartupTimerAddOn.h>
#include <coreplugin/internal/ProjectWindowNavigatorAddOn.h>

namespace Core::Internal {

    CoreProjectLifecycleStrategy::CoreProjectLifecycleStrategy(DspxProject::IChecker *checker, DspxProject::IDocumentPersistenceHook *persistenceHook)
        : m_checker(checker), m_persistenceHook(persistenceHook) {
    }

    DspxProject::ProjectLifecycleOptions CoreProjectLifecycleStrategy::projectLifecycleOptions() const {
        const auto fileOptions = BehaviorPreference::fileOption();
        return {
            .document = {
                .untitledName = tr("Untitled"),
                .recoveryRootPath = BehaviorPreference::documentLogEnabled() ? recoveryRootPath() : QString(),
                .persistenceHook = m_persistenceHook,
            },
            .defaultTrackName = tr("Unnamed track"),
            .defaultClipName = tr("Unnamed clip"),
            .defaultClipSources = SingerSettings::defaultSinger(),
            .recoveryCopyPath = recoveryCopyPath(),
            .checker = m_checker,
#ifdef Q_OS_WIN
            .keepOpenedFileLocked = fileOptions.testFlag(BehaviorPreference::FO_LockOpenedFiles),
#endif
            .compress = fileOptions.testFlag(BehaviorPreference::FO_Compress),
        };
    }

    void CoreProjectLifecycleStrategy::projectStartupStarted() {
        ProjectStartupTimerAddOn::startTimer();
    }

    void CoreProjectLifecycleStrategy::projectStartupPaused() {
        ProjectStartupTimerAddOn::pauseTimer();
    }

    void CoreProjectLifecycleStrategy::projectStartupResumed() {
        ProjectStartupTimerAddOn::resumeTimer();
    }

    void CoreProjectLifecycleStrategy::projectStartupCancelled() {
        ProjectStartupTimerAddOn::cancelTimer();
    }

    DspxProject::ProjectDocumentContext *CoreProjectLifecycleStrategy::findOpenProject(const QString &canonicalPath) const {
        for (auto window : CoreInterface::windowSystem()->windows()) {
            auto project = qobject_cast<ProjectWindowInterface *>(window);
            if (!project || project->isEffectivelyClosed()) {
                continue;
            }
            auto context = project->projectDocumentContext();
            const auto locker = context->fileLocker();
            if (locker && DspxProject::ProjectDocumentContext::sameFilePath(locker->path(), canonicalPath)) {
                return context;
            }
        }
        return nullptr;
    }

    void CoreProjectLifecycleStrategy::activateProject(DspxProject::ProjectDocumentContext *context) {
        auto *window = ProjectWindowInterface::of(context->document());
        if (window->window()->visibility() == QWindow::Hidden)
            window->window()->show();
        ProjectWindowNavigatorAddOn::raiseWindow(window);
    }

    void CoreProjectLifecycleStrategy::presentProject(std::unique_ptr<DspxProject::ProjectDocumentContext> context) {
        ProjectStartupTimerAddOn::startTimerIfNotStarted();
        auto window = ProjectWindowInterfaceRegistry::instance()->create(context.get());
        QQmlEngine::setObjectOwnership(window, QQmlEngine::CppOwnership);
        context.release()->setParent(window);
        window->window()->setVisible(true);
        ProjectWindowNavigatorAddOn::raiseWindow(window);
        if (auto home = HomeWindowInterface::instance(); home && BehaviorPreference::startupBehavior().testFlag(BehaviorPreference::SB_CloseHomeWindowAfterOpeningProject)) {
            home->quit();
        }
    }

    void CoreProjectLifecycleStrategy::recordRecentFile(DspxProject::ProjectDocumentContext *context, bool captureThumbnail) {
        const auto path = context->fileLocker()->path();
        QImage thumbnail;
        if (auto project = ProjectWindowInterface::of(context->document()); captureThumbnail && project) {
            if (auto window = qobject_cast<QQuickWindow *>(project->window())) {
                thumbnail = window->grabWindow().scaled(400, 400, Qt::KeepAspectRatioByExpanding, Qt::SmoothTransformation);
            }
        }
        CoreInterface::recentFileCollection()->addRecentFile(path, thumbnail);
    }

    QString CoreProjectLifecycleStrategy::recoveryRootPath() {
        return QDir(ApplicationInfo::applicationLocation(ApplicationInfo::State)).filePath(QStringLiteral("recovery"));
    }

    QString CoreProjectLifecycleStrategy::recoveryCopyPath() {
        return QDir(recoveryRootPath()).filePath(QStringLiteral("latest_unsaved_project.dspx"));
    }

    void CoreProjectLifecycleStrategy::dispatchFiles(const QStringList &paths, QWindow *parent, DspxProject::ProjectDocumentContext *current) {
        CoreInterface::fileOpenDispatcher()->openFiles(paths, parent, current);
    }

    CoreProjectLifecycleStrategy::OpenDestination CoreProjectLifecycleStrategy::chooseOpenDestination(QWindow *parent) {
        using Preference = BehaviorPreference;
        switch (Preference::projectOpenBehavior()) {
            case Preference::POB_NewWindow:
                return OpenDestination::NewWindow;
            case Preference::POB_CurrentWindow:
                return OpenDestination::CurrentWindow;
            case Preference::POB_Ask:
                break;
        }

        enum { NewWindowButton = 1, CurrentWindowButton };
        QQmlComponent component(RuntimeInterface::qmlEngine(), "DiffScope.Core", "ProjectOpenDestinationDialog");
        if (component.isError()) {
            qFatal() << component.errorString();
        }
        std::unique_ptr<QObject> object(component.createWithInitialProperties({
            {"transientParent", QVariant::fromValue(parent)},
            {"newWindowButton", static_cast<int>(NewWindowButton)},
            {"currentWindowButton", static_cast<int>(CurrentWindowButton)},
        }));
        if (!object) {
            qFatal() << component.errorString();
        }
        auto *dialog = qobject_cast<QQuickWindow *>(object.get());
        if (!dialog) {
            qFatal("ProjectOpenDestinationDialog in DiffScope.Core is not QQuickWindow");
        }
        QObject::connect(parent, &QObject::destroyed, dialog, &QWindow::close);
        const auto button = SVS::MessageBox::customExec(dialog).toInt();
        if (button != NewWindowButton && button != CurrentWindowButton)
            return OpenDestination::Cancel;
        if (dialog->property("rememberChoice").toBool()) {
            Preference::setProjectOpenBehavior(button == NewWindowButton ? Preference::POB_NewWindow : Preference::POB_CurrentWindow);
            Preference::instance()->save();
        }
        return button == NewWindowButton ? OpenDestination::NewWindow : OpenDestination::CurrentWindow;
    }

    QString CoreProjectLifecycleStrategy::requestPath(const DspxProject::ProjectPathRequest &request, QWindow *parent) {
        return ProjectFileDialogs(parent).requestPath(request);
    }

    bool CoreProjectLifecycleStrategy::confirmWarning(const DspxProject::ProjectWarning &warning, QWindow *parent) {
        return ProjectFileDialogs(parent).confirmWarning(warning);
    }

    DspxProject::ProjectLifecycleStrategy::ExternalChangeChoice CoreProjectLifecycleStrategy::resolveExternalChange(const QString &path, bool fileMissing, QWindow *parent) {
        return ProjectFileDialogs(parent).resolveExternalChange(path, fileMissing);
    }

    DspxProject::ProjectLifecycleStrategy::CloseChoice CoreProjectLifecycleStrategy::confirmClose(const QString &projectName, const QString &recoveryPath, bool hasExternalChange, bool fileMissing, QWindow *parent) {
        return ProjectFileDialogs(parent).confirmClose(projectName, recoveryPath, hasExternalChange, fileMissing);
    }

    void CoreProjectLifecycleStrategy::notifyPartialRecovery(const DspxProject::ProjectFileError &error, QWindow *parent) {
        ProjectFileDialogs(parent).notifyPartialRecovery(error);
    }

    void CoreProjectLifecycleStrategy::reportError(const DspxProject::ProjectFileError &error, QWindow *parent) {
        ProjectFileDialogs(parent).reportError(error);
    }

}
