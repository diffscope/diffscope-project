// SPDX-FileCopyrightText: Team OpenVPI
// SPDX-License-Identifier: LGPL-3.0-or-later

#include "PackageManagerUtils.h"

#include <algorithm>
#include <cstdint>
#include <string>
#include <utility>
#include <vector>

#include <QCoreApplication>
#include <QDateTime>
#include <QDir>
#include <QEventLoop>
#include <QFileInfo>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QLocale>
#include <QLoggingCategory>
#include <QProcess>
#include <QRegularExpression>
#include <QSet>
#include <QTimeZone>
#include <QTimer>
#include <QUrl>
#include <QVariant>
#include <QtGlobal>

#include <unicode/localematcher.h>
#include <unicode/locid.h>

#include <coreplugin/ChildProcess.h>

namespace Synth::Internal {

    Q_STATIC_LOGGING_CATEGORY(lcPackageManagerUtils, "diffscope.synth.utils")

    namespace {

        void logRawOutput(const CommandResult &result) {
            qCDebug(lcPackageManagerUtils).noquote() << "Command stdout:" << QString::fromUtf8(result.stdOut);
            qCDebug(lcPackageManagerUtils).noquote() << "Command stderr:" << QString::fromUtf8(result.stdErr);
        }

        void readDspmError(const QJsonObject &record, DspmResult *result) {
            const auto error = record.value(QStringLiteral("error")).toObject();
            result->errorCode = error.value(QStringLiteral("code")).toString();
            result->errorMessage = error.value(QStringLiteral("message")).toString();
            if (!result->errorCode.isEmpty() && !result->errorMessage.isEmpty())
                result->errorMessage = QStringLiteral("%1: %2").arg(result->errorCode, result->errorMessage);
            const auto details = error.value(QStringLiteral("details"));
            if (details.isObject())
                result->errorMessage.append(u'\n' + QString::fromUtf8(QJsonDocument(details.toObject()).toJson(QJsonDocument::Indented)));
            else if (details.isArray())
                result->errorMessage.append(u'\n' + QString::fromUtf8(QJsonDocument(details.toArray()).toJson(QJsonDocument::Indented)));
            else if (details.isString())
                result->errorMessage.append(u'\n' + details.toString());
            else if (!details.isUndefined() && !details.isNull())
                result->errorMessage.append(u'\n' + details.toVariant().toString());
            for (const auto &diagnostic : record.value(QStringLiteral("diagnostics")).toArray())
                if (diagnostic.isString() && !diagnostic.toString().isEmpty())
                    result->errorMessage.append(u'\n' + diagnostic.toString());
            const auto diagnosticDetails = record.value(QStringLiteral("diagnosticDetails")).toArray();
            if (!diagnosticDetails.isEmpty())
                result->errorMessage.append(u'\n' + QString::fromUtf8(QJsonDocument(diagnosticDetails).toJson(QJsonDocument::Indented)));
        }

        void appendCommandError(const CommandResult &command, DspmResult *result) {
            if (result->errorMessage.isEmpty()) {
                result->errorMessage = command.errorMessage;
                return;
            }
            const auto standardError = QString::fromUtf8(command.stdErr).trimmed();
            if (!standardError.isEmpty() && !result->errorMessage.contains(standardError))
                result->errorMessage.append(QStringLiteral("\n\n") + standardError);
            if (!command.ok && !command.errorMessage.isEmpty() && command.errorMessage != QString::fromUtf8(command.stdOut).trimmed() && !result->errorMessage.contains(command.errorMessage))
                result->errorMessage.append(QStringLiteral("\n\n") + command.errorMessage);
        }

    }

