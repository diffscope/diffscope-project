// SPDX-FileCopyrightText: Team OpenVPI
// SPDX-License-Identifier: LGPL-3.0-or-later

#include "OtherSingersScenario.h"

#include <algorithm>
#include <cmath>
#include <limits>
#include <memory>
#include <optional>
#include <utility>

#include <QEventLoop>
#include <QHash>
#include <QJsonObject>
#include <QLocale>
#include <QLoggingCategory>
#include <QQmlComponent>
#include <QQuickItem>
#include <QQuickWindow>
#include <QScopedValueRollback>
#include <QSet>

#include <CoreApi/runtimeinterface.h>
#include <opendspx/singingclip.h>
#include <SVSCraftQuick/MessageBox.h>

#include <dspxproject/SingerComparison.h>
#include <coreplugin/ProjectWindowInterface.h>
#include <coreplugin/SourcesPicker.h>
#include <coreplugin/SourcesPickerModel.h>

#include <dini/engine.h>
#include <dini/transaction.h>
#include <dspxmodelCore/Document.h>
#include <dspxmodelORM/Model.h>
#include <dspxmodelORM/Note.h>
#include <dspxmodelORM/NoteSequence.h>
#include <dspxmodelORM/Parameter.h>
#include <dspxmodelORM/ParameterMap.h>
#include <dspxmodelORM/Phoneme.h>
#include <dspxmodelORM/PhonemeSequence.h>
#include <dspxmodelORM/SingingClip.h>
#include <dspxmodelORM/Sources.h>
#include <synth/SynthesisPiece.h>
#include <synth/SynthesisTask.h>
#include <synth/SynthesisTaskManager.h>
#include <synth/internal/SynthService.h>
#include <synth/internal/SynthesisDocumentWriter.h>
#include <synth/internal/SynthesisProjectAddOn.h>
#include <synth/internal/SynthesisProjectInput.h>

namespace Synth::Internal {

    Q_STATIC_LOGGING_CATEGORY(lcOtherSingers, "diffscope.synth.otherSingers")

    namespace {

        using ParameterMetadata = Api::V1::ParameterPipelineMetadata;

        bool sameSource(const DspxProject::SourcesSelection &a, const DspxProject::SourcesSelection &b) {
            return a.architectureId == b.architectureId && std::ranges::equal(a.singers, b.singers, DspxProject::singerDefinitionEquals);
        }

        struct Draft {
            dspx::Document document;
            dspx::Model model{&document};
            dini::Transaction transaction{document.engine()->beginTransaction({.undoable = false})};
            dspx::SingingClip *clip{};

            Draft() {
                document.setTransaction(&transaction);
                clip = model.createSingingClip();
            }

            ~Draft() {
                transaction.rollback();
                document.setTransaction(nullptr);
            }
        };

        QString parameterName(const SynthesisPipeline &pipeline, const QString &id) {
            if (id == QStringLiteral("pitch"))
                return OtherSingersScenario::tr("Pitch");
            const auto name = pipeline.architecture.parameters().value(id).toObject().value(QStringLiteral("name")).toString();
            return name.isEmpty() ? OtherSingersScenario::tr("Unnamed parameter") : name;
        }

        bool predictable(const SynthesisPipeline &pipeline, const QString &id) {
            const auto it = pipeline.group.parameterPipeline.constFind(id);
            return it != pipeline.group.parameterPipeline.cend() && it->type == ParameterMetadata::Indirect;
        }

        QList<SynthesisPhoneme> readPhonemes(dspx::PhonemeSequence *sequence) {
            QList<SynthesisPhoneme> result;
            for (auto item : sequence->asRange())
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

    }

    using namespace ProjectInput;

