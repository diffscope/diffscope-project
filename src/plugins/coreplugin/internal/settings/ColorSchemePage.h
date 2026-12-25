// SPDX-FileCopyrightText: Team OpenVPI
// SPDX-License-Identifier: Apache-2.0

#ifndef DIFFSCOPE_COREPLUGIN_COLORSCHEMEPAGE_H
#define DIFFSCOPE_COREPLUGIN_COLORSCHEMEPAGE_H

#include <QString>
#include <QUrl>
#include <QVariantList>
#include <QWindow>

#include <CoreApi/isettingpage.h>

namespace Core::Internal {

    class ColorSchemePage : public ISettingPage {
        Q_OBJECT
        Q_PROPERTY(QVariantList presets READ presets NOTIFY presetsChanged)
        Q_PROPERTY(int selectedPresetIndex READ selectedPresetIndex NOTIFY selectedPresetChanged)
        Q_PROPERTY(QString selectedPresetName READ selectedPresetName NOTIFY selectedPresetChanged)
        Q_PROPERTY(bool selectedPresetBuiltIn READ isSelectedPresetBuiltIn NOTIFY selectedPresetChanged)
        Q_PROPERTY(bool selectedPresetUnsaved READ isSelectedPresetUnsaved NOTIFY selectedPresetChanged)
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
        QString selectedPresetName() const;
        bool isSelectedPresetBuiltIn() const;
        bool isSelectedPresetUnsaved() const;

        Q_INVOKABLE void selectPreset(int index);
        Q_INVOKABLE bool presetExists(const QString &name) const;
        Q_INVOKABLE void savePresetAs(QWindow *window, const QString &name);
        Q_INVOKABLE void renameSelectedPreset(QWindow *window, const QString &newName);
        Q_INVOKABLE void removeSelectedPreset(QWindow *window);
        Q_INVOKABLE void importPreset(QWindow *window, const QUrl &fileUrl);
        Q_INVOKABLE void exportPreset(QWindow *window, const QUrl &fileUrl) const;

    Q_SIGNALS:
        void presetsChanged();
        void selectedPresetChanged();

    private:
        bool widgetMatches(const QString &word);
        void syncPresetsModel();

        QObject *m_widget = nullptr;
        QVariantList m_presets;
        QString m_selectedPresetId;
        bool m_showingUnsaved = false;
        bool m_selectedUnsaved = false;
        bool m_started = false;
    };

}

#endif // DIFFSCOPE_COREPLUGIN_COLORSCHEMEPAGE_H
