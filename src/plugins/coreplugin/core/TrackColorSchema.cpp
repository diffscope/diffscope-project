// SPDX-FileCopyrightText: Team OpenVPI
// SPDX-License-Identifier: Apache-2.0

#include "TrackColorSchema.h"
#include "TrackColorSchema_p.h"

namespace Core {

    namespace {

        QColor wrappedAt(const QList<QColor> &list, int index, const QColor &fallback) {
            if (list.isEmpty()) {
                return fallback;
            }
            const int size = static_cast<int>(list.size());
            int normalized = index % size;
            if (normalized < 0) {
                normalized += size;
            }
            return list.at(normalized);
        }

    }

    TrackColorSchema::TrackColorSchema(QObject *parent) : QObject(parent), d_ptr(new TrackColorSchemaPrivate) {
        Q_D(TrackColorSchema);
        d->q_ptr = this;
        d->colors = {
            QColor::fromRgb(0x5566ff),
            QColor::fromRgb(0x8f50ef),
            QColor::fromRgb(0xb641c3),
            QColor::fromRgb(0xc64291),
            QColor::fromRgb(0xcf4553),
            QColor::fromRgb(0xae693a),
            QColor::fromRgb(0x887f2d),
            QColor::fromRgb(0x668a2e),
            QColor::fromRgb(0x3b9331),
            QColor::fromRgb(0x319257),
            QColor::fromRgb(0x2f8d84),
            QColor::fromRgb(0x3c84b4),
        };
        d->foregroundPrimaryColors = QList<QColor>(d->colors.size(), QColor::fromRgb(0xfcfcfc));
        d->foregroundSecondaryColors = QList<QColor>(d->colors.size(), QColor::fromRgba(0xa0fcfcfc));
    }

    TrackColorSchema::~TrackColorSchema() = default;

    QList<QColor> TrackColorSchema::colors() const {
        Q_D(const TrackColorSchema);
        return d->colors;
    }

    void TrackColorSchema::setColors(const QList<QColor> &colors) {
        Q_D(TrackColorSchema);
        if (d->colors == colors)
            return;
        d->colors = colors;
        Q_EMIT colorsChanged(d->colors);
        Q_EMIT schemaChanged();
    }

    QList<QColor> TrackColorSchema::foregroundPrimaryColors() const {
        Q_D(const TrackColorSchema);
        return d->foregroundPrimaryColors;
    }

    void TrackColorSchema::setForegroundPrimaryColors(const QList<QColor> &colors) {
        Q_D(TrackColorSchema);
        if (d->foregroundPrimaryColors == colors)
            return;
        d->foregroundPrimaryColors = colors;
        Q_EMIT foregroundPrimaryColorsChanged(d->foregroundPrimaryColors);
        Q_EMIT schemaChanged();
    }

    QList<QColor> TrackColorSchema::foregroundSecondaryColors() const {
        Q_D(const TrackColorSchema);
        return d->foregroundSecondaryColors;
    }

    void TrackColorSchema::setForegroundSecondaryColors(const QList<QColor> &colors) {
        Q_D(TrackColorSchema);
        if (d->foregroundSecondaryColors == colors)
            return;
        d->foregroundSecondaryColors = colors;
        Q_EMIT foregroundSecondaryColorsChanged(d->foregroundSecondaryColors);
        Q_EMIT schemaChanged();
    }

    void TrackColorSchema::setSchema(
        const QList<QColor> &colors,
        const QList<QColor> &foregroundPrimaryColors,
        const QList<QColor> &foregroundSecondaryColors) {
        Q_D(TrackColorSchema);
        const bool cChanged = d->colors != colors;
        const bool pChanged = d->foregroundPrimaryColors != foregroundPrimaryColors;
        const bool sChanged = d->foregroundSecondaryColors != foregroundSecondaryColors;
        if (!cChanged && !pChanged && !sChanged) {
            return;
        }
        d->colors = colors;
        d->foregroundPrimaryColors = foregroundPrimaryColors;
        d->foregroundSecondaryColors = foregroundSecondaryColors;
        if (cChanged) {
            Q_EMIT colorsChanged(d->colors);
        }
        if (pChanged) {
            Q_EMIT foregroundPrimaryColorsChanged(d->foregroundPrimaryColors);
        }
        if (sChanged) {
            Q_EMIT foregroundSecondaryColorsChanged(d->foregroundSecondaryColors);
        }
        Q_EMIT schemaChanged();
    }

    QColor TrackColorSchema::colorAt(int index) const {
        Q_D(const TrackColorSchema);
        return wrappedAt(d->colors, index, QColor::fromRgb(0x5566ff));
    }

    QColor TrackColorSchema::foregroundPrimaryColorAt(int index) const {
        Q_D(const TrackColorSchema);
        return wrappedAt(d->foregroundPrimaryColors, index, QColor::fromRgb(0xfcfcfc));
    }

    QColor TrackColorSchema::foregroundSecondaryColorAt(int index) const {
        Q_D(const TrackColorSchema);
        return wrappedAt(d->foregroundSecondaryColors, index, QColor::fromRgba(0xa0fcfcfc));
    }

}

#include "moc_TrackColorSchema.cpp"
