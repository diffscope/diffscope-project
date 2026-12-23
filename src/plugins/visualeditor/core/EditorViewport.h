// SPDX-FileCopyrightText: Team OpenVPI
// SPDX-License-Identifier: LGPL-3.0-or-later

#ifndef DIFFSCOPE_VISUALEDITOR_EDITORVIEWPORT_H
#define DIFFSCOPE_VISUALEDITOR_EDITORVIEWPORT_H

#include <optional>

#include <QList>

namespace dspx {
    class Track;
}

namespace VisualEditor {

    struct ArrangementViewport {
        double startTick{};
        double visibleTicks{};
        double endTick{};
        double pixelDensity{};
        double minPixelDensity{};
        double maxPixelDensity{};
        double trackScrollOffset{};
        double totalTrackHeight{};
        double viewportWidth{};
        double viewportHeight{};
        QList<dspx::Track *> visibleTracks;
    };

    struct ArrangementViewportOptions {
        std::optional<double> startTick;
        std::optional<double> pixelDensity;
        std::optional<double> trackScrollOffset;
    };

    struct PianoRollViewport {
        double startTick{};
        double visibleTicks{};
        double endTick{};
        double pixelDensity{};
        double minPixelDensity{};
        double maxPixelDensity{};
        double topKey{};
        double bottomKey{};
        double visibleKeys{};
        double keyPixelDensity{};
        double minKeyPixelDensity{};
        double maxKeyPixelDensity{};
        double viewportWidth{};
        double viewportHeight{};
    };

    struct PianoRollViewportOptions {
        std::optional<double> startTick;
        std::optional<double> pixelDensity;
        std::optional<double> topKey;
        std::optional<double> keyPixelDensity;
    };

    struct MixerViewport {
        double scrollOffset{};
        double contentWidth{};
        double viewportWidth{};
        double viewportHeight{};
        QList<dspx::Track *> visibleTracks;
    };

    struct MixerViewportOptions {
        std::optional<double> scrollOffset;
    };

    struct TimeRevealRange {
        int start{};
        int length{};
    };

    struct TimeRange {
        int start{};
        int length{};
    };

    struct PitchRange {
        int minKey{};
        int maxKey{};
    };

    struct PianoRollRevealTarget {
        std::optional<TimeRevealRange> time;
        std::optional<PitchRange> pitch;
    };

    struct PianoRollFitTarget {
        std::optional<TimeRange> time;
        std::optional<PitchRange> pitch;
    };

}

#endif // DIFFSCOPE_VISUALEDITOR_EDITORVIEWPORT_H
