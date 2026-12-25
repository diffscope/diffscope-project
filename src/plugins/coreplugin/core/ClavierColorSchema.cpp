// SPDX-FileCopyrightText: Team OpenVPI
// SPDX-License-Identifier: Apache-2.0

#include "ClavierColorSchema.h"
#include "ClavierColorSchema_p.h"

namespace Core {

    ClavierColorSchema::ClavierColorSchema(QObject *parent)
        : QObject(parent), d_ptr(new ClavierColorSchemaPrivate) {
        Q_D(ClavierColorSchema);
        d->q_ptr = this;
    }

    ClavierColorSchema::~ClavierColorSchema() = default;

    QColor ClavierColorSchema::whiteKeyColor() const {
        Q_D(const ClavierColorSchema);
        return d->whiteKeyColor;
    }

    void ClavierColorSchema::setWhiteKeyColor(const QColor &color) {
        Q_D(ClavierColorSchema);
        if (d->whiteKeyColor == color) {
            return;
        }
        d->whiteKeyColor = color;
        Q_EMIT whiteKeyColorChanged();
    }

    QColor ClavierColorSchema::blackKeyColor() const {
        Q_D(const ClavierColorSchema);
        return d->blackKeyColor;
    }

    void ClavierColorSchema::setBlackKeyColor(const QColor &color) {
        Q_D(ClavierColorSchema);
        if (d->blackKeyColor == color) {
            return;
        }
        d->blackKeyColor = color;
        Q_EMIT blackKeyColorChanged();
    }

    QColor ClavierColorSchema::whiteKeyTextColor() const {
        Q_D(const ClavierColorSchema);
        return d->whiteKeyTextColor;
    }

    void ClavierColorSchema::setWhiteKeyTextColor(const QColor &color) {
        Q_D(ClavierColorSchema);
        if (d->whiteKeyTextColor == color) {
            return;
        }
        d->whiteKeyTextColor = color;
        Q_EMIT whiteKeyTextColorChanged();
    }

    QColor ClavierColorSchema::blackKeyTextColor() const {
        Q_D(const ClavierColorSchema);
        return d->blackKeyTextColor;
    }

    void ClavierColorSchema::setBlackKeyTextColor(const QColor &color) {
        Q_D(ClavierColorSchema);
        if (d->blackKeyTextColor == color) {
            return;
        }
        d->blackKeyTextColor = color;
        Q_EMIT blackKeyTextColorChanged();
    }

}

#include "moc_ClavierColorSchema.cpp"
