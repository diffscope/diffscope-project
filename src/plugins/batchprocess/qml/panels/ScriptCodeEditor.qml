// SPDX-FileCopyrightText: Team OpenVPI
// SPDX-License-Identifier: LGPL-3.0-or-later

import QtQml
import QtQuick

import DiffScope.BatchProcess
import DiffScope.JavaScriptEditor

JavaScriptEditor {
    id: editor

    property var theme: ScriptEditorSettings.theme
    property bool completed: false

    showLineNumbers: true
    highlightCurrentLine: true

    function applyTheme() {
        const styles = theme.styles
        const defaultStyle = styles[EditorItem.Default]
        font = Qt.font({ family: theme.fontFamily, pointSize: theme.pointSize })
        setStyle(EditorItem.Default, defaultStyle.foreground, defaultStyle.background,
                 defaultStyle.bold, defaultStyle.italic, defaultStyle.underline)
        for (const key of Object.keys(styles)) {
            const styleId = Number(key)
            if (styleId === EditorItem.Default)
                continue
            const style = styles[key]
            setStyle(styleId, style.foreground, style.background || defaultStyle.background,
                     style.bold, style.italic, style.underline)
        }
        caretColor = theme.colors.caret
        selectionBackgroundColor = theme.colors.selectionBackground
        selectionTextColor = theme.colors.selectionText
        currentLineBackgroundColor = theme.colors.currentLine
        errorMarkerColor = theme.colors.errorMarker
    }

    Component.onCompleted: {
        completed = true
        applyTheme()
    }
    onThemeChanged: {
        if (completed)
            applyTheme()
    }
}
