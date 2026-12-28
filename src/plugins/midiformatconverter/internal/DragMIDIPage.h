// SPDX-FileCopyrightText: Team OpenVPI
// SPDX-License-Identifier: Apache-2.0

#ifndef DIFFSCOPE_MIDI_FORMAT_CONVERTER_DRAGMIDIPAGE_H
#define DIFFSCOPE_MIDI_FORMAT_CONVERTER_DRAGMIDIPAGE_H

#include <QByteArray>
#include <QList>

#include <CoreApi/isettingpage.h>

namespace MIDIFormatConverter::Internal {

    class DragMIDIPage : public Core::ISettingPage {
        Q_OBJECT
    public:
        explicit DragMIDIPage(QObject *parent = nullptr);
        ~DragMIDIPage() override;

        static QByteArray encoding();

        bool matches(const QString &word) override;
        QObject *widget() override;
        void beginSetting() override;
        bool accept() override;

    private:
        QObject *m_widget{};
        QList<QByteArray> m_identifiers;
    };

}

#endif // DIFFSCOPE_MIDI_FORMAT_CONVERTER_DRAGMIDIPAGE_H
