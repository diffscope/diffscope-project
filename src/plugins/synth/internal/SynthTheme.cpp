// SPDX-FileCopyrightText: Team OpenVPI
// SPDX-License-Identifier: LGPL-3.0-or-later

#include "SynthTheme.h"

namespace Synth::Internal {

    static SynthTheme *m_instance = nullptr;

    SynthTheme::SynthTheme(QObject *parent)
        : QObject(parent) {
        Q_ASSERT(!m_instance);
        m_instance = this;
    }

    SynthTheme::~SynthTheme() {
        m_instance = nullptr;
    }

    SynthTheme *SynthTheme::instance() {
        return m_instance;
    }

    void SynthTheme::setTempoPlotCandidateBeatColor(const QColor &color) {
        if (m_tempoPlotCandidateBeatColor == color) {
            return;
        }
        m_tempoPlotCandidateBeatColor = color;
        Q_EMIT tempoPlotCandidateBeatColorChanged();
    }

    void SynthTheme::setTempoPlotDetectedBeatColor(const QColor &color) {
        if (m_tempoPlotDetectedBeatColor == color) {
            return;
        }
        m_tempoPlotDetectedBeatColor = color;
        Q_EMIT tempoPlotDetectedBeatColorChanged();
    }

}
