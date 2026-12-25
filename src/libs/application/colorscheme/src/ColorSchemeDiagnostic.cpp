// SPDX-FileCopyrightText: Team OpenVPI
// SPDX-License-Identifier: LGPL-3.0-or-later

#include "ColorSchemeDiagnostic.h"
#include "ColorSchemeDiagnostic_p.h"

namespace ColorScheme {

    ColorSchemeDiagnostic::ColorSchemeDiagnostic()
        : d(new ColorSchemeDiagnosticData) {
    }

    ColorSchemeDiagnostic::ColorSchemeDiagnostic(DiagnosticSeverity severity, const QString &key, int column, const QString &message)
        : d(new ColorSchemeDiagnosticData) {
        d->severity = severity;
        d->key = key;
        d->column = column;
        d->message = message;
    }

    ColorSchemeDiagnostic::ColorSchemeDiagnostic(const ColorSchemeDiagnostic &other) = default;
    ColorSchemeDiagnostic::ColorSchemeDiagnostic(ColorSchemeDiagnostic &&other) noexcept = default;
    ColorSchemeDiagnostic::~ColorSchemeDiagnostic() = default;

    ColorSchemeDiagnostic &ColorSchemeDiagnostic::operator=(const ColorSchemeDiagnostic &other) = default;
    ColorSchemeDiagnostic &ColorSchemeDiagnostic::operator=(ColorSchemeDiagnostic &&other) noexcept = default;

    DiagnosticSeverity ColorSchemeDiagnostic::severity() const {
        return d->severity;
    }

    QString ColorSchemeDiagnostic::key() const {
        return d->key;
    }

    int ColorSchemeDiagnostic::column() const {
        return d->column;
    }

    QString ColorSchemeDiagnostic::message() const {
        return d->message;
    }

    QString ColorSchemeDiagnostic::toString() const {
        const QString level = d->severity == DiagnosticSeverity::Error
            ? QStringLiteral("error")
            : QStringLiteral("warning");
        if (d->key.isEmpty()) {
            return QStringLiteral("[%1] %2").arg(level, d->message);
        }
        if (d->column >= 0) {
            return QStringLiteral("[%1] %2 (column %3): %4").arg(level, d->key).arg(d->column + 1).arg(d->message);
        }
        return QStringLiteral("[%1] %2: %3").arg(level, d->key, d->message);
    }

    bool ColorSchemeDiagnostic::operator==(const ColorSchemeDiagnostic &other) const {
        if (d == other.d) {
            return true;
        }
        return d->severity == other.d->severity
            && d->key == other.d->key
            && d->column == other.d->column
            && d->message == other.d->message;
    }

}
