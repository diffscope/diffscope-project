// SPDX-FileCopyrightText: Team OpenVPI
// SPDX-License-Identifier: LGPL-3.0-or-later

#ifndef DIFFSCOPE_SYNTH_AUDIOEXTRACTIONTYPES_H
#define DIFFSCOPE_SYNTH_AUDIOEXTRACTIONTYPES_H

#include <optional>

#include <QByteArray>
#include <QDateTime>
#include <QList>
#include <QMap>
#include <QMetaType>
#include <QPair>
#include <QPointer>
#include <QString>
#include <QStringList>
#include <QUuid>
#include <QVariant>
#include <QVector>

#include <audio/EmbeddedAudio.h>
#include <synth/synthglobal.h>

namespace Core {
    class ProjectWindowInterface;
}

namespace dspx {
    class AudioClip;
    class Clip;
    class Track;
}

namespace Synth {

    enum class AudioExtractionType {
        Note,
        Tempo,
        Pitch,
        Separation,
    };

    struct SYNTH_EXPORT AudioInputCapabilities {
        int preferredSampleRate{};
        std::optional<int> preferredChannelCount;
        QStringList acceptableFormats;
        QStringList acceptableSchemes;
        QList<int> acceptableSampleRates;
        QList<int> acceptableChannelCounts;
        std::optional<double> maxDurationSeconds;

        bool operator==(const AudioInputCapabilities &) const = default;
        bool operator!=(const AudioInputCapabilities &) const = default;
    };

    struct SYNTH_EXPORT AudioExtractorInfo {
        AudioExtractionType type{AudioExtractionType::Note};
        QString id;
        QString name;
        QUuid serviceId;
        QString serviceName;
        AudioInputCapabilities inputAudio;
        QStringList tracks;

        bool operator==(const AudioExtractorInfo &) const = default;
        bool operator!=(const AudioExtractorInfo &) const = default;
    };

    struct SYNTH_EXPORT AudioExtractionInput {
        enum class SourceKind {
            File,
            EncodedBytes,
            Pcm,
        };

        SourceKind kind{SourceKind::File};
        QString filePath;
        QVariant userData;
        QString formatEntryClassName;
        QByteArray encodedBytes;
        double pcmSampleRate{};
        QList<QVector<float>> pcmChannels;
        double offsetSeconds{};
        std::optional<double> durationSeconds;

        static AudioExtractionInput fromFile(const QString &filePath, double offsetSeconds = 0.0,
                                             std::optional<double> durationSeconds = std::nullopt,
                                             const QVariant &userData = {},
                                             const QString &formatEntryClassName = {});
        static AudioExtractionInput fromEncodedBytes(const QByteArray &bytes, double offsetSeconds = 0.0,
                                                     std::optional<double> durationSeconds = std::nullopt);
        static AudioExtractionInput fromPcm(double sampleRate, const QList<QVector<float>> &channels,
                                            double offsetSeconds = 0.0,
                                            std::optional<double> durationSeconds = std::nullopt);
        static std::optional<AudioExtractionInput> fromAudioClip(Core::ProjectWindowInterface *window,
                                                                 dspx::AudioClip *clip,
                                                                 QString *errorMessage = nullptr);
    };

    struct SYNTH_EXPORT AudioSeparationOptions {
        int outputTrackCount{};
        QList<int> outputRoutes;
        std::optional<Audio::EmbeddedAudio::Compression> embeddedCompression;
    };

    struct SYNTH_EXPORT ExtractedNote {
        double startSeconds{};
        double durationSeconds{};
        int cent{};

        bool operator==(const ExtractedNote &) const = default;
        bool operator!=(const ExtractedNote &) const = default;
    };

    struct SYNTH_EXPORT ExtractedBeat {
        double seconds{};
        bool downbeat{};

        bool operator==(const ExtractedBeat &) const = default;
        bool operator!=(const ExtractedBeat &) const = default;
    };

    struct SYNTH_EXPORT ExtractedPitchSegment {
        double startSeconds{};
        QList<double> cents;

        bool operator==(const ExtractedPitchSegment &) const = default;
        bool operator!=(const ExtractedPitchSegment &) const = default;
    };

    struct SYNTH_EXPORT ExtractedStem {
        QString name;
        QString filePath;
        QString digest;
        QString fileNameSuffix;

        bool operator==(const ExtractedStem &) const = default;
        bool operator!=(const ExtractedStem &) const = default;
    };

    struct SYNTH_EXPORT AudioExtractionResult {
        AudioExtractorInfo extractor;
        QList<ExtractedNote> notes;
        QList<ExtractedBeat> beats;
        QList<ExtractedPitchSegment> pitch;
        double pitchSampleRate{};
        QList<ExtractedStem> stems;
        QList<Audio::EmbeddedAudio::Prepared> embeddedStems;
    };

    struct SYNTH_EXPORT AudioExtractorDiscoveryResult {
        QList<AudioExtractorInfo> extractors;
        QStringList errors;
    };

    struct SYNTH_EXPORT SeparatedTrackApplyOptions {
        enum OutputMode {
            LinkToFile,
            Embed,
        };

        OutputMode outputMode{LinkToFile};
        QString directory;
        bool overwrite{};
        bool allowDowngrade{};
        std::optional<QMap<QString, QPair<qint64, QDateTime>>> approvedOverwrites;
    };

    struct SYNTH_EXPORT ExtractedTrackOutput {
        QString name;
        QPointer<dspx::Track> track;
        QPointer<dspx::Clip> clip;
        QString filePath;
    };

    struct SYNTH_EXPORT AudioExtractionApplyResult {
        enum Status {
            Applied,
            NoChange,
            TransactionConflict,
            CompressionConflict,
            FileExists,
            InvalidSource,
            Failed,
        };

        Status status{Failed};
        QString errorMessage;
        QString conflictPath;
        QList<ExtractedTrackOutput> outputs;
    };

}

Q_DECLARE_METATYPE(Synth::AudioExtractionType)
Q_DECLARE_METATYPE(Synth::AudioInputCapabilities)
Q_DECLARE_METATYPE(Synth::AudioExtractorInfo)
Q_DECLARE_METATYPE(Synth::ExtractedNote)
Q_DECLARE_METATYPE(Synth::ExtractedBeat)
Q_DECLARE_METATYPE(Synth::ExtractedPitchSegment)
Q_DECLARE_METATYPE(Synth::ExtractedStem)
Q_DECLARE_METATYPE(Synth::AudioExtractionResult)
Q_DECLARE_METATYPE(Synth::AudioExtractorDiscoveryResult)
Q_DECLARE_METATYPE(Synth::AudioExtractionApplyResult)

#endif // DIFFSCOPE_SYNTH_AUDIOEXTRACTIONTYPES_H
