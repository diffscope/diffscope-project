// SPDX-FileCopyrightText: Team OpenVPI
// SPDX-License-Identifier: Apache-2.0

#include "EditActionsAddOn.h"

#include <algorithm>

#include <QLoggingCategory>
#include <QQmlComponent>
#include <QtGlobal>

#include <CoreApi/runtimeinterface.h>

#include <QAKCore/actioncontext.h>

#include <dspxmodelORM/Clip.h>
#include <dspxmodelORM/ClipSequence.h>
#include <dspxmodelORM/Label.h>
#include <dspxmodelSelectionModel/LabelSelectionModel.h>
#include <dspxmodelORM/LabelSequence.h>
#include <dspxmodelORM/Model.h>
#include <dspxmodelORM/Note.h>
#include <dspxmodelSelectionModel/NoteSelectionModel.h>
#include <dspxmodelORM/NoteSequence.h>
#include <dspxmodelSelectionModel/SelectionModel.h>
#include <dspxmodelORM/SingingClip.h>
#include <dspxmodelORM/Tempo.h>
#include <dspxmodelSelectionModel/TempoSelectionModel.h>
#include <dspxmodelORM/TempoSequence.h>
#include <dspxmodelORM/Track.h>
#include <dspxmodelORM/TrackList.h>
#include <dspxmodelSelectionModel/TrackSelectionModel.h>
#include <dspxmodelSelectionModel/NoteSelectionModel.h>
#include <dspxmodelORM/Note.h>

#include <transactional/TransactionController.h>

#include <dspxproject/Document.h>
#include <dspxproject/ProjectDocumentContext.h>

#include <notifications/NotificationMessage.h>

#include <coreplugin/CoreInterface.h>
#include <coreplugin/ProjectWindowInterface.h>

namespace Core::Internal {

    Q_STATIC_LOGGING_CATEGORY(lcEditActionsAddOn, "diffscope.core.editactionsaddon")

    using Direction = EditActionsAddOn::ShiftCursorDirection;

    static bool isBackward(Direction direction) {
        return direction == EditActionsAddOn::ShiftCursorDirection_Left
            || direction == EditActionsAddOn::ShiftCursorDirection_Up;
    }

    template<typename Sequence, typename Item>
    static Item *advanceInSequence(Sequence *sequence, Item *current, bool backward) {
        return current ? (backward ? current->previousItem() : current->nextItem())
                       : sequence->firstItem();
    }

    static dspx::Label *resolveLabelTarget(dspx::Model *model, dspx::Label *current, bool backward) {
        return advanceInSequence(model->labels(), current, backward);
    }

    static dspx::Tempo *resolveTempoTarget(dspx::Model *model, dspx::Tempo *current, bool backward) {
        return advanceInSequence(model->tempos(), current, backward);
    }

    static dspx::Note *resolveNoteTarget(dspx::SelectionModel *selectionModel, dspx::Note *current, bool backward) {
        auto *noteSequence = selectionModel->noteSelectionModel()->noteSequenceWithSelectedItems();
        return advanceInSequence(noteSequence, current, backward);
    }

    static dspx::Track *resolveTrackTarget(dspx::Model *model, dspx::Track *current, bool backward) {
        const auto items = model->tracks()->items();
        if (items.isEmpty()) {
            return nullptr;
        }
        if (!current) {
            return items.front();
        }

        const auto index = items.indexOf(current);
        Q_ASSERT(index >= 0);

        if (backward && index > 0) {
            return items.at(index - 1);
        }
        if (!backward && index + 1 < items.size()) {
            return items.at(index + 1);
        }
        return items.at(index);
    }

    EditActionsAddOn::EditActionsAddOn(QObject *parent) : WindowInterfaceAddOn(parent) {
        m_pitchOutOfRangeNotification = new Notifications::NotificationMessage(this);
        m_pitchOutOfRangeNotification->setTitle(tr("Cannot Shift Notes"));
        m_pitchOutOfRangeNotification->setText(tr("Pitch out of range"));
        m_pitchOutOfRangeNotification->setIcon(SVS::SVSCraft::Warning);
    }

    EditActionsAddOn::~EditActionsAddOn() = default;

    void EditActionsAddOn::initialize() {
        auto windowInterface = windowHandle()->cast<ProjectWindowInterface>();
        QQmlComponent component(RuntimeInterface::qmlEngine(), "DiffScope.Core", "EditActionsAddOnActions");
        if (component.isError()) {
            qFatal() << component.errorString();
        }
        auto o = component.createWithInitialProperties({
            {"addOn", QVariant::fromValue(this)},
        });
        if (!o) {
            qFatal() << component.errorString();
        }
        o->setParent(this);
        o->setProperty("context", QVariant::fromValue(windowInterface->actionContext()));
    }

