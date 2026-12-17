// SPDX-FileCopyrightText: Team OpenVPI
// SPDX-License-Identifier: LGPL-3.0-or-later

#include "ExtractionAudioCodec.h"

#include <algorithm>
#include <cmath>
#include <limits>
#include <vector>

#include <QBuffer>
#include <QCoreApplication>
#include <QDir>
#include <QFile>
#include <QMimeDatabase>
#include <QTemporaryDir>

#include <CoreApi/applicationinfo.h>

#include <TalcsCore/AudioBuffer.h>
#include <TalcsCore/MixerAudioSource.h>
#include <TalcsFormat/AudioFormatIO.h>
#include <TalcsFormat/AudioFormatInputSource.h>
#include <TalcsFormat/FormatManager.h>

#include <audio/GlobalAudioContext.h>

namespace Synth::Internal::ExtractionAudioCodec {

    namespace {

        QString message(const char *text) {
            return QCoreApplication::translate("Synth::Internal::ExtractionAudioCodec", text);
        }

        QString temporaryDirectoryPath(const QString &name) {
            const auto base = QDir(Core::ApplicationInfo::applicationLocation(Core::ApplicationInfo::TempData)).filePath(QStringLiteral("synth"));
            QDir().mkpath(base);
            return QDir(base).filePath(name + QStringLiteral("-XXXXXX"));
        }

        constexpr qint64 blockSize = 4096;

        Result writeAudio(talcs::AudioSource &source, int sourceChannels, int channelCount, double sampleRate, qint64 length,
                          int format, const QString &mime, const std::shared_ptr<std::atomic_bool> &cancelled) {
            QBuffer output;
            output.open(QIODevice::ReadWrite);
            talcs::AudioFormatIO writer(&output);
            writer.setFormat(format);
            writer.setChannelCount(channelCount);
            writer.setSampleRate(sampleRate);
            if (!writer.open(talcs::AbstractAudioFormatIO::Write))
                return {{}, {}, writer.errorString()};

            talcs::AudioBuffer buffer(sourceChannels, blockSize);
            std::vector<float> interleaved(static_cast<size_t>(blockSize) * channelCount);
            for (qint64 position = 0; position < length;) {
                if (cancelled->load())
                    return {};
                const auto count = std::min(blockSize, length - position);
                source.read({&buffer, 0, count});
                for (qint64 frame = 0; frame < count; ++frame) {
                    for (int channel = 0; channel < channelCount; ++channel) {
                        const int first = channel % sourceChannels;
                        float sample = buffer.sample(first, frame);
                        int combinedChannels = 1;
                        for (int sourceChannel = first + channelCount; sourceChannel < sourceChannels; sourceChannel += channelCount) {
                            sample += buffer.sample(sourceChannel, frame);
                            ++combinedChannels;
                        }
                        interleaved[frame * channelCount + channel] = sample / combinedChannels;
                    }
                }
                if (writer.write(interleaved.data(), count) != count)
                    return {{}, {}, message(QT_TRANSLATE_NOOP("Synth::Internal::ExtractionAudioCodec", "Could not convert the audio format."))};
                position += count;
            }
            writer.close();
            return {output.data(), mime, {}};
        }

        Result transcode(talcs::AbstractAudioFormatIO &input, int format, const QString &mime,
                         double sampleRate, int channelCount, double offset, double duration,
                         const std::shared_ptr<std::atomic_bool> &cancelled) {
            if (!(input.openMode() & talcs::AbstractAudioFormatIO::Read) && !input.open(talcs::AbstractAudioFormatIO::Read))
                return {{}, {}, message(QT_TRANSLATE_NOOP("Synth::Internal::ExtractionAudioCodec", "Could not open the source audio."))};
            if (!std::isfinite(sampleRate) || sampleRate <= 0 || input.channelCount() <= 0
                || input.channelCount() > 256 || channelCount < 1 || channelCount > 256
                || !std::isfinite(offset) || offset < 0
                || !std::isfinite(duration) || duration <= 0
                || (offset + duration) * sampleRate >= static_cast<double>(std::numeric_limits<qint64>::max())) {
                return {{}, {}, message(QT_TRANSLATE_NOOP("Synth::Internal::ExtractionAudioCodec", "The audio has invalid format information."))};
            }
            talcs::AudioFormatInputSource source(&input);
            source.setStereoize(false);
            if (!source.open(blockSize, sampleRate))
                return {{}, {}, message(QT_TRANSLATE_NOOP("Synth::Internal::ExtractionAudioCodec", "Could not prepare the audio for extraction."))};
            source.setNextReadPosition(std::llround(offset * sampleRate));
            return writeAudio(source, input.channelCount(), channelCount, sampleRate, std::llround(duration * sampleRate), format, mime, cancelled);
        }

    }

