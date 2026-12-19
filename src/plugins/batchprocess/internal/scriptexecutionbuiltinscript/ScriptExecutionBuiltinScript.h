// SPDX-FileCopyrightText: Team OpenVPI
// SPDX-License-Identifier: LGPL-3.0-or-later

#ifndef DIFFSCOPE_BATCHPROCESS_SCRIPTEXECUTIONBUILTINSCRIPT_H
#define DIFFSCOPE_BATCHPROCESS_SCRIPTEXECUTIONBUILTINSCRIPT_H

#include <QObject>
#include <QPointer>

class QJSValue;

namespace BatchProcess {
    class BatchProcessInterface;
    class ScriptExecutionContext;
}

namespace BatchProcess::Internal {

    class StorageModuleExtension;

    class ScriptExecutionBuiltinScript : public QObject {
        Q_OBJECT
    public:
        ScriptExecutionBuiltinScript(BatchProcessInterface *batchProcessInterface, StorageModuleExtension *storageModuleExtension, QObject *parent = nullptr);
        ~ScriptExecutionBuiltinScript() override;

    private:
        QJSValue createScript(ScriptExecutionContext *context);

        QPointer<StorageModuleExtension> m_storageModuleExtension;
    };

}

#endif // DIFFSCOPE_BATCHPROCESS_SCRIPTEXECUTIONBUILTINSCRIPT_H
