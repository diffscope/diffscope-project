// SPDX-FileCopyrightText: Team OpenVPI
// SPDX-License-Identifier: Apache-2.0

#include "ColorSchemePage.h"

#include <QLoggingCategory>
#include <QQmlComponent>
#include <QQmlEngine>
#include <QWindow>

#include <CoreApi/runtimeinterface.h>

#include <SVSCraftQuick/MessageBox.h>

#include <colorscheme/ColorSchemeManager.h>
#include <colorscheme/ColorSchemePresetInfo.h>

#include <coreplugin/CoreInterface.h>
#include <coreplugin/internal/CoreColorSchemeProvider.h>

namespace Core::Internal {

    Q_STATIC_LOGGING_CATEGORY(lcColorSchemePage, "diffscope.core.colorscheme")

    namespace {

        QString localizedPresetName(const ColorScheme::ColorSchemePresetInfo &info) {
            if (!info.isBuiltIn()) {
                return info.name();
            }
            if (info.id() == u"dark") {
                return ColorSchemePage::tr("DiffScope Dark");
            }
            if (info.id() == u"light") {
                return ColorSchemePage::tr("DiffScope Light");
            }
            if (info.id() == u"high-contrast") {
                return ColorSchemePage::tr("DiffScope High Contrast");
            }
            return info.name();
        }

    }

    ColorSchemePage::ColorSchemePage(QObject *parent)
        : ISettingPage("org.diffscope.core.ColorScheme", parent) {
        setTitle(tr("Color Scheme"));
        setDescription(tr("Configure the colors and visual effects of various components"));
    }

    ColorSchemePage::~ColorSchemePage() {
        delete m_widget;
    }

    bool ColorSchemePage::matches(const QString &word) {
        return ISettingPage::matches(word) || widgetMatches(word);
    }

    QString ColorSchemePage::sortKeyword() const {
        return QStringLiteral("ColorScheme");
    }

    QObject *ColorSchemePage::widget() {
        if (m_widget) {
            return m_widget;
        }
        qCDebug(lcColorSchemePage) << "Creating widget";
        QQmlComponent component(RuntimeInterface::qmlEngine(), "DiffScope.Core", "ColorSchemePage");
        if (component.isError()) {
            qFatal() << component.errorString();
        }
        m_widget = component.createWithInitialProperties({
            {QStringLiteral("pageHandle"), QVariant::fromValue(this)},
        });
        if (!m_widget) {
            qFatal() << component.errorString();
        }
        m_widget->setParent(this);
        return m_widget;
    }

    void ColorSchemePage::beginSetting() {
        qCInfo(lcColorSchemePage) << "Beginning setting";
        widget();
        auto *manager = CoreInterface::colorSchemeManager();
        manager->reloadUserPresets();
        m_selectedPresetId = manager->currentPresetId();
        m_showingUnsaved = manager->hasRuntimeOverride();
        m_selectedUnsaved = m_showingUnsaved;
        syncPresetsModel();
        m_started = true;
        m_widget->setProperty("started", true);
        ISettingPage::beginSetting();
    }

    bool ColorSchemePage::accept() {
        qCInfo(lcColorSchemePage) << "Accepting";
        auto *manager = CoreInterface::colorSchemeManager();
        if (!m_selectedUnsaved && !m_selectedPresetId.isEmpty() && manager->hasPreset(m_selectedPresetId)) {
            manager->setCurrentPresetId(m_selectedPresetId);
            manager->clearRuntimeOverride();
        }
        CoreColorSchemeProvider::savePersistedState(manager);
        manager->apply();
        return ISettingPage::accept();
    }

    void ColorSchemePage::endSetting() {
        qCInfo(lcColorSchemePage) << "Ending setting";
        m_started = false;
        if (m_widget) {
            m_widget->setProperty("started", false);
        }
        ISettingPage::endSetting();
    }

    QVariantList ColorSchemePage::presets() const {
        return m_presets;
    }

    int ColorSchemePage::selectedPresetIndex() const {
        if (m_selectedUnsaved) {
            for (int i = 0; i < m_presets.size(); ++i) {
                if (m_presets.at(i).toMap().value(QStringLiteral("unsaved")).toBool()) {
                    return i;
                }
            }
        }
        for (int i = 0; i < m_presets.size(); ++i) {
            const auto entry = m_presets.at(i).toMap();
            if (!entry.value(QStringLiteral("unsaved")).toBool()
                && entry.value(QStringLiteral("id")).toString() == m_selectedPresetId) {
                return i;
            }
        }
        return m_presets.isEmpty() ? -1 : 0;
    }

    QString ColorSchemePage::selectedPresetName() const {
        const int idx = selectedPresetIndex();
        if (idx < 0 || idx >= m_presets.size()) {
            return {};
        }
        return m_presets.at(idx).toMap().value(QStringLiteral("name")).toString();
    }

    bool ColorSchemePage::isSelectedPresetBuiltIn() const {
        const int idx = selectedPresetIndex();
        if (idx < 0 || idx >= m_presets.size()) {
            return true;
        }
        return m_presets.at(idx).toMap().value(QStringLiteral("builtIn")).toBool();
    }

    bool ColorSchemePage::isSelectedPresetUnsaved() const {
        const int idx = selectedPresetIndex();
        if (idx < 0 || idx >= m_presets.size()) {
            return false;
        }
        return m_presets.at(idx).toMap().value(QStringLiteral("unsaved")).toBool();
    }

