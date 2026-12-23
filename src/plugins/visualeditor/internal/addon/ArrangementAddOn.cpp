// SPDX-FileCopyrightText: Team OpenVPI
// SPDX-License-Identifier: LGPL-3.0-or-later

#include "ArrangementAddOn.h"

#include <QKeyEvent>
#include <QQmlComponent>

#include <CoreApi/runtimeinterface.h>

#include <QAKCore/actioncontext.h>
#include <QAKCore/actionregistry.h>
#include <QAKQuick/quickpresentation.h>

#include <coreplugin/ProjectWindowInterface.h>

#include <visualeditor/ArrangementPanelInterface.h>
#include <visualeditor/AdditionalTrackLoader.h>
#include <visualeditor/PianoRollPanelInterface.h>
#include <visualeditor/ProjectEditorInterface.h>
#include <visualeditor/internal/EditorPreference.h>

namespace VisualEditor::Internal {
    ArrangementAddOn::ArrangementAddOn(QObject *parent) : WindowInterfaceAddOn(parent) {
    }

    ArrangementAddOn::~ArrangementAddOn() = default;

    void ArrangementAddOn::initialize() {
        auto windowInterface = windowHandle()->cast<Core::ProjectWindowInterface>();
        windowInterface->window()->installEventFilter(this);
        m_additionalTrackLoader = new AdditionalTrackLoader("org.diffscope.visualeditor.arrangementPanel.additionalTrackWidgets", this);
        auto arrangementPanelInterface = new ArrangementPanelInterface(this, windowInterface);
        m_additionalTrackLoader->setContextObject(arrangementPanelInterface);
        {
            QQmlComponent component(Core::RuntimeInterface::qmlEngine(), "DiffScope.VisualEditor", "ArrangementAddOnActions");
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
            QQmlComponent component(Core::RuntimeInterface::qmlEngine(), "DiffScope.VisualEditor", "ArrangementPanel", this);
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
            QAK::registerQuickComponent(windowInterface->actionContext(), QStringLiteral("org.diffscope.visualeditor.panel.arrangement"),
                                        o->property("arrangementPanelComponent").value<QQmlComponent *>(), this);
        }
    }

    void ArrangementAddOn::extensionsInitialized() {}

    bool ArrangementAddOn::delayedInitialize() {
        return WindowInterfaceAddOn::delayedInitialize();
    }
    ArrangementPanelInterface *ArrangementAddOn::arrangementPanelInterface() const {
        return ArrangementPanelInterface::of(windowHandle()->cast<Core::ProjectWindowInterface>());
    }
    PianoRollPanelInterface *ArrangementAddOn::pianoRollPanelInterface() const {
        return PianoRollPanelInterface::of(windowHandle()->cast<Core::ProjectWindowInterface>());
    }
    AdditionalTrackLoader *ArrangementAddOn::additionalTrackLoader() const {
        return m_additionalTrackLoader;
    }
    bool ArrangementAddOn::altPressed() const {
        return m_altPressed;
    }

    QVariant ArrangementAddOn::selectToolIcon() const {
        if (!m_altPressed || !windowHandle())
            return {};
        const auto *windowInterface = windowHandle()->cast<Core::ProjectWindowInterface>();
        const auto *actionContext = windowInterface->actionContext();
        const auto *registry = actionContext->registry();
        const auto icon = registry->actionIcon(
            QString(), QStringLiteral("org.diffscope.visualeditor.arrangementPanel.selectTool"),
            QStringLiteral("cursor_text_rectangle_landscape_dash"));
        return icon ? QVariant::fromValue(*icon) : QVariant();
    }

    bool ArrangementAddOn::eventFilter(QObject *watched, QEvent *event) {
        if (watched == windowHandle()->window()) {
            switch (event->type()) {
                case QEvent::KeyPress:
                case QEvent::KeyRelease: {
                    if (!EditorPreference::enableTemporarySnapOff()) {
                        break;
                    }
                    auto keyEvent = static_cast<QKeyEvent *>(event);
                    if (keyEvent->isAutoRepeat()) {
                        break;
                    }
                    if (keyEvent->key() == Qt::Key_Shift) {
                        arrangementPanelInterface()->setSnapTemporarilyDisabled(keyEvent->type() == QEvent::KeyPress);
                    } else if (keyEvent->key() == Qt::Key_Alt) {
                        auto p = keyEvent->type() == QEvent::KeyPress;
                        if (m_altPressed != p) {
                            m_altPressed = p;
                            Q_EMIT altPressedChanged();
                        }
                    }
                    break;
                }
                case QEvent::FocusOut: {
                    arrangementPanelInterface()->setSnapTemporarilyDisabled(false);
                    if (m_altPressed) {
                        m_altPressed = false;
                        Q_EMIT altPressedChanged();
                    }
                    break;
                }
                default:
                    break;
            }
        }
        return WindowInterfaceAddOn::eventFilter(watched, event);
    }
}

#include "moc_ArrangementAddOn.cpp"
