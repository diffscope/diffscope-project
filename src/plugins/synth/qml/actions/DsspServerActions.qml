// SPDX-FileCopyrightText: Team OpenVPI
// SPDX-License-Identifier: LGPL-3.0-or-later

pragma ComponentBehavior: Bound

import QtQml
import QtQuick
import QtQuick.Controls

import QActionKit

import SVSCraft
import SVSCraft.UIComponents

import DiffScope.UIShell
import DiffScope.Core

ActionCollection {
    id: root

    required property QtObject server
    required property ActionWindowInterfaceBase windowHandle

    ActionItem {
        actionId: "org.diffscope.synth.dssp.statusMenuItem"
        MenuItem {
            enabled: false
            text: root.server?.statusMenuText ?? ""
        }
    }

    RuntimeAction {
        actionId: "org.diffscope.synth.dssp.start"
        enabled: root.server?.canStart ?? false
        onTriggered: root.server.start()
    }

    RuntimeAction {
        actionId: "org.diffscope.synth.dssp.stop"
        enabled: root.server?.canStop ?? false
        onTriggered: root.server.stop()
    }

    RuntimeAction {
        actionId: "org.diffscope.synth.dssp.restart"
        enabled: root.server?.canRestart ?? false
        onTriggered: root.server.restart()
    }

    RuntimeAction {
        actionId: "org.diffscope.synth.dssp.settings"
        onTriggered: CoreInterface.execSettingsDialog("org.diffscope.synth.DsspServer", root.windowHandle.window)
    }

    ActionItem {
        actionId: "org.diffscope.synth.dssp.status"
        ToolButton {
            id: statusButton
            text: root.server?.statusText ?? ""
            icon.source: "image://fluent-system-icons/" + root.server.statusIcon
            icon.color: {
                if (root.server.statusIcon === "dssp_error")
                    return Theme.errorColor
                if (root.server.statusIcon === "dssp")
                    return Theme.foregroundPrimaryColor
                return Theme.foregroundSecondaryColor
            }
            display: AbstractButton.IconOnly
            Accessible.description: qsTr("Show DiffSinger Synthesis Program controls")
            onClicked: serverMenu.popup(statusButton, mirrored ? width - serverMenu.width : 0, -serverMenu.implicitHeight)

            ActionMenu {
                id: serverMenu
                MenuActionInstantiator {
                    target: serverMenu
                    actionId: "org.diffscope.synth.dssp"
                    context: root.windowHandle.actionContext
                    menuComponent: ActionMenu {}
                    separatorComponent: MenuSeparator {}
                }
            }
        }
    }
}
