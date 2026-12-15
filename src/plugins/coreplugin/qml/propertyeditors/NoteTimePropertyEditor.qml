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
    title: qsTr("Time")

    ColumnLayout {
        width: parent.width

        MusicTimeOffsetPropertyEditorField {
            windowHandle: groupBox.windowHandle
            propertyMapper: groupBox.propertyMapper
            key: "position"
            moveNotesOnCommit: true
            label: qsTr("Onset position (relative to clip)")
            transactionName: qsTr("Editing onset position")
        }

        MusicTimeOffsetPropertyEditorField {
            windowHandle: groupBox.windowHandle
            propertyMapper: groupBox.propertyMapper
            key: "length"
            label: qsTr("Duration")
            from: 1
            transactionName: qsTr("Editing duration")
        }
    }
}
