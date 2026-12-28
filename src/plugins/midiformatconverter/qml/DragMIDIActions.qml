// SPDX-FileCopyrightText: Team OpenVPI
// SPDX-License-Identifier: Apache-2.0

pragma ComponentBehavior: Bound

import QtQuick
import QtQuick.Controls

import QActionKit

import SVSCraft.UIComponents

ActionCollection {
    id: root

    required property QtObject addOn

    ActionItem {
        actionId: "org.diffscope.midiformatconverter.dragMIDI"

        ToolButton {
            id: button

            text: button.ActionInstantiator.text
            icon.source: "image://fluent-system-icons/din_connector"
            display: AbstractButton.TextBesideIcon
            enabled: root.addOn?.canDrag ?? false
            DescriptiveText.toolTip: qsTr("Drag the selected tracks, clips, or notes to another application as a MIDI file.")

            DragHandler {
                target: null
                enabled: button.enabled
                onActiveChanged: {
                    if (active)
                        root.addOn.startDrag(button)
                }
            }
        }
    }
}
