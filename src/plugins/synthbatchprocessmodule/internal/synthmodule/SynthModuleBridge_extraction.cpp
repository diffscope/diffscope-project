// SPDX-FileCopyrightText: Team OpenVPI
// SPDX-License-Identifier: LGPL-3.0-or-later

#include "SynthModuleBridge.h"

#include <algorithm>
#include <cmath>
#include <cstring>
#include <memory>
#include <optional>
#include <utility>

#include <QElapsedTimer>
#include <QFutureWatcher>
#include <QJSEngine>
#include <QPointer>
#include <QVector>

#include <dspxmodelORM/AudioClip.h>
#include <dspxmodelORM/Clip.h>
#include <dspxmodelORM/Track.h>

#include <coreplugin/ProjectWindowInterface.h>
#include <dspxproject/Document.h>
#include <dspxproject/ProjectDocumentContext.h>
#include <transactional/TransactionController.h>

#include <audio/EmbeddedAudio.h>
#include <batchprocess/DocumentInterface.h>
#include <batchprocess/FileSystemAccessInterface.h>
#include <synth/AudioExtractionJob.h>
#include <synth/AudioExtractionService.h>
#include <synth/SynthInterface.h>
#include <synth/TempoExtraction.h>

namespace SynthBatchProcessModule::Internal {

    using namespace BatchProcess;

    namespace {

        std::optional<qint64> remainingTimeout(std::optional<qint64> totalTimeoutMs, const QElapsedTimer &elapsed) {
            if (!totalTimeoutMs)
                return std::nullopt;
            return std::max<qint64>(1, *totalTimeoutMs - elapsed.elapsed());
        }

        bool isTimedOut(std::optional<qint64> totalTimeoutMs, const QElapsedTimer &elapsed) {
            return totalTimeoutMs && elapsed.elapsed() >= *totalTimeoutMs;
        }

        QJSValue tempoPlanToJs(QJSEngine *engine, const Synth::TempoExtractionPlan &plan) {
            auto result = engine->newObject();
            result.setProperty(QStringLiteral("valid"), plan.isValid());
            result.setProperty(QStringLiteral("error"), plan.error.isEmpty() ? QJSValue(QJSValue::NullValue) : QJSValue(plan.error));
            result.setProperty(QStringLiteral("canKeepAudioPosition"), plan.keepAudioPositionError.isEmpty());
            result.setProperty(QStringLiteral("keepAudioPositionError"),
                               plan.keepAudioPositionError.isEmpty() ? QJSValue(QJSValue::NullValue) : QJSValue(plan.keepAudioPositionError));

            auto tempiJs = engine->newArray();
            quint32 tIdx = 0;
            if (plan.isValid()) {
                for (auto it = plan.tempi.lowerBound(plan.begin); it != plan.tempi.cend() && it.key() <= plan.end; ++it) {
                    auto pt = engine->newObject();
                    pt.setProperty(QStringLiteral("position"), it.key());
                    pt.setProperty(QStringLiteral("value"), it.value());
                    tempiJs.setProperty(tIdx++, pt);
                }
            }
            result.setProperty(QStringLiteral("tempi"), tempiJs);

            auto beatTicksJs = engine->newArray(static_cast<uint>(plan.beatTicks.size()));
            for (qsizetype i = 0; i < plan.beatTicks.size(); ++i)
                beatTicksJs.setProperty(static_cast<quint32>(i), plan.beatTicks.at(i));
            result.setProperty(QStringLiteral("beatTicks"), beatTicksJs);

            result.setProperty(QStringLiteral("referenceTick"), plan.referenceTick);
            result.setProperty(QStringLiteral("begin"), plan.begin);
            result.setProperty(QStringLiteral("end"), plan.end);
            result.setProperty(QStringLiteral("clipPosition"), plan.position);
            result.setProperty(QStringLiteral("clipStart"), plan.clipStart);
            result.setProperty(QStringLiteral("clipLength"), plan.clipLength);
            result.setProperty(QStringLiteral("clipContentLength"), plan.length);
            result.setProperty(QStringLiteral("fittedCount"), plan.fittedCount);
            result.setProperty(QStringLiteral("moveAudio"), plan.moveAudio);
            result.setProperty(QStringLiteral("bpm"), plan.bpm);
            result.setProperty(QStringLiteral("maxErrorMilliseconds"), plan.maxErrorMsec);
            result.setProperty(QStringLiteral("audioShiftMilliseconds"), plan.audioShiftMsec);
            return result;
        }

