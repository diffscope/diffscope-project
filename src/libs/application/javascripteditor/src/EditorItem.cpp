// SPDX-FileCopyrightText: Team OpenVPI
// SPDX-License-Identifier: LGPL-3.0-or-later

#include "EditorItem.h"
#include "EditorItem_p.h"

#include <algorithm>
#include <climits>
#include <cmath>
#include <utility>

#include <QByteArray>
#include <QClipboard>
#include <QCursor>
#include <QDragEnterEvent>
#include <QDragLeaveEvent>
#include <QDragMoveEvent>
#include <QDropEvent>
#include <QEvent>
#include <QFontDatabase>
#include <QGuiApplication>
#include <QImage>
#include <QInputMethodEvent>
#include <QKeyEvent>
#include <QMetaObject>
#include <QMimeData>
#include <QMouseEvent>
#include <QPainter>
#include <QPixmap>
#include <QQuickWindow>
#include <QStyleHints>
#include <QThread>
#include <QWheelEvent>

#include <SVSCraftFluentSystemIcons/FluentSystemIcons.h>

#include <ILexer.h>
#include <Lexilla.h>
#include <SciLexer.h>
#include <Scintilla.h>
#include <ScintillaMessages.h>

using namespace Scintilla;
using namespace Scintilla::Internal;

static_assert(static_cast<int>(JavaScriptEditor::EditorItem::Style::Default) == SCE_C_DEFAULT);
static_assert(static_cast<int>(JavaScriptEditor::EditorItem::Style::Comment) == SCE_C_COMMENT);
static_assert(static_cast<int>(JavaScriptEditor::EditorItem::Style::LineComment) == SCE_C_COMMENTLINE);
static_assert(static_cast<int>(JavaScriptEditor::EditorItem::Style::DocComment) == SCE_C_COMMENTDOC);
static_assert(static_cast<int>(JavaScriptEditor::EditorItem::Style::Number) == SCE_C_NUMBER);
static_assert(static_cast<int>(JavaScriptEditor::EditorItem::Style::Keyword) == SCE_C_WORD);
static_assert(static_cast<int>(JavaScriptEditor::EditorItem::Style::DoubleQuotedString) == SCE_C_STRING);
static_assert(static_cast<int>(JavaScriptEditor::EditorItem::Style::SingleQuotedString) == SCE_C_CHARACTER);
static_assert(static_cast<int>(JavaScriptEditor::EditorItem::Style::StringEol) == SCE_C_STRINGEOL);
static_assert(static_cast<int>(JavaScriptEditor::EditorItem::Style::Regex) == SCE_C_REGEX);
static_assert(static_cast<int>(JavaScriptEditor::EditorItem::Style::DocLineComment) == SCE_C_COMMENTLINEDOC);
static_assert(static_cast<int>(JavaScriptEditor::EditorItem::Style::SecondaryKeyword) == SCE_C_WORD2);
static_assert(static_cast<int>(JavaScriptEditor::EditorItem::Style::GlobalClass) == SCE_C_GLOBALCLASS);
static_assert(static_cast<int>(JavaScriptEditor::EditorItem::Style::TemplateString) == SCE_C_STRINGRAW);
static_assert(static_cast<int>(JavaScriptEditor::EditorItem::Style::EscapeSequence) == SCE_C_ESCAPESEQUENCE);
static_assert(static_cast<int>(JavaScriptEditor::EditorItem::Style::LineNumber) == STYLE_LINENUMBER);

namespace {

    constexpr int kErrorMarker = 0;
    constexpr int kMarkerMargin = 1;
    constexpr int kMarkerMarginWidth = 18;
    constexpr int kErrorMarkerExtent = 16;

    constexpr char kJavaScriptKeywords[] =
        "async await break case catch class const continue debugger default delete do else export extends "
        "finally for from function get if import in instanceof let new of return set static super switch this "
        "throw try typeof using var void while with yield true false null";

    constexpr char kJavaScriptGlobalClasses[] =
        "Array ArrayBuffer BigInt BigInt64Array BigUint64Array Boolean DataView Date Error EvalError "
        "FinalizationRegistry Float32Array Float64Array Function Int16Array Int32Array Int8Array "
        "Map Number Object Promise Proxy RangeError ReferenceError RegExp Set "
        "SharedArrayBuffer String Symbol SyntaxError TypeError URIError Uint16Array Uint32Array Uint8Array "
        "Uint8ClampedArray WeakMap WeakSet";

    constexpr char kJavaScriptBuiltins[] =
        "Atomics Infinity Intl JSON Math NaN Reflect WebAssembly console decodeURI decodeURIComponent document encodeURI "
        "encodeURIComponent escape eval globalThis isFinite isNaN parseFloat parseInt undefined unescape window";

    constexpr char kJsonKeywords[] = "false true null";
    constexpr char kJsonLdKeywords[] =
        "@id @context @type @value @language @container @list @set @reverse @index @base @vocab @graph";

    using JsonStyleSource = JavaScriptEditor::EditorItem::Style;

    constexpr std::pair<int, JsonStyleSource> kJsonStyleSources[] = {
        {SCE_JSON_DEFAULT, JsonStyleSource::Default},
        {SCE_JSON_NUMBER, JsonStyleSource::Number},
        {SCE_JSON_STRING, JsonStyleSource::DoubleQuotedString},
        {SCE_JSON_STRINGEOL, JsonStyleSource::StringEol},
        {SCE_JSON_PROPERTYNAME, JsonStyleSource::GlobalClass},
        {SCE_JSON_ESCAPESEQUENCE, JsonStyleSource::EscapeSequence},
        {SCE_JSON_LINECOMMENT, JsonStyleSource::LineComment},
        {SCE_JSON_BLOCKCOMMENT, JsonStyleSource::Comment},
        {SCE_JSON_OPERATOR, JsonStyleSource::Default},
        {SCE_JSON_URI, JsonStyleSource::TemplateString},
        {SCE_JSON_COMPACTIRI, JsonStyleSource::TemplateString},
        {SCE_JSON_KEYWORD, JsonStyleSource::Keyword},
        {SCE_JSON_LDKEYWORD, JsonStyleSource::SecondaryKeyword},
        {SCE_JSON_ERROR, JsonStyleSource::StringEol},
    };

