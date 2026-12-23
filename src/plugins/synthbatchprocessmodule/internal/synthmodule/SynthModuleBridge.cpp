// SPDX-FileCopyrightText: Team OpenVPI
// SPDX-License-Identifier: LGPL-3.0-or-later

#include "SynthModuleBridge.h"

#include <algorithm>
#include <cmath>
#include <cstring>
#include <exception>
#include <limits>
#include <memory>
#include <new>
#include <span>
#include <utility>

#include <QEventLoop>
#include <QFutureWatcher>
#include <QJSEngine>
#include <QJSValueIterator>
#include <QJsonArray>
#include <QJsonObject>
#include <QSet>
#include <QTimer>
#include <QVariantMap>
#include <QVector>

#include <SVSCraftCore/SVSCraftNamespace.h>

#include <TalcsFormat/AudioFormatIO.h>
#include <TalcsFormat/FormatManager.h>

#include <dspxmodelORM/AudioClip.h>
#include <dspxmodelORM/SingingClip.h>

#include <notifications/NotificationMessage.h>

#include <coreplugin/CoreInterface.h>
#include <coreplugin/ProjectWindowInterface.h>
#include <dspxproject/Document.h>

#include <audio/GlobalAudioContext.h>
#include <batchprocess/BatchProcessInterface.h>
#include <batchprocess/DocumentInterface.h>
#include <batchprocess/FileSystemAccessInterface.h>
#include <batchprocess/ScriptExecutionContext.h>
#include <synth/DsspServerInterface.h>
#include <synth/PackageManagerInterface.h>
#include <synth/ProjectSynthesisContext.h>
#include <synth/SynthInterface.h>
#include <synth/SynthesisPiece.h>
#include <synth/SynthesisTask.h>
#include <synth/SynthesisTaskManager.h>

namespace SynthBatchProcessModule::Internal {

    using namespace BatchProcess;

    namespace {

        constexpr qint64 MaximumFrames = std::numeric_limits<int>::max() / sizeof(float);
        constexpr qint64 BlockFrames = 4096;

        class PlanarPcmOutput {
        public:
            PlanarPcmOutput(int channels, double sampleRate)
                : m_channels(channels), m_sampleRate(sampleRate), m_data(channels) {}

            bool appendInterleaved(const float *data, qint64 frames) {
                if (frames < 0 || frames > MaximumFrames / m_channels - m_frames
                    || !std::ranges::all_of(std::span(data, static_cast<size_t>(frames) * m_channels), [](float sample) { return std::isfinite(sample); })) {
                    return false;
                }
                try {
                    for (int channel = 0; channel < m_channels; ++channel) {
                        auto &samples = m_data[channel];
                        samples.resize((m_frames + frames) * static_cast<qsizetype>(sizeof(float)));
                        for (qint64 frame = 0; frame < frames; ++frame) {
                            std::memcpy(samples.data() + (m_frames + frame) * static_cast<qsizetype>(sizeof(float)),
                                        data + frame * m_channels + channel, sizeof(float));
                        }
                    }
                } catch (const std::bad_alloc &) {
                    return false;
                }
                m_frames += frames;
                return true;
            }

            QJSValue toJs(QJSEngine *engine) const {
                auto result = engine->newObject();
                auto channels = engine->newArray(m_channels);
                for (int channel = 0; channel < m_channels; ++channel) {
                    channels.setProperty(static_cast<quint32>(channel), engine->toScriptValue(m_data.at(channel)));
                }
                result.setProperty(QStringLiteral("sampleRate"), m_sampleRate);
                result.setProperty(QStringLiteral("channels"), channels);
                return result;
            }

        private:
            int m_channels{};
            double m_sampleRate{};
            QList<QByteArray> m_data;
            qint64 m_frames{};
        };

        QString pieceStateName(Synth::SynthesisPiece::State state) {
            switch (state) {
                case Synth::SynthesisPiece::Idle: return QStringLiteral("idle");
                case Synth::SynthesisPiece::Stale: return QStringLiteral("stale");
                case Synth::SynthesisPiece::Queued: return QStringLiteral("queued");
                case Synth::SynthesisPiece::AwaitingResponse: return QStringLiteral("awaitingResponse");
                case Synth::SynthesisPiece::StreamingQueued: return QStringLiteral("streamingQueued");
                case Synth::SynthesisPiece::Synthesizing: return QStringLiteral("synthesizing");
                case Synth::SynthesisPiece::Ready: return QStringLiteral("ready");
                case Synth::SynthesisPiece::Failed: return QStringLiteral("failed");
            }
            return QStringLiteral("idle");
        }

        QString taskStateName(Synth::SynthesisTask::State state) {
            switch (state) {
                case Synth::SynthesisTask::Queued: return QStringLiteral("queued");
                case Synth::SynthesisTask::AwaitingResponse: return QStringLiteral("awaitingResponse");
                case Synth::SynthesisTask::StreamingQueued: return QStringLiteral("streamingQueued");
                case Synth::SynthesisTask::Synthesizing: return QStringLiteral("synthesizing");
                case Synth::SynthesisTask::Succeeded: return QStringLiteral("succeeded");
                case Synth::SynthesisTask::Failed: return QStringLiteral("failed");
                case Synth::SynthesisTask::Canceled: return QStringLiteral("canceled");
            }
            return QStringLiteral("queued");
        }

        std::optional<Synth::SynthesisTask::State> parseTaskState(const QString &name) {
            if (name == QStringLiteral("queued")) return Synth::SynthesisTask::Queued;
            if (name == QStringLiteral("awaitingResponse")) return Synth::SynthesisTask::AwaitingResponse;
            if (name == QStringLiteral("streamingQueued")) return Synth::SynthesisTask::StreamingQueued;
            if (name == QStringLiteral("synthesizing")) return Synth::SynthesisTask::Synthesizing;
            if (name == QStringLiteral("succeeded")) return Synth::SynthesisTask::Succeeded;
            if (name == QStringLiteral("failed")) return Synth::SynthesisTask::Failed;
            if (name == QStringLiteral("canceled")) return Synth::SynthesisTask::Canceled;
            return std::nullopt;
        }

        QString pronunciationModeName(Synth::PronunciationMode mode) {
            return mode == Synth::PronunciationMode::Skip ? QStringLiteral("skip") : QStringLiteral("full");
        }

        QString phonemeModeName(Synth::PhonemeMode mode) {
            switch (mode) {
                case Synth::PhonemeMode::Full: return QStringLiteral("full");
                case Synth::PhonemeMode::TokenOnly: return QStringLiteral("tokenOnly");
                case Synth::PhonemeMode::Skip: return QStringLiteral("skip");
            }
            return QStringLiteral("full");
        }

        QString durationModeName(Synth::DurationMode mode) {
            return mode == Synth::DurationMode::Skip ? QStringLiteral("skip") : QStringLiteral("full");
        }

        bool isPlainJsObject(const QJSValue &value) {
            return value.isObject() && !value.isArray() && !value.isCallable() && !value.isDate()
                && !value.isRegExp() && !value.isError() && !value.isQObject() && !value.isVariant();
        }

        bool convertJsToJson(const QJSValue &value, QJsonValue *out, QList<QJSValue> &active, bool allowUndefined) {
            if (value.isUndefined()) {
                if (!allowUndefined)
                    return false;
                *out = QJsonValue::Undefined;
                return true;
            }
            if (value.isNull()) {
                *out = QJsonValue::Null;
                return true;
            }
            if (value.isBool()) {
                *out = value.toBool();
                return true;
            }
            if (value.isNumber()) {
                const double number = value.toNumber();
                if (!std::isfinite(number))
                    return false;
                *out = number;
                return true;
            }
            if (value.isString()) {
                *out = value.toString();
                return true;
            }
            if (value.isArray()) {
                for (const auto &seen : active) {
                    if (seen.strictlyEquals(value))
                        return false;
                }
                active.append(value);
                QJsonArray array;
                const quint32 length = value.property(QStringLiteral("length")).toUInt();
                for (quint32 i = 0; i < length; ++i) {
                    QJsonValue item;
                    if (!convertJsToJson(value.property(i), &item, active, false)) {
                        active.removeLast();
                        return false;
                    }
                    array.append(item);
                }
                active.removeLast();
                *out = array;
                return true;
            }
            if (isPlainJsObject(value)) {
                for (const auto &seen : active) {
                    if (seen.strictlyEquals(value))
                        return false;
                }
                active.append(value);
                QJsonObject object;
                QJSValueIterator it(value);
                while (it.hasNext()) {
                    it.next();
                    QJsonValue item;
                    if (!convertJsToJson(it.value(), &item, active, false)) {
                        active.removeLast();
                        return false;
                    }
                    object.insert(it.name(), item);
                }
                active.removeLast();
                *out = object;
                return true;
            }
            return false;
        }

