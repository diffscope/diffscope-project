// SPDX-FileCopyrightText: Team OpenVPI
// SPDX-License-Identifier: LGPL-3.0-or-later

#include "PianoRollPanelInterface.h"
#include "PianoRollPanelInterface_p.h"

#include <algorithm>
#include <cmath>
#include <limits>

#include <QEventLoop>
#include <QImage>
#include <QLoggingCategory>
#include <QQmlComponent>
#include <QQuickItem>
#include <QQuickItemGrabResult>
#include <QSortFilterProxyModel>
#include <QVariant>

#include <SVSCraftQuick/DockingContext.h>
#include <SVSCraftQuick/DockingPanel.h>
#include <CoreApi/runtimeinterface.h>

#include <ScopicFlowCore/ClavierInteractionController.h>
#include <ScopicFlowCore/ClavierViewModel.h>
#include <ScopicFlowCore/LabelSequenceInteractionController.h>
#include <ScopicFlowCore/NoteEditLayerInteractionController.h>
#include <ScopicFlowCore/ParameterEditorInteractionController.h>
#include <ScopicFlowCore/PhonemeSequenceInteractionController.h>
#include <ScopicFlowCore/RangeIndicatorInteractionController.h>
#include <ScopicFlowCore/ScrollBehaviorViewModel.h>
#include <ScopicFlowCore/TimeLayoutViewModel.h>
#include <ScopicFlowCore/TimeManipulator.h>
#include <ScopicFlowCore/TimeViewModel.h>
#include <ScopicFlowCore/TimelineInteractionController.h>

#include <dspxmodelORM/Clip.h>
#include <dspxmodelORM/ClipSequence.h>
#include <dspxmodelORM/Model.h>
#include <dspxmodelORM/Note.h>
#include <dspxmodelORM/NoteSequence.h>
#include <dspxmodelORM/SingingClip.h>
#include <dspxmodelORM/Track.h>
#include <dspxmodelORM/TrackList.h>
#include <dspxmodelSelectionModel/ClipSelectionModel.h>
#include <dspxmodelSelectionModel/NoteSelectionModel.h>
#include <dspxmodelSelectionModel/SelectionModel.h>

#include <coreplugin/CoreInterface.h>
#include <dspxproject/Document.h>
#include <dspxproject/ProjectDocumentContext.h>
#include <dspxproject/ProjectTimeline.h>
#include <coreplugin/ProjectWindowInterface.h>
#include <dspxproject/KeySignatureAtSpecifiedPositionHelper.h>

#include <transactional/TransactionController.h>
#include <visualeditor/AutoPageScrollingManipulator.h>
#include <visualeditor/AdditionalTrackLoader.h>
#include <visualeditor/EditorViewport.h>
#include <visualeditor/DynamicMixingEditorContext.h>
#include <visualeditor/ParameterEditorContext.h>
#include <visualeditor/PositionAlignmentManipulator.h>
#include <visualeditor/ProjectViewModelContext.h>
#include <visualeditor/internal/EditorPreference.h>
#include <visualeditor/internal/PianoRollAddOn.h>
#include <visualeditor/internal/SingingClipListModel.h>
#include <visualeditor/internal/TrackOverlaySelectorModel.h>

namespace VisualEditor {

    Q_STATIC_LOGGING_CATEGORY(lcPianoRollPanelInterface, "diffscope.visualeditor.pianorollpanelinterface")

    namespace {

        constexpr auto PianoRollPanelKey = "org.diffscope.visualeditor.panel.pianoRoll";
        constexpr double DefaultPianoRollPixelDensity = 0.2;
        constexpr double DefaultClavierPixelDensity = 24.0;
        constexpr double DefaultTrackSelectorWidth = 200.0;

        QQuickItem *centerEditArea(QQuickItem *view) {
            return view ? view->property("centerEditArea").value<QQuickItem *>() : nullptr;
        }

        void expandTimeline(Core::ProjectWindowInterface *window, double end) {
            if (!window || !std::isfinite(end) || end <= 0)
                return;
            auto *timeline = window->projectTimeline();
            const double boundedEnd = std::min(end, double(std::numeric_limits<int>::max()));
            const int newEnd = static_cast<int>(std::ceil(boundedEnd));
            if (newEnd > timeline->rangeHint())
                timeline->setRangeHint(newEnd);
        }

        QImage grabQuickItem(QQuickItem *item) {
            if (!item || !item->window() || !item->isVisible() || item->width() <= 0 || item->height() <= 0)
                return {};
            const auto result = item->grabToImage();
            if (!result)
                return {};
            if (result->image().isNull()) {
                QEventLoop loop;
                QObject::connect(result.data(), &QQuickItemGrabResult::ready, &loop, &QEventLoop::quit);
                loop.exec(QEventLoop::ExcludeUserInputEvents);
            }
            return result->image();
        }

        double clampedClavierStart(double start, double visibleKeys) {
            return std::clamp(start, std::min(visibleKeys, 128.0), 128.0);
        }

    }

    void PianoRollPanelInterfacePrivate::bindTimeViewModel() const {
        auto projectTimeline = windowHandle->projectTimeline();
        timeViewModel->setTimeline(projectTimeline->musicTimeline());
        timeViewModel->setEnd(projectTimeline->rangeHint());
        QObject::connect(projectTimeline, &DspxProject::ProjectTimeline::rangeHintChanged, timeViewModel, [=, this] {
            timeViewModel->setEnd(projectTimeline->rangeHint());
        });
        QObject::connect(timeViewModel, &sflow::TimeViewModel::endChanged, projectTimeline, [=, this] {
            projectTimeline->setRangeHint(static_cast<int>(std::ceil(timeViewModel->end())));
        });
    }

    void PianoRollPanelInterfacePrivate::bindTimeLayoutViewModel() const {
    }

    void PianoRollPanelInterfacePrivate::bindTimelineInteractionController() const {
    }

    static Qt::KeyboardModifier getModifier(Internal::EditorPreference::ScrollModifier modifier) {
        switch (modifier) {
            case Internal::EditorPreference::SM_Control:
                return Qt::ControlModifier;
            case Internal::EditorPreference::SM_Alt:
                return Qt::AltModifier;
            case Internal::EditorPreference::SM_Shift:
                return Qt::ShiftModifier;
        }
        Q_UNREACHABLE();
    }

    static sflow::ScrollBehaviorViewModel::ScrollTypes getScrollTypes(PianoRollPanelInterface::Tool tool) {
        if (tool == PianoRollPanelInterface::HandTool) {
            return sflow::ScrollBehaviorViewModel::Wheel | sflow::ScrollBehaviorViewModel::Pinch | sflow::ScrollBehaviorViewModel::MiddleButton | sflow::ScrollBehaviorViewModel::LeftButton;
        }
        return sflow::ScrollBehaviorViewModel::Wheel | sflow::ScrollBehaviorViewModel::Pinch | sflow::ScrollBehaviorViewModel::MiddleButton;
    }

    static bool isPitchTool(PianoRollPanelInterface::Tool tool) {
        return tool >= PianoRollPanelInterface::PitchPencilTool &&
               tool <= PianoRollPanelInterface::PitchAnchorSelectTool;
    }

