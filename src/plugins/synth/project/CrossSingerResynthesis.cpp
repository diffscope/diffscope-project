// SPDX-FileCopyrightText: Team OpenVPI
// SPDX-License-Identifier: LGPL-3.0-or-later

#include "CrossSingerResynthesis.h"
#include "CrossSingerResynthesis_p.h"

#include <algorithm>
#include <cmath>
#include <limits>
#include <ranges>
#include <utility>

#include <QCoreApplication>
#include <QLocale>
#include <QLoggingCategory>
#include <QScopedValueRollback>
#include <QSet>
#include <QTimer>

#include <opendspx/singingclip.h>

#include <dspxmodelORM/Model.h>
#include <dspxmodelORM/Note.h>
#include <dspxmodelORM/NoteSequence.h>
#include <dspxmodelORM/Parameter.h>
#include <dspxmodelORM/ParameterMap.h>
#include <dspxmodelORM/Phoneme.h>
#include <dspxmodelORM/PhonemeSequence.h>
#include <dspxmodelORM/SingingClip.h>
#include <dspxmodelORM/Sources.h>

#include <coreplugin/ProjectWindowInterface.h>
#include <coreplugin/SourcesPickerModel.h>
#include <dspxproject/ProjectDocumentContext.h>
#include <dspxproject/SingerComparison.h>

#include <synth/SynthInterface.h>
#include <synth/SynthesisPiece.h>
#include <synth/SynthesisTask.h>
#include <synth/SynthesisTaskManager.h>
#include <synth/internal/SynthesisDocumentWriter.h>
#include <synth/internal/SynthesisProjectAddOn.h>
#include <synth/internal/SynthesisProjectInput.h>

namespace Synth {

    Q_STATIC_LOGGING_CATEGORY(lcCrossSingerResynthesis, "diffscope.synth.crosssinger")

    namespace {

        bool sameSelection(const DspxProject::SourcesSelection &a, const DspxProject::SourcesSelection &b) {
            return a.architectureId == b.architectureId
                && std::ranges::equal(a.singers, b.singers, DspxProject::singerDefinitionEquals);
        }

        QString parameterName(const SynthesisPipeline &pipeline, const QString &id) {
            if (id == QStringLiteral("pitch"))
                return QCoreApplication::translate("Synth::Internal::OtherSingersScenario", "Pitch");
            const auto name = pipeline.architecture.parameter(id).value(QStringLiteral("name")).toString();
            return name.isEmpty()
                ? QCoreApplication::translate("Synth::Internal::OtherSingersScenario", "Unnamed parameter")
                : name;
        }

        QList<SynthesisPhoneme> readPhonemes(dspx::PhonemeSequence *sequence) {
            QList<SynthesisPhoneme> result;
            for (auto *item : sequence->asRange())
                result.append({item->token(), item->onset(), item->language(), item->start() / 1000.0});
            return result;
        }

        bool ensureParameters(dspx::SingingClip *clip, const QMap<QString, SynthesisParameter> &parameters) {
            for (const auto &id : parameters.keys()) {
                if (!clip->parameters()->containsKey(id) && !clip->parameters()->insertItem(id, clip->model()->createParameter()))
                    return false;
            }
            return true;
        }

        std::optional<SynthesisContext> buildSelectionContext(const DspxProject::SourcesSelection &selection) {
            if (selection.architectureId.isEmpty() || selection.singers.isEmpty())
                return std::nullopt;
            CrossSingerResynthesisJobPrivate::Draft draft;
            selection.applyTo(draft.clip);
            return Internal::ProjectInput::buildSynthesisContext(draft.clip);
        }

    }

    bool CrossSingerSource::operator==(const CrossSingerSource &other) const {
        if (mode != other.mode)
            return false;
        return mode == CurrentClip || sameSelection(selection, other.selection);
    }

    namespace Internal {

