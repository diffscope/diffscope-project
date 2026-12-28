// SPDX-FileCopyrightText: Team OpenVPI
// SPDX-License-Identifier: LGPL-3.0-or-later

#include "TrackViewModelContextData_p.h"

#include <QLoggingCategory>
#include <QQuickItem>
#include <QState>
#include <QStateMachine>
#include <QtGlobal>

#include <SVSCraftCore/Decibels.h>

#include <ScopicFlowCore/ListViewModel.h>
#include <ScopicFlowCore/TrackListInteractionController.h>
#include <ScopicFlowCore/TrackViewModel.h>

#include <dspxmodelORM/Model.h>
#include <dspxmodelSelectionModel/SelectionModel.h>
#include <dspxmodelORM/Track.h>
#include <dspxmodelORM/TrackList.h>
#include <dspxmodelSelectionModel/TrackSelectionModel.h>
#include <dspxmodelORM/ClipSequence.h>
#include <dspxmodelORM/Clip.h>

#include <coreplugin/CoreInterface.h>
#include <dspxproject/DocumentEditHints.h>
#include <dspxproject/Document.h>
#include <dspxproject/PickTrackColorScenario.h>
#include <dspxproject/ProjectDocumentContext.h>
#include <coreplugin/ProjectWindowInterface.h>
#include <coreplugin/TrackColorSchema.h>

#include <visualeditor/private/TrackSelectionController_p.h>

namespace VisualEditor {

    Q_STATIC_LOGGING_CATEGORY(lcTrackViewModelContextData, "diffscope.visualeditor.trackviewmodelcontextdata")

    static inline double toDecibel(double gain) {
        return SVS::Decibels::gainToDecibels(gain);
    }

    static inline double toLinear(double decibel) {
        return SVS::Decibels::decibelsToGain(decibel);
    }

    static inline double getClampedHeight(dspx::Track *track) {
        return qMax(40.0, track->height());
    }

