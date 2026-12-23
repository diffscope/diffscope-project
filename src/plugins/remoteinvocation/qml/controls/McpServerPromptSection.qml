// SPDX-FileCopyrightText: Team OpenVPI
// SPDX-License-Identifier: GPL-3.0-only

import QtQml
import QtQuick
import QtQuick.Controls
import QtQuick.Layouts

import SVSCraft
import SVSCraft.UIComponents

ColumnLayout {
    id: root

    property string promptText
    property int textAreaHeight: 220
    property TextMatcher matcher: null

    spacing: 8

    RowLayout {
        Layout.fillWidth: true

        Label {
            Layout.fillWidth: true
            wrapMode: Text.Wrap
            text: qsTr("Copy the following prompt to your AI agent.")
            TextMatcherItem on text { matcher: root.matcher }
        }

        ToolButton {
            text: qsTr("Copy Prompt")
            icon.source: "image://fluent-system-icons/copy"
            display: AbstractButton.IconOnly
            onClicked: {
                promptTextArea.selectAll()
                promptTextArea.copy()
                promptTextArea.deselect()
            }
        }
    }

    ScrollView {
        id: promptScrollView
        Layout.fillWidth: true
        Layout.preferredHeight: root.textAreaHeight
        contentWidth: availableWidth
        clip: true

        TextArea {
            id: promptTextArea
            width: promptScrollView.availableWidth
            readOnly: true
            selectByMouse: true
            wrapMode: TextEdit.Wrap
            Accessible.name: qsTr("AI agent prompt")
            text: root.promptText
        }
    }
}
