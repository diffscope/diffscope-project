// SPDX-FileCopyrightText: Team OpenVPI
// SPDX-License-Identifier: LGPL-3.0-or-later

#ifndef DIFFSCOPE_SYNTH_INTERNAL_METADATACONVERTER_H
#define DIFFSCOPE_SYNTH_INTERNAL_METADATACONVERTER_H

#include <QJsonArray>
#include <QUuid>

#include <synth/ServiceTypes.h>
#include <synth/internal/Dtos.h>

namespace Synth::Internal::MetadataConverter {

    ArchitectureMetadata architecture(const Api::V1::ArchitectureMetadata &source);
    SingerMetadata singer(const Api::V1::SingerInfo &source, const Api::V1::GroupMetadata &group,
                          const ArchitectureMetadata &architecture, const QUuid &serviceId);
    QJsonArray demos(const Api::V1::SingerDemoAudioList &source);

}

#endif // DIFFSCOPE_SYNTH_INTERNAL_METADATACONVERTER_H
