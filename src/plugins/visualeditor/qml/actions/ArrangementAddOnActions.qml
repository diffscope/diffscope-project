// SPDX-FileCopyrightText: Team OpenVPI
// SPDX-License-Identifier: LGPL-3.0-or-later

import QtQml
import QtQml.Models
import QtQuick
import QtQuick.Controls

import SVSCraft
import SVSCraft.UIComponents
import SVSCraft.UIComponents.impl

import QActionKit

import DiffScope.UIShell

ActionCollection {
    id: d

    required property QtObject addOn
    readonly property ArrangementPanelInterface arrangementPanelInterface: addOn?.arrangementPanelInterface ?? null

    RuntimeAction {
        actionId: "org.diffscope.visualeditor.arrangementPanel.pointerTool"
        checkable: true
        checked: d.arrangementPanelInterface?.tool === ArrangementPanelInterface.PointerTool
        onTriggered: () => {
            d.arrangementPanelInterface.tool = ArrangementPanelInterface.PointerTool
        }
    }

    RuntimeAction {
        actionId: "org.diffscope.visualeditor.arrangementPanel.pencilTool"
        checkable: true
        checked: d.arrangementPanelInterface?.tool === ArrangementPanelInterface.PencilTool
        onTriggered: () => {
            d.arrangementPanelInterface.tool = ArrangementPanelInterface.PencilTool
        }
    }

    RuntimeAction {
        actionId: "org.diffscope.visualeditor.arrangementPanel.scissorTool"
        checkable: true
        checked: d.arrangementPanelInterface?.tool === ArrangementPanelInterface.ScissorTool
        onTriggered: () => {
            d.arrangementPanelInterface.tool = ArrangementPanelInterface.ScissorTool
        }
    }

    RuntimeAction {
        actionId: "org.diffscope.visualeditor.arrangementPanel.selectTool"
        checkable: true
        checked: d.arrangementPanelInterface?.tool === ArrangementPanelInterface.SelectTool
        iconOverride: d.addOn?.selectToolIcon ?? null
        onTriggered: () => {
            d.arrangementPanelInterface.tool = ArrangementPanelInterface.SelectTool
        }
    }

    RuntimeAction {
        actionId: "org.diffscope.visualeditor.arrangementPanel.handTool"
        checkable: true
        checked: d.arrangementPanelInterface?.tool === ArrangementPanelInterface.HandTool
        onTriggered: () => {
            d.arrangementPanelInterface.tool = ArrangementPanelInterface.HandTool
        }
    }

    ActionItem {
        actionId: "org.diffscope.visualeditor.arrangementPanel.snap"
        SnapControl {
            positionAlignmentManipulator: d.arrangementPanelInterface?.positionAlignmentManipulator ?? null
            enabled: !d.arrangementPanelInterface?.snapTemporarilyDisabled
        }
    }

    RuntimeMenu {
        id: snapDurationMenu
        actionId: "org.diffscope.visualeditor.arrangementPanel.snapDuration"
        property int nextEntryKey: 0

        readonly property Instantiator entries: Instantiator {
            model: DelegateModel {
                model: [
                    { text: qsTr("Auto"), data: PositionAlignmentManipulator.Auto },
                    { text: qsTr("None"), data: PositionAlignmentManipulator.Unset },
                    { text: qsTr("Whole note"), data: PositionAlignmentManipulator.Note1st },
                    { text: qsTr("Half note"), data: PositionAlignmentManipulator.Note2nd },
                    { text: qsTr("Quarter note"), data: PositionAlignmentManipulator.Note4th },
                    { text: qsTr("8th note"), data: PositionAlignmentManipulator.Note8th },
                    { text: qsTr("16th note"), data: PositionAlignmentManipulator.Note16th },
                    { text: qsTr("32nd note"), data: PositionAlignmentManipulator.Note32nd },
                    { text: qsTr("64th note"), data: PositionAlignmentManipulator.Note64th },
                    { text: qsTr("128th note"), data: PositionAlignmentManipulator.Note128th },
                ]
                delegate: RuntimeAction {
                    required property var modelData
                    property string entryKey
                    textOverride: modelData.text
                    checkable: true
                    checked: d.arrangementPanelInterface?.positionAlignmentManipulator.duration === modelData.data
                    onTriggered: () => {
                        d.arrangementPanelInterface.positionAlignmentManipulator.duration = modelData.data
                    }
                }
            }
            onObjectAdded: (index, command) => {
                command.entryKey = String(++snapDurationMenu.nextEntryKey)
                snapDurationMenu.insertAction(index, command.entryKey, command)
            }
            onObjectRemoved: (index, command) => {
                if (command)
                    snapDurationMenu.removeEntry(command.entryKey)
            }
        }
    }

    RuntimeMenu {
        id: menuTuplet
        actionId: "org.diffscope.visualeditor.arrangementPanel.snapTuplet"
        property int nextEntryKey: 0

        readonly property Instantiator entries: Instantiator {
            model: DelegateModel {
                model: [
                    { text: qsTr("None"), data: PositionAlignmentManipulator.None },
                    { text: qsTr("Triplet"), data: PositionAlignmentManipulator.Triplet },
                    { text: qsTr("Quintuplet"), data: PositionAlignmentManipulator.Quintuplet },
                ]
                delegate: RuntimeAction {
                    required property var modelData
                    property string entryKey
                    textOverride: modelData.text
                    checkable: true
                    checked: d.arrangementPanelInterface?.positionAlignmentManipulator.tuplet === modelData.data
                    onTriggered: () => {
                        d.arrangementPanelInterface.positionAlignmentManipulator.tuplet = modelData.data
                    }
                }
            }
            onObjectAdded: (index, command) => {
                command.entryKey = String(++menuTuplet.nextEntryKey)
                menuTuplet.insertAction(index, command.entryKey, command)
            }
            onObjectRemoved: (index, command) => {
                if (command)
                    menuTuplet.removeEntry(command.entryKey)
            }
        }
    }

    RuntimeAction {
        actionId: "org.diffscope.visualeditor.arrangementPanel.autoPageScrolling"
        checkable: true
        checked: d.arrangementPanelInterface?.autoPageScrollingManipulator.enabled ?? false
        onTriggered: trigger => d.arrangementPanelInterface.autoPageScrollingManipulator.enabled = trigger.requestedChecked
    }

    RuntimeMenu {
        id: additionalTracksMenu
        actionId: "org.diffscope.visualeditor.arrangementPanel.additionalTracks"
        property int nextEntryKey: 0

        readonly property Instantiator entries: Instantiator {
            model: d.addOn?.additionalTrackLoader.components ?? null
            delegate: RuntimeAction {
                required property string modelData
                property string entryKey
                textOverride: d.addOn.additionalTrackLoader.componentName(modelData)
                checkable: true
                checked: d.addOn.additionalTrackLoader.loadedComponents.indexOf(modelData) >= 0
                onTriggered: trigger => {
                    if (trigger.requestedChecked) {
                        d.addOn.additionalTrackLoader.loadItem(modelData)
                    } else {
                        d.addOn.additionalTrackLoader.removeItem(modelData)
                    }
                }
            }
            onObjectAdded: (index, command) => {
                command.entryKey = String(++additionalTracksMenu.nextEntryKey)
                additionalTracksMenu.insertAction(index, command.entryKey, command)
            }
            onObjectRemoved: (index, command) => {
                if (command)
                    additionalTracksMenu.removeEntry(command.entryKey)
            }
        }
    }

}
