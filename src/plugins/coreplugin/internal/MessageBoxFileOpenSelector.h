// SPDX-FileCopyrightText: Team OpenVPI
// SPDX-License-Identifier: Apache-2.0

#ifndef DIFFSCOPE_COREPLUGIN_MESSAGEBOXFILEOPENSELECTOR_H
#define DIFFSCOPE_COREPLUGIN_MESSAGEBOXFILEOPENSELECTOR_H

#include <QStringList>

#include <coreplugin/IFileOpenSelector.h>

namespace Core::Internal {

    class MessageBoxFileOpenSelector : public IFileOpenSelector {
        Q_OBJECT
    public:
        explicit MessageBoxFileOpenSelector(QObject *parent = nullptr);
        ~MessageBoxFileOpenSelector() override;

        bool select(FileOpenSelectionRequest *request) override;

    private:
        QString fileSummary(const QStringList &filePaths) const;
    };

}

#endif // DIFFSCOPE_COREPLUGIN_MESSAGEBOXFILEOPENSELECTOR_H
