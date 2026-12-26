// SPDX-FileCopyrightText: Team OpenVPI
// SPDX-License-Identifier: Apache-2.0

#include "ColorSchemePage.h"

#include <algorithm>

#include <QLoggingCategory>
#include <QQmlComponent>
#include <QQmlEngine>
#include <QQuickItem>
#include <QQuickWindow>
#include <QWindow>

#include <CoreApi/runtimeinterface.h>

#include <SVSCraftQuick/MessageBox.h>

#include <colorscheme/ColorSchemeManager.h>
#include <colorscheme/ColorSchemePresetInfo.h>
#include <colorscheme/ColorSchemeSnapshot.h>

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

        QVariantMap preview(const ColorScheme::ColorSchemeSnapshot &snapshot) {
            QVariantMap result{
                {QStringLiteral("theme"), CoreColorSchemeProvider::themePreview(snapshot)},
                {QStringLiteral("tracks"), CoreColorSchemeProvider::trackColors(snapshot)},
            };
            if (snapshot.contains(QStringLiteral("editor.arrangement.background"))) {
                result.insert(QStringLiteral("palette"), QVariantMap{
                    {QStringLiteral("foregroundPrimaryColor"), snapshot.color(QStringLiteral("ui.foreground.primary"))},
                    {QStringLiteral("accentForegroundPrimaryColor"), snapshot.color(QStringLiteral("ui.foreground.accent.primary"))},
                    {QStringLiteral("splitterColor"), snapshot.color(QStringLiteral("ui.splitter"))},
                    {QStringLiteral("timelineBackgroundColor"), snapshot.color(QStringLiteral("editor.timeline.background"))},
                    {QStringLiteral("timelineMajorTickColor"), snapshot.color(QStringLiteral("editor.timeline.majorTick"))},
                    {QStringLiteral("timelineMinorTickColor"), snapshot.color(QStringLiteral("editor.timeline.minorTick"))},
                    {QStringLiteral("playheadPrimaryColor"), snapshot.color(QStringLiteral("editor.indicator.playheadPrimary"))},
                    {QStringLiteral("arrangementBackgroundColor"), snapshot.color(QStringLiteral("editor.arrangement.background"))},
                    {QStringLiteral("trackDividerColor"), snapshot.color(QStringLiteral("editor.arrangement.trackDivider"))},
                    {QStringLiteral("trackListBackgroundColor"), snapshot.color(QStringLiteral("editor.trackList.background"))},
                    {QStringLiteral("trackListItemBackgroundColor"), snapshot.color(QStringLiteral("editor.trackList.itemBackground"))},
                    {QStringLiteral("whiteKeyColor"), snapshot.color(QStringLiteral("music.clavier.whiteKey"))},
                    {QStringLiteral("blackKeyColor"), snapshot.color(QStringLiteral("music.clavier.blackKey"))},
                    {QStringLiteral("editAreaPrimaryColor"), snapshot.color(QStringLiteral("editor.pianoRoll.blackKeyRow"))},
                    {QStringLiteral("editAreaSecondaryColor"), snapshot.color(QStringLiteral("editor.pianoRoll.whiteKeyRow"))},
                    {QStringLiteral("pianoRollOctaveLineColor"), snapshot.color(QStringLiteral("editor.pianoRoll.octaveLine"))},
                    {QStringLiteral("scalePrimaryColor"), snapshot.color(QStringLiteral("editor.grid.bar"))},
                    {QStringLiteral("scaleSecondaryColor"), snapshot.color(QStringLiteral("editor.grid.beat"))},
                    {QStringLiteral("scaleTertiaryColor"), snapshot.color(QStringLiteral("editor.grid.subdivision"))},
                    {QStringLiteral("clipThumbnailColorChange"), QVariant::fromValue(snapshot.colorChange(QStringLiteral("editor.clip.bodyChange")))},
                });
            }
            return result;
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
        m_draft = CoreInterface::colorSchemeManager()->createPresetDraft(this);
        m_selectedPresetId = m_draft->hasRuntimeOverride() ? QString{} : m_draft->currentPresetId();
        syncPresetsModel();
        m_widget->setProperty("started", true);
        ISettingPage::beginSetting();
    }

    bool ColorSchemePage::accept() {
        qCInfo(lcColorSchemePage) << "Accepting";
        auto *manager = CoreInterface::colorSchemeManager();
        QString errorMessage;
        if (!manager->commitPresetDraft(m_draft, &errorMessage)) {
            SVS::MessageBox::critical(RuntimeInterface::qmlEngine(), static_cast<QQuickItem *>(m_widget)->window(), tr("Failed to Save Preset"), errorMessage);
            return false;
        }
        if (!m_selectedPresetId.isEmpty()) {
            m_draft->setCurrentPresetId(m_selectedPresetId);
            if (m_draft->hasRuntimeOverride()) {
                m_draft->clearRuntimeOverride();
                syncPresetsModel();
            }
        }
        manager->setCurrentPresetId(m_draft->currentPresetId());
        manager->setRuntimeOverride(m_draft->runtimeOverrideVariables(), m_draft->runtimeOverrideValues());
        CoreColorSchemeProvider::savePersistedState(manager);
        if (manager->evaluateCurrent() != manager->currentSnapshot()) {
            manager->apply();
        }
        return ISettingPage::accept();
    }

    void ColorSchemePage::endSetting() {
        qCInfo(lcColorSchemePage) << "Ending setting";
        m_widget->setProperty("started", false);
        m_presets.clear();
        Q_EMIT presetsChanged();
        Q_EMIT selectedPresetChanged();
        delete m_draft;
        m_draft = nullptr;
        ISettingPage::endSetting();
    }

    QVariantList ColorSchemePage::presets() const {
        return m_presets;
    }

    int ColorSchemePage::selectedPresetIndex() const {
        for (int i = 0; i < m_presets.size(); ++i) {
            if (m_presets.at(i).toMap().value(QStringLiteral("id")).toString() == m_selectedPresetId) {
                return i;
            }
        }
        return -1;
    }

    QStringList ColorSchemePage::accentNames() const {
        return {
            tr("Violet"), tr("Magenta"), tr("Rose"), tr("Red"), tr("Orange"), tr("Yellow"),
            tr("Yellow Green"), tr("Green"), tr("Spring Green"), tr("Cyan"), tr("Azure"),
        };
    }

    void ColorSchemePage::selectPreset(int index) {
        if (index < 0 || index >= m_presets.size()) {
            return;
        }
        const QString id = m_presets.at(index).toMap().value(QStringLiteral("id")).toString();
        if (id == m_selectedPresetId) {
            return;
        }
        m_selectedPresetId = id;
        Q_EMIT selectedPresetChanged();
        markDirty();
    }

    bool ColorSchemePage::nameExists(const QString &name) const {
        return std::ranges::any_of(m_presets, [&name](const QVariant &preset) {
            return preset.toMap().value(QStringLiteral("name")).toString() == name;
        });
    }

    QVariantMap ColorSchemePage::accentPreview(const QString &presetId, int accentIndex) const {
        const auto overrides = CoreColorSchemeProvider::accentOverrides(m_draft->evaluatePreset(presetId), accentIndex);
        return preview(m_draft->evaluatePreset(presetId, overrides.variables, overrides.values));
    }

    void ColorSchemePage::savePresetAs(QWindow *window, int index, int accentIndex) {
        const auto entry = m_presets.at(index).toMap();
        const QString origin = entry.value(QStringLiteral("name")).toString();
        const QString baseName = accentIndex == 0 ? tr("%1 - Copy").arg(origin) : tr("%1 - %2").arg(origin, accentNames().at(accentIndex - 1));
        QString name = baseName;
        for (int suffix = 2; nameExists(name); ++suffix) {
            name = tr("%1 (%L2)").arg(baseName).arg(suffix);
        }

        const QString id = entry.value(QStringLiteral("id")).toString();
        QString savedId;
        QString errorMessage;
        bool saved;
        if (accentIndex == 0) {
            saved = m_draft->saveUserPreset(id.isEmpty() ? m_draft->currentPresetId() : id, name, id.isEmpty(), &savedId, &errorMessage);
        } else {
            const auto overrides = CoreColorSchemeProvider::accentOverrides(m_draft->evaluatePreset(id), accentIndex);
            saved = m_draft->saveUserPreset(id, name, overrides.variables, overrides.values, &savedId, &errorMessage);
        }
        if (!saved) {
            SVS::MessageBox::critical(RuntimeInterface::qmlEngine(), window, tr("Failed to Save Preset"), errorMessage);
            return;
        }
        selectAddedPreset(savedId);
    }

    void ColorSchemePage::renamePreset(QWindow *window, const QString &id, const QString &newName) {
        const QString name = newName.trimmed();
        if (name.isEmpty() || name == m_draft->presetInfo(id).name()) {
            return;
        }
        if (nameExists(name)) {
            SVS::MessageBox::warning(RuntimeInterface::qmlEngine(), window, tr("Failed to Rename Preset"), tr("A preset with this name already exists."));
            return;
        }
        QString errorMessage;
        if (!m_draft->renameUserPreset(id, name, &errorMessage)) {
            SVS::MessageBox::critical(RuntimeInterface::qmlEngine(), window, tr("Failed to Rename Preset"), errorMessage);
            return;
        }
        syncPresetsModel();
        markDirty();
    }

    void ColorSchemePage::removePreset(QWindow *window, const QString &id) {
        QString errorMessage;
        if (!m_draft->removeUserPreset(id, &errorMessage)) {
            SVS::MessageBox::critical(RuntimeInterface::qmlEngine(), window, tr("Failed to Delete Preset"), errorMessage);
            return;
        }
        if (m_selectedPresetId == id || (m_selectedPresetId.isEmpty() && !m_draft->hasRuntimeOverride())) {
            m_selectedPresetId = m_draft->hasRuntimeOverride() ? QString{} : m_draft->currentPresetId();
        }
        syncPresetsModel();
        markDirty();
    }

    void ColorSchemePage::importPreset(QWindow *window, const QUrl &fileUrl) {
        QString importedId;
        QString errorMessage;
        if (!m_draft->importPresetFromFile(fileUrl.toLocalFile(), &importedId, &errorMessage)) {
            SVS::MessageBox::critical(RuntimeInterface::qmlEngine(), window, tr("Failed to Import Preset"), errorMessage);
            return;
        }
        selectAddedPreset(importedId);
    }

    void ColorSchemePage::selectAddedPreset(const QString &id) {
        m_selectedPresetId = id;
        syncPresetsModel();
        Q_EMIT presetAdded();
        markDirty();
    }

    void ColorSchemePage::exportPreset(QWindow *window, const QString &id, const QUrl &fileUrl) const {
        QString errorMessage;
        if (!m_draft->exportPresetToFile(id, fileUrl.toLocalFile(), &errorMessage, false)) {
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
        const auto infos = m_draft->presets();
        QVariantList list;
        list.reserve(infos.size() + 1);
        for (const auto &info : infos) {
            list.append(QVariantMap{
                {QStringLiteral("id"), info.id()},
                {QStringLiteral("name"), localizedPresetName(info)},
                {QStringLiteral("builtIn"), info.isBuiltIn()},
                {QStringLiteral("unsaved"), false},
                {QStringLiteral("preview"), preview(m_draft->evaluatePreset(info.id()))},
            });
        }
        if (m_draft->hasRuntimeOverride()) {
            const auto builtInCount = infos.size() - m_draft->userPresetOrder().size();
            list.insert(builtInCount, QVariantMap{
                {QStringLiteral("id"), QString{}},
                {QStringLiteral("name"), localizedPresetName(m_draft->presetInfo(m_draft->currentPresetId()))},
                {QStringLiteral("builtIn"), false},
                {QStringLiteral("unsaved"), true},
                {QStringLiteral("preview"), preview(m_draft->evaluateCurrent())},
            });
        }
        m_presets = std::move(list);
        Q_EMIT presetsChanged();
        Q_EMIT selectedPresetChanged();
    }

}
