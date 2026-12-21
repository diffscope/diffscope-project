// SPDX-FileCopyrightText: Team OpenVPI
// SPDX-License-Identifier: GPL-3.0-only

#ifndef DIFFSCOPE_REMOTEINVOCATION_MCPSERVERADDON_H
#define DIFFSCOPE_REMOTEINVOCATION_MCPSERVERADDON_H

#include <CoreApi/windowinterface.h>

namespace RemoteInvocation::Internal {

    class McpServerAddOn : public Core::WindowInterfaceAddOn {
        Q_OBJECT
    public:
        explicit McpServerAddOn(QObject *parent = nullptr);
        ~McpServerAddOn() override;

        void initialize() override;
        void extensionsInitialized() override;
    };

}

#endif // DIFFSCOPE_REMOTEINVOCATION_MCPSERVERADDON_H
