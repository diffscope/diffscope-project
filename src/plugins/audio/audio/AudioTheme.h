// SPDX-FileCopyrightText: Team OpenVPI
// SPDX-License-Identifier: LGPL-3.0-or-later

#ifndef DIFFSCOPE_AUDIO_AUDIOTHEME_H
#define DIFFSCOPE_AUDIO_AUDIOTHEME_H

#include <QColor>
#include <QObject>
#include <QScopedPointer>
#include <qqmlintegration.h>

#include <audio/audioglobal.h>

class QJSEngine;
class QQmlEngine;

namespace Audio {

    namespace Internal {
        class AudioPlugin;
    }

    class AudioThemePrivate;

    class AUDIO_EXPORT AudioTheme : public QObject {
        Q_OBJECT
        QML_ELEMENT
        QML_SINGLETON
        Q_DECLARE_PRIVATE(AudioTheme)
        Q_PROPERTY(QColor graphBackgroundColor READ graphBackgroundColor WRITE setGraphBackgroundColor NOTIFY graphBackgroundColorChanged)
        Q_PROPERTY(QColor graphGridColor READ graphGridColor WRITE setGraphGridColor NOTIFY graphGridColorChanged)
        Q_PROPERTY(QColor graphResponseCurveColor READ graphResponseCurveColor WRITE setGraphResponseCurveColor NOTIFY graphResponseCurveColorChanged)
        Q_PROPERTY(QColor graphReferenceCurveColor READ graphReferenceCurveColor WRITE setGraphReferenceCurveColor NOTIFY graphReferenceCurveColorChanged)
        Q_PROPERTY(QColor graphActiveCurveColor READ graphActiveCurveColor WRITE setGraphActiveCurveColor NOTIFY graphActiveCurveColorChanged)
        Q_PROPERTY(QColor graphSpectrumFillColor READ graphSpectrumFillColor WRITE setGraphSpectrumFillColor NOTIFY graphSpectrumFillColorChanged)
        Q_PROPERTY(QColor graphSpectrumStrokeColor READ graphSpectrumStrokeColor WRITE setGraphSpectrumStrokeColor NOTIFY graphSpectrumStrokeColorChanged)
        Q_PROPERTY(QColor graphInactiveMaskColor READ graphInactiveMaskColor WRITE setGraphInactiveMaskColor NOTIFY graphInactiveMaskColorChanged)
        Q_PROPERTY(QColor graphThresholdLineColor READ graphThresholdLineColor WRITE setGraphThresholdLineColor NOTIFY graphThresholdLineColorChanged)
        Q_PROPERTY(QColor meterGainReductionColor READ meterGainReductionColor WRITE setMeterGainReductionColor NOTIFY meterGainReductionColorChanged)
        Q_PROPERTY(QColor meterBackgroundColor READ meterBackgroundColor WRITE setMeterBackgroundColor NOTIFY meterBackgroundColorChanged)
        Q_PROPERTY(QColor meterLowColor READ meterLowColor WRITE setMeterLowColor NOTIFY meterLowColorChanged)
        Q_PROPERTY(QColor meterMediumColor READ meterMediumColor WRITE setMeterMediumColor NOTIFY meterMediumColorChanged)
        Q_PROPERTY(QColor meterHighColor READ meterHighColor WRITE setMeterHighColor NOTIFY meterHighColorChanged)
    public:
        static AudioTheme *instance();
        static inline AudioTheme *create(QQmlEngine *, QJSEngine *) { return instance(); }

        QColor graphBackgroundColor() const;
        void setGraphBackgroundColor(const QColor &color);

        QColor graphGridColor() const;
        void setGraphGridColor(const QColor &color);

        QColor graphResponseCurveColor() const;
        void setGraphResponseCurveColor(const QColor &color);

        QColor graphReferenceCurveColor() const;
        void setGraphReferenceCurveColor(const QColor &color);

        QColor graphActiveCurveColor() const;
        void setGraphActiveCurveColor(const QColor &color);

        QColor graphSpectrumFillColor() const;
        void setGraphSpectrumFillColor(const QColor &color);

        QColor graphSpectrumStrokeColor() const;
        void setGraphSpectrumStrokeColor(const QColor &color);

        QColor graphInactiveMaskColor() const;
        void setGraphInactiveMaskColor(const QColor &color);

        QColor graphThresholdLineColor() const;
        void setGraphThresholdLineColor(const QColor &color);

        QColor meterGainReductionColor() const;
        void setMeterGainReductionColor(const QColor &color);

        QColor meterBackgroundColor() const;
        void setMeterBackgroundColor(const QColor &color);

        QColor meterLowColor() const;
        void setMeterLowColor(const QColor &color);

        QColor meterMediumColor() const;
        void setMeterMediumColor(const QColor &color);

        QColor meterHighColor() const;
        void setMeterHighColor(const QColor &color);

    Q_SIGNALS:
        void graphBackgroundColorChanged();
        void graphGridColorChanged();
        void graphResponseCurveColorChanged();
        void graphReferenceCurveColorChanged();
        void graphActiveCurveColorChanged();
        void graphSpectrumFillColorChanged();
        void graphSpectrumStrokeColorChanged();
        void graphInactiveMaskColorChanged();
        void graphThresholdLineColorChanged();
        void meterGainReductionColorChanged();
        void meterBackgroundColorChanged();
        void meterLowColorChanged();
        void meterMediumColorChanged();
        void meterHighColorChanged();

    private:
        explicit AudioTheme(QObject *parent = nullptr);
        ~AudioTheme() override;

        friend class Internal::AudioPlugin;

        QScopedPointer<AudioThemePrivate> d_ptr;
    };

}

#endif // DIFFSCOPE_AUDIO_AUDIOTHEME_H
