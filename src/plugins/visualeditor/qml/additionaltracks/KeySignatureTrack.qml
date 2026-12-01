// SPDX-FileCopyrightText: Team OpenVPI
// SPDX-License-Identifier: LGPL-3.0-or-later

import QtQml
import QtQuick
import QtQuick.Controls
import QtQuick.Templates as T
import QtQuick.Layouts

import QActionKit

import SVSCraft
import SVSCraft.UIComponents as SVSControls

import dev.sjimo.ScopicFlow
import dev.sjimo.ScopicFlow.Views

import DiffScope.UIShell

QtObject {
    id: d
    required property QtObject addOn

    readonly property ProjectViewModelContext projectViewModelContext: addOn?.windowHandle.ProjectViewModelContext.context ?? null

    readonly property Component keySignatureTrackComponent: LabelSequence {
        id: control

        required property QtObject contextObject
        Layout.fillWidth: true
        labelSequenceViewModel: d.projectViewModelContext?.keySignatureSequenceViewModel ?? null
        scrollBehaviorViewModel: contextObject?.scrollBehaviorViewModel ?? null
        timeLayoutViewModel: contextObject?.timeLayoutViewModel ?? null
        timeViewModel: contextObject?.timeViewModel ?? null
        labelSequenceInteractionController: contextObject?.labelSequenceInteractionControllerOfKeySignature ?? null
        selectionController: d.projectViewModelContext?.keySignatureSelectionController ?? null

        property LabelViewModel itemBeingDragged: null

        function beginSelection() {
            const editorView = contextObject?.pianoRollView ?? contextObject?.arrangementView
            editorView?.beginSelection(control)
        }

        function endSelection() {
            const editorView = contextObject?.pianoRollView ?? contextObject?.arrangementView
            editorView?.endSelection(control)
        }

        Component.onDestruction: endSelection()

        // TODO move this to C++ code
        Connections {
            target: control.itemBeingDragged
            function onPositionChanged() {
                control.timeLayoutViewModel.cursorPosition = control.itemBeingDragged.position
            }
        }

        Connections {
            target: control.labelSequenceInteractionController
            function onMovingStarted(labelSequence, item) {
                if (labelSequence === control) {
                    control.itemBeingDragged = item
                }
            }
            function onMovingCommitted(labelSequence, item) {
                if (labelSequence === control) {
                    control.itemBeingDragged = null
                }
            }

            function onMovingAborted(labelSequence, item) {
                if (labelSequence === control) {
                    control.timeLayoutViewModel.cursorPosition = item.position
                }
            }

            function onRubberBandDraggingStarted(labelSequence) {
                if (labelSequence === control)
                    control.beginSelection()
            }

            function onRubberBandDraggingCommitted(labelSequence) {
                if (labelSequence === control)
                    control.endSelection()
            }

            function onRubberBandDraggingAborted(labelSequence) {
                if (labelSequence === control)
                    control.endSelection()
            }
        }

        Menu {
            id: keySignatureItemContextMenu
            MenuActionInstantiator {
                target: keySignatureItemContextMenu
                actionId: "org.diffscope.core.keySignatureItemContextMenu"
                context: d.addOn?.windowHandle.actionContext ?? null
                menuComponent: ActionMenu {}
                separatorComponent: SVSControls.MenuSeparator {}
            }
        }

        Menu {
            id: keySignatureSceneContextMenu
            MenuActionInstantiator {
                target: keySignatureSceneContextMenu
                actionId: "org.diffscope.core.keySignatureSceneContextMenu"
                context: d.addOn?.windowHandle.actionContext ?? null
                menuComponent: ActionMenu {}
                separatorComponent: SVSControls.MenuSeparator {}
            }
        }

        Connections {
            target: control.contextObject?.labelSequenceInteractionControllerOfKeySignature ?? null ?? null
            function onContextMenuRequested(labelSequence) {
                if (labelSequence !== control)
                    return
                keySignatureSceneContextMenu.popup()
            }

            function onItemContextMenuRequested(labelSequence) {
                if (labelSequence !== control)
                    return
                keySignatureItemContextMenu.popup()
            }
        }
    }

}