    void TrackViewModelContextData::initStateMachine() {
        stateMachine = new QStateMachine(QState::ExclusiveStates, this);

        idleState = new QState;
        rubberBandDraggingState = new QState;

        movePendingState = new QState;
        moveProcessingState = new QState;
        moveCommittingState = new QState;
        moveAbortingState = new QState;

        mutePendingState = new QState;
        muteProgressingState = new QState;
        muteCommittingState = new QState;
        muteAbortingState = new QState;

        soloPendingState = new QState;
        soloProgressingState = new QState;
        soloCommittingState = new QState;
        soloAbortingState = new QState;

        namePendingState = new QState;
        nameProgressingState = new QState;
        nameCommittingState = new QState;
        nameAbortingState = new QState;

        gainPendingState = new QState;
        gainProgressingState = new QState;
        gainCommittingState = new QState;
        gainAbortingState = new QState;

        panPendingState = new QState;
        panProgressingState = new QState;
        panCommittingState = new QState;
        panAbortingState = new QState;

        heightPendingState = new QState;
        heightEditingState = new QState;
        heightFinishingState = new QState;

        stateMachine->addState(idleState);
        stateMachine->addState(rubberBandDraggingState);

        stateMachine->addState(movePendingState);
        stateMachine->addState(moveProcessingState);
        stateMachine->addState(moveCommittingState);
        stateMachine->addState(moveAbortingState);

        stateMachine->addState(mutePendingState);
        stateMachine->addState(muteProgressingState);
        stateMachine->addState(muteCommittingState);
        stateMachine->addState(muteAbortingState);

        stateMachine->addState(soloPendingState);
        stateMachine->addState(soloProgressingState);
        stateMachine->addState(soloCommittingState);
        stateMachine->addState(soloAbortingState);

        stateMachine->addState(namePendingState);
        stateMachine->addState(nameProgressingState);
        stateMachine->addState(nameCommittingState);
        stateMachine->addState(nameAbortingState);

        stateMachine->addState(gainPendingState);
        stateMachine->addState(gainProgressingState);
        stateMachine->addState(gainCommittingState);
        stateMachine->addState(gainAbortingState);

        stateMachine->addState(panPendingState);
        stateMachine->addState(panProgressingState);
        stateMachine->addState(panCommittingState);
        stateMachine->addState(panAbortingState);

        stateMachine->addState(heightPendingState);
        stateMachine->addState(heightEditingState);
        stateMachine->addState(heightFinishingState);

        stateMachine->setInitialState(idleState);
        stateMachine->start();

        idleState->addTransition(this, &TrackViewModelContextData::rubberBandDragWillStart, rubberBandDraggingState);
        rubberBandDraggingState->addTransition(this, &TrackViewModelContextData::rubberBandDragWillFinish, idleState);

        idleState->addTransition(this, &TrackViewModelContextData::moveTransactionWillStart, movePendingState);
        movePendingState->addTransition(this, &TrackViewModelContextData::moveTransactionStarted, moveProcessingState);
        movePendingState->addTransition(this, &TrackViewModelContextData::moveTransactionNotStarted, idleState);
        moveProcessingState->addTransition(this, &TrackViewModelContextData::moveTransactionWillCommit, moveCommittingState);
        moveProcessingState->addTransition(this, &TrackViewModelContextData::moveTransactionWillAbort, moveAbortingState);
        moveCommittingState->addTransition(idleState);
        moveAbortingState->addTransition(idleState);

        idleState->addTransition(this, &TrackViewModelContextData::muteTransactionWillStart, mutePendingState);
        mutePendingState->addTransition(this, &TrackViewModelContextData::muteTransactionStarted, muteProgressingState);
        mutePendingState->addTransition(this, &TrackViewModelContextData::muteTransactionNotStarted, idleState);
        muteProgressingState->addTransition(this, &TrackViewModelContextData::muteTransactionWillCommit, muteCommittingState);
        muteProgressingState->addTransition(this, &TrackViewModelContextData::muteTransactionWillAbort, muteAbortingState);
        muteCommittingState->addTransition(idleState);
        muteAbortingState->addTransition(idleState);

        idleState->addTransition(this, &TrackViewModelContextData::soloTransactionWillStart, soloPendingState);
        soloPendingState->addTransition(this, &TrackViewModelContextData::soloTransactionStarted, soloProgressingState);
        soloPendingState->addTransition(this, &TrackViewModelContextData::soloTransactionNotStarted, idleState);
        soloProgressingState->addTransition(this, &TrackViewModelContextData::soloTransactionWillCommit, soloCommittingState);
        soloProgressingState->addTransition(this, &TrackViewModelContextData::soloTransactionWillAbort, soloAbortingState);
        soloCommittingState->addTransition(idleState);
        soloAbortingState->addTransition(idleState);

        idleState->addTransition(this, &TrackViewModelContextData::nameTransactionWillStart, namePendingState);
        namePendingState->addTransition(this, &TrackViewModelContextData::nameTransactionStarted, nameProgressingState);
        namePendingState->addTransition(this, &TrackViewModelContextData::nameTransactionNotStarted, idleState);
        nameProgressingState->addTransition(this, &TrackViewModelContextData::nameTransactionWillCommit, nameCommittingState);
        nameProgressingState->addTransition(this, &TrackViewModelContextData::nameTransactionWillAbort, nameAbortingState);
        nameCommittingState->addTransition(idleState);
        nameAbortingState->addTransition(idleState);

        idleState->addTransition(this, &TrackViewModelContextData::gainTransactionWillStart, gainPendingState);
        gainPendingState->addTransition(this, &TrackViewModelContextData::gainTransactionStarted, gainProgressingState);
        gainPendingState->addTransition(this, &TrackViewModelContextData::gainTransactionNotStarted, idleState);
        gainProgressingState->addTransition(this, &TrackViewModelContextData::gainTransactionWillCommit, gainCommittingState);
        gainProgressingState->addTransition(this, &TrackViewModelContextData::gainTransactionWillAbort, gainAbortingState);
        gainCommittingState->addTransition(idleState);
        gainAbortingState->addTransition(idleState);

        idleState->addTransition(this, &TrackViewModelContextData::panTransactionWillStart, panPendingState);
        panPendingState->addTransition(this, &TrackViewModelContextData::panTransactionStarted, panProgressingState);
        panPendingState->addTransition(this, &TrackViewModelContextData::panTransactionNotStarted, idleState);
        panProgressingState->addTransition(this, &TrackViewModelContextData::panTransactionWillCommit, panCommittingState);
        panProgressingState->addTransition(this, &TrackViewModelContextData::panTransactionWillAbort, panAbortingState);
        panCommittingState->addTransition(idleState);
        panAbortingState->addTransition(idleState);

        idleState->addTransition(this, &TrackViewModelContextData::heightTransactionWillStart, heightPendingState);
        heightPendingState->addTransition(this, &TrackViewModelContextData::heightTransactionStarted, heightEditingState);
        heightPendingState->addTransition(this, &TrackViewModelContextData::heightTransactionNotStarted, idleState);
        heightEditingState->addTransition(this, &TrackViewModelContextData::heightTransactionWillFinish, heightFinishingState);
        heightFinishingState->addTransition(idleState);

        auto logEntered = [](const char *name) { qCInfo(lcTrackViewModelContextData) << name << "entered"; };
        auto logExited = [](const char *name) { qCInfo(lcTrackViewModelContextData) << name << "exited"; };

        connect(idleState, &QState::entered, this, [=] {
            logEntered("Idle state");
        });
        connect(idleState, &QState::exited, this, [=] {
            logExited("Idle state");
        });
        connect(rubberBandDraggingState, &QState::entered, this, [=] {
            logEntered("Rubber band dragging state");
        });
        connect(rubberBandDraggingState, &QState::exited, this, [=] {
            logExited("Rubber band dragging state");
        });

        connect(movePendingState, &QState::entered, this, [=, this] {
            logEntered("Move pending state");
            onMovePendingStateEntered();
        });
        connect(movePendingState, &QState::exited, this, [=] {
            logExited("Move pending state");
        });
        connect(moveProcessingState, &QState::entered, this, [=] {
            logEntered("Move processing state");
        });
        connect(moveProcessingState, &QState::exited, this, [=] {
            logExited("Move processing state");
        });
        connect(moveCommittingState, &QState::entered, this, [=, this] {
            logEntered("Move committing state");
            onMoveCommittingStateEntered();
        });
        connect(moveCommittingState, &QState::exited, this, [=] {
            logExited("Move committing state");
        });
        connect(moveAbortingState, &QState::entered, this, [=, this] {
            logEntered("Move aborting state");
            onMoveAbortingStateEntered();
        });
        connect(moveAbortingState, &QState::exited, this, [=] {
            logExited("Move aborting state");
        });

        connect(mutePendingState, &QState::entered, this, [=, this] {
            logEntered("Mute pending state");
            onMutePendingStateEntered();
        });
        connect(mutePendingState, &QState::exited, this, [=] {
            logExited("Mute pending state");
        });
        connect(muteProgressingState, &QState::entered, this, [=] {
            logEntered("Mute progressing state");
        });
        connect(muteProgressingState, &QState::exited, this, [=] {
            logExited("Mute progressing state");
        });
        connect(muteCommittingState, &QState::entered, this, [=, this] {
            logEntered("Mute committing state");
            onMuteCommittingStateEntered();
        });
        connect(muteCommittingState, &QState::exited, this, [=] {
            logExited("Mute committing state");
        });
        connect(muteAbortingState, &QState::entered, this, [=, this] {
            logEntered("Mute aborting state");
            onMuteAbortingStateEntered();
        });
        connect(muteAbortingState, &QState::exited, this, [=] {
            logExited("Mute aborting state");
        });

        connect(soloPendingState, &QState::entered, this, [=, this] {
            logEntered("Solo pending state");
            onSoloPendingStateEntered();
        });
        connect(soloPendingState, &QState::exited, this, [=] {
            logExited("Solo pending state");
        });
        connect(soloProgressingState, &QState::entered, this, [=] {
            logEntered("Solo progressing state");
        });
        connect(soloProgressingState, &QState::exited, this, [=] {
            logExited("Solo progressing state");
        });
        connect(soloCommittingState, &QState::entered, this, [=, this] {
            logEntered("Solo committing state");
            onSoloCommittingStateEntered();
        });
        connect(soloCommittingState, &QState::exited, this, [=] {
            logExited("Solo committing state");
        });
        connect(soloAbortingState, &QState::entered, this, [=, this] {
            logEntered("Solo aborting state");
            onSoloAbortingStateEntered();
        });
        connect(soloAbortingState, &QState::exited, this, [=] {
            logExited("Solo aborting state");
        });

        connect(namePendingState, &QState::entered, this, [=, this] {
            logEntered("Name pending state");
            onNamePendingStateEntered();
        });
        connect(namePendingState, &QState::exited, this, [=] {
            logExited("Name pending state");
        });
        connect(nameProgressingState, &QState::entered, this, [=] {
            logEntered("Name progressing state");
        });
        connect(nameProgressingState, &QState::exited, this, [=] {
            logExited("Name progressing state");
        });
        connect(nameCommittingState, &QState::entered, this, [=, this] {
            logEntered("Name committing state");
            onNameCommittingStateEntered();
        });
        connect(nameCommittingState, &QState::exited, this, [=] {
            logExited("Name committing state");
        });
        connect(nameAbortingState, &QState::entered, this, [=, this] {
            logEntered("Name aborting state");
            onNameAbortingStateEntered();
        });
        connect(nameAbortingState, &QState::exited, this, [=] {
            logExited("Name aborting state");
        });

        connect(gainPendingState, &QState::entered, this, [=, this] {
            logEntered("Gain pending state");
            onGainPendingStateEntered();
        });
        connect(gainPendingState, &QState::exited, this, [=] {
            logExited("Gain pending state");
        });
        connect(gainProgressingState, &QState::entered, this, [=] {
            logEntered("Gain progressing state");
        });
        connect(gainProgressingState, &QState::exited, this, [=] {
            logExited("Gain progressing state");
        });
        connect(gainCommittingState, &QState::entered, this, [=, this] {
            logEntered("Gain committing state");
            onGainCommittingStateEntered();
        });
        connect(gainCommittingState, &QState::exited, this, [=] {
            logExited("Gain committing state");
        });
        connect(gainAbortingState, &QState::entered, this, [=, this] {
            logEntered("Gain aborting state");
            onGainAbortingStateEntered();
        });
        connect(gainAbortingState, &QState::exited, this, [=] {
            logExited("Gain aborting state");
        });

        connect(panPendingState, &QState::entered, this, [=, this] {
            logEntered("Pan pending state");
            onPanPendingStateEntered();
        });
        connect(panPendingState, &QState::exited, this, [=] {
            logExited("Pan pending state");
        });
        connect(panProgressingState, &QState::entered, this, [=] {
            logEntered("Pan progressing state");
        });
        connect(panProgressingState, &QState::exited, this, [=] {
            logExited("Pan progressing state");
        });
        connect(panCommittingState, &QState::entered, this, [=, this] {
            logEntered("Pan committing state");
            onPanCommittingStateEntered();
        });
        connect(panCommittingState, &QState::exited, this, [=] {
            logExited("Pan committing state");
        });
        connect(panAbortingState, &QState::entered, this, [=, this] {
            logEntered("Pan aborting state");
            onPanAbortingStateEntered();
        });
        connect(panAbortingState, &QState::exited, this, [=] {
            logExited("Pan aborting state");
        });

        connect(heightPendingState, &QState::entered, this, [=, this] {
            logEntered("Height pending state");
            onHeightPendingStateEntered();
        });
        connect(heightPendingState, &QState::exited, this, [=] {
            logExited("Height pending state");
        });
        connect(heightEditingState, &QState::entered, this, [=] {
            logEntered("Height editing state");
        });
        connect(heightEditingState, &QState::exited, this, [=] {
            logExited("Height editing state");
        });
        connect(heightFinishingState, &QState::entered, this, [=, this] {
            logEntered("Height finishing state");
            onHeightFinishingStateEntered();
        });
        connect(heightFinishingState, &QState::exited, this, [=] {
            logExited("Height finishing state");
        });
    }