    OtherSingersScenario::OtherSingersScenario(SynthesisProjectAddOn *controller, Core::ProjectWindowInterface *window, const QList<SynthesisPiece *> &pieces)
        : m_controller(controller), m_window(window), m_pieces(pieces) {
        auto model = new Core::SourcesPickerModel(this);
        model->fromSources(pieces.first()->singingClip()->sources());
        m_choices.append(Source{model, model->sourcesSelection(), {}, {}});
        connect(controller, &QObject::destroyed, this, &OtherSingersScenario::invalidate);
        for (auto piece : pieces) {
            connect(piece, &QObject::destroyed, this, &OtherSingersScenario::invalidate);
            connect(piece, &SynthesisPiece::rangeChanged, this, &OtherSingersScenario::invalidate);
        }
    }

    QObject *OtherSingersScenario::singer(int index) const {
        return m_choices.at(index).model;
    }

    QString OtherSingersScenario::status() const {
        return m_status;
    }

    double OtherSingersScenario::progress() const {
        return m_progress;
    }

    int OtherSingersScenario::pick() {
        if (m_running || m_canceled || !m_controller)
            return -1;
        const auto selection = Core::pickSources({}, qobject_cast<QQuickWindow *>(m_window->window()),
                                                {.allowEmpty = false, .allowedSingerIds = SynthService::instance()->managedSingerIds()});
        if (!selection || m_canceled)
            return -1;
        for (int i = 1; i < m_choices.size(); ++i) {
            if (sameSource(m_choices.at(i).selection, *selection))
                return i;
        }
        Draft draft;
        selection->applyTo(draft.clip);
        const auto context = buildSynthesisContext(draft.clip);
        if (!context)
            return -1;
        auto model = new Core::SourcesPickerModel(this);
        model->setSourcesSelection(*selection);
        m_choices.append(Source{model, *selection, *context, {}});
        return m_choices.size() - 1;
    }

    QVariantMap OtherSingersScenario::preview(const QVariantList &stages, const QVariantMap &mappings) {
        if (m_running || m_canceled || stages.size() != 4)
            return {};
        QList<Plan> plans;
        return prepare(stages, mappings, plans);
    }

