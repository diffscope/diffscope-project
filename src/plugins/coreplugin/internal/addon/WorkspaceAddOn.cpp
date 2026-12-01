// SPDX-FileCopyrightText: Team OpenVPI
// SPDX-License-Identifier: Apache-2.0

#include "WorkspaceAddOn.h"

#include <algorithm>
#include <ranges>

#include <QColor>
#include <QDebug>
#include <QQmlComponent>
#include <QQuickItem>
#include <QQuickWindow>
#include <QSet>
#include <QStandardItemModel>

#include <CoreApi/runtimeinterface.h>

#include <QAKCore/actioncontext.h>
#include <QAKCore/actionregistry.h>
#include <QAKQuick/quickpresentation.h>

#include <SVSCraftCore/SVSCraftNamespace.h>
#include <SVSCraftQuick/DockingContext.h>
#include <SVSCraftQuick/DockingPanel.h>

#include <coreplugin/CoreInterface.h>
#include <coreplugin/ProjectWindowInterface.h>
#include <coreplugin/WorkspacePanelRegistry.h>
#include <coreplugin/internal/ProjectWindowWorkspaceLayout.h>
#include <coreplugin/internal/ProjectWindowWorkspaceManager.h>
#include <coreplugin/internal/WorkspacePanelHistory.h>
#include <coreplugin/internal/WorkspaceSession.h>

namespace Core::Internal {
    WorkspaceAddOn::WorkspaceAddOn(QObject *parent) : WindowInterfaceAddOn(parent), m_workspaceManager(new ProjectWindowWorkspaceManager(this)) {
        m_workspaceManager->load();
    }

    WorkspaceAddOn::~WorkspaceAddOn() {
        if (m_session)
            m_session->shutdown();
        delete m_actions.data();
        delete m_helper.data();
    }

    ProjectWindowWorkspaceManager *WorkspaceAddOn::workspaceManager() const {
        return m_workspaceManager;
    }

    WorkspaceSession *WorkspaceAddOn::session() const {
        return m_session;
    }

    void WorkspaceAddOn::initialize() {
        auto window = windowHandle()->cast<ProjectWindowInterface>();
        m_session = new WorkspaceSession(window, this);
        window->addObject(m_session);
        window->addObject(m_session->context());

        QQmlComponent helper(RuntimeInterface::qmlEngine(), "DiffScope.Core", "WorkspaceAddOnHelper");
        if (helper.isError()) {
            qFatal() << helper.errorString();
        }
        m_helper = helper.createWithInitialProperties({{"addOn", QVariant::fromValue(this)}});
        if (!m_helper) {
            qFatal() << helper.errorString();
        }
        m_helper->setParent(this);

        QQmlComponent actions(RuntimeInterface::qmlEngine(), "DiffScope.Core", "WorkspaceAddOnActions");
        if (actions.isError()) {
            qFatal() << actions.errorString();
        }
        auto object = actions.createWithInitialProperties({{"addOn", QVariant::fromValue(this)}, {"helper", QVariant::fromValue(m_helper.data())}});
        if (!object) {
            qFatal() << actions.errorString();
        }
        object->setParent(this);
        m_actions = object;
        object->setProperty("context", QVariant::fromValue(window->actionContext()));

        const std::pair<const char *, const char *> components[]{
            {"org.diffscope.core.panel.plugins", "PluginsPanel"},
            {"org.diffscope.core.panel.singers", "SingerPickerPanel"},
            {"org.diffscope.core.panel.tips", "TipsPanel"}
        };
        for (const auto &[id, type] : components) {
            auto component = new QQmlComponent(RuntimeInterface::qmlEngine(), "DiffScope.Core", type, this);
            if (component->isError()) {
                qFatal() << component->errorString();
            }
            QAK::registerQuickComponent(window->actionContext(), id, component, this);
        }
        auto registry = window->workspacePanelRegistry();
        auto history = RuntimeInterface::instance()->getFirstObject<WorkspacePanelHistory>();
        connect(registry, &WorkspacePanelRegistry::registrationChanged, this, [this, registry, history = QPointer(history)](const QString &id) {
            m_actionPanels.remove(id);
            if (m_panelRegistrationInitialized && history)
                history->observe(registry->panelIds());
        });
        if (history)
            connect(history, &WorkspacePanelHistory::presentedChanged, this, &WorkspaceAddOn::panelEntriesChanged);
        connect(m_session, &WorkspaceSession::panelContentCreated, this, [this, window, registry](const QString &id, QQuickItem *item) {
            const auto component = m_actionPanels.value(id);
            if (component && component == registry->component(id))
                QAK::attachQuickComponentInfo(window->actionContext(), id, item);
        });
        connect(m_session->context(), &SVS::DockingContext::changed, this, [this] {
            if (!m_session->isBusy() && !m_session->isShuttingDown())
                Q_EMIT panelEntriesChanged();
        });
        connect(m_session, &WorkspaceSession::panelsChanged, this, &WorkspaceAddOn::panelEntriesChanged);
        connect(m_session, &WorkspaceSession::restored, this, &WorkspaceAddOn::panelEntriesChanged);
        connect(m_workspaceManager, &ProjectWindowWorkspaceManager::currentLayoutChanged, this, [this] {
            if (!m_initialLayoutPending)
                m_session->apply(m_workspaceManager->currentLayout());
        });
    }

