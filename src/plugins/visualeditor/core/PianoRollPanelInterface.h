// SPDX-FileCopyrightText: Team OpenVPI
// SPDX-License-Identifier: LGPL-3.0-or-later

#ifndef DIFFSCOPE_VISUALEDITOR_PIANOROLLPANELINTERFACE_H
#define DIFFSCOPE_VISUALEDITOR_PIANOROLLPANELINTERFACE_H

#include <QObject>
#include <QAbstractItemModel>
#include <qqmlintegration.h>

#include <visualeditor/EditorViewport.h>
#include <visualeditor/visualeditorglobal.h>

class QQuickItem;
class QAbstractItemModel;
class QImage;

namespace sflow {
    class TimeViewModel;
    class TimeLayoutViewModel;
    class ScrollBehaviorViewModel;
    class TimelineInteractionController;
    class LabelSequenceInteractionController;
    class NoteEditLayerInteractionController;
    class PhonemeSequenceInteractionController;
    class RangeIndicatorInteractionController;
    class ClavierViewModel;
    class ClavierInteractionController;
}

namespace dspx {
    class SingingClip;
    class Track;
}

namespace Core {
    class ProjectWindowInterface;
}

namespace VisualEditor {

    namespace Internal {
        class PianoRollAddOn;
    }

    class PositionAlignmentManipulator;
    class AutoPageScrollingManipulator;
    class AdditionalTrackLoader;

    class PianoRollPanelInterfacePrivate;

    class VISUAL_EDITOR_EXPORT PianoRollPanelInterface : public QObject {
        Q_OBJECT
        QML_ELEMENT
        QML_UNCREATABLE("")
        Q_DECLARE_PRIVATE(PianoRollPanelInterface)
        Q_PROPERTY(Core::ProjectWindowInterface *windowHandle READ windowHandle CONSTANT)
        Q_PROPERTY(sflow::TimeViewModel *timeViewModel READ timeViewModel CONSTANT)
        Q_PROPERTY(sflow::TimeLayoutViewModel *timeLayoutViewModel READ timeLayoutViewModel CONSTANT)
        Q_PROPERTY(sflow::ScrollBehaviorViewModel *scrollBehaviorViewModel READ scrollBehaviorViewModel CONSTANT)
        Q_PROPERTY(sflow::TimelineInteractionController *timelineInteractionController READ timelineInteractionController CONSTANT)
        Q_PROPERTY(sflow::LabelSequenceInteractionController *labelSequenceInteractionControllerOfTempo READ labelSequenceInteractionControllerOfTempo CONSTANT)
        Q_PROPERTY(sflow::LabelSequenceInteractionController *labelSequenceInteractionControllerOfKeySignature READ labelSequenceInteractionControllerOfKeySignature CONSTANT)
        Q_PROPERTY(sflow::LabelSequenceInteractionController *labelSequenceInteractionControllerOfLabel READ labelSequenceInteractionControllerOfLabel CONSTANT)
        Q_PROPERTY(sflow::NoteEditLayerInteractionController *noteEditLayerInteractionController READ noteEditLayerInteractionController CONSTANT)
        Q_PROPERTY(sflow::PhonemeSequenceInteractionController *phonemeSequenceInteractionController READ phonemeSequenceInteractionController CONSTANT)
        Q_PROPERTY(sflow::RangeIndicatorInteractionController *clipRangeIndicatorInteractionController READ clipRangeIndicatorInteractionController CONSTANT)
        Q_PROPERTY(sflow::ClavierViewModel *clavierViewModel READ clavierViewModel CONSTANT)
        Q_PROPERTY(sflow::ClavierInteractionController *clavierInteractionController READ clavierInteractionController CONSTANT)
        Q_PROPERTY(PositionAlignmentManipulator *positionAlignmentManipulator READ positionAlignmentManipulator CONSTANT)
        Q_PROPERTY(AutoPageScrollingManipulator *autoPageScrollingManipulator READ autoPageScrollingManipulator CONSTANT)
        Q_PROPERTY(QQuickItem *pianoRollView READ pianoRollView CONSTANT)
        Q_PROPERTY(QAbstractItemModel *trackOverlaySelectorModel READ trackOverlaySelectorModel CONSTANT)
        Q_PROPERTY(QAbstractItemModel *editingClipSelectorModel READ editingClipSelectorModel CONSTANT)
        Q_PROPERTY(Tool tool READ tool WRITE setTool NOTIFY toolChanged)
        Q_PROPERTY(bool pitchToolActive READ isPitchToolActive NOTIFY toolChanged)
        Q_PROPERTY(bool snapTemporarilyDisabled READ isSnapTemporarilyDisabled WRITE setSnapTemporarilyDisabled NOTIFY snapTemporarilyDisabledChanged)
        Q_PROPERTY(bool mouseTrackingDisabled READ isMouseTrackingDisabled WRITE setMouseTrackingDisabled NOTIFY mouseTrackingDisabledChanged)
        Q_PROPERTY(bool scaleHighlightEnabled READ isScaleHighlightEnabled WRITE setScaleHighlightEnabled NOTIFY scaleHighlightEnabledChanged)
        Q_PROPERTY(dspx::SingingClip *editingClip READ editingClip WRITE setEditingClip NOTIFY editingClipChanged)
        Q_PROPERTY(int implicitNoteLength READ implicitNoteLength WRITE setImplicitNoteLength NOTIFY implicitNoteLengthChanged)
    public:
        ~PianoRollPanelInterface() override;

