// SPDX-FileCopyrightText: Team OpenVPI
// SPDX-License-Identifier: LGPL-3.0-or-later

#ifndef DIFFSCOPE_UISHELL_ACTIONICONPROVIDER_H
#define DIFFSCOPE_UISHELL_ACTIONICONPROVIDER_H

#include <QAKCore/actionicon.h>

#include <uishell/UIShellGlobal.h>

class QQmlEngine;

namespace UIShell {

    UISHELL_EXPORT QAK::ActionIcon actionIconFromUrl(const QUrl &url, QQmlEngine *engine);

}

#endif // DIFFSCOPE_UISHELL_ACTIONICONPROVIDER_H
