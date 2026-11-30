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

#include <basegfx/point/b2dpoint.hxx>
#include <basegfx/polygon/b2dpolygon.hxx>
#include <basegfx/polygon/b2dpolypolygon.hxx>
#include <o3tl/unit_conversion.hxx>
#include <sfx2/sfxsids.hrc>
#include <svl/intitem.hxx>
#include <svl/itemset.hxx>
#include <svx/svdoedge.hxx>
#include <svx/svdomeas.hxx>
#include <svx/svdopath.hxx>
#include <tools/gen.hxx>

#include <cstdlib>
#include <optional>
#include <utility>

namespace svx
{
/// The number that the request gives at nWhich, or null without one. A command that gives
/// another kind of value there has no number, as commands use the same parameters for other
/// values.
inline const SfxInt32Item* requestedNumber(const SfxItemSet& rArgs, sal_uInt16 nWhich)
{
    return dynamic_cast<const SfxInt32Item*>(rArgs.GetItem(nWhich, false));
}

/// Whether a position or a length in twips that a request gives is within the size of any page.
inline bool fitsAnyPage(sal_Int32 nTwips)
{
    constexpr sal_Int32 nMostTwips = 10000000;
    return std::abs(nTwips) <= nMostTwips;
}

/// A length or a position in twips that a request gives, in 1/100 mm.
inline tools::Long requestedMm100(sal_Int32 nTwips)
{
    return static_cast<tools::Long>(o3tl::convert(nTwips, o3tl::Length::twip, o3tl::Length::mm100));
}

/** The rectangle that an object dragged out in the client is to be created in, in 1/100 mm. The
    request gives it in twips on the page as X, Y, Width and Height. The area of the page does not
    limit it: a shape may lie beside a slide, and a right-to-left sheet lies left of nought.
 */
inline std::optional<tools::Rectangle> getRequestedRectangle(const SfxItemSet* pArgs)
{
    if (!pArgs)
        return std::nullopt;

    const SfxInt32Item* pXItem = requestedNumber(*pArgs, FN_PARAM_2);
    const SfxInt32Item* pYItem = requestedNumber(*pArgs, FN_PARAM_3);
    const SfxInt32Item* pWidthItem = requestedNumber(*pArgs, FN_PARAM_4);
    const SfxInt32Item* pHeightItem = requestedNumber(*pArgs, FN_PARAM_5);
    if (!pXItem || !pYItem || !pWidthItem || !pHeightItem)
        return std::nullopt;

    const sal_Int32 nX(pXItem->GetValue());
    const sal_Int32 nY(pYItem->GetValue());
    const sal_Int32 nWidth(pWidthItem->GetValue());
    const sal_Int32 nHeight(pHeightItem->GetValue());
    if (nWidth <= 0 || nHeight <= 0 || !fitsAnyPage(nX) || !fitsAnyPage(nY) || !fitsAnyPage(nWidth)
        || !fitsAnyPage(nHeight))
        return std::nullopt;

    return tools::Rectangle(Point(requestedMm100(nX), requestedMm100(nY)),
                            Size(requestedMm100(nWidth), requestedMm100(nHeight)));
}

/** The two points that a line or a connector dragged out in the client is to be created between,
    in 1/100 mm. The request gives them in twips on the page as StartX, StartY, EndX and EndY.
    FN_PARAM_4 is left out, as the rectangle function reads it as IsSticky for every slot.
 */
inline std::optional<std::pair<Point, Point>> getRequestedLine(const SfxItemSet* pArgs)
{
    if (!pArgs)
        return std::nullopt;

    const SfxInt32Item* pStartXItem = requestedNumber(*pArgs, FN_PARAM_2);
    const SfxInt32Item* pStartYItem = requestedNumber(*pArgs, FN_PARAM_3);
    const SfxInt32Item* pEndXItem = requestedNumber(*pArgs, FN_PARAM_5);
    const SfxInt32Item* pEndYItem = requestedNumber(*pArgs, FN_PARAM_6);
    if (!pStartXItem || !pStartYItem || !pEndXItem || !pEndYItem)
        return std::nullopt;

    const sal_Int32 aCoordinates[] = { pStartXItem->GetValue(), pStartYItem->GetValue(),
                                       pEndXItem->GetValue(), pEndYItem->GetValue() };
    for (sal_Int32 nCoordinate : aCoordinates)
        if (!fitsAnyPage(nCoordinate))
            return std::nullopt;

    const Point aStart(requestedMm100(aCoordinates[0]), requestedMm100(aCoordinates[1]));
    const Point aEnd(requestedMm100(aCoordinates[2]), requestedMm100(aCoordinates[3]));
    if (aStart == aEnd)
        return std::nullopt;
    return std::make_pair(aStart, aEnd);
}

/** Puts a line, a measure line or a connector made in the default size between the two points
    of the request. The default line lies across the middle of its rectangle, and a requested one
    goes from its start to its end, so the arrow of the start stays at the start.
 */
inline void setRequestedLine(SdrObject& rObject, const std::pair<Point, Point>& rLine)
{
    const auto& [aStart, aEnd] = rLine;
    if (auto pPath = dynamic_cast<SdrPathObj*>(&rObject))
    {
        basegfx::B2DPolygon aLine;
        aLine.append(basegfx::B2DPoint(aStart.X(), aStart.Y()));
        aLine.append(basegfx::B2DPoint(aEnd.X(), aEnd.Y()));
        pPath->SetPathPoly(basegfx::B2DPolyPolygon(aLine));
    }
    else if (auto pMeasure = dynamic_cast<SdrMeasureObj*>(&rObject))
    {
        pMeasure->SetPoint(aStart, 0);
        pMeasure->SetPoint(aEnd, 1);
    }
    else if (auto pConnector = dynamic_cast<SdrEdgeObj*>(&rObject))
    {
        pConnector->SetTailPoint(true, aStart);
        pConnector->SetTailPoint(false, aEnd);
    }
}
}

/* vim:set shiftwidth=4 softtabstop=4 expandtab cinoptions=b1,g0,N-s cinkeys+=0=break: */
