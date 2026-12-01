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

    required property HomeWindowInterface windowHandle
    property Window window: windowHandle?.window ?? null

    RuntimeMenu {
        id: menu
        actionId: "org.diffscope.core.home.navigationPanels"
        property int nextEntryKey: 0

        readonly property Instantiator entries: Instantiator {
            model: DelegateModel {
                model: d.window?.panelsModel?.count ?? 0
                delegate: RuntimeAction {
                    required property int index
                    property string entryKey
                    checkable: true
                    checked: d.window?.currentNavIndex === index
                    textOverride: d.window?.panelsModel?.get(index)?.title ?? ""
                    onTriggered: {
                        if (d.window)
                            d.window.currentNavIndex = index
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