        CrossSingerResynthesisPreview compileCrossSingerPlans(SynthesisProjectAddOn *controller,
                                                              const QList<SynthesisPiece *> &pieces,
                                                              const CrossSingerResynthesisPlan &plan,
                                                              QList<CrossSingerCompiledClipPlan> *compiledPlans) {
            using namespace ProjectInput;

            CrossSingerResynthesisPreview preview;
            if (!controller) {
                preview.errorCode = CrossSingerResynthesisPreview::ErrorCode::InvalidTarget;
                preview.error = QCoreApplication::translate("Synth::Internal::OtherSingersScenario", "The synthesis context is unavailable.");
                return preview;
            }

            QList<SynthesisPiece *> validPieces;
            QSet<SynthesisPiece *> seen;
            for (auto *piece : pieces) {
                if (!piece || !piece->singingClip() || seen.contains(piece))
                    continue;
                auto *runtime = controller->runtimeForPiece(piece);
                if (!runtime || !controller->isPieceInSynthesisRange(runtime, piece))
                    continue;
                seen.insert(piece);
                validPieces.append(piece);
            }
            preview.pieces = validPieces;
            if (validPieces.isEmpty()) {
                preview.errorCode = CrossSingerResynthesisPreview::ErrorCode::InvalidTarget;
                preview.error = QCoreApplication::translate("Synth::Internal::OtherSingersScenario", "No in-range synthesis pieces were selected.");
                return preview;
            }

            const auto *synth = SynthInterface::instance();
            const auto managed = synth ? synth->managedSingerIds() : QMap<QString, QStringList>{};

            QList<CrossSingerCompiledClipPlan> plans;
            for (auto *piece : std::as_const(validPieces)) {
                auto *clip = piece->singingClip();
                if (plans.isEmpty() || plans.last().clip != clip) {
                    auto &clipPlan = plans.emplaceBack();
                    clipPlan.clip = clip;
                    Core::SourcesPickerModel model;
                    model.fromSources(clip->sources());
                    CrossSingerCompiledSource currentSource;
                    currentSource.selection = model.sourcesSelection();
                    currentSource.context = buildSynthesisContext(clip).value_or(SynthesisContext{});
                    currentSource.pipeline = pipelineFor(currentSource.context);
                    clipPlan.sources.append(std::move(currentSource));
                }
                plans.last().pieces.append(piece);
            }

            QSet<dspx::Note *> editedPronunciations;
            QSet<dspx::Note *> editedPhonemes;
            QSet<QString> editedParameterIds;
            QSet<QString> editedParameterLabels;
            QSet<QString> fallbackParameterIds;
            QSet<QString> fallbackParameterLabels;
            QSet<QString> skippedParameterIds;
            QSet<QString> skippedParameterLabels;
            bool runnable = false;

            const auto setBlockingError = [&](CrossSingerResynthesisPreview::ErrorCode code, const QString &message) {
                if (preview.errorCode == CrossSingerResynthesisPreview::ErrorCode::None) {
                    preview.errorCode = code;
                    preview.error = message;
                }
            };

            for (auto &clipPlan : plans) {
                auto *clip = clipPlan.clip.data();
                const auto current = clipPlan.sources.first();
                const auto &pipeline = current.pipeline;

                const auto resolveSourceIndex = [&](const CrossSingerSource &spec) -> int {
                    if (spec.isCurrentClip() || sameSelection(current.selection, spec.selection))
                        return 0;
                    for (int i = 1; i < clipPlan.sources.size(); ++i) {
                        if (sameSelection(clipPlan.sources.at(i).selection, spec.selection))
                            return i;
                    }
                    CrossSingerCompiledSource custom;
                    custom.selection = spec.selection;
                    const auto ctx = buildSelectionContext(spec.selection);
                    if (ctx) {
                        custom.context = *ctx;
                        custom.pipeline = pipelineFor(custom.context);
                    }
                    clipPlan.sources.append(std::move(custom));
                    return static_cast<int>(clipPlan.sources.size() - 1);
                };

                const auto checkSource = [&](int index) -> int {
                    const auto &source = clipPlan.sources.at(index);
                    const auto ids = managed.value(source.context.architectureId);
                    if (!source.pipeline.isValid()
                        || !std::ranges::all_of(source.context.singers, [&](const auto &singer) { return ids.contains(singer.id); })) {
                        setBlockingError(CrossSingerResynthesisPreview::ErrorCode::UnavailableSinger,
                                         QCoreApplication::translate("Synth::Internal::OtherSingersScenario", "A singer for \"%1\" is unavailable.").arg(clip->name()));
                    }
                    return sameSelection(current.selection, source.selection) ? 0 : index;
                };

                checkSource(0);
                const std::array<const std::optional<CrossSingerSource> *, 3> stageSpecs{
                    &plan.pronunciation, &plan.phoneme, &plan.duration};
                for (int i = 0; i < 3; ++i) {
                    if (stageSpecs[i]->has_value()) {
                        clipPlan.stages[i] = checkSource(resolveSourceIndex(**stageSpecs[i]));
                    } else {
                        clipPlan.stages[i] = -1;
                    }
                }

                const bool durationUnavailable = clipPlan.stages[2] >= 0
                    && executableStage(clipPlan.sources.at(clipPlan.stages[2]).pipeline, SynthesisTaskType::Duration) != SynthesisTaskType::Duration;
                if (durationUnavailable)
                    clipPlan.stages[2] = -1;

                bool predictsPhonemes = false;
                for (const auto &piecePtr : std::as_const(clipPlan.pieces)) {
                    auto *piece = piecePtr.data();
                    if (clipPlan.stages[2] >= 0) {
                        for (auto *note : clip->notes()->asRange()) {
                            if (note->position() < piece->position() || note->position() >= piece->position() + piece->length())
                                continue;
                            if (note->editedPhonemes()->size() && note->lyric() != QStringLiteral("-"))
                                editedPhonemes.insert(note);
                        }
                    }
                    for (int i = 0; i < 2; ++i) {
                        const int sourceIndex = clipPlan.stages[i];
                        if (sourceIndex < 0)
                            continue;
                        const auto built = buildLanguageRequest(clip, piece->position(), piece->length(),
                                                                static_cast<SynthesisTaskType>(i),
                                                                clipPlan.sources.at(sourceIndex).context, true);
                        if (i == 0)
                            preview.skippedPronunciationNoteCount += built.skipped;
                        else
                            preview.skippedPhonemeNoteCount += built.skipped;
                        runnable |= !built.noteHandles.isEmpty();
                        predictsPhonemes |= (i == 1 && !built.noteHandles.isEmpty());
                        for (auto handle : built.noteHandles) {
                            auto *note = clip->model()->find<dspx::Note>(handle);
                            if (i == 0 && !note->editedPronunciation().isEmpty())
                                editedPronunciations.insert(note);
                            if (i == 1 && note->editedPhonemes()->size())
                                editedPhonemes.insert(note);
                        }
                    }
                }
                runnable |= clipPlan.stages[2] >= 0;

                if (predictsPhonemes && clipPlan.stages[2] < 0) {
                    clipPlan.automaticDuration = nextStage(pipeline, SynthesisTaskType::Phoneme) == SynthesisTaskType::Duration;
                    preview.automaticDuration |= clipPlan.automaticDuration;
                    if (!clipPlan.automaticDuration)
                        preview.warnings.append(QCoreApplication::translate("Synth::Internal::OtherSingersScenario", "Duration prediction is unavailable. New phonemes will have no timing."));
                    else if (durationUnavailable)
                        preview.warnings.append(QCoreApplication::translate("Synth::Internal::OtherSingersScenario", "The selected singer cannot predict duration. The clip's singer will predict timing for the new phonemes."));
                } else if (durationUnavailable) {
                    preview.warnings.append(QCoreApplication::translate("Synth::Internal::OtherSingersScenario", "Duration will be skipped because the singer cannot predict it."));
                }

                QMap<QString, CrossSingerParameterMapping> mappingsByTarget;
                for (const auto &mapping : plan.parameters) {
                    if (!mapping.architectureId.isEmpty() && mapping.architectureId != pipeline.architecture.id())
                        continue;
                    if (!mapping.groupId.isEmpty() && mapping.groupId != pipeline.group.id)
                        continue;
                    mappingsByTarget.insert(mapping.targetParameterId, mapping);
                }
                if (mappingsByTarget.isEmpty())
                    continue;

                QMap<QString, QPair<int, QString>> pending;
                QSet<QString> unavailableIds;
                QSet<QString> unavailableLabels;
                const auto supported = pipeline.supportedParameters();
                const QSet<QString> supportedSet(supported.cbegin(), supported.cend());

                for (auto it = mappingsByTarget.cbegin(); it != mappingsByTarget.cend(); ++it) {
                    if (!supportedSet.contains(it.key())) {
                        skippedParameterIds.insert(it.key());
                        skippedParameterLabels.insert(parameterName(pipeline, it.key()));
                    }
                }

                for (const auto &id : supported) {
                    const bool indirect = pipeline.isParameterPredictable(id);
                    const auto mappingIt = mappingsByTarget.constFind(id);
                    const bool checked = mappingIt != mappingsByTarget.cend();
                    const int selected = checked ? resolveSourceIndex(mappingIt->source) : 0;
                    const auto &sourcePipeline = clipPlan.sources.at(selected).pipeline;
                    const QString inputParam = checked && !mappingIt->sourceParameterId.isEmpty() ? mappingIt->sourceParameterId : id;
                    const QString label = parameterName(pipeline, id);
                    if (checked && sourcePipeline.isParameterPredictable(inputParam)) {
                        pending.insert(id, {checkSource(selected), inputParam});
                        clipPlan.editedParameters.insert(id);
                        for (const auto &piecePtr : std::as_const(clipPlan.pieces)) {
                            if (DocumentWriter::hasParameterEdits(clip, piecePtr.data(), id)) {
                                editedParameterIds.insert(id);
                                editedParameterLabels.insert(label);
                            }
                        }
                    } else if (indirect) {
                        pending.insert(id, {0, id});
                        if (checked) {
                            checkSource(selected);
                            unavailableIds.insert(id);
                            unavailableLabels.insert(label);
                        }
                    } else if (checked) {
                        checkSource(selected);
                        skippedParameterIds.insert(id);
                        skippedParameterLabels.insert(label);
                    }
                }

                if (clipPlan.editedParameters.isEmpty()) {
                    skippedParameterIds.unite(unavailableIds);
                    skippedParameterLabels.unite(unavailableLabels);
                    continue;
                }
                fallbackParameterIds.unite(unavailableIds);
                fallbackParameterLabels.unite(unavailableLabels);

                while (!pending.isEmpty()) {
                    CrossSingerCompiledBatch batch;
                    for (auto it = pending.cbegin(); it != pending.cend(); ++it) {
                        const auto &[source, inputParam] = it.value();
                        if (!batch.parameters.isEmpty() && source != batch.source)
                            continue;
                        const auto dependencies = clipPlan.sources.at(source).pipeline.group.parameterPipeline.value(inputParam).dependsOn;
                        if (std::ranges::any_of(dependencies, [&](const QString &dep) {
                                return dep != it.key() && pending.contains(dep);
                            }))
                            continue;
                        batch.source = source;
                        batch.parameters.insert(it.key(), inputParam);
                    }
                    if (batch.parameters.isEmpty()) {
                        QStringList names;
                        for (const auto &id : pending.keys())
                            names.append(parameterName(pipeline, id));
                        setBlockingError(CrossSingerResynthesisPreview::ErrorCode::DependencyCycle,
                                         QCoreApplication::translate("Synth::Internal::OtherSingersScenario", "The mappings for %1 form a dependency cycle.")
                                             .arg(QLocale().createSeparatedList(names)));
                        break;
                    }
                    for (const auto &target : batch.parameters.keys())
                        pending.remove(target);
                    clipPlan.batches.append(std::move(batch));
                }
                runnable |= !clipPlan.batches.isEmpty();
            }

            preview.replacedEditedPronunciationNoteCount = static_cast<int>(editedPronunciations.size());
            preview.replacedEditedPhonemeNoteCount = static_cast<int>(editedPhonemes.size());

            auto sortedList = [](const QSet<QString> &items) {
                QStringList list = items.values();
                list.sort();
                return list;
            };
            preview.replacedEditedParameters = sortedList(editedParameterIds);
            preview.fallbackParameters = sortedList(fallbackParameterIds);
            preview.skippedParameters = sortedList(skippedParameterIds);

            if (preview.skippedPronunciationNoteCount > 0)
                preview.warnings.append(QCoreApplication::translate("Synth::Internal::OtherSingersScenario", "Pronunciation prediction is unavailable for %Ln note(s) and will be skipped.", nullptr, preview.skippedPronunciationNoteCount));
            if (preview.skippedPhonemeNoteCount > 0)
                preview.warnings.append(QCoreApplication::translate("Synth::Internal::OtherSingersScenario", "Phoneme prediction is unavailable for %Ln note(s) and will be skipped.", nullptr, preview.skippedPhonemeNoteCount));
            if (preview.replacedEditedPronunciationNoteCount > 0)
                preview.warnings.append(QCoreApplication::translate("Synth::Internal::OtherSingersScenario", "Edited pronunciation will be replaced on %Ln note(s).", nullptr, preview.replacedEditedPronunciationNoteCount));
            if (preview.replacedEditedPhonemeNoteCount > 0)
                preview.warnings.append(QCoreApplication::translate("Synth::Internal::OtherSingersScenario", "Edited phonemes or timing will be replaced on %Ln note(s).", nullptr, preview.replacedEditedPhonemeNoteCount));
            if (!fallbackParameterLabels.isEmpty())
                preview.warnings.append(QCoreApplication::translate("Synth::Internal::OtherSingersScenario", "The selected singer cannot predict %1. The clip's singer will predict these parameters.")
                                            .arg(QLocale().createSeparatedList(sortedList(fallbackParameterLabels))));
            if (!skippedParameterLabels.isEmpty())
                preview.warnings.append(QCoreApplication::translate("Synth::Internal::OtherSingersScenario", "The selected singer cannot predict %1. These parameters will be skipped.")
                                            .arg(QLocale().createSeparatedList(sortedList(skippedParameterLabels))));
            if (!editedParameterLabels.isEmpty())
                preview.warnings.append(QCoreApplication::translate("Synth::Internal::OtherSingersScenario", "Edits to %1 will be replaced.")
                                            .arg(QLocale().createSeparatedList(sortedList(editedParameterLabels))));
            preview.warnings.removeDuplicates();

            if (!runnable && preview.errorCode == CrossSingerResynthesisPreview::ErrorCode::None) {
                preview.errorCode = CrossSingerResynthesisPreview::ErrorCode::NoRunnableStages;
                preview.error = QCoreApplication::translate("Synth::Internal::OtherSingersScenario", "No runnable synthesis stages were selected.");
            }
            preview.ready = runnable && preview.errorCode == CrossSingerResynthesisPreview::ErrorCode::None;
            if (compiledPlans)
                *compiledPlans = std::move(plans);
            return preview;
        }

    }

