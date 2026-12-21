// SPDX-FileCopyrightText: 1990-2011 Scientific Toolworks, Inc.
// SPDX-FileCopyrightText: 2011 Archaeopteryx Software, Inc. d/b/a Wingware
// SPDX-FileCopyrightText: Team OpenVPI
// SPDX-License-Identifier: LGPL-3.0-or-later AND LicenseRef-Scintilla

#ifndef DIFFSCOPE_JAVASCRIPTEDITOR_SCINTILLABACKEND_P_H
#define DIFFSCOPE_JAVASCRIPTEDITOR_SCINTILLABACKEND_P_H

#include <algorithm>
#include <array>
#include <cassert>
#include <cctype>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <ctime>
#include <compare>
#include <map>
#include <memory>
#include <new>
#include <optional>
#include <set>
#include <stdexcept>
#include <string>
#include <string_view>
#include <vector>

#include <QClipboard>
#include <QElapsedTimer>
#include <QMetaType>
#include <QObject>
#include <QVariant>

#include <ScintillaTypes.h>
#include <ScintillaMessages.h>
#include <ScintillaStructures.h>
#include <Scintilla.h>
#include <Debugging.h>
#include <Geometry.h>
#include <Platform.h>
#include <ILoader.h>
#include <ILexer.h>
#include <CharacterCategoryMap.h>
#include <Position.h>
#include <UniqueString.h>
#include <SplitVector.h>
#include <Partitioning.h>
#include <RunStyles.h>
#include <ContractionState.h>
#include <CellBuffer.h>
#include <CallTip.h>
#include <KeyMap.h>
#include <Indicator.h>
#include <LineMarker.h>
#include <Style.h>
#include <AutoComplete.h>
#include <ViewStyle.h>
#include <CharClassify.h>
#include <Decoration.h>
#include <CaseFolder.h>
#include <Document.h>
#include <Selection.h>
#include <PositionCache.h>
#include <EditModel.h>
#include <MarginView.h>
#include <EditView.h>
#include <Editor.h>
#include <ScintillaBase.h>
#include <CaseConvert.h>

class QDragEnterEvent;
class QDragLeaveEvent;
class QDragMoveEvent;
class QDropEvent;
class QInputMethodEvent;
class QKeyEvent;
class QMimeData;
class QMouseEvent;

namespace JavaScriptEditor {

    class ScintillaQuickHost;

    class ScintillaBackend : public QObject, public Scintilla::Internal::ScintillaBase {
        Q_OBJECT

    public:
        explicit ScintillaBackend(ScintillaQuickHost *host, QObject *parent = nullptr);
        ~ScintillaBackend() override;

        Scintilla::sptr_t send(Scintilla::Message message, Scintilla::uptr_t wParam = 0, Scintilla::sptr_t lParam = 0);
        Scintilla::sptr_t sends(Scintilla::Message message, Scintilla::uptr_t wParam, const char *text);

        void paint();
        void resize();
        void invalidateHorizontalWidths();
        void focusChanged(bool focused);
        bool acceptsShortcutOverride(const QKeyEvent *event) const;
        bool handleKeyPress(QKeyEvent *event);
        void handleMousePress(QMouseEvent *event);
        void handleMouseMove(QMouseEvent *event);
        void handleMouseRelease(QMouseEvent *event);
        void handleInputMethodEvent(QInputMethodEvent *event);
        QVariant inputMethodQuery(Qt::InputMethodQuery query);
        void handleDragEnter(QDragEnterEvent *event);
        void handleDragMove(QDragMoveEvent *event);
        void handleDragLeave();
        void handleDrop(QDropEvent *event);

    Q_SIGNALS:
        void horizontalScrolled(int value);
        void verticalScrolled(int value);
        void horizontalRangeChanged(int maximum, int page, int textAreaLeft);
        void verticalRangeChanged(int maximum, int page);
        void notifyParent(Scintilla::NotificationData notification);
        void notifyChange();

    private:
        void initializePlatform();
        void onIdle();
        void selectionChanged();
        void CopyToModeClipboard(const Scintilla::Internal::SelectionText &selectedText, QClipboard::Mode clipboardMode);
        bool ChangeIdle(bool on);
        void invalidateHorizontalWidths(Sci::Position start, Sci::Position end);
        void scheduleHorizontalWidthUpdate();
        void updateHorizontalWidth();

