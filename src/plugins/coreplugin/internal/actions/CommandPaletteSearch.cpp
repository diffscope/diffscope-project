// SPDX-FileCopyrightText: Team OpenVPI
// SPDX-License-Identifier: Apache-2.0

#include "CommandPaletteSearch.h"

#include <optional>

#include <QModelIndex>
#include <QStringList>

#include <QAKCore/actionextension.h>
#include <SVSCraftCore/SVSCraftNamespace.h>

namespace Core::Internal {

    bool isSelectableMenuEntry(const QAK::ActionMenuModel::Entry &entry) {
        return entry.visible && entry.enabled && (entry.action || entry.submenu);
    }

    static void appendKeywords(QStringList &keywords, const QAK::ActionPresentation &presentation,
                               const QString &actionId, const QAK::ActionMenuModel *submenu) {
        keywords.append(actionId);
        keywords.append(presentation.keywords);
        keywords.append(presentation.category);
        keywords.append(QAK::ActionText{presentation.shortText, std::nullopt}.withoutMnemonic());
        if (presentation.text != presentation.shortText) {
            keywords.append(QAK::ActionText{presentation.text, std::nullopt}.withoutMnemonic());
        }
        if (submenu) {
            const int count = submenu->rowCount();
            for (int row = 0; row < count; ++row) {
                const auto entry = submenu->entryAt(row);
                if (isSelectableMenuEntry(entry)) {
                    appendKeywords(keywords, entry.presentation, entry.actionId, entry.submenu);
                }
            }
        }
    }

    QString commandPaletteKeywords(const QAK::ActionPresentation &presentation, const QString &actionId,
                                   const QAK::ActionMenuModel *submenu) {
        QStringList keywords;
        appendKeywords(keywords, presentation, actionId, submenu);
        return keywords.join(u'\n');
    }

    QString filterTextForSubmenu(const QModelIndex &index, const QAK::ActionPresentation &presentation,
                                 const QString &actionId, const QString &filterText) {
        if (filterText.isEmpty() ||
            index.data(SVS::SVSCraft::CP_TitleRole).toString().contains(filterText, Qt::CaseInsensitive) ||
            index.data(SVS::SVSCraft::CP_SubtitleRole).toString().contains(filterText, Qt::CaseInsensitive) ||
            commandPaletteKeywords(presentation, actionId).contains(filterText, Qt::CaseInsensitive)) {
            return {};
        }
        return index.data(SVS::SVSCraft::CP_KeywordRole).toString().contains(filterText, Qt::CaseInsensitive) ? filterText : QString();
    }

}
