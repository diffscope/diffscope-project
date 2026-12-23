// SPDX-FileCopyrightText: Team OpenVPI
// SPDX-License-Identifier: LGPL-3.0-or-later

#include "EditorModuleBridge.h"

#include <algorithm>
#include <cmath>
#include <exception>
#include <limits>
#include <optional>

#include <QBuffer>
#include <QImage>
#include <QJSEngine>
#include <QSet>
#include <QStringList>
#include <QVariant>

#include <SVSCraftCore/MusicTime.h>
#include <SVSCraftCore/MusicTimeline.h>

#include <ScopicFlowCore/ClavierViewModel.h>
#include <ScopicFlowCore/TimeLayoutViewModel.h>
#include <ScopicFlowCore/TimeViewModel.h>

#include <dspxmodelORM/AnchorNode.h>
#include <dspxmodelORM/AnchorNodeSequence.h>
#include <dspxmodelORM/Clip.h>
#include <dspxmodelORM/ClipSequence.h>
#include <dspxmodelORM/DynamicMixingAnchor.h>
#include <dspxmodelORM/DynamicMixingAnchorSequence.h>
#include <dspxmodelORM/KeySignature.h>
#include <dspxmodelORM/Label.h>
#include <dspxmodelORM/Model.h>
#include <dspxmodelORM/Note.h>
#include <dspxmodelORM/NoteSequence.h>
#include <dspxmodelORM/Parameter.h>
#include <dspxmodelORM/ParameterMap.h>
#include <dspxmodelORM/Phoneme.h>
#include <dspxmodelORM/PhonemeSequence.h>
#include <dspxmodelORM/SingingClip.h>
#include <dspxmodelORM/Sources.h>
#include <dspxmodelORM/Tempo.h>
#include <dspxmodelORM/TimeSignature.h>
#include <dspxmodelORM/Track.h>
#include <dspxmodelORM/TrackList.h>
#include <dspxmodelSelectionModel/SelectionModel.h>

#include <dspxproject/Document.h>
#include <dspxproject/ProjectDocumentContext.h>
#include <dspxproject/ProjectTimeline.h>

#include <singercatalog/ArchitectureInfo.h>

#include <coreplugin/ProjectWindowInterface.h>

#include <visualeditor/AdditionalTrackLoader.h>
#include <visualeditor/ArrangementPanelInterface.h>
#include <visualeditor/DynamicMixingEditorContext.h>
#include <visualeditor/MixerPanelInterface.h>
#include <visualeditor/ParameterEditorContext.h>
#include <visualeditor/ParameterEditorRow.h>
#include <visualeditor/PianoRollPanelInterface.h>
#include <visualeditor/PositionAlignmentManipulator.h>
#include <visualeditor/ProjectEditorInterface.h>
#include <visualeditor/ProjectViewModelContext.h>
#include <visualeditor/AutoPageScrollingManipulator.h>

#include <batchprocess/DocumentInterface.h>
#include <batchprocess/BatchProcessInterface.h>
#include <batchprocess/ScriptExecutionContext.h>

namespace EditorBatchProcessModule::Internal {

    using namespace VisualEditor;
    using BatchProcess::DocumentInterface;

    namespace {

        constexpr double ArrangementDefaultPixelDensity = 0.04;
        constexpr double PianoRollDefaultPixelDensity = 0.2;
        constexpr double ClavierDefaultPixelDensity = 24.0;

        bool isEditorWindowOpen(Core::ProjectWindowInterface *window) {
            if (!window || window->isEffectivelyClosed())
                return false;
            auto *document = window->projectDocumentContext()->document();
            return document && DocumentInterface::instance()->documentForObject(document) == document;
        }

        QString snapDurationName(PositionAlignmentManipulator::Duration duration) {
            switch (duration) {
                case PositionAlignmentManipulator::Auto: return QStringLiteral("auto");
                case PositionAlignmentManipulator::Unset: return QStringLiteral("none");
                case PositionAlignmentManipulator::Note1st: return QStringLiteral("whole");
                case PositionAlignmentManipulator::Note2nd: return QStringLiteral("half");
                case PositionAlignmentManipulator::Note4th: return QStringLiteral("quarter");
                case PositionAlignmentManipulator::Note8th: return QStringLiteral("eighth");
                case PositionAlignmentManipulator::Note16th: return QStringLiteral("sixteenth");
                case PositionAlignmentManipulator::Note32nd: return QStringLiteral("thirtySecond");
                case PositionAlignmentManipulator::Note64th: return QStringLiteral("sixtyFourth");
                case PositionAlignmentManipulator::Note128th: return QStringLiteral("oneHundredTwentyEighth");
            }
            return QStringLiteral("none");
        }

        std::optional<PositionAlignmentManipulator::Duration> snapDuration(const QString &name) {
            if (name == QStringLiteral("auto"))
                return PositionAlignmentManipulator::Auto;
            if (name == QStringLiteral("none"))
                return PositionAlignmentManipulator::Unset;
            if (name == QStringLiteral("whole"))
                return PositionAlignmentManipulator::Note1st;
            if (name == QStringLiteral("half"))
                return PositionAlignmentManipulator::Note2nd;
            if (name == QStringLiteral("quarter"))
                return PositionAlignmentManipulator::Note4th;
            if (name == QStringLiteral("eighth"))
                return PositionAlignmentManipulator::Note8th;
            if (name == QStringLiteral("sixteenth"))
                return PositionAlignmentManipulator::Note16th;
            if (name == QStringLiteral("thirtySecond"))
                return PositionAlignmentManipulator::Note32nd;
            if (name == QStringLiteral("sixtyFourth"))
                return PositionAlignmentManipulator::Note64th;
            if (name == QStringLiteral("oneHundredTwentyEighth"))
                return PositionAlignmentManipulator::Note128th;
            return std::nullopt;
        }

        QString snapTupletName(PositionAlignmentManipulator::Tuplet tuplet) {
            switch (tuplet) {
                case PositionAlignmentManipulator::None: return QStringLiteral("none");
                case PositionAlignmentManipulator::Triplet: return QStringLiteral("triplet");
                case PositionAlignmentManipulator::Quintuplet: return QStringLiteral("quintuplet");
            }
            return QStringLiteral("none");
        }

        std::optional<PositionAlignmentManipulator::Tuplet> snapTuplet(const QString &name) {
            if (name == QStringLiteral("none"))
                return PositionAlignmentManipulator::None;
            if (name == QStringLiteral("triplet"))
                return PositionAlignmentManipulator::Triplet;
            if (name == QStringLiteral("quintuplet"))
                return PositionAlignmentManipulator::Quintuplet;
            return std::nullopt;
        }

        QString arrangementToolName(ArrangementPanelInterface::Tool tool) {
            switch (tool) {
                case ArrangementPanelInterface::PointerTool: return QStringLiteral("pointer");
                case ArrangementPanelInterface::PencilTool: return QStringLiteral("pencil");
                case ArrangementPanelInterface::ScissorTool: return QStringLiteral("scissor");
                case ArrangementPanelInterface::SelectTool: return QStringLiteral("select");
                case ArrangementPanelInterface::HandTool: return QStringLiteral("hand");
            }
            return QStringLiteral("pointer");
        }

        std::optional<ArrangementPanelInterface::Tool> arrangementTool(const QString &name) {
            if (name == QStringLiteral("pointer"))
                return ArrangementPanelInterface::PointerTool;
            if (name == QStringLiteral("pencil"))
                return ArrangementPanelInterface::PencilTool;
            if (name == QStringLiteral("scissor"))
                return ArrangementPanelInterface::ScissorTool;
            if (name == QStringLiteral("select"))
                return ArrangementPanelInterface::SelectTool;
            if (name == QStringLiteral("hand"))
                return ArrangementPanelInterface::HandTool;
            return std::nullopt;
        }

        QString pianoRollToolName(PianoRollPanelInterface::Tool tool) {
            switch (tool) {
                case PianoRollPanelInterface::PointerTool: return QStringLiteral("pointer");
                case PianoRollPanelInterface::PencilTool: return QStringLiteral("pencil");
                case PianoRollPanelInterface::ScissorTool: return QStringLiteral("scissor");
                case PianoRollPanelInterface::SelectTool: return QStringLiteral("select");
                case PianoRollPanelInterface::HandTool: return QStringLiteral("hand");
                case PianoRollPanelInterface::PitchPencilTool: return QStringLiteral("pitchPencil");
                case PianoRollPanelInterface::PitchLineTool: return QStringLiteral("pitchLine");
                case PianoRollPanelInterface::PitchBrushTool: return QStringLiteral("pitchFixing");
                case PianoRollPanelInterface::PitchTransformTool: return QStringLiteral("pitchTransform");
                case PianoRollPanelInterface::PitchEraserTool: return QStringLiteral("pitchEraser");
                case PianoRollPanelInterface::PitchRangeSelectTool: return QStringLiteral("pitchRangeSelect");
                case PianoRollPanelInterface::PitchPointerTool: return QStringLiteral("pitchPointer");
                case PianoRollPanelInterface::PitchPenTool: return QStringLiteral("pitchPen");
                case PianoRollPanelInterface::PitchConvertTool: return QStringLiteral("pitchConvert");
                case PianoRollPanelInterface::PitchAnchorSelectTool: return QStringLiteral("pitchAnchorSelect");
            }
            return QStringLiteral("pointer");
        }

