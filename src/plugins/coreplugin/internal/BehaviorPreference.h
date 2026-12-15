// SPDX-FileCopyrightText: Team OpenVPI
// SPDX-License-Identifier: Apache-2.0

#ifndef DIFFSCOPE_COREPLUGIN_BEHAVIORPREFERENCE_H
#define DIFFSCOPE_COREPLUGIN_BEHAVIORPREFERENCE_H

#include <qqmlintegration.h>

#include <QObject>

class QQmlEngine;
class QJSEngine;

namespace Core::Internal {

    class CorePlugin;

    class BehaviorPreferencePrivate;

    class BehaviorPreference : public QObject {
        Q_OBJECT
        QML_ELEMENT
        QML_SINGLETON
        Q_DECLARE_PRIVATE(BehaviorPreference)
        Q_PROPERTY(BehaviorPreference::StartupBehavior startupBehavior READ startupBehavior WRITE setStartupBehavior NOTIFY startupBehaviorChanged)
        Q_PROPERTY(BehaviorPreference::ProjectOpenBehavior projectOpenBehavior READ projectOpenBehavior WRITE setProjectOpenBehavior NOTIFY projectOpenBehaviorChanged)
        Q_PROPERTY(bool useSystemLanguage READ useSystemLanguage WRITE setUseSystemLanguage NOTIFY useSystemLanguageChanged)
        Q_PROPERTY(QString localeName READ localeName WRITE setLocaleName NOTIFY localeNameChanged)
        Q_PROPERTY(BehaviorPreference::CentralCName centralCName READ centralCName WRITE setCentralCName NOTIFY centralCNameChanged)
        Q_PROPERTY(QString fallbackLyricText READ fallbackLyricText WRITE setFallbackLyricText NOTIFY fallbackLyricTextChanged)
        Q_PROPERTY(bool skipParameterResamplingCheck READ skipParameterResamplingCheck WRITE setSkipParameterResamplingCheck NOTIFY skipParameterResamplingCheckChanged)
        Q_PROPERTY(bool moveEditedPitchWithNotes READ moveEditedPitchWithNotes WRITE setMoveEditedPitchWithNotes NOTIFY moveEditedPitchWithNotesChanged)
        Q_PROPERTY(bool hasNotificationSoundAlert READ hasNotificationSoundAlert WRITE setHasNotificationSoundAlert NOTIFY hasNotificationSoundAlertChanged)
        Q_PROPERTY(int notificationAutoHideTimeout READ notificationAutoHideTimeout WRITE setNotificationAutoHideTimeout NOTIFY notificationAutoHideTimeoutChanged)
        Q_PROPERTY(int commandPaletteHistoryCount READ commandPaletteHistoryCount WRITE setCommandPaletteHistoryCount NOTIFY commandPaletteHistoryCountChanged)
        Q_PROPERTY(BehaviorPreference::ProxyOption proxyOption READ proxyOption WRITE setProxyOption NOTIFY proxyOptionChanged)
        Q_PROPERTY(BehaviorPreference::ProxyType proxyType READ proxyType WRITE setProxyType NOTIFY proxyTypeChanged)
        Q_PROPERTY(QString proxyHostname READ proxyHostname WRITE setProxyHostname NOTIFY proxyHostnameChanged)
        Q_PROPERTY(quint16 proxyPort READ proxyPort WRITE setProxyPort NOTIFY proxyPortChanged)
        Q_PROPERTY(bool proxyHasAuthentication READ proxyHasAuthentication WRITE setProxyHasAuthentication NOTIFY proxyHasAuthenticationChanged)
        Q_PROPERTY(QString proxyUsername READ proxyUsername WRITE setProxyUsername NOTIFY proxyUsernameChanged)
        Q_PROPERTY(QString proxyPassword READ proxyPassword WRITE setProxyPassword NOTIFY proxyPasswordChanged)
        Q_PROPERTY(BehaviorPreference::FileOption fileOption READ fileOption WRITE setFileOption NOTIFY fileOptionChanged)
        Q_PROPERTY(bool documentLogEnabled READ documentLogEnabled WRITE setDocumentLogEnabled NOTIFY documentLogEnabledChanged)
        Q_PROPERTY(bool useCustomFont READ useCustomFont WRITE setUseCustomFont NOTIFY useCustomFontChanged)
        Q_PROPERTY(QString fontFamily READ fontFamily WRITE setFontFamily NOTIFY fontFamilyChanged)
        Q_PROPERTY(QString fontStyle READ fontStyle WRITE setFontStyle NOTIFY fontStyleChanged)
        Q_PROPERTY(BehaviorPreference::ProjectWindowTitleBarStyle projectWindowTitleBarStyle READ projectWindowTitleBarStyle WRITE setProjectWindowTitleBarStyle NOTIFY projectWindowTitleBarStyleChanged)
        Q_PROPERTY(BehaviorPreference::UIBehavior uiBehavior READ uiBehavior WRITE setUiBehavior NOTIFY uiBehaviorChanged)
        Q_PROPERTY(BehaviorPreference::GraphicsBehavior graphicsBehavior READ graphicsBehavior WRITE setGraphicsBehavior NOTIFY graphicsBehaviorChanged)
        Q_PROPERTY(bool animationEnabled READ isAnimationEnabled WRITE setAnimationEnabled NOTIFY animationEnabledChanged)
        Q_PROPERTY(double animationSpeedRatio READ animationSpeedRatio WRITE setAnimationSpeedRatio NOTIFY animationSpeedRatioChanged)
        Q_PROPERTY(bool timeIndicatorBackgroundVisible READ timeIndicatorBackgroundVisible WRITE setTimeIndicatorBackgroundVisible NOTIFY timeIndicatorBackgroundVisibleChanged)
        Q_PROPERTY(BehaviorPreference::TimeIndicatorInteractionBehavior timeIndicatorClickAction READ timeIndicatorClickAction WRITE setTimeIndicatorClickAction NOTIFY timeIndicatorClickActionChanged)
        Q_PROPERTY(BehaviorPreference::TimeIndicatorInteractionBehavior timeIndicatorDoubleClickAction READ timeIndicatorDoubleClickAction WRITE setTimeIndicatorDoubleClickAction NOTIFY timeIndicatorDoubleClickActionChanged)
        Q_PROPERTY(BehaviorPreference::TimeIndicatorInteractionBehavior timeIndicatorPressAndHoldAction READ timeIndicatorPressAndHoldAction WRITE setTimeIndicatorPressAndHoldAction NOTIFY timeIndicatorPressAndHoldActionChanged)
        Q_PROPERTY(BehaviorPreference::TimeIndicatorTextFineTuneMode timeIndicatorTextFineTuneMode READ timeIndicatorTextFineTuneMode WRITE setTimeIndicatorTextFineTuneMode NOTIFY timeIndicatorTextFineTuneModeChanged)
        Q_PROPERTY(bool timeIndicatorShowSliderOnHover READ timeIndicatorShowSliderOnHover WRITE setTimeIndicatorShowSliderOnHover NOTIFY timeIndicatorShowSliderOnHoverChanged)

