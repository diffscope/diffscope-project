// SPDX-FileCopyrightText: Team OpenVPI
// SPDX-License-Identifier: LGPL-3.0-or-later

#ifndef DIFFSCOPE_VISUALEDITOR_ARRANGEMENTPANELINTERFACE_H
#define DIFFSCOPE_VISUALEDITOR_ARRANGEMENTPANELINTERFACE_H

#include <QObject>
#include <qqmlintegration.h>

#include <visualeditor/EditorViewport.h>
#include <visualeditor/visualeditorglobal.h>

class QQuickItem;
class QImage;

namespace sflow {
    class TimeViewModel;
    class TimeLayoutViewModel;
    class TimelineInteractionController;
    class ScrollBehaviorViewModel;
    class LabelSequenceInteractionController;
    class TrackListLayoutViewModel;
    class TrackListInteractionController;
    class ClipPaneInteractionController;
}

namespace Core {
    class ProjectWindowInterface;
}

namespace VisualEditor {

    namespace Internal {
        class ArrangementAddOn;
    }

    class PositionAlignmentManipulator;
    class AutoPageScrollingManipulator;
    class AdditionalTrackLoader;

    class ArrangementPanelInterfacePrivate;

    class VISUAL_EDITOR_EXPORT ArrangementPanelInterface : public QObject {
        Q_OBJECT
        QML_ELEMENT
        QML_UNCREATABLE("")
        Q_DECLARE_PRIVATE(ArrangementPanelInterface)
        Q_PROPERTY(Core::ProjectWindowInterface *windowHandle READ windowHandle CONSTANT)
        Q_PROPERTY(sflow::TimeViewModel *timeViewModel READ timeViewModel CONSTANT)
        Q_PROPERTY(sflow::TimeLayoutViewModel *timeLayoutViewModel READ timeLayoutViewModel CONSTANT)
        Q_PROPERTY(sflow::TrackListLayoutViewModel *trackListLayoutViewModel READ trackListLayoutViewModel CONSTANT)
        Q_PROPERTY(sflow::ScrollBehaviorViewModel *scrollBehaviorViewModel READ scrollBehaviorViewModel CONSTANT)
        Q_PROPERTY(sflow::TimelineInteractionController *timelineInteractionController READ timelineInteractionController CONSTANT)
        Q_PROPERTY(sflow::LabelSequenceInteractionController *labelSequenceInteractionControllerOfTempo READ labelSequenceInteractionControllerOfTempo CONSTANT)
        Q_PROPERTY(sflow::LabelSequenceInteractionController *labelSequenceInteractionControllerOfKeySignature READ labelSequenceInteractionControllerOfKeySignature CONSTANT)
        Q_PROPERTY(sflow::LabelSequenceInteractionController *labelSequenceInteractionControllerOfLabel READ labelSequenceInteractionControllerOfLabel CONSTANT)
        Q_PROPERTY(sflow::TrackListInteractionController *trackListInteractionController READ trackListInteractionController CONSTANT)
        Q_PROPERTY(sflow::ClipPaneInteractionController *clipPaneInteractionController READ clipPaneInteractionController CONSTANT)
        Q_PROPERTY(PositionAlignmentManipulator *positionAlignmentManipulator READ positionAlignmentManipulator CONSTANT)
        Q_PROPERTY(AutoPageScrollingManipulator *autoPageScrollingManipulator READ autoPageScrollingManipulator CONSTANT)
        Q_PROPERTY(QQuickItem *arrangementView READ arrangementView CONSTANT)
        Q_PROPERTY(Tool tool READ tool WRITE setTool NOTIFY toolChanged)
        Q_PROPERTY(bool snapTemporarilyDisabled READ isSnapTemporarilyDisabled WRITE setSnapTemporarilyDisabled NOTIFY snapTemporarilyDisabledChanged)
        Q_PROPERTY(bool mouseTrackingDisabled READ isMouseTrackingDisabled WRITE setMouseTrackingDisabled NOTIFY mouseTrackingDisabledChanged)

    public:
        ~ArrangementPanelInterface() override;

        static ArrangementPanelInterface *of(const Core::ProjectWindowInterface *windowHandle);

        Core::ProjectWindowInterface *windowHandle() const;

        sflow::TimeViewModel *timeViewModel() const;
        sflow::TimeLayoutViewModel *timeLayoutViewModel() const;
        sflow::TrackListLayoutViewModel *trackListLayoutViewModel() const;
        sflow::ScrollBehaviorViewModel *scrollBehaviorViewModel() const;
        sflow::TimelineInteractionController *timelineInteractionController() const;
        sflow::LabelSequenceInteractionController *labelSequenceInteractionControllerOfTempo() const;
        sflow::LabelSequenceInteractionController *labelSequenceInteractionControllerOfKeySignature() const;
        sflow::LabelSequenceInteractionController *labelSequenceInteractionControllerOfLabel() const;
        sflow::TrackListInteractionController *trackListInteractionController() const;
        sflow::ClipPaneInteractionController *clipPaneInteractionController() const;

        PositionAlignmentManipulator *positionAlignmentManipulator() const;
        AutoPageScrollingManipulator *autoPageScrollingManipulator() const;

        QQuickItem *arrangementView() const;

        AdditionalTrackLoader *additionalTrackLoader() const;

        bool isShownInWorkspace() const;
        bool isActiveInWorkspace() const;
        QImage grabScreenshot() const;

        ArrangementViewport viewport() const;
        void setViewport(const ArrangementViewportOptions &options);
        bool revealTimeRange(int startTick, int length = 0);
        bool fitTimeRange(int startTick, int length);
        bool scrollToTrack(dspx::Track *track);
        bool scrollToPlayhead();
        void resetZoom();

        double trackListWidth() const;
        void setTrackListWidth(double width);
        void resetTrackListWidth();

        enum Tool {
            PointerTool,
            PencilTool,
            ScissorTool,
            SelectTool,
            HandTool,
        };
        Q_ENUM(Tool)
        Tool tool() const;
        void setTool(Tool tool);

        bool isSnapTemporarilyDisabled() const;
        void setSnapTemporarilyDisabled(bool disabled);

        bool isMouseTrackingDisabled() const;
        void setMouseTrackingDisabled(bool disabled);

    Q_SIGNALS:
        void toolChanged();
        void snapTemporarilyDisabledChanged();
        void mouseTrackingDisabledChanged();

    private:
        friend class Internal::ArrangementAddOn;
        QScopedPointer<ArrangementPanelInterfacePrivate> d_ptr;
        explicit ArrangementPanelInterface(Internal::ArrangementAddOn *addOn, Core::ProjectWindowInterface *windowHandle);
    };

}

#endif //DIFFSCOPE_VISUALEDITOR_ARRANGEMENTPANELINTERFACE_H
