// SPDX-FileCopyrightText: Team OpenVPI
// SPDX-License-Identifier: Apache-2.0

import QtQml
import QtQuick
import QtQuick.Controls
import QtQuick.Layouts

import SVSCraft
import SVSCraft.UIComponents

import DiffScope.UIShell

PropertyEditorGroupBox {
    id: groupBox
    required property ProjectWindowInterface windowHandle
    required property QtObject propertyMapper
    readonly property int itemCount: propertyMapper?.selectionModel?.selectedCount ?? 0
    title: qsTr("Time")

    ColumnLayout {
        width: parent.width

        MusicTimeOffsetPropertyEditorField {
            id: onsetField
            windowHandle: groupBox.windowHandle
            propertyMapper: groupBox.propertyMapper
            key: "position"
            moveNotesOnCommit: true
            label: qsTr("Onset position (relative to clip)")
            transactionName: qsTr("Editing onset position of %Ln note(s)", "", onsetField.placementNotes.length)
        }

        MusicTimeOffsetPropertyEditorField {
            windowHandle: groupBox.windowHandle
            propertyMapper: groupBox.propertyMapper
            key: "length"
            label: qsTr("Duration")
            from: 1
            transactionName: qsTr("Editing duration of %Ln note(s)", "", groupBox.itemCount)
        }
    }
}
