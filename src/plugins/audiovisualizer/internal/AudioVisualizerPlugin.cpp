// SPDX-FileCopyrightText: Team OpenVPI
// SPDX-License-Identifier: LGPL-3.0-or-later

#include "AudioVisualizerPlugin.h"

#include <QQmlComponent>

#include <CoreApi/runtimeinterface.h>
#include <CoreApi/settingcatalog.h>
#include <CoreApi/translationmanager.h>

#include <extensionsystem/pluginspec.h>

#include <QAKCore/actionregistry.h>

#include <coreplugin/CoreInterface.h>
#include <coreplugin/ProjectWindowInterface.h>

#include <audiovisualizer/internal/AudioFileDropAddOn.h>
#include <audiovisualizer/internal/AudioMipmapAddOn.h>
#include <audiovisualizer/internal/AutoPageScrollingAddOn.h>
#include <audiovisualizer/internal/ClavierMidiPreviewAddOn.h>
#include <audiovisualizer/internal/LevelMeterAddOn.h>
#include <audiovisualizer/internal/MasterTrackAddOn.h>
#include <audiovisualizer/internal/MidiRecordingQuantizationAddOn.h>
#include <audiovisualizer/internal/NoteMidiPreviewAddOn.h>
#include <audiovisualizer/internal/NotePreviewPage.h>
#include <audiovisualizer/internal/NotePreviewSettings.h>

#include <visualeditor/ViewLayerRegistry.h>

#include <org.diffscope.audiovisualizer_actions.qak.h>

namespace AudioVisualizer::Internal {

    AudioVisualizerPlugin::AudioVisualizerPlugin() {
    }

    AudioVisualizerPlugin::~AudioVisualizerPlugin() = default;

    bool AudioVisualizerPlugin::initialize(const QStringList &arguments, QString *errorMessage) {
        new NotePreviewSettings(this);
        Core::RuntimeInterface::translationManager()->addTranslationPath(pluginSpec()->location() + QStringLiteral("/translations"));
        Core::CoreInterface::actionRegistry()->addExtension(::audiovisualizerActionExtension());
        Core::ProjectWindowInterfaceRegistry::instance()->attach<AudioFileDropAddOn>();
        Core::ProjectWindowInterfaceRegistry::instance()->attach<AudioMipmapAddOn>();
        Core::ProjectWindowInterfaceRegistry::instance()->attach<MasterTrackAddOn>();
        Core::ProjectWindowInterfaceRegistry::instance()->attach<LevelMeterAddOn>();
        Core::ProjectWindowInterfaceRegistry::instance()->attach<MidiRecordingQuantizationAddOn>();
        Core::ProjectWindowInterfaceRegistry::instance()->attach<AutoPageScrollingAddOn>();
        Core::ProjectWindowInterfaceRegistry::instance()->attach<ClavierMidiPreviewAddOn>();
        Core::ProjectWindowInterfaceRegistry::instance()->attach<NoteMidiPreviewAddOn>();

        return true;
    }

    void AudioVisualizerPlugin::extensionsInitialized() {
        auto registry = VisualEditor::ViewLayerRegistry::instance();
        auto audioThumbnailComponent = new QQmlComponent(Core::RuntimeInterface::qmlEngine(), "DiffScope.AudioVisualizer", "AudioThumbnail", this);
        if (audioThumbnailComponent->isError()) {
            qFatal() << audioThumbnailComponent->errorString();
        }
        registry->registerLayer(VisualEditor::ViewLayerPoint::ArrangementClipContent, audioThumbnailComponent);
        auto audioFileDropComponent = new QQmlComponent(Core::RuntimeInterface::qmlEngine(), "DiffScope.AudioVisualizer", "AudioFileDropArea", this);
        if (audioFileDropComponent->isError()) {
            qFatal() << audioFileDropComponent->errorString();
        }
        registry->registerLayer(VisualEditor::ViewLayerPoint::ArrangementForeground, audioFileDropComponent);

        auto *catalog = Core::CoreInterface::settingCatalog();
        auto *page = new NotePreviewPage;
        if (auto *editorPage = catalog->page(QStringLiteral("org.diffscope.visualeditor.Editor")))
            editorPage->addPage(page);
        else
            catalog->addPage(page);
    }

    bool AudioVisualizerPlugin::delayedInitialize() {
        return IPlugin::delayedInitialize();
    }

}
