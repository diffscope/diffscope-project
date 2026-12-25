// SPDX-FileCopyrightText: Team OpenVPI
// SPDX-License-Identifier: LGPL-3.0-or-later

#ifndef DIFFSCOPE_VISUALEDITOR_VISUALEDITORCOLORSCHEMEPROVIDER_H
#define DIFFSCOPE_VISUALEDITOR_VISUALEDITORCOLORSCHEMEPROVIDER_H

#include <colorscheme/IColorSchemeProvider.h>

namespace VisualEditor::Internal {

    class VisualEditorColorSchemeProvider : public ColorScheme::IColorSchemeProvider {
        Q_OBJECT
    public:
        explicit VisualEditorColorSchemeProvider(QObject *parent = nullptr);
        ~VisualEditorColorSchemeProvider() override;

        QString providerId() const override;
        QList<ColorScheme::ColorSchemeEntry> entries() const override;
        void apply(const ColorScheme::ColorSchemeSnapshot &snapshot) override;
    };

}

#endif // DIFFSCOPE_VISUALEDITOR_VISUALEDITORCOLORSCHEMEPROVIDER_H
