// SPDX-FileCopyrightText: Team OpenVPI
// SPDX-License-Identifier: Apache-2.0

#include "DragMIDIAddOn.h"

#include <algorithm>
#include <limits>
#include <memory>
#include <sstream>
#include <utility>
#include <vector>

#include <QCoreApplication>
#include <QDir>
#include <QDrag>
#include <QFile>
#include <QMimeData>
#include <QQmlComponent>
#include <QTemporaryFile>
#include <QUrl>
#include <QWindow>

#include <CoreApi/runtimeinterface.h>
#include <QAKCore/actioncontext.h>
#include <SVSCraftQuick/MessageBox.h>

#include <opendspx/model.h>
#include <opendspx/converter/midi/midiconverter.h>
#include <opendspx/converter/midi/midiintermediatedata.h>

#include <dspxmodelORM/Clip.h>
#include <dspxmodelORM/ClipSequence.h>
#include <dspxmodelORM/Model.h>
#include <dspxmodelORM/Note.h>
#include <dspxmodelORM/NoteSequence.h>
#include <dspxmodelORM/SingingClip.h>
#include <dspxmodelORM/TempoSequence.h>
#include <dspxmodelORM/TimeSignatureSequence.h>
#include <dspxmodelORM/Track.h>
#include <dspxmodelORM/TrackList.h>
#include <dspxmodelSelectionModel/ClipSelectionModel.h>
#include <dspxmodelSelectionModel/NoteSelectionModel.h>
#include <dspxmodelSelectionModel/SelectionModel.h>
#include <dspxmodelSelectionModel/TrackSelectionModel.h>
#include <dspxproject/Document.h>
#include <dspxproject/ProjectDocumentContext.h>
#include <transactional/TransactionController.h>
#include <coreplugin/ProjectWindowInterface.h>
#include <midiformatconverter/internal/DragMIDIPage.h>
#include <midiformatconverter/internal/MIDIFileExporter.h>

namespace MIDIFormatConverter::Internal {

    using MIDI = opendspx::MidiIntermediateData;

    DragMIDIAddOn::DragMIDIAddOn(QObject *parent) : Core::WindowInterfaceAddOn(parent) {
    }

    void DragMIDIAddOn::initialize() {
        auto *window = windowHandle()->cast<Core::ProjectWindowInterface>();
        m_document = window->projectDocumentContext()->document();
        auto *selection = m_document->selectionModel();
        connect(selection->trackSelectionModel(), &dspx::TrackSelectionModel::selectedItemsChanged, this, &DragMIDIAddOn::canDragChanged);
        connect(selection->clipSelectionModel(), &dspx::ClipSelectionModel::selectedItemsChanged, this, &DragMIDIAddOn::canDragChanged);
        connect(selection->noteSelectionModel(), &dspx::NoteSelectionModel::selectedItemsChanged, this, &DragMIDIAddOn::canDragChanged);
        connect(selection, &dspx::SelectionModel::selectionTypeChanged, this, &DragMIDIAddOn::canDragChanged);
        connect(m_document->transactionController(), &Core::TransactionController::accessStateChanged, this, &DragMIDIAddOn::canDragChanged);

        QQmlComponent component(Core::RuntimeInterface::qmlEngine(), "DiffScope.MIDIFormatConverter", "DragMIDIActions");
        if (component.isError()) {
            qFatal() << component.errorString();
        }
        auto *actions = component.createWithInitialProperties({{"addOn", QVariant::fromValue(this)}});
        if (!actions) {
            qFatal() << component.errorString();
        }
        actions->setParent(this);
        actions->setProperty("context", QVariant::fromValue(window->actionContext()));
    }

    void DragMIDIAddOn::extensionsInitialized() {
    }

    struct MIDISelection {
        int origin = std::numeric_limits<int>::max();
        opendspx::Model model;
    };