        std::optional<PianoRollPanelInterface::Tool> pianoRollTool(const QString &name) {
            if (name == QStringLiteral("pointer"))
                return PianoRollPanelInterface::PointerTool;
            if (name == QStringLiteral("pencil"))
                return PianoRollPanelInterface::PencilTool;
            if (name == QStringLiteral("scissor"))
                return PianoRollPanelInterface::ScissorTool;
            if (name == QStringLiteral("select"))
                return PianoRollPanelInterface::SelectTool;
            if (name == QStringLiteral("hand"))
                return PianoRollPanelInterface::HandTool;
            if (name == QStringLiteral("pitchPencil"))
                return PianoRollPanelInterface::PitchPencilTool;
            if (name == QStringLiteral("pitchLine"))
                return PianoRollPanelInterface::PitchLineTool;
            if (name == QStringLiteral("pitchFixing"))
                return PianoRollPanelInterface::PitchBrushTool;
            if (name == QStringLiteral("pitchTransform"))
                return PianoRollPanelInterface::PitchTransformTool;
            if (name == QStringLiteral("pitchEraser"))
                return PianoRollPanelInterface::PitchEraserTool;
            if (name == QStringLiteral("pitchRangeSelect"))
                return PianoRollPanelInterface::PitchRangeSelectTool;
            if (name == QStringLiteral("pitchPointer"))
                return PianoRollPanelInterface::PitchPointerTool;
            if (name == QStringLiteral("pitchPen"))
                return PianoRollPanelInterface::PitchPenTool;
            if (name == QStringLiteral("pitchConvert"))
                return PianoRollPanelInterface::PitchConvertTool;
            if (name == QStringLiteral("pitchAnchorSelect"))
                return PianoRollPanelInterface::PitchAnchorSelectTool;
            return std::nullopt;
        }

        QString mixerToolName(MixerPanelInterface::Tool tool) {
            return tool == MixerPanelInterface::HandTool ? QStringLiteral("hand") : QStringLiteral("pointer");
        }

        std::optional<MixerPanelInterface::Tool> mixerTool(const QString &name) {
            if (name == QStringLiteral("pointer"))
                return MixerPanelInterface::PointerTool;
            if (name == QStringLiteral("hand"))
                return MixerPanelInterface::HandTool;
            return std::nullopt;
        }

        bool alignTick(int tick, int interval, const QString &mode, int &result) {
            if (interval <= 0)
                return false;
            qint64 value = 0;
            if (mode == QStringLiteral("floor")) {
                value = (qint64(tick) / interval) * interval;
            } else if (mode == QStringLiteral("ceil")) {
                value = ((qint64(tick) + interval - 1) / interval) * interval;
            } else {
                value = ((qint64(tick) + interval / 2) / interval) * interval;
            }
            if (value > std::numeric_limits<int>::max())
                return false;
            result = int(value);
            return true;
        }

        QString parameterIdOf(dspx::Parameter *parameter) {
            if (!parameter || !parameter->parameterMap())
                return {};
            const auto keys = parameter->parameterMap()->keys();
            for (const auto &key : keys) {
                if (parameter->parameterMap()->item(key) == parameter)
                    return key;
            }
            return {};
        }

    }

    EditorModuleBridge::EditorModuleBridge(BatchProcess::ScriptExecutionContext *context, QJSEngine *engine)
        : QObject(engine), m_context(context), m_engine(engine) {
    }

    QJSValue EditorModuleBridge::success(const QJSValue &value) const {
        auto result = m_engine->newObject();
        result.setProperty(QStringLiteral("ok"), true);
        result.setProperty(QStringLiteral("value"), value);
        return result;
    }

    QJSValue EditorModuleBridge::failure(const QString &category, const QString &code, const QString &message) const {
        auto result = m_engine->newObject();
        result.setProperty(QStringLiteral("ok"), false);
        result.setProperty(QStringLiteral("category"), category);
        result.setProperty(QStringLiteral("code"), code);
        result.setProperty(QStringLiteral("operation"), m_operation);
        result.setProperty(QStringLiteral("message"), message.isEmpty() ? code : message);
        return result;
    }

    QJSValue EditorModuleBridge::wrap(QObject *object) const {
        if (!object)
            return QJSValue(QJSValue::NullValue);
        auto value = DocumentInterface::instance()->wrapObject(m_context, object);
        return value.isUndefined() ? QJSValue(QJSValue::NullValue) : value;
    }

    QJSValue EditorModuleBridge::tracksToJavaScript(const QList<dspx::Track *> &tracks) const {
        auto result = m_engine->newArray(tracks.size());
        for (qsizetype i = 0; i < tracks.size(); ++i)
            result.setProperty(uint(i), wrap(tracks.at(i)));
        return result;
    }

    EditorModuleBridge::EditorState *EditorModuleBridge::editor(int id) {
        const auto it = m_editors.find(id);
        return it == m_editors.end() ? nullptr : &*it;
    }

    Core::ProjectWindowInterface *EditorModuleBridge::window(int id) {
        auto *state = editor(id);
        if (!state || !state->document || !isEditorWindowOpen(state->window))
            return nullptr;
        return state->window->projectDocumentContext()->document() == state->document ? state->window.data() : nullptr;
    }

    DspxProject::Document *EditorModuleBridge::document(int id) {
        return window(id) ? editor(id)->document.data() : nullptr;
    }

    int EditorModuleBridge::editorId(Core::ProjectWindowInterface *window, DspxProject::Document *document) {
        const auto existing = m_editorIds.find(window);
        if (existing != m_editorIds.end()) {
            auto *state = editor(existing.value());
            if (state && state->window == window && state->document == document)
                return existing.value();
        }
        const int id = m_nextEditorId++;
        m_editors.insert(id, EditorState{window, document});
        m_editorIds.insert(window, id);
        return id;
    }

    int EditorModuleBridge::rowId(VisualEditor::ParameterEditorRow *row, VisualEditor::ParameterEditorContext *context, Core::ProjectWindowInterface *window) {
        const auto existing = m_rowIds.find(row);
        if (existing != m_rowIds.end())
            return existing.value();
        const int id = m_nextRowId++;
        m_rows.insert(id, RowState{row, context, window, window->projectDocumentContext()->document()});
        m_rowIds.insert(row, id);
        return id;
    }

    QJSValue EditorModuleBridge::rowInfo(int id) {
        const auto it = m_rows.find(id);
        if (it == m_rows.end()) {
            auto result = m_engine->newObject();
            result.setProperty(QStringLiteral("valid"), false);
            result.setProperty(QStringLiteral("index"), -1);
            return success(result);
        }
        auto *state = &*it;
        const auto rows = state->context ? state->context->rows() : QList<VisualEditor::ParameterEditorRow *>{};
        const int index = state->row && state->context ? int(rows.indexOf(state->row)) : -1;
        const bool valid = index >= 0 && isEditorWindowOpen(state->window)
                           && state->document && state->window->projectDocumentContext()->document() == state->document;
        auto result = m_engine->newObject();
        result.setProperty(QStringLiteral("valid"), valid);
        result.setProperty(QStringLiteral("index"), valid ? index : -1);
        if (!valid)
            return success(result);
        auto *row = state->row.data();
        result.setProperty(QStringLiteral("editingParameterId"), row->editingParameterId());
        result.setProperty(QStringLiteral("referenceParameterId"), row->referenceParameterId());
        result.setProperty(QStringLiteral("editingParameterDisplayName"), row->editingParameterDisplayName());
        result.setProperty(QStringLiteral("referenceParameterDisplayName"), row->referenceParameterDisplayName());
        auto *editing = row->editingBinding();
        auto *reference = row->referenceBinding();
        result.setProperty(QStringLiteral("editingSupported"), editing && editing->isSupported());
        result.setProperty(QStringLiteral("editingAvailable"), editing && editing->isAvailable());
        result.setProperty(QStringLiteral("editingParameterExists"), editing && editing->parameterExists());
        result.setProperty(QStringLiteral("referenceSupported"), reference && reference->isSupported());
        result.setProperty(QStringLiteral("referenceAvailable"), reference && reference->isAvailable());
        result.setProperty(QStringLiteral("referenceParameterExists"), reference && reference->parameterExists());
        return success(result);
    }

