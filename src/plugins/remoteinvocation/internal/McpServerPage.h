// SPDX-FileCopyrightText: Team OpenVPI
// SPDX-License-Identifier: GPL-3.0-only

#ifndef DIFFSCOPE_REMOTEINVOCATION_MCPSERVERPAGE_H
#define DIFFSCOPE_REMOTEINVOCATION_MCPSERVERPAGE_H

#include <CoreApi/isettingpage.h>

namespace RemoteInvocation::Internal {

    class McpServer;

    class McpServerPage : public Core::ISettingPage {
        Q_OBJECT
    public:
        explicit McpServerPage(McpServer *server, QObject *parent = nullptr);
        ~McpServerPage() override;

        Q_INVOKABLE QString promptText(int port) const;

        bool matches(const QString &word) override;
        QObject *widget() override;
        void beginSetting() override;
        bool accept() override;
        void endSetting() override;

    private:
        McpServer *m_server{};
        QObject *m_widget{};
    };

}

#endif // DIFFSCOPE_REMOTEINVOCATION_MCPSERVERPAGE_H