    CrossSingerResynthesisJobPrivate::Draft::Draft() {
        clip = model.createSingingClip();
    }

    CrossSingerResynthesisJobPrivate::Draft::~Draft() {
        document.transactionController()->abortTransaction(transaction);
    }

    CrossSingerResynthesisJobPrivate::~CrossSingerResynthesisJobPrivate() {
        if (activeTask && !activeTask->isFinished() && controller && controller->m_taskManager) {
            controller->m_taskManager->cancel(activeTask);
        }
        taskConsumer.reset();
        activeDraft.reset();
    }

    void CrossSingerResynthesisJobPrivate::finishWithError(CrossSingerResynthesisPreview::ErrorCode code, const QString &message) {
        Q_Q(CrossSingerResynthesisJob);
        if (finished)
            return;
        readLock.release();
        activeDraft.reset();
        taskConsumer.reset();
        running = false;
        finished = true;
        errorCode = code;
        errorMessage = message;
        Q_EMIT q->statusChanged();
        Q_EMIT q->finished();
    }

    void CrossSingerResynthesisJobPrivate::invalidate() {
        invalidated = true;
        cancel();
    }

    void CrossSingerResynthesisJobPrivate::cancel(bool discardPartialResults) {
        Q_Q(CrossSingerResynthesisJob);
        if (finished)
            return;
        canceled = true;
        if (discardPartialResults)
            discardOnCancel = true;
        if (activeTask && !activeTask->isFinished() && controller && controller->m_taskManager) {
            controller->m_taskManager->cancel(activeTask);
        } else {
            finishPredictionPhase();
        }
        Q_UNUSED(q);
    }

