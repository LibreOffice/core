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

#include <sctiledrenderingtest.hxx>
#include <sctestviewcallback.hxx>
#include <sfx2/kit/ParsedCommand.hxx>
#include <sfx2/kit/helper.hxx>

#include <boost/property_tree/json_parser.hpp>

#include <com/sun/star/beans/PropertyValue.hpp>
#include <com/sun/star/beans/XPropertySet.hpp>
#include <com/sun/star/awt/Point.hpp>
#include <com/sun/star/awt/Size.hpp>
#include <com/sun/star/container/XIndexAccess.hpp>
#include <com/sun/star/drawing/XDrawPagesSupplier.hpp>
#include <com/sun/star/drawing/XShape.hpp>
#include <com/sun/star/drawing/XShapes.hpp>
#include <com/sun/star/lang/XMultiServiceFactory.hpp>
#include <com/sun/star/linguistic2/XHyphenator.hpp>

#include <comphelper/scopeguard.hxx>
#include <comphelper/string.hxx>
#include <rtl/ustrbuf.hxx>

#include <appoptio.hxx>
#include <attrib.hxx>
#include <cellmergeoption.hxx>
#include <chgtrack.hxx>
#include <columnspanset.hxx>
#include <docfunc.hxx>
#include <docsh.hxx>
#include <document.hxx>
#include <docuno.hxx>
#include <drwlayer.hxx>
#include <editutil.hxx>
#include <globstr.hrc>
#include <gridwin.hxx>
#include <markdata.hxx>
#include <scitems.hxx>
#include <scmod.hxx>
#include <scresid.hxx>
#include <Sparkline.hxx>
#include <SparklineGroup.hxx>
#include <tabvwsh.hxx>
#include <VectorContent.hxx>
#include <viewopti.hxx>

#include <editeng/borderline.hxx>
#include <editeng/boxitem.hxx>
#include <editeng/brushitem.hxx>
#include <editeng/colritem.hxx>
#include <editeng/editeng.hxx>
#include <editeng/editview.hxx>
#include <editeng/eeitem.hxx>
#include <editeng/fhgtitem.hxx>
#include <editeng/flditem.hxx>
#include <editeng/justifyitem.hxx>
#include <editeng/langitem.hxx>
#include <editeng/unolingu.hxx>
#include <editeng/wghtitem.hxx>
#include <editeng/unolingu.hxx>
#include <svl/intitem.hxx>
#include <svl/numformat.hxx>
#include <svx/rotmodit.hxx>
#include <svx/svdobj.hxx>
#include <svx/svdogrp.hxx>
#include <svx/svdorect.hxx>
#include <svx/svdpage.hxx>
#include <tools/json_writer.hxx>
#include <vcl/ITiledRenderable.hxx>
#include <vcl/scheduler.hxx>
#include <vcl/virdev.hxx>

#include <comphelper/propertysequence.hxx>
#include <comphelper/propertyvalue.hxx>
#include <i18nlangtag/lang.h>
#include <o3tl/unit_conversion.hxx>
#include <osl/process.h>

#include <algorithm>
#include <cmath>
#include <cstdlib>
#include <functional>
#include <optional>
#include <set>
#include <sstream>
#include <tuple>
#include <vector>

namespace CppUnit
{
/**
 * Compare and print a set of keys.
 */
template <> struct assertion_traits<std::set<std::string>>
{
    static bool equal(const std::set<std::string>& rLeft, const std::set<std::string>& rRight)
    {
        return rLeft == rRight;
    }

    static std::string toString(const std::set<std::string>& rKeys)
    {
        std::ostringstream aStream;
        for (const std::string& rKey : rKeys)
            aStream << rKey << ' ';
        return aStream.str();
    }
};

/**
 * Compare and print a list of rows.
 */
template <> struct assertion_traits<std::vector<SCROW>>
{
    static bool equal(const std::vector<SCROW>& rLeft, const std::vector<SCROW>& rRight)
    {
        return rLeft == rRight;
    }

    static std::string toString(const std::vector<SCROW>& rRows)
    {
        std::ostringstream aStream;
        for (SCROW nRow : rRows)
            aStream << nRow << ' ';
        return aStream.str();
    }
};
}

namespace
{
boost::property_tree::ptree parseJson(const OString& rJson)
{
    std::stringstream aStream(std::string(rJson.getStr(), rJson.getLength()));
    boost::property_tree::ptree aTree;
    boost::property_tree::read_json(aStream, aTree);
    return aTree;
}

/// The part id of the sheet at nTab, as the document names the sheet in the status.
OString partIdOf(ScModelObj* pModelObj, SCTAB nTab)
{
    return pModelObj->GetDocument()->GetTabGuid(nTab).getString();
}

/// The parameter of a request that names the sheet at nTab as its part.
std::string sheetPart(ScModelObj* pModelObj, SCTAB nTab)
{
    const OString aPartId = partIdOf(pModelObj, nTab);
    return "partid=" + std::string(aPartId);
}

/// Ask the document for vector primitives, as a client does.
boost::property_tree::ptree requestVectorPrimitives(ScModelObj* pModelObj, std::string_view aQuery)
{
    tools::JsonWriter aWriter;
    const OString aCommand = OString::Concat(".uno:VectorPrimitives?") + aQuery;
    static_cast<vcl::ITiledRenderable*>(pModelObj)->getCommandValues(
        aWriter, KitParsedCommand::parse(aCommand));
    return parseJson(aWriter.finishAndGetAsOString());
}

/// The rows of every block in a response.
std::vector<boost::property_tree::ptree> blockRows(const boost::property_tree::ptree& rResponse)
{
    std::vector<boost::property_tree::ptree> aRows;
    for (const auto& rObject : rResponse.get_child("objects"))
    {
        if (rObject.second.get<std::string>("kind") != "cells")
            continue;
        for (const auto& rRow : rObject.second.get_child("rows"))
            aRows.push_back(rRow.second);
    }
    return aRows;
}

/// The cell text primitives of the text layer of every row of every block in a response.
std::vector<boost::property_tree::ptree> cellTexts(const boost::property_tree::ptree& rResponse)
{
    std::vector<boost::property_tree::ptree> aTexts;
    for (const auto& rRow : blockRows(rResponse))
    {
        auto oText = rRow.get_child_optional("content.layers.text");
        if (!oText)
            continue;
        for (const auto& rPrimitive : *oText)
        {
            if (rPrimitive.second.get<std::string>("type") == "calcCellText")
                aTexts.push_back(rPrimitive.second);
        }
    }
    return aTexts;
}

std::optional<boost::property_tree::ptree> cellTextAt(const boost::property_tree::ptree& rResponse,
                                                      int nColumn, int nRow)
{
    for (const auto& rText : cellTexts(rResponse))
    {
        if (rText.get<int>("column") == nColumn && rText.get<int>("row") == nRow)
            return rText;
    }
    return std::nullopt;
}

/// The flags of a cell text primitive, by name.
std::set<std::string> cellTextFlags(const boost::property_tree::ptree& rText)
{
    std::set<std::string> aFlags;
    if (auto oFlags = rText.get_child_optional("flags"))
    {
        for (const auto& rFlag : *oFlags)
            aFlags.insert(rFlag.second.get_value<std::string>());
    }
    return aFlags;
}

/// Whether the marks layer of any row carries a mark of the given kind on the given cell.
bool hasCellMark(const boost::property_tree::ptree& rResponse, std::string_view aKind, int nColumn,
                 int nRow)
{
    for (const auto& rRow : blockRows(rResponse))
    {
        auto oMarks = rRow.get_child_optional("content.layers.marks");
        if (!oMarks)
            continue;
        for (const auto& rPrimitive : *oMarks)
        {
            if (rPrimitive.second.get<std::string>("type") == "calcCellMark"
                && rPrimitive.second.get<std::string>("kind") == aKind
                && rPrimitive.second.get<int>("column") == nColumn
                && rPrimitive.second.get<int>("row") == nRow)
                return true;
        }
    }
    return false;
}

/// The outline of the button that a cell mark draws: the path of its first filled shape.
std::string cellMarkOutline(const boost::property_tree::ptree& rResponse, std::string_view aKind,
                            int nColumn, int nRow)
{
    for (const auto& rRow : blockRows(rResponse))
    {
        auto oMarks = rRow.get_child_optional("content.layers.marks");
        if (!oMarks)
            continue;
        for (const auto& rMark : *oMarks)
        {
            if (rMark.second.get<std::string>("kind") != aKind
                || rMark.second.get<int>("column") != nColumn
                || rMark.second.get<int>("row") != nRow)
                continue;
            // The button is a group of shapes, and the outline is filled first.
            const auto& rGroup = rMark.second.get_child("children").front().second;
            return rGroup.get_child("children").front().second.get<std::string>("path");
        }
    }
    return std::string();
}

/// The border layer of the first block in a response that has borders, or an empty tree.
boost::property_tree::ptree blockBorders(const boost::property_tree::ptree& rResponse)
{
    for (const auto& rObject : rResponse.get_child("objects"))
    {
        if (rObject.second.get<std::string>("kind") != "cells")
            continue;
        if (auto oBorders = rObject.second.get_child_optional("borders.content.layers.borders"))
            return *oBorders;
    }
    return boost::property_tree::ptree();
}

/// The areas of the grid covers of every row, each as start column, start row, end column and
/// end row.
std::vector<std::vector<int>> gridCoverAreas(const boost::property_tree::ptree& rResponse)
{
    std::vector<std::vector<int>> aAreas;
    for (const auto& rRow : blockRows(rResponse))
    {
        auto oCovers = rRow.get_child_optional("content.layers.gridCover");
        if (!oCovers)
            continue;
        for (const auto& rCover : *oCovers)
        {
            for (const auto& rArea : rCover.second.get_child("areas"))
                aAreas.push_back({ rArea.second.get<int>("startColumn"),
                                   rArea.second.get<int>("startRow"),
                                   rArea.second.get<int>("endColumn"),
                                   rArea.second.get<int>("endRow") });
        }
    }
    return aAreas;
}

/// The whole-block parts of a response that belong to the block at nBlockRow and nBlockColumn.
std::vector<boost::property_tree::ptree> cellsBlocksAt(const boost::property_tree::ptree& rResponse,
                                                       int nBlockRow, int nBlockColumn)
{
    std::vector<boost::property_tree::ptree> aBlocks;
    for (const auto& rObject : rResponse.get_child("objects"))
    {
        if (rObject.second.get<std::string>("kind") == "cells"
            && rObject.second.get<int>("blockRow") == nBlockRow
            && rObject.second.get<int>("blockColumn") == nBlockColumn)
            aBlocks.push_back(rObject.second);
    }
    return aBlocks;
}

/// The far blocks that the whole-block part of a block names as drawing into it, each as
/// "row:column".
std::set<std::string> reachingBlocksOf(const boost::property_tree::ptree& rResponse, int nBlockRow,
                                       int nBlockColumn)
{
    std::set<std::string> aBlocks;
    for (const auto& rObject : cellsBlocksAt(rResponse, nBlockRow, nBlockColumn))
    {
        if (auto oBlocks = rObject.get_child_optional("borders.content.reachingBlocks"))
        {
            for (const auto& rBlock : *oBlocks)
                aBlocks.insert(rBlock.second.front().second.get_value<std::string>() + ":"
                               + rBlock.second.back().second.get_value<std::string>());
        }
    }
    return aBlocks;
}

int blockCount(const boost::property_tree::ptree& rResponse)
{
    int nCount = 0;
    for (const auto& rObject : rResponse.get_child("objects"))
    {
        if (rObject.second.get<std::string>("kind") == "cells")
            ++nCount;
    }
    return nCount;
}

sal_Int64 blockVersion(const boost::property_tree::ptree& rResponse)
{
    for (const auto& rObject : rResponse.get_child("objects"))
    {
        if (rObject.second.get<std::string>("kind") == "cells")
            return rObject.second.get<sal_Int64>("version");
    }
    return -1;
}

/// The entry of the drawing object with the given id in a response.
std::optional<boost::property_tree::ptree>
drawingEntry(const boost::property_tree::ptree& rResponse, sal_uInt64 nId)
{
    for (const auto& rBlock : rResponse.get_child("objects"))
    {
        if (rBlock.second.get<std::string>("kind") != "cells")
            continue;
        for (const auto& rObject : rBlock.second.get_child("objects"))
        {
            if (rObject.second.get<std::string>("kind") == "drawing"
                && rObject.second.get<sal_uInt64>("id") == nId)
                return rObject.second;
        }
    }
    return std::nullopt;
}

void setCellString(ScDocShell& rDocShell, SCCOL nColumn, SCROW nRow, const OUString& rText)
{
    rDocShell.GetDocFunc().SetStringCell(ScAddress(nColumn, nRow, 0), rText, true);
    Scheduler::ProcessEventsToIdle();
}

void setCellValue(ScDocShell& rDocShell, SCCOL nColumn, SCROW nRow, double fValue)
{
    rDocShell.GetDocFunc().SetValueCell(ScAddress(nColumn, nRow, 0), fValue, true);
    Scheduler::ProcessEventsToIdle();
}

/// Apply a pattern to one cell of the first sheet and repaint.
void applyToCell(ScDocShell& rDocShell, SCCOL nColumn, SCROW nRow, const ScPatternAttr& rPattern)
{
    rDocShell.GetDocument().ApplyPatternAreaTab(nColumn, nRow, nColumn, nRow, 0, rPattern);
    rDocShell.PostPaintGridAll();
    Scheduler::ProcessEventsToIdle();
}

void clearCell(ScDocShell& rDocShell, SCCOL nColumn, SCROW nRow)
{
    ScMarkData aMark(rDocShell.GetDocument().GetSheetLimits());
    aMark.SetMarkArea(ScRange(nColumn, nRow, 0));
    rDocShell.GetDocFunc().DeleteContents(aMark, InsertDeleteFlags::CONTENTS, true, true);
    Scheduler::ProcessEventsToIdle();
}

/// Paint one tile of 256 by 256 pixels at 100% zoom and return its pixels.
std::vector<unsigned char> paintTile(ScModelObj* pModelObj)
{
    constexpr int nCanvasSize = 256;
    std::vector<unsigned char> aBuffer(nCanvasSize * nCanvasSize * 4);
    ScopedVclPtrInstance<VirtualDevice> pDevice(DeviceFormat::WITHOUT_ALPHA);
    pDevice->SetOutputSizePixelScaleOffsetAndKitBuffer(Size(nCanvasSize, nCanvasSize), 1.0, Point(),
                                                       aBuffer.data());
    pModelObj->paintTile(*pDevice, nCanvasSize, nCanvasSize, /*nTilePosX=*/0, /*nTilePosY=*/0,
                         /*nTileWidth=*/3840, /*nTileHeight=*/3840);
    Scheduler::ProcessEventsToIdle();
    return aBuffer;
}

/// The number of pixels whose color differs by more than a small amount in any channel.
int differingPixels(const std::vector<unsigned char>& rFirst,
                    const std::vector<unsigned char>& rSecond)
{
    int nDiffering = 0;
    for (size_t i = 0; i + 3 < rFirst.size(); i += 4)
    {
        for (size_t nChannel = 0; nChannel < 3; ++nChannel)
        {
            if (std::abs(int(rFirst[i + nChannel]) - int(rSecond[i + nChannel])) > 16)
            {
                ++nDiffering;
                break;
            }
        }
    }
    return nDiffering;
}
}

namespace
{
/// The JSON of part of an answer, to compare it with the same part of another.
std::string asJson(const boost::property_tree::ptree& rTree)
{
    std::ostringstream aStream;
    boost::property_tree::write_json(aStream, rTree, false);
    return aStream.str();
}

void setColumnWidth(ScDocShell& rDocShell, SCCOL nColumn, sal_uInt16 nTwips)
{
    const std::vector<sc::ColRowSpan> aSpans{ sc::ColRowSpan(nColumn, nColumn) };
    rDocShell.GetDocFunc().SetWidthOrHeight(true, aSpans, 0, SC_SIZE_DIRECT, nTwips, false, true);
    Scheduler::ProcessEventsToIdle();
}

/// Every value named sName at any depth of the tree.
void collectNamed(const boost::property_tree::ptree& rTree, std::string_view sName,
                  std::vector<boost::property_tree::ptree>& rFound)
{
    for (const auto& [rKey, rChild] : rTree)
    {
        if (rKey == sName)
            rFound.push_back(rChild);
        collectNamed(rChild, sName, rFound);
    }
}

/// The values of a position written relative to the cells, [cell, offset].
std::pair<int, double> cellPosition(const boost::property_tree::ptree& rPosition)
{
    std::vector<double> aValues;
    for (const auto& rValue : rPosition)
        aValues.push_back(rValue.second.get_value<double>());
    CPPUNIT_ASSERT_EQUAL(size_t(2), aValues.size());
    return { int(aValues[0]), aValues[1] };
}
}

CPPUNIT_TEST_FIXTURE(ScTiledRenderingTest, testVectorCellPositionsKeepOtherColumns)
{
    // With positions relative to the cells, the content of a cell does not change when a column
    // before it gets wider.
    ScModelObj* pModelObj = createDoc("empty.ods");
    ScDocShell* pDocShell = dynamic_cast<ScDocShell*>(pModelObj->GetEmbeddedObject());
    CPPUNIT_ASSERT(pDocShell);
    setCellString(*pDocShell, 3, 1, u"Hello"_ustr);
    Scheduler::ProcessEventsToIdle();

    const auto oBefore = cellTextAt(
        requestVectorPrimitives(pModelObj, sheetPart(pModelObj, 0) + "&mode=-1&blocks=0:0"), 3, 1);
    CPPUNIT_ASSERT(oBefore);

    setColumnWidth(*pDocShell, 0, 3000);

    const auto oAfter = cellTextAt(
        requestVectorPrimitives(pModelObj, sheetPart(pModelObj, 0) + "&mode=-1&blocks=0:0"), 3, 1);
    CPPUNIT_ASSERT(oAfter);
    CPPUNIT_ASSERT_EQUAL(asJson(*oBefore), asJson(*oAfter));
}

CPPUNIT_TEST_FIXTURE(ScTiledRenderingTest, testVectorBlockHoldsCellText)
{
    // A block carries the text of each cell with the cell it belongs to and its alignment.
    ScModelObj* pModelObj = createDoc("empty.ods");
    ScDocShell* pDocShell = dynamic_cast<ScDocShell*>(pModelObj->GetEmbeddedObject());
    CPPUNIT_ASSERT(pDocShell);
    setCellString(*pDocShell, 0, 0, u"Hello"_ustr);
    pDocShell->GetDocFunc().SetValueCell(ScAddress(1, 1, 0), 123.0, true);
    Scheduler::ProcessEventsToIdle();

    const boost::property_tree::ptree aResponse
        = requestVectorPrimitives(pModelObj, sheetPart(pModelObj, 0) + "&mode=-1&blocks=0:0");

    CPPUNIT_ASSERT_EQUAL(std::string("vectorprimitives"), aResponse.get<std::string>("type"));
    CPPUNIT_ASSERT_EQUAL(std::string("spreadsheet"), aResponse.get<std::string>("docType"));
    CPPUNIT_ASSERT_EQUAL(1, blockCount(aResponse));

    // Text aligns to the left by default, which goes without a field.
    const auto oText = cellTextAt(aResponse, 0, 0);
    CPPUNIT_ASSERT(oText);
    CPPUNIT_ASSERT(!oText->get_optional<std::string>("horizontal"));

    // A number aligns to the right by default.
    const auto oNumber = cellTextAt(aResponse, 1, 1);
    CPPUNIT_ASSERT(oNumber);
    CPPUNIT_ASSERT_EQUAL(std::string("right"), oNumber->get<std::string>("horizontal"));
}

CPPUNIT_TEST_FIXTURE(ScTiledRenderingTest, testVectorParagraphBoundsAreCellPositions)
{
    // The paragraphs of a cell with rich text carry their bounds as positions in the cells, like
    // every other range of a block.
    ScModelObj* pModelObj = createDoc("empty.ods");
    ScDocument* pDoc = pModelObj->GetDocument();
    ScFieldEditEngine& rEngine = pDoc->GetEditEngine();
    rEngine.SetText(u"First\nSecond"_ustr);
    pDoc->SetEditText(ScAddress(1, 1, 0), rEngine.CreateTextObject());
    Scheduler::ProcessEventsToIdle();

    const boost::property_tree::ptree aResponse
        = requestVectorPrimitives(pModelObj, sheetPart(pModelObj, 0) + "&mode=-1&blocks=0:0");

    std::vector<boost::property_tree::ptree> aBounds;
    for (const auto& rRow : blockRows(aResponse))
        collectNamed(rRow, "bounds", aBounds);
    CPPUNIT_ASSERT(!aBounds.empty());
    for (const auto& rBounds : aBounds)
    {
        CPPUNIT_ASSERT_EQUAL(size_t(4), rBounds.size());
        for (const auto& rEdge : rBounds)
            cellPosition(rEdge.second);
    }
}

CPPUNIT_TEST_FIXTURE(ScTiledRenderingTest, testVectorCellTextNamesItsFontByStyle)
{
    // Cells in the same font share one text style, sent once. Each text carries its own origin.
    ScModelObj* pModelObj = createDoc("empty.ods");
    ScDocShell* pDocShell = dynamic_cast<ScDocShell*>(pModelObj->GetEmbeddedObject());
    CPPUNIT_ASSERT(pDocShell);
    setCellString(*pDocShell, 0, 0, u"One"_ustr);
    setCellString(*pDocShell, 0, 1, u"Two"_ustr);

    const boost::property_tree::ptree aResponse
        = requestVectorPrimitives(pModelObj, sheetPart(pModelObj, 0) + "&mode=-1&blocks=0:0");

    std::vector<std::string> aStyles;
    for (const auto& rText : cellTexts(aResponse))
    {
        const boost::property_tree::ptree& rPortion = rText.get_child("children").front().second;
        CPPUNIT_ASSERT_EQUAL(std::string("textSimplePortion"), rPortion.get<std::string>("type"));
        CPPUNIT_ASSERT_EQUAL(0, cellPosition(rPortion.get_child("x")).first);
        CPPUNIT_ASSERT(!rPortion.get_child_optional("familyname"));
        aStyles.push_back(rPortion.get<std::string>("style"));
    }
    CPPUNIT_ASSERT_EQUAL(size_t(2), aStyles.size());
    CPPUNIT_ASSERT_EQUAL(aStyles[0], aStyles[1]);

    const boost::property_tree::ptree& rStyles = aResponse.get_child("textStyles");
    CPPUNIT_ASSERT_EQUAL(size_t(1), rStyles.size());
    CPPUNIT_ASSERT(rStyles.get_child(aStyles[0]).get_optional<std::string>("familyname"));
}

CPPUNIT_TEST_FIXTURE(ScTiledRenderingTest, testVectorTextOverflowsIntoEmptyCells)
{
    // Long text in A1 overflows into the empty cells to its right and hides the grid lines there.
    ScModelObj* pModelObj = createDoc("empty.ods");
    ScDocShell* pDocShell = dynamic_cast<ScDocShell*>(pModelObj->GetEmbeddedObject());
    CPPUNIT_ASSERT(pDocShell);
    setCellString(*pDocShell, 0, 0,
                  u"A text that is much longer than the width of a single column"_ustr);

    const boost::property_tree::ptree aResponse
        = requestVectorPrimitives(pModelObj, sheetPart(pModelObj, 0) + "&mode=-1&blocks=0:0");
    CPPUNIT_ASSERT(cellTextAt(aResponse, 0, 0));

    bool bHasCover = false;
    for (const auto& rRow : blockRows(aResponse))
    {
        if (rRow.get_child_optional("content.layers.gridCover"))
            bHasCover = true;
    }
    CPPUNIT_ASSERT(bHasCover);
}

CPPUNIT_TEST_FIXTURE(ScTiledRenderingTest, testVectorHeldBlockIsNotSentAgain)
{
    // A block the client holds in its current version is not sent again.
    ScModelObj* pModelObj = createDoc("empty.ods");
    ScDocShell* pDocShell = dynamic_cast<ScDocShell*>(pModelObj->GetEmbeddedObject());
    CPPUNIT_ASSERT(pDocShell);
    setCellString(*pDocShell, 0, 0, u"Hello"_ustr);

    const boost::property_tree::ptree aFirst
        = requestVectorPrimitives(pModelObj, sheetPart(pModelObj, 0) + "&mode=-1&blocks=0:0");
    const sal_Int64 nVersion = blockVersion(aFirst);
    CPPUNIT_ASSERT(nVersion > 0);
    const std::string aEpoch = aFirst.get<std::string>("epoch");

    const boost::property_tree::ptree aSecond
        = requestVectorPrimitives(pModelObj, sheetPart(pModelObj, 0) + "&mode=-1&epoch=" + aEpoch
                                                 + "&blocks=0:0:" + std::to_string(nVersion));
    CPPUNIT_ASSERT_EQUAL(0, blockCount(aSecond));
}

CPPUNIT_TEST_FIXTURE(ScTiledRenderingTest, testVectorDeltaCarriesChangedBlock)
{
    // A changed cell pushes a newer version of its block. A push with no change writes nothing.
    ScModelObj* pModelObj = createDoc("empty.ods");
    ScDocShell* pDocShell = dynamic_cast<ScDocShell*>(pModelObj->GetEmbeddedObject());
    CPPUNIT_ASSERT(pDocShell);
    setCellString(*pDocShell, 0, 0, u"Hello"_ustr);

    const boost::property_tree::ptree aFirst
        = requestVectorPrimitives(pModelObj, sheetPart(pModelObj, 0) + "&mode=-1&blocks=0:0");
    const sal_Int64 nVersion = blockVersion(aFirst);

    setCellString(*pDocShell, 0, 0, u"World"_ustr);

    tools::JsonWriter aPushWriter;
    pModelObj->pushVectorPrimitivesDelta(aPushWriter, partIdOf(pModelObj, 0),
                                         sc::VectorContent::constCellPositionsMode);
    const boost::property_tree::ptree aDelta = parseJson(aPushWriter.finishAndGetAsOString());
    CPPUNIT_ASSERT_EQUAL(std::string("vectorprimitivesdelta"), aDelta.get<std::string>("type"));
    CPPUNIT_ASSERT_EQUAL(1, blockCount(aDelta));
    CPPUNIT_ASSERT(blockVersion(aDelta) > nVersion);

    tools::JsonWriter aSecondPushWriter;
    pModelObj->pushVectorPrimitivesDelta(aSecondPushWriter, partIdOf(pModelObj, 0),
                                         sc::VectorContent::constCellPositionsMode);
    CPPUNIT_ASSERT_EQUAL(tools::JsonWriter::EMPTY_DOCUMENT,
                         aSecondPushWriter.finishAndGetAsOString());
}

CPPUNIT_TEST_FIXTURE(ScTiledRenderingTest, testVectorDeltaCarriesOnlyTheChangedRow)
{
    // A changed cell pushes only its own row of the block.
    ScModelObj* pModelObj = createDoc("empty.ods");
    ScDocShell* pDocShell = dynamic_cast<ScDocShell*>(pModelObj->GetEmbeddedObject());
    CPPUNIT_ASSERT(pDocShell);
    setCellString(*pDocShell, 0, 0, u"First"_ustr);
    setCellString(*pDocShell, 0, 1, u"Second"_ustr);
    setCellString(*pDocShell, 0, 2, u"Third"_ustr);

    const boost::property_tree::ptree aFirst
        = requestVectorPrimitives(pModelObj, sheetPart(pModelObj, 0) + "&mode=-1&blocks=0:0");
    CPPUNIT_ASSERT_EQUAL(size_t(3), blockRows(aFirst).size());

    setCellString(*pDocShell, 0, 1, u"Changed"_ustr);

    tools::JsonWriter aPushWriter;
    pModelObj->pushVectorPrimitivesDelta(aPushWriter, partIdOf(pModelObj, 0),
                                         sc::VectorContent::constCellPositionsMode);
    const boost::property_tree::ptree aDelta = parseJson(aPushWriter.finishAndGetAsOString());
    const std::vector<boost::property_tree::ptree> aRows = blockRows(aDelta);
    CPPUNIT_ASSERT_EQUAL(size_t(1), aRows.size());
    CPPUNIT_ASSERT_EQUAL(1, aRows[0].get<int>("row"));
    CPPUNIT_ASSERT(cellTextAt(aDelta, 0, 1));
}

CPPUNIT_TEST_FIXTURE(ScTiledRenderingTest, testVectorEmptiedRowIsSentEmpty)
{
    // Clearing the last cell of a row pushes that row without content.
    ScModelObj* pModelObj = createDoc("empty.ods");
    ScDocShell* pDocShell = dynamic_cast<ScDocShell*>(pModelObj->GetEmbeddedObject());
    CPPUNIT_ASSERT(pDocShell);
    setCellString(*pDocShell, 0, 0, u"Hello"_ustr);

    requestVectorPrimitives(pModelObj, sheetPart(pModelObj, 0) + "&mode=-1&blocks=0:0");

    clearCell(*pDocShell, 0, 0);

    tools::JsonWriter aPushWriter;
    pModelObj->pushVectorPrimitivesDelta(aPushWriter, partIdOf(pModelObj, 0),
                                         sc::VectorContent::constCellPositionsMode);
    const boost::property_tree::ptree aDelta = parseJson(aPushWriter.finishAndGetAsOString());
    const std::vector<boost::property_tree::ptree> aRows = blockRows(aDelta);
    CPPUNIT_ASSERT_EQUAL(size_t(1), aRows.size());
    CPPUNIT_ASSERT_EQUAL(0, aRows[0].get<int>("row"));
    CPPUNIT_ASSERT(!aRows[0].get_child_optional("content.layers"));
}

