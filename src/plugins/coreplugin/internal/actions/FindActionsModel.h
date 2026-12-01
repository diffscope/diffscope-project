// SPDX-FileCopyrightText: Team OpenVPI
// SPDX-License-Identifier: Apache-2.0

#ifndef DIFFSCOPE_COREPLUGIN_FINDACTIONSMODEL_H
#define DIFFSCOPE_COREPLUGIN_FINDACTIONSMODEL_H

#include <QAbstractItemModel>
#include <QCollator>
#include <QHash>
#include <QStringList>

namespace QAK {
    class ActionContext;
}

namespace Core {
    class ActionWindowInterfaceBase;
}

namespace Core::Internal {

    class FindActionsAddOn;

    class FindActionsModel : public QAbstractItemModel {
        Q_OBJECT
    public:
        explicit FindActionsModel(QAK::ActionContext *actionContext, FindActionsAddOn *parent = nullptr);

        // QAbstractItemModel interface
        QModelIndex index(int row, int column, const QModelIndex &parent = QModelIndex()) const override;
        QModelIndex parent(const QModelIndex &child) const override;
        int rowCount(const QModelIndex &parent = QModelIndex()) const override;
        int columnCount(const QModelIndex &parent = QModelIndex()) const override;
        QVariant data(const QModelIndex &index, int role = Qt::DisplayRole) const override;

        void setPriorityActions(const QStringList &priorityActions);
        void refresh();
        QString submenuFilterText(const QModelIndex &index, const QString &filterText) const;

        void trigger(const QString &id, ActionWindowInterfaceBase *windowInterface, const QString &filterText);

    private:
        void updateActionList();

        QAK::ActionContext *m_actionContext;
        QStringList m_priorityActions;
        QList<QPair<QString, int>> m_actionList;
        QHash<QString, QString> m_menuKeywords;
        QCollator m_collator;
    };

}

#endif // DIFFSCOPE_COREPLUGIN_FINDACTIONSMODEL_H
