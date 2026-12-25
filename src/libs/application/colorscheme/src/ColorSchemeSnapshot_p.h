// SPDX-FileCopyrightText: Team OpenVPI
// SPDX-License-Identifier: LGPL-3.0-or-later

#ifndef DIFFSCOPE_COLORSCHEME_COLORSCHEMESNAPSHOT_P_H
#define DIFFSCOPE_COLORSCHEME_COLORSCHEMESNAPSHOT_P_H

#include <colorscheme/ColorSchemeSnapshot.h>

#include <QHash>
#include <QSharedData>

namespace ColorScheme {

    class ColorSchemeSnapshotData : public QSharedData {
    public:
        QString presetId;
        Appearance appearance = Appearance::Dark;
        QHash<QString, QColor> colors;
        QHash<QString, SVS::ColorChange> colorChanges;
        QList<ColorSchemeDiagnostic> diagnostics;
        bool valid = false;
    };

}

#endif // DIFFSCOPE_COLORSCHEME_COLORSCHEMESNAPSHOT_P_H
