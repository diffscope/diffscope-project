// SPDX-FileCopyrightText: Team OpenVPI
// SPDX-License-Identifier: LGPL-3.0-or-later

#ifndef DIFFSCOPE_VISUALEDITOR_VISUALEDITORTHEME_H
#define DIFFSCOPE_VISUALEDITOR_VISUALEDITORTHEME_H

#include <QColor>
#include <QObject>
#include <qqmlintegration.h>

#include <SVSCraftGui/ColorChange.h>

class QJSEngine;
class QQmlEngine;

namespace VisualEditor::Internal {

    class VisualEditorPlugin;

    class VisualEditorTheme : public QObject {
        Q_OBJECT
        QML_ELEMENT
        QML_SINGLETON
        Q_PROPERTY(SVS::ColorChange clipThumbnailColorChange READ clipThumbnailColorChange WRITE setClipThumbnailColorChange NOTIFY clipThumbnailColorChangeChanged)
        Q_PROPERTY(SVS::ColorChange clipViewportFillColorChange READ clipViewportFillColorChange WRITE setClipViewportFillColorChange NOTIFY clipViewportFillColorChangeChanged)
        Q_PROPERTY(QColor clipDropHighlightColor READ clipDropHighlightColor WRITE setClipDropHighlightColor NOTIFY clipDropHighlightColorChanged)
        Q_PROPERTY(QColor outsideClipOverlayColor READ outsideClipOverlayColor WRITE setOutsideClipOverlayColor NOTIFY outsideClipOverlayColorChanged)
        Q_PROPERTY(QColor problemErrorOverlayColor READ problemErrorOverlayColor WRITE setProblemErrorOverlayColor NOTIFY problemErrorOverlayColorChanged)
        Q_PROPERTY(QColor problemWarningOverlayColor READ problemWarningOverlayColor WRITE setProblemWarningOverlayColor NOTIFY problemWarningOverlayColorChanged)
        Q_PROPERTY(QColor pitchCurveColor READ pitchCurveColor WRITE setPitchCurveColor NOTIFY pitchCurveColorChanged)
        Q_PROPERTY(QColor pitchOriginalCurveColor READ pitchOriginalCurveColor WRITE setPitchOriginalCurveColor NOTIFY pitchOriginalCurveColorChanged)
        Q_PROPERTY(SVS::ColorChange pitchPassiveColorChange READ pitchPassiveColorChange WRITE setPitchPassiveColorChange NOTIFY pitchPassiveColorChangeChanged)
        Q_PROPERTY(SVS::ColorChange parameterActiveCurveColorChange READ parameterActiveCurveColorChange WRITE setParameterActiveCurveColorChange NOTIFY parameterActiveCurveColorChangeChanged)
        Q_PROPERTY(SVS::ColorChange parameterActiveDimmedCurveColorChange READ parameterActiveDimmedCurveColorChange WRITE setParameterActiveDimmedCurveColorChange NOTIFY parameterActiveDimmedCurveColorChangeChanged)
        Q_PROPERTY(QColor parameterFinalCurveColor READ parameterFinalCurveColor WRITE setParameterFinalCurveColor NOTIFY parameterFinalCurveColorChanged)
        Q_PROPERTY(SVS::ColorChange parameterFinalFillColorChange READ parameterFinalFillColorChange WRITE setParameterFinalFillColorChange NOTIFY parameterFinalFillColorChangeChanged)
        Q_PROPERTY(QColor parameterTransformCurveColor READ parameterTransformCurveColor WRITE setParameterTransformCurveColor NOTIFY parameterTransformCurveColorChanged)
        Q_PROPERTY(QColor parameterTransformPassiveCurveColor READ parameterTransformPassiveCurveColor WRITE setParameterTransformPassiveCurveColor NOTIFY parameterTransformPassiveCurveColorChanged)
        Q_PROPERTY(QColor parameterReferenceCurveColor READ parameterReferenceCurveColor WRITE setParameterReferenceCurveColor NOTIFY parameterReferenceCurveColorChanged)
        Q_PROPERTY(QColor parameterReferenceFillColor READ parameterReferenceFillColor WRITE setParameterReferenceFillColor NOTIFY parameterReferenceFillColorChanged)
        Q_PROPERTY(QColor parameterValueIndicatorBackgroundColor READ parameterValueIndicatorBackgroundColor WRITE setParameterValueIndicatorBackgroundColor NOTIFY parameterValueIndicatorBackgroundColorChanged)
        Q_PROPERTY(SVS::ColorChange dynamicMixingFillColorChange READ dynamicMixingFillColorChange WRITE setDynamicMixingFillColorChange NOTIFY dynamicMixingFillColorChangeChanged)
        Q_PROPERTY(QColor additionalTrackHeaderBackgroundColor READ additionalTrackHeaderBackgroundColor WRITE setAdditionalTrackHeaderBackgroundColor NOTIFY additionalTrackHeaderBackgroundColorChanged)
        Q_PROPERTY(QColor additionalTrackBottomBackgroundColor READ additionalTrackBottomBackgroundColor WRITE setAdditionalTrackBottomBackgroundColor NOTIFY additionalTrackBottomBackgroundColorChanged)
    public:
        static VisualEditorTheme *instance();
        static inline VisualEditorTheme *create(QQmlEngine *, QJSEngine *) { return instance(); }

