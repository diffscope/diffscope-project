// SPDX-FileCopyrightText: Team OpenVPI
// SPDX-License-Identifier: LGPL-3.0-or-later

#include "ScriptExecutionBuiltinScript.h"

#include <cmath>

#include <QFile>
#include <QJSEngine>
#include <QJSValue>
#include <QJsonDocument>
#include <QJsonObject>
#include <QJsonParseError>
#include <QLoggingCategory>
#include <QPointer>
#include <QStringList>

#include <batchprocess/BatchProcessInterface.h>
#include <batchprocess/ScriptExecutionContext.h>
#include <batchprocess/Storage.h>
#include <batchprocess/StorageTypes.h>
#include <batchprocess/internal/StorageModuleExtension.h>

namespace BatchProcess::Internal {

    Q_STATIC_LOGGING_CATEGORY(lcScriptExecutionBuiltinScript, "diffscope.batchprocess.scriptexecutionbuiltinscript")

    namespace {

        constexpr auto ScriptId = "org.diffscope.script-execution";
        constexpr auto ScriptResourcePath = ":/diffscope/batchprocess/internalscripts/scriptexecution/script-execution.js";
        constexpr auto PanelComponentPath = ":/qt/qml/DiffScope/BatchProcess/qml/panels/ScriptExecutionPanel.qml";
        constexpr auto PanelLayoutStorageKey = "panelLayout";
        constexpr auto DefaultOrientation = "vertical";
        constexpr double DefaultSplitRatio = 2.0 / 3.0;
        constexpr bool DefaultResultVisible = true;

        bool isValidOrientation(const QString &value) {
            return value == QStringLiteral("horizontal") || value == QStringLiteral("vertical");
        }

