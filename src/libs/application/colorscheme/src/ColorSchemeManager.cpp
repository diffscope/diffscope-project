// SPDX-FileCopyrightText: Team OpenVPI
// SPDX-License-Identifier: LGPL-3.0-or-later

#include "ColorSchemeManager.h"
#include "ColorSchemeManager_p.h"

#include <utility>

#include <QDebug>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QJsonDocument>
#include <QJsonObject>
#include <QSaveFile>
#include <QScopeGuard>
#include <QSet>
#include <QUuid>

#include <colorscheme/IColorSchemeProvider.h>

namespace ColorScheme {

    namespace {

        QString sanitizeFileStem(const QString &text) {
            QString stem;
            stem.reserve(text.size());
            for (const QChar ch : text) {
                if (ch.isLetterOrNumber() || ch == u'-' || ch == u'_') {
                    stem.append(ch.toLower());
                } else if (ch == u' ' || ch == u'.') {
                    if (!stem.isEmpty() && stem.back() != u'-') {
                        stem.append(u'-');
                    }
                }
            }
            while (stem.endsWith(u'-')) {
                stem.chop(1);
            }
            return stem.isEmpty() ? QStringLiteral("color-scheme") : stem;
        }

        bool readFile(const QString &filePath, QByteArray *bytes, QString *errorMessage) {
            QFile file(filePath);
            if (file.open(QIODevice::ReadOnly)) {
                *bytes = file.readAll();
                if (file.error() == QFileDevice::NoError) {
                    return true;
                }
            }
            if (errorMessage) {
                *errorMessage = ColorSchemeManager::tr("Failed to read '%1'. %2").arg(filePath, file.errorString());
            }
            return false;
        }

        bool writeFile(const QString &filePath, const QByteArray &payload, QString *errorMessage) {
            QSaveFile outFile(filePath);
            if (!outFile.open(QIODevice::WriteOnly)) {
                if (errorMessage) {
                    *errorMessage = QStringLiteral("Failed to write '%1': %2").arg(filePath, outFile.errorString());
                }
                return false;
            }
            if (outFile.write(payload) != payload.size() || !outFile.commit()) {
                if (errorMessage) {
                    *errorMessage = QStringLiteral("Failed to save '%1': %2").arg(filePath, outFile.errorString());
                }
                return false;
            }
            return true;
        }

        bool removeDocument(const QString &filePath, QString *errorMessage) {
            if (QFile::remove(filePath)) {
                return true;
            }
            if (errorMessage) {
                *errorMessage = QStringLiteral("Failed to remove '%1'").arg(filePath);
            }
            return false;
        }

        bool loadJsonDocumentFromFile(
            const QString &filePath,
            RawSchemeDocument *outDoc,
            QList<ColorSchemeDiagnostic> *diagnostics,
            QString *errorMessage,
            bool requireMetadata) {
            QByteArray bytes;
            if (!readFile(filePath, &bytes, errorMessage)) {
                return false;
            }
            if (!ColorSchemeEvaluator::parseSchemeDocumentFromJson(bytes, filePath, outDoc, diagnostics, requireMetadata)) {
                if (errorMessage && diagnostics && !diagnostics->isEmpty()) {
                    *errorMessage = diagnostics->first().toString();
                } else if (errorMessage) {
                    *errorMessage = QStringLiteral("Invalid color scheme JSON in '%1'").arg(filePath);
                }
                return false;
            }
            outDoc->filePath = filePath;
            return true;
        }

    }

    ColorSchemeManagerPrivate::ColorSchemeManagerPrivate(ColorSchemeManager *q)
        : q_ptr(q) {
    }

    void ColorSchemeManagerPrivate::rebuildEntries() {
        entries.clear();
        entryById.clear();
        for (IColorSchemeProvider *provider : std::as_const(providers)) {
            const auto providerEntries = provider->entries();
            for (const ColorSchemeEntry &entry : providerEntries) {
                if (!entry.isValid()) {
                    qWarning() << "ColorSchemeManager: skipping invalid entry from provider" << provider->providerId();
                    continue;
                }
                if (entryById.contains(entry.id())) {
                    qWarning() << "ColorSchemeManager: duplicate entry ID" << entry.id() << "from provider" << provider->providerId();
                    continue;
                }
                entries.append(entry);
                entryById.insert(entry.id(), entry);
            }
        }
    }

