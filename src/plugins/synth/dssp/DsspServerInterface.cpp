// SPDX-FileCopyrightText: Team OpenVPI
// SPDX-License-Identifier: LGPL-3.0-or-later

#include "DsspServerInterface.h"
#include "DsspServerInterface_p.h"

#include <memory>

#include <QFileInfo>
#include <QFutureWatcher>
#include <QPromise>
#include <QVariantList>
#include <QVariantMap>

#include <synth/internal/DsspDeviceCatalog.h>
#include <synth/internal/DsspServerManager.h>

namespace Synth {

    namespace {

        DsspExecutionDevice deviceFromMap(const QVariantMap &map) {
            DsspExecutionDevice device;
            device.id = map.value(QStringLiteral("id")).toString();
            device.executionProvider = map.value(QStringLiteral("executionProvider")).toString();
            device.description = map.value(QStringLiteral("description")).toString();
            device.index = map.value(QStringLiteral("index")).toInt();
            return device;
        }

        DsspDeviceCatalogSnapshot snapshotFromCatalog(const Internal::DsspDeviceCatalog &catalog) {
            DsspDeviceCatalogSnapshot snapshot;
            for (const auto &value : catalog.providers()) {
                const auto map = value.toMap();
                snapshot.providers.append({
                    map.value(QStringLiteral("id")).toString(),
                    map.value(QStringLiteral("name")).toString(),
                });
            }
            const auto byProvider = catalog.devicesByProvider();
            for (auto it = byProvider.cbegin(); it != byProvider.cend(); ++it) {
                QList<DsspExecutionDevice> devices;
                for (const auto &entry : it.value().toList()) {
                    devices.append(deviceFromMap(entry.toMap()));
                }
                snapshot.devicesByProvider.insert(it.key(), std::move(devices));
            }
            const auto defaultMap = catalog.defaultDevice();
            if (!defaultMap.isEmpty()) {
                snapshot.defaultDevice = deviceFromMap(defaultMap);
            }
            return snapshot;
        }

    }

    DsspServerInterface::DsspServerInterface(Internal::DsspServerManager *manager, QObject *parent)
        : QObject(parent), d_ptr(new DsspServerInterfacePrivate(this)) {
        Q_D(DsspServerInterface);
        d->manager = manager;
        if (manager) {
            connect(manager, &Internal::DsspServerManager::stateChanged, this, &DsspServerInterface::statusChanged);
            connect(manager, &Internal::DsspServerManager::configurationChanged, this, &DsspServerInterface::statusChanged);
        }
    }

    DsspServerInterface::~DsspServerInterface() = default;

    DsspServerStatus DsspServerInterface::status() const {
        Q_D(const DsspServerInterface);
        DsspServerStatus result;
        if (!d->manager)
            return result;
        const auto config = d->manager->configuration();
        result.running = d->manager->running();
        result.canStart = d->manager->canStart();
        result.canStop = d->manager->canStop();
        result.canRestart = d->manager->canRestart();
        result.packageOperationActive = d->manager->packageOperationActive();
        result.statusText = d->manager->statusText();
        result.host = config.host;
        result.port = config.port;
        result.autoStart = config.autoStart;
        result.logLevel = config.logLevel;
        result.useDefaultDevice = config.useDefaultDevice;
        result.executionProvider = config.executionProvider;
        result.deviceId = config.deviceId;
        result.lastErrorMessage = d->manager->lastErrorMessage();
        return result;
    }

    bool DsspServerInterface::isConfigured() const {
        Q_D(const DsspServerInterface);
        return d->manager && !d->manager->executablePath().isEmpty();
    }

    bool DsspServerInterface::isRunning() const {
        Q_D(const DsspServerInterface);
        return d->manager && d->manager->running();
    }

    bool DsspServerInterface::isTransitioning() const {
        Q_D(const DsspServerInterface);
        return d->manager && d->manager->isTransitioning();
    }

    bool DsspServerInterface::canStart() const {
        Q_D(const DsspServerInterface);
        return d->manager && d->manager->canStart();
    }

    bool DsspServerInterface::canStop() const {
        Q_D(const DsspServerInterface);
        return d->manager && d->manager->canStop();
    }

    bool DsspServerInterface::canRestart() const {
        Q_D(const DsspServerInterface);
        return d->manager && d->manager->canRestart();
    }

    bool DsspServerInterface::isPackageOperationActive() const {
        Q_D(const DsspServerInterface);
        return d->manager && d->manager->packageOperationActive();
    }

    QString DsspServerInterface::statusText() const {
        Q_D(const DsspServerInterface);
        return d->manager ? d->manager->statusText() : QString{};
    }

    QFuture<DsspDeviceProbeResult> DsspServerInterface::probeDevices() const {
        Q_D(const DsspServerInterface);
        auto promise = std::make_shared<QPromise<DsspDeviceProbeResult>>();
        promise->start();
        auto future = promise->future();

        const auto executable = d->manager ? d->manager->executablePath() : QString{};
        if (executable.isEmpty() || !QFileInfo(executable).isFile()) {
            promise->addResult({
                false,
                false,
                {},
                tr("DiffSinger Synthesis Program is not configured or cannot be found."),
            });
            promise->finish();
            return future;
        }

        auto *catalog = new Internal::DsspDeviceCatalog(const_cast<DsspServerInterface *>(this));
        auto *watcher = new QFutureWatcher<DsspDeviceProbeResult>(catalog);
        auto completed = std::make_shared<bool>(false);
        const auto finish = [promise, catalog, completed](DsspDeviceProbeResult result) {
            if (*completed)
                return;
            *completed = true;
            if (!promise->isCanceled())
                promise->addResult(std::move(result));
            promise->finish();
            catalog->deleteLater();
        };

        connect(watcher, &QFutureWatcherBase::canceled, catalog, [catalog, finish] {
            catalog->cancel();
            finish({true, false, {}, tr("Device discovery was canceled.")});
        });
        connect(catalog, &Internal::DsspDeviceCatalog::finished, catalog, [catalog, finish](bool success) {
            if (!success) {
                finish({true, false, {}, catalog->errorMessage()});
                return;
            }
            finish({true, true, snapshotFromCatalog(*catalog), {}});
        });
        watcher->setFuture(future);
        catalog->refresh(executable);
        return future;
    }

    void DsspServerInterface::start() {
        Q_D(DsspServerInterface);
        if (d->manager)
            d->manager->start();
    }

    void DsspServerInterface::stop() {
        Q_D(DsspServerInterface);
        if (d->manager)
            d->manager->stop();
    }

    void DsspServerInterface::restart() {
        Q_D(DsspServerInterface);
        if (d->manager)
            d->manager->restart();
    }

}

#include "moc_DsspServerInterface.cpp"
