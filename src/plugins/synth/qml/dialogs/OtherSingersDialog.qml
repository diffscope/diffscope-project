// SPDX-FileCopyrightText: Team OpenVPI
// SPDX-License-Identifier: LGPL-3.0-or-later

pragma ComponentBehavior: Bound

import QtQml
import QtQuick
import QtQuick.Controls
import QtQuick.Layouts

import SVSCraft
import SVSCraft.UIComponents

import DiffScope.Core
import DiffScope.UIShell as UIShell

Dialog {
    id: dialog

    required property QtObject scenario
    property bool busy: false
    property var selected: [false, false, false, false]
    property var singers: [0, 0, 0]
    property var mappings: ({})
    property int revision: 0
    readonly property var stages: selected.map((active, i) => active ? (singers[i] ?? 0) : -1)
    readonly property var info: {
        revision
        return scenario.preview(stages, mappings)
    }
    readonly property var rows: info.rows ?? []
    readonly property bool hasPredictableParameters: rows.some(row => row.indirect)
    readonly property var stageNames: [qsTr("Pronunciation"), qsTr("Phonemes"), qsTr("Duration")]
    readonly property real labelWidth: Math.min(170, scroll.availableWidth * 0.26)
    readonly property point popupPosition: UIShell.DialogPositioner.position(Qt.size(parent?.width ?? 0, parent?.height ?? 0),
                                                                           Qt.size(width, height), parent?.Window.window?.popupTopMarginHint)

    width: Math.min(680, (parent?.width ?? 712) - 32)
    x: popupPosition.x
    y: Math.max(0, Math.min(popupPosition.y, (parent?.height ?? 0) - height))
    modal: true
    closePolicy: Popup.CloseOnEscape
    title: qsTr("Resynthesize with Other Singers")
    onAboutToShow: chooseAll.forceActiveFocus()
    onRejected: scenario.cancel()
    onClosed: scenario.cancel()

    function selectStage(index, active) {
        const flags = selected.slice()
        flags[index] = active
        selected = flags
    }

    function setSinger(index, singer) {
        const choices = singers.slice()
        choices[index] = singer
        singers = choices
    }

    function chooseForAll(parametersOnly) {
        const singer = scenario.pick()
        if (singer < 0)
            return
        if (parametersOnly) {
            selectStage(3, true)
        } else {
            singers = [singer, singer, singer]
            selected = [true, true, true, true]
        }
        const choices = {}
        for (const row of rows) {
            if (parameterVisible(row))
                choices[row.key] = {checked: true, source: singer}
        }
        mappings = choices
    }

    function parameterVisible(row) {
        return row.indirect || row.checked || !hasPredictableParameters || showOthers.checked
    }

    function setParameter(row, choice) {
        const copy = Object.assign({}, mappings)
        copy[row.key] = choice
        mappings = copy
    }

    function toggleParameter(row, checked) {
        setParameter(row, Object.assign({}, mappings[row.key], {checked: checked}))
    }

    function resetParameterSingers() {
        const choices = {}
        for (const row of rows) {
            if (row.checked)
                choices[row.key] = {checked: true}
        }
        mappings = choices
    }

    function reveal(item, viewport = scroll) {
        const top = item.mapToItem(viewport.contentItem, 0, 0).y
        if (top < 0)
            viewport.contentItem.contentY += top
        else if (top + item.height > viewport.availableHeight)
            viewport.contentItem.contentY += top + item.height - viewport.availableHeight
    }

    component SingerCard: SingerButton {
        required property int sourceIndex
        required property string targetName
        property ScrollView viewport: scroll
        readonly property var sourceModel: dialog.scenario.singer(sourceIndex)
        signal picked(int choice)

        Layout.fillWidth: true
        architectureId: sourceModel.architectureId
        singerTree: multipleClips ? [] : sourceModel.singerTree
        multipleClips: sourceIndex === 0 && !!dialog.info.multiple
        hasSources: !multipleClips && !sourceModel.empty
        Accessible.name: qsTr("Singer for %1, %2").arg(targetName).arg(cardTitle)
        onActiveFocusChanged: if (activeFocus) dialog.reveal(this, viewport)
        onClicked: {
            const choice = dialog.scenario.pick()
            if (choice >= 0)
                picked(choice)
        }
    }

    component ResetButton: ToolButton {
        required property string targetName
        property ScrollView viewport: scroll
        text: qsTr("Reset Singer for %1").arg(targetName)
        display: AbstractButton.IconOnly
        icon.source: "image://fluent-system-icons/arrow_reset"
        onActiveFocusChanged: if (activeFocus) dialog.reveal(this, viewport)
    }

    component Notice: RowLayout {
        id: notice
        required property string message
        property bool error: false
        Layout.fillWidth: true
        visible: message.length > 0
        IconLabel {
            Layout.alignment: Qt.AlignTop
            icon.source: notice.error ? "image://fluent-system-icons/error_circle" : "image://fluent-system-icons/warning"
            icon.color: notice.error ? Theme.errorColor : Theme.warningColor
        }
        Label {
            Layout.fillWidth: true
            text: notice.message
            textFormat: Text.PlainText
            wrapMode: Text.Wrap
        }
    }

    footer: DialogButtonBox {
        defaultButton: dialog.busy ? null : startButton
        Button {
            id: startButton
            text: qsTr("Resynthesize")
            visible: !dialog.busy
            enabled: !!dialog.info.ready && !dialog.busy
            DialogButtonBox.buttonRole: DialogButtonBox.ActionRole
            DialogButton.layoutRole: DialogButton.AcceptRole
            DialogButton.emphasis: DialogButton.Primary
            onClicked: dialog.scenario.start(dialog.stages, dialog.mappings)
        }
        Button {
            text: qsTr("Cancel")
            DialogButtonBox.buttonRole: DialogButtonBox.RejectRole
        }
    }

    Connections {
        target: dialog.scenario
        function onConfigurationChanged() {
            ++dialog.revision
        }
        function onRequested() {
            dialog.busy = true
            scroll.contentItem.contentY = 0
        }
    }

    contentItem: ColumnLayout {
        id: body
        spacing: 10
        readonly property real settingsHeight: heightLimit - (messages.visible ? messages.implicitHeight + spacing : 0)
        readonly property real cardHeight: stageRows.itemAt(0)?.cardHeight ?? 60
        readonly property real heightLimit: (dialog.parent?.height ?? 900) - 32 - dialog.topPadding - dialog.bottomPadding
                                            - (dialog.header?.height ?? 0) - (dialog.footer?.height ?? 0) - 2 * dialog.spacing

        ScrollView {
            id: scroll
            Layout.fillWidth: true
            visible: !dialog.busy
            implicitHeight: Math.max(0, Math.min(content.implicitHeight, body.settingsHeight
                                                - (parameterScroll.visible ? Math.min(entries.implicitHeight, body.cardHeight) + body.spacing : 0)))
            leftPadding: mirrored ? effectiveScrollBarWidth : 0
            rightPadding: mirrored ? 0 : effectiveScrollBarWidth
            contentWidth: availableWidth
            contentHeight: content.implicitHeight
            clip: true

            ColumnLayout {
                id: content
                width: scroll.availableWidth
                height: implicitHeight
                spacing: 8

                Button {
                    id: chooseAll
                    Layout.alignment: Qt.AlignRight
                    text: qsTr("Choose Singer for All Stages...")
                    onClicked: dialog.chooseForAll(false)
                    onActiveFocusChanged: if (activeFocus) dialog.reveal(this)
                }
                Repeater {
                    id: stageRows
                    model: dialog.stageNames.length
                    delegate: RowLayout {
                        id: stage
                        required property int index
                        readonly property real cardHeight: stageCard.implicitHeight
                        Layout.fillWidth: true

                        CheckBox {
                            id: toggle
                            Layout.preferredWidth: dialog.labelWidth
                            Layout.fillWidth: !checked
                            text: dialog.stageNames[stage.index]
                            checked: dialog.selected[stage.index]
                            onToggled: dialog.selectStage(stage.index, checked)
                            onActiveFocusChanged: if (activeFocus) dialog.reveal(this)
                        }
                        SingerCard {
                            id: stageCard
                            visible: toggle.checked
                            targetName: toggle.text
                            sourceIndex: dialog.singers[stage.index]
                            onPicked: choice => dialog.setSinger(stage.index, choice)
                        }
                        ResetButton {
                            visible: toggle.checked
                            targetName: toggle.text
                            onClicked: dialog.setSinger(stage.index, 0)
                        }
                    }
                }
                MenuSeparator { Layout.fillWidth: true }
                RowLayout {
                    Layout.fillWidth: true
                    CheckBox {
                        text: qsTr("Parameters")
                        checked: dialog.selected[3]
                        onToggled: dialog.selectStage(3, checked)
                        onActiveFocusChanged: if (activeFocus) dialog.reveal(this)
                    }
                    Item { Layout.fillWidth: true }
                    Button {
                        text: qsTr("Choose Singer for All Parameters...")
                        onClicked: dialog.chooseForAll(true)
                        onActiveFocusChanged: if (activeFocus) dialog.reveal(this)
                    }
                    ResetButton {
                        id: resetParameters
                        targetName: qsTr("All Parameters")
                        visible: dialog.selected[3]
                        onClicked: dialog.resetParameterSingers()
                    }
                }
                CheckBox {
                    id: showOthers
                    visible: dialog.hasPredictableParameters && dialog.rows.some(row => !row.indirect)
                    text: qsTr("Show All Parameters")
                    onActiveFocusChanged: if (activeFocus) dialog.reveal(this)
                }
                RowLayout {
                    Layout.fillWidth: true
                    visible: dialog.rows.length > 0
                    Label {
                        Layout.preferredWidth: dialog.labelWidth
                        text: qsTr("Target parameter")
                        wrapMode: Text.Wrap
                    }
                    Label {
                        Layout.fillWidth: true
                        text: qsTr("Singer")
                    }
                    Label {
                        Layout.preferredWidth: dialog.labelWidth
                        text: qsTr("Source parameter")
                        wrapMode: Text.Wrap
                    }
                    Item { Layout.preferredWidth: resetParameters.implicitWidth }
                }
                Label {
                    visible: dialog.selected[3] && !dialog.rows.length
                    text: qsTr("No parameters available.")
                }
            }
        }

        ScrollView {
            id: parameterScroll
            Layout.fillWidth: true
            visible: !dialog.busy && dialog.rows.length > 0
            implicitHeight: Math.max(0, Math.min(entries.implicitHeight, body.settingsHeight - scroll.implicitHeight - body.spacing))
            leftPadding: mirrored ? effectiveScrollBarWidth : 0
            rightPadding: mirrored ? 0 : effectiveScrollBarWidth
            contentWidth: availableWidth
            contentHeight: entries.implicitHeight
            clip: true

            ColumnLayout {
                id: entries
                width: parameterScroll.availableWidth
                height: implicitHeight
                spacing: 8

                Repeater {
                    model: dialog.rows.length
                    delegate: RowLayout {
                        id: entry
                        required property int index
                        readonly property var row: dialog.rows[index] ?? {label: "", checked: false, source: 0, ids: [], names: []}
                        Layout.fillWidth: true
                        visible: dialog.parameterVisible(row)

                        CheckBox {
                            id: parameterToggle
                            Layout.preferredWidth: dialog.labelWidth
                            Layout.fillWidth: !checked
                            text: entry.row.label
                            checked: entry.row.checked
                            onToggled: {
                                dialog.toggleParameter(entry.row, checked)
                                if (checked)
                                    Qt.callLater(dialog.reveal, entry, parameterScroll)
                            }
                            onActiveFocusChanged: if (activeFocus) dialog.reveal(entry, parameterScroll)
                            contentItem: RowLayout {
                                spacing: parameterToggle.spacing
                                Item { Layout.preferredWidth: parameterToggle.indicator.implicitWidth }
                                ColumnLayout {
                                    Layout.fillWidth: true
                                    spacing: 2
                                    Label {
                                        Layout.fillWidth: true
                                        text: parameterToggle.text
                                        textFormat: Text.PlainText
                                        wrapMode: Text.Wrap
                                    }
                                    Label {
                                        Layout.fillWidth: true
                                        visible: text.length > 0
                                        text: entry.row.clips ?? ""
                                        textFormat: Text.PlainText
                                        wrapMode: Text.Wrap
                                        ThemedItem.foregroundLevel: SVS.FL_Secondary
                                    }
                                }
                            }
                        }
                        SingerCard {
                            visible: parameterToggle.checked
                            viewport: parameterScroll
                            targetName: entry.row.label
                            sourceIndex: entry.row.source
                            onPicked: choice => dialog.setParameter(entry.row, {checked: entry.row.checked, source: choice})
                        }
                        ComboBox {
                            visible: parameterToggle.checked
                            Layout.preferredWidth: dialog.labelWidth
                            Accessible.name: qsTr("Source parameter for %1").arg(entry.row.label)
                            model: entry.row.names
                            enabled: count > 0
                            currentIndex: entry.row.ids.indexOf(entry.row.input)
                            displayText: !enabled ? "" : currentIndex < 0 ? qsTr("Select a parameter") : currentText
                            onActivated: index => dialog.setParameter(entry.row, {checked: entry.row.checked, source: entry.row.source, parameter: entry.row.ids[index]})
                            onActiveFocusChanged: if (activeFocus) dialog.reveal(entry, parameterScroll)
                        }
                        ResetButton {
                            visible: parameterToggle.checked
                            viewport: parameterScroll
                            targetName: entry.row.label
                            onClicked: dialog.setParameter(entry.row, {checked: entry.row.checked})
                        }
                    }
                }
            }
        }

        ScrollView {
            id: messages
            Layout.fillWidth: true
            visible: !dialog.busy && (warning.message.length > 0 || errorMessage.message.length > 0)
            implicitHeight: Math.min(notices.implicitHeight, body.heightLimit / 3)
            leftPadding: mirrored ? effectiveScrollBarWidth : 0
            rightPadding: mirrored ? 0 : effectiveScrollBarWidth
            contentWidth: availableWidth
            contentHeight: notices.implicitHeight
            clip: true

            ColumnLayout {
                id: notices
                width: messages.availableWidth
                height: implicitHeight
                Notice {
                    id: warning
                    message: dialog.info.warnings ?? ""
                }
                Notice {
                    id: errorMessage
                    message: dialog.info.error ?? ""
                    error: true
                }
            }
        }
        Label {
            Layout.fillWidth: true
            visible: dialog.busy
            text: dialog.scenario.status
            textFormat: Text.PlainText
            wrapMode: Text.Wrap
        }
        ProgressBar {
            Layout.fillWidth: true
            visible: dialog.busy
            value: dialog.scenario.progress
            indeterminate: value === 0
            Accessible.name: qsTr("Synthesis progress")
        }
    }
}
