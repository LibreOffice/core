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

#include <sal/config.h>

#include <test/pngtesttools.hxx>

#include <rtl/crc.h>
#include <rtl/string.hxx>
#include <tools/stream.hxx>
#include <vcl/filter/PngImageReader.hxx>

std::vector<sal_uInt8> PngTestTools::insertChunkAfterHeader(SvStream& rPng, std::string_view sType,
                                                            std::string_view sData)
{
    constexpr sal_uInt64 nHeaderEnd
        = PNG_SIGNATURE_SIZE + PNG_SIZE_SIZE + PNG_TYPE_SIZE + PNG_IHDR_SIZE + PNG_CRC_SIZE;
    SvMemoryStream aResult;
    aResult.SetEndian(SvStreamEndian::BIG);
    rPng.Seek(0);
    aResult.WriteStream(rPng, nHeaderEnd);
    // The CRC covers the chunk type and the chunk data.
    const OString sTypeAndData = OString::Concat(sType) + sData;
    aResult.WriteUInt32(sData.size());
    aResult.WriteBytes(sTypeAndData.getStr(), sTypeAndData.getLength());
    aResult.WriteUInt32(rtl_crc32(0, sTypeAndData.getStr(), sTypeAndData.getLength()));
    aResult.WriteStream(rPng);
    const auto* pBytes = static_cast<const sal_uInt8*>(aResult.GetData());
    return std::vector<sal_uInt8>(pBytes, pBytes + aResult.Tell());
}

/* vim:set shiftwidth=4 softtabstop=4 expandtab cinoptions=b1,g0,N-s cinkeys+=0=break: */
