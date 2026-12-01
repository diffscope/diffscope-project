// SPDX-FileCopyrightText: Team OpenVPI
// SPDX-License-Identifier: Apache-2.0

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
    property bool useCustomFont
    property string fontFamily
    property string fontStyle
    property int projectWindowTitleBarStyle
    property int uiBehavior
    property int graphicsBehavior
    property bool animationEnabled
    property real animationSpeedRatio

    onUseCustomFontChanged: if (started) pageHandle.markDirty()
    onFontFamilyChanged: if (started) pageHandle.markDirty()
    onFontStyleChanged: if (started) pageHandle.markDirty()
    onProjectWindowTitleBarStyleChanged: if (started) pageHandle.markDirty()
    onUiBehaviorChanged: if (started) pageHandle.markDirty()
    onGraphicsBehaviorChanged: if (started) pageHandle.markDirty()
    onAnimationEnabledChanged: if (started) pageHandle.markDirty()
    onAnimationSpeedRatioChanged: if (started) pageHandle.markDirty()

    anchors.fill: parent
    contentWidth: availableWidth

    readonly property TextMatcher matcher: TextMatcher {}

    ColumnLayout {
        width: page.width
        ColumnLayout {
            Layout.fillWidth: true
            Layout.margins: 12
            spacing: 32
            GroupBox {
                title: qsTr("Font")
                TextMatcherItem on title { matcher: page.matcher }
                Layout.fillWidth: true
                ColumnLayout {
                    anchors.fill: parent
                    RowLayout {
                        Layout.fillWidth: true
                        CheckBox {
                            text: qsTr("Use custom font")
                            TextMatcherItem on text { matcher: page.matcher }
                            checked: page.useCustomFont
                            onClicked: page.useCustomFont = checked
                        }
                        ComboBox {
                            enabled: page.useCustomFont
                            readonly property list<string> families: page.pageHandle.fontFamilies()
                            model: families
                            currentIndex: families.indexOf(page.fontFamily)
                            onCurrentTextChanged: page.fontFamily = currentText
                            Layout.fillWidth: true
                        }
                        ComboBox {
                            enabled: page.useCustomFont
                            readonly property list<string> styles: page.pageHandle.fontStyles(page.fontFamily)
                            model: styles
                            currentIndex: styles.indexOf(page.fontStyle)
                            onCurrentTextChanged: page.fontStyle = currentText
                        }
                    }
                    Label {
                        ThemedItem.foregroundLevel: SVS.FL_Secondary
                        Layout.fillWidth: true
                        wrapMode: Text.Wrap
                        text: qsTr("You may need to restart %1 for font changes to take full effect.").arg(Application.displayName)
                    }
                }
            }
            GroupBox {
                title: qsTr("User Interface")
                TextMatcherItem on title { matcher: page.matcher }
                Layout.fillWidth: true
                ColumnLayout {
                    anchors.fill: parent
                    CheckBox {
                        text: qsTr("Enable custom title bar")
                        TextMatcherItem on text { matcher: page.matcher }
                        checked: page.uiBehavior & BehaviorPreference.UB_Frameless
                        onClicked: {
                            if (checked) {
                                page.uiBehavior |= BehaviorPreference.UB_Frameless
                            } else {
                                page.uiBehavior &= ~BehaviorPreference.UB_Frameless
                            }
                        }
                    }
                    Label {
                        ThemedItem.foregroundLevel: SVS.FL_Secondary
                        Layout.fillWidth: true
                        wrapMode: Text.Wrap
                        text: qsTr("Windows where custom title bar has been enabled require reopening to enable native title bar.")
                    }
                    GridLayout {
                        Layout.leftMargin: 22
                        visible: Qt.platform.os !== "osx" && Qt.platform.os !== "macos"
                        columns: 2
                        rowSpacing: 12
                        columnSpacing: 12
                        Label {
                            text: qsTr("Title bar style")
                            TextMatcherItem on text { matcher: page.matcher }
                            enabled: page.uiBehavior & BehaviorPreference.UB_Frameless
                        }
                        RowLayout {
                            ComboBox {
                                enabled: page.uiBehavior & BehaviorPreference.UB_Frameless
                                model: [qsTr("Classic"), qsTr("Cupertino"), qsTr("Simple")]
                                currentIndex: page.projectWindowTitleBarStyle
                                onActivated: page.projectWindowTitleBarStyle = currentIndex
                            }
                            Label {
                                text: qsTr("Menu bar is hidden in Cupertino style")
                                ThemedItem.foregroundLevel: SVS.FL_Secondary
                                visible: page.projectWindowTitleBarStyle === BehaviorPreference.TS_MacOS
                            }
                        }
                        Label {
                            text: qsTr("Place system buttons on")
                            TextMatcherItem on text { matcher: page.matcher }
                            enabled: (page.uiBehavior & BehaviorPreference.UB_Frameless) && page.projectWindowTitleBarStyle !== BehaviorPreference.TS_Windows
                        }
                        ComboBox {
                            enabled: (page.uiBehavior & BehaviorPreference.UB_Frameless) && page.projectWindowTitleBarStyle !== BehaviorPreference.TS_Windows
                            model: [qsTr("Right"), qsTr("Left")]
                            currentIndex: page.uiBehavior & BehaviorPreference.UB_UseLeftSystemButton ? 1 : 0
                            onActivated: {
                                if (currentIndex === 1) {
                                    page.uiBehavior |= BehaviorPreference.UB_UseLeftSystemButton
                                } else {
                                    page.uiBehavior &= ~BehaviorPreference.UB_UseLeftSystemButton
                                }
                            }
                        }
                    }
                    CheckBox {
                        Layout.leftMargin: 22
                        visible: Qt.platform.os !== "osx" && Qt.platform.os !== "macos"
                        text: qsTr("Merge menu bar and title bar")
                        TextMatcherItem on text { matcher: page.matcher }
                        enabled: (page.uiBehavior & BehaviorPreference.UB_Frameless) && page.projectWindowTitleBarStyle !== BehaviorPreference.TS_MacOS
                        checked: page.uiBehavior & BehaviorPreference.UB_MergeMenuAndTitleBar
                        onClicked: {
                            if (checked) {
                                page.uiBehavior |= BehaviorPreference.UB_MergeMenuAndTitleBar
                            } else {
                                page.uiBehavior &= ~BehaviorPreference.UB_MergeMenuAndTitleBar
                            }
                        }
                    }
                    CheckBox {
                        Layout.leftMargin: 22
                        visible: Qt.platform.os === "linux"
                        text: qsTr("Use Global Menu When Available")
                        TextMatcherItem on text { matcher: page.matcher }
                        enabled: page.projectWindowTitleBarStyle !== BehaviorPreference.TS_MacOS
                        checked: page.projectWindowTitleBarStyle === BehaviorPreference.TS_MacOS
                                 || !(page.uiBehavior & BehaviorPreference.UB_DisableGlobalMenu)
                        onClicked: {
                            if (checked) {
                                page.uiBehavior &= ~BehaviorPreference.UB_DisableGlobalMenu
                            } else {
                                page.uiBehavior |= BehaviorPreference.UB_DisableGlobalMenu
                            }
                        }
                    }
                    CheckBox {
                        text: qsTr("Show full path in the title bar of project window")
                        TextMatcherItem on text { matcher: page.matcher }
                        checked: page.uiBehavior & BehaviorPreference.UB_FullPath
                        onClicked: {
                            if (checked) {
                                page.uiBehavior |= BehaviorPreference.UB_FullPath
                            } else {
                                page.uiBehavior &= ~BehaviorPreference.UB_FullPath
                            }
                        }
                    }
                }
            }
            GroupBox {
                title: qsTr("Graphics")
                TextMatcherItem on title { matcher: page.matcher }
                Layout.fillWidth: true
                ColumnLayout {
                    anchors.fill: parent
                    RowLayout {
                        CheckBox {
                            text: qsTr("Enable hardware acceleration")
                            TextMatcherItem on text { matcher: page.matcher }
                            checked: page.graphicsBehavior & BehaviorPreference.GB_Hardware
                            onClicked: {
                                if (checked) {
                                    page.graphicsBehavior |= BehaviorPreference.GB_Hardware
                                } else {
                                    page.graphicsBehavior &= ~BehaviorPreference.GB_Hardware
                                }
                            }
                        }
                        Label {
                            ThemedItem.foregroundLevel: SVS.FL_Secondary
                            text: qsTr("(Restart required)")
                        }
                    }
                    RowLayout {
                        CheckBox {
                            text: qsTr("Enable antialiasing")
                            TextMatcherItem on text { matcher: page.matcher }
                            checked: page.graphicsBehavior & BehaviorPreference.GB_Antialiasing
                            onClicked: {
                                if (checked) {
                                    page.graphicsBehavior |= BehaviorPreference.GB_Antialiasing
                                } else {
                                    page.graphicsBehavior &= ~BehaviorPreference.GB_Antialiasing
                                }
                            }
                        }
                        Label {
                            ThemedItem.foregroundLevel: SVS.FL_Secondary
                            text: qsTr("(Restart required)")
                        }
                    }
                }
            }
            GroupBox {
                title: qsTr("Animation")
                TextMatcherItem on title { matcher: page.matcher }
                Layout.fillWidth: true
                ColumnLayout {
                    anchors.fill: parent
                    CheckBox {
                        text: qsTr("Enable animation")
                        TextMatcherItem on text { matcher: page.matcher }
                        checked: page.animationEnabled
                        onClicked: page.animationEnabled = checked
                    }
                    RowLayout {
                        enabled: page.animationEnabled
                        Label {
                            text: qsTr("Animation speed ratio")
                            TextMatcherItem on text { matcher: page.matcher }
                        }
                        DoubleSpinBox {
                            decimals: 0
                            from: 10
                            to: 1000
                            value: page.animationSpeedRatio * 100
                            onValueModified: page.animationSpeedRatio = value / 100.0
                            textFromValue: function(value, decimals, locale) {
                                return value + "%"
                            }
                            valueFromText: function(text, locale) {
                                return parseInt(text.replace("%", ""))
                            }
                        }
                    }
                }
            }
        }
    }
}