        QJSValue notesResultToJs(QJSEngine *engine, const QJSValue &extractorJs, const Synth::AudioExtractionResult &res) {
            auto notesJs = engine->newArray(static_cast<uint>(res.notes.size()));
            for (qsizetype i = 0; i < res.notes.size(); ++i) {
                const auto &n = res.notes.at(i);
                auto item = engine->newObject();
                item.setProperty(QStringLiteral("startSeconds"), n.startSeconds);
                item.setProperty(QStringLiteral("durationSeconds"), n.durationSeconds);
                item.setProperty(QStringLiteral("cent"), n.cent);
                notesJs.setProperty(static_cast<quint32>(i), item);
            }
            auto out = engine->newObject();
            out.setProperty(QStringLiteral("extractor"), extractorJs);
            out.setProperty(QStringLiteral("notes"), notesJs);
            return out;
        }

        QJSValue tempoResultToJs(QJSEngine *engine, const QJSValue &extractorJs, const Synth::AudioExtractionResult &res) {
            auto beatsJs = engine->newArray(static_cast<uint>(res.beats.size()));
            for (qsizetype i = 0; i < res.beats.size(); ++i) {
                const auto &b = res.beats.at(i);
                auto item = engine->newObject();
                item.setProperty(QStringLiteral("seconds"), b.seconds);
                item.setProperty(QStringLiteral("downbeat"), b.downbeat);
                beatsJs.setProperty(static_cast<quint32>(i), item);
            }
            auto out = engine->newObject();
            out.setProperty(QStringLiteral("extractor"), extractorJs);
            out.setProperty(QStringLiteral("beats"), beatsJs);
            return out;
        }

        QJSValue pitchResultToJs(QJSEngine *engine, const QJSValue &extractorJs, const Synth::AudioExtractionResult &res) {
            auto segmentsJs = engine->newArray(static_cast<uint>(res.pitch.size()));
            for (qsizetype i = 0; i < res.pitch.size(); ++i) {
                const auto &seg = res.pitch.at(i);
                auto centsJs = engine->newArray(static_cast<uint>(seg.cents.size()));
                for (qsizetype j = 0; j < seg.cents.size(); ++j)
                    centsJs.setProperty(static_cast<quint32>(j), seg.cents.at(j));
                auto item = engine->newObject();
                item.setProperty(QStringLiteral("startSeconds"), seg.startSeconds);
                item.setProperty(QStringLiteral("cents"), centsJs);
                segmentsJs.setProperty(static_cast<quint32>(i), item);
            }
            auto out = engine->newObject();
            out.setProperty(QStringLiteral("extractor"), extractorJs);
            out.setProperty(QStringLiteral("sampleRate"), res.pitchSampleRate);
            out.setProperty(QStringLiteral("segments"), segmentsJs);
            return out;
        }

    }

