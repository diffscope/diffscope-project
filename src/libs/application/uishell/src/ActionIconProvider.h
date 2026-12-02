// SPDX-FileCopyrightText: Team OpenVPI
// SPDX-License-Identifier: LGPL-3.0-or-later

#ifndef DIFFSCOPE_UISHELL_ACTIONICONPROVIDER_H
#define DIFFSCOPE_UISHELL_ACTIONICONPROVIDER_H

#include <QVariantMap>

#include <QAKCore/actionicon.h>

#include <uishell/UIShellGlobal.h>

class QQmlEngine;

namespace UIShell {

    UISHELL_EXPORT QAK::ActionIcon actionIconFromUrl(const QUrl &url, QQmlEngine *engine);
    UISHELL_EXPORT QVariantMap actionIconProperties(const QAK::ActionIcon &icon, bool checked);

}

#endif // DIFFSCOPE_UISHELL_ACTIONICONPROVIDER_H
