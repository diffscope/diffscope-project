// SPDX-FileCopyrightText: Team OpenVPI
// SPDX-License-Identifier: Apache-2.0

import QtQml
import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import QtQuick.Templates as T

import SVSCraft
import SVSCraft.UIComponents
import SVSCraft.UIComponents.impl

import DiffScope.UIShell
import DiffScope.DspxModel as DspxModel
import DiffScope.DspxModel.SelectionModel as DspxSelectionModel

PropertyEditorGroupBox {
    id: groupBox
    required property ProjectWindowInterface windowHandle
    required property QtObject propertyMapper
    readonly property int mappedClipCount: {
        const selectionModel = propertyMapper?.selectionModel ?? null
        if (!selectionModel)
            return 0
        return selectionModel.selectionType === DspxSelectionModel.SelectionModel.ST_Clip
            ? selectionModel.selectedCount
            : 1
    }
    title: qsTr("Basic")
    ColumnLayout {
        width: parent.width
        TextPropertyEditorField {
            windowHandle: groupBox.windowHandle
            propertyMapper: groupBox.propertyMapper
            key: "name"
            label: qsTr("Name")
            transactionName: qsTr("Renaming %Ln clip(s)", "", groupBox.mappedClipCount)
        }
        FormGroup {
            Layout.fillWidth: true
            label: qsTr("Type")
            columnItem: TextField {
                text: groupBox.propertyMapper?.kind === 0 ? qsTr("Audio") : groupBox.propertyMapper?.kind === 1 ? qsTr("Singing") : qsTr("Multiple types")
                readOnly: true
                ThemedItem.flat: true
            }
        }
        FormGroup {
            id: assiciatedTrackSelector
            Layout.fillWidth: true
            label: qsTr("Associated track")
            property int transactionId: 0
            function beginTransaction() {
                let a = groupBox.windowHandle.projectDocumentContext.document.transactionController.beginTransaction()
                if (a) {
                    transactionId = a
                    return true
                }
                console.warn("The associated track edit transaction could not be started.")
                groupBox.windowHandle.sendOperationConflictNotification()
                return false
            }
            function commitTransaction() {
                groupBox.windowHandle.projectDocumentContext.document.transactionController.commitTransaction(
                    transactionId, qsTr("Changing associated track of %Ln clip(s)", "", groupBox.mappedClipCount))
                transactionId = 0
            }
            rowItem: ToolButton {
                text: qsTr("Select track")
                display: AbstractButton.IconOnly
                icon.source: "image://fluent-system-icons/location_target_square"
                onClicked: () => {
                    let selectionModel = groupBox.windowHandle.projectDocumentContext.document.selectionModel
                    let tracks
                    if (selectionModel.selectionType === DspxSelectionModel.SelectionModel.ST_Clip) {
                        tracks = selectionModel.clipSelectionModel.clipSequencesWithSelectedItems.map(v => v.track)
                    } else {
                        tracks = groupBox.propertyMapper?.associatedTrack ? [groupBox.propertyMapper.associatedTrack] : []
                    }
                    for (let track of tracks) {
                        selectionModel.select(track, DspxSelectionModel.SelectionModel.Select | DspxSelectionModel.SelectionModel.SetCurrentItem)
                    }
                }
            }
            columnItem: ComboBox {
                id: trackComboBox
                displayText: groupBox.propertyMapper?.associatedTrack ? undefined : qsTr("Multiple tracks")
                model: groupBox.windowHandle?.projectDocumentContext.document.model.tracks.items.map((track, i) => ({text: qsTr("%L1: %2").arg(i + 1).arg(track.name), value: track})) ?? null
                textRole: "text"
                valueRole: "value"
                currentValue: groupBox.propertyMapper?.associatedTrack
                onActivated: (index) => {
                    if (groupBox.propertyMapper.associatedTrack === valueAt(index))
                        return
                    if (!assiciatedTrackSelector.beginTransaction()) {
                        GlobalHelper.setProperty(trackComboBox, "currentValue", groupBox.propertyMapper?.associatedTrack)
                        return
                    }
                    groupBox.propertyMapper.associatedTrack = valueAt(index)
                    assiciatedTrackSelector.commitTransaction()
                }
            }
        }
    }
}
