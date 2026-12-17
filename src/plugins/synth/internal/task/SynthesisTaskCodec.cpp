// SPDX-FileCopyrightText: Team OpenVPI
// SPDX-License-Identifier: LGPL-3.0-or-later

#include "SynthesisTaskCodec.h"

#include <xxhash.h>

#include <cmath>
#include <optional>
#include <utility>

#include <QCborValue>
#include <QJsonArray>

namespace Synth::Internal::TaskCodec {

    namespace {

        QJsonArray doublesToJson(const QList<double> &values) {
            QJsonArray result;
            for (double value : values) {
                result.append(value);
            }
            return result;
        }

        std::optional<QList<double>> doublesFromJson(const QJsonValue &value) {
            if (!value.isArray())
                return std::nullopt;
            QList<double> result;
            for (const auto &item : value.toArray()) {
                if (!item.isDouble())
                    return std::nullopt;
                const double number = item.toDouble();
                if (!std::isfinite(number))
                    return std::nullopt;
                result.append(number);
            }
            return result;
        }

        QJsonObject singerToJson(const SynthesisSinger &singer) {
            return {
                {QStringLiteral("id"), singer.id},
                {QStringLiteral("extra"), singer.extra},
            };
        }

        QJsonObject phonemeToJson(const SynthesisPhoneme &phoneme) {
            return {
                {QStringLiteral("token"), phoneme.token},
                {QStringLiteral("onset"), phoneme.onset},
                {QStringLiteral("language"), phoneme.language},
                {QStringLiteral("start"), phoneme.start},
            };
        }

        SynthesisPhoneme phonemeFromJson(const QJsonObject &object) {
            return {
                object.value(QStringLiteral("token")).toString(),
                object.value(QStringLiteral("onset")).toBool(),
                object.value(QStringLiteral("language")).toString(),
                object.value(QStringLiteral("start")).toDouble(),
            };
        }

        std::optional<SynthesisParameter> parameterFromJson(const QJsonObject &object) {
            const auto values = doublesFromJson(object.value(QStringLiteral("values")));
            const auto sampleRateValue = object.value(QStringLiteral("sampleRate"));
            if (!values || !sampleRateValue.isDouble())
                return std::nullopt;
            const double sampleRate = sampleRateValue.toDouble();
            if (!std::isfinite(sampleRate) || sampleRate <= 0.0)
                return std::nullopt;
            return SynthesisParameter{*values, sampleRate};
        }

    }

    QString typeName(SynthesisTaskType type) {
        switch (type) {
            case SynthesisTaskType::Pronunciation: return QStringLiteral("pronunciation");
            case SynthesisTaskType::Phoneme: return QStringLiteral("phoneme");
            case SynthesisTaskType::Duration: return QStringLiteral("duration");
            case SynthesisTaskType::Parameter: return QStringLiteral("parameter");
            case SynthesisTaskType::Audio: return QStringLiteral("audio");
        }
        return QStringLiteral("unknown");
    }

    QJsonObject contextToJson(const SynthesisContext &context) {
        QJsonArray singers;
        for (const auto &singer : context.singers) {
            singers.append(singerToJson(singer));
        }
        return {
            {QStringLiteral("architecture"), context.architectureId},
            {QStringLiteral("architectureExtra"), context.architectureExtra},
            {QStringLiteral("singers"), singers},
        };
    }

    QJsonObject parameterToJson(const SynthesisParameter &parameter) {
        return {
            {QStringLiteral("values"), doublesToJson(parameter.values)},
            {QStringLiteral("sampleRate"), parameter.sampleRate},
        };
    }

    QJsonObject scoreCommonToJson(const SynthesisScore &score) {
        QJsonArray notes;
        for (const auto &note : score.notes) {
            QJsonArray phonemes;
            for (const auto &phoneme : note.phonemes) {
                phonemes.append(phonemeToJson(phoneme));
            }
            notes.append(QJsonObject{
                {QStringLiteral("gap"), note.gap},
                {QStringLiteral("duration"), note.duration},
                {QStringLiteral("cent"), note.cent},
                {QStringLiteral("kind"), note.slur ? QStringLiteral("slur") : QStringLiteral("normal")},
                {QStringLiteral("pronunciation"), note.pronunciation},
                {QStringLiteral("language"), note.language},
                {QStringLiteral("phonemes"), phonemes},
            });
        }
        QJsonArray mix;
        for (const auto &row : score.mix) {
            mix.append(doublesToJson(row));
        }
        return {
            {QStringLiteral("pieceDuration"), score.pieceDuration},
            {QStringLiteral("notes"), notes},
            {QStringLiteral("mix"), mix},
            {QStringLiteral("mixSampleRate"), score.mixSampleRate},
        };
    }

    QJsonObject requestToJson(const SynthesisTaskRequest &request) {
        QJsonArray lyrics;
        for (const auto &note : request.lyricNotes) {
            lyrics.append(QJsonObject{
                {QStringLiteral("lyric"), note.lyric},
                {QStringLiteral("language"), note.language},
            });
        }
        QJsonArray pronunciations;
        for (const auto &note : request.pronunciationNotes) {
            pronunciations.append(QJsonObject{
                {QStringLiteral("pronunciation"), note.pronunciation},
                {QStringLiteral("language"), note.language},
                {QStringLiteral("syllableSliceStart"), note.syllableSliceStart ? QJsonValue(*note.syllableSliceStart) : QJsonValue(QJsonValue::Null)},
                {QStringLiteral("syllableSliceEnd"), note.syllableSliceEnd ? QJsonValue(*note.syllableSliceEnd) : QJsonValue(QJsonValue::Null)},
            });
        }
        auto score = scoreCommonToJson(request.score);
        QJsonObject parameters;
        for (auto it = request.score.parameters.cbegin(); it != request.score.parameters.cend(); ++it) {
            parameters.insert(it.key(), parameterToJson(it.value()));
        }
        score.insert(QStringLiteral("parameters"), parameters);
        QJsonArray requested;
        for (const auto &id : request.score.requestedParameters) {
            requested.append(id);
        }
        score.insert(QStringLiteral("requestedParameters"), requested);
        return {
            {QStringLiteral("type"), typeName(request.type)},
            {QStringLiteral("context"), contextToJson(request.context)},
            {QStringLiteral("lyrics"), lyrics},
            {QStringLiteral("pronunciations"), pronunciations},
            {QStringLiteral("score"), score},
        };
    }