    QVariantMap OtherSingersScenario::prepare(const QVariantList &stages, const QVariantMap &mappings, QList<Plan> &plans) {
        QMap<QString, QVariantMap> rows;
        QMap<QString, QStringList> clipNames;
        QMap<QString, int> labelCounts;
        QStringList warnings;
        QString error;
        QSet<dspx::Note *> editedPronunciations;
        QSet<dspx::Note *> editedPhonemes;
        QSet<QString> editedParameters;
        QSet<QString> fallbackParameters;
        QSet<QString> skippedParameters;
        int skipped[2]{};
        bool runnable = false;
        bool multiple = false;
        const auto managed = SynthService::instance()->managedSingerIds();
        for (auto piece : std::as_const(m_pieces)) {
            auto clip = piece->singingClip();
            if (!clip)
                return {{"error", tr("The synthesis piece is no longer available.")}};
            if (plans.isEmpty() || plans.last().clip != clip) {
                auto &plan = plans.emplaceBack();
                plan.clip = clip;
                plan.sources = m_choices;
                Core::SourcesPickerModel model;
                model.fromSources(clip->sources());
                multiple |= !sameSource(model.sourcesSelection(), m_choices.first().selection);
                plan.sources[0].selection = model.sourcesSelection();
                plan.sources[0].context = buildSynthesisContext(clip).value_or(SynthesisContext{});
                for (auto &source : plan.sources)
                    source.pipeline = pipelineFor(source.context);
            }
            plans.last().pieces.append(piece);
        }
        for (auto &plan : plans) {
            auto clip = plan.clip;
            const auto &current = plan.sources.first();
            const auto &pipeline = current.pipeline;
            const auto checkSource = [&](int index) {
                const auto &source = plan.sources.at(index);
                const auto ids = managed.value(source.context.architectureId).toStringList();
                if (source.pipeline.architecture.id().isEmpty() ||
                    !std::ranges::all_of(source.context.singers, [&](const auto &singer) { return ids.contains(singer.id); }))
                    error = tr("A singer for \"%1\" is unavailable.").arg(clip->name());
                return sameSource(current.selection, source.selection) ? 0 : index;
            };
            checkSource(0);
            for (int i = 0; i < 3; ++i) {
                const int index = stages.at(i).toInt();
                plan.stages[i] = index < 0 ? -1 : checkSource(index);
            }
            const bool durationUnavailable = plan.stages[2] >= 0 && executableStage(plan.sources.at(plan.stages[2]).pipeline, SynthesisTaskType::Duration) != SynthesisTaskType::Duration;
            if (durationUnavailable)
                plan.stages[2] = -1;
            bool predictsPhonemes = false;
            for (auto piece : std::as_const(plan.pieces)) {
                if (plan.stages[2] >= 0) {
                    for (auto note : clip->notes()->asRange()) {
                        if (note->position() < piece->position() || note->position() >= piece->position() + piece->length())
                            continue;
                        if (note->editedPhonemes()->size() && note->lyric() != QStringLiteral("-"))
                            editedPhonemes.insert(note);
                    }
                }
                for (int i = 0; i < 2; ++i) {
                    const int source = plan.stages[i];
                    if (source < 0)
                        continue;
                    const auto built = buildLanguageRequest(clip, piece->position(), piece->length(), static_cast<SynthesisTaskType>(i), plan.sources.at(source).context, true);
                    skipped[i] += built.skipped;
                    runnable |= !built.noteHandles.isEmpty();
                    predictsPhonemes |= i == 1 && !built.noteHandles.isEmpty();
                    for (auto handle : built.noteHandles) {
                        auto note = clip->model()->find<dspx::Note>(handle);
                        if (i == 0 && !note->editedPronunciation().isEmpty())
                            editedPronunciations.insert(note);
                        if (i == 1 && note->editedPhonemes()->size())
                            editedPhonemes.insert(note);
                    }
                }
            }
            runnable |= plan.stages[2] >= 0;
            if (predictsPhonemes && plan.stages[2] < 0) {
                plan.automaticDuration = nextStage(pipeline, SynthesisTaskType::Phoneme) == SynthesisTaskType::Duration;
                if (!plan.automaticDuration)
                    warnings.append(tr("Duration prediction is unavailable. New phonemes will have no timing."));
                else if (durationUnavailable)
                    warnings.append(tr("The selected singer cannot predict duration. The clip's singer will predict timing for the new phonemes."));
            } else if (durationUnavailable) {
                warnings.append(tr("Duration will be skipped because the singer cannot predict it."));
            }
            if (stages.at(3).toInt() < 0)
                continue;
            QMap<QString, QPair<int, QString>> pending;
            QSet<QString> unavailable;
            for (auto it = pipeline.group.parameterPipeline.cbegin(); it != pipeline.group.parameterPipeline.cend(); ++it) {
                const auto id = it.key();
                const bool indirect = it->type == ParameterMetadata::Indirect;
                const QString key = pipeline.architecture.id() + u'\x1f' + pipeline.group.id + u'\x1f' + id;
                const auto mapping = mappings.value(key).toMap();
                const bool checked = mapping.value("checked").toBool();
                const int selected = mapping.value("source").toInt();
                const auto &sourcePipeline = plan.sources.at(selected).pipeline;
                const auto input = mapping.value("parameter", id).toString();
                const auto label = parameterName(pipeline, id);
                if (checked && predictable(sourcePipeline, input)) {
                    pending.insert(id, {checkSource(selected), input});
                    plan.editedParameters.insert(id);
                    for (auto piece : std::as_const(plan.pieces)) {
                        if (DocumentWriter::hasParameterEdits(clip, piece, id))
                            editedParameters.insert(label);
                    }
                } else if (indirect) {
                    pending.insert(id, {0, id});
                    if (checked)
                        unavailable.insert(label);
                } else if (checked) {
                    skippedParameters.insert(label);
                }
                if (multiple)
                    clipNames[key].append(clip->name());
                if (rows.contains(key))
                    continue;
                ++labelCounts[label];
                QStringList ids;
                QStringList names;
                if (checked) {
                    for (const auto &param : sourcePipeline.group.parameterPipeline.keys()) {
                        ids.append(param);
                        names.append(predictable(sourcePipeline, param) ? parameterName(sourcePipeline, param)
                                                                      : tr("%1 (cannot predict)").arg(parameterName(sourcePipeline, param)));
                    }
                }
                rows.insert(key, {{"key", key}, {"label", label}, {"indirect", indirect}, {"source", selected}, {"checked", checked},
                                  {"ids", ids}, {"names", names}, {"input", input}});
            }
            if (plan.editedParameters.isEmpty()) {
                skippedParameters.unite(unavailable);
                continue;
            }
            fallbackParameters.unite(unavailable);
            while (!pending.isEmpty()) {
                Batch batch;
                for (auto it = pending.cbegin(); it != pending.cend(); ++it) {
                    const auto &[source, input] = it.value();
                    if (!batch.parameters.isEmpty() && source != batch.source)
                        continue;
                    const auto dependencies = plan.sources.at(source).pipeline.group.parameterPipeline.value(input).dependsOn;
                    if (std::ranges::any_of(dependencies, [&](const QString &id) {
                            return id != it.key() && pending.contains(id);
                        }))
                        continue;
                    batch.source = source;
                    batch.parameters.insert(it.key(), input);
                }
                if (batch.parameters.isEmpty()) {
                    QStringList names;
                    for (const auto &id : pending.keys())
                        names.append(parameterName(pipeline, id));
                    error = tr("The mappings for %1 form a dependency cycle.").arg(QLocale().createSeparatedList(names));
                    break;
                }
                for (const auto &target : batch.parameters.keys())
                    pending.remove(target);
                plan.batches.append(batch);
            }
            runnable |= !plan.batches.isEmpty();
        }
        if (skipped[0])
            warnings.append(tr("Pronunciation prediction is unavailable for %Ln note(s) and will be skipped.", nullptr, skipped[0]));
        if (skipped[1])
            warnings.append(tr("Phoneme prediction is unavailable for %Ln note(s) and will be skipped.", nullptr, skipped[1]));
        if (!editedPronunciations.isEmpty())
            warnings.append(tr("Edited pronunciation will be replaced on %Ln note(s).", nullptr, editedPronunciations.size()));
        if (!editedPhonemes.isEmpty())
            warnings.append(tr("Edited phonemes or timing will be replaced on %Ln note(s).", nullptr, editedPhonemes.size()));
        const auto parameterList = [](const QSet<QString> &parameters) {
            QStringList names = parameters.values();
            names.sort();
            return QLocale().createSeparatedList(names);
        };
        if (!fallbackParameters.isEmpty())
            warnings.append(tr("The selected singer cannot predict %1. The clip's singer will predict these parameters.").arg(parameterList(fallbackParameters)));
        if (!skippedParameters.isEmpty())
            warnings.append(tr("The selected singer cannot predict %1. These parameters will be skipped.").arg(parameterList(skippedParameters)));
        if (!editedParameters.isEmpty())
            warnings.append(tr("Edits to %1 will be replaced.").arg(parameterList(editedParameters)));
        warnings.removeDuplicates();
        QVariantList parameters;
        for (bool indirect : {true, false}) {
            for (auto it = rows.cbegin(); it != rows.cend(); ++it) {
                if (it->value("indirect").toBool() != indirect)
                    continue;
                auto row = it.value();
                if (multiple && labelCounts.value(row.value("label").toString()) > 1)
                    row.insert("clips", QLocale().createSeparatedList(clipNames.value(it.key())));
                parameters.append(row);
            }
        }
        return {{"rows", parameters}, {"warnings", warnings.join('\n')}, {"error", error}, {"multiple", multiple}, {"ready", runnable && error.isEmpty()}};
    }

