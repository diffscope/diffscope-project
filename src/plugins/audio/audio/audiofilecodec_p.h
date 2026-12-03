// SPDX-FileCopyrightText: Team OpenVPI
// SPDX-License-Identifier: LGPL-3.0-or-later

#ifndef DIFFSCOPE_AUDIO_AUDIOFILECODEC_P_H
#define DIFFSCOPE_AUDIO_AUDIOFILECODEC_P_H

#include <audio/audiofilecodec.h>

#include <memory>

#include <sndfile.h>
#include <wavpack/wavpack.h>

#include <QByteArrayView>

namespace Audio::Internal {

    using SoundFile = std::unique_ptr<SNDFILE, decltype(&sf_close)>;
    using WavPack = std::unique_ptr<WavpackContext, decltype(&WavpackCloseFile)>;

    SoundFile openSoundFile(QIODevice &device, int mode, SF_INFO &format);
    WavPack openWavPack(QIODevice &output, int bits, bool floating, int channels, int sampleRate, qint64 frameCount, QByteArrayView header = {});

}

#endif // DIFFSCOPE_AUDIO_AUDIOFILECODEC_P_H
