// SPDX-FileCopyrightText: Team OpenVPI
// SPDX-License-Identifier: Apache-2.0

#include "CoreColorSchemeProvider.h"

#include <QColor>
#include <QSettings>

#include <CoreApi/runtimeinterface.h>

#include <SVSCraftGui/ColorChange.h>
#include <SVSCraftQuick/Theme.h>

#include <colorscheme/ColorSchemeManager.h>

#include <coreplugin/ClavierColorSchema.h>
#include <coreplugin/CoreInterface.h>
#include <coreplugin/TrackColorSchema.h>

namespace Core::Internal {

    namespace {

        constexpr const char *kSettingsGroup = "org.diffscope.core.colorScheme";
        constexpr const char *kCurrentPresetIdKey = "currentPresetId";
        constexpr const char *kUserPresetOrderKey = "userPresetOrder";
        constexpr const char *kOverrideVariablesKey = "overrideVariables";
        constexpr const char *kOverrideValuesKey = "overrideValues";

        QHash<QString, QString> variantMapToStringHash(const QVariantMap &map) {
            QHash<QString, QString> result;
            result.reserve(map.size());
            for (auto it = map.constBegin(); it != map.constEnd(); ++it) {
                result.insert(it.key(), it.value().toString());
            }
            return result;
        }

        QVariantMap stringHashToVariantMap(const QHash<QString, QString> &hash) {
            QVariantMap result;
            for (auto it = hash.constBegin(); it != hash.constEnd(); ++it) {
                result.insert(it.key(), it.value());
            }
            return result;
        }

        QString colorToCssHex(const QColor &color) {
            if (color.alpha() == 255) {
                return QStringLiteral("#%1%2%3")
                    .arg(color.red(), 2, 16, QLatin1Char('0'))
                    .arg(color.green(), 2, 16, QLatin1Char('0'))
                    .arg(color.blue(), 2, 16, QLatin1Char('0'));
            }
            return QStringLiteral("#%1%2%3%4")
                .arg(color.red(), 2, 16, QLatin1Char('0'))
                .arg(color.green(), 2, 16, QLatin1Char('0'))
                .arg(color.blue(), 2, 16, QLatin1Char('0'))
                .arg(color.alpha(), 2, 16, QLatin1Char('0'));
        }

        QVariantMap themePreview(const ColorScheme::ColorSchemeSnapshot &snapshot) {
            return {
                {QStringLiteral("accentColor"), snapshot.color(QStringLiteral("ui.accent"))},
                {QStringLiteral("buttonColor"), snapshot.color(QStringLiteral("ui.control.button"))},
                {QStringLiteral("textFieldColor"), snapshot.color(QStringLiteral("ui.control.textField"))},
                {QStringLiteral("borderColor"), snapshot.color(QStringLiteral("ui.border.container"))},
                {QStringLiteral("backgroundPrimaryColor"), snapshot.color(QStringLiteral("ui.background.primary"))},
                {QStringLiteral("backgroundSecondaryColor"), snapshot.color(QStringLiteral("ui.background.secondary"))},
                {QStringLiteral("backgroundTertiaryColor"), snapshot.color(QStringLiteral("ui.background.tertiary"))},
                {QStringLiteral("backgroundQuaternaryColor"), snapshot.color(QStringLiteral("ui.background.quaternary"))},
                {QStringLiteral("foregroundPrimaryColor"), snapshot.color(QStringLiteral("ui.foreground.primary"))},
                {QStringLiteral("foregroundSecondaryColor"), snapshot.color(QStringLiteral("ui.foreground.secondary"))},
            };
        }

    }

