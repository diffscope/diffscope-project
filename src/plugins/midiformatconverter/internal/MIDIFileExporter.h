// SPDX-FileCopyrightText: Team OpenVPI
// SPDX-License-Identifier: Apache-2.0

#ifndef DIFFSCOPE_MIDI_FORMAT_CONVERTER_MIDIFILEEXPORTER_H
#define DIFFSCOPE_MIDI_FORMAT_CONVERTER_MIDIFILEEXPORTER_H

#include <importexportmanager/FileConverter.h>

namespace opendspx {
    class MidiIntermediateData;
}

namespace MIDIFormatConverter::Internal {

    class MIDIFileExporter : public ImportExportManager::FileConverter {
        Q_OBJECT
    public:
        explicit MIDIFileExporter(QObject *parent = nullptr);
        ~MIDIFileExporter() override;

        bool execExport(const QString &path, const opendspx::Model &model, QWindow *window) override;

        static opendspx::MidiIntermediateData convertModel(const opendspx::Model &model, const QByteArray &encoding, bool separateClips);
    };

}

#endif //DIFFSCOPE_MIDI_FORMAT_CONVERTER_MIDIFILEEXPORTER_H
