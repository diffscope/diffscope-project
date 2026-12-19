// SPDX-FileCopyrightText: Team OpenVPI
// SPDX-License-Identifier: LGPL-3.0-or-later

import QtQml
import QtQuick
import QtQuick.Controls
import QtQuick.Layouts

import SVSCraft
import SVSCraft.UIComponents

import DiffScope.BatchProcess

ScriptPanel {
    id: scriptPanel

    Component {
        DockingPane {
            id: pane

            readonly property double defaultSplitRatio: 2 / 3
            readonly property double minimumSplitRatio: 0.05
            readonly property double maximumSplitRatio: 0.95
            readonly property ButtonGroup orientationButtonGroup: ButtonGroup {}

            property int splitOrientation: Qt.Vertical
            property double splitRatio: defaultSplitRatio
            property bool resultVisible: true

            function syncToolbarState() {
                if (pane.splitOrientation === Qt.Horizontal)
                    horizontalSplitButton.checked = true
                else
                    verticalSplitButton.checked = true
                resultToggleButton.checked = pane.resultVisible
            }

            function loadLayout() {
                try {
                    const layout = scriptPanel.scriptContext.invokeMethod("panel.layout")
                    if (layout && typeof layout === "object") {
                        if (layout.orientation === "horizontal")
                            pane.splitOrientation = Qt.Horizontal
                        else if (layout.orientation === "vertical")
                            pane.splitOrientation = Qt.Vertical
                        if (typeof layout.splitRatio === "number" && Number.isFinite(layout.splitRatio) && layout.splitRatio > 0 && layout.splitRatio < 1)
                            pane.splitRatio = layout.splitRatio
                        if (typeof layout.resultVisible === "boolean")
                            pane.resultVisible = layout.resultVisible
                    }
                } catch (error) {
                    console.warn("Failed to load script execution panel layout:", error)
                }
                pane.syncToolbarState()
                pane.applySplitRatio()
            }

            function saveLayout(patch) {
                try {
                    scriptPanel.scriptContext.invokeMethod("panel.layout", patch)
                } catch (error) {
                    console.warn("Failed to save script execution panel layout:", error)
                }
            }

            function setSplitOrientation(orientation) {
                const changed = pane.splitOrientation !== orientation
                pane.splitOrientation = orientation
                pane.syncToolbarState()
                if (changed)
                    pane.saveLayout({ orientation: orientation === Qt.Horizontal ? "horizontal" : "vertical" })
            }

            function setResultVisible(visible) {
                const changed = pane.resultVisible !== visible
                pane.resultVisible = visible
                pane.syncToolbarState()
                if (changed)
                    pane.saveLayout({ resultVisible: visible })
            }

            function applySplitRatio() {
                if (splitView.resizing)
                    return
                if (!pane.resultVisible) {
                    scriptPane.SplitView.preferredWidth = undefined
                    scriptPane.SplitView.preferredHeight = undefined
                    resultPane.SplitView.preferredWidth = undefined
                    resultPane.SplitView.preferredHeight = undefined
                    return
                }
                const horizontal = splitView.orientation === Qt.Horizontal
                const available = (horizontal ? splitView.width : splitView.height) - Theme.splitterHandleSize
                if (available <= 0)
                    return
                const preferredPrimary = Math.round(available * pane.splitRatio)
                resultPane.SplitView.preferredWidth = undefined
                resultPane.SplitView.preferredHeight = undefined
                if (horizontal) {
                    scriptPane.SplitView.preferredHeight = undefined
                    scriptPane.SplitView.preferredWidth = preferredPrimary
                } else {
                    scriptPane.SplitView.preferredWidth = undefined
                    scriptPane.SplitView.preferredHeight = preferredPrimary
                }
            }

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
                    pane.setResultVisible(true)
                } catch (error) {
                    resultTextArea.text = ""
                    const cause = error?.cause
                    const details = cause
                        ? (cause.name && cause.message ? `${cause.name}: ${cause.message}` : (cause.message || cause.name || error.message))
                        : (error?.message ?? String(error))
                    pane.MessageBox.critical(qsTr("Script Execution Error"), details)
                }
            }

            Component.onCompleted: pane.loadLayout()
            onResultVisibleChanged: pane.applySplitRatio()

            header: ToolBarContainer {
                anchors.fill: parent

                ToolButton {
                    icon.source: "image://fluent-system-icons/play"
                    text: qsTr("Run")
                    onClicked: pane.executeScript()
                }

                ToolBarContainerStretch {}

                ToolButton {
                    id: horizontalSplitButton
                    ButtonGroup.group: pane.orientationButtonGroup
                    icon.source: "image://fluent-system-icons/layout_column_two"
                    text: qsTr("Split Horizontally")
                    display: AbstractButton.IconOnly
                    checkable: true
                    onClicked: pane.setSplitOrientation(Qt.Horizontal)
                }

                ToolButton {
                    id: verticalSplitButton
                    ButtonGroup.group: pane.orientationButtonGroup
                    icon.source: "image://fluent-system-icons/layout_row_two"
                    text: qsTr("Split Vertically")
                    display: AbstractButton.IconOnly
                    checkable: true
                    onClicked: pane.setSplitOrientation(Qt.Vertical)
                }

                ToolBarContainerSeparator {}

                ToolButton {
                    id: resultToggleButton
                    icon.source: pane.splitOrientation === Qt.Horizontal
                        ? "image://fluent-system-icons/panel_right"
                        : "image://fluent-system-icons/panel_bottom"
                    text: pane.resultVisible ? qsTr("Hide Result") : qsTr("Show Result")
                    display: AbstractButton.IconOnly
                    checkable: true
                    onClicked: pane.setResultVisible(!pane.resultVisible)
                }
            }

            contentItem: SplitView {
                id: splitView

                orientation: pane.splitOrientation

                onWidthChanged: {
                    if (orientation === Qt.Horizontal)
                        pane.applySplitRatio()
                }

                onHeightChanged: {
                    if (orientation === Qt.Vertical)
                        pane.applySplitRatio()
                }

                onOrientationChanged: pane.applySplitRatio()

                onResizingChanged: {
                    if (resizing || !pane.resultVisible)
                        return
                    const horizontal = orientation === Qt.Horizontal
                    const primary = horizontal ? scriptPane.width : scriptPane.height
                    const secondary = horizontal ? resultPane.width : resultPane.height
                    const total = primary + secondary
                    if (total <= 0)
                        return
                    const ratio = Math.max(pane.minimumSplitRatio, Math.min(pane.maximumSplitRatio, primary / total))
                    if (Math.abs(ratio - pane.splitRatio) < 1e-6)
                        return
                    pane.splitRatio = ratio
                    pane.saveLayout({ splitRatio: ratio })
                }

                Item {
                    id: scriptPane

                    SplitView.fillWidth: !pane.resultVisible || splitView.orientation === Qt.Vertical
                    SplitView.fillHeight: !pane.resultVisible || splitView.orientation === Qt.Horizontal
                    SplitView.minimumWidth: splitView.orientation === Qt.Horizontal && pane.resultVisible ? Math.min(80, splitView.width / 4) : 0
                    SplitView.minimumHeight: splitView.orientation === Qt.Vertical && pane.resultVisible ? Math.min(60, splitView.height / 4) : 0

                    ScrollView {
                        anchors.fill: parent
                        anchors.margins: 8

                        TextArea {
                            id: scriptTextArea
                            wrapMode: TextEdit.Wrap
                            Accessible.name: qsTr("Script")
                        }
                    }
                }

                Pane {
                    id: resultPane

                    visible: pane.resultVisible
                    ThemedItem.backgroundLevel: SVS.BL_Quaternary
                    padding: 8
                    SplitView.fillWidth: true
                    SplitView.fillHeight: true
                    SplitView.minimumWidth: splitView.orientation === Qt.Horizontal ? Math.min(80, splitView.width / 4) : 0
                    SplitView.minimumHeight: splitView.orientation === Qt.Vertical ? Math.min(80, splitView.height / 4) : 0

                    contentItem: ColumnLayout {
                        spacing: 4

                        RowLayout {
                            Layout.fillWidth: true
                            spacing: 4

                            Label {
                                Layout.fillWidth: true
                                text: qsTr("Result")
                                elide: Text.ElideRight
                            }

                            ToolButton {
                                icon.source: "image://fluent-system-icons/delete_lines"
                                text: qsTr("Clear Result")
                                display: AbstractButton.IconOnly
                                enabled: resultTextArea.length > 0
                                onClicked: resultTextArea.text = ""
                            }

                            ToolButton {
                                icon.source: "image://fluent-system-icons/dismiss"
                                text: qsTr("Hide Result")
                                display: AbstractButton.IconOnly
                                onClicked: pane.setResultVisible(false)
                            }
                        }

                        ScrollView {
                            Layout.fillWidth: true
                            Layout.fillHeight: true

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
    }
}
