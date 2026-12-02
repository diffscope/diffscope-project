// SPDX-FileCopyrightText: Team OpenVPI
// SPDX-License-Identifier: LGPL-3.0-or-later

#include "ActionIconProvider.h"

#include <QBuffer>
#include <QByteArray>
#include <QColor>
#include <QGuiApplication>
#include <QImage>
#include <QPointer>
#include <QQmlEngine>
#include <QQuickImageProvider>
#include <QSize>
#include <QUrl>

namespace UIShell {

    QAK::ActionIcon actionIconFromUrl(const QUrl &url, QQmlEngine *engine) {
        QAK::ActionIcon icon(url);
        if (url.scheme() != QStringLiteral("image"))
            return icon;
        icon.setImageResolver([engine = QPointer<QQmlEngine>(engine)](const QUrl &source, const QSize &size, qreal dpr) -> QImage {
            if (!engine || source.scheme() != QStringLiteral("image"))
                return {};
            auto *provider = qobject_cast<QQuickImageProvider *>(engine->imageProvider(source.host()));
            if (!provider)
                return {};
            const auto id = source.toString(QUrl::RemoveScheme | QUrl::RemoveAuthority).mid(1);
            const auto requestedSize = size * dpr;
            QSize sourceSize;
            QImage image;
            switch (provider->imageType()) {
                case QQmlImageProviderBase::Image:
                    image = provider->requestImage(id, &sourceSize, requestedSize);
                    break;
                case QQmlImageProviderBase::Pixmap:
                    image = provider->requestPixmap(id, &sourceSize, requestedSize).toImage();
                    break;
                default:
                    return {};
            }
            image.setDevicePixelRatio(dpr);
            return image;
        });
        return icon;
    }

    QVariantMap actionIconProperties(const QAK::ActionIcon &icon, bool checked) {
        if (icon.isNull())
            return {};
        const auto mode = icon.tintMode();
        auto source = icon.url(true, checked);
        QColor color;
        if (source.isEmpty() || mode == QAK::ActionIcon::MaskAlpha) {
            QByteArray bytes;
            QBuffer buffer(&bytes);
            buffer.open(QIODevice::WriteOnly);
            if (!icon.image(QSize(16, 16), qGuiApp->devicePixelRatio(), true, checked).save(&buffer, "PNG"))
                return {};
            source = QUrl(QStringLiteral("data:image/png;base64,") + QString::fromLatin1(bytes.toBase64()));
            if (mode != QAK::ActionIcon::Automatic && mode != QAK::ActionIcon::ThemeAlpha)
                color = Qt::transparent;
        } else if (mode == QAK::ActionIcon::SourceAlpha) {
            color = icon.tintColor();
        } else if (mode == QAK::ActionIcon::Original) {
            color = Qt::transparent;
        }
        QVariantMap properties{{QStringLiteral("source"), source}};
        if (color.isValid())
            properties.insert(QStringLiteral("color"), color);
        return properties;
    }

}
