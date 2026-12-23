// SPDX-FileCopyrightText: Team OpenVPI
// SPDX-License-Identifier: LGPL-3.0-or-later

#ifndef DIFFSCOPE_SYNTH_CROSSSINGERRESYNTHESIS_P_H
#define DIFFSCOPE_SYNTH_CROSSSINGERRESYNTHESIS_P_H

#include <synth/CrossSingerResynthesis.h>

#include <array>
#include <memory>
#include <optional>

#include <QHash>
#include <QList>
#include <QMap>
#include <QPointer>
#include <QSet>

#include <dspxmodelORM/Handle.h>
#include <dspxproject/Document.h>
#include <transactional/TransactionController.h>

#include <synth/ServiceTypes.h>
#include <synth/SynthesisModel.h>

namespace Core {
    class ProjectWindowInterface;
}

namespace dspx {
    class Note;
    class SingingClip;
    class Sources;
}

namespace Synth {

    class SynthesisTask;

    namespace Internal {

        struct CrossSingerCompiledSource {
            DspxProject::SourcesSelection selection;
            SynthesisContext context;
            SynthesisPipeline pipeline;
        };

        struct CrossSingerCompiledBatch {
            int source{};
            QMap<QString, QString> parameters;
        };

        struct CrossSingerCompiledClipPlan {
            QPointer<dspx::SingingClip> clip;
            QList<QPointer<SynthesisPiece>> pieces;
            QList<CrossSingerCompiledSource> sources;
            std::array<int, 3> stages{{-1, -1, -1}};
            bool automaticDuration{};
            QList<CrossSingerCompiledBatch> batches;
            QSet<QString> editedParameters;
        };

        CrossSingerResynthesisPreview compileCrossSingerPlans(SynthesisProjectAddOn *controller,
                                                              const QList<SynthesisPiece *> &pieces,
                                                              const CrossSingerResynthesisPlan &plan,
                                                              QList<CrossSingerCompiledClipPlan> *compiledPlans = nullptr);

    }

    class CrossSingerResynthesisJobPrivate {
        Q_DECLARE_PUBLIC(CrossSingerResynthesisJob)

    public:
        struct Draft {
            DspxProject::Document document;
            dspx::Model &model = *document.model();
            Core::TransactionController::TransactionId transaction = document.transactionController()->beginTransaction();
            dspx::SingingClip *clip{};
            QHash<dspx::Note *, dspx::Note *> noteTargets;
            QMap<int, dspx::Sources *> sourceNodes;

            Draft();
            ~Draft();
        };

        struct Prediction {
            QPointer<SynthesisPiece> piece;
            QUuid pieceId;
            QPointer<dspx::SingingClip> clip;
            std::optional<SynthesisTaskType> resumeFrom;
            QString error;
            QJsonValue errorPayload{QJsonValue::Undefined};
            QString diagnosticFilePath;
            QMap<dspx::Note *, QString> pronunciations;
            QMap<dspx::Note *, QList<SynthesisPhoneme>> phonemes;
            QMap<QString, SynthesisParameter> editedParameters;
            QMap<QString, SynthesisParameter> originalParameters;
            bool canceled{};

            bool hasResults() const {
                return !pronunciations.isEmpty() || !phonemes.isEmpty()
                    || !editedParameters.isEmpty() || !originalParameters.isEmpty();
            }
        };

        enum class PieceStep {
            Pronunciation,
            Phoneme,
            Duration,
            ParameterBatch,
            Done,
        };

        explicit CrossSingerResynthesisJobPrivate(CrossSingerResynthesisJob *q) : q_ptr(q) {}
        ~CrossSingerResynthesisJobPrivate();

        void start();
        void invalidate();
        void cancel(bool discardPartialResults = false);
        void beginNextClip();
        void beginNextPiece();
        void advancePieceStep();
        void startTask(const SynthesisTaskRequest &request, std::function<void(bool ok, const SynthesisTaskResult &result, const QString &error, const QJsonValue &payload, const QString &diagnosticPath)> handler);
        void failCurrentPiece(const QString &message, const QJsonValue &payload = QJsonValue::Undefined, const QString &diagnosticPath = {});
        void finishPredictionPhase();
        void finishWithError(CrossSingerResynthesisPreview::ErrorCode code, const QString &message);
        bool commitResults(bool &changed);
        void updateStatus(SynthesisTaskType type);
        void updateOverallProgress(double stageProgress);
        dspx::Sources *selectDraftSource(int sourceIndex);

        CrossSingerResynthesisJob *q_ptr{};
        QPointer<Internal::SynthesisProjectAddOn> controller;
        QPointer<Core::ProjectWindowInterface> window;
        QList<QPointer<SynthesisPiece>> requestedPieces;
        CrossSingerResynthesisPlan plan;
        Core::TransactionController::ScopedReadLock readLock;
        QList<Internal::CrossSingerCompiledClipPlan> compiledPlans;
        std::unique_ptr<Draft> activeDraft;
        QList<Prediction> predictions;
        QPointer<SynthesisTask> activeTask;
        std::unique_ptr<QObject> taskConsumer;
        qsizetype clipIndex{};
        qsizetype pieceIndex{};
        qsizetype totalPieceCount{};
        qsizetype completedPieceCount{};
        PieceStep pieceStep{PieceStep::Pronunciation};
        qsizetype batchIndex{};
        qsizetype currentPieceStepIndex{};
        qsizetype currentPieceStepTotal{1};
        QMap<dspx::Note *, QList<SynthesisPhoneme>> pendingPhonemes;
        QString statusText;
        double progress{};
        CrossSingerResynthesisPreview::ErrorCode errorCode{CrossSingerResynthesisPreview::ErrorCode::None};
        QString errorMessage;
        CrossSingerResynthesisResult result;
        bool running{true};
        bool finished{};
        bool canceled{};
        bool discardOnCancel{};
        bool invalidated{};
    };

}

#endif // DIFFSCOPE_SYNTH_CROSSSINGERRESYNTHESIS_P_H
