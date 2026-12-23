// SPDX-FileCopyrightText: Team OpenVPI
// SPDX-License-Identifier: LGPL-3.0-or-later

#ifndef DIFFSCOPE_SYNTHBATCHPROCESSMODULE_SYNTHMODULEEXTENSION_H
#define DIFFSCOPE_SYNTHBATCHPROCESSMODULE_SYNTHMODULEEXTENSION_H

#include <QHash>
#include <QJSValue>
#include <QObject>

class QJSEngine;

namespace BatchProcess {

    class BatchProcessInterface;
    class ScriptExecutionContext;

}

namespace SynthBatchProcessModule::Internal {

    class SynthModuleExtension : public QObject {
        Q_OBJECT
    public:
        explicit SynthModuleExtension(BatchProcess::BatchProcessInterface *batchProcessInterface, QObject *parent = nullptr);
        ~SynthModuleExtension() override;

    private:
        void installIntoEngine(QJSEngine *engine, BatchProcess::ScriptExecutionContext *context);
        QJSValue createModule(BatchProcess::ScriptExecutionContext *context) const;

        QHash<QJSEngine *, QJSValue> m_engineBundles;
    };

}

#endif // DIFFSCOPE_SYNTHBATCHPROCESSMODULE_SYNTHMODULEEXTENSION_H
