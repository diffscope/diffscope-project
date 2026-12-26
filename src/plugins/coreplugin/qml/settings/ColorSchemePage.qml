// SPDX-FileCopyrightText: Team OpenVPI
// SPDX-License-Identifier: Apache-2.0

pragma ComponentBehavior: Bound

import QtQml
import QtQuick
import QtQuick.Controls
import QtQuick.Dialogs
import QtQuick.Layouts
import QtQuick.Templates as T

import SVSCraft
import SVSCraft.UIComponents
import SVSCraft.UIComponents.impl

Item {
    id: page

    required property QtObject pageHandle
    property bool started: false
    readonly property TextMatcher matcher: TextMatcher {}
    readonly property Component paletteComponent: Qt.createComponent("dev.sjimo.ScopicFlow.Views", "PalettePreviewThumbnail", Component.PreferSynchronous, page)
    readonly property bool showPalette: paletteComponent?.status === Component.Ready && !!pageHandle.presets[0]?.preview.palette
    property int trackIndex: 0

    anchors.fill: parent

    Timer {
        interval: 1000
        repeat: true
        running: page.started && page.visible && page.showPalette
        onRunningChanged: page.trackIndex = 0
        onTriggered: page.trackIndex = (page.trackIndex + 5) % 12
    }

    FileDialog {
        id: importFileDialog
        fileMode: FileDialog.OpenFile
        nameFilters: [qsTr("Color scheme files (*.json)"), qsTr("All files (*)")]
        onAccepted: page.pageHandle.importPreset(page.Window.window, selectedFile)
    }

    FileDialog {
        id: exportFileDialog
        property string presetId
        fileMode: FileDialog.SaveFile
        defaultSuffix: "json"
        nameFilters: importFileDialog.nameFilters
        onAccepted: page.pageHandle.exportPreset(page.Window.window, presetId, selectedFile)
    }

    Frame {
        anchors.fill: parent
        anchors.margins: 12
        padding: 1

        ColumnLayout {
            anchors.fill: parent
            spacing: 0

            RowLayout {
                Layout.fillWidth: true
                Layout.margins: 4
                spacing: 2

                ToolButton {
                    text: qsTr("Import from File...")
                    TextMatcherItem on text { matcher: page.matcher }
                    icon.source: "image://fluent-system-icons/arrow_enter"
                    onClicked: importFileDialog.open()
                }
                Item { Layout.fillWidth: true }
            }

            Rectangle {
                Layout.fillWidth: true
                implicitHeight: 1
                color: Theme.separatorColor
            }

            ListView {
                id: presetList
                Layout.fillWidth: true
                Layout.fillHeight: true
                clip: true
                focus: true
                model: page.pageHandle.presets
                currentIndex: page.pageHandle.selectedPresetIndex
                keyNavigationEnabled: false
                ScrollBar.vertical: ScrollBar {}

                Connections {
                    target: page.pageHandle

                    function onPresetAdded() {
                        Qt.callLater(presetList.positionViewAtEnd)
                    }
                }

                Keys.onUpPressed: page.pageHandle.selectPreset(currentIndex - 1)
                Keys.onDownPressed: page.pageHandle.selectPreset(currentIndex + 1)
                Keys.onPressed: event => {
                    if (event.key === Qt.Key_F2 && currentItem?.editable && !currentItem.editing) {
                        currentItem.beginRename()
                        event.accepted = true
                    }
                }

                delegate: PresetRow {}
            }
        }
    }

    component PreviewFrame: Item {
        implicitWidth: 80
        implicitHeight: 60
    }

    component PresetRow: RadioButton {
        id: row

        required property int index
        required property var modelData
        readonly property bool compact: width < (page.showPalette ? 470 : 380)
        readonly property bool editable: !modelData.builtIn && !modelData.unsaved
        readonly property bool editing: renamePopup.visible
        property int hoveredAccent: 0
        property int focusedAccent: 0
        readonly property int previewAccent: hoveredAccent || focusedAccent
        readonly property var preview: previewAccent ? page.pageHandle.accentPreview(modelData.id, previewAccent) : modelData.preview

        function beginRename() {
            renamePopup.open()
        }

        width: ListView.view.width
        padding: 10
        text: modelData.name
        checked: ListView.isCurrentItem
        onClicked: page.pageHandle.selectPreset(index)
        background: ButtonRectangle {
            control: row
            flat: true

            Rectangle {
                anchors.fill: parent
                anchors.margins: parent.border.width
                visible: row.checked
                color: Theme.accentColor
                opacity: 0.25
            }

            Rectangle {
                anchors.left: parent.left
                anchors.right: parent.right
                anchors.bottom: parent.bottom
                height: 1
                color: Theme.separatorColor
            }
        }

        contentItem: GridLayout {
            columns: row.compact ? 3 : 4
            columnSpacing: 8
            rowSpacing: 4

            Item {
                Layout.rowSpan: row.compact ? 2 : 1
                implicitWidth: row.indicator.width
            }

            RowLayout {
                Layout.columnSpan: row.compact ? 2 : 1
                Layout.fillWidth: false
                spacing: 8

                PreviewFrame {
                    ThemePreviewThumbnail {
                        readonly property var scheme: row.preview.theme
                        anchors.centerIn: parent
                        scale: parent.width / implicitWidth
                        accentColor: scheme.accentColor
                        buttonColor: scheme.buttonColor
                        textFieldColor: scheme.textFieldColor
                        borderColor: scheme.borderColor
                        backgroundPrimaryColor: scheme.backgroundPrimaryColor
                        backgroundSecondaryColor: scheme.backgroundSecondaryColor
                        backgroundTertiaryColor: scheme.backgroundTertiaryColor
                        backgroundQuaternaryColor: scheme.backgroundQuaternaryColor
                        foregroundPrimaryColor: scheme.foregroundPrimaryColor
                        foregroundSecondaryColor: scheme.foregroundSecondaryColor
                    }
                }

                Loader {
                    visible: active
                    active: page.showPalette && !!row.preview.palette
                    sourceComponent: PreviewFrame {
                        Item {
                            id: paletteHost
                            width: 160
                            height: 120
                            anchors.centerIn: parent
                            scale: parent.width / width

                            Component.onCompleted: {
                                const properties = {
                                    firstTrackColor: Qt.binding(() => row.preview.tracks[page.trackIndex]),
                                    secondTrackColor: Qt.binding(() => row.preview.tracks[(page.trackIndex + 3) % 12])
                                }
                                for (const key of Object.keys(row.preview.palette))
                                    properties[key] = Qt.binding(() => row.preview.palette[key])
                                page.paletteComponent.createObject(paletteHost, properties)
                            }
                        }
                    }
                }
            }

            Column {
                id: details
                Layout.fillWidth: true
                Layout.minimumWidth: 0
                Layout.preferredWidth: 0
                spacing: 4

                RowLayout {
                    id: titleRow
                    width: Math.min(details.width, implicitWidth)
                    opacity: row.editing ? 0 : 1
                    spacing: 6

                    Label {
                        Layout.fillWidth: true
                        Layout.minimumWidth: 0
                        Layout.preferredWidth: Math.ceil(implicitWidth)
                        text: row.text
                        textFormat: Text.PlainText
                        font.weight: Font.DemiBold
                        elide: Text.ElideRight
                        DescriptiveText.toolTip: truncated ? text : ""
                        DescriptiveText.activated: nameHover.hovered
                        HoverHandler { id: nameHover }
                        TapHandler {
                            enabled: row.editable
                            onDoubleTapped: row.beginRename()
                        }
                    }

                    Label {
                        visible: !row.editable
                        text: row.modelData.unsaved ? qsTr("Unsaved") : qsTr("Built-in")
                        ThemedItem.foregroundLevel: SVS.FL_Secondary
                        padding: 3
                        background: Rectangle {
                            radius: 3
                            color: "transparent"
                            border.color: Theme.containerBorderColor
                        }
                    }

                    ToolButton {
                        visible: row.editable
                        text: qsTr("Rename")
                        display: AbstractButton.IconOnly
                        icon.source: "image://fluent-system-icons/edit"
                        onClicked: row.beginRename()
                    }
                }

                T.Popup {
                    id: renamePopup
                    width: details.width
                    height: nameField.implicitHeight
                    y: (titleRow.height - height) / 2
                    focus: true
                    closePolicy: T.Popup.CloseOnPressOutside | T.Popup.CloseOnEscape

                    onAboutToShow: nameField.text = row.text
                    onOpened: {
                        nameField.forceActiveFocus()
                        nameField.selectAll()
                    }

                    contentItem: TextField {
                        id: nameField
                        Accessible.name: qsTr("Preset name")
                        onAccepted: {
                            const name = text.trim()
                            renamePopup.close()
                            page.pageHandle.renamePreset(page.Window.window, row.modelData.id, name)
                        }
                    }

                    Connections {
                        target: presetList
                        enabled: renamePopup.visible
                        function onMovementStarted() {
                            renamePopup.close()
                        }
                    }
                }

                Flow {
                    width: details.width
                    spacing: 4
                    visible: row.modelData.builtIn

                    Repeater {
                        model: row.modelData.builtIn ? page.pageHandle.accentNames : []
                        delegate: ToolButton {
                            id: swatch
                            required property int index
                            required property string modelData
                            readonly property int accentIndex: index + 1

                            padding: 0
                            text: qsTr("Create Preset with %1 Accent").arg(modelData)
                            TextMatcherItem on text { matcher: page.matcher }
                            display: AbstractButton.IconOnly
                            background: null
                            contentItem: Rectangle {
                                implicitWidth: 16
                                implicitHeight: 16
                                radius: width / 2
                                color: row.modelData.preview.tracks[swatch.accentIndex]
                                border.color: swatch.visualFocus ? Theme.navigationColor : swatch.hovered ? Theme.foregroundPrimaryColor : Theme.controlBorderColor
                                border.width: swatch.visualFocus || swatch.hovered ? 2 : 1
                            }
                            onHoveredChanged: {
                                if (hovered || row.hoveredAccent === accentIndex)
                                    row.hoveredAccent = hovered ? accentIndex : 0
                            }
                            onActiveFocusChanged: {
                                if (activeFocus || row.focusedAccent === accentIndex)
                                    row.focusedAccent = activeFocus ? accentIndex : 0
                            }
                            onClicked: page.pageHandle.savePresetAs(page.Window.window, row.index, accentIndex)
                        }
                    }
                }
            }

            RowLayout {
                Layout.fillWidth: false
                spacing: 2

                ToolButton {
                    text: qsTr("Save As")
                    display: AbstractButton.IconOnly
                    icon.source: "image://fluent-system-icons/save_edit"
                    onClicked: page.pageHandle.savePresetAs(page.Window.window, row.index, 0)
                }
                ToolButton {
                    text: qsTr("Export to File...")
                    display: AbstractButton.IconOnly
                    icon.source: "image://fluent-system-icons/arrow_exit"
                    enabled: !row.modelData.unsaved
                    onClicked: {
                        exportFileDialog.presetId = row.modelData.id
                        exportFileDialog.open()
                    }
                }
                ToolButton {
                    text: qsTr("Delete")
                    display: AbstractButton.IconOnly
                    icon.source: "image://fluent-system-icons/delete"
                    visible: row.editable
                    onClicked: {
                        if (page.MessageBox.question(qsTr("Delete Preset"), qsTr("Delete \"%1\"?").arg(row.text), SVS.Yes | SVS.No, SVS.No) === SVS.Yes)
                            page.pageHandle.removePreset(page.Window.window, row.modelData.id)
                    }
                }
            }
        }
    }
}
