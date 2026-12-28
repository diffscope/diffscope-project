// SPDX-FileCopyrightText: Team OpenVPI
// SPDX-License-Identifier: LGPL-3.0-or-later

#include "ClipViewModelContextData_p.h"

#include <limits>

#include <QLoggingCategory>
#include <QQuickItem>
#include <QState>
#include <QStateMachine>
#include <QUrl>

#include <ScopicFlowCore/ClipPaneInteractionController.h>
#include <ScopicFlowCore/ClipViewModel.h>
#include <ScopicFlowCore/RangeIndicatorInteractionController.h>
#include <ScopicFlowCore/RangeIndicatorViewModel.h>
#include <ScopicFlowCore/RangeSequenceViewModel.h>
#include <ScopicFlowCore/SelectionController.h>
#include <ScopicFlowCore/TimeManipulator.h>
#include <ScopicFlowCore/TimeViewModel.h>
#include <ScopicFlowCore/TimeLayoutViewModel.h>

#include <dspxmodelORM/AudioClip.h>
#include <dspxmodelORM/Clip.h>
#include <dspxmodelSelectionModel/ClipSelectionModel.h>
#include <dspxmodelORM/ClipSequence.h>
#include <dspxmodelORM/Model.h>
#include <dspxmodelSelectionModel/SelectionModel.h>
#include <dspxmodelORM/SingingClip.h>
#include <dspxmodelORM/Track.h>
#include <dspxmodelORM/TrackList.h>

#include <dspxproject/Document.h>
#include <dspxproject/EditItemsScenario.h>
#include <dspxproject/ProjectDocumentContext.h>
#include <coreplugin/ProjectWindowInterface.h>
#include <coreplugin/SingerSettings.h>

#include <visualeditor/private/ClipSelectionController_p.h>
#include <visualeditor/PianoRollPanelInterface.h>

namespace VisualEditor {

    Q_STATIC_LOGGING_CATEGORY(lcClipViewModelContextData, "diffscope.visualeditor.clipviewmodelcontextdata")

    static QUrl clipIconForKind(dspx::Clip::ClipKind kind) {
        if (kind == dspx::Clip::Singing) {
            return QUrl("image://fluent-system-icons/mic");
        }
        return QUrl("image://fluent-system-icons/sound_wave_circle");
    }

    static int viewMaxLengthFromDocument(int length) {
        return length == 0 ? std::numeric_limits<int>::max() : length;
    }

    static dspx::Clip *duplicateClip(dspx::Clip *source, DspxProject::Document *document) {
        if (!source) {
            return nullptr;
        }
        dspx::Clip *result = nullptr;
        if (source->kind() == dspx::Clip::Audio) {
            result = document->model()->createAudioClip();
        } else {
            result = document->model()->createSingingClip();
        }
        result->fromOpenDSPX(source->toOpenDSPX());
        return result;
    }

    class ClipPaneInteractionControllerProxy : public sflow::ClipPaneInteractionController {
        Q_OBJECT
    public:
        ClipPaneInteractionControllerProxy(ClipViewModelContextData *context, QObject *parent)
            : sflow::ClipPaneInteractionController(parent), m_context(context) {
        }

        sflow::ClipViewModel *createAndInsertClipOnDrawing(sflow::RangeSequenceViewModel *clipSequenceViewModel, int position, int trackIndex) override;

    private:
        ClipViewModelContextData *m_context;
    };

