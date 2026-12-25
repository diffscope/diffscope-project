// SPDX-FileCopyrightText: Team OpenVPI
// SPDX-License-Identifier: Apache-2.0

#include "ColorSchemeWelcomeWizardPageHelper.h"

#include <array>

#include <QColor>
#include <QVariantMap>

#include <colorscheme/ColorSchemeManager.h>
#include <colorscheme/ColorSchemeSnapshot.h>

#include <coreplugin/CoreInterface.h>
#include <coreplugin/internal/CoreColorSchemeProvider.h>

namespace Core::Internal {

    namespace {

        const std::array<QString, 3> &builtInPresetIds() {
            static const std::array<QString, 3> ids = {
                QStringLiteral("dark"),
                QStringLiteral("light"),
                QStringLiteral("high-contrast"),
            };
            return ids;
        }

        QString colorToCssHex(const QColor &color) {
            if (color.alpha() == 255) {
                return QStringLiteral("#%1%2%3")
                    .arg(color.red(), 2, 16, QLatin1Char('0'))
                    .arg(color.green(), 2, 16, QLatin1Char('0'))
                    .arg(color.blue(), 2, 16, QLatin1Char('0'));
            }
            return QStringLiteral("#%1%2%3%4")
                .arg(color.red(), 2, 16, QLatin1Char('0'))
                .arg(color.green(), 2, 16, QLatin1Char('0'))
                .arg(color.blue(), 2, 16, QLatin1Char('0'))
                .arg(color.alpha(), 2, 16, QLatin1Char('0'));
        }

        QVariantMap snapshotToPreviewMap(const ColorScheme::ColorSchemeSnapshot &snapshot) {
            return {
                {QStringLiteral("accentColor"), snapshot.color(QStringLiteral("ui.accent"))},
                {QStringLiteral("buttonColor"), snapshot.color(QStringLiteral("ui.control.button"))},
                {QStringLiteral("textFieldColor"), snapshot.color(QStringLiteral("ui.control.textField"))},
                {QStringLiteral("borderColor"), snapshot.color(QStringLiteral("ui.border.container"))},
                {QStringLiteral("backgroundPrimaryColor"), snapshot.color(QStringLiteral("ui.background.primary"))},
                {QStringLiteral("backgroundSecondaryColor"), snapshot.color(QStringLiteral("ui.background.secondary"))},
                {QStringLiteral("backgroundTertiaryColor"), snapshot.color(QStringLiteral("ui.background.tertiary"))},
                {QStringLiteral("backgroundQuaternaryColor"), snapshot.color(QStringLiteral("ui.background.quaternary"))},
                {QStringLiteral("foregroundPrimaryColor"), snapshot.color(QStringLiteral("ui.foreground.primary"))},
                {QStringLiteral("foregroundSecondaryColor"), snapshot.color(QStringLiteral("ui.foreground.secondary"))},
            };
        }

    }

    ColorSchemeWelcomeWizardPageHelper::ColorSchemeWelcomeWizardPageHelper(QObject *parent)
        : QObject(parent) {
        reload();
    }

    ColorSchemeWelcomeWizardPageHelper::~ColorSchemeWelcomeWizardPageHelper() = default;

    QVariantList ColorSchemeWelcomeWizardPageHelper::previewPresets() const {
        auto *manager = CoreInterface::colorSchemeManager();
        const auto &ids = builtInPresetIds();
        QVariantList result;
        result.reserve(static_cast<qsizetype>(ids.size()));
        for (int i = 0; i < static_cast<int>(ids.size()); ++i) {
            const auto snapshot = i == m_currentPresetIndex
                ? manager->evaluatePreset(ids[i], manager->runtimeOverrideVariables(), manager->runtimeOverrideValues())
                : manager->evaluatePreset(ids[i]);
            result.append(snapshotToPreviewMap(snapshot));
        }
        return result;
    }

    void ColorSchemeWelcomeWizardPageHelper::applyInternalPreset(int index) {
        const auto &ids = builtInPresetIds();
        if (index < 0 || index >= static_cast<int>(ids.size())) {
            return;
        }
        auto *manager = CoreInterface::colorSchemeManager();
        manager->setCurrentPresetId(ids[index]);
        manager->clearRuntimeOverride();
        CoreColorSchemeProvider::savePersistedState(manager);
        manager->apply();
        m_currentPresetIndex = index;
        m_currentAccentColorIndex = 0;
        Q_EMIT currentPresetIndexChanged();
        Q_EMIT currentAccentColorIndexChanged();
        Q_EMIT previewPresetsChanged();
    }

    int ColorSchemeWelcomeWizardPageHelper::currentPresetIndex() const {
        return m_currentPresetIndex;
    }

