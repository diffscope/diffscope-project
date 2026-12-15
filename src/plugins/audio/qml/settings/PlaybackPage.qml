// SPDX-FileCopyrightText: Team OpenVPI
// SPDX-License-Identifier: LGPL-3.0-or-later

import QtQml
import QtQuick
import QtQuick.Controls
import QtQuick.Layouts

import SVSCraft
import SVSCraft.UIComponents

import DiffScope.Audio

ScrollView {
    id: page

    required property QtObject pageHandle
    property bool started: false

    property int playbackBehavior
    property int playbackTogglingAction
    property bool playbackStopAtProjectEnd
    property int readAheadSize

    readonly property var playbackBehaviorModel: [
        {text: qsTr("Return to start position"), value: AudioPreference.PB_ReturnToStart},
        {text: qsTr("Keep at current position"), value: AudioPreference.PB_KeepAtCurrent},
        {text: qsTr("Keep at current position, but play from start position next time"), value: AudioPreference.PB_KeepAtCurrentButPlayFromStart},
    ]
    readonly property var playbackTogglingActionModel: [
        {text: qsTr("Play/Stop"), value: AudioPreference.PTA_PlayStop},
        {text: qsTr("Play/Pause"), value: AudioPreference.PTA_PlayPause},
    ]

    onPlaybackBehaviorChanged: if (started) pageHandle.markDirty()
    onPlaybackTogglingActionChanged: if (started) pageHandle.markDirty()
    onPlaybackStopAtProjectEndChanged: if (started) pageHandle.markDirty()
    onReadAheadSizeChanged: if (started) pageHandle.markDirty()

    anchors.fill: parent
    contentWidth: availableWidth

    readonly property TextMatcher matcher: TextMatcher {}

    ColumnLayout {
        width: page.width
        ColumnLayout {
            Layout.fillWidth: true
            Layout.margins: 12
            spacing: 32
            GroupBox {
                title: qsTr("Playback")
                TextMatcherItem on title {
                    matcher: page.matcher
                }
                Layout.fillWidth: true
                GridLayout {
                    columns: 2
                    anchors.fill: parent
                    Label {
                        Layout.columnSpan: 2
                        text: qsTr("When playback stops, make playhead")
                        TextMatcherItem on text {
                            matcher: page.matcher
                        }
                    }
                    ComboBox {
                        Layout.columnSpan: 2
                        Layout.fillWidth: true
                        textRole: "text"
                        valueRole: "value"
                        model: page.playbackBehaviorModel
                        currentIndex: page.playbackBehavior
                        onCurrentValueChanged: page.playbackBehavior = currentValue
                    }
                    Label {
                        text: qsTr("Playback toggling action")
                        TextMatcherItem on text {
                            matcher: page.matcher
                        }
                    }
                    ComboBox {
                        Layout.fillWidth: true
                        textRole: "text"
                        valueRole: "value"
                        model: page.playbackTogglingActionModel
                        currentIndex: page.playbackTogglingAction
                        onCurrentValueChanged: page.playbackTogglingAction = currentValue
                    }
                    CheckBox {
                        Layout.columnSpan: 2
                        text: qsTr("Stop playback at project end")
                        checked: page.playbackStopAtProjectEnd
                        onToggled: page.playbackStopAtProjectEnd = checked
                        TextMatcherItem on text {
                            matcher: page.matcher
                        }
                    }
                }
            }
            GroupBox {
                title: qsTr("Metronome")
                TextMatcherItem on title {
                    matcher: page.matcher
                }
                Layout.fillWidth: true
                GridLayout {
                    columns: 2
                    anchors.fill: parent
                    CheckBox {
                        Layout.columnSpan: 2
                        text: qsTr("Enable metronome")
                        checked: page.pageHandle.metronomeEnabled
                        onToggled: page.pageHandle.metronomeEnabled = checked
                        TextMatcherItem on text {
                            matcher: page.matcher
                        }
                    }
                    Label {
                        text: qsTr("Metronome gain (dB)")
                        TextMatcherItem on text {
                            matcher: page.matcher
                        }
                    }
                    RowLayout {
                        Layout.fillWidth: true
                        Slider {
                            Layout.fillWidth: true
                            from: SVS.decibelsToPosition(-96) - SVS.decibelsToPosition(0)
                            to: SVS.decibelsToPosition(6) - SVS.decibelsToPosition(0)
                            value: SVS.decibelsToPosition(SVS.gainToDecibels(page.pageHandle.metronomeGain)) - SVS.decibelsToPosition(0)
                            onMoved: page.pageHandle.metronomeGain = SVS.decibelsToGain(SVS.positionToDecibels(value + SVS.decibelsToPosition(0)))
                            ThemedItem.onDoubleClickReset: moved()
                        }
                        DoubleSpinBox {
                            id: metronomeGainSpinBox
                            decimals: 1
                            from: -96
                            to: 6
                            value: SVS.gainToDecibels(page.pageHandle.metronomeGain)
                            onValueModified: page.pageHandle.metronomeGain = SVS.decibelsToGain(value)
                        }
                    }
                    Label {
                        text: qsTr("Metronome pan (%)")
                        TextMatcherItem on text {
                            matcher: page.matcher
                        }
                    }
                    RowLayout {
                        Layout.fillWidth: true
                        Slider {
                            Layout.fillWidth: true
                            from: -1
                            to: 1
                            value: page.pageHandle.metronomePan
                            onMoved: page.pageHandle.metronomePan = value
                            ThemedItem.onDoubleClickReset: moved()
                        }
                        DoubleSpinBox {
                            decimals: 0
                            from: -100
                            to: 100
                            value: Math.round(page.pageHandle.metronomePan * 100)
                            onValueModified: page.pageHandle.metronomePan = value / 100
                        }
                    }
                }
            }
            GroupBox {
                title: qsTr("Buffering")
                TextMatcherItem on title {
                    matcher: page.matcher
                }
                Layout.fillWidth: true
                GridLayout {
                    columns: 2
                    anchors.fill: parent
                    Label {
                        id: readAheadSizeLabel
                        Layout.fillWidth: true
                        wrapMode: Text.WordWrap
                        text: qsTr("Read-ahead buffer size (samples)")
                        TextMatcherItem on text {
                            matcher: page.matcher
                        }
                    }
                    SpinBox {
                        from: 0
                        to: 65535
                        value: page.readAheadSize
                        Accessible.name: readAheadSizeLabel.text
                        onValueModified: page.readAheadSize = value
                    }
                    Label {
                        Layout.columnSpan: 2
                        Layout.fillWidth: true
                        wrapMode: Text.Wrap
                        ThemedItem.foregroundLevel: SVS.FL_Secondary
                        text: qsTr("Read-ahead buffering can prevent audio dropouts when reading audio files from slow storage, such as hard disk drives or network drives. If dropouts persist at the maximum buffer size, consider moving the audio files to another drive.")
                        TextMatcherItem on text {
                            matcher: page.matcher
                        }
                    }
                }
            }
        }
    }
}
