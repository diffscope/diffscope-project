// SPDX-FileCopyrightText: Team OpenVPI
// SPDX-License-Identifier: Apache-2.0

#include "IFileOpenSelector.h"
#include "IFileOpenSelector_p.h"

namespace Core {

    IFileOpenSelector::IFileOpenSelector(QObject *parent) : QObject(parent), d_ptr(new IFileOpenSelectorPrivate) {
        Q_D(IFileOpenSelector);
        d->q_ptr = this;
    }

    IFileOpenSelector::~IFileOpenSelector() = default;

}

#include "moc_IFileOpenSelector.cpp"
