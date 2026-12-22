// SPDX-FileCopyrightText: Team OpenVPI
// SPDX-License-Identifier: LGPL-3.0-or-later

#include "AudioModuleExtension.h"

#include <QFile>
#include <QJSEngine>
#include <QLoggingCategory>
#include <QString>

#include <batchprocess/BatchProcessInterface.h>
#include <batchprocess/ScriptExecutionContext.h>

#include <audiobatchprocessmodule/internal/AudioModuleBridge.h>

namespace AudioBatchProcessModule::Internal {

    Q_STATIC_LOGGING_CATEGORY(lcAudioModule, "diffscope.audiobatchprocessmodule.audiomodule")

    namespace {

        constexpr auto ModuleName = "diffscope:audio";
        constexpr auto ModuleResourcePath = ":/diffscope/audiobatchprocessmodule/internalscripts/audio/audio-module.js";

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

    AudioModuleExtension::AudioModuleExtension(BatchProcess::BatchProcessInterface *batchProcessInterface, QObject *parent)
        : QObject(parent) {
        Q_ASSERT(batchProcessInterface);

        const auto extensionRegistered = batchProcessInterface->registerEngineExtension(this, [this](QJSEngine *engine, BatchProcess::ScriptExecutionContext *context) {
            installIntoEngine(engine, context);
        });
        const auto moduleRegistered = batchProcessInterface->registerModule(QString::fromLatin1(ModuleName), this, [this](BatchProcess::ScriptExecutionContext *context) {
            return createModule(context);
        });
        if (!extensionRegistered || !moduleRegistered) {
            qFatal("Failed to register the Batch Process audio module");
        }
        qCDebug(lcAudioModule) << "Registered audio module" << ModuleName;
    }

    AudioModuleExtension::~AudioModuleExtension() = default;

    void AudioModuleExtension::installIntoEngine(QJSEngine *engine, BatchProcess::ScriptExecutionContext *context) {
        if (!engine || !context || context->engine() != engine) {
            qFatal("The Batch Process audio engine extension received an invalid execution context");
        }
        QFile moduleFile(QString::fromLatin1(ModuleResourcePath));
        if (!moduleFile.open(QIODevice::ReadOnly)) {
            qFatal() << "Failed to open the embedded Batch Process audio module:" << moduleFile.errorString();
        }
        const auto factory = engine->evaluate(QString::fromUtf8(moduleFile.readAll()), moduleFile.fileName());
        if (factory.isError()) {
            qFatal() << "Failed to evaluate the embedded Batch Process audio module:" << javaScriptErrorText(factory);
        }
        if (!factory.isCallable()) {
            qFatal("The embedded Batch Process audio module did not return a factory function");
        }
        auto *bridge = new AudioModuleBridge(context, engine);
        QJSEngine::setObjectOwnership(bridge, QJSEngine::CppOwnership);
        const auto bundle = factory.call({engine->newQObject(bridge)});
        if (engine->hasError()) {
            qFatal() << "Failed to create the Batch Process audio module:" << javaScriptErrorText(engine->catchError());
        }
        if (bundle.isError()) {
            qFatal() << "Failed to create the Batch Process audio module:" << javaScriptErrorText(bundle);
        }
        if (!bundle.isObject() || !bundle.property(QStringLiteral("exports")).isObject()) {
            qFatal("The embedded Batch Process audio module factory returned an invalid helper bundle");
        }
        m_engineBundles.insert(engine, bundle);
        connect(context, &QObject::destroyed, this, [this, engine] {
            m_engineBundles.remove(engine);
        });
    }

    QJSValue AudioModuleExtension::createModule(BatchProcess::ScriptExecutionContext *context) const {
        if (!context || !context->engine()) {
            qFatal("The Batch Process audio module was requested without a JavaScript execution context");
        }
        const auto bundleIt = m_engineBundles.constFind(context->engine());
        if (bundleIt == m_engineBundles.constEnd()) {
            qFatal("The Batch Process audio module is not installed in this engine");
        }
        return bundleIt.value().property(QStringLiteral("exports"));
    }

}
