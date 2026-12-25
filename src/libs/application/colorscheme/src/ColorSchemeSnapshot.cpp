// SPDX-FileCopyrightText: Team OpenVPI
// SPDX-License-Identifier: LGPL-3.0-or-later

#include "ColorSchemeSnapshot.h"
#include "ColorSchemeSnapshot_p.h"

#include <utility>

namespace ColorScheme {

    ColorSchemeSnapshot::ColorSchemeSnapshot()
        : d(new ColorSchemeSnapshotData) {
    }

    ColorSchemeSnapshot::ColorSchemeSnapshot(QSharedDataPointer<ColorSchemeSnapshotData> data)
        : d(std::move(data)) {
    }

    ColorSchemeSnapshot::ColorSchemeSnapshot(const ColorSchemeSnapshot &other) = default;
    ColorSchemeSnapshot::ColorSchemeSnapshot(ColorSchemeSnapshot &&other) noexcept = default;
    ColorSchemeSnapshot::~ColorSchemeSnapshot() = default;

    ColorSchemeSnapshot &ColorSchemeSnapshot::operator=(const ColorSchemeSnapshot &other) = default;
    ColorSchemeSnapshot &ColorSchemeSnapshot::operator=(ColorSchemeSnapshot &&other) noexcept = default;

    bool ColorSchemeSnapshot::isValid() const {
        return d->valid;
    }

    QString ColorSchemeSnapshot::presetId() const {
        return d->presetId;
    }

    Appearance ColorSchemeSnapshot::appearance() const {
        return d->appearance;
    }

    bool ColorSchemeSnapshot::contains(const QString &id) const {
        return d->colors.contains(id) || d->colorChanges.contains(id);
    }

    QColor ColorSchemeSnapshot::color(const QString &id, const QColor &fallback) const {
        const auto it = d->colors.constFind(id);
        return it != d->colors.constEnd() ? *it : fallback;
    }

    SVS::ColorChange ColorSchemeSnapshot::colorChange(const QString &id, const SVS::ColorChange &fallback) const {
        const auto it = d->colorChanges.constFind(id);
        return it != d->colorChanges.constEnd() ? *it : fallback;
    }

    QList<ColorSchemeDiagnostic> ColorSchemeSnapshot::diagnostics() const {
        return d->diagnostics;
    }

    bool ColorSchemeSnapshot::operator==(const ColorSchemeSnapshot &other) const {
        if (d == other.d) {
            return true;
        }
        return d->valid == other.d->valid
            && d->presetId == other.d->presetId
            && d->appearance == other.d->appearance
            && d->colors == other.d->colors
            && d->colorChanges == other.d->colorChanges
            && d->diagnostics == other.d->diagnostics;
    }

}
