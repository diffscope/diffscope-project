// SPDX-FileCopyrightText: Team OpenVPI
// SPDX-License-Identifier: LGPL-3.0-or-later

#ifndef DIFFSCOPE_SYNTH_DSSPSERVERINTERFACE_P_H
#define DIFFSCOPE_SYNTH_DSSPSERVERINTERFACE_P_H

#include <synth/DsspServerInterface.h>

#include <QPointer>

namespace Synth {

    class DsspServerInterfacePrivate {
        Q_DECLARE_PUBLIC(DsspServerInterface)

    public:
        explicit DsspServerInterfacePrivate(DsspServerInterface *q) : q_ptr(q) {}

        DsspServerInterface *q_ptr{};
        QPointer<Internal::DsspServerManager> manager;
    };

}

#endif // DIFFSCOPE_SYNTH_DSSPSERVERINTERFACE_P_H
