// SPDX-FileCopyrightText: 1990-2011 Scientific Toolworks, Inc.
// SPDX-FileCopyrightText: 2011 Archaeopteryx Software, Inc. d/b/a Wingware
// SPDX-FileCopyrightText: Team OpenVPI
// SPDX-License-Identifier: LGPL-3.0-or-later AND LicenseRef-Scintilla

#include "ScintillaBackend_p.h"

#include <algorithm>
#include <cmath>
#include <cstring>
#include <iterator>
#include <limits>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include <QByteArray>
#include <QClipboard>
#include <QCoreApplication>
#include <QDrag>
#include <QDragEnterEvent>
#include <QDragLeaveEvent>
#include <QDragMoveEvent>
#include <QDropEvent>
#include <QEvent>
#include <QFont>
#include <QGuiApplication>
#include <QInputMethodEvent>
#include <QKeyEvent>
#include <QMimeData>
#include <QMouseEvent>
#include <QMetaObject>
#include <QRect>
#include <QString>
#include <QStyleHints>
#include <QTextCharFormat>
#include <QTextFormat>
#include <QThread>
#include <QTimer>
#include <QVarLengthArray>

#include <Scintilla.h>

#include <javascripteditor/private/ScintillaQuickHost_p.h>

using namespace Scintilla;
using namespace Scintilla::Internal;

namespace {

    constexpr QEvent::Type kWorkEvent = static_cast<QEvent::Type>(QEvent::User + 1);

#if defined(Q_OS_WIN)
    const QString kMSDevColumnSelect(QStringLiteral("MSDEVColumnSelect"));
    const QString kWrappedMSDEVColumnSelect(QStringLiteral("application/x-qt-windows-mime;value=\"MSDEVColumnSelect\""));
    const QString kVSEditorLineCutCopy(QStringLiteral("VisualStudioEditorOperationsLineCutCopyClipboardTag"));
    const QString kWrappedVSEditorLineCutCopy(QStringLiteral("application/x-qt-windows-mime;value=\"VisualStudioEditorOperationsLineCutCopyClipboardTag\""));
#elif defined(Q_OS_MACOS)
    const QString kScintillaRecMimeType(QStringLiteral("text/x-scintilla.utf16-plain-text.rectangular"));
#else
    const QString kRectangularMarker(QStringLiteral("text/x-rectangular-marker"));
#endif

    QString selectedTextString(const SelectionText &selectedText) {
        return QString::fromUtf8(selectedText.Data(), static_cast<int>(selectedText.Length()));
    }

    void addRectangularToMime(QMimeData *mimeData, [[maybe_unused]] const QString &text) {
#if defined(Q_OS_WIN)
        mimeData->setData(kMSDevColumnSelect, QByteArray());
#elif defined(Q_OS_MACOS)
        mimeData->setData(kScintillaRecMimeType, text.toUtf8());
#else
        mimeData->setData(kRectangularMarker, QByteArray());
#endif
    }

    void addLineCutCopyToMime([[maybe_unused]] QMimeData *mimeData) {
#if defined(Q_OS_WIN)
        mimeData->setData(kVSEditorLineCutCopy, QByteArray());
#endif
    }

    bool isRectangularInMime(const QMimeData *mimeData) {
        const QStringList formats = mimeData->formats();
        for (const QString &format : formats) {
#if defined(Q_OS_WIN)
            if (format == kMSDevColumnSelect || format == kWrappedMSDEVColumnSelect)
                return true;
#elif defined(Q_OS_MACOS)
            if (format == kScintillaRecMimeType)
                return true;
#else
            if (format == kRectangularMarker)
                return true;
#endif
        }
        return false;
    }

    bool isLineCutCopyInMime(const QMimeData *mimeData) {
#if defined(Q_OS_WIN)
        const QStringList formats = mimeData->formats();
        return formats.contains(kVSEditorLineCutCopy) || formats.contains(kWrappedVSEditorLineCutCopy);
#else
        Q_UNUSED(mimeData);
        return false;
#endif
    }

    KeyMod modifiersFor(Qt::KeyboardModifiers modifiers) {
        return ModifierFlags(modifiers.testFlag(Qt::ShiftModifier), modifiers.testFlag(Qt::ControlModifier), modifiers.testFlag(Qt::AltModifier));
    }

    Keys scintillaKey(int key) {
        switch (key) {
            case Qt::Key_Down:
                return Keys::Down;
            case Qt::Key_Up:
                return Keys::Up;
            case Qt::Key_Left:
                return Keys::Left;
            case Qt::Key_Right:
                return Keys::Right;
            case Qt::Key_Home:
                return Keys::Home;
            case Qt::Key_End:
                return Keys::End;
            case Qt::Key_PageUp:
                return Keys::Prior;
            case Qt::Key_PageDown:
                return Keys::Next;
            case Qt::Key_Delete:
                return Keys::Delete;
            case Qt::Key_Insert:
                return Keys::Insert;
            case Qt::Key_Escape:
                return Keys::Escape;
            case Qt::Key_Backspace:
                return Keys::Back;
            case Qt::Key_Plus:
                return Keys::Add;
            case Qt::Key_Minus:
                return Keys::Subtract;
            case Qt::Key_Backtab:
            case Qt::Key_Tab:
                return Keys::Tab;
            case Qt::Key_Enter:
            case Qt::Key_Return:
                return Keys::Return;
            case Qt::Key_Control:
            case Qt::Key_Alt:
            case Qt::Key_Shift:
            case Qt::Key_Meta:
                return static_cast<Keys>(0);
            default:
                return static_cast<Keys>(key);
        }
    }

