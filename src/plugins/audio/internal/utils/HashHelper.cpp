// SPDX-FileCopyrightText: Team OpenVPI
// SPDX-License-Identifier: LGPL-3.0-or-later

#include "HashHelper.h"

#include <array>
#include <memory>
#include <optional>

#include <QFile>

#include <xxhash.h>

namespace Audio::Internal {

    static std::optional<XXH128_hash_t> fileHash(const QString &filePath) {
        QFile file(filePath);
        if (!file.open(QIODevice::ReadOnly)) {
            return {};
        }
        std::unique_ptr<XXH3_state_t, decltype(&XXH3_freeState)> state(XXH3_createState(), XXH3_freeState);
        if (!state || XXH3_128bits_reset(state.get()) != XXH_OK) {
            return {};
        }
        constexpr std::size_t BufferSize = 256 * 1024;
        std::array<char, BufferSize> buffer;
        while (true) {
            const qint64 size = file.read(buffer.data(), static_cast<qint64>(buffer.size()));
            if (size < 0) {
                return {};
            }
            if (size == 0) {
                break;
            }
            if (XXH3_128bits_update(state.get(), buffer.data(), static_cast<std::size_t>(size)) != XXH_OK) {
                return {};
            }
        }
        return XXH3_128bits_digest(state.get());
    }

    QString HashHelper::digest(const QString &filePath) {
        const auto hash = fileHash(filePath);
        if (!hash)
            return {};
        return QString::fromLatin1(QByteArray(reinterpret_cast<const char *>(&*hash), sizeof(*hash)).toBase64(QByteArray::Base64UrlEncoding));
    }

    QString HashHelper::digestHex(const QString &filePath) {
        const auto hash = fileHash(filePath);
        if (!hash)
            return {};
        XXH128_canonical_t canonical;
        XXH128_canonicalFromHash(&canonical, *hash);
        return QString::fromLatin1(QByteArray(reinterpret_cast<const char *>(canonical.digest), sizeof(canonical.digest)).toHex());
    }

}
