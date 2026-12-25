// SPDX-FileCopyrightText: Team OpenVPI
// SPDX-License-Identifier: LGPL-3.0-or-later

#ifndef DIFFSCOPE_COLORSCHEME_COLORSCHEMEENTRY_P_H
#define DIFFSCOPE_COLORSCHEME_COLORSCHEMEENTRY_P_H

#include <colorscheme/ColorSchemeEntry.h>

#include <QSharedData>

namespace ColorScheme {

    class ColorSchemeEntryData : public QSharedData {
    public:
        QString id;
        ValueType type = ValueType::Color;
        QString category;
        QString displayName;
        QString description;
        QString defaultExpression;
        QString darkDefaultExpression;
        QString lightDefaultExpression;
        QString highContrastDefaultExpression;
        QColor fallbackColor;
        SVS::ColorChange fallbackColorChange;
    };

}

#endif // DIFFSCOPE_COLORSCHEME_COLORSCHEMEENTRY_P_H
