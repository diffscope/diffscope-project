// SPDX-FileCopyrightText: Team OpenVPI
// SPDX-License-Identifier: LGPL-3.0-or-later

#include "EditorBatchProcessModulePlugin.h"

#include <QDir>
#include <QUrl>

#include <CoreApi/runtimeinterface.h>
#include <CoreApi/translationmanager.h>

#include <extensionsystem/pluginspec.h>

#include <batchprocess/BatchProcessInterface.h>

#include <editorbatchprocessmodule/internal/EditorModuleExtension.h>

namespace EditorBatchProcessModule::Internal {

    EditorBatchProcessModulePlugin::EditorBatchProcessModulePlugin() = default;

    EditorBatchProcessModulePlugin::~EditorBatchProcessModulePlugin() = default;

    bool EditorBatchProcessModulePlugin::initialize(const QStringList &arguments, QString *errorMessage) {
        Q_UNUSED(arguments)
        Q_UNUSED(errorMessage)

        Core::RuntimeInterface::translationManager()->addTranslationPath(pluginSpec()->location() + QStringLiteral("/translations"));

        auto batchProcessInterface = BatchProcess::BatchProcessInterface::instance();
        new EditorModuleExtension(batchProcessInterface, this);

        const QDir builtinDirectory(pluginSpec()->location() + QStringLiteral("/builtin"));
        const auto builtinProjects = builtinDirectory.entryInfoList(QDir::Dirs | QDir::NoDotAndDotDot, QDir::Name);
        for (const auto &builtinProject : builtinProjects) {
            batchProcessInterface->registerBuiltinScriptPath(this, builtinProject.absoluteFilePath());
        }

        const QDir typesDirectory(pluginSpec()->location() + QStringLiteral("/types"));
        batchProcessInterface->registerDocLink(this, QStringLiteral("editor.d.ts"), QStringLiteral("TypeScript declarations for the diffscope:editor module."), QUrl::fromLocalFile(typesDirectory.absoluteFilePath(QStringLiteral("editor.d.ts"))).toString(QUrl::FullyEncoded));
        return true;
    }

    void EditorBatchProcessModulePlugin::extensionsInitialized() {
    }

    bool EditorBatchProcessModulePlugin::delayedInitialize() {
        return IPlugin::delayedInitialize();
    }

}
