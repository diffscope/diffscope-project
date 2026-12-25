// SPDX-FileCopyrightText: Team OpenVPI
// SPDX-License-Identifier: Apache-2.0

#include "FileOpenDispatcher.h"
#include "FileOpenDispatcher_p.h"

#include <optional>
#include <utility>

#include <QDir>
#include <QHash>
#include <QLoggingCategory>
#include <QQmlEngine>
#include <QScopedValueRollback>
#include <QThread>

#include <CoreApi/windowinterface.h>
#include <CoreApi/windowsystem.h>

#include <coreplugin/CoreInterface.h>
#include <coreplugin/FileOpenMatch.h>
#include <coreplugin/private/FileOpenPlan_p.h>
#include <coreplugin/private/FileOpenSelectionRequest_p.h>

namespace Core {

    Q_STATIC_LOGGING_CATEGORY(lcFileOpenDispatcher, "diffscope.core.fileopendispatcher")

    namespace {

        QStringList absoluteFilePaths(const QStringList &filePaths) {
            const QDir directory;
            QStringList paths;
            for (const auto &path : filePaths) {
                if (!path.isEmpty()) {
                    paths.append(QDir::cleanPath(directory.absoluteFilePath(path)));
                }
            }
            return paths;
        }

        QSet<qsizetype> checkedIndexes(const QSet<qsizetype> &indexes, qsizetype size) {
            QSet<qsizetype> result;
            for (const auto index : indexes) {
                if (index < 0 || index >= size) {
                    qCWarning(lcFileOpenDispatcher) << "File handler returned an invalid index:" << index;
                    continue;
                }
                result.insert(index);
            }
            return result;
        }

    }

    bool FileOpenRequest::isValid() const {
        if (hadParentWindow && !parentWindow) {
            return false;
        }
        for (const auto &registration : referencedHandlers) {
            if (!registration->active || !registration->handler) {
                return false;
            }
        }
        return true;
    }

    void FileOpenDispatcherPrivate::unregisterRegistration(QSharedPointer<FileOpenHandlerRegistration> registration) {
        if (!registration->active) {
            return;
        }
        registration->active = false;
        QObject::disconnect(registration->destructionConnection);
        handlers.removeOne(registration);
        const auto currentPlans = plans;
        for (const auto &plan : currentPlans) {
            if (plan && !plan->isValid()) {
                plan->invalidate();
            }
        }
        if (activeRequest && !activeRequest->isValid() && activeSelection && activeSelection->isActive()) {
            activeSelection->cancel();
        }
    }

    void FileOpenDispatcherPrivate::collectAndFilter(FileOpenRequest &request) {
        const qsizetype fileCount = request.filePaths.size();
        QList<std::optional<FileOpenMatchRank>> bestRanks(fileCount);
        QList<QSet<qsizetype>> claimed(request.registrations.size());
        QHash<FileOpenHandlerRegistration *, FileOpenMatch> matches;
        for (qsizetype handlerIndex = 0; handlerIndex < request.registrations.size(); ++handlerIndex) {
            const auto &registration = request.registrations.at(handlerIndex);
            if (!registration->active || !registration->handler) {
                continue;
            }
            auto result = registration->handler->match(request.filePaths, request.context);
            if (!registration->active || !registration->handler) {
                continue;
            }
            const auto indexes = checkedIndexes(result.indexes, fileCount);
            if (indexes.isEmpty()) {
                continue;
            }
            claimed[handlerIndex] = indexes;
            matches.insert(registration.data(), result);
            for (const auto index : indexes) {
                auto &bestRank = bestRanks[index];
                if (!bestRank || result.rank < *bestRank) {
                    bestRank = result.rank;
                }
            }
        }

        QList<QList<QSharedPointer<FileOpenHandlerRegistration>>> surviving(fileCount);
        for (qsizetype handlerIndex = 0; handlerIndex < request.registrations.size(); ++handlerIndex) {
            if (claimed.at(handlerIndex).isEmpty()) {
                continue;
            }
            const auto &registration = request.registrations.at(handlerIndex);
            const auto rank = matches.value(registration.data()).rank;
            for (const auto index : claimed.at(handlerIndex)) {
                const auto &bestRank = bestRanks.at(index);
                if (bestRank && rank == *bestRank) {
                    surviving[index].append(registration);
                }
            }
        }

        QList<QSharedPointer<FileOpenHandlerRegistration>> owners(fileCount);
        QList<QSharedPointer<FileOpenHandlerRegistration>> referencedHandlers;
        QSet<FileOpenHandlerRegistration *> referencedSet;
        QList<QList<QSharedPointer<FileOpenHandlerRegistration>>> conflictRegistrations;
        QList<FileOpenConflictGroup> conflictGroups;
        const auto addReferenced = [&](const QSharedPointer<FileOpenHandlerRegistration> &registration) {
            if (!referencedSet.contains(registration.data())) {
                referencedSet.insert(registration.data());
                referencedHandlers.append(registration);
            }
        };
        for (qsizetype fileIndex = 0; fileIndex < fileCount; ++fileIndex) {
            const auto &survivors = surviving.at(fileIndex);
            if (survivors.isEmpty()) {
                continue;
            }
            if (survivors.size() == 1) {
                owners[fileIndex] = survivors.first();
                addReferenced(survivors.first());
                continue;
            }
            for (const auto &registration : survivors) {
                addReferenced(registration);
            }
            qsizetype groupIndex = -1;
            for (qsizetype index = 0; index < conflictRegistrations.size(); ++index) {
                if (conflictRegistrations.at(index) == survivors) {
                    groupIndex = index;
                    break;
                }
            }
            if (groupIndex < 0) {
                groupIndex = conflictGroups.size();
                conflictRegistrations.append(survivors);
                FileOpenConflictGroup group;
                for (const auto &registration : survivors) {
                    const auto metadata = matches.value(registration.data());
                    FileOpenOption option;
                    option.title = metadata.title;
                    option.description = metadata.description;
                    option.icon = metadata.icon;
                    group.options.append(option);
                }
                conflictGroups.append(group);
            }
            conflictGroups[groupIndex].fileIndexes.append(fileIndex);
            conflictGroups[groupIndex].filePaths.append(request.filePaths.at(fileIndex));
        }

        request.surviving = surviving;
        request.owners = owners;
        request.referencedHandlers = referencedHandlers;
        request.conflictRegistrations = conflictRegistrations;
        request.conflictGroups = conflictGroups;
    }

