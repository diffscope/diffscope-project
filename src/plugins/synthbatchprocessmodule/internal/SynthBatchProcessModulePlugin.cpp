// SPDX-FileCopyrightText: Team OpenVPI
// SPDX-License-Identifier: LGPL-3.0-or-later

#include "SynthBatchProcessModulePlugin.h"

#include <QDir>
#include <QUrl>

#include <CoreApi/runtimeinterface.h>
#include <CoreApi/translationmanager.h>

#include <extensionsystem/pluginspec.h>

#include <batchprocess/BatchProcessInterface.h>

#include <synthbatchprocessmodule/internal/SynthModuleExtension.h>

namespace SynthBatchProcessModule::Internal {

    SynthBatchProcessModulePlugin::SynthBatchProcessModulePlugin() = default;

    SynthBatchProcessModulePlugin::~SynthBatchProcessModulePlugin() = default;

    bool SynthBatchProcessModulePlugin::initialize(const QStringList &arguments, QString *errorMessage) {
        Q_UNUSED(arguments)
        Q_UNUSED(errorMessage)

        Core::RuntimeInterface::translationManager()->addTranslationPath(pluginSpec()->location() + QStringLiteral("/translations"));

        auto batchProcessInterface = BatchProcess::BatchProcessInterface::instance();
        new SynthModuleExtension(batchProcessInterface, this);

        const QDir builtinDirectory(pluginSpec()->location() + QStringLiteral("/builtin"));
        const auto builtinProjects = builtinDirectory.entryInfoList(QDir::Dirs | QDir::NoDotAndDotDot, QDir::Name);
        for (const auto &builtinProject : builtinProjects) {
            batchProcessInterface->registerBuiltinScriptPath(this, builtinProject.absoluteFilePath());
        }

        const QDir typesDirectory(pluginSpec()->location() + QStringLiteral("/types"));
        batchProcessInterface->registerDocLink(this, QStringLiteral("synth.d.ts"), QStringLiteral("TypeScript declarations for the diffscope:synth module."), QUrl::fromLocalFile(typesDirectory.absoluteFilePath(QStringLiteral("synth.d.ts"))).toString(QUrl::FullyEncoded));
        return true;
    }

    void SynthBatchProcessModulePlugin::extensionsInitialized() {
    }

    bool SynthBatchProcessModulePlugin::delayedInitialize() {
        return IPlugin::delayedInitialize();
    }

}