    QJSValue EditorModuleBridge::openEditor(const QJSValue &args) {
        auto *projectWindow = qobject_cast<Core::ProjectWindowInterface *>(
            DocumentInterface::instance()->unwrapObject(m_context, args.property(0)));
        if (!projectWindow || projectWindow->isEffectivelyClosed())
            return failure(QStringLiteral("core"), QStringLiteral("invalidObject"));
        auto *project = projectWindow->projectDocumentContext()->document();
        if (!project || DocumentInterface::instance()->documentForObject(project) != project)
            return failure(QStringLiteral("core"), QStringLiteral("invalidObject"));
        return success(QJSValue(editorId(projectWindow, project)));
    }

    QJSValue EditorModuleBridge::editorInfo(int id) {
        auto *state = editor(id);
        if (!state)
            return failure(QStringLiteral("core"), QStringLiteral("invalidObject"));
        auto result = m_engine->newObject();
        auto *projectWindow = window(id);
        result.setProperty(QStringLiteral("valid"), projectWindow != nullptr);
        if (projectWindow) {
            auto *projectEditor = ProjectEditorInterface::of(projectWindow);
            const auto area = projectEditor ? projectEditor->activeEditingArea() : ProjectEditorInterface::Arrangement;
            const auto name = area == ProjectEditorInterface::PianoRoll ? QStringLiteral("pianoRoll")
                              : area == ProjectEditorInterface::Mixer     ? QStringLiteral("mixer")
                                                                          : QStringLiteral("arrangement");
            result.setProperty(QStringLiteral("activeEditingArea"), name);
        } else {
            result.setProperty(QStringLiteral("activeEditingArea"), QStringLiteral("arrangement"));
        }
        return success(result);
    }

    QJSValue EditorModuleBridge::panelInfo(int id, const QString &panel) {
        auto *projectWindow = window(id);
        if (!projectWindow)
            return failure(QStringLiteral("core"), QStringLiteral("invalidObject"));
        auto result = m_engine->newObject();
        if (panel == QStringLiteral("arrangement")) {
            auto *interface = ArrangementPanelInterface::of(projectWindow);
            if (!interface)
                return failure(QStringLiteral("editor"), QStringLiteral("panelUnavailable"));
            result.setProperty(QStringLiteral("shown"), interface->isShownInWorkspace());
            result.setProperty(QStringLiteral("active"), interface->isActiveInWorkspace());
        } else if (panel == QStringLiteral("pianoRoll")) {
            auto *interface = PianoRollPanelInterface::of(projectWindow);
            if (!interface)
                return failure(QStringLiteral("editor"), QStringLiteral("panelUnavailable"));
            result.setProperty(QStringLiteral("shown"), interface->isShownInWorkspace());
            result.setProperty(QStringLiteral("active"), interface->isActiveInWorkspace());
        } else if (panel == QStringLiteral("mixer")) {
            auto *interface = MixerPanelInterface::of(projectWindow);
            if (!interface)
                return failure(QStringLiteral("editor"), QStringLiteral("panelUnavailable"));
            result.setProperty(QStringLiteral("shown"), interface->isShownInWorkspace());
            result.setProperty(QStringLiteral("active"), interface->isActiveInWorkspace());
        } else {
            return failure(QStringLiteral("editor"), QStringLiteral("unknown"));
        }
        return success(result);
    }

    QJSValue EditorModuleBridge::screenshot(int id, const QString &panel) {
        auto *projectWindow = window(id);
        if (!projectWindow)
            return failure(QStringLiteral("core"), QStringLiteral("invalidObject"));
        QImage image;
        bool shown = false;
        double width = 0;
        double height = 0;
        if (panel == QStringLiteral("arrangement")) {
            auto *interface = ArrangementPanelInterface::of(projectWindow);
            if (!interface)
                return failure(QStringLiteral("editor"), QStringLiteral("panelUnavailable"));
            shown = interface->isShownInWorkspace();
            const auto viewport = interface->viewport();
            width = viewport.viewportWidth;
            height = viewport.viewportHeight;
            if (shown && width > 0 && height > 0)
                image = interface->grabScreenshot();
        } else if (panel == QStringLiteral("pianoRoll")) {
            auto *interface = PianoRollPanelInterface::of(projectWindow);
            if (!interface)
                return failure(QStringLiteral("editor"), QStringLiteral("panelUnavailable"));
            shown = interface->isShownInWorkspace();
            const auto viewport = interface->viewport();
            width = viewport.viewportWidth;
            height = viewport.viewportHeight;
            if (shown && width > 0 && height > 0)
                image = interface->grabScreenshot();
        } else if (panel == QStringLiteral("mixer")) {
            auto *interface = MixerPanelInterface::of(projectWindow);
            if (!interface)
                return failure(QStringLiteral("editor"), QStringLiteral("panelUnavailable"));
            shown = interface->isShownInWorkspace();
            const auto viewport = interface->viewport();
            width = viewport.viewportWidth;
            height = viewport.viewportHeight;
            if (shown && width > 0 && height > 0)
                image = interface->grabScreenshot();
        } else {
            return failure(QStringLiteral("editor"), QStringLiteral("unknown"));
        }
        if (!shown || width <= 0 || height <= 0)
            return failure(QStringLiteral("editor"), QStringLiteral("panelUnavailable"));
        if (image.isNull())
            return failure(QStringLiteral("editor"), QStringLiteral("captureFailed"));
        QBuffer buffer;
        if (!buffer.open(QIODevice::WriteOnly) || !image.save(&buffer, "PNG"))
            return failure(QStringLiteral("editor"), QStringLiteral("captureFailed"));
        return success(m_engine->toScriptValue(buffer.data()));
    }

