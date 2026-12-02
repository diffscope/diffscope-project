// SPDX-FileCopyrightText: Team OpenVPI
// SPDX-License-Identifier: Apache-2.0

import QtQml
import QtQuick
import QtQuick.Controls

import QActionKit

import SVSCraft.UIComponents as SVSControls

import DiffScope.UIShell
import DiffScope.Core
import DiffScope.DspxProject as DspxProject

ActionCollection {
    id: d

    required property TimelineAddOn addOn
    readonly property ProjectWindowInterface windowHandle: addOn?.windowHandle ?? null
    readonly property DspxProject.ProjectTimeline projectTimeline: windowHandle?.projectTimeline ?? null
    readonly property QtObject transactionController: windowHandle?.projectDocumentContext.document?.transactionController ?? null
    readonly property Window window: addOn?.windowHandle.window ?? null
    readonly property DspxProject.EditTempoTimeSignatureScenario editTempoTimeSignatureScenario: windowHandle?.editTempoTimeSignatureScenario ?? null
    readonly property DspxProject.EditLoopScenario editLoopScenario: windowHandle?.editLoopScenario ?? null
    readonly property DspxProject.EditKeySignatureScenario editKeySignatureScenario: windowHandle?.editKeySignatureScenario ?? null

    function cycleTimecodeFormat() {
        if (!projectTimeline) {
            return
        }
        switch (projectTimeline.timecodeFormat) {
        case DspxProject.ProjectTimeline.MusicTime:
            projectTimeline.timecodeFormat = DspxProject.ProjectTimeline.AbsoluteTime
            break
        case DspxProject.ProjectTimeline.AbsoluteTime:
            projectTimeline.timecodeFormat = DspxProject.ProjectTimeline.MusicAndAbsoluteTime
            break
        case DspxProject.ProjectTimeline.MusicAndAbsoluteTime:
            projectTimeline.timecodeFormat = DspxProject.ProjectTimeline.MusicTime
            break
        }
    }

    ActionItem {
        actionId: "org.diffscope.core.widget.digitalClock"
        DigitalClock {
            id: digitalClock
            backgroundVisible: BehaviorPreference.timeIndicatorBackgroundVisible
            fineTuneMode: BehaviorPreference.timeIndicatorTextFineTuneMode
            text: d.projectTimeline?.timecodeFormat === DspxProject.ProjectTimeline.AbsoluteTime ? d.addOn.longTimeText : d.addOn.musicTimeText
            secondaryText: d.projectTimeline?.timecodeFormat === DspxProject.ProjectTimeline.MusicAndAbsoluteTime ? d.addOn.longTimeText : ""
            DescriptiveText.activated: hovered
            DescriptiveText.statusTip: qsTr("Current project time")
            DescriptiveText.bindAccessibleDescription: true
            function doInteraction(flag) {
                if (flag === BehaviorPreference.TIIB_ToggleFormat) {
                    d.cycleTimecodeFormat()
                } else if (flag === BehaviorPreference.TIIB_ShowGoTo) {
                    d.windowHandle.triggerAction("org.diffscope.core.timeline.goTo", this)
                } else if (flag === BehaviorPreference.TIIB_ShowQuickJump) {
                    d.addOn.execQuickJump(text)
                }
            }
            ActionMenu {
                id: digitalClockContextMenu
                MenuActionInstantiator {
                    target: digitalClockContextMenu
                    actionId: "org.diffscope.core.timeline"
                    context: d.windowHandle?.actionContext ?? null
                    menuComponent: ActionMenu {}
                    separatorComponent: SVSControls.MenuSeparator {}
                }
            }
            TapHandler {
                acceptedButtons: Qt.RightButton
                onSingleTapped: () => {
                    digitalClockContextMenu.popup(digitalClock)
                }
            }
            Timer {
                id: clickTimer
                onTriggered: digitalClock.doInteraction(BehaviorPreference.timeIndicatorClickAction)
            }
            Popup {
                id: sliderPopup
                width: 240
                x: (parent.width - width) / 2
                y: parent.height
                padding: 0
                Frame {
                    id: sliderPopupFrame
                    background: null
                    padding: 4
                    hoverEnabled: true
                    width: 240
                    DescriptiveText.activated: hovered
                    DescriptiveText.statusTip: qsTr("Slide to adjust current project time")
                    DescriptiveText.bindAccessibleDescription: true
                    Slider {
                        id: slider
                        anchors.fill: parent
                        from: 0
                        to: d.windowHandle.projectTimeline.rangeHint - 1
                        stepSize: 1
                        snapMode: Slider.SnapAlways
                        value: d.windowHandle.projectTimeline.position
                        onMoved: () => {
                            d.windowHandle.projectTimeline.goTo(value)
                        }
                    }
                    onHoveredChanged: () => {
                        if (!hovered && !digitalClock.hovered) {
                            sliderPopup.visible = false
                        }
                    }
                }
            }
            onHoveredChanged: () => {
                if (!BehaviorPreference.timeIndicatorShowSliderOnHover) {
                    return
                }
                if (hovered) {
                    sliderPopup.visible = true
                } else {
                    if (!sliderPopupFrame.hovered) {
                        sliderPopup.visible = false
                    }
                }
            }
            onClicked: () => {
                clickTimer.interval = d.addOn.doubleClickInterval
                clickTimer.start()
            }
            onDoubleClicked: () => {
                clickTimer.stop()
                doInteraction(BehaviorPreference.timeIndicatorDoubleClickAction)
            }
            onPressAndHold: doInteraction(BehaviorPreference.timeIndicatorPressAndHoldAction)
        }
    }

    ActionItem {
        actionId: "org.diffscope.core.widget.tempoTimeSignatureIndicator"
        TempoTimeSignatureIndicator {
            id: tempoTimeSignatureIndicator

            backgroundVisible: BehaviorPreference.timeIndicatorBackgroundVisible
            tempoText: d.addOn.tempoText
            timeSignatureText: d.addOn.timeSignatureText
            keySignatureText: d.addOn.keySignatureText

            onTempoClicked: editTempoTimeSignatureScenario.editTempo(d.window, d.windowHandle.projectTimeline)
            onTimeSignatureClicked: editTempoTimeSignatureScenario.editTimeSignature(d.window, d.windowHandle.projectTimeline)
            onKeySignatureClicked: editKeySignatureScenario.editKeySignature(d.window, d.windowHandle.projectTimeline)
        }
    }

    RuntimeAction {
        actionId: "org.diffscope.core.timeIndicator.showMusicTime"
        checkable: true
        checked: d.projectTimeline?.timecodeFormat !== DspxProject.ProjectTimeline.AbsoluteTime
        onTriggered: trigger => {
            if (d.projectTimeline && d.projectTimeline.timecodeFormat !== DspxProject.ProjectTimeline.MusicTime) {
                d.projectTimeline.timecodeFormat = trigger.requestedChecked ? DspxProject.ProjectTimeline.MusicAndAbsoluteTime : DspxProject.ProjectTimeline.AbsoluteTime
            }
        }
    }

    RuntimeAction {
        actionId: "org.diffscope.core.timeIndicator.showAbsoluteTime"
        checkable: true
        checked: d.projectTimeline !== null && d.projectTimeline.timecodeFormat !== DspxProject.ProjectTimeline.MusicTime
        onTriggered: trigger => {
            if (d.projectTimeline && d.projectTimeline.timecodeFormat !== DspxProject.ProjectTimeline.AbsoluteTime) {
                d.projectTimeline.timecodeFormat = trigger.requestedChecked ? DspxProject.ProjectTimeline.MusicAndAbsoluteTime : DspxProject.ProjectTimeline.MusicTime
            }
        }
    }

    RuntimeAction {
        id: goToAction
        actionId: "org.diffscope.core.timeline.goTo"
        enabled: d.window !== null && d.projectTimeline !== null

        property GoToDialog dialog: null
        readonly property Component dialogComponent: GoToDialog {
            id: popup
            onClosed: {
                goToAction.dialog = null
                popup.destroy()
            }
        }

        onTriggered: {
            if (dialog)
                return
            dialog = dialogComponent.createObject(goToAction, {
                hostWindow: d.window,
                projectTimeline: d.projectTimeline,
                originPosition: d.projectTimeline.position
            }) as GoToDialog
            dialog?.open()
        }
    }

    RuntimeAction {
        actionId: "org.diffscope.core.timeline.quickJump"
        onTriggered: d.addOn.execQuickJump()
    }

    RuntimeAction {
        actionId: "org.diffscope.core.timeline.goToStart"
        onTriggered: d.addOn.goToStart()
    }

    RuntimeAction {
        actionId: "org.diffscope.core.timeline.goToPreviousMeasure"
        onTriggered: d.addOn.goToPreviousMeasure()
    }

    RuntimeAction {
        actionId: "org.diffscope.core.timeline.goToPreviousBeat"
        onTriggered: d.addOn.goToPreviousBeat()
    }

    RuntimeAction {
        actionId: "org.diffscope.core.timeline.goToPreviousTick"
        onTriggered: d.addOn.goToPreviousTick()
    }

    RuntimeAction {
        actionId: "org.diffscope.core.timeline.goToEnd"
        onTriggered: d.addOn.goToEnd()
    }

    RuntimeAction {
        actionId: "org.diffscope.core.timeline.goToNextMeasure"
        onTriggered: d.addOn.goToNextMeasure()
    }

    RuntimeAction {
        actionId: "org.diffscope.core.timeline.goToNextBeat"
        onTriggered: d.addOn.goToNextBeat()
    }

    RuntimeAction {
        actionId: "org.diffscope.core.timeline.goToNextTick"
        onTriggered: d.addOn.goToNextTick()
    }

    RuntimeAction {
        actionId: "org.diffscope.core.timeline.resetProjectTimeRange"
        onTriggered: d.addOn.resetProjectTimeRange()
    }

    RuntimeAction {
        actionId: "org.diffscope.core.timeline.editTempo"
        enabled: d.transactionController?.canBeginTransaction === true && d.transactionController.canAcquireReadLock
        onTriggered: editTempoTimeSignatureScenario.editTempo(d.window, d.windowHandle.projectTimeline)
    }

    RuntimeAction {
        actionId: "org.diffscope.core.timeline.editTimeSignature"
        enabled: d.transactionController?.canBeginTransaction === true && d.transactionController.canAcquireReadLock
        onTriggered: editTempoTimeSignatureScenario.editTimeSignature(d.window, d.windowHandle.projectTimeline)
    }

    RuntimeAction {
        actionId: "org.diffscope.core.timeline.editKeySignature"
        enabled: d.transactionController?.canBeginTransaction === true && d.transactionController.canAcquireReadLock
        onTriggered: editKeySignatureScenario.editKeySignature(d.window, d.windowHandle.projectTimeline)
    }

    RuntimeAction {
        actionId: "org.diffscope.core.timeline.editLoop"
        enabled: d.transactionController?.canBeginTransaction === true && d.transactionController.canAcquireReadLock
        onTriggered: editLoopScenario.editLoop(d.window, d.windowHandle.projectTimeline)
    }

    RuntimeAction {
        actionId: "org.diffscope.core.timeline.enableLoop"
        enabled: d.transactionController?.canBeginTransaction === true
        checkable: true
        checked: d.addOn?.loopEnabled ?? false
        onTriggered: trigger => d.addOn.loopEnabled = trigger.requestedChecked
    }
}