    void OtherSingersScenario::start(const QVariantList &stages, const QVariantMap &mappings) {
        if (m_running || m_canceled || stages.size() != 4)
            return;
        m_plans.clear();
        const auto info = prepare(stages, mappings, m_plans);
        if (!info.value("ready").toBool()) {
            Q_EMIT configurationChanged();
            return;
        }
        m_running = true;
        Q_EMIT requested();
    }

    void OtherSingersScenario::cancel() {
        if (m_canceled)
            return;
        m_canceled = true;
        Q_EMIT canceled();
    }

    void OtherSingersScenario::invalidate() {
        m_invalidated = true;
        cancel();
    }

    bool OtherSingersScenario::execute(const SynthesisTaskRequest &request, SynthesisTaskResult &result) {
        if (!m_controller || m_canceled)
            return false;
        const auto service = SynthService::instance();
        if (!service || !std::ranges::any_of(service->serviceConfigurations(), [&](const auto &config) {
                const auto details = service->serviceInstanceDetails(config.id());
                return config.isEnabled() && details.healthStatus() == ServiceInstanceDetails::Healthy &&
                       SynthesisMetadataAccess::resolve(details.metadata(), request.context).has_value();
            })) {
            m_error = tr("No available synthesis service supports the selected singer.");
            return false;
        }
        auto manager = m_controller->m_taskManager;
        QObject consumer;
        QPointer<SynthesisTask> task = manager->enqueue(request, {true, true, std::numeric_limits<int>::max()}, &consumer);
        if (!task)
            return false;
        QEventLoop wait;
        connect(task, &SynthesisTask::progressChanged, &wait, [this, task] {
            m_progress = task->progress();
            Q_EMIT statusChanged();
        });
        connect(task, &SynthesisTask::finished, &wait, &QEventLoop::quit);
        connect(task, &QObject::destroyed, &wait, &QEventLoop::quit);
        connect(this, &OtherSingersScenario::canceled, &wait, &QEventLoop::quit);
        if (!task->isFinished() && !m_canceled)
            wait.exec();
        if (!task)
            return false;
        result = task->result();
        if (!task->isFinished()) {
            manager->cancel(task);
            return false;
        }
        if (task->state() != SynthesisTask::Succeeded || m_invalidated) {
            m_error = task->errorMessage();
            m_diagnosticFilePath = task->diagnosticFilePath();
            return false;
        }
        return true;
    }

