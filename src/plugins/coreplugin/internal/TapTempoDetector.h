// SPDX-FileCopyrightText: Team OpenVPI
// SPDX-License-Identifier: Apache-2.0

#ifndef DIFFSCOPE_COREPLUGIN_TAPTEMPODETECTOR_H
#define DIFFSCOPE_COREPLUGIN_TAPTEMPODETECTOR_H

#include <QElapsedTimer>
#include <QList>
#include <QObject>
#include <QTimer>
#include <qqmlintegration.h>

namespace Core::Internal {

    class TapTempoDetector : public QObject {
        Q_OBJECT
        QML_ELEMENT
        Q_PROPERTY(double minimumBpm MEMBER m_minimumBpm REQUIRED)
        Q_PROPERTY(double maximumBpm MEMBER m_maximumBpm REQUIRED)
        Q_PROPERTY(bool active READ isActive NOTIFY activeChanged)

    public:
        explicit TapTempoDetector(QObject *parent = nullptr);

        bool isActive() const;
        Q_INVOKABLE void tap();
        Q_INVOKABLE void reset();

    Q_SIGNALS:
        void activeChanged();
        void tempoDetected(double bpm);

    private:
        double timeoutSeconds() const;
        bool updatePeriod();

        double m_minimumBpm{};
        double m_maximumBpm{};
        double m_period{};
        QList<double> m_intervals;
        QElapsedTimer m_lastTap;
        QTimer m_sessionTimer;
    };

}

#endif // DIFFSCOPE_COREPLUGIN_TAPTEMPODETECTOR_H
