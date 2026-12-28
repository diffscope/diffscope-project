// SPDX-FileCopyrightText: Team OpenVPI
// SPDX-License-Identifier: LGPL-3.0-or-later

#include "AudioModuleBridge.h"

#include <algorithm>
#include <cmath>
#include <cstring>
#include <exception>
#include <limits>
#include <memory>
#include <new>
#include <span>
#include <vector>

#include <QBuffer>
#include <QCoreApplication>
#include <QDir>
#include <QEventLoop>
#include <QFile>
#include <QFileInfo>
#include <QFutureWatcher>
#include <QHash>
#include <QJSEngine>
#include <QJsonValue>
#include <QPointer>
#include <QSaveFile>
#include <QScopeGuard>
#include <QSet>
#include <QTemporaryFile>
#include <QTimer>
#include <QVariant>
#include <QVector>

#include <SVSCraftCore/SVSCraftNamespace.h>

#include <TalcsCore/TransportAudioSource.h>
#include <TalcsFormat/AudioFormatIO.h>
#include <TalcsFormat/FormatManager.h>

#include <dspxmodelORM/AudioClip.h>
#include <dspxmodelORM/ClipSequence.h>
#include <dspxmodelORM/Model.h>
#include <dspxmodelORM/Track.h>
#include <dspxmodelORM/TrackList.h>

#include <notifications/NotificationMessage.h>

#include <coreplugin/ProjectWindowInterface.h>
#include <dspxproject/Document.h>
#include <dspxproject/ProjectDocumentContext.h>
#include <transactional/TransactionController.h>

#include <audio/AudioClipAudioContext.h>
#include <audio/AudioClipImporter.h>
#include <audio/AudioExporter.h>
#include <audio/EffectsUnit.h>
#include <audio/EffectsUnitClass.h>
#include <audio/EffectsUnitCollection.h>
#include <audio/EmbeddedAudio.h>
#include <audio/GlobalAudioContext.h>
#include <audio/ProjectAudioContext.h>
#include <audio/audiofilecodec.h>

#include <batchprocess/BatchProcessInterface.h>
#include <batchprocess/DocumentInterface.h>
#include <batchprocess/FileSystemAccessInterface.h>
#include <batchprocess/ScriptExecutionContext.h>

namespace AudioBatchProcessModule::Internal {

    using namespace BatchProcess;
    using FormatIO = talcs::AudioFormatIO;
    using AbstractIO = talcs::AbstractAudioFormatIO;

    namespace {

        constexpr qint64 MaximumFrames = std::numeric_limits<int>::max() / sizeof(float);
        constexpr qint64 BlockFrames = 4096;

        struct Encoding {
            const char *type;
            const char *sampleFormat;
            const char *codec;
            const char *mimeType;
            Audio::AudioExporterConfig::FileType fileType;
            int option;
            bool lossless;
        };

        const Encoding Encodings[] = {
            {"wav", "float32", "", "audio/wav", Audio::AudioExporterConfig::FT_Wav, 0, true},
            {"wav", "int24", "", "audio/wav", Audio::AudioExporterConfig::FT_Wav, 1, true},
            {"wav", "int16", "", "audio/wav", Audio::AudioExporterConfig::FT_Wav, 2, true},
            {"wav", "uint8", "", "audio/wav", Audio::AudioExporterConfig::FT_Wav, 3, true},
            {"flac", "int24", "", "audio/flac", Audio::AudioExporterConfig::FT_Flac, 0, true},
            {"flac", "int16", "", "audio/flac", Audio::AudioExporterConfig::FT_Flac, 1, true},
            {"flac", "int8", "", "audio/flac", Audio::AudioExporterConfig::FT_Flac, 2, true},
            {"ogg", "", "vorbis", "audio/ogg", Audio::AudioExporterConfig::FT_OggContainer, 0, false},
            {"ogg", "", "opus", "audio/ogg", Audio::AudioExporterConfig::FT_OggContainer, 1, false},
            {"mp3", "", "", "audio/mpeg", Audio::AudioExporterConfig::FT_Mp3, 0, false},
        };

        const Encoding *encoding(const QJSValue &value) {
            const auto type = value.property(QStringLiteral("type")).toString();
            const auto sample = value.property(QStringLiteral("sampleFormat"));
            const auto codec = value.property(QStringLiteral("codec"));
            const auto it = std::ranges::find_if(Encodings, [&](const auto &entry) {
                return type == QLatin1String(entry.type) && (sample.isUndefined() ? QString() : sample.toString()) == QLatin1String(entry.sampleFormat) && (codec.isUndefined() ? QString() : codec.toString()) == QLatin1String(entry.codec);
            });
            return it == std::end(Encodings) ? nullptr : &*it;
        }

        bool openReader(AbstractIO *io) {
            return io && (io->openMode().testFlag(AbstractIO::Read) || io->open(AbstractIO::Read)) && std::isfinite(io->sampleRate()) && io->sampleRate() > 0 && io->channelCount() > 0 && io->channelCount() <= 4096 && io->length() >= 0 && io->length() <= 9007199254740991LL;
        }

        std::unique_ptr<AbstractIO> openFileReader(const QString &filePath, const QVariant &userData = {}, const QString &entryClass = {}) {
            std::unique_ptr<AbstractIO> io(Audio::GlobalAudioContext::formatManager()->getFormatLoad(filePath, userData, entryClass));
            if (!openReader(io.get())) {
                io.reset();
            }
            return io;
        }

        QJSValue audioInfo(QJSEngine *engine, const Audio::AudioFileInfo &info) {
            if (!std::isfinite(info.sampleRate) || info.sampleRate <= 0 || info.channelCount <= 0 || info.frameCount < 0 || info.frameCount > 9007199254740991LL) {
                return QJSValue(QJSValue::NullValue);
            }
            auto result = engine->newObject();
            result.setProperty(QStringLiteral("sampleRate"), info.sampleRate);
            result.setProperty(QStringLiteral("channelCount"), info.channelCount);
            result.setProperty(QStringLiteral("frameCount"), double(info.frameCount));
            result.setProperty(QStringLiteral("durationMilliseconds"), double(info.frameCount) * 1000 / info.sampleRate);
            result.setProperty(QStringLiteral("format"), info.format);
            result.setProperty(QStringLiteral("sampleFormat"), info.sampleFormat.isEmpty() ? QJSValue(QJSValue::NullValue) : QJSValue(info.sampleFormat));
            return result;
        }