    void TrackViewModelContextData::init() {
        Q_Q(ProjectViewModelContext);
        document = q->windowHandle()->projectDocumentContext()->document();
        trackList = document->model()->tracks();
        trackSelectionModel = document->selectionModel()->trackSelectionModel();

        trackColorSchema = Core::CoreInterface::trackColorSchema();
        connect(trackColorSchema, &Core::TrackColorSchema::schemaChanged, this, [=, this] {
            updateAllTrackColors();
        });

        trackListViewModel = new sflow::ListViewModel(q);
        trackSelectionController = new TrackSelectionController(q);

        initStateMachine();
    }

    void TrackViewModelContextData::bindTrackListViewModel() {
        connect(trackList, &dspx::TrackList::itemInserted, trackListViewModel, [=, this](int index, dspx::Track *item) {
            bindTrackDocumentItem(index, item);
        });
        connect(trackList, &dspx::TrackList::itemRemoved, trackListViewModel, [=, this](int index, dspx::Track *item) {
            unbindTrackDocumentItem(index, item);
        });
        connect(trackList, &dspx::TrackList::rotated, this, [=, this](int leftIndex, int middleIndex, int rightIndex) {
            if (stateMachine->configuration().contains(moveProcessingState)) {
                return;
            }
            trackListViewModel->rotate(leftIndex, middleIndex, rightIndex);
        });

        connect(trackListViewModel, &sflow::ListViewModel::rotated, this, [=, this](int leftIndex, int middleIndex, int rightIndex) {
            if (!stateMachine->configuration().contains(moveProcessingState)) {
                return;
            }
            moveChanged = true;
            trackList->rotate(leftIndex, middleIndex, rightIndex);
        });

        const auto &items = trackList->items();
        for (int i = 0; i < items.size(); ++i) {
            bindTrackDocumentItem(i, items.at(i));
        }

        connect(trackSelectionModel, &dspx::TrackSelectionModel::itemSelected, this, [=, this](dspx::Track *item, bool selected) {
            auto viewItem = trackViewItemMap.value(item);
            Q_ASSERT(viewItem);
            viewItem->setSelected(selected);
        });

        for (auto *selectedItem : trackSelectionModel->selectedItems()) {
            auto viewItem = trackViewItemMap.value(selectedItem);
            if (!viewItem) {
                continue;
            }
            viewItem->setSelected(true);
        }
    }

