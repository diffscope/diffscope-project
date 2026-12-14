// SPDX-FileCopyrightText: Team OpenVPI
// SPDX-License-Identifier: LGPL-3.0-or-later

#include "SynthesisDocumentWriter.h"

#include <algorithm>
#include <cmath>

#include <QSet>
#include <QString>
#include <QVariant>

#include <dspxproject/ProjectTimeline.h>
#include <coreplugin/ProjectWindowInterface.h>
#include <singercatalog/ArchitectureInfo.h>

#include <dspxmodelORM/AnchorNode.h>
#include <dspxmodelORM/AnchorNodeSequence.h>
#include <dspxmodelORM/FreeValueDataArray.h>
#include <dspxmodelORM/Model.h>
#include <dspxmodelORM/Note.h>
#include <dspxmodelORM/NoteSequence.h>
#include <dspxmodelORM/Parameter.h>
#include <dspxmodelORM/ParameterMap.h>
#include <dspxmodelORM/Phoneme.h>
#include <dspxmodelORM/PhonemeSequence.h>
#include <dspxmodelORM/SingingClip.h>
#include <synth/SynthesisPiece.h>
#include <synth/internal/SynthesisParameterEvaluator.h>
#include <synth/internal/SynthesisProjectInput.h>

namespace Synth::Internal::DocumentWriter {

    void synchronizeContinuationPronunciations(dspx::SingingClip *clip) {
        for (auto note : clip->notes()->asRange()) {
            const auto lyric = note->lyric();
            if (lyric == QStringLiteral("-") || lyric == QStringLiteral("+")) {
                note->setOriginalPronunciation(lyric);
            }
        }
    }

    void replacePhonemes(dspx::Note *note, const QList<SynthesisPhoneme> &phonemes, bool edited) {
        auto model = note->model();
        auto sequence = edited ? note->editedPhonemes() : note->originalPhonemes();
        const auto old = sequence->asRange();
        QList<dspx::Phoneme *> toRemove;
        for (auto phoneme : old) {
            toRemove.append(phoneme);
        }
        for (auto phoneme : toRemove) {
            model->destroyItem(phoneme);
        }
        for (const auto &source : phonemes) {
            auto phoneme = edited ? model->createPhoneme() : model->createOriginalPhoneme();
            phoneme->setToken(source.token);
            phoneme->setOnset(source.onset);
            phoneme->setLanguage(source.language);
            phoneme->setStart(static_cast<int>(std::round(source.start * 1000.0)));
            sequence->insertItem(phoneme);
        }
    }

    static int firstIndexAtOrAfter(double position, int step = 1) {
        return std::max(0, static_cast<int>(std::ceil(position / step)));
    }

    bool hasParameterEdits(dspx::SingingClip *clip, SynthesisPiece *piece, const QString &id) {
        auto parameter = clip->parameters()->item(id);
        if (!parameter)
            return false;
        const auto step = dspx::FreeValueDataArray::step();
        const auto first = firstIndexAtOrAfter(piece->position(), step);
        const auto last = firstIndexAtOrAfter(piece->position() + piece->length(), step);
        if (std::ranges::any_of(parameter->freeEdited()->slice(first, last - first), [](const QVariant &value) { return !value.isNull(); }))
            return true;
        const auto start = firstIndexAtOrAfter(piece->position());
        const auto end = firstIndexAtOrAfter(piece->position() + piece->length());
        return !parameter->anchorEdited()->slice(start, end - start).isEmpty() ||
               SynthesisParameterEvaluator(parameter, start, end).editedAnchorValue(start).has_value();
    }

    static bool cutAnchors(dspx::Parameter *parameter, int start, int end) {
        auto sequence = parameter->anchorEdited();
        if (sequence->size() == 0 || end <= start)
            return false;
        auto model = parameter->model();
        const SynthesisParameterEvaluator evaluator(parameter, std::max(0, start - 1), end);
        const auto nodes = sequence->slice(start, end - start);
        if (nodes.isEmpty() && !evaluator.editedAnchorValue(start))
            return false;
        const auto split = [&](int tick, bool finish) {
            const auto value = evaluator.editedAnchorValue(tick);
            if (!value)
                return;
            auto node = sequence->slice(tick, 1).value(0);
            if (!node) {
                node = model->createAnchorNode();
                node->setX(tick);
                node->setY(SingerCatalog::ParameterInfo::toDspxModelValue(*value));
                sequence->insertItem(node);
                if (auto previous = node->previousItem())
                    node->setInterpolationMode(previous->interpolationMode());
            }
            if (finish)
                node->setInterpolationMode(dspx::AnchorNode::None);
        };
        split(end, false);
        if (start > 0)
            split(start - 1, true);
        for (auto node : nodes)
            model->destroyItem(node);
        return true;
    }

