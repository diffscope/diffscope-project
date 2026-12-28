// SPDX-FileCopyrightText: Team OpenVPI
// SPDX-License-Identifier: LGPL-3.0-or-later

#include "AudioExtractionService.h"
#include "AudioExtractionService_p.h"

#include <algorithm>
#include <cmath>
#include <memory>
#include <utility>

#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QFutureWatcher>
#include <QList>
#include <QMap>
#include <QPromise>
#include <QRegularExpression>
#include <QSaveFile>
#include <QSet>
#include <QTemporaryDir>
#include <QVariant>

#include <CoreApi/applicationinfo.h>
#include <CoreApi/filelocker.h>

#include <opendspx/track.h>

#include <SVSCraftCore/MusicTime.h>
#include <SVSCraftCore/MusicTimeline.h>

#include <dspxmodelORM/AudioClip.h>
#include <dspxmodelORM/ClipSequence.h>
#include <dspxmodelORM/FreeValueDataArray.h>
#include <dspxmodelORM/Model.h>
#include <dspxmodelORM/Note.h>
#include <dspxmodelORM/NoteSequence.h>
#include <dspxmodelORM/Parameter.h>
#include <dspxmodelORM/ParameterMap.h>
#include <dspxmodelORM/SingingClip.h>
#include <dspxmodelORM/Track.h>
#include <dspxmodelORM/TrackList.h>

#include <coreplugin/CoreInterface.h>
#include <coreplugin/ProjectWindowInterface.h>
#include <coreplugin/SingerSettings.h>
#include <dspxproject/Document.h>
#include <dspxproject/ProjectDocumentContext.h>
#include <dspxproject/ProjectTimeline.h>
#include <singercatalog/ArchitectureInfo.h>
#include <singercatalog/DefaultLyricManager.h>
#include <transactional/TransactionController.h>

#include <audio/EmbeddedAudio.h>
#include <synth/AudioExtractionJob.h>
#include <synth/ServiceTypes.h>
#include <synth/SynthInterface.h>
#include <synth/internal/ApiClient.h>

namespace Synth {

    namespace {

        QString safeName(QString name) {
            name.replace(QRegularExpression(QStringLiteral("[<>:\"/\\\\|?*\\x00-\\x1f]")), QStringLiteral("_"));
            name.remove(QRegularExpression(QStringLiteral("[ .]+$")));
            if (name.isEmpty())
                name = QStringLiteral("audio");
            static const QRegularExpression reserved(QStringLiteral("^(CON|PRN|AUX|NUL|COM[1-9]|LPT[1-9])(?:\\..*)?$"), QRegularExpression::CaseInsensitiveOption);
            if (reserved.match(name).hasMatch())
                name.prepend(u'_');
            return name;
        }

        QString fileKey(const QString &path) {
#ifdef Q_OS_WIN
            return path.toCaseFolded();
#else
            return path;
#endif
        }

