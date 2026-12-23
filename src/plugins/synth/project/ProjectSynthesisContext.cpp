// SPDX-FileCopyrightText: Team OpenVPI
// SPDX-License-Identifier: LGPL-3.0-or-later

#include "ProjectSynthesisContext.h"
#include "ProjectSynthesisContext_p.h"

#include <coreplugin/ProjectWindowInterface.h>

#include <synth/SynthesisPiece.h>
#include <synth/internal/SynthesisProjectAddOn.h>
#include <synth/private/CrossSingerResynthesis_p.h>

namespace Synth {

    ProjectSynthesisContext::ProjectSynthesisContext(Core::ProjectWindowInterface *windowHandle, QObject *parent)
        : QObject(parent), d_ptr(new ProjectSynthesisContextPrivate(this)) {
        Q_D(ProjectSynthesisContext);
        d->windowHandle = windowHandle;
    }

    ProjectSynthesisContext::~ProjectSynthesisContext() = default;

    ProjectSynthesisContext *ProjectSynthesisContext::of(Core::ProjectWindowInterface *windowHandle) {
        return windowHandle ? windowHandle->getFirstObject<ProjectSynthesisContext>() : nullptr;
    }

    Core::ProjectWindowInterface *ProjectSynthesisContext::windowHandle() const {
        Q_D(const ProjectSynthesisContext);
        return d->windowHandle;
    }

    QList<SynthesisPiece *> ProjectSynthesisContext::pieces() const {
        Q_D(const ProjectSynthesisContext);
        return d->controller ? d->controller->pieces() : QList<SynthesisPiece *>{};
    }

    QList<SynthesisPiece *> ProjectSynthesisContext::piecesForClip(dspx::SingingClip *clip) const {
        Q_D(const ProjectSynthesisContext);
        return d->controller ? d->controller->piecesForClip(clip) : QList<SynthesisPiece *>{};
    }

    QList<SynthesisPiece *> ProjectSynthesisContext::piecesInRange(dspx::SingingClip *clip, double position, double length) const {
        Q_D(const ProjectSynthesisContext);
        return d->controller ? d->controller->piecesInRange(clip, position, length)
                             : QList<SynthesisPiece *>{};
    }

    SynthesisPiece *ProjectSynthesisContext::pieceById(const QUuid &id) const {
        if (id.isNull())
            return nullptr;
        for (auto *piece : pieces()) {
            if (piece && piece->id() == id)
                return piece;
        }
        return nullptr;
    }

    int ProjectSynthesisContext::synthesizingPieceCount() const {
        Q_D(const ProjectSynthesisContext);
        return d->controller ? d->controller->synthesizingPieceCount() : 0;
    }

    int ProjectSynthesisContext::queuedPieceCount() const {
        Q_D(const ProjectSynthesisContext);
        return d->controller ? d->controller->queuedPieceCount() : 0;
    }

    void ProjectSynthesisContext::synchronizeDocument() {
        Q_D(ProjectSynthesisContext);
        if (d->controller) {
            d->controller->processPendingWork();
            d->controller->synchronizeDocument();
        }
    }

    SynthesisWaitOperation *ProjectSynthesisContext::waitForSynthesis(const SynthesisWaitRequest &request, QObject *parent) {
        Q_D(ProjectSynthesisContext);
        return new SynthesisWaitOperation(d->controller, request, parent);
    }

    CrossSingerResynthesisPreview ProjectSynthesisContext::previewCrossSingerResynthesis(const QList<SynthesisPiece *> &pieces,
                                                                                         const CrossSingerResynthesisPlan &plan) const {
        Q_D(const ProjectSynthesisContext);
        return Internal::compileCrossSingerPlans(d->controller, pieces, plan);
    }

    CrossSingerResynthesisJob *ProjectSynthesisContext::startCrossSingerResynthesis(const QList<SynthesisPiece *> &pieces,
                                                                                    const CrossSingerResynthesisPlan &plan,
                                                                                    QObject *parent) {
        Q_D(ProjectSynthesisContext);
        return new CrossSingerResynthesisJob(d->controller, pieces, plan, parent);
    }

    void ProjectSynthesisContext::resynthesizeProject(SynthesisTaskType fromType, bool readCache, bool writeCache) {
        Q_D(ProjectSynthesisContext);
        if (d->controller)
            d->controller->resynthesizeProject(fromType, {readCache, writeCache, 0});
    }

    void ProjectSynthesisContext::resynthesizeClip(dspx::SingingClip *clip, SynthesisTaskType fromType, bool readCache, bool writeCache) {
        Q_D(ProjectSynthesisContext);
        if (d->controller)
            d->controller->resynthesizeClip(clip, fromType, {readCache, writeCache, 0});
    }

    void ProjectSynthesisContext::resynthesizePiece(SynthesisPiece *piece, SynthesisTaskType fromType, bool readCache, bool writeCache) {
        Q_D(ProjectSynthesisContext);
        if (d->controller)
            d->controller->resynthesizePiece(piece, fromType, {readCache, writeCache, 0});
    }

    void ProjectSynthesisContext::resynthesizeWithOtherSingers(SynthesisPiece *piece) {
        Q_D(ProjectSynthesisContext);
        if (d->controller && piece)
            d->controller->resynthesizeWithOtherSingers(piece);
    }

    bool ProjectSynthesisContext::cancelPiece(SynthesisPiece *piece) {
        Q_D(ProjectSynthesisContext);
        return d->controller && d->controller->cancelPiece(piece);
    }

    bool ProjectSynthesisContext::cancelClip(dspx::SingingClip *clip) {
        Q_D(ProjectSynthesisContext);
        if (!d->controller || !clip)
            return false;
        bool canceled = false;
        for (auto *piece : piecesForClip(clip)) {
            canceled = d->controller->cancelPiece(piece) || canceled;
        }
        return canceled;
    }

    bool ProjectSynthesisContext::cancelPieceTask(SynthesisPiece *piece) {
        Q_D(ProjectSynthesisContext);
        return d->controller && d->controller->cancelPieceTask(piece);
    }

    void ProjectSynthesisContext::cancelAll() {
        Q_D(ProjectSynthesisContext);
        if (d->controller)
            d->controller->cancelAll();
    }

}

#include "moc_ProjectSynthesisContext.cpp"
