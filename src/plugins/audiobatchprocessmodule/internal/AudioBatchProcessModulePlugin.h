// SPDX-FileCopyrightText: Team OpenVPI
// SPDX-License-Identifier: LGPL-3.0-or-later

#ifndef DIFFSCOPE_AUDIOBATCHPROCESSMODULE_AUDIOBATCHPROCESSMODULEPLUGIN_H
#define DIFFSCOPE_AUDIOBATCHPROCESSMODULE_AUDIOBATCHPROCESSMODULEPLUGIN_H

#include <extensionsystem/iplugin.h>

namespace AudioBatchProcessModule::Internal {

    class AudioBatchProcessModulePlugin : public ExtensionSystem::IPlugin {
        Q_OBJECT
        Q_PLUGIN_METADATA(IID "org.OpenVPI.DiffScope.Plugin" FILE "plugin.json")
    public:
        AudioBatchProcessModulePlugin();
        ~AudioBatchProcessModulePlugin() override;

        bool initialize(const QStringList &arguments, QString *errorMessage) override;
        void extensionsInitialized() override;
        bool delayedInitialize() override;
    };

}

#endif // DIFFSCOPE_AUDIOBATCHPROCESSMODULE_AUDIOBATCHPROCESSMODULEPLUGIN_H
