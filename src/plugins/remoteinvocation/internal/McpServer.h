// SPDX-FileCopyrightText: Team OpenVPI
// SPDX-License-Identifier: GPL-3.0-only

#ifndef DIFFSCOPE_REMOTEINVOCATION_MCPSERVER_H
#define DIFFSCOPE_REMOTEINVOCATION_MCPSERVER_H

#include <QHash>
#include <QJsonArray>
#include <QJsonObject>
#include <QJsonValue>
#include <QObject>
#include <QPointer>
#include <QString>

class QHttpServer;
class QHttpServerRequest;
class QHttpServerResponse;
class QTcpServer;
class QWindow;

namespace BatchProcess {
    class BatchProcessInterface;
    class ScriptMethod;
}

namespace Core {
    class ProjectWindowInterface;
}

namespace RemoteInvocation::Internal {

    class McpServer : public QObject {
        Q_OBJECT
        Q_PROPERTY(QString statusIcon READ statusIcon NOTIFY statusChanged)
        Q_PROPERTY(QString statusText READ statusText NOTIFY statusChanged)
    public:
        explicit McpServer(QObject *parent = nullptr);
        ~McpServer() override;

        void initialize(BatchProcess::BatchProcessInterface *batchProcess);
        void shutdown();
        bool enabled() const;
        int port() const;
        QString promptText(int port) const;
        void setConfiguration(bool enabled, int port);
        QString statusIcon() const;
        QString statusText() const;

    Q_SIGNALS:
        void configurationChanged();
        void statusChanged();

    private:
        enum State {
            Disabled,
            Listening,
            Error,
        };

        void updateListener();
        void listenerFailed(const QString &message);
        void rebuildTools();
        void updateActiveProject(QWindow *window);
        QHttpServerResponse handleRequest(const QHttpServerRequest &request);
        QJsonObject invoke(const QJsonObject &request, bool modern);
        QJsonObject callTool(const QJsonObject &params, const QJsonValue &id, bool modern);

        BatchProcess::BatchProcessInterface *m_batchProcess{};
        QHttpServer *m_httpServer{};
        QTcpServer *m_listener{};
        QHash<QString, QPointer<BatchProcess::ScriptMethod>> m_methods;
        QJsonArray m_legacyTools;
        QJsonArray m_modernTools;
        QPointer<Core::ProjectWindowInterface> m_activeProject;
        State m_state{Disabled};
        bool m_enabled{};
        int m_port{12712};
    };

}

#endif // DIFFSCOPE_REMOTEINVOCATION_MCPSERVER_H