    void CrossSingerResynthesisJobPrivate::start() {
        Q_Q(CrossSingerResynthesisJob);
        if (finished || canceled)
            return;
        if (!controller || controller->m_closing) {
            finishWithError(CrossSingerResynthesisPreview::ErrorCode::InvalidTarget,
                            CrossSingerResynthesisJob::tr("The synthesis context is unavailable."));
            return;
        }
        window = controller->windowHandle() ? controller->windowHandle()->cast<Core::ProjectWindowInterface>() : nullptr;
        if (!window || window->isEffectivelyClosed()) {
            finishWithError(CrossSingerResynthesisPreview::ErrorCode::InvalidTarget,
                            CrossSingerResynthesisJob::tr("The project window is unavailable."));
            return;
        }

        controller->processPendingWork();
        auto *tx = controller->m_transactionController.data();
        if (!tx || !tx->canBeginTransaction() || controller->m_commitPending || !readLock.acquire(tx)) {
            finishWithError(CrossSingerResynthesisPreview::ErrorCode::TransactionConflict,
                            CrossSingerResynthesisJob::tr("A document transaction or read lock is currently active."));
            return;
        }

        QList<SynthesisPiece *> livePieces;
        for (const auto &ptr : std::as_const(requestedPieces)) {
            if (ptr)
                livePieces.append(ptr.data());
        }
        const auto preview = Internal::compileCrossSingerPlans(controller, livePieces, plan, &compiledPlans);
        if (!preview.ready) {
            finishWithError(preview.errorCode, preview.error);
            return;
        }

        totalPieceCount = 0;
        for (const auto &clipPlan : std::as_const(compiledPlans)) {
            totalPieceCount += clipPlan.pieces.size();
            for (const auto &piecePtr : clipPlan.pieces) {
                QObject::connect(piecePtr.data(), &QObject::destroyed, q, [this] { invalidate(); });
                QObject::connect(piecePtr.data(), &SynthesisPiece::rangeChanged, q, [this] { invalidate(); });
            }
        }
        QObject::connect(controller, &QObject::destroyed, q, [this] { invalidate(); });
        QObject::connect(window, &Core::ProjectWindowInterface::managedCloseRequested, q, [this] { invalidate(); });

        clipIndex = 0;
        pieceIndex = 0;
        completedPieceCount = 0;
        beginNextClip();
    }

    void CrossSingerResynthesisJobPrivate::beginNextClip() {
        if (finished)
            return;
        if (canceled || invalidated || clipIndex >= compiledPlans.size()) {
            finishPredictionPhase();
            return;
        }
        const auto &clipPlan = compiledPlans.at(clipIndex);
        if (!clipPlan.clip) {
            invalidate();
            return;
        }
        activeDraft = std::make_unique<Draft>();
        activeDraft->model.setGlobalCentShift(clipPlan.clip->model()->globalCentShift());
        activeDraft->clip->fromOpenDSPX(clipPlan.clip->toOpenDSPX());
        auto *targetNote = clipPlan.clip->notes()->firstItem();
        for (auto *note : activeDraft->clip->notes()->asRange()) {
            activeDraft->noteTargets.insert(note, targetNote);
            targetNote = targetNote->nextItem();
        }
        activeDraft->sourceNodes.insert(0, activeDraft->clip->sources());
        pieceIndex = 0;
        beginNextPiece();
    }

    dspx::Sources *CrossSingerResynthesisJobPrivate::selectDraftSource(int sourceIndex) {
        const auto &clipPlan = compiledPlans.at(clipIndex);
        if (!activeDraft->sourceNodes.contains(sourceIndex)) {
            auto *copy = activeDraft->model.createSources();
            copy->fromOpenDSPX(clipPlan.clip->sources()->toOpenDSPX());
            activeDraft->clip->setSources(copy);
            clipPlan.sources.at(sourceIndex).selection.applyTo(activeDraft->clip);
            activeDraft->sourceNodes.insert(sourceIndex, copy);
        }
        auto *node = activeDraft->sourceNodes.value(sourceIndex);
        activeDraft->clip->setSources(node);
        return node;
    }

