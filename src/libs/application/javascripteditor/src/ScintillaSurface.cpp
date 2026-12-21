// SPDX-FileCopyrightText: 1990-2011 Scientific Toolworks, Inc.
// SPDX-FileCopyrightText: 2011 Archaeopteryx Software, Inc. d/b/a Wingware
// SPDX-FileCopyrightText: Team OpenVPI
// SPDX-License-Identifier: LGPL-3.0-or-later AND LicenseRef-Scintilla

#include "ScintillaSurface_p.h"

#include <algorithm>
#include <cstdarg>
#include <cstdio>
#include <iterator>
#include <memory>
#include <mutex>
#include <string>
#include <string_view>
#include <unordered_set>
#include <utility>
#include <vector>

#include <QBrush>
#include <QColor>
#include <QFont>
#include <QFontMetricsF>
#include <QGuiApplication>
#include <QImage>
#include <QLinearGradient>
#include <QPainter>
#include <QPainterPath>
#include <QPalette>
#include <QPaintDevice>
#include <QPaintEngine>
#include <QPen>
#include <QRectF>
#include <QScreen>
#include <QStyleHints>
#include <QTextLayout>
#include <QTextLine>
#include <QtMath>

#include <Scintilla.h>
#include <UniConversion.h>

#include <javascripteditor/private/ScintillaQuickHost_p.h>

using namespace Scintilla;
using namespace Scintilla::Internal;

namespace {

    std::mutex hostMutex;
    std::unordered_set<JavaScriptEditor::ScintillaQuickHost *> hosts;

    JavaScriptEditor::ScintillaQuickHost *hostOf(WindowID window) {
        auto *candidate = static_cast<JavaScriptEditor::ScintillaQuickHost *>(window);
        std::lock_guard lock(hostMutex);
        return hosts.contains(candidate) ? candidate : nullptr;
    }

}

namespace JavaScriptEditor {

    void registerScintillaHost(ScintillaQuickHost *host) {
        std::lock_guard lock(hostMutex);
        hosts.insert(host);
    }

    void unregisterScintillaHost(ScintillaQuickHost *host) {
        std::lock_guard lock(hostMutex);
        hosts.erase(host);
    }

    class ScintillaFont : public Font {
    public:
        std::unique_ptr<QFont> font;

        explicit ScintillaFont(const FontParameters &parameters) {
            font = std::make_unique<QFont>();
            font->setStyleStrategy(chooseStrategy(parameters.extraFontFlag));
            font->setFamily(QString::fromUtf8(parameters.faceName));
            font->setPointSizeF(parameters.size > 0 ? parameters.size : 10.0);
            font->setBold(static_cast<int>(parameters.weight) > 500);
            font->setStretch(fontStretch(parameters.stretch));
            font->setItalic(parameters.italic);
        }

    private:
        static QFont::StyleStrategy chooseStrategy(FontQuality quality) {
            switch (quality) {
                case FontQuality::QualityNonAntialiased:
                    return QFont::NoAntialias;
                case FontQuality::QualityAntialiased:
                case FontQuality::QualityLcdOptimized:
                    return QFont::PreferAntialias;
                default:
                    return QFont::PreferDefault;
            }
        }

        static QFont::Stretch fontStretch(FontStretch stretch) {
            switch (stretch) {
                case FontStretch::UltraCondensed:
                    return QFont::UltraCondensed;
                case FontStretch::ExtraCondensed:
                    return QFont::ExtraCondensed;
                case FontStretch::Condensed:
                    return QFont::Condensed;
                case FontStretch::SemiCondensed:
                    return QFont::SemiCondensed;
                case FontStretch::SemiExpanded:
                    return QFont::SemiExpanded;
                case FontStretch::Expanded:
                    return QFont::Expanded;
                case FontStretch::ExtraExpanded:
                    return QFont::ExtraExpanded;
                case FontStretch::UltraExpanded:
                    return QFont::UltraExpanded;
                default:
                    return QFont::Unstretched;
            }
        }
    };

    namespace {

