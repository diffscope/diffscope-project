// SPDX-FileCopyrightText: Team OpenVPI
// SPDX-License-Identifier: Apache-2.0

import QtQml
import QtQml.Models
import QtQuick
import QtQuick.Controls

import SVSCraft.UIComponents

import QActionKit

import DiffScope.UIShell

ActionCollection {
    id: d

    required property QtObject addOn

    RuntimeMenu {
        id: menu
        actionId: "org.diffscope.importexportmanager.file.import"
        property int nextEntryKey: 0

        readonly property Instantiator entries: Instantiator {
            model: DelegateModel {
                model: d.addOn?.importConverters ?? []
                delegate: RuntimeAction {
                    required property QtObject modelData
                    property string entryKey
                    textOverride: modelData?.name ?? ""
                    descriptionOverride: modelData?.description ?? ""
                    onTriggered: d.addOn.execImport(modelData)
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
