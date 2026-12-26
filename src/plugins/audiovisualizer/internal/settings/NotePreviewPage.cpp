// SPDX-FileCopyrightText: Team OpenVPI
// SPDX-License-Identifier: LGPL-3.0-or-later

#include "NotePreviewPage.h"

#include <QMetaObject>
#include <QQmlComponent>
#include <QString>
#include <QVariant>

#include <CoreApi/runtimeinterface.h>

#include <audiovisualizer/internal/NotePreviewSettings.h>

namespace AudioVisualizer::Internal {

    NotePreviewPage::NotePreviewPage(QObject *parent)
        : ISettingPage(QStringLiteral("org.diffscope.audiovisualizer.NotePreview"), parent) {
        setTitle(tr("Note Preview"));
        setDescription(tr("Configure MIDI preview when interacting with notes and the piano keyboard"));
    }

    QString NotePreviewPage::sortKeyword() const {
        return QStringLiteral("Note Preview");
    }

    bool NotePreviewPage::matches(const QString &word) {
        if (ISettingPage::matches(word))
            return true;
        auto *matcher = widget()->property("matcher").value<QObject *>();
        bool matches = false;
        QMetaObject::invokeMethod(matcher, "matches", qReturnArg(matches), word);
        return matches;
    }

    QObject *NotePreviewPage::widget() {
        if (m_widget)
            return m_widget;
        QQmlComponent component(Core::RuntimeInterface::qmlEngine(), "DiffScope.AudioVisualizer", "NotePreviewPage");
        if (component.isError())
            qFatal() << component.errorString();
        m_widget = component.createWithInitialProperties({
            {QStringLiteral("pageHandle"), QVariant::fromValue(this)},
        });
        if (!m_widget)
            qFatal() << component.errorString();
        m_widget->setParent(this);
        return m_widget;
    }

    void NotePreviewPage::beginSetting() {
        auto *page = widget();
        const auto &options = NotePreviewSettings::instance()->options();
        page->setProperty("clavierEnabled", options.clavierEnabled);
        page->setProperty("drawEnabled", options.drawEnabled);
        page->setProperty("doubleClickInsertEnabled", options.doubleClickInsertEnabled);
        page->setProperty("moveEnabled", options.moveEnabled);
        page->setProperty("adjustLengthEnabled", options.adjustLengthEnabled);
        page->setProperty("splitEnabled", options.splitEnabled);
        page->setProperty("lyricEditEnabled", options.lyricEditEnabled);
        page->setProperty("shortPreviewDurationMs", options.shortPreviewDurationMs);
        ISettingPage::beginSetting();
    }

    bool NotePreviewPage::accept() {
        if (!m_widget)
            return ISettingPage::accept();
        NotePreviewSettings::Options options;
        options.clavierEnabled = m_widget->property("clavierEnabled").toBool();
        options.drawEnabled = m_widget->property("drawEnabled").toBool();
        options.doubleClickInsertEnabled = m_widget->property("doubleClickInsertEnabled").toBool();
        options.moveEnabled = m_widget->property("moveEnabled").toBool();
        options.adjustLengthEnabled = m_widget->property("adjustLengthEnabled").toBool();
        options.splitEnabled = m_widget->property("splitEnabled").toBool();
        options.lyricEditEnabled = m_widget->property("lyricEditEnabled").toBool();
        options.shortPreviewDurationMs = m_widget->property("shortPreviewDurationMs").toInt();
        NotePreviewSettings::instance()->setOptions(options);
        return ISettingPage::accept();
    }

}

#include "moc_NotePreviewPage.cpp"
