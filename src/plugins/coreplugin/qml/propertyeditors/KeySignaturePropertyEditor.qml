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

PropertyEditorGroupBox {
    id: groupBox
    required property ProjectWindowInterface windowHandle
    required property QtObject propertyMapper
    readonly property int itemCount: propertyMapper?.selectionModel?.selectedCount ?? 0
    title: qsTr("Basic")
    ColumnLayout {
        width: parent.width
        FormGroup {
            Layout.fillWidth: true
            label: qsTr("Position")
            columnItem: TextField {
                text: groupBox.propertyMapper?.position !== undefined ? GlobalHelper.musicTimelineTextFromValue(groupBox.windowHandle?.projectTimeline.musicTimeline ?? null, groupBox.propertyMapper.position, 1, 1, 3) : ""
                readOnly: true
                ThemedItem.flat: true
            }
        }
        AbstractPropertyEditorField {
            id: pianoField
            windowHandle: groupBox.windowHandle
            propertyMapper: groupBox.propertyMapper
            key: ""
            transactionName: qsTr("Editing %Ln key signature(s)", "", groupBox.itemCount)
            MusicModeMaskSelector {
                id: modeSelector
                readonly property int modelMode: groupBox.propertyMapper?.mode ?? 0
                readonly property int modelTonality: groupBox.propertyMapper?.tonality ?? -1
                Layout.fillWidth: true
                mode: modelMode
                tonality: modelTonality
                onModified: () => {
                    if (mode === groupBox.propertyMapper?.mode && tonality === groupBox.propertyMapper?.tonality)
                        return
                    if (!pianoField.beginTransaction()) {
                        GlobalHelper.setProperty(modeSelector, "mode", modelMode)
                        GlobalHelper.setProperty(modeSelector, "tonality", modelTonality)
                        return
                    }
                    pianoField.propertyMapper.mode = mode
                    pianoField.propertyMapper.tonality = tonality
                    pianoField.commitTransaction()
                }
            }
        }
        AbstractPropertyEditorField {
            id: tonalityField
            windowHandle: groupBox.windowHandle
            propertyMapper: groupBox.propertyMapper
            key: "tonality"
            label: qsTr("Tonality")
            transactionName: qsTr("Editing tonality of %Ln key signature(s)", "", groupBox.itemCount)
            FormGroup {
                Layout.fillWidth: true
                label: tonalityField.label
                columnItem: ComboBox {
                    id: tonalityComboBox
                    model: ["C", "C\u266f/D\u266d", "D", "D\u266f/E\u266d", "E", "F", "F\u266f/G\u266d", "G", "G\u266f/A\u266d", "A", "A\u266f/B\u266d", "B"]
                    enabled: groupBox.propertyMapper?.mode !== 0
                    currentIndex: tonalityField.value !== undefined ? tonalityField.value : -1
                    onActivated: (index) => {
                        if (!tonalityField.setValue(index))
                            GlobalHelper.setProperty(tonalityComboBox, "currentIndex", tonalityField.value ?? -1)
                    }
                }
            }
        }
        AbstractPropertyEditorField {
            id: modeField
            windowHandle: groupBox.windowHandle
            propertyMapper: groupBox.propertyMapper
            key: "mode"
            label: qsTr("Mode")
            transactionName: qsTr("Editing mode of %Ln key signature(s)", "", groupBox.itemCount)
            FormGroup {
                Layout.fillWidth: true
                label: modeField.label
                columnItem: ComboBox {
                    id: modeComboBox
                    textRole: "name"
                    valueRole: "musicMode"
                    model: SVS.getBuiltInMusicModeInfoList()
                    displayText: modeField.value === undefined ? "" : currentText.length ? currentText : qsTr("Custom Mode")
                    currentValue: modeField.value
                    onActivated: (index) => {
                        if (!modeField.setValue(valueAt(index)))
                            GlobalHelper.setProperty(modeComboBox, "currentValue", modeField.value)
                    }
                }
            }
        }
        AbstractPropertyEditorField {
            id: accidentalTypeField
            windowHandle: groupBox.windowHandle
            propertyMapper: groupBox.propertyMapper
            key: "accidentalType"
            label: qsTr("Accidental type")
            transactionName: qsTr("Editing accidental type of %Ln key signature(s)", "", groupBox.itemCount)
            FormGroup {
                Layout.fillWidth: true
                label: accidentalTypeField.label
                columnItem: Item {
                    implicitHeight: rowLayout.implicitHeight
                    Rectangle {
                        anchors.fill: parent
                        color: Theme.buttonColor
                        radius: 4
                    }
                    RowLayout {
                        id: rowLayout
                        spacing: 0
                        anchors.fill: parent
                        ToolButton {
                            id: flatButton
                            Layout.fillWidth: true
                            ThemedItem.controlType: SVS.CT_Accent
                            icon.source: "qrc:/diffscope/coreplugin/icons/accidental_flat.svg"
                            text: qsTr("Flat")
                            checkable: true
                            checked: accidentalTypeField.value === 0
                            onClicked: {
                                accidentalTypeField.setValue(0)
                                GlobalHelper.setProperty(flatButton, "checked", accidentalTypeField.value === 0)
                            }
                        }
                        ToolButton {
                            id: sharpButton
                            Layout.fillWidth: true
                            ThemedItem.controlType: SVS.CT_Accent
                            icon.source: "qrc:/diffscope/coreplugin/icons/accidental_sharp.svg"
                            text: qsTr("Sharp")
                            checkable: true
                            checked: accidentalTypeField.value === 1
                            onClicked: {
                                accidentalTypeField.setValue(1)
                                GlobalHelper.setProperty(sharpButton, "checked", accidentalTypeField.value === 1)
                            }
                        }
                    }
                    Rectangle {
                        anchors.fill: parent
                        color: "transparent"
                        radius: 4
                        border.width: 1
                        border.color: Theme.controlBorderColor
                    }
                }
            }
        }
    }
}
