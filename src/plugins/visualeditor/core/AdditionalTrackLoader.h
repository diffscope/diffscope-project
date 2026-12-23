// SPDX-FileCopyrightText: Team OpenVPI
// SPDX-License-Identifier: LGPL-3.0-or-later

#ifndef DIFFSCOPE_VISUALEDITOR_ADDITIONALTRACKLOADER_H
#define DIFFSCOPE_VISUALEDITOR_ADDITIONALTRACKLOADER_H

#include <QHash>
#include <QList>
#include <QObject>
#include <QPair>
#include <QPointer>
#include <QStringList>
#include <QUrl>
#include <QVariantMap>

#include <visualeditor/visualeditorglobal.h>

class QQuickItem;

namespace VisualEditor {

    class VISUAL_EDITOR_EXPORT AdditionalTrackLoader : public QObject {
        Q_OBJECT

        Q_PROPERTY(QStringList components READ components CONSTANT)
        Q_PROPERTY(QStringList loadedComponents READ loadedComponents NOTIFY loadedComponentsChanged)
        Q_PROPERTY(QList<QQuickItem *> loadedItems READ loadedItems NOTIFY loadedItemsChanged)
        Q_PROPERTY(QVariantMap heights READ heights NOTIFY heightsChanged)

    public:
        explicit AdditionalTrackLoader(const QString &categoryId, QObject *parent = nullptr);
        ~AdditionalTrackLoader() override;

        void setContextObject(QObject *contextObject);

        QStringList components() const;
        QStringList loadedComponents() const;
        QList<QQuickItem *> loadedItems() const;
        QVariantMap heights() const;

        Q_INVOKABLE double height(const QString &id) const;
        Q_INVOKABLE void setHeight(const QString &id, double height);
        Q_INVOKABLE void resetHeight(const QString &id);

        Q_INVOKABLE void moveUp(const QString &id);
        Q_INVOKABLE void moveDown(const QString &id);
        Q_INVOKABLE void loadItem(const QString &id);
        Q_INVOKABLE void removeItem(const QString &id);
        Q_INVOKABLE bool replaceItems(const QStringList &ids);

        Q_INVOKABLE static QString componentName(const QString &id);
        Q_INVOKABLE static QUrl componentIcon(const QString &id);

    Q_SIGNALS:
        void loadedComponentsChanged();
        void loadedItemsChanged();
        void heightsChanged();

    private:
        QQuickItem *item(const QString &id) const;
        void updateComponentIdList();
        QQuickItem *createItem(const QString &id, bool reportErrors);

    private:
        QStringList m_components;
        QString m_categoryId;
        QPointer<QObject> m_contextObject;
        QList<QPair<QString, QPointer<QQuickItem>>> m_loaded;
        QHash<QString, double> m_heights;
    };

}

#endif // DIFFSCOPE_VISUALEDITOR_ADDITIONALTRACKLOADER_H
