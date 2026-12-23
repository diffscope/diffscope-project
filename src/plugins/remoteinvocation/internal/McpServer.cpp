// SPDX-FileCopyrightText: Team OpenVPI
// SPDX-License-Identifier: GPL-3.0-only

#include "McpServer.h"

#include <algorithm>
#include <cmath>
#include <optional>

#include <QByteArray>
#include <QCoreApplication>
#include <QDir>
#include <QFile>
#include <QGuiApplication>
#include <QHostAddress>
#include <QHttpHeaders>
#include <QHttpServer>
#include <QHttpServerRequest>
#include <QHttpServerResponse>
#include <QJsonDocument>
#include <QJsonParseError>
#include <QList>
#include <QLoggingCategory>
#include <QSettings>
#include <QTcpServer>
#include <QUrl>
#include <QWindow>

#include <CoreApi/applicationinfo.h>
#include <CoreApi/runtimeinterface.h>
#include <CoreApi/windowsystem.h>

#include <SVSCraftCore/SVSCraftNamespace.h>

#include <coreplugin/ActionWindowInterfaceBase.h>
#include <coreplugin/CoreInterface.h>
#include <coreplugin/ProjectWindowInterface.h>

#include <batchprocess/BatchProcessInterface.h>
#include <batchprocess/ErrorInfo.h>
#include <batchprocess/Script.h>
#include <batchprocess/ScriptMethod.h>
#include <batchprocess/ScriptMethodResult.h>

namespace RemoteInvocation::Internal {

    Q_STATIC_LOGGING_CATEGORY(lcMcpServer, "diffscope.remoteinvocation.mcp")

    namespace {

        const auto settingsGroup = QStringLiteral("org.diffscope.remoteinvocation.mcp");
        const auto modernProtocolVersion = QStringLiteral("2026-07-28");
        const auto legacyProtocolVersion = QStringLiteral("2025-11-25");
        const auto protocolVersionKey = QStringLiteral("io.modelcontextprotocol/protocolVersion");
        const auto capabilitiesKey = QStringLiteral("io.modelcontextprotocol/clientCapabilities");

        QString skillsDirectory() {
#ifdef Q_OS_MACOS
            const QString resourceDir = Core::ApplicationInfo::systemLocation(Core::ApplicationInfo::Resources) + QStringLiteral("/share");
#else
            const QString resourceDir = Core::ApplicationInfo::systemLocation(Core::ApplicationInfo::Resources);
#endif
            return QDir(resourceDir).filePath(QStringLiteral("skills"));
        }

        bool supportedVersion(const QString &version) {
            return version == modernProtocolVersion || version == legacyProtocolVersion;
        }

        QJsonArray supportedVersions() {
            return {modernProtocolVersion, legacyProtocolVersion};
        }

        QJsonObject serverInfo() {
            static const auto metadata = [] {
                QJsonObject info{
                    {QStringLiteral("name"), QStringLiteral("DiffScope")},
                    {QStringLiteral("title"), QGuiApplication::applicationDisplayName()},
                    {QStringLiteral("version"), QCoreApplication::applicationVersion()},
                    {QStringLiteral("description"), QStringLiteral("A free, professional singing-voice-synthesis editor made for DiffSinger")},
                    {QStringLiteral("websiteUrl"), QStringLiteral("https://diffscope.org/")},
                };
                QFile icon(QStringLiteral(":/diffscope/icons/app/48x48.png"));
                if (icon.open(QIODevice::ReadOnly)) {
                    info.insert(QStringLiteral("icons"), QJsonArray{QJsonObject{
                        {QStringLiteral("src"), QStringLiteral("data:image/png;base64,") + QString::fromLatin1(icon.readAll().toBase64())},
                        {QStringLiteral("mimeType"), QStringLiteral("image/png")},
                        {QStringLiteral("sizes"), QJsonArray{QStringLiteral("48x48")}},
                    }});
                } else {
                    qCWarning(lcMcpServer) << "Failed to read MCP server icon" << icon.errorString();
                }
                return info;
            }();
            return metadata;
        }

