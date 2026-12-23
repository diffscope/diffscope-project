// SPDX-FileCopyrightText: Team OpenVPI
// SPDX-License-Identifier: LGPL-3.0-or-later

#include "SynthModuleBridge.h"

#include <algorithm>
#include <cmath>
#include <optional>
#include <utility>

#include <QJSEngine>
#include <QJSValueIterator>
#include <QJsonArray>
#include <QJsonObject>
#include <QList>
#include <QMap>
#include <QPointer>

#include <dspxmodelORM/SingingClip.h>

#include <coreplugin/ProjectWindowInterface.h>

#include <synth/ServiceTypes.h>
#include <synth/SynthInterface.h>
#include <synth/SynthesisTask.h>
#include <synth/SynthesisTaskManager.h>

namespace SynthBatchProcessModule::Internal {

    namespace {

        struct MergedArchitecture {
            Synth::ArchitectureMetadata metadata;
            QList<QUuid> serviceIds;
        };

        struct MergedSinger {
            Synth::SingerMetadata metadata;
            std::optional<Synth::GroupMetadata> group;
            QList<QUuid> serviceIds;
        };

        struct MergedCatalog {
            QMap<QString, MergedArchitecture> architectures;
            QStringList architectureOrder;
            QMap<QPair<QString, QString>, MergedSinger> singers;
            QList<QPair<QString, QString>> singerOrder;
        };

        std::optional<Synth::GroupMetadata> findGroup(const Synth::ServiceMetadata &metadata,
                                                      const QString &architectureId,
                                                      const QString &groupId) {
            if (groupId.isEmpty())
                return std::nullopt;
            for (const auto &group : metadata.groups()) {
                if (group.architectureId == architectureId && group.id == groupId)
                    return group;
            }
            return std::nullopt;
        }

        MergedCatalog buildMergedCatalog(const Synth::SynthInterface *synth) {
            MergedCatalog catalog;
            for (const auto &service : synth->serviceInstances()) {
                if (!service.isEnabled())
                    continue;
                const auto details = synth->serviceInstanceDetails(service.id());
                const auto metadata = details.metadata();
                for (const auto &arch : metadata.architectures()) {
                    auto it = catalog.architectures.find(arch.id());
                    if (it == catalog.architectures.end()) {
                        MergedArchitecture entry;
                        entry.metadata = arch;
                        entry.serviceIds.append(service.id());
                        catalog.architectures.insert(arch.id(), std::move(entry));
                        catalog.architectureOrder.append(arch.id());
                    } else {
                        if (!it->serviceIds.contains(service.id()))
                            it->serviceIds.append(service.id());
                        auto existingParams = it->metadata.parameters();
                        for (const auto &param : arch.parameters()) {
                            const auto id = param.toObject().value(QStringLiteral("id")).toString();
                            const bool dup = std::any_of(existingParams.cbegin(), existingParams.cend(), [&id](const QJsonValue &item) {
                                return item.toObject().value(QStringLiteral("id")).toString() == id;
                            });
                            if (!dup)
                                existingParams.append(param);
                        }
                        it->metadata.setParameters(existingParams);
                    }
                }
                for (const auto &singer : metadata.singers()) {
                    if (!catalog.architectures.contains(singer.architectureId()))
                        continue;
                    const QPair<QString, QString> key{singer.architectureId(), singer.id()};
                    auto it = catalog.singers.find(key);
                    if (it == catalog.singers.end()) {
                        MergedSinger entry;
                        entry.metadata = singer;
                        entry.group = findGroup(metadata, singer.architectureId(), singer.groupId());
                        entry.serviceIds.append(service.id());
                        catalog.singers.insert(key, std::move(entry));
                        catalog.singerOrder.append(key);
                    } else if (!it->serviceIds.contains(service.id())) {
                        it->serviceIds.append(service.id());
                    }
                }
            }
            return catalog;
        }

        QString healthStatusName(Synth::ServiceInstanceDetails::HealthStatus status) {
            switch (status) {
                case Synth::ServiceInstanceDetails::Disabled: return QStringLiteral("disabled");
                case Synth::ServiceInstanceDetails::Unknown: return QStringLiteral("unknown");
                case Synth::ServiceInstanceDetails::Checking: return QStringLiteral("checking");
                case Synth::ServiceInstanceDetails::Healthy: return QStringLiteral("healthy");
                case Synth::ServiceInstanceDetails::Error: return QStringLiteral("error");
            }
            return QStringLiteral("unknown");
        }

