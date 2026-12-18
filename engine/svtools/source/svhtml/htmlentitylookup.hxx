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

#include <sal/config.h>
#include <sal/types.h>

#include <string_view>

namespace svtools
{
inline constexpr sal_Int32 MAX_HTML5_ENTITY_LEN = 31;

struct LegacyEntityMatch
{
    std::u16string_view sReplacement;
    sal_Int32 nLength = 0;
};

/// Look up an HTML5 / MathML named character reference (without '&' and ';').
/// Returns an empty view when unknown.
std::u16string_view lookupHTML5Entity(std::u16string_view rName);

/// Look up an HTML5 legacy named character reference that may omit the trailing ';'.
/// Returns an empty view when unknown or not in the legacy set.
std::u16string_view lookupLegacyHTMLEntity(std::u16string_view rName);

/// Match the longest HTML5 legacy prefix of rName.
/// Returns an empty replacement and length 0 when no legacy prefix matches.
LegacyEntityMatch matchLegacyPrefix(std::u16string_view rName);
}

/* vim:set shiftwidth=4 softtabstop=4 expandtab cinoptions=b1,g0,N-s cinkeys+=0=break: */
