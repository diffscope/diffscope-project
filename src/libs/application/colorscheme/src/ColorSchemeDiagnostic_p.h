// SPDX-FileCopyrightText: Team OpenVPI
// SPDX-License-Identifier: LGPL-3.0-or-later

#ifndef DIFFSCOPE_COLORSCHEME_COLORSCHEMEDIAGNOSTIC_P_H
#define DIFFSCOPE_COLORSCHEME_COLORSCHEMEDIAGNOSTIC_P_H

#include <colorscheme/ColorSchemeDiagnostic.h>

#include <QSharedData>

namespace ColorScheme {

    class ColorSchemeDiagnosticData : public QSharedData {
    public:
        DiagnosticSeverity severity = DiagnosticSeverity::Error;
        QString key;
        int column = -1;
        QString message;
    };

}

#endif // DIFFSCOPE_COLORSCHEME_COLORSCHEMEDIAGNOSTIC_P_H
