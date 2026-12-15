// SPDX-FileCopyrightText: Team OpenVPI
// SPDX-License-Identifier: LGPL-3.0-or-later

#include "AudioPreference.h"

#include <algorithm>

#include <QSettings>

#include <CoreApi/runtimeinterface.h>

namespace Audio::Internal {

    static constexpr int defaultReadAheadSize = 4096;
    static constexpr int maximumReadAheadSize = 65535;

    class AudioPreferencePrivate {
    public:
        AudioPreference::PlayheadBehavior playbackBehavior{};
        AudioPreference::PlaybackTogglingAction playbackTogglingAction{AudioPreference::PTA_PlayStop};
        bool playbackStopAtProjectEnd{false};
        int readAheadSize{defaultReadAheadSize};
        bool audioExporterClippingCheckEnabled{true};
        bool audioExporterEnableAdvancedOptions{false};
        bool audioExporterUseTemporaryFile{true};
        bool shouldPlayNotificationSoundWhenExportCompleted{true};
    };

    static AudioPreference *m_instance = nullptr;

    AudioPreference::AudioPreference(QObject *parent) : QObject(parent), d_ptr(new AudioPreferencePrivate) {
        Q_ASSERT(!m_instance);
        m_instance = this;
    }

    AudioPreference::~AudioPreference() {
        m_instance = nullptr;
    }

    AudioPreference *AudioPreference::instance() {
        return m_instance;
    }

    void AudioPreference::load() {
        Q_D(AudioPreference);
        auto settings = Core::RuntimeInterface::settings();
        settings->beginGroup(QStringLiteral("org.diffscope.audio.preference"));
        d->playbackBehavior = settings->value("playbackBehavior", QVariant::fromValue(PB_ReturnToStart)).value<PlayheadBehavior>();
        d->playbackTogglingAction = settings->value("playbackTogglingAction", QVariant::fromValue(PTA_PlayStop)).value<PlaybackTogglingAction>();
        d->playbackStopAtProjectEnd = settings->value("playbackStopAtProjectEnd", false).toBool();
        bool readAheadSizeValid = false;
        const int readAheadSize = settings->value("readAheadSize", defaultReadAheadSize).toInt(&readAheadSizeValid);
        d->audioExporterClippingCheckEnabled = settings->value("audioExporterClippingCheckEnabled", true).toBool();
        d->audioExporterEnableAdvancedOptions = settings->value("audioExporterEnableAdvancedOptions", false).toBool();
        d->audioExporterUseTemporaryFile = settings->value("audioExporterUseTemporaryFile", true).toBool();
        d->shouldPlayNotificationSoundWhenExportCompleted = settings->value("shouldPlayNotificationSoundWhenExportCompleted", true).toBool();
        emit playbackBehaviorChanged();
        emit playbackTogglingActionChanged();
        emit playbackStopAtProjectEndChanged();
        emit audioExporterClippingCheckEnabledChanged();
        emit audioExporterEnableAdvancedOptionsChanged();
        emit audioExporterUseTemporaryFileChanged();
        emit shouldPlayNotificationSoundWhenExportCompletedChanged();
        settings->endGroup();
        setReadAheadSize(readAheadSizeValid ? readAheadSize : defaultReadAheadSize);
    }

    void AudioPreference::save() const {
        Q_D(const AudioPreference);
        auto settings = Core::RuntimeInterface::settings();
        settings->beginGroup(QStringLiteral("org.diffscope.audio.preference"));
        settings->setValue("playbackBehavior", d->playbackBehavior);
        settings->setValue("playbackTogglingAction", d->playbackTogglingAction);
        settings->setValue("playbackStopAtProjectEnd", d->playbackStopAtProjectEnd);
        settings->setValue("readAheadSize", d->readAheadSize);
        settings->setValue("audioExporterClippingCheckEnabled", d->audioExporterClippingCheckEnabled);
        settings->setValue("audioExporterEnableAdvancedOptions", d->audioExporterEnableAdvancedOptions);
        settings->setValue("audioExporterUseTemporaryFile", d->audioExporterUseTemporaryFile);
        settings->setValue("shouldPlayNotificationSoundWhenExportCompleted", d->shouldPlayNotificationSoundWhenExportCompleted);
        settings->endGroup();
    }

#define M_INSTANCE_D      \
    Q_ASSERT(m_instance); \
    auto d = m_instance->d_func()

