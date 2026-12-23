// SPDX-FileCopyrightText: Team OpenVPI
// SPDX-License-Identifier: LGPL-3.0-or-later

#ifndef DIFFSCOPE_SYNTH_PACKAGEMANAGERINTERFACE_P_H
#define DIFFSCOPE_SYNTH_PACKAGEMANAGERINTERFACE_P_H

#include <synth/PackageManagerInterface.h>

#include <QPointer>

namespace Synth {

    class PackageManagerInterfacePrivate {
        Q_DECLARE_PUBLIC(PackageManagerInterface)

    public:
        explicit PackageManagerInterfacePrivate(PackageManagerInterface *q) : q_ptr(q) {}

        PackageManagerInterface *q_ptr{};
        QPointer<Internal::PackageManagerController> controller;
    };

}

#endif // DIFFSCOPE_SYNTH_PACKAGEMANAGERINTERFACE_P_H
