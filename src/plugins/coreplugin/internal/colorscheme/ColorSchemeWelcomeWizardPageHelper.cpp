// SPDX-FileCopyrightText: Team OpenVPI
// SPDX-License-Identifier: Apache-2.0

#include "ColorSchemeWelcomeWizardPageHelper.h"

#include <array>

#include <QColor>

#include <colorscheme/ColorSchemeManager.h>
#include <colorscheme/ColorSchemeSnapshot.h>

#include <coreplugin/CoreInterface.h>
#include <coreplugin/internal/CoreColorSchemeProvider.h>

namespace Core::Internal {

    namespace {

        const std::array<QString, 6> &builtInPresetIds() {
            static const std::array<QString, 6> ids = {
                QStringLiteral("dark"),
                QStringLiteral("light"),
                QStringLiteral("high-contrast"),
                QStringLiteral("cozy"),
                QStringLiteral("soft"),
                QStringLiteral("neutral"),
            };
            return ids;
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
            result.append(CoreColorSchemeProvider::schemePreview(snapshot));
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
        return CoreColorSchemeProvider::trackColors(manager->evaluatePreset(ids[idx]));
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
        const auto overrides = CoreColorSchemeProvider::accentOverrides(manager->evaluatePreset(presetId), index);
        manager->setCurrentPresetId(presetId);
        manager->setRuntimeOverride(overrides.variables, overrides.values);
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
                const QColor currentTrackColor = effectiveSnapshot.color(QStringLiteral("music.track.0.color"));
                const QColor expectedAccent = ids[m_currentPresetIndex] == u"neutral"
                    ? baseSnapshot.color(QStringLiteral("ui.accent"))
                    : currentTrackColor;
                if (effectiveSnapshot.color(QStringLiteral("ui.accent")) == expectedAccent) {
                    for (int i = 0; i < 12; ++i) {
                        if (baseSnapshot.color(QStringLiteral("music.track.%1.color").arg(i)) == currentTrackColor) {
                            m_currentAccentColorIndex = i;
                            break;
                        }
                    }
                }
            }
        }
        Q_EMIT currentPresetIndexChanged();
        Q_EMIT currentAccentColorIndexChanged();
        Q_EMIT previewPresetsChanged();
    }

}
