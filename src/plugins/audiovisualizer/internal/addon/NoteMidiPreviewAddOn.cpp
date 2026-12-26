// SPDX-FileCopyrightText: Team OpenVPI
// SPDX-License-Identifier: LGPL-3.0-or-later

#include "NoteMidiPreviewAddOn.h"

#include <QQuickItem>
#include <QTimer>

#include <ScopicFlowCore/NoteEditLayerInteractionController.h>
#include <ScopicFlowCore/NoteViewModel.h>
#include <ScopicFlowCore/RangeSequenceViewModel.h>
#include <ScopicFlowCore/SelectionController.h>
#include <TalcsMidi/MidiInputEvent.h>
#include <TalcsMidi/MidiMessage.h>

#include <coreplugin/ProjectWindowInterface.h>

#include <audio/MidiInputContext.h>
#include <audiovisualizer/internal/NotePreviewSettings.h>
#include <dspxproject/ProjectDocumentContext.h>
#include <visualeditor/PianoRollPanelInterface.h>
#include <visualeditor/ProjectViewModelContext.h>

namespace AudioVisualizer::Internal {

    namespace {

        constexpr int previewChannel = 1;
        constexpr quint8 previewVelocity = 100;

        bool isValidMidiKey(int key) {
            return key >= 0 && key <= 127;
        }

    }

    NoteMidiPreviewAddOn::NoteMidiPreviewAddOn(QObject *parent)
        : WindowInterfaceAddOn(parent), m_sourceId(talcs::MidiInputEvent::createSourceId()) {
    }

    NoteMidiPreviewAddOn::~NoteMidiPreviewAddOn() {
        if (m_shortTimer)
            m_shortTimer->stop();
        if (m_inputContext)
            m_inputContext->submitPreviewEvent({{}, m_sourceId, talcs::MidiInputEvent::SourceStopped});
    }

    void NoteMidiPreviewAddOn::initialize() {
    }

