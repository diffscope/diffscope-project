// SPDX-FileCopyrightText: Team OpenVPI
// SPDX-License-Identifier: Apache-2.0

import QtQuick
import QtQuick.Controls
import QtQuick.Layouts

import SVSCraft
import SVSCraft.UIComponents

MessageBoxDialog {
    id: dialog

    required property var optionItems
    required property string fileSummary
    property int selectedIndex: optionItems && optionItems.length > 0 ? 0 : -1

    width: 520
    title: qsTr("Choose How to Open")
    text: title
    textFormat: Text.PlainText
    informativeText: dialog.fileSummary
    icon: SVS.Question
    buttons: dialog.selectedIndex >= 0 ? (SVS.Ok | SVS.Cancel) : SVS.Cancel
    primaryButton: SVS.Ok

    function acceptChoice() {
        if (dialog.selectedIndex >= 0 && dialog.selectedIndex < dialog.optionItems.length) {
            dialog.finish(SVS.Ok)
        }
    }

    content: Frame {
        id: listFrame

        padding: 4
        implicitWidth: 440
        implicitHeight: Math.min(280, optionList.contentHeight) + topPadding + bottomPadding

        ScrollView {
            id: optionScroll

            anchors.fill: parent
            contentWidth: availableWidth

            ListView {
                id: optionList

                clip: true
                model: dialog.optionItems
                currentIndex: dialog.selectedIndex
                spacing: 2
                boundsBehavior: Flickable.StopAtBounds
                keyNavigationEnabled: true
                focus: true
                activeFocusOnTab: true
                Accessible.role: Accessible.List

                onCurrentIndexChanged: {
                    if (currentIndex >= 0 && currentIndex !== dialog.selectedIndex) {
                        dialog.selectedIndex = currentIndex
                    }
                }

                Keys.onReturnPressed: dialog.acceptChoice()
                Keys.onEnterPressed: dialog.acceptChoice()

                delegate: ItemDelegate {
                    id: optionDelegate

                    required property var modelData
                    required property int index

                    width: ListView.view ? ListView.view.width : 0
                    ThemedItem.flat: true
                    highlighted: dialog.selectedIndex === index
                    text: modelData.title
                    Accessible.role: Accessible.ListItem
                    Accessible.description: modelData.description ?? ""

                    onClicked: {
                        optionList.forceActiveFocus()
                        dialog.selectedIndex = index
                    }
                    onDoubleClicked: {
                        optionList.forceActiveFocus()
                        dialog.selectedIndex = index
                        dialog.acceptChoice()
                    }

                    contentItem: ColumnLayout {
                        spacing: 2

                        Text {
                            Layout.fillWidth: true
                            text: optionDelegate.text
                            font: optionDelegate.font
                            wrapMode: Text.Wrap
                            readonly property color baseColor: Theme.foregroundColor(SVS.FL_Primary, optionDelegate.effectiveControlType)
                            color: optionDelegate.down ? Theme.foregroundPressedColorChange.apply(baseColor) :
                                   optionDelegate.hovered ? Theme.foregroundHoveredColorChange.apply(baseColor) :
                                   baseColor
                        }

                        Text {
                            Layout.fillWidth: true
                            visible: text.length > 0
                            text: optionDelegate.modelData.description ?? ""
                            font: optionDelegate.font
                            wrapMode: Text.Wrap
                            readonly property color baseColor: Theme.foregroundColor(SVS.FL_Secondary, optionDelegate.effectiveControlType)
                            color: optionDelegate.down ? Theme.foregroundPressedColorChange.apply(baseColor) :
                                   optionDelegate.hovered ? Theme.foregroundHoveredColorChange.apply(baseColor) :
                                   baseColor
                        }
                    }
                }
            }
        }
    }
}
