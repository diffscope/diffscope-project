// SPDX-FileCopyrightText: Team OpenVPI
// SPDX-License-Identifier: LGPL-3.0-or-later

#ifndef DIFFSCOPE_BATCHPROCESS_JAVASCRIPTENGINEHELPER_H
#define DIFFSCOPE_BATCHPROCESS_JAVASCRIPTENGINEHELPER_H

#include <QList>
#include <QString>
#include <QUrl>

#include <batchprocess/ErrorInfo.h>

class QJSEngine;
class QJSValue;

namespace BatchProcess::Internal {

    class JavaScriptEngineHelper {
    public:
        static void disableIncrementalGarbageCollection(QJSEngine *engine);
        static QJSValue createWeakMap(QJSEngine *engine);
        static QUrl filePathToSourceUrl(const QString &filePath);
        static QString sourceDisplayPath(const QUrl &fileUrl);
        static QString formatStackTrace(const QList<ErrorStackFrame> &stackTrace);
        static QList<ErrorStackFrame> stackTrace(QJSEngine *engine, int frameLimit = -1);
        static QList<ErrorStackFrame> stackTrace(const QJSValue &error);
        static QList<ErrorStackFrame> takeExceptionStackTrace(QJSEngine *engine);
        static void throwError(QJSEngine *engine, const QJSValue &error, const QList<ErrorStackFrame> &stackTrace);
    };

}

#endif // DIFFSCOPE_BATCHPROCESS_JAVASCRIPTENGINEHELPER_H
