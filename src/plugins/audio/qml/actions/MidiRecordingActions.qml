// SPDX-FileCopyrightText: Team OpenVPI
// SPDX-License-Identifier: LGPL-3.0-or-later

import QtQml
import QtQuick.Controls

import QActionKit

import SVSCraft
import SVSCraft.UIComponents

import DiffScope.Audio
import DiffScope.Core

ActionCollection {
    id: collection

    required property MidiRecordingAddOn addOn
    readonly property ProjectWindowInterface windowHandle: addOn?.windowHandle ?? null
    readonly property QtObject transactionController: windowHandle?.projectDocumentContext.document?.transactionController ?? null
    property var recordCommand: null

    readonly property ActionInstantiator commandInstantiator: ActionInstantiator {
        actionId: "org.diffscope.audio.playbackActions"
        context: collection.windowHandle?.actionContext ?? null
        onObjectAdded: (index, object) => {
            if (object.ActionInstantiator.id === "org.diffscope.audio.playback.record")
                collection.recordCommand = object
        }
        onObjectRemoved: (index, object) => {
            if (object?.ActionInstantiator.id === "org.diffscope.audio.playback.record")
                collection.recordCommand = null
        }
    }

    RuntimeAction {
        actionId: "org.diffscope.audio.playback.record"
        enabled: (collection.addOn?.recording ?? false)
                 || (collection.transactionController?.canBeginTransaction === true && collection.addOn?.canRecord === true)
        onTriggered: collection.addOn.startRecording()
    }

    ActionItem {
        actionId: "org.diffscope.audio.playback.recordButton"
        ToolButton {
            action: collection.recordCommand
            display: AbstractButton.IconOnly
            highlighted: (collection.addOn?.recording ?? false) && !(collection.addOn?.paused ?? false)
            ThemedItem.controlType: SVS.CT_Accent
        }
    }
}