    void CrossSingerResynthesisJobPrivate::beginNextPiece() {
        if (finished)
            return;
        if (canceled || invalidated) {
            finishPredictionPhase();
            return;
        }
        const auto &clipPlan = compiledPlans.at(clipIndex);
        if (pieceIndex >= clipPlan.pieces.size()) {
            activeDraft.reset();
            ++clipIndex;
            beginNextClip();
            return;
        }
        auto *piece = clipPlan.pieces.at(pieceIndex).data();
        if (!piece || !piece->singingClip()) {
            invalidate();
            return;
        }
        auto &prediction = predictions.emplaceBack();
        prediction.piece = piece;
        prediction.pieceId = piece->id();
        prediction.clip = piece->singingClip();
        pendingPhonemes.clear();
        pieceStep = PieceStep::Pronunciation;
        batchIndex = 0;
        currentPieceStepIndex = 0;
        currentPieceStepTotal = (clipPlan.stages[0] >= 0 ? 1 : 0)
            + (clipPlan.stages[1] >= 0 ? 1 : 0)
            + ((clipPlan.stages[2] >= 0 || clipPlan.automaticDuration) ? 1 : 0)
            + clipPlan.batches.size();
        if (currentPieceStepTotal <= 0)
            currentPieceStepTotal = 1;
        advancePieceStep();
    }

    void CrossSingerResynthesisJobPrivate::updateStatus(SynthesisTaskType type) {
        Q_Q(CrossSingerResynthesisJob);
        auto &prediction = predictions.last();
        const bool hasPendingPhonemes = std::ranges::any_of(pendingPhonemes, [](const auto &list) { return !list.isEmpty(); });
        prediction.resumeFrom = (type == SynthesisTaskType::Duration && hasPendingPhonemes) ? SynthesisTaskType::Phoneme : type;

        static const char *stageKeys[] = {
            QT_TRANSLATE_NOOP("Synth::Internal::OtherSingersScenario", "Pronunciation"),
            QT_TRANSLATE_NOOP("Synth::Internal::OtherSingersScenario", "Phonemes"),
            QT_TRANSLATE_NOOP("Synth::Internal::OtherSingersScenario", "Duration"),
            QT_TRANSLATE_NOOP("Synth::Internal::OtherSingersScenario", "Parameters"),
        };
        const int idx = std::clamp(static_cast<int>(type), 0, 3);
        const QString stageName = QCoreApplication::translate("Synth::Internal::OtherSingersScenario", stageKeys[idx]);
        statusText = totalPieceCount > 1
            ? QCoreApplication::translate("Synth::Internal::OtherSingersScenario", "%1 (piece %L2 of %L3)")
                  .arg(stageName).arg(predictions.size()).arg(totalPieceCount)
            : stageName;
        updateOverallProgress(0.0);
        Q_EMIT q->statusChanged();
    }

    void CrossSingerResynthesisJobPrivate::updateOverallProgress(double stageProgress) {
        if (totalPieceCount <= 0)
            return;
        const double pieceFraction = (static_cast<double>(currentPieceStepIndex) + std::clamp(stageProgress, 0.0, 1.0))
            / static_cast<double>(std::max<qsizetype>(1, currentPieceStepTotal));
        progress = std::clamp((static_cast<double>(completedPieceCount) + pieceFraction) / static_cast<double>(totalPieceCount), 0.0, 1.0);
    }

    void CrossSingerResynthesisJobPrivate::failCurrentPiece(const QString &message, const QJsonValue &payload, const QString &diagnosticPath) {
        auto &prediction = predictions.last();
        if (!canceled) {
            prediction.error = QCoreApplication::translate("Synth::Internal::OtherSingersScenario", "%1\n%2")
                                   .arg(statusText, message.isEmpty() ? QCoreApplication::translate("Synth::Internal::OtherSingersScenario", "Prediction failed.") : message);
            prediction.errorPayload = payload;
            prediction.diagnosticFilePath = diagnosticPath;
        } else {
            prediction.canceled = true;
        }
        ++completedPieceCount;
        ++pieceIndex;
        beginNextPiece();
    }

    void CrossSingerResynthesisJobPrivate::startTask(
        const SynthesisTaskRequest &request,
        std::function<void(bool, const SynthesisTaskResult &, const QString &, const QJsonValue &, const QString &)> handler) {
        Q_Q(CrossSingerResynthesisJob);
        if (!controller || canceled || invalidated) {
            handler(false, {}, {}, QJsonValue::Undefined, {});
            return;
        }
        const auto *synth = SynthInterface::instance();
        const bool supported = synth && std::ranges::any_of(synth->serviceInstances(), [&](const auto &config) {
            const auto details = synth->serviceInstanceDetails(config.id());
            return config.isEnabled() && details.healthStatus() == ServiceInstanceDetails::Healthy
                && details.metadata().resolvePipeline(request.context, config.id()).has_value();
        });
        if (!supported) {
            handler(false, {}, QCoreApplication::translate("Synth::Internal::OtherSingersScenario", "No available synthesis service supports the selected singer."), QJsonValue::Undefined, {});
            return;
        }
        taskConsumer = std::make_unique<QObject>();
        activeTask = controller->m_taskManager->enqueue(
            request, {plan.readCache, plan.writeCache, std::numeric_limits<int>::max()}, taskConsumer.get());
        if (!activeTask) {
            taskConsumer.reset();
            handler(false, {}, CrossSingerResynthesisJob::tr("The synthesis task could not be queued."), QJsonValue::Undefined, {});
            return;
        }
        auto *task = activeTask.data();
        QObject::connect(task, &SynthesisTask::progressChanged, q, [this, q, task] {
            if (activeTask != task)
                return;
            updateOverallProgress(task->progress());
            Q_EMIT q->statusChanged();
        });
        QObject::connect(task, &QObject::destroyed, q, [this, task, handler]() mutable {
            if (activeTask != task)
                return;
            activeTask = nullptr;
            taskConsumer.reset();
            handler(false, {}, CrossSingerResynthesisJob::tr("The synthesis task was removed before completion."), QJsonValue::Undefined, {});
        });
        QObject::connect(task, &SynthesisTask::finished, q, [this, task, handler = std::move(handler)]() mutable {
            if (activeTask != task)
                return;
            const auto taskResult = task->result();
            const bool ok = task->state() == SynthesisTask::Succeeded && !canceled && !invalidated;
            const QString error = task->errorMessage();
            const QJsonValue payload = task->errorPayload();
            const QString diagPath = task->diagnosticFilePath();
            activeTask = nullptr;
            taskConsumer.reset();
            handler(ok, taskResult, error, payload, diagPath);
        });
        if (task->isFinished()) {
            const auto taskResult = task->result();
            const bool ok = task->state() == SynthesisTask::Succeeded && !canceled && !invalidated;
            const QString error = task->errorMessage();
            const QJsonValue payload = task->errorPayload();
            const QString diagPath = task->diagnosticFilePath();
            activeTask = nullptr;
            taskConsumer.reset();
            QTimer::singleShot(0, q, [handler = std::move(handler), ok, taskResult, error, payload, diagPath]() mutable {
                handler(ok, taskResult, error, payload, diagPath);
            });
        }
    }

