// SPDX-FileCopyrightText: Team OpenVPI
// SPDX-License-Identifier: LGPL-3.0-or-later

#include "WaveformSingerMetadata.h"

#include <cmath>
#include <limits>

#include <QJsonObject>
#include <QLocale>
#include <QQmlComponent>
#include <QStringList>

#include <CoreApi/runtimeinterface.h>

#include <singercatalog/SingerRegistry.h>

#include <audio/internal/WaveformTypeCatalog.h>

namespace Audio::Internal {

    QString WaveformSingerMetadata::architectureId() {
        return QStringLiteral("org.diffscope.waveform");
    }

    SingerCatalog::ArchitectureInfo WaveformSingerMetadata::architectureInfo() {
        SingerCatalog::ArchitectureInfo info;
        info.setName(tr("Waveform"));

        info.setParameters({{
            .id = QStringLiteral("energy"),
            .displayName = tr("Energy"),
            .defaultValue = 1.0,
            .baselineValue = 1.0,
            .fillMode = SingerCatalog::ParameterInfo::FillMode::BottomFill,
            .valueType = SingerCatalog::ParameterInfo::ValueType::Relative,
            .showDefaultValue = false,
            .toDisplayValue = [](const SingerCatalog::ParameterInfo &, double value) {
                return value <= 0.0 ? -std::numeric_limits<double>::infinity()
                                    : 20.0 * std::log10(value);
            },
            .fromDisplayValue = [](const SingerCatalog::ParameterInfo &, double value) {
                return std::pow(10.0, value / 20.0);
            },
            .toDisplayString = [](const SingerCatalog::ParameterInfo &, double value) {
                if (value <= 0.0)
                    return QStringLiteral("−∞") + tr(" dB");
                return QLocale().toString(20.0 * std::log10(value), 'f', 3) + tr(" dB");
            }
        }});
        return info;
    }

    SingerCatalog::SingerInfo WaveformSingerMetadata::singerInfo() {
        SingerCatalog::SingerInfo info;
        info.setName(tr("Waveform Synthesizer"));
        QStringList supportedParameters;
        const auto parameters = architectureInfo().parameters();
        for (const auto &parameter : parameters)
            supportedParameters.append(parameter.id);
        info.setSupportedParameters(supportedParameters);
        info.setMixGroup(QStringLiteral("waveform"));
        info.setAvatarUrl(QUrl(QStringLiteral("qrc:/diffscope/audio/singeravatar/waveform.svg")));
        info.setBackgroundUrl(QUrl(QStringLiteral("qrc:/diffscope/audio/singeravatar/waveform_portrait.svg")));
        info.setDefaultExtra(QJsonObject{
            {QStringLiteral("type"), WaveformTypeCatalog::fallbackType()},
        });
        return info;
    }

    bool WaveformSingerMetadata::registerAll(SingerCatalog::SingerRegistry *registry) {
        if (!registry)
            return false;

        auto controlPanelComponent = new QQmlComponent(
            Core::RuntimeInterface::qmlEngine(),
            QStringLiteral("DiffScope.Audio"),
            QStringLiteral("WaveformSingerControlPanel"),
            registry
        );
        if (controlPanelComponent->isError()) {
            qFatal() << controlPanelComponent->errorString();
        }

        const auto id = architectureId();
        auto architecture = architectureInfo();
        architecture.setControlPanelComponent(controlPanelComponent);
        if (!registry->registerArchitecture(id, architecture))
            return false;

        return registry->registerSinger(id, QStringLiteral("waveform"), singerInfo());
    }

}