CPPUNIT_TEST_FIXTURE(ScTiledRenderingTest, testVectorSheetKeepsItsPartWhenASheetIsInsertedBeforeIt)
{
    // A sheet keeps its part id, its epoch and its versions when another sheet takes its index.
    ScModelObj* pModelObj = createDoc("empty.ods");
    ScDocShell* pDocShell = dynamic_cast<ScDocShell*>(pModelObj->GetEmbeddedObject());
    CPPUNIT_ASSERT(pDocShell);
    setCellString(*pDocShell, 0, 0, u"Hello"_ustr);

    const OString aPartId = partIdOf(pModelObj, 0);
    const std::string aPart = sheetPart(pModelObj, 0);
    const boost::property_tree::ptree aFirst
        = requestVectorPrimitives(pModelObj, aPart + "&mode=-1&blocks=0:0");
    const sal_Int64 nVersion = blockVersion(aFirst);
    CPPUNIT_ASSERT(nVersion > 0);
    const std::string aEpoch = aFirst.get<std::string>("epoch");

    pDocShell->GetDocFunc().InsertTable(0, u"Inserted"_ustr, false, false);
    Scheduler::ProcessEventsToIdle();
    CPPUNIT_ASSERT_EQUAL(aPartId, partIdOf(pModelObj, 1));
    CPPUNIT_ASSERT(aPartId != partIdOf(pModelObj, 0));

    // The block the client holds is still current under the id and the epoch it was asked with.
    const boost::property_tree::ptree aHeld = requestVectorPrimitives(
        pModelObj, aPart + "&mode=-1&epoch=" + aEpoch + "&blocks=0:0:" + std::to_string(nVersion));
    CPPUNIT_ASSERT_EQUAL(aEpoch, aHeld.get<std::string>("epoch"));
    CPPUNIT_ASSERT_EQUAL(0, blockCount(aHeld));

    // An edit of the sheet at its new index is pushed under the same id, as a newer version of
    // the same block.
    pDocShell->GetDocFunc().SetStringCell(ScAddress(0, 0, 1), u"World"_ustr, true);
    Scheduler::ProcessEventsToIdle();

    tools::JsonWriter aPushWriter;
    pModelObj->pushVectorPrimitivesDelta(aPushWriter, aPartId,
                                         sc::VectorContent::constCellPositionsMode);
    const boost::property_tree::ptree aDelta = parseJson(aPushWriter.finishAndGetAsOString());
    CPPUNIT_ASSERT_EQUAL(std::string("vectorprimitivesdelta"), aDelta.get<std::string>("type"));
    CPPUNIT_ASSERT_EQUAL(std::string(aPartId),
                         aDelta.get<std::string>("partId"));
    CPPUNIT_ASSERT_EQUAL(aEpoch, aDelta.get<std::string>("epoch"));
    CPPUNIT_ASSERT_EQUAL(1, blockCount(aDelta));
    CPPUNIT_ASSERT(blockVersion(aDelta) > nVersion);
}

CPPUNIT_TEST_FIXTURE(ScTiledRenderingTest, testVectorDeletedSheetIsAGonePart)
{
    // A deleted sheet is a part that is gone: a request for its id gets the header alone, and
    // the sheet after it keeps its id.
    ScModelObj* pModelObj = createDoc("empty.ods");
    ScDocShell* pDocShell = dynamic_cast<ScDocShell*>(pModelObj->GetEmbeddedObject());
    CPPUNIT_ASSERT(pDocShell);
    pDocShell->GetDocFunc().InsertTable(1, u"Second"_ustr, false, true);
    Scheduler::ProcessEventsToIdle();

    const std::string aFirstPart = sheetPart(pModelObj, 0);
    const OString aSecondId = partIdOf(pModelObj, 1);
    CPPUNIT_ASSERT(requestVectorPrimitives(pModelObj, aFirstPart + "&mode=-1&blocks=0:0")
                       .get_child_optional("version"));

    pDocShell->GetDocFunc().DeleteTable(0, false);
    Scheduler::ProcessEventsToIdle();
    CPPUNIT_ASSERT_EQUAL(aSecondId, partIdOf(pModelObj, 0));

    const boost::property_tree::ptree aGone
        = requestVectorPrimitives(pModelObj, aFirstPart + "&mode=-1&blocks=0:0");
    CPPUNIT_ASSERT(!aGone.get_child_optional("version"));
    CPPUNIT_ASSERT(!aGone.get_child_optional("objects"));
}

CPPUNIT_TEST_FIXTURE(ScTiledRenderingTest, testPrimitiveTileStepsMatchTiles)
{
    // Fills and borders drawn from primitives match the painted tile, except at the edge pixels.
    ScModelObj* pModelObj = createDoc("empty.ods");
    ScDocShell* pDocShell = dynamic_cast<ScDocShell*>(pModelObj->GetEmbeddedObject());
    CPPUNIT_ASSERT(pDocShell);
    ScDocument& rDocument = pDocShell->GetDocument();

    ScPatternAttr aPattern(rDocument.getCellAttributeHelper());
    aPattern.ItemSetPut(SvxBrushItem(COL_LIGHTRED, ATTR_BACKGROUND));
    SvxBoxItem aBox(ATTR_BORDER);
    const editeng::SvxBorderLine aLine(&COL_BLUE, 30);
    aBox.SetLine(&aLine, SvxBoxItemLine::TOP);
    aBox.SetLine(&aLine, SvxBoxItemLine::BOTTOM);
    aBox.SetLine(&aLine, SvxBoxItemLine::LEFT);
    aBox.SetLine(&aLine, SvxBoxItemLine::RIGHT);
    aPattern.ItemSetPut(aBox);
    rDocument.ApplyPatternAreaTab(1, 1, 2, 3, 0, aPattern);
    pDocShell->PostPaintGridAll();
    Scheduler::ProcessEventsToIdle();

    const std::vector<unsigned char> aTiles = paintTile(pModelObj);

    osl_setEnvironment(u"SC_PRIMITIVE_TILES"_ustr.pData, u"background,borders"_ustr.pData);
    const std::vector<unsigned char> aPrimitives = paintTile(pModelObj);
    osl_clearEnvironment(u"SC_PRIMITIVE_TILES"_ustr.pData);

    // Of the thousands of pixels in the area, only the few hundred at its edges may differ.
    CPPUNIT_ASSERT_LESS(1500, differingPixels(aTiles, aPrimitives));
}

CPPUNIT_TEST_FIXTURE(ScTiledRenderingTest, testVectorWrappedCurrencyShowsHash)
{
    // A number never wraps, whatever its number format, as in the window and in Excel: a currency
    // that does not fit shows "###". It wrapped like text.
    ScModelObj* pModelObj = createDoc("empty.ods");
    ScDocShell* pDocShell = dynamic_cast<ScDocShell*>(pModelObj->GetEmbeddedObject());
    CPPUNIT_ASSERT(pDocShell);
    ScDocument& rDocument = pDocShell->GetDocument();
    rDocument.SetColWidth(0, 0, 800);
    setCellValue(*pDocShell, 0, 0, 123456789.0);

    const sal_uInt32 nCurrency
        = rDocument.GetFormatTable()->GetStandardFormat(SvNumFormatType::CURRENCY);
    ScPatternAttr aPattern(rDocument.getCellAttributeHelper());
    aPattern.ItemSetPut(ScLineBreakCell(true));
    aPattern.ItemSetPut(SfxUInt32Item(ATTR_VALUE_FORMAT, nCurrency));
    applyToCell(*pDocShell, 0, 0, aPattern);

    const boost::property_tree::ptree aResponse
        = requestVectorPrimitives(pModelObj, sheetPart(pModelObj, 0) + "&mode=-1&blocks=0:0");
    const auto oText = cellTextAt(aResponse, 0, 0);
    CPPUNIT_ASSERT(oText);
    const std::set<std::string> aFlags = cellTextFlags(*oText);
    CPPUNIT_ASSERT(!aFlags.count("wrap"));
    CPPUNIT_ASSERT(aFlags.count("hashFill"));
}

CPPUNIT_TEST_FIXTURE(ScTiledRenderingTest, testVectorWrappedCurrencyWithNoBreakSpaceShowsHash)
{
    // A currency whose thousands separator is a no-break space is laid out by the EditEngine, and
    // it does not wrap there either: it shows "###" when it does not fit. It wrapped there.
    ScModelObj* pModelObj = createDoc("empty.ods");
    ScDocShell* pDocShell = dynamic_cast<ScDocShell*>(pModelObj->GetEmbeddedObject());
    CPPUNIT_ASSERT(pDocShell);
    ScDocument& rDocument = pDocShell->GetDocument();
    rDocument.SetColWidth(0, 0, 800);
    setCellValue(*pDocShell, 0, 0, 123456789.0);

    // The no-break spaces are written into the format, so the case does not depend on locale data.
    OUString aCode(u"0\"\u00A0\"000\"\u00A0\"000 [$EUR]"_ustr);
    sal_Int32 nCheckPos = 0;
    SvNumFormatType nType = SvNumFormatType::ALL;
    sal_uInt32 nFormat = 0;
    rDocument.GetFormatTable()->PutEntry(aCode, nCheckPos, nType, nFormat, LANGUAGE_ENGLISH_US);
    CPPUNIT_ASSERT_EQUAL(sal_Int32(0), nCheckPos);
    CPPUNIT_ASSERT(nType & SvNumFormatType::CURRENCY);
    ScPatternAttr aPattern(rDocument.getCellAttributeHelper());
    aPattern.ItemSetPut(ScLineBreakCell(true));
    aPattern.ItemSetPut(SfxUInt32Item(ATTR_VALUE_FORMAT, nFormat));
    applyToCell(*pDocShell, 0, 0, aPattern);
    CPPUNIT_ASSERT(rDocument.GetString(0, 0, 0).indexOf(u'\u00A0') >= 0);

    const boost::property_tree::ptree aResponse
        = requestVectorPrimitives(pModelObj, sheetPart(pModelObj, 0) + "&mode=-1&blocks=0:0");
    const auto oText = cellTextAt(aResponse, 0, 0);
    CPPUNIT_ASSERT(oText);
    const std::set<std::string> aFlags = cellTextFlags(*oText);
    CPPUNIT_ASSERT(!aFlags.count("wrap"));
    CPPUNIT_ASSERT(aFlags.count("hashFill"));
}

CPPUNIT_TEST_FIXTURE(ScTiledRenderingTest, testVectorJustifiedNumberShowsHash)
{
    // Justified text breaks into lines, but a number in a plain number format does not, as in the
    // window: it shows "###" when it does not fit.
    ScModelObj* pModelObj = createDoc("empty.ods");
    ScDocShell* pDocShell = dynamic_cast<ScDocShell*>(pModelObj->GetEmbeddedObject());
    CPPUNIT_ASSERT(pDocShell);
    ScDocument& rDocument = pDocShell->GetDocument();
    rDocument.SetColWidth(0, 0, 400);
    setCellValue(*pDocShell, 0, 0, 123456789.0);

    ScPatternAttr aPattern(rDocument.getCellAttributeHelper());
    aPattern.ItemSetPut(SvxHorJustifyItem(SvxCellHorJustify::Block, ATTR_HOR_JUSTIFY));
    applyToCell(*pDocShell, 0, 0, aPattern);

    const boost::property_tree::ptree aResponse
        = requestVectorPrimitives(pModelObj, sheetPart(pModelObj, 0) + "&mode=-1&blocks=0:0");
    const auto oText = cellTextAt(aResponse, 0, 0);
    CPPUNIT_ASSERT(oText);
    const std::set<std::string> aFlags = cellTextFlags(*oText);
    CPPUNIT_ASSERT(!aFlags.count("wrap"));
    CPPUNIT_ASSERT(aFlags.count("hashFill"));
}

CPPUNIT_TEST_FIXTURE(ScTiledRenderingTest, testVectorWrappedNumberShowsHashAndArrow)
{
    // A number in the general format ignores the wrap and shows "###" and an arrow when too wide.
    // The column is narrower than "1E+08", the shortest form of the number.
    ScModelObj* pModelObj = createDoc("empty.ods");
    ScDocShell* pDocShell = dynamic_cast<ScDocShell*>(pModelObj->GetEmbeddedObject());
    CPPUNIT_ASSERT(pDocShell);
    ScDocument& rDocument = pDocShell->GetDocument();
    rDocument.SetColWidth(0, 0, 400);
    setCellValue(*pDocShell, 0, 0, 123456789.0);

    ScPatternAttr aPattern(rDocument.getCellAttributeHelper());
    aPattern.ItemSetPut(ScLineBreakCell(true));
    applyToCell(*pDocShell, 0, 0, aPattern);

    const boost::property_tree::ptree aResponse
        = requestVectorPrimitives(pModelObj, sheetPart(pModelObj, 0) + "&mode=-1&blocks=0:0");
    const auto oText = cellTextAt(aResponse, 0, 0);
    CPPUNIT_ASSERT(oText);
    const std::set<std::string> aFlags = cellTextFlags(*oText);
    CPPUNIT_ASSERT(!aFlags.count("wrap"));
    CPPUNIT_ASSERT(aFlags.count("hashFill"));
    // A number aligns to the right, so it is cut off at the left.
    CPPUNIT_ASSERT(hasCellMark(aResponse, "clipLeft", 0, 0));
    CPPUNIT_ASSERT(!hasCellMark(aResponse, "clipRight", 0, 0));
}

CPPUNIT_TEST_FIXTURE(ScTiledRenderingTest, testVectorNarrowAutoFilterButtonIsHalfTheCell)
{
    // An autofilter button is at most half as wide as its cell, as in the window, where only that
    // part opens the menu. It filled a narrow cell, so a click on its left half did nothing.
    ScModelObj* pModelObj = createDoc("empty.ods");
    ScDocShell* pDocShell = dynamic_cast<ScDocShell*>(pModelObj->GetEmbeddedObject());
    CPPUNIT_ASSERT(pDocShell);
    ScDocument& rDocument = pDocShell->GetDocument();
    setColumnWidth(*pDocShell, 0, 200);
    setColumnWidth(*pDocShell, 1, 2000);
    rDocument.ApplyFlagsTab(0, 0, 1, 0, 0, ScMF::Auto);
    pDocShell->PostPaintGridAll();
    Scheduler::ProcessEventsToIdle();

    const boost::property_tree::ptree aResponse
        = requestVectorPrimitives(pModelObj, sheetPart(pModelObj, 0) + "&mode=-1&blocks=0:0");
    // Where the button starts in its column: the first point of its outline is "column:offset".
    auto aButtonStartOf = [&aResponse](int nColumn) {
        const std::string aOutline = cellMarkOutline(aResponse, "autoFilter", nColumn, 0);
        CPPUNIT_ASSERT(!aOutline.empty());
        const std::string aStart = aOutline.substr(1, aOutline.find(',') - 1);
        CPPUNIT_ASSERT_EQUAL(std::to_string(nColumn) + ":", aStart.substr(0, aStart.find(':') + 1));
        return std::stod(aStart.substr(aStart.find(':') + 1));
    };

    // The narrow column is 200 twips wide, so its button starts in the middle.
    CPPUNIT_ASSERT_DOUBLES_EQUAL(100.0, aButtonStartOf(0), 1.0);
    // The wide column keeps a button of 17 pixels of 15 twips, at its right edge.
    CPPUNIT_ASSERT_DOUBLES_EQUAL(2000.0 - 17 * 15, aButtonStartOf(1), 1.0);
}

CPPUNIT_TEST_FIXTURE(ScTiledRenderingTest, testVectorAutoFilterButtonInMergedHeader)
{
    // A header cell merged over two rows above a filtered range: the header row of the filter is
    // the second row, so its button is on a covered cell of the merged area. ScGridWindow draws
    // the button there, in the row of the filter.
    ScModelObj* pModelObj = createDoc("empty.ods");
    ScDocShell* pDocShell = dynamic_cast<ScDocShell*>(pModelObj->GetEmbeddedObject());
    CPPUNIT_ASSERT(pDocShell);
    setCellString(*pDocShell, 0, 0, u"Name"_ustr);
    ScCellMergeOption aMerge(0, 0, 0, 1);
    aMerge.maTabs.insert(0);
    pDocShell->GetDocFunc().MergeCells(aMerge, false, true, true);
    pDocShell->GetDocument().ApplyFlagsTab(0, 1, 1, 1, 0, ScMF::Auto);
    // D1:D2 is merged over the header row of another filter, which is its first row.
    ScCellMergeOption aFirstRowMerge(3, 0, 3, 1);
    aFirstRowMerge.maTabs.insert(0);
    pDocShell->GetDocFunc().MergeCells(aFirstRowMerge, false, true, true);
    pDocShell->GetDocument().ApplyFlagsTab(3, 0, 3, 0, 0, ScMF::Auto);
    pDocShell->PostPaintGridAll();
    Scheduler::ProcessEventsToIdle();

    const boost::property_tree::ptree aResponse
        = requestVectorPrimitives(pModelObj, sheetPart(pModelObj, 0) + "&mode=-1&blocks=0:0");
    CPPUNIT_ASSERT(hasCellMark(aResponse, "autoFilter", 1, 1));
    CPPUNIT_ASSERT(hasCellMark(aResponse, "autoFilter", 0, 1));
    // The button of D1 ends at the bottom of the first row, not at the bottom of the merged area.
    // The outline points are "column:offset,row:offset", so that bottom is ",1:0".
    const std::string aFirstRowButton = cellMarkOutline(aResponse, "autoFilter", 3, 0);
    CPPUNIT_ASSERT(aFirstRowButton.find(",1:0") != std::string::npos);
    CPPUNIT_ASSERT_EQUAL(std::string::npos, aFirstRowButton.find(",2:0"));
}

CPPUNIT_TEST_FIXTURE(ScTiledRenderingTest, testVectorShrunkTextGetsNoClipArrow)
{
    // Shrink-to-fit text shrinks to the width of its cell, so it is drawn whole with no arrow.
    ScModelObj* pModelObj = createDoc("empty.ods");
    ScDocShell* pDocShell = dynamic_cast<ScDocShell*>(pModelObj->GetEmbeddedObject());
    CPPUNIT_ASSERT(pDocShell);
    ScDocument& rDocument = pDocShell->GetDocument();
    rDocument.SetColWidth(0, 0, 600);
    setCellString(*pDocShell, 0, 0,
                  u"A text that is far too long to shrink into one narrow column"_ustr);

    ScPatternAttr aPattern(rDocument.getCellAttributeHelper());
    aPattern.ItemSetPut(ScShrinkToFitCell(true));
    applyToCell(*pDocShell, 0, 0, aPattern);

    const boost::property_tree::ptree aResponse
        = requestVectorPrimitives(pModelObj, sheetPart(pModelObj, 0) + "&mode=-1&blocks=0:0");
    const auto oText = cellTextAt(aResponse, 0, 0);
    CPPUNIT_ASSERT(oText);
    CPPUNIT_ASSERT(cellTextFlags(*oText).count("shrink"));
    CPPUNIT_ASSERT(!oText->get_child_optional("clip"));
    CPPUNIT_ASSERT(!hasCellMark(aResponse, "clipRight", 0, 0));
    CPPUNIT_ASSERT(!hasCellMark(aResponse, "clipLeft", 0, 0));
}

CPPUNIT_TEST_FIXTURE(ScTiledRenderingTest, testVectorOverflowingTextStaysInTheBlockOfItsCell)
{
    // A block holds the text of its own cells. Text that overflows into the next block stays in the
    // block of its cell and is cut at the cell edge only when the next cell is filled.
    ScModelObj* pModelObj = createDoc("empty.ods");
    ScDocShell* pDocShell = dynamic_cast<ScDocShell*>(pModelObj->GetEmbeddedObject());
    CPPUNIT_ASSERT(pDocShell);
    // Column P is the last column of the first block, column Q the first of the second.
    const SCCOL nLast = sc::vector::constBlockColumns - 1;
    setCellString(*pDocShell, nLast, 0,
                  u"A text that is much longer than the width of a single column"_ustr);
    setCellString(*pDocShell, nLast + 1, 0, u"Next"_ustr);

    const auto oBlocked = cellTextAt(
        requestVectorPrimitives(pModelObj, sheetPart(pModelObj, 0) + "&mode=-1&blocks=0:0"), nLast,
        0);
    CPPUNIT_ASSERT(oBlocked);
    CPPUNIT_ASSERT(oBlocked->get_child_optional("clip"));
    const boost::property_tree::ptree aNextBlock
        = requestVectorPrimitives(pModelObj, sheetPart(pModelObj, 0) + "&mode=-1&blocks=0:1");
    CPPUNIT_ASSERT(cellTextAt(aNextBlock, nLast + 1, 0));
    CPPUNIT_ASSERT(!cellTextAt(aNextBlock, nLast, 0));

    clearCell(*pDocShell, nLast + 1, 0);

    const auto oOverflowing = cellTextAt(
        requestVectorPrimitives(pModelObj, sheetPart(pModelObj, 0) + "&mode=-1&blocks=0:0"), nLast,
        0);
    CPPUNIT_ASSERT(oOverflowing);
    CPPUNIT_ASSERT(!oOverflowing->get_child_optional("clip"));
    CPPUNIT_ASSERT(!cellTextAt(
        requestVectorPrimitives(pModelObj, sheetPart(pModelObj, 0) + "&mode=-1&blocks=0:1"), nLast,
        0));
}

CPPUNIT_TEST_FIXTURE(ScTiledRenderingTest, testVectorShapeEntryCarriesItsGeometry)
{
    // A shape carries the mapping of its unit square in twips from the top-left corner of the cell
    // under its own top-left corner, and travels in the block of that cell. A group member names
    // its group as its parent.
    ScModelObj* pModelObj = createDoc("empty.ods");
    ScDocShell* pDocShell = dynamic_cast<ScDocShell*>(pModelObj->GetEmbeddedObject());
    CPPUNIT_ASSERT(pDocShell);
    ScDocument& rDocument = pDocShell->GetDocument();
    rDocument.InitDrawLayer(pDocShell);
    ScDrawLayer* pDrawLayer = rDocument.GetDrawLayer();
    CPPUNIT_ASSERT(pDrawLayer);
    SdrPage* pPage = pDrawLayer->GetPage(0);
    CPPUNIT_ASSERT(pPage);

    rtl::Reference<SdrRectObj> pShape
        = new SdrRectObj(*pDrawLayer, tools::Rectangle(Point(1000, 1000), Size(2000, 1000)));
    pPage->InsertObject(pShape.get());

    rtl::Reference<SdrObjGroup> pGroup = new SdrObjGroup(*pDrawLayer);
    rtl::Reference<SdrRectObj> pMember
        = new SdrRectObj(*pDrawLayer, tools::Rectangle(Point(5000, 5000), Size(1000, 1000)));
    pGroup->GetSubList()->InsertObject(pMember.get());
    pPage->InsertObject(pGroup.get());
    Scheduler::ProcessEventsToIdle();

    const boost::property_tree::ptree aResponse
        = requestVectorPrimitives(pModelObj, sheetPart(pModelObj, 0) + "&mode=-1&blocks=0:0");

    const auto oShape = drawingEntry(aResponse, pShape->GetUniqueID());
    CPPUNIT_ASSERT(oShape);
    CPPUNIT_ASSERT_EQUAL(sal_Int64(0), oShape->get<sal_Int64>("content.parent"));
    std::vector<double> aTransform;
    for (const auto& rValue : oShape->get_child("content.transform"))
        aTransform.push_back(rValue.second.get_value<double>());
    CPPUNIT_ASSERT_EQUAL(size_t(6), aTransform.size());
    // The rectangle is 2000 by 1000 at 1000, 1000, all in 1/100 mm. The anchor cell holds the
    // top-left corner, and the translation is measured from the start of that cell.
    const double fCorner = o3tl::convert(1000.0, o3tl::Length::mm100, o3tl::Length::twip);
    const SCCOL nAnchorColumn = oShape->get<SCCOL>("content.anchorColumn");
    const SCROW nAnchorRow = oShape->get<SCROW>("content.anchorRow");
    const SCTAB nTab = 0;
    const tools::Long nCellLeft
        = nAnchorColumn > 0 ? rDocument.GetColWidth(SCCOL(0), SCCOL(nAnchorColumn - 1), nTab) : 0;
    const tools::Long nCellTop
        = nAnchorRow > 0 ? rDocument.GetRowHeight(SCROW(0), SCROW(nAnchorRow - 1), nTab) : 0;
    CPPUNIT_ASSERT(nCellLeft <= fCorner);
    CPPUNIT_ASSERT(fCorner < nCellLeft + rDocument.GetColWidth(nAnchorColumn, nTab));
    CPPUNIT_ASSERT(nCellTop <= fCorner);
    CPPUNIT_ASSERT(fCorner < nCellTop + rDocument.GetRowHeight(nAnchorRow, nTab));
    CPPUNIT_ASSERT_DOUBLES_EQUAL(o3tl::convert(2000.0, o3tl::Length::mm100, o3tl::Length::twip),
                                 aTransform[0], 1.0);
    CPPUNIT_ASSERT_DOUBLES_EQUAL(fCorner, aTransform[3], 1.0);
    CPPUNIT_ASSERT_DOUBLES_EQUAL(fCorner - nCellLeft, aTransform[4], 1.0);
    CPPUNIT_ASSERT_DOUBLES_EQUAL(fCorner - nCellTop, aTransform[5], 1.0);

    const auto oMember = drawingEntry(aResponse, pMember->GetUniqueID());
    CPPUNIT_ASSERT(oMember);
    CPPUNIT_ASSERT_EQUAL(sal_Int64(pGroup->GetUniqueID()),
                         oMember->get<sal_Int64>("content.parent"));
    CPPUNIT_ASSERT(drawingEntry(aResponse, pGroup->GetUniqueID()));
}

namespace
{
/// A rectangle in twips on the sheet.
struct TwipsBox
{
    double mfLeft;
    double mfTop;
    double mfWidth;
    double mfHeight;
};

/// Where a drawing entry places its object on the sheet, from its anchor cell and the mapping of
/// its unit square.
TwipsBox placedBox(const boost::property_tree::ptree& rEntry, const ScDocument& rDocument)
{
    const SCCOL nColumn = rEntry.get<SCCOL>("content.anchorColumn");
    const SCROW nRow = rEntry.get<SCROW>("content.anchorRow");
    std::vector<double> aTransform;
    for (const auto& rValue : rEntry.get_child("content.transform"))
        aTransform.push_back(rValue.second.get_value<double>());
    CPPUNIT_ASSERT_EQUAL(size_t(6), aTransform.size());
    const SCTAB nTab = 0;
    const double fLeft
        = nColumn > 0 ? rDocument.GetColWidth(SCCOL(0), SCCOL(nColumn - 1), nTab) : 0;
    const double fTop = nRow > 0 ? rDocument.GetRowHeight(SCROW(0), SCROW(nRow - 1), nTab) : 0;
    return { fLeft + aTransform[4], fTop + aTransform[5], aTransform[0], aTransform[3] };
}

/// Checks that the drawing entry places its object where the engine has it.
void assertPlacedAsInTheEngine(const boost::property_tree::ptree& rEntry,
                               const ScDocument& rDocument, const SdrObject& rObject)
{
    const TwipsBox aPlaced = placedBox(rEntry, rDocument);
    const tools::Rectangle aEngine
        = o3tl::convert(rObject.GetSnapRect(), o3tl::Length::mm100, o3tl::Length::twip);
    CPPUNIT_ASSERT_DOUBLES_EQUAL(double(aEngine.Left()), aPlaced.mfLeft, 2.0);
    CPPUNIT_ASSERT_DOUBLES_EQUAL(double(aEngine.Top()), aPlaced.mfTop, 2.0);
    CPPUNIT_ASSERT_DOUBLES_EQUAL(double(aEngine.GetWidth()), aPlaced.mfWidth, 2.0);
    CPPUNIT_ASSERT_DOUBLES_EQUAL(double(aEngine.GetHeight()), aPlaced.mfHeight, 2.0);
}
}