    void PianoRollPanelInterfacePrivate::bindScrollBehaviorViewModel() const {
        Q_Q(const PianoRollPanelInterface);
        scrollBehaviorViewModel->setAlternateAxisModifier(getModifier(Internal::EditorPreference::alternateAxisModifier()));
        scrollBehaviorViewModel->setZoomModifier(getModifier(Internal::EditorPreference::zoomModifier()));
        scrollBehaviorViewModel->setPageModifier(getModifier(Internal::EditorPreference::pageModifier()));
        scrollBehaviorViewModel->setUsePageModifierAsAlternateAxisZoom(Internal::EditorPreference::usePageModifierAsAlternateAxisZoom());
        scrollBehaviorViewModel->setAutoScroll(Internal::EditorPreference::middleButtonAutoScroll());

        QObject::connect(Internal::EditorPreference::instance(), &Internal::EditorPreference::alternateAxisModifierChanged, scrollBehaviorViewModel, [=, this] {
            scrollBehaviorViewModel->setAlternateAxisModifier(getModifier(Internal::EditorPreference::alternateAxisModifier()));
        });
        QObject::connect(Internal::EditorPreference::instance(), &Internal::EditorPreference::zoomModifierChanged, scrollBehaviorViewModel, [=, this] {
            scrollBehaviorViewModel->setZoomModifier(getModifier(Internal::EditorPreference::zoomModifier()));
        });
        QObject::connect(Internal::EditorPreference::instance(), &Internal::EditorPreference::pageModifierChanged, scrollBehaviorViewModel, [=, this] {
            scrollBehaviorViewModel->setPageModifier(getModifier(Internal::EditorPreference::pageModifier()));
        });
        QObject::connect(Internal::EditorPreference::instance(), &Internal::EditorPreference::usePageModifierAsAlternateAxisZoomChanged, scrollBehaviorViewModel, [=, this] {
            scrollBehaviorViewModel->setUsePageModifierAsAlternateAxisZoom(Internal::EditorPreference::usePageModifierAsAlternateAxisZoom());
        });
        QObject::connect(Internal::EditorPreference::instance(), &Internal::EditorPreference::middleButtonAutoScrollChanged, scrollBehaviorViewModel, [=, this] {
            scrollBehaviorViewModel->setAutoScroll(Internal::EditorPreference::middleButtonAutoScroll());
        });

        scrollBehaviorViewModel->setScrollTypes(getScrollTypes(tool));
        QObject::connect(q, &PianoRollPanelInterface::toolChanged, scrollBehaviorViewModel, [=, this] {
            scrollBehaviorViewModel->setScrollTypes(getScrollTypes(tool));
        });
    }

    void PianoRollPanelInterfacePrivate::bindPositionAlignmentManipulator() const {
        positionAlignmentManipulator->setAutoDurationPositionAlignment(Internal::EditorPreference::autoDurationPositionAlignment());
        QObject::connect(Internal::EditorPreference::instance(), &Internal::EditorPreference::autoDurationPositionAlignmentChanged, positionAlignmentManipulator, [=, this] {
            positionAlignmentManipulator->setAutoDurationPositionAlignment(Internal::EditorPreference::autoDurationPositionAlignment());
        });
    }

