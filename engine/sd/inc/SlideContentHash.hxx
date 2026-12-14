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
    /// 64 hexadecimal digits. The first 32 change only with what the slide holds of its own, and
    /// the last 32 only with the master page the slide uses and the styles of that master page.
    OUString maHash;
};

/// The part of the content hash rHash that covers what the slide holds of its own, without its
/// master page: the first 32 digits.
inline std::u16string_view GetOwnContentHash(std::u16string_view rHash)
{
    return rHash.substr(0, std::min<size_t>(rHash.size(), 32));
}

/// The part of the content hash rHash that covers the master page of the slide alone, or empty
/// for a hash that holds no such part.
inline std::u16string_view GetDesignHash(std::u16string_view rHash)
{
    return rHash.size() == 64 ? rHash.substr(32) : std::u16string_view();
}

/** The content hash of every slide of rDoc, in slide order.

    The hash of a slide covers what a copy of the slide in another document takes from this
    one. It is made from what the UNO API reports for the slide: the properties of the slide and
    of every shape on it and on its notes page, the text of each shape with the attributes of
    each run, the cells of each table, the animations, the size and the header and footer
    settings of the notes page, and the master page the slide uses with the styles that belong
    to that master page. A property that a shape or a text takes from its style counts through
    the style, which is hashed once with the values of its parents and the defaults of the
    document, so a changed style changes the hash of the slides that use it. A style of the
    master page counts in the part for the master page, and in the part for the slide only by
    its name in the master page, so a changed master page leaves that part. An image counts by
    the checksum it holds, so no image is decoded. Two slides that hold the same content hash
    the same, whether or not a text of one of them is being edited. A document that was never
    saved holds some values another way than the same document read from its file, so a slide
    can hash differently before the first save and after it.

    The hash leaves out what says nothing about the content of the slide: the name, the
    position and the identifier of the slide, the name of its master page, the text of a field
    that shows the slide number, the slide count or the current date, and every property that
    cannot be set, since those are worked out from the others. The comments on a slide are left
    out, since a copy of the slide takes none along. Of an embedded object, the image that
    stands for it counts and what the object holds inside does not.

    @return one hash for each slide, or nothing when the slides could not be read.
*/
SD_DLLPUBLIC std::vector<SlideContentHash> ComputeSlideContentHashes(SdDrawDocument& rDoc);

/// Whether rHash has the shape of a content hash: 64 hexadecimal digits, or the 32 of a hash
/// with no part for the master page.
SD_DLLPUBLIC bool IsSlideContentHash(std::u16string_view rHash);

/// Takes the content hash from every slide of rDoc. Each slide gets a new one when its hash is
/// next asked for.
SD_DLLPUBLIC void ClearSlideContentHashes(SdDrawDocument& rDoc);

/** Makes the content hash of the slides of rDoc and stores each one on its slide. A slide that
    was written out of another document holds the hash of the slide it is a copy of, and keeps
    it.

    @param bOnlyMissing whether a slide that holds a hash keeps it, so that only the other slides
        are hashed.
*/
SD_DLLPUBLIC void UpdateSlideContentHashes(SdDrawDocument& rDoc, bool bOnlyMissing);

/** The content hash that each slide of rDoc holds, in slide order. A slide that holds none is
    given one first.

    @return one hash for each slide, or nothing when a slide could not be given one.
*/
SD_DLLPUBLIC std::vector<SlideContentHash> GetSlideContentHashes(SdDrawDocument& rDoc);
}

/* vim:set shiftwidth=4 softtabstop=4 expandtab cinoptions=b1,g0,N-s cinkeys+=0=break: */