    bool allowsTextInput(Qt::KeyboardModifiers modifiers) {
        const bool ctrl = modifiers.testFlag(Qt::ControlModifier);
        const bool alt = modifiers.testFlag(Qt::AltModifier);
        bool input = !ctrl || alt;
#ifndef Q_OS_MACOS
        input = input && (!alt || ctrl);
#endif
        return input;
    }

    int translatedModifier(int scintillaModifier) {
        switch (scintillaModifier) {
            case SCMOD_SHIFT:
                return Qt::ShiftModifier;
            case SCMOD_CTRL:
                return Qt::ControlModifier;
            case SCMOD_ALT:
                return Qt::AltModifier;
            case SCMOD_SUPER:
                return Qt::MetaModifier;
            default:
                return 0;
        }
    }

    Point pointOf(const QPointF &position) {
        return Point(position.x(), position.y());
    }

    bool isHangul(const QChar character) {
        const unsigned int unicode = character.unicode();
        return (0x1100 <= unicode && unicode <= 0x11ff)
            || (0x3130 <= unicode && unicode <= 0x318f)
            || (0xa960 <= unicode && unicode <= 0xa97f)
            || (0xac00 <= unicode && unicode <= 0xd7a3)
            || (0xd7b0 <= unicode && unicode <= 0xd7ff);
    }

    int imeCaretPosition(const QInputMethodEvent *event) {
        for (const QInputMethodEvent::Attribute &attribute : event->attributes()) {
            if (attribute.type == QInputMethodEvent::Cursor)
                return attribute.start;
        }
        return 0;
    }

    std::vector<int> mapImeIndicators(const QInputMethodEvent *event) {
        std::vector<int> indicators(static_cast<size_t>(event->preeditString().size()), IndicatorUnknown);
        for (const QInputMethodEvent::Attribute &attribute : event->attributes()) {
            if (attribute.type != QInputMethodEvent::TextFormat)
                continue;
            const QTextFormat format = attribute.value.value<QTextFormat>();
            const QTextCharFormat charFormat = format.toCharFormat();
            int indicator = IndicatorUnknown;
            switch (charFormat.underlineStyle()) {
                case QTextCharFormat::NoUnderline:
                case QTextCharFormat::SingleUnderline:
                case QTextCharFormat::DashUnderline:
                    indicator = IndicatorInput;
                    break;
                case QTextCharFormat::DotLine:
                case QTextCharFormat::DashDotLine:
                case QTextCharFormat::WaveUnderline:
                case QTextCharFormat::SpellCheckUnderline:
                    indicator = IndicatorConverted;
                    break;
                default:
                    indicator = IndicatorUnknown;
                    break;
            }
            if (format.hasProperty(QTextFormat::BackgroundBrush))
                indicator = IndicatorTarget;
#ifdef Q_OS_MACOS
            if (charFormat.underlineStyle() == QTextCharFormat::SingleUnderline && charFormat.underlineColor().lightness() < 2)
                indicator = IndicatorTarget;
#endif
            for (int i = attribute.start; i < attribute.start + attribute.length && i < static_cast<int>(indicators.size()); ++i)
                indicators[static_cast<size_t>(i)] = indicator;
        }
        return indicators;
    }

}

namespace JavaScriptEditor {

    ScintillaBackend::ScintillaBackend(ScintillaQuickHost *host, QObject *parent)
        : QObject(parent), m_host(host) {
        static const int registered = qRegisterMetaType<Scintilla::NotificationData>("Scintilla::NotificationData");
        Q_UNUSED(registered);

        wMain = host;
        imeInteraction = IMEInteraction::Inline;
        view.bufferedDraw = false;
        scrollWidth = 1;
        trackLineWidth = false;
        m_clock.start();
        std::fill(m_timers.begin(), m_timers.end(), 0);

        vs.indicators[IndicatorUnknown] = Indicator(IndicatorStyle::Hidden, colourIME);
        vs.indicators[IndicatorInput] = Indicator(IndicatorStyle::Dots, colourIME);
        vs.indicators[IndicatorConverted] = Indicator(IndicatorStyle::CompositionThick, colourIME);
        vs.indicators[IndicatorTarget] = Indicator(IndicatorStyle::StraightBox, colourIME);

        initializePlatform();
    }

    ScintillaBackend::~ScintillaBackend() {
        CancelTimers();
        ChangeIdle(false);
    }

    void ScintillaBackend::initializePlatform() {
        if (QClipboard *clipboard = QGuiApplication::clipboard())
            connect(clipboard, &QClipboard::selectionChanged, this, &ScintillaBackend::selectionChanged);
    }

