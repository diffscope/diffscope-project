// SPDX-FileCopyrightText: Team OpenVPI
// SPDX-License-Identifier: LGPL-3.0-or-later

#ifndef DIFFSCOPE_APPINSTALL_RELEASECATALOG_H
#define DIFFSCOPE_APPINSTALL_RELEASECATALOG_H

#include <functional>

#include <QHash>
#include <QList>
#include <QString>
#include <QUrl>

#include <appinstall/AppInstallGlobal.h>

class QObject;

namespace AppInstall {

    enum class CatalogChannel { Stable, Beta, Nightly };
    using CatalogVersions = QHash<CatalogChannel, QString>;
    using CatalogVersionsHandler = std::function<void(const CatalogVersions &versions, const QString &errorMessage)>;

    // Queries the latest indexed version of each requested channel. Empty channels are omitted.
    // Invokes the handler with an error message on failure. Destroying the context cancels the query.
    APPINSTALL_EXPORT void queryLatestCatalogVersions(const QUrl &catalogUrl, const QList<CatalogChannel> &channels, QObject *context, CatalogVersionsHandler finished);

}

#endif // DIFFSCOPE_APPINSTALL_RELEASECATALOG_H