        bool isValidSplitRatio(double value) {
            return std::isfinite(value) && value > 0.0 && value < 1.0;
        }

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
        ScriptExecutionBridge(ScriptExecutionContext *context, QJSEngine *engine, StorageModuleExtension *storageModuleExtension, QObject *parent)
            : QObject(parent), m_context(context), m_engine(engine), m_storageModuleExtension(storageModuleExtension) {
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

        Q_INVOKABLE QJSValue panelLayout(const QJSValue &params) {
            if (!m_context || !m_engine || m_context->engine() != m_engine || !m_context->isExecuting()) {
                if (m_engine) {
                    m_engine->throwError(QJSValue::GenericError, BatchProcessInterface::tr("Panel layout storage is only available while the method is executing."));
                }
                return QJSValue(QJSValue::UndefinedValue);
            }
            if (!m_storageModuleExtension) {
                m_engine->throwError(QJSValue::GenericError, BatchProcessInterface::tr("The storage service is no longer available."));
                return QJSValue(QJSValue::UndefinedValue);
            }

            StorageError error;
            const auto storage = m_storageModuleExtension->persistentStorage(QString::fromLatin1(ScriptId), &error);
            if (!storage) {
                m_engine->throwError(QJSValue::GenericError, error.message.isEmpty() ? BatchProcessInterface::tr("Failed to open persistent storage.") : error.message);
                return QJSValue(QJSValue::UndefinedValue);
            }

            QString orientation = QString::fromLatin1(DefaultOrientation);
            double splitRatio = DefaultSplitRatio;
            bool resultVisible = DefaultResultVisible;

            if (const auto stored = storage->getItem(QString::fromLatin1(PanelLayoutStorageKey))) {
                QJsonParseError parseError{};
                const auto document = QJsonDocument::fromJson(stored->toUtf8(), &parseError);
                if (parseError.error == QJsonParseError::NoError && document.isObject()) {
                    const auto object = document.object();
                    const auto storedOrientation = object.value(QStringLiteral("orientation"));
                    if (storedOrientation.isString() && isValidOrientation(storedOrientation.toString())) {
                        orientation = storedOrientation.toString();
                    }
                    const auto storedRatio = object.value(QStringLiteral("splitRatio"));
                    if (storedRatio.isDouble() && isValidSplitRatio(storedRatio.toDouble())) {
                        splitRatio = storedRatio.toDouble();
                    }
                    const auto storedResultVisible = object.value(QStringLiteral("resultVisible"));
                    if (storedResultVisible.isBool()) {
                        resultVisible = storedResultVisible.toBool();
                    }
                }
            }

            bool shouldSave = false;
            if (!params.isUndefined() && !params.isNull()) {
                if (!params.isObject() || params.isArray() || params.isCallable()) {
                    m_engine->throwError(QJSValue::TypeError, QStringLiteral("Method parameters must be an object."));
                    return QJSValue(QJSValue::UndefinedValue);
                }

                const auto orientationParam = params.property(QStringLiteral("orientation"));
                if (!orientationParam.isUndefined()) {
                    if (!orientationParam.isString() || !isValidOrientation(orientationParam.toString())) {
                        m_engine->throwError(QJSValue::TypeError, QStringLiteral("Parameter \"orientation\" must be \"horizontal\" or \"vertical\"."));
                        return QJSValue(QJSValue::UndefinedValue);
                    }
                    orientation = orientationParam.toString();
                    shouldSave = true;
                }

                const auto splitRatioParam = params.property(QStringLiteral("splitRatio"));
                if (!splitRatioParam.isUndefined()) {
                    if (!splitRatioParam.isNumber() || !isValidSplitRatio(splitRatioParam.toNumber())) {
                        m_engine->throwError(QJSValue::TypeError, QStringLiteral("Parameter \"splitRatio\" must be a number between 0 and 1."));
                        return QJSValue(QJSValue::UndefinedValue);
                    }
                    splitRatio = splitRatioParam.toNumber();
                    shouldSave = true;
                }

                const auto resultVisibleParam = params.property(QStringLiteral("resultVisible"));
                if (!resultVisibleParam.isUndefined()) {
                    if (!resultVisibleParam.isBool()) {
                        m_engine->throwError(QJSValue::TypeError, QStringLiteral("Parameter \"resultVisible\" must be a boolean."));
                        return QJSValue(QJSValue::UndefinedValue);
                    }
                    resultVisible = resultVisibleParam.toBool();
                    shouldSave = true;
                }
            }

            if (shouldSave) {
                QJsonObject savedObject;
                savedObject.insert(QStringLiteral("orientation"), orientation);
                savedObject.insert(QStringLiteral("splitRatio"), splitRatio);
                savedObject.insert(QStringLiteral("resultVisible"), resultVisible);
                const auto serialized = QString::fromUtf8(QJsonDocument(savedObject).toJson(QJsonDocument::Compact));
                if (!storage->setItem(QString::fromLatin1(PanelLayoutStorageKey), serialized, &error)) {
                    m_engine->throwError(QJSValue::GenericError, error.message.isEmpty() ? BatchProcessInterface::tr("Failed to save persistent storage.") : error.message);
                    return QJSValue(QJSValue::UndefinedValue);
                }
            }

            auto result = m_engine->newObject();
            result.setProperty(QStringLiteral("orientation"), orientation);
            result.setProperty(QStringLiteral("splitRatio"), splitRatio);
            result.setProperty(QStringLiteral("resultVisible"), resultVisible);
            return result;
        }

    private:
        QPointer<ScriptExecutionContext> m_context;
        QJSEngine *m_engine;
        QPointer<StorageModuleExtension> m_storageModuleExtension;
    };

    ScriptExecutionBuiltinScript::ScriptExecutionBuiltinScript(BatchProcessInterface *batchProcessInterface, StorageModuleExtension *storageModuleExtension, QObject *parent)
        : QObject(parent), m_storageModuleExtension(storageModuleExtension) {
        Q_ASSERT(batchProcessInterface);
        Q_ASSERT(storageModuleExtension);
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

        auto bridge = new ScriptExecutionBridge(context, engine, m_storageModuleExtension.data(), engine);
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
