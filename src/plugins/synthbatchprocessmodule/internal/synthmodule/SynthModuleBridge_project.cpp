// SPDX-FileCopyrightText: Team OpenVPI
// SPDX-License-Identifier: LGPL-3.0-or-later

#include "SynthModuleBridge.h"

#include <cmath>
#include <functional>
#include <memory>
#include <utility>
#include <vector>

#include <QJSEngine>
#include <QJsonObject>
#include <QSet>

#include <opendspx/mixedsinger.h>
#include <opendspx/singlesinger.h>
#include <opendspx/sourcemixingratio.h>

#include <dspxmodelORM/SingingClip.h>

#include <coreplugin/CoreInterface.h>
#include <coreplugin/ProjectWindowInterface.h>
#include <dspxproject/Document.h>
#include <dspxproject/ProjectDocumentContext.h>
#include <dspxproject/SourcesSelection.h>
#include <singercatalog/SingerInfo.h>
#include <singercatalog/SingerRegistry.h>
#include <stdcorelib/jsonconv_stdcorelib.h>
#include <transactional/TransactionController.h>

#include <batchprocess/DocumentInterface.h>
#include <synth/CrossSingerResynthesis.h>
#include <synth/ProjectSynthesisContext.h>
#include <synth/SynthesisPiece.h>
#include <synth/SynthesisWaitOperation.h>

namespace SynthBatchProcessModule::Internal {

    using namespace BatchProcess;

    namespace {

