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
    readonly property QtObject transactionController: addOn?.windowHandle?.projectDocumentContext?.document?.transactionController ?? null

    RuntimeMenu {
        id: menu
        actionId: "org.diffscope.importexportmanager.file.export"
        property int nextEntryKey: 0

        readonly property Instantiator entries: Instantiator {
            model: DelegateModel {
                model: d.addOn?.exportConverters ?? []
                delegate: RuntimeAction {
                    required property QtObject modelData
                    property string entryKey
                    textOverride: modelData.name
                    descriptionOverride: modelData.description
                    onTriggered: d.addOn.execExport(modelData)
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
    RuntimeMenu {
        id: importTracksMenu
        actionId: "org.diffscope.importexportmanager.project.importAsTracks"
        property int nextEntryKey: 0

        readonly property Instantiator entries: Instantiator {
            model: DelegateModel {
                model: d.addOn?.importConverters ?? []
                delegate: RuntimeAction {
                    required property QtObject modelData
                    property string entryKey
                    textOverride: modelData?.name ?? ""
                    descriptionOverride: modelData?.description ?? ""
                    enabled: d.transactionController?.canBeginTransaction === true && d.transactionController.canAcquireReadLock
                    onTriggered: d.addOn.execImportTracks(modelData)
                }
            }
            onObjectAdded: (index, command) => {
                command.entryKey = String(++importTracksMenu.nextEntryKey)
                importTracksMenu.insertAction(index, command.entryKey, command)
            }
            onObjectRemoved: (index, command) => {
                if (command)
                    importTracksMenu.removeEntry(command.entryKey)
            }
        }
    }
    // ActionItem {
    //     actionId: "org.diffscope.importexportmanager.edit.copySpecial"
    //     Action {
    //         onTriggered: () => {
    //
    //         }
    //     }
    // }
    // ActionItem {
    //     actionId: "org.diffscope.importexportmanager.edit.pasteSpecial"
    //     Action {
    //         onTriggered: () => {
    //
    //         }
    //     }
    // }
}