    sptr_t ScintillaBackend::send(Message message, uptr_t wParam, sptr_t lParam) {
        return WndProc(message, wParam, lParam);
    }

    sptr_t ScintillaBackend::sends(Message message, uptr_t wParam, const char *text) {
        return WndProc(message, wParam, reinterpret_cast<sptr_t>(text));
    }

    unsigned int ScintillaBackend::eventTime() const {
        constexpr qint64 maximumTime = 2'000'000'000;
        return static_cast<unsigned int>(m_clock.elapsed() % maximumTime);
    }

    void ScintillaBackend::paint() {
        rcPaint = GetClientRectangle();
        paintState = PaintState::painting;
        paintingAllText = true;

        {
            AutoSurface surfacePaint(this);
            Paint(surfacePaint, rcPaint);
            surfacePaint->Release();
        }

        if (paintState == PaintState::abandoned) {
            paintState = PaintState::painting;
            paintingAllText = true;
            {
                AutoSurface surface(this);
                Paint(surface, rcPaint);
                surface->Release();
            }
            paintState = PaintState::notPainting;
            m_host->repaint({0, 0, m_host->viewportSize().width(), m_host->viewportSize().height()});
            return;
        }
        paintState = PaintState::notPainting;
    }

    void ScintillaBackend::resize() {
        ChangeSize();
    }

    void ScintillaBackend::focusChanged(bool focused) {
        SetFocusState(focused);
    }

    bool ScintillaBackend::acceptsShortcutOverride(const QKeyEvent *event) const {
        const auto modifiers = event->modifiers();
        if (modifiers.testFlag(Qt::MetaModifier)) {
            return false;
        }
        if (kmap.Find(scintillaKey(event->key()), modifiersFor(modifiers)) != static_cast<Message>(0)) {
            return true;
        }
        if (!allowsTextInput(modifiers)) {
            return false;
        }
        const auto text = event->text();
        return text.isEmpty() ? event->key() >= Qt::Key_Space && event->key() < Qt::Key_Escape : text.front().isPrint();
    }

    bool ScintillaBackend::handleKeyPress(QKeyEvent *event) {
        if (event->modifiers().testFlag(Qt::MetaModifier))
            return false;

        const Qt::KeyboardModifiers modifiers = event->modifiers();

        bool consumed = false;
        const bool added = KeyDownWithModifiers(scintillaKey(event->key()), modifiersFor(modifiers), &consumed) != 0;
        if (!consumed)
            consumed = added;

        if (!consumed) {
            const QString text = event->text();
            if (allowsTextInput(modifiers) && !text.isEmpty() && text.front().isPrint()) {
                for (int index = 0; index < text.size();) {
                    const int width = text.at(index).isHighSurrogate() ? 2 : 1;
                    const QByteArray bytes = text.mid(index, width).toUtf8();
                    InsertCharacter(std::string_view(bytes.constData(), static_cast<size_t>(bytes.size())), CharacterSource::DirectInput);
                    index += width;
                }
                consumed = true;
            }
        }
        return consumed;
    }

    void ScintillaBackend::handleMousePress(QMouseEvent *event) {
        const Point position = pointOf(event->position());
        const Qt::KeyboardModifiers modifiers = event->modifiers();
        const bool shift = modifiers.testFlag(Qt::ShiftModifier);
        const bool ctrl = modifiers.testFlag(Qt::ControlModifier);
        const bool alt = modifiers.testFlag(Qt::AltModifier) || modifiers.testFlag(static_cast<Qt::KeyboardModifier>(translatedModifier(m_rectangularSelectionModifier)));
        const KeyMod scintillaModifiers = ModifierFlags(shift, ctrl, alt);

        if (event->button() == Qt::LeftButton)
            ButtonDownWithModifiers(position, eventTime(), scintillaModifiers);
        else if (event->button() == Qt::RightButton)
            RightButtonDownWithModifiers(position, eventTime(), modifiersFor(modifiers));
    }

    void ScintillaBackend::handleMouseMove(QMouseEvent *event) {
        const Qt::KeyboardModifiers modifiers = event->modifiers();
        const bool shift = modifiers.testFlag(Qt::ShiftModifier);
        const bool ctrl = modifiers.testFlag(Qt::ControlModifier);
        const bool alt = modifiers.testFlag(Qt::AltModifier) || modifiers.testFlag(static_cast<Qt::KeyboardModifier>(translatedModifier(m_rectangularSelectionModifier)));
        ButtonMoveWithModifiers(pointOf(event->position()), eventTime(), ModifierFlags(shift, ctrl, alt));
    }

    void ScintillaBackend::handleMouseRelease(QMouseEvent *event) {
        if (event->button() == Qt::LeftButton)
            ButtonUpWithModifiers(pointOf(event->position()), eventTime(), modifiersFor(event->modifiers()));
    }

    void ScintillaBackend::dragEnter(const Point &point) {
        SetDragPosition(SPositionFromLocation(point, false, false, UserVirtualSpace()));
    }

    void ScintillaBackend::dragMove(const Point &point) {
        SetDragPosition(SPositionFromLocation(point, false, false, UserVirtualSpace()));
    }