    int scintillaColor(const QColor &color) {
        return color.red() | (color.green() << 8) | (color.blue() << 16);
    }

    int lineCountOf(JavaScriptEditor::ScintillaBackend *backend) {
        return static_cast<int>(backend->send(Message::GetLineCount));
    }

}

namespace JavaScriptEditor {

    Scintilla::sptr_t EditorItemPrivate::send(Scintilla::Message message, Scintilla::uptr_t wParam, Scintilla::sptr_t lParam) const {
        return backend->send(message, wParam, lParam);
    }

    EditorItemPrivate::EditorItemPrivate(EditorItem *q)
        : q_ptr(q),
          backend(std::make_unique<ScintillaBackend>(this, q)),
          measurementImage(1, 1, QImage::Format_ARGB32_Premultiplied),
          font(QFontDatabase::systemFont(QFontDatabase::FixedFont)),
          caretColor(QStringLiteral("#1f2328")),
          selectionBackgroundColor(QStringLiteral("#b6e3ff")),
          selectionTextColor(QStringLiteral("#1f2328")),
          currentLineBackgroundColor(QStringLiteral("#f3f6fa")),
          errorMarkerColor(QStringLiteral("#cf222e")) {
        font.setPointSizeF(10.0);

        QObject::connect(backend.get(), &ScintillaBackend::notifyParent, q_ptr, [this](const Scintilla::NotificationData &notification) {
            handleNotification(notification);
        });
        QObject::connect(backend.get(), &ScintillaBackend::notifyChange, q_ptr, [this] {
            handleTextChanged();
        });
        QObject::connect(backend.get(), &ScintillaBackend::verticalScrolled, q_ptr, [this](int value) {
            if (verticalScrollPosition == value)
                return;
            verticalScrollPosition = value;
            Q_EMIT q_ptr->verticalScrollPositionChanged();
        });
        QObject::connect(backend.get(), &ScintillaBackend::verticalRangeChanged, q_ptr, [this](int maximum, int page) {
            if (verticalScrollMaximum == maximum && verticalScrollPageSize == page)
                return;
            verticalScrollMaximum = maximum;
            verticalScrollPageSize = page;
            Q_EMIT q_ptr->verticalScrollRangeChanged();
        });
        QObject::connect(backend.get(), &ScintillaBackend::horizontalScrolled, q_ptr, [this](int value) {
            if (horizontalScrollPosition == value)
                return;
            horizontalScrollPosition = value;
            Q_EMIT q_ptr->horizontalScrollPositionChanged();
        });
        QObject::connect(backend.get(), &ScintillaBackend::horizontalRangeChanged, q_ptr, [this](int maximum, int page, int left) {
            if (horizontalScrollMaximum == maximum && horizontalScrollPageSize == page && textAreaLeft == left)
                return;
            horizontalScrollMaximum = maximum;
            horizontalScrollPageSize = page;
            textAreaLeft = left;
            Q_EMIT q_ptr->horizontalScrollRangeChanged();
        });

        registerScintillaHost(this);
        initialize();
    }

    EditorItemPrivate::~EditorItemPrivate() {
        backend.reset();
        unregisterScintillaHost(this);
    }

    QSizeF EditorItemPrivate::viewportSize() const {
        return q_ptr->size();
    }

    QPaintDevice *EditorItemPrivate::paintDevice() const {
        if (paintPainter)
            return paintPainter->device();
        return const_cast<QImage *>(&measurementImage);
    }

    QPainter *EditorItemPrivate::activePainter() const {
        return paintPainter;
    }

    void EditorItemPrivate::repaint(const QRectF &) {
        if (QThread::currentThread() == q_ptr->thread()) {
            q_ptr->update();
        } else {
            QMetaObject::invokeMethod(q_ptr, [item = q_ptr] {
                item->update();
            }, Qt::QueuedConnection);
        }
    }

    void EditorItemPrivate::setEditorCursor(Qt::CursorShape shape) {
        if (QThread::currentThread() == q_ptr->thread()) {
            q_ptr->setCursor(QCursor(shape));
        } else {
            QMetaObject::invokeMethod(q_ptr, [item = q_ptr, shape] {
                item->setCursor(QCursor(shape));
            }, Qt::QueuedConnection);
        }
    }

    void EditorItemPrivate::focusEditor() {
        q_ptr->forceActiveFocus(Qt::OtherFocusReason);
    }

    QObject *EditorItemPrivate::dragSource() {
        return q_ptr;
    }

    void EditorItemPrivate::paint(QPainter *painter) {
        if (!painter || !backend)
            return;
        paintPainter = painter;
        backend->paint();
        paintPainter = nullptr;
    }

    void EditorItemPrivate::initialize() {
        send(Message::SetCodePage, SC_CP_UTF8);
        send(Message::SetMarginTypeN, 0, SC_MARGIN_NUMBER);
        send(Message::SetMarginTypeN, kMarkerMargin, SC_MARGIN_SYMBOL);
        send(Message::SetMarginMaskN, kMarkerMargin, 1 << kErrorMarker);
        send(Message::SetMarginSensitiveN, 0, 0);
        send(Message::SetMarginSensitiveN, kMarkerMargin, 0);
        send(Message::SetMarginLeft, 0, 4);
        send(Message::SetMarginRight, 0, 4);
        send(Message::SetTabWidth, tabWidth);
        send(Message::SetIndent, tabWidth);
        send(Message::SetUseTabs, indentWithSpaces ? 0 : 1);

        send(Message::MarkerDefine, kErrorMarker, SC_MARK_EMPTY);

        send(Message::StyleClearAll);
        applyFont();
        initializeTheme();

        send(Message::SetCaretFore, scintillaColor(caretColor));
        send(Message::SetSelBack, 1, scintillaColor(selectionBackgroundColor));
        send(Message::SetSelFore, selectionTextColor.isValid() ? 1 : 0, selectionTextColor.isValid() ? scintillaColor(selectionTextColor) : 0);
        send(Message::SetCaretLineVisible, highlightCurrentLine ? 1 : 0);
        send(Message::SetCaretLineBack, scintillaColor(currentLineBackgroundColor));
        send(Message::SetCaretLineBackAlpha, qBound(0, qRound(currentLineBackgroundColor.alphaF() * 256.0), 256));
        send(Message::SetReadOnly, 0);

        loadLexer();
        send(Message::SetSavePoint);
        send(Message::EmptyUndoBuffer);

        updateLineNumberMargin();
        updateMarkerMargin();
        updateModified();
        updateCursorState();
        updateEditState();
    }

