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

        class PcmAudioFormatIO : public talcs::AbstractAudioFormatIO {
        public:
            PcmAudioFormatIO(double sampleRate, const QList<QVector<float>> &channels)
                : m_sampleRate(sampleRate), m_channels(channels),
                  m_length(channels.isEmpty() ? 0 : channels.first().size()) {
            }

            bool open(OpenMode mode) override {
                if (mode != Read)
                    return false;
                m_mode = mode;
                m_pos = 0;
                return true;
            }
            OpenMode openMode() const override { return m_mode; }
            void close() override { m_mode = NotOpen; }
            int format() const override { return talcs::AudioFormatIO::FLOAT; }
            void setFormat(int) override {}
            int channelCount() const override { return static_cast<int>(m_channels.size()); }
            void setChannelCount(int) override {}
            double sampleRate() const override { return m_sampleRate; }
            void setSampleRate(double) override {}
            qint64 length() const override { return m_length; }
            qint64 pos() const override { return m_pos; }
            qint64 seek(qint64 position) override {
                if (position < 0 || position > m_length)
                    return -1;
                m_pos = position;
                return m_pos;
            }
            qint64 read(float *data, qint64 frames) override {
                if (!(m_mode & Read) || frames < 0)
                    return 0;
                const auto count = std::min(frames, m_length - m_pos);
                const auto channelCount = m_channels.size();
                for (qint64 frame = 0; frame < count; ++frame) {
                    for (qsizetype channel = 0; channel < channelCount; ++channel) {
                        data[frame * channelCount + channel] = m_channels.at(channel).at(m_pos + frame);
                    }
                }
                m_pos += count;
                return count;
            }
            qint64 write(const float *, qint64) override { return 0; }

        private:
            double m_sampleRate{};
            QList<QVector<float>> m_channels;
            qint64 m_length{};
            qint64 m_pos{};
            OpenMode m_mode{NotOpen};
        };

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

    Result encode(const AudioExtractionInput &input, const Api::V1::ExtractorInfo &extractor,
                  const std::shared_ptr<std::atomic_bool> &cancelled) {
        QBuffer memoryBuffer;
        std::unique_ptr<QTemporaryDir> temporaryDirectory;
        std::unique_ptr<talcs::AbstractAudioFormatIO> reader;

        switch (input.kind) {
            case AudioExtractionInput::SourceKind::File:
                reader.reset(Audio::GlobalAudioContext::formatManager()->getFormatLoad(input.filePath, input.userData, input.formatEntryClassName));
                break;
            case AudioExtractionInput::SourceKind::EncodedBytes: {
                memoryBuffer.setData(input.encodedBytes);
                memoryBuffer.open(QIODevice::ReadOnly);
                auto formatReader = std::make_unique<talcs::AudioFormatIO>(&memoryBuffer);
                if (formatReader->open(talcs::AbstractAudioFormatIO::Read) && formatReader->sampleRate() > 0 && formatReader->length() > 0) {
                    reader = std::move(formatReader);
                } else {
                    temporaryDirectory = std::make_unique<QTemporaryDir>(temporaryDirectoryPath(QStringLiteral("codec-in")));
                    const auto suffix = QMimeDatabase().mimeTypeForData(input.encodedBytes).preferredSuffix();
                    const auto path = temporaryDirectory->filePath(QStringLiteral("audio.") + (suffix.isEmpty() ? QStringLiteral("bin") : suffix));
                    QFile file(path);
                    if (temporaryDirectory->isValid() && file.open(QIODevice::WriteOnly) && file.write(input.encodedBytes) == input.encodedBytes.size() && file.flush()) {
                        file.close();
                        reader.reset(Audio::GlobalAudioContext::formatManager()->getFormatLoad(path));
                    }
                }
                break;
            }
            case AudioExtractionInput::SourceKind::Pcm: {
                if (!std::isfinite(input.pcmSampleRate) || input.pcmSampleRate <= 0 || input.pcmChannels.isEmpty() || input.pcmChannels.size() > 256)
                    return {{}, {}, message(QT_TRANSLATE_NOOP("Synth::Internal::ExtractionAudioCodec", "The audio has invalid format information."))};
                const auto frameCount = input.pcmChannels.first().size();
                if (frameCount <= 0)
                    return {{}, {}, message(QT_TRANSLATE_NOOP("Synth::Internal::ExtractionAudioCodec", "The audio has invalid format information."))};
                for (const auto &channel : input.pcmChannels) {
                    if (channel.size() != frameCount || std::ranges::any_of(channel, [](float sample) { return !std::isfinite(sample); }))
                        return {{}, {}, message(QT_TRANSLATE_NOOP("Synth::Internal::ExtractionAudioCodec", "The audio has invalid format information."))};
                }
                reader = std::make_unique<PcmAudioFormatIO>(input.pcmSampleRate, input.pcmChannels);
                break;
            }
        }

        if (!reader || (!(reader->openMode() & talcs::AbstractAudioFormatIO::Read) && !reader->open(talcs::AbstractAudioFormatIO::Read)))
            return {{}, {}, message(QT_TRANSLATE_NOOP("Synth::Internal::ExtractionAudioCodec", "Could not open the source audio."))};
        if (!std::isfinite(reader->sampleRate()) || reader->sampleRate() <= 0 || reader->length() <= 0)
            return {{}, {}, message(QT_TRANSLATE_NOOP("Synth::Internal::ExtractionAudioCodec", "The audio has invalid format information."))};

        const double totalDuration = static_cast<double>(reader->length()) / reader->sampleRate();
        if (!std::isfinite(input.offsetSeconds) || input.offsetSeconds < 0.0)
            return {{}, {}, message(QT_TRANSLATE_NOOP("Synth::Internal::ExtractionAudioCodec", "The audio has invalid format information."))};
        const double durationSeconds = input.durationSeconds.value_or(totalDuration - input.offsetSeconds);
        if (!std::isfinite(durationSeconds) || durationSeconds <= 0.0)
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
                                        channelCount, input.offsetSeconds, durationSeconds, cancelled);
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
