// SPDX-FileCopyrightText: Team OpenVPI
// SPDX-License-Identifier: LGPL-3.0-or-later

#include "OtherSingersScenario.h"

#include <algorithm>
#include <memory>
#include <ranges>
#include <utility>

#include <QEventLoop>
#include <QLocale>
#include <QMap>
#include <QQmlComponent>
#include <QQuickItem>
#include <QQuickWindow>
#include <QSet>

#include <CoreApi/runtimeinterface.h>
#include <SVSCraftQuick/MessageBox.h>

#include <coreplugin/ProjectWindowInterface.h>
#include <coreplugin/SourcesPicker.h>
#include <coreplugin/SourcesPickerModel.h>
#include <dspxproject/Document.h>
#include <dspxproject/SingerComparison.h>

#include <dspxmodelORM/Model.h>
#include <dspxmodelORM/SingingClip.h>
#include <synth/ProjectSynthesisContext.h>
#include <synth/SynthInterface.h>
#include <synth/SynthesisPiece.h>
#include <synth/internal/SynthesisProjectAddOn.h>
#include <synth/internal/SynthesisProjectInput.h>

namespace Synth::Internal {

    namespace {

        bool sameSource(const DspxProject::SourcesSelection &a, const DspxProject::SourcesSelection &b) {
            return a.architectureId == b.architectureId && std::ranges::equal(a.singers, b.singers, DspxProject::singerDefinitionEquals);
        }

        QString parameterName(const SynthesisPipeline &pipeline, const QString &id) {
            if (id == QStringLiteral("pitch"))
                return OtherSingersScenario::tr("Pitch");
            const auto name = pipeline.architecture.parameter(id).value(QStringLiteral("name")).toString();
            return name.isEmpty() ? OtherSingersScenario::tr("Unnamed parameter") : name;
        }

        struct DraftClip {
            DspxProject::Document document;
            Core::TransactionController::TransactionId transaction = document.transactionController()->beginTransaction();
            dspx::SingingClip *clip{};

            DraftClip() {
                clip = document.model()->createSingingClip();
            }

            ~DraftClip() {
                document.transactionController()->abortTransaction(transaction);
            }
        };

    }

    OtherSingersScenario::OtherSingersScenario(SynthesisProjectAddOn *controller, Core::ProjectWindowInterface *window, const QList<SynthesisPiece *> &pieces)
        : m_controller(controller), m_window(window), m_pieces(pieces) {
        auto *model = new Core::SourcesPickerModel(this);
        model->fromSources(pieces.first()->singingClip()->sources());
        m_choices.append(Choice{model, model->sourcesSelection(), {}, {}});
        connect(controller, &QObject::destroyed, this, &OtherSingersScenario::invalidate);
        for (auto *piece : pieces) {
            connect(piece, &QObject::destroyed, this, &OtherSingersScenario::invalidate);
            connect(piece, &SynthesisPiece::rangeChanged, this, &OtherSingersScenario::invalidate);
        }
    }

    QObject *OtherSingersScenario::singer(int index) const {
        return m_choices.at(index).model;
    }

    QString OtherSingersScenario::status() const {
        return m_status;
    }

    double OtherSingersScenario::progress() const {
        return m_progress;
    }

    int OtherSingersScenario::pick() {
        if (m_running || m_canceled || !m_controller)
            return -1;
        QVariantMap allowed;
        const auto managed = SynthInterface::instance()->managedSingerIds();
        for (auto it = managed.cbegin(); it != managed.cend(); ++it)
            allowed.insert(it.key(), it.value());
        const auto selection = Core::pickSources({}, qobject_cast<QQuickWindow *>(m_window->window()),
                                                {.allowEmpty = false, .allowedSingerIds = allowed});
        if (!selection || m_canceled)
            return -1;
        for (int i = 1; i < m_choices.size(); ++i) {
            if (sameSource(m_choices.at(i).selection, *selection))
                return i;
        }
        DraftClip draft;
        selection->applyTo(draft.clip);
        const auto context = SynthInterface::instance()->buildSynthesisContext(draft.clip);
        if (!context)
            return -1;
        auto *model = new Core::SourcesPickerModel(this);
        model->setSourcesSelection(*selection);
        const auto pipeline = SynthInterface::instance()->resolvePipeline(*context).value_or(SynthesisPipeline{});
        m_choices.append(Choice{model, *selection, *context, pipeline});
        return static_cast<int>(m_choices.size() - 1);
    }

