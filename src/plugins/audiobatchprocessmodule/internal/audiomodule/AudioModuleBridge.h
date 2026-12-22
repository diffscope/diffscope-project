// SPDX-FileCopyrightText: Team OpenVPI
// SPDX-License-Identifier: LGPL-3.0-or-later

#ifndef DIFFSCOPE_AUDIOBATCHPROCESSMODULE_AUDIOMODULEBRIDGE_H
#define DIFFSCOPE_AUDIOBATCHPROCESSMODULE_AUDIOMODULEBRIDGE_H

#include <QByteArray>
#include <QJSValue>
#include <QObject>
#include <QString>

#include <batchprocess/FileSystemHandle.h>

class QJSEngine;

namespace BatchProcess {
    class ScriptExecutionContext;
}

namespace Core {
    class ProjectWindowInterface;
}

namespace dspx {
    class AudioClip;
    class Track;
}

namespace Notifications {
    class NotificationMessage;
}

namespace talcs {
    class AbstractAudioFormatIO;
}

namespace AudioBatchProcessModule::Internal {

    class AudioModuleBridge : public QObject {
        Q_OBJECT
    public:
        explicit AudioModuleBridge(BatchProcess::ScriptExecutionContext *context, QJSEngine *engine);

        Q_INVOKABLE QJSValue invoke(const QString &operation, const QJSValue &args, const QByteArray &bytes);

    private:
        QJSValue success(const QJSValue &value = {}) const;
        QJSValue failure(const QString &category, const QString &code, const QString &message = {}, const QString &path = {}) const;
        QJSValue fileFailure(const BatchProcess::FileSystemError &error) const;
        BatchProcess::FileSystemHandle file(const QJSValue &value, BatchProcess::FileAccessMode access, QJSValue &error);
        Core::ProjectWindowInterface *project(const QJSValue &value) const;
        Core::ProjectWindowInterface *project(QObject *entity) const;
        dspx::AudioClip *clip(const QJSValue &value) const;
        dspx::Track *track(const QJSValue &value) const;
        QJSValue sourceInfo(const QJSValue &args, const QByteArray &bytes, bool decode);
        QJSValue clipInfo(const QJSValue &args, bool decode);
        QJSValue decodeBuffer(talcs::AbstractAudioFormatIO *io, const QJSValue &range) const;
        QJSValue editClip(const QJSValue &args);
        QJSValue embed(const QJSValue &args);
        QJSValue extract(const QJSValue &args, bool link);
        QJSValue encode(const QJSValue &args, const QByteArray &bytes);
        QJSValue mix(const QJSValue &args);
        QJSValue effects(const QJSValue &args);
        QJSValue playback(const QJSValue &args);
        Notifications::NotificationMessage *progressMessage();

        BatchProcess::ScriptExecutionContext *m_context;
        QJSEngine *m_engine;
        QString m_operation;
        Notifications::NotificationMessage *m_progressMessage{};
        bool m_progressActive{};
    };

}

#endif // DIFFSCOPE_AUDIOBATCHPROCESSMODULE_AUDIOMODULEBRIDGE_H
