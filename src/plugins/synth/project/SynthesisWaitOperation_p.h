// SPDX-FileCopyrightText: Team OpenVPI
// SPDX-License-Identifier: LGPL-3.0-or-later

#ifndef DIFFSCOPE_SYNTH_SYNTHESISWAITOPERATION_P_H
#define DIFFSCOPE_SYNTH_SYNTHESISWAITOPERATION_P_H

#include <synth/SynthesisWaitOperation.h>

#include <QList>
#include <QPointer>
#include <QSet>

#include <dspxmodelORM/Handle.h>

namespace Synth {

    class SynthesisWaitOperationPrivate {
        Q_DECLARE_PUBLIC(SynthesisWaitOperation)

    public:
        enum class TargetScope {
            Project,
            Clips,
            Pieces,
        };

        struct TrackedPiece {
            QPointer<SynthesisPiece> piece;
            dspx::Handle clipHandle{};
            double position{};
            double length{};
        };

        explicit SynthesisWaitOperationPrivate(SynthesisWaitOperation *q) : q_ptr(q) {}

        void scheduleEvaluate();
        void evaluate();
        void finish(bool completed, bool canceled, const QList<SynthesisPiece *> &pieces, const QList<SynthesisPiece *> &failed);

        SynthesisWaitOperation *q_ptr{};
        QPointer<Internal::SynthesisProjectAddOn> controller;
        TargetScope scope{TargetScope::Project};
        QList<dspx::Handle> targetClipHandles;
        QList<TrackedPiece> trackedPieces;
        SynthesisTaskType untilStage{SynthesisTaskType::Audio};
        QSet<dspx::Handle> startedClips;
        SynthesisWaitResult result;
        double progress{};
        bool evaluateScheduled{};
        bool finished{};
        bool canceled{};
    };

}

#endif // DIFFSCOPE_SYNTH_SYNTHESISWAITOPERATION_P_H
