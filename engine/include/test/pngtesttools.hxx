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
#include <test/testdllapi.hxx>

#include <sal/types.h>

#include <string_view>
#include <vector>

class SvStream;

/// Test helpers for building PNG files.
class OOO_DLLPUBLIC_TEST PngTestTools
{
public:
    /// Return the PNG in rPng with an extra chunk right after the IHDR chunk. The extra chunk has
    /// the type sType, the data sData and a correct CRC. rPng is read from its start.
    static std::vector<sal_uInt8> insertChunkAfterHeader(SvStream& rPng, std::string_view sType,
                                                         std::string_view sData);
};

/* vim:set shiftwidth=4 softtabstop=4 expandtab cinoptions=b1,g0,N-s cinkeys+=0=break: */
