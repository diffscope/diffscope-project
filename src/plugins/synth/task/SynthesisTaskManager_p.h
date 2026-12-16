// SPDX-FileCopyrightText: Team OpenVPI
// SPDX-License-Identifier: LGPL-3.0-or-later

#ifndef DIFFSCOPE_SYNTH_SYNTHESISTASKMANAGER_P_H
#define DIFFSCOPE_SYNTH_SYNTHESISTASKMANAGER_P_H

#include <synth/SynthesisTaskManager.h>

#include <functional>
#include <memory>
#include <optional>
#include <type_traits>
#include <utility>

#include <QDateTime>
#include <QFuture>
#include <QFutureWatcher>
#include <QHash>
#include <QJsonObject>
#include <QList>
#include <QMap>
#include <QMetaObject>
#include <QPointer>
#include <QPromise>
#include <QSet>
#include <QStringList>
#include <QThread>

#include <synth/ServiceTypes.h>
#include <synth/SynthesisTask.h>
#include <synth/internal/ApiClient.h>
#include <synth/internal/SynthesisPipeline.h>
#include <synth/internal/SynthesisTaskCache.h>
#include <synth/private/SynthesisTask_p.h>

class QNetworkAccessManager;
class QNetworkReply;
class QUrl;

namespace Synth {

    class SynthesisTaskManagerPrivate {
        Q_DECLARE_PUBLIC(SynthesisTaskManager)

    public:
        enum class ServiceAvailability {
            Ready,
            Waiting,
            Unavailable,
        };

        struct ServiceResolution {
            ServiceAvailability availability{ServiceAvailability::Unavailable};
            std::optional<ServiceInstanceConfiguration> service;
        };

        struct EnvironmentTagEntry {
            QString tag;
            QDateTime expiresAt;
        };

        struct PendingEnvironmentTag {
            QList<QPointer<SynthesisTask>> tasks;
            QList<std::shared_ptr<void>> resources;
        };

        explicit SynthesisTaskManagerPrivate(SynthesisTaskManager *q);
        ~SynthesisTaskManagerPrivate();

        static QString counterKey(const QUuid &serviceId, SynthesisTaskType type);

        ServiceResolution resolveService(const SynthesisContext &context) const;
        static bool providesContext(const ServiceInstanceDetails &details, const SynthesisContext &context);
        Internal::SynthesisPipeline synthesisPipeline(const ServiceInstanceConfiguration &service, const SynthesisContext &context) const;

        QJsonObject cacheEnvelope(const ServiceInstanceConfiguration &service, const SynthesisTaskRequest &request, const QString &environmentTag) const;
        QByteArray taskCacheKey(const ServiceInstanceConfiguration &service, const SynthesisTaskRequest &request, const QString &environmentTag) const;
        static QByteArray parameterCacheKey(const QJsonObject &baseEnvelope, const QString &target, const QStringList &dependsOn, const QMap<QString, SynthesisParameter> &parameters, const QSet<QString> &unavailableParameters = {});

        void setService(SynthesisTask *task, const ServiceInstanceConfiguration &service);
        void setState(SynthesisTask *task, SynthesisTask::State state, const QString &error = {}, const QJsonValue &errorPayload = QJsonValue::Undefined);
        Internal::Api::StreamUpdateHandler streamUpdateHandler(SynthesisTask *task);
        bool canStart(const ServiceInstanceConfiguration &service, SynthesisTaskType type) const;
        void pump();
        void start(SynthesisTask *task, const ServiceInstanceConfiguration &service);
        void releaseSlot(SynthesisTask *task);
        void complete(SynthesisTask *task, SynthesisTaskResult result);
        void fail(SynthesisTask *task, const QString &message, const QJsonValue &payload = QJsonValue::Undefined);
        void fail(SynthesisTask *task, const Internal::Api::ApiError &error);
        void finishCanceled(SynthesisTask *task);
        void requeue(SynthesisTask *task, const std::optional<ServiceInstanceConfiguration> &service = std::nullopt);
        void appendExchanges(SynthesisTask *task, const QList<Internal::Api::ApiExchange> &exchanges);
        void appendExchange(SynthesisTask *task, const Internal::Api::ApiExchange &exchange);
        void publishDiagnostics(SynthesisTask *task);
        QJsonObject diagnosticDocument(SynthesisTask *task, const QString &message) const;
        void persistDiagnostics(SynthesisTask *task, const QString &message);
        void trimDiagnostics();
        void reloadDiagnosticsSettings();
        void reloadCacheSettings();
        void scheduleCollection(SynthesisTask *task);
        void collect(SynthesisTask *task);

        template <typename Operation>
        void queueCacheWork(Operation operation) const {
            QMetaObject::invokeMethod(cache, [cache = cache, operation = std::move(operation)]() mutable {
                operation(*cache);
            }, Qt::QueuedConnection);
        }

        template <typename Operation>
        auto queryCache(Operation operation) const {
            using Result = std::invoke_result_t<Operation, Internal::SynthesisTaskCache &>;
            auto promise = std::make_shared<QPromise<Result>>();
            promise->start();
            auto future = promise->future();
            queueCacheWork([promise, operation = std::move(operation)](Internal::SynthesisTaskCache &cache) mutable {
                if (!promise->isCanceled()) {
                    promise->addResult(operation(cache));
                }
                promise->finish();
            });
            return future;
        }

