// SPDX-FileCopyrightText: Team OpenVPI
// SPDX-License-Identifier: LGPL-3.0-or-later

#include "PackageManagerAddOn.h"

#include <QQmlComponent>

#include <CoreApi/runtimeinterface.h>

#include <QAKCore/actioncontext.h>

#include <coreplugin/ActionWindowInterfaceBase.h>

#include <synth/internal/PackageManagerController.h>

namespace Synth::Internal {

    PackageManagerAddOn::PackageManagerAddOn(QObject *parent) : Core::WindowInterfaceAddOn(parent) {
    }

    PackageManagerAddOn::~PackageManagerAddOn() = default;

    void PackageManagerAddOn::openPackageManager() {
        Core::RuntimeInterface::instance()->getFirstObject<PackageManagerController>()->openPackageManager(windowHandle()->window());
    }

    void PackageManagerAddOn::initialize() {
        auto windowInterface = windowHandle()->cast<Core::ActionWindowInterfaceBase>();
        QQmlComponent component(Core::RuntimeInterface::qmlEngine(), "DiffScope.Synth", "PackageManagerActions");
        if (component.isError()) {
            qFatal() << component.errorString();
        }
        auto object = component.createWithInitialProperties({{"addOn", QVariant::fromValue(this)}});
        if (!object) {
            qFatal() << component.errorString();
        }
        object->setParent(this);
        object->setProperty("context", QVariant::fromValue(windowInterface->actionContext()));
    }

    void PackageManagerAddOn::extensionsInitialized() {
    }

    bool PackageManagerAddOn::delayedInitialize() {
        return WindowInterfaceAddOn::delayedInitialize();
    }

}