    void CrossSingerResynthesisJobPrivate::advancePieceStep() {
        using namespace Internal::ProjectInput;

        if (finished)
            return;
        if (canceled || invalidated) {
            predictions.last().canceled = true;
            finishPredictionPhase();
            return;
        }

        const auto &clipPlan = compiledPlans.at(clipIndex);
        auto *piece = clipPlan.pieces.at(pieceIndex).data();
        if (!piece || !piece->singingClip() || !activeDraft) {
            invalidate();
            return;
        }
        const auto mismatch = QCoreApplication::translate("Synth::Internal::OtherSingersScenario", "The prediction does not match the requested notes or parameters.");

        while (true) {
            if (pieceStep == PieceStep::Pronunciation || pieceStep == PieceStep::Phoneme) {
                const int stage = pieceStep == PieceStep::Pronunciation ? 0 : 1;
                const int sourceIdx = clipPlan.stages[stage];
                pieceStep = stage == 0 ? PieceStep::Phoneme : PieceStep::Duration;
                if (sourceIdx < 0)
                    continue;
                const auto built = buildLanguageRequest(activeDraft->clip, piece->position(), piece->length(),
                                                        static_cast<SynthesisTaskType>(stage),
                                                        clipPlan.sources.at(sourceIdx).context, true);
                if (built.noteHandles.isEmpty())
                    continue;
                updateStatus(built.request.type);
                startTask(built.request, [this, stage, handles = built.noteHandles, mismatch](
                                             bool ok, const SynthesisTaskResult &taskResult,
                                             const QString &error, const QJsonValue &payload, const QString &diagPath) {
                    if (!ok) {
                        failCurrentPiece(error, payload, diagPath);
                        return;
                    }
                    if (handles.size() != (stage == 0 ? taskResult.pronunciations.size() : taskResult.phonemes.size())) {
                        failCurrentPiece(mismatch);
                        return;
                    }
                    auto &prediction = predictions.last();
                    for (qsizetype i = 0; i < handles.size(); ++i) {
                        auto *note = activeDraft->model.find<dspx::Note>(handles.at(i));
                        auto *real = activeDraft->noteTargets.value(note);
                        if (stage == 0) {
                            const auto value = taskResult.pronunciations.at(i).pronunciation;
                            prediction.pronunciations.insert(real, value);
                            note->setEditedPronunciation(value);
                        } else {
                            const auto &phonemes = taskResult.phonemes.at(i);
                            pendingPhonemes.insert(real, phonemes);
                            Internal::DocumentWriter::replacePhonemes(note, phonemes, true);
                        }
                    }
                    ++currentPieceStepIndex;
                    advancePieceStep();
                });
                return;
            }

            if (pieceStep == PieceStep::Duration) {
                pieceStep = PieceStep::ParameterBatch;
                const bool timeNewPhonemes = clipPlan.automaticDuration
                    && std::ranges::any_of(pendingPhonemes, [](const auto &list) { return !list.isEmpty(); });
                const int durationSource = timeNewPhonemes ? 0 : clipPlan.stages[2];
                if (durationSource < 0) {
                    predictions.last().phonemes = std::move(pendingPhonemes);
                    continue;
                }
                updateStatus(SynthesisTaskType::Duration);
                selectDraftSource(durationSource);
                const auto &choice = clipPlan.sources.at(durationSource);
                auto built = buildScore(window, activeDraft->clip, piece, choice.pipeline, false, std::nullopt);
                if (!built.error.isEmpty()) {
                    failCurrentPiece(built.error);
                    return;
                }
                SynthesisTaskRequest request;
                request.context = choice.context;
                request.type = SynthesisTaskType::Duration;
                request.displayName = activeDraft->clip->name();
                request.score = std::move(built.score);
                startTask(request, [this, timeNewPhonemes, handles = built.noteHandles, mismatch](
                                       bool ok, const SynthesisTaskResult &taskResult,
                                       const QString &error, const QJsonValue &payload, const QString &diagPath) {
                    if (!ok) {
                        failCurrentPiece(error, payload, diagPath);
                        return;
                    }
                    if (taskResult.phonemes.size() != handles.size()) {
                        failCurrentPiece(mismatch);
                        return;
                    }
                    for (qsizetype i = 0; i < handles.size(); ++i) {
                        auto *note = activeDraft->model.find<dspx::Note>(handles.at(i));
                        auto *real = activeDraft->noteTargets.value(note);
                        if (timeNewPhonemes && pendingPhonemes.value(real).isEmpty())
                            continue;
                        auto phonemes = taskResult.phonemes.at(i);
                        for (auto &phoneme : phonemes)
                            phoneme.start = std::round(phoneme.start * 1000.0) / 1000.0;
                        if (phonemes.isEmpty())
                            continue;
                        pendingPhonemes.insert(real, phonemes);
                        Internal::DocumentWriter::replacePhonemes(note, phonemes, true);
                    }
                    predictions.last().phonemes = std::move(pendingPhonemes);
                    ++currentPieceStepIndex;
                    advancePieceStep();
                });
                return;
            }

            if (pieceStep == PieceStep::ParameterBatch) {
                if (batchIndex >= clipPlan.batches.size()) {
                    pieceStep = PieceStep::Done;
                    continue;
                }
                const auto batch = clipPlan.batches.at(batchIndex);
                ++batchIndex;
                updateStatus(SynthesisTaskType::Parameter);
                selectDraftSource(batch.source);
                const auto &choice = clipPlan.sources.at(batch.source);
                auto built = buildScore(window, activeDraft->clip, piece, choice.pipeline, false,
                                        std::optional<QStringList>(batch.parameters.values()));
                if (!built.error.isEmpty()) {
                    failCurrentPiece(built.error);
                    return;
                }
                SynthesisTaskRequest request;
                request.context = choice.context;
                request.type = SynthesisTaskType::Parameter;
                request.displayName = activeDraft->clip->name();
                request.score = std::move(built.score);
                startTask(request, [this, batch, piece, mismatch](
                                       bool ok, const SynthesisTaskResult &taskResult,
                                       const QString &error, const QJsonValue &payload, const QString &diagPath) {
                    const auto &currentPlan = compiledPlans.at(clipIndex);
                    auto &prediction = predictions.last();
                    QMap<QString, SynthesisParameter> edits;
                    QMap<QString, SynthesisParameter> originals;
                    QString batchError = error;
                    for (auto it = batch.parameters.cbegin(); it != batch.parameters.cend(); ++it) {
                        const auto param = taskResult.parameters.constFind(it.value());
                        if (param == taskResult.parameters.cend() || param->values.isEmpty() || param->sampleRate <= 0) {
                            if (ok && batchError.isEmpty())
                                batchError = mismatch;
                            continue;
                        }
                        auto &targetMap = currentPlan.editedParameters.contains(it.key()) ? edits : originals;
                        targetMap.insert(it.key(), param.value());
                    }
                    prediction.editedParameters.insert(edits);
                    prediction.originalParameters.insert(originals);
                    if (!ok || !batchError.isEmpty()
                        || !ensureParameters(activeDraft->clip, edits)
                        || !ensureParameters(activeDraft->clip, originals)) {
                        failCurrentPiece(batchError, payload, diagPath);
                        return;
                    }
                    Internal::DocumentWriter::writeEditedParameters(window, activeDraft->clip, piece, edits);
                    Internal::DocumentWriter::writeParameterOrigins(window, activeDraft->clip, piece, originals);
                    ++currentPieceStepIndex;
                    advancePieceStep();
                });
                return;
            }

            // PieceStep::Done
            predictions.last().resumeFrom.reset();
            ++completedPieceCount;
            ++pieceIndex;
            beginNextPiece();
            return;
        }
    }

