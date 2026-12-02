// SPDX-FileCopyrightText: Team OpenVPI
// SPDX-License-Identifier: Apache-2.0

#include "TapTempoDetector.h"

#include <algorithm>
#include <chrono>
#include <cmath>
#include <numeric>
#include <optional>
#include <utility>

namespace Core::Internal {

    namespace {

        constexpr double secondsPerMinute = 60.0;
        constexpr qsizetype intervalWindowSize = 7;
        constexpr qsizetype minimumConsistentIntervals = 3;
        constexpr double relativePeriodTolerance = 0.15;
        constexpr double startupTimeoutPeriods = 1.25;
        constexpr double stableTimeoutPeriods = 3.0;

        bool matchesPeriod(double interval, double period) {
            return std::abs(interval - period) <= period * relativePeriodTolerance;
        }

        std::optional<double> estimatePeriod(QList<double> intervals) {
            if (intervals.size() < minimumConsistentIntervals)
                return std::nullopt;

            std::ranges::sort(intervals);
            const auto middle = intervals.size() / 2;
            const auto median = std::midpoint(intervals[(intervals.size() - 1) / 2], intervals[middle]);
            double sum = 0;
            qsizetype count = 0;
            for (double interval : std::as_const(intervals)) {
                if (matchesPeriod(interval, median)) {
                    sum += interval;
                    ++count;
                }
            }
            if (count < minimumConsistentIntervals || count <= middle)
                return std::nullopt;
            return sum / count;
        }

    }

    TapTempoDetector::TapTempoDetector(QObject *parent) : QObject(parent) {
        m_sessionTimer.setSingleShot(true);
        m_sessionTimer.setTimerType(Qt::PreciseTimer);
        connect(&m_sessionTimer, &QTimer::timeout, this, &TapTempoDetector::reset);
    }

    bool TapTempoDetector::isActive() const {
        return m_lastTap.isValid();
    }

    void TapTempoDetector::tap() {
        using Seconds = std::chrono::duration<double>;
        const auto interval = isActive() ? Seconds(m_lastTap.durationElapsed()).count() : 0.0;
        if (interval > timeoutSeconds())
            reset();

        const auto wasActive = isActive();
        m_lastTap.start();
        bool periodUpdated = false;
        if (wasActive && interval > 0) {
            if (m_intervals.size() == intervalWindowSize)
                m_intervals.removeFirst();
            m_intervals.append(interval);
            periodUpdated = updatePeriod();
        }

        m_sessionTimer.start(std::chrono::ceil<std::chrono::milliseconds>(Seconds(timeoutSeconds())));
        if (!wasActive)
            Q_EMIT activeChanged();
        if (periodUpdated)
            Q_EMIT tempoDetected(secondsPerMinute / m_period);
    }

    void TapTempoDetector::reset() {
        if (!isActive())
            return;

        m_sessionTimer.stop();
        m_lastTap.invalidate();
        m_intervals.clear();
        m_period = 0;
        Q_EMIT activeChanged();
    }

    double TapTempoDetector::timeoutSeconds() const {
        if (m_period > 0)
            return m_period * stableTimeoutPeriods;
        return secondsPerMinute / m_minimumBpm * startupTimeoutPeriods;
    }

    bool TapTempoDetector::updatePeriod() {
        auto intervals = m_intervals;
        const auto matchesCurrentPeriod = [this](double interval) { return matchesPeriod(interval, m_period); };
        const auto changingTempo = m_period > 0 && !matchesCurrentPeriod(intervals.constLast());
        if (changingTempo) {
            if (intervals.size() < minimumConsistentIntervals)
                return false;
            intervals.remove(0, intervals.size() - minimumConsistentIntervals);
            if (std::ranges::any_of(intervals, matchesCurrentPeriod))
                return false;
        }

        const auto period = estimatePeriod(intervals);
        if (!period)
            return false;
        const auto bpm = secondsPerMinute / *period;
        if (bpm < m_minimumBpm || bpm > m_maximumBpm || *period == m_period)
            return false;
        if (m_period > 0 && !changingTempo && !matchesCurrentPeriod(*period))
            return false;

        if (changingTempo)
            m_intervals = intervals;
        m_period = *period;
        return true;
    }

}
