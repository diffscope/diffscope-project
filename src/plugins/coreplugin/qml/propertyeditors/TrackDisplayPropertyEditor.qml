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
    readonly property int targetCount: {
        const selectionModel = propertyMapper?.selectionModel ?? null
        if (!selectionModel)
            return 0
        if (selectionModel.selectionType === DspxSelectionModel.SelectionModel.ST_Track)
            return selectionModel.selectedCount
        if (selectionModel.selectionType === DspxSelectionModel.SelectionModel.ST_Clip)
            return selectionModel.clipSelectionModel.clipSequencesWithSelectedItems.length
        return 1
    }
    title: qsTr("Display")
    ColumnLayout {
        id: columnLayout
        width: parent.width
        IntegerPropertyEditorField {
            windowHandle: groupBox.windowHandle
            propertyMapper: groupBox.propertyMapper
            key: "height"
            label: qsTr("View height")
            from: 40
            transactionName: qsTr("Resizing %Ln track(s)", "", groupBox.targetCount)
        }
    }
}
