// SPDX-FileCopyrightText: Team OpenVPI
// SPDX-License-Identifier: LGPL-3.0-or-later

#ifndef DIFFSCOPE_BATCHPROCESS_BATCHPROCESSCOLORSCHEMEPROVIDER_H
#define DIFFSCOPE_BATCHPROCESS_BATCHPROCESSCOLORSCHEMEPROVIDER_H

#include <colorscheme/IColorSchemeProvider.h>

namespace BatchProcess::Internal {

    class BatchProcessColorSchemeProvider : public ColorScheme::IColorSchemeProvider {
        Q_OBJECT
    public:
        explicit BatchProcessColorSchemeProvider(QObject *parent = nullptr);
        ~BatchProcessColorSchemeProvider() override;

        QString providerId() const override;
        QList<ColorScheme::ColorSchemeEntry> entries() const override;
        void apply(const ColorScheme::ColorSchemeSnapshot &snapshot) override;
    };

}

#endif // DIFFSCOPE_BATCHPROCESS_BATCHPROCESSCOLORSCHEMEPROVIDER_H
