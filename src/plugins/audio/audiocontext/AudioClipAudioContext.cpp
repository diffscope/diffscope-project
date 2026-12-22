// SPDX-FileCopyrightText: Team OpenVPI
// SPDX-License-Identifier: LGPL-3.0-or-later

#include "AudioClipAudioContext.h"
#include "AudioClipAudioContext_p.h"

#include <initializer_list>
#include <utility>

#include <QDir>
#include <QFileInfo>
#include <QHash>

#include <TalcsCore/BufferingAudioSource.h>
#include <TalcsCore/PositionableAudioSource.h>
#include <TalcsCore/PositionableMixerAudioSource.h>
#include <TalcsDspx/DspxAudioClipContext.h>
#include <TalcsDspx/DspxTrackContext.h>

#include <dspxmodelORM/AudioClip.h>
#include <coreplugin/ProjectWindowInterface.h>
#include <audio/EmbeddedAudio.h>
#include <audio/internal/AudioPreference.h>
#include <audio/internal/HashHelper.h>

namespace Audio {

    QString AudioClipAudioContextPrivate::findReferencedFile(const dspx::AudioPathInfo &path, const QString &projectPath) {
        if (projectPath.isEmpty() || path.digest.isEmpty())
            return {};
        const auto directory = QFileInfo(projectPath).absoluteDir();
        for (const auto &relative : {QDir(path.relativeDir).filePath(path.fileName), path.fileName}) {
            const auto file = QDir::cleanPath(directory.absoluteFilePath(relative));
            if (QFileInfo(file).isFile() && Internal::HashHelper::digest(file).compare(path.digest, Qt::CaseInsensitive) == 0)
                return file;
        }
        return {};
    }

    static QHash<dspx::AudioClip *, AudioClipAudioContext *> s_audioClipAudioContexts;

    static quintptr audioClipId(dspx::AudioClip *clip) {
        return reinterpret_cast<quintptr>(clip);
    }

    AudioClipAudioContext::AudioClipAudioContext(Core::ProjectWindowInterface *windowHandle, dspx::AudioClip *clip, talcs::DspxTrackContext *trackContext)
        : QObject(windowHandle), d_ptr(new AudioClipAudioContextPrivate) {
        Q_D(AudioClipAudioContext);
        d->q_ptr = this;
        d->windowHandle = windowHandle;
        d->clip = clip;
        d->trackContext = trackContext;
        d->clipContext = trackContext->addAudioClip(audioClipId(clip));
        s_audioClipAudioContexts.insert(clip, this);
        d->updateReadAheadSize();
    }

    AudioClipAudioContext::~AudioClipAudioContext() {
        Q_D(AudioClipAudioContext);
        s_audioClipAudioContexts.remove(d->clip);
        if (d->trackContext) {
            d->trackContext->removeAudioClip(audioClipId(d->clip));
        }
    }

    AudioClipAudioContext *AudioClipAudioContext::of(dspx::AudioClip *clip) {
        return s_audioClipAudioContexts.value(clip);
    }

    Core::ProjectWindowInterface *AudioClipAudioContext::windowHandle() const {
        Q_D(const AudioClipAudioContext);
        return d->windowHandle;
    }

    dspx::AudioClip *AudioClipAudioContext::clip() const {
        Q_D(const AudioClipAudioContext);
        return d->clip;
    }

    AudioClipAudioContext::Status AudioClipAudioContext::status() const {
        Q_D(const AudioClipAudioContext);
        return d->status;
    }

    QString AudioClipAudioContext::realAudioPath() const {
        Q_D(const AudioClipAudioContext);
        return d->realAudioPath;
    }

    bool AudioClipAudioContext::embeddedLossless() const {
        Q_D(const AudioClipAudioContext);
        const auto key = d->clip->path().embeddedKey;
        if (key.isEmpty()) {
            return false;
        }
        const auto *embedded = EmbeddedAudio::of(d->windowHandle->projectDocumentContext());
        return embedded && embedded->isLossless(key);
    }

    double AudioClipAudioContext::sourceSampleRate() const {
        Q_D(const AudioClipAudioContext);
        return d->sourceInfo.sampleRate;
    }

    qint64 AudioClipAudioContext::sourceSampleCount() const {
        Q_D(const AudioClipAudioContext);
        return d->sourceInfo.frameCount;
    }

    AudioFileInfo AudioClipAudioContext::sourceInfo() const {
        Q_D(const AudioClipAudioContext);
        return d->sourceInfo;
    }

    talcs::PositionableMixerAudioSource *AudioClipAudioContext::controlMixer() const {
        Q_D(const AudioClipAudioContext);
        return d->clipContext->controlMixer();
    }

    talcs::PositionableMixerAudioSource *AudioClipAudioContext::clipMixer() const {
        Q_D(const AudioClipAudioContext);
        return d->clipContext->clipMixer();
    }

    talcs::PositionableAudioSource *AudioClipAudioContext::contentSource() const {
        Q_D(const AudioClipAudioContext);
        return d->clipContext->contentSource();
    }

    AudioClipAudioContext *AudioClipAudioContextPrivate::create(Core::ProjectWindowInterface *windowHandle, dspx::AudioClip *clip, talcs::DspxTrackContext *trackContext) {
        return new AudioClipAudioContext(windowHandle, clip, trackContext);
    }

    AudioClipAudioContextPrivate *AudioClipAudioContextPrivate::of(AudioClipAudioContext *q) {
        return q->d_func();
    }

    void AudioClipAudioContextPrivate::updateReadAheadSizes() {
        for (auto context : std::as_const(s_audioClipAudioContexts)) {
            of(context)->updateReadAheadSize();
        }
    }

    void AudioClipAudioContextPrivate::updateReadAheadSize() {
        if (!trackContext) {
            return;
        }
        if (auto source = clipContext->contentSource()) {
            source->setReadAheadSize(Internal::AudioPreference::readAheadSize());
        }
    }

    void AudioClipAudioContextPrivate::setStatus(AudioClipAudioContext::Status status_) {
        Q_Q(AudioClipAudioContext);
        if (status == status_) {
            return;
        }
        status = status_;
        Q_EMIT q->statusChanged(status);
    }

    void AudioClipAudioContextPrivate::setRealAudioPath(const QString &path) {
        Q_Q(AudioClipAudioContext);
        if (realAudioPath != path) {
            realAudioPath = path;
            Q_EMIT q->realAudioPathChanged(path);
        }
    }

    void AudioClipAudioContextPrivate::notifyAudioChanged() {
        Q_Q(AudioClipAudioContext);
        Q_EMIT q->audioChanged();
    }

}

#include "moc_AudioClipAudioContext.cpp"