    QVariantMap CoreColorSchemeProvider::schemePreview(const ColorScheme::ColorSchemeSnapshot &snapshot) {
        QVariantMap result{
            {QStringLiteral("theme"), themePreview(snapshot)},
            {QStringLiteral("tracks"), trackColors(snapshot)},
        };
        if (snapshot.contains(QStringLiteral("editor.arrangement.background"))) {
            result.insert(QStringLiteral("palette"), QVariantMap{
                {QStringLiteral("foregroundPrimaryColor"), snapshot.color(QStringLiteral("ui.foreground.primary"))},
                {QStringLiteral("accentForegroundPrimaryColor"), snapshot.color(QStringLiteral("ui.foreground.accent.primary"))},
                {QStringLiteral("splitterColor"), snapshot.color(QStringLiteral("ui.splitter"))},
                {QStringLiteral("timelineBackgroundColor"), snapshot.color(QStringLiteral("editor.timeline.background"))},
                {QStringLiteral("timelineMajorTickColor"), snapshot.color(QStringLiteral("editor.timeline.majorTick"))},
                {QStringLiteral("timelineMinorTickColor"), snapshot.color(QStringLiteral("editor.timeline.minorTick"))},
                {QStringLiteral("playheadPrimaryColor"), snapshot.color(QStringLiteral("editor.indicator.playheadPrimary"))},
                {QStringLiteral("arrangementBackgroundColor"), snapshot.color(QStringLiteral("editor.arrangement.background"))},
                {QStringLiteral("trackDividerColor"), snapshot.color(QStringLiteral("editor.arrangement.trackDivider"))},
                {QStringLiteral("trackListBackgroundColor"), snapshot.color(QStringLiteral("editor.trackList.background"))},
                {QStringLiteral("trackListItemBackgroundColor"), snapshot.color(QStringLiteral("editor.trackList.itemBackground"))},
                {QStringLiteral("whiteKeyColor"), snapshot.color(QStringLiteral("music.clavier.whiteKey"))},
                {QStringLiteral("blackKeyColor"), snapshot.color(QStringLiteral("music.clavier.blackKey"))},
                {QStringLiteral("editAreaPrimaryColor"), snapshot.color(QStringLiteral("editor.pianoRoll.blackKeyRow"))},
                {QStringLiteral("editAreaSecondaryColor"), snapshot.color(QStringLiteral("editor.pianoRoll.whiteKeyRow"))},
                {QStringLiteral("pianoRollOctaveLineColor"), snapshot.color(QStringLiteral("editor.pianoRoll.octaveLine"))},
                {QStringLiteral("scalePrimaryColor"), snapshot.color(QStringLiteral("editor.grid.bar"))},
                {QStringLiteral("scaleSecondaryColor"), snapshot.color(QStringLiteral("editor.grid.beat"))},
                {QStringLiteral("scaleTertiaryColor"), snapshot.color(QStringLiteral("editor.grid.subdivision"))},
                {QStringLiteral("clipThumbnailColorChange"), QVariant::fromValue(snapshot.colorChange(QStringLiteral("editor.clip.bodyChange")))},
            });
        }
        return result;
    }

    QVariantList CoreColorSchemeProvider::trackColors(const ColorScheme::ColorSchemeSnapshot &snapshot) {
        QVariantList colors;
        colors.reserve(12);
        for (int i = 0; i < 12; ++i) {
            colors.append(snapshot.color(QStringLiteral("music.track.%1.color").arg(i)));
        }
        return colors;
    }

    CoreColorSchemeProvider::AccentOverrides CoreColorSchemeProvider::accentOverrides(const ColorScheme::ColorSchemeSnapshot &snapshot, int index) {
        AccentOverrides result;
        if (snapshot.presetId() != u"neutral") {
            result.variables.insert(
                QStringLiteral("accent"),
                colorToCssHex(snapshot.color(QStringLiteral("music.track.%1.color").arg(index))));
            result.values.insert(
                QStringLiteral("ui.foreground.accent.primary"),
                colorToCssHex(snapshot.color(QStringLiteral("music.track.%1.foreground.primary").arg(index))));
            result.values.insert(
                QStringLiteral("ui.foreground.accent.secondary"),
                colorToCssHex(snapshot.color(QStringLiteral("music.track.%1.foreground.secondary").arg(index))));
        }

        for (int i = 0; i < 12; ++i) {
            const int src = (i + index) % 12;
            result.values.insert(
                QStringLiteral("music.track.%1.color").arg(i),
                colorToCssHex(snapshot.color(QStringLiteral("music.track.%1.color").arg(src))));
            result.values.insert(
                QStringLiteral("music.track.%1.foreground.primary").arg(i),
                colorToCssHex(snapshot.color(QStringLiteral("music.track.%1.foreground.primary").arg(src))));
            result.values.insert(
                QStringLiteral("music.track.%1.foreground.secondary").arg(i),
                colorToCssHex(snapshot.color(QStringLiteral("music.track.%1.foreground.secondary").arg(src))));
        }
        return result;
    }

