// SPDX-FileCopyrightText: Team OpenVPI
// SPDX-License-Identifier: LGPL-3.0-or-later

#ifndef DIFFSCOPE_AUDIOBATCHPROCESSMODULE_AUDIOMODULEEXTENSION_H
#define DIFFSCOPE_AUDIOBATCHPROCESSMODULE_AUDIOMODULEEXTENSION_H

#include <QHash>
#include <QJSValue>
#include <QObject>

class QJSEngine;

namespace BatchProcess {

    class BatchProcessInterface;
    class ScriptExecutionContext;

}

namespace AudioBatchProcessModule::Internal {

    class AudioModuleExtension : public QObject {
        Q_OBJECT
    public:
        explicit AudioModuleExtension(BatchProcess::BatchProcessInterface *batchProcessInterface, QObject *parent = nullptr);
        ~AudioModuleExtension() override;

    private:
        void installIntoEngine(QJSEngine *engine, BatchProcess::ScriptExecutionContext *context);
        QJSValue createModule(BatchProcess::ScriptExecutionContext *context) const;

        QHash<QJSEngine *, QJSValue> m_engineBundles;
    };

}

#endif // DIFFSCOPE_AUDIOBATCHPROCESSMODULE_AUDIOMODULEEXTENSION_H
