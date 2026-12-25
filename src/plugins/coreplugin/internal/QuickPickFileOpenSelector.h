// SPDX-FileCopyrightText: Team OpenVPI
// SPDX-License-Identifier: Apache-2.0

#ifndef DIFFSCOPE_COREPLUGIN_QUICKPICKFILEOPENSELECTOR_H
#define DIFFSCOPE_COREPLUGIN_QUICKPICKFILEOPENSELECTOR_H

#include <QMetaObject>
#include <QPointer>

#include <CoreApi/windowinterface.h>

#include <coreplugin/FileOpenSelectionRequest.h>
#include <coreplugin/IFileOpenSelector.h>
#include <coreplugin/QuickPick.h>

namespace Core::Internal {

    class QuickPickFileOpenSelector : public IFileOpenSelector {
        Q_OBJECT
    public:
        explicit QuickPickFileOpenSelector(WindowInterface *windowHandle, QObject *parent = nullptr);
        ~QuickPickFileOpenSelector() override;

        bool select(FileOpenSelectionRequest *request) override;

    private:
        void showCurrentGroup();
        void handleFinished(int result);
        void cancelActiveSelection();
        void acceptActiveSelection();
        void clearSelection();
        void releaseQuickPick(bool reject);

        QPointer<WindowInterface> m_windowHandle;
        QPointer<FileOpenSelectionRequest> m_request;
        QPointer<QuickPick> m_quickPick;
        QList<int> m_selectedOptionIndexes;
        qsizetype m_groupIndex = 0;
        QMetaObject::Connection m_canceledConnection;
        QMetaObject::Connection m_destroyedConnection;
    };

}

#endif // DIFFSCOPE_COREPLUGIN_QUICKPICKFILEOPENSELECTOR_H