        static PianoRollPanelInterface *of(const Core::ProjectWindowInterface *windowHandle);

        Core::ProjectWindowInterface *windowHandle() const;

        sflow::TimeViewModel *timeViewModel() const;
        sflow::TimeLayoutViewModel *timeLayoutViewModel() const;
        sflow::ScrollBehaviorViewModel *scrollBehaviorViewModel() const;
        sflow::TimelineInteractionController *timelineInteractionController() const;
        sflow::LabelSequenceInteractionController *labelSequenceInteractionControllerOfTempo() const;
        sflow::LabelSequenceInteractionController *labelSequenceInteractionControllerOfKeySignature() const;
        sflow::LabelSequenceInteractionController *labelSequenceInteractionControllerOfLabel() const;
        sflow::NoteEditLayerInteractionController *noteEditLayerInteractionController() const;
        sflow::PhonemeSequenceInteractionController *phonemeSequenceInteractionController() const;
        sflow::RangeIndicatorInteractionController *clipRangeIndicatorInteractionController() const;
        sflow::ClavierViewModel *clavierViewModel() const;
        sflow::ClavierInteractionController *clavierInteractionController() const;

        PositionAlignmentManipulator *positionAlignmentManipulator() const;
        AutoPageScrollingManipulator *autoPageScrollingManipulator() const;

        QQuickItem *pianoRollView() const;
        QAbstractItemModel *trackOverlaySelectorModel() const;
        QAbstractItemModel *editingClipSelectorModel() const;

        AdditionalTrackLoader *additionalTrackLoader() const;
        AdditionalTrackLoader *bottomAdditionalTrackLoader() const;

        bool isShownInWorkspace() const;
        bool isActiveInWorkspace() const;
        QImage grabScreenshot() const;

        bool isTrackSelectorVisible() const;
        void setTrackSelectorVisible(bool visible);
        double trackSelectorWidth() const;
        void setTrackSelectorWidth(double width);
        void resetTrackSelectorWidth();

        dspx::SingingClip *editTrack(dspx::Track *track);
        dspx::SingingClip *editAdjacentClip(bool next);
        dspx::SingingClip *editAdjacentTrack(bool next);

        bool isTrackOverlayVisible(dspx::Track *track) const;
        void setTrackOverlayVisible(dspx::Track *track, bool visible);
        QList<dspx::Track *> getVisibleOverlayTracks() const;

        PianoRollViewport viewport() const;
        void setViewport(const PianoRollViewportOptions &options);
        bool revealRange(const PianoRollRevealTarget &target);
        bool fitRange(const PianoRollFitTarget &target);
        bool scrollToPlayhead();

        enum ZoomAxis {
            HorizontalZoom,
            VerticalZoom,
            BothZoomAxes,
        };
        Q_ENUM(ZoomAxis)
        void resetZoom(ZoomAxis axis = BothZoomAxes);

        enum Tool {
            PointerTool,
            PencilTool,
            ScissorTool,
            SelectTool,
            HandTool,
            PitchPencilTool,
            PitchLineTool,
            PitchBrushTool,
            PitchTransformTool,
            PitchEraserTool,
            PitchRangeSelectTool,
            PitchPointerTool,
            PitchPenTool,
            PitchConvertTool,
            PitchAnchorSelectTool,
        };
        Q_ENUM(Tool)
        Tool tool() const;
        void setTool(Tool tool);
        bool isPitchToolActive() const;

        bool isSnapTemporarilyDisabled() const;
        void setSnapTemporarilyDisabled(bool disabled);

        bool isMouseTrackingDisabled() const;
        void setMouseTrackingDisabled(bool disabled);

        bool isScaleHighlightEnabled() const;
        void setScaleHighlightEnabled(bool enabled);

        dspx::SingingClip *editingClip() const;
        void setEditingClip(dspx::SingingClip *clip);

        int implicitNoteLength() const;
        void setImplicitNoteLength(int length);

    Q_SIGNALS:
        void toolChanged();
        void snapTemporarilyDisabledChanged();
        void mouseTrackingDisabledChanged();
        void scaleHighlightEnabledChanged();
        void editingClipChanged();
        void implicitNoteLengthChanged();

    private:
        friend class Internal::PianoRollAddOn;
        explicit PianoRollPanelInterface(Internal::PianoRollAddOn *addOn, Core::ProjectWindowInterface *windowHandle);
        QScopedPointer<PianoRollPanelInterfacePrivate> d_ptr;
    };

}

#endif //DIFFSCOPE_VISUALEDITOR_PIANOROLLPANELINTERFACE_H
