// SPDX-FileCopyrightText: Team OpenVPI
// SPDX-License-Identifier: LGPL-3.0-or-later

#include "SynthVisualizerColorSchemeProvider.h"

#include <SVSCraftGui/ColorChange.h>

#include <synthvisualizer/internal/SynthVisualizerTheme.h>

namespace SynthVisualizer::Internal {

    SynthVisualizerColorSchemeProvider::SynthVisualizerColorSchemeProvider(QObject *parent)
        : ColorScheme::IColorSchemeProvider(parent) {
    }

    SynthVisualizerColorSchemeProvider::~SynthVisualizerColorSchemeProvider() = default;

    QString SynthVisualizerColorSchemeProvider::providerId() const {
        return QStringLiteral("org.diffscope.synthvisualizer");
    }

    QList<ColorScheme::ColorSchemeEntry> SynthVisualizerColorSchemeProvider::entries() const {
        using Entry = ColorScheme::ColorSchemeEntry;
        const QString cat = QStringLiteral("synthVisualizer");
        return {
            Entry::colorChange(QStringLiteral("synthVisualizer.clipWaveformChange"), QStringLiteral("alpha(0.5)"), SVS::ColorChange{SVS::AlphaColorFilter{0.5}}, cat),
            Entry::colorChange(QStringLiteral("synthVisualizer.backgroundWaveformChange"), QStringLiteral("alpha(0.25)"), SVS::ColorChange{SVS::AlphaColorFilter{0.25}}, cat),
            Entry::color(QStringLiteral("synthVisualizer.statusPending"), QStringLiteral("@ui.control.button"), QColor::fromRgb(0x333437), cat),
            Entry::color(QStringLiteral("synthVisualizer.statusFailed"), QStringLiteral("@ui.error"), QColor::fromRgb(0xcc4455), cat),
            Entry::color(QStringLiteral("synthVisualizer.statusPulse"), QStringLiteral("@ui.foreground.secondary"), QColor::fromRgba(0xa0dadada), cat),
        };
    }

    void SynthVisualizerColorSchemeProvider::apply(const ColorScheme::ColorSchemeSnapshot &snapshot) {
        auto *theme = SynthVisualizerTheme::instance();
        theme->setClipWaveformColorChange(snapshot.colorChange(QStringLiteral("synthVisualizer.clipWaveformChange")));
        theme->setBackgroundWaveformColorChange(snapshot.colorChange(QStringLiteral("synthVisualizer.backgroundWaveformChange")));
        theme->setStatusPendingColor(snapshot.color(QStringLiteral("synthVisualizer.statusPending")));
        theme->setStatusFailedColor(snapshot.color(QStringLiteral("synthVisualizer.statusFailed")));
        theme->setStatusPulseColor(snapshot.color(QStringLiteral("synthVisualizer.statusPulse")));
    }

}
