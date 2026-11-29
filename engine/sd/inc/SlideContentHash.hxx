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

#include <string_view>
#include <vector>

#include <rtl/ustring.hxx>

#include "sddllapi.h"

class SdDrawDocument;

namespace sd
{
/// One slide and the hash of its content.
struct SlideContentHash
{
    /// The identifier of the slide, in braced form.
    OUString maGuid;
    /// 64 hexadecimal digits. The first 32 change with anything the slide shows. The last 32
    /// change only with the master page the slide uses and what that master page names.
    OUString maHash;
};

/// The part of the content hash rHash that covers the master page of the slide alone, or empty
/// for a hash that holds no such part.
inline std::u16string_view GetDesignHash(std::u16string_view rHash)
{
    return rHash.size() == 64 ? rHash.substr(32) : std::u16string_view();
}

/** The content hash of every slide of rDoc, in slide order.

    The hash of a slide covers what a copy of the slide in another document takes from this one:
    the shapes and the text of the slide, its notes, its transition and its animations, the
    master page it uses, and every style, layout and font any of them names. An image counts by
    the checksum it already holds, so no image is read again. Two slides that hold the same
    content hash the same, in this document or after it was saved and read again.

    The hash leaves out what changes with no change to the slide itself: the name, the
    position and the identifier of the slide, the identifiers of its notes page and of its
    master page, the names the file format generates for automatic styles and for
    shapes, and the text of a field that shows the slide number, the slide count or the
    current date.

    The hash is made from the ODF form of the document, which is written into memory for it with
    no image in it, so it sees every property the file format keeps. The whole document is
    written on every call, and nothing is kept between calls: a change made through the API
    reaches the document with no notification, so a kept hash could describe a slide that has
    changed since.

    A document that was never saved writes some defaults another way than the same document
    read from its file, so its slides hash differently before the first save and after it.

    @return one hash for each slide, or nothing when the document could not be written.
*/
SD_DLLPUBLIC std::vector<SlideContentHash> ComputeSlideContentHashes(SdDrawDocument& rDoc);
}

/* vim:set shiftwidth=4 softtabstop=4 expandtab cinoptions=b1,g0,N-s cinkeys+=0=break: */
