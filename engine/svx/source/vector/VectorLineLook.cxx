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

#include "VectorLineLook.hxx"

#include <basegfx/matrix/b2dhommatrixtools.hxx>
#include <basegfx/polygon/b2dlinegeometry.hxx>
#include <basegfx/polygon/b2dpolypolygontools.hxx>
#include <drawinglayer/attribute/sdrlineattribute.hxx>
#include <drawinglayer/attribute/sdrlinestartendattribute.hxx>
#include <o3tl/unit_conversion.hxx>
#include <sdr/primitive2d/sdrattributecreator.hxx>
#include <svl/itemset.hxx>
#include <svx/svdobj.hxx>
#include <svx/svdpool.hxx>
#include <svx/xdef.hxx>
#include <tools/color.hxx>
#include <tools/json_writer.hxx>

namespace svx::vector
{
namespace
{
constexpr double constTwipsPerUnit = o3tl::convert(1.0, o3tl::Length::mm100, o3tl::Length::twip);

std::string_view nameOf(basegfx::B2DLineJoin eJoin)
{
    switch (eJoin)
    {
        case basegfx::B2DLineJoin::NONE:
            return "none";
        case basegfx::B2DLineJoin::Bevel:
            return "bevel";
        case basegfx::B2DLineJoin::Miter:
            return "miter";
        case basegfx::B2DLineJoin::Round:
            break;
    }
    return "round";
}

std::string_view nameOf(css::drawing::LineCap eCap)
{
    switch (eCap)
    {
        case css::drawing::LineCap_ROUND:
            return "round";
        case css::drawing::LineCap_SQUARE:
            return "square";
        default:
            break;
    }
    return "butt";
}

/// the parts of rLine that differ from those of pFrom, all of them where there is no pFrom
void putLine(tools::JsonWriter& rWriter, const drawinglayer::attribute::SdrLineAttribute& rLine,
             const drawinglayer::attribute::SdrLineAttribute* pFrom)
{
    if (!pFrom || rLine.getColor() != pFrom->getColor())
        rWriter.put("color",
                    rtl::Concat2View("#" + Color(rLine.getColor()).AsRGBHexString().toUtf8()));
    if (!pFrom || rLine.getWidth() != pFrom->getWidth())
        rWriter.put("width", rLine.getWidth() * constTwipsPerUnit);
    if (!pFrom || rLine.getTransparence() != pFrom->getTransparence())
        rWriter.put("transparence", rLine.getTransparence());
    if (!pFrom || rLine.getJoin() != pFrom->getJoin())
        rWriter.put("linejoin", nameOf(rLine.getJoin()));
    if (!pFrom || rLine.getCap() != pFrom->getCap())
        rWriter.put("linecap", nameOf(rLine.getCap()));
    if ((!pFrom && !rLine.getDotDashArray().empty())
        || (pFrom
            && (rLine.getDotDashArray() != pFrom->getDotDashArray()
                || rLine.getFullDotDashLen() != pFrom->getFullDotDashLen())))
    {
        // an empty array says the line is whole, where the defaults would dash it
        auto aStroke = rWriter.startNode("stroke");
        rWriter.put("fullDotDashLen", rLine.getFullDotDashLen() * constTwipsPerUnit);
        auto aDashes = rWriter.startArray("dotDashArray");
        for (const double fLength : rLine.getDotDashArray())
            rWriter.putSimpleValue(fLength * constTwipsPerUnit);
    }
}

/// a line start or end as the node aName: made ready at the origin, so that only placing it on
/// the line is left, all in twips
void putLineStartEnd(tools::JsonWriter& rWriter, std::string_view aName,
                     const basegfx::B2DPolyPolygon& rPolyPolygon, double fWidth, bool bCentered)
{
    double fConsumed(0.0);
    basegfx::B2DPolyPolygon aAtOrigin(basegfx::utils::createLineStartEndAtOrigin(
        rPolyPolygon, fWidth, bCentered ? 0.5 : 0.0, &fConsumed));
    if (!aAtOrigin.count())
        return;
    aAtOrigin.transform(basegfx::utils::createScaleB2DHomMatrix(constTwipsPerUnit, constTwipsPerUnit));

    auto aNode = rWriter.startNode(aName);
    rWriter.put("path", basegfx::utils::exportToSvgD(aAtOrigin, true, true, false));
    rWriter.put("width", fWidth * constTwipsPerUnit);
    rWriter.put("consumed", fConsumed * constTwipsPerUnit);
}
}

const drawinglayer::attribute::SdrLineAttribute& defaultLineLook()
{
    static const drawinglayer::attribute::SdrLineAttribute aDefault = [] {
        const SfxItemSetFixed<XATTR_LINE_FIRST, XATTR_LINE_LAST> aNothingSet(
            SdrObject::GetGlobalDrawObjectItemPool());
        return drawinglayer::primitive2d::createNewSdrLineAttribute(aNothingSet);
    }();
    return aDefault;
}

void writeLineLook(tools::JsonWriter& rWriter, std::string_view aName,
                   const drawinglayer::attribute::SdrLineAttribute& rLine,
                   const drawinglayer::attribute::SdrLineStartEndAttribute* pLineStartEnd)
{
    auto aLine = rWriter.startNode(aName);
    putLine(rWriter, rLine, &defaultLineLook());
    if (!pLineStartEnd || pLineStartEnd->isDefault())
        return;
    if (pLineStartEnd->isStartActive())
        putLineStartEnd(rWriter, "lineStart", pLineStartEnd->getStartPolyPolygon(),
                        pLineStartEnd->getStartWidth(), pLineStartEnd->isStartCentered());
    if (pLineStartEnd->isEndActive())
        putLineStartEnd(rWriter, "lineEnd", pLineStartEnd->getEndPolyPolygon(),
                        pLineStartEnd->getEndWidth(), pLineStartEnd->isEndCentered());
}

void writeLineLookDefaults(tools::JsonWriter& rWriter)
{
    auto aLine = rWriter.startNode("lineLookDefaults");
    putLine(rWriter, defaultLineLook(), nullptr);
}
}

/* vim:set shiftwidth=4 softtabstop=4 expandtab cinoptions=b1,g0,N-s cinkeys+=0=break: */