    void ScintillaBackend::dragLeave() {
        SetDragPosition(SelectionPosition(Sci::invalidPosition));
    }

    void ScintillaBackend::drop(const Point &point, const QMimeData *data, bool move) {
        const QString text = data->text();
        const QByteArray bytes = text.toUtf8();
        const SelectionPosition position = SPositionFromLocation(point, false, false, UserVirtualSpace());
        DropAt(position, std::string_view(bytes.constData(), static_cast<size_t>(bytes.size())), move, isRectangularInMime(data));
    }

    void ScintillaBackend::handleDragEnter(QDragEnterEvent *event) {
        if (event->mimeData()->hasText()) {
            event->acceptProposedAction();
            dragEnter(pointOf(event->position()));
        } else {
            event->ignore();
        }
    }

    void ScintillaBackend::handleDragMove(QDragMoveEvent *event) {
        if (event->mimeData()->hasText()) {
            event->acceptProposedAction();
            dragMove(pointOf(event->position()));
        } else {
            event->ignore();
        }
    }

    void ScintillaBackend::handleDragLeave() {
        dragLeave();
    }

    void ScintillaBackend::handleDrop(QDropEvent *event) {
        if (event->mimeData()->hasText()) {
            event->acceptProposedAction();
            const bool move = event->source() == m_host->dragSource() && event->proposedAction() == Qt::MoveAction;
            drop(pointOf(event->position()), event->mimeData(), move);
        } else {
            event->ignore();
        }
    }

    void ScintillaBackend::Finalise() {
        CancelTimers();
        ScintillaBase::Finalise();
    }

    bool ScintillaBackend::DragThreshold(Point ptStart, Point ptNow) {
        const int xMove = static_cast<int>(std::abs(ptStart.x - ptNow.x));
        const int yMove = static_cast<int>(std::abs(ptStart.y - ptNow.y));
        const int threshold = QGuiApplication::styleHints()->startDragDistance();
        return xMove > threshold || yMove > threshold;
    }

    bool ScintillaBackend::ValidCodePage(int codePage) const {
        return codePage == 0 || codePage == SC_CP_UTF8;
    }

    std::string ScintillaBackend::UTF8FromEncoded(std::string_view encoded) const {
        return std::string(encoded);
    }

    std::string ScintillaBackend::EncodedFromUTF8(std::string_view utf8) const {
        return std::string(utf8);
    }

    void ScintillaBackend::SetVerticalScrollPos() {
        Editor::SetVerticalScrollPos();
        Q_EMIT verticalScrolled(topLine);
    }

    void ScintillaBackend::SetHorizontalScrollPos() {
        if (!m_horizontalWidthUpdatePending) {
            xOffset = std::clamp(xOffset, 0, m_hMax);
        }
        Q_EMIT horizontalScrolled(xOffset);
    }

    void ScintillaBackend::invalidateHorizontalWidths() {
        m_lineWidths.clear();
        scheduleHorizontalWidthUpdate();
    }

    void ScintillaBackend::invalidateHorizontalWidths(Sci::Position start, Sci::Position end) {
        if (m_lineWidths.size() == static_cast<size_t>(pdoc->LinesTotal())) {
            const auto firstLine = pdoc->SciLineFromPosition(std::max<Sci::Position>(0, start));
            const auto lastLine = pdoc->SciLineFromPosition(std::min(pdoc->Length(), end));
            std::fill(m_lineWidths.begin() + firstLine, m_lineWidths.begin() + lastLine + 1, -1);
        } else {
            m_lineWidths.clear();
        }
        scheduleHorizontalWidthUpdate();
    }

    void ScintillaBackend::scheduleHorizontalWidthUpdate() {
        if (m_horizontalWidthUpdatePending) {
            return;
        }
        m_horizontalWidthUpdatePending = true;
        QMetaObject::invokeMethod(this, [this] {
            updateHorizontalWidth();
        }, Qt::QueuedConnection);
    }

    void ScintillaBackend::updateHorizontalWidth() {
        int contentWidth = 1;
        if (!Wrapping()) {
            pdoc->EnsureStyledTo(pdoc->Length());
            RefreshStyleData();
            AutoSurface surface(this);
            if (surface) {
                m_lineWidths.resize(pdoc->LinesTotal(), -1);
                for (Sci::Line line = 0; line < pdoc->LinesTotal(); ++line) {
                    auto &width = m_lineWidths[line];
                    if (width < 0) {
                        const auto layout = view.RetrieveLineLayout(line, *this);
                        view.LayoutLine(*this, surface, vs, layout.get(), LineLayout::wrapWidthInfinite);
                        const auto lineWidth = std::min<XYPOSITION>(layout->GetPosition(layout->numCharsInLine), std::numeric_limits<int>::max());
                        width = static_cast<int>(std::ceil(lineWidth));
                    }
                    contentWidth = std::max(contentWidth, width);
                }
            }
        }
        m_contentWidth = contentWidth;
        m_horizontalWidthUpdatePending = false;
        scrollWidth = m_contentWidth;
        SetScrollBars();
    }

