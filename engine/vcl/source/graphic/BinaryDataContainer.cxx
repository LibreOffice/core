/* -*- Mode: C++; tab-width: 4; indent-tabs-mode: nil; c-basic-offset: 4 -*- */
/*
 * This file is part of the Collabora Office project.
 *
 * This Source Code Form is subject to the terms of the Mozilla Public
 * License, v. 2.0. If a copy of the MPL was not distributed with this
 * file, You can obtain one at http://mozilla.org/MPL/2.0/.
 *
 */

#include <vcl/BinaryDataContainer.hxx>
#include <rtl/crc.h>
#include <unotools/tempfile.hxx>
#include <comphelper/kit.hxx>
#include <comphelper/seqstream.hxx>
#include <comphelper/hash.hxx>
#include <sal/log.hxx>

#include <atomic>
#include <functional>
#include <string_view>
#include <vector>

struct BinaryDataContainer::Impl
{
    // temp file to store the data out of RAM if necessary
    std::unique_ptr<utl::TempFileFast> mpFile;
    // the binary data
    std::shared_ptr<std::vector<sal_uInt8>> mpData;
    /// 0 means "not computed yet".
    mutable BitmapChecksum mnChecksum = 0;
    /// Holders that each account an equal share of the bytes.
    std::atomic<size_t> mnSizeHolders = 0;
    /// How many bytes the container holds. Stays right while the data sits in the temp file.
    size_t mnSize = 0;

    Impl(SvStream& stream, size_t size) { readData(stream, size); }

    /// Populate mpData from the stream
    void readData(SvStream& stream, size_t size)
    {
        auto pData = std::make_shared<std::vector<sal_uInt8>>(size);
        if (stream.ReadBytes(pData->data(), pData->size()) == size)
        {
            mpData = std::move(pData);
            mnSize = mpData->size();
        }
    }

    /// ensure the data is in-RAM
    void ensureSwappedIn()
    {
        if (mpData || !mpFile)
            return;

        auto pStream = mpFile->GetStream(StreamMode::READ);
        pStream->Seek(0);
        readData(*pStream, pStream->remainingSize());

        // Horrifying data loss ...
        SAL_WARN_IF(pStream->GetError(), "vcl",
                    "Inconsistent system - failed to swap image back in");

        // Nothing came back from the file, so the container is empty from here on.
        if (!mpData)
            mnSize = 0;
    }

    void swapOut()
    {
        if (mpFile)
        {
            // we already have it swapped out.
            mpData.reset();
            return;
        }

        if (!mpData || mpData->empty())
            return;

        mpFile.reset(new utl::TempFileFast());
        auto pStream = mpFile->GetStream(StreamMode::READWRITE);

        pStream->WriteBytes(mpData->data(), mpData->size());

        mpData.reset();
    }
};

BinaryDataContainer::BinaryDataContainer(SvStream& stream, size_t size)
    : mpImpl(new Impl(stream, size))
{
}

size_t BinaryDataContainer::calculateHash() const
{
    if (!mpImpl || !mpImpl->mpData || mpImpl->mpData->empty())
        return 0;
    // the standard hash reads the bytes several at a time, and their count changes it too
    const std::vector<sal_uInt8>& rData = *mpImpl->mpData;
    return std::hash<std::string_view>()(
        std::string_view(reinterpret_cast<const char*>(rData.data()), rData.size()));
}

BitmapChecksum BinaryDataContainer::getChecksum() const
{
    if (!mpImpl)
        return 0;

    if (mpImpl->mnChecksum != 0)
        return mpImpl->mnChecksum;

    const sal_uInt8* pData = getData();
    const size_t nSize = getSize();
    if (!pData || !nSize)
        return 0;

    mpImpl->mnChecksum = rtl_crc32(0, pData, nSize);
    return mpImpl->mnChecksum;
}

std::vector<unsigned char> BinaryDataContainer::calculateSHA1() const
{
    // The bytes come back from the temporary file first, so the count that follows is the count
    // the pointer really reaches.
    const sal_uInt8* pData = getData();
    const size_t nSize = getSize();

    comphelper::Hash aHashEngine(comphelper::HashType::SHA1);
    if (pData && nSize > 0)
        aHashEngine.update(pData, nSize);
    return aHashEngine.finalize();
}