    void WorkspaceAddOn::extensionsInitialized() {
        auto windowInterface = windowHandle()->cast<ProjectWindowInterface>();
        auto registry = windowInterface->workspacePanelRegistry();
        auto actionRegistry = CoreInterface::actionRegistry();
        const auto ids = actionRegistry->catalog().children(QStringLiteral("org.diffscope.core.workspacePanelWidgets"));
        for (const auto &id : ids) {
            const auto info = actionRegistry->actionInfo(id);
            auto *component = qobject_cast<QQmlComponent *>(windowInterface->actionContext()->presentationPayload(id, QByteArrayLiteral("quick")));
            if (!info || !component)
                continue;
            const auto icon = actionRegistry->actionIcon("", id, info->icon()).value_or(QAK::ActionIcon());
            const WorkspacePanelRegistry::Metadata metadata{
                info->text().toString(),
                info->description().toString(),
                icon.url(),
                QColor::fromString(icon.currentColor()),
            };
            if (registry->registerPanel(id, component, metadata) && registry->component(id) == component)
                m_actionPanels.insert(id, component);
        }
        m_panelRegistrationInitialized = true;
        if (auto history = RuntimeInterface::instance()->getFirstObject<WorkspacePanelHistory>())
            history->observe(registry->panelIds());

        auto window = qobject_cast<QQuickWindow *>(windowHandle()->window());
        Q_ASSERT(window);
        connect(window, &QQuickWindow::frameSwapped, this, [this] {
            if (m_session->isShuttingDown())
                return;
            m_initialLayoutPending = false;
            m_session->apply(m_workspaceManager->currentLayout());
        }, Qt::ConnectionType(Qt::QueuedConnection | Qt::SingleShotConnection));

        windowHandle()->addCloseCallback([this] {
            if (m_session->isBusy())
                return false;
            saveCurrentLayout();
            m_workspaceManager->save();
            return true;
        });
    }

    void WorkspaceAddOn::saveCurrentLayout() {
        if (!m_session || !m_session->isReady() || m_session->isShuttingDown())
            return;
        auto layout = m_session->snapshot(m_workspaceManager->currentLayout().name());
        m_workspaceManager->setCurrentLayoutSnapshot(layout);
    }

    void WorkspaceAddOn::markNewPanelsPresented() {
        if (auto history = RuntimeInterface::instance()->getFirstObject<WorkspacePanelHistory>()) {
            QStringList ids;
            for (const auto &entry : newPanelEntries())
                ids.append(entry.toMap().value("id").toString());
            history->markPresented(ids);
        }
    }

    void WorkspaceAddOn::saveCustomLayoutFromJavaScript(const ProjectWindowWorkspaceLayout &layout_, const QString &originName, const QString &name) const {
        auto layout = layout_;
        layout.setName(name);
        auto customLayouts = ProjectWindowWorkspaceManager::customLayouts();
        if (originName.isEmpty()) {
            auto it = std::ranges::find_if(customLayouts, [&](const auto &o) { return o.name() == name; });
            if (it != customLayouts.end()) {
                *it = layout;
            } else {
                customLayouts.append(layout);
            }
        } else {
            customLayouts.removeIf([&](const auto &o) { return o.name() == name; });
            auto it = std::ranges::find_if(customLayouts, [&](const auto &o) { return o.name() == originName; });
            if (it != customLayouts.end()) {
                *it = layout;
            }
        }
        ProjectWindowWorkspaceManager::setCustomLayouts(customLayouts);
        m_workspaceManager->save();
    }

    void WorkspaceAddOn::removeCustomLayoutFromJavaScript(const QString &name) const {
        auto customLayouts = ProjectWindowWorkspaceManager::customLayouts();
        customLayouts.removeIf([&](const auto &o) { return o.name() == name; });
        ProjectWindowWorkspaceManager::setCustomLayouts(customLayouts);
        m_workspaceManager->save();
    }