    void FileOpenDispatcherPrivate::beginSelection(const QSharedPointer<FileOpenRequest> &request) {
        Q_Q(FileOpenDispatcher);
        auto data = new FileOpenSelectionRequestPrivate;
        data->context = request->context;
        data->conflictGroups = request->conflictGroups;
        data->accepted = [this, request](const QList<int> &selectedOptionIndexes) {
            if (activeRequest != request) {
                return;
            }
            selectionCompleted = true;
            selectionAccepted = true;
            selectionResult = selectedOptionIndexes;
            if (!processing) {
                scheduleProcessing();
            }
        };
        data->canceled = [this, request] {
            if (activeRequest != request) {
                return;
            }
            selectionCompleted = true;
            selectionAccepted = false;
            selectionResult.clear();
            if (!processing) {
                scheduleProcessing();
            }
        };
        activeSelection = new FileOpenSelectionRequest(*data, q);

        if (auto *parentWindow = request->parentWindow.data()) {
            QObject::connect(parentWindow, &QObject::destroyed, activeSelection.data(), [this, request] {
                if (activeRequest == request && activeSelection && activeSelection->isActive()) {
                    activeSelection->cancel();
                }
            });
        }

        QList<QPointer<IFileOpenSelector>> selectors;
        if (auto *windowInterface = request->context.windowInterface()) {
            if (auto *windowSelector = windowInterface->getFirstObject<IFileOpenSelector>()) {
                selectors.append(windowSelector);
            }
        }
        if (defaultSelector) {
            selectors.append(defaultSelector);
        }
        bool selectionDeferred = false;
        for (const auto &selectorGuard : std::as_const(selectors)) {
            if (selectionCompleted) {
                break;
            }
            auto *selector = selectorGuard.data();
            auto *selection = activeSelection.data();
            if (!selector || !selection) {
                continue;
            }
            const auto destructionConnection = QObject::connect(selector, &QObject::destroyed, selection, [this, request] {
                if (activeRequest == request && activeSelection && activeSelection->isActive()) {
                    activeSelection->cancel();
                }
            });
            const bool taken = selector->select(selection);
            if (selectionCompleted) {
                break;
            }
            if (taken) {
                selectionDeferred = true;
                break;
            }
            QObject::disconnect(destructionConnection);
        }

        if (!selectionCompleted && !selectionDeferred && activeSelection && activeSelection->isActive()) {
            qCWarning(lcFileOpenDispatcher) << "No file open selector handled the request; choosing the first option for every conflict group.";
            QList<int> defaults;
            defaults.reserve(request->conflictGroups.size());
            for (qsizetype index = 0; index < request->conflictGroups.size(); ++index) {
                defaults.append(0);
            }
            activeSelection->accept(defaults);
        }
    }