    QJSValue EditorModuleBridge::revealEntity(int id, const QJSValue &entityValue, const QJSValue &options) {
        auto *projectWindow = window(id);
        auto *file = document(id);
        if (!projectWindow || !file)
            return failure(QStringLiteral("core"), QStringLiteral("invalidObject"));
        auto *entity = DocumentInterface::instance()->unwrapObject(m_context, entityValue);
        if (!entity || DocumentInterface::instance()->documentForObject(entity) != file)
            return failure(QStringLiteral("core"), QStringLiteral("invalidObject"));

        enum class Kind { Track, Clip, Note, Phoneme, Parameter, Anchor, DynamicAnchor, Tempo, KeySignature, Label, TimeSignature };
        struct Reveal {
            Kind kind{Kind::Track};
            dspx::Track *track{};
            dspx::SingingClip *singingClip{};
            QObject *selectionTarget{};
            bool clipScoped{};
            bool global{};
            bool hasTime{};
            bool hasPitch{};
            double tick{};
            double length{};
            int minKey{};
            int maxKey{};
        } data;
        data.selectionTarget = entity;

        auto *timeline = projectWindow->projectTimeline()->musicTimeline();
        if (auto *track = qobject_cast<dspx::Track *>(entity)) {
            data.kind = Kind::Track;
            data.track = track;
        } else if (auto *clip = qobject_cast<dspx::Clip *>(entity)) {
            data.kind = Kind::Clip;
            data.track = clip->clipSequence() ? clip->clipSequence()->track() : nullptr;
            data.singingClip = qobject_cast<dspx::SingingClip *>(clip);
            data.hasTime = true;
            data.tick = clip->position();
            data.length = clip->clipLength();
        } else if (auto *note = qobject_cast<dspx::Note *>(entity)) {
            auto *sequence = note->noteSequence();
            auto *clip = sequence ? sequence->singingClip() : nullptr;
            if (!clip)
                return failure(QStringLiteral("core"), QStringLiteral("invalidObject"));
            data.kind = Kind::Note;
            data.singingClip = clip;
            data.clipScoped = true;
            data.track = clip->clipSequence() ? clip->clipSequence()->track() : nullptr;
            data.hasTime = true;
            data.tick = clip->start() + note->position();
            data.length = note->length();
            data.hasPitch = true;
            data.minKey = data.maxKey = note->keyNumber();
        } else if (auto *phoneme = qobject_cast<dspx::Phoneme *>(entity)) {
            auto *sequence = phoneme->phonemeSequence();
            auto *note = sequence ? sequence->note() : nullptr;
            auto *clip = note && note->noteSequence() ? note->noteSequence()->singingClip() : nullptr;
            if (!clip || !note)
                return failure(QStringLiteral("core"), QStringLiteral("invalidObject"));
            data.kind = Kind::Phoneme;
            data.singingClip = clip;
            data.clipScoped = true;
            data.track = clip->clipSequence() ? clip->clipSequence()->track() : nullptr;
            const double noteTick = clip->start() + note->position();
            const double noteStart = timeline->create(0, 0, qRound(noteTick)).millisecond();
            const auto *nextPhoneme = phoneme->nextItem();
            const double end = nextPhoneme ? timeline->create(noteStart + nextPhoneme->start()).totalTick() : noteTick + note->length();
            const double start = timeline->create(noteStart + phoneme->start()).totalTick();
            data.hasTime = true;
            data.tick = start;
            data.length = std::max(0.0, end - start);
            data.selectionTarget = note;
        } else if (auto *parameter = qobject_cast<dspx::Parameter *>(entity)) {
            auto *map = parameter->parameterMap();
            auto *clip = map ? map->singingClip() : nullptr;
            if (!clip)
                return failure(QStringLiteral("core"), QStringLiteral("invalidObject"));
            data.kind = Kind::Parameter;
            data.singingClip = clip;
            data.clipScoped = true;
            data.track = clip->clipSequence() ? clip->clipSequence()->track() : nullptr;
            data.hasTime = true;
            data.tick = clip->position();
            data.length = clip->clipLength();
            data.selectionTarget = clip;
        } else if (auto *anchor = qobject_cast<dspx::AnchorNode *>(entity)) {
            auto *sequence = anchor->anchorNodeSequence();
            auto *parameter = sequence ? sequence->parameter() : nullptr;
            auto *clip = parameter && parameter->parameterMap() ? parameter->parameterMap()->singingClip() : nullptr;
            if (!clip)
                return failure(QStringLiteral("core"), QStringLiteral("invalidObject"));
            data.kind = Kind::Anchor;
            data.singingClip = clip;
            data.clipScoped = true;
            data.track = clip->clipSequence() ? clip->clipSequence()->track() : nullptr;
            data.hasTime = true;
            data.tick = clip->start() + anchor->x();
            if (parameterIdOf(parameter) == QStringLiteral("pitch")) {
                const double key = SingerCatalog::ParameterInfo::fromDspxModelValue(anchor->y()) * 128.0 + 0.5;
                data.hasPitch = true;
                data.minKey = data.maxKey = std::clamp(int(std::floor(key)), 0, 127);
            }
        } else if (auto *anchor = qobject_cast<dspx::DynamicMixingAnchor *>(entity)) {
            auto *sequence = anchor->dynamicMixingAnchorSequence();
            auto *sources = sequence ? sequence->sources() : nullptr;
            auto *clip = sources ? sources->singingClip() : nullptr;
            if (!clip)
                return failure(QStringLiteral("core"), QStringLiteral("invalidObject"));
            data.kind = Kind::DynamicAnchor;
            data.singingClip = clip;
            data.clipScoped = true;
            data.track = clip->clipSequence() ? clip->clipSequence()->track() : nullptr;
            data.hasTime = true;
            data.tick = clip->start() + anchor->position();
        } else if (auto *tempo = qobject_cast<dspx::Tempo *>(entity)) {
            data.kind = Kind::Tempo;
            data.global = true;
            data.hasTime = true;
            data.tick = tempo->position();
        } else if (auto *keySignature = qobject_cast<dspx::KeySignature *>(entity)) {
            data.kind = Kind::KeySignature;
            data.global = true;
            data.hasTime = true;
            data.tick = keySignature->position();
        } else if (auto *label = qobject_cast<dspx::Label *>(entity)) {
            data.kind = Kind::Label;
            data.global = true;
            data.hasTime = true;
            data.tick = label->position();
        } else if (auto *timeSignature = qobject_cast<dspx::TimeSignature *>(entity)) {
            data.kind = Kind::TimeSignature;
            data.global = true;
            data.hasTime = true;
            data.tick = timeline->create(timeSignature->index(), 0, 0).totalTick();
            data.selectionTarget = nullptr;
        } else {
            return failure(QStringLiteral("core"), QStringLiteral("invalidObject"));
        }

        const auto requestedPanel = options.property(QStringLiteral("panel"));
        const QString panelName = requestedPanel.isUndefined() ? QStringLiteral("auto") : requestedPanel.toString();
        QString targetPanel;
        if (panelName == QStringLiteral("auto")) {
            if (data.kind == Kind::Track || data.kind == Kind::Clip) {
                targetPanel = QStringLiteral("arrangement");
            } else if (data.global) {
                auto *projectEditor = ProjectEditorInterface::of(projectWindow);
                auto *pianoRoll = PianoRollPanelInterface::of(projectWindow);
                if (projectEditor && projectEditor->activeEditingArea() == ProjectEditorInterface::PianoRoll
                    && pianoRoll && pianoRoll->viewport().viewportWidth > 0) {
                    targetPanel = QStringLiteral("pianoRoll");
                } else {
                    targetPanel = QStringLiteral("arrangement");
                }
            } else {
                targetPanel = QStringLiteral("pianoRoll");
            }
        } else {
            targetPanel = panelName;
            const bool supported = targetPanel == QStringLiteral("mixer") ? data.kind == Kind::Track
                                   : targetPanel == QStringLiteral("arrangement")
                                       ? data.kind == Kind::Track || data.kind == Kind::Clip || data.global
                                   : targetPanel == QStringLiteral("pianoRoll")
                                       ? (data.kind == Kind::Clip ? data.singingClip != nullptr : data.clipScoped || data.global)
                                       : false;
            if (!supported)
                return failure(QStringLiteral("editor"), QStringLiteral("unsupportedTarget"));
        }

        const bool select = options.property(QStringLiteral("select")).toBool();
        const bool fit = options.property(QStringLiteral("fit")).toBool();
        const auto applySelection = [&] {
            if (select && data.selectionTarget) {
                auto *selection = file->selectionModel();
                selection->select(data.selectionTarget,
                                  dspx::SelectionModel::ClearPreviousSelection | dspx::SelectionModel::Select | dspx::SelectionModel::SetCurrentItem);
            }
        };

        const double tick = std::isfinite(data.tick) ? std::max(0.0, data.tick) : 0.0;
        const double length = std::isfinite(data.length) ? std::max(0.0, data.length) : 0.0;
        const int timeStart = int(std::min<double>(std::round(tick), std::numeric_limits<int>::max()));
        const int timeLength = int(std::min<double>(std::round(length), double(std::numeric_limits<int>::max() - timeStart)));

        if (targetPanel == QStringLiteral("arrangement")) {
            auto *interface = ArrangementPanelInterface::of(projectWindow);
            if (!interface)
                return failure(QStringLiteral("editor"), QStringLiteral("panelUnavailable"));
            applySelection();
            bool available = false;
            if (data.track)
                available |= interface->scrollToTrack(data.track);
            if (data.hasTime) {
                available |= fit && data.length > 0 ? interface->fitTimeRange(timeStart, timeLength)
                                                    : interface->revealTimeRange(timeStart, timeLength);
            }
            return success(available);
        }

        if (targetPanel == QStringLiteral("pianoRoll")) {
            auto *interface = PianoRollPanelInterface::of(projectWindow);
            if (!interface)
                return failure(QStringLiteral("editor"), QStringLiteral("panelUnavailable"));
            if (fit && data.kind == Kind::Clip && data.singingClip) {
                const auto notes = data.singingClip->notes()->slice(data.singingClip->clipStart(), data.singingClip->clipLength());
                int minKey = 128;
                int maxKey = -1;
                for (auto *note : notes) {
                    if (note->length() == 0)
                        continue;
                    minKey = std::min(minKey, note->keyNumber());
                    maxKey = std::max(maxKey, note->keyNumber());
                }
                if (maxKey >= minKey) {
                    data.hasPitch = true;
                    data.minKey = minKey;
                    data.maxKey = maxKey;
                }
            }
            if (targetPanel == QStringLiteral("pianoRoll") && data.singingClip && (data.kind == Kind::Clip || data.clipScoped))
                interface->setEditingClip(data.singingClip);
            applySelection();
            bool available = false;
            if (fit && (data.length > 0 || data.hasPitch)) {
                PianoRollFitTarget fitTarget;
                if (data.hasTime && timeLength > 0)
                    fitTarget.time = TimeRange{timeStart, timeLength};
                if (data.hasPitch)
                    fitTarget.pitch = PitchRange{data.minKey, data.maxKey};
                available |= interface->fitRange(fitTarget);
            }
            PianoRollRevealTarget revealTarget;
            if (data.hasTime)
                revealTarget.time = TimeRevealRange{timeStart, timeLength};
            if (data.hasPitch)
                revealTarget.pitch = PitchRange{data.minKey, data.maxKey};
            available |= interface->revealRange(revealTarget);
            return success(available);
        }

        auto *interface = MixerPanelInterface::of(projectWindow);
        if (!interface)
            return failure(QStringLiteral("editor"), QStringLiteral("panelUnavailable"));
        applySelection();
        return success(data.track && interface->scrollToTrack(data.track));
    }

