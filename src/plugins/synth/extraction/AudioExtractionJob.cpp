// SPDX-FileCopyrightText: Team OpenVPI
// SPDX-License-Identifier: LGPL-3.0-or-later

#include "AudioExtractionJob.h"
#include "AudioExtractionJob_p.h"

#include <algorithm>
#include <cmath>
#include <exception>
#include <limits>
#include <utility>

#include <QDir>
#include <QFile>
#include <QLoggingCategory>
#include <QNetworkAccessManager>
#include <QNetworkReply>
#include <QNetworkRequest>
#include <QSet>
#include <QSslConfiguration>
#include <QSslSocket>
#include <QTimer>
#include <QtConcurrent/QtConcurrentRun>

#include <CoreApi/applicationinfo.h>

#include <TalcsFormat/AudioFormatIO.h>

#include <synth/SynthInterface.h>

#include <xxhash.h>

namespace Synth {

    Q_STATIC_LOGGING_CATEGORY(lcAudioExtractionJob, "diffscope.synth.extraction.job")

    namespace {

        bool sameOrigin(const QUrl &left, const QUrl &right) {
            const auto port = [](const QUrl &url) { return url.port(url.scheme() == QStringLiteral("https") ? 443 : 80); };
            return left.scheme() == right.scheme() && left.host() == right.host() && port(left) == port(right);
        }

        QString temporaryDirectoryPath(const QString &name) {
            const auto base = QDir(Core::ApplicationInfo::applicationLocation(Core::ApplicationInfo::TempData)).filePath(QStringLiteral("synth"));
            QDir().mkpath(base);
            return QDir(base).filePath(name + QStringLiteral("-XXXXXX"));
        }

        AudioInputCapabilities convertInputCapabilities(const Internal::Api::V1::AudioInputCapabilities &source) {
            AudioInputCapabilities target;
            target.preferredSampleRate = source.preferredSampleRate;
            target.preferredChannelCount = source.preferredChannelCount;
            target.acceptableFormats = source.acceptableFormats;
            target.acceptableSchemes = source.acceptableSchemes;
            target.acceptableSampleRates = source.acceptableSampleRates;
            target.acceptableChannelCounts = source.acceptableChannelCounts;
            target.maxDurationSeconds = source.maxDuration;
            return target;
        }

    }

    AudioExtractionJobPrivate::AudioExtractionJobPrivate(AudioExtractionJob *q, AudioExtractionType type,
                                                         const AudioExtractorInfo &extractor,
                                                         const AudioExtractionInput &input,
                                                         const AudioSeparationOptions &separation)
        : q_ptr(q),
          type(type),
          extractor(extractor),
          input(input),
          separation(separation),
          client(new Internal::Api::ApiClient(q)),
          network(new QNetworkAccessManager(q)),
          cancelled(std::make_shared<std::atomic_bool>(false)),
          temporaryDirectory(temporaryDirectoryPath(QStringLiteral("extraction"))),
          running(true) {
        result.extractor = extractor;
    }

    AudioExtractionJobPrivate::~AudioExtractionJobPrivate() {
        ++generation;
        cancelled->store(true);
        client->cancelAll();
        if (reply)
            reply->abort();
        conversion.waitForFinished();
        embedding.waitForFinished();
    }