    void EditorItemPrivate::loadLexer() {
        using Mode = EditorItem::Mode;

        ILexer5 *lexer = nullptr;
        switch (mode) {
            case Mode::PlainText:
                lexer = CreateLexer("null");
                break;
            case Mode::JavaScript:
                lexer = CreateLexer("cpp");
                break;
            case Mode::Json:
                lexer = CreateLexer("json");
                break;
        }
        if (!lexer) {
            qFatal("Failed to create Lexilla lexer");
        }
        send(Message::SetILexer, 0, reinterpret_cast<sptr_t>(lexer));

        const auto setProperty = [this](const char *name, const char *value) {
            send(Message::SetProperty, reinterpret_cast<uptr_t>(name), reinterpret_cast<sptr_t>(value));
        };
        if (mode == Mode::JavaScript) {
            setProperty("lexer.cpp.allow.dollars", "1");
            setProperty("lexer.cpp.allow.hashes", "1");
            setProperty("lexer.cpp.enable.preprocessor", "0");
            setProperty("lexer.cpp.track.preprocessor", "0");
            setProperty("lexer.cpp.update.preprocessor", "0");
            setProperty("lexer.cpp.backquoted.strings", "2");
            setProperty("lexer.cpp.escape.sequence", "1");
            setProperty("lexer.cpp.continuation.only.in.strings", "1");
            setProperty("lexer.cpp.digit.separator", "_");
            setProperty("lexer.cpp.triplequoted.strings", "0");
            setProperty("lexer.cpp.hashquoted.strings", "0");
            send(Message::SetKeyWords, 0, reinterpret_cast<sptr_t>(kJavaScriptKeywords));
            send(Message::SetKeyWords, 1, reinterpret_cast<sptr_t>(kJavaScriptBuiltins));
            send(Message::SetKeyWords, 3, reinterpret_cast<sptr_t>(kJavaScriptGlobalClasses));
        } else if (mode == Mode::Json) {
            setProperty("lexer.json.escape.sequence", "1");
            send(Message::SetKeyWords, 0, reinterpret_cast<sptr_t>(kJsonKeywords));
            send(Message::SetKeyWords, 1, reinterpret_cast<sptr_t>(kJsonLdKeywords));
        }

        applyTheme();
        updateErrorMarkerImage();
        send(Message::Colourise, 0, -1);
        q_ptr->update();
    }

    void EditorItemPrivate::applyFont() {
        QString family = font.family();
        if (family.isEmpty())
            family = QFontDatabase::systemFont(QFontDatabase::FixedFont).family();
        const QByteArray familyUtf8 = family.toUtf8();

        qreal pointSize = font.pointSizeF();
        if (pointSize <= 0 && font.pixelSize() > 0)
            pointSize = font.pixelSize() * 72.0 / 96.0;
        if (pointSize <= 0)
            pointSize = 10.0;
        const int hundredths = qMax(1, qRound(pointSize * 100.0));

        const auto defaultFlags = styleFlags.value(STYLE_DEFAULT, StyleFlags{font.bold(), font.italic(), font.underline()});
        for (int style = 0; style <= STYLE_MAX; ++style) {
            send(Message::StyleSetFont, style, reinterpret_cast<sptr_t>(familyUtf8.constData()));
            send(Message::StyleSetSizeFractional, style, hundredths);
            const auto flags = styleFlags.value(style, defaultFlags);
            applyStyleFlags(style, flags.bold, flags.italic, flags.underline);
        }

        lineNumberDigits = 0;
        updateLineNumberMargin();
    }

    void EditorItemPrivate::initializeTheme() {
        using Style = EditorItem::Style;

        const QColor background(QStringLiteral("#ffffff"));
        const QColor foreground(QStringLiteral("#1f2328"));
        const QColor comment(QStringLiteral("#6a737d"));
        const QColor string(QStringLiteral("#0a3069"));
        const QColor green(QStringLiteral("#116329"));

        themeStyles = {
            {Style::Default, {foreground, background, {}}},
            {Style::Comment, {comment, background, {false, true, false}}},
            {Style::LineComment, {comment, background, {false, true, false}}},
            {Style::DocComment, {comment, background, {false, true, false}}},
            {Style::Number, {QColor(QStringLiteral("#0550ae")), background, {}}},
            {Style::Keyword, {QColor(QStringLiteral("#cf222e")), background, {}}},
            {Style::DoubleQuotedString, {string, background, {}}},
            {Style::SingleQuotedString, {string, background, {}}},
            {Style::StringEol, {foreground, QColor(QStringLiteral("#ffebe9")), {}}},
            {Style::Regex, {green, background, {}}},
            {Style::DocLineComment, {comment, background, {false, true, false}}},
            {Style::SecondaryKeyword, {QColor(QStringLiteral("#8250df")), background, {}}},
            {Style::GlobalClass, {QColor(QStringLiteral("#953800")), background, {}}},
            {Style::TemplateString, {string, background, {}}},
            {Style::EscapeSequence, {green, background, {}}},
            {Style::LineNumber, {QColor(QStringLiteral("#6e7781")), QColor(QStringLiteral("#f6f8fa")), {}}},
        };
    }

    void EditorItemPrivate::applyTheme() {
        styleFlags.clear();
        applyThemeStyle(EditorItem::Style::Default);
        for (auto it = themeStyles.cbegin(); it != themeStyles.cend(); ++it) {
            if (it.key() != EditorItem::Style::Default) {
                applyThemeStyle(it.key());
            }
        }
    }