CPPUNIT_TEST_FIXTURE(ScTiledRenderingTest, testVectorObjectsFollowRowSizes)
{
    // A row that grows through the view, as when its header is dragged, makes the engine move and
    // resize the objects anchored to cells without telling. An object anchored to the page stays
    // where it is, so it lies over another cell then. The update that a client gets after the
    // change must still place every object where the engine has it.
    ScModelObj* pModelObj = createDoc("empty.ods");
    ScDocShell* pDocShell = dynamic_cast<ScDocShell*>(pModelObj->GetEmbeddedObject());
    CPPUNIT_ASSERT(pDocShell);
    ScDocument& rDocument = pDocShell->GetDocument();
    rDocument.InitDrawLayer(pDocShell);
    ScDrawLayer* pDrawLayer = rDocument.GetDrawLayer();
    CPPUNIT_ASSERT(pDrawLayer);
    SdrPage* pPage = pDrawLayer->GetPage(0);
    CPPUNIT_ASSERT(pPage);
    const SCTAB nTab = 0;

    // Rows of 300 twips, so the cell under each object is known. The objects start at about 9800
    // in 1/100 mm, which is 5556 twips, in row 19. The one resized with its cells reaches row 25.
    rDocument.SetRowHeightRange(0, 199, nTab, 300);
    rtl::Reference<SdrRectObj> pOnPage
        = new SdrRectObj(*pDrawLayer, tools::Rectangle(Point(1000, 9800), Size(2000, 1000)));
    pPage->InsertObject(pOnPage.get());
    rtl::Reference<SdrRectObj> pOnCell
        = new SdrRectObj(*pDrawLayer, tools::Rectangle(Point(4000, 9801), Size(2000, 1000)));
    pPage->InsertObject(pOnCell.get());
    ScDrawLayer::SetCellAnchoredFromPosition(*pOnCell, rDocument, nTab,
                                             /*bResizeWithCell*/ false);
    rtl::Reference<SdrRectObj> pResized
        = new SdrRectObj(*pDrawLayer, tools::Rectangle(Point(7000, 9800), Size(2000, 3000)));
    pPage->InsertObject(pResized.get());
    ScDrawLayer::SetCellAnchoredFromPosition(*pResized, rDocument, nTab,
                                             /*bResizeWithCell*/ true);
    Scheduler::ProcessEventsToIdle();

    const std::string aQuery = sheetPart(pModelObj, 0) + "&mode=-1&blocks=0:0";
    const boost::property_tree::ptree aFirst = requestVectorPrimitives(pModelObj, aQuery);
    const auto oFirstOnPage = drawingEntry(aFirst, pOnPage->GetUniqueID());
    CPPUNIT_ASSERT(oFirstOnPage);
    CPPUNIT_ASSERT_EQUAL(SCROW(18), oFirstOnPage->get<SCROW>("content.anchorRow"));

    auto setRowHeight = [this](sal_Int32 nRow, sal_uInt16 nHeightMm100) {
        cpo::uno::Sequence<css::beans::PropertyValue> aArgs(comphelper::InitPropertySequence({
            { "RowHeight", cpo::uno::Any(nHeightMm100) },
            { "Row", cpo::uno::Any(nRow) },
        }));
        dispatchCommand(mxComponent, u".uno:RowHeight"_ustr, aArgs);
    };
    // Row 2, above every object, and row 22, inside the one resized with its cells, grow.
    const tools::Long nResizedHeight = pResized->GetSnapRect().GetHeight();
    setRowHeight(2, 3020);
    setRowHeight(22, 2000);
    Scheduler::ProcessEventsToIdle();
    CPPUNIT_ASSERT_EQUAL(o3tl::toTwips(3020, o3tl::Length::mm100),
                         tools::Long(rDocument.GetRowHeight(SCROW(1), nTab)));
    CPPUNIT_ASSERT_EQUAL(tools::Long(9800), pOnPage->GetSnapRect().Top());
    CPPUNIT_ASSERT(pResized->GetSnapRect().GetHeight() > nResizedHeight);

    // The client asks for what changed since the first answer, and keeps the entries of the
    // objects that the update does not bring.
    const boost::property_tree::ptree aUpdate = requestVectorPrimitives(
        pModelObj, aQuery + "&since=" + aFirst.get<std::string>("version")
                       + "&epoch=" + aFirst.get<std::string>("epoch"));
    auto latestEntry = [&](const SdrObject& rObject) {
        std::optional<boost::property_tree::ptree> oEntry;
        if (aUpdate.get_child_optional("objects"))
            oEntry = drawingEntry(aUpdate, rObject.GetUniqueID());
        if (!oEntry)
            oEntry = drawingEntry(aFirst, rObject.GetUniqueID());
        CPPUNIT_ASSERT(oEntry);
        return *oEntry;
    };

    // The object anchored to the page now lies over row 14.
    const boost::property_tree::ptree aOnPage = latestEntry(*pOnPage);
    CPPUNIT_ASSERT_EQUAL(SCROW(13), aOnPage.get<SCROW>("content.anchorRow"));
    assertPlacedAsInTheEngine(aOnPage, rDocument, *pOnPage);
    // The object anchored to a cell only moved with its cell, so it keeps its version. Its start
    // and the height of row 2 are chosen so that twips would round its place in the cell
    // differently after the change.
    const auto oFirstOnCell = drawingEntry(aFirst, pOnCell->GetUniqueID());
    CPPUNIT_ASSERT(oFirstOnCell);
    const boost::property_tree::ptree aOnCell = latestEntry(*pOnCell);
    CPPUNIT_ASSERT_EQUAL(oFirstOnCell->get<sal_Int64>("version"),
                         aOnCell.get<sal_Int64>("version"));
    assertPlacedAsInTheEngine(aOnCell, rDocument, *pOnCell);
    assertPlacedAsInTheEngine(latestEntry(*pResized), rDocument, *pResized);
}

CPPUNIT_TEST_FIXTURE(ScTiledRenderingTest, testVectorKeptObjectCoversRowsAfterRowsHide)
{
    // Hiding rows inside an object anchored to the page leaves it in its place and in its cell, so
    // it is not written again. It reaches over more rows then, and the update must say so, or a
    // client that scrolls to those rows does not ask for the block of the object.
    ScModelObj* pModelObj = createDoc("empty.ods");
    ScDocShell* pDocShell = dynamic_cast<ScDocShell*>(pModelObj->GetEmbeddedObject());
    CPPUNIT_ASSERT(pDocShell);
    ScDocument& rDocument = pDocShell->GetDocument();
    rDocument.InitDrawLayer(pDocShell);
    ScDrawLayer* pDrawLayer = rDocument.GetDrawLayer();
    CPPUNIT_ASSERT(pDrawLayer);
    SdrPage* pPage = pDrawLayer->GetPage(0);
    CPPUNIT_ASSERT(pPage);
    const SCTAB nTab = 0;

    // Rows of 300 twips. The object reaches from 5556 to 6123 twips, over rows 19 to 21.
    rDocument.SetRowHeightRange(0, 199, nTab, 300);
    rtl::Reference<SdrRectObj> pOnPage
        = new SdrRectObj(*pDrawLayer, tools::Rectangle(Point(1000, 9800), Size(2000, 1000)));
    pPage->InsertObject(pOnPage.get());
    Scheduler::ProcessEventsToIdle();

    // The last row that the objects of the first block paint over.
    auto lastCoveredRow = [](const boost::property_tree::ptree& rResponse) {
        std::optional<SCROW> oRow;
        for (const auto& rBlock : rResponse.get_child("objectBlocks"))
        {
            if (rBlock.second.get<sal_Int32>("blockRow") == 0
                && rBlock.second.get<sal_Int32>("blockColumn") == 0)
                oRow = rBlock.second.get<SCROW>("endRow");
        }
        CPPUNIT_ASSERT(oRow);
        return *oRow;
    };

    const std::string aQuery = sheetPart(pModelObj, 0) + "&mode=-1&blocks=0:0";
    const boost::property_tree::ptree aFirst = requestVectorPrimitives(pModelObj, aQuery);
    CPPUNIT_ASSERT_EQUAL(SCROW(20), lastCoveredRow(aFirst));
    const auto oFirst = drawingEntry(aFirst, pOnPage->GetUniqueID());
    CPPUNIT_ASSERT(oFirst);

    // Rows 20 to 41 are hidden through the view.
    dispatchCommand(mxComponent, u".uno:GoToCell"_ustr,
                    { comphelper::makePropertyValue(u"ToPoint"_ustr, u"$A$20:$A$41"_ustr) });
    dispatchCommand(mxComponent, u".uno:HideRow"_ustr, {});
    Scheduler::ProcessEventsToIdle();
    CPPUNIT_ASSERT(rDocument.RowHidden(SCROW(19), nTab));
    CPPUNIT_ASSERT(rDocument.RowHidden(SCROW(40), nTab));

    const boost::property_tree::ptree aUpdate = requestVectorPrimitives(
        pModelObj, aQuery + "&since=" + aFirst.get<std::string>("version")
                       + "&epoch=" + aFirst.get<std::string>("epoch"));
    // The object keeps its version, as it was not written again.
    if (aUpdate.get_child_optional("objects"))
    {
        if (const auto oEntry = drawingEntry(aUpdate, pOnPage->GetUniqueID()))
            CPPUNIT_ASSERT_EQUAL(oFirst->get<sal_Int64>("version"),
                                 oEntry->get<sal_Int64>("version"));
    }
    // Row 42 follows row 19 now, and the end of the object lies in row 43.
    CPPUNIT_ASSERT(aUpdate.get_child_optional("objectBlocks"));
    CPPUNIT_ASSERT_EQUAL(SCROW(42), lastCoveredRow(aUpdate));
}

namespace
{
/// The entries of the tracked changes added or changed in the block of a response.
std::vector<boost::property_tree::ptree> changeEntries(const boost::property_tree::ptree& rResponse,
                                                       int nBlockRow, int nBlockColumn)
{
    std::vector<boost::property_tree::ptree> aEntries;
    for (const auto& rBlock : cellsBlocksAt(rResponse, nBlockRow, nBlockColumn))
    {
        if (const auto oChanged = rBlock.get_child_optional("trackedChanges.changed"))
        {
            for (const auto& rChange : *oChanged)
                aEntries.push_back(rChange.second);
        }
    }
    return aEntries;
}

/// The numbers of the tracked changes that left the block, in a push.
std::vector<sal_Int64> removedChangeIds(const boost::property_tree::ptree& rPush, int nBlockRow,
                                        int nBlockColumn)
{
    std::vector<sal_Int64> aIds;
    for (const auto& rBlock : cellsBlocksAt(rPush, nBlockRow, nBlockColumn))
    {
        if (const auto oRemoved = rBlock.get_child_optional("trackedChanges.removed"))
        {
            for (const auto& rId : *oRemoved)
                aIds.push_back(rId.second.get_value<sal_Int64>());
        }
    }
    return aIds;
}

boost::property_tree::ptree pushCellPositions(ScModelObj* pModelObj)
{
    tools::JsonWriter aWriter;
    pModelObj->pushVectorPrimitivesDelta(aWriter, partIdOf(pModelObj, 0),
                                         sc::VectorContent::constCellPositionsMode);
    const OString aJson = aWriter.finishAndGetAsOString();
    if (aJson == tools::JsonWriter::EMPTY_DOCUMENT)
        return {};
    return parseJson(aJson);
}

/// Start recording changes, or with bRecord false stop and drop the recorded changes.
void recordChanges(const cpo::uno::Reference<css::lang::XComponent>& xComponent,
                   bool bRecord = true)
{
    unotest::MacrosTest::dispatchCommand(
        xComponent, u".uno:TraceChangeMode"_ustr,
        { comphelper::makePropertyValue(u"TraceChangeMode"_ustr, bRecord) });
}

/// What a view was told about the tracked changes of the document.
struct ChangeStatesTold
{
    /// The state of .uno:TrackedChangeAuthors, or nothing when the view was not told it.
    std::optional<boost::property_tree::ptree> moAuthors;
    /// The state of .uno:TrackedChangeColors, or nothing when the view was not told it.
    std::optional<boost::property_tree::ptree> moColors;
};

/// Request content, and return what rView was told about the tracked changes since the last call.
ChangeStatesTold changeStatesTold(ScTestViewCallback& rView, ScModelObj* pModelObj)
{
    requestVectorPrimitives(pModelObj, sheetPart(pModelObj, 0) + "&mode=-1&blocks=0:0");
    Scheduler::ProcessEventsToIdle();
    ChangeStatesTold aTold;
    const auto aAuthors = rView.m_aStateChanges.find(".uno:TrackedChangeAuthors");
    if (aAuthors != rView.m_aStateChanges.end())
        aTold.moAuthors = aAuthors->second.get_child("state");
    const auto aColors = rView.m_aStateChanges.find(".uno:TrackedChangeColors");
    if (aColors != rView.m_aStateChanges.end())
        aTold.moColors = aColors->second.get_child("state");
    rView.m_aStateChanges.clear();
    return aTold;
}

/// The names of the authors that the state names.
std::set<std::string> authorsOf(const std::optional<boost::property_tree::ptree>& rAuthors)
{
    std::set<std::string> aNames;
    if (rAuthors)
    {
        for (const auto& rAuthor : rAuthors->get_child("authors"))
            aNames.insert(rAuthor.second.get<std::string>("name"));
    }
    return aNames;
}
}

CPPUNIT_TEST_FIXTURE(ScTiledRenderingTest, testVectorTrackedChangeTravelsWithItsBlock)
{
    // A tracked change of a cell is sent with the block of the cell, with the cell it changed, and
    // the sheet names the cells that the changes of the block reach. Once the change is accepted
    // it is no longer shown, and a push takes it out of the block.
    ScModelObj* pModelObj = createDoc("empty.ods");
    ScDocShell* pDocShell = dynamic_cast<ScDocShell*>(pModelObj->GetEmbeddedObject());
    CPPUNIT_ASSERT(pDocShell);
    recordChanges(mxComponent);
    setCellString(*pDocShell, 1, 2, u"Changed"_ustr);
    const ScChangeTrack* pTrack = pDocShell->GetDocument().GetChangeTrack();
    CPPUNIT_ASSERT(pTrack);
    CPPUNIT_ASSERT(pTrack->GetFirst());
    const sal_Int64 nId = pTrack->GetFirst()->GetActionNumber();

    const boost::property_tree::ptree aFirst
        = requestVectorPrimitives(pModelObj, sheetPart(pModelObj, 0) + "&mode=-1&blocks=0:0");
    const std::vector<boost::property_tree::ptree> aChanges = changeEntries(aFirst, 0, 0);
    CPPUNIT_ASSERT_EQUAL(size_t(1), aChanges.size());
    CPPUNIT_ASSERT_EQUAL(nId, aChanges[0].get<sal_Int64>("id"));
    const boost::property_tree::ptree& rContent = aChanges[0].get_child("content");
    CPPUNIT_ASSERT_EQUAL(std::string("content"), rContent.get<std::string>("type"));
    CPPUNIT_ASSERT_EQUAL(1, rContent.get<int>("range.startColumn"));
    CPPUNIT_ASSERT_EQUAL(2, rContent.get<int>("range.startRow"));
    CPPUNIT_ASSERT_EQUAL(1, rContent.get<int>("range.endColumn"));
    CPPUNIT_ASSERT_EQUAL(2, rContent.get<int>("range.endRow"));
    CPPUNIT_ASSERT(!rContent.get_child_optional("from"));

    const boost::property_tree::ptree& rReach = aFirst.get_child("trackedChanges.blocks");
    CPPUNIT_ASSERT_EQUAL(size_t(1), rReach.size());
    CPPUNIT_ASSERT_EQUAL(2, rReach.front().second.get<int>("endRow"));

    dispatchCommand(mxComponent, u".uno:AcceptAllTrackedChanges"_ustr, {});
    Scheduler::ProcessEventsToIdle();

    const boost::property_tree::ptree aPush = pushCellPositions(pModelObj);
    const std::vector<sal_Int64> aRemoved = removedChangeIds(aPush, 0, 0);
    CPPUNIT_ASSERT_EQUAL(size_t(1), aRemoved.size());
    CPPUNIT_ASSERT_EQUAL(nId, aRemoved[0]);
    CPPUNIT_ASSERT(aPush.get_child("trackedChanges.blocks").empty());
}

CPPUNIT_TEST_FIXTURE(ScTiledRenderingTest, testVectorTrackedChangeColorsAreGivenByAuthorAndType)
{
    // A change names its type and its author, and the view is told their colors separately.
    ScModelObj* pModelObj = createDoc("empty.ods");
    ScDocShell* pDocShell = dynamic_cast<ScDocShell*>(pModelObj->GetEmbeddedObject());
    CPPUNIT_ASSERT(pDocShell);
    ScTestViewCallback aView;
    recordChanges(mxComponent);
    setCellString(*pDocShell, 1, 2, u"Changed"_ustr);
    const ScChangeTrack* pTrack = pDocShell->GetDocument().GetChangeTrack();
    CPPUNIT_ASSERT(pTrack);
    CPPUNIT_ASSERT(pTrack->GetFirst());
    const std::string aAuthor(pTrack->GetFirst()->GetUser().toUtf8());

    const boost::property_tree::ptree aAnswer
        = requestVectorPrimitives(pModelObj, sheetPart(pModelObj, 0) + "&mode=-1&blocks=0:0");
    const std::vector<boost::property_tree::ptree> aChanges = changeEntries(aAnswer, 0, 0);
    CPPUNIT_ASSERT_EQUAL(size_t(1), aChanges.size());
    CPPUNIT_ASSERT_EQUAL(aAuthor, aChanges[0].get<std::string>("content.author"));

    // No type has a color of its own unless the options set one.
    const ChangeStatesTold aTold = changeStatesTold(aView, pModelObj);
    CPPUNIT_ASSERT(aTold.moColors);
    CPPUNIT_ASSERT(aTold.moColors->get_child("types").empty());
    CPPUNIT_ASSERT(authorsOf(aTold.moAuthors).contains(aAuthor));
    // An unknown author has the color of the first author.
    CPPUNIT_ASSERT_EQUAL(std::string("#916e00"), aTold.moColors->get<std::string>("unknownAuthor"));
    CPPUNIT_ASSERT_EQUAL(
        sal_uInt32(0x916e00),
        aTold.moAuthors->get_child("authors").front().second.get<sal_uInt32>("color"));

    ScModule* pModule = ScModule::get();
    const ScAppOptions aSavedOptions = pModule->GetAppOptions();
    comphelper::ScopeGuard aRestoreOptions([pModule, &aSavedOptions]()
                                           { pModule->SetAppOptions(aSavedOptions); });
    ScAppOptions aOptions = aSavedOptions;
    aOptions.SetTrackDeleteColor(COL_BLUE);
    pModule->SetAppOptions(aOptions);

    // The colors changed, so the view is told them again, but not the authors.
    const ChangeStatesTold aNewTold = changeStatesTold(aView, pModelObj);
    CPPUNIT_ASSERT(aNewTold.moColors);
    CPPUNIT_ASSERT(!aNewTold.moAuthors);
    std::set<std::string> aColoredTypes;
    for (const auto& rType : aNewTold.moColors->get_child("types"))
    {
        CPPUNIT_ASSERT_EQUAL(std::string("#000080"), rType.second.get<std::string>("color"));
        aColoredTypes.insert(rType.second.get<std::string>("type"));
    }
    CPPUNIT_ASSERT_EQUAL((std::set<std::string>{ "deleteColumns", "deleteRows", "deleteSheet" }),
                         aColoredTypes);
}

CPPUNIT_TEST_FIXTURE(ScTiledRenderingTest, testVectorTrackedChangeColorsAreToldWhenTheyChange)
{
    // The view is told the authors with the first change, and again after a change by a new author.
    ScModelObj* pModelObj = createDoc("empty.ods");
    ScDocShell* pDocShell = dynamic_cast<ScDocShell*>(pModelObj->GetEmbeddedObject());
    CPPUNIT_ASSERT(pDocShell);
    ScTestViewCallback aView;
    recordChanges(mxComponent);
    ScChangeTrack* pTrack = pDocShell->GetDocument().GetChangeTrack();
    CPPUNIT_ASSERT(pTrack);

    setCellString(*pDocShell, 1, 2, u"Changed"_ustr);
    const std::string aAuthor(pTrack->GetFirst()->GetUser().toUtf8());
    CPPUNIT_ASSERT_EQUAL(std::set<std::string>{ aAuthor },
                         authorsOf(changeStatesTold(aView, pModelObj).moAuthors));

    // Another change by the same author leaves the authors and the colors as they are.
    setCellString(*pDocShell, 1, 3, u"Changed again"_ustr);
    const ChangeStatesTold aSameAuthor = changeStatesTold(aView, pModelObj);
    CPPUNIT_ASSERT(!aSameAuthor.moAuthors);
    CPPUNIT_ASSERT(!aSameAuthor.moColors);

    pTrack->SetUser(u"Another Author"_ustr);
    setCellString(*pDocShell, 1, 4, u"Changed by another"_ustr);
    CPPUNIT_ASSERT_EQUAL((std::set<std::string>{ aAuthor, "Another Author" }),
                         authorsOf(changeStatesTold(aView, pModelObj).moAuthors));
}

CPPUNIT_TEST_FIXTURE(ScTiledRenderingTest, testVectorTrackedChangeAuthorKeepsItsColor)
{
    // An author keeps its color when an author whose name sorts first joins, and when recording
    // starts again.
    ScModelObj* pModelObj = createDoc("empty.ods");
    ScDocShell* pDocShell = dynamic_cast<ScDocShell*>(pModelObj->GetEmbeddedObject());
    CPPUNIT_ASSERT(pDocShell);
    ScTestViewCallback aView;
    recordChanges(mxComponent);
    ScChangeTrack* pTrack = pDocShell->GetDocument().GetChangeTrack();
    CPPUNIT_ASSERT(pTrack);

    // The color that the view was told for Zoe with its next content.
    auto colorOfZoe = [&aView, pModelObj]()
    {
        const std::optional<boost::property_tree::ptree> oAuthors
            = changeStatesTold(aView, pModelObj).moAuthors;
        CPPUNIT_ASSERT(oAuthors);
        std::string aColor;
        for (const auto& rAuthor : oAuthors->get_child("authors"))
        {
            if (rAuthor.second.get<std::string>("name") == "Zoe")
                aColor = rAuthor.second.get<std::string>("color");
        }
        CPPUNIT_ASSERT(!aColor.empty());
        return aColor;
    };

    pTrack->SetUser(u"Zoe"_ustr);
    setCellString(*pDocShell, 1, 2, u"Changed by Zoe"_ustr);
    const std::string aColor = colorOfZoe();

    pTrack->SetUser(u"Adam"_ustr);
    setCellString(*pDocShell, 1, 3, u"Changed by Adam"_ustr);
    CPPUNIT_ASSERT_EQUAL(aColor, colorOfZoe());

    // Bob is the first new author after the restart, and Zoe keeps the same color.
    recordChanges(mxComponent, false);
    CPPUNIT_ASSERT(!pDocShell->GetDocument().GetChangeTrack());
    recordChanges(mxComponent);
    pTrack = pDocShell->GetDocument().GetChangeTrack();
    CPPUNIT_ASSERT(pTrack);
    pTrack->SetUser(u"Bob"_ustr);
    setCellString(*pDocShell, 1, 4, u"Changed by Bob"_ustr);
    pTrack->SetUser(u"Zoe"_ustr);
    setCellString(*pDocShell, 1, 5, u"Changed by Zoe again"_ustr);
    CPPUNIT_ASSERT_EQUAL(aColor, colorOfZoe());
}

CPPUNIT_TEST_FIXTURE(ScTiledRenderingTest, testVectorTrackedChangeColorsAreToldToAViewThatJoins)
{
    // A view that joins later is told the authors and the colors with its first content. The first
    // view is not.
    ScModelObj* pModelObj = createDoc("empty.ods");
    ScDocShell* pDocShell = dynamic_cast<ScDocShell*>(pModelObj->GetEmbeddedObject());
    CPPUNIT_ASSERT(pDocShell);
    ScTestViewCallback aFirstView;
    recordChanges(mxComponent);
    setCellString(*pDocShell, 1, 2, u"Changed"_ustr);
    const ScChangeTrack* pTrack = pDocShell->GetDocument().GetChangeTrack();
    CPPUNIT_ASSERT(pTrack);
    const std::string aAuthor(pTrack->GetFirst()->GetUser().toUtf8());
    CPPUNIT_ASSERT(changeStatesTold(aFirstView, pModelObj).moColors);

    KitHelper::createView();
    pModelObj->initializeForTiledRendering(
        cpo::uno::Sequence<com::sun::star::beans::PropertyValue>());
    ScTestViewCallback aSecondView;
    const ChangeStatesTold aJoined = changeStatesTold(aSecondView, pModelObj);
    CPPUNIT_ASSERT(authorsOf(aJoined.moAuthors).contains(aAuthor));
    CPPUNIT_ASSERT(aJoined.moColors);
    CPPUNIT_ASSERT(!aFirstView.m_aStateChanges.contains(".uno:TrackedChangeAuthors"));
    CPPUNIT_ASSERT(!aFirstView.m_aStateChanges.contains(".uno:TrackedChangeColors"));

    // The second view has both now, so more content tells it nothing.
    const ChangeStatesTold aAgain = changeStatesTold(aSecondView, pModelObj);
    CPPUNIT_ASSERT(!aAgain.moAuthors);
    CPPUNIT_ASSERT(!aAgain.moColors);
}

CPPUNIT_TEST_FIXTURE(ScTiledRenderingTest, testVectorTrackedChangeAuthorsAnswerTheCommandToo)
{
    // .uno:TrackedChangeAuthors answers with the same authors that the views are told.
    ScModelObj* pModelObj = createDoc("empty.ods");
    ScDocShell* pDocShell = dynamic_cast<ScDocShell*>(pModelObj->GetEmbeddedObject());
    CPPUNIT_ASSERT(pDocShell);
    pModelObj->initializeForTiledRendering(
        { comphelper::makePropertyValue(u".uno:Author"_ustr, u"Zoe"_ustr) });
    ScTestViewCallback aView;

    auto answer = [pModelObj]()
    {
        tools::JsonWriter aWriter;
        pModelObj->getTrackedChangeAuthors(aWriter);
        return parseJson(aWriter.finishAndGetAsOString());
    };

    // The user of a view is an author with a color before any change is recorded.
    const boost::property_tree::ptree aBefore = answer();
    CPPUNIT_ASSERT_EQUAL(size_t(1), aBefore.get_child("authors").size());
    const boost::property_tree::ptree& rZoe = aBefore.get_child("authors").front().second;
    CPPUNIT_ASSERT_EQUAL(std::string("Zoe"), rZoe.get<std::string>("name"));
    CPPUNIT_ASSERT_EQUAL(0, rZoe.get<int>("index"));
    CPPUNIT_ASSERT(rZoe.get<sal_uInt32>("color") != 0);

    // The user keeps the color once the document records changes.
    recordChanges(mxComponent);
    setCellString(*pDocShell, 1, 2, u"Changed by Zoe"_ustr);
    const ScChangeTrack* pTrack = pDocShell->GetDocument().GetChangeTrack();
    CPPUNIT_ASSERT(pTrack);
    CPPUNIT_ASSERT_EQUAL(u"Zoe"_ustr, pTrack->GetFirst()->GetUser());
    const ChangeStatesTold aTold = changeStatesTold(aView, pModelObj);
    CPPUNIT_ASSERT(aTold.moAuthors);
    CPPUNIT_ASSERT_EQUAL(asJson(*aTold.moAuthors), asJson(answer()));
    CPPUNIT_ASSERT_EQUAL(asJson(aBefore), asJson(answer()));
}

CPPUNIT_TEST_FIXTURE(ScTiledRenderingTest, testVectorTrackedChangeOfMergedCellCoversTheArea)
{
    // A tracked change of the first cell of a merged area shows around the whole area.
    ScModelObj* pModelObj = createDoc("empty.ods");
    ScDocShell* pDocShell = dynamic_cast<ScDocShell*>(pModelObj->GetEmbeddedObject());
    CPPUNIT_ASSERT(pDocShell);
    ScCellMergeOption aMerge(1, 1, 3, 3);
    aMerge.maTabs.insert(0);
    pDocShell->GetDocFunc().MergeCells(aMerge, false, true, true);
    recordChanges(mxComponent);
    setCellString(*pDocShell, 1, 1, u"Changed"_ustr);

    const boost::property_tree::ptree aAnswer
        = requestVectorPrimitives(pModelObj, sheetPart(pModelObj, 0) + "&mode=-1&blocks=0:0");
    const std::vector<boost::property_tree::ptree> aChanges = changeEntries(aAnswer, 0, 0);
    CPPUNIT_ASSERT_EQUAL(size_t(1), aChanges.size());
    const boost::property_tree::ptree& rContent = aChanges[0].get_child("content");
    CPPUNIT_ASSERT_EQUAL(1, rContent.get<int>("range.startColumn"));
    CPPUNIT_ASSERT_EQUAL(1, rContent.get<int>("range.startRow"));
    CPPUNIT_ASSERT_EQUAL(3, rContent.get<int>("range.endColumn"));
    CPPUNIT_ASSERT_EQUAL(3, rContent.get<int>("range.endRow"));
}