    QHash<QString, RawSchemeDocument> ColorSchemeManagerPrivate::allPresetDocuments() const {
        QHash<QString, RawSchemeDocument> all = builtInPresets;
        for (auto it = userPresets.constBegin(); it != userPresets.constEnd(); ++it) {
            if (!all.contains(it.key())) {
                all.insert(it.key(), it.value());
            }
        }
        return all;
    }

    Appearance ColorSchemeManagerPrivate::resolveAppearance(
        const QString &presetId,
        const QHash<QString, RawSchemeDocument> &allDocs) const {
        QSet<QString> visited;
        QString cursor = presetId;
        while (!cursor.isEmpty() && !visited.contains(cursor)) {
            visited.insert(cursor);
            const auto it = allDocs.constFind(cursor);
            if (it == allDocs.constEnd()) {
                break;
            }
            if (it->appearance.has_value()) {
                return *it->appearance;
            }
            cursor = it->extends;
        }
        return Appearance::Dark;
    }

    QString ColorSchemeManagerPrivate::defaultFallbackPresetId() const {
        if (builtInPresets.contains(QStringLiteral("dark"))) {
            return QStringLiteral("dark");
        }
        if (!builtInPresetOrder.isEmpty()) {
            return builtInPresetOrder.first();
        }
        if (!userPresetOrder.isEmpty()) {
            return userPresetOrder.first();
        }
        return {};
    }

    QString ColorSchemeManagerPrivate::generateUniqueUserPresetId(const QString &preferredId) const {
        const QHash<QString, RawSchemeDocument> all = allPresetDocuments();
        if (!preferredId.isEmpty() && !all.contains(preferredId)) {
            return preferredId;
        }
        for (int attempt = 0; attempt < 64; ++attempt) {
            const QString candidate = QStringLiteral("user:%1").arg(
                QUuid::createUuid().toString(QUuid::WithoutBraces));
            if (!all.contains(candidate)) {
                return candidate;
            }
        }
        return QStringLiteral("user:%1").arg(QUuid::createUuid().toString(QUuid::WithoutBraces));
    }

    QString ColorSchemeManagerPrivate::generateUniqueUserPresetFilePath(const QString &baseName) const {
        const QDir dir(userPresetsDirectory);
        const QString stem = sanitizeFileStem(baseName);
        QString candidate = dir.filePath(stem + QStringLiteral(".json"));
        int suffix = 2;
        while (QFileInfo::exists(candidate)) {
            candidate = dir.filePath(QStringLiteral("%1-%2.json").arg(stem).arg(suffix));
            ++suffix;
        }
        return candidate;
    }

    bool ColorSchemeManagerPrivate::writeUserPreset(RawSchemeDocument &doc, QString *errorMessage) const {
        if (userPresetsDirectory.isEmpty()) {
            if (errorMessage) {
                *errorMessage = QStringLiteral("User presets directory is not configured");
            }
            return false;
        }
        const QDir dir(userPresetsDirectory);
        if (!dir.exists() && !dir.mkpath(QStringLiteral("."))) {
            if (errorMessage) {
                *errorMessage = QStringLiteral("Failed to create user presets directory '%1'").arg(userPresetsDirectory);
            }
            return false;
        }

        if (doc.filePath.isEmpty()) {
            doc.filePath = generateUniqueUserPresetFilePath(doc.name);
        }
        return writeFile(doc.filePath, QJsonDocument(ColorSchemeEvaluator::serializeSchemeDocumentToJson(doc)).toJson(), errorMessage);
    }

    bool ColorSchemeManagerPrivate::storeUserPreset(RawSchemeDocument doc, QString *savedPresetId, QString *errorMessage) {
        Q_Q(ColorSchemeManager);
        const QString id = doc.id;
        doc.builtIn = false;
        doc.filePath = userPresets.value(id).filePath;
        if (!originalUserPresets && !writeUserPreset(doc, errorMessage)) {
            return false;
        }
        if (!userPresets.contains(id)) {
            userPresetOrder.append(id);
        }
        userPresets.insert(id, std::move(doc));
        if (savedPresetId) {
            *savedPresetId = id;
        }
        Q_EMIT q->presetsChanged();
        return true;
    }

