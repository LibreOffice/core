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

#include <string>
#include <string_view>

/// Which link addresses from a document the apps hand to the system.
namespace HyperlinkPolicy
{
inline bool isWebOrMailAddress(std::string_view address)
{
    const std::string scheme = Util::toLower(std::string(address.substr(0, address.find(':'))));
    return scheme == "https" || scheme == "http" || scheme == "mailto";
}
} // namespace HyperlinkPolicy

/* vim:set shiftwidth=4 softtabstop=4 expandtab: */
