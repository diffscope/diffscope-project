// SPDX-FileCopyrightText: Team OpenVPI
// SPDX-License-Identifier: LGPL-3.0-or-later

#include "PlatformMenuBar_p.h"

#ifdef Q_OS_LINUX
#include <QCoreApplication>
#include <QDBusConnection>
#include <QDBusConnectionInterface>
#include <QDBusReply>
#include <QDBusServiceWatcher>
#endif
#include <QPlatformSurfaceEvent>

#if defined(Q_OS_MACOS) || defined(Q_OS_LINUX)
#include <QAKPlatform/platformmenuadapter.h>
#endif

namespace UIShell {

#ifdef Q_OS_LINUX
    namespace {

        class AppMenuRegistrar : public QDBusServiceWatcher {
        public:
            explicit AppMenuRegistrar(QObject *parent)
                : QDBusServiceWatcher(QStringLiteral("com.canonical.AppMenu.Registrar"), QDBusConnection::sessionBus(), WatchForOwnerChange, parent) {
                connect(this, &QDBusServiceWatcher::serviceOwnerChanged, this, [this](const QString &, const QString &, const QString &owner) {
                    m_available = !owner.isEmpty();
                });
                if (auto *interface = connection().interface()) {
                    m_available = !interface->serviceOwner(watchedServices().constFirst()).value().isEmpty();
                }
            }

            bool isAvailable() const {
                return m_available;
            }

        private:
            bool m_available = false;
        };

        AppMenuRegistrar *appMenuRegistrar() {
            static QPointer<AppMenuRegistrar> registrar;
            if (!registrar) {
                registrar = new AppMenuRegistrar(QCoreApplication::instance());
            }
            return registrar;
        }

    }
#endif

    PlatformMenuBar::PlatformMenuBar(QObject *parent) : QObject(parent) {
#if defined(Q_OS_MACOS) || defined(Q_OS_LINUX)
        m_adapter = std::make_unique<QAK::PlatformMenuAdapter>();
#endif
#ifdef Q_OS_LINUX
        connect(appMenuRegistrar(), &QDBusServiceWatcher::serviceOwnerChanged, this, &PlatformMenuBar::updateMenuBar);
#endif
    }

    PlatformMenuBar::~PlatformMenuBar() = default;

    QWindow *PlatformMenuBar::window() const {
        return m_window;
    }

    void PlatformMenuBar::setWindow(QWindow *window) {
        if (m_window == window) {
            return;
        }
        if (m_window) {
            m_window->removeEventFilter(this);
        }
        disconnect(m_windowDestroyed);
        m_window = window;
        m_surfaceAvailable = window && window->handle();
        if (window) {
            window->installEventFilter(this);
            m_windowDestroyed = connect(window, &QObject::destroyed, this, [this] {
                m_surfaceAvailable = false;
                updateMenuBar();
                Q_EMIT windowChanged();
            });
        }
        updateMenuBar();
        Q_EMIT windowChanged();
    }

    QAK::ActionMenuModel *PlatformMenuBar::model() const {
        return m_model;
    }

    void PlatformMenuBar::setModel(QAK::ActionMenuModel *model) {
        if (m_model == model) {
            return;
        }
        disconnect(m_modelDestroyed);
        m_model = model;
        if (model) {
            m_modelDestroyed = connect(model, &QObject::destroyed, this, [this] {
                updateMenuBar();
                Q_EMIT modelChanged();
            });
        }
        updateMenuBar();
        Q_EMIT modelChanged();
    }

    bool PlatformMenuBar::isEnabled() const {
        return m_enabled;
    }

    void PlatformMenuBar::setEnabled(bool enabled) {
        if (m_enabled == enabled) {
            return;
        }
        m_enabled = enabled;
#ifdef Q_OS_LINUX
        updateMenuBar();
#endif
        Q_EMIT enabledChanged();
    }

    bool PlatformMenuBar::isActive() const {
        return m_active;
    }

    bool PlatformMenuBar::isUsingGlobalMenu() const {
        return m_usingGlobalMenu;
    }

    bool PlatformMenuBar::eventFilter(QObject *watched, QEvent *event) {
        if (watched == m_window && event->type() == QEvent::PlatformSurface) {
            const auto *surfaceEvent = static_cast<QPlatformSurfaceEvent *>(event);
            m_surfaceAvailable = surfaceEvent->surfaceEventType() == QPlatformSurfaceEvent::SurfaceCreated;
            updateMenuBar();
        }
        return QObject::eventFilter(watched, event);
    }

    void PlatformMenuBar::updateMenuBar() {
        bool active = false;
        bool awaitingSurface = false;
#if defined(Q_OS_MACOS) || defined(Q_OS_LINUX)
#  ifdef Q_OS_LINUX
        const bool available = m_enabled && appMenuRegistrar()->isAvailable();
        awaitingSurface = available && m_window && m_model && !m_surfaceAvailable;
#  else
        const bool available = true;
#  endif
        if (available && m_surfaceAvailable && m_window && m_model) {
            active = m_adapter->bindMenuBar(m_window, m_model);
        } else {
            m_adapter->unbind();
        }
#endif
        const bool usingGlobalMenu = active || awaitingSurface;
        const bool selectionChanged = m_usingGlobalMenu != usingGlobalMenu;
        m_usingGlobalMenu = usingGlobalMenu;
        if (m_active != active) {
            m_active = active;
            Q_EMIT activeChanged();
        }
        if (selectionChanged) {
            Q_EMIT usingGlobalMenuChanged();
        }
    }

}