    void PianoRollPanelInterfacePrivate::bindControllersInteraction() const {
        Q_Q(const PianoRollPanelInterface);
        QObject::connect(q, &PianoRollPanelInterface::toolChanged, q, [=, this] {
            auto *pitchController = ProjectViewModelContext::of(windowHandle)
                ->parameterEditorContext()->pitchBinding()->interactionController();
            pitchController->setPrimaryItemInteraction(sflow::ParameterEditorInteractionController::None);
            pitchController->setSecondaryItemInteraction(sflow::ParameterEditorInteractionController::None);
            pitchController->setPrimarySceneInteraction(sflow::ParameterEditorInteractionController::None);
            pitchController->setSecondarySceneInteraction(sflow::ParameterEditorInteractionController::None);
            pitchController->setPrimarySelectInteraction(sflow::ParameterEditorInteractionController::None);
            pitchController->setSecondarySelectInteraction(sflow::ParameterEditorInteractionController::None);

            if (isPitchTool(tool)) {
                noteEditLayerInteractionController->setPrimaryItemInteraction(sflow::NoteEditLayerInteractionController::None);
                noteEditLayerInteractionController->setSecondaryItemInteraction(sflow::NoteEditLayerInteractionController::None);
                noteEditLayerInteractionController->setPrimarySceneInteraction(sflow::NoteEditLayerInteractionController::None);
                noteEditLayerInteractionController->setSecondarySceneInteraction(sflow::NoteEditLayerInteractionController::None);

                const auto interaction = [this] {
                    switch (tool) {
                        case PianoRollPanelInterface::PitchPencilTool:
                            return sflow::ParameterEditorInteractionController::Pencil;
                        case PianoRollPanelInterface::PitchLineTool:
                            return sflow::ParameterEditorInteractionController::Line;
                        case PianoRollPanelInterface::PitchBrushTool:
                            return sflow::ParameterEditorInteractionController::Brush;
                        case PianoRollPanelInterface::PitchTransformTool:
                            return sflow::ParameterEditorInteractionController::Transform;
                        case PianoRollPanelInterface::PitchEraserTool:
                            return sflow::ParameterEditorInteractionController::Eraser;
                        case PianoRollPanelInterface::PitchRangeSelectTool:
                            return sflow::ParameterEditorInteractionController::FreeRangeSelect;
                        case PianoRollPanelInterface::PitchPointerTool:
                            return sflow::ParameterEditorInteractionController::Pointer;
                        case PianoRollPanelInterface::PitchPenTool:
                            return sflow::ParameterEditorInteractionController::Pen;
                        case PianoRollPanelInterface::PitchConvertTool:
                            return sflow::ParameterEditorInteractionController::ConvertAnchor;
                        case PianoRollPanelInterface::PitchAnchorSelectTool:
                            return sflow::ParameterEditorInteractionController::AnchorRubberBandSelect;
                        default:
                            return sflow::ParameterEditorInteractionController::None;
                    }
                }();
                const auto alternateInteraction = [interaction] {
                    switch (interaction) {
                        case sflow::ParameterEditorInteractionController::Pencil:
                            return sflow::ParameterEditorInteractionController::Eraser;
                        case sflow::ParameterEditorInteractionController::Line:
                        case sflow::ParameterEditorInteractionController::Brush:
                            return sflow::ParameterEditorInteractionController::Eraser;
                        case sflow::ParameterEditorInteractionController::Eraser:
                            return sflow::ParameterEditorInteractionController::Pencil;
                        case sflow::ParameterEditorInteractionController::FreeRangeSelect:
                            return sflow::ParameterEditorInteractionController::Transform;
                        case sflow::ParameterEditorInteractionController::Transform:
                            return sflow::ParameterEditorInteractionController::AlternativeTransform;
                        case sflow::ParameterEditorInteractionController::Pointer:
                        case sflow::ParameterEditorInteractionController::Pen:
                            return sflow::ParameterEditorInteractionController::ConvertAnchor;
                        case sflow::ParameterEditorInteractionController::AnchorRubberBandSelect:
                            return sflow::ParameterEditorInteractionController::AnchorTimeRangeSelect;
                        default:
                            return interaction;
                    }
                }();
                switch (interaction) {
                    case sflow::ParameterEditorInteractionController::Pencil:
                    case sflow::ParameterEditorInteractionController::Line:
                    case sflow::ParameterEditorInteractionController::Brush:
                    case sflow::ParameterEditorInteractionController::Transform:
                    case sflow::ParameterEditorInteractionController::Eraser:
                    case sflow::ParameterEditorInteractionController::FreeRangeSelect:
                        ProjectViewModelContext::of(windowHandle)->parameterEditorContext()
                            ->pitchBinding()->focusFreeLayer();
                        pitchController->setPrimaryItemInteraction(interaction);
                        pitchController->setPrimarySceneInteraction(interaction);
                        pitchController->setPrimarySelectInteraction(sflow::ParameterEditorInteractionController::FreeRangeSelect);
                        pitchController->setSecondaryItemInteraction(alternateInteraction);
                        pitchController->setSecondarySceneInteraction(alternateInteraction);
                        pitchController->setSecondarySelectInteraction(
                            interaction == sflow::ParameterEditorInteractionController::Transform
                                ? sflow::ParameterEditorInteractionController::FreeRangeSelect
                                : sflow::ParameterEditorInteractionController::Transform);
                        break;
                    case sflow::ParameterEditorInteractionController::Pointer:
                    case sflow::ParameterEditorInteractionController::Pen:
                    case sflow::ParameterEditorInteractionController::AnchorRubberBandSelect:
                        ProjectViewModelContext::of(windowHandle)->parameterEditorContext()
                            ->pitchBinding()->focusAnchorLayer();
                        pitchController->setPrimaryItemInteraction(interaction);
                        pitchController->setPrimarySceneInteraction(interaction);
                        pitchController->setPrimarySelectInteraction(sflow::ParameterEditorInteractionController::AnchorRubberBandSelect);
                        pitchController->setSecondaryItemInteraction(alternateInteraction);
                        pitchController->setSecondarySceneInteraction(alternateInteraction);
                        pitchController->setSecondarySelectInteraction(sflow::ParameterEditorInteractionController::AnchorTimeRangeSelect);
                        break;
                    case sflow::ParameterEditorInteractionController::ConvertAnchor:
                        ProjectViewModelContext::of(windowHandle)->parameterEditorContext()
                            ->pitchBinding()->focusAnchorLayer();
                        pitchController->setPrimaryItemInteraction(interaction);
                        pitchController->setPrimarySelectInteraction(sflow::ParameterEditorInteractionController::AnchorRubberBandSelect);
                        pitchController->setSecondaryItemInteraction(alternateInteraction);
                        pitchController->setSecondarySelectInteraction(sflow::ParameterEditorInteractionController::AnchorTimeRangeSelect);
                        break;
                    default:
                        break;
                }
                return;
            }
            auto *selectionModel = windowHandle->projectDocumentContext()->document()->selectionModel();
            if (editingClip &&
                (selectionModel->selectionType() != dspx::SelectionModel::ST_Note ||
                 selectionModel->noteSelectionModel()->noteSequenceWithSelectedItems() != editingClip->notes())) {
                selectionModel->select(
                    nullptr, dspx::SelectionModel::ClearPreviousSelection,
                    dspx::SelectionModel::ST_Note, editingClip->notes());
            } else {
                selectionModel->clearFreeParameterContext();
            }
            switch (tool) {
                case PianoRollPanelInterface::PointerTool: {
                    labelSequenceInteractionControllerOfLabel->setPrimaryItemInteraction(sflow::LabelSequenceInteractionController::Move);
                    labelSequenceInteractionControllerOfLabel->setSecondaryItemInteraction(sflow::LabelSequenceInteractionController::CopyAndMove);
                    labelSequenceInteractionControllerOfLabel->setPrimarySceneInteraction(sflow::LabelSequenceInteractionController::RubberBandSelect);
                    labelSequenceInteractionControllerOfLabel->setSecondarySceneInteraction(sflow::LabelSequenceInteractionController::RubberBandSelect);

                    labelSequenceInteractionControllerOfTempo->setPrimaryItemInteraction(sflow::LabelSequenceInteractionController::Move);
                    labelSequenceInteractionControllerOfTempo->setSecondaryItemInteraction(sflow::LabelSequenceInteractionController::Move);
                    labelSequenceInteractionControllerOfTempo->setPrimarySceneInteraction(sflow::LabelSequenceInteractionController::RubberBandSelect);
                    labelSequenceInteractionControllerOfTempo->setSecondarySceneInteraction(sflow::LabelSequenceInteractionController::RubberBandSelect);

                    labelSequenceInteractionControllerOfKeySignature->setPrimaryItemInteraction(sflow::LabelSequenceInteractionController::Move);
                    labelSequenceInteractionControllerOfKeySignature->setSecondaryItemInteraction(sflow::LabelSequenceInteractionController::Move);
                    labelSequenceInteractionControllerOfKeySignature->setPrimarySceneInteraction(sflow::LabelSequenceInteractionController::RubberBandSelect);
                    labelSequenceInteractionControllerOfKeySignature->setSecondarySceneInteraction(sflow::LabelSequenceInteractionController::RubberBandSelect);

                    noteEditLayerInteractionController->setPrimaryItemInteraction(sflow::NoteEditLayerInteractionController::Move);
                    noteEditLayerInteractionController->setSecondaryItemInteraction(sflow::NoteEditLayerInteractionController::CopyAndMove);
                    noteEditLayerInteractionController->setPrimarySceneInteraction(sflow::NoteEditLayerInteractionController::RubberBandSelect);
                    noteEditLayerInteractionController->setSecondarySceneInteraction(sflow::NoteEditLayerInteractionController::TimeRangeSelect);
                    break;
                }
                case PianoRollPanelInterface::PencilTool: {
                    labelSequenceInteractionControllerOfLabel->setPrimaryItemInteraction(sflow::LabelSequenceInteractionController::Move);
                    labelSequenceInteractionControllerOfLabel->setSecondaryItemInteraction(sflow::LabelSequenceInteractionController::CopyAndMove);
                    labelSequenceInteractionControllerOfLabel->setPrimarySceneInteraction(sflow::LabelSequenceInteractionController::RubberBandSelect);
                    labelSequenceInteractionControllerOfLabel->setSecondarySceneInteraction(sflow::LabelSequenceInteractionController::RubberBandSelect);

                    labelSequenceInteractionControllerOfTempo->setPrimaryItemInteraction(sflow::LabelSequenceInteractionController::Move);
                    labelSequenceInteractionControllerOfTempo->setSecondaryItemInteraction(sflow::LabelSequenceInteractionController::Move);
                    labelSequenceInteractionControllerOfTempo->setPrimarySceneInteraction(sflow::LabelSequenceInteractionController::RubberBandSelect);
                    labelSequenceInteractionControllerOfTempo->setSecondarySceneInteraction(sflow::LabelSequenceInteractionController::RubberBandSelect);

                    labelSequenceInteractionControllerOfKeySignature->setPrimaryItemInteraction(sflow::LabelSequenceInteractionController::Move);
                    labelSequenceInteractionControllerOfKeySignature->setSecondaryItemInteraction(sflow::LabelSequenceInteractionController::Move);
                    labelSequenceInteractionControllerOfKeySignature->setPrimarySceneInteraction(sflow::LabelSequenceInteractionController::RubberBandSelect);
                    labelSequenceInteractionControllerOfKeySignature->setSecondarySceneInteraction(sflow::LabelSequenceInteractionController::RubberBandSelect);

                    noteEditLayerInteractionController->setPrimaryItemInteraction(sflow::NoteEditLayerInteractionController::Move);
                    noteEditLayerInteractionController->setSecondaryItemInteraction(sflow::NoteEditLayerInteractionController::Draw);
                    noteEditLayerInteractionController->setPrimarySceneInteraction(sflow::NoteEditLayerInteractionController::Draw);
                    noteEditLayerInteractionController->setSecondarySceneInteraction(sflow::NoteEditLayerInteractionController::Draw);
                    break;
                }
                case PianoRollPanelInterface::ScissorTool: {
                    labelSequenceInteractionControllerOfLabel->setPrimaryItemInteraction(sflow::LabelSequenceInteractionController::Move);
                    labelSequenceInteractionControllerOfLabel->setSecondaryItemInteraction(sflow::LabelSequenceInteractionController::CopyAndMove);
                    labelSequenceInteractionControllerOfLabel->setPrimarySceneInteraction(sflow::LabelSequenceInteractionController::RubberBandSelect);
                    labelSequenceInteractionControllerOfLabel->setSecondarySceneInteraction(sflow::LabelSequenceInteractionController::RubberBandSelect);

                    labelSequenceInteractionControllerOfTempo->setPrimaryItemInteraction(sflow::LabelSequenceInteractionController::Move);
                    labelSequenceInteractionControllerOfTempo->setSecondaryItemInteraction(sflow::LabelSequenceInteractionController::Move);
                    labelSequenceInteractionControllerOfTempo->setPrimarySceneInteraction(sflow::LabelSequenceInteractionController::RubberBandSelect);
                    labelSequenceInteractionControllerOfTempo->setSecondarySceneInteraction(sflow::LabelSequenceInteractionController::RubberBandSelect);

                    labelSequenceInteractionControllerOfKeySignature->setPrimaryItemInteraction(sflow::LabelSequenceInteractionController::Move);
                    labelSequenceInteractionControllerOfKeySignature->setSecondaryItemInteraction(sflow::LabelSequenceInteractionController::Move);
                    labelSequenceInteractionControllerOfKeySignature->setPrimarySceneInteraction(sflow::LabelSequenceInteractionController::RubberBandSelect);
                    labelSequenceInteractionControllerOfKeySignature->setSecondarySceneInteraction(sflow::LabelSequenceInteractionController::RubberBandSelect);

                    noteEditLayerInteractionController->setPrimaryItemInteraction(sflow::NoteEditLayerInteractionController::Split);
                    noteEditLayerInteractionController->setSecondaryItemInteraction(sflow::NoteEditLayerInteractionController::Split);
                    noteEditLayerInteractionController->setPrimarySceneInteraction(sflow::NoteEditLayerInteractionController::RubberBandSelect);
                    noteEditLayerInteractionController->setSecondarySceneInteraction(sflow::NoteEditLayerInteractionController::TimeRangeSelect);
                    break;
                }
                case PianoRollPanelInterface::SelectTool: {
                    labelSequenceInteractionControllerOfLabel->setPrimaryItemInteraction(sflow::LabelSequenceInteractionController::RubberBandSelect);
                    labelSequenceInteractionControllerOfLabel->setSecondaryItemInteraction(sflow::LabelSequenceInteractionController::RubberBandSelect);
                    labelSequenceInteractionControllerOfLabel->setPrimarySceneInteraction(sflow::LabelSequenceInteractionController::RubberBandSelect);
                    labelSequenceInteractionControllerOfLabel->setSecondarySceneInteraction(sflow::LabelSequenceInteractionController::RubberBandSelect);

                    labelSequenceInteractionControllerOfTempo->setPrimaryItemInteraction(sflow::LabelSequenceInteractionController::RubberBandSelect);
                    labelSequenceInteractionControllerOfTempo->setSecondaryItemInteraction(sflow::LabelSequenceInteractionController::RubberBandSelect);
                    labelSequenceInteractionControllerOfTempo->setPrimarySceneInteraction(sflow::LabelSequenceInteractionController::RubberBandSelect);
                    labelSequenceInteractionControllerOfTempo->setSecondarySceneInteraction(sflow::LabelSequenceInteractionController::RubberBandSelect);

                    labelSequenceInteractionControllerOfKeySignature->setPrimaryItemInteraction(sflow::LabelSequenceInteractionController::RubberBandSelect);
                    labelSequenceInteractionControllerOfKeySignature->setSecondaryItemInteraction(sflow::LabelSequenceInteractionController::RubberBandSelect);
                    labelSequenceInteractionControllerOfKeySignature->setPrimarySceneInteraction(sflow::LabelSequenceInteractionController::RubberBandSelect);
                    labelSequenceInteractionControllerOfKeySignature->setSecondarySceneInteraction(sflow::LabelSequenceInteractionController::RubberBandSelect);

                    noteEditLayerInteractionController->setPrimaryItemInteraction(sflow::NoteEditLayerInteractionController::RubberBandSelect);
                    noteEditLayerInteractionController->setSecondaryItemInteraction(sflow::NoteEditLayerInteractionController::TimeRangeSelect);
                    noteEditLayerInteractionController->setPrimarySceneInteraction(sflow::NoteEditLayerInteractionController::RubberBandSelect);
                    noteEditLayerInteractionController->setSecondarySceneInteraction(sflow::NoteEditLayerInteractionController::TimeRangeSelect);
                    break;
                }
                case PianoRollPanelInterface::HandTool:
                    break;
                default:
                    break;
            }
        });
    }