    void EditActionsAddOn::extensionsInitialized() {
        auto *context = windowHandle()->cast<ProjectWindowInterface>()->projectDocumentContext();
        connect(context, &DspxProject::ProjectDocumentContext::reloaded, this, &EditActionsAddOn::selectFirstSingingClip);
        connect(context, &DspxProject::ProjectDocumentContext::currentFileReloaded, this, &EditActionsAddOn::selectFirstSingingClip);
    }

    bool EditActionsAddOn::delayedInitialize() {
        selectFirstSingingClip();
        return WindowInterfaceAddOn::delayedInitialize();
    }

    void EditActionsAddOn::selectFirstSingingClip() {
        auto *document = windowHandle()->cast<ProjectWindowInterface>()->projectDocumentContext()->document();
        const auto tracks = document->model()->tracks()->items();
        for (auto *track : tracks) {
            for (auto *clip : track->clips()->asRange()) {
                if (clip->kind() != dspx::Clip::Singing) {
                    continue;
                }
                auto *singingClip = static_cast<dspx::SingingClip *>(clip);
                document->selectionModel()->select(nullptr, dspx::SelectionModel::Select, dspx::SelectionModel::ST_Note, singingClip->notes());
                return;
            }
        }
    }

    void EditActionsAddOn::shiftCursor(ShiftCursorDirection direction) {
        auto *document = windowHandle()->cast<ProjectWindowInterface>()->projectDocumentContext()->document();
        auto *selectionModel = document->selectionModel();
        auto *model = document->model();

        const auto selectionType = selectionModel->selectionType();
        auto *currentItem = selectionModel->currentItem();
        const bool backward = isBackward(direction);

        QObject *target = nullptr;
        switch (selectionType) {
            case dspx::SelectionModel::ST_None:
            case dspx::SelectionModel::ST_FreeParameter:
                return;
            case dspx::SelectionModel::ST_AnchorNode:
                // TODO support anchor node cursor shifting
                break;
            case dspx::SelectionModel::ST_DynamicMixingAnchor:
                break;
            case dspx::SelectionModel::ST_Clip:
                // TODO support clip cursor shifting
                break;
            case dspx::SelectionModel::ST_Label:
                target = resolveLabelTarget(model, static_cast<dspx::Label *>(currentItem), backward);
                break;
            case dspx::SelectionModel::ST_Note:
                target = resolveNoteTarget(selectionModel, static_cast<dspx::Note *>(currentItem), backward);
                break;
            case dspx::SelectionModel::ST_Tempo:
                target = resolveTempoTarget(model, static_cast<dspx::Tempo *>(currentItem), backward);
                break;
            case dspx::SelectionModel::ST_Track:
                target = resolveTrackTarget(model, static_cast<dspx::Track *>(currentItem), backward);
                break;
        }

        if (target) {
            selectionModel->select(target, dspx::SelectionModel::SetCurrentItem);
        }
    }
    void EditActionsAddOn::selectCurrent() {
        auto selectionModel = windowHandle()->cast<ProjectWindowInterface>()->projectDocumentContext()->document()->selectionModel();
        if (!selectionModel->currentItem())
            return;
        selectionModel->select(selectionModel->currentItem(), dspx::SelectionModel::ClearPreviousSelection | dspx::SelectionModel::Select);
    }
    void EditActionsAddOn::multipleSelectCurrent() {
        auto selectionModel = windowHandle()->cast<ProjectWindowInterface>()->projectDocumentContext()->document()->selectionModel();
        if (!selectionModel->currentItem())
            return;
        selectionModel->select(selectionModel->currentItem(), dspx::SelectionModel::Toggle);
    }
    void EditActionsAddOn::shiftNotes(int semitone) {
        auto windowInterface = windowHandle()->cast<ProjectWindowInterface>();
        auto *document = windowInterface->projectDocumentContext()->document();
        const auto notes = document->selectionModel()->noteSelectionModel()->selectedItems();
        if (!notes.isEmpty() && (semitone < -127 || semitone > 127)) {
            windowInterface->sendNotification(m_pitchOutOfRangeNotification, ProjectWindowInterface::AutoHide);
            return;
        }
        QList<NoteMove> moves;
        moves.reserve(notes.size());
        for (auto *note : notes)
            moves.append({.note = note, .keyNumber = note->keyNumber() + semitone});
        document->transactionController()->beginScopedTransaction(tr("Shifting pitch of %Ln note(s)", nullptr, static_cast<int>(moves.size())), [=, this] {
            const auto result = CoreInterface::moveNotes(document, moves);
            if (result == NoteMoveResult::KeyNumberOutOfRange)
                windowInterface->sendNotification(m_pitchOutOfRangeNotification, ProjectWindowInterface::AutoHide);
            return result == NoteMoveResult::Changed;
        }, [windowInterface] {
            qCWarning(lcEditActionsAddOn) << "The note pitch shift transaction could not be started.";
            windowInterface->sendOperationConflictNotification();
        });
    }

}