        bool copyFile(const QString &source, const QString &target) {
            QFile input(source);
            QSaveFile output(target);
            if (!input.open(QIODevice::ReadOnly) || !output.open(QIODevice::WriteOnly))
                return false;
            while (!input.atEnd()) {
                const auto bytes = input.read(1024 * 1024);
                if (bytes.isEmpty() || output.write(bytes) != bytes.size())
                    return false;
            }
            return output.commit();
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

        AudioExtractorInfo convertExtractor(AudioExtractionType type, const ServiceInstanceConfiguration &service,
                                            const Internal::Api::V1::ExtractorInfo &source, const QStringList &tracks = {}) {
            AudioExtractorInfo info;
            info.type = type;
            info.id = source.id;
            info.name = source.name;
            info.serviceId = service.id();
            info.serviceName = service.name();
            info.inputAudio = convertInputCapabilities(source.inputAudio);
            info.tracks = tracks;
            return info;
        }

        QList<QVariant> resamplePitch(const AudioExtractionResult &result, SVS::MusicTimeline *timeline, int position, int length) {
            const int step = dspx::FreeValueDataArray::step();
            const int count = length / step + (length % step != 0);
            const double startMsec = timeline->create(0, 0, position).millisecond();
            QList<QVariant> values;
            values.reserve(count);
            auto segment = result.pitch.cbegin();
            for (int index = 0; index < count; ++index) {
                const double seconds = (timeline->create(0, 0, position + index * step).millisecond() - startMsec) / 1000.0;
                while (segment != result.pitch.cend() && seconds >= segment->startSeconds + segment->cents.size() / result.pitchSampleRate)
                    ++segment;
                if (segment == result.pitch.cend() || seconds < segment->startSeconds || segment->cents.isEmpty()) {
                    values.append(QVariant());
                    continue;
                }
                const double samplePosition = (seconds - segment->startSeconds) * result.pitchSampleRate;
                const auto left = std::min(static_cast<qsizetype>(std::floor(samplePosition)), segment->cents.size() - 1);
                const auto right = std::min(left + 1, segment->cents.size() - 1);
                double rightCent = segment->cents.at(right);
                const auto next = segment + 1;
                if (left == right && next != result.pitch.cend() && !next->cents.isEmpty()
                    && qFuzzyCompare(next->startSeconds, segment->startSeconds + segment->cents.size() / result.pitchSampleRate)) {
                    rightCent = next->cents.first();
                }
                const double cent = std::lerp(segment->cents.at(left), rightCent, samplePosition - left);
                values.append(SingerCatalog::ParameterInfo::toDspxModelValue(cent / 12800.0));
            }
            return values;
        }

        bool clipBelongsToWindow(Core::ProjectWindowInterface *window, dspx::AudioClip *clip) {
            if (!window || !clip || !clip->clipSequence() || clip->clipLength() <= 0)
                return false;
            auto *document = window->projectDocumentContext()->document();
            return document && clip->model() == document->model()
                && document->model()->tracks()->items().contains(clip->clipSequence()->track());
        }

        QString insertExtractedClips(Core::ProjectWindowInterface *window, dspx::AudioClip *sourceClip,
                                     AudioExtractionType type, const AudioExtractionResult &result,
                                     const QList<dspx::AudioPathInfo> &paths, const QStringList &writtenFilePaths,
                                     QList<ExtractedTrackOutput> &outputs) {
            auto *document = window->projectDocumentContext()->document();
            auto *model = document->model();
            auto *tracks = model->tracks();
            auto *timeline = window->projectTimeline()->musicTimeline();
            auto *sourceTrack = sourceClip->clipSequence()->track();
            const QString sourceName = sourceClip->name();
            const int position = sourceClip->position();
            const int clipLength = sourceClip->clipLength();
            const double startMsec = timeline->create(0, 0, position).millisecond();
            const double endMsec = timeline->create(0, 0, position + clipLength).millisecond();
            const double durationSeconds = std::max(0.0, (endMsec - startMsec) / 1000.0);

            const bool singingExtraction = type == AudioExtractionType::Note || type == AudioExtractionType::Pitch;
            const auto count = singingExtraction ? 1 : result.stems.size();
            int insertionIndex = tracks->items().indexOf(sourceTrack) + 1;
            for (qsizetype index = 0; index < count; ++index) {
                const auto name = type == AudioExtractionType::Note
                    ? AudioExtractionService::tr("%1 (Extracted notes)").arg(sourceName)
                    : type == AudioExtractionType::Pitch
                        ? AudioExtractionService::tr("%1 (Extracted pitch)").arg(sourceName)
                        : AudioExtractionService::tr("%1 (%2)").arg(sourceName, result.stems.at(index).name);
                auto *track = model->createTrack();
                track->fromOpenDSPX(opendspx::Track{});
                track->setName(name);
                track->setColorId(sourceTrack->colorId());
                if (!tracks->insertItem(insertionIndex++, track))
                    return AudioExtractionService::tr("Could not insert the extracted tracks.");
                dspx::Clip *clip{};
                if (singingExtraction) {
                    auto *singing = model->createSingingClip();
                    Core::SingerSettings::applyDefaultSinger(singing);
                    clip = singing;
                    if (type == AudioExtractionType::Pitch) {
                        auto *parameter = model->createParameter();
                        if (!singing->parameters()->insertItem(QStringLiteral("pitch"), parameter)
                            || !parameter->freeEdited()->splice(0, 0, resamplePitch(result, timeline, position, clipLength)))
                            return AudioExtractionService::tr("Could not insert the extracted pitch.");
                    } else {
                        auto *lyrics = Core::CoreInterface::defaultLyricManager();
                        const auto lyric = lyrics->getDefaultLyricForSingingClip(singing);
                        for (const auto &extracted : result.notes) {
                            const double startSeconds = std::clamp(extracted.startSeconds, 0.0, durationSeconds);
                            const double endSeconds = std::clamp(extracted.startSeconds + extracted.durationSeconds, 0.0, durationSeconds);
                            const int start = std::clamp(timeline->create(startMsec + startSeconds * 1000.0).totalTick() - position, 0, clipLength);
                            const int end = std::clamp(timeline->create(startMsec + endSeconds * 1000.0).totalTick() - position, 0, clipLength);
                            if (end <= start)
                                continue;
                            auto *note = model->createNote();
                            const int key = std::clamp(qRound(extracted.cent / 100.0), 0, 127);
                            note->setKeyNumber(key);
                            note->setCentShift(std::clamp(extracted.cent - key * 100, -50, 50));
                            note->setPosition(start);
                            note->setLength(end - start);
                            note->setLyric(lyric);
                            note->setLanguage(singing->defaultLanguage());
                            if (!singing->notes()->insertItem(note))
                                return AudioExtractionService::tr("Could not insert the extracted notes.");
                        }
                    }
                } else {
                    auto *audio = model->createAudioClip();
                    audio->setPath(paths.at(index));
                    clip = audio;
                }
                clip->setName(name);
                clip->setPosition(position);
                clip->setClipStart(0);
                clip->setClipLength(clipLength);
                clip->setLength(clipLength);
                clip->setGain(1);
                if (!track->clips()->insertItem(clip))
                    return AudioExtractionService::tr("Could not insert the extracted clips.");
                const QString outputName = singingExtraction ? name : result.stems.at(index).name;
                const QString filePath = index < writtenFilePaths.size() ? writtenFilePaths.at(index) : QString{};
                outputs.append({outputName, track, clip, filePath});
            }
            return {};
        }

    }