        SVS::ColorChange clipThumbnailColorChange() const { return m_clipThumbnailColorChange; }
        void setClipThumbnailColorChange(const SVS::ColorChange &v);

        SVS::ColorChange clipViewportFillColorChange() const { return m_clipViewportFillColorChange; }
        void setClipViewportFillColorChange(const SVS::ColorChange &v);

        QColor clipDropHighlightColor() const { return m_clipDropHighlightColor; }
        void setClipDropHighlightColor(const QColor &v);

        QColor outsideClipOverlayColor() const { return m_outsideClipOverlayColor; }
        void setOutsideClipOverlayColor(const QColor &v);

        QColor problemErrorOverlayColor() const { return m_problemErrorOverlayColor; }
        void setProblemErrorOverlayColor(const QColor &v);

        QColor problemWarningOverlayColor() const { return m_problemWarningOverlayColor; }
        void setProblemWarningOverlayColor(const QColor &v);

        QColor pitchCurveColor() const { return m_pitchCurveColor; }
        void setPitchCurveColor(const QColor &v);

        QColor pitchOriginalCurveColor() const { return m_pitchOriginalCurveColor; }
        void setPitchOriginalCurveColor(const QColor &v);

        SVS::ColorChange pitchPassiveColorChange() const { return m_pitchPassiveColorChange; }
        void setPitchPassiveColorChange(const SVS::ColorChange &v);

        SVS::ColorChange parameterActiveCurveColorChange() const { return m_parameterActiveCurveColorChange; }
        void setParameterActiveCurveColorChange(const SVS::ColorChange &v);

        SVS::ColorChange parameterActiveDimmedCurveColorChange() const { return m_parameterActiveDimmedCurveColorChange; }
        void setParameterActiveDimmedCurveColorChange(const SVS::ColorChange &v);

        QColor parameterFinalCurveColor() const { return m_parameterFinalCurveColor; }
        void setParameterFinalCurveColor(const QColor &v);

        SVS::ColorChange parameterFinalFillColorChange() const { return m_parameterFinalFillColorChange; }
        void setParameterFinalFillColorChange(const SVS::ColorChange &v);

        QColor parameterTransformCurveColor() const { return m_parameterTransformCurveColor; }
        void setParameterTransformCurveColor(const QColor &v);

        QColor parameterTransformPassiveCurveColor() const { return m_parameterTransformPassiveCurveColor; }
        void setParameterTransformPassiveCurveColor(const QColor &v);

        QColor parameterReferenceCurveColor() const { return m_parameterReferenceCurveColor; }
        void setParameterReferenceCurveColor(const QColor &v);

        QColor parameterReferenceFillColor() const { return m_parameterReferenceFillColor; }
        void setParameterReferenceFillColor(const QColor &v);

        QColor parameterValueIndicatorBackgroundColor() const { return m_parameterValueIndicatorBackgroundColor; }
        void setParameterValueIndicatorBackgroundColor(const QColor &v);