        QJsonObject serverCapabilities() {
            return {{QStringLiteral("tools"), QJsonObject{{QStringLiteral("listChanged"), false}}}};
        }

        bool validImplementation(const QJsonValue &value) {
            const auto object = value.toObject();
            return object.value(QStringLiteral("name")).isString() && object.value(QStringLiteral("version")).isString();
        }

        QJsonObject rpcResult(const QJsonValue &id, const QJsonObject &result) {
            return {{QStringLiteral("jsonrpc"), QStringLiteral("2.0")}, {QStringLiteral("id"), id}, {QStringLiteral("result"), result}};
        }

        QJsonObject rpcError(const QJsonValue &id, int code, const QString &message, const QJsonValue &data = QJsonValue(QJsonValue::Undefined)) {
            QJsonObject error{{QStringLiteral("code"), code}, {QStringLiteral("message"), message}};
            if (!data.isUndefined()) {
                error.insert(QStringLiteral("data"), data);
            }
            QJsonObject response{{QStringLiteral("jsonrpc"), QStringLiteral("2.0")}, {QStringLiteral("error"), error}};
            if (!id.isUndefined()) {
                response.insert(QStringLiteral("id"), id);
            }
            return response;
        }

        QJsonObject unsupportedVersionError(const QJsonValue &id, const QString &version) {
            return rpcError(id, -32022, QStringLiteral("Unsupported protocol version"), QJsonObject{{QStringLiteral("supported"), supportedVersions()}, {QStringLiteral("requested"), version}});
        }

        QJsonArray textContent(const QString &text) {
            return {QJsonObject{{QStringLiteral("type"), QStringLiteral("text")}, {QStringLiteral("text"), text}}};
        }

        QJsonArray appendMediaContents(QJsonArray content, const QList<BatchProcess::ScriptMethodResult::MediaContent> &mediaContents) {
            using Type = BatchProcess::ScriptMethodResult::MediaContent::Type;
            for (const auto &media : mediaContents) {
                content.append(QJsonObject{
                    {QStringLiteral("type"), media.type == Type::Image ? QStringLiteral("image") : QStringLiteral("audio")},
                    {QStringLiteral("data"), QString::fromLatin1(media.data.toBase64())},
                    {QStringLiteral("mimeType"), media.mimeType},
                });
            }
            return content;
        }

        QJsonObject toolError(const QJsonValue &id, const QString &message, const QList<BatchProcess::ScriptMethodResult::MediaContent> &mediaContents = {}) {
            return rpcResult(id, {{QStringLiteral("content"), appendMediaContents(textContent(message), mediaContents)}, {QStringLiteral("isError"), true}});
        }

        bool hasSchemaReferences(const QJsonValue &schema) {
            if (schema.isObject()) {
                const auto object = schema.toObject();
                if (object.contains(QStringLiteral("$ref")) || object.contains(QStringLiteral("$dynamicRef")) || object.contains(QStringLiteral("$schema"))) {
                    return true;
                }
                for (const auto &value : object) {
                    if (hasSchemaReferences(value)) {
                        return true;
                    }
                }
            }
            if (schema.isArray()) {
                for (const auto &value : schema.toArray()) {
                    if (hasSchemaReferences(value)) {
                        return true;
                    }
                }
            }
            return false;
        }

        QJsonValue descriptorSchema(const QJsonObject &descriptor, const QString &embeddedId = {}) {
            const auto schema = descriptor.value(QStringLiteral("schema"));
            const auto summary = descriptor.value(QStringLiteral("summary")).toString();
            const auto description = descriptor.value(QStringLiteral("description")).toString();
            const bool needsId = !embeddedId.isEmpty() && schema.isObject() && !schema.toObject().contains(QStringLiteral("$id")) && hasSchemaReferences(schema);
            if (summary.isEmpty() && description.isEmpty() && !needsId) {
                return schema;
            }
            auto object = schema.isObject() ? schema.toObject() : QJsonObject{{QStringLiteral("allOf"), QJsonArray{schema}}};
            if (needsId) {
                object.insert(QStringLiteral("$id"), embeddedId);
            }
            if (!summary.isEmpty() && !object.contains(QStringLiteral("title"))) {
                object.insert(QStringLiteral("title"), summary);
            }
            if (!description.isEmpty()) {
                const auto schemaDescription = object.value(QStringLiteral("description")).toString();
                if (schemaDescription.isEmpty()) {
                    object.insert(QStringLiteral("description"), description);
                } else if (description != schemaDescription) {
                    object.insert(QStringLiteral("description"), description + QStringLiteral("\n\n") + schemaDescription);
                }
            }
            return object;
        }

