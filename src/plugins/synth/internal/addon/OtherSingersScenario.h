// SPDX-FileCopyrightText: Team OpenVPI
// SPDX-License-Identifier: LGPL-3.0-or-later

#ifndef DIFFSCOPE_SYNTH_INTERNAL_OTHERSINGERSSCENARIO_H
#define DIFFSCOPE_SYNTH_INTERNAL_OTHERSINGERSSCENARIO_H

#include <QList>
#include <QObject>
#include <QPointer>
#include <QString>
#include <QVariant>

#include <dspxproject/SourcesSelection.h>
#include <synth/CrossSingerResynthesis.h>
#include <synth/ServiceTypes.h>
#include <synth/SynthesisModel.h>
#include <transactional/TransactionController.h>

class QQuickWindow;

namespace Core {
    class ProjectWindowInterface;
    class SourcesPickerModel;
}

namespace Synth {
    class CrossSingerResynthesisJob;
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
        struct Choice {
            Core::SourcesPickerModel *model{};
            DspxProject::SourcesSelection selection;
            SynthesisContext context;
            SynthesisPipeline pipeline;
        };

        CrossSingerResynthesisPlan buildPlan(const QVariantList &stages, const QVariantMap &mappings) const;
        QVariantMap buildPreviewMap(const QVariantList &stages, const QVariantMap &mappings) const;
        void invalidate();

        QPointer<SynthesisProjectAddOn> m_controller;
        Core::ProjectWindowInterface *m_window{};
        QList<SynthesisPiece *> m_pieces;
        QList<Choice> m_choices;
        CrossSingerResynthesisPlan m_activePlan;
        QPointer<CrossSingerResynthesisJob> m_job;
        QString m_status;
        double m_progress{};
        bool m_canceled{};
        bool m_invalidated{};
        bool m_running{};
    };

}

#endif // DIFFSCOPE_SYNTH_INTERNAL_OTHERSINGERSSCENARIO_H
