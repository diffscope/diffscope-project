// SPDX-FileCopyrightText: Team OpenVPI
// SPDX-License-Identifier: LGPL-3.0-or-later

#ifndef DIFFSCOPE_UISHELL_PLATFORMMENUBAR_P_H
#define DIFFSCOPE_UISHELL_PLATFORMMENUBAR_P_H

#include <memory>

#include <QObject>
#include <QPointer>
#include <QWindow>
#include <qqmlintegration.h>

#include <QAKCore/actionmenumodel.h>

namespace QAK {
    class PlatformMenuAdapter;
}

namespace UIShell {

    class PlatformMenuBar : public QObject {
        Q_OBJECT
        QML_ELEMENT
        Q_PROPERTY(QWindow *window READ window WRITE setWindow NOTIFY windowChanged)
        Q_PROPERTY(QAK::ActionMenuModel *model READ model WRITE setModel NOTIFY modelChanged)
        Q_PROPERTY(bool enabled READ isEnabled WRITE setEnabled NOTIFY enabledChanged)
        Q_PROPERTY(bool active READ isActive NOTIFY activeChanged)
        Q_PROPERTY(bool usingGlobalMenu READ isUsingGlobalMenu NOTIFY usingGlobalMenuChanged)

    public:
        explicit PlatformMenuBar(QObject *parent = nullptr);
        ~PlatformMenuBar() override;

        QWindow *window() const;
        void setWindow(QWindow *window);
        QAK::ActionMenuModel *model() const;
        void setModel(QAK::ActionMenuModel *model);
        bool isEnabled() const;
        void setEnabled(bool enabled);
        bool isActive() const;
        bool isUsingGlobalMenu() const;

    Q_SIGNALS:
        void windowChanged();
        void modelChanged();
        void enabledChanged();
        void activeChanged();
        void usingGlobalMenuChanged();

    protected:
        bool eventFilter(QObject *watched, QEvent *event) override;

    private:
        void updateMenuBar();

        QPointer<QWindow> m_window;
        QPointer<QAK::ActionMenuModel> m_model;
        QMetaObject::Connection m_windowDestroyed;
        QMetaObject::Connection m_modelDestroyed;
        bool m_surfaceAvailable = false;
        bool m_enabled = true;
        bool m_active = false;
        bool m_usingGlobalMenu = false;
#if defined(Q_OS_MACOS) || defined(Q_OS_LINUX)
        std::unique_ptr<QAK::PlatformMenuAdapter> m_adapter;
#endif
    };

}

#endif // DIFFSCOPE_UISHELL_PLATFORMMENUBAR_P_H
