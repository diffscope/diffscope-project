// SPDX-FileCopyrightText: Team OpenVPI
// SPDX-License-Identifier: LGPL-3.0-or-later

#include "SynthesisTaskCache.h"

#include <utility>

#include <QDateTime>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QLoggingCategory>
#include <QRegularExpression>
#include <QSaveFile>
#include <QSet>
#include <QSettings>
#include <QSqlError>
#include <QSqlQuery>
#include <QUuid>
#include <QVariant>

#include <CoreApi/applicationinfo.h>
#include <CoreApi/runtimeinterface.h>

#include <synth/internal/SynthesisTaskCodec.h>

namespace Synth::Internal {

    Q_STATIC_LOGGING_CATEGORY(lcSynthesisTaskCache, "diffscope.synth.taskcache")

    namespace {

        constexpr auto entrySelection = "SELECT task_type, digest, size_bytes FROM entries";
        const QList cacheTaskTypes{
            SynthesisTaskType::Pronunciation,
            SynthesisTaskType::Phoneme,
            SynthesisTaskType::Duration,
            SynthesisTaskType::Parameter,
            SynthesisTaskType::Audio,
        };

        QString temporaryDirectoryPath() {
            const auto base = QDir(Core::ApplicationInfo::applicationLocation(Core::ApplicationInfo::TempData)).filePath(QStringLiteral("synth"));
            QDir().mkpath(base);
            return QDir(base).filePath(QStringLiteral("cache-XXXXXX"));
        }

        bool writeAudioFile(const QString &path, const QByteArray &bytes) {
            QSaveFile file(path);
            return file.open(QIODevice::WriteOnly) && file.write(bytes) == bytes.size() && file.commit();
        }

        QString audioFileName(const QByteArray &key) {
            return QString::fromLatin1(key.toHex()) + QStringLiteral(".wv");
        }

    }

    SynthesisTaskCache::SynthesisTaskCache()
        : m_root(QDir(Core::ApplicationInfo::applicationLocation(Core::ApplicationInfo::Cache)).filePath(QStringLiteral("synth/cache-v1"))),
          m_database(QSqlDatabase::addDatabase(QStringLiteral("QSQLITE"), QUuid::createUuid().toString())),
          m_temporaryDir(temporaryDirectoryPath()) {
        reload();
    }

    SynthesisTaskCache::~SynthesisTaskCache() {
        const auto name = m_database.connectionName();
        m_database = {};
        QSqlDatabase::removeDatabase(name);
    }

    void SynthesisTaskCache::reload() {
        auto settings = Core::RuntimeInterface::settings();
        settings->beginGroup(QStringLiteral("org.diffscope.synth.synthesis"));
        m_maximumBytes = settings->value(QStringLiteral("cacheMaximumBytes"), qint64(10) * 1024 * 1024 * 1024).toLongLong();
        m_expiryDays = settings->value(QStringLiteral("cacheExpiryDays"), 30).toInt();
        m_maximumDownloadBytes = settings->value(QStringLiteral("audioDownloadMaximumBytes"), qint64(512) * 1024 * 1024).toLongLong();
        m_environmentTagTtlSeconds = settings->value(QStringLiteral("environmentTagTtlSeconds"), 60).toInt();
        settings->endGroup();
        if (!m_database.isOpen()) {
            openIndex();
        }
        trim();
    }

    void SynthesisTaskCache::openIndex() {
        if (!QDir(m_root).mkpath(QStringLiteral("audio"))) {
            return;
        }
        m_database.setDatabaseName(QDir(m_root).filePath(QStringLiteral("index.sqlite3")));
        if (!m_database.open()) {
            qCWarning(lcSynthesisTaskCache) << "Could not open the synthesis cache index." << m_database.lastError();
            return;
        }
        QSqlQuery query(m_database);
        if (!query.exec(QStringLiteral("PRAGMA auto_vacuum = INCREMENTAL"))
            || !query.exec(QStringLiteral(
                "CREATE TABLE IF NOT EXISTS entries ("
                "task_type INTEGER NOT NULL, digest BLOB NOT NULL, last_access INTEGER NOT NULL, "
                "size_bytes INTEGER NOT NULL, payload BLOB, PRIMARY KEY (task_type, digest))"
            ))
            || !query.exec(QStringLiteral("CREATE INDEX IF NOT EXISTS entries_last_access ON entries (last_access)"))) {
            qCWarning(lcSynthesisTaskCache) << "Could not initialize the synthesis cache index." << query.lastError();
            query.finish();
            m_database.close();
            return;
        }
        reconcileAudioFiles();
    }

