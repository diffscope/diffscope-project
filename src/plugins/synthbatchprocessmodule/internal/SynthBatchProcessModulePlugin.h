// SPDX-FileCopyrightText: Team OpenVPI
// SPDX-License-Identifier: LGPL-3.0-or-later

#ifndef DIFFSCOPE_SYNTHBATCHPROCESSMODULE_SYNTHBATCHPROCESSMODULEPLUGIN_H
#define DIFFSCOPE_SYNTHBATCHPROCESSMODULE_SYNTHBATCHPROCESSMODULEPLUGIN_H

#include <extensionsystem/iplugin.h>

namespace SynthBatchProcessModule::Internal {

    class SynthBatchProcessModulePlugin : public ExtensionSystem::IPlugin {
        Q_OBJECT
        Q_PLUGIN_METADATA(IID "org.OpenVPI.DiffScope.Plugin" FILE "plugin.json")
    public:
        SynthBatchProcessModulePlugin();
        ~SynthBatchProcessModulePlugin() override;

        bool initialize(const QStringList &arguments, QString *errorMessage) override;
        void extensionsInitialized() override;
        bool delayedInitialize() override;
    };

}

#endif // DIFFSCOPE_SYNTHBATCHPROCESSMODULE_SYNTHBATCHPROCESSMODULEPLUGIN_H