    bool ScintillaBackend::ModifyScrollBars(Sci::Line nMax, Sci::Line nPage) {
        bool modified = false;
        const int newPage = nPage;
        const int newMaximum = nMax - newPage + 1;
        if (m_vMax != newMaximum || m_vPage != newPage) {
            m_vMax = newMaximum;
            m_vPage = newPage;
            modified = true;
            Q_EMIT verticalRangeChanged(m_vMax, m_vPage);
        }

        if (!m_horizontalWidthUpdatePending) {
            scrollWidth = m_contentWidth;
        }
        const auto textRectangle = GetTextRectangle();
        const int newTextAreaLeft = static_cast<int>(textRectangle.left);
        const int newHorizontalPage = std::max(0, static_cast<int>(textRectangle.Width()));
        const int newHorizontalMaximum = newHorizontalPage > 0 ? std::max(0, scrollWidth - newHorizontalPage) : 0;
        if (m_hMax != newHorizontalMaximum || m_hPage != newHorizontalPage || m_textAreaLeft != newTextAreaLeft) {
            m_hMax = newHorizontalMaximum;
            m_hPage = newHorizontalPage;
            m_textAreaLeft = newTextAreaLeft;
            modified = true;
            Q_EMIT horizontalRangeChanged(m_hMax, m_hPage, m_textAreaLeft);
        }
        const int clampedOffset = std::clamp(xOffset, 0, m_hMax);
        if (!m_horizontalWidthUpdatePending && xOffset != clampedOffset) {
            xOffset = clampedOffset;
            ContainerNeedsUpdate(Update::HScroll);
            SetHorizontalScrollPos();
            modified = true;
        }
        return modified;
    }

    void ScintillaBackend::ReconfigureScrollBars() {
    }

    void ScintillaBackend::CopyToModeClipboard(const Scintilla::Internal::SelectionText &selectedText, QClipboard::Mode clipboardMode) {
        QClipboard *clipboard = QGuiApplication::clipboard();
        if (!clipboard)
            return;
        const QString text = selectedTextString(selectedText);
        auto *mimeData = new QMimeData;
        mimeData->setText(text);
        if (selectedText.rectangular)
            addRectangularToMime(mimeData, text);
        if (selectedText.lineCopy)
            addLineCutCopyToMime(mimeData);
        clipboard->setMimeData(mimeData, clipboardMode);
    }

    void ScintillaBackend::Copy() {
        if (!sel.Empty()) {
            SelectionText text;
            CopySelectionRange(&text);
            CopyToClipboard(text);
        }
    }

    void ScintillaBackend::CopyToClipboard(const Scintilla::Internal::SelectionText &selectedText) {
        CopyToModeClipboard(selectedText, QClipboard::Clipboard);
    }

    void ScintillaBackend::Paste() {
        QClipboard *clipboard = QGuiApplication::clipboard();
        if (!clipboard)
            return;
        const QMimeData *mimeData = clipboard->mimeData(QClipboard::Clipboard);
        const bool rectangular = isRectangularInMime(mimeData);
        const bool line = SelectionEmpty() && isLineCutCopyInMime(mimeData);
        const QByteArray bytes = clipboard->text(QClipboard::Clipboard).toUtf8();
        std::string text(bytes.constData(), static_cast<size_t>(bytes.size()));
        SelectionText selectionText;
        selectionText.Copy(text, pdoc->dbcsCodePage, vs.styles[STYLE_DEFAULT].characterSet, rectangular, false);

        UndoGroup undoGroup(pdoc);
        ClearSelection(multiPasteMode == MultiPaste::Each);
        InsertPasteShape(selectionText.AsView(),
                         rectangular ? PasteShape::rectangular : (line ? PasteShape::line : PasteShape::stream));
        EnsureCaretVisible();
    }

    void ScintillaBackend::ClaimSelection() {
        QClipboard *clipboard = QGuiApplication::clipboard();
        if (!clipboard || !clipboard->supportsSelection())
            return;
        if (!sel.Empty()) {
            primarySelection = true;
            SelectionText text;
            CopySelectionRange(&text);
            CopyToModeClipboard(text, QClipboard::Selection);
        } else {
            primarySelection = false;
        }
    }

    void ScintillaBackend::NotifyChange() {
        Q_EMIT notifyChange();
    }

    void ScintillaBackend::NotifyFocus(bool focus) {
        Editor::NotifyFocus(focus);
    }

    void ScintillaBackend::NotifyParent(NotificationData notification) {
        notification.nmhdr.hwndFrom = wMain.GetID();
        notification.nmhdr.idFrom = GetCtrlID();
        Q_EMIT notifyParent(notification);
    }

    void ScintillaBackend::NotifyModified(Document *document, DocModification modification, void *userData) {
        const auto type = modification.modificationType;
        if (FlagSet(type, ModificationFlags::InsertText | ModificationFlags::DeleteText)) {
            if (modification.linesAdded != 0) {
                invalidateHorizontalWidths();
            } else {
                const auto insertedLength = FlagSet(type, ModificationFlags::InsertText) ? modification.length : 0;
                invalidateHorizontalWidths(modification.position - 1, modification.position + insertedLength + 1);
            }
        } else if (FlagSet(type, ModificationFlags::ChangeStyle)) {
            invalidateHorizontalWidths(modification.position, modification.position + modification.length);
        } else if (FlagSet(type, ModificationFlags::ChangeTabStops)) {
            invalidateHorizontalWidths();
        }
        Editor::NotifyModified(document, modification, userData);
    }