    void SynthesisTaskCache::reconcileAudioFiles() const {
        const QDir audio(QDir(m_root).filePath(QStringLiteral("audio")));
        QSqlQuery query(m_database);
        query.prepare(QStringLiteral("SELECT digest FROM entries WHERE task_type = ?"));
        query.addBindValue(static_cast<int>(SynthesisTaskType::Audio));
        if (!query.exec()) {
            return;
        }
        QSet<QString> indexedAudio;
        QList<QByteArray> missingAudio;
        while (query.next()) {
            const auto key = query.value(0).toByteArray();
            const auto name = audioFileName(key);
            if (audio.exists(name)) {
                indexedAudio.insert(name);
            } else {
                missingAudio.append(key);
            }
        }
        if (query.lastError().isValid()) {
            return;
        }
        query.finish();
        if (!missingAudio.isEmpty()) {
            query.prepare(QStringLiteral("DELETE FROM entries WHERE task_type = ? AND digest = ?"));
            query.bindValue(0, static_cast<int>(SynthesisTaskType::Audio));
            for (const auto &key : missingAudio) {
                query.bindValue(1, key);
                query.exec();
            }
        }
        static const QRegularExpression audioNamePattern(QStringLiteral("\\A[0-9a-f]{32}\\.wv\\z"));
        for (const auto &file : audio.entryList({QStringLiteral("*.wv")}, QDir::Files | QDir::NoSymLinks)) {
            if (audioNamePattern.match(file).hasMatch() && !indexedAudio.contains(file)) {
                QFile::remove(audio.filePath(file));
            }
        }
    }

    bool SynthesisTaskCache::read(SynthesisTaskType type, const QByteArray &key, SynthesisTaskResult *result) const {
        if (!m_database.isOpen()) {
            return false;
        }
        QSqlQuery query(m_database);
        query.prepare(QStringLiteral("SELECT last_access, size_bytes, payload FROM entries WHERE task_type = ? AND digest = ?"));
        query.addBindValue(static_cast<int>(type));
        query.addBindValue(key);
        if (!query.exec() || !query.next()) {
            return false;
        }
        const auto now = QDateTime::currentDateTimeUtc();
        const auto lastAccess = query.value(0).toLongLong();
        if (lastAccess == 0 || (m_expiryDays > 0 && lastAccess <= now.addDays(-m_expiryDays).toMSecsSinceEpoch())) {
            return false;
        }
        SynthesisTaskResult parsed;
        bool valid = true;
        if (type == SynthesisTaskType::Audio) {
            const QFileInfo file(audioPath(key));
            valid = file.isFile() && file.size() == query.value(1).toLongLong();
            parsed.audioFilePath = file.filePath();
        } else {
            valid = TaskCodec::decodeResult(query.value(2).toByteArray(), &parsed);
        }
        query.finish();
        query.prepare(QStringLiteral("UPDATE entries SET last_access = ? WHERE task_type = ? AND digest = ?"));
        query.addBindValue(valid ? now.toMSecsSinceEpoch() : 0);
        query.addBindValue(static_cast<int>(type));
        query.addBindValue(key);
        query.exec();
        if (!valid) {
            return false;
        }
        parsed.fromCache = true;
        *result = std::move(parsed);
        return true;
    }

    bool SynthesisTaskCache::updateEntry(SynthesisTaskType type, const QByteArray &key, const QByteArray &payload, qint64 bytes) const {
        QSqlQuery query(m_database);
        query.prepare(QStringLiteral(
            "INSERT INTO entries (task_type, digest, last_access, size_bytes, payload) VALUES (?, ?, ?, ?, ?) "
            "ON CONFLICT (task_type, digest) DO UPDATE SET last_access = excluded.last_access, "
            "size_bytes = excluded.size_bytes, payload = excluded.payload"
        ));
        query.addBindValue(static_cast<int>(type));
        query.addBindValue(key);
        query.addBindValue(QDateTime::currentMSecsSinceEpoch());
        query.addBindValue(bytes);
        query.addBindValue(payload);
        return query.exec();
    }

    void SynthesisTaskCache::write(SynthesisTaskType type, const QByteArray &key, const SynthesisTaskResult &result) {
        if (!m_database.isOpen()) {
            return;
        }
        const auto payload = TaskCodec::encodeResult(result);
        if (updateEntry(type, key, payload, payload.size())) {
            trim();
        }
    }

    QString SynthesisTaskCache::storeAudio(const QByteArray &key, const QByteArray &bytes, const QString &suffix, bool persistent) {
        if (persistent && m_database.isOpen() && (m_maximumBytes <= 0 || bytes.size() <= m_maximumBytes)) {
            trim(bytes.size());
            if ((m_maximumBytes <= 0 || size() <= m_maximumBytes - bytes.size()) && m_database.transaction()) {
                const auto path = audioPath(key);
                const bool existed = QFileInfo::exists(path);
                if (updateEntry(SynthesisTaskType::Audio, key, {}, bytes.size()) && writeAudioFile(path, bytes)) {
                    if (m_database.commit()) {
                        return path;
                    }
                    if (!existed) {
                        QFile::remove(path);
                    }
                }
                m_database.rollback();
            }
        }
        if (!m_temporaryDir.isValid()) {
            return {};
        }
        static const QRegularExpression suffixPattern(QStringLiteral("\\A\\.[a-zA-Z0-9]{1,16}\\z"));
        const auto safeSuffix = suffixPattern.match(suffix).hasMatch() ? suffix : QStringLiteral(".audio");
        const auto path = QDir(m_temporaryDir.path()).filePath(QUuid::createUuid().toString(QUuid::Id128) + safeSuffix);
        return writeAudioFile(path, bytes) ? path : QString();
    }

