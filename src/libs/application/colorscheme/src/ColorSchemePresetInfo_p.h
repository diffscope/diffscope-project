// SPDX-FileCopyrightText: Team OpenVPI
// SPDX-License-Identifier: LGPL-3.0-or-later

#ifndef DIFFSCOPE_COLORSCHEME_COLORSCHEMEPRESETINFO_P_H
#define DIFFSCOPE_COLORSCHEME_COLORSCHEMEPRESETINFO_P_H

#include <colorscheme/ColorSchemePresetInfo.h>

#include <QSharedData>

namespace ColorScheme {

    class ColorSchemePresetInfoData : public QSharedData {
    public:
        QString id;
        QString name;
        Appearance appearance = Appearance::Dark;
        bool builtIn = false;
        QString filePath;
    };

}

#endif // DIFFSCOPE_COLORSCHEME_COLORSCHEMEPRESETINFO_P_H
