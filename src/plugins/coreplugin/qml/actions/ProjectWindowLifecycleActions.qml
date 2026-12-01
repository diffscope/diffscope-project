// SPDX-FileCopyrightText: Team OpenVPI
// SPDX-License-Identifier: Apache-2.0

import QtQml

import QActionKit

import DiffScope.UIShell
import DiffScope.Core

ActionCollection {
    id: d

    required property ProjectWindowInterface windowHandle

    RuntimeAction {
        actionId: "org.diffscope.core.file.save"
        enabled: d.windowHandle.projectDocumentContext.fileLocker && d.windowHandle.projectDocumentContext.document.transactionController.canAcquireReadLock
        onTriggered: CoreInterface.projectLifecycleScenario.saveProject(d.windowHandle.projectDocumentContext, d.windowHandle.window)
    }

    RuntimeAction {
        actionId: "org.diffscope.core.file.saveAs"
        enabled: d.windowHandle.projectDocumentContext.fileLocker && d.windowHandle.projectDocumentContext.document.transactionController.canAcquireReadLock
        onTriggered: CoreInterface.projectLifecycleScenario.saveProjectAs(d.windowHandle.projectDocumentContext, "", d.windowHandle.window)
    }

    RuntimeAction {
        actionId: "org.diffscope.core.file.saveCopyAs"
        enabled: d.windowHandle.projectDocumentContext.document.transactionController.canAcquireReadLock
        onTriggered: CoreInterface.projectLifecycleScenario.saveProjectCopy(d.windowHandle.projectDocumentContext, "", d.windowHandle.window)
    }
}