        QJSValue serviceInfoToJs(QJSEngine *engine,
                                 const Synth::ServiceInstanceConfiguration &config,
                                 const Synth::ServiceInstanceDetails &details,
                                 const Synth::SynthesisTaskManager *taskManager) {
            int runningCount = 0;
            int queuedCount = 0;
            if (taskManager) {
                for (auto *task : taskManager->tasksForService(config.id())) {
                    if (task->isActive() && !task->isQueued())
                        ++runningCount;
                    else if (task->isQueued())
                        ++queuedCount;
                }
            }
            auto result = engine->newObject();
            result.setProperty(QStringLiteral("id"), config.id().toString(QUuid::WithoutBraces));
            result.setProperty(QStringLiteral("enabled"), config.isEnabled());
            result.setProperty(QStringLiteral("name"), config.name());
            result.setProperty(QStringLiteral("baseUrl"), config.baseUrl().toString(QUrl::FullyEncoded));
            result.setProperty(QStringLiteral("host"), config.host());
            result.setProperty(QStringLiteral("port"), config.port());
            result.setProperty(QStringLiteral("useSsl"), config.useSsl());
            result.setProperty(QStringLiteral("endpointPrefix"), config.endpointPrefix());
            result.setProperty(QStringLiteral("authenticationEnabled"), config.authenticationEnabled());
            result.setProperty(QStringLiteral("requestTimeoutSeconds"), config.requestTimeoutSeconds());
            result.setProperty(QStringLiteral("retryCount"), config.retryCount());
            result.setProperty(QStringLiteral("taskConcurrency"), config.taskConcurrency());
            result.setProperty(QStringLiteral("globalConcurrency"), config.globalConcurrency());
            result.setProperty(QStringLiteral("healthCheckIntervalSeconds"), config.healthCheckIntervalSeconds());
            result.setProperty(QStringLiteral("healthStatus"), healthStatusName(details.healthStatus()));
            result.setProperty(QStringLiteral("maximumApiVersion"), details.maximumApiVersion());
            result.setProperty(QStringLiteral("selectedApiVersion"), details.selectedApiVersion());
            result.setProperty(QStringLiteral("lastHealthCheck"),
                               details.lastHealthCheck().isValid() ? engine->toScriptValue(details.lastHealthCheck()) : QJSValue(QJSValue::NullValue));
            result.setProperty(QStringLiteral("lastMetadataRefresh"),
                               details.lastMetadataRefresh().isValid() ? engine->toScriptValue(details.lastMetadataRefresh()) : QJSValue(QJSValue::NullValue));
            result.setProperty(QStringLiteral("metadataStale"), details.metadataStale());
            result.setProperty(QStringLiteral("errorMessage"),
                               details.errorMessage().isEmpty() ? QJSValue(QJSValue::NullValue) : QJSValue(details.errorMessage()));
            result.setProperty(QStringLiteral("runningTaskCount"), runningCount);
            result.setProperty(QStringLiteral("queuedTaskCount"), queuedCount);
            return result;
        }

        bool hasAnyHealthyService(const Synth::SynthInterface *synth) {
            for (const auto &service : synth->serviceInstances()) {
                if (!service.isEnabled())
                    continue;
                if (synth->serviceInstanceDetails(service.id()).healthStatus() == Synth::ServiceInstanceDetails::Healthy)
                    return true;
            }
            return false;
        }

    }