    public:
        ~BehaviorPreference() override;

        static BehaviorPreference *instance();

        static inline BehaviorPreference *create(QQmlEngine *, QJSEngine *) {
            return instance();
        }

        void load();
        void save() const;

        enum StartupBehaviorFlag {
            SB_CreateNewProject = 0x01,
            SB_CloseHomeWindowAfterOpeningProject = 0x02,
            SB_OpenHomeWindowWhenLastProjectClosed = 0x04,
        };
        Q_ENUM(StartupBehaviorFlag)
        Q_DECLARE_FLAGS(StartupBehavior, StartupBehaviorFlag)

        static StartupBehavior startupBehavior();
        static void setStartupBehavior(StartupBehavior startupBehavior);

        enum ProjectOpenBehavior { POB_Ask, POB_NewWindow, POB_CurrentWindow };
        Q_ENUM(ProjectOpenBehavior)
        static ProjectOpenBehavior projectOpenBehavior();
        static void setProjectOpenBehavior(ProjectOpenBehavior behavior);

        static bool useSystemLanguage();
        static void setUseSystemLanguage(bool useSystemLanguage);

        static QString localeName();
        static void setLocaleName(const QString &localeName);

        enum CentralCName {
            CCN_C3 = 3,
            CCN_C4 = 4,
            CCN_C5 = 5,
        };
        Q_ENUM(CentralCName)