    Result encode(const Input &input, const Api::V1::ExtractorInfo &extractor,
                  const std::shared_ptr<std::atomic_bool> &cancelled) {
        std::unique_ptr<talcs::AbstractAudioFormatIO> reader(
            Audio::GlobalAudioContext::formatManager()->getFormatLoad(input.filePath, input.userData, input.formatEntryClassName));
        if (!reader || (!(reader->openMode() & talcs::AbstractAudioFormatIO::Read) && !reader->open(talcs::AbstractAudioFormatIO::Read)))
            return {{}, {}, message(QT_TRANSLATE_NOOP("Synth::Internal::ExtractionAudioCodec", "Could not open the source audio."))};
        if (!std::isfinite(reader->sampleRate()) || reader->sampleRate() <= 0 || reader->length() <= 0)
            return {{}, {}, message(QT_TRANSLATE_NOOP("Synth::Internal::ExtractionAudioCodec", "The audio has invalid format information."))};

        const auto &audio = extractor.inputAudio;
        int rate = audio.preferredSampleRate;
        if (!audio.acceptableSampleRates.isEmpty() && !audio.acceptableSampleRates.contains(rate))
            rate = audio.acceptableSampleRates.first();
        int channelCount = reader->channelCount();
        if (!audio.acceptableChannelCounts.isEmpty() && !audio.acceptableChannelCounts.contains(channelCount)) {
            const int preferred = audio.preferredChannelCount.value_or(audio.acceptableChannelCounts.first());
            channelCount = audio.acceptableChannelCounts.contains(preferred) ? preferred : audio.acceptableChannelCounts.first();
        }
        if (!audio.acceptableSchemes.isEmpty()
            && !audio.acceptableSchemes.contains(QStringLiteral("data"), Qt::CaseInsensitive)
            && !audio.acceptableSchemes.contains(QStringLiteral("*")))
            return {{}, {}, message(QT_TRANSLATE_NOOP("Synth::Internal::ExtractionAudioCodec", "The extractor does not accept audio data URLs."))};

        auto formats = talcs::AudioFormatIO::availableFormats();
        std::stable_sort(formats.begin(), formats.end(), [](const auto &left, const auto &right) {
            return left.majorFormat == talcs::AudioFormatIO::WAV && right.majorFormat != talcs::AudioFormatIO::WAV;
        });
        QMimeDatabase database;
        for (const auto &format : formats) {
            if (cancelled->load())
                return {};
            if (format.majorFormat == talcs::AudioFormatIO::RAW)
                continue;
            // Try every subtype supported by the encoder for this container and channel layout.
            auto subtypes = format.subtypes;
            std::stable_sort(subtypes.begin(), subtypes.end(), [](const auto &left, const auto &right) {
                return left.subtype == talcs::AudioFormatIO::FLOAT && right.subtype != talcs::AudioFormatIO::FLOAT;
            });
            for (const auto &subtype : subtypes) {
                auto extensions = subtype.extensions;
                extensions.prepend(format.extension);
                QString selectedMime;
                for (const auto &extension : extensions) {
                    const auto mime = database.mimeTypeForFile(QStringLiteral("audio.") + extension, QMimeDatabase::MatchExtension);
                    if (audio.acceptableFormats.isEmpty())
                        selectedMime = mime.name();
                    for (const auto &accepted : audio.acceptableFormats) {
                        const auto pattern = accepted.toLower().split(u';');
                        const auto type = pattern.first().trimmed();
                        if (pattern.size() != 1)
                            continue;
                        if (type == QStringLiteral("*/*")
                            || (type.endsWith(QStringLiteral("/*")) && mime.name().startsWith(type.chopped(1))))
                            selectedMime = mime.name();
                        else if (mime.isValid() && database.mimeTypeForName(type) == mime)
                            selectedMime = type;
                        if (!selectedMime.isEmpty())
                            break;
                    }
                    if (!selectedMime.isEmpty())
                        break;
                }
                if (selectedMime.isEmpty())
                    continue;
                auto result = transcode(*reader, static_cast<int>(format.majorFormat) | static_cast<int>(subtype.subtype), selectedMime, rate,
                                        channelCount, input.offsetSeconds, input.durationSeconds, cancelled);
                if (cancelled->load() || !result.bytes.isEmpty())
                    return result;
            }
        }
        return {{}, {}, message(QT_TRANSLATE_NOOP("Synth::Internal::ExtractionAudioCodec", "Could not encode an audio format accepted by the extractor."))};
    }