    CrossSingerResynthesisPlan OtherSingersScenario::buildPlan(const QVariantList &stages, const QVariantMap &mappings) const {
        CrossSingerResynthesisPlan plan;
        const auto makeSource = [this](int index) -> CrossSingerSource {
            if (index <= 0 || index >= m_choices.size())
                return CrossSingerSource::currentClip();
            return CrossSingerSource::custom(m_choices.at(index).selection);
        };
        if (const int idx = stages.at(0).toInt(); idx >= 0)
            plan.pronunciation = makeSource(idx);
        if (const int idx = stages.at(1).toInt(); idx >= 0)
            plan.phoneme = makeSource(idx);
        if (const int idx = stages.at(2).toInt(); idx >= 0)
            plan.duration = makeSource(idx);
        if (stages.at(3).toInt() >= 0) {
            for (auto it = mappings.cbegin(); it != mappings.cend(); ++it) {
                const auto entry = it.value().toMap();
                if (!entry.value(QStringLiteral("checked")).toBool())
                    continue;
                const auto parts = it.key().split(u'\x1f');
                if (parts.size() != 3)
                    continue;
                CrossSingerParameterMapping mapping;
                mapping.architectureId = parts.at(0);
                mapping.groupId = parts.at(1);
                mapping.targetParameterId = parts.at(2);
                mapping.source = makeSource(entry.value(QStringLiteral("source")).toInt());
                mapping.sourceParameterId = entry.value(QStringLiteral("parameter"), mapping.targetParameterId).toString();
                plan.parameters.append(std::move(mapping));
            }
        }
        return plan;
    }

    QVariantMap OtherSingersScenario::buildPreviewMap(const QVariantList &stages, const QVariantMap &mappings) const {
        auto *context = ProjectSynthesisContext::of(m_window);
        if (!context)
            return {};
        const auto plan = buildPlan(stages, mappings);
        const auto preview = context->previewCrossSingerResynthesis(m_pieces, plan);

        QMap<QString, QVariantMap> rows;
        QStringList rowOrder;
        QMap<QString, QStringList> clipNames;
        QMap<QString, int> labelCounts;
        bool multiple = false;
        QSet<dspx::SingingClip *> seenClips;
        for (auto *piece : std::as_const(m_pieces)) {
            auto *clip = piece ? piece->singingClip() : nullptr;
            if (!clip || seenClips.contains(clip))
                continue;
            seenClips.insert(clip);
            Core::SourcesPickerModel model;
            model.fromSources(clip->sources());
            multiple |= !sameSource(model.sourcesSelection(), m_choices.first().selection);
            if (stages.at(3).toInt() < 0)
                continue;
            const auto clipContext = SynthInterface::instance()->buildSynthesisContext(clip);
            const auto pipeline = clipContext ? SynthInterface::instance()->resolvePipeline(*clipContext).value_or(SynthesisPipeline{}) : SynthesisPipeline{};
            if (!pipeline.isValid())
                continue;
            for (const auto &id : pipeline.supportedParameters()) {
                const bool indirect = pipeline.isParameterPredictable(id);
                const QString key = pipeline.architecture.id() + u'\x1f' + pipeline.group.id + u'\x1f' + id;
                const auto mapping = mappings.value(key).toMap();
                const bool checked = mapping.value(QStringLiteral("checked")).toBool();
                const int selected = mapping.value(QStringLiteral("source")).toInt();
                const auto &sourcePipeline = (selected > 0 && selected < m_choices.size())
                    ? m_choices.at(selected).pipeline
                    : pipeline;
                const auto input = mapping.value(QStringLiteral("parameter"), id).toString();
                const auto label = parameterName(pipeline, id);
                if (multiple)
                    clipNames[key].append(clip->name());
                if (rows.contains(key))
                    continue;
                ++labelCounts[label];
                QStringList ids;
                QStringList names;
                if (checked) {
                    for (const auto &param : sourcePipeline.supportedParameters()) {
                        ids.append(param);
                        names.append(sourcePipeline.isParameterPredictable(param)
                                         ? parameterName(sourcePipeline, param)
                                         : tr("%1 (cannot predict)").arg(parameterName(sourcePipeline, param)));
                    }
                }
                rowOrder.append(key);
                rows.insert(key, {
                    {QStringLiteral("key"), key},
                    {QStringLiteral("label"), label},
                    {QStringLiteral("indirect"), indirect},
                    {QStringLiteral("source"), selected},
                    {QStringLiteral("checked"), checked},
                    {QStringLiteral("ids"), ids},
                    {QStringLiteral("names"), names},
                    {QStringLiteral("input"), input},
                });
            }
        }

        QVariantList parameters;
        for (const auto &key : std::as_const(rowOrder)) {
            auto row = rows.value(key);
            if (multiple && labelCounts.value(row.value(QStringLiteral("label")).toString()) > 1)
                row.insert(QStringLiteral("clips"), QLocale().createSeparatedList(clipNames.value(key)));
            parameters.append(row);
        }

        const QString errorText = preview.errorCode == CrossSingerResynthesisPreview::ErrorCode::NoRunnableStages
            ? QString{}
            : preview.error;
        return {
            {QStringLiteral("rows"), parameters},
            {QStringLiteral("warnings"), preview.warnings.join(u'\n')},
            {QStringLiteral("error"), errorText},
            {QStringLiteral("multiple"), multiple},
            {QStringLiteral("ready"), preview.ready},
        };
    }