    void TrackViewModelContextData::bindTrackDocumentItem(int index, dspx::Track *item) {
        if (trackViewItemMap.contains(item)) {
            return;
        }

        auto viewItem = new sflow::TrackViewModel(trackListViewModel);
        trackViewItemMap.insert(item, viewItem);
        trackDocumentItemMap.insert(viewItem, item);

        connect(item, &dspx::Track::colorIdChanged, viewItem, [=, this](int colorId) {
            applyTrackColors(viewItem, colorId);
        });
        connect(item, &dspx::Track::nameChanged, viewItem, [=] {
            if (viewItem->name() == item->name()) {
                return;
            }
            viewItem->setName(item->name());
        });
        connect(item, &dspx::Track::heightChanged, viewItem, [=] {
            if (viewItem->rowHeight() == getClampedHeight(item)) {
                return;
            }
            viewItem->setRowHeight(getClampedHeight(item));
        });
        connect(item, &dspx::Track::muteChanged, viewItem, [=](bool mute) {
            if (viewItem->isMute() == mute) {
                return;
            }
            viewItem->setMute(mute);
        });
        connect(item, &dspx::Track::soloChanged, viewItem, [=](bool solo) {
            if (viewItem->isSolo() == solo) {
                return;
            }
            viewItem->setSolo(solo);
        });
        connect(item, &dspx::Track::gainChanged, viewItem, [=](double gain) {
            const double db = toDecibel(gain);
            if (viewItem->gain() == db) {
                return;
            }
            viewItem->setGain(db);
        });
        connect(item, &dspx::Track::panChanged, viewItem, [=](double pan) {
            if (viewItem->pan() == pan) {
                return;
            }
            viewItem->setPan(pan);
        });

        connect(viewItem, &sflow::TrackViewModel::nameChanged, item, [=, this] {
            if (!stateMachine->configuration().contains(nameProgressingState)) {
                viewItem->setName(item->name());
                return;
            }
        });
        connect(viewItem, &sflow::TrackViewModel::muteChanged, item, [=, this] {
            if (viewItem->isMute() == item->mute()) {
                return;
            }
            if (!stateMachine->configuration().contains(muteProgressingState)) {
                viewItem->setMute(item->mute());
                return;
            }
            if (!toggledTracks.remove(item)) {
                toggledTracks.insert(item);
            }
            item->setMute(viewItem->isMute());
        });
        connect(viewItem, &sflow::TrackViewModel::soloChanged, item, [=, this] {
            if (viewItem->isSolo() == item->solo()) {
                return;
            }
            if (!stateMachine->configuration().contains(soloProgressingState)) {
                viewItem->setSolo(item->solo());
                return;
            }
            if (!toggledTracks.remove(item)) {
                toggledTracks.insert(item);
            }
            item->setSolo(viewItem->isSolo());
        });
        connect(viewItem, &sflow::TrackViewModel::gainChanged, item, [=, this] {
            if (!stateMachine->configuration().contains(gainProgressingState)) {
                viewItem->setGain(toDecibel(item->gain()));
                return;
            }
            item->setGain(toLinear(viewItem->gain()));
            gainChanged = true;
        });
        connect(viewItem, &sflow::TrackViewModel::panChanged, item, [=, this] {
            if (!stateMachine->configuration().contains(panProgressingState)) {
                viewItem->setPan(item->pan());
                return;
            }
            item->setPan(viewItem->pan());
            panChanged = true;
        });
        connect(viewItem, &sflow::TrackViewModel::rowHeightChanged, item, [=, this] {
            if (!stateMachine->configuration().contains(heightEditingState)) {
                viewItem->setRowHeight(getClampedHeight(item));
                return;
            }
        });

        viewItem->setName(item->name());
        viewItem->setRowHeight(getClampedHeight(item));
        viewItem->setMute(item->mute());
        viewItem->setSolo(item->solo());
        viewItem->setGain(toDecibel(item->gain()));
        viewItem->setPan(item->pan());
        applyTrackColors(viewItem, item->colorId());

        trackListViewModel->insertItem(index, viewItem);
    }

