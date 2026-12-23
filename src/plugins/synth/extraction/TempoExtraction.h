// SPDX-FileCopyrightText: Team OpenVPI
// SPDX-License-Identifier: LGPL-3.0-or-later

#ifndef DIFFSCOPE_SYNTH_TEMPOEXTRACTION_H
#define DIFFSCOPE_SYNTH_TEMPOEXTRACTION_H

#include <atomic>
#include <memory>
#include <optional>

#include <QList>
#include <QMap>
#include <QPointF>
#include <QString>
#include <QVector>

#include <SVSCraftCore/MusicTimeSignature.h>

#include <synth/AudioExtractionTypes.h>
#include <synth/synthglobal.h>

namespace Core {
    class ProjectWindowInterface;
}

namespace dspx {
    class AudioClip;
}

namespace Synth {

    struct SYNTH_EXPORT TempoExtractionInput {
        QList<ExtractedBeat> beats;
        QMap<int, double> tempi;
        QMap<int, SVS::MusicTimeSignature> timeSignatures;
        int resolution{};
        int position{};
        int clipStart{};
        int clipLength{};
        int length{};
        double startSeconds{};
        double durationSeconds{};
    };

    struct SYNTH_EXPORT TempoExtractionOptions {
        bool variable{};
        bool automatic{true};
        bool automaticReference{true};
        bool moveAudio{true};
        double bpm{120};
        double smoothing{75};
        int minimumSegmentBeats{4};
        int referenceBeat{};
        int referenceTick{};
    };

    struct SYNTH_EXPORT TempoExtractionPlan {
        QString error;
        QString keepAudioPositionError;
        QMap<int, double> tempi;
        QVector<QPointF> candidateBeats;
        QVector<QPointF> tempoPoints;
        QVector<QPointF> errors;
        QVector<int> beatTicks;
        int referenceTick{};
        int position{};
        int begin{};
        int end{};
        int clipStart{};
        int clipLength{};
        int length{};
        int fittedCount{};
        bool moveAudio{true};
        double bpm{};
        double maxErrorMsec{};
        double audioShiftMsec{};

        bool isValid() const {
            return error.isEmpty() && !tempi.isEmpty();
        }
    };

    SYNTH_EXPORT TempoExtractionPlan planExtractedTempo(const TempoExtractionInput &input,
                                                        const TempoExtractionOptions &options = {},
                                                        const std::shared_ptr<std::atomic_bool> &cancelled = {});

    SYNTH_EXPORT std::optional<TempoExtractionInput> buildTempoExtractionInput(Core::ProjectWindowInterface *window,
                                                                               dspx::AudioClip *clip,
                                                                               const QList<ExtractedBeat> &beats,
                                                                               QString *errorMessage = nullptr);

    SYNTH_EXPORT AudioExtractionApplyResult applyTempoExtractionPlan(Core::ProjectWindowInterface *window,
                                                                     dspx::AudioClip *clip,
                                                                     const TempoExtractionPlan &plan);

}

#endif // DIFFSCOPE_SYNTH_TEMPOEXTRACTION_H
