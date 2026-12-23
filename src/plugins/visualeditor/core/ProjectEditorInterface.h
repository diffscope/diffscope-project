// SPDX-FileCopyrightText: Team OpenVPI
// SPDX-License-Identifier: LGPL-3.0-or-later

#ifndef DIFFSCOPE_VISUALEDITOR_PROJECTEDITORINTERFACE_H
#define DIFFSCOPE_VISUALEDITOR_PROJECTEDITORINTERFACE_H

#include <optional>

#include <CoreApi/windowinterface.h>

#include <visualeditor/visualeditorglobal.h>

namespace Core {
    class ProjectWindowInterface;
}

namespace VisualEditor {

    class ArrangementPanelInterface;
    class MixerPanelInterface;
    class PianoRollPanelInterface;

    class VISUAL_EDITOR_EXPORT ProjectEditorInterface : public Core::WindowInterfaceAddOn {
        Q_OBJECT
        Q_PROPERTY(ActiveEditingArea activeEditingArea READ activeEditingArea WRITE setActiveEditingArea NOTIFY activeEditingAreaChanged)
    public:
        explicit ProjectEditorInterface(QObject *parent = nullptr);
        ~ProjectEditorInterface() override;

        static ProjectEditorInterface *of(const Core::ProjectWindowInterface *windowHandle);

        void initialize() override;
        void extensionsInitialized() override;
        bool delayedInitialize() override;

        ArrangementPanelInterface *arrangementPanelInterface() const;
        PianoRollPanelInterface *pianoRollPanelInterface() const;
        MixerPanelInterface *mixerPanelInterface() const;

        enum ActiveEditingArea {
            Arrangement,
            PianoRoll,
            Mixer,
        };
        Q_ENUM(ActiveEditingArea)
        ActiveEditingArea activeEditingArea() const;
        void setActiveEditingArea(ActiveEditingArea area);
        void revealInArrangement(std::optional<double> tick, double tickLength, int trackIndex);
        void revealInPianoRoll(double tick, double tickLength, std::optional<double> key = {}, double keyLength = 0);

    Q_SIGNALS:
        void activeEditingAreaChanged();

    private:
        QObject *m_actionsObject{};
        ActiveEditingArea m_activeEditingArea{Arrangement};
    };

}

#endif // DIFFSCOPE_VISUALEDITOR_PROJECTEDITORINTERFACE_H