    AudioExtractionService::AudioExtractionService(QObject *parent)
        : QObject(parent), d_ptr(new AudioExtractionServicePrivate(this)) {
    }

    AudioExtractionService::~AudioExtractionService() = default;

    QFuture<AudioExtractorDiscoveryResult> AudioExtractionService::discoverExtractors(std::optional<AudioExtractionType> type,
                                                                                      const QUuid &serviceId) const {
        auto promise = std::make_shared<QPromise<AudioExtractorDiscoveryResult>>();
        promise->start();
        auto future = promise->future();

        auto *synth = SynthInterface::instance();
        QList<ServiceInstanceConfiguration> targets;
        if (synth) {
            for (const auto &service : synth->serviceInstances()) {
                if (!serviceId.isNull() && service.id() != serviceId)
                    continue;
                if (service.isEnabled())
                    targets.append(service);
            }
        }
        if (targets.isEmpty()) {
            AudioExtractorDiscoveryResult empty;
            if (!serviceId.isNull() && (!synth || !synth->containsServiceInstance(serviceId))) {
                empty.errors.append(tr("The requested synthesis service does not exist."));
            } else {
                empty.errors.append(tr("No enabled synthesis services are available."));
            }
            promise->addResult(std::move(empty));
            promise->finish();
            return future;
        }

        struct DiscoveryState {
            QList<QList<AudioExtractorInfo>> perService;
            QStringList errors;
            qsizetype remaining{};
            bool finished{};
        };

        auto state = std::make_shared<DiscoveryState>();
        state->perService.resize(targets.size());
        state->remaining = targets.size();

        auto *context = new QObject(const_cast<AudioExtractionService *>(this));
        auto *client = new Internal::Api::ApiClient(context);
        auto *cancelWatcher = new QFutureWatcher<AudioExtractorDiscoveryResult>(context);

        const auto finalize = [promise, context, state]() {
            if (state->finished)
                return;
            state->finished = true;
            if (!promise->isCanceled()) {
                AudioExtractorDiscoveryResult merged;
                for (const auto &items : std::as_const(state->perService))
                    merged.extractors.append(items);
                merged.errors = state->errors;
                promise->addResult(std::move(merged));
            }
            promise->finish();
            context->deleteLater();
        };

        connect(cancelWatcher, &QFutureWatcherBase::canceled, context, [client, finalize] {
            client->cancelAll();
            finalize();
        });
        cancelWatcher->setFuture(future);

        for (qsizetype index = 0; index < targets.size(); ++index) {
            const auto service = targets.at(index);
            auto *watcher = new QFutureWatcher<Internal::Api::ApiResult<Internal::Api::V1::ExtractorList>>(context);
            connect(watcher, &QFutureWatcherBase::finished, context, [watcher, state, index, service, type, finalize] {
                watcher->deleteLater();
                if (state->finished)
                    return;
                const auto reply = watcher->future();
                if (!reply.isCanceled() && reply.resultCount() > 0) {
                    const auto result = reply.result();
                    if (result.hasError()) {
                        state->errors.append(tr("%1: %2").arg(service.name(), result.error().message));
                    } else {
                        const auto &list = result.value();
                        auto &out = state->perService[index];
                        if (!type || *type == AudioExtractionType::Note) {
                            for (const auto &item : list.note) {
                                if (!item.id.isEmpty())
                                    out.append(convertExtractor(AudioExtractionType::Note, service, item));
                            }
                        }
                        if (!type || *type == AudioExtractionType::Tempo) {
                            for (const auto &item : list.tempo) {
                                if (!item.id.isEmpty())
                                    out.append(convertExtractor(AudioExtractionType::Tempo, service, item));
                            }
                        }
                        if (!type || *type == AudioExtractionType::Pitch) {
                            for (const auto &item : list.pitch) {
                                if (!item.id.isEmpty())
                                    out.append(convertExtractor(AudioExtractionType::Pitch, service, item));
                            }
                        }
                        if (!type || *type == AudioExtractionType::Separation) {
                            for (const auto &item : list.separation) {
                                if (item.id.isEmpty())
                                    continue;
                                QStringList trackNames;
                                for (const auto &track : item.tracks)
                                    trackNames.append(track.name);
                                out.append(convertExtractor(AudioExtractionType::Separation, service, item, trackNames));
                            }
                        }
                    }
                }
                if (--state->remaining == 0)
                    finalize();
            });
            watcher->setFuture(client->getExtractors(service));
        }

        return future;
    }