CPPUNIT_TEST_FIXTURE(ScTiledRenderingTest, testVectorTrackedRowDeletionIsOneRow)
{
    // A tracked deletion of a row shows at the one row where the cells were removed.
    ScModelObj* pModelObj = createDoc("empty.ods");
    ScDocShell* pDocShell = dynamic_cast<ScDocShell*>(pModelObj->GetEmbeddedObject());
    CPPUNIT_ASSERT(pDocShell);
    ScDocument& rDocument = pDocShell->GetDocument();
    recordChanges(mxComponent);
    pDocShell->GetDocFunc().DeleteCells(ScRange(0, 3, 0, rDocument.MaxCol(), 3, 0), nullptr,
                                        DelCellCmd::Rows, /*bApi*/ true);
    Scheduler::ProcessEventsToIdle();
    CPPUNIT_ASSERT(rDocument.GetChangeTrack());
    CPPUNIT_ASSERT(rDocument.GetChangeTrack()->GetFirst());

    const boost::property_tree::ptree aAnswer
        = requestVectorPrimitives(pModelObj, sheetPart(pModelObj, 0) + "&mode=-1&blocks=0:0");
    const std::vector<boost::property_tree::ptree> aChanges = changeEntries(aAnswer, 0, 0);
    CPPUNIT_ASSERT_EQUAL(size_t(1), aChanges.size());
    const boost::property_tree::ptree& rContent = aChanges[0].get_child("content");
    CPPUNIT_ASSERT_EQUAL(std::string("deleteRows"), rContent.get<std::string>("type"));
    CPPUNIT_ASSERT_EQUAL(3, rContent.get<int>("range.startRow"));
    CPPUNIT_ASSERT_EQUAL(3, rContent.get<int>("range.endRow"));
}

CPPUNIT_TEST_FIXTURE(ScTiledRenderingTest, testVectorTrackedChangeFollowsItsCellIntoTheNextBlock)
{
    // A tracked change whose cell moves into another block leaves the block it was in and joins
    // the other one.
    ScModelObj* pModelObj = createDoc("empty.ods");
    ScDocShell* pDocShell = dynamic_cast<ScDocShell*>(pModelObj->GetEmbeddedObject());
    CPPUNIT_ASSERT(pDocShell);
    ScDocument& rDocument = pDocShell->GetDocument();
    recordChanges(mxComponent);
    // The last row but one of the first block.
    setCellString(*pDocShell, 1, 62, u"Changed"_ustr);
    const sal_Int64 nId = rDocument.GetChangeTrack()->GetLast()->GetActionNumber();
    requestVectorPrimitives(pModelObj, sheetPart(pModelObj, 0) + "&mode=-1&blocks=0:0,1:0");

    CPPUNIT_ASSERT(pDocShell->GetDocFunc().InsertCells(ScRange(0, 0, 0, rDocument.MaxCol(), 1, 0),
                                                       nullptr, INS_INSROWS_BEFORE, true, true));
    Scheduler::ProcessEventsToIdle();

    const boost::property_tree::ptree aPush = pushCellPositions(pModelObj);
    const std::vector<sal_Int64> aRemoved = removedChangeIds(aPush, 0, 0);
    CPPUNIT_ASSERT_EQUAL(size_t(1), aRemoved.size());
    CPPUNIT_ASSERT_EQUAL(nId, aRemoved[0]);
    const std::vector<boost::property_tree::ptree> aChanges = changeEntries(aPush, 1, 0);
    CPPUNIT_ASSERT_EQUAL(size_t(1), aChanges.size());
    CPPUNIT_ASSERT_EQUAL(nId, aChanges[0].get<sal_Int64>("id"));
    CPPUNIT_ASSERT_EQUAL(64, aChanges[0].get<int>("content.range.startRow"));
}

CPPUNIT_TEST_FIXTURE(ScTiledRenderingTest, testVectorTrackedMoveShowsAtBothPlaces)
{
    // A tracked move travels with the block of the cells it moved the content to, and the sheet
    // names that block for the cells it took the content from too.
    ScModelObj* pModelObj = createDoc("empty.ods");
    ScDocShell* pDocShell = dynamic_cast<ScDocShell*>(pModelObj->GetEmbeddedObject());
    CPPUNIT_ASSERT(pDocShell);
    setCellString(*pDocShell, 1, 1, u"Moved"_ustr);
    recordChanges(mxComponent);
    CPPUNIT_ASSERT(pDocShell->GetDocFunc().MoveBlock(ScRange(1, 1, 0, 1, 1, 0),
                                                     ScAddress(1, 100, 0), /*bCut*/ true,
                                                     /*bRecord*/ true, /*bPaint*/ true,
                                                     /*bApi*/ true));
    Scheduler::ProcessEventsToIdle();

    const boost::property_tree::ptree aAnswer
        = requestVectorPrimitives(pModelObj, sheetPart(pModelObj, 0) + "&mode=-1&blocks=0:0,1:0");
    CPPUNIT_ASSERT(changeEntries(aAnswer, 0, 0).empty());
    const std::vector<boost::property_tree::ptree> aChanges = changeEntries(aAnswer, 1, 0);
    CPPUNIT_ASSERT_EQUAL(size_t(1), aChanges.size());
    const boost::property_tree::ptree& rContent = aChanges[0].get_child("content");
    CPPUNIT_ASSERT_EQUAL(std::string("move"), rContent.get<std::string>("type"));
    CPPUNIT_ASSERT_EQUAL(100, rContent.get<int>("range.startRow"));
    CPPUNIT_ASSERT_EQUAL(1, rContent.get<int>("from.startRow"));

    const boost::property_tree::ptree& rReach = aAnswer.get_child("trackedChanges.blocks");
    CPPUNIT_ASSERT_EQUAL(size_t(1), rReach.size());
    CPPUNIT_ASSERT_EQUAL(1, rReach.front().second.get<int>("blockRow"));
    CPPUNIT_ASSERT_EQUAL(1, rReach.front().second.get<int>("startRow"));
    CPPUNIT_ASSERT_EQUAL(100, rReach.front().second.get<int>("endRow"));
}

CPPUNIT_TEST_FIXTURE(ScTiledRenderingTest, testVectorNewTrackedChangeFarFromTheOthersIsPushed)
{
    // A change recorded away from the marks already shown is pushed with its block.
    ScModelObj* pModelObj = createDoc("empty.ods");
    ScDocShell* pDocShell = dynamic_cast<ScDocShell*>(pModelObj->GetEmbeddedObject());
    CPPUNIT_ASSERT(pDocShell);
    recordChanges(mxComponent);
    setCellString(*pDocShell, 1, 2, u"First"_ustr);
    requestVectorPrimitives(pModelObj, sheetPart(pModelObj, 0) + "&mode=-1&blocks=0:0,1:0");

    setCellString(*pDocShell, 1, 100, u"Second"_ustr);
    const sal_Int64 nId = pDocShell->GetDocument().GetChangeTrack()->GetLast()->GetActionNumber();

    const std::vector<boost::property_tree::ptree> aChanges
        = changeEntries(pushCellPositions(pModelObj), 1, 0);
    CPPUNIT_ASSERT_EQUAL(size_t(1), aChanges.size());
    CPPUNIT_ASSERT_EQUAL(nId, aChanges[0].get<sal_Int64>("id"));
}

CPPUNIT_TEST_FIXTURE(ScTiledRenderingTest, testVectorBlockLeftByManyChangesSendsAllItsChanges)
{
    // When more tracked changes leave a block than it keeps records of, a client that holds the
    // block from before gets the full list of its changes. After every change is accepted, that
    // list is empty.
    ScModelObj* pModelObj = createDoc("empty.ods");
    ScDocShell* pDocShell = dynamic_cast<ScDocShell*>(pModelObj->GetEmbeddedObject());
    CPPUNIT_ASSERT(pDocShell);
    recordChanges(mxComponent);
    // The changes fill two columns of the first block.
    const size_t nChanges = sc::TrackedChangesContent::constKeptRemovedChanges + 1;
    for (size_t nChange = 0; nChange < nChanges; ++nChange)
        setCellString(*pDocShell, SCCOL(nChange % 2), SCROW(nChange / 2), u"Changed"_ustr);

    const boost::property_tree::ptree aFirst
        = requestVectorPrimitives(pModelObj, sheetPart(pModelObj, 0) + "&mode=-1&blocks=0:0");
    CPPUNIT_ASSERT_EQUAL(nChanges, changeEntries(aFirst, 0, 0).size());
    const sal_Int64 nVersion = blockVersion(aFirst);
    const std::string aEpoch = aFirst.get<std::string>("epoch");

    dispatchCommand(mxComponent, u".uno:AcceptAllTrackedChanges"_ustr, {});
    Scheduler::ProcessEventsToIdle();

    auto checkAllChanges = [](const boost::property_tree::ptree& rResponse)
    {
        const std::vector<boost::property_tree::ptree> aBlocks = cellsBlocksAt(rResponse, 0, 0);
        CPPUNIT_ASSERT_EQUAL(size_t(1), aBlocks.size());
        CPPUNIT_ASSERT(aBlocks[0].get<bool>("trackedChanges.allChanges"));
        CPPUNIT_ASSERT(aBlocks[0].get_child("trackedChanges.changed").empty());
        CPPUNIT_ASSERT(aBlocks[0].get_child("trackedChanges.removed").empty());
    };
    checkAllChanges(pushCellPositions(pModelObj));
    checkAllChanges(
        requestVectorPrimitives(pModelObj, sheetPart(pModelObj, 0) + "&mode=-1&epoch=" + aEpoch
                                               + "&blocks=0:0:" + std::to_string(nVersion)));
}

CPPUNIT_TEST_FIXTURE(ScTiledRenderingTest, testVectorRightToLeftSheetKeepsDocumentOrder)
{
    // A right-to-left sheet sends the same borders as a left-to-right one, in document order.
    ScModelObj* pModelObj = createDoc("empty.ods");
    ScDocShell* pDocShell = dynamic_cast<ScDocShell*>(pModelObj->GetEmbeddedObject());
    CPPUNIT_ASSERT(pDocShell);
    ScDocument& rDocument = pDocShell->GetDocument();

    // Only the left edge of B2 has a line, so a mirrored cell would show it at another place.
    ScPatternAttr aPattern(rDocument.getCellAttributeHelper());
    SvxBoxItem aBox(ATTR_BORDER);
    const editeng::SvxBorderLine aLine(&COL_BLUE, 30);
    aBox.SetLine(&aLine, SvxBoxItemLine::LEFT);
    aPattern.ItemSetPut(aBox);
    applyToCell(*pDocShell, 1, 1, aPattern);

    const boost::property_tree::ptree aLeftToRight = blockBorders(
        requestVectorPrimitives(pModelObj, sheetPart(pModelObj, 0) + "&mode=-1&blocks=0:0"));
    CPPUNIT_ASSERT(!aLeftToRight.empty());

    rDocument.SetLayoutRTL(0, true);
    pDocShell->PostPaintGridAll();
    Scheduler::ProcessEventsToIdle();
    CPPUNIT_ASSERT(rDocument.IsLayoutRTL(0));

    const boost::property_tree::ptree aRightToLeft = blockBorders(
        requestVectorPrimitives(pModelObj, sheetPart(pModelObj, 0) + "&mode=-1&blocks=0:0"));
    CPPUNIT_ASSERT_EQUAL(asJson(aLeftToRight), asJson(aRightToLeft));
}

CPPUNIT_TEST_FIXTURE(ScTiledRenderingTest, testVectorMergedCellsShowTheTextOfTheFirstCell)
{
    // A merged area shows the text of its first cell and hides the grid lines inside it.
    ScModelObj* pModelObj = createDoc("empty.ods");
    ScDocShell* pDocShell = dynamic_cast<ScDocShell*>(pModelObj->GetEmbeddedObject());
    CPPUNIT_ASSERT(pDocShell);
    setCellString(*pDocShell, 0, 0, u"Merged"_ustr);
    ScCellMergeOption aMerge(0, 0, 2, 2);
    aMerge.maTabs.insert(0);
    pDocShell->GetDocFunc().MergeCells(aMerge, false, true, true);
    Scheduler::ProcessEventsToIdle();

    const boost::property_tree::ptree aResponse
        = requestVectorPrimitives(pModelObj, sheetPart(pModelObj, 0) + "&mode=-1&blocks=0:0");
    CPPUNIT_ASSERT(cellTextAt(aResponse, 0, 0));
    CPPUNIT_ASSERT_EQUAL(size_t(1), cellTexts(aResponse).size());

    const std::vector<std::vector<int>> aAreas = gridCoverAreas(aResponse);
    CPPUNIT_ASSERT_EQUAL(size_t(1), aAreas.size());
    const std::vector<int> aExpected{ 0, 0, 2, 2 };
    CPPUNIT_ASSERT_EQUAL(aExpected.size(), aAreas[0].size());
    for (size_t nIndex = 0; nIndex < aExpected.size(); ++nIndex)
        CPPUNIT_ASSERT_EQUAL(aExpected[nIndex], aAreas[0][nIndex]);
}

CPPUNIT_TEST_FIXTURE(ScTiledRenderingTest, testVectorMergedCellsWithHiddenFirstCellShowText)
{
    // A merged area whose first column or first row is hidden still shows the text of its first
    // cell in its visible part, as in the window. The text was missing.
    ScModelObj* pModelObj = createDoc("empty.ods");
    ScDocShell* pDocShell = dynamic_cast<ScDocShell*>(pModelObj->GetEmbeddedObject());
    CPPUNIT_ASSERT(pDocShell);
    ScDocument& rDocument = pDocShell->GetDocument();
    // B2:D2 with column B hidden, and B4:C6 with row 4 hidden.
    setCellString(*pDocShell, 1, 1, u"First column hidden"_ustr);
    setCellString(*pDocShell, 1, 3, u"First row hidden"_ustr);
    for (const auto& [nEndColumn, nRow, nEndRow] :
         { std::tuple<SCCOL, SCROW, SCROW>{ 3, 1, 1 }, { 2, 3, 5 } })
    {
        ScCellMergeOption aMerge(1, nRow, nEndColumn, nEndRow);
        aMerge.maTabs.insert(0);
        pDocShell->GetDocFunc().MergeCells(aMerge, false, true, true);
    }
    rDocument.SetColHidden(1, 1, 0, true);
    rDocument.SetRowHidden(3, 3, 0, true);
    pDocShell->PostPaintGridAll();
    Scheduler::ProcessEventsToIdle();

    const boost::property_tree::ptree aResponse
        = requestVectorPrimitives(pModelObj, sheetPart(pModelObj, 0) + "&mode=-1&blocks=0:0");
    CPPUNIT_ASSERT(cellTextAt(aResponse, 1, 1));
    CPPUNIT_ASSERT(cellTextAt(aResponse, 1, 3));
}

CPPUNIT_TEST_FIXTURE(ScTiledRenderingTest, testVectorMergedHiddenFirstRowEndsBlock)
{
    // The hidden first row of a merged area is the last row of a block, and the rows that show the
    // text are in the next block. The text is in the row of the first cell, as in any other block.
    ScModelObj* pModelObj = createDoc("empty.ods");
    ScDocShell* pDocShell = dynamic_cast<ScDocShell*>(pModelObj->GetEmbeddedObject());
    CPPUNIT_ASSERT(pDocShell);
    // The same area in column B, which is hidden too, shows nothing.
    const SCROW nLastRow = sc::vector::constBlockRows - 1;
    for (SCCOL nColumn : { 0, 1 })
    {
        setCellString(*pDocShell, nColumn, nLastRow, u"First row hidden"_ustr);
        ScCellMergeOption aMerge(nColumn, nLastRow, nColumn, nLastRow + 3);
        aMerge.maTabs.insert(0);
        pDocShell->GetDocFunc().MergeCells(aMerge, false, true, true);
    }
    pDocShell->GetDocument().SetRowHidden(nLastRow, nLastRow, 0, true);
    pDocShell->GetDocument().SetColHidden(1, 1, 0, true);
    pDocShell->PostPaintGridAll();
    Scheduler::ProcessEventsToIdle();

    const boost::property_tree::ptree aResponse = requestVectorPrimitives(
        pModelObj, sheetPart(pModelObj, 0) + "&mode=-1&blocks=0:0,1:0");
    CPPUNIT_ASSERT(cellTextAt(aResponse, 0, nLastRow));
    CPPUNIT_ASSERT(!cellTextAt(aResponse, 1, nLastRow));
}

CPPUNIT_TEST_FIXTURE(ScTiledRenderingTest, testVectorMergedHiddenFirstColumnEndsBlock)
{
    // The hidden first column of a merged area is the last column of a block, and the columns that
    // show the text are in the next block. The text is in the block of the first cell.
    ScModelObj* pModelObj = createDoc("empty.ods");
    ScDocShell* pDocShell = dynamic_cast<ScDocShell*>(pModelObj->GetEmbeddedObject());
    CPPUNIT_ASSERT(pDocShell);
    // The area in row 3 ends in the second hidden column, so it shows nothing.
    const SCCOL nLastColumn = sc::vector::constBlockColumns - 1;
    for (const auto& [nRow, nEndColumn] :
         { std::pair<SCROW, SCCOL>{ 0, nLastColumn + 2 }, { 2, nLastColumn + 1 } })
    {
        setCellString(*pDocShell, nLastColumn, nRow, u"First column hidden"_ustr);
        ScCellMergeOption aMerge(nLastColumn, nRow, nEndColumn, nRow);
        aMerge.maTabs.insert(0);
        pDocShell->GetDocFunc().MergeCells(aMerge, false, true, true);
    }
    pDocShell->GetDocument().SetColHidden(nLastColumn, nLastColumn + 1, 0, true);
    pDocShell->PostPaintGridAll();
    Scheduler::ProcessEventsToIdle();

    const boost::property_tree::ptree aResponse = requestVectorPrimitives(
        pModelObj, sheetPart(pModelObj, 0) + "&mode=-1&blocks=0:0,0:1");
    CPPUNIT_ASSERT(cellTextAt(aResponse, nLastColumn, 0));
    CPPUNIT_ASSERT(!cellTextAt(aResponse, nLastColumn, 2));
}

CPPUNIT_TEST_FIXTURE(ScTiledRenderingTest, testVectorFarMergedAreaNamesItsBlock)
{
    // A client holds the blocks of its view and one block around it. A merged area whose first
    // cell is further away is drawn by the block of that cell, so a block that the area reaches
    // into names that block, and the client asks for it.
    ScModelObj* pModelObj = createDoc("empty.ods");
    ScDocShell* pDocShell = dynamic_cast<ScDocShell*>(pModelObj->GetEmbeddedObject());
    CPPUNIT_ASSERT(pDocShell);
    ScDocument& rDocument = pDocShell->GetDocument();
    const SCCOL nBlockColumns = sc::vector::constBlockColumns;
    const SCROW nBlockRows = sc::vector::constBlockRows;
    // A title over four blocks of columns, and an area in column B whose first rows are hidden
    // up to the third block of rows.
    const SCROW nLastHiddenRow = 2 * nBlockRows + 20;
    for (const auto& [nEndColumn, nRow, nEndRow] :
         { std::tuple<SCCOL, SCROW, SCROW>{ 4 * nBlockColumns - 1, 0, 0 },
           { 1, 9, nLastHiddenRow + 50 } })
    {
        ScCellMergeOption aMerge(nEndColumn == 1 ? 1 : 0, nRow, nEndColumn, nEndRow);
        aMerge.maTabs.insert(0);
        pDocShell->GetDocFunc().MergeCells(aMerge, false, true, true);
    }
    rDocument.SetRowHidden(9, nLastHiddenRow, 0, true);
    pDocShell->PostPaintGridAll();
    Scheduler::ProcessEventsToIdle();

    const boost::property_tree::ptree aResponse = requestVectorPrimitives(
        pModelObj, sheetPart(pModelObj, 0) + "&mode=-1&blocks=0:1,0:2,0:3,2:0,1:0");
    const std::set<std::string> aFirstBlock{ "0:0" };
    CPPUNIT_ASSERT(reachingBlocksOf(aResponse, 0, 1).empty());
    CPPUNIT_ASSERT_EQUAL(aFirstBlock, reachingBlocksOf(aResponse, 0, 2));
    CPPUNIT_ASSERT_EQUAL(aFirstBlock, reachingBlocksOf(aResponse, 0, 3));
    CPPUNIT_ASSERT(reachingBlocksOf(aResponse, 1, 0).empty());
    CPPUNIT_ASSERT_EQUAL(aFirstBlock, reachingBlocksOf(aResponse, 2, 0));
}

CPPUNIT_TEST_FIXTURE(ScTiledRenderingTest, testVectorFarOverflowNamesItsBlock)
{
    // Text that overflows over empty cells into a block from two or more blocks left of it is
    // drawn by the block of its cell, so the block it reaches names that block. Text that cannot
    // reach that far, by its length, its wrapping or a cell in its way, names nothing, and neither
    // does text from the next block.
    ScModelObj* pModelObj = createDoc("empty.ods");
    ScDocShell* pDocShell = dynamic_cast<ScDocShell*>(pModelObj->GetEmbeddedObject());
    CPPUNIT_ASSERT(pDocShell);
    ScDocument& rDocument = pDocShell->GetDocument();
    const SCROW nBlockRows = sc::vector::constBlockRows;
    OUStringBuffer aLongText(u"Long ");
    comphelper::string::padToLength(aLongText, 400, 'x');
    const OUString aLong = aLongText.makeStringAndClear();
    setCellString(*pDocShell, 0, 0, aLong);
    // The next block on the left is held by a client anyway.
    setCellString(*pDocShell, 16, 1, aLong);
    setCellString(*pDocShell, 0, nBlockRows, u"Totals"_ustr);
    setCellString(*pDocShell, 0, 2 * nBlockRows, aLong);
    rDocument.ApplyAttr(0, 2 * nBlockRows, 0, ScLineBreakCell(true));
    setCellString(*pDocShell, 0, 3 * nBlockRows, aLong);
    setCellString(*pDocShell, 20, 3 * nBlockRows, u"In the way"_ustr);
    // Centered text overflows to the right as well.
    setCellString(*pDocShell, 0, 4 * nBlockRows, aLong);
    rDocument.ApplyAttr(0, 4 * nBlockRows, 0,
                        SvxHorJustifyItem(SvxCellHorJustify::Center, ATTR_HOR_JUSTIFY));
    // The text of a hidden column is not drawn.
    setCellString(*pDocShell, 1, 5 * nBlockRows, aLong);
    rDocument.SetColHidden(1, 1, 0, true);
    pDocShell->PostPaintGridAll();
    Scheduler::ProcessEventsToIdle();

    const boost::property_tree::ptree aResponse = requestVectorPrimitives(
        pModelObj, sheetPart(pModelObj, 0) + "&mode=-1&blocks=0:1,0:2,1:2,2:2,3:2,4:2,5:2");
    CPPUNIT_ASSERT(reachingBlocksOf(aResponse, 0, 1).empty());
    const std::set<std::string> aFirstBlock{ "0:0" };
    CPPUNIT_ASSERT_EQUAL(aFirstBlock, reachingBlocksOf(aResponse, 0, 2));
    CPPUNIT_ASSERT(reachingBlocksOf(aResponse, 1, 2).empty());
    CPPUNIT_ASSERT(reachingBlocksOf(aResponse, 2, 2).empty());
    CPPUNIT_ASSERT(reachingBlocksOf(aResponse, 3, 2).empty());
    CPPUNIT_ASSERT_EQUAL(std::set<std::string>{ "4:0" }, reachingBlocksOf(aResponse, 4, 2));
    CPPUNIT_ASSERT(reachingBlocksOf(aResponse, 5, 2).empty());
}

CPPUNIT_TEST_FIXTURE(ScTiledRenderingTest, testVectorFarOverflowFromTheRightNamesItsBlock)
{
    // Text aligned to the right, centered, or right to left by its first letter overflows to the
    // left, so a block two or more blocks left of its cell names the block of the cell. Text
    // aligned to the left, or too short, names nothing.
    ScModelObj* pModelObj = createDoc("empty.ods");
    ScDocShell* pDocShell = dynamic_cast<ScDocShell*>(pModelObj->GetEmbeddedObject());
    CPPUNIT_ASSERT(pDocShell);
    ScDocument& rDocument = pDocShell->GetDocument();
    const SCROW nBlockRows = sc::vector::constBlockRows;
    const SCCOL nColumn = 6 * sc::vector::constBlockColumns + 7;
    OUStringBuffer aLongText(u"Long ");
    comphelper::string::padToLength(aLongText, 400, 'x');
    const OUString aLong = aLongText.makeStringAndClear();
    OUStringBuffer aRightToLeftText(u"\u05D0\u05D1 ");
    comphelper::string::padToLength(aRightToLeftText, 400, u'\u05D2');
    setCellString(*pDocShell, nColumn, 0, aLong);
    rDocument.ApplyAttr(nColumn, 0, 0,
                        SvxHorJustifyItem(SvxCellHorJustify::Right, ATTR_HOR_JUSTIFY));
    setCellString(*pDocShell, nColumn, nBlockRows, aLong);
    rDocument.ApplyAttr(nColumn, nBlockRows, 0,
                        SvxHorJustifyItem(SvxCellHorJustify::Center, ATTR_HOR_JUSTIFY));
    setCellString(*pDocShell, nColumn, 2 * nBlockRows, aLong);
    setCellString(*pDocShell, nColumn, 3 * nBlockRows, u"Totals"_ustr);
    rDocument.ApplyAttr(nColumn, 3 * nBlockRows, 0,
                        SvxHorJustifyItem(SvxCellHorJustify::Right, ATTR_HOR_JUSTIFY));
    setCellString(*pDocShell, nColumn, 4 * nBlockRows, aRightToLeftText.makeStringAndClear());
    // Text that falls just short of the block by its length reaches it by its indent, which
    // ScOutputData keeps from the right edge as well.
    const ScPatternAttr* pPattern = rDocument.GetPattern(nColumn, 5 * nBlockRows, 0);
    const tools::Long nFontHeight
        = std::max({ pPattern->GetItem(ATTR_FONT_HEIGHT).GetHeight(),
                     pPattern->GetItem(ATTR_CJK_FONT_HEIGHT).GetHeight(),
                     pPattern->GetItem(ATTR_CTL_FONT_HEIGHT).GetHeight() });
    const tools::Long nDistance
        = rDocument.GetColWidth(SCCOL(3 * sc::vector::constBlockColumns), nColumn, SCTAB(0));
    OUStringBuffer aIndentedText;
    comphelper::string::padToLength(aIndentedText, sal_Int32(nDistance / nFontHeight), 'x');
    setCellString(*pDocShell, nColumn, 5 * nBlockRows, aIndentedText.makeStringAndClear());
    rDocument.ApplyAttr(nColumn, 5 * nBlockRows, 0,
                        SvxHorJustifyItem(SvxCellHorJustify::Right, ATTR_HOR_JUSTIFY));
    rDocument.ApplyAttr(nColumn, 5 * nBlockRows, 0, ScIndentItem(sal_uInt16(2 * nFontHeight)));
    pDocShell->PostPaintGridAll();
    Scheduler::ProcessEventsToIdle();

    const boost::property_tree::ptree aResponse = requestVectorPrimitives(
        pModelObj, sheetPart(pModelObj, 0) + "&mode=-1&blocks=0:2,1:2,2:2,3:2,4:2,5:2,0:5");
    CPPUNIT_ASSERT_EQUAL(std::set<std::string>{ "0:6" }, reachingBlocksOf(aResponse, 0, 2));
    CPPUNIT_ASSERT_EQUAL(std::set<std::string>{ "1:6" }, reachingBlocksOf(aResponse, 1, 2));
    CPPUNIT_ASSERT(reachingBlocksOf(aResponse, 2, 2).empty());
    CPPUNIT_ASSERT(reachingBlocksOf(aResponse, 3, 2).empty());
    CPPUNIT_ASSERT_EQUAL(std::set<std::string>{ "4:6" }, reachingBlocksOf(aResponse, 4, 2));
    CPPUNIT_ASSERT_EQUAL(std::set<std::string>{ "5:6" }, reachingBlocksOf(aResponse, 5, 2));
    // The next block on the right is held by a client anyway.
    CPPUNIT_ASSERT(reachingBlocksOf(aResponse, 0, 5).empty());
}