        bool objectResult(const QJsonObject &descriptor) {
            const auto type = descriptor.value(QStringLiteral("schema")).toObject().value(QStringLiteral("type"));
            return type.toString() == QStringLiteral("object") || (type.isArray() && type.toArray().size() == 1 && type.toArray().at(0).toString() == QStringLiteral("object"));
        }

        QJsonObject toolMetadata(BatchProcess::ScriptMethod *method, bool modern) {
            QJsonObject properties;
            QJsonArray required;
            const auto schemaId = QStringLiteral("urn:diffscope:mcp:") + QString::fromLatin1(QUrl::toPercentEncoding(method->name()));
            int parameterIndex = 0;
            for (const auto &value : method->params()) {
                const auto param = value.toObject();
                const auto name = param.value(QStringLiteral("name")).toString();
                properties.insert(name, descriptorSchema(param, schemaId + QStringLiteral(":parameter:") + QString::number(parameterIndex++)));
                if (param.value(QStringLiteral("required")).toBool()) {
                    required.append(name);
                }
            }
            QJsonObject inputSchema{{QStringLiteral("type"), QStringLiteral("object")}, {QStringLiteral("properties"), properties}};
            if (!required.isEmpty()) {
                inputSchema.insert(QStringLiteral("required"), required);
            }
            QJsonObject tool{
                {QStringLiteral("name"), method->name()},
                {QStringLiteral("inputSchema"), inputSchema},
                {QStringLiteral("annotations"), method->annotations()},
                {QStringLiteral("_meta"), QJsonObject{{QStringLiteral("org.diffscope.remoteinvocation/openrpc"), method->metadata()}}},
            };
            if (!method->summary().isEmpty()) {
                tool.insert(QStringLiteral("title"), method->summary());
            }
            if (!method->description().isEmpty()) {
                tool.insert(QStringLiteral("description"), method->description());
            } else if (!method->summary().isEmpty()) {
                tool.insert(QStringLiteral("description"), method->summary());
            }
            if (!method->result().isUndefined()) {
                const auto descriptor = method->result().toObject();
                const bool direct = modern || objectResult(descriptor);
                auto schema = descriptorSchema(descriptor, direct ? QString{} : schemaId + QStringLiteral(":result"));
                if (!direct) {
                    const auto name = descriptor.value(QStringLiteral("name")).toString();
                    schema = QJsonObject{
                        {QStringLiteral("type"), QStringLiteral("object")},
                        {QStringLiteral("properties"), QJsonObject{{name, schema}}},
                        {QStringLiteral("required"), QJsonArray{name}},
                    };
                } else if (!modern) {
                    auto object = schema.toObject();
                    object.insert(QStringLiteral("type"), QStringLiteral("object"));
                    schema = object;
                }
                tool.insert(QStringLiteral("outputSchema"), schema);
            }
            return tool;
        }

        bool isLocalAuthority(const QUrl &url, quint16 port) {
            return url.isValid() && url.scheme() == QStringLiteral("http") && url.userInfo().isEmpty() && url.port(80) == port && (url.host() == QStringLiteral("127.0.0.1") || url.host() == QStringLiteral("localhost")) && url.path().isEmpty() && !url.hasQuery() && !url.hasFragment();
        }

        bool validOrigin(const QHttpServerRequest &request) {
            const auto authority = request.value("Host");
            if (!isLocalAuthority(QUrl::fromEncoded("http://" + authority), request.localPort())) {
                return false;
            }
            if (!request.headers().contains("Origin")) {
                return true;
            }
            return isLocalAuthority(QUrl::fromEncoded(request.value("Origin")), request.localPort());
        }

