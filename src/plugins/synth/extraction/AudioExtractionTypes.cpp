// SPDX-FileCopyrightText: Team OpenVPI
// SPDX-License-Identifier: LGPL-3.0-or-later

#include "AudioExtractionTypes.h"

#include <cmath>

#include <QCoreApplication>
#include <QFileInfo>

#include <SVSCraftCore/MusicTime.h>
#include <SVSCraftCore/MusicTimeline.h>

#include <dspxmodelORM/AudioClip.h>
#include <dspxmodelORM/ClipSequence.h>

#include <coreplugin/ProjectWindowInterface.h>
#include <dspxproject/ProjectTimeline.h>

#include <audio/AudioClipAudioContext.h>

namespace Synth {

    AudioExtractionInput AudioExtractionInput::fromFile(const QString &filePath, double offsetSeconds,
                                                        std::optional<double> durationSeconds,
                                                        const QVariant &userData,
                                                        const QString &formatEntryClassName) {
        AudioExtractionInput input;
        input.kind = SourceKind::File;
        input.filePath = filePath;
        input.userData = userData;
        input.formatEntryClassName = formatEntryClassName;
        input.offsetSeconds = offsetSeconds;
        input.durationSeconds = durationSeconds;
        return input;
    }

    AudioExtractionInput AudioExtractionInput::fromEncodedBytes(const QByteArray &bytes, double offsetSeconds,
                                                                std::optional<double> durationSeconds) {
        AudioExtractionInput input;
        input.kind = SourceKind::EncodedBytes;
        input.encodedBytes = bytes;
        input.offsetSeconds = offsetSeconds;
        input.durationSeconds = durationSeconds;
        return input;
    }

    AudioExtractionInput AudioExtractionInput::fromPcm(double sampleRate, const QList<QVector<float>> &channels,
                                                       double offsetSeconds,
                                                       std::optional<double> durationSeconds) {
        AudioExtractionInput input;
        input.kind = SourceKind::Pcm;
        input.pcmSampleRate = sampleRate;
        input.pcmChannels = channels;
        input.offsetSeconds = offsetSeconds;
        input.durationSeconds = durationSeconds;
        return input;
    }

    std::optional<AudioExtractionInput> AudioExtractionInput::fromAudioClip(Core::ProjectWindowInterface *window,
                                                                            dspx::AudioClip *clip,
                                                                            QString *errorMessage) {
        if (!window || !clip || !clip->clipSequence() || clip->clipLength() <= 0) {
            if (errorMessage)
                *errorMessage = QCoreApplication::translate("Synth::AudioExtractionInput", "The audio clip is unavailable.");
            return std::nullopt;
        }
        auto *audioContext = Audio::AudioClipAudioContext::of(clip);
        const auto sourceFile = audioContext ? audioContext->realAudioPath() : QString{};
        if (sourceFile.isEmpty() || !QFileInfo(sourceFile).isFile()) {
            if (errorMessage)
                *errorMessage = QCoreApplication::translate("Synth::AudioExtractionInput", "The audio file for the selected clip is unavailable.");
            return std::nullopt;
        }
        auto *timeline = window->projectTimeline()->musicTimeline();
        const double start = timeline->create(0, 0, clip->position()).millisecond();
        const double contentStart = timeline->create(0, 0, clip->start()).millisecond();
        const double end = timeline->create(0, 0, clip->position() + clip->clipLength()).millisecond();
        const double offsetSeconds = (start - contentStart) / 1000.0;
        const double durationSeconds = (end - start) / 1000.0;
        if (!std::isfinite(offsetSeconds) || offsetSeconds < 0.0 || !std::isfinite(durationSeconds) || durationSeconds <= 0.0) {
            if (errorMessage)
                *errorMessage = QCoreApplication::translate("Synth::AudioExtractionInput", "The audio region is invalid.");
            return std::nullopt;
        }
        const auto path = clip->path();
        const bool embedded = !path.embeddedKey.isEmpty();
        return fromFile(sourceFile, offsetSeconds, durationSeconds,
                        embedded ? QVariant() : path.userData,
                        embedded ? QString() : path.formatEntryClassName);
    }

}
