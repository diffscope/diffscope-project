// SPDX-FileCopyrightText: Team OpenVPI
// SPDX-License-Identifier: LGPL-3.0-or-later

import QtQml
import QtQuick.Controls

import QActionKit

import DiffScope.UIShell
import DiffScope.BatchProcess

ActionCollection {
    id: root

    required property JavaScriptConsoleAddOn addOn

    RuntimeAction {
        actionId: "org.diffscope.batchprocess.openJavaScriptDebugConsole"
        onTriggered: root.addOn.showConsole()
    }
}