    CoreColorSchemeProvider::CoreColorSchemeProvider(QObject *parent)
        : ColorScheme::IColorSchemeProvider(parent) {
    }

    CoreColorSchemeProvider::~CoreColorSchemeProvider() = default;

    QString CoreColorSchemeProvider::providerId() const {
        return QStringLiteral("org.diffscope.core");
    }

    QList<ColorScheme::ColorSchemeEntry> CoreColorSchemeProvider::entries() const {
        using Entry = ColorScheme::ColorSchemeEntry;
        const QString uiCat = QStringLiteral("ui");
        const QString musicCat = QStringLiteral("music");

        QList<Entry> list = {
            Entry::color(QStringLiteral("ui.accent"), QStringLiteral("#5566ff"), QColor::fromRgb(0x5566ff), uiCat),
            Entry::color(QStringLiteral("ui.success"), QStringLiteral("@ui.accent"), QColor::fromRgb(0x5566ff), uiCat),
            Entry::color(QStringLiteral("ui.info"), QStringLiteral("@ui.accent"), QColor::fromRgb(0x5566ff), uiCat),
            Entry::color(QStringLiteral("ui.warning"), QStringLiteral("#cb8743"), QColor::fromRgb(0xcb8743), uiCat),
            Entry::color(QStringLiteral("ui.error"), QStringLiteral("#cc4455"), QColor::fromRgb(0xcc4455), uiCat),
            Entry::color(QStringLiteral("ui.link"), QStringLiteral("@ui.accent"), QColor::fromRgb(0x5566ff), uiCat),
            Entry::color(QStringLiteral("ui.highlight"), QStringLiteral("#b28300"), QColor::fromRgb(0xb28300), uiCat),

            Entry::color(QStringLiteral("ui.background.primary"), QStringLiteral("#212124"), QColor::fromRgb(0x212124), uiCat),
            Entry::color(QStringLiteral("ui.background.secondary"), QStringLiteral("#232427"), QColor::fromRgb(0x232427), uiCat),
            Entry::color(QStringLiteral("ui.background.tertiary"), QStringLiteral("#252629"), QColor::fromRgb(0x252629), uiCat),
            Entry::color(QStringLiteral("ui.background.quaternary"), QStringLiteral("#313235"), QColor::fromRgb(0x313235), uiCat),
            Entry::color(QStringLiteral("ui.popup.background"), QStringLiteral("@ui.control.button"), QColor::fromRgb(0x333437), uiCat),
            Entry::color(QStringLiteral("ui.tooltip.background"), QStringLiteral("@ui.background.quaternary"), QColor::fromRgb(0x313235), uiCat),
            Entry::color(QStringLiteral("ui.overlay.modal"), QStringLiteral("@ui.shadow | alpha(0.5)"), QColor::fromRgba(0x80101113), uiCat),
            Entry::color(QStringLiteral("ui.overlay.modeless"), QStringLiteral("@ui.shadow | alpha(0.12)"), QColor::fromRgba(0x1f101113), uiCat),

            Entry::color(QStringLiteral("ui.border.control"), QStringLiteral("#4a4b4c"), QColor::fromRgb(0x4a4b4c), uiCat),
            Entry::color(QStringLiteral("ui.border.container"), QStringLiteral("@ui.border.control"), QColor::fromRgb(0x4a4b4c), uiCat),
            Entry::color(QStringLiteral("ui.border.separator"), QStringLiteral("@ui.border.container"), QColor::fromRgb(0x4a4b4c), uiCat),
            Entry::color(QStringLiteral("ui.border.focus"), QStringLiteral("@ui.accent"), QColor::fromRgb(0x5566ff), uiCat),
            Entry::color(QStringLiteral("ui.border.navigation"), QStringLiteral("#ffffff"), QColor::fromRgb(0xffffff), uiCat),
            Entry::color(QStringLiteral("ui.border.flatButtonHighContrast"), QStringLiteral("transparent"), QColor(Qt::transparent), uiCat),
            Entry::color(QStringLiteral("ui.splitter"), QStringLiteral("#121315"), QColor::fromRgb(0x121315), uiCat),
            Entry::color(QStringLiteral("ui.splitter.pressed"), QStringLiteral("@ui.accent"), QColor::fromRgb(0x5566ff), uiCat),
            Entry::color(QStringLiteral("ui.paneSeparator"), QStringLiteral("#343538"), QColor::fromRgb(0x343538), uiCat),
            Entry::color(QStringLiteral("ui.shadow"), QStringLiteral("#101113"), QColor::fromRgb(0x101113), uiCat),

            Entry::color(QStringLiteral("ui.foreground.primary"), QStringLiteral("#dadada"), QColor::fromRgb(0xdadada), uiCat),
            Entry::color(QStringLiteral("ui.foreground.secondary"), QStringLiteral("@ui.foreground.primary | alpha(0.627451)"), QColor::fromRgba(0xa0dadada), uiCat),
            Entry::color(QStringLiteral("ui.foreground.accent.primary"), QStringLiteral("#fcfcfc"), QColor::fromRgb(0xfcfcfc), uiCat),
            Entry::color(QStringLiteral("ui.foreground.accent.secondary"), QStringLiteral("@ui.foreground.accent.primary | alpha(0.627451)"), QColor::fromRgba(0xa0fcfcfc), uiCat),
            Entry::color(QStringLiteral("ui.foreground.warning.primary"), QStringLiteral("@ui.foreground.accent.primary"), QColor::fromRgb(0xfcfcfc), uiCat),
            Entry::color(QStringLiteral("ui.foreground.warning.secondary"), QStringLiteral("@ui.foreground.warning.primary | alpha(0.627451)"), QColor::fromRgba(0xa0fcfcfc), uiCat),
            Entry::color(QStringLiteral("ui.foreground.error.primary"), QStringLiteral("@ui.foreground.accent.primary"), QColor::fromRgb(0xfcfcfc), uiCat),
            Entry::color(QStringLiteral("ui.foreground.error.secondary"), QStringLiteral("@ui.foreground.error.primary | alpha(0.627451)"), QColor::fromRgba(0xa0fcfcfc), uiCat),

            Entry::color(QStringLiteral("ui.control.button"), QStringLiteral("#333437"), QColor::fromRgb(0x333437), uiCat),
            Entry::color(QStringLiteral("ui.control.textField"), QStringLiteral("#27282b"), QColor::fromRgb(0x27282b), uiCat),
            Entry::color(QStringLiteral("ui.control.textSelection"), QStringLiteral("@ui.accent"), QColor::fromRgb(0x5566ff), uiCat),
            Entry::color(QStringLiteral("ui.control.menuItemHovered"), QStringLiteral("@ui.accent"), QColor::fromRgb(0x5566ff), uiCat),
            Entry::color(QStringLiteral("ui.control.tabBar"), QStringLiteral("@ui.control.button"), QColor::fromRgb(0x333437), uiCat),
            Entry::color(QStringLiteral("ui.control.track"), QStringLiteral("@ui.control.button"), QColor::fromRgb(0x333437), uiCat),
            Entry::color(QStringLiteral("ui.control.sliderThumb"), QStringLiteral("@ui.foreground.primary"), QColor::fromRgb(0xdadada), uiCat),
            Entry::color(QStringLiteral("ui.control.scrollBar"), QStringLiteral("#7f7f7f7f"), QColor::fromRgba(0x7f7f7f7f), uiCat),
            Entry::color(QStringLiteral("ui.control.closeButtonHovered"), QStringLiteral("#e81123"), QColor::fromRgb(0xe81123), uiCat),
            Entry::color(QStringLiteral("ui.control.closeButtonPressed"), QStringLiteral("#9e1e2a"), QColor::fromRgb(0x9e1e2a), uiCat),

            Entry::colorChange(QStringLiteral("ui.state.controlDisabled"), QStringLiteral("topBlend(#00000033)"), SVS::ColorChange{SVS::TopBlendColorFilter{QColor::fromRgba(0x33000000)}}, uiCat),
            Entry::colorChange(QStringLiteral("ui.state.controlHovered"), QStringLiteral("topBlend(#ffffff1a)"), SVS::ColorChange{SVS::TopBlendColorFilter{QColor::fromRgba(0x1affffff)}}, uiCat),
            Entry::colorChange(QStringLiteral("ui.state.controlPressed"), QStringLiteral("identity"), SVS::ColorChange{}, uiCat),
            Entry::colorChange(QStringLiteral("ui.state.controlChecked"), QStringLiteral("topBlend(#ffffff1a)"), SVS::ColorChange{SVS::TopBlendColorFilter{QColor::fromRgba(0x1affffff)}}, uiCat),
            Entry::colorChange(QStringLiteral("ui.state.foregroundDisabled"), QStringLiteral("alpha(0.5)"), SVS::ColorChange{SVS::AlphaColorFilter{0.5}}, uiCat),
            Entry::colorChange(QStringLiteral("ui.state.foregroundHovered"), QStringLiteral("identity"), SVS::ColorChange{}, uiCat),
            Entry::colorChange(QStringLiteral("ui.state.foregroundPressed"), QStringLiteral("alpha(0.8)"), SVS::ColorChange{SVS::AlphaColorFilter{0.8}}, uiCat),
            Entry::colorChange(QStringLiteral("ui.state.systemButtonHovered"), QStringLiteral("alpha(0.2)"), SVS::ColorChange{SVS::AlphaColorFilter{0.2}}, uiCat),
            Entry::colorChange(QStringLiteral("ui.state.systemButtonPressed"), QStringLiteral("alpha(0.1)"), SVS::ColorChange{SVS::AlphaColorFilter{0.1}}, uiCat),

            Entry::colorChange(QStringLiteral("ui.docking.headerActiveChange"), QStringLiteral("topBlend(@ui.accent | alpha(0.15))"), SVS::ColorChange{SVS::TopBlendColorFilter{QColor::fromRgba(0x265566ff)}}, uiCat),
            Entry::color(QStringLiteral("ui.docking.dropGuide"), QStringLiteral("@ui.foreground.primary | alpha(0.16)"), QColor::fromRgba(0x29dadada), uiCat),
            Entry::color(QStringLiteral("ui.docking.dropGuideHighlighted"), QStringLiteral("@ui.accent | alpha(0.25)"), QColor::fromRgba(0x405566ff), uiCat),
            Entry::colorChange(QStringLiteral("ui.annotation.titleChange"), QStringLiteral("alpha(0.72) | bottomBlend(@ui.background.primary)"), SVS::ColorChange{SVS::AlphaColorFilter{0.72}, SVS::BottomBlendColorFilter{QColor::fromRgb(0x212124)}}, uiCat),
            Entry::colorChange(QStringLiteral("ui.annotation.contentChange"), QStringLiteral("alpha(0.16) | bottomBlend(@ui.background.primary)"), SVS::ColorChange{SVS::AlphaColorFilter{0.16}, SVS::BottomBlendColorFilter{QColor::fromRgb(0x212124)}}, uiCat),
        };

        static const QList<QRgb> kDefaultTrackColors = {
            0x5566ff, 0x994ce8, 0xc333b5, 0xdd1b71, 0xe12b00, 0xb36700,
            0x967a00, 0x6e8900, 0x00954d, 0x009082, 0x008ca0, 0x0084c8,
        };
        for (int i = 0; i < kDefaultTrackColors.size(); ++i) {
            const QColor fallback = QColor::fromRgb(kDefaultTrackColors.at(i));
            const QString colorExpr = i == 0 ? QStringLiteral("@ui.accent") : fallback.name(QColor::HexRgb);
            list.append(Entry::color(
                QStringLiteral("music.track.%1.color").arg(i),
                colorExpr,
                fallback,
                musicCat));
            list.append(Entry::color(
                QStringLiteral("music.track.%1.foreground.primary").arg(i),
                QStringLiteral("@ui.foreground.accent.primary"),
                QColor::fromRgb(0xfcfcfc),
                musicCat));
            list.append(Entry::color(
                QStringLiteral("music.track.%1.foreground.secondary").arg(i),
                QStringLiteral("@music.track.%1.foreground.primary | alpha(0.627451)").arg(i),
                QColor::fromRgba(0xa0fcfcfc),
                musicCat));
        }

        list.append(Entry::color(QStringLiteral("music.clavier.whiteKey"), QStringLiteral("#f8f9fa"), QColor::fromRgb(0xf8f9fa), musicCat));
        list.append(Entry::color(QStringLiteral("music.clavier.blackKey"), QStringLiteral("#212529"), QColor::fromRgb(0x212529), musicCat));
        list.append(Entry::color(QStringLiteral("music.clavier.whiteKeyText"), QStringLiteral("#252525"), QColor::fromRgb(0x252525), musicCat));
        list.append(Entry::color(QStringLiteral("music.clavier.blackKeyText"), QStringLiteral("#dadada"), QColor::fromRgb(0xdadada), musicCat));

        return list;
    }

