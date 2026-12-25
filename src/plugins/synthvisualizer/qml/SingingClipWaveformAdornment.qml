// SPDX-FileCopyrightText: Team OpenVPI
// SPDX-License-Identifier: LGPL-3.0-or-later

pragma ComponentBehavior: Bound

import QtQuick

import dev.sjimo.ScopicFlow

import SVSCraft.UIComponents

import DiffScope.VisualEditor

Loader {
    id: adornment

    readonly property ClipViewModel clipViewModel: ViewLayer.clipViewModel
    readonly property ProjectViewModelContext projectViewModelContext: ViewLayer.windowHandle?.ProjectViewModelContext.context ?? null
    readonly property TrackViewModel trackViewModel: projectViewModelContext?.trackListViewModel?.items[clipViewModel?.trackIndex ?? -1] ?? null
    readonly property color clipBaseColor: (clipViewModel?.mute ?? false)
        ? SFPalette.clipMuteColor
        : (trackViewModel?.color ?? Theme.accentColor)
    readonly property color clipThumbnailColor: VisualEditorTheme.clipThumbnailColorChange.apply(clipBaseColor)
    readonly property rect viewport: ViewLayer.visibleRect

    z: -1
    active: SynthesisVisualizerSettings.showClipWaveforms && Boolean(clipViewModel?.associatedNoteSequence)
            && viewport.width > 0 && viewport.height > 0

    sourceComponent: SynthesisWaveformLayer {
        projectViewModelContext: adornment.projectViewModelContext
        clipViewModel: adornment.clipViewModel
        startTick: adornment.clipViewModel?.position ?? 0
        pixelDensity: adornment.clipViewModel?.length > 0 ? adornment.width / adornment.clipViewModel.length : 0
        viewport: adornment.viewport
        foregroundColor: SynthVisualizerTheme.clipWaveformColorChange.apply(adornment.clipThumbnailColor)
        normalizeAmplitude: false
    }
}