    AudioExtractionJob *AudioExtractionService::startExtraction(AudioExtractionType type, const AudioExtractorInfo &extractor,
                                                                const AudioExtractionInput &input,
                                                                const AudioSeparationOptions &separation,
                                                                QObject *parent) const {
        return new AudioExtractionJob(type, extractor, input, separation, parent);
    }

    AudioExtractionApplyResult AudioExtractionService::applyExtractedNotes(Core::ProjectWindowInterface *window,
                                                                           dspx::AudioClip *clip,
                                                                           const AudioExtractionResult &result) const {
        AudioExtractionApplyResult applyResult;
        if (!clipBelongsToWindow(window, clip)) {
            applyResult.status = AudioExtractionApplyResult::InvalidSource;
            applyResult.errorMessage = tr("The original audio clip is no longer available.");
            return applyResult;
        }
        auto *controller = window->projectDocumentContext()->document()->transactionController();
        const auto transaction = controller->beginTransaction();
        if (transaction == Core::TransactionController::TransactionId::Invalid) {
            applyResult.status = AudioExtractionApplyResult::TransactionConflict;
            applyResult.errorMessage = tr("The extracted track insertion transaction could not be started.");
            return applyResult;
        }
        if (const auto error = insertExtractedClips(window, clip, AudioExtractionType::Note, result, {}, {}, applyResult.outputs); !error.isEmpty()) {
            controller->abortTransaction(transaction);
            applyResult.outputs.clear();
            applyResult.status = AudioExtractionApplyResult::Failed;
            applyResult.errorMessage = error;
            return applyResult;
        }
        if (!controller->commitTransaction(transaction, tr("Extracting %Ln note(s)", nullptr, static_cast<int>(result.notes.size())))) {
            controller->abortTransaction(transaction);
            applyResult.outputs.clear();
            applyResult.status = AudioExtractionApplyResult::Failed;
            applyResult.errorMessage = tr("Could not commit the extracted tracks.");
            return applyResult;
        }
        applyResult.status = AudioExtractionApplyResult::Applied;
        return applyResult;
    }

