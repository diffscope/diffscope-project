// SPDX-FileCopyrightText: Team OpenVPI
// SPDX-License-Identifier: LGPL-3.0-or-later

#include "NotePreviewSettings.h"

#include <algorithm>

#include <QSettings>
#include <QString>

#include <CoreApi/runtimeinterface.h>

namespace AudioVisualizer::Internal {

    namespace {

        QString settingsGroup() {
            return QStringLiteral("org.diffscope.audiovisualizer.notePreview");
        }

    }

    NotePreviewSettings *NotePreviewSettings::m_instance = nullptr;

    NotePreviewSettings::NotePreviewSettings(QObject *parent) : QObject(parent) {
        Q_ASSERT(!m_instance);
        m_instance = this;

        auto *settings = Core::RuntimeInterface::settings();
        settings->beginGroup(settingsGroup());
        m_options.clavierEnabled = settings->value(QStringLiteral("clavierEnabled"), m_options.clavierEnabled).toBool();
        m_options.drawEnabled = settings->value(QStringLiteral("drawEnabled"), m_options.drawEnabled).toBool();
        m_options.doubleClickInsertEnabled = settings->value(QStringLiteral("doubleClickInsertEnabled"), m_options.doubleClickInsertEnabled).toBool();
        m_options.moveEnabled = settings->value(QStringLiteral("moveEnabled"), m_options.moveEnabled).toBool();
        m_options.adjustLengthEnabled = settings->value(QStringLiteral("adjustLengthEnabled"), m_options.adjustLengthEnabled).toBool();
        m_options.splitEnabled = settings->value(QStringLiteral("splitEnabled"), m_options.splitEnabled).toBool();
        m_options.lyricEditEnabled = settings->value(QStringLiteral("lyricEditEnabled"), m_options.lyricEditEnabled).toBool();
        m_options.shortPreviewDurationMs = std::clamp(
            settings->value(QStringLiteral("shortPreviewDurationMs"), defaultShortPreviewDurationMs).toInt(),
            minShortPreviewDurationMs,
            maxShortPreviewDurationMs);
        settings->endGroup();
    }

    NotePreviewSettings::~NotePreviewSettings() {
        m_instance = nullptr;
    }

    NotePreviewSettings *NotePreviewSettings::instance() {
        return m_instance;
    }

    const NotePreviewSettings::Options &NotePreviewSettings::options() const {
        return m_options;
    }

    void NotePreviewSettings::setOptions(Options options) {
        options.shortPreviewDurationMs = std::clamp(
            options.shortPreviewDurationMs,
            minShortPreviewDurationMs,
            maxShortPreviewDurationMs);
        if (m_options == options)
            return;
        m_options = options;

        auto *settings = Core::RuntimeInterface::settings();
        settings->beginGroup(settingsGroup());
        settings->setValue(QStringLiteral("clavierEnabled"), m_options.clavierEnabled);
        settings->setValue(QStringLiteral("drawEnabled"), m_options.drawEnabled);
        settings->setValue(QStringLiteral("doubleClickInsertEnabled"), m_options.doubleClickInsertEnabled);
        settings->setValue(QStringLiteral("moveEnabled"), m_options.moveEnabled);
        settings->setValue(QStringLiteral("adjustLengthEnabled"), m_options.adjustLengthEnabled);
        settings->setValue(QStringLiteral("splitEnabled"), m_options.splitEnabled);
        settings->setValue(QStringLiteral("lyricEditEnabled"), m_options.lyricEditEnabled);
        settings->setValue(QStringLiteral("shortPreviewDurationMs"), m_options.shortPreviewDurationMs);
        settings->endGroup();

        Q_EMIT optionsChanged();
    }

}

#include "moc_NotePreviewSettings.cpp"