    bool ColorSchemeManagerPrivate::buildExportDocument(
        const QString &presetId,
        bool includeRuntimeOverride,
        RawSchemeDocument *outDoc,
        QString *errorMessage) const {
        const QHash<QString, RawSchemeDocument> allDocs = allPresetDocuments();
        const auto it = allDocs.constFind(presetId);
        if (it == allDocs.constEnd()) {
            if (errorMessage) {
                *errorMessage = QStringLiteral("Preset '%1' was not found").arg(presetId);
            }
            return false;
        }

        RawSchemeDocument exportDoc = *it;
        if (exportDoc.builtIn) {
            const auto fragIt = fragments.constFind(exportDoc.id);
            if (fragIt != fragments.constEnd()) {
                for (const RawSchemeDocument &fragment : *fragIt) {
                    for (auto vit = fragment.variables.constBegin(); vit != fragment.variables.constEnd(); ++vit) {
                        exportDoc.variables.insert(vit.key(), vit.value());
                    }
                    for (auto valIt = fragment.values.constBegin(); valIt != fragment.values.constEnd(); ++valIt) {
                        exportDoc.values.insert(valIt.key(), valIt.value());
                    }
                }
            }
        }
        if (includeRuntimeOverride && presetId == currentPresetId) {
            for (auto vit = overrideVariables.constBegin(); vit != overrideVariables.constEnd(); ++vit) {
                exportDoc.variables.insert(vit.key(), vit.value());
            }
            for (auto valIt = overrideValues.constBegin(); valIt != overrideValues.constEnd(); ++valIt) {
                exportDoc.values.insert(valIt.key(), valIt.value());
            }
        }
        *outDoc = std::move(exportDoc);
        return true;
    }

    ColorSchemeManager::ColorSchemeManager(QObject *parent)
        : QObject(parent), d_ptr(new ColorSchemeManagerPrivate(this)) {
    }

    ColorSchemeManager::~ColorSchemeManager() = default;

    bool ColorSchemeManager::registerProvider(IColorSchemeProvider *provider) {
        Q_D(ColorSchemeManager);
        if (!provider) {
            return false;
        }
        const QString id = provider->providerId();
        if (id.isEmpty()) {
            qWarning() << "ColorSchemeManager: provider must have a non-empty providerId";
            return false;
        }
        for (IColorSchemeProvider *existing : std::as_const(d->providers)) {
            if (existing == provider || existing->providerId() == id) {
                qWarning() << "ColorSchemeManager: duplicate provider ID" << id;
                return false;
            }
        }
        d->providers.append(provider);
        connect(provider, &QObject::destroyed, this, [this, provider]() {
            unregisterProvider(provider);
        });
        d->rebuildEntries();
        return true;
    }

    void ColorSchemeManager::unregisterProvider(IColorSchemeProvider *provider) {
        Q_D(ColorSchemeManager);
        if (!provider) {
            return;
        }
        if (d->providers.removeOne(provider)) {
            disconnect(provider, nullptr, this, nullptr);
            d->rebuildEntries();
        }
    }

    QList<IColorSchemeProvider *> ColorSchemeManager::providers() const {
        Q_D(const ColorSchemeManager);
        return d->providers;
    }

    bool ColorSchemeManager::registerBuiltInPreset(const QString &presetId, const QString &jsonFilePath) {
        Q_D(ColorSchemeManager);
        if (presetId.isEmpty()) {
            return false;
        }
        RawSchemeDocument doc;
        QList<ColorSchemeDiagnostic> diagnostics;
        QString errorMessage;
        if (!loadJsonDocumentFromFile(jsonFilePath, &doc, &diagnostics, &errorMessage, true)) {
            qWarning() << "ColorSchemeManager: failed to register built-in preset" << presetId << ":" << errorMessage;
            return false;
        }
        doc.id = presetId;
        doc.builtIn = true;
        if (!d->builtInPresets.contains(presetId)) {
            d->builtInPresetOrder.append(presetId);
        }
        d->builtInPresets.insert(presetId, std::move(doc));
        if (d->currentPresetId.isEmpty()) {
            d->currentPresetId = presetId;
            Q_EMIT currentPresetChanged();
        }
        Q_EMIT presetsChanged();
        return true;
    }