        const Supports kSupportedFeatures[] = {
            Supports::LineDrawsFinal,
            Supports::FractionalStrokeWidth,
            Supports::TranslucentStroke,
            Supports::PixelModification,
        };

        QColor qtColor(ColourRGBA color) {
            return {color.GetRed(), color.GetGreen(), color.GetBlue(), color.GetAlpha()};
        }

        QRectF qtRect(PRectangle rectangle) {
            return {rectangle.left, rectangle.top, rectangle.Width(), rectangle.Height()};
        }

        QPointF qtPoint(Point point) {
            return {point.x, point.y};
        }

        const QFont *fontOf(const Font *font) {
            const auto *scintillaFont = dynamic_cast<const ScintillaFont *>(font);
            return scintillaFont && scintillaFont->font ? scintillaFont->font.get() : nullptr;
        }

        QString decode(std::string_view text, bool utf8) {
            if (utf8)
                return QString::fromUtf8(text.data(), static_cast<int>(text.length()));
            return QString::fromLatin1(text.data(), static_cast<int>(text.length()));
        }

        void measureWidths(const QFont *font, QPaintDevice *device, std::string_view text, XYPOSITION *positions, bool utf8) {
            if (!font || !device || !positions)
                return;
            const QString string = decode(text, utf8);
            QTextLayout layout(string, *font, device);
            layout.beginLayout();
            QTextLine line = layout.createLine();
            layout.endLayout();

            int codeUnit = 0;
            size_t byteIndex = 0;
            while (codeUnit < string.size() && byteIndex < text.length()) {
                const unsigned char lead = static_cast<unsigned char>(text[byteIndex]);
                const unsigned int byteCount = utf8 ? UTF8BytesOfLead[lead] : 1;
                const int codeUnits = utf8 ? UTF16LengthFromUTF8ByteCount(byteCount) : 1;
                const qreal position = line.cursorToX(codeUnit + codeUnits);
                for (unsigned int byteOffset = 0; byteOffset < byteCount && byteIndex < text.length(); ++byteOffset)
                    positions[byteIndex++] = position;
                codeUnit += codeUnits;
            }
            const XYPOSITION lastPosition = byteIndex > 0 ? positions[byteIndex - 1] : 0;
            while (byteIndex < text.length())
                positions[byteIndex++] = lastPosition;
        }

    }

    ScintillaSurface::ScintillaSurface() = default;

    ScintillaSurface::ScintillaSurface(int width, int height, SurfaceMode mode_, qreal scale_) {
        const int imageWidth = std::max(1, width);
        const int imageHeight = std::max(1, height);
        m_image = new QImage(imageWidth, imageHeight, QImage::Format_ARGB32_Premultiplied);
        m_image->fill(QColor(0, 0, 0, 0));
        m_device = m_image;
        m_mode = mode_;
        m_scale = scale_;
    }

    ScintillaSurface::~ScintillaSurface() {
        Clear();
    }

    void ScintillaSurface::Clear() {
        if (m_painterOwned)
            delete m_painter;
        delete m_image;
        m_device = nullptr;
        m_painter = nullptr;
        m_image = nullptr;
        m_painterOwned = false;
    }

    void ScintillaSurface::Init(WindowID wid) {
        Release();
        if (const auto *host = hostOf(wid)) {
            m_device = host->paintDevice();
            m_painter = host->activePainter();
        }
        m_scale = 0.0;
    }

    void ScintillaSurface::Init(SurfaceID sid, WindowID) {
        Release();
        m_device = static_cast<QPaintDevice *>(sid);
        m_scale = 0.0;
    }

    std::unique_ptr<Surface> ScintillaSurface::AllocatePixMap(int width, int height) {
        return std::make_unique<ScintillaSurface>(width, height, m_mode, m_scale);
    }

    void ScintillaSurface::SetMode(SurfaceMode mode) {
        m_mode = mode;
    }

    void ScintillaSurface::Release() noexcept {
        Clear();
    }

