// SPDX-FileCopyrightText: Team OpenVPI
// SPDX-License-Identifier: LGPL-3.0-or-later

#ifndef DIFFSCOPE_COLORSCHEME_COLORSCHEMEPRESETINFO_H
#define DIFFSCOPE_COLORSCHEME_COLORSCHEMEPRESETINFO_H

#include <QMetaObject>
#include <QSharedDataPointer>
#include <QString>
#include <qqmlintegration.h>

#include <colorscheme/ColorSchemeTypes.h>
#include <colorscheme/colorschemeglobal.h>

namespace ColorScheme {

    class ColorSchemePresetInfoData;

    class COLORSCHEME_EXPORT ColorSchemePresetInfo {
        Q_GADGET
        QML_VALUE_TYPE(colorSchemePresetInfo)
        Q_PROPERTY(QString id READ id CONSTANT)
        Q_PROPERTY(QString name READ name CONSTANT)
        Q_PROPERTY(ColorScheme::Appearance appearance READ appearance CONSTANT)
        Q_PROPERTY(bool builtIn READ isBuiltIn CONSTANT)
        Q_PROPERTY(QString filePath READ filePath CONSTANT)
        Q_PROPERTY(bool valid READ isValid CONSTANT)
    public:
        ColorSchemePresetInfo();
        ColorSchemePresetInfo(
            const QString &id,
            const QString &name,
            Appearance appearance,
            bool builtIn,
            const QString &filePath);
        ColorSchemePresetInfo(const ColorSchemePresetInfo &other);
        ColorSchemePresetInfo(ColorSchemePresetInfo &&other) noexcept;
        ~ColorSchemePresetInfo();

        ColorSchemePresetInfo &operator=(const ColorSchemePresetInfo &other);
        ColorSchemePresetInfo &operator=(ColorSchemePresetInfo &&other) noexcept;

        bool isValid() const;
        QString id() const;
        QString name() const;
        Appearance appearance() const;
        bool isBuiltIn() const;
        QString filePath() const;

        bool operator==(const ColorSchemePresetInfo &other) const;

    private:
        QSharedDataPointer<ColorSchemePresetInfoData> d;
    };

}

#endif // DIFFSCOPE_COLORSCHEME_COLORSCHEMEPRESETINFO_H
