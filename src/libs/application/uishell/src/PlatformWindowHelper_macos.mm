// SPDX-FileCopyrightText: Team OpenVPI
// SPDX-License-Identifier: LGPL-3.0-or-later

#define QT_NO_KEYWORDS
#include "PlatformWindowHelper_p.h"

#include <AppKit/AppKit.h>
#include <objc/runtime.h>

#include <QGuiApplication>
#include <qpa/qplatformwindow.h>

namespace UIShell {

    namespace {
        const char documentIconHiddenKey = 0;
    }

    void PlatformWindowHelper::setNativeDocumentIconHidden(bool hidden) {
        if (!m_window || !m_window->handle() || QGuiApplication::platformName() != QStringLiteral("cocoa"))
            return;

        auto *view = reinterpret_cast<NSView *>(m_window->handle()->winId());
        NSButton *button = [view.window standardWindowButton:NSWindowDocumentIconButton];
        if (!button)
            return;

        if (hidden && !button.hidden) {
            objc_setAssociatedObject(button, &documentIconHiddenKey, @YES, OBJC_ASSOCIATION_RETAIN_NONATOMIC);
            button.hidden = YES;
        } else if (!hidden && objc_getAssociatedObject(button, &documentIconHiddenKey)) {
            objc_setAssociatedObject(button, &documentIconHiddenKey, nil, OBJC_ASSOCIATION_RETAIN_NONATOMIC);
            button.hidden = NO;
        }
    }

}
