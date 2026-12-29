// SPDX-FileCopyrightText: Team OpenVPI
// SPDX-License-Identifier: LGPL-3.0-or-later

#include "BatchProcessPlugin.h"

#include <QDir>
#include <QLoggingCategory>
#include <QUrl>

#include <CoreApi/runtimeinterface.h>
#include <CoreApi/settingcatalog.h>
#include <CoreApi/translationmanager.h>

#include <extensionsystem/pluginspec.h>

#include <QAKCore/actionregistry.h>

#include <colorscheme/ColorSchemeManager.h>

#include <coreplugin/CoreInterface.h>
#include <coreplugin/HomeWindowInterface.h>
#include <coreplugin/ProjectWindowInterface.h>

#include <batchprocess/BatchProcessInterface.h>
#include <batchprocess/DocumentInterface.h>
#include <batchprocess/FileSystemAccessInterface.h>
#include <batchprocess/JavaScriptConsoleInterface.h>
#include <batchprocess/ShellInterface.h>
#include <batchprocess/StorageInterface.h>
#include <batchprocess/internal/BatchProcessAddOn.h>
#include <batchprocess/internal/BatchProcessColorSchemeProvider.h>
#include <batchprocess/internal/BatchProcessPage.h>
#include <batchprocess/internal/BatchProcessSettings.h>
#include <batchprocess/internal/BatchProcessTheme.h>
#include <batchprocess/internal/CoreModuleExtension.h>
#include <batchprocess/internal/FileSystemModuleExtension.h>
#include <batchprocess/internal/IntlExtension.h>
#include <batchprocess/internal/JavaScriptConsoleAddOn.h>
#include <batchprocess/internal/JavaScriptConsoleExtension.h>
#include <batchprocess/internal/RuntimeModuleExtension.h>
#include <batchprocess/internal/ScriptEditorSettings.h>
#include <batchprocess/internal/ScriptExecutionBuiltinScript.h>
#include <batchprocess/internal/ShellModuleExtension.h>
#include <batchprocess/internal/StorageModuleExtension.h>

#include <org.diffscope.batchprocess_actions.qak.h>

namespace BatchProcess::Internal {

    Q_STATIC_LOGGING_CATEGORY(lcBatchProcessPlugin, "diffscope.batchprocess.plugin")

    BatchProcessPlugin::BatchProcessPlugin() = default;

    BatchProcessPlugin::~BatchProcessPlugin() = default;

    bool BatchProcessPlugin::initialize(const QStringList &arguments, QString *errorMessage) {
        Q_UNUSED(arguments)
        Q_UNUSED(errorMessage)

        qCInfo(lcBatchProcessPlugin) << "Initializing Batch Process plugin";
        Core::RuntimeInterface::translationManager()->addTranslationPath(pluginSpec()->location() + QStringLiteral("/translations"));

        new BatchProcessSettings(this);
        new BatchProcessTheme(this);
        Core::CoreInterface::colorSchemeManager()->registerProvider(new BatchProcessColorSchemeProvider(this));
        auto batchProcessInterface = new BatchProcessInterface(this);
        auto consoleInterface = new JavaScriptConsoleInterface(this);
        auto fileSystemAccessInterface = new FileSystemAccessInterface(this);
        auto shellInterface = new ShellInterface(this);
        auto storageInterface = new StorageInterface(this);
        auto documentInterface = new DocumentInterface(this);
        new JavaScriptConsoleExtension(batchProcessInterface, consoleInterface, this);
        new IntlExtension(batchProcessInterface, this);
        new FileSystemModuleExtension(batchProcessInterface, fileSystemAccessInterface, this);
        new ShellModuleExtension(batchProcessInterface, shellInterface, fileSystemAccessInterface, this);
        auto storageModuleExtension = new StorageModuleExtension(batchProcessInterface, storageInterface, this);
        new ScriptEditorSettings(storageModuleExtension, this);
        new CoreModuleExtension(batchProcessInterface, documentInterface, this);
        new RuntimeModuleExtension(batchProcessInterface, this);
        new ScriptExecutionBuiltinScript(batchProcessInterface, storageModuleExtension, this);

        const QDir builtinDirectory(pluginSpec()->location() + QStringLiteral("/builtin"));
        const auto builtinProjects = builtinDirectory.entryInfoList(QDir::Dirs | QDir::NoDotAndDotDot, QDir::Name);
        for (const auto &builtinProject : builtinProjects) {
            batchProcessInterface->registerBuiltinScriptPath(this, builtinProject.absoluteFilePath());
        }

        Core::CoreInterface::actionRegistry()->addExtension(::batchprocessActionExtension());
        Core::HomeWindowInterfaceRegistry::instance()->attach<BatchProcessAddOn>();
        Core::HomeWindowInterfaceRegistry::instance()->attach<JavaScriptConsoleAddOn>();
        Core::ProjectWindowInterfaceRegistry::instance()->attach<BatchProcessAddOn>();
        Core::ProjectWindowInterfaceRegistry::instance()->attach<JavaScriptConsoleAddOn>();
        Core::CoreInterface::settingCatalog()->addPage(new BatchProcessPage);

        const QDir typesDirectory(pluginSpec()->location() + QStringLiteral("/types"));
        const auto registerDocLink = [&](const QString &fileName, const QString &description) {
            batchProcessInterface->registerDocLink(this, fileName, description, QUrl::fromLocalFile(typesDirectory.absoluteFilePath(fileName)).toString(QUrl::FullyEncoded));
        };
        registerDocLink(QStringLiteral("AGENTS.md"), QStringLiteral("Instructions for organizing and executing DiffScope batch processing scripts."));
        registerDocLink(QStringLiteral("core.d.ts"), QStringLiteral("TypeScript declarations for diffscope:core, covering projects, documents, selection, transactions, and the live DSPX model. The declarations depend on dspx.d.ts, fs.d.ts, shell.d.ts, and storage.d.ts."));
        registerDocLink(QStringLiteral("runtime.d.ts"), QStringLiteral("TypeScript declarations for script definitions, actions, methods, panels, and the diffscope:runtime module. The declarations depend on json-schema-2020-12.d.ts."));
        registerDocLink(QStringLiteral("dspx.d.ts"), QStringLiteral("TypeScript definitions of the serialized DSPX data model used by script APIs."));
        registerDocLink(QStringLiteral("fs.d.ts"), QStringLiteral("TypeScript declarations for the diffscope:fs file system access module."));
        registerDocLink(QStringLiteral("shell.d.ts"), QStringLiteral("TypeScript declarations for diffscope:shell, covering windows, dialogs, file pickers, notifications, and color schemes. The declarations depend on fs.d.ts."));
        registerDocLink(QStringLiteral("storage.d.ts"), QStringLiteral("TypeScript declarations for diffscope:storage, covering session and persistent key-value storage."));
        registerDocLink(QStringLiteral("json-schema-2020-12.d.ts"), QStringLiteral("TypeScript definitions of JSON Schema Draft 2020-12 used for script method parameters and results."));
        return true;
    }

    void BatchProcessPlugin::extensionsInitialized() {
        qCInfo(lcBatchProcessPlugin) << "Initializing Batch Process script runtime";
        BatchProcessInterface::instance()->reloadScripts();
    }

    bool BatchProcessPlugin::delayedInitialize() {
        return IPlugin::delayedInitialize();
    }

}

#include "moc_BatchProcessPlugin.cpp"