        class PcmOutput : public AbstractIO {
        public:
            PcmOutput(int channels, double rate) : m_channels(channels), m_rate(rate), m_data(channels) {}

            bool open(OpenMode mode) override { m_mode = mode; return mode == Write; }
            OpenMode openMode() const override { return m_mode; }
            void close() override { m_mode = NotOpen; }
            int format() const override { return FormatIO::FLOAT; }
            void setFormat(int) override {}
            int channelCount() const override { return m_channels; }
            void setChannelCount(int) override {}
            double sampleRate() const override { return m_rate; }
            void setSampleRate(double) override {}
            qint64 length() const override { return m_frames; }
            qint64 pos() const override { return m_frames; }
            qint64 seek(qint64 position) override { return position == m_frames ? position : -1; }
            qint64 read(float *, qint64) override { return 0; }
            qint64 write(const float *data, qint64 frames) override {
                if (frames < 0 || frames > MaximumFrames / m_channels - m_frames || !std::ranges::all_of(std::span(data, frames * m_channels), [](float sample) { return std::isfinite(sample); })) {
                    return 0;
                }
                try {
                    for (int channel = 0; channel < m_channels; ++channel) {
                        auto &samples = m_data[channel];
                        samples.resize((m_frames + frames) * sizeof(float));
                        for (qint64 frame = 0; frame < frames; ++frame) {
                            std::memcpy(samples.data() + (m_frames + frame) * sizeof(float), data + frame * m_channels + channel, sizeof(float));
                        }
                    }
                } catch (const std::bad_alloc &) {
                    return 0;
                }
                m_frames += frames;
                return frames;
            }

            QJSValue result(QJSEngine *engine) const {
                auto result = engine->newObject();
                auto channels = engine->newArray(m_channels);
                for (int channel = 0; channel < m_channels; ++channel) {
                    channels.setProperty(channel, engine->toScriptValue(m_data[channel]));
                }
                result.setProperty(QStringLiteral("sampleRate"), m_rate);
                result.setProperty(QStringLiteral("channels"), channels);
                return result;
            }

        private:
            int m_channels;
            double m_rate;
            QList<QByteArray> m_data;
            OpenMode m_mode = NotOpen;
            qint64 m_frames{};
        };

        bool decode(AbstractIO *io, qint64 start, qint64 length, PcmOutput &output, QJSEngine *engine) {
            if (!length) {
                return true;
            }
            if (io->seek(start) != start) {
                return false;
            }
            QVector<float> block(BlockFrames * io->channelCount());
            for (qint64 remaining = length; remaining > 0;) {
                const auto frames = std::min(remaining, BlockFrames);
                if (engine->isInterrupted() || io->read(block.data(), frames) != frames || output.write(block.constData(), frames) != frames) {
                    return false;
                }
                remaining -= frames;
            }
            return true;
        }

        bool validInteger(double value, double maximum) {
            return std::isfinite(value) && value >= 0 && value <= maximum && std::trunc(value) == value;
        }

        DspxProject::Document *document(Core::ProjectWindowInterface *window) {
            return window ? window->projectDocumentContext()->document() : nullptr;
        }

        QString undoName(const char *name, int count = -1) {
            return QCoreApplication::translate("Audio::Internal::AudioClipAddOn", name, nullptr, count);
        }

        void setOutputFormat(FormatIO &io, const Encoding &format, double sampleRate, int channels) {
            io.setFormat(Audio::AudioExporterConfig::formatCode(format.fileType, format.option));
            io.setSampleRate(sampleRate);
            io.setChannelCount(channels);
        }

        bool waitForPreparation(QFuture<Audio::EmbeddedAudio::Prepared> &future, QJSEngine *engine) {
            QFutureWatcher<Audio::EmbeddedAudio::Prepared> watcher;
            QEventLoop loop;
            QObject::connect(&watcher, &QFutureWatcherBase::finished, &loop, &QEventLoop::quit);
            QTimer cancellation;
            QObject::connect(&cancellation, &QTimer::timeout, &loop, [&] {
                if (engine->isInterrupted()) {
                    future.cancel();
                    cancellation.stop();
                }
            });
            cancellation.start(50);
            watcher.setFuture(future);
            if (!future.isFinished()) {
                loop.exec();
            }
            return !future.isCanceled() && !engine->isInterrupted() && future.resultCount() == 1;
        }

    }

    AudioModuleBridge::AudioModuleBridge(ScriptExecutionContext *context, QJSEngine *engine)
        : QObject(engine), m_context(context), m_engine(engine) {
    }

    QJSValue AudioModuleBridge::success(const QJSValue &value) const {
        auto result = m_engine->newObject();
        result.setProperty(QStringLiteral("ok"), true);
        result.setProperty(QStringLiteral("value"), value);
        return result;
    }

    QJSValue AudioModuleBridge::failure(const QString &category, const QString &code, const QString &message, const QString &path) const {
        auto result = m_engine->newObject();
        result.setProperty(QStringLiteral("ok"), false);
        result.setProperty(QStringLiteral("category"), category);
        result.setProperty(QStringLiteral("code"), code);
        result.setProperty(QStringLiteral("operation"), m_operation);
        result.setProperty(QStringLiteral("message"), message.isEmpty() ? code : message);
        result.setProperty(QStringLiteral("path"), path.isEmpty() ? QJSValue(QJSValue::NullValue) : QJSValue(path));
        return result;
    }

    QJSValue AudioModuleBridge::fileFailure(const FileSystemError &error) const {
        static const char *codes[] = {"unknown", "notFound", "alreadyExists", "notFile", "notDirectory", "notEmpty", "invalidPath", "invalidState", "readOnly", "busy", "outOfSpace", "crossDevice", "notSupported", "tooLarge", "io", "encoding", "unknown"};
        return failure(error.kind == FileSystemErrorKind::PermissionDenied ? QStringLiteral("permission") : QStringLiteral("file"), QString::fromLatin1(codes[int(error.code)]), error.message, error.path);
    }

    FileSystemHandle AudioModuleBridge::file(const QJSValue &value, FileAccessMode access, QJSValue &error) {
        auto *fs = FileSystemAccessInterface::instance();
        FileSystemError fsError;
        FileSystemHandle handle;
        if (!fs->fromJavaScriptValue(m_context, value, &handle, FileSystemHandle::File, &fsError) || !fs->validateHandle(m_context, handle, access, FileSystemHandle::File, &fsError)) {
            error = fileFailure(fsError);
            return {};
        }
        return handle;
    }

