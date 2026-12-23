// SPDX-FileCopyrightText: Team OpenVPI
// SPDX-License-Identifier: LGPL-3.0-or-later

#include "SynthesisWaitOperation.h"
#include "SynthesisWaitOperation_p.h"

#include <algorithm>
#include <utility>

#include <QSet>
#include <QTimer>

#include <dspxmodelORM/SingingClip.h>

#include <coreplugin/ProjectWindowInterface.h>
#include <dspxproject/ProjectDocumentContext.h>
#include <transactional/TransactionController.h>

#include <synth/ProjectSynthesisContext.h>
#include <synth/SynthesisPiece.h>
#include <synth/SynthesisTaskManager.h>
#include <synth/internal/SynthesisAudioController.h>
#include <synth/internal/SynthesisProjectAddOn.h>
#include <synth/internal/private/SynthesisProjectAddOn_p.h>
#include <synth/internal/SynthesisProjectInput.h>

namespace Synth {

    void SynthesisWaitOperationPrivate::scheduleEvaluate() {
        Q_Q(SynthesisWaitOperation);
        if (finished || evaluateScheduled)
            return;
        evaluateScheduled = true;
        QTimer::singleShot(0, q, [this] {
            evaluateScheduled = false;
            evaluate();
        });
    }

    void SynthesisWaitOperationPrivate::finish(bool completed, bool wasCanceled,
                                               const QList<SynthesisPiece *> &pieces,
                                               const QList<SynthesisPiece *> &failed) {
        Q_Q(SynthesisWaitOperation);
        if (finished)
            return;
        finished = true;
        canceled = wasCanceled;
        result.completed = completed;
        result.canceled = wasCanceled;
        result.pieces = pieces;
        result.failedPieces = failed;
        if (completed && progress != 1.0) {
            progress = 1.0;
            Q_EMIT q->progressChanged();
        }
        Q_EMIT q->finished();
    }

