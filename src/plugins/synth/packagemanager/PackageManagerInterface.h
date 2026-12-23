// SPDX-FileCopyrightText: Team OpenVPI
// SPDX-License-Identifier: LGPL-3.0-or-later

#ifndef DIFFSCOPE_SYNTH_PACKAGEMANAGERINTERFACE_H
#define DIFFSCOPE_SYNTH_PACKAGEMANAGERINTERFACE_H

#include <optional>

#include <QDateTime>
#include <QFuture>
#include <QList>
#include <QMetaType>
#include <QObject>
#include <QScopedPointer>
#include <QString>

#include <synth/synthglobal.h>

namespace Synth {

    namespace Internal {
        class PackageManagerController;
        class SynthPlugin;
    }

    struct SYNTH_EXPORT PackageSummary {
        QString id;
        QString version;
        QString name;
        QString description;
        QString vendor;
        QDateTime installedAt;

        bool operator==(const PackageSummary &) const = default;
        bool operator!=(const PackageSummary &) const = default;
    };

    struct SYNTH_EXPORT PackageDependency {
        QString id;
        QString version;

        bool operator==(const PackageDependency &) const = default;
        bool operator!=(const PackageDependency &) const = default;
    };

    struct SYNTH_EXPORT PackageContribution {
        QString id;
        QString category;

        bool operator==(const PackageContribution &) const = default;
        bool operator!=(const PackageContribution &) const = default;
    };

    struct SYNTH_EXPORT PackageSingerContribution {
        QString id;
        QString category{QStringLiteral("singer")};
        QString name;
        QString interfaceName;
        std::optional<qint64> level;
        QString variant;
        QString metadataError;
        bool hasAvatar{};
        bool hasBackground{};
        bool hasDemoAudio{};

        bool operator==(const PackageSingerContribution &) const = default;
        bool operator!=(const PackageSingerContribution &) const = default;
    };

    struct SYNTH_EXPORT PackageDetails {
        PackageSummary summary;
        QString url;
        bool hasReadme{};
        bool hasLicense{};
        QList<PackageDependency> dependencies;
        QList<PackageSingerContribution> singers;
        QList<PackageContribution> otherContributions;

        bool operator==(const PackageDetails &) const = default;
        bool operator!=(const PackageDetails &) const = default;
    };

    struct SYNTH_EXPORT PackageListResult {
        bool available{true};
        bool ok{};
        QList<PackageSummary> packages;
        QString errorMessage;
    };

    struct SYNTH_EXPORT PackageDetailsResult {
        bool available{true};
        bool ok{};
        bool found{};
        PackageDetails details;
        QString errorMessage;
    };

    class PackageManagerInterfacePrivate;

    class SYNTH_EXPORT PackageManagerInterface : public QObject {
        Q_OBJECT
        Q_DECLARE_PRIVATE(PackageManagerInterface)
        Q_PROPERTY(bool operationActive READ isOperationActive NOTIFY operationActiveChanged)

    public:
        ~PackageManagerInterface() override;

        bool isOperationActive() const;
        bool hasCachedPackages() const;
        QList<PackageSummary> cachedPackages() const;

        QFuture<PackageListResult> queryPackages(bool refresh = false) const;
        QFuture<PackageDetailsResult> queryPackageDetails(const QString &id, const QString &version) const;

    Q_SIGNALS:
        void operationActiveChanged();

    private:
        friend class Internal::SynthPlugin;

        explicit PackageManagerInterface(Internal::PackageManagerController *controller, QObject *parent = nullptr);

        QScopedPointer<PackageManagerInterfacePrivate> d_ptr;
    };

}

Q_DECLARE_METATYPE(Synth::PackageSummary)
Q_DECLARE_METATYPE(Synth::PackageDependency)
Q_DECLARE_METATYPE(Synth::PackageContribution)
Q_DECLARE_METATYPE(Synth::PackageSingerContribution)
Q_DECLARE_METATYPE(Synth::PackageDetails)
Q_DECLARE_METATYPE(Synth::PackageListResult)
Q_DECLARE_METATYPE(Synth::PackageDetailsResult)

#endif // DIFFSCOPE_SYNTH_PACKAGEMANAGERINTERFACE_H
