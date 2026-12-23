// SPDX-FileCopyrightText: Team OpenVPI
// SPDX-License-Identifier: LGPL-3.0-or-later

#ifndef DIFFSCOPE_SYNTH_AUDIOEXTRACTIONSERVICE_H
#define DIFFSCOPE_SYNTH_AUDIOEXTRACTIONSERVICE_H

#include <optional>

#include <QFuture>
#include <QObject>
#include <QScopedPointer>
#include <QUuid>

#include <synth/AudioExtractionTypes.h>
#include <synth/synthglobal.h>

namespace Core {
    class ProjectWindowInterface;
}

namespace dspx {
    class AudioClip;
}

namespace Synth {

    namespace Internal {
        class SynthService;
    }

    class AudioExtractionJob;
    class AudioExtractionServicePrivate;

    class SYNTH_EXPORT AudioExtractionService : public QObject {
        Q_OBJECT
        Q_DECLARE_PRIVATE(AudioExtractionService)

    public:
        ~AudioExtractionService() override;

        QFuture<AudioExtractorDiscoveryResult> discoverExtractors(std::optional<AudioExtractionType> type = std::nullopt,
                                                                  const QUuid &serviceId = {}) const;

        AudioExtractionJob *startExtraction(AudioExtractionType type, const AudioExtractorInfo &extractor,
                                            const AudioExtractionInput &input,
                                            const AudioSeparationOptions &separation = {},
                                            QObject *parent = nullptr) const;

        AudioExtractionApplyResult applyExtractedNotes(Core::ProjectWindowInterface *window,
                                                       dspx::AudioClip *clip,
                                                       const AudioExtractionResult &result) const;
        AudioExtractionApplyResult applyExtractedPitch(Core::ProjectWindowInterface *window,
                                                       dspx::AudioClip *clip,
                                                       const AudioExtractionResult &result) const;
        AudioExtractionApplyResult applySeparatedAudio(Core::ProjectWindowInterface *window,
                                                       dspx::AudioClip *clip,
                                                       const AudioExtractionResult &result,
                                                       const SeparatedTrackApplyOptions &options) const;

    private:
        friend class Internal::SynthService;

        explicit AudioExtractionService(QObject *parent = nullptr);

        QScopedPointer<AudioExtractionServicePrivate> d_ptr;
    };

}

#endif // DIFFSCOPE_SYNTH_AUDIOEXTRACTIONSERVICE_H
