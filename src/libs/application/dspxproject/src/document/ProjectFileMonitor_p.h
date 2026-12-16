// SPDX-FileCopyrightText: Team OpenVPI
// SPDX-License-Identifier: LGPL-3.0-or-later

#ifndef DIFFSCOPE_DSPXPROJECT_PROJECTFILEMONITOR_P_H
#define DIFFSCOPE_DSPXPROJECT_PROJECTFILEMONITOR_P_H

#include <functional>

#include <QByteArray>
#include <QFutureWatcher>
#include <QObject>
#include <QString>
#include <QTimer>

namespace DspxProject {

    struct ProjectFileRevision {
        enum Status { Unreadable, Missing, Readable };
        Status status = Unreadable;
        QByteArray digest;
        bool operator==(const ProjectFileRevision &) const = default;
    };

    class ProjectFileMonitor : public QObject {
    public:
        ProjectFileMonitor(std::function<void()> modifiedChanged, std::function<void()> missingChanged);

        static QByteArray digest(const QByteArray &data);
        static ProjectFileRevision readRevision(const QString &path);
        static ProjectFileRevision checkRevision(const QString &path);

        void setBaseline(const QString &path, const QByteArray &digest);
        void scheduleScan();
        void recordRevision(const ProjectFileRevision &revision);
        bool isModified() const { return m_state != State::Unchanged; }
        bool isMissing() const { return m_state == State::Missing; }
        bool differsFromBaseline(const ProjectFileRevision &revision) const;

    private:
        enum class State { Unchanged, Modified, Missing };

        void scan();
        void observe(const ProjectFileRevision &revision);
        void setState(State state);

        QFutureWatcher<ProjectFileRevision> m_scan;
        QTimer m_delay;
        std::function<void()> m_modifiedChanged;
        std::function<void()> m_missingChanged;
        QString m_path;
        QByteArray m_baseline;
        quint64 m_generation = 0;
        quint64 m_scanGeneration = 0;
        bool m_scanning = false;
        State m_state = State::Unchanged;
    };

}

#endif // DIFFSCOPE_DSPXPROJECT_PROJECTFILEMONITOR_P_H
