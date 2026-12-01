// SPDX-FileCopyrightText: Team OpenVPI
// SPDX-License-Identifier: Apache-2.0

import QtQml
import QtQuick
import QtQuick.Controls

import QActionKit

import DiffScope.UIShell
import DiffScope.Core
import DiffScope.DspxProject as DspxProject

ActionCollection {
    id: d

    required property InsertItemAddOn addOn
    readonly property ProjectWindowInterface windowHandle: addOn?.windowHandle ?? null
    readonly property QtObject transactionController: windowHandle?.projectDocumentContext.document?.transactionController ?? null
    readonly property DspxProject.InsertItemScenario insertItemScenario: windowHandle?.insertItemScenario ?? null

    RuntimeAction {
        actionId: "org.diffscope.core.insert.addTrack"
        enabled: d.transactionController?.canBeginTransaction === true
        onTriggered: insertItemScenario.addTrack()
    }

    RuntimeAction {
        actionId: "org.diffscope.core.insert.insertTrack"
        enabled: d.transactionController?.canBeginTransaction === true && d.transactionController.canAcquireReadLock
        onTriggered: insertItemScenario.insertTrack(d.windowHandle.window)
    }

    RuntimeAction {
        actionId: "org.diffscope.core.insert.insertLabel"
        enabled: d.transactionController?.canBeginTransaction === true && d.transactionController.canAcquireReadLock
        onTriggered: insertItemScenario.insertLabel(d.windowHandle.window, d.windowHandle.projectTimeline)
    }

    RuntimeAction {
        actionId: "org.diffscope.core.insert.insertSingingClip"
        enabled: d.transactionController?.canBeginTransaction === true && d.transactionController.canAcquireReadLock
        onTriggered: insertItemScenario.insertSingingClip(d.windowHandle.window, d.windowHandle.projectTimeline)
    }

    RuntimeAction {
        actionId: "org.diffscope.core.insert.insertNote"
        enabled: d.transactionController?.canBeginTransaction === true && d.transactionController.canAcquireReadLock
                 && Boolean(d.windowHandle?.projectDocumentContext.document.selectionModel.noteSelectionModel.noteSequenceWithSelectedItems)
        onTriggered: insertItemScenario.insertNote(d.windowHandle.window, d.windowHandle.projectTimeline)
    }
}
