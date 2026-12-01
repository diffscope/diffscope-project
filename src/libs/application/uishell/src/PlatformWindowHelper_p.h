// SPDX-FileCopyrightText: Team OpenVPI
// SPDX-License-Identifier: LGPL-3.0-or-later

#ifndef DIFFSCOPE_UISHELL_PLATFORMWINDOWHELPER_P_H
#define DIFFSCOPE_UISHELL_PLATFORMWINDOWHELPER_P_H

#include <optional>

#include <QObject>
#include <QString>
#include <QWindow>
#include <qqmlintegration.h>

namespace UIShell {

    class PlatformWindowHelper : public QObject {
        Q_OBJECT
        QML_ELEMENT

        Q_PROPERTY(QWindow *window READ window WRITE setWindow NOTIFY windowChanged)
        Q_PROPERTY(bool windowModified READ windowModified WRITE setWindowModified NOTIFY windowModifiedChanged)
        Q_PROPERTY(QString windowTitle READ windowTitle NOTIFY windowTitleChanged)
        Q_PROPERTY(QString documentFilePath READ documentFilePath WRITE setDocumentFilePath NOTIFY documentFilePathChanged)
        Q_PROPERTY(bool hideDocumentIcon READ hideDocumentIcon WRITE setHideDocumentIcon NOTIFY hideDocumentIconChanged)

    public:
        explicit PlatformWindowHelper(QObject *parent = nullptr);
        ~PlatformWindowHelper() override;

        QWindow *window() const;
        void setWindow(QWindow *window);

        bool windowModified() const;
        void setWindowModified(bool modified);

        QString windowTitle() const;

        QString documentFilePath() const;
        void setDocumentFilePath(const QString &filePath);

        bool hideDocumentIcon() const;
        void setHideDocumentIcon(bool hide);

    Q_SIGNALS:
        void windowChanged();
        void windowModifiedChanged();
        void windowTitleChanged();
        void documentFilePathChanged();
        void hideDocumentIconChanged();

    protected:
        bool eventFilter(QObject *watched, QEvent *event) override;

    private:
        void updatePlatformWindow();
        void updateDocumentFilePath();
#ifdef Q_OS_MACOS
        void setNativeDocumentIconHidden(bool hidden);
#endif

        QWindow *m_window = nullptr;
        std::optional<QString> m_documentFilePath;
        bool m_windowModified = false;
        bool m_hideDocumentIcon = false;
    };

}

#endif // DIFFSCOPE_UISHELL_PLATFORMWINDOWHELPER_P_H
