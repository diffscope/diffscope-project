// SPDX-FileCopyrightText: Team OpenVPI
// SPDX-License-Identifier: Apache-2.0

#include "FileOpenSelectionRequest.h"
#include "FileOpenSelectionRequest_p.h"

#include <utility>

#include <QLoggingCategory>

namespace Core {

    Q_STATIC_LOGGING_CATEGORY(lcFileOpenSelectionRequest, "diffscope.core.fileopenselectionrequest")

    FileOpenSelectionRequest::FileOpenSelectionRequest(FileOpenSelectionRequestPrivate &d, QObject *parent)
        : QObject(parent), d_ptr(&d) {
        d.q_ptr = this;
    }

    FileOpenSelectionRequest::~FileOpenSelectionRequest() = default;

    FileOpenContext FileOpenSelectionRequest::context() const {
        Q_D(const FileOpenSelectionRequest);
        return d->context;
    }

    QList<FileOpenConflictGroup> FileOpenSelectionRequest::conflictGroups() const {
        Q_D(const FileOpenSelectionRequest);
        return d->conflictGroups;
    }

    bool FileOpenSelectionRequest::isActive() const {
        Q_D(const FileOpenSelectionRequest);
        return d->active;
    }

    void FileOpenSelectionRequest::accept(const QList<int> &selectedOptionIndexes) {
        Q_D(FileOpenSelectionRequest);
        if (!d->active) {
            return;
        }
        if (selectedOptionIndexes.size() != d->conflictGroups.size()) {
            qCWarning(lcFileOpenSelectionRequest)
                << "File open selection count mismatch:" << selectedOptionIndexes.size()
                << "expected:" << d->conflictGroups.size();
            cancel();
            return;
        }
        for (qsizetype index = 0; index < selectedOptionIndexes.size(); ++index) {
            const auto selected = selectedOptionIndexes.at(index);
            if (selected < 0 || selected >= d->conflictGroups.at(index).options.size()) {
                qCWarning(lcFileOpenSelectionRequest)
                    << "File open selection index out of range:" << selected
                    << "at group:" << index;
                cancel();
                return;
            }
        }
        d->active = false;
        auto acceptedCallback = std::move(d->accepted);
        d->accepted = nullptr;
        d->canceled = nullptr;
        Q_EMIT activeChanged();
        if (acceptedCallback) {
            acceptedCallback(selectedOptionIndexes);
        }
    }

    void FileOpenSelectionRequest::cancel() {
        Q_D(FileOpenSelectionRequest);
        if (!d->active) {
            return;
        }
        d->active = false;
        auto canceledCallback = std::move(d->canceled);
        d->accepted = nullptr;
        d->canceled = nullptr;
        Q_EMIT activeChanged();
        Q_EMIT canceled();
        if (canceledCallback) {
            canceledCallback();
        }
    }

}

#include "moc_FileOpenSelectionRequest.cpp"