    bool ColorSchemeManager::registerPresetFragment(const QString &presetId, const QString &jsonFilePath) {
        Q_D(ColorSchemeManager);
        if (presetId.isEmpty()) {
            return false;
        }
        RawSchemeDocument doc;
        QList<ColorSchemeDiagnostic> diagnostics;
        QString errorMessage;
        if (!loadJsonDocumentFromFile(jsonFilePath, &doc, &diagnostics, &errorMessage, false)) {
            qWarning() << "ColorSchemeManager: failed to register preset fragment for" << presetId << ":" << errorMessage;
            return false;
        }
        doc.id = presetId;
        doc.builtIn = true;
        d->fragments[presetId].append(std::move(doc));
        return true;
    }

    QString ColorSchemeManager::userPresetsDirectory() const {
        Q_D(const ColorSchemeManager);
        return d->userPresetsDirectory;
    }

    void ColorSchemeManager::setUserPresetsDirectory(const QString &directoryPath) {
        Q_D(ColorSchemeManager);
        if (d->userPresetsDirectory == directoryPath) {
            return;
        }
        d->userPresetsDirectory = directoryPath;
        Q_EMIT userPresetsDirectoryChanged();
        reloadUserPresets({});
    }

    void ColorSchemeManager::reloadUserPresets() {
        reloadUserPresets(userPresetOrder());
    }

    void ColorSchemeManager::reloadUserPresets(QStringList order) {
        Q_D(ColorSchemeManager);
        d->userPresets.clear();
        if (!d->userPresetsDirectory.isEmpty()) {
            const QDir dir(d->userPresetsDirectory);
            if (dir.exists()) {
                const QFileInfoList files = dir.entryInfoList(
                    {QStringLiteral("*.json")},
                    QDir::Files | QDir::Readable,
                    QDir::Name);
                for (const QFileInfo &fileInfo : files) {
                    RawSchemeDocument doc;
                    QList<ColorSchemeDiagnostic> diagnostics;
                    QString errorMessage;
                    if (!loadJsonDocumentFromFile(fileInfo.absoluteFilePath(), &doc, &diagnostics, &errorMessage, true)) {
                        qWarning() << "ColorSchemeManager: skipping user preset" << fileInfo.absoluteFilePath() << ":" << errorMessage;
                        continue;
                    }
                    if (doc.id.isEmpty()) {
                        doc.id = QStringLiteral("user:%1").arg(fileInfo.completeBaseName());
                    }
                    if (d->builtInPresets.contains(doc.id) || d->userPresets.contains(doc.id)) {
                        qWarning() << "ColorSchemeManager: skipping user preset with conflicting ID" << doc.id << "from" << fileInfo.absoluteFilePath();
                        continue;
                    }
                    doc.builtIn = false;
                    order.append(doc.id);
                    d->userPresets.insert(doc.id, std::move(doc));
                }
            }
        }
        order.removeDuplicates();
        order.removeIf([d](const QString &id) {
            return !d->userPresets.contains(id);
        });
        d->userPresetOrder = std::move(order);
        Q_EMIT presetsChanged();
    }

    QStringList ColorSchemeManager::userPresetOrder() const {
        Q_D(const ColorSchemeManager);
        return d->userPresetOrder;
    }

    ColorSchemeManager *ColorSchemeManager::createPresetDraft(QObject *parent) const {
        Q_D(const ColorSchemeManager);
        auto *draft = new ColorSchemeManager(parent);
        auto *data = draft->d_func();
        data->entries = d->entries;
        data->entryById = d->entryById;
        data->builtInPresetOrder = d->builtInPresetOrder;
        data->builtInPresets = d->builtInPresets;
        data->fragments = d->fragments;
        data->currentPresetId = d->currentPresetId;
        data->overrideVariables = d->overrideVariables;
        data->overrideValues = d->overrideValues;
        data->userPresetsDirectory = d->userPresetsDirectory;
        draft->reloadUserPresets(d->userPresetOrder);
        if (!draft->hasPreset(data->currentPresetId)) {
            data->currentPresetId = data->defaultFallbackPresetId();
            draft->clearRuntimeOverride();
        }
        data->originalUserPresets = data->userPresets;
        return draft;
    }

