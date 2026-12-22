// SPDX-FileCopyrightText: Team OpenVPI
// SPDX-License-Identifier: LGPL-3.0-or-later

#ifndef DIFFSCOPE_BATCHPROCESS_RUNTIMEMODULEEXTENSION_H
#define DIFFSCOPE_BATCHPROCESS_RUNTIMEMODULEEXTENSION_H

#include <QObject>

class QByteArray;
class QJSEngine;
class QJSValue;

namespace BatchProcess {
    class BatchProcessInterface;
    class Script;
    class ScriptExecutionContext;
}

namespace BatchProcess::Internal {

    class RuntimeModuleBridge;

    class RuntimeModuleExtension : public QObject {
        Q_OBJECT
    public:
        explicit RuntimeModuleExtension(BatchProcessInterface *batchProcessInterface, QObject *parent = nullptr);
        ~RuntimeModuleExtension() override;

        static QString scriptIdentity(const Script *script);

    private:
        friend class RuntimeModuleBridge;

        QJSValue createModule(ScriptExecutionContext *context);
        QJSValue createScriptRuntime(ScriptExecutionContext *context, QJSEngine *engine) const;
        QJSValue docLinks(QJSEngine *engine) const;
        void addMediaContentResult(ScriptExecutionContext *context, QJSEngine *engine, const QString &type, const QByteArray &data, const QString &mimeType) const;
        void abort(ScriptExecutionContext *context, QJSEngine *engine) const;

        BatchProcessInterface *m_batchProcessInterface;
    };

}

#endif // DIFFSCOPE_BATCHPROCESS_RUNTIMEMODULEEXTENSION_H