    void EditorItemPrivate::applyThemeStyle(EditorItem::Style style) {
        using Style = EditorItem::Style;
        using Mode = EditorItem::Mode;

        const auto definition = themeStyles.value(style);
        if (style == Style::Default) {
            for (int styleId = 0; styleId <= STYLE_MAX; ++styleId) {
                if (!styleFlags.contains(styleId)) {
                    applyStyle(styleId, definition, false);
                }
            }
            applyStyle(STYLE_DEFAULT, definition, true);
        }
        if (mode == Mode::Json && style != Style::LineNumber) {
            for (const auto &[styleId, source] : kJsonStyleSources) {
                if (source == style) {
                    applyStyle(styleId, definition, true);
                }
            }
        } else if (style == Style::Default || style == Style::LineNumber || mode == Mode::JavaScript) {
            applyStyle(static_cast<int>(style), definition, true);
        }
    }

    void EditorItemPrivate::applyStyleColors(int style, const QColor &foreground, const QColor &background) {
        if (style < 0 || style > STYLE_MAX)
            return;
        if (foreground.isValid())
            send(Message::StyleSetFore, style, scintillaColor(foreground));
        if (background.isValid()) {
            send(Message::StyleSetBack, style, scintillaColor(background));
            if (style == STYLE_DEFAULT) {
                q_ptr->setFillColor(background);
            }
        }
    }

    void EditorItemPrivate::applyStyleFlags(int style, bool bold, bool italic, bool underline) {
        send(Message::StyleSetBold, style, bold);
        send(Message::StyleSetItalic, style, italic);
        send(Message::StyleSetUnderline, style, underline);
    }

    void EditorItemPrivate::applyStyle(int style, const StyleDefinition &definition, bool trackFlags) {
        applyStyleColors(style, definition.foreground, definition.background);
        applyStyleFlags(style, definition.flags.bold, definition.flags.italic, definition.flags.underline);
        if (trackFlags)
            styleFlags.insert(style, definition.flags);
    }

    void EditorItemPrivate::updateLineNumberMargin() {
        if (!showLineNumbers) {
            if (lineNumberDigits != 0) {
                send(Message::SetMarginWidthN, 0, 0);
                lineNumberDigits = 0;
            }
            return;
        }

        const int count = std::max(1, lineCountOf(backend.get()));
        const int digits = std::max(3, static_cast<int>(QString::number(count).size()));
        if (digits == lineNumberDigits)
            return;
        lineNumberDigits = digits;
        const int characterWidth = static_cast<int>(send(Message::TextWidth, STYLE_LINENUMBER, reinterpret_cast<sptr_t>("9")));
        send(Message::SetMarginWidthN, 0, characterWidth * digits + 12);
    }

    void EditorItemPrivate::updateMarkerMargin() {
        send(Message::SetMarginWidthN, kMarkerMargin, errorLines.isEmpty() ? 0 : kMarkerMarginWidth);
    }

    void EditorItemPrivate::updateErrorMarkerImage(qreal devicePixelRatio) {
        if (devicePixelRatio <= 0) {
            devicePixelRatio = q_ptr->window() ? q_ptr->window()->effectiveDevicePixelRatio() : 1.0;
        }
        const int extent = std::clamp(static_cast<int>(send(Message::TextHeight)) - 2, 1, kErrorMarkerExtent);
        const int pixelExtent = qMax(extent, qRound(extent * devicePixelRatio));
        using Icons = SVS::FluentSystemIcons;
        const auto icon = Icons::getIcon(QStringLiteral("error_circle"), Icons::Auto, kErrorMarkerExtent, Icons::Filled, Icons::NoMirror, Icons::NoRotate, pixelExtent);
        if (icon.isNull()) {
            return;
        }

        auto image = icon.toImage().convertToFormat(QImage::Format_ARGB32_Premultiplied);
        image.setDevicePixelRatio(1.0);
        {
            QPainter painter(&image);
            painter.setCompositionMode(QPainter::CompositionMode_SourceIn);
            painter.fillRect(image.rect(), errorMarkerColor);
        }
        image = image.convertToFormat(QImage::Format_RGBA8888);
        send(Message::RGBAImageSetWidth, image.width());
        send(Message::RGBAImageSetHeight, image.height());
        send(Message::RGBAImageSetScale, qRound(100.0 * pixelExtent / extent));
        send(Message::MarkerDefineRGBAImage, kErrorMarker, reinterpret_cast<sptr_t>(image.constBits()));
    }

    void EditorItemPrivate::applyErrorMarkers() {
        send(Message::MarkerDeleteAll, kErrorMarker);
        const int count = lineCountOf(backend.get());
        for (int line : errorLines) {
            if (line >= 0 && line < count)
                send(Message::MarkerAdd, line, kErrorMarker);
        }
        updateMarkerMargin();
        q_ptr->update();
    }

    void EditorItemPrivate::updateModified() {
        const bool nowModified = send(Message::GetModify) != 0;
        if (modified == nowModified)
            return;
        modified = nowModified;
        Q_EMIT q_ptr->modifiedChanged();
    }

    void EditorItemPrivate::updateEditState() {
        const bool nowCanUndo = !readOnly && send(Message::CanUndo) != 0;
        if (canUndo != nowCanUndo) {
            canUndo = nowCanUndo;
            Q_EMIT q_ptr->canUndoChanged();
        }
        const bool nowCanRedo = !readOnly && send(Message::CanRedo) != 0;
        if (canRedo != nowCanRedo) {
            canRedo = nowCanRedo;
            Q_EMIT q_ptr->canRedoChanged();
        }
    }

    void EditorItemPrivate::updateCursorState() {
        const int position = static_cast<int>(send(Message::GetCurrentPos));
        const int line = static_cast<int>(send(Message::LineFromPosition, position));
        const int column = static_cast<int>(send(Message::GetColumn, position));
        if (cursorPosition != position || cursorLine != line || cursorColumn != column) {
            cursorPosition = position;
            cursorLine = line;
            cursorColumn = column;
            Q_EMIT q_ptr->cursorPositionChanged();
        }

        const int start = static_cast<int>(send(Message::GetSelectionStart));
        const int end = static_cast<int>(send(Message::GetSelectionEnd));
        const bool nowHasSelection = start != end;
        if (hasSelection != nowHasSelection) {
            hasSelection = nowHasSelection;
            Q_EMIT q_ptr->hasSelectionChanged();
        }
        if (selectionStart == start && selectionEnd == end)
            return;
        selectionStart = start;
        selectionEnd = end;

        QString selection;
        const int length = static_cast<int>(send(Message::GetSelText));
        if (length > 0) {
            QByteArray buffer(length + 1, '\0');
            send(Message::GetSelText, static_cast<uptr_t>(length + 1), reinterpret_cast<sptr_t>(buffer.data()));
            selection = QString::fromUtf8(buffer.constData(), length);
        }
        selectedText = selection;
        Q_EMIT q_ptr->selectionChanged();
    }

