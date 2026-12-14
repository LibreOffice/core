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

#include <algorithm>
#include <iterator>
#include <string_view>

/// The messages the settings page in a window of its own may send to native code. The window has no
/// document, so the page reads and writes the settings and reports that it is done.
namespace SettingsPageMessages
{
/// Commands that the page sends without waiting for a reply.
inline constexpr std::string_view ALLOWED_MESSAGES[] = {
    "DELETESETTINGS", "SETTINGSCLOSED", "SETUIZOOM", "UPLOADSETTINGS",
};

/// Commands that the page sends and then waits for a reply.
inline constexpr std::string_view ALLOWED_CALLS[] = {
    "FETCHAIMODELS", "FETCHSETTINGSCONFIG", "FETCHSETTINGSFILE", "GETUIZOOM",
};

inline bool isAllowedMessage(std::string_view command)
{
    return std::find(std::begin(ALLOWED_MESSAGES), std::end(ALLOWED_MESSAGES), command)
           != std::end(ALLOWED_MESSAGES);
}

inline bool isAllowedCall(std::string_view command)
{
    return std::find(std::begin(ALLOWED_CALLS), std::end(ALLOWED_CALLS), command)
           != std::end(ALLOWED_CALLS);
}

inline bool isAllowed(std::string_view command)
{
    return isAllowedMessage(command) || isAllowedCall(command);
}
} // namespace SettingsPageMessages

/* vim:set shiftwidth=4 softtabstop=4 expandtab: */
