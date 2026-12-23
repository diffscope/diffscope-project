// SPDX-FileCopyrightText: Team OpenVPI
// SPDX-License-Identifier: LGPL-3.0-or-later

#include "PositionAlignmentManipulator.h"
#include "PositionAlignmentManipulator_p.h"

#include <ScopicFlowCore/TimeLayoutViewModel.h>

namespace VisualEditor {

    // Static helper function to find the appropriate note duration for auto mode
    static PositionAlignmentManipulator::Duration findNoteDurationInRange(double minValue, double maxValue, int tuplet) {
        // Define all note durations in descending order (longest to shortest)
        static const QList<PositionAlignmentManipulator::Duration> noteDurations = {
            PositionAlignmentManipulator::Note1st,
            PositionAlignmentManipulator::Note2nd, 
            PositionAlignmentManipulator::Note4th,
            PositionAlignmentManipulator::Note8th,
            PositionAlignmentManipulator::Note16th,
            PositionAlignmentManipulator::Note32nd,
            PositionAlignmentManipulator::Note64th,
            PositionAlignmentManipulator::Note128th
        };

        // Find the first note duration that falls within the range [minValue, maxValue)
        for (auto noteDuration : noteDurations) {
            double noteValue = static_cast<double>(noteDuration) * 2 / tuplet;
            if (noteValue >= minValue && noteValue < maxValue) {
                return noteDuration;
            }
        }

        // If no note duration is in range, return the boundary values
        if (maxValue <= static_cast<double>(PositionAlignmentManipulator::Note128th)) {
            return PositionAlignmentManipulator::Note128th; // shortest
        } else {
            return PositionAlignmentManipulator::Note1st; // longest
        }
    }

    PositionAlignmentManipulator::PositionAlignmentManipulator(QObject *parent)
        : QObject(parent), d_ptr(new PositionAlignmentManipulatorPrivate) {
        Q_D(PositionAlignmentManipulator);
        d->q_ptr = this;
        d->timeLayoutViewModel = nullptr;
        d->duration = Auto;
        d->tuplet = None;
        d->autoDurationPositionAlignment = 48;
    }

    PositionAlignmentManipulator::~PositionAlignmentManipulator() = default;

    sflow::TimeLayoutViewModel *PositionAlignmentManipulator::timeLayoutViewModel() const {
        Q_D(const PositionAlignmentManipulator);
        return d->timeLayoutViewModel;
    }

    void PositionAlignmentManipulator::setTimeLayoutViewModel(sflow::TimeLayoutViewModel *timeLayoutViewModel) {
        Q_D(PositionAlignmentManipulator);
        if (d->timeLayoutViewModel == timeLayoutViewModel)
            return;

        if (d->timeLayoutViewModel && d->temporarilyDisabled) {
            d->timeLayoutViewModel->setPositionAlignment(d->timeLayoutViewModel->displayPositionAlignment());
            d->timeLayoutViewModel->resetDisplayPositionAlignment();
        }
        // Disconnect old connections
        d->disconnectTimeLayoutViewModel();

        d->timeLayoutViewModel = timeLayoutViewModel;

        // Connect new connections
        d->connectTimeLayoutViewModel();

        // Update position alignment with new view model
        d->updatePositionAlignment();

        Q_EMIT timeLayoutViewModelChanged();
    }

    PositionAlignmentManipulator::Duration PositionAlignmentManipulator::duration() const {
        Q_D(const PositionAlignmentManipulator);
        return d->duration;
    }

    void PositionAlignmentManipulator::setDuration(Duration duration) {
        Q_D(PositionAlignmentManipulator);
        if (d->duration == duration)
            return;

        d->duration = duration;
        d->updatePositionAlignment();
        Q_EMIT durationChanged();
    }

    void PositionAlignmentManipulator::setTemporarilyDisabled(bool disabled) {
        Q_D(PositionAlignmentManipulator);
        if (d->temporarilyDisabled == disabled)
            return;

        d->temporarilyDisabled = disabled;
        d->updatePositionAlignment();
        if (!disabled && d->timeLayoutViewModel)
            d->timeLayoutViewModel->resetDisplayPositionAlignment();
    }

    PositionAlignmentManipulator::Duration PositionAlignmentManipulator::resolvedDuration() const {
        Q_D(const PositionAlignmentManipulator);
        if (d->duration != Auto)
            return d->duration;
        if (!d->timeLayoutViewModel || d->timeLayoutViewModel->pixelDensity() <= 0)
            return Unset;
        const double pixelDensity = d->timeLayoutViewModel->pixelDensity();
        return findNoteDurationInRange(d->autoDurationPositionAlignment / pixelDensity,
                                       2.0 * d->autoDurationPositionAlignment / pixelDensity,
                                       d->tuplet);
    }

    int PositionAlignmentManipulator::gridInterval() const {
        Q_D(const PositionAlignmentManipulator);
        const auto resolved = resolvedDuration();
        return resolved == Auto || resolved == Unset ? 1 : static_cast<int>(resolved) * 2 / static_cast<int>(d->tuplet);
    }

    PositionAlignmentManipulator::Tuplet PositionAlignmentManipulator::tuplet() const {
        Q_D(const PositionAlignmentManipulator);
        return d->tuplet;
    }

    void PositionAlignmentManipulator::setTuplet(Tuplet tuplet) {
        Q_D(PositionAlignmentManipulator);
        if (d->tuplet == tuplet)
            return;

        d->tuplet = tuplet;
        d->updatePositionAlignment();
        Q_EMIT tupletChanged();
    }

    int PositionAlignmentManipulator::autoDurationPositionAlignment() const {
        Q_D(const PositionAlignmentManipulator);
        return d->autoDurationPositionAlignment;
    }

    void PositionAlignmentManipulator::setAutoDurationPositionAlignment(int autoDurationPositionAlignment) {
        Q_D(PositionAlignmentManipulator);
        if (d->autoDurationPositionAlignment == autoDurationPositionAlignment)
            return;

        d->autoDurationPositionAlignment = autoDurationPositionAlignment;
        d->updatePositionAlignment();
        Q_EMIT autoDurationPositionAlignmentChanged();
    }

    void PositionAlignmentManipulatorPrivate::updatePositionAlignment() {
        Q_Q(PositionAlignmentManipulator);
        
        if (!timeLayoutViewModel)
            return;

        const int newAlignment = q->gridInterval();

        if (temporarilyDisabled) {
            timeLayoutViewModel->setPositionAlignment(1);
            timeLayoutViewModel->setDisplayPositionAlignment(newAlignment);
        } else {
            timeLayoutViewModel->setPositionAlignment(newAlignment);
        }
    }

    void PositionAlignmentManipulatorPrivate::connectTimeLayoutViewModel() {
        Q_Q(PositionAlignmentManipulator);
        if (!timeLayoutViewModel)
            return;
        QObject::connect(timeLayoutViewModel, &sflow::TimeLayoutViewModel::pixelDensityChanged, q, [this]() {
            if (duration == PositionAlignmentManipulator::Auto) {
                updatePositionAlignment();
            }
        });
    }

    void PositionAlignmentManipulatorPrivate::disconnectTimeLayoutViewModel() {
        Q_Q(PositionAlignmentManipulator);
        if (!timeLayoutViewModel)
            return;
        // Disconnect all connections from the old timeLayoutViewModel
        QObject::disconnect(timeLayoutViewModel, nullptr, q, nullptr);
    }

}

#include "moc_PositionAlignmentManipulator.cpp"
#include "moc_PositionAlignmentManipulator_p.cpp"
