// SPDX-FileCopyrightText: Team OpenVPI
// SPDX-License-Identifier: Apache-2.0

#ifndef DIFFSCOPE_MIDI_FORMAT_CONVERTER_DRAGMIDIADDON_H
#define DIFFSCOPE_MIDI_FORMAT_CONVERTER_DRAGMIDIADDON_H

#include <CoreApi/windowinterface.h>

namespace DspxProject {
    class Document;
}

namespace MIDIFormatConverter::Internal {

    class DragMIDIAddOn : public Core::WindowInterfaceAddOn {
        Q_OBJECT
        Q_PROPERTY(bool canDrag READ canDrag NOTIFY canDragChanged)

    public:
        explicit DragMIDIAddOn(QObject *parent = nullptr);

        void initialize() override;
        void extensionsInitialized() override;

        bool canDrag() const;
        Q_INVOKABLE void startDrag(QObject *source);

    Q_SIGNALS:
        void canDragChanged();

    private:
        DspxProject::Document *m_document{};
    };

}

#endif // DIFFSCOPE_MIDI_FORMAT_CONVERTER_DRAGMIDIADDON_H
