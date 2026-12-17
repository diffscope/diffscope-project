// SPDX-FileCopyrightText: Team OpenVPI
// SPDX-License-Identifier: LGPL-3.0-or-later

#include "Dtos.h"

#include <cmath>
#include <limits>
#include <utility>

#include <QCoreApplication>
#include <QSet>

namespace Synth::Internal::Api::V1 {
namespace {

    QString translateError(const char *sourceText, const char *disambiguation = nullptr, int n = -1) {
        return QCoreApplication::translate("Synth::Internal::Api::Dtos", sourceText, disambiguation, n);
    }

    bool fail(QString *errorMessage, const QString &message) {
        if (errorMessage)
            *errorMessage = message;
        return false;
    }

    bool readObject(const QJsonValue &json, QJsonObject &object, QString *errorMessage) {
        if (!json.isObject())
            return fail(errorMessage, translateError(QT_TRANSLATE_NOOP("Synth::Internal::Api::Dtos", "Expected a JSON object")));
        object = json.toObject();
        return true;
    }

    bool requiredValue(const QJsonObject &object, const char *key, QJsonValue &value,
                       QString *errorMessage) {
        const QLatin1StringView keyView(key);
        const auto it = object.constFind(keyView);
        if (it == object.constEnd())
            return fail(errorMessage, translateError(QT_TRANSLATE_NOOP("Synth::Internal::Api::Dtos", "Missing required field '%1'")).arg(keyView));
        value = *it;
        return true;
    }

    bool readString(const QJsonObject &object, const char *key, QString &value,
                    QString *errorMessage) {
        QJsonValue json;
        if (!requiredValue(object, key, json, errorMessage))
            return false;
        if (!json.isString())
            return fail(errorMessage,
                        translateError(QT_TRANSLATE_NOOP("Synth::Internal::Api::Dtos", "Field '%1' must be a string")).arg(QLatin1StringView(key)));
        value = json.toString();
        return true;
    }

    bool readBool(const QJsonObject &object, const char *key, bool &value,
                  QString *errorMessage) {
        QJsonValue json;
        if (!requiredValue(object, key, json, errorMessage))
            return false;
        if (!json.isBool())
            return fail(errorMessage,
                        translateError(QT_TRANSLATE_NOOP("Synth::Internal::Api::Dtos", "Field '%1' must be a boolean")).arg(QLatin1StringView(key)));
        value = json.toBool();
        return true;
    }

    bool readNumber(const QJsonObject &object, const char *key, double &value,
                    QString *errorMessage) {
        QJsonValue json;
        if (!requiredValue(object, key, json, errorMessage))
            return false;
        if (!json.isDouble() || !std::isfinite(json.toDouble()))
            return fail(errorMessage,
                        translateError(QT_TRANSLATE_NOOP("Synth::Internal::Api::Dtos", "Field '%1' must be a finite number"))
                            .arg(QLatin1StringView(key)));
        value = json.toDouble();
        return true;
    }

    bool readInteger(const QJsonObject &object, const char *key, int &value,
                     QString *errorMessage) {
        double number{};
        if (!readNumber(object, key, number, errorMessage))
            return false;
        if (std::trunc(number) != number || number < std::numeric_limits<int>::min()
            || number > std::numeric_limits<int>::max()) {
            return fail(errorMessage,
                        translateError(QT_TRANSLATE_NOOP("Synth::Internal::Api::Dtos", "Field '%1' must be an integer")).arg(QLatin1StringView(key)));
        }
        value = static_cast<int>(number);
        return true;
    }

    bool readAny(const QJsonObject &object, const char *key, QJsonValue &value,
                 QString *errorMessage) {
        return requiredValue(object, key, value, errorMessage);
    }

    bool readStringListValue(const QJsonValue &json, QStringList &values, QString *errorMessage) {
        if (!json.isArray())
            return fail(errorMessage, translateError(QT_TRANSLATE_NOOP("Synth::Internal::Api::Dtos", "Expected an array of strings")));
        QStringList result;
        const auto array = json.toArray();
        result.reserve(array.size());
        for (const auto &item : array) {
            if (!item.isString())
                return fail(errorMessage, translateError(QT_TRANSLATE_NOOP("Synth::Internal::Api::Dtos", "Array item must be a string")));
            result.append(item.toString());
        }
        values = std::move(result);
        return true;
    }

    bool readStringList(const QJsonObject &object, const char *key, QStringList &values,
                        QString *errorMessage) {
        QJsonValue json;
        return requiredValue(object, key, json, errorMessage)
            && readStringListValue(json, values, errorMessage);
    }

    bool readDoubleListValue(const QJsonValue &json, QList<double> &values, QString *errorMessage) {
        if (!json.isArray())
            return fail(errorMessage, translateError(QT_TRANSLATE_NOOP("Synth::Internal::Api::Dtos", "Expected an array of numbers")));
        QList<double> result;
        const auto array = json.toArray();
        result.reserve(array.size());
        for (const auto &item : array) {
            if (!item.isDouble() || !std::isfinite(item.toDouble()))
                return fail(errorMessage, translateError(QT_TRANSLATE_NOOP("Synth::Internal::Api::Dtos", "Array item must be a finite number")));
            result.append(item.toDouble());
        }
        values = std::move(result);
        return true;
    }

    bool readDoubleList(const QJsonObject &object, const char *key, QList<double> &values,
                        QString *errorMessage) {
        QJsonValue json;
        return requiredValue(object, key, json, errorMessage)
            && readDoubleListValue(json, values, errorMessage);
    }

    template<typename T>
    bool readDto(const QJsonObject &object, const char *key, T &value, QString *errorMessage) {
        QJsonValue json;
        return requiredValue(object, key, json, errorMessage) && T::fromJson(json, value, errorMessage);
    }

    template<typename T, typename Reader>
    bool readOptional(const QJsonObject &object, const char *key, T &value, Reader reader, QString *errorMessage) {
        return !object.contains(QLatin1StringView(key)) || reader(object, key, value, errorMessage);
    }

    template<typename T, typename Reader>
    bool readOptional(const QJsonObject &object, const char *key, std::optional<T> &value, Reader reader, QString *errorMessage) {
        if (!object.contains(QLatin1StringView(key)))
            return true;
        T result{};
        if (!reader(object, key, result, errorMessage))
            return false;
        value = result;
        return true;
    }

    bool readObjectValue(const QJsonObject &object, const char *key, QJsonValue &value, QString *errorMessage) {
        return requiredValue(object, key, value, errorMessage)
            && (value.isObject() || fail(errorMessage, translateError(QT_TRANSLATE_NOOP("Synth::Internal::Api::Dtos", "Expected a JSON object"))));
    }

    bool readPositiveInteger(const QJsonObject &object, const char *key, int &value, QString *errorMessage) {
        return readInteger(object, key, value, errorMessage)
            && (value > 0 || fail(errorMessage, translateError(QT_TRANSLATE_NOOP("Synth::Internal::Api::Dtos", "Field '%1' must be positive")).arg(QLatin1StringView(key))));
    }

    bool readPositiveIntegerList(const QJsonObject &object, const char *key, QList<int> &values, QString *errorMessage) {
        QJsonValue json;
        if (!requiredValue(object, key, json, errorMessage))
            return false;
        const auto invalid = [&] {
            return fail(errorMessage, translateError(QT_TRANSLATE_NOOP("Synth::Internal::Api::Dtos", "Expected an array of numbers")));
        };
        if (!json.isArray())
            return invalid();
        for (const auto &item : json.toArray()) {
            const int value = item.toInt();
            if (value <= 0)
                return invalid();
            values.append(value);
        }
        return true;
    }

    QJsonArray integerListToJson(const QList<int> &values) {
        QJsonArray result;
        for (int value : values)
            result.append(value);
        return result;
    }

    template<typename T>
    bool readDtoListValue(const QJsonValue &json, QList<T> &values, QString *errorMessage) {
        if (!json.isArray())
            return fail(errorMessage, translateError(QT_TRANSLATE_NOOP("Synth::Internal::Api::Dtos", "Expected a JSON array")));
        QList<T> result;
        const auto array = json.toArray();
        result.reserve(array.size());
        for (qsizetype i = 0; i < array.size(); ++i) {
            T item;
            QString nestedError;
            if (!T::fromJson(array.at(i), item, &nestedError))
                return fail(errorMessage, translateError(QT_TRANSLATE_NOOP("Synth::Internal::Api::Dtos", "Invalid array item %L1: %2")).arg(i + 1).arg(nestedError));
            result.append(std::move(item));
        }
        values = std::move(result);
        return true;
    }

    template<typename T>
    bool readDtoList(const QJsonObject &object, const char *key, QList<T> &values,
                     QString *errorMessage) {
        QJsonValue json;
        return requiredValue(object, key, json, errorMessage)
            && readDtoListValue(json, values, errorMessage);
    }

    template<typename T>
    bool readDtoMapValue(const QJsonValue &json, QMap<QString, T> &values, QString *errorMessage) {
        if (!json.isObject())
            return fail(errorMessage, translateError(QT_TRANSLATE_NOOP("Synth::Internal::Api::Dtos", "Expected an open JSON object map")));
        QMap<QString, T> result;
        const auto object = json.toObject();
        for (auto it = object.constBegin(); it != object.constEnd(); ++it) {
            T item;
            QString nestedError;
            if (!T::fromJson(*it, item, &nestedError)) {
                return fail(errorMessage,
                            translateError(QT_TRANSLATE_NOOP("Synth::Internal::Api::Dtos", "Invalid map value '%1': %2")).arg(it.key(), nestedError));
            }
            result.insert(it.key(), std::move(item));
        }
        values = std::move(result);
        return true;
    }

