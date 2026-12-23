// SPDX-FileCopyrightText: Team OpenVPI
// SPDX-License-Identifier: LGPL-3.0-or-later

import QtQml
import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import QtQuick.Templates as T

import QActionKit

import SVSCraft
import SVSCraft.UIComponents

import DiffScope.UIShell
import DiffScope.VisualEditor

QtObject {
    id: d
    required property QtObject addOn
    required property QtObject projectEditorInterface

    readonly property Component mixerPanelComponent: ActionDockingPane {
        preferredSize: Qt.size(1152, 480)

        function loadState(state) {
            d.addOn.mixerPanelInterface.tool = state?.tool === MixerPanelInterface.HandTool
                ? MixerPanelInterface.HandTool : MixerPanelInterface.PointerTool
        }

        function saveState() {
            return {tool: d.addOn.mixerPanelInterface.tool}
        }

        Docking.onActivated: d.projectEditorInterface.activeEditingArea = 2

        header: ToolBarContainer {
            id: toolBar
            anchors.fill: parent

            property ActionInstantiator instantiator: ActionInstantiator {
                actionId: "org.diffscope.visualeditor.mixerPanelToolBar"
                context: d.addOn?.windowHandle.actionContext ?? null
                menuComponent: ActionMenu {}
                separatorComponent: ToolBarContainerSeparator {}
                stretchComponent: ToolBarContainerStretch {}
                onObjectAdded: (index, object) => {
                    if (object instanceof T.Action)
                        toolBar.insertAction(index, object)
                    else if (object instanceof T.Menu)
                        toolBar.insertMenu(index, object)
                    else
                        toolBar.insertItem(index, object)
                }
                onObjectRemoved: (index, object) => {
                    if (object instanceof T.Action)
                        toolBar.removeAction(object)
                    else if (object instanceof T.Menu)
                        toolBar.removeMenu(object)
                    else
                        toolBar.removeItem(object)
                }
            }
        }

        data: [d.addOn?.mixerPanelInterface.mixerView ?? null]
    }
}