        std::optional<QByteArray> decodeHeader(const QByteArray &header) {
            if (header.startsWith("=?base64?") && header.endsWith("?=")) {
                const auto decoded = QByteArray::fromBase64Encoding(header.mid(9, header.size() - 11), QByteArray::AbortOnBase64DecodingErrors);
                if (!decoded) {
                    return std::nullopt;
                }
                return decoded.decoded;
            }
            if (std::ranges::any_of(header, [](unsigned char character) { return character != '\t' && (character < 0x20 || character > 0x7e); })) {
                return std::nullopt;
            }
            return header;
        }

        bool matchesParameterHeaders(const QHttpServerRequest &request, const QJsonObject &schema, const QJsonValue &value) {
            const auto header = schema.value(QStringLiteral("x-mcp-header")).toString();
            if (!header.isEmpty()) {
                const auto headerName = "Mcp-Param-" + header.toUtf8();
                const bool present = request.headers().contains(headerName);
                if (value.isUndefined() || value.isNull()) {
                    return !present;
                }
                if (!present) {
                    return false;
                }
                const auto decoded = decodeHeader(request.value(headerName));
                if (!decoded) {
                    return false;
                }
                if (value.isDouble()) {
                    bool ok{};
                    const auto number = decoded->toDouble(&ok);
                    return ok && number == value.toDouble() && std::trunc(number) == number;
                }
                if (value.isBool()) {
                    return *decoded == (value.toBool() ? "true" : "false");
                }
                return value.isString() && *decoded == value.toString().toUtf8();
            }
            const auto properties = schema.value(QStringLiteral("properties")).toObject();
            const auto object = value.toObject();
            for (auto it = properties.constBegin(); it != properties.constEnd(); ++it) {
                if (!matchesParameterHeaders(request, it.value().toObject(), object.value(it.key()))) {
                    return false;
                }
            }
            return true;
        }

        QHttpServerResponse methodNotAllowed() {
            QHttpServerResponse response(QHttpServerResponse::StatusCode::MethodNotAllowed);
            auto headers = response.headers();
            headers.append("Allow", "POST");
            response.setHeaders(headers);
            return response;
        }

    }

    McpServer::McpServer(QObject *parent) : QObject(parent), m_httpServer(new QHttpServer(this)) {
        auto settings = Core::RuntimeInterface::settings();
        settings->beginGroup(settingsGroup);
        m_enabled = settings->value(QStringLiteral("enabled"), false).toBool();
        m_port = std::clamp(settings->value(QStringLiteral("port"), m_port).toInt(), 1, 65535);
        settings->endGroup();
        m_httpServer->route(QStringLiteral("/mcp"), this, [this](const QHttpServerRequest &request) {
            return handleRequest(request);
        });
        connect(qGuiApp, &QGuiApplication::focusWindowChanged, this, &McpServer::updateActiveProject);
        updateActiveProject(QGuiApplication::focusWindow());
    }

    McpServer::~McpServer() = default;

    void McpServer::initialize(BatchProcess::BatchProcessInterface *batchProcess) {
        m_batchProcess = batchProcess;
        connect(m_batchProcess, &BatchProcess::BatchProcessInterface::scriptsReloaded, this, &McpServer::rebuildTools);
        rebuildTools();
        updateListener();
    }

    void McpServer::shutdown() {
        if (m_listener) {
            qCInfo(lcMcpServer) << "Stopping MCP listener on port" << m_listener->serverPort();
            m_listener->close();
            m_listener->deleteLater();
            m_listener = nullptr;
        }
        m_state = Disabled;
        Q_EMIT statusChanged();
    }

    bool McpServer::enabled() const {
        return m_enabled;
    }

    int McpServer::port() const {
        return m_port;
    }

