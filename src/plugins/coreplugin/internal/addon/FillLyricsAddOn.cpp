// SPDX-FileCopyrightText: Team OpenVPI
// SPDX-License-Identifier: Apache-2.0

#include "FillLyricsAddOn.h"

#include <QQmlComponent>

#include <CoreApi/runtimeinterface.h>

#include <QAKCore/actioncontext.h>

#include <coreplugin/ProjectWindowInterface.h>

namespace Core::Internal {

    FillLyricsAddOn::FillLyricsAddOn(QObject *parent) : WindowInterfaceAddOn(parent) {
    }

    FillLyricsAddOn::~FillLyricsAddOn() = default;

    void FillLyricsAddOn::initialize() {
        auto windowInterface = windowHandle()->cast<ProjectWindowInterface>();
        QQmlComponent component(RuntimeInterface::qmlEngine(), "DiffScope.Core", "FillLyricsAddOnActions");
        if (component.isError()) {
            qFatal() << component.errorString();
        }
        auto actions = component.createWithInitialProperties({
            {"windowHandle", QVariant::fromValue(windowInterface)},
        });
        if (!actions) {
            qFatal() << component.errorString();
        }
        actions->setParent(this);
        actions->setProperty("context", QVariant::fromValue(windowInterface->actionContext()));
    }
    void FillLyricsAddOn::extensionsInitialized() {
    }

}
