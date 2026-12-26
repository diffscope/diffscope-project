// SPDX-FileCopyrightText: Team OpenVPI
// SPDX-License-Identifier: LGPL-3.0-or-later

import QtQuick
import QtQuick.Controls

import dev.sjimo.ScopicFlow

import SVSCraft.UIComponents

import DiffScope.DspxModel as DspxModel
import DiffScope.Core
import DiffScope.SingerCatalog

Item {
    id: d

    readonly property ClipViewModel clipViewModel: ViewLayer.clipViewModel
    readonly property ProjectViewModelContext projectViewModelContext: ViewLayer.windowHandle?.ProjectViewModelContext.context ?? null
    readonly property TrackViewModel trackViewModel: projectViewModelContext?.trackListViewModel?.items[clipViewModel?.trackIndex ?? -1] ?? null
    readonly property color clipBaseColor: (clipViewModel?.mute ?? false)
        ? SFPalette.clipMuteColor
        : (trackViewModel?.color ?? Theme.accentColor)
    readonly property color clipThumbnailColor: VisualEditorTheme.clipThumbnailColorChange.apply(clipBaseColor)

    readonly property QtObject documentClip: projectViewModelContext?.getClipDocumentItemFromViewItem(clipViewModel) ?? null
    readonly property DspxModel.SingingClip singingClip: documentClip?.kind === DspxModel.Clip.Singing ? documentClip : null
    readonly property var singerIds: flattenSingerIds(clipSingerIdProvider.singerTree)
    readonly property string singerName: {
        if (!singingClip?.sources || singerIds.length === 0)
            return qsTr("No singer")
        if (singerIds.length > 1)
            return qsTr("Mixed singer")
        return singerInfoProvider.info.name || singerIds[0]
    }

    visible: singingClip !== null
    clip: true

    function flattenSingerIds(tree) {
        if (!tree || typeof tree.length !== "number")
            return []

        let result = []
        for (let index = 0; index < tree.length; ++index) {
            const singer = tree[index]
            if (typeof singer === "string") {
                if (singer !== "")
                    result.push(singer)
            } else {
                result = result.concat(flattenSingerIds(singer))
            }
        }
        return result
    }

    ClipSingerIdProvider {
        id: clipSingerIdProvider
        sources: d.singingClip?.sources ?? null
    }

    SingerInfoProvider {
        id: singerInfoProvider
        registry: CoreInterface.singerRegistry
        architectureId: clipSingerIdProvider.architectureId
        singerId: d.singerIds.length === 1 ? d.singerIds[0] : ""
    }

    SingerDropArea {
        id: singerDropArea
        anchors.fill: parent
        windowHandle: d.ViewLayer.windowHandle
        singingClip: d.singingClip
    }

    Label {
        x: Math.min(Math.max(8, d.ViewLayer.visibleRect.x + 8), d.width - width - 8)
        width: Math.min(implicitWidth, Math.max(0, d.width - 16))
        anchors.bottom: parent.bottom
        anchors.bottomMargin: 4
        color: d.clipThumbnailColor
        elide: Text.ElideRight
        font: Theme.font
        text: singerDropArea.dragActive ? qsTr("Drop to set singer") : d.singerName
    }
}