    void TrackViewModelContextData::unbindTrackDocumentItem(int index, dspx::Track *item) {
        Q_UNUSED(index)
        if (!trackViewItemMap.contains(item)) {
            return;
        }
        auto viewItem = trackViewItemMap.take(item);
        trackDocumentItemMap.remove(viewItem);

        disconnect(item, nullptr, viewItem, nullptr);
        disconnect(viewItem, nullptr, item, nullptr);

        trackListViewModel->removeItem(trackListViewModel->items().indexOf(viewItem));

        viewItem->deleteLater();
    }

    sflow::TrackListInteractionController *TrackViewModelContextData::createController(QObject *parent) {
        auto controller = new sflow::TrackListInteractionController(parent);
        controller->setPrimarySceneInteraction(sflow::TrackListInteractionController::RubberBandSelect);
        controller->setSecondarySceneInteraction(sflow::TrackListInteractionController::RubberBandSelect);
        controller->setPrimarySelectInteraction(sflow::TrackListInteractionController::RubberBandSelect);
        controller->setSecondarySelectInteraction(sflow::TrackListInteractionController::RubberBandSelect);
        controller->setPrimaryItemInteraction(sflow::TrackListInteractionController::DragMove);
        controller->setSecondaryItemInteraction(sflow::TrackListInteractionController::DragCopy);

        connect(controller, &sflow::TrackListInteractionController::rubberBandDraggingStarted, this, [=, this](QQuickItem *) {
            Q_EMIT rubberBandDragWillStart();
        });
        connect(controller, &sflow::TrackListInteractionController::rubberBandDraggingCommitted, this, [=, this](QQuickItem *) {
            Q_EMIT rubberBandDragWillFinish();
        });
        connect(controller, &sflow::TrackListInteractionController::rubberBandDraggingAborted, this, [=, this](QQuickItem *) {
            Q_EMIT rubberBandDragWillFinish();
        });

        connect(controller, &sflow::TrackListInteractionController::dragMovingStarted, this, [=, this](QQuickItem *, int index) {
            targetTrack = trackList->item(index);
            Q_EMIT moveTransactionWillStart();
        });
        connect(controller, &sflow::TrackListInteractionController::dragMovingCommitted, this, [=, this](QQuickItem *, int) {
            Q_EMIT moveTransactionWillCommit();
        });
        connect(controller, &sflow::TrackListInteractionController::dragMovingAborted, this, [=, this](QQuickItem *, int) {
            Q_EMIT moveTransactionWillAbort();
        });

        connect(controller, &sflow::TrackListInteractionController::muteEditingStarted, this, &TrackViewModelContextData::muteTransactionWillStart);
        connect(controller, &sflow::TrackListInteractionController::muteEditingCommitted, this, &TrackViewModelContextData::muteTransactionWillCommit);
        connect(controller, &sflow::TrackListInteractionController::muteEditingAborted, this, &TrackViewModelContextData::muteTransactionWillAbort);

        connect(controller, &sflow::TrackListInteractionController::soloEditingStarted, this, &TrackViewModelContextData::soloTransactionWillStart);
        connect(controller, &sflow::TrackListInteractionController::soloEditingCommitted, this, &TrackViewModelContextData::soloTransactionWillCommit);
        connect(controller, &sflow::TrackListInteractionController::soloEditingAborted, this, &TrackViewModelContextData::soloTransactionWillAbort);

        connect(controller, &sflow::TrackListInteractionController::nameEditingStarted, this, [=, this](QQuickItem *, int index) {
            targetTrack = trackList->item(index);
            Q_EMIT nameTransactionWillStart();
        });
        connect(controller, &sflow::TrackListInteractionController::nameEditingCommitted, this, [=, this](QQuickItem *, int) {
            Q_EMIT nameTransactionWillCommit();
        });
        connect(controller, &sflow::TrackListInteractionController::nameEditingAborted, this, [=, this](QQuickItem *, int) {
            Q_EMIT nameTransactionWillAbort();
        });

        connect(controller, &sflow::TrackListInteractionController::gainEditingStarted, this, [=, this](QQuickItem *, int index) {
            targetTrack = trackList->item(index);
            Q_EMIT gainTransactionWillStart();
        });
        connect(controller, &sflow::TrackListInteractionController::gainEditingCommitted, this, [=, this](QQuickItem *, int) {
            Q_EMIT gainTransactionWillCommit();
        });
        connect(controller, &sflow::TrackListInteractionController::gainEditingAborted, this, [=, this](QQuickItem *, int) {
            Q_EMIT gainTransactionWillAbort();
        });

        connect(controller, &sflow::TrackListInteractionController::panEditingStarted, this, [=, this](QQuickItem *, int index) {
            targetTrack = trackList->item(index);
            Q_EMIT panTransactionWillStart();
        });
        connect(controller, &sflow::TrackListInteractionController::panEditingCommitted, this, [=, this](QQuickItem *, int) {
            Q_EMIT panTransactionWillCommit();
        });
        connect(controller, &sflow::TrackListInteractionController::panEditingAborted, this, [=, this](QQuickItem *, int) {
            Q_EMIT panTransactionWillAbort();
        });

        connect(controller, &sflow::TrackListInteractionController::heightAdjustingStarted, this, [=, this](QQuickItem *, int index) {
            targetTrack = trackList->item(index);
            Q_EMIT heightTransactionWillStart();
        });
        connect(controller, &sflow::TrackListInteractionController::heightAdjustingFinished, this, [=, this](QQuickItem *, int) {
            Q_EMIT heightTransactionWillFinish();
        });

        connect(controller, &sflow::TrackListInteractionController::itemColorIndicatorClicked, this, [=, this](QQuickItem *trackListItem, int index) {
            qCDebug(lcTrackViewModelContextData) << "Track color indicator clicked" << index;
            onItemColorIndicatorClicked(trackListItem, index);
        });

        connect(controller, &sflow::TrackListInteractionController::itemDoubleClicked, this, [=, this](QQuickItem *, int index) {
            qCDebug(lcTrackViewModelContextData) << "Track item double clicked" << index;
            selectAllClipsOnTrack(index);
        });

        return controller;
    }

