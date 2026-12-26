// SPDX-FileCopyrightText: Team OpenVPI
// SPDX-License-Identifier: LGPL-3.0-or-later

#ifndef DIFFSCOPE_AUDIO_VISUALIZER_NOTEMIDIPREVIEWADDON_H
#define DIFFSCOPE_AUDIO_VISUALIZER_NOTEMIDIPREVIEWADDON_H

#include <optional>

#include <QMetaObject>
#include <QPointer>
#include <QtTypes>

#include <CoreApi/windowinterface.h>

class QTimer;

namespace sflow {
    class NoteViewModel;
}

namespace Audio {
    class MidiInputContext;
}

namespace VisualEditor {
    class PianoRollPanelInterface;
    class ProjectViewModelContext;
}

namespace AudioVisualizer::Internal {

    class NoteMidiPreviewAddOn : public Core::WindowInterfaceAddOn {
        Q_OBJECT
    public:
        explicit NoteMidiPreviewAddOn(QObject *parent = nullptr);
        ~NoteMidiPreviewAddOn() override;

        void initialize() override;
        void extensionsInitialized() override;

    private:
        enum class HeldOperation {
            None,
            Move,
            AdjustLength,
            Draw,
            Split,
        };

        enum class ShortOperation {
            None,
            DoubleClickInsert,
            LyricEdit,
        };

        void sendNoteOn(int key);
        void sendNoteOff(int key);
        void updateHeldKey(int key);
        void attachHeldNote(sflow::NoteViewModel *note, bool trackKeyChanges);
        void beginHeldNotePreview(HeldOperation operation, sflow::NoteViewModel *note, bool trackKeyChanges);
        void beginDrawPreview();
        void stopHeldPreview();
        void triggerShortPreview(ShortOperation operation, int key);
        void stopShortPreview();
        void stopAllPreview();
        void handleOptionsChanged();

        QPointer<Audio::MidiInputContext> m_inputContext;
        QPointer<VisualEditor::PianoRollPanelInterface> m_pianoRoll;
        QPointer<VisualEditor::ProjectViewModelContext> m_viewModelContext;
        const quint64 m_sourceId;

        HeldOperation m_heldOperation = HeldOperation::None;
        std::optional<int> m_heldKey;
        QPointer<sflow::NoteViewModel> m_heldNote;
        QMetaObject::Connection m_heldNoteKeyConnection;
        QMetaObject::Connection m_heldNoteDestroyedConnection;
        QMetaObject::Connection m_drawInsertedConnection;

        ShortOperation m_shortOperation = ShortOperation::None;
        std::optional<int> m_shortKey;
        QTimer *m_shortTimer{};
    };

}

#endif // DIFFSCOPE_AUDIO_VISUALIZER_NOTEMIDIPREVIEWADDON_H
