// SPDX-FileCopyrightText: Team OpenVPI
// SPDX-License-Identifier: GPL-3.0-only

import QtQml
import QtQuick
import QtQuick.Controls
import QtQuick.Layouts

import SVSCraft
import SVSCraft.UIComponents

ScrollView {
    id: page

    required property QtObject pageHandle
    property bool started: false
    property bool mcpEnabled: false
    property int port: 1

    onMcpEnabledChanged: if (started) pageHandle.markDirty()
    onPortChanged: if (started) pageHandle.markDirty()

    anchors.fill: parent
    contentWidth: availableWidth

    readonly property TextMatcher matcher: TextMatcher {}

    ColumnLayout {
        width: page.width

        ColumnLayout {
            Layout.fillWidth: true
            Layout.margins: 12

            GroupBox {
                title: qsTr("MCP Server")
                Layout.fillWidth: true
                TextMatcherItem on title { matcher: page.matcher }

                ColumnLayout {
                    anchors.fill: parent

                    CheckBox {
                        text: qsTr("Enable MCP server")
                        checked: page.mcpEnabled
                        TextMatcherItem on text { matcher: page.matcher }
                        onToggled: page.mcpEnabled = checked
                    }

                    Label {
                        Layout.fillWidth: true
                        ThemedItem.foregroundLevel: SVS.FL_Secondary
                        wrapMode: Text.Wrap
                        text: qsTr("The server allows local MCP clients to invoke batch processing methods.")
                        TextMatcherItem on text { matcher: page.matcher }
                    }

                    GridLayout {
                        Layout.fillWidth: true
                        columns: 2

                        Label {
                            id: portLabel
                            text: qsTr("Port")
                            TextMatcherItem on text { matcher: page.matcher }
                        }
                        SpinBox {
                            from: 1
                            to: 65535
                            value: page.port
                            Accessible.labelledBy: portLabel
                            Accessible.name: portLabel.text
                            onValueModified: page.port = value
                        }

                        Label {
                            id: urlLabel
                            text: qsTr("Server URL")
                            TextMatcherItem on text { matcher: page.matcher }
                        }
                        TextField {
                            Layout.fillWidth: true
                            readOnly: true
                            text: "http://127.0.0.1:" + page.port + "/mcp"
                            Accessible.labelledBy: urlLabel
                            Accessible.name: urlLabel.text
                        }
                    }
                }
            }

            GroupBox {
                title: qsTr("AI Agent")
                Layout.fillWidth: true
                TextMatcherItem on title { matcher: page.matcher }

                McpServerPromptSection {
                    anchors.fill: parent
                    matcher: page.matcher
                    promptText: page.pageHandle.promptText(page.port)
                }
            }
        }
    }
}
