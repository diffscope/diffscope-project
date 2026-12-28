// SPDX-FileCopyrightText: Team OpenVPI
// SPDX-License-Identifier: Apache-2.0

#ifndef DIFFSCOPE_COREPLUGIN_HISTORYADDON_H
#define DIFFSCOPE_COREPLUGIN_HISTORYADDON_H

#include <CoreApi/windowinterface.h>

namespace Core::Internal {

    class HistoryAddOn : public WindowInterfaceAddOn {
        Q_OBJECT
    public:
        explicit HistoryAddOn(QObject *parent = nullptr);
        ~HistoryAddOn() override;

        void initialize() override;
        void extensionsInitialized() override;
    };

}

#endif // DIFFSCOPE_COREPLUGIN_HISTORYADDON_H
