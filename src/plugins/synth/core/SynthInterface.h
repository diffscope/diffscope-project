// SPDX-FileCopyrightText: Team OpenVPI
// SPDX-License-Identifier: LGPL-3.0-or-later

#ifndef DIFFSCOPE_SYNTH_SYNTHINTERFACE_H
#define DIFFSCOPE_SYNTH_SYNTHINTERFACE_H

#include <functional>
#include <optional>

#include <QList>
#include <QMap>
#include <QObject>
#include <QScopedPointer>
#include <QString>
#include <QStringList>
#include <QUuid>

#include <synth/ServiceTypes.h>
#include <synth/SynthesisModel.h>
#include <synth/synthglobal.h>

class QQmlComponent;

namespace dspx {
    class SingingClip;
}

namespace Synth {

    namespace Internal {
        class ArchitecturePage;
        class SynthPlugin;
        class SynthService;
    }

    class AudioExtractionService;
    class DsspServerInterface;
    class PackageManagerInterface;
    class SynthesisTaskManager;
    class SynthInterfacePrivate;

    class SYNTH_EXPORT SynthInterface : public QObject {
        Q_OBJECT
        Q_DECLARE_PRIVATE(SynthInterface)
        Q_PROPERTY(bool refreshing READ isRefreshing NOTIFY refreshingChanged)

    public:
        ~SynthInterface() override;

        static SynthInterface *instance();

        QList<ServiceInstanceConfiguration> serviceInstances() const;
        ServiceInstanceDetails serviceInstanceDetails(const QUuid &id) const;
        bool containsServiceInstance(const QUuid &id) const;
        bool isRefreshing() const;
        Q_INVOKABLE void refreshAll();

        QStringList managedArchitectureIds() const;
        bool managesArchitecture(const QString &architectureId) const;
        QMap<QString, QStringList> managedSingerIds() const;
        QStringList managedSingerIds(const QString &architectureId) const;

        SynthesisSettings synthesisSettings() const;
        std::optional<SynthesisContext> buildSynthesisContext(dspx::SingingClip *clip) const;
        std::optional<SynthesisPipeline> resolvePipeline(const SynthesisContext &context, bool healthyOnly = false) const;

        SynthesisTaskManager *taskManager() const;
        AudioExtractionService *audioExtractionService() const;
        DsspServerInterface *dsspServer() const;
        PackageManagerInterface *packageManager() const;

        // Registers built-in control panels and returns whether registration succeeded.
        // Rejects an empty, padded, or duplicate ID and null components. Component ownership remains with the caller.
        bool registerBuiltInArchitecture(const QString &architectureId, QQmlComponent *architectureControlPanelComponent, QQmlComponent *singerControlPanelComponent);
        QStringList builtInArchitectureIds() const;
        bool isBuiltInArchitecture(const QString &architectureId) const;
        QQmlComponent *builtInArchitecturePanel(const QString &architectureId) const;
        QQmlComponent *builtInSingerPanel(const QString &architectureId) const;

    Q_SIGNALS:
        void serviceInstancesChanged();
        void serviceInstanceDetailsChanged(const QUuid &id);
        void refreshingChanged();
        void refreshAllFinished();
        void managedArchitecturesChanged();
        void controlPanelsChanged();

    private:
        friend class Internal::ArchitecturePage;
        friend class Internal::SynthPlugin;
        friend class Internal::SynthService;

        explicit SynthInterface(QObject *parent = nullptr);
        void setServiceInstances(const QList<ServiceInstanceConfiguration> &instances);
        void setServiceInstanceDetails(const ServiceInstanceDetails &details);
        void removeServiceInstanceDetails(const QUuid &id);
        void setRefreshing(bool refreshing);
        void notifyRefreshAllFinished();
        void setRefreshHandler(std::function<void()> handler);
        void setManagedSingers(const QMap<QString, QStringList> &managedSingers);
        void clearParameterRuntime();
        void setTaskManager(SynthesisTaskManager *taskManager);
        void setAudioExtractionService(AudioExtractionService *service);
        void setDsspServer(DsspServerInterface *server);
        void setPackageManager(PackageManagerInterface *packageManager);
        void reloadControlPanels();

        QScopedPointer<SynthInterfacePrivate> d_ptr;
    };

}

#endif // DIFFSCOPE_SYNTH_SYNTHINTERFACE_H