    Core::ProjectWindowInterface *AudioModuleBridge::project(const QJSValue &value) const {
        auto *window = qobject_cast<Core::ProjectWindowInterface *>(DocumentInterface::instance()->unwrapObject(m_context, value));
        return window && !window->isEffectivelyClosed() ? window : nullptr;
    }

    Core::ProjectWindowInterface *AudioModuleBridge::project(QObject *entity) const {
        auto *doc = DocumentInterface::instance()->documentForObject(entity);
        return doc ? Core::ProjectWindowInterface::of(doc) : nullptr;
    }

    dspx::AudioClip *AudioModuleBridge::clip(const QJSValue &value) const {
        return qobject_cast<dspx::AudioClip *>(DocumentInterface::instance()->unwrapObject(m_context, value));
    }

    dspx::Track *AudioModuleBridge::track(const QJSValue &value) const {
        return qobject_cast<dspx::Track *>(DocumentInterface::instance()->unwrapObject(m_context, value));
    }

    QJSValue AudioModuleBridge::invoke(const QString &operation, const QJSValue &args, const QByteArray &bytes) {
        m_operation = operation;
        if (!m_context->isExecuting()) {
            return failure(QStringLiteral("core"), QStringLiteral("invalidState"));
        }
        const BatchProcessInterface::ScopedWatchdogPause watchdogPause;
        try {
            if (operation == QStringLiteral("getFileInfo") || operation == QStringLiteral("decodeAudio")) {
                return sourceInfo(args, bytes, operation == QStringLiteral("decodeAudio"));
            }
            if (operation == QStringLiteral("getClipInfo") || operation == QStringLiteral("readClipAudio")) {
                return clipInfo(args, operation == QStringLiteral("readClipAudio"));
            }
            if (operation == QStringLiteral("importAudioClip") || operation == QStringLiteral("replaceAudioClip") || operation == QStringLiteral("relinkAudioClip") || operation == QStringLiteral("updateAudioClipDigest")) {
                return editClip(args);
            }
            if (operation == QStringLiteral("embedAudioClips")) {
                return embed(args);
            }
            if (operation == QStringLiteral("extractEmbeddedAudio") || operation == QStringLiteral("linkEmbeddedAudioToFile")) {
                return extract(args, operation == QStringLiteral("linkEmbeddedAudioToFile"));
            }
            if (operation == QStringLiteral("encodeAudio") || operation == QStringLiteral("getExportFormats")) {
                return encode(args, bytes);
            }
            if (operation == QStringLiteral("renderAudio") || operation == QStringLiteral("exportAudio") || operation == QStringLiteral("previewExport")) {
                return mix(args);
            }
            if (operation == QStringLiteral("getEffectTypes") || operation == QStringLiteral("getEffectType") || operation == QStringLiteral("getDefaultEffectData")) {
                return effects(args);
            }
            if (operation == QStringLiteral("getPlaybackState") || operation == QStringLiteral("play") || operation == QStringLiteral("pause") || operation == QStringLiteral("stop")) {
                return playback(args);
            }
            return failure(QStringLiteral("core"), QStringLiteral("unsupportedOperation"));
        } catch (const std::exception &error) {
            return failure(QStringLiteral("audio"), QStringLiteral("unknown"), QString::fromUtf8(error.what()));
        }
    }

    Notifications::NotificationMessage *AudioModuleBridge::progressMessage() {
        if (!m_progressMessage) {
            m_progressMessage = new Notifications::NotificationMessage(this);
            m_progressMessage->setIcon(SVS::SVSCraft::Information);
            m_progressMessage->setTitle(tr("Rendering Audio"));
            m_progressMessage->setText(tr("A batch script is rendering audio."));
            m_progressMessage->setClosable(false);
            m_progressMessage->setHasProgress(true);
            m_progressMessage->setProgressAbortable(true);
        }
        return m_progressMessage;
    }

    QJSValue AudioModuleBridge::sourceInfo(const QJSValue &args, const QByteArray &bytes, bool read) {
        QBuffer buffer;
        QTemporaryFile temporary;
        QString path;
        std::unique_ptr<AbstractIO> io;
        if (args.property(0).isNull()) {
            buffer.setData(bytes);
            buffer.open(QIODevice::ReadOnly);
            io = std::make_unique<FormatIO>(&buffer);
            if (!openReader(io.get())) {
                io.reset();
                if (!temporary.open() || temporary.write(bytes) != bytes.size() || !temporary.flush()) {
                    return failure(QStringLiteral("audio"), QStringLiteral("decodeFailed"));
                }
                path = temporary.fileName();
                temporary.close();
                io = openFileReader(path);
            }
        } else {
            QJSValue error;
            const auto handle = file(args.property(0), FileAccessMode::Read, error);
            if (!handle.isValid()) {
                return error;
            }
            path = handle.path();
            io = openFileReader(path);
        }
        if (!io) {
            return failure(QStringLiteral("audio"), QStringLiteral("unsupportedFormat"));
        }
        if (!read) {
            return success(audioInfo(m_engine, Audio::audioFileInfo(*io)));
        }
        return decodeBuffer(io.get(), args.property(1));
    }

    QJSValue AudioModuleBridge::decodeBuffer(AbstractIO *io, const QJSValue &range) const {
        const auto start = range.isUndefined() ? 0.0 : range.property(QStringLiteral("start")).toNumber();
        const auto length = range.isUndefined() ? double(io->length()) : range.property(QStringLiteral("length")).toNumber();
        if (!validInteger(start, double(io->length())) || !validInteger(length, double(io->length()) - start) || length > MaximumFrames / io->channelCount()) {
            return failure(QStringLiteral("range"), QStringLiteral("invalidRange"));
        }
        PcmOutput output(io->channelCount(), io->sampleRate());
        if (!decode(io, qint64(start), qint64(length), output, m_engine)) {
            return failure(QStringLiteral("audio"), QStringLiteral("decodeFailed"));
        }
        return success(output.result(m_engine));
    }