    void EditorItemPrivate::handleTextChanged() {
        updateLineNumberMargin();
        updateModified();
        updateEditState();
        updateCursorState();
        Q_EMIT q_ptr->textChanged();
        q_ptr->update();
    }

    void EditorItemPrivate::handleNotification(const Scintilla::NotificationData &notification) {
        switch (notification.nmhdr.code) {
            case Notification::UpdateUI:
                if (FlagSet(notification.updated, Update::Selection)) {
                    updateCursorState();
                    q_ptr->updateInputMethod(Qt::ImQueryInput);
                }
                if (FlagSet(notification.updated, Update::Content)) {
                    updateModified();
                    updateEditState();
                }
                break;
            case Notification::SavePointReached:
            case Notification::SavePointLeft:
                updateModified();
                break;
            default:
                break;
        }
    }

    EditorItem::EditorItem(QQuickItem *parent)
        : QQuickPaintedItem(parent), d_ptr(new EditorItemPrivate(this)) {
        setFlag(ItemAcceptsInputMethod, true);
        setFlag(ItemAcceptsDrops, true);
        setAcceptedMouseButtons(Qt::AllButtons);
        setAcceptHoverEvents(true);
        setActiveFocusOnTab(true);
        setCursor(QCursor(Qt::IBeamCursor));
        setOpaquePainting(true);
        setRenderTarget(QQuickPaintedItem::Image);
        setAntialiasing(true);
    }

    EditorItem::~EditorItem() = default;

    QString EditorItem::text() const {
        const int length = static_cast<int>(d_ptr->send(Message::GetTextLength));
        if (length <= 0)
            return {};
        QByteArray buffer(length + 1, '\0');
        d_ptr->send(Message::GetText, static_cast<quintptr>(length + 1), reinterpret_cast<qintptr>(buffer.data()));
        return QString::fromUtf8(buffer.constData(), length);
    }

    void EditorItem::setText(const QString &text) {
        if (text == this->text())
            return;
        const QByteArray bytes = text.toUtf8();
        const bool wasReadOnly = d_ptr->readOnly;
        if (wasReadOnly) {
            d_ptr->send(Message::SetReadOnly, 0);
        }
        d_ptr->send(Message::SetText, 0, reinterpret_cast<qintptr>(bytes.constData()));
        if (wasReadOnly) {
            d_ptr->send(Message::EmptyUndoBuffer);
            d_ptr->send(Message::SetReadOnly, d_ptr->readOnly);
        }
        d_ptr->applyErrorMarkers();
        d_ptr->updateLineNumberMargin();
        d_ptr->updateModified();
        d_ptr->updateEditState();
        d_ptr->updateCursorState();
        update();
    }

    EditorItem::Mode EditorItem::mode() const {
        return d_ptr->mode;
    }

    void EditorItem::setMode(Mode mode) {
        if (d_ptr->mode == mode)
            return;
        d_ptr->mode = mode;
        d_ptr->loadLexer();
        Q_EMIT modeChanged();
    }

    bool EditorItem::isReadOnly() const {
        return d_ptr->readOnly;
    }

    void EditorItem::setReadOnly(bool readOnly) {
        if (d_ptr->readOnly == readOnly)
            return;
        d_ptr->readOnly = readOnly;
        d_ptr->send(Message::SetReadOnly, readOnly ? 1 : 0);
        d_ptr->updateEditState();
        updateInputMethod(Qt::ImEnabled | Qt::ImReadOnly);
        Q_EMIT readOnlyChanged();
        update();
    }

    QFont EditorItem::font() const {
        return d_ptr->font;
    }

    void EditorItem::setFont(const QFont &font) {
        if (d_ptr->font == font)
            return;
        d_ptr->font = font;
        d_ptr->applyFont();
        d_ptr->updateErrorMarkerImage();
        d_ptr->send(Message::Colourise, 0, -1);
        updateInputMethod(Qt::ImQueryInput);
        Q_EMIT fontChanged();
        update();
    }

    bool EditorItem::showLineNumbers() const {
        return d_ptr->showLineNumbers;
    }

    void EditorItem::setShowLineNumbers(bool showLineNumbers) {
        if (d_ptr->showLineNumbers == showLineNumbers)
            return;
        d_ptr->showLineNumbers = showLineNumbers;
        d_ptr->lineNumberDigits = 0;
        d_ptr->updateLineNumberMargin();
        Q_EMIT showLineNumbersChanged();
        update();
    }

    bool EditorItem::highlightCurrentLine() const {
        return d_ptr->highlightCurrentLine;
    }

    void EditorItem::setHighlightCurrentLine(bool highlightCurrentLine) {
        if (d_ptr->highlightCurrentLine == highlightCurrentLine)
            return;
        d_ptr->highlightCurrentLine = highlightCurrentLine;
        d_ptr->send(Message::SetCaretLineVisible, highlightCurrentLine ? 1 : 0);
        Q_EMIT highlightCurrentLineChanged();
        update();
    }

    int EditorItem::tabWidth() const {
        return d_ptr->tabWidth;
    }

    void EditorItem::setTabWidth(int tabWidth) {
        tabWidth = std::max(1, tabWidth);
        if (d_ptr->tabWidth == tabWidth)
            return;
        d_ptr->tabWidth = tabWidth;
        d_ptr->send(Message::SetTabWidth, tabWidth);
        d_ptr->send(Message::SetIndent, tabWidth);
        Q_EMIT tabWidthChanged();
        update();
    }

    bool EditorItem::indentWithSpaces() const {
        return d_ptr->indentWithSpaces;
    }

    void EditorItem::setIndentWithSpaces(bool indentWithSpaces) {
        if (d_ptr->indentWithSpaces == indentWithSpaces)
            return;
        d_ptr->indentWithSpaces = indentWithSpaces;
        d_ptr->send(Message::SetUseTabs, indentWithSpaces ? 0 : 1);
        Q_EMIT indentWithSpacesChanged();
    }