    int ScintillaSurface::SupportsFeature(Supports feature) noexcept {
        return std::find(std::begin(kSupportedFeatures), std::end(kSupportedFeatures), feature) != std::end(kSupportedFeatures);
    }

    bool ScintillaSurface::Initialised() {
        return m_device != nullptr;
    }

    int ScintillaSurface::LogPixelsY() {
        return m_device ? m_device->logicalDpiY() : 96;
    }

    int ScintillaSurface::PixelDivisions() {
        return 1;
    }

    int ScintillaSurface::DeviceHeightFont(int points) {
        return points;
    }

    QImage *ScintillaSurface::image() const {
        return m_image;
    }

    QPaintDevice *ScintillaSurface::paintDevice() const {
        return m_device;
    }

    bool ScintillaSurface::utf8() const {
        return m_mode.codePage == SC_CP_UTF8;
    }

    QPainter *ScintillaSurface::getPainter() {
        if (m_painter)
            return m_painter;
        if (!m_device)
            return nullptr;
        if (m_device->paintingActive()) {
            m_painter = m_device->paintEngine()->painter();
        } else {
            m_painter = new QPainter(m_device);
            m_painterOwned = true;
        }
        if (m_painter) {
            m_painter->setRenderHint(QPainter::TextAntialiasing, true);
            m_painter->setRenderHint(QPainter::Antialiasing, true);
        }
        return m_painter;
    }

    void ScintillaSurface::setFont(const Font *font) {
        const QFont *qFont = fontOf(font);
        QPainter *painter = getPainter();
        if (qFont && painter)
            painter->setFont(*qFont);
    }

    void ScintillaSurface::setPen(ColourRGBA fore) {
        QPainter *painter = getPainter();
        if (!painter)
            return;
        QPen pen(qtColor(fore));
        pen.setCapStyle(Qt::FlatCap);
        painter->setPen(pen);
    }

    void ScintillaSurface::setPenWidth(ColourRGBA fore, XYPOSITION strokeWidth) {
        QPainter *painter = getPainter();
        if (!painter)
            return;
        QPen pen(qtColor(fore));
        pen.setCapStyle(Qt::FlatCap);
        pen.setJoinStyle(Qt::MiterJoin);
        pen.setWidthF(strokeWidth);
        painter->setPen(pen);
    }

    void ScintillaSurface::setBrush(ColourRGBA back) {
        QPainter *painter = getPainter();
        if (painter)
            painter->setBrush(QBrush(qtColor(back)));
    }

    void ScintillaSurface::LineDraw(Point start, Point end, Stroke stroke) {
        setPenWidth(stroke.colour, stroke.width);
        if (QPainter *painter = getPainter())
            painter->drawLine(QLineF(start.x, start.y, end.x, end.y));
    }

    void ScintillaSurface::PolyLine(const Point *pts, size_t npts, Stroke stroke) {
        if (npts == 0)
            return;
        setPenWidth(stroke.colour, stroke.width);
        std::vector<QPointF> points;
        points.reserve(npts);
        std::transform(pts, pts + npts, std::back_inserter(points), qtPoint);
        if (QPainter *painter = getPainter())
            painter->drawPolyline(points.data(), static_cast<int>(points.size()));
    }

    void ScintillaSurface::Polygon(const Point *pts, size_t npts, FillStroke fillStroke) {
        if (npts == 0)
            return;
        setPenWidth(fillStroke.stroke.colour, fillStroke.stroke.width);
        setBrush(fillStroke.fill.colour);
        std::vector<QPointF> points;
        points.reserve(npts);
        std::transform(pts, pts + npts, std::back_inserter(points), qtPoint);
        if (QPainter *painter = getPainter())
            painter->drawPolygon(points.data(), static_cast<int>(points.size()));
    }

    void ScintillaSurface::RectangleDraw(PRectangle rc, FillStroke fillStroke) {
        setPenWidth(fillStroke.stroke.colour, fillStroke.stroke.width);
        setBrush(fillStroke.fill.colour);
        if (QPainter *painter = getPainter())
            painter->drawRect(qtRect(rc.Inset(fillStroke.stroke.width / 2)));
    }

