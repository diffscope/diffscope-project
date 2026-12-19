// SPDX-FileCopyrightText: Team OpenVPI
// SPDX-License-Identifier: LGPL-3.0-or-later

#ifndef DIFFSCOPE_BATCHPROCESS_SCRIPTEXECUTIONBUILTINSCRIPT_H
#define DIFFSCOPE_BATCHPROCESS_SCRIPTEXECUTIONBUILTINSCRIPT_H

#include <QObject>

class QJSValue;

namespace BatchProcess {
    class BatchProcessInterface;
    class ScriptExecutionContext;
}

namespace BatchProcess::Internal {

    class ScriptExecutionBuiltinScript : public QObject {
        Q_OBJECT
    public:
        explicit ScriptExecutionBuiltinScript(BatchProcessInterface *batchProcessInterface, QObject *parent = nullptr);
        ~ScriptExecutionBuiltinScript() override;

    private:
        QJSValue createScript(ScriptExecutionContext *context);
    };

}

#endif // DIFFSCOPE_BATCHPROCESS_SCRIPTEXECUTIONBUILTINSCRIPT_H