    void ScintillaBackend::NotifyURIDropped(const char *uri) {
        NotificationData notification = {};
        notification.nmhdr.code = Notification::URIDropped;
        notification.text = uri;
        NotifyParent(notification);
    }

    bool ScintillaBackend::FineTickerRunning(TickReason reason) {
        return m_timers[static_cast<size_t>(reason)] != 0;
    }

    void ScintillaBackend::FineTickerStart(TickReason reason, int millis, int) {
        const size_t index = static_cast<size_t>(reason);
        const quint64 request = ++m_timerRequests[index];
        if (QThread::currentThread() != thread()) {
            m_timers[index] = -1;
            QMetaObject::invokeMethod(this, [this, reason, millis, request] {
                const size_t timerIndex = static_cast<size_t>(reason);
                if (m_timerRequests[timerIndex] != request)
                    return;
                if (m_timers[timerIndex] > 0)
                    killTimer(m_timers[timerIndex]);
                m_timers[timerIndex] = startTimer(millis);
            }, Qt::QueuedConnection);
            return;
        }
        if (m_timers[index] > 0)
            killTimer(m_timers[index]);
        m_timers[index] = startTimer(millis);
    }

    void ScintillaBackend::CancelTimers() {
        for (size_t index = 0; index < m_timers.size(); ++index) {
            ++m_timerRequests[index];
            int &timer = m_timers[index];
            if (timer) {
                if (timer > 0)
                    killTimer(timer);
                timer = 0;
            }
        }
    }

    void ScintillaBackend::FineTickerCancel(TickReason reason) {
        const size_t index = static_cast<size_t>(reason);
        const quint64 request = ++m_timerRequests[index];
        if (QThread::currentThread() != thread()) {
            m_timers[index] = -2;
            QMetaObject::invokeMethod(this, [this, reason, request] {
                const size_t timerIndex = static_cast<size_t>(reason);
                if (m_timerRequests[timerIndex] != request)
                    return;
                if (m_timers[timerIndex] > 0)
                    killTimer(m_timers[timerIndex]);
                m_timers[timerIndex] = 0;
            }, Qt::QueuedConnection);
            return;
        }
        if (m_timers[index] > 0)
            killTimer(m_timers[index]);
        m_timers[index] = 0;
    }

    void ScintillaBackend::onIdle() {
        if (!Idle())
            SetIdle(false);
    }

    bool ScintillaBackend::ChangeIdle(bool on) {
        if (on) {
            if (!idler.state) {
                idler.state = true;
                auto *timer = new QTimer(this);
                connect(timer, &QTimer::timeout, this, &ScintillaBackend::onIdle);
                timer->start(0);
                idler.idlerID = timer;
            }
        } else if (idler.state) {
            idler.state = false;
            if (auto *timer = static_cast<QTimer *>(idler.idlerID)) {
                timer->stop();
                timer->deleteLater();
            }
            idler.idlerID = nullptr;
        }
        return true;
    }

    bool ScintillaBackend::SetIdle(bool on) {
        return ChangeIdle(on);
    }

    void ScintillaBackend::QueueIdleWork(Scintilla::Internal::WorkItems items, Sci::Position upTo) {
        Editor::QueueIdleWork(items, upTo);
        if (!m_workInQueue) {
            QCoreApplication::postEvent(this, new QEvent(kWorkEvent));
            m_workInQueue = true;
        }
    }

    void ScintillaBackend::SetMouseCapture(bool on) {
        if (mouseDownCaptures)
            m_haveMouseCapture = on;
    }

    bool ScintillaBackend::HaveMouseCapture() {
        return m_haveMouseCapture;
    }

    void ScintillaBackend::StartDrag() {
        inDragDrop = DragDrop::dragging;
        m_dragWasDropped = true;
        if (drag.Length()) {
            auto *mimeData = new QMimeData;
            const QString text = selectedTextString(drag);
            mimeData->setText(text);
            if (drag.rectangular)
                addRectangularToMime(mimeData, text);
            auto *dragObject = new QDrag(m_host->dragSource());
            dragObject->setParent(m_host->dragSource());
            dragObject->setMimeData(mimeData);
            const Qt::DropAction action = dragObject->exec(Qt::CopyAction | Qt::MoveAction);
            if (action == Qt::MoveAction && dropWentOutside)
                ClearSelection();
        }
        inDragDrop = DragDrop::none;
        SetDragPosition(SelectionPosition(Sci::invalidPosition));
    }

    std::unique_ptr<CaseFolder> ScintillaBackend::CaseFolderForEncoding() {
        if (pdoc->dbcsCodePage == SC_CP_UTF8)
            return std::make_unique<CaseFolderUnicode>();
        return Editor::CaseFolderForEncoding();
    }

