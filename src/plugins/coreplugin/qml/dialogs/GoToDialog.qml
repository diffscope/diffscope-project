// SPDX-FileCopyrightText: Team OpenVPI
// SPDX-License-Identifier: Apache-2.0

pragma ValueTypeBehavior: Addressable

import QtQml
import QtQuick
import QtQuick.Controls
import QtQuick.Layouts

import SVSCraft
import SVSCraft.UIComponents

import DiffScope.UIShell as UIShell
import DiffScope.Core
import DiffScope.DspxProject as DspxProject

Dialog {
    id: dialog

    enum Mode {
        MusicPosition,
        AbsoluteTime,
        RelativeMusicTime,
        RelativeDuration
    }

    required property UIShell.ProjectWindow hostWindow
    required property DspxProject.ProjectTimeline projectTimeline
    required property int originPosition

    property int mode: GoToDialog.MusicPosition
    property bool backward: false
    property var timeMapping: readTimeMapping()

    readonly property MusicTimeline timeline: projectTimeline?.musicTimeline ?? null
    readonly property bool relative: mode === GoToDialog.RelativeMusicTime || mode === GoToDialog.RelativeDuration
    readonly property bool clockTime: mode === GoToDialog.AbsoluteTime || mode === GoToDialog.RelativeDuration
    readonly property int maximumPosition: 2147483647 - 1
    readonly property int maximumClockTime: 2147483647
    readonly property var target: resolveTarget()
    readonly property string targetText: target?.text ?? ""
    readonly property point popupPosition: hostWindow
                                          ? UIShell.DialogPositioner.position(Qt.size(hostWindow.width, hostWindow.height),
                                                                              Qt.size(implicitWidth, implicitHeight), hostWindow.popupTopMarginHint)
                                          : Qt.point(0, 0)

    title: qsTr("Go To")
    parent: hostWindow?.contentItem ?? null
    x: popupPosition.x
    y: popupPosition.y
    focus: true

    function readTimeMapping(): var {
        if (!timeline)
            return null
        const originTime = timeline.create(0, 0, originPosition)
        return {
            originText: originTime.toString(),
            originMillisecond: originTime.millisecond,
            maximumMillisecond: timeline.create(0, 0, maximumPosition).millisecond
        }
    }

    function formatClockTime(milliseconds: double): string {
        return milliseconds <= maximumClockTime ? new longTime(Math.floor(milliseconds)).toString() : ""
    }

    function enteredValue(spinBox: SpinBox): int {
        const text = spinBox.displayText
        if (text.length === 0)
            return -1
        const value = spinBox.valueFromText(text, spinBox.locale)
        return value >= spinBox.from && value <= spinBox.to && text === spinBox.textFromValue(value, spinBox.locale) ? value : -1
    }

    function resolveTarget(): var {
        const mapping = timeMapping
        if (!timeline || !mapping)
            return null

        const spinBox = clockTime ? clockSpinBox : relative ? musicOffsetSpinBox : musicPositionSpinBox
        const amount = enteredValue(spinBox)
        if (amount < 0)
            return null

        const origin = clockTime ? mapping.originMillisecond : originPosition
        const maximum = clockTime ? mapping.maximumMillisecond : maximumPosition
        const requested = relative ? origin + (backward ? -amount : amount) : amount
        if (requested > maximum)
            return null
        const bounded = Math.max(0, requested)
        const destination = clockTime ? timeline.create(bounded) : timeline.create(0, 0, bounded)
        if (!destination.valid)
            return null

        const musicText = destination.toString()
        const clockText = formatClockTime(destination.millisecond)
        return {
            position: destination.totalTick,
            text: clockText ? qsTr("%1 · %2").arg(musicText).arg(clockText) : musicText,
            beforeStart: requested < 0
        }
    }

    onAboutToShow: {
        mode = projectTimeline.timecodeFormat === DspxProject.ProjectTimeline.AbsoluteTime
               ? GoToDialog.AbsoluteTime : GoToDialog.MusicPosition
        const spinBox = clockTime ? clockSpinBox : musicPositionSpinBox
        spinBox.forceActiveFocus()
    }

    onAccepted: {
        if (target)
            projectTimeline.goTo(target.position)
    }

    Connections {
        target: dialog.timeline
        function onChanged() {
            dialog.timeMapping = dialog.readTimeMapping()
        }
    }

    GridLayout {
        anchors.fill: parent
        columns: 2
        columnSpacing: 12
        rowSpacing: 8

        Label {
            id: modeLabel
            text: qsTr("Jump method")
        }

        ComboBox {
            Layout.fillWidth: true
            Accessible.labelledBy: modeLabel
            Accessible.name: modeLabel.text
            model: [
                { text: qsTr("Music Position") },
                { text: qsTr("Absolute Time") },
                { text: qsTr("Relative Music Time") },
                { text: qsTr("Relative Duration") }
            ]
            textRole: "text"
            currentIndex: dialog.mode
            onActivated: (index) => dialog.mode = index
            implicitContentWidthPolicy: ComboBox.WidestText
        }

        Label {
            visible: dialog.relative
            text: qsTr("Starting position")
        }

        Label {
            visible: dialog.relative
            text: dialog.timeMapping?.originText ?? ""
        }

        Label {
            visible: dialog.relative
            text: qsTr("Direction")
        }

        RowLayout {
            visible: dialog.relative

            RadioButton {
                text: qsTr("Forward")
                checked: !dialog.backward
                onClicked: dialog.backward = false
            }

            RadioButton {
                text: qsTr("Backward")
                checked: dialog.backward
                onClicked: dialog.backward = true
            }
        }

        Label {
            id: timeLabel
            text: dialog.relative ? qsTr("Offset") : qsTr("Position")
        }

        StackLayout {
            Layout.fillWidth: true
            currentIndex: dialog.clockTime ? 2 : dialog.relative ? 1 : 0

            MusicTimeSpinBox {
                id: musicPositionSpinBox
                Accessible.labelledBy: timeLabel
                Accessible.name: timeLabel.text
                timeline: dialog.timeline
                value: dialog.originPosition
                to: dialog.maximumPosition
            }

            MusicTimeOffsetSpinBox {
                id: musicOffsetSpinBox
                Accessible.labelledBy: timeLabel
                Accessible.name: timeLabel.text
            }

            SpinBox {
                id: clockSpinBox
                Accessible.labelledBy: timeLabel
                Accessible.name: timeLabel.text
                to: dialog.maximumClockTime
                value: dialog.relative ? 0 : Math.min(to, Math.floor(dialog.timeline?.create(0, 0, dialog.originPosition).millisecond ?? 0))
                validator: LongTimeValidator {}
                textFromValue: (value) => dialog.formatClockTime(value)
                valueFromText: (text) => new longTime(text).totalMillisecond
            }
        }

        Label {
            visible: dialog.targetText.length > 0
            text: qsTr("Target position")
        }

        Label {
            visible: dialog.targetText.length > 0
            text: dialog.targetText
        }

        Annotation {
            Layout.columnSpan: 2
            Layout.fillWidth: true
            visible: dialog.target?.beforeStart ?? false
            ThemedItem.controlType: SVS.CT_Warning
            label: qsTr("The offset extends before the project start. The target has been adjusted to the start.")
        }
    }

    footer: DialogButtonBox {
        defaultButton: jumpButton

        Button {
            id: jumpButton
            text: qsTr("Jump")
            enabled: !!dialog.target
            DialogButtonBox.buttonRole: DialogButtonBox.AcceptRole
            DialogButton.emphasis: DialogButton.Primary
        }
    }
}