    QString McpServer::promptText(int port) const {
        return QStringLiteral("Help me set up DiffScope in your environment through MCP.\n\n"
                              "Details for this machine:\n"
                              "- MCP endpoint: http://127.0.0.1:%1/mcp\n"
                              "- Skills available at: %2\n\n"
                              "In your MCP configuration, create a server entry named \"diffscope\" with user-level scope that points to the endpoint above. It uses HTTP transport and exposes DiffScope batch processing methods as tools. The DiffScope application has to be running with its MCP server turned on.\n\n"
                              "Make the skills at the path above available in the skill directory your harness reads, so you can use their guidance when working with DiffScope.\n\n"
                              "After the setup, confirm that the server responds and that its tool list is available. If your harness has no facility for self-configuration or local command execution, walk me through setting it up by hand instead.")
            .arg(port)
            .arg(skillsDirectory());
    }

    void McpServer::setConfiguration(bool enabled, int port) {
        Q_ASSERT(port >= 1 && port <= 65535);
        if (m_enabled == enabled && m_port == port && m_state != Error) {
            return;
        }
        const bool changed = m_enabled != enabled || m_port != port;
        m_enabled = enabled;
        m_port = port;
        auto settings = Core::RuntimeInterface::settings();
        settings->beginGroup(settingsGroup);
        settings->setValue(QStringLiteral("enabled"), m_enabled);
        settings->setValue(QStringLiteral("port"), m_port);
        settings->endGroup();
        updateListener();
        if (changed) {
            Q_EMIT configurationChanged();
        }
    }

    QString McpServer::statusIcon() const {
        switch (m_state) {
            case Listening:
                return QStringLiteral("mcp");
            case Error:
                return QStringLiteral("mcp_error");
            case Disabled:
                return QStringLiteral("mcp_off");
        }
        Q_UNREACHABLE_RETURN(QString{});
    }

    QString McpServer::statusText() const {
        switch (m_state) {
            case Listening:
                return tr("MCP server is listening on http://127.0.0.1:%1/mcp.").arg(m_port);
            case Error:
                return tr("MCP server failed to start.");
            case Disabled:
                return tr("MCP server is disabled.");
        }
        Q_UNREACHABLE_RETURN(QString{});
    }

    void McpServer::updateListener() {
        shutdown();
        if (!m_enabled) {
            return;
        }
        auto listener = new QTcpServer;
        if (!listener->listen(QHostAddress::LocalHost, static_cast<quint16>(m_port))) {
            const auto message = listener->errorString();
            delete listener;
            listenerFailed(message);
            return;
        }
        if (!m_httpServer->bind(listener)) {
            delete listener;
            listenerFailed(tr("Failed to bind the HTTP server to the listening socket."));
            return;
        }
        m_listener = listener;
        m_state = Listening;
        qCInfo(lcMcpServer) << "MCP server listening at" << QStringLiteral("http://127.0.0.1:%1/mcp").arg(m_port);
        Q_EMIT statusChanged();
    }

    void McpServer::listenerFailed(const QString &message) {
        m_state = Error;
        qCWarning(lcMcpServer) << "Failed to start MCP listener on port" << m_port << message;
        Core::CoreInterface::sendNotification(SVS::SVSCraft::Critical, tr("MCP Server Failed to Start"), tr("MCP server could not listen on port %1. %2").arg(m_port).arg(message));
        Q_EMIT statusChanged();
    }

    void McpServer::rebuildTools() {
        m_methods.clear();
        m_legacyTools = QJsonArray{};
        m_modernTools = QJsonArray{};
        for (const auto script : m_batchProcess->scripts()) {
            for (const auto method : script->methods()) {
                if (method->isInternal()) {
                    continue;
                }
                const auto name = method->name();
                if (m_methods.contains(name)) {
                    qCWarning(lcMcpServer) << "Skipping duplicate MCP tool" << name << "from" << script->metadata().id() << "already registered by" << m_methods.value(name)->script()->metadata().id();
                    continue;
                }
                m_methods.insert(name, method);
                m_legacyTools.append(toolMetadata(method, false));
                m_modernTools.append(toolMetadata(method, true));
            }
        }
        qCInfo(lcMcpServer) << "Registered MCP tools" << m_methods.size();
    }

    void McpServer::updateActiveProject(QWindow *window) {
        for (; window; window = window->transientParent()) {
            if (auto interface = qobject_cast<Core::ActionWindowInterfaceBase *>(Core::CoreInterface::windowSystem()->findWindow(window))) {
                m_activeProject = qobject_cast<Core::ProjectWindowInterface *>(interface);
                return;
            }
        }
    }

