// SPDX-FileCopyrightText: Team OpenVPI
// SPDX-License-Identifier: Apache-2.0

import QtQml
import QtQml.Models
import QtQuick
import QtQuick.Controls

import SVSCraft.UIComponents
import SVSCraft.UIComponents.impl

import QActionKit

import DiffScope.UIShell
import DiffScope.Core

ActionCollection {
    id: d
    required property QtObject addOn
    readonly property var projectWindows: addOn?.projectWindows ?? []

    RuntimeAction {
        actionId: "org.diffscope.core.window.nextProjectWindow"
        enabled: d.projectWindows.length !== 0
        onTriggered: d.addOn?.navigateToWindow(1)
    }

    RuntimeAction {
        actionId: "org.diffscope.core.window.previousProjectWindow"
        enabled: d.projectWindows.length !== 0
        onTriggered: d.addOn?.navigateToWindow(-1)
    }

    RuntimeMenu {
        id: menu
        actionId: "org.diffscope.core.window.projectWindows"
        enabled: d.projectWindows.length !== 0
        property int nextEntryKey: 0

        readonly property Instantiator entries: Instantiator {
            model: DelegateModel {
                model: d.projectWindows
                delegate: RuntimeAction {
                    required property int index
                    required property ProjectWindowInterface modelData
                    property string entryKey
                    textOverride: (index < 9 ? `&${Qt.locale().toString(index + 1)}. ` : "") + (modelData?.window?.documentName ?? "")
                    checkable: true
                    checked: d.addOn?.windowHandle === modelData
                    onTriggered: {
                        if (modelData?.window)
                            d.addOn?.raiseWindow(modelData)
                    }
                }
            }
            onObjectAdded: (index, command) => {
                command.entryKey = String(++menu.nextEntryKey)
                menu.insertAction(index, command.entryKey, command)
            }
            onObjectRemoved: (index, command) => {
                if (command)
                    menu.removeEntry(command.entryKey)
            }
        }
    }
}