    void CoreColorSchemeProvider::apply(const ColorScheme::ColorSchemeSnapshot &snapshot) {
        auto *theme = SVS::Theme::defaultTheme();
        theme->setAccentColor(snapshot.color(QStringLiteral("ui.accent")));
        theme->setSuccessColor(snapshot.color(QStringLiteral("ui.success")));
        theme->setInfoColor(snapshot.color(QStringLiteral("ui.info")));
        theme->setWarningColor(snapshot.color(QStringLiteral("ui.warning")));
        theme->setErrorColor(snapshot.color(QStringLiteral("ui.error")));
        theme->setLinkColor(snapshot.color(QStringLiteral("ui.link")));
        theme->setHighlightColor(snapshot.color(QStringLiteral("ui.highlight")));

        theme->setBackgroundPrimaryColor(snapshot.color(QStringLiteral("ui.background.primary")));
        theme->setBackgroundSecondaryColor(snapshot.color(QStringLiteral("ui.background.secondary")));
        theme->setBackgroundTertiaryColor(snapshot.color(QStringLiteral("ui.background.tertiary")));
        theme->setBackgroundQuaternaryColor(snapshot.color(QStringLiteral("ui.background.quaternary")));
        theme->setPopupBackgroundColor(snapshot.color(QStringLiteral("ui.popup.background")));
        theme->setTooltipBackgroundColor(snapshot.color(QStringLiteral("ui.tooltip.background")));
        theme->setModalOverlayColor(snapshot.color(QStringLiteral("ui.overlay.modal")));
        theme->setModelessOverlayColor(snapshot.color(QStringLiteral("ui.overlay.modeless")));

        theme->setControlBorderColor(snapshot.color(QStringLiteral("ui.border.control")));
        theme->setContainerBorderColor(snapshot.color(QStringLiteral("ui.border.container")));
        theme->setSeparatorColor(snapshot.color(QStringLiteral("ui.border.separator")));
        theme->setFocusBorderColor(snapshot.color(QStringLiteral("ui.border.focus")));
        theme->setNavigationColor(snapshot.color(QStringLiteral("ui.border.navigation")));
        theme->setFlatButtonHighContrastBorderColor(snapshot.color(QStringLiteral("ui.border.flatButtonHighContrast")));
        theme->setSplitterColor(snapshot.color(QStringLiteral("ui.splitter")));
        theme->setPressedSplitterColor(snapshot.color(QStringLiteral("ui.splitter.pressed")));
        theme->setPaneSeparatorColor(snapshot.color(QStringLiteral("ui.paneSeparator")));
        theme->setShadowColor(snapshot.color(QStringLiteral("ui.shadow")));

        theme->setForegroundPrimaryColor(snapshot.color(QStringLiteral("ui.foreground.primary")));
        theme->setForegroundSecondaryColor(snapshot.color(QStringLiteral("ui.foreground.secondary")));
        theme->setAccentForegroundPrimaryColor(snapshot.color(QStringLiteral("ui.foreground.accent.primary")));
        theme->setAccentForegroundSecondaryColor(snapshot.color(QStringLiteral("ui.foreground.accent.secondary")));
        theme->setWarningForegroundPrimaryColor(snapshot.color(QStringLiteral("ui.foreground.warning.primary")));
        theme->setWarningForegroundSecondaryColor(snapshot.color(QStringLiteral("ui.foreground.warning.secondary")));
        theme->setErrorForegroundPrimaryColor(snapshot.color(QStringLiteral("ui.foreground.error.primary")));
        theme->setErrorForegroundSecondaryColor(snapshot.color(QStringLiteral("ui.foreground.error.secondary")));

        theme->setButtonColor(snapshot.color(QStringLiteral("ui.control.button")));
        theme->setTextFieldColor(snapshot.color(QStringLiteral("ui.control.textField")));
        theme->setTextSelectionColor(snapshot.color(QStringLiteral("ui.control.textSelection")));
        theme->setMenuItemHoveredColor(snapshot.color(QStringLiteral("ui.control.menuItemHovered")));
        theme->setTabBarColor(snapshot.color(QStringLiteral("ui.control.tabBar")));
        theme->setTrackColor(snapshot.color(QStringLiteral("ui.control.track")));
        theme->setSliderThumbColor(snapshot.color(QStringLiteral("ui.control.sliderThumb")));
        theme->setScrollBarColor(snapshot.color(QStringLiteral("ui.control.scrollBar")));
        theme->setCloseButtonHoveredColor(snapshot.color(QStringLiteral("ui.control.closeButtonHovered")));
        theme->setCloseButtonPressedColor(snapshot.color(QStringLiteral("ui.control.closeButtonPressed")));

        theme->setControlDisabledColorChange(snapshot.colorChange(QStringLiteral("ui.state.controlDisabled")));
        theme->setControlHoveredColorChange(snapshot.colorChange(QStringLiteral("ui.state.controlHovered")));
        theme->setControlPressedColorChange(snapshot.colorChange(QStringLiteral("ui.state.controlPressed")));
        theme->setControlCheckedColorChange(snapshot.colorChange(QStringLiteral("ui.state.controlChecked")));
        theme->setForegroundDisabledColorChange(snapshot.colorChange(QStringLiteral("ui.state.foregroundDisabled")));
        theme->setForegroundHoveredColorChange(snapshot.colorChange(QStringLiteral("ui.state.foregroundHovered")));
        theme->setForegroundPressedColorChange(snapshot.colorChange(QStringLiteral("ui.state.foregroundPressed")));
        theme->setSystemButtonHoveredColorChange(snapshot.colorChange(QStringLiteral("ui.state.systemButtonHovered")));
        theme->setSystemButtonPressedColorChange(snapshot.colorChange(QStringLiteral("ui.state.systemButtonPressed")));

        theme->setDockingPanelHeaderActiveColorChange(snapshot.colorChange(QStringLiteral("ui.docking.headerActiveChange")));
        theme->setDockingDropGuideColor(snapshot.color(QStringLiteral("ui.docking.dropGuide")));
        theme->setDockingDropGuideHighlightedColor(snapshot.color(QStringLiteral("ui.docking.dropGuideHighlighted")));
        theme->setAnnotationPopupTitleColorChange(snapshot.colorChange(QStringLiteral("ui.annotation.titleChange")));
        theme->setAnnotationPopupContentColorChange(snapshot.colorChange(QStringLiteral("ui.annotation.contentChange")));

        QList<QColor> trackColors;
        QList<QColor> trackFgPrimary;
        QList<QColor> trackFgSecondary;
        trackColors.reserve(12);
        trackFgPrimary.reserve(12);
        trackFgSecondary.reserve(12);
        for (int i = 0; i < 12; ++i) {
            trackColors.append(snapshot.color(QStringLiteral("music.track.%1.color").arg(i)));
            trackFgPrimary.append(snapshot.color(QStringLiteral("music.track.%1.foreground.primary").arg(i)));
            trackFgSecondary.append(snapshot.color(QStringLiteral("music.track.%1.foreground.secondary").arg(i)));
        }
        CoreInterface::trackColorSchema()->setSchema(trackColors, trackFgPrimary, trackFgSecondary);

        auto *clavier = CoreInterface::clavierColorSchema();
        clavier->setWhiteKeyColor(snapshot.color(QStringLiteral("music.clavier.whiteKey")));
        clavier->setBlackKeyColor(snapshot.color(QStringLiteral("music.clavier.blackKey")));
        clavier->setWhiteKeyTextColor(snapshot.color(QStringLiteral("music.clavier.whiteKeyText")));
        clavier->setBlackKeyTextColor(snapshot.color(QStringLiteral("music.clavier.blackKeyText")));
    }

