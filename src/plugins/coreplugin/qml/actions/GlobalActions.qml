// SPDX-FileCopyrightText: Team OpenVPI
// SPDX-License-Identifier: Apache-2.0

import QtQml
import QtQuick
import QtQuick.Controls

import SVSCraft.UIComponents
import SVSCraft.UIComponents.impl

import ChorusKit.AppCore

import QActionKit

import DiffScope.UIShell
import DiffScope.Core

ActionCollection {
    id: d

    required property ActionWindowInterfaceBase windowHandle

    RuntimeAction {
        actionId: "org.diffscope.core.documentations"
        onTriggered: () => {

        }
    }

    RuntimeAction {
        actionId: "org.diffscope.core.settings"
        onTriggered: CoreInterface.execSettingsDialog("", d.windowHandle.window)
    }

    RuntimeAction {
        actionId: "org.diffscope.core.plugins"
        onTriggered: CoreInterface.execPluginsDialog(d.windowHandle.window)
    }

    RuntimeAction {
        actionId: "org.diffscope.core.notificationList"
        onTriggered: CoreInterface.execNotificationListDialog(d.windowHandle.window)
    }

    RuntimeAction {
        actionId: "org.diffscope.core.showHomeWindow"
        onTriggered: () => {
            CoreInterface.showHome()
        }
    }

    RuntimeAction {
        actionId: "org.diffscope.core.exit"
        onTriggered: () => {
            RuntimeInterface.exitApplicationGracefully()
        }
    }

    RuntimeAction {
        actionId: "org.diffscope.core.aboutApp"
        onTriggered: CoreInterface.execAboutAppDialog(d.windowHandle.window)
    }

    RuntimeAction {
        actionId: "org.diffscope.core.aboutQt"
        onTriggered: CoreInterface.execAboutQtDialog(d.windowHandle.window)
    }

    RuntimeAction {
        actionId: "org.diffscope.core.runDspxInspector"
        readonly property Component inspectorComponent: DspxInspectorDialog {
        }
        onTriggered: {
            const w = d.windowHandle.window
            const inspector = inspectorComponent.createObject()
            inspector.pos = Qt.point(w.x + 0.5 * (w.width - inspector.width), w.y + 0.5 * (w.height - inspector.height))
            inspector.exec()
        }
    }
}
