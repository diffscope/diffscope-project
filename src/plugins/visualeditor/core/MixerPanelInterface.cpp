// SPDX-FileCopyrightText: Team OpenVPI
// SPDX-License-Identifier: LGPL-3.0-or-later

#include "MixerPanelInterface.h"
#include "MixerPanelInterface_p.h"

#include <algorithm>

#include <QEventLoop>
#include <QImage>
#include <QQmlComponent>
#include <QQuickItem>
#include <QQuickItemGrabResult>
#include <QVariant>

#include <SVSCraftQuick/DockingContext.h>
#include <SVSCraftQuick/DockingPanel.h>
#include <CoreApi/runtimeinterface.h>

#include <ScopicFlowCore/ScrollBehaviorViewModel.h>
#include <ScopicFlowCore/TrackListInteractionController.h>
#include <ScopicFlowCore/TrackListLayoutViewModel.h>

#include <dspxmodelORM/Model.h>
#include <dspxmodelORM/Track.h>
#include <dspxmodelORM/TrackList.h>

#include <coreplugin/ProjectWindowInterface.h>
#include <dspxproject/Document.h>
#include <dspxproject/ProjectDocumentContext.h>

#include <visualeditor/ProjectViewModelContext.h>
#include <visualeditor/internal/MixerAddOn.h>
#include <visualeditor/internal/EditorPreference.h>

namespace VisualEditor {

    namespace {

        constexpr auto MixerPanelKey = "org.diffscope.visualeditor.panel.mixer";
        constexpr double MixerTrackWidth = 128.0;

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

    static sflow::ScrollBehaviorViewModel::ScrollTypes getScrollTypes(MixerPanelInterface::Tool tool) {
        if (tool == MixerPanelInterface::HandTool) {
            return sflow::ScrollBehaviorViewModel::Wheel | sflow::ScrollBehaviorViewModel::Pinch | sflow::ScrollBehaviorViewModel::MiddleButton | sflow::ScrollBehaviorViewModel::LeftButton;
        }
        return sflow::ScrollBehaviorViewModel::Wheel | sflow::ScrollBehaviorViewModel::Pinch | sflow::ScrollBehaviorViewModel::MiddleButton;
    }

    void MixerPanelInterfacePrivate::bindScrollBehaviorViewModel() const {
        Q_Q(const MixerPanelInterface);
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
        QObject::connect(q, &MixerPanelInterface::toolChanged, scrollBehaviorViewModel, [=, this] {
            scrollBehaviorViewModel->setScrollTypes(getScrollTypes(tool));
        });
    }

    MixerPanelInterface::MixerPanelInterface(Internal::MixerAddOn *addOn, Core::ProjectWindowInterface *windowHandle) : QObject(windowHandle), d_ptr(new MixerPanelInterfacePrivate) {
        Q_D(MixerPanelInterface);
        Q_ASSERT(windowHandle->getObjects(staticMetaObject.className()).isEmpty());
        windowHandle->addObject(staticMetaObject.className(), this);
        d->q_ptr = this;
        d->windowHandle = windowHandle;
        d->addon = addOn;

        d->trackListLayoutViewModel = new sflow::TrackListLayoutViewModel(this);
        d->masterTrackListLayoutViewModel = new sflow::TrackListLayoutViewModel(this);
        d->scrollBehaviorViewModel = new sflow::ScrollBehaviorViewModel(this);
        d->trackListInteractionController = ProjectViewModelContext::of(d->windowHandle)->createAndBindTrackListInteractionController(this);
        d->masterTrackListInteractionController = ProjectViewModelContext::of(d->windowHandle)->createAndBindTrackListInteractionControllerOfMaster(this);

        QQmlComponent component(Core::RuntimeInterface::qmlEngine(), "DiffScope.VisualEditor", "MixerView");
        if (component.isError()) {
            qFatal() << component.errorString();
        }
        auto o = component.createWithInitialProperties({
            {"addOn", QVariant::fromValue(d->addon)},
            {"mixerPanelInterface", QVariant::fromValue(this)}
        });
        if (!o) {
            qFatal() << component.errorString();
        }
        d->mixerView = qobject_cast<QQuickItem *>(o);
        if (!d->mixerView) {
            qFatal("MixerView in DiffScope.VisualEditor is not QQuickItem");
        }
        o->setParent(this);

        d->bindScrollBehaviorViewModel();
    }

    MixerPanelInterface::~MixerPanelInterface() = default;

    MixerPanelInterface *MixerPanelInterface::of(const Core::ProjectWindowInterface *windowHandle) {
        return qobject_cast<MixerPanelInterface *>(windowHandle->getFirstObject(staticMetaObject.className()));
    }

    Core::ProjectWindowInterface *MixerPanelInterface::windowHandle() const {
        Q_D(const MixerPanelInterface);
        return d->windowHandle;
    }

    sflow::TrackListLayoutViewModel *MixerPanelInterface::trackListLayoutViewModel() const {
        Q_D(const MixerPanelInterface);
        return d->trackListLayoutViewModel;
    }

