// SPDX-FileCopyrightText: Team OpenVPI
// SPDX-License-Identifier: LGPL-3.0-or-later

#ifndef DIFFSCOPE_VISUALEDITOR_PARAMETEREDITORCONTEXT_P_H
#define DIFFSCOPE_VISUALEDITOR_PARAMETEREDITORCONTEXT_P_H

#include <visualeditor/ParameterEditorContext.h>

#include <array>
#include <limits>
#include <optional>

#include <QAbstractListModel>
#include <QHash>
#include <QList>
#include <QMap>
#include <QMetaObject>
#include <QPointer>
#include <QSet>
#include <QStringList>
#include <QVector>

#include <ScopicFlowCore/ParameterAnchorViewModel.h>

#include <dspxmodelORM/Parameter.h>

#include <transactional/TransactionController.h>

class QState;
class QStateMachine;

namespace DspxProject {
    class Document;
}

namespace dspx {
    class AnchorNode;
    class AnchorNodeSequence;
    class FreeParameterSelectionModel;
    class FreeValueDataArray;
    class Model;
    class ParameterMap;
    class SelectionModel;
}

namespace SingerCatalog {
    class ClipSingerIdProvider;
    class SingerRegistry;
}

namespace Core {
    class ProjectWindowInterface;
}

namespace sflow {
    class ParameterAnchorViewModel;
}

namespace VisualEditor {

    class AnchorParameterSelectionController;

    class ParameterDefinitionListModel : public QAbstractListModel {
        Q_OBJECT

    public:
        enum Role {
            ParameterIdRole = Qt::UserRole + 1,
            DisplayNameRole,
            SupportedRole,
            WarningRole,
            NoneRole,
            ParameterInfoRole,
        };

        struct Entry {
            QString parameterId;
            QString displayName;
            SingerCatalog::ParameterInfo parameterInfo;
            bool supported{};
            bool none{};
        };

        explicit ParameterDefinitionListModel(QObject *parent = nullptr);

        int rowCount(const QModelIndex &parent = {}) const override;
        QVariant data(const QModelIndex &index, int role) const override;
        QHash<int, QByteArray> roleNames() const override;

        void setEntries(QList<Entry> entries);
        const QList<Entry> &entries() const;
        const Entry *find(const QString &parameterId) const;

    private:
        QList<Entry> m_entries;
    };

    class ParameterViewModelBindingPrivate : public QObject {
        Q_OBJECT
        Q_DECLARE_PUBLIC(ParameterViewModelBinding)

    public:
        enum Operation {
            NoOperation,
            FreeEditing,
            AnchorInsertion,
            AnchorMoving,
            AnchorDeletion,
            AnchorConversion,
        };

        struct OperationStates {
            QState *pending{};
            QState *progressing{};
            QState *committing{};
            QState *aborting{};
        };

        explicit ParameterViewModelBindingPrivate(ParameterViewModelBinding *q, bool editable);

        static ParameterViewModelBinding *create(QObject *parent, bool editable);
        static ParameterViewModelBindingPrivate *get(ParameterViewModelBinding *q);

        ParameterViewModelBinding *q_ptr{};
        bool editable{};
        DspxProject::Document *document{};
        Core::ProjectWindowInterface *windowHandle{};
        dspx::Model *model{};
        dspx::SelectionModel *selectionModel{};
        dspx::FreeParameterSelectionModel *freeSelectionModel{};
        QPointer<dspx::SingingClip> singingClip;
        QPointer<dspx::Parameter> parameter;
        QString parameterId;
        SingerCatalog::ParameterInfo parameterInfo;
        bool supported{};

        sflow::FreeParameterViewModel *original{};
        sflow::FreeParameterViewModel *freeEdited{};
        sflow::FreeParameterViewModel *freeTransform{};
        sflow::AnchorParameterViewModel *anchorEdited{};
        sflow::AnchorParameterViewModel *anchorTransform{};
        sflow::ParameterRangeSelectionViewModel *freeSelection{};
        sflow::ParameterRangeSelectionViewModel *transformFreeSelection{};
        AnchorParameterSelectionController *anchorSelectionController{};
        AnchorParameterSelectionController *transformAnchorSelectionController{};
        sflow::ParameterEditorInteractionController *interactionController{};
        sflow::ParameterEditorInteractionController *transformInteractionController{};

        QHash<dspx::AnchorNode *, sflow::ParameterAnchorViewModel *> anchorViewItems;
        QHash<sflow::ParameterAnchorViewModel *, dspx::AnchorNode *> anchorDocumentItems;
        QHash<dspx::AnchorNode *, sflow::ParameterAnchorViewModel *> transformAnchorViewItems;
        QHash<sflow::ParameterAnchorViewModel *, dspx::AnchorNode *> transformAnchorDocumentItems;
        QSet<sflow::ParameterAnchorViewModel *> dirtyAnchors;
        QSet<sflow::ParameterAnchorViewModel *> insertedAnchors;
        QSet<sflow::ParameterAnchorViewModel *> removedAnchorViews;
        QSet<dspx::AnchorNode *> removedAnchors;
        QSet<sflow::ParameterAnchorViewModel *> pendingSelectedAnchors;
        QPointer<sflow::ParameterAnchorViewModel> pendingCurrentAnchor;
        int freeDirtyFirst{std::numeric_limits<int>::max()};
        int freeDirtyLast{-1};
        bool updatingView{};
        bool updatingDocument{};
        bool updatingSelection{};
        bool freeRangeSelecting{};
        bool creatingParameter{};

        QVector<QMetaObject::Connection> parameterConnections;
        QVector<QMetaObject::Connection> targetConnections;

