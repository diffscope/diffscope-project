// SPDX-FileCopyrightText: Team OpenVPI
// SPDX-License-Identifier: LGPL-3.0-or-later

#include "ScriptExecutionBuiltinScript.h"

#include <QFile>
#include <QJSEngine>
#include <QJSValue>
#include <QLoggingCategory>
#include <QPointer>
#include <QStringList>

#include <batchprocess/BatchProcessInterface.h>
#include <batchprocess/ScriptExecutionContext.h>

namespace BatchProcess::Internal {

    Q_STATIC_LOGGING_CATEGORY(lcScriptExecutionBuiltinScript, "diffscope.batchprocess.scriptexecutionbuiltinscript")

    namespace {

        constexpr auto ScriptId = "org.diffscope.script-execution";
        constexpr auto ScriptResourcePath = ":/diffscope/batchprocess/internalscripts/scriptexecution/script-execution.js";
        constexpr auto PanelComponentPath = ":/qt/qml/DiffScope/BatchProcess/qml/panels/ScriptExecutionPanel.qml";

        QString javaScriptErrorText(const QJSValue &error) {
            auto text = error.toString();
            const auto stack = error.property(QStringLiteral("stack")).toString();
            if (!stack.isEmpty() && !text.contains(stack)) {
                text.append(QLatin1Char('\n'));
                text.append(stack);
            }
            return text;
        }

    }

    class ScriptExecutionBridge : public QObject {
        Q_OBJECT
    public:
        ScriptExecutionBridge(ScriptExecutionContext *context, QJSEngine *engine, QObject *parent)
            : QObject(parent), m_context(context), m_engine(engine) {
        }

        Q_INVOKABLE QJSValue evaluate(const QString &script) {
            if (!m_context || !m_engine || m_context->engine() != m_engine || !m_context->isExecuting()) {
                if (m_engine) {
                    m_engine->throwError(QJSValue::GenericError, BatchProcessInterface::tr("Script execution is only available while the method is executing."));
                }
                return QJSValue(QJSValue::UndefinedValue);
            }

            QStringList exceptionStackTrace;
            const auto result = m_engine->evaluate(script, {}, 1, &exceptionStackTrace);
            if (m_engine->hasError()) {
                m_engine->throwError(m_engine->catchError());
                return QJSValue(QJSValue::UndefinedValue);
            }
            if (result.isError() || !exceptionStackTrace.isEmpty()) {
                m_engine->throwError(result);
                return QJSValue(QJSValue::UndefinedValue);
            }
            return result;
        }

    private:
        QPointer<ScriptExecutionContext> m_context;
        QJSEngine *m_engine;
    };

    ScriptExecutionBuiltinScript::ScriptExecutionBuiltinScript(BatchProcessInterface *batchProcessInterface, QObject *parent)
        : QObject(parent) {
        Q_ASSERT(batchProcessInterface);
        if (!batchProcessInterface->registerBuiltinScript(this, [this](ScriptExecutionContext *context) {
                return createScript(context);
            })) {
            qFatal("Failed to register the Batch Process script execution built-in script");
        }
        qCDebug(lcScriptExecutionBuiltinScript) << "Registered built-in script" << ScriptId;
    }

    ScriptExecutionBuiltinScript::~ScriptExecutionBuiltinScript() = default;

    QJSValue ScriptExecutionBuiltinScript::createScript(ScriptExecutionContext *context) {
        if (!context || !context->engine()) {
            qFatal("The Batch Process script execution built-in script factory received an invalid execution context");
        }

        auto engine = context->engine();
        QFile scriptFile(QString::fromLatin1(ScriptResourcePath));
        if (!scriptFile.open(QIODevice::ReadOnly)) {
            qFatal() << "Failed to open the embedded Batch Process script execution helper:" << scriptFile.errorString();
        }

        const auto factory = engine->evaluate(QString::fromUtf8(scriptFile.readAll()), scriptFile.fileName());
        if (factory.isError()) {
            qFatal() << "Failed to evaluate the embedded Batch Process script execution helper:" << javaScriptErrorText(factory);
        }
        if (!factory.isCallable()) {
            qFatal("The embedded Batch Process script execution helper did not return a factory function");
        }

        auto metadata = engine->newObject();
        metadata.setProperty(QStringLiteral("id"), QString::fromLatin1(ScriptId));
        metadata.setProperty(QStringLiteral("name"), tr("Script Execution"));
        metadata.setProperty(QStringLiteral("version"), QStringLiteral("1.0.0"));
        metadata.setProperty(QStringLiteral("description"), QString());
        metadata.setProperty(QStringLiteral("panelName"), tr("Script Execution"));
        metadata.setProperty(QStringLiteral("panelDescription"), QString());
        metadata.setProperty(QStringLiteral("panelComponent"), QString::fromLatin1(PanelComponentPath));

        auto bridge = new ScriptExecutionBridge(context, engine, engine);
        const auto definition = factory.call({engine->newQObject(bridge), metadata});
        if (engine->hasError()) {
            qFatal() << "Failed to create the Batch Process script execution built-in script:" << javaScriptErrorText(engine->catchError());
        }
        if (definition.isError()) {
            qFatal() << "Failed to create the Batch Process script execution built-in script:" << javaScriptErrorText(definition);
        }
        if (!definition.isObject()) {
            qFatal("The embedded Batch Process script execution helper did not return an object");
        }
        qCDebug(lcScriptExecutionBuiltinScript) << "Created script execution built-in script for script engine" << engine;
        return definition;
    }

}

#include "ScriptExecutionBuiltinScript.moc"
#include "moc_ScriptExecutionBuiltinScript.cpp"
