// SPDX-FileCopyrightText: Team OpenVPI
// SPDX-License-Identifier: Apache-2.0

#ifndef DIFFSCOPE_COREPLUGIN_IFILEOPENSELECTOR_P_H
#define DIFFSCOPE_COREPLUGIN_IFILEOPENSELECTOR_P_H

#include <coreplugin/IFileOpenSelector.h>

namespace Core {

    class IFileOpenSelectorPrivate {
        Q_DECLARE_PUBLIC(IFileOpenSelector)
    public:
        IFileOpenSelector *q_ptr = nullptr;
    };

}

#endif // DIFFSCOPE_COREPLUGIN_IFILEOPENSELECTOR_P_H
