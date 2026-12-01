// SPDX-FileCopyrightText: Team OpenVPI
// SPDX-License-Identifier: LGPL-3.0-or-later

import QtQml
import QtQml.Models
import QtQuick
import QtQuick.Controls

import SVSCraft
import SVSCraft.UIComponents
import SVSCraft.UIComponents.impl

import QActionKit

import DiffScope.UIShell

ActionCollection {
    id: d

    required property QtObject addOn
    readonly property MixerPanelInterface mixerPanelInterface: addOn?.mixerPanelInterface ?? null

    RuntimeAction {
        actionId: "org.diffscope.visualeditor.mixerPanel.pointerTool"
        checkable: true
        checked: d.mixerPanelInterface?.tool === MixerPanelInterface.PointerTool
        onTriggered: () => {
            d.mixerPanelInterface.tool = MixerPanelInterface.PointerTool
        }
    }

    RuntimeAction {
        actionId: "org.diffscope.visualeditor.mixerPanel.handTool"
        checkable: true
        checked: d.mixerPanelInterface?.tool === MixerPanelInterface.HandTool
        onTriggered: () => {
            d.mixerPanelInterface.tool = MixerPanelInterface.HandTool
        }
    }
}