    void PianoRollPanelInterfacePrivate::bindClavierInteractionController() const {
        Q_Q(const PianoRollPanelInterface);
        auto applyStyle = [=, this] {
            clavierInteractionController->setBlackKeyLengthRatio(Internal::EditorPreference::pianoKeyboardBlackKeyLengthRatio());
        };
        applyStyle();
        QObject::connect(Internal::EditorPreference::instance(), &Internal::EditorPreference::pianoKeyboardBlackKeyLengthRatioChanged, clavierInteractionController, applyStyle);

        auto applyLabelStrategy = [=, this] {
            auto policy = Internal::EditorPreference::pianoKeyboardLabelPolicy();
            switch (policy) {
                case Internal::EditorPreference::LP_All:
                    clavierInteractionController->setLabelStrategy(sflow::ClavierInteractionController::LabelAll);
                    break;
                case Internal::EditorPreference::LP_COnly:
                    clavierInteractionController->setLabelStrategy(sflow::ClavierInteractionController::LabelC);
                    break;
                case Internal::EditorPreference::LP_None:
                    clavierInteractionController->setLabelStrategy(sflow::ClavierInteractionController::LabelNone);
                    break;
            }
        };
        applyLabelStrategy();
        QObject::connect(Internal::EditorPreference::instance(), &Internal::EditorPreference::pianoKeyboardLabelPolicyChanged, clavierInteractionController, applyLabelStrategy);

        auto keySignatureAtSpecifiedPositionHelper = new DspxProject::KeySignatureAtSpecifiedPositionHelper(const_cast<PianoRollPanelInterface *>(q));
        keySignatureAtSpecifiedPositionHelper->setKeySignatureSequence(windowHandle->projectDocumentContext()->document()->model()->keySignatures());
        keySignatureAtSpecifiedPositionHelper->setPosition(windowHandle->projectTimeline()->position());
        clavierInteractionController->setAccidentalType(static_cast<sflow::ClavierInteractionController::AccidentalType>(keySignatureAtSpecifiedPositionHelper->accidentalType()));
        QObject::connect(windowHandle->projectTimeline(), &DspxProject::ProjectTimeline::positionChanged, keySignatureAtSpecifiedPositionHelper, &DspxProject::KeySignatureAtSpecifiedPositionHelper::setPosition);
        QObject::connect(keySignatureAtSpecifiedPositionHelper, &DspxProject::KeySignatureAtSpecifiedPositionHelper::accidentalTypeChanged, clavierInteractionController, [=, this] {
            clavierInteractionController->setAccidentalType(static_cast<sflow::ClavierInteractionController::AccidentalType>(keySignatureAtSpecifiedPositionHelper->accidentalType()));
        });
    }

    void PianoRollPanelInterfacePrivate::bindNoteEditLayerInteractionController() const {
        auto applyPosition = [=, this] {
            noteEditLayerInteractionController->setAdditionalTextPosition(
                Internal::EditorPreference::displayPronunciationBelowNote()
                    ? sflow::NoteEditLayerInteractionController::AdditionalTextPosition_Down
                    : sflow::NoteEditLayerInteractionController::AdditionalTextPosition_Up);
        };
        applyPosition();
        QObject::connect(Internal::EditorPreference::instance(), &Internal::EditorPreference::displayPronunciationBelowNoteChanged, noteEditLayerInteractionController, applyPosition);

        auto applyWarnOfOverlappingNotes = [=, this] {
            noteEditLayerInteractionController->setWarnOfOverlappingNotes(Internal::EditorPreference::warnOfOverlappingNotes());
        };
        applyWarnOfOverlappingNotes();
        QObject::connect(Internal::EditorPreference::instance(), &Internal::EditorPreference::warnOfOverlappingNotesChanged, noteEditLayerInteractionController, applyWarnOfOverlappingNotes);
    }