    void ClipViewModelContextData::initStateMachine() {
        stateMachine = new QStateMachine(QState::ExclusiveStates, this);

        idleState = new QState;
        rubberBandDraggingState = new QState;

        movePendingState = new QState;
        moveProcessingState = new QState;
        moveCommittingState = new QState;
        moveAbortingState = new QState;

        adjustPendingState = new QState;
        adjustProcessingState = new QState;
        adjustCommittingState = new QState;
        adjustAbortingState = new QState;

        drawPendingState = new QState;
        drawProcessingState = new QState;
        drawCommittingState = new QState;
        drawAbortingState = new QState;

        splitPendingState = new QState;
        splitCommittingState = new QState;

        stateMachine->addState(idleState);
        stateMachine->addState(rubberBandDraggingState);
        stateMachine->addState(movePendingState);
        stateMachine->addState(moveProcessingState);
        stateMachine->addState(moveCommittingState);
        stateMachine->addState(moveAbortingState);
        stateMachine->addState(adjustPendingState);
        stateMachine->addState(adjustProcessingState);
        stateMachine->addState(adjustCommittingState);
        stateMachine->addState(adjustAbortingState);
        stateMachine->addState(drawPendingState);
        stateMachine->addState(drawProcessingState);
        stateMachine->addState(drawCommittingState);
        stateMachine->addState(drawAbortingState);
        stateMachine->addState(splitPendingState);
        stateMachine->addState(splitCommittingState);
        stateMachine->setInitialState(idleState);
        stateMachine->start();

        idleState->addTransition(this, &ClipViewModelContextData::rubberBandDragWillStart, rubberBandDraggingState);
        rubberBandDraggingState->addTransition(this, &ClipViewModelContextData::rubberBandDragWillFinish, idleState);

        idleState->addTransition(this, &ClipViewModelContextData::moveTransactionWillStart, movePendingState);
        movePendingState->addTransition(this, &ClipViewModelContextData::moveTransactionStarted, moveProcessingState);
        movePendingState->addTransition(this, &ClipViewModelContextData::moveTransactionNotStarted, idleState);
        moveProcessingState->addTransition(this, &ClipViewModelContextData::moveTransactionWillCommit, moveCommittingState);
        moveProcessingState->addTransition(this, &ClipViewModelContextData::moveTransactionWillAbort, moveAbortingState);
        moveCommittingState->addTransition(idleState);
        moveAbortingState->addTransition(idleState);

        idleState->addTransition(this, &ClipViewModelContextData::adjustTransactionWillStart, adjustPendingState);
        adjustPendingState->addTransition(this, &ClipViewModelContextData::adjustTransactionStarted, adjustProcessingState);
        adjustPendingState->addTransition(this, &ClipViewModelContextData::adjustTransactionNotStarted, idleState);
        adjustProcessingState->addTransition(this, &ClipViewModelContextData::adjustTransactionWillCommit, adjustCommittingState);
        adjustProcessingState->addTransition(this, &ClipViewModelContextData::adjustTransactionWillAbort, adjustAbortingState);
        adjustCommittingState->addTransition(idleState);
        adjustAbortingState->addTransition(idleState);

        idleState->addTransition(this, &ClipViewModelContextData::drawTransactionWillStart, drawPendingState);
        drawPendingState->addTransition(this, &ClipViewModelContextData::drawTransactionStarted, drawProcessingState);
        drawPendingState->addTransition(this, &ClipViewModelContextData::drawTransactionNotStarted, idleState);
        drawProcessingState->addTransition(this, &ClipViewModelContextData::drawTransactionWillCommit, drawCommittingState);
        drawProcessingState->addTransition(this, &ClipViewModelContextData::drawTransactionWillAbort, drawAbortingState);
        drawCommittingState->addTransition(idleState);
        drawAbortingState->addTransition(idleState);

        idleState->addTransition(this, &ClipViewModelContextData::splitWillStart, splitPendingState);
        splitPendingState->addTransition(this, &ClipViewModelContextData::splitWillCommit, splitCommittingState);
        splitPendingState->addTransition(this, &ClipViewModelContextData::splitWillAbort, idleState);
        splitCommittingState->addTransition(idleState);

        auto logEntered = [](const char *name) { qCInfo(lcClipViewModelContextData) << name << "entered"; };
        auto logExited = [](const char *name) { qCInfo(lcClipViewModelContextData) << name << "exited"; };

        connect(idleState, &QState::entered, this, [=] { logEntered("Idle state"); });
        connect(idleState, &QState::exited, this, [=] { logExited("Idle state"); });
        connect(rubberBandDraggingState, &QState::entered, this, [=] { logEntered("Rubber band dragging state"); });
        connect(rubberBandDraggingState, &QState::exited, this, [=] { logExited("Rubber band dragging state"); });

        connect(movePendingState, &QState::entered, this, [=, this] {
            logEntered("Move pending state");
            onMovePendingStateEntered();
        });
        connect(movePendingState, &QState::exited, this, [=] { logExited("Move pending state"); });
        connect(moveProcessingState, &QState::entered, this, [=] { logEntered("Move processing state"); });
        connect(moveProcessingState, &QState::exited, this, [=] { logExited("Move processing state"); });
        connect(moveCommittingState, &QState::entered, this, [=, this] {
            logEntered("Move committing state");
            onMoveCommittingStateEntered();
        });
        connect(moveCommittingState, &QState::exited, this, [=] { logExited("Move committing state"); });
        connect(moveAbortingState, &QState::entered, this, [=, this] {
            logEntered("Move aborting state");
            onMoveAbortingStateEntered();
        });
        connect(moveAbortingState, &QState::exited, this, [=] { logExited("Move aborting state"); });

        connect(adjustPendingState, &QState::entered, this, [=, this] {
            logEntered("Adjust pending state");
            onAdjustPendingStateEntered();
        });
        connect(adjustPendingState, &QState::exited, this, [=] { logExited("Adjust pending state"); });
        connect(adjustProcessingState, &QState::entered, this, [=] { logEntered("Adjust processing state"); });
        connect(adjustProcessingState, &QState::exited, this, [=] { logExited("Adjust processing state"); });
        connect(adjustCommittingState, &QState::entered, this, [=, this] {
            logEntered("Adjust committing state");
            onAdjustCommittingStateEntered();
        });
        connect(adjustCommittingState, &QState::exited, this, [=] { logExited("Adjust committing state"); });
        connect(adjustAbortingState, &QState::entered, this, [=, this] {
            logEntered("Adjust aborting state");
            onAdjustAbortingStateEntered();
        });
        connect(adjustAbortingState, &QState::exited, this, [=] { logExited("Adjust aborting state"); });

        connect(drawPendingState, &QState::entered, this, [=, this] {
            logEntered("Draw pending state");
            onDrawPendingStateEntered();
        });
        connect(drawPendingState, &QState::exited, this, [=] { logExited("Draw pending state"); });
        connect(drawProcessingState, &QState::entered, this, [=] { logEntered("Draw processing state"); });
        connect(drawProcessingState, &QState::exited, this, [=] { logExited("Draw processing state"); });
        connect(drawCommittingState, &QState::entered, this, [=, this] {
            logEntered("Draw committing state");
            onDrawCommittingStateEntered();
        });
        connect(drawCommittingState, &QState::exited, this, [=] { logExited("Draw committing state"); });
        connect(drawAbortingState, &QState::entered, this, [=, this] {
            logEntered("Draw aborting state");
            onDrawAbortingStateEntered();
        });
        connect(drawAbortingState, &QState::exited, this, [=] { logExited("Draw aborting state"); });

        connect(splitPendingState, &QState::entered, this, [=] { logEntered("Split pending state"); });
        connect(splitPendingState, &QState::exited, this, [=] { logExited("Split pending state"); });
        connect(splitCommittingState, &QState::entered, this, [=, this] {
            logEntered("Split committing state");
            onSplitCommittingStateEntered();
        });
        connect(splitCommittingState, &QState::exited, this, [=] { logExited("Split committing state"); });
    }

