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

#include <basegfx/color/bcolor.hxx>
#include <basegfx/range/b2drange.hxx>
#include <basegfx/vector/b2ivector.hxx>
#include <rtl/ustrbuf.hxx>
#include "svgpaint.hxx"
#include "SvgNumber.hxx"

#include <concepts>
#include <cstddef>
#include <memory>
#include <string_view>
#include <vector>

class SvStream;

namespace svgio::svgreader
    {
        // common non-token strings
        struct commonStrings
        {
            static constexpr OUString aStrUserSpaceOnUse = u"userSpaceOnUse"_ustr;
            static constexpr OUString aStrObjectBoundingBox = u"objectBoundingBox"_ustr;
            static constexpr OUString aStrNonzero = u"nonzero"_ustr;
            static constexpr OUString aStrEvenOdd = u"evenodd"_ustr;
        };

        enum class SvgUnits
        {
            userSpaceOnUse,
            objectBoundingBox
        };

        enum class SvgAlign
        {
            none,
            xMinYMin,
            xMidYMin,
            xMaxYMin,
            xMinYMid,
            xMidYMid, // default
            xMaxYMid,
            xMinYMax,
            xMidYMax,
            xMaxYMax
        };

        class SvgAspectRatio
        {
        private:
            SvgAlign    maSvgAlign;

            bool        mbMeetOrSlice : 1; // true = meet (default), false = slice
            bool        mbSet : 1;

        public:
            SvgAspectRatio()
            :   maSvgAlign(SvgAlign::xMidYMid),
                mbMeetOrSlice(true),
                mbSet(false)
            {
            }

            SvgAspectRatio(SvgAlign aSvgAlign, bool bMeetOrSlice)
            :   maSvgAlign(aSvgAlign),
                mbMeetOrSlice(bMeetOrSlice),
                mbSet(true)
            {
            }

            /// data read access
            SvgAlign getSvgAlign() const { return maSvgAlign; }
            bool isMeetOrSlice() const { return mbMeetOrSlice; }
            bool isSet() const { return mbSet; }

            /// tooling
            static basegfx::B2DHomMatrix createLinearMapping(const basegfx::B2DRange& rTarget, const basegfx::B2DRange& rSource);
            basegfx::B2DHomMatrix createMapping(const basegfx::B2DRange& rTarget, const basegfx::B2DRange& rSource) const;
        };

        template <typename T>
        concept SkippableChar = std::same_as<T, char> || std::same_as<T, sal_Unicode>;

        /// Returns the number of leading characters of aCandidate that equal any of aChars
        template <SkippableChar... Chars>
            requires(sizeof...(Chars) > 0)
        [[nodiscard]] std::size_t skip_char(std::u16string_view aCandidate, Chars... aChars)
        {
            std::size_t nCount = 0;
            while (nCount < aCandidate.size() && ((aCandidate[nCount] == aChars) || ...))
                ++nCount;
            return nCount;
        }

        // These append the leading part of aCandidate to rTarget, and return its length
        [[nodiscard]] std::size_t copySign(std::u16string_view aCandidate, OUStringBuffer& rTarget);
        [[nodiscard]] std::size_t copyNumber(std::u16string_view aCandidate,
                                             OUStringBuffer& rTarget);
        [[nodiscard]] std::size_t copyHex(std::u16string_view aCandidate, OUStringBuffer& rTarget);
        [[nodiscard]] std::size_t copyString(std::u16string_view aCandidate,
                                             OUStringBuffer& rTarget);
        [[nodiscard]] std::size_t copyToLimiter(std::u16string_view aCandidate,
                                                sal_Unicode nLimiter, OUStringBuffer& rTarget);
        bool readNumber(std::u16string_view rCandidate, sal_Int32& nPos, double& fNum, const sal_Int32 nLen);
        SvgUnit readUnit(std::u16string_view rCandidate, sal_Int32& nPos, const sal_Int32 nLen);
        bool readNumberAndUnit(std::u16string_view rCandidate, sal_Int32& nPos, SvgNumber& aNum, const sal_Int32 nLen);
        bool readAngle(std::u16string_view rCandidate, sal_Int32& nPos, double& fAngle, const sal_Int32 nLen);
        bool match_colorKeyword(basegfx::BColor& rColor, const OUString& rName);
        bool read_color(const OUString& rCandidate, basegfx::BColor& rColor, SvgNumber& rOpacity);
        basegfx::B2DRange readViewBox(std::u16string_view rCandidate, InfoProvider const & rInfoProvider);
        std::vector<double> readFilterMatrix(std::u16string_view rCandidate, InfoProvider const & rInfoProvider);
        basegfx::B2DHomMatrix readTransform(std::u16string_view rCandidate, InfoProvider const & rInfoProvider);
        bool readSingleNumber(std::u16string_view rCandidate, SvgNumber& aNum);
        bool readLocalLink(std::u16string_view rCandidate, OUString& rURL);
        bool readLocalUrl(const OUString& rCandidate, OUString& rURL);
        bool readSvgPaint(const OUString& rCandidate, SvgPaint& rSvgPaint, OUString& rURL, SvgNumber& rOpacity);

        bool readSvgNumberVector(std::u16string_view rCandidate, SvgNumberVector& rSvgNumberVector);
        ::std::vector< double > solveSvgNumberVector(const SvgNumberVector& rInput, const InfoProvider& rInfoProvider);

        SvgAspectRatio readSvgAspectRatio(std::u16string_view rCandidate);

        typedef ::std::vector< OUString > SvgStringVector;
        bool readSvgStringVector(std::u16string_view rCandidate, SvgStringVector& rSvgStringVector, sal_Unicode nSeparator);

        void readImageLink(const OUString& rCandidate, OUString& rXLink, OUString& rUrl, OUString& rData);

        /** Resolve an image reference against the location the document was read from.

            Returns the absolute URL to read, or an empty string when the reference
            must not be resolved.
        */
        OUString resolveImageUrl(const OUString& rDocumentPath, const OUString& rUrl);

        /** The absolute URL of the picture outside the SVG that an image link shows, or an
            empty string when the link holds its picture as data or has nothing to resolve.
        */
        OUString resolveExternalImageUrl(const OUString& rDocumentPath, const OUString& rUrl,
                                         std::u16string_view rData);

        /** Open a picture outside the SVG, which may be on a web server.

            Never asks the user anything, for example a password. Returns null on failure.
        */
        std::unique_ptr<SvStream> openExternalImage(const OUString& rAbsoluteUrl);

        OUString consolidateContiguousSpace(const OUString& rCandidate);

        // #125325# removes block comment of the general form '/* ... */', returns
        // an adapted string or the original if no comments included
        OUString removeBlockComments(const OUString& rCandidate);

} // end of namespace svgio::svgreader

/* vim:set shiftwidth=4 softtabstop=4 expandtab: */
