// SPDX-FileCopyrightText: Team OpenVPI
// SPDX-License-Identifier: LGPL-3.0-or-later

#ifndef DIFFSCOPE_COLORSCHEME_COLORSCHEMETYPES_H
#define DIFFSCOPE_COLORSCHEME_COLORSCHEMETYPES_H

#include <optional>

#include <QMetaObject>
#include <QString>
#include <QStringView>
#include <qqmlintegration.h>

#include <colorscheme/colorschemeglobal.h>

namespace ColorScheme {

    Q_NAMESPACE_EXPORT(COLORSCHEME_EXPORT)
    QML_NAMED_ELEMENT(ColorScheme)

    enum class ValueType {
        Color,
        ColorChange,
    };
    Q_ENUM_NS(ValueType)

    enum class Appearance {
        Dark,
        Light,
        HighContrast,
    };
    Q_ENUM_NS(Appearance)

    enum class DiagnosticSeverity {
        Warning,
        Error,
    };
    Q_ENUM_NS(DiagnosticSeverity)

    COLORSCHEME_EXPORT QString appearanceToString(Appearance appearance);
    COLORSCHEME_EXPORT std::optional<Appearance> appearanceFromString(QStringView value);
    COLORSCHEME_EXPORT QString valueTypeToString(ValueType type);

}

#endif // DIFFSCOPE_COLORSCHEME_COLORSCHEMETYPES_H
