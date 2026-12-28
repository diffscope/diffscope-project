// SPDX-FileCopyrightText: Team OpenVPI
// SPDX-License-Identifier: Apache-2.0

import QtQml
import QtQuick
import QtQuick.Controls
import QtQuick.Layouts

import SVSCraft
import SVSCraft.UIComponents

import DiffScope.UIShell

QtObject {
    id: root

    required property QtObject addOn
    readonly property QtObject transactionController: addOn?.windowHandle?.projectDocumentContext?.document?.transactionController ?? null
    readonly property string operationText: {
        const controller = root.transactionController
        if (!controller)
            return ""
        if (controller.hasReadLocks)
            return qsTr("Performing read operation...")
        if (controller.transactionActive)
            return qsTr("Performing write operation...")
        return ""
    }
    readonly property var historySteps: {
        const controller = root.transactionController
        if (!controller)
            return []
        const steps = [qsTr("Opening file")]
        for (let i = 0; i < controller.totalSteps; ++i)
            steps.push(controller.stepName(i))
        return steps
    }

    readonly property Component panelComponent: ActionDockingPane {
        id: pane
        preferredSize: Qt.size(400, 300)

        header: ToolBarContainer {
            anchors.fill: parent
            ToolBarContainerStretch {}
            Label {
                Layout.alignment: Qt.AlignVCenter
                visible: text.length > 0
                text: root.operationText
            }
        }

        ListView {
            id: list

            anchors.fill: parent
            clip: true
            topMargin: 6
            bottomMargin: 6
            leftMargin: 6
            rightMargin: 6
            spacing: 2
            activeFocusOnTab: true
            keyNavigationEnabled: true
            model: root.historySteps
            ScrollBar.vertical: ScrollBar {
                interactive: false
            }

            property bool syncingCurrentIndex: false

            function syncCurrentIndex() {
                const controller = root.transactionController
                let index = controller ? controller.currentStep : -1
                if (index >= count)
                    index = -1
                if (list.currentIndex === index)
                    return
                list.syncingCurrentIndex = true
                list.currentIndex = index
                list.syncingCurrentIndex = false
            }

            function activate(index) {
                const controller = root.transactionController
                if (!controller || index < 0 || index >= list.count)
                    return
                if (list.currentIndex !== index) {
                    list.currentIndex = index
                    return
                }
                if (controller.currentStep !== index) {
                    if (controller.canMoveCurrentStep)
                        controller.currentStep = index
                    list.syncCurrentIndex()
                }
            }

            Component.onCompleted: syncCurrentIndex()
            onCountChanged: syncCurrentIndex()
            onModelChanged: syncCurrentIndex()

            onCurrentIndexChanged: {
                if (syncingCurrentIndex)
                    return
                const controller = root.transactionController
                if (!controller)
                    return
                const step = currentIndex
                if (controller.currentStep === step)
                    return
                if (currentIndex >= 0 && currentIndex < count && controller.canMoveCurrentStep) {
                    controller.currentStep = step
                    if (controller.currentStep === step)
                        return
                }
                syncCurrentIndex()
            }

            Connections {
                target: root.transactionController

                function onCurrentStepChanged() {
                    list.syncCurrentIndex()
                }

                function onTotalStepsChanged() {
                    list.syncCurrentIndex()
                }
            }

            delegate: ItemDelegate {
                id: entry

                required property int index
                required property string modelData

                readonly property bool isCleanStep: root.transactionController?.cleanStep === index
                readonly property bool isCurrentStep: root.transactionController?.currentStep === index
                readonly property bool isFutureStep: index > (root.transactionController?.currentStep ?? -1)
                readonly property color foregroundColor: {
                    const base = Theme.foregroundColor(entry.ThemedItem.foregroundLevel, entry.effectiveControlType)
                    if (!entry.enabled)
                        return Theme.foregroundDisabledColorChange.apply(base)
                    if (entry.down)
                        return Theme.foregroundPressedColorChange.apply(base)
                    if (entry.hovered)
                        return Theme.foregroundHoveredColorChange.apply(base)
                    return base
                }

                width: list.width - list.leftMargin - list.rightMargin
                leftPadding: 6
                rightPadding: leftPadding
                topPadding: 6
                bottomPadding: 6
                down: false
                highlighted: ListView.isCurrentItem
                text: qsTr("%L1. %2").arg(entry.index).arg(entry.modelData)
                icon.source: entry.isCleanStep
                    ? "image://fluent-system-icons/save"
                    : entry.isCurrentStep
                        ? "image://fluent-system-icons/edit"
                        : ""
                ThemedItem.foregroundLevel: entry.isFutureStep ? SVS.FL_Secondary : SVS.FL_Primary

                contentItem: RowLayout {
                    spacing: entry.spacing

                    Item {
                        Layout.preferredWidth: 16
                        Layout.preferredHeight: 16
                        Layout.alignment: Qt.AlignVCenter

                        IconLabel {
                            anchors.fill: parent
                            visible: entry.icon.source.toString().length > 0
                            text: ""
                            icon.source: entry.icon.source
                            icon.width: 16
                            icon.height: 16
                            icon.color: entry.foregroundColor
                            Accessible.ignored: true
                        }
                    }

                    Label {
                        Layout.fillWidth: true
                        Layout.minimumWidth: 0
                        horizontalAlignment: entry.mirrored ? Text.AlignRight : Text.AlignLeft
                        verticalAlignment: Text.AlignVCenter
                        text: entry.text
                        textFormat: Text.PlainText
                        elide: Text.ElideRight
                        color: entry.foregroundColor
                    }
                }

                onClicked: list.activate(entry.index)
            }
        }
    }
}