    void SynthesisWaitOperationPrivate::evaluate() {
        Q_Q(SynthesisWaitOperation);
        if (finished)
            return;
        if (!controller || controller->m_closing) {
            finish(false, true, {}, {});
            return;
        }
        auto *window = controller->windowHandle() ? controller->windowHandle()->cast<Core::ProjectWindowInterface>() : nullptr;
        if (!window || window->isEffectivelyClosed()) {
            finish(false, true, {}, {});
            return;
        }
        if (controller->documentTransactionActive())
            return;

        controller->processPendingWork();
        if (controller->documentTransactionActive())
            return;
        controller->synchronizeDocument();

        QList<SynthesisPiece *> targets;
        QSet<SynthesisPiece *> seen;
        const auto appendUnique = [&](SynthesisPiece *piece) {
            if (piece && piece->singingClip() && !seen.contains(piece)) {
                seen.insert(piece);
                targets.append(piece);
            }
        };

        switch (scope) {
            case TargetScope::Project:
                for (auto *piece : controller->pieces()) {
                    auto *runtime = controller->runtimeForClip(piece->singingClip());
                    if (runtime && controller->isPieceInSynthesisRange(runtime, piece))
                        appendUnique(piece);
                }
                break;
            case TargetScope::Clips: {
                const QSet<dspx::Handle> clipSet(targetClipHandles.cbegin(), targetClipHandles.cend());
                for (auto *piece : controller->pieces()) {
                    auto *clip = piece->singingClip();
                    if (!clip || !clipSet.contains(clip->handle()))
                        continue;
                    auto *runtime = controller->runtimeForClip(clip);
                    if (runtime && controller->isPieceInSynthesisRange(runtime, piece))
                        appendUnique(piece);
                }
                break;
            }
            case TargetScope::Pieces: {
                for (auto &tracked : trackedPieces) {
                    if (tracked.piece && tracked.piece->singingClip()) {
                        tracked.position = tracked.piece->position();
                        tracked.length = tracked.piece->length();
                        auto *runtime = controller->runtimeForClip(tracked.piece->singingClip());
                        if (runtime && controller->isPieceInSynthesisRange(runtime, tracked.piece))
                            appendUnique(tracked.piece);
                        continue;
                    }
                    auto *runtime = controller->m_clips.value(tracked.clipHandle);
                    if (!runtime || !runtime->clip)
                        continue;
                    const auto overlapping = controller->synthesisPiecesIn(
                        runtime, controller->piecesInRange(runtime->clip, tracked.position, tracked.length));
                    for (auto *replacement : overlapping)
                        appendUnique(replacement);
                }
                std::sort(targets.begin(), targets.end(), [](SynthesisPiece *left, SynthesisPiece *right) {
                    const double leftStart = left->singingClip()->start() + left->position();
                    const double rightStart = right->singingClip()->start() + right->position();
                    return leftStart < rightStart;
                });
                break;
            }
        }

        const auto hasPendingWritebackAtOrBefore = [&](SynthesisPiece *piece) {
            auto *clip = piece->singingClip();
            if (!clip)
                return false;
            const auto clipHandle = clip->handle();
            for (const auto *writeback : std::as_const(controller->m_taskWritebacks)) {
                if (!writeback || writeback->discarded || writeback->clipHandle != clipHandle || writeback->type > untilStage)
                    continue;
                if (writeback->scope == Internal::SynthesisProjectAddOn::TaskWriteback::Language) {
                    if (Internal::ProjectInput::rangesOverlap(piece->position(), piece->length(),
                                                              writeback->piecePosition, writeback->pieceLength))
                        return true;
                } else if (writeback->piece == piece) {
                    return true;
                }
            }
            return false;
        };

        bool waiting = controller->m_commitPending || controller->m_documentSyncPending || !controller->m_pendingFinalizers.isEmpty();
        if (!waiting) {
            for (const auto &pending : std::as_const(controller->m_pendingTaskWritebacks)) {
                if (pending && !pending->discarded && pending->type <= untilStage) {
                    waiting = true;
                    break;
                }
            }
        }

        QSet<dspx::Handle> clipsToStart;
        QList<SynthesisPiece *> failedPieces;
        bool allSatisfied = true;
        const int stageCount = static_cast<int>(untilStage) + 1;
        double progressSum = 0.0;

        for (auto *piece : std::as_const(targets)) {
            auto *clip = piece->singingClip();
            const auto clipHandle = clip->handle();
            switch (piece->state()) {
                case SynthesisPiece::Idle:
                case SynthesisPiece::Stale:
                    if (startedClips.contains(clipHandle)) {
                        allSatisfied = false;
                    } else {
                        clipsToStart.insert(clipHandle);
                        waiting = true;
                    }
                    break;
                case SynthesisPiece::Queued:
                case SynthesisPiece::AwaitingResponse:
                case SynthesisPiece::StreamingQueued:
                case SynthesisPiece::Synthesizing: {
                    const bool pastStage = piece->currentTaskType() > untilStage && !hasPendingWritebackAtOrBefore(piece);
                    if (pastStage) {
                        progressSum += 1.0;
                    } else {
                        waiting = true;
                        const int currentStage = std::min(static_cast<int>(piece->currentTaskType()), stageCount - 1);
                        progressSum += (static_cast<double>(currentStage) + std::clamp(piece->progress(), 0.0, 1.0)) / stageCount;
                    }
                    break;
                }
                case SynthesisPiece::Ready:
                    if (untilStage < SynthesisTaskType::Audio) {
                        progressSum += 1.0;
                    } else if (!controller->m_audioController->hasBinding(piece)
                               || piece->audioFilePath().isEmpty()
                               || controller->m_audioController->isCanceled(piece)) {
                        allSatisfied = false;
                        failedPieces.append(piece);
                        progressSum += 1.0;
                    } else if (!controller->m_audioController->isLoaded(piece)) {
                        waiting = true;
                        progressSum += (static_cast<double>(stageCount - 1) + 0.99) / stageCount;
                    } else {
                        progressSum += 1.0;
                    }
                    break;
                case SynthesisPiece::Failed:
                    allSatisfied = false;
                    failedPieces.append(piece);
                    progressSum += 1.0;
                    break;
            }
        }

        const double nextProgress = targets.isEmpty() ? 1.0 : std::clamp(progressSum / static_cast<double>(targets.size()), 0.0, 1.0);
        if (progress != nextProgress) {
            progress = nextProgress;
            Q_EMIT q->progressChanged();
        }

        if (!clipsToStart.isEmpty() && controller->m_transactionController
            && !controller->m_transactionController->hasReadLocks() && !controller->documentTransactionActive()) {
            for (const auto clipHandle : std::as_const(clipsToStart)) {
                startedClips.insert(clipHandle);
                auto *runtime = controller->m_clips.value(clipHandle);
                if (runtime && runtime->clip)
                    controller->resynthesizeClip(runtime->clip, SynthesisTaskType::Pronunciation, {});
            }
            scheduleEvaluate();
            return;
        }

        if (!waiting && clipsToStart.isEmpty()) {
            finish(allSatisfied && failedPieces.isEmpty(), false, targets, failedPieces);
        }
    }

