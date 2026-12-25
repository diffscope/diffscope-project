// SPDX-FileCopyrightText: Team OpenVPI
// SPDX-License-Identifier: Apache-2.0

#ifndef DIFFSCOPE_COREPLUGIN_IFILEOPENSELECTOR_H
#define DIFFSCOPE_COREPLUGIN_IFILEOPENSELECTOR_H

#include <QObject>
#include <QScopedPointer>

#include <coreplugin/coreglobal.h>

namespace Core {

    class FileOpenSelectionRequest;
    class IFileOpenSelectorPrivate;

    class CORE_EXPORT IFileOpenSelector : public QObject {
        Q_OBJECT
        Q_DECLARE_PRIVATE(IFileOpenSelector)
    public:
        explicit IFileOpenSelector(QObject *parent = nullptr);
        ~IFileOpenSelector() override;

        virtual bool select(FileOpenSelectionRequest *request) = 0;

    private:
        QScopedPointer<IFileOpenSelectorPrivate> d_ptr;
    };

}

#endif // DIFFSCOPE_COREPLUGIN_IFILEOPENSELECTOR_H