    template<typename T>
    bool readDtoMap(const QJsonObject &object, const char *key, QMap<QString, T> &values,
                    QString *errorMessage) {
        QJsonValue json;
        return requiredValue(object, key, json, errorMessage)
            && readDtoMapValue(json, values, errorMessage);
    }

    QJsonArray stringListToJson(const QStringList &values) {
        QJsonArray array;
        for (const auto &value : values)
            array.append(value);
        return array;
    }

    QJsonArray doubleListToJson(const QList<double> &values) {
        QJsonArray array;
        for (double value : values)
            array.append(value);
        return array;
    }

    template<typename T>
    QJsonArray dtoListToJson(const QList<T> &values) {
        QJsonArray array;
        for (const auto &value : values)
            array.append(value.toJson());
        return array;
    }

    template<typename T>
    QJsonObject dtoMapToJson(const QMap<QString, T> &values) {
        QJsonObject object;
        for (auto it = values.cbegin(); it != values.cend(); ++it)
            object.insert(it.key(), it.value().toJson());
        return object;
    }

    bool validateMix(const MultiSingerContext &context, const MixInput &mix,
                     QString *errorMessage) {
        const qsizetype expectedColumns = context.singers.size() - 1;
        if (expectedColumns > 0 && mix.weights.isEmpty())
            return fail(errorMessage, translateError(QT_TRANSLATE_NOOP("Synth::Internal::Api::Dtos", "Mix must be an array of arrays")));
        for (qsizetype rowIndex = 0; rowIndex < mix.weights.size(); ++rowIndex) {
            const auto &row = mix.weights.at(rowIndex);
            if (row.size() != expectedColumns) {
                return fail(errorMessage,
                            translateError(QT_TRANSLATE_N_NOOP("Synth::Internal::Api::Dtos", "Mix row %L1 must contain exactly %Ln value(s)"), nullptr, static_cast<int>(expectedColumns))
                                .arg(rowIndex + 1));
            }
            double sum{};
            for (double value : row)
                sum += value;
            if (sum > 1.0 + 1e-12) {
                return fail(errorMessage,
                            translateError(QT_TRANSLATE_NOOP("Synth::Internal::Api::Dtos", "Mix row %L1 must have a sum no greater than 1"))
                                .arg(rowIndex + 1));
            }
        }
        return true;
    }

} // namespace

QJsonValue ApplicationApiVersion::toJson() const {
    return QJsonObject{{QStringLiteral("major"), major}, {QStringLiteral("minor"), minor}};
}

bool ApplicationApiVersion::fromJson(const QJsonValue &json, ApplicationApiVersion &value, QString *errorMessage) {
    QJsonObject object;
    ApplicationApiVersion result;
    if (!readObject(json, object, errorMessage)
        || !readInteger(object, "major", result.major, errorMessage)
        || !readInteger(object, "minor", result.minor, errorMessage))
        return false;
    value = result;
    return true;
}

QJsonValue ServerCapabilities::toJson() const {
    QJsonObject object{{QStringLiteral("synthesis"), synthesis},
                       {QStringLiteral("extraction"), extraction},
                       {QStringLiteral("streaming"), streaming}};
    object.insert(QStringLiteral("media"), media);
    return object;
}

bool ServerCapabilities::fromJson(const QJsonValue &json, ServerCapabilities &value, QString *errorMessage) {
    QJsonObject object;
    ServerCapabilities result;
    if (!readObject(json, object, errorMessage)
        || !readBool(object, "synthesis", result.synthesis, errorMessage)
        || !readBool(object, "extraction", result.extraction, errorMessage)
        || !readBool(object, "streaming", result.streaming, errorMessage)
        || !readOptional(object, "media", result.media, readObjectValue, errorMessage))
        return false;
    value = std::move(result);
    return true;
}

QJsonValue ApplicationInfoResponse::toJson() const {
    QJsonObject object{{QStringLiteral("apiVersion"), apiVersion.toJson()},
                       {QStringLiteral("capabilities"), capabilities.toJson()}};
    object.insert(QStringLiteral("server"), server);
    return object;
}

bool ApplicationInfoResponse::fromJson(const QJsonValue &json, ApplicationInfoResponse &value,
                                       QString *errorMessage) {
    QJsonObject object;
    ApplicationInfoResponse result;
    if (!readObject(json, object, errorMessage)
        || !readDto(object, "apiVersion", result.apiVersion, errorMessage)
        || !readDto(object, "capabilities", result.capabilities, errorMessage)
        || !readOptional(object, "server", result.server, readObjectValue, errorMessage))
        return false;
    value = std::move(result);
    return true;
}

QJsonValue ParameterPresentation::toJson() const {
    QJsonObject object{{QStringLiteral("showBaseline"), showBaseline},
                       {QStringLiteral("fillMode"), fillMode},
                       {QStringLiteral("fallbackOnDefaultValue"), fallbackOnDefaultValue},
                       {QStringLiteral("displayValuePrefix"), displayValuePrefix},
                       {QStringLiteral("displayValueSuffix"), displayValueSuffix},
                       {QStringLiteral("displayValueDecimalPlaces"), displayValueDecimalPlaces}};
    if (baselineValue)
        object.insert(QStringLiteral("baselineValue"), *baselineValue);
    object.insert(QStringLiteral("displayValueMappingExpression"), displayValueMappingExpression);
    object.insert(QStringLiteral("displayValueInverseMappingExpression"), displayValueInverseMappingExpression);
    return object;
}

bool ParameterPresentation::fromJson(const QJsonValue &json, ParameterPresentation &value, QString *errorMessage) {
    QJsonObject object;
    ParameterPresentation result;
    if (!readObject(json, object, errorMessage)
        || !readOptional(object, "showBaseline", result.showBaseline, readBool, errorMessage)
        || !readOptional(object, "baselineValue", result.baselineValue, readNumber, errorMessage)
        || !readOptional(object, "fillMode", result.fillMode, readString, errorMessage)
        || !readOptional(object, "fallbackOnDefaultValue", result.fallbackOnDefaultValue, readBool, errorMessage)
        || !readOptional(object, "displayValueMappingExpression", result.displayValueMappingExpression, readAny, errorMessage)
        || !readOptional(object, "displayValueInverseMappingExpression", result.displayValueInverseMappingExpression, readAny, errorMessage)
        || !readOptional(object, "displayValuePrefix", result.displayValuePrefix, readString, errorMessage)
        || !readOptional(object, "displayValueSuffix", result.displayValueSuffix, readString, errorMessage)
        || !readOptional(object, "displayValueDecimalPlaces", result.displayValueDecimalPlaces, readInteger, errorMessage))
        return false;
    if ((result.baselineValue && (*result.baselineValue < 0 || *result.baselineValue > 1))
        || result.displayValueDecimalPlaces < 0
        || !QStringList{QStringLiteral("no"), QStringLiteral("top"), QStringLiteral("bottom"), QStringLiteral("baseline")}.contains(result.fillMode))
        return fail(errorMessage, translateError(QT_TRANSLATE_NOOP("Synth::Internal::Api::Dtos", "Invalid parameter display metadata")));
    value = std::move(result);
    return true;
}

QJsonValue ParameterDefinition::toJson() const {
    return QJsonObject{{QStringLiteral("id"), id},
                       {QStringLiteral("name"), name},
                       {QStringLiteral("defaultValue"), defaultValue},
                       {QStringLiteral("presentation"), presentation.toJson()}};
}

bool ParameterDefinition::fromJson(const QJsonValue &json, ParameterDefinition &value, QString *errorMessage) {
    QJsonObject object;
    ParameterDefinition result;
    if (!readObject(json, object, errorMessage)
        || !readString(object, "id", result.id, errorMessage)
        || !readString(object, "name", result.name, errorMessage)
        || !readNumber(object, "defaultValue", result.defaultValue, errorMessage)
        || !readOptional(object, "presentation", result.presentation, readDto<ParameterPresentation>, errorMessage))
        return false;
    if (result.id.isEmpty() || result.defaultValue < 0 || result.defaultValue > 1)
        return fail(errorMessage, translateError(QT_TRANSLATE_NOOP("Synth::Internal::Api::Dtos", "Invalid parameter display metadata")));
    value = std::move(result);
    return true;
}

QJsonValue ParameterPipelineMetadata::toJson() const {
    QJsonObject object{{QStringLiteral("type"), type == Direct ? QStringLiteral("direct") : QStringLiteral("indirect")}};
    if (type == Indirect) {
        object.insert(QStringLiteral("dependsOn"), stringListToJson(dependsOn));
        object.insert(QStringLiteral("retakeMode"), retakeMode);
    }
    return object;
}

bool ParameterPipelineMetadata::fromJson(const QJsonValue &json, ParameterPipelineMetadata &value, QString *errorMessage) {
    QJsonObject object;
    QString type;
    ParameterPipelineMetadata result;
    if (!readObject(json, object, errorMessage) || !readString(object, "type", type, errorMessage))
        return false;
    if (type == QStringLiteral("indirect")) {
        result.type = Indirect;
        if (!readStringList(object, "dependsOn", result.dependsOn, errorMessage)
            || !readString(object, "retakeMode", result.retakeMode, errorMessage))
            return false;
        if (result.retakeMode != QStringLiteral("full") && result.retakeMode != QStringLiteral("range"))
            return fail(errorMessage, translateError(QT_TRANSLATE_NOOP("Synth::Internal::Api::Dtos", "Invalid parameter retake mode")));
    } else if (type != QStringLiteral("direct")) {
        return fail(errorMessage, translateError(QT_TRANSLATE_NOOP("Synth::Internal::Api::Dtos", "Unknown architecture parameter type '%1'")).arg(type));
    }
    value = std::move(result);
    return true;
}

QJsonValue ArchitectureMetadata::toJson() const {
    QJsonObject object{{QStringLiteral("id"), id}, {QStringLiteral("name"), name},
                       {QStringLiteral("parameters"), dtoListToJson(parameters)},
                       {QStringLiteral("defaultArchExtra"), defaultArchExtra}};
    object.insert(QStringLiteral("archExtraSchema"), archExtraSchema);
    return object;
}

bool ArchitectureMetadata::fromJson(const QJsonValue &json, ArchitectureMetadata &value, QString *errorMessage) {
    QJsonObject object;
    ArchitectureMetadata result;
    if (!readObject(json, object, errorMessage) || !readString(object, "id", result.id, errorMessage)
        || !readString(object, "name", result.name, errorMessage)
        || !readDtoList(object, "parameters", result.parameters, errorMessage)
        || !readAny(object, "defaultArchExtra", result.defaultArchExtra, errorMessage)
        || !readOptional(object, "archExtraSchema", result.archExtraSchema, readObjectValue, errorMessage))
        return false;
    QSet<QString> ids;
    for (const auto &parameter : std::as_const(result.parameters)) {
        if (ids.contains(parameter.id))
            return fail(errorMessage, translateError(QT_TRANSLATE_NOOP("Synth::Internal::Api::Dtos", "Invalid parameter display metadata")));
        ids.insert(parameter.id);
    }
    value = std::move(result);
    return true;
}

QJsonValue ArchitectureMetadataList::toJson() const { return QJsonObject{{QStringLiteral("items"), dtoListToJson(items)}}; }

bool ArchitectureMetadataList::fromJson(const QJsonValue &json, ArchitectureMetadataList &value, QString *errorMessage) {
    QJsonObject object;
    return readObject(json, object, errorMessage) && readDtoList(object, "items", value.items, errorMessage);
}

QJsonValue GroupLanguageInfo::toJson() const {
    return QJsonObject{{QStringLiteral("name"), name}, {QStringLiteral("defaultLyric"), defaultLyric},
                       {QStringLiteral("pronunciationMode"), pronunciationMode}, {QStringLiteral("phonemeMode"), phonemeMode}};
}

bool GroupLanguageInfo::fromJson(const QJsonValue &json, GroupLanguageInfo &value, QString *errorMessage) {
    QJsonObject object;
    GroupLanguageInfo result;
    if (!readObject(json, object, errorMessage) || !readString(object, "name", result.name, errorMessage)
        || !readString(object, "defaultLyric", result.defaultLyric, errorMessage)
        || !readString(object, "pronunciationMode", result.pronunciationMode, errorMessage)
        || !readString(object, "phonemeMode", result.phonemeMode, errorMessage))
        return false;
    if ((result.pronunciationMode != QStringLiteral("full") && result.pronunciationMode != QStringLiteral("skip"))
        || !QStringList{QStringLiteral("full"), QStringLiteral("token_only"), QStringLiteral("skip")}.contains(result.phonemeMode))
        return fail(errorMessage, translateError(QT_TRANSLATE_NOOP("Synth::Internal::Api::Dtos", "Invalid language conversion mode")));
    value = std::move(result);
    return true;
}

QJsonValue GroupMetadata::toJson() const {
    QJsonObject object{{QStringLiteral("id"), id}, {QStringLiteral("arch"), arch},
                       {QStringLiteral("languages"), dtoMapToJson(languages)}, {QStringLiteral("durationMode"), durationMode},
                       {QStringLiteral("parameterPipeline"), dtoMapToJson(parameterPipeline)},
                       {QStringLiteral("audioDependencies"), stringListToJson(audioDependencies)},
                       {QStringLiteral("mixable"), mixable}, {QStringLiteral("archSpecificInfo"), archSpecificInfo}};
    object.insert(QStringLiteral("outputAudio"), outputAudio);
    return object;
}

bool GroupMetadata::fromJson(const QJsonValue &json, GroupMetadata &value, QString *errorMessage) {
    QJsonObject object;
    GroupMetadata result;
    if (!readObject(json, object, errorMessage) || !readString(object, "id", result.id, errorMessage)
        || !readString(object, "arch", result.arch, errorMessage)
        || !readDtoMap(object, "languages", result.languages, errorMessage)
        || !readString(object, "durationMode", result.durationMode, errorMessage)
        || !readDtoMap(object, "parameterPipeline", result.parameterPipeline, errorMessage)
        || !readStringList(object, "audioDependencies", result.audioDependencies, errorMessage)
        || !readBool(object, "mixable", result.mixable, errorMessage)
        || !readAny(object, "archSpecificInfo", result.archSpecificInfo, errorMessage)
        || !readOptional(object, "outputAudio", result.outputAudio, readObjectValue, errorMessage))
        return false;
    if (result.durationMode != QStringLiteral("full") && result.durationMode != QStringLiteral("skip"))
        return fail(errorMessage, translateError(QT_TRANSLATE_NOOP("Synth::Internal::Api::Dtos", "Invalid duration mode")));
    value = std::move(result);
    return true;
}

QJsonValue GroupMetadataList::toJson() const { return QJsonObject{{QStringLiteral("items"), dtoListToJson(items)}}; }

bool GroupMetadataList::fromJson(const QJsonValue &json, GroupMetadataList &value, QString *errorMessage) {
    QJsonObject object;
    return readObject(json, object, errorMessage) && readDtoList(object, "items", value.items, errorMessage);
}

QJsonValue SingerInfo::toJson() const {
    QJsonObject object{{QStringLiteral("id"), id},
                       {QStringLiteral("name"), name},
                       {QStringLiteral("arch"), arch},
                       {QStringLiteral("group"), group},
                       {QStringLiteral("defaultLanguage"), defaultLanguage},
                       {QStringLiteral("archSpecificInfo"), archSpecificInfo},
                       {QStringLiteral("defaultExtra"), defaultExtra}};
    object.insert(QStringLiteral("extraSchema"), extraSchema);
    return object;
}

bool SingerInfo::fromJson(const QJsonValue &json, SingerInfo &value, QString *errorMessage) {
    QJsonObject object;
    SingerInfo result;
    if (!readObject(json, object, errorMessage) || !readString(object, "id", result.id, errorMessage)
        || !readString(object, "name", result.name, errorMessage)
        || !readString(object, "arch", result.arch, errorMessage)
        || !readString(object, "group", result.group, errorMessage)
        || !readString(object, "defaultLanguage", result.defaultLanguage, errorMessage)
        || !readAny(object, "archSpecificInfo", result.archSpecificInfo, errorMessage)
        || !readAny(object, "defaultExtra", result.defaultExtra, errorMessage)
        || !readOptional(object, "extraSchema", result.extraSchema, readObjectValue, errorMessage))
        return false;
    value = std::move(result);
    return true;
}

QJsonValue SingerInfoList::toJson() const { return QJsonObject{{QStringLiteral("items"), dtoListToJson(items)}}; }

bool SingerInfoList::fromJson(const QJsonValue &json, SingerInfoList &value, QString *errorMessage) {
    QJsonObject object;
    return readObject(json, object, errorMessage) && readDtoList(object, "items", value.items, errorMessage);
}

#define SYNTH_SIMPLE_STRING_DTO(Type, Member, Key)                                                                      \
    QJsonValue Type::toJson() const { return QJsonObject{{QStringLiteral(Key), Member}}; }                              \
    bool Type::fromJson(const QJsonValue &json, Type &value, QString *errorMessage) {                                   \
        QJsonObject object;                                                                                             \
        Type result;                                                                                                    \
        if (!readObject(json, object, errorMessage)                                                                     \
            || !readString(object, Key, result.Member, errorMessage))                                                   \
            return false;                                                                                               \
        value = std::move(result);                                                                                      \
        return true;                                                                                                    \
    }

SYNTH_SIMPLE_STRING_DTO(EnvTagOutput, envTag, "envTag")
SYNTH_SIMPLE_STRING_DTO(AudioOutput, audioUrl, "audioUrl")

#undef SYNTH_SIMPLE_STRING_DTO

QJsonValue SingerAvatarResponse::toJson() const {
    return QJsonObject{{QStringLiteral("avatarUrl"), avatarUrl.isEmpty() ? QJsonValue() : QJsonValue(avatarUrl)}};
}

bool SingerAvatarResponse::fromJson(const QJsonValue &json, SingerAvatarResponse &value, QString *errorMessage) {
    QJsonObject object;
    if (!readObject(json, object, errorMessage))
        return false;
    if (object.value(QStringLiteral("avatarUrl")).isNull()) {
        value = {};
        return true;
    }
    return readString(object, "avatarUrl", value.avatarUrl, errorMessage);
}

QJsonValue SingerBackgroundResponse::toJson() const {
    return QJsonObject{{QStringLiteral("backgroundUrl"), backgroundUrl.isEmpty() ? QJsonValue() : QJsonValue(backgroundUrl)}};
}

bool SingerBackgroundResponse::fromJson(const QJsonValue &json, SingerBackgroundResponse &value, QString *errorMessage) {
    QJsonObject object;
    if (!readObject(json, object, errorMessage))
        return false;
    if (object.value(QStringLiteral("backgroundUrl")).isNull()) {
        value = {};
        return true;
    }
    return readString(object, "backgroundUrl", value.backgroundUrl, errorMessage);
}

QJsonValue EnvTagResponse::toJson() const {
    return QJsonObject{{QStringLiteral("output"), output.toJson()}};
}

bool EnvTagResponse::fromJson(const QJsonValue &json, EnvTagResponse &value, QString *errorMessage) {
    QJsonObject object;
    return readObject(json, object, errorMessage) && readDto(object, "output", value.output, errorMessage);
}

QJsonValue SingerDemoAudio::toJson() const {
    return QJsonObject{{QStringLiteral("name"), name}, {QStringLiteral("audioUrl"), audioUrl}};
}

bool SingerDemoAudio::fromJson(const QJsonValue &json, SingerDemoAudio &value,
                               QString *errorMessage) {
    QJsonObject object;
    SingerDemoAudio result;
    if (!readObject(json, object, errorMessage) || !readString(object, "name", result.name, errorMessage)
        || !readString(object, "audioUrl", result.audioUrl, errorMessage))
        return false;
    value = std::move(result);
    return true;
}

QJsonValue SingerDemoAudioList::toJson() const { return QJsonObject{{QStringLiteral("items"), dtoListToJson(items)}}; }

bool SingerDemoAudioList::fromJson(const QJsonValue &json, SingerDemoAudioList &value,
                                   QString *errorMessage) {
    QJsonObject object;
    return readObject(json, object, errorMessage) && readDtoList(object, "items", value.items, errorMessage);
}

QJsonValue Singer::toJson() const {
    QJsonObject object{{QStringLiteral("id"), id}};
    object.insert(QStringLiteral("extra"), extra);
    return object;
}

bool Singer::fromJson(const QJsonValue &json, Singer &value, QString *errorMessage) {
    QJsonObject object;
    Singer result;
    if (!readObject(json, object, errorMessage) || !readString(object, "id", result.id, errorMessage))
        return false;
    result.extra = object.value(QStringLiteral("extra"));
    value = std::move(result);
    return true;
}

QJsonValue SingleSingerContext::toJson() const {
    QJsonObject object{{QStringLiteral("arch"), arch},
                       {QStringLiteral("singer"), singer.toJson()}};
    object.insert(QStringLiteral("archExtra"), archExtra);
    return object;
}

bool SingleSingerContext::fromJson(const QJsonValue &json, SingleSingerContext &value,
                                   QString *errorMessage) {
    QJsonObject object;
    SingleSingerContext result;
    if (!readObject(json, object, errorMessage) || !readString(object, "arch", result.arch, errorMessage)
        || !readDto(object, "singer", result.singer, errorMessage))
        return false;
    result.archExtra = object.value(QStringLiteral("archExtra"));
    value = std::move(result);
    return true;
}

QJsonValue MultiSingerContext::toJson() const {
    QJsonObject object{{QStringLiteral("arch"), arch},
                       {QStringLiteral("singers"), dtoListToJson(singers)}};
    object.insert(QStringLiteral("archExtra"), archExtra);
    return object;
}

bool MultiSingerContext::fromJson(const QJsonValue &json, MultiSingerContext &value,
                                  QString *errorMessage) {
    QJsonObject object;
    MultiSingerContext result;
    if (!readObject(json, object, errorMessage) || !readString(object, "arch", result.arch, errorMessage)
        || !readDtoList(object, "singers", result.singers, errorMessage))
        return false;
    if (result.singers.isEmpty())
        return fail(errorMessage, translateError(QT_TRANSLATE_NOOP("Synth::Internal::Api::Dtos", "Field 'singers' must contain at least one item")));
    result.archExtra = object.value(QStringLiteral("archExtra"));
    value = std::move(result);
    return true;
}

QJsonValue EnvTagRequest::toJson() const {
    return QJsonObject{{QStringLiteral("context"), context.toJson()}};
}

bool EnvTagRequest::fromJson(const QJsonValue &json, EnvTagRequest &value, QString *errorMessage) {
    QJsonObject object;
    EnvTagRequest result;
    if (!readObject(json, object, errorMessage) || !readDto(object, "context", result.context, errorMessage))
        return false;
    value = std::move(result);
    return true;
}

QJsonValue Lyric::toJson() const {
    return QJsonObject{{QStringLiteral("lyric"), lyric}, {QStringLiteral("language"), language}};
}

bool Lyric::fromJson(const QJsonValue &json, Lyric &value, QString *errorMessage) {
    QJsonObject object;
    Lyric result;
    if (!readObject(json, object, errorMessage) || !readString(object, "lyric", result.lyric, errorMessage)
        || !readString(object, "language", result.language, errorMessage))
        return false;
    value = std::move(result);
    return true;
}

QJsonValue PronunciationInput::toJson() const {
    return QJsonObject{{QStringLiteral("notes"), dtoListToJson(notes)}};
}

bool PronunciationInput::fromJson(const QJsonValue &json, PronunciationInput &value,
                                  QString *errorMessage) {
    QJsonObject object;
    PronunciationInput result;
    if (!readObject(json, object, errorMessage) || !readDtoList(object, "notes", result.notes, errorMessage))
        return false;
    value = std::move(result);
    return true;
}

QJsonValue PronunciationRequest::toJson() const {
    return QJsonObject{{QStringLiteral("context"), context.toJson()},
                       {QStringLiteral("input"), input.toJson()}};
}

bool PronunciationRequest::fromJson(const QJsonValue &json, PronunciationRequest &value,
                                    QString *errorMessage) {
    QJsonObject object;
    PronunciationRequest result;
    if (!readObject(json, object, errorMessage)
        || !readDto(object, "context", result.context, errorMessage)
        || !readDto(object, "input", result.input, errorMessage))
        return false;
    value = std::move(result);
    return true;
}

QJsonValue PronunciationNote::toJson() const {
    return QJsonObject{{QStringLiteral("pronunciation"), pronunciation},
                       {QStringLiteral("language"), language},
                       {QStringLiteral("syllableSliceStart"), syllableSliceStart ? QJsonValue(*syllableSliceStart) : QJsonValue(QJsonValue::Null)},
                       {QStringLiteral("syllableSliceEnd"), syllableSliceEnd ? QJsonValue(*syllableSliceEnd) : QJsonValue(QJsonValue::Null)}};
}

bool PronunciationNote::fromJson(const QJsonValue &json, PronunciationNote &value,
                                 QString *errorMessage) {
    QJsonObject object;
    PronunciationNote result;
    if (!readObject(json, object, errorMessage)
        || !readString(object, "pronunciation", result.pronunciation, errorMessage)
        || !readString(object, "language", result.language, errorMessage))
        return false;
    for (const auto &[key, target] : {std::pair{"syllableSliceStart", &result.syllableSliceStart}, std::pair{"syllableSliceEnd", &result.syllableSliceEnd}}) {
        if (object.value(QLatin1StringView(key)).isNull() || !object.contains(QLatin1StringView(key)))
            continue;
        int endpoint{};
        if (!readInteger(object, key, endpoint, errorMessage))
            return false;
        *target = endpoint;
    }
    value = std::move(result);
    return true;
}

QJsonValue PhonemeInput::toJson() const {
    return QJsonObject{{QStringLiteral("notes"), dtoListToJson(notes)}};
}

bool PhonemeInput::fromJson(const QJsonValue &json, PhonemeInput &value, QString *errorMessage) {
    QJsonObject object;
    PhonemeInput result;
    if (!readObject(json, object, errorMessage) || !readDtoList(object, "notes", result.notes, errorMessage))
        return false;
    value = std::move(result);
    return true;
}

QJsonValue PhonemeRequest::toJson() const {
    return QJsonObject{{QStringLiteral("context"), context.toJson()},
                       {QStringLiteral("input"), input.toJson()}};
}

bool PhonemeRequest::fromJson(const QJsonValue &json, PhonemeRequest &value,
                              QString *errorMessage) {
    QJsonObject object;
    PhonemeRequest result;
    if (!readObject(json, object, errorMessage)
        || !readDto(object, "context", result.context, errorMessage)
        || !readDto(object, "input", result.input, errorMessage))
        return false;
    value = std::move(result);
    return true;
}

QJsonValue NotePosition::toJson() const {
    return QJsonObject{{QStringLiteral("gap"), gap}, {QStringLiteral("duration"), duration}};
}

bool NotePosition::fromJson(const QJsonValue &json, NotePosition &value, QString *errorMessage) {
    QJsonObject object;
    NotePosition result;
    if (!readObject(json, object, errorMessage) || !readNumber(object, "gap", result.gap, errorMessage)
        || !readNumber(object, "duration", result.duration, errorMessage))
        return false;
    if (result.gap < 0 || result.duration < 0)
        return fail(errorMessage, translateError(QT_TRANSLATE_NOOP("Synth::Internal::Api::Dtos", "Note position values must be non-negative")));
    value = result;
    return true;
}

QJsonValue DurationInputPhoneme::toJson() const {
    return QJsonObject{{QStringLiteral("token"), token},
                       {QStringLiteral("onset"), onset},
                       {QStringLiteral("language"), language}};
}

bool DurationInputPhoneme::fromJson(const QJsonValue &json, DurationInputPhoneme &value,
                                    QString *errorMessage) {
    QJsonObject object;
    DurationInputPhoneme result;
    if (!readObject(json, object, errorMessage) || !readString(object, "token", result.token, errorMessage)
        || !readBool(object, "onset", result.onset, errorMessage)
        || !readString(object, "language", result.language, errorMessage))
        return false;
    value = std::move(result);
    return true;
}

QJsonValue DurationNote::toJson() const {
    return QJsonObject{{QStringLiteral("position"), position.toJson()},
                       {QStringLiteral("cent"), cent},
                       {QStringLiteral("kind"), kind},
                       {QStringLiteral("pronunciation"), pronunciation},
                       {QStringLiteral("language"), language},
                       {QStringLiteral("phonemes"), dtoListToJson(phonemes)}};
}

bool DurationNote::fromJson(const QJsonValue &json, DurationNote &value, QString *errorMessage) {
    QJsonObject object;
    DurationNote result;
    if (!readObject(json, object, errorMessage)
        || !readDto(object, "position", result.position, errorMessage)
        || !readInteger(object, "cent", result.cent, errorMessage)
        || !readString(object, "kind", result.kind, errorMessage)
        || !readString(object, "pronunciation", result.pronunciation, errorMessage)
        || !readString(object, "language", result.language, errorMessage)
        || !readDtoList(object, "phonemes", result.phonemes, errorMessage))
        return false;
    if (result.cent < 0 || result.cent > 12800)
        return fail(errorMessage, translateError(QT_TRANSLATE_NOOP("Synth::Internal::Api::Dtos", "Field 'cent' must be in [0, 12800]")));
    if (result.kind != QStringLiteral("normal") && result.kind != QStringLiteral("slur"))
        return fail(errorMessage, translateError(QT_TRANSLATE_NOOP("Synth::Internal::Api::Dtos", "Invalid note kind")));
    if (result.kind == QStringLiteral("slur") && (!result.phonemes.isEmpty() || result.position.gap != 0))
        return fail(errorMessage, translateError(QT_TRANSLATE_NOOP("Synth::Internal::Api::Dtos", "Slur notes must have no phonemes and no gap")));
    value = std::move(result);
    return true;
}

QJsonValue MixInput::toJson() const {
    QJsonArray result;
    for (const auto &row : weights)
        result.append(doubleListToJson(row));
    return QJsonObject{{QStringLiteral("weights"), result}, {QStringLiteral("sampleRate"), sampleRate}};
}

bool MixInput::fromJson(const QJsonValue &json, MixInput &value, QString *errorMessage) {
    QJsonObject object;
    QJsonValue weights;
    MixInput result;
    if (!readObject(json, object, errorMessage)
        || !requiredValue(object, "weights", weights, errorMessage)
        || !readNumber(object, "sampleRate", result.sampleRate, errorMessage))
        return false;
    if (!weights.isArray())
        return fail(errorMessage, translateError(QT_TRANSLATE_NOOP("Synth::Internal::Api::Dtos", "Mix must be an array of arrays")));
    if (result.sampleRate <= 0)
        return fail(errorMessage, translateError(QT_TRANSLATE_NOOP("Synth::Internal::Api::Dtos", "Field '%1' must be positive")).arg(QStringLiteral("sampleRate")));
    for (const auto &rowValue : weights.toArray()) {
        QList<double> row;
        if (!readDoubleListValue(rowValue, row, errorMessage))
            return false;
        for (double item : row) {
            if (item < 0 || item > 1)
                return fail(errorMessage, translateError(QT_TRANSLATE_NOOP("Synth::Internal::Api::Dtos", "Mix values must be in [0, 1]")));
        }
        result.weights.append(std::move(row));
    }
    value = std::move(result);
    return true;
}

QJsonValue DurationInput::toJson() const {
    return QJsonObject{{QStringLiteral("pieceDuration"), pieceDuration},
                       {QStringLiteral("notes"), dtoListToJson(notes)},
                       {QStringLiteral("mix"), mix.toJson()}};
}

bool DurationInput::fromJson(const QJsonValue &json, DurationInput &value, QString *errorMessage) {
    QJsonObject object;
    DurationInput result;
    if (!readObject(json, object, errorMessage)
        || !readNumber(object, "pieceDuration", result.pieceDuration, errorMessage)
        || !readDtoList(object, "notes", result.notes, errorMessage)
        || !readDto(object, "mix", result.mix, errorMessage))
        return false;
    if (result.pieceDuration < 0)
        return fail(errorMessage, translateError(QT_TRANSLATE_NOOP("Synth::Internal::Api::Dtos", "Duration and sample-rate constraints were violated")));
    value = std::move(result);
    return true;
}

QJsonValue DurationRequest::toJson() const {
    return QJsonObject{{QStringLiteral("context"), context.toJson()},
                       {QStringLiteral("input"), input.toJson()}};
}

bool DurationRequest::fromJson(const QJsonValue &json, DurationRequest &value,
                               QString *errorMessage) {
    QJsonObject object;
    DurationRequest result;
    if (!readObject(json, object, errorMessage)
        || !readDto(object, "context", result.context, errorMessage)
        || !readDto(object, "input", result.input, errorMessage)
        || !validateMix(result.context, result.input.mix, errorMessage))
        return false;
    value = std::move(result);
    return true;
}

QJsonValue ParameterInputPhoneme::toJson() const {
    return QJsonObject{{QStringLiteral("token"), token},
                       {QStringLiteral("onset"), onset},
                       {QStringLiteral("language"), language},
                       {QStringLiteral("start"), start}};
}

bool ParameterInputPhoneme::fromJson(const QJsonValue &json, ParameterInputPhoneme &value,
                                     QString *errorMessage) {
    QJsonObject object;
    ParameterInputPhoneme result;
    if (!readObject(json, object, errorMessage) || !readString(object, "token", result.token, errorMessage)
        || !readBool(object, "onset", result.onset, errorMessage)
        || !readString(object, "language", result.language, errorMessage)
        || !readNumber(object, "start", result.start, errorMessage))
        return false;
    value = std::move(result);
    return true;
}

QJsonValue ParameterNote::toJson() const {
    return QJsonObject{{QStringLiteral("position"), position.toJson()},
                       {QStringLiteral("cent"), cent},
                       {QStringLiteral("kind"), kind},
                       {QStringLiteral("pronunciation"), pronunciation},
                       {QStringLiteral("language"), language},
                       {QStringLiteral("phonemes"), dtoListToJson(phonemes)}};
}

bool ParameterNote::fromJson(const QJsonValue &json, ParameterNote &value,
                             QString *errorMessage) {
    QJsonObject object;
    ParameterNote result;
    if (!readObject(json, object, errorMessage)
        || !readDto(object, "position", result.position, errorMessage)
        || !readInteger(object, "cent", result.cent, errorMessage)
        || !readString(object, "kind", result.kind, errorMessage)
        || !readString(object, "pronunciation", result.pronunciation, errorMessage)
        || !readString(object, "language", result.language, errorMessage)
        || !readDtoList(object, "phonemes", result.phonemes, errorMessage))
        return false;
    if (result.cent < 0 || result.cent > 12800)
        return fail(errorMessage, translateError(QT_TRANSLATE_NOOP("Synth::Internal::Api::Dtos", "Field 'cent' must be in [0, 12800]")));
    if (result.kind != QStringLiteral("normal") && result.kind != QStringLiteral("slur"))
        return fail(errorMessage, translateError(QT_TRANSLATE_NOOP("Synth::Internal::Api::Dtos", "Invalid note kind")));
    if (result.kind == QStringLiteral("slur") && (!result.phonemes.isEmpty() || result.position.gap != 0))
        return fail(errorMessage, translateError(QT_TRANSLATE_NOOP("Synth::Internal::Api::Dtos", "Slur notes must have no phonemes and no gap")));
    value = std::move(result);
    return true;
}

QJsonValue ParameterRetake::toJson() const {
    return QJsonObject{{QStringLiteral("position"), position}, {QStringLiteral("length"), length}};
}

bool ParameterRetake::fromJson(const QJsonValue &json, ParameterRetake &value,
                               QString *errorMessage) {
    QJsonObject object;
    ParameterRetake result;
    if (!readObject(json, object, errorMessage)
        || !readInteger(object, "position", result.position, errorMessage)
        || !readInteger(object, "length", result.length, errorMessage))
        return false;
    if (result.position < 0 || result.length < 0)
        return fail(errorMessage, translateError(QT_TRANSLATE_NOOP("Synth::Internal::Api::Dtos", "Retake position and length must be non-negative")));
    value = result;
    return true;
}

QJsonValue Parameter::toJson() const {
    QJsonObject object{{QStringLiteral("values"), doubleListToJson(values)},
                       {QStringLiteral("sampleRate"), sampleRate}};
    if (retake)
        object.insert(QStringLiteral("retake"), retake->toJson());
    return object;
}

bool Parameter::fromJson(const QJsonValue &json, Parameter &value, QString *errorMessage) {
    QJsonObject object;
    Parameter result;
    if (!readObject(json, object, errorMessage) || !readDoubleList(object, "values", result.values, errorMessage)
        || !readNumber(object, "sampleRate", result.sampleRate, errorMessage))
        return false;
    if (result.sampleRate <= 0)
        return fail(errorMessage, translateError(QT_TRANSLATE_NOOP("Synth::Internal::Api::Dtos", "Field 'sampleRate' must be positive")));
    if (const auto it = object.constFind(QStringLiteral("retake")); it != object.constEnd()) {
        ParameterRetake parsed;
        if (!ParameterRetake::fromJson(*it, parsed, errorMessage))
            return false;
        result.retake = parsed;
    }
    value = std::move(result);
    return true;
}

QJsonValue AudioParameter::toJson() const {
    QJsonObject object{{QStringLiteral("sampleRate"), sampleRate}};
    if (values)
        object.insert(QStringLiteral("values"), doubleListToJson(*values));
    return object;
}

bool AudioParameter::fromJson(const QJsonValue &json, AudioParameter &value,
                              QString *errorMessage) {
    QJsonObject object;
    AudioParameter result;
    if (!readObject(json, object, errorMessage)
        || !readNumber(object, "sampleRate", result.sampleRate, errorMessage))
        return false;
    if (result.sampleRate <= 0)
        return fail(errorMessage, translateError(QT_TRANSLATE_NOOP("Synth::Internal::Api::Dtos", "Field 'sampleRate' must be positive")));
    if (const auto it = object.constFind(QStringLiteral("values")); it != object.constEnd()) {
        QList<double> parsed;
        if (!readDoubleListValue(*it, parsed, errorMessage))
            return false;
        result.values = std::move(parsed);
    }
    value = std::move(result);
    return true;
}

QJsonValue ParameterMap::toJson() const { return dtoMapToJson(values); }

bool ParameterMap::fromJson(const QJsonValue &json, ParameterMap &value, QString *errorMessage) {
    ParameterMap result;
    if (!readDtoMapValue(json, result.values, errorMessage))
        return false;
    value = std::move(result);
    return true;
}

QJsonValue AudioParameterMap::toJson() const { return dtoMapToJson(values); }

bool AudioParameterMap::fromJson(const QJsonValue &json, AudioParameterMap &value,
                                 QString *errorMessage) {
    AudioParameterMap result;
    if (!readDtoMapValue(json, result.values, errorMessage))
        return false;
    value = std::move(result);
    return true;
}

QJsonValue ParameterInput::toJson() const {
    return QJsonObject{{QStringLiteral("pieceDuration"), pieceDuration},
                       {QStringLiteral("notes"), dtoListToJson(notes)},
                       {QStringLiteral("mix"), mix.toJson()},
                       {QStringLiteral("parameters"), parameters.toJson()}};
}

bool ParameterInput::fromJson(const QJsonValue &json, ParameterInput &value,
                              QString *errorMessage) {
    QJsonObject object;
    ParameterInput result;
    if (!readObject(json, object, errorMessage)
        || !readNumber(object, "pieceDuration", result.pieceDuration, errorMessage)
        || !readDtoList(object, "notes", result.notes, errorMessage)
        || !readDto(object, "mix", result.mix, errorMessage)
        || !readDto(object, "parameters", result.parameters, errorMessage))
        return false;
    if (result.pieceDuration < 0)
        return fail(errorMessage, translateError(QT_TRANSLATE_NOOP("Synth::Internal::Api::Dtos", "Parameter input constraints were violated")));
    value = std::move(result);
    return true;
}

QJsonValue ParameterRequest::toJson() const {
    return QJsonObject{{QStringLiteral("context"), context.toJson()},
                       {QStringLiteral("input"), input.toJson()}};
}

bool ParameterRequest::fromJson(const QJsonValue &json, ParameterRequest &value,
                                QString *errorMessage) {
    QJsonObject object;
    ParameterRequest result;
    if (!readObject(json, object, errorMessage)
        || !readDto(object, "context", result.context, errorMessage)
        || !readDto(object, "input", result.input, errorMessage)
        || !validateMix(result.context, result.input.mix, errorMessage))
        return false;
    value = std::move(result);
    return true;
}

QJsonValue AudioInput::toJson() const {
    return QJsonObject{{QStringLiteral("pieceDuration"), pieceDuration},
                       {QStringLiteral("notes"), dtoListToJson(notes)},
                       {QStringLiteral("mix"), mix.toJson()},
                       {QStringLiteral("parameters"), parameters.toJson()}};
}

bool AudioInput::fromJson(const QJsonValue &json, AudioInput &value, QString *errorMessage) {
    QJsonObject object;
    AudioInput result;
    if (!readObject(json, object, errorMessage)
        || !readNumber(object, "pieceDuration", result.pieceDuration, errorMessage)
        || !readDtoList(object, "notes", result.notes, errorMessage)
        || !readDto(object, "mix", result.mix, errorMessage)
        || !readDto(object, "parameters", result.parameters, errorMessage))
        return false;
    if (result.pieceDuration < 0)
        return fail(errorMessage, translateError(QT_TRANSLATE_NOOP("Synth::Internal::Api::Dtos", "Audio input constraints were violated")));
    value = std::move(result);
    return true;
}

QJsonValue AudioOutputPreferences::toJson() const {
    QJsonObject object;
    if (!acceptableFormats.isEmpty())
        object.insert(QStringLiteral("acceptableFormats"), stringListToJson(acceptableFormats));
    if (!acceptableSchemes.isEmpty())
        object.insert(QStringLiteral("acceptableSchemes"), stringListToJson(acceptableSchemes));
    if (!acceptableSampleRates.isEmpty())
        object.insert(QStringLiteral("acceptableSampleRates"), integerListToJson(acceptableSampleRates));
    if (!acceptableChannelCounts.isEmpty())
        object.insert(QStringLiteral("acceptableChannelCounts"), integerListToJson(acceptableChannelCounts));
    return object;
}

bool AudioOutputPreferences::fromJson(const QJsonValue &json, AudioOutputPreferences &value, QString *errorMessage) {
    QJsonObject object;
    AudioOutputPreferences result;
    if (!readObject(json, object, errorMessage)
        || !readOptional(object, "acceptableFormats", result.acceptableFormats, readStringList, errorMessage)
        || !readOptional(object, "acceptableSchemes", result.acceptableSchemes, readStringList, errorMessage)
        || !readOptional(object, "acceptableSampleRates", result.acceptableSampleRates, readPositiveIntegerList, errorMessage)
        || !readOptional(object, "acceptableChannelCounts", result.acceptableChannelCounts, readPositiveIntegerList, errorMessage))
        return false;
    value = std::move(result);
    return true;
}

QJsonValue AudioRequest::toJson() const {
    return QJsonObject{{QStringLiteral("context"), context.toJson()},
                       {QStringLiteral("input"), input.toJson()},
                       {QStringLiteral("outputAudio"), outputAudio.toJson()}};
}

bool AudioRequest::fromJson(const QJsonValue &json, AudioRequest &value,
                            QString *errorMessage) {
    QJsonObject object;
    AudioRequest result;
    result.outputAudio = {};
    if (!readObject(json, object, errorMessage)
        || !readDto(object, "context", result.context, errorMessage)
        || !readDto(object, "input", result.input, errorMessage)
        || !validateMix(result.context, result.input.mix, errorMessage)
        || !readOptional(object, "outputAudio", result.outputAudio, readDto<AudioOutputPreferences>, errorMessage))
        return false;
    value = std::move(result);
    return true;
}

QJsonValue Pronunciation::toJson() const {
    return QJsonObject{{QStringLiteral("pronunciation"), pronunciation},
                       {QStringLiteral("candidates"), stringListToJson(candidates)}};
}

bool Pronunciation::fromJson(const QJsonValue &json, Pronunciation &value,
                             QString *errorMessage) {
    QJsonObject object;
    Pronunciation result;
    if (!readObject(json, object, errorMessage)
        || !readString(object, "pronunciation", result.pronunciation, errorMessage)
        || !readStringList(object, "candidates", result.candidates, errorMessage))
        return false;
    value = std::move(result);
    return true;
}

QJsonValue PronunciationOutput::toJson() const {
    return QJsonObject{{QStringLiteral("notes"), dtoListToJson(notes)}};
}

bool PronunciationOutput::fromJson(const QJsonValue &json, PronunciationOutput &value,
                                   QString *errorMessage) {
    QJsonObject object;
    PronunciationOutput result;
    if (!readObject(json, object, errorMessage) || !readDtoList(object, "notes", result.notes, errorMessage))
        return false;
    value = std::move(result);
    return true;
}

QJsonValue PronunciationResponse::toJson() const {
    return QJsonObject{{QStringLiteral("output"), output.toJson()}};
}

bool PronunciationResponse::fromJson(const QJsonValue &json, PronunciationResponse &value,
                                     QString *errorMessage) {
    QJsonObject object;
    PronunciationResponse result;
    if (!readObject(json, object, errorMessage)
        || !readDto(object, "output", result.output, errorMessage))
        return false;
    value = std::move(result);
    return true;
}

QJsonValue Phoneme::toJson() const {
    return QJsonObject{{QStringLiteral("token"), token}, {QStringLiteral("onset"), onset}};
}

bool Phoneme::fromJson(const QJsonValue &json, Phoneme &value, QString *errorMessage) {
    QJsonObject object;
    Phoneme result;
    if (!readObject(json, object, errorMessage) || !readString(object, "token", result.token, errorMessage)
        || !readBool(object, "onset", result.onset, errorMessage))
        return false;
    value = std::move(result);
    return true;
}

QJsonValue PhonemeNote::toJson() const {
    return QJsonObject{{QStringLiteral("phonemes"), dtoListToJson(phonemes)}};
}

bool PhonemeNote::fromJson(const QJsonValue &json, PhonemeNote &value,
                           QString *errorMessage) {
    QJsonObject object;
    PhonemeNote result;
    if (!readObject(json, object, errorMessage)
        || !readDtoList(object, "phonemes", result.phonemes, errorMessage))
        return false;
    value = std::move(result);
    return true;
}

QJsonValue PhonemeOutput::toJson() const {
    return QJsonObject{{QStringLiteral("notes"), dtoListToJson(notes)}};
}

bool PhonemeOutput::fromJson(const QJsonValue &json, PhonemeOutput &value,
                             QString *errorMessage) {
    QJsonObject object;
    PhonemeOutput result;
    if (!readObject(json, object, errorMessage) || !readDtoList(object, "notes", result.notes, errorMessage))
        return false;
    value = std::move(result);
    return true;
}

QJsonValue PhonemeResponse::toJson() const {
    return QJsonObject{{QStringLiteral("output"), output.toJson()}};
}

bool PhonemeResponse::fromJson(const QJsonValue &json, PhonemeResponse &value,
                               QString *errorMessage) {
    QJsonObject object;
    PhonemeResponse result;
    if (!readObject(json, object, errorMessage)
        || !readDto(object, "output", result.output, errorMessage))
        return false;
    value = std::move(result);
    return true;
}

QJsonValue DurationOutputPhoneme::toJson() const {
    return QJsonObject{{QStringLiteral("start"), start}};
}

bool DurationOutputPhoneme::fromJson(const QJsonValue &json, DurationOutputPhoneme &value,
                                     QString *errorMessage) {
    QJsonObject object;
    DurationOutputPhoneme result;
    if (!readObject(json, object, errorMessage) || !readNumber(object, "start", result.start, errorMessage))
        return false;
    value = result;
    return true;
}

QJsonValue DurationOutputNote::toJson() const {
    return QJsonObject{{QStringLiteral("phonemes"), dtoListToJson(phonemes)}};
}

bool DurationOutputNote::fromJson(const QJsonValue &json, DurationOutputNote &value,
                                  QString *errorMessage) {
    QJsonObject object;
    DurationOutputNote result;
    if (!readObject(json, object, errorMessage)
        || !readDtoList(object, "phonemes", result.phonemes, errorMessage))
        return false;
    value = std::move(result);
    return true;
}

QJsonValue DurationOutput::toJson() const {
    return QJsonObject{{QStringLiteral("notes"), dtoListToJson(notes)}};
}

bool DurationOutput::fromJson(const QJsonValue &json, DurationOutput &value,
                              QString *errorMessage) {
    QJsonObject object;
    DurationOutput result;
    if (!readObject(json, object, errorMessage) || !readDtoList(object, "notes", result.notes, errorMessage))
        return false;
    value = std::move(result);
    return true;
}

QJsonValue DurationResponse::toJson() const {
    return QJsonObject{{QStringLiteral("output"), output.toJson()}};
}

bool DurationResponse::fromJson(const QJsonValue &json, DurationResponse &value,
                                QString *errorMessage) {
    QJsonObject object;
    DurationResponse result;
    if (!readObject(json, object, errorMessage)
        || !readDto(object, "output", result.output, errorMessage))
        return false;
    value = std::move(result);
    return true;
}

QJsonValue ParameterOutputParameter::toJson() const {
    return QJsonObject{{QStringLiteral("values"), doubleListToJson(values)},
                       {QStringLiteral("sampleRate"), sampleRate}};
}

bool ParameterOutputParameter::fromJson(const QJsonValue &json, ParameterOutputParameter &value,
                                        QString *errorMessage) {
    QJsonObject object;
    ParameterOutputParameter result;
    if (!readObject(json, object, errorMessage) || !readDoubleList(object, "values", result.values, errorMessage)
        || !readNumber(object, "sampleRate", result.sampleRate, errorMessage))
        return false;
    if (result.sampleRate <= 0)
        return fail(errorMessage, translateError(QT_TRANSLATE_NOOP("Synth::Internal::Api::Dtos", "Field 'sampleRate' must be positive")));
    value = std::move(result);
    return true;
}

QJsonValue ParameterOutput::toJson() const {
    return QJsonObject{{QStringLiteral("parameters"), dtoMapToJson(parameters)}};
}

bool ParameterOutput::fromJson(const QJsonValue &json, ParameterOutput &value,
                               QString *errorMessage) {
    QJsonObject object;
    ParameterOutput result;
    if (!readObject(json, object, errorMessage)
        || !readDtoMap(object, "parameters", result.parameters, errorMessage))
        return false;
    value = std::move(result);
    return true;
}

QJsonValue ParameterResponse::toJson() const {
    return QJsonObject{{QStringLiteral("output"), output.toJson()}};
}

bool ParameterResponse::fromJson(const QJsonValue &json, ParameterResponse &value,
                                 QString *errorMessage) {
    QJsonObject object;
    ParameterResponse result;
    if (!readObject(json, object, errorMessage)
        || !readDto(object, "output", result.output, errorMessage))
        return false;
    value = std::move(result);
    return true;
}

QJsonValue AudioResponse::toJson() const {
    return QJsonObject{{QStringLiteral("output"), output.toJson()}};
}

bool AudioResponse::fromJson(const QJsonValue &json, AudioResponse &value,
                             QString *errorMessage) {
    QJsonObject object;
    AudioResponse result;
    if (!readObject(json, object, errorMessage)
        || !readDto(object, "output", result.output, errorMessage))
        return false;
    value = std::move(result);
    return true;
}

QJsonValue AudioInputCapabilities::toJson() const {
    QJsonObject object{{QStringLiteral("preferredSampleRate"), preferredSampleRate}};
    if (preferredChannelCount)
        object.insert(QStringLiteral("preferredChannelCount"), *preferredChannelCount);
    if (!acceptableFormats.isEmpty())
        object.insert(QStringLiteral("acceptableFormats"), stringListToJson(acceptableFormats));
    if (!acceptableSchemes.isEmpty())
        object.insert(QStringLiteral("acceptableSchemes"), stringListToJson(acceptableSchemes));
    if (!acceptableSampleRates.isEmpty())
        object.insert(QStringLiteral("acceptableSampleRates"), integerListToJson(acceptableSampleRates));
    if (!acceptableChannelCounts.isEmpty())
        object.insert(QStringLiteral("acceptableChannelCounts"), integerListToJson(acceptableChannelCounts));
    if (maxDuration)
        object.insert(QStringLiteral("maxDuration"), *maxDuration);
    return object;
}

bool AudioInputCapabilities::fromJson(const QJsonValue &json, AudioInputCapabilities &value, QString *errorMessage) {
    QJsonObject object;
    AudioInputCapabilities result;
    if (!readObject(json, object, errorMessage)
        || !readPositiveInteger(object, "preferredSampleRate", result.preferredSampleRate, errorMessage)
        || !readOptional(object, "preferredChannelCount", result.preferredChannelCount, readPositiveInteger, errorMessage)
        || !readOptional(object, "acceptableFormats", result.acceptableFormats, readStringList, errorMessage)
        || !readOptional(object, "acceptableSchemes", result.acceptableSchemes, readStringList, errorMessage)
        || !readOptional(object, "acceptableSampleRates", result.acceptableSampleRates, readPositiveIntegerList, errorMessage)
        || !readOptional(object, "acceptableChannelCounts", result.acceptableChannelCounts, readPositiveIntegerList, errorMessage)
        || !readOptional(object, "maxDuration", result.maxDuration, readNumber, errorMessage))
        return false;
    if (result.maxDuration && *result.maxDuration <= 0)
        return fail(errorMessage, translateError(QT_TRANSLATE_NOOP("Synth::Internal::Api::Dtos", "Field '%1' must be positive")).arg(QStringLiteral("maxDuration")));
    value = std::move(result);
    return true;
}

QJsonValue ExtractorInfo::toJson() const {
    return QJsonObject{{QStringLiteral("id"), id}, {QStringLiteral("name"), name},
                       {QStringLiteral("inputAudio"), inputAudio.toJson()}};
}

bool ExtractorInfo::fromJson(const QJsonValue &json, ExtractorInfo &value, QString *errorMessage) {
    QJsonObject object;
    ExtractorInfo result;
    if (!readObject(json, object, errorMessage)
        || !readString(object, "id", result.id, errorMessage)
        || !readString(object, "name", result.name, errorMessage)
        || !readDto(object, "inputAudio", result.inputAudio, errorMessage))
        return false;
    value = std::move(result);
    return true;
}

QJsonValue SeparationTrackInfo::toJson() const {
    return QJsonObject{{QStringLiteral("name"), name}};
}

bool SeparationTrackInfo::fromJson(const QJsonValue &json, SeparationTrackInfo &value, QString *errorMessage) {
    QJsonObject object;
    SeparationTrackInfo result;
    if (!readObject(json, object, errorMessage)
        || !readString(object, "name", result.name, errorMessage))
        return false;
    value = std::move(result);
    return true;
}

QJsonValue SeparationExtractorInfo::toJson() const {
    auto object = ExtractorInfo::toJson().toObject();
    object.insert(QStringLiteral("tracks"), dtoListToJson(tracks));
    object.insert(QStringLiteral("outputAudio"), outputAudio);
    return object;
}

bool SeparationExtractorInfo::fromJson(const QJsonValue &json, SeparationExtractorInfo &value, QString *errorMessage) {
    QJsonObject object;
    SeparationExtractorInfo result;
    if (!readObject(json, object, errorMessage)
        || !ExtractorInfo::fromJson(json, result, errorMessage)
        || !readDtoList(object, "tracks", result.tracks, errorMessage)
        || !readOptional(object, "outputAudio", result.outputAudio, readObjectValue, errorMessage))
        return false;
    value = std::move(result);
    return true;
}

QJsonValue ExtractorList::toJson() const {
    return QJsonObject{{QStringLiteral("note"), dtoListToJson(note)},
                       {QStringLiteral("tempo"), dtoListToJson(tempo)},
                       {QStringLiteral("pitch"), dtoListToJson(pitch)},
                       {QStringLiteral("separation"), dtoListToJson(separation)}};
}

bool ExtractorList::fromJson(const QJsonValue &json, ExtractorList &value, QString *errorMessage) {
    QJsonObject object;
    ExtractorList result;
    if (!readObject(json, object, errorMessage)
        || !readDtoList(object, "note", result.note, errorMessage)
        || !readDtoList(object, "tempo", result.tempo, errorMessage)
        || !readDtoList(object, "pitch", result.pitch, errorMessage)
        || !readDtoList(object, "separation", result.separation, errorMessage))
        return false;
    value = std::move(result);
    return true;
}

QJsonValue ExtractionInput::toJson() const {
    return QJsonObject{{QStringLiteral("audioUrl"), audioUrl}};
}

bool ExtractionInput::fromJson(const QJsonValue &json, ExtractionInput &value, QString *errorMessage) {
    QJsonObject object;
    ExtractionInput result;
    if (!readObject(json, object, errorMessage) || !readString(object, "audioUrl", result.audioUrl, errorMessage))
        return false;
    value = std::move(result);
    return true;
}

QJsonValue ExtractionRequest::toJson() const {
    return QJsonObject{{QStringLiteral("extractor"), extractor}, {QStringLiteral("input"), input.toJson()}};
}

bool ExtractionRequest::fromJson(const QJsonValue &json, ExtractionRequest &value, QString *errorMessage) {
    QJsonObject object;
    ExtractionRequest result;
    if (!readObject(json, object, errorMessage)
        || !readString(object, "extractor", result.extractor, errorMessage)
        || !readDto(object, "input", result.input, errorMessage))
        return false;
    value = std::move(result);
    return true;
}

QJsonValue SeparationExtractionRequest::toJson() const {
    return QJsonObject{{QStringLiteral("extractor"), extractor},
                       {QStringLiteral("input"), input.toJson()},
                       {QStringLiteral("outputAudio"), outputAudio.toJson()}};
}

bool SeparationExtractionRequest::fromJson(const QJsonValue &json, SeparationExtractionRequest &value, QString *errorMessage) {
    QJsonObject object;
    SeparationExtractionRequest result;
    result.outputAudio = {};
    if (!readObject(json, object, errorMessage)
        || !readString(object, "extractor", result.extractor, errorMessage)
        || !readDto(object, "input", result.input, errorMessage)
        || !readOptional(object, "outputAudio", result.outputAudio, readDto<AudioOutputPreferences>, errorMessage))
        return false;
    value = std::move(result);
    return true;
}

QJsonValue ExtractedNote::toJson() const {
    return QJsonObject{{QStringLiteral("position"), position.toJson()}, {QStringLiteral("cent"), cent}};
}

bool ExtractedNote::fromJson(const QJsonValue &json, ExtractedNote &value, QString *errorMessage) {
    QJsonObject object;
    ExtractedNote result;
    if (!readObject(json, object, errorMessage)
        || !readDto(object, "position", result.position, errorMessage)
        || !readInteger(object, "cent", result.cent, errorMessage))
        return false;
    if (result.cent < 0 || result.cent > 12800)
        return fail(errorMessage, translateError(QT_TRANSLATE_NOOP("Synth::Internal::Api::Dtos", "Field 'cent' must be in [0, 12800]")));
    value = result;
    return true;
}

QJsonValue NoteExtractionOutput::toJson() const {
    return QJsonObject{{QStringLiteral("notes"), dtoListToJson(notes)}};
}

bool NoteExtractionOutput::fromJson(const QJsonValue &json, NoteExtractionOutput &value, QString *errorMessage) {
    QJsonObject object;
    NoteExtractionOutput result;
    if (!readObject(json, object, errorMessage) || !readDtoList(object, "notes", result.notes, errorMessage))
        return false;
    value = std::move(result);
    return true;
}

QJsonValue NoteExtractionResponse::toJson() const {
    return QJsonObject{{QStringLiteral("output"), output.toJson()}};
}

bool NoteExtractionResponse::fromJson(const QJsonValue &json, NoteExtractionResponse &value, QString *errorMessage) {
    QJsonObject object;
    NoteExtractionResponse result;
    if (!readObject(json, object, errorMessage) || !readDto(object, "output", result.output, errorMessage))
        return false;
    value = std::move(result);
    return true;
}

QJsonValue ExtractedBeat::toJson() const {
    return QJsonObject{{QStringLiteral("position"), position}, {QStringLiteral("downbeat"), downbeat}};
}

bool ExtractedBeat::fromJson(const QJsonValue &json, ExtractedBeat &value, QString *errorMessage) {
    QJsonObject object;
    ExtractedBeat result;
    if (!readObject(json, object, errorMessage)
        || !readNumber(object, "position", result.position, errorMessage)
        || !readBool(object, "downbeat", result.downbeat, errorMessage))
        return false;
    if (result.position < 0)
        return fail(errorMessage, translateError(QT_TRANSLATE_NOOP("Synth::Internal::Api::Dtos", "Field '%1' must be non-negative")).arg(QStringLiteral("position")));
    value = result;
    return true;
}

QJsonValue TempoExtractionOutput::toJson() const {
    return QJsonObject{{QStringLiteral("beats"), dtoListToJson(beats)}};
}

bool TempoExtractionOutput::fromJson(const QJsonValue &json, TempoExtractionOutput &value, QString *errorMessage) {
    QJsonObject object;
    TempoExtractionOutput result;
    if (!readObject(json, object, errorMessage) || !readDtoList(object, "beats", result.beats, errorMessage))
        return false;
    value = std::move(result);
    return true;
}

QJsonValue TempoExtractionResponse::toJson() const {
    return QJsonObject{{QStringLiteral("output"), output.toJson()}};
}

bool TempoExtractionResponse::fromJson(const QJsonValue &json, TempoExtractionResponse &value, QString *errorMessage) {
    QJsonObject object;
    TempoExtractionResponse result;
    if (!readObject(json, object, errorMessage) || !readDto(object, "output", result.output, errorMessage))
        return false;
    value = std::move(result);
    return true;
}

QJsonValue PitchExtractionSegment::toJson() const {
    return QJsonObject{{QStringLiteral("gap"), gap}, {QStringLiteral("pitch"), doubleListToJson(pitch)}};
}

bool PitchExtractionSegment::fromJson(const QJsonValue &json, PitchExtractionSegment &value, QString *errorMessage) {
    QJsonObject object;
    PitchExtractionSegment result;
    if (!readObject(json, object, errorMessage)
        || !readInteger(object, "gap", result.gap, errorMessage)
        || !readDoubleList(object, "pitch", result.pitch, errorMessage))
        return false;
    if (result.gap < 0)
        return fail(errorMessage, translateError(QT_TRANSLATE_NOOP("Synth::Internal::Api::Dtos", "Field '%1' must be non-negative")).arg(QStringLiteral("gap")));
    if (result.pitch.isEmpty())
        return fail(errorMessage, translateError(QT_TRANSLATE_NOOP("Synth::Internal::Api::Dtos", "Field '%1' must contain at least one item")).arg(QStringLiteral("pitch")));
    for (double pitch : result.pitch) {
        if (pitch < 0 || pitch > 12800)
            return fail(errorMessage, translateError(QT_TRANSLATE_NOOP("Synth::Internal::Api::Dtos", "Pitch values must be in [0, 12800]")));
    }
    value = std::move(result);
    return true;
}

QJsonValue PitchExtractionOutput::toJson() const {
    return QJsonObject{{QStringLiteral("segments"), dtoListToJson(segments)}, {QStringLiteral("sampleRate"), sampleRate}};
}

bool PitchExtractionOutput::fromJson(const QJsonValue &json, PitchExtractionOutput &value, QString *errorMessage) {
    QJsonObject object;
    PitchExtractionOutput result;
    if (!readObject(json, object, errorMessage)
        || !readDtoList(object, "segments", result.segments, errorMessage)
        || !readNumber(object, "sampleRate", result.sampleRate, errorMessage))
        return false;
    if (result.sampleRate <= 0)
        return fail(errorMessage, translateError(QT_TRANSLATE_NOOP("Synth::Internal::Api::Dtos", "Field 'sampleRate' must be positive")));
    value = std::move(result);
    return true;
}

QJsonValue PitchExtractionResponse::toJson() const {
    return QJsonObject{{QStringLiteral("output"), output.toJson()}};
}

bool PitchExtractionResponse::fromJson(const QJsonValue &json, PitchExtractionResponse &value, QString *errorMessage) {
    QJsonObject object;
    PitchExtractionResponse result;
    if (!readObject(json, object, errorMessage) || !readDto(object, "output", result.output, errorMessage))
        return false;
    value = std::move(result);
    return true;
}

QJsonValue SeparationTrack::toJson() const {
    return QJsonObject{{QStringLiteral("name"), name}, {QStringLiteral("audioUrl"), audioUrl}};
}

bool SeparationTrack::fromJson(const QJsonValue &json, SeparationTrack &value, QString *errorMessage) {
    QJsonObject object;
    SeparationTrack result;
    if (!readObject(json, object, errorMessage)
        || !readString(object, "name", result.name, errorMessage)
        || !readString(object, "audioUrl", result.audioUrl, errorMessage))
        return false;
    value = std::move(result);
    return true;
}

QJsonValue SeparationExtractionOutput::toJson() const {
    return QJsonObject{{QStringLiteral("tracks"), dtoListToJson(tracks)}};
}

bool SeparationExtractionOutput::fromJson(const QJsonValue &json, SeparationExtractionOutput &value, QString *errorMessage) {
    QJsonObject object;
    SeparationExtractionOutput result;
    if (!readObject(json, object, errorMessage) || !readDtoList(object, "tracks", result.tracks, errorMessage))
        return false;
    value = std::move(result);
    return true;
}

QJsonValue SeparationExtractionResponse::toJson() const {
    return QJsonObject{{QStringLiteral("output"), output.toJson()}};
}

bool SeparationExtractionResponse::fromJson(const QJsonValue &json, SeparationExtractionResponse &value, QString *errorMessage) {
    QJsonObject object;
    SeparationExtractionResponse result;
    if (!readObject(json, object, errorMessage) || !readDto(object, "output", result.output, errorMessage))
        return false;
    value = std::move(result);
    return true;
}

} // namespace Synth::Internal::Api::V1
