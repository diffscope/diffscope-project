// SPDX-FileCopyrightText: Team OpenVPI
// SPDX-License-Identifier: Apache-2.0

#include "UndoAddOn.h"

#include <QQmlComponent>

#include <CoreApi/runtimeinterface.h>

#include <QAKCore/actioncontext.h>

#include <coreplugin/ProjectWindowInterface.h>

namespace Core::Internal {

    UndoAddOn::UndoAddOn(QObject *parent) : WindowInterfaceAddOn(parent) {
    }

    UndoAddOn::~UndoAddOn() = default;

    void UndoAddOn::initialize() {
        auto windowInterface = windowHandle()->cast<ProjectWindowInterface>();
        QQmlComponent component(RuntimeInterface::qmlEngine(), "DiffScope.Core", "UndoAddOnActions");
        if (component.isError()) {
            qFatal() << component.errorString();
        }
        auto o = component.createWithInitialProperties({
            {"addOn", QVariant::fromValue(this)},
        });
        if (!o) {
            qFatal() << component.errorString();
        }
        o->setParent(this);
        o->setProperty("context", QVariant::fromValue(windowInterface->actionContext()));
    }

    void UndoAddOn::extensionsInitialized() {
    }

    bool UndoAddOn::delayedInitialize() {
        return WindowInterfaceAddOn::delayedInitialize();
    }

}