    bool CrossSingerResynthesisJobPrivate::commitResults(bool &changed) {
        changed = false;
        if (!readLock || invalidated || !controller || controller->m_closing)
            return false;
        for (const auto &clipPlan : std::as_const(compiledPlans)) {
            for (const auto &piecePtr : clipPlan.pieces) {
                if (!piecePtr || !piecePtr->singingClip() || !controller->runtimeForPiece(piecePtr.data()))
                    return false;
            }
        }
        auto *tx = controller->m_transactionController.data();
        readLock.release();
        if (!tx || !tx->canBeginTransaction())
            return false;

        QHash<dspx::SingingClip *, QStringList> originals;
        for (const auto &prediction : std::as_const(predictions)) {
            if (prediction.piece && !prediction.originalParameters.isEmpty())
                originals[prediction.piece->singingClip()].append(prediction.originalParameters.keys());
        }
        for (auto it = originals.cbegin(); it != originals.cend(); ++it) {
            if (!controller->ensureParameterNodes(controller->runtimeForClip(it.key()), it.value()))
                return false;
        }

        const auto transaction = tx->beginTransaction();
        if (transaction == Core::TransactionController::TransactionId::Invalid)
            return false;

        qCDebug(lcCrossSingerResynthesis) << "Committing cross-singer predictions";
        QList<SynthesisPiece *> affected;
        QHash<SynthesisPiece *, Internal::SynthesisProjectAddOn::PredictionInterruption> interruptions;
        for (const auto &prediction : std::as_const(predictions)) {
            auto *piece = prediction.piece.data();
            if (!piece || !piece->singingClip())
                continue;
            auto *clip = piece->singingClip();
            if (prediction.resumeFrom) {
                interruptions.insert(piece, {piece->position(), piece->length(), *prediction.resumeFrom, prediction.error, prediction.diagnosticFilePath});
            } else if (!prediction.hasResults()) {
                continue;
            }
            affected.append(piece);
            for (auto it = prediction.pronunciations.cbegin(); it != prediction.pronunciations.cend(); ++it) {
                if (it.key()->editedPronunciation() == it.value())
                    continue;
                it.key()->setEditedPronunciation(it.value());
                changed = true;
            }
            for (auto it = prediction.phonemes.cbegin(); it != prediction.phonemes.cend(); ++it) {
                if (readPhonemes(it.key()->editedPhonemes()) == it.value())
                    continue;
                Internal::DocumentWriter::replacePhonemes(it.key(), it.value(), true);
                changed = true;
            }
            if (!ensureParameters(clip, prediction.editedParameters)) {
                tx->abortTransaction(transaction);
                return false;
            }
            changed |= Internal::DocumentWriter::writeEditedParameters(window, clip, piece, prediction.editedParameters);
        }
        {
            const QScopedValueRollback guard(controller->m_internalCommit, true);
            if (changed) {
                if (!tx->commitTransaction(transaction, QCoreApplication::translate("Synth::Internal::OtherSingersScenario", "Resynthesizing %Ln clip(s) with other singers", nullptr, static_cast<int>(compiledPlans.size())))) {
                    tx->abortTransaction(transaction);
                    return false;
                }
            } else {
                tx->abortTransaction(transaction);
            }
        }
        for (const auto &prediction : std::as_const(predictions)) {
            if (prediction.piece && prediction.piece->singingClip()) {
                Internal::DocumentWriter::writeParameterOrigins(window, prediction.piece->singingClip(),
                                                                prediction.piece.data(), prediction.originalParameters);
            }
        }
        controller->refreshPredictedPieces(affected, interruptions);
        return true;
    }

