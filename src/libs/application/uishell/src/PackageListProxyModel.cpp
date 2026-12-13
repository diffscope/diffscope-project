// SPDX-FileCopyrightText: Team OpenVPI
// SPDX-License-Identifier: LGPL-3.0-or-later

#include "PackageListProxyModel_p.h"

#include <uishell/USDef.h>

namespace UIShell {

    PackageListProxyModel::PackageListProxyModel(QObject *parent)
        : QIdentityProxyModel(parent) {
    }

    PackageListProxyModel::~PackageListProxyModel() = default;

    QHash<int, QByteArray> PackageListProxyModel::roleNames() const {
        static const QHash<int, QByteArray> m{
            {USDef::PR_IdRole, "id"},
            {USDef::PR_VersionRole, "version"},
            {USDef::PR_PathRole, "path"},
            {USDef::PR_InstallationTimeRole, "installationTime"},
            {USDef::PR_NameRole, "name"},
            {USDef::PR_DescriptionRole, "description"},
            {USDef::PR_VendorRole, "vendor"},
            {USDef::PR_ReadmePathRole, "readmePath"},
            {USDef::PR_LicensePathRole, "licensePath"},
            {USDef::PR_UrlRole, "url"},
            {USDef::PR_CategoryRole, "category"},
            {USDef::PR_InterfaceRole, "interfaceId"},
            {USDef::PR_LevelRole, "level"},
            {USDef::PR_VariantRole, "variant"},
            {USDef::PR_MetadataErrorRole, "metadataError"},
            {USDef::PR_AvatarPathRole, "avatarPath"},
            {USDef::PR_BackgroundPathRole, "backgroundPath"},
            {USDef::PR_DemoAudioPathRole, "demoAudioPath"},
        };
        return m;
    }

    QModelIndex PackageListProxyModel::packageModelIndex(int index) const {
        return this->index(index, 0);
    }

    QVariantMap PackageListProxyModel::packageData(int row) const {
        const auto index = packageModelIndex(row);
        const auto roles = roleNames();
        QVariantMap result;
        for (auto it = roles.cbegin(); it != roles.cend(); ++it)
            result.insert(QString::fromUtf8(it.value()), data(index, it.key()));
        return result;
    }

    QModelIndex PackageListProxyModel::entryIndex(const QModelIndex &index) const {
        const auto singerRootIndex = this->singerRootIndexForIndex(index);
        if (!singerRootIndex.isValid() || rowCount(singerRootIndex) == 0) {
            const auto otherContributionRootIndex = this->otherContributionRootIndexForIndex(index);
            if (!otherContributionRootIndex.isValid() || rowCount(otherContributionRootIndex) == 0) {
                return singerRootIndex;
            }
            return otherContributionRootIndex;
        }
        return this->index(0, 0, singerRootIndex);
    }

    QModelIndex PackageListProxyModel::singerModelIndexForIndex(const QModelIndex &index) const {
        if (isSingerIndex(index)) {
            return index;
        }

        const auto singerRootIndex = this->singerRootIndexForIndex(index);
        if (!singerRootIndex.isValid() || rowCount(singerRootIndex) == 0) {
            return singerRootIndex;
        }

        return this->index(0, 0, singerRootIndex);
    }

    QModelIndex PackageListProxyModel::packageModelIndexForIndex(const QModelIndex &index) const {
        if (!index.isValid() || index.model() != this) {
            return {};
        }

        auto packageIndex = index;
        while (packageIndex.parent().isValid()) {
            packageIndex = packageIndex.parent();
        }

        return packageIndex;
    }

    QModelIndex PackageListProxyModel::dependencyRootIndexForIndex(const QModelIndex &index) const {
        const auto packageIndex = packageModelIndexForIndex(index);
        return packageIndex.isValid() ? this->index(USDef::PI_Dependencies, 0, packageIndex) : QModelIndex();
    }

    QModelIndex PackageListProxyModel::singerRootIndexForIndex(const QModelIndex &index) const {
        const auto packageIndex = packageModelIndexForIndex(index);
        return packageIndex.isValid() ? this->index(USDef::PI_Singers, 0, packageIndex) : QModelIndex();
    }

    QModelIndex PackageListProxyModel::otherContributionRootIndexForIndex(const QModelIndex &index) const {
        const auto packageIndex = packageModelIndexForIndex(index);
        return packageIndex.isValid() ? this->index(USDef::PI_OtherContributions, 0, packageIndex) : QModelIndex();
    }

    bool PackageListProxyModel::isSingerOrSingerRootIndex(const QModelIndex &index) const {
        if (!index.isValid() || index.model() != this) {
            return false;
        }

        if (isSingerIndex(index)) {
            return true;
        }

        return index.row() == USDef::PI_Singers &&
               index.parent().isValid() &&
               !index.parent().parent().isValid();
    }

    bool PackageListProxyModel::isOtherContributionOrRootIndex(const QModelIndex &index) const {
        if (!index.isValid() || index.model() != this) {
            return false;
        }

        if (isOtherContributionIndex(index)) {
            return true;
        }

        return index.row() == USDef::PI_OtherContributions &&
               index.parent().isValid() &&
               !index.parent().parent().isValid();
    }

    bool PackageListProxyModel::isPackageIndex(const QModelIndex &index) const {
        return index.isValid() &&
               index.model() == this &&
               !index.parent().isValid();
    }

    bool PackageListProxyModel::isDependencyRootIndex(const QModelIndex &index) const {
        return index.isValid() &&
               index.model() == this &&
               index.row() == USDef::PI_Dependencies &&
               index.parent().isValid() &&
               !index.parent().parent().isValid();
    }

    int PackageListProxyModel::findPackageIndex(const QString &id, const QString &version) const {
        for (int i = 0; i < rowCount(); ++i) {
            const auto packageIndex = index(i, 0);
            if (data(packageIndex, USDef::PR_IdRole).toString() == id &&
                data(packageIndex, USDef::PR_VersionRole).toString() == version) {
                return i;
            }
        }
        return -1;
    }

    int PackageListProxyModel::packageIndexForIndex(const QModelIndex &index) const {
        if (!index.isValid() || index.model() != this) {
            return -1;
        }

        auto packageIndex = index;
        while (packageIndex.parent().isValid()) {
            packageIndex = packageIndex.parent();
        }

        return packageIndex.row();
    }

    bool PackageListProxyModel::isSingerIndex(const QModelIndex &index) const {
        if (!index.isValid() || index.model() != this) {
            return false;
        }

        const auto parentIndex = index.parent();
        return parentIndex.isValid() &&
               parentIndex.row() == USDef::PI_Singers &&
               parentIndex.parent().isValid() &&
               !parentIndex.parent().parent().isValid();
    }

    bool PackageListProxyModel::isOtherContributionIndex(const QModelIndex &index) const {
        if (!index.isValid() || index.model() != this) {
            return false;
        }

        const auto parentIndex = index.parent();
        return parentIndex.isValid() &&
               parentIndex.row() == USDef::PI_OtherContributions &&
               parentIndex.parent().isValid() &&
               !parentIndex.parent().parent().isValid();
    }

}