    QVariantList ColorSchemeWelcomeWizardPageHelper::accentColors() const {
        auto *manager = CoreInterface::colorSchemeManager();
        const auto &ids = builtInPresetIds();
        const int idx = m_currentPresetIndex >= 0 && m_currentPresetIndex < static_cast<int>(ids.size())
            ? m_currentPresetIndex
            : 0;
        const auto baseSnapshot = manager->evaluatePreset(ids[idx]);
        QVariantList colors;
        colors.reserve(12);
        for (int i = 0; i < 12; ++i) {
            colors.append(baseSnapshot.color(QStringLiteral("music.track.%1.color").arg(i)));
        }
        return colors;
    }

    int ColorSchemeWelcomeWizardPageHelper::currentAccentColorIndex() const {
        return m_currentAccentColorIndex;
    }

    void ColorSchemeWelcomeWizardPageHelper::applyAccentColor(int index) {
        const auto &ids = builtInPresetIds();
        if (m_currentPresetIndex < 0 || m_currentPresetIndex >= static_cast<int>(ids.size())
            || index < 0 || index >= 12 || index == m_currentAccentColorIndex) {
            return;
        }
        if (index == 0) {
            applyInternalPreset(m_currentPresetIndex);
            return;
        }

        auto *manager = CoreInterface::colorSchemeManager();
        const QString &presetId = ids[m_currentPresetIndex];
        const auto baseSnapshot = manager->evaluatePreset(presetId);

        QHash<QString, QString> overrideVars;
        QHash<QString, QString> overrideValues;
        overrideVars.insert(
            QStringLiteral("accent"),
            colorToCssHex(baseSnapshot.color(QStringLiteral("music.track.%1.color").arg(index))));
        overrideValues.insert(
            QStringLiteral("ui.foreground.accent.primary"),
            colorToCssHex(baseSnapshot.color(QStringLiteral("music.track.%1.foreground.primary").arg(index))));
        overrideValues.insert(
            QStringLiteral("ui.foreground.accent.secondary"),
            colorToCssHex(baseSnapshot.color(QStringLiteral("music.track.%1.foreground.secondary").arg(index))));

        for (int i = 0; i < 12; ++i) {
            const int src = (i + index) % 12;
            overrideValues.insert(
                QStringLiteral("music.track.%1.color").arg(i),
                colorToCssHex(baseSnapshot.color(QStringLiteral("music.track.%1.color").arg(src))));
            overrideValues.insert(
                QStringLiteral("music.track.%1.foreground.primary").arg(i),
                colorToCssHex(baseSnapshot.color(QStringLiteral("music.track.%1.foreground.primary").arg(src))));
            overrideValues.insert(
                QStringLiteral("music.track.%1.foreground.secondary").arg(i),
                colorToCssHex(baseSnapshot.color(QStringLiteral("music.track.%1.foreground.secondary").arg(src))));
        }

        manager->setCurrentPresetId(presetId);
        manager->setRuntimeOverride(overrideVars, overrideValues);
        CoreColorSchemeProvider::savePersistedState(manager);
        manager->apply();
        m_currentAccentColorIndex = index;
        Q_EMIT currentAccentColorIndexChanged();
        Q_EMIT previewPresetsChanged();
    }

    void ColorSchemeWelcomeWizardPageHelper::reload() {
        auto *manager = CoreInterface::colorSchemeManager();
        const QString currentId = manager->currentPresetId();
        const auto &ids = builtInPresetIds();
        int presetIndex = -1;
        for (int i = 0; i < static_cast<int>(ids.size()); ++i) {
            if (ids[i] == currentId) {
                presetIndex = i;
                break;
            }
        }
        m_currentPresetIndex = presetIndex;
        m_currentAccentColorIndex = -1;
        if (m_currentPresetIndex >= 0) {
            if (!manager->hasRuntimeOverride()) {
                m_currentAccentColorIndex = 0;
            } else {
                const auto baseSnapshot = manager->evaluatePreset(ids[m_currentPresetIndex]);
                const auto effectiveSnapshot = manager->evaluateCurrent();
                const QColor currentAccent = effectiveSnapshot.color(QStringLiteral("ui.accent"));
                for (int i = 0; i < 12; ++i) {
                    if (baseSnapshot.color(QStringLiteral("music.track.%1.color").arg(i)) == currentAccent) {
                        m_currentAccentColorIndex = i;
                        break;
                    }
                }
            }
        }
        Q_EMIT currentPresetIndexChanged();
        Q_EMIT currentAccentColorIndexChanged();
        Q_EMIT previewPresetsChanged();
    }

}
