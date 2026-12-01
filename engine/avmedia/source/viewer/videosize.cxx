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

#include <avmedia/mediawindow.hxx>

#include <tools/stream.hxx>
#include <tools/urlobj.hxx>

#include <o3tl/string_view.hxx>

#include <algorithm>
#include <array>
#include <memory>
#include <string_view>
#include <utility>

namespace
{
// A width or height above this is not a real video, so the header that gave it is broken.
constexpr sal_uInt64 MaxVideoSide = 65535;

constexpr sal_uInt32 fourCC(const char (&rCode)[5])
{
    return (sal_uInt32(sal_uInt8(rCode[0])) << 24) | (sal_uInt32(sal_uInt8(rCode[1])) << 16)
           | (sal_uInt32(sal_uInt8(rCode[2])) << 8) | sal_uInt32(sal_uInt8(rCode[3]));
}

// What the container headers say about the tracks of a file.
struct MediaTracks
{
    // Whether the headers list any track.
    bool bAnyTrack = false;
    // Whether one of the tracks is a video track.
    bool bVideoTrack = false;
    // The display size of the first video track that gives one, empty when none does.
    Size aVideoSize;
};

Size makeVideoSize(sal_uInt64 nWidth, sal_uInt64 nHeight)
{
    if (nWidth == 0 || nHeight == 0 || nWidth > MaxVideoSide || nHeight > MaxVideoSide)
        return Size();
    return Size(static_cast<tools::Long>(nWidth), static_cast<tools::Long>(nHeight));
}

// MP4 and QuickTime files (ISO base media file format) are a tree of boxes. Each box starts with
// a 32-bit size and a four-character type. A size of 1 means a 64-bit size follows the type, and
// a size of 0 means the box runs to the end of its parent.
struct Box
{
    sal_uInt32 nType = 0;
    sal_uInt64 nEnd = 0;
};

// Reads the header of the box at the current position. The stream is left at the box contents.
bool readBox(SvStream& rStream, sal_uInt64 nParentEnd, Box& rBox)
{
    const sal_uInt64 nStart = rStream.Tell();
    if (nStart >= nParentEnd || nParentEnd - nStart < 8)
        return false;

    sal_uInt32 nSize32 = 0;
    rStream.ReadUInt32(nSize32).ReadUInt32(rBox.nType);
    if (!rStream.good())
        return false;

    sal_uInt64 nSize = nSize32;
    if (nSize32 == 1)
    {
        if (nParentEnd - nStart < 16)
            return false;
        rStream.ReadUInt64(nSize);
        if (!rStream.good())
            return false;
    }
    else if (nSize32 == 0)
        nSize = nParentEnd - nStart;

    const sal_uInt64 nHeaderSize = rStream.Tell() - nStart;
    if (nSize < nHeaderSize || nSize > nParentEnd - nStart)
        return false;

    rBox.nEnd = nStart + nSize;
    return true;
}

// Finds the first child box of the given type, leaving the stream at its contents.
bool findBox(SvStream& rStream, sal_uInt64 nParentEnd, sal_uInt32 nType, Box& rBox)
{
    while (readBox(rStream, nParentEnd, rBox))
    {
        if (rBox.nType == nType)
            return true;
        rStream.Seek(rBox.nEnd);
    }
    return false;
}

// The track header box holds the display size of the track as 16.16 fixed-point numbers, after a
// transformation matrix that also records a rotation.
Size readTrackHeaderSize(SvStream& rStream, sal_uInt64 nEnd)
{
    sal_uInt8 nVersion = 0;
    rStream.ReadUChar(nVersion);
    // Flags, then the times, the track id and the duration, which are longer in version 1.
    rStream.SeekRel(3 + (nVersion == 1 ? 32 : 20));
    // Reserved, layer, alternate group, volume and reserved.
    rStream.SeekRel(16);

    std::array<sal_Int32, 9> aMatrix{};
    for (sal_Int32& rValue : aMatrix)
        rStream.ReadInt32(rValue);
    sal_uInt32 nWidth = 0;
    sal_uInt32 nHeight = 0;
    rStream.ReadUInt32(nWidth).ReadUInt32(nHeight);
    if (!rStream.good() || rStream.Tell() > nEnd)
        return Size();

    // A quarter turn leaves zero on the diagonal of the matrix, and the picture shows on its side.
    if (aMatrix[0] == 0 && aMatrix[4] == 0 && aMatrix[1] != 0)
        std::swap(nWidth, nHeight);

    return makeVideoSize(nWidth >> 16, nHeight >> 16);
}

// Whether the track's media handler box names a video track.
bool isVideoTrack(SvStream& rStream, sal_uInt64 nTrackEnd)
{
    Box aMedia;
    if (!findBox(rStream, nTrackEnd, fourCC("mdia"), aMedia))
        return false;
    Box aHandler;
    if (!findBox(rStream, aMedia.nEnd, fourCC("hdlr"), aHandler))
        return false;

    // Version and flags, then a predefined field, then the handler type.
    rStream.SeekRel(8);
    sal_uInt32 nHandlerType = 0;
    rStream.ReadUInt32(nHandlerType);
    return rStream.good() && rStream.Tell() <= aHandler.nEnd && nHandlerType == fourCC("vide");
}

MediaTracks readIsoMediaTracks(SvStream& rStream, sal_uInt64 nFileEnd)
{
    rStream.SetEndian(SvStreamEndian::BIG);
    rStream.Seek(0);

    MediaTracks aTracks;
    Box aMovie;
    if (!findBox(rStream, nFileEnd, fourCC("moov"), aMovie))
        return aTracks;

    Box aTrack;
    while (findBox(rStream, aMovie.nEnd, fourCC("trak"), aTrack))
    {
        aTracks.bAnyTrack = true;
        const sal_uInt64 nTrackStart = rStream.Tell();
        Size aSize;
        Box aHeader;
        if (findBox(rStream, aTrack.nEnd, fourCC("tkhd"), aHeader))
            aSize = readTrackHeaderSize(rStream, aHeader.nEnd);

        rStream.Seek(nTrackStart);
        if (isVideoTrack(rStream, aTrack.nEnd))
        {
            aTracks.bVideoTrack = true;
            if (aTracks.aVideoSize.IsEmpty())
                aTracks.aVideoSize = aSize;
        }

        rStream.Seek(aTrack.nEnd);
    }
    return aTracks;
}

// Matroska and WebM files are EBML: each element has a variable-length id, then a variable-length
// size. The count of leading zero bits in the first byte gives the length of each number.
int numberLength(sal_uInt8 nFirstByte)
{
    for (int nLength = 1; nLength <= 8; ++nLength)
        if (nFirstByte & (0x80 >> (nLength - 1)))
            return nLength;
    return 0;
}

struct Element
{
    sal_uInt32 nId = 0;
    sal_uInt64 nEnd = 0;
    // The size field had all its value bits set, so the element runs to the end of its parent.
    bool bUnknownSize = false;
};

// Reads the header of the element at the current position. The stream is left at the element
// contents. The id keeps its length bits, as the specification writes ids that way.
bool readElement(SvStream& rStream, sal_uInt64 nParentEnd, Element& rElement)
{
    sal_uInt8 nByte = 0;
    rStream.ReadUChar(nByte);
    const int nIdLength = numberLength(nByte);
    if (!rStream.good() || nIdLength == 0 || nIdLength > 4)
        return false;
    rElement.nId = nByte;
    for (int i = 1; i < nIdLength; ++i)
    {
        rStream.ReadUChar(nByte);
        rElement.nId = (rElement.nId << 8) | nByte;
    }

    rStream.ReadUChar(nByte);
    const int nSizeLength = numberLength(nByte);
    if (!rStream.good() || nSizeLength == 0)
        return false;
    const sal_uInt8 nValueMask = 0xFF >> nSizeLength;
    sal_uInt64 nSize = nByte & nValueMask;
    bool bAllOnes = (nSize == nValueMask);
    for (int i = 1; i < nSizeLength; ++i)
    {
        rStream.ReadUChar(nByte);
        nSize = (nSize << 8) | nByte;
        bAllOnes = bAllOnes && nByte == 0xFF;
    }
    if (!rStream.good())
        return false;

    const sal_uInt64 nStart = rStream.Tell();
    if (nStart > nParentEnd)
        return false;
    rElement.bUnknownSize = bAllOnes;
    if (bAllOnes)
        rElement.nEnd = nParentEnd;
    else if (nSize <= nParentEnd - nStart)
        rElement.nEnd = nStart + nSize;
    else
        return false;
    return true;
}

bool readUnsigned(SvStream& rStream, const Element& rElement, sal_uInt64& rValue)
{
    const sal_uInt64 nLength = rElement.nEnd - rStream.Tell();
    if (nLength == 0 || nLength > 8)
        return false;
    rValue = 0;
    for (sal_uInt64 i = 0; i < nLength; ++i)
    {
        sal_uInt8 nByte = 0;
        rStream.ReadUChar(nByte);
        rValue = (rValue << 8) | nByte;
    }
    return rStream.good();
}

constexpr sal_uInt32 EbmlHeaderId = 0x1A45DFA3;
constexpr sal_uInt32 SegmentId = 0x18538067;
constexpr sal_uInt32 TracksId = 0x1654AE6B;
constexpr sal_uInt32 ClusterId = 0x1F43B675;
constexpr sal_uInt32 TrackEntryId = 0xAE;
constexpr sal_uInt32 TrackTypeId = 0x83;
constexpr sal_uInt32 VideoId = 0xE0;
constexpr sal_uInt32 PixelWidthId = 0xB0;
constexpr sal_uInt32 PixelHeightId = 0xBA;
constexpr sal_uInt32 DisplayWidthId = 0x54B0;
constexpr sal_uInt32 DisplayHeightId = 0x54BA;
constexpr sal_uInt32 DisplayUnitId = 0x54B2;
constexpr sal_uInt64 VideoTrackType = 1;

// The display size is in pixels when the display unit is absent or zero. In centimetres, in
// inches or as a bare aspect ratio it gives only the shape of the picture, which then keeps its
// pixel height.
Size readVideoElementSize(SvStream& rStream, const Element& rVideo)
{
    sal_uInt64 nPixelWidth = 0, nPixelHeight = 0, nDisplayWidth = 0, nDisplayHeight = 0;
    sal_uInt64 nDisplayUnit = 0;
    Element aElement;
    while (rStream.Tell() < rVideo.nEnd && readElement(rStream, rVideo.nEnd, aElement))
    {
        bool bRead = true;
        switch (aElement.nId)
        {
            case PixelWidthId:
                bRead = readUnsigned(rStream, aElement, nPixelWidth);
                break;
            case PixelHeightId:
                bRead = readUnsigned(rStream, aElement, nPixelHeight);
                break;
            case DisplayWidthId:
                bRead = readUnsigned(rStream, aElement, nDisplayWidth);
                break;
            case DisplayHeightId:
                bRead = readUnsigned(rStream, aElement, nDisplayHeight);
                break;
            case DisplayUnitId:
                bRead = readUnsigned(rStream, aElement, nDisplayUnit);
                break;
        }
        if (!bRead)
            return Size();
        rStream.Seek(aElement.nEnd);
    }

    if (nDisplayWidth && nDisplayHeight)
    {
        if (nDisplayUnit == 0)
            return makeVideoSize(nDisplayWidth, nDisplayHeight);
        if (nDisplayUnit <= 3 && nPixelHeight <= MaxVideoSide && nDisplayWidth <= MaxVideoSide)
            return makeVideoSize(nPixelHeight * nDisplayWidth / nDisplayHeight, nPixelHeight);
    }
    return makeVideoSize(nPixelWidth, nPixelHeight);
}

// Adds the track entry to rTracks. A broken entry is left out.
void readTrackEntry(SvStream& rStream, const Element& rEntry, MediaTracks& rTracks)
{
    sal_uInt64 nTrackType = 0;
    Size aSize;
    Element aElement;
    while (rStream.Tell() < rEntry.nEnd && readElement(rStream, rEntry.nEnd, aElement))
    {
        if (aElement.nId == TrackTypeId && !readUnsigned(rStream, aElement, nTrackType))
            return;
        if (aElement.nId == VideoId)
            aSize = readVideoElementSize(rStream, aElement);
        rStream.Seek(aElement.nEnd);
    }

    rTracks.bAnyTrack = true;
    if (nTrackType == VideoTrackType)
    {
        rTracks.bVideoTrack = true;
        if (rTracks.aVideoSize.IsEmpty())
            rTracks.aVideoSize = aSize;
    }
}

MediaTracks readMatroskaTracks(SvStream& rStream, sal_uInt64 nFileEnd)
{
    MediaTracks aTracks;
    rStream.Seek(0);
    Element aHeader;
    if (!readElement(rStream, nFileEnd, aHeader) || aHeader.nId != EbmlHeaderId)
        return aTracks;
    rStream.Seek(aHeader.nEnd);

    Element aSegment;
    if (!readElement(rStream, nFileEnd, aSegment) || aSegment.nId != SegmentId)
        return aTracks;

    // The track list comes before the first cluster of frames, and a cluster can have an unknown
    // size, so the search stops there.
    Element aElement;
    while (rStream.Tell() < aSegment.nEnd && readElement(rStream, aSegment.nEnd, aElement))
    {
        if (aElement.nId == ClusterId || aElement.bUnknownSize)
            break;
        if (aElement.nId == TracksId)
        {
            Element aEntry;
            while (rStream.Tell() < aElement.nEnd && readElement(rStream, aElement.nEnd, aEntry))
            {
                if (aEntry.nId == TrackEntryId)
                    readTrackEntry(rStream, aEntry, aTracks);
                rStream.Seek(aEntry.nEnd);
            }
            return aTracks;
        }
        rStream.Seek(aElement.nEnd);
    }
    return aTracks;
}

bool startsWith(const std::array<sal_uInt8, 64>& rStart, size_t nRead, size_t nOffset,
                std::string_view aBytes)
{
    return nOffset + aBytes.size() <= nRead
           && std::equal(aBytes.begin(), aBytes.end(), rStart.begin() + nOffset,
                         [](char c, sal_uInt8 n) { return sal_uInt8(c) == n; });
}

// Whether the first bytes of the file are those of a format that holds sound only.
bool isAudioFormat(const std::array<sal_uInt8, 64>& rStart, size_t nRead)
{
    // MP3 starts with its tag or with the sync bits of its first frame. AAC in ADTS frames has the
    // same sync bits.
    if (startsWith(rStart, nRead, 0, "ID3")
        || (nRead >= 2 && rStart[0] == 0xFF && (rStart[1] & 0xE0) == 0xE0))
        return true;
    if (startsWith(rStart, nRead, 0, "RIFF") && startsWith(rStart, nRead, 8, "WAVE"))
        return true;
    if (startsWith(rStart, nRead, 0, "FORM")
        && (startsWith(rStart, nRead, 8, "AIFF") || startsWith(rStart, nRead, 8, "AIFC")))
        return true;
    if (startsWith(rStart, nRead, 0, "fLaC"))
        return true;
    // An Ogg file names its codec in the first packet, which starts after the page header and its
    // table of segment lengths. Theora is video.
    if (startsWith(rStart, nRead, 0, "OggS") && nRead > 26)
    {
        const size_t nPacket = 27 + rStart[26];
        return startsWith(rStart, nRead, nPacket, "\x01vorbis")
               || startsWith(rStart, nRead, nPacket, "OpusHead")
               || startsWith(rStart, nRead, nPacket, "\x7f" "FLAC");
    }
    return false;
}

// The local file of rURL, open for reading, or nothing when the URL is not a local file.
std::unique_ptr<SvFileStream> openLocalFile(std::u16string_view rURL)
{
    const INetURLObject aURL(rURL);
    if (aURL.GetProtocol() != INetProtocol::File)
        return nullptr;

    auto pStream
        = std::make_unique<SvFileStream>(aURL.getFSysPath(FSysStyle::Detect), StreamMode::READ);
    if (!pStream->IsOpen())
        return nullptr;
    return pStream;
}

// The tracks of a Matroska, WebM, MP4 or QuickTime file whose first bytes are rStart.
MediaTracks readTracks(SvStream& rStream, const std::array<sal_uInt8, 64>& rStart, size_t nRead)
{
    if (nRead < 8)
        return MediaTracks();

    const sal_uInt64 nFileEnd = rStream.TellEnd();
    // Both container formats name themselves in the first bytes of the file.
    if (rStart[0] == 0x1A && rStart[1] == 0x45 && rStart[2] == 0xDF && rStart[3] == 0xA3)
        return readMatroskaTracks(rStream, nFileEnd);
    // Older QuickTime files can start with another top-level box instead of the file type box.
    const sal_uInt32 nFirstBoxType = (sal_uInt32(rStart[4]) << 24) | (sal_uInt32(rStart[5]) << 16)
                                     | (sal_uInt32(rStart[6]) << 8) | sal_uInt32(rStart[7]);
    for (sal_uInt32 nType : { fourCC("ftyp"), fourCC("moov"), fourCC("mdat"), fourCC("wide"),
                              fourCC("free"), fourCC("skip") })
        if (nFirstBoxType == nType)
            return readIsoMediaTracks(rStream, nFileEnd);
    return MediaTracks();
}
}

