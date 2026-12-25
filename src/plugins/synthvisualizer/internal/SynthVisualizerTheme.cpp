// SPDX-FileCopyrightText: Team OpenVPI
// SPDX-License-Identifier: LGPL-3.0-or-later

#include "SynthVisualizerTheme.h"

namespace SynthVisualizer::Internal {

    static SynthVisualizerTheme *m_instance = nullptr;

    SynthVisualizerTheme::SynthVisualizerTheme(QObject *parent)
        : QObject(parent) {
        Q_ASSERT(!m_instance);
        m_instance = this;
    }

    SynthVisualizerTheme::~SynthVisualizerTheme() {
        m_instance = nullptr;
    }

    SynthVisualizerTheme *SynthVisualizerTheme::instance() {
        return m_instance;
    }

    void SynthVisualizerTheme::setClipWaveformColorChange(const SVS::ColorChange &v) {
        if (m_clipWaveformColorChange == v) {
            return;
        }
        m_clipWaveformColorChange = v;
        Q_EMIT clipWaveformColorChangeChanged();
    }

    void SynthVisualizerTheme::setBackgroundWaveformColorChange(const SVS::ColorChange &v) {
        if (m_backgroundWaveformColorChange == v) {
            return;
        }
        m_backgroundWaveformColorChange = v;
        Q_EMIT backgroundWaveformColorChangeChanged();
    }

    void SynthVisualizerTheme::setStatusPendingColor(const QColor &v) {
        if (m_statusPendingColor == v) {
            return;
        }
        m_statusPendingColor = v;
        Q_EMIT statusPendingColorChanged();
    }

    void SynthVisualizerTheme::setStatusFailedColor(const QColor &v) {
        if (m_statusFailedColor == v) {
            return;
        }
        m_statusFailedColor = v;
        Q_EMIT statusFailedColorChanged();
    }

    void SynthVisualizerTheme::setStatusPulseColor(const QColor &v) {
        if (m_statusPulseColor == v) {
            return;
        }
        m_statusPulseColor = v;
        Q_EMIT statusPulseColorChanged();
    }

}
