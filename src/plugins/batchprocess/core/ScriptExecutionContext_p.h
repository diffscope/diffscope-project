// SPDX-FileCopyrightText: Team OpenVPI
// SPDX-License-Identifier: LGPL-3.0-or-later

#ifndef DIFFSCOPE_BATCHPROCESS_SCRIPTEXECUTIONCONTEXT_P_H
#define DIFFSCOPE_BATCHPROCESS_SCRIPTEXECUTIONCONTEXT_P_H

#include <batchprocess/ScriptExecutionContext.h>

#include <QJSValue>
#include <QList>
#include <QPointer>

#include <batchprocess/ScriptMethodResult.h>

namespace BatchProcess {

    class ScriptExecutionContextPrivate {
        Q_DECLARE_PUBLIC(ScriptExecutionContext)
    public:
        explicit ScriptExecutionContextPrivate(ScriptExecutionContext *q);

        ScriptExecutionContext *q_ptr;
        QJSEngine *engine{};
        QJSValue translate;
        Script *script{};
        ScriptAction *action{};
        ScriptMethod *method{};
        QList<ScriptMethodResult::MediaContent> mediaContents;
        QPointer<Core::ActionWindowInterfaceBase> windowInterface;
        QPointer<Core::ProjectWindowInterface> projectWindowInterface;
        QPointer<DspxProject::ProjectDocumentContext> projectDocumentContext;
    };

}

#endif // DIFFSCOPE_BATCHPROCESS_SCRIPTEXECUTIONCONTEXT_P_H