    void ScintillaSurface::RectangleFrame(PRectangle rc, Stroke stroke) {
        setPenWidth(stroke.colour, stroke.width);
        if (QPainter *painter = getPainter()) {
            painter->setBrush(QBrush());
            painter->drawRect(qtRect(rc.Inset(stroke.width / 2)));
        }
    }

    void ScintillaSurface::FillRectangle(PRectangle rc, Fill fill) {
        if (QPainter *painter = getPainter()) {
            // Fractional device scaling requires adjacent fills to share a pixel boundary.
            const bool antialiasing = painter->testRenderHint(QPainter::Antialiasing);
            painter->setRenderHint(QPainter::Antialiasing, false);
            painter->fillRect(qtRect(rc), qtColor(fill.colour));
            painter->setRenderHint(QPainter::Antialiasing, antialiasing);
        }
    }

    void ScintillaSurface::FillRectangleAligned(PRectangle rc, Fill fill) {
        FillRectangle(PixelAlign(rc, 1), fill);
    }

    void ScintillaSurface::FillRectangle(PRectangle rc, Surface &surfacePattern) {
        QPainter *painter = getPainter();
        if (!painter)
            return;
        auto *source = dynamic_cast<ScintillaSurface *>(&surfacePattern);
        if (source && source->image()) {
            painter->fillRect(qtRect(rc), QBrush(*source->image()));
            return;
        }
        painter->fillRect(qtRect(rc), QColor(Qt::transparent));
    }

    void ScintillaSurface::RoundedRectangle(PRectangle rc, FillStroke fillStroke) {
        setPenWidth(fillStroke.stroke.colour, fillStroke.stroke.width);
        setBrush(fillStroke.fill.colour);
        if (QPainter *painter = getPainter())
            painter->drawRoundedRect(qtRect(rc), 3.0, 3.0);
    }

    void ScintillaSurface::AlphaRectangle(PRectangle rc, XYPOSITION cornerSize, FillStroke fillStroke) {
        QPainter *painter = getPainter();
        if (!painter)
            return;
        QBrush brush(qtColor(fillStroke.fill.colour));
        painter->setBrush(brush);
        const QRectF rect = qtRect(rc);
        if (fillStroke.fill.colour.AsInteger() == fillStroke.stroke.colour.AsInteger()) {
            painter->setPen(Qt::NoPen);
            if (cornerSize > 0.0f) {
                const qreal radius = cornerSize + 1;
                painter->drawRoundedRect(rect, radius, radius);
            } else {
                painter->fillRect(rect, brush);
            }
        } else {
            QPen pen(qtColor(fillStroke.stroke.colour));
            pen.setWidthF(fillStroke.stroke.width);
            painter->setPen(pen);
            if (cornerSize > 0.0f) {
                const qreal radius = cornerSize + 1;
                painter->drawRoundedRect(qtRect(rc.Inset(fillStroke.stroke.width / 2)), radius, radius);
            } else {
                painter->drawRect(qtRect(rc.Inset(fillStroke.stroke.width / 2)));
            }
        }
    }

    void ScintillaSurface::GradientRectangle(PRectangle rc, const std::vector<ColourStop> &stops, Surface::GradientOptions options) {
        QPainter *painter = getPainter();
        if (!painter)
            return;
        QLinearGradient gradient;
        if (options == Surface::GradientOptions::leftToRight)
            gradient = QLinearGradient(rc.left, rc.top, rc.right, rc.top);
        else
            gradient = QLinearGradient(rc.left, rc.top, rc.left, rc.bottom);
        gradient.setSpread(QGradient::RepeatSpread);
        for (const ColourStop &stop : stops)
            gradient.setColorAt(stop.position, qtColor(stop.colour));
        painter->fillRect(qtRect(rc), QBrush(gradient));
    }

