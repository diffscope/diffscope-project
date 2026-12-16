// SPDX-FileCopyrightText: Team OpenVPI
// SPDX-License-Identifier: Apache-2.0

#include "ProjectFileDialogs.h"
#include "ProjectFileDialogs_p.h"

#include <memory>

#include <QApplication>
#include <QDialog>
#include <QDialogButtonBox>
#include <QDir>
#include <QFileDialog>
#include <QFileInfo>
#include <QQmlComponent>
#include <QQuickWindow>
#include <QSettings>
#include <QStandardPaths>
#include <QTimer>
#include <QWindow>

#include <QtQuickTemplates2/private/qquickbutton_p.h>

#include <CoreApi/runtimeinterface.h>

#include <SVSCraftQuick/MessageBox.h>

#include <dspxproject/ProjectDocumentContext.h>
#include <coreplugin/DspxInspectorDialog.h>

namespace Core {

    ProjectFileDialogs::ProjectFileDialogs(QWindow *window) : d_ptr(new ProjectFileDialogsPrivate{.window = window}) {
    }

    ProjectFileDialogs::~ProjectFileDialogs() = default;

    QString ProjectFileDialogs::requestPath(const DspxProject::ProjectPathRequest &request) {
        Q_D(ProjectFileDialogs);
        const bool saving = request.purpose == DspxProject::ProjectPathRequest::SaveAs || request.purpose == DspxProject::ProjectPathRequest::SaveCopy;
        const auto directoryKey = saving ? QStringLiteral("defaultSaveDir") : QStringLiteral("defaultOpenDir");
        auto state = RuntimeInterface::state();
        state->beginGroup(QStringLiteral("org.diffscope.core.projectFileDialog"));
        const auto defaultDirectory = state->value(directoryKey, QStandardPaths::writableLocation(QStandardPaths::DocumentsLocation)).toString();
        state->endGroup();

        QFileDialog dialog;
        if (request.cancelOnDestroyed) {
            QObject::connect(request.cancelOnDestroyed, &QObject::destroyed, &dialog, [&dialog] {
                for (auto *child : dialog.findChildren<QDialog *>())
                    child->reject();
                dialog.reject();
            });
        }
        dialog.setNameFilters({tr("DiffScope Project Exchange Format (*.dspx)"), tr("All Files (*)")});
        dialog.setFileMode(saving ? QFileDialog::AnyFile : QFileDialog::ExistingFile);
        dialog.setAcceptMode(saving ? QFileDialog::AcceptSave : QFileDialog::AcceptOpen);
        if (saving) {
            dialog.setWindowTitle(QFileDialog::tr("Save As"));
            dialog.setDefaultSuffix(QStringLiteral("dspx"));
        }
        if (saving && !request.currentPath.isEmpty()) {
            const QFileInfo currentFile(request.currentPath);
            dialog.setDirectory(currentFile.absolutePath());
            if (request.purpose == DspxProject::ProjectPathRequest::SaveAs) {
                dialog.selectFile(currentFile.fileName());
            }
        } else {
            dialog.setDirectory(defaultDirectory);
            if (saving && !request.suggestedName.isEmpty()) {
                dialog.selectFile(request.suggestedName);
            }
        }
        if (d->window) {
            dialog.winId();
            dialog.windowHandle()->setTransientParent(d->window);
            dialog.setWindowModality(Qt::WindowModal);
        }

        if (dialog.exec() != QDialog::Accepted) {
            return {};
        }
        const auto path = dialog.selectedFiles().value(0);
        if (!path.isEmpty()) {
            state->beginGroup(QStringLiteral("org.diffscope.core.projectFileDialog"));
            state->setValue(directoryKey, QFileInfo(path).absolutePath());
            state->endGroup();
        }
        return path;
    }