    QJSValue EditorModuleBridge::arrangement(int id, const QString &operation, const QJSValue &args) {
        auto *projectWindow = window(id);
        if (!projectWindow)
            return failure(QStringLiteral("core"), QStringLiteral("invalidObject"));
        auto *interface = ArrangementPanelInterface::of(projectWindow);
        if (!interface)
            return failure(QStringLiteral("editor"), QStringLiteral("panelUnavailable"));

        if (operation == QStringLiteral("getTool"))
            return success(QJSValue(arrangementToolName(interface->tool())));
        if (operation == QStringLiteral("setTool")) {
            const auto tool = arrangementTool(args.property(1).toString());
            if (!tool)
                return failure(QStringLiteral("type"), QStringLiteral("invalidArgument"));
            interface->setTool(*tool);
            return success();
        }
        if (operation == QStringLiteral("getAutoPageScrolling"))
            return success(QJSValue(interface->autoPageScrollingManipulator()->enabled()));
        if (operation == QStringLiteral("setAutoPageScrolling")) {
            interface->autoPageScrollingManipulator()->setEnabled(args.property(1).toBool());
            return success();
        }
        if (operation == QStringLiteral("getTrackListWidth"))
            return success(QJSValue(interface->trackListWidth()));
        if (operation == QStringLiteral("setTrackListWidth")) {
            interface->setTrackListWidth(args.property(1).toNumber());
            return success();
        }
        if (operation == QStringLiteral("resetTrackListWidth")) {
            interface->resetTrackListWidth();
            return success();
        }
        if (operation == QStringLiteral("getSnap")) {
            auto *manipulator = interface->positionAlignmentManipulator();
            const bool disabled = interface->isSnapTemporarilyDisabled();
            const int ticks = manipulator->gridInterval();
            auto result = m_engine->newObject();
            result.setProperty(QStringLiteral("duration"), snapDurationName(manipulator->duration()));
            result.setProperty(QStringLiteral("resolvedDuration"), snapDurationName(manipulator->resolvedDuration()));
            result.setProperty(QStringLiteral("tuplet"), snapTupletName(manipulator->tuplet()));
            result.setProperty(QStringLiteral("ticks"), ticks);
            result.setProperty(QStringLiteral("effectiveTicks"), disabled ? 1 : ticks);
            result.setProperty(QStringLiteral("temporarilyDisabled"), disabled);
            return success(result);
        }
        if (operation == QStringLiteral("setSnap")) {
            const auto options = args.property(1);
            auto *manipulator = interface->positionAlignmentManipulator();
            const auto durationValue = options.property(QStringLiteral("duration"));
            if (!durationValue.isUndefined()) {
                const auto duration = snapDuration(durationValue.toString());
                if (!duration)
                    return failure(QStringLiteral("type"), QStringLiteral("invalidArgument"));
                manipulator->setDuration(*duration);
            }
            const auto tupletValue = options.property(QStringLiteral("tuplet"));
            if (!tupletValue.isUndefined()) {
                const auto tuplet = snapTuplet(tupletValue.toString());
                if (!tuplet)
                    return failure(QStringLiteral("type"), QStringLiteral("invalidArgument"));
                manipulator->setTuplet(*tuplet);
            }
            return success();
        }
        if (operation == QStringLiteral("alignTick")) {
            int value = 0;
            if (!alignTick(args.property(1).toInt(), interface->positionAlignmentManipulator()->gridInterval(), args.property(2).toString(), value))
                return failure(QStringLiteral("range"), QStringLiteral("invalidRange"));
            return success(QJSValue(value));
        }
        if (operation == QStringLiteral("getViewport")) {
            const auto viewport = interface->viewport();
            auto result = m_engine->newObject();
            result.setProperty(QStringLiteral("startTick"), viewport.startTick);
            result.setProperty(QStringLiteral("visibleTicks"), viewport.visibleTicks);
            result.setProperty(QStringLiteral("endTick"), viewport.endTick);
            result.setProperty(QStringLiteral("pixelDensity"), viewport.pixelDensity);
            result.setProperty(QStringLiteral("minPixelDensity"), viewport.minPixelDensity);
            result.setProperty(QStringLiteral("maxPixelDensity"), viewport.maxPixelDensity);
            result.setProperty(QStringLiteral("trackScrollOffset"), viewport.trackScrollOffset);
            result.setProperty(QStringLiteral("totalTrackHeight"), viewport.totalTrackHeight);
            result.setProperty(QStringLiteral("viewportWidth"), viewport.viewportWidth);
            result.setProperty(QStringLiteral("viewportHeight"), viewport.viewportHeight);
            result.setProperty(QStringLiteral("visibleTracks"), tracksToJavaScript(viewport.visibleTracks));
            return success(result);
        }
        if (operation == QStringLiteral("setViewport")) {
            const auto options = args.property(1);
            ArrangementViewportOptions update;
            const auto startTick = options.property(QStringLiteral("startTick"));
            if (!startTick.isUndefined())
                update.startTick = startTick.toNumber();
            const auto pixelDensity = options.property(QStringLiteral("pixelDensity"));
            if (!pixelDensity.isUndefined())
                update.pixelDensity = pixelDensity.toNumber();
            const auto trackScrollOffset = options.property(QStringLiteral("trackScrollOffset"));
            if (!trackScrollOffset.isUndefined())
                update.trackScrollOffset = trackScrollOffset.toNumber();
            interface->setViewport(update);
            return success();
        }
        if (operation == QStringLiteral("revealTimeRange"))
            return success(interface->revealTimeRange(args.property(1).toInt(), args.property(2).toInt()));
        if (operation == QStringLiteral("fitTimeRange"))
            return success(interface->fitTimeRange(args.property(1).toInt(), args.property(2).toInt()));
        if (operation == QStringLiteral("scrollToTrack")) {
            auto *track = qobject_cast<dspx::Track *>(DocumentInterface::instance()->unwrapObject(m_context, args.property(1)));
            if (!track || DocumentInterface::instance()->documentForObject(track) != projectWindow->projectDocumentContext()->document())
                return failure(QStringLiteral("core"), QStringLiteral("invalidObject"));
            return success(interface->scrollToTrack(track));
        }
        if (operation == QStringLiteral("scrollToPlayhead"))
            return success(interface->scrollToPlayhead());
        if (operation == QStringLiteral("resetZoom")) {
            interface->resetZoom();
            return success();
        }
        return failure(QStringLiteral("core"), QStringLiteral("unsupportedOperation"));
    }