    void AudioExtractionJobPrivate::start() {
        Q_Q(AudioExtractionJob);
        if (finished || canceled)
            return;

        auto *synth = SynthInterface::instance();
        if (!synth || !synth->containsServiceInstance(extractor.serviceId)) {
            fail(AudioExtractionJob::tr("The selected synthesis service is unavailable."));
            return;
        }
        const auto details = synth->serviceInstanceDetails(extractor.serviceId);
        service = details.configuration();
        if (!service.isEnabled()) {
            fail(AudioExtractionJob::tr("The selected synthesis service is disabled."));
            return;
        }

        if (type == AudioExtractionType::Separation) {
            const auto &trackNames = extractor.tracks;
            const QSet<QString> uniqueNames(trackNames.cbegin(), trackNames.cend());
            if (trackNames.isEmpty() || uniqueNames.size() != trackNames.size() || trackNames.contains(QString{})) {
                fail(AudioExtractionJob::tr("The extractor has an invalid track layout."));
                return;
            }
            effectiveOutputTrackCount = separation.outputTrackCount > 0 ? separation.outputTrackCount : static_cast<int>(trackNames.size());
            if (separation.outputRoutes.isEmpty()) {
                effectiveRoutes.clear();
                effectiveRoutes.reserve(trackNames.size());
                for (int i = 0; i < trackNames.size(); ++i)
                    effectiveRoutes.append(i);
            } else {
                effectiveRoutes = separation.outputRoutes;
            }
            if (effectiveOutputTrackCount < 1 || effectiveOutputTrackCount > trackNames.size()
                || effectiveRoutes.size() != trackNames.size()
                || std::ranges::any_of(effectiveRoutes, [this](int route) { return route < -1 || route >= effectiveOutputTrackCount; })) {
                fail(AudioExtractionJob::tr("The output routing is invalid."));
                return;
            }
            for (int output = 0; output < effectiveOutputTrackCount; ++output) {
                if (!effectiveRoutes.contains(output)) {
                    fail(AudioExtractionJob::tr("Assign at least one extractor track to each output track."));
                    return;
                }
            }
        }

        qCDebug(lcAudioExtractionJob) << "Negotiating extractor metadata" << extractor.id;
        const auto handleMetadata = [this](const auto &apiResult) {
            if (apiResult.hasError()) {
                fail(apiResult.error().message, apiResult.error().rawJsonResponse);
                return;
            }
            if (apiResult.value().id != extractor.id) {
                fail(AudioExtractionJob::tr("The service returned inconsistent extractor metadata."));
                return;
            }
            apiExtractor = apiResult.value();
            extractor.name = apiExtractor.name;
            extractor.inputAudio = convertInputCapabilities(apiExtractor.inputAudio);
            result.extractor = extractor;
            prepare();
        };

        if (type == AudioExtractionType::Separation) {
            watch(client->getSeparationExtractor(service, extractor.id), [this, handleMetadata](const auto &apiResult) {
                if (!apiResult.hasError()) {
                    QStringList trackNames;
                    for (const auto &track : apiResult.value().tracks)
                        trackNames.append(track.name);
                    if (trackNames != extractor.tracks) {
                        fail(AudioExtractionJob::tr("The extractor track layout changed. Refresh the extractors and configure the output routing again."));
                        return;
                    }
                }
                handleMetadata(apiResult);
            });
        } else {
            auto future = type == AudioExtractionType::Note ? client->getNoteExtractor(service, extractor.id)
                : type == AudioExtractionType::Tempo ? client->getTempoExtractor(service, extractor.id)
                : client->getPitchExtractor(service, extractor.id);
            watch(future, handleMetadata);
        }
        Q_UNUSED(q);
    }

    void AudioExtractionJobPrivate::cancel() {
        Q_Q(AudioExtractionJob);
        if (finished)
            return;
        ++generation;
        cancelled->store(true);
        client->cancelAll();
        if (reply)
            reply->abort();
        running = false;
        canceled = true;
        finished = true;
        progress = 0.0;
        progressDeterminate = false;
        Q_EMIT q->progressChanged();
        Q_EMIT q->finished();
    }

    void AudioExtractionJobPrivate::fail(const QString &message, const QJsonValue &payload) {
        Q_Q(AudioExtractionJob);
        if (finished)
            return;
        qCWarning(lcAudioExtractionJob) << "Extraction failed" << message;
        ++generation;
        cancelled->store(true);
        client->cancelAll();
        if (reply)
            reply->abort();
        running = false;
        finished = true;
        progress = 0.0;
        progressDeterminate = false;
        errorMessage = message.isEmpty() ? AudioExtractionJob::tr("The extraction request failed.") : message;
        errorPayload = payload;
        Q_EMIT q->progressChanged();
        Q_EMIT q->finished();
    }

    void AudioExtractionJobPrivate::prepare() {
        Q_Q(AudioExtractionJob);
        qCDebug(lcAudioExtractionJob) << "Preparing audio for extraction";
        auto *watcher = new QFutureWatcher<Internal::ExtractionAudioCodec::Result>(q);
        const auto gen = generation;
        QObject::connect(watcher, &QFutureWatcherBase::finished, q, [this, watcher, gen] {
            watcher->deleteLater();
            if (gen != generation || finished)
                return;
            const auto encoded = watcher->result();
            if (encoded.bytes.isEmpty()) {
                fail(encoded.error);
                return;
            }
            request(QStringLiteral("data:%1;base64,%2").arg(encoded.mimeType, QString::fromLatin1(encoded.bytes.toBase64())));
        });
        conversion = QtConcurrent::run([input = input, info = apiExtractor, cancelled = cancelled] {
            return Internal::ExtractionAudioCodec::encode(input, info, cancelled);
        });
        watcher->setFuture(conversion);
    }

