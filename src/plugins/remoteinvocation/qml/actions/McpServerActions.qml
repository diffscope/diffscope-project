// SPDX-FileCopyrightText: Team OpenVPI
// SPDX-License-Identifier: GPL-3.0-only

pragma ComponentBehavior: Bound

import QtQml
import QtQuick
import QtQuick.Controls

import QActionKit

import SVSCraft
import SVSCraft.UIComponents

import DiffScope.Core

ActionCollection {
    id: root

    required property QtObject server
    required property ActionWindowInterfaceBase windowHandle

    ActionItem {
        actionId: "org.diffscope.remoteinvocation.mcp.status"
        ToolButton {
            text: root.server.statusText
            icon.source: "image://fluent-system-icons/" + root.server.statusIcon
            icon.color: {
                if (root.server.statusIcon === "mcp_error")
                    return Theme.errorColor
                if (root.server.statusIcon === "mcp")
                    return Theme.foregroundPrimaryColor
                return Theme.foregroundSecondaryColor
            }
            display: AbstractButton.IconOnly
            Accessible.description: qsTr("Open MCP server settings.")
            onClicked: CoreInterface.execSettingsDialog("org.diffscope.remoteinvocation.McpServer", root.windowHandle.window)
        }
    }
}