    Result decode(const QByteArray &bytes, const std::shared_ptr<std::atomic_bool> &cancelled) {
        QBuffer input;
        input.setData(bytes);
        input.open(QIODevice::ReadOnly);
        talcs::AudioFormatIO reader(&input);
        if (reader.open(talcs::AbstractAudioFormatIO::Read) && reader.sampleRate() > 0 && reader.length() > 0) {
            return transcode(reader, static_cast<int>(talcs::AudioFormatIO::WAV) | static_cast<int>(talcs::AudioFormatIO::FLOAT),
                             QStringLiteral("audio/wav"), reader.sampleRate(), reader.channelCount(), 0,
                             reader.length() / reader.sampleRate(), cancelled);
        }
        if (cancelled->load())
            return {};
        QTemporaryDir directory(temporaryDirectoryPath(QStringLiteral("codec")));
        const auto suffix = QMimeDatabase().mimeTypeForData(bytes).preferredSuffix();
        const auto path = directory.filePath(QStringLiteral("audio.") + suffix);
        QFile file(path);
        if (directory.isValid() && file.open(QIODevice::WriteOnly) && file.write(bytes) == bytes.size() && file.flush()) {
            file.close();
            std::unique_ptr<talcs::AbstractAudioFormatIO> decoder(Audio::GlobalAudioContext::formatManager()->getFormatLoad(path));
            if (decoder && decoder->sampleRate() > 0 && decoder->length() > 0) {
                return transcode(*decoder, static_cast<int>(talcs::AudioFormatIO::WAV) | static_cast<int>(talcs::AudioFormatIO::FLOAT),
                                 QStringLiteral("audio/wav"), decoder->sampleRate(), decoder->channelCount(), 0,
                                 decoder->length() / decoder->sampleRate(), cancelled);
            }
        }
        return {{}, {}, message(QT_TRANSLATE_NOOP("Synth::Internal::ExtractionAudioCodec", "Could not decode the separated audio."))};
    }

    Result mix(const QStringList &filePaths, const std::shared_ptr<std::atomic_bool> &cancelled) {
        if (filePaths.isEmpty())
            return {{}, {}, message(QT_TRANSLATE_NOOP("Synth::Internal::ExtractionAudioCodec", "Could not mix the separated audio."))};
        QFile referenceFile(filePaths.first());
        if (!referenceFile.open(QIODevice::ReadOnly))
            return {{}, {}, message(QT_TRANSLATE_NOOP("Synth::Internal::ExtractionAudioCodec", "Could not open the separated audio for mixing."))};
        talcs::AudioFormatIO reference(&referenceFile);
        if (!reference.open(talcs::AbstractAudioFormatIO::Read))
            return {{}, {}, message(QT_TRANSLATE_NOOP("Synth::Internal::ExtractionAudioCodec", "Could not open the separated audio for mixing."))};
        const auto sampleRate = reference.sampleRate();
        int channelCount = reference.channelCount();
        qint64 length = reference.length();
        if (!std::isfinite(sampleRate) || sampleRate <= 0 || channelCount < 1 || channelCount > 256 || length <= 0)
            return {{}, {}, message(QT_TRANSLATE_NOOP("Synth::Internal::ExtractionAudioCodec", "The audio has invalid format information."))};

        talcs::MixerAudioSource mixer;
        for (const auto &path : filePaths) {
            if (cancelled->load())
                return {};
            auto file = new QFile(path, &mixer);
            auto reader = std::make_unique<talcs::AudioFormatIO>(file);
            if (!file->open(QIODevice::ReadOnly) || !reader->open(talcs::AbstractAudioFormatIO::Read))
                return {{}, {}, message(QT_TRANSLATE_NOOP("Synth::Internal::ExtractionAudioCodec", "Could not open the separated audio for mixing."))};
            if (!std::isfinite(reader->sampleRate()) || reader->sampleRate() <= 0 || reader->channelCount() < 1
                || reader->channelCount() > 256 || reader->length() <= 0
                || reader->length() * (sampleRate / reader->sampleRate()) >= static_cast<double>(std::numeric_limits<qint64>::max())) {
                return {{}, {}, message(QT_TRANSLATE_NOOP("Synth::Internal::ExtractionAudioCodec", "The audio has invalid format information."))};
            }
            channelCount = std::max(channelCount, reader->channelCount());
            auto source = std::make_unique<talcs::AudioFormatInputSource>(reader.release(), true);
            source->setStereoize(true);
            if (!mixer.addSource(source.get(), true))
                return {{}, {}, message(QT_TRANSLATE_NOOP("Synth::Internal::ExtractionAudioCodec", "Could not mix the separated audio."))};
            source.release();
        }
        if (!mixer.open(blockSize, sampleRate))
            return {{}, {}, message(QT_TRANSLATE_NOOP("Synth::Internal::ExtractionAudioCodec", "Could not mix the separated audio."))};
        for (const auto source : mixer.sources())
            length = std::max(length, static_cast<talcs::AudioFormatInputSource *>(source)->length());
        return writeAudio(mixer, channelCount, channelCount, sampleRate, length, static_cast<int>(talcs::AudioFormatIO::WAV) | static_cast<int>(talcs::AudioFormatIO::FLOAT),
                          QStringLiteral("audio/wav"), cancelled);
    }

}
