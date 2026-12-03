// SPDX-FileCopyrightText: Team OpenVPI
// SPDX-License-Identifier: LGPL-3.0-or-later

#ifndef DIFFSCOPE_SYNTH_SYNTHESISTASKCACHE_H
#define DIFFSCOPE_SYNTH_SYNTHESISTASKCACHE_H

#include <QByteArray>
#include <QList>
#include <QSqlDatabase>
#include <QString>
#include <QTemporaryDir>

#include <synth/SynthesisModel.h>

class QSqlQuery;

namespace Synth::Internal {

    class SynthesisTaskCache {
    public:
        SynthesisTaskCache();
        ~SynthesisTaskCache();

        void reload();

        bool read(SynthesisTaskType type, const QByteArray &key, SynthesisTaskResult *result) const;
        void write(SynthesisTaskType type, const QByteArray &key, const SynthesisTaskResult &result);
        QString storeAudio(const QByteArray &key, const QByteArray &bytes, const QString &suffix, bool persistent);

        qint64 size() const;
        qint64 size(SynthesisTaskType type) const;
        void clear();
        void clear(const QList<SynthesisTaskType> &types);

        qint64 maximumDownloadBytes() const;
        int environmentTagTtlSeconds() const;

    private:
        void openIndex();
        void reconcileAudioFiles() const;
        bool updateEntry(SynthesisTaskType type, const QByteArray &key, const QByteArray &payload, qint64 bytes) const;
        void trim(qint64 incomingBytes = 0);
        void evict(QSqlQuery &selection, qint64 bytesToRemove = -1);
        QString audioPath(const QByteArray &key) const;

        QString m_root;
        QSqlDatabase m_database;
        qint64 m_maximumBytes{};
        int m_expiryDays{};
        qint64 m_maximumDownloadBytes{};
        int m_environmentTagTtlSeconds{};
        QTemporaryDir m_temporaryDir;
    };

}

#endif // DIFFSCOPE_SYNTH_SYNTHESISTASKCACHE_H