    static bool collectSelection(DspxProject::Document *document, MIDISelection *output = nullptr) {
        auto *selection = document->selectionModel();
        const auto type = selection->selectionType();
        if (!selection->selectedCount() || (type != dspx::SelectionModel::ST_Track && type != dspx::SelectionModel::ST_Clip && type != dspx::SelectionModel::ST_Note)) {
            return false;
        }

        const auto *selectedSequence = type == dspx::SelectionModel::ST_Note ? selection->noteSelectionModel()->noteSequenceWithSelectedItems() : nullptr;
        const auto items = document->model()->tracks()->items();
        for (auto *track : items) {
            if (type == dspx::SelectionModel::ST_Track && !selection->isItemSelected(track)) {
                continue;
            }
            opendspx::Track selectedTrack;
            for (auto *clip : track->clips()->asRange()) {
                if (type == dspx::SelectionModel::ST_Clip && !selection->isItemSelected(clip)) {
                    continue;
                }
                if (output && type == dspx::SelectionModel::ST_Clip) {
                    output->origin = std::min(output->origin, clip->position());
                }
                if (clip->kind() != dspx::Clip::Singing) {
                    continue;
                }
                if (output && type == dspx::SelectionModel::ST_Track) {
                    output->origin = std::min(output->origin, clip->position());
                }
                auto *singingClip = static_cast<dspx::SingingClip *>(clip);
                if (selectedSequence && singingClip->notes() != selectedSequence) {
                    continue;
                }
                if (!output) {
                    const auto visibleNotes = singingClip->notes()->slice(clip->clipStart(), clip->clipLength());
                    const auto selected = [selection, type](auto *note) {
                        return type != dspx::SelectionModel::ST_Note || selection->isItemSelected(note);
                    };
                    if (std::ranges::any_of(visibleNotes, selected)) {
                        return true;
                    }
                    continue;
                }

                auto selectedClip = std::make_shared<opendspx::SingingClip>();
                selectedClip->time = {clip->position(), clip->length(), clip->clipStart(), clip->clipLength()};
                for (auto *note : singingClip->notes()->asRange()) {
                    if (type == dspx::SelectionModel::ST_Note && !selection->isItemSelected(note)) {
                        continue;
                    }
                    selectedClip->notes.push_back(note->toOpenDSPX());
                }
                if (!selectedClip->notes.empty()) {
                    selectedTrack.clips.push_back(std::move(selectedClip));
                }
            }
            if (!selectedTrack.clips.empty()) {
                selectedTrack.name = track->name().toStdString();
                output->model.content.tracks.push_back(std::move(selectedTrack));
            }
        }
        return output && !output->model.content.tracks.empty();
    }

    bool DragMIDIAddOn::canDrag() const {
        return m_document->transactionController()->canAcquireReadLock() && collectSelection(m_document);
    }

    template <typename Event>
    static std::vector<Event> selectedEvents(std::vector<Event> events, int origin, int end) {
        auto first = std::ranges::upper_bound(events, origin, {}, &Event::tick);
        if (first != events.begin()) {
            --first;
            first->tick = origin;
        }
        events.erase(events.begin(), first);
        std::erase_if(events, [end](const auto &event) { return event.tick >= end; });
        for (auto &event : events) {
            event.tick -= origin;
        }
        return events;
    }

    static QByteArray selectionData(DspxProject::Document *document) {
        MIDISelection selection;
        if (!collectSelection(document, &selection)) {
            return {};
        }
        auto &timeline = selection.model.content.timeline;
        timeline.tempos = document->model()->tempos()->toOpenDSPX();
        timeline.timeSignatures = document->model()->timeSignatures()->toOpenDSPX();
        const auto converted = MIDIFileExporter::convertModel(selection.model, DragMIDIPage::encoding(), false);
        auto tracks = converted.tracks();
        std::erase_if(tracks, [](const auto &track) { return track.notes.empty(); });
        if (tracks.empty()) {
            return {};
        }
        int origin = selection.origin;
        if (document->selectionModel()->selectionType() == dspx::SelectionModel::ST_Note) {
            for (const auto &track : tracks) {
                const auto first = std::ranges::min_element(track.notes, {}, &MIDI::Note::noteOnTick);
                origin = std::min(origin, first->noteOnTick);
            }
        }
        int duration = 0;
        for (auto &track : tracks) {
            track.endTick -= origin;
            for (auto &note : track.notes) {
                note.noteOnTick -= origin;
            }
            duration = std::max(duration, track.endTick);
        }

        MIDI data(converted.resolution(), selectedEvents(converted.tempos(), origin, origin + duration), selectedEvents(converted.timeSignatures(), origin, origin + duration), {}, std::move(tracks));
        std::ostringstream out;
        opendspx::MidiConverter::convertIntermediateToMidi(out, data);
        return QByteArray::fromStdString(out.str());
    }

    void DragMIDIAddOn::startDrag(QObject *source) {
        if (!m_document->transactionController()->canAcquireReadLock()) {
            return;
        }

        const auto data = selectionData(m_document);
        if (data.isEmpty()) {
            return;
        }
        QString path;
        {
            QTemporaryFile file(QDir::temp().filePath(QStringLiteral("DiffScope-XXXXXX.mid")));
            if (!file.open() || file.write(data) != data.size() || !file.flush()) {
                SVS::MessageBox::critical(Core::RuntimeInterface::qmlEngine(), windowHandle()->window(), tr("Failed to Save MIDI File"), file.errorString());
                return;
            }
            path = file.fileName();
            // QTemporaryFile retains the native handle until destruction, even after close().
            file.setAutoRemove(false);
        }

        auto *mimeData = new QMimeData;
        mimeData->setUrls({QUrl::fromLocalFile(path)});
        auto *drag = new QDrag(source);
        drag->setMimeData(mimeData);
        if (drag->exec(Qt::CopyAction) == Qt::IgnoreAction) {
            QFile::remove(path);
        } else {
            connect(QCoreApplication::instance(), &QCoreApplication::aboutToQuit, [path] { QFile::remove(path); });
        }
    }

}

#include "moc_DragMIDIAddOn.cpp"