    QJSValue SynthModuleBridge::handleServices(const QString &operation, const QJSValue &args) {
        auto *synth = Synth::SynthInterface::instance();
        if (!synth)
            return failure(QStringLiteral("synth"), QStringLiteral("serviceUnavailable"));

        if (operation == QStringLiteral("services.refreshing"))
            return success(synth->isRefreshing());

        if (operation == QStringLiteral("services.getServices")) {
            const auto instances = synth->serviceInstances();
            auto list = m_engine->newArray(static_cast<uint>(instances.size()));
            for (qsizetype i = 0; i < instances.size(); ++i) {
                const auto &config = instances.at(i);
                list.setProperty(static_cast<quint32>(i),
                                 serviceInfoToJs(m_engine, config, synth->serviceInstanceDetails(config.id()), synth->taskManager()));
            }
            return success(list);
        }

        if (operation == QStringLiteral("services.getService")) {
            const auto id = QUuid::fromString(args.property(0).toString());
            if (id.isNull() || !synth->containsServiceInstance(id))
                return success(QJSValue(QJSValue::NullValue));
            const auto details = synth->serviceInstanceDetails(id);
            return success(serviceInfoToJs(m_engine, details.configuration(), details, synth->taskManager()));
        }

        if (operation == QStringLiteral("services.getServiceMetadata")) {
            const auto id = QUuid::fromString(args.property(0).toString());
            if (id.isNull() || !synth->containsServiceInstance(id))
                return success(QJSValue(QJSValue::NullValue));
            const auto details = synth->serviceInstanceDetails(id);
            const auto metadata = details.metadata();
            const auto settings = synth->synthesisSettings();
            const auto managedSingers = synth->managedSingerIds();
            const QList<QUuid> singleService{id};

            auto archsJs = m_engine->newArray();
            quint32 aIdx = 0;
            for (const auto &arch : metadata.architectures()) {
                archsJs.setProperty(aIdx++, architectureToJs(
                    arch, synth->managesArchitecture(arch.id()), singleService,
                    settings.architectureExtras.value(arch.id(), QJsonValue::Undefined)));
            }

            auto groupsJs = m_engine->newArray();
            quint32 gIdx = 0;
            for (const auto &group : metadata.groups())
                groupsJs.setProperty(gIdx++, groupToJs(group, id));

            auto singersJs = m_engine->newArray();
            quint32 sIdx = 0;
            for (const auto &singer : metadata.singers()) {
                const auto grp = findGroup(metadata, singer.architectureId(), singer.groupId());
                const bool managed = managedSingers.value(singer.architectureId()).contains(singer.id());
                singersJs.setProperty(sIdx++, singerToJs(singer, grp ? &*grp : nullptr, managed, singleService));
            }

            auto result = m_engine->newObject();
            result.setProperty(QStringLiteral("serviceId"), uuidToJs(id));
            result.setProperty(QStringLiteral("architectures"), archsJs);
            result.setProperty(QStringLiteral("groups"), groupsJs);
            result.setProperty(QStringLiteral("singers"), singersJs);
            return success(result);
        }

        if (operation == QStringLiteral("services.refresh")) {
            const bool wait = args.property(0).isUndefined() ? true : args.property(0).toBool();
            QJSValue error;
            const auto timeoutMs = parseTimeoutMs(args.property(1), error, this);
            if (!error.isUndefined())
                return error;

            if (!synth->isRefreshing())
                synth->refreshAll();

            if (wait && synth->isRefreshing()) {
                ProgressScope scope(this, nullptr, tr("Refreshing Synthesis Services"),
                                    tr("A batch script is refreshing synthesis services."), true);
                if (!scope.isActive())
                    return failure(QStringLiteral("core"), QStringLiteral("transactionConflict"));

                const auto outcome = waitWithProgress(
                    scope,
                    [&] { return !synth->isRefreshing(); },
                    {},
                    [&](QObject *ctx, const std::function<void()> &wakeup) {
                        QObject::connect(synth, &Synth::SynthInterface::refreshAllFinished, ctx, wakeup);
                        QObject::connect(synth, &Synth::SynthInterface::refreshingChanged, ctx, wakeup);
                    },
                    timeoutMs);
                if (outcome.timedOut)
                    return failure(QStringLiteral("synth"), QStringLiteral("timeout"));
                if (outcome.canceled)
                    return failure(QStringLiteral("synth"), QStringLiteral("canceled"));
            }

            const auto instances = synth->serviceInstances();
            auto list = m_engine->newArray(static_cast<uint>(instances.size()));
            for (qsizetype i = 0; i < instances.size(); ++i) {
                const auto &config = instances.at(i);
                list.setProperty(static_cast<quint32>(i),
                                 serviceInfoToJs(m_engine, config, synth->serviceInstanceDetails(config.id()), synth->taskManager()));
            }
            return success(list);
        }

        if (operation == QStringLiteral("services.getArchitectures") || operation == QStringLiteral("services.getArchitecture")
            || operation == QStringLiteral("services.getArchitectureSchema")) {
            const auto catalog = buildMergedCatalog(synth);
            const auto settings = synth->synthesisSettings();
            if (operation == QStringLiteral("services.getArchitectures")) {
                auto list = m_engine->newArray(static_cast<uint>(catalog.architectureOrder.size()));
                for (qsizetype i = 0; i < catalog.architectureOrder.size(); ++i) {
                    const auto &id = catalog.architectureOrder.at(i);
                    const auto &entry = catalog.architectures.value(id);
                    list.setProperty(static_cast<quint32>(i), architectureToJs(
                        entry.metadata, synth->managesArchitecture(id), entry.serviceIds,
                        settings.architectureExtras.value(id, QJsonValue::Undefined)));
                }
                return success(list);
            }
            const auto archId = args.property(0).toString();
            const auto it = catalog.architectures.constFind(archId);
            if (operation == QStringLiteral("services.getArchitectureSchema")) {
                auto out = m_engine->newObject();
                out.setProperty(QStringLiteral("found"), it != catalog.architectures.cend());
                out.setProperty(QStringLiteral("schema"),
                                it != catalog.architectures.cend() && !it->metadata.extraSchema().isUndefined() && !it->metadata.extraSchema().isNull()
                                    ? jsonToJs(it->metadata.extraSchema())
                                    : QJSValue(QJSValue::NullValue));
                return success(out);
            }
            if (it == catalog.architectures.cend())
                return success(QJSValue(QJSValue::NullValue));
            return success(architectureToJs(
                it->metadata, synth->managesArchitecture(archId), it->serviceIds,
                settings.architectureExtras.value(archId, QJsonValue::Undefined)));
        }

        if (operation == QStringLiteral("services.getSingers") || operation == QStringLiteral("services.getSinger")
            || operation == QStringLiteral("services.getSingerSchema")) {
            const auto catalog = buildMergedCatalog(synth);
            const auto managedSingers = synth->managedSingerIds();
            if (operation == QStringLiteral("services.getSingers")) {
                const bool hasArchFilter = !args.property(0).isUndefined();
                const auto filterArch = hasArchFilter ? args.property(0).toString() : QString{};
                auto list = m_engine->newArray();
                quint32 index = 0;
                for (const auto &key : catalog.singerOrder) {
                    if (hasArchFilter && key.first != filterArch)
                        continue;
                    const auto &entry = catalog.singers.value(key);
                    const bool managed = managedSingers.value(key.first).contains(key.second);
                    list.setProperty(index++, singerToJs(entry.metadata, entry.group ? &*entry.group : nullptr, managed, entry.serviceIds));
                }
                return success(list);
            }
            const auto archId = args.property(0).toString();
            const auto singerId = args.property(1).toString();
            const auto it = catalog.singers.constFind({archId, singerId});
            if (operation == QStringLiteral("services.getSingerSchema")) {
                auto out = m_engine->newObject();
                out.setProperty(QStringLiteral("found"), it != catalog.singers.cend());
                out.setProperty(QStringLiteral("schema"),
                                it != catalog.singers.cend() && !it->metadata.extraSchema().isUndefined() && !it->metadata.extraSchema().isNull()
                                    ? jsonToJs(it->metadata.extraSchema())
                                    : QJSValue(QJSValue::NullValue));
                return success(out);
            }
            if (it == catalog.singers.cend())
                return success(QJSValue(QJSValue::NullValue));
            const bool managed = managedSingers.value(archId).contains(singerId);
            return success(singerToJs(it->metadata, it->group ? &*it->group : nullptr, managed, it->serviceIds));
        }

        if (operation == QStringLiteral("services.getGroups")) {
            const bool hasArchFilter = !args.property(0).isUndefined();
            const auto filterArch = hasArchFilter ? args.property(0).toString() : QString{};
            const bool hasServiceFilter = !args.property(1).isUndefined();
            const auto filterService = hasServiceFilter ? QUuid::fromString(args.property(1).toString()) : QUuid{};
            auto list = m_engine->newArray();
            quint32 index = 0;
            for (const auto &service : synth->serviceInstances()) {
                if (!service.isEnabled())
                    continue;
                if (hasServiceFilter && (filterService.isNull() || service.id() != filterService))
                    continue;
                const auto details = synth->serviceInstanceDetails(service.id());
                for (const auto &group : details.metadata().groups()) {
                    if (hasArchFilter && group.architectureId != filterArch)
                        continue;
                    list.setProperty(index++, groupToJs(group, service.id()));
                }
            }
            return success(list);
        }

        if (operation == QStringLiteral("services.resolvePipeline")) {
            const auto kind = args.property(0).toString();
            std::optional<Synth::SynthesisContext> ctx;
            if (kind == QStringLiteral("clip")) {
                auto *clip = singingClip(args.property(1));
                if (!clip || !projectWindow(clip))
                    return failure(QStringLiteral("core"), QStringLiteral("invalidObject"));
                ctx = synth->buildSynthesisContext(clip);
                if (!ctx)
                    return success(QJSValue(QJSValue::NullValue));
            } else {
                const auto input = args.property(1);
                Synth::SynthesisContext parsed;
                parsed.architectureId = input.property(QStringLiteral("architectureId")).toString();
                const auto singersVal = input.property(QStringLiteral("singers"));
                const quint32 count = singersVal.property(QStringLiteral("length")).toUInt();
                for (quint32 i = 0; i < count; ++i) {
                    const auto s = singersVal.property(i);
                    Synth::SynthesisSinger singer;
                    singer.id = s.property(QStringLiteral("id")).toString();
                    const auto extraVal = s.property(QStringLiteral("extra"));
                    if (!extraVal.isUndefined() && !jsToJson(extraVal, &singer.extra, false))
                        return failure(QStringLiteral("type"), QStringLiteral("type"), QStringLiteral("Singer extra must be a finite JSON value."));
                    parsed.singers.append(std::move(singer));
                }
                const auto archExtraVal = input.property(QStringLiteral("architectureExtra"));
                if (!archExtraVal.isUndefined() && !jsToJson(archExtraVal, &parsed.architectureExtra, false))
                    return failure(QStringLiteral("type"), QStringLiteral("type"), QStringLiteral("architectureExtra must be a finite JSON value."));
                ctx = std::move(parsed);
            }

            const auto pipeline = synth->resolvePipeline(*ctx, true);
            if (!pipeline)
                return success(QJSValue(QJSValue::NullValue));

            const auto catalog = buildMergedCatalog(synth);
            const auto settings = synth->synthesisSettings();
            const auto archIt = catalog.architectures.constFind(pipeline->architecture.id());
            const auto serviceIds = archIt != catalog.architectures.cend() ? archIt->serviceIds : QList<QUuid>{pipeline->serviceId};
            return success(pipelineToJs(*pipeline, synth->managesArchitecture(pipeline->architecture.id()), serviceIds,
                                        settings.architectureExtras.value(pipeline->architecture.id(), QJsonValue::Undefined)));
        }

        if (operation == QStringLiteral("services.getSynthesisSettings")) {
            const auto settings = synth->synthesisSettings();
            auto extras = m_engine->newObject();
            for (auto it = settings.architectureExtras.cbegin(); it != settings.architectureExtras.cend(); ++it)
                extras.setProperty(it.key(), jsonToJs(it.value()));
            auto result = m_engine->newObject();
            result.setProperty(QStringLiteral("paddingBaseMilliseconds"), settings.paddingBaseMilliseconds);
            result.setProperty(QStringLiteral("paddingAdditionalMilliseconds"), settings.paddingAdditionalMilliseconds);
            result.setProperty(QStringLiteral("paddingGapMilliseconds"), settings.paddingGapMilliseconds);
            result.setProperty(QStringLiteral("restLyrics"), stringListToJs(settings.restLyrics));
            result.setProperty(QStringLiteral("parameterSampleRate"), settings.parameterSampleRate);
            result.setProperty(QStringLiteral("mixSampleRate"), settings.mixSampleRate);
            result.setProperty(QStringLiteral("architectureExtras"), extras);
            return success(result);
        }

        return failure(QStringLiteral("core"), QStringLiteral("unsupportedOperation"));
    }

