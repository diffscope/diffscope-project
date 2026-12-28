// SPDX-FileCopyrightText: Team OpenVPI
// SPDX-License-Identifier: Apache-2.0

import QtQml
import QtQuick
import QtQuick.Controls
import QtQuick.Layouts

import SVSCraft
import SVSCraft.UIComponents
import SVSCraft.UIComponents.impl

import DiffScope.UIShell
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
    title: qsTr("Time")
    ColumnLayout {
        id: columnLayout
        width: parent.width
        MusicTimePropertyEditorField {
            windowHandle: groupBox.windowHandle
            propertyMapper: groupBox.propertyMapper
            key: "position"
            label: qsTr("Position")
            transactionName: qsTr("Editing position of %Ln clip(s)", "", groupBox.mappedClipCount)
        }
        MusicTimeOffsetPropertyEditorField {
            windowHandle: groupBox.windowHandle
            propertyMapper: groupBox.propertyMapper
            key: "clipStart"
            label: qsTr("Starting offset")
            to: ((groupBox.propertyMapper?.length ?? 0) === 0 ? 2147483647 : groupBox.propertyMapper.length) - (groupBox.propertyMapper?.clipLength ?? 0)
            transactionName: qsTr("Editing starting offset of %Ln clip(s)", "", groupBox.mappedClipCount)
        }
        MusicTimeOffsetPropertyEditorField {
            windowHandle: groupBox.windowHandle
            propertyMapper: groupBox.propertyMapper
            key: "clipLength"
            label: qsTr("Clip length")
            from: 1
            to: ((groupBox.propertyMapper?.length ?? 0) === 0 ? 2147483647 : groupBox.propertyMapper.length) - (groupBox.propertyMapper?.clipStart ?? 0)
            transactionName: qsTr("Editing length of %Ln clip(s)", "", groupBox.mappedClipCount)
        }
        AbstractPropertyEditorField {
            id: lengthFixedField
            windowHandle: groupBox.windowHandle
            propertyMapper: groupBox.propertyMapper
            key: "lengthFixed"
            transactionName: qsTr("Editing length of %Ln clip(s)", "", groupBox.mappedClipCount)
            FormGroup {
                Layout.fillWidth: true
                label: qsTr("Maximum length")
                rowItem: CheckBox {
                    id: lengthFixedCheckBox
                    text: qsTr("Fix maximum length")
                    tristate: true
                    readonly property int modelCheckState: lengthFixedField.propertyMapper?.inactive ? Qt.Unchecked : lengthFixedField.value === undefined ? Qt.PartiallyChecked : lengthFixedField.value ? Qt.Checked : Qt.Unchecked
                    checkState: modelCheckState
                    nextCheckState: function() {
                        return checkState === Qt.Checked ? Qt.Unchecked : Qt.Checked
                    }
                    onClicked: {
                        if (!lengthFixedField.setValue(checkState === Qt.Checked))
                            GlobalHelper.setProperty(lengthFixedCheckBox, "checkState", modelCheckState)
                    }
                }
                columnItem: TextField {
                    text: groupBox.propertyMapper?.length === 0 ? qsTr("Limitless") : groupBox.propertyMapper?.length === undefined ? "" : groupBox.propertyMapper.length
                    readOnly: true
                    ThemedItem.flat: true
                }
            }
        }
    }
}