    void CoreColorSchemeProvider::loadPersistedState(ColorScheme::ColorSchemeManager *manager) {
        if (!manager) {
            return;
        }
        auto *settings = RuntimeInterface::settings();
        settings->beginGroup(QLatin1String(kSettingsGroup));
        const QString presetId = settings->value(QLatin1String(kCurrentPresetIdKey), QStringLiteral("dark")).toString();
        const QVariantMap varsMap = settings->value(QLatin1String(kOverrideVariablesKey)).toMap();
        const QVariantMap valuesMap = settings->value(QLatin1String(kOverrideValuesKey)).toMap();
        settings->endGroup();

        auto *state = RuntimeInterface::state();
        state->beginGroup(QLatin1String(kSettingsGroup));
        const auto order = state->value(QLatin1String(kUserPresetOrderKey)).toStringList();
        state->endGroup();
        connect(manager, &ColorScheme::ColorSchemeManager::presetsChanged, manager, [manager] {
            auto *state = RuntimeInterface::state();
            state->beginGroup(QLatin1String(kSettingsGroup));
            state->setValue(QLatin1String(kUserPresetOrderKey), manager->userPresetOrder());
            state->endGroup();
        });
        manager->reloadUserPresets(order);
        manager->setCurrentPresetId(manager->hasPreset(presetId) ? presetId : QStringLiteral("dark"));
        manager->setRuntimeOverride(variantMapToStringHash(varsMap), variantMapToStringHash(valuesMap));
    }

    void CoreColorSchemeProvider::savePersistedState(const ColorScheme::ColorSchemeManager *manager) {
        if (!manager) {
            return;
        }
        auto *settings = RuntimeInterface::settings();
        settings->beginGroup(QLatin1String(kSettingsGroup));
        settings->setValue(QLatin1String(kCurrentPresetIdKey), manager->currentPresetId());
        settings->setValue(QLatin1String(kOverrideVariablesKey), stringHashToVariantMap(manager->runtimeOverrideVariables()));
        settings->setValue(QLatin1String(kOverrideValuesKey), stringHashToVariantMap(manager->runtimeOverrideValues()));
        settings->endGroup();
    }

}
