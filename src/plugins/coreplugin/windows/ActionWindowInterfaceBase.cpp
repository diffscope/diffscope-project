// SPDX-FileCopyrightText: Team OpenVPI
// SPDX-License-Identifier: Apache-2.0

#include "ActionWindowInterfaceBase.h"

#include <optional>

#include <QAbstractItemModel>
#include <QJSValue>
#include <QPointer>
#include <QQmlEngine>
#include <QStandardItemModel>
#include <QWidget>
#include <QWindow>

#include <QAKCore/actioncontext.h>
#include <QAKCore/actionextension.h>
#include <QAKCore/actionmenumodel.h>
#include <QAKCore/triggercontext.h>

#include <SVSCraftCore/SVSCraftNamespace.h>

#include <uishell/ActionIconProvider.h>
#include <coreplugin/CoreInterface.h>
#include <coreplugin/QuickInput.h>
#include <coreplugin/QuickPick.h>
#include <coreplugin/internal/CommandPaletteSearch.h>

namespace Core {

    class ActionWindowInterfaceBasePrivate {
        Q_DECLARE_PUBLIC(ActionWindowInterfaceBase)
    public:
        ActionWindowInterfaceBase *q_ptr;
        QAK::ActionContext *actionContext;

        void init() {
            Q_Q(ActionWindowInterfaceBase);
            actionContext = new QAK::ActionContext(CoreInterface::actionRegistry(), q);
            actionContext->beginUpdate();
            QObject::connect(q, &WindowInterface::windowChanged, actionContext, &QAK::ActionContext::setShortcutHost);
        }
    };

    QAK::ActionContext *ActionWindowInterfaceBase::actionContext() const {
        Q_D(const ActionWindowInterfaceBase);
        return d->actionContext;
    }

    QWidget *ActionWindowInterfaceBase::invisibleCentralWidget() const {
        return window()->property("invisibleCentralWidget").value<QWidget *>();
    }

    bool ActionWindowInterfaceBase::triggerAction(const QString &id, QObject *source) {
        Q_D(ActionWindowInterfaceBase);
        return d->actionContext->trigger(id, QAK::TriggerContext(QAK::TriggerContext::Origin::Application, source));
    }

    int ActionWindowInterfaceBase::execQuickPick(QAbstractItemModel *model, const QString &placeholderText, int defaultIndex, const QString &initialFilterText) {
        QuickPick quickPick;
        quickPick.setWindowHandle(this);
        quickPick.setModel(model);
        quickPick.setPlaceholderText(placeholderText);
        quickPick.setFilterText(initialFilterText);
        quickPick.setCurrentIndex(defaultIndex);
        return quickPick.exec();
    }

    void ActionWindowInterfaceBase::execMenuQuickPick(QAK::ActionMenuModel *menu) {
        execMenuQuickPick(menu, {});
    }

    void ActionWindowInterfaceBase::execMenuQuickPick(QAK::ActionMenuModel *menu, const QString &initialFilterText) {
        if (!menu || !window())
            return;
        const QPointer<QAK::ActionMenuModel> menuGuard(menu);
        QStandardItemModel model;
        QList<QAK::ActionMenuModel::Entry> choices;
        int initialIndex = -1;
        for (int row = 0; row < menu->rowCount(); ++row) {
            const auto entry = menu->entryAt(row);
            if (!Internal::isSelectableMenuEntry(entry))
                continue;
            auto *item = new QStandardItem;
            item->setData(QAK::ActionText{entry.presentation.shortText, std::nullopt}.withoutMnemonic(), SVS::SVSCraft::CP_TitleRole);
            item->setData(entry.presentation.category, SVS::SVSCraft::CP_DetailRole);
            item->setData(UIShell::actionIconProperties(entry.presentation.icon, entry.checked), SVS::SVSCraft::CP_IconRole);
            item->setData(entry.checkable, SVS::SVSCraft::CP_CheckableRole);
            item->setData(entry.checked, SVS::SVSCraft::CP_CheckedRole);
            item->setData(!entry.submenu.isNull(), SVS::SVSCraft::CP_ExpandableRole);
            const auto keywords = Internal::commandPaletteKeywords(entry.presentation, entry.actionId, entry.submenu);
            item->setData(keywords, SVS::SVSCraft::CP_KeywordRole);
            if (initialIndex < 0 && keywords.contains(initialFilterText, Qt::CaseInsensitive))
                initialIndex = model.rowCount();
            model.appendRow(item);
            choices.append(entry);
        }
        const auto title = QAK::ActionText{menu->presentation().shortText, std::nullopt}.withoutMnemonic();
        QuickPick quickPick;
        quickPick.setWindowHandle(this);
        quickPick.setModel(&model);
        quickPick.setPlaceholderText(title);
        quickPick.setFilterText(initialFilterText);
        quickPick.setCurrentIndex(initialIndex);
        const int index = quickPick.exec();
        if (index < 0 || index >= choices.size() || !menuGuard)
            return;
        const auto &entry = choices.at(index);
        if (entry.submenu) {
            const auto filterText = Internal::filterTextForSubmenu(model.index(index, 0), entry.presentation, entry.actionId, quickPick.filterText());
            execMenuQuickPick(entry.submenu, filterText);
        } else if (entry.action) {
            if (auto *actionWindow = window()) {
                auto *source = actionWindow->property("contentItem").value<QObject *>();
                menuGuard->trigger(entry.positionKey, entry.action, QAK::TriggerContext(QAK::TriggerContext::Origin::Application, source));
            }
        }
    }

