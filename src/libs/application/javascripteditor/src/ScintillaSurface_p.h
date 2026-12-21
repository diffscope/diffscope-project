// SPDX-FileCopyrightText: 1990-2011 Scientific Toolworks, Inc.
// SPDX-FileCopyrightText: 2011 Archaeopteryx Software, Inc. d/b/a Wingware
// SPDX-FileCopyrightText: Team OpenVPI
// SPDX-License-Identifier: LGPL-3.0-or-later AND LicenseRef-Scintilla

#ifndef DIFFSCOPE_JAVASCRIPTEDITOR_SCINTILLASURFACE_P_H
#define DIFFSCOPE_JAVASCRIPTEDITOR_SCINTILLASURFACE_P_H

#include <algorithm>
#include <cstddef>
#include <iterator>
#include <memory>
#include <optional>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include <QtGlobal>

#include <Debugging.h>
#include <Geometry.h>
#include <ScintillaTypes.h>
#include <ScintillaMessages.h>
#include <Platform.h>

class QImage;
class QPaintDevice;
class QPainter;

namespace JavaScriptEditor {

    class ScintillaSurface : public Scintilla::Internal::Surface {
    public:
        ScintillaSurface();
        ScintillaSurface(int width, int height, Scintilla::Internal::SurfaceMode mode, qreal scale);
        ~ScintillaSurface() override;

