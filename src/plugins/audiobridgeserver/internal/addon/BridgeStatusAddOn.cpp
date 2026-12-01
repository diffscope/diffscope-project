// SPDX-FileCopyrightText: Team OpenVPI
// SPDX-License-Identifier: LGPL-3.0-or-later

#include "BridgeStatusAddOn.h"

#include <QMetaObject>
#include <QQmlComponent>
#include <QVariant>

#include <CoreApi/runtimeinterface.h>

#include <QAKCore/actioncontext.h>

#include <coreplugin/ProjectWindowInterface.h>

namespace AudioBridge::Internal {

    BridgeStatusAddOn::BridgeStatusAddOn(QObject *parent) : WindowInterfaceAddOn(parent) {
    }

    BridgeStatusAddOn::~BridgeStatusAddOn() = default;

    void BridgeStatusAddOn::initialize() {
        auto *projectWindow = windowHandle()->cast<Core::ProjectWindowInterface>();
        QQmlComponent component(Core::RuntimeInterface::qmlEngine(), "DiffScope.AudioBridgeServer", "BridgeStatusAddOnActions");
        if (component.isError()) {
            qFatal() << component.errorString();
        }
        auto *actions = component.createWithInitialProperties({{QStringLiteral("addOn"), QVariant::fromValue(this)}});
        if (!actions) {
            qFatal() << component.errorString();
        }
        actions->setParent(this);
        actions->setProperty("context", QVariant::fromValue(projectWindow->actionContext()));
    }

    void BridgeStatusAddOn::extensionsInitialized() {
    }

}
