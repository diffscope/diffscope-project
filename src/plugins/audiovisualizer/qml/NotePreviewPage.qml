// SPDX-FileCopyrightText: Team OpenVPI
// SPDX-License-Identifier: LGPL-3.0-or-later

import QtQuick
import QtQuick.Controls
import QtQuick.Layouts

import SVSCraft
import SVSCraft.UIComponents

ScrollView {
    id: page

    required property QtObject pageHandle
    property bool clavierEnabled
    property bool drawEnabled
    property bool doubleClickInsertEnabled
    property bool moveEnabled
    property bool adjustLengthEnabled
    property bool splitEnabled
    property bool lyricEditEnabled
    property int shortPreviewDurationMs: 500
    readonly property TextMatcher matcher: TextMatcher {}

    anchors.fill: parent
    contentWidth: availableWidth

    ColumnLayout {
        width: page.availableWidth

        ColumnLayout {
            Layout.fillWidth: true
            Layout.margins: 12
            spacing: 32

            GroupBox {
                title: qsTr("Triggers")
                TextMatcherItem on title { matcher: page.matcher }
                Layout.fillWidth: true

                ColumnLayout {
                    anchors.fill: parent

                    CheckBox {
                        text: qsTr("Click piano keyboard keys")
                        TextMatcherItem on text { matcher: page.matcher }
                        checked: page.clavierEnabled
                        onToggled: {
                            page.clavierEnabled = checked
                            page.pageHandle.markDirty()
                        }
                    }

                    CheckBox {
                        text: qsTr("Draw notes")
                        TextMatcherItem on text { matcher: page.matcher }
                        checked: page.drawEnabled
                        onToggled: {
                            page.drawEnabled = checked
                            page.pageHandle.markDirty()
                        }
                    }

                    CheckBox {
                        text: qsTr("Double-click to insert notes")
                        TextMatcherItem on text { matcher: page.matcher }
                        checked: page.doubleClickInsertEnabled
                        onToggled: {
                            page.doubleClickInsertEnabled = checked
                            page.pageHandle.markDirty()
                        }
                    }

                    CheckBox {
                        text: qsTr("Move notes")
                        TextMatcherItem on text { matcher: page.matcher }
                        checked: page.moveEnabled
                        onToggled: {
                            page.moveEnabled = checked
                            page.pageHandle.markDirty()
                        }
                    }

                    CheckBox {
                        text: qsTr("Adjust note length")
                        TextMatcherItem on text { matcher: page.matcher }
                        checked: page.adjustLengthEnabled
                        onToggled: {
                            page.adjustLengthEnabled = checked
                            page.pageHandle.markDirty()
                        }
                    }

                    CheckBox {
                        text: qsTr("Split notes")
                        TextMatcherItem on text { matcher: page.matcher }
                        checked: page.splitEnabled
                        onToggled: {
                            page.splitEnabled = checked
                            page.pageHandle.markDirty()
                        }
                    }

                    CheckBox {
                        text: qsTr("Edit lyrics or pronunciations")
                        TextMatcherItem on text { matcher: page.matcher }
                        checked: page.lyricEditEnabled
                        onToggled: {
                            page.lyricEditEnabled = checked
                            page.pageHandle.markDirty()
                        }
                    }
                }
            }

            GroupBox {
                title: qsTr("Duration")
                TextMatcherItem on title { matcher: page.matcher }
                Layout.fillWidth: true

                GridLayout {
                    anchors.fill: parent
                    columns: 2
                    enabled: page.doubleClickInsertEnabled || page.lyricEditEnabled

                    Label {
                        id: durationLabel
                        text: qsTr("Instant preview duration (ms)")
                        TextMatcherItem on text { matcher: page.matcher }
                    }

                    RowLayout {
                        Layout.fillWidth: true

                        Slider {
                            Layout.fillWidth: true
                            from: 100
                            to: 1000
                            stepSize: 1
                            snapMode: Slider.SnapAlways
                            value: page.shortPreviewDurationMs
                            Accessible.name: durationLabel.text
                            ThemedItem.sliderTrackStartType: SVS.TS_Begin
                            ThemedItem.doubleClickResetValue: 500
                            ThemedItem.onDoubleClickReset: {
                                page.shortPreviewDurationMs = 500
                                page.pageHandle.markDirty()
                            }
                            onMoved: {
                                page.shortPreviewDurationMs = Math.round(value)
                                page.pageHandle.markDirty()
                            }
                        }

                        SpinBox {
                            from: 100
                            to: 1000
                            value: page.shortPreviewDurationMs
                            Accessible.name: durationLabel.text
                            onValueModified: {
                                page.shortPreviewDurationMs = value
                                page.pageHandle.markDirty()
                            }
                        }
                    }
                }
            }
        }
    }
}