        QJSValue serverStatusToJs(QJSEngine *engine, const Synth::DsspServerStatus &status) {
            auto result = engine->newObject();
            result.setProperty(QStringLiteral("running"), status.running);
            result.setProperty(QStringLiteral("canStart"), status.canStart);
            result.setProperty(QStringLiteral("canStop"), status.canStop);
            result.setProperty(QStringLiteral("canRestart"), status.canRestart);
            result.setProperty(QStringLiteral("packageOperationActive"), status.packageOperationActive);
            result.setProperty(QStringLiteral("statusText"), status.statusText);
            result.setProperty(QStringLiteral("host"), status.host);
            result.setProperty(QStringLiteral("port"), status.port);
            result.setProperty(QStringLiteral("autoStart"), status.autoStart);
            result.setProperty(QStringLiteral("logLevel"), status.logLevel);
            result.setProperty(QStringLiteral("useDefaultDevice"), status.useDefaultDevice);
            result.setProperty(QStringLiteral("executionProvider"), status.executionProvider);
            result.setProperty(QStringLiteral("deviceId"), status.deviceId);
            result.setProperty(QStringLiteral("lastErrorMessage"),
                               status.lastErrorMessage.isEmpty() ? QJSValue(QJSValue::NullValue) : QJSValue(status.lastErrorMessage));
            return result;
        }

        QJSValue executionDeviceToJs(QJSEngine *engine, const Synth::DsspExecutionDevice &device) {
            auto result = engine->newObject();
            result.setProperty(QStringLiteral("id"), device.id);
            result.setProperty(QStringLiteral("executionProvider"), device.executionProvider);
            result.setProperty(QStringLiteral("description"), device.description);
            result.setProperty(QStringLiteral("index"), device.index);
            return result;
        }

        QJSValue packageSummaryToJs(QJSEngine *engine, const Synth::PackageSummary &summary) {
            auto result = engine->newObject();
            result.setProperty(QStringLiteral("id"), summary.id);
            result.setProperty(QStringLiteral("version"), summary.version);
            result.setProperty(QStringLiteral("name"), summary.name);
            result.setProperty(QStringLiteral("description"), summary.description);
            result.setProperty(QStringLiteral("vendor"), summary.vendor);
            result.setProperty(QStringLiteral("installedAt"),
                               summary.installedAt.isValid() ? engine->toScriptValue(summary.installedAt) : QJSValue(QJSValue::NullValue));
            return result;
        }

    }

    SynthModuleBridge::ProgressScope::ProgressScope(SynthModuleBridge *bridge, Core::ProjectWindowInterface *window,
                                                    const QString &title, const QString &text, bool indeterminate,
                                                    std::function<void()> onAbort)
        : m_bridge(bridge) {
        if (!bridge || bridge->m_progressActive)
            return;
        bridge->m_progressActive = true;
        m_active = true;
        auto *message = bridge->progressMessage();
        message->setTitle(title);
        message->setText(text);
        message->setProgress(indeterminate ? -1.0 : 0.0);
        if (onAbort) {
            m_abortConnection = QObject::connect(message, &Notifications::NotificationMessage::progressAborted,
                                                 bridge, [callback = std::move(onAbort)]() mutable {
                callback();
            });
        }
        if (window) {
            window->sendNotification(message, Core::ProjectWindowInterface::NormalBubble);
        } else {
            Core::CoreInterface::sendNotification(message, Core::CoreInterface::NormalBubble);
        }
    }

    SynthModuleBridge::ProgressScope::~ProgressScope() {
        if (!m_active || !m_bridge)
            return;
        if (m_abortConnection)
            QObject::disconnect(m_abortConnection);
        m_bridge->m_progressActive = false;
        if (m_bridge->m_progressMessage)
            m_bridge->m_progressMessage->close();
    }

    void SynthModuleBridge::ProgressScope::setProgress(double progress) {
        if (!m_active || !m_bridge || !m_bridge->m_progressMessage)
            return;
        if (!std::isfinite(progress) || progress < 0.0) {
            m_bridge->m_progressMessage->setProgress(-1.0);
        } else {
            m_bridge->m_progressMessage->setProgress(std::clamp(progress, 0.0, 1.0));
        }
    }

    void SynthModuleBridge::ProgressScope::setIndeterminate() {
        if (m_active && m_bridge && m_bridge->m_progressMessage)
            m_bridge->m_progressMessage->setProgress(-1.0);
    }

    void SynthModuleBridge::ProgressScope::setAbortHandler(std::function<void()> onAbort) {
        if (!m_active || !m_bridge || !m_bridge->m_progressMessage)
            return;
        if (m_abortConnection)
            QObject::disconnect(m_abortConnection);
        if (onAbort) {
            m_abortConnection = QObject::connect(m_bridge->m_progressMessage,
                                                 &Notifications::NotificationMessage::progressAborted,
                                                 m_bridge, [callback = std::move(onAbort)]() mutable {
                callback();
            });
        }
    }

    SynthModuleBridge::SynthModuleBridge(ScriptExecutionContext *context, QJSEngine *engine)
        : QObject(engine), m_context(context), m_engine(engine) {
    }

    SynthModuleBridge::~SynthModuleBridge() = default;

    Notifications::NotificationMessage *SynthModuleBridge::progressMessage() {
        if (!m_progressMessage) {
            m_progressMessage = new Notifications::NotificationMessage(this);
            m_progressMessage->setIcon(SVS::SVSCraft::Information);
            m_progressMessage->setClosable(false);
            m_progressMessage->setHasProgress(true);
            m_progressMessage->setProgressAbortable(true);
        }
        return m_progressMessage;
    }

    SynthModuleBridge::WaitOutcome SynthModuleBridge::waitWithProgress(
        ProgressScope &scope,
        const std::function<bool()> &isDone,
        const std::function<void()> &onCancel,
        const std::function<void(QObject *, const std::function<void()> &)> &connectWakeup,
        std::optional<qint64> timeoutMs) {
        WaitOutcome outcome;
        if (isDone()) {
            outcome.finished = true;
            return outcome;
        }

        QEventLoop loop;
        bool cancelTriggered = false;
        const auto triggerCancel = [&](bool timedOut) {
            if (cancelTriggered)
                return;
            cancelTriggered = true;
            if (timedOut)
                outcome.timedOut = true;
            else
                outcome.canceled = true;
            if (onCancel)
                onCancel();
            loop.quit();
        };

        scope.setAbortHandler([&] { triggerCancel(false); });

        if (connectWakeup) {
            connectWakeup(&loop, [&] {
                if (isDone())
                    loop.quit();
            });
        }

        QTimer interruptTimer;
        QObject::connect(&interruptTimer, &QTimer::timeout, &loop, [&] {
            if (m_engine->isInterrupted()) {
                interruptTimer.stop();
                triggerCancel(false);
            } else if (isDone()) {
                interruptTimer.stop();
                loop.quit();
            }
        });
        interruptTimer.start(50);

        QTimer timeoutTimer;
        if (timeoutMs) {
            timeoutTimer.setSingleShot(true);
            QObject::connect(&timeoutTimer, &QTimer::timeout, &loop, [&] {
                triggerCancel(true);
            });
            const qint64 clamped = std::min<qint64>(*timeoutMs, std::numeric_limits<int>::max());
            timeoutTimer.start(static_cast<int>(clamped));
        }

        if (!isDone() && !cancelTriggered) {
            loop.exec();
        }
        interruptTimer.stop();
        timeoutTimer.stop();
        scope.setAbortHandler({});

        if (m_engine->isInterrupted() && !outcome.timedOut)
            outcome.canceled = true;
        outcome.finished = isDone() && !outcome.timedOut && !outcome.canceled;
        return outcome;
    }

    QJSValue SynthModuleBridge::success(const QJSValue &value) const {
        auto result = m_engine->newObject();
        result.setProperty(QStringLiteral("ok"), true);
        result.setProperty(QStringLiteral("value"), value);
        return result;
    }

    QJSValue SynthModuleBridge::failure(const QString &category, const QString &code, const QString &message,
                                        const QString &path, const QJsonValue &errorPayload) const {
        auto result = m_engine->newObject();
        result.setProperty(QStringLiteral("ok"), false);
        result.setProperty(QStringLiteral("category"), category);
        result.setProperty(QStringLiteral("code"), code);
        result.setProperty(QStringLiteral("operation"), m_operation);
        result.setProperty(QStringLiteral("message"), message.isEmpty() ? code : message);
        result.setProperty(QStringLiteral("path"), path.isEmpty() ? QJSValue(QJSValue::NullValue) : QJSValue(path));
        result.setProperty(QStringLiteral("errorPayload"),
                           errorPayload.isUndefined() || errorPayload.isNull() ? QJSValue(QJSValue::NullValue) : jsonToJs(errorPayload));
        return result;
    }