    bool ColorSchemeManager::commitPresetDraft(ColorSchemeManager *draft, QString *errorMessage) {
        Q_D(ColorSchemeManager);
        auto *data = draft->d_func();
        Q_ASSERT(data->originalUserPresets && data->userPresetsDirectory == d->userPresetsDirectory);
        const auto &originals = *data->originalUserPresets;
        QHash<QString, QByteArray> backups;
        QStringList created;
        auto rollback = qScopeGuard([&] {
            QString error;
            for (const auto &path : std::as_const(created)) {
                if (!removeDocument(path, &error)) {
                    qWarning().noquote() << error;
                }
            }
            for (auto it = backups.cbegin(); it != backups.cend(); ++it) {
                if (!writeFile(it.key(), it.value(), &error)) {
                    qWarning().noquote() << error;
                }
            }
        });

        auto presets = data->userPresets;
        for (const auto &id : std::as_const(data->userPresetOrder)) {
            if (originals.contains(id)) {
                continue;
            }
            auto &doc = presets[id];
            if (!d->writeUserPreset(doc, errorMessage)) {
                return false;
            }
            created.append(doc.filePath);
        }
        for (const auto &original : originals) {
            auto it = presets.find(original.id);
            if (it != presets.end() && *it == original) {
                continue;
            }
            QByteArray bytes;
            if (!readFile(original.filePath, &bytes, errorMessage)) {
                return false;
            }
            if (it == presets.end()) {
                if (!removeDocument(original.filePath, errorMessage)) {
                    return false;
                }
            } else {
                it->filePath = original.filePath;
                if (!d->writeUserPreset(*it, errorMessage)) {
                    return false;
                }
            }
            backups.insert(original.filePath, std::move(bytes));
        }
        rollback.dismiss();
        data->userPresets = std::move(presets);
        data->originalUserPresets = data->userPresets;
        if (d->userPresetOrder != data->userPresetOrder || d->userPresets != data->userPresets) {
            d->userPresetOrder = data->userPresetOrder;
            d->userPresets = data->userPresets;
            Q_EMIT presetsChanged();
        }
        return true;
    }

    QList<ColorSchemePresetInfo> ColorSchemeManager::presets() const {
        Q_D(const ColorSchemeManager);
        const QHash<QString, RawSchemeDocument> allDocs = d->allPresetDocuments();
        QList<ColorSchemePresetInfo> result;
        result.reserve(d->builtInPresetOrder.size() + d->userPresets.size());

        for (const QString &id : d->builtInPresetOrder) {
            const auto it = d->builtInPresets.constFind(id);
            if (it != d->builtInPresets.constEnd()) {
                result.append(ColorSchemePresetInfo(
                    it->id,
                    it->name,
                    d->resolveAppearance(it->id, allDocs),
                    true,
                    it->filePath));
            }
        }

        for (const QString &id : d->userPresetOrder) {
            const auto it = d->userPresets.constFind(id);
            result.append(ColorSchemePresetInfo(
                it->id,
                it->name,
                d->resolveAppearance(it->id, allDocs),
                false,
                it->filePath));
        }
        return result;
    }

    ColorSchemePresetInfo ColorSchemeManager::presetInfo(const QString &presetId) const {
        Q_D(const ColorSchemeManager);
        const QHash<QString, RawSchemeDocument> allDocs = d->allPresetDocuments();
        const auto it = allDocs.constFind(presetId);
        if (it == allDocs.constEnd()) {
            return {};
        }
        return ColorSchemePresetInfo(
            it->id,
            it->name,
            d->resolveAppearance(it->id, allDocs),
            it->builtIn,
            it->filePath);
    }

    bool ColorSchemeManager::hasPreset(const QString &presetId) const {
        Q_D(const ColorSchemeManager);
        return d->builtInPresets.contains(presetId) || d->userPresets.contains(presetId);
    }

    QString ColorSchemeManager::currentPresetId() const {
        Q_D(const ColorSchemeManager);
        return d->currentPresetId;
    }

    void ColorSchemeManager::setCurrentPresetId(const QString &presetId) {
        Q_D(ColorSchemeManager);
        if (d->currentPresetId == presetId) {
            return;
        }
        d->currentPresetId = presetId;
        Q_EMIT currentPresetChanged();
    }

    void ColorSchemeManager::setRuntimeOverride(
        const QHash<QString, QString> &variables,
        const QHash<QString, QString> &values) {
        Q_D(ColorSchemeManager);
        if (d->overrideVariables == variables && d->overrideValues == values) {
            return;
        }
        d->overrideVariables = variables;
        d->overrideValues = values;
        Q_EMIT runtimeOverrideChanged();
    }

    void ColorSchemeManager::clearRuntimeOverride() {
        setRuntimeOverride({}, {});
    }

