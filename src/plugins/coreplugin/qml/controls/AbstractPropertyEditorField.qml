// SPDX-FileCopyrightText: Team OpenVPI
// SPDX-License-Identifier: Apache-2.0

import QtQml
import QtQuick
import QtQuick.Controls
import QtQuick.Layouts

import SVSCraft
import SVSCraft.UIComponents

import DiffScope.UIShell

ColumnLayout {
    id: d
    required property ProjectWindowInterface windowHandle
    required property QtObject propertyMapper
    required property string key
    required property string transactionName
    property string label
    property bool moveNotesOnCommit: false
    readonly property var value: pendingNotePlacement ?? propertyMapper?.[key]
    property var pendingNotePlacement
    property var placementNotes: []
    property int transactionId: 0
    Layout.fillWidth: true
    function beginTransaction() {
        let a = d.windowHandle.projectDocumentContext.document.transactionController.beginTransaction()
        if (a) {
            transactionId = a
            if (moveNotesOnCommit)
                placementNotes = Array.from(d.windowHandle.projectDocumentContext.document.selectionModel.noteSelectionModel.selectedItems)
            return true
        }
        console.warn("The property edit transaction could not be started.")
        d.windowHandle.sendOperationConflictNotification()
        return false
    }
    function commitTransaction() {
        if (!transactionId)
            return
        const id = transactionId
        transactionId = 0
        const controller = d.windowHandle.projectDocumentContext.document.transactionController
        const name = d.transactionName
        const changed = !moveNotesOnCommit || (pendingNotePlacement !== undefined
            && d.windowHandle.moveNotesForPropertyEditor(placementNotes, key, pendingNotePlacement))
        pendingNotePlacement = undefined
        placementNotes = []
        if (!changed) {
            controller.abortTransaction(id)
            return false
        }
        return controller.commitTransaction(id, name)
    }
    function abortTransaction() {
        if (!transactionId)
            return
        const id = transactionId
        transactionId = 0
        pendingNotePlacement = undefined
        placementNotes = []
        d.windowHandle?.projectDocumentContext?.document?.transactionController?.abortTransaction(id)
    }
    Component.onDestruction: abortTransaction()
    function setValue(v, continuous = false): bool {
        if (!continuous && value === v)
            return true
        const started = continuous ? transactionId !== 0 : beginTransaction()
        if (!started)
            return false
        if (moveNotesOnCommit) {
            pendingNotePlacement = v
        } else if (propertyMapper?.selectionModel?.selectedCount > 1) {
            const document = d.windowHandle.projectDocumentContext.document
            const batchId = document.beginBatch()
            if (!batchId) {
                abortTransaction()
                return false
            }
            try {
                propertyMapper[key] = v
            } catch (error) {
                document.discardBatch(batchId)
                abortTransaction()
                throw error
            }
            if (!document.applyBatch(batchId)) {
                abortTransaction()
                return false
            }
        } else {
            propertyMapper[key] = v
        }
        if (!continuous)
            return commitTransaction()
        return true
    }
}
