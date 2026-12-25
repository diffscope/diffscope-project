// SPDX-FileCopyrightText: Team OpenVPI
// SPDX-License-Identifier: LGPL-3.0-or-later

#ifndef DIFFSCOPE_SYNTH_SYNTHTHEME_H
#define DIFFSCOPE_SYNTH_SYNTHTHEME_H

#include <QColor>
#include <QObject>
#include <qqmlintegration.h>

class QJSEngine;
class QQmlEngine;

namespace Synth::Internal {

    class SynthPlugin;

    class SynthTheme : public QObject {
        Q_OBJECT
        QML_ELEMENT
        QML_SINGLETON
        Q_PROPERTY(QColor tempoPlotCandidateBeatColor READ tempoPlotCandidateBeatColor WRITE setTempoPlotCandidateBeatColor NOTIFY tempoPlotCandidateBeatColorChanged)
        Q_PROPERTY(QColor tempoPlotDetectedBeatColor READ tempoPlotDetectedBeatColor WRITE setTempoPlotDetectedBeatColor NOTIFY tempoPlotDetectedBeatColorChanged)
    public:
        static SynthTheme *instance();
        static inline SynthTheme *create(QQmlEngine *, QJSEngine *) { return instance(); }

        QColor tempoPlotCandidateBeatColor() const { return m_tempoPlotCandidateBeatColor; }
        void setTempoPlotCandidateBeatColor(const QColor &color);

        QColor tempoPlotDetectedBeatColor() const { return m_tempoPlotDetectedBeatColor; }
        void setTempoPlotDetectedBeatColor(const QColor &color);

    Q_SIGNALS:
        void tempoPlotCandidateBeatColorChanged();
        void tempoPlotDetectedBeatColorChanged();

    private:
        explicit SynthTheme(QObject *parent = nullptr);
        ~SynthTheme() override;

        friend class SynthPlugin;

        QColor m_tempoPlotCandidateBeatColor{QColor::fromRgba(0x735566ff)};
        QColor m_tempoPlotDetectedBeatColor{QColor::fromRgb(0xdadada)};
    };

}

#endif // DIFFSCOPE_SYNTH_SYNTHTHEME_H
