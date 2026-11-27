/* -*- Mode: C++; tab-width: 4; indent-tabs-mode: nil; c-basic-offset: 4 -*- */
/*
 * This file is part of the Collabora Office project.
 *
 * This Source Code Form is subject to the terms of the Mozilla Public
 * License, v. 2.0. If a copy of the MPL was not distributed with this
 * file, You can obtain one at http://mozilla.org/MPL/2.0/.
 *
 * This file incorporates work covered by the following license notice:
 *
 *   Licensed to the Apache Software Foundation (ASF) under one or more
 *   contributor license agreements. See the NOTICE file distributed
 *   with this work for additional information regarding copyright
 *   ownership. The ASF licenses this file to you under the Apache
 *   License, Version 2.0 (the "License"); you may not use this file
 *   except in compliance with the License. You may obtain a copy of
 *   the License at http://www.apache.org/licenses/LICENSE-2.0 .
 */

#pragma once

#include <vcl/filter/ImportOutput.hxx>
#include <vcl/filter/PngImageReader.hxx>
#include <vcl/graphicfilter.hxx>
#include <vcl/BitmapWriteAccess.hxx>
#include <tools/stream.hxx>

namespace vcl
{
bool ImportPNG(SvStream& rInputStream, ImportOutput& rImportOutput,
               GraphicFilterImportFlags nImportFlags, BitmapScopedWriteAccess* pAccess);

// Walks the chunks of the PNG that starts at the current position of rStream, from IHDR up to and
// including IEND. The stream is set to big-endian. For each chunk, rVisitChunk gets the chunk type
// and data size, with the stream at the start of the chunk. The walk then continues at the next
// chunk, wherever rVisitChunk left the stream. Returns true when IEND is reached, with the stream
// right after IEND. Returns false when the signature or the chunk framing is invalid, when a chunk
// does not fit in the stream, or when rVisitChunk returns false. The stream keeps the position and
// byte order it has when the walk ends.
template <typename VisitChunk> bool walkPngChunks(SvStream& rStream, VisitChunk&& rVisitChunk)
{
    rStream.SetEndian(SvStreamEndian::BIG);
    sal_uInt64 nSignature = 0;
    rStream.ReadUInt64(nSignature);
    if (!rStream.good() || nSignature != PNG_SIGNATURE)
        return false;
    bool bFirstChunk = true;
    while (rStream.good())
    {
        const sal_uInt64 nChunkStart = rStream.Tell();
        sal_uInt32 nSize = 0, nType = 0;
        rStream.ReadUInt32(nSize).ReadUInt32(nType);
        if (!rStream.good() || sal_uInt64(nSize) + PNG_CRC_SIZE > rStream.remainingSize())
            return false;
        if (bFirstChunk && (nType != PNG_IHDR_SIGNATURE || nSize != PNG_IHDR_SIZE))
            return false;
        if (nType == PNG_IEND_SIGNATURE && nSize != PNG_IEND_SIZE)
            return false;
        bFirstChunk = false;
        rStream.Seek(nChunkStart);
        if (!rVisitChunk(nType, nSize))
            return false;
        rStream.Seek(nChunkStart + PNG_SIZE_SIZE + PNG_TYPE_SIZE + sal_uInt64(nSize)
                     + PNG_CRC_SIZE);
        if (nType == PNG_IEND_SIGNATURE)
            return true;
    }
    return false;
}
}

/* vim:set shiftwidth=4 softtabstop=4 expandtab: */