    void AudioExtractionJobPrivate::request(const QString &audioUrl) {
        Q_Q(AudioExtractionJob);
        qCDebug(lcAudioExtractionJob) << "Sending extraction request";
        const Internal::Api::V1::ExtractionRequest extractionRequest{apiExtractor.id, {audioUrl}};
        const auto update = [this, q, gen = generation](const Internal::Api::StreamUpdate &value) {
            if (gen != generation || finished)
                return;
            const double clamped = std::clamp(value.progress, 0.0, 1.0);
            if (!progressDeterminate || progress != clamped) {
                progressDeterminate = true;
                progress = clamped;
                Q_EMIT q->progressChanged();
            }
        };

        if (type == AudioExtractionType::Note) {
            watch(client->extractNotes(service, extractionRequest, update), [this](const auto &apiResult) {
                if (apiResult.hasError()) {
                    fail(apiResult.error().message, apiResult.error().rawJsonResponse);
                    return;
                }
                double end = 0;
                for (const auto &note : apiResult.value().output.notes) {
                    const double start = end + note.position.gap;
                    end = start + note.position.duration;
                    if (!std::isfinite(start) || !std::isfinite(end) || start < 0 || note.position.duration <= 0
                        || note.cent < 0 || note.cent > 12800) {
                        fail(AudioExtractionJob::tr("The extractor returned invalid note data."));
                        return;
                    }
                    result.notes.append({start, note.position.duration, note.cent});
                }
                complete();
            });
        } else if (type == AudioExtractionType::Tempo) {
            watch(client->extractTempo(service, extractionRequest, update), [this](const auto &apiResult) {
                if (apiResult.hasError()) {
                    fail(apiResult.error().message, apiResult.error().rawJsonResponse);
                    return;
                }
                double previous = -1;
                for (const auto &beat : apiResult.value().output.beats) {
                    if (!std::isfinite(beat.position) || beat.position < 0 || beat.position < previous) {
                        fail(AudioExtractionJob::tr("The extractor returned invalid beat data."));
                        return;
                    }
                    result.beats.append({beat.position, beat.downbeat});
                    previous = beat.position;
                }
                complete();
            });
        } else if (type == AudioExtractionType::Pitch) {
            watch(client->extractPitch(service, extractionRequest, update), [this](const auto &apiResult) {
                if (apiResult.hasError()) {
                    fail(apiResult.error().message, apiResult.error().rawJsonResponse);
                    return;
                }
                const auto &output = apiResult.value().output;
                if (!std::isfinite(output.sampleRate) || output.sampleRate <= 0) {
                    fail(AudioExtractionJob::tr("The extractor returned invalid pitch data."));
                    return;
                }
                result.pitchSampleRate = output.sampleRate;
                double position = 0;
                for (const auto &segment : output.segments) {
                    if (segment.gap < 0 || std::ranges::any_of(segment.pitch, [](double value) { return !std::isfinite(value); })) {
                        fail(AudioExtractionJob::tr("The extractor returned invalid pitch data."));
                        return;
                    }
                    position += segment.gap;
                    result.pitch.append({position / output.sampleRate, segment.pitch});
                    position += segment.pitch.size();
                }
                complete();
            });
        } else {
            Internal::Api::V1::SeparationExtractionRequest separationRequest;
            separationRequest.extractor = apiExtractor.id;
            separationRequest.input.audioUrl = audioUrl;
            watch(client->extractSeparation(service, separationRequest, update), [this](const auto &apiResult) {
                if (apiResult.hasError()) {
                    fail(apiResult.error().message, apiResult.error().rawJsonResponse);
                    return;
                }
                auto tracks = apiResult.value().output.tracks;
                if (tracks.isEmpty() || !temporaryDirectory.isValid()) {
                    fail(AudioExtractionJob::tr("The extractor returned no separated audio tracks."));
                    return;
                }
                if (tracks.size() != extractor.tracks.size()) {
                    fail(AudioExtractionJob::tr("The separated tracks do not match the extractor track layout."));
                    return;
                }
                for (qsizetype index = 0; index < extractor.tracks.size(); ++index) {
                    const auto &name = extractor.tracks.at(index);
                    const auto it = std::ranges::find(tracks, name, &Internal::Api::V1::SeparationTrack::name);
                    if (it == tracks.end()) {
                        fail(AudioExtractionJob::tr("The separated tracks do not match the extractor track layout."));
                        return;
                    }
                    if (effectiveRoutes.at(index) >= 0)
                        pendingStems.append(*it);
                    tracks.erase(it);
                }
                downloadNextStem();
            });
        }
    }

