// SPDX-FileCopyrightText: Team OpenVPI
// SPDX-License-Identifier: Apache-2.0

#ifndef CONVERTERCOLLECTION_H
#define CONVERTERCOLLECTION_H

#include <QList>
#include <QObject>

#include <importexportmanager/importexportmanagerglobal.h>

namespace ImportExportManager {

    namespace Internal {
        class ImportExportManagerPlugin;
    }

    class FileConverter;

    class IMPORT_EXPORT_MANAGER_EXPORT ConverterCollection : public QObject {
        Q_OBJECT
    public:
        ~ConverterCollection() override;

        static ConverterCollection *instance();

        static QList<FileConverter *> fileConverters();
        static void addFileConverter(FileConverter *converter);

    Q_SIGNALS:
        void fileConverterAdded(FileConverter *converter);

    private:
        friend class Internal::ImportExportManagerPlugin;
        explicit ConverterCollection(QObject *parent);
    };

}

#endif //CONVERTERCOLLECTION_H