    void ClipViewModelContextData::init() {
        Q_Q(ProjectViewModelContext);
        document = q->windowHandle()->projectDocumentContext()->document();
        trackList = document->model()->tracks();
        selectionModel = document->selectionModel();
        clipSelectionModel = selectionModel->clipSelectionModel();

        clipSequenceViewModel = new sflow::RangeSequenceViewModel(q, "position", "length");
        clipSelectionController = new ClipSelectionController(q);

        initStateMachine();
    }

    void ClipViewModelContextData::bindClipSequences() {
        connect(trackList, &dspx::TrackList::itemInserted, this, [=, this](int, dspx::Track *track) {
            bindTrack(track);
            if (!stateMachine->configuration().contains(moveProcessingState)) {
                for (auto documentItem : clipViewItemMap.keys()) {
                    auto viewItem = clipViewItemMap.value(documentItem);
                    const auto trackIndex = trackList->items().indexOf(documentItem->clipSequence()->track());
                    if (trackIndex >= 0 && viewItem->trackIndex() != trackIndex) {
                        viewItem->setTrackIndex(trackIndex);
                    }
                }
            }
        });
        connect(trackList, &dspx::TrackList::itemRemoved, this, [=, this](int, dspx::Track *track) {
            unbindTrack(track);
            if (!stateMachine->configuration().contains(moveProcessingState)) {
                for (auto documentItem : clipViewItemMap.keys()) {
                    auto viewItem = clipViewItemMap.value(documentItem);
                    const auto trackIndex = trackList->items().indexOf(documentItem->clipSequence()->track());
                    if (trackIndex >= 0 && viewItem->trackIndex() != trackIndex) {
                        viewItem->setTrackIndex(trackIndex);
                    }
                }
            }
        });
        connect(trackList, &dspx::TrackList::rotated, this, [=, this](int, int, int) {
            if (stateMachine->configuration().contains(moveProcessingState)) {
                return;
            }
            for (auto documentItem : clipViewItemMap.keys()) {
                auto viewItem = clipViewItemMap.value(documentItem);
                const auto trackIndex = trackList->items().indexOf(documentItem->clipSequence()->track());
                if (trackIndex >= 0 && viewItem->trackIndex() != trackIndex) {
                    viewItem->setTrackIndex(trackIndex);
                }
            }
        });

        for (auto track : trackList->items()) {
            bindTrack(track);
        }

        connect(clipSelectionModel, &dspx::ClipSelectionModel::itemSelected, this, [=, this](dspx::Clip *item, bool selected) {
            auto viewItem = clipViewItemMap.value(item);
            Q_ASSERT(viewItem);
            viewItem->setSelected(selected);
        });

        for (auto selectedItem : clipSelectionModel->selectedItems()) {
            auto viewItem = clipViewItemMap.value(selectedItem);
            if (!viewItem) {
                continue;
            }
            viewItem->setSelected(true);
        }
    }

    void ClipViewModelContextData::bindTrack(dspx::Track *track) {
        if (!track) {
            return;
        }
        if (!singingClipRangeIndicatorSequenceViewModelMap.contains(track)) {
            singingClipRangeIndicatorSequenceViewModelMap.insert(
                track, new sflow::RangeSequenceViewModel(q_ptr, "position", "length"));
        }
        auto sequence = track->clips();
        connect(sequence, &dspx::ClipSequence::itemInserted, this, [=, this](dspx::Clip *item) {
            bindClipDocumentItem(item, track);
        });
        connect(sequence, &dspx::ClipSequence::itemRemoved, this, [=, this](dspx::Clip *item, dspx::ClipSequence *clipSequenceToWhichMoved) {
            if (clipSequenceToWhichMoved && trackList->items().contains(clipSequenceToWhichMoved->track())) {
                moveClipRangeIndicatorToTrack(item, clipSequenceToWhichMoved->track());
                return;
            }
            unbindClipDocumentItem(item);
        });

        for (auto item : sequence->asRange()) {
            bindClipDocumentItem(item, track);
        }
    }

    void ClipViewModelContextData::unbindTrack(dspx::Track *track) {
        if (!track) {
            return;
        }
        auto sequence = track->clips();
        disconnect(sequence, nullptr, this, nullptr);
        const auto items = clipTrackMap.keys(track);
        for (auto documentItem : items) {
            unbindClipDocumentItem(documentItem);
        }
        auto rangeIndicatorSequence = singingClipRangeIndicatorSequenceViewModelMap.take(track);
        if (rangeIndicatorSequence) {
            rangeIndicatorSequence->deleteLater();
        }
    }