    void ScintillaSurface::DrawRGBAImage(PRectangle rc, int width, int height, const unsigned char *pixelsImage) {
        if (!pixelsImage || width <= 0 || height <= 0)
            return;
        const QImage image(pixelsImage, width, height, width * 4, QImage::Format_RGBA8888);
        if (QPainter *painter = getPainter()) {
            const bool smoothTransformation = painter->testRenderHint(QPainter::SmoothPixmapTransform);
            painter->setRenderHint(QPainter::SmoothPixmapTransform, true);
            painter->drawImage(qtRect(rc), image);
            painter->setRenderHint(QPainter::SmoothPixmapTransform, smoothTransformation);
        }
    }

    void ScintillaSurface::Ellipse(PRectangle rc, FillStroke fillStroke) {
        setPenWidth(fillStroke.stroke.colour, fillStroke.stroke.width);
        setBrush(fillStroke.fill.colour);
        if (QPainter *painter = getPainter())
            painter->drawEllipse(qtRect(rc.Inset(fillStroke.stroke.width / 2)));
    }

    void ScintillaSurface::Stadium(PRectangle rc, FillStroke fillStroke, Surface::Ends ends) {
        const XYPOSITION halfStroke = fillStroke.stroke.width / 2.0f;
        const XYPOSITION radius = rc.Height() / 2.0f - halfStroke;
        PRectangle inner = rc;
        inner.left += radius;
        inner.right -= radius;
        const XYPOSITION arcHeight = rc.Height() - fillStroke.stroke.width;

        setPenWidth(fillStroke.stroke.colour, fillStroke.stroke.width);
        setBrush(fillStroke.fill.colour);

        QPainterPath path;
        const auto leftSide = static_cast<Surface::Ends>(static_cast<unsigned int>(ends) & 0xfu);
        const auto rightSide = static_cast<Surface::Ends>(static_cast<unsigned int>(ends) & 0xf0u);
        switch (leftSide) {
            case Surface::Ends::leftFlat:
                path.moveTo(rc.left + halfStroke, rc.top + halfStroke);
                path.lineTo(rc.left + halfStroke, rc.bottom - halfStroke);
                break;
            case Surface::Ends::leftAngle:
                path.moveTo(inner.left + halfStroke, rc.top + halfStroke);
                path.lineTo(rc.left + halfStroke, rc.Centre().y);
                path.lineTo(inner.left + halfStroke, rc.bottom - halfStroke);
                break;
            case Surface::Ends::semiCircles:
            default:
                path.moveTo(inner.left + halfStroke, rc.top + halfStroke);
                path.arcTo(QRectF(rc.left + halfStroke, rc.top + halfStroke, arcHeight, arcHeight), 90, 180);
                break;
        }
        switch (rightSide) {
            case Surface::Ends::rightFlat:
                path.lineTo(rc.right - halfStroke, rc.bottom - halfStroke);
                path.lineTo(rc.right - halfStroke, rc.top + halfStroke);
                break;
            case Surface::Ends::rightAngle:
                path.lineTo(inner.right - halfStroke, rc.bottom - halfStroke);
                path.lineTo(rc.right - halfStroke, rc.Centre().y);
                path.lineTo(inner.right - halfStroke, rc.top + halfStroke);
                break;
            case Surface::Ends::semiCircles:
            default:
                path.lineTo(inner.right - halfStroke, rc.bottom - halfStroke);
                path.arcTo(QRectF(rc.right - arcHeight - halfStroke, rc.top + halfStroke, arcHeight, arcHeight), 270, 180);
                break;
        }
        path.closeSubpath();
        if (QPainter *painter = getPainter())
            painter->drawPath(path);
    }

    void ScintillaSurface::Copy(PRectangle rc, Point from, Surface &surfaceSource) {
        QPainter *painter = getPainter();
        auto *source = dynamic_cast<ScintillaSurface *>(&surfaceSource);
        if (!painter || !source || !source->image())
            return;
        painter->drawImage(QPointF(rc.left, rc.top), *source->image(), QRectF(from.x, from.y, rc.Width(), rc.Height()));
    }

    std::unique_ptr<IScreenLineLayout> ScintillaSurface::Layout(const IScreenLine *) {
        return {};
    }