    std::string ScintillaBackend::CaseMapString(const std::string &text, CaseMapping caseMapping) {
        if (text.empty() || caseMapping == CaseMapping::same || !IsUnicodeMode())
            return text;
        std::string mapped(text.length() * maxExpansionCaseConversion, 0);
        const size_t length = CaseConvertString(mapped.data(), mapped.length(), text.c_str(), text.length(),
                                                caseMapping == CaseMapping::upper ? CaseConversion::upper : CaseConversion::lower);
        mapped.resize(length);
        return mapped;
    }

    void ScintillaBackend::CreateCallTipWindow(PRectangle) {
    }

    void ScintillaBackend::AddToPopUp(const char *, int, bool) {
    }

    sptr_t ScintillaBackend::WndProc(Message message, uptr_t wParam, sptr_t lParam) {
        try {
            switch (message) {
                case Message::SetIMEInteraction:
                    break;
                case Message::GrabFocus:
                    m_host->focusEditor();
                    break;
                case Message::GetDirectFunction:
                    return reinterpret_cast<sptr_t>(directFunction);
                case Message::GetDirectStatusFunction:
                    return reinterpret_cast<sptr_t>(directStatusFunction);
                case Message::GetDirectPointer:
                    return reinterpret_cast<sptr_t>(this);
                case Message::SetRectangularSelectionModifier:
                    m_rectangularSelectionModifier = static_cast<int>(wParam);
                    break;
                case Message::GetRectangularSelectionModifier:
                    return m_rectangularSelectionModifier;
                case Message::SetScaleTechnique:
                    m_scaleTechnique = static_cast<ScaleTechnique>(wParam);
                    invalidateHorizontalWidths();
                    InvalidateStyleRedraw();
                    break;
                case Message::GetScaleTechnique:
                    return static_cast<sptr_t>(m_scaleTechnique);
                case Message::SetILexer:
                case Message::SetDocPointer:
                case Message::SetCodePage:
                case Message::SetFontLocale:
                case Message::StyleClearAll:
                case Message::StyleResetDefault:
                case Message::StyleSetFont:
                case Message::StyleSetSize:
                case Message::StyleSetSizeFractional:
                case Message::StyleSetBold:
                case Message::StyleSetWeight:
                case Message::StyleSetItalic:
                case Message::StyleSetStretch:
                case Message::StyleSetCase:
                case Message::StyleSetVisible:
                case Message::StyleSetCharacterSet:
                case Message::SetTabWidth:
                case Message::SetWrapMode:
                case Message::SetViewEOL:
                case Message::SetControlCharSymbol:
                case Message::SetRepresentation:
                case Message::ClearRepresentation:
                case Message::ClearAllRepresentations:
                case Message::SetZoom:
                case Message::ZoomIn:
                case Message::ZoomOut:
                    invalidateHorizontalWidths();
                    return ScintillaBase::WndProc(message, wParam, lParam);
                default:
                    return ScintillaBase::WndProc(message, wParam, lParam);
            }
        } catch (std::bad_alloc &) {
            errorStatus = Status::BadAlloc;
        } catch (Failure &failure) {
            errorStatus = failure.status;
        } catch (...) {
            errorStatus = Status::Failure;
        }
        return 0;
    }

    sptr_t ScintillaBackend::DefWndProc(Message, uptr_t, sptr_t) {
        return 0;
    }

    sptr_t ScintillaBackend::directFunction(sptr_t ptr, unsigned int message, uptr_t wParam, sptr_t lParam) {
        auto *backend = reinterpret_cast<ScintillaBackend *>(ptr);
        return backend->WndProc(static_cast<Message>(message), wParam, lParam);
    }

    sptr_t ScintillaBackend::directStatusFunction(sptr_t ptr, unsigned int message, uptr_t wParam, sptr_t lParam, int *status) {
        auto *backend = reinterpret_cast<ScintillaBackend *>(ptr);
        const sptr_t result = backend->WndProc(static_cast<Message>(message), wParam, lParam);
        *status = static_cast<int>(backend->errorStatus);
        return result;
    }

    void ScintillaBackend::selectionChanged() {
        QClipboard *clipboard = QGuiApplication::clipboard();
        if (!clipboard)
            return;
        const bool nowPrimary = clipboard->ownsSelection();
        if (nowPrimary != primarySelection) {
            primarySelection = nowPrimary;
            Redraw();
        }
    }

