// SPDX-FileCopyrightText: Team OpenVPI
// SPDX-License-Identifier: LGPL-3.0-or-later

#ifndef DIFFSCOPE_AUDIO_AUDIOCOLORSCHEMEPROVIDER_H
#define DIFFSCOPE_AUDIO_AUDIOCOLORSCHEMEPROVIDER_H

#include <colorscheme/IColorSchemeProvider.h>

namespace Audio::Internal {

    class AudioColorSchemeProvider : public ColorScheme::IColorSchemeProvider {
        Q_OBJECT
    public:
        explicit AudioColorSchemeProvider(QObject *parent = nullptr);
        ~AudioColorSchemeProvider() override;

        QString providerId() const override;
        QList<ColorScheme::ColorSchemeEntry> entries() const override;
        void apply(const ColorScheme::ColorSchemeSnapshot &snapshot) override;
    };

}

#endif // DIFFSCOPE_AUDIO_AUDIOCOLORSCHEMEPROVIDER_H
