// SPDX-FileCopyrightText: Team OpenVPI
// SPDX-License-Identifier: LGPL-3.0-or-later

#ifndef DIFFSCOPE_JAVASCRIPTEDITOR_SCINTILLAQUICKHOST_P_H
#define DIFFSCOPE_JAVASCRIPTEDITOR_SCINTILLAQUICKHOST_P_H

#include <QRectF>
#include <QSizeF>
#include <Qt>

class QObject;
class QPaintDevice;
class QPainter;

namespace JavaScriptEditor {

    class ScintillaQuickHost {
    public:
        virtual ~ScintillaQuickHost() = default;

        virtual QSizeF viewportSize() const = 0;
        virtual QPaintDevice *paintDevice() const = 0;
        virtual QPainter *activePainter() const = 0;
        virtual void repaint(const QRectF &rect) = 0;
        virtual void setEditorCursor(Qt::CursorShape shape) = 0;
        virtual void focusEditor() = 0;
        virtual QObject *dragSource() = 0;
    };

    void registerScintillaHost(ScintillaQuickHost *host);
    void unregisterScintillaHost(ScintillaQuickHost *host);

}

#endif // DIFFSCOPE_JAVASCRIPTEDITOR_SCINTILLAQUICKHOST_P_H
