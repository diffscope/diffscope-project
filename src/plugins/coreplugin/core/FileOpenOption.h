// SPDX-FileCopyrightText: Team OpenVPI
// SPDX-License-Identifier: Apache-2.0

#ifndef DIFFSCOPE_COREPLUGIN_FILEOPENOPTION_H
#define DIFFSCOPE_COREPLUGIN_FILEOPENOPTION_H

#include <QString>
#include <QVariant>

#include <coreplugin/coreglobal.h>

namespace Core {

    struct CORE_EXPORT FileOpenOption {
        QString title;
        QString description;
        QVariant icon;
    };

}

#endif // DIFFSCOPE_COREPLUGIN_FILEOPENOPTION_H
