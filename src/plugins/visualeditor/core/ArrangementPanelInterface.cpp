// SPDX-FileCopyrightText: Team OpenVPI
// SPDX-License-Identifier: LGPL-3.0-or-later

#include "ArrangementPanelInterface.h"
#include "ArrangementPanelInterface_p.h"

#include <algorithm>
#include <cmath>
#include <limits>
#include <numeric>

#include <QCursor>
#include <QEventLoop>
#include <QImage>
#include <QQmlComponent>
#include <QQuickItem>
#include <QQuickItemGrabResult>
#include <QQuickWindow>

#include <SVSCraftQuick/DockingContext.h>
#include <SVSCraftQuick/DockingPanel.h>
#include <CoreApi/runtimeinterface.h>

#include <ScopicFlowCore/ClipPaneInteractionController.h>
#include <ScopicFlowCore/LabelSequenceInteractionController.h>
#include <ScopicFlowCore/ScrollBehaviorViewModel.h>
#include <ScopicFlowCore/TimeLayoutViewModel.h>
#include <ScopicFlowCore/TimeViewModel.h>
#include <ScopicFlowCore/TimelineInteractionController.h>
#include <ScopicFlowCore/TrackListInteractionController.h>
#include <ScopicFlowCore/TrackListLayoutViewModel.h>
#include <ScopicFlowCore/TrackViewModel.h>

#include <dspxmodelORM/Model.h>
#include <dspxmodelORM/NoteSequence.h>
#include <dspxmodelORM/SingingClip.h>
#include <dspxmodelORM/Track.h>
#include <dspxmodelORM/TrackList.h>
#include <dspxmodelSelectionModel/SelectionModel.h>

#include <dspxproject/ProjectTimeline.h>
#include <coreplugin/ProjectWindowInterface.h>
#include <dspxproject/ProjectDocumentContext.h>
#include <dspxproject/Document.h>

#include <visualeditor/AdditionalTrackLoader.h>
#include <visualeditor/AutoPageScrollingManipulator.h>
#include <visualeditor/PianoRollPanelInterface.h>
#include <visualeditor/PositionAlignmentManipulator.h>
#include <visualeditor/ProjectViewModelContext.h>
#include <visualeditor/internal/ArrangementAddOn.h>
#include <visualeditor/internal/EditorPreference.h>
#include <visualeditor/internal/PianoRollAddOn.h>

namespace VisualEditor {

    namespace {

        constexpr auto ArrangementPanelKey = "org.diffscope.visualeditor.panel.arrangement";
        constexpr double DefaultArrangementPixelDensity = 0.04;
        constexpr double DefaultTrackListWidth = 360.0;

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

        QList<dspx::Track *> trackList(Core::ProjectWindowInterface *window) {
            return window ? window->projectDocumentContext()->document()->model()->tracks()->items() : QList<dspx::Track *>{};
        }

        QList<double> trackHeights(Core::ProjectWindowInterface *window, const QList<dspx::Track *> &tracks) {
            QList<double> heights;
            heights.reserve(tracks.size());
            auto *context = ProjectViewModelContext::of(window);
            for (auto *track : tracks) {
                auto *viewModel = context ? context->getTrackViewItemFromDocumentItem(track) : nullptr;
                heights.append(viewModel ? std::max(0.0, viewModel->rowHeight()) : 0.0);
            }
            return heights;
        }

        double trackContentHeight(const QList<double> &heights) {
            return std::accumulate(heights.cbegin(), heights.cend(), 0.0);
        }

    }

    static double boundedTimeViewStart(const dspx::SingingClip *clip, double desiredStart, double viewLength) {
        const double clipStart = clip->position();
        const double clipEnd = clipStart + clip->clipLength();
        const double latestStart = std::max(clipStart, clipEnd - viewLength);
        return std::clamp(desiredStart, clipStart, latestStart);
    }

