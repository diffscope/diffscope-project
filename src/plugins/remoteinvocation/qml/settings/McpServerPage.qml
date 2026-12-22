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

                ColumnLayout {
                    anchors.fill: parent

                    RowLayout {
                        Layout.fillWidth: true

                        Label {
                            Layout.fillWidth: true
                            wrapMode: Text.Wrap
                            text: qsTr("Copy the following prompt to your AI agent.")
                            TextMatcherItem on text { matcher: page.matcher }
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

                    TextArea {
                        id: promptTextArea
                        Layout.fillWidth: true
                        Layout.preferredHeight: 220
                        readOnly: true
                        selectByMouse: true
                        wrapMode: TextEdit.Wrap
                        Accessible.name: qsTr("AI agent prompt")
                        text: "Help me set up DiffScope in your environment through MCP.\n\n"
                              + "Details for this machine:\n"
                              + "- MCP endpoint: http://127.0.0.1:" + page.port + "/mcp\n"
                              + "- Skills available at: " + page.pageHandle.skillsDirectory() + "\n\n"
                              + "In your MCP configuration, create a server entry named \"diffscope\" with user-level scope that points to the endpoint above. It uses HTTP transport and exposes DiffScope batch processing methods as tools. The DiffScope application has to be running with its MCP server turned on.\n\n"
                              + "Make the skills at the path above available in the skill directory your harness reads, so you can use their guidance when working with DiffScope.\n\n"
                              + "After the setup, confirm that the server responds and that its tool list is available. If your harness has no facility for self-configuration or local command execution, walk me through setting it up by hand instead."
                    }
                }
            }
        }
    }
}