    void ProjectFileDialogsPrivate::reportParseError(const QString &path) {
        QQmlComponent buttonComponent(RuntimeInterface::qmlEngine(), "SVSCraft.UIComponents", "Button");
        if (buttonComponent.isError()) {
            qFatal() << buttonComponent.errorString();
        }
        auto buttonObject = buttonComponent.create();
        if (!buttonObject) {
            qFatal() << buttonComponent.errorString();
        }
        auto button = qobject_cast<QQuickButton *>(buttonObject);
        if (!button) {
            qFatal("Button in SVSCraft.UIComponents is not QQuickButton");
        }
        button->setText(ProjectFileDialogs::tr("Open DSPX Inspector"));
        QQmlComponent component(RuntimeInterface::qmlEngine(), "SVSCraft.UIComponents", "MessageBoxDialog");
        if (component.isError()) {
            qFatal() << component.errorString();
        }
        std::unique_ptr<QObject> object(component.createWithInitialProperties(
            {{"text", ProjectFileDialogs::tr("Failed to parse file content")},
             {"informativeText", ProjectFileDialogs::tr("%1\n\nYou can check for problems in the file with DSPX Inspector.").arg(QDir::toNativeSeparators(path))},
             {"icon", SVS::SVSCraft::Critical},
             {"transientParent", QVariant::fromValue(window.data())},
             {"content", QVariant::fromValue(button)}}
        ));
        if (!object) {
            qFatal() << component.errorString();
        }
        auto mb = qobject_cast<QQuickWindow *>(object.get());
        if (!mb) {
            qFatal("MessageBoxDialog in SVSCraft.UIComponents is not QQuickWindow");
        }
        button->setParent(mb);
        QObject::connect(button, &QQuickButton::clicked, mb, [path, mb] {
            QTimer::singleShot(0, [path] {
                DspxInspectorDialog dialog;
                dialog.setPath(path);
                dialog.runCheck();
                dialog.exec();
            });
            mb->close();
        });
        SVS::MessageBox::customExec(mb);
    }

    bool ProjectFileDialogs::confirmWarning(const DspxProject::ProjectWarning &warning) {
        Q_D(ProjectFileDialogs);
        auto engine = RuntimeInterface::qmlEngine();
        switch (warning.code) {
            case DspxProject::ProjectWarning::CheckerWarning:
                if (!warning.cancelOnDestroyed)
                    return SVS::MessageBox::question(engine, d->window, warning.message, warning.detail) == SVS::SVSCraft::Yes;
                [[fallthrough]];
            case DspxProject::ProjectWarning::DirtyReplacement: {
                const bool dirty = warning.code == DspxProject::ProjectWarning::DirtyReplacement;
                QQmlComponent component(engine, "SVSCraft.UIComponents", "MessageBoxDialog");
                if (component.isError()) {
                    qFatal() << component.errorString();
                }
                std::unique_ptr<QObject> object(component.createWithInitialProperties({
                    {"text", dirty ? tr("Replace Current Project") : warning.message},
                    {"informativeText", dirty ? tr("The current project has unsaved changes. Do you want to discard them and open the selected project?") : warning.detail},
                    {"buttons", (SVS::SVSCraft::Yes | SVS::SVSCraft::Cancel).toInt()},
                    {"primaryButton", SVS::SVSCraft::Cancel},
                    {"icon", dirty ? SVS::SVSCraft::Warning : SVS::SVSCraft::Question},
                    {"transientParent", QVariant::fromValue(d->window.data())},
                }));
                if (!object) {
                    qFatal() << component.errorString();
                }
                auto *window = qobject_cast<QQuickWindow *>(object.get());
                if (!window) {
                    qFatal("MessageBoxDialog in SVSCraft.UIComponents is not QQuickWindow");
                }
                if (warning.cancelOnDestroyed)
                    QObject::connect(warning.cancelOnDestroyed, &QObject::destroyed, window, &QWindow::close);
                return SVS::MessageBox::customExec(window).toInt() == SVS::SVSCraft::Yes;
            }
            case DspxProject::ProjectWarning::OverwriteDestination:
                return SVS::MessageBox::warning(engine, d->window, tr("Replace Existing File"),
                                                tr("Saving will replace the existing file “%1”.").arg(QFileInfo(warning.path).fileName()),
                                                SVS::SVSCraft::Yes | SVS::SVSCraft::Cancel, SVS::SVSCraft::Cancel) == SVS::SVSCraft::Yes;
            case DspxProject::ProjectWarning::SaveIntegrity:
                return SVS::MessageBox::warning(
                    engine,
                    d->window,
                    tr("Potential document integrity issue"),
                    tr("The document integrity check failed while saving the file. The file can still be saved, but it may not be parsed correctly when opened again.\n\nUnder normal circumstances, this problem should not occur. It may be caused by defects in %1 or some plugins.\n\nIf you are currently using Save or overwriting an existing file, it is recommended that you cancel the current operation. Instead, use Save Copy to save the document in another file, and then inspect the file using DSPX Inspector.\n\nDo you want to continue?").arg(QApplication::applicationDisplayName()),
                    SVS::SVSCraft::Yes | SVS::SVSCraft::No
                ) == SVS::SVSCraft::Yes;
        }
        Q_UNREACHABLE();
    }

