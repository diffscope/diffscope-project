// SPDX-FileCopyrightText: Team OpenVPI
// SPDX-License-Identifier: LGPL-3.0-or-later

#ifndef DIFFSCOPE_BATCHPROCESS_SCRIPTMETHODRESULT_P_H
#define DIFFSCOPE_BATCHPROCESS_SCRIPTMETHODRESULT_P_H

#include <batchprocess/ScriptMethodResult.h>

#include <QList>
#include <QSharedData>

namespace BatchProcess {

    class ScriptMethodResultData : public QSharedData {
    public:
        ScriptMethodResult::Status status{ScriptMethodResult::Success};
        QJsonValue value{QJsonValue::Undefined};
        QList<ScriptMethodResult::MediaContent> mediaContents;
        QString errorName;
        QString errorMessage;
        QJsonValue errorData{QJsonValue::Undefined};
        ErrorInfo errorInfo;

        void setErrorInfo(const ErrorInfo &value) {
            errorInfo = value;
        }
    };

}

#endif // DIFFSCOPE_BATCHPROCESS_SCRIPTMETHODRESULT_P_H