cpo::uno::Sequence<sal_Int8> BinaryDataContainer::getCopyAsByteSequence() const
{
    if (isEmpty())
        return cpo::uno::Sequence<sal_Int8>();
    assert(mpImpl);

    ensureSwappedIn();

    // The container is empty from here on when nothing came back from the file.
    if (!mpImpl->mpData)
        return cpo::uno::Sequence<sal_Int8>();

    cpo::uno::Sequence<sal_Int8> aData(getSize());

    std::copy(mpImpl->mpData->cbegin(), mpImpl->mpData->cend(), aData.getArray());

    return aData;
}

namespace
{
/*
 * Hold a reference on the internal state in case we swap out
 * and free the vector while someone holds an SvStream pointer.
 */
class ReferencedMemoryStream : public SvMemoryStream
{
    std::shared_ptr<std::vector<sal_uInt8>> mpData;

public:
    ReferencedMemoryStream(const std::shared_ptr<std::vector<sal_uInt8>>& pData)
        : SvMemoryStream(pData->data(), pData->size(), StreamMode::READ)
        , mpData(pData)
    {
    }
};

class ReferencedXInputStream : public comphelper::MemoryInputStream
{
    std::shared_ptr<std::vector<sal_uInt8>> mpData;

public:
    ReferencedXInputStream(const std::shared_ptr<std::vector<sal_uInt8>>& pData)
        : comphelper::MemoryInputStream(reinterpret_cast<const sal_Int8*>(pData->data()),
                                        pData->size())
        , mpData(pData)
    {
    }
};
}

std::unique_ptr<SvStream> BinaryDataContainer::getAsStream() const
{
    ensureSwappedIn(); // TODO: transfer in streamed chunks
    return std::make_unique<ReferencedMemoryStream>(mpImpl->mpData);
}

cpo::uno::Reference<css::io::XInputStream> BinaryDataContainer::getAsXInputStream() const
{
    ensureSwappedIn(); // TODO: transfer in streamed chunks
    return new ReferencedXInputStream(mpImpl->mpData);
}

std::size_t BinaryDataContainer::writeToStream(SvStream& rStream) const
{
    ensureSwappedIn(); // TODO: transfer in streamed chunks
    return rStream.WriteBytes(getData(), getSize());
}

size_t BinaryDataContainer::getSize() const { return mpImpl ? mpImpl->mnSize : 0; }

size_t BinaryDataContainer::getSizeBytes() const
{
    return mpImpl && mpImpl->mpData ? mpImpl->mpData->size() : 0;
}

void BinaryDataContainer::addSizeHolder() const
{
    if (mpImpl)
        ++mpImpl->mnSizeHolders;
}

void BinaryDataContainer::removeSizeHolder() const
{
    if (mpImpl)
    {
        assert(mpImpl->mnSizeHolders > 0);
        --mpImpl->mnSizeHolders;
    }
}

size_t BinaryDataContainer::getSizeHolderCount() const
{
    return mpImpl ? mpImpl->mnSizeHolders.load() : 0;
}

bool BinaryDataContainer::isEmpty() const { return !mpImpl || mpImpl->mnSize == 0; }

const sal_uInt8* BinaryDataContainer::getData() const
{
    ensureSwappedIn();
    return mpImpl && mpImpl->mpData ? mpImpl->mpData->data() : nullptr;
}

std::shared_ptr<const std::vector<sal_uInt8>> BinaryDataContainer::getSharedData() const
{
    ensureSwappedIn();
    return mpImpl ? mpImpl->mpData : nullptr;
}

void BinaryDataContainer::ensureSwappedIn() const
{
    if (mpImpl)
        mpImpl->ensureSwappedIn();
}

bool BinaryDataContainer::canSwapOut() const
{
    // Only bother reducing memory footprint in kit mode - for mobile/online etc.
    if (!mpImpl || !comphelper::COKit::isActive())
        return false;

    // Every registered size holder still reads these bytes from memory, so the swap to disk
    // happens once the last holder is gone.
    if (mpImpl->mnSizeHolders > 0)
        return false;

    return mpImpl->mpData && !mpImpl->mpData->empty();
}

void BinaryDataContainer::swapOut() const
{
    if (!canSwapOut())
        return;

    mpImpl->swapOut();
}

/* vim:set shiftwidth=4 softtabstop=4 expandtab: */
