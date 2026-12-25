// SPDX-FileCopyrightText: Team OpenVPI
// SPDX-License-Identifier: Apache-2.0

#include "ImportFileOpenHandlers.h"

#include <QDir>
#include <QFileInfo>
#include <QWindow>

#include <CoreApi/windowinterface.h>

#include <coreplugin/ProjectWindowInterface.h>

#include <importexportmanager/internal/FileImportFlow.h>

namespace ImportExportManager::Internal {

    namespace {

        Core::FileOpenMatch matchImportConverter(const FileConverter *converter, const QStringList &filePaths, const Core::FileOpenContext &context, const QString &title) {
            Core::FileOpenMatch result;
            if (context.origin() != Core::FileOpenOrigin::Drop || !converter) {
                return result;
            }
            const auto filters = converter->heuristicFilters();
            if (filters.isEmpty()) {
                return result;
            }
            for (qsizetype index = 0; index < filePaths.size(); ++index) {
                if (QDir::match(filters, QFileInfo(filePaths.at(index)).fileName())) {
                    result.indexes.insert(index);
                }
            }
            if (result.indexes.isEmpty()) {
                return result;
            }
            result.title = title;
            result.description = converter->description();
            result.rank = converter->heuristicPriority() == FileConverter::Low
                              ? Core::FileOpenMatchRank::Fallback
                              : Core::FileOpenMatchRank::Standard;
            return result;
        }

    }

    ImportProjectFileOpenHandler::ImportProjectFileOpenHandler(FileConverter *converter, QObject *parent)
        : Core::IFileOpenHandler(parent), m_converter(converter) {
    }

    ImportProjectFileOpenHandler::~ImportProjectFileOpenHandler() = default;

    Core::FileOpenMatch ImportProjectFileOpenHandler::match(const QStringList &filePaths, const Core::FileOpenContext &context) const {
        auto *converter = m_converter.data();
        const auto title = converter ? tr("%1 (import as new project)").arg(converter->name()) : QString();
        return matchImportConverter(converter, filePaths, context, title);
    }

    void ImportProjectFileOpenHandler::open(const QStringList &filePaths, const Core::FileOpenContext &context) {
        if (!m_converter || !m_converter->runPreExecCheck()) {
            return;
        }
        const QPointer<QWindow> parentWindow(context.parentWindow());
        const QPointer<Core::WindowInterface> targetWindow(filePaths.size() == 1 ? context.windowInterface() : nullptr);
        for (const auto &path : filePaths) {
            if (!m_converter) {
                break;
            }
            FileImportFlow::importAsNewProject(m_converter.data(), path, parentWindow.data(), targetWindow.data());
        }
    }

    ImportTracksFileOpenHandler::ImportTracksFileOpenHandler(FileConverter *converter, QObject *parent)
        : Core::IFileOpenHandler(parent), m_converter(converter) {
    }

    ImportTracksFileOpenHandler::~ImportTracksFileOpenHandler() = default;

    Core::FileOpenMatch ImportTracksFileOpenHandler::match(const QStringList &filePaths, const Core::FileOpenContext &context) const {
        if (!qobject_cast<Core::ProjectWindowInterface *>(context.windowInterface())) {
            return {};
        }
        auto *converter = m_converter.data();
        const auto title = converter ? tr("%1 (import tracks into current project)").arg(converter->name()) : QString();
        return matchImportConverter(converter, filePaths, context, title);
    }

    void ImportTracksFileOpenHandler::open(const QStringList &filePaths, const Core::FileOpenContext &context) {
        auto *projectWindow = qobject_cast<Core::ProjectWindowInterface *>(context.windowInterface());
        const QPointer<Core::ProjectWindowInterface> projectGuard(projectWindow);
        if (!projectGuard || !m_converter || !m_converter->runPreExecCheck()) {
            return;
        }
        for (const auto &path : filePaths) {
            if (!projectGuard || !m_converter) {
                break;
            }
            FileImportFlow::importTracks(m_converter.data(), path, projectGuard.data());
        }
    }

}

#include "moc_ImportFileOpenHandlers.cpp"
