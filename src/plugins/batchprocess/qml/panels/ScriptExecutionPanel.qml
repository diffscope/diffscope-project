// SPDX-FileCopyrightText: Team OpenVPI
// SPDX-License-Identifier: LGPL-3.0-or-later

import QtQml
import QtQuick
import QtQuick.Controls
import QtQuick.Layouts

import SVSCraft.UIComponents

import DiffScope.BatchProcess

ScriptPanel {
    id: scriptPanel

    Component {
        DockingPane {
            id: pane

            function executeScript() {
                try {
                    const response = scriptPanel.scriptContext.invokeMethod("execute", {
                        script: scriptTextArea.text
                    })
                    if (response === undefined || response === null || !("result" in response) || response.result === undefined) {
                        resultTextArea.text = "undefined"
                    } else {
                        resultTextArea.text = JSON.stringify(response.result, null, 2)
                    }
                } catch (error) {
                    resultTextArea.text = ""
                    const cause = error?.cause
                    const details = cause
                        ? (cause.name && cause.message ? `${cause.name}: ${cause.message}` : (cause.message || cause.name || error.message))
                        : (error?.message ?? String(error))
                    pane.MessageBox.critical(qsTr("Script Execution Error"), details)
                }
            }

            header: Item {
                anchors.fill: parent

                RowLayout {
                    anchors.fill: parent

                    ToolButton {
                        icon.source: "image://fluent-system-icons/play"
                        text: qsTr("Execute")
                        display: AbstractButton.IconOnly
                        onClicked: pane.executeScript()
                    }

                    ToolButton {
                        icon.source: "image://fluent-system-icons/delete"
                        text: qsTr("Clear Result")
                        display: AbstractButton.IconOnly
                        onClicked: resultTextArea.text = ""
                    }

                    Item {
                        Layout.fillWidth: true
                    }
                }
            }

            contentItem: ColumnLayout {
                ScrollView {
                    Layout.fillWidth: true
                    Layout.fillHeight: true
                    Layout.preferredHeight: 0

                    TextArea {
                        id: scriptTextArea
                        wrapMode: TextEdit.Wrap
                        Accessible.name: qsTr("Script")
                    }
                }

                ScrollView {
                    Layout.fillWidth: true
                    Layout.fillHeight: true
                    Layout.preferredHeight: 0

                    TextArea {
                        id: resultTextArea
                        readOnly: true
                        wrapMode: TextEdit.Wrap
                        Accessible.name: qsTr("Result")
                    }
                }
            }
        }
    }
}
