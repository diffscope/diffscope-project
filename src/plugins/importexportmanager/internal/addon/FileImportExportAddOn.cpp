// SPDX-FileCopyrightText: Team OpenVPI
// SPDX-License-Identifier: Apache-2.0

#include "FileImportExportAddOn.h"

#include <algorithm>
#include <ranges>

#include <QDir>
#include <QFileDialog>
#include <QFileInfo>
#include <QLoggingCategory>
#include <QPointer>
#include <QQmlComponent>
#include <QSettings>
#include <QStandardPaths>
#include <QWindow>

#include <CoreApi/filelocker.h>
#include <CoreApi/runtimeinterface.h>

#include <QAKCore/actioncontext.h>
#include <QAKQuick/quickpresentation.h>

#include <opendspx/model.h>

#include <dspxmodelORM/Model.h>
#include <dspxproject/Document.h>
#include <dspxproject/ProjectDocumentContext.h>

#include <coreplugin/HomeWindowInterface.h>
#include <coreplugin/ProjectWindowInterface.h>

#include <importexportmanager/ConverterCollection.h>
#include <importexportmanager/FileConverter.h>
#include <importexportmanager/internal/FileImportFlow.h>

namespace ImportExportManager::Internal {

    Q_STATIC_LOGGING_CATEGORY(lcFileImportExportAddOn, "diffscope.importexportmanager.fileimportexportaddOn")

    FileImportExportAddOn::FileImportExportAddOn(QObject *parent) : WindowInterfaceAddOn(parent) {
    }

    FileImportExportAddOn::~FileImportExportAddOn() = default;

    void FileImportExportAddOn::initialize() {
        auto windowInterface = windowHandle()->cast<Core::ActionWindowInterfaceBase>();
        {
            QQmlComponent component(Core::RuntimeInterface::qmlEngine(), "DiffScope.ImportExportManager", "ImportActions");
            if (component.isError()) {
                qFatal() << component.errorString();
            }
            auto o = component.createWithInitialProperties({
                {"addOn", QVariant::fromValue(this)},
            });
            if (!o) {
                qFatal() << component.errorString();
            }
            o->setParent(this);
            o->setProperty("context", QVariant::fromValue(windowInterface->actionContext()));
        }
        {
            QQmlComponent component(Core::RuntimeInterface::qmlEngine(), "DiffScope.ImportExportManager", "ImportPanel", this);
            if (component.isError()) {
                qFatal() << component.errorString();
            }
            auto o = component.createWithInitialProperties({
                {"addOn", QVariant::fromValue(this)},
            }, component.creationContext());
            if (!o) {
                qFatal() << component.errorString();
            }
            o->setParent(this);
            QAK::registerQuickComponent(windowInterface->actionContext(), QStringLiteral("org.diffscope.importexportmanager.panel.import"),
                                    o->property("importPanelComponent").value<QQmlComponent *>(), this);
        }
        if (qobject_cast<Core::ProjectWindowInterface *>(windowInterface)) {
            QQmlComponent component(Core::RuntimeInterface::qmlEngine(), "DiffScope.ImportExportManager", "ProjectImportExportActions");
            if (component.isError()) {
                qFatal() << component.errorString();
            }
            auto o = component.createWithInitialProperties({
                {"addOn", QVariant::fromValue(this)},
            });
            if (!o) {
                qFatal() << component.errorString();
            }
            o->setParent(this);
            o->setProperty("context", QVariant::fromValue(windowInterface->actionContext()));
        }
    }

    void FileImportExportAddOn::extensionsInitialized() {
    }

    bool FileImportExportAddOn::delayedInitialize() {
        return WindowInterfaceAddOn::delayedInitialize();
    }

    QList<FileConverter *> FileImportExportAddOn::importConverters(const QString &path) {
        auto converters = ConverterCollection::fileConverters();

        auto filtered = converters | std::views::filter([&](const FileConverter *converter) {
            if (converter->mode() != FileConverter::Import) {
                return false;
            }

            if (path.isEmpty()) {
                return true;
            }

            const auto filters = converter->heuristicFilters();
            return !filters.isEmpty() && QDir::match(filters, QFileInfo(path).fileName());
        });

        QList imports(filtered.begin(), filtered.end());

        if (!path.isEmpty()) {
            std::ranges::stable_sort(imports, [](const FileConverter *a, const FileConverter *b) {
                return a->heuristicPriority() < b->heuristicPriority();
            });
        }

        return imports;
    }

    QList<FileConverter *> FileImportExportAddOn::exportConverters() {
        auto converters = ConverterCollection::fileConverters();
        auto filtered = converters | std::views::filter([&](const FileConverter *converter) {
            return converter->mode() == FileConverter::Export;
        });
        return QList(filtered.begin(), filtered.end());
    }

