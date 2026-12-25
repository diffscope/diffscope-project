// SPDX-FileCopyrightText: Team OpenVPI
// SPDX-License-Identifier: Apache-2.0

import QtQml
import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import QtQml.Models
import QtQuick.Dialogs

import SVSCraft
import SVSCraft.UIComponents
import SVSCraft.UIComponents.impl

Item {
    id: page
    required property QtObject pageHandle
    property bool started: false

    readonly property TextMatcher matcher: TextMatcher {}

    anchors.fill: parent

    component PresetComboBox: ComboBox {
        id: control

        delegate: ItemDelegate {
            id: itemDelegate
            required property var modelData
            required property int index

            width: ListView.view.width
            text: modelData.name
            highlighted: control.currentIndex === index
            hoverEnabled: control.hoverEnabled

            contentItem: RowLayout {
                spacing: 16
                Text {
                    text: itemDelegate.text
                    font: itemDelegate.font
                    readonly property color baseColor: Theme.foregroundColor(SVS.FL_Primary, itemDelegate.effectiveControlType)
                    color: itemDelegate.down ? Theme.foregroundPressedColorChange.apply(baseColor) :
                           itemDelegate.hovered ? Theme.foregroundHoveredColorChange.apply(baseColor) :
                           baseColor
                    Behavior on color {
                        ColorAnimation {
                            duration: Theme.colorAnimationDuration
                            easing.type: Easing.OutCubic
                        }
                    }
                }
                Text {
                    text: qsTr("Built-in")
                    visible: itemDelegate.modelData.builtIn && !itemDelegate.modelData.unsaved
                    font: itemDelegate.font
                    readonly property color baseColor: Theme.foregroundColor(SVS.FL_Secondary, itemDelegate.effectiveControlType)
                    color: itemDelegate.down ? Theme.foregroundPressedColorChange.apply(baseColor) :
                           itemDelegate.hovered ? Theme.foregroundHoveredColorChange.apply(baseColor) :
                           baseColor
                    Behavior on color {
                        ColorAnimation {
                            duration: Theme.colorAnimationDuration
                            easing.type: Easing.OutCubic
                        }
                    }
                }
                Item { Layout.fillWidth: true }
            }
        }
    }

    Popup {
        id: savePresetPopup
        anchors.centerIn: parent
        padding: 16
        width: 400
        property string originName: ""
        onAboutToShow: () => {
            presetNameTextField.text = originName
            presetNameTextField.forceActiveFocus()
        }
        ColumnLayout {
            anchors.fill: parent
            spacing: 8
            Label {
                text: qsTr("Preset name")
                Layout.fillWidth: true
                wrapMode: Text.Wrap
            }
            TextField {
                id: presetNameTextField
                Layout.fillWidth: true
                onAccepted: savePresetOkButton.animateClick()
            }
            Label {
                text: qsTr("Presets with the same name will be overwritten.")
                color: Theme.warningColor
                Layout.fillWidth: true
                opacity: savePresetPopup.visible && presetNameTextField.text.trim() !== savePresetPopup.originName && page.pageHandle.presetExists(presetNameTextField.text) ? 1 : 0
                wrapMode: Text.Wrap
            }
            Button {
                id: savePresetOkButton
                ThemedItem.controlType: SVS.CT_Accent
                text: qsTr("OK")
                enabled: presetNameTextField.text.trim() !== "" && presetNameTextField.text.trim() !== savePresetPopup.originName
                Layout.fillWidth: true
                onClicked: () => {
                    if (savePresetPopup.originName === "") {
                        page.pageHandle.savePresetAs(page.Window.window, presetNameTextField.text)
                    } else {
                        page.pageHandle.renameSelectedPreset(page.Window.window, presetNameTextField.text)
                    }
                    savePresetPopup.close()
                }
            }
        }
    }

    FileDialog {
        id: importFileDialog
        fileMode: FileDialog.OpenFile
        nameFilters: [qsTr("Color scheme files (*.json)"), qsTr("All files (*)")]
        onAccepted: () => {
            page.pageHandle.importPreset(page.Window.window, selectedFile)
        }
    }

    FileDialog {
        id: exportFileDialog
        fileMode: FileDialog.SaveFile
        nameFilters: [qsTr("Color scheme files (*.json)"), qsTr("All files (*)")]
        onAccepted: () => {
            page.pageHandle.exportPreset(page.Window.window, selectedFile)
        }
    }

    ColumnLayout {
        anchors.fill: parent
        anchors.margins: 8
        spacing: 8
        RowLayout {
            Layout.fillWidth: true
            Label {
                text: qsTr("Preset")
                TextMatcherItem on text { matcher: page.matcher }
            }
            PresetComboBox {
                id: presetComboBox
                Layout.fillWidth: true
                model: page.pageHandle.presets
                textRole: "name"
                currentIndex: page.pageHandle.selectedPresetIndex
                onActivated: (index) => {
                    page.pageHandle.selectPreset(index)
                }
            }
            Button {
                flat: true
                icon.source: "image://fluent-system-icons/more_horizontal"
                display: AbstractButton.IconOnly
                text: qsTr("Preset Actions")
                action: MenuAction {
                    menu: Menu {
                        Action {
                            text: qsTr("Save As...")
                            onTriggered: () => {
                                savePresetPopup.originName = ""
                                savePresetPopup.open()
                            }
                        }
                        Action {
                            enabled: !page.pageHandle.selectedPresetBuiltIn
                            text: qsTr("Rename...")
                            onTriggered: () => {
                                savePresetPopup.originName = page.pageHandle.selectedPresetName
                                savePresetPopup.open()
                            }
                        }
                        Action {
                            enabled: !page.pageHandle.selectedPresetBuiltIn
                            text: qsTr("Delete")
                            onTriggered: () => {
                                page.pageHandle.removeSelectedPreset(page.Window.window)
                            }
                        }
                        MenuSeparator {}
                        Action {
                            text: qsTr("Import from File...")
                            onTriggered: () => {
                                importFileDialog.open()
                            }
                        }
                        Action {
                            enabled: !page.pageHandle.selectedPresetUnsaved && page.pageHandle.selectedPresetIndex >= 0
                            text: qsTr("Export to File...")
                            onTriggered: () => {
                                exportFileDialog.open()
                            }
                        }
                    }
                }
            }
        }
        Item {
            Layout.fillHeight: true
        }
    }
}