    QHttpServerResponse McpServer::handleRequest(const QHttpServerRequest &request) {
        using Status = QHttpServerResponse::StatusCode;
        if (m_state != Listening || request.localPort() != m_port) {
            return Status::ServiceUnavailable;
        }
        if (!validOrigin(request)) {
            qCWarning(lcMcpServer) << "Rejected MCP request with invalid origin or host";
            return Status::Forbidden;
        }
        if (request.method() != QHttpServerRequest::Method::Post) {
            return methodNotAllowed();
        }
        if (request.value("Content-Type").split(';').constFirst().trimmed().compare("application/json", Qt::CaseInsensitive) != 0) {
            return Status::UnsupportedMediaType;
        }
        const auto accept = request.value("Accept").toLower();
        if (!accept.isEmpty() && !accept.contains("application/json") && !accept.contains("application/*") && !accept.contains("*/*")) {
            return Status::NotAcceptable;
        }
        QJsonParseError error{};
        const auto headerVersion = QString::fromLatin1(request.value("MCP-Protocol-Version"));
        const auto unknownId = headerVersion == modernProtocolVersion ? QJsonValue(QJsonValue::Undefined) : QJsonValue();
        const auto value = QJsonValue::fromJson(request.body(), &error);
        if (error.error != QJsonParseError::NoError) {
            return {rpcError(unknownId, -32700, QStringLiteral("Parse error")), Status::BadRequest};
        }
        const auto object = value.toObject();
        const auto id = object.value(QStringLiteral("id"));
        const auto methodValue = object.value(QStringLiteral("method"));
        const bool integerId = id.isDouble() && std::trunc(id.toDouble()) == id.toDouble();
        if (!value.isObject() || object.value(QStringLiteral("jsonrpc")).toString() != QStringLiteral("2.0") || !methodValue.isString() || (!id.isUndefined() && !id.isString() && !integerId)) {
            return {rpcError(unknownId, -32600, QStringLiteral("Invalid request")), Status::BadRequest};
        }
        const auto method = methodValue.toString();
        const auto params = object.value(QStringLiteral("params")).toObject();
        const auto meta = params.value(QStringLiteral("_meta")).toObject();
        const auto bodyVersion = meta.value(protocolVersionKey);
        const bool modernRequest = headerVersion == modernProtocolVersion || !bodyVersion.isUndefined() || request.headers().contains("Mcp-Method") || method == QStringLiteral("server/discover");
        if (id.isUndefined()) {
            if (!headerVersion.isEmpty() && !supportedVersion(headerVersion)) {
                return Status::BadRequest;
            }
            return Status::Accepted;
        }
        if (modernRequest) {
            const auto clientInfo = meta.value(QStringLiteral("io.modelcontextprotocol/clientInfo"));
            if (!bodyVersion.isString() || !meta.value(capabilitiesKey).isObject() || (!clientInfo.isUndefined() && !validImplementation(clientInfo))) {
                return {rpcError(id, -32602, QStringLiteral("Missing or invalid MCP request metadata.")), Status::BadRequest};
            }
            if (!request.headers().contains("MCP-Protocol-Version") || headerVersion != bodyVersion.toString() || !request.headers().contains("Mcp-Method") || request.value("Mcp-Method") != method.toUtf8()) {
                return {rpcError(id, -32020, QStringLiteral("MCP request headers do not match the request body.")), Status::BadRequest};
            }
            if (!supportedVersion(headerVersion)) {
                return {unsupportedVersionError(id, headerVersion), Status::BadRequest};
            }
            if (method == QStringLiteral("tools/call") || method == QStringLiteral("prompts/get") || method == QStringLiteral("resources/read")) {
                const auto name = params.value(method == QStringLiteral("resources/read") ? QStringLiteral("uri") : QStringLiteral("name"));
                const auto decodedName = decodeHeader(request.value("Mcp-Name"));
                if (!name.isString() || !request.headers().contains("Mcp-Name") || !decodedName || *decodedName != name.toString().toUtf8()) {
                    return {rpcError(id, -32020, QStringLiteral("Mcp-Name does not match the request body.")), Status::BadRequest};
                }
                if (method == QStringLiteral("tools/call")) {
                    if (const auto scriptMethod = m_methods.value(name.toString())) {
                        const auto arguments = params.value(QStringLiteral("arguments")).toObject();
                        for (const auto &paramValue : scriptMethod->params()) {
                            const auto param = paramValue.toObject();
                            if (!matchesParameterHeaders(request, param.value(QStringLiteral("schema")).toObject(), arguments.value(param.value(QStringLiteral("name")).toString()))) {
                                return {rpcError(id, -32020, QStringLiteral("An MCP parameter header does not match the request body.")), Status::BadRequest};
                            }
                        }
                    }
                }
            }
        } else if (request.headers().contains("MCP-Protocol-Version") && !supportedVersion(headerVersion)) {
            return {unsupportedVersionError(id, headerVersion), Status::BadRequest};
        }
        const bool modern = headerVersion == modernProtocolVersion;
        qCDebug(lcMcpServer) << "MCP request" << method << (modern ? modernProtocolVersion : legacyProtocolVersion);
        auto response = invoke(object, modern);
        if (modern) {
            if (response.contains(QStringLiteral("result"))) {
                auto result = response.value(QStringLiteral("result")).toObject();
                result.insert(QStringLiteral("resultType"), QStringLiteral("complete"));
                result.insert(QStringLiteral("_meta"), QJsonObject{{QStringLiteral("io.modelcontextprotocol/serverInfo"), serverInfo()}});
                response.insert(QStringLiteral("result"), result);
            } else if (response.value(QStringLiteral("error")).toObject().value(QStringLiteral("code")).toInt() == -32601) {
                return {response, Status::NotFound};
            }
        }
        return response;
    }