    void NoteMidiPreviewAddOn::extensionsInitialized() {
        const auto *window = windowHandle()->cast<Core::ProjectWindowInterface>();
        m_pianoRoll = VisualEditor::PianoRollPanelInterface::of(window);
        m_viewModelContext = VisualEditor::ProjectViewModelContext::of(window);
        m_inputContext = Audio::MidiInputContext::instance();
        if (!m_pianoRoll || !m_viewModelContext || !m_inputContext)
            return;

        m_shortTimer = new QTimer(this);
        m_shortTimer->setSingleShot(true);
        connect(m_shortTimer, &QTimer::timeout, this, &NoteMidiPreviewAddOn::stopShortPreview);

        if (auto *documentContext = window->projectDocumentContext())
            connect(documentContext, &DspxProject::ProjectDocumentContext::aboutToReload, this, &NoteMidiPreviewAddOn::stopAllPreview);

        if (auto *settings = NotePreviewSettings::instance())
            connect(settings, &NotePreviewSettings::optionsChanged, this, &NoteMidiPreviewAddOn::handleOptionsChanged);

        const auto *controller = m_pianoRoll->noteEditLayerInteractionController();
        if (!controller)
            return;

        connect(controller, &sflow::NoteEditLayerInteractionController::movingStarted, this,
                [this](QQuickItem *, sflow::NoteViewModel *item, sflow::NoteEditLayerInteractionController::MoveFlag) {
                    const auto *settings = NotePreviewSettings::instance();
                    if (!settings || !settings->options().moveEnabled)
                        return;
                    beginHeldNotePreview(HeldOperation::Move, item, true);
                });
        connect(controller, &sflow::NoteEditLayerInteractionController::movingCommitted, this,
                [this](QQuickItem *, sflow::NoteViewModel *) {
                    if (m_heldOperation == HeldOperation::Move)
                        stopHeldPreview();
                });
        connect(controller, &sflow::NoteEditLayerInteractionController::movingAborted, this,
                [this](QQuickItem *, sflow::NoteViewModel *) {
                    if (m_heldOperation == HeldOperation::Move)
                        stopHeldPreview();
                });

        connect(controller, &sflow::NoteEditLayerInteractionController::adjustLengthStarted, this,
                [this](QQuickItem *, sflow::NoteViewModel *item, sflow::NoteEditLayerInteractionController::AdjustLengthEdge) {
                    const auto *settings = NotePreviewSettings::instance();
                    if (!settings || !settings->options().adjustLengthEnabled)
                        return;
                    beginHeldNotePreview(HeldOperation::AdjustLength, item, false);
                });
        connect(controller, &sflow::NoteEditLayerInteractionController::adjustLengthCommitted, this,
                [this](QQuickItem *, sflow::NoteViewModel *, sflow::NoteEditLayerInteractionController::AdjustLengthEdge) {
                    if (m_heldOperation == HeldOperation::AdjustLength)
                        stopHeldPreview();
                });
        connect(controller, &sflow::NoteEditLayerInteractionController::adjustLengthAborted, this,
                [this](QQuickItem *, sflow::NoteViewModel *, sflow::NoteEditLayerInteractionController::AdjustLengthEdge) {
                    if (m_heldOperation == HeldOperation::AdjustLength)
                        stopHeldPreview();
                });

        connect(controller, &sflow::NoteEditLayerInteractionController::drawingStarted, this,
                [this](QQuickItem *) {
                    const auto *settings = NotePreviewSettings::instance();
                    if (!settings || !settings->options().drawEnabled)
                        return;
                    beginDrawPreview();
                });
        connect(controller, &sflow::NoteEditLayerInteractionController::drawingCommitted, this,
                [this](QQuickItem *) {
                    if (m_heldOperation == HeldOperation::Draw)
                        stopHeldPreview();
                });
        connect(controller, &sflow::NoteEditLayerInteractionController::drawingAborted, this,
                [this](QQuickItem *) {
                    if (m_heldOperation == HeldOperation::Draw)
                        stopHeldPreview();
                });

        connect(controller, &sflow::NoteEditLayerInteractionController::splitStarted, this,
                [this](QQuickItem *, int) {
                    const auto *settings = NotePreviewSettings::instance();
                    if (!settings || !settings->options().splitEnabled)
                        return;
                    auto *selectionController = m_viewModelContext ? m_viewModelContext->noteSelectionController() : nullptr;
                    auto *note = selectionController ? qobject_cast<sflow::NoteViewModel *>(selectionController->currentItem()) : nullptr;
                    beginHeldNotePreview(HeldOperation::Split, note, false);
                });
        connect(controller, &sflow::NoteEditLayerInteractionController::splitCommitted, this,
                [this](QQuickItem *, int) {
                    if (m_heldOperation == HeldOperation::Split)
                        stopHeldPreview();
                });
        connect(controller, &sflow::NoteEditLayerInteractionController::splitAborted, this,
                [this](QQuickItem *) {
                    if (m_heldOperation == HeldOperation::Split)
                        stopHeldPreview();
                });

        connect(controller, &sflow::NoteEditLayerInteractionController::doubleClicked, this,
                [this](QQuickItem *, int, int key) {
                    const auto *settings = NotePreviewSettings::instance();
                    if (!settings || !settings->options().doubleClickInsertEnabled)
                        return;
                    if (!m_pianoRoll || !m_pianoRoll->editingClip())
                        return;
                    triggerShortPreview(ShortOperation::DoubleClickInsert, key);
                });

        const auto handleInPlaceEdit = [this](QQuickItem *, sflow::NoteViewModel *item, sflow::NoteEditLayerInteractionController::InPlaceEditOperation operation) {
            if (operation != sflow::NoteEditLayerInteractionController::StartEditing || !item)
                return;
            const auto *settings = NotePreviewSettings::instance();
            if (!settings || !settings->options().lyricEditEnabled)
                return;
            triggerShortPreview(ShortOperation::LyricEdit, item->key());
        };
        connect(controller, &sflow::NoteEditLayerInteractionController::lyricInPlaceEditOperationTriggered, this, handleInPlaceEdit);
        connect(controller, &sflow::NoteEditLayerInteractionController::additionalTextInPlaceEditOperationTriggered, this, handleInPlaceEdit);
    }

    void NoteMidiPreviewAddOn::sendNoteOn(int key) {
        if (m_inputContext && isValidMidiKey(key))
            m_inputContext->submitPreviewEvent({talcs::MidiMessage::noteOn(previewChannel, key, previewVelocity), m_sourceId});
    }

    void NoteMidiPreviewAddOn::sendNoteOff(int key) {
        if (m_inputContext && isValidMidiKey(key))
            m_inputContext->submitPreviewEvent({talcs::MidiMessage::noteOff(previewChannel, key), m_sourceId});
    }

    void NoteMidiPreviewAddOn::updateHeldKey(int key) {
        if (!isValidMidiKey(key))
            return;
        if (m_heldKey && *m_heldKey == key)
            return;
        if (m_heldKey)
            sendNoteOff(*m_heldKey);
        m_heldKey = key;
        sendNoteOn(key);
    }

