// SPDX-FileCopyrightText: Team OpenVPI
// SPDX-License-Identifier: Apache-2.0

import QtQml
import QtQuick
import QtQuick.Controls

import QActionKit

import DiffScope.UIShell

ActionCollection {
    id: d

    required property QtObject addOn
    readonly property ProjectWindowInterface windowHandle: addOn?.windowHandle ?? null
    readonly property QtObject transactionController: addOn?.windowHandle.projectDocumentContext.document.transactionController ?? null

    RuntimeAction {
        actionId: "org.diffscope.core.edit.undo"
        id: undoAction
        enabled: d.transactionController?.canMoveCurrentStep === true && d.transactionController.currentStep > 0
        readonly property Binding binding: Binding {
            undoAction.shortTextOverride: undoAction.enabled ? qsTr("Undo %1").arg(d.transactionController?.stepName(d.transactionController.currentStep - 1)) : qsTr("Undo")
        }
        onTriggered: {
            d.transactionController.currentStep--
        }
    }

    RuntimeAction {
        actionId: "org.diffscope.core.edit.redo"
        id: redoAction
        enabled: d.transactionController?.canMoveCurrentStep === true && d.transactionController.currentStep < d.transactionController.totalSteps
        readonly property Binding binding: Binding {
            redoAction.shortTextOverride: redoAction.enabled ? qsTr("Redo %1").arg(d.transactionController?.stepName(d.transactionController.currentStep)) : qsTr("Redo")
        }
        onTriggered: {
            d.transactionController.currentStep++
        }
    }
}