    void PianoRollPanelInterfacePrivate::prepareVerticalPageTurn(double start, double length) {
        verticalPageTurn.reset();
        if (!editingClip || !Internal::EditorPreference::pianoRollAutoPageVerticalAdjustment())
            return;

        auto editArea = pianoRollView->property("centerEditArea").value<QQuickItem *>();
        const VerticalView current{clavierViewModel->start(), clavierViewModel->pixelDensity()};
        if (!editArea || editArea->height() <= 0 || current.pixelDensity <= 0 || length <= 0)
            return;

        const double clipPosition = editingClip->position();
        const double visibleStart = std::max(start, clipPosition);
        const double visibleEnd = std::min(start + length, clipPosition + editingClip->clipLength());
        if (visibleStart >= visibleEnd)
            return;

        const double offset = static_cast<double>(editingClip->clipStart()) - clipPosition;
        const int first = static_cast<int>(std::floor(visibleStart + offset));
        const int last = static_cast<int>(std::ceil(visibleEnd + offset));
        const auto pageNotes = editingClip->notes()->slice(first, last - first);
        int minKey = 128;
        int maxKey = -1;
        for (auto note : pageNotes) {
            if (note->length() <= 0)
                continue;
            minKey = std::min(minKey, note->keyNumber());
            maxKey = std::max(maxKey, note->keyNumber());
        }
        if (maxKey < minKey)
            return;

        // Each note occupies [key, key + 1] in clavier coordinates.
        const double noteTop = maxKey + 1.0;
        const double noteBottom = minKey;
        const double noteHeight = noteTop - noteBottom;
        double viewKeyCount = editArea->height() / current.pixelDensity;
        if (noteTop <= current.start && noteBottom >= current.start - viewKeyCount)
            return;

        double newStart;
        double newPixelDensity = current.pixelDensity;
        if (noteHeight <= viewKeyCount) {
            newStart = (noteTop + noteBottom + viewKeyCount) / 2.0;
        } else {
            switch (Internal::EditorPreference::pianoRollAutoPageOverflowBehavior()) {
                case Internal::EditorPreference::APOB_AlignBottom:
                    newStart = noteBottom + viewKeyCount;
                    break;
                case Internal::EditorPreference::APOB_Center:
                    newStart = (noteTop + noteBottom + viewKeyCount) / 2.0;
                    break;
                case Internal::EditorPreference::APOB_ZoomToFit:
                    // The manual zoom minimum must not prevent all notes from fitting.
                    newPixelDensity = editArea->height() / noteHeight;
                    viewKeyCount = noteHeight;
                    newStart = noteTop;
                    break;
                default:
                    newStart = noteTop;
                    break;
            }
        }
        const VerticalView target{std::clamp(newStart, std::min(viewKeyCount, 128.0), 128.0), newPixelDensity};
        if (current != target)
            verticalPageTurn = VerticalPageTurn{current, target, current};
    }

    void PianoRollPanelInterfacePrivate::updateVerticalPageTurn(double progress) {
        if (!verticalPageTurn)
            return;

        const VerticalView current{clavierViewModel->start(), clavierViewModel->pixelDensity()};
        if (current != verticalPageTurn->current || !Internal::EditorPreference::pianoRollAutoPageVerticalAdjustment()) {
            verticalPageTurn.reset();
            return;
        }

        const VerticalView next{
            std::lerp(verticalPageTurn->initial.start, verticalPageTurn->target.start, progress),
            std::lerp(verticalPageTurn->initial.pixelDensity, verticalPageTurn->target.pixelDensity, progress),
        };
        if (progress == 1.0)
            verticalPageTurn.reset();
        else
            verticalPageTurn->current = next;
        clavierViewModel->setPixelDensity(next.pixelDensity);
        clavierViewModel->setStart(next.start);
    }

    PianoRollPanelInterface::PianoRollPanelInterface(Internal::PianoRollAddOn *addOn, Core::ProjectWindowInterface *windowHandle) : QObject(windowHandle), d_ptr(new PianoRollPanelInterfacePrivate) {
        Q_D(PianoRollPanelInterface);
        Q_ASSERT(windowHandle->getObjects(staticMetaObject.className()).isEmpty());
        windowHandle->addObject(staticMetaObject.className(), this);
        d->q_ptr = this;
        d->windowHandle = windowHandle;
        d->addon = addOn;

        const auto syncMouseTrackingDisabled = [this] {
            setMouseTrackingDisabled(!Internal::EditorPreference::trackCursorPosition());
        };
        syncMouseTrackingDisabled();

        d->timeViewModel = new sflow::TimeViewModel(this);
        d->timeLayoutViewModel = new sflow::TimeLayoutViewModel(this);
        d->scrollBehaviorViewModel = new sflow::ScrollBehaviorViewModel(this);
        d->timelineInteractionController = ProjectViewModelContext::of(d->windowHandle)->createAndBindTimelineInteractionController(this);
        d->labelSequenceInteractionControllerOfTempo = ProjectViewModelContext::of(d->windowHandle)->createAndBindLabelSequenceInteractionControllerOfTempo(this);
        d->labelSequenceInteractionControllerOfKeySignature = ProjectViewModelContext::of(d->windowHandle)->createAndBindLabelSequenceInteractionControllerOfKeySignature(this);
        d->labelSequenceInteractionControllerOfLabel = ProjectViewModelContext::of(d->windowHandle)->createAndBindLabelSequenceInteractionControllerOfLabel(this);
        d->noteEditLayerInteractionController = ProjectViewModelContext::of(d->windowHandle)->createAndBindNoteEditLayerInteractionController(this);
        d->phonemeSequenceInteractionController = ProjectViewModelContext::of(d->windowHandle)->createAndBindPhonemeSequenceInteractionController(this);
        d->clipRangeIndicatorInteractionController = ProjectViewModelContext::of(d->windowHandle)->createAndBindClipRangeIndicatorInteractionController(this);
        d->clavierViewModel = new sflow::ClavierViewModel(this);
        d->clavierInteractionController = new sflow::ClavierInteractionController(this);

        d->positionAlignmentManipulator = new PositionAlignmentManipulator(this);
        d->positionAlignmentManipulator->setTimeLayoutViewModel(d->timeLayoutViewModel);
        d->autoPageScrollingManipulator = new AutoPageScrollingManipulator(this);
        d->autoPageScrollingManipulator->setEnabled(true);
        d->autoPageScrollingManipulator->setTimeViewModel(d->timeViewModel);
        d->autoPageScrollingManipulator->setTimeLayoutViewModel(d->timeLayoutViewModel);
        d->autoPageScrollingManipulator->setPlaybackViewModel(ProjectViewModelContext::of(d->windowHandle)->playbackViewModel());

        d->trackOverlaySelectorModel = new Internal::TrackOverlaySelectorModel(this);
        d->trackOverlaySelectorModel->setTrackList(windowHandle->projectDocumentContext()->document()->model()->tracks());

        d->singingClipListModel = new Internal::SingingClipListModel(this);

        d->editingClipSelectorModel = new QSortFilterProxyModel(this);
        d->editingClipSelectorModel->setSourceModel(d->singingClipListModel);
        d->editingClipSelectorModel->setDynamicSortFilter(true);
        d->editingClipSelectorModel->setSortRole(Internal::SingingClipListModel::ClipPositionRole);
        d->editingClipSelectorModel->sort(0);

        {
            QQmlComponent component(Core::RuntimeInterface::qmlEngine(), "DiffScope.VisualEditor", "PianoRollView");
            if (component.isError()) {
                qFatal() << component.errorString();
            }
            auto o = component.createWithInitialProperties({
                {"addOn", QVariant::fromValue(d->addon)},
                {"pianoRollPanelInterface", QVariant::fromValue(this)}
            });
            if (!o) {
                qFatal() << component.errorString();
            }
            d->pianoRollView = qobject_cast<QQuickItem *>(o);
            if (!d->pianoRollView) {
                qFatal("PianoRollView in DiffScope.VisualEditor is not QQuickItem");
            }
            o->setParent(this);
        }

        d->autoPageScrollingManipulator->setTarget(d->pianoRollView->property("timeline").value<QQuickItem *>());
        connect(d->autoPageScrollingManipulator, &AutoPageScrollingManipulator::pageTurnStarted, this, [d](double start, double length) {
            d->prepareVerticalPageTurn(start, length);
        });
        connect(d->autoPageScrollingManipulator, &AutoPageScrollingManipulator::pageTurnProgressed, this, [d](double progress) {
            d->updateVerticalPageTurn(progress);
        });

        auto *projectContext = windowHandle->projectDocumentContext();
        connect(projectContext, &DspxProject::ProjectDocumentContext::aboutToReload, this, [this] {
            setEditingClip(nullptr);
        });
        connect(projectContext, &DspxProject::ProjectDocumentContext::reloaded, this, [this] {
            setImplicitNoteLength(PianoRollPanelInterfacePrivate::defaultImplicitNoteLength);
        });

        auto noteSelectionModel = projectContext->document()->selectionModel()->noteSelectionModel();

        connect(noteSelectionModel, &dspx::NoteSelectionModel::noteSequenceWithSelectedItemsChanged, this, [=, this] {
            auto noteSequence = noteSelectionModel->noteSequenceWithSelectedItems();
            setEditingClip(noteSequence ? noteSequence->singingClip() : nullptr);
        });

        if (auto *noteSequence = noteSelectionModel->noteSequenceWithSelectedItems()) {
            setEditingClip(noteSequence->singingClip());
        }

        connect(noteSelectionModel, &dspx::NoteSelectionModel::currentItemChanged, this, [=, this] {
            disconnect(d->currentNoteConnection);
            auto currentNote = noteSelectionModel->currentItem();
            if (currentNote) {
                setImplicitNoteLength(currentNote->length());
                d->currentNoteConnection = connect(currentNote, &dspx::Note::lengthChanged, this, [=, this] {
                    setImplicitNoteLength(currentNote->length());
                });
            }
        });

        d->bindTimeViewModel();
        d->bindTimeLayoutViewModel();
        d->bindTimelineInteractionController();
        d->bindScrollBehaviorViewModel();
        d->bindPositionAlignmentManipulator();
        d->bindControllersInteraction();
        Q_EMIT toolChanged();
        d->bindClavierInteractionController();
        d->bindNoteEditLayerInteractionController();

        connect(Internal::EditorPreference::instance(), &Internal::EditorPreference::trackCursorPositionChanged, this, syncMouseTrackingDisabled);
    }