    AudioExtractionApplyResult AudioExtractionService::applyExtractedPitch(Core::ProjectWindowInterface *window,
                                                                           dspx::AudioClip *clip,
                                                                           const AudioExtractionResult &result) const {
        AudioExtractionApplyResult applyResult;
        if (!clipBelongsToWindow(window, clip)) {
            applyResult.status = AudioExtractionApplyResult::InvalidSource;
            applyResult.errorMessage = tr("The original audio clip is no longer available.");
            return applyResult;
        }
        if (!std::isfinite(result.pitchSampleRate) || result.pitchSampleRate <= 0.0) {
            applyResult.status = AudioExtractionApplyResult::Failed;
            applyResult.errorMessage = tr("The extracted pitch data is invalid.");
            return applyResult;
        }
        auto *controller = window->projectDocumentContext()->document()->transactionController();
        const auto transaction = controller->beginTransaction();
        if (transaction == Core::TransactionController::TransactionId::Invalid) {
            applyResult.status = AudioExtractionApplyResult::TransactionConflict;
            applyResult.errorMessage = tr("The extracted track insertion transaction could not be started.");
            return applyResult;
        }
        if (const auto error = insertExtractedClips(window, clip, AudioExtractionType::Pitch, result, {}, {}, applyResult.outputs); !error.isEmpty()) {
            controller->abortTransaction(transaction);
            applyResult.outputs.clear();
            applyResult.status = AudioExtractionApplyResult::Failed;
            applyResult.errorMessage = error;
            return applyResult;
        }
        if (!controller->commitTransaction(transaction, tr("Extracting pitch"))) {
            controller->abortTransaction(transaction);
            applyResult.outputs.clear();
            applyResult.status = AudioExtractionApplyResult::Failed;
            applyResult.errorMessage = tr("Could not commit the extracted tracks.");
            return applyResult;
        }
        applyResult.status = AudioExtractionApplyResult::Applied;
        return applyResult;
    }

