// SPDX-FileCopyrightText: Team OpenVPI
// SPDX-License-Identifier: LGPL-3.0-or-later

#include "SynthInterface.h"
#include "SynthInterface_p.h"

#include <algorithm>
#include <utility>

#include <QJsonDocument>
#include <QJsonObject>
#include <QSet>
#include <QSettings>

#include <CoreApi/runtimeinterface.h>

#include <synth/AudioExtractionService.h>
#include <synth/DsspServerInterface.h>
#include <synth/PackageManagerInterface.h>
#include <synth/SynthesisTaskManager.h>
#include <synth/internal/ParameterRuntimeRegistry.h>
#include <synth/internal/SynthesisProjectInput.h>

namespace Synth {

    namespace {

        SynthInterface *s_instance{};

    }

    SynthInterface::SynthInterface(QObject *parent)
        : QObject(parent), d_ptr(new SynthInterfacePrivate(this)) {
        Q_ASSERT(!s_instance);
        s_instance = this;
    }

    SynthInterface::~SynthInterface() {
        if (s_instance == this)
            s_instance = nullptr;
    }

    SynthInterface *SynthInterface::instance() {
        return s_instance;
    }

    QList<ServiceInstanceConfiguration> SynthInterface::serviceInstances() const {
        Q_D(const SynthInterface);
        return d->serviceInstances;
    }

    ServiceInstanceDetails SynthInterface::serviceInstanceDetails(const QUuid &id) const {
        Q_D(const SynthInterface);
        const auto details = d->serviceDetails.constFind(id);
        if (details != d->serviceDetails.cend())
            return *details;
        const auto configuration = std::find_if(
            d->serviceInstances.cbegin(), d->serviceInstances.cend(),
            [&id](const auto &candidate) { return candidate.id() == id; }
        );
        ServiceInstanceDetails result;
        if (configuration != d->serviceInstances.cend()) {
            result.setConfiguration(*configuration);
            result.setHealthStatus(configuration->isEnabled() ? ServiceInstanceDetails::Unknown : ServiceInstanceDetails::Disabled);
        }
        return result;
    }

    bool SynthInterface::containsServiceInstance(const QUuid &id) const {
        Q_D(const SynthInterface);
        return std::any_of(d->serviceInstances.cbegin(), d->serviceInstances.cend(), [&id](const auto &configuration) { return configuration.id() == id; });
    }

    bool SynthInterface::isRefreshing() const {
        Q_D(const SynthInterface);
        return d->refreshing;
    }

    void SynthInterface::refreshAll() {
        Q_D(SynthInterface);
        if (d->refreshHandler)
            d->refreshHandler();
    }

    QStringList SynthInterface::managedArchitectureIds() const {
        Q_D(const SynthInterface);
        return d->managedSingers.keys();
    }

    bool SynthInterface::managesArchitecture(const QString &architectureId) const {
        Q_D(const SynthInterface);
        return d->managedSingers.contains(architectureId);
    }

    QMap<QString, QStringList> SynthInterface::managedSingerIds() const {
        Q_D(const SynthInterface);
        return d->managedSingers;
    }

    QStringList SynthInterface::managedSingerIds(const QString &architectureId) const {
        Q_D(const SynthInterface);
        return d->managedSingers.value(architectureId);
    }

