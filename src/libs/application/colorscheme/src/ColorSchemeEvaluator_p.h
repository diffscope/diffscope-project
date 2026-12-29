// SPDX-FileCopyrightText: Team OpenVPI
// SPDX-License-Identifier: LGPL-3.0-or-later

#ifndef DIFFSCOPE_COLORSCHEME_COLORSCHEMEEVALUATOR_P_H
#define DIFFSCOPE_COLORSCHEME_COLORSCHEMEEVALUATOR_P_H

#include <optional>

#include <QByteArray>
#include <QHash>
#include <QJsonObject>
#include <QList>
#include <QString>

#include <colorscheme/ColorSchemeDiagnostic.h>
#include <colorscheme/ColorSchemeEntry.h>
#include <colorscheme/ColorSchemeSnapshot.h>
#include <colorscheme/ColorSchemeTypes.h>

namespace ColorScheme {

    struct RawSchemeDocument {
        QString id;
        QString name;
        std::optional<Appearance> appearance;
        QString extends;
        QHash<QString, QString> variables;
        QHash<QString, QString> values;
        QString filePath;
        bool builtIn = false;

        bool operator==(const RawSchemeDocument &) const = default;
    };

    class ColorSchemeEvaluator {
    public:
        static bool parseSchemeDocumentFromJson(
            const QByteArray &jsonData,
            const QString &sourceName,
            RawSchemeDocument *outDoc,
            QList<ColorSchemeDiagnostic> *diagnostics = nullptr,
            bool requireMetadata = true);

        static bool parseSchemeDocumentFromJson(
            const QJsonObject &root,
            const QString &sourceName,
            RawSchemeDocument *outDoc,
            QList<ColorSchemeDiagnostic> *diagnostics,
            bool requireMetadata);

        static QJsonObject serializeSchemeDocumentToJson(const RawSchemeDocument &doc);

        static ColorSchemeSnapshot evaluate(
            const QString &targetPresetId,
            const QHash<QString, RawSchemeDocument> &presets,
            const QHash<QString, QList<RawSchemeDocument>> &fragments,
            const QList<ColorSchemeEntry> &registeredEntries,
            const QHash<QString, QString> &overrideVariables = {},
            const QHash<QString, QString> &overrideValues = {});
    };

}

#endif // DIFFSCOPE_COLORSCHEME_COLORSCHEMEEVALUATOR_P_H
