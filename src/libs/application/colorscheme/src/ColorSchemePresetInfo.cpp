// SPDX-FileCopyrightText: Team OpenVPI
// SPDX-License-Identifier: LGPL-3.0-or-later

#include "ColorSchemePresetInfo.h"
#include "ColorSchemePresetInfo_p.h"

namespace ColorScheme {

    ColorSchemePresetInfo::ColorSchemePresetInfo()
        : d(new ColorSchemePresetInfoData) {
    }

    ColorSchemePresetInfo::ColorSchemePresetInfo(
        const QString &id,
        const QString &name,
        Appearance appearance,
        bool builtIn,
        const QString &filePath)
        : d(new ColorSchemePresetInfoData) {
        d->id = id;
        d->name = name;
        d->appearance = appearance;
        d->builtIn = builtIn;
        d->filePath = filePath;
    }

    ColorSchemePresetInfo::ColorSchemePresetInfo(const ColorSchemePresetInfo &other) = default;
    ColorSchemePresetInfo::ColorSchemePresetInfo(ColorSchemePresetInfo &&other) noexcept = default;
    ColorSchemePresetInfo::~ColorSchemePresetInfo() = default;

    ColorSchemePresetInfo &ColorSchemePresetInfo::operator=(const ColorSchemePresetInfo &other) = default;
    ColorSchemePresetInfo &ColorSchemePresetInfo::operator=(ColorSchemePresetInfo &&other) noexcept = default;

    bool ColorSchemePresetInfo::isValid() const {
        return !d->id.isEmpty();
    }

    QString ColorSchemePresetInfo::id() const {
        return d->id;
    }

    QString ColorSchemePresetInfo::name() const {
        return d->name;
    }

    Appearance ColorSchemePresetInfo::appearance() const {
        return d->appearance;
    }

    bool ColorSchemePresetInfo::isBuiltIn() const {
        return d->builtIn;
    }

    QString ColorSchemePresetInfo::filePath() const {
        return d->filePath;
    }

    bool ColorSchemePresetInfo::operator==(const ColorSchemePresetInfo &other) const {
        if (d == other.d) {
            return true;
        }
        return d->id == other.d->id
            && d->name == other.d->name
            && d->appearance == other.d->appearance
            && d->builtIn == other.d->builtIn
            && d->filePath == other.d->filePath;
    }

}