    QJsonObject McpServer::invoke(const QJsonObject &request, bool modern) {
        const auto id = request.value(QStringLiteral("id"));
        const auto method = request.value(QStringLiteral("method")).toString();
        const auto paramsValue = request.value(QStringLiteral("params"));
        if (!paramsValue.isUndefined() && !paramsValue.isObject()) {
            return rpcError(id, -32602, QStringLiteral("Method parameters must be an object."));
        }
        const auto params = paramsValue.toObject();
        if (!modern && method == QStringLiteral("initialize")) {
            const auto requestedVersion = params.value(QStringLiteral("protocolVersion"));
            if (!requestedVersion.isString() || !params.value(QStringLiteral("capabilities")).isObject() || !validImplementation(params.value(QStringLiteral("clientInfo")))) {
                return rpcError(id, -32602, QStringLiteral("Invalid initialization parameters."));
            }
            return rpcResult(id, {
                {QStringLiteral("protocolVersion"), legacyProtocolVersion},
                {QStringLiteral("capabilities"), serverCapabilities()},
                {QStringLiteral("serverInfo"), serverInfo()},
            });
        }
        if (modern && method == QStringLiteral("server/discover")) {
            return rpcResult(id, {
                {QStringLiteral("supportedVersions"), supportedVersions()},
                {QStringLiteral("capabilities"), serverCapabilities()},
                {QStringLiteral("ttlMs"), 0},
                {QStringLiteral("cacheScope"), QStringLiteral("private")},
            });
        }
        if (method == QStringLiteral("ping")) {
            return rpcResult(id, {});
        }
        if (method == QStringLiteral("tools/list")) {
            if (params.contains(QStringLiteral("cursor"))) {
                return rpcError(id, -32602, QStringLiteral("Invalid pagination cursor."));
            }
            QJsonObject result{{QStringLiteral("tools"), modern ? m_modernTools : m_legacyTools}};
            if (modern) {
                result.insert(QStringLiteral("ttlMs"), 0);
                result.insert(QStringLiteral("cacheScope"), QStringLiteral("private"));
            }
            return rpcResult(id, result);
        }
        if (method == QStringLiteral("tools/call")) {
            return callTool(params, id, modern);
        }
        return rpcError(id, -32601, QStringLiteral("Method not found"));
    }

