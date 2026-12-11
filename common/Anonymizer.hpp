/* -*- Mode: C++; tab-width: 4; indent-tabs-mode: nil; c-basic-offset: 4; fill-column: 100 -*- */
/*
 * Copyright the Collabora Office contributors.
 *
 * SPDX-License-Identifier: MPL-2.0
 *
 * This Source Code Form is subject to the terms of the Mozilla Public
 * License, v. 2.0. If a copy of the MPL was not distributed with this
 * file, You can obtain one at http://mozilla.org/MPL/2.0/.
 */

#pragma once

#include <common/ContainerUtil.hpp>
#include <common/HexUtil.hpp>
#include <common/Log.hpp>
#include <common/NumUtil.hpp>
#include <common/Util.hpp>

#include <algorithm>
#include <atomic>
#include <mutex>
#include <string>
#include <string_view>
#include <memory>

#if ENABLE_SSL
#include <vector>
#include <openssl/evp.h>
#include <openssl/rand.h>
#endif

/// Responsible for anonymizing names and URLs.
/// The anonymized version is always the same for
/// a given value, provided the salt is identical.
/// Each anonymized entry has a leading counter, which
/// is incremented when the entry is first created.
/// This counter is *not* unique. It's purpose is
/// to disambiguate potential collissions. When
/// an entry is removed and then re-created, it
/// will have a different prefix counter.
class Anonymizer
{
    explicit Anonymizer(const std::uint64_t salt, [[maybe_unused]] bool highStrength)
        : _salt(salt)
#if ENABLE_SSL
        , _highStrength(highStrength)
#endif
    {
    }

public:
    static constexpr std::uint64_t DefaultSalt = 82589933;

    /// Used for anonymizing URLs
    static void initialize(bool anonymize, const std::uint64_t salt, bool highStrength = false)
    {
        _instance.reset();
        if (anonymize)
        {
            _instance.reset(new Anonymizer(salt, highStrength));
        }
    }

    /// Returns true iff anonymization is enabled.
    static bool enabled() { return !!_instance; }

    /// Sets the anonymized version of a given plain-text string.
    /// After this, 'anonymize(plain)' will return 'anonymized'.
    static void mapAnonymized(std::string plain, std::string anonymized)
    {
        if (_instance)
        {
            _instance->map(std::move(plain), std::move(anonymized));
        }
    }

    /// Sets the anonymized version of a given plain-text string.
    /// After this, 'anonymize(plain)' will return 'anonymized'.
    void map(std::string plain, std::string anonymized)
    {
        if (plain.empty() || anonymized.empty())
            return;

        if (plain != anonymized)
            LOG_TRC("Anonymizing [" << plain << "] -> [" << anonymized << ']');

        std::unique_lock<std::mutex> lock(_mutex);

        _map.insert_or_assign(std::move(plain), std::move(anonymized));
    }

    /// Anonymize a sensitive string to avoid leaking it.
    /// Called on strings to be logged or exposed.
    std::string_view lookup(std::string_view text) const
    {
        std::unique_lock<std::mutex> lock(_mutex);

        const auto it = _map.find(text);
        if (it != _map.end())
        {
            if (text != it->second)
                LOG_TRC("Found anonymized [" << text << "] -> [" << it->second << ']');
            return it->second;
        }

        return std::string_view();
    }

    /// Anonymize a sensitive string to avoid leaking it.
    /// Called on strings to be logged or exposed.
    static std::string anonymize(std::string_view text)
    {
        return _instance ? _instance->anonymizeImpl(text) : std::string(text);
    }

private:
    /// Anonymize a sensitive string to avoid leaking it.
    /// Called on strings to be logged or exposed.
    std::string anonymizeImpl(std::string_view text)
    {
        const std::string_view anonymized = lookup(text);
        if (!anonymized.empty())
        {
            return std::string(anonymized);
        }

        std::string res;
#if ENABLE_SSL
        if (_highStrength)
        {
            res = highStrengthHash(text);
        }
        else
#endif
        {
            res = fnvHash(text);
        }

        map(std::string(text), res);
        return res;
    }

