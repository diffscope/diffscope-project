// SPDX-FileCopyrightText: Team OpenVPI
// SPDX-License-Identifier: LGPL-3.0-or-later

#include "AudioTheme.h"
#include "AudioTheme_p.h"

namespace Audio {

    static AudioTheme *m_instance = nullptr;

    AudioTheme::AudioTheme(QObject *parent)
        : QObject(parent), d_ptr(new AudioThemePrivate) {
        Q_ASSERT(!m_instance);
        m_instance = this;
        d_ptr->q_ptr = this;
    }

    AudioTheme::~AudioTheme() {
        m_instance = nullptr;
    }

    AudioTheme *AudioTheme::instance() {
        return m_instance;
    }

    QColor AudioTheme::graphBackgroundColor() const {
        Q_D(const AudioTheme);
        return d->graphBackgroundColor;
    }

    void AudioTheme::setGraphBackgroundColor(const QColor &color) {
        Q_D(AudioTheme);
        if (d->graphBackgroundColor == color) {
            return;
        }
        d->graphBackgroundColor = color;
        Q_EMIT graphBackgroundColorChanged();
    }

    QColor AudioTheme::graphGridColor() const {
        Q_D(const AudioTheme);
        return d->graphGridColor;
    }

    void AudioTheme::setGraphGridColor(const QColor &color) {
        Q_D(AudioTheme);
        if (d->graphGridColor == color) {
            return;
        }
        d->graphGridColor = color;
        Q_EMIT graphGridColorChanged();
    }

    QColor AudioTheme::graphResponseCurveColor() const {
        Q_D(const AudioTheme);
        return d->graphResponseCurveColor;
    }

    void AudioTheme::setGraphResponseCurveColor(const QColor &color) {
        Q_D(AudioTheme);
        if (d->graphResponseCurveColor == color) {
            return;
        }
        d->graphResponseCurveColor = color;
        Q_EMIT graphResponseCurveColorChanged();
    }

    QColor AudioTheme::graphReferenceCurveColor() const {
        Q_D(const AudioTheme);
        return d->graphReferenceCurveColor;
    }

    void AudioTheme::setGraphReferenceCurveColor(const QColor &color) {
        Q_D(AudioTheme);
        if (d->graphReferenceCurveColor == color) {
            return;
        }
        d->graphReferenceCurveColor = color;
        Q_EMIT graphReferenceCurveColorChanged();
    }

    QColor AudioTheme::graphActiveCurveColor() const {
        Q_D(const AudioTheme);
        return d->graphActiveCurveColor;
    }

    void AudioTheme::setGraphActiveCurveColor(const QColor &color) {
        Q_D(AudioTheme);
        if (d->graphActiveCurveColor == color) {
            return;
        }
        d->graphActiveCurveColor = color;
        Q_EMIT graphActiveCurveColorChanged();
    }

    QColor AudioTheme::graphSpectrumFillColor() const {
        Q_D(const AudioTheme);
        return d->graphSpectrumFillColor;
    }

    void AudioTheme::setGraphSpectrumFillColor(const QColor &color) {
        Q_D(AudioTheme);
        if (d->graphSpectrumFillColor == color) {
            return;
        }
        d->graphSpectrumFillColor = color;
        Q_EMIT graphSpectrumFillColorChanged();
    }

    QColor AudioTheme::graphSpectrumStrokeColor() const {
        Q_D(const AudioTheme);
        return d->graphSpectrumStrokeColor;
    }

    void AudioTheme::setGraphSpectrumStrokeColor(const QColor &color) {
        Q_D(AudioTheme);
        if (d->graphSpectrumStrokeColor == color) {
            return;
        }
        d->graphSpectrumStrokeColor = color;
        Q_EMIT graphSpectrumStrokeColorChanged();
    }

    QColor AudioTheme::graphInactiveMaskColor() const {
        Q_D(const AudioTheme);
        return d->graphInactiveMaskColor;
    }

    void AudioTheme::setGraphInactiveMaskColor(const QColor &color) {
        Q_D(AudioTheme);
        if (d->graphInactiveMaskColor == color) {
            return;
        }
        d->graphInactiveMaskColor = color;
        Q_EMIT graphInactiveMaskColorChanged();
    }

    QColor AudioTheme::graphThresholdLineColor() const {
        Q_D(const AudioTheme);
        return d->graphThresholdLineColor;
    }

    void AudioTheme::setGraphThresholdLineColor(const QColor &color) {
        Q_D(AudioTheme);
        if (d->graphThresholdLineColor == color) {
            return;
        }
        d->graphThresholdLineColor = color;
        Q_EMIT graphThresholdLineColorChanged();
    }

    QColor AudioTheme::meterGainReductionColor() const {
        Q_D(const AudioTheme);
        return d->meterGainReductionColor;
    }

    void AudioTheme::setMeterGainReductionColor(const QColor &color) {
        Q_D(AudioTheme);
        if (d->meterGainReductionColor == color) {
            return;
        }
        d->meterGainReductionColor = color;
        Q_EMIT meterGainReductionColorChanged();
    }

    QColor AudioTheme::meterBackgroundColor() const {
        Q_D(const AudioTheme);
        return d->meterBackgroundColor;
    }

    void AudioTheme::setMeterBackgroundColor(const QColor &color) {
        Q_D(AudioTheme);
        if (d->meterBackgroundColor == color) {
            return;
        }
        d->meterBackgroundColor = color;
        Q_EMIT meterBackgroundColorChanged();
    }

    QColor AudioTheme::meterLowColor() const {
        Q_D(const AudioTheme);
        return d->meterLowColor;
    }

    void AudioTheme::setMeterLowColor(const QColor &color) {
        Q_D(AudioTheme);
        if (d->meterLowColor == color) {
            return;
        }
        d->meterLowColor = color;
        Q_EMIT meterLowColorChanged();
    }

    QColor AudioTheme::meterMediumColor() const {
        Q_D(const AudioTheme);
        return d->meterMediumColor;
    }

    void AudioTheme::setMeterMediumColor(const QColor &color) {
        Q_D(AudioTheme);
        if (d->meterMediumColor == color) {
            return;
        }
        d->meterMediumColor = color;
        Q_EMIT meterMediumColorChanged();
    }

    QColor AudioTheme::meterHighColor() const {
        Q_D(const AudioTheme);
        return d->meterHighColor;
    }

    void AudioTheme::setMeterHighColor(const QColor &color) {
        Q_D(AudioTheme);
        if (d->meterHighColor == color) {
            return;
        }
        d->meterHighColor = color;
        Q_EMIT meterHighColorChanged();
    }

}

#include "moc_AudioTheme.cpp"
