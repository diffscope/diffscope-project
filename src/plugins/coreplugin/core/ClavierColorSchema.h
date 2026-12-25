// SPDX-FileCopyrightText: Team OpenVPI
// SPDX-License-Identifier: Apache-2.0

#ifndef DIFFSCOPE_COREPLUGIN_CLAVIERCOLORSCHEMA_H
#define DIFFSCOPE_COREPLUGIN_CLAVIERCOLORSCHEMA_H

#include <QColor>
#include <QObject>
#include <QScopedPointer>

#include <coreplugin/coreglobal.h>

namespace Core {

    class ClavierColorSchemaPrivate;

    class CORE_EXPORT ClavierColorSchema : public QObject {
        Q_OBJECT
        Q_DECLARE_PRIVATE(ClavierColorSchema)
        Q_PROPERTY(QColor whiteKeyColor READ whiteKeyColor WRITE setWhiteKeyColor NOTIFY whiteKeyColorChanged)
        Q_PROPERTY(QColor blackKeyColor READ blackKeyColor WRITE setBlackKeyColor NOTIFY blackKeyColorChanged)
        Q_PROPERTY(QColor whiteKeyTextColor READ whiteKeyTextColor WRITE setWhiteKeyTextColor NOTIFY whiteKeyTextColorChanged)
        Q_PROPERTY(QColor blackKeyTextColor READ blackKeyTextColor WRITE setBlackKeyTextColor NOTIFY blackKeyTextColorChanged)

    public:
        explicit ClavierColorSchema(QObject *parent = nullptr);
        ~ClavierColorSchema() override;

        QColor whiteKeyColor() const;
        void setWhiteKeyColor(const QColor &color);

        QColor blackKeyColor() const;
        void setBlackKeyColor(const QColor &color);

        QColor whiteKeyTextColor() const;
        void setWhiteKeyTextColor(const QColor &color);

        QColor blackKeyTextColor() const;
        void setBlackKeyTextColor(const QColor &color);

    Q_SIGNALS:
        void whiteKeyColorChanged();
        void blackKeyColorChanged();
        void whiteKeyTextColorChanged();
        void blackKeyTextColorChanged();

    private:
        QScopedPointer<ClavierColorSchemaPrivate> d_ptr;
    };

}

#endif // DIFFSCOPE_COREPLUGIN_CLAVIERCOLORSCHEMA_H
