// SPDX-FileCopyrightText: Team OpenVPI
// SPDX-License-Identifier: LGPL-3.0-or-later

#ifndef DIFFSCOPE_SYNTH_SYNTHESISTASKCACHE_H
#define DIFFSCOPE_SYNTH_SYNTHESISTASKCACHE_H

#include <memory>
#include <optional>

#include <QByteArray>
#include <QHash>
#include <QList>
#include <QObject>
#include <QSqlDatabase>
#include <QString>
#include <QTemporaryDir>

#include <synth/SynthesisModel.h>

class QSqlQuery;

namespace Synth::Internal {

    class SynthesisTaskCache : public QObject {
    public:
        struct Result {
            SynthesisTaskResult value;
            std::shared_ptr<void> audioLease;
        };

        SynthesisTaskCache();
        ~SynthesisTaskCache() override;

        void reload(qint64 maximumBytes, int expiryDays);

        std::optional<Result> read(SynthesisTaskType type, const QByteArray &key);
        void write(SynthesisTaskType type, const QByteArray &key, const SynthesisTaskResult &result);
        Result storeAudio(const QByteArray &key, const QByteArray &bytes, const QString &suffix, bool persistent);

        QHash<SynthesisTaskType, qint64> sizes() const;
        void clear();
        void clear(const QList<SynthesisTaskType> &types);

    private:
        qint64 size() const;
        qint64 size(SynthesisTaskType type) const;
        void openIndex();
        void reconcileAudioFiles() const;
        bool updateEntry(SynthesisTaskType type, const QByteArray &key, const QByteArray &payload, qint64 bytes) const;
        void trim(qint64 incomingBytes = 0);
        void evict(QSqlQuery &selection, qint64 bytesToRemove = -1);
        QString audioPath(const QByteArray &key) const;
        std::shared_ptr<void> retainAudio(const QByteArray &key);

        QString m_root;
        QSqlDatabase m_database;
        qint64 m_maximumBytes{};
        int m_expiryDays{};
        QHash<QByteArray, std::weak_ptr<void>> m_audioLeases;
        std::optional<QTemporaryDir> m_temporaryDir;
    };

}

#endif // DIFFSCOPE_SYNTH_SYNTHESISTASKCACHE_H
