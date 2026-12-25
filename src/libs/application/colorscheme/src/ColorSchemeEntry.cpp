// SPDX-FileCopyrightText: Team OpenVPI
// SPDX-License-Identifier: LGPL-3.0-or-later

#include "ColorSchemeEntry.h"
#include "ColorSchemeEntry_p.h"

namespace ColorScheme {

    ColorSchemeEntry::ColorSchemeEntry()
        : d(new ColorSchemeEntryData) {
    }

    ColorSchemeEntry::ColorSchemeEntry(const ColorSchemeEntry &other) = default;
    ColorSchemeEntry::ColorSchemeEntry(ColorSchemeEntry &&other) noexcept = default;
    ColorSchemeEntry::~ColorSchemeEntry() = default;

    ColorSchemeEntry &ColorSchemeEntry::operator=(const ColorSchemeEntry &other) = default;
    ColorSchemeEntry &ColorSchemeEntry::operator=(ColorSchemeEntry &&other) noexcept = default;

    ColorSchemeEntry ColorSchemeEntry::color(
        const QString &id,
        const QString &defaultExpression,
        const QColor &fallbackColor,
        const QString &category,
        const QString &displayName,
        const QString &description) {
        ColorSchemeEntry entry;
        entry.d->id = id;
        entry.d->type = ValueType::Color;
        entry.d->defaultExpression = defaultExpression;
        entry.d->fallbackColor = fallbackColor;
        entry.d->category = category;
        entry.d->displayName = displayName;
        entry.d->description = description;
        return entry;
    }

    ColorSchemeEntry ColorSchemeEntry::colorChange(
        const QString &id,
        const QString &defaultExpression,
        const SVS::ColorChange &fallbackColorChange,
        const QString &category,
        const QString &displayName,
        const QString &description) {
        ColorSchemeEntry entry;
        entry.d->id = id;
        entry.d->type = ValueType::ColorChange;
        entry.d->defaultExpression = defaultExpression;
        entry.d->fallbackColorChange = fallbackColorChange;
        entry.d->category = category;
        entry.d->displayName = displayName;
        entry.d->description = description;
        return entry;
    }

    ColorSchemeEntry ColorSchemeEntry::withAppearanceDefaults(
        const QString &darkDefaultExpression,
        const QString &lightDefaultExpression,
        const QString &highContrastDefaultExpression) const {
        ColorSchemeEntry copy(*this);
        copy.d->darkDefaultExpression = darkDefaultExpression;
        copy.d->lightDefaultExpression = lightDefaultExpression;
        copy.d->highContrastDefaultExpression = highContrastDefaultExpression;
        return copy;
    }

    bool ColorSchemeEntry::isValid() const {
        return !d->id.isEmpty();
    }

    QString ColorSchemeEntry::id() const {
        return d->id;
    }

    ValueType ColorSchemeEntry::type() const {
        return d->type;
    }

    QString ColorSchemeEntry::category() const {
        return d->category;
    }

    QString ColorSchemeEntry::displayName() const {
        return d->displayName;
    }

    QString ColorSchemeEntry::description() const {
        return d->description;
    }

    QString ColorSchemeEntry::defaultExpression() const {
        return d->defaultExpression;
    }

    QString ColorSchemeEntry::defaultExpression(Appearance appearance) const {
        switch (appearance) {
            case Appearance::Dark:
                if (!d->darkDefaultExpression.isEmpty()) {
                    return d->darkDefaultExpression;
                }
                break;
            case Appearance::Light:
                if (!d->lightDefaultExpression.isEmpty()) {
                    return d->lightDefaultExpression;
                }
                break;
            case Appearance::HighContrast:
                if (!d->highContrastDefaultExpression.isEmpty()) {
                    return d->highContrastDefaultExpression;
                }
                break;
        }
        return d->defaultExpression;
    }

    QString ColorSchemeEntry::darkDefaultExpression() const {
        return d->darkDefaultExpression;
    }

    QString ColorSchemeEntry::lightDefaultExpression() const {
        return d->lightDefaultExpression;
    }

    QString ColorSchemeEntry::highContrastDefaultExpression() const {
        return d->highContrastDefaultExpression;
    }

    QColor ColorSchemeEntry::fallbackColor() const {
        return d->fallbackColor;
    }

    SVS::ColorChange ColorSchemeEntry::fallbackColorChange() const {
        return d->fallbackColorChange;
    }

    bool ColorSchemeEntry::operator==(const ColorSchemeEntry &other) const {
        if (d == other.d) {
            return true;
        }
        return d->id == other.d->id
            && d->type == other.d->type
            && d->category == other.d->category
            && d->displayName == other.d->displayName
            && d->description == other.d->description
            && d->defaultExpression == other.d->defaultExpression
            && d->darkDefaultExpression == other.d->darkDefaultExpression
            && d->lightDefaultExpression == other.d->lightDefaultExpression
            && d->highContrastDefaultExpression == other.d->highContrastDefaultExpression
            && d->fallbackColor == other.d->fallbackColor
            && d->fallbackColorChange == other.d->fallbackColorChange;
    }

}