    /// Fast FNV-1a hash (original algorithm).
    std::string fnvHash(std::string_view text)
    {
        // Modified 64-bit FNV-1a to add salting.
        // For the algorithm and the magic numbers, see http://isthe.com/chongo/tech/comp/fnv/
        std::uint64_t hash = 0xCBF29CE484222325LL;
        hash ^= _salt;
        hash *= 0x100000001b3ULL;
        for (const char c : text)
        {
            hash ^= static_cast<std::uint64_t>(c);
            hash *= 0x100000001b3ULL;
        }

        hash ^= _salt;
        hash *= 0x100000001b3ULL;

        // Generate the anonymized string. The '#' is to hint that it's anonymized.
        // Prepend with count to make it unique within a single process instance,
        // in case we get collisions (which we will, eventually). N.B.: Identical
        // strings likely to have different prefixes when logged in WSD process vs. Kit.
        return '#' + HexUtil::encodeId(_prefix++, 0) + '#' + HexUtil::encodeId(hash, 0) + '#';
    }

#if ENABLE_SSL
    /// Cryptographic one-way hash using PBKDF2-HMAC-SHA512 via OpenSSL.
    /// This is irreversible even with knowledge of the salt, unlike the FNV-1a hash.
    static constexpr int HighStrengthIterations = 10000;
    static constexpr int HighStrengthHashLen = 32; // 256-bit output, truncated for readability.

    std::string highStrengthHash(std::string_view text)
    {
        // Use the 64-bit salt as an 8-byte salt buffer for PBKDF2.
        const unsigned char saltBytes[8] = {
            static_cast<unsigned char>((_salt >> 56) & 0xFF),
            static_cast<unsigned char>((_salt >> 48) & 0xFF),
            static_cast<unsigned char>((_salt >> 40) & 0xFF),
            static_cast<unsigned char>((_salt >> 32) & 0xFF),
            static_cast<unsigned char>((_salt >> 24) & 0xFF),
            static_cast<unsigned char>((_salt >> 16) & 0xFF),
            static_cast<unsigned char>((_salt >> 8) & 0xFF),
            static_cast<unsigned char>(_salt & 0xFF),
        };

        std::vector<unsigned char> hash(HighStrengthHashLen);
        PKCS5_PBKDF2_HMAC(text.data(), NumUtil::narrowing<int>(text.size()), saltBytes,
                          sizeof(saltBytes), HighStrengthIterations, EVP_sha512(),
                          HighStrengthHashLen, hash.data());

        return '#' + HexUtil::dataToHexString(hash, 0, HighStrengthHashLen) + '#';
    }
#endif

public:
    /// Clears the shared state of mapAnonymized() / anonymize().
    static void clear()
    {
        if (_instance)
        {
            _instance->_map.clear();
        }
    }

    /// Anonymize the basename of filenames only, preserving the path and extension. The values
    /// of access_token and access_header in the query are replaced with a marker.
    static std::string anonymizeUrl(const std::string& url)
    {
        std::string base;
        std::string filename;
        std::string ext;
        std::string params;
        std::tie(base, filename, ext, params) = Util::splitUrl(url);

        return base + anonymize(filename) + ext + hideAuthorization(std::move(params));
    }

    /// Returns a URL, or the query of one, with each value of access_token, access_header, token
    /// and code, an OAuth authorization code, that is not empty replaced with a marker, in a
    /// percent-encoded query too.
    static std::string hideAuthorization(std::string url)
    {
        if (url.find("access_") == std::string::npos && url.find("token") == std::string::npos &&
            url.find("code") == std::string::npos)
            return url;

        for (const std::string_view name : { "access_token", "access_header", "token", "code" })
        {
            std::size_t pos = 0;
            while ((pos = url.find(name, pos)) != std::string::npos)
            {
                const std::string_view before = std::string_view(url).substr(0, pos);
                pos += name.size();
                const std::string_view after = std::string_view(url).substr(pos);

                std::size_t value;
                std::size_t end;
                if (after.starts_with('=') &&
                    (before.empty() || before.ends_with('?') || before.ends_with('&')))
                {
                    value = pos + 1;
                    end = url.find_first_of("& ", value);
                }
                else if ((after.starts_with("%3D") || after.starts_with("%3d")) &&
                         (before.ends_with("%3F") || before.ends_with("%3f") ||
                          before.ends_with("%26")))
                {
                    value = pos + 3;
                    end = std::min(url.find("%26", value), url.find_first_of("&/ ", value));
                }
                else
                    continue;

                end = std::min(end, url.size());
                if (end > value)
                    url.replace(value, end - value, "<hidden>");
            }
        }

        return url;
    }

private:
    /// The only instance of the Anonymizer per process.
    static std::unique_ptr<Anonymizer> _instance;

    /// The map of plain to anonymized strings.
    Util::UnorderedStringMap<std::string> _map;

    /// The mutex protecting the map.
    mutable std::mutex _mutex;

    /// The salt used to hash.
    const std::uint64_t _salt;

#if ENABLE_SSL
    /// Whether to use PBKDF2-HMAC-SHA512 (high-strength) instead of FNV-1a.
    const bool _highStrength;
#endif

    /// The prefix counter.
    std::atomic<unsigned> _prefix;
};

/* vim:set shiftwidth=4 softtabstop=4 expandtab: */
