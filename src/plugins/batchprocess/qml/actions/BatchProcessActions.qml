// SPDX-FileCopyrightText: Team OpenVPI
// SPDX-License-Identifier: LGPL-3.0-or-later

import QtQml
import QtQml.Models
import QtQuick
import QtQuick.Controls

import QActionKit

import SVSCraft.UIComponents

import DiffScope.UIShell
import DiffScope.BatchProcess
import DiffScope.Core

ActionCollection {
    id: d

    required property BatchProcessAddOn addOn

    RuntimeMenu {
        id: batchProcessMenu
        actionId: "org.diffscope.batchprocess.batchProcess"
        property int nextEntryKey: 0

        readonly property Instantiator entries: Instantiator {
            model: DelegateModel {
                model: d.addOn?.actionModel ?? null
                delegate: DelegateChooser {
                    role: "separator"
                    DelegateChoice {
                        roleValue: true
                        QtObject {
                            property string entryKey
                        }
                    }
                    DelegateChoice {
                        roleValue: false
                        RuntimeAction {
                            required property string name
                            required property string description
                            required property var scriptAction
                            property string entryKey

                            textOverride: name
                            descriptionOverride: description
                            onTriggered: d.addOn.executeAction(scriptAction)
                        }
                    }
                }
            }
            onObjectAdded: (index, object) => {
                object.entryKey = String(++batchProcessMenu.nextEntryKey)
                if (object instanceof RuntimeAction) {
                    batchProcessMenu.insertAction(index, object.entryKey, object)
                } else {
                    batchProcessMenu.insertSeparator(index, object.entryKey)
                }
            }
            onObjectRemoved: (index, object) => {
                if (object)
                    batchProcessMenu.removeEntry(object.entryKey)
            }
        }

        readonly property RuntimeAction reloadAction: RuntimeAction {
            textOverride: qsTr("Reload Scripts")
            onTriggered: d.addOn.reloadScripts()
        }

        Component.onCompleted: {
            insertAction(count, "reloadScripts", reloadAction)
        }
    }

    RuntimeAction {
        actionId: "org.diffscope.batchprocess.reloadScripts"
        onTriggered: d.addOn.reloadScripts()
    }
}