    qint64 SynthesisTaskCache::size() const {
        return m_database.isOpen() ? QFileInfo(m_database.databaseName()).size() + size(SynthesisTaskType::Audio) : 0;
    }

    qint64 SynthesisTaskCache::size(SynthesisTaskType type) const {
        if (!m_database.isOpen()) {
            return 0;
        }
        QSqlQuery query(m_database);
        query.prepare(QStringLiteral("SELECT SUM(size_bytes) FROM entries WHERE task_type = ?"));
        query.addBindValue(static_cast<int>(type));
        return query.exec() && query.next() ? query.value(0).toLongLong() : 0;
    }

    void SynthesisTaskCache::clear() {
        clear(cacheTaskTypes);
    }

    void SynthesisTaskCache::clear(const QList<SynthesisTaskType> &types) {
        if (!m_database.isOpen()) {
            return;
        }
        for (const auto type : types) {
            QSqlQuery selection(m_database);
            selection.prepare(QString::fromLatin1(entrySelection) + QStringLiteral(" WHERE task_type = ?"));
            selection.addBindValue(static_cast<int>(type));
            evict(selection);
        }
    }

    void SynthesisTaskCache::trim(qint64 incomingBytes) {
        if (!m_database.isOpen()) {
            return;
        }
        QSqlQuery expired(m_database);
        expired.prepare(QString::fromLatin1(entrySelection) + QStringLiteral(" WHERE last_access <= ?"));
        expired.addBindValue(m_expiryDays > 0 ? QDateTime::currentDateTimeUtc().addDays(-m_expiryDays).toMSecsSinceEpoch() : 0);
        evict(expired);

        if (m_maximumBytes > 0) {
            const auto excess = size() + incomingBytes - m_maximumBytes;
            if (excess > 0) {
                QSqlQuery oldest(m_database);
                oldest.prepare(QString::fromLatin1(entrySelection) + QStringLiteral(" ORDER BY last_access"));
                evict(oldest, excess);
            }
        }
    }

    void SynthesisTaskCache::evict(QSqlQuery &selection, qint64 bytesToRemove) {
        if (!selection.exec() || !selection.next()) {
            return;
        }
        struct Entry {
            int type;
            QByteArray key;
            qint64 bytes;
        };
        QList<Entry> entries;
        do {
            entries.append({selection.value(0).toInt(), selection.value(1).toByteArray(), selection.value(2).toLongLong()});
        } while (selection.next());
        if (selection.lastError().isValid()) {
            return;
        }
        selection.finish();

        if (!m_database.transaction()) {
            return;
        }
        QSqlQuery remove(m_database);
        remove.prepare(QStringLiteral("DELETE FROM entries WHERE task_type = ? AND digest = ?"));
        QSqlQuery invalidate(m_database);
        invalidate.prepare(QStringLiteral("UPDATE entries SET last_access = 0 WHERE task_type = ? AND digest = ?"));
        const bool limited = bytesToRemove >= 0;
        bool removed = false;
        for (const auto &entry : entries) {
            if (limited && bytesToRemove <= 0) {
                break;
            }
            bool removable = true;
            if (entry.type == static_cast<int>(SynthesisTaskType::Audio)) {
                const auto path = audioPath(entry.key);
                removable = QFile::remove(path) || !QFileInfo::exists(path);
            }
            auto &query = removable ? remove : invalidate;
            query.bindValue(0, entry.type);
            query.bindValue(1, entry.key);
            if (query.exec() && removable) {
                removed = true;
                bytesToRemove -= entry.bytes;
            }
        }
        if (!m_database.commit()) {
            m_database.rollback();
            return;
        }
        if (removed) {
            QSqlQuery reclaim(m_database);
            reclaim.exec(QStringLiteral("PRAGMA incremental_vacuum"));
            while (reclaim.next()) {
            }
        }
    }

    qint64 SynthesisTaskCache::maximumDownloadBytes() const {
        return m_maximumDownloadBytes;
    }

    int SynthesisTaskCache::environmentTagTtlSeconds() const {
        return m_environmentTagTtlSeconds;
    }

    QString SynthesisTaskCache::audioPath(const QByteArray &key) const {
        return QDir(m_root).filePath(QStringLiteral("audio/") + audioFileName(key));
    }

}