    static bool writeParameters(Core::ProjectWindowInterface *window, dspx::SingingClip *clip, SynthesisPiece *piece, const QMap<QString, SynthesisParameter> &parameters, bool edited) {
        auto timeline = window->projectTimeline()->musicTimeline();
        const auto step = dspx::FreeValueDataArray::step();
        const int firstIndex = edited ? firstIndexAtOrAfter(piece->position(), step) : std::max(0, static_cast<int>(std::floor(piece->position() / step)));
        const int lastIndex = firstIndexAtOrAfter(piece->position() + piece->length(), step);
        bool changed = false;
        const double pieceStartSeconds = ProjectInput::tickSeconds(timeline, clip->start() + piece->position());
        for (auto it = parameters.cbegin(); it != parameters.cend(); ++it) {
            auto modelParameter = clip->parameters()->item(it.key());
            if (!modelParameter || it->values.isEmpty() || it->sampleRate <= 0.0) {
                continue;
            }
            QList<QVariant> values;
            for (int index = firstIndex; index < lastIndex; ++index) {
                const int tick = index * dspx::FreeValueDataArray::step();
                const double offset = ProjectInput::tickSeconds(timeline, clip->start() + tick) - pieceStartSeconds;
                const double samplePosition = std::clamp(offset * it->sampleRate, 0.0, static_cast<double>(it->values.size() - 1));
                const auto leftIndex = static_cast<qsizetype>(std::floor(samplePosition));
                const auto rightIndex = std::min(leftIndex + 1, it->values.size() - 1);
                const double value = std::lerp(it->values.at(leftIndex), it->values.at(rightIndex), samplePosition - static_cast<double>(leftIndex));
                values.append(SingerCatalog::ParameterInfo::toDspxModelValue(value));
            }
            auto array = edited ? modelParameter->freeEdited() : modelParameter->original();
            if (edited) {
                changed |= cutAnchors(modelParameter, firstIndexAtOrAfter(piece->position()), firstIndexAtOrAfter(piece->position() + piece->length()));
                if (array->slice(firstIndex, values.size()) == values)
                    continue;
            }
            if (array->size() < firstIndex)
                array->splice(array->size(), 0, QList<QVariant>(firstIndex - array->size()));
            const int removed = std::min(static_cast<int>(values.size()), array->size() - firstIndex);
            changed |= array->splice(firstIndex, removed, values);
        }
        return changed;
    }

    bool writeEditedParameters(Core::ProjectWindowInterface *window, dspx::SingingClip *clip, SynthesisPiece *piece, const QMap<QString, SynthesisParameter> &parameters) {
        return writeParameters(window, clip, piece, parameters, true);
    }

    void writeParameterOrigins(Core::ProjectWindowInterface *window, dspx::SingingClip *clip, SynthesisPiece *piece, const QMap<QString, SynthesisParameter> &parameters) {
        writeParameters(window, clip, piece, parameters, false);
    }

    void clearParameterOrigins(dspx::SingingClip *clip, const QList<QPair<double, double>> &ranges, const std::optional<QStringList> &parameterIds) {
        if (!clip || ranges.isEmpty() || (parameterIds && parameterIds->isEmpty())) {
            return;
        }
        const QSet<QString> selected = parameterIds ? QSet<QString>(parameterIds->cbegin(), parameterIds->cend()) : QSet<QString>{};
        const auto keys = clip->parameters()->keys();
        for (const auto &key : keys) {
            if (parameterIds && !selected.contains(key)) {
                continue;
            }
            auto parameter = clip->parameters()->item(key);
            auto original = parameter ? parameter->original() : nullptr;
            if (!original || original->size() == 0) {
                continue;
            }
            for (const auto &[position, length] : ranges) {
                const int firstIndex = std::max(0, static_cast<int>(std::floor(position / dspx::FreeValueDataArray::step())));
                const int lastIndex = std::max(firstIndex, static_cast<int>(std::ceil((position + length) / dspx::FreeValueDataArray::step())));
                if (firstIndex >= original->size()) {
                    continue;
                }
                const int count = std::min(lastIndex - firstIndex, original->size() - firstIndex);
                if (count > 0) {
                    original->splice(firstIndex, count, QList<QVariant>(count));
                }
            }
        }
    }

}
