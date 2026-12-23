// SPDX-FileCopyrightText: Team OpenVPI
// SPDX-License-Identifier: LGPL-3.0-or-later

#ifndef DIFFSCOPE_SYNTH_AUDIOEXTRACTIONJOB_P_H
#define DIFFSCOPE_SYNTH_AUDIOEXTRACTIONJOB_P_H

#include <synth/AudioExtractionJob.h>

#include <atomic>
#include <memory>
#include <optional>

#include <QFuture>
#include <QFutureWatcher>
#include <QList>
#include <QPointer>
#include <QString>
#include <QStringList>
#include <QTemporaryDir>
#include <QUrl>

#include <audio/EmbeddedAudio.h>
#include <synth/ServiceTypes.h>
#include <synth/internal/ApiClient.h>
#include <synth/internal/ExtractionAudioCodec.h>

class QNetworkAccessManager;
class QNetworkReply;

namespace Synth {

    class AudioExtractionJobPrivate {
        Q_DECLARE_PUBLIC(AudioExtractionJob)

    public:
        AudioExtractionJobPrivate(AudioExtractionJob *q, AudioExtractionType type,
                                  const AudioExtractorInfo &extractor,
                                  const AudioExtractionInput &input,
                                  const AudioSeparationOptions &separation);
        ~AudioExtractionJobPrivate();

        void start();
        void cancel();
        void fail(const QString &message, const QJsonValue &payload = QJsonValue::Undefined);
        void prepare();
        void request(const QString &audioUrl);
        void downloadNextStem();
        void download(const QUrl &url, int redirects = 0);
        void convertStem(const QByteArray &bytes);
        void mixNextOutput();
        void storeOutput(const Internal::ExtractionAudioCodec::Result &result, const QString &name, const QString &fileNameSuffix);
        void prepareEmbeddedStems();
        void complete();

        template<typename T, typename Handler>
        void watch(QFuture<Internal::Api::ApiResult<T>> future, Handler handler) {
            Q_Q(AudioExtractionJob);
            auto *watcher = new QFutureWatcher<Internal::Api::ApiResult<T>>(q);
            const auto gen = generation;
            QObject::connect(watcher, &QFutureWatcherBase::finished, q, [this, watcher, gen, handler = std::move(handler)]() mutable {
                watcher->deleteLater();
                if (gen != generation || finished || watcher->future().isCanceled())
                    return;
                if (watcher->future().resultCount() == 0) {
                    fail(AudioExtractionJob::tr("The extraction request did not return a result."));
                    return;
                }
                handler(watcher->result());
            });
            watcher->setFuture(future);
        }

        AudioExtractionJob *q_ptr{};
        AudioExtractionType type{AudioExtractionType::Note};
        AudioExtractorInfo extractor;
        AudioExtractionInput input;
        AudioSeparationOptions separation;
        ServiceInstanceConfiguration service;
        Internal::Api::V1::ExtractorInfo apiExtractor;
        Internal::Api::ApiClient *client{};
        QNetworkAccessManager *network{};
        QPointer<QNetworkReply> reply;
        QFuture<Internal::ExtractionAudioCodec::Result> conversion;
        QFuture<QList<Audio::EmbeddedAudio::Prepared>> embedding;
        std::shared_ptr<std::atomic_bool> cancelled;
        QTemporaryDir temporaryDirectory;
        AudioExtractionResult result;
        QList<ExtractedStem> decodedStems;
        QList<Internal::Api::V1::SeparationTrack> pendingStems;
        QList<int> effectiveRoutes;
        int effectiveOutputTrackCount{};
        QString errorMessage;
        QJsonValue errorPayload{QJsonValue::Undefined};
        quint64 generation{};
        double progress{};
        bool progressDeterminate{};
        bool running{};
        bool finished{};
        bool canceled{};
    };

}

#endif // DIFFSCOPE_SYNTH_AUDIOEXTRACTIONJOB_P_H
