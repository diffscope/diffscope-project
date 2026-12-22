// SPDX-FileCopyrightText: Team OpenVPI
// SPDX-License-Identifier: LGPL-3.0-or-later

#include "AudioBatchProcessModulePlugin.h"

#include <QDir>
#include <QLoggingCategory>
#include <QUrl>

#include <CoreApi/runtimeinterface.h>
#include <CoreApi/translationmanager.h>

#include <extensionsystem/pluginspec.h>

#include <audiobatchprocessmodule/internal/AudioModuleExtension.h>
#include <batchprocess/BatchProcessInterface.h>

namespace AudioBatchProcessModule::Internal {

    Q_STATIC_LOGGING_CATEGORY(lcAudioBatchProcessModulePlugin, "diffscope.audiobatchprocessmodule.plugin")

    AudioBatchProcessModulePlugin::AudioBatchProcessModulePlugin() = default;

    AudioBatchProcessModulePlugin::~AudioBatchProcessModulePlugin() = default;

    bool AudioBatchProcessModulePlugin::initialize(const QStringList &arguments, QString *errorMessage) {
        Q_UNUSED(arguments)
        Q_UNUSED(errorMessage)

        qCInfo(lcAudioBatchProcessModulePlugin) << "Initializing Audio Batch Process Module plugin";
        Core::RuntimeInterface::translationManager()->addTranslationPath(pluginSpec()->location() + QStringLiteral("/translations"));

        auto batchProcessInterface = BatchProcess::BatchProcessInterface::instance();
        new AudioModuleExtension(batchProcessInterface, this);

        const QDir builtinDirectory(pluginSpec()->location() + QStringLiteral("/builtin"));
        const auto builtinProjects = builtinDirectory.entryInfoList(QDir::Dirs | QDir::NoDotAndDotDot, QDir::Name);
        for (const auto &builtinProject : builtinProjects) {
            batchProcessInterface->registerBuiltinScriptPath(this, builtinProject.absoluteFilePath());
        }

        const QDir typesDirectory(pluginSpec()->location() + QStringLiteral("/types"));
        batchProcessInterface->registerDocLink(this, QStringLiteral("audio.d.ts"), QStringLiteral("TypeScript declarations for the diffscope:audio module."), QUrl::fromLocalFile(typesDirectory.absoluteFilePath(QStringLiteral("audio.d.ts"))).toString(QUrl::FullyEncoded));
        return true;
    }

    void AudioBatchProcessModulePlugin::extensionsInitialized() {
    }

    bool AudioBatchProcessModulePlugin::delayedInitialize() {
        return IPlugin::delayedInitialize();
    }

}
