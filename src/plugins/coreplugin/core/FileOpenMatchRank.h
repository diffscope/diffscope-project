// SPDX-FileCopyrightText: Team OpenVPI
// SPDX-License-Identifier: Apache-2.0

#ifndef DIFFSCOPE_COREPLUGIN_FILEOPENMATCHRANK_H
#define DIFFSCOPE_COREPLUGIN_FILEOPENMATCHRANK_H

namespace Core {

    enum class FileOpenMatchRank {
        Primary,
        Standard,
        Fallback,
        CatchAll,
    };

}

#endif // DIFFSCOPE_COREPLUGIN_FILEOPENMATCHRANK_H