CPPUNIT_TEST_FIXTURE(ScTiledRenderingTest, testVectorFarOverflowFollowsChanges)
{
    // The far blocks found for a block are kept while the changes are elsewhere, and found again
    // after a change in the columns between the block and the text, of the text itself, of the
    // column widths or hidden columns, or after columns are inserted.
    ScModelObj* pModelObj = createDoc("empty.ods");
    ScDocShell* pDocShell = dynamic_cast<ScDocShell*>(pModelObj->GetEmbeddedObject());
    CPPUNIT_ASSERT(pDocShell);
    ScDocument& rDocument = pDocShell->GetDocument();
    const SCCOL nBlockColumns = sc::vector::constBlockColumns;
    OUStringBuffer aLongText(u"Long ");
    comphelper::string::padToLength(aLongText, 400, 'x');
    setCellString(*pDocShell, 0, 0, aLongText.makeStringAndClear());
    // A cell in other rows makes the sheet hold the columns up to it.
    setCellString(*pDocShell, 4 * nBlockColumns + 6, 100, u"Elsewhere"_ustr);
    auto reaching = [pModelObj]()
    {
        return reachingBlocksOf(
            requestVectorPrimitives(pModelObj, sheetPart(pModelObj, 0) + "&mode=-1&blocks=0:2"), 0,
            2);
    };
    const std::set<std::string> aFirstBlock{ "0:0" };
    CPPUNIT_ASSERT_EQUAL(aFirstBlock, reaching());

    // Typing in the block changes nothing.
    setCellString(*pDocShell, 2 * nBlockColumns + 5, 0, u"Typed"_ustr);
    CPPUNIT_ASSERT_EQUAL(aFirstBlock, reaching());

    // Right to left text, typed into a column that the sheet did not hold yet, reaches the block
    // from the right. A cell aligned to the right would repaint the whole row.
    const SCCOL nRightColumn = 5 * nBlockColumns;
    OUStringBuffer aRightText(u"\u05D0\u05D1 ");
    comphelper::string::padToLength(aRightText, 400, u'\u05D2');
    setCellString(*pDocShell, nRightColumn, 0, aRightText.makeStringAndClear());
    CPPUNIT_ASSERT_EQUAL((std::set<std::string>{ "0:0", "0:5" }), reaching());
    clearCell(*pDocShell, nRightColumn, 0);
    CPPUNIT_ASSERT_EQUAL(aFirstBlock, reaching());

    // A cell in the way stops the text.
    setCellString(*pDocShell, nBlockColumns + 3, 0, u"In the way"_ustr);
    CPPUNIT_ASSERT(reaching().empty());
    clearCell(*pDocShell, nBlockColumns + 3, 0);
    CPPUNIT_ASSERT_EQUAL(aFirstBlock, reaching());

    // Wrapped text stays in its cell. The paint is of the cell alone.
    auto setWrap = [pDocShell, &rDocument](bool bWrap)
    {
        rDocument.ApplyAttr(0, 0, 0, ScLineBreakCell(bWrap));
        pDocShell->PostPaint(ScRange(0, 0, 0), PaintPartFlags::Grid);
        Scheduler::ProcessEventsToIdle();
    };
    setWrap(true);
    CPPUNIT_ASSERT(reaching().empty());
    setWrap(false);
    CPPUNIT_ASSERT_EQUAL(aFirstBlock, reaching());

    // Wide columns are further than the text reaches.
    std::vector<sc::ColRowSpan> aSpans{ sc::ColRowSpan(1, 2 * nBlockColumns - 1) };
    pDocShell->GetDocFunc().SetWidthOrHeight(true, aSpans, 0, SC_SIZE_DIRECT, 10000, false, true);
    Scheduler::ProcessEventsToIdle();
    CPPUNIT_ASSERT(reaching().empty());
    // Dragging a column header resizes all the marked columns, and a width of zero hides them.
    // Hidden columns take no room.
    ScTabViewShell* pView = dynamic_cast<ScTabViewShell*>(SfxViewShell::Current());
    CPPUNIT_ASSERT(pView);
    pView->GetViewData().GetMarkData().SetMarkArea(
        ScRange(1, 0, 0, 2 * nBlockColumns - 1, rDocument.MaxRow(), 0));
    auto dragWidth = [this](sal_uInt16 nWidthMm100)
    {
        dispatchCommand(mxComponent, u".uno:ColumnWidth"_ustr,
                        comphelper::InitPropertySequence(
                            { { "ColumnWidth", cpo::uno::Any(nWidthMm100) },
                              { "Column", cpo::uno::Any(sal_Int16(2)) } }));
        Scheduler::ProcessEventsToIdle();
    };
    dragWidth(0);
    CPPUNIT_ASSERT(rDocument.ColHidden(1, 0));
    CPPUNIT_ASSERT_EQUAL(aFirstBlock, reaching());
    dragWidth(20000);
    CPPUNIT_ASSERT(!rDocument.ColHidden(1, 0));
    CPPUNIT_ASSERT(reaching().empty());
    pView->GetViewData().GetMarkData().ResetMark();
    pDocShell->GetDocFunc().SetWidthOrHeight(true, aSpans, 0, SC_SIZE_DIRECT, 1000, false, true);
    Scheduler::ProcessEventsToIdle();
    CPPUNIT_ASSERT_EQUAL(aFirstBlock, reaching());

    // The text moves into the next block.
    CPPUNIT_ASSERT(pDocShell->GetDocFunc().InsertCells(
        ScRange(0, 0, 0, nBlockColumns - 1, rDocument.MaxRow(), 0), nullptr, INS_INSCOLS_BEFORE,
        false, true));
    Scheduler::ProcessEventsToIdle();
    CPPUNIT_ASSERT(reaching().empty());
}

CPPUNIT_TEST_FIXTURE(ScTiledRenderingTest, testVectorAlignedTextNamesItsArea)
{
    // A client draws the columns a whole number of pixels wide, narrower than in the document, and
    // keeps the size of the glyphs. Text aligned to the right or the center that reaches over
    // other columns names its area, so the client places it from that edge or middle, as
    // ScOutputData does. The area of a merged cell is the merged area. Text inside its cell and
    // text aligned to the left name nothing.
    ScModelObj* pModelObj = createDoc("empty.ods");
    ScDocShell* pDocShell = dynamic_cast<ScDocShell*>(pModelObj->GetEmbeddedObject());
    CPPUNIT_ASSERT(pDocShell);
    ScDocument& rDocument = pDocShell->GetDocument();
    const OUString aLong(u"A text that is longer than its cell"_ustr);
    rDocument.ApplyAttr(5, 0, 0, SvxHorJustifyItem(SvxCellHorJustify::Right, ATTR_HOR_JUSTIFY));
    setCellString(*pDocShell, 5, 0, aLong);
    rDocument.ApplyAttr(5, 1, 0, SvxHorJustifyItem(SvxCellHorJustify::Center, ATTR_HOR_JUSTIFY));
    setCellString(*pDocShell, 5, 1, aLong);
    setCellString(*pDocShell, 5, 2, aLong);
    setCellValue(*pDocShell, 5, 3, 42);
    // A merged area F5:G5.
    ScCellMergeOption aMerge(5, 4, 6, 4);
    aMerge.maTabs.insert(0);
    pDocShell->GetDocFunc().MergeCells(aMerge, false, true, true);
    rDocument.ApplyAttr(5, 4, 0, SvxHorJustifyItem(SvxCellHorJustify::Right, ATTR_HOR_JUSTIFY));
    setCellString(*pDocShell, 5, 4, aLong + aLong);
    pDocShell->PostPaintGridAll();
    Scheduler::ProcessEventsToIdle();

    const boost::property_tree::ptree aResponse
        = requestVectorPrimitives(pModelObj, sheetPart(pModelObj, 0) + "&mode=-1&blocks=0:0");
    auto alignedOf = [&aResponse](SCROW nRow) -> std::optional<boost::property_tree::ptree>
    {
        const std::optional<boost::property_tree::ptree> oText = cellTextAt(aResponse, 5, nRow);
        CPPUNIT_ASSERT(oText);
        if (auto oAligned = oText->get_child_optional("aligned"))
            return *oAligned;
        return std::nullopt;
    };
    // The area is the cell, from its start to its end.
    const auto oRight = alignedOf(0);
    CPPUNIT_ASSERT(oRight);
    CPPUNIT_ASSERT_EQUAL(std::string("5"), oRight->get_child("x").front().second.data());
    CPPUNIT_ASSERT_EQUAL(std::string("6"), oRight->get_child("right").front().second.data());
    CPPUNIT_ASSERT(alignedOf(1));
    CPPUNIT_ASSERT(!alignedOf(2));
    CPPUNIT_ASSERT(!alignedOf(3));
    // The area of a merged cell is the whole merged area.
    const auto oMerged = alignedOf(4);
    CPPUNIT_ASSERT(oMerged);
    CPPUNIT_ASSERT_EQUAL(std::string("5"), oMerged->get_child("x").front().second.data());
    CPPUNIT_ASSERT_EQUAL(std::string("7"), oMerged->get_child("right").front().second.data());
}

CPPUNIT_TEST_FIXTURE(ScTiledRenderingTest, testVectorMergedHiddenFirstCellLayers)
{
    // ScOutputData hides the grid lines inside a merged area and draws the sparkline of its first
    // cell over the visible part, also when the first column or row is hidden.
    ScModelObj* pModelObj = createDoc("empty.ods");
    ScDocShell* pDocShell = dynamic_cast<ScDocShell*>(pModelObj->GetEmbeddedObject());
    CPPUNIT_ASSERT(pDocShell);
    ScDocument& rDocument = pDocShell->GetDocument();
    for (SCROW nRow = 0; nRow < 3; ++nRow)
        rDocument.SetValue(9, nRow, 0, nRow + 1);
    auto pGroup = std::make_shared<sc::SparklineGroup>();
    // B2:D2 with column B hidden, and F4:G6 with row 4 hidden.
    for (const auto& [nColumn, nRow, nEndColumn, nEndRow] :
         { std::tuple<SCCOL, SCROW, SCCOL, SCROW>{ 1, 1, 3, 1 }, { 5, 3, 6, 5 } })
    {
        ScCellMergeOption aMerge(nColumn, nRow, nEndColumn, nEndRow);
        aMerge.maTabs.insert(0);
        pDocShell->GetDocFunc().MergeCells(aMerge, false, true, true);
        sc::Sparkline* pSparkline
            = rDocument.CreateSparkline(ScAddress(nColumn, nRow, 0), pGroup);
        CPPUNIT_ASSERT(pSparkline);
        pSparkline->setInputRange(ScRangeList(ScRange(9, 0, 0, 9, 2, 0)));
    }
    rDocument.SetColHidden(1, 1, 0, true);
    rDocument.SetRowHidden(3, 3, 0, true);
    pDocShell->PostPaintGridAll();
    Scheduler::ProcessEventsToIdle();

    const boost::property_tree::ptree aResponse
        = requestVectorPrimitives(pModelObj, sheetPart(pModelObj, 0) + "&mode=-1&blocks=0:0");
    const std::vector<std::vector<int>> aAreas = gridCoverAreas(aResponse);
    const auto hasCover = [&aAreas](std::vector<int> aArea) {
        return std::find(aAreas.begin(), aAreas.end(), aArea) != aAreas.end();
    };
    const auto hasSparkline = [&aResponse](int nColumn, int nRow) {
        for (const auto& rRow : blockRows(aResponse))
        {
            auto oExtras = rRow.get_child_optional("content.layers.extras");
            if (!oExtras)
                continue;
            for (const auto& rPrimitive : *oExtras)
            {
                if (rPrimitive.second.get<std::string>("type") == "calcSparkline"
                    && rPrimitive.second.get<int>("column") == nColumn
                    && rPrimitive.second.get<int>("row") == nRow)
                    return true;
            }
        }
        return false;
    };
    CPPUNIT_ASSERT_MESSAGE("cover, first column hidden", hasCover({ 1, 1, 3, 1 }));
    CPPUNIT_ASSERT_MESSAGE("cover, first row hidden", hasCover({ 5, 3, 6, 5 }));
    CPPUNIT_ASSERT_MESSAGE("sparkline, first column hidden", hasSparkline(1, 1));
    CPPUNIT_ASSERT_MESSAGE("sparkline, first row hidden", hasSparkline(5, 3));
}

CPPUNIT_TEST_FIXTURE(ScTiledRenderingTest, testVectorHiddenRowDrawsNoText)
{
    // The text of a cell in a hidden row is not sent. The rows around it keep their text.
    ScModelObj* pModelObj = createDoc("empty.ods");
    ScDocShell* pDocShell = dynamic_cast<ScDocShell*>(pModelObj->GetEmbeddedObject());
    CPPUNIT_ASSERT(pDocShell);
    setCellString(*pDocShell, 0, 0, u"Above"_ustr);
    setCellString(*pDocShell, 0, 1, u"Hidden"_ustr);
    setCellString(*pDocShell, 0, 2, u"Below"_ustr);
    pDocShell->GetDocument().SetRowHidden(1, 1, 0, true);
    pDocShell->PostPaintGridAll();
    Scheduler::ProcessEventsToIdle();

    const boost::property_tree::ptree aResponse
        = requestVectorPrimitives(pModelObj, sheetPart(pModelObj, 0) + "&mode=-1&blocks=0:0");
    CPPUNIT_ASSERT(cellTextAt(aResponse, 0, 0));
    CPPUNIT_ASSERT(!cellTextAt(aResponse, 0, 1));
    CPPUNIT_ASSERT(cellTextAt(aResponse, 0, 2));
}

CPPUNIT_TEST_FIXTURE(ScTiledRenderingTest, testVectorRowHeightUpdatesMergedAreaFromBlockAbove)
{
    // A merged area that starts in the first block and reaches into the second moves its centred
    // text when a row of the second block gets taller. Text at the bottom would keep its position
    // in the last row of the area.
    ScModelObj* pModelObj = createDoc("empty.ods");
    ScDocShell* pDocShell = dynamic_cast<ScDocShell*>(pModelObj->GetEmbeddedObject());
    CPPUNIT_ASSERT(pDocShell);
    ScDocument& rDocument = pDocShell->GetDocument();
    const SCROW nBlockRows = sc::vector::constBlockRows;
    const SCROW nMergeStart = nBlockRows - 4;
    const SCROW nMergeEnd = nBlockRows + 4;
    setCellString(*pDocShell, 0, nMergeStart, u"Merged"_ustr);
    ScCellMergeOption aMerge(0, nMergeStart, 0, nMergeEnd);
    aMerge.maTabs.insert(0);
    pDocShell->GetDocFunc().MergeCells(aMerge, false, true, true);
    rDocument.ApplyAttr(0, nMergeStart, 0,
                        SvxVerJustifyItem(SvxCellVerJustify::Center, ATTR_VER_JUSTIFY));
    Scheduler::ProcessEventsToIdle();

    requestVectorPrimitives(pModelObj, sheetPart(pModelObj, 0) + "&mode=-1&blocks=0:0");

    // The text is centred in the merged area, so a taller row inside it moves the text.
    // The paint starts at the changed row, the way an adjusted row height reports it.
    const SCROW nChangedRow = nBlockRows + 2;
    rDocument.SetRowHeight(nChangedRow, 0, 2000);
    pDocShell->PostPaint(ScRange(0, nChangedRow, 0, rDocument.MaxCol(), rDocument.MaxRow(), 0),
                         PaintPartFlags::Grid | PaintPartFlags::Left);
    Scheduler::ProcessEventsToIdle();

    tools::JsonWriter aPushWriter;
    pModelObj->pushVectorPrimitivesDelta(aPushWriter, partIdOf(pModelObj, 0),
                                         sc::VectorContent::constCellPositionsMode);
    const boost::property_tree::ptree aDelta = parseJson(aPushWriter.finishAndGetAsOString());
    CPPUNIT_ASSERT(cellTextAt(aDelta, 0, nMergeStart));
}

CPPUNIT_TEST_FIXTURE(ScTiledRenderingTest, testVectorCellTextKeepsAutomaticFontColor)
{
    // Every view draws the same content, and an automatic font color is chosen against the
    // document color of a view. So the text keeps the color automatic and names the fill of its
    // cell, and each client chooses black or white for its own view.
    ScModelObj* pModelObj = createDoc("empty.ods");
    ScDocShell* pDocShell = dynamic_cast<ScDocShell*>(pModelObj->GetEmbeddedObject());
    CPPUNIT_ASSERT(pDocShell);
    ScDocument& rDocument = pDocShell->GetDocument();
    setCellString(*pDocShell, 0, 0, u"Auto"_ustr);
    setCellString(*pDocShell, 0, 1, u"Dark"_ustr);
    setCellString(*pDocShell, 0, 2, u"Red"_ustr);
    ScPatternAttr aFilled(rDocument.getCellAttributeHelper());
    aFilled.ItemSetPut(SvxBrushItem(Color(0x000080), ATTR_BACKGROUND));
    rDocument.ApplyPatternAreaTab(0, 1, 0, 1, 0, aFilled);
    ScPatternAttr aRed(rDocument.getCellAttributeHelper());
    aRed.ItemSetPut(SvxColorItem(COL_LIGHTRED, ATTR_FONT_COLOR));
    rDocument.ApplyPatternAreaTab(0, 2, 0, 2, 0, aRed);

    const boost::property_tree::ptree aResponse
        = requestVectorPrimitives(pModelObj, sheetPart(pModelObj, 0) + "&mode=-1&blocks=0:0");
    auto fontColorOf = [&aResponse](const boost::property_tree::ptree& rPortion)
    {
        return aResponse.get_child("textStyles")
            .get_child(rPortion.get<std::string>("style"))
            .get<std::string>("fontcolor");
    };
    for (const auto& rText : cellTexts(aResponse))
    {
        const boost::property_tree::ptree& rPortion = rText.get_child("children").front().second;
        const auto oBackdrop = rPortion.get_optional<std::string>("backdrop");
        switch (rText.get<int>("row"))
        {
            case 0:
                CPPUNIT_ASSERT_EQUAL(std::string("auto"), fontColorOf(rPortion));
                CPPUNIT_ASSERT(!oBackdrop);
                break;
            case 1:
                CPPUNIT_ASSERT_EQUAL(std::string("auto"), fontColorOf(rPortion));
                CPPUNIT_ASSERT_EQUAL(std::string("#000080"), oBackdrop.value_or(""));
                break;
            case 2:
                CPPUNIT_ASSERT_EQUAL(std::string("#ff0000"), fontColorOf(rPortion));
                break;
        }
    }
    CPPUNIT_ASSERT_EQUAL(size_t(3), cellTexts(aResponse).size());
}

CPPUNIT_TEST_FIXTURE(ScTiledRenderingTest, testVectorCellPositionsFill)
{
    // The fill of B2 runs from the start of column B to the start of column C, and from the start
    // of row 2 to the start of row 3.
    ScModelObj* pModelObj = createDoc("empty.ods");
    ScDocShell* pDocShell = dynamic_cast<ScDocShell*>(pModelObj->GetEmbeddedObject());
    CPPUNIT_ASSERT(pDocShell);
    ScDocument& rDocument = pDocShell->GetDocument();
    ScPatternAttr aPattern(rDocument.getCellAttributeHelper());
    aPattern.ItemSetPut(SvxBrushItem(COL_LIGHTRED, ATTR_BACKGROUND));
    rDocument.ApplyPatternAreaTab(1, 1, 1, 1, 0, aPattern);
    pDocShell->PostPaintGridAll();
    Scheduler::ProcessEventsToIdle();

    const boost::property_tree::ptree aResponse
        = requestVectorPrimitives(pModelObj, sheetPart(pModelObj, 0) + "&mode=-1&blocks=0:0");
    std::optional<boost::property_tree::ptree> oFill;
    for (const auto& rRow : blockRows(aResponse))
    {
        if (rRow.get<int>("row") != 1)
            continue;
        if (auto oBackground = rRow.get_child_optional("content.layers.background"))
            oFill = oBackground->begin()->second;
    }
    CPPUNIT_ASSERT(oFill);
    CPPUNIT_ASSERT_EQUAL(std::string("M1:0,1:0L2:0,1:0L2:0,2:0L1:0,2:0Z"),
                         oFill->get<std::string>("path"));

    // The bounds are positions too.
    const auto& rBounds = oFill->get_child("bounds");
    auto aEdge = rBounds.begin();
    const std::pair<int, double> aLeft = cellPosition(aEdge->second);
    CPPUNIT_ASSERT_EQUAL(1, aLeft.first);
    CPPUNIT_ASSERT_EQUAL(0.0, aLeft.second);
    ++aEdge;
    const std::pair<int, double> aTop = cellPosition(aEdge->second);
    CPPUNIT_ASSERT_EQUAL(1, aTop.first);
    CPPUNIT_ASSERT_EQUAL(0.0, aTop.second);
}

CPPUNIT_TEST_FIXTURE(ScTiledRenderingTest, testVectorRotatedCellFillLeans)
{
    // The fill of a cell with rotated text leans with the text, as the tile painter draws it:
    // standing on the bottom of the cell, its top edge moves sideways by the slant of the text.
    ScModelObj* pModelObj = createDoc("empty.ods");
    ScDocShell* pDocShell = dynamic_cast<ScDocShell*>(pModelObj->GetEmbeddedObject());
    CPPUNIT_ASSERT(pDocShell);
    ScDocument& rDocument = pDocShell->GetDocument();
    setCellString(*pDocShell, 1, 1, u"Rotated"_ustr);
    ScPatternAttr aPattern(rDocument.getCellAttributeHelper());
    aPattern.ItemSetPut(SvxBrushItem(COL_LIGHTRED, ATTR_BACKGROUND));
    aPattern.ItemSetPut(ScRotateValueItem(Degree100(4500)));
    aPattern.ItemSetPut(SvxRotateModeItem(SVX_ROTATE_MODE_BOTTOM, ATTR_ROTATE_MODE));
    applyToCell(*pDocShell, 1, 1, aPattern);

    const boost::property_tree::ptree aResponse
        = requestVectorPrimitives(pModelObj, sheetPart(pModelObj, 0) + "&mode=-1&blocks=0:0");
    std::vector<std::string> aPaths;
    for (const auto& rRow : blockRows(aResponse))
    {
        if (rRow.get<int>("row") != 1)
            continue;
        if (auto oBackground = rRow.get_child_optional("content.layers.background"))
        {
            for (const auto& rFill : *oBackground)
                aPaths.push_back(rFill.second.get<std::string>("path", std::string()));
        }
    }
    // The neighbor to the left has no fill, so only the leaning fill is there.
    CPPUNIT_ASSERT_EQUAL(size_t(1), aPaths.size());

    // The path starts at the top-left corner and ends at the bottom-left one: the top one is
    // further right in column B, the bottom one at the start of column B.
    const std::string& rPath = aPaths[0];
    const std::string aTopLeft = rPath.substr(1, rPath.find(',') - 1);
    const size_t nLastLine = rPath.rfind('L');
    const std::string aBottomLeft
        = rPath.substr(nLastLine + 1, rPath.find(',', nLastLine) - nLastLine - 1);
    CPPUNIT_ASSERT_EQUAL(std::string("1:0"), aBottomLeft);
    CPPUNIT_ASSERT_EQUAL(std::string("1:"), aTopLeft.substr(0, 2));
    CPPUNIT_ASSERT_GREATER(0.0, std::stod(aTopLeft.substr(2)));
}

CPPUNIT_TEST_FIXTURE(ScTiledRenderingTest, testVector3DSceneIsOneObject)
{
    // A 3D scene draws its 3D objects itself, so it is one drawing object, and a change of one of
    // its 3D objects writes the scene again.
    ScModelObj* pModelObj = createDoc("empty.ods");
    ScDocShell* pDocShell = dynamic_cast<ScDocShell*>(pModelObj->GetEmbeddedObject());
    CPPUNIT_ASSERT(pDocShell);
    pDocShell->GetDocument().InitDrawLayer(pDocShell);

    cpo::uno::Reference<com::sun::star::lang::XMultiServiceFactory> xFactory(
        mxComponent, cpo::uno::UNO_QUERY_THROW);
    cpo::uno::Reference<com::sun::star::drawing::XDrawPagesSupplier> xPagesSupplier(
        xFactory, cpo::uno::UNO_QUERY_THROW);
    cpo::uno::Reference<com::sun::star::drawing::XDrawPage> xPage(
        xPagesSupplier->getDrawPages()->getDrawPageByIndex(0), cpo::uno::UNO_SET_THROW);
    cpo::uno::Reference<com::sun::star::drawing::XShape> xScene(
        xFactory->createInstance(u"com.sun.star.drawing.Shape3DSceneObject"_ustr),
        cpo::uno::UNO_QUERY_THROW);
    xPage->add(xScene);
    xScene->setPosition(com::sun::star::awt::Point(1000, 1000));
    xScene->setSize(com::sun::star::awt::Size(3000, 3000));
    cpo::uno::Reference<com::sun::star::drawing::XShape> xCube(
        xFactory->createInstance(u"com.sun.star.drawing.Shape3DCubeObject"_ustr),
        cpo::uno::UNO_QUERY_THROW);
    cpo::uno::Reference<com::sun::star::drawing::XShapes> xSceneShapes(xScene,
                                                                      cpo::uno::UNO_QUERY_THROW);
    xSceneShapes->add(xCube);
    Scheduler::ProcessEventsToIdle();

    const SdrObject* pScene = SdrObject::getSdrObjectFromXShape(xScene);
    const SdrObject* pCube = SdrObject::getSdrObjectFromXShape(xCube);
    CPPUNIT_ASSERT(pScene);
    CPPUNIT_ASSERT(pCube);

    const boost::property_tree::ptree aFirst
        = requestVectorPrimitives(pModelObj, sheetPart(pModelObj, 0) + "&mode=-1&blocks=0:0");
    CPPUNIT_ASSERT(drawingEntry(aFirst, pScene->GetUniqueID()));
    CPPUNIT_ASSERT(!drawingEntry(aFirst, pCube->GetUniqueID()));

    // A new color of the cube is a change of the scene.
    const std::string aEpoch = aFirst.get<std::string>("epoch");
    const sal_Int64 nVersion = blockVersion(aFirst);
    cpo::uno::Reference<com::sun::star::beans::XPropertySet> xCubeProperties(
        xCube, cpo::uno::UNO_QUERY_THROW);
    xCubeProperties->setPropertyValue(u"FillColor"_ustr, cpo::uno::Any(sal_Int32(0x00ff00)));
    Scheduler::ProcessEventsToIdle();

    const boost::property_tree::ptree aSecond
        = requestVectorPrimitives(pModelObj, sheetPart(pModelObj, 0) + "&mode=-1&epoch=" + aEpoch
                                                 + "&blocks=0:0:" + std::to_string(nVersion));
    CPPUNIT_ASSERT(drawingEntry(aSecond, pScene->GetUniqueID()));
    CPPUNIT_ASSERT(!drawingEntry(aSecond, pCube->GetUniqueID()));
}

CPPUNIT_TEST_FIXTURE(ScTiledRenderingTest, testVectorCellPositionsTextOrigin)
{
    // The text of D2 starts in column D, a margin from its left edge, and on its baseline in row 2.
    ScModelObj* pModelObj = createDoc("empty.ods");
    ScDocShell* pDocShell = dynamic_cast<ScDocShell*>(pModelObj->GetEmbeddedObject());
    CPPUNIT_ASSERT(pDocShell);
    setCellString(*pDocShell, 3, 1, u"Hello"_ustr);
    Scheduler::ProcessEventsToIdle();

    const auto oText = cellTextAt(
        requestVectorPrimitives(pModelObj, sheetPart(pModelObj, 0) + "&mode=-1&blocks=0:0"), 3, 1);
    CPPUNIT_ASSERT(oText);
    const boost::property_tree::ptree& rPortion = oText->get_child("children").begin()->second;
    const auto [nColumn, fX] = cellPosition(rPortion.get_child("x"));
    const auto [nRow, fY] = cellPosition(rPortion.get_child("y"));
    CPPUNIT_ASSERT_EQUAL(3, nColumn);
    CPPUNIT_ASSERT_EQUAL(1, nRow);
    const ScDocument& rDocument = pDocShell->GetDocument();
    CPPUNIT_ASSERT_GREATER(0.0, fX);
    CPPUNIT_ASSERT_LESS(double(rDocument.GetColWidth(3, 0)), fX);
    CPPUNIT_ASSERT_GREATER(0.0, fY);
    CPPUNIT_ASSERT_LESS(double(rDocument.GetRowHeight(1, 0)), fY);
}

CPPUNIT_TEST_FIXTURE(ScTiledRenderingTest, testVectorCellPositionsClipOutsideTheSheet)
{
    // A text cut off at its right neighbor is clipped only across, so its clip reaches far above
    // and below the sheet. Those edges are positions in the first and the last row too, so the
    // browser places every edge from the cells.
    ScModelObj* pModelObj = createDoc("empty.ods");
    ScDocShell* pDocShell = dynamic_cast<ScDocShell*>(pModelObj->GetEmbeddedObject());
    CPPUNIT_ASSERT(pDocShell);
    setCellString(*pDocShell, 0, 2, u"A text much longer than its cell"_ustr);
    setCellString(*pDocShell, 1, 2, u"Next"_ustr);
    Scheduler::ProcessEventsToIdle();

    const auto oText = cellTextAt(
        requestVectorPrimitives(pModelObj, sheetPart(pModelObj, 0) + "&mode=-1&blocks=0:0"), 0, 2);
    CPPUNIT_ASSERT(oText);
    // Across, the clip ends in the cell, before the room for the arrow that marks the cut.
    const boost::property_tree::ptree& rClip = oText->get_child("clip");
    CPPUNIT_ASSERT_EQUAL(0, cellPosition(rClip.get_child("right")).first);
    const auto [nTop, fTop] = cellPosition(rClip.get_child("y"));
    CPPUNIT_ASSERT_EQUAL(0, nTop);
    CPPUNIT_ASSERT(fTop < 0);
    const auto [nBottom, fBottom] = cellPosition(rClip.get_child("bottom"));
    CPPUNIT_ASSERT_EQUAL(int(pDocShell->GetDocument().MaxRow()), nBottom);
    CPPUNIT_ASSERT(fBottom > 0);
}