    void NoteMidiPreviewAddOn::attachHeldNote(sflow::NoteViewModel *note, bool trackKeyChanges) {
        m_heldNote = note;
        updateHeldKey(note->key());
        if (trackKeyChanges) {
            m_heldNoteKeyConnection = connect(note, &sflow::NoteViewModel::keyChanged, this, [this] {
                if (m_heldNote)
                    updateHeldKey(m_heldNote->key());
            });
        }
        m_heldNoteDestroyedConnection = connect(note, &QObject::destroyed, this, [this] {
            stopHeldPreview();
        });
    }

    void NoteMidiPreviewAddOn::beginHeldNotePreview(HeldOperation operation, sflow::NoteViewModel *note, bool trackKeyChanges) {
        stopHeldPreview();
        stopShortPreview();
        if (!note)
            return;
        m_heldOperation = operation;
        attachHeldNote(note, trackKeyChanges);
    }

    void NoteMidiPreviewAddOn::beginDrawPreview() {
        stopHeldPreview();
        stopShortPreview();
        if (!m_pianoRoll || !m_viewModelContext)
            return;
        auto *clip = m_pianoRoll->editingClip();
        auto *sequence = clip ? m_viewModelContext->getNoteSequenceViewModel(clip) : nullptr;
        if (!sequence)
            return;
        m_heldOperation = HeldOperation::Draw;
        m_drawInsertedConnection = connect(sequence, &sflow::RangeSequenceViewModel::itemInserted, this, [this](QObject *item) {
            if (m_heldOperation != HeldOperation::Draw || m_heldNote)
                return;
            auto *note = qobject_cast<sflow::NoteViewModel *>(item);
            if (!note)
                return;
            disconnect(m_drawInsertedConnection);
            attachHeldNote(note, true);
        });
    }

    void NoteMidiPreviewAddOn::stopHeldPreview() {
        disconnect(m_drawInsertedConnection);
        disconnect(m_heldNoteKeyConnection);
        disconnect(m_heldNoteDestroyedConnection);
        m_heldNote = nullptr;
        m_heldOperation = HeldOperation::None;
        if (m_heldKey) {
            const int key = *m_heldKey;
            m_heldKey.reset();
            sendNoteOff(key);
        }
    }

    void NoteMidiPreviewAddOn::triggerShortPreview(ShortOperation operation, int key) {
        if (!isValidMidiKey(key) || !m_shortTimer)
            return;
        stopShortPreview();
        m_shortOperation = operation;
        m_shortKey = key;
        sendNoteOn(key);
        const int durationMs = NotePreviewSettings::instance()
            ? NotePreviewSettings::instance()->options().shortPreviewDurationMs
            : NotePreviewSettings::defaultShortPreviewDurationMs;
        m_shortTimer->start(durationMs);
    }

    void NoteMidiPreviewAddOn::stopShortPreview() {
        if (m_shortTimer)
            m_shortTimer->stop();
        m_shortOperation = ShortOperation::None;
        if (m_shortKey) {
            const int key = *m_shortKey;
            m_shortKey.reset();
            sendNoteOff(key);
        }
    }

    void NoteMidiPreviewAddOn::stopAllPreview() {
        stopHeldPreview();
        stopShortPreview();
    }

    void NoteMidiPreviewAddOn::handleOptionsChanged() {
        const auto *settings = NotePreviewSettings::instance();
        if (!settings)
            return;
        const auto &options = settings->options();
        const bool heldEnabled = [this, &options] {
            switch (m_heldOperation) {
                case HeldOperation::None:
                    return true;
                case HeldOperation::Move:
                    return options.moveEnabled;
                case HeldOperation::AdjustLength:
                    return options.adjustLengthEnabled;
                case HeldOperation::Draw:
                    return options.drawEnabled;
                case HeldOperation::Split:
                    return options.splitEnabled;
            }
            return true;
        }();
        if (!heldEnabled)
            stopHeldPreview();

        const bool shortEnabled = [this, &options] {
            switch (m_shortOperation) {
                case ShortOperation::None:
                    return true;
                case ShortOperation::DoubleClickInsert:
                    return options.doubleClickInsertEnabled;
                case ShortOperation::LyricEdit:
                    return options.lyricEditEnabled;
            }
            return true;
        }();
        if (!shortEnabled)
            stopShortPreview();
    }

}

#include "moc_NoteMidiPreviewAddOn.cpp"
