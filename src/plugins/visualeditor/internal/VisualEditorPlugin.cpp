// SPDX-FileCopyrightText: Team OpenVPI
// SPDX-License-Identifier: LGPL-3.0-or-later

#include "VisualEditorPlugin.h"

#include <QAnyStringView>
#include <QQmlComponent>
#include <QSettings>

#include <CoreApi/runtimeinterface.h>
#include <CoreApi/settingcatalog.h>
#include <CoreApi/translationmanager.h>

#include <extensionsystem/pluginspec.h>

#include <QAKCore/actionregistry.h>
#include <QAKQuick/quickpresentation.h>

#include <colorscheme/ColorSchemeManager.h>

#include <coreplugin/CoreInterface.h>
#include <coreplugin/HomeWindowInterface.h>
#include <coreplugin/ProjectWindowInterface.h>

#include <visualeditor/ViewLayerRegistry.h>
#include <visualeditor/internal/AdditionalTrackAddOn.h>
#include <visualeditor/internal/ArrangementAddOn.h>
#include <visualeditor/internal/EditorPage.h>
#include <visualeditor/internal/EditorPreference.h>
#include <visualeditor/internal/MixerAddOn.h>
#include <visualeditor/internal/PianoRollAddOn.h>
#include <visualeditor/internal/ProjectAddOn.h>
#include <visualeditor/internal/VisualEditorColorSchemeProvider.h>
#include <visualeditor/internal/VisualEditorTheme.h>
#include <visualeditor/ProjectEditorInterface.h>

#include <org.diffscope.visualeditor_actions.qak.h>

namespace VisualEditor::Internal {

    VisualEditorPlugin::VisualEditorPlugin() {
    }

    VisualEditorPlugin::~VisualEditorPlugin() = default;

    bool VisualEditorPlugin::initialize(const QStringList &arguments, QString *errorMessage) {
        Core::RuntimeInterface::translationManager()->addTranslationPath(pluginSpec()->location() + QStringLiteral("/translations"));
        Core::CoreInterface::actionRegistry()->addExtension(::visualeditorActionExtension());

        initializeSingletons();
        initializeEditorPreference();
        initializeSettings();
        initializeWindows();
        initializeHelpContents();

        return true;
    }

    void VisualEditorPlugin::extensionsInitialized() {
        auto registry = ViewLayerRegistry::instance();
        const auto registerLayer = [this, registry](ViewLayerPoint point, QAnyStringView typeName) {
            auto component = new QQmlComponent(Core::RuntimeInterface::qmlEngine(), "DiffScope.VisualEditor", typeName, this);
            if (component->isError()) {
                qFatal() << component->errorString();
            }
            registry->registerLayer(point, component);
        };

        registerLayer(ViewLayerPoint::PianoRollBackground, "PianoRollSingerBackgroundLayer");
        registerLayer(ViewLayerPoint::PianoRollBackground, "PianoRollProblemBackground");
        registerLayer(ViewLayerPoint::PianoRollContent, "PianoRollLyricLayer");
        registerLayer(ViewLayerPoint::PianoRollContent, "PianoRollNoteLayer");
        registerLayer(ViewLayerPoint::PianoRollContent, "PianoRollPitchLayer");
        registerLayer(ViewLayerPoint::PianoRollContent, "PianoRollClipRangeLayer");
        registerLayer(ViewLayerPoint::PianoRollForeground, "PianoRollProblemForeground");
        registerLayer(ViewLayerPoint::PianoRollForeground, "PianoRollSingerDropLayer");
        registerLayer(ViewLayerPoint::PianoRollTimelineForeground, "EditorTimelineLoopIndicatorLayer");
        registerLayer(ViewLayerPoint::PianoRollTimelineForeground, "EditorTimelinePlayheadLayer");
        registerLayer(ViewLayerPoint::ArrangementContent, "ArrangementClipEditLayer");
        registerLayer(ViewLayerPoint::ArrangementClipContent, "SingingClipThumbnailLayer");
        registerLayer(ViewLayerPoint::ArrangementClipAdornment, "ClipSingerLayer");
        registerLayer(ViewLayerPoint::ArrangementClipAdornment, "ClipProblemLayer");
        registerLayer(ViewLayerPoint::ArrangementTimelineForeground, "EditorTimelineLoopIndicatorLayer");
        registerLayer(ViewLayerPoint::ArrangementTimelineForeground, "EditorTimelinePlayheadLayer");
        registerLayer(ViewLayerPoint::PhonemeBackground, "PhonemeNoteBoundaryLayer");
        registerLayer(ViewLayerPoint::ParameterBackground, "ParameterOverlayLayer");
    }

    bool VisualEditorPlugin::delayedInitialize() {
        return IPlugin::delayedInitialize();
    }

    void VisualEditorPlugin::initializeSingletons() {
        new EditorPreference(this);
        new VisualEditorTheme(this);
        Core::RuntimeInterface::instance()->addObject(new ViewLayerRegistry(this));

        auto *colorSchemeManager = Core::CoreInterface::colorSchemeManager();
        colorSchemeManager->registerProvider(new VisualEditorColorSchemeProvider(this));
        colorSchemeManager->registerPresetFragment(QStringLiteral("dark"), QStringLiteral(":/diffscope/visualeditor/colorschemes/dark.json"));
        colorSchemeManager->registerPresetFragment(QStringLiteral("light"), QStringLiteral(":/diffscope/visualeditor/colorschemes/light.json"));
        colorSchemeManager->registerPresetFragment(QStringLiteral("high-contrast"), QStringLiteral(":/diffscope/visualeditor/colorschemes/high-contrast.json"));
        colorSchemeManager->registerPresetFragment(QStringLiteral("cozy"), QStringLiteral(":/diffscope/visualeditor/colorschemes/cozy.json"));
        colorSchemeManager->registerPresetFragment(QStringLiteral("soft"), QStringLiteral(":/diffscope/visualeditor/colorschemes/soft.json"));
        colorSchemeManager->registerPresetFragment(QStringLiteral("neutral"), QStringLiteral(":/diffscope/visualeditor/colorschemes/neutral.json"));
    }

    void VisualEditorPlugin::initializeEditorPreference() {
        auto editorPreference = EditorPreference::instance();
        editorPreference->load();
    }

    void VisualEditorPlugin::initializeSettings() {
        auto sc = Core::CoreInterface::settingCatalog();
        sc->addPage(new EditorPage);
    }

    void VisualEditorPlugin::initializeWindows() {
        Core::ProjectWindowInterfaceRegistry::instance()->attach<ProjectAddOn>();
        Core::ProjectWindowInterfaceRegistry::instance()->attach<ProjectEditorInterface>();
        Core::ProjectWindowInterfaceRegistry::instance()->attach<AdditionalTrackAddOn>();
        Core::ProjectWindowInterfaceRegistry::instance()->attach<PianoRollAddOn>();
        Core::ProjectWindowInterfaceRegistry::instance()->attach<ArrangementAddOn>();
        Core::ProjectWindowInterfaceRegistry::instance()->attach<MixerAddOn>();
    }

    void VisualEditorPlugin::initializeHelpContents() {
        auto component = new QQmlComponent(Core::RuntimeInterface::qmlEngine(), "DiffScope.VisualEditor", "MoveAndZoomWelcomeWizardPage", this);
        if (component->isError()) {
            qFatal() << component->errorString();
        }
        QAK::registerQuickComponent(Core::CoreInterface::actionContext(), QStringLiteral("org.diffscope.visualeditor.welcomeWizard.moveAndZoom"), component, this);
    }
}