    DspxProject::ProjectLifecycleStrategy::ExternalChangeChoice ProjectFileDialogs::resolveExternalChange(const QString &path, bool fileMissing) {
        Q_D(ProjectFileDialogs);
        using Choice = DspxProject::ProjectLifecycleStrategy::ExternalChangeChoice;
        const auto title = fileMissing ? tr("Project File Missing") : tr("Project File Changed");
        const auto informativeText = (fileMissing
            ? tr("The project file “%1” has been moved or deleted on disk. Recreate it at its original location or save the current project to a different file.")
            : tr("The project file “%1” has changed on disk. Overwriting replaces the file with the current project and discards its external changes."))
            .arg(QFileInfo(path).fileName());
        QVariantList buttons{QVariantMap{{"id", static_cast<int>(Choice::SaveAs)}, {"text", tr("Save As...")}, {"role", QDialogButtonBox::ActionRole}}};
        if (fileMissing) {
            buttons.append(QVariantMap{{"id", static_cast<int>(Choice::Recreate)}, {"text", tr("Recreate File")}, {"role", QDialogButtonBox::AcceptRole}});
        } else {
            buttons.append(QVariantMap{{"id", static_cast<int>(Choice::Reload)}, {"text", tr("Reload")}, {"role", QDialogButtonBox::ActionRole}});
            buttons.append(QVariantMap{{"id", static_cast<int>(Choice::Overwrite)}, {"text", tr("Overwrite")}, {"role", QDialogButtonBox::DestructiveRole}});
        }
        buttons.append(SVS::SVSCraft::Cancel);
        QQmlComponent component(RuntimeInterface::qmlEngine(), "SVSCraft.UIComponents", "MessageBoxDialog");
        if (component.isError()) {
            qFatal() << component.errorString();
        }
        auto *object = component.createWithInitialProperties({
            {"text", title},
            {"informativeText", informativeText},
            {"buttons", buttons},
            {"primaryButton", SVS::SVSCraft::Cancel},
            {"icon", SVS::SVSCraft::Warning},
            {"textFormat", Qt::PlainText},
            {"transientParent", QVariant::fromValue(d->window.data())},
        });
        if (!object) {
            qFatal() << component.errorString();
        }
        const std::unique_ptr<QObject> dialog(object);
        auto *window = qobject_cast<QQuickWindow *>(object);
        if (!window) {
            qFatal("MessageBoxDialog in SVSCraft.UIComponents is not QQuickWindow");
        }
        const auto result = SVS::MessageBox::customExec(window);
        if (!result.isValid())
            return Choice::Cancel;
        switch (result.toInt()) {
            case static_cast<int>(Choice::SaveAs):
                return Choice::SaveAs;
            case static_cast<int>(Choice::Reload):
                return Choice::Reload;
            case static_cast<int>(Choice::Overwrite):
                return Choice::Overwrite;
            case static_cast<int>(Choice::Recreate):
                return Choice::Recreate;
            default:
                return Choice::Cancel;
        }
    }

