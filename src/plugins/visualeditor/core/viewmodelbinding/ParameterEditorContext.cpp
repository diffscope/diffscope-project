// SPDX-FileCopyrightText: Team OpenVPI
// SPDX-License-Identifier: LGPL-3.0-or-later

#include "ParameterEditorContext.h"
#include "ParameterEditorContext_p.h"

#include <algorithm>
#include <cmath>
#include <utility>

#include <QLoggingCategory>
#include <QMetaType>
#include <QScopedValueRollback>
#include <QSignalBlocker>
#include <QState>
#include <QStateMachine>
#include <QVariantMap>

#include <ScopicFlowCore/AnchorParameterViewModel.h>
#include <ScopicFlowCore/FreeParameterViewModel.h>
#include <ScopicFlowCore/ParameterEditorInteractionController.h>
#include <ScopicFlowCore/ParameterRangeSelectionViewModel.h>
#include <ScopicFlowCore/SelectionController.h>

#include <dspxmodelORM/AnchorNode.h>
#include <dspxmodelORM/AnchorNodeSequence.h>
#include <dspxmodelORM/FreeValueDataArray.h>
#include <dspxmodelORM/Model.h>
#include <dspxmodelORM/NoteSequence.h>
#include <dspxmodelORM/ParameterMap.h>
#include <dspxmodelORM/SingingClip.h>
#include <dspxmodelSelectionModel/AnchorNodeSelectionModel.h>
#include <dspxmodelSelectionModel/FreeParameterSelectionModel.h>
#include <dspxmodelSelectionModel/NoteSelectionModel.h>
#include <dspxmodelSelectionModel/SelectionModel.h>

#include <coreplugin/CoreInterface.h>
#include <dspxproject/Document.h>
#include <dspxproject/ProjectDocumentContext.h>
#include <coreplugin/ProjectWindowInterface.h>
#include <singercatalog/ClipSingerIdProvider.h>
#include <singercatalog/SingerRegistry.h>

#include <visualeditor/ParameterEditorRow.h>
#include <visualeditor/ProjectViewModelContext.h>
#include <visualeditor/internal/EditorPreference.h>
#include <visualeditor/private/ParameterEditorRow_p.h>

namespace VisualEditor {

    Q_STATIC_LOGGING_CATEGORY(lcParameterEditorContext, "diffscope.visualeditor.parametereditorcontext")

    namespace {

        void disconnectAll(QVector<QMetaObject::Connection> &connections) {
            for (const auto &connection : std::as_const(connections))
                QObject::disconnect(connection);
            connections.clear();
        }

        const char *operationName(ParameterViewModelBindingPrivate::Operation operation) {
            switch (operation) {
                case ParameterViewModelBindingPrivate::FreeEditing:
                    return "free editing";
                case ParameterViewModelBindingPrivate::AnchorInsertion:
                    return "anchor insertion";
                case ParameterViewModelBindingPrivate::AnchorMoving:
                    return "anchor moving";
                case ParameterViewModelBindingPrivate::AnchorDeletion:
                    return "anchor deletion";
                case ParameterViewModelBindingPrivate::AnchorConversion:
                    return "anchor conversion";
                case ParameterViewModelBindingPrivate::NoOperation:
                default:
                    return "none";
            }
        }

    }

    class AnchorParameterSelectionController : public sflow::SelectionController {
    public:
        explicit AnchorParameterSelectionController(ParameterViewModelBindingPrivate *binding,
                                                    bool transform,
                                                    QObject *parent = nullptr)
            : SelectionController(parent), m_binding(binding), m_transform(transform) {
        }

        QObjectList getSelectedItems() const override {
            QObjectList result;
            if (!m_binding->selectionModel)
                return result;
            const auto &viewItems = m_transform ? m_binding->transformAnchorViewItems
                                                : m_binding->anchorViewItems;
            auto *viewModel = m_transform ? m_binding->anchorTransform : m_binding->anchorEdited;
            for (auto *item : m_binding->selectionModel->anchorNodeSelectionModel()->selectedItems()) {
                if (auto *viewItem = viewItems.value(item))
                    result.append(viewItem);
            }
            for (auto *viewItem : m_binding->pendingSelectedAnchors) {
                if (viewItem->anchorParameterViewModel() == viewModel && !result.contains(viewItem))
                    result.append(viewItem);
            }
            return result;
        }

        QObjectList getItemsBetween(QObject *startItem, QObject *endItem) const override {
            auto *start = qobject_cast<sflow::ParameterAnchorViewModel *>(startItem);
            auto *end = qobject_cast<sflow::ParameterAnchorViewModel *>(endItem);
            auto *viewModel = m_transform ? m_binding->anchorTransform : m_binding->anchorEdited;
            if (!start || !end || !viewModel)
                return {};
            const int first = qMin(start->position(), end->position());
            const int last = qMax(start->position(), end->position());
            return viewModel->slice(first, last - first + 1);
        }

        void select(QObject *item, SelectionCommand command) override {
            if (!m_binding->selectionModel)
                return;
            auto *viewItem = qobject_cast<sflow::ParameterAnchorViewModel *>(item);
            const auto documentCommand = dspx::SelectionModel::SelectionCommand(int(command));
            auto *container = m_binding->parameter
                ? (m_transform ? m_binding->parameter->anchorTransform()
                               : m_binding->parameter->anchorEdited())
                : nullptr;
            auto &documentItems = m_transform ? m_binding->transformAnchorDocumentItems
                                              : m_binding->anchorDocumentItems;

            if (command.testFlag(ClearPreviousSelection)) {
                for (auto *pending : std::as_const(m_binding->pendingSelectedAnchors))
                    pending->setSelected(false);
                m_binding->pendingSelectedAnchors.clear();
                if (viewItem && !documentItems.contains(viewItem)) {
                    m_binding->selectionModel->select(nullptr,
                        dspx::SelectionModel::ClearPreviousSelection,
                        dspx::SelectionModel::ST_AnchorNode, container);
                }
            }

            if (!viewItem) {
                if (command.testFlag(SetCurrentItem))
                    m_binding->pendingCurrentAnchor = nullptr;
                m_binding->selectionModel->select(nullptr, documentCommand,
                                                  dspx::SelectionModel::ST_AnchorNode, container);
                return;
            }

            if (auto *documentItem = documentItems.value(viewItem)) {
                if (command.testFlag(SetCurrentItem))
                    m_binding->pendingCurrentAnchor = nullptr;
                m_binding->selectionModel->select(documentItem, documentCommand,
                                                  dspx::SelectionModel::ST_AnchorNode, container);
                return;
            }

            if (command.testFlag(SetCurrentItem)) {
                m_binding->pendingCurrentAnchor = viewItem;
                Q_EMIT currentItemChanged();
            }

            const bool toggle = command.testFlag(Select) && command.testFlag(Deselect);
            const bool shouldSelect = toggle
                ? !m_binding->pendingSelectedAnchors.contains(viewItem)
                : command.testFlag(Select);
            if (!shouldSelect) {
                m_binding->pendingSelectedAnchors.remove(viewItem);
                viewItem->setSelected(false);
            } else {
                m_binding->pendingSelectedAnchors.insert(viewItem);
                viewItem->setSelected(true);
            }
        }

        QObject *currentItem() const override {
            if (!m_binding->selectionModel)
                return nullptr;
            auto *viewModel = m_transform ? m_binding->anchorTransform : m_binding->anchorEdited;
            if (m_binding->pendingCurrentAnchor &&
                m_binding->pendingCurrentAnchor->anchorParameterViewModel() == viewModel) {
                return m_binding->pendingCurrentAnchor;
            }
            const auto &viewItems = m_transform ? m_binding->transformAnchorViewItems
                                                : m_binding->anchorViewItems;
            return viewItems.value(
                m_binding->selectionModel->anchorNodeSelectionModel()->currentItem());
        }

        bool editScopeFocused() const override {
            if (!m_binding->selectionModel || !m_binding->parameter)
                return false;
            auto *anchorSelection = m_binding->selectionModel->anchorNodeSelectionModel();
            auto *container = m_transform ? m_binding->parameter->anchorTransform()
                                          : m_binding->parameter->anchorEdited();
            return m_binding->selectionModel->selectionType() == dspx::SelectionModel::ST_AnchorNode &&
                   anchorSelection->anchorNodeSequenceWithSelectedItems() == container;
        }

        void notifyCurrentItemChanged() { Q_EMIT currentItemChanged(); }
        void notifyEditScopeFocusedChanged() { Q_EMIT editScopeFocusedChanged(); }

    private:
        ParameterViewModelBindingPrivate *m_binding;
        bool m_transform{};
    };

    ParameterDefinitionListModel::ParameterDefinitionListModel(QObject *parent)
        : QAbstractListModel(parent) {
    }

    int ParameterDefinitionListModel::rowCount(const QModelIndex &parent) const {
        return parent.isValid() ? 0 : m_entries.size();
    }

    QVariant ParameterDefinitionListModel::data(const QModelIndex &index, int role) const {
        if (!index.isValid() || index.row() < 0 || index.row() >= m_entries.size())
            return {};
        const auto &entry = m_entries.at(index.row());
        switch (role) {
            case Qt::DisplayRole:
            case DisplayNameRole:
                return entry.displayName;
            case ParameterIdRole:
                return entry.parameterId;
            case SupportedRole:
                return entry.supported;
            case WarningRole:
                return !entry.none && !entry.supported;
            case NoneRole:
                return entry.none;
            case ParameterInfoRole:
                return QVariant::fromValue(entry.parameterInfo);
            default:
                return {};
        }
    }

    QHash<int, QByteArray> ParameterDefinitionListModel::roleNames() const {
        return {
            {ParameterIdRole, "parameterId"},
            {DisplayNameRole, "displayName"},
            {SupportedRole, "supported"},
            {WarningRole, "warning"},
            {NoneRole, "isNone"},
            {ParameterInfoRole, "parameterInfo"},
        };
    }

    void ParameterDefinitionListModel::setEntries(QList<Entry> entries) {
        beginResetModel();
        m_entries = std::move(entries);
        endResetModel();
    }

    const QList<ParameterDefinitionListModel::Entry> &ParameterDefinitionListModel::entries() const {
        return m_entries;
    }

    const ParameterDefinitionListModel::Entry *ParameterDefinitionListModel::find(const QString &parameterId) const {
        const auto it = std::find_if(m_entries.cbegin(), m_entries.cend(), [&parameterId](const Entry &entry) {
            return entry.parameterId == parameterId;
        });
        return it == m_entries.cend() ? nullptr : &*it;
    }

