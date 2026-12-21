// SPDX-FileCopyrightText: Team OpenVPI
// SPDX-License-Identifier: LGPL-3.0-or-later

import QtQuick
import QtQuick.Controls

FocusScope {
    id: root

    implicitWidth: 480
    implicitHeight: 320
    clip: true

    property alias text: editor.text
    property alias mode: editor.mode
    property alias readOnly: editor.readOnly
    property alias font: editor.font
    property alias showLineNumbers: editor.showLineNumbers
    property alias highlightCurrentLine: editor.highlightCurrentLine
    property alias tabWidth: editor.tabWidth
    property alias indentWithSpaces: editor.indentWithSpaces
    property alias caretColor: editor.caretColor
    property alias selectionBackgroundColor: editor.selectionBackgroundColor
    property alias selectionTextColor: editor.selectionTextColor
    property alias currentLineBackgroundColor: editor.currentLineBackgroundColor
    property alias errorMarkerColor: editor.errorMarkerColor
    property alias errorLines: editor.errorLines
    property alias verticalScrollBarPolicy: editor.verticalScrollBarPolicy
    property alias horizontalScrollBarPolicy: editor.horizontalScrollBarPolicy
    property alias verticalScrollPosition: editor.verticalScrollPosition
    readonly property alias verticalScrollMaximum: editor.verticalScrollMaximum
    readonly property alias verticalScrollPageSize: editor.verticalScrollPageSize
    property alias horizontalScrollPosition: editor.horizontalScrollPosition
    readonly property alias horizontalScrollMaximum: editor.horizontalScrollMaximum
    readonly property alias horizontalScrollPageSize: editor.horizontalScrollPageSize
    readonly property alias cursorPosition: editor.cursorPosition
    readonly property alias cursorLine: editor.cursorLine
    readonly property alias cursorColumn: editor.cursorColumn
    readonly property alias selectedText: editor.selectedText
    readonly property alias modified: editor.modified
    readonly property alias canUndo: editor.canUndo
    readonly property alias canRedo: editor.canRedo
    readonly property alias hasSelection: editor.hasSelection

    readonly property EditorItem editorItem: editor
    readonly property ScrollBar verticalScrollBar: vbar
    readonly property ScrollBar horizontalScrollBar: hbar

    signal selectionChanged()
    signal verticalScrollRangeChanged()
    signal horizontalScrollRangeChanged()

    function setStyle(style, foreground, background, bold, italic, underline) {
        editor.setStyle(style, foreground, background,
                        bold === undefined ? false : bold,
                        italic === undefined ? false : italic,
                        underline === undefined ? false : underline)
    }

    function setRawStyle(style, foreground, background, bold, italic, underline) {
        editor.setRawStyle(style, foreground, background,
                           bold === undefined ? false : bold,
                           italic === undefined ? false : italic,
                           underline === undefined ? false : underline)
    }

    function setCursorPosition(line, column) {
        editor.setCursorPosition(line, column === undefined ? 0 : column)
    }

    function setSelection(anchor, caret) {
        editor.setSelection(anchor, caret)
    }

    function scrollToLine(line) {
        editor.scrollToLine(line)
    }

    function ensureCursorVisible() {
        editor.ensureCursorVisible()
    }

    function undo() {
        editor.undo()
    }

    function redo() {
        editor.redo()
    }

    function cut() {
        editor.cut()
    }

    function copy() {
        editor.copy()
    }

    function paste() {
        editor.paste()
    }

    function selectAll() {
        editor.selectAll()
    }

    function lineCount() {
        return editor.lineCount()
    }

    function characterCount() {
        return editor.characterCount()
    }

    function sendMessage(message, wParam, lParam) {
        return editor.sendMessage(message,
                                  wParam === undefined ? 0 : wParam,
                                  lParam === undefined ? 0 : lParam)
    }

    EditorItem {
        id: editor
        anchors.fill: parent
        focus: true
        activeFocusOnTab: true
        onSelectionChanged: root.selectionChanged()
        onVerticalScrollRangeChanged: root.verticalScrollRangeChanged()
        onHorizontalScrollRangeChanged: root.horizontalScrollRangeChanged()
    }

    ScrollBar {
        id: vbar
        orientation: Qt.Vertical
        width: implicitWidth
        anchors.top: parent.top
        anchors.right: parent.right
        anchors.bottom: hbar.visible ? hbar.top : parent.bottom
        anchors.margins: 2
        visible: editor.verticalScrollBarPolicy === Qt.ScrollBarAlwaysOn
                 || (editor.verticalScrollBarPolicy === Qt.ScrollBarAsNeeded && editor.verticalScrollMaximum > 0)
        size: Math.min(1, editor.verticalScrollPageSize / Math.max(editor.verticalScrollMaximum + editor.verticalScrollPageSize, 1))
        onPositionChanged: {
            if (pressed) {
                const total = editor.verticalScrollMaximum + editor.verticalScrollPageSize
                if (total > 0)
                    editor.verticalScrollPosition = Math.round(position * total)
            }
        }
    }

    Binding {
        target: vbar
        property: "position"
        value: editor.verticalScrollMaximum > 0
               ? editor.verticalScrollPosition / Math.max(editor.verticalScrollMaximum + editor.verticalScrollPageSize, 1)
               : 0
        when: !vbar.pressed
        restoreMode: Binding.RestoreNone
    }

    ScrollBar {
        id: hbar
        orientation: Qt.Horizontal
        height: implicitHeight
        anchors.left: parent.left
        anchors.right: vbar.visible ? vbar.left : parent.right
        anchors.bottom: parent.bottom
        anchors.margins: 2
        anchors.leftMargin: editor.textAreaLeft
        visible: editor.horizontalScrollBarPolicy === Qt.ScrollBarAlwaysOn
                 || (editor.horizontalScrollBarPolicy === Qt.ScrollBarAsNeeded && editor.horizontalScrollMaximum > 0)
        size: editor.horizontalScrollMaximum > 0
              ? editor.horizontalScrollPageSize / (editor.horizontalScrollMaximum + editor.horizontalScrollPageSize)
              : 1
        onPositionChanged: {
            if (pressed) {
                const total = editor.horizontalScrollMaximum + editor.horizontalScrollPageSize
                if (total > 0)
                    editor.horizontalScrollPosition = Math.round(position * total)
            }
        }
    }

    Binding {
        target: hbar
        property: "position"
        value: editor.horizontalScrollMaximum > 0
               ? editor.horizontalScrollPosition / Math.max(editor.horizontalScrollMaximum + editor.horizontalScrollPageSize, 1)
               : 0
        when: !hbar.pressed
        restoreMode: Binding.RestoreNone
    }
}
