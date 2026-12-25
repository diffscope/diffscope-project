// SPDX-FileCopyrightText: Team OpenVPI
// SPDX-License-Identifier: LGPL-3.0-or-later

#include "ColorSchemeTypes.h"

namespace ColorScheme {

    QString appearanceToString(Appearance appearance) {
        switch (appearance) {
            case Appearance::Dark:
                return QStringLiteral("dark");
            case Appearance::Light:
                return QStringLiteral("light");
            case Appearance::HighContrast:
                return QStringLiteral("highContrast");
        }
        return QStringLiteral("dark");
    }

    std::optional<Appearance> appearanceFromString(QStringView value) {
        if (value == u"dark") {
            return Appearance::Dark;
        }
        if (value == u"light") {
            return Appearance::Light;
        }
        if (value == u"highContrast") {
            return Appearance::HighContrast;
        }
        return std::nullopt;
    }

    QString valueTypeToString(ValueType type) {
        switch (type) {
            case ValueType::Color:
                return QStringLiteral("Color");
            case ValueType::ColorChange:
                return QStringLiteral("ColorChange");
        }
        return QStringLiteral("Color");
    }

}