namespace avmedia
{
Size MediaWindow::readVideoSize(std::u16string_view rURL)
{
    std::unique_ptr<SvFileStream> pStream = openLocalFile(rURL);
    if (!pStream)
        return Size();

    std::array<sal_uInt8, 64> aStart{};
    const size_t nRead = pStream->ReadBytes(aStart.data(), aStart.size());
    return readTracks(*pStream, aStart, nRead).aVideoSize;
}

bool MediaWindow::isAudioOnly(std::u16string_view rURL, std::u16string_view rMimeType)
{
    if (o3tl::starts_with(rMimeType, u"audio/"))
        return true;

    std::unique_ptr<SvFileStream> pStream = openLocalFile(rURL);
    if (!pStream)
        return false;

    std::array<sal_uInt8, 64> aStart{};
    const size_t nRead = pStream->ReadBytes(aStart.data(), aStart.size());
    if (isAudioFormat(aStart, nRead))
        return true;

    const MediaTracks aTracks = readTracks(*pStream, aStart, nRead);
    return aTracks.bAnyTrack && !aTracks.bVideoTrack;
}

Size MediaWindow::shrinkToFit(const Size& rSize, const Size& rBounds)
{
    if (rBounds.IsEmpty()
        || (rSize.Width() <= rBounds.Width() && rSize.Height() <= rBounds.Height()))
        return rSize;
    const double fScale = std::min(rBounds.Width() / double(rSize.Width()),
                                   rBounds.Height() / double(rSize.Height()));
    return Size(std::max<tools::Long>(1, rSize.Width() * fScale),
                std::max<tools::Long>(1, rSize.Height() * fScale));
}
}

/* vim:set shiftwidth=4 softtabstop=4 expandtab: */
