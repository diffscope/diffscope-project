// SPDX-FileCopyrightText: Team OpenVPI
// SPDX-License-Identifier: LGPL-3.0-or-later

#ifndef DIFFSCOPE_AUDIO_AUDIOTHEME_P_H
#define DIFFSCOPE_AUDIO_AUDIOTHEME_P_H

#include <audio/AudioTheme.h>

namespace Audio {

    class AudioThemePrivate {
        Q_DECLARE_PUBLIC(AudioTheme)
    public:
        AudioTheme *q_ptr = nullptr;
        QColor graphBackgroundColor{QColor::fromRgb(0x252629)};
        QColor graphGridColor{QColor::fromRgb(0x4a4b4c)};
        QColor graphResponseCurveColor{QColor::fromRgb(0xdadada)};
        QColor graphReferenceCurveColor{QColor::fromRgba(0xa0dadada)};
        QColor graphActiveCurveColor{QColor::fromRgb(0x5566ff)};
        QColor graphSpectrumFillColor{QColor::fromRgba(0x2e5566ff)};
        QColor graphSpectrumStrokeColor{QColor::fromRgba(0x5c5566ff)};
        QColor graphInactiveMaskColor{QColor::fromRgba(0x1fdadada)};
        QColor graphThresholdLineColor{QColor::fromRgb(0xdadada)};
        QColor meterGainReductionColor{QColor::fromRgb(0xff2c00)};
        QColor meterBackgroundColor{QColor::fromRgb(0x111112)};
        QColor meterLowColor{QColor::fromRgb(0x00c853)};
        QColor meterMediumColor{QColor::fromRgb(0xffab00)};
        QColor meterHighColor{QColor::fromRgb(0xff2c00)};
    };

}

#endif // DIFFSCOPE_AUDIO_AUDIOTHEME_P_H
