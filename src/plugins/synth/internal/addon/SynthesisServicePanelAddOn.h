// SPDX-FileCopyrightText: Team OpenVPI
// SPDX-License-Identifier: LGPL-3.0-or-later

#ifndef DIFFSCOPE_SYNTH_SYNTHESISSERVICEPANELADDON_H
#define DIFFSCOPE_SYNTH_SYNTHESISSERVICEPANELADDON_H

#include <CoreApi/windowinterface.h>

class QAbstractItemModel;

namespace Synth::Internal {

    class ServiceStatusModel;

}

namespace Synth {

    class SynthInterface;
    class SynthesisTaskManager;

}

namespace Synth::Internal {

    class SynthesisServicePanelAddOn : public Core::WindowInterfaceAddOn {
        Q_OBJECT
        Q_PROPERTY(QAbstractItemModel *serviceModel READ serviceModel CONSTANT)
        Q_PROPERTY(bool refreshing READ refreshing NOTIFY refreshingChanged)
    public:
        explicit SynthesisServicePanelAddOn(QObject *parent = nullptr);
        ~SynthesisServicePanelAddOn() override;

        void initialize() override;
        void extensionsInitialized() override;
        bool delayedInitialize() override;

        QAbstractItemModel *serviceModel() const;
        bool refreshing() const;

        Q_INVOKABLE void refreshAll();
        Q_INVOKABLE bool removeFailedTask(QObject *taskObject);
        Q_INVOKABLE bool cancelTask(QObject *taskObject);
        Q_INVOKABLE void clearFailedTasks();

    Q_SIGNALS:
        void refreshingChanged();

    private:
        SynthInterface *m_synth{};
        SynthesisTaskManager *m_taskManager{};
        ServiceStatusModel *m_model{};
    };

}

#endif // DIFFSCOPE_SYNTH_SYNTHESISSERVICEPANELADDON_H
