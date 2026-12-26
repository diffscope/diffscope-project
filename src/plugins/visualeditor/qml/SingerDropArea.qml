// SPDX-FileCopyrightText: Team OpenVPI
// SPDX-License-Identifier: LGPL-3.0-or-later

import QtQuick

import SVSCraft.UIComponents

import DiffScope.Core
import DiffScope.DspxModel as DspxModel
import DiffScope.DspxProject as DspxProject

DropArea {
    id: dropArea

    required property ProjectWindowInterface windowHandle
    required property DspxModel.SingingClip singingClip

    readonly property string sourcesPickerModelMimeType: "application/x.diffscope.sourcespickermodel"
    readonly property DspxProject.EditSourcesScenario editSourcesScenario: windowHandle?.editSourcesScenario ?? null
    readonly property SourcesPickerModel previewSources: enabled && dragActive ? sourcesPickerModel : null
    property bool dragActive: false

    function finishExit() {
        if (!containsDrag)
            dragActive = false
    }

    enabled: singingClip !== null && editSourcesScenario !== null
    keys: [sourcesPickerModelMimeType]
    onEntered: drag => {
        if (!dragActive) {
            const data = drag.getDataAsArrayBuffer(sourcesPickerModelMimeType)
            dragActive = sourcesPickerModel.deserialize(data) && sourcesPickerModel.valid
        }
        drag.accepted = dragActive
    }
    // Overlapping drop areas can cause exit and reentry during a single drag move.
    onExited: Qt.callLater(dropArea.finishExit)
    onDropped: drop => {
        if (enabled && sourcesPickerModel.valid) {
            editSourcesScenario.applySources(windowHandle.window, sourcesPickerModel.sourcesSelection(), [singingClip])
            drop.acceptProposedAction()
        } else {
            drop.accepted = false
        }
        dragActive = false
    }

    SourcesPickerModel {
        id: sourcesPickerModel
    }

    Rectangle {
        id: dropBackground
        anchors.fill: parent
        visible: dropArea.previewSources !== null
        color: VisualEditorTheme.clipDropHighlightColor
        opacity: 0

        SequentialAnimation on opacity {
            running: dropBackground.visible
            loops: Animation.Infinite
            NumberAnimation {
                from: 0
                to: 1
                duration: Theme.visualEffectAnimationDuration
                easing.type: Easing.InOutCubic
            }
            NumberAnimation {
                from: 1
                to: 0
                duration: Theme.visualEffectAnimationDuration
                easing.type: Easing.InOutCubic
            }
        }
    }
}
