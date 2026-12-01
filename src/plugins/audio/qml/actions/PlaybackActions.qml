// SPDX-FileCopyrightText: Team OpenVPI
// SPDX-License-Identifier: LGPL-3.0-or-later

import QtQml
import QtQuick
import QtQuick.Controls

import QActionKit

import SVSCraft
import SVSCraft.UIComponents

import DiffScope.UIShell
import DiffScope.Core
import DiffScope.Audio

ActionCollection {
    id: d

    required property PlaybackAddOn addOn
    readonly property ProjectWindowInterface windowHandle: addOn?.windowHandle ?? null
    property var playCommand: null
    property var pauseCommand: null

    readonly property ActionInstantiator commandInstantiator: ActionInstantiator {
        actionId: "org.diffscope.audio.playbackActions"
        context: d.windowHandle?.actionContext ?? null
        onObjectAdded: (index, object) => {
            const id = object.ActionInstantiator.id
            if (id === "org.diffscope.audio.playback.play")
                d.playCommand = object
            else if (id === "org.diffscope.audio.playback.pause")
                d.pauseCommand = object
        }
        onObjectRemoved: (index, object) => {
            const id = object?.ActionInstantiator.id
            if (id === "org.diffscope.audio.playback.play")
                d.playCommand = null
            else if (id === "org.diffscope.audio.playback.pause")
                d.pauseCommand = null
        }
    }

    RuntimeAction {
        actionId: "org.diffscope.audio.playback.play"
        onTriggered: d.addOn.play()
    }

    RuntimeAction {
        actionId: "org.diffscope.audio.playback.pause"
        onTriggered: d.addOn.pause()
    }

    RuntimeAction {
        actionId: "org.diffscope.audio.playback.stop"
        onTriggered: d.addOn.stop()
    }

    RuntimeAction {
        actionId: "org.diffscope.audio.playback.toggle"
        onTriggered: d.addOn.togglePlayback()
    }

    RuntimeAction {
        actionId: "org.diffscope.audio.playback.metronome"
        checkable: true
        checked: d.addOn?.metronomeEnabled ?? false
        onTriggered: trigger => d.addOn.metronomeEnabled = trigger.requestedChecked
    }

    ActionItem {
        actionId: "org.diffscope.audio.playback.playButton"
        ToolButton {
            action: d.playCommand
            display: AbstractButton.IconOnly
            highlighted: d.addOn?.projectAudioContext?.status === ProjectAudioContext.Playing
            ThemedItem.controlType: SVS.CT_Accent
        }
    }

    ActionItem {
        actionId: "org.diffscope.audio.playback.pauseButton"
        ToolButton {
            action: d.pauseCommand
            display: AbstractButton.IconOnly
            highlighted: d.addOn?.projectAudioContext?.paused ?? false
            ThemedItem.controlType: SVS.CT_Warning
        }
    }

}