    void FileOpenDispatcherPrivate::applySelection(FileOpenRequest &request, const QList<int> &selectedOptionIndexes) {
        for (qsizetype groupIndex = 0; groupIndex < request.conflictGroups.size(); ++groupIndex) {
            const auto optionIndex = selectedOptionIndexes.at(groupIndex);
            const auto &registration = request.conflictRegistrations.at(groupIndex).at(optionIndex);
            const auto &group = request.conflictGroups.at(groupIndex);
            for (const auto fileIndex : group.fileIndexes) {
                request.owners[fileIndex] = registration;
            }
        }
        QList<QSharedPointer<FileOpenHandlerRegistration>> chosenHandlers;
        QSet<FileOpenHandlerRegistration *> chosenSet;
        for (const auto &owner : std::as_const(request.owners)) {
            if (owner && !chosenSet.contains(owner.data())) {
                chosenSet.insert(owner.data());
                chosenHandlers.append(owner);
            }
        }
        request.referencedHandlers = chosenHandlers;
    }

    void FileOpenDispatcherPrivate::execute(const QSharedPointer<FileOpenRequest> &request) {
        if (!request->isValid()) {
            return;
        }
        for (const auto &registration : std::as_const(request->registrations)) {
            if (!registration->active || !registration->handler) {
                continue;
            }
            QStringList batch;
            for (qsizetype fileIndex = 0; fileIndex < request->filePaths.size(); ++fileIndex) {
                if (request->owners.at(fileIndex) == registration) {
                    batch.append(request->filePaths.at(fileIndex));
                }
            }
            if (batch.isEmpty()) {
                continue;
            }
            registration->handler->open(batch, request->context);
        }
    }

    void FileOpenDispatcherPrivate::scheduleProcessing() {
        Q_Q(FileOpenDispatcher);
        if (continuationScheduled) {
            return;
        }
        continuationScheduled = true;
        QMetaObject::invokeMethod(q, [this] {
            continuationScheduled = false;
            processRequests();
        }, Qt::QueuedConnection);
    }

    void FileOpenDispatcherPrivate::processRequests() {
        if (!ready || processing || continuationScheduled) {
            return;
        }
        if (activeSelection && !selectionCompleted) {
            return;
        }
        QScopedValueRollback guard(processing, true);
        while (ready) {
            if (activeRequest) {
                if (!selectionCompleted) {
                    break;
                }
                auto request = activeRequest;
                activeRequest.clear();
                selectionCompleted = false;
                if (activeSelection) {
                    const auto selection = activeSelection;
                    activeSelection.clear();
                    selection->deleteLater();
                }
                if (!request->isValid() || !selectionAccepted) {
                    selectionAccepted = false;
                    selectionResult.clear();
                    continue;
                }
                selectionAccepted = false;
                applySelection(*request, selectionResult);
                selectionResult.clear();
                if (!request->isValid()) {
                    continue;
                }
                execute(request);
                continue;
            }

            QSharedPointer<FileOpenRequest> request;
            while (!pendingRequests.isEmpty()) {
                auto candidate = pendingRequests.dequeue();
                if (!candidate->isValid()) {
                    continue;
                }
                if (!candidate->planned) {
                    candidate->registrations = handlers;
                    collectAndFilter(*candidate);
                    if (!candidate->isValid()) {
                        continue;
                    }
                }
                request = candidate;
                break;
            }
            if (!request) {
                break;
            }
            if (request->conflictGroups.isEmpty()) {
                execute(request);
                continue;
            }

            activeRequest = request;
            selectionCompleted = false;
            selectionAccepted = false;
            selectionResult.clear();
            beginSelection(request);
        }
    }

    bool FileOpenDispatcherPrivate::submit(const QSharedPointer<FileOpenRequest> &request) {
        Q_Q(FileOpenDispatcher);
        if (!request->isValid()) {
            return false;
        }
        pendingRequests.enqueue(request);
        QMetaObject::invokeMethod(q, [this] { processRequests(); }, Qt::QueuedConnection);
        return true;
    }

    FileOpenDispatcher::FileOpenDispatcher(QObject *parent) : QObject(parent), d_ptr(new FileOpenDispatcherPrivate) {
        Q_D(FileOpenDispatcher);
        d->q_ptr = this;
    }

    FileOpenDispatcher::~FileOpenDispatcher() = default;