    CommandResult runCommandLineTool(const QString &executablePath, const QStringList &arguments, int timeoutSeconds, const std::function<bool()> &isCancelled, const std::function<void(const QByteArray &)> &outputReceived) {
        CommandResult result;
        QProcess process;

        if (isCancelled && isCancelled()) {
            result.cancelled = true;
            return result;
        }
        if (executablePath.isEmpty()) {
            result.errorMessage = QCoreApplication::translate("Synth::Internal::CommandLineTool", "No package manager installation is selected. Configure it in Settings > Synthesis > Package Manager.");
            return result;
        }

        if (!QFileInfo(executablePath).isFile()) {
            result.errorMessage = QCoreApplication::translate("Synth::Internal::CommandLineTool", "The command line tool does not exist:\n\n%1\n\nPlease install dspm and configure it in Settings > Synthesis > Package Manager.").arg(executablePath);
            return result;
        }

        if (!Core::configureChildProcess(&process, &result.errorMessage))
            return result;

        process.setProgram(executablePath);
        process.setArguments(arguments);

        qCInfo(lcPackageManagerUtils) << "Running command line tool" << executablePath << arguments;

        const int timeoutMs = std::max(1, timeoutSeconds) * 1000;
        QEventLoop eventLoop;
        QTimer timer;
        QTimer cancellationTimer;
        timer.setSingleShot(true);
        timer.setTimerType(Qt::PreciseTimer);
        bool timedOut = false;
        bool processError = false;
        bool processFinished = false;
        const auto readOutput = [&] {
            const auto output = process.readAllStandardOutput();
            if (output.isEmpty())
                return;
            result.stdOut.append(output);
            timer.start(timeoutMs);
            if (outputReceived)
                outputReceived(output);
        };
        const auto readError = [&] {
            const auto output = process.readAllStandardError();
            if (output.isEmpty())
                return;
            result.stdErr.append(output);
            timer.start(timeoutMs);
        };

        QObject::connect(&process, &QProcess::readyReadStandardOutput, &eventLoop, readOutput);
        QObject::connect(&process, &QProcess::readyReadStandardError, &eventLoop, readError);
        QObject::connect(&process, SIGNAL(finished(int,QProcess::ExitStatus)), &eventLoop, SLOT(quit()));
        QObject::connect(&process, qOverload<int, QProcess::ExitStatus>(&QProcess::finished), &process, [&processFinished](int, QProcess::ExitStatus) {
            processFinished = true;
        });
        QObject::connect(&process, &QProcess::errorOccurred, &eventLoop, &QEventLoop::quit);
        QObject::connect(&process, &QProcess::errorOccurred, &process, [&processError]() {
            processError = true;
        });
        QObject::connect(&timer, &QTimer::timeout, &eventLoop, [&]() {
            timedOut = true;
            if (process.state() != QProcess::NotRunning) {
                process.kill();
            }
            eventLoop.quit();
        });
        if (isCancelled) {
            QObject::connect(&cancellationTimer, &QTimer::timeout, &eventLoop, [&] {
                if (!isCancelled())
                    return;
                result.cancelled = true;
                if (process.state() != QProcess::NotRunning)
                    process.kill();
                eventLoop.quit();
            });
            cancellationTimer.start(50);
        }

        process.start();
        if (!processError && !processFinished) {
            timer.start(timeoutMs);
            eventLoop.exec();
        }
        cancellationTimer.stop();

        if ((timedOut || result.cancelled) && process.state() != QProcess::NotRunning) {
            QEventLoop killLoop;
            QTimer killTimer;
            killTimer.setSingleShot(true);
            QObject::connect(&process, SIGNAL(finished(int,QProcess::ExitStatus)), &killLoop, SLOT(quit()));
            QObject::connect(&killTimer, &QTimer::timeout, &killLoop, &QEventLoop::quit);
            killTimer.start(1000);
            killLoop.exec();
        }

        readOutput();
        readError();
        timer.stop();
        result.exitCode = process.exitCode();
        logRawOutput(result);

        if (result.cancelled)
            return result;
        if (timedOut) {
            result.errorMessage = QCoreApplication::translate("Synth::Internal::CommandLineTool", "The command produced no output for %L1 seconds.").arg(std::max(1, timeoutSeconds));
            return result;
        }
        if (processError && !processFinished) {
            result.errorMessage = process.errorString();
            return result;
        }
        if (process.exitStatus() != QProcess::NormalExit || process.exitCode() != 0) {
            result.errorMessage = QString::fromUtf8(result.stdErr).trimmed();
            if (result.errorMessage.isEmpty()) {
                result.errorMessage = QString::fromUtf8(result.stdOut).trimmed();
            }
            if (result.errorMessage.isEmpty()) {
                result.errorMessage = QCoreApplication::translate("Synth::Internal::CommandLineTool", "The command exited with code %1.").arg(process.exitCode());
            }
            return result;
        }

        result.ok = true;
        return result;
    }