        void Finalise() override;
        bool DragThreshold(Scintilla::Internal::Point ptStart, Scintilla::Internal::Point ptNow) override;
        bool ValidCodePage(int codePage) const override;
        std::string UTF8FromEncoded(std::string_view encoded) const override;
        std::string EncodedFromUTF8(std::string_view utf8) const override;
        void SetVerticalScrollPos() override;
        void SetHorizontalScrollPos() override;
        bool ModifyScrollBars(Sci::Line nMax, Sci::Line nPage) override;
        void ReconfigureScrollBars() override;
        void Copy() override;
        void CopyToClipboard(const Scintilla::Internal::SelectionText &selectedText) override;
        void Paste() override;
        void ClaimSelection() override;
        void NotifyChange() override;
        void NotifyFocus(bool focus) override;
        void NotifyParent(Scintilla::NotificationData notification) override;
        void NotifyModified(Scintilla::Internal::Document *document, Scintilla::Internal::DocModification modification, void *userData) override;
        void NotifyURIDropped(const char *uri);
        bool FineTickerRunning(TickReason reason) override;
        void FineTickerStart(TickReason reason, int millis, int tolerance) override;
        void CancelTimers();
        void FineTickerCancel(TickReason reason) override;
        bool SetIdle(bool on) override;
        void QueueIdleWork(Scintilla::Internal::WorkItems items, Sci::Position upTo) override;
        void SetMouseCapture(bool on) override;
        bool HaveMouseCapture() override;
        void StartDrag() override;
        std::unique_ptr<Scintilla::Internal::CaseFolder> CaseFolderForEncoding() override;
        std::string CaseMapString(const std::string &text, CaseMapping caseMapping) override;
        void CreateCallTipWindow(Scintilla::Internal::PRectangle rc) override;
        void AddToPopUp(const char *label, int cmd, bool enabled) override;
        Scintilla::sptr_t WndProc(Scintilla::Message message, Scintilla::uptr_t wParam, Scintilla::sptr_t lParam) override;
        Scintilla::sptr_t DefWndProc(Scintilla::Message message, Scintilla::uptr_t wParam, Scintilla::sptr_t lParam) override;

        static Scintilla::sptr_t directFunction(Scintilla::sptr_t ptr, unsigned int message, Scintilla::uptr_t wParam, Scintilla::sptr_t lParam);
        static Scintilla::sptr_t directStatusFunction(Scintilla::sptr_t ptr, unsigned int message, Scintilla::uptr_t wParam, Scintilla::sptr_t lParam, int *status);

        void dragEnter(const Scintilla::Internal::Point &point);
        void dragMove(const Scintilla::Internal::Point &point);
        void dragLeave();
        void drop(const Scintilla::Internal::Point &point, const QMimeData *data, bool move);
        unsigned int eventTime() const;

        void timerEvent(QTimerEvent *event) override;
        void customEvent(QEvent *event) override;

        ScintillaQuickHost *m_host = nullptr;
        QElapsedTimer m_clock;
        int m_vMax = 0;
        int m_hMax = 0;
        int m_vPage = 0;
        int m_hPage = 0;
        int m_textAreaLeft = 0;
        int m_contentWidth = 1;
        std::vector<int> m_lineWidths;
        bool m_horizontalWidthUpdatePending = false;
        bool m_haveMouseCapture = false;
        bool m_dragWasDropped = false;
        int m_rectangularSelectionModifier = SCMOD_ALT;
        Scintilla::ScaleTechnique m_scaleTechnique = Scintilla::ScaleTechnique::Default;
        std::array<int, static_cast<size_t>(TickReason::dwell) + 1> m_timers{};
        std::array<quint64, static_cast<size_t>(TickReason::dwell) + 1> m_timerRequests{};
        bool m_workInQueue = false;
        Scintilla::Position m_preeditPosition = -1;
    };

}

Q_DECLARE_METATYPE(Scintilla::NotificationData)

#endif // DIFFSCOPE_JAVASCRIPTEDITOR_SCINTILLABACKEND_P_H
