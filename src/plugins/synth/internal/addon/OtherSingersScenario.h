// SPDX-FileCopyrightText: Team OpenVPI
// SPDX-License-Identifier: LGPL-3.0-or-later

#ifndef DIFFSCOPE_SYNTH_INTERNAL_OTHERSINGERSSCENARIO_H
#define DIFFSCOPE_SYNTH_INTERNAL_OTHERSINGERSSCENARIO_H

#include <array>
#include <optional>

#include <QList>
#include <QMap>
#include <QObject>
#include <QPointer>
#include <QSet>
#include <QString>
#include <QVariant>

#include <dspxproject/SourcesSelection.h>
#include <synth/SynthesisModel.h>
#include <synth/internal/SynthesisPipeline.h>
#include <transactional/TransactionController.h>

class QQuickWindow;

namespace Core {
    class ProjectWindowInterface;
    class SourcesPickerModel;
}

namespace dspx {
    class Note;
    class SingingClip;
}

namespace Synth {
    class SynthesisPiece;
}

namespace Synth::Internal {

    class SynthesisProjectAddOn;

    class OtherSingersScenario : public QObject {
        Q_OBJECT
        Q_PROPERTY(QString status READ status NOTIFY statusChanged)
        Q_PROPERTY(double progress READ progress NOTIFY statusChanged)

    public:
        OtherSingersScenario(SynthesisProjectAddOn *controller, Core::ProjectWindowInterface *window, const QList<SynthesisPiece *> &pieces);
        void exec(QQuickWindow *window, Core::TransactionController::ScopedReadLock &lock);

        QString status() const;
        double progress() const;
        Q_INVOKABLE QObject *singer(int index) const;
        Q_INVOKABLE int pick();
        Q_INVOKABLE QVariantMap preview(const QVariantList &stages, const QVariantMap &mappings);
        Q_INVOKABLE void start(const QVariantList &stages, const QVariantMap &mappings);
        Q_INVOKABLE void cancel();

    Q_SIGNALS:
        void configurationChanged();
        void statusChanged();
        void requested();
        void canceled();

    private:
        struct Source {
            Core::SourcesPickerModel *model{};
            DspxProject::SourcesSelection selection;
            SynthesisContext context;
            SynthesisPipeline pipeline;
        };

        struct Batch {
            int source{};
            QMap<QString, QString> parameters;
        };

        struct Plan {
            dspx::SingingClip *clip{};
            QList<SynthesisPiece *> pieces;
            QList<Source> sources;
            std::array<int, 3> stages{};
            bool automaticDuration{};
            QList<Batch> batches;
            QSet<QString> editedParameters;
        };

        struct Prediction {
            SynthesisPiece *piece{};
            std::optional<SynthesisTaskType> resumeFrom;
            QString error;
            QString diagnosticFilePath;
            QMap<dspx::Note *, QString> pronunciations;
            QMap<dspx::Note *, QList<SynthesisPhoneme>> phonemes;
            QMap<QString, SynthesisParameter> editedParameters;
            QMap<QString, SynthesisParameter> originalParameters;

            bool hasResults() const {
                return !pronunciations.isEmpty() || !phonemes.isEmpty() || !editedParameters.isEmpty() || !originalParameters.isEmpty();
            }
        };

        QVariantMap prepare(const QVariantList &stages, const QVariantMap &mappings, QList<Plan> &plans);
        void predict(const Plan &plan, QList<Prediction> &results);
        void invalidate();
        bool execute(const SynthesisTaskRequest &request, SynthesisTaskResult &result);
        bool commit(const QList<Prediction> &results, Core::TransactionController::ScopedReadLock &lock);

        QPointer<SynthesisProjectAddOn> m_controller;
        Core::ProjectWindowInterface *m_window{};
        QList<SynthesisPiece *> m_pieces;
        QList<Source> m_choices;
        QList<Plan> m_plans;
        QString m_status;
        QString m_error;
        QString m_diagnosticFilePath;
        double m_progress{};
        bool m_canceled{};
        bool m_invalidated{};
        bool m_running{};
    };

}

#endif // DIFFSCOPE_SYNTH_INTERNAL_OTHERSINGERSSCENARIO_H