    void TrackViewModelContextData::onMovePendingStateEntered() {
        moveTransactionId = document->transactionController()->beginTransaction();
        moveChanged = false;
        if (moveTransactionId != Core::TransactionController::TransactionId::Invalid) {
            Q_EMIT moveTransactionStarted();
        } else {
            qCWarning(lcTrackViewModelContextData) << "Failed to move a track because the transaction could not start.";
            q_ptr->windowHandle()->sendOperationConflictNotification();
            Q_EMIT moveTransactionNotStarted();
        }
    }

    void TrackViewModelContextData::onMoveCommittingStateEntered() {
        if (!moveChanged) {
            document->transactionController()->abortTransaction(moveTransactionId);
        } else {
            document->transactionController()->commitTransaction(moveTransactionId, tr("Moving track"));
        }
        moveTransactionId = {};
        targetTrack = {};
        moveChanged = false;
    }

    void TrackViewModelContextData::onMoveAbortingStateEntered() {
        document->transactionController()->abortTransaction(moveTransactionId);
        moveTransactionId = {};
        targetTrack = {};
        moveChanged = false;
    }

    void TrackViewModelContextData::onMutePendingStateEntered() {
        muteTransactionId = document->transactionController()->beginTransaction();
        if (muteTransactionId != Core::TransactionController::TransactionId::Invalid) {
            Q_EMIT muteTransactionStarted();
        } else {
            qCWarning(lcTrackViewModelContextData) << "Failed to change track mute because the transaction could not start.";
            q_ptr->windowHandle()->sendOperationConflictNotification();
            Q_EMIT muteTransactionNotStarted();
        }
    }