    AudioExtractionApplyResult AudioExtractionService::applySeparatedAudio(Core::ProjectWindowInterface *window,
                                                                           dspx::AudioClip *clip,
                                                                           const AudioExtractionResult &result,
                                                                           const SeparatedTrackApplyOptions &options) const {
        AudioExtractionApplyResult applyResult;
        if (!clipBelongsToWindow(window, clip)) {
            applyResult.status = AudioExtractionApplyResult::InvalidSource;
            applyResult.errorMessage = tr("The original audio clip is no longer available.");
            return applyResult;
        }
        if (result.stems.isEmpty()) {
            applyResult.status = AudioExtractionApplyResult::Failed;
            applyResult.errorMessage = tr("No separated audio tracks are available.");
            return applyResult;
        }

        if (options.outputMode == SeparatedTrackApplyOptions::Embed) {
            using EmbeddedAudio = Audio::EmbeddedAudio;
            if (result.embeddedStems.size() != result.stems.size()) {
                applyResult.status = AudioExtractionApplyResult::Failed;
                applyResult.errorMessage = tr("Separated audio is not prepared for embedding.");
                return applyResult;
            }
            auto *store = EmbeddedAudio::of(window->projectDocumentContext());
            if (!store) {
                applyResult.status = AudioExtractionApplyResult::Failed;
                applyResult.errorMessage = tr("Embedded audio storage is unavailable.");
                return applyResult;
            }
            QList<EmbeddedAudio::Conflict> conflicts;
            conflicts.reserve(result.embeddedStems.size());
            for (const auto &audio : result.embeddedStems)
                conflicts.append(store->conflict(audio));
            QString insertError;
            const auto status = store->apply(result.embeddedStems, conflicts, tr("Separating audio into %Ln track(s)", nullptr, static_cast<int>(result.stems.size())), [&](const QList<dspx::AudioPathInfo> &paths) {
                applyResult.outputs.clear();
                insertError = insertExtractedClips(window, clip, AudioExtractionType::Separation, result, paths, {}, applyResult.outputs);
                return insertError.isEmpty();
            }, options.allowDowngrade);
            switch (status) {
                case EmbeddedAudio::ApplyResult::Applied:
                    applyResult.status = AudioExtractionApplyResult::Applied;
                    return applyResult;
                case EmbeddedAudio::ApplyResult::NoChange:
                    applyResult.status = AudioExtractionApplyResult::NoChange;
                    return applyResult;
                case EmbeddedAudio::ApplyResult::Busy:
                case EmbeddedAudio::ApplyResult::Stale:
                    applyResult.outputs.clear();
                    applyResult.status = AudioExtractionApplyResult::TransactionConflict;
                    applyResult.errorMessage = tr("The extracted track insertion transaction could not be started.");
                    return applyResult;
                case EmbeddedAudio::ApplyResult::DowngradeRequired:
                    applyResult.outputs.clear();
                    applyResult.status = AudioExtractionApplyResult::CompressionConflict;
                    applyResult.errorMessage = tr("Some separated audio matches lossless audio in this project.");
                    return applyResult;
                case EmbeddedAudio::ApplyResult::WriteFailed:
                    applyResult.outputs.clear();
                    applyResult.status = AudioExtractionApplyResult::Failed;
                    applyResult.errorMessage = insertError.isEmpty() ? tr("Could not commit the extracted tracks.") : insertError;
                    return applyResult;
            }
            applyResult.outputs.clear();
            applyResult.status = AudioExtractionApplyResult::Failed;
            applyResult.errorMessage = tr("Could not commit the extracted tracks.");
            return applyResult;
        }

        const QFileInfo directoryInfo(options.directory);
        if (!directoryInfo.isDir() || !directoryInfo.isWritable()) {
            applyResult.status = AudioExtractionApplyResult::Failed;
            applyResult.errorMessage = tr("Choose a writable directory for the separated audio.");
            return applyResult;
        }
        const QString outputDirectory = directoryInfo.absoluteFilePath();

        QSet<QString> names;
        QStringList destinations;
        destinations.reserve(result.stems.size());
        for (const auto &stem : result.stems) {
            const auto name = safeName(clip->name()) + u'_' + safeName(stem.fileNameSuffix) + QStringLiteral(".wav");
            if (names.contains(name.toCaseFolded())) {
                applyResult.status = AudioExtractionApplyResult::Failed;
                applyResult.errorMessage = tr("The separated track names produce duplicate file names.");
                return applyResult;
            }
            names.insert(name.toCaseFolded());
            const auto target = QDir(outputDirectory).absoluteFilePath(name);
            const QFileInfo existing(target);
            if (existing.exists() || existing.isSymLink()) {
                if (options.approvedOverwrites) {
                    const auto approved = options.approvedOverwrites->constFind(fileKey(target));
                    if (existing.isSymLink() || !existing.isFile() || approved == options.approvedOverwrites->cend()
                        || approved->first != existing.size() || approved->second != existing.lastModified()) {
                        applyResult.status = AudioExtractionApplyResult::FileExists;
                        applyResult.conflictPath = target;
                        applyResult.errorMessage = tr("An output file appeared or changed during extraction. Start again to confirm overwriting it.");
                        return applyResult;
                    }
                } else if (!options.overwrite || existing.isSymLink() || !existing.isFile()) {
                    applyResult.status = AudioExtractionApplyResult::FileExists;
                    applyResult.conflictPath = target;
                    applyResult.errorMessage = tr("Destination file already exists.");
                    return applyResult;
                }
            }
            destinations.append(target);
        }

        auto *controller = window->projectDocumentContext()->document()->transactionController();
        const auto transaction = controller->beginTransaction();
        if (transaction == Core::TransactionController::TransactionId::Invalid) {
            applyResult.status = AudioExtractionApplyResult::TransactionConflict;
            applyResult.errorMessage = tr("The extracted track insertion transaction could not be started.");
            return applyResult;
        }

        QTemporaryDir backups(temporaryDirectoryPath(QStringLiteral("extraction-backup")));
        QStringList writtenFiles;
        QMap<QString, QString> backupFiles;
        const auto abort = [&](const QString &message) {
            controller->abortTransaction(transaction);
            QStringList failedRestores;
            for (const auto &file : writtenFiles) {
                const bool restored = backupFiles.contains(file) ? copyFile(backupFiles.value(file), file) : QFile::remove(file);
                if (!restored)
                    failedRestores.append(QDir::toNativeSeparators(file));
            }
            applyResult.outputs.clear();
            applyResult.status = AudioExtractionApplyResult::Failed;
            if (!failedRestores.isEmpty()) {
                backups.setAutoRemove(false);
                applyResult.errorMessage = tr("%1\nSome files could not be restored. Backups are in %2.\n%3")
                                               .arg(message, QDir::toNativeSeparators(backups.path()), failedRestores.join(u'\n'));
            } else {
                applyResult.errorMessage = message;
            }
            return applyResult;
        };

        for (const auto &target : destinations) {
            const QFileInfo existing(target);
            if (existing.exists()) {
                const auto backup = backups.filePath(QString::number(backupFiles.size()) + QStringLiteral(".wav"));
                if (!backups.isValid() || !QFile::copy(target, backup))
                    return abort(tr("Could not back up an existing output file."));
                backupFiles.insert(target, backup);
            }
        }

        QList<dspx::AudioPathInfo> paths;
        paths.reserve(result.stems.size());
        const auto *locker = window->projectDocumentContext()->fileLocker();
        for (qsizetype index = 0; index < result.stems.size(); ++index) {
            const auto &target = destinations.at(index);
            if (!copyFile(result.stems.at(index).filePath, target))
                return abort(tr("Could not save the separated audio files."));
            writtenFiles.append(target);
            const QFileInfo info(target);
            dspx::AudioPathInfo path;
            path.absoluteDir = info.absolutePath();
            path.fileName = info.fileName();
            path.digest = result.stems.at(index).digest;
            if (locker && !locker->path().isEmpty()) {
                const auto projectDirectory = QFileInfo(locker->path()).absoluteDir();
                const auto relative = projectDirectory.relativeFilePath(info.absoluteFilePath());
                if (!QDir::isAbsolutePath(relative) && relative != QStringLiteral("..") && !relative.startsWith(QStringLiteral("../")))
                    path.relativeDir = projectDirectory.relativeFilePath(info.absolutePath());
            }
            paths.append(path);
        }

        if (const auto error = insertExtractedClips(window, clip, AudioExtractionType::Separation, result, paths, destinations, applyResult.outputs); !error.isEmpty())
            return abort(error);
        if (!controller->commitTransaction(transaction, tr("Separating audio into %Ln track(s)", nullptr, static_cast<int>(result.stems.size()))))
            return abort(tr("Could not commit the extracted tracks."));
        applyResult.status = AudioExtractionApplyResult::Applied;
        return applyResult;
    }

}

#include "moc_AudioExtractionService.cpp"