    QColor EditorItem::caretColor() const {
        return d_ptr->caretColor;
    }

    void EditorItem::setCaretColor(const QColor &color) {
        if (!color.isValid() || d_ptr->caretColor == color)
            return;
        d_ptr->caretColor = color;
        d_ptr->send(Message::SetCaretFore, scintillaColor(color));
        Q_EMIT caretColorChanged();
        update();
    }

    QColor EditorItem::selectionBackgroundColor() const {
        return d_ptr->selectionBackgroundColor;
    }

    void EditorItem::setSelectionBackgroundColor(const QColor &color) {
        if (d_ptr->selectionBackgroundColor == color)
            return;
        d_ptr->selectionBackgroundColor = color;
        d_ptr->send(Message::SetSelBack, color.isValid() ? 1 : 0, color.isValid() ? scintillaColor(color) : 0);
        Q_EMIT selectionBackgroundColorChanged();
        update();
    }

    QColor EditorItem::selectionTextColor() const {
        return d_ptr->selectionTextColor;
    }

    void EditorItem::setSelectionTextColor(const QColor &color) {
        if (d_ptr->selectionTextColor == color)
            return;
        d_ptr->selectionTextColor = color;
        d_ptr->send(Message::SetSelFore, color.isValid() ? 1 : 0, color.isValid() ? scintillaColor(color) : 0);
        Q_EMIT selectionTextColorChanged();
        update();
    }

    QColor EditorItem::currentLineBackgroundColor() const {
        return d_ptr->currentLineBackgroundColor;
    }

    void EditorItem::setCurrentLineBackgroundColor(const QColor &color) {
        if (d_ptr->currentLineBackgroundColor == color)
            return;
        d_ptr->currentLineBackgroundColor = color;
        d_ptr->send(Message::SetCaretLineBack, color.isValid() ? scintillaColor(color) : 0);
        d_ptr->send(Message::SetCaretLineBackAlpha, color.isValid() ? qBound(0, qRound(color.alphaF() * 256.0), 256) : 0);
        Q_EMIT currentLineBackgroundColorChanged();
        update();
    }

    QColor EditorItem::errorMarkerColor() const {
        return d_ptr->errorMarkerColor;
    }

    void EditorItem::setErrorMarkerColor(const QColor &color) {
        if (!color.isValid() || d_ptr->errorMarkerColor == color)
            return;
        d_ptr->errorMarkerColor = color;
        d_ptr->updateErrorMarkerImage();
        Q_EMIT errorMarkerColorChanged();
        update();
    }

    QList<int> EditorItem::errorLines() const {
        return d_ptr->errorLines;
    }

    void EditorItem::setErrorLines(const QList<int> &lines) {
        QList<int> normalized;
        normalized.reserve(lines.size());
        for (int line : lines) {
            if (line >= 0)
                normalized.append(line);
        }
        std::sort(normalized.begin(), normalized.end());
        normalized.erase(std::unique(normalized.begin(), normalized.end()), normalized.end());
        if (normalized == d_ptr->errorLines)
            return;
        d_ptr->errorLines = normalized;
        d_ptr->applyErrorMarkers();
        Q_EMIT errorLinesChanged();
    }

    Qt::ScrollBarPolicy EditorItem::verticalScrollBarPolicy() const {
        return d_ptr->verticalScrollBarPolicy;
    }

    void EditorItem::setVerticalScrollBarPolicy(Qt::ScrollBarPolicy policy) {
        if (d_ptr->verticalScrollBarPolicy == policy)
            return;
        d_ptr->verticalScrollBarPolicy = policy;
        Q_EMIT verticalScrollBarPolicyChanged();
    }

    Qt::ScrollBarPolicy EditorItem::horizontalScrollBarPolicy() const {
        return d_ptr->horizontalScrollBarPolicy;
    }

    void EditorItem::setHorizontalScrollBarPolicy(Qt::ScrollBarPolicy policy) {
        if (d_ptr->horizontalScrollBarPolicy == policy)
            return;
        d_ptr->horizontalScrollBarPolicy = policy;
        Q_EMIT horizontalScrollBarPolicyChanged();
    }

    int EditorItem::verticalScrollPosition() const {
        return d_ptr->verticalScrollPosition;
    }

    void EditorItem::setVerticalScrollPosition(int position) {
        position = std::clamp(position, 0, std::max(0, d_ptr->verticalScrollMaximum));
        if (d_ptr->verticalScrollPosition == position)
            return;
        d_ptr->send(Message::SetFirstVisibleLine, static_cast<quintptr>(position));
        const int actual = static_cast<int>(d_ptr->send(Message::GetFirstVisibleLine));
        if (d_ptr->verticalScrollPosition != actual) {
            d_ptr->verticalScrollPosition = actual;
            Q_EMIT verticalScrollPositionChanged();
        }
    }

    int EditorItem::verticalScrollMaximum() const {
        return d_ptr->verticalScrollMaximum;
    }

    int EditorItem::verticalScrollPageSize() const {
        return d_ptr->verticalScrollPageSize;
    }

    int EditorItem::horizontalScrollPosition() const {
        return d_ptr->horizontalScrollPosition;
    }

    void EditorItem::setHorizontalScrollPosition(int position) {
        position = std::clamp(position, 0, std::max(0, d_ptr->horizontalScrollMaximum));
        if (d_ptr->horizontalScrollPosition == position)
            return;
        d_ptr->send(Message::SetXOffset, static_cast<quintptr>(position));
        const int actual = static_cast<int>(d_ptr->send(Message::GetXOffset));
        if (d_ptr->horizontalScrollPosition != actual) {
            d_ptr->horizontalScrollPosition = actual;
            Q_EMIT horizontalScrollPositionChanged();
        }
    }

    int EditorItem::horizontalScrollMaximum() const {
        return d_ptr->horizontalScrollMaximum;
    }

    int EditorItem::horizontalScrollPageSize() const {
        return d_ptr->horizontalScrollPageSize;
    }

    int EditorItem::textAreaLeft() const {
        return d_ptr->textAreaLeft;
    }

    int EditorItem::cursorPosition() const {
        return d_ptr->cursorPosition;
    }

    int EditorItem::cursorLine() const {
        return d_ptr->cursorLine;
    }

