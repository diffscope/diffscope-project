// SPDX-FileCopyrightText: Team OpenVPI
// SPDX-License-Identifier: LGPL-3.0-or-later

#ifndef DIFFSCOPE_COLORSCHEME_COLORSCHEMEENTRY_H
#define DIFFSCOPE_COLORSCHEME_COLORSCHEMEENTRY_H

#include <QColor>
#include <QSharedDataPointer>
#include <QString>

#include <SVSCraftGui/ColorChange.h>

#include <colorscheme/ColorSchemeTypes.h>
#include <colorscheme/colorschemeglobal.h>

namespace ColorScheme {

    class ColorSchemeEntryData;

    class COLORSCHEME_EXPORT ColorSchemeEntry {
    public:
        ColorSchemeEntry();
        ColorSchemeEntry(const ColorSchemeEntry &other);
        ColorSchemeEntry(ColorSchemeEntry &&other) noexcept;
        ~ColorSchemeEntry();

        ColorSchemeEntry &operator=(const ColorSchemeEntry &other);
        ColorSchemeEntry &operator=(ColorSchemeEntry &&other) noexcept;

        static ColorSchemeEntry color(
            const QString &id,
            const QString &defaultExpression,
            const QColor &fallbackColor,
            const QString &category = {},
            const QString &displayName = {},
            const QString &description = {});

        static ColorSchemeEntry colorChange(
            const QString &id,
            const QString &defaultExpression,
            const SVS::ColorChange &fallbackColorChange,
            const QString &category = {},
            const QString &displayName = {},
            const QString &description = {});

        ColorSchemeEntry withAppearanceDefaults(
            const QString &darkDefaultExpression,
            const QString &lightDefaultExpression,
            const QString &highContrastDefaultExpression) const;

        bool isValid() const;

        QString id() const;
        ValueType type() const;
        QString category() const;
        QString displayName() const;
        QString description() const;

        QString defaultExpression() const;
        QString defaultExpression(Appearance appearance) const;
        QString darkDefaultExpression() const;
        QString lightDefaultExpression() const;
        QString highContrastDefaultExpression() const;

        QColor fallbackColor() const;
        SVS::ColorChange fallbackColorChange() const;

        bool operator==(const ColorSchemeEntry &other) const;

    private:
        QSharedDataPointer<ColorSchemeEntryData> d;
    };

}

#endif // DIFFSCOPE_COLORSCHEME_COLORSCHEMEENTRY_H
