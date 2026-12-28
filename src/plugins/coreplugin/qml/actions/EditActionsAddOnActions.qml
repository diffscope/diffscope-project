// SPDX-FileCopyrightText: Team OpenVPI
// SPDX-License-Identifier: Apache-2.0

import QtQml
import QtQuick
import QtQuick.Controls

import SVSCraft
import SVSCraft.UIComponents
import SVSCraft.UIComponents.impl

import QActionKit

import DiffScope.UIShell
import DiffScope.DspxModel as DspxModel
import DiffScope.DspxModel.SelectionModel as DspxSelectionModel
import DiffScope.DspxModel.PropertyMapper
import DiffScope.SingerCatalog
import DiffScope.Core
import DiffScope.DspxProject as DspxProject

ActionCollection {
    id: d

    required property QtObject addOn
    readonly property ProjectWindowInterface windowHandle: addOn?.windowHandle ?? null
    readonly property QtObject transactionController: windowHandle?.projectDocumentContext.document?.transactionController ?? null
    readonly property DspxProject.EditSourcesScenario editSourcesScenario: windowHandle?.editSourcesScenario ?? null
    readonly property SourcesPickerModel sourcesPickerModel: SourcesPickerModel {
    }

    function selectedSingingClips() {
        const selectedItems = d.windowHandle?.projectDocumentContext.document
                               .selectionModel.clipSelectionModel.selectedItems ?? []
        const clips = []
        for (let index = 0; index < selectedItems.length; ++index) {
            if (selectedItems[index].kind !== DspxModel.Clip.Singing)
                return []
            clips.push(selectedItems[index])
        }
        return clips
    }

    function editSelectedSingers() {
        const clips = selectedSingingClips()
        if (clips.length === 0)
            return
        sourcesPickerModel.fromSources(clips[0].sources ?? null)
        editSourcesScenario.editSources(d.windowHandle.window, sourcesPickerModel.sourcesSelection(), clips)
    }

    function setPropertyInTransaction(propertyMapper, propertyName, value, transactionName) {
        if (propertyMapper[propertyName] === value)
            return
        const transactionController = d.windowHandle.projectDocumentContext.document.transactionController
        const transactionId = transactionController.beginTransaction()
        if (!transactionId) {
            console.warn("The property edit transaction could not be started.", propertyName)
            d.windowHandle.sendOperationConflictNotification()
            return
        }
        propertyMapper[propertyName] = value
        transactionController.commitTransaction(transactionId, transactionName)
    }

    component EditAction: RuntimeAction {
        required property int flag
        enabled: d.windowHandle.mainEditActionsHandlerRegistry.enabledActions & flag
        onTriggered: d.windowHandle.mainEditActionsHandlerRegistry.triggerEditAction(flag)
    }

    component MoveAction: RuntimeAction {
        required property int direction
        enabled: d.windowHandle.mainEditActionsHandlerRegistry.enabledMoveDirections & direction
        onTriggered: d.windowHandle.mainEditActionsHandlerRegistry.move(direction, 0)
    }

    RuntimeAction {
        actionId: "org.diffscope.core.edit.cut"
        enabled: d.transactionController?.canBeginTransaction === true
                 && d.windowHandle?.projectDocumentContext.document.anyItemsSelected
        onTriggered: d.windowHandle.clipboardEditScenario.cut(d.windowHandle.projectTimeline.position)
    }

    RuntimeAction {
        actionId: "org.diffscope.core.edit.copy"
        enabled: d.windowHandle?.projectDocumentContext.document.anyItemsSelected ?? false
        onTriggered: d.windowHandle.clipboardEditScenario.copy(d.windowHandle.projectTimeline.position)
    }

    RuntimeAction {
        actionId: "org.diffscope.core.edit.paste"
        enabled: d.transactionController?.canBeginTransaction === true
                 && d.windowHandle?.clipboardEditScenario.pasteAvailable
        onTriggered: d.windowHandle.clipboardEditScenario.paste(d.windowHandle.projectTimeline.position, DspxProject.Document.CurrentPosition, d.windowHandle.window)
    }

    RuntimeAction {
        actionId: "org.diffscope.core.edit.delete"
        enabled: d.transactionController?.canBeginTransaction === true
                 && d.windowHandle?.projectDocumentContext.document.anyItemsSelected
        onTriggered: d.windowHandle.clipboardEditScenario.deleteSelection()
    }

    RuntimeAction {
        actionId: "org.diffscope.core.edit.selectAll"
        enabled: d.windowHandle?.projectDocumentContext.document.editScopeFocused ?? false
        onTriggered: d.windowHandle.projectDocumentContext.document.selectAll()
    }

    RuntimeAction {
        actionId: "org.diffscope.core.edit.deselect"
        enabled: d.windowHandle?.projectDocumentContext.document.anyItemsSelected ?? false
        onTriggered: d.windowHandle.projectDocumentContext.document.deselectAll()
    }

    RuntimeAction {
        actionId: "org.diffscope.core.edit.selectCurrent"
        enabled: Boolean(d.windowHandle?.projectDocumentContext.document.selectionModel.currentItem)
        onTriggered: d.addOn.selectCurrent()
    }
    RuntimeAction {
        actionId: "org.diffscope.core.edit.multipleSelectCurrent"
        enabled: Boolean(d.windowHandle?.projectDocumentContext.document.selectionModel.currentItem)
        onTriggered: d.addOn.multipleSelectCurrent()
    }
    RuntimeAction {
        actionId: "org.diffscope.core.edit.shiftCursorUp"
        enabled: d.windowHandle?.projectDocumentContext.document.editScopeFocused ?? false
        onTriggered: d.addOn.shiftCursor(EditActionsAddOn.ShiftCursorDirection_Up)
    }
    RuntimeAction {
        actionId: "org.diffscope.core.edit.shiftCursorDown"
        enabled: d.windowHandle?.projectDocumentContext.document.editScopeFocused ?? false
        onTriggered: d.addOn.shiftCursor(EditActionsAddOn.ShiftCursorDirection_Down)
    }
    RuntimeAction {
        actionId: "org.diffscope.core.edit.shiftCursorLeft"
        enabled: d.windowHandle?.projectDocumentContext.document.editScopeFocused ?? false
        onTriggered: d.addOn.shiftCursor(EditActionsAddOn.ShiftCursorDirection_Left)
    }
    RuntimeAction {
        actionId: "org.diffscope.core.edit.shiftCursorRight"
        enabled: d.windowHandle?.projectDocumentContext.document.editScopeFocused ?? false
        onTriggered: d.addOn.shiftCursor(EditActionsAddOn.ShiftCursorDirection_Right)
    }
    readonly property TrackPropertyMapper trackPropertyMapper: TrackPropertyMapper {
        id: trackPropertyMapper
        selectionModel: d.windowHandle?.projectDocumentContext.document.selectionModel ?? null
    }
    readonly property ClipPropertyMapper clipPropertyMapper: ClipPropertyMapper {
        id: clipPropertyMapper
        selectionModel: d.windowHandle?.projectDocumentContext.document.selectionModel ?? null
    }
    RuntimeAction {
        actionId: "org.diffscope.core.edit.mute"
        enabled: {
            if (!d.transactionController?.canBeginTransaction || !d.windowHandle?.projectDocumentContext.document.anyItemsSelected)
                return false
            let selectionType = d.windowHandle?.projectDocumentContext.document.selectionModel.selectionType
            return selectionType === DspxSelectionModel.SelectionModel.ST_Clip || selectionType === DspxSelectionModel.SelectionModel.ST_Track
        }
        checkable: true
        checked: {
            let selectionType = d.windowHandle?.projectDocumentContext.document.selectionModel.selectionType
            if (selectionType === DspxSelectionModel.SelectionModel.ST_Track) {
                return Boolean(trackPropertyMapper.mute)
            } else {
                return Boolean(clipPropertyMapper.mute)
            }
            return false
        }
        onTriggered: trigger => {
            let selectionType = d.windowHandle?.projectDocumentContext.document.selectionModel.selectionType
            const count = d.windowHandle?.projectDocumentContext.document.selectionModel.selectedCount ?? 0
            if (selectionType === DspxSelectionModel.SelectionModel.ST_Track) {
                d.setPropertyInTransaction(trackPropertyMapper, "mute", trigger.requestedChecked, qsTr("Toggling mute for %Ln track(s)", "", count))
            } else {
                d.setPropertyInTransaction(clipPropertyMapper, "mute", trigger.requestedChecked, qsTr("Toggling mute for %Ln clip(s)", "", count))
            }
        }
    }
    RuntimeAction {
        actionId: "org.diffscope.core.edit.solo"
        enabled: d.transactionController?.canBeginTransaction === true
                 && d.windowHandle?.projectDocumentContext.document.anyItemsSelected && d.windowHandle?.projectDocumentContext.document.selectionModel.selectionType === DspxSelectionModel.SelectionModel.ST_Track
        checkable: true
        checked: Boolean(trackPropertyMapper.solo)
        onTriggered: trigger => {
            const count = d.windowHandle?.projectDocumentContext.document.selectionModel.selectedCount ?? 0
            d.setPropertyInTransaction(trackPropertyMapper, "solo", trigger.requestedChecked, qsTr("Toggling solo for %Ln track(s)", "", count))
        }
    }
    RuntimeAction {
        actionId: "org.diffscope.core.edit.selectAllClipsOnCurrentTrack"
        enabled: Boolean(d.windowHandle?.projectDocumentContext.document.selectionModel.currentItem)
                 && d.windowHandle?.projectDocumentContext.document.selectionModel.selectionType === DspxSelectionModel.SelectionModel.ST_Track
        onTriggered: () => {
            let track = d.windowHandle.projectDocumentContext.document.selectionModel.currentItem;
            d.windowHandle.projectDocumentContext.document.selectionModel.select(null, DspxSelectionModel.SelectionModel.ClearPreviousSelection)
            for (let clip of track.clips.iterable) {
                d.windowHandle.projectDocumentContext.document.selectionModel.select(clip, DspxSelectionModel.SelectionModel.Select)
            }
        }
    }
    RuntimeAction {
        actionId: "org.diffscope.core.edit.shiftUpByASemitone"
        enabled: d.transactionController?.canBeginTransaction === true
                 && d.windowHandle?.projectDocumentContext.document.anyItemsSelected && d.windowHandle?.projectDocumentContext.document.selectionModel.selectionType === DspxSelectionModel.SelectionModel.ST_Note
        onTriggered: d.addOn.shiftNotes(1)
    }
    RuntimeAction {
        actionId: "org.diffscope.core.edit.shiftDownByASemitone"
        enabled: d.transactionController?.canBeginTransaction === true
                 && d.windowHandle?.projectDocumentContext.document.anyItemsSelected && d.windowHandle?.projectDocumentContext.document.selectionModel.selectionType === DspxSelectionModel.SelectionModel.ST_Note
        onTriggered: d.addOn.shiftNotes(-1)
    }
    RuntimeAction {
        actionId: "org.diffscope.core.edit.shiftUpByAnOctave"
        enabled: d.transactionController?.canBeginTransaction === true
                 && d.windowHandle?.projectDocumentContext.document.anyItemsSelected && d.windowHandle?.projectDocumentContext.document.selectionModel.selectionType === DspxSelectionModel.SelectionModel.ST_Note
        onTriggered: d.addOn.shiftNotes(12)
    }
    RuntimeAction {
        actionId: "org.diffscope.core.edit.shiftDownByAnOctave"
        enabled: d.transactionController?.canBeginTransaction === true
                 && d.windowHandle?.projectDocumentContext.document.anyItemsSelected && d.windowHandle?.projectDocumentContext.document.selectionModel.selectionType === DspxSelectionModel.SelectionModel.ST_Note
        onTriggered: d.addOn.shiftNotes(-12)
    }
    ActionItem {
        actionId: "org.diffscope.core.selectionIndicator"
        Label {
            id: selectionIndicator

            readonly property DspxProject.Document document: d.windowHandle?.projectDocumentContext.document ?? null
            readonly property DspxSelectionModel.FreeParameterSelectionModel freeSelection:
                document?.selectionModel.freeParameterSelectionModel ?? null

            leftPadding: 4
            rightPadding: 4
            text: {
                const model = selectionIndicator.document?.model
                const selectionModel = selectionIndicator.document?.selectionModel
                if (!model || !selectionModel)
                    return ""
                if (selectionModel.selectionType === DspxSelectionModel.SelectionModel.ST_FreeParameter) {
                    const freeSelection = selectionIndicator.freeSelection
                    const parameterName = freeSelection.parameterId === "pitch" ? qsTr("Pitch") : freeParameterInfo.info.displayName || freeSelection.parameterId
                    const displayName = freeSelection.role === DspxModel.FreeValueDataArray.Transform
                        ? qsTr("%1 Transform").arg(parameterName) : parameterName
                    if (!freeSelection.hasSelection)
                        return displayName
                    return qsTr("%1 (%2 - %3)").arg(displayName)
                        .arg(GlobalHelper.musicTimelineTextFromValue(d.windowHandle?.projectTimeline.musicTimeline ?? null, freeSelection.start, 1, 1, 3))
                        .arg(GlobalHelper.musicTimelineTextFromValue(d.windowHandle?.projectTimeline.musicTimeline ?? null, freeSelection.end, 1, 1, 3))
                }
                const getContainerText = () => {
                    switch (selectionModel.selectionType) {
                    case DspxSelectionModel.SelectionModel.ST_None:
                        return qsTr("No selection")
                    case DspxSelectionModel.SelectionModel.ST_AnchorNode:
                        return qsTr("%Ln parameter anchor(s)", "", selectionModel.anchorNodeSelectionModel.anchorNodeSequenceWithSelectedItems?.size ?? 0)
                    case DspxSelectionModel.SelectionModel.ST_Clip:
                        return qsTr("%Ln clip(s)", "", model.tracks.items.reduce((count, track) => count + track.clips.size, 0))
                    case DspxSelectionModel.SelectionModel.ST_Label:
                        return qsTr("%Ln label(s)", "", model.labels.size)
                    case DspxSelectionModel.SelectionModel.ST_Note:
                        return qsTr("%Ln note(s)", "", selectionModel.noteSelectionModel.noteSequenceWithSelectedItems?.size ?? 0)
                    case DspxSelectionModel.SelectionModel.ST_Tempo:
                        return qsTr("%Ln tempo(s)", "", model.tempos.size)
                    case DspxSelectionModel.SelectionModel.ST_Track:
                        return qsTr("%Ln track(s)", "", model.tracks.size)
                    case DspxSelectionModel.SelectionModel.ST_KeySignature:
                        return qsTr("%Ln key signature(s)", "", model.keySignatures.size)
                    case DspxSelectionModel.SelectionModel.ST_DynamicMixingAnchor:
                        return qsTr("%Ln voice blending anchor(s)", "",
                                    selectionModel.dynamicMixingAnchorSelectionModel
                                        .dynamicMixingAnchorSequenceWithSelectedItems?.size ?? 0)
                    default:
                        return ""
                    }
                }
                const getSelectionText = () => {
                    if (selectionModel.selectedCount === 0)
                        return ""
                    return qsTr(" (%Ln selected)", "", selectionModel.selectedCount)
                }
                return getContainerText() + getSelectionText()
            }

            ParameterInfoProvider {
                id: freeParameterInfo
                registry: CoreInterface.singerRegistry
                architectureId: selectionIndicator.freeSelection?.singingClip?.sources?.category ?? ""
                parameterId: selectionIndicator.freeSelection?.parameterId ?? ""
            }
        }
    }
    RuntimeAction {
        actionId: "org.diffscope.core.edit.split"
        enabled: d.transactionController?.canBeginTransaction === true
                 && d.windowHandle?.projectDocumentContext.document.anyItemsSelected && (d.windowHandle?.projectDocumentContext.document.selectionModel.selectionType === DspxSelectionModel.SelectionModel.ST_Clip || d.windowHandle?.projectDocumentContext.document.selectionModel.selectionType === DspxSelectionModel.SelectionModel.ST_Note)
        onTriggered: d.windowHandle.editItemsScenario.splitItems(d.windowHandle.projectTimeline.position)
    }
    RuntimeAction {
        actionId: "org.diffscope.core.edit.bounceToClip"
        enabled: d.transactionController?.canBeginTransaction === true && d.transactionController.canAcquireReadLock
                 && d.windowHandle?.projectDocumentContext.document.anyItemsSelected && d.windowHandle?.projectDocumentContext.document.selectionModel.selectionType === DspxSelectionModel.SelectionModel.ST_Clip && d.windowHandle?.projectDocumentContext.document.selectionModel.clipSelectionModel.selectedSingingClipCount
        onTriggered: d.windowHandle.editItemsScenario.bounceToClip(d.windowHandle.window)
    }

    RuntimeAction {
        actionId: "org.diffscope.core.edit.editCurrentClip"
        enabled: d.windowHandle?.projectDocumentContext.document.selectionModel.selectionType === DspxSelectionModel.SelectionModel.ST_Clip && d.windowHandle?.projectDocumentContext.document.selectionModel.currentItem?.kind === DspxModel.Clip.Singing
        onTriggered: () => {
            let selectionModel = d.windowHandle.projectDocumentContext.document.selectionModel
            let clip = selectionModel.currentItem
            if (clip.notes !== selectionModel.noteSelectionModel.noteSequenceWithSelectedItems) {
                selectionModel.select(null, DspxSelectionModel.SelectionModel.Select, DspxSelectionModel.SelectionModel.ST_Note, clip.notes)
            }
        }
    }

    RuntimeAction {
        actionId: "org.diffscope.core.edit.editSingers"
        enabled: {
            if (!d.transactionController?.canBeginTransaction)
                return false
            const selectionModel = d.windowHandle?.projectDocumentContext.document.selectionModel
            if (!selectionModel || selectionModel.selectionType !== DspxSelectionModel.SelectionModel.ST_Clip)
                return false
            const clipSelectionModel = selectionModel.clipSelectionModel
            return clipSelectionModel.selectedCount > 0
                   && clipSelectionModel.selectedSingingClipCount === clipSelectionModel.selectedCount
        }
        onTriggered: d.editSelectedSingers()
    }
}