    void CrossSingerResynthesisJobPrivate::finishPredictionPhase() {
        Q_Q(CrossSingerResynthesisJob);
        if (finished)
            return;

        activeDraft.reset();
        taskConsumer.reset();

        if (compiledPlans.isEmpty() || (canceled && discardOnCancel)) {
            readLock.release();
            running = false;
            finished = true;
            Q_EMIT q->statusChanged();
            Q_EMIT q->finished();
            return;
        }

        if (!invalidated && canceled) {
            QSet<SynthesisPiece *> recorded;
            for (const auto &p : std::as_const(predictions)) {
                if (p.piece)
                    recorded.insert(p.piece.data());
            }
            for (const auto &clipPlan : std::as_const(compiledPlans)) {
                const auto stage = std::ranges::find_if(clipPlan.stages, [](int source) { return source >= 0; });
                const auto resumeStage = stage == clipPlan.stages.end()
                    ? SynthesisTaskType::Parameter
                    : static_cast<SynthesisTaskType>(stage - clipPlan.stages.begin());
                for (const auto &piecePtr : clipPlan.pieces) {
                    if (!piecePtr || recorded.contains(piecePtr.data()))
                        continue;
                    auto &prediction = predictions.emplaceBack();
                    prediction.piece = piecePtr;
                    prediction.pieceId = piecePtr->id();
                    prediction.clip = piecePtr->singingClip();
                    prediction.resumeFrom = resumeStage;
                    prediction.canceled = true;
                }
            }
        }

        bool changed = false;
        const bool committed = !invalidated && commitResults(changed);
        if (!committed) {
            if (invalidated) {
                finishWithError(CrossSingerResynthesisPreview::ErrorCode::InvalidTarget,
                                CrossSingerResynthesisJob::tr("The synthesis piece is no longer available."));
            } else {
                finishWithError(CrossSingerResynthesisPreview::ErrorCode::TransactionConflict,
                                CrossSingerResynthesisJob::tr("Could not commit cross-singer resynthesis results."));
            }
            return;
        }

        result = {};
        result.changed = changed;
        for (const auto &prediction : std::as_const(predictions)) {
            CrossSingerPieceResult pieceResult;
            pieceResult.pieceId = prediction.pieceId;
            pieceResult.clip = prediction.clip;
            pieceResult.appliedResults = prediction.hasResults();
            pieceResult.errorMessage = prediction.error;
            pieceResult.errorPayload = prediction.errorPayload;
            pieceResult.diagnosticFilePath = prediction.diagnosticFilePath;
            if (!prediction.error.isEmpty()) {
                pieceResult.status = CrossSingerPieceResult::Failed;
                ++result.failedPieceCount;
            } else if (prediction.canceled || prediction.resumeFrom.has_value()) {
                pieceResult.status = CrossSingerPieceResult::Canceled;
                ++result.canceledPieceCount;
            } else if (prediction.hasResults()) {
                pieceResult.status = CrossSingerPieceResult::Succeeded;
                ++result.succeededPieceCount;
            } else {
                pieceResult.status = CrossSingerPieceResult::Skipped;
            }
            result.pieces.append(std::move(pieceResult));
        }

        running = false;
        finished = true;
        if (!canceled)
            progress = 1.0;
        Q_EMIT q->statusChanged();
        Q_EMIT q->finished();
    }

    CrossSingerResynthesisJob::CrossSingerResynthesisJob(Internal::SynthesisProjectAddOn *controller,
                                                         const QList<SynthesisPiece *> &pieces,
                                                         const CrossSingerResynthesisPlan &plan,
                                                         QObject *parent)
        : QObject(parent), d_ptr(new CrossSingerResynthesisJobPrivate(this)) {
        Q_D(CrossSingerResynthesisJob);
        d->controller = controller;
        for (auto *piece : pieces) {
            if (piece)
                d->requestedPieces.append(piece);
        }
        d->plan = plan;
        QTimer::singleShot(0, this, [this] {
            Q_D(CrossSingerResynthesisJob);
            if (!d->finished)
                d->start();
        });
    }

    CrossSingerResynthesisJob::~CrossSingerResynthesisJob() = default;

    bool CrossSingerResynthesisJob::isRunning() const {
        Q_D(const CrossSingerResynthesisJob);
        return d->running;
    }

    bool CrossSingerResynthesisJob::isFinished() const {
        Q_D(const CrossSingerResynthesisJob);
        return d->finished;
    }

    bool CrossSingerResynthesisJob::isCanceled() const {
        Q_D(const CrossSingerResynthesisJob);
        return d->canceled;
    }

    double CrossSingerResynthesisJob::progress() const {
        Q_D(const CrossSingerResynthesisJob);
        return d->progress;
    }

    QString CrossSingerResynthesisJob::statusText() const {
        Q_D(const CrossSingerResynthesisJob);
        return d->statusText;
    }

    CrossSingerResynthesisPreview::ErrorCode CrossSingerResynthesisJob::errorCode() const {
        Q_D(const CrossSingerResynthesisJob);
        return d->errorCode;
    }

    QString CrossSingerResynthesisJob::errorMessage() const {
        Q_D(const CrossSingerResynthesisJob);
        return d->errorMessage;
    }

    CrossSingerResynthesisResult CrossSingerResynthesisJob::result() const {
        Q_D(const CrossSingerResynthesisJob);
        return d->result;
    }

    void CrossSingerResynthesisJob::cancel(bool discardPartialResults) {
        Q_D(CrossSingerResynthesisJob);
        d->cancel(discardPartialResults);
    }

}

#include "moc_CrossSingerResynthesis.cpp"
