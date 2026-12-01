// SPDX-FileCopyrightText: Team OpenVPI
// SPDX-License-Identifier: Apache-2.0

#include "ViewJsonAddOn.h"

#include <optional>
#include <sstream>

#include <QByteArray>
#include <QDesktopServices>
#include <QDir>
#include <QJsonDocument>
#include <QLoggingCategory>
#include <QQmlComponent>
#include <QSaveFile>
#include <QUrl>
#include <QUuid>
#include <QVariant>

#include <CoreApi/applicationinfo.h>
#include <CoreApi/runtimeinterface.h>

#include <QAKCore/actioncontext.h>

#include <opendspx/model.h>
#include <opendspx/serializer/serializer.h>

#include <SVSCraftQuick/MessageBox.h>

#include <dspxproject/ProjectDocumentContext.h>

#include <coreplugin/ProjectFileDialogs.h>
#include <coreplugin/ProjectWindowInterface.h>

namespace Maintenance {

    Q_STATIC_LOGGING_CATEGORY(lcViewJsonAddOn, "diffscope.maintenance.viewjsonaddon")

    ViewJsonAddOn::ViewJsonAddOn(QObject *parent) : Core::WindowInterfaceAddOn(parent) {
    }

    ViewJsonAddOn::~ViewJsonAddOn() = default;

    void ViewJsonAddOn::initialize() {
        generateSessionId();

        auto windowInterface = windowHandle()->cast<Core::ProjectWindowInterface>();
        QQmlComponent component(Core::RuntimeInterface::qmlEngine(), "DiffScope.Maintenance", "ViewJsonAddOnActions");
        if (component.isError()) {
            qFatal() << component.errorString();
        }
        auto object = component.createWithInitialProperties({{"addOn", QVariant::fromValue(this)}});
        if (!object) {
            qFatal() << component.errorString();
        }
        object->setParent(this);
        object->setProperty("context", QVariant::fromValue(windowInterface->actionContext()));
    }

    void ViewJsonAddOn::extensionsInitialized() {
    }

    bool ViewJsonAddOn::delayedInitialize() {
        return WindowInterfaceAddOn::delayedInitialize();
    }

    void ViewJsonAddOn::generateSessionId() {
        auto uuidBytes = QUuid::createUuid().toRfc4122();
        auto base64 = uuidBytes.toBase64(QByteArray::Base64UrlEncoding | QByteArray::OmitTrailingEquals);
        m_sessionId = QString::fromLatin1(base64);
    }

    static QByteArray serializeJson(const opendspx::Model &model) {
        opendspx::SerializationErrorList errors;
        std::stringstream out(std::ios::out);
        opendspx::Serializer::serialize(out, model, errors, opendspx::Serializer::CheckError, opendspx::Serializer::WriteSchema);
        const auto data = QByteArray::fromStdString(out.str());
        return QJsonDocument::fromJson(data).toJson(QJsonDocument::Indented);
    }

    void ViewJsonAddOn::generateJsonFileAndOpen() {
        auto windowInterface = windowHandle()->cast<Core::ProjectWindowInterface>();
        opendspx::Model model;
        if (const auto error = windowInterface->projectDocumentContext()->saveCopy(model); error.code != DspxProject::ProjectFileError::None) {
            Core::ProjectFileDialogs(windowInterface->window()).reportError(error);
            return;
        }
        const auto data = serializeJson(model);

        auto attemptWrite = [&](const QString &sessionId) -> std::optional<QString> {
            auto path = QDir(Core::ApplicationInfo::applicationLocation(Core::ApplicationInfo::TempData)).filePath(sessionId + QStringLiteral(".json"));
            QSaveFile file(path);
            if (!file.open(QIODevice::WriteOnly | QIODevice::Text | QIODevice::Truncate)) {
                qCWarning(lcViewJsonAddOn) << "Failed to open the file for writing" << path << file.errorString();
                return std::nullopt;
            }
            if (file.write(data) == -1) {
                qCWarning(lcViewJsonAddOn) << "Failed to write the file" << path << file.errorString();
                return std::nullopt;
            }
            if (!file.commit()) {
                qCWarning(lcViewJsonAddOn) << "Failed to commit the file" << path << file.errorString();
                return std::nullopt;
            }
            return path;
        };

        auto path = attemptWrite(m_sessionId);
        if (!path) {
            generateSessionId();
            path = attemptWrite(m_sessionId);
            if (!path) {
                auto errorPath = QDir(Core::ApplicationInfo::applicationLocation(Core::ApplicationInfo::TempData)).filePath(m_sessionId + QStringLiteral(".json"));
                SVS::MessageBox::critical(
                    Core::RuntimeInterface::qmlEngine(),
                    windowInterface ? windowInterface->window() : nullptr,
                    tr("Failed to create JSON file"),
                    tr("Could not create temporary JSON file:\n\n%1").arg(QDir::toNativeSeparators(errorPath))
                );
                return;
            }
        }

        QDesktopServices::openUrl(QUrl::fromLocalFile(*path));
    }

}
