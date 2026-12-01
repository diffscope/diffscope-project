// SPDX-FileCopyrightText: Team OpenVPI
// SPDX-License-Identifier: Apache-2.0

import QtQml
import QtQuick
import QtQuick.Controls

import SVSCraft.UIComponents
import SVSCraft.UIComponents.impl

import QActionKit

import DiffScope.UIShell
import DiffScope.Core

ActionCollection {
    id: d

    required property ProjectWindowInterface windowHandle
    property Window window: windowHandle?.window ?? null
    readonly property QtObject statusContext: window?.StatusTextContext.statusContext ?? null

    ActionItem {
        actionId: "org.diffscope.core.statusText"
        Label {
            text: d.statusContext?.text ?? ""
            TapHandler {
                enabled: Boolean(d.statusContext?.contextObject)
                onSingleTapped: () => {
                    d.statusContext?.contextObject?._diffscope_statusTipTriggered()
                }
            }
            HoverHandler {
                id: hoverHandler
                enabled: Boolean(d.statusContext?.contextObject)
                cursorShape: Qt.PointingHandCursor
            }
            DescriptiveText.activated: hoverHandler.hovered
            DescriptiveText.toolTip: qsTr("Click to show details")
        }
    }

}
