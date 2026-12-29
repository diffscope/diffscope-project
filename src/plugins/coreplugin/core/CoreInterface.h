// SPDX-FileCopyrightText: Team OpenVPI
// SPDX-License-Identifier: Apache-2.0

#ifndef DIFFSCOPE_COREPLUGIN_COREINTERFACE_H
#define DIFFSCOPE_COREPLUGIN_COREINTERFACE_H

#include <QList>
#include <QObject>
#include <qqmlintegration.h>

#include <CoreApi/coreinterfacebase.h>

#include <SVSCraftCore/SVSCraftNamespace.h>

#include <dspxproject/NoteMove.h>

#include <coreplugin/coreglobal.h>

class QQmlEngine;
class QJSEngine;
class QWindow;

namespace ColorScheme {
    class ColorSchemeManager;
}

namespace DspxProject {
    class CheckerRegistry;
    class Document;
    class DocumentPersistenceHookRegistry;
    class ProjectLifecycleScenario;
}

namespace QAK {
    class ActionRegistry;
    class ActionContext;
}

namespace SingerCatalog {
    class DefaultLyricManager;
    class SingerRegistry;
}

namespace Notifications {
    class NotificationMessage;
    class NotificationModel;
}

namespace Core {

    namespace Internal {
        class CorePlugin;
    }

    class ClavierColorSchema;
    class FileOpenDispatcher;
    class ProjectWindowInterface;
    class PropertyEditorManager;
    class TrackColorSchema;
    class MixedSingerPresets;

    using NoteMove = DspxProject::NoteMove;
    using NoteMoveMode = DspxProject::NoteMoveMode;
    using NoteMoveResult = DspxProject::NoteMoveResult;

    enum class NotePitchFollowMode {
        Auto,
        Follow,
        DoNotFollow,
    };

    class CoreInterfacePrivate;

    class CORE_EXPORT CoreInterface : public CoreInterfaceBase {
        Q_OBJECT
        QML_ELEMENT
        QML_SINGLETON
        Q_DECLARE_PRIVATE(CoreInterface)
        Q_PROPERTY(QAK::ActionRegistry *actionRegistry READ actionRegistry CONSTANT)
        Q_PROPERTY(QAK::ActionContext *actionContext READ actionContext CONSTANT)
        Q_PROPERTY(ColorScheme::ColorSchemeManager *colorSchemeManager READ colorSchemeManager CONSTANT)
        Q_PROPERTY(TrackColorSchema *trackColorSchema READ trackColorSchema CONSTANT)
        Q_PROPERTY(ClavierColorSchema *clavierColorSchema READ clavierColorSchema CONSTANT)
        Q_PROPERTY(SingerCatalog::DefaultLyricManager *defaultLyricManager READ defaultLyricManager CONSTANT)
        Q_PROPERTY(SingerCatalog::SingerRegistry *singerRegistry READ singerRegistry CONSTANT)
        Q_PROPERTY(MixedSingerPresets *mixedSingerPresets READ mixedSingerPresets CONSTANT)
        Q_PROPERTY(FileOpenDispatcher *fileOpenDispatcher READ fileOpenDispatcher CONSTANT)
        Q_PROPERTY(DspxProject::ProjectLifecycleScenario *projectLifecycleScenario READ projectLifecycleScenario CONSTANT)
        Q_PROPERTY(Notifications::NotificationModel *globalNotifications READ globalNotifications CONSTANT)
        Q_PROPERTY(Notifications::NotificationModel *allNotifications READ allNotifications CONSTANT)
    public:
        static CoreInterface *instance();
        static inline CoreInterface *create(QQmlEngine *, QJSEngine *) { return instance(); }

        static QAK::ActionRegistry *actionRegistry();
        static QAK::ActionContext *actionContext();

        static DspxProject::CheckerRegistry *dspxCheckerRegistry();
        static DspxProject::DocumentPersistenceHookRegistry *dspxPersistenceHookRegistry();

        static ColorScheme::ColorSchemeManager *colorSchemeManager();
        static void saveAndApplyColorScheme();

        static TrackColorSchema *trackColorSchema();
        static ClavierColorSchema *clavierColorSchema();

        static SingerCatalog::DefaultLyricManager *defaultLyricManager();

        static SingerCatalog::SingerRegistry *singerRegistry();

        static MixedSingerPresets *mixedSingerPresets();

        static FileOpenDispatcher *fileOpenDispatcher();

        static DspxProject::ProjectLifecycleScenario *projectLifecycleScenario();
        static ProjectWindowInterface *createManagedProject(QObject *owner, bool fileBacked, bool initiallyVisible);
        // Applies note moves within the caller's write transaction. Auto uses the document editing preference.
        // The caller must abort the transaction on WriteFailed.
        static NoteMoveResult moveNotes(
            DspxProject::Document *document, const QList<NoteMove> &moves,
            NoteMoveMode mode = NoteMoveMode::Move, NotePitchFollowMode pitchFollow = NotePitchFollowMode::Auto);
        static QList<DspxProject::EditedPitchPatch> previewNoteMovePitch(
            DspxProject::Document *document, const QList<NoteMove> &moves,
            NoteMoveMode mode = NoteMoveMode::Move, NotePitchFollowMode pitchFollow = NotePitchFollowMode::Auto);
        static bool notePitchFollowsMoves();

        static Notifications::NotificationModel *globalNotifications();
        // Returns active notifications across all scopes.
        static Notifications::NotificationModel *allNotifications();

        static constexpr const char *dspxEditorId() {
            return "org.diffscope.diffscope";
        }

        enum NotificationBubbleMode {
            NormalBubble,
            DoNotShowBubble,
            AutoHide,
        };
        Q_ENUM(NotificationBubbleMode)

        Q_INVOKABLE static void sendNotification(Notifications::NotificationMessage *message, NotificationBubbleMode mode = NormalBubble);
        Q_INVOKABLE static void sendNotification(SVS::SVSCraft::MessageBoxIcon icon, const QString &title, const QString &text, NotificationBubbleMode mode = NormalBubble);

        Q_INVOKABLE static int execSettingsDialog(const QString &id, QWindow *parent);
        Q_INVOKABLE static void execPluginsDialog(QWindow *parent);
        Q_INVOKABLE static void execNotificationListDialog(QWindow *parent);
        Q_INVOKABLE static void execAboutAppDialog(QWindow *parent);
        Q_INVOKABLE static void execAboutQtDialog(QWindow *parent);
        Q_INVOKABLE static void showHome();

    Q_SIGNALS:
        void resetAllDoNotShowAgainRequested();

    private:
        explicit CoreInterface(QObject *parent = nullptr);
        ~CoreInterface();

        CoreInterface(CoreInterfacePrivate &d, QObject *parent = nullptr);

        friend class Internal::CorePlugin;
    };

}

#endif // DIFFSCOPE_COREPLUGIN_COREINTERFACE_H