    QJSValue SynthModuleBridge::fileFailure(const FileSystemError &error) const {
        static const char *codes[] = {
            "unknown", "notFound", "alreadyExists", "notFile", "notDirectory", "notEmpty",
            "invalidPath", "invalidState", "readOnly", "busy", "outOfSpace", "crossDevice",
            "notSupported", "tooLarge", "io", "encoding", "unknown",
        };
        const int idx = std::clamp(static_cast<int>(error.code), 0, static_cast<int>(std::size(codes)) - 1);
        return failure(error.kind == FileSystemErrorKind::PermissionDenied ? QStringLiteral("permission") : QStringLiteral("file"),
                       QString::fromLatin1(codes[idx]), error.message, error.path);
    }

    FileSystemHandle SynthModuleBridge::fileHandle(const QJSValue &value, FileAccessMode access, QJSValue &error) {
        auto *fs = FileSystemAccessInterface::instance();
        FileSystemError fsError;
        FileSystemHandle handle;
        if (!fs || !fs->fromJavaScriptValue(m_context, value, &handle, FileSystemHandle::File, &fsError)
            || !fs->validateHandle(m_context, handle, access, FileSystemHandle::File, &fsError)) {
            error = fileFailure(fsError);
            return {};
        }
        return handle;
    }

    FileSystemHandle SynthModuleBridge::directoryHandle(const QJSValue &value, FileAccessMode access, QJSValue &error) {
        auto *fs = FileSystemAccessInterface::instance();
        FileSystemError fsError;
        FileSystemHandle handle;
        if (!fs || !fs->fromJavaScriptValue(m_context, value, &handle, FileSystemHandle::Directory, &fsError)
            || !fs->validateHandle(m_context, handle, access, FileSystemHandle::Directory, &fsError)) {
            error = fileFailure(fsError);
            return {};
        }
        return handle;
    }

    Core::ProjectWindowInterface *SynthModuleBridge::projectWindow(const QJSValue &value) const {
        auto *window = qobject_cast<Core::ProjectWindowInterface *>(DocumentInterface::instance()->unwrapObject(m_context, value));
        return window && !window->isEffectivelyClosed() ? window : nullptr;
    }

    Core::ProjectWindowInterface *SynthModuleBridge::projectWindow(QObject *entity) const {
        auto *doc = DocumentInterface::instance()->documentForObject(entity);
        auto *window = doc ? Core::ProjectWindowInterface::of(doc) : nullptr;
        return window && !window->isEffectivelyClosed() ? window : nullptr;
    }

    dspx::SingingClip *SynthModuleBridge::singingClip(const QJSValue &value) const {
        return qobject_cast<dspx::SingingClip *>(DocumentInterface::instance()->unwrapObject(m_context, value));
    }

    dspx::AudioClip *SynthModuleBridge::audioClip(const QJSValue &value) const {
        return qobject_cast<dspx::AudioClip *>(DocumentInterface::instance()->unwrapObject(m_context, value));
    }

    QJSValue SynthModuleBridge::dateToJs(const QDateTime &dateTime) const {
        return dateTime.isValid() ? m_engine->toScriptValue(dateTime) : QJSValue(QJSValue::NullValue);
    }

    QJSValue SynthModuleBridge::uuidToJs(const QUuid &id) const {
        return id.isNull() ? QJSValue(QJSValue::NullValue) : QJSValue(id.toString(QUuid::WithoutBraces));
    }

    QJSValue SynthModuleBridge::stringListToJs(const QStringList &list) const {
        auto result = m_engine->newArray(static_cast<uint>(list.size()));
        for (qsizetype i = 0; i < list.size(); ++i)
            result.setProperty(static_cast<quint32>(i), list.at(i));
        return result;
    }

    QJSValue SynthModuleBridge::jsonToJs(const QJsonValue &value, bool undefinedAsNull) const {
        switch (value.type()) {
            case QJsonValue::Undefined:
                return undefinedAsNull ? QJSValue(QJSValue::NullValue) : QJSValue(QJSValue::UndefinedValue);
            case QJsonValue::Null:
                return QJSValue(QJSValue::NullValue);
            case QJsonValue::Bool:
                return QJSValue(value.toBool());
            case QJsonValue::Double:
                return QJSValue(value.toDouble());
            case QJsonValue::String:
                return QJSValue(value.toString());
            case QJsonValue::Array: {
                const auto array = value.toArray();
                auto result = m_engine->newArray(static_cast<uint>(array.size()));
                for (qsizetype i = 0; i < array.size(); ++i)
                    result.setProperty(static_cast<quint32>(i), jsonToJs(array.at(i), true));
                return result;
            }
            case QJsonValue::Object: {
                const auto object = value.toObject();
                auto result = m_engine->newObject();
                for (auto it = object.constBegin(); it != object.constEnd(); ++it)
                    result.setProperty(it.key(), jsonToJs(it.value(), true));
                return result;
            }
        }
        return QJSValue(QJSValue::NullValue);
    }

    bool SynthModuleBridge::jsToJson(const QJSValue &value, QJsonValue *out, bool allowUndefined) const {
        QList<QJSValue> active;
        return convertJsToJson(value, out, active, allowUndefined);
    }

    QJSValue SynthModuleBridge::decodeAudioFile(const QString &filePath, const QString &unavailableCategory,
                                                const QString &unavailableCode) const {
        if (filePath.isEmpty())
            return failure(unavailableCategory, unavailableCode);
        std::unique_ptr<talcs::AbstractAudioFormatIO> io(Audio::GlobalAudioContext::formatManager()->getFormatLoad(filePath));
        if (!io || (!io->openMode().testFlag(talcs::AbstractAudioFormatIO::Read) && !io->open(talcs::AbstractAudioFormatIO::Read)))
            return failure(unavailableCategory, unavailableCode);
        if (!std::isfinite(io->sampleRate()) || io->sampleRate() <= 0 || io->channelCount() <= 0 || io->channelCount() > 4096
            || io->length() < 0 || io->length() > MaximumFrames / io->channelCount()) {
            return failure(QStringLiteral("audio"), QStringLiteral("decodeFailed"));
        }
        PlanarPcmOutput output(io->channelCount(), io->sampleRate());
        const qint64 totalFrames = io->length();
        if (totalFrames > 0) {
            if (io->seek(0) != 0)
                return failure(QStringLiteral("audio"), QStringLiteral("decodeFailed"));
            QVector<float> block(BlockFrames * io->channelCount());
            for (qint64 remaining = totalFrames; remaining > 0;) {
                const qint64 frames = std::min(remaining, BlockFrames);
                if (m_engine->isInterrupted())
                    return failure(QStringLiteral("synth"), QStringLiteral("canceled"));
                if (io->read(block.data(), frames) != frames || !output.appendInterleaved(block.constData(), frames))
                    return failure(QStringLiteral("audio"), QStringLiteral("decodeFailed"));
                remaining -= frames;
            }
        }
        return success(output.toJs(m_engine));
    }

    QJSValue SynthModuleBridge::pieceToJs(Synth::SynthesisPiece *piece) const {
        auto result = m_engine->newObject();
        result.setProperty(QStringLiteral("id"), uuidToJs(piece->id()));
        result.setProperty(QStringLiteral("clip"), DocumentInterface::instance()->toJavaScriptValue(m_context, piece->singingClip()));
        result.setProperty(QStringLiteral("position"), piece->position());
        result.setProperty(QStringLiteral("length"), piece->length());
        result.setProperty(QStringLiteral("inVisibleRange"), piece->isInVisibleRange());
        result.setProperty(QStringLiteral("state"), pieceStateName(piece->state()));
        result.setProperty(QStringLiteral("progress"), piece->progress());
        result.setProperty(QStringLiteral("currentStage"), stageName(piece->currentTaskType()));
        result.setProperty(QStringLiteral("hasAudio"), !piece->audioFilePath().isEmpty());
        const auto err = piece->errorMessage();
        result.setProperty(QStringLiteral("errorMessage"), err.isEmpty() ? QJSValue(QJSValue::NullValue) : QJSValue(err));
        return result;
    }

    QJSValue SynthModuleBridge::architectureToJs(const Synth::ArchitectureMetadata &arch, bool managed,
                                                 const QList<QUuid> &serviceIds, const QJsonValue &configuredExtra) const {
        auto result = m_engine->newObject();
        result.setProperty(QStringLiteral("id"), arch.id());
        result.setProperty(QStringLiteral("name"), arch.name());
        result.setProperty(QStringLiteral("managed"), managed);

        auto services = m_engine->newArray(static_cast<uint>(serviceIds.size()));
        for (qsizetype i = 0; i < serviceIds.size(); ++i)
            services.setProperty(static_cast<quint32>(i), uuidToJs(serviceIds.at(i)));
        result.setProperty(QStringLiteral("serviceIds"), services);

        const auto params = arch.parameters();
        auto paramIds = m_engine->newArray(static_cast<uint>(params.size()));
        for (qsizetype i = 0; i < params.size(); ++i)
            paramIds.setProperty(static_cast<quint32>(i), params.at(i).toObject().value(QStringLiteral("id")).toString());
        result.setProperty(QStringLiteral("parameterIds"), paramIds);

        result.setProperty(QStringLiteral("defaultExtra"), jsonToJs(arch.defaultArchExtra()));
        result.setProperty(QStringLiteral("extraSchema"),
                           arch.extraSchema().isUndefined() || arch.extraSchema().isNull()
                               ? QJSValue(QJSValue::NullValue)
                               : jsonToJs(arch.extraSchema()));
        result.setProperty(QStringLiteral("configuredExtra"),
                           configuredExtra.isUndefined() || configuredExtra.isNull()
                               ? QJSValue(QJSValue::NullValue)
                               : jsonToJs(configuredExtra));
        return result;
    }