    void AudioExtractionJobPrivate::downloadNextStem() {
        if (pendingStems.isEmpty()) {
            mixNextOutput();
            return;
        }
        const auto location = pendingStems.first().audioUrl;
        if (location.startsWith(QStringLiteral("data:"), Qt::CaseInsensitive)) {
            const auto comma = location.indexOf(u',');
            if (comma < 5) {
                fail(AudioExtractionJob::tr("The extractor returned an invalid audio data URL."));
                return;
            }
            const auto parts = location.mid(5, comma - 5).split(u';');
            auto bytes = QByteArray::fromPercentEncoding(location.mid(comma + 1).toLatin1());
            if (parts.contains(QStringLiteral("base64"), Qt::CaseInsensitive)) {
                const auto decoded = QByteArray::fromBase64Encoding(bytes, QByteArray::AbortOnBase64DecodingErrors);
                if (!decoded) {
                    fail(AudioExtractionJob::tr("The extractor returned an invalid audio data URL."));
                    return;
                }
                bytes = decoded.decoded;
            }
            convertStem(bytes);
        } else {
            download(QUrl(location));
        }
    }

    void AudioExtractionJobPrivate::download(const QUrl &url, int redirects) {
        Q_Q(AudioExtractionJob);
        if (!url.isValid() || (url.scheme() != QStringLiteral("http") && url.scheme() != QStringLiteral("https"))
            || !url.userInfo().isEmpty() || redirects > 5) {
            fail(AudioExtractionJob::tr("The extractor returned an unsupported audio URL."));
            return;
        }
        QNetworkRequest request(url);
        request.setAttribute(QNetworkRequest::RedirectPolicyAttribute, QNetworkRequest::ManualRedirectPolicy);
        request.setAttribute(QNetworkRequest::CacheLoadControlAttribute, QNetworkRequest::AlwaysNetwork);
        request.setAttribute(QNetworkRequest::CacheSaveControlAttribute, false);
        request.setTransferTimeout(static_cast<int>(std::clamp<qint64>(static_cast<qint64>(service.requestTimeoutSeconds()) * 1000, 1, std::numeric_limits<int>::max())));
        if (sameOrigin(url, service.baseUrl())) {
            if (service.authenticationEnabled())
                request.setRawHeader("Authorization", QByteArrayLiteral("Bearer ") + service.apiKey().toUtf8());
            const auto headers = service.parsedCustomHeaders();
            for (auto it = headers.cbegin(); it != headers.cend(); ++it)
                request.setRawHeader(it.key().toUtf8(), it.value().toUtf8());
#if QT_CONFIG(ssl)
            if (!service.verifySslCertificate()) {
                auto ssl = request.sslConfiguration();
                ssl.setPeerVerifyMode(QSslSocket::VerifyNone);
                request.setSslConfiguration(ssl);
            }
#endif
        }
        auto *currentReply = network->get(request);
        reply = currentReply;
        const auto gen = generation;
        QObject::connect(currentReply, &QNetworkReply::finished, q, [this, currentReply, gen, redirects] {
            currentReply->deleteLater();
            if (gen != generation || finished)
                return;
            const auto redirect = currentReply->attribute(QNetworkRequest::RedirectionTargetAttribute).toUrl();
            if (!redirect.isEmpty()) {
                const auto target = currentReply->url().resolved(redirect);
                if (currentReply->url().scheme() == QStringLiteral("https") && target.scheme() != QStringLiteral("https")) {
                    fail(AudioExtractionJob::tr("The audio download redirected to an insecure URL."));
                    return;
                }
                download(target, redirects + 1);
                return;
            }
            const auto status = currentReply->attribute(QNetworkRequest::HttpStatusCodeAttribute).toInt();
            if (currentReply->error() != QNetworkReply::NoError || status < 200 || status >= 300) {
                fail(AudioExtractionJob::tr("Could not download separated audio: %1").arg(currentReply->errorString()));
                return;
            }
            convertStem(currentReply->readAll());
        });
    }