    CommandResult validateDspmExecutable(const QString &path, int timeoutSeconds, const std::function<bool()> &isCancelled) {
        auto result = runCommandLineTool(path, {QStringLiteral("--json"), QStringLiteral("--version")}, timeoutSeconds, isCancelled);
        if (!result.ok)
            return result;
        const auto document = QJsonDocument::fromJson(result.stdOut);
        result.ok = false;
        if (!document.isObject()) {
            result.errorMessage = QCoreApplication::translate("Synth::Internal::CommandLineTool", "The command did not return valid JSON.");
        } else if (document.object().value(QStringLiteral("name")).toString() != QStringLiteral("dspm") || !document.object().value(QStringLiteral("version")).isString()) {
            result.errorMessage = QCoreApplication::translate("Synth::Internal::CommandLineTool", "The selected command is not dspm.");
        } else {
            result.ok = true;
        }
        return result;
    }

    DspmResult parseDspmQueryResult(const CommandResult &command) {
        DspmResult result;
        const auto document = QJsonDocument::fromJson(command.stdOut);
        const auto root = document.object();
        if (!command.ok || !root.value(QStringLiteral("ok")).toBool()) {
            readDspmError(root, &result);
            appendCommandError(command, &result);
            if (result.errorMessage.isEmpty())
                result.errorMessage = QCoreApplication::translate("Synth::Internal::CommandLineTool", "The command did not return valid JSON.");
            return result;
        }
        result.data = root.value(QStringLiteral("data"));
        result.command = root.value(QStringLiteral("command")).toString();
        result.ok = !result.data.isUndefined();
        if (!result.ok)
            result.errorMessage = QCoreApplication::translate("Synth::Internal::CommandLineTool", "The command did not return valid JSON.");
        return result;
    }

    DspmResult parseDspmMutationResult(const CommandResult &command, const QString &operation, bool dryRun) {
        DspmResult result;
        bool summaryReceived = false;
        bool errorReceived = false;
        QString invalidOutput;
        int lineNumber = 0;
        for (const auto &line : command.stdOut.split('\n')) {
            ++lineNumber;
            if (line.trimmed().isEmpty())
                continue;
            QJsonParseError parseError;
            const auto document = QJsonDocument::fromJson(line, &parseError);
            if (!document.isObject()) {
                invalidOutput = QCoreApplication::translate("Synth::Internal::CommandLineTool", "Invalid JSON at output line %L1: %2\n%3").arg(lineNumber).arg(parseError.errorString(), QString::fromUtf8(line));
                break;
            }
            if (summaryReceived || errorReceived) {
                invalidOutput = QCoreApplication::translate("Synth::Internal::CommandLineTool", "Output followed the final operation record:\n%1").arg(QString::fromUtf8(line));
                break;
            }
            const auto record = document.object();
            const auto event = record.value(QStringLiteral("event")).toString();
            if (event == QStringLiteral("error")) {
                readDspmError(record, &result);
                errorReceived = true;
                continue;
            }
            if (record.value(QStringLiteral("command")).toString() != operation || !record.contains(QStringLiteral("data")) || record.contains(QStringLiteral("ok")) || record.contains(QStringLiteral("error"))) {
                invalidOutput = QCoreApplication::translate("Synth::Internal::CommandLineTool", "Unexpected operation record:\n%1").arg(QString::fromUtf8(line));
                break;
            }
            if (event == QStringLiteral("summary")) {
                summaryReceived = true;
                result.data = record.value(QStringLiteral("data"));
            } else if (event != QStringLiteral("progress") && event != QStringLiteral("plan") && event != QStringLiteral("result") &&
                       !(operation == QStringLiteral("install") && (event == QStringLiteral("inspect_start") || event == QStringLiteral("inspect_ok") || event == QStringLiteral("staged")))) {
                invalidOutput = QCoreApplication::translate("Synth::Internal::CommandLineTool", "Unexpected operation record:\n%1").arg(QString::fromUtf8(line));
                break;
            }
        }
        if (!command.ok || errorReceived) {
            appendCommandError(command, &result);
            if (result.errorMessage.isEmpty())
                result.errorMessage = QCoreApplication::translate("Synth::Internal::CommandLineTool", "The command reported an error.");
            return result;
        }
        const auto summary = result.data.toObject();
        const auto dryRunValue = summary.value(QStringLiteral("dryRun"));
        result.ok = invalidOutput.isEmpty() && summaryReceived && dryRunValue.isBool() && dryRunValue.toBool() == dryRun && summary.value(QStringLiteral("actions")).isArray() && !summary.contains(QStringLiteral("ignored"));
        if (!result.ok) {
            if (invalidOutput.isEmpty())
                invalidOutput = summaryReceived
                    ? QCoreApplication::translate("Synth::Internal::CommandLineTool", "Invalid operation summary:\n%1").arg(QString::fromUtf8(QJsonDocument(summary).toJson(QJsonDocument::Indented)))
                    : QCoreApplication::translate("Synth::Internal::CommandLineTool", "The command completed without an operation summary.");
            result.errorMessage = QCoreApplication::translate("Synth::Internal::CommandLineTool", "The package manager returned an invalid operation result:\n%1").arg(invalidOutput);
            appendCommandError(command, &result);
        }
        return result;
    }

