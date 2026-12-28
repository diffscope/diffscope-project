// SPDX-FileCopyrightText: Team OpenVPI
// SPDX-License-Identifier: Apache-2.0

import QtQuick
import QtQuick.Controls
import QtQuick.Layouts

import SVSCraft.UIComponents

ScrollView {
    id: page

    required property QtObject pageHandle
    required property list<string> encodingNames
    property alias encodingIndex: encoding.currentIndex

    anchors.fill: parent
    contentWidth: availableWidth

    ColumnLayout {
        width: page.availableWidth

        RowLayout {
            Layout.fillWidth: true
            Layout.margins: 12

            Label {
                id: encodingLabel

                text: qsTr("Text encoding")
                wrapMode: Text.Wrap
            }
            ComboBox {
                id: encoding

                Layout.fillWidth: true
                model: page.encodingNames
                Accessible.name: encodingLabel.text
                onActivated: page.pageHandle.markDirty()
            }
        }
    }
}