    void AudioExtractionJobPrivate::convertStem(const QByteArray &bytes) {
        Q_Q(AudioExtractionJob);
        auto *watcher = new QFutureWatcher<Internal::ExtractionAudioCodec::Result>(q);
        const auto gen = generation;
        QObject::connect(watcher, &QFutureWatcherBase::finished, q, [this, watcher, gen] {
            watcher->deleteLater();
            if (gen != generation || finished)
                return;
            const auto decoded = watcher->result();
            if (decoded.bytes.isEmpty()) {
                fail(decoded.error);
                return;
            }
            const auto path = temporaryDirectory.filePath(QStringLiteral("stem_%1.wav").arg(decodedStems.size()));
            QFile file(path);
            if (!file.open(QIODevice::WriteOnly) || file.write(decoded.bytes) != decoded.bytes.size() || !file.flush()) {
                fail(AudioExtractionJob::tr("Could not store separated audio."));
                return;
            }
            file.close();
            const auto digest = XXH3_128bits(decoded.bytes.constData(), static_cast<size_t>(decoded.bytes.size()));
            const auto name = pendingStems.takeFirst().name;
            decodedStems.append({
                name,
                path,
                QString::fromLatin1(QByteArray(reinterpret_cast<const char *>(&digest), sizeof(digest)).toBase64(QByteArray::Base64UrlEncoding)),
                name,
            });
            downloadNextStem();
        });
        conversion = QtConcurrent::run([bytes, cancelled = cancelled] {
            return Internal::ExtractionAudioCodec::decode(bytes, cancelled);
        });
        watcher->setFuture(conversion);
    }

    void AudioExtractionJobPrivate::mixNextOutput() {
        Q_Q(AudioExtractionJob);
        while (result.stems.size() < effectiveOutputTrackCount) {
            const auto output = result.stems.size();
            QStringList names;
            QStringList paths;
            qsizetype sourceIndex = -1;
            for (qsizetype index = 0; index < decodedStems.size(); ++index) {
                const auto &stem = decodedStems.at(index);
                if (effectiveRoutes.at(extractor.tracks.indexOf(stem.name)) != output)
                    continue;
                names.append(stem.name);
                paths.append(stem.filePath);
                sourceIndex = index;
            }
            if (paths.size() == 1) {
                result.stems.append(decodedStems.at(sourceIndex));
                continue;
            }
            const auto name = names.join(AudioExtractionJob::tr(", "));
            const auto suffix = names.join(u'_');
            auto *watcher = new QFutureWatcher<Internal::ExtractionAudioCodec::Result>(q);
            const auto gen = generation;
            QObject::connect(watcher, &QFutureWatcherBase::finished, q, [this, watcher, gen, name, suffix] {
                watcher->deleteLater();
                if (gen != generation || finished)
                    return;
                storeOutput(watcher->result(), name, suffix);
            });
            conversion = QtConcurrent::run([paths, cancelled = cancelled] {
                return Internal::ExtractionAudioCodec::mix(paths, cancelled);
            });
            watcher->setFuture(conversion);
            return;
        }
        if (separation.embeddedCompression)
            prepareEmbeddedStems();
        else
            complete();
    }

    void AudioExtractionJobPrivate::storeOutput(const Internal::ExtractionAudioCodec::Result &mixed, const QString &name, const QString &fileNameSuffix) {
        if (mixed.bytes.isEmpty()) {
            fail(mixed.error);
            return;
        }
        const auto path = temporaryDirectory.filePath(QStringLiteral("output_%1.wav").arg(result.stems.size()));
        QFile file(path);
        if (!file.open(QIODevice::WriteOnly) || file.write(mixed.bytes) != mixed.bytes.size() || !file.flush()) {
            fail(AudioExtractionJob::tr("Could not store separated audio."));
            return;
        }
        file.close();
        const auto digest = XXH3_128bits(mixed.bytes.constData(), static_cast<size_t>(mixed.bytes.size()));
        result.stems.append({
            name,
            path,
            QString::fromLatin1(QByteArray(reinterpret_cast<const char *>(&digest), sizeof(digest)).toBase64(QByteArray::Base64UrlEncoding)),
            fileNameSuffix,
        });
        mixNextOutput();
    }

