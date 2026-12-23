// SPDX-FileCopyrightText: Team OpenVPI
// SPDX-License-Identifier: LGPL-3.0-or-later

#ifndef DIFFSCOPE_EDITORBATCHPROCESSMODULE_EDITORMODULEEXTENSION_H
#define DIFFSCOPE_EDITORBATCHPROCESSMODULE_EDITORMODULEEXTENSION_H

#include <QHash>
#include <QJSValue>
#include <QObject>

class QJSEngine;

namespace BatchProcess {

    class BatchProcessInterface;
    class ScriptExecutionContext;

}

namespace EditorBatchProcessModule::Internal {

    class EditorModuleExtension : public QObject {
        Q_OBJECT
    public:
        explicit EditorModuleExtension(BatchProcess::BatchProcessInterface *batchProcessInterface, QObject *parent = nullptr);
        ~EditorModuleExtension() override;

    private:
        void installIntoEngine(QJSEngine *engine, BatchProcess::ScriptExecutionContext *context);
        QJSValue createModule(BatchProcess::ScriptExecutionContext *context) const;

        QHash<QJSEngine *, QJSValue> m_engineBundles;
    };

}

#endif // DIFFSCOPE_EDITORBATCHPROCESSMODULE_EDITORMODULEEXTENSION_H
