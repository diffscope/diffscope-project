// SPDX-FileCopyrightText: Team OpenVPI
// SPDX-License-Identifier: LGPL-3.0-or-later

#include "SynthColorSchemeProvider.h"

#include <synth/internal/SynthTheme.h>

namespace Synth::Internal {

    SynthColorSchemeProvider::SynthColorSchemeProvider(QObject *parent)
        : ColorScheme::IColorSchemeProvider(parent) {
    }

    SynthColorSchemeProvider::~SynthColorSchemeProvider() = default;

    QString SynthColorSchemeProvider::providerId() const {
        return QStringLiteral("org.diffscope.synth");
    }

    QList<ColorScheme::ColorSchemeEntry> SynthColorSchemeProvider::entries() const {
        using Entry = ColorScheme::ColorSchemeEntry;
        const QString cat = QStringLiteral("synth");
        return {
            Entry::color(
                QStringLiteral("synth.tempoPlot.candidateBeat"),
                QStringLiteral("@ui.accent | alpha(0.45)"),
                QColor::fromRgba(0x735566ff),
                cat),
            Entry::color(
                QStringLiteral("synth.tempoPlot.detectedBeat"),
                QStringLiteral("@ui.foreground.primary"),
                QColor::fromRgb(0xdadada),
                cat),
        };
    }

    void SynthColorSchemeProvider::apply(const ColorScheme::ColorSchemeSnapshot &snapshot) {
        auto *theme = SynthTheme::instance();
        theme->setTempoPlotCandidateBeatColor(snapshot.color(QStringLiteral("synth.tempoPlot.candidateBeat")));
        theme->setTempoPlotDetectedBeatColor(snapshot.color(QStringLiteral("synth.tempoPlot.detectedBeat")));
    }

}
