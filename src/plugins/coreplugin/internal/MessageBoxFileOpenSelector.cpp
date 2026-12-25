// SPDX-FileCopyrightText: Team OpenVPI
// SPDX-License-Identifier: Apache-2.0

#include "MessageBoxFileOpenSelector.h"

#include <memory>

#include <QFileInfo>
#include <QQmlComponent>
#include <QQmlEngine>
#include <QQuickWindow>
#include <QSplashScreen>
#include <QVariant>
#include <QWindow>

#include <CoreApi/runtimeinterface.h>

#include <SVSCraftCore/SVSCraftNamespace.h>
#include <SVSCraftQuick/MessageBox.h>

#include <coreplugin/FileOpenConflictGroup.h>
#include <coreplugin/FileOpenSelectionRequest.h>

namespace Core::Internal {

    MessageBoxFileOpenSelector::MessageBoxFileOpenSelector(QObject *parent) : IFileOpenSelector(parent) {
    }

    MessageBoxFileOpenSelector::~MessageBoxFileOpenSelector() = default;

    bool MessageBoxFileOpenSelector::select(FileOpenSelectionRequest *request) {
        if (!request || request->conflictGroups().isEmpty()) {
            return false;
        }
        if (auto *splash = RuntimeInterface::splash(); splash && splash->isVisible()) {
            splash->close();
        }

        const auto groups = request->conflictGroups();
        const auto context = request->context();
        QList<int> selectedOptionIndexes;
        selectedOptionIndexes.reserve(groups.size());
        for (const auto &group : groups) {
            if (!request->isActive()) {
                return true;
            }
            QVariantList items;
            items.reserve(group.options.size());
            for (const auto &option : group.options) {
                QVariantMap item;
                item.insert(QStringLiteral("title"), option.title);
                item.insert(QStringLiteral("description"), option.description);
                items.append(item);
            }

            QQmlComponent component(RuntimeInterface::qmlEngine(), "DiffScope.Core", "FileOpenChoiceDialog");
            if (component.isError()) {
                qFatal() << component.errorString();
            }
            QVariantMap properties{
                {QStringLiteral("optionItems"), items},
                {QStringLiteral("fileSummary"), fileSummary(group.filePaths)},
            };
            auto *parentWindow = context.parentWindow();
            if (parentWindow) {
                properties.insert(QStringLiteral("transientParent"), QVariant::fromValue(parentWindow));
            }
            std::unique_ptr<QObject> object(component.createWithInitialProperties(properties));
            if (!object) {
                qFatal() << component.errorString();
            }
            auto *dialog = qobject_cast<QQuickWindow *>(object.get());
            if (!dialog) {
                qFatal("FileOpenChoiceDialog in DiffScope.Core is not QQuickWindow");
            }
            if (parentWindow) {
                QObject::connect(parentWindow, &QObject::destroyed, dialog, &QWindow::close);
            }
            const auto canceledConnection = QObject::connect(request, &FileOpenSelectionRequest::canceled, dialog, [dialog] {
                dialog->close();
            });
            const auto button = SVS::MessageBox::customExec(dialog).toInt();
            QObject::disconnect(canceledConnection);
            if (!request->isActive()) {
                return true;
            }
            if (button != SVS::SVSCraft::Ok) {
                request->cancel();
                return true;
            }
            const auto selectedIndex = dialog->property("selectedIndex").toInt();
            if (selectedIndex < 0 || selectedIndex >= group.options.size()) {
                request->cancel();
                return true;
            }
            selectedOptionIndexes.append(selectedIndex);
        }
        if (request->isActive()) {
            request->accept(selectedOptionIndexes);
        }
        return true;
    }

    QString MessageBoxFileOpenSelector::fileSummary(const QStringList &filePaths) const {
        constexpr qsizetype maxShown = 5;
        QStringList names;
        for (qsizetype index = 0; index < qMin(filePaths.size(), maxShown); ++index) {
            names.append(QFileInfo(filePaths.at(index)).fileName());
        }
        if (filePaths.size() > maxShown) {
            names.append(tr("%Ln more file(s)", nullptr, static_cast<int>(filePaths.size() - maxShown)));
        }
        return names.join(QLatin1Char('\n'));
    }

}

#include "moc_MessageBoxFileOpenSelector.cpp"
