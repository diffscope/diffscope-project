// SPDX-FileCopyrightText: Team OpenVPI
// SPDX-License-Identifier: LGPL-3.0-or-later

#include "AudioColorSchemeProvider.h"

#include <audio/AudioTheme.h>

namespace Audio::Internal {

    AudioColorSchemeProvider::AudioColorSchemeProvider(QObject *parent)
        : ColorScheme::IColorSchemeProvider(parent) {
    }

    AudioColorSchemeProvider::~AudioColorSchemeProvider() = default;

    QString AudioColorSchemeProvider::providerId() const {
        return QStringLiteral("org.diffscope.audio");
    }

    QList<ColorScheme::ColorSchemeEntry> AudioColorSchemeProvider::entries() const {
        using Entry = ColorScheme::ColorSchemeEntry;
        const QString cat = QStringLiteral("audio");
        return {
            Entry::color(QStringLiteral("audio.graph.background"), QStringLiteral("@ui.background.tertiary"), QColor::fromRgb(0x252629), cat),
            Entry::color(QStringLiteral("audio.graph.grid"), QStringLiteral("@ui.border.control"), QColor::fromRgb(0x4a4b4c), cat),
            Entry::color(QStringLiteral("audio.graph.responseCurve"), QStringLiteral("@ui.foreground.primary"), QColor::fromRgb(0xdadada), cat),
            Entry::color(QStringLiteral("audio.graph.referenceCurve"), QStringLiteral("@ui.foreground.secondary"), QColor::fromRgba(0xa0dadada), cat),
            Entry::color(QStringLiteral("audio.graph.activeCurve"), QStringLiteral("@ui.accent"), QColor::fromRgb(0x5566ff), cat),
            Entry::color(QStringLiteral("audio.graph.spectrumFill"), QStringLiteral("@ui.accent | alpha(0.18)"), QColor::fromRgba(0x2e5566ff), cat),
            Entry::color(QStringLiteral("audio.graph.spectrumStroke"), QStringLiteral("@ui.accent | alpha(0.36)"), QColor::fromRgba(0x5c5566ff), cat),
            Entry::color(QStringLiteral("audio.graph.inactiveMask"), QStringLiteral("@ui.foreground.primary | alpha(0.12)"), QColor::fromRgba(0x1fdadada), cat),
            Entry::color(QStringLiteral("audio.graph.thresholdLine"), QStringLiteral("@ui.foreground.primary"), QColor::fromRgb(0xdadada), cat),
            Entry::color(QStringLiteral("audio.meter.gainReduction"), QStringLiteral("@audio.meter.high"), QColor::fromRgb(0xff2c00), cat),
            Entry::color(QStringLiteral("audio.meter.background"), QStringLiteral("@editor.meter.background"), QColor::fromRgb(0x111112), cat),
            Entry::color(QStringLiteral("audio.meter.low"), QStringLiteral("@editor.meter.low"), QColor::fromRgb(0x00c853), cat),
            Entry::color(QStringLiteral("audio.meter.medium"), QStringLiteral("@editor.meter.medium"), QColor::fromRgb(0xffab00), cat),
            Entry::color(QStringLiteral("audio.meter.high"), QStringLiteral("@editor.meter.high"), QColor::fromRgb(0xff2c00), cat),
        };
    }

    void AudioColorSchemeProvider::apply(const ColorScheme::ColorSchemeSnapshot &snapshot) {
        auto *theme = AudioTheme::instance();
        theme->setGraphBackgroundColor(snapshot.color(QStringLiteral("audio.graph.background")));
        theme->setGraphGridColor(snapshot.color(QStringLiteral("audio.graph.grid")));
        theme->setGraphResponseCurveColor(snapshot.color(QStringLiteral("audio.graph.responseCurve")));
        theme->setGraphReferenceCurveColor(snapshot.color(QStringLiteral("audio.graph.referenceCurve")));
        theme->setGraphActiveCurveColor(snapshot.color(QStringLiteral("audio.graph.activeCurve")));
        theme->setGraphSpectrumFillColor(snapshot.color(QStringLiteral("audio.graph.spectrumFill")));
        theme->setGraphSpectrumStrokeColor(snapshot.color(QStringLiteral("audio.graph.spectrumStroke")));
        theme->setGraphInactiveMaskColor(snapshot.color(QStringLiteral("audio.graph.inactiveMask")));
        theme->setGraphThresholdLineColor(snapshot.color(QStringLiteral("audio.graph.thresholdLine")));
        theme->setMeterGainReductionColor(snapshot.color(QStringLiteral("audio.meter.gainReduction")));
        theme->setMeterBackgroundColor(snapshot.color(QStringLiteral("audio.meter.background")));
        theme->setMeterLowColor(snapshot.color(QStringLiteral("audio.meter.low")));
        theme->setMeterMediumColor(snapshot.color(QStringLiteral("audio.meter.medium")));
        theme->setMeterHighColor(snapshot.color(QStringLiteral("audio.meter.high")));
    }

}
