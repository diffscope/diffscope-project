// SPDX-FileCopyrightText: Team OpenVPI
// SPDX-License-Identifier: LGPL-3.0-or-later

#include "PackageManagerInterface.h"
#include "PackageManagerInterface_p.h"

#include <utility>

#include <QLocale>
#include <QPromise>
#include <QtConcurrentRun>

#include <synth/internal/PackageManagerController.h>
#include <synth/internal/PackageManagerSettings.h>
#include <synth/internal/PackageManagerUtils.h>

namespace Synth {

    PackageManagerInterface::PackageManagerInterface(Internal::PackageManagerController *controller, QObject *parent)
        : QObject(parent), d_ptr(new PackageManagerInterfacePrivate(this)) {
        Q_D(PackageManagerInterface);
        d->controller = controller;
        if (controller) {
            connect(controller, &Internal::PackageManagerController::packageOperationActiveChanged,
                    this, &PackageManagerInterface::operationActiveChanged);
            connect(controller, &Internal::PackageManagerController::installingChanged,
                    this, &PackageManagerInterface::operationActiveChanged);
            connect(controller, &Internal::PackageManagerController::uninstallingChanged,
                    this, &PackageManagerInterface::operationActiveChanged);
        }
    }

    PackageManagerInterface::~PackageManagerInterface() = default;

    bool PackageManagerInterface::isOperationActive() const {
        Q_D(const PackageManagerInterface);
        return d->controller && (d->controller->packageOperationActive() || d->controller->installing() || d->controller->uninstalling());
    }

    bool PackageManagerInterface::hasCachedPackages() const {
        Q_D(const PackageManagerInterface);
        return d->controller && d->controller->hasCurrentPackages();
    }

    QList<PackageSummary> PackageManagerInterface::cachedPackages() const {
        Q_D(const PackageManagerInterface);
        return d->controller ? d->controller->cachedPackageSummaries() : QList<PackageSummary>{};
    }

    QFuture<PackageListResult> PackageManagerInterface::queryPackages(bool refresh) const {
        Q_D(const PackageManagerInterface);
        if (!refresh && d->controller && d->controller->hasCurrentPackages()) {
            QPromise<PackageListResult> promise;
            promise.start();
            promise.addResult({true, true, d->controller->cachedPackageSummaries(), {}});
            promise.finish();
            return promise.future();
        }
        const auto executable = Internal::PackageManagerSettings::dspmPath();
        const auto directory = Internal::PackageManagerSettings::packageDir();
        const auto timeoutSeconds = Internal::PackageManagerSettings::timeoutSeconds();
        const QLocale locale;
        return QtConcurrent::run([executable, directory, timeoutSeconds, locale](QPromise<PackageListResult> &promise) {
            const auto query = Internal::queryInstalledPackageList(
                executable, directory, timeoutSeconds, locale, [&promise] { return promise.isCanceled(); });
            if (promise.isCanceled() || query.cancelled)
                return;
            PackageListResult result;
            result.available = query.available;
            result.ok = query.ok;
            result.errorMessage = query.errorMessage;
            result.packages.reserve(query.packages.size());
            for (const auto &record : query.packages)
                result.packages.append(record.summary);
            promise.addResult(std::move(result));
        });
    }

    QFuture<PackageDetailsResult> PackageManagerInterface::queryPackageDetails(const QString &id, const QString &version) const {
        const auto executable = Internal::PackageManagerSettings::dspmPath();
        const auto directory = Internal::PackageManagerSettings::packageDir();
        const auto timeoutSeconds = Internal::PackageManagerSettings::timeoutSeconds();
        const QLocale locale;
        return QtConcurrent::run([executable, directory, timeoutSeconds, locale, id, version](QPromise<PackageDetailsResult> &promise) {
            const auto query = Internal::queryInstalledPackageDetails(
                executable, directory, timeoutSeconds, locale, id, version, [&promise] { return promise.isCanceled(); });
            if (promise.isCanceled() || query.cancelled)
                return;
            PackageDetailsResult result;
            result.available = query.available;
            result.ok = query.ok;
            result.found = query.found;
            result.details = query.details.details;
            result.errorMessage = query.errorMessage;
            promise.addResult(std::move(result));
        });
    }

}

#include "moc_PackageManagerInterface.cpp"
