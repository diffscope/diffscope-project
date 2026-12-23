// SPDX-FileCopyrightText: Team OpenVPI
// SPDX-License-Identifier: LGPL-3.0-or-later

#ifndef DIFFSCOPE_SYNTH_EXTRACTIONAUDIOCODEC_H
#define DIFFSCOPE_SYNTH_EXTRACTIONAUDIOCODEC_H

#include <atomic>
#include <memory>

#include <QByteArray>
#include <QString>
#include <QStringList>

#include <synth/AudioExtractionTypes.h>
#include <synth/internal/Dtos.h>

namespace Synth::Internal::ExtractionAudioCodec {

    struct Result {
        QByteArray bytes;
        QString mimeType;
        QString error;
    };

    Result encode(const AudioExtractionInput &input, const Api::V1::ExtractorInfo &extractor,
                  const std::shared_ptr<std::atomic_bool> &cancelled);
    Result decode(const QByteArray &bytes, const std::shared_ptr<std::atomic_bool> &cancelled);
    Result mix(const QStringList &filePaths, const std::shared_ptr<std::atomic_bool> &cancelled);

}

#endif // DIFFSCOPE_SYNTH_EXTRACTIONAUDIOCODEC_H