    QJSValue SynthModuleBridge::groupToJs(const Synth::GroupMetadata &group, const QUuid &serviceId) const {
        auto result = m_engine->newObject();
        result.setProperty(QStringLiteral("id"), group.id);
        result.setProperty(QStringLiteral("architectureId"), group.architectureId);
        result.setProperty(QStringLiteral("serviceId"), uuidToJs(serviceId));

        auto languages = m_engine->newObject();
        for (auto it = group.languages.cbegin(); it != group.languages.cend(); ++it) {
            auto lang = m_engine->newObject();
            lang.setProperty(QStringLiteral("id"), it.key());
            lang.setProperty(QStringLiteral("name"), it->name);
            lang.setProperty(QStringLiteral("defaultLyric"), it->defaultLyric);
            lang.setProperty(QStringLiteral("pronunciationMode"), pronunciationModeName(it->pronunciationMode));
            lang.setProperty(QStringLiteral("phonemeMode"), phonemeModeName(it->phonemeMode));
            languages.setProperty(it.key(), lang);
        }
        result.setProperty(QStringLiteral("languages"), languages);
        result.setProperty(QStringLiteral("durationMode"), durationModeName(group.durationMode));

        auto pipeline = m_engine->newObject();
        for (auto it = group.parameterPipeline.cbegin(); it != group.parameterPipeline.cend(); ++it) {
            auto entry = m_engine->newObject();
            entry.setProperty(QStringLiteral("type"),
                              it->type == Synth::ParameterPipelineMetadata::Indirect ? QStringLiteral("indirect") : QStringLiteral("direct"));
            entry.setProperty(QStringLiteral("dependsOn"), stringListToJs(it->dependsOn));
            if (it->type == Synth::ParameterPipelineMetadata::Indirect) {
                entry.setProperty(QStringLiteral("retakeMode"),
                                  it->retakeMode == Synth::ParameterPipelineMetadata::RangeRetake ? QStringLiteral("range") : QStringLiteral("full"));
            } else {
                entry.setProperty(QStringLiteral("retakeMode"), QJSValue(QJSValue::NullValue));
            }
            pipeline.setProperty(it.key(), entry);
        }
        result.setProperty(QStringLiteral("parameterPipeline"), pipeline);
        result.setProperty(QStringLiteral("audioDependencies"), stringListToJs(group.audioDependencies));
        result.setProperty(QStringLiteral("mixable"), group.mixable);
        result.setProperty(QStringLiteral("architectureSpecificInfo"), jsonToJs(group.architectureSpecificInfo));
        result.setProperty(QStringLiteral("outputAudio"),
                           group.outputAudio.isUndefined() || group.outputAudio.isNull()
                               ? QJSValue(QJSValue::NullValue)
                               : jsonToJs(group.outputAudio));
        return result;
    }

    QJSValue SynthModuleBridge::singerToJs(const Synth::SingerMetadata &singer, const Synth::GroupMetadata *group,
                                           bool managed, const QList<QUuid> &serviceIds) const {
        auto result = m_engine->newObject();
        result.setProperty(QStringLiteral("architectureId"), singer.architectureId());
        result.setProperty(QStringLiteral("singerId"), singer.id());
        result.setProperty(QStringLiteral("name"), singer.name());
        result.setProperty(QStringLiteral("groupId"), singer.groupId());
        result.setProperty(QStringLiteral("mixGroup"), singer.mixGroup());
        result.setProperty(QStringLiteral("managed"), managed);

        auto services = m_engine->newArray(static_cast<uint>(serviceIds.size()));
        for (qsizetype i = 0; i < serviceIds.size(); ++i)
            services.setProperty(static_cast<quint32>(i), uuidToJs(serviceIds.at(i)));
        result.setProperty(QStringLiteral("serviceIds"), services);

        result.setProperty(QStringLiteral("defaultLanguage"), singer.defaultLanguage());

        auto languages = m_engine->newObject();
        const auto singerLanguages = singer.languages();
        for (auto it = singerLanguages.cbegin(); it != singerLanguages.cend(); ++it) {
            auto lang = m_engine->newObject();
            lang.setProperty(QStringLiteral("id"), it.key());
            lang.setProperty(QStringLiteral("name"), it->name);
            lang.setProperty(QStringLiteral("defaultLyric"), it->defaultLyric);
            Synth::PronunciationMode pronMode = Synth::PronunciationMode::Full;
            Synth::PhonemeMode phMode = Synth::PhonemeMode::Full;
            if (group) {
                const auto groupIt = group->languages.constFind(it.key());
                if (groupIt != group->languages.cend()) {
                    pronMode = groupIt->pronunciationMode;
                    phMode = groupIt->phonemeMode;
                }
            }
            lang.setProperty(QStringLiteral("pronunciationMode"), pronunciationModeName(pronMode));
            lang.setProperty(QStringLiteral("phonemeMode"), phonemeModeName(phMode));
            languages.setProperty(it.key(), lang);
        }
        result.setProperty(QStringLiteral("languages"), languages);
        result.setProperty(QStringLiteral("supportedParameters"), stringListToJs(singer.supportedParameters()));
        result.setProperty(QStringLiteral("architectureSpecificInfo"), jsonToJs(singer.architectureSpecificInfo()));
        result.setProperty(QStringLiteral("defaultExtra"), jsonToJs(singer.defaultExtra()));
        result.setProperty(QStringLiteral("extraSchema"),
                           singer.extraSchema().isUndefined() || singer.extraSchema().isNull()
                               ? QJSValue(QJSValue::NullValue)
                               : jsonToJs(singer.extraSchema()));
        result.setProperty(QStringLiteral("avatarUrl"),
                           singer.avatarUrl().isValid() && !singer.avatarUrl().isEmpty()
                               ? QJSValue(singer.avatarUrl().toString())
                               : QJSValue(QJSValue::NullValue));
        result.setProperty(QStringLiteral("backgroundUrl"),
                           singer.backgroundUrl().isValid() && !singer.backgroundUrl().isEmpty()
                               ? QJSValue(singer.backgroundUrl().toString())
                               : QJSValue(QJSValue::NullValue));

        const auto demos = singer.demos();
        auto demosJs = m_engine->newArray(static_cast<uint>(demos.size()));
        for (qsizetype i = 0; i < demos.size(); ++i) {
            const auto obj = demos.at(i).toObject();
            auto item = m_engine->newObject();
            item.setProperty(QStringLiteral("name"), obj.value(QStringLiteral("name")).toString());
            item.setProperty(QStringLiteral("audioUrl"), obj.value(QStringLiteral("audioUrl")).toString());
            demosJs.setProperty(static_cast<quint32>(i), item);
        }
        result.setProperty(QStringLiteral("demos"), demosJs);
        return result;
    }

    QJSValue SynthModuleBridge::pipelineToJs(const Synth::SynthesisPipeline &pipeline, bool archManaged,
                                             const QList<QUuid> &archServiceIds, const QJsonValue &configuredExtra) const {
        auto result = m_engine->newObject();
        result.setProperty(QStringLiteral("serviceId"), uuidToJs(pipeline.serviceId));
        result.setProperty(QStringLiteral("architecture"), architectureToJs(pipeline.architecture, archManaged, archServiceIds, configuredExtra));
        result.setProperty(QStringLiteral("group"), groupToJs(pipeline.group, pipeline.serviceId));
        result.setProperty(QStringLiteral("defaultLanguage"), pipeline.defaultLanguage);
        result.setProperty(QStringLiteral("supportedParameters"), stringListToJs(pipeline.supportedParameters()));
        result.setProperty(QStringLiteral("predictableParameters"), stringListToJs(pipeline.predictableParameters()));
        return result;
    }