    void ClipViewModelContextData::bindClipDocumentItem(dspx::Clip *item, dspx::Track *track) {
        if (!item) {
            return;
        }
        if (clipViewItemMap.contains(item)) {
            moveClipRangeIndicatorToTrack(item, track);
            return;
        }
        clipTrackMap.insert(item, track);
        auto viewItem = new sflow::ClipViewModel(clipSequenceViewModel);
        viewItem->setIconSource(clipIconForKind(item->kind()));
        clipViewItemMap.insert(item, viewItem);
        clipDocumentItemMap.insert(viewItem, item);

        connect(item, &dspx::Clip::nameChanged, viewItem, [=] {
            if (viewItem->name() == item->name()) {
                return;
            }
            qCDebug(lcClipViewModelContextData) << "Clip item name updated" << item << item->name();
            viewItem->setName(item->name());
        });
        connect(item, &dspx::Clip::positionChanged, viewItem, [=] {
            if (viewItem->position() == item->position()) {
                return;
            }
            qCDebug(lcClipViewModelContextData) << "Clip item position updated" << item << item->position();
            viewItem->setPosition(item->position());
        });
        connect(item, &dspx::Clip::clipLengthChanged, viewItem, [=] {
            if (viewItem->length() == item->clipLength()) {
                return;
            }
            qCDebug(lcClipViewModelContextData) << "Clip item clipLength updated" << item << item->clipLength();
            viewItem->setLength(item->clipLength());
        });
        connect(item, &dspx::Clip::overlappedChanged, viewItem, [=]() {
            if (viewItem->isOverlapped() == item->overlapped()) {
                return;
            }
            qCDebug(lcClipViewModelContextData) << "Clip item overlapped updated" << item << item->overlapped();
            viewItem->setOverlapped(item->overlapped());
        });
        connect(item, &dspx::Clip::clipSequenceChanged, viewItem, [=, this] {
            if (item->clipSequence()) {
                moveClipRangeIndicatorToTrack(item, item->clipSequence()->track());
            }
            if (stateMachine->configuration().contains(moveProcessingState)) {
                return;
            }
            if (!item->clipSequence()) {
                return;
            }
            const auto trackIndex = trackList->items().indexOf(item->clipSequence()->track());
            qCDebug(lcClipViewModelContextData) << "Clip item clipSequence updated" << item << item->clipSequence() << "Track" << trackIndex;
            if (trackIndex >= 0 && viewItem->trackIndex() != trackIndex) {
                viewItem->setTrackIndex(trackIndex);
            }
        });
        connect(item, &dspx::Clip::clipStartChanged, viewItem, [=, this](int clipStart) {
            const int documentPosition = item->position();
            qCDebug(lcClipViewModelContextData) << "Clip item clipStart updated" << item << item->clipStart();
            if (viewItem->clipStart() != clipStart) {
                viewItem->setClipStart(clipStart);
            }
            if (viewItem->position() != documentPosition) {
                viewItem->setPosition(documentPosition);
            }
        });
        connect(item, &dspx::Clip::lengthChanged, viewItem, [=](int length) {
            const int maxLength = viewMaxLengthFromDocument(length);
            if (viewItem->maxLength() == maxLength) {
                return;
            }
            qCDebug(lcClipViewModelContextData) << "Clip item length updated" << item << item->length();
            viewItem->setMaxLength(maxLength);
        });
        connect(item, &dspx::Clip::muteChanged, viewItem, [=](bool mute) {
            if (viewItem->isMute() == mute) {
                return;
            }
            qCDebug(lcClipViewModelContextData) << "Clip item mute updated" << item << item->mute();
            viewItem->setMute(mute);
        });

        connect(viewItem, &sflow::ClipViewModel::positionChanged, item, [=, this] {
            if (!(stateMachine->configuration().contains(moveProcessingState) || stateMachine->configuration().contains(adjustProcessingState) || stateMachine->configuration().contains(drawProcessingState))) {
                viewItem->setPosition(item->position());
                return;
            }
            qCDebug(lcClipViewModelContextData) << "Clip view item position updated" << viewItem << viewItem->position() << "item clipStart" << item->clipStart();

            auto duplicateSelectionIfNeeded = [=, this] {
                if (!shouldCopyBeforeMove || !stateMachine->configuration().contains(moveProcessingState)) {
                    return;
                }
                shouldCopyBeforeMove = false;
                for (auto selectedItem : clipSelectionModel->selectedItems()) {
                    auto duplicated = duplicateClip(selectedItem, document);
                    if (!duplicated) {
                        continue;
                    }
                    selectedItem->clipSequence()->insertItem(duplicated);
                }
            };
            duplicateSelectionIfNeeded();

            item->setPosition(viewItem->position());
            if (stateMachine->configuration().contains(moveProcessingState)) {
                moveChanged = true;
                moveUpdatedClips.insert(viewItem);
            }
            if (stateMachine->configuration().contains(adjustProcessingState)) {
                lengthChanged = true;
                lengthUpdatedClips.insert(viewItem);
            }
            if (stateMachine->configuration().contains(drawProcessingState)) {
                drawChanged = true;
                targetClip = item;
            }
        });
        connect(viewItem, &sflow::ClipViewModel::lengthChanged, item, [=, this] {
            if (!(stateMachine->configuration().contains(adjustProcessingState) || stateMachine->configuration().contains(drawProcessingState))) {
                viewItem->setLength(item->clipLength());
                return;
            }
            qCDebug(lcClipViewModelContextData) << "Clip view item length updated" << viewItem << viewItem->length();
            item->setClipLength(viewItem->length());
            if (stateMachine->configuration().contains(adjustProcessingState)) {
                lengthChanged = true;
                lengthUpdatedClips.insert(viewItem);
            }
            if (stateMachine->configuration().contains(drawProcessingState)) {
                drawChanged = true;
                targetClip = item;
            }
        });
        connect(viewItem, &sflow::ClipViewModel::clipStartChanged, item, [=, this] {
            if (!(stateMachine->configuration().contains(adjustProcessingState) || stateMachine->configuration().contains(drawProcessingState))) {
                viewItem->setClipStart(item->clipStart());
                viewItem->setPosition(item->position());
                return;
            }
            qCDebug(lcClipViewModelContextData) << "Clip view item clipStart updated" << viewItem << viewItem->clipStart() << "item position" << item->position();
            item->setPosition(viewItem->position());
            item->setClipStart(viewItem->clipStart());
            if (stateMachine->configuration().contains(adjustProcessingState)) {
                lengthChanged = true;
                lengthUpdatedClips.insert(viewItem);
            }
            if (stateMachine->configuration().contains(drawProcessingState)) {
                drawChanged = true;
                targetClip = item;
            }
        });
        connect(viewItem, &sflow::ClipViewModel::trackIndexChanged, item, [=, this] {
            if (!stateMachine->configuration().contains(moveProcessingState)) {
                const int currentIndex = trackList->items().indexOf(item->clipSequence()->track());
                if (currentIndex >= 0 && viewItem->trackIndex() != currentIndex) {
                    viewItem->setTrackIndex(currentIndex);
                }
                return;
            }
            qCDebug(lcClipViewModelContextData) << "Clip view item trackIndex updated" << viewItem << viewItem->trackIndex();
            if (shouldCopyBeforeMove) {
                shouldCopyBeforeMove = false;
                for (auto selectedItem : clipSelectionModel->selectedItems()) {
                    auto duplicated = duplicateClip(selectedItem, document);
                    if (!duplicated) {
                        continue;
                    }
                    selectedItem->clipSequence()->insertItem(duplicated);
                }
            }
            const int newIndex = viewItem->trackIndex();
            const auto tracks = trackList->items();
            if (newIndex < 0 || newIndex >= tracks.size()) {
                const int currentIndex = tracks.indexOf(item->clipSequence()->track());
                if (currentIndex >= 0) {
                    viewItem->setTrackIndex(currentIndex);
                }
                return;
            }
            auto targetTrack = tracks.at(newIndex);
            if (targetTrack == item->clipSequence()->track()) {
                return;
            }
            moveChanged = true;
            moveUpdatedClips.insert(viewItem);
            item->clipSequence()->moveItem(item, targetTrack->clips());
        });

        viewItem->setName(item->name());
        viewItem->setPosition(item->position());
        viewItem->setClipStart(item->clipStart());
        viewItem->setLength(item->clipLength());
        viewItem->setMaxLength(viewMaxLengthFromDocument(item->length()));
        viewItem->setOverlapped(item->overlapped());
        viewItem->setMute(item->mute());
        const int trackIndex = trackList->items().indexOf(item->clipSequence()->track());
        if (trackIndex >= 0) {
            viewItem->setTrackIndex(trackIndex);
        }

        clipSequenceViewModel->insertItem(viewItem);

        if (item->kind() == dspx::Clip::Singing) {
            auto rangeIndicator = new sflow::RangeIndicatorViewModel(q_ptr);
            clipRangeIndicatorViewItemMap.insert(item, rangeIndicator);
            clipRangeIndicatorDocumentItemMap.insert(rangeIndicator, item);

            connect(viewItem, &sflow::ClipViewModel::positionChanged, rangeIndicator, [=] {
                rangeIndicator->setPosition(viewItem->position());
            });
            connect(viewItem, &sflow::ClipViewModel::lengthChanged, rangeIndicator, [=] {
                rangeIndicator->setLength(viewItem->length());
            });
            connect(viewItem, &sflow::ClipViewModel::nameChanged, rangeIndicator, [=] {
                rangeIndicator->setContent(viewItem->name());
            });
            connect(viewItem, &sflow::ClipViewModel::editingChanged, rangeIndicator, [=] {
                rangeIndicator->setType(viewItem->isEditing()
                                            ? SVS::SVSCraft::CT_Accent
                                            : SVS::SVSCraft::CT_Normal);
            });

            rangeIndicator->setPosition(viewItem->position());
            rangeIndicator->setLength(viewItem->length());
            rangeIndicator->setContent(viewItem->name());
            rangeIndicator->setType(viewItem->isEditing()
                                        ? SVS::SVSCraft::CT_Accent
                                        : SVS::SVSCraft::CT_Normal);

            auto rangeIndicatorSequence = singingClipRangeIndicatorSequenceViewModelMap.value(track);
            Q_ASSERT(rangeIndicatorSequence);
            rangeIndicatorSequence->insertItem(rangeIndicator);
        }
    }