    QJSValue AudioModuleBridge::clipInfo(const QJSValue &args, bool read) {
        auto *target = clip(args.property(0));
        auto *audio = target ? Audio::AudioClipAudioContext::of(target) : nullptr;
        if (!audio) {
            return failure(QStringLiteral("core"), QStringLiteral("invalidObject"));
        }
        const auto path = target->path();
        const auto embedded = !path.embeddedKey.isEmpty();
        if (read) {
            Core::TransactionController::ScopedReadLock lock(document(audio->windowHandle())->transactionController());
            if (!lock) {
                return failure(QStringLiteral("core"), QStringLiteral("transactionConflict"));
            }
            auto io = openFileReader(audio->realAudioPath(),
                embedded ? QVariant() : path.userData,
                embedded ? QString() : path.formatEntryClassName);
            if (!io) {
                return failure(QStringLiteral("audio"), QStringLiteral("sourceUnavailable"));
            }
            return decodeBuffer(io.get(), args.property(1));
        }
        static const char *statuses[] = {"unknown", "ready", "fileNotFound", "fileLoadFailed", "fileMoved", "fileContentChanged", "embeddedAudioUnavailable"};
        auto result = m_engine->newObject();
        result.setProperty(QStringLiteral("status"), QString::fromLatin1(statuses[audio->status()]));
        result.setProperty(QStringLiteral("embedded"), embedded);
        result.setProperty(QStringLiteral("resolvedPath"), embedded || audio->realAudioPath().isEmpty() ? QJSValue(QJSValue::NullValue) : QJSValue(audio->realAudioPath()));
        result.setProperty(QStringLiteral("embeddedCompression"), embedded && !audio->realAudioPath().isEmpty() && audio->status() != Audio::AudioClipAudioContext::EmbeddedAudioUnavailable ? QJSValue(audio->embeddedLossless() ? QStringLiteral("lossless") : QStringLiteral("lossy")) : QJSValue(QJSValue::NullValue));
        result.setProperty(QStringLiteral("sourceInfo"), audioInfo(m_engine, audio->sourceInfo()));
        return success(result);
    }

    QJSValue AudioModuleBridge::editClip(const QJSValue &args) {
        const auto importing = m_operation == QStringLiteral("importAudioClip");
        auto *targetTrack = importing ? track(args.property(0)) : nullptr;
        auto *target = importing ? nullptr : clip(args.property(0));
        auto *window = project(importing ? static_cast<QObject *>(targetTrack) : static_cast<QObject *>(target));
        if (!window) {
            return failure(QStringLiteral("core"), QStringLiteral("invalidObject"));
        }
        const QPointer<DspxProject::Document> doc(document(window));
        auto *documents = DocumentInterface::instance();
        if (!documents->ownsWriteTransaction(m_context, doc)) {
            return failure(QStringLiteral("core"), QStringLiteral("transactionConflict"));
        }
        const auto exceptions = std::uncaught_exceptions();
        const auto abort = qScopeGuard([&] {
            if (std::uncaught_exceptions() > exceptions && doc) {
                documents->abortWriteTransaction(m_context, doc);
            }
        });
        QJSValue error;
        const auto handle = file(args.property(1), FileAccessMode::Read, error);
        if (!handle.isValid()) {
            return error;
        }
        if (importing || m_operation == QStringLiteral("replaceAudioClip")) {
            Audio::AudioClipImporter importer(window);
            if (!importer.openFile(handle.path(), Audio::AudioClipImporter::OpenMode::Automatic)) {
                return failure(QStringLiteral("audio"), QStringLiteral("decodeFailed"));
            }
            if (importing) {
                const auto options = args.property(2);
                const auto name = options.property(QStringLiteral("name"));
                const auto position = options.property(QStringLiteral("position")).toNumber();
                if (!validInteger(position, std::numeric_limits<int>::max() - 1)) {
                    return failure(QStringLiteral("range"), QStringLiteral("invalidRange"));
                }
                auto *newClip = importer.insertClip(targetTrack, int(position), name.isUndefined() ? QFileInfo(handle.path()).completeBaseName() : name.toString());
                if (!newClip) {
                    return failure(QStringLiteral("audio"), QStringLiteral("unknown"));
                }
                const auto wrapper = documents->toJavaScriptValue(m_context, newClip);
                if (!wrapper.isObject()) {
                    documents->abortWriteTransaction(m_context, doc);
                    return failure(QStringLiteral("core"), QStringLiteral("invalidObject"));
                }
                return success(wrapper);
            }
            const auto result = importer.replaceClip(target);
            return result == Audio::AudioClipImporter::ReplaceResult::Failed ? failure(QStringLiteral("audio"), QStringLiteral("unknown")) : success(result == Audio::AudioClipImporter::ReplaceResult::Replaced);
        }
        auto path = target->path();
        if (!path.embeddedKey.isEmpty()) {
            return failure(QStringLiteral("audio"), QStringLiteral("sourceUnavailable"));
        }
        const auto candidate = Audio::AudioClipImporter::createAudioPath(window, handle.path(), path.userData, path.formatEntryClassName);
        if (candidate.digest.isEmpty()) {
            return failure(QStringLiteral("audio"), QStringLiteral("sourceUnavailable"));
        }
        if (m_operation == QStringLiteral("relinkAudioClip")) {
            if (path.digest.isEmpty() || path.digest.compare(candidate.digest, Qt::CaseInsensitive) != 0) {
                return failure(QStringLiteral("audio"), QStringLiteral("contentMismatch"));
            }
            Audio::AudioClipImporter::updateAudioPathLocation(window, &path, handle.path());
        } else {
            const auto stored = QFileInfo(QDir(path.absoluteDir).filePath(path.fileName)).canonicalFilePath();
            if (stored != QFileInfo(handle.path()).canonicalFilePath()) {
                return failure(QStringLiteral("audio"), QStringLiteral("contentMismatch"));
            }
            path.digest = candidate.digest;
        }
        const auto changed = path != target->path();
        if (changed) {
            target->setPath(path);
        }
        return success(changed);
    }