    QString localizedPackageText(const QJsonValue &value, const QLocale &locale) {
        const auto object = value.toObject();
        const auto fallback = object.value(QStringLiteral("_")).toString();
        const auto requested = locale.bcp47Name().toStdString();
        if (requested.empty())
            return fallback;

        const auto normalize = [](QString code) {
            auto tag = code.trimmed().toStdString();
            if (const auto suffix = tag.find_first_of(".@"); suffix != std::string::npos)
                tag.resize(suffix);
            std::ranges::replace(tag, '_', '-');
            return tag;
        };

        UErrorCode status = U_ZERO_ERROR;
        std::vector<icu::Locale> locales;
        std::vector<QString> keys;
        for (auto it = object.begin(); it != object.end(); ++it) {
            if (it.key() == QStringLiteral("_"))
                continue;
            const auto tag = normalize(it.key());
            if (tag.empty())
                continue;
            auto locale = icu::Locale::forLanguageTag(icu::StringPiece(tag.data(), static_cast<int32_t>(tag.size())), status);
            if (U_FAILURE(status) || locale.isBogus()) {
                status = U_ZERO_ERROR;
                continue;
            }
            locale.canonicalize(status);
            if (U_FAILURE(status)) {
                status = U_ZERO_ERROR;
                continue;
            }
            locales.push_back(std::move(locale));
            keys.push_back(it.key());
        }
        if (locales.empty())
            return fallback;

        auto matcher = icu::LocaleMatcher::Builder()
                           .setSupportedLocales(locales.begin(), locales.end())
                           .setNoDefaultLocale()
                           .build(status);
        if (U_FAILURE(status))
            return fallback;
        const auto *matched = matcher.getBestMatchForListString(icu::StringPiece(requested.data(), static_cast<int32_t>(requested.size())), status);
        if (U_FAILURE(status) || !matched)
            return fallback;
        for (std::size_t index = 0; index < locales.size(); ++index) {
            if (*matched == locales[index])
                return object.value(keys[index]).toString();
        }
        return fallback;
    }

    namespace {

        QString packageTarget(const QString &id, const QString &version) {
            return id + QStringLiteral("=") + version;
        }

        QStringList dspmBaseArguments(const QString &directory) {
            return {
                QStringLiteral("--json"),
                QStringLiteral("--packages-dir"),
                directory,
            };
        }

        bool validInstallationObject(const QJsonObject &installation) {
            static const QRegularExpression directoryPattern(QStringLiteral("^[0-9a-f]{64}$"));
            return directoryPattern.match(installation.value(QStringLiteral("directory")).toString()).hasMatch()
                   && installation.value(QStringLiteral("installedAt")).isDouble();
        }

        bool validPackageIdentifier(const QString &id, const QString &version) {
            static const QRegularExpression idPattern(QStringLiteral("\\A[A-Za-z0-9_-]+(?:/[A-Za-z0-9_-]+)*\\z"));
            static const QRegularExpression versionPattern(QStringLiteral("\\A(?:0|[1-9][0-9]*)(?:\\.(?:0|[1-9][0-9]*)){3}\\z"));
            return idPattern.match(id).hasMatch() && versionPattern.match(version).hasMatch();
        }

        QString resolvedResourcePath(const QJsonValue &value, const QString &directory, const QLocale &locale) {
            const auto path = localizedPackageText(value, locale);
            if (path.isEmpty())
                return {};
            const auto url = QUrl(path);
            if (url.isLocalFile())
                return url.toLocalFile();
            if (url.isValid() && url.scheme().size() > 1)
                return path;
            return QDir::toNativeSeparators(QDir(directory).absoluteFilePath(path));
        }

