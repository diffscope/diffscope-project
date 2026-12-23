// SPDX-FileCopyrightText: Team OpenVPI
// SPDX-License-Identifier: LGPL-3.0-or-later

#include "ProjectEditorInterface.h"

#include <QQmlComponent>

#include <CoreApi/runtimeinterface.h>

#include <QAKCore/actioncontext.h>

#include <coreplugin/ProjectWindowInterface.h>

#include <visualeditor/ArrangementPanelInterface.h>
#include <visualeditor/MixerPanelInterface.h>
#include <visualeditor/PianoRollPanelInterface.h>

namespace VisualEditor {

    ProjectEditorInterface::ProjectEditorInterface(QObject *parent) : WindowInterfaceAddOn(parent) {
    }

    ProjectEditorInterface::~ProjectEditorInterface() = default;

    ProjectEditorInterface *ProjectEditorInterface::of(const Core::ProjectWindowInterface *windowHandle) {
        auto *window = const_cast<Core::ProjectWindowInterface *>(windowHandle);
        return window ? window->getFirstObject<ProjectEditorInterface>() : nullptr;
    }

    void ProjectEditorInterface::initialize() {
        auto windowInterface = windowHandle()->cast<Core::ProjectWindowInterface>();
        windowInterface->addObject(this);
        {
            QQmlComponent component(Core::RuntimeInterface::qmlEngine(), "DiffScope.VisualEditor", "ProjectEditorActions");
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
            m_actionsObject = o;
        }
    }

    void ProjectEditorInterface::extensionsInitialized() {
        auto windowInterface = windowHandle()->cast<Core::ProjectWindowInterface>();
        m_actionsObject->setProperty("arrangementPanelInterface", QVariant::fromValue(ArrangementPanelInterface::of(windowInterface)));
        m_actionsObject->setProperty("pianoRollPanelInterface", QVariant::fromValue(PianoRollPanelInterface::of(windowInterface)));
        m_actionsObject->setProperty("mixerPanelInterface", QVariant::fromValue(MixerPanelInterface::of(windowInterface)));
    }

    bool ProjectEditorInterface::delayedInitialize() {
        return WindowInterfaceAddOn::delayedInitialize();
    }

    ArrangementPanelInterface *ProjectEditorInterface::arrangementPanelInterface() const {
        return ArrangementPanelInterface::of(windowHandle()->cast<Core::ProjectWindowInterface>());
    }

    PianoRollPanelInterface *ProjectEditorInterface::pianoRollPanelInterface() const {
        return PianoRollPanelInterface::of(windowHandle()->cast<Core::ProjectWindowInterface>());
    }

    MixerPanelInterface *ProjectEditorInterface::mixerPanelInterface() const {
        return MixerPanelInterface::of(windowHandle()->cast<Core::ProjectWindowInterface>());
    }

    ProjectEditorInterface::ActiveEditingArea ProjectEditorInterface::activeEditingArea() const {
        return m_activeEditingArea;
    }

    void ProjectEditorInterface::setActiveEditingArea(ActiveEditingArea area) {
        if (m_activeEditingArea != area) {
            m_activeEditingArea = area;
            Q_EMIT activeEditingAreaChanged();
        }
    }

    void ProjectEditorInterface::revealInArrangement(std::optional<double> tick, double tickLength, int trackIndex) {
        QMetaObject::invokeMethod(m_actionsObject, "revealInArrangement", tick.value_or(0), tickLength, tick.has_value(), trackIndex);
    }

    void ProjectEditorInterface::revealInPianoRoll(double tick, double tickLength, std::optional<double> key, double keyLength) {
        QMetaObject::invokeMethod(m_actionsObject, "revealInPianoRoll", tick, tickLength, key.value_or(0), keyLength, key.has_value());
    }

}

#include "moc_ProjectEditorInterface.cpp"
