// SPDX-FileCopyrightText: Team OpenVPI
// SPDX-License-Identifier: LGPL-3.0-or-later

#include "ScriptWatchdog.h"

#include <algorithm>
#include <utility>

#include <QCoreApplication>
#include <QDir>
#include <QJSEngine>
#include <QList>
#include <QLoggingCategory>
#include <QMetaObject>
#include <QObject>
#include <QProcess>
#include <QTimer>

namespace BatchProcess::Internal {

    Q_STATIC_LOGGING_CATEGORY(lcScriptWatchdog, "diffscope.batchprocess.watchdog")

    namespace {

        constexpr auto WatchdogDialogArgument = "--show-script-watchdog-dialog";
        constexpr int ProcessKillFallbackMilliseconds = 300;
        constexpr int ShutdownWaitMilliseconds = 1000;

    }

    class ScriptWatchdogWorker : public QObject {
        Q_OBJECT
    public:
        explicit ScriptWatchdogWorker(ScriptWatchdog *watchdog) : m_watchdog(watchdog) {
            m_timer = new QTimer(this);
            m_timer->setSingleShot(true);
            connect(m_timer, &QTimer::timeout, this, &ScriptWatchdogWorker::syncState);
        }

        void syncState() {
            bool cancelStaleProcess = false;
            bool startPrompt = false;
            int remainingMilliseconds = -1;
            quint64 promptGeneration = 0;
            QString programPath;
            QString workingDirectory;
            QProcessEnvironment environment;

            {
                std::lock_guard locker(m_watchdog->m_mutex);
                if (m_activeProcess && (!m_watchdog->m_active || m_activeProcessGeneration != m_watchdog->m_generation)) {
                    cancelStaleProcess = true;
                }

                if (m_watchdog->m_active && !m_watchdog->m_interruptedByWatchdog && !m_watchdog->m_prompting && m_watchdog->m_runningTimer && m_watchdog->m_timeout.count() > 0) {
                    const auto now = ScriptWatchdog::Clock::now();
                    const auto currentElapsed = m_watchdog->m_elapsed + (now - m_watchdog->m_segmentStart);
                    if (currentElapsed >= m_watchdog->m_timeout) {
                        m_watchdog->m_elapsed = currentElapsed;
                        m_watchdog->m_runningTimer = false;
                        m_watchdog->m_prompting = true;
                        startPrompt = true;
                        promptGeneration = m_watchdog->m_generation;
                        programPath = m_watchdog->m_programPath;
                        workingDirectory = m_watchdog->m_workingDirectory;
                        environment = m_watchdog->m_environment;
                    } else {
                        const auto remaining = std::chrono::ceil<std::chrono::milliseconds>(m_watchdog->m_timeout - currentElapsed);
                        remainingMilliseconds = static_cast<int>(std::max<qint64>(1, remaining.count()));
                    }
                }
            }

            if (cancelStaleProcess) {
                cancelActiveProcess();
            }

            if (startPrompt) {
                m_timer->stop();
                launchPromptProcess(promptGeneration, programPath, workingDirectory, environment);
            } else if (remainingMilliseconds > 0) {
                m_timer->start(remainingMilliseconds);
            } else {
                m_timer->stop();
            }
        }

        void shutdown() {
            m_timer->stop();
            if (m_activeProcess) {
                auto process = m_activeProcess;
                m_activeProcess = nullptr;
                m_activeProcessGeneration = 0;
                process->disconnect(this);
                if (process->state() != QProcess::NotRunning) {
                    process->kill();
                    process->waitForFinished(ShutdownWaitMilliseconds);
                }
                delete process;
            }
            const auto dying = std::exchange(m_dyingProcesses, {});
            for (auto process : dying) {
                if (!process) {
                    continue;
                }
                process->disconnect(this);
                if (process->state() != QProcess::NotRunning) {
                    process->kill();
                    process->waitForFinished(ShutdownWaitMilliseconds);
                }
                delete process;
            }
        }

