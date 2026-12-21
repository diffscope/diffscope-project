// SPDX-FileCopyrightText: Team OpenVPI
// SPDX-License-Identifier: GPL-3.0-only

#ifndef DIFFSCOPE_REMOTEINVOCATION_REMOTEINVOCATIONPLUGIN_H
#define DIFFSCOPE_REMOTEINVOCATION_REMOTEINVOCATIONPLUGIN_H

#include <extensionsystem/iplugin.h>

namespace RemoteInvocation::Internal {

    class McpServer;

    class RemoteInvocationPlugin : public ExtensionSystem::IPlugin {
        Q_OBJECT
        Q_PLUGIN_METADATA(IID "org.OpenVPI.DiffScope.Plugin" FILE "plugin.json")
    public:
        RemoteInvocationPlugin();
        ~RemoteInvocationPlugin() override;
        bool initialize(const QStringList &arguments, QString *errorMessage) override;
        void extensionsInitialized() override;
        ShutdownFlag aboutToShutdown() override;

    private:
        McpServer *m_mcpServer{};
    };

}

#endif // DIFFSCOPE_REMOTEINVOCATION_REMOTEINVOCATIONPLUGIN_H