    QJSValue SynthModuleBridge::taskToJs(Synth::SynthesisTask *task) const {
        auto result = m_engine->newObject();
        result.setProperty(QStringLiteral("id"), uuidToJs(task->id()));
        result.setProperty(QStringLiteral("type"), stageName(task->type()));
        result.setProperty(QStringLiteral("state"), taskStateName(task->state()));
        result.setProperty(QStringLiteral("active"), task->isActive());
        result.setProperty(QStringLiteral("queued"), task->isQueued());
        result.setProperty(QStringLiteral("finished"), task->isFinished());
        result.setProperty(QStringLiteral("progress"), task->progress());
        result.setProperty(QStringLiteral("displayName"), task->displayName());
        result.setProperty(QStringLiteral("serviceInstanceId"), uuidToJs(task->serviceInstanceId()));
        const auto serviceName = task->serviceInstanceName();
        result.setProperty(QStringLiteral("serviceInstanceName"),
                           serviceName.isEmpty() ? QJSValue(QJSValue::NullValue) : QJSValue(serviceName));
        result.setProperty(QStringLiteral("priority"), task->priority());
        result.setProperty(QStringLiteral("createdAt"), dateToJs(task->createdAt()));
        result.setProperty(QStringLiteral("startedAt"), dateToJs(task->startedAt()));
        result.setProperty(QStringLiteral("finishedAt"), dateToJs(task->finishedAt()));
        const auto err = task->errorMessage();
        result.setProperty(QStringLiteral("errorMessage"), err.isEmpty() ? QJSValue(QJSValue::NullValue) : QJSValue(err));
        const auto payload = task->errorPayload();
        result.setProperty(QStringLiteral("errorPayload"),
                           payload.isUndefined() || payload.isNull() ? QJSValue(QJSValue::NullValue) : jsonToJs(payload));
        result.setProperty(QStringLiteral("hasDiagnostics"), !task->diagnosticFilePath().isEmpty() || !task->diagnostics().isEmpty());
        return result;
    }

    QJSValue SynthModuleBridge::extractorToJs(const Synth::AudioExtractorInfo &info) const {
        auto caps = m_engine->newObject();
        caps.setProperty(QStringLiteral("preferredSampleRate"), info.inputAudio.preferredSampleRate);
        caps.setProperty(QStringLiteral("preferredChannelCount"),
                         info.inputAudio.preferredChannelCount
                             ? QJSValue(*info.inputAudio.preferredChannelCount)
                             : QJSValue(QJSValue::NullValue));
        caps.setProperty(QStringLiteral("acceptableFormats"), stringListToJs(info.inputAudio.acceptableFormats));
        caps.setProperty(QStringLiteral("acceptableSchemes"), stringListToJs(info.inputAudio.acceptableSchemes));
        auto sampleRates = m_engine->newArray(static_cast<uint>(info.inputAudio.acceptableSampleRates.size()));
        for (qsizetype i = 0; i < info.inputAudio.acceptableSampleRates.size(); ++i)
            sampleRates.setProperty(static_cast<quint32>(i), info.inputAudio.acceptableSampleRates.at(i));
        caps.setProperty(QStringLiteral("acceptableSampleRates"), sampleRates);
        auto channelCounts = m_engine->newArray(static_cast<uint>(info.inputAudio.acceptableChannelCounts.size()));
        for (qsizetype i = 0; i < info.inputAudio.acceptableChannelCounts.size(); ++i)
            channelCounts.setProperty(static_cast<quint32>(i), info.inputAudio.acceptableChannelCounts.at(i));
        caps.setProperty(QStringLiteral("acceptableChannelCounts"), channelCounts);
        caps.setProperty(QStringLiteral("maxDurationSeconds"),
                         info.inputAudio.maxDurationSeconds
                             ? QJSValue(*info.inputAudio.maxDurationSeconds)
                             : QJSValue(QJSValue::NullValue));

        auto result = m_engine->newObject();
        result.setProperty(QStringLiteral("type"), extractionTypeName(info.type));
        result.setProperty(QStringLiteral("id"), info.id);
        result.setProperty(QStringLiteral("name"), info.name);
        result.setProperty(QStringLiteral("serviceId"), uuidToJs(info.serviceId));
        result.setProperty(QStringLiteral("serviceName"), info.serviceName);
        result.setProperty(QStringLiteral("inputAudio"), caps);
        if (info.type == Synth::AudioExtractionType::Separation)
            result.setProperty(QStringLiteral("tracks"), stringListToJs(info.tracks));
        return result;
    }

    bool SynthModuleBridge::jsToExtractor(const QJSValue &value, Synth::AudioExtractorInfo *out) const {
        if (!value.isObject())
            return false;
        const auto type = parseExtractionType(value.property(QStringLiteral("type")).toString());
        const auto id = value.property(QStringLiteral("id"));
        const auto serviceId = QUuid::fromString(value.property(QStringLiteral("serviceId")).toString());
        const auto inputAudio = value.property(QStringLiteral("inputAudio"));
        if (!type || !id.isString() || id.toString().isEmpty() || serviceId.isNull() || !inputAudio.isObject())
            return false;

        Synth::AudioExtractorInfo info;
        info.type = *type;
        info.id = id.toString();
        info.name = value.property(QStringLiteral("name")).toString();
        info.serviceId = serviceId;
        info.serviceName = value.property(QStringLiteral("serviceName")).toString();

        info.inputAudio.preferredSampleRate = inputAudio.property(QStringLiteral("preferredSampleRate")).toInt();
        const auto preferredCh = inputAudio.property(QStringLiteral("preferredChannelCount"));
        if (preferredCh.isNumber())
            info.inputAudio.preferredChannelCount = preferredCh.toInt();
        const auto readStringList = [](const QJSValue &arr) {
            QStringList list;
            if (arr.isArray()) {
                const quint32 len = arr.property(QStringLiteral("length")).toUInt();
                for (quint32 i = 0; i < len; ++i)
                    list.append(arr.property(i).toString());
            }
            return list;
        };
        const auto readIntList = [](const QJSValue &arr) {
            QList<int> list;
            if (arr.isArray()) {
                const quint32 len = arr.property(QStringLiteral("length")).toUInt();
                for (quint32 i = 0; i < len; ++i)
                    list.append(arr.property(i).toInt());
            }
            return list;
        };
        info.inputAudio.acceptableFormats = readStringList(inputAudio.property(QStringLiteral("acceptableFormats")));
        info.inputAudio.acceptableSchemes = readStringList(inputAudio.property(QStringLiteral("acceptableSchemes")));
        info.inputAudio.acceptableSampleRates = readIntList(inputAudio.property(QStringLiteral("acceptableSampleRates")));
        info.inputAudio.acceptableChannelCounts = readIntList(inputAudio.property(QStringLiteral("acceptableChannelCounts")));
        const auto maxDuration = inputAudio.property(QStringLiteral("maxDurationSeconds"));
        if (maxDuration.isNumber() && std::isfinite(maxDuration.toNumber()))
            info.inputAudio.maxDurationSeconds = maxDuration.toNumber();
        if (info.type == Synth::AudioExtractionType::Separation)
            info.tracks = readStringList(value.property(QStringLiteral("tracks")));
        *out = std::move(info);
        return true;
    }

    std::optional<Synth::SynthesisTaskType> SynthModuleBridge::parseStage(const QString &name) {
        if (name == QStringLiteral("pronunciation")) return Synth::SynthesisTaskType::Pronunciation;
        if (name == QStringLiteral("phoneme")) return Synth::SynthesisTaskType::Phoneme;
        if (name == QStringLiteral("duration")) return Synth::SynthesisTaskType::Duration;
        if (name == QStringLiteral("parameter")) return Synth::SynthesisTaskType::Parameter;
        if (name == QStringLiteral("audio")) return Synth::SynthesisTaskType::Audio;
        return std::nullopt;
    }

    QString SynthModuleBridge::stageName(Synth::SynthesisTaskType type) {
        switch (type) {
            case Synth::SynthesisTaskType::Pronunciation: return QStringLiteral("pronunciation");
            case Synth::SynthesisTaskType::Phoneme: return QStringLiteral("phoneme");
            case Synth::SynthesisTaskType::Duration: return QStringLiteral("duration");
            case Synth::SynthesisTaskType::Parameter: return QStringLiteral("parameter");
            case Synth::SynthesisTaskType::Audio: return QStringLiteral("audio");
        }
        return QStringLiteral("pronunciation");
    }

    std::optional<Synth::AudioExtractionType> SynthModuleBridge::parseExtractionType(const QString &name) {
        if (name == QStringLiteral("note")) return Synth::AudioExtractionType::Note;
        if (name == QStringLiteral("tempo")) return Synth::AudioExtractionType::Tempo;
        if (name == QStringLiteral("pitch")) return Synth::AudioExtractionType::Pitch;
        if (name == QStringLiteral("separation")) return Synth::AudioExtractionType::Separation;
        return std::nullopt;
    }

    QString SynthModuleBridge::extractionTypeName(Synth::AudioExtractionType type) {
        switch (type) {
            case Synth::AudioExtractionType::Note: return QStringLiteral("note");
            case Synth::AudioExtractionType::Tempo: return QStringLiteral("tempo");
            case Synth::AudioExtractionType::Pitch: return QStringLiteral("pitch");
            case Synth::AudioExtractionType::Separation: return QStringLiteral("separation");
        }
        return QStringLiteral("note");
    }