        template <typename Operation, typename Callback>
        void watchCache(SynthesisTask *task, Operation operation, Callback callback) {
            using Result = std::invoke_result_t<Operation, Internal::SynthesisTaskCache &>;
            auto future = queryCache(std::move(operation));
            auto watcher = new QFutureWatcher<Result>(q_ptr);
            cancelFunctions.insert(task, [future]() mutable { future.cancel(); });
            QObject::connect(watcher, &QFutureWatcherBase::finished, q_ptr, [this, watcher, task = QPointer<SynthesisTask>(task), resources = SynthesisTaskPrivate::retainResources(task), callback = std::move(callback)]() mutable {
                Q_UNUSED(resources);
                watcher->deleteLater();
                if (!task || !task->isActive())
                    return;
                cancelFunctions.remove(task);
                callback(task.data(), watcher->result());
            });
            watcher->setFuture(future);
        }

        template <typename T, typename Callback>
        void watch(SynthesisTask *task, QFuture<Internal::Api::ApiResult<T>> future, Callback callback) {
            auto watcher = new QFutureWatcher<Internal::Api::ApiResult<T>>(q_ptr);
            cancelFunctions.insert(task, [future]() mutable { future.cancel(); });
            QObject::connect(watcher, &QFutureWatcherBase::finished, q_ptr, [this, watcher, task = QPointer<SynthesisTask>(task), resources = SynthesisTaskPrivate::retainResources(task), callback = std::move(callback)]() mutable {
                Q_UNUSED(resources);
                watcher->deleteLater();
                if (!task || task->isFinished())
                    return;
                cancelFunctions.remove(task);
                if (watcher->future().isCanceled()) {
                    finishCanceled(task);
                    return;
                }
                const auto result = watcher->result();
                appendExchanges(task, result.exchanges());
                callback(std::move(result));
            });
            watcher->setFuture(future);
        }

        QByteArray environmentKey(const ServiceInstanceConfiguration &service, const SynthesisContext &context) const;
        void obtainEnvironmentTag(SynthesisTask *task, const ServiceInstanceConfiguration &service);
        void requestEnvironmentTag(const QByteArray &key, const ServiceInstanceConfiguration &service, const SynthesisContext &context);
        void execute(SynthesisTask *task, const ServiceInstanceConfiguration &service, const QString &environmentTag);
        void executeCacheMiss(SynthesisTask *task, const ServiceInstanceConfiguration &service, const QString &environmentTag, const QByteArray &key);
        void maybeWriteAndComplete(SynthesisTask *task, const QByteArray &key, SynthesisTaskResult result);
        void executePronunciation(SynthesisTask *task, const ServiceInstanceConfiguration &service, const QString &environmentTag, const QByteArray &key);
        void executePhoneme(SynthesisTask *task, const ServiceInstanceConfiguration &service, const QString &environmentTag, const QByteArray &key);
        void executeDuration(SynthesisTask *task, const ServiceInstanceConfiguration &service, const QString &environmentTag, const QByteArray &key);
        void executeParameter(SynthesisTask *task, const ServiceInstanceConfiguration &service, const QString &environmentTag);
        void requestParameters(SynthesisTask *task, const ServiceInstanceConfiguration &service, const Internal::SynthesisPipeline &pipeline, const QJsonObject &cacheEnvelope, SynthesisTaskRequest requestModel, SynthesisTaskResult combined);
        void executeAudio(SynthesisTask *task, const ServiceInstanceConfiguration &service, const QString &environmentTag, const QByteArray &key);

        QString suffixForMime(const QString &mimeName) const;
        void finishAudioBytes(SynthesisTask *task, const QByteArray &key, const QByteArray &bytes, const QString &suffix);
        void materializeAudio(SynthesisTask *task, const ServiceInstanceConfiguration &service, const QByteArray &key, const QString &location);
        static int effectivePort(const QUrl &url);
        static bool sameOrigin(const QUrl &left, const QUrl &right);
        void downloadAudio(SynthesisTask *task, const ServiceInstanceConfiguration &service, const QByteArray &key, const QUrl &url, int redirectCount);

        SynthesisTaskManager *q_ptr{};
        Internal::Api::ApiClient *apiClient{};
        QNetworkAccessManager *networkManager{};
        QThread cacheThread;
        Internal::SynthesisTaskCache *cache{};
        qint64 maximumDownloadBytes{};
        int environmentTagTtlSeconds{};
        QList<SynthesisTask *> tasks;
        QList<SynthesisTask *> queue;
        QHash<QUuid, int> activeByService;
        QHash<QString, int> activeByServiceAndType;
        QHash<SynthesisTask *, std::function<void()>> cancelFunctions;
        QHash<QByteArray, EnvironmentTagEntry> environmentTags;
        QHash<QByteArray, PendingEnvironmentTag> pendingEnvironmentTags;
        QHash<SynthesisTask *, QList<Internal::Api::ApiExchange>> diagnosticExchanges;
        QString diagnosticsRoot;
        qint64 diagnosticsMaximumBytes{qint64(256) * 1024 * 1024};
        int diagnosticsExpiryDays{7};
        bool shuttingDown{};
    };

}

#endif // DIFFSCOPE_SYNTH_SYNTHESISTASKMANAGER_P_H
