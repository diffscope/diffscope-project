// SPDX-FileCopyrightText: Team OpenVPI
// SPDX-License-Identifier: LGPL-3.0-or-later

#ifndef DIFFSCOPE_JAVASCRIPTEDITOR_EDITORITEM_H
#define DIFFSCOPE_JAVASCRIPTEDITOR_EDITORITEM_H

#include <QColor>
#include <QFont>
#include <QList>
#include <QQuickPaintedItem>
#include <QScopedPointer>
#include <QVariant>
#include <qqmlintegration.h>

#include <javascripteditor/JavaScriptEditorGlobal.h>

class QDragEnterEvent;
class QDragLeaveEvent;
class QDragMoveEvent;
class QDropEvent;
class QEvent;
class QFocusEvent;
class QInputMethodEvent;
class QKeyEvent;
class QMouseEvent;
class QPainter;
class QWheelEvent;

namespace JavaScriptEditor {

    class EditorItemPrivate;

    class JAVASCRIPTEDITOR_EXPORT EditorItem : public QQuickPaintedItem {
        Q_OBJECT
        QML_ELEMENT
        Q_DECLARE_PRIVATE(EditorItem)

        Q_PROPERTY(QString text READ text WRITE setText NOTIFY textChanged)
        Q_PROPERTY(Mode mode READ mode WRITE setMode NOTIFY modeChanged)
        Q_PROPERTY(bool readOnly READ isReadOnly WRITE setReadOnly NOTIFY readOnlyChanged)
        Q_PROPERTY(QFont font READ font WRITE setFont NOTIFY fontChanged)
        Q_PROPERTY(bool showLineNumbers READ showLineNumbers WRITE setShowLineNumbers NOTIFY showLineNumbersChanged)
        Q_PROPERTY(bool highlightCurrentLine READ highlightCurrentLine WRITE setHighlightCurrentLine NOTIFY highlightCurrentLineChanged)
        Q_PROPERTY(int tabWidth READ tabWidth WRITE setTabWidth NOTIFY tabWidthChanged)
        Q_PROPERTY(bool indentWithSpaces READ indentWithSpaces WRITE setIndentWithSpaces NOTIFY indentWithSpacesChanged)
        Q_PROPERTY(QColor caretColor READ caretColor WRITE setCaretColor NOTIFY caretColorChanged)
        Q_PROPERTY(QColor selectionBackgroundColor READ selectionBackgroundColor WRITE setSelectionBackgroundColor NOTIFY selectionBackgroundColorChanged)
        Q_PROPERTY(QColor selectionTextColor READ selectionTextColor WRITE setSelectionTextColor NOTIFY selectionTextColorChanged)
        Q_PROPERTY(QColor currentLineBackgroundColor READ currentLineBackgroundColor WRITE setCurrentLineBackgroundColor NOTIFY currentLineBackgroundColorChanged)
        Q_PROPERTY(QColor errorMarkerColor READ errorMarkerColor WRITE setErrorMarkerColor NOTIFY errorMarkerColorChanged)
        Q_PROPERTY(QList<int> errorLines READ errorLines WRITE setErrorLines NOTIFY errorLinesChanged)
        Q_PROPERTY(Qt::ScrollBarPolicy verticalScrollBarPolicy READ verticalScrollBarPolicy WRITE setVerticalScrollBarPolicy NOTIFY verticalScrollBarPolicyChanged)
        Q_PROPERTY(Qt::ScrollBarPolicy horizontalScrollBarPolicy READ horizontalScrollBarPolicy WRITE setHorizontalScrollBarPolicy NOTIFY horizontalScrollBarPolicyChanged)
        Q_PROPERTY(int verticalScrollPosition READ verticalScrollPosition WRITE setVerticalScrollPosition NOTIFY verticalScrollPositionChanged)
        Q_PROPERTY(int verticalScrollMaximum READ verticalScrollMaximum NOTIFY verticalScrollRangeChanged)
        Q_PROPERTY(int verticalScrollPageSize READ verticalScrollPageSize NOTIFY verticalScrollRangeChanged)
        Q_PROPERTY(int horizontalScrollPosition READ horizontalScrollPosition WRITE setHorizontalScrollPosition NOTIFY horizontalScrollPositionChanged)
        Q_PROPERTY(int horizontalScrollMaximum READ horizontalScrollMaximum NOTIFY horizontalScrollRangeChanged)
        Q_PROPERTY(int horizontalScrollPageSize READ horizontalScrollPageSize NOTIFY horizontalScrollRangeChanged)
        Q_PROPERTY(int textAreaLeft READ textAreaLeft NOTIFY horizontalScrollRangeChanged)
        Q_PROPERTY(int cursorPosition READ cursorPosition NOTIFY cursorPositionChanged)
        Q_PROPERTY(int cursorLine READ cursorLine NOTIFY cursorPositionChanged)
        Q_PROPERTY(int cursorColumn READ cursorColumn NOTIFY cursorPositionChanged)
        Q_PROPERTY(QString selectedText READ selectedText NOTIFY selectionChanged)
        Q_PROPERTY(bool modified READ isModified NOTIFY modifiedChanged)
        Q_PROPERTY(bool canUndo READ canUndo NOTIFY canUndoChanged)
        Q_PROPERTY(bool canRedo READ canRedo NOTIFY canRedoChanged)
        Q_PROPERTY(bool hasSelection READ hasSelection NOTIFY hasSelectionChanged)