    QJSValue AudioModuleBridge::embed(const QJSValue &args) {
        const auto values = args.property(0);
        const auto options = args.property(1);
        const auto count = values.property(QStringLiteral("length")).toUInt();
        if (!count) {
            return success(false);
        }
        QPointer<Core::ProjectWindowInterface> window;
        QList<QPointer<dspx::AudioClip>> targets;
        QSet<dspx::AudioClip *> seen;
        for (uint i = 0; i < count; ++i) {
            auto *target = clip(values.property(i));
            auto *owner = project(target);
            if (!owner || (window && owner != window)) {
                return failure(QStringLiteral("core"), QStringLiteral("invalidObject"));
            }
            window = owner;
            if (!seen.contains(target) && target->path().embeddedKey.isEmpty()) {
                targets.append(target);
                seen.insert(target);
            }
        }
        const QPointer<DspxProject::Document> doc(document(window));
        Core::TransactionController::ScopedReadLock lock(doc->transactionController());
        if (!lock) {
            return failure(QStringLiteral("core"), QStringLiteral("transactionConflict"));
        }
        if (targets.isEmpty()) {
            return success(false);
        }
        const auto compression = options.property(QStringLiteral("compression")).toString() == QStringLiteral("lossy") ? Audio::EmbeddedAudio::Compression::Lossy : Audio::EmbeddedAudio::Compression::Lossless;
        QList<Audio::EmbeddedAudio::Prepared> prepared;
        for (const auto &target : targets) {
            auto *audio = target ? Audio::AudioClipAudioContext::of(target) : nullptr;
            if (!audio || audio->realAudioPath().isEmpty()) {
                return failure(QStringLiteral("audio"), QStringLiteral("sourceUnavailable"));
            }
            const auto path = target->path();
            auto future = Audio::EmbeddedAudio::prepare(audio->realAudioPath(), path.userData, path.formatEntryClassName, compression);
            if (!waitForPreparation(future, m_engine)) {
                return failure(QStringLiteral("audio"), QStringLiteral("cancelled"));
            }
            if (!window || !doc || !lock) {
                return failure(QStringLiteral("core"), QStringLiteral("invalidObject"));
            }
            auto result = future.result();
            if (!result.error().isEmpty()) {
                return failure(QStringLiteral("audio"), QStringLiteral("encodeFailed"), result.error());
            }
            prepared.append(result);
        }
        auto *store = Audio::EmbeddedAudio::of(window->projectDocumentContext());
        QList<Audio::EmbeddedAudio::Conflict> conflicts;
        for (const auto &audio : prepared) {
            conflicts.append(store->conflict(audio));
        }
        lock.release();
        const auto result = store->apply(prepared, conflicts, undoName("Embedding %Ln audio clip(s)", static_cast<int>(prepared.size())), [&targets](const QList<dspx::AudioPathInfo> &paths) {
            for (qsizetype index = 0; index < paths.size(); ++index) {
                targets.at(index)->setPath(paths.at(index));
            }
            return true;
        }, options.property(QStringLiteral("allowDowngrade")).toBool());
        using Result = Audio::EmbeddedAudio::ApplyResult;
        switch (result) {
            case Result::Applied: return success(true);
            case Result::NoChange: return success(false);
            case Result::Busy:
            case Result::Stale: return failure(QStringLiteral("core"), QStringLiteral("transactionConflict"));
            case Result::DowngradeRequired: return failure(QStringLiteral("audio"), QStringLiteral("compressionConflict"));
            case Result::WriteFailed: return failure(QStringLiteral("audio"), QStringLiteral("encodeFailed"));
        }
        return failure(QStringLiteral("audio"), QStringLiteral("unknown"));
    }

    QJSValue AudioModuleBridge::extract(const QJSValue &args, bool link) {
        auto *target = clip(args.property(0));
        auto *audio = target ? Audio::AudioClipAudioContext::of(target) : nullptr;
        if (!audio || target->path().embeddedKey.isEmpty()) {
            return failure(QStringLiteral("audio"), QStringLiteral("sourceUnavailable"));
        }
        auto *window = audio->windowHandle();
        auto *doc = document(window);
        Core::TransactionController::ScopedReadLock lock(doc->transactionController());
        if (!lock) {
            return failure(QStringLiteral("core"), QStringLiteral("transactionConflict"));
        }
        QJSValue error;
        const auto destination = file(args.property(1), FileAccessMode::Write, error);
        if (!destination.isValid()) {
            return error;
        }
        const auto key = target->path().embeddedKey;
        auto *store = Audio::EmbeddedAudio::of(window->projectDocumentContext());
        if (store->filePath(key).isEmpty()) {
            return failure(QStringLiteral("audio"), QStringLiteral("sourceUnavailable"));
        }
        const auto suffix = audio->embeddedLossless() ? QStringLiteral("wav") : QStringLiteral("ogg");
        if (QFileInfo(destination.path()).suffix().compare(suffix, Qt::CaseInsensitive) != 0) {
            return failure(QStringLiteral("audio"), QStringLiteral("unsupportedFormat"));
        }
        const auto overwrite = args.property(2).property(QStringLiteral("overwrite")).toBool();
        if (!overwrite && QFileInfo::exists(destination.path())) {
            return failure(QStringLiteral("file"), QStringLiteral("alreadyExists"), {}, destination.path());
        }
        if (!store->extractToFile(key, destination.path(), overwrite)) {
            return failure(QStringLiteral("file"), QStringLiteral("io"), {}, destination.path());
        }
        if (link) {
            const auto path = Audio::AudioClipImporter::createAudioPath(window, destination.path(), {}, {});
            if (path.digest.isEmpty()) {
                return failure(QStringLiteral("audio"), QStringLiteral("sourceUnavailable"));
            }
            lock.release();
            if (!doc->transactionController()->beginScopedTransaction(undoName("Relinking audio clip"), [target, &path] {
                    target->setPath(path);
                    return true;
                })) {
                return failure(QStringLiteral("core"), QStringLiteral("transactionConflict"));
            }
        }
        return success();
    }