    void TrackViewModelContextData::onMuteCommittingStateEntered() {
        if (toggledTracks.isEmpty()) {
            document->transactionController()->abortTransaction(muteTransactionId);
        } else {
            document->transactionController()->commitTransaction(muteTransactionId, tr("Editing mute of %Ln track(s)", nullptr, static_cast<int>(toggledTracks.size())));
        }
        toggledTracks.clear();
        muteTransactionId = {};
    }

    void TrackViewModelContextData::onMuteAbortingStateEntered() {
        document->transactionController()->abortTransaction(muteTransactionId);
        toggledTracks.clear();
        muteTransactionId = {};
    }

    void TrackViewModelContextData::onSoloPendingStateEntered() {
        soloTransactionId = document->transactionController()->beginTransaction();
        if (soloTransactionId != Core::TransactionController::TransactionId::Invalid) {
            Q_EMIT soloTransactionStarted();
        } else {
            qCWarning(lcTrackViewModelContextData) << "Failed to change track solo because the transaction could not start.";
            q_ptr->windowHandle()->sendOperationConflictNotification();
            Q_EMIT soloTransactionNotStarted();
        }
    }

    void TrackViewModelContextData::onSoloCommittingStateEntered() {
        if (toggledTracks.isEmpty()) {
            document->transactionController()->abortTransaction(soloTransactionId);
        } else {
            document->transactionController()->commitTransaction(soloTransactionId, tr("Editing solo of %Ln track(s)", nullptr, static_cast<int>(toggledTracks.size())));
        }
        toggledTracks.clear();
        soloTransactionId = {};
    }

    void TrackViewModelContextData::onSoloAbortingStateEntered() {
        document->transactionController()->abortTransaction(soloTransactionId);
        toggledTracks.clear();
        soloTransactionId = {};
    }

    void TrackViewModelContextData::onNamePendingStateEntered() {
        nameTransactionId = document->transactionController()->beginTransaction();
        if (nameTransactionId != Core::TransactionController::TransactionId::Invalid) {
            Q_EMIT nameTransactionStarted();
        } else {
            qCWarning(lcTrackViewModelContextData) << "Failed to rename a track because the transaction could not start.";
            q_ptr->windowHandle()->sendOperationConflictNotification();
            Q_EMIT nameTransactionNotStarted();
        }
    }

    void TrackViewModelContextData::onNameCommittingStateEntered() {
        if (!targetTrack || nameTransactionId == Core::TransactionController::TransactionId::Invalid) {
            targetTrack = {};
            return;
        }
        auto viewItem = trackViewItemMap.value(targetTrack);
        Q_ASSERT(viewItem);
        if (viewItem->name() == targetTrack->name()) {
            document->transactionController()->abortTransaction(nameTransactionId);
        } else {
            targetTrack->setName(viewItem->name());
            document->transactionController()->commitTransaction(nameTransactionId, tr("Renaming track"));
        }
        nameTransactionId = {};
        targetTrack = {};
    }

    void TrackViewModelContextData::onNameAbortingStateEntered() {
        document->transactionController()->abortTransaction(nameTransactionId);
        nameTransactionId = {};
        targetTrack = {};
    }

    void TrackViewModelContextData::onGainPendingStateEntered() {
        gainTransactionId = document->transactionController()->beginTransaction();
        if (gainTransactionId != Core::TransactionController::TransactionId::Invalid) {
            Q_EMIT gainTransactionStarted();
        } else {
            qCWarning(lcTrackViewModelContextData) << "Failed to adjust track gain because the transaction could not start.";
            q_ptr->windowHandle()->sendOperationConflictNotification();
            Q_EMIT gainTransactionNotStarted();
        }
    }

