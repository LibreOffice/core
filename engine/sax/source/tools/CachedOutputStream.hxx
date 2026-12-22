/* -*- Mode: C++; tab-width: 4; indent-tabs-mode: nil; c-basic-offset: 4 -*- */
/*
 * This file is part of the Collabora Office project.
 *
 * This Source Code Form is subject to the terms of the Mozilla Public
 * License, v. 2.0. If a copy of the MPL was not distributed with this
 * file, You can obtain one at http://mozilla.org/MPL/2.0/.
 */

#pragma once

#include <sal/types.h>
#include <rtl/byteseq.hxx>

#include <com/sun/star/io/XOutputStream.hpp>
#include <cpo/uno/Sequence.hxx>

#include <algorithm>
#include <cstring>
#include <memory>

namespace sax_fastparser {

typedef rtl::ByteSequence Int8Sequence;

class ForMergeBase
{
public:
    virtual ~ForMergeBase() {}
    virtual void append( const Int8Sequence& rWhat ) = 0;
};

class CachedOutputStream
{
    /// When buffer hits this size, it's written to mxOutputStream
    static constexpr sal_Int32 mnMaximumSize = 0x100000; // 1Mbyte
    /// The buffer starts at this size and doubles up to mnMaximumSize as the output grows
    static constexpr sal_Int32 mnInitialSize = 0x10000; // 64 KB

    /// ForMerge structure is used for sorting elements in Writer
    std::shared_ptr< ForMergeBase > mpForMerge;
    Int8Sequence maCache;
    /// Output stream, usually writing data into files.
    cpo::uno::Reference< css::io::XOutputStream > mxOutputStream;
    uno_Sequence *pSeq;
    sal_Int32 mnCacheWrittenSize;
    sal_Int32 mnCacheSize;
    bool mbWriteToOutStream;

    void grow(sal_Int32 nNeeded)
    {
        sal_Int32 nSize = mnCacheSize;
        while (nSize < nNeeded)
            nSize *= 2;
        nSize = std::min(nSize, mnMaximumSize);

        // A new buffer without zero fill, so its pages past the written data stay untouched.
        Int8Sequence aCache(nSize, rtl::BYTESEQ_NODEFAULT);
        memcpy(aCache.get()->elements, pSeq->elements, mnCacheWrittenSize);
        maCache = std::move(aCache);
        pSeq = maCache.get();
        mnCacheSize = nSize;
    }

public:
    CachedOutputStream() : maCache(mnInitialSize, rtl::BYTESEQ_NODEFAULT)
                         , pSeq(maCache.get())
                         , mnCacheWrittenSize(0)
                         , mnCacheSize(mnInitialSize)
                         , mbWriteToOutStream(true)
    {}

    const cpo::uno::Reference< css::io::XOutputStream >& getOutputStream() const
    {
        return mxOutputStream;
    }

    void setOutputStream( const cpo::uno::Reference< css::io::XOutputStream >& xOutputStream )
    {
        mxOutputStream = xOutputStream;
    }

    void setOutput(const std::shared_ptr<ForMergeBase>& pForMerge)
    {
        flush();
        mbWriteToOutStream = false;
        mpForMerge = pForMerge;
    }

    void resetOutputToStream()
    {
        flush();
        mbWriteToOutStream = true;
        mpForMerge.reset();
    }

    /// cache string and if limit is hit, flush
    void writeBytes( const sal_Int8* pStr, sal_Int32 nLen )
    {
        // Write when the buffer gets big enough
        if (mnCacheWrittenSize + nLen > mnMaximumSize)
        {
            flush();

            // Writer does some elements sorting, so it can accumulate
            // pretty big strings in FastSaxSerializer::ForMerge.
            // In that case, just flush data and write immediately.
            if (nLen > mnMaximumSize)
            {
                if (mbWriteToOutStream)
                    mxOutputStream->writeBytes( cpo::uno::Sequence<sal_Int8>(pStr, nLen) );
                else
                    mpForMerge->append( Int8Sequence(pStr, nLen) );
                return;
            }
        }

        if (mnCacheWrittenSize + nLen > mnCacheSize)
            grow(mnCacheWrittenSize + nLen);

        memcpy(pSeq->elements + mnCacheWrittenSize, pStr, nLen);
        mnCacheWrittenSize += nLen;
    }

    /// immediately write buffer into mxOutputStream and clear
    void flush()
    {
        // resize the Sequence to written size
        pSeq->nElements = mnCacheWrittenSize;
        if (mbWriteToOutStream)
            mxOutputStream->writeBytes( cpo::uno::toUnoSequence(maCache) );
        else
            mpForMerge->append( maCache );
        // and next time write to the beginning
        mnCacheWrittenSize = 0;
    }
};

}

/* vim:set shiftwidth=4 softtabstop=4 expandtab: */
