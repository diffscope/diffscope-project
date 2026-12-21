// SPDX-FileCopyrightText: Team OpenVPI
// SPDX-License-Identifier: GPL-3.0-only

#include "McpServerAddOn.h"

#include <QQmlComponent>
#include <QVariant>

#include <CoreApi/runtimeinterface.h>

#include <QAKCore/actioncontext.h>

#include <coreplugin/ActionWindowInterfaceBase.h>
#include <remoteinvocation/internal/McpServer.h>

namespace RemoteInvocation::Internal {

    McpServerAddOn::McpServerAddOn(QObject *parent) : Core::WindowInterfaceAddOn(parent) {
    }

    McpServerAddOn::~McpServerAddOn() = default;

    void McpServerAddOn::initialize() {
        auto window = windowHandle()->cast<Core::ActionWindowInterfaceBase>();
        auto server = Core::RuntimeInterface::instance()->getFirstObject<McpServer>();
        Q_ASSERT(server);
        QQmlComponent component(Core::RuntimeInterface::qmlEngine(), QStringLiteral("DiffScope.RemoteInvocation"), QStringLiteral("McpServerActions"));
        if (component.isError()) {
            qFatal() << component.errorString();
        }
        auto actions = component.createWithInitialProperties({
            {QStringLiteral("server"), QVariant::fromValue(server)},
            {QStringLiteral("windowHandle"), QVariant::fromValue(window)},
        });
        if (!actions) {
            qFatal() << component.errorString();
        }
        actions->setParent(this);
        actions->setProperty("context", QVariant::fromValue(window->actionContext()));
    }

    void McpServerAddOn::extensionsInitialized() {
    }

}

#include "moc_McpServerAddOn.cpp"
