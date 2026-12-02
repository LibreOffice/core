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

#include <vector>
#include <sal/types.h>
#include <tools/gen.hxx>
#include <vcl/kernarray.hxx>
#include <boost/container/vector.hpp>

class ParaPortion;

class EditLine
{
private:
    KernArray maPositions;
    boost::container::vector<bool> maKashidaPositions;
    sal_Int32 mnTextWidth = 0;
    sal_Int32 mnStartPosX = 0;
    // The x of the line's text in the text area before alignment: the paragraph's left indent,
    // plus the first-line indent or the bullet on a first line.
    sal_Int32 mnIndentX = 0;
    // The width left for the line's text: the text area minus the indents on both sides.
    sal_Int32 mnMaxWidth = 0;
    sal_Int32 mnNextLinePosXDiff = 0;
    sal_Int32 mnStart = 0; // could be replaced by nStartPortion
    sal_Int32 mnEnd = 0; // could be replaced by nEndPortion
    sal_Int32 mnStartPortion = 0;
    sal_Int32 mnEndPortion = 0;
    sal_uInt16 mnHeight = 0; //  Total height of the line
    sal_uInt16 mnTextHeight = 0; // Pure Text height
    sal_uInt16 mnMaxAscent = 0;
    sal_uInt16 mnShareDescent = 0; // Font share of the single spaced line below the baseline
    // The height, the text height and the ascent of an empty line once it holds text, when the
    // line spacing of a line of text gives it other ones. Zero when the line is not empty.
    sal_uInt16 mnHeightWithText = 0;
    sal_uInt16 mnTextHeightWithText = 0;
    sal_uInt16 mnMaxAscentWithText = 0;
    bool mbHangingPunctuation : 1 = false;
    bool mbInvalid : 1 = true; // for skillful formatting
    bool mbAscentCompressed : 1 = false;

public:
    EditLine() = default;
    EditLine(const EditLine& rEditLine)
        : mnStart(rEditLine.mnStart)
        , mnEnd(rEditLine.mnEnd)
        , mnStartPortion(rEditLine.mnStartPortion)
        , mnEndPortion(rEditLine.mnEndPortion)
        , mbHangingPunctuation(rEditLine.mbHangingPunctuation)
    {
    }

    bool IsIn(sal_Int32 nIndex) const { return nIndex >= mnStart && nIndex < mnEnd; }

    bool IsIn(sal_Int32 nIndex, bool bIncludeEnd) const
    {
        return nIndex >= mnStart && (bIncludeEnd ? nIndex <= mnEnd : nIndex < mnEnd);
    }

    void SetStart(sal_Int32 nStart) { mnStart = nStart; }
    sal_Int32 GetStart() const { return mnStart; }
    sal_Int32& GetStart() { return mnStart; }

    void SetEnd(sal_Int32 nEnd) { mnEnd = nEnd; }
    sal_Int32 GetEnd() const { return mnEnd; }
    sal_Int32& GetEnd() { return mnEnd; }

    void SetStartPortion(sal_Int32 nStartPortion) { mnStartPortion = nStartPortion; }
    sal_Int32 GetStartPortion() const { return mnStartPortion; }
    sal_Int32& GetStartPortion() { return mnStartPortion; }

    void SetEndPortion(sal_Int32 nEndPortion) { mnEndPortion = nEndPortion; }
    sal_Int32 GetEndPortion() const { return mnEndPortion; }
    sal_Int32& GetEndPortion() { return mnEndPortion; }

    void SetHeight(sal_uInt16 nHeight, sal_uInt16 nTextHeight = 0);
    sal_uInt16 GetHeight() const { return mnHeight; }
    sal_uInt16 GetTxtHeight() const { return mnTextHeight; }

    void SetTextWidth(sal_Int32 nTextWidth) { mnTextWidth = nTextWidth; }
    sal_Int32 GetTextWidth() const { return mnTextWidth; }

    void SetMaxAscent(sal_uInt16 nMaxAscent) { mnMaxAscent = nMaxAscent; }
    sal_uInt16 GetMaxAscent() const { return mnMaxAscent; }
    void SetShareDescent(sal_uInt16 nShareDescent) { mnShareDescent = nShareDescent; }
    sal_uInt16 GetShareDescent() const { return mnShareDescent; }
    void SetAscentCompressed(bool b) { mbAscentCompressed = b; }
    void SetLineWithText(sal_uInt16 nHeight, sal_uInt16 nTextHeight, sal_uInt16 nMaxAscent)
    {
        mnHeightWithText = nHeight;
        mnTextHeightWithText = nTextHeight;
        mnMaxAscentWithText = nMaxAscent;
    }
    sal_uInt16 GetHeightWithText() const { return mnHeightWithText; }
    sal_uInt16 GetTextHeightWithText() const { return mnTextHeightWithText; }
    sal_uInt16 GetMaxAscentWithText() const { return mnMaxAscentWithText; }
    bool IsAscentCompressed() const { return mbAscentCompressed; }

    void SetHangingPunctuation(bool bHangingPunctuation)
    {
        mbHangingPunctuation = bHangingPunctuation;
    }
    bool IsHangingPunctuation() const { return mbHangingPunctuation; }

    sal_Int32 GetLen() const { return mnEnd - mnStart; }

    sal_Int32 GetStartPosX() const { return mnStartPosX; }
    void SetStartPosX(sal_Int32 nStart);
    sal_Int32 GetIndentX() const { return mnIndentX; }
    void SetIndentX(sal_Int32 nIndentX) { mnIndentX = nIndentX; }
    sal_Int32 GetMaxWidth() const { return mnMaxWidth; }
    void SetMaxWidth(sal_Int32 nMaxWidth) { mnMaxWidth = nMaxWidth; }
    sal_Int32 GetNextLinePosXDiff() const { return mnNextLinePosXDiff; }
    void SetNextLinePosXDiff(sal_Int32 nDiff) { mnNextLinePosXDiff = nDiff; }
    Size CalcTextSize(ParaPortion& rParaPortion);

    bool IsInvalid() const { return mbInvalid; }
    bool IsValid() const { return !mbInvalid; }
    void SetInvalid() { mbInvalid = true; }
    void SetValid() { mbInvalid = false; }

    bool IsEmpty() const { return mnEnd <= mnStart; }

    KernArray& GetCharPosArray() { return maPositions; }
    const KernArray& GetCharPosArray() const { return maPositions; }

    boost::container::vector<bool>& GetKashidaArray() { return maKashidaPositions; }
    const boost::container::vector<bool>& GetKashidaArray() const { return maKashidaPositions; }

    EditLine* Clone() const;

    EditLine& operator=(const EditLine& rLine)
    {
        mnEnd = rLine.mnEnd;
        mnStart = rLine.mnStart;
        mnEndPortion = rLine.mnEndPortion;
        mnStartPortion = rLine.mnStartPortion;
        return *this;
    }

    bool operator==(const EditLine& rLine) const
    {
        return mnStart == rLine.mnStart && mnEnd == rLine.mnEnd
               && mnStartPortion == rLine.mnStartPortion && mnEndPortion == rLine.mnEndPortion;
    }
};

template <typename charT, typename traits>
inline std::basic_ostream<charT, traits>& operator<<(std::basic_ostream<charT, traits>& stream,
                                                     EditLine const& rLine)
{
    return stream << "EditLine(" << rLine.GetStart() << ", " << rLine.GetEnd() << ")";
}

/* vim:set shiftwidth=4 softtabstop=4 expandtab: */