    sflow::TrackListLayoutViewModel *MixerPanelInterface::masterTrackListLayoutViewModel() const {
        Q_D(const MixerPanelInterface);
        return d->masterTrackListLayoutViewModel;
    }

    sflow::ScrollBehaviorViewModel *MixerPanelInterface::scrollBehaviorViewModel() const {
        Q_D(const MixerPanelInterface);
        return d->scrollBehaviorViewModel;
    }

    sflow::TrackListInteractionController *MixerPanelInterface::trackListInteractionController() const {
        Q_D(const MixerPanelInterface);
        return d->trackListInteractionController;
    }

    sflow::TrackListInteractionController *MixerPanelInterface::masterTrackListInteractionController() const {
        Q_D(const MixerPanelInterface);
        return d->masterTrackListInteractionController;
    }

    QQuickItem *MixerPanelInterface::mixerView() const {
        Q_D(const MixerPanelInterface);
        return d->mixerView;
    }

    MixerPanelInterface::Tool MixerPanelInterface::tool() const {
        Q_D(const MixerPanelInterface);
        return d->tool;
    }

    void MixerPanelInterface::setTool(Tool tool) {
        Q_D(MixerPanelInterface);
        if (d->tool != tool) {
            d->tool = tool;
            Q_EMIT toolChanged();
        }
    }

    bool MixerPanelInterface::isShownInWorkspace() const {
        Q_D(const MixerPanelInterface);
        auto *context = d->windowHandle->getFirstObject<SVS::DockingContext>();
        auto *panel = context ? context->panel(QString::fromLatin1(MixerPanelKey)) : nullptr;
        return panel && panel->isShown();
    }

    bool MixerPanelInterface::isActiveInWorkspace() const {
        Q_D(const MixerPanelInterface);
        auto *context = d->windowHandle->getFirstObject<SVS::DockingContext>();
        auto *panel = context ? context->panel(QString::fromLatin1(MixerPanelKey)) : nullptr;
        return panel && panel->isActive();
    }

    QImage MixerPanelInterface::grabScreenshot() const {
        return grabQuickItem(mixerView());
    }

    MixerViewport MixerPanelInterface::viewport() const {
        Q_D(const MixerPanelInterface);
        MixerViewport result;
        auto *area = d->mixerView->property("centerEditArea").value<QQuickItem *>();
        result.viewportWidth = area ? std::max(0.0, area->width()) : 0.0;
        result.viewportHeight = area ? std::max(0.0, area->height()) : 0.0;
        result.contentWidth = area ? std::max(0.0, area->property("contentWidth").toDouble()) : 0.0;
        result.scrollOffset = std::max(0.0, d->trackListLayoutViewModel->viewportOffset());
        const auto tracks = d->windowHandle->projectDocumentContext()->document()->model()->tracks()->items();
        for (qsizetype i = 0; i < tracks.size(); ++i) {
            const double left = i * MixerTrackWidth - result.scrollOffset;
            if (left < result.viewportWidth && left + MixerTrackWidth > 0)
                result.visibleTracks.append(tracks.at(i));
        }
        return result;
    }

    void MixerPanelInterface::setViewport(const MixerViewportOptions &options) {
        Q_D(const MixerPanelInterface);
        if (!options.scrollOffset)
            return;
        auto *area = d->mixerView->property("centerEditArea").value<QQuickItem *>();
        const double viewportWidth = area ? std::max(0.0, area->width()) : 0.0;
        const double contentWidth = area ? std::max(0.0, area->property("contentWidth").toDouble()) : 0.0;
        const double maximum = std::max(0.0, contentWidth - viewportWidth);
        d->trackListLayoutViewModel->setViewportOffset(std::clamp(*options.scrollOffset, 0.0, maximum));
    }

    bool MixerPanelInterface::scrollToTrack(dspx::Track *track) {
        Q_D(const MixerPanelInterface);
        auto *area = d->mixerView->property("centerEditArea").value<QQuickItem *>();
        const double viewportWidth = area ? std::max(0.0, area->width()) : 0.0;
        if (viewportWidth <= 0)
            return false;
        const auto tracks = d->windowHandle->projectDocumentContext()->document()->model()->tracks()->items();
        const int index = tracks.indexOf(track);
        if (index < 0)
            return false;
        const double offset = d->trackListLayoutViewModel->viewportOffset();
        const double left = index * MixerTrackWidth - offset;
        const double right = left + MixerTrackWidth;
        const bool intersects = left < viewportWidth && right > 0;
        const bool fullyVisible = left >= 0 && right <= viewportWidth;
        const double delta = intersects && fullyVisible ? 0.0 : (left + right - viewportWidth) / 2.0;
        const double contentWidth = area ? std::max(0.0, area->property("contentWidth").toDouble()) : 0.0;
        const double maximum = std::max(0.0, contentWidth - viewportWidth);
        d->trackListLayoutViewModel->setViewportOffset(std::clamp(offset + delta, 0.0, maximum));
        return true;
    }

}

#include "moc_MixerPanelInterface.cpp"
