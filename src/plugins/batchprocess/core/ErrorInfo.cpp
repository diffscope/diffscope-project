// SPDX-FileCopyrightText: Team OpenVPI
// SPDX-License-Identifier: LGPL-3.0-or-later

#include "ErrorInfo.h"

#include <algorithm>
#include <utility>

#include <QDir>
#include <QStringList>

#include <batchprocess/BatchProcessInterface.h>
#include <batchprocess/internal/JavaScriptEngineHelper.h>

namespace BatchProcess {

    namespace {

        constexpr Qt::CaseSensitivity pathCaseSensitivity() {
#if defined(Q_OS_WIN)
            return Qt::CaseInsensitive;
#else
            return Qt::CaseSensitive;
#endif
        }

        QString normalizedComparisonPath(const QString &path) {
            return QDir::cleanPath(QDir::fromNativeSeparators(path));
        }

        bool pathsEqual(const QString &left, const QString &right) {
            return normalizedComparisonPath(left).compare(normalizedComparisonPath(right), pathCaseSensitivity()) == 0;
        }

    }

    ErrorInfo::ErrorInfo(const QString &text) : message(text), diagnosticText(text) {
    }

    ErrorInfo &ErrorInfo::operator=(const QString &text) {
        name.clear();
        message = text;
        diagnosticText = text;
        fileUrl.clear();
        line = -1;
        column = -1;
        stackTrace.clear();
        return *this;
    }

    bool ErrorInfo::isEmpty() const {
        return name.isEmpty() && message.isEmpty() && diagnosticText.isEmpty() && fileUrl.isEmpty() && line < 0 && column < 0 && stackTrace.isEmpty();
    }

    ErrorInfo errorInfo(const QJSValue &error, const QString &fallbackFilePath, const QList<ErrorStackFrame> &fallbackStackTrace) {
        auto javaScriptStackTrace = Internal::JavaScriptEngineHelper::stackTrace(error);
        if (javaScriptStackTrace.isEmpty()) {
            javaScriptStackTrace = fallbackStackTrace;
        }

        QString name;
        QString message;
        QString fileName;
        auto stack = Internal::JavaScriptEngineHelper::formatStackTrace(javaScriptStackTrace);
        auto lineNumber = 0;
        auto columnNumber = 0;

        if (error.isError()) {
            name = error.property(QStringLiteral("name")).toString();
            message = error.property(QStringLiteral("message")).toString();
            if (!name.isEmpty() && name != QStringLiteral("Error")) {
                message = message.isEmpty() ? name : QStringLiteral("%1: %2").arg(name, message);
            }
            fileName = error.property(QStringLiteral("fileName")).toString();
            lineNumber = error.property(QStringLiteral("lineNumber")).toInt();
            columnNumber = error.property(QStringLiteral("columnNumber")).toInt();
            if (stack.isEmpty()) {
                stack = error.property(QStringLiteral("stack")).toString();
            }
        } else if (error.isString() || error.isNumber() || error.isBool() || error.isNull() || error.isUndefined()) {
            message = error.toString();
        } else if (error.isCallable()) {
            message = BatchProcessInterface::tr("The script threw a function value.");
        } else if (error.isObject()) {
            message = BatchProcessInterface::tr("The script threw a non-Error object.");
        } else {
            message = error.toString();
        }
        if (message.isEmpty()) {
            message = BatchProcessInterface::tr("The script threw an unidentified value.");
        }
        const auto hasErrorFileName = !fileName.isEmpty();
        const auto fileUrl = hasErrorFileName ? QUrl(fileName) : Internal::JavaScriptEngineHelper::filePathToSourceUrl(fallbackFilePath);

        QString location;
        if (!fileUrl.isEmpty()) {
            const auto displayPath = Internal::JavaScriptEngineHelper::sourceDisplayPath(fileUrl);
            location = lineNumber > 0 ? QStringLiteral("%1:%2").arg(displayPath).arg(lineNumber) : displayPath;
        } else if (lineNumber > 0) {
            location = QStringLiteral("<anonymous>:%1").arg(lineNumber);
        }

        QStringList parts;
        parts.append(message);
        if (!location.isEmpty() && !message.contains(location)) {
            parts.append(BatchProcessInterface::tr("Location: %1").arg(location));
        }
        if (!stack.isEmpty() && stack != message) {
            parts.append(stack);
        }

        ErrorInfo result;
        result.name = name;
        result.message = message;
        result.diagnosticText = parts.join(QLatin1Char('\n'));
        result.fileUrl = fileUrl;
        result.line = lineNumber > 0 ? lineNumber : -1;
        result.column = columnNumber > 0 ? columnNumber : -1;
        result.stackTrace = std::move(javaScriptStackTrace);
        if (!fileUrl.isEmpty()) {
            auto matchingFrame = std::ranges::find_if(result.stackTrace, [&fileUrl](const ErrorStackFrame &frame) {
                if (frame.fileUrl.isLocalFile() && fileUrl.isLocalFile()) {
                    return pathsEqual(frame.fileUrl.toLocalFile(), fileUrl.toLocalFile());
                }
                return frame.fileUrl == fileUrl;
            });
            if (matchingFrame != result.stackTrace.end()) {
                if (matchingFrame->line < 1 && lineNumber > 0) {
                    matchingFrame->line = lineNumber;
                }
            } else if (result.stackTrace.isEmpty() || hasErrorFileName) {
                result.stackTrace.prepend({{}, fileUrl, lineNumber, -1});
            }
        } else if (result.stackTrace.isEmpty() && lineNumber > 0) {
            result.stackTrace.prepend({{}, {}, lineNumber, -1});
        }
        return result;
    }

}