    void ScintillaBackend::handleInputMethodEvent(QInputMethodEvent *event) {
        if (pdoc->IsReadOnly() || SelectionContainsProtected())
            return;

        bool initialCompose = false;
        if (pdoc->TentativeActive())
            pdoc->TentativeUndo();
        else
            initialCompose = true;

        view.imeCaretBlockOverride = false;
        m_preeditPosition = -1;

        const int replacementLength = event->replacementLength();
        if (replacementLength != 0) {
            const int replacementStart = event->replacementStart();
            const Scintilla::Position base = CurrentPosition();
            const Scintilla::Position start = pdoc->GetRelativePositionUTF16(base, replacementStart);
            const Scintilla::Position end = pdoc->GetRelativePositionUTF16(start, replacementLength);
            pdoc->DeleteChars(start, end - start);
        }

        if (!event->commitString().isEmpty()) {
            const QString commit = event->commitString();
            for (int index = 0; index < commit.size();) {
                const int width = commit.at(index).isHighSurrogate() ? 2 : 1;
                const QByteArray bytes = commit.mid(index, width).toUtf8();
                InsertCharacter(std::string_view(bytes.constData(), static_cast<size_t>(bytes.size())), CharacterSource::DirectInput);
                index += width;
            }
        } else if (!event->preeditString().isEmpty()) {
            const QString preedit = event->preeditString();
            if (initialCompose)
                ClearBeforeTentativeStart();
            pdoc->TentativeStart();
            m_preeditPosition = CurrentPosition();

            const std::vector<int> indicators = mapImeIndicators(event);
            for (int index = 0; index < preedit.size();) {
                const int width = preedit.at(index).isHighSurrogate() ? 2 : 1;
                const QByteArray bytes = preedit.mid(index, width).toUtf8();
                const int length = bytes.size();
                InsertCharacter(std::string_view(bytes.constData(), static_cast<size_t>(length)), CharacterSource::TentativeInput);
                DrawImeIndicator(indicators[static_cast<size_t>(index)], length);
                index += width;
            }

            const int imeCaret = imeCaretPosition(event);
            const int imeCaretFromEnd = imeCaret - preedit.size();
            const Sci::Position imeCaretPositionInDocument = pdoc->GetRelativePositionUTF16(CurrentPosition(), imeCaretFromEnd);
            MoveImeCarets(-CurrentPosition() + imeCaretPositionInDocument);

            if (isHangul(preedit.at(0))) {
#ifndef Q_OS_WIN
                if (imeCaret > 0) {
                    const int oneCharBefore = pdoc->GetRelativePosition(CurrentPosition(), -1);
                    MoveImeCarets(-CurrentPosition() + oneCharBefore);
                }
#endif
                view.imeCaretBlockOverride = true;
            }
            EnsureCaretVisible();
        }
        ShowCaretAtCurrentPosition();
    }

    QVariant ScintillaBackend::inputMethodQuery(Qt::InputMethodQuery query) {
        const Scintilla::Position position = send(Message::GetCurrentPos);
        const Scintilla::Position line = send(Message::LineFromPosition, position);
        switch (query) {
            case Qt::ImEnabled:
                return send(Message::GetReadOnly) == 0;
            case Qt::ImReadOnly:
                return send(Message::GetReadOnly) != 0;
            case Qt::ImCursorRectangle: {
                const Scintilla::Position start = m_preeditPosition >= 0 ? m_preeditPosition : position;
                const Point point = LocationFromPosition(start);
                const int width = static_cast<int>(send(Message::GetCaretWidth));
                const int height = static_cast<int>(send(Message::TextHeight, line));
                return QRect(point.x, point.y, width, height);
            }
            case Qt::ImFont: {
                char fontName[128] = {};
                const sptr_t style = send(Message::GetStyleAt, position);
                const int length = static_cast<int>(sends(Message::StyleGetFont, style, fontName));
                QFont result(QString::fromUtf8(fontName, length));
                const int fractionalSize = static_cast<int>(send(Message::StyleGetSizeFractional, style));
                if (fractionalSize > 0)
                    result.setPointSizeF(fractionalSize / 100.0);
                else
                    result.setPointSize(static_cast<int>(send(Message::StyleGetSize, style)));
                result.setBold(send(Message::StyleGetBold, style) != 0);
                result.setItalic(send(Message::StyleGetItalic, style) != 0);
                return result;
            }
            case Qt::ImCursorPosition: {
                const Scintilla::Position paragraphStart = pdoc->ParaUp(position);
                return static_cast<int>(pdoc->CountUTF16(paragraphStart, position));
            }
            case Qt::ImSurroundingText: {
                const Scintilla::Position paragraphStart = pdoc->ParaUp(position);
                const Scintilla::Position paragraphEnd = pdoc->ParaDown(position);
                const std::string text = RangeText(paragraphStart, paragraphEnd);
                return QString::fromUtf8(text.data(), static_cast<int>(text.size()));
            }
            case Qt::ImCurrentSelection: {
                QVarLengthArray<char, 1024> buffer(static_cast<int>(send(Message::GetSelText)) + 1);
                sends(Message::GetSelText, 0, buffer.data());
                return QString::fromUtf8(buffer.constData());
            }
            default:
                return {};
        }
    }

    void ScintillaBackend::timerEvent(QTimerEvent *event) {
        for (size_t reason = static_cast<size_t>(TickReason::caret); reason <= static_cast<size_t>(TickReason::dwell); ++reason) {
            if (m_timers[reason] == event->timerId())
                TickFor(static_cast<TickReason>(reason));
        }
    }

    void ScintillaBackend::customEvent(QEvent *event) {
        if (event->type() == kWorkEvent) {
            m_workInQueue = false;
            Editor::IdleWork();
        }
        QObject::customEvent(event);
    }

}