    QByteArray encodeResult(const SynthesisTaskResult &result) {
        QJsonArray pronunciations;
        for (const auto &item : result.pronunciations) {
            QJsonArray candidates;
            for (const auto &candidate : item.candidates) {
                candidates.append(candidate);
            }
            pronunciations.append(QJsonObject{
                {QStringLiteral("pronunciation"), item.pronunciation},
                {QStringLiteral("candidates"), candidates},
            });
        }
        QJsonArray phonemeNotes;
        for (const auto &note : result.phonemes) {
            QJsonArray phonemes;
            for (const auto &phoneme : note) {
                phonemes.append(phonemeToJson(phoneme));
            }
            phonemeNotes.append(phonemes);
        }
        QJsonObject parameters;
        for (auto it = result.parameters.cbegin(); it != result.parameters.cend(); ++it) {
            parameters.insert(it.key(), parameterToJson(it.value()));
        }
        QJsonObject object;
        if (!pronunciations.isEmpty()) {
            object.insert(QStringLiteral("pronunciations"), pronunciations);
        }
        if (!phonemeNotes.isEmpty()) {
            object.insert(QStringLiteral("phonemes"), phonemeNotes);
        }
        if (!parameters.isEmpty()) {
            object.insert(QStringLiteral("parameters"), parameters);
        }
        return QCborValue::fromJsonValue(object).toCbor(QCborValue::UseFloat16 | QCborValue::UseIntegers);
    }

    bool decodeResult(const QByteArray &bytes, SynthesisTaskResult *result) {
        QCborParserError error;
        const auto value = QCborValue::fromCbor(bytes, &error);
        if (error.error != QCborError::NoError || !value.isMap()) {
            return false;
        }
        const auto object = value.toJsonValue().toObject();
        SynthesisTaskResult parsed;
        for (const auto &value : object.value(QStringLiteral("pronunciations")).toArray()) {
            const auto item = value.toObject();
            QStringList candidates;
            for (const auto &candidate : item.value(QStringLiteral("candidates")).toArray()) {
                candidates.append(candidate.toString());
            }
            parsed.pronunciations.append({
                item.value(QStringLiteral("pronunciation")).toString(),
                candidates,
            });
        }
        for (const auto &value : object.value(QStringLiteral("phonemes")).toArray()) {
            QList<SynthesisPhoneme> note;
            for (const auto &phoneme : value.toArray()) {
                note.append(phonemeFromJson(phoneme.toObject()));
            }
            parsed.phonemes.append(note);
        }
        const auto parameters = object.value(QStringLiteral("parameters")).toObject();
        for (auto it = parameters.constBegin(); it != parameters.constEnd(); ++it) {
            if (!it.value().isObject())
                return false;
            const auto parameter = parameterFromJson(it.value().toObject());
            if (!parameter)
                return false;
            parsed.parameters.insert(it.key(), *parameter);
        }
        *result = std::move(parsed);
        return true;
    }

    QByteArray digest(const QJsonObject &object) {
        const auto data = QCborValue::fromJsonValue(object).toCbor();
        const auto result = XXH3_128bits(data.data(), data.size());
        return QByteArray(reinterpret_cast<const char *>(&result), sizeof(result));
    }

    Api::V1::MultiSingerContext multiContext(const SynthesisContext &context) {
        Api::V1::MultiSingerContext result;
        result.arch = context.architectureId;
        if (!context.architectureExtra.isNull())
            result.archExtra = context.architectureExtra;
        for (const auto &singer : context.singers) {
            result.singers.append({singer.id, singer.extra.isNull() ? QJsonValue(QJsonValue::Undefined) : singer.extra});
        }
        return result;
    }

    Api::V1::SingleSingerContext singleContext(const SynthesisContext &context) {
        Api::V1::SingleSingerContext result;
        result.arch = context.architectureId;
        if (!context.architectureExtra.isNull())
            result.archExtra = context.architectureExtra;
        if (!context.singers.isEmpty()) {
            const auto &singer = context.singers.first();
            result.singer = {singer.id, singer.extra.isNull() ? QJsonValue(QJsonValue::Undefined) : singer.extra};
        }
        return result;
    }

    QList<Api::V1::ParameterNote> parameterNotes(const SynthesisScore &score) {
        QList<Api::V1::ParameterNote> result;
        for (const auto &note : score.notes) {
            Api::V1::ParameterNote converted;
            converted.position = {note.gap, note.duration};
            converted.cent = note.cent;
            converted.kind = note.slur ? QStringLiteral("slur") : QStringLiteral("normal");
            converted.pronunciation = note.pronunciation;
            converted.language = note.language;
            for (const auto &phoneme : note.phonemes) {
                converted.phonemes.append({phoneme.token, phoneme.onset, phoneme.language, phoneme.start});
            }
            result.append(converted);
        }
        return result;
    }

}
