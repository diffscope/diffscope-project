// SPDX-FileCopyrightText: Team OpenVPI
// SPDX-License-Identifier: LGPL-3.0-or-later

#include "MixerAddOn.h"

#include <QQmlComponent>
#include <QVariant>
#include <QtGlobal>

#include <CoreApi/runtimeinterface.h>

#include <QAKCore/actioncontext.h>
#include <QAKQuick/quickpresentation.h>

#include <coreplugin/ProjectWindowInterface.h>

#include <visualeditor/MixerPanelInterface.h>
#include <visualeditor/ProjectEditorInterface.h>

namespace VisualEditor::Internal {

    MixerAddOn::MixerAddOn(QObject *parent) : WindowInterfaceAddOn(parent) {
    }

    MixerAddOn::~MixerAddOn() = default;

    void MixerAddOn::initialize() {
        auto windowInterface = windowHandle()->cast<Core::ProjectWindowInterface>();
        new MixerPanelInterface(this, windowInterface);

        {
            QQmlComponent component(Core::RuntimeInterface::qmlEngine(), "DiffScope.VisualEditor", "MixerAddOnActions");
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

        {
            QQmlComponent component(Core::RuntimeInterface::qmlEngine(), "DiffScope.VisualEditor", "MixerPanel", this);
            if (component.isError()) {
                qFatal() << component.errorString();
            }
            auto o = component.createWithInitialProperties({
                {"addOn", QVariant::fromValue(this)},
                {"projectEditorInterface", QVariant::fromValue(ProjectEditorInterface::of(windowInterface))},
            });
            if (!o) {
                qFatal() << component.errorString();
            }
            o->setParent(this);
            QAK::registerQuickComponent(windowInterface->actionContext(), QStringLiteral("org.diffscope.visualeditor.panel.mixer"),
                                        o->property("mixerPanelComponent").value<QQmlComponent *>(), this);
        }
    }

    void MixerAddOn::extensionsInitialized() {
    }

    bool MixerAddOn::delayedInitialize() {
        return WindowInterfaceAddOn::delayedInitialize();
    }

    MixerPanelInterface *MixerAddOn::mixerPanelInterface() const {
        return MixerPanelInterface::of(windowHandle()->cast<Core::ProjectWindowInterface>());
    }

}

#include "moc_MixerAddOn.cpp"
