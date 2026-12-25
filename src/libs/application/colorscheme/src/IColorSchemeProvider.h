// SPDX-FileCopyrightText: Team OpenVPI
// SPDX-License-Identifier: LGPL-3.0-or-later

#ifndef DIFFSCOPE_COLORSCHEME_ICOLORSCHEMEPROVIDER_H
#define DIFFSCOPE_COLORSCHEME_ICOLORSCHEMEPROVIDER_H

#include <QList>
#include <QObject>
#include <QScopedPointer>
#include <QString>

#include <colorscheme/ColorSchemeEntry.h>
#include <colorscheme/ColorSchemeSnapshot.h>
#include <colorscheme/colorschemeglobal.h>

namespace ColorScheme {

    class IColorSchemeProviderPrivate;

    class COLORSCHEME_EXPORT IColorSchemeProvider : public QObject {
        Q_OBJECT
        Q_DECLARE_PRIVATE(IColorSchemeProvider)
    public:
        explicit IColorSchemeProvider(QObject *parent = nullptr);
        ~IColorSchemeProvider() override;

        virtual QString providerId() const = 0;
        virtual QList<ColorSchemeEntry> entries() const = 0;
        virtual void apply(const ColorSchemeSnapshot &snapshot) = 0;

    protected:
        QScopedPointer<IColorSchemeProviderPrivate> d_ptr;
    };

}

#endif // DIFFSCOPE_COLORSCHEME_ICOLORSCHEMEPROVIDER_H