    int EditorItem::cursorColumn() const {
        return d_ptr->cursorColumn;
    }

    QString EditorItem::selectedText() const {
        return d_ptr->selectedText;
    }

    bool EditorItem::isModified() const {
        return d_ptr->modified;
    }

    bool EditorItem::canUndo() const {
        return d_ptr->canUndo;
    }

    bool EditorItem::canRedo() const {
        return d_ptr->canRedo;
    }

    bool EditorItem::hasSelection() const {
        return d_ptr->hasSelection;
    }

    void EditorItem::setStyle(Style style, const QColor &foreground, const QColor &background, bool bold, bool italic, bool underline) {
        const auto it = d_ptr->themeStyles.find(style);
        if (it == d_ptr->themeStyles.end()) {
            return;
        }
        if (foreground.isValid()) {
            it->foreground = foreground;
        }
        if (background.isValid()) {
            it->background = background;
        }
        it->flags = {bold, italic, underline};
        d_ptr->applyThemeStyle(style);
        update();
    }

    void EditorItem::setRawStyle(int style, const QColor &foreground, const QColor &background, bool bold, bool italic, bool underline) {
        if (style < 0 || style > STYLE_MAX)
            return;
        d_ptr->applyStyle(style, {foreground, background, {bold, italic, underline}}, true);
        update();
    }

    void EditorItem::setCursorPosition(int line, int column) {
        const int count = std::max(1, static_cast<int>(d_ptr->send(Message::GetLineCount)));
        line = std::clamp(line, 0, count - 1);
        column = std::max(0, column);
        qintptr position = d_ptr->send(Message::FindColumn, static_cast<quintptr>(line), column);
        if (position < 0)
            position = d_ptr->send(Message::PositionFromLine, static_cast<quintptr>(line));
        d_ptr->send(Message::GotoPos, static_cast<quintptr>(position));
        d_ptr->send(Message::ScrollCaret);
        d_ptr->updateCursorState();
        update();
    }

    void EditorItem::setSelection(int anchor, int caret) {
        const int length = static_cast<int>(d_ptr->send(Message::GetLength));
        anchor = std::clamp(anchor, 0, length);
        caret = std::clamp(caret, 0, length);
        d_ptr->send(Message::SetSelectionStart, static_cast<quintptr>(anchor));
        d_ptr->send(Message::SetSelectionEnd, static_cast<quintptr>(caret));
        d_ptr->updateCursorState();
        update();
    }

    void EditorItem::scrollToLine(int line) {
        const int count = std::max(1, static_cast<int>(d_ptr->send(Message::GetLineCount)));
        line = std::clamp(line, 0, count - 1);
        d_ptr->send(Message::SetFirstVisibleLine, static_cast<quintptr>(line));
        const int actual = static_cast<int>(d_ptr->send(Message::GetFirstVisibleLine));
        if (d_ptr->verticalScrollPosition != actual) {
            d_ptr->verticalScrollPosition = actual;
            Q_EMIT verticalScrollPositionChanged();
        }
    }

    void EditorItem::ensureCursorVisible() {
        d_ptr->send(Message::ScrollCaret);
        const int line = static_cast<int>(d_ptr->send(Message::GetFirstVisibleLine));
        if (line != d_ptr->verticalScrollPosition) {
            d_ptr->verticalScrollPosition = line;
            Q_EMIT verticalScrollPositionChanged();
        }
    }

    void EditorItem::undo() {
        d_ptr->send(Message::Undo);
        d_ptr->updateEditState();
        d_ptr->updateCursorState();
        d_ptr->updateModified();
        update();
    }

    void EditorItem::redo() {
        d_ptr->send(Message::Redo);
        d_ptr->updateEditState();
        d_ptr->updateCursorState();
        d_ptr->updateModified();
        update();
    }

    void EditorItem::cut() {
        d_ptr->send(Message::Cut);
        d_ptr->updateEditState();
        d_ptr->updateCursorState();
        d_ptr->updateModified();
        update();
    }

    void EditorItem::copy() {
        d_ptr->send(Message::Copy);
    }

    void EditorItem::paste() {
        d_ptr->send(Message::Paste);
        d_ptr->updateEditState();
        d_ptr->updateCursorState();
        d_ptr->updateModified();
        update();
    }

    void EditorItem::selectAll() {
        d_ptr->send(Message::SelectAll);
        d_ptr->updateCursorState();
        update();
    }

    int EditorItem::lineCount() const {
        return lineCountOf(d_ptr->backend.get());
    }

    int EditorItem::characterCount() const {
        return static_cast<int>(d_ptr->send(Message::GetLength));
    }

    qint64 EditorItem::sendMessage(quint32 message, qulonglong wParam, qint64 lParam) {
        return static_cast<qint64>(send(message, static_cast<quintptr>(wParam), static_cast<qintptr>(lParam)));
    }

    qintptr EditorItem::send(quint32 message, quintptr wParam, qintptr lParam) const {
        return static_cast<qintptr>(d_ptr->backend->send(static_cast<Message>(message), static_cast<uptr_t>(wParam), static_cast<sptr_t>(lParam)));
    }

    qintptr EditorItem::sends(quint32 message, quintptr wParam, const char *text) const {
        return static_cast<qintptr>(d_ptr->backend->sends(static_cast<Message>(message), static_cast<uptr_t>(wParam), text));
    }

    void EditorItem::paint(QPainter *painter) {
        d_ptr->paint(painter);
    }

    void EditorItem::itemChange(ItemChange change, const ItemChangeData &value) {
        QQuickPaintedItem::itemChange(change, value);
        if (d_ptr.isNull()) {
            return;
        }
        if (change == ItemDevicePixelRatioHasChanged) {
            d_ptr->backend->invalidateHorizontalWidths();
            d_ptr->updateErrorMarkerImage(value.realValue);
        } else if (change == ItemSceneChange && value.window) {
            d_ptr->backend->invalidateHorizontalWidths();
            d_ptr->updateErrorMarkerImage(value.window->effectiveDevicePixelRatio());
        }
    }

    void EditorItem::geometryChange(const QRectF &newGeometry, const QRectF &oldGeometry) {
        QQuickPaintedItem::geometryChange(newGeometry, oldGeometry);
        if (newGeometry.size() != oldGeometry.size()) {
            d_ptr->backend->resize();
            update();
        }
    }