    void ArrangementPanelInterfacePrivate::bindTimeViewModel() const {
        auto projectTimeline = windowHandle->projectTimeline();
        timeViewModel->setTimeline(projectTimeline->musicTimeline());
        timeViewModel->setEnd(projectTimeline->rangeHint());
        QObject::connect(windowHandle->projectDocumentContext(), &DspxProject::ProjectDocumentContext::reloaded, timeViewModel, [this] {
            timeViewModel->setStart(0);
        });
        QObject::connect(projectTimeline, &DspxProject::ProjectTimeline::rangeHintChanged, timeViewModel, [=, this] {
            timeViewModel->setEnd(projectTimeline->rangeHint());
        });
        QObject::connect(timeViewModel, &sflow::TimeViewModel::endChanged, projectTimeline, [=, this] {
            projectTimeline->setRangeHint(static_cast<int>(std::ceil(timeViewModel->end())));
        });
    }
    void ArrangementPanelInterfacePrivate::bindTimeLayoutViewModel() const {
    }
    void ArrangementPanelInterfacePrivate::bindTimelineInteractionController() const {
    }
    void ArrangementPanelInterfacePrivate::bindClipPaneInteractionController() const {
        Q_Q(const ArrangementPanelInterface);
        QObject::connect(clipPaneInteractionController, &sflow::ClipPaneInteractionController::itemDoubleClicked, q, [=, this](QQuickItem *clipPane, sflow::ClipViewModel *clipViewModel) {
            auto item = ProjectViewModelContext::of(windowHandle)->getClipDocumentItemFromViewItem(clipViewModel);
            if (!item)
                return;
            if (item->kind() == dspx::Clip::Singing) {
                auto selectionModel = windowHandle->projectDocumentContext()->document()->selectionModel();
                auto singingClip = static_cast<dspx::SingingClip *>(item);
                selectionModel->select(nullptr, dspx::SelectionModel::Select, dspx::SelectionModel::ST_Note, singingClip->notes());
                selectionModel->select(singingClip, dspx::SelectionModel::Select);
                auto pianoRollPanelInterface = PianoRollPanelInterface::of(windowHandle);
                pianoRollPanelInterface->setEditingClip(singingClip);
                if (auto context = windowHandle->getFirstObject<SVS::DockingContext>())
                    context->show(context->panel("org.diffscope.visualeditor.panel.pianoRoll"));

                if (!Internal::EditorPreference::centerPianoRollOnClipDoubleClick() || !clipPane || !clipPane->window())
                    return;
                auto editArea = pianoRollPanelInterface->pianoRollView()->property("centerEditArea").value<QQuickItem *>();
                const auto arrangementPixelDensity = timeLayoutViewModel->pixelDensity();
                const auto pianoRollPixelDensity = pianoRollPanelInterface->timeLayoutViewModel()->pixelDensity();
                if (!editArea || editArea->width() <= 0 || arrangementPixelDensity <= 0 || pianoRollPixelDensity <= 0)
                    return;

                const auto scenePosition = clipPane->window()->mapFromGlobal(QCursor::pos());
                const auto clickX = clipPane->mapFromScene(scenePosition).x();
                const double clickPosition = timeViewModel->start() + clickX / arrangementPixelDensity;
                const double clipStart = singingClip->position();
                const double clipEnd = clipStart + singingClip->clipLength();
                const double boundedClickPosition = std::clamp(clickPosition, clipStart, clipEnd);
                const double viewLength = editArea->width() / pianoRollPixelDensity;
                pianoRollPanelInterface->timeViewModel()->setStart(
                    boundedTimeViewStart(singingClip, boundedClickPosition - viewLength / 2.0, viewLength));
                Internal::PianoRollAddOn::adjustVerticalViewForEditingClip(pianoRollPanelInterface, viewLength, editArea->height(), true);
            } else {
                // TODO
            }
        });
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

    static sflow::ScrollBehaviorViewModel::ScrollTypes getScrollTypes(ArrangementPanelInterface::Tool tool) {
        if (tool == ArrangementPanelInterface::HandTool) {
            return sflow::ScrollBehaviorViewModel::Wheel | sflow::ScrollBehaviorViewModel::Pinch | sflow::ScrollBehaviorViewModel::MiddleButton | sflow::ScrollBehaviorViewModel::LeftButton;
        } else {
            return sflow::ScrollBehaviorViewModel::Wheel | sflow::ScrollBehaviorViewModel::Pinch | sflow::ScrollBehaviorViewModel::MiddleButton;
        }
    }

    void ArrangementPanelInterfacePrivate::bindScrollBehaviorViewModel() const {
        Q_Q(const ArrangementPanelInterface);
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
        QObject::connect(q, &ArrangementPanelInterface::toolChanged, scrollBehaviorViewModel, [=, this] {
            scrollBehaviorViewModel->setScrollTypes(getScrollTypes(tool));
        });
    }

    void ArrangementPanelInterfacePrivate::bindPositionAlignmentManipulator() const {
        positionAlignmentManipulator->setAutoDurationPositionAlignment(Internal::EditorPreference::autoDurationPositionAlignment());
        QObject::connect(Internal::EditorPreference::instance(), &Internal::EditorPreference::autoDurationPositionAlignmentChanged, positionAlignmentManipulator, [=, this] {
            positionAlignmentManipulator->setAutoDurationPositionAlignment(Internal::EditorPreference::autoDurationPositionAlignment());
        });
    }

    void ArrangementPanelInterfacePrivate::bindControllersInteraction() const {
        Q_Q(const ArrangementPanelInterface);
        QObject::connect(q, &ArrangementPanelInterface::toolChanged, q, [=, this] {
            switch (tool) {
                case ArrangementPanelInterface::PointerTool: {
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

                    trackListInteractionController->setPrimaryItemInteraction(sflow::TrackListInteractionController::DragMove);
                    trackListInteractionController->setSecondaryItemInteraction(sflow::TrackListInteractionController::DragCopy);
                    trackListInteractionController->setPrimarySceneInteraction(sflow::TrackListInteractionController::RubberBandSelect);
                    trackListInteractionController->setSecondarySceneInteraction(sflow::TrackListInteractionController::RubberBandSelect);

                    clipPaneInteractionController->setPrimaryItemInteraction(sflow::ClipPaneInteractionController::Move);
                    clipPaneInteractionController->setSecondaryItemInteraction(sflow::ClipPaneInteractionController::CopyAndMove);
                    clipPaneInteractionController->setPrimarySceneInteraction(sflow::ClipPaneInteractionController::RubberBandSelect);
                    clipPaneInteractionController->setSecondarySceneInteraction(sflow::ClipPaneInteractionController::TimeRangeSelect);
                    break;
                }
                case ArrangementPanelInterface::PencilTool: {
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

                    trackListInteractionController->setPrimaryItemInteraction(sflow::TrackListInteractionController::DragMove);
                    trackListInteractionController->setSecondaryItemInteraction(sflow::TrackListInteractionController::DragCopy);
                    trackListInteractionController->setPrimarySceneInteraction(sflow::TrackListInteractionController::RubberBandSelect);
                    trackListInteractionController->setSecondarySceneInteraction(sflow::TrackListInteractionController::RubberBandSelect);

                    clipPaneInteractionController->setPrimaryItemInteraction(sflow::ClipPaneInteractionController::Move);
                    clipPaneInteractionController->setSecondaryItemInteraction(sflow::ClipPaneInteractionController::Draw);
                    clipPaneInteractionController->setPrimarySceneInteraction(sflow::ClipPaneInteractionController::Draw);
                    clipPaneInteractionController->setSecondarySceneInteraction(sflow::ClipPaneInteractionController::Draw);
                    break;
                }
                case ArrangementPanelInterface::ScissorTool: {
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

                    trackListInteractionController->setPrimaryItemInteraction(sflow::TrackListInteractionController::DragMove);
                    trackListInteractionController->setSecondaryItemInteraction(sflow::TrackListInteractionController::DragCopy);
                    trackListInteractionController->setPrimarySceneInteraction(sflow::TrackListInteractionController::RubberBandSelect);
                    trackListInteractionController->setSecondarySceneInteraction(sflow::TrackListInteractionController::RubberBandSelect);

                    clipPaneInteractionController->setPrimaryItemInteraction(sflow::ClipPaneInteractionController::Split);
                    clipPaneInteractionController->setSecondaryItemInteraction(sflow::ClipPaneInteractionController::Split);
                    clipPaneInteractionController->setPrimarySceneInteraction(sflow::ClipPaneInteractionController::RubberBandSelect);
                    clipPaneInteractionController->setSecondarySceneInteraction(sflow::ClipPaneInteractionController::TimeRangeSelect);
                    break;
                }
                case ArrangementPanelInterface::SelectTool: {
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

                    trackListInteractionController->setPrimaryItemInteraction(sflow::TrackListInteractionController::RubberBandSelect);
                    trackListInteractionController->setSecondaryItemInteraction(sflow::TrackListInteractionController::RubberBandSelect);
                    trackListInteractionController->setPrimarySceneInteraction(sflow::TrackListInteractionController::RubberBandSelect);
                    trackListInteractionController->setSecondarySceneInteraction(sflow::TrackListInteractionController::RubberBandSelect);

                    clipPaneInteractionController->setPrimaryItemInteraction(sflow::ClipPaneInteractionController::RubberBandSelect);
                    clipPaneInteractionController->setSecondaryItemInteraction(sflow::ClipPaneInteractionController::TimeRangeSelect);
                    clipPaneInteractionController->setPrimarySceneInteraction(sflow::ClipPaneInteractionController::RubberBandSelect);
                    clipPaneInteractionController->setSecondarySceneInteraction(sflow::ClipPaneInteractionController::TimeRangeSelect);
                    break;
                }
                case ArrangementPanelInterface::HandTool:
                    break;
            }
        });
    }

    ArrangementPanelInterface::ArrangementPanelInterface(Internal::ArrangementAddOn *addOn, Core::ProjectWindowInterface *windowHandle) : QObject(windowHandle), d_ptr(new ArrangementPanelInterfacePrivate) {
        Q_D(ArrangementPanelInterface);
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
        d->timeLayoutViewModel->setPixelDensity(0.04);
        d->trackListLayoutViewModel = new sflow::TrackListLayoutViewModel(this);
        d->scrollBehaviorViewModel = new sflow::ScrollBehaviorViewModel(this);
        d->timelineInteractionController = ProjectViewModelContext::of(d->windowHandle)->createAndBindTimelineInteractionController(this);
        d->labelSequenceInteractionControllerOfTempo = ProjectViewModelContext::of(d->windowHandle)->createAndBindLabelSequenceInteractionControllerOfTempo(this);
        d->labelSequenceInteractionControllerOfKeySignature = ProjectViewModelContext::of(d->windowHandle)->createAndBindLabelSequenceInteractionControllerOfKeySignature(this);
        d->labelSequenceInteractionControllerOfLabel = ProjectViewModelContext::of(d->windowHandle)->createAndBindLabelSequenceInteractionControllerOfLabel(this);
        d->trackListInteractionController = ProjectViewModelContext::of(d->windowHandle)->createAndBindTrackListInteractionController(this);
        d->clipPaneInteractionController = ProjectViewModelContext::of(d->windowHandle)->createAndBindClipPaneInteractionController(this);

        d->positionAlignmentManipulator = new PositionAlignmentManipulator(this);
        d->positionAlignmentManipulator->setTimeLayoutViewModel(d->timeLayoutViewModel);
        d->autoPageScrollingManipulator = new AutoPageScrollingManipulator(this);
        d->autoPageScrollingManipulator->setEnabled(true);
        d->autoPageScrollingManipulator->setTimeViewModel(d->timeViewModel);
        d->autoPageScrollingManipulator->setTimeLayoutViewModel(d->timeLayoutViewModel);
        d->autoPageScrollingManipulator->setPlaybackViewModel(ProjectViewModelContext::of(d->windowHandle)->playbackViewModel());

        QQmlComponent component(Core::RuntimeInterface::qmlEngine(), "DiffScope.VisualEditor", "ArrangementView");
        if (component.isError()) {
            qFatal() << component.errorString();
        }
        auto o = component.createWithInitialProperties({
            {"addOn", QVariant::fromValue(d->addon)},
            {"arrangementPanelInterface", QVariant::fromValue(this)}
        });
        if (!o) {
            qFatal() << component.errorString();
        }
        d->arrangementView = qobject_cast<QQuickItem *>(o);
        if (!d->arrangementView) {
            qFatal("ArrangementView in DiffScope.VisualEditor is not QQuickItem");
        }
        o->setParent(this);

        d->autoPageScrollingManipulator->setTarget(d->arrangementView->property("timeline").value<QQuickItem *>());

        d->bindTimeViewModel();
        d->bindTimeLayoutViewModel();
        d->bindTimelineInteractionController();
        d->bindClipPaneInteractionController();
        d->bindScrollBehaviorViewModel();
        d->bindPositionAlignmentManipulator();
        d->bindControllersInteraction();

        connect(Internal::EditorPreference::instance(), &Internal::EditorPreference::trackCursorPositionChanged, this, syncMouseTrackingDisabled);
    }

    ArrangementPanelInterface::~ArrangementPanelInterface() = default;

    ArrangementPanelInterface *ArrangementPanelInterface::of(const Core::ProjectWindowInterface *windowHandle) {
        return qobject_cast<ArrangementPanelInterface *>(windowHandle->getFirstObject(staticMetaObject.className()));
    }

    Core::ProjectWindowInterface *ArrangementPanelInterface::windowHandle() const {
        Q_D(const ArrangementPanelInterface);
        return d->windowHandle;
    }

    sflow::TimeViewModel *ArrangementPanelInterface::timeViewModel() const {
        Q_D(const ArrangementPanelInterface);
        return d->timeViewModel;
    }
    sflow::TimeLayoutViewModel *ArrangementPanelInterface::timeLayoutViewModel() const {
        Q_D(const ArrangementPanelInterface);
        return d->timeLayoutViewModel;
    }

    sflow::TrackListLayoutViewModel *ArrangementPanelInterface::trackListLayoutViewModel() const {
        Q_D(const ArrangementPanelInterface);
        return d->trackListLayoutViewModel;
    }

    sflow::ScrollBehaviorViewModel *ArrangementPanelInterface::scrollBehaviorViewModel() const {
        Q_D(const ArrangementPanelInterface);
        return d->scrollBehaviorViewModel;
    }
    sflow::TimelineInteractionController *ArrangementPanelInterface::timelineInteractionController() const {
        Q_D(const ArrangementPanelInterface);
        return d->timelineInteractionController;
    }
    sflow::LabelSequenceInteractionController *ArrangementPanelInterface::labelSequenceInteractionControllerOfTempo() const {
        Q_D(const ArrangementPanelInterface);
        return d->labelSequenceInteractionControllerOfTempo;
    }

    sflow::LabelSequenceInteractionController *ArrangementPanelInterface::labelSequenceInteractionControllerOfKeySignature() const {
        Q_D(const ArrangementPanelInterface);
        return d->labelSequenceInteractionControllerOfKeySignature;
    }

    sflow::LabelSequenceInteractionController *ArrangementPanelInterface::labelSequenceInteractionControllerOfLabel() const {
        Q_D(const ArrangementPanelInterface);
        return d->labelSequenceInteractionControllerOfLabel;
    }

    sflow::TrackListInteractionController *ArrangementPanelInterface::trackListInteractionController() const {
        Q_D(const ArrangementPanelInterface);
        return d->trackListInteractionController;
    }

    sflow::ClipPaneInteractionController *ArrangementPanelInterface::clipPaneInteractionController() const {
        Q_D(const ArrangementPanelInterface);
        return d->clipPaneInteractionController;
    }

    PositionAlignmentManipulator *ArrangementPanelInterface::positionAlignmentManipulator() const {
        Q_D(const ArrangementPanelInterface);
        return d->positionAlignmentManipulator;
    }

    AutoPageScrollingManipulator *ArrangementPanelInterface::autoPageScrollingManipulator() const {
        Q_D(const ArrangementPanelInterface);
        return d->autoPageScrollingManipulator;
    }

    QQuickItem *ArrangementPanelInterface::arrangementView() const {
        Q_D(const ArrangementPanelInterface);
        return d->arrangementView;
    }

    AdditionalTrackLoader *ArrangementPanelInterface::additionalTrackLoader() const {
        Q_D(const ArrangementPanelInterface);
        return d->addon->additionalTrackLoader();
    }

    bool ArrangementPanelInterface::isShownInWorkspace() const {
        Q_D(const ArrangementPanelInterface);
        auto *context = d->windowHandle->getFirstObject<SVS::DockingContext>();
        auto *panel = context ? context->panel(QString::fromLatin1(ArrangementPanelKey)) : nullptr;
        return panel && panel->isShown();
    }

    bool ArrangementPanelInterface::isActiveInWorkspace() const {
        Q_D(const ArrangementPanelInterface);
        auto *context = d->windowHandle->getFirstObject<SVS::DockingContext>();
        auto *panel = context ? context->panel(QString::fromLatin1(ArrangementPanelKey)) : nullptr;
        return panel && panel->isActive();
    }

    QImage ArrangementPanelInterface::grabScreenshot() const {
        return grabQuickItem(arrangementView());
    }

    ArrangementViewport ArrangementPanelInterface::viewport() const {
        Q_D(const ArrangementPanelInterface);
        ArrangementViewport result;
        auto *area = centerEditArea(d->arrangementView);
        result.viewportWidth = area ? std::max(0.0, area->width()) : 0.0;
        result.viewportHeight = area ? std::max(0.0, area->height()) : 0.0;
        result.pixelDensity = d->timeLayoutViewModel->pixelDensity();
        result.minPixelDensity = d->timeLayoutViewModel->minimumPixelDensity();
        result.maxPixelDensity = d->timeLayoutViewModel->maximumPixelDensity();
        result.startTick = std::max(0.0, d->timeViewModel->start());
        result.visibleTicks = result.viewportWidth > 0 && result.pixelDensity > 0 ? result.viewportWidth / result.pixelDensity : 0.0;
        result.endTick = result.startTick + result.visibleTicks;
        result.trackScrollOffset = std::max(0.0, d->trackListLayoutViewModel->viewportOffset());

        const auto tracks = trackList(d->windowHandle);
        const auto heights = trackHeights(d->windowHandle, tracks);
        result.totalTrackHeight = std::accumulate(heights.cbegin(), heights.cend(), 0.0);
        double top = -result.trackScrollOffset;
        for (qsizetype i = 0; i < tracks.size(); ++i) {
            const double bottom = top + heights.at(i);
            if (bottom > 0 && top < result.viewportHeight)
                result.visibleTracks.append(tracks.at(i));
            top = bottom;
        }
        return result;
    }

    void ArrangementPanelInterface::setViewport(const ArrangementViewportOptions &options) {
        Q_D(const ArrangementPanelInterface);
        auto *area = centerEditArea(d->arrangementView);
        if (options.pixelDensity) {
            const double density = std::clamp(*options.pixelDensity,
                                              d->timeLayoutViewModel->minimumPixelDensity(),
                                              d->timeLayoutViewModel->maximumPixelDensity());
            d->timeLayoutViewModel->setPixelDensity(density);
        }
        if (options.startTick) {
            const double start = std::max(0.0, *options.startTick);
            d->timeViewModel->setStart(start);
            if (area && d->timeLayoutViewModel->pixelDensity() > 0)
                expandTimeline(d->windowHandle, start + std::max(0.0, area->width()) / d->timeLayoutViewModel->pixelDensity());
        }
        if (options.trackScrollOffset) {
            const auto heights = trackHeights(d->windowHandle, trackList(d->windowHandle));
            const double viewportHeight = area ? std::max(0.0, area->height()) : 0.0;
            const double maximum = std::max(0.0, trackContentHeight(heights) - viewportHeight);
            d->trackListLayoutViewModel->setViewportOffset(std::clamp(*options.trackScrollOffset, 0.0, maximum));
        }
    }

    bool ArrangementPanelInterface::revealTimeRange(int startTick, int length) {
        Q_D(const ArrangementPanelInterface);
        auto *area = centerEditArea(d->arrangementView);
        const double viewportWidth = area ? std::max(0.0, area->width()) : 0.0;
        const double density = d->timeLayoutViewModel->pixelDensity();
        if (viewportWidth <= 0 || density <= 0)
            return false;

        const double currentStart = d->timeViewModel->start();
        const double left = (startTick - currentStart) * density;
        const double width = length * density;
        const double right = left + width;
        const bool intersects = left < viewportWidth && (width > 0 ? right > 0 : left >= 0);
        const bool fullyVisible = left >= 0 && right <= viewportWidth;
        const bool tooLarge = width > viewportWidth;
        const double delta = intersects && (fullyVisible || tooLarge) ? 0.0 : (left + right - viewportWidth) / 2.0;
        const double newStart = std::max(0.0, currentStart + delta / density);
        d->timeViewModel->setStart(newStart);
        expandTimeline(d->windowHandle, newStart + viewportWidth / density);
        return true;
    }

    bool ArrangementPanelInterface::fitTimeRange(int startTick, int length) {
        Q_D(const ArrangementPanelInterface);
        auto *area = centerEditArea(d->arrangementView);
        const double viewportWidth = area ? std::max(0.0, area->width()) : 0.0;
        if (viewportWidth <= 0)
            return false;

        const double density = std::clamp(viewportWidth / length,
                                          d->timeLayoutViewModel->minimumPixelDensity(),
                                          d->timeLayoutViewModel->maximumPixelDensity());
        d->timeLayoutViewModel->setPixelDensity(density);
        const double visibleTicks = viewportWidth / density;
        const double newStart = std::max(0.0, startTick + length / 2.0 - visibleTicks / 2.0);
        d->timeViewModel->setStart(newStart);
        expandTimeline(d->windowHandle, newStart + visibleTicks);
        return true;
    }

    bool ArrangementPanelInterface::scrollToTrack(dspx::Track *track) {
        Q_D(const ArrangementPanelInterface);
        auto *area = centerEditArea(d->arrangementView);
        const double viewportHeight = area ? std::max(0.0, area->height()) : 0.0;
        if (viewportHeight <= 0)
            return false;
        const auto tracks = trackList(d->windowHandle);
        const int index = tracks.indexOf(track);
        if (index < 0)
            return false;

        const auto heights = trackHeights(d->windowHandle, tracks);
        const double top = std::accumulate(heights.cbegin(), heights.cbegin() + index, 0.0)
                           - d->trackListLayoutViewModel->viewportOffset();
        const double height = heights.value(index);
        const double bottom = top + height;
        const bool intersects = top < viewportHeight && bottom > 0;
        const bool fullyVisible = top >= 0 && bottom <= viewportHeight;
        const bool tooLarge = height > viewportHeight;
        const double delta = intersects && (fullyVisible || tooLarge) ? 0.0 : (top + bottom - viewportHeight) / 2.0;
        const double maximum = std::max(0.0, trackContentHeight(heights) - viewportHeight);
        d->trackListLayoutViewModel->setViewportOffset(std::clamp(d->trackListLayoutViewModel->viewportOffset() + delta, 0.0, maximum));
        return true;
    }

    bool ArrangementPanelInterface::scrollToPlayhead() {
        Q_D(const ArrangementPanelInterface);
        return revealTimeRange(d->windowHandle->projectTimeline()->position(), 0);
    }

    void ArrangementPanelInterface::resetZoom() {
        Q_D(const ArrangementPanelInterface);
        auto *area = centerEditArea(d->arrangementView);
        const double viewportWidth = area ? std::max(0.0, area->width()) : 0.0;
        const double currentDensity = d->timeLayoutViewModel->pixelDensity();
        if (viewportWidth > 0 && currentDensity > 0) {
            const double centerTick = d->timeViewModel->start() + viewportWidth / currentDensity / 2.0;
            const double density = std::clamp(DefaultArrangementPixelDensity,
                                              d->timeLayoutViewModel->minimumPixelDensity(),
                                              d->timeLayoutViewModel->maximumPixelDensity());
            d->timeLayoutViewModel->setPixelDensity(density);
            const double visibleTicks = viewportWidth / density;
            const double newStart = std::max(0.0, centerTick - visibleTicks / 2.0);
            d->timeViewModel->setStart(newStart);
            expandTimeline(d->windowHandle, newStart + visibleTicks);
        } else {
            d->timeLayoutViewModel->setPixelDensity(std::clamp(DefaultArrangementPixelDensity,
                                                              d->timeLayoutViewModel->minimumPixelDensity(),
                                                              d->timeLayoutViewModel->maximumPixelDensity()));
        }
    }

    double ArrangementPanelInterface::trackListWidth() const {
        Q_D(const ArrangementPanelInterface);
        QVariant width;
        if (d->arrangementView && QMetaObject::invokeMethod(d->arrangementView, "getTrackListWidth", Q_RETURN_ARG(QVariant, width)))
            return width.toDouble();
        return DefaultTrackListWidth;
    }

    void ArrangementPanelInterface::setTrackListWidth(double width) {
        Q_D(const ArrangementPanelInterface);
        if (d->arrangementView)
            QMetaObject::invokeMethod(d->arrangementView, "setTrackListWidth", Q_ARG(QVariant, std::max(0.0, width)));
    }

    void ArrangementPanelInterface::resetTrackListWidth() {
        setTrackListWidth(DefaultTrackListWidth);
    }

    ArrangementPanelInterface::Tool ArrangementPanelInterface::tool() const {
        Q_D(const ArrangementPanelInterface);
        return d->tool;
    }

    void ArrangementPanelInterface::setTool(Tool tool) {
        Q_D(ArrangementPanelInterface);
        if (d->tool != tool) {
            d->tool = tool;
            Q_EMIT toolChanged();
        }
    }

    bool ArrangementPanelInterface::isSnapTemporarilyDisabled() const {
        Q_D(const ArrangementPanelInterface);
        return d->isSnapTemporarilyDisabled;
    }

    void ArrangementPanelInterface::setSnapTemporarilyDisabled(bool disabled) {
        Q_D(ArrangementPanelInterface);
        if (d->isSnapTemporarilyDisabled != disabled) {
            d->isSnapTemporarilyDisabled = disabled;
            d->positionAlignmentManipulator->setTemporarilyDisabled(disabled);
            Q_EMIT snapTemporarilyDisabledChanged();
        }
    }
    bool ArrangementPanelInterface::isMouseTrackingDisabled() const {
        Q_D(const ArrangementPanelInterface);
        return d->isMouseTrackingDisabled;
    }
    void ArrangementPanelInterface::setMouseTrackingDisabled(bool disabled) {
        Q_D(ArrangementPanelInterface);
        if (d->isMouseTrackingDisabled != disabled) {
            d->isMouseTrackingDisabled = disabled;
            Q_EMIT mouseTrackingDisabledChanged();
        }
    }

}

#include "moc_ArrangementPanelInterface.cpp"
