// SPDX-FileCopyrightText: Team OpenVPI
// SPDX-License-Identifier: LGPL-3.0-or-later

#ifndef DIFFSCOPE_COLORSCHEME_COLORSCHEMESNAPSHOT_H
#define DIFFSCOPE_COLORSCHEME_COLORSCHEMESNAPSHOT_H

#include <QColor>
#include <QList>
#include <QSharedDataPointer>
#include <QString>

#include <SVSCraftGui/ColorChange.h>

#include <colorscheme/ColorSchemeDiagnostic.h>
#include <colorscheme/ColorSchemeTypes.h>
#include <colorscheme/colorschemeglobal.h>

namespace ColorScheme {

    class ColorSchemeSnapshotData;

    class COLORSCHEME_EXPORT ColorSchemeSnapshot {
    public:
        ColorSchemeSnapshot();
        ColorSchemeSnapshot(const ColorSchemeSnapshot &other);
        ColorSchemeSnapshot(ColorSchemeSnapshot &&other) noexcept;
        ~ColorSchemeSnapshot();

        ColorSchemeSnapshot &operator=(const ColorSchemeSnapshot &other);
        ColorSchemeSnapshot &operator=(ColorSchemeSnapshot &&other) noexcept;

        bool isValid() const;
        QString presetId() const;
        Appearance appearance() const;

        bool contains(const QString &id) const;
        QColor color(const QString &id, const QColor &fallback = {}) const;
        SVS::ColorChange colorChange(const QString &id, const SVS::ColorChange &fallback = {}) const;
        QList<ColorSchemeDiagnostic> diagnostics() const;

        bool operator==(const ColorSchemeSnapshot &other) const;

    private:
        friend class ColorSchemeEvaluator;
        explicit ColorSchemeSnapshot(QSharedDataPointer<ColorSchemeSnapshotData> data);
        QSharedDataPointer<ColorSchemeSnapshotData> d;
    };

}

#endif // DIFFSCOPE_COLORSCHEME_COLORSCHEMESNAPSHOT_H