    PianoRollPanelInterface::~PianoRollPanelInterface() = default;

    PianoRollPanelInterface *PianoRollPanelInterface::of(const Core::ProjectWindowInterface *windowHandle) {
        return qobject_cast<PianoRollPanelInterface *>(windowHandle->getFirstObject(staticMetaObject.className()));
    }

    Core::ProjectWindowInterface *PianoRollPanelInterface::windowHandle() const {
        Q_D(const PianoRollPanelInterface);
        return d->windowHandle;
    }

    sflow::TimeViewModel *PianoRollPanelInterface::timeViewModel() const {
        Q_D(const PianoRollPanelInterface);
        return d->timeViewModel;
    }

    sflow::TimeLayoutViewModel *PianoRollPanelInterface::timeLayoutViewModel() const {
        Q_D(const PianoRollPanelInterface);
        return d->timeLayoutViewModel;
    }

    sflow::ScrollBehaviorViewModel *PianoRollPanelInterface::scrollBehaviorViewModel() const {
        Q_D(const PianoRollPanelInterface);
        return d->scrollBehaviorViewModel;
    }

    sflow::TimelineInteractionController *PianoRollPanelInterface::timelineInteractionController() const {
        Q_D(const PianoRollPanelInterface);
        return d->timelineInteractionController;
    }

    sflow::LabelSequenceInteractionController *PianoRollPanelInterface::labelSequenceInteractionControllerOfTempo() const {
        Q_D(const PianoRollPanelInterface);
        return d->labelSequenceInteractionControllerOfTempo;
    }

    sflow::LabelSequenceInteractionController *PianoRollPanelInterface::labelSequenceInteractionControllerOfKeySignature() const {
        Q_D(const PianoRollPanelInterface);
        return d->labelSequenceInteractionControllerOfKeySignature;
    }

    sflow::LabelSequenceInteractionController *PianoRollPanelInterface::labelSequenceInteractionControllerOfLabel() const {
        Q_D(const PianoRollPanelInterface);
        return d->labelSequenceInteractionControllerOfLabel;
    }

    sflow::NoteEditLayerInteractionController *PianoRollPanelInterface::noteEditLayerInteractionController() const {
        Q_D(const PianoRollPanelInterface);
        return d->noteEditLayerInteractionController;
    }

    sflow::PhonemeSequenceInteractionController *PianoRollPanelInterface::phonemeSequenceInteractionController() const {
        Q_D(const PianoRollPanelInterface);
        return d->phonemeSequenceInteractionController;
    }

    sflow::RangeIndicatorInteractionController *PianoRollPanelInterface::clipRangeIndicatorInteractionController() const {
        Q_D(const PianoRollPanelInterface);
        return d->clipRangeIndicatorInteractionController;
    }

    sflow::ClavierViewModel *PianoRollPanelInterface::clavierViewModel() const {
        Q_D(const PianoRollPanelInterface);
        return d->clavierViewModel;
    }

    sflow::ClavierInteractionController *PianoRollPanelInterface::clavierInteractionController() const {
        Q_D(const PianoRollPanelInterface);
        return d->clavierInteractionController;
    }

    PositionAlignmentManipulator *PianoRollPanelInterface::positionAlignmentManipulator() const {
        Q_D(const PianoRollPanelInterface);
        return d->positionAlignmentManipulator;
    }

    AutoPageScrollingManipulator *PianoRollPanelInterface::autoPageScrollingManipulator() const {
        Q_D(const PianoRollPanelInterface);
        return d->autoPageScrollingManipulator;
    }

    QQuickItem *PianoRollPanelInterface::pianoRollView() const {
        Q_D(const PianoRollPanelInterface);
        return d->pianoRollView;
    }

    QAbstractItemModel *PianoRollPanelInterface::trackOverlaySelectorModel() const {
        Q_D(const PianoRollPanelInterface);
        return d->trackOverlaySelectorModel;
    }

    QAbstractItemModel *PianoRollPanelInterface::editingClipSelectorModel() const {
        Q_D(const PianoRollPanelInterface);
        return d->editingClipSelectorModel;
    }

    PianoRollPanelInterface::Tool PianoRollPanelInterface::tool() const {
        Q_D(const PianoRollPanelInterface);
        return d->tool;
    }

    void PianoRollPanelInterface::setTool(Tool tool) {
        Q_D(PianoRollPanelInterface);
        if (d->tool != tool) {
            d->tool = tool;
            Q_EMIT toolChanged();
        }
    }

    bool PianoRollPanelInterface::isPitchToolActive() const {
        Q_D(const PianoRollPanelInterface);
        return isPitchTool(d->tool);
    }

    bool PianoRollPanelInterface::isSnapTemporarilyDisabled() const {
        Q_D(const PianoRollPanelInterface);
        return d->isSnapTemporarilyDisabled;
    }

    void PianoRollPanelInterface::setSnapTemporarilyDisabled(bool disabled) {
        Q_D(PianoRollPanelInterface);
        if (d->isSnapTemporarilyDisabled != disabled) {
            d->isSnapTemporarilyDisabled = disabled;
            d->positionAlignmentManipulator->setTemporarilyDisabled(disabled);
            Q_EMIT snapTemporarilyDisabledChanged();
        }
    }

    bool PianoRollPanelInterface::isMouseTrackingDisabled() const {
        Q_D(const PianoRollPanelInterface);
        return d->isMouseTrackingDisabled;
    }

    void PianoRollPanelInterface::setMouseTrackingDisabled(bool disabled) {
        Q_D(PianoRollPanelInterface);
        if (d->isMouseTrackingDisabled != disabled) {
            d->isMouseTrackingDisabled = disabled;
            Q_EMIT mouseTrackingDisabledChanged();
        }
    }

    bool PianoRollPanelInterface::isScaleHighlightEnabled() const {
        Q_D(const PianoRollPanelInterface);
        return d->scaleHighlightEnabled;
    }

    void PianoRollPanelInterface::setScaleHighlightEnabled(bool enabled) {
        Q_D(PianoRollPanelInterface);
        if (d->scaleHighlightEnabled != enabled) {
            d->scaleHighlightEnabled = enabled;
            Q_EMIT scaleHighlightEnabledChanged();
        }
    }

    dspx::SingingClip *PianoRollPanelInterface::editingClip() const {
        Q_D(const PianoRollPanelInterface);
        return d->editingClip;
    }

