// SPDX-FileCopyrightText: Team OpenVPI
// SPDX-License-Identifier: LGPL-3.0-or-later

#ifndef DIFFSCOPE_COLORSCHEME_COLORSCHEMEMANAGER_P_H
#define DIFFSCOPE_COLORSCHEME_COLORSCHEMEMANAGER_P_H

#include <colorscheme/ColorSchemeManager.h>

#include <optional>

#include <QHash>
#include <QList>
#include <QStringList>

#include <colorscheme/private/ColorSchemeEvaluator_p.h>

namespace ColorScheme {

    class ColorSchemeManagerPrivate {
        Q_DECLARE_PUBLIC(ColorSchemeManager)
    public:
        explicit ColorSchemeManagerPrivate(ColorSchemeManager *q);

        void rebuildEntries();
        QHash<QString, RawSchemeDocument> allPresetDocuments() const;
        Appearance resolveAppearance(const QString &presetId, const QHash<QString, RawSchemeDocument> &allDocs) const;
        QString defaultFallbackPresetId() const;
        QString generateUniqueUserPresetId(const QString &preferredId) const;
        QString generateUniqueUserPresetFilePath(const QString &baseName) const;
        bool writeUserPreset(RawSchemeDocument &doc, QString *errorMessage) const;
        bool storeUserPreset(RawSchemeDocument doc, QString *savedPresetId, QString *errorMessage);
        bool buildExportDocument(
            const QString &presetId,
            bool includeRuntimeOverride,
            RawSchemeDocument *outDoc,
            QString *errorMessage) const;

        ColorSchemeManager *q_ptr = nullptr;
        QList<IColorSchemeProvider *> providers;
        QList<ColorSchemeEntry> entries;
        QHash<QString, ColorSchemeEntry> entryById;

        QStringList builtInPresetOrder;
        QHash<QString, RawSchemeDocument> builtInPresets;
        QHash<QString, QList<RawSchemeDocument>> fragments;
        QStringList userPresetOrder;
        QHash<QString, RawSchemeDocument> userPresets;
        std::optional<QHash<QString, RawSchemeDocument>> originalUserPresets;

        QString userPresetsDirectory;
        QString currentPresetId;
        QHash<QString, QString> overrideVariables;
        QHash<QString, QString> overrideValues;
        ColorSchemeSnapshot currentSnapshot;
    };

}

#endif // DIFFSCOPE_COLORSCHEME_COLORSCHEMEMANAGER_P_H
