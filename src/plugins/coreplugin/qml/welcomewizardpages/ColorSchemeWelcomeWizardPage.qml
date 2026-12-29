// SPDX-FileCopyrightText: Team OpenVPI
// SPDX-License-Identifier: Apache-2.0

pragma ComponentBehavior: Bound

import QtQml
import QtQuick
import QtQuick.Controls
import QtQuick.Layouts

import SVSCraft
import SVSCraft.UIComponents
import SVSCraft.UIComponents.impl

import DiffScope.UIShell

WelcomeWizardPage {
    id: page
    title: qsTr("Color Scheme")
    description: qsTr("Choose a color scheme for %1").arg(Application.displayName)
    iconSource: "image://fluent-system-icons/color?style=regular"

    property bool started: false
    property int trackIndex: 0
    readonly property Component paletteComponent: Qt.createComponent("dev.sjimo.ScopicFlow.Views", "PalettePreviewThumbnail", Component.PreferSynchronous, page)
    readonly property bool showPalette: paletteComponent?.status === Component.Ready && !!helper.previewPresets[0]?.palette
    readonly property list<string> presetNames: [
        qsTr("Dark"),
        qsTr("Light"),
        qsTr("High contrast"),
        qsTr("Cozy"),
        qsTr("Soft"),
        qsTr("Neutral")
    ]

    function resetTrackPreview() {
        page.trackIndex = 0
        if (trackTimer.running)
            trackTimer.restart()
    }

    onAboutToEnter: {
        helper.reload()
        page.started = true
    }

    onAboutToLeave: page.started = false

    Timer {
        id: trackTimer
        interval: 1000
        repeat: true
        running: page.started && page.visible && page.showPalette
        onRunningChanged: page.trackIndex = 0
        onTriggered: page.trackIndex = (page.trackIndex + 5) % 12
    }

    ColorSchemeWelcomeWizardPageHelper {
        id: helper
    }

    component PreviewFrame: Item {
        implicitWidth: page.showPalette ? 100 : 112
        implicitHeight: page.showPalette ? 75 : 84
    }

    component PresetCard: RadioButton {
        id: card

        required property int index
        required property string modelData
        readonly property var preview: helper.previewPresets[index]

        padding: 8
        topPadding: 8
        bottomPadding: 8
        text: modelData
        indicator: null

        Binding {
            target: card
            property: "checked"
            value: helper.currentPresetIndex === card.index
        }

        onClicked: {
            helper.applyInternalPreset(index)
            page.resetTrackPreview()
        }

        background: ButtonRectangle {
            control: card
            flat: true
            radius: 6

            Rectangle {
                anchors.fill: parent
                anchors.margins: parent.border.width
                radius: Math.max(0, parent.radius - parent.border.width)
                visible: card.checked
                color: Theme.accentColor
                opacity: 0.25
            }
        }

        contentItem: ColumnLayout {
            spacing: 6

            RowLayout {
                Layout.alignment: Qt.AlignHCenter
                spacing: 6

                PreviewFrame {
                    ThemePreviewThumbnail {
                        readonly property var scheme: card.preview.theme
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
                    active: page.showPalette && !!card.preview?.palette
                    sourceComponent: PreviewFrame {
                        Item {
                            id: paletteHost
                            width: 160
                            height: 120
                            anchors.centerIn: parent
                            scale: parent.width / width

                            Component.onCompleted: {
                                const properties = {
                                    firstTrackColor: Qt.binding(() => card.preview.tracks[page.trackIndex]),
                                    secondTrackColor: Qt.binding(() => card.preview.tracks[(page.trackIndex + 3) % 12])
                                }
                                for (const key of Object.keys(card.preview.palette))
                                    properties[key] = Qt.binding(() => card.preview.palette[key])
                                page.paletteComponent.createObject(paletteHost, properties)
                            }
                        }
                    }
                }
            }

            RowLayout {
                Layout.alignment: Qt.AlignHCenter
                spacing: 6

                ButtonRectangle {
                    id: radioIndicator
                    control: card
                    flat: false
                    visualFocus: false
                    implicitWidth: 16
                    implicitHeight: 16
                    radius: height / 2

                    Rectangle {
                        width: parent.width / 2
                        height: parent.height / 2
                        anchors.centerIn: parent
                        radius: height / 2
                        color: card.checked ? Theme.foregroundColor(SVS.FL_Primary, radioIndicator.effectiveControlType) : "transparent"

                        Behavior on color {
                            ColorAnimation {
                                duration: Theme.colorAnimationDuration
                                easing.type: Easing.OutCubic
                            }
                        }
                    }
                }

                Label {
                    text: card.text
                    textFormat: Text.PlainText
                    font.weight: card.checked ? Font.DemiBold : Font.Normal
                }
            }
        }
    }

    ColumnLayout {
        anchors.centerIn: parent
        spacing: 14

        GridLayout {
            Layout.alignment: Qt.AlignHCenter
            columns: 3
            columnSpacing: 14
            rowSpacing: 10

            Repeater {
                model: page.presetNames
                delegate: PresetCard {
                    Layout.fillWidth: true
                    Layout.minimumWidth: page.showPalette ? 0 : 148
                }
            }
        }

        RowLayout {
            Layout.alignment: Qt.AlignHCenter
            visible: helper.currentPresetIndex >= 0
            spacing: 6

            Repeater {
                model: helper.accentColors
                delegate: Button {
                    id: colorButton
                    required property color modelData
                    required property int index
                    Accessible.name: qsTr("Accent Color %L1").arg(index + 1)
                    display: AbstractButton.IconOnly
                    padding: 3
                    horizontalPadding: 3
                    flat: !checked
                    checkable: true
                    autoExclusive: true
                    onClicked: {
                        helper.applyAccentColor(index)
                        page.resetTrackPreview()
                    }

                    Binding {
                        target: colorButton
                        property: "checked"
                        value: helper.currentAccentColorIndex === colorButton.index
                    }

                    contentItem: Rectangle {
                        implicitWidth: 24
                        implicitHeight: 24
                        color: colorButton.enabled ? colorButton.modelData : Theme.controlDisabledColorChange.apply(colorButton.modelData)
                        border.color: colorButton.checked ? Theme.foregroundColor(SVS.FL_Primary, colorButtonBackground.effectiveControlType) : Theme.controlBorderColor
                        border.width: colorButton.checked ? 2 : 1
                        radius: width / 2
                    }

                    background: ButtonRectangle {
                        id: colorButtonBackground
                        control: colorButton
                        implicitWidth: 30
                        implicitHeight: 30
                        radius: height / 2
                        down: colorButton.checked && colorButton.down
                        hovered: colorButton.checked && colorButton.hovered
                    }
                }
            }
        }

        Label {
            Layout.alignment: Qt.AlignHCenter
            ThemedItem.foregroundLevel: SVS.FL_Secondary
            text: qsTr("You can also create a custom color theme later in Settings > Appearance > Color Scheme")
        }
    }
}
