// SPDX-FileCopyrightText: Team OpenVPI
// SPDX-License-Identifier: LGPL-3.0-or-later

#include "AdditionalTrackAddOn.h"

#include <QQmlComponent>

#include <CoreApi/runtimeinterface.h>

#include <QAKQuick/quickpresentation.h>

#include <coreplugin/ProjectWindowInterface.h>

namespace VisualEditor::Internal {
    AdditionalTrackAddOn::AdditionalTrackAddOn(QObject *parent) : WindowInterfaceAddOn(parent) {
    }

    AdditionalTrackAddOn::~AdditionalTrackAddOn() = default;

    void AdditionalTrackAddOn::initialize() {
        auto windowInterface = windowHandle()->cast<Core::ProjectWindowInterface>();
        
        // Label Track
        {
            QQmlComponent component(Core::RuntimeInterface::qmlEngine(), "DiffScope.VisualEditor", "LabelTrack", this);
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
            QAK::registerQuickComponent(windowInterface->actionContext(), QStringLiteral("org.diffscope.visualeditor.arrangementPanel.additionalTracks.label"),
                                        o->property("labelTrackComponent").value<QQmlComponent *>(), this);
            QAK::registerQuickComponent(windowInterface->actionContext(), QStringLiteral("org.diffscope.visualeditor.pianoRollPanel.additionalTracks.label"),
                                        o->property("labelTrackComponent").value<QQmlComponent *>(), this);
        }

        // Tempo Track
        {
            QQmlComponent component(Core::RuntimeInterface::qmlEngine(), "DiffScope.VisualEditor", "TempoTrack", this);
            if (component.isError()) {
                qFatal() << component.errorString();
            }
            auto o = component.createWithInitialProperties({
                {"addOn", QVariant::fromValue(this)}
            });
            if (!o) {
                qFatal() << component.errorString();
            }
            o->setParent(this);
            QAK::registerQuickComponent(windowInterface->actionContext(), QStringLiteral("org.diffscope.visualeditor.arrangementPanel.additionalTracks.tempo"),
                                        o->property("tempoTrackComponent").value<QQmlComponent *>(), this);
            QAK::registerQuickComponent(windowInterface->actionContext(), QStringLiteral("org.diffscope.visualeditor.pianoRollPanel.additionalTracks.tempo"),
                                        o->property("tempoTrackComponent").value<QQmlComponent *>(), this);
        }

        // Key Signature Track
        {
            QQmlComponent component(Core::RuntimeInterface::qmlEngine(), "DiffScope.VisualEditor", "KeySignatureTrack", this);
            if (component.isError()) {
                qFatal() << component.errorString();
            }
            auto o = component.createWithInitialProperties({
                {"addOn", QVariant::fromValue(this)}
            });
            if (!o) {
                qFatal() << component.errorString();
            }
            o->setParent(this);
            QAK::registerQuickComponent(windowInterface->actionContext(), QStringLiteral("org.diffscope.visualeditor.arrangementPanel.additionalTracks.keySignature"),
                                        o->property("keySignatureTrackComponent").value<QQmlComponent *>(), this);
            QAK::registerQuickComponent(windowInterface->actionContext(), QStringLiteral("org.diffscope.visualeditor.pianoRollPanel.additionalTracks.keySignature"),
                                        o->property("keySignatureTrackComponent").value<QQmlComponent *>(), this);
        }

        {
            QQmlComponent component(Core::RuntimeInterface::qmlEngine(), "DiffScope.VisualEditor", "AbsoluteTimelineTrack", this);
            if (component.isError()) {
                qFatal() << component.errorString();
            }
            QObject *o = component.create();
            if (!o) {
                qFatal() << component.errorString();
            }
            o->setParent(this);
            auto trackComponent = o->property("absoluteTimelineTrackComponent").value<QQmlComponent *>();
            QAK::registerQuickComponent(windowInterface->actionContext(), QStringLiteral("org.diffscope.visualeditor.arrangementPanel.additionalTracks.absoluteTimeline"), trackComponent, this);
            QAK::registerQuickComponent(windowInterface->actionContext(), QStringLiteral("org.diffscope.visualeditor.pianoRollPanel.additionalTracks.absoluteTimeline"), trackComponent, this);
        }

        // Clip Track
        {
            QQmlComponent component(Core::RuntimeInterface::qmlEngine(), "DiffScope.VisualEditor", "ClipTrack", this);
            if (component.isError()) {
                qFatal() << component.errorString();
            }
            auto o = component.createWithInitialProperties({
                {"addOn", QVariant::fromValue(this)}
            });
            if (!o) {
                qFatal() << component.errorString();
            }
            o->setParent(this);
            QAK::registerQuickComponent(windowInterface->actionContext(), QStringLiteral("org.diffscope.visualeditor.pianoRollPanel.additionalTracks.clip"),
                                        o->property("clipTrackComponent").value<QQmlComponent *>(), this);
        }

        // Phoneme Track
        {
            QQmlComponent component(Core::RuntimeInterface::qmlEngine(), "DiffScope.VisualEditor", "PhonemeTrack", this);
            if (component.isError()) {
                qFatal() << component.errorString();
            }
            auto o = component.createWithInitialProperties({
                {"addOn", QVariant::fromValue(this)}
            });
            if (!o) {
                qFatal() << component.errorString();
            }
            o->setParent(this);
            QAK::registerQuickComponent(windowInterface->actionContext(), QStringLiteral("org.diffscope.visualeditor.pianoRollPanel.additionalTracks.phoneme"),
                                        o->property("phonemeTrackComponent").value<QQmlComponent *>(), this);
        }

        // Parameter Track
        {
            QQmlComponent component(Core::RuntimeInterface::qmlEngine(), "DiffScope.VisualEditor", "ParameterTrack", this);
            if (component.isError()) {
                qFatal() << component.errorString();
            }
            auto o = component.createWithInitialProperties({
                {"addOn", QVariant::fromValue(this)}
            });
            if (!o) {
                qFatal() << component.errorString();
            }
            o->setParent(this);
            QAK::registerQuickComponent(windowInterface->actionContext(), QStringLiteral("org.diffscope.visualeditor.pianoRollPanel.additionalTracks.parameter"),
                                        o->property("parameterTrackComponent").value<QQmlComponent *>(), this);
        }

        // Dynamic Mixing Track
        {
            QQmlComponent component(Core::RuntimeInterface::qmlEngine(), "DiffScope.VisualEditor", "DynamicMixingTrack", this);
            if (component.isError()) {
                qFatal() << component.errorString();
            }
            auto o = component.createWithInitialProperties({
                {"addOn", QVariant::fromValue(this)}
            });
            if (!o) {
                qFatal() << component.errorString();
            }
            o->setParent(this);
            QAK::registerQuickComponent(windowInterface->actionContext(), QStringLiteral("org.diffscope.visualeditor.pianoRollPanel.additionalTracks.dynamicMixing"),
                                        o->property("dynamicMixingTrackComponent").value<QQmlComponent *>(), this);
        }
    }

    void AdditionalTrackAddOn::extensionsInitialized() {
    }

    bool AdditionalTrackAddOn::delayedInitialize() {
        return WindowInterfaceAddOn::delayedInitialize();
    }

}

#include "moc_AdditionalTrackAddOn.cpp"
