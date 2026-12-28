// SPDX-FileCopyrightText: Team OpenVPI
// SPDX-License-Identifier: LGPL-3.0-or-later

#ifndef DIFFSCOPE_VISUALEDITOR_MASTERTRACKVIEWMODELCONTEXTDATA_P_H
#define DIFFSCOPE_VISUALEDITOR_MASTERTRACKVIEWMODELCONTEXTDATA_P_H

#include <QObject>

#include <transactional/TransactionController.h>
#include <visualeditor/ProjectViewModelContext.h>

class QState;
class QStateMachine;
class QQuickItem;

namespace DspxProject {
    class Document;
}

namespace dspx {
    class Model;
}

namespace sflow {
    class ListViewModel;
    class TrackListInteractionController;
    class TrackViewModel;
}

namespace VisualEditor {

    class MasterTrackViewModelContextData : public QObject {
        Q_OBJECT
        Q_DECLARE_PUBLIC(ProjectViewModelContext)
    public:
        ProjectViewModelContext *q_ptr{};

        DspxProject::Document *document{};
        dspx::Model *model{};

        sflow::ListViewModel *masterTrackListViewModel{};
        sflow::TrackViewModel *masterTrackViewModel{};

        QStateMachine *stateMachine{};
        QState *idleState{};

        QState *mutePendingState{};
        QState *muteProgressingState{};
        QState *muteCommittingState{};
        QState *muteAbortingState{};

        QState *gainPendingState{};
        QState *gainProgressingState{};
        QState *gainCommittingState{};
        QState *gainAbortingState{};

        QState *panPendingState{};
        QState *panProgressingState{};
        QState *panCommittingState{};
        QState *panAbortingState{};

        QState *multiChannelPendingState{};
        QState *multiChannelEditingState{};
        QState *multiChannelFinishingState{};

        Core::TransactionController::TransactionId muteTransactionId{};
        Core::TransactionController::TransactionId gainTransactionId{};
        Core::TransactionController::TransactionId panTransactionId{};
        Core::TransactionController::TransactionId multiChannelTransactionId{};

        bool initialMute{};
        bool gainChanged{false};
        bool panChanged{false};

        void init();
        void initStateMachine();
        void bindMasterTrackViewModel();
        sflow::TrackListInteractionController *createController(QObject *parent);

        void onMutePendingStateEntered();
        void onMuteCommittingStateEntered();
        void onMuteAbortingStateEntered();

        void onGainPendingStateEntered();
        void onGainCommittingStateEntered();
        void onGainAbortingStateEntered();

        void onPanPendingStateEntered();
        void onPanCommittingStateEntered();
        void onPanAbortingStateEntered();

        void onMultiChannelPendingStateEntered();
        void onMultiChannelFinishingStateEntered();

    Q_SIGNALS:
        void muteTransactionWillStart();
        void muteTransactionStarted();
        void muteTransactionNotStarted();
        void muteTransactionWillCommit();
        void muteTransactionWillAbort();

        void gainTransactionWillStart();
        void gainTransactionStarted();
        void gainTransactionNotStarted();
        void gainTransactionWillCommit();
        void gainTransactionWillAbort();

        void panTransactionWillStart();
        void panTransactionStarted();
        void panTransactionNotStarted();
        void panTransactionWillCommit();
        void panTransactionWillAbort();

        void multiChannelTransactionWillStart();
        void multiChannelTransactionStarted();
        void multiChannelTransactionNotStarted();
        void multiChannelTransactionWillFinish();
    };

}

#endif //DIFFSCOPE_VISUALEDITOR_MASTERTRACKVIEWMODELCONTEXTDATA_P_H
