// SPDX-FileCopyrightText: Team OpenVPI
// SPDX-License-Identifier: LGPL-3.0-or-later

#ifndef DIFFSCOPE_SYNTHVISUALIZER_SYNTHVISUALIZERTHEME_H
#define DIFFSCOPE_SYNTHVISUALIZER_SYNTHVISUALIZERTHEME_H

#include <QColor>
#include <QObject>
#include <qqmlintegration.h>

#include <SVSCraftGui/ColorChange.h>

class QJSEngine;
class QQmlEngine;

namespace SynthVisualizer::Internal {

    class SynthVisualizerPlugin;

    class SynthVisualizerTheme : public QObject {
        Q_OBJECT
        QML_ELEMENT
        QML_SINGLETON
        Q_PROPERTY(SVS::ColorChange clipWaveformColorChange READ clipWaveformColorChange WRITE setClipWaveformColorChange NOTIFY clipWaveformColorChangeChanged)
        Q_PROPERTY(SVS::ColorChange backgroundWaveformColorChange READ backgroundWaveformColorChange WRITE setBackgroundWaveformColorChange NOTIFY backgroundWaveformColorChangeChanged)
        Q_PROPERTY(QColor statusPendingColor READ statusPendingColor WRITE setStatusPendingColor NOTIFY statusPendingColorChanged)
        Q_PROPERTY(QColor statusFailedColor READ statusFailedColor WRITE setStatusFailedColor NOTIFY statusFailedColorChanged)
        Q_PROPERTY(QColor statusPulseColor READ statusPulseColor WRITE setStatusPulseColor NOTIFY statusPulseColorChanged)
    public:
        static SynthVisualizerTheme *instance();
        static inline SynthVisualizerTheme *create(QQmlEngine *, QJSEngine *) { return instance(); }

        SVS::ColorChange clipWaveformColorChange() const { return m_clipWaveformColorChange; }
        void setClipWaveformColorChange(const SVS::ColorChange &v);

        SVS::ColorChange backgroundWaveformColorChange() const { return m_backgroundWaveformColorChange; }
        void setBackgroundWaveformColorChange(const SVS::ColorChange &v);

        QColor statusPendingColor() const { return m_statusPendingColor; }
        void setStatusPendingColor(const QColor &v);

        QColor statusFailedColor() const { return m_statusFailedColor; }
        void setStatusFailedColor(const QColor &v);

        QColor statusPulseColor() const { return m_statusPulseColor; }
        void setStatusPulseColor(const QColor &v);

    Q_SIGNALS:
        void clipWaveformColorChangeChanged();
        void backgroundWaveformColorChangeChanged();
        void statusPendingColorChanged();
        void statusFailedColorChanged();
        void statusPulseColorChanged();

    private:
        explicit SynthVisualizerTheme(QObject *parent = nullptr);
        ~SynthVisualizerTheme() override;

        friend class SynthVisualizerPlugin;

        SVS::ColorChange m_clipWaveformColorChange{SVS::AlphaColorFilter{0.5}};
        SVS::ColorChange m_backgroundWaveformColorChange{SVS::AlphaColorFilter{0.25}};
        QColor m_statusPendingColor{QColor::fromRgb(0x333437)};
        QColor m_statusFailedColor{QColor::fromRgb(0xcc4455)};
        QColor m_statusPulseColor{QColor::fromRgba(0xa0dadada)};
    };

}

#endif // DIFFSCOPE_SYNTHVISUALIZER_SYNTHVISUALIZERTHEME_H
