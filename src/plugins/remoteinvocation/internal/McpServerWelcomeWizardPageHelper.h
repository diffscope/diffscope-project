// SPDX-FileCopyrightText: Team OpenVPI
// SPDX-License-Identifier: GPL-3.0-only

#ifndef DIFFSCOPE_REMOTEINVOCATION_MCPSERVERWELCOMEWIZARDPAGEHELPER_H
#define DIFFSCOPE_REMOTEINVOCATION_MCPSERVERWELCOMEWIZARDPAGEHELPER_H

#include <qqmlintegration.h>

#include <QObject>
#include <QString>

namespace RemoteInvocation::Internal {

    class McpServer;

    class McpServerWelcomeWizardPageHelper : public QObject {
        Q_OBJECT
        QML_ELEMENT
        Q_PROPERTY(bool enabled READ enabled WRITE setEnabled NOTIFY configurationChanged)
        Q_PROPERTY(QString promptText READ promptText NOTIFY configurationChanged)
    public:
        explicit McpServerWelcomeWizardPageHelper(QObject *parent = nullptr);
        ~McpServerWelcomeWizardPageHelper() override;

        bool enabled() const;
        void setEnabled(bool enabled);
        QString promptText() const;

    Q_SIGNALS:
        void configurationChanged();

    private:
        McpServer *m_server{};
    };

}

#endif // DIFFSCOPE_REMOTEINVOCATION_MCPSERVERWELCOMEWIZARDPAGEHELPER_H