CPPUNIT_TEST_FIXTURE(ScTiledRenderingTest, testVectorCompletedCellEditIsPushedAgain)
{
    // A text typed into a cell is completed from its column: the first character shows the whole
    // text with the completion selected, and the next character replaces the selection and is
    // completed again. The edit then reads as before and only the selection moved. A client shows
    // what it typed until the engine answers, so the edit is pushed again all the same.
    ScModelObj* pModelObj = createDoc("empty.ods");
    ScDocShell* pDocShell = dynamic_cast<ScDocShell*>(pModelObj->GetEmbeddedObject());
    CPPUNIT_ASSERT(pDocShell);
    ScTabViewShell* pView = dynamic_cast<ScTabViewShell*>(SfxViewShell::Current());
    CPPUNIT_ASSERT(pView);
    setCellString(*pDocShell, 1, 3, u"Teszt asztal v"_ustr);
    requestVectorPrimitives(pModelObj, sheetPart(pModelObj, 0) + "&mode=-1&blocks=0:0");

    typeCharsInCell("T", 1, 5, pView, pModelObj, /*bInEdit*/ false, /*bCommit*/ false);
    ScViewData& rViewData = pView->GetViewData();
    EditView* pEditView = rViewData.GetEditView(rViewData.GetEditActivePart());
    CPPUNIT_ASSERT(pEditView);
    CPPUNIT_ASSERT_EQUAL(u"Teszt asztal v"_ustr, pEditView->getEditEngine().GetText());
    {
        tools::JsonWriter aPushWriter;
        pModelObj->pushVectorPrimitivesDelta(aPushWriter, partIdOf(pModelObj, 0),
                                             sc::VectorContent::constCellPositionsMode);
        CPPUNIT_ASSERT(
            parseJson(aPushWriter.finishAndGetAsOString()).get_child_optional("textEdits"));
    }

    typeCharsInCell("e", 1, 5, pView, pModelObj, /*bInEdit*/ true, /*bCommit*/ false);
    CPPUNIT_ASSERT_EQUAL(u"Teszt asztal v"_ustr, pEditView->getEditEngine().GetText());
    tools::JsonWriter aPushWriter;
    pModelObj->pushVectorPrimitivesDelta(aPushWriter, partIdOf(pModelObj, 0),
                                         sc::VectorContent::constCellPositionsMode);
    const OString aPush = aPushWriter.finishAndGetAsOString();
    CPPUNIT_ASSERT(aPush != tools::JsonWriter::EMPTY_DOCUMENT);
    CPPUNIT_ASSERT(parseJson(aPush).get_child_optional("textEdits"));
}

CPPUNIT_TEST_FIXTURE(ScTiledRenderingTest, testVectorAsianVerticalCellIsVertical)
{
    // An Asian vertical cell is laid out top to bottom like in the window, where the ideographs
    // stand upright and the Latin letters lie on their side. It was laid out one character per
    // line instead, all of them upright, like a stacked cell that is not Asian.
    ScModelObj* pModelObj = createDoc("empty.ods");
    ScDocShell* pDocShell = dynamic_cast<ScDocShell*>(pModelObj->GetEmbeddedObject());
    CPPUNIT_ASSERT(pDocShell);
    ScDocument& rDocument = pDocShell->GetDocument();
    setCellString(*pDocShell, 1, 1, u"日本ABC"_ustr);
    setCellString(*pDocShell, 2, 1, u"日本ABC"_ustr);
    ScPatternAttr aStacked(rDocument.getCellAttributeHelper());
    aStacked.ItemSetPut(ScVerticalStackCell(true));
    applyToCell(*pDocShell, 2, 1, aStacked);
    aStacked.ItemSetPut(SfxBoolItem(ATTR_VERTICAL_ASIAN, true));
    applyToCell(*pDocShell, 1, 1, aStacked);

    const boost::property_tree::ptree aResponse
        = requestVectorPrimitives(pModelObj, sheetPart(pModelObj, 0) + "&mode=-1&blocks=0:0");

    // The characters of the cell that a text portion lists as upright, in their order.
    auto aUprightOf = [&aResponse](int nColumn) {
        const auto oText = cellTextAt(aResponse, nColumn, 1);
        CPPUNIT_ASSERT(oText);
        OUString aUpright;
        std::function<void(const boost::property_tree::ptree&)> aWalk
            = [&](const boost::property_tree::ptree& rNode) {
                  const std::string aType = rNode.get<std::string>("type", "");
                  if (aType == "textSimplePortion" || aType == "textDecoratedPortion")
                  {
                      const OUString aText = OUString::fromUtf8(rNode.get<std::string>("text"));
                      const sal_Int32 nPosition = rNode.get<sal_Int32>("textPosition", 0);
                      const OUString aVisible = aText.copy(
                          nPosition,
                          rNode.get<sal_Int32>("textLength", aText.getLength() - nPosition));
                      if (const auto oRanges = rNode.get_child_optional("upright"))
                      {
                          for (const auto& rRange : *oRanges)
                          {
                              std::vector<sal_Int32> aEnds;
                              for (const auto& rEnd : rRange.second)
                                  aEnds.push_back(rEnd.second.get_value<sal_Int32>());
                              CPPUNIT_ASSERT_EQUAL(size_t(2), aEnds.size());
                              aUpright += aVisible.subView(aEnds[0], aEnds[1] - aEnds[0]);
                          }
                      }
                  }
                  for (const auto& rChild : rNode)
                      aWalk(rChild.second);
              };
        aWalk(*oText);
        return aUpright;
    };

    CPPUNIT_ASSERT_EQUAL(u"日本"_ustr, aUprightOf(1));
    // A stacked cell that is not Asian still has one character per line, and no vertical text.
    CPPUNIT_ASSERT_EQUAL(OUString(), aUprightOf(2));
}

CPPUNIT_TEST_FIXTURE(ScTiledRenderingTest, testVectorAsianVerticalCellEditIsInItsCell)
{
    // The edit of an Asian vertical cell starts at the top-right corner of its output area, and
    // its columns go to the left. It was placed from the top-left corner like text across, so its
    // text was drawn left of the cell, and in the first column under the row headers.
    ScModelObj* pModelObj = createDoc("empty.ods");
    ScDocShell* pDocShell = dynamic_cast<ScDocShell*>(pModelObj->GetEmbeddedObject());
    CPPUNIT_ASSERT(pDocShell);
    ScTabViewShell* pView = dynamic_cast<ScTabViewShell*>(SfxViewShell::Current());
    CPPUNIT_ASSERT(pView);
    ScDocument& rDocument = pDocShell->GetDocument();
    ScPatternAttr aPattern(rDocument.getCellAttributeHelper());
    aPattern.ItemSetPut(ScVerticalStackCell(true));
    aPattern.ItemSetPut(SfxBoolItem(ATTR_VERTICAL_ASIAN, true));
    applyToCell(*pDocShell, 1, 5, aPattern);
    requestVectorPrimitives(pModelObj, sheetPart(pModelObj, 0) + "&mode=-1&blocks=0:0");

    typeCharsInCell("ab", 1, 5, pView, pModelObj, /*bInEdit*/ false, /*bCommit*/ false);
    tools::JsonWriter aPushWriter;
    pModelObj->pushVectorPrimitivesDelta(aPushWriter, partIdOf(pModelObj, 0),
                                         sc::VectorContent::constCellPositionsMode);
    const boost::property_tree::ptree aPush = parseJson(aPushWriter.finishAndGetAsOString());
    const auto oEdits = aPush.get_child_optional("textEdits");
    CPPUNIT_ASSERT(oEdits);
    CPPUNIT_ASSERT_EQUAL(size_t(1), oEdits->size());
    const boost::property_tree::ptree& rEdit = oEdits->front().second;

    // The edit is in twips from the corner of its cell: a transformation that places the text of
    // the engine, and the runs of that text, each with the start of its baseline.
    auto aMatrixOf = [](const boost::property_tree::ptree& rNode) {
        std::vector<double> aValues;
        for (const auto& rValue : rNode.get_child("matrix"))
            aValues.push_back(rValue.second.get_value<double>());
        CPPUNIT_ASSERT_EQUAL(size_t(6), aValues.size());
        return aValues;
    };
    const boost::property_tree::ptree& rPlaced = rEdit.get_child("primitives").front().second;
    CPPUNIT_ASSERT_EQUAL(std::string("transform"), rPlaced.get<std::string>("type"));
    const std::vector<double> aPlace = aMatrixOf(rPlaced);
    std::vector<boost::property_tree::ptree> aRuns;
    std::function<void(const boost::property_tree::ptree&)> aCollect
        = [&](const boost::property_tree::ptree& rNode) {
              const std::string aType = rNode.get<std::string>("type", "");
              if (aType == "textSimplePortion" || aType == "textDecoratedPortion")
                  aRuns.push_back(rNode);
              for (const auto& rChild : rNode)
                  aCollect(rChild.second);
          };
    aCollect(rPlaced.get_child("children"));
    CPPUNIT_ASSERT(!aRuns.empty());

    const double fCellWidth = rDocument.GetColWidth(1, 0);
    for (const boost::property_tree::ptree& rRun : aRuns)
    {
        const std::vector<double> aRun = aMatrixOf(rRun);
        const double fX = aPlace[0] * aRun[4] + aPlace[2] * aRun[5] + aPlace[4];
        CPPUNIT_ASSERT_GREATER(0.0, fX);
        CPPUNIT_ASSERT_LESS(fCellWidth, fX);
    }
}

CPPUNIT_TEST_FIXTURE(ScTiledRenderingTest, testVectorStackedCellTakesItsAlignment)
{
    // Stacked text stands as a whole at the left, in the middle or at the right of its cell, as
    // the cell is aligned, like in the window. It stood in the middle of every cell.
    ScModelObj* pModelObj = createDoc("empty.ods");
    ScDocShell* pDocShell = dynamic_cast<ScDocShell*>(pModelObj->GetEmbeddedObject());
    CPPUNIT_ASSERT(pDocShell);
    ScDocument& rDocument = pDocShell->GetDocument();
    const SvxCellHorJustify aJustify[]
        = { SvxCellHorJustify::Left, SvxCellHorJustify::Center, SvxCellHorJustify::Right };
    for (SCCOL nColumn = 1; nColumn <= 3; ++nColumn)
    {
        setColumnWidth(*pDocShell, nColumn, 3000);
        setCellString(*pDocShell, nColumn, 1, u"ABC"_ustr);
        ScPatternAttr aPattern(rDocument.getCellAttributeHelper());
        aPattern.ItemSetPut(ScVerticalStackCell(true));
        aPattern.ItemSetPut(SvxHorJustifyItem(aJustify[nColumn - 1], ATTR_HOR_JUSTIFY));
        applyToCell(*pDocShell, nColumn, 1, aPattern);
    }

    const boost::property_tree::ptree aResponse
        = requestVectorPrimitives(pModelObj, sheetPart(pModelObj, 0) + "&mode=-1&blocks=0:0");
    // Where the first line of the cell starts, in twips from the start of its column.
    auto aStartOf = [&aResponse](int nColumn) {
        const auto oText = cellTextAt(aResponse, nColumn, 1);
        CPPUNIT_ASSERT(oText);
        std::optional<boost::property_tree::ptree> oStart;
        std::function<void(const boost::property_tree::ptree&)> aFind
            = [&](const boost::property_tree::ptree& rNode) {
                  if (!oStart && rNode.get<std::string>("type", "") == "textSimplePortion")
                      if (const auto oX = rNode.get_child_optional("x"))
                          oStart = *oX;
                  for (const auto& rChild : rNode)
                      aFind(rChild.second);
              };
        aFind(*oText);
        CPPUNIT_ASSERT(oStart);
        const auto [nCellColumn, fOffset] = cellPosition(*oStart);
        CPPUNIT_ASSERT_EQUAL(nColumn, nCellColumn);
        return fOffset;
    };

    CPPUNIT_ASSERT_LESS(1000.0, aStartOf(1));
    CPPUNIT_ASSERT_GREATER(1000.0, aStartOf(2));
    CPPUNIT_ASSERT_LESS(2000.0, aStartOf(2));
    CPPUNIT_ASSERT_GREATER(2000.0, aStartOf(3));
}

CPPUNIT_TEST_FIXTURE(ScTiledRenderingTest, testVectorTurnedCellTextTakesItsVerticalAlignment)
{
    // The lines of text turned by 90 degrees run up the cell, so the vertical alignment of the cell
    // aligns each line along it, as in the window: a short last line starts at the top of a cell
    // aligned to the top, and at the bottom of one aligned to the bottom. Every cell aligned its
    // lines by the horizontal alignment instead.
    ScModelObj* pModelObj = createDoc("empty.ods");
    ScDocShell* pDocShell = dynamic_cast<ScDocShell*>(pModelObj->GetEmbeddedObject());
    CPPUNIT_ASSERT(pDocShell);
    ScDocument& rDocument = pDocShell->GetDocument();
    rDocument.SetRowHeight(1, 0, 1500);
    rDocument.SetManualHeight(1, 1, 0, true);
    const SvxCellVerJustify aJustify[]
        = { SvxCellVerJustify::Top, SvxCellVerJustify::Center, SvxCellVerJustify::Bottom };
    for (SCCOL nColumn = 1; nColumn <= 3; ++nColumn)
    {
        setCellString(*pDocShell, nColumn, 1,
                      u"A long header text that wraps onto a shorter line"_ustr);
        ScPatternAttr aPattern(rDocument.getCellAttributeHelper());
        aPattern.ItemSetPut(ScRotateValueItem(Degree100(9000)));
        aPattern.ItemSetPut(ScLineBreakCell(true));
        aPattern.ItemSetPut(SvxVerJustifyItem(aJustify[nColumn - 1], ATTR_VER_JUSTIFY));
        applyToCell(*pDocShell, nColumn, 1, aPattern);
    }

    const boost::property_tree::ptree aResponse
        = requestVectorPrimitives(pModelObj, sheetPart(pModelObj, 0) + "&mode=-1&blocks=0:0");
    // Where the last line starts along its line, in the coordinates of the turned text.
    auto aLastLineStartOf = [&aResponse](int nColumn) {
        const auto oText = cellTextAt(aResponse, nColumn, 1);
        CPPUNIT_ASSERT(oText);
        std::optional<double> oStart;
        std::function<void(const boost::property_tree::ptree&)> aFind
            = [&](const boost::property_tree::ptree& rNode) {
                  if (rNode.get<std::string>("type", "") == "textSimplePortion")
                      oStart = rNode.get<double>("x");
                  for (const auto& rChild : rNode)
                      aFind(rChild.second);
              };
        aFind(*oText);
        CPPUNIT_ASSERT(oStart);
        return *oStart;
    };

    // Text turned up the cell reads from the bottom: its line ends at the top of a cell aligned to
    // the top, and starts at the bottom of one aligned to the bottom.
    const double fTop = aLastLineStartOf(1);
    const double fCenter = aLastLineStartOf(2);
    const double fBottom = aLastLineStartOf(3);
    CPPUNIT_ASSERT_GREATER(fCenter, fTop);
    CPPUNIT_ASSERT_GREATER(fBottom, fCenter);
}

CPPUNIT_TEST_FIXTURE(ScTiledRenderingTest, testVectorWrappedLineTooHighStaysAtTheBottom)
{
    // A single wrapped line that is too high for its cell stays at the bottom of the cell, as in
    // the window, where only several lines that are clearly too high start at the top. It started
    // at the top.
    ScModelObj* pModelObj = createDoc("empty.ods");
    ScDocShell* pDocShell = dynamic_cast<ScDocShell*>(pModelObj->GetEmbeddedObject());
    CPPUNIT_ASSERT(pDocShell);
    ScDocument& rDocument = pDocShell->GetDocument();
    rDocument.SetRowHeight(1, 0, 300);
    rDocument.SetManualHeight(1, 1, 0, true);
    setCellString(*pDocShell, 1, 1, u"Big"_ustr);
    ScPatternAttr aPattern(rDocument.getCellAttributeHelper());
    aPattern.ItemSetPut(ScLineBreakCell(true));
    aPattern.ItemSetPut(SvxFontHeightItem(400, 100, ATTR_FONT_HEIGHT));
    applyToCell(*pDocShell, 1, 1, aPattern);

    const boost::property_tree::ptree aResponse
        = requestVectorPrimitives(pModelObj, sheetPart(pModelObj, 0) + "&mode=-1&blocks=0:0");
    const auto oText = cellTextAt(aResponse, 1, 1);
    CPPUNIT_ASSERT(oText);
    std::vector<boost::property_tree::ptree> aBounds;
    collectNamed(*oText, "bounds", aBounds);
    CPPUNIT_ASSERT_EQUAL(size_t(1), aBounds.size());
    // The bounds are the left, top, right and bottom of the paragraph. Its top sticks out of the
    // cell, so it is in the row above.
    const auto aTop = std::next(aBounds[0].begin());
    CPPUNIT_ASSERT_EQUAL(0, cellPosition(aTop->second).first);
}

CPPUNIT_TEST_FIXTURE(ScTiledRenderingTest, testVectorWrappedTextTooHighGetsClipArrow)
{
    // Wrapped text of several lines that is clearly too high for its cell gets the arrow at the
    // right edge, as on tiles, where it shows that the text goes on below. A single line that is
    // too high does not. Neither had an arrow.
    ScModelObj* pModelObj = createDoc("empty.ods");
    ScDocShell* pDocShell = dynamic_cast<ScDocShell*>(pModelObj->GetEmbeddedObject());
    CPPUNIT_ASSERT(pDocShell);
    ScDocument& rDocument = pDocShell->GetDocument();
    setColumnWidth(*pDocShell, 1, 1700);
    rDocument.SetRowHeightRange(1, 3, 0, 300);
    rDocument.SetManualHeight(1, 3, 0, true);
    setCellString(*pDocShell, 1, 1, u"First line second line third line fourth line"_ustr);
    setCellString(*pDocShell, 1, 3, u"Big"_ustr);
    ScPatternAttr aWrap(rDocument.getCellAttributeHelper());
    aWrap.ItemSetPut(ScLineBreakCell(true));
    applyToCell(*pDocShell, 1, 1, aWrap);
    aWrap.ItemSetPut(SvxFontHeightItem(400, 100, ATTR_FONT_HEIGHT));
    applyToCell(*pDocShell, 1, 3, aWrap);

    const boost::property_tree::ptree aResponse
        = requestVectorPrimitives(pModelObj, sheetPart(pModelObj, 0) + "&mode=-1&blocks=0:0");
    CPPUNIT_ASSERT(hasCellMark(aResponse, "clipRight", 1, 1));
    CPPUNIT_ASSERT(!hasCellMark(aResponse, "clipRight", 1, 3));
}

CPPUNIT_TEST_FIXTURE(ScTiledRenderingTest, testVectorWrappedTextIsHyphenated)
{
    // Wrapped text of a cell that asks for hyphenation breaks a long word with a hyphen, as in
    // ScOutputData. The engine of the cell builder had no hyphenator, so it broke the word
    // anywhere.
    cpo::uno::Reference<css::linguistic2::XHyphenator> xHyphenator = LinguMgr::GetHyphenator();
    if (!xHyphenator->hasLocale(css::lang::Locale(u"en"_ustr, u"US"_ustr, OUString())))
        return;

    ScModelObj* pModelObj = createDoc("empty.ods");
    ScDocShell* pDocShell = dynamic_cast<ScDocShell*>(pModelObj->GetEmbeddedObject());
    CPPUNIT_ASSERT(pDocShell);
    ScDocument& rDocument = pDocShell->GetDocument();
    rDocument.SetColWidth(1, 0, 1000);
    setCellString(*pDocShell, 1, 1, u"The internationalization of characteristically words"_ustr);
    ScPatternAttr aPattern(rDocument.getCellAttributeHelper());
    aPattern.ItemSetPut(ScLineBreakCell(true));
    aPattern.ItemSetPut(ScHyphenateCell(true));
    aPattern.ItemSetPut(SvxLanguageItem(LANGUAGE_ENGLISH_US, ATTR_FONT_LANGUAGE));
    applyToCell(*pDocShell, 1, 1, aPattern);

    const boost::property_tree::ptree aResponse
        = requestVectorPrimitives(pModelObj, sheetPart(pModelObj, 0) + "&mode=-1&blocks=0:0");
    const auto oText = cellTextAt(aResponse, 1, 1);
    CPPUNIT_ASSERT(oText);
    // The engine draws the hyphen at the end of a line as a portion of its own.
    bool bHyphen = false;
    std::function<void(const boost::property_tree::ptree&)> aFind
        = [&](const boost::property_tree::ptree& rNode) {
              const std::string aType = rNode.get<std::string>("type", "");
              if ((aType == "textSimplePortion" || aType == "textDecoratedPortion")
                  && rNode.get<std::string>("text") == "-")
                  bHyphen = true;
              for (const auto& rChild : rNode)
                  aFind(rChild.second);
          };
    aFind(*oText);
    CPPUNIT_ASSERT(bHyphen);
}

CPPUNIT_TEST_FIXTURE(ScTiledRenderingTest, testVectorRichTextAlignedToRepeatIsRepeated)
{
    // Rich text in a cell aligned to repeat is repeated across the cell as plain text, as in
    // ScOutputData. The cell builder drew it once.
    ScModelObj* pModelObj = createDoc("empty.ods");
    ScDocShell* pDocShell = dynamic_cast<ScDocShell*>(pModelObj->GetEmbeddedObject());
    CPPUNIT_ASSERT(pDocShell);
    ScDocument& rDocument = pDocShell->GetDocument();
    rDocument.SetColWidth(1, 0, 3000);
    ScFieldEditEngine& rEngine = rDocument.GetEditEngine();
    rEngine.SetTextCurrentDefaults(u"ab-"_ustr);
    SfxItemSet aBold(rEngine.GetEmptyItemSet());
    aBold.Put(SvxWeightItem(WEIGHT_BOLD, EE_CHAR_WEIGHT));
    rEngine.QuickSetAttribs(aBold, ESelection(0, 1, 0, 2));
    rDocument.SetEditText(ScAddress(1, 1, 0), rEngine.CreateTextObject());
    ScPatternAttr aPattern(rDocument.getCellAttributeHelper());
    aPattern.ItemSetPut(SvxHorJustifyItem(SvxCellHorJustify::Repeat, ATTR_HOR_JUSTIFY));
    applyToCell(*pDocShell, 1, 1, aPattern);

    const boost::property_tree::ptree aResponse
        = requestVectorPrimitives(pModelObj, sheetPart(pModelObj, 0) + "&mode=-1&blocks=0:0");
    const auto oText = cellTextAt(aResponse, 1, 1);
    CPPUNIT_ASSERT(oText);
    CPPUNIT_ASSERT(cellTextFlags(*oText).count("repeat"));
    bool bRepeated = false;
    std::function<void(const boost::property_tree::ptree&)> aFind
        = [&](const boost::property_tree::ptree& rNode) {
              const std::string aType = rNode.get<std::string>("type", "");
              if ((aType == "textSimplePortion" || aType == "textDecoratedPortion")
                  && rNode.get<std::string>("text").find("ab-ab-") != std::string::npos)
                  bRepeated = true;
              for (const auto& rChild : rNode)
                  aFind(rChild.second);
          };
    aFind(*oText);
    CPPUNIT_ASSERT(bRepeated);
}

CPPUNIT_TEST_FIXTURE(ScTiledRenderingTest, testVectorTurnedTextIsClippedToItsCell)
{
    // Text turned by 90 degrees that is longer than its row is cut at the cell, as in
    // ScOutputData, where it has a vertical orientation and no rotation. It counted as rotated
    // text, which is never cut, so it ran over the rows above.
    ScModelObj* pModelObj = createDoc("empty.ods");
    ScDocShell* pDocShell = dynamic_cast<ScDocShell*>(pModelObj->GetEmbeddedObject());
    CPPUNIT_ASSERT(pDocShell);
    ScDocument& rDocument = pDocShell->GetDocument();
    rDocument.SetRowHeight(1, 0, 600);
    rDocument.SetManualHeight(1, 1, 0, true);
    setCellString(*pDocShell, 1, 1, u"Turned text that does not fit"_ustr);
    ScPatternAttr aPattern(rDocument.getCellAttributeHelper());
    aPattern.ItemSetPut(ScRotateValueItem(Degree100(9000)));
    applyToCell(*pDocShell, 1, 1, aPattern);

    const boost::property_tree::ptree aResponse
        = requestVectorPrimitives(pModelObj, sheetPart(pModelObj, 0) + "&mode=-1&blocks=0:0");
    const auto oText = cellTextAt(aResponse, 1, 1);
    CPPUNIT_ASSERT(oText);
    CPPUNIT_ASSERT(cellTextFlags(*oText).count("clippedBottom"));
    CPPUNIT_ASSERT(oText->get_child_optional("clip"));
}

CPPUNIT_TEST_FIXTURE(ScTiledRenderingTest, testVectorWrappedLinkIsClippedToItsCell)
{
    // A link wider than its wrapped cell is broken over several lines, which the height of the
    // engine does not count. ScOutputData cuts such a cell at its edges, but the text seemed to
    // fit, so it ran over the rows below.
    ScModelObj* pModelObj = createDoc("empty.ods");
    ScDocShell* pDocShell = dynamic_cast<ScDocShell*>(pModelObj->GetEmbeddedObject());
    CPPUNIT_ASSERT(pDocShell);
    ScDocument& rDocument = pDocShell->GetDocument();
    rDocument.SetColWidth(1, 0, 1382);
    rDocument.SetRowHeight(1, 0, 3000);
    rDocument.SetManualHeight(1, 1, 0, true);
    ScFieldEditEngine& rEngine = rDocument.GetEditEngine();
    rEngine.SetTextCurrentDefaults(u"X and another Y"_ustr);
    const SvxURLField aLink(u"https://www.example.com/"_ustr, u"https://www.example.com/"_ustr,
                            SvxURLFormat::Repr);
    rEngine.QuickInsertField(SvxFieldItem(aLink, EE_FEATURE_FIELD), ESelection(0, 14, 0, 15));
    rEngine.QuickInsertField(SvxFieldItem(aLink, EE_FEATURE_FIELD), ESelection(0, 0, 0, 1));
    rDocument.SetEditText(ScAddress(1, 1, 0), rEngine.CreateTextObject());
    ScPatternAttr aPattern(rDocument.getCellAttributeHelper());
    aPattern.ItemSetPut(ScLineBreakCell(true));
    applyToCell(*pDocShell, 1, 1, aPattern);

    const boost::property_tree::ptree aResponse
        = requestVectorPrimitives(pModelObj, sheetPart(pModelObj, 0) + "&mode=-1&blocks=0:0");
    const auto oText = cellTextAt(aResponse, 1, 1);
    CPPUNIT_ASSERT(oText);
    // The engine height fits the cell, so the cut comes from the field alone.
    CPPUNIT_ASSERT(!cellTextFlags(*oText).count("clippedBottom"));
    // The clip ends at the bottom of the cell, where the next row starts.
    const auto [nBottom, fBottom] = cellPosition(oText->get_child("clip").get_child("bottom"));
    const double fBelowCellTop
        = double(rDocument.GetRowHeight(SCROW(1), SCROW(nBottom - 1), SCTAB(0))) + fBottom;
    CPPUNIT_ASSERT_DOUBLES_EQUAL(double(rDocument.GetRowHeight(1, 0)), fBelowCellTop, 1.0);
}

CPPUNIT_TEST_FIXTURE(ScTiledRenderingTest, testVectorTurnedTextShrinksToFit)
{
    // Text turned by 90 degrees in a cell that shrinks to fit shrinks until it fits the height of
    // the cell, as in ScOutputData.
    ScModelObj* pModelObj = createDoc("empty.ods");
    ScDocShell* pDocShell = dynamic_cast<ScDocShell*>(pModelObj->GetEmbeddedObject());
    CPPUNIT_ASSERT(pDocShell);
    ScDocument& rDocument = pDocShell->GetDocument();
    rDocument.SetRowHeight(1, 0, 600);
    rDocument.SetManualHeight(1, 1, 0, true);
    setCellString(*pDocShell, 1, 1, u"Shrink turned text"_ustr);
    ScPatternAttr aPattern(rDocument.getCellAttributeHelper());
    aPattern.ItemSetPut(ScRotateValueItem(Degree100(9000)));
    aPattern.ItemSetPut(ScShrinkToFitCell(true));
    applyToCell(*pDocShell, 1, 1, aPattern);

    const boost::property_tree::ptree aResponse
        = requestVectorPrimitives(pModelObj, sheetPart(pModelObj, 0) + "&mode=-1&blocks=0:0");
    const auto oText = cellTextAt(aResponse, 1, 1);
    CPPUNIT_ASSERT(oText);
    const std::set<std::string> aFlags = cellTextFlags(*oText);
    CPPUNIT_ASSERT(aFlags.count("shrink"));
    CPPUNIT_ASSERT(!aFlags.count("clippedBottom"));
}