        static CentralCName centralCName();
        static void setCentralCName(CentralCName centralCName);

        static QString fallbackLyricText();
        static void setFallbackLyricText(const QString &fallbackLyricText);

        static int shortNoteThreshold();
        static void setShortNoteThreshold(int threshold);
        static int shortGapThreshold();
        static void setShortGapThreshold(int threshold);

        static bool skipParameterResamplingCheck();
        static void setSkipParameterResamplingCheck(bool skipParameterResamplingCheck);
        static bool moveEditedPitchWithNotes();
        static void setMoveEditedPitchWithNotes(bool moveEditedPitchWithNotes);

        static bool hasNotificationSoundAlert();
        static void setHasNotificationSoundAlert(bool hasNotificationSoundAlert);

        static int notificationAutoHideTimeout();
        static void setNotificationAutoHideTimeout(int notificationAutoHideTimeout);

        static int commandPaletteHistoryCount();
        static void setCommandPaletteHistoryCount(int commandPaletteHistoryCount);

        enum ProxyOption {
            PO_None,
            PO_System,
            PO_Manual,
        };
        Q_ENUM(ProxyOption)

        static ProxyOption proxyOption();
        static void setProxyOption(ProxyOption proxyOption);

        enum ProxyType {
            PT_Socks5,
            PT_Http,
        };
        Q_ENUM(ProxyType)

        static ProxyType proxyType();
        static void setProxyType(ProxyType proxyType);

        static QString proxyHostname();
        static void setProxyHostname(const QString &proxyHostname);

        static quint16 proxyPort();
        static void setProxyPort(quint16 proxyPort);

        static bool proxyHasAuthentication();
        static void setProxyHasAuthentication(bool proxyHasAuthentication);

        static QString proxyUsername();
        static void setProxyUsername(const QString &proxyUsername);

        static QString proxyPassword();
        static void setProxyPassword(const QString &proxyPassword);

        enum FileOptionFlag {
            FO_LockOpenedFiles = 0x01,
            FO_CheckForExternalChangedOnSave = 0x02,
            FO_Compress = 0x04,
        };
        Q_ENUM(FileOptionFlag)
        Q_DECLARE_FLAGS(FileOption, FileOptionFlag)
        static FileOption fileOption();
        static void setFileOption(FileOption fileOption);

        static bool documentLogEnabled();
        static void setDocumentLogEnabled(bool documentLogEnabled);

        static bool useCustomFont();
        static void setUseCustomFont(bool useCustomFont);

        static QString fontFamily();
        static void setFontFamily(const QString &fontFamily);

        static QString fontStyle();
        static void setFontStyle(const QString &fontStyle);

        enum ProjectWindowTitleBarStyle {
            TS_Windows,
            TS_MacOS,
            TS_Simple,
        };
        Q_ENUM(ProjectWindowTitleBarStyle)

        static ProjectWindowTitleBarStyle projectWindowTitleBarStyle();
        static void setProjectWindowTitleBarStyle(ProjectWindowTitleBarStyle projectWindowTitleBarStyle);

        enum UIBehaviorFlag {
            UB_Frameless = 0x01,
            UB_MergeMenuAndTitleBar = 0x02,
            UB_FullPath = 0x04,
            UB_UseLeftSystemButton = 0x08,
            UB_DisableGlobalMenu = 0x10,
        };
        Q_ENUM(UIBehaviorFlag)
        Q_DECLARE_FLAGS(UIBehavior, UIBehaviorFlag)

        static UIBehavior uiBehavior();
        static void setUiBehavior(UIBehavior uiBehavior);

        enum GraphicsBehaviorFlag {
            GB_Hardware = 0x01,
            GB_Antialiasing = 0x02,
        };
        Q_ENUM(GraphicsBehaviorFlag)
        Q_DECLARE_FLAGS(GraphicsBehavior, GraphicsBehaviorFlag)

        static GraphicsBehavior graphicsBehavior();
        static void setGraphicsBehavior(GraphicsBehavior graphicsBehavior);

        static bool isAnimationEnabled();
        static void setAnimationEnabled(bool animationEnabled);

