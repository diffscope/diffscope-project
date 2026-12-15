// SPDX-FileCopyrightText: Team OpenVPI
// SPDX-License-Identifier: LGPL-3.0-or-later

#ifndef DIFFSCOPE_AUDIO_PLAYBACKADDON_H
#define DIFFSCOPE_AUDIO_PLAYBACKADDON_H

#include <qqmlintegration.h>

#include <CoreApi/windowinterface.h>

#include <audio/ProjectAudioContext.h>

namespace DspxProject {
    class Document;
    class ProjectTimeline;
}

namespace Core {
    class ProjectWindowInterface;
}

namespace dspx {
    class Model;
}

namespace Audio::Internal {

    class MidiRecordingAddOn;

    class PlaybackAddOn : public Core::WindowInterfaceAddOn {
        Q_OBJECT
        QML_ELEMENT
        QML_UNCREATABLE("")
        Q_PROPERTY(ProjectAudioContext *projectAudioContext MEMBER m_context CONSTANT)
        Q_PROPERTY(bool metronomeEnabled READ metronomeEnabled WRITE setMetronomeEnabled NOTIFY metronomeEnabledChanged)
    public:
        explicit PlaybackAddOn(QObject *parent = nullptr);
        ~PlaybackAddOn() override;

        void initialize() override;
        void extensionsInitialized() override;
        bool delayedInitialize() override;

        static PlaybackAddOn *of(Core::ProjectWindowInterface *windowHandle);

        Q_INVOKABLE void play();
        Q_INVOKABLE void pause();
        Q_INVOKABLE void stop();
        Q_INVOKABLE void togglePlayback();

        bool metronomeEnabled() const;
        void setMetronomeEnabled(bool enabled);

    Q_SIGNALS:
        void metronomeEnabledChanged(bool enabled);

    private:
        friend class MidiRecordingAddOn;

        qint64 tickToSample(int tick) const;
        int sampleToTick(qint64 sample) const;

        void syncLoopingRange();
        void syncPlaybackPosition();
        void applyStoppedPosition();
        void handlePlaybackStatusChanged(Audio::ProjectAudioContext::PlaybackStatus status);
        void handlePlaybackPositionChanged(int positionTick);
        void cancelPendingPlayback();
        void playAfterRecording(quint64 serial);
        void finishRecordingPlayback(bool stopRequested);

        ProjectAudioContext *m_context{};
        DspxProject::Document *m_document{};
        DspxProject::ProjectTimeline *m_projectTimeline{};
        dspx::Model *m_documentModel{};
        bool m_transportPositionFlag{true};
        bool m_syncingPlaybackPosition{false};
        int m_lastPlaybackPosition{};
        Audio::ProjectAudioContext::PlaybackStatus m_lastStatus{};
        quint64 m_playRequestSerial{};
    };

}

#endif // DIFFSCOPE_AUDIO_PLAYBACKADDON_H