    void TrackViewModelContextData::onGainCommittingStateEntered() {
        if (!targetTrack || gainTransactionId == Core::TransactionController::TransactionId::Invalid) {
            targetTrack = {};
            return;
        }
        auto viewItem = trackViewItemMap.value(targetTrack);
        Q_ASSERT(viewItem);
        const double newLinear = toLinear(viewItem->gain());
        if (!gainChanged) {
            document->transactionController()->abortTransaction(gainTransactionId);
        } else {
            targetTrack->setGain(newLinear);
            document->transactionController()->commitTransaction(gainTransactionId, tr("Adjusting track gain"));
        }
        gainTransactionId = {};
        gainChanged = false;
        targetTrack = {};
    }

    void TrackViewModelContextData::onGainAbortingStateEntered() {
        document->transactionController()->abortTransaction(gainTransactionId);
        gainTransactionId = {};
        targetTrack = {};
    }

    void TrackViewModelContextData::onPanPendingStateEntered() {
        panTransactionId = document->transactionController()->beginTransaction();
        if (panTransactionId != Core::TransactionController::TransactionId::Invalid) {
            Q_EMIT panTransactionStarted();
        } else {
            qCWarning(lcTrackViewModelContextData) << "Failed to adjust track pan because the transaction could not start.";
            q_ptr->windowHandle()->sendOperationConflictNotification();
            Q_EMIT panTransactionNotStarted();
        }
    }

    void TrackViewModelContextData::onPanCommittingStateEntered() {
        if (!targetTrack || panTransactionId == Core::TransactionController::TransactionId::Invalid) {
            targetTrack = {};
            return;
        }
        auto viewItem = trackViewItemMap.value(targetTrack);
        Q_ASSERT(viewItem);
        const double newPan = viewItem->pan();
        if (!panChanged) {
            document->transactionController()->abortTransaction(panTransactionId);
        } else {
            targetTrack->setPan(newPan);
            document->transactionController()->commitTransaction(panTransactionId, tr("Adjusting track pan"));
        }
        panTransactionId = {};
        panChanged = false;
        targetTrack = {};
    }

    void TrackViewModelContextData::onPanAbortingStateEntered() {
        document->transactionController()->abortTransaction(panTransactionId);
        panTransactionId = {};
        targetTrack = {};
    }

    void TrackViewModelContextData::onHeightPendingStateEntered() {
        heightTransactionId = document->transactionController()->beginTransaction();
        if (heightTransactionId != Core::TransactionController::TransactionId::Invalid) {
            Q_EMIT heightTransactionStarted();
        } else {
            qCWarning(lcTrackViewModelContextData) << "Failed to resize a track because the transaction could not start.";
            q_ptr->windowHandle()->sendOperationConflictNotification();
            Q_EMIT heightTransactionNotStarted();
        }
    }

    void TrackViewModelContextData::onHeightFinishingStateEntered() {
        if (!targetTrack || heightTransactionId == Core::TransactionController::TransactionId::Invalid) {
            targetTrack = {};
            return;
        }
        auto viewItem = trackViewItemMap.value(targetTrack);
        Q_ASSERT(viewItem);
        const double newHeight = viewItem->rowHeight();
        if (qFuzzyCompare(newHeight, getClampedHeight(targetTrack))) {
            document->transactionController()->abortTransaction(heightTransactionId);
        } else {
            targetTrack->setHeight(newHeight);
            document->transactionController()->commitTransaction(heightTransactionId, tr("Resizing track"));
        }
        heightTransactionId = {};
        targetTrack = {};
    }

    void TrackViewModelContextData::onItemColorIndicatorClicked(QQuickItem *trackListItem, int index) {
        if (!trackListItem) {
            return;
        }

        auto track = trackList->item(index);
        if (!track) {
            return;
        }

        q_ptr->windowHandle()->pickTrackColorScenario()->pickTrackColor(trackListItem->window(), track, DspxProject::DocumentEdit::AtCursor);
    }

    QColor TrackViewModelContextData::trackColorForId(int colorId) const {
        return trackColorSchema->colorAt(colorId);
    }

    void TrackViewModelContextData::applyTrackColors(sflow::TrackViewModel *viewItem, int colorId) const {
        viewItem->setColor(trackColorSchema->colorAt(colorId));
        viewItem->setForegroundPrimaryColor(trackColorSchema->foregroundPrimaryColorAt(colorId));
        viewItem->setForegroundSecondaryColor(trackColorSchema->foregroundSecondaryColorAt(colorId));
    }

    void TrackViewModelContextData::updateAllTrackColors() {
        for (auto it = trackViewItemMap.cbegin(); it != trackViewItemMap.cend(); ++it) {
            auto track = it.key();
            auto viewItem = it.value();
            applyTrackColors(viewItem, track->colorId());
        }
    }

    void TrackViewModelContextData::selectAllClipsOnTrack(int index) {
        auto track = trackList->item(index);
        document->selectionModel()->select(nullptr, dspx::SelectionModel::ClearPreviousSelection);
        for (auto clip : track->clips()->asRange()) {
            document->selectionModel()->select(clip, dspx::SelectionModel::Select);
        }
    }

}