    QVariant ActionWindowInterfaceBase::execQuickInput(const QString &placeholderText, const QString &promptText, const QString &initialText) {
        QuickInput quickInput;
        quickInput.setWindowHandle(this);
        quickInput.setPlaceholderText(placeholderText);
        quickInput.setPromptText(promptText);
        quickInput.setText(initialText);
        return quickInput.exec();
    }

    QVariant ActionWindowInterfaceBase::execQuickInput(const QString &placeholderText, const QString &promptText, const QString &initialText, const QJSValue &callback) {
        if (!callback.isCallable()) {
            auto engine = qmlEngine(this);
            engine->throwError(QJSValue::TypeError, "callback is not callable");
            return {};
        }
        QuickInput quickInput;
        quickInput.setWindowHandle(this);
        quickInput.setPlaceholderText(placeholderText);
        quickInput.setPromptText(promptText);
        quickInput.setText(initialText);
        auto handleCallbackReturn = [&quickInput](const QJSValue &ret) {
            if (ret.isBool()) {
                quickInput.setAcceptable(ret.toBool());
            } else {
                if (ret.hasProperty("acceptable")) {
                    quickInput.setAcceptable(ret.property("acceptable").toBool());
                }
                if (ret.hasProperty("placeholderText")) {
                    quickInput.setPlaceholderText(ret.property("placeholderText").toString());
                }
                if (ret.hasProperty("promptText")) {
                    quickInput.setPromptText(ret.property("promptText").toString());
                }
                if (ret.hasProperty("status")) {
                    quickInput.setStatus(static_cast<SVS::SVSCraft::ControlType>(ret.property("status").toInt()));
                }
            }
        };
        connect(&quickInput, &QuickInput::textChanged, this, [&] {
            handleCallbackReturn(callback.call({quickInput.text(), false}));
        });
        connect(&quickInput, &QuickInput::attemptingAcceptButFailed, this, [&] {
            handleCallbackReturn(callback.call({quickInput.text(), true}));
        });
        handleCallbackReturn(callback.call({quickInput.text(), false}));
        return quickInput.exec();
    }

    ActionWindowInterfaceBase::ActionWindowInterfaceBase(QObject *parent) : ActionWindowInterfaceBase(*new ActionWindowInterfaceBasePrivate, parent) {
    }

    ActionWindowInterfaceBase::ActionWindowInterfaceBase(ActionWindowInterfaceBasePrivate &d, QObject *parent) : WindowInterface(parent), d_ptr(&d) {
        d.q_ptr = this;
        d.init();
    }

    ActionWindowInterfaceBase::~ActionWindowInterfaceBase() = default;

    void ActionWindowInterfaceBase::nextLoadingState(State nextState) {
        Q_D(ActionWindowInterfaceBase);
        if (nextState == Initialized) {
            d->actionContext->updateElement(QAK::AE_Layouts);
            d->actionContext->endUpdate();
        }
    }

}

#include "moc_ActionWindowInterfaceBase.cpp"