    void OtherSingersScenario::predict(const Plan &plan, QList<Prediction> &results) {
        Draft draft;
        auto clip = draft.clip;
        draft.model.setGlobalCentShift(plan.clip->model()->globalCentShift());
        clip->fromOpenDSPX(plan.clip->toOpenDSPX());
        QHash<dspx::Note *, dspx::Note *> targets;
        auto target = plan.clip->notes()->firstItem();
        for (auto note : clip->notes()->asRange()) {
            targets.insert(note, target);
            target = target->nextItem();
        }

        QMap<int, dspx::Sources *> sources{{0, clip->sources()}};
        const auto selectSource = [&](int index) {
            if (!sources.contains(index)) {
                auto copy = draft.model.createSources();
                copy->fromOpenDSPX(plan.clip->sources()->toOpenDSPX());
                clip->setSources(copy);
                plan.sources.at(index).selection.applyTo(clip);
                sources.insert(index, copy);
            }
            clip->setSources(sources.value(index));
        };

        const QStringList stages{tr("Pronunciation"), tr("Phonemes"), tr("Duration"), tr("Parameters")};
        const auto mismatch = tr("The prediction does not match the requested notes or parameters.");
        const auto predictPiece = [&](SynthesisPiece *piece, Prediction &prediction) {
            QMap<dspx::Note *, QList<SynthesisPhoneme>> pendingPhonemes;
            const auto update = [&](SynthesisTaskType type) {
                const bool hasPendingPhonemes = std::ranges::any_of(pendingPhonemes, [](const auto &phonemes) { return !phonemes.isEmpty(); });
                prediction.resumeFrom = type == SynthesisTaskType::Duration && hasPendingPhonemes ? SynthesisTaskType::Phoneme : type;
                const int stage = static_cast<int>(type);
                m_progress = 0;
                m_status = m_pieces.size() > 1 ? tr("%1 (piece %L2 of %L3)").arg(stages.at(stage)).arg(results.size()).arg(m_pieces.size())
                                               : stages.at(stage);
                Q_EMIT statusChanged();
            };
            for (int stage = 0; stage < 2; ++stage) {
                const int index = plan.stages[stage];
                if (index < 0)
                    continue;
                const auto built = buildLanguageRequest(clip, piece->position(), piece->length(), static_cast<SynthesisTaskType>(stage), plan.sources.at(index).context, true);
                if (built.noteHandles.isEmpty())
                    continue;
                update(built.request.type);
                SynthesisTaskResult result;
                if (!execute(built.request, result))
                    return false;
                if (built.noteHandles.size() != (stage == 0 ? result.pronunciations.size() : result.phonemes.size())) {
                    m_error = mismatch;
                    return false;
                }
                for (qsizetype i = 0; i < built.noteHandles.size(); ++i) {
                    auto note = draft.model.find<dspx::Note>(built.noteHandles.at(i));
                    auto real = targets.value(note);
                    if (stage == 0) {
                        const auto value = result.pronunciations.at(i).pronunciation;
                        prediction.pronunciations.insert(real, value);
                        note->setEditedPronunciation(value);
                    } else {
                        const auto &phonemes = result.phonemes.at(i);
                        pendingPhonemes.insert(real, phonemes);
                        DocumentWriter::replacePhonemes(note, phonemes, true);
                    }
                }
            }

            const auto scoreRequest = [&](int source, SynthesisTaskType type, const QStringList &parameters, SynthesisTaskResult &result, QList<dspx::Handle> &handles) {
                update(type);
                selectSource(source);
                const auto &choice = plan.sources.at(source);
                auto built = buildScore(m_window, clip, piece, choice.pipeline, false,
                                        type == SynthesisTaskType::Duration ? std::nullopt : std::optional<QStringList>(parameters));
                if (!built.error.isEmpty()) {
                    m_error = built.error;
                    return false;
                }
                handles = built.noteHandles;
                SynthesisTaskRequest request;
                request.context = choice.context;
                request.type = type;
                request.displayName = clip->name();
                request.score = std::move(built.score);
                return execute(request, result);
            };

            const bool timeNewPhonemes = plan.automaticDuration && std::ranges::any_of(pendingPhonemes, [](const auto &phonemes) { return !phonemes.isEmpty(); });
            const int duration = timeNewPhonemes ? 0 : plan.stages[2];
            if (duration >= 0) {
                SynthesisTaskResult result;
                QList<dspx::Handle> handles;
                if (!scoreRequest(duration, SynthesisTaskType::Duration, {}, result, handles))
                    return false;
                if (result.phonemes.size() != handles.size()) {
                    m_error = mismatch;
                    return false;
                }
                for (qsizetype i = 0; i < handles.size(); ++i) {
                    auto note = draft.model.find<dspx::Note>(handles.at(i));
                    auto real = targets.value(note);
                    if (timeNewPhonemes && pendingPhonemes.value(real).isEmpty())
                        continue;
                    auto phonemes = result.phonemes.at(i);
                    for (auto &phoneme : phonemes)
                        phoneme.start = std::round(phoneme.start * 1000.0) / 1000.0;
                    if (phonemes.isEmpty())
                        continue;
                    pendingPhonemes.insert(real, phonemes);
                    DocumentWriter::replacePhonemes(note, phonemes, true);
                }
            }
            prediction.phonemes = std::move(pendingPhonemes);

            for (const auto &batch : plan.batches) {
                SynthesisTaskResult result;
                QList<dspx::Handle> handles;
                const bool succeeded = scoreRequest(batch.source, SynthesisTaskType::Parameter, batch.parameters.values(), result, handles);
                QMap<QString, SynthesisParameter> edits;
                QMap<QString, SynthesisParameter> originals;
                for (auto it = batch.parameters.cbegin(); it != batch.parameters.cend(); ++it) {
                    const auto parameter = result.parameters.constFind(it.value());
                    if (parameter == result.parameters.cend() || parameter->values.isEmpty() || parameter->sampleRate <= 0) {
                        if (succeeded)
                            m_error = mismatch;
                        continue;
                    }
                    auto &values = plan.editedParameters.contains(it.key()) ? edits : originals;
                    values.insert(it.key(), parameter.value());
                }
                prediction.editedParameters.insert(edits);
                prediction.originalParameters.insert(originals);
                if (!succeeded || !m_error.isEmpty() || !ensureParameters(clip, edits) || !ensureParameters(clip, originals))
                    return false;
                DocumentWriter::writeEditedParameters(m_window, clip, piece, edits);
                DocumentWriter::writeParameterOrigins(m_window, clip, piece, originals);
            }
            return true;
        };
        for (auto piece : plan.pieces) {
            if (m_canceled)
                break;
            if (!piece->singingClip()) {
                invalidate();
                break;
            }
            auto &prediction = results.emplaceBack();
            prediction.piece = piece;
            m_error.clear();
            m_diagnosticFilePath.clear();
            if (predictPiece(piece, prediction)) {
                prediction.resumeFrom.reset();
            } else if (!m_canceled) {
                prediction.error = tr("%1\n%2").arg(m_status, m_error.isEmpty() ? tr("Prediction failed.") : m_error);
                prediction.diagnosticFilePath = m_diagnosticFilePath;
            }
        }
    }

