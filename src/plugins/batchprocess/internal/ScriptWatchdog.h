// SPDX-FileCopyrightText: Team OpenVPI
// SPDX-License-Identifier: LGPL-3.0-or-later

#ifndef DIFFSCOPE_BATCHPROCESS_SCRIPTWATCHDOG_H
#define DIFFSCOPE_BATCHPROCESS_SCRIPTWATCHDOG_H

#include <chrono>
#include <mutex>

#include <QProcessEnvironment>
#include <QString>
#include <QThread>

class QJSEngine;

namespace BatchProcess::Internal {

    class ScriptWatchdogWorker;

    class ScriptWatchdog {
    public:
        ScriptWatchdog();
        ~ScriptWatchdog();

        ScriptWatchdog(const ScriptWatchdog &) = delete;
        ScriptWatchdog &operator=(const ScriptWatchdog &) = delete;

        void beginExecution(QJSEngine *engine, int timeoutMilliseconds);
        bool endExecution(QJSEngine *engine);
        void interruptCurrentExecution();
        void pause();
        void resume();

    private:
        friend class ScriptWatchdogWorker;

        using Clock = std::chrono::steady_clock;

        void scheduleSync();

        std::mutex m_mutex;
        bool m_active{};
        QJSEngine *m_engine{};
        quint64 m_generation{};
        std::chrono::milliseconds m_timeout{};
        int m_pauseCount{};
        bool m_runningTimer{};
        Clock::time_point m_segmentStart{};
        std::chrono::nanoseconds m_elapsed{};
        bool m_prompting{};
        bool m_interruptedByWatchdog{};
        QString m_programPath;
        QString m_workingDirectory;
        QProcessEnvironment m_environment;

        QThread m_thread;
        ScriptWatchdogWorker *m_worker{};
    };

}

#endif // DIFFSCOPE_BATCHPROCESS_SCRIPTWATCHDOG_H