    QHash<QString, QString> ColorSchemeManager::runtimeOverrideVariables() const {
        Q_D(const ColorSchemeManager);
        return d->overrideVariables;
    }

    QHash<QString, QString> ColorSchemeManager::runtimeOverrideValues() const {
        Q_D(const ColorSchemeManager);
        return d->overrideValues;
    }

    bool ColorSchemeManager::hasRuntimeOverride() const {
        Q_D(const ColorSchemeManager);
        return !d->overrideVariables.isEmpty() || !d->overrideValues.isEmpty();
    }

    QList<ColorSchemeEntry> ColorSchemeManager::entries() const {
        Q_D(const ColorSchemeManager);
        return d->entries;
    }

    ColorSchemeEntry ColorSchemeManager::entry(const QString &id) const {
        Q_D(const ColorSchemeManager);
        return d->entryById.value(id);
    }

    ColorSchemeSnapshot ColorSchemeManager::evaluatePreset(
        const QString &presetId,
        const QHash<QString, QString> &overrideVariables,
        const QHash<QString, QString> &overrideValues) const {
        Q_D(const ColorSchemeManager);
        const QHash<QString, RawSchemeDocument> allDocs = d->allPresetDocuments();
        QString effectiveId = presetId;
        if (!allDocs.contains(effectiveId)) {
            effectiveId = d->defaultFallbackPresetId();
        }
        return ColorSchemeEvaluator::evaluate(
            effectiveId,
            allDocs,
            d->fragments,
            d->entries,
            overrideVariables,
            overrideValues);
    }

    ColorSchemeSnapshot ColorSchemeManager::evaluateCurrent() const {
        Q_D(const ColorSchemeManager);
        return evaluatePreset(d->currentPresetId, d->overrideVariables, d->overrideValues);
    }

    ColorSchemeSnapshot ColorSchemeManager::currentSnapshot() const {
        Q_D(const ColorSchemeManager);
        return d->currentSnapshot;
    }

    void ColorSchemeManager::apply() {
        Q_D(ColorSchemeManager);
        ColorSchemeSnapshot snapshot = evaluateCurrent();
        const auto diagnostics = snapshot.diagnostics();
        for (const ColorSchemeDiagnostic &diag : diagnostics) {
            qWarning().noquote() << "ColorScheme:" << diag.toString();
        }
        d->currentSnapshot = snapshot;
        for (IColorSchemeProvider *provider : std::as_const(d->providers)) {
            provider->apply(snapshot);
        }
        Q_EMIT applied();
    }

    bool ColorSchemeManager::importPresetFromJson(
        const QJsonObject &document,
        QString *importedPresetId,
        QString *errorMessage) {
        Q_D(ColorSchemeManager);
        RawSchemeDocument doc;
        QList<ColorSchemeDiagnostic> diagnostics;
        if (!ColorSchemeEvaluator::parseSchemeDocumentFromJson(document, {}, &doc, &diagnostics, true) || !diagnostics.isEmpty()) {
            if (errorMessage) {
                *errorMessage = diagnostics.first().toString();
            }
            return false;
        }
        doc.id = d->generateUniqueUserPresetId(doc.id);
        return d->storeUserPreset(std::move(doc), importedPresetId, errorMessage);
    }

    QJsonObject ColorSchemeManager::exportPresetToJson(
        const QString &presetId,
        QString *errorMessage,
        bool includeRuntimeOverride) const {
        Q_D(const ColorSchemeManager);
        RawSchemeDocument doc;
        if (!d->buildExportDocument(presetId, includeRuntimeOverride, &doc, errorMessage)) {
            return {};
        }
        return ColorSchemeEvaluator::serializeSchemeDocumentToJson(doc);
    }

    bool ColorSchemeManager::importPresetFromFile(
        const QString &filePath,
        QString *importedPresetId,
        QString *errorMessage) {
        Q_D(ColorSchemeManager);
        RawSchemeDocument doc;
        QList<ColorSchemeDiagnostic> diagnostics;
        if (!loadJsonDocumentFromFile(filePath, &doc, &diagnostics, errorMessage, true)) {
            return false;
        }

        doc.id = d->generateUniqueUserPresetId(doc.id);
        return d->storeUserPreset(std::move(doc), importedPresetId, errorMessage);
    }

