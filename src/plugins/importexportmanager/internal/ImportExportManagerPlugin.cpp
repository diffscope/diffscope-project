// SPDX-FileCopyrightText: Team OpenVPI
// SPDX-License-Identifier: Apache-2.0

#include "ImportExportManagerPlugin.h"

#include <QSettings>
#include <QPointer>

#include <CoreApi/runtimeinterface.h>
#include <CoreApi/translationmanager.h>

#include <extensionsystem/pluginspec.h>

#include <QAKCore/actionregistry.h>

#include <coreplugin/CoreInterface.h>
#include <coreplugin/FileOpenDispatcher.h>
#include <coreplugin/HomeWindowInterface.h>
#include <coreplugin/ProjectWindowInterface.h>

#include <importexportmanager/ConverterCollection.h>
#include <importexportmanager/FileConverter.h>
#include <importexportmanager/internal/DspxFileExporter.h>
#include <importexportmanager/internal/DspxFileImporter.h>
#include <importexportmanager/internal/FileImportExportAddOn.h>
#include <importexportmanager/internal/ImportFileOpenHandlers.h>
#include <org.diffscope.importexportmanager_actions.qak.h>

namespace ImportExportManager::Internal {

    ImportExportManagerPlugin::ImportExportManagerPlugin() {
    }

    ImportExportManagerPlugin::~ImportExportManagerPlugin() = default;

    bool ImportExportManagerPlugin::initialize(const QStringList &arguments, QString *errorMessage) {
        Core::RuntimeInterface::translationManager()->addTranslationPath(pluginSpec()->location() + QStringLiteral("/translations"));
        Core::CoreInterface::actionRegistry()->addExtension(::importexportmanagerActionExtension());

        auto *collection = new ConverterCollection(this);
        connect(collection, &ConverterCollection::fileConverterAdded, this, &ImportExportManagerPlugin::handleFileConverterAdded);

        Core::HomeWindowInterfaceRegistry::instance()->attach<FileImportExportAddOn>();
        Core::ProjectWindowInterfaceRegistry::instance()->attach<FileImportExportAddOn>();

        return true;
    }
    void ImportExportManagerPlugin::extensionsInitialized() {
        ConverterCollection::addFileConverter(new DspxFileImporter);
        ConverterCollection::addFileConverter(new DspxFileExporter);
    }
    bool ImportExportManagerPlugin::delayedInitialize() {
        return IPlugin::delayedInitialize();
    }

    void ImportExportManagerPlugin::handleFileConverterAdded(FileConverter *converter) {
        if (!converter || converter->mode() != FileConverter::Import) {
            return;
        }
        auto *collection = ConverterCollection::instance();
        auto *dispatcher = Core::CoreInterface::fileOpenDispatcher();
        if (!collection || !dispatcher) {
            return;
        }
        auto *projectHandler = new ImportProjectFileOpenHandler(converter, collection);
        auto *tracksHandler = new ImportTracksFileOpenHandler(converter, collection);
        dispatcher->registerHandler(projectHandler);
        dispatcher->registerHandler(tracksHandler);
        QObject::connect(converter, &QObject::destroyed, collection, [projectHandler, tracksHandler] {
            delete projectHandler;
            delete tracksHandler;
        });
    }
}
