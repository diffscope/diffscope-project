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

Dialog {
    id: dialog

    property var draft: ScriptEditorSettings.theme
    property string errorText
    readonly property int styleId: styleCombo.currentValue ?? EditorItem.Default
    readonly property var currentStyle: draft.styles[styleId]
    readonly property var baseStyle: draft.styles[EditorItem.Default]
    readonly property int colorPickerFlags: SVS.CM_ColorSpecRgb
        | SVS.CM_ColorSpecHsv
        | SVS.CM_ColorSpecHsl
        | SVS.CM_Hex
        | SVS.CM_AxisChangeable
        | SVS.CM_Eyedropper
        | SVS.CM_NativeColorDialog

    title: qsTr("Script Editor Settings")
    modal: true
    closePolicy: Popup.CloseOnEscape
    width: parent ? Math.min(680, Math.max(0, parent.width - 32)) : 680
    height: parent ? Math.min(620, Math.max(0, parent.height - 32)) : 620
    anchors.centerIn: parent

    function setThemeValue(key, value) {
        const theme = Object.assign({}, draft)
        theme[key] = value
        draft = theme
    }

    function setStyleValue(key, value) {
        const styles = Object.assign({}, draft.styles)
        const style = Object.assign({}, currentStyle)
        style[key] = value
        styles[styleId] = style
        setThemeValue("styles", styles)
    }

    function setColor(key, value) {
        const colors = Object.assign({}, draft.colors)
        colors[key] = value.toString()
        setThemeValue("colors", colors)
    }

    function save() {
        errorText = ScriptEditorSettings.save(draft)
        if (errorText.length === 0)
            accept()
    }

    onAboutToShow: {
        draft = ScriptEditorSettings.theme
        errorText = ""
    }

    contentItem: ColumnLayout {
        spacing: 12

        ScrollView {
            id: settingsScroll
            Layout.fillWidth: true
            Layout.fillHeight: true
            contentWidth: availableWidth

            ColumnLayout {
                width: settingsScroll.availableWidth
                spacing: 8

                RowLayout {
                    Layout.fillWidth: true

                    Label {
                        text: qsTr("Font")
                    }

                    ComboBox {
                        readonly property list<string> families: ScriptEditorSettings.fontFamilies
                        Layout.fillWidth: true
                        model: families
                        currentIndex: families.indexOf(dialog.draft.fontFamily)
                        Accessible.name: qsTr("Font family")
                        onActivated: dialog.setThemeValue("fontFamily", currentText)
                    }

                    Label {
                        text: qsTr("Size")
                    }

                    SpinBox {
                        from: 6
                        to: 72
                        value: dialog.draft.pointSize
                        Accessible.name: qsTr("Font size")
                        onValueModified: dialog.setThemeValue("pointSize", value)
                    }
                }

                TabBar {
                    id: tabs
                    Layout.fillWidth: true

                    TabButton { text: qsTr("Styles") }
                    TabButton { text: qsTr("Editor Colors") }
                }

                StackLayout {
                    Layout.fillWidth: true
                    currentIndex: tabs.currentIndex

                    GridLayout {
                        columns: 2
                        rowSpacing: 8
                        columnSpacing: 12

                        Label {
                            text: qsTr("Style")
                        }

                        ComboBox {
                            id: styleCombo
                            Layout.fillWidth: true
                            textRole: "name"
                            valueRole: "style"
                            Accessible.name: qsTr("Style")
                            model: [
                                { name: qsTr("Default"), style: EditorItem.Default },
                                { name: qsTr("Comment"), style: EditorItem.Comment },
                                { name: qsTr("Line Comment"), style: EditorItem.LineComment },
                                { name: qsTr("Documentation Comment"), style: EditorItem.DocComment },
                                { name: qsTr("Number"), style: EditorItem.Number },
                                { name: qsTr("Keyword"), style: EditorItem.Keyword },
                                { name: qsTr("Double-Quoted String"), style: EditorItem.DoubleQuotedString },
                                { name: qsTr("Single-Quoted String"), style: EditorItem.SingleQuotedString },
                                { name: qsTr("Unterminated String"), style: EditorItem.StringEol },
                                { name: qsTr("Regular Expression"), style: EditorItem.Regex },
                                { name: qsTr("Documentation Line Comment"), style: EditorItem.DocLineComment },
                                { name: qsTr("Secondary Keyword"), style: EditorItem.SecondaryKeyword },
                                { name: qsTr("Global Class"), style: EditorItem.GlobalClass },
                                { name: qsTr("Template String"), style: EditorItem.TemplateString },
                                { name: qsTr("Escape Sequence"), style: EditorItem.EscapeSequence },
                                { name: qsTr("Line Number"), style: EditorItem.LineNumber },
                            ]
                        }

                        Label {
                            text: qsTr("Foreground")
                        }

                        ColorComboBox {
                            Layout.fillWidth: true
                            Accessible.name: qsTr("Foreground Color")
                            flags: dialog.colorPickerFlags
                            color: dialog.currentStyle.foreground
                            onColorChanged: {
                                if (dialog.currentStyle && !Qt.colorEqual(color, dialog.currentStyle.foreground))
                                    dialog.setStyleValue("foreground", color.toString())
                            }
                        }

                        Label {
                            text: qsTr("Background")
                        }

                        RowLayout {
                            CheckBox {
                                text: qsTr("Use default background")
                                visible: dialog.styleId !== EditorItem.Default
                                checked: dialog.currentStyle.background === ""
                                onToggled: dialog.setStyleValue("background", checked ? "" : dialog.baseStyle.background)
                            }

                            ColorComboBox {
                                Layout.fillWidth: true
                                Accessible.name: qsTr("Background Color")
                                flags: dialog.colorPickerFlags
                                enabled: dialog.currentStyle.background !== ""
                                color: dialog.currentStyle.background || dialog.baseStyle.background
                                onColorChanged: {
                                    if (dialog.currentStyle && dialog.currentStyle.background !== "" && !Qt.colorEqual(color, dialog.currentStyle.background))
                                        dialog.setStyleValue("background", color.toString())
                                }
                            }
                        }

                        Label {
                            text: qsTr("Font style")
                        }

                        RowLayout {
                            CheckBox {
                                text: qsTr("Bold")
                                checked: dialog.currentStyle.bold
                                onToggled: dialog.setStyleValue("bold", checked)
                            }
                            CheckBox {
                                text: qsTr("Italic")
                                checked: dialog.currentStyle.italic
                                onToggled: dialog.setStyleValue("italic", checked)
                            }
                            CheckBox {
                                text: qsTr("Underline")
                                checked: dialog.currentStyle.underline
                                onToggled: dialog.setStyleValue("underline", checked)
                            }
                        }
                    }

                    ColumnLayout {
                        spacing: 8

                        Repeater {
                            model: [
                                { key: "caret", name: qsTr("Caret") },
                                { key: "selectionBackground", name: qsTr("Selection Background") },
                                { key: "selectionText", name: qsTr("Selected Text") },
                                { key: "currentLine", name: qsTr("Current Line") },
                                { key: "errorMarker", name: qsTr("Error Marker") },
                            ]

                            delegate: RowLayout {
                                required property var modelData
                                Layout.fillWidth: true

                                Label {
                                    Layout.fillWidth: true
                                    text: modelData.name
                                }

                                ColorComboBox {
                                    Accessible.name: modelData.name
                                    flags: dialog.colorPickerFlags
                                    color: dialog.draft.colors[modelData.key]
                                    onColorChanged: {
                                        if (modelData && !Qt.colorEqual(color, dialog.draft.colors[modelData.key]))
                                            dialog.setColor(modelData.key, color)
                                    }
                                }
                            }
                        }
                    }
                }
            }
        }

        Label {
            text: qsTr("Preview")
        }

        ScriptCodeEditor {
            Layout.fillWidth: true
            Layout.preferredHeight: Math.max(120, dialog.availableHeight * 0.5)
            theme: dialog.draft
            readOnly: true
            Accessible.name: qsTr("Preview")
            text: [
                "/** Format numeric values. */",
                "/// Example output",
                "/* Build a list of values. */",
                "// Include an escape sequence.",
                "const values = [1, 2.5, 42];",
                "const label = \"Value\\n\" + 'total';",
                "const pattern = /\\d+/g;",
                "const result = Array.from(values).map(String);",
                "console.log(`${label}: ${result}`, pattern);",
                "",
                "let invalid = \"Unterminated string",
                ""
            ].join("\n")
            errorLines: [10]
        }

        Label {
            Layout.fillWidth: true
            visible: dialog.errorText.length > 0
            color: Theme.errorColor
            text: dialog.errorText
            wrapMode: Text.Wrap
        }
    }

    footer: DialogButtonBox {
        defaultButton: saveButton

        Button {
            text: qsTr("Restore Defaults")
            DialogButtonBox.buttonRole: DialogButtonBox.ResetRole
            onClicked: {
                dialog.draft = ScriptEditorSettings.defaultTheme
                dialog.errorText = ""
            }
        }

        Button {
            text: qsTranslate("QPlatformTheme", "Cancel")
            DialogButtonBox.buttonRole: DialogButtonBox.RejectRole
        }

        Button {
            id: saveButton
            text: qsTranslate("QPlatformTheme", "OK")
            DialogButtonBox.buttonRole: DialogButtonBox.ActionRole
            DialogButton.layoutRole: DialogButton.AcceptRole
            DialogButton.emphasis: DialogButton.Primary
            onClicked: dialog.save()
        }
    }
}
