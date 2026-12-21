// SPDX-FileCopyrightText: Team OpenVPI
// SPDX-License-Identifier: LGPL-3.0-or-later

#include "ScriptEditorSettings.h"

#include <QColor>
#include <QFont>
#include <QFontDatabase>
#include <QJSEngine>
#include <QJsonDocument>
#include <QMetaType>

#include <javascripteditor/EditorItem.h>

#include <batchprocess/Storage.h>
#include <batchprocess/internal/StorageModuleExtension.h>

namespace BatchProcess::Internal {

    namespace {

        constexpr auto StorageId = "org.diffscope.script-execution";
        constexpr auto ThemeKey = "editorTheme";

        using Style = JavaScriptEditor::EditorItem::Style;

        ScriptEditorSettings *m_instance = nullptr;

        QVariantMap makeDefaultTheme() {
            const auto font = QFontDatabase::systemFont(QFontDatabase::FixedFont);
            QVariantMap styles;
            const auto addStyle = [&styles](Style style, const QString &foreground, const QString &background = {}, bool bold = false, bool italic = false, bool underline = false) {
                styles.insert(QString::number(static_cast<int>(style)), QVariantMap{
                    {"foreground", foreground},
                    {"background", background},
                    {"bold", bold},
                    {"italic", italic},
                    {"underline", underline},
                });
            };
            addStyle(Style::Default, "#dadada", "#27282b");
            addStyle(Style::Comment, "#8ba784", {}, false, true);
            addStyle(Style::LineComment, "#8ba784", {}, false, true);
            addStyle(Style::DocComment, "#a2bd94", {}, false, true);
            addStyle(Style::Number, "#e5bd83");
            addStyle(Style::Keyword, "#aeb5ff", {}, true);
            addStyle(Style::DoubleQuotedString, "#dfaa8c");
            addStyle(Style::SingleQuotedString, "#dfaa8c");
            addStyle(Style::StringEol, "#ffb3bb", "#59343b", false, false, true);
            addStyle(Style::Regex, "#e0a0c8");
            addStyle(Style::DocLineComment, "#a2bd94", {}, false, true);
            addStyle(Style::SecondaryKeyword, "#c6a3e8");
            addStyle(Style::GlobalClass, "#83cfc9");
            addStyle(Style::TemplateString, "#c5c68c");
            addStyle(Style::EscapeSequence, "#e7cc91", {}, true);
            addStyle(Style::LineNumber, "#96979b", "#333437");
            const QVariantMap colors{
                {"caret", "#dadada"},
                {"selectionBackground", "#5566ff"},
                {"selectionText", "#fcfcfc"},
                {"currentLine", "#313235"},
                {"errorMarker", "#cc4455"},
            };
            return {
                {"fontFamily", font.family()},
                {"pointSize", 12},
                {"styles", styles},
                {"colors", colors},
            };
        }

    }

    ScriptEditorSettings::ScriptEditorSettings(StorageModuleExtension *storageModule, QObject *parent)
        : QObject(parent), m_storage(storageModule->persistentStorage(QString::fromLatin1(StorageId))), m_defaultTheme(makeDefaultTheme()), m_theme(m_defaultTheme) {
        Q_ASSERT(!m_instance);
        m_instance = this;
        if (const auto saved = m_storage->getItem(QString::fromLatin1(ThemeKey))) {
            const auto document = QJsonDocument::fromJson(saved->toUtf8());
            m_theme = normalizedTheme(document.toVariant().toMap());
        }
    }

    ScriptEditorSettings::~ScriptEditorSettings() {
        m_instance = nullptr;
    }

    ScriptEditorSettings *ScriptEditorSettings::create(QQmlEngine *, QJSEngine *) {
        QJSEngine::setObjectOwnership(m_instance, QJSEngine::CppOwnership);
        return m_instance;
    }

    QStringList ScriptEditorSettings::fontFamilies() const {
        auto families = QFontDatabase::families();
        const auto defaultFamily = m_defaultTheme.value("fontFamily").toString();
        if (!families.contains(defaultFamily)) {
            families.prepend(defaultFamily);
        }
        return families;
    }

    QVariantMap ScriptEditorSettings::defaultTheme() const {
        return m_defaultTheme;
    }

    QVariantMap ScriptEditorSettings::theme() const {
        return m_theme;
    }

    QVariantMap ScriptEditorSettings::normalizedTheme(const QVariantMap &theme) const {
        auto result = m_defaultTheme;
        const auto family = theme.value("fontFamily").toString();
        if (fontFamilies().contains(family)) {
            result.insert("fontFamily", family);
        }
        const auto size = theme.value("pointSize").toInt();
        if (size >= 6 && size <= 72) {
            result.insert("pointSize", size);
        }

        auto styles = result.value("styles").toMap();
        const auto savedStyles = theme.value("styles").toMap();
        const auto defaultStyleKey = QString::number(static_cast<int>(Style::Default));
        for (auto it = styles.begin(); it != styles.end(); ++it) {
            auto style = it.value().toMap();
            const auto saved = savedStyles.value(it.key()).toMap();
            for (const auto &key : {QStringLiteral("foreground"), QStringLiteral("background")}) {
                const auto color = saved.value(key).toString();
                if (QColor::isValidColorName(color) || (key == "background" && it.key() != defaultStyleKey && saved.contains(key) && color.isEmpty())) {
                    style.insert(key, color);
                }
            }
            for (const auto &key : {QStringLiteral("bold"), QStringLiteral("italic"), QStringLiteral("underline")}) {
                const auto value = saved.value(key);
                if (value.typeId() == QMetaType::Bool) {
                    style.insert(key, value);
                }
            }
            it.value() = style;
        }
        result.insert("styles", styles);

        auto colors = result.value("colors").toMap();
        const auto savedColors = theme.value("colors").toMap();
        for (auto it = colors.begin(); it != colors.end(); ++it) {
            const auto color = savedColors.value(it.key()).toString();
            if (QColor::isValidColorName(color)) {
                it.value() = color;
            }
        }
        result.insert("colors", colors);
        return result;
    }

    QString ScriptEditorSettings::save(const QVariantMap &theme) {
        const auto normalized = normalizedTheme(theme);
        const auto serialized = QString::fromUtf8(QJsonDocument::fromVariant(normalized).toJson(QJsonDocument::Compact));
        StorageError error;
        if (!m_storage->setItem(QString::fromLatin1(ThemeKey), serialized, &error)) {
            return error.message.isEmpty() ? tr("Failed to save editor settings.") : error.message;
        }
        if (m_theme != normalized) {
            m_theme = normalized;
            Q_EMIT themeChanged();
        }
        return {};
    }

}

#include "moc_ScriptEditorSettings.cpp"