    AudioPreference::PlayheadBehavior AudioPreference::playbackBehavior() {
        M_INSTANCE_D;
        return d->playbackBehavior;
    }

    void AudioPreference::setPlaybackBehavior(PlayheadBehavior playbackBehavior) {
        M_INSTANCE_D;
        if (d->playbackBehavior == playbackBehavior)
            return;
        d->playbackBehavior = playbackBehavior;
        emit m_instance->playbackBehaviorChanged();
    }

    AudioPreference::PlaybackTogglingAction AudioPreference::playbackTogglingAction() {
        M_INSTANCE_D;
        return d->playbackTogglingAction;
    }

    void AudioPreference::setPlaybackTogglingAction(PlaybackTogglingAction playbackTogglingAction) {
        M_INSTANCE_D;
        if (d->playbackTogglingAction == playbackTogglingAction)
            return;
        d->playbackTogglingAction = playbackTogglingAction;
        emit m_instance->playbackTogglingActionChanged();
    }

    bool AudioPreference::playbackStopAtProjectEnd() {
        M_INSTANCE_D;
        return d->playbackStopAtProjectEnd;
    }

    void AudioPreference::setPlaybackStopAtProjectEnd(bool enabled) {
        M_INSTANCE_D;
        if (d->playbackStopAtProjectEnd == enabled)
            return;
        d->playbackStopAtProjectEnd = enabled;
        emit m_instance->playbackStopAtProjectEndChanged();
    }

    int AudioPreference::readAheadSize() {
        M_INSTANCE_D;
        return d->readAheadSize;
    }

    void AudioPreference::setReadAheadSize(int size) {
        M_INSTANCE_D;
        size = std::clamp(size, 0, maximumReadAheadSize);
        if (d->readAheadSize == size) {
            return;
        }
        d->readAheadSize = size;
        Q_EMIT m_instance->readAheadSizeChanged();
    }

    bool AudioPreference::audioExporterClippingCheckEnabled() {
        M_INSTANCE_D;
        return d->audioExporterClippingCheckEnabled;
    }

    void AudioPreference::setAudioExporterClippingCheckEnabled(bool enabled) {
        M_INSTANCE_D;
        if (d->audioExporterClippingCheckEnabled == enabled)
            return;
        d->audioExporterClippingCheckEnabled = enabled;
        emit m_instance->audioExporterClippingCheckEnabledChanged();
    }

    bool AudioPreference::audioExporterEnableAdvancedOptions() {
        M_INSTANCE_D;
        return d->audioExporterEnableAdvancedOptions;
    }

    void AudioPreference::setAudioExporterEnableAdvancedOptions(bool enabled) {
        M_INSTANCE_D;
        if (d->audioExporterEnableAdvancedOptions == enabled)
            return;
        d->audioExporterEnableAdvancedOptions = enabled;
        emit m_instance->audioExporterEnableAdvancedOptionsChanged();
    }

    bool AudioPreference::audioExporterUseTemporaryFile() {
        M_INSTANCE_D;
        return d->audioExporterUseTemporaryFile;
    }

    void AudioPreference::setAudioExporterUseTemporaryFile(bool enabled) {
        M_INSTANCE_D;
        if (d->audioExporterUseTemporaryFile == enabled)
            return;
        d->audioExporterUseTemporaryFile = enabled;
        emit m_instance->audioExporterUseTemporaryFileChanged();
    }

    bool AudioPreference::shouldPlayNotificationSoundWhenExportCompleted() {
        M_INSTANCE_D;
        return d->shouldPlayNotificationSoundWhenExportCompleted;
    }

    void AudioPreference::setShouldPlayNotificationSoundWhenExportCompleted(bool shouldPlay) {
        M_INSTANCE_D;
        if (d->shouldPlayNotificationSoundWhenExportCompleted == shouldPlay)
            return;
        d->shouldPlayNotificationSoundWhenExportCompleted = shouldPlay;
        emit m_instance->shouldPlayNotificationSoundWhenExportCompletedChanged();
    }

}