    QJSValue SynthModuleBridge::handleInference(const QString &operation, const QJSValue &args) {
        auto *synth = Synth::SynthInterface::instance();
        auto *manager = synth ? synth->taskManager() : nullptr;
        if (!synth || !manager)
            return failure(QStringLiteral("synth"), QStringLiteral("serviceUnavailable"));

        const auto ctxKind = args.property(0).toString();
        const auto ctxValue = args.property(1);
        const auto payloadValue = args.property(2);
        const auto optsValue = args.property(3);

        Core::ProjectWindowInterface *window = nullptr;
        Synth::SynthesisContext ctx;
        if (ctxKind == QStringLiteral("clip")) {
            auto *clip = singingClip(ctxValue);
            window = clip ? projectWindow(clip) : nullptr;
            if (!clip || !window)
                return failure(QStringLiteral("core"), QStringLiteral("invalidObject"));
            const auto built = synth->buildSynthesisContext(clip);
            if (!built)
                return failure(QStringLiteral("synth"), QStringLiteral("invalidConfiguration"), tr("The singing clip has no configured synthesis sources."));
            ctx = *built;
        } else {
            const auto catalog = buildMergedCatalog(synth);
            const auto settings = synth->synthesisSettings();
            ctx.architectureId = ctxValue.property(QStringLiteral("architectureId")).toString();

            const auto archExtraVal = ctxValue.property(QStringLiteral("architectureExtra"));
            if (!archExtraVal.isUndefined()) {
                if (!jsToJson(archExtraVal, &ctx.architectureExtra, false))
                    return failure(QStringLiteral("type"), QStringLiteral("type"), QStringLiteral("architectureExtra must be a finite JSON value."));
            } else if (settings.architectureExtras.contains(ctx.architectureId)) {
                ctx.architectureExtra = settings.architectureExtras.value(ctx.architectureId);
            } else if (const auto archIt = catalog.architectures.constFind(ctx.architectureId);
                       archIt != catalog.architectures.cend() && !archIt->metadata.defaultArchExtra().isUndefined()) {
                ctx.architectureExtra = archIt->metadata.defaultArchExtra();
            } else {
                ctx.architectureExtra = QJsonValue::Null;
            }

            const auto singersVal = ctxValue.property(QStringLiteral("singers"));
            const quint32 count = singersVal.property(QStringLiteral("length")).toUInt();
            for (quint32 i = 0; i < count; ++i) {
                const auto s = singersVal.property(i);
                Synth::SynthesisSinger singer;
                singer.id = s.property(QStringLiteral("id")).toString();
                const auto extraVal = s.property(QStringLiteral("extra"));
                if (!extraVal.isUndefined()) {
                    if (!jsToJson(extraVal, &singer.extra, false))
                        return failure(QStringLiteral("type"), QStringLiteral("type"), QStringLiteral("Singer extra must be a finite JSON value."));
                } else if (const auto sIt = catalog.singers.constFind({ctx.architectureId, singer.id});
                           sIt != catalog.singers.cend() && !sIt->metadata.defaultExtra().isUndefined()) {
                    singer.extra = sIt->metadata.defaultExtra();
                } else {
                    singer.extra = QJsonValue::Null;
                }
                ctx.singers.append(std::move(singer));
            }
        }

        const auto pipeline = synth->resolvePipeline(ctx, true);
        if (!pipeline) {
            if (synth->resolvePipeline(ctx, false).has_value() || !hasAnyHealthyService(synth))
                return failure(QStringLiteral("synth"), QStringLiteral("serviceUnavailable"));
            return failure(QStringLiteral("synth"), QStringLiteral("unsupportedPipeline"));
        }

        Synth::SynthesisTaskOptions taskOpts;
        std::optional<qint64> timeoutMs;
        QString displayName;
        if (optsValue.isObject()) {
            const auto rc = optsValue.property(QStringLiteral("readCache"));
            if (!rc.isUndefined()) taskOpts.readCache = rc.toBool();
            const auto wc = optsValue.property(QStringLiteral("writeCache"));
            if (!wc.isUndefined()) taskOpts.writeCache = wc.toBool();
            const auto pr = optsValue.property(QStringLiteral("priority"));
            if (!pr.isUndefined()) taskOpts.priority = pr.toInt();
            QJSValue timeoutErr;
            timeoutMs = parseTimeoutMs(optsValue.property(QStringLiteral("timeoutMs")), timeoutErr, this);
            if (!timeoutErr.isUndefined())
                return timeoutErr;
            const auto dn = optsValue.property(QStringLiteral("displayName"));
            if (!dn.isUndefined()) displayName = dn.toString();
        }

        Synth::SynthesisTaskRequest request;
        request.context = ctx;
        request.displayName = displayName.isEmpty() ? operation : displayName;

        const auto parseMix = [&](const QJSValue &scoreVal, Synth::SynthesisScore &score, QJSValue &err) -> bool {
            const auto mixVal = scoreVal.property(QStringLiteral("mix"));
            if (ctx.singers.size() > 1) {
                if (mixVal.isUndefined()) {
                    err = failure(QStringLiteral("synth"), QStringLiteral("invalidConfiguration"), tr("mix is required when multiple singers are specified."));
                    return false;
                }
            }
            if (mixVal.isUndefined())
                return true;

            const auto srVal = mixVal.property(QStringLiteral("sampleRate"));
            score.mixSampleRate = srVal.isUndefined() ? 100.0 : srVal.toNumber();
            const auto weightsVal = mixVal.property(QStringLiteral("weights"));
            const quint32 singerCount = weightsVal.property(QStringLiteral("length")).toUInt();
            if (static_cast<qsizetype>(singerCount) != ctx.singers.size()) {
                err = failure(QStringLiteral("range"), QStringLiteral("range"), QStringLiteral("mix.weights length must equal context.singers.length."));
                return false;
            }
            if (singerCount == 0)
                return true;

            QList<QList<double>> curves;
            curves.reserve(static_cast<qsizetype>(singerCount));
            qsizetype frameCount = -1;
            for (quint32 s = 0; s < singerCount; ++s) {
                const auto curveVal = weightsVal.property(s);
                const quint32 len = curveVal.property(QStringLiteral("length")).toUInt();
                if (len == 0) {
                    err = failure(QStringLiteral("range"), QStringLiteral("range"), QStringLiteral("mix.weights curves must be non-empty."));
                    return false;
                }
                if (frameCount < 0)
                    frameCount = static_cast<qsizetype>(len);
                else if (static_cast<qsizetype>(len) != frameCount) {
                    err = failure(QStringLiteral("range"), QStringLiteral("range"), QStringLiteral("mix.weights curves must have equal length."));
                    return false;
                }
                QList<double> curve;
                curve.reserve(frameCount);
                for (quint32 f = 0; f < len; ++f) {
                    const double v = curveVal.property(f).toNumber();
                    if (!std::isfinite(v) || v < 0.0) {
                        err = failure(QStringLiteral("range"), QStringLiteral("range"), QStringLiteral("mix.weights values must be finite non-negative numbers."));
                        return false;
                    }
                    curve.append(v);
                }
                curves.append(std::move(curve));
            }

            if (singerCount == 1) {
                for (qsizetype f = 0; f < frameCount; ++f) {
                    if (curves.at(0).at(f) <= 0.0) {
                        err = failure(QStringLiteral("range"), QStringLiteral("range"), QStringLiteral("mix.weights frame sums must be positive."));
                        return false;
                    }
                }
                return true;
            }

            score.mix.reserve(frameCount);
            for (qsizetype f = 0; f < frameCount; ++f) {
                double sum = 0.0;
                for (quint32 s = 0; s < singerCount; ++s)
                    sum += curves.at(static_cast<qsizetype>(s)).at(f);
                if (!std::isfinite(sum) || sum <= 0.0) {
                    err = failure(QStringLiteral("range"), QStringLiteral("range"), QStringLiteral("mix.weights frame sums must be positive."));
                    return false;
                }
                QList<double> row;
                row.reserve(static_cast<qsizetype>(singerCount - 1));
                double prefix = 0.0;
                for (quint32 s = 0; s + 1 < singerCount; ++s) {
                    double w = std::clamp(curves.at(static_cast<qsizetype>(s)).at(f) / sum, 0.0, 1.0);
                    if (prefix + w > 1.0)
                        w = std::max(0.0, 1.0 - prefix);
                    prefix += w;
                    row.append(w);
                }
                score.mix.append(std::move(row));
            }
            return true;
        };

        const auto parseScoreCommon = [&](const QJSValue &scoreVal, bool timedPhonemes, bool withParameters, Synth::SynthesisScore &score, QJSValue &err) -> bool {
            score.pieceDuration = scoreVal.property(QStringLiteral("pieceDuration")).toNumber();
            const auto notesVal = scoreVal.property(QStringLiteral("notes"));
            const quint32 noteCount = notesVal.property(QStringLiteral("length")).toUInt();
            score.notes.reserve(static_cast<qsizetype>(noteCount));
            for (quint32 i = 0; i < noteCount; ++i) {
                const auto n = notesVal.property(i);
                Synth::SynthesisScoreNote note;
                note.gap = n.property(QStringLiteral("gap")).toNumber();
                note.duration = n.property(QStringLiteral("duration")).toNumber();
                note.cent = n.property(QStringLiteral("cent")).toInt();
                const auto slurVal = n.property(QStringLiteral("slur"));
                note.slur = !slurVal.isUndefined() && slurVal.toBool();
                note.pronunciation = n.property(QStringLiteral("pronunciation")).toString();
                note.language = n.property(QStringLiteral("language")).toString();
                const auto phsVal = n.property(QStringLiteral("phonemes"));
                const quint32 phCount = phsVal.property(QStringLiteral("length")).toUInt();
                note.phonemes.reserve(static_cast<qsizetype>(phCount));
                for (quint32 j = 0; j < phCount; ++j) {
                    const auto ph = phsVal.property(j);
                    Synth::SynthesisPhoneme phoneme;
                    phoneme.token = ph.property(QStringLiteral("token")).toString();
                    phoneme.onset = ph.property(QStringLiteral("onset")).toBool();
                    phoneme.language = ph.property(QStringLiteral("language")).toString();
                    phoneme.start = timedPhonemes ? ph.property(QStringLiteral("start")).toNumber() : 0.0;
                    note.phonemes.append(std::move(phoneme));
                }
                score.notes.append(std::move(note));
            }

            if (!parseMix(scoreVal, score, err))
                return false;

            if (withParameters) {
                const auto paramsVal = scoreVal.property(QStringLiteral("parameters"));
                if (paramsVal.isObject()) {
                    QJSValueIterator it(paramsVal);
                    while (it.hasNext()) {
                        it.next();
                        const auto pObj = it.value();
                        Synth::SynthesisParameter param;
                        const auto srVal = pObj.property(QStringLiteral("sampleRate"));
                        param.sampleRate = srVal.isUndefined() ? 100.0 : srVal.toNumber();
                        const auto vals = pObj.property(QStringLiteral("values"));
                        const quint32 len = vals.property(QStringLiteral("length")).toUInt();
                        param.values.reserve(static_cast<qsizetype>(len));
                        for (quint32 k = 0; k < len; ++k)
                            param.values.append(vals.property(k).toNumber());
                        score.parameters.insert(it.name(), std::move(param));
                    }
                }
            }
            return true;
        };

        QJSValue scoreErr;
        if (operation == QStringLiteral("inference.predictPronunciation")) {
            request.type = Synth::SynthesisTaskType::Pronunciation;
            const quint32 count = payloadValue.property(QStringLiteral("length")).toUInt();
            request.lyricNotes.reserve(static_cast<qsizetype>(count));
            for (quint32 i = 0; i < count; ++i) {
                const auto n = payloadValue.property(i);
                const auto langVal = n.property(QStringLiteral("language"));
                const auto lang = langVal.isUndefined() || langVal.toString().isEmpty()
                    ? pipeline->defaultLanguage
                    : langVal.toString();
                const auto langIt = pipeline->group.languages.constFind(lang);
                if (langIt == pipeline->group.languages.cend() || langIt->pronunciationMode == Synth::PronunciationMode::Skip)
                    return failure(QStringLiteral("synth"), QStringLiteral("unsupportedPipeline"), tr("Pronunciation prediction is unsupported for language \"%1\".").arg(lang));
                request.lyricNotes.append({n.property(QStringLiteral("lyric")).toString(), lang});
            }
        } else if (operation == QStringLiteral("inference.predictPhonemes")) {
            request.type = Synth::SynthesisTaskType::Phoneme;
            const quint32 count = payloadValue.property(QStringLiteral("length")).toUInt();
            request.pronunciationNotes.reserve(static_cast<qsizetype>(count));
            for (quint32 i = 0; i < count; ++i) {
                const auto n = payloadValue.property(i);
                const auto langVal = n.property(QStringLiteral("language"));
                const auto lang = langVal.isUndefined() || langVal.toString().isEmpty()
                    ? pipeline->defaultLanguage
                    : langVal.toString();
                const auto langIt = pipeline->group.languages.constFind(lang);
                if (langIt == pipeline->group.languages.cend() || langIt->phonemeMode == Synth::PhonemeMode::Skip)
                    return failure(QStringLiteral("synth"), QStringLiteral("unsupportedPipeline"), tr("Phoneme prediction is unsupported for language \"%1\".").arg(lang));
                Synth::SynthesisPronunciationNote note;
                note.pronunciation = n.property(QStringLiteral("pronunciation")).toString();
                note.language = lang;
                const auto startVal = n.property(QStringLiteral("syllableSliceStart"));
                const auto endVal = n.property(QStringLiteral("syllableSliceEnd"));
                if (!startVal.isUndefined()) note.syllableSliceStart = startVal.toInt();
                if (!endVal.isUndefined()) note.syllableSliceEnd = endVal.toInt();
                request.pronunciationNotes.append(std::move(note));
            }
        } else if (operation == QStringLiteral("inference.predictDuration")) {
            if (pipeline->group.durationMode == Synth::DurationMode::Skip)
                return failure(QStringLiteral("synth"), QStringLiteral("unsupportedPipeline"), tr("Duration prediction is unsupported by this pipeline."));
            request.type = Synth::SynthesisTaskType::Duration;
            if (!parseScoreCommon(payloadValue, false, false, request.score, scoreErr))
                return scoreErr;
        } else if (operation == QStringLiteral("inference.predictParameters")) {
            request.type = Synth::SynthesisTaskType::Parameter;
            if (!parseScoreCommon(payloadValue, true, true, request.score, scoreErr))
                return scoreErr;
            const auto reqVal = payloadValue.property(QStringLiteral("requestedParameters"));
            const quint32 count = reqVal.property(QStringLiteral("length")).toUInt();
            for (quint32 i = 0; i < count; ++i) {
                const auto paramId = reqVal.property(i).toString();
                if (!pipeline->isParameterPredictable(paramId))
                    return failure(QStringLiteral("synth"), QStringLiteral("unsupportedPipeline"), tr("Parameter \"%1\" cannot be predicted by this pipeline.").arg(paramId));
                request.score.requestedParameters.append(paramId);
            }
        } else if (operation == QStringLiteral("inference.synthesizeAudio")) {
            request.type = Synth::SynthesisTaskType::Audio;
            if (!parseScoreCommon(payloadValue, true, true, request.score, scoreErr))
                return scoreErr;
        } else {
            return failure(QStringLiteral("core"), QStringLiteral("unsupportedOperation"));
        }

        QObject consumer;
        QPointer<Synth::SynthesisTask> task = manager->enqueue(request, taskOpts, &consumer);
        if (!task)
            return failure(QStringLiteral("synth"), QStringLiteral("serviceUnavailable"));

        ProgressScope scope(this, window, tr("Running Synthesis Inference"),
                            tr("A batch script is running synthesis inference."), true);
        if (!scope.isActive()) {
            manager->cancel(task);
            return failure(QStringLiteral("core"), QStringLiteral("transactionConflict"));
        }

        QObject progressReceiver;
        const auto updateProgress = [&] {
            if (!task)
                return;
            if (task->state() == Synth::SynthesisTask::Synthesizing)
                scope.setProgress(task->progress());
            else
                scope.setIndeterminate();
        };
        updateProgress();
        QObject::connect(task, &Synth::SynthesisTask::stateChanged, &progressReceiver, updateProgress);
        QObject::connect(task, &Synth::SynthesisTask::progressChanged, &progressReceiver, updateProgress);

        const auto outcome = waitWithProgress(
            scope,
            [&] { return !task || task->isFinished(); },
            [&] {
                if (task && !task->isFinished())
                    manager->cancel(task);
            },
            [&](QObject *ctx, const std::function<void()> &wakeup) {
                if (!task)
                    return;
                QObject::connect(task, &Synth::SynthesisTask::finished, ctx, wakeup);
                QObject::connect(task, &QObject::destroyed, ctx, wakeup);
            },
            timeoutMs);

        if (outcome.timedOut)
            return failure(QStringLiteral("synth"), QStringLiteral("timeout"));
        if (outcome.canceled)
            return failure(QStringLiteral("synth"), QStringLiteral("canceled"));
        if (!task || task->state() != Synth::SynthesisTask::Succeeded) {
            return failure(QStringLiteral("synth"), QStringLiteral("synthesisFailed"),
                           task ? task->errorMessage() : QString{}, {},
                           task ? task->errorPayload() : QJsonValue::Undefined);
        }

        const auto taskResult = task->result();
        if (operation == QStringLiteral("inference.predictPronunciation")) {
            auto notesJs = m_engine->newArray(static_cast<uint>(taskResult.pronunciations.size()));
            for (qsizetype i = 0; i < taskResult.pronunciations.size(); ++i) {
                const auto &p = taskResult.pronunciations.at(i);
                auto item = m_engine->newObject();
                item.setProperty(QStringLiteral("pronunciation"), p.pronunciation);
                item.setProperty(QStringLiteral("candidates"), stringListToJs(p.candidates));
                notesJs.setProperty(static_cast<quint32>(i), item);
            }
            auto out = m_engine->newObject();
            out.setProperty(QStringLiteral("notes"), notesJs);
            out.setProperty(QStringLiteral("fromCache"), taskResult.fromCache);
            return success(out);
        }

        if (operation == QStringLiteral("inference.predictPhonemes") || operation == QStringLiteral("inference.predictDuration")) {
            auto notesJs = m_engine->newArray(static_cast<uint>(taskResult.phonemes.size()));
            for (qsizetype i = 0; i < taskResult.phonemes.size(); ++i) {
                const auto &phList = taskResult.phonemes.at(i);
                auto arr = m_engine->newArray(static_cast<uint>(phList.size()));
                for (qsizetype j = 0; j < phList.size(); ++j) {
                    const auto &ph = phList.at(j);
                    auto obj = m_engine->newObject();
                    obj.setProperty(QStringLiteral("token"), ph.token);
                    obj.setProperty(QStringLiteral("onset"), ph.onset);
                    obj.setProperty(QStringLiteral("language"), ph.language);
                    obj.setProperty(QStringLiteral("start"), ph.start);
                    arr.setProperty(static_cast<quint32>(j), obj);
                }
                notesJs.setProperty(static_cast<quint32>(i), arr);
            }
            auto out = m_engine->newObject();
            out.setProperty(QStringLiteral("notes"), notesJs);
            out.setProperty(QStringLiteral("fromCache"), taskResult.fromCache);
            return success(out);
        }

        if (operation == QStringLiteral("inference.predictParameters")) {
            auto paramsJs = m_engine->newObject();
            for (auto it = taskResult.parameters.cbegin(); it != taskResult.parameters.cend(); ++it) {
                auto vals = m_engine->newArray(static_cast<uint>(it->values.size()));
                for (qsizetype i = 0; i < it->values.size(); ++i)
                    vals.setProperty(static_cast<quint32>(i), it->values.at(i));
                auto pObj = m_engine->newObject();
                pObj.setProperty(QStringLiteral("values"), vals);
                pObj.setProperty(QStringLiteral("sampleRate"), it->sampleRate);
                paramsJs.setProperty(it.key(), pObj);
            }
            auto out = m_engine->newObject();
            out.setProperty(QStringLiteral("parameters"), paramsJs);
            out.setProperty(QStringLiteral("fromCache"), taskResult.fromCache);
            return success(out);
        }

        const auto decoded = decodeAudioFile(taskResult.audioFilePath, QStringLiteral("synth"), QStringLiteral("audioUnavailable"));
        if (!decoded.property(QStringLiteral("ok")).toBool())
            return decoded;
        auto out = m_engine->newObject();
        out.setProperty(QStringLiteral("audio"), decoded.property(QStringLiteral("value")));
        out.setProperty(QStringLiteral("fromCache"), taskResult.fromCache);
        return success(out);
    }

}
