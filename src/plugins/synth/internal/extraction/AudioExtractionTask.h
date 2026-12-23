// SPDX-FileCopyrightText: Team OpenVPI
// SPDX-License-Identifier: LGPL-3.0-or-later

#ifndef DIFFSCOPE_SYNTH_AUDIOEXTRACTIONTASK_H
#define DIFFSCOPE_SYNTH_AUDIOEXTRACTIONTASK_H

#include <optional>

#include <QFuture>
#include <QList>
#include <QObject>
#include <QPointer>
#include <QString>
#include <QVariantList>
#include <qqmlintegration.h>

#include <audio/EmbeddedAudio.h>
#include <synth/AudioExtractionTypes.h>

namespace Synth {
    class AudioExtractionJob;
}

namespace Synth::Internal {

    class AudioExtractionTask : public QObject {
        Q_OBJECT
        QML_ELEMENT
        QML_UNCREATABLE("")
        Q_PROPERTY(bool busy READ busy NOTIFY changed)
        Q_PROPERTY(bool refreshing READ refreshing NOTIFY changed)
        Q_PROPERTY(double progress READ progress NOTIFY changed)
        Q_PROPERTY(QVariantList extractors READ extractors NOTIFY extractorsChanged)
        Q_PROPERTY(QString error READ error NOTIFY changed)
    public:
        enum Type { Notes, Tempo, Pitch, Separation };
        Q_ENUM(Type)

        explicit AudioExtractionTask(Type type, QObject *parent = nullptr);
        ~AudioExtractionTask() override;

        bool busy() const;
        bool refreshing() const;
        double progress() const;
        QVariantList extractors() const;
        QString error() const;
        const AudioExtractionResult &result() const;
        void start(int extractorIndex, const AudioExtractionInput &input, int outputTrackCount, const QList<int> &outputRoutes,
                   std::optional<Audio::EmbeddedAudio::Compression> compression);

        Q_INVOKABLE void refresh();
        Q_INVOKABLE void cancel();

    Q_SIGNALS:
        void changed();
        void extractorsChanged();
        void succeeded();

    private:
        AudioExtractionType extractionType() const;

        Type m_type;
        QFuture<AudioExtractorDiscoveryResult> m_discovery;
        QPointer<AudioExtractionJob> m_job;
        QList<AudioExtractorInfo> m_extractors;
        AudioExtractionResult m_emptyResult;
        QString m_error;
        quint64 m_generation{};
        bool m_refreshing{};
    };

}

#endif // DIFFSCOPE_SYNTH_AUDIOEXTRACTIONTASK_H
