// SPDX-FileCopyrightText: Team OpenVPI
// SPDX-License-Identifier: LGPL-3.0-or-later

import QtQml
import QtQml.Models
import QtQuick
import QtQuick.Controls
import QtQuick.Layouts

import QActionKit

import SVSCraft
import SVSCraft.UIComponents
import SVSCraft.UIComponents.impl

import DiffScope.UIShell

ActionCollection {
    id: d

    required property QtObject addOn
    readonly property PianoRollPanelInterface pianoRollPanelInterface: addOn?.pianoRollPanelInterface ?? null

    component ToolAction: RuntimeAction {
        required property int tool

        checkable: true
        checked: d.pianoRollPanelInterface?.tool === tool
        onTriggered: () => {
            d.pianoRollPanelInterface.tool = tool
        }
    }

    ToolAction {
        actionId: "org.diffscope.visualeditor.pianoRollPanel.pointerTool"
        tool: PianoRollPanelInterface.PointerTool
    }

    ToolAction {
        actionId: "org.diffscope.visualeditor.pianoRollPanel.pencilTool"
        tool: PianoRollPanelInterface.PencilTool
    }

    ToolAction {
        actionId: "org.diffscope.visualeditor.pianoRollPanel.scissorTool"
        tool: PianoRollPanelInterface.ScissorTool
    }

    ToolAction {
        actionId: "org.diffscope.visualeditor.pianoRollPanel.selectTool"
        tool: PianoRollPanelInterface.SelectTool
        iconOverride: d.addOn?.selectToolIcon ?? null
    }

    ToolAction {
        actionId: "org.diffscope.visualeditor.pianoRollPanel.handTool"
        tool: PianoRollPanelInterface.HandTool
    }

    ToolAction {
        actionId: "org.diffscope.visualeditor.pianoRollPanel.pitchPencilTool"
        tool: PianoRollPanelInterface.PitchPencilTool
    }

    ToolAction {
        actionId: "org.diffscope.visualeditor.pianoRollPanel.pitchLineTool"
        tool: PianoRollPanelInterface.PitchLineTool
    }

    ToolAction {
        actionId: "org.diffscope.visualeditor.pianoRollPanel.pitchFixingTool"
        tool: PianoRollPanelInterface.PitchBrushTool
    }

    ToolAction {
        actionId: "org.diffscope.visualeditor.pianoRollPanel.pitchTransformTool"
        tool: PianoRollPanelInterface.PitchTransformTool
    }

    ToolAction {
        actionId: "org.diffscope.visualeditor.pianoRollPanel.pitchEraserTool"
        tool: PianoRollPanelInterface.PitchEraserTool
    }

    ToolAction {
        actionId: "org.diffscope.visualeditor.pianoRollPanel.pitchRangeSelectTool"
        tool: PianoRollPanelInterface.PitchRangeSelectTool
    }

    ToolAction {
        actionId: "org.diffscope.visualeditor.pianoRollPanel.pitchPointerTool"
        tool: PianoRollPanelInterface.PitchPointerTool
    }

    ToolAction {
        actionId: "org.diffscope.visualeditor.pianoRollPanel.pitchPenTool"
        tool: PianoRollPanelInterface.PitchPenTool
    }

    ToolAction {
        actionId: "org.diffscope.visualeditor.pianoRollPanel.pitchConvertTool"
        tool: PianoRollPanelInterface.PitchConvertTool
    }

    ToolAction {
        actionId: "org.diffscope.visualeditor.pianoRollPanel.pitchAnchorSelectTool"
        tool: PianoRollPanelInterface.PitchAnchorSelectTool
    }

    ActionItem {
        actionId: "org.diffscope.visualeditor.pianoRollPanel.snap"
        SnapControl {
            positionAlignmentManipulator: d.pianoRollPanelInterface?.positionAlignmentManipulator ?? null
            enabled: !d.pianoRollPanelInterface?.snapTemporarilyDisabled
        }
    }

    RuntimeMenu {
        id: menuDuration
        actionId: "org.diffscope.visualeditor.pianoRollPanel.snapDuration"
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
                    checked: d.pianoRollPanelInterface?.positionAlignmentManipulator.duration === modelData.data
                    onTriggered: () => {
                        d.pianoRollPanelInterface.positionAlignmentManipulator.duration = modelData.data
                    }
                }
            }
            onObjectAdded: (index, command) => {
                command.entryKey = String(++menuDuration.nextEntryKey)
                menuDuration.insertAction(index, command.entryKey, command)
            }
            onObjectRemoved: (index, command) => {
                if (command)
                    menuDuration.removeEntry(command.entryKey)
            }
        }
    }

    RuntimeMenu {
        id: menuTuplet
        actionId: "org.diffscope.visualeditor.pianoRollPanel.snapTuplet"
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
                    checked: d.pianoRollPanelInterface?.positionAlignmentManipulator.tuplet === modelData.data
                    onTriggered: () => {
                        d.pianoRollPanelInterface.positionAlignmentManipulator.tuplet = modelData.data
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

    ActionItem {
        actionId: "org.diffscope.visualeditor.pianoRollPanel.editingClip"
        Item {
            id: editClipControl

            readonly property var selectorModel: d.pianoRollPanelInterface?.editingClipSelectorModel ?? null

            implicitWidth: layout.implicitWidth
            implicitHeight: layout.implicitHeight
            enabled: !!d.pianoRollPanelInterface?.editingClip

            RowLayout {
                id: layout

                ComboBox {
                    implicitHeight: 24

                    DescriptiveText.toolTip: qsTr("Edit clip")
                    DescriptiveText.activated: hovered

                    model: editClipControl.selectorModel
                    textRole: "display"
                    valueRole: "clip"

                    currentIndex: d.addOn?.editingClipIndex ?? -1
                    onActivated: (index) => {
                        if (d.addOn && model) {
                            d.addOn.editClip(valueAt(index))
                        }
                    }
                }
            }
        }
    }

    RuntimeAction {
        actionId: "org.diffscope.visualeditor.pianoRollPanel.editPreviousTrack"
        enabled: d.addOn?.canEditPreviousTrack ?? false
        onTriggered: d.addOn.editAdjacentTrack(false)
    }

    RuntimeAction {
        actionId: "org.diffscope.visualeditor.pianoRollPanel.editNextTrack"
        enabled: d.addOn?.canEditNextTrack ?? false
        onTriggered: d.addOn.editAdjacentTrack(true)
    }

    RuntimeAction {
        actionId: "org.diffscope.visualeditor.pianoRollPanel.editPreviousClip"
        enabled: d.addOn?.canEditPreviousClip ?? false
        onTriggered: d.addOn.editAdjacentClip(false)
    }

    RuntimeAction {
        actionId: "org.diffscope.visualeditor.pianoRollPanel.editNextClip"
        enabled: d.addOn?.canEditNextClip ?? false
        onTriggered: d.addOn.editAdjacentClip(true)
    }

    RuntimeAction {
        actionId: "org.diffscope.visualeditor.pianoRollPanel.highlightScale"
        checkable: true
        checked: d.pianoRollPanelInterface?.scaleHighlightEnabled ?? false
        onTriggered: trigger => d.pianoRollPanelInterface.scaleHighlightEnabled = trigger.requestedChecked
    }

    RuntimeAction {
        actionId: "org.diffscope.visualeditor.pianoRollPanel.autoPageScrolling"
        checkable: true
        checked: d.pianoRollPanelInterface?.autoPageScrollingManipulator.enabled ?? false
        onTriggered: trigger => d.pianoRollPanelInterface.autoPageScrollingManipulator.enabled = trigger.requestedChecked
    }

    RuntimeAction {
        actionId: "org.diffscope.visualeditor.pianoRollPanel.showTrackSelector"
        checkable: true
        checked: d.addOn?.trackSelectorVisible ?? false
        onTriggered: trigger => d.addOn.trackSelectorVisible = trigger.requestedChecked
    }

    RuntimeMenu {
        id: menu
        actionId: "org.diffscope.visualeditor.pianoRollPanel.additionalTracks"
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
                command.entryKey = String(++menu.nextEntryKey)
                menu.insertAction(index, command.entryKey, command)
            }
            onObjectRemoved: (index, command) => {
                if (command)
                    menu.removeEntry(command.entryKey)
            }
        }
    }

    RuntimeMenu {
        id: bottomMenu
        actionId: "org.diffscope.visualeditor.pianoRollPanel.bottomAdditionalTracks"
        property int nextEntryKey: 0

        readonly property Instantiator entries: Instantiator {
            model: d.addOn?.bottomAdditionalTrackLoader.components ?? null
            delegate: RuntimeAction {
                required property string modelData
                property string entryKey
                textOverride: d.addOn.bottomAdditionalTrackLoader.componentName(modelData)
                checkable: true
                checked: d.addOn.bottomAdditionalTrackLoader.loadedComponents.indexOf(modelData) >= 0
                onTriggered: trigger => {
                    if (trigger.requestedChecked) {
                        d.addOn.bottomAdditionalTrackLoader.loadItem(modelData)
                    } else {
                        d.addOn.bottomAdditionalTrackLoader.removeItem(modelData)
                    }
                }
            }
            onObjectAdded: (index, command) => {
                command.entryKey = String(++bottomMenu.nextEntryKey)
                bottomMenu.insertAction(index, command.entryKey, command)
            }
            onObjectRemoved: (index, command) => {
                if (command)
                    bottomMenu.removeEntry(command.entryKey)
            }
        }
    }
}
