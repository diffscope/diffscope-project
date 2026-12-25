// SPDX-FileCopyrightText: Team OpenVPI
// SPDX-License-Identifier: LGPL-3.0-or-later

#include "PackageFileOpenHandler.h"

#include <QList>
#include <QUrl>

#include <synth/internal/PackageManagerController.h>

namespace Synth::Internal {

    PackageFileOpenHandler::PackageFileOpenHandler(PackageManagerController *packageManager, QObject *parent)
        : Core::IFileOpenHandler(parent), m_packageManager(packageManager) {
    }

    PackageFileOpenHandler::~PackageFileOpenHandler() = default;

    Core::FileOpenMatch PackageFileOpenHandler::match(const QStringList &filePaths, const Core::FileOpenContext &) const {
        Core::FileOpenMatch result;
        for (qsizetype index = 0; index < filePaths.size(); ++index) {
            if (filePaths.at(index).endsWith(QStringLiteral(".dspk"), Qt::CaseInsensitive)) {
                result.indexes.insert(index);
            }
        }
        if (!result.indexes.isEmpty()) {
            result.title = tr("Install Packages");
            result.description = tr("Install the selected packages");
            result.rank = Core::FileOpenMatchRank::Primary;
        }
        return result;
    }

    void PackageFileOpenHandler::open(const QStringList &filePaths, const Core::FileOpenContext &context) {
        QList<QUrl> files;
        for (const auto &path : filePaths) {
            if (path.endsWith(QStringLiteral(".dspk"), Qt::CaseInsensitive)) {
                files.append(QUrl::fromLocalFile(path));
            }
        }
        if (!files.isEmpty()) {
            m_packageManager->installPackages(files, context.parentWindow());
        }
    }

}

#include "moc_PackageFileOpenHandler.cpp"
