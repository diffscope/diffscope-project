// SPDX-FileCopyrightText: Team OpenVPI
// SPDX-License-Identifier: LGPL-3.0-or-later

#ifndef DIFFSCOPE_COLORSCHEME_COLORSCHEMEDIAGNOSTIC_H
#define DIFFSCOPE_COLORSCHEME_COLORSCHEMEDIAGNOSTIC_H

#include <QSharedDataPointer>
#include <QString>

#include <colorscheme/ColorSchemeTypes.h>
#include <colorscheme/colorschemeglobal.h>

namespace ColorScheme {

    class ColorSchemeDiagnosticData;

    class COLORSCHEME_EXPORT ColorSchemeDiagnostic {
    public:
        ColorSchemeDiagnostic();
        ColorSchemeDiagnostic(DiagnosticSeverity severity, const QString &key, int column, const QString &message);
        ColorSchemeDiagnostic(const ColorSchemeDiagnostic &other);
        ColorSchemeDiagnostic(ColorSchemeDiagnostic &&other) noexcept;
        ~ColorSchemeDiagnostic();

        ColorSchemeDiagnostic &operator=(const ColorSchemeDiagnostic &other);
        ColorSchemeDiagnostic &operator=(ColorSchemeDiagnostic &&other) noexcept;

        DiagnosticSeverity severity() const;
        QString key() const;
        int column() const;
        QString message() const;
        QString toString() const;

        bool operator==(const ColorSchemeDiagnostic &other) const;

    private:
        QSharedDataPointer<ColorSchemeDiagnosticData> d;
    };

}

#endif // DIFFSCOPE_COLORSCHEME_COLORSCHEMEDIAGNOSTIC_H