    void PianoRollPanelInterface::setEditingClip(dspx::SingingClip *clip) {
        Q_D(PianoRollPanelInterface);
        if (d->editingClip == clip)
            return;
        d->verticalPageTurn.reset();
        disconnect(d->editingClipConnection);
        d->editingClipConnection = {};
        d->editingClip = clip;
        ProjectViewModelContext::of(d->windowHandle)->parameterEditorContext()->setSingingClip(clip);
        ProjectViewModelContext::of(d->windowHandle)->dynamicMixingEditorContext()->setSingingClip(clip);
        d->singingClipListModel->setClipSequence(clip ? clip->clipSequence() : nullptr);
        if (clip) {
            d->editingClipConnection = connect(clip, &dspx::Clip::clipSequenceChanged, this, [this](dspx::ClipSequence *clipSequence) {
                if (!clipSequence) {
                    setEditingClip(nullptr);
                    return;
                }
                Q_D(PianoRollPanelInterface);
                d->singingClipListModel->setClipSequence(clipSequence);
            });
        }
        Q_EMIT editingClipChanged();
        if (!clip)
            return;
        auto selectionModel = d->windowHandle->projectDocumentContext()->document()->selectionModel();
        if (selectionModel->noteSelectionModel()->noteSequenceWithSelectedItems() != clip->notes()) {
            qCInfo(lcPianoRollPanelInterface) << "Set editing clip to" << clip;
            selectionModel->select(nullptr, dspx::SelectionModel::Select, dspx::SelectionModel::ST_Note, clip->notes());
        }
    }

    int PianoRollPanelInterface::implicitNoteLength() const {
        Q_D(const PianoRollPanelInterface);
        return d->implicitNoteLength;
    }

    void PianoRollPanelInterface::setImplicitNoteLength(int length) {
        Q_D(PianoRollPanelInterface);
        if (d->implicitNoteLength != length) {
            d->implicitNoteLength = length;
            Q_EMIT implicitNoteLengthChanged();
        }
    }

    AdditionalTrackLoader *PianoRollPanelInterface::additionalTrackLoader() const {
        Q_D(const PianoRollPanelInterface);
        return d->addon->additionalTrackLoader();
    }

    AdditionalTrackLoader *PianoRollPanelInterface::bottomAdditionalTrackLoader() const {
        Q_D(const PianoRollPanelInterface);
        return d->addon->bottomAdditionalTrackLoader();
    }

    bool PianoRollPanelInterface::isShownInWorkspace() const {
        Q_D(const PianoRollPanelInterface);
        auto *context = d->windowHandle->getFirstObject<SVS::DockingContext>();
        auto *panel = context ? context->panel(QString::fromLatin1(PianoRollPanelKey)) : nullptr;
        return panel && panel->isShown();
    }

    bool PianoRollPanelInterface::isActiveInWorkspace() const {
        Q_D(const PianoRollPanelInterface);
        auto *context = d->windowHandle->getFirstObject<SVS::DockingContext>();
        auto *panel = context ? context->panel(QString::fromLatin1(PianoRollPanelKey)) : nullptr;
        return panel && panel->isActive();
    }

    QImage PianoRollPanelInterface::grabScreenshot() const {
        return grabQuickItem(pianoRollView());
    }

    bool PianoRollPanelInterface::isTrackSelectorVisible() const {
        Q_D(const PianoRollPanelInterface);
        return d->addon->isTrackSelectorVisible();
    }

    void PianoRollPanelInterface::setTrackSelectorVisible(bool visible) {
        Q_D(const PianoRollPanelInterface);
        d->addon->setTrackSelectorVisible(visible);
    }

    double PianoRollPanelInterface::trackSelectorWidth() const {
        Q_D(const PianoRollPanelInterface);
        QVariant width;
        if (d->pianoRollView && QMetaObject::invokeMethod(d->pianoRollView, "getTrackSelectorWidth", Q_RETURN_ARG(QVariant, width)))
            return width.toDouble();
        return DefaultTrackSelectorWidth;
    }

    void PianoRollPanelInterface::setTrackSelectorWidth(double width) {
        Q_D(const PianoRollPanelInterface);
        if (d->pianoRollView)
            QMetaObject::invokeMethod(d->pianoRollView, "setTrackSelectorWidth", Q_ARG(QVariant, std::max(0.0, width)));
    }

    void PianoRollPanelInterface::resetTrackSelectorWidth() {
        setTrackSelectorWidth(DefaultTrackSelectorWidth);
    }

    dspx::SingingClip *PianoRollPanelInterface::editTrack(dspx::Track *track) {
        Q_D(PianoRollPanelInterface);
        return d->addon->editTrack(track);
    }

    dspx::SingingClip *PianoRollPanelInterface::editAdjacentClip(bool next) {
        Q_D(PianoRollPanelInterface);
        return d->addon->editAdjacentClip(next);
    }

    dspx::SingingClip *PianoRollPanelInterface::editAdjacentTrack(bool next) {
        Q_D(PianoRollPanelInterface);
        return d->addon->editAdjacentTrack(next);
    }

    bool PianoRollPanelInterface::isTrackOverlayVisible(dspx::Track *track) const {
        Q_D(const PianoRollPanelInterface);
        auto *model = d->trackOverlaySelectorModel;
        for (int row = 0; row < model->rowCount(); ++row) {
            auto *object = model->index(row, 0).data(Qt::DisplayRole).value<QObject *>();
            if (object && object->property("track").value<dspx::Track *>() == track)
                return object->property("overlayVisible").toBool();
        }
        return false;
    }

    void PianoRollPanelInterface::setTrackOverlayVisible(dspx::Track *track, bool visible) {
        Q_D(const PianoRollPanelInterface);
        auto *model = d->trackOverlaySelectorModel;
        for (int row = 0; row < model->rowCount(); ++row) {
            auto *object = model->index(row, 0).data(Qt::DisplayRole).value<QObject *>();
            if (object && object->property("track").value<dspx::Track *>() == track) {
                object->setProperty("overlayVisible", visible);
                return;
            }
        }
    }

    QList<dspx::Track *> PianoRollPanelInterface::getVisibleOverlayTracks() const {
        Q_D(const PianoRollPanelInterface);
        QList<dspx::Track *> tracks;
        auto *model = d->trackOverlaySelectorModel;
        for (int row = 0; row < model->rowCount(); ++row) {
            auto *object = model->index(row, 0).data(Qt::DisplayRole).value<QObject *>();
            if (object && object->property("overlayVisible").toBool()) {
                if (auto *track = object->property("track").value<dspx::Track *>())
                    tracks.append(track);
            }
        }
        return tracks;
    }

    PianoRollViewport PianoRollPanelInterface::viewport() const {
        Q_D(const PianoRollPanelInterface);
        PianoRollViewport result;
        auto *area = centerEditArea(d->pianoRollView);
        result.viewportWidth = area ? std::max(0.0, area->width()) : 0.0;
        result.viewportHeight = area ? std::max(0.0, area->height()) : 0.0;
        result.pixelDensity = d->timeLayoutViewModel->pixelDensity();
        result.minPixelDensity = d->timeLayoutViewModel->minimumPixelDensity();
        result.maxPixelDensity = d->timeLayoutViewModel->maximumPixelDensity();
        result.startTick = std::max(0.0, d->timeViewModel->start());
        result.visibleTicks = result.viewportWidth > 0 && result.pixelDensity > 0 ? result.viewportWidth / result.pixelDensity : 0.0;
        result.endTick = result.startTick + result.visibleTicks;
        result.topKey = d->clavierViewModel->start();
        result.keyPixelDensity = d->clavierViewModel->pixelDensity();
        result.minKeyPixelDensity = d->clavierViewModel->minimumPixelDensity();
        result.maxKeyPixelDensity = d->clavierViewModel->maximumPixelDensity();
        result.visibleKeys = result.viewportHeight > 0 && result.keyPixelDensity > 0 ? result.viewportHeight / result.keyPixelDensity : 0.0;
        result.bottomKey = result.topKey - result.visibleKeys;
        return result;
    }

