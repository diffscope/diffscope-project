// SPDX-FileCopyrightText: Team OpenVPI
// SPDX-License-Identifier: LGPL-3.0-or-later

#ifndef DIFFSCOPE_COLORSCHEME_COLORSCHEMEMANAGER_H
#define DIFFSCOPE_COLORSCHEME_COLORSCHEMEMANAGER_H

#include <QHash>
#include <QJsonObject>
#include <QList>
#include <QObject>
#include <QScopedPointer>
#include <QString>
#include <QStringList>
#include <qqmlintegration.h>

#include <colorscheme/ColorSchemeEntry.h>
#include <colorscheme/ColorSchemePresetInfo.h>
#include <colorscheme/ColorSchemeSnapshot.h>
#include <colorscheme/colorschemeglobal.h>

namespace ColorScheme {

    class ColorSchemeManagerPrivate;
    class IColorSchemeProvider;

    class COLORSCHEME_EXPORT ColorSchemeManager : public QObject {
        Q_OBJECT
        QML_ANONYMOUS
        Q_DECLARE_PRIVATE(ColorSchemeManager)
        Q_PROPERTY(QString currentPresetId READ currentPresetId WRITE setCurrentPresetId NOTIFY currentPresetChanged)
        Q_PROPERTY(QList<ColorScheme::ColorSchemePresetInfo> presets READ presets NOTIFY presetsChanged)
        Q_PROPERTY(QString userPresetsDirectory READ userPresetsDirectory WRITE setUserPresetsDirectory NOTIFY userPresetsDirectoryChanged)
        Q_PROPERTY(bool hasRuntimeOverride READ hasRuntimeOverride NOTIFY runtimeOverrideChanged)
    public:
        explicit ColorSchemeManager(QObject *parent = nullptr);
        ~ColorSchemeManager() override;

        bool registerProvider(IColorSchemeProvider *provider);
        void unregisterProvider(IColorSchemeProvider *provider);
        QList<IColorSchemeProvider *> providers() const;

        bool registerBuiltInPreset(const QString &presetId, const QString &jsonFilePath);
        bool registerPresetFragment(const QString &presetId, const QString &jsonFilePath);

        QString userPresetsDirectory() const;
        void setUserPresetsDirectory(const QString &directoryPath);
        Q_INVOKABLE void reloadUserPresets();
        void reloadUserPresets(QStringList order);
        QStringList userPresetOrder() const;
        ColorSchemeManager *createPresetDraft(QObject *parent) const;
        bool commitPresetDraft(ColorSchemeManager *draft, QString *errorMessage);

        QList<ColorSchemePresetInfo> presets() const;
        Q_INVOKABLE ColorScheme::ColorSchemePresetInfo presetInfo(const QString &presetId) const;
        Q_INVOKABLE bool hasPreset(const QString &presetId) const;

        QString currentPresetId() const;
        void setCurrentPresetId(const QString &presetId);

        void setRuntimeOverride(
            const QHash<QString, QString> &variables,
            const QHash<QString, QString> &values);
        void clearRuntimeOverride();
        QHash<QString, QString> runtimeOverrideVariables() const;
        QHash<QString, QString> runtimeOverrideValues() const;
        bool hasRuntimeOverride() const;

        QList<ColorSchemeEntry> entries() const;
        ColorSchemeEntry entry(const QString &id) const;

        ColorSchemeSnapshot evaluatePreset(
            const QString &presetId,
            const QHash<QString, QString> &overrideVariables = {},
            const QHash<QString, QString> &overrideValues = {}) const;
        ColorSchemeSnapshot evaluateCurrent() const;
        ColorSchemeSnapshot currentSnapshot() const;

        Q_INVOKABLE void apply();

        bool importPresetFromJson(
            const QJsonObject &document,
            QString *importedPresetId = nullptr,
            QString *errorMessage = nullptr);
        QJsonObject exportPresetToJson(
            const QString &presetId,
            QString *errorMessage = nullptr,
            bool includeRuntimeOverride = false) const;
        bool importPresetFromFile(
            const QString &filePath,
            QString *importedPresetId = nullptr,
            QString *errorMessage = nullptr);
        bool exportPresetToFile(
            const QString &presetId,
            const QString &filePath,
            QString *errorMessage = nullptr,
            bool includeRuntimeOverride = false) const;
        bool saveUserPreset(
            const QString &sourcePresetId,
            const QString &name,
            bool includeRuntimeOverride = false,
            QString *savedPresetId = nullptr,
            QString *errorMessage = nullptr);
        bool saveUserPreset(
            const QString &sourcePresetId,
            const QString &name,
            const QHash<QString, QString> &overrideVariables,
            const QHash<QString, QString> &overrideValues,
            QString *savedPresetId,
            QString *errorMessage);
        bool renameUserPreset(
            const QString &presetId,
            const QString &newName,
            QString *errorMessage = nullptr);
        bool removeUserPreset(
            const QString &presetId,
            QString *errorMessage = nullptr);

    Q_SIGNALS:
        void presetsChanged();
        void currentPresetChanged();
        void userPresetsDirectoryChanged();
        void runtimeOverrideChanged();
        void applied();

    private:
        QScopedPointer<ColorSchemeManagerPrivate> d_ptr;
    };

}

#endif // DIFFSCOPE_COLORSCHEME_COLORSCHEMEMANAGER_H
