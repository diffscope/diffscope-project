// SPDX-FileCopyrightText: Team OpenVPI
// SPDX-License-Identifier: LGPL-3.0-or-later

#ifndef DIFFSCOPE_VISUAL_EDITOR_ARRANGEMENTADDON_H
#define DIFFSCOPE_VISUAL_EDITOR_ARRANGEMENTADDON_H

#include <QVariant>

#include <CoreApi/windowinterface.h>

namespace VisualEditor {
    class AdditionalTrackLoader;
    class ArrangementPanelInterface;
    class PianoRollPanelInterface;
}

namespace VisualEditor::Internal {

    class ArrangementAddOn : public Core::WindowInterfaceAddOn {
        Q_OBJECT
        Q_PROPERTY(ArrangementPanelInterface *arrangementPanelInterface READ arrangementPanelInterface CONSTANT)
        Q_PROPERTY(PianoRollPanelInterface *pianoRollPanelInterface READ pianoRollPanelInterface CONSTANT)
        Q_PROPERTY(VisualEditor::AdditionalTrackLoader *additionalTrackLoader READ additionalTrackLoader CONSTANT)
        Q_PROPERTY(bool altPressed READ altPressed NOTIFY altPressedChanged)
        Q_PROPERTY(QVariant selectToolIcon READ selectToolIcon NOTIFY altPressedChanged)
    public:
        explicit ArrangementAddOn(QObject *parent = nullptr);
        ~ArrangementAddOn() override;

        void initialize() override;
        void extensionsInitialized() override;
        bool delayedInitialize() override;

        ArrangementPanelInterface *arrangementPanelInterface() const;

        PianoRollPanelInterface *pianoRollPanelInterface() const;

        VisualEditor::AdditionalTrackLoader *additionalTrackLoader() const;

        bool eventFilter(QObject *watched, QEvent *event) override;

        bool altPressed() const;

        QVariant selectToolIcon() const;

    Q_SIGNALS:
        void altPressedChanged();

    private:
        AdditionalTrackLoader *m_additionalTrackLoader{};
        bool m_altPressed{};

    };

}

#endif //DIFFSCOPE_VISUAL_EDITOR_ARRANGEMENTADDON_H
