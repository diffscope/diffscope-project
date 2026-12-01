// SPDX-FileCopyrightText: Team OpenVPI
// SPDX-License-Identifier: Apache-2.0

#include "FindActionsModel.h"

#include <algorithm>
#include <optional>

#include <QHash>
#include <QKeySequence>
#include <QWindow>

#include <QAKCore/actioncontext.h>
#include <QAKCore/actionextension.h>
#include <QAKCore/actionregistry.h>

#include <SVSCraftCore/SVSCraftNamespace.h>

#include <coreplugin/ActionWindowInterfaceBase.h>
#include <coreplugin/CoreInterface.h>
#include <coreplugin/internal/CommandPaletteSearch.h>
#include <coreplugin/internal/FindActionsAddOn.h>

namespace Core::Internal {

    FindActionsModel::FindActionsModel(QAK::ActionContext *actionContext, FindActionsAddOn *parent)
        : QAbstractItemModel(parent), m_actionContext(actionContext) {
        m_collator.setNumericMode(true);
        m_collator.setCaseSensitivity(Qt::CaseInsensitive);
    }

    QModelIndex FindActionsModel::index(int row, int column, const QModelIndex &parent) const {
        if (parent.isValid() || column != 0 || row < 0 || row >= m_actionList.size()) {
            return QModelIndex();
        }
        return createIndex(row, column);
    }

    QModelIndex FindActionsModel::parent(const QModelIndex &child) const {
        Q_UNUSED(child)
        return QModelIndex();
    }

    int FindActionsModel::rowCount(const QModelIndex &parent) const {
        if (parent.isValid()) {
            return 0;
        }
        return m_actionList.size();
    }

    int FindActionsModel::columnCount(const QModelIndex &parent) const {
        Q_UNUSED(parent)
        return 1;
    }

    enum ActionInternalFlag {
        None,
        Checkable,
        Separator,
        Menu,
    };

    QVariant FindActionsModel::data(const QModelIndex &index, int role) const {
        if (!index.isValid() || index.row() >= m_actionList.size()) {
            return QVariant();
        }

        const auto &[actionId, flag] = m_actionList.at(index.row());

        switch (role) {
            case Qt::DisplayRole:
                return actionId;
            case SVS::SVSCraft::CP_TitleRole: {
                const auto presentation = m_actionContext->presentation(actionId);
                auto text = QAK::ActionText{presentation.text, std::nullopt}.withoutMnemonic();
                if (flag == Checkable) {
                    text = tr("Toggle \"%1\"").arg(text);
                } else if (flag == Menu) {
                    text = tr("Open Menu \"%1\"...").arg(text);
                }
                const auto &category = presentation.category;
                if (category.isEmpty())
                    return text;
                return tr("%1: %2").arg(category, text);
            }

            case SVS::SVSCraft::CP_SubtitleRole:
                return QString();

            case SVS::SVSCraft::CP_KeywordRole:
                return flag == Menu ? m_menuKeywords.value(actionId) : actionId;

            case SVS::SVSCraft::CP_DescriptionRole:
                return m_actionContext->presentation(actionId).description;

            case SVS::SVSCraft::CP_KeySequenceRole: {
                QStringList shortcuts;
                for (const auto &shortcut : m_actionContext->presentation(actionId).shortcuts)
                    shortcuts.append(shortcut.toString(QKeySequence::NativeText));
                return shortcuts;
            }

            case SVS::SVSCraft::CP_TagRole:
                return m_priorityActions.contains(actionId) ? tr("recently used") : "";

            case SVS::SVSCraft::CP_IsSeparatorRole:
                return flag == Separator;

            default:
                return QVariant();
        }
    }

    static bool includeActionPredicate(const QString &id) {
        static const QString namespaceUri = "http://schemas.diffscope.org/diffscope/actions/diffscope";
        auto info = CoreInterface::actionRegistry()->actionInfo(id).value_or(QAK::ActionItemInfo());
        if (info.attributes().contains(QAK::ActionAttributeKey("excludeFromCommands", namespaceUri))) {
            return false;
        }
        auto componentType = info.attributes().value(QAK::ActionAttributeKey("componentType", namespaceUri));
        if (!componentType.isEmpty() && componentType != "action" && componentType != "menu") {
            return false;
        }
        return true;
    }

    void FindActionsModel::setPriorityActions(const QStringList &priorityActions) {
        m_priorityActions = priorityActions;
    }

    void FindActionsModel::refresh() {
        updateActionList();
    }

    QString FindActionsModel::submenuFilterText(const QModelIndex &index, const QString &filterText) const {
        if (filterText.isEmpty() || !index.isValid() || index.row() >= m_actionList.size()) {
            return {};
        }
        const auto &[actionId, flag] = m_actionList.at(index.row());
        if (flag != Menu) {
            return {};
        }
        return filterTextForSubmenu(index, m_actionContext->presentation(actionId), actionId, filterText);
    }

    void FindActionsModel::trigger(const QString &id, ActionWindowInterfaceBase *windowInterface, const QString &filterText) {
        if (auto *menu = m_actionContext->menu(id)) {
            if (menu->isEnabled() && menu->isVisible())
                windowInterface->execMenuQuickPick(m_actionContext->menuModel(id), filterText);
        } else if (auto *action = m_actionContext->action(id); action && action->isVisible()) {
            if (auto *window = windowInterface->window())
                windowInterface->triggerAction(id, window->property("contentItem").value<QObject *>());
        }
    }

    void FindActionsModel::updateActionList() {
        beginResetModel();

        m_actionList.clear();
        m_menuKeywords.clear();

        QStringList remainingActions;
        QHash<QString, int> flags;
        const auto add = [&](const QString &id, int flag) {
            if (!includeActionPredicate(id))
                return;
            flags.insert(id, flag);
            if (flag == Menu) {
                auto *submenu = m_actionContext->menuModel(id);
                m_menuKeywords.insert(id, commandPaletteKeywords(m_actionContext->presentation(id), id, submenu));
            }
            if (!m_priorityActions.contains(id))
                remainingActions.append(id);
        };
        for (auto *action : m_actionContext->registeredActions()) {
            if (action->isEnabled() && action->isVisible())
                add(action->actionId(), action->isCheckable() ? Checkable : None);
        }
        for (auto *menu : m_actionContext->registeredMenus()) {
            if (menu->isEnabled() && menu->isVisible())
                add(menu->actionId(), Menu);
        }
        for (const auto &id : m_priorityActions) {
            const auto flag = flags.constFind(id);
            if (flag != flags.cend())
                m_actionList.append({id, flag.value()});
        }
        if (!m_actionList.isEmpty() && !remainingActions.isEmpty())
            m_actionList.append({{}, Separator});
        std::sort(remainingActions.begin(), remainingActions.end(), [this](const QString &a, const QString &b) {
            return m_collator.compare(a, b) < 0;
        });
        for (const auto &id : remainingActions)
            m_actionList.append({id, flags.value(id)});

        endResetModel();
    }
}
