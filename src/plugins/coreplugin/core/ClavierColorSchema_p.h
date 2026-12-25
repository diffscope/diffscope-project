// SPDX-FileCopyrightText: Team OpenVPI
// SPDX-License-Identifier: Apache-2.0

#ifndef DIFFSCOPE_COREPLUGIN_CLAVIERCOLORSCHEMA_P_H
#define DIFFSCOPE_COREPLUGIN_CLAVIERCOLORSCHEMA_P_H

#include <coreplugin/ClavierColorSchema.h>

namespace Core {

    class ClavierColorSchemaPrivate {
        Q_DECLARE_PUBLIC(ClavierColorSchema)
    public:
        ClavierColorSchema *q_ptr = nullptr;
        QColor whiteKeyColor = QColor::fromRgb(0xf8f9fa);
        QColor blackKeyColor = QColor::fromRgb(0x212529);
        QColor whiteKeyTextColor = QColor::fromRgb(0x252525);
        QColor blackKeyTextColor = QColor::fromRgb(0xdadada);
    };

}

#endif // DIFFSCOPE_COREPLUGIN_CLAVIERCOLORSCHEMA_P_H