CPPUNIT_TEST_FIXTURE(ScTiledRenderingTest, testVectorRotatedWrappedTextFitsTheCellHeight)
{
    // Wrapped text rotated by 45 degrees breaks into lines short enough that the turned text fits
    // the height of the cell, as in ScOutputData. It broke at the width of the cell, into a few
    // long lines that reached over the rows above.
    ScModelObj* pModelObj = createDoc("empty.ods");
    ScDocShell* pDocShell = dynamic_cast<ScDocShell*>(pModelObj->GetEmbeddedObject());
    CPPUNIT_ASSERT(pDocShell);
    ScDocument& rDocument = pDocShell->GetDocument();
    rDocument.SetColWidth(1, 0, 1584);
    rDocument.SetRowHeight(1, 0, 1296);
    rDocument.SetManualHeight(1, 1, 0, true);
    setCellString(*pDocShell, 1, 1, u"A long text that is rotated and wrapped in its cell"_ustr);
    ScPatternAttr aPattern(rDocument.getCellAttributeHelper());
    aPattern.ItemSetPut(ScRotateValueItem(Degree100(4500)));
    aPattern.ItemSetPut(ScLineBreakCell(true));
    applyToCell(*pDocShell, 1, 1, aPattern);

    const boost::property_tree::ptree aResponse
        = requestVectorPrimitives(pModelObj, sheetPart(pModelObj, 0) + "&mode=-1&blocks=0:0");
    const auto oText = cellTextAt(aResponse, 1, 1);
    CPPUNIT_ASSERT(oText);
    int nLines = 0;
    std::function<void(const boost::property_tree::ptree&)> aCount
        = [&](const boost::property_tree::ptree& rNode) {
              const std::string aType = rNode.get<std::string>("type", "");
              if (aType == "textSimplePortion" || aType == "textDecoratedPortion")
                  ++nLines;
              for (const auto& rChild : rNode)
                  aCount(rChild.second);
          };
    aCount(*oText);
    // The text takes 6 lines here, and 4 lines at the width of the cell.
    CPPUNIT_ASSERT_GREATER(4, nLines);
    // The text is cut at the top of its cell, as in ScOutputData.
    CPPUNIT_ASSERT(oText->get_child_optional("clip"));
}

CPPUNIT_TEST_FIXTURE(ScTiledRenderingTest, testVectorRotatedCellTextTakesItsAlignment)
{
    // Rotated text is centered in its cell by default and takes the alignment of the cell, as in
    // the window. It started at the left of every cell.
    ScModelObj* pModelObj = createDoc("empty.ods");
    ScDocShell* pDocShell = dynamic_cast<ScDocShell*>(pModelObj->GetEmbeddedObject());
    CPPUNIT_ASSERT(pDocShell);
    ScDocument& rDocument = pDocShell->GetDocument();
    const SvxCellHorJustify aJustify[] = { SvxCellHorJustify::Standard, SvxCellHorJustify::Left };
    for (SCCOL nColumn = 1; nColumn <= 2; ++nColumn)
    {
        setColumnWidth(*pDocShell, nColumn, 3000);
        setCellString(*pDocShell, nColumn, 1, u"lean"_ustr);
        ScPatternAttr aPattern(rDocument.getCellAttributeHelper());
        aPattern.ItemSetPut(ScRotateValueItem(Degree100(4500)));
        aPattern.ItemSetPut(SvxHorJustifyItem(aJustify[nColumn - 1], ATTR_HOR_JUSTIFY));
        applyToCell(*pDocShell, nColumn, 1, aPattern);
    }

    const boost::property_tree::ptree aResponse
        = requestVectorPrimitives(pModelObj, sheetPart(pModelObj, 0) + "&mode=-1&blocks=0:0");
    // Where the text starts, in twips from the start of its column: the place of the transform
    // that turns the text around its start.
    auto aStartOf = [&aResponse](int nColumn) {
        const auto oText = cellTextAt(aResponse, nColumn, 1);
        CPPUNIT_ASSERT(oText);
        // The clip of rotated text puts the transform in a mask.
        std::vector<boost::property_tree::ptree> aMatrices;
        collectNamed(*oText, "matrix", aMatrices);
        CPPUNIT_ASSERT_EQUAL(size_t(1), aMatrices.size());
        std::vector<boost::property_tree::ptree> aMatrix;
        for (const auto& rValue : aMatrices[0])
            aMatrix.push_back(rValue.second);
        CPPUNIT_ASSERT_EQUAL(size_t(6), aMatrix.size());
        const auto [nStartColumn, fOffset] = cellPosition(aMatrix[4]);
        CPPUNIT_ASSERT_EQUAL(nColumn, nStartColumn);
        return fOffset;
    };

    CPPUNIT_ASSERT_GREATER(1000.0, aStartOf(1));
    CPPUNIT_ASSERT_LESS(500.0, aStartOf(2));
}

CPPUNIT_TEST_FIXTURE(ScTiledRenderingTest, testVectorCellEditGrowsOutsideASmallWindow)
{
    // Painting a tile makes the window of the view as large as the document, which the cell editing
    // of a kit view counts on. A view served as vectors paints no tiles, so its window kept a small
    // size, and an edit in a cell outside it had no room: it wrapped at the width of its cell and
    // did not grow into the empty cells after it.
    comphelper::COKit::setCompatFlag(comphelper::COKit::Compat::scPrintTwipsMsgs);
    ScModelObj* pModelObj = createDoc("empty.ods");
    ScTabViewShell* pView = dynamic_cast<ScTabViewShell*>(SfxViewShell::Current());
    CPPUNIT_ASSERT(pView);
    requestVectorPrimitives(pModelObj, sheetPart(pModelObj, 0) + "&mode=-1&blocks=0:0");

    // Moving the cursor can extend the tiled area, which sizes the window too, so the window is
    // made small after it, as a session that never painted a tile leaves it. Then the zoom
    // changes: 256 pixels show 1280 twips, a zoom of 300 %.
    pView->SetCursor(15, 7);
    Scheduler::ProcessEventsToIdle();
    ScViewData& rViewData = pView->GetViewData();
    rViewData.GetActiveWin()->SetOutputSizePixel(Size(751, 442));
    pModelObj->setClientZoom(256, 256, 1280, 1280);

    typeCharsInCell("A text much longer than its cell", 15, 7, pView, pModelObj, /*bInEdit*/ true,
                    /*bCommit*/ false);
    Scheduler::ProcessEventsToIdle();

    EditView* pEditView = rViewData.GetEditView(rViewData.GetEditActivePart());
    CPPUNIT_ASSERT(pEditView);
    CPPUNIT_ASSERT_EQUAL(sal_Int32(1), pEditView->getEditEngine().GetLineCount(0));
    CPPUNIT_ASSERT(rViewData.GetEditEndCol() > 15);
}

namespace
{
/// The keys of the blocks that a response names stale.
std::set<std::string> staleBlocks(const boost::property_tree::ptree& rResponse)
{
    std::set<std::string> aKeys;
    if (auto oStale = rResponse.get_child_optional("stale"))
    {
        for (const auto& rKey : *oStale)
            aKeys.insert(rKey.second.get_value<std::string>());
    }
    return aKeys;
}

/// Ask for the blocks of the first column of blocks, from block row 0 to nBlockRows - 1, in cell
/// positions, and give the epoch of the answer.
std::string requestBlockColumn(ScModelObj* pModelObj, int nBlockRows)
{
    std::string aBlocks;
    for (int nBlockRow = 0; nBlockRow < nBlockRows; ++nBlockRow)
        aBlocks += (nBlockRow ? "," : "") + std::to_string(nBlockRow) + ":0";
    const boost::property_tree::ptree aAnswer = requestVectorPrimitives(
        pModelObj, sheetPart(pModelObj, 0) + "&mode=-1&blocks=" + aBlocks);
    CPPUNIT_ASSERT_EQUAL(nBlockRows, blockCount(aAnswer));
    return aAnswer.get<std::string>("epoch");
}

/// Make the current view show the cells of the first sheet from nFirstColumn and nFirstRow on,
/// up to the cells before nEndColumn and nEndRow. A client gives its area in tile twips, which
/// round each row and column to whole pixels.
void showCells(ScModelObj* pModelObj, SCCOL nFirstColumn, SCROW nFirstRow, SCCOL nEndColumn,
               SCROW nEndRow)
{
    const auto* pView = dynamic_cast<ScTabViewShell*>(SfxViewShell::Current());
    CPPUNIT_ASSERT(pView);
    const ScViewData& rViewData = pView->GetViewData();
    const Point aStart = rViewData.GetScrPos(nFirstColumn, nFirstRow, SC_SPLIT_TOPLEFT, true);
    const Point aEnd = rViewData.GetScrPos(nEndColumn, nEndRow, SC_SPLIT_TOPLEFT, true);
    // Half a pixel inside the edges, so the area stays in the block when it is taken back to
    // pixels.
    const double fPixelX = rViewData.GetPPTX();
    const double fPixelY = rViewData.GetPPTY();
    pModelObj->setClientVisibleArea(
        tools::Rectangle(Point((aStart.X() + 0.5) / fPixelX, (aStart.Y() + 0.5) / fPixelY),
                         Point((aEnd.X() - 0.5) / fPixelX, (aEnd.Y() - 0.5) / fPixelY)));
}

/// Make the current view show one block of the first sheet.
void showBlock(ScModelObj* pModelObj, int nBlockRow, int nBlockColumn = 0)
{
    const SCCOL nFirstColumn = nBlockColumn * sc::vector::constBlockColumns;
    const SCROW nFirstRow = nBlockRow * sc::vector::constBlockRows;
    showCells(pModelObj, nFirstColumn, nFirstRow, nFirstColumn + sc::vector::constBlockColumns,
              nFirstRow + sc::vector::constBlockRows);
}

/// The rows of every block in a response, in order.
std::vector<SCROW> rowsOf(const boost::property_tree::ptree& rResponse)
{
    std::vector<SCROW> aRows;
    for (const auto& rRow : blockRows(rResponse))
        aRows.push_back(rRow.get<SCROW>("row"));
    return aRows;
}

/// The rows from nFirst to nLast, both included.
std::vector<SCROW> rowSpan(SCROW nFirst, SCROW nLast)
{
    std::vector<SCROW> aRows;
    for (SCROW nRow = nFirst; nRow <= nLast; ++nRow)
        aRows.push_back(nRow);
    return aRows;
}

/// Ask for the blocks named as "row:column,...", which all have content.
void requestBlocks(ScModelObj* pModelObj, const std::string& rBlocks, int nCount)
{
    const boost::property_tree::ptree aAnswer = requestVectorPrimitives(
        pModelObj, sheetPart(pModelObj, 0) + "&mode=-1&blocks=" + rBlocks);
    CPPUNIT_ASSERT_EQUAL(nCount, blockCount(aAnswer));
}
}

CPPUNIT_TEST_FIXTURE(ScTiledRenderingTest, testVectorManyChangedBlocksAreNamedStale)
{
    // A column that changes size may change every held block. They are not built again at once:
    // the push names them stale, and a block is built when a client asks for it.
    ScModelObj* pModelObj = createDoc("empty.ods");
    ScDocShell* pDocShell = dynamic_cast<ScDocShell*>(pModelObj->GetEmbeddedObject());
    CPPUNIT_ASSERT(pDocShell);
    const int nBlockRows = int(sc::VectorContent::constEagerBlocks) + 4;
    for (int nBlockRow = 0; nBlockRow < nBlockRows; ++nBlockRow)
        setCellString(*pDocShell, 0, nBlockRow * sc::vector::constBlockRows, u"Text"_ustr);
    const std::string aEpoch = requestBlockColumn(pModelObj, nBlockRows);

    setColumnWidth(*pDocShell, 0, 3000);

    const boost::property_tree::ptree aPush = pushCellPositions(pModelObj);
    CPPUNIT_ASSERT_EQUAL(0, blockCount(aPush));
    const std::set<std::string> aStale = staleBlocks(aPush);
    CPPUNIT_ASSERT_EQUAL(size_t(nBlockRows), aStale.size());
    CPPUNIT_ASSERT(aStale.count("3:0"));

    // Asked for, the block is built and comes with the answer, which names no stale blocks: the
    // push did, once, and the others are still stale.
    const boost::property_tree::ptree aAnswer = requestVectorPrimitives(
        pModelObj, sheetPart(pModelObj, 0) + "&mode=-1&epoch=" + aEpoch + "&blocks=3:0:1");
    CPPUNIT_ASSERT_EQUAL(1, blockCount(aAnswer));
    CPPUNIT_ASSERT(staleBlocks(aAnswer).empty());

    // The blocks were named once, so the next push has nothing to say.
    CPPUNIT_ASSERT(pushCellPositions(pModelObj).empty());
}

CPPUNIT_TEST_FIXTURE(ScTiledRenderingTest, testVectorFewChangedBlocksArePushedAfterStaleOnes)
{
    // Blocks still stale from an earlier change do not count against a later one, so a change to
    // one cell is pushed at once.
    ScModelObj* pModelObj = createDoc("empty.ods");
    ScDocShell* pDocShell = dynamic_cast<ScDocShell*>(pModelObj->GetEmbeddedObject());
    CPPUNIT_ASSERT(pDocShell);
    const int nBlockRows = int(sc::VectorContent::constEagerBlocks) + 4;
    for (int nBlockRow = 0; nBlockRow < nBlockRows; ++nBlockRow)
        setCellString(*pDocShell, 0, nBlockRow * sc::vector::constBlockRows, u"Text"_ustr);
    requestBlockColumn(pModelObj, nBlockRows);
    setColumnWidth(*pDocShell, 0, 3000);
    CPPUNIT_ASSERT_EQUAL(size_t(nBlockRows), staleBlocks(pushCellPositions(pModelObj)).size());

    // The client asks for block 2:0, which is built again. A cell typed in it afterwards is
    // pushed at once, although the other blocks are still stale.
    requestVectorPrimitives(pModelObj, sheetPart(pModelObj, 0) + "&mode=-1&blocks=2:0");
    setCellString(*pDocShell, 0, 2 * sc::vector::constBlockRows + 1, u"Typed"_ustr);

    const boost::property_tree::ptree aPush = pushCellPositions(pModelObj);
    CPPUNIT_ASSERT_EQUAL(1, blockCount(aPush));
    CPPUNIT_ASSERT(cellTextAt(aPush, 0, 2 * sc::vector::constBlockRows + 1));
    // The blocks still stale were named in the push before, so this one names none.
    CPPUNIT_ASSERT(staleBlocks(aPush).empty());
}

CPPUNIT_TEST_FIXTURE(ScTiledRenderingTest, testVectorSheetSettingsChangeLeavesBlocksCurrent)
{
    // Renaming a sheet paints the extras of every sheet. No block draws them, so the held blocks
    // are not named stale: the push carries the sheet settings.
    ScModelObj* pModelObj = createDoc("empty.ods");
    ScDocShell* pDocShell = dynamic_cast<ScDocShell*>(pModelObj->GetEmbeddedObject());
    CPPUNIT_ASSERT(pDocShell);
    const int nBlockRows = int(sc::VectorContent::constEagerBlocks) + 4;
    for (int nBlockRow = 0; nBlockRow < nBlockRows; ++nBlockRow)
        setCellString(*pDocShell, 0, nBlockRow * sc::vector::constBlockRows, u"Text"_ustr);
    requestBlockColumn(pModelObj, nBlockRows);

    CPPUNIT_ASSERT(pDocShell->GetDocFunc().RenameTable(0, u"Renamed"_ustr, false, true));

    const boost::property_tree::ptree aPush = pushCellPositions(pModelObj);
    CPPUNIT_ASSERT(staleBlocks(aPush).empty());
    CPPUNIT_ASSERT_EQUAL(0, blockCount(aPush));
    CPPUNIT_ASSERT_EQUAL(std::string("Renamed"), aPush.get<std::string>("sheet.name"));
}

CPPUNIT_TEST_FIXTURE(ScTiledRenderingTest, testVectorHiddenSheetKeepsEpoch)
{
    // Hiding a sheet renumbers no part id, so the clients keep what they hold.
    ScModelObj* pModelObj = createDoc("empty.ods");
    ScDocShell* pDocShell = dynamic_cast<ScDocShell*>(pModelObj->GetEmbeddedObject());
    CPPUNIT_ASSERT(pDocShell);
    pDocShell->GetDocFunc().InsertTable(1, u"Second"_ustr, false, true);
    const boost::property_tree::ptree aFirst
        = requestVectorPrimitives(pModelObj, sheetPart(pModelObj, 0) + "&mode=-1&blocks=0:0");
    const std::string aEpoch = aFirst.get<std::string>("epoch");

    cpo::uno::Reference<com::sun::star::container::XIndexAccess> xSheets(
        pModelObj->getSheets(), cpo::uno::UNO_QUERY_THROW);
    cpo::uno::Reference<com::sun::star::beans::XPropertySet> xSecond(xSheets->getByIndex(1),
                                                                     cpo::uno::UNO_QUERY_THROW);
    xSecond->setPropertyValue(u"IsVisible"_ustr, cpo::uno::Any(false));
    Scheduler::ProcessEventsToIdle();

    const boost::property_tree::ptree aAnswer = requestVectorPrimitives(
        pModelObj, sheetPart(pModelObj, 0) + "&mode=-1&epoch=" + aEpoch + "&blocks=0:0");
    CPPUNIT_ASSERT_EQUAL(aEpoch, aAnswer.get<std::string>("epoch"));
}

CPPUNIT_TEST_FIXTURE(ScTiledRenderingTest, testVectorChangedBlocksShownByAViewAreBuilt)
{
    // Of many changed blocks, the ones a view shows are built and pushed at once, so the view
    // does not have to ask for them. The others are named stale.
    ScModelObj* pModelObj = createDoc("empty.ods");
    ScDocShell* pDocShell = dynamic_cast<ScDocShell*>(pModelObj->GetEmbeddedObject());
    CPPUNIT_ASSERT(pDocShell);
    const int nBlockRows = int(sc::VectorContent::constEagerBlocks) + 4;
    for (int nBlockRow = 0; nBlockRow < nBlockRows; ++nBlockRow)
        setCellString(*pDocShell, 0, nBlockRow * sc::vector::constBlockRows, u"Text"_ustr);
    requestBlockColumn(pModelObj, nBlockRows);

    // Each view shows one block.
    showBlock(pModelObj, 3);
    KitHelper::createView();
    pModelObj->initializeForTiledRendering(cpo::uno::Sequence<com::sun::star::beans::PropertyValue>());
    showBlock(pModelObj, 7);

    // A column too narrow for the text makes it overflow, which changes the text of every block.
    setColumnWidth(*pDocShell, 0, 300);

    const boost::property_tree::ptree aPush = pushCellPositions(pModelObj);
    CPPUNIT_ASSERT_EQUAL(2, blockCount(aPush));
    CPPUNIT_ASSERT(cellTextAt(aPush, 0, 3 * sc::vector::constBlockRows));
    CPPUNIT_ASSERT(cellTextAt(aPush, 0, 7 * sc::vector::constBlockRows));
    const std::set<std::string> aStale = staleBlocks(aPush);
    CPPUNIT_ASSERT_EQUAL(size_t(nBlockRows - 2), aStale.size());
    for (const char* pShown : { "3:0", "7:0" })
        CPPUNIT_ASSERT(!aStale.count(pShown));

    KitHelper::destroyView(KitHelper::getCurrentView());
}

CPPUNIT_TEST_FIXTURE(ScTiledRenderingTest, testVectorFewChangedBlocksOutOfViewAreNamedStale)
{
    // Even a few changed blocks are built only where a view shows them, so the push is not held
    // up by the others. They are named stale.
    ScModelObj* pModelObj = createDoc("empty.ods");
    ScDocShell* pDocShell = dynamic_cast<ScDocShell*>(pModelObj->GetEmbeddedObject());
    CPPUNIT_ASSERT(pDocShell);
    for (int nBlockRow = 0; nBlockRow < 4; ++nBlockRow)
        setCellString(*pDocShell, 0, nBlockRow * sc::vector::constBlockRows, u"Text"_ustr);
    requestBlockColumn(pModelObj, 4);
    showBlock(pModelObj, 2);

    // A column too narrow for the text makes it overflow, which changes the text of every block.
    setColumnWidth(*pDocShell, 0, 300);

    const boost::property_tree::ptree aPush = pushCellPositions(pModelObj);
    CPPUNIT_ASSERT_EQUAL(1, blockCount(aPush));
    CPPUNIT_ASSERT(cellTextAt(aPush, 0, 2 * sc::vector::constBlockRows));
    CPPUNIT_ASSERT_EQUAL((std::set<std::string>{ "0:0", "1:0", "3:0" }), staleBlocks(aPush));
}

CPPUNIT_TEST_FIXTURE(ScTiledRenderingTest, testVectorChangedBlocksOfFrozenRowsAreBuilt)
{
    // Frozen rows stay in view wherever the view scrolls to, so they are built with the blocks
    // the view scrolled to. Their block is named stale, for its rows below them.
    ScModelObj* pModelObj = createDoc("empty.ods");
    ScDocShell* pDocShell = dynamic_cast<ScDocShell*>(pModelObj->GetEmbeddedObject());
    CPPUNIT_ASSERT(pDocShell);
    for (int nBlockRow = 0; nBlockRow < 5; ++nBlockRow)
        setCellString(*pDocShell, 0, nBlockRow * sc::vector::constBlockRows, u"Text"_ustr);
    dispatchCommand(mxComponent, u".uno:FreezePanesRow"_ustr,
                    { comphelper::makePropertyValue(u"Index"_ustr, sal_Int32(2)) });
    requestBlockColumn(pModelObj, 5);
    showBlock(pModelObj, 3);

    setColumnWidth(*pDocShell, 0, 300);

    const boost::property_tree::ptree aPush = pushCellPositions(pModelObj);
    CPPUNIT_ASSERT_EQUAL(2, blockCount(aPush));
    CPPUNIT_ASSERT(cellTextAt(aPush, 0, 0));
    CPPUNIT_ASSERT(cellTextAt(aPush, 0, 3 * sc::vector::constBlockRows));
    CPPUNIT_ASSERT_EQUAL((std::set<std::string>{ "0:0", "1:0", "2:0", "4:0" }), staleBlocks(aPush));
}

CPPUNIT_TEST_FIXTURE(ScTiledRenderingTest, testVectorChangedBlocksOfFrozenColumnsAreBuilt)
{
    // A frozen column stays in view wherever the view scrolls to, but only in the rows the view
    // shows. The blocks left and right of the view and right of the frozen column are built too,
    // because the browser draws text that overflows from them. The taller row leaves the last
    // rows of the blocks below the view, so every block is named stale.
    ScModelObj* pModelObj = createDoc("empty.ods");
    ScDocShell* pDocShell = dynamic_cast<ScDocShell*>(pModelObj->GetEmbeddedObject());
    CPPUNIT_ASSERT(pDocShell);
    for (int nBlockColumn = 0; nBlockColumn < 6; ++nBlockColumn)
    {
        for (int nBlockRow = 0; nBlockRow < 2; ++nBlockRow)
            setCellString(*pDocShell, nBlockColumn * sc::vector::constBlockColumns,
                          nBlockRow * sc::vector::constBlockRows, u"Text"_ustr);
    }
    dispatchCommand(mxComponent, u".uno:FreezePanesColumn"_ustr,
                    { comphelper::makePropertyValue(u"Index"_ustr, sal_Int32(1)) });
    requestBlocks(pModelObj, "0:0,0:1,0:2,0:3,0:4,0:5,1:0,1:1,1:2,1:3,1:4,1:5", 12);
    showBlock(pModelObj, 0, 3);

    // A taller first row moves everything below it, which changes every block.
    const std::vector<sc::ColRowSpan> aSpans{ sc::ColRowSpan(0, 0) };
    pDocShell->GetDocFunc().SetWidthOrHeight(false, aSpans, 0, SC_SIZE_DIRECT, 1000, false, true);
    Scheduler::ProcessEventsToIdle();

    const boost::property_tree::ptree aPush = pushCellPositions(pModelObj);
    CPPUNIT_ASSERT_EQUAL(5, blockCount(aPush));
    CPPUNIT_ASSERT_EQUAL((std::set<std::string>{ "0:0", "0:1", "0:2", "0:3", "0:4", "0:5", "1:0",
                                                 "1:1", "1:2", "1:3", "1:4", "1:5" }),
                         staleBlocks(aPush));
}

CPPUNIT_TEST_FIXTURE(ScTiledRenderingTest, testVectorChangedBlocksShownFarDownAreBuilt)
{
    // A client gives its area in tile twips, which round each row to whole pixels, so far down
    // they are rows away from the print twips of the document. The blocks the view shows there
    // are built, not those a few rows above it.
    ScModelObj* pModelObj = createDoc("empty.ods");
    ScDocShell* pDocShell = dynamic_cast<ScDocShell*>(pModelObj->GetEmbeddedObject());
    CPPUNIT_ASSERT(pDocShell);
    for (int nBlockRow = 310; nBlockRow <= 314; ++nBlockRow)
        setCellString(*pDocShell, 0, nBlockRow * sc::vector::constBlockRows, u"Text"_ustr);
    requestBlocks(pModelObj, "310:0,311:0,312:0,313:0,314:0", 5);
    showBlock(pModelObj, 312);

    setColumnWidth(*pDocShell, 0, 300);

    const boost::property_tree::ptree aPush = pushCellPositions(pModelObj);
    CPPUNIT_ASSERT_EQUAL(1, blockCount(aPush));
    CPPUNIT_ASSERT(cellTextAt(aPush, 0, 312 * sc::vector::constBlockRows));
    CPPUNIT_ASSERT_EQUAL((std::set<std::string>{ "310:0", "311:0", "313:0", "314:0" }),
                         staleBlocks(aPush));
}

CPPUNIT_TEST_FIXTURE(ScTiledRenderingTest, testVectorChangedRowsShownByAViewArePushed)
{
    // Of a changed block, only the rows a view shows are built before the push, so the push is
    // not held up by the rows out of view. The block is named stale, and the client gets the
    // other rows when it asks for the block, without the rows it has already.
    ScModelObj* pModelObj = createDoc("empty.ods");
    ScDocShell* pDocShell = dynamic_cast<ScDocShell*>(pModelObj->GetEmbeddedObject());
    CPPUNIT_ASSERT(pDocShell);
    const SCROW nBlockRows = sc::vector::constBlockRows;
    for (SCROW nRow = 0; nRow < nBlockRows; ++nRow)
        setCellString(*pDocShell, 0, nRow, u"Text"_ustr);
    const std::string aEpoch = requestBlockColumn(pModelObj, 1);
    showCells(pModelObj, 0, 10, sc::vector::constBlockColumns, 21);

    // A column too narrow for the text makes it overflow, which changes the text of every row.
    setColumnWidth(*pDocShell, 0, 300);

    const boost::property_tree::ptree aPush = pushCellPositions(pModelObj);
    CPPUNIT_ASSERT_EQUAL(1, blockCount(aPush));
    CPPUNIT_ASSERT_EQUAL(rowSpan(10, 20), rowsOf(aPush));
    CPPUNIT_ASSERT_EQUAL(std::set<std::string>{ "0:0" }, staleBlocks(aPush));

    const boost::property_tree::ptree aAnswer = requestVectorPrimitives(
        pModelObj, sheetPart(pModelObj, 0) + "&mode=-1&epoch=" + aEpoch
                       + "&blocks=0:0:" + std::to_string(blockVersion(aPush)));
    std::vector<SCROW> aRest = rowSpan(0, 9);
    for (SCROW nRow : rowSpan(21, nBlockRows - 1))
        aRest.push_back(nRow);
    CPPUNIT_ASSERT_EQUAL(aRest, rowsOf(aAnswer));

    // The block was named stale once, and the rows asked for are not pushed again.
    const boost::property_tree::ptree aNext = pushCellPositions(pModelObj);
    CPPUNIT_ASSERT_EQUAL(0, blockCount(aNext));
    CPPUNIT_ASSERT(staleBlocks(aNext).empty());
}