    bool FileOpenDispatcher::registerHandler(IFileOpenHandler *handler) {
        Q_D(FileOpenDispatcher);
        Q_ASSERT(QThread::currentThread() == thread());
        if (!handler || handler->thread() != thread()) {
            return false;
        }
        for (const auto &registration : std::as_const(d->handlers)) {
            if (registration->handler == handler) {
                return false;
            }
        }
        auto registration = QSharedPointer<FileOpenHandlerRegistration>::create();
        registration->handler = handler;
        registration->destructionConnection = connect(handler, &QObject::destroyed, this, [this, registration] {
            Q_D(FileOpenDispatcher);
            d->unregisterRegistration(registration);
        });
        d->handlers.append(registration);
        return true;
    }

    bool FileOpenDispatcher::unregisterHandler(IFileOpenHandler *handler) {
        Q_D(FileOpenDispatcher);
        Q_ASSERT(QThread::currentThread() == thread());
        if (!handler) {
            return false;
        }
        for (const auto &registration : std::as_const(d->handlers)) {
            if (registration->handler == handler) {
                d->unregisterRegistration(registration);
                return true;
            }
        }
        return false;
    }

    void FileOpenDispatcher::setDefaultSelector(IFileOpenSelector *selector) {
        Q_D(FileOpenDispatcher);
        Q_ASSERT(QThread::currentThread() == thread());
        if (d->defaultSelector == selector) {
            return;
        }
        if (d->defaultSelectorDestroyedConnection) {
            QObject::disconnect(d->defaultSelectorDestroyedConnection);
        }
        d->defaultSelector = selector;
        if (selector) {
            d->defaultSelectorDestroyedConnection = connect(selector, &QObject::destroyed, this, [this] {
                Q_D(FileOpenDispatcher);
                d->defaultSelector.clear();
                d->defaultSelectorDestroyedConnection = {};
            });
        }
    }

    IFileOpenSelector *FileOpenDispatcher::defaultSelector() const {
        Q_D(const FileOpenDispatcher);
        return d->defaultSelector.data();
    }

    void FileOpenDispatcher::openFiles(const QStringList &filePaths, QWindow *parentWindow) {
        Q_D(FileOpenDispatcher);
        Q_ASSERT(QThread::currentThread() == thread());
        auto request = QSharedPointer<FileOpenRequest>::create();
        request->filePaths = absoluteFilePaths(filePaths);
        if (request->filePaths.isEmpty()) {
            return;
        }
        request->parentWindow = parentWindow;
        request->hadParentWindow = parentWindow != nullptr;
        auto *windowInterface = parentWindow ? CoreInterface::windowSystem()->findWindow(parentWindow) : nullptr;
        request->context = FileOpenContext(FileOpenOrigin::External, parentWindow, windowInterface);
        d->pendingRequests.enqueue(request);
        d->processRequests();
    }

    FileOpenPlan *FileOpenDispatcher::prepareDrop(const QList<QUrl> &urls, QWindow *parentWindow) {
        Q_D(FileOpenDispatcher);
        Q_ASSERT(QThread::currentThread() == thread());
        auto request = QSharedPointer<FileOpenRequest>::create();
        QStringList paths;
        for (const auto &url : urls) {
            if (url.isValid() && url.isLocalFile()) {
                paths.append(url.toLocalFile());
            }
        }
        request->filePaths = absoluteFilePaths(paths);
        request->parentWindow = parentWindow;
        request->hadParentWindow = parentWindow != nullptr;
        auto *windowInterface = parentWindow ? CoreInterface::windowSystem()->findWindow(parentWindow) : nullptr;
        request->context = FileOpenContext(FileOpenOrigin::Drop, parentWindow, windowInterface);
        request->planned = true;
        request->registrations = d->handlers;
        bool accepted = false;
        if (d->ready) {
            d->collectAndFilter(*request);
            for (qsizetype index = 0; index < request->filePaths.size(); ++index) {
                if (!request->surviving.at(index).isEmpty()) {
                    accepted = true;
                    break;
                }
            }
        }
        auto planData = new FileOpenPlanPrivate;
        planData->dispatcher = this;
        planData->request = request;
        planData->acceptsDrop = accepted;
        auto plan = new FileOpenPlan(*planData, this);
        QQmlEngine::setObjectOwnership(plan, QQmlEngine::CppOwnership);
        if (parentWindow) {
            connect(parentWindow, &QObject::destroyed, plan, &FileOpenPlan::invalidate);
        }
        d->plans.append(plan);
        connect(plan, &QObject::destroyed, this, [this] {
            Q_D(FileOpenDispatcher);
            d->plans.removeIf([](const auto &item) { return item.isNull(); });
        });
        return plan;
    }

    void FileOpenDispatcher::setReady(bool ready) {
        Q_D(FileOpenDispatcher);
        d->ready = ready;
        d->processRequests();
    }

}

#include "moc_FileOpenDispatcher.cpp"
