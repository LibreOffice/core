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

#include <common/Util.hpp>

#include <chrono>
#include <ostream>
#include <string>
#include <string_view>

/// A rotating access token with current and previous values.
/// Supports automatic time-based rotation and graceful validation of both tokens.
/// An instance belongs to one thread, the thread of the poll that owns its holder, and has no
/// locking of its own.
class RotatingToken
{
    /// Token values: [0] is current, [1] is previous
    std::string _tokens[2];

    /// Token length in bytes (hex string will be 2x this)
    const size_t _tokenLengthBytes;

    /// How long before tokens should be rotated
    const std::chrono::milliseconds _rotationInterval;

    /// When the last rotation occurred
    std::chrono::steady_clock::time_point _lastRotation;

public:
    /// Create a rotating token with specified length and rotation interval.
    /// @param tokenLengthBytes Length of token in bytes (hex string will be 2x this)
    /// @param rotationInterval How often tokens should be rotated (0 = manual only)
    RotatingToken(size_t tokenLengthBytes = 16,
                  std::chrono::milliseconds rotationInterval = std::chrono::milliseconds::zero())
        : _tokenLengthBytes(tokenLengthBytes)
        , _rotationInterval(rotationInterval)
        , _lastRotation(std::chrono::steady_clock::now())
    {
        // Initialize with two random tokens
        rotate();
        rotate();
    }

    /// Get the current token value.
    const std::string& getCurrent() const
    {
        return _tokens[0];
    }

    /// Get the previous token value.
    const std::string& getPrevious() const
    {
        return _tokens[1];
    }

    /// Rotate the token: current becomes previous, new current is generated.
    void rotate()
    {
        _tokens[1] = _tokens[0];
        _tokens[0] = Util::rng::getHexString(_tokenLengthBytes);
        _lastRotation = std::chrono::steady_clock::now();
    }

    /// Check if rotation is needed based on the configured interval.
    /// @param now Current time (for testing or efficiency when called repeatedly)
    /// @return true if rotation interval has elapsed
    bool needsRotation(std::chrono::steady_clock::time_point now =
                           std::chrono::steady_clock::now()) const
    {
        if (_rotationInterval.count() <= 0)
            return false;

        return (now - _lastRotation) >= _rotationInterval;
    }

    /// Rotate if the rotation interval has elapsed.
    /// @param now Current time (for testing or efficiency when called repeatedly)
    /// @return true if rotation was performed
    bool rotateIfNeeded(
        std::chrono::steady_clock::time_point now = std::chrono::steady_clock::now())
    {
        if (!needsRotation(now))
            return false;

        // A value stays valid for at most two intervals from the start of the interval in which it
        // became current:
        auto const intervals = (now - _lastRotation) / _rotationInterval;
        _tokens[1] = intervals == 1 ? _tokens[0] : Util::rng::getHexString(_tokenLengthBytes);
        _tokens[0] = Util::rng::getHexString(_tokenLengthBytes);
        _lastRotation += intervals * _rotationInterval;
        return true;
    }

    /// Check if a tag matches either the current or previous token.
    /// @param tag The tag to validate
    /// @return true if the tag matches current or previous token
    bool matches(std::string_view tag) const
    {
        if (tag.empty())
            return false;

        return _tokens[0] == tag || _tokens[1] == tag;
    }

    /// Get the time since the last rotation.
    std::chrono::milliseconds timeSinceRotation() const
    {
        return std::chrono::duration_cast<std::chrono::milliseconds>(
            std::chrono::steady_clock::now() - _lastRotation);
    }

    /// Append the token state to os, each line starting with indent.
    void dumpState(std::ostream& os, const std::string& indent = "\n  ") const
    {
        os << indent << "current: " << Util::abbreviateToken(_tokens[0]);
        os << indent << "previous: " << Util::abbreviateToken(_tokens[1]);
        os << indent << "rotationInterval: " << _rotationInterval;
        os << indent << "lastRotation: "
           << Util::getTimeForLog(std::chrono::steady_clock::now(), _lastRotation);
    }
};

/* vim:set shiftwidth=4 softtabstop=4 expandtab: */