    void ClipViewModelContextData::moveClipRangeIndicatorToTrack(dspx::Clip *item, dspx::Track *track) {
        if (!item || !track) {
            return;
        }
        const auto previousTrack = clipTrackMap.value(item);
        if (previousTrack == track) {
            return;
        }
        auto rangeIndicator = clipRangeIndicatorViewItemMap.value(item);
        if (rangeIndicator) {
            auto previousSequence = singingClipRangeIndicatorSequenceViewModelMap.value(previousTrack);
            if (previousSequence) {
                previousSequence->removeItem(rangeIndicator);
            }
            auto targetSequence = singingClipRangeIndicatorSequenceViewModelMap.value(track);
            if (targetSequence) {
                targetSequence->insertItem(rangeIndicator);
            }
        }
        clipTrackMap.insert(item, track);
    }

    void ClipViewModelContextData::unbindClipDocumentItem(dspx::Clip *item) {
        if (!clipViewItemMap.contains(item)) {
            return;
        }
        const auto track = clipTrackMap.value(item);
        auto rangeIndicator = clipRangeIndicatorViewItemMap.take(item);
        if (rangeIndicator) {
            clipRangeIndicatorDocumentItemMap.remove(rangeIndicator);
            auto rangeIndicatorSequence = singingClipRangeIndicatorSequenceViewModelMap.value(track);
            if (rangeIndicatorSequence) {
                rangeIndicatorSequence->removeItem(rangeIndicator);
            }
            rangeIndicator->deleteLater();
        }

        auto viewItem = clipViewItemMap.take(item);
        clipDocumentItemMap.remove(viewItem);
        clipTrackMap.remove(item);

        disconnect(item, nullptr, viewItem, nullptr);
        disconnect(viewItem, nullptr, item, nullptr);

        moveUpdatedClips.remove(viewItem);
        lengthUpdatedClips.remove(viewItem);

        clipSequenceViewModel->removeItem(viewItem);

        viewItem->deleteLater();
    }