    void AudioExtractionJobPrivate::prepareEmbeddedStems() {
        Q_Q(AudioExtractionJob);
        using EmbeddedAudio = Audio::EmbeddedAudio;

        auto *watcher = new QFutureWatcher<QList<EmbeddedAudio::Prepared>>(q);
        const auto gen = generation;
        QObject::connect(watcher, &QFutureWatcherBase::finished, q, [this, watcher, gen] {
            watcher->deleteLater();
            if (gen != generation || finished)
                return;
            auto prepared = watcher->result();
            if (prepared.size() != result.stems.size()) {
                fail(AudioExtractionJob::tr("Could not store separated audio."));
                return;
            }
            result.embeddedStems = std::move(prepared);
            complete();
        });
        embedding = QtConcurrent::run([stems = result.stems, compression = *separation.embeddedCompression, cancelled = cancelled]() -> QList<EmbeddedAudio::Prepared> {
            QList<EmbeddedAudio::Prepared> prepared;
            try {
                for (const auto &stem : stems) {
                    QFile file(stem.filePath);
                    talcs::AudioFormatIO reader(&file);
                    if (cancelled->load() || !file.open(QIODevice::ReadOnly) || !reader.open(talcs::AbstractAudioFormatIO::Read))
                        return {};
                    const auto sampleRate = reader.sampleRate();
                    if (!(sampleRate > 0 && sampleRate <= std::numeric_limits<int>::max()))
                        return {};
                    const EmbeddedAudio::StreamFormat format{
                        .sampleRate = static_cast<int>(sampleRate),
                        .channelCount = reader.channelCount(),
                        .frameCount = reader.length(),
                    };
                    file.moveToThread(nullptr);
                    const auto audio = EmbeddedAudio::prepare(format, [&](float *samples, qint64 frames) {
                        return cancelled->load() ? qint64(-1) : reader.read(samples, frames);
                    }, compression).result();
                    if (audio.key().isEmpty())
                        return {};
                    prepared.append(audio);
                }
            } catch (const std::exception &error) {
                qCWarning(lcAudioExtractionJob) << "Could not prepare separated audio for embedding:" << error.what();
                return {};
            }
            return prepared;
        });
        watcher->setFuture(embedding);
    }

    void AudioExtractionJobPrivate::complete() {
        Q_Q(AudioExtractionJob);
        running = false;
        finished = true;
        progress = 1.0;
        progressDeterminate = true;
        Q_EMIT q->progressChanged();
        Q_EMIT q->finished();
    }

    AudioExtractionJob::AudioExtractionJob(AudioExtractionType type, const AudioExtractorInfo &extractor,
                                           const AudioExtractionInput &input, const AudioSeparationOptions &separation,
                                           QObject *parent)
        : QObject(parent), d_ptr(new AudioExtractionJobPrivate(this, type, extractor, input, separation)) {
        QTimer::singleShot(0, this, [this] {
            Q_D(AudioExtractionJob);
            if (!d->finished)
                d->start();
        });
    }

    AudioExtractionJob::~AudioExtractionJob() = default;

    AudioExtractionType AudioExtractionJob::type() const {
        Q_D(const AudioExtractionJob);
        return d->type;
    }

    AudioExtractorInfo AudioExtractionJob::extractor() const {
        Q_D(const AudioExtractionJob);
        return d->extractor;
    }

    bool AudioExtractionJob::isRunning() const {
        Q_D(const AudioExtractionJob);
        return d->running;
    }

    bool AudioExtractionJob::isFinished() const {
        Q_D(const AudioExtractionJob);
        return d->finished;
    }

    bool AudioExtractionJob::isCanceled() const {
        Q_D(const AudioExtractionJob);
        return d->canceled;
    }

    double AudioExtractionJob::progress() const {
        Q_D(const AudioExtractionJob);
        return d->progress;
    }

    bool AudioExtractionJob::isProgressDeterminate() const {
        Q_D(const AudioExtractionJob);
        return d->progressDeterminate;
    }

    QString AudioExtractionJob::errorMessage() const {
        Q_D(const AudioExtractionJob);
        return d->errorMessage;
    }

    QJsonValue AudioExtractionJob::errorPayload() const {
        Q_D(const AudioExtractionJob);
        return d->errorPayload;
    }

    const AudioExtractionResult &AudioExtractionJob::result() const {
        Q_D(const AudioExtractionJob);
        return d->result;
    }

    void AudioExtractionJob::cancel() {
        Q_D(AudioExtractionJob);
        d->cancel();
    }

}

#include "moc_AudioExtractionJob.cpp"
