// SPDX-FileCopyrightText: Team OpenVPI
// SPDX-License-Identifier: Apache-2.0

import QtQml
import QtQuick
import QtQuick.Controls

import QActionKit

import SVSCraft.UIComponents

import DiffScope.UIShell
import DiffScope.Core

ActionCollection {
    id: d

    required property ViewVisibilityAddOn addOn
    readonly property Window window: addOn?.windowHandle.window ?? null

    RuntimeAction {
        actionId: "org.diffscope.core.view.showMenuBar"
        visible: Qt.platform.os !== "osx" && Qt.platform.os !== "macos"
        enabled: visible && d.window !== null && !d.window.usingGlobalMenu
                 && BehaviorPreference.projectWindowTitleBarStyle !== BehaviorPreference.TS_MacOS
        checkable: true
        checked: d.window?.menuBar?.alwaysVisible ?? false
        onTriggered: trigger => d.addOn.toggleVisibility(ViewVisibilityAddOn.MenuBar, trigger.requestedChecked)
    }

    RuntimeAction {
        actionId: "org.diffscope.core.view.showToolBar"
        checkable: true
        checked: d.window?.toolBar?.visible ?? false
        onTriggered: trigger => d.addOn.toggleVisibility(ViewVisibilityAddOn.ToolBar, trigger.requestedChecked)
    }

    RuntimeAction {
        actionId: "org.diffscope.core.view.showStatusBar"
        checkable: true
        checked: d.window?.statusBar?.visible ?? false
        onTriggered: trigger => d.addOn.toggleVisibility(ViewVisibilityAddOn.StatusBar, trigger.requestedChecked)
    }

}
