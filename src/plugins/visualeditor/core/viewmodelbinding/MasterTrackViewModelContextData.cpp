// SPDX-FileCopyrightText: Team OpenVPI
// SPDX-License-Identifier: LGPL-3.0-or-later

#include "MasterTrackViewModelContextData_p.h"

#include <QColor>
#include <QLoggingCategory>
#include <QState>
#include <QStateMachine>
#include <QtGlobal>

#include <ScopicFlowCore/ListViewModel.h>
#include <ScopicFlowCore/TrackListInteractionController.h>
#include <ScopicFlowCore/TrackViewModel.h>

#include <SVSCraftCore/Decibels.h>

#include <dspxmodelORM/Model.h>

#include <dspxproject/Document.h>
#include <dspxproject/ProjectDocumentContext.h>
#include <coreplugin/ProjectWindowInterface.h>

namespace VisualEditor {

    Q_STATIC_LOGGING_CATEGORY(lcMasterTrackViewModelContextData, "diffscope.visualeditor.mastertrackviewmodelcontextdata")

    static inline double toDecibel(double gain) {
        return SVS::Decibels::gainToDecibels(gain);
    }

    static inline double toLinear(double decibel) {
        return SVS::Decibels::decibelsToGain(decibel);
    }

    void MasterTrackViewModelContextData::initStateMachine() {
        stateMachine = new QStateMachine(QState::ExclusiveStates, this);

        idleState = new QState;

        mutePendingState = new QState;
        muteProgressingState = new QState;
        muteCommittingState = new QState;
        muteAbortingState = new QState;

        gainPendingState = new QState;
        gainProgressingState = new QState;
        gainCommittingState = new QState;
        gainAbortingState = new QState;

        panPendingState = new QState;
        panProgressingState = new QState;
        panCommittingState = new QState;
        panAbortingState = new QState;

        multiChannelPendingState = new QState;
        multiChannelEditingState = new QState;
        multiChannelFinishingState = new QState;

        stateMachine->addState(idleState);

        stateMachine->addState(mutePendingState);
        stateMachine->addState(muteProgressingState);
        stateMachine->addState(muteCommittingState);
        stateMachine->addState(muteAbortingState);

        stateMachine->addState(gainPendingState);
        stateMachine->addState(gainProgressingState);
        stateMachine->addState(gainCommittingState);
        stateMachine->addState(gainAbortingState);

        stateMachine->addState(panPendingState);
        stateMachine->addState(panProgressingState);
        stateMachine->addState(panCommittingState);
        stateMachine->addState(panAbortingState);

        stateMachine->addState(multiChannelPendingState);
        stateMachine->addState(multiChannelEditingState);
        stateMachine->addState(multiChannelFinishingState);

        stateMachine->setInitialState(idleState);
        stateMachine->start();

        idleState->addTransition(this, &MasterTrackViewModelContextData::muteTransactionWillStart, mutePendingState);
        mutePendingState->addTransition(this, &MasterTrackViewModelContextData::muteTransactionStarted, muteProgressingState);
        mutePendingState->addTransition(this, &MasterTrackViewModelContextData::muteTransactionNotStarted, idleState);
        muteProgressingState->addTransition(this, &MasterTrackViewModelContextData::muteTransactionWillCommit, muteCommittingState);
        muteProgressingState->addTransition(this, &MasterTrackViewModelContextData::muteTransactionWillAbort, muteAbortingState);
        muteCommittingState->addTransition(idleState);
        muteAbortingState->addTransition(idleState);

        idleState->addTransition(this, &MasterTrackViewModelContextData::gainTransactionWillStart, gainPendingState);
        gainPendingState->addTransition(this, &MasterTrackViewModelContextData::gainTransactionStarted, gainProgressingState);
        gainPendingState->addTransition(this, &MasterTrackViewModelContextData::gainTransactionNotStarted, idleState);
        gainProgressingState->addTransition(this, &MasterTrackViewModelContextData::gainTransactionWillCommit, gainCommittingState);
        gainProgressingState->addTransition(this, &MasterTrackViewModelContextData::gainTransactionWillAbort, gainAbortingState);
        gainCommittingState->addTransition(idleState);
        gainAbortingState->addTransition(idleState);

        idleState->addTransition(this, &MasterTrackViewModelContextData::panTransactionWillStart, panPendingState);
        panPendingState->addTransition(this, &MasterTrackViewModelContextData::panTransactionStarted, panProgressingState);
        panPendingState->addTransition(this, &MasterTrackViewModelContextData::panTransactionNotStarted, idleState);
        panProgressingState->addTransition(this, &MasterTrackViewModelContextData::panTransactionWillCommit, panCommittingState);
        panProgressingState->addTransition(this, &MasterTrackViewModelContextData::panTransactionWillAbort, panAbortingState);
        panCommittingState->addTransition(idleState);
        panAbortingState->addTransition(idleState);

        idleState->addTransition(this, &MasterTrackViewModelContextData::multiChannelTransactionWillStart, multiChannelPendingState);
        multiChannelPendingState->addTransition(this, &MasterTrackViewModelContextData::multiChannelTransactionStarted, multiChannelEditingState);
        multiChannelPendingState->addTransition(this, &MasterTrackViewModelContextData::multiChannelTransactionNotStarted, idleState);
        multiChannelEditingState->addTransition(this, &MasterTrackViewModelContextData::multiChannelTransactionWillFinish, multiChannelFinishingState);
        multiChannelFinishingState->addTransition(idleState);

        auto logEntered = [](const char *name) { qCInfo(lcMasterTrackViewModelContextData) << name << "entered"; };
        auto logExited = [](const char *name) { qCInfo(lcMasterTrackViewModelContextData) << name << "exited"; };

        connect(idleState, &QState::entered, this, [=] {
            logEntered("Idle state");
        });
        connect(idleState, &QState::exited, this, [=] {
            logExited("Idle state");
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

        connect(multiChannelPendingState, &QState::entered, this, [=, this] {
            logEntered("Multi-channel pending state");
            onMultiChannelPendingStateEntered();
        });
        connect(multiChannelPendingState, &QState::exited, this, [=] {
            logExited("Multi-channel pending state");
        });
        connect(multiChannelEditingState, &QState::entered, this, [=] {
            logEntered("Multi-channel editing state");
        });
        connect(multiChannelEditingState, &QState::exited, this, [=] {
            logExited("Multi-channel editing state");
        });
        connect(multiChannelFinishingState, &QState::entered, this, [=, this] {
            logEntered("Multi-channel finishing state");
            onMultiChannelFinishingStateEntered();
        });
        connect(multiChannelFinishingState, &QState::exited, this, [=] {
            logExited("Multi-channel finishing state");
        });
    }

    void MasterTrackViewModelContextData::init() {
        Q_Q(ProjectViewModelContext);
        document = q->windowHandle()->projectDocumentContext()->document();
        model = document->model();

        masterTrackListViewModel = new sflow::ListViewModel(q);
        masterTrackViewModel = new sflow::TrackViewModel(masterTrackListViewModel);
        masterTrackViewModel->setItemAction(sflow::TrackViewModel::EditMute | sflow::TrackViewModel::EditGain | sflow::TrackViewModel::EditPan |
                                            sflow::TrackViewModel::EditMultiChannelOutput);

        initStateMachine();
    }

    void MasterTrackViewModelContextData::bindMasterTrackViewModel() {
        connect(model, &dspx::Model::muteChanged, masterTrackViewModel, [=, this](bool mute) {
            if (masterTrackViewModel->isMute() == mute) {
                return;
            }
            masterTrackViewModel->setMute(mute);
        });
        connect(model, &dspx::Model::gainChanged, masterTrackViewModel, [=, this](double gain) {
            const double db = toDecibel(gain);
            if (qFuzzyCompare(masterTrackViewModel->gain(), db)) {
                return;
            }
            masterTrackViewModel->setGain(db);
        });
        connect(model, &dspx::Model::panChanged, masterTrackViewModel, [=, this](double pan) {
            if (qFuzzyCompare(masterTrackViewModel->pan(), pan)) {
                return;
            }
            masterTrackViewModel->setPan(pan);
        });
        connect(model, &dspx::Model::multiChannelOutputChanged, masterTrackViewModel, [this](bool enabled) {
            if (masterTrackViewModel->multiChannelOutput() == enabled) {
                return;
            }
            masterTrackViewModel->setMultiChannelOutput(enabled);
        });

        connect(masterTrackViewModel, &sflow::TrackViewModel::muteChanged, this, [=, this] {
            if (masterTrackViewModel->isMute() == model->mute()) {
                return;
            }
            if (!stateMachine->configuration().contains(muteProgressingState)) {
                masterTrackViewModel->setMute(model->mute());
                return;
            }
            model->setMute(masterTrackViewModel->isMute());
        });
        connect(masterTrackViewModel, &sflow::TrackViewModel::gainChanged, this, [=, this] {
            if (!stateMachine->configuration().contains(gainProgressingState)) {
                masterTrackViewModel->setGain(toDecibel(model->gain()));
                return;
            }
            model->setGain(toLinear(masterTrackViewModel->gain()));
            gainChanged = true;
        });
        connect(masterTrackViewModel, &sflow::TrackViewModel::panChanged, this, [=, this] {
            if (!stateMachine->configuration().contains(panProgressingState)) {
                masterTrackViewModel->setPan(model->pan());
                return;
            }
            model->setPan(masterTrackViewModel->pan());
            panChanged = true;
        });
        connect(masterTrackViewModel, &sflow::TrackViewModel::multiChannelOutputChanged, this, [this] {
            if (!stateMachine->configuration().contains(multiChannelEditingState)) {
                masterTrackViewModel->setMultiChannelOutput(model->multiChannelOutput());
            }
        });

        masterTrackViewModel->setName(tr("Master"));
        masterTrackViewModel->setMute(model->mute());
        masterTrackViewModel->setGain(toDecibel(model->gain()));
        masterTrackViewModel->setPan(model->pan());
        masterTrackViewModel->setMultiChannelOutput(model->multiChannelOutput());

        masterTrackListViewModel->insertItem(0, masterTrackViewModel);
    }

    sflow::TrackListInteractionController *MasterTrackViewModelContextData::createController(QObject *parent) {
        auto controller = new sflow::TrackListInteractionController(parent);
        controller->setClickSelectable(false);
        controller->setPrimarySceneInteraction(sflow::TrackListInteractionController::None);
        controller->setSecondarySceneInteraction(sflow::TrackListInteractionController::None);
        controller->setPrimarySelectInteraction(sflow::TrackListInteractionController::None);
        controller->setSecondarySelectInteraction(sflow::TrackListInteractionController::None);
        controller->setPrimaryItemInteraction(sflow::TrackListInteractionController::None);
        controller->setSecondaryItemInteraction(sflow::TrackListInteractionController::None);

        connect(controller, &sflow::TrackListInteractionController::muteEditingStarted, this, &MasterTrackViewModelContextData::muteTransactionWillStart);
        connect(controller, &sflow::TrackListInteractionController::muteEditingCommitted, this, &MasterTrackViewModelContextData::muteTransactionWillCommit);
        connect(controller, &sflow::TrackListInteractionController::muteEditingAborted, this, &MasterTrackViewModelContextData::muteTransactionWillAbort);

        connect(controller, &sflow::TrackListInteractionController::gainEditingStarted, this, [=, this](QQuickItem *, int) {
            Q_EMIT gainTransactionWillStart();
        });
        connect(controller, &sflow::TrackListInteractionController::gainEditingCommitted, this, [=, this](QQuickItem *, int) {
            Q_EMIT gainTransactionWillCommit();
        });
        connect(controller, &sflow::TrackListInteractionController::gainEditingAborted, this, [=, this](QQuickItem *, int) {
            Q_EMIT gainTransactionWillAbort();
        });

        connect(controller, &sflow::TrackListInteractionController::panEditingStarted, this, [=, this](QQuickItem *, int) {
            Q_EMIT panTransactionWillStart();
        });
        connect(controller, &sflow::TrackListInteractionController::panEditingCommitted, this, [=, this](QQuickItem *, int) {
            Q_EMIT panTransactionWillCommit();
        });
        connect(controller, &sflow::TrackListInteractionController::panEditingAborted, this, [=, this](QQuickItem *, int) {
            Q_EMIT panTransactionWillAbort();
        });

        connect(controller, &sflow::TrackListInteractionController::multiChannelOutputEditingStarted, this, [this](QQuickItem *, int) {
            Q_EMIT multiChannelTransactionWillStart();
        });
        connect(controller, &sflow::TrackListInteractionController::multiChannelOutputEditingFinished, this, [this](QQuickItem *, int) {
            Q_EMIT multiChannelTransactionWillFinish();
        });

        return controller;
    }

    void MasterTrackViewModelContextData::onMutePendingStateEntered() {
        muteTransactionId = document->transactionController()->beginTransaction();
        if (muteTransactionId != Core::TransactionController::TransactionId::Invalid) {
            initialMute = model->mute();
            Q_EMIT muteTransactionStarted();
        } else {
            qCWarning(lcMasterTrackViewModelContextData) << "Failed to change master track mute because the transaction could not start.";
            q_ptr->windowHandle()->sendOperationConflictNotification();
            Q_EMIT muteTransactionNotStarted();
        }
    }

    void MasterTrackViewModelContextData::onMuteCommittingStateEntered() {
        if (model->mute() == initialMute) {
            document->transactionController()->abortTransaction(muteTransactionId);
        } else {
            document->transactionController()->commitTransaction(muteTransactionId, tr("Editing master mute"));
        }
        muteTransactionId = {};
    }

    void MasterTrackViewModelContextData::onMuteAbortingStateEntered() {
        document->transactionController()->abortTransaction(muteTransactionId);
        muteTransactionId = {};
    }

    void MasterTrackViewModelContextData::onGainPendingStateEntered() {
        gainTransactionId = document->transactionController()->beginTransaction();
        if (gainTransactionId != Core::TransactionController::TransactionId::Invalid) {
            Q_EMIT gainTransactionStarted();
        } else {
            qCWarning(lcMasterTrackViewModelContextData) << "Failed to adjust master track gain because the transaction could not start.";
            q_ptr->windowHandle()->sendOperationConflictNotification();
            Q_EMIT gainTransactionNotStarted();
        }
    }

    void MasterTrackViewModelContextData::onGainCommittingStateEntered() {
        if (gainTransactionId == Core::TransactionController::TransactionId::Invalid) {
            return;
        }
        const double newLinear = toLinear(masterTrackViewModel->gain());
        if (!gainChanged) {
            document->transactionController()->abortTransaction(gainTransactionId);
        } else {
            model->setGain(newLinear);
            document->transactionController()->commitTransaction(gainTransactionId, tr("Adjusting master gain"));
        }
        gainTransactionId = {};
    }

    void MasterTrackViewModelContextData::onGainAbortingStateEntered() {
        document->transactionController()->abortTransaction(gainTransactionId);
        gainTransactionId = {};
    }

    void MasterTrackViewModelContextData::onPanPendingStateEntered() {
        panTransactionId = document->transactionController()->beginTransaction();
        if (panTransactionId != Core::TransactionController::TransactionId::Invalid) {
            Q_EMIT panTransactionStarted();
        } else {
            qCWarning(lcMasterTrackViewModelContextData) << "Failed to adjust master track pan because the transaction could not start.";
            q_ptr->windowHandle()->sendOperationConflictNotification();
            Q_EMIT panTransactionNotStarted();
        }
    }

    void MasterTrackViewModelContextData::onPanCommittingStateEntered() {
        if (panTransactionId == Core::TransactionController::TransactionId::Invalid) {
            return;
        }
        const double newPan = masterTrackViewModel->pan();
        if (!panChanged) {
            document->transactionController()->abortTransaction(panTransactionId);
        } else {
            model->setPan(newPan);
            document->transactionController()->commitTransaction(panTransactionId, tr("Adjusting master pan"));
        }
        panTransactionId = {};
    }

    void MasterTrackViewModelContextData::onPanAbortingStateEntered() {
        document->transactionController()->abortTransaction(panTransactionId);
        panTransactionId = {};
    }

    void MasterTrackViewModelContextData::onMultiChannelPendingStateEntered() {
        multiChannelTransactionId = document->transactionController()->beginTransaction();
        if (multiChannelTransactionId != Core::TransactionController::TransactionId::Invalid) {
            Q_EMIT multiChannelTransactionStarted();
        } else {
            qCWarning(lcMasterTrackViewModelContextData) << "Failed to change master track multichannel output because the transaction could not start.";
            q_ptr->windowHandle()->sendOperationConflictNotification();
            Q_EMIT multiChannelTransactionNotStarted();
        }
    }

    void MasterTrackViewModelContextData::onMultiChannelFinishingStateEntered() {
        if (multiChannelTransactionId == Core::TransactionController::TransactionId::Invalid) {
            return;
        }
        const bool newValue = masterTrackViewModel->multiChannelOutput();
        if (newValue == model->multiChannelOutput()) {
            document->transactionController()->abortTransaction(multiChannelTransactionId);
        } else {
            model->setMultiChannelOutput(newValue);
            document->transactionController()->commitTransaction(multiChannelTransactionId, tr("Editing master multi-channel output"));
        }
        multiChannelTransactionId = {};
    }

}