    SynthesisSettings SynthInterface::synthesisSettings() const {
        SynthesisSettings result;
        auto *settings = Core::RuntimeInterface::settings();
        if (!settings)
            return result;
        settings->beginGroup(QStringLiteral("org.diffscope.synth.synthesis"));
        result.paddingBaseMilliseconds = settings->value(QStringLiteral("piecePaddingBaseMs"), result.paddingBaseMilliseconds).toDouble();
        result.paddingAdditionalMilliseconds = settings->value(QStringLiteral("piecePaddingAdditionalMs"), result.paddingAdditionalMilliseconds).toDouble();
        result.paddingGapMilliseconds = settings->value(QStringLiteral("piecePaddingGapMs"), result.paddingGapMilliseconds).toDouble();
        result.restLyrics = settings->value(QStringLiteral("pieceRestLyrics"), result.restLyrics).toStringList();
        result.parameterSampleRate = std::max(1, settings->value(QStringLiteral("parameterSampleRate"), result.parameterSampleRate).toInt());
        result.mixSampleRate = std::max(1, settings->value(QStringLiteral("mixSampleRate"), result.mixSampleRate).toInt());
        settings->endGroup();

        settings->beginGroup(QStringLiteral("org.diffscope.synth.architecture"));
        QJsonParseError error;
        const auto document = QJsonDocument::fromJson(
            settings->value(QStringLiteral("architectureExtras")).toByteArray(), &error
        );
        settings->endGroup();
        if (error.error == QJsonParseError::NoError && document.isObject()) {
            const auto object = document.object();
            for (auto it = object.constBegin(); it != object.constEnd(); ++it)
                result.architectureExtras.insert(it.key(), it.value());
        }
        return result;
    }

    std::optional<SynthesisContext> SynthInterface::buildSynthesisContext(dspx::SingingClip *clip) const {
        return Internal::ProjectInput::buildSynthesisContext(clip);
    }

    std::optional<SynthesisPipeline> SynthInterface::resolvePipeline(const SynthesisContext &context, bool healthyOnly) const {
        Q_D(const SynthInterface);
        const auto search = [&](bool requireHealthy) -> std::optional<SynthesisPipeline> {
            for (const auto &service : d->serviceInstances) {
                if (!service.isEnabled())
                    continue;
                const auto details = serviceInstanceDetails(service.id());
                if (details.healthStatus() == ServiceInstanceDetails::Disabled)
                    continue;
                if ((details.healthStatus() == ServiceInstanceDetails::Healthy) != requireHealthy)
                    continue;
                if (const auto pipeline = details.metadata().resolvePipeline(context, service.id()))
                    return pipeline;
            }
            return std::nullopt;
        };
        if (const auto healthy = search(true))
            return healthy;
        if (healthyOnly)
            return std::nullopt;
        return search(false);
    }

    SynthesisTaskManager *SynthInterface::taskManager() const {
        Q_D(const SynthInterface);
        return d->taskManager;
    }

    AudioExtractionService *SynthInterface::audioExtractionService() const {
        Q_D(const SynthInterface);
        return d->audioExtractionService;
    }

    DsspServerInterface *SynthInterface::dsspServer() const {
        Q_D(const SynthInterface);
        return d->dsspServer;
    }

    PackageManagerInterface *SynthInterface::packageManager() const {
        Q_D(const SynthInterface);
        return d->packageManager;
    }

    bool SynthInterface::registerBuiltInArchitecture(const QString &architectureId, QQmlComponent *architectureControlPanelComponent, QQmlComponent *singerControlPanelComponent) {
        Q_D(SynthInterface);
        if (architectureId.isEmpty() || architectureId != architectureId.trimmed() ||
            d->builtInArchitectures.contains(architectureId) || !architectureControlPanelComponent || !singerControlPanelComponent)
            return false;
        d->builtInArchitectures.insert(architectureId, {architectureControlPanelComponent, singerControlPanelComponent});
        connect(architectureControlPanelComponent, &QObject::destroyed, this, &SynthInterface::reloadControlPanels);
        if (singerControlPanelComponent != architectureControlPanelComponent)
            connect(singerControlPanelComponent, &QObject::destroyed, this, &SynthInterface::reloadControlPanels);
        Q_EMIT controlPanelsChanged();
        return true;
    }

    QStringList SynthInterface::builtInArchitectureIds() const {
        Q_D(const SynthInterface);
        auto ids = d->builtInArchitectures.keys();
        ids.sort();
        return ids;
    }

    bool SynthInterface::isBuiltInArchitecture(const QString &architectureId) const {
        Q_D(const SynthInterface);
        return d->builtInArchitectures.contains(architectureId);
    }