    SynthesisWaitOperation::SynthesisWaitOperation(Internal::SynthesisProjectAddOn *controller,
                                                   const SynthesisWaitRequest &request,
                                                   QObject *parent)
        : QObject(parent), d_ptr(new SynthesisWaitOperationPrivate(this)) {
        Q_D(SynthesisWaitOperation);
        d->controller = controller;
        d->untilStage = request.untilStage;
        if (!request.pieces.isEmpty()) {
            d->scope = SynthesisWaitOperationPrivate::TargetScope::Pieces;
            for (auto *piece : request.pieces) {
                if (!piece || !piece->singingClip())
                    continue;
                d->trackedPieces.append({piece, piece->singingClip()->handle(), piece->position(), piece->length()});
            }
        } else if (!request.clips.isEmpty()) {
            d->scope = SynthesisWaitOperationPrivate::TargetScope::Clips;
            for (auto *clip : request.clips) {
                if (clip)
                    d->targetClipHandles.append(clip->handle());
            }
        } else {
            d->scope = SynthesisWaitOperationPrivate::TargetScope::Project;
        }

        if (controller) {
            connect(controller, &QObject::destroyed, this, &SynthesisWaitOperation::cancel);
            if (auto *context = controller->m_context) {
                connect(context, &ProjectSynthesisContext::pieceChanged, this, [d] { d->scheduleEvaluate(); });
                connect(context, &ProjectSynthesisContext::piecesChanged, this, [d] { d->scheduleEvaluate(); });
            }
            if (auto *taskManager = controller->m_taskManager) {
                connect(taskManager, &SynthesisTaskManager::taskChanged, this, [d] { d->scheduleEvaluate(); });
            }
            if (auto *tx = controller->m_transactionController.data()) {
                connect(tx, &Core::TransactionController::accessStateChanged, this, [d] { d->scheduleEvaluate(); });
            }
            if (auto *window = controller->windowHandle() ? controller->windowHandle()->cast<Core::ProjectWindowInterface>() : nullptr) {
                connect(window, &Core::ProjectWindowInterface::managedCloseRequested, this, &SynthesisWaitOperation::cancel);
                connect(window, &Core::ProjectWindowInterface::loadingStateChanged, this, [this](Core::ExecutiveInterface::State state) {
                    if (state >= Core::ExecutiveInterface::Exiting)
                        cancel();
                });
                if (auto *docContext = window->projectDocumentContext()) {
                    connect(docContext, &DspxProject::ProjectDocumentContext::aboutToReload, this, &SynthesisWaitOperation::cancel);
                }
            }
        }

        d->scheduleEvaluate();
    }

    SynthesisWaitOperation::~SynthesisWaitOperation() = default;

    bool SynthesisWaitOperation::isFinished() const {
        Q_D(const SynthesisWaitOperation);
        return d->finished;
    }

    bool SynthesisWaitOperation::isCanceled() const {
        Q_D(const SynthesisWaitOperation);
        return d->canceled;
    }

    double SynthesisWaitOperation::progress() const {
        Q_D(const SynthesisWaitOperation);
        return d->progress;
    }

    SynthesisWaitResult SynthesisWaitOperation::result() const {
        Q_D(const SynthesisWaitOperation);
        return d->result;
    }

    void SynthesisWaitOperation::cancel() {
        Q_D(SynthesisWaitOperation);
        QList<SynthesisPiece *> targets;
        QList<SynthesisPiece *> failed;
        if (d->controller && !d->controller->m_closing) {
            QSet<SynthesisPiece *> seen;
            const auto appendUnique = [&](SynthesisPiece *piece) {
                if (piece && piece->singingClip() && !seen.contains(piece)) {
                    seen.insert(piece);
                    targets.append(piece);
                    if (piece->state() == SynthesisPiece::Failed)
                        failed.append(piece);
                }
            };
            switch (d->scope) {
                case SynthesisWaitOperationPrivate::TargetScope::Project:
                    for (auto *piece : d->controller->pieces()) {
                        auto *runtime = d->controller->runtimeForClip(piece->singingClip());
                        if (runtime && d->controller->isPieceInSynthesisRange(runtime, piece))
                            appendUnique(piece);
                    }
                    break;
                case SynthesisWaitOperationPrivate::TargetScope::Clips: {
                    const QSet<dspx::Handle> clipSet(d->targetClipHandles.cbegin(), d->targetClipHandles.cend());
                    for (auto *piece : d->controller->pieces()) {
                        auto *clip = piece->singingClip();
                        if (!clip || !clipSet.contains(clip->handle()))
                            continue;
                        auto *runtime = d->controller->runtimeForClip(clip);
                        if (runtime && d->controller->isPieceInSynthesisRange(runtime, piece))
                            appendUnique(piece);
                    }
                    break;
                }
                case SynthesisWaitOperationPrivate::TargetScope::Pieces: {
                    for (const auto &tracked : std::as_const(d->trackedPieces)) {
                        if (tracked.piece && tracked.piece->singingClip()) {
                            auto *runtime = d->controller->runtimeForClip(tracked.piece->singingClip());
                            if (runtime && d->controller->isPieceInSynthesisRange(runtime, tracked.piece))
                                appendUnique(tracked.piece);
                            continue;
                        }
                        auto *runtime = d->controller->m_clips.value(tracked.clipHandle);
                        if (!runtime || !runtime->clip)
                            continue;
                        const auto overlapping = d->controller->synthesisPiecesIn(
                            runtime, d->controller->piecesInRange(runtime->clip, tracked.position, tracked.length));
                        for (auto *replacement : overlapping)
                            appendUnique(replacement);
                    }
                    std::sort(targets.begin(), targets.end(), [](SynthesisPiece *left, SynthesisPiece *right) {
                        const double leftStart = left->singingClip()->start() + left->position();
                        const double rightStart = right->singingClip()->start() + right->position();
                        return leftStart < rightStart;
                    });
                    failed.clear();
                    for (auto *piece : std::as_const(targets)) {
                        if (piece->state() == SynthesisPiece::Failed)
                            failed.append(piece);
                    }
                    break;
                }
            }
        }
        d->finish(false, true, targets, failed);
    }

}

#include "moc_SynthesisWaitOperation.cpp"
