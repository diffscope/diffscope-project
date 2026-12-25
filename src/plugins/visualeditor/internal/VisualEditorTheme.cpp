// SPDX-FileCopyrightText: Team OpenVPI
// SPDX-License-Identifier: LGPL-3.0-or-later

#include "VisualEditorTheme.h"

namespace VisualEditor::Internal {

    static VisualEditorTheme *m_instance = nullptr;

    VisualEditorTheme::VisualEditorTheme(QObject *parent)
        : QObject(parent) {
        Q_ASSERT(!m_instance);
        m_instance = this;
    }

    VisualEditorTheme::~VisualEditorTheme() {
        m_instance = nullptr;
    }

    VisualEditorTheme *VisualEditorTheme::instance() {
        return m_instance;
    }

    void VisualEditorTheme::setClipThumbnailColorChange(const SVS::ColorChange &v) {
        if (m_clipThumbnailColorChange == v) {
            return;
        }
        m_clipThumbnailColorChange = v;
        Q_EMIT clipThumbnailColorChangeChanged();
    }

    void VisualEditorTheme::setClipViewportFillColorChange(const SVS::ColorChange &v) {
        if (m_clipViewportFillColorChange == v) {
            return;
        }
        m_clipViewportFillColorChange = v;
        Q_EMIT clipViewportFillColorChangeChanged();
    }

    void VisualEditorTheme::setClipDropHighlightColor(const QColor &v) {
        if (m_clipDropHighlightColor == v) {
            return;
        }
        m_clipDropHighlightColor = v;
        Q_EMIT clipDropHighlightColorChanged();
    }

    void VisualEditorTheme::setOutsideClipOverlayColor(const QColor &v) {
        if (m_outsideClipOverlayColor == v) {
            return;
        }
        m_outsideClipOverlayColor = v;
        Q_EMIT outsideClipOverlayColorChanged();
    }

    void VisualEditorTheme::setProblemErrorOverlayColor(const QColor &v) {
        if (m_problemErrorOverlayColor == v) {
            return;
        }
        m_problemErrorOverlayColor = v;
        Q_EMIT problemErrorOverlayColorChanged();
    }

    void VisualEditorTheme::setProblemWarningOverlayColor(const QColor &v) {
        if (m_problemWarningOverlayColor == v) {
            return;
        }
        m_problemWarningOverlayColor = v;
        Q_EMIT problemWarningOverlayColorChanged();
    }

    void VisualEditorTheme::setPitchCurveColor(const QColor &v) {
        if (m_pitchCurveColor == v) {
            return;
        }
        m_pitchCurveColor = v;
        Q_EMIT pitchCurveColorChanged();
    }

    void VisualEditorTheme::setPitchOriginalCurveColor(const QColor &v) {
        if (m_pitchOriginalCurveColor == v) {
            return;
        }
        m_pitchOriginalCurveColor = v;
        Q_EMIT pitchOriginalCurveColorChanged();
    }

    void VisualEditorTheme::setPitchPassiveColorChange(const SVS::ColorChange &v) {
        if (m_pitchPassiveColorChange == v) {
            return;
        }
        m_pitchPassiveColorChange = v;
        Q_EMIT pitchPassiveColorChangeChanged();
    }

    void VisualEditorTheme::setParameterActiveCurveColorChange(const SVS::ColorChange &v) {
        if (m_parameterActiveCurveColorChange == v) {
            return;
        }
        m_parameterActiveCurveColorChange = v;
        Q_EMIT parameterActiveCurveColorChangeChanged();
    }

    void VisualEditorTheme::setParameterActiveDimmedCurveColorChange(const SVS::ColorChange &v) {
        if (m_parameterActiveDimmedCurveColorChange == v) {
            return;
        }
        m_parameterActiveDimmedCurveColorChange = v;
        Q_EMIT parameterActiveDimmedCurveColorChangeChanged();
    }

    void VisualEditorTheme::setParameterFinalCurveColor(const QColor &v) {
        if (m_parameterFinalCurveColor == v) {
            return;
        }
        m_parameterFinalCurveColor = v;
        Q_EMIT parameterFinalCurveColorChanged();
    }

    void VisualEditorTheme::setParameterFinalFillColorChange(const SVS::ColorChange &v) {
        if (m_parameterFinalFillColorChange == v) {
            return;
        }
        m_parameterFinalFillColorChange = v;
        Q_EMIT parameterFinalFillColorChangeChanged();
    }

    void VisualEditorTheme::setParameterTransformCurveColor(const QColor &v) {
        if (m_parameterTransformCurveColor == v) {
            return;
        }
        m_parameterTransformCurveColor = v;
        Q_EMIT parameterTransformCurveColorChanged();
    }

    void VisualEditorTheme::setParameterTransformPassiveCurveColor(const QColor &v) {
        if (m_parameterTransformPassiveCurveColor == v) {
            return;
        }
        m_parameterTransformPassiveCurveColor = v;
        Q_EMIT parameterTransformPassiveCurveColorChanged();
    }

    void VisualEditorTheme::setParameterReferenceCurveColor(const QColor &v) {
        if (m_parameterReferenceCurveColor == v) {
            return;
        }
        m_parameterReferenceCurveColor = v;
        Q_EMIT parameterReferenceCurveColorChanged();
    }

    void VisualEditorTheme::setParameterReferenceFillColor(const QColor &v) {
        if (m_parameterReferenceFillColor == v) {
            return;
        }
        m_parameterReferenceFillColor = v;
        Q_EMIT parameterReferenceFillColorChanged();
    }

    void VisualEditorTheme::setParameterValueIndicatorBackgroundColor(const QColor &v) {
        if (m_parameterValueIndicatorBackgroundColor == v) {
            return;
        }
        m_parameterValueIndicatorBackgroundColor = v;
        Q_EMIT parameterValueIndicatorBackgroundColorChanged();
    }

    void VisualEditorTheme::setDynamicMixingFillColorChange(const SVS::ColorChange &v) {
        if (m_dynamicMixingFillColorChange == v) {
            return;
        }
        m_dynamicMixingFillColorChange = v;
        Q_EMIT dynamicMixingFillColorChangeChanged();
    }

    void VisualEditorTheme::setAdditionalTrackHeaderBackgroundColor(const QColor &v) {
        if (m_additionalTrackHeaderBackgroundColor == v) {
            return;
        }
        m_additionalTrackHeaderBackgroundColor = v;
        Q_EMIT additionalTrackHeaderBackgroundColorChanged();
    }

    void VisualEditorTheme::setAdditionalTrackBottomBackgroundColor(const QColor &v) {
        if (m_additionalTrackBottomBackgroundColor == v) {
            return;
        }
        m_additionalTrackBottomBackgroundColor = v;
        Q_EMIT additionalTrackBottomBackgroundColorChanged();
    }

}
