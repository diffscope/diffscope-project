// SPDX-FileCopyrightText: Team OpenVPI
// SPDX-License-Identifier: Apache-2.0

import QtQml
import QtQml.Models
import QtQuick
import QtQuick.Controls

import QActionKit

import SVSCraft.UIComponents

import DiffScope.UIShell
import DiffScope.Core

ActionCollection {
    id: collection
    required property QtObject addOn
    required property QtObject helper
    readonly property QtObject session: addOn?.session ?? null
    readonly property bool usable: Boolean(addOn && session && !session.shuttingDown)

    component PanelAction: RuntimeAction {
        required property var entry
        readonly property DockingPanel panel: entry?.panel ?? null
        property string entryKey
        textOverride: entry.text
        iconOverride: entry.iconColor.valid ? {source: entry.iconSource, color: entry.iconColor} : {source: entry.iconSource}
        checkable: true
        enabled: collection.usable && !collection.session.busy
    }

    RuntimeAction {
        actionId: "org.diffscope.core.workspace.workspaceLayout"
        enabled: collection.usable
        onTriggered: collection.addOn.showWorkspaceLayoutCommand()
    }

    RuntimeAction {
        actionId: "org.diffscope.core.workspace.defaultLayout"
        enabled: collection.usable
        onTriggered: collection.addOn.workspaceManager.applyDefaultLayout()
    }

    RuntimeAction {
        actionId: "org.diffscope.core.workspace.saveLayout"
        enabled: collection.usable && !collection.session.busy
        onTriggered: {
            collection.addOn.saveCurrentLayout()
            collection.helper.promptSaveLayout(collection.addOn.workspaceManager.currentLayout, "")
        }
    }

    RuntimeMenu {
        id: layouts
        actionId: "org.diffscope.core.workspace.customLayouts"
        property int nextEntryKey: 0
        readonly property var customLayouts: collection.addOn?.workspaceManager?.customLayouts ?? []

        readonly property Instantiator entries: Instantiator {
            model: layouts.customLayouts
            delegate: RuntimeMenu {
                id: layoutMenu
                required property var modelData
                property string entryKey
                textOverride: modelData.name

                readonly property RuntimeAction applyAction: RuntimeAction {
                    textOverride: qsTr("Apply")
                    onTriggered: collection.addOn.workspaceManager.applyCustomLayout(layoutMenu.modelData)
                }
                readonly property RuntimeAction renameAction: RuntimeAction {
                    textOverride: qsTr("Rename")
                    onTriggered: collection.helper.promptSaveLayout(layoutMenu.modelData, layoutMenu.modelData.name)
                }
                readonly property RuntimeAction deleteAction: RuntimeAction {
                    textOverride: qsTr("Delete")
                    onTriggered: collection.helper.promptDeleteLayout(layoutMenu.modelData.name)
                }
                Component.onCompleted: {
                    insertAction(0, "apply", applyAction)
                    insertAction(1, "rename", renameAction)
                    insertAction(2, "delete", deleteAction)
                }
            }
            onObjectAdded: (index, menu) => {
                menu.entryKey = String(++layouts.nextEntryKey)
                layouts.insertMenu(index, menu.entryKey, menu)
            }
            onObjectRemoved: (index, menu) => {
                if (menu)
                    layouts.removeEntry(menu.entryKey)
            }
        }

        readonly property Instantiator emptyEntry: Instantiator {
            model: layouts.customLayouts.length === 0 ? 1 : 0
            delegate: RuntimeAction {
                textOverride: qsTr("No Custom Layouts")
                enabled: false
            }
            onObjectAdded: (index, command) => layouts.insertAction(layouts.count, "empty", command)
            onObjectRemoved: layouts.removeEntry("empty")
        }
    }

    RuntimeMenu {
        id: allPanels
        actionId: "org.diffscope.core.workspace.allPanels"
        property int nextEntryKey: 0
        readonly property var panels: collection.addOn?.panelEntries ?? []

        readonly property Instantiator entries: Instantiator {
            model: allPanels.panels
            delegate: PanelAction {
                required property var modelData
                entry: modelData
                checked: Boolean(panel?.group)
                onTriggered: trigger => {
                    if (trigger.requestedChecked)
                        collection.session.context.show(panel)
                    else
                        collection.session.context.remove(panel)
                }
            }
            onObjectAdded: (index, command) => {
                command.entryKey = String(++allPanels.nextEntryKey)
                allPanels.insertAction(index, command.entryKey, command)
            }
            onObjectRemoved: (index, command) => {
                if (command)
                    allPanels.removeEntry(command.entryKey)
            }
        }

        readonly property Instantiator emptyEntry: Instantiator {
            model: allPanels.panels.length === 0 ? 1 : 0
            delegate: RuntimeAction {
                textOverride: qsTr("No Panels")
                enabled: false
            }
            onObjectAdded: (index, command) => allPanels.insertAction(allPanels.count, "empty", command)
            onObjectRemoved: allPanels.removeEntry("empty")
        }
    }

    RuntimeMenu {
        id: activePanels
        actionId: "org.diffscope.core.workspace.activePanels"
        property int nextEntryKey: 0
        readonly property var panels: (collection.addOn?.panelEntries ?? []).filter(entry => entry.panel?.group)

        readonly property Instantiator entries: Instantiator {
            model: activePanels.panels
            delegate: PanelAction {
                required property var modelData
                entry: modelData
                checked: Boolean(panel) && collection.session?.context?.activePanel === panel
                onTriggered: trigger => {
                    if (trigger.requestedChecked)
                        collection.session.context.show(panel)
                    else if (panel?.group?.canHide(panel))
                        collection.session.context.hide(panel)
                }
            }
            onObjectAdded: (index, command) => {
                command.entryKey = String(++activePanels.nextEntryKey)
                activePanels.insertAction(index, command.entryKey, command)
            }
            onObjectRemoved: (index, command) => {
                if (command)
                    activePanels.removeEntry(command.entryKey)
            }
        }

        readonly property Instantiator emptyEntry: Instantiator {
            model: activePanels.panels.length === 0 ? 1 : 0
            delegate: RuntimeAction {
                textOverride: qsTr("No Open Panels")
                enabled: false
            }
            onObjectAdded: (index, command) => activePanels.insertAction(activePanels.count, "empty", command)
            onObjectRemoved: activePanels.removeEntry("empty")
        }
    }
}
