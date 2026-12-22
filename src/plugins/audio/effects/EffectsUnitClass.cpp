// SPDX-FileCopyrightText: Team OpenVPI
// SPDX-License-Identifier: LGPL-3.0-or-later

#include "EffectsUnitClass.h"
#include "EffectsUnitClass_p.h"

namespace Audio {

    EffectsUnitClass::EffectsUnitClass(const QString &name, QObject *parent)
        : QObject(parent), d_ptr(new EffectsUnitClassPrivate) {
        Q_D(EffectsUnitClass);
        d->q_ptr = this;
        d->name = name;
    }

    EffectsUnitClass::~EffectsUnitClass() = default;

    QString EffectsUnitClass::name() const {
        Q_D(const EffectsUnitClass);
        return d->name;
    }

    QJsonValue EffectsUnitClass::dataSchema() const {
        return QJsonValue(QJsonValue::Undefined);
    }

}

#include "moc_EffectsUnitClass.cpp"
