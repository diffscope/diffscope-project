// SPDX-FileCopyrightText: Team OpenVPI
// SPDX-License-Identifier: LGPL-3.0-or-later

import QtQml
import QtQuick.Controls

import QActionKit

import DiffScope.UIShell
import DiffScope.Core
import DiffScope.DspxModel as DspxModel
import DiffScope.DspxModel.SelectionModel as DspxSelectionModel
import DiffScope.Synth

ActionCollection {
    id: d

    required property AudioExtractionAddOn addOn
    readonly property ProjectWindowInterface windowHandle: addOn?.windowHandle ?? null
    readonly property QtObject transactionController: windowHandle?.projectDocumentContext.document?.transactionController ?? null
    readonly property var selection: windowHandle?.projectDocumentContext.document.selectionModel
    readonly property bool audioClipSelected: selection?.selectionType === DspxSelectionModel.SelectionModel.ST_Clip
                                               && selection?.currentItem?.kind === DspxModel.Clip.Audio

    RuntimeAction {
        actionId: "org.diffscope.synth.extract.notes"
        enabled: d.transactionController?.canAcquireReadLock === true && d.audioClipSelected
        onTriggered: d.addOn.extractNotes(d.selection.currentItem)
    }
    RuntimeAction {
        actionId: "org.diffscope.synth.extract.tempo"
        enabled: d.transactionController?.canAcquireReadLock === true && d.audioClipSelected
        onTriggered: d.addOn.extractTempo(d.selection.currentItem)
    }
    RuntimeAction {
        actionId: "org.diffscope.synth.extract.pitch"
        enabled: d.transactionController?.canAcquireReadLock === true && d.audioClipSelected
        onTriggered: d.addOn.extractPitch(d.selection.currentItem)
    }
    RuntimeAction {
        actionId: "org.diffscope.synth.extract.separation"
        enabled: d.transactionController?.canAcquireReadLock === true && d.audioClipSelected
        onTriggered: d.addOn.separateAudio(d.selection.currentItem)
    }
}