    bool ColorSchemeManager::exportPresetToFile(
        const QString &presetId,
        const QString &filePath,
        QString *errorMessage,
        bool includeRuntimeOverride) const {
        const auto document = exportPresetToJson(presetId, errorMessage, includeRuntimeOverride);
        if (document.isEmpty()) {
            return false;
        }
        return writeFile(filePath, QJsonDocument(document).toJson(), errorMessage);
    }

    bool ColorSchemeManager::saveUserPreset(
        const QString &sourcePresetId,
        const QString &name,
        bool includeRuntimeOverride,
        QString *savedPresetId,
        QString *errorMessage) {
        Q_D(ColorSchemeManager);
        if (includeRuntimeOverride && sourcePresetId == d->currentPresetId) {
            return saveUserPreset(sourcePresetId, name, d->overrideVariables, d->overrideValues, savedPresetId, errorMessage);
        }
        return saveUserPreset(sourcePresetId, name, {}, {}, savedPresetId, errorMessage);
    }

    bool ColorSchemeManager::saveUserPreset(
        const QString &sourcePresetId,
        const QString &name,
        const QHash<QString, QString> &overrideVariables,
        const QHash<QString, QString> &overrideValues,
        QString *savedPresetId,
        QString *errorMessage) {
        Q_D(ColorSchemeManager);
        const QString trimmed = name.trimmed();
        if (trimmed.isEmpty()) {
            if (errorMessage) {
                *errorMessage = QStringLiteral("Preset name must not be empty");
            }
            return false;
        }

        RawSchemeDocument doc;
        if (!d->buildExportDocument(sourcePresetId, false, &doc, errorMessage)) {
            return false;
        }
        doc.variables.insert(overrideVariables);
        doc.values.insert(overrideValues);

        doc.name = trimmed;
        doc.id.clear();
        for (const auto &existing : std::as_const(d->userPresets)) {
            if (existing.name == trimmed) {
                doc.id = existing.id;
                break;
            }
        }
        if (doc.id.isEmpty()) {
            doc.id = d->generateUniqueUserPresetId({});
        }
        return d->storeUserPreset(std::move(doc), savedPresetId, errorMessage);
    }

    bool ColorSchemeManager::renameUserPreset(
        const QString &presetId,
        const QString &newName,
        QString *errorMessage) {
        Q_D(ColorSchemeManager);
        const QString trimmed = newName.trimmed();
        if (trimmed.isEmpty()) {
            if (errorMessage) {
                *errorMessage = QStringLiteral("Preset name must not be empty");
            }
            return false;
        }
        if (d->builtInPresets.contains(presetId)) {
            if (errorMessage) {
                *errorMessage = QStringLiteral("Built-in presets cannot be renamed");
            }
            return false;
        }
        auto it = d->userPresets.find(presetId);
        if (it == d->userPresets.end()) {
            if (errorMessage) {
                *errorMessage = QStringLiteral("User preset '%1' was not found").arg(presetId);
            }
            return false;
        }

        for (const auto &existing : std::as_const(d->userPresets)) {
            if (existing.id != presetId && existing.name == trimmed) {
                if (errorMessage) {
                    *errorMessage = tr("A preset with this name already exists.");
                }
                return false;
            }
        }

        RawSchemeDocument updated = *it;
        updated.name = trimmed;
        return d->storeUserPreset(std::move(updated), nullptr, errorMessage);
    }

    bool ColorSchemeManager::removeUserPreset(
        const QString &presetId,
        QString *errorMessage) {
        Q_D(ColorSchemeManager);
        if (d->builtInPresets.contains(presetId)) {
            if (errorMessage) {
                *errorMessage = QStringLiteral("Built-in presets cannot be removed");
            }
            return false;
        }
        const auto it = d->userPresets.constFind(presetId);
        if (it == d->userPresets.constEnd()) {
            if (errorMessage) {
                *errorMessage = QStringLiteral("User preset '%1' was not found").arg(presetId);
            }
            return false;
        }

        if (!d->originalUserPresets && !removeDocument(it->filePath, errorMessage)) {
            return false;
        }

        d->userPresets.remove(presetId);
        d->userPresetOrder.removeOne(presetId);
        if (d->currentPresetId == presetId) {
            setCurrentPresetId(d->defaultFallbackPresetId());
            clearRuntimeOverride();
        }
        Q_EMIT presetsChanged();
        return true;
    }

}