    std::optional<qint64> SynthModuleBridge::parseTimeoutMs(const QJSValue &value, QJSValue &error, SynthModuleBridge *bridge) {
        if (value.isUndefined())
            return std::nullopt;
        if (!value.isNumber()) {
            error = bridge->failure(QStringLiteral("type"), QStringLiteral("type"), QStringLiteral("timeoutMs must be a positive safe integer."));
            return std::nullopt;
        }
        const double number = value.toNumber();
        if (!std::isfinite(number) || number < 1.0 || number > 9007199254740991.0 || std::trunc(number) != number) {
            error = bridge->failure(QStringLiteral("range"), QStringLiteral("range"), QStringLiteral("timeoutMs must be a positive safe integer."));
            return std::nullopt;
        }
        return static_cast<qint64>(number);
    }

    QJSValue SynthModuleBridge::invoke(const QString &operation, const QJSValue &args, const QByteArray &bytes) {
        m_operation = operation;
        if (!m_context || !m_context->isExecuting())
            return failure(QStringLiteral("core"), QStringLiteral("invalidState"));
        const BatchProcessInterface::ScopedWatchdogPause watchdogPause;
        try {
            if (operation.startsWith(QStringLiteral("services.")))
                return handleServices(operation, args);
            if (operation.startsWith(QStringLiteral("inference.")))
                return handleInference(operation, args);
            if (operation.startsWith(QStringLiteral("extraction.")))
                return handleExtraction(operation, args, bytes);
            if (operation.startsWith(QStringLiteral("tasks.")))
                return handleTasks(operation, args);
            if (operation.startsWith(QStringLiteral("localServer.")))
                return handleLocalServer(operation, args);
            if (operation.startsWith(QStringLiteral("packages.")))
                return handlePackages(operation, args);
            return handleProject(operation, args);
        } catch (const std::exception &error) {
            return failure(QStringLiteral("synth"), QStringLiteral("unknown"), QString::fromUtf8(error.what()));
        }
    }

    QJSValue SynthModuleBridge::handleTasks(const QString &operation, const QJSValue &args) {
        auto *synth = Synth::SynthInterface::instance();
        auto *manager = synth ? synth->taskManager() : nullptr;
        if (!manager)
            return failure(QStringLiteral("synth"), QStringLiteral("serviceUnavailable"));

        if (operation == QStringLiteral("tasks.getCounts")) {
            auto result = m_engine->newObject();
            result.setProperty(QStringLiteral("runningTaskCount"), manager->runningTaskCount());
            result.setProperty(QStringLiteral("queuedTaskCount"), manager->queuedTaskCount());
            return success(result);
        }

        if (operation == QStringLiteral("tasks.getTasks")) {
            const auto filter = args.property(0);
            QUuid serviceFilter;
            bool hasServiceFilter = false;
            bool hasTypeFilter = false;
            bool hasStateFilter = false;
            QSet<Synth::SynthesisTaskType> typeFilter;
            QSet<Synth::SynthesisTask::State> stateFilter;
            if (filter.isObject()) {
                const auto serviceVal = filter.property(QStringLiteral("serviceId"));
                if (!serviceVal.isUndefined()) {
                    hasServiceFilter = true;
                    serviceFilter = QUuid::fromString(serviceVal.toString());
                }
                const auto typesVal = filter.property(QStringLiteral("types"));
                if (typesVal.isArray()) {
                    hasTypeFilter = true;
                    const quint32 len = typesVal.property(QStringLiteral("length")).toUInt();
                    for (quint32 i = 0; i < len; ++i) {
                        if (const auto parsed = parseStage(typesVal.property(i).toString()))
                            typeFilter.insert(*parsed);
                    }
                }
                const auto statesVal = filter.property(QStringLiteral("states"));
                if (statesVal.isArray()) {
                    hasStateFilter = true;
                    const quint32 len = statesVal.property(QStringLiteral("length")).toUInt();
                    for (quint32 i = 0; i < len; ++i) {
                        if (const auto parsed = parseTaskState(statesVal.property(i).toString()))
                            stateFilter.insert(*parsed);
                    }
                }
            }
            const auto allTasks = hasServiceFilter
                ? (serviceFilter.isNull() ? QList<Synth::SynthesisTask *>{} : manager->tasksForService(serviceFilter))
                : manager->tasks();
            auto list = m_engine->newArray();
            quint32 index = 0;
            for (auto *task : allTasks) {
                if (hasTypeFilter && !typeFilter.contains(task->type()))
                    continue;
                if (hasStateFilter && !stateFilter.contains(task->state()))
                    continue;
                list.setProperty(index++, taskToJs(task));
            }
            return success(list);
        }

        if (operation == QStringLiteral("tasks.getTask")) {
            const auto id = QUuid::fromString(args.property(0).toString());
            auto *task = id.isNull() ? nullptr : manager->taskById(id);
            return success(task ? taskToJs(task) : QJSValue(QJSValue::NullValue));
        }

        if (operation == QStringLiteral("tasks.getTaskDiagnostics")) {
            const auto id = QUuid::fromString(args.property(0).toString());
            auto *task = id.isNull() ? nullptr : manager->taskById(id);
            if (!task)
                return failure(QStringLiteral("synth"), QStringLiteral("unknownTask"));
            const auto exchanges = task->diagnostics();
            auto result = m_engine->newArray(static_cast<uint>(exchanges.size()));
            for (qsizetype i = 0; i < exchanges.size(); ++i) {
                const auto map = exchanges.at(i).toMap();
                auto item = m_engine->newObject();
                item.setProperty(QStringLiteral("requestId"), map.value(QStringLiteral("requestId")).toString());
                item.setProperty(QStringLiteral("serviceInstanceId"), map.value(QStringLiteral("serviceInstanceId")).toString());
                item.setProperty(QStringLiteral("method"), map.value(QStringLiteral("method")).toString());
                item.setProperty(QStringLiteral("url"), map.value(QStringLiteral("url")).toString());
                item.setProperty(QStringLiteral("attempt"), map.value(QStringLiteral("attempt")).toInt());
                item.setProperty(QStringLiteral("statusCode"), map.value(QStringLiteral("statusCode")).toInt());
                item.setProperty(QStringLiteral("networkErrorCode"), map.value(QStringLiteral("networkErrorCode")).toInt());
                const auto started = QDateTime::fromString(map.value(QStringLiteral("startedAt")).toString(), Qt::ISODateWithMs);
                const auto finished = QDateTime::fromString(map.value(QStringLiteral("finishedAt")).toString(), Qt::ISODateWithMs);
                item.setProperty(QStringLiteral("startedAt"), dateToJs(started));
                item.setProperty(QStringLiteral("finishedAt"), dateToJs(finished));
                item.setProperty(QStringLiteral("requestBody"), map.value(QStringLiteral("requestBody")).toString());
                item.setProperty(QStringLiteral("responseBody"), map.value(QStringLiteral("responseBody")).toString());
                item.setProperty(QStringLiteral("errorMessage"), map.value(QStringLiteral("errorMessage")).toString());
                result.setProperty(static_cast<quint32>(i), item);
            }
            return success(result);
        }

        if (operation == QStringLiteral("tasks.setPriority")) {
            const auto id = QUuid::fromString(args.property(0).toString());
            auto *task = id.isNull() ? nullptr : manager->taskById(id);
            return success(task ? manager->setPriority(task, args.property(1).toInt()) : false);
        }

        if (operation == QStringLiteral("tasks.cancel")) {
            const auto id = QUuid::fromString(args.property(0).toString());
            auto *task = id.isNull() ? nullptr : manager->taskById(id);
            return success(task ? manager->cancel(task) : false);
        }

        if (operation == QStringLiteral("tasks.removeFinished")) {
            const auto id = QUuid::fromString(args.property(0).toString());
            auto *task = id.isNull() ? nullptr : manager->taskById(id);
            return success(task ? manager->removeFinishedTask(task) : false);
        }

        if (operation == QStringLiteral("tasks.clearFinished")) {
            manager->clearFinishedTasks();
            return success();
        }

        if (operation == QStringLiteral("tasks.clearFailed")) {
            manager->clearFailedTasks();
            return success();
        }

        if (operation == QStringLiteral("tasks.getCacheSizes")) {
            ProgressScope scope(this, nullptr, tr("Inspecting Synthesis Cache"),
                                tr("A batch script is calculating synthesis cache sizes."), true);
            if (!scope.isActive())
                return failure(QStringLiteral("core"), QStringLiteral("transactionConflict"));

            auto future = manager->cacheSizes();
            QFutureWatcher<QHash<Synth::SynthesisTaskType, qint64>> watcher;
            const auto outcome = waitWithProgress(
                scope,
                [&] { return future.isFinished(); },
                [&] { future.cancel(); },
                [&](QObject *ctx, const std::function<void()> &wakeup) {
                    QObject::connect(&watcher, &QFutureWatcherBase::finished, ctx, wakeup);
                    watcher.setFuture(future);
                },
                std::nullopt);
            if (outcome.canceled)
                return failure(QStringLiteral("synth"), QStringLiteral("canceled"));
            if (!outcome.finished || future.isCanceled() || future.resultCount() < 1)
                return failure(QStringLiteral("synth"), QStringLiteral("unknown"));

            const auto sizes = future.result();
            auto result = m_engine->newObject();
            result.setProperty(QStringLiteral("pronunciation"), static_cast<double>(sizes.value(Synth::SynthesisTaskType::Pronunciation, 0)));
            result.setProperty(QStringLiteral("phoneme"), static_cast<double>(sizes.value(Synth::SynthesisTaskType::Phoneme, 0)));
            result.setProperty(QStringLiteral("duration"), static_cast<double>(sizes.value(Synth::SynthesisTaskType::Duration, 0)));
            result.setProperty(QStringLiteral("parameter"), static_cast<double>(sizes.value(Synth::SynthesisTaskType::Parameter, 0)));
            result.setProperty(QStringLiteral("audio"), static_cast<double>(sizes.value(Synth::SynthesisTaskType::Audio, 0)));
            return success(result);
        }

        if (operation == QStringLiteral("tasks.clearCache")) {
            const auto stagesVal = args.property(0);
            if (stagesVal.isUndefined()) {
                manager->clearCache();
            } else {
                QList<Synth::SynthesisTaskType> types;
                const quint32 len = stagesVal.property(QStringLiteral("length")).toUInt();
                for (quint32 i = 0; i < len; ++i) {
                    if (const auto parsed = parseStage(stagesVal.property(i).toString()))
                        types.append(*parsed);
                }
                manager->clearCache(types);
            }
            return success();
        }

        if (operation == QStringLiteral("tasks.clearDiagnostics")) {
            manager->clearDiagnostics();
            return success();
        }

        return failure(QStringLiteral("core"), QStringLiteral("unsupportedOperation"));
    }