    ParameterViewModelBindingPrivate::ParameterViewModelBindingPrivate(ParameterViewModelBinding *q,
                                                                       bool editable_)
        : QObject(), q_ptr(q), editable(editable_) {
    }

    void ParameterViewModelBindingPrivate::initialize(DspxProject::Document *document_, Core::ProjectWindowInterface *windowHandle_) {
        document = document_;
        windowHandle = windowHandle_;
        model = document->model();
        selectionModel = document->selectionModel();
        freeSelectionModel = selectionModel->freeParameterSelectionModel();

        original = new sflow::FreeParameterViewModel(q_ptr);
        freeEdited = new sflow::FreeParameterViewModel(q_ptr);
        freeTransform = new sflow::FreeParameterViewModel(q_ptr);
        anchorEdited = new sflow::AnchorParameterViewModel(q_ptr);
        anchorTransform = new sflow::AnchorParameterViewModel(q_ptr);
        freeSelection = new sflow::ParameterRangeSelectionViewModel(q_ptr);
        transformFreeSelection = new sflow::ParameterRangeSelectionViewModel(q_ptr);
        anchorSelectionController = new AnchorParameterSelectionController(this, false, q_ptr);
        transformAnchorSelectionController = new AnchorParameterSelectionController(this, true, q_ptr);
        interactionController = new sflow::ParameterEditorInteractionController(q_ptr);
        transformInteractionController = new sflow::ParameterEditorInteractionController(q_ptr);

        initializeStateMachine();
        initializeController();

        if (editable) {
            connect(freeEdited, &sflow::FreeParameterViewModel::spliced, this,
                [this](int index, int removeCount, const QList<QVariant> &values) {
                    if (updatingView)
                        return;
                    const bool progressing = currentOperation == FreeEditing &&
                        !currentOperationTransforms;
                    if (!progressing) {
                        updatingView = true;
                        if (parameter) {
                            auto *array = parameter->freeEdited();
                            freeEdited->splice(index, values.size(),
                                valuesFromDspx(array->slice(index, removeCount)));
                        } else {
                            freeEdited->splice(0, freeEdited->size(), {});
                        }
                        updatingView = false;
                        return;
                    }
                    freeDirtyFirst = qMin(freeDirtyFirst, index);
                    freeDirtyLast = qMax(freeDirtyLast,
                        index + qMax(removeCount, values.size()));
                });
            connect(freeTransform, &sflow::FreeParameterViewModel::spliced, this,
                [this](int index, int removeCount, const QList<QVariant> &values) {
                    if (updatingView)
                        return;
                    const bool progressing = currentOperation == FreeEditing &&
                        currentOperationTransforms;
                    if (!progressing) {
                        updatingView = true;
                        if (parameter) {
                            auto *array = parameter->freeTransform();
                            freeTransform->splice(index, values.size(),
                                valuesFromDspx(array->slice(index, removeCount)));
                        } else {
                            freeTransform->splice(0, freeTransform->size(), {});
                        }
                        updatingView = false;
                        return;
                    }
                    freeDirtyFirst = qMin(freeDirtyFirst, index);
                    freeDirtyLast = qMax(freeDirtyLast,
                        index + qMax(removeCount, values.size()));
                });
            connect(anchorEdited, &sflow::AnchorParameterViewModel::itemUpdated, this,
                [this](sflow::ParameterAnchorViewModel *item) {
                    if (updatingView)
                        return;
                    const bool progressing = currentOperation != NoOperation;
                    if (progressing && !currentOperationTransforms) {
                        dirtyAnchors.insert(item);
                    } else if (auto *documentItem = anchorDocumentItems.value(item)) {
                        updatingView = true;
                        item->setPosition(documentItem->x());
                        item->setValue(SingerCatalog::ParameterInfo::fromDspxModelValue(documentItem->y()));
                        item->setInterpolationMode(toViewInterpolation(documentItem->interpolationMode()));
                        updatingView = false;
                    }
                });
            connect(anchorTransform, &sflow::AnchorParameterViewModel::itemUpdated, this,
                [this](sflow::ParameterAnchorViewModel *item) {
                    if (updatingView)
                        return;
                    const bool progressing = currentOperation != NoOperation && currentOperationTransforms;
                    if (progressing) {
                        dirtyAnchors.insert(item);
                    } else if (auto *documentItem = transformAnchorDocumentItems.value(item)) {
                        updatingView = true;
                        item->setPosition(documentItem->x());
                        item->setValue(SingerCatalog::ParameterInfo::fromDspxModelValue(documentItem->y()));
                        item->setInterpolationMode(toViewInterpolation(documentItem->interpolationMode()));
                        updatingView = false;
                    }
                });
            connect(anchorEdited, &sflow::AnchorParameterViewModel::itemInserted, this,
                [this](sflow::ParameterAnchorViewModel *item) {
                    removedAnchorViews.remove(item);
                    if (!updatingView && !anchorDocumentItems.contains(item))
                        insertedAnchors.insert(item);
                });
            connect(anchorTransform, &sflow::AnchorParameterViewModel::itemInserted, this,
                [this](sflow::ParameterAnchorViewModel *item) {
                    removedAnchorViews.remove(item);
                    if (!updatingView && !transformAnchorDocumentItems.contains(item))
                        insertedAnchors.insert(item);
                });
            connect(anchorEdited, &sflow::AnchorParameterViewModel::itemRemoved, this,
                [this](sflow::ParameterAnchorViewModel *item) {
                    if (updatingView)
                        return;
                    removedAnchorViews.insert(item);
                    if (auto *documentItem = anchorDocumentItems.take(item)) {
                        anchorViewItems.remove(documentItem);
                        removedAnchors.insert(documentItem);
                    } else {
                        insertedAnchors.remove(item);
                    }
                    dirtyAnchors.remove(item);
                    pendingSelectedAnchors.remove(item);
                    if (pendingCurrentAnchor == item)
                        pendingCurrentAnchor = nullptr;
                });
            connect(anchorTransform, &sflow::AnchorParameterViewModel::itemRemoved, this,
                [this](sflow::ParameterAnchorViewModel *item) {
                    if (updatingView)
                        return;
                    removedAnchorViews.insert(item);
                    if (auto *documentItem = transformAnchorDocumentItems.take(item)) {
                        transformAnchorViewItems.remove(documentItem);
                        removedAnchors.insert(documentItem);
                    } else {
                        insertedAnchors.remove(item);
                    }
                    dirtyAnchors.remove(item);
                    pendingSelectedAnchors.remove(item);
                    if (pendingCurrentAnchor == item)
                        pendingCurrentAnchor = nullptr;
                });
        }

        auto *anchorSelection = selectionModel->anchorNodeSelectionModel();
        connect(anchorSelection, &dspx::AnchorNodeSelectionModel::itemSelected, this,
                [this](dspx::AnchorNode *item, bool selected) {
            if (auto *viewItem = anchorViewItems.value(item)) {
                updatingSelection = true;
                viewItem->setSelected(selected);
                updatingSelection = false;
            }
            if (auto *viewItem = transformAnchorViewItems.value(item)) {
                updatingSelection = true;
                viewItem->setSelected(selected);
                updatingSelection = false;
            }
        });
        connect(anchorSelection, &dspx::AnchorNodeSelectionModel::currentItemChanged,
                anchorSelectionController, &AnchorParameterSelectionController::notifyCurrentItemChanged);
        connect(anchorSelection, &dspx::AnchorNodeSelectionModel::anchorNodeSequenceWithSelectedItemsChanged,
                anchorSelectionController, &AnchorParameterSelectionController::notifyEditScopeFocusedChanged);
        connect(selectionModel, &dspx::SelectionModel::selectionTypeChanged,
                anchorSelectionController, &AnchorParameterSelectionController::notifyEditScopeFocusedChanged);
        connect(anchorSelection, &dspx::AnchorNodeSelectionModel::currentItemChanged,
                transformAnchorSelectionController, &AnchorParameterSelectionController::notifyCurrentItemChanged);
        connect(anchorSelection, &dspx::AnchorNodeSelectionModel::anchorNodeSequenceWithSelectedItemsChanged,
                transformAnchorSelectionController, &AnchorParameterSelectionController::notifyEditScopeFocusedChanged);
        connect(selectionModel, &dspx::SelectionModel::selectionTypeChanged,
                transformAnchorSelectionController, &AnchorParameterSelectionController::notifyEditScopeFocusedChanged);

        connect(freeSelectionModel, &dspx::FreeParameterSelectionModel::contextChanged,
                this, &ParameterViewModelBindingPrivate::synchronizeFreeSelection);
        connect(freeSelectionModel, &dspx::FreeParameterSelectionModel::rangeChanged,
                this, &ParameterViewModelBindingPrivate::synchronizeFreeSelection);
    }

    bool ParameterViewModelBindingPrivate::matchesFreeSelection(bool transform) const {
        return singingClip && freeSelectionModel->singingClip() == singingClip &&
               freeSelectionModel->parameterId() == parameterId &&
               freeSelectionModel->role() == (transform ? dspx::FreeValueDataArray::Transform : dspx::FreeValueDataArray::Edited);
    }

    void ParameterViewModelBindingPrivate::synchronizeFreeSelection() {
        if (!editable) {
            return;
        }
        const QScopedValueRollback guard(updatingSelection, true);
        const auto update = [this](sflow::ParameterRangeSelectionViewModel *view, bool transform) {
            if (matchesFreeSelection(transform) && freeSelectionModel->hasSelection()) {
                view->setRange(freeSelectionModel->start(), freeSelectionModel->end());
            } else {
                view->clear();
            }
        };
        update(freeSelection, false);
        update(transformFreeSelection, true);
    }

