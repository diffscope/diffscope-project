// SPDX-FileCopyrightText: Team OpenVPI
// SPDX-License-Identifier: Apache-2.0

#include "ProjectStartupTimerAddOn.h"

#include <QDateTime>
#include <QLoggingCategory>
#include <QWindow>

#include <SVSCraftCore/SVSCraftNamespace.h>

#include <notifications/NotificationMessage.h>

#include <coreplugin/ProjectWindowInterface.h>
#include <coreplugin/internal/WorkspaceSession.h>

namespace Core::Internal {

    Q_STATIC_LOGGING_CATEGORY(lcProjectStartupTimerAddOn, "diffscope.core.projectstartuptimeraddon")

    ProjectStartupTimerAddOn::ProjectStartupTimerAddOn(QObject *parent) : WindowInterfaceAddOn(parent) {
    }

    ProjectStartupTimerAddOn::~ProjectStartupTimerAddOn() = default;

    void ProjectStartupTimerAddOn::initialize() {
        auto windowInterface = windowHandle()->cast<ProjectWindowInterface>();
        m_initializingMessage = new Notifications::NotificationMessage(windowInterface->window());
        m_initializingMessage->setIcon(SVS::SVSCraft::Information);
        m_initializingMessage->setTitle(tr("Initializing project window..."));
        m_initializingMessage->setClosable(false);
        windowInterface->sendNotification(m_initializingMessage);
    }

    void ProjectStartupTimerAddOn::extensionsInitialized() {
        auto windowInterface = windowHandle()->cast<ProjectWindowInterface>();
        auto session = windowInterface->getFirstObject<WorkspaceSession>();
        Q_ASSERT(session);
        connect(session, &WorkspaceSession::restored, this, [this, windowInterface] {
            m_finishedMessage = new Notifications::NotificationMessage(windowInterface->window());
            m_finishedMessage->setIcon(SVS::SVSCraft::Success);
            auto elapsedTime = stopTimerAndGetElapsedTime();
            if (elapsedTime != -1) {
                double second = elapsedTime / 1000.0;
                m_finishedMessage->setTitle(tr("Project window initialized in %1 seconds").arg(second, 0, 'f', 3));
            } else {
                m_finishedMessage->setTitle(tr("Project window initialized"));
            }
            m_finishedMessage->setAllowDoNotShowAgain(true);
            m_finishedMessage->setDoNotShowAgainIdentifier("org.diffscope.core.projectstartuptimeraddon.finishedmessage");
            windowInterface->sendNotification(m_finishedMessage, ProjectWindowInterface::AutoHide);
            m_initializingMessage->close();
        }, Qt::SingleShotConnection);
    }

    static bool m_started = false;
    static qint64 m_segmentStartMsecs = 0;
    static qint64 m_elapsedMsecs = 0;
    static int m_pauseDepth = 0;

    void ProjectStartupTimerAddOn::startTimer() {
        m_started = true;
        m_segmentStartMsecs = QDateTime::currentMSecsSinceEpoch();
        m_elapsedMsecs = 0;
        m_pauseDepth = 0;
        qCInfo(lcProjectStartupTimerAddOn) << "Project startup timer started at" << m_segmentStartMsecs;
    }
    void ProjectStartupTimerAddOn::startTimerIfNotStarted() {
        if (m_started)
            return;
        startTimer();
    }
    void ProjectStartupTimerAddOn::pauseTimer() {
        if (!m_started)
            return;
        if (m_pauseDepth++ > 0)
            return;
        m_elapsedMsecs += QDateTime::currentMSecsSinceEpoch() - m_segmentStartMsecs;
    }
    void ProjectStartupTimerAddOn::resumeTimer() {
        if (!m_started || m_pauseDepth == 0)
            return;
        if (--m_pauseDepth == 0)
            m_segmentStartMsecs = QDateTime::currentMSecsSinceEpoch();
    }
    void ProjectStartupTimerAddOn::cancelTimer() {
        if (!m_started)
            return;
        m_started = false;
        m_elapsedMsecs = 0;
        m_pauseDepth = 0;
    }
    qint64 ProjectStartupTimerAddOn::stopTimerAndGetElapsedTime() {
        if (!m_started) {
            qCWarning(lcProjectStartupTimerAddOn) << "Project startup timer not started";
            return -1;
        }
        if (m_pauseDepth == 0)
            m_elapsedMsecs += QDateTime::currentMSecsSinceEpoch() - m_segmentStartMsecs;
        auto ret = m_elapsedMsecs;
        qCInfo(lcProjectStartupTimerAddOn) << "Project startup timer stopped in" << ret << "ms";
        m_started = false;
        m_elapsedMsecs = 0;
        m_pauseDepth = 0;
        return ret;
    }
}