    void ScintillaSurface::DrawTextNoClip(PRectangle rc, const Font *font, XYPOSITION ybase, std::string_view text, ColourRGBA fore, ColourRGBA back) {
        FillRectangleAligned(rc, Fill(back));
        DrawTextTransparent(rc, font, ybase, text, fore);
    }

    void ScintillaSurface::DrawTextClipped(PRectangle rc, const Font *font, XYPOSITION ybase, std::string_view text, ColourRGBA fore, ColourRGBA back) {
        SetClip(rc);
        DrawTextNoClip(rc, font, ybase, text, fore, back);
        PopClip();
    }

    void ScintillaSurface::DrawTextTransparent(PRectangle rc, const Font *font, XYPOSITION ybase, std::string_view text, ColourRGBA fore) {
        setFont(font);
        setPen(fore);
        if (QPainter *painter = getPainter()) {
            painter->setBackgroundMode(Qt::TransparentMode);
            painter->drawText(QPointF(rc.left, ybase), decode(text, utf8()));
        }
    }

    void ScintillaSurface::MeasureWidths(const Font *font, std::string_view text, XYPOSITION *positions) {
        measureWidths(fontOf(font), m_device, text, positions, utf8());
    }

    XYPOSITION ScintillaSurface::WidthText(const Font *font, std::string_view text) {
        const QFont *qFont = fontOf(font);
        if (!qFont || !m_device)
            return 0;
        return QFontMetricsF(*qFont, m_device).horizontalAdvance(decode(text, utf8()));
    }

    void ScintillaSurface::DrawTextNoClipUTF8(PRectangle rc, const Font *font, XYPOSITION ybase, std::string_view text, ColourRGBA fore, ColourRGBA back) {
        FillRectangleAligned(rc, Fill(back));
        DrawTextTransparentUTF8(rc, font, ybase, text, fore);
    }

    void ScintillaSurface::DrawTextClippedUTF8(PRectangle rc, const Font *font, XYPOSITION ybase, std::string_view text, ColourRGBA fore, ColourRGBA back) {
        SetClip(rc);
        DrawTextNoClipUTF8(rc, font, ybase, text, fore, back);
        PopClip();
    }

    void ScintillaSurface::DrawTextTransparentUTF8(PRectangle rc, const Font *font, XYPOSITION ybase, std::string_view text, ColourRGBA fore) {
        setFont(font);
        setPen(fore);
        if (QPainter *painter = getPainter()) {
            painter->setBackgroundMode(Qt::TransparentMode);
            painter->drawText(QPointF(rc.left, ybase), decode(text, true));
        }
    }

    void ScintillaSurface::MeasureWidthsUTF8(const Font *font, std::string_view text, XYPOSITION *positions) {
        measureWidths(fontOf(font), m_device, text, positions, true);
    }

    XYPOSITION ScintillaSurface::WidthTextUTF8(const Font *font, std::string_view text) {
        const QFont *qFont = fontOf(font);
        if (!qFont || !m_device)
            return 0;
        return QFontMetricsF(*qFont, m_device).horizontalAdvance(decode(text, true));
    }

    XYPOSITION ScintillaSurface::Ascent(const Font *font) {
        const QFont *qFont = fontOf(font);
        return qFont && m_device ? QFontMetricsF(*qFont, m_device).ascent() : 0;
    }

    XYPOSITION ScintillaSurface::Descent(const Font *font) {
        const QFont *qFont = fontOf(font);
        return qFont && m_device ? QFontMetricsF(*qFont, m_device).descent() + 1 : 0;
    }

    XYPOSITION ScintillaSurface::InternalLeading(const Font *) {
        return 0;
    }

    XYPOSITION ScintillaSurface::Height(const Font *font) {
        const QFont *qFont = fontOf(font);
        return qFont && m_device ? QFontMetricsF(*qFont, m_device).height() : 0;
    }

    XYPOSITION ScintillaSurface::AverageCharWidth(const Font *font) {
        const QFont *qFont = fontOf(font);
        return qFont && m_device ? QFontMetricsF(*qFont, m_device).averageCharWidth() : 0;
    }

