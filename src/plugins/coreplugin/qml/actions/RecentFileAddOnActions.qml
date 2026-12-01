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

    required property RecentFileAddOn addOn

    RuntimeMenu {
        id: recentFilesMenu
        actionId: "org.diffscope.core.file.openRecentFile"
        property int nextEntryKey: 0

        readonly property Instantiator entries: Instantiator {
            model: DelegateModel {
                model: d.addOn?.recentFilesModel ?? null
                delegate: RuntimeAction {
                    required property int index
                    required property var modelData
                    property string entryKey
                    textOverride: `${index < 9 ? "&" + Qt.locale().toString(index + 1) + ". " : ""}${modelData.name} [${modelData.path}]`
                    onTriggered: d.addOn?.openRecentFilePath(modelData.path)
                }
            }
            onObjectAdded: (index, command) => {
                command.entryKey = String(++recentFilesMenu.nextEntryKey)
                recentFilesMenu.insertAction(index, command.entryKey, command)
            }
            onObjectRemoved: (index, command) => {
                if (command)
                    recentFilesMenu.removeEntry(command.entryKey)
            }
        }

        readonly property RuntimeAction clearAction: RuntimeAction {
            textOverride: qsTr("Clear Recent Files")
            onTriggered: CoreInterface.recentFileCollection.clearRecentFile()
        }

        Component.onCompleted: {
            insertSeparator(count, "separator")
            insertAction(count, "clear", clearAction)
        }
    }
}