        opendspx::SingerRef parseSingerInit(const QString &architectureId, const QJSValue &value,
                                            const std::function<bool(const QJSValue &, QJsonValue *)> &toJson,
                                            QString &errorCategory, QString &errorMessage) {
            if (!value.isObject() || value.isArray()) {
                errorCategory = QStringLiteral("type");
                errorMessage = QStringLiteral("SingerInit must be an object.");
                return {};
            }
            const auto kindVal = value.property(QStringLiteral("kind"));
            if (!kindVal.isString()) {
                errorCategory = QStringLiteral("type");
                errorMessage = QStringLiteral("SingerInit.kind must be \"single\" or \"mixed\".");
                return {};
            }
            const auto kind = kindVal.toString();

            opendspx::Workspace workspace;
            const auto wsVal = value.property(QStringLiteral("workspace"));
            if (!wsVal.isUndefined()) {
                QJsonValue wsJson;
                if (!toJson(wsVal, &wsJson) || !wsJson.isObject()) {
                    errorCategory = QStringLiteral("type");
                    errorMessage = QStringLiteral("SingerInit.workspace must be a JSON object mapping namespaces to objects.");
                    return {};
                }
                const auto root = wsJson.toObject();
                for (auto it = root.constBegin(); it != root.constEnd(); ++it) {
                    if (!it.value().isObject()) {
                        errorCategory = QStringLiteral("type");
                        errorMessage = QStringLiteral("SingerInit.workspace entries must be JSON objects.");
                        return {};
                    }
                    const auto converted = jsonconv_stdcorelib::fromQJsonValue(it.value(), jsonconv_stdcorelib::IntegerConversion::PreserveInt32);
                    workspace[it.key().toStdString()] = converted.toObject();
                }
            }

            if (kind == QStringLiteral("single")) {
                const auto idVal = value.property(QStringLiteral("id"));
                if (!idVal.isString() || idVal.toString().isEmpty()) {
                    errorCategory = QStringLiteral("type");
                    errorMessage = QStringLiteral("SingleSingerInit.id must be a non-empty string.");
                    return {};
                }
                const auto singerId = idVal.toString();
                QJsonValue extra = QJsonValue::Null;
                const auto extraVal = value.property(QStringLiteral("extra"));
                if (extraVal.isUndefined()) {
                    if (auto *registry = Core::CoreInterface::singerRegistry();
                        registry && registry->containsSinger(architectureId, singerId)) {
                        const auto registered = registry->singerInfo(architectureId, singerId).defaultExtra();
                        extra = registered.isUndefined() ? QJsonValue::Null : registered;
                    }
                } else if (!toJson(extraVal, &extra)) {
                    errorCategory = QStringLiteral("type");
                    errorMessage = QStringLiteral("SingleSingerInit.extra must be a finite JSON value.");
                    return {};
                }
                return std::make_shared<opendspx::SingleSinger>(
                    singerId.toStdString(),
                    jsonconv_stdcorelib::fromQJsonValue(extra, jsonconv_stdcorelib::IntegerConversion::PreserveInt32),
                    std::move(workspace));
            }

            if (kind == QStringLiteral("mixed")) {
                QJsonValue extra = QJsonValue::Null;
                const auto extraVal = value.property(QStringLiteral("extra"));
                if (!extraVal.isUndefined() && !toJson(extraVal, &extra)) {
                    errorCategory = QStringLiteral("type");
                    errorMessage = QStringLiteral("MixedSingerInit.extra must be a finite JSON value.");
                    return {};
                }

                std::vector<opendspx::SingerRef> children;
                const auto singersVal = value.property(QStringLiteral("singers"));
                if (!singersVal.isUndefined()) {
                    if (!singersVal.isArray()) {
                        errorCategory = QStringLiteral("type");
                        errorMessage = QStringLiteral("MixedSingerInit.singers must be an array.");
                        return {};
                    }
                    const quint32 count = singersVal.property(QStringLiteral("length")).toUInt();
                    children.reserve(count);
                    for (quint32 i = 0; i < count; ++i) {
                        auto child = parseSingerInit(architectureId, singersVal.property(i), toJson, errorCategory, errorMessage);
                        if (!child)
                            return {};
                        children.push_back(std::move(child));
                    }
                }

                opendspx::SourceMixingRatio ratio;
                const auto ratioVal = value.property(QStringLiteral("ratio"));
                if (!ratioVal.isUndefined()) {
                    if (!ratioVal.isArray()) {
                        errorCategory = QStringLiteral("type");
                        errorMessage = QStringLiteral("MixedSingerInit.ratio must be an array.");
                        return {};
                    }
                    const quint32 ratioCount = ratioVal.property(QStringLiteral("length")).toUInt();
                    ratio.reserve(ratioCount);
                    for (quint32 i = 0; i < ratioCount; ++i) {
                        const auto item = ratioVal.property(i);
                        if (!item.isNumber()) {
                            errorCategory = QStringLiteral("type");
                            errorMessage = QStringLiteral("MixedSingerInit.ratio elements must be numbers.");
                            return {};
                        }
                        const double weight = item.toNumber();
                        if (!std::isfinite(weight) || weight < 0.0 || weight > 1.0) {
                            errorCategory = QStringLiteral("range");
                            errorMessage = QStringLiteral("MixedSingerInit.ratio elements must be in [0, 1].");
                            return {};
                        }
                        ratio.push_back(weight);
                    }
                    if (!ratio.valid()) {
                        errorCategory = QStringLiteral("range");
                        errorMessage = QStringLiteral("MixedSingerInit.ratio sum must not exceed 1.");
                        return {};
                    }
                }

                const size_t expectedRatioSize = children.size() > 1 ? children.size() - 1 : 0;
                if (ratio.size() != expectedRatioSize) {
                    errorCategory = QStringLiteral("range");
                    errorMessage = QStringLiteral("MixedSingerInit.ratio length must equal max(0, singers.length - 1).");
                    return {};
                }

                return std::make_shared<opendspx::MixedSinger>(
                    std::move(children),
                    std::move(ratio),
                    jsonconv_stdcorelib::fromQJsonValue(extra, jsonconv_stdcorelib::IntegerConversion::PreserveInt32),
                    std::move(workspace));
            }

            errorCategory = QStringLiteral("range");
            errorMessage = QStringLiteral("SingerInit.kind must be \"single\" or \"mixed\".");
            return {};
        }

        QString crossSingerStatusName(Synth::CrossSingerPieceResult::Status status) {
            switch (status) {
                case Synth::CrossSingerPieceResult::Succeeded: return QStringLiteral("succeeded");
                case Synth::CrossSingerPieceResult::Failed: return QStringLiteral("failed");
                case Synth::CrossSingerPieceResult::Canceled: return QStringLiteral("canceled");
                case Synth::CrossSingerPieceResult::Skipped: return QStringLiteral("skipped");
            }
            return QStringLiteral("skipped");
        }

    }

