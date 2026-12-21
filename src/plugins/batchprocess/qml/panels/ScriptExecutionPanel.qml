// SPDX-FileCopyrightText: Team OpenVPI
// SPDX-License-Identifier: LGPL-3.0-or-later

import QtQml
import QtQuick
import QtQuick.Controls
import QtQuick.Layouts

import SVSCraft
import SVSCraft.UIComponents

import DiffScope.BatchProcess
import DiffScope.JavaScriptEditor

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

            function formatErrorText(error) {
                if (!error)
                    return String(error)
                if (typeof error.diagnosticText === "string" && error.diagnosticText.length > 0)
                    return error.diagnosticText
                if (error.cause && typeof error.cause.diagnosticText === "string" && error.cause.diagnosticText.length > 0)
                    return error.cause.diagnosticText

                const target = error.cause || error
                const name = typeof target.name === "string" ? target.name : ""
                let message = typeof target.message === "string" ? target.message : String(target)
                if (name && name !== "Error")
                    message = message.length > 0 ? `${name}: ${message}` : name
                if (!message)
                    message = typeof error.message === "string" ? error.message : String(error)

                const parts = [message]
                const fileUrl = target.fileName ?? error.fileName ?? ""
                const lineNumber = Number(target.lineNumber ?? error.lineNumber ?? 0)
                let location = ""
                if (fileUrl)
                    location = lineNumber > 0 ? `${fileUrl}:${lineNumber}` : String(fileUrl)
                else if (lineNumber > 0)
                    location = `<anonymous>:${lineNumber}`
                if (location && !message.includes(location))
                    parts.push(qsTr("Location: %1").arg(location))

                const stackTrace = Array.isArray(target.stackTrace) ? target.stackTrace : (Array.isArray(error.stackTrace) ? error.stackTrace : [])
                if (stackTrace.length > 0) {
                    for (const frame of stackTrace) {
                        const functionName = typeof frame.functionName === "string" ? frame.functionName : ""
                        const source = typeof frame.fileUrl === "string" && frame.fileUrl.length > 0 ? frame.fileUrl : "<anonymous>"
                        let text = `${functionName}@${source}`
                        if (frame.line > 0)
                            text += `:${frame.line}`
                        parts.push(text)
                    }
                } else {
                    const stack = typeof target.stack === "string" ? target.stack : (typeof error.stack === "string" ? error.stack : "")
                    if (stack && stack !== message)
                        parts.push(stack)
                }
                return parts.join("\n")
            }

            function errorLineFromError(error) {
                const stackTrace = Array.isArray(error?.stackTrace)
                    ? error.stackTrace
                    : (Array.isArray(error?.cause?.stackTrace) ? error.cause.stackTrace : [])
                for (const frame of stackTrace) {
                    if (!frame.functionName && !frame.fileUrl) {
                        const line = Number(frame.line)
                        return Number.isSafeInteger(line) && line > 0 ? line - 1 : -1
                    }
                }
                return -1
            }

            function executeScript() {
                try {
                    const response = scriptPanel.scriptContext.invokeMethod("execute", {
                        script: scriptEditor.text
                    })
                    resultEditor.mode = EditorItem.Json
                    if (response === undefined || response === null || !("result" in response) || response.result === undefined) {
                        resultEditor.text = "undefined"
                    } else {
                        resultEditor.text = JSON.stringify(response.result, null, 2) ?? "undefined"
                    }
                    scriptEditor.errorLines = []
                    pane.setResultVisible(true)
                } catch (error) {
                    resultEditor.mode = EditorItem.PlainText
                    resultEditor.text = formatErrorText(error)
                    const errorLine = errorLineFromError(error)
                    scriptEditor.errorLines = errorLine >= 0 ? [errorLine] : []
                    pane.setResultVisible(true)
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
                    icon.source: "image://fluent-system-icons/settings"
                    text: qsTr("Editor Settings")
                    display: AbstractButton.IconOnly
                    onClicked: editorSettingsDialog.open()
                }

                ToolBarContainerSeparator {}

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

            ScriptEditorSettingsDialog {
                id: editorSettingsDialog
                parent: pane.Overlay.overlay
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

                    ColumnLayout {
                        anchors.fill: parent
                        spacing: 4

                        Flow {
                            Layout.fillWidth: true
                            Layout.margins: 8
                            Layout.bottomMargin: 0
                            spacing: 4

                            Label {
                                text: qsTr("Script")
                                width: Math.min(implicitWidth, parent.width)
                                height: undoButton.height
                                elide: Text.ElideRight
                                verticalAlignment: Text.AlignVCenter
                            }

                            ToolButton {
                                id: undoButton
                                icon.source: "image://fluent-system-icons/arrow_undo"
                                text: qsTr("Undo")
                                display: AbstractButton.IconOnly
                                enabled: scriptEditor.canUndo
                                onClicked: scriptEditor.undo()
                            }

                            ToolButton {
                                icon.source: "image://fluent-system-icons/arrow_redo"
                                text: qsTr("Redo")
                                display: AbstractButton.IconOnly
                                enabled: scriptEditor.canRedo
                                onClicked: scriptEditor.redo()
                            }

                            ToolButton {
                                icon.source: "image://fluent-system-icons/cut"
                                text: qsTr("Cut")
                                display: AbstractButton.IconOnly
                                enabled: scriptEditor.hasSelection
                                onClicked: scriptEditor.cut()
                            }

                            ToolButton {
                                icon.source: "image://fluent-system-icons/copy"
                                text: qsTr("Copy")
                                display: AbstractButton.IconOnly
                                enabled: scriptEditor.hasSelection
                                onClicked: scriptEditor.copy()
                            }

                            ToolButton {
                                icon.source: "image://fluent-system-icons/clipboard_paste"
                                text: qsTr("Paste")
                                display: AbstractButton.IconOnly
                                onClicked: scriptEditor.paste()
                            }

                            ToolButton {
                                icon.source: "image://fluent-system-icons/square_hint"
                                text: qsTr("Select All")
                                display: AbstractButton.IconOnly
                                enabled: scriptEditor.text.length > 0
                                onClicked: scriptEditor.selectAll()
                            }
                        }

                        ScriptCodeEditor {
                            id: scriptEditor
                            Layout.fillWidth: true
                            Layout.fillHeight: true
                            Accessible.name: qsTr("Script")
                        }
                    }
                }

                Item {
                    id: resultPane

                    visible: pane.resultVisible
                    SplitView.fillWidth: true
                    SplitView.fillHeight: true
                    SplitView.minimumWidth: splitView.orientation === Qt.Horizontal ? Math.min(80, splitView.width / 4) : 0
                    SplitView.minimumHeight: splitView.orientation === Qt.Vertical ? Math.min(80, splitView.height / 4) : 0

                    ColumnLayout {
                        anchors.fill: parent
                        spacing: 4

                        GridLayout {
                            Layout.fillWidth: true
                            Layout.margins: 8
                            Layout.bottomMargin: 0
                            columns: width >= resultTitle.implicitWidth + copyResultButton.implicitWidth + selectResultButton.implicitWidth + resultActions.implicitWidth + 3 * columnSpacing ? 2 : 1
                            columnSpacing: 4
                            rowSpacing: 4

                            Flow {
                                Layout.fillWidth: true
                                spacing: 4

                                Label {
                                    id: resultTitle
                                    text: qsTr("Result")
                                    width: Math.min(implicitWidth, parent.width)
                                    height: copyResultButton.height
                                    elide: Text.ElideRight
                                    verticalAlignment: Text.AlignVCenter
                                }

                                ToolButton {
                                    id: copyResultButton
                                    icon.source: "image://fluent-system-icons/copy"
                                    text: qsTr("Copy")
                                    display: AbstractButton.IconOnly
                                    enabled: resultEditor.hasSelection
                                    onClicked: resultEditor.copy()
                                }

                                ToolButton {
                                    id: selectResultButton
                                    icon.source: "image://fluent-system-icons/square_hint"
                                    text: qsTr("Select All")
                                    display: AbstractButton.IconOnly
                                    enabled: resultEditor.text.length > 0
                                    onClicked: resultEditor.selectAll()
                                }
                            }

                            RowLayout {
                                id: resultActions
                                Layout.fillWidth: false
                                Layout.alignment: Qt.AlignRight | Qt.AlignTop
                                spacing: 4

                                ToolButton {
                                    icon.source: "image://fluent-system-icons/delete_lines"
                                    text: qsTr("Clear Result")
                                    display: AbstractButton.IconOnly
                                    enabled: resultEditor.text.length > 0
                                    onClicked: {
                                        resultEditor.text = ""
                                        scriptEditor.errorLines = []
                                    }
                                }

                                ToolButton {
                                    icon.source: "image://fluent-system-icons/dismiss"
                                    text: qsTr("Hide Result")
                                    display: AbstractButton.IconOnly
                                    onClicked: pane.setResultVisible(false)
                                }
                            }
                        }

                        ScriptCodeEditor {
                            id: resultEditor
                            Layout.fillWidth: true
                            Layout.fillHeight: true
                            mode: EditorItem.Json
                            readOnly: true
                            Accessible.name: qsTr("Result")
                        }
                    }
                }
            }
        }
    }
}