    QJSValue SynthModuleBridge::handleLocalServer(const QString &operation, const QJSValue &args) {
        auto *synth = Synth::SynthInterface::instance();
        auto *server = synth ? synth->dsspServer() : nullptr;
        if (!server)
            return failure(QStringLiteral("synth"), QStringLiteral("localServerUnavailable"));

        if (operation == QStringLiteral("localServer.getStatus"))
            return success(serverStatusToJs(m_engine, server->status()));

        if (operation == QStringLiteral("localServer.getDevices")) {
            QJSValue error;
            const auto timeoutMs = parseTimeoutMs(args.property(0), error, this);
            if (!error.isUndefined())
                return error;

            ProgressScope scope(this, nullptr, tr("Querying Execution Devices"),
                                tr("A batch script is querying local synthesis server devices."), true);
            if (!scope.isActive())
                return failure(QStringLiteral("core"), QStringLiteral("transactionConflict"));

            auto future = server->probeDevices();
            QFutureWatcher<Synth::DsspDeviceProbeResult> watcher;
            const auto outcome = waitWithProgress(
                scope,
                [&] { return future.isFinished(); },
                [&] { future.cancel(); },
                [&](QObject *ctx, const std::function<void()> &wakeup) {
                    QObject::connect(&watcher, &QFutureWatcherBase::finished, ctx, wakeup);
                    watcher.setFuture(future);
                },
                timeoutMs);
            if (outcome.timedOut)
                return failure(QStringLiteral("synth"), QStringLiteral("timeout"));
            if (outcome.canceled)
                return failure(QStringLiteral("synth"), QStringLiteral("canceled"));
            if (future.isCanceled() || future.resultCount() < 1)
                return failure(QStringLiteral("synth"), QStringLiteral("localServerFailed"));

            const auto probe = future.result();
            if (!probe.available)
                return failure(QStringLiteral("synth"), QStringLiteral("localServerUnavailable"), probe.errorMessage);
            if (!probe.ok)
                return failure(QStringLiteral("synth"), QStringLiteral("localServerFailed"), probe.errorMessage);

            auto providers = m_engine->newArray(static_cast<uint>(probe.catalog.providers.size()));
            for (qsizetype i = 0; i < probe.catalog.providers.size(); ++i) {
                auto p = m_engine->newObject();
                p.setProperty(QStringLiteral("id"), probe.catalog.providers.at(i).id);
                p.setProperty(QStringLiteral("name"), probe.catalog.providers.at(i).name);
                providers.setProperty(static_cast<quint32>(i), p);
            }
            auto devicesByProvider = m_engine->newObject();
            for (auto it = probe.catalog.devicesByProvider.cbegin(); it != probe.catalog.devicesByProvider.cend(); ++it) {
                auto list = m_engine->newArray(static_cast<uint>(it->size()));
                for (qsizetype i = 0; i < it->size(); ++i)
                    list.setProperty(static_cast<quint32>(i), executionDeviceToJs(m_engine, it->at(i)));
                devicesByProvider.setProperty(it.key(), list);
            }
            auto result = m_engine->newObject();
            result.setProperty(QStringLiteral("providers"), providers);
            result.setProperty(QStringLiteral("devicesByProvider"), devicesByProvider);
            result.setProperty(QStringLiteral("defaultDevice"),
                               probe.catalog.defaultDevice
                                   ? executionDeviceToJs(m_engine, *probe.catalog.defaultDevice)
                                   : QJSValue(QJSValue::NullValue));
            return success(result);
        }

        const bool wait = args.property(0).isUndefined() ? true : args.property(0).toBool();
        QJSValue error;
        const auto timeoutMs = parseTimeoutMs(args.property(1), error, this);
        if (!error.isUndefined())
            return error;

        if (operation == QStringLiteral("localServer.start")) {
            if (!server->isConfigured())
                return failure(QStringLiteral("synth"), QStringLiteral("localServerUnavailable"));
            if (server->isPackageOperationActive())
                return failure(QStringLiteral("synth"), QStringLiteral("localServerFailed"), tr("A package operation is currently active."));
            if (server->isRunning() && !server->isTransitioning())
                return success(serverStatusToJs(m_engine, server->status()));
            if (!server->isTransitioning()) {
                if (!server->canStart())
                    return failure(QStringLiteral("synth"), QStringLiteral("localServerFailed"));
                server->start();
            }
            if (!wait) {
                const auto current = server->status();
                if (!current.running && !server->isTransitioning() && !current.lastErrorMessage.isEmpty())
                    return failure(QStringLiteral("synth"), QStringLiteral("localServerFailed"), current.lastErrorMessage);
                return success(serverStatusToJs(m_engine, current));
            }
            ProgressScope scope(this, nullptr, tr("Starting Local Synthesis Server"),
                                tr("A batch script is starting the local synthesis server."), true);
            if (!scope.isActive())
                return failure(QStringLiteral("core"), QStringLiteral("transactionConflict"));

            const auto outcome = waitWithProgress(
                scope,
                [&] { return !server->isTransitioning(); },
                {},
                [&](QObject *ctx, const std::function<void()> &wakeup) {
                    QObject::connect(server, &Synth::DsspServerInterface::statusChanged, ctx, wakeup);
                },
                timeoutMs);
            if (outcome.timedOut)
                return failure(QStringLiteral("synth"), QStringLiteral("timeout"));
            if (outcome.canceled)
                return failure(QStringLiteral("synth"), QStringLiteral("canceled"));
            const auto current = server->status();
            if (!current.running)
                return failure(QStringLiteral("synth"), QStringLiteral("localServerFailed"), current.lastErrorMessage);
            return success(serverStatusToJs(m_engine, current));
        }

        if (operation == QStringLiteral("localServer.stop")) {
            if (server->isPackageOperationActive())
                return failure(QStringLiteral("synth"), QStringLiteral("localServerFailed"), tr("A package operation is currently active."));
            if (!server->isRunning() && !server->isTransitioning())
                return success(serverStatusToJs(m_engine, server->status()));
            if (server->canStop())
                server->stop();
            if (!wait)
                return success(serverStatusToJs(m_engine, server->status()));

            ProgressScope scope(this, nullptr, tr("Stopping Local Synthesis Server"),
                                tr("A batch script is stopping the local synthesis server."), true);
            if (!scope.isActive())
                return failure(QStringLiteral("core"), QStringLiteral("transactionConflict"));

            const auto outcome = waitWithProgress(
                scope,
                [&] { return !server->isRunning() && !server->isTransitioning(); },
                {},
                [&](QObject *ctx, const std::function<void()> &wakeup) {
                    QObject::connect(server, &Synth::DsspServerInterface::statusChanged, ctx, wakeup);
                },
                timeoutMs);
            if (outcome.timedOut)
                return failure(QStringLiteral("synth"), QStringLiteral("timeout"));
            if (outcome.canceled)
                return failure(QStringLiteral("synth"), QStringLiteral("canceled"));
            return success(serverStatusToJs(m_engine, server->status()));
        }

        if (operation == QStringLiteral("localServer.restart")) {
            if (!server->isConfigured())
                return failure(QStringLiteral("synth"), QStringLiteral("localServerUnavailable"));
            if (server->isPackageOperationActive())
                return failure(QStringLiteral("synth"), QStringLiteral("localServerFailed"), tr("A package operation is currently active."));
            if (!server->canRestart() && !server->isTransitioning())
                return failure(QStringLiteral("synth"), QStringLiteral("localServerFailed"));
            server->restart();
            if (!wait) {
                const auto current = server->status();
                if (!current.running && !server->isTransitioning() && !current.lastErrorMessage.isEmpty())
                    return failure(QStringLiteral("synth"), QStringLiteral("localServerFailed"), current.lastErrorMessage);
                return success(serverStatusToJs(m_engine, current));
            }

            ProgressScope scope(this, nullptr, tr("Restarting Local Synthesis Server"),
                                tr("A batch script is restarting the local synthesis server."), true);
            if (!scope.isActive())
                return failure(QStringLiteral("core"), QStringLiteral("transactionConflict"));

            const auto outcome = waitWithProgress(
                scope,
                [&] { return !server->isTransitioning(); },
                {},
                [&](QObject *ctx, const std::function<void()> &wakeup) {
                    QObject::connect(server, &Synth::DsspServerInterface::statusChanged, ctx, wakeup);
                },
                timeoutMs);
            if (outcome.timedOut)
                return failure(QStringLiteral("synth"), QStringLiteral("timeout"));
            if (outcome.canceled)
                return failure(QStringLiteral("synth"), QStringLiteral("canceled"));
            const auto current = server->status();
            if (!current.running)
                return failure(QStringLiteral("synth"), QStringLiteral("localServerFailed"), current.lastErrorMessage);
            return success(serverStatusToJs(m_engine, current));
        }

        return failure(QStringLiteral("core"), QStringLiteral("unsupportedOperation"));
    }

