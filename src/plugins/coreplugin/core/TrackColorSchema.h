// SPDX-FileCopyrightText: Team OpenVPI
// SPDX-License-Identifier: Apache-2.0

#ifndef DIFFSCOPE_COREPLUGIN_TRACKCOLORSCHEMA_H
#define DIFFSCOPE_COREPLUGIN_TRACKCOLORSCHEMA_H

#include <QColor>
#include <QList>
#include <QObject>

#include <coreplugin/coreglobal.h>

namespace Core {

    class TrackColorSchemaPrivate;

    class CORE_EXPORT TrackColorSchema : public QObject {
        Q_OBJECT
        Q_DECLARE_PRIVATE(TrackColorSchema)
        Q_PROPERTY(QList<QColor> colors READ colors WRITE setColors NOTIFY colorsChanged)
        Q_PROPERTY(QList<QColor> foregroundPrimaryColors READ foregroundPrimaryColors WRITE setForegroundPrimaryColors NOTIFY foregroundPrimaryColorsChanged)
        Q_PROPERTY(QList<QColor> foregroundSecondaryColors READ foregroundSecondaryColors WRITE setForegroundSecondaryColors NOTIFY foregroundSecondaryColorsChanged)

    public:
        explicit TrackColorSchema(QObject *parent = nullptr);
        ~TrackColorSchema() override;

        QList<QColor> colors() const;
        void setColors(const QList<QColor> &colors);

        QList<QColor> foregroundPrimaryColors() const;
        void setForegroundPrimaryColors(const QList<QColor> &colors);

        QList<QColor> foregroundSecondaryColors() const;
        void setForegroundSecondaryColors(const QList<QColor> &colors);

        void setSchema(
            const QList<QColor> &colors,
            const QList<QColor> &foregroundPrimaryColors,
            const QList<QColor> &foregroundSecondaryColors);

        Q_INVOKABLE QColor colorAt(int index) const;
        Q_INVOKABLE QColor foregroundPrimaryColorAt(int index) const;
        Q_INVOKABLE QColor foregroundSecondaryColorAt(int index) const;

    Q_SIGNALS:
        void colorsChanged(const QList<QColor> &colors);
        void foregroundPrimaryColorsChanged(const QList<QColor> &colors);
        void foregroundSecondaryColorsChanged(const QList<QColor> &colors);
        void schemaChanged();

    private:
        QScopedPointer<TrackColorSchemaPrivate> d_ptr;
    };

}

#endif //DIFFSCOPE_COREPLUGIN_TRACKCOLORSCHEMA_H
