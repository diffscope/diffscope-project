// SPDX-FileCopyrightText: Team OpenVPI
// SPDX-License-Identifier: Apache-2.0

#include "ConverterCollection.h"

#include <QObject>

#include <importexportmanager/FileConverter.h>

namespace ImportExportManager {

    ConverterCollection *m_instance = nullptr;

    static QList<FileConverter *> s_fileConverters;

    ConverterCollection::ConverterCollection(QObject *parent) : QObject(parent) {
        Q_ASSERT(!m_instance);
        m_instance = this;
    }

    ConverterCollection::~ConverterCollection() {
        m_instance = nullptr;
    }

    ConverterCollection *ConverterCollection::instance() {
        return m_instance;
    }

    QList<FileConverter *> ConverterCollection::fileConverters() {
        return s_fileConverters;
    }

    void ConverterCollection::addFileConverter(FileConverter *converter) {
        if (!converter || s_fileConverters.contains(converter)) {
            return;
        }
        s_fileConverters.append(converter);
        QObject::connect(converter, &QObject::destroyed, [converter] {
            s_fileConverters.removeAll(converter);
        });
        if (m_instance) {
            Q_EMIT m_instance->fileConverterAdded(converter);
        }
    }

}

#include "moc_ConverterCollection.cpp"
