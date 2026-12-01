// SPDX-FileCopyrightText: Team OpenVPI
// SPDX-License-Identifier: Apache-2.0

#include "InsertItemAddOn.h"

#include <QQmlComponent>

#include <CoreApi/runtimeinterface.h>

#include <QAKCore/actioncontext.h>

#include <coreplugin/ProjectWindowInterface.h>

namespace Core::Internal {

    InsertItemAddOn::InsertItemAddOn(QObject *parent) : WindowInterfaceAddOn(parent) {
    }

    InsertItemAddOn::~InsertItemAddOn() = default;

    void InsertItemAddOn::initialize() {
        auto windowInterface = windowHandle()->cast<ProjectWindowInterface>();
        QQmlComponent component(RuntimeInterface::qmlEngine(), "DiffScope.Core", "InsertItemAddOnActions");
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

    void InsertItemAddOn::extensionsInitialized() {
    }

    bool InsertItemAddOn::delayedInitialize() {
        return WindowInterfaceAddOn::delayedInitialize();
    }

}
