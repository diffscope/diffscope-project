// SPDX-FileCopyrightText: Team OpenVPI
// SPDX-License-Identifier: Apache-2.0

import QtQml
import QtQml.Models
import QtQuick
import QtQuick.Controls
import QtQuick.Layouts

import SVSCraft
import SVSCraft.UIComponents
import SVSCraft.UIComponents.impl

import DiffScope.UIShell
import DiffScope.DspxModel as DspxModel
import DiffScope.DspxProject as DspxProject

PropertyEditorGroupBox {
    id: groupBox
    required property ProjectWindowInterface windowHandle
    required property QtObject propertyMapper
    title: qsTr("Phoneme")

    ColumnLayout {
        width: parent.width

        component PhonemeEditor: Frame {
            id: editor
            required property DspxModel.PhonemeSequence phonemeSequence
            property bool readOnly: false
            property int transactionId: 0

            padding: 4

            function beginTransaction() {
                let a = groupBox.windowHandle.projectDocumentContext.document.transactionController.beginTransaction()
                if (a) {
                    transactionId = a
                    return true
                }
                console.warn("The phoneme edit transaction could not be started.")
                groupBox.windowHandle.sendOperationConflictNotification()
                return false
            }
            function commitTransaction() {
                groupBox.windowHandle.projectDocumentContext.document.transactionController.commitTransaction(transactionId, qsTr("Editing phoneme"))
                transactionId = 0
            }

            ColumnLayout {
                anchors.fill: parent
                RowLayout {
                    id: headerRow
                    uniformCellSizes: true
                    Layout.fillWidth: true
                    Label {
                        text: qsTr("Token")
                        Layout.fillWidth: true
                        horizontalAlignment: Qt.AlignHCenter
                    }
                    Label {
                        text: qsTr("Start (ms)")
                        Layout.fillWidth: true
                        horizontalAlignment: Qt.AlignHCenter
                    }
                    Label {
                        text: qsTr("Language")
                        Layout.fillWidth: true
                        horizontalAlignment: Qt.AlignHCenter
                    }
                    Label {
                        text: qsTr("Onset")
                        Layout.fillWidth: true
                        horizontalAlignment: Qt.AlignHCenter
                    }
                }
                Repeater {
                    model: PhonemeListModel {
                        phonemeSequence: editor.phonemeSequence
                    }
                    readonly property Component editableComponent: RowLayout {
                        id: phonemeRow
                        required property var model
                        Layout.fillWidth: true
                        uniformCellSizes: true
                        TextField {
                            id: tokenField
                            text: phonemeRow.model.token
                            Layout.fillWidth: true
                            onEditingFinished: () => {
                                if (text === phonemeRow.model.token)
                                    return
                                if (!editor.beginTransaction()) {
                                    GlobalHelper.setProperty(tokenField, "text", phonemeRow.model.token)
                                    return
                                }
                                let editor_ = editor
                                if (text.length !== 0) {
                                    phonemeRow.model.token = text
                                } else {
                                    editor_.phonemeSequence.removeItem(phonemeRow.model.phoneme)
                                }
                                editor_.commitTransaction()
                            }
                        }
                        SpinBox {
                            id: startSpinBox
                            from: -2147483648
                            to: 2147483647
                            value: phonemeRow.model.start
                            Layout.fillWidth: true
                            onValueModified: () => {
                                if (value === phonemeRow.model.start)
                                    return
                                if (!editor.beginTransaction()) {
                                    GlobalHelper.setProperty(startSpinBox, "value", phonemeRow.model.start)
                                    return
                                }
                                phonemeRow.model.start = value
                                editor.commitTransaction()
                            }
                        }
                        TextField {
                            id: languageField
                            // TODO language selector
                            text: phonemeRow.model.language
                            Layout.fillWidth: true
                            onEditingFinished: () => {
                                if (text === phonemeRow.model.language)
                                    return
                                if (!editor.beginTransaction()) {
                                    GlobalHelper.setProperty(languageField, "text", phonemeRow.model.language)
                                    return
                                }
                                phonemeRow.model.language = text
                                editor.commitTransaction()
                            }
                        }
                        CheckBox {
                            id: onsetCheckBox
                            checked: phonemeRow.model.onset
                            Layout.fillWidth: true
                            onClicked: () => {
                                if (checked === phonemeRow.model.onset)
                                    return
                                if (!editor.beginTransaction()) {
                                    GlobalHelper.setProperty(onsetCheckBox, "checked", phonemeRow.model.onset)
                                    return
                                }
                                phonemeRow.model.onset = checked
                                editor.commitTransaction()
                            }
                        }
                    }
                    readonly property Component readonlyComponent: RowLayout {
                        id: phonemeRow
                        required property var model
                        Layout.fillWidth: true
                        uniformCellSizes: true
                        TextEdit {
                            text: phonemeRow.model.token
                            Layout.fillWidth: true
                            font: Theme.font
                            color: Theme.foregroundPrimaryColor
                            horizontalAlignment: Qt.AlignHCenter
                            readOnly: true
                            selectionColor: Theme.textSelectionColor
                            selectedTextColor: Theme.accentForegroundPrimaryColor
                        }
                        TextEdit {
                            text: phonemeRow.model.start.toLocaleString()
                            Layout.fillWidth: true
                            font: Theme.font
                            color: Theme.foregroundPrimaryColor
                            horizontalAlignment: Qt.AlignHCenter
                            readOnly: true
                            selectionColor: Theme.textSelectionColor
                            selectedTextColor: Theme.accentForegroundPrimaryColor
                        }
                        TextEdit {
                            text: phonemeRow.model.language
                            Layout.fillWidth: true
                            font: Theme.font
                            color: Theme.foregroundPrimaryColor
                            horizontalAlignment: Qt.AlignHCenter
                            readOnly: true
                            selectionColor: Theme.textSelectionColor
                            selectedTextColor: Theme.accentForegroundPrimaryColor
                        }
                        TextEdit {
                            text: phonemeRow.model.onset ? qsTr("Yes") : qsTr("No")
                            Layout.fillWidth: true
                            font: Theme.font
                            color: Theme.foregroundPrimaryColor
                            horizontalAlignment: Qt.AlignHCenter
                            readOnly: true
                            selectionColor: Theme.textSelectionColor
                            selectedTextColor: Theme.accentForegroundPrimaryColor
                        }
                    }
                    delegate: editor.readOnly ? readonlyComponent : editableComponent
                }
            }
        }

        FormGroup {
            Layout.fillWidth: true
            label: qsTr("Original")
            columnItem: PhonemeEditor {
                enabled: groupBox.propertyMapper?.originalPhonemes !== undefined
                readOnly: true
                phonemeSequence: groupBox.propertyMapper?.originalPhonemes ?? null
            }
        }

        FormGroup {
            Layout.fillWidth: true
            label: qsTr("Edited")
            readonly property DspxProject.InsertItemScenario insertItemScenario: groupBox.windowHandle?.insertItemScenario ?? null
            rowItem: ToolButton {
                enabled: groupBox.propertyMapper?.editedPhonemes !== undefined
                text: qsTr("Insert")
                icon.source: "image://fluent-system-icons/add_circle"
                display: AbstractButton.IconOnly
                onClicked: insertItemScenario?.insertPhoneme(groupBox.windowHandle.window)
            }
            columnItem: PhonemeEditor {
                enabled: groupBox.propertyMapper?.editedPhonemes !== undefined
                phonemeSequence: groupBox.propertyMapper?.editedPhonemes ?? null
            }
        }
    }
}