    void WorkspaceAddOn::showWorkspaceLayoutCommand() const {
        auto windowInterface = windowHandle()->cast<ProjectWindowInterface>();
        QStandardItemModel model;
        auto saveCurrentLayoutAsItem = new QStandardItem;
        saveCurrentLayoutAsItem->setData(tr("Save Current Layout As..."), SVS::SVSCraft::CP_TitleRole);
        model.appendRow(saveCurrentLayoutAsItem);
        auto separatorItem = new QStandardItem;
        separatorItem->setData(true, SVS::SVSCraft::CP_IsSeparatorRole);
        model.appendRow(separatorItem);
        auto defaultLayoutItem = new QStandardItem;
        defaultLayoutItem->setData(tr("Default Layout"), SVS::SVSCraft::CP_TitleRole);
        model.appendRow(defaultLayoutItem);
        if (!ProjectWindowWorkspaceManager::customLayouts().isEmpty()) {
            auto separatorItem = new QStandardItem;
            separatorItem->setData(true, SVS::SVSCraft::CP_IsSeparatorRole);
            model.appendRow(separatorItem);
        }
        for (const auto &layout : ProjectWindowWorkspaceManager::customLayouts()) {
            auto item = new QStandardItem;
            item->setData(layout.name(), SVS::SVSCraft::CP_TitleRole);
            item->setData(tr("custom layout"), SVS::SVSCraft::CP_TagRole);
            item->setData(QVariant::fromValue(layout), Qt::DisplayRole);
            model.appendRow(item);
        }
        auto index = windowInterface->execQuickPick(&model, tr("Workspace layout actions"));
        if (index == -1)
            return;
        if (index == 0) {
            windowInterface->triggerAction("org.diffscope.core.workspace.saveLayout");
        } else if (index == 2) {
            windowInterface->triggerAction("org.diffscope.core.workspace.defaultLayout");
        } else {
            auto layout =
                model.item(index)->data(Qt::DisplayRole).value<ProjectWindowWorkspaceLayout>();
            if (!layout.isValid())
                return;
            showWorkspaceCustomLayoutCommand(layout);
        }
    }

    void WorkspaceAddOn::showWorkspaceCustomLayoutCommand(const ProjectWindowWorkspaceLayout &layout) const {
        auto windowInterface = windowHandle()->cast<ProjectWindowInterface>();
        QStandardItemModel model;
        auto applyItem = new QStandardItem;
        applyItem->setData(tr("Apply"), SVS::SVSCraft::CP_TitleRole);
        model.appendRow(applyItem);
        auto renameItem = new QStandardItem;
        renameItem->setData(tr("Rename"), SVS::SVSCraft::CP_TitleRole);
        model.appendRow(renameItem);
        auto deleteItem = new QStandardItem;
        deleteItem->setData(tr("Delete"), SVS::SVSCraft::CP_TitleRole);
        model.appendRow(deleteItem);
        auto index = windowInterface->execQuickPick(&model, tr("Custom layout \"%1\" actions").arg(layout.name()));
        if (index == -1)
            return;
        switch (index) {
            case 0: {
                m_workspaceManager->applyCustomLayout(layout);
                break;
            }
            case 1: {
                QMetaObject::invokeMethod(m_helper, "promptSaveLayout", QVariant::fromValue(layout), QVariant::fromValue(layout.name()));
                break;
            }
            case 2: {
                QMetaObject::invokeMethod(m_helper, "promptDeleteLayout", QVariant::fromValue(layout.name()));
                break;
            }
        }
    }

    QVariantList WorkspaceAddOn::panelEntries() const {
        QVariantList result;
        if (!m_session || m_session->isShuttingDown())
            return result;
        auto registry = windowHandle()->cast<ProjectWindowInterface>()->workspacePanelRegistry();
        for (const auto &id : registry->panelIds()) {
            auto panel = m_session->context()->panel(id);
            if (!panel || !registry->component(id))
                continue;
            const auto metadata = registry->metadata(id);
            result.append(QVariantMap{
                {"id", id},
                {"text", metadata.title.isEmpty() ? id : metadata.title},
                {"iconSource", metadata.iconSource},
                {"iconColor", metadata.iconColor},
                {"panel", QVariant::fromValue(panel)},
                {"registered", true},
            });
        }
        for (const auto &value : m_session->context()->panelObjects()) {
            auto panel = value.value<SVS::DockingPanel *>();
            if (!registry->component(panel->key()) && panel->group())
                result.append(QVariantMap{{"id", panel->key()}, {"text", panel->title()}, {"iconSource", panel->iconSource()}, {"iconColor", panel->iconColor()}, {"panel", QVariant::fromValue(panel)}, {"registered", false}});
        }
        return result;
    }

    QVariantList WorkspaceAddOn::newPanelEntries() const {
        QVariantList result;
        if (auto history = RuntimeInterface::instance()->getFirstObject<WorkspacePanelHistory>()) {
            for (const auto &entry : panelEntries()) {
                const auto map = entry.toMap();
                if (map.value("registered").toBool() && history->isPending(map.value("id").toString()))
                    result.append(entry);
            }
        }
        return result;
    }
}

#include "moc_WorkspaceAddOn.cpp"
