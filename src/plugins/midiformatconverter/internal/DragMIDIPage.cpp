// SPDX-FileCopyrightText: Team OpenVPI
// SPDX-License-Identifier: Apache-2.0

#include "DragMIDIPage.h"

#include <QQmlComponent>
#include <QSettings>
#include <QStringList>
#include <QVariant>

#include <CoreApi/runtimeinterface.h>

#include <midiformatconverter/internal/MIDITextCodecConverter.h>

namespace MIDIFormatConverter::Internal {

    static const auto encodingKey = QStringLiteral("org.diffscope.midiformatconverter.dragMIDI/encoding");

    DragMIDIPage::DragMIDIPage(QObject *parent) : Core::ISettingPage(QStringLiteral("org.diffscope.midiformatconverter.DragMIDI"), parent) {
        setTitle(tr("Drag MIDI"));
        setDescription(tr("Choose the text encoding for track names and lyrics in dragged MIDI files"));
    }

    DragMIDIPage::~DragMIDIPage() {
        delete m_widget;
    }

    QByteArray DragMIDIPage::encoding() {
        return Core::RuntimeInterface::settings()->value(encodingKey, MIDITextCodecConverter::defaultCodec()).toByteArray();
    }

    bool DragMIDIPage::matches(const QString &word) {
        return ISettingPage::matches(word) || description().contains(word, Qt::CaseInsensitive);
    }

    QObject *DragMIDIPage::widget() {
        if (m_widget) {
            return m_widget;
        }

        QStringList names;
        const auto codecs = MIDITextCodecConverter::availableCodecs();
        for (const auto &codec : codecs) {
            names.append(codec.displayName);
            m_identifiers.append(codec.identifier);
        }

        QQmlComponent component(Core::RuntimeInterface::qmlEngine(), "DiffScope.MIDIFormatConverter", "DragMIDIPage");
        if (component.isError()) {
            qFatal() << component.errorString();
        }
        m_widget = component.createWithInitialProperties({
            {"pageHandle", QVariant::fromValue(this)},
            {"encodingNames", names},
        });
        if (!m_widget) {
            qFatal() << component.errorString();
        }
        m_widget->setParent(this);
        return m_widget;
    }

    void DragMIDIPage::beginSetting() {
        widget();
        auto index = m_identifiers.indexOf(encoding());
        if (index < 0) {
            index = m_identifiers.indexOf(MIDITextCodecConverter::defaultCodec());
        }
        m_widget->setProperty("encodingIndex", static_cast<int>(index));
        ISettingPage::beginSetting();
    }

    bool DragMIDIPage::accept() {
        const auto index = m_widget->property("encodingIndex").toInt();
        if (index >= 0 && index < m_identifiers.size()) {
            Core::RuntimeInterface::settings()->setValue(encodingKey, m_identifiers.at(index));
        }
        return ISettingPage::accept();
    }

}

#include "moc_DragMIDIPage.cpp"