    QJSValue EditorModuleBridge::pianoRoll(int id, const QString &operation, const QJSValue &args) {
        auto *projectWindow = window(id);
        if (!projectWindow)
            return failure(QStringLiteral("core"), QStringLiteral("invalidObject"));
        auto *interface = PianoRollPanelInterface::of(projectWindow);
        if (!interface)
            return failure(QStringLiteral("editor"), QStringLiteral("panelUnavailable"));
        auto *file = projectWindow->projectDocumentContext()->document();

        if (operation == QStringLiteral("getTool"))
            return success(QJSValue(pianoRollToolName(interface->tool())));
        if (operation == QStringLiteral("setTool")) {
            const auto tool = pianoRollTool(args.property(1).toString());
            if (!tool)
                return failure(QStringLiteral("type"), QStringLiteral("invalidArgument"));
            interface->setTool(*tool);
            return success();
        }
        if (operation == QStringLiteral("isPitchToolActive"))
            return success(QJSValue(interface->isPitchToolActive()));
        if (operation == QStringLiteral("getAutoPageScrolling"))
            return success(QJSValue(interface->autoPageScrollingManipulator()->enabled()));
        if (operation == QStringLiteral("setAutoPageScrolling")) {
            interface->autoPageScrollingManipulator()->setEnabled(args.property(1).toBool());
            return success();
        }
        if (operation == QStringLiteral("isScaleHighlightEnabled"))
            return success(QJSValue(interface->isScaleHighlightEnabled()));
        if (operation == QStringLiteral("setScaleHighlightEnabled")) {
            interface->setScaleHighlightEnabled(args.property(1).toBool());
            return success();
        }
        if (operation == QStringLiteral("getImplicitNoteLength"))
            return success(QJSValue(interface->implicitNoteLength()));
        if (operation == QStringLiteral("setImplicitNoteLength")) {
            interface->setImplicitNoteLength(args.property(1).toInt());
            return success();
        }
        if (operation == QStringLiteral("getEditingClip"))
            return success(wrap(interface->editingClip()));
        if (operation == QStringLiteral("setEditingClip")) {
            const auto value = args.property(1);
            dspx::SingingClip *clip = nullptr;
            if (!value.isNull() && !value.isUndefined()) {
                clip = qobject_cast<dspx::SingingClip *>(DocumentInterface::instance()->unwrapObject(m_context, value));
                if (!clip || DocumentInterface::instance()->documentForObject(clip) != file)
                    return failure(QStringLiteral("core"), QStringLiteral("invalidObject"));
            }
            interface->setEditingClip(clip);
            if (clip && args.property(2).toBool()) {
                PianoRollRevealTarget target;
                const double start = std::max(0.0, double(clip->position()));
                const double length = std::max(0.0, double(clip->clipLength()));
                target.time = TimeRevealRange{int(std::min(start, double(std::numeric_limits<int>::max()))),
                                              int(std::min(length, double(std::numeric_limits<int>::max())))};
                interface->revealRange(target);
            }
            return success();
        }
        if (operation == QStringLiteral("editTrack")) {
            auto *track = qobject_cast<dspx::Track *>(DocumentInterface::instance()->unwrapObject(m_context, args.property(1)));
            if (!track || DocumentInterface::instance()->documentForObject(track) != file)
                return failure(QStringLiteral("core"), QStringLiteral("invalidObject"));
            return success(wrap(interface->editTrack(track)));
        }
        if (operation == QStringLiteral("editAdjacentClip"))
            return success(wrap(interface->editAdjacentClip(args.property(1).toBool())));
        if (operation == QStringLiteral("editAdjacentTrack"))
            return success(wrap(interface->editAdjacentTrack(args.property(1).toBool())));
        if (operation == QStringLiteral("isTrackOverlayVisible")) {
            auto *track = qobject_cast<dspx::Track *>(DocumentInterface::instance()->unwrapObject(m_context, args.property(1)));
            if (!track || DocumentInterface::instance()->documentForObject(track) != file)
                return failure(QStringLiteral("core"), QStringLiteral("invalidObject"));
            return success(QJSValue(interface->isTrackOverlayVisible(track)));
        }
        if (operation == QStringLiteral("setTrackOverlayVisible")) {
            auto *track = qobject_cast<dspx::Track *>(DocumentInterface::instance()->unwrapObject(m_context, args.property(1)));
            if (!track || DocumentInterface::instance()->documentForObject(track) != file)
                return failure(QStringLiteral("core"), QStringLiteral("invalidObject"));
            interface->setTrackOverlayVisible(track, args.property(2).toBool());
            return success();
        }
        if (operation == QStringLiteral("getVisibleOverlayTracks"))
            return success(tracksToJavaScript(interface->getVisibleOverlayTracks()));
        if (operation == QStringLiteral("isTrackSelectorVisible"))
            return success(QJSValue(interface->isTrackSelectorVisible()));
        if (operation == QStringLiteral("setTrackSelectorVisible")) {
            interface->setTrackSelectorVisible(args.property(1).toBool());
            return success();
        }
        if (operation == QStringLiteral("getTrackSelectorWidth"))
            return success(QJSValue(interface->trackSelectorWidth()));
        if (operation == QStringLiteral("setTrackSelectorWidth")) {
            interface->setTrackSelectorWidth(args.property(1).toNumber());
            return success();
        }
        if (operation == QStringLiteral("resetTrackSelectorWidth")) {
            interface->resetTrackSelectorWidth();
            return success();
        }
        if (operation == QStringLiteral("getSnap")) {
            auto *manipulator = interface->positionAlignmentManipulator();
            const bool disabled = interface->isSnapTemporarilyDisabled();
            const int ticks = manipulator->gridInterval();
            auto result = m_engine->newObject();
            result.setProperty(QStringLiteral("duration"), snapDurationName(manipulator->duration()));
            result.setProperty(QStringLiteral("resolvedDuration"), snapDurationName(manipulator->resolvedDuration()));
            result.setProperty(QStringLiteral("tuplet"), snapTupletName(manipulator->tuplet()));
            result.setProperty(QStringLiteral("ticks"), ticks);
            result.setProperty(QStringLiteral("effectiveTicks"), disabled ? 1 : ticks);
            result.setProperty(QStringLiteral("temporarilyDisabled"), disabled);
            return success(result);
        }
        if (operation == QStringLiteral("setSnap")) {
            const auto options = args.property(1);
            auto *manipulator = interface->positionAlignmentManipulator();
            const auto durationValue = options.property(QStringLiteral("duration"));
            if (!durationValue.isUndefined()) {
                const auto duration = snapDuration(durationValue.toString());
                if (!duration)
                    return failure(QStringLiteral("type"), QStringLiteral("invalidArgument"));
                manipulator->setDuration(*duration);
            }
            const auto tupletValue = options.property(QStringLiteral("tuplet"));
            if (!tupletValue.isUndefined()) {
                const auto tuplet = snapTuplet(tupletValue.toString());
                if (!tuplet)
                    return failure(QStringLiteral("type"), QStringLiteral("invalidArgument"));
                manipulator->setTuplet(*tuplet);
            }
            return success();
        }
        if (operation == QStringLiteral("alignTick")) {
            int value = 0;
            if (!alignTick(args.property(1).toInt(), interface->positionAlignmentManipulator()->gridInterval(), args.property(2).toString(), value))
                return failure(QStringLiteral("range"), QStringLiteral("invalidRange"));
            return success(QJSValue(value));
        }
        if (operation == QStringLiteral("getViewport")) {
            const auto viewport = interface->viewport();
            auto result = m_engine->newObject();
            result.setProperty(QStringLiteral("startTick"), viewport.startTick);
            result.setProperty(QStringLiteral("visibleTicks"), viewport.visibleTicks);
            result.setProperty(QStringLiteral("endTick"), viewport.endTick);
            result.setProperty(QStringLiteral("pixelDensity"), viewport.pixelDensity);
            result.setProperty(QStringLiteral("minPixelDensity"), viewport.minPixelDensity);
            result.setProperty(QStringLiteral("maxPixelDensity"), viewport.maxPixelDensity);
            result.setProperty(QStringLiteral("topKey"), viewport.topKey);
            result.setProperty(QStringLiteral("bottomKey"), viewport.bottomKey);
            result.setProperty(QStringLiteral("visibleKeys"), viewport.visibleKeys);
            result.setProperty(QStringLiteral("keyPixelDensity"), viewport.keyPixelDensity);
            result.setProperty(QStringLiteral("minKeyPixelDensity"), viewport.minKeyPixelDensity);
            result.setProperty(QStringLiteral("maxKeyPixelDensity"), viewport.maxKeyPixelDensity);
            result.setProperty(QStringLiteral("viewportWidth"), viewport.viewportWidth);
            result.setProperty(QStringLiteral("viewportHeight"), viewport.viewportHeight);
            return success(result);
        }
        if (operation == QStringLiteral("setViewport")) {
            const auto options = args.property(1);
            PianoRollViewportOptions update;
            const auto startTick = options.property(QStringLiteral("startTick"));
            if (!startTick.isUndefined())
                update.startTick = startTick.toNumber();
            const auto pixelDensity = options.property(QStringLiteral("pixelDensity"));
            if (!pixelDensity.isUndefined())
                update.pixelDensity = pixelDensity.toNumber();
            const auto topKey = options.property(QStringLiteral("topKey"));
            if (!topKey.isUndefined())
                update.topKey = topKey.toNumber();
            const auto keyPixelDensity = options.property(QStringLiteral("keyPixelDensity"));
            if (!keyPixelDensity.isUndefined())
                update.keyPixelDensity = keyPixelDensity.toNumber();
            interface->setViewport(update);
            return success();
        }
        if (operation == QStringLiteral("revealRange")) {
            const auto target = args.property(1);
            PianoRollRevealTarget reveal;
            const auto time = target.property(QStringLiteral("time"));
            if (time.isObject() && !time.isNull()) {
                reveal.time = TimeRevealRange{time.property(QStringLiteral("start")).toInt(),
                                              time.property(QStringLiteral("length")).isUndefined() ? 0 : time.property(QStringLiteral("length")).toInt()};
            }
            const auto pitch = target.property(QStringLiteral("pitch"));
            if (pitch.isObject() && !pitch.isNull()) {
                const int minKey = pitch.property(QStringLiteral("minKey")).toInt();
                reveal.pitch = PitchRange{minKey, pitch.property(QStringLiteral("maxKey")).isUndefined() ? minKey : pitch.property(QStringLiteral("maxKey")).toInt()};
            }
            return success(interface->revealRange(reveal));
        }
        if (operation == QStringLiteral("fitRange")) {
            const auto target = args.property(1);
            PianoRollFitTarget fitTarget;
            const auto time = target.property(QStringLiteral("time"));
            if (time.isObject() && !time.isNull()) {
                fitTarget.time = TimeRange{time.property(QStringLiteral("start")).toInt(),
                                           time.property(QStringLiteral("length")).toInt()};
            }
            const auto pitch = target.property(QStringLiteral("pitch"));
            if (pitch.isObject() && !pitch.isNull()) {
                const int minKey = pitch.property(QStringLiteral("minKey")).toInt();
                fitTarget.pitch = PitchRange{minKey, pitch.property(QStringLiteral("maxKey")).isUndefined() ? minKey : pitch.property(QStringLiteral("maxKey")).toInt()};
            }
            return success(interface->fitRange(fitTarget));
        }
        if (operation == QStringLiteral("scrollToPlayhead"))
            return success(interface->scrollToPlayhead());
        if (operation == QStringLiteral("resetZoom")) {
            const auto axisName = args.property(1).toString();
            const auto axis = axisName == QStringLiteral("horizontal") ? PianoRollPanelInterface::HorizontalZoom
                              : axisName == QStringLiteral("vertical") ? PianoRollPanelInterface::VerticalZoom
                                                                       : PianoRollPanelInterface::BothZoomAxes;
            interface->resetZoom(axis);
            return success();
        }
        return failure(QStringLiteral("core"), QStringLiteral("unsupportedOperation"));
    }

