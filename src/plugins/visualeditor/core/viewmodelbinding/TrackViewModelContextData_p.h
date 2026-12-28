// SPDX-FileCopyrightText: Team OpenVPI
// SPDX-License-Identifier: LGPL-3.0-or-later

#ifndef DIFFSCOPE_VISUALEDITOR_TRACKVIEWMODELCONTEXTDATA_P_H
#define DIFFSCOPE_VISUALEDITOR_TRACKVIEWMODELCONTEXTDATA_P_H

#include <QColor>
#include <QHash>
#include <QObject>
#include <QSet>

#include <transactional/TransactionController.h>
#include <visualeditor/ProjectViewModelContext.h>

class QState;
class QStateMachine;
class QQuickItem;

namespace DspxProject {
    class Document;
}

namespace dspx {
    class Track;
    class TrackList;
    class TrackSelectionModel;
}

namespace sflow {
    class ListViewModel;
    class TrackListInteractionController;
    class TrackViewModel;
}

namespace Core {
    class TrackColorSchema;
}

namespace VisualEditor {

    class TrackSelectionController;

    class TrackViewModelContextData : public QObject {
        Q_OBJECT
        Q_DECLARE_PUBLIC(ProjectViewModelContext)
    public:
        ProjectViewModelContext *q_ptr;

        DspxProject::Document *document;
        dspx::TrackList *trackList;
        dspx::TrackSelectionModel *trackSelectionModel;

        Core::TrackColorSchema *trackColorSchema{};

        sflow::ListViewModel *trackListViewModel;
        TrackSelectionController *trackSelectionController;

        QHash<dspx::Track *, sflow::TrackViewModel *> trackViewItemMap;
        QHash<sflow::TrackViewModel *, dspx::Track *> trackDocumentItemMap;

        QStateMachine *stateMachine;
        QState *idleState;
        QState *rubberBandDraggingState;

        QState *movePendingState;
        QState *moveProcessingState;
        QState *moveCommittingState;
        QState *moveAbortingState;

        QState *mutePendingState;
        QState *muteProgressingState;
        QState *muteCommittingState;
        QState *muteAbortingState;

        QState *soloPendingState;
        QState *soloProgressingState;
        QState *soloCommittingState;
        QState *soloAbortingState;

        QState *namePendingState;
        QState *nameProgressingState;
        QState *nameCommittingState;
        QState *nameAbortingState;

        QState *gainPendingState;
        QState *gainProgressingState;
        QState *gainCommittingState;
        QState *gainAbortingState;

        QState *panPendingState;
        QState *panProgressingState;
        QState *panCommittingState;
        QState *panAbortingState;

        QState *heightPendingState;
        QState *heightEditingState;
        QState *heightFinishingState;

        Core::TransactionController::TransactionId moveTransactionId{};
        Core::TransactionController::TransactionId muteTransactionId{};
        Core::TransactionController::TransactionId soloTransactionId{};
        Core::TransactionController::TransactionId nameTransactionId{};
        Core::TransactionController::TransactionId gainTransactionId{};
        Core::TransactionController::TransactionId panTransactionId{};
        Core::TransactionController::TransactionId heightTransactionId{};

        dspx::Track *targetTrack{};
        QSet<dspx::Track *> toggledTracks;
        bool moveChanged{false};
        bool gainChanged{false};
        bool panChanged{false};

        void init();
        void initStateMachine();
        void bindTrackListViewModel();
        void bindTrackDocumentItem(int index, dspx::Track *item);
        void unbindTrackDocumentItem(int index, dspx::Track *item);
        sflow::TrackListInteractionController *createController(QObject *parent);

        void onItemColorIndicatorClicked(QQuickItem *trackListItem, int index);

        QColor trackColorForId(int colorId) const;
        void applyTrackColors(sflow::TrackViewModel *viewItem, int colorId) const;
        void updateAllTrackColors();

        void selectAllClipsOnTrack(int index);

        void onMovePendingStateEntered();
        void onMoveCommittingStateEntered();
        void onMoveAbortingStateEntered();

        void onMutePendingStateEntered();
        void onMuteCommittingStateEntered();
        void onMuteAbortingStateEntered();

        void onSoloPendingStateEntered();
        void onSoloCommittingStateEntered();
        void onSoloAbortingStateEntered();

        void onNamePendingStateEntered();
        void onNameCommittingStateEntered();
        void onNameAbortingStateEntered();

        void onGainPendingStateEntered();
        void onGainCommittingStateEntered();
        void onGainAbortingStateEntered();

        void onPanPendingStateEntered();
        void onPanCommittingStateEntered();
        void onPanAbortingStateEntered();

        void onHeightPendingStateEntered();
        void onHeightFinishingStateEntered();

    Q_SIGNALS:
        void rubberBandDragWillStart();
        void rubberBandDragWillFinish();

        void moveTransactionWillStart();
        void moveTransactionStarted();
        void moveTransactionNotStarted();
        void moveTransactionWillCommit();
        void moveTransactionWillAbort();

        void muteTransactionWillStart();
        void muteTransactionStarted();
        void muteTransactionNotStarted();
        void muteTransactionWillCommit();
        void muteTransactionWillAbort();

        void soloTransactionWillStart();
        void soloTransactionStarted();
        void soloTransactionNotStarted();
        void soloTransactionWillCommit();
        void soloTransactionWillAbort();

        void nameTransactionWillStart();
        void nameTransactionStarted();
        void nameTransactionNotStarted();
        void nameTransactionWillCommit();
        void nameTransactionWillAbort();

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

        void heightTransactionWillStart();
        void heightTransactionStarted();
        void heightTransactionNotStarted();
        void heightTransactionWillFinish();
    };

}

#endif //DIFFSCOPE_VISUALEDITOR_TRACKVIEWMODELCONTEXTDATA_P_H
