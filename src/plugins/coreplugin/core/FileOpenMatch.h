// SPDX-FileCopyrightText: Team OpenVPI
// SPDX-License-Identifier: Apache-2.0

#ifndef DIFFSCOPE_COREPLUGIN_FILEOPENMATCH_H
#define DIFFSCOPE_COREPLUGIN_FILEOPENMATCH_H

#include <QSet>
#include <QString>
#include <QVariant>

#include <coreplugin/FileOpenMatchRank.h>
#include <coreplugin/coreglobal.h>

namespace Core {

    struct CORE_EXPORT FileOpenMatch {
        QSet<qsizetype> indexes;
        QString title;
        QString description;
        QVariant icon;
        FileOpenMatchRank rank = FileOpenMatchRank::Standard;
    };

}

#endif // DIFFSCOPE_COREPLUGIN_FILEOPENMATCH_H