    bool OtherSingersScenario::commit(const QList<Prediction> &results, Core::TransactionController::ScopedReadLock &lock) {
        if (!lock || m_invalidated || !m_controller || m_controller->m_closing ||
            std::ranges::any_of(m_pieces, [this](auto piece) { return !piece->singingClip() || !m_controller->runtimeForPiece(piece); }))
            return false;
        auto controller = m_controller->m_transactionController.data();
        lock.release();
        if (!controller->canBeginTransaction())
            return false;
        QHash<dspx::SingingClip *, QStringList> originals;
        for (const auto &prediction : results) {
            if (!prediction.originalParameters.isEmpty())
                originals[prediction.piece->singingClip()].append(prediction.originalParameters.keys());
        }
        for (auto it = originals.cbegin(); it != originals.cend(); ++it) {
            if (!m_controller->ensureParameterNodes(m_controller->runtimeForClip(it.key()), it.value()))
                return false;
        }
        const auto transaction = controller->beginTransaction();
        if (transaction == Core::TransactionController::TransactionId::Invalid)
            return false;
        qCDebug(lcOtherSingers) << "Committing predictions";
        bool changed = false;
        QList<SynthesisPiece *> affected;
        QHash<SynthesisPiece *, SynthesisProjectAddOn::PredictionInterruption> interruptions;
        for (const auto &prediction : results) {
            auto piece = prediction.piece;
            auto clip = piece->singingClip();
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
                DocumentWriter::replacePhonemes(it.key(), it.value(), true);
                changed = true;
            }
            if (!ensureParameters(clip, prediction.editedParameters)) {
                controller->abortTransaction(transaction);
                return false;
            }
            changed |= DocumentWriter::writeEditedParameters(m_window, clip, piece, prediction.editedParameters);
        }
        {
            const QScopedValueRollback guard(m_controller->m_internalCommit, true);
            if (changed) {
                if (!controller->commitTransaction(transaction, tr("Resynthesize with other singers"))) {
                    controller->abortTransaction(transaction);
                    return false;
                }
            } else {
                controller->abortTransaction(transaction);
            }
        }
        for (const auto &prediction : results) {
            auto clip = prediction.piece->singingClip();
            DocumentWriter::writeParameterOrigins(m_window, clip, prediction.piece, prediction.originalParameters);
        }
        m_controller->refreshPredictedPieces(affected, interruptions);
        return true;
    }

