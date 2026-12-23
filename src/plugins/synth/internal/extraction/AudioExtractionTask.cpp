// SPDX-FileCopyrightText: Team OpenVPI
// SPDX-License-Identifier: LGPL-3.0-or-later

#include "AudioExtractionTask.h"

#include <QFutureWatcher>
#include <QVariantMap>

#include <synth/AudioExtractionJob.h>
#include <synth/AudioExtractionService.h>
#include <synth/SynthInterface.h>

namespace Synth::Internal {

    AudioExtractionTask::AudioExtractionTask(Type type, QObject *parent)
        : QObject(parent), m_type(type) {
    }

    AudioExtractionTask::~AudioExtractionTask() {
        cancel();
    }

    AudioExtractionType AudioExtractionTask::extractionType() const {
        switch (m_type) {
            case Notes: return AudioExtractionType::Note;
            case Tempo: return AudioExtractionType::Tempo;
            case Pitch: return AudioExtractionType::Pitch;
            case Separation: return AudioExtractionType::Separation;
        }
        return AudioExtractionType::Note;
    }

    bool AudioExtractionTask::busy() const {
        return m_job && m_job->isRunning();
    }

    bool AudioExtractionTask::refreshing() const {
        return m_refreshing;
    }

    double AudioExtractionTask::progress() const {
        return m_job && m_job->isProgressDeterminate() ? m_job->progress() : 0.0;
    }

    QString AudioExtractionTask::error() const {
        return m_error;
    }

    const AudioExtractionResult &AudioExtractionTask::result() const {
        return m_job ? m_job->result() : m_emptyResult;
    }

    QVariantList AudioExtractionTask::extractors() const {
        QVariantList list;
        for (const auto &extractor : m_extractors) {
            list.append(QVariantMap{
                {QStringLiteral("name"), tr("%1 — %2").arg(extractor.name, extractor.serviceName)},
                {QStringLiteral("trackNames"), extractor.tracks},
            });
        }
        return list;
    }

    void AudioExtractionTask::refresh() {
        if (busy())
            return;
        cancel();
        m_extractors.clear();
        Q_EMIT extractorsChanged();
        m_error.clear();

        auto *service = SynthInterface::instance() ? SynthInterface::instance()->audioExtractionService() : nullptr;
        if (!service) {
            m_error = tr("Audio extraction service is unavailable.");
            Q_EMIT changed();
            return;
        }

        m_refreshing = true;
        const auto generation = ++m_generation;
        m_discovery = service->discoverExtractors(extractionType());
        auto *watcher = new QFutureWatcher<AudioExtractorDiscoveryResult>(this);
        connect(watcher, &QFutureWatcherBase::finished, this, [this, watcher, generation] {
            watcher->deleteLater();
            if (generation != m_generation)
                return;
            m_refreshing = false;
            if (!watcher->future().isCanceled() && watcher->future().resultCount() > 0) {
                const auto discovery = watcher->result();
                m_extractors = discovery.extractors;
                Q_EMIT extractorsChanged();
                m_error = discovery.errors.join(u'\n');
                if (m_extractors.isEmpty() && m_error.isEmpty())
                    m_error = tr("No extractors are available. Check your synthesis services.");
            }
            Q_EMIT changed();
        });
        watcher->setFuture(m_discovery);
        Q_EMIT changed();
    }

    void AudioExtractionTask::cancel() {
        ++m_generation;
        if (m_refreshing) {
            m_discovery.cancel();
            m_refreshing = false;
        }
        if (m_job) {
            m_job->cancel();
            m_job->deleteLater();
            m_job = nullptr;
        }
        Q_EMIT changed();
    }

    void AudioExtractionTask::start(int extractorIndex, const AudioExtractionInput &input, int outputTrackCount, const QList<int> &outputRoutes,
                                    std::optional<Audio::EmbeddedAudio::Compression> compression) {
        if (busy() || refreshing() || extractorIndex < 0 || extractorIndex >= m_extractors.size())
            return;
        auto *service = SynthInterface::instance() ? SynthInterface::instance()->audioExtractionService() : nullptr;
        if (!service) {
            m_error = tr("Audio extraction service is unavailable.");
            Q_EMIT changed();
            return;
        }

        if (m_job) {
            m_job->cancel();
            m_job->deleteLater();
            m_job = nullptr;
        }
        m_error.clear();
        AudioSeparationOptions separation;
        separation.outputTrackCount = outputTrackCount;
        separation.outputRoutes = outputRoutes;
        separation.embeddedCompression = compression;
        const auto generation = ++m_generation;
        m_job = service->startExtraction(extractionType(), m_extractors.at(extractorIndex), input, separation, this);
        connect(m_job, &AudioExtractionJob::progressChanged, this, &AudioExtractionTask::changed);
        connect(m_job, &AudioExtractionJob::finished, this, [this, generation, job = m_job.data()] {
            if (generation != m_generation || m_job != job)
                return;
            if (job->isCanceled()) {
                Q_EMIT changed();
                return;
            }
            if (!job->errorMessage().isEmpty()) {
                m_error = job->errorMessage();
                Q_EMIT changed();
                return;
            }
            Q_EMIT changed();
            Q_EMIT succeeded();
        });
        Q_EMIT changed();
    }

}

#include "moc_AudioExtractionTask.cpp"
