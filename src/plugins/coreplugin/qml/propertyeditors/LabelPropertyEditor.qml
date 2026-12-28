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
    title: qsTr("Basic")
    ColumnLayout {
        width: parent.width
        MusicTimePropertyEditorField {
            windowHandle: groupBox.windowHandle
            propertyMapper: groupBox.propertyMapper
            key: "position"
            label: qsTr("Position")
            transactionName: qsTr("Moving %Ln label(s)", "", groupBox.itemCount)
        }
        TextPropertyEditorField {
            windowHandle: groupBox.windowHandle
            propertyMapper: groupBox.propertyMapper
            key: "text"
            label: qsTr("Text")
            transactionName: qsTr("Editing %Ln label(s)", "", groupBox.itemCount)
        }
    }
}
