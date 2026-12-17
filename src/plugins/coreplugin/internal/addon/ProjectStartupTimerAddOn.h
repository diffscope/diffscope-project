// SPDX-FileCopyrightText: Team OpenVPI
// SPDX-License-Identifier: Apache-2.0

#ifndef DIFFSCOPE_COREPLUGIN_PROJECTSTARTUPTIMERAODON_H
#define DIFFSCOPE_COREPLUGIN_PROJECTSTARTUPTIMERAODON_H

#include <CoreApi/windowinterface.h>

namespace Notifications {
    class NotificationMessage;
}

namespace Core::Internal {

    class ProjectStartupTimerAddOn : public WindowInterfaceAddOn {
        Q_OBJECT
    public:
        explicit ProjectStartupTimerAddOn(QObject *parent = nullptr);
        ~ProjectStartupTimerAddOn() override;

        void initialize() override;
        void extensionsInitialized() override;

        static void startTimer();
        static void startTimerIfNotStarted();
        static void pauseTimer();
        static void resumeTimer();
        static void cancelTimer();
        static qint64 stopTimerAndGetElapsedTime();

    private:
        Notifications::NotificationMessage *m_initializingMessage{};
        Notifications::NotificationMessage *m_finishedMessage{};
    };

}

#endif //DIFFSCOPE_COREPLUGIN_PROJECTSTARTUPTIMERAODON_H
