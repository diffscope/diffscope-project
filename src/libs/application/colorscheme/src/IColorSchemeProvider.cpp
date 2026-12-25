// SPDX-FileCopyrightText: Team OpenVPI
// SPDX-License-Identifier: LGPL-3.0-or-later

#include "IColorSchemeProvider.h"
#include "IColorSchemeProvider_p.h"

namespace ColorScheme {

    IColorSchemeProvider::IColorSchemeProvider(QObject *parent)
        : QObject(parent), d_ptr(new IColorSchemeProviderPrivate) {
        d_ptr->q_ptr = this;
    }

    IColorSchemeProvider::~IColorSchemeProvider() = default;

}
