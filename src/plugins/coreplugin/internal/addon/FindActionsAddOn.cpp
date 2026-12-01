// SPDX-FileCopyrightText: Team OpenVPI
// SPDX-License-Identifier: Apache-2.0

#include "FindActionsAddOn.h"

#include <QLoggingCategory>
#include <QQmlComponent>
#include <QQmlEngine>
#include <QSettings>
#include <QTimer>

#include <CoreApi/runtimeinterface.h>
#include <CoreApi/windowsystem.h>

#include <QAKCore/actioncontext.h>

#include <coreplugin/ActionWindowInterfaceBase.h>
#include <coreplugin/QuickPick.h>
#include <coreplugin/internal/BehaviorPreference.h>
#include <coreplugin/internal/FindActionsModel.h>

namespace Core::Internal {

    Q_STATIC_LOGGING_CATEGORY(lcFindActionsAddOn, "diffscope.core.findactionsaddon")

    static QString windowStateId(const WindowInterface *windowInterface) {
        if (auto *window = windowInterface->window()) {
            if (auto *attached = qmlAttachedPropertiesObject<WindowSystem>(window, false)) {
                const auto id = attached->property("id").toString();
                if (!id.isEmpty()) {
                    return id;
                }
            }
        }
        return QStringLiteral("default");
    }

    FindActionsAddOn::FindActionsAddOn(QObject *parent) : WindowInterfaceAddOn(parent) {
        connect(BehaviorPreference::instance(), &BehaviorPreference::commandPaletteClearHistoryRequested, this, [this] {
            m_priorityActions.clear();
        });
    }
    FindActionsAddOn::~FindActionsAddOn() {
        saveSettings();
    }
    void FindActionsAddOn::initialize() {
        auto windowInterface = windowHandle()->cast<ActionWindowInterfaceBase>();
        m_model = new FindActionsModel(windowInterface->actionContext(), this);
        QQmlComponent component(RuntimeInterface::qmlEngine(), "DiffScope.Core", "FindActionsAddOnActions");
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
    void FindActionsAddOn::extensionsInitialized() {
        loadSettings();
        m_model->setPriorityActions(m_priorityActions);
    }
    bool FindActionsAddOn::delayedInitialize() {
        return WindowInterfaceAddOn::delayedInitialize();
    }
    void FindActionsAddOn::findActions() {
        qCInfo(lcFindActionsAddOn) << "Find actions started";
        auto windowInterface = windowHandle()->cast<ActionWindowInterfaceBase>();
        while (m_priorityActions.size() > BehaviorPreference::commandPaletteHistoryCount()) {
            m_priorityActions.removeLast();
        }
        m_model->setPriorityActions(m_priorityActions);
        m_model->refresh();
        QuickPick quickPick;
        quickPick.setWindowHandle(windowInterface);
        quickPick.setModel(m_model);
        quickPick.setPlaceholderText(tr("Find actions"));
        quickPick.setCurrentIndex(0);
        const int i = quickPick.exec();
        if (i == -1) {
            qCInfo(lcFindActionsAddOn) << "Find actions canceled";
            return;
        }
        const auto index = m_model->index(i, 0);
        const auto actionId = index.data().toString();
        qCInfo(lcFindActionsAddOn) << "Triggering action" << actionId;
        const auto filterText = m_model->submenuFilterText(index, quickPick.filterText());
        QTimer::singleShot(0, this, [this, actionId, windowInterface, filterText] {
            m_model->trigger(actionId, windowInterface, filterText);
        });
        m_priorityActions.removeOne(actionId);
        m_priorityActions.prepend(actionId);
        saveSettings();
    }
    void FindActionsAddOn::loadSettings() {
        m_windowStateId = windowStateId(windowHandle());
        qCDebug(lcFindActionsAddOn) << "Loading settings on" << m_windowStateId;
        auto state = RuntimeInterface::state();
        state->beginGroup(QStringLiteral("org.diffscope.core.findActions"));
        const auto priorityActions = state->value(QStringLiteral("priorityActions")).toMap();
        m_priorityActions = priorityActions.value(m_windowStateId).toStringList();
        state->endGroup();
        qCDebug(lcFindActionsAddOn) << "Priority actions loaded:" << m_priorityActions;
    }
    void FindActionsAddOn::saveSettings() const {
        if (m_windowStateId.isEmpty()) {
            return;
        }
        qCDebug(lcFindActionsAddOn) << "Saving settings on" << m_windowStateId;
        qCDebug(lcFindActionsAddOn) << "Priority actions to save:" << m_priorityActions;
        auto state = RuntimeInterface::state();
        state->beginGroup(QStringLiteral("org.diffscope.core.findActions"));
        auto priorityActions = state->value(QStringLiteral("priorityActions")).toMap();
        priorityActions.insert(m_windowStateId, m_priorityActions);
        state->setValue(QStringLiteral("priorityActions"), priorityActions);
        state->endGroup();
    }
}