    void EditorItem::focusInEvent(QFocusEvent *event) {
        QQuickPaintedItem::focusInEvent(event);
        d_ptr->backend->focusChanged(true);
    }

    void EditorItem::focusOutEvent(QFocusEvent *event) {
        QQuickPaintedItem::focusOutEvent(event);
        d_ptr->backend->focusChanged(false);
    }

    void EditorItem::keyPressEvent(QKeyEvent *event) {
        if (d_ptr->backend->handleKeyPress(event)) {
            event->accept();
            return;
        }
        QQuickPaintedItem::keyPressEvent(event);
    }

    bool EditorItem::event(QEvent *event) {
        if (event->type() == QEvent::ShortcutOverride && d_ptr->backend->acceptsShortcutOverride(static_cast<QKeyEvent *>(event))) {
            event->accept();
            return true;
        }
        return QQuickPaintedItem::event(event);
    }

    void EditorItem::mousePressEvent(QMouseEvent *event) {
        forceActiveFocus(Qt::MouseFocusReason);
        event->accept();
        d_ptr->backend->handleMousePress(event);
    }

    void EditorItem::mouseDoubleClickEvent(QMouseEvent *event) {
        mousePressEvent(event);
    }

    void EditorItem::mouseMoveEvent(QMouseEvent *event) {
        event->accept();
        d_ptr->backend->handleMouseMove(event);
    }

    void EditorItem::mouseReleaseEvent(QMouseEvent *event) {
        event->accept();
        d_ptr->backend->handleMouseRelease(event);
    }

    void EditorItem::wheelEvent(QWheelEvent *event) {
        const bool verticalAllowed = d_ptr->verticalScrollBarPolicy != Qt::ScrollBarAlwaysOff;
        const bool horizontalAllowed = d_ptr->horizontalScrollBarPolicy != Qt::ScrollBarAlwaysOff;
        const QPoint angle = event->angleDelta();
        const QPoint pixels = event->pixelDelta();

        if (event->modifiers().testFlag(Qt::ControlModifier)) {
            const int delta = angle.y() != 0 ? angle.y() : pixels.y();
            if (delta != 0) {
                QFont font = d_ptr->font;
                qreal pointSize = font.pointSizeF();
                if (pointSize <= 0) {
                    pointSize = font.pixelSize() > 0 ? font.pixelSize() * 72.0 / 96.0 : 10.0;
                }
                pointSize = std::clamp(pointSize + (delta > 0 ? 1.0 : -1.0), 4.0, 72.0);
                font.setPointSizeF(pointSize);
                setFont(font);
                event->accept();
                return;
            }
        }

        const bool usePixelDelta = !pixels.isNull();
        QPoint delta = usePixelDelta ? pixels : angle;
        if (horizontalAllowed && delta.x() == 0 && event->modifiers().testFlag(Qt::ShiftModifier)) {
            delta.setX(delta.y());
            delta.setY(0);
        }

        const int wheelScrollLines = QGuiApplication::styleHints()->wheelScrollLines();
        const bool scrollVertically = verticalAllowed && delta.y() != 0;
        const bool scrollHorizontally = horizontalAllowed && delta.x() != 0;
        if (scrollVertically) {
            const auto lineHeight = static_cast<qreal>(std::max<sptr_t>(1, d_ptr->send(Message::TextHeight)));
            if (usePixelDelta) {
                d_ptr->verticalWheelRemainder -= delta.y();
            } else {
                d_ptr->verticalWheelRemainder -= delta.y() / 120.0 * wheelScrollLines * lineHeight;
            }
            const int lines = static_cast<int>(d_ptr->verticalWheelRemainder / lineHeight);
            d_ptr->verticalWheelRemainder -= lines * lineHeight;
            if (lines != 0) {
                d_ptr->send(Message::LineScroll, 0, lines);
            }
            if ((verticalScrollPosition() == 0 && d_ptr->verticalWheelRemainder < 0)
                || (verticalScrollPosition() >= verticalScrollMaximum() && d_ptr->verticalWheelRemainder > 0)) {
                d_ptr->verticalWheelRemainder = 0;
            }
        }

        if (scrollHorizontally) {
            if (usePixelDelta) {
                d_ptr->horizontalWheelRemainder -= delta.x();
            } else {
                const auto spaceWidth = std::max<sptr_t>(1, d_ptr->send(Message::TextWidth, STYLE_DEFAULT, reinterpret_cast<sptr_t>(" ")));
                d_ptr->horizontalWheelRemainder -= delta.x() / 120.0 * wheelScrollLines * spaceWidth;
            }
            const int distance = static_cast<int>(d_ptr->horizontalWheelRemainder);
            d_ptr->horizontalWheelRemainder -= distance;
            if (distance != 0) {
                setHorizontalScrollPosition(horizontalScrollPosition() + distance);
            }
            if ((horizontalScrollPosition() == 0 && d_ptr->horizontalWheelRemainder < 0)
                || (horizontalScrollPosition() >= horizontalScrollMaximum() && d_ptr->horizontalWheelRemainder > 0)) {
                d_ptr->horizontalWheelRemainder = 0;
            }
        }

        if (scrollVertically || scrollHorizontally) {
            event->accept();
            return;
        }
        QQuickPaintedItem::wheelEvent(event);
    }

    void EditorItem::inputMethodEvent(QInputMethodEvent *event) {
        event->accept();
        d_ptr->backend->handleInputMethodEvent(event);
    }

    QVariant EditorItem::inputMethodQuery(Qt::InputMethodQuery query) const {
        return d_ptr->backend->inputMethodQuery(query);
    }

    void EditorItem::dragEnterEvent(QDragEnterEvent *event) {
        d_ptr->backend->handleDragEnter(event);
    }

    void EditorItem::dragMoveEvent(QDragMoveEvent *event) {
        d_ptr->backend->handleDragMove(event);
    }

    void EditorItem::dragLeaveEvent(QDragLeaveEvent *event) {
        Q_UNUSED(event);
        d_ptr->backend->handleDragLeave();
    }

    void EditorItem::dropEvent(QDropEvent *event) {
        d_ptr->backend->handleDrop(event);
    }

}
