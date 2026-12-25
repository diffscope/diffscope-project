// SPDX-FileCopyrightText: Team OpenVPI
// SPDX-License-Identifier: LGPL-3.0-or-later

#include "VisualEditorColorSchemeProvider.h"

#include <SVSCraftGui/ColorChange.h>

#include <ScopicFlowCore/Palette.h>

#include <visualeditor/internal/VisualEditorTheme.h>

namespace VisualEditor::Internal {

    VisualEditorColorSchemeProvider::VisualEditorColorSchemeProvider(QObject *parent)
        : ColorScheme::IColorSchemeProvider(parent) {
    }

    VisualEditorColorSchemeProvider::~VisualEditorColorSchemeProvider() = default;

    QString VisualEditorColorSchemeProvider::providerId() const {
        return QStringLiteral("org.diffscope.visualeditor");
    }

    QList<ColorScheme::ColorSchemeEntry> VisualEditorColorSchemeProvider::entries() const {
        using Entry = ColorScheme::ColorSchemeEntry;
        const QString cat = QStringLiteral("editor");

        return {
            Entry::color(QStringLiteral("editor.arrangement.background"), QStringLiteral("@ui.background.primary"), QColor::fromRgb(0x333740), cat)
                .withAppearanceDefaults(QStringLiteral("#333740"), QStringLiteral("#d4d6dc"), QStringLiteral("#292c33")),
            Entry::color(QStringLiteral("editor.arrangement.trackDivider"), QStringLiteral("@editor.grid.subdivision"), QColor::fromRgba(0x7f000000), cat),
            Entry::color(QStringLiteral("editor.trackList.background"), QStringLiteral("@ui.background.primary"), QColor::fromRgb(0x212124), cat),
            Entry::color(QStringLiteral("editor.trackList.itemBackground"), QStringLiteral("@ui.background.tertiary"), QColor::fromRgb(0x2b2c2f), cat),
            Entry::colorChange(QStringLiteral("editor.track.itemSelectedChange"), QStringLiteral("topBlend(#ffffff11)"), SVS::ColorChange{SVS::TopBlendColorFilter{QColor::fromRgba(0x11ffffff)}}, cat)
                .withAppearanceDefaults(QStringLiteral("topBlend(#ffffff11)"), QStringLiteral("topBlend(#00000011)"), QStringLiteral("topBlend(#ffffff11)")),
            Entry::color(QStringLiteral("editor.track.mute"), QStringLiteral("#e67700"), QColor::fromRgb(0xe67700), cat),
            Entry::color(QStringLiteral("editor.track.solo"), QStringLiteral("#2b8a3e"), QColor::fromRgb(0x2b8a3e), cat),
            Entry::color(QStringLiteral("editor.track.route"), QStringLiteral("#5f3dc4"), QColor::fromRgb(0x5f3dc4), cat),
            Entry::color(QStringLiteral("editor.mixer.background"), QStringLiteral("@editor.trackList.background"), QColor::fromRgb(0x212124), cat),
            Entry::color(QStringLiteral("editor.mixer.itemBackground"), QStringLiteral("@editor.trackList.itemBackground"), QColor::fromRgb(0x2b2c2f), cat),
            Entry::color(QStringLiteral("editor.mixer.minorTick"), QStringLiteral("@ui.foreground.primary | alpha(0.5)"), QColor::fromRgba(0x80dadada), cat),

            Entry::color(QStringLiteral("editor.grid.bar"), QStringLiteral("#000000"), QColor::fromRgb(0x000000), cat)
                .withAppearanceDefaults(QStringLiteral("#000000"), QStringLiteral("#ffffff"), QStringLiteral("#007fff")),
            Entry::color(QStringLiteral("editor.grid.beat"), QStringLiteral("@editor.grid.bar | alpha(0.75)"), QColor::fromRgba(0xbf000000), cat),
            Entry::color(QStringLiteral("editor.grid.subdivision"), QStringLiteral("@editor.grid.bar | alpha(0.5)"), QColor::fromRgba(0x7f000000), cat),
            Entry::color(QStringLiteral("editor.timeline.background"), QStringLiteral("@ui.background.primary"), QColor::fromRgb(0x212124), cat),
            Entry::color(QStringLiteral("editor.timeline.text"), QStringLiteral("@ui.foreground.primary"), QColor::fromRgb(0xdadada), cat),
            Entry::color(QStringLiteral("editor.timeline.majorTick"), QStringLiteral("@editor.timeline.text"), QColor::fromRgb(0xdadada), cat),
            Entry::color(QStringLiteral("editor.timeline.minorTick"), QStringLiteral("@editor.timeline.majorTick"), QColor::fromRgb(0xdadada), cat),
            Entry::color(QStringLiteral("editor.timeline.loop"), QStringLiteral("#cc7f00"), QColor::fromRgb(0xcc7f00), cat),
            Entry::color(QStringLiteral("editor.timeline.loopFlagFill"), QStringLiteral("@editor.timeline.loop | alpha(0.5)"), QColor::fromRgba(0x7fcc7f00), cat),
            Entry::color(QStringLiteral("editor.timeline.zoomSelection"), QStringLiteral("@ui.foreground.primary | alpha(0.5)"), QColor::fromRgba(0x7fdadada), cat),
            Entry::color(QStringLiteral("editor.additionalTrack.headerBackground"), QStringLiteral("@ui.background.primary"), QColor::fromRgb(0x212124), cat),
            Entry::color(QStringLiteral("editor.additionalTrack.background"), QStringLiteral("@ui.background.primary"), QColor::fromRgb(0x212124), cat),
            Entry::color(QStringLiteral("editor.additionalTrack.labelBackground"), QStringLiteral("@ui.background.tertiary"), QColor::fromRgb(0x2b2c2f), cat),
            Entry::color(QStringLiteral("editor.additionalTrack.bottomBackground"), QStringLiteral("@editor.additionalTrack.background"), QColor::fromRgb(0x212124), cat),
            Entry::color(QStringLiteral("editor.indicator.playheadPrimary"), QStringLiteral("#cc4455"), QColor::fromRgb(0xcc4455), cat),
            Entry::color(QStringLiteral("editor.indicator.playheadSecondary"), QStringLiteral("@editor.indicator.playheadPrimary | alpha(0.5)"), QColor::fromRgba(0x7fcc4455), cat),
            Entry::color(QStringLiteral("editor.indicator.cursor"), QStringLiteral("#00bfffbf"), QColor::fromRgba(0xbf00bfff), cat)
                .withAppearanceDefaults(QStringLiteral("#00bfffbf"), QStringLiteral("#007399bf"), QStringLiteral("#00ff55bf")),
            Entry::color(QStringLiteral("editor.indicator.scissor"), QStringLiteral("#cc4455"), QColor::fromRgb(0xcc4455), cat),
            Entry::color(QStringLiteral("editor.selection.marqueeBorder"), QStringLiteral("@ui.foreground.primary"), QColor::fromRgb(0xdadada), cat),
            Entry::color(QStringLiteral("editor.selection.marqueeFill"), QStringLiteral("@editor.selection.marqueeBorder | alpha(0.375)"), QColor::fromRgba(0x60dadada), cat),

            Entry::color(QStringLiteral("editor.clip.muted"), QStringLiteral("#7c7c7c"), QColor::fromRgb(0x7c7c7c), cat),
            Entry::colorChange(QStringLiteral("editor.clip.selectedChange"), QStringLiteral("oklabLighter(1.2)"), SVS::ColorChange{SVS::OkLabLighterColorFilter{1.2}}, cat),
            Entry::colorChange(QStringLiteral("editor.clip.bodyChange"), QStringLiteral("alpha(0.5)"), SVS::ColorChange{SVS::AlphaColorFilter{0.5}}, cat),
            Entry::colorChange(QStringLiteral("editor.clip.thumbnailChange"), QStringLiteral("topBlend(@ui.foreground.accent.primary)"), SVS::ColorChange{SVS::TopBlendColorFilter{QColor::fromRgb(0xfcfcfc)}}, cat),
            Entry::color(QStringLiteral("editor.clip.selectedBorder"), QStringLiteral("@ui.foreground.primary"), QColor::fromRgb(0xdadada), cat),
            Entry::color(QStringLiteral("editor.clip.overlappedBorder"), QStringLiteral("@ui.warning"), QColor::fromRgb(0xcb8743), cat),
            Entry::colorChange(QStringLiteral("editor.clip.viewportFillChange"), QStringLiteral("alpha(0.25)"), SVS::ColorChange{SVS::AlphaColorFilter{0.25}}, cat),
            Entry::color(QStringLiteral("editor.clip.dropHighlight"), QStringLiteral("@ui.background.quaternary | alpha(0.5)"), QColor::fromRgba(0x80313235), cat),

            Entry::color(QStringLiteral("editor.pianoRoll.whiteKeyRow"), QStringLiteral("#444954"), QColor::fromRgb(0x444954), cat)
                .withAppearanceDefaults(QStringLiteral("#444954"), QStringLiteral("#e4e6eb"), QStringLiteral("#535966")),
            Entry::color(QStringLiteral("editor.pianoRoll.blackKeyRow"), QStringLiteral("#333740"), QColor::fromRgb(0x333740), cat)
                .withAppearanceDefaults(QStringLiteral("#333740"), QStringLiteral("#d4d6dc"), QStringLiteral("#292c33")),
            Entry::color(QStringLiteral("editor.pianoRoll.whiteKeyRowHighlight"), QStringLiteral("@editor.pianoRoll.whiteKeyRow | topBlend(@ui.accent | alpha(0.25))"), QColor::fromRgb(0x48507f), cat),
            Entry::color(QStringLiteral("editor.pianoRoll.blackKeyRowHighlight"), QStringLiteral("@editor.pianoRoll.blackKeyRow | topBlend(@ui.accent | alpha(0.25))"), QColor::fromRgb(0x3c4370), cat),
            Entry::color(QStringLiteral("editor.pianoRoll.octaveLine"), QStringLiteral("@editor.grid.beat"), QColor::fromRgba(0xbf000000), cat),
            Entry::color(QStringLiteral("editor.pianoRoll.clavierKeyActive"), QStringLiteral("@ui.accent"), QColor::fromRgb(0x5566ff), cat),
            Entry::color(QStringLiteral("editor.pianoRoll.outsideClipOverlay"), QStringLiteral("@ui.background.primary | alpha(0.5)"), QColor::fromRgba(0x80212124), cat),
            Entry::color(QStringLiteral("editor.pianoRoll.problemErrorOverlay"), QStringLiteral("@ui.error | alpha(0.125)"), QColor::fromRgba(0x20cc4455), cat),
            Entry::color(QStringLiteral("editor.pianoRoll.problemWarningOverlay"), QStringLiteral("@ui.warning | alpha(0.125)"), QColor::fromRgba(0x20cb8743), cat),

            Entry::colorChange(QStringLiteral("editor.note.selectedChange"), QStringLiteral("oklabLighter(1.2)"), SVS::ColorChange{SVS::OkLabLighterColorFilter{1.2}}, cat),
            Entry::colorChange(QStringLiteral("editor.note.transparentChange"), QStringLiteral("alpha(0.25)"), SVS::ColorChange{SVS::AlphaColorFilter{0.25}}, cat),
            Entry::colorChange(QStringLiteral("editor.note.transparentTextChange"), QStringLiteral("alpha(0.75)"), SVS::ColorChange{SVS::AlphaColorFilter{0.75}}, cat),
            Entry::colorChange(QStringLiteral("editor.note.overlayTrackChange"), QStringLiteral("alpha(0.5)"), SVS::ColorChange{SVS::AlphaColorFilter{0.5}}, cat),
            Entry::color(QStringLiteral("editor.note.selectedBorder"), QStringLiteral("@ui.foreground.primary"), QColor::fromRgb(0xdadada), cat),
            Entry::color(QStringLiteral("editor.note.overlappedBorder"), QStringLiteral("@ui.warning"), QColor::fromRgb(0xcb8743), cat),
            Entry::color(QStringLiteral("editor.note.secondaryText"), QStringLiteral("@ui.foreground.secondary"), QColor::fromRgba(0xa0dadada), cat),
            Entry::color(QStringLiteral("editor.phoneme.marker"), QStringLiteral("@ui.foreground.primary"), QColor::fromRgb(0xdadada), cat),
            Entry::color(QStringLiteral("editor.phoneme.editedMarker"), QStringLiteral("@ui.accent"), QColor::fromRgb(0x5566ff), cat),
            Entry::color(QStringLiteral("editor.phoneme.boundaryOverlay"), QStringLiteral("@ui.foreground.secondary"), QColor::fromRgba(0xa0dadada), cat),

            Entry::color(QStringLiteral("editor.pitch.curve"), QStringLiteral("@ui.foreground.primary"), QColor::fromRgb(0xdadada), cat),
            Entry::color(QStringLiteral("editor.pitch.originalCurve"), QStringLiteral("@ui.foreground.secondary"), QColor::fromRgba(0xa0dadada), cat),
            Entry::colorChange(QStringLiteral("editor.pitch.passiveChange"), QStringLiteral("alpha(0.5)"), SVS::ColorChange{SVS::AlphaColorFilter{0.5}}, cat),

            Entry::colorChange(QStringLiteral("editor.parameter.activeCurveChange"), QStringLiteral("identity"), SVS::ColorChange{}, cat),
            Entry::colorChange(QStringLiteral("editor.parameter.activeDimmedCurveChange"), QStringLiteral("alpha(0.667)"), SVS::ColorChange{SVS::AlphaColorFilter{0.667}}, cat),
            Entry::colorChange(QStringLiteral("editor.parameter.activeFillChange"), QStringLiteral("alpha(0.25)"), SVS::ColorChange{SVS::AlphaColorFilter{0.25}}, cat),
            Entry::colorChange(QStringLiteral("editor.parameter.activeDimmedFillChange"), QStringLiteral("alpha(0.1875)"), SVS::ColorChange{SVS::AlphaColorFilter{0.1875}}, cat),
            Entry::colorChange(QStringLiteral("editor.parameter.selectionFillChange"), QStringLiteral("alpha(0.1875)"), SVS::ColorChange{SVS::AlphaColorFilter{0.1875}}, cat),
            Entry::color(QStringLiteral("editor.parameter.finalCurve"), QStringLiteral("@ui.foreground.secondary"), QColor::fromRgba(0xa0dadada), cat),
            Entry::colorChange(QStringLiteral("editor.parameter.finalFillChange"), QStringLiteral("alpha(0.125)"), SVS::ColorChange{SVS::AlphaColorFilter{0.125}}, cat),
            Entry::color(QStringLiteral("editor.parameter.transformCurve"), QStringLiteral("@ui.foreground.primary | alpha(0.8125)"), QColor::fromRgba(0xcfdadada), cat),
            Entry::color(QStringLiteral("editor.parameter.transformPassiveCurve"), QStringLiteral("@editor.parameter.transformCurve | alpha(0.5)"), QColor::fromRgba(0x68dadada), cat),
            Entry::color(QStringLiteral("editor.parameter.referenceCurve"), QStringLiteral("@ui.foreground.primary | alpha(0.375)"), QColor::fromRgba(0x60dadada), cat),
            Entry::color(QStringLiteral("editor.parameter.referenceFill"), QStringLiteral("@editor.parameter.referenceCurve | alpha(0.333333)"), QColor::fromRgba(0x20dadada), cat),
            Entry::color(QStringLiteral("editor.parameter.baseline"), QStringLiteral("@ui.foreground.primary | alpha(0.5)"), QColor::fromRgba(0x7fdadada), cat),
            Entry::color(QStringLiteral("editor.parameter.selectedAnchorBorder"), QStringLiteral("@ui.foreground.primary"), QColor::fromRgb(0xdadada), cat),
            Entry::color(QStringLiteral("editor.parameter.valueIndicatorBackground"), QStringLiteral("@ui.background.primary | alpha(0.5)"), QColor::fromRgba(0x80212124), cat),

            Entry::colorChange(QStringLiteral("editor.dynamicMixing.fillChange"), QStringLiteral("alpha(0.25)"), SVS::ColorChange{SVS::AlphaColorFilter{0.25}}, cat),
            Entry::color(QStringLiteral("editor.dynamicMixing.boundaryLine"), QStringLiteral("@ui.foreground.primary"), QColor::fromRgb(0xdadada), cat),
            Entry::color(QStringLiteral("editor.dynamicMixing.anchorLine"), QStringLiteral("@ui.foreground.secondary"), QColor::fromRgba(0xa0dadada), cat),
            Entry::color(QStringLiteral("editor.dynamicMixing.selectedAnchor"), QStringLiteral("@ui.accent"), QColor::fromRgb(0x5566ff), cat),

            Entry::color(QStringLiteral("editor.meter.background"), QStringLiteral("#111112"), QColor::fromRgb(0x111112), cat)
                .withAppearanceDefaults(QStringLiteral("#111112"), QStringLiteral("#c9cbd1"), QStringLiteral("#111112")),
            Entry::color(QStringLiteral("editor.meter.low"), QStringLiteral("#00c853"), QColor::fromRgb(0x00c853), cat),
            Entry::color(QStringLiteral("editor.meter.medium"), QStringLiteral("#ffab00"), QColor::fromRgb(0xffab00), cat),
            Entry::color(QStringLiteral("editor.meter.high"), QStringLiteral("#ff2c00"), QColor::fromRgb(0xff2c00), cat),
        };
    }

