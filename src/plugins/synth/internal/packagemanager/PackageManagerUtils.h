// SPDX-FileCopyrightText: Team OpenVPI
// SPDX-License-Identifier: LGPL-3.0-or-later

#ifndef DIFFSCOPE_SYNTH_INTERNAL_PACKAGEMANAGERUTILS_H
#define DIFFSCOPE_SYNTH_INTERNAL_PACKAGEMANAGERUTILS_H

#include <functional>

#include <QByteArray>
#include <QJsonValue>
#include <QList>
#include <QLocale>
#include <QString>
#include <QStringList>

#include <synth/PackageManagerInterface.h>

namespace Synth::Internal {

    struct InstalledPackageSummaryRecord {
        PackageSummary summary;
        QString packagePath;
    };

    struct InstalledPackageSingerRecord {
        PackageSingerContribution contribution;
        QString contributionPath;
        QString avatarPath;
        QString backgroundPath;
        QString demoAudioPath;
    };

    struct InstalledPackageOtherContributionRecord {
        PackageContribution contribution;
        QString contributionPath;
    };

    struct InstalledPackageDetailsRecord {
        PackageDetails details;
        QString readmePath;
        QString licensePath;
        QList<InstalledPackageSingerRecord> singers;
        QList<InstalledPackageOtherContributionRecord> otherContributions;
    };

    struct InstalledPackageListQuery {
        bool available{true};
        bool ok{};
        bool cancelled{};
        QString directory;
        QList<InstalledPackageSummaryRecord> packages;
        QString errorMessage;
    };

    struct InstalledPackageDetailsQuery {
        bool available{true};
        bool ok{};
        bool found{};
        bool cancelled{};
        QString directory;
        InstalledPackageDetailsRecord details;
        QString errorMessage;
    };

    struct CommandResult {
        bool ok{};
        bool cancelled{};
        QByteArray stdOut;
        QByteArray stdErr;
        int exitCode{};
        QString errorMessage;
    };

    struct DspmResult {
        bool ok{};
        QString command;
        QJsonValue data;
        QString errorCode;
        QString errorMessage;
    };

    // Runs a command with a timeout measured from its most recent standard output or standard error.
    CommandResult runCommandLineTool(const QString &executablePath, const QStringList &arguments, int timeoutSeconds, const std::function<bool()> &isCancelled = {}, const std::function<void(const QByteArray &)> &outputReceived = {});
    CommandResult validateDspmExecutable(const QString &path, int timeoutSeconds, const std::function<bool()> &isCancelled = {});
    DspmResult parseDspmQueryResult(const CommandResult &command);
    DspmResult parseDspmMutationResult(const CommandResult &command, const QString &operation, bool dryRun);
    QString localizedPackageText(const QJsonValue &value, const QLocale &locale = QLocale());
    InstalledPackageListQuery queryInstalledPackageList(const QString &executable, const QString &directory, int timeoutSeconds, const QLocale &locale = QLocale(), const std::function<bool()> &isCancelled = {});
    InstalledPackageDetailsQuery queryInstalledPackageDetails(const QString &executable, const QString &directory, int timeoutSeconds, const QLocale &locale, const QString &id, const QString &version, const std::function<bool()> &isCancelled = {});

}

#endif // DIFFSCOPE_SYNTH_INTERNAL_PACKAGEMANAGERUTILS_H
