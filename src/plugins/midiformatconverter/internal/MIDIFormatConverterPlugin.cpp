// SPDX-FileCopyrightText: Team OpenVPI
// SPDX-License-Identifier: Apache-2.0

#include "MIDIFormatConverterPlugin.h"

#include <CoreApi/runtimeinterface.h>
#include <CoreApi/settingcatalog.h>
#include <CoreApi/translationmanager.h>

#include <extensionsystem/pluginspec.h>

#include <QAKCore/actionregistry.h>

#include <coreplugin/CoreInterface.h>
#include <coreplugin/ProjectWindowInterface.h>
#include <importexportmanager/ConverterCollection.h>
#include <midiformatconverter/internal/DragMIDIAddOn.h>
#include <midiformatconverter/internal/DragMIDIPage.h>
#include <midiformatconverter/internal/MIDIFileExporter.h>
#include <midiformatconverter/internal/MIDIFileImporter.h>
#include <org.diffscope.midiformatconverter_actions.qak.h>

namespace MIDIFormatConverter::Internal {

    MIDIFormatConverterPlugin::MIDIFormatConverterPlugin() {
    }

    MIDIFormatConverterPlugin::~MIDIFormatConverterPlugin() = default;

    bool MIDIFormatConverterPlugin::initialize(const QStringList &arguments, QString *errorMessage) {
        Core::RuntimeInterface::translationManager()->addTranslationPath(pluginSpec()->location() + QStringLiteral("/translations"));
        Core::CoreInterface::actionRegistry()->addExtension(::midiformatconverterActionExtension());
        Core::ProjectWindowInterfaceRegistry::instance()->attach<DragMIDIAddOn>();
        ImportExportManager::ConverterCollection::addFileConverter(new MIDIFileImporter);
        ImportExportManager::ConverterCollection::addFileConverter(new MIDIFileExporter);
        return true;
    }

    void MIDIFormatConverterPlugin::extensionsInitialized() {
        Core::CoreInterface::settingCatalog()->addPage(new DragMIDIPage);
    }

    bool MIDIFormatConverterPlugin::delayedInitialize() {
        return IPlugin::delayedInitialize();
    }

}
