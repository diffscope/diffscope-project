// SPDX-FileCopyrightText: Team OpenVPI
// SPDX-License-Identifier: LGPL-3.0-or-later

#ifndef DIFFSCOPE_SYNTH_SYNTHCOLORSCHEMEPROVIDER_H
#define DIFFSCOPE_SYNTH_SYNTHCOLORSCHEMEPROVIDER_H

#include <colorscheme/IColorSchemeProvider.h>

namespace Synth::Internal {

    class SynthColorSchemeProvider : public ColorScheme::IColorSchemeProvider {
        Q_OBJECT
    public:
        explicit SynthColorSchemeProvider(QObject *parent = nullptr);
        ~SynthColorSchemeProvider() override;

        QString providerId() const override;
        QList<ColorScheme::ColorSchemeEntry> entries() const override;
        void apply(const ColorScheme::ColorSchemeSnapshot &snapshot) override;
    };

}

#endif // DIFFSCOPE_SYNTH_SYNTHCOLORSCHEMEPROVIDER_H
