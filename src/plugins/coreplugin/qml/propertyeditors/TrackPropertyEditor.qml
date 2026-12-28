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
import DiffScope.DspxModel.SelectionModel as DspxSelectionModel

PropertyEditorGroupBox {
    id: groupBox
    required property ProjectWindowInterface windowHandle
    required property QtObject propertyMapper
    readonly property int targetCount: {
        const selectionModel = propertyMapper?.selectionModel ?? null
        if (!selectionModel)
            return 0
        if (selectionModel.selectionType === DspxSelectionModel.SelectionModel.ST_Track)
            return selectionModel.selectedCount
        if (selectionModel.selectionType === DspxSelectionModel.SelectionModel.ST_Clip)
            return selectionModel.clipSelectionModel.clipSequencesWithSelectedItems.length
        return 1
    }
    title: qsTr("Basic")
    ColumnLayout {
        width: parent.width
        TextPropertyEditorField {
            windowHandle: groupBox.windowHandle
            propertyMapper: groupBox.propertyMapper
            key: "name"
            label: qsTr("Name")
            transactionName: qsTr("Renaming %Ln track(s)", "", groupBox.targetCount)
        }
        AbstractPropertyEditorField {
            id: colorField
            windowHandle: groupBox.windowHandle
            propertyMapper: groupBox.propertyMapper
            key: "colorId"
            label: qsTr("Color")
            transactionName: qsTr("Picking color of %Ln track(s)", "", groupBox.targetCount)
            FormGroup {
                Layout.fillWidth: true
                label: colorField.label
                columnItem: Flow {
                    spacing: 16
                    topPadding: 8
                    Repeater {
                        id: colorButtons
                        model: CoreInterface.trackColorSchema.colors
                        delegate: T.Button {
                            id: control
                            implicitWidth: 16
                            implicitHeight: 16
                            checkable: true
                            checked: index === colorField.value
                            autoExclusive: true
                            required property color modelData
                            required property int index
                            background: Rectangle {
                                color: modelData
                                border.color: control.checked ? Theme.foregroundPrimaryColor : Theme.controlBorderColor
                                border.width: control.checked ? 2 : 1
                            }
                            text: qsTr("Track Color %L1").arg(index + 1)
                            onClicked: {
                                if (colorField.setValue(index))
                                    return
                                GlobalHelper.setProperty(control, "checked", false)
                                const previousButton = colorButtons.itemAt(colorField.value ?? -1)
                                if (previousButton)
                                    GlobalHelper.setProperty(previousButton, "checked", true)
                            }
                        }
                    }
                }
            }
        }
    }
}
