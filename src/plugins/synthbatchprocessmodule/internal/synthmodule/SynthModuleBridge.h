// SPDX-FileCopyrightText: Team OpenVPI
// SPDX-License-Identifier: LGPL-3.0-or-later

#ifndef DIFFSCOPE_SYNTHBATCHPROCESSMODULE_SYNTHMODULEBRIDGE_H
#define DIFFSCOPE_SYNTHBATCHPROCESSMODULE_SYNTHMODULEBRIDGE_H

#include <functional>
#include <optional>

#include <QByteArray>
#include <QDateTime>
#include <QJSValue>
#include <QJsonValue>
#include <QList>
#include <QObject>
#include <QPointer>
#include <QString>
#include <QStringList>
#include <QUuid>

#include <batchprocess/FileSystemHandle.h>
#include <synth/AudioExtractionTypes.h>
#include <synth/ServiceTypes.h>
#include <synth/SynthesisModel.h>

class QJSEngine;

namespace BatchProcess {
    class ScriptExecutionContext;
}

namespace Core {
    class ProjectWindowInterface;
}

namespace dspx {
    class AudioClip;
    class SingingClip;
}

namespace Notifications {
    class NotificationMessage;
}

namespace Synth {
    class ProjectSynthesisContext;
    class SynthesisPiece;
    class SynthesisTask;
}

namespace talcs {
    class AbstractAudioFormatIO;
}

namespace SynthBatchProcessModule::Internal {

    class SynthModuleBridge : public QObject {
        Q_OBJECT

    public:
        explicit SynthModuleBridge(BatchProcess::ScriptExecutionContext *context, QJSEngine *engine);
        ~SynthModuleBridge() override;

        Q_INVOKABLE QJSValue invoke(const QString &operation, const QJSValue &args, const QByteArray &bytes);

    private:
        struct WaitOutcome {
            bool finished{};
            bool timedOut{};
            bool canceled{};
        };

        class ProgressScope {
        public:
            ProgressScope(SynthModuleBridge *bridge, Core::ProjectWindowInterface *window,
                          const QString &title, const QString &text, bool indeterminate,
                          std::function<void()> onAbort = {});
            ~ProgressScope();

            ProgressScope(const ProgressScope &) = delete;
            ProgressScope &operator=(const ProgressScope &) = delete;

            bool isActive() const { return m_active; }
            void setProgress(double progress);
            void setIndeterminate();
            void setAbortHandler(std::function<void()> onAbort);

        private:
            SynthModuleBridge *m_bridge{};
            QMetaObject::Connection m_abortConnection;
            bool m_active{};
        };

        QJSValue success(const QJSValue &value = {}) const;
        QJSValue failure(const QString &category, const QString &code, const QString &message = {},
                         const QString &path = {}, const QJsonValue &errorPayload = QJsonValue::Undefined) const;
        QJSValue fileFailure(const BatchProcess::FileSystemError &error) const;

        BatchProcess::FileSystemHandle fileHandle(const QJSValue &value, BatchProcess::FileAccessMode access, QJSValue &error);
        BatchProcess::FileSystemHandle directoryHandle(const QJSValue &value, BatchProcess::FileAccessMode access, QJSValue &error);
        Core::ProjectWindowInterface *projectWindow(const QJSValue &value) const;
        Core::ProjectWindowInterface *projectWindow(QObject *entity) const;
        dspx::SingingClip *singingClip(const QJSValue &value) const;
        dspx::AudioClip *audioClip(const QJSValue &value) const;

        Notifications::NotificationMessage *progressMessage();
        WaitOutcome waitWithProgress(ProgressScope &scope, const std::function<bool()> &isDone,
                                     const std::function<void()> &onCancel,
                                     const std::function<void(QObject *, const std::function<void()> &)> &connectWakeup,
                                     std::optional<qint64> timeoutMs);

        QJSValue dateToJs(const QDateTime &dateTime) const;
        QJSValue uuidToJs(const QUuid &id) const;
        QJSValue stringListToJs(const QStringList &list) const;
        QJSValue jsonToJs(const QJsonValue &value, bool undefinedAsNull = true) const;
        bool jsToJson(const QJSValue &value, QJsonValue *out, bool allowUndefined = false) const;
        QJSValue decodeAudioFile(const QString &filePath, const QString &unavailableCategory, const QString &unavailableCode) const;

        QJSValue pieceToJs(Synth::SynthesisPiece *piece) const;
        QJSValue architectureToJs(const Synth::ArchitectureMetadata &arch, bool managed,
                                  const QList<QUuid> &serviceIds, const QJsonValue &configuredExtra) const;
        QJSValue groupToJs(const Synth::GroupMetadata &group, const QUuid &serviceId) const;
        QJSValue singerToJs(const Synth::SingerMetadata &singer, const Synth::GroupMetadata *group,
                            bool managed, const QList<QUuid> &serviceIds) const;
        QJSValue pipelineToJs(const Synth::SynthesisPipeline &pipeline, bool archManaged,
                              const QList<QUuid> &archServiceIds, const QJsonValue &configuredExtra) const;
        QJSValue taskToJs(Synth::SynthesisTask *task) const;
        QJSValue extractorToJs(const Synth::AudioExtractorInfo &info) const;
        bool jsToExtractor(const QJSValue &value, Synth::AudioExtractorInfo *out) const;

        static std::optional<Synth::SynthesisTaskType> parseStage(const QString &name);
        static QString stageName(Synth::SynthesisTaskType type);
        static std::optional<Synth::AudioExtractionType> parseExtractionType(const QString &name);
        static QString extractionTypeName(Synth::AudioExtractionType type);
        static std::optional<qint64> parseTimeoutMs(const QJSValue &value, QJSValue &error, SynthModuleBridge *bridge);

        // Project synthesis operations (SynthModuleBridge_project.cpp)
        QJSValue handleProject(const QString &operation, const QJSValue &args);
        QJSValue projectWaitForSynthesis(Core::ProjectWindowInterface *window, Synth::ProjectSynthesisContext *context, const QJSValue &options);
        QJSValue projectReadPieceAudio(Synth::ProjectSynthesisContext *context, const QJSValue &pieceIdValue);
        QJSValue projectOtherSingers(Core::ProjectWindowInterface *window, Synth::ProjectSynthesisContext *context,
                                     const QJSValue &targetValue, const QJSValue &planValue, bool execute);

        // Services and inference operations (SynthModuleBridge_services.cpp)
        QJSValue handleServices(const QString &operation, const QJSValue &args);
        QJSValue handleInference(const QString &operation, const QJSValue &args);

        // Audio extraction operations (SynthModuleBridge_extraction.cpp)
        QJSValue handleExtraction(const QString &operation, const QJSValue &args, const QByteArray &bytes);

        // Tasks, local server, and packages operations (SynthModuleBridge.cpp)
        QJSValue handleTasks(const QString &operation, const QJSValue &args);
        QJSValue handleLocalServer(const QString &operation, const QJSValue &args);
        QJSValue handlePackages(const QString &operation, const QJSValue &args);

        BatchProcess::ScriptExecutionContext *m_context{};
        QJSEngine *m_engine{};
        QString m_operation;
        Notifications::NotificationMessage *m_progressMessage{};
        bool m_progressActive{};
    };

}

#endif // DIFFSCOPE_SYNTHBATCHPROCESSMODULE_SYNTHMODULEBRIDGE_H
