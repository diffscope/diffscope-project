// SPDX-FileCopyrightText: Team OpenVPI
// SPDX-License-Identifier: LGPL-3.0-or-later

#ifndef DIFFSCOPE_SYNTHVISUALIZER_SYNTHVISUALIZERCOLORSCHEMEPROVIDER_H
#define DIFFSCOPE_SYNTHVISUALIZER_SYNTHVISUALIZERCOLORSCHEMEPROVIDER_H

#include <colorscheme/IColorSchemeProvider.h>

namespace SynthVisualizer::Internal {

    class SynthVisualizerColorSchemeProvider : public ColorScheme::IColorSchemeProvider {
        Q_OBJECT
    public:
        explicit SynthVisualizerColorSchemeProvider(QObject *parent = nullptr);
        ~SynthVisualizerColorSchemeProvider() override;

        QString providerId() const override;
        QList<ColorScheme::ColorSchemeEntry> entries() const override;
        void apply(const ColorScheme::ColorSchemeSnapshot &snapshot) override;
    };

}

#endif // DIFFSCOPE_SYNTHVISUALIZER_SYNTHVISUALIZERCOLORSCHEMEPROVIDER_H
