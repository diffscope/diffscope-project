// SPDX-FileCopyrightText: Team OpenVPI
// SPDX-License-Identifier: LGPL-3.0-or-later

#ifndef DIFFSCOPE_COLORSCHEME_ICOLORSCHEMEPROVIDER_P_H
#define DIFFSCOPE_COLORSCHEME_ICOLORSCHEMEPROVIDER_P_H

#include <colorscheme/IColorSchemeProvider.h>

namespace ColorScheme {

    class IColorSchemeProviderPrivate {
        Q_DECLARE_PUBLIC(IColorSchemeProvider)
    public:
        IColorSchemeProvider *q_ptr = nullptr;
    };

}

#endif // DIFFSCOPE_COLORSCHEME_ICOLORSCHEMEPROVIDER_P_H