    void FileImportExportAddOn::execImport(FileConverter *converter) const {
        if (!converter) {
            return;
        }
        qCInfo(lcFileImportExportAddOn) << "Exec import" << converter << converter->name();
        if (!converter->runPreExecCheck()) {
            qCInfo(lcFileImportExportAddOn) << "Import pre-exec check failed";
            return;
        }
        const QPointer<Core::WindowInterface> origin(windowHandle());
        const auto path = chooseImportPath(converter);
        if (path.isEmpty() || !origin) {
            return;
        }
        FileImportFlow::importAsNewProject(converter, path, origin->window(), origin.data());
    }

    void FileImportExportAddOn::execImportTracks(FileConverter *converter) const {
        if (!converter) {
            return;
        }
        const QPointer<Core::ProjectWindowInterface> projectWindow(qobject_cast<Core::ProjectWindowInterface *>(windowHandle()));
        if (!projectWindow) {
            return;
        }
        qCInfo(lcFileImportExportAddOn) << "Exec import tracks" << converter << converter->name();
        if (!converter->runPreExecCheck()) {
            qCInfo(lcFileImportExportAddOn) << "Import pre-exec check failed";
            return;
        }
        const auto path = chooseImportPath(converter);
        if (path.isEmpty() || !projectWindow) {
            return;
        }
        FileImportFlow::importTracks(converter, path, projectWindow.data());
    }

    QString FileImportExportAddOn::chooseImportPath(FileConverter *converter) const {
        auto state = Core::RuntimeInterface::state();
        state->beginGroup(QStringLiteral("org.diffscope.importexportmanager.fileDialog"));
        auto defaultDir = state->value(QStringLiteral("defaultImportExportDir"), QStandardPaths::writableLocation(QStandardPaths::DocumentsLocation)).toString();
        state->endGroup();
        const auto path = QFileDialog::getOpenFileName(nullptr, tr("Import File"), defaultDir, converter->fileDialogFilters().join(";;"));
        if (path.isEmpty()) {
            qCInfo(lcFileImportExportAddOn) << "Import canceled: file not selected";
            return {};
        }
        state->beginGroup(QStringLiteral("org.diffscope.importexportmanager.fileDialog"));
        state->setValue(QStringLiteral("defaultImportExportDir"), QFileInfo(path).absolutePath());
        state->endGroup();
        return path;
    }

    void FileImportExportAddOn::execExport(FileConverter *converter) const {
        qCInfo(lcFileImportExportAddOn) << "Exec export" << converter << converter->name() << "from window" << windowHandle();
        if (!converter->runPreExecCheck()) {
            qCInfo(lcFileImportExportAddOn) << "Export pre-exec check failed";
            return;
        }
        Q_ASSERT(qobject_cast<Core::ProjectWindowInterface *>(windowHandle()));
        auto projectDocumentContext = windowHandle()->cast<Core::ProjectWindowInterface>()->projectDocumentContext();
        auto model = projectDocumentContext->document()->model()->toOpenDSPX();
        auto state = Core::RuntimeInterface::state();
        state->beginGroup(QStringLiteral("org.diffscope.importexportmanager.fileDialog"));
        auto defaultDir = state->value(QStringLiteral("defaultImportExportDir"), QStandardPaths::writableLocation(QStandardPaths::DocumentsLocation)).toString();
        state->endGroup();
        auto fileLocker = projectDocumentContext->fileLocker();
        auto defaultFileName = fileLocker ? fileLocker->path() : QString();
        if (defaultFileName.isEmpty()) {
            defaultFileName = projectDocumentContext->defaultDocumentName();
        }
        auto defaultPath = QDir(defaultDir).filePath(QFileInfo(defaultFileName).baseName());
        auto path = QFileDialog::getSaveFileName(nullptr, tr("Export File"), defaultPath, converter->fileDialogFilters().join(";;"));
        if (path.isEmpty()) {
            qCInfo(lcFileImportExportAddOn) << "Export canceled: file not selected";
            return;
        }
        state->beginGroup(QStringLiteral("org.diffscope.importexportmanager.fileDialog"));
        state->setValue(QStringLiteral("defaultImportExportDir"), QFileInfo(path).absolutePath());
        state->endGroup();
        if (!converter->execExport(path, model, windowHandle()->window())) {
            qCInfo(lcFileImportExportAddOn) << "Export failed or canceled";
            return;
        }
    }

    bool FileImportExportAddOn::isHomeWindow() const {
        return static_cast<bool>(qobject_cast<Core::HomeWindowInterface *>(windowHandle()));
    }

}

#include "moc_FileImportExportAddOn.cpp"