    QJSValue SynthModuleBridge::handlePackages(const QString &operation, const QJSValue &args) {
        auto *synth = Synth::SynthInterface::instance();
        auto *pkgManager = synth ? synth->packageManager() : nullptr;
        if (!pkgManager)
            return failure(QStringLiteral("synth"), QStringLiteral("packageManagerUnavailable"));

        if (operation == QStringLiteral("packages.getOperationActive"))
            return success(pkgManager->isOperationActive());

        if (operation == QStringLiteral("packages.getPackages")) {
            const bool refresh = args.property(0).toBool();
            QJSValue error;
            const auto timeoutMs = parseTimeoutMs(args.property(1), error, this);
            if (!error.isUndefined())
                return error;

            if (!refresh && pkgManager->hasCachedPackages()) {
                const auto cached = pkgManager->cachedPackages();
                auto list = m_engine->newArray(static_cast<uint>(cached.size()));
                for (qsizetype i = 0; i < cached.size(); ++i)
                    list.setProperty(static_cast<quint32>(i), packageSummaryToJs(m_engine, cached.at(i)));
                return success(list);
            }

            ProgressScope scope(this, nullptr, tr("Querying Packages"),
                                tr("A batch script is querying installed synthesis packages."), true);
            if (!scope.isActive())
                return failure(QStringLiteral("core"), QStringLiteral("transactionConflict"));

            auto future = pkgManager->queryPackages(refresh);
            QFutureWatcher<Synth::PackageListResult> watcher;
            const auto outcome = waitWithProgress(
                scope,
                [&] { return future.isFinished(); },
                [&] { future.cancel(); },
                [&](QObject *ctx, const std::function<void()> &wakeup) {
                    QObject::connect(&watcher, &QFutureWatcherBase::finished, ctx, wakeup);
                    watcher.setFuture(future);
                },
                timeoutMs);
            if (outcome.timedOut)
                return failure(QStringLiteral("synth"), QStringLiteral("timeout"));
            if (outcome.canceled)
                return failure(QStringLiteral("synth"), QStringLiteral("canceled"));
            if (future.isCanceled() || future.resultCount() < 1)
                return failure(QStringLiteral("synth"), QStringLiteral("packageManagerFailed"));

            const auto res = future.result();
            if (!res.available)
                return failure(QStringLiteral("synth"), QStringLiteral("packageManagerUnavailable"), res.errorMessage);
            if (!res.ok)
                return failure(QStringLiteral("synth"), QStringLiteral("packageManagerFailed"), res.errorMessage);

            auto list = m_engine->newArray(static_cast<uint>(res.packages.size()));
            for (qsizetype i = 0; i < res.packages.size(); ++i)
                list.setProperty(static_cast<quint32>(i), packageSummaryToJs(m_engine, res.packages.at(i)));
            return success(list);
        }

        if (operation == QStringLiteral("packages.getPackageDetails")) {
            const auto id = args.property(0).toString();
            const auto version = args.property(1).toString();
            QJSValue error;
            const auto timeoutMs = parseTimeoutMs(args.property(2), error, this);
            if (!error.isUndefined())
                return error;

            ProgressScope scope(this, nullptr, tr("Querying Package Details"),
                                tr("A batch script is querying synthesis package details."), true);
            if (!scope.isActive())
                return failure(QStringLiteral("core"), QStringLiteral("transactionConflict"));

            auto future = pkgManager->queryPackageDetails(id, version);
            QFutureWatcher<Synth::PackageDetailsResult> watcher;
            const auto outcome = waitWithProgress(
                scope,
                [&] { return future.isFinished(); },
                [&] { future.cancel(); },
                [&](QObject *ctx, const std::function<void()> &wakeup) {
                    QObject::connect(&watcher, &QFutureWatcherBase::finished, ctx, wakeup);
                    watcher.setFuture(future);
                },
                timeoutMs);
            if (outcome.timedOut)
                return failure(QStringLiteral("synth"), QStringLiteral("timeout"));
            if (outcome.canceled)
                return failure(QStringLiteral("synth"), QStringLiteral("canceled"));
            if (future.isCanceled() || future.resultCount() < 1)
                return failure(QStringLiteral("synth"), QStringLiteral("packageManagerFailed"));

            const auto res = future.result();
            if (!res.available)
                return failure(QStringLiteral("synth"), QStringLiteral("packageManagerUnavailable"), res.errorMessage);
            if (!res.ok)
                return failure(QStringLiteral("synth"), QStringLiteral("packageManagerFailed"), res.errorMessage);
            if (!res.found)
                return success(QJSValue(QJSValue::NullValue));

            const auto &d = res.details;
            auto result = packageSummaryToJs(m_engine, d.summary);
            result.setProperty(QStringLiteral("url"), d.url.isEmpty() ? QJSValue(QJSValue::NullValue) : QJSValue(d.url));
            result.setProperty(QStringLiteral("hasReadme"), d.hasReadme);
            result.setProperty(QStringLiteral("hasLicense"), d.hasLicense);

            auto deps = m_engine->newArray(static_cast<uint>(d.dependencies.size()));
            for (qsizetype i = 0; i < d.dependencies.size(); ++i) {
                auto dep = m_engine->newObject();
                dep.setProperty(QStringLiteral("id"), d.dependencies.at(i).id);
                dep.setProperty(QStringLiteral("version"), d.dependencies.at(i).version);
                deps.setProperty(static_cast<quint32>(i), dep);
            }
            result.setProperty(QStringLiteral("dependencies"), deps);

            auto singers = m_engine->newArray(static_cast<uint>(d.singers.size()));
            for (qsizetype i = 0; i < d.singers.size(); ++i) {
                const auto &s = d.singers.at(i);
                auto item = m_engine->newObject();
                item.setProperty(QStringLiteral("id"), s.id);
                item.setProperty(QStringLiteral("category"), QStringLiteral("singer"));
                item.setProperty(QStringLiteral("name"), s.name);
                item.setProperty(QStringLiteral("interface"), s.interfaceName);
                item.setProperty(QStringLiteral("level"), s.level ? QJSValue(static_cast<double>(*s.level)) : QJSValue(QJSValue::NullValue));
                item.setProperty(QStringLiteral("variant"), s.variant);
                item.setProperty(QStringLiteral("metadataError"),
                                 s.metadataError.isEmpty() ? QJSValue(QJSValue::NullValue) : QJSValue(s.metadataError));
                item.setProperty(QStringLiteral("hasAvatar"), s.hasAvatar);
                item.setProperty(QStringLiteral("hasBackground"), s.hasBackground);
                item.setProperty(QStringLiteral("hasDemoAudio"), s.hasDemoAudio);
                singers.setProperty(static_cast<quint32>(i), item);
            }
            result.setProperty(QStringLiteral("singers"), singers);

            auto others = m_engine->newArray(static_cast<uint>(d.otherContributions.size()));
            for (qsizetype i = 0; i < d.otherContributions.size(); ++i) {
                auto item = m_engine->newObject();
                item.setProperty(QStringLiteral("id"), d.otherContributions.at(i).id);
                item.setProperty(QStringLiteral("category"), d.otherContributions.at(i).category);
                others.setProperty(static_cast<quint32>(i), item);
            }
            result.setProperty(QStringLiteral("otherContributions"), others);
            return success(result);
        }

        return failure(QStringLiteral("core"), QStringLiteral("unsupportedOperation"));
    }

}

#include "moc_SynthModuleBridge.cpp"
