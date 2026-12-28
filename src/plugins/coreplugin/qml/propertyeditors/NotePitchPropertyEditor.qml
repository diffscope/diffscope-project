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
    title: qsTr("Pitch")

    ColumnLayout {
        width: parent.width

        MusicPitchPropertyEditorField {
            id: pitchField
            windowHandle: groupBox.windowHandle
            propertyMapper: groupBox.propertyMapper
            key: "keyNumber"
            moveNotesOnCommit: true
            label: qsTr("Pitch")
            from: 0
            to: 127
            positionHint: groupBox.propertyMapper?.position === undefined ? -1 : (groupBox.propertyMapper.position + (groupBox.windowHandle?.projectDocumentContext.document.selectionModel.noteSelectionModel.noteSequenceWithSelectedItems?.singingClip.start ?? 0))
            transactionName: qsTr("Editing pitch of %Ln note(s)", "", pitchField.placementNotes.length)
        }

        IntegerPropertyEditorField {
            windowHandle: groupBox.windowHandle
            propertyMapper: groupBox.propertyMapper
            key: "centShift"
            label: qsTr("Cent shift")
            from: -50
            to: 50
            transactionName: qsTr("Editing cent shift of %Ln note(s)", "", groupBox.itemCount)
            useSlider: true
        }
    }
}