    void ParameterViewModelBindingPrivate::initializeStateMachine() {
        stateMachine = new QStateMachine(QState::ExclusiveStates, this);
        idleState = new QState;
        stateMachine->addState(idleState);
        stateMachine->setInitialState(idleState);

        for (auto &states : operationStates) {
            states.pending = new QState;
            states.progressing = new QState;
            states.committing = new QState;
            states.aborting = new QState;
            stateMachine->addState(states.pending);
            stateMachine->addState(states.progressing);
            stateMachine->addState(states.committing);
            stateMachine->addState(states.aborting);
            states.committing->addTransition(idleState);
            states.aborting->addTransition(idleState);
        }

#define BIND_OPERATION_TRANSITIONS(Index, Prefix) \
        idleState->addTransition(this, &ParameterViewModelBindingPrivate::Prefix##WillStart, operationStates[Index].pending); \
        operationStates[Index].pending->addTransition(this, &ParameterViewModelBindingPrivate::Prefix##Started, operationStates[Index].progressing); \
        operationStates[Index].pending->addTransition(this, &ParameterViewModelBindingPrivate::Prefix##NotStarted, idleState); \
        operationStates[Index].progressing->addTransition(this, &ParameterViewModelBindingPrivate::Prefix##WillCommit, operationStates[Index].committing); \
        operationStates[Index].progressing->addTransition(this, &ParameterViewModelBindingPrivate::Prefix##WillAbort, operationStates[Index].aborting)
        BIND_OPERATION_TRANSITIONS(0, free);
        BIND_OPERATION_TRANSITIONS(1, insertion);
        BIND_OPERATION_TRANSITIONS(2, moving);
        BIND_OPERATION_TRANSITIONS(3, deletion);
        BIND_OPERATION_TRANSITIONS(4, conversion);
#undef BIND_OPERATION_TRANSITIONS

        connect(idleState, &QState::entered, this, [this] {
            qCInfo(lcParameterEditorContext) << parameterId << "idle state entered";
            currentOperation = NoOperation;
            currentOperationTransforms = false;
        });
        connect(idleState, &QState::exited, this, [this] {
            qCInfo(lcParameterEditorContext) << parameterId << "idle state exited";
        });
        for (int i = 0; i < int(operationStates.size()); ++i) {
            const auto operation = Operation(i + 1);
            auto &states = operationStates[size_t(i)];
            connect(states.pending, &QState::entered, this, [this, operation] {
                qCInfo(lcParameterEditorContext) << parameterId << operationName(operation) << "pending state entered";
                enterPending(operation);
            });
            connect(states.pending, &QState::exited, this, [this, operation] {
                qCInfo(lcParameterEditorContext) << parameterId << operationName(operation) << "pending state exited";
            });
            connect(states.progressing, &QState::entered, this, [this, operation] {
                qCInfo(lcParameterEditorContext) << parameterId << operationName(operation) << "progressing state entered";
            });
            connect(states.progressing, &QState::exited, this, [this, operation] {
                qCInfo(lcParameterEditorContext) << parameterId << operationName(operation) << "progressing state exited";
            });
            connect(states.committing, &QState::entered, this, [this, operation] {
                qCInfo(lcParameterEditorContext) << parameterId << operationName(operation) << "committing state entered";
                enterCommitting(operation);
            });
            connect(states.committing, &QState::exited, this, [this, operation] {
                qCInfo(lcParameterEditorContext) << parameterId << operationName(operation) << "committing state exited";
            });
            connect(states.aborting, &QState::entered, this, [this, operation] {
                qCInfo(lcParameterEditorContext) << parameterId << operationName(operation) << "aborting state entered";
                enterAborting(operation);
            });
            connect(states.aborting, &QState::exited, this, [this, operation] {
                qCInfo(lcParameterEditorContext) << parameterId << operationName(operation) << "aborting state exited";
            });
        }
        stateMachine->start();
    }

    void ParameterViewModelBindingPrivate::initializeController() {
        if (!editable)
            return;
        auto *preference = Internal::EditorPreference::instance();
        connect(preference, &Internal::EditorPreference::preferredParameterShiftModeChanged,
                this, &ParameterViewModelBindingPrivate::updateControllerDefinition);
        connect(preference, &Internal::EditorPreference::preferredParameterScaleModeChanged,
                this, &ParameterViewModelBindingPrivate::updateControllerDefinition);
        const auto connectController = [this](sflow::ParameterEditorInteractionController *controller,
                                              bool transform) {
            auto *viewSelection = transform ? transformFreeSelection : freeSelection;
            connect(viewSelection, &sflow::ParameterRangeSelectionViewModel::hasSelectionChanged,
                    this, [this, transform](bool hasSelection) {
                if (hasSelection || updatingSelection || freeRangeSelecting || !matchesFreeSelection(transform)) {
                    return;
                }
                selectionModel->setFreeParameterRange(0, 0);
            });
            connect(controller, &sflow::ParameterEditorInteractionController::freeEditingStarted,
                    this, [this, transform] { startOperation(FreeEditing, transform); });
            connect(controller, &sflow::ParameterEditorInteractionController::freeEditingCommitted,
                    this, [this, transform] { commitOperation(FreeEditing, transform); });
            connect(controller, &sflow::ParameterEditorInteractionController::freeEditingAborted,
                    this, [this, transform] { abortOperation(FreeEditing, transform); });
            connect(controller, &sflow::ParameterEditorInteractionController::anchorInsertionStarted,
                    this, [this, transform] { startOperation(AnchorInsertion, transform); });
            connect(controller, &sflow::ParameterEditorInteractionController::anchorInsertionCommitted,
                    this, [this, transform] { commitOperation(AnchorInsertion, transform); });
            connect(controller, &sflow::ParameterEditorInteractionController::anchorInsertionAborted,
                    this, [this, transform] { abortOperation(AnchorInsertion, transform); });
            connect(controller, &sflow::ParameterEditorInteractionController::anchorMovingStarted,
                    this, [this, transform] { startOperation(AnchorMoving, transform); });
            connect(controller, &sflow::ParameterEditorInteractionController::anchorMovingCommitted,
                    this, [this, transform] { commitOperation(AnchorMoving, transform); });
            connect(controller, &sflow::ParameterEditorInteractionController::anchorMovingAborted,
                    this, [this, transform] { abortOperation(AnchorMoving, transform); });
            connect(controller, &sflow::ParameterEditorInteractionController::anchorDeletionStarted,
                    this, [this, transform] { startOperation(AnchorDeletion, transform); });
            connect(controller, &sflow::ParameterEditorInteractionController::anchorDeletionCommitted,
                    this, [this, transform] { commitOperation(AnchorDeletion, transform); });
            connect(controller, &sflow::ParameterEditorInteractionController::anchorDeletionAborted,
                    this, [this, transform] { abortOperation(AnchorDeletion, transform); });
            connect(controller, &sflow::ParameterEditorInteractionController::anchorInterpolationChangingStarted,
                    this, [this, transform] { startOperation(AnchorConversion, transform); });
            connect(controller, &sflow::ParameterEditorInteractionController::anchorInterpolationChangingCommitted,
                    this, [this, transform] { commitOperation(AnchorConversion, transform); });
            connect(controller, &sflow::ParameterEditorInteractionController::anchorInterpolationChangingAborted,
                    this, [this, transform] { abortOperation(AnchorConversion, transform); });

            connect(controller, &sflow::ParameterEditorInteractionController::freeRangeSelectingStarted,
                    this, [this, transform] {
                freeRangeSelecting = true;
                if (!singingClip || parameterId.isEmpty())
                    return;
                selectionModel->setFreeParameterContext(singingClip, parameterId,
                    transform ? dspx::FreeValueDataArray::Transform : dspx::FreeValueDataArray::Edited);
            });
            connect(controller, &sflow::ParameterEditorInteractionController::freeRangeSelectingCommitted,
                    this, [this, transform](QQuickItem *, int start, int end) {
                if (matchesFreeSelection(transform)) {
                    selectionModel->setFreeParameterRange(start, end);
                } else {
                    synchronizeFreeSelection();
                }
                freeRangeSelecting = false;
            });
            connect(controller, &sflow::ParameterEditorInteractionController::freeRangeSelectingAborted,
                    this, [this] {
                synchronizeFreeSelection();
                freeRangeSelecting = false;
            });
        };
        connectController(interactionController, false);
        connectController(transformInteractionController, true);
    }

    void ParameterViewModelBindingPrivate::setTarget(dspx::SingingClip *clip, const QString &id,
                                                     const SingerCatalog::ParameterInfo &info, bool isSupported) {
        const bool targetChanged = singingClip != clip || parameterId != id || supported != isSupported;
        const bool infoChanged = parameterInfo != info;
        if (!targetChanged && !infoChanged)
            return;

        abortActiveEdit();
        disconnectAll(targetConnections);
        unbindParameter();
        singingClip = clip;
        parameterId = id;
        supported = isSupported;
        parameterInfo = info;
        updateControllerDefinition();

        if (singingClip && !parameterId.isEmpty()) {
            auto *parameterMap = singingClip->parameters();
            targetConnections.append(connect(parameterMap, &dspx::ParameterMap::itemsInserted, this,
                [this](const QStringList &keys, const QList<dspx::Parameter *> &items) {
                    const auto index = keys.indexOf(parameterId);
                    if (index < 0)
                        return;
                    auto *item = items.at(index);
                    if (creatingParameter) {
                        parameter = item;
                        Q_EMIT q_ptr->parameterChanged();
                    } else {
                        abortActiveEdit();
                        bindParameter(item);
                    }
                }));
            targetConnections.append(connect(parameterMap, &dspx::ParameterMap::itemsRemoved, this,
                [this](const QStringList &keys, const QList<dspx::Parameter *> &items) {
                    const auto index = keys.indexOf(parameterId);
                    if (index >= 0 && parameter == items.at(index)) {
                        abortActiveEdit();
                        bindParameter(nullptr);
                    }
                }));
            targetConnections.append(connect(singingClip, &QObject::destroyed, this, [this] {
                setTarget(nullptr, {}, {}, false);
            }));
            bindParameter(parameterMap->item(parameterId));
        } else {
            clearViewModels();
        }
        synchronizeFreeSelection();

        if (targetChanged)
            Q_EMIT q_ptr->targetChanged();
        if (infoChanged)
            Q_EMIT q_ptr->parameterInfoChanged();
    }

    void ParameterViewModelBindingPrivate::abortActiveEdit() {
        if (currentOperation != NoOperation)
            abortOperation(currentOperation, currentOperationTransforms);
    }

    void ParameterViewModelBindingPrivate::updateControllerDefinition() {
        using Controller = sflow::ParameterEditorInteractionController;
        const bool pitch = parameterId == QStringLiteral("pitch");
        const auto shiftMode = pitch ? Controller::TranslateValues : Internal::EditorPreference::preferredParameterShiftMode();
        const auto alternativeShiftMode = pitch || shiftMode == Controller::ScaleAbsoluteValues
            ? Controller::TranslateValues : Controller::ScaleAbsoluteValues;
        const auto scaleMode = Internal::EditorPreference::preferredParameterScaleMode();
        const auto alternativeScaleMode = scaleMode == Controller::ScaleToEndpoints
            ? Controller::ScaleToMean : Controller::ScaleToEndpoints;
        for (auto *controller : {interactionController, transformInteractionController}) {
            controller->setTransformShiftMode(shiftMode);
            controller->setAlternativeTransformShiftMode(alternativeShiftMode);
            controller->setTransformScaleMode(scaleMode);
            controller->setAlternativeTransformScaleMode(alternativeScaleMode);
        }

        const double defaultValue = canonicalValue(parameterInfo.defaultValue);
        interactionController->setDefaultValue(defaultValue);
        interactionController->setFillBaseline(canonicalValue(parameterInfo.baselineValue));
        interactionController->setReferenceBaseline(canonicalValue(parameterInfo.baselineValue));
        interactionController->setFillMode(
            sflow::ParameterEditorInteractionController::FillMode(parameterInfo.fillMode));
        interactionController->setDefaultValueEnabled(parameterInfo.valueType == SingerCatalog::ParameterInfo::Relative);
        interactionController->setReferenceVisible(parameterInfo.showDefaultValue);
        interactionController->setOriginalAndDefaultCurveDisplayMode(
            sflow::ParameterEditorInteractionController::CurveSolid);

        transformInteractionController->setDefaultValue(0.5);
        transformInteractionController->setFillBaseline(0.5);
        transformInteractionController->setReferenceBaseline(0.5);
        transformInteractionController->setFillMode(sflow::ParameterEditorInteractionController::NoFill);
        transformInteractionController->setDefaultValueEnabled(true);
        transformInteractionController->setReferenceVisible(false);
        transformInteractionController->setOriginalAndDefaultCurveDisplayMode(
            sflow::ParameterEditorInteractionController::CurveSolid);
    }

    void ParameterViewModelBindingPrivate::bindParameter(dspx::Parameter *newParameter) {
        if (parameter == newParameter && !parameterConnections.isEmpty())
            return;
        unbindParameter();
        parameter = newParameter;
        if (parameter)
            reloadFromDocument();
        else
            clearViewModels();
        Q_EMIT q_ptr->parameterChanged();
    }

    void ParameterViewModelBindingPrivate::unbindParameter() {
        disconnectAll(parameterConnections);
        parameter = nullptr;
        clearViewModels();
        resetDirtyState();
    }

    void ParameterViewModelBindingPrivate::reloadFromDocument() {
        disconnectAll(parameterConnections);
        clearViewModels();
        if (!parameter)
            return;
        bindFreeArray(parameter->original(), original);
        bindFreeArray(parameter->freeEdited(), freeEdited);
        bindFreeArray(parameter->freeTransform(), freeTransform);
        bindAnchorSequence(parameter->anchorEdited(), anchorEdited, true);
        bindAnchorSequence(parameter->anchorTransform(), anchorTransform, false);
        resetDirtyState();
    }

    void ParameterViewModelBindingPrivate::clearViewModels() {
        updatingView = true;
        original->splice(0, original->size(), {});
        freeEdited->splice(0, freeEdited->size(), {});
        freeTransform->splice(0, freeTransform->size(), {});
        for (auto *object : anchorEdited->items()) {
            auto *item = qobject_cast<sflow::ParameterAnchorViewModel *>(object);
            anchorEdited->removeItem(item);
            item->deleteLater();
        }
        for (auto *object : anchorTransform->items()) {
            auto *item = qobject_cast<sflow::ParameterAnchorViewModel *>(object);
            anchorTransform->removeItem(item);
            item->deleteLater();
        }
        anchorViewItems.clear();
        anchorDocumentItems.clear();
        transformAnchorViewItems.clear();
        transformAnchorDocumentItems.clear();
        pendingSelectedAnchors.clear();
        pendingCurrentAnchor = nullptr;
        updatingView = false;
    }

    void ParameterViewModelBindingPrivate::bindFreeArray(dspx::FreeValueDataArray *array,
                                                         sflow::FreeParameterViewModel *viewModel) {
        updatingView = true;
        viewModel->splice(0, viewModel->size(), valuesFromDspx(array->items()));
        updatingView = false;
        parameterConnections.append(connect(array, &dspx::FreeValueDataArray::spliced, this,
            [this, viewModel](int index, int removeCount, const QList<QVariant> &values) {
                if (updatingDocument)
                    return;
                updatingView = true;
                viewModel->splice(index, removeCount, valuesFromDspx(values));
                updatingView = false;
            }));
        parameterConnections.append(connect(array, &dspx::FreeValueDataArray::rotated, this,
            [this, array, viewModel] {
                if (updatingDocument)
                    return;
                updatingView = true;
                viewModel->splice(0, viewModel->size(), valuesFromDspx(array->items()));
                updatingView = false;
            }));

    }

    void ParameterViewModelBindingPrivate::bindAnchorSequence(dspx::AnchorNodeSequence *sequence,
                                                               sflow::AnchorParameterViewModel *viewModel,
                                                               bool edited) {
        for (auto *item : sequence->asRange())
            bindAnchor(item, viewModel, edited);
        parameterConnections.append(connect(sequence, &dspx::AnchorNodeSequence::itemsInserted, this,
            [this, viewModel, edited](const QList<dspx::AnchorNode *> &items) {
                if (updatingDocument) return;
                for (auto *item : items) bindAnchor(item, viewModel, edited);
            }));
        parameterConnections.append(connect(sequence, &dspx::AnchorNodeSequence::itemsRemoved, this,
            [this, viewModel, edited](const QList<dspx::AnchorNode *> &items) {
                if (updatingDocument) return;
                for (auto *item : items) unbindAnchor(item, viewModel, edited);
            }));
        parameterConnections.append(connect(sequence, &dspx::AnchorNodeSequence::itemsUpdated, this,
            [this, viewModel, edited](const QList<dspx::AnchorNode *> &items) {
                if (updatingDocument) return;
                const QScopedValueRollback guard(updatingView, true);
                const auto &viewMap = edited ? anchorViewItems : transformAnchorViewItems;
                // Release all old positions before assigning the new ones. A
                // coalesced coordinate exchange can otherwise hit an occupied
                // position in the view model, including during undo and redo.
                for (auto *item : items) {
                    if (auto *viewItem = viewMap.value(item); viewItem && viewItem->position() != item->x())
                        viewModel->removeItem(viewItem);
                }
                for (auto *item : items) {
                    if (auto *viewItem = viewMap.value(item)) {
                        viewItem->setPosition(item->x());
                        viewItem->setValue(SingerCatalog::ParameterInfo::fromDspxModelValue(item->y()));
                        viewItem->setInterpolationMode(toViewInterpolation(item->interpolationMode()));
                        if (viewItem->anchorParameterViewModel() != viewModel) viewModel->insertItem(viewItem);
                    }
                }
            }));
    }

    void ParameterViewModelBindingPrivate::bindAnchor(dspx::AnchorNode *item,
                                                       sflow::AnchorParameterViewModel *viewModel,
                                                       bool edited) {
        auto &viewMap = edited ? anchorViewItems : transformAnchorViewItems;
        auto &documentMap = edited ? anchorDocumentItems : transformAnchorDocumentItems;
        if (viewMap.contains(item))
            return;
        auto *viewItem = new sflow::ParameterAnchorViewModel(viewModel);
        const QScopedValueRollback guard(updatingView, true);
        viewItem->setPosition(item->x());
        viewItem->setValue(SingerCatalog::ParameterInfo::fromDspxModelValue(item->y()));
        viewItem->setInterpolationMode(toViewInterpolation(item->interpolationMode()));
        viewItem->setSelected(selectionModel->anchorNodeSelectionModel()->isItemSelected(item));
        viewModel->insertItem(viewItem);
        viewMap.insert(item, viewItem);
        documentMap.insert(viewItem, item);
    }

    void ParameterViewModelBindingPrivate::unbindAnchor(dspx::AnchorNode *item,
                                                         sflow::AnchorParameterViewModel *viewModel,
                                                         bool edited) {
        auto &viewMap = edited ? anchorViewItems : transformAnchorViewItems;
        auto &documentMap = edited ? anchorDocumentItems : transformAnchorDocumentItems;
        auto *viewItem = viewMap.take(item);
        if (!viewItem)
            return;
        documentMap.remove(viewItem);
        const QScopedValueRollback guard(updatingView, true);
        viewModel->removeItem(viewItem);
        viewItem->deleteLater();
    }

    SingerCatalog::ParameterInfo ParameterViewModelBindingPrivate::conversionInfo(bool transform) const {
        return transform ? SingerCatalog::transformParameterInfo() : parameterInfo;
    }

    QList<QVariant> ParameterViewModelBindingPrivate::valuesFromDspx(const QList<QVariant> &values) const {
        QList<QVariant> result;
        result.reserve(values.size());
        for (const auto &value : values)
            result.append(value.isValid()
                              ? QVariant(SingerCatalog::ParameterInfo::fromDspxModelValue(value.toInt()))
                              : QVariant());
        return result;
    }

    QList<QVariant> ParameterViewModelBindingPrivate::valuesToDspx(const QList<QVariant> &values,
                                                                   bool transform) const {
        QList<QVariant> result;
        result.reserve(values.size());
        for (const auto &value : values)
            result.append(value.isValid()
                              ? QVariant(SingerCatalog::ParameterInfo::toDspxModelValue(
                                    canonicalValue(value.toDouble(), transform)))
                              : QVariant());
        return result;
    }

    double ParameterViewModelBindingPrivate::canonicalValue(double value, bool transform) const {
        const auto info = conversionInfo(transform);
        if (!std::isfinite(value))
            value = info.defaultValue;
        return std::clamp(value, 0.0, 1.0);
    }

    sflow::ParameterAnchorViewModel::InterpolationMode
    ParameterViewModelBindingPrivate::toViewInterpolation(int mode) {
        switch (dspx::AnchorNode::InterpolationMode(mode)) {
            case dspx::AnchorNode::Hermite:
                return sflow::ParameterAnchorViewModel::Hermite;
            case dspx::AnchorNode::Linear:
                return sflow::ParameterAnchorViewModel::Linear;
            case dspx::AnchorNode::None:
            default:
                return sflow::ParameterAnchorViewModel::None;
        }
    }

    int ParameterViewModelBindingPrivate::toDocumentInterpolation(
        sflow::ParameterAnchorViewModel::InterpolationMode mode) {
        switch (mode) {
            case sflow::ParameterAnchorViewModel::Hermite:
                return dspx::AnchorNode::Hermite;
            case sflow::ParameterAnchorViewModel::Linear:
                return dspx::AnchorNode::Linear;
            case sflow::ParameterAnchorViewModel::None:
            default:
                return dspx::AnchorNode::None;
        }
    }

    void ParameterViewModelBindingPrivate::startOperation(Operation operation, bool transform) {
        if (!editable || !singingClip || parameterId.isEmpty() ||
            currentOperation != NoOperation || !stateMachine->configuration().contains(idleState)) {
            return;
        }
        transactionId = document->transactionController()->beginTransaction();
        if (transactionId == Core::TransactionController::TransactionId::Invalid) {
            qCWarning(lcParameterEditorContext) << "The parameter edit transaction could not be started.";
            windowHandle->sendOperationConflictNotification();
            QMetaObject::invokeMethod(q_ptr, [this] {
                if (currentOperation != NoOperation)
                    return;
                if (parameter)
                    reloadFromDocument();
                else
                    clearViewModels();
                resetDirtyState();
            }, Qt::QueuedConnection);
            return;
        }
        currentOperation = operation;
        currentOperationTransforms = transform;
        emitWillStart(operation);
    }

    void ParameterViewModelBindingPrivate::commitOperation(Operation operation, bool transform) {
        if (currentOperation == operation && currentOperationTransforms == transform)
            emitWillCommit(operation);
    }

    void ParameterViewModelBindingPrivate::abortOperation(Operation operation, bool transform) {
        if (currentOperation == operation && currentOperationTransforms == transform)
            emitWillAbort(operation);
    }

    void ParameterViewModelBindingPrivate::enterPending(Operation operation) {
        if (transactionId == Core::TransactionController::TransactionId::Invalid) {
            currentOperation = NoOperation;
            emitNotStarted(operation);
        } else {
            emitStarted(operation);
        }
    }

    void ParameterViewModelBindingPrivate::enterCommitting(Operation) {
        if (transactionId == Core::TransactionController::TransactionId::Invalid) {
            if (parameter)
                reloadFromDocument();
            else
                clearViewModels();
            resetDirtyState();
            return;
        }
        const bool changed = commitChanges();
        const bool finalized = changed
            ? document->transactionController()->commitTransaction(transactionId,
                  currentOperationTransforms ? tr("Editing parameter transform")
                                             : tr("Editing parameter"))
            : document->transactionController()->abortTransaction(transactionId);
        if (!finalized) {
            qCCritical(lcParameterEditorContext) << parameterId
                << "failed to finalize parameter transaction";
            document->transactionController()->abortTransaction(transactionId);
        }
        transactionId = {};
        const QPointer<dspx::Parameter> committedParameter = parameter;
        QMetaObject::invokeMethod(q_ptr, [this, committedParameter] {
            if (parameter != committedParameter)
                return;
            if (parameter)
                reloadFromDocument();
            else
                clearViewModels();
        }, Qt::QueuedConnection);
    }

    void ParameterViewModelBindingPrivate::enterAborting(Operation) {
        if (transactionId != Core::TransactionController::TransactionId::Invalid &&
            !document->transactionController()->abortTransaction(transactionId)) {
            qCCritical(lcParameterEditorContext) << parameterId
                << "failed to abort parameter transaction";
        }
        transactionId = {};
        if (parameter)
            reloadFromDocument();
        else
            clearViewModels();
        resetDirtyState();
    }

    bool ParameterViewModelBindingPrivate::commitChanges() {
        if (!hasChanges())
            return false;
        const bool creating = !parameter;
        if (creating && !createParameter())
            return false;
        const QScopedValueRollback documentUpdate(updatingDocument, true);
        const bool freeChanged = commitFreeChanges();
        const bool anchorChanged = commitAnchorChanges();
        const bool changed = freeChanged || anchorChanged;
        resetDirtyState();
        return changed;
    }

    dspx::Parameter *ParameterViewModelBindingPrivate::createParameter() {
        if (!singingClip || parameterId.isEmpty())
            return nullptr;
        auto *newParameter = model->createParameter();
        creatingParameter = true;
        if (!singingClip->parameters()->insertItem(parameterId, newParameter)) {
            creatingParameter = false;
            model->destroyItem(newParameter);
            return nullptr;
        }
        creatingParameter = false;
        parameter = newParameter;
        return parameter;
    }

    bool ParameterViewModelBindingPrivate::commitFreeChanges() {
        if (!parameter || freeDirtyLast <= freeDirtyFirst)
            return false;
        auto *viewValues = currentOperationTransforms ? freeTransform : freeEdited;
        auto *documentValues = currentOperationTransforms ? parameter->freeTransform()
                                                          : parameter->freeEdited();
        const int dirtyFirst = qMax(0, qMin(freeDirtyFirst, viewValues->size()));
        const int last = qMax(dirtyFirst, qMin(freeDirtyLast, viewValues->size()));
        const int first = qMin(dirtyFirst, documentValues->size());
        const int count = last - first;
        if (count <= 0)
            return false;
        const auto normalizedValues = viewValues->slice(first, count);
        const auto dspxValues = valuesToDspx(normalizedValues, currentOperationTransforms);
        const int removeCount = qMin(count, qMax(0, documentValues->size() - first));
        return documentValues->splice(first, removeCount, dspxValues);
    }

    bool ParameterViewModelBindingPrivate::commitAnchorChanges() {
        if (!parameter || (dirtyAnchors.isEmpty() && insertedAnchors.isEmpty() && removedAnchors.isEmpty()))
            return false;
        auto *viewModel = currentOperationTransforms ? anchorTransform : anchorEdited;
        auto *sequence = currentOperationTransforms ? parameter->anchorTransform()
                                                    : parameter->anchorEdited();
        auto &documentItems = currentOperationTransforms ? transformAnchorDocumentItems
                                                         : anchorDocumentItems;
        auto &viewItems = currentOperationTransforms ? transformAnchorViewItems : anchorViewItems;
        QSet<dspx::AnchorNode *> movingDocumentItems;
        struct Entry {
            sflow::ParameterAnchorViewModel *viewItem{};
            dspx::AnchorNode *documentItem{};
            int position{};
            double value{};
            dspx::AnchorNode::InterpolationMode interpolation{dspx::AnchorNode::None};
            bool selected{};
            bool current{};
        };
        QList<Entry> entries;
        QSet<sflow::ParameterAnchorViewModel *> changedViews = dirtyAnchors;
        changedViews.unite(insertedAnchors);
        entries.reserve(changedViews.size());
        for (auto *viewItem : std::as_const(changedViews)) {
            if (!viewItem || viewItem->anchorParameterViewModel() != viewModel)
                continue;
            auto *documentItem = documentItems.value(viewItem);
            if (documentItem)
                movingDocumentItems.insert(documentItem);
            entries.append({
                viewItem,
                documentItem,
                qMax(0, viewItem->position()),
                canonicalValue(viewItem->value(), currentOperationTransforms),
                dspx::AnchorNode::InterpolationMode(toDocumentInterpolation(viewItem->interpolationMode())),
                viewItem->isSelected() || pendingSelectedAnchors.contains(viewItem),
                pendingCurrentAnchor == viewItem ||
                    selectionModel->anchorNodeSelectionModel()->currentItem() == documentItem,
            });
        }

        QSet<dspx::AnchorNode *> toRemove = removedAnchors;
        for (const auto &entry : std::as_const(entries)) {
            for (auto *overlap : sequence->slice(entry.position, 1)) {
                if (movingDocumentItems.contains(overlap)) continue;
                toRemove.insert(overlap);
                if (auto *overlapView = viewItems.take(overlap)) {
                    documentItems.remove(overlapView);
                    const QScopedValueRollback viewUpdate(updatingView, true);
                    if (overlapView->anchorParameterViewModel() == viewModel)
                        viewModel->removeItem(overlapView);
                    overlapView->deleteLater();
                }
            }
        }
        QList<dspx::EntityObject *> removed;
        for (auto *item : std::as_const(toRemove)) {
            if (!movingDocumentItems.contains(item)) removed.append(item);
        }
        if (!document->beginScopedBatch([&] {
                for (auto *item : std::as_const(removed)) {
                    if (!model->destroyItem(item))
                        return false;
                }
                return true;
            })) return false;

        QList<dspx::AnchorNode *> inserted;
        for (auto &entry : entries) {
            if (!entry.documentItem) entry.documentItem = model->createAnchorNode();
            if (!sequence->contains(entry.documentItem)) inserted.append(entry.documentItem);
        }
        const auto writeProperties = [&] {
            for (const auto &entry : std::as_const(entries)) {
                const auto value = SingerCatalog::ParameterInfo::toDspxModelValue(entry.value);
                if (entry.documentItem->x() != entry.position) entry.documentItem->setX(entry.position);
                if (entry.documentItem->y() != value) entry.documentItem->setY(value);
                if (entry.documentItem->interpolationMode() != entry.interpolation)
                    entry.documentItem->setInterpolationMode(entry.interpolation);
            }
            return true;
        };
        if (!document->beginScopedBatch(writeProperties)) return false;
        const auto insertNodes = [&] {
            for (auto *item : inserted) if (!sequence->insertItem(item)) return false;
            return true;
        };
        if (!document->beginScopedBatch(insertNodes)) return false;

        for (const auto &entry : std::as_const(entries)) {
            documentItems.insert(entry.viewItem, entry.documentItem);
            viewItems.insert(entry.documentItem, entry.viewItem);
            dspx::SelectionModel::SelectionCommand selectionCommand;
            if (entry.selected)
                selectionCommand |= dspx::SelectionModel::Select;
            if (entry.current)
                selectionCommand |= dspx::SelectionModel::SetCurrentItem;
            if (selectionCommand) {
                selectionModel->select(entry.documentItem,
                    selectionCommand, dspx::SelectionModel::ST_AnchorNode, sequence);
            }
            updatingView = true;
            entry.viewItem->setValue(entry.value);
            updatingView = false;
        }
        return !entries.isEmpty() || !removed.isEmpty();
    }

    bool ParameterViewModelBindingPrivate::hasChanges() const {
        return freeDirtyLast > freeDirtyFirst || !dirtyAnchors.isEmpty() ||
               !insertedAnchors.isEmpty() || !removedAnchors.isEmpty();
    }

    void ParameterViewModelBindingPrivate::resetDirtyState() {
        freeDirtyFirst = std::numeric_limits<int>::max();
        freeDirtyLast = -1;
        dirtyAnchors.clear();
        insertedAnchors.clear();
        for (auto *item : std::as_const(removedAnchorViews))
            item->deleteLater();
        removedAnchorViews.clear();
        removedAnchors.clear();
        pendingSelectedAnchors.clear();
        pendingCurrentAnchor = nullptr;
    }

#define EMIT_OPERATION_SIGNAL(FunctionName, SignalSuffix) \
    void ParameterViewModelBindingPrivate::FunctionName(Operation operation) { \
        switch (operation) { \
            case FreeEditing: Q_EMIT free##SignalSuffix(); break; \
            case AnchorInsertion: Q_EMIT insertion##SignalSuffix(); break; \
            case AnchorMoving: Q_EMIT moving##SignalSuffix(); break; \
            case AnchorDeletion: Q_EMIT deletion##SignalSuffix(); break; \
            case AnchorConversion: Q_EMIT conversion##SignalSuffix(); break; \
            case NoOperation: break; \
        } \
    }
    EMIT_OPERATION_SIGNAL(emitWillStart, WillStart)
    EMIT_OPERATION_SIGNAL(emitStarted, Started)
    EMIT_OPERATION_SIGNAL(emitNotStarted, NotStarted)
    EMIT_OPERATION_SIGNAL(emitWillCommit, WillCommit)
    EMIT_OPERATION_SIGNAL(emitWillAbort, WillAbort)
#undef EMIT_OPERATION_SIGNAL

    ParameterViewModelBinding::ParameterViewModelBinding(QObject *parent, bool editable)
        : QObject(parent), d_ptr(new ParameterViewModelBindingPrivate(this, editable)) {
    }

    ParameterViewModelBinding::~ParameterViewModelBinding() = default;

    ParameterViewModelBinding *ParameterViewModelBindingPrivate::create(QObject *parent, bool editable) {
        return new ParameterViewModelBinding(parent, editable);
    }

    ParameterViewModelBindingPrivate *ParameterViewModelBindingPrivate::get(ParameterViewModelBinding *q) {
        return q->d_func();
    }

    ParameterEditorContextPrivate *ParameterEditorContextPrivate::get(ParameterEditorContext *q) {
        return q->d_func();
    }

    QString ParameterViewModelBinding::parameterId() const { Q_D(const ParameterViewModelBinding); return d->parameterId; }
    SingerCatalog::ParameterInfo ParameterViewModelBinding::parameterInfo() const { Q_D(const ParameterViewModelBinding); return d->parameterInfo; }
    SingerCatalog::ParameterInfo ParameterViewModelBinding::transformParameterInfo() const { return SingerCatalog::transformParameterInfo(); }
    bool ParameterViewModelBinding::isSupported() const { Q_D(const ParameterViewModelBinding); return d->supported; }
    bool ParameterViewModelBinding::isAvailable() const { Q_D(const ParameterViewModelBinding); return d->singingClip && !d->parameterId.isEmpty(); }
    bool ParameterViewModelBinding::parameterExists() const { Q_D(const ParameterViewModelBinding); return d->parameter; }
    sflow::FreeParameterViewModel *ParameterViewModelBinding::original() const { Q_D(const ParameterViewModelBinding); return d->original; }
    sflow::FreeParameterViewModel *ParameterViewModelBinding::freeEdited() const { Q_D(const ParameterViewModelBinding); return d->freeEdited; }
    sflow::FreeParameterViewModel *ParameterViewModelBinding::freeTransform() const { Q_D(const ParameterViewModelBinding); return d->freeTransform; }
    sflow::AnchorParameterViewModel *ParameterViewModelBinding::anchorEdited() const { Q_D(const ParameterViewModelBinding); return d->anchorEdited; }
    sflow::AnchorParameterViewModel *ParameterViewModelBinding::anchorTransform() const { Q_D(const ParameterViewModelBinding); return d->anchorTransform; }
    sflow::ParameterRangeSelectionViewModel *ParameterViewModelBinding::freeSelection() const { Q_D(const ParameterViewModelBinding); return d->freeSelection; }
    sflow::ParameterRangeSelectionViewModel *ParameterViewModelBinding::transformFreeSelection() const { Q_D(const ParameterViewModelBinding); return d->transformFreeSelection; }
    sflow::SelectionController *ParameterViewModelBinding::anchorSelectionController() const { Q_D(const ParameterViewModelBinding); return d->anchorSelectionController; }
    sflow::SelectionController *ParameterViewModelBinding::transformAnchorSelectionController() const { Q_D(const ParameterViewModelBinding); return d->transformAnchorSelectionController; }
    sflow::ParameterEditorInteractionController *ParameterViewModelBinding::interactionController() const { Q_D(const ParameterViewModelBinding); return d->interactionController; }
    sflow::ParameterEditorInteractionController *ParameterViewModelBinding::transformInteractionController() const { Q_D(const ParameterViewModelBinding); return d->transformInteractionController; }

    void ParameterViewModelBinding::focusFreeLayer() {
        Q_D(ParameterViewModelBinding);
        if (!d->editable || !d->singingClip || d->parameterId.isEmpty())
            return;
        d->selectionModel->setFreeParameterContext(d->singingClip, d->parameterId, dspx::FreeValueDataArray::Edited);
    }

    void ParameterViewModelBinding::focusAnchorLayer() {
        Q_D(ParameterViewModelBinding);
        if (!d->editable || !d->singingClip || d->parameterId.isEmpty())
            return;
        if (d->parameter &&
            d->selectionModel->selectionType() == dspx::SelectionModel::ST_AnchorNode &&
            d->selectionModel->anchorNodeSelectionModel()->anchorNodeSequenceWithSelectedItems() ==
                d->parameter->anchorEdited()) {
            return;
        }
        d->selectionModel->select(nullptr, dspx::SelectionModel::ClearPreviousSelection,
                                  d->parameter ? dspx::SelectionModel::ST_AnchorNode
                                               : dspx::SelectionModel::ST_None,
                                  d->parameter ? d->parameter->anchorEdited() : nullptr);
    }

    void ParameterViewModelBinding::focusTransformFreeLayer() {
        Q_D(ParameterViewModelBinding);
        if (!d->editable || !d->singingClip || d->parameterId.isEmpty())
            return;
        d->selectionModel->setFreeParameterContext(d->singingClip, d->parameterId, dspx::FreeValueDataArray::Transform);
    }

    void ParameterViewModelBinding::focusTransformAnchorLayer() {
        Q_D(ParameterViewModelBinding);
        if (!d->editable || !d->singingClip || d->parameterId.isEmpty())
            return;
        if (d->parameter &&
            d->selectionModel->selectionType() == dspx::SelectionModel::ST_AnchorNode &&
            d->selectionModel->anchorNodeSelectionModel()->anchorNodeSequenceWithSelectedItems() ==
                d->parameter->anchorTransform()) {
            return;
        }
        d->selectionModel->select(nullptr, dspx::SelectionModel::ClearPreviousSelection,
                                  d->parameter ? dspx::SelectionModel::ST_AnchorNode
                                               : dspx::SelectionModel::ST_None,
                                  d->parameter ? d->parameter->anchorTransform() : nullptr);
    }

    void ParameterEditorContextPrivate::initialize() {
        Q_Q(ParameterEditorContext);
        auto *windowHandle = projectContext->windowHandle();
        document = windowHandle->projectDocumentContext()->document();
        registry = Core::CoreInterface::singerRegistry();
        singerIdProvider = new SingerCatalog::ClipSingerIdProvider(q);
        const auto refresh = [this] { refreshParameters(); };
        QObject::connect(singerIdProvider, &SingerCatalog::ClipSingerIdProvider::architectureIdChanged, q, refresh);
        QObject::connect(singerIdProvider, &SingerCatalog::ClipSingerIdProvider::singerTreeChanged, q, refresh);
        parameterModel = new ParameterDefinitionListModel(q);
        pitchBinding = ParameterViewModelBindingPrivate::create(q, true);
        ParameterViewModelBindingPrivate::get(pitchBinding)->initialize(document, windowHandle);
        pitchMovePreview = new sflow::FreeParameterViewModel(q);

        auto *noteSelection = document->selectionModel()->noteSelectionModel();
        QObject::connect(noteSelection, &dspx::NoteSelectionModel::noteSequenceWithSelectedItemsChanged,
                         q, [this, noteSelection] {
            if (auto *sequence = noteSelection->noteSequenceWithSelectedItems())
                setSingingClip(sequence->singingClip());
        });
        const auto refreshArchitecture = [this](const QString &architectureId) {
            if (architectureId == singerIdProvider->architectureId())
                refreshParameters();
        };
        QObject::connect(registry, &SingerCatalog::SingerRegistry::architectureRegistered, q, refreshArchitecture);
        QObject::connect(registry, &SingerCatalog::SingerRegistry::architectureUpdated, q, refreshArchitecture);
        QObject::connect(registry, &SingerCatalog::SingerRegistry::architectureRemoved, q, refreshArchitecture);
        const auto refreshSinger = [refreshArchitecture](const QString &architectureId, const QString &) {
            refreshArchitecture(architectureId);
        };
        QObject::connect(registry, &SingerCatalog::SingerRegistry::singerRegistered, q, refreshSinger);
        QObject::connect(registry, &SingerCatalog::SingerRegistry::singerUpdated, q, refreshSinger);
        QObject::connect(registry, &SingerCatalog::SingerRegistry::singerRemoved, q, refreshSinger);

        refreshParameters();
        const auto row = createRow();
        currentRowIndex = rows.indexOf(row);
    }

    void ParameterEditorContextPrivate::setSingingClip(dspx::SingingClip *clip) {
        Q_Q(ParameterEditorContext);
        if (singingClip == clip)
            return;
        q->setPitchMovePreview({});
        ParameterViewModelBindingPrivate::get(pitchBinding)->abortActiveEdit();
        for (auto *row : std::as_const(rows))
            ParameterViewModelBindingPrivate::get(ParameterEditorRowPrivate::get(row)->editingBinding)->abortActiveEdit();
        disconnectAll(clipConnections);
        singingClip = clip;
        reconnectClip();
        reconnectSources();
        clearParameterSelection();
        refreshParameters();
        Q_EMIT q->singingClipChanged();
    }

    void ParameterEditorContextPrivate::reconnectClip() {
        if (!singingClip)
            return;
        clipConnections.append(QObject::connect(singingClip, &dspx::SingingClip::sourcesChanged,
            q_ptr, [this] {
                reconnectSources();
                refreshParameters();
            }));
        auto *parameters = singingClip->parameters();
        const auto refresh = [this] { refreshParameters(); };
        clipConnections.append(QObject::connect(parameters, &dspx::ParameterMap::itemsInserted,
                                                q_ptr, refresh));
        clipConnections.append(QObject::connect(parameters, &dspx::ParameterMap::itemsRemoved,
                                                q_ptr, refresh));
        clipConnections.append(QObject::connect(singingClip, &QObject::destroyed, q_ptr, [this] {
            setSingingClip(nullptr);
        }));
    }

    void ParameterEditorContextPrivate::reconnectSources() {
        const QSignalBlocker blocker(singerIdProvider);
        singerIdProvider->setSources(singingClip ? singingClip->sources() : nullptr);
    }

    QStringList ParameterEditorContextPrivate::supportedParameters() const {
        const auto firstSingerId = [](const auto &self, const QVariantList &tree) -> QString {
            for (const auto &node : tree) {
                const auto id = node.metaType().id() == QMetaType::QVariantList
                                    ? self(self, node.toList()) : node.toString();
                if (!id.isEmpty())
                    return id;
            }
            return {};
        };
        const auto singerId = firstSingerId(firstSingerId, singerIdProvider->singerTree());
        return registry->singerInfo(singerIdProvider->architectureId(), singerId).supportedParameters();
    }

    QList<ParameterEditorContextPrivate::ParameterSelection> ParameterEditorContextPrivate::rowParameterSelections() const {
        QList<ParameterSelection> selections;
        selections.reserve(rows.size());
        for (const auto *row : rows)
            selections.append({row->editingParameterId(), row->referenceParameterId()});
        return selections;
    }

    void ParameterEditorContextPrivate::refreshParameters() {
        const auto architecture = singingClip ? std::optional(singerIdProvider->architectureId()) : std::nullopt;
        if (rowArchitecture == architecture) {
            applyParameterSelections(rowParameterSelections());
            return;
        }

        if (rowArchitecture)
            parameterSelections.insert(*rowArchitecture, rowParameterSelections());
        rowArchitecture = architecture;
        applyParameterSelections(rowArchitecture ? parameterSelections.value(*rowArchitecture) : QList<ParameterSelection>{});
    }

    void ParameterEditorContextPrivate::applyParameterSelections(QList<ParameterSelection> selections) {
        QList<ParameterDefinitionListModel::Entry> entries;
        entries.append({{}, VisualEditor::ParameterEditorContext::tr("None"), {}, true, true});
        const auto supported = supportedParameters();
        const auto architectureId = singerIdProvider->architectureId();
        QSet<QString> included;
        included.insert(QStringLiteral("pitch"));
        if (registry->containsArchitecture(architectureId)) {
            const auto parameters = registry->architectureInfo(architectureId).parameters();
            for (const auto &parameter : parameters) {
                if (parameter.id == QStringLiteral("pitch"))
                    continue;
                entries.append({parameter.id, parameter.displayName.isEmpty() ? parameter.id : parameter.displayName,
                                parameter, supported.contains(parameter.id), false});
                included.insert(parameter.id);
            }
        }
        const auto appendFallback = [&](const QString &key) {
            if (key.isEmpty() || included.contains(key))
                return;
            SingerCatalog::ParameterInfo info;
            info.displayName = key;
            entries.append({key, key, info, supported.contains(key), false});
            included.insert(key);
        };
        for (const auto &key : supported)
            appendFallback(key);
        if (singingClip) {
            for (const auto &key : singingClip->parameters()->keys()) {
                appendFallback(key);
            }
        }
        if (selections.size() > rows.size())
            selections.resize(rows.size());
        QSet<QString> used;
        for (const auto &selection : std::as_const(selections)) {
            appendFallback(selection.editingParameterId);
            appendFallback(selection.referenceParameterId);
            used.insert(selection.editingParameterId);
        }
        parameterModel->setEntries(std::move(entries));

        while (selections.size() < rows.size()) {
            const auto parameterId = automaticParameterId(used);
            used.insert(parameterId);
            selections.append({parameterId, {}});
        }

        for (qsizetype i = 0; i < rows.size(); ++i) {
            auto *row = rows.at(i);
            auto *d = ParameterEditorRowPrivate::get(row);
            const auto &selection = selections.at(i);
            const bool editingParameterChanged = d->editingParameterId != selection.editingParameterId;
            const bool referenceParameterChanged = d->referenceParameterId != selection.referenceParameterId;
            const auto oldEditingDisplayName = d->editingDisplayName;
            const auto oldReferenceDisplayName = d->referenceDisplayName;
            d->editingParameterId = selection.editingParameterId;
            d->referenceParameterId = selection.referenceParameterId;
            if (editingParameterChanged)
                d->editingDisplayName.clear();
            if (referenceParameterChanged)
                d->referenceDisplayName.clear();
            updateRowDisplayNames(row);

            if (editingParameterChanged || oldEditingDisplayName != d->editingDisplayName)
                Q_EMIT row->editingParameterIdChanged();
            if (referenceParameterChanged || oldReferenceDisplayName != d->referenceDisplayName)
                Q_EMIT row->referenceParameterIdChanged();
            if (editingParameterChanged || referenceParameterChanged)
                Q_EMIT row->referenceDataBindingChanged();
        }
        refreshBindings();
    }

    void ParameterEditorContextPrivate::refreshBindings() {
        ParameterViewModelBindingPrivate::get(pitchBinding)->setTarget(
            singingClip, QStringLiteral("pitch"), SingerCatalog::pitchParameterInfo(), true);
        for (auto *row : std::as_const(rows))
            refreshRowBindings(row);
    }

    void ParameterEditorContextPrivate::refreshRowBindings(ParameterEditorRow *row) {
        const auto update = [this](ParameterViewModelBinding *binding, const QString &id) {
            if (id.isEmpty()) {
                ParameterViewModelBindingPrivate::get(binding)->setTarget(singingClip, {}, {}, false);
                return;
            }
            if (const auto *definition = entry(id)) {
                ParameterViewModelBindingPrivate::get(binding)->setTarget(
                    singingClip, id, definition->parameterInfo, definition->supported);
            } else {
                SingerCatalog::ParameterInfo info;
                info.displayName = id;
                ParameterViewModelBindingPrivate::get(binding)->setTarget(
                    singingClip, id, info, supportedParameters().contains(id));
            }
        };
        auto *d = ParameterEditorRowPrivate::get(row);
        update(d->editingBinding, d->editingParameterId);
        if (!d->referenceParameterId.isEmpty() && d->referenceParameterId == d->editingParameterId)
            ParameterViewModelBindingPrivate::get(d->referenceBinding)->setTarget(nullptr, {}, {}, false);
        else
            update(d->referenceBinding, d->referenceParameterId);
    }

    void ParameterEditorContextPrivate::clearParameterSelection() {
        auto *selection = document->selectionModel();
        selection->select(nullptr, dspx::SelectionModel::ClearPreviousSelection,
                          dspx::SelectionModel::ST_None);
        pitchBinding->freeSelection()->clear();
        pitchBinding->transformFreeSelection()->clear();
        for (auto *row : std::as_const(rows)) {
            const auto *d = ParameterEditorRowPrivate::get(row);
            d->editingBinding->freeSelection()->clear();
            d->editingBinding->transformFreeSelection()->clear();
        }
    }

    const ParameterDefinitionListModel::Entry *ParameterEditorContextPrivate::entry(
        const QString &parameterId) const {
        return parameterModel->find(parameterId);
    }

    QString ParameterEditorContextPrivate::displayName(const QString &parameterId,
                                                        const QString &remembered) const {
        if (parameterId.isEmpty())
            return VisualEditor::ParameterEditorContext::tr("None");
        if (const auto *definition = entry(parameterId))
            return definition->displayName;
        return remembered.isEmpty() ? parameterId : remembered;
    }

    ParameterEditorContext::ParameterEditorContext(ProjectViewModelContext *projectContext)
        : QObject(projectContext), d_ptr(new ParameterEditorContextPrivate) {
        Q_D(ParameterEditorContext);
        d->q_ptr = this;
        d->projectContext = projectContext;
        d->initialize();
    }

    ParameterEditorContext::~ParameterEditorContext() = default;

    ParameterEditorRow *ParameterEditorContextPrivate::createRow() {
        Q_Q(ParameterEditorContext);
        auto *row = ParameterEditorRowPrivate::create(q, q);
        auto *d = ParameterEditorRowPrivate::get(row);
        d->editingBinding = ParameterViewModelBindingPrivate::create(row, true);
        d->referenceBinding = ParameterViewModelBindingPrivate::create(row, false);
        ParameterViewModelBindingPrivate::get(d->editingBinding)->initialize(document, projectContext->windowHandle());
        ParameterViewModelBindingPrivate::get(d->referenceBinding)->initialize(document, projectContext->windowHandle());

        const auto activate = [this, row] { activateRow(row); };
        for (auto *controller : {d->editingBinding->interactionController(),
                                 d->editingBinding->transformInteractionController()}) {
            QObject::connect(controller, &sflow::ParameterEditorInteractionController::freeEditingStarted, q, activate);
            QObject::connect(controller, &sflow::ParameterEditorInteractionController::anchorInsertionStarted, q, activate);
            QObject::connect(controller, &sflow::ParameterEditorInteractionController::anchorMovingStarted, q, activate);
            QObject::connect(controller, &sflow::ParameterEditorInteractionController::anchorDeletionStarted, q, activate);
            QObject::connect(controller, &sflow::ParameterEditorInteractionController::anchorInterpolationChangingStarted, q, activate);
            QObject::connect(controller, &sflow::ParameterEditorInteractionController::freeRangeSelectingStarted, q, activate);
            QObject::connect(controller, &sflow::ParameterEditorInteractionController::anchorRubberBandDraggingStarted, q, activate);
        }
        for (auto *selectionController : {d->editingBinding->anchorSelectionController(),
                                          d->editingBinding->transformAnchorSelectionController()}) {
            QObject::connect(selectionController, &sflow::SelectionController::editScopeFocusedChanged, q,
                [this, row, selectionController] {
                    if (!selectionController->editScopeFocused())
                        return;
                    auto *current = currentRow();
                    if (current && current != row) {
                        const auto *currentPrivate = ParameterEditorRowPrivate::get(current);
                        auto *currentSelection = currentPrivate->editingBinding->anchorSelectionController();
                        auto *currentTransformSelection = currentPrivate->editingBinding->transformAnchorSelectionController();
                        if ((transformEditing && currentTransformSelection->editScopeFocused())
                            || (!transformEditing && currentSelection->editScopeFocused()))
                            return;
                    }
                    activateRow(row);
                });
        }

        QSet<QString> used;
        for (const auto *existingRow : std::as_const(rows))
            used.insert(existingRow->editingParameterId());
        d->editingParameterId = automaticParameterId(used);
        d->editingDisplayName = displayName(d->editingParameterId, {});
        d->referenceDisplayName = displayName({}, {});
        rows.append(row);
        refreshRowBindings(row);
        return row;
    }

    QString ParameterEditorContextPrivate::automaticParameterId(const QSet<QString> &used) const {
        const ParameterDefinitionListModel::Entry *firstParameter = nullptr;
        for (const auto &entry : parameterModel->entries()) {
            if (entry.none)
                continue;
            if (!firstParameter)
                firstParameter = &entry;
            if (entry.supported && !used.contains(entry.parameterId))
                return entry.parameterId;
        }
        return firstParameter ? firstParameter->parameterId : QString();
    }

    ParameterEditorRow *ParameterEditorContextPrivate::currentRow() const {
        if (currentRowIndex < 0 || currentRowIndex >= rows.size())
            return nullptr;
        return rows.at(currentRowIndex);
    }

    void ParameterEditorContextPrivate::activateRow(ParameterEditorRow *row) {
        Q_Q(ParameterEditorContext);
        const int index = rows.indexOf(row);
        if (index < 0 || index == currentRowIndex)
            return;
        currentRowIndex = index;
        Q_EMIT q->currentRowIndexChanged();
    }

    void ParameterEditorContextPrivate::updateRowDisplayNames(ParameterEditorRow *row) {
        auto *d = ParameterEditorRowPrivate::get(row);
        d->editingDisplayName = displayName(d->editingParameterId, d->editingDisplayName);
        d->referenceDisplayName = displayName(d->referenceParameterId, d->referenceDisplayName);
    }

    void ParameterEditorContextPrivate::refreshRowSelection(ParameterEditorRow *row) {
        if (currentRowIndex < 0 || currentRowIndex >= rows.size() || rows.at(currentRowIndex) != row)
            return;
        const auto *d = ParameterEditorRowPrivate::get(row);
        if (!singingClip || !d->editingBinding->parameterExists())
            return;
        auto *parameter = singingClip->parameters()->item(d->editingParameterId);
        if (!parameter)
            return;
        document->selectionModel()->select(nullptr,
            dspx::SelectionModel::ClearPreviousSelection,
            dspx::SelectionModel::ST_AnchorNode,
            transformEditing ? parameter->anchorTransform() : parameter->anchorEdited());
    }

    void ParameterEditorContextPrivate::setRowEditingParameterId(ParameterEditorRow *row, const QString &parameterId) {
        auto *d = ParameterEditorRowPrivate::get(row);
        if (d->editingParameterId == parameterId)
            return;
        d->editingParameterId = parameterId;
        updateRowDisplayNames(row);
        clearParameterSelection();
        refreshRowBindings(row);
        refreshRowSelection(row);
        Q_EMIT row->editingParameterIdChanged();
        Q_EMIT row->referenceDataBindingChanged();
    }

    void ParameterEditorContextPrivate::setRowReferenceParameterId(ParameterEditorRow *row, const QString &parameterId) {
        auto *d = ParameterEditorRowPrivate::get(row);
        if (d->referenceParameterId == parameterId)
            return;
        d->referenceParameterId = parameterId;
        updateRowDisplayNames(row);
        refreshRowBindings(row);
        Q_EMIT row->referenceParameterIdChanged();
        Q_EMIT row->referenceDataBindingChanged();
    }

    void ParameterEditorContextPrivate::swapRowParameters(ParameterEditorRow *row) {
        auto *d = ParameterEditorRowPrivate::get(row);
        std::swap(d->editingParameterId, d->referenceParameterId);
        std::swap(d->editingDisplayName, d->referenceDisplayName);
        clearParameterSelection();
        refreshRowBindings(row);
        refreshRowSelection(row);
        Q_EMIT row->editingParameterIdChanged();
        Q_EMIT row->referenceParameterIdChanged();
        Q_EMIT row->referenceDataBindingChanged();
    }

    dspx::SingingClip *ParameterEditorContext::singingClip() const { Q_D(const ParameterEditorContext); return d->singingClip; }
    QAbstractItemModel *ParameterEditorContext::parameterModel() const { Q_D(const ParameterEditorContext); return d->parameterModel; }
    QList<ParameterEditorRow *> ParameterEditorContext::rows() const { Q_D(const ParameterEditorContext); return d->rows; }
    int ParameterEditorContext::currentRowIndex() const { Q_D(const ParameterEditorContext); return d->currentRowIndex; }

    void ParameterEditorContext::setCurrentRowIndex(int index) {
        Q_D(ParameterEditorContext);
        if (d->rows.isEmpty())
            return;
        const int clamped = qBound(0, index, int(d->rows.size()) - 1);
        if (d->currentRowIndex == clamped)
            return;
        d->currentRowIndex = clamped;
        Q_EMIT currentRowIndexChanged();
    }

    bool ParameterEditorContext::transformEditing() const { Q_D(const ParameterEditorContext); return d->transformEditing; }

    void ParameterEditorContext::setTransformEditing(bool transformEditing) {
        Q_D(ParameterEditorContext);
        if (d->transformEditing == transformEditing)
            return;
        for (auto *row : std::as_const(d->rows))
            ParameterViewModelBindingPrivate::get(ParameterEditorRowPrivate::get(row)->editingBinding)->abortActiveEdit();
        d->transformEditing = transformEditing;
        d->clearParameterSelection();
        if (auto *row = d->currentRow())
            d->refreshRowSelection(row);
        Q_EMIT transformEditingChanged();
    }

    ParameterViewModelBinding *ParameterEditorContext::pitchBinding() const { Q_D(const ParameterEditorContext); return d->pitchBinding; }

    sflow::FreeParameterViewModel *ParameterEditorContext::pitchMovePreview() const {
        Q_D(const ParameterEditorContext);
        return d->showPitchMovePreview ? d->pitchMovePreview : nullptr;
    }

    void ParameterEditorContext::setPitchMovePreview(const QList<DspxProject::EditedPitchPatch> &patches) {
        Q_D(ParameterEditorContext);
        const auto *clip = singingClip();
        const bool show = clip && std::ranges::any_of(patches, [clip](const auto &patch) { return patch.clip == clip; });
        if (show) {
            const auto *original = d->pitchBinding->freeEdited();
            auto values = original->slice(0, original->size());
            const auto *binding = ParameterViewModelBindingPrivate::get(d->pitchBinding);
            for (const auto &patch : patches) {
                if (patch.clip != clip)
                    continue;
                const auto replacement = binding->valuesFromDspx(patch.values);
                values.resize(std::max(values.size(), patch.firstIndex + replacement.size()));
                std::ranges::copy(replacement, values.begin() + patch.firstIndex);
            }
            d->pitchMovePreview->splice(0, d->pitchMovePreview->size(), values);
        } else if (d->showPitchMovePreview) {
            d->pitchMovePreview->splice(0, d->pitchMovePreview->size(), {});
        }
        if (show != d->showPitchMovePreview) {
            d->showPitchMovePreview = show;
            Q_EMIT pitchMovePreviewChanged();
        }
    }

    void ParameterEditorContext::setSingingClip(dspx::SingingClip *singingClip) {
        Q_D(ParameterEditorContext);
        d->setSingingClip(singingClip);
    }

    ParameterEditorRow *ParameterEditorContext::addRow() {
        Q_D(ParameterEditorContext);
        auto *row = d->createRow();
        d->currentRowIndex = int(d->rows.size()) - 1;
        Q_EMIT rowsChanged();
        Q_EMIT currentRowIndexChanged();
        return row;
    }

    void ParameterEditorContext::removeRow(ParameterEditorRow *row) {
        Q_D(ParameterEditorContext);
        if (!row || d->rows.size() <= 1)
            return;
        const int index = d->rows.indexOf(row);
        if (index < 0)
            return;

        ParameterViewModelBindingPrivate::get(ParameterEditorRowPrivate::get(row)->editingBinding)->abortActiveEdit();
        d->rows.removeAt(index);
        if (index < d->currentRowIndex)
            --d->currentRowIndex;
        else if (index == d->currentRowIndex)
            d->currentRowIndex = qMin(index, int(d->rows.size()) - 1);
        d->clearParameterSelection();
        row->deleteLater();
        Q_EMIT rowsChanged();
        Q_EMIT currentRowIndexChanged();
    }

    QVariantList ParameterEditorContext::saveParameterSelections() const {
        Q_D(const ParameterEditorContext);
        auto selectionsByArchitecture = d->parameterSelections;
        if (d->rowArchitecture)
            selectionsByArchitecture.insert(*d->rowArchitecture, d->rowParameterSelections());

        QVariantList state;
        state.reserve(selectionsByArchitecture.size());
        for (auto it = selectionsByArchitecture.cbegin(); it != selectionsByArchitecture.cend(); ++it) {
            QVariantList rows;
            rows.reserve(it.value().size());
            for (const auto &selection : it.value()) {
                rows.append(QVariantMap{
                    {"editingParameterId", selection.editingParameterId},
                    {"referenceParameterId", selection.referenceParameterId},
                });
            }
            state.append(QVariantMap{{"architectureId", it.key()}, {"rows", rows}});
        }
        return state;
    }

    void ParameterEditorContext::restoreParameterSelections(const QVariantList &state) {
        Q_D(ParameterEditorContext);
        d->parameterSelections.clear();
        for (const auto &value : state) {
            const auto architecture = value.toMap();
            const auto rows = architecture.value("rows").toList();
            const auto rowCount = qMin(rows.size(), d->rows.size());
            QList<ParameterEditorContextPrivate::ParameterSelection> selections;
            selections.reserve(rowCount);
            for (qsizetype i = 0; i < rowCount; ++i) {
                const auto row = rows.at(i).toMap();
                selections.append({row.value("editingParameterId").toString(), row.value("referenceParameterId").toString()});
            }
            d->parameterSelections.insert(architecture.value("architectureId").toString(), std::move(selections));
        }

        if (d->rowArchitecture)
            d->applyParameterSelections(d->parameterSelections.value(*d->rowArchitecture));
    }
}

#include "moc_ParameterEditorContext.cpp"
