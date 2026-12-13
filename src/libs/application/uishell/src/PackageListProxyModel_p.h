// SPDX-FileCopyrightText: Team OpenVPI
// SPDX-License-Identifier: LGPL-3.0-or-later

#ifndef UISHELL_PACKAGELISTPROXYMODEL_P_H
#define UISHELL_PACKAGELISTPROXYMODEL_P_H

#include <qqmlintegration.h>

#include <QIdentityProxyModel>
#include <QString>
#include <QVariantMap>

namespace UIShell {

    class PackageListProxyModel : public QIdentityProxyModel {
        Q_OBJECT
        QML_NAMED_ELEMENT(PackageListProxyModel)
    public:
        explicit PackageListProxyModel(QObject *parent = nullptr);
        ~PackageListProxyModel() override;

        QHash<int, QByteArray> roleNames() const override;

        Q_INVOKABLE static QModelIndex invalidIndex() {
            return QModelIndex();
        }
        Q_INVOKABLE QModelIndex packageModelIndex(int index) const;
        Q_INVOKABLE QVariantMap packageData(int row) const;

        Q_INVOKABLE QModelIndex entryIndex(const QModelIndex &index) const;
        Q_INVOKABLE QModelIndex singerModelIndexForIndex(const QModelIndex &index) const;

        Q_INVOKABLE QModelIndex packageModelIndexForIndex(const QModelIndex &index) const;
        Q_INVOKABLE QModelIndex dependencyRootIndexForIndex(const QModelIndex &index) const;
        Q_INVOKABLE QModelIndex singerRootIndexForIndex(const QModelIndex &index) const;
        Q_INVOKABLE QModelIndex otherContributionRootIndexForIndex(const QModelIndex &index) const;

        Q_INVOKABLE bool isSingerOrSingerRootIndex(const QModelIndex &index) const;
        Q_INVOKABLE bool isOtherContributionOrRootIndex(const QModelIndex &index) const;
        Q_INVOKABLE bool isPackageIndex(const QModelIndex &index) const;
        Q_INVOKABLE bool isDependencyRootIndex(const QModelIndex &index) const;

        Q_INVOKABLE int findPackageIndex(const QString &id, const QString &version) const;

        Q_INVOKABLE int packageIndexForIndex(const QModelIndex &index) const;

    private:
        bool isSingerIndex(const QModelIndex &index) const;
        bool isOtherContributionIndex(const QModelIndex &index) const;
    };

}

#endif // UISHELL_PACKAGELISTPROXYMODEL_P_H