        SVS::ColorChange dynamicMixingFillColorChange() const { return m_dynamicMixingFillColorChange; }
        void setDynamicMixingFillColorChange(const SVS::ColorChange &v);

        QColor additionalTrackHeaderBackgroundColor() const { return m_additionalTrackHeaderBackgroundColor; }
        void setAdditionalTrackHeaderBackgroundColor(const QColor &v);

        QColor additionalTrackBottomBackgroundColor() const { return m_additionalTrackBottomBackgroundColor; }
        void setAdditionalTrackBottomBackgroundColor(const QColor &v);

    Q_SIGNALS:
        void clipThumbnailColorChangeChanged();
        void clipViewportFillColorChangeChanged();
        void clipDropHighlightColorChanged();
        void outsideClipOverlayColorChanged();
        void problemErrorOverlayColorChanged();
        void problemWarningOverlayColorChanged();
        void pitchCurveColorChanged();
        void pitchOriginalCurveColorChanged();
        void pitchPassiveColorChangeChanged();
        void parameterActiveCurveColorChangeChanged();
        void parameterActiveDimmedCurveColorChangeChanged();
        void parameterFinalCurveColorChanged();
        void parameterFinalFillColorChangeChanged();
        void parameterTransformCurveColorChanged();
        void parameterTransformPassiveCurveColorChanged();
        void parameterReferenceCurveColorChanged();
        void parameterReferenceFillColorChanged();
        void parameterValueIndicatorBackgroundColorChanged();
        void dynamicMixingFillColorChangeChanged();
        void additionalTrackHeaderBackgroundColorChanged();
        void additionalTrackBottomBackgroundColorChanged();

    private:
        explicit VisualEditorTheme(QObject *parent = nullptr);
        ~VisualEditorTheme() override;

        friend class VisualEditorPlugin;

        SVS::ColorChange m_clipThumbnailColorChange{SVS::TopBlendColorFilter{QColor::fromRgb(0xfcfcfc)}};
        SVS::ColorChange m_clipViewportFillColorChange{SVS::AlphaColorFilter{0.25}};
        QColor m_clipDropHighlightColor{QColor::fromRgba(0x80313235)};
        QColor m_outsideClipOverlayColor{QColor::fromRgba(0x80212124)};
        QColor m_problemErrorOverlayColor{QColor::fromRgba(0x20cc4455)};
        QColor m_problemWarningOverlayColor{QColor::fromRgba(0x20cb8743)};
        QColor m_pitchCurveColor{QColor::fromRgb(0xdadada)};
        QColor m_pitchOriginalCurveColor{QColor::fromRgba(0xa0dadada)};
        SVS::ColorChange m_pitchPassiveColorChange{SVS::AlphaColorFilter{0.5}};
        SVS::ColorChange m_parameterActiveCurveColorChange{};
        SVS::ColorChange m_parameterActiveDimmedCurveColorChange{SVS::AlphaColorFilter{0.667}};
        QColor m_parameterFinalCurveColor{QColor::fromRgba(0xa0dadada)};
        SVS::ColorChange m_parameterFinalFillColorChange{SVS::AlphaColorFilter{0.125}};
        QColor m_parameterTransformCurveColor{QColor::fromRgba(0xcfdadada)};
        QColor m_parameterTransformPassiveCurveColor{QColor::fromRgba(0x68dadada)};
        QColor m_parameterReferenceCurveColor{QColor::fromRgba(0x60dadada)};
        QColor m_parameterReferenceFillColor{QColor::fromRgba(0x20dadada)};
        QColor m_parameterValueIndicatorBackgroundColor{QColor::fromRgba(0x80212124)};
        SVS::ColorChange m_dynamicMixingFillColorChange{SVS::AlphaColorFilter{0.25}};
        QColor m_additionalTrackHeaderBackgroundColor{QColor::fromRgb(0x212124)};
        QColor m_additionalTrackBottomBackgroundColor{QColor::fromRgb(0x212124)};
    };

}

#endif // DIFFSCOPE_VISUALEDITOR_VISUALEDITORTHEME_H