    QJSValue SynthModuleBridge::handleExtraction(const QString &operation, const QJSValue &args, const QByteArray &bytes) {
        auto *synth = Synth::SynthInterface::instance();
        auto *service = synth ? synth->audioExtractionService() : nullptr;
        if (!synth || !service)
            return failure(QStringLiteral("synth"), QStringLiteral("serviceUnavailable"));

        if (operation == QStringLiteral("extraction.getExtractors")) {
            std::optional<Synth::AudioExtractionType> typeFilter;
            const auto typeVal = args.property(0);
            if (!typeVal.isUndefined()) {
                typeFilter = parseExtractionType(typeVal.toString());
                if (!typeFilter)
                    return failure(QStringLiteral("range"), QStringLiteral("range"), QStringLiteral("Invalid audio extraction type."));
            }
            QUuid serviceId;
            const auto opts = args.property(1);
            std::optional<qint64> timeoutMs;
            if (opts.isObject()) {
                const auto sidVal = opts.property(QStringLiteral("serviceId"));
                if (!sidVal.isUndefined()) {
                    serviceId = QUuid::fromString(sidVal.toString());
                    if (serviceId.isNull() || !synth->containsServiceInstance(serviceId))
                        return failure(QStringLiteral("synth"), QStringLiteral("unknownService"));
                }
                QJSValue timeoutErr;
                timeoutMs = parseTimeoutMs(opts.property(QStringLiteral("timeoutMs")), timeoutErr, this);
                if (!timeoutErr.isUndefined())
                    return timeoutErr;
            }

            ProgressScope scope(this, nullptr, tr("Discovering Audio Extractors"),
                                tr("A batch script is discovering available audio extractors."), true);
            if (!scope.isActive())
                return failure(QStringLiteral("core"), QStringLiteral("transactionConflict"));

            auto future = service->discoverExtractors(typeFilter, serviceId);
            QFutureWatcher<Synth::AudioExtractorDiscoveryResult> watcher;
            const auto outcome = waitWithProgress(
                scope,
                [&] { return future.isFinished(); },
                [&] { future.cancel(); },
                [&](QObject *ctx, const std::function<void()> &wakeup) {
                    QObject::connect(&watcher, &QFutureWatcherBase::finished, ctx, wakeup);
                    watcher.setFuture(future);
                },
                timeoutMs);
            if (outcome.timedOut)
                return failure(QStringLiteral("synth"), QStringLiteral("timeout"));
            if (outcome.canceled)
                return failure(QStringLiteral("synth"), QStringLiteral("canceled"));
            if (future.isCanceled() || future.resultCount() < 1)
                return failure(QStringLiteral("synth"), QStringLiteral("extractionFailed"));

            const auto discovered = future.result();
            auto list = m_engine->newArray(static_cast<uint>(discovered.extractors.size()));
            for (qsizetype i = 0; i < discovered.extractors.size(); ++i)
                list.setProperty(static_cast<quint32>(i), extractorToJs(discovered.extractors.at(i)));
            return success(list);
        }

        if (operation == QStringLiteral("extraction.planTempo")) {
            auto *clip = audioClip(args.property(0));
            auto *window = clip ? projectWindow(clip) : nullptr;
            if (!clip || !window)
                return failure(QStringLiteral("core"), QStringLiteral("invalidObject"));

            const auto beatsVal = args.property(1);
            const quint32 count = beatsVal.property(QStringLiteral("length")).toUInt();
            QList<Synth::ExtractedBeat> beats;
            beats.reserve(static_cast<qsizetype>(count));
            for (quint32 i = 0; i < count; ++i) {
                const auto b = beatsVal.property(i);
                beats.append({b.property(QStringLiteral("seconds")).toNumber(), b.property(QStringLiteral("downbeat")).toBool()});
            }

            Synth::TempoExtractionOptions opts;
            const auto optsVal = args.property(2);
            if (optsVal.isObject()) {
                if (const auto v = optsVal.property(QStringLiteral("variable")); !v.isUndefined()) opts.variable = v.toBool();
                if (const auto v = optsVal.property(QStringLiteral("automatic")); !v.isUndefined()) opts.automatic = v.toBool();
                if (const auto v = optsVal.property(QStringLiteral("automaticReference")); !v.isUndefined()) opts.automaticReference = v.toBool();
                if (const auto v = optsVal.property(QStringLiteral("moveAudio")); !v.isUndefined()) opts.moveAudio = v.toBool();
                if (const auto v = optsVal.property(QStringLiteral("bpm")); !v.isUndefined()) opts.bpm = v.toNumber();
                if (const auto v = optsVal.property(QStringLiteral("smoothing")); !v.isUndefined()) opts.smoothing = v.toNumber();
                if (const auto v = optsVal.property(QStringLiteral("minimumSegmentBeats")); !v.isUndefined()) opts.minimumSegmentBeats = v.toInt();
                if (const auto v = optsVal.property(QStringLiteral("referenceBeat")); !v.isUndefined()) opts.referenceBeat = v.toInt();
                if (const auto v = optsVal.property(QStringLiteral("referenceTick")); !v.isUndefined()) opts.referenceTick = v.toInt();
            }

            QString inputError;
            const auto input = Synth::buildTempoExtractionInput(window, clip, beats, &inputError);
            if (!input) {
                Synth::TempoExtractionPlan invalid;
                invalid.error = inputError;
                return success(tempoPlanToJs(m_engine, invalid));
            }
            const auto plan = Synth::planExtractedTempo(*input, opts);
            return success(tempoPlanToJs(m_engine, plan));
        }

        if (operation == QStringLiteral("extraction.applyTempoPlan")) {
            auto *clip = audioClip(args.property(0));
            auto *window = clip ? projectWindow(clip) : nullptr;
            if (!clip || !window)
                return failure(QStringLiteral("core"), QStringLiteral("invalidObject"));
            auto *doc = window->projectDocumentContext()->document();
            if (!doc || doc->transactionController()->isTransactionActive())
                return failure(QStringLiteral("core"), QStringLiteral("transactionConflict"));

            const auto planVal = args.property(1);
            if (!planVal.property(QStringLiteral("valid")).toBool()) {
                const auto errVal = planVal.property(QStringLiteral("error"));
                return failure(QStringLiteral("synth"), QStringLiteral("tempoPlanFailed"),
                               errVal.isString() ? errVal.toString() : tr("The tempo plan is invalid."));
            }

            Synth::TempoExtractionPlan plan;
            plan.begin = planVal.property(QStringLiteral("begin")).toInt();
            plan.end = planVal.property(QStringLiteral("end")).toInt();
            plan.position = planVal.property(QStringLiteral("clipPosition")).toInt();
            plan.clipStart = planVal.property(QStringLiteral("clipStart")).toInt();
            plan.clipLength = planVal.property(QStringLiteral("clipLength")).toInt();
            plan.length = planVal.property(QStringLiteral("clipContentLength")).toInt();
            const auto tempiVal = planVal.property(QStringLiteral("tempi"));
            const quint32 count = tempiVal.property(QStringLiteral("length")).toUInt();
            for (quint32 i = 0; i < count; ++i) {
                const auto pt = tempiVal.property(i);
                plan.tempi.insert(pt.property(QStringLiteral("position")).toInt(), pt.property(QStringLiteral("value")).toNumber());
            }

            const auto applied = Synth::applyTempoExtractionPlan(window, clip, plan);
            switch (applied.status) {
                case Synth::AudioExtractionApplyResult::Applied:
                    return success(true);
                case Synth::AudioExtractionApplyResult::NoChange:
                    return success(false);
                case Synth::AudioExtractionApplyResult::TransactionConflict:
                    return failure(QStringLiteral("core"), QStringLiteral("transactionConflict"), applied.errorMessage);
                case Synth::AudioExtractionApplyResult::InvalidSource:
                    return failure(QStringLiteral("core"), QStringLiteral("invalidObject"), applied.errorMessage);
                default:
                    return failure(QStringLiteral("synth"), QStringLiteral("tempoPlanFailed"), applied.errorMessage);
            }
        }

        const bool toTrack = operation == QStringLiteral("extraction.extractNotesToTrack")
            || operation == QStringLiteral("extraction.extractPitchToTrack")
            || operation == QStringLiteral("extraction.separateAudioToTracks");

        Synth::AudioExtractionType extractionType = Synth::AudioExtractionType::Note;
        if (operation == QStringLiteral("extraction.extractNotes") || operation == QStringLiteral("extraction.extractNotesToTrack"))
            extractionType = Synth::AudioExtractionType::Note;
        else if (operation == QStringLiteral("extraction.extractTempo"))
            extractionType = Synth::AudioExtractionType::Tempo;
        else if (operation == QStringLiteral("extraction.extractPitch") || operation == QStringLiteral("extraction.extractPitchToTrack"))
            extractionType = Synth::AudioExtractionType::Pitch;
        else if (operation == QStringLiteral("extraction.separateAudio") || operation == QStringLiteral("extraction.separateAudioToTracks"))
            extractionType = Synth::AudioExtractionType::Separation;
        else
            return failure(QStringLiteral("core"), QStringLiteral("unsupportedOperation"));

        const auto sourceDesc = args.property(0);
        const auto optsVal = args.property(1);

        QJSValue timeoutErr;
        const auto timeoutMs = parseTimeoutMs(optsVal.isObject() ? optsVal.property(QStringLiteral("timeoutMs")) : QJSValue{}, timeoutErr, this);
        if (!timeoutErr.isUndefined())
            return timeoutErr;

        QPointer<Core::ProjectWindowInterface> window;
        QPointer<dspx::AudioClip> targetClip;
        Core::TransactionController::ScopedReadLock readLock;
        FileSystemHandle outputDirectoryHandle;
        Synth::SeparatedTrackApplyOptions applyOptions;
        Synth::AudioSeparationOptions separationOpts;

        if (toTrack) {
            targetClip = audioClip(sourceDesc);
            window = targetClip ? projectWindow(targetClip) : nullptr;
            if (!targetClip || !window)
                return failure(QStringLiteral("core"), QStringLiteral("invalidObject"));

            if (extractionType == Synth::AudioExtractionType::Separation) {
                const auto mode = optsVal.property(QStringLiteral("outputMode")).toString();
                if (mode == QStringLiteral("linkToFile")) {
                    QJSValue dirErr;
                    outputDirectoryHandle = directoryHandle(optsVal.property(QStringLiteral("directory")), FileAccessMode::Write, dirErr);
                    if (!outputDirectoryHandle.isValid())
                        return dirErr;
                    applyOptions.outputMode = Synth::SeparatedTrackApplyOptions::LinkToFile;
                    applyOptions.directory = outputDirectoryHandle.path();
                    applyOptions.overwrite = optsVal.property(QStringLiteral("overwrite")).toBool();
                } else {
                    applyOptions.outputMode = Synth::SeparatedTrackApplyOptions::Embed;
                    applyOptions.allowDowngrade = optsVal.property(QStringLiteral("allowDowngrade")).toBool();
                    const auto compVal = optsVal.property(QStringLiteral("compression"));
                    separationOpts.embeddedCompression = (!compVal.isUndefined() && compVal.toString() == QStringLiteral("lossy"))
                        ? Audio::EmbeddedAudio::Compression::Lossy
                        : Audio::EmbeddedAudio::Compression::Lossless;
                }
            }

            auto *doc = window->projectDocumentContext()->document();
            if (!doc || !readLock.acquire(doc->transactionController()))
                return failure(QStringLiteral("core"), QStringLiteral("transactionConflict"));
        }

        Synth::AudioExtractionInput input;
        if (toTrack) {
            QString inputError;
            const auto clipInput = Synth::AudioExtractionInput::fromAudioClip(window, targetClip, &inputError);
            if (!clipInput)
                return failure(QStringLiteral("audio"), QStringLiteral("sourceUnavailable"), inputError);
            input = *clipInput;
        } else {
            double offsetSeconds = 0.0;
            std::optional<double> durationSeconds;
            const bool hasRegion = optsVal.isObject() && !optsVal.property(QStringLiteral("region")).isUndefined();
            if (hasRegion) {
                const auto region = optsVal.property(QStringLiteral("region"));
                offsetSeconds = region.property(QStringLiteral("offsetSeconds")).toNumber();
                durationSeconds = region.property(QStringLiteral("durationSeconds")).toNumber();
            }

            const auto kind = sourceDesc.property(QStringLiteral("kind")).toString();
            if (kind == QStringLiteral("clip")) {
                if (hasRegion)
                    return failure(QStringLiteral("type"), QStringLiteral("type"), QStringLiteral("region is unsupported for AudioClip sources."));
                targetClip = audioClip(sourceDesc.property(QStringLiteral("object")));
                window = targetClip ? projectWindow(targetClip) : nullptr;
                if (!targetClip || !window)
                    return failure(QStringLiteral("core"), QStringLiteral("invalidObject"));
                QString inputError;
                const auto clipInput = Synth::AudioExtractionInput::fromAudioClip(window, targetClip, &inputError);
                if (!clipInput)
                    return failure(QStringLiteral("audio"), QStringLiteral("sourceUnavailable"), inputError);
                input = *clipInput;
            } else if (kind == QStringLiteral("file")) {
                QJSValue fsErr;
                const auto handle = fileHandle(sourceDesc.property(QStringLiteral("object")), FileAccessMode::Read, fsErr);
                if (!handle.isValid())
                    return fsErr;
                input = Synth::AudioExtractionInput::fromFile(handle.path(), offsetSeconds, durationSeconds);
            } else if (kind == QStringLiteral("bytes")) {
                input = Synth::AudioExtractionInput::fromEncodedBytes(bytes, offsetSeconds, durationSeconds);
            } else if (kind == QStringLiteral("pcm")) {
                const double sampleRate = sourceDesc.property(QStringLiteral("sampleRate")).toNumber();
                const int channelCount = sourceDesc.property(QStringLiteral("channelCount")).toInt();
                const qsizetype frameCount = static_cast<qsizetype>(sourceDesc.property(QStringLiteral("frameCount")).toNumber());
                if (!std::isfinite(sampleRate) || sampleRate <= 0.0 || channelCount <= 0 || channelCount > 256 || frameCount <= 0
                    || bytes.size() != static_cast<qsizetype>(channelCount) * frameCount * static_cast<qsizetype>(sizeof(float))) {
                    return failure(QStringLiteral("range"), QStringLiteral("range"), QStringLiteral("The PCM audio buffer is invalid."));
                }
                QList<QVector<float>> channels;
                channels.reserve(channelCount);
                for (int ch = 0; ch < channelCount; ++ch) {
                    QVector<float> channel(frameCount);
                    std::memcpy(channel.data(),
                                bytes.constData() + static_cast<qsizetype>(ch) * frameCount * static_cast<qsizetype>(sizeof(float)),
                                static_cast<size_t>(frameCount) * sizeof(float));
                    if (std::ranges::any_of(channel, [](float sample) { return !std::isfinite(sample); }))
                        return failure(QStringLiteral("range"), QStringLiteral("range"), QStringLiteral("Audio samples must be finite."));
                    channels.append(std::move(channel));
                }
                input = Synth::AudioExtractionInput::fromPcm(sampleRate, channels, offsetSeconds, durationSeconds);
            } else {
                const auto obj = sourceDesc.property(QStringLiteral("object"));
                if (auto *clip = audioClip(obj)) {
                    if (hasRegion)
                        return failure(QStringLiteral("type"), QStringLiteral("type"), QStringLiteral("region is unsupported for AudioClip sources."));
                    targetClip = clip;
                    window = projectWindow(clip);
                    if (!window)
                        return failure(QStringLiteral("core"), QStringLiteral("invalidObject"));
                    QString inputError;
                    const auto clipInput = Synth::AudioExtractionInput::fromAudioClip(window, targetClip, &inputError);
                    if (!clipInput)
                        return failure(QStringLiteral("audio"), QStringLiteral("sourceUnavailable"), inputError);
                    input = *clipInput;
                } else {
                    QJSValue fsErr;
                    const auto handle = fileHandle(obj, FileAccessMode::Read, fsErr);
                    if (!handle.isValid())
                        return fsErr;
                    input = Synth::AudioExtractionInput::fromFile(handle.path(), offsetSeconds, durationSeconds);
                }
            }
        }

        QElapsedTimer elapsed;
        elapsed.start();

        ProgressScope scope(this, window.data(), tr("Extracting Audio"),
                            tr("A batch script is running audio extraction."), true);
        if (!scope.isActive())
            return failure(QStringLiteral("core"), QStringLiteral("transactionConflict"));

        Synth::AudioExtractorInfo resolvedExtractor;
        const auto extractorVal = optsVal.isObject() ? optsVal.property(QStringLiteral("extractor")) : QJSValue{};
        if (extractorVal.isUndefined()) {
            auto future = service->discoverExtractors(extractionType);
            QFutureWatcher<Synth::AudioExtractorDiscoveryResult> watcher;
            const auto outcome = waitWithProgress(
                scope,
                [&] { return future.isFinished(); },
                [&] { future.cancel(); },
                [&](QObject *ctx, const std::function<void()> &wakeup) {
                    QObject::connect(&watcher, &QFutureWatcherBase::finished, ctx, wakeup);
                    watcher.setFuture(future);
                },
                remainingTimeout(timeoutMs, elapsed));
            if (outcome.timedOut)
                return failure(QStringLiteral("synth"), QStringLiteral("timeout"));
            if (outcome.canceled)
                return failure(QStringLiteral("synth"), QStringLiteral("canceled"));
            if (future.isCanceled() || future.resultCount() < 1)
                return failure(QStringLiteral("synth"), QStringLiteral("serviceUnavailable"));
            const auto discovered = future.result();
            if (discovered.extractors.isEmpty())
                return failure(QStringLiteral("synth"), QStringLiteral("serviceUnavailable"), discovered.errors.join(QLatin1Char('\n')));
            resolvedExtractor = discovered.extractors.first();
        } else if (jsToExtractor(extractorVal, &resolvedExtractor)) {
            if (resolvedExtractor.type != extractionType)
                return failure(QStringLiteral("synth"), QStringLiteral("unknownExtractor"));
            if (!synth->containsServiceInstance(resolvedExtractor.serviceId))
                return failure(QStringLiteral("synth"), QStringLiteral("unknownService"));
            if (!synth->serviceInstanceDetails(resolvedExtractor.serviceId).configuration().isEnabled())
                return failure(QStringLiteral("synth"), QStringLiteral("serviceUnavailable"));
        } else {
            const auto extractorId = extractorVal.property(QStringLiteral("extractorId")).toString();
            QUuid serviceId;
            const auto sidVal = extractorVal.property(QStringLiteral("serviceId"));
            if (!sidVal.isUndefined()) {
                serviceId = QUuid::fromString(sidVal.toString());
                if (serviceId.isNull() || !synth->containsServiceInstance(serviceId))
                    return failure(QStringLiteral("synth"), QStringLiteral("unknownService"));
            }
            auto future = service->discoverExtractors(extractionType, serviceId);
            QFutureWatcher<Synth::AudioExtractorDiscoveryResult> watcher;
            const auto outcome = waitWithProgress(
                scope,
                [&] { return future.isFinished(); },
                [&] { future.cancel(); },
                [&](QObject *ctx, const std::function<void()> &wakeup) {
                    QObject::connect(&watcher, &QFutureWatcherBase::finished, ctx, wakeup);
                    watcher.setFuture(future);
                },
                remainingTimeout(timeoutMs, elapsed));
            if (outcome.timedOut)
                return failure(QStringLiteral("synth"), QStringLiteral("timeout"));
            if (outcome.canceled)
                return failure(QStringLiteral("synth"), QStringLiteral("canceled"));
            if (future.isCanceled() || future.resultCount() < 1)
                return failure(QStringLiteral("synth"), QStringLiteral("serviceUnavailable"));
            const auto discovered = future.result();
            const auto it = std::ranges::find_if(discovered.extractors, [&](const auto &candidate) {
                return candidate.id == extractorId && (serviceId.isNull() || candidate.serviceId == serviceId);
            });
            if (it == discovered.extractors.cend())
                return failure(QStringLiteral("synth"), QStringLiteral("unknownExtractor"));
            resolvedExtractor = *it;
        }

        if (extractionType == Synth::AudioExtractionType::Separation) {
            const int stemCount = static_cast<int>(resolvedExtractor.tracks.size());
            if (stemCount <= 0)
                return failure(QStringLiteral("synth"), QStringLiteral("extractionFailed"), tr("The separation extractor does not declare any stems."));
            const auto outCountVal = optsVal.isObject() ? optsVal.property(QStringLiteral("outputTrackCount")) : QJSValue{};
            const auto routesVal = optsVal.isObject() ? optsVal.property(QStringLiteral("outputRoutes")) : QJSValue{};
            const int outputTrackCount = outCountVal.isUndefined() ? stemCount : outCountVal.toInt();
            if (outputTrackCount < 1 || outputTrackCount > stemCount)
                return failure(QStringLiteral("range"), QStringLiteral("range"), QStringLiteral("outputTrackCount must be an integer in [1, extractor.tracks.length]."));
            QList<int> routes;
            if (routesVal.isUndefined()) {
                if (outputTrackCount != stemCount)
                    return failure(QStringLiteral("range"), QStringLiteral("range"), QStringLiteral("outputRoutes is required when outputTrackCount differs from extractor.tracks.length."));
                routes.reserve(stemCount);
                for (int i = 0; i < stemCount; ++i)
                    routes.append(i);
            } else {
                const quint32 len = routesVal.property(QStringLiteral("length")).toUInt();
                if (static_cast<int>(len) != stemCount)
                    return failure(QStringLiteral("range"), QStringLiteral("range"), QStringLiteral("outputRoutes length must equal extractor.tracks.length."));
                QVector<bool> used(outputTrackCount, false);
                routes.reserve(stemCount);
                for (quint32 i = 0; i < len; ++i) {
                    const double v = routesVal.property(i).toNumber();
                    if (!std::isfinite(v) || std::trunc(v) != v || v < -1 || v >= outputTrackCount)
                        return failure(QStringLiteral("range"), QStringLiteral("range"), QStringLiteral("outputRoutes entries must be -1 or an integer in [0, outputTrackCount - 1]."));
                    const int route = static_cast<int>(v);
                    routes.append(route);
                    if (route >= 0)
                        used[route] = true;
                }
                if (std::ranges::any_of(used, [](bool u) { return !u; }))
                    return failure(QStringLiteral("range"), QStringLiteral("range"), QStringLiteral("Every output track index in [0, outputTrackCount - 1] must receive at least one stem."));
            }
            separationOpts.outputTrackCount = outputTrackCount;
            separationOpts.outputRoutes = std::move(routes);
        }

        if (isTimedOut(timeoutMs, elapsed))
            return failure(QStringLiteral("synth"), QStringLiteral("timeout"));

        std::unique_ptr<Synth::AudioExtractionJob> job(service->startExtraction(extractionType, resolvedExtractor, input, separationOpts));
        if (!job)
            return failure(QStringLiteral("synth"), QStringLiteral("extractionFailed"));

        QObject progressReceiver;
        QObject::connect(job.get(), &Synth::AudioExtractionJob::progressChanged, &progressReceiver, [&] {
            if (job->isProgressDeterminate())
                scope.setProgress(job->progress());
            else
                scope.setIndeterminate();
        });

        const auto outcome = waitWithProgress(
            scope,
            [&] { return job->isFinished(); },
            [&] { job->cancel(); },
            [&](QObject *ctx, const std::function<void()> &wakeup) {
                QObject::connect(job.get(), &Synth::AudioExtractionJob::finished, ctx, wakeup);
            },
            remainingTimeout(timeoutMs, elapsed));

        if (outcome.timedOut)
            return failure(QStringLiteral("synth"), QStringLiteral("timeout"));
        if (outcome.canceled || job->isCanceled())
            return failure(QStringLiteral("synth"), QStringLiteral("canceled"));
        if (!job->errorMessage().isEmpty())
            return failure(QStringLiteral("synth"), QStringLiteral("extractionFailed"), job->errorMessage(), {}, job->errorPayload());

        const auto &extracted = job->result();
        const auto extractorJs = extractorToJs(extracted.extractor);

        if (!toTrack) {
            if (extractionType == Synth::AudioExtractionType::Note)
                return success(notesResultToJs(m_engine, extractorJs, extracted));
            if (extractionType == Synth::AudioExtractionType::Tempo)
                return success(tempoResultToJs(m_engine, extractorJs, extracted));
            if (extractionType == Synth::AudioExtractionType::Pitch)
                return success(pitchResultToJs(m_engine, extractorJs, extracted));

            auto stemsJs = m_engine->newArray(static_cast<uint>(extracted.stems.size()));
            for (qsizetype i = 0; i < extracted.stems.size(); ++i) {
                const auto &stem = extracted.stems.at(i);
                const auto decoded = decodeAudioFile(stem.filePath, QStringLiteral("audio"), QStringLiteral("decodeFailed"));
                if (!decoded.property(QStringLiteral("ok")).toBool())
                    return decoded;
                auto item = m_engine->newObject();
                item.setProperty(QStringLiteral("name"), stem.name);
                item.setProperty(QStringLiteral("fileNameSuffix"), stem.fileNameSuffix);
                item.setProperty(QStringLiteral("audio"), decoded.property(QStringLiteral("value")));
                stemsJs.setProperty(static_cast<quint32>(i), item);
            }
            auto out = m_engine->newObject();
            out.setProperty(QStringLiteral("extractor"), extractorJs);
            out.setProperty(QStringLiteral("stems"), stemsJs);
            return success(out);
        }

        if (!window || window->isEffectivelyClosed() || !targetClip || !readLock)
            return failure(QStringLiteral("core"), QStringLiteral("invalidObject"));

        if (extractionType == Synth::AudioExtractionType::Separation
            && applyOptions.outputMode == Synth::SeparatedTrackApplyOptions::LinkToFile) {
            FileSystemError fsErr;
            if (!FileSystemAccessInterface::instance()->validateHandle(
                    m_context, outputDirectoryHandle, FileAccessMode::Write, FileSystemHandle::Directory, &fsErr)) {
                return fileFailure(fsErr);
            }
        }

        readLock.release();

        Synth::AudioExtractionApplyResult applyRes;
        if (extractionType == Synth::AudioExtractionType::Note)
            applyRes = service->applyExtractedNotes(window, targetClip, extracted);
        else if (extractionType == Synth::AudioExtractionType::Pitch)
            applyRes = service->applyExtractedPitch(window, targetClip, extracted);
        else
            applyRes = service->applySeparatedAudio(window, targetClip, extracted, applyOptions);

        switch (applyRes.status) {
            case Synth::AudioExtractionApplyResult::Applied:
                break;
            case Synth::AudioExtractionApplyResult::TransactionConflict:
                return failure(QStringLiteral("core"), QStringLiteral("transactionConflict"), applyRes.errorMessage);
            case Synth::AudioExtractionApplyResult::CompressionConflict:
                return failure(QStringLiteral("audio"), QStringLiteral("compressionConflict"), applyRes.errorMessage);
            case Synth::AudioExtractionApplyResult::FileExists:
                return failure(QStringLiteral("file"), QStringLiteral("alreadyExists"), applyRes.errorMessage, applyRes.conflictPath);
            case Synth::AudioExtractionApplyResult::InvalidSource:
                return failure(QStringLiteral("core"), QStringLiteral("invalidObject"), applyRes.errorMessage);
            default:
                return failure(QStringLiteral("synth"), QStringLiteral("extractionFailed"), applyRes.errorMessage);
        }

        auto *docs = DocumentInterface::instance();
        if (extractionType == Synth::AudioExtractionType::Note || extractionType == Synth::AudioExtractionType::Pitch) {
            if (applyRes.outputs.isEmpty() || !applyRes.outputs.first().track || !applyRes.outputs.first().clip)
                return failure(QStringLiteral("synth"), QStringLiteral("extractionFailed"));
            const auto &first = applyRes.outputs.first();
            auto out = m_engine->newObject();
            out.setProperty(QStringLiteral("track"), docs->toJavaScriptValue(m_context, first.track.data()));
            out.setProperty(QStringLiteral("clip"), docs->toJavaScriptValue(m_context, first.clip.data()));
            out.setProperty(QStringLiteral("result"),
                            extractionType == Synth::AudioExtractionType::Note
                                ? notesResultToJs(m_engine, extractorJs, extracted)
                                : pitchResultToJs(m_engine, extractorJs, extracted));
            return success(out);
        }

        auto outputsJs = m_engine->newArray(static_cast<uint>(applyRes.outputs.size()));
        for (qsizetype i = 0; i < applyRes.outputs.size(); ++i) {
            const auto &item = applyRes.outputs.at(i);
            auto obj = m_engine->newObject();
            obj.setProperty(QStringLiteral("name"), item.name);
            obj.setProperty(QStringLiteral("track"), docs->toJavaScriptValue(m_context, item.track.data()));
            obj.setProperty(QStringLiteral("clip"), docs->toJavaScriptValue(m_context, item.clip.data()));
            obj.setProperty(QStringLiteral("path"), item.filePath.isEmpty() ? QJSValue(QJSValue::NullValue) : QJSValue(item.filePath));
            outputsJs.setProperty(static_cast<quint32>(i), obj);
        }
        auto out = m_engine->newObject();
        out.setProperty(QStringLiteral("extractor"), extractorJs);
        out.setProperty(QStringLiteral("outputs"), outputsJs);
        return success(out);
    }

}
