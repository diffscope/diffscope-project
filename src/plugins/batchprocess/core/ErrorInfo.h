// SPDX-FileCopyrightText: Team OpenVPI
// SPDX-License-Identifier: LGPL-3.0-or-later

#ifndef DIFFSCOPE_BATCHPROCESS_ERRORINFO_H
#define DIFFSCOPE_BATCHPROCESS_ERRORINFO_H

#include <QJSValue>
#include <QList>
#include <QString>
#include <QUrl>

#include <batchprocess/batchprocessglobal.h>

namespace BatchProcess {

    struct BATCH_PROCESS_EXPORT ErrorStackFrame {
        QString functionName;
        QUrl fileUrl;
        int line{-1};
        int column{-1};
    };

    struct BATCH_PROCESS_EXPORT ErrorInfo {
        /** The original error name, or empty for non-Error values. */
        QString name;
        /** The formatted display message. An error name other than `Error` is prepended when applicable. */
        QString message;
        /** The display message followed by location and formatted stack information. */
        QString diagnosticText;
        /** The source URL, or empty when unknown. */
        QUrl fileUrl;
        /** The source line, or -1 when unknown. */
        int line{-1};
        /** The source column, or -1 when unknown. */
        int column{-1};
        /** The captured stack frames, innermost first. */
        QList<ErrorStackFrame> stackTrace;

        ErrorInfo() = default;
        explicit ErrorInfo(const QString &text);
        ErrorInfo &operator=(const QString &text);

        bool isEmpty() const;
    };

    /**
     * Converts a JavaScript error value into structured error information.
     *
     * fallbackFilePath is used when the error has no fileName. fallbackStackTrace supplies stack frames
     * for errors without their own stack trace and must be captured by the caller. This function does
     * not read or modify QJSEngine state and does not retain the QJSValue.
     */
    BATCH_PROCESS_EXPORT ErrorInfo errorInfo(
        const QJSValue &error,
        const QString &fallbackFilePath = QString(),
        const QList<ErrorStackFrame> &fallbackStackTrace = {});

}

#endif // DIFFSCOPE_BATCHPROCESS_ERRORINFO_H