    void ScintillaSurface::SetClip(PRectangle rc) {
        if (QPainter *painter = getPainter()) {
            painter->save();
            painter->setClipRect(qtRect(rc), Qt::IntersectClip);
        }
    }

    void ScintillaSurface::PopClip() {
        if (QPainter *painter = getPainter())
            painter->restore();
    }

    void ScintillaSurface::FlushCachedState() {
        if (m_device && m_device->paintingActive()) {
            if (QPainter *painter = getPainter()) {
                painter->setPen(QPen());
                painter->setBrush(QBrush());
            }
        }
    }

    void ScintillaSurface::FlushDrawing() {
    }

}

namespace Scintilla::Internal {

    std::shared_ptr<Font> Font::Allocate(const FontParameters &parameters) {
        return std::make_shared<JavaScriptEditor::ScintillaFont>(parameters);
    }

    std::unique_ptr<Surface> Surface::Allocate(Technology) {
        return std::make_unique<JavaScriptEditor::ScintillaSurface>();
    }

    Window::~Window() noexcept = default;

    void Window::Destroy() noexcept {
        wid = nullptr;
    }

    PRectangle Window::GetPosition() const {
        if (const auto *host = hostOf(wid)) {
            const QSizeF size = host->viewportSize();
            if (size.width() > 0 && size.height() > 0)
                return PRectangle(0, 0, size.width(), size.height());
        }
        return PRectangle(0, 0, 1000, 1000);
    }

    void Window::SetPosition(PRectangle) {
    }

    void Window::SetPositionRelative(PRectangle, const Window *) {
    }

    PRectangle Window::GetClientPosition() const {
        return GetPosition();
    }

    void Window::Show(bool) {
    }

    void Window::InvalidateAll() {
        if (auto *host = hostOf(wid))
            host->repaint({0, 0, host->viewportSize().width(), host->viewportSize().height()});
    }

    void Window::InvalidateRectangle(PRectangle rc) {
        if (auto *host = hostOf(wid))
            host->repaint({rc.left, rc.top, rc.Width(), rc.Height()});
    }

    void Window::SetCursor(Cursor cursor) {
        if (auto *host = hostOf(wid)) {
            Qt::CursorShape shape;
            switch (cursor) {
                case Cursor::text:
                    shape = Qt::IBeamCursor;
                    break;
                case Cursor::up:
                    shape = Qt::UpArrowCursor;
                    break;
                case Cursor::wait:
                    shape = Qt::WaitCursor;
                    break;
                case Cursor::horizontal:
                    shape = Qt::SizeHorCursor;
                    break;
                case Cursor::vertical:
                    shape = Qt::SizeVerCursor;
                    break;
                case Cursor::hand:
                    shape = Qt::PointingHandCursor;
                    break;
                default:
                    shape = Qt::ArrowCursor;
                    break;
            }
            host->setEditorCursor(shape);
        }
    }

    PRectangle Window::GetMonitorRect(Point) {
        return GetPosition();
    }

    namespace {

        class ScintillaListBox : public ListBox {
        public:
            void SetFont(const Font *) override {
            }

            void Create(Window &, int, Point, int lineHeight, bool unicodeMode, Technology) override {
                m_lineHeight = std::max(1, lineHeight);
                m_unicodeMode = unicodeMode;
                wid = this;
            }

            void SetAverageCharWidth(int) override {
            }

            void SetVisibleRows(int rows) override {
                m_visibleRows = std::max(1, rows);
            }

            int GetVisibleRows() const override {
                return m_visibleRows;
            }

            PRectangle GetDesiredRect() override {
                const int rows = std::clamp(static_cast<int>(m_items.size()), 1, m_visibleRows);
                return PRectangle(0, 0, 160, rows * m_lineHeight);
            }

            int CaretFromEdge() override {
                return 8;
            }

            void Clear() noexcept override {
                m_items.clear();
                m_selection = -1;
            }