        QString resolvedImageSourcePath(const QJsonValue &value, const QString &directory, const QLocale &locale) {
            const auto path = resolvedResourcePath(value, directory, locale);
            if (path.isEmpty())
                return {};
            const auto url = QUrl(path);
            return url.isValid() && url.scheme().size() > 1 ? path : QUrl::fromLocalFile(path).toString();
        }

        PackageSummary parsePackageSummaryObject(const QJsonObject &package, const QJsonObject &installation, const QLocale &locale) {
            PackageSummary summary;
            summary.id = package.value(QStringLiteral("id")).toString();
            summary.version = package.value(QStringLiteral("version")).toString();
            summary.name = localizedPackageText(package.value(QStringLiteral("name")), locale);
            summary.description = localizedPackageText(package.value(QStringLiteral("description")), locale);
            summary.vendor = localizedPackageText(package.value(QStringLiteral("vendor")), locale);
            const auto installedAt = installation.value(QStringLiteral("installedAt"));
            if (installedAt.isDouble()) {
                summary.installedAt = QDateTime::fromSecsSinceEpoch(installedAt.toInteger(), QTimeZone::utc());
            }
            return summary;
        }

    }

    InstalledPackageListQuery queryInstalledPackageList(const QString &executable, const QString &directory, int timeoutSeconds, const QLocale &locale, const std::function<bool()> &isCancelled) {
        InstalledPackageListQuery result;
        result.directory = directory;
        if (executable.isEmpty() || !QFileInfo(executable).isFile()) {
            result.available = false;
            result.errorMessage = QCoreApplication::translate("Synth::Internal::CommandLineTool", "The package manager executable is not configured or cannot be found.");
            return result;
        }
        auto arguments = dspmBaseArguments(directory);
        arguments.append(QStringLiteral("list"));
        const auto command = runCommandLineTool(executable, arguments, timeoutSeconds, isCancelled);
        if (command.cancelled) {
            result.cancelled = true;
            return result;
        }
        auto response = parseDspmQueryResult(command);
        const auto invalidData = [&] {
            result.errorMessage = QCoreApplication::translate("Synth::Internal::PackageManagerController", "The command returned invalid package data.");
        };
        if (!response.ok) {
            result.errorMessage = std::move(response.errorMessage);
            return result;
        }
        if (response.command != QStringLiteral("list") || !response.data.isArray()) {
            invalidData();
            return result;
        }
        QSet<QString> identities;
        const auto packages = response.data.toArray();
        result.packages.reserve(packages.size());
        for (const auto &value : packages) {
            if (isCancelled && isCancelled()) {
                result.cancelled = true;
                return result;
            }
            const auto package = value.toObject();
            const auto id = package.value(QStringLiteral("id")).toString();
            const auto version = package.value(QStringLiteral("version")).toString();
            const auto identity = packageTarget(id, version);
            if (id.isEmpty() || version.isEmpty() || identities.contains(identity) || !validInstallationObject(package)) {
                result.packages.clear();
                invalidData();
                return result;
            }
            identities.insert(identity);
            const auto packagePath = QDir::toNativeSeparators(QDir(directory).absoluteFilePath(package.value(QStringLiteral("directory")).toString()));
            result.packages.append({parsePackageSummaryObject(package, package, locale), packagePath});
        }
        result.ok = true;
        return result;
    }

