// SPDX-FileCopyrightText: Team OpenVPI
// SPDX-License-Identifier: Apache-2.0

import QtQml
import QtQuick
import QtQuick.Controls
import QtQuick.Layouts

import SVSCraft
import SVSCraft.UIComponents

import DiffScope.Core
import DiffScope.Maintenance

ScrollView {
    id: page

    required property QtObject pageHandle
    property bool autoCheckForUpdates: false
    property int updateChannel: ApplicationUpdateChecker.Stable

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
                title: qsTr("Update Settings")
                TextMatcherItem on title { matcher: page.matcher }
                Layout.fillWidth: true

                ColumnLayout {
                    anchors.fill: parent

                    CheckBox {
                        text: qsTr("Check for updates on startup")
                        TextMatcherItem on text { matcher: page.matcher }
                        checked: page.autoCheckForUpdates
                        onClicked: {
                            page.autoCheckForUpdates = checked
                            page.pageHandle.markDirty()
                        }
                    }

                    RowLayout {
                        Label {
                            id: channelLabel
                            text: qsTr("Channel")
                            TextMatcherItem on text { matcher: page.matcher }
                        }
                        ComboBox {
                            Accessible.name: channelLabel.text
                            model: [
                                qsTr("Stable"),
                                qsTr("Beta"),
                                qsTr("Nightly"),
                            ]
                            currentIndex: page.updateChannel
                            onActivated: (index) => {
                                if (page.updateChannel === index)
                                    return
                                page.updateChannel = index
                                page.pageHandle.markDirty()
                            }
                        }
                    }

                    Button {
                        text: qsTr("Clear Skipped Version")
                        TextMatcherItem on text { matcher: page.matcher }
                        enabled: ApplicationUpdateChecker.hasSkippedVersion
                        onClicked: ApplicationUpdateChecker.clearSkippedVersion()
                    }
                }
            }

            Item {
                Layout.fillHeight: true
            }
        }
    }
}