    QJSValue AudioModuleBridge::encode(const QJSValue &args, const QByteArray &bytes) {
        if (m_operation == QStringLiteral("getExportFormats")) {
            const auto available = FormatIO::availableFormats();
            auto result = m_engine->newArray();
            uint index = 0;
            for (const auto &entry : Encodings) {
                const auto code = Audio::AudioExporterConfig::formatCode(entry.fileType, entry.option);
                if (!std::ranges::any_of(available, [code](const auto &major) {
                        return major.majorFormat == (code & FormatIO::MajorFormatMask) && std::ranges::any_of(major.subtypes, [code](const auto &subtype) {
                            return subtype.subtype == (code & FormatIO::SubtypeMask);
                        });
                    })) {
                    continue;
                }
                auto format = m_engine->newObject();
                format.setProperty(QStringLiteral("type"), QString::fromLatin1(entry.type));
                if (*entry.sampleFormat) {
                    format.setProperty(QStringLiteral("sampleFormat"), QString::fromLatin1(entry.sampleFormat));
                }
                if (*entry.codec) {
                    format.setProperty(QStringLiteral("codec"), QString::fromLatin1(entry.codec));
                }
                auto info = m_engine->newObject();
                info.setProperty(QStringLiteral("format"), format);
                const auto formatName = QString::fromLatin1(entry.type).toUpper();
                const auto optionNames = Audio::AudioExporterConfig::formatOptionsOfType(entry.fileType);
                info.setProperty(QStringLiteral("name"), optionNames.isEmpty() ? formatName : formatName + u' ' + optionNames.value(entry.option));
                info.setProperty(QStringLiteral("extension"), Audio::AudioExporterConfig::extensionOfType(entry.fileType, entry.option));
                info.setProperty(QStringLiteral("mimeType"), QString::fromLatin1(entry.mimeType));
                info.setProperty(QStringLiteral("lossless"), entry.lossless);
                result.setProperty(index++, info);
            }
            return success(result);
        }
        const auto options = args.property(0);
        const auto *format = encoding(options);
        if (!format) {
            return failure(QStringLiteral("audio"), QStringLiteral("unsupportedFormat"));
        }
        const auto channelValue = args.property(1).toNumber();
        const auto sampleRate = args.property(2).toNumber();
        if (!validInteger(channelValue, 4096) || channelValue < 1 || !validInteger(sampleRate, std::numeric_limits<int>::max()) || sampleRate < 1) {
            return failure(QStringLiteral("range"), QStringLiteral("invalidBuffer"));
        }
        const auto channels = int(channelValue);
        if (bytes.size() % (channels * sizeof(float)) != 0) {
            return failure(QStringLiteral("range"), QStringLiteral("invalidBuffer"));
        }
        QBuffer stream;
        stream.open(QIODevice::ReadWrite);
        FormatIO io(&stream);
        setOutputFormat(io, *format, sampleRate, channels);
        if (!io.open(AbstractIO::Write)) {
            return failure(QStringLiteral("audio"), QStringLiteral("unsupportedFormat"), io.errorString());
        }
        if (format->fileType == Audio::AudioExporterConfig::FT_Wav && format->option == 0) {
            io.setAutoClip(false);
        }
        io.setCompressionLevel(0.01 * (100 - options.property(QStringLiteral("quality")).toInt()));
        const auto total = qint64(bytes.size() / (channels * sizeof(float)));
        QVector<float> block(BlockFrames * channels);
        for (qint64 position = 0; position < total;) {
            const auto frames = std::min(total - position, BlockFrames);
            std::memcpy(block.data(), bytes.constData() + position * channels * sizeof(float), frames * channels * sizeof(float));
            if (!std::ranges::all_of(std::span(block.constData(), frames * channels), [](float sample) { return std::isfinite(sample); })) {
                return failure(QStringLiteral("range"), QStringLiteral("invalidBuffer"));
            }
            if (m_engine->isInterrupted() || io.write(block.constData(), frames) != frames) {
                return failure(QStringLiteral("audio"), QStringLiteral("encodeFailed"), io.errorString());
            }
            position += frames;
        }
        io.close();
        return success(m_engine->toScriptValue(stream.data()));
    }