    public:
        enum class Mode {
            PlainText,
            JavaScript,
            Json,
        };
        Q_ENUM(Mode)

        enum class Style {
            Default = 0,
            Comment = 1,
            LineComment = 2,
            DocComment = 3,
            Number = 4,
            Keyword = 5,
            DoubleQuotedString = 6,
            SingleQuotedString = 7,
            StringEol = 12,
            Regex = 14,
            DocLineComment = 15,
            SecondaryKeyword = 16,
            GlobalClass = 19,
            TemplateString = 20,
            EscapeSequence = 27,
            LineNumber = 33,
        };
        Q_ENUM(Style)

        explicit EditorItem(QQuickItem *parent = nullptr);
        ~EditorItem() override;

        QString text() const;
        void setText(const QString &text);

        Mode mode() const;
        void setMode(Mode mode);

        bool isReadOnly() const;
        void setReadOnly(bool readOnly);

        QFont font() const;
        void setFont(const QFont &font);

        bool showLineNumbers() const;
        void setShowLineNumbers(bool showLineNumbers);

        bool highlightCurrentLine() const;
        void setHighlightCurrentLine(bool highlightCurrentLine);

        int tabWidth() const;
        void setTabWidth(int tabWidth);

        bool indentWithSpaces() const;
        void setIndentWithSpaces(bool indentWithSpaces);

        QColor caretColor() const;
        void setCaretColor(const QColor &color);

        QColor selectionBackgroundColor() const;
        void setSelectionBackgroundColor(const QColor &color);

        QColor selectionTextColor() const;
        void setSelectionTextColor(const QColor &color);

        QColor currentLineBackgroundColor() const;
        void setCurrentLineBackgroundColor(const QColor &color);

        QColor errorMarkerColor() const;
        void setErrorMarkerColor(const QColor &color);

        QList<int> errorLines() const;
        // Stores zero-based line indexes and replaces all existing error markers.
        void setErrorLines(const QList<int> &lines);

        Qt::ScrollBarPolicy verticalScrollBarPolicy() const;
        void setVerticalScrollBarPolicy(Qt::ScrollBarPolicy policy);

        Qt::ScrollBarPolicy horizontalScrollBarPolicy() const;
        void setHorizontalScrollBarPolicy(Qt::ScrollBarPolicy policy);

        int verticalScrollPosition() const;
        void setVerticalScrollPosition(int position);

        int verticalScrollMaximum() const;
        int verticalScrollPageSize() const;

