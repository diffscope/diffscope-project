// SPDX-FileCopyrightText: Team OpenVPI
// SPDX-License-Identifier: LGPL-3.0-or-later

#ifndef DIFFSCOPE_AUDIO_VISUALIZER_NOTEPREVIEWSETTINGS_H
#define DIFFSCOPE_AUDIO_VISUALIZER_NOTEPREVIEWSETTINGS_H

#include <QObject>

namespace AudioVisualizer::Internal {

    class AudioVisualizerPlugin;

    class NotePreviewSettings : public QObject {
        Q_OBJECT
    public:
        static constexpr int minShortPreviewDurationMs = 100;
        static constexpr int maxShortPreviewDurationMs = 1000;
        static constexpr int defaultShortPreviewDurationMs = 500;

        struct Options {
            bool clavierEnabled = true;
            bool drawEnabled = true;
            bool doubleClickInsertEnabled = true;
            bool moveEnabled = true;
            bool adjustLengthEnabled = true;
            bool splitEnabled = true;
            bool lyricEditEnabled = false;
            int shortPreviewDurationMs = defaultShortPreviewDurationMs;

            bool operator==(const Options &) const = default;
        };

        ~NotePreviewSettings() override;

        static NotePreviewSettings *instance();

        const Options &options() const;
        void setOptions(Options options);

    Q_SIGNALS:
        void optionsChanged();

    private:
        explicit NotePreviewSettings(QObject *parent);

        static NotePreviewSettings *m_instance;
        Options m_options;

        friend class AudioVisualizerPlugin;
    };

}

#endif // DIFFSCOPE_AUDIO_VISUALIZER_NOTEPREVIEWSETTINGS_H