    sflow::RangeIndicatorInteractionController *
        ClipViewModelContextData::createRangeIndicatorController(QObject *parent) {
        auto controller = new sflow::RangeIndicatorInteractionController(parent);

        connect(controller, &sflow::RangeIndicatorInteractionController::itemClicked,
                this, [=, this](QQuickItem *, sflow::RangeIndicatorViewModel *viewItem) {
            auto clip = qobject_cast<dspx::SingingClip *>(
                clipRangeIndicatorDocumentItemMap.value(viewItem));
            auto pianoRollPanelInterface = PianoRollPanelInterface::of(q_ptr->windowHandle());
            if (clip && pianoRollPanelInterface) {
                pianoRollPanelInterface->setEditingClip(clip);
            }
        });

        connect(controller, &sflow::RangeIndicatorInteractionController::itemContextMenuRequested,
                this, [=, this](QQuickItem *, sflow::RangeIndicatorViewModel *viewItem) {
            auto clip = clipRangeIndicatorDocumentItemMap.value(viewItem);
            auto clipViewItem = clipViewItemMap.value(clip);
            if (!clipViewItem) {
                return;
            }
            clipSelectionController->select(
                clipViewItem,
                sflow::SelectionController::Select |
                    sflow::SelectionController::ClearPreviousSelection |
                    sflow::SelectionController::SetCurrentItem);
        });

        return controller;
    }

    sflow::ClipPaneInteractionController *ClipViewModelContextData::createController(QObject *parent) {
        auto controller = new ClipPaneInteractionControllerProxy(this, parent);
        controller->setPrimaryItemInteraction(sflow::ClipPaneInteractionController::Move);
        controller->setSecondaryItemInteraction(sflow::ClipPaneInteractionController::CopyAndMove);
        controller->setPrimarySceneInteraction(sflow::ClipPaneInteractionController::RubberBandSelect);
        controller->setSecondarySceneInteraction(sflow::ClipPaneInteractionController::TimeRangeSelect);
        controller->setPrimarySelectInteraction(sflow::ClipPaneInteractionController::RubberBandSelect);
        controller->setSecondarySelectInteraction(sflow::ClipPaneInteractionController::TimeRangeSelect);

        connect(controller, &sflow::ClipPaneInteractionController::rubberBandDraggingStarted, this, [=, this](QQuickItem *) {
            Q_EMIT rubberBandDragWillStart();
        });
        connect(controller, &sflow::ClipPaneInteractionController::rubberBandDraggingCommitted, this, [=, this](QQuickItem *) {
            Q_EMIT rubberBandDragWillFinish();
        });
        connect(controller, &sflow::ClipPaneInteractionController::rubberBandDraggingAborted, this, [=, this](QQuickItem *) {
            Q_EMIT rubberBandDragWillFinish();
        });

        connect(controller, &sflow::ClipPaneInteractionController::movingStarted, this, [=, this](QQuickItem *, sflow::ClipViewModel *, sflow::ClipPaneInteractionController::MoveFlag moveFlag) {
            shouldCopyBeforeMove = (moveFlag == sflow::ClipPaneInteractionController::MF_CopyAndMove);
            moveChanged = false;
            Q_EMIT moveTransactionWillStart();
        });
        connect(controller, &sflow::ClipPaneInteractionController::movingCommitted, this, [=, this](QQuickItem *, sflow::ClipViewModel *) {
            Q_EMIT moveTransactionWillCommit();
        });
        connect(controller, &sflow::ClipPaneInteractionController::movingAborted, this, [=, this](QQuickItem *, sflow::ClipViewModel *) {
            Q_EMIT moveTransactionWillAbort();
        });

        connect(controller, &sflow::ClipPaneInteractionController::adjustLengthStarted, this, [=, this](QQuickItem *, sflow::ClipViewModel *viewItem) {
            targetClip = clipDocumentItemMap.value(viewItem);
            lengthChanged = false;
            Q_EMIT adjustTransactionWillStart();
        });
        connect(controller, &sflow::ClipPaneInteractionController::adjustLengthCommitted, this, [=, this](QQuickItem *, sflow::ClipViewModel *) {
            Q_EMIT adjustTransactionWillCommit();
        });
        connect(controller, &sflow::ClipPaneInteractionController::adjustLengthAborted, this, [=, this](QQuickItem *, sflow::ClipViewModel *) {
            Q_EMIT adjustTransactionWillAbort();
        });

        connect(controller, &sflow::ClipPaneInteractionController::drawingStarted, this, [=, this](QQuickItem *clipPane) {
            targetClipPane = clipPane;
        });
        connect(controller, &sflow::ClipPaneInteractionController::drawingCommitted, this, [=, this](QQuickItem *) {
            Q_EMIT drawTransactionWillCommit();
        });
        connect(controller, &sflow::ClipPaneInteractionController::drawingAborted, this, [=, this](QQuickItem *) {
            Q_EMIT drawTransactionWillAbort();
        });

        connect(controller, &sflow::ClipPaneInteractionController::splitStarted, this, [=, this](QQuickItem *) {
            splitPosition = {};
            Q_EMIT splitWillStart();
        });
        connect(controller, &sflow::ClipPaneInteractionController::splitCommitted, this, [=, this](QQuickItem *, int position) {
            splitPosition = position;
            Q_EMIT splitWillCommit();
        });
        connect(controller, &sflow::ClipPaneInteractionController::splitAborted, this, [=, this](QQuickItem *) {
            splitPosition = {};
            Q_EMIT splitWillAbort();
        });

        connect(controller, &sflow::ClipPaneInteractionController::doubleClicked, this, &ClipViewModelContextData::onDoubleClicked);

        return controller;
    }

