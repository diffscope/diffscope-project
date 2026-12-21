// SPDX-FileCopyrightText: Team OpenVPI
// SPDX-License-Identifier: LGPL-3.0-or-later

#ifndef DIFFSCOPE_JAVASCRIPTEDITOR_EDITORITEM_P_H
#define DIFFSCOPE_JAVASCRIPTEDITOR_EDITORITEM_P_H

#include <javascripteditor/EditorItem.h>

#include <memory>

#include <QHash>
#include <QImage>
#include <QList>
#include <QPainter>
#include <QString>

#include <javascripteditor/private/ScintillaBackend_p.h>
#include <javascripteditor/private/ScintillaQuickHost_p.h>

namespace JavaScriptEditor {

    class EditorItemPrivate : public ScintillaQuickHost {
    public:
        struct StyleFlags {
            bool bold = false;
            bool italic = false;
            bool underline = false;
        };

        struct StyleDefinition {
            QColor foreground;
            QColor background;
            StyleFlags flags;
        };

        explicit EditorItemPrivate(EditorItem *q);
        ~EditorItemPrivate() override;

        QSizeF viewportSize() const override;
        QPaintDevice *paintDevice() const override;
        QPainter *activePainter() const override;
        void repaint(const QRectF &rect) override;
        void setEditorCursor(Qt::CursorShape shape) override;
        void focusEditor() override;
        QObject *dragSource() override;

        Scintilla::sptr_t send(Scintilla::Message message, Scintilla::uptr_t wParam = 0, Scintilla::sptr_t lParam = 0) const;
        void paint(QPainter *painter);

        void initialize();
        void loadLexer();
        void applyFont();
        void initializeTheme();
        void applyTheme();
        void applyThemeStyle(EditorItem::Style style);
        void applyStyle(int style, const StyleDefinition &definition, bool trackFlags);
        void applyStyleColors(int style, const QColor &foreground, const QColor &background);
        void applyStyleFlags(int style, bool bold, bool italic, bool underline);
        void updateLineNumberMargin();
        void updateMarkerMargin();
        void updateErrorMarkerImage(qreal devicePixelRatio = 0);
        void applyErrorMarkers();
        void updateModified();
        void updateEditState();
        void updateCursorState();
        void handleTextChanged();
        void handleNotification(const Scintilla::NotificationData &notification);

        EditorItem *q_ptr = nullptr;
        std::unique_ptr<ScintillaBackend> backend;
        QImage measurementImage;
        QPainter *paintPainter = nullptr;

        QHash<EditorItem::Style, StyleDefinition> themeStyles;
        QHash<int, StyleFlags> styleFlags;

        EditorItem::Mode mode = EditorItem::Mode::JavaScript;
        bool readOnly = false;
        QFont font;
        bool showLineNumbers = true;
        bool highlightCurrentLine = true;
        int tabWidth = 4;
        bool indentWithSpaces = true;
        QColor caretColor;
        QColor selectionBackgroundColor;
        QColor selectionTextColor;
        QColor currentLineBackgroundColor;
        QColor errorMarkerColor;
        QList<int> errorLines;
        Qt::ScrollBarPolicy verticalScrollBarPolicy = Qt::ScrollBarAsNeeded;
        Qt::ScrollBarPolicy horizontalScrollBarPolicy = Qt::ScrollBarAsNeeded;

        int verticalScrollPosition = 0;
        int verticalScrollMaximum = 0;
        int verticalScrollPageSize = 0;
        int horizontalScrollPosition = 0;
        int horizontalScrollMaximum = 0;
        int horizontalScrollPageSize = 0;
        int textAreaLeft = 0;

        int cursorPosition = 0;
        int cursorLine = 0;
        int cursorColumn = 0;
        int selectionStart = 0;
        int selectionEnd = 0;
        QString selectedText;
        bool modified = false;
        bool canUndo = false;
        bool canRedo = false;
        bool hasSelection = false;
        int lineNumberDigits = 0;
        qreal verticalWheelRemainder = 0;
        qreal horizontalWheelRemainder = 0;
    };

}

#endif // DIFFSCOPE_JAVASCRIPTEDITOR_EDITORITEM_P_H
