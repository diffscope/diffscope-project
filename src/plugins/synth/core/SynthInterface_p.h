// SPDX-FileCopyrightText: Team OpenVPI
// SPDX-License-Identifier: LGPL-3.0-or-later

#ifndef DIFFSCOPE_SYNTH_SYNTHINTERFACE_P_H
#define DIFFSCOPE_SYNTH_SYNTHINTERFACE_P_H

#include <synth/SynthInterface.h>

#include <functional>

#include <QHash>
#include <QMap>
#include <QPointer>
#include <QQmlComponent>

namespace Synth {

    class SynthInterfacePrivate {
        Q_DECLARE_PUBLIC(SynthInterface)

    public:
        explicit SynthInterfacePrivate(SynthInterface *q) : q_ptr(q) {}

        SynthInterface *q_ptr{};
        QList<ServiceInstanceConfiguration> serviceInstances;
        QHash<QUuid, ServiceInstanceDetails> serviceDetails;
        QMap<QString, QStringList> managedSingers;
        bool refreshing{};
        std::function<void()> refreshHandler;
        SynthesisTaskManager *taskManager{};
        AudioExtractionService *audioExtractionService{};
        DsspServerInterface *dsspServer{};
        PackageManagerInterface *packageManager{};
        struct ControlPanels {
            QPointer<QQmlComponent> architecture;
            QPointer<QQmlComponent> singer;
        };
        QHash<QString, ControlPanels> builtInArchitectures;
    };

}

#endif // DIFFSCOPE_SYNTH_SYNTHINTERFACE_P_H