    QJSValue SynthModuleBridge::handleProject(const QString &operation, const QJSValue &args) {
        if (operation == QStringLiteral("projectState")) {
            auto *window = projectWindow(args.property(0));
            auto *context = window ? Synth::ProjectSynthesisContext::of(window) : nullptr;
            auto result = m_engine->newObject();
            result.setProperty(QStringLiteral("valid"), context != nullptr);
            if (context) {
                result.setProperty(QStringLiteral("synthesizingPieceCount"), context->synthesizingPieceCount());
                result.setProperty(QStringLiteral("queuedPieceCount"), context->queuedPieceCount());
            }
            return success(result);
        }

        auto *window = projectWindow(args.property(0));
        auto *context = window ? Synth::ProjectSynthesisContext::of(window) : nullptr;
        if (!context)
            return failure(QStringLiteral("core"), QStringLiteral("invalidObject"));

        if (operation == QStringLiteral("getProjectSynthesis"))
            return success();

        if (operation == QStringLiteral("getPieces")) {
            const auto pieces = context->pieces();
            auto list = m_engine->newArray(static_cast<uint>(pieces.size()));
            for (qsizetype i = 0; i < pieces.size(); ++i)
                list.setProperty(static_cast<quint32>(i), pieceToJs(pieces.at(i)));
            return success(list);
        }

        if (operation == QStringLiteral("getPiecesForClip")) {
            auto *clip = singingClip(args.property(1));
            if (!clip)
                return failure(QStringLiteral("core"), QStringLiteral("invalidObject"));
            if (projectWindow(clip) != window)
                return failure(QStringLiteral("core"), QStringLiteral("invalidData"));
            const auto pieces = context->piecesForClip(clip);
            auto list = m_engine->newArray(static_cast<uint>(pieces.size()));
            for (qsizetype i = 0; i < pieces.size(); ++i)
                list.setProperty(static_cast<quint32>(i), pieceToJs(pieces.at(i)));
            return success(list);
        }

        if (operation == QStringLiteral("getPiecesInRange")) {
            auto *clip = singingClip(args.property(1));
            if (!clip)
                return failure(QStringLiteral("core"), QStringLiteral("invalidObject"));
            if (projectWindow(clip) != window)
                return failure(QStringLiteral("core"), QStringLiteral("invalidData"));
            const double start = args.property(2).toNumber();
            const double length = args.property(3).toNumber();
            if (!std::isfinite(start) || start < 0.0 || !std::isfinite(length) || length < 0.0)
                return failure(QStringLiteral("range"), QStringLiteral("range"), QStringLiteral("Range start and length must be finite non-negative numbers."));
            const auto pieces = context->piecesInRange(clip, start, length);
            auto list = m_engine->newArray(static_cast<uint>(pieces.size()));
            for (qsizetype i = 0; i < pieces.size(); ++i)
                list.setProperty(static_cast<quint32>(i), pieceToJs(pieces.at(i)));
            return success(list);
        }

        if (operation == QStringLiteral("getPiece")) {
            const auto id = QUuid::fromString(args.property(1).toString());
            auto *piece = id.isNull() ? nullptr : context->pieceById(id);
            return success(piece ? pieceToJs(piece) : QJSValue(QJSValue::NullValue));
        }

        if (operation == QStringLiteral("resynthesize") || operation == QStringLiteral("resynthesizeClip")
            || operation == QStringLiteral("resynthesizePiece")) {
            const bool isProject = operation == QStringLiteral("resynthesize");
            const auto optsVal = isProject ? args.property(1) : args.property(2);
            auto fromStage = Synth::SynthesisTaskType::Pronunciation;
            bool readCache = true;
            bool writeCache = true;
            if (optsVal.isObject()) {
                const auto stageVal = optsVal.property(QStringLiteral("fromStage"));
                if (!stageVal.isUndefined()) {
                    const auto parsed = parseStage(stageVal.toString());
                    if (!parsed)
                        return failure(QStringLiteral("range"), QStringLiteral("range"), QStringLiteral("Invalid synthesis stage."));
                    fromStage = *parsed;
                }
                const auto readVal = optsVal.property(QStringLiteral("readCache"));
                if (!readVal.isUndefined())
                    readCache = readVal.toBool();
                const auto writeVal = optsVal.property(QStringLiteral("writeCache"));
                if (!writeVal.isUndefined())
                    writeCache = writeVal.toBool();
            }
            if (isProject) {
                context->resynthesizeProject(fromStage, readCache, writeCache);
                return success();
            }
            if (operation == QStringLiteral("resynthesizeClip")) {
                auto *clip = singingClip(args.property(1));
                if (!clip)
                    return failure(QStringLiteral("core"), QStringLiteral("invalidObject"));
                if (projectWindow(clip) != window)
                    return failure(QStringLiteral("core"), QStringLiteral("invalidData"));
                context->resynthesizeClip(clip, fromStage, readCache, writeCache);
                return success();
            }
            const auto id = QUuid::fromString(args.property(1).toString());
            auto *piece = id.isNull() ? nullptr : context->pieceById(id);
            if (!piece)
                return failure(QStringLiteral("synth"), QStringLiteral("unknownPiece"));
            context->resynthesizePiece(piece, fromStage, readCache, writeCache);
            return success();
        }

        if (operation == QStringLiteral("waitForSynthesis"))
            return projectWaitForSynthesis(window, context, args.property(1));

        if (operation == QStringLiteral("cancelPiece")) {
            const auto id = QUuid::fromString(args.property(1).toString());
            auto *piece = id.isNull() ? nullptr : context->pieceById(id);
            if (!piece)
                return success(false);
            const bool currentTaskOnly = args.property(2).toBool();
            return success(currentTaskOnly ? context->cancelPieceTask(piece) : context->cancelPiece(piece));
        }

        if (operation == QStringLiteral("cancelClip")) {
            auto *clip = singingClip(args.property(1));
            if (!clip)
                return failure(QStringLiteral("core"), QStringLiteral("invalidObject"));
            if (projectWindow(clip) != window)
                return failure(QStringLiteral("core"), QStringLiteral("invalidData"));
            return success(context->cancelClip(clip));
        }

        if (operation == QStringLiteral("cancelAll")) {
            context->cancelAll();
            return success();
        }

        if (operation == QStringLiteral("readPieceAudio"))
            return projectReadPieceAudio(context, args.property(1));

        if (operation == QStringLiteral("previewResynthesizeWithOtherSingers"))
            return projectOtherSingers(window, context, args.property(1), args.property(2), false);

        if (operation == QStringLiteral("resynthesizeWithOtherSingers"))
            return projectOtherSingers(window, context, args.property(1), args.property(2), true);

        return failure(QStringLiteral("core"), QStringLiteral("unsupportedOperation"));
    }

