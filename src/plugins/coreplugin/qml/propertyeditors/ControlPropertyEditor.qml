// SPDX-FileCopyrightText: Team OpenVPI
// SPDX-License-Identifier: Apache-2.0

import QtQml
import QtQuick
import QtQuick.Controls
import QtQuick.Layouts

import SVSCraft
import SVSCraft.UIComponents

import DiffScope.UIShell
import DiffScope.DspxModel.SelectionModel as DspxSelectionModel

PropertyEditorGroupBox {
    id: groupBox
    required property ProjectWindowInterface windowHandle
    required property QtObject propertyMapper
    readonly property bool targetIsTrack: propertyMapper && ("solo" in propertyMapper)
    readonly property int targetCount: {
        const selectionModel = propertyMapper?.selectionModel ?? null
        if (!selectionModel)
            return 0
        if (targetIsTrack) {
            if (selectionModel.selectionType === DspxSelectionModel.SelectionModel.ST_Track)
                return selectionModel.selectedCount
            if (selectionModel.selectionType === DspxSelectionModel.SelectionModel.ST_Clip)
                return selectionModel.clipSelectionModel.clipSequencesWithSelectedItems.length
            return 1
        }
        return selectionModel.selectionType === DspxSelectionModel.SelectionModel.ST_Clip
            ? selectionModel.selectedCount
            : 1
    }
    title: qsTr("Control")
    ColumnLayout {
        id: columnLayout
        width: parent.width
        BooleanPropertyEditorField {
            windowHandle: groupBox.windowHandle
            propertyMapper: groupBox.propertyMapper
            key: "mute"
            label: qsTr("Mute")
            transactionName: groupBox.targetIsTrack
                ? qsTr("Toggling mute for %Ln track(s)", "", groupBox.targetCount)
                : qsTr("Toggling mute for %Ln clip(s)", "", groupBox.targetCount)
        }
        BooleanPropertyEditorField {
            windowHandle: groupBox.windowHandle
            propertyMapper: groupBox.propertyMapper
            visible: groupBox.propertyMapper && ("solo" in groupBox.propertyMapper)
            key: "solo"
            label: qsTr("Solo")
            transactionName: qsTr("Toggling solo for %Ln track(s)", "", groupBox.targetCount)
        }
        DoublePropertyEditorField {
            windowHandle: groupBox.windowHandle
            propertyMapper: groupBox.propertyMapper
            key: "gain"
            label: qsTr("Gain (dB)")
            useSlider: true
            decimals: 2
            from: SVS.decibelsToGain(-96)
            to: SVS.decibelsToGain(6)
            spinBoxValueFromProperty: v => SVS.gainToDecibels(v)
            propertyFromSpinBoxValue: v => SVS.decibelsToGain(v)
            sliderValueFromProperty: v => SVS.decibelsToPosition(SVS.gainToDecibels(v)) - SVS.decibelsToPosition(0)
            propertyFromSliderValue: v => SVS.decibelsToGain(SVS.positionToDecibels(v + SVS.decibelsToPosition(0)))
            transactionName: groupBox.targetIsTrack
                ? qsTr("Editing gain of %Ln track(s)", "", groupBox.targetCount)
                : qsTr("Editing gain of %Ln clip(s)", "", groupBox.targetCount)
        }
        DoublePropertyEditorField {
            windowHandle: groupBox.windowHandle
            propertyMapper: groupBox.propertyMapper
            key: "pan"
            label: qsTr("Pan (%)")
            useSlider: true
            decimals: 0
            from: -1
            to: 1
            spinBoxValueFromProperty: v => v * 100
            propertyFromSpinBoxValue: v => v * 0.01
            transactionName: groupBox.targetIsTrack
                ? qsTr("Editing pan of %Ln track(s)", "", groupBox.targetCount)
                : qsTr("Editing pan of %Ln clip(s)", "", groupBox.targetCount)
        }
    }
}