            void Append(char *text, int) override {
                m_items.emplace_back(text ? text : "");
            }

            int Length() override {
                return static_cast<int>(m_items.size());
            }

            void Select(int index) override {
                m_selection = std::clamp(index, -1, Length() - 1);
            }

            int GetSelection() override {
                return m_selection;
            }

            int Find(const char *prefix) override {
                const std::string_view prefixView(prefix ? prefix : "");
                for (size_t i = 0; i < m_items.size(); ++i) {
                    if (m_items[i].starts_with(prefixView))
                        return static_cast<int>(i);
                }
                return -1;
            }

            std::string GetValue(int index) override {
                if (index < 0 || index >= Length())
                    return {};
                return m_items[static_cast<size_t>(index)];
            }

            void RegisterImage(int, const char *) override {
            }

            void RegisterRGBAImage(int, int, int, const unsigned char *) override {
            }

            void ClearRegisteredImages() override {
            }

            void SetDelegate(IListBoxDelegate *delegate) override {
                m_delegate = delegate;
            }

            void SetList(const char *list, char separator, char typesep) override {
                Clear();
                if (!list)
                    return;
                std::string word;
                for (const char *p = list;; ++p) {
                    if (*p == '\0' || *p == separator) {
                        if (!word.empty()) {
                            const size_t typeSeparator = word.find(typesep);
                            if (typeSeparator != std::string::npos)
                                word.resize(typeSeparator);
                            m_items.push_back(word);
                            word.clear();
                        }
                        if (*p == '\0')
                            break;
                    } else {
                        word.push_back(*p);
                    }
                }
            }

            void SetOptions(ListOptions options) override {
            }

        private:
            std::vector<std::string> m_items;
            int m_selection = -1;
            int m_visibleRows = 5;
            int m_lineHeight = 1;
            bool m_unicodeMode = false;
            IListBoxDelegate *m_delegate = nullptr;
        };

    }

    ListBox::ListBox() noexcept = default;
    ListBox::~ListBox() noexcept = default;

    std::unique_ptr<ListBox> ListBox::Allocate() {
        return std::make_unique<ScintillaListBox>();
    }

    Menu::Menu() noexcept : mid(nullptr) {
    }

    void Menu::CreatePopUp() {
        Destroy();
    }

    void Menu::Destroy() noexcept {
        mid = nullptr;
    }

    void Menu::Show(Point, const Window &) {
        Destroy();
    }

    namespace Platform {

        ColourRGBA Chrome() {
            const QColor color(Qt::gray);
            return {static_cast<unsigned int>(color.red()), static_cast<unsigned int>(color.green()), static_cast<unsigned int>(color.blue())};
        }

        ColourRGBA ChromeHighlight() {
            const QColor color(Qt::lightGray);
            return {static_cast<unsigned int>(color.red()), static_cast<unsigned int>(color.green()), static_cast<unsigned int>(color.blue())};
        }

        const char *DefaultFont() {
            static const QByteArray family = QGuiApplication::font().family().toUtf8();
            return family.constData();
        }

        int DefaultFontSize() {
            const int size = QGuiApplication::font().pointSize();
            return size > 0 ? size : 10;
        }

        unsigned int DoubleClickTime() {
            return static_cast<unsigned int>(QGuiApplication::styleHints()->mouseDoubleClickInterval());
        }

        void DebugDisplay(const char *text) noexcept {
            qWarning("Scintilla: %s", text);
        }

        void DebugPrintf(const char *format, ...) noexcept {
            char buffer[2000];
            va_list arguments;
            va_start(arguments, format);
            std::vsnprintf(buffer, std::size(buffer), format, arguments);
            va_end(arguments);
            DebugDisplay(buffer);
        }

        bool ShowAssertionPopUps(bool) noexcept {
            return false;
        }

        void Assert(const char *condition, const char *file, int line) noexcept {
            char buffer[2000];
            std::snprintf(buffer, std::size(buffer), "Assertion [%s] failed at %s %d", condition, file, line);
            DebugDisplay(buffer);
        }

    }

}
