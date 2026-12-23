// SPDX-FileCopyrightText: Team OpenVPI
// SPDX-License-Identifier: LGPL-3.0-or-later

#ifndef DIFFSCOPE_SYNTH_INTERNAL_PACKAGEMANAGERCONTROLLER_H
#define DIFFSCOPE_SYNTH_INTERNAL_PACKAGEMANAGERCONTROLLER_H

#include <functional>

#include <QList>
#include <QObject>
#include <QPointer>
#include <QQueue>
#include <QSet>
#include <QStandardItemModel>
#include <QString>
#include <QUrl>
#include <QWindow>
#include <qqmlintegration.h>

#include <synth/PackageManagerInterface.h>

QT_BEGIN_NAMESPACE
template <typename T>
class QFutureWatcher;
QT_END_NAMESPACE

namespace Synth::Internal {

    struct PackageReadResult;

    class PackageManagerController : public QObject {
        Q_OBJECT
        QML_ELEMENT
        QML_UNCREATABLE("")

        Q_PROPERTY(QStandardItemModel *packageModel READ packageModel CONSTANT)
        Q_PROPERTY(bool refreshing READ refreshing NOTIFY readStateChanged)
        Q_PROPERTY(QString refreshError READ refreshError NOTIFY readStateChanged)
        Q_PROPERTY(bool detailsReady READ detailsReady NOTIFY readStateChanged)
        Q_PROPERTY(QString detailError READ detailError NOTIFY readStateChanged)
        Q_PROPERTY(bool canUninstall READ canUninstall NOTIFY readStateChanged)
        Q_PROPERTY(bool uninstalling READ uninstalling NOTIFY uninstallingChanged)
        Q_PROPERTY(bool installing READ installing NOTIFY installingChanged)
        Q_PROPERTY(bool packageOperationActive READ packageOperationActive NOTIFY packageOperationActiveChanged)

    public:
        explicit PackageManagerController(QObject *parent = nullptr);
        ~PackageManagerController() override;

        QStandardItemModel *packageModel();
        bool refreshing() const;
        QString refreshError() const;
        bool detailsReady() const;
        QString detailError() const;
        bool canUninstall() const;
        bool uninstalling() const;
        bool installing() const;
        bool packageOperationActive() const;
        bool hasCurrentPackages() const;
        QList<PackageSummary> cachedPackageSummaries() const;

        void openPackageManager(QWindow *parent);
        void shutdown();
        void refreshAfterMutation(std::function<void(const QString &)> completion);
        Q_INVOKABLE void refresh();
        Q_INVOKABLE void selectPackage(int row);
        Q_INVOKABLE void retryDetails();
        Q_INVOKABLE void uninstallPackage(int index);
        Q_INVOKABLE void installPackages(const QList<QUrl> &files);
        void installPackages(const QList<QUrl> &files, QWindow *parent);

    Q_SIGNALS:
        void packageModelAboutToChange();
        void packageModelChanged();
        void readStateChanged();
        void uninstallingChanged();
        void installingChanged();
        void packageOperationActiveChanged();

    private:
        struct InstallRequest {
            QList<QUrl> files;
            QPointer<QWindow> parent;
        };

        void schedulePending();
        void processPending();
        void startRead(const QString &target);
        void finishRead();
        void replacePackages(PackageReadResult &result);
        void applyDetails(QStandardItem *details);
        void configurationChanged();
        void openInstallDialog(const InstallRequest &request);
        void setUninstalling(bool uninstalling);
        void setInstalling(bool installing);
        void showError(const QString &message) const;

        QStandardItemModel m_packageModel;
        QFutureWatcher<PackageReadResult> *m_reader;
        QQueue<InstallRequest> m_installRequests;
        QSet<QString> m_loadedDetails;
        std::function<void(const QString &)> m_mutationCompletion;
        QString m_readTarget;
        QString m_selectedPackage;
        QString m_refreshError;
        QString m_detailError;
        bool m_reading{};
        bool m_refreshPending{};
        bool m_listCurrent{};
        bool m_dispatchScheduled{};
        bool m_shuttingDown{};
        bool m_uninstalling{};
        bool m_installing{};
        QPointer<QWindow> m_window;
        QString m_packageDirectory;
    };

}

#endif // DIFFSCOPE_SYNTH_INTERNAL_PACKAGEMANAGERCONTROLLER_H