        QStateMachine *stateMachine{};
        QState *idleState{};
        std::array<OperationStates, 5> operationStates{};
        Operation currentOperation{NoOperation};
        bool currentOperationTransforms{};
        Core::TransactionController::TransactionId transactionId{};

        void initialize(DspxProject::Document *document, Core::ProjectWindowInterface *windowHandle);
        void initializeStateMachine();
        void initializeController();
        bool matchesFreeSelection(bool transform) const;
        void synchronizeFreeSelection();
        void setTarget(dspx::SingingClip *clip, const QString &id,
                       const SingerCatalog::ParameterInfo &info, bool isSupported);
        void abortActiveEdit();
        void updateControllerDefinition();

        void bindParameter(dspx::Parameter *newParameter);
        void unbindParameter();
        void reloadFromDocument();
        void clearViewModels();
        void bindFreeArray(dspx::FreeValueDataArray *array, sflow::FreeParameterViewModel *viewModel);
        void bindAnchorSequence(dspx::AnchorNodeSequence *sequence,
                                sflow::AnchorParameterViewModel *viewModel, bool edited);
        void bindAnchor(dspx::AnchorNode *item, sflow::AnchorParameterViewModel *viewModel, bool edited,
                        sflow::ParameterAnchorViewModel *existingViewItem = nullptr);
        void unbindAnchor(dspx::AnchorNode *item, sflow::AnchorParameterViewModel *viewModel, bool edited);

        SingerCatalog::ParameterInfo conversionInfo(bool transform) const;
        QList<QVariant> valuesFromDspx(const QList<QVariant> &values) const;
        QList<QVariant> valuesToDspx(const QList<QVariant> &values, bool transform = false) const;
        double canonicalValue(double value, bool transform = false) const;
        static sflow::ParameterAnchorViewModel::InterpolationMode toViewInterpolation(int mode);
        static int toDocumentInterpolation(sflow::ParameterAnchorViewModel::InterpolationMode mode);

        void startOperation(Operation operation, bool transform = false);
        void commitOperation(Operation operation, bool transform = false);
        void abortOperation(Operation operation, bool transform = false);
        void enterPending(Operation operation);
        void enterCommitting(Operation operation);
        void enterAborting(Operation operation);
        bool commitChanges();
        dspx::Parameter *createParameter();
        bool commitFreeChanges();
        bool commitAnchorChanges();
        bool hasChanges() const;
        void resetDirtyState();

        void emitWillStart(Operation operation);
        void emitStarted(Operation operation);
        void emitNotStarted(Operation operation);
        void emitWillCommit(Operation operation);
        void emitWillAbort(Operation operation);

    Q_SIGNALS:
        void freeWillStart();
        void freeStarted();
        void freeNotStarted();
        void freeWillCommit();
        void freeWillAbort();
        void insertionWillStart();
        void insertionStarted();
        void insertionNotStarted();
        void insertionWillCommit();
        void insertionWillAbort();
        void movingWillStart();
        void movingStarted();
        void movingNotStarted();
        void movingWillCommit();
        void movingWillAbort();
        void deletionWillStart();
        void deletionStarted();
        void deletionNotStarted();
        void deletionWillCommit();
        void deletionWillAbort();
        void conversionWillStart();
        void conversionStarted();
        void conversionNotStarted();
        void conversionWillCommit();
        void conversionWillAbort();
    };

    class ParameterEditorContextPrivate {
        Q_DECLARE_PUBLIC(ParameterEditorContext)

    public:
        struct ParameterSelection {
            QString editingParameterId;
            QString referenceParameterId;
        };

        static ParameterEditorContextPrivate *get(ParameterEditorContext *q);

        ParameterEditorContext *q_ptr{};
        ProjectViewModelContext *projectContext{};
        DspxProject::Document *document{};
        SingerCatalog::SingerRegistry *registry{};
        SingerCatalog::ClipSingerIdProvider *singerIdProvider{};
        QPointer<dspx::SingingClip> singingClip;
        std::optional<QString> rowArchitecture;
        QMap<QString, QList<ParameterSelection>> parameterSelections;

        ParameterDefinitionListModel *parameterModel{};
        ParameterViewModelBinding *pitchBinding{};
        sflow::FreeParameterViewModel *pitchMovePreview{};
        bool showPitchMovePreview{};
        QList<ParameterEditorRow *> rows;
        int currentRowIndex{};
        bool transformEditing{};

        QVector<QMetaObject::Connection> clipConnections;

        void initialize();
        void setSingingClip(dspx::SingingClip *clip);
        void reconnectClip();
        void reconnectSources();
        QStringList supportedParameters() const;
        QList<ParameterSelection> rowParameterSelections() const;
        void refreshParameters();
        void applyParameterSelections(QList<ParameterSelection> selections);
        void refreshBindings();
        void refreshRowBindings(ParameterEditorRow *row);
        void clearParameterSelection();
        const ParameterDefinitionListModel::Entry *entry(const QString &parameterId) const;
        QString displayName(const QString &parameterId, const QString &remembered) const;

        ParameterEditorRow *createRow();
        QString automaticParameterId(const QSet<QString> &used) const;
        ParameterEditorRow *currentRow() const;
        void activateRow(ParameterEditorRow *row);
        void updateRowDisplayNames(ParameterEditorRow *row);
        void refreshRowSelection(ParameterEditorRow *row);
        void setRowEditingParameterId(ParameterEditorRow *row, const QString &parameterId);
        void setRowReferenceParameterId(ParameterEditorRow *row, const QString &parameterId);
        void swapRowParameters(ParameterEditorRow *row);
    };
}

#endif // DIFFSCOPE_VISUALEDITOR_PARAMETEREDITORCONTEXT_P_H
