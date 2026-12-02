// SPDX-FileCopyrightText: Team OpenVPI
// SPDX-License-Identifier: Apache-2.0

#ifndef DIFFSCOPE_MAINTENANCE_UPDATEPAGE_H
#define DIFFSCOPE_MAINTENANCE_UPDATEPAGE_H

#include <QObject>

#include <CoreApi/isettingpage.h>

namespace Maintenance {

    class UpdatePage : public Core::ISettingPage {
        Q_OBJECT
    public:
        explicit UpdatePage(QObject *parent = nullptr);
        ~UpdatePage() override;

        bool matches(const QString &word) override;
        QString sortKeyword() const override;
        QObject *widget() override;
        void beginSetting() override;
        bool accept() override;

    private:
        bool widgetMatches(const QString &word);

        QObject *m_widget{};
    };

}

#endif //DIFFSCOPE_MAINTENANCE_UPDATEPAGE_H
