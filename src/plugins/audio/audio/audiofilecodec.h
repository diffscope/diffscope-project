// SPDX-FileCopyrightText: Team OpenVPI
// SPDX-License-Identifier: LGPL-3.0-or-later

#ifndef DIFFSCOPE_AUDIO_AUDIOFILECODEC_H
#define DIFFSCOPE_AUDIO_AUDIOFILECODEC_H

#include <functional>

#include <QString>

#include <audio/audioglobal.h>

class QIODevice;

namespace talcs {
    class AbstractAudioFormatIO;
}

namespace Audio {

    struct AUDIO_EXPORT AudioFileInfo {
        double sampleRate = 0;
        int channelCount = 0;
        qint64 frameCount = -1;
        QString format;
        QString sampleFormat;
    };

    /** Returns the metadata of an open audio decoder. */
    AUDIO_EXPORT AudioFileInfo audioFileInfo(const talcs::AbstractAudioFormatIO &io);

    AUDIO_EXPORT bool encodeWavPack(QIODevice &input, QIODevice &output, const std::function<bool()> &cancelled);

}

#endif // DIFFSCOPE_AUDIO_AUDIOFILECODEC_H
