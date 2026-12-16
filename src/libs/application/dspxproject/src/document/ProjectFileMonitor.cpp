// SPDX-FileCopyrightText: Team OpenVPI
// SPDX-License-Identifier: LGPL-3.0-or-later

#include <array>
#include <memory>
#include <utility>

#include <QDateTime>
#include <QEventLoop>
#include <QFile>
#include <QFileInfo>
#include <QtConcurrentRun>

#include <xxhash.h>

#include <dspxproject/private/ProjectFileMonitor_p.h>

namespace DspxProject {

    static QByteArray canonicalDigest(XXH128_hash_t hash) {
        XXH128_canonical_t canonical;
        XXH128_canonicalFromHash(&canonical, hash);
        return QByteArray(reinterpret_cast<const char *>(canonical.digest), sizeof(canonical.digest));
    }

    QByteArray ProjectFileMonitor::digest(const QByteArray &data) {
        return canonicalDigest(XXH3_128bits(data.constData(), static_cast<std::size_t>(data.size())));
    }

    ProjectFileRevision ProjectFileMonitor::readRevision(const QString &path) {
        const QFileInfo initial(path);
        if (!initial.isFile())
            return {initial.exists() || initial.isSymLink() ? ProjectFileRevision::Unreadable : ProjectFileRevision::Missing};
        const auto sizeOnOpen = initial.size();
        const auto modifiedOnOpen = initial.lastModified();
        QFile file(path);
        if (!file.open(QIODevice::ReadOnly))
            return {};

        std::unique_ptr<XXH3_state_t, decltype(&XXH3_freeState)> hash(XXH3_createState(), XXH3_freeState);
        if (!hash || XXH3_128bits_reset(hash.get()) != XXH_OK)
            return {};
        std::array<char, 256 * 1024> buffer;
        for (;;) {
            const auto size = file.read(buffer.data(), buffer.size());
            if (size < 0)
                return {};
            if (size == 0) {
                const QFileInfo current(path);
                if (!current.isFile() || file.pos() != sizeOnOpen || current.size() != sizeOnOpen || current.lastModified() != modifiedOnOpen)
                    return {};
                return {ProjectFileRevision::Readable, canonicalDigest(XXH3_128bits_digest(hash.get()))};
            }
            if (XXH3_128bits_update(hash.get(), buffer.data(), static_cast<std::size_t>(size)) != XXH_OK)
                return {};
        }
    }

    ProjectFileRevision ProjectFileMonitor::checkRevision(const QString &path) {
        QEventLoop loop;
        QFutureWatcher<ProjectFileRevision> watcher;
        QObject::connect(&watcher, &QFutureWatcher<ProjectFileRevision>::finished, &loop, &QEventLoop::quit);
        watcher.setFuture(QtConcurrent::run(&ProjectFileMonitor::readRevision, path));
        if (!watcher.isFinished())
            loop.exec();
        return watcher.result();
    }

    ProjectFileMonitor::ProjectFileMonitor(std::function<void()> modifiedChanged, std::function<void()> missingChanged)
        : m_modifiedChanged(std::move(modifiedChanged)), m_missingChanged(std::move(missingChanged)) {
        m_delay.setSingleShot(true);
        m_delay.setInterval(150);
        connect(&m_delay, &QTimer::timeout, this, &ProjectFileMonitor::scan);
        connect(&m_scan, &QFutureWatcher<ProjectFileRevision>::finished, this, [this] {
            m_scanning = false;
            if (m_scanGeneration == m_generation)
                observe(m_scan.result());
            else if (!m_path.isEmpty() && !m_delay.isActive())
                m_delay.start();
        });
    }

    void ProjectFileMonitor::setBaseline(const QString &path, const QByteArray &digest) {
        m_path = path;
        m_baseline = digest;
        m_delay.stop();
        scheduleScan();
        setState(State::Unchanged);
    }

    bool ProjectFileMonitor::differsFromBaseline(const ProjectFileRevision &revision) const {
        return revision.status != ProjectFileRevision::Readable || revision.digest != m_baseline;
    }

    void ProjectFileMonitor::recordRevision(const ProjectFileRevision &revision) {
        ++m_generation;
        observe(revision);
    }

    void ProjectFileMonitor::observe(const ProjectFileRevision &revision) {
        if (m_path.isEmpty() || !differsFromBaseline(revision)) {
            setState(State::Unchanged);
            return;
        }
        setState(revision.status == ProjectFileRevision::Missing ? State::Missing : State::Modified);
    }

    void ProjectFileMonitor::scheduleScan() {
        ++m_generation;
        if (!m_path.isEmpty())
            m_delay.start();
    }

    void ProjectFileMonitor::scan() {
        if (m_scanning || m_path.isEmpty())
            return;
        m_scanning = true;
        m_scanGeneration = m_generation;
        m_scan.setFuture(QtConcurrent::run(&ProjectFileMonitor::readRevision, m_path));
    }

    void ProjectFileMonitor::setState(State state) {
        const bool wasModified = isModified();
        const bool wasMissing = isMissing();
        m_state = state;
        if (wasMissing != isMissing())
            m_missingChanged();
        if (wasModified != isModified())
            m_modifiedChanged();
    }

}