    void ColorSchemePage::selectPreset(int index) {
        if (index < 0 || index >= m_presets.size()) {
            return;
        }
        const auto entry = m_presets.at(index).toMap();
        const bool isUnsaved = entry.value(QStringLiteral("unsaved")).toBool();
        const QString newId = entry.value(QStringLiteral("id")).toString();
        if (isUnsaved == m_selectedUnsaved && (isUnsaved || newId == m_selectedPresetId)) {
            return;
        }
        if (isUnsaved) {
            m_selectedUnsaved = true;
            Q_EMIT selectedPresetChanged();
        } else {
            m_selectedPresetId = newId;
            m_selectedUnsaved = false;
            if (m_showingUnsaved) {
                m_showingUnsaved = false;
                syncPresetsModel();
            } else {
                Q_EMIT selectedPresetChanged();
            }
        }
        if (m_started) {
            markDirty();
        }
    }

    bool ColorSchemePage::presetExists(const QString &name) const {
        const QString trimmed = name.trimmed();
        if (trimmed.isEmpty()) {
            return false;
        }
        const auto infos = CoreInterface::colorSchemeManager()->presets();
        for (const auto &info : infos) {
            if (!info.isBuiltIn() && info.name() == trimmed) {
                return true;
            }
        }
        return false;
    }

    void ColorSchemePage::savePresetAs(QWindow *window, const QString &name) {
        auto *manager = CoreInterface::colorSchemeManager();
        QString savedId;
        QString errorMessage;
        if (!manager->saveUserPreset(m_selectedPresetId, name, m_selectedUnsaved, &savedId, &errorMessage)) {
            SVS::MessageBox::critical(RuntimeInterface::qmlEngine(), window, tr("Failed to Save Preset"), errorMessage);
            return;
        }
        m_selectedPresetId = savedId;
        m_showingUnsaved = false;
        m_selectedUnsaved = false;
        syncPresetsModel();
        if (m_started) {
            markDirty();
        }
    }

    void ColorSchemePage::renameSelectedPreset(QWindow *window, const QString &newName) {
        auto *manager = CoreInterface::colorSchemeManager();
        QString errorMessage;
        if (!manager->renameUserPreset(m_selectedPresetId, newName, &errorMessage)) {
            SVS::MessageBox::critical(RuntimeInterface::qmlEngine(), window, tr("Failed to Rename Preset"), errorMessage);
            return;
        }
        syncPresetsModel();
        if (m_started) {
            markDirty();
        }
    }

    void ColorSchemePage::removeSelectedPreset(QWindow *window) {
        auto *manager = CoreInterface::colorSchemeManager();
        const bool wasActive = m_selectedPresetId == manager->currentPresetId();
        QString errorMessage;
        if (!manager->removeUserPreset(m_selectedPresetId, &errorMessage)) {
            SVS::MessageBox::critical(RuntimeInterface::qmlEngine(), window, tr("Failed to Delete Preset"), errorMessage);
            return;
        }
        m_selectedPresetId = manager->currentPresetId();
        m_showingUnsaved = false;
        m_selectedUnsaved = false;
        syncPresetsModel();
        if (wasActive) {
            CoreColorSchemeProvider::savePersistedState(manager);
            manager->apply();
        }
        if (m_started) {
            markDirty();
        }
    }

    void ColorSchemePage::importPreset(QWindow *window, const QUrl &fileUrl) {
        auto *manager = CoreInterface::colorSchemeManager();
        QString importedId;
        QString errorMessage;
        if (!manager->importPresetFromFile(fileUrl.toLocalFile(), &importedId, &errorMessage)) {
            SVS::MessageBox::critical(RuntimeInterface::qmlEngine(), window, tr("Failed to Import Preset"), errorMessage);
            return;
        }
        m_selectedPresetId = importedId;
        m_showingUnsaved = false;
        m_selectedUnsaved = false;
        syncPresetsModel();
        if (m_started) {
            markDirty();
        }
    }

    void ColorSchemePage::exportPreset(QWindow *window, const QUrl &fileUrl) const {
        if (m_selectedUnsaved) {
            return;
        }
        auto *manager = CoreInterface::colorSchemeManager();
        QString errorMessage;
        if (!manager->exportPresetToFile(m_selectedPresetId, fileUrl.toLocalFile(), &errorMessage, false)) {
            SVS::MessageBox::critical(RuntimeInterface::qmlEngine(), window, tr("Failed to Export Preset"), errorMessage);
        }
    }

    bool ColorSchemePage::widgetMatches(const QString &word) {
        widget();
        auto *matcher = m_widget->property("matcher").value<QObject *>();
        bool ret = false;
        QMetaObject::invokeMethod(matcher, "matches", qReturnArg(ret), word);
        return ret;
    }

    void ColorSchemePage::syncPresetsModel() {
        auto *manager = CoreInterface::colorSchemeManager();
        const auto infos = manager->presets();
        QVariantList list;
        list.reserve(infos.size() + (m_showingUnsaved ? 1 : 0));
        for (const auto &info : infos) {
            list.append(QVariantMap{
                {QStringLiteral("id"), info.id()},
                {QStringLiteral("name"), localizedPresetName(info)},
                {QStringLiteral("builtIn"), info.isBuiltIn()},
                {QStringLiteral("unsaved"), false},
            });
        }
        if (m_showingUnsaved) {
            list.append(QVariantMap{
                {QStringLiteral("id"), QString{}},
                {QStringLiteral("name"), tr("(Unsaved preset)")},
                {QStringLiteral("builtIn"), true},
                {QStringLiteral("unsaved"), true},
            });
        }
        m_presets = std::move(list);
        if (!m_selectedUnsaved && !manager->hasPreset(m_selectedPresetId) && !infos.isEmpty()) {
            m_selectedPresetId = infos.first().id();
        }
        Q_EMIT presetsChanged();
        Q_EMIT selectedPresetChanged();
    }

}