        static double animationSpeedRatio();
        static void setAnimationSpeedRatio(double animationSpeedRatio);

        enum TimeIndicatorInteractionBehavior {
            TIIB_ToggleFormat,
            TIIB_ShowGoTo,
            TIIB_ShowQuickJump,
        };
        Q_ENUM(TimeIndicatorInteractionBehavior)

        enum TimeIndicatorTextFineTuneMode {
            TITFTM_None,
            TITFTM_TabularFiguresFontFeature,
            TITFTM_LayoutSimulation,
        };
        Q_ENUM(TimeIndicatorTextFineTuneMode)

        static bool timeIndicatorBackgroundVisible();
        static void setTimeIndicatorBackgroundVisible(bool timeIndicatorBackgroundVisible);

        static TimeIndicatorInteractionBehavior timeIndicatorClickAction();
        static void setTimeIndicatorClickAction(TimeIndicatorInteractionBehavior timeIndicatorClickAction);

        static TimeIndicatorInteractionBehavior timeIndicatorDoubleClickAction();
        static void setTimeIndicatorDoubleClickAction(TimeIndicatorInteractionBehavior timeIndicatorDoubleClickAction);

        static TimeIndicatorInteractionBehavior timeIndicatorPressAndHoldAction();
        static void setTimeIndicatorPressAndHoldAction(TimeIndicatorInteractionBehavior timeIndicatorPressAndHoldAction);

        static TimeIndicatorTextFineTuneMode timeIndicatorTextFineTuneMode();
        static void setTimeIndicatorTextFineTuneMode(TimeIndicatorTextFineTuneMode timeIndicatorTextFineTuneMode);

        static bool timeIndicatorShowSliderOnHover();
        static void setTimeIndicatorShowSliderOnHover(bool timeIndicatorShowSliderOnHover);

    Q_SIGNALS:
        void startupBehaviorChanged();
        void projectOpenBehaviorChanged();
        void useSystemLanguageChanged();
        void localeNameChanged();
        void centralCNameChanged();
        void fallbackLyricTextChanged();
        void shortNoteThresholdChanged();
        void shortGapThresholdChanged();
        void skipParameterResamplingCheckChanged();
        void moveEditedPitchWithNotesChanged();
        void hasNotificationSoundAlertChanged();
        void notificationAutoHideTimeoutChanged();
        void commandPaletteHistoryCountChanged();
        void proxyOptionChanged();
        void proxyTypeChanged();
        void proxyHostnameChanged();
        void proxyPortChanged();
        void proxyHasAuthenticationChanged();
        void proxyUsernameChanged();
        void proxyPasswordChanged();
        void fileOptionChanged();
        void documentLogEnabledChanged();
        void useCustomFontChanged();
        void fontFamilyChanged();
        void fontStyleChanged();
        void projectWindowTitleBarStyleChanged();
        void uiBehaviorChanged();
        void graphicsBehaviorChanged();
        void animationEnabledChanged();
        void animationSpeedRatioChanged();
        void timeIndicatorBackgroundVisibleChanged();
        void timeIndicatorClickActionChanged();
        void timeIndicatorDoubleClickActionChanged();
        void timeIndicatorPressAndHoldActionChanged();
        void timeIndicatorTextFineTuneModeChanged();
        void timeIndicatorShowSliderOnHoverChanged();

        void commandPaletteClearHistoryRequested();

    private:
        friend class CorePlugin;
        explicit BehaviorPreference(QObject *parent = nullptr);
        QScopedPointer<BehaviorPreferencePrivate> d_ptr;
    };

}

Q_DECLARE_OPERATORS_FOR_FLAGS(Core::Internal::BehaviorPreference::StartupBehavior)
Q_DECLARE_OPERATORS_FOR_FLAGS(Core::Internal::BehaviorPreference::UIBehavior)
Q_DECLARE_OPERATORS_FOR_FLAGS(Core::Internal::BehaviorPreference::GraphicsBehavior)
Q_DECLARE_OPERATORS_FOR_FLAGS(Core::Internal::BehaviorPreference::FileOption)

#endif //DIFFSCOPE_COREPLUGIN_BEHAVIORPREFERENCE_H