CPPUNIT_TEST_FIXTURE(ScTiledRenderingTest, testVectorNewBlockShownRowsFirst)
{
    // A block that no client holds is built first in the rows a view shows, so the answer is not
    // held up by the rows out of view. The answer names the block stale, and the client gets the
    // other rows when it asks for the block again.
    ScModelObj* pModelObj = createDoc("empty.ods");
    ScDocShell* pDocShell = dynamic_cast<ScDocShell*>(pModelObj->GetEmbeddedObject());
    CPPUNIT_ASSERT(pDocShell);
    const SCROW nBlockRows = sc::vector::constBlockRows;
    for (SCROW nRow = 0; nRow < nBlockRows; ++nRow)
        setCellString(*pDocShell, 0, nRow, u"Text"_ustr);
    showCells(pModelObj, 0, 10, sc::vector::constBlockColumns, 21);

    const boost::property_tree::ptree aFirst
        = requestVectorPrimitives(pModelObj, sheetPart(pModelObj, 0) + "&mode=-1&blocks=0:0");
    CPPUNIT_ASSERT_EQUAL(1, blockCount(aFirst));
    CPPUNIT_ASSERT_EQUAL(rowSpan(10, 20), rowsOf(aFirst));
    CPPUNIT_ASSERT_EQUAL(std::set<std::string>{ "0:0" }, staleBlocks(aFirst));

    const boost::property_tree::ptree aRest = requestVectorPrimitives(
        pModelObj, sheetPart(pModelObj, 0) + "&mode=-1&epoch=" + aFirst.get<std::string>("epoch")
                       + "&blocks=0:0:" + std::to_string(blockVersion(aFirst)));
    std::vector<SCROW> aRestRows = rowSpan(0, 9);
    for (SCROW nRow : rowSpan(21, nBlockRows - 1))
        aRestRows.push_back(nRow);
    CPPUNIT_ASSERT_EQUAL(aRestRows, rowsOf(aRest));
    CPPUNIT_ASSERT(staleBlocks(aRest).empty());

    // The block was named stale only to the client that asked for it, and nothing is pushed.
    const boost::property_tree::ptree aPush = pushCellPositions(pModelObj);
    CPPUNIT_ASSERT_EQUAL(0, blockCount(aPush));
    CPPUNIT_ASSERT(staleBlocks(aPush).empty());
}

CPPUNIT_TEST_FIXTURE(ScTiledRenderingTest, testVectorNewBlockOutOfViewIsWhole)
{
    // A new block that no view shows is built whole. So is a block built only in the rows a view
    // shows, when a client asks for it without holding it.
    ScModelObj* pModelObj = createDoc("empty.ods");
    ScDocShell* pDocShell = dynamic_cast<ScDocShell*>(pModelObj->GetEmbeddedObject());
    CPPUNIT_ASSERT(pDocShell);
    const SCROW nBlockRows = sc::vector::constBlockRows;
    for (SCROW nRow = 0; nRow < 4 * nBlockRows; ++nRow)
        setCellString(*pDocShell, 0, nRow, u"Text"_ustr);
    showCells(pModelObj, 0, 10, sc::vector::constBlockColumns, 21);

    const boost::property_tree::ptree aFar
        = requestVectorPrimitives(pModelObj, sheetPart(pModelObj, 0) + "&mode=-1&blocks=3:0");
    CPPUNIT_ASSERT_EQUAL(rowSpan(3 * nBlockRows, 4 * nBlockRows - 1), rowsOf(aFar));
    CPPUNIT_ASSERT(staleBlocks(aFar).empty());

    // The first request builds the rows in view, and the second one, which holds nothing, gets
    // the whole block.
    requestVectorPrimitives(pModelObj, sheetPart(pModelObj, 0) + "&mode=-1&blocks=0:0");
    const boost::property_tree::ptree aWhole
        = requestVectorPrimitives(pModelObj, sheetPart(pModelObj, 0) + "&mode=-1&blocks=0:0");
    CPPUNIT_ASSERT_EQUAL(rowSpan(0, nBlockRows - 1), rowsOf(aWhole));
    CPPUNIT_ASSERT(staleBlocks(aWhole).empty());
}

CPPUNIT_TEST_FIXTURE(ScTiledRenderingTest, testVectorNewBlockOtherViewIsWhole)
{
    // Only the area of the view that asks counts. Another view shows a few rows of the block, and
    // the view that asks shows none of them, so it gets the whole block.
    ScModelObj* pModelObj = createDoc("empty.ods");
    ScDocShell* pDocShell = dynamic_cast<ScDocShell*>(pModelObj->GetEmbeddedObject());
    CPPUNIT_ASSERT(pDocShell);
    const SCROW nBlockRows = sc::vector::constBlockRows;
    for (SCROW nRow = 0; nRow < nBlockRows; ++nRow)
        setCellString(*pDocShell, 0, nRow, u"Text"_ustr);
    showCells(pModelObj, 0, 10, sc::vector::constBlockColumns, 21);
    KitHelper::createView();
    pModelObj->initializeForTiledRendering(
        cpo::uno::Sequence<com::sun::star::beans::PropertyValue>());
    showBlock(pModelObj, 5);

    const boost::property_tree::ptree aAnswer
        = requestVectorPrimitives(pModelObj, sheetPart(pModelObj, 0) + "&mode=-1&blocks=0:0");
    CPPUNIT_ASSERT_EQUAL(rowSpan(0, nBlockRows - 1), rowsOf(aAnswer));
    CPPUNIT_ASSERT(staleBlocks(aAnswer).empty());
}

CPPUNIT_TEST_FIXTURE(ScTiledRenderingTest, testVectorChangeShownInAStaleBlockIsPushed)
{
    // A block whose rows out of view were left stale can change again in the rows a view shows,
    // and that change is pushed at once, without waiting for the client to ask for the block.
    ScModelObj* pModelObj = createDoc("empty.ods");
    ScDocShell* pDocShell = dynamic_cast<ScDocShell*>(pModelObj->GetEmbeddedObject());
    CPPUNIT_ASSERT(pDocShell);
    const SCROW nBlockRows = sc::vector::constBlockRows;
    for (SCROW nRow = 0; nRow < nBlockRows; ++nRow)
        setCellString(*pDocShell, 0, nRow, u"Text"_ustr);
    requestBlockColumn(pModelObj, 1);
    showCells(pModelObj, 0, 10, sc::vector::constBlockColumns, 21);
    setColumnWidth(*pDocShell, 0, 300);
    CPPUNIT_ASSERT_EQUAL(std::set<std::string>{ "0:0" }, staleBlocks(pushCellPositions(pModelObj)));

    setCellString(*pDocShell, 1, 15, u"Typed"_ustr);

    const boost::property_tree::ptree aPush = pushCellPositions(pModelObj);
    CPPUNIT_ASSERT(cellTextAt(aPush, 1, 15));
}

CPPUNIT_TEST_FIXTURE(ScTiledRenderingTest, testVectorMergedAreaIntoTheViewIsPushed)
{
    // The text of a merged area is in the row of its first cell. When the area reaches into the
    // view from the block above, that row is built with the rows the view shows.
    ScModelObj* pModelObj = createDoc("empty.ods");
    ScDocShell* pDocShell = dynamic_cast<ScDocShell*>(pModelObj->GetEmbeddedObject());
    CPPUNIT_ASSERT(pDocShell);
    ScDocument& rDocument = pDocShell->GetDocument();
    setCellString(*pDocShell, 0, 60, u"Merged"_ustr);
    ScCellMergeOption aMerge(0, 60, 0, 70);
    aMerge.maTabs.insert(0);
    pDocShell->GetDocFunc().MergeCells(aMerge, false, true, true);
    rDocument.ApplyAttr(0, 60, 0, SvxVerJustifyItem(SvxCellVerJustify::Center, ATTR_VER_JUSTIFY));
    Scheduler::ProcessEventsToIdle();
    requestBlockColumn(pModelObj, 2);
    showCells(pModelObj, 0, 66, sc::vector::constBlockColumns, 81);

    // The text is centred in the merged area, so a taller row inside it moves the text.
    const std::vector<sc::ColRowSpan> aSpans{ sc::ColRowSpan(68, 68) };
    pDocShell->GetDocFunc().SetWidthOrHeight(false, aSpans, 0, SC_SIZE_DIRECT, 2000, false, true);
    Scheduler::ProcessEventsToIdle();

    const boost::property_tree::ptree aPush = pushCellPositions(pModelObj);
    CPPUNIT_ASSERT(cellTextAt(aPush, 0, 60));
}

CPPUNIT_TEST_FIXTURE(ScTiledRenderingTest, testVectorMergedHiddenFirstRow)
{
    // A merged area shows the text of its first cell, which is in a hidden frozen row here. The
    // push builds the frozen rows and the rows the view shows, and the request for the rest builds
    // the rows between them, so the rows of the area are built apart.
    ScModelObj* pModelObj = createDoc("empty.ods");
    ScDocShell* pDocShell = dynamic_cast<ScDocShell*>(pModelObj->GetEmbeddedObject());
    CPPUNIT_ASSERT(pDocShell);
    setCellString(*pDocShell, 0, 9, u"Merged"_ustr);
    ScCellMergeOption aMerge(0, 9, 0, 12);
    aMerge.maTabs.insert(0);
    pDocShell->GetDocFunc().MergeCells(aMerge, false, true, true);
    pDocShell->GetDocument().SetRowHidden(9, 9, 0, true);
    pDocShell->PostPaintGridAll();
    Scheduler::ProcessEventsToIdle();
    dispatchCommand(mxComponent, u".uno:FreezePanesRow"_ustr,
                    { comphelper::makePropertyValue(u"Index"_ustr, sal_Int32(10)) });
    const std::string aEpoch = requestBlockColumn(pModelObj, 1);
    showCells(pModelObj, 0, 30, sc::vector::constBlockColumns, 50);

    // A narrower column clips the text, which changes every row of the block.
    setColumnWidth(*pDocShell, 0, 300);
    const boost::property_tree::ptree aPush = pushCellPositions(pModelObj);
    CPPUNIT_ASSERT(cellTextAt(aPush, 0, 9));
    const boost::property_tree::ptree aAnswer = requestVectorPrimitives(
        pModelObj, sheetPart(pModelObj, 0) + "&mode=-1&epoch=" + aEpoch
                       + "&blocks=0:0:" + std::to_string(blockVersion(aPush)));
    const std::vector<SCROW> aRows = rowsOf(aAnswer);
    CPPUNIT_ASSERT(!std::count(aRows.begin(), aRows.end(), 9));

    // Only the hidden row changes, and its text is found from the rows that show it.
    setCellString(*pDocShell, 0, 9, u"Changed"_ustr);
    CPPUNIT_ASSERT(cellTextAt(pushCellPositions(pModelObj), 0, 9));
}

CPPUNIT_TEST_FIXTURE(ScTiledRenderingTest, testVectorShownBlockMovedByARowInsertIsBuiltWhole)
{
    // The browser moves only the blocks older than a row insert. A shown block that the insert
    // moved is built whole, or its rows out of view would stay where they were.
    ScModelObj* pModelObj = createDoc("empty.ods");
    ScDocShell* pDocShell = dynamic_cast<ScDocShell*>(pModelObj->GetEmbeddedObject());
    CPPUNIT_ASSERT(pDocShell);
    ScDocument& rDocument = pDocShell->GetDocument();
    const SCROW nBlockRows = sc::vector::constBlockRows;
    for (SCROW nRow = 0; nRow < nBlockRows; ++nRow)
        setCellString(*pDocShell, 0, nRow, "Row " + OUString::number(nRow));
    requestBlockColumn(pModelObj, 2);
    showCells(pModelObj, 0, 10, sc::vector::constBlockColumns, 21);

    CPPUNIT_ASSERT(pDocShell->GetDocFunc().InsertCells(
        ScRange(0, 12, 0, rDocument.MaxCol(), 12, 0), nullptr, INS_INSROWS_BEFORE, false, true));
    Scheduler::ProcessEventsToIdle();

    // Every row from the inserted one on holds other text now.
    const boost::property_tree::ptree aPush = pushCellPositions(pModelObj);
    CPPUNIT_ASSERT_EQUAL(rowSpan(12, nBlockRows - 1), rowsOf(aPush));
    CPPUNIT_ASSERT(!staleBlocks(aPush).count("0:0"));
}

CPPUNIT_TEST_FIXTURE(ScTiledRenderingTest, testVectorStaleBlockWithAMovedObjectStaysStale)
{
    // A block out of view that was named stale may get a new version from an object in it, and
    // a push then brings its entry with only the object. The client takes that entry as the
    // block up to date and stops asking for it, unless the push names the block stale again.
    ScModelObj* pModelObj = createDoc("empty.ods");
    ScDocShell* pDocShell = dynamic_cast<ScDocShell*>(pModelObj->GetEmbeddedObject());
    CPPUNIT_ASSERT(pDocShell);
    ScDocument& rDocument = pDocShell->GetDocument();
    rDocument.InitDrawLayer(pDocShell);
    ScDrawLayer* pDrawLayer = rDocument.GetDrawLayer();
    CPPUNIT_ASSERT(pDrawLayer);
    SdrPage* pPage = pDrawLayer->GetPage(0);
    CPPUNIT_ASSERT(pPage);
    for (int nBlockRow = 0; nBlockRow < 4; ++nBlockRow)
        setCellString(*pDocShell, 0, nBlockRow * sc::vector::constBlockRows, u"Text"_ustr);
    // The object starts at about row 200, in block row 3.
    rtl::Reference<SdrRectObj> pObject
        = new SdrRectObj(*pDrawLayer, tools::Rectangle(Point(1000, 90400), Size(2000, 1000)));
    pPage->InsertObject(pObject.get());
    Scheduler::ProcessEventsToIdle();
    requestBlockColumn(pModelObj, 4);
    showBlock(pModelObj, 0);

    // A column too narrow for the text makes it overflow, which changes the text of every block.
    setColumnWidth(*pDocShell, 0, 300);
    CPPUNIT_ASSERT(staleBlocks(pushCellPositions(pModelObj)).count("3:0"));

    pObject->Move(Size(0, 500));
    Scheduler::ProcessEventsToIdle();

    const boost::property_tree::ptree aPush = pushCellPositions(pModelObj);
    CPPUNIT_ASSERT(drawingEntry(aPush, pObject->GetUniqueID()));
    CPPUNIT_ASSERT(staleBlocks(aPush).count("3:0"));
}

CPPUNIT_TEST_FIXTURE(ScTiledRenderingTest, testVectorAskedStaleBlockIsNotPushedAgain)
{
    // A push named the block stale to every client, so each client asks for it before it draws
    // from it. What one client asked for is not pushed to all of them afterwards.
    ScModelObj* pModelObj = createDoc("empty.ods");
    ScDocShell* pDocShell = dynamic_cast<ScDocShell*>(pModelObj->GetEmbeddedObject());
    CPPUNIT_ASSERT(pDocShell);
    for (int nBlockRow = 0; nBlockRow < 4; ++nBlockRow)
        setCellString(*pDocShell, 0, nBlockRow * sc::vector::constBlockRows, u"Text"_ustr);
    const std::string aEpoch = requestBlockColumn(pModelObj, 4);
    showBlock(pModelObj, 0);

    // A column too narrow for the text makes it overflow, which changes the text of every block.
    setColumnWidth(*pDocShell, 0, 300);
    const boost::property_tree::ptree aPush = pushCellPositions(pModelObj);
    CPPUNIT_ASSERT(staleBlocks(aPush).count("3:0"));

    const boost::property_tree::ptree aAnswer = requestVectorPrimitives(
        pModelObj, sheetPart(pModelObj, 0) + "&mode=-1&epoch=" + aEpoch + "&blocks=3:0");
    CPPUNIT_ASSERT(cellTextAt(aAnswer, 0, 3 * sc::vector::constBlockRows));

    const boost::property_tree::ptree aNext = pushCellPositions(pModelObj);
    CPPUNIT_ASSERT_EQUAL(0, blockCount(aNext));
    CPPUNIT_ASSERT(staleBlocks(aNext).empty());
}

CPPUNIT_TEST_FIXTURE(ScTiledRenderingTest, testVectorBlockWithDroppedContentKeepsItsVersion)
{
    // The engine keeps the JSON of the blocks within a budget of bytes. A block whose JSON was
    // dropped is built again when a client asks for it, and the parts that did not change keep
    // their versions, so a client holding the block is not sent it again.
    ScModelObj* pModelObj = createDoc("empty.ods");
    ScDocShell* pDocShell = dynamic_cast<ScDocShell*>(pModelObj->GetEmbeddedObject());
    CPPUNIT_ASSERT(pDocShell);
    setCellString(*pDocShell, 0, 0, u"Text"_ustr);
    setCellString(*pDocShell, 0, sc::vector::constBlockRows, u"Other"_ustr);

    const boost::property_tree::ptree aFirst
        = requestVectorPrimitives(pModelObj, sheetPart(pModelObj, 0) + "&mode=-1&blocks=0:0");
    const std::string aEpoch = aFirst.get<std::string>("epoch");
    const sal_Int64 nVersion = blockVersion(aFirst);
    CPPUNIT_ASSERT(nVersion > 0);
    sc::VectorContent* pContent = pModelObj->getVectorContent();
    CPPUNIT_ASSERT(pContent);
    CPPUNIT_ASSERT_GREATER(size_t(0), pContent->heldContentBytes());

    // A budget below the content drops the JSON of every block after the next answer.
    pContent->setHeldContentBudget(0);
    CPPUNIT_ASSERT_EQUAL(1, blockCount(requestVectorPrimitives(
                                pModelObj, sheetPart(pModelObj, 0) + "&mode=-1&blocks=1:0")));
    CPPUNIT_ASSERT_EQUAL(size_t(0), pContent->heldContentBytes());

    // Held in its version, the first block is not sent again, and asked for whole it comes in
    // the same version with its text.
    const boost::property_tree::ptree aHeld
        = requestVectorPrimitives(pModelObj, sheetPart(pModelObj, 0) + "&mode=-1&epoch=" + aEpoch
                                                 + "&blocks=0:0:" + std::to_string(nVersion));
    CPPUNIT_ASSERT_EQUAL(0, blockCount(aHeld));
    const boost::property_tree::ptree aWhole
        = requestVectorPrimitives(pModelObj, sheetPart(pModelObj, 0) + "&mode=-1&blocks=0:0");
    CPPUNIT_ASSERT_EQUAL(1, blockCount(aWhole));
    CPPUNIT_ASSERT_EQUAL(nVersion, blockVersion(aWhole));
    CPPUNIT_ASSERT(cellTextAt(aWhole, 0, 0));
}

CPPUNIT_TEST_FIXTURE(ScTiledRenderingTest, testVectorHeldBlockContentIsCompressed)
{
    // The engine holds the JSON of a block compressed, and the rows of a dense block repeat each
    // other, so it takes a small part of what the answer carries.
    ScModelObj* pModelObj = createDoc("empty.ods");
    ScDocShell* pDocShell = dynamic_cast<ScDocShell*>(pModelObj->GetEmbeddedObject());
    CPPUNIT_ASSERT(pDocShell);
    ScDocument& rDocument = pDocShell->GetDocument();
    for (SCROW nRow = 0; nRow < sc::vector::constBlockRows; ++nRow)
        for (SCCOL nColumn = 0; nColumn < 4; ++nColumn)
            rDocument.SetString(ScAddress(nColumn, nRow, 0), u"Measurement value"_ustr);
    pDocShell->PostPaintGridAll();
    Scheduler::ProcessEventsToIdle();

    tools::JsonWriter aWriter;
    const std::string aCommand
        = ".uno:VectorPrimitives?" + sheetPart(pModelObj, 0) + "&mode=-1&blocks=0:0";
    static_cast<vcl::ITiledRenderable*>(pModelObj)->getCommandValues(
        aWriter, KitParsedCommand::parse(aCommand));
    const sal_Int32 nAnswerBytes = aWriter.finishAndGetAsOString().getLength();

    sc::VectorContent* pContent = pModelObj->getVectorContent();
    CPPUNIT_ASSERT(pContent);
    const size_t nHeldBytes = pContent->heldContentBytes();
    CPPUNIT_ASSERT_GREATER(size_t(0), nHeldBytes);
    CPPUNIT_ASSERT_LESS(size_t(nAnswerBytes / 4), nHeldBytes);

    // Typing into one cell builds that row again; the block is held compressed again with it,
    // and the other rows still come whole when the block is asked for.
    setCellString(*pDocShell, 0, 5, u"Changed"_ustr);
    const boost::property_tree::ptree aWhole
        = requestVectorPrimitives(pModelObj, sheetPart(pModelObj, 0) + "&mode=-1&blocks=0:0");
    CPPUNIT_ASSERT_EQUAL(size_t(sc::vector::constBlockRows * 4), cellTexts(aWhole).size());
    CPPUNIT_ASSERT(cellTextAt(aWhole, 0, 5));
    CPPUNIT_ASSERT(cellTextAt(aWhole, 3, 63));
}

CPPUNIT_TEST_FIXTURE(ScTiledRenderingTest, testVectorHeldContentBudgetSpansTheSheets)
{
    // The budget covers the blocks of every sheet, and the block used longest ago goes first,
    // whichever sheet it is on.
    ScModelObj* pModelObj = createDoc("empty.ods");
    ScDocShell* pDocShell = dynamic_cast<ScDocShell*>(pModelObj->GetEmbeddedObject());
    CPPUNIT_ASSERT(pDocShell);
    pDocShell->GetDocFunc().InsertTable(1, u"Second"_ustr, false, true);
    setCellString(*pDocShell, 0, 0, u"First"_ustr);
    pDocShell->GetDocFunc().SetStringCell(ScAddress(0, 0, 1), u"Second"_ustr, true);
    Scheduler::ProcessEventsToIdle();

    const boost::property_tree::ptree aFirst
        = requestVectorPrimitives(pModelObj, sheetPart(pModelObj, 0) + "&mode=-1&blocks=0:0");
    const sal_Int64 nFirstVersion = blockVersion(aFirst);
    sc::VectorContent* pContent = pModelObj->getVectorContent();
    CPPUNIT_ASSERT(pContent);
    const size_t nFirstBytes = pContent->heldContentBytes();
    CPPUNIT_ASSERT_GREATER(size_t(0), nFirstBytes);
    const boost::property_tree::ptree aSecond
        = requestVectorPrimitives(pModelObj, sheetPart(pModelObj, 1) + "&mode=-1&blocks=0:0");
    const std::string aSecondEpoch = aSecond.get<std::string>("epoch");
    const sal_Int64 nSecondVersion = blockVersion(aSecond);
    const size_t nBothBytes = pContent->heldContentBytes();
    CPPUNIT_ASSERT_GREATER(nFirstBytes, nBothBytes);
    const size_t nSecondBytes = nBothBytes - nFirstBytes;

    // One byte short of both: using the second sheet's block again drops the first sheet's.
    pContent->setHeldContentBudget(nBothBytes - 1);
    CPPUNIT_ASSERT_EQUAL(0,
                         blockCount(requestVectorPrimitives(
                             pModelObj, sheetPart(pModelObj, 1) + "&mode=-1&epoch=" + aSecondEpoch
                                            + "&blocks=0:0:" + std::to_string(nSecondVersion))));
    CPPUNIT_ASSERT_EQUAL(nSecondBytes, pContent->heldContentBytes());

    // The first sheet's block is built again in its version, and the second sheet's goes.
    const boost::property_tree::ptree aWhole
        = requestVectorPrimitives(pModelObj, sheetPart(pModelObj, 0) + "&mode=-1&blocks=0:0");
    CPPUNIT_ASSERT_EQUAL(nFirstVersion, blockVersion(aWhole));
    CPPUNIT_ASSERT(cellTextAt(aWhole, 0, 0));
    CPPUNIT_ASSERT_EQUAL(nFirstBytes, pContent->heldContentBytes());
}

namespace
{
/// The shifts of rows or columns that a push names, each as "axis at by first,last".
std::vector<std::string> shiftsOf(const boost::property_tree::ptree& rResponse)
{
    std::vector<std::string> aShifts;
    if (auto oShifts = rResponse.get_child_optional("shifts"))
    {
        for (const auto& rShift : *oShifts)
        {
            std::string aAcross;
            for (const auto& rIndex : rShift.second.get_child("across"))
                aAcross += (aAcross.empty() ? "" : ",") + rIndex.second.get_value<std::string>();
            aShifts.push_back(rShift.second.get<std::string>("axis") + " "
                              + rShift.second.get<std::string>("at") + " "
                              + rShift.second.get<std::string>("by") + " " + aAcross);
        }
    }
    return aShifts;
}
}

CPPUNIT_TEST_FIXTURE(ScTiledRenderingTest, testVectorInsertedAndRemovedRowsArePushedAsShifts)
{
    // Rows inserted or removed move the cells after them. The push says so once, so a client
    // shows a stale block moved the same way until the block is built again.
    ScModelObj* pModelObj = createDoc("empty.ods");
    ScDocShell* pDocShell = dynamic_cast<ScDocShell*>(pModelObj->GetEmbeddedObject());
    CPPUNIT_ASSERT(pDocShell);
    const ScDocument& rDocument = pDocShell->GetDocument();
    const std::string aAllColumns = "0," + std::to_string(rDocument.MaxCol());
    setCellString(*pDocShell, 0, 0, u"Text"_ustr);
    requestVectorPrimitives(pModelObj, sheetPart(pModelObj, 0) + "&mode=-1&blocks=0:0");

    CPPUNIT_ASSERT(pDocShell->GetDocFunc().InsertCells(
        ScRange(0, 10, 0, rDocument.MaxCol(), 12, 0), nullptr, INS_INSROWS_BEFORE, false, true));
    std::vector<std::string> aShifts = shiftsOf(pushCellPositions(pModelObj));
    CPPUNIT_ASSERT_EQUAL(size_t(1), aShifts.size());
    CPPUNIT_ASSERT_EQUAL("rows 10 3 " + aAllColumns, aShifts[0]);

    // Removed rows lie before the first row that moved, by the distance it moved.
    CPPUNIT_ASSERT(pDocShell->GetDocFunc().DeleteCells(ScRange(0, 5, 0, rDocument.MaxCol(), 6, 0),
                                                       nullptr, DelCellCmd::Rows, true));
    aShifts = shiftsOf(pushCellPositions(pModelObj));
    CPPUNIT_ASSERT_EQUAL(size_t(1), aShifts.size());
    CPPUNIT_ASSERT_EQUAL("rows 7 -2 " + aAllColumns, aShifts[0]);

    CPPUNIT_ASSERT(shiftsOf(pushCellPositions(pModelObj)).empty());
}

CPPUNIT_TEST_FIXTURE(ScTiledRenderingTest, testVectorFormulaTextIsTheSameForEveryView)
{
    // Every view gets the same content, so a shown formula is written the same way whichever
    // view is current when its block is built. Here the views write the separator differently.
    ScModelObj* pModelObj = createDoc("empty.ods");
    ScDocShell* pDocShell = dynamic_cast<ScDocShell*>(pModelObj->GetEmbeddedObject());
    CPPUNIT_ASSERT(pDocShell);
    ScDocument& rDocument = pDocShell->GetDocument();

    // Reading the formula options again picks up the separators of the locale of the view.
    const int nEnglishView = KitHelper::getCurrentView();
    SfxViewShell::Current()->SetKitLocale(u"en-US"_ustr);
    pDocShell->SetFormulaOptions(ScModule::get()->GetFormulaOptions());
    KitHelper::createView();
    pModelObj->initializeForTiledRendering(
        cpo::uno::Sequence<com::sun::star::beans::PropertyValue>());
    const int nGermanView = KitHelper::getCurrentView();
    SfxViewShell::Current()->SetKitLocale(u"de-DE"_ustr);
    pDocShell->SetFormulaOptions(ScModule::get()->GetFormulaOptions());

    KitHelper::setView(nEnglishView);
    setCellValue(*pDocShell, 0, 0, 2.0);
    setCellValue(*pDocShell, 1, 0, 3.0);
    rDocument.SetFormula(ScAddress(2, 0, 0), u"of:=SUM([.A1];[.B1])"_ustr,
                         formula::FormulaGrammar::GRAM_ODFF);
    // A shown formula with a number result that does not fit is drawn as "###".
    rDocument.SetColWidth(2, 0, 4000);
    ScViewOptions aOptions(rDocument.GetViewOptions());
    aOptions.SetOption(sc::ViewOption::FORMULAS, true);
    rDocument.SetViewOptions(aOptions);
    Scheduler::ProcessEventsToIdle();

    auto aFormulaText = [](const boost::property_tree::ptree& rResponse)
    {
        const auto oText = cellTextAt(rResponse, 2, 0);
        CPPUNIT_ASSERT(oText);
        std::vector<boost::property_tree::ptree> aTexts;
        collectNamed(*oText, "text", aTexts);
        std::string aJoined;
        for (const auto& rText : aTexts)
            aJoined += rText.get_value<std::string>();
        return aJoined;
    };

    const std::string aBuiltInEnglishView = aFormulaText(
        requestVectorPrimitives(pModelObj, sheetPart(pModelObj, 0) + "&mode=-1&blocks=0:0"));
    CPPUNIT_ASSERT_EQUAL('=', aBuiltInEnglishView.front());

    // A change of another cell of the row builds the row again, now with the German view current.
    KitHelper::setView(nGermanView);
    setCellString(*pDocShell, 3, 0, u"Other"_ustr);
    const std::string aBuiltInGermanView = aFormulaText(pushCellPositions(pModelObj));
    CPPUNIT_ASSERT_EQUAL(aBuiltInEnglishView, aBuiltInGermanView);

    KitHelper::destroyView(nGermanView);
}

CPPUNIT_PLUGIN_IMPLEMENT();

/* vim:set shiftwidth=4 softtabstop=4 expandtab cinoptions=b1,g0,N-s cinkeys+=0=break: */
