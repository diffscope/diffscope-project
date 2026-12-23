// SPDX-FileCopyrightText: Team OpenVPI
// SPDX-License-Identifier: LGPL-3.0-or-later

#include "MetadataConverter.h"

#include <QJsonArray>
#include <QJsonObject>
#include <QUrl>

namespace Synth::Internal::MetadataConverter {

    ArchitectureMetadata architecture(const Api::V1::ArchitectureMetadata &source) {
        ArchitectureMetadata target;
        target.setId(source.id);
        target.setName(source.name);
        QJsonArray parameters;
        for (const auto &parameter : source.parameters)
            parameters.append(parameter.toJson());
        target.setParameters(parameters);
        target.setDefaultArchExtra(source.defaultArchExtra);
        target.setExtraSchema(source.archExtraSchema);
        return target;
    }

    GroupMetadata group(const Api::V1::GroupMetadata &source) {
        GroupMetadata target;
        target.id = source.id;
        target.architectureId = source.arch;
        for (auto it = source.languages.cbegin(); it != source.languages.cend(); ++it) {
            GroupLanguageMetadata language;
            language.name = it->name;
            language.defaultLyric = it->defaultLyric;
            language.pronunciationMode = it->pronunciationMode == QStringLiteral("skip")
                ? PronunciationMode::Skip
                : PronunciationMode::Full;
            if (it->phonemeMode == QStringLiteral("skip"))
                language.phonemeMode = PhonemeMode::Skip;
            else if (it->phonemeMode == QStringLiteral("token_only"))
                language.phonemeMode = PhonemeMode::TokenOnly;
            else
                language.phonemeMode = PhonemeMode::Full;
            target.languages.insert(it.key(), language);
        }
        target.durationMode = source.durationMode == QStringLiteral("skip")
            ? DurationMode::Skip
            : DurationMode::Full;
        for (auto it = source.parameterPipeline.cbegin(); it != source.parameterPipeline.cend(); ++it) {
            ParameterPipelineMetadata param;
            if (it->type == Api::V1::ParameterPipelineMetadata::Indirect) {
                param.type = ParameterPipelineMetadata::Indirect;
                param.dependsOn = it->dependsOn;
                param.retakeMode = it->retakeMode == QStringLiteral("range")
                    ? ParameterPipelineMetadata::RangeRetake
                    : ParameterPipelineMetadata::FullRetake;
            } else {
                param.type = ParameterPipelineMetadata::Direct;
                param.retakeMode = ParameterPipelineMetadata::NoRetake;
            }
            target.parameterPipeline.insert(it.key(), param);
        }
        target.audioDependencies = source.audioDependencies;
        target.mixable = source.mixable;
        target.outputAudio = source.outputAudio;
        target.architectureSpecificInfo = source.archSpecificInfo;
        return target;
    }

    SingerMetadata singer(const Api::V1::SingerInfo &source, const GroupMetadata &group,
                          const ArchitectureMetadata &architecture, const QUuid &serviceId) {
        SingerMetadata target;
        target.setId(source.id);
        target.setArchitectureId(source.arch);
        target.setName(source.name);
        QString mixGroup;
        if (group.mixable) {
            mixGroup = QStringLiteral("org.diffscope.synth:%1:%2:%3")
                           .arg(serviceId.toString(QUuid::WithoutBraces), QString::fromLatin1(QUrl::toPercentEncoding(source.arch)), QString::fromLatin1(QUrl::toPercentEncoding(group.id)));
        }
        target.setMixGroup(mixGroup);
        target.setGroupId(group.id);
        target.setSupportedParameters(ServiceMetadata::supportedParameters(architecture, group));
        SingerMetadata::LanguageMap languages;
        for (auto it = group.languages.cbegin(); it != group.languages.cend(); ++it) {
            SingerLanguageMetadata language;
            language.name = it->name;
            language.defaultLyric = it->defaultLyric;
            languages.insert(it.key(), language);
        }
        target.setLanguages(languages);
        target.setDefaultLanguage(source.defaultLanguage);
        target.setArchitectureSpecificInfo(source.archSpecificInfo);
        target.setDefaultExtra(source.defaultExtra);
        target.setExtraSchema(source.extraSchema);
        return target;
    }

    QJsonArray demos(const Api::V1::SingerDemoAudioList &source) {
        QJsonArray result;
        for (const auto &item : source.items) {
            result.append(QJsonObject{
                {QStringLiteral("name"), item.name},
                {QStringLiteral("audioUrl"), item.audioUrl},
            });
        }
        return result;
    }

}
