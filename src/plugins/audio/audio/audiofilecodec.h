// SPDX-FileCopyrightText: Team OpenVPI
// SPDX-License-Identifier: LGPL-3.0-or-later

#ifndef DIFFSCOPE_AUDIO_AUDIOFILECODEC_H
#define DIFFSCOPE_AUDIO_AUDIOFILECODEC_H

#include <functional>

#include <audio/audioglobal.h>

class QIODevice;

namespace Audio {

    AUDIO_EXPORT bool encodeWavPack(QIODevice &input, QIODevice &output, const std::function<bool()> &cancelled);

}

#endif // DIFFSCOPE_AUDIO_AUDIOFILECODEC_H