    void VisualEditorColorSchemeProvider::apply(const ColorScheme::ColorSchemeSnapshot &snapshot) {
        auto *palette = sflow::Palette::defaultPalette();
        palette->setArrangementBackgroundColor(snapshot.color(QStringLiteral("editor.arrangement.background")));
        palette->setTrackDividerColor(snapshot.color(QStringLiteral("editor.arrangement.trackDivider")));
        palette->setTrackListBackgroundColor(snapshot.color(QStringLiteral("editor.trackList.background")));
        palette->setTrackListItemBackgroundColor(snapshot.color(QStringLiteral("editor.trackList.itemBackground")));
        palette->setItemSelectedColorChange(snapshot.colorChange(QStringLiteral("editor.track.itemSelectedChange")));
        palette->setMuteColor(snapshot.color(QStringLiteral("editor.track.mute")));
        palette->setSoloColor(snapshot.color(QStringLiteral("editor.track.solo")));
        palette->setRouteColor(snapshot.color(QStringLiteral("editor.track.route")));
        palette->setMixerBackgroundColor(snapshot.color(QStringLiteral("editor.mixer.background")));
        palette->setMixerItemBackgroundColor(snapshot.color(QStringLiteral("editor.mixer.itemBackground")));
        palette->setMixerMinorTickColor(snapshot.color(QStringLiteral("editor.mixer.minorTick")));

        palette->setScalePrimaryColor(snapshot.color(QStringLiteral("editor.grid.bar")));
        palette->setScaleSecondaryColor(snapshot.color(QStringLiteral("editor.grid.beat")));
        palette->setScaleTertiaryColor(snapshot.color(QStringLiteral("editor.grid.subdivision")));
        palette->setTimelineBackgroundColor(snapshot.color(QStringLiteral("editor.timeline.background")));
        palette->setTimelineTextColor(snapshot.color(QStringLiteral("editor.timeline.text")));
        palette->setTimelineMajorTickColor(snapshot.color(QStringLiteral("editor.timeline.majorTick")));
        palette->setTimelineMinorTickColor(snapshot.color(QStringLiteral("editor.timeline.minorTick")));
        palette->setLoopColor(snapshot.color(QStringLiteral("editor.timeline.loop")));
        palette->setLoopFlagFillColor(snapshot.color(QStringLiteral("editor.timeline.loopFlagFill")));
        palette->setTimelineZoomSelectionColor(snapshot.color(QStringLiteral("editor.timeline.zoomSelection")));
        palette->setAdditionalTrackBackgroundColor(snapshot.color(QStringLiteral("editor.additionalTrack.background")));
        palette->setLabelBackgroundColor(snapshot.color(QStringLiteral("editor.additionalTrack.labelBackground")));
        palette->setPlayheadPrimaryColor(snapshot.color(QStringLiteral("editor.indicator.playheadPrimary")));
        palette->setPlayheadSecondaryColor(snapshot.color(QStringLiteral("editor.indicator.playheadSecondary")));
        palette->setCursorIndicatorColor(snapshot.color(QStringLiteral("editor.indicator.cursor")));
        palette->setScissorIndicatorColor(snapshot.color(QStringLiteral("editor.indicator.scissor")));
        palette->setMarqueeBorderColor(snapshot.color(QStringLiteral("editor.selection.marqueeBorder")));
        palette->setMarqueeFillColor(snapshot.color(QStringLiteral("editor.selection.marqueeFill")));

        palette->setClipMuteColor(snapshot.color(QStringLiteral("editor.clip.muted")));
        palette->setClipSelectedColorChange(snapshot.colorChange(QStringLiteral("editor.clip.selectedChange")));
        palette->setClipThumbnailColorChange(snapshot.colorChange(QStringLiteral("editor.clip.bodyChange")));
        palette->setClipSelectedBorderColor(snapshot.color(QStringLiteral("editor.clip.selectedBorder")));
        palette->setClipOverlappedBorderColor(snapshot.color(QStringLiteral("editor.clip.overlappedBorder")));

        palette->setWhiteKeyColor(snapshot.color(QStringLiteral("music.clavier.whiteKey")));
        palette->setBlackKeyColor(snapshot.color(QStringLiteral("music.clavier.blackKey")));
        palette->setWhiteKeyTextColor(snapshot.color(QStringLiteral("music.clavier.whiteKeyText")));
        palette->setBlackKeyTextColor(snapshot.color(QStringLiteral("music.clavier.blackKeyText")));

        palette->setEditAreaSecondaryColor(snapshot.color(QStringLiteral("editor.pianoRoll.whiteKeyRow")));
        palette->setEditAreaPrimaryColor(snapshot.color(QStringLiteral("editor.pianoRoll.blackKeyRow")));
        palette->setEditAreaSecondaryHighlightColor(snapshot.color(QStringLiteral("editor.pianoRoll.whiteKeyRowHighlight")));
        palette->setEditAreaPrimaryHighlightColor(snapshot.color(QStringLiteral("editor.pianoRoll.blackKeyRowHighlight")));
        palette->setPianoRollOctaveLineColor(snapshot.color(QStringLiteral("editor.pianoRoll.octaveLine")));
        palette->setClavierKeyActiveColor(snapshot.color(QStringLiteral("editor.pianoRoll.clavierKeyActive")));

        palette->setNoteSelectedColorChange(snapshot.colorChange(QStringLiteral("editor.note.selectedChange")));
        palette->setNoteTransparentColorChange(snapshot.colorChange(QStringLiteral("editor.note.transparentChange")));
        palette->setNoteTransparentTextColorChange(snapshot.colorChange(QStringLiteral("editor.note.transparentTextChange")));
        palette->setNoteOverlayTrackColorChange(snapshot.colorChange(QStringLiteral("editor.note.overlayTrackChange")));
        palette->setNoteSelectedBorderColor(snapshot.color(QStringLiteral("editor.note.selectedBorder")));
        palette->setNoteOverlappedBorderColor(snapshot.color(QStringLiteral("editor.note.overlappedBorder")));
        palette->setNoteSecondaryTextColor(snapshot.color(QStringLiteral("editor.note.secondaryText")));

        palette->setPhonemeMarkerColor(snapshot.color(QStringLiteral("editor.phoneme.marker")));
        palette->setPhonemeEditedMarkerColor(snapshot.color(QStringLiteral("editor.phoneme.editedMarker")));
        palette->setSequenceBoundaryColor(snapshot.color(QStringLiteral("editor.phoneme.boundaryOverlay")));

        palette->setParameterCurveColor(snapshot.color(QStringLiteral("ui.foreground.primary")));
        palette->setParameterDimmedCurveColor(snapshot.color(QStringLiteral("ui.foreground.secondary")));
        palette->setParameterFillColorChange(snapshot.colorChange(QStringLiteral("editor.parameter.activeFillChange")));
        palette->setParameterDimmedFillColorChange(snapshot.colorChange(QStringLiteral("editor.parameter.activeDimmedFillChange")));
        palette->setParameterSelectionFillColorChange(snapshot.colorChange(QStringLiteral("editor.parameter.selectionFillChange")));
        palette->setParameterBaselineColor(snapshot.color(QStringLiteral("editor.parameter.baseline")));
        palette->setParameterSelectedAnchorBorderColor(snapshot.color(QStringLiteral("editor.parameter.selectedAnchorBorder")));

        palette->setDynamicMixingBoundaryLineColor(snapshot.color(QStringLiteral("editor.dynamicMixing.boundaryLine")));
        palette->setDynamicMixingAnchorLineColor(snapshot.color(QStringLiteral("editor.dynamicMixing.anchorLine")));
        palette->setDynamicMixingSelectedAnchorColor(snapshot.color(QStringLiteral("editor.dynamicMixing.selectedAnchor")));

        palette->setLevelMeterColor(snapshot.color(QStringLiteral("editor.meter.background")));
        palette->setLevelLowColor(snapshot.color(QStringLiteral("editor.meter.low")));
        palette->setLevelMediumColor(snapshot.color(QStringLiteral("editor.meter.medium")));
        palette->setLevelHighColor(snapshot.color(QStringLiteral("editor.meter.high")));

        auto *veTheme = VisualEditorTheme::instance();
        veTheme->setClipThumbnailColorChange(snapshot.colorChange(QStringLiteral("editor.clip.thumbnailChange")));
        veTheme->setClipViewportFillColorChange(snapshot.colorChange(QStringLiteral("editor.clip.viewportFillChange")));
        veTheme->setClipDropHighlightColor(snapshot.color(QStringLiteral("editor.clip.dropHighlight")));
        veTheme->setOutsideClipOverlayColor(snapshot.color(QStringLiteral("editor.pianoRoll.outsideClipOverlay")));
        veTheme->setProblemErrorOverlayColor(snapshot.color(QStringLiteral("editor.pianoRoll.problemErrorOverlay")));
        veTheme->setProblemWarningOverlayColor(snapshot.color(QStringLiteral("editor.pianoRoll.problemWarningOverlay")));
        veTheme->setPitchCurveColor(snapshot.color(QStringLiteral("editor.pitch.curve")));
        veTheme->setPitchOriginalCurveColor(snapshot.color(QStringLiteral("editor.pitch.originalCurve")));
        veTheme->setPitchPassiveColorChange(snapshot.colorChange(QStringLiteral("editor.pitch.passiveChange")));
        veTheme->setParameterActiveCurveColorChange(snapshot.colorChange(QStringLiteral("editor.parameter.activeCurveChange")));
        veTheme->setParameterActiveDimmedCurveColorChange(snapshot.colorChange(QStringLiteral("editor.parameter.activeDimmedCurveChange")));
        veTheme->setParameterFinalCurveColor(snapshot.color(QStringLiteral("editor.parameter.finalCurve")));
        veTheme->setParameterFinalFillColorChange(snapshot.colorChange(QStringLiteral("editor.parameter.finalFillChange")));
        veTheme->setParameterTransformCurveColor(snapshot.color(QStringLiteral("editor.parameter.transformCurve")));
        veTheme->setParameterTransformPassiveCurveColor(snapshot.color(QStringLiteral("editor.parameter.transformPassiveCurve")));
        veTheme->setParameterReferenceCurveColor(snapshot.color(QStringLiteral("editor.parameter.referenceCurve")));
        veTheme->setParameterReferenceFillColor(snapshot.color(QStringLiteral("editor.parameter.referenceFill")));
        veTheme->setParameterValueIndicatorBackgroundColor(snapshot.color(QStringLiteral("editor.parameter.valueIndicatorBackground")));
        veTheme->setDynamicMixingFillColorChange(snapshot.colorChange(QStringLiteral("editor.dynamicMixing.fillChange")));
        veTheme->setAdditionalTrackHeaderBackgroundColor(snapshot.color(QStringLiteral("editor.additionalTrack.headerBackground")));
        veTheme->setAdditionalTrackBottomBackgroundColor(snapshot.color(QStringLiteral("editor.additionalTrack.bottomBackground")));
    }

}