        void Init(Scintilla::Internal::WindowID wid) override;
        void Init(Scintilla::Internal::SurfaceID sid, Scintilla::Internal::WindowID wid) override;
        std::unique_ptr<Scintilla::Internal::Surface> AllocatePixMap(int width, int height) override;
        void SetMode(Scintilla::Internal::SurfaceMode mode) override;
        void Release() noexcept override;
        int SupportsFeature(Scintilla::Supports feature) noexcept override;
        bool Initialised() override;
        int LogPixelsY() override;
        int PixelDivisions() override;
        int DeviceHeightFont(int points) override;
        void LineDraw(Scintilla::Internal::Point start, Scintilla::Internal::Point end, Scintilla::Internal::Stroke stroke) override;
        void PolyLine(const Scintilla::Internal::Point *pts, size_t npts, Scintilla::Internal::Stroke stroke) override;
        void Polygon(const Scintilla::Internal::Point *pts, size_t npts, Scintilla::Internal::FillStroke fillStroke) override;
        void RectangleDraw(Scintilla::Internal::PRectangle rc, Scintilla::Internal::FillStroke fillStroke) override;
        void RectangleFrame(Scintilla::Internal::PRectangle rc, Scintilla::Internal::Stroke stroke) override;
        void FillRectangle(Scintilla::Internal::PRectangle rc, Scintilla::Internal::Fill fill) override;
        void FillRectangleAligned(Scintilla::Internal::PRectangle rc, Scintilla::Internal::Fill fill) override;
        void FillRectangle(Scintilla::Internal::PRectangle rc, Scintilla::Internal::Surface &surfacePattern) override;
        void RoundedRectangle(Scintilla::Internal::PRectangle rc, Scintilla::Internal::FillStroke fillStroke) override;
        void AlphaRectangle(Scintilla::Internal::PRectangle rc, Scintilla::Internal::XYPOSITION cornerSize, Scintilla::Internal::FillStroke fillStroke) override;
        void GradientRectangle(Scintilla::Internal::PRectangle rc, const std::vector<Scintilla::Internal::ColourStop> &stops, Scintilla::Internal::Surface::GradientOptions options) override;
        void DrawRGBAImage(Scintilla::Internal::PRectangle rc, int width, int height, const unsigned char *pixelsImage) override;
        void Ellipse(Scintilla::Internal::PRectangle rc, Scintilla::Internal::FillStroke fillStroke) override;
        void Stadium(Scintilla::Internal::PRectangle rc, Scintilla::Internal::FillStroke fillStroke, Scintilla::Internal::Surface::Ends ends) override;
        void Copy(Scintilla::Internal::PRectangle rc, Scintilla::Internal::Point from, Scintilla::Internal::Surface &surfaceSource) override;
        std::unique_ptr<Scintilla::Internal::IScreenLineLayout> Layout(const Scintilla::Internal::IScreenLine *screenLine) override;
        void DrawTextNoClip(Scintilla::Internal::PRectangle rc, const Scintilla::Internal::Font *font, Scintilla::Internal::XYPOSITION ybase, std::string_view text, Scintilla::Internal::ColourRGBA fore, Scintilla::Internal::ColourRGBA back) override;
        void DrawTextClipped(Scintilla::Internal::PRectangle rc, const Scintilla::Internal::Font *font, Scintilla::Internal::XYPOSITION ybase, std::string_view text, Scintilla::Internal::ColourRGBA fore, Scintilla::Internal::ColourRGBA back) override;
        void DrawTextTransparent(Scintilla::Internal::PRectangle rc, const Scintilla::Internal::Font *font, Scintilla::Internal::XYPOSITION ybase, std::string_view text, Scintilla::Internal::ColourRGBA fore) override;
        void MeasureWidths(const Scintilla::Internal::Font *font, std::string_view text, Scintilla::Internal::XYPOSITION *positions) override;
        Scintilla::Internal::XYPOSITION WidthText(const Scintilla::Internal::Font *font, std::string_view text) override;
        void DrawTextNoClipUTF8(Scintilla::Internal::PRectangle rc, const Scintilla::Internal::Font *font, Scintilla::Internal::XYPOSITION ybase, std::string_view text, Scintilla::Internal::ColourRGBA fore, Scintilla::Internal::ColourRGBA back) override;
        void DrawTextClippedUTF8(Scintilla::Internal::PRectangle rc, const Scintilla::Internal::Font *font, Scintilla::Internal::XYPOSITION ybase, std::string_view text, Scintilla::Internal::ColourRGBA fore, Scintilla::Internal::ColourRGBA back) override;
        void DrawTextTransparentUTF8(Scintilla::Internal::PRectangle rc, const Scintilla::Internal::Font *font, Scintilla::Internal::XYPOSITION ybase, std::string_view text, Scintilla::Internal::ColourRGBA fore) override;
        void MeasureWidthsUTF8(const Scintilla::Internal::Font *font, std::string_view text, Scintilla::Internal::XYPOSITION *positions) override;
        Scintilla::Internal::XYPOSITION WidthTextUTF8(const Scintilla::Internal::Font *font, std::string_view text) override;
        Scintilla::Internal::XYPOSITION Ascent(const Scintilla::Internal::Font *font) override;
        Scintilla::Internal::XYPOSITION Descent(const Scintilla::Internal::Font *font) override;
        Scintilla::Internal::XYPOSITION InternalLeading(const Scintilla::Internal::Font *font) override;
        Scintilla::Internal::XYPOSITION Height(const Scintilla::Internal::Font *font) override;
        Scintilla::Internal::XYPOSITION AverageCharWidth(const Scintilla::Internal::Font *font) override;
        void SetClip(Scintilla::Internal::PRectangle rc) override;
        void PopClip() override;
        void FlushCachedState() override;
        void FlushDrawing() override;

        QImage *image() const;
        QPaintDevice *paintDevice() const;

    private:
        void Clear();
        QPainter *getPainter();
        void setFont(const Scintilla::Internal::Font *font);
        void setPen(Scintilla::Internal::ColourRGBA fore);
        void setPenWidth(Scintilla::Internal::ColourRGBA fore, Scintilla::Internal::XYPOSITION strokeWidth);
        void setBrush(Scintilla::Internal::ColourRGBA back);
        bool utf8() const;

        QPaintDevice *m_device = nullptr;
        QPainter *m_painter = nullptr;
        QImage *m_image = nullptr;
        bool m_painterOwned = false;
        Scintilla::Internal::SurfaceMode m_mode;
        qreal m_scale = 0.0;
    };

}

#endif // DIFFSCOPE_JAVASCRIPTEDITOR_SCINTILLASURFACE_P_H