    void ClipViewModelContextData::onMovePendingStateEntered() {
        moveTransactionId = document->transactionController()->beginTransaction();
        moveUpdatedClips.clear();
        if (moveTransactionId != Core::TransactionController::TransactionId::Invalid) {
            Q_EMIT moveTransactionStarted();
        } else {
            qCWarning(lcClipViewModelContextData) << "Failed to move a clip because the transaction could not start.";
            q_ptr->windowHandle()->sendOperationConflictNotification();
            Q_EMIT moveTransactionNotStarted();
        }
    }

    void ClipViewModelContextData::onMoveCommittingStateEntered() {
        if (!moveChanged) {
            document->transactionController()->abortTransaction(moveTransactionId);
        } else {
            document->transactionController()->commitTransaction(moveTransactionId, tr("Moving %Ln clip(s)", nullptr, static_cast<int>(moveUpdatedClips.size())));
        }
        moveTransactionId = {};
        moveChanged = false;
        moveUpdatedClips.clear();
        shouldCopyBeforeMove = false;
    }

    void ClipViewModelContextData::onMoveAbortingStateEntered() {
        document->transactionController()->abortTransaction(moveTransactionId);
        moveTransactionId = {};
        moveChanged = false;
        moveUpdatedClips.clear();
        shouldCopyBeforeMove = false;
    }

    void ClipViewModelContextData::onAdjustPendingStateEntered() {
        adjustTransactionId = document->transactionController()->beginTransaction();
        lengthChanged = false;
        lengthUpdatedClips.clear();
        if (adjustTransactionId != Core::TransactionController::TransactionId::Invalid) {
            Q_EMIT adjustTransactionStarted();
        } else {
            qCWarning(lcClipViewModelContextData) << "Failed to adjust clip length because the transaction could not start.";
            q_ptr->windowHandle()->sendOperationConflictNotification();
            Q_EMIT adjustTransactionNotStarted();
        }
    }

    void ClipViewModelContextData::onAdjustCommittingStateEntered() {
        if (!lengthChanged) {
            document->transactionController()->abortTransaction(adjustTransactionId);
        } else {
            const auto writeAdjustments = [&] {
                for (auto viewItem : lengthUpdatedClips) {
                    auto documentItem = clipDocumentItemMap.value(viewItem);
                    if (!documentItem)
                        continue;
                    if (documentItem->position() != viewItem->position())
                        documentItem->setPosition(viewItem->position());
                    if (documentItem->clipLength() != viewItem->length())
                        documentItem->setClipLength(viewItem->length());
                    if (documentItem->clipStart() != viewItem->clipStart())
                        documentItem->setClipStart(viewItem->clipStart());
                }
                return true;
            };
            const auto written = document->beginScopedBatch(writeAdjustments);
            if (!written || !document->transactionController()->commitTransaction(adjustTransactionId, tr("Adjusting length of %Ln clip(s)", nullptr, static_cast<int>(lengthUpdatedClips.size()))))
                document->transactionController()->abortTransaction(adjustTransactionId);
        }
        adjustTransactionId = {};
        lengthChanged = false;
        lengthUpdatedClips.clear();
        targetClip = {};
    }

    void ClipViewModelContextData::onAdjustAbortingStateEntered() {
        document->transactionController()->abortTransaction(adjustTransactionId);
        adjustTransactionId = {};
        lengthChanged = false;
        lengthUpdatedClips.clear();
        targetClip = {};
    }

    void ClipViewModelContextData::onDrawPendingStateEntered() {
        drawTransactionId = document->transactionController()->beginTransaction();
        if (drawTransactionId != Core::TransactionController::TransactionId::Invalid) {
            Q_EMIT drawTransactionStarted();
        } else {
            qCWarning(lcClipViewModelContextData) << "Failed to draw a clip because the transaction could not start.";
            q_ptr->windowHandle()->sendOperationConflictNotification();
            if (targetClip && targetClip->clipSequence()) {
                targetClip->clipSequence()->removeItem(targetClip);
            }
            targetClip = {};
            drawChanged = false;
            Q_EMIT drawTransactionNotStarted();
        }
    }