    InstalledPackageDetailsQuery queryInstalledPackageDetails(const QString &executable, const QString &directory, int timeoutSeconds, const QLocale &locale, const QString &id, const QString &version, const std::function<bool()> &isCancelled) {
        InstalledPackageDetailsQuery result;
        result.directory = directory;
        if (executable.isEmpty() || !QFileInfo(executable).isFile()) {
            result.available = false;
            result.errorMessage = QCoreApplication::translate("Synth::Internal::CommandLineTool", "The package manager executable is not configured or cannot be found.");
            return result;
        }
        if (!validPackageIdentifier(id, version)) {
            result.ok = true;
            result.found = false;
            return result;
        }
        const auto target = packageTarget(id, version);
        auto arguments = dspmBaseArguments(directory);
        arguments.append({QStringLiteral("info"), QStringLiteral("--installed"), QStringLiteral("--"), target});
        const auto command = runCommandLineTool(executable, arguments, timeoutSeconds, isCancelled);
        if (command.cancelled) {
            result.cancelled = true;
            return result;
        }
        auto response = parseDspmQueryResult(command);
        const auto invalidData = [&] {
            result.errorMessage = QCoreApplication::translate("Synth::Internal::PackageManagerController", "The command returned invalid package data.");
        };
        if (!response.ok) {
            if (response.errorCode.compare(QStringLiteral("NOT_FOUND"), Qt::CaseInsensitive) == 0
                || response.errorCode.endsWith(QStringLiteral("NOT_FOUND"), Qt::CaseInsensitive)) {
                result.ok = true;
                result.found = false;
                return result;
            }
            result.errorMessage = std::move(response.errorMessage);
            return result;
        }
        if (response.command != QStringLiteral("info")) {
            invalidData();
            return result;
        }
        const auto data = response.data.toObject();
        const auto package = data.value(QStringLiteral("package")).toObject();
        const auto installation = data.value(QStringLiteral("installation")).toObject();
        if (packageTarget(package.value(QStringLiteral("id")).toString(), package.value(QStringLiteral("version")).toString()) != target
            || !package.value(QStringLiteral("dependencies")).isArray()
            || !package.value(QStringLiteral("contributions")).isArray()
            || !validInstallationObject(installation)) {
            invalidData();
            return result;
        }
        const auto packagePath = QDir(directory).absoluteFilePath(installation.value(QStringLiteral("directory")).toString());
        InstalledPackageDetailsRecord record;
        record.details.summary = parsePackageSummaryObject(package, installation, locale);
        record.details.url = package.value(QStringLiteral("url")).toString();
        record.readmePath = localizedPackageText(package.value(QStringLiteral("readme")), locale);
        record.licensePath = localizedPackageText(package.value(QStringLiteral("license")), locale);
        record.details.hasReadme = !record.readmePath.isEmpty();
        record.details.hasLicense = !record.licensePath.isEmpty();

        for (const auto &dependencyValue : package.value(QStringLiteral("dependencies")).toArray()) {
            const auto dependency = dependencyValue.toObject();
            record.details.dependencies.append({
                dependency.value(QStringLiteral("id")).toString(),
                dependency.value(QStringLiteral("version")).toString(),
            });
        }

        for (const auto &contributionValue : package.value(QStringLiteral("contributions")).toArray()) {
            const auto contribution = contributionValue.toObject();
            const auto category = contribution.value(QStringLiteral("category")).toString();
            const auto path = contribution.value(QStringLiteral("path")).toString();
            const auto contributionPath = path.isEmpty() ? QString{} : QDir::toNativeSeparators(QDir(packagePath).absoluteFilePath(path));
            const auto contributionId = contribution.value(QStringLiteral("id")).toString();
            if (category != QStringLiteral("singer")) {
                PackageContribution other{contributionId, category};
                record.details.otherContributions.append(other);
                record.otherContributions.append({std::move(other), contributionPath});
                continue;
            }
            const auto singer = contribution.value(QStringLiteral("singer")).toObject();
            const auto singerDirectory = QFileInfo(contributionPath).absolutePath();
            PackageSingerContribution singerContribution;
            singerContribution.id = contributionId;
            singerContribution.category = category;
            singerContribution.name = localizedPackageText(contribution.value(QStringLiteral("name")), locale);
            singerContribution.interfaceName = contribution.value(QStringLiteral("interface")).toString();
            const auto level = contribution.value(QStringLiteral("level"));
            if (level.isDouble())
                singerContribution.level = level.toInteger();
            singerContribution.variant = contribution.value(QStringLiteral("variant")).toString();
            singerContribution.metadataError = contribution.value(QStringLiteral("metadataError")).toString();
            const auto avatarPath = resolvedImageSourcePath(singer.value(QStringLiteral("avatar")), singerDirectory, locale);
            const auto backgroundPath = resolvedImageSourcePath(singer.value(QStringLiteral("background")), singerDirectory, locale);
            const auto demoAudioPath = resolvedResourcePath(singer.value(QStringLiteral("demoAudio")), singerDirectory, locale);
            singerContribution.hasAvatar = !avatarPath.isEmpty();
            singerContribution.hasBackground = !backgroundPath.isEmpty();
            singerContribution.hasDemoAudio = !demoAudioPath.isEmpty();
            record.details.singers.append(singerContribution);
            record.singers.append({std::move(singerContribution), contributionPath, avatarPath, backgroundPath, demoAudioPath});
        }

        result.details = std::move(record);
        result.found = true;
        result.ok = true;
        return result;
    }

}
