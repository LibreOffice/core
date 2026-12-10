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

#include <rtl/ustring.hxx>

namespace vcl::pdf
{
/// The document a hybrid PDF was made from, as the PDF carries it: the name of the embedded file
/// and its media type.
struct HybridPDFDocument
{
    OUString maFileName;
    OUString maMimeType;
};

/// The embedded files that carry the document of a hybrid PDF. A hybrid PDF has exactly one
/// embedded file, and it is one of these.
inline constexpr HybridPDFDocument aHybridPDFDocuments[] = {
    { u"Original.odt"_ustr, u"application/vnd.oasis.opendocument.text"_ustr },
    { u"Original.odm"_ustr, u"application/vnd.oasis.opendocument.text-master"_ustr },
    { u"Original.odp"_ustr, u"application/vnd.oasis.opendocument.presentation"_ustr },
    { u"Original.ods"_ustr, u"application/vnd.oasis.opendocument.spreadsheet"_ustr },
    { u"Original.odg"_ustr, u"application/vnd.oasis.opendocument.graphics"_ustr },
};

/// The permission bits, of the P entry of the encryption dictionary, that a PDF saved with a
/// password grants: printing in either resolution, changes, copying, comments, filling in forms
/// and extracting for accessibility. Assembling the document is not granted.
inline constexpr sal_uInt32 nSavedPDFPermissions = 0xB3C;

/// True when a save that writes the PDF again with its open password grants everything that
/// nPermissions, the P entry of the PDF, grants.
inline bool isSavedWithSamePermissions(sal_uInt32 nPermissions)
{
    return (nPermissions & nSavedPDFPermissions) == nSavedPDFPermissions;
}
}

/* vim:set shiftwidth=4 softtabstop=4 expandtab cinoptions=b1,g0,N-s cinkeys+=0=break: */
