// SPDX-FileCopyrightText: Team OpenVPI
// SPDX-License-Identifier: LGPL-3.0-or-later

#ifndef DIFFSCOPE_AUDIO_VISUALIZER_NOTEPREVIEWPAGE_H
#define DIFFSCOPE_AUDIO_VISUALIZER_NOTEPREVIEWPAGE_H

#include <CoreApi/isettingpage.h>

namespace AudioVisualizer::Internal {

    class NotePreviewPage : public Core::ISettingPage {
        Q_OBJECT
    public:
        explicit NotePreviewPage(QObject *parent = nullptr);

        QString sortKeyword() const override;
        bool matches(const QString &word) override;
        QObject *widget() override;
        void beginSetting() override;
        bool accept() override;

    private:
        QObject *m_widget{};
    };

}

#endif // DIFFSCOPE_AUDIO_VISUALIZER_NOTEPREVIEWPAGE_H
