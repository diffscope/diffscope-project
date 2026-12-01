// SPDX-FileCopyrightText: Team OpenVPI
// SPDX-License-Identifier: LGPL-3.0-or-later

#include "ActionIconProvider.h"

#include <QPointer>
#include <QQmlEngine>
#include <QQuickImageProvider>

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

}
