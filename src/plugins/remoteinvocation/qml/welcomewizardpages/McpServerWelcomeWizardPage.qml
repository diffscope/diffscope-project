// SPDX-FileCopyrightText: Team OpenVPI
// SPDX-License-Identifier: GPL-3.0-only

import QtQml
import QtQuick
import QtQuick.Controls
import QtQuick.Layouts

import SVSCraft.UIComponents

import DiffScope.UIShell
import DiffScope.Core
import DiffScope.RemoteInvocation

WelcomeWizardPage {
    id: page

    title: qsTr("MCP Server")
    description: qsTr("Allow AI agents to access %1 and assist with project editing.").arg(Application.displayName)
    iconSource: "image://fluent-system-icons/mcp?style=regular"

    McpServerWelcomeWizardPageHelper {
        id: helper
    }

    ColumnLayout {
        anchors.centerIn: parent
        spacing: 12

        Switch {
            Layout.alignment: Qt.AlignHCenter
            text: qsTr("Enable MCP server")
            checked: helper.enabled
            onToggled: helper.enabled = checked
        }

        ColumnLayout {
            visible: helper.enabled
            Layout.alignment: Qt.AlignHCenter
            Layout.preferredWidth: 640
            spacing: 8

            McpServerPromptSection {
                Layout.fillWidth: true
                promptText: helper.promptText
                textAreaHeight: 176
            }
        }

        Button {
            Layout.alignment: Qt.AlignHCenter
            text: qsTr("More Options...")
            onClicked: Qt.callLater(() => {
                page.forceActiveFocus()
                CoreInterface.execSettingsDialog("org.diffscope.remoteinvocation.McpServer", page.Window.window)
            })
        }
    }
}