    QJSValue SynthModuleBridge::projectWaitForSynthesis(Core::ProjectWindowInterface *window,
                                                        Synth::ProjectSynthesisContext *context,
                                                        const QJSValue &options) {
        auto *doc = window->projectDocumentContext()->document();
        if (!doc || doc->transactionController()->isTransactionActive())
            return failure(QStringLiteral("core"), QStringLiteral("transactionConflict"));

        Synth::SynthesisWaitRequest request;
        std::optional<qint64> timeoutMs;
        bool throwOnFailure = false;

        if (options.isObject()) {
            const auto stageVal = options.property(QStringLiteral("untilStage"));
            if (!stageVal.isUndefined()) {
                const auto parsed = parseStage(stageVal.toString());
                if (!parsed)
                    return failure(QStringLiteral("range"), QStringLiteral("range"), QStringLiteral("Invalid synthesis stage."));
                request.untilStage = *parsed;
            }
            QJSValue timeoutError;
            timeoutMs = parseTimeoutMs(options.property(QStringLiteral("timeoutMs")), timeoutError, this);
            if (!timeoutError.isUndefined())
                return timeoutError;
            const auto throwVal = options.property(QStringLiteral("throwOnFailure"));
            if (!throwVal.isUndefined())
                throwOnFailure = throwVal.toBool();

            const auto clipsVal = options.property(QStringLiteral("clips"));
            const auto piecesVal = options.property(QStringLiteral("pieces"));
            if (!clipsVal.isUndefined() && !piecesVal.isUndefined())
                return failure(QStringLiteral("type"), QStringLiteral("type"), QStringLiteral("Specify either clips or pieces, not both."));
            if (!clipsVal.isUndefined()) {
                QSet<dspx::SingingClip *> seen;
                const quint32 count = clipsVal.property(QStringLiteral("length")).toUInt();
                for (quint32 i = 0; i < count; ++i) {
                    auto *clip = singingClip(clipsVal.property(i));
                    if (!clip)
                        return failure(QStringLiteral("core"), QStringLiteral("invalidObject"));
                    if (projectWindow(clip) != window)
                        return failure(QStringLiteral("core"), QStringLiteral("invalidData"));
                    if (seen.contains(clip))
                        return failure(QStringLiteral("range"), QStringLiteral("range"), QStringLiteral("clips must not contain duplicates."));
                    seen.insert(clip);
                    request.clips.append(clip);
                }
            }
            if (!piecesVal.isUndefined()) {
                context->synchronizeDocument();
                QSet<Synth::SynthesisPiece *> seen;
                const quint32 count = piecesVal.property(QStringLiteral("length")).toUInt();
                for (quint32 i = 0; i < count; ++i) {
                    const auto id = QUuid::fromString(piecesVal.property(i).toString());
                    auto *piece = id.isNull() ? nullptr : context->pieceById(id);
                    if (!piece)
                        return failure(QStringLiteral("synth"), QStringLiteral("unknownPiece"));
                    if (seen.contains(piece))
                        return failure(QStringLiteral("range"), QStringLiteral("range"), QStringLiteral("pieces must not contain duplicates."));
                    seen.insert(piece);
                    request.pieces.append(piece);
                }
            }
        }

        std::unique_ptr<Synth::SynthesisWaitOperation> op(context->waitForSynthesis(request));
        if (!op)
            return failure(QStringLiteral("core"), QStringLiteral("invalidObject"));

        ProgressScope scope(this, window, tr("Waiting for Synthesis"),
                            tr("A batch script is waiting for synthesis to complete."), false);
        if (!scope.isActive())
            return failure(QStringLiteral("core"), QStringLiteral("transactionConflict"));

        QObject progressReceiver;
        scope.setProgress(op->progress());
        QObject::connect(op.get(), &Synth::SynthesisWaitOperation::progressChanged, &progressReceiver, [&] {
            scope.setProgress(op->progress());
        });

        const auto outcome = waitWithProgress(
            scope,
            [&] { return op->isFinished(); },
            [&] { op->cancel(); },
            [&](QObject *ctx, const std::function<void()> &wakeup) {
                QObject::connect(op.get(), &Synth::SynthesisWaitOperation::finished, ctx, wakeup);
            },
            timeoutMs);

        if (outcome.canceled)
            return failure(QStringLiteral("synth"), QStringLiteral("canceled"));

        const auto waitRes = op->result();
        if (throwOnFailure && !outcome.timedOut && !waitRes.failedPieces.isEmpty()) {
            const auto *firstFailed = waitRes.failedPieces.first();
            const auto msg = firstFailed ? firstFailed->errorMessage() : QString{};
            return failure(QStringLiteral("synth"), QStringLiteral("synthesisFailed"), msg);
        }

        auto piecesJs = m_engine->newArray();
        quint32 pIdx = 0;
        for (auto *piece : waitRes.pieces) {
            if (piece)
                piecesJs.setProperty(pIdx++, pieceToJs(piece));
        }
        auto failedJs = m_engine->newArray();
        quint32 fIdx = 0;
        for (auto *piece : waitRes.failedPieces) {
            if (piece)
                failedJs.setProperty(fIdx++, pieceToJs(piece));
        }

        auto result = m_engine->newObject();
        result.setProperty(QStringLiteral("completed"), !outcome.timedOut && waitRes.completed);
        result.setProperty(QStringLiteral("timedOut"), outcome.timedOut);
        result.setProperty(QStringLiteral("pieces"), piecesJs);
        result.setProperty(QStringLiteral("failedPieces"), failedJs);
        return success(result);
    }

