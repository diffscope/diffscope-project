// SPDX-FileCopyrightText: Team OpenVPI
// SPDX-License-Identifier: LGPL-3.0-or-later

#include "JavaScriptEngineHelper.h"

#include <QDebug>
#include <QDir>
#include <QJSEngine>
#include <QJSValue>
#include <QStringList>
#include <QtGlobal>

#include <QtQml/private/qjsvalue_p.h>
#include <QtQml/private/qv4engine_p.h>
#include <QtQml/private/qv4errorobject_p.h>
#include <QtQml/private/qv4mm_p.h>

namespace BatchProcess::Internal {

    namespace {

        QList<ErrorStackFrame> convertStackTrace(const QV4::StackTrace &stackTrace) {
            QList<ErrorStackFrame> result;
            result.reserve(stackTrace.size());
            for (const auto &frame : stackTrace) {
                const auto line = frame.line > 0 ? frame.line : -1;
                result.append({frame.function, QUrl(frame.source), line, frame.column});
            }
            return result;
        }

        QV4::StackTrace convertStackTrace(const QList<ErrorStackFrame> &stackTrace) {
            QV4::StackTrace result;
            result.reserve(stackTrace.size());
            for (const auto &frame : stackTrace) {
                result.append({frame.fileUrl.toString(), frame.functionName, frame.line, frame.column});
            }
            return result;
        }

    }

    void JavaScriptEngineHelper::disableIncrementalGarbageCollection(QJSEngine *engine) {
        // WeakMap values inserted during incremental garbage collection may be reclaimed (Qt commit 5f1791b).
        // Remove this function and its call after upgrading to Qt 6.12.2.
        auto *executionEngine = engine->handle();
        executionEngine->memoryManager->setGCTimeLimit(0);
        if (executionEngine->isGCOngoing) {
            engine->collectGarbage();
        }
    }

    QJSValue JavaScriptEngineHelper::createWeakMap(QJSEngine *engine) {
        // QTBUG-153076 affects WeakMap registration. The fallback prototype path registers the map.
        // Use only for maps that remain alive until engine destruction. Remove this function and restore
        // new WeakMap() in the module factories after upgrading to Qt 6.12.2.
        const auto map = engine->evaluate(QStringLiteral(R"((() => {
            function NewTarget() {}
            NewTarget.prototype = null;
            return Reflect.construct(WeakMap, [], NewTarget);
        })())"));
        if (map.isError() || !map.isObject()) {
            qFatal() << "Failed to create a WeakMap." << map.toString();
        }
        return map;
    }

    QUrl JavaScriptEngineHelper::filePathToSourceUrl(const QString &filePath) {
        if (!filePath.startsWith(QLatin1String(":/"))) {
            return QUrl::fromLocalFile(filePath);
        }
        QUrl fileUrl;
        fileUrl.setScheme(QStringLiteral("qrc"));
        fileUrl.setPath(filePath.mid(1), QUrl::DecodedMode);
        return fileUrl;
    }

    QString JavaScriptEngineHelper::sourceDisplayPath(const QUrl &fileUrl) {
        if (fileUrl.isEmpty()) {
            return QStringLiteral("<anonymous>");
        }
        return fileUrl.isLocalFile() ? QDir::toNativeSeparators(fileUrl.toLocalFile()) : fileUrl.toDisplayString();
    }

    QString JavaScriptEngineHelper::formatStackTrace(const QList<ErrorStackFrame> &stackTrace) {
        QStringList lines;
        lines.reserve(stackTrace.size());
        for (const auto &frame : stackTrace) {
            auto text = frame.functionName + QLatin1Char('@') + sourceDisplayPath(frame.fileUrl);
            if (frame.line > 0) {
                text += QLatin1Char(':') + QString::number(frame.line);
            }
            lines.append(text);
        }
        return lines.join(QLatin1Char('\n'));
    }

    QList<ErrorStackFrame> JavaScriptEngineHelper::stackTrace(QJSEngine *engine, int frameLimit) {
        if (!engine || !engine->handle()) {
            return {};
        }

        return convertStackTrace(engine->handle()->stackTrace(frameLimit));
    }

    QList<ErrorStackFrame> JavaScriptEngineHelper::stackTrace(const QJSValue &error) {
        const auto errorObject = QJSValuePrivate::asManagedType<QV4::ErrorObject>(&error);
        if (!errorObject || !errorObject->d()->stackTrace) {
            return {};
        }
        return convertStackTrace(*errorObject->d()->stackTrace);
    }

    QList<ErrorStackFrame> JavaScriptEngineHelper::takeExceptionStackTrace(QJSEngine *engine) {
        if (!engine || !engine->handle()) {
            return {};
        }
        auto result = convertStackTrace(engine->handle()->exceptionStackTrace);
        engine->handle()->exceptionStackTrace.clear();
        return result;
    }

    void JavaScriptEngineHelper::throwError(QJSEngine *engine, const QJSValue &error, const QList<ErrorStackFrame> &stackTrace) {
        if (!engine || !engine->handle()) {
            return;
        }
        engine->throwError(error);
        if (!stackTrace.isEmpty()) {
            engine->handle()->exceptionStackTrace = convertStackTrace(stackTrace);
        }
    }

}
