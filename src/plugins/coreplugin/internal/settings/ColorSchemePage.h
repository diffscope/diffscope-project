// SPDX-FileCopyrightText: Team OpenVPI
// SPDX-License-Identifier: Apache-2.0

#ifndef DIFFSCOPE_COREPLUGIN_COLORSCHEMEPAGE_H
#define DIFFSCOPE_COREPLUGIN_COLORSCHEMEPAGE_H

#include <QString>
#include <QStringList>
#include <QUrl>
#include <QVariantList>
#include <QVariantMap>
#include <QWindow>

#include <CoreApi/isettingpage.h>

namespace ColorScheme {
    class ColorSchemeManager;
}

namespace Core::Internal {

    class ColorSchemePage : public ISettingPage {
        Q_OBJECT
        Q_PROPERTY(QVariantList presets READ presets NOTIFY presetsChanged)
        Q_PROPERTY(int selectedPresetIndex READ selectedPresetIndex NOTIFY selectedPresetChanged)
        Q_PROPERTY(QStringList accentNames READ accentNames CONSTANT)
    public:
        explicit ColorSchemePage(QObject *parent = nullptr);
        ~ColorSchemePage() override;

        bool matches(const QString &word) override;
        QString sortKeyword() const override;
        QObject *widget() override;
        void beginSetting() override;
        bool accept() override;
        void endSetting() override;

        QVariantList presets() const;
        int selectedPresetIndex() const;
        QStringList accentNames() const;

        Q_INVOKABLE void selectPreset(int index);
        Q_INVOKABLE QVariantMap accentPreview(const QString &presetId, int accentIndex) const;
        Q_INVOKABLE void savePresetAs(QWindow *window, int index, int accentIndex);
        Q_INVOKABLE void renamePreset(QWindow *window, const QString &id, const QString &newName);
        Q_INVOKABLE void removePreset(QWindow *window, const QString &id);
        Q_INVOKABLE void importPreset(QWindow *window, const QUrl &fileUrl);
        Q_INVOKABLE void exportPreset(QWindow *window, const QString &id, const QUrl &fileUrl) const;

    Q_SIGNALS:
        void presetsChanged();
        void selectedPresetChanged();
        void presetAdded();

    private:
        bool widgetMatches(const QString &word);
        bool nameExists(const QString &name) const;
        void selectAddedPreset(const QString &id);
        void syncPresetsModel();

        QObject *m_widget = nullptr;
        ColorScheme::ColorSchemeManager *m_draft = nullptr;
        QVariantList m_presets;
        QString m_selectedPresetId;
    };

}

#endif // DIFFSCOPE_COREPLUGIN_COLORSCHEMEPAGE_H