    QJSValue SynthModuleBridge::projectReadPieceAudio(Synth::ProjectSynthesisContext *context, const QJSValue &pieceIdValue) {
        const auto id = QUuid::fromString(pieceIdValue.toString());
        auto *piece = id.isNull() ? nullptr : context->pieceById(id);
        if (!piece)
            return failure(QStringLiteral("synth"), QStringLiteral("unknownPiece"));
        return decodeAudioFile(piece->audioFilePath(), QStringLiteral("synth"), QStringLiteral("audioUnavailable"));
    }

    QJSValue SynthModuleBridge::projectOtherSingers(Core::ProjectWindowInterface *window,
                                                    Synth::ProjectSynthesisContext *context,
                                                    const QJSValue &targetValue,
                                                    const QJSValue &planValue,
                                                    bool execute) {
        auto *doc = window->projectDocumentContext()->document();
        if (execute && (!doc || doc->transactionController()->isTransactionActive()))
            return failure(QStringLiteral("core"), QStringLiteral("transactionConflict"));

        context->synchronizeDocument();

        QList<Synth::SynthesisPiece *> targetPieces;
        const auto clipsVal = targetValue.property(QStringLiteral("clips"));
        const auto piecesVal = targetValue.property(QStringLiteral("pieces"));
        if (!clipsVal.isUndefined() && !piecesVal.isUndefined())
            return failure(QStringLiteral("type"), QStringLiteral("type"), QStringLiteral("Specify either clips or pieces, not both."));
        if (!clipsVal.isUndefined()) {
            QSet<dspx::SingingClip *> seenClips;
            QSet<Synth::SynthesisPiece *> seenPieces;
            const quint32 count = clipsVal.property(QStringLiteral("length")).toUInt();
            for (quint32 i = 0; i < count; ++i) {
                auto *clip = singingClip(clipsVal.property(i));
                if (!clip)
                    return failure(QStringLiteral("core"), QStringLiteral("invalidObject"));
                if (projectWindow(clip) != window)
                    return failure(QStringLiteral("core"), QStringLiteral("invalidData"));
                if (seenClips.contains(clip))
                    return failure(QStringLiteral("range"), QStringLiteral("range"), QStringLiteral("clips must not contain duplicates."));
                seenClips.insert(clip);
                for (auto *piece : context->piecesForClip(clip)) {
                    if (piece && !seenPieces.contains(piece)) {
                        seenPieces.insert(piece);
                        targetPieces.append(piece);
                    }
                }
            }
        } else if (!piecesVal.isUndefined()) {
            QSet<Synth::SynthesisPiece *> seenPieces;
            const quint32 count = piecesVal.property(QStringLiteral("length")).toUInt();
            for (quint32 i = 0; i < count; ++i) {
                const auto id = QUuid::fromString(piecesVal.property(i).toString());
                auto *piece = id.isNull() ? nullptr : context->pieceById(id);
                if (!piece)
                    return failure(QStringLiteral("synth"), QStringLiteral("unknownPiece"));
                if (seenPieces.contains(piece))
                    return failure(QStringLiteral("range"), QStringLiteral("range"), QStringLiteral("pieces must not contain duplicates."));
                seenPieces.insert(piece);
                targetPieces.append(piece);
            }
        } else {
            return failure(QStringLiteral("type"), QStringLiteral("type"), QStringLiteral("Target must specify clips or pieces."));
        }

        const auto toJson = [this](const QJSValue &val, QJsonValue *out) {
            return jsToJson(val, out, false);
        };

        const auto parseSourceSpec = [&](const QJSValue &spec, Synth::CrossSingerSource *out, QJSValue &err) -> bool {
            if (spec.isString()) {
                if (spec.toString() == QStringLiteral("current")) {
                    *out = Synth::CrossSingerSource::currentClip();
                    return true;
                }
                err = failure(QStringLiteral("range"), QStringLiteral("range"), QStringLiteral("Invalid source specification."));
                return false;
            }
            if (!spec.isObject() || spec.isArray()) {
                err = failure(QStringLiteral("type"), QStringLiteral("type"), QStringLiteral("Source specification must be \"current\" or a singer sources object."));
                return false;
            }
            const auto catVal = spec.property(QStringLiteral("category"));
            const auto singersVal = spec.property(QStringLiteral("singers"));
            if (!catVal.isString() || catVal.toString().isEmpty()) {
                err = failure(QStringLiteral("type"), QStringLiteral("type"), QStringLiteral("category must be a non-empty string."));
                return false;
            }
            if (!singersVal.isArray()) {
                err = failure(QStringLiteral("type"), QStringLiteral("type"), QStringLiteral("singers must be a non-empty array."));
                return false;
            }
            const quint32 count = singersVal.property(QStringLiteral("length")).toUInt();
            if (count == 0) {
                err = failure(QStringLiteral("range"), QStringLiteral("range"), QStringLiteral("singers must be non-empty."));
                return false;
            }
            DspxProject::SourcesSelection selection;
            selection.architectureId = catVal.toString();
            for (quint32 i = 0; i < count; ++i) {
                QString errCategory;
                QString errMessage;
                auto singer = parseSingerInit(selection.architectureId, singersVal.property(i), toJson, errCategory, errMessage);
                if (!singer) {
                    err = failure(errCategory, errCategory, errMessage);
                    return false;
                }
                selection.singers.append(std::move(singer));
            }
            *out = Synth::CrossSingerSource::custom(selection);
            return true;
        };

        Synth::CrossSingerResynthesisPlan plan;
        QJSValue parseError;
        const auto parseOptionalStage = [&](const QString &key, std::optional<Synth::CrossSingerSource> &dest) -> bool {
            const auto val = planValue.property(key);
            if (val.isUndefined())
                return true;
            Synth::CrossSingerSource src;
            if (!parseSourceSpec(val, &src, parseError))
                return false;
            dest = std::move(src);
            return true;
        };
        if (!parseOptionalStage(QStringLiteral("pronunciation"), plan.pronunciation)
            || !parseOptionalStage(QStringLiteral("phoneme"), plan.phoneme)
            || !parseOptionalStage(QStringLiteral("duration"), plan.duration)) {
            return parseError;
        }

        const auto paramsVal = planValue.property(QStringLiteral("parameters"));
        if (!paramsVal.isUndefined()) {
            if (!paramsVal.isArray())
                return failure(QStringLiteral("type"), QStringLiteral("type"), QStringLiteral("parameters must be an array."));
            QSet<QString> seenTargets;
            const quint32 count = paramsVal.property(QStringLiteral("length")).toUInt();
            for (quint32 i = 0; i < count; ++i) {
                const auto item = paramsVal.property(i);
                const auto targetId = item.property(QStringLiteral("targetParameterId")).toString();
                if (targetId.isEmpty())
                    return failure(QStringLiteral("type"), QStringLiteral("type"), QStringLiteral("targetParameterId must be a non-empty string."));
                if (seenTargets.contains(targetId))
                    return failure(QStringLiteral("range"), QStringLiteral("range"), QStringLiteral("parameters must not contain duplicate targetParameterId values."));
                seenTargets.insert(targetId);

                Synth::CrossSingerParameterMapping mapping;
                mapping.targetParameterId = targetId;
                if (!parseSourceSpec(item.property(QStringLiteral("source")), &mapping.source, parseError))
                    return parseError;
                const auto srcParamVal = item.property(QStringLiteral("sourceParameterId"));
                if (!srcParamVal.isUndefined())
                    mapping.sourceParameterId = srcParamVal.toString();
                plan.parameters.append(std::move(mapping));
            }
        }

        const auto readCacheVal = planValue.property(QStringLiteral("readCache"));
        if (!readCacheVal.isUndefined())
            plan.readCache = readCacheVal.toBool();
        const auto writeCacheVal = planValue.property(QStringLiteral("writeCache"));
        if (!writeCacheVal.isUndefined())
            plan.writeCache = writeCacheVal.toBool();
        const auto timeoutMs = parseTimeoutMs(planValue.property(QStringLiteral("timeoutMs")), parseError, this);
        if (!parseError.isUndefined())
            return parseError;

        if (!execute) {
            const auto preview = context->previewCrossSingerResynthesis(targetPieces, plan);
            auto result = m_engine->newObject();
            result.setProperty(QStringLiteral("ready"), preview.ready);
            result.setProperty(QStringLiteral("error"), preview.error.isEmpty() ? QJSValue(QJSValue::NullValue) : QJSValue(preview.error));
            result.setProperty(QStringLiteral("warnings"), stringListToJs(preview.warnings));
            auto piecesJs = m_engine->newArray(static_cast<uint>(preview.pieces.size()));
            for (qsizetype i = 0; i < preview.pieces.size(); ++i)
                piecesJs.setProperty(static_cast<quint32>(i), pieceToJs(preview.pieces.at(i)));
            result.setProperty(QStringLiteral("pieces"), piecesJs);
            result.setProperty(QStringLiteral("skippedPronunciationNoteCount"), preview.skippedPronunciationNoteCount);
            result.setProperty(QStringLiteral("skippedPhonemeNoteCount"), preview.skippedPhonemeNoteCount);
            result.setProperty(QStringLiteral("replacedEditedPronunciationNoteCount"), preview.replacedEditedPronunciationNoteCount);
            result.setProperty(QStringLiteral("replacedEditedPhonemeNoteCount"), preview.replacedEditedPhonemeNoteCount);
            result.setProperty(QStringLiteral("replacedEditedParameters"), stringListToJs(preview.replacedEditedParameters));
            result.setProperty(QStringLiteral("fallbackParameters"), stringListToJs(preview.fallbackParameters));
            result.setProperty(QStringLiteral("skippedParameters"), stringListToJs(preview.skippedParameters));
            result.setProperty(QStringLiteral("automaticDuration"), preview.automaticDuration);
            return success(result);
        }

        std::unique_ptr<Synth::CrossSingerResynthesisJob> job(context->startCrossSingerResynthesis(targetPieces, plan));
        if (!job)
            return failure(QStringLiteral("core"), QStringLiteral("invalidObject"));

        ProgressScope scope(this, window, tr("Resynthesizing with Other Singers"),
                            tr("A batch script is resynthesizing with other singers."), false);
        if (!scope.isActive())
            return failure(QStringLiteral("core"), QStringLiteral("transactionConflict"));

        QObject progressReceiver;
        QObject::connect(job.get(), &Synth::CrossSingerResynthesisJob::statusChanged, &progressReceiver, [&] {
            scope.setProgress(job->progress());
        });

        const auto outcome = waitWithProgress(
            scope,
            [&] { return job->isFinished(); },
            [&] { job->cancel(true); },
            [&](QObject *ctx, const std::function<void()> &wakeup) {
                QObject::connect(job.get(), &Synth::CrossSingerResynthesisJob::finished, ctx, wakeup);
            },
            timeoutMs);

        if (outcome.timedOut)
            return failure(QStringLiteral("synth"), QStringLiteral("timeout"));
        if (outcome.canceled)
            return failure(QStringLiteral("synth"), QStringLiteral("canceled"));

        using ErrorCode = Synth::CrossSingerResynthesisPreview::ErrorCode;
        switch (job->errorCode()) {
            case ErrorCode::None:
                break;
            case ErrorCode::DependencyCycle:
                return failure(QStringLiteral("synth"), QStringLiteral("dependencyCycle"), job->errorMessage());
            case ErrorCode::UnavailableSinger:
                return failure(QStringLiteral("synth"), QStringLiteral("serviceUnavailable"), job->errorMessage());
            case ErrorCode::InvalidTarget:
            case ErrorCode::NoRunnableStages:
                return failure(QStringLiteral("synth"), QStringLiteral("invalidConfiguration"), job->errorMessage());
            case ErrorCode::TransactionConflict:
                return failure(QStringLiteral("core"), QStringLiteral("transactionConflict"), job->errorMessage());
        }

        const auto jobResult = job->result();
        auto piecesJs = m_engine->newArray(static_cast<uint>(jobResult.pieces.size()));
        for (qsizetype i = 0; i < jobResult.pieces.size(); ++i) {
            const auto &p = jobResult.pieces.at(i);
            auto item = m_engine->newObject();
            item.setProperty(QStringLiteral("pieceId"), uuidToJs(p.pieceId));
            item.setProperty(QStringLiteral("clip"),
                             p.clip ? DocumentInterface::instance()->toJavaScriptValue(m_context, p.clip.data()) : QJSValue(QJSValue::NullValue));
            item.setProperty(QStringLiteral("status"), crossSingerStatusName(p.status));
            item.setProperty(QStringLiteral("appliedResults"), p.appliedResults);
            item.setProperty(QStringLiteral("errorMessage"), p.errorMessage.isEmpty() ? QJSValue(QJSValue::NullValue) : QJSValue(p.errorMessage));
            item.setProperty(QStringLiteral("errorPayload"),
                             p.errorPayload.isUndefined() || p.errorPayload.isNull()
                                 ? QJSValue(QJSValue::NullValue)
                                 : jsonToJs(p.errorPayload));
            piecesJs.setProperty(static_cast<quint32>(i), item);
        }

        auto result = m_engine->newObject();
        result.setProperty(QStringLiteral("changed"), jobResult.changed);
        result.setProperty(QStringLiteral("succeededPieceCount"), jobResult.succeededPieceCount);
        result.setProperty(QStringLiteral("failedPieceCount"), jobResult.failedPieceCount);
        result.setProperty(QStringLiteral("canceledPieceCount"), jobResult.canceledPieceCount);
        result.setProperty(QStringLiteral("pieces"), piecesJs);
        return success(result);
    }

}
