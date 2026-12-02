// SPDX-FileCopyrightText: Team OpenVPI
// SPDX-License-Identifier: Apache-2.0

import QtQml
import QtQuick
import QtQuick.Controls
import QtQuick.Layouts

import SVSCraft
import SVSCraft.UIComponents

import DiffScope.UIShell
import DiffScope.Core

Dialog {
    id: dialog

    property MusicTimeline timeline
    property double tempo
    property int position
    property bool doInsertNew

    readonly property double minTempoBpm: 10
    readonly property double maxTempoBpm: 1000

    title: qsTr("Edit Tempo")

    onAboutToShow: tempoSpinBox.forceActiveFocus()
    onAboutToHide: tapTempoDetector.reset()

    TapTempoDetector {
        id: tapTempoDetector
        minimumBpm: dialog.minTempoBpm
        maximumBpm: dialog.maxTempoBpm
        onTempoDetected: bpm => dialog.tempo = bpm
    }

    GridLayout {
        anchors.fill: parent
        columns: 2
        Label {
            id: tempoLabel
            text: qsTr("Tempo")
        }
        DoubleSpinBox {
            id: tempoSpinBox
            Accessible.labelledBy: tempoLabel
            Accessible.name: tempoLabel.text
            Layout.fillWidth: true
            decimals: 2
            from: dialog.minTempoBpm
            to: dialog.maxTempoBpm
            stepSize: 1.0
            value: dialog.tempo
            onValueModified: () => {
                tapTempoDetector.reset()
                dialog.tempo = value
            }
        }
        Item {

        }
        Button {
            text: qsTr("Tap to Detect Tempo")
            DescriptiveText.toolTip: qsTr("Press the button to the rhythm to detect the tempo. Right-click to cancel.")
            highlighted: tapTempoDetector.active
            onPressed: tapTempoDetector.tap()

            TapHandler {
                acceptedButtons: Qt.RightButton
                onSingleTapped: tapTempoDetector.reset()
            }
        }
        Label {
            id: positionLabel
            text: qsTr("Position")
        }
        MusicTimeSpinBox {
            id: positionSpinBox
            Accessible.labelledBy: positionLabel
            Accessible.name: positionLabel.text
            Layout.fillWidth: true
            timeline: dialog.timeline
            value: dialog.position
            onValueModified: dialog.position = value
        }
        RowLayout {
            Layout.columnSpan: 2
            RadioButton {
                text: qsTr("Modify existing one")
                checked: !dialog.doInsertNew
                onClicked: dialog.doInsertNew = false
            }
            RadioButton {
                text: qsTr("Insert new one")
                checked: dialog.doInsertNew
                onClicked: dialog.doInsertNew = true
            }
        }
    }
    standardButtons: DialogButtonBox.Ok
}