    DspxProject::ProjectLifecycleStrategy::CloseChoice ProjectFileDialogs::confirmClose(const QString &, const QString &, bool hasExternalChange, bool fileMissing) {
        Q_D(ProjectFileDialogs);
        auto informativeText = tr("If you choose not to save, a copy of the current project file will be created to help recover your work in case of accidental incorrect operation.");
        if (hasExternalChange) {
            const auto status = fileMissing
                ? QCoreApplication::translate("Core::ProjectWindowInterface", "The project file has been moved or deleted on disk.")
                : QCoreApplication::translate("Core::ProjectWindowInterface", "The project file has changed on disk.");
            informativeText.prepend(status + QStringLiteral("\n\n"));
        }
        const auto button = SVS::MessageBox::warning(
            RuntimeInterface::qmlEngine(),
            d->window,
            tr("Do you want to save before closing?"),
            informativeText,
            SVS::SVSCraft::Yes | SVS::SVSCraft::No | SVS::SVSCraft::Cancel,
            SVS::SVSCraft::Yes
        );
        switch (button) {
            case SVS::SVSCraft::Yes:
                return DspxProject::ProjectLifecycleStrategy::CloseChoice::Save;
            case SVS::SVSCraft::No:
                return DspxProject::ProjectLifecycleStrategy::CloseChoice::Discard;
            default:
                return DspxProject::ProjectLifecycleStrategy::CloseChoice::Cancel;
        }
    }

    void ProjectFileDialogs::notifyPartialRecovery(const DspxProject::ProjectFileError &) {
        Q_D(ProjectFileDialogs);
        SVS::MessageBox::warning(
            RuntimeInterface::qmlEngine(),
            d->window,
            tr("Complete recovery failed"),
            tr("Complete recovery failed. Partial recovery will be attempted."),
            SVS::SVSCraft::Ok,
            SVS::SVSCraft::Ok
        );
    }

    void ProjectFileDialogs::reportError(const DspxProject::ProjectFileError &error) {
        Q_D(ProjectFileDialogs);
        auto engine = RuntimeInterface::qmlEngine();
        const auto path = QDir::toNativeSeparators(error.path);
        const auto details = path.isEmpty() ? error.detail : (error.detail.isEmpty() ? path : path + QStringLiteral("\n\n") + error.detail);
        switch (error.code) {
            case DspxProject::ProjectFileError::None:
            case DspxProject::ProjectFileError::Cancelled:
                return;
            case DspxProject::ProjectFileError::Read:
                SVS::MessageBox::critical(engine, d->window, tr("Failed to open file"), details);
                return;
            case DspxProject::ProjectFileError::Parse:
                d->reportParseError(error.path);
                return;
            case DspxProject::ProjectFileError::Load:
                SVS::MessageBox::critical(engine, d->window, tr("Failed to Load Project"), details);
                return;
            case DspxProject::ProjectFileError::Write:
            case DspxProject::ProjectFileError::TooLarge:
                SVS::MessageBox::critical(engine, d->window, tr("Failed to save file"), details);
                return;
            case DspxProject::ProjectFileError::Restore:
                SVS::MessageBox::critical(engine, d->window, tr("Failed to restore recovery file"), tr("Cannot restore the recovery file."));
                return;
            case DspxProject::ProjectFileError::Busy:
                SVS::MessageBox::warning(
                    engine,
                    d->window,
                    QCoreApplication::translate("Core::ProjectWindowInterface", "Operation Conflict"),
                    QCoreApplication::translate("Core::ProjectWindowInterface", "Please wait until the current operation is complete before proceeding.")
                );
                return;
            case DspxProject::ProjectFileError::InvalidState:
                SVS::MessageBox::critical(engine, d->window, tr("Failed to save file"), tr("The project cannot be saved in its current state."));
                return;
            case DspxProject::ProjectFileError::PathInUse:
                SVS::MessageBox::warning(engine, d->window, QCoreApplication::translate("Core::ProjectWindowInterface", "Operation Conflict"), details);
                return;
            case DspxProject::ProjectFileError::NeedsConfirmation:
                SVS::MessageBox::warning(engine, d->window, tr("Project File Changed"),
                                         tr("The file “%1” changed during the operation. Review the current file and try again.").arg(QFileInfo(path).fileName()));
                return;
            case DspxProject::ProjectFileError::CopyToCurrentFile:
                SVS::MessageBox::critical(engine, d->window, tr("Failed to save file"), tr("Choose a different path for the project copy."));
                return;
            case DspxProject::ProjectFileError::CheckerWarning:
                SVS::MessageBox::warning(engine, d->window, error.message, error.detail);
                return;
            case DspxProject::ProjectFileError::IntegrityWarning:
                SVS::MessageBox::warning(engine, d->window, tr("Potential document integrity issue"), details);
                return;
        }
    }

}
