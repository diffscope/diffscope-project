// SPDX-FileCopyrightText: Team OpenVPI
// SPDX-License-Identifier: LGPL-3.0-or-later

#include "audiofilecodec.h"
#include "audiofilecodec_p.h"

#include <algorithm>
#include <bit>
#include <cstdint>
#include <cstdio>
#include <limits>
#include <vector>

#include <sndfile.h>
#include <wavpack/wavpack.h>

#include <QIODevice>

#include <TalcsFormat/AudioFormatIO.h>
#include <TalcsFormat/WavpackAudioFormatIO.h>
#if defined(Q_OS_WIN)
#include <TalcsFormat/MediaFoundationAACAudioFormatIO.h>
#elif defined(Q_OS_MACOS)
#include <TalcsFormat/CoreAudioAACAudioFormatIO.h>
#endif

namespace Audio::Internal {

    SoundFile openSoundFile(QIODevice &device, int mode, SF_INFO &format) {
        static SF_VIRTUAL_IO io = {
            .get_filelen = [](void *file) -> sf_count_t { return static_cast<QIODevice *>(file)->size(); },
            .seek = [](sf_count_t offset, int origin, void *file) -> sf_count_t {
                auto *device = static_cast<QIODevice *>(file);
                const auto base = origin == SEEK_CUR ? device->pos() : origin == SEEK_END ? device->size() : 0;
                return offset >= -base && offset <= std::numeric_limits<qint64>::max() - base && device->seek(base + offset) ? device->pos() : -1;
            },
            .read = [](void *data, sf_count_t size, void *file) -> sf_count_t {
                return std::max<qint64>(0, static_cast<QIODevice *>(file)->read(static_cast<char *>(data), size));
            },
            .write = [](const void *data, sf_count_t size, void *file) -> sf_count_t {
                return std::max<qint64>(0, static_cast<QIODevice *>(file)->write(static_cast<const char *>(data), size));
            },
            .tell = [](void *file) -> sf_count_t { return static_cast<QIODevice *>(file)->pos(); },
        };
        return SoundFile(sf_open_virtual(&io, mode, &format, &device), sf_close);
    }

    WavPack openWavPack(QIODevice &output, int bits, bool floating, int channels, int sampleRate, qint64 frameCount, QByteArrayView header) {
        WavPack wavPack(WavpackOpenFileOutput([](void *file, void *data, int32_t size) {
            return int(static_cast<QIODevice *>(file)->write(static_cast<const char *>(data), size) == size);
        }, &output, nullptr), WavpackCloseFile);
        WavpackConfig config{};
        config.bits_per_sample = bits;
        config.bytes_per_sample = bits / 8;
        config.float_norm_exp = floating ? 127 : 0;
        config.num_channels = channels;
        config.sample_rate = sampleRate;
        config.channel_mask = channels == 1 ? 4 : channels == 2 ? 3 : 0;
        if (!wavPack || !WavpackSetConfiguration64(wavPack.get(), &config, frameCount, nullptr)
            || (!header.isEmpty() && !WavpackAddWrapper(wavPack.get(), const_cast<char *>(header.data()), static_cast<uint32_t>(header.size())))
            || !WavpackPackInit(wavPack.get())) {
            wavPack.reset();
        }
        return wavPack;
    }

}

namespace Audio {

    AudioFileInfo audioFileInfo(const talcs::AbstractAudioFormatIO &io) {
        AudioFileInfo info{io.sampleRate(), io.channelCount(), io.length(), QStringLiteral("unknown"), {}};
        using FormatIO = talcs::AudioFormatIO;
        if (auto *standard = dynamic_cast<const FormatIO *>(&io)) {
            static const auto formats = FormatIO::availableFormats();
            for (const auto &entry : formats) {
                if (entry.majorFormat == standard->majorFormat()) {
                    info.format = entry.extension;
                    break;
                }
            }
            switch (standard->subtype()) {
                case FormatIO::PCM_S8: info.sampleFormat = QStringLiteral("int8"); break;
                case FormatIO::PCM_U8: info.sampleFormat = QStringLiteral("uint8"); break;
                case FormatIO::PCM_16: info.sampleFormat = QStringLiteral("int16"); break;
                case FormatIO::PCM_24: info.sampleFormat = QStringLiteral("int24"); break;
                case FormatIO::PCM_32: info.sampleFormat = QStringLiteral("int32"); break;
                case FormatIO::FLOAT: info.sampleFormat = QStringLiteral("float32"); break;
                case FormatIO::DOUBLE: info.sampleFormat = QStringLiteral("float64"); break;
                default: break;
            }
        } else if (dynamic_cast<const talcs::WavpackAudioFormatIO *>(&io)) {
            info.format = QStringLiteral("wavpack");
            info.sampleFormat = io.format() == talcs::WavpackAudioFormatIO::Float ? QStringLiteral("float32") : QStringLiteral("int%1").arg(io.format());
#if defined(Q_OS_WIN)
        } else if (dynamic_cast<const talcs::MediaFoundationAACAudioFormatIO *>(&io)) {
            info.format = QStringLiteral("aac");
#elif defined(Q_OS_MACOS)
        } else if (dynamic_cast<const talcs::CoreAudioAACAudioFormatIO *>(&io)) {
            info.format = QStringLiteral("aac");
#endif
        }
        return info;
    }

    bool encodeWavPack(QIODevice &input, QIODevice &output, const std::function<bool()> &cancelled) {
        SF_INFO format{};
        const auto source = Internal::openSoundFile(input, SFM_READ, format);
        if (!source || format.frames <= 0 || format.frames > MAX_WAVPACK_SAMPLES
            || format.samplerate <= 0 || format.channels <= 0 || format.channels > 4096) {
            return false;
        }

        const auto subtype = format.format & SF_FORMAT_SUBMASK;
        const bool floating = subtype == SF_FORMAT_FLOAT;
        int bits;
        switch (subtype) {
            case SF_FORMAT_PCM_S8:
            case SF_FORMAT_PCM_U8: bits = 8; break;
            case SF_FORMAT_PCM_16: bits = 16; break;
            case SF_FORMAT_PCM_24: bits = 24; break;
            case SF_FORMAT_PCM_32:
            case SF_FORMAT_FLOAT: bits = 32; break;
            default: return false;
        }
        auto wavPack = Internal::openWavPack(output, bits, floating, format.channels, format.samplerate, format.frames);
        if (!wavPack) {
            return false;
        }

        const auto blockFrames = 65536 / format.channels;
        std::vector<int32_t> samples(blockFrames * format.channels);
        std::vector<float> floats(floating ? samples.size() : 0);
        for (qint64 position = 0; position < format.frames;) {
            if (cancelled()) {
                return false;
            }
            const auto count = std::min<qint64>(blockFrames, format.frames - position);
            if (floating) {
                if (sf_readf_float(source.get(), floats.data(), count) != count) {
                    return false;
                }
                for (qsizetype i = 0; i < count * format.channels; ++i) {
                    samples[i] = std::bit_cast<int32_t>(floats[i]);
                }
            } else {
                if (sf_readf_int(source.get(), samples.data(), count) != count) {
                    return false;
                }
                for (qsizetype i = 0; i < count * format.channels; ++i) {
                    samples[i] >>= 32 - bits;
                }
            }
            if (!WavpackPackSamples(wavPack.get(), samples.data(), static_cast<uint32_t>(count))) {
                return false;
            }
            position += count;
        }
        return !cancelled() && WavpackFlushSamples(wavPack.get());
    }

}
