// SPDX-FileCopyrightText: Team OpenVPI
// SPDX-License-Identifier: Apache-2.0

import QtQml

import QActionKit

import DiffScope.UIShell
import DiffScope.Core

ActionCollection {
    id: d

    required property ProjectLifecycleAddOn addOn

    RuntimeAction {
        actionId: "org.diffscope.core.file.new"
        onTriggered: d.addOn.newProject()
    }

    RuntimeAction {
        actionId: "org.diffscope.core.file.newFromTemplate"
        onTriggered: d.addOn.newProjectFromTemplate()
    }

    RuntimeAction {
        actionId: "org.diffscope.core.file.open"
        onTriggered: d.addOn.openProject()
    }
}