    QQmlComponent *SynthInterface::builtInArchitecturePanel(const QString &architectureId) const {
        Q_D(const SynthInterface);
        return d->builtInArchitectures.value(architectureId).architecture;
    }

    QQmlComponent *SynthInterface::builtInSingerPanel(const QString &architectureId) const {
        Q_D(const SynthInterface);
        return d->builtInArchitectures.value(architectureId).singer;
    }

    void SynthInterface::reloadControlPanels() {
        Q_EMIT controlPanelsChanged();
    }

    void SynthInterface::setServiceInstances(const QList<ServiceInstanceConfiguration> &instances) {
        Q_D(SynthInterface);
        if (d->serviceInstances == instances)
            return;
        d->serviceInstances = instances;
        QSet<QUuid> liveIds;
        QList<QUuid> changedDetailIds;
        for (const auto &instance : instances) {
            liveIds.insert(instance.id());
            auto details = d->serviceDetails.find(instance.id());
            if (details != d->serviceDetails.end() && details->configuration() != instance) {
                details->setConfiguration(instance);
                changedDetailIds.append(instance.id());
            }
        }
        QList<QUuid> removedDetailIds;
        for (auto iterator = d->serviceDetails.begin(); iterator != d->serviceDetails.end();) {
            if (!liveIds.contains(iterator.key())) {
                removedDetailIds.append(iterator.key());
                iterator = d->serviceDetails.erase(iterator);
            } else {
                ++iterator;
            }
        }
        Q_EMIT serviceInstancesChanged();
        for (const auto &id : std::as_const(changedDetailIds))
            Q_EMIT serviceInstanceDetailsChanged(id);
        for (const auto &id : std::as_const(removedDetailIds))
            Q_EMIT serviceInstanceDetailsChanged(id);
    }

    void SynthInterface::setServiceInstanceDetails(const ServiceInstanceDetails &details) {
        Q_D(SynthInterface);
        const auto id = details.configuration().id();
        if (id.isNull() || d->serviceDetails.value(id) == details)
            return;
        d->serviceDetails.insert(id, details);
        Q_EMIT serviceInstanceDetailsChanged(id);
    }

    void SynthInterface::removeServiceInstanceDetails(const QUuid &id) {
        Q_D(SynthInterface);
        if (!d->serviceDetails.remove(id))
            return;
        Q_EMIT serviceInstanceDetailsChanged(id);
    }

    void SynthInterface::setRefreshing(bool refreshing) {
        Q_D(SynthInterface);
        if (d->refreshing == refreshing)
            return;
        d->refreshing = refreshing;
        Q_EMIT refreshingChanged();
    }

    void SynthInterface::notifyRefreshAllFinished() {
        Q_EMIT refreshAllFinished();
    }

    void SynthInterface::setRefreshHandler(std::function<void()> handler) {
        Q_D(SynthInterface);
        d->refreshHandler = std::move(handler);
    }

    void SynthInterface::setManagedSingers(const QMap<QString, QStringList> &managedSingers) {
        Q_D(SynthInterface);
        if (d->managedSingers == managedSingers)
            return;
        d->managedSingers = managedSingers;
        Q_EMIT managedArchitecturesChanged();
    }

    void SynthInterface::clearParameterRuntime() {
        Internal::ParameterRuntimeRegistry::instance().clear();
    }

    void SynthInterface::setTaskManager(SynthesisTaskManager *taskManager) {
        Q_D(SynthInterface);
        d->taskManager = taskManager;
    }

    void SynthInterface::setAudioExtractionService(AudioExtractionService *service) {
        Q_D(SynthInterface);
        d->audioExtractionService = service;
    }

    void SynthInterface::setDsspServer(DsspServerInterface *server) {
        Q_D(SynthInterface);
        d->dsspServer = server;
    }

    void SynthInterface::setPackageManager(PackageManagerInterface *packageManager) {
        Q_D(SynthInterface);
        d->packageManager = packageManager;
    }

}

#include "moc_SynthInterface.cpp"