    void OtherSingersScenario::exec(QQuickWindow *window, Core::TransactionController::ScopedReadLock &lock) {
        QQmlComponent component(Core::RuntimeInterface::qmlEngine(), "DiffScope.Synth", "OtherSingersDialog");
        if (component.isError()) {
            qFatal() << component.errorString();
        }
        QObject *object = component.createWithInitialProperties({
            {"parent", QVariant::fromValue(window->contentItem())},
            {"scenario", QVariant::fromValue(static_cast<QObject *>(this))},
        });
        if (!object) {
            qFatal() << component.errorString();
        }
        std::unique_ptr<QObject> owner(object);
        QEventLoop loop;
        connect(this, &OtherSingersScenario::requested, &loop, &QEventLoop::quit);
        connect(this, &OtherSingersScenario::canceled, &loop, &QEventLoop::quit);
        connect(window, &QObject::destroyed, this, &OtherSingersScenario::invalidate);
        QMetaObject::invokeMethod(object, "open");
        if (!m_running && !m_canceled)
            loop.exec();
        if (!m_running || !lock || m_invalidated)
            return;

        QList<Prediction> results;
        results.reserve(m_pieces.size());
        for (const auto &plan : std::as_const(m_plans)) {
            const auto first = results.size();
            if (!m_canceled)
                predict(plan, results);
            if (m_invalidated)
                return;
            if (!m_canceled)
                continue;
            const auto stage = std::ranges::find_if(plan.stages, [](int source) { return source >= 0; });
            for (qsizetype i = results.size() - first; i < plan.pieces.size(); ++i) {
                auto &prediction = results.emplaceBack();
                prediction.piece = plan.pieces.at(i);
                prediction.resumeFrom = stage == plan.stages.end() ? SynthesisTaskType::Parameter : static_cast<SynthesisTaskType>(stage - plan.stages.begin());
            }
        }
        if (!commit(results, lock)) {
            if (m_controller && !m_controller->m_closing && !m_invalidated)
                m_window->sendOperationConflictNotification();
            return;
        }

        int failed = 0;
        int canceledCount = 0;
        QString firstError;
        for (const auto &result : std::as_const(results)) {
            if (!result.error.isEmpty()) {
                ++failed;
                if (firstError.isEmpty())
                    firstError = result.error;
            } else if (result.resumeFrom) {
                ++canceledCount;
            }
        }
        QStringList warnings;
        if (failed)
            warnings.append(tr("Synthesis failed for %Ln piece(s).", nullptr, failed));
        if (canceledCount)
            warnings.append(tr("Synthesis was canceled for %Ln piece(s).", nullptr, canceledCount));
        if (warnings.isEmpty())
            return;
        if (std::ranges::any_of(results, &Prediction::hasResults))
            warnings.append(tr("Completed results have been kept."));
        if (!firstError.isEmpty())
            warnings.append(firstError);
        owner.reset();
        SVS::MessageBox::warning(Core::RuntimeInterface::qmlEngine(), window, tr("Resynthesize with Other Singers"), warnings.join('\n'));
    }

}

#include "moc_OtherSingersScenario.cpp"
