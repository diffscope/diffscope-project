// SPDX-FileCopyrightText: Team OpenVPI
// SPDX-License-Identifier: Apache-2.0

#ifndef DIFFSCOPE_COREPLUGIN_COMMANDPALETTESEARCH_H
#define DIFFSCOPE_COREPLUGIN_COMMANDPALETTESEARCH_H

#include <QString>

#include <QAKCore/actionmenumodel.h>

class QModelIndex;

namespace Core::Internal {

    bool isSelectableMenuEntry(const QAK::ActionMenuModel::Entry &entry);
    QString commandPaletteKeywords(const QAK::ActionPresentation &presentation, const QString &actionId,
                                   const QAK::ActionMenuModel *submenu = nullptr);
    QString filterTextForSubmenu(const QModelIndex &index, const QAK::ActionPresentation &presentation,
                                 const QString &actionId, const QString &filterText);

}

#endif // DIFFSCOPE_COREPLUGIN_COMMANDPALETTESEARCH_H