    QJsonObject McpServer::callTool(const QJsonObject &params, const QJsonValue &id, bool modern) {
        const auto name = params.value(QStringLiteral("name")).toString();
        const auto method = m_methods.value(name);
        if (!method) {
            return rpcError(id, -32602, QStringLiteral("Unknown MCP tool."));
        }
        const auto argumentsValue = params.value(QStringLiteral("arguments"));
        if (!argumentsValue.isUndefined() && !argumentsValue.isObject()) {
            return rpcError(id, -32602, QStringLiteral("Tool arguments must be an object."));
        }
        const auto arguments = argumentsValue.toObject();
        for (const auto &paramValue : method->params()) {
            const auto param = paramValue.toObject();
            const auto key = param.value(QStringLiteral("name")).toString();
            if (param.value(QStringLiteral("required")).toBool() && !arguments.contains(key)) {
                return toolError(id, QStringLiteral("Missing required tool argument: %1").arg(key));
            }
        }
        const auto resultDescriptor = method->result();
        qCDebug(lcMcpServer) << "Executing MCP tool" << name;
        const auto result = m_batchProcess->executeMethod(method.data(), arguments, m_activeProject.data());
        const auto mediaContents = result.mediaContents();
        if (result.status() != BatchProcess::ScriptMethodResult::Success) {
            QJsonObject error{{QStringLiteral("name"), result.errorName()}, {QStringLiteral("message"), result.errorMessage()}};
            if (!result.errorData().isUndefined()) {
                error.insert(QStringLiteral("data"), result.errorData());
            }
            const auto info = result.errorInfo();
            if (!info.isEmpty()) {
                QJsonArray stackTrace;
                for (const auto &frame : info.stackTrace) {
                    stackTrace.append(QJsonObject{
                        {QStringLiteral("functionName"), frame.functionName},
                        {QStringLiteral("fileUrl"), frame.fileUrl.toString(QUrl::FullyEncoded)},
                        {QStringLiteral("line"), frame.line},
                        {QStringLiteral("column"), frame.column},
                    });
                }
                error.insert(QStringLiteral("errorInfo"), QJsonObject{
                    {QStringLiteral("name"), info.name},
                    {QStringLiteral("message"), info.message},
                    {QStringLiteral("diagnosticText"), info.diagnosticText},
                    {QStringLiteral("fileUrl"), info.fileUrl.toString(QUrl::FullyEncoded)},
                    {QStringLiteral("line"), info.line},
                    {QStringLiteral("column"), info.column},
                    {QStringLiteral("stackTrace"), stackTrace},
                });
            }
            qCDebug(lcMcpServer) << "MCP tool failed" << name << result.errorName();
            return toolError(id, QString::fromUtf8(QJsonValue(error).toJson(QJsonDocument::Compact)), mediaContents);
        }
        const auto value = result.value();
        if (value.isUndefined()) {
            if (!resultDescriptor.isUndefined()) {
                return toolError(id, QStringLiteral("The script did not return its declared result."), mediaContents);
            }
            return rpcResult(id, {{QStringLiteral("content"), appendMediaContents({}, mediaContents)}, {QStringLiteral("isError"), false}});
        }
        QJsonValue structuredContent = value;
        if (!modern) {
            if (resultDescriptor.isUndefined()) {
                if (!value.isObject()) {
                    structuredContent = QJsonObject{{QStringLiteral("result"), value}};
                }
            } else if (objectResult(resultDescriptor.toObject())) {
                if (!value.isObject()) {
                    return toolError(id, QStringLiteral("The script result must be an object."), mediaContents);
                }
            } else {
                structuredContent = QJsonObject{{resultDescriptor.toObject().value(QStringLiteral("name")).toString(), value}};
            }
        }
        return rpcResult(id, {
            {QStringLiteral("content"), appendMediaContents(textContent(QString::fromUtf8(value.toJson(QJsonDocument::Compact))), mediaContents)},
            {QStringLiteral("structuredContent"), structuredContent},
            {QStringLiteral("isError"), false},
        });
    }

}

#include "moc_McpServer.cpp"
