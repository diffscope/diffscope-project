// SPDX-FileCopyrightText: Team OpenVPI
// SPDX-License-Identifier: LGPL-3.0-or-later

#ifndef DIFFSCOPE_EDITORBATCHPROCESSMODULE_EDITORBATCHPROCESSMODULEPLUGIN_H
#define DIFFSCOPE_EDITORBATCHPROCESSMODULE_EDITORBATCHPROCESSMODULEPLUGIN_H

#include <extensionsystem/iplugin.h>

namespace EditorBatchProcessModule::Internal {

    class EditorBatchProcessModulePlugin : public ExtensionSystem::IPlugin {
        Q_OBJECT
        Q_PLUGIN_METADATA(IID "org.OpenVPI.DiffScope.Plugin" FILE "plugin.json")
    public:
        EditorBatchProcessModulePlugin();
        ~EditorBatchProcessModulePlugin() override;

        bool initialize(const QStringList &arguments, QString *errorMessage) override;
        void extensionsInitialized() override;
        bool delayedInitialize() override;
    };

}

#endif // DIFFSCOPE_EDITORBATCHPROCESSMODULE_EDITORBATCHPROCESSMODULEPLUGIN_H
