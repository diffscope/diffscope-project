// SPDX-FileCopyrightText: Team OpenVPI
// SPDX-License-Identifier: LGPL-3.0-or-later

#ifndef DIFFSCOPE_SYNTH_SYNTHESISWAITOPERATION_H
#define DIFFSCOPE_SYNTH_SYNTHESISWAITOPERATION_H

#include <QList>
#include <QObject>
#include <QScopedPointer>

#include <synth/SynthesisModel.h>
#include <synth/synthglobal.h>

namespace dspx {
    class SingingClip;
}

namespace Synth {

    namespace Internal {
        class SynthesisProjectAddOn;
    }

    class ProjectSynthesisContext;
    class SynthesisPiece;
    class SynthesisWaitOperationPrivate;

    struct SYNTH_EXPORT SynthesisWaitRequest {
        QList<dspx::SingingClip *> clips;
        QList<SynthesisPiece *> pieces;
        SynthesisTaskType untilStage{SynthesisTaskType::Audio};
    };

    struct SYNTH_EXPORT SynthesisWaitResult {
        bool completed{};
        bool canceled{};
        QList<SynthesisPiece *> pieces;
        QList<SynthesisPiece *> failedPieces;
    };

    class SYNTH_EXPORT SynthesisWaitOperation : public QObject {
        Q_OBJECT
        Q_DECLARE_PRIVATE(SynthesisWaitOperation)
        Q_PROPERTY(bool finished READ isFinished NOTIFY finished)
        Q_PROPERTY(bool canceled READ isCanceled NOTIFY finished)
        Q_PROPERTY(double progress READ progress NOTIFY progressChanged)

    public:
        ~SynthesisWaitOperation() override;

        bool isFinished() const;
        bool isCanceled() const;
        double progress() const;
        SynthesisWaitResult result() const;

        Q_INVOKABLE void cancel();

    Q_SIGNALS:
        void progressChanged();
        void finished();

    private:
        friend class ProjectSynthesisContext;
        friend class Internal::SynthesisProjectAddOn;

        explicit SynthesisWaitOperation(Internal::SynthesisProjectAddOn *controller,
                                        const SynthesisWaitRequest &request,
                                        QObject *parent = nullptr);

        QScopedPointer<SynthesisWaitOperationPrivate> d_ptr;
    };

}

#endif // DIFFSCOPE_SYNTH_SYNTHESISWAITOPERATION_H
