// SPDX-FileCopyrightText: Team OpenVPI
// SPDX-License-Identifier: LGPL-3.0-or-later

#ifndef DIFFSCOPE_BATCHPROCESS_BATCHPROCESSSETTINGS_H
#define DIFFSCOPE_BATCHPROCESS_BATCHPROCESSSETTINGS_H

#include <QObject>
#include <QString>

namespace BatchProcess::Internal {

    class BatchProcessPlugin;

    class BatchProcessSettings : public QObject {
        Q_OBJECT
    public:
        static constexpr int DefaultMaximumConsoleMessageCount = 4096;
        static constexpr int MinimumConsoleMessageCount = 1;
        static constexpr int MaximumConsoleMessageCount = 1048576;
        static constexpr int DefaultScriptTimeoutMilliseconds = 5000;
        static constexpr int MinimumScriptTimeoutMilliseconds = 0;
        static constexpr int MaximumScriptTimeoutMilliseconds = 30000;

        ~BatchProcessSettings() override;

        static BatchProcessSettings *instance();
        static QString scriptDirectory();
        static void setScriptDirectory(const QString &directory);
        static QString defaultScriptDirectory();
        static QString scriptDataDirectory();
        static void setScriptDataDirectory(const QString &directory);
        static QString defaultScriptDataDirectory();
        static int maximumConsoleMessageCount();
        static void setMaximumConsoleMessageCount(int maximumMessageCount);
        static int scriptTimeoutMilliseconds();
        static void setScriptTimeoutMilliseconds(int timeoutMilliseconds);

        void load();
        void save() const;

    private:
        friend class BatchProcessPlugin;
        explicit BatchProcessSettings(QObject *parent = nullptr);

        QString m_customScriptDirectory;
        QString m_customScriptDataDirectory;
        int m_maximumConsoleMessageCount{DefaultMaximumConsoleMessageCount};
        int m_scriptTimeoutMilliseconds{DefaultScriptTimeoutMilliseconds};
    };

}

#endif // DIFFSCOPE_BATCHPROCESS_BATCHPROCESSSETTINGS_H