    private:
        void launchPromptProcess(quint64 generation, const QString &programPath, const QString &workingDirectory, const QProcessEnvironment &environment) {
            cancelActiveProcess();

            auto process = new QProcess(this);
            process->setProgram(programPath);
            process->setArguments({QString::fromLatin1(WatchdogDialogArgument)});
            process->setWorkingDirectory(workingDirectory);
            process->setProcessEnvironment(environment);

            m_activeProcess = process;
            m_activeProcessGeneration = generation;

            connect(process, &QProcess::finished, this, [this, process, generation](int exitCode, QProcess::ExitStatus exitStatus) {
                if (m_activeProcess != process) {
                    return;
                }
                m_activeProcess = nullptr;
                m_activeProcessGeneration = 0;
                process->deleteLater();
                const bool shouldContinue = exitStatus == QProcess::NormalExit && exitCode == 0;
                qCInfo(lcScriptWatchdog) << "Watchdog dialog process finished" << "exitStatus" << exitStatus << "exitCode" << exitCode << "continue" << shouldContinue;
                completePrompt(generation, shouldContinue);
            });
            connect(process, &QProcess::errorOccurred, this, [this, process, generation](QProcess::ProcessError error) {
                if (m_activeProcess != process) {
                    return;
                }
                if (error == QProcess::FailedToStart || process->state() == QProcess::NotRunning) {
                    m_activeProcess = nullptr;
                    m_activeProcessGeneration = 0;
                    process->deleteLater();
                    qCWarning(lcScriptWatchdog) << "Watchdog dialog process failed" << error << process->errorString();
                    completePrompt(generation, false);
                }
            });

            qCInfo(lcScriptWatchdog) << "Script execution exceeded timeout; starting watchdog dialog process" << programPath;
            process->start();
        }

        void completePrompt(quint64 generation, bool shouldContinue) {
            bool needSync = false;
            {
                std::lock_guard locker(m_watchdog->m_mutex);
                if (!m_watchdog->m_active || m_watchdog->m_generation != generation) {
                    return;
                }
                m_watchdog->m_prompting = false;
                if (shouldContinue) {
                    m_watchdog->m_elapsed = std::chrono::nanoseconds::zero();
                    if (m_watchdog->m_pauseCount == 0 && !m_watchdog->m_interruptedByWatchdog && m_watchdog->m_timeout.count() > 0) {
                        m_watchdog->m_runningTimer = true;
                        m_watchdog->m_segmentStart = ScriptWatchdog::Clock::now();
                        needSync = true;
                    }
                } else {
                    m_watchdog->m_interruptedByWatchdog = true;
                    m_watchdog->m_runningTimer = false;
                    if (m_watchdog->m_engine) {
                        m_watchdog->m_engine->setInterrupted(true);
                    }
                    qCWarning(lcScriptWatchdog) << "Interrupted script execution from watchdog";
                }
            }
            if (needSync) {
                syncState();
            }
        }

        void cancelActiveProcess() {
            if (!m_activeProcess) {
                return;
            }
            auto process = m_activeProcess;
            m_activeProcess = nullptr;
            m_activeProcessGeneration = 0;
            process->disconnect(this);
            if (process->state() == QProcess::NotRunning) {
                process->deleteLater();
                return;
            }

            qCInfo(lcScriptWatchdog) << "Closing watchdog dialog process because script execution ended";
            m_dyingProcesses.append(process);
            const auto cleanup = [this, process] {
                if (m_dyingProcesses.removeOne(process)) {
                    process->deleteLater();
                }
            };
            connect(process, &QProcess::finished, this, cleanup);
            connect(process, &QProcess::errorOccurred, this, [cleanup, process](QProcess::ProcessError error) {
                if (error == QProcess::FailedToStart || process->state() == QProcess::NotRunning) {
                    cleanup();
                }
            });

            auto killTimer = new QTimer(process);
            killTimer->setSingleShot(true);
            connect(killTimer, &QTimer::timeout, this, [cleanup, process] {
                if (process->state() != QProcess::NotRunning) {
                    process->kill();
                } else {
                    cleanup();
                }
            });

            if (process->state() == QProcess::Starting) {
                process->kill();
            } else {
                process->terminate();
            }
            killTimer->start(ProcessKillFallbackMilliseconds);
        }

        ScriptWatchdog *m_watchdog;
        QTimer *m_timer{};
        QProcess *m_activeProcess{};
        quint64 m_activeProcessGeneration{};
        QList<QProcess *> m_dyingProcesses;
    };

