// SPDX-FileCopyrightText: Team OpenVPI
// SPDX-License-Identifier: Apache-2.0

#include "QuickPickFileOpenSelector.h"

#include <QFileInfo>
#include <QStandardItemModel>
#include <QWindow>

#include <SVSCraftCore/SVSCraftNamespace.h>

#include <coreplugin/FileOpenConflictGroup.h>
#include <coreplugin/FileOpenOption.h>

namespace Core::Internal {

    QuickPickFileOpenSelector::QuickPickFileOpenSelector(WindowInterface *windowHandle, QObject *parent)
        : IFileOpenSelector(parent), m_windowHandle(windowHandle) {
    }

    QuickPickFileOpenSelector::~QuickPickFileOpenSelector() = default;

    bool QuickPickFileOpenSelector::select(FileOpenSelectionRequest *request) {
        if (!request || !m_windowHandle || m_request || request->conflictGroups().isEmpty()) {
            return false;
        }
        m_request = request;
        m_selectedOptionIndexes.clear();
        m_groupIndex = 0;
        m_canceledConnection = connect(request, &FileOpenSelectionRequest::canceled, this, [this, request] {
            if (m_request == request) {
                cancelActiveSelection();
            }
        });
        m_destroyedConnection = connect(request, &QObject::destroyed, this, [this, request] {
            if (m_request.isNull() || m_request.data() == request) {
                releaseQuickPick(true);
                clearSelection();
            }
        });
        showCurrentGroup();
        return true;
    }

    void QuickPickFileOpenSelector::showCurrentGroup() {
        if (!m_request || !m_windowHandle) {
            cancelActiveSelection();
            return;
        }
        const auto groups = m_request->conflictGroups();
        if (m_groupIndex < 0 || m_groupIndex >= groups.size()) {
            cancelActiveSelection();
            return;
        }
        const auto &group = groups.at(m_groupIndex);
        auto *quickPick = new QuickPick(this);
        m_quickPick = quickPick;
        auto *model = new QStandardItemModel(quickPick);
        for (const auto &option : group.options) {
            auto *item = new QStandardItem;
            item->setData(option.title, SVS::SVSCraft::CP_TitleRole);
            item->setData(option.description, SVS::SVSCraft::CP_DescriptionRole);
            if (!option.icon.isNull()) {
                item->setData(option.icon, SVS::SVSCraft::CP_IconRole);
            }
            model->appendRow(item);
        }

        QString target;
        if (group.filePaths.size() == 1) {
            target = QFileInfo(group.filePaths.first()).fileName();
        } else {
            const auto otherCount = static_cast<int>(group.filePaths.size() - 1);
            target = tr("%1 and %Ln other file(s)", nullptr, otherCount).arg(QFileInfo(group.filePaths.first()).fileName());
        }
        quickPick->setWindowHandle(m_windowHandle.data());
        quickPick->setModel(model);
        quickPick->setPlaceholderText(tr("Choose how to open %1").arg(target));
        quickPick->setCurrentIndex(0);
        connect(quickPick, &QuickPick::finished, this, [this, quickPick](int result) {
            if (m_quickPick == quickPick) {
                handleFinished(result);
            }
        });
        quickPick->show();
    }

    void QuickPickFileOpenSelector::handleFinished(int result) {
        if (!m_request) {
            releaseQuickPick(false);
            return;
        }
        const auto groups = m_request->conflictGroups();
        if (result < 0 || m_groupIndex < 0 || m_groupIndex >= groups.size() || result >= groups.at(m_groupIndex).options.size()) {
            cancelActiveSelection();
            return;
        }
        m_selectedOptionIndexes.append(result);
        ++m_groupIndex;
        releaseQuickPick(false);
        if (m_groupIndex >= groups.size()) {
            acceptActiveSelection();
            return;
        }
        showCurrentGroup();
    }

    void QuickPickFileOpenSelector::cancelActiveSelection() {
        auto request = m_request;
        releaseQuickPick(true);
        clearSelection();
        if (request && request->isActive()) {
            request->cancel();
        }
    }

    void QuickPickFileOpenSelector::acceptActiveSelection() {
        auto request = m_request;
        const auto selectedOptionIndexes = m_selectedOptionIndexes;
        releaseQuickPick(false);
        clearSelection();
        if (request && request->isActive()) {
            request->accept(selectedOptionIndexes);
        }
    }

    void QuickPickFileOpenSelector::clearSelection() {
        if (m_canceledConnection) {
            QObject::disconnect(m_canceledConnection);
        }
        if (m_destroyedConnection) {
            QObject::disconnect(m_destroyedConnection);
        }
        m_canceledConnection = {};
        m_destroyedConnection = {};
        m_request.clear();
        m_selectedOptionIndexes.clear();
        m_groupIndex = 0;
    }

    void QuickPickFileOpenSelector::releaseQuickPick(bool reject) {
        auto *quickPick = m_quickPick.data();
        m_quickPick.clear();
        if (!quickPick) {
            return;
        }
        QObject::disconnect(quickPick, nullptr, this, nullptr);
        if (reject) {
            quickPick->reject();
        }
        quickPick->deleteLater();
    }

}

#include "moc_QuickPickFileOpenSelector.cpp"
