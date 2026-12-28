// SPDX-FileCopyrightText: Team OpenVPI
// SPDX-License-Identifier: Apache-2.0

#include "HistoryAddOn.h"

#include <QQmlComponent>
#include <QQmlEngine>
#include <QVariant>

#include <CoreApi/runtimeinterface.h>

#include <QAKCore/actioncontext.h>
#include <QAKQuick/quickpresentation.h>

#include <coreplugin/ProjectWindowInterface.h>

namespace Core::Internal {
    HistoryAddOn::HistoryAddOn(QObject *parent) : WindowInterfaceAddOn(parent) {
    }

    HistoryAddOn::~HistoryAddOn() = default;

    void HistoryAddOn::initialize() {
        auto *window = windowHandle()->cast<ProjectWindowInterface>();
        QQmlComponent component(RuntimeInterface::qmlEngine(), "DiffScope.Core", "HistoryPanel", this);
        if (component.isError())
            qFatal() << component.errorString();
        auto *object = component.createWithInitialProperties({{"addOn", QVariant::fromValue(this)}});
        if (!object)
            qFatal() << component.errorString();
        object->setParent(this);
        QAK::registerQuickComponent(window->actionContext(), "org.diffscope.core.panel.history", object->property("panelComponent").value<QQmlComponent *>(), this);
    }

    void HistoryAddOn::extensionsInitialized() {
    }
}

#include "moc_HistoryAddOn.cpp"