    QJSValue AudioModuleBridge::mix(const QJSValue &args) {
        auto *window = project(args.property(0));
        if (!window) {
            return failure(QStringLiteral("core"), QStringLiteral("invalidObject"));
        }
        auto *doc = document(window);
        Core::TransactionController::ScopedReadLock lock(doc->transactionController());
        if (!lock) {
            return failure(QStringLiteral("core"), QStringLiteral("transactionConflict"));
        }
        const auto options = args.property(1);
        const auto render = m_operation == QStringLiteral("renderAudio");
        const auto preview = m_operation == QStringLiteral("previewExport");
        const auto mode = options.property(QStringLiteral("mixingMode")).toString();
        const auto mixed = render || mode == QStringLiteral("mixed");
        const auto range = options.property(QStringLiteral("range"));
        const auto startValue = range.isUndefined() ? 0.0 : range.property(QStringLiteral("start")).toNumber();
        const auto lengthValue = range.isUndefined() ? double(doc->endOfAllClips()) : range.property(QStringLiteral("length")).toNumber();
        const auto sampleRate = options.property(QStringLiteral("sampleRate")).toNumber();
        const auto channelValue = options.property(QStringLiteral("channelCount")).toNumber();
        if (!validInteger(startValue, std::numeric_limits<int>::max()) || !validInteger(lengthValue, std::numeric_limits<int>::max() - startValue) || !std::isfinite(sampleRate) || sampleRate <= 0 || sampleRate > std::numeric_limits<int>::max() || (!render && !validInteger(sampleRate, std::numeric_limits<int>::max())) || (channelValue != 1 && channelValue != 2)) {
            return failure(QStringLiteral("range"), QStringLiteral("invalidRange"));
        }
        const auto start = int(startValue);
        const auto length = int(lengthValue);
        const auto channels = int(channelValue);
        const auto allTracks = doc->model()->tracks()->items();
        QList<int> sourceIndexes;
        QList<FileSystemHandle> destinations;
        QList<QJSValue> outputTracks;
        QSet<QString> paths;
        QJSValue error;
        const auto appendTrack = [&](const QJSValue &value) {
            auto *item = track(value);
            const auto index = allTracks.indexOf(item);
            if (index < 0 || sourceIndexes.contains(index)) {
                return false;
            }
            sourceIndexes.append(index);
            return true;
        };
        const auto appendFile = [&](const QJSValue &value) {
            const auto handle = file(value, FileAccessMode::Write, error);
            if (!handle.isValid()) {
                return false;
            }
            if (paths.contains(handle.path())) {
                error = failure(QStringLiteral("file"), QStringLiteral("alreadyExists"), {}, handle.path());
                return false;
            }
            paths.insert(handle.path());
            destinations.append(handle);
            return true;
        };
        if (mixed) {
            const auto tracks = options.property(QStringLiteral("tracks"));
            if (tracks.isUndefined()) {
                for (qsizetype i = 0; i < allTracks.size(); ++i) {
                    sourceIndexes.append(i);
                }
            } else {
                for (uint i = 0; i < tracks.property(QStringLiteral("length")).toUInt(); ++i) {
                    if (!appendTrack(tracks.property(i))) {
                        return failure(QStringLiteral("core"), QStringLiteral("invalidData"));
                    }
                }
            }
            if (!render) {
                if (!appendFile(options.property(QStringLiteral("destination")))) {
                    return error;
                }
                outputTracks.append(QJSValue(QJSValue::NullValue));
            }
        } else {
            const auto outputs = options.property(QStringLiteral("outputs"));
            for (uint i = 0; i < outputs.property(QStringLiteral("length")).toUInt(); ++i) {
                const auto output = outputs.property(i);
                const auto value = output.property(QStringLiteral("track"));
                if (!appendTrack(value)) {
                    return failure(QStringLiteral("core"), QStringLiteral("invalidData"));
                }
                if (!appendFile(output.property(QStringLiteral("destination")))) {
                    return error;
                }
                outputTracks.append(value);
            }
        }
        auto resultFiles = m_engine->newArray(destinations.size());
        auto result = m_engine->newObject();
        const auto overwrite = options.property(QStringLiteral("overwrite")).toBool();
        for (qsizetype i = 0; i < destinations.size(); ++i) {
            const auto &destination = destinations.at(i);
            const auto exists = QFileInfo::exists(destination.path());
            auto item = m_engine->newObject();
            item.setProperty(QStringLiteral("track"), outputTracks.at(i));
            item.setProperty(QStringLiteral("path"), destination.path());
            if (preview) {
                item.setProperty(QStringLiteral("exists"), exists);
            } else if (exists && !overwrite) {
                return failure(QStringLiteral("file"), QStringLiteral("alreadyExists"), {}, destination.path());
            }
            resultFiles.setProperty(uint(i), item);
        }
        if (preview) {
            result.setProperty(QStringLiteral("range"), m_engine->toScriptValue(QVariantMap{{"start", start}, {"length", length}}));
            result.setProperty(QStringLiteral("files"), resultFiles);
            return success(result);
        }
        const auto *format = render ? &Encodings[0] : encoding(options.property(QStringLiteral("format")));
        if (!format) {
            return failure(QStringLiteral("audio"), QStringLiteral("unsupportedFormat"));
        }
        if (m_progressActive) {
            return failure(QStringLiteral("core"), QStringLiteral("transactionConflict"));
        }
        m_progressActive = true;
        auto *message = progressMessage();
        message->setProgress(0.0);
        window->sendNotification(message, Core::ProjectWindowInterface::NormalBubble);
        const auto progressGuard = qScopeGuard([this] {
            m_progressActive = false;
            if (m_progressMessage) {
                m_progressMessage->close();
            }
        });
        Audio::AudioExporter exporter(window);
        Audio::AudioExporterConfig config;
        config.setFileType(format->fileType);
        config.setFormatOption(format->option);
        config.setFormatQuality(render ? 100 : options.property(QStringLiteral("format")).property(QStringLiteral("quality")).toInt());
        config.setFormatSampleRate(sampleRate);
        config.setFormatMono(channels == 1);
        config.setMixingOption(mixed ? Audio::AudioExporterConfig::MO_Mixed : mode == QStringLiteral("separatedThroughMaster") ? Audio::AudioExporterConfig::MO_SeparatedThruMaster : Audio::AudioExporterConfig::MO_Separated);
        config.setSourceOption(Audio::AudioExporterConfig::SO_Custom);
        config.setTimeRange(range.isUndefined() ? Audio::AudioExporterConfig::TR_All : Audio::AudioExporterConfig::TR_Custom);
        config.setMuteSoloEnabled(options.property(QStringLiteral("respectMuteSolo")).toBool());
        config.setEffectsEnabled(options.property(QStringLiteral("effectsEnabled")).toBool());
        Audio::AudioExporterParameter parameter;
        parameter.setSource(sourceIndexes);
        parameter.setRangeStart(start);
        parameter.setRangeLength(length);
        exporter.setConfig(config);
        exporter.setParameter(parameter);

        struct Output {
            std::unique_ptr<QFileDevice> device;
            std::unique_ptr<FormatIO> io;
        };
        std::vector<Output> files;
        PcmOutput pcm(channels, sampleRate);
        QJSValue outputError;
        const auto createOutputs = [&]() -> QList<AbstractIO *> {
            if (render) {
                pcm.open(AbstractIO::Write);
                return {&pcm};
            }
            QList<AbstractIO *> streams;
            for (const auto &destination : destinations) {
                FileSystemError fsError;
                if (!FileSystemAccessInterface::instance()->validateHandle(m_context, destination, FileAccessMode::Write, FileSystemHandle::File, &fsError)) {
                    outputError = fileFailure(fsError);
                    return {};
                }
                Output output;
                if (overwrite) {
                    auto saveFile = std::make_unique<QSaveFile>(destination.path());
                    saveFile->setDirectWriteFallback(false);
                    if (!saveFile->open(QIODevice::WriteOnly)) {
                        outputError = failure(QStringLiteral("file"), QStringLiteral("io"), saveFile->errorString(), destination.path());
                        return {};
                    }
                    output.device = std::move(saveFile);
                } else {
                    auto newFile = std::make_unique<QFile>(destination.path());
                    if (!newFile->open(QIODevice::WriteOnly | QIODevice::NewOnly)) {
                        outputError = failure(QStringLiteral("file"), QFileInfo::exists(destination.path()) ? QStringLiteral("alreadyExists") : QStringLiteral("io"), newFile->errorString(), destination.path());
                        return {};
                    }
                    output.device = std::move(newFile);
                }
                output.io = std::make_unique<FormatIO>(output.device.get());
                setOutputFormat(*output.io, *format, sampleRate, channels);
                if (!output.io->open(AbstractIO::Write)) {
                    outputError = failure(QStringLiteral("audio"), QStringLiteral("unsupportedFormat"), output.io->errorString());
                    return {};
                }
                if (format->fileType == Audio::AudioExporterConfig::FT_Wav && format->option == 0) {
                    output.io->setAutoClip(false);
                }
                output.io->setCompressionLevel(0.01 * (100 - config.formatQuality()));
                streams.append(output.io.get());
                files.push_back(std::move(output));
            }
            return streams;
        };
        QSet<int> clipping;
        QStringList warnings;
        QHash<int, double> progressRatios;
        connect(&exporter, &Audio::AudioExporter::clippingDetected, &exporter, [&](int index) { clipping.insert(index); });
        connect(&exporter, &Audio::AudioExporter::runtimeWarningAdded, &exporter, [&](const QString &warning, int) { warnings.append(warning); });
        connect(&exporter, &Audio::AudioExporter::progressChanged, this, [&, message, mixed](double ratio, int sourceIndex) {
            if (mixed) {
                message->setProgress(std::clamp(ratio, 0.0, 1.0));
                return;
            }
            progressRatios.insert(sourceIndex, ratio);
            double total = 0;
            for (auto it = progressRatios.cbegin(); it != progressRatios.cend(); ++it) {
                total += it.value();
            }
            message->setProgress(std::clamp(total / std::max<qsizetype>(1, destinations.size()), 0.0, 1.0));
        });
        connect(message, &Notifications::NotificationMessage::progressAborted, &exporter, [&exporter] {
            exporter.cancel();
        });
        QTimer cancellation;
        connect(&cancellation, &QTimer::timeout, &exporter, [&] {
            if (m_engine->isInterrupted()) {
                cancellation.stop();
                exporter.cancel();
            }
        });
        cancellation.start(50);
        Audio::AudioExporter::Result exportResult;
        if (length == 0) {
            exportResult = createOutputs().isEmpty() ? Audio::AudioExporter::R_Fail : Audio::AudioExporter::R_Ok;
        } else {
            lock.release();
            exportResult = exporter.execTo(createOutputs, !render || options.property(QStringLiteral("throughMaster")).toBool());
        }
        cancellation.stop();
        if (!outputError.isUndefined()) {
            return outputError;
        }
        if (exportResult != Audio::AudioExporter::R_Ok || m_engine->isInterrupted()) {
            return failure(QStringLiteral("audio"), m_engine->isInterrupted() || exporter.error() == Audio::AudioExporter::Cancelled ? QStringLiteral("cancelled") : render ? QStringLiteral("renderFailed") : QStringLiteral("exportFailed"), exporter.errorString());
        }
        if (render) {
            return success(pcm.result(m_engine));
        }
        for (qsizetype i = 0; i < destinations.size(); ++i) {
            auto &output = files.at(i);
            output.io->close();
            if (auto *saveFile = qobject_cast<QSaveFile *>(output.device.get())) {
                FileSystemError fsError;
                if (!FileSystemAccessInterface::instance()->validateHandle(m_context, destinations.at(i), FileAccessMode::Write, FileSystemHandle::File, &fsError)) {
                    return fileFailure(fsError);
                }
                if (!saveFile->commit()) {
                    return failure(QStringLiteral("file"), QStringLiteral("io"), saveFile->errorString(), destinations.at(i).path());
                }
            } else if (!output.device->flush()) {
                return failure(QStringLiteral("file"), QStringLiteral("io"), output.device->errorString(), destinations.at(i).path());
            }
            resultFiles.property(uint(i)).setProperty(QStringLiteral("clippingDetected"), clipping.contains(mixed ? -1 : int(i)));
        }
        result.setProperty(QStringLiteral("files"), resultFiles);
        result.setProperty(QStringLiteral("warnings"), m_engine->toScriptValue(warnings));
        return success(result);
    }