    void PianoRollPanelInterface::setViewport(const PianoRollViewportOptions &options) {
        Q_D(const PianoRollPanelInterface);
        auto *area = centerEditArea(d->pianoRollView);
        if (options.pixelDensity) {
            d->timeLayoutViewModel->setPixelDensity(std::clamp(*options.pixelDensity,
                                                              d->timeLayoutViewModel->minimumPixelDensity(),
                                                              d->timeLayoutViewModel->maximumPixelDensity()));
        }
        if (options.keyPixelDensity) {
            d->clavierViewModel->setPixelDensity(std::clamp(*options.keyPixelDensity,
                                                            d->clavierViewModel->minimumPixelDensity(),
                                                            d->clavierViewModel->maximumPixelDensity()));
        }
        if (options.startTick) {
            const double start = std::max(0.0, *options.startTick);
            d->timeViewModel->setStart(start);
            if (area && d->timeLayoutViewModel->pixelDensity() > 0)
                expandTimeline(d->windowHandle, start + std::max(0.0, area->width()) / d->timeLayoutViewModel->pixelDensity());
        }
        if (options.topKey) {
            const double viewportHeight = area ? std::max(0.0, area->height()) : 0.0;
            const double visibleKeys = viewportHeight > 0 && d->clavierViewModel->pixelDensity() > 0 ? viewportHeight / d->clavierViewModel->pixelDensity() : 0.0;
            d->clavierViewModel->setStart(clampedClavierStart(*options.topKey, visibleKeys));
        }
    }

    bool PianoRollPanelInterface::revealRange(const PianoRollRevealTarget &target) {
        Q_D(const PianoRollPanelInterface);
        auto *area = centerEditArea(d->pianoRollView);
        const double viewportWidth = area ? std::max(0.0, area->width()) : 0.0;
        const double viewportHeight = area ? std::max(0.0, area->height()) : 0.0;
        bool available = false;

        if (target.time && viewportWidth > 0 && d->timeLayoutViewModel->pixelDensity() > 0) {
            const double density = d->timeLayoutViewModel->pixelDensity();
            const double currentStart = d->timeViewModel->start();
            const double left = (target.time->start - currentStart) * density;
            const double width = target.time->length * density;
            const double right = left + width;
            const bool intersects = left < viewportWidth && (width > 0 ? right > 0 : left >= 0);
            const bool fullyVisible = left >= 0 && right <= viewportWidth;
            const bool tooLarge = width > viewportWidth;
            const double delta = intersects && (fullyVisible || tooLarge) ? 0.0 : (left + right - viewportWidth) / 2.0;
            const double newStart = std::max(0.0, currentStart + delta / density);
            d->timeViewModel->setStart(newStart);
            expandTimeline(d->windowHandle, newStart + viewportWidth / density);
            available = true;
        }

        if (target.pitch && viewportHeight > 0 && d->clavierViewModel->pixelDensity() > 0) {
            const double density = d->clavierViewModel->pixelDensity();
            const double visibleKeys = viewportHeight / density;
            const double currentStart = d->clavierViewModel->start();
            const double top = (currentStart - (target.pitch->maxKey + 1.0)) * density;
            const double height = (target.pitch->maxKey - target.pitch->minKey + 1.0) * density;
            const double bottom = top + height;
            const bool intersects = top < viewportHeight && bottom > 0;
            const bool fullyVisible = top >= 0 && bottom <= viewportHeight;
            const bool tooLarge = height > viewportHeight;
            const double delta = intersects && (fullyVisible || tooLarge) ? 0.0 : (top + bottom - viewportHeight) / 2.0;
            d->clavierViewModel->setStart(clampedClavierStart(currentStart - delta / density, visibleKeys));
            available = true;
        }

        return available;
    }

    bool PianoRollPanelInterface::fitRange(const PianoRollFitTarget &target) {
        Q_D(const PianoRollPanelInterface);
        auto *area = centerEditArea(d->pianoRollView);
        const double viewportWidth = area ? std::max(0.0, area->width()) : 0.0;
        const double viewportHeight = area ? std::max(0.0, area->height()) : 0.0;
        bool available = false;

        if (target.time && viewportWidth > 0) {
            const double density = std::clamp(viewportWidth / target.time->length,
                                              d->timeLayoutViewModel->minimumPixelDensity(),
                                              d->timeLayoutViewModel->maximumPixelDensity());
            d->timeLayoutViewModel->setPixelDensity(density);
            const double visibleTicks = viewportWidth / density;
            const double newStart = std::max(0.0, target.time->start + target.time->length / 2.0 - visibleTicks / 2.0);
            d->timeViewModel->setStart(newStart);
            expandTimeline(d->windowHandle, newStart + visibleTicks);
            available = true;
        }

        if (target.pitch && viewportHeight > 0) {
            const double span = target.pitch->maxKey - target.pitch->minKey + 1.0;
            const double density = std::clamp(viewportHeight / span,
                                              d->clavierViewModel->minimumPixelDensity(),
                                              d->clavierViewModel->maximumPixelDensity());
            d->clavierViewModel->setPixelDensity(density);
            const double visibleKeys = viewportHeight / density;
            const double center = (target.pitch->minKey + target.pitch->maxKey + 1.0) / 2.0;
            d->clavierViewModel->setStart(clampedClavierStart(center + visibleKeys / 2.0, visibleKeys));
            available = true;
        }

        return available;
    }

    bool PianoRollPanelInterface::scrollToPlayhead() {
        Q_D(const PianoRollPanelInterface);
        auto *area = centerEditArea(d->pianoRollView);
        if (!area || area->width() <= 0)
            return false;
        PianoRollRevealTarget target;
        target.time = TimeRevealRange{d->windowHandle->projectTimeline()->position(), 0};
        return revealRange(target);
    }

    void PianoRollPanelInterface::resetZoom(ZoomAxis axis) {
        Q_D(const PianoRollPanelInterface);
        auto *area = centerEditArea(d->pianoRollView);
        const double viewportWidth = area ? std::max(0.0, area->width()) : 0.0;
        const double viewportHeight = area ? std::max(0.0, area->height()) : 0.0;
        if (axis == HorizontalZoom || axis == BothZoomAxes) {
            if (viewportWidth > 0 && d->timeLayoutViewModel->pixelDensity() > 0) {
                const double centerTick = d->timeViewModel->start() + viewportWidth / d->timeLayoutViewModel->pixelDensity() / 2.0;
                const double density = std::clamp(DefaultPianoRollPixelDensity,
                                                  d->timeLayoutViewModel->minimumPixelDensity(),
                                                  d->timeLayoutViewModel->maximumPixelDensity());
                d->timeLayoutViewModel->setPixelDensity(density);
                const double visibleTicks = viewportWidth / density;
                const double newStart = std::max(0.0, centerTick - visibleTicks / 2.0);
                d->timeViewModel->setStart(newStart);
                expandTimeline(d->windowHandle, newStart + visibleTicks);
            } else {
                d->timeLayoutViewModel->setPixelDensity(std::clamp(DefaultPianoRollPixelDensity,
                                                                  d->timeLayoutViewModel->minimumPixelDensity(),
                                                                  d->timeLayoutViewModel->maximumPixelDensity()));
            }
        }
        if (axis == VerticalZoom || axis == BothZoomAxes) {
            if (viewportHeight > 0 && d->clavierViewModel->pixelDensity() > 0) {
                const double currentVisible = viewportHeight / d->clavierViewModel->pixelDensity();
                const double centerKey = d->clavierViewModel->start() - currentVisible / 2.0;
                const double density = std::clamp(DefaultClavierPixelDensity,
                                                  d->clavierViewModel->minimumPixelDensity(),
                                                  d->clavierViewModel->maximumPixelDensity());
                d->clavierViewModel->setPixelDensity(density);
                const double visibleKeys = viewportHeight / density;
                d->clavierViewModel->setStart(clampedClavierStart(centerKey + visibleKeys / 2.0, visibleKeys));
            } else {
                d->clavierViewModel->setPixelDensity(std::clamp(DefaultClavierPixelDensity,
                                                               d->clavierViewModel->minimumPixelDensity(),
                                                               d->clavierViewModel->maximumPixelDensity()));
            }
        }
    }

}

#include "moc_PianoRollPanelInterface.cpp"