    QVariantMap OtherSingersScenario::preview(const QVariantList &stages, const QVariantMap &mappings) {
        if (m_running || m_canceled || stages.size() != 4)
            return {};
        return buildPreviewMap(stages, mappings);
    }

    void OtherSingersScenario::start(const QVariantList &stages, const QVariantMap &mappings) {
        if (m_running || m_canceled || stages.size() != 4)
            return;
        const auto plan = buildPlan(stages, mappings);
        auto *context = ProjectSynthesisContext::of(m_window);
        if (!context || !context->previewCrossSingerResynthesis(m_pieces, plan).ready) {
            Q_EMIT configurationChanged();
            return;
        }
        m_activePlan = plan;
        m_running = true;
        Q_EMIT requested();
    }

    void OtherSingersScenario::cancel() {
        if (m_canceled)
            return;
        m_canceled = true;
        if (m_job)
            m_job->cancel();
        Q_EMIT canceled();
    }

    void OtherSingersScenario::invalidate() {
        m_invalidated = true;
        cancel();
    }

    void OtherSingersScenario::exec(QQuickWindow *window, Core::TransactionController::ScopedReadLock &lock) {
        QQmlComponent component(Core::RuntimeInterface::qmlEngine(), "DiffScope.Synth", "OtherSingersDialog");
        if (component.isError()) {
            qFatal() << component.errorString();
        }
        QObject *object = component.createWithInitialProperties({
            {"parent", QVariant::fromValue(window->contentItem())},
            {"scenario", QVariant::fromValue(static_cast<QObject *>(this))},
        });
        if (!object) {
            qFatal() << component.errorString();
        }
        std::unique_ptr<QObject> owner(object);
        QEventLoop loop;
        connect(this, &OtherSingersScenario::requested, &loop, &QEventLoop::quit);
        connect(this, &OtherSingersScenario::canceled, &loop, &QEventLoop::quit);
        connect(window, &QObject::destroyed, this, &OtherSingersScenario::invalidate);
        QMetaObject::invokeMethod(object, "open");
        if (!m_running && !m_canceled)
            loop.exec();
        if (!m_running || !lock || m_invalidated)
            return;

        auto *context = ProjectSynthesisContext::of(m_window);
        if (!context)
            return;

        // Release the dialog's read lock immediately before transferring lock ownership to the job.
        lock.release();
        m_job = context->startCrossSingerResynthesis(m_pieces, m_activePlan, this);
        QEventLoop jobLoop;
        connect(m_job, &CrossSingerResynthesisJob::statusChanged, this, [this] {
            if (!m_job)
                return;
            m_status = m_job->statusText();
            m_progress = m_job->progress();
            Q_EMIT statusChanged();
        });
        connect(m_job, &CrossSingerResynthesisJob::finished, &jobLoop, &QEventLoop::quit);
        if (!m_job->isFinished())
            jobLoop.exec();

        const auto errorCode = m_job->errorCode();
        const auto jobResult = m_job->result();
        m_job->deleteLater();
        m_job = nullptr;

        if (errorCode != CrossSingerResynthesisPreview::ErrorCode::None) {
            if (errorCode == CrossSingerResynthesisPreview::ErrorCode::TransactionConflict && m_controller && !m_controller->m_closing && !m_invalidated)
                m_window->sendOperationConflictNotification();
            return;
        }

        QString firstError;
        bool anyApplied = false;
        for (const auto &pieceResult : jobResult.pieces) {
            anyApplied |= pieceResult.appliedResults;
            if (firstError.isEmpty() && !pieceResult.errorMessage.isEmpty())
                firstError = pieceResult.errorMessage;
        }
        QStringList warnings;
        if (jobResult.failedPieceCount > 0)
            warnings.append(tr("Synthesis failed for %Ln piece(s).", nullptr, jobResult.failedPieceCount));
        if (jobResult.canceledPieceCount > 0)
            warnings.append(tr("Synthesis was canceled for %Ln piece(s).", nullptr, jobResult.canceledPieceCount));
        if (warnings.isEmpty())
            return;
        if (anyApplied)
            warnings.append(tr("Completed results have been kept."));
        if (!firstError.isEmpty())
            warnings.append(firstError);
        owner.reset();
        SVS::MessageBox::warning(Core::RuntimeInterface::qmlEngine(), window, tr("Resynthesize with Other Singers"), warnings.join(u'\n'));
    }

}

#include "moc_OtherSingersScenario.cpp"