        int horizontalScrollPosition() const;
        void setHorizontalScrollPosition(int position);

        int horizontalScrollMaximum() const;
        int horizontalScrollPageSize() const;
        int textAreaLeft() const;

        int cursorPosition() const;
        int cursorLine() const;
        int cursorColumn() const;
        QString selectedText() const;

        bool isModified() const;
        bool canUndo() const;
        bool canRedo() const;
        bool hasSelection() const;

        Q_INVOKABLE void setStyle(Style style, const QColor &foreground, const QColor &background, bool bold = false, bool italic = false, bool underline = false);
        Q_INVOKABLE void setRawStyle(int style, const QColor &foreground, const QColor &background, bool bold = false, bool italic = false, bool underline = false);
        // Uses zero-based line and column indexes.
        Q_INVOKABLE void setCursorPosition(int line, int column = 0);
        Q_INVOKABLE void setSelection(int anchor, int caret);
        Q_INVOKABLE void scrollToLine(int line);
        Q_INVOKABLE void ensureCursorVisible();
        Q_INVOKABLE void undo();
        Q_INVOKABLE void redo();
        Q_INVOKABLE void cut();
        Q_INVOKABLE void copy();
        Q_INVOKABLE void paste();
        Q_INVOKABLE void selectAll();
        Q_INVOKABLE int lineCount() const;
        Q_INVOKABLE int characterCount() const;
        Q_INVOKABLE qint64 sendMessage(quint32 message, qulonglong wParam = 0, qint64 lParam = 0);

        qintptr send(quint32 message, quintptr wParam = 0, qintptr lParam = 0) const;
        qintptr sends(quint32 message, quintptr wParam, const char *text) const;

    Q_SIGNALS:
        void textChanged();
        void modeChanged();
        void readOnlyChanged();
        void fontChanged();
        void showLineNumbersChanged();
        void highlightCurrentLineChanged();
        void tabWidthChanged();
        void indentWithSpacesChanged();
        void caretColorChanged();
        void selectionBackgroundColorChanged();
        void selectionTextColorChanged();
        void currentLineBackgroundColorChanged();
        void errorMarkerColorChanged();
        void errorLinesChanged();
        void verticalScrollBarPolicyChanged();
        void horizontalScrollBarPolicyChanged();
        void verticalScrollPositionChanged();
        void verticalScrollRangeChanged();
        void horizontalScrollPositionChanged();
        void horizontalScrollRangeChanged();
        void cursorPositionChanged();
        void selectionChanged();
        void modifiedChanged();
        void canUndoChanged();
        void canRedoChanged();
        void hasSelectionChanged();

    protected:
        bool event(QEvent *event) override;
        void paint(QPainter *painter) override;
        void itemChange(ItemChange change, const ItemChangeData &value) override;
        void geometryChange(const QRectF &newGeometry, const QRectF &oldGeometry) override;
        void focusInEvent(QFocusEvent *event) override;
        void focusOutEvent(QFocusEvent *event) override;
        void keyPressEvent(QKeyEvent *event) override;
        void mousePressEvent(QMouseEvent *event) override;
        void mouseDoubleClickEvent(QMouseEvent *event) override;
        void mouseMoveEvent(QMouseEvent *event) override;
        void mouseReleaseEvent(QMouseEvent *event) override;
        void wheelEvent(QWheelEvent *event) override;
        void inputMethodEvent(QInputMethodEvent *event) override;
        QVariant inputMethodQuery(Qt::InputMethodQuery query) const override;
        void dragEnterEvent(QDragEnterEvent *event) override;
        void dragMoveEvent(QDragMoveEvent *event) override;
        void dragLeaveEvent(QDragLeaveEvent *event) override;
        void dropEvent(QDropEvent *event) override;

    private:
        friend class EditorItemPrivate;
        QScopedPointer<EditorItemPrivate> d_ptr;
    };

}

#endif // DIFFSCOPE_JAVASCRIPTEDITOR_EDITORITEM_H