    ScriptWatchdog::ScriptWatchdog() {
        m_worker = new ScriptWatchdogWorker(this);
        m_worker->moveToThread(&m_thread);
        QObject::connect(&m_thread, &QThread::finished, m_worker, &QObject::deleteLater);
        m_thread.start();
    }

    ScriptWatchdog::~ScriptWatchdog() {
        if (m_thread.isRunning()) {
            QMetaObject::invokeMethod(m_worker, &ScriptWatchdogWorker::shutdown, Qt::BlockingQueuedConnection);
            m_thread.quit();
            m_thread.wait();
        } else {
            delete m_worker;
        }
        m_worker = nullptr;
    }

    void ScriptWatchdog::beginExecution(QJSEngine *engine, int timeoutMilliseconds) {
        const auto clampedTimeout = std::max(0, timeoutMilliseconds);
        QString programPath;
        QString workingDirectory;
        QProcessEnvironment environment;
        if (clampedTimeout > 0) {
            programPath = QCoreApplication::applicationFilePath();
            workingDirectory = QDir::currentPath();
            environment = QProcessEnvironment::systemEnvironment();
        }
        bool needSync = false;
        {
            std::lock_guard locker(m_mutex);
            Q_ASSERT(engine);
            Q_ASSERT(!m_active);
            engine->setInterrupted(false);
            m_engine = engine;
            m_active = true;
            ++m_generation;
            m_timeout = std::chrono::milliseconds(clampedTimeout);
            m_elapsed = std::chrono::nanoseconds::zero();
            m_prompting = false;
            m_interruptedByWatchdog = false;
            m_programPath = std::move(programPath);
            m_workingDirectory = std::move(workingDirectory);
            m_environment = std::move(environment);
            if (m_timeout.count() > 0 && m_pauseCount == 0) {
                m_runningTimer = true;
                m_segmentStart = Clock::now();
                needSync = true;
            } else {
                m_runningTimer = false;
            }
        }
        if (needSync) {
            scheduleSync();
        }
    }

    bool ScriptWatchdog::endExecution(QJSEngine *engine) {
        bool terminatedByWatchdog = false;
        bool needSync = false;
        {
            std::lock_guard locker(m_mutex);
            Q_ASSERT(engine);
            Q_ASSERT(m_active && m_engine == engine);
            terminatedByWatchdog = m_interruptedByWatchdog;
            needSync = m_runningTimer || m_prompting || m_timeout.count() > 0;
            m_active = false;
            m_engine = nullptr;
            m_runningTimer = false;
            m_prompting = false;
            m_interruptedByWatchdog = false;
            m_elapsed = std::chrono::nanoseconds::zero();
            ++m_generation;
            engine->setInterrupted(false);
        }
        if (needSync) {
            scheduleSync();
        }
        return terminatedByWatchdog;
    }

    void ScriptWatchdog::interruptCurrentExecution() {
        std::lock_guard locker(m_mutex);
        if (m_active && m_engine) {
            m_engine->setInterrupted(true);
            qCInfo(lcScriptWatchdog) << "Requested interruption of the current script execution";
        } else {
            qCDebug(lcScriptWatchdog) << "Ignored script interruption request because no script is executing";
        }
    }

    void ScriptWatchdog::pause() {
        bool needSync = false;
        {
            std::lock_guard locker(m_mutex);
            ++m_pauseCount;
            if (m_active && m_runningTimer) {
                m_elapsed += Clock::now() - m_segmentStart;
                m_runningTimer = false;
                needSync = true;
            }
        }
        if (needSync) {
            scheduleSync();
        }
    }

    void ScriptWatchdog::resume() {
        bool needSync = false;
        {
            std::lock_guard locker(m_mutex);
            if (m_pauseCount == 0) {
                Q_ASSERT(false);
                return;
            }
            --m_pauseCount;
            if (m_pauseCount == 0 && m_active && !m_prompting && !m_interruptedByWatchdog && m_timeout.count() > 0) {
                m_runningTimer = true;
                m_segmentStart = Clock::now();
                needSync = true;
            }
        }
        if (needSync) {
            scheduleSync();
        }
    }

    void ScriptWatchdog::scheduleSync() {
        QMetaObject::invokeMethod(m_worker, &ScriptWatchdogWorker::syncState, Qt::QueuedConnection);
    }

}

#include "ScriptWatchdog.moc"
