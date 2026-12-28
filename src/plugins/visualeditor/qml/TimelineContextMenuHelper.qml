// SPDX-FileCopyrightText: Team OpenVPI
// SPDX-License-Identifier: LGPL-3.0-or-later

import QtQml
import QtQml.Models
import QtQuick
import QtQuick.Controls
import QtQuick.Layouts

import SVSCraft
import SVSCraft.UIComponents

import dev.sjimo.ScopicFlow
import dev.sjimo.ScopicFlow.Views

import DiffScope.Core
import DiffScope.DspxProject as DspxProject

QtObject {
    id: helper

    required property Timeline timeline
    required property ProjectWindowInterface windowHandle
    required property Window window
    required property DspxProject.ProjectTimeline projectTimeline
    required property DspxProject.Document document
    readonly property QtObject transactionController: document?.transactionController ?? null

    readonly property MusicTimeline musicTimeline: projectTimeline?.musicTimeline ?? null

    readonly property TimeManipulator timeManipulator: TimeManipulator {
        id: timeManipulator
        target: helper.timeline
        timeLayoutViewModel: helper.timeline.timeLayoutViewModel
        timeViewModel: helper.timeline.timeViewModel
    }

    readonly property LoggingCategory lcTimelineContextMenuHelper: LoggingCategory {
        id: lcTimelineContextMenuHelper
        name: "diffscope.visualeditor.qml.timelinecontextmenuhelper"
    }

    readonly property Component newTimeSignatureMenu: Menu {
        id: menu
        required property int position
        Action {
            text: helper.musicTimeline?.create(0, 0, menu.position).toString() ?? ""
            enabled: false
        }
        MenuSeparator {
        }
        Action {
            text: qsTr("Insert Time Signature")
            enabled: helper.transactionController?.canBeginTransaction === true && helper.transactionController.canAcquireReadLock
            onTriggered: {
                Qt.callLater(() => helper.windowHandle.editTempoTimeSignatureScenario.insertTimeSignatureAt(helper.window, helper.projectTimeline, menu.position, DspxProject.DocumentEdit.AtCursor))
            }
        }
        MenuSeparator {
        }
        Action {
            text: qsTr("Move Playhead Here")
            onTriggered: {
                helper.projectTimeline.goTo(menu.position)
            }
        }
    }

    readonly property Component existingTimeSignatureMenu: Menu {
        id: menu
        required property int position
        Action {
            text: helper.musicTimeline.create(0, 0, menu.position).toString()
            enabled: false
        }
        MenuSeparator {
        }
        Action {
            text: qsTr("Edit Time Signature")
            enabled: helper.transactionController?.canBeginTransaction === true && helper.transactionController.canAcquireReadLock
            onTriggered: {
                Qt.callLater(() => helper.windowHandle.editTempoTimeSignatureScenario.modifyExistingTimeSignatureAt(helper.window, helper.projectTimeline, menu.position, DspxProject.DocumentEdit.AtCursor))
            }
        }
        Action {
            text: qsTr("Remove Time Signature")
            enabled: helper.transactionController?.canBeginTransaction === true && helper.musicTimeline.create(0, 0, menu.position).measure !== 0
            onTriggered: () => {
                let measure = helper.musicTimeline.create(0, 0, menu.position).measure
                if (measure === 0)
                    return
                let transactionId = helper.document.transactionController.beginTransaction()
                if (!transactionId) {
                    console.warn(lcTimelineContextMenuHelper, "The remove time signature transaction could not be started.")
                    helper.windowHandle.sendOperationConflictNotification()
                    return
                }
                let currentTimeSignatures = helper.document.model.timeSignatures.slice(measure, 1)
                for (let item of currentTimeSignatures) {
                    helper.document.model.timeSignatures.removeItem(item)
                    helper.document.model.destroyItem(item)
                }
                helper.document.transactionController.commitTransaction(transactionId, qsTr("Removing time signature"))
            }
        }
        MenuSeparator {
        }
        Action {
            text: qsTr("Move Playhead Here")
            onTriggered: {
                helper.projectTimeline.goTo(menu.position)
            }
        }
    }

    readonly property Connections controllerConnections: Connections {
        target: helper.timeline.timelineInteractionController
        function onContextMenuRequested(timeline_, position) {
            if (timeline_ !== helper.timeline)
                return
            position = timeManipulator.alignPosition(position, ScopicFlow.AO_Visible)
            let measure = helper.musicTimeline.create(0, 0, position).measure
            let isTimeSignatureExisting = helper.musicTimeline.nearestBarWithTimeSignatureTo(measure) === measure
            let menu = (isTimeSignatureExisting ? helper.existingTimeSignatureMenu : helper.newTimeSignatureMenu).createObject(helper.window, { position })
            menu.popup()
        }
    }
}
