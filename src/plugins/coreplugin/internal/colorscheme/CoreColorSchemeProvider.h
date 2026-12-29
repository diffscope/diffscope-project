// SPDX-FileCopyrightText: Team OpenVPI
// SPDX-License-Identifier: Apache-2.0

#ifndef DIFFSCOPE_COREPLUGIN_CORECOLORSCHEMEPROVIDER_H
#define DIFFSCOPE_COREPLUGIN_CORECOLORSCHEMEPROVIDER_H

#include <QHash>
#include <QVariantMap>

#include <colorscheme/IColorSchemeProvider.h>

namespace ColorScheme {
    class ColorSchemeManager;
}

namespace Core::Internal {

    class CoreColorSchemeProvider : public ColorScheme::IColorSchemeProvider {
        Q_OBJECT
    public:
        explicit CoreColorSchemeProvider(QObject *parent = nullptr);
        ~CoreColorSchemeProvider() override;

        QString providerId() const override;
        QList<ColorScheme::ColorSchemeEntry> entries() const override;
        void apply(const ColorScheme::ColorSchemeSnapshot &snapshot) override;

        struct AccentOverrides {
            QHash<QString, QString> variables;
            QHash<QString, QString> values;
        };

        static AccentOverrides accentOverrides(const ColorScheme::ColorSchemeSnapshot &snapshot, int index);
        static QVariantMap schemePreview(const ColorScheme::ColorSchemeSnapshot &snapshot);
        static QVariantList trackColors(const ColorScheme::ColorSchemeSnapshot &snapshot);

        static void loadPersistedState(ColorScheme::ColorSchemeManager *manager);
        static void savePersistedState(const ColorScheme::ColorSchemeManager *manager);
    };

}

#endif // DIFFSCOPE_COREPLUGIN_CORECOLORSCHEMEPROVIDER_H