    QJSValue EditorModuleBridge::mixer(int id, const QString &operation, const QJSValue &args) {
        auto *projectWindow = window(id);
        if (!projectWindow)
            return failure(QStringLiteral("core"), QStringLiteral("invalidObject"));
        auto *interface = MixerPanelInterface::of(projectWindow);
        if (!interface)
            return failure(QStringLiteral("editor"), QStringLiteral("panelUnavailable"));

        if (operation == QStringLiteral("getTool"))
            return success(QJSValue(mixerToolName(interface->tool())));
        if (operation == QStringLiteral("setTool")) {
            const auto tool = mixerTool(args.property(1).toString());
            if (!tool)
                return failure(QStringLiteral("type"), QStringLiteral("invalidArgument"));
            interface->setTool(*tool);
            return success();
        }
        if (operation == QStringLiteral("getViewport")) {
            const auto viewport = interface->viewport();
            auto result = m_engine->newObject();
            result.setProperty(QStringLiteral("scrollOffset"), viewport.scrollOffset);
            result.setProperty(QStringLiteral("contentWidth"), viewport.contentWidth);
            result.setProperty(QStringLiteral("viewportWidth"), viewport.viewportWidth);
            result.setProperty(QStringLiteral("viewportHeight"), viewport.viewportHeight);
            result.setProperty(QStringLiteral("visibleTracks"), tracksToJavaScript(viewport.visibleTracks));
            return success(result);
        }
        if (operation == QStringLiteral("setViewport")) {
            const auto options = args.property(1);
            MixerViewportOptions update;
            const auto scrollOffset = options.property(QStringLiteral("scrollOffset"));
            if (!scrollOffset.isUndefined())
                update.scrollOffset = scrollOffset.toNumber();
            interface->setViewport(update);
            return success();
        }
        if (operation == QStringLiteral("scrollToTrack")) {
            auto *track = qobject_cast<dspx::Track *>(DocumentInterface::instance()->unwrapObject(m_context, args.property(1)));
            if (!track || DocumentInterface::instance()->documentForObject(track) != projectWindow->projectDocumentContext()->document())
                return failure(QStringLiteral("core"), QStringLiteral("invalidObject"));
            return success(interface->scrollToTrack(track));
        }
        return failure(QStringLiteral("core"), QStringLiteral("unsupportedOperation"));
    }

    QJSValue EditorModuleBridge::additionalTracks(int id, const QString &operation, const QJSValue &args) {
        auto *projectWindow = window(id);
        if (!projectWindow)
            return failure(QStringLiteral("core"), QStringLiteral("invalidObject"));
        const auto slot = args.property(1).toString();
        AdditionalTrackLoader *loader = nullptr;
        if (slot == QStringLiteral("arrangement")) {
            auto *interface = ArrangementPanelInterface::of(projectWindow);
            loader = interface ? interface->additionalTrackLoader() : nullptr;
        } else if (slot == QStringLiteral("pianoTop")) {
            auto *interface = PianoRollPanelInterface::of(projectWindow);
            loader = interface ? interface->additionalTrackLoader() : nullptr;
        } else if (slot == QStringLiteral("pianoBottom")) {
            auto *interface = PianoRollPanelInterface::of(projectWindow);
            loader = interface ? interface->bottomAdditionalTrackLoader() : nullptr;
        }
        if (!loader)
            return failure(QStringLiteral("editor"), QStringLiteral("unknown"));

        const auto components = loader->components();
        const auto loaded = loader->loadedComponents();
        const auto unknownTrack = [this] {
            return failure(QStringLiteral("editor"), QStringLiteral("unknownAdditionalTrack"));
        };

        if (operation == QStringLiteral("getAvailable")) {
            auto result = m_engine->newArray(components.size());
            for (qsizetype i = 0; i < components.size(); ++i) {
                const auto &laneId = components.at(i);
                auto info = m_engine->newObject();
                info.setProperty(QStringLiteral("id"), laneId);
                info.setProperty(QStringLiteral("name"), loader->componentName(laneId));
                info.setProperty(QStringLiteral("visible"), loaded.contains(laneId));
                result.setProperty(uint(i), info);
            }
            return success(result);
        }
        if (operation == QStringLiteral("getVisibleIds")) {
            auto result = m_engine->newArray(loaded.size());
            for (qsizetype i = 0; i < loaded.size(); ++i)
                result.setProperty(uint(i), loaded.at(i));
            return success(result);
        }
        if (operation == QStringLiteral("isVisible")) {
            const auto laneId = args.property(2).toString();
            return success(QJSValue(components.contains(laneId) && loaded.contains(laneId)));
        }
        if (operation == QStringLiteral("setVisibleIds")) {
            const auto values = args.property(2);
            QSet<QString> seen;
            QStringList ids;
            const auto count = values.property(QStringLiteral("length")).toUInt();
            for (uint i = 0; i < count; ++i) {
                const auto value = values.property(i).toString();
                if (!components.contains(value))
                    return unknownTrack();
                if (seen.contains(value))
                    return failure(QStringLiteral("range"), QStringLiteral("invalidArgument"));
                seen.insert(value);
                ids.append(value);
            }
            if (!loader->replaceItems(ids))
                return failure(QStringLiteral("editor"), QStringLiteral("unknown"));
            return success();
        }

        const auto laneId = args.property(2).toString();
        if (!components.contains(laneId))
            return unknownTrack();

        if (operation == QStringLiteral("show")) {
            if (loaded.contains(laneId))
                return success(QJSValue(false));
            loader->loadItem(laneId);
            return success(QJSValue(loader->loadedComponents().contains(laneId)));
        }
        if (operation == QStringLiteral("hide")) {
            if (!loaded.contains(laneId))
                return success(QJSValue(false));
            loader->removeItem(laneId);
            return success(QJSValue(true));
        }
        if (operation == QStringLiteral("move")) {
            const auto direction = args.property(3).toString();
            if (direction != QStringLiteral("up") && direction != QStringLiteral("down"))
                return failure(QStringLiteral("type"), QStringLiteral("invalidArgument"));
            if (!loaded.contains(laneId))
                return success(QJSValue(false));
            const auto before = loader->loadedComponents();
            if (direction == QStringLiteral("up"))
                loader->moveUp(laneId);
            else
                loader->moveDown(laneId);
            return success(QJSValue(loader->loadedComponents() != before));
        }
        if (operation == QStringLiteral("getHeight")) {
            if (!loaded.contains(laneId))
                return success(QJSValue(QJSValue::NullValue));
            return success(QJSValue(loader->height(laneId)));
        }
        if (operation == QStringLiteral("setHeight")) {
            loader->setHeight(laneId, args.property(3).toNumber());
            return success(QJSValue(loaded.contains(laneId)));
        }
        if (operation == QStringLiteral("resetHeight")) {
            loader->resetHeight(laneId);
            return success(QJSValue(loaded.contains(laneId)));
        }
        return failure(QStringLiteral("core"), QStringLiteral("unsupportedOperation"));
    }

