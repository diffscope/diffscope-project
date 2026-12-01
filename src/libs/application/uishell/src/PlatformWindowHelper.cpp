// SPDX-FileCopyrightText: Team OpenVPI
// SPDX-License-Identifier: LGPL-3.0-or-later

#include "PlatformWindowHelper_p.h"

#include <QMetaObject>
#include <QPlatformSurfaceEvent>

#include <qpa/qplatformwindow.h>

namespace UIShell {

    PlatformWindowHelper::PlatformWindowHelper(QObject *parent) : QObject(parent) {
    }

    PlatformWindowHelper::~PlatformWindowHelper() = default;

    QWindow *PlatformWindowHelper::window() const {
        return m_window;
    }

    void PlatformWindowHelper::setWindow(QWindow *window) {
        if (m_window == window)
            return;

        if (m_window) {
            m_window->removeEventFilter(this);
            disconnect(m_window, nullptr, this, nullptr);
        }

        m_window = window;
        if (m_window) {
            m_window->installEventFilter(this);
            connect(m_window, &QWindow::windowTitleChanged, this, &PlatformWindowHelper::windowTitleChanged);
            connect(m_window, &QObject::destroyed, this, [this] {
                setWindow(nullptr);
            });
        }

        updatePlatformWindow();
        updateDocumentFilePath();
        Q_EMIT windowChanged();
        Q_EMIT windowTitleChanged();
    }

    bool PlatformWindowHelper::windowModified() const {
        return m_windowModified;
    }

    void PlatformWindowHelper::setWindowModified(bool modified) {
        if (m_windowModified == modified)
            return;

        m_windowModified = modified;
        Q_EMIT windowModifiedChanged();

        updatePlatformWindow();
    }

    QString PlatformWindowHelper::windowTitle() const {
        if (!m_window)
            return {};

        if (const auto platformWindow = m_window->handle())
            return platformWindow->windowTitle();

        return m_window->title();
    }

    QString PlatformWindowHelper::documentFilePath() const {
        return m_documentFilePath.value_or(QString());
    }

    void PlatformWindowHelper::setDocumentFilePath(const QString &filePath) {
        if (m_documentFilePath == filePath)
            return;
        m_documentFilePath = filePath;
        updateDocumentFilePath();
        Q_EMIT documentFilePathChanged();
    }

    bool PlatformWindowHelper::hideDocumentIcon() const {
        return m_hideDocumentIcon;
    }

    void PlatformWindowHelper::setHideDocumentIcon(bool hide) {
        if (m_hideDocumentIcon == hide)
            return;
        m_hideDocumentIcon = hide;
#ifdef Q_OS_MACOS
        setNativeDocumentIconHidden(hide);
#endif
        Q_EMIT hideDocumentIconChanged();
    }

    bool PlatformWindowHelper::eventFilter(QObject *watched, QEvent *event) {
        if (watched == m_window && event->type() == QEvent::PlatformSurface) {
            const auto surfaceEvent = static_cast<QPlatformSurfaceEvent *>(event);
            if (surfaceEvent->surfaceEventType() == QPlatformSurfaceEvent::SurfaceCreated) {
                updatePlatformWindow();
#ifdef Q_OS_MACOS
                updateDocumentFilePath();
#endif
                Q_EMIT windowTitleChanged();
            }
        }
#ifdef Q_OS_MACOS
        if (watched == m_window && event->type() == QEvent::Show && m_hideDocumentIcon) {
            // QWindow sends Show before Cocoa makes the window visible.
            QMetaObject::invokeMethod(this, [this] {
                if (m_hideDocumentIcon)
                    updateDocumentFilePath();
            }, Qt::QueuedConnection);
        }
#endif
        return QObject::eventFilter(watched, event);
    }

    void PlatformWindowHelper::updatePlatformWindow() {
        if (!m_window)
            return;

        QPlatformWindow *platformWindow = m_window->handle();
        if (!platformWindow)
            return;

        // Some platform plugins cache the title only in setWindowTitle().
        platformWindow->setWindowTitle(m_window->title());
        platformWindow->setWindowModified(m_windowModified);
    }

    void PlatformWindowHelper::updateDocumentFilePath() {
        if (!m_window)
            return;
        if (m_documentFilePath)
            m_window->setFilePath(*m_documentFilePath);
#ifdef Q_OS_MACOS
        if (m_hideDocumentIcon)
            setNativeDocumentIconHidden(true);
#endif
    }

}