    void ClipViewModelContextData::onDrawCommittingStateEntered() {
        if (!targetClip || drawTransactionId == Core::TransactionController::TransactionId::Invalid) {
            targetClip = {};
            drawChanged = false;
            return;
        }

        auto viewItem = clipViewItemMap.value(targetClip);
        if (viewItem) {
            targetClip->setPosition(viewItem->position());
            targetClip->setClipLength(viewItem->length());
            targetClip->setClipStart(viewItem->clipStart());
        }

        if (!drawChanged) {
            document->transactionController()->abortTransaction(drawTransactionId);
        } else {
            document->transactionController()->commitTransaction(drawTransactionId, tr("Drawing clip"));
            document->selectionModel()->select(targetClip, dspx::SelectionModel::Select | dspx::SelectionModel::SetCurrentItem | dspx::SelectionModel::ClearPreviousSelection, dspx::SelectionModel::ST_Clip);
        }

        drawTransactionId = {};
        drawChanged = false;
        targetClip = {};
        targetClipPane = {};
    }

    void ClipViewModelContextData::onDrawAbortingStateEntered() {
        document->transactionController()->abortTransaction(drawTransactionId);
        drawTransactionId = {};
        drawChanged = false;
        targetClip = {};
        targetClipPane = {};
    }

    void ClipViewModelContextData::onSplitCommittingStateEntered() {
        q_ptr->windowHandle()->editItemsScenario()->splitItems(splitPosition);
        splitPosition = {};
    }

    void ClipViewModelContextData::onDoubleClicked(QQuickItem *clipPane, int position, int trackIndex) {
        Q_Q(ProjectViewModelContext);

        if (!trackList || trackIndex < 0 || trackIndex >= trackList->size()) {
            return;
        }

        auto track = trackList->items().at(trackIndex);
        if (!track) {
            return;
        }

        qCInfo(lcClipViewModelContextData) << "Clip pane double clicked at position" << position << "track index" << trackIndex;

        sflow::TimeManipulator timeManipulator;
        timeManipulator.setTarget(clipPane);
        timeManipulator.setTimeViewModel(clipPane->property("timeViewModel").value<sflow::TimeViewModel *>());
        timeManipulator.setTimeLayoutViewModel(clipPane->property("timeLayoutViewModel").value<sflow::TimeLayoutViewModel *>());
        position = timeManipulator.alignPosition(position, sflow::ScopicFlow::AO_Visible);

        dspx::SingingClip *newClip = nullptr;
        bool success = false;

        const int defaultClipLength = 15360;

        const bool transactionStarted = document->transactionController()->beginScopedTransaction(VisualEditor::ClipViewModelContextData::tr("Inserting singing clip"), [=, this, &newClip, &success] {
            newClip = document->model()->createSingingClip();
            newClip->setName(tr("Unnamed clip"));
            newClip->setClipStart(0);
            newClip->setClipLength(defaultClipLength);
            newClip->setPosition(position);
            newClip->setGain(1);
            Core::SingerSettings::applyDefaultSinger(newClip);
            if (!track->clips()->insertItem(newClip)) {
                document->model()->destroyItem(newClip);
                newClip = nullptr;
                return false;
            }
            success = true;
            return true;
        });

        if (!transactionStarted) {
            qCWarning(lcClipViewModelContextData) << "Failed to insert a singing clip because the transaction could not start.";
            q->windowHandle()->sendOperationConflictNotification();
            return;
        }
        if (success && newClip) {
            qCInfo(lcClipViewModelContextData) << "Singing clip inserted successfully at position" << newClip->position();
            document->selectionModel()->select(newClip, dspx::SelectionModel::Select | dspx::SelectionModel::SetCurrentItem | dspx::SelectionModel::ClearPreviousSelection);
        } else {
            qCWarning(lcClipViewModelContextData) << "Failed to insert singing clip";
        }
    }

    sflow::ClipViewModel *ClipPaneInteractionControllerProxy::createAndInsertClipOnDrawing(sflow::RangeSequenceViewModel *clipSequenceViewModel, int position, int trackIndex) {
        if (!m_context || !m_context->trackList) {
            return nullptr;
        }

        const auto tracks = m_context->trackList->items();
        if (trackIndex < 0 || trackIndex >= tracks.size()) {
            return nullptr;
        }

        auto track = tracks.at(trackIndex);
        Q_EMIT m_context->drawTransactionWillStart();

        auto clip = m_context->document->model()->createSingingClip();
        clip->setName(tr("Unnamed clip"));
        clip->setClipStart(0);
        clip->setClipLength(0);
        clip->setPosition(position);
        clip->setGain(1);
        Core::SingerSettings::applyDefaultSinger(clip);

        track->clips()->insertItem(clip);

        m_context->targetClip = clip;
        m_context->drawChanged = true;

        auto viewItem = m_context->clipViewItemMap.value(clip);
        if (viewItem) {
            viewItem->setTrackIndex(trackIndex);
            viewItem->setPosition(position);
            viewItem->setClipStart(clip->clipStart());
            viewItem->setLength(clip->clipLength());
        }

        Q_UNUSED(clipSequenceViewModel)
        return viewItem;
    }

}

#include "ClipViewModelContextData.moc"