    QJSValue EditorModuleBridge::parameterEditor(int id, const QString &operation, const QJSValue &args) {
        auto *projectWindow = window(id);
        if (!projectWindow)
            return failure(QStringLiteral("core"), QStringLiteral("invalidObject"));
        auto *context = ProjectViewModelContext::of(projectWindow);
        auto *editor = context ? context->parameterEditorContext() : nullptr;
        if (!editor)
            return failure(QStringLiteral("editor"), QStringLiteral("panelUnavailable"));

        if (operation == QStringLiteral("getState")) {
            const auto rows = editor->rows();
            auto rowIds = m_engine->newArray(rows.size());
            for (qsizetype i = 0; i < rows.size(); ++i)
                rowIds.setProperty(uint(i), rowId(rows.at(i), editor, projectWindow));

            auto result = m_engine->newObject();
            result.setProperty(QStringLiteral("rows"), rowIds);
            result.setProperty(QStringLiteral("currentRowIndex"), editor->currentRowIndex());
            auto *current = rows.value(editor->currentRowIndex());
            result.setProperty(QStringLiteral("currentRowId"), current ? QJSValue(rowId(current, editor, projectWindow)) : QJSValue(QJSValue::NullValue));
            result.setProperty(QStringLiteral("transformEditing"), editor->transformEditing());
            result.setProperty(QStringLiteral("dynamicMixingAvailable"),
                               context->dynamicMixingEditorContext() && context->dynamicMixingEditorContext()->isAvailable());

            QSet<QString> existing;
            if (auto *clip = editor->singingClip()) {
                if (clip->parameters()) {
                    const auto keys = clip->parameters()->keys();
                    for (const auto &key : keys)
                        existing.insert(key);
                }
            }
            auto *model = editor->parameterModel();
            const auto roles = model ? model->roleNames() : QHash<int, QByteArray>{};
            int parameterIdRole = -1;
            int displayNameRole = -1;
            int supportedRole = -1;
            for (auto it = roles.cbegin(); it != roles.cend(); ++it) {
                if (it.value() == "parameterId")
                    parameterIdRole = it.key();
                else if (it.value() == "displayName")
                    displayNameRole = it.key();
                else if (it.value() == "supported")
                    supportedRole = it.key();
            }
            QList<QJSValue> available;
            if (model && parameterIdRole >= 0) {
                for (int row = 0; row < model->rowCount(); ++row) {
                    const auto index = model->index(row, 0);
                    const auto parameterId = index.data(parameterIdRole).toString();
                    if (parameterId.isEmpty())
                        continue;
                    auto option = m_engine->newObject();
                    option.setProperty(QStringLiteral("parameterId"), parameterId);
                    option.setProperty(QStringLiteral("displayName"), displayNameRole >= 0 ? index.data(displayNameRole).toString() : parameterId);
                    option.setProperty(QStringLiteral("supported"), supportedRole >= 0 ? index.data(supportedRole).toBool() : false);
                    option.setProperty(QStringLiteral("exists"), existing.contains(parameterId));
                    available.append(option);
                }
            }
            auto availableArray = m_engine->newArray(available.size());
            for (qsizetype i = 0; i < available.size(); ++i)
                availableArray.setProperty(uint(i), available.at(i));
            result.setProperty(QStringLiteral("availableParameters"), availableArray);
            return success(result);
        }
        if (operation == QStringLiteral("setCurrentRowIndex")) {
            editor->setCurrentRowIndex(args.property(1).toInt());
            return success();
        }
        if (operation == QStringLiteral("setTransformEditing")) {
            editor->setTransformEditing(args.property(1).toBool());
            return success();
        }
        if (operation == QStringLiteral("addRow"))
            return success(QJSValue(rowId(editor->addRow(), editor, projectWindow)));
        if (operation == QStringLiteral("removeRowById")) {
            const int targetId = args.property(1).toInt();
            const auto it = m_rows.find(targetId);
            if (it == m_rows.end())
                return failure(QStringLiteral("core"), QStringLiteral("invalidObject"));
            auto *state = &*it;
            const auto rows = editor->rows();
            if (!state->row || state->context != editor || state->window != projectWindow
                || !rows.contains(state->row) || !isEditorWindowOpen(projectWindow)
                || !state->document || projectWindow->projectDocumentContext()->document() != state->document)
                return failure(QStringLiteral("core"), QStringLiteral("invalidObject"));
            if (rows.size() <= 1)
                return success(QJSValue(false));
            editor->removeRow(state->row);
            return success(QJSValue(true));
        }
        if (operation == QStringLiteral("removeRowAt")) {
            const int index = args.property(1).toInt();
            const auto rows = editor->rows();
            if (rows.size() <= 1)
                return success(QJSValue(false));
            if (index < 0 || index >= rows.size())
                return failure(QStringLiteral("range"), QStringLiteral("invalidRange"));
            editor->removeRow(rows.at(index));
            return success(QJSValue(true));
        }
        return failure(QStringLiteral("core"), QStringLiteral("unsupportedOperation"));
    }

    QJSValue EditorModuleBridge::parameterRow(int id, const QString &operation, const QJSValue &args) {
        if (operation == QStringLiteral("info"))
            return rowInfo(id);
        auto *state = [&]() -> RowState * {
            const auto it = m_rows.find(id);
            return it == m_rows.end() ? nullptr : &*it;
        }();
        if (!state || !state->row || !state->context || !isEditorWindowOpen(state->window) || !state->document
            || state->window->projectDocumentContext()->document() != state->document
            || !state->context->rows().contains(state->row))
            return failure(QStringLiteral("core"), QStringLiteral("invalidObject"));
        auto *row = state->row.data();
        if (operation == QStringLiteral("setEditingParameterId")) {
            const auto value = args.property(1).toString();
            if (value == QStringLiteral("pitch"))
                return failure(QStringLiteral("range"), QStringLiteral("invalidArgument"));
            row->setEditingParameterId(value);
            return success();
        }
        if (operation == QStringLiteral("setReferenceParameterId")) {
            const auto value = args.property(1).toString();
            if (value == QStringLiteral("pitch"))
                return failure(QStringLiteral("range"), QStringLiteral("invalidArgument"));
            row->setReferenceParameterId(value);
            return success();
        }
        if (operation == QStringLiteral("swap")) {
            row->swapParameters();
            return success();
        }
        return failure(QStringLiteral("core"), QStringLiteral("unsupportedOperation"));
    }

    QJSValue EditorModuleBridge::invoke(const QString &operation, const QJSValue &args, const QByteArray &bytes) {
        Q_UNUSED(bytes)
        m_operation = operation;
        if (!m_context->isExecuting())
            return failure(QStringLiteral("core"), QStringLiteral("invalidState"));
        const BatchProcess::BatchProcessInterface::ScopedWatchdogPause watchdogPause;
        try {
            if (operation == QStringLiteral("getEditor"))
                return openEditor(args);
            if (operation == QStringLiteral("editorInfo"))
                return editorInfo(args.property(0).toInt());
            if (operation == QStringLiteral("revealEntity"))
                return revealEntity(args.property(0).toInt(), args.property(1), args.property(2));
            if (operation == QStringLiteral("panelInfo"))
                return panelInfo(args.property(0).toInt(), args.property(1).toString());
            if (operation == QStringLiteral("screenshot"))
                return screenshot(args.property(0).toInt(), args.property(1).toString());

            const int id = args.property(0).toInt();
            if (operation.startsWith(QStringLiteral("arrangement.")))
                return arrangement(id, operation.mid(QStringLiteral("arrangement.").size()), args);
            if (operation.startsWith(QStringLiteral("piano.")))
                return pianoRoll(id, operation.mid(QStringLiteral("piano.").size()), args);
            if (operation.startsWith(QStringLiteral("mixer.")))
                return mixer(id, operation.mid(QStringLiteral("mixer.").size()), args);
            if (operation.startsWith(QStringLiteral("lanes.")))
                return additionalTracks(id, operation.mid(QStringLiteral("lanes.").size()), args);
            if (operation.startsWith(QStringLiteral("parameter.")))
                return parameterEditor(id, operation.mid(QStringLiteral("parameter.").size()), args);
            if (operation.startsWith(QStringLiteral("row.")))
                return parameterRow(id, operation.mid(QStringLiteral("row.").size()), args);
            return failure(QStringLiteral("core"), QStringLiteral("unsupportedOperation"));
        } catch (const std::exception &error) {
            return failure(QStringLiteral("editor"), QStringLiteral("unknown"), QString::fromUtf8(error.what()));
        }
    }

}