    QJSValue AudioModuleBridge::effects(const QJSValue &args) {
        auto *collection = Audio::EffectsUnitCollection::instance();
        const auto effectInfo = [this](const QString &id, Audio::EffectsUnitClass *type) {
            auto result = m_engine->newObject();
            result.setProperty(QStringLiteral("id"), id);
            result.setProperty(QStringLiteral("name"), type->name());
            const auto schema = type->dataSchema();
            result.setProperty(QStringLiteral("dataSchema"), schema.isUndefined() || schema.isNull() ? QJSValue(QJSValue::NullValue) : m_engine->toScriptValue(schema.toVariant()));
            return result;
        };
        if (m_operation == QStringLiteral("getEffectTypes")) {
            auto result = m_engine->newArray();
            uint index = 0;
            for (const auto &id : collection->effectsUnitIds()) {
                if (auto *type = collection->effectsUnitClass(id)) {
                    result.setProperty(index++, effectInfo(id, type));
                }
            }
            return success(result);
        }
        const auto id = args.property(0).toString();
        auto *type = collection->effectsUnitClass(id);
        if (m_operation == QStringLiteral("getEffectType")) {
            return success(type ? effectInfo(id, type) : QJSValue(QJSValue::NullValue));
        }
        if (!type) {
            return failure(QStringLiteral("audio"), QStringLiteral("unknownEffectType"));
        }
        std::unique_ptr<Audio::EffectsUnit> unit(type->create());
        if (!unit) {
            return failure(QStringLiteral("audio"), QStringLiteral("unknownEffectType"));
        }
        const auto state = unit->getState();
        return success(state.isNull() || state.isUndefined() ? QJSValue(QJSValue::NullValue) : m_engine->toScriptValue(state.toVariant()));
    }

    QJSValue AudioModuleBridge::playback(const QJSValue &args) {
        auto *window = project(args.property(0));
        auto *audio = window ? Audio::ProjectAudioContext::of(window) : nullptr;
        if (!audio) {
            return failure(QStringLiteral("core"), QStringLiteral("invalidObject"));
        }
        if (m_operation == QStringLiteral("getPlaybackState")) {
            static const char *statuses[] = {"stopped", "playing", "paused", "recording", "recordingPaused"};
            return success(m_engine->toScriptValue(QVariantMap{
                {"status", QString::fromLatin1(statuses[audio->status()])},
                {"sampleRate", audio->sampleRate()},
                {"buffering", audio->transport()->bufferingCounter() > 0},
                {"externallyControlled", !audio->usesLocalTransport()},
            }));
        }
        if (document(window)->transactionController()->isTransactionActive()) {
            return failure(QStringLiteral("core"), QStringLiteral("transactionConflict"));
        }
        if (!audio->usesLocalTransport() || audio->isRecording()) {
            return failure(QStringLiteral("audio"), QStringLiteral("playbackUnavailable"));
        }
        const auto state = m_operation == QStringLiteral("play") ? Audio::ProjectAudioContext::Playing : m_operation == QStringLiteral("pause") ? Audio::ProjectAudioContext::Paused : Audio::ProjectAudioContext::Stopped;
        audio->setStatus(state);
        return audio->status() == state ? success() : failure(QStringLiteral("audio"), QStringLiteral("playbackUnavailable"));
    }

}

#include "moc_AudioModuleBridge.cpp"
