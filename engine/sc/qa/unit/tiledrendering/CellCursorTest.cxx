/* -*- Mode: C++; tab-width: 4; indent-tabs-mode: nil; c-basic-offset: 4 -*- */
/*
 * This file is part of the Collabora Office project.
 *
 * This Source Code Form is subject to the terms of the Mozilla Public
 * License, v. 2.0. If a copy of the MPL was not distributed with this
 * file, You can obtain one at http://mozilla.org/MPL/2.0/.
 */

#include <sctiledrenderingtest.hxx>
#include <qahelper.hxx>

#include <boost/property_tree/json_parser.hpp>

#include <com/sun/star/awt/Key.hpp>

#include <COKit/COKitTypes.hxx>
#include <comphelper/propertyvalue.hxx>
#include <sfx2/kit/ParsedCommand.hxx>
#include <sfx2/kit/helper.hxx>
#include <sfx2/viewsh.hxx>
#include <tools/json_writer.hxx>
#include <vcl/event.hxx>
#include <vcl/keycodes.hxx>
#include <vcl/scheduler.hxx>

#include <SheetInventory.hxx>
#include <cellmergeoption.hxx>
#include <dbdocfun.hxx>
#include <docfunc.hxx>
#include <docsh.hxx>
#include <document.hxx>
#include <docuno.hxx>
#include <global.hxx>
#include <gridwin.hxx>
#include <markdata.hxx>
#include <sctestviewcallback.hxx>
#include <SparklineGroup.hxx>
#include <tabprotection.hxx>
#include <tabvwsh.hxx>
#include <viewdata.hxx>

#include <set>
#include <sstream>

using namespace com::sun::star;

namespace CppUnit
{
/**
 * Compare and print a list of keys.
 */
template <> struct assertion_traits<std::vector<std::string>>
{
    static bool equal(const std::vector<std::string>& rLeft,
                      const std::vector<std::string>& rRight)
    {
        return rLeft == rRight;
    }

    static std::string toString(const std::vector<std::string>& rKeys)
    {
        std::ostringstream aStream;
        for (const std::string& rKey : rKeys)
            aStream << rKey << ' ';
        return aStream.str();
    }
};
}

namespace
{
/**
 * Extract the numbers of a JSON array.
 */
std::vector<sal_Int32> toIntegers(const boost::property_tree::ptree& rArray)
{
    std::vector<sal_Int32> aIndexes;
    for (const auto& rIndex : rArray)
        aIndexes.push_back(rIndex.second.get_value<sal_Int32>());
    return aIndexes;
}

/**
 * Read a cell sent as [col, row] into an address on sheet 0.
 */
ScAddress toAddress(const boost::property_tree::ptree& rArray)
{
    std::vector<sal_Int32> aIndexes = toIntegers(rArray);
    CPPUNIT_ASSERT_EQUAL(std::size_t(2), aIndexes.size());
    return ScAddress(aIndexes[0], aIndexes[1], 0);
}

/**
 * Read a range sent as [startCol, startRow, endCol, endRow] into a range on
 * sheet 0.
 */
ScRange toRange(const boost::property_tree::ptree& rArray)
{
    std::vector<sal_Int32> aIndexes = toIntegers(rArray);
    CPPUNIT_ASSERT_EQUAL(std::size_t(4), aIndexes.size());
    return ScRange(aIndexes[0], aIndexes[1], 0, aIndexes[2], aIndexes[3], 0);
}

/**
 * Read an array of ranges.
 */
std::vector<ScRange> toRanges(const boost::property_tree::ptree& rRanges)
{
    std::vector<ScRange> aRanges;
    for (const auto& rRange : rRanges)
        aRanges.push_back(toRange(rRange.second));
    return aRanges;
}

/**
 * Read a rectangle sent as "x, y, width, height".
 */
tools::Rectangle toRectangle(const OString& rPayload)
{
    std::stringstream aStream{ std::string(rPayload) };
    tools::Long nX = 0, nY = 0, nWidth = 0, nHeight = 0;
    char cComma = 0;
    aStream >> nX >> cComma >> nY >> cComma >> nWidth >> cComma >> nHeight;
    CPPUNIT_ASSERT(!aStream.fail());
    return tools::Rectangle(Point(nX, nY), Size(nWidth, nHeight));
}

/**
 * Check that a list of ranges is the expected one.
 */
void assertRangesEqual(const std::vector<ScRange>& rExpected, const std::vector<ScRange>& rActual)
{
    CPPUNIT_ASSERT_EQUAL(rExpected.size(), rActual.size());
    for (std::size_t i = 0; i < rExpected.size(); ++i)
        CPPUNIT_ASSERT_EQUAL(rExpected[i], rActual[i]);
}

/**
 * Check that a list of sparkline groups, each a list of ranges, is the
 * expected one.
 */
void assertSparklineGroupsEqual(const std::vector<std::vector<ScRange>>& rExpected,
                                const std::vector<std::vector<ScRange>>& rActual)
{
    CPPUNIT_ASSERT_EQUAL(rExpected.size(), rActual.size());
    for (std::size_t i = 0; i < rExpected.size(); ++i)
        assertRangesEqual(rExpected[i], rActual[i]);
}

/**
 * Get the response to a command as a ptree.
 */
boost::property_tree::ptree getCommandResponse(ScModelObj& rModelObj, std::string_view aCommand)
{
    tools::JsonWriter aWriter;
    rModelObj.getCommandValues(aWriter, KitParsedCommand::parse(aCommand));
    std::stringstream aStream(std::string(aWriter.finishAndGetAsOString()));
    boost::property_tree::ptree aTree;
    boost::property_tree::read_json(aStream, aTree);
    return aTree;
}

/**
 * Get the sparkline groups of sheet 0 from the sheet inventory,
 * with each group sorted to make the result deterministic.
 */
std::vector<std::vector<ScRange>> getSparklineGroups(ScModelObj& rModelObj)
{
    boost::property_tree::ptree aTree
        = getCommandResponse(rModelObj, ".uno:SheetInventory?part=0");
    std::vector<std::vector<ScRange>> aGroups;
    for (const auto& [rUuid, rGroup] : aTree.get_child("commandValues.sparklineGroups"))
    {
        aGroups.push_back(toRanges(rGroup.get_child("ranges")));
        std::sort(aGroups.back().begin(), aGroups.back().end());
    }
    std::sort(aGroups.begin(), aGroups.end());
    return aGroups;
}

/**
 * Get the keys of the entries of one kind in the sheet inventory.
 */
std::vector<std::string> getKeys(const boost::property_tree::ptree& rEntries)
{
    std::vector<std::string> aKeys;
    for (const auto& [rKey, rEntry] : rEntries)
        aKeys.push_back(rKey);
    std::sort(aKeys.begin(), aKeys.end());
    return aKeys;
}

/**
 * Get the ranges of the merged cells in the sheet inventory.
 */
std::vector<ScRange> getMergedCells(const boost::property_tree::ptree& rMergedCells)
{
    std::vector<ScRange> aRanges;
    for (const auto& [rKey, rMergedCell] : rMergedCells)
        aRanges.push_back(toRange(rMergedCell.get_child("range")));
    return aRanges;
}

/** Returns the UUID of a sheet in the form that the messages name it by. */
std::string getPartId(const ScDocument& rDoc, SCTAB nTab)
{
    return std::string(rDoc.GetTabGuid(nTab).getString());
}

/**
 * Returns the sheet that a message names by its UUID, as "part=N" with the
 * current index of the sheet.
 */
OString toPartLabel(ScTestViewCallback& rView, std::string_view aPartId)
{
    const ScDocument& rDoc = rView.getTabViewShell()->GetViewData().GetDocument();
    const std::optional<SCTAB> oTab = rDoc.GetTabByGuid(tools::Guid(aPartId));
    CPPUNIT_ASSERT(oTab);
    return "part=" + OString::number(*oTab);
}

/** Sorts the sheets and joins them to make the result deterministic. */
OString joinParts(std::vector<OString>& rParts)
{
    std::sort(rParts.begin(), rParts.end());
    OString aJoined;
    for (const OString& rPart : rParts)
        aJoined += (aJoined.isEmpty() ? "" : ", ") + rPart;
    return aJoined;
}

/**
 * Returns the sheet of each invalidation a view received since the last
 * call, in the form of toPartLabel().
 */
OString popInvalidations(ScTestViewCallback& rView)
{
    std::vector<OString> aParts;
    for (const OString& rPayload : rView.m_aSheetInventoryInvalidations)
    {
        // The payload is "partId=<UUID>".
        std::string_view aPartId(rPayload);
        CPPUNIT_ASSERT(aPartId.starts_with("partId="));
        aPartId.remove_prefix(7);
        aParts.push_back(toPartLabel(rView, aPartId));
    }
    rView.m_aSheetInventoryInvalidations.clear();
    return joinParts(aParts);
}

/**
 * Returns the sheet of each delta a view received since the last call, in
 * the form of toPartLabel().
 */
OString popDeltaParts(ScTestViewCallback& rView)
{
    std::vector<OString> aParts;
    for (const boost::property_tree::ptree& rDelta : rView.m_aSheetInventoryDeltas)
        aParts.push_back(toPartLabel(rView, rDelta.get<std::string>("partId")));
    rView.m_aSheetInventoryDeltas.clear();
    return joinParts(aParts);
}

/** Returns the last delta a view received for the sheet at an index. */
boost::property_tree::ptree getLastDelta(ScTestViewCallback& rView, SCTAB nTab)
{
    const ScDocument& rDoc = rView.getTabViewShell()->GetViewData().GetDocument();
    const std::string aPartId = getPartId(rDoc, nTab);
    const auto& rDeltas = rView.m_aSheetInventoryDeltas;
    const auto it = std::find_if(rDeltas.rbegin(), rDeltas.rend(),
                                 [&aPartId](const boost::property_tree::ptree& rDelta) {
                                     return rDelta.get<std::string>("partId") == aPartId;
                                 });
    CPPUNIT_ASSERT(it != rDeltas.rend());
    return *it;
}
}

// The inventory of a sheet holds every styled table and every sparkline group on it, wherever the
// cursor is, so that the client can keep them and decide what to do with them itself.
CPPUNIT_TEST_FIXTURE(ScTiledRenderingTest, testSheetInventory)
{
    ScModelObj* pModelObj = createDoc("empty.ods");
    CPPUNIT_ASSERT(pModelObj);
    ScTabViewShell* pView = dynamic_cast<ScTabViewShell*>(SfxViewShell::Current());
    CPPUNIT_ASSERT(pView);
    auto pDocShell = dynamic_cast<ScDocShell*>(pModelObj->GetEmbeddedObject());
    CPPUNIT_ASSERT(pDocShell);
    ScDocument* pDoc = pModelObj->GetDocument();
    CPPUNIT_ASSERT(pDoc);
    ScTestViewCallback aView1;
    KitHelper::createView();
    ScTestViewCallback aView2;

    // Nothing on the sheet yet, but every kind is there.  This first pull also switches on
    // the change notifications.
    boost::property_tree::ptree aTree
        = getCommandResponse(*pModelObj, ".uno:SheetInventory?part=0");
    // {"commandName": ".uno:SheetInventory",
    //  "commandValues": {"partId": "<id>", "tables": {}, "sparklineGroups": {},
    //                    "mergedCells": {}, "dynamicArrays": {}}}
    CPPUNIT_ASSERT_EQUAL(std::string(".uno:SheetInventory"),
                         aTree.get<std::string>("commandName"));
    CPPUNIT_ASSERT_EQUAL(getPartId(*pDoc, 0), aTree.get<std::string>("commandValues.partId"));
    CPPUNIT_ASSERT(aTree.get_child("commandValues.tables").empty());
    CPPUNIT_ASSERT(aTree.get_child("commandValues.sparklineGroups").empty());
    CPPUNIT_ASSERT(aTree.get_child("commandValues.mergedCells").empty());
    CPPUNIT_ASSERT(aTree.get_child("commandValues.dynamicArrays").empty());

    // Insert a styled table in A1:C4.  Every view should be notified of the
    // change.
    ScDBDocFunc aFunc(*pDocShell);
    CPPUNIT_ASSERT(aFunc.AddDBTable(u"Table1"_ustr, ScRange(0, 0, 0, 2, 3, 0),
                                    /*bHeader*/ true, /*bRecord*/ true, /*bApi*/ true,
                                    u"TableStyleMedium2"_ustr));
    Scheduler::ProcessEventsToIdle();
    CPPUNIT_ASSERT_EQUAL("part=0"_ostr, popDeltaParts(aView1));
    CPPUNIT_ASSERT_EQUAL("part=0"_ostr, popDeltaParts(aView2));

    // Insert a sparkline group in E1:E2 and another one in G5 and G7.
    ScDocFunc& rDocFunc = pDocShell->GetDocFunc();
    auto pGroup1 = std::make_shared<sc::SparklineGroup>();
    CPPUNIT_ASSERT(rDocFunc.InsertSparklines(ScRange(0, 0, 0, 2, 1, 0), ScRange(4, 0, 0, 4, 1, 0),
                                             pGroup1)); // E1:E2
    auto pGroup2 = std::make_shared<sc::SparklineGroup>();
    CPPUNIT_ASSERT(rDocFunc.InsertSparklines(ScRange(0, 4, 0, 2, 4, 0), ScRange(6, 4, 0, 6, 4, 0),
                                             pGroup2)); // G5
    CPPUNIT_ASSERT(rDocFunc.InsertSparklines(ScRange(0, 6, 0, 2, 6, 0), ScRange(6, 6, 0, 6, 6, 0),
                                             pGroup2)); // G7
    Scheduler::ProcessEventsToIdle();
    CPPUNIT_ASSERT_EQUAL("part=0, part=0, part=0"_ostr, popDeltaParts(aView1));
    CPPUNIT_ASSERT_EQUAL("part=0, part=0, part=0"_ostr, popDeltaParts(aView2));

    // The cursor is in none of them.  A cursor move is no change to the inventory.
    pView->SetCursor(9, 9); // J10
    Scheduler::ProcessEventsToIdle();
    CPPUNIT_ASSERT_EQUAL(""_ostr, popDeltaParts(aView1));
    CPPUNIT_ASSERT_EQUAL(""_ostr, popDeltaParts(aView2));

    aTree = getCommandResponse(*pModelObj, ".uno:SheetInventory?part=0");
    CPPUNIT_ASSERT_EQUAL(getPartId(*pDoc, 0), aTree.get<std::string>("commandValues.partId"));

    // "tables": {"Table1": {"range": [0, 0, 2, 3], "editable": true}}
    const boost::property_tree::ptree& rTables = aTree.get_child("commandValues.tables");
    CPPUNIT_ASSERT_EQUAL(std::size_t(1), rTables.size());
    CPPUNIT_ASSERT_EQUAL(std::string("Table1"), rTables.front().first);
    const ScRange aExpectedTable(0, 0, 0, 2, 3, 0);
    CPPUNIT_ASSERT_EQUAL(aExpectedTable, toRange(rTables.front().second.get_child("range")));
    CPPUNIT_ASSERT(rTables.front().second.get<bool>("editable"));

    // Neighboring cells of a group are combined, but separate ones are not.
    std::vector<std::vector<ScRange>> aExpectedGroups
        // group1: E1:E2, group2: G5, G7
        = { { ScRange(4, 0, 0, 4, 1, 0) }, { ScRange(6, 4, 0), ScRange(6, 6, 0) } };
    assertSparklineGroupsEqual(aExpectedGroups, getSparklineGroups(*pModelObj));

    // Each group should be under its UUID.
    std::vector<std::string> aExpectedGroupKeys = { std::string(pGroup1->getID().getString()),
                                                    std::string(pGroup2->getID().getString()) };
    std::sort(aExpectedGroupKeys.begin(), aExpectedGroupKeys.end());
    CPPUNIT_ASSERT_EQUAL(aExpectedGroupKeys,
                         getKeys(aTree.get_child("commandValues.sparklineGroups")));

    // Insert a row above G5 to move group2 down by one row, below the table.
    CPPUNIT_ASSERT(rDocFunc.InsertCells(ScRange(0, 4, 0, pDoc->MaxCol(), 4, 0), nullptr,
                                        INS_INSROWS_BEFORE, /*bRecord*/ true, /*bApi*/ true));
    Scheduler::ProcessEventsToIdle();
    CPPUNIT_ASSERT_EQUAL("part=0"_ostr, popDeltaParts(aView1));
    CPPUNIT_ASSERT_EQUAL("part=0"_ostr, popDeltaParts(aView2));
    // group1: E1:E2, group2: G6, G8
    aExpectedGroups = { { ScRange(4, 0, 0, 4, 1, 0) }, { ScRange(6, 5, 0), ScRange(6, 7, 0) } };
    assertSparklineGroupsEqual(aExpectedGroups, getSparklineGroups(*pModelObj));

    // Ungrouping G6:G8 gives each of its sparklines a group of its own.
    CPPUNIT_ASSERT(rDocFunc.UngroupSparklines(ScRange(6, 5, 0, 6, 7, 0)));
    Scheduler::ProcessEventsToIdle();
    CPPUNIT_ASSERT_EQUAL("part=0"_ostr, popDeltaParts(aView1));
    CPPUNIT_ASSERT_EQUAL("part=0"_ostr, popDeltaParts(aView2));
    // group1: E1:E2, group2: G6, group3: G8
    aExpectedGroups = { { ScRange(4, 0, 0, 4, 1, 0) }, { ScRange(6, 5, 0) }, { ScRange(6, 7, 0) } };
    assertSparklineGroupsEqual(aExpectedGroups, getSparklineGroups(*pModelObj));

    // E1 pasted into I1:I2 adds both cells to group1.
    dispatchCommand(mxComponent, u".uno:GoToCell"_ustr,
                    { comphelper::makePropertyValue(u"ToPoint"_ustr, u"$E$1"_ustr) });
    dispatchCommand(mxComponent, u".uno:Copy"_ustr, {});
    dispatchCommand(mxComponent, u".uno:GoToCell"_ustr,
                    { comphelper::makePropertyValue(u"ToPoint"_ustr, u"$I$1:$I$2"_ustr) });
    dispatchCommand(mxComponent, u".uno:Paste"_ustr, {});
    Scheduler::ProcessEventsToIdle();
    CPPUNIT_ASSERT_EQUAL("part=0"_ostr, popDeltaParts(aView1));
    CPPUNIT_ASSERT_EQUAL("part=0"_ostr, popDeltaParts(aView2));
    // group1: E1:E2, I1:I2, group2: G6, group3: G8
    aExpectedGroups = { { ScRange(4, 0, 0, 4, 1, 0), ScRange(8, 0, 0, 8, 1, 0) },
                        { ScRange(6, 5, 0) },
                        { ScRange(6, 7, 0) } };
    assertSparklineGroupsEqual(aExpectedGroups, getSparklineGroups(*pModelObj));
    pView->SetCursor(9, 9); // J10
    Scheduler::ProcessEventsToIdle();

    // Merge L1:M2 and L4:N4.  Each merge is an inventory change.
    ScCellMergeOption aMerge1(11, 0, 12, 1); // L1:M2
    aMerge1.maTabs.insert(0);
    CPPUNIT_ASSERT(rDocFunc.MergeCells(aMerge1, false, true, true));
    ScCellMergeOption aMerge2(11, 3, 13, 3); // L4:N4
    aMerge2.maTabs.insert(0);
    CPPUNIT_ASSERT(rDocFunc.MergeCells(aMerge2, false, true, true));
    Scheduler::ProcessEventsToIdle();
    CPPUNIT_ASSERT_EQUAL("part=0, part=0"_ostr, popDeltaParts(aView1));
    CPPUNIT_ASSERT_EQUAL("part=0, part=0"_ostr, popDeltaParts(aView2));
    aTree = getCommandResponse(*pModelObj, ".uno:SheetInventory?part=0");
    // "mergedCells": {"R1C12": {"range": [11, 0, 12, 1]}, "R4C12": {"range": [11, 3, 13, 3]}}
    const boost::property_tree::ptree& rMergedCells
        = aTree.get_child("commandValues.mergedCells");
    const std::vector<std::string> aExpectedKeys = { "R1C12", "R4C12" };
    CPPUNIT_ASSERT_EQUAL(aExpectedKeys, getKeys(rMergedCells));
    std::vector<ScRange> aMergedCells = getMergedCells(rMergedCells);
    std::vector<ScRange> aExpectedMergedCells
        = { ScRange(11, 0, 0, 12, 1, 0), ScRange(11, 3, 0, 13, 3, 0) };
    assertRangesEqual(aExpectedMergedCells, aMergedCells);

    // Unmerge L1:M2, which leaves L4:N4.
    CPPUNIT_ASSERT(rDocFunc.UnmergeCells(aMerge1, true, nullptr));
    Scheduler::ProcessEventsToIdle();
    CPPUNIT_ASSERT_EQUAL("part=0"_ostr, popDeltaParts(aView1));
    CPPUNIT_ASSERT_EQUAL("part=0"_ostr, popDeltaParts(aView2));
    aTree = getCommandResponse(*pModelObj, ".uno:SheetInventory?part=0");
    aMergedCells = getMergedCells(aTree.get_child("commandValues.mergedCells"));
    aExpectedMergedCells = { ScRange(11, 3, 0, 13, 3, 0) };
    assertRangesEqual(aExpectedMergedCells, aMergedCells);

    // A protected sheet makes the table non-editable, which is still listed,
    // and is an inventory change.
    ScTableProtection aProtection;
    aProtection.setProtected(true);
    pDocShell->GetDocFunc().ProtectSheet(0, aProtection);
    Scheduler::ProcessEventsToIdle();
    CPPUNIT_ASSERT_EQUAL("part=0"_ostr, popDeltaParts(aView1));
    CPPUNIT_ASSERT_EQUAL("part=0"_ostr, popDeltaParts(aView2));
    aTree = getCommandResponse(*pModelObj, ".uno:SheetInventory?part=0");
    const boost::property_tree::ptree& rLockedTables = aTree.get_child("commandValues.tables");
    CPPUNIT_ASSERT_EQUAL(std::size_t(1), rLockedTables.size());
    CPPUNIT_ASSERT(!rLockedTables.front().second.get<bool>("editable"));

    // Insert a sheet in front to move the table to part 1.  The sheet keeps
    // its UUID, so the inventory of no sheet should change.
    const std::string aTablePartId = getPartId(*pDoc, 0);
    CPPUNIT_ASSERT(pDocShell->GetDocFunc().InsertTable(0, u"Sheet0"_ustr, /*bRecord*/ true,
                                                       /*bApi*/ true));
    Scheduler::ProcessEventsToIdle();
    CPPUNIT_ASSERT_EQUAL(""_ostr, popDeltaParts(aView1));
    CPPUNIT_ASSERT_EQUAL(""_ostr, popDeltaParts(aView2));
    aTree = getCommandResponse(*pModelObj, ".uno:SheetInventory?part=1");
    CPPUNIT_ASSERT_EQUAL(aTablePartId, aTree.get<std::string>("commandValues.partId"));
    CPPUNIT_ASSERT_EQUAL(std::size_t(1), aTree.get_child("commandValues.tables").size());

    // The new sheet has its own, empty, inventory.  Other parameters are ignored.
    aTree = getCommandResponse(*pModelObj, ".uno:SheetInventory?foo=bar&part=0");
    CPPUNIT_ASSERT_EQUAL(getPartId(*pDoc, 0), aTree.get<std::string>("commandValues.partId"));
    CPPUNIT_ASSERT(aTree.get_child("commandValues.tables").empty());
    CPPUNIT_ASSERT(aTree.get_child("commandValues.sparklineGroups").empty());
    CPPUNIT_ASSERT(aTree.get_child("commandValues.mergedCells").empty());
    CPPUNIT_ASSERT(aTree.get_child("commandValues.dynamicArrays").empty());

    // No values for a part that is not a sheet, or without one.
    aTree = getCommandResponse(*pModelObj, ".uno:SheetInventory?part=5");
    CPPUNIT_ASSERT(!aTree.get_child_optional("commandValues"));
    aTree = getCommandResponse(*pModelObj, ".uno:SheetInventory");
    CPPUNIT_ASSERT(!aTree.get_child_optional("commandValues"));
}

// The inventory of a sheet holds every dynamic array that fills or needs more than one cell.  An
// array gets its size when its formula is calculated, which a tile paint does.
CPPUNIT_TEST_FIXTURE(ScTiledRenderingTest, testDynamicArrayInventory)
{
    ScModelObj* pModelObj = createDoc("empty.ods");
    CPPUNIT_ASSERT(pModelObj);
    ScTabViewShell* pView = dynamic_cast<ScTabViewShell*>(SfxViewShell::Current());
    CPPUNIT_ASSERT(pView);
    ScTestViewCallback aView;

    // Enter a formula in a cell and paint the tile with it,
    // to trigger re-calculation on A1:C15.
    auto enterFormula = [pModelObj, pView](SCCOL nCol, SCROW nRow, const OUString& rFormula) {
        pView->SetCursor(nCol, nRow);
        pView->EnterDataToCurrentCell(rFormula, true);
        Scheduler::ProcessEventsToIdle();
        // A tile of this size covers A1:C15.
        getTile(pModelObj, 0, 0, 3840, 3840);
        Scheduler::ProcessEventsToIdle();
    };

    // Get the dynamic arrays of sheet 0.
    auto getDynamicArrays = [pModelObj]() {
        const boost::property_tree::ptree aTree
            = getCommandResponse(*pModelObj, ".uno:SheetInventory?part=0");
        return aTree.get_child("commandValues.dynamicArrays");
    };

    // Pull the full inventory once to switch on the change notifications.  No
    // array yet.
    CPPUNIT_ASSERT(getDynamicArrays().empty());

    // Enter an array in A1 that fills A1:A5.
    enterFormula(0, 0, u"=SEQUENCE(5)"_ustr);
    // {"partId": "<id>",
    //  "dynamicArrays": {"R1C1": {"range": [0, 0, 0, 4], "blocked": false}}}
    boost::property_tree::ptree aDelta = getLastDelta(aView, 0);
    CPPUNIT_ASSERT_EQUAL(ScRange(0, 0, 0, 0, 4, 0),
                         toRange(aDelta.get_child("dynamicArrays.R1C1.range")));
    CPPUNIT_ASSERT(!aDelta.get<bool>("dynamicArrays.R1C1.blocked"));
    CPPUNIT_ASSERT_EQUAL("part=0"_ostr, popDeltaParts(aView));
    // "dynamicArrays": {"R1C1": {"range": [0, 0, 0, 4], "blocked": false}}
    boost::property_tree::ptree aArrays = getDynamicArrays();
    std::vector<std::string> aExpectedKeys = { "R1C1" };
    CPPUNIT_ASSERT_EQUAL(aExpectedKeys, getKeys(aArrays));
    CPPUNIT_ASSERT_EQUAL(ScRange(0, 0, 0, 0, 4, 0), toRange(aArrays.get_child("R1C1.range")));
    CPPUNIT_ASSERT(!aArrays.get<bool>("R1C1.blocked"));

    // Enter a 'x' in C3, then try entering an array in C1 that expands to
    // C1:C5.  It errors with #SPILL! because C3 is in the way.
    pView->SetCursor(2, 2); // C3
    pView->EnterDataToCurrentCell(u"x"_ustr, true);
    Scheduler::ProcessEventsToIdle();
    CPPUNIT_ASSERT_EQUAL(""_ostr, popDeltaParts(aView));
    enterFormula(2, 0, u"=SEQUENCE(5)"_ustr); // C1
    // {"partId": "<id>",
    //  "dynamicArrays": {"R1C3": {"range": [2, 0, 2, 4], "blocked": true}}}
    aDelta = getLastDelta(aView, 0);
    CPPUNIT_ASSERT_EQUAL(ScRange(2, 0, 0, 2, 4, 0),
                         toRange(aDelta.get_child("dynamicArrays.R1C3.range")));
    CPPUNIT_ASSERT(aDelta.get<bool>("dynamicArrays.R1C3.blocked"));
    CPPUNIT_ASSERT_EQUAL("part=0"_ostr, popDeltaParts(aView));
    // "R1C3": {"range": [2, 0, 2, 4], "blocked": true}
    aArrays = getDynamicArrays();
    aExpectedKeys = { "R1C1", "R1C3" }; // NB: sorted
    CPPUNIT_ASSERT_EQUAL(aExpectedKeys, getKeys(aArrays));
    CPPUNIT_ASSERT_EQUAL(ScRange(2, 0, 0, 2, 4, 0), toRange(aArrays.get_child("R1C3.range")));
    CPPUNIT_ASSERT(aArrays.get<bool>("R1C3.blocked"));

    // Clear C3.  The array in C1 is no longer blocked.
    pView->SetCursor(2, 2); // C3
    dispatchCommand(mxComponent, u".uno:ClearContents"_ustr, {});
    Scheduler::ProcessEventsToIdle();
    getTile(pModelObj, 0, 0, 3840, 3840); // trigger recalc
    Scheduler::ProcessEventsToIdle();
    // {"partId": "<id>", "dynamicArrays": {"R1C3": {"blocked": false}}}
    aDelta = getLastDelta(aView, 0);
    CPPUNIT_ASSERT_EQUAL(std::size_t(1), aDelta.get_child("dynamicArrays.R1C3").size());
    CPPUNIT_ASSERT(!aDelta.get<bool>("dynamicArrays.R1C3.blocked"));
    CPPUNIT_ASSERT_EQUAL("part=0"_ostr, popDeltaParts(aView));
    aArrays = getDynamicArrays();
    CPPUNIT_ASSERT_EQUAL(aExpectedKeys, getKeys(aArrays));
    CPPUNIT_ASSERT_EQUAL(ScRange(2, 0, 0, 2, 4, 0), toRange(aArrays.get_child("R1C3.range")));
    CPPUNIT_ASSERT(!aArrays.get<bool>("R1C3.blocked"));

    // A formula with a result of one cell is not listed.
    enterFormula(1, 0, u"=SEQUENCE(1)"_ustr);
    CPPUNIT_ASSERT_EQUAL(aExpectedKeys, getKeys(getDynamicArrays()));
    CPPUNIT_ASSERT_EQUAL(""_ostr, popDeltaParts(aView));

    // Enter an array in B11 that takes its size from B10.  It fills B11:B12.
    enterFormula(1, 9, u"2"_ustr); // B10
    enterFormula(1, 10, u"=SEQUENCE(B10)"_ustr); // B11
    // {"partId": "<id>",
    //  "dynamicArrays": {"R11C2": {"range": [1, 10, 1, 11], "blocked": false}}}
    aDelta = getLastDelta(aView, 0);
    CPPUNIT_ASSERT_EQUAL(ScRange(1, 10, 0, 1, 11, 0),
                         toRange(aDelta.get_child("dynamicArrays.R11C2.range")));
    CPPUNIT_ASSERT_EQUAL("part=0"_ostr, popDeltaParts(aView));

    // Change B10 to 3 to grow the array to B11:B13.  Only its range changes.
    enterFormula(1, 9, u"3"_ustr); // B10
    // {"partId": "<id>", "dynamicArrays": {"R11C2": {"range": [1, 10, 1, 12]}}}
    aDelta = getLastDelta(aView, 0);
    {
        const auto aNode = aDelta.get_child("dynamicArrays.R11C2");
        CPPUNIT_ASSERT_EQUAL(std::size_t(1), aNode.size());
        CPPUNIT_ASSERT_EQUAL(ScRange(1, 10, 0, 1, 12, 0), toRange(aNode.get_child("range")));
        CPPUNIT_ASSERT_EQUAL(std::size_t(0), aNode.count("blocked"));
    }
    CPPUNIT_ASSERT_EQUAL("part=0"_ostr, popDeltaParts(aView));

    // Undo the change of B10 to shrink the array back to B11:B12.
    dispatchCommand(mxComponent, u".uno:Undo"_ustr, {});
    Scheduler::ProcessEventsToIdle();
    getTile(pModelObj, 0, 0, 3840, 3840); // trigger recalc
    Scheduler::ProcessEventsToIdle();
    // {"partId": "<id>", "dynamicArrays": {"R11C2": {"range": [1, 10, 1, 11]}}}
    aDelta = getLastDelta(aView, 0);
    {
        const auto aNode = aDelta.get_child("dynamicArrays.R11C2");
        CPPUNIT_ASSERT_EQUAL(std::size_t(1), aNode.size());
        CPPUNIT_ASSERT_EQUAL(ScRange(1, 10, 0, 1, 11, 0), toRange(aNode.get_child("range")));
        CPPUNIT_ASSERT_EQUAL(std::size_t(0), aNode.count("blocked"));
    }
    CPPUNIT_ASSERT_EQUAL("part=0"_ostr, popDeltaParts(aView));

    // Check that no change was sent as an invalidation.
    CPPUNIT_ASSERT_EQUAL(""_ostr, popInvalidations(aView));
}

// The delta between two inventories of a sheet holds a new entry whole, a
// changed entry with its changed values only, and a removed entry as null.
CPPUNIT_TEST_FIXTURE(ScTiledRenderingTest, testSheetInventoryDelta)
{
    // Write the delta between two inventories of a sheet and read it back.
    const tools::Guid aTabId(tools::Guid::Generate);
    auto getDelta = [&aTabId](const sc::SheetInventory& rOld, const sc::SheetInventory& rNew) {
        tools::JsonWriter aWriter;
        sc::writeSheetInventoryDelta(aWriter, aTabId, rOld, rNew);
        std::stringstream aStream(std::string(aWriter.finishAndGetAsOString()));
        boost::property_tree::ptree aTree;
        boost::property_tree::read_json(aStream, aTree);
        return aTree;
    };

    // Get the keys of the entries of one kind in a delta.
    auto getKeySet = [](const boost::property_tree::ptree& rEntries) {
        std::set<std::string> aKeys;
        for (const auto& [rKey, rEntry] : rEntries)
            aKeys.insert(rKey);
        return aKeys;
    };

    const sc::Address2D aA10(0, 9);
    const sc::Address2D aC10(2, 9);
    const sc::Address2D aE10(4, 9);
    const sc::Address2D aL1(11, 0);

    sc::SheetInventory aOld;
    aOld.aTables[u"Table1"_ustr] = { sc::Range2D(0, 0, 2, 3), true }; // A1:C4
    aOld.aTables[u"Table2"_ustr] = { sc::Range2D(4, 0, 5, 3), true }; // E1:F4
    aOld.aSparklineGroups["{group1}"_ostr] = { sc::Range2D(7, 0, 7, 1) }; // H1:H2
    aOld.aMergedCells[aL1] = sc::Range2D(11, 0, 12, 1); // L1:M2
    aOld.aDynamicArrays[aA10] = { sc::Range2D(0, 9, 0, 13), false }; // A10:A14
    aOld.aDynamicArrays[aC10] = { sc::Range2D(2, 9, 2, 13), true }; // C10:C14

    // Two equal inventories should give a delta with the sheet only.
    // {"partId": "<id>"}
    boost::property_tree::ptree aDelta = getDelta(aOld, aOld);
    CPPUNIT_ASSERT_EQUAL(std::size_t(1), aDelta.size());
    CPPUNIT_ASSERT_EQUAL(std::string(aTabId.getString()), aDelta.get<std::string>("partId"));

    // Make Table1 read-only, remove Table2 and add Table3 in E1:F2.
    sc::SheetInventory aNew = aOld;
    aNew.aTables[u"Table1"_ustr].bEditable = false;
    aNew.aTables.erase(u"Table2"_ustr);
    aNew.aTables[u"Table3"_ustr] = { sc::Range2D(4, 0, 5, 1), true };
    // Add H4 to the sparkline group.
    aNew.aSparklineGroups["{group1}"_ostr].emplace_back(7, 3);
    // Grow the array in A10 to A10:A20, unblock the one in C10 and add one
    // in E10:E11.  The merged cell stays.
    aNew.aDynamicArrays[aA10].aRange = sc::Range2D(0, 9, 0, 19);
    aNew.aDynamicArrays[aC10].bBlocked = false;
    aNew.aDynamicArrays[aE10] = { sc::Range2D(4, 9, 4, 10), false };

    // {"partId": "<id>",
    //  "tables": {"Table1": {"editable": false},
    //             "Table2": null,
    //             "Table3": {"range": [4, 0, 5, 1], "editable": true}},
    //  "sparklineGroups": {"{group1}": {"ranges": [[7, 0, 7, 1], [7, 3, 7, 3]]}},
    //  "dynamicArrays": {"R10C1": {"range": [0, 9, 0, 19]},
    //                    "R10C3": {"blocked": false},
    //                    "R10C5": {"range": [4, 9, 4, 10], "blocked": false}}}
    aDelta = getDelta(aOld, aNew);
    CPPUNIT_ASSERT_EQUAL(std::string(aTabId.getString()), aDelta.get<std::string>("partId"));

    // A kind with no change should not be in the delta.
    const std::set<std::string> aKinds = getKeySet(aDelta);
    CPPUNIT_ASSERT_EQUAL(std::size_t(4), aKinds.size());
    CPPUNIT_ASSERT(aKinds.contains("tables"));
    CPPUNIT_ASSERT(aKinds.contains("sparklineGroups"));
    CPPUNIT_ASSERT(aKinds.contains("dynamicArrays"));
    CPPUNIT_ASSERT(!aKinds.contains("mergedCells"));

    // Check the changed, the new and the removed table.
    const boost::property_tree::ptree& rTables = aDelta.get_child("tables");
    CPPUNIT_ASSERT_EQUAL(std::size_t(3), rTables.size());
    const boost::property_tree::ptree& rTable1 = rTables.get_child("Table1");
    CPPUNIT_ASSERT_EQUAL(std::size_t(1), rTable1.size());
    CPPUNIT_ASSERT(!rTable1.get<bool>("editable"));
    const boost::property_tree::ptree& rTable3 = rTables.get_child("Table3");
    CPPUNIT_ASSERT_EQUAL(std::size_t(2), rTable3.size());
    CPPUNIT_ASSERT_EQUAL(ScRange(4, 0, 0, 5, 1, 0), toRange(rTable3.get_child("range")));
    CPPUNIT_ASSERT(rTable3.get<bool>("editable"));
    CPPUNIT_ASSERT_EQUAL(std::string("null"), rTables.get<std::string>("Table2"));

    // The ranges of a changed sparkline group should be there as a whole.
    const boost::property_tree::ptree& rGroups = aDelta.get_child("sparklineGroups");
    CPPUNIT_ASSERT_EQUAL(std::size_t(1), rGroups.size());
    const std::vector<ScRange> aGroupRanges = toRanges(rGroups.get_child("{group1}.ranges"));
    const std::vector<ScRange> aExpectedGroupRanges
        = { ScRange(7, 0, 0, 7, 1, 0), ScRange(7, 3, 0) };
    assertRangesEqual(aExpectedGroupRanges, aGroupRanges);

    // Check the resized, the unblocked and the new array.
    const boost::property_tree::ptree& rArrays = aDelta.get_child("dynamicArrays");
    CPPUNIT_ASSERT_EQUAL(std::size_t(3), rArrays.size());
    const boost::property_tree::ptree& rResized = rArrays.get_child("R10C1");
    CPPUNIT_ASSERT_EQUAL(std::size_t(1), rResized.size());
    CPPUNIT_ASSERT_EQUAL(ScRange(0, 9, 0, 0, 19, 0), toRange(rResized.get_child("range")));
    const boost::property_tree::ptree& rUnblocked = rArrays.get_child("R10C3");
    CPPUNIT_ASSERT_EQUAL(std::size_t(1), rUnblocked.size());
    CPPUNIT_ASSERT(!rUnblocked.get<bool>("blocked"));
    const boost::property_tree::ptree& rNewArray = rArrays.get_child("R10C5");
    CPPUNIT_ASSERT_EQUAL(std::size_t(2), rNewArray.size());
    CPPUNIT_ASSERT_EQUAL(ScRange(4, 9, 0, 4, 10, 0), toRange(rNewArray.get_child("range")));
    CPPUNIT_ASSERT(!rNewArray.get<bool>("blocked"));

    // Remove the merged cell in L1:M2.
    // {"partId": "<id>", "mergedCells": {"R1C12": null}}
    aOld = aNew;
    aNew.aMergedCells.erase(aL1);
    aDelta = getDelta(aOld, aNew);
    CPPUNIT_ASSERT_EQUAL(std::size_t(2), aDelta.size());
    CPPUNIT_ASSERT_EQUAL(std::string("null"), aDelta.get<std::string>("mergedCells.R1C12"));

    // Merge N4:O5.
    // {"partId": "<id>", "mergedCells": {"R4C14": {"range": [13, 3, 14, 4]}}}
    aOld = aNew;
    const sc::Address2D aN4(13, 3);
    aNew.aMergedCells[aN4] = sc::Range2D(13, 3, 14, 4);
    aDelta = getDelta(aOld, aNew);
    CPPUNIT_ASSERT_EQUAL(std::size_t(2), aDelta.size());
    CPPUNIT_ASSERT_EQUAL(ScRange(13, 3, 0, 14, 4, 0),
                         toRange(aDelta.get_child("mergedCells.R4C14.range")));
}

/**
 * A change to the inventory of a sheet is pushed to every view as a delta.  A
 * large change is sent as an invalidation.
 */
CPPUNIT_TEST_FIXTURE(ScTiledRenderingTest, testSheetInventoryDeltaCallback)
{
    ScModelObj* pModelObj = createDoc("empty.ods");
    CPPUNIT_ASSERT(pModelObj);
    auto pDocShell = dynamic_cast<ScDocShell*>(pModelObj->GetEmbeddedObject());
    CPPUNIT_ASSERT(pDocShell);
    ScTestViewCallback aView1;
    KitHelper::createView();
    ScTestViewCallback aView2;

    // Pull the full inventory once to switch on the change notifications.
    getCommandResponse(*pModelObj, ".uno:SheetInventory?part=0");

    // Insert a styled table in A1:C4.  The new entry should have all its
    // values.
    ScDBDocFunc aFunc(*pDocShell);
    CPPUNIT_ASSERT(aFunc.AddDBTable(u"Table1"_ustr, ScRange(0, 0, 0, 2, 3, 0), true, true, true,
                                    u"TableStyleMedium2"_ustr));
    Scheduler::ProcessEventsToIdle();
    // {"partId": "<id>",
    //  "tables": {"Table1": {"range": [0, 0, 2, 3], "editable": true}}}
    boost::property_tree::ptree aDelta = getLastDelta(aView1, 0);
    CPPUNIT_ASSERT_EQUAL(std::size_t(2), aDelta.size());
    CPPUNIT_ASSERT_EQUAL(ScRange(0, 0, 0, 2, 3, 0),
                         toRange(aDelta.get_child("tables.Table1.range")));
    CPPUNIT_ASSERT(aDelta.get<bool>("tables.Table1.editable"));
    CPPUNIT_ASSERT_EQUAL("part=0"_ostr, popDeltaParts(aView1));
    CPPUNIT_ASSERT_EQUAL("part=0"_ostr, popDeltaParts(aView2));

    // Rename the table.  The old name should be removed and the new one
    // added.
    CPPUNIT_ASSERT(aFunc.RenameDBRange(u"Table1"_ustr, u"Sales"_ustr));
    Scheduler::ProcessEventsToIdle();
    // {"partId": "<id>",
    //  "tables": {"Sales": {"range": [0, 0, 2, 3], "editable": true},
    //             "Table1": null}}
    aDelta = getLastDelta(aView1, 0);
    CPPUNIT_ASSERT_EQUAL(std::size_t(2), aDelta.get_child("tables").size());
    CPPUNIT_ASSERT_EQUAL(std::string("null"), aDelta.get<std::string>("tables.Table1"));
    CPPUNIT_ASSERT_EQUAL(ScRange(0, 0, 0, 2, 3, 0),
                         toRange(aDelta.get_child("tables.Sales.range")));
    CPPUNIT_ASSERT(aDelta.get<bool>("tables.Sales.editable"));
    CPPUNIT_ASSERT_EQUAL("part=0"_ostr, popDeltaParts(aView1));
    CPPUNIT_ASSERT_EQUAL("part=0"_ostr, popDeltaParts(aView2));

    // Merge L1:M2, then unmerge it.
    ScDocFunc& rDocFunc = pDocShell->GetDocFunc();
    ScCellMergeOption aMerge(11, 0, 12, 1); // L1:M2
    aMerge.maTabs.insert(0);
    CPPUNIT_ASSERT(rDocFunc.MergeCells(aMerge, false, true, true));
    Scheduler::ProcessEventsToIdle();
    // {"partId": "<id>", "mergedCells": {"R1C12": {"range": [11, 0, 12, 1]}}}
    aDelta = getLastDelta(aView1, 0);
    CPPUNIT_ASSERT_EQUAL(std::size_t(2), aDelta.size());
    CPPUNIT_ASSERT_EQUAL(ScRange(11, 0, 0, 12, 1, 0),
                         toRange(aDelta.get_child("mergedCells.R1C12.range")));
    CPPUNIT_ASSERT_EQUAL("part=0"_ostr, popDeltaParts(aView1));
    CPPUNIT_ASSERT_EQUAL("part=0"_ostr, popDeltaParts(aView2));
    CPPUNIT_ASSERT(rDocFunc.UnmergeCells(aMerge, true, nullptr));
    Scheduler::ProcessEventsToIdle();
    // {"partId": "<id>", "mergedCells": {"R1C12": null}}
    aDelta = getLastDelta(aView1, 0);
    CPPUNIT_ASSERT_EQUAL(std::size_t(2), aDelta.size());
    CPPUNIT_ASSERT_EQUAL(std::string("null"), aDelta.get<std::string>("mergedCells.R1C12"));
    CPPUNIT_ASSERT_EQUAL("part=0"_ostr, popDeltaParts(aView1));
    CPPUNIT_ASSERT_EQUAL("part=0"_ostr, popDeltaParts(aView2));

    // Protect the sheet to make the table read-only.  Only the changed value
    // of the table should be sent.
    ScTableProtection aProtection;
    aProtection.setProtected(true);
    rDocFunc.ProtectSheet(0, aProtection);
    Scheduler::ProcessEventsToIdle();
    // {"partId": "<id>", "tables": {"Sales": {"editable": false}}}
    aDelta = getLastDelta(aView1, 0);
    {
        const auto aNode = aDelta.get_child("tables.Sales");
        CPPUNIT_ASSERT_EQUAL(std::size_t(1), aNode.size());
        CPPUNIT_ASSERT_EQUAL(std::size_t(1), aNode.count("editable"));
        CPPUNIT_ASSERT(!aNode.get<bool>("editable"));
    }
    CPPUNIT_ASSERT_EQUAL("part=0"_ostr, popDeltaParts(aView1));
    CPPUNIT_ASSERT_EQUAL("part=0"_ostr, popDeltaParts(aView2));

    // Insert a sheet in front to move the table to part 1.  The sheet keeps
    // its UUID, so no delta should be sent.
    const std::string aTablePartId = getPartId(pDocShell->GetDocument(), 0);
    CPPUNIT_ASSERT(rDocFunc.InsertTable(0, u"Sheet0"_ustr, true, true));
    Scheduler::ProcessEventsToIdle();
    CPPUNIT_ASSERT_EQUAL(""_ostr, popDeltaParts(aView1));
    CPPUNIT_ASSERT_EQUAL(""_ostr, popDeltaParts(aView2));

    // Unprotect the moved sheet.  The delta should name the sheet by the
    // same UUID as before the move.
    aProtection.setProtected(false);
    rDocFunc.ProtectSheet(1, aProtection);
    Scheduler::ProcessEventsToIdle();
    // {"partId": "<id>", "tables": {"Sales": {"editable": true}}}
    aDelta = getLastDelta(aView1, 1);
    CPPUNIT_ASSERT_EQUAL(aTablePartId, aDelta.get<std::string>("partId"));
    CPPUNIT_ASSERT(aDelta.get<bool>("tables.Sales.editable"));
    CPPUNIT_ASSERT_EQUAL("part=1"_ostr, popDeltaParts(aView1));
    CPPUNIT_ASSERT_EQUAL("part=1"_ostr, popDeltaParts(aView2));

    // Check that no change was sent as an invalidation.
    CPPUNIT_ASSERT_EQUAL(""_ostr, popInvalidations(aView1));
    CPPUNIT_ASSERT_EQUAL(""_ostr, popInvalidations(aView2));
}

/**
 * An ungrouped sparkline group is pushed to every view as a delta.  A change
 * of more than 100 entries is sent as an invalidation.
 */
CPPUNIT_TEST_FIXTURE(ScTiledRenderingTest, testSheetInventoryDeltaSparklines)
{
    ScModelObj* pModelObj = createDoc("empty.ods");
    CPPUNIT_ASSERT(pModelObj);
    auto pDocShell = dynamic_cast<ScDocShell*>(pModelObj->GetEmbeddedObject());
    CPPUNIT_ASSERT(pDocShell);
    ScDocFunc& rDocFunc = pDocShell->GetDocFunc();
    ScTestViewCallback aView1;
    KitHelper::createView();
    ScTestViewCallback aView2;

    // Pull the full inventory once to switch on the change notifications.
    getCommandResponse(*pModelObj, ".uno:SheetInventory?part=0");

    // Insert a sparkline group in G1:G3.
    auto pSmallGroup = std::make_shared<sc::SparklineGroup>();
    CPPUNIT_ASSERT(rDocFunc.InsertSparklines(ScRange(0, 0, 0, 2, 2, 0), ScRange(6, 0, 0, 6, 2, 0),
                                             pSmallGroup));
    Scheduler::ProcessEventsToIdle();
    // {"partId": "<id>",
    //  "sparklineGroups": {"<UUID>": {"ranges": [[6, 0, 6, 2]]}}}
    boost::property_tree::ptree aDelta = getLastDelta(aView1, 0);
    {
        // Check that the only entry is under the UUID of the group.
        const auto aGroups = aDelta.get_child("sparklineGroups");
        CPPUNIT_ASSERT_EQUAL(std::size_t(1), aGroups.size());
        const auto& [rKey, rNode] = aGroups.front();
        const std::string aUuid(pSmallGroup->getID().getString());
        CPPUNIT_ASSERT_EQUAL(aUuid, rKey);

        CPPUNIT_ASSERT_EQUAL(std::size_t(1), rNode.size());
        const std::vector<ScRange> aExpectedRanges = { ScRange(6, 0, 0, 6, 2, 0) };
        assertRangesEqual(aExpectedRanges, toRanges(rNode.get_child("ranges")));
    }
    CPPUNIT_ASSERT_EQUAL("part=0"_ostr, popDeltaParts(aView1));
    CPPUNIT_ASSERT_EQUAL("part=0"_ostr, popDeltaParts(aView2));

    // Ungroup it to give each of the three sparklines a group of its own.
    CPPUNIT_ASSERT(rDocFunc.UngroupSparklines(ScRange(6, 0, 0, 6, 2, 0)));
    Scheduler::ProcessEventsToIdle();
    // {"partId": "<id>",
    //  "sparklineGroups": {"<new UUID>": {"ranges": [[6, 0, 6, 0]]},
    //                      "<new UUID>": {"ranges": [[6, 1, 6, 1]]},
    //                      "<new UUID>": {"ranges": [[6, 2, 6, 2]]},
    //                      "<old UUID>": null}}
    aDelta = getLastDelta(aView1, 0);
    {
        const auto aGroups = aDelta.get_child("sparklineGroups");
        CPPUNIT_ASSERT_EQUAL(std::size_t(4), aGroups.size());

        // Check that the old group is removed, and collect the cells of the
        // new ones.
        const std::string aOldUuid(pSmallGroup->getID().getString());
        std::size_t nRemoved = 0;
        std::set<ScRange> aNewCells;
        for (const auto& [rKey, rNode] : aGroups)
        {
            if (rKey == aOldUuid)
            {
                CPPUNIT_ASSERT_EQUAL(std::string("null"), rNode.data());
                ++nRemoved;
                continue;
            }

            const std::vector<ScRange> aRanges = toRanges(rNode.get_child("ranges"));
            CPPUNIT_ASSERT_EQUAL(std::size_t(1), aRanges.size());
            aNewCells.insert(aRanges[0]);
        }
        CPPUNIT_ASSERT_EQUAL(std::size_t(1), nRemoved);

        // Check that G1, G2 and G3 each have a group.
        CPPUNIT_ASSERT_EQUAL(std::size_t(3), aNewCells.size());
        CPPUNIT_ASSERT(aNewCells.contains(ScRange(6, 0, 0)));
        CPPUNIT_ASSERT(aNewCells.contains(ScRange(6, 1, 0)));
        CPPUNIT_ASSERT(aNewCells.contains(ScRange(6, 2, 0)));
    }
    CPPUNIT_ASSERT_EQUAL("part=0"_ostr, popDeltaParts(aView1));
    CPPUNIT_ASSERT_EQUAL("part=0"_ostr, popDeltaParts(aView2));

    // Insert a sparkline group in E1:E102.  One new entry should be sent as
    // a delta.
    auto pGroup = std::make_shared<sc::SparklineGroup>();
    CPPUNIT_ASSERT(rDocFunc.InsertSparklines(ScRange(0, 0, 0, 2, 101, 0),
                                             ScRange(4, 0, 0, 4, 101, 0), pGroup));
    Scheduler::ProcessEventsToIdle();
    // {"partId": "<id>",
    //  "sparklineGroups": {"<UUID>": {"ranges": [[4, 0, 4, 101]]}}}
    aDelta = getLastDelta(aView1, 0);
    {
        // Check that the only entry is under the UUID of the group.
        const auto aGroups = aDelta.get_child("sparklineGroups");
        CPPUNIT_ASSERT_EQUAL(std::size_t(1), aGroups.size());
        const auto& [rKey, rNode] = aGroups.front();
        const std::string aUuid(pGroup->getID().getString());
        CPPUNIT_ASSERT_EQUAL(aUuid, rKey);

        CPPUNIT_ASSERT_EQUAL(std::size_t(1), rNode.size());
        const std::vector<ScRange> aExpectedRanges = { ScRange(4, 0, 0, 4, 101, 0) };
        assertRangesEqual(aExpectedRanges, toRanges(rNode.get_child("ranges")));
    }
    CPPUNIT_ASSERT_EQUAL("part=0"_ostr, popDeltaParts(aView1));
    CPPUNIT_ASSERT_EQUAL("part=0"_ostr, popDeltaParts(aView2));

    // Ungroup it to give each of the 102 sparklines a group of its own.
    CPPUNIT_ASSERT(rDocFunc.UngroupSparklines(ScRange(4, 0, 0, 4, 101, 0)));
    Scheduler::ProcessEventsToIdle();

    // Check that the change of more than 100 entries was sent as an
    // invalidation, not as a delta.
    CPPUNIT_ASSERT_EQUAL(""_ostr, popDeltaParts(aView1));
    CPPUNIT_ASSERT_EQUAL(""_ostr, popDeltaParts(aView2));
    CPPUNIT_ASSERT_EQUAL("part=0"_ostr, popInvalidations(aView1));
    CPPUNIT_ASSERT_EQUAL("part=0"_ostr, popInvalidations(aView2));
}

// The client sets the cell cursor and the selection of one view, and the
// other views are told.
CPPUNIT_TEST_FIXTURE(ScTiledRenderingTest, testSetKitCellCursor)
{
    ScModelObj* pModelObj = createDoc("empty.ods");
    CPPUNIT_ASSERT(pModelObj);
    int nView1 = KitHelper::getCurrentView();
    ScTestViewCallback aView1;
    ScTabViewShell* pView1 = dynamic_cast<ScTabViewShell*>(SfxViewShell::Current());
    CPPUNIT_ASSERT(pView1);
    KitHelper::createView();
    ScTestViewCallback aView2;
    ScTabViewShell* pView2 = dynamic_cast<ScTabViewShell*>(SfxViewShell::Current());
    CPPUNIT_ASSERT(pView2);
    KitHelper::setView(nView1);
    Scheduler::ProcessEventsToIdle();

    // Call the view through SfxViewShell, as the kit command does.
    SfxViewShell& rShell1 = *pView1;
    ScViewData& rViewData1 = pView1->GetViewData();
    ScViewData& rViewData2 = pView2->GetViewData();

    // Select A2:C5 with the anchor in A2 and the moving end in C5.  The cell
    // cursor should stay in A2 as with Shift+arrow.
    aView1.m_bOwnCursorInvalidated = false;
    aView2.m_bViewCursorInvalidated = false;
    SfxCellPosition aCell{ 2, 4 }; // C5
    SfxCellPosition aAnchor{ 0, 1 }; // A2
    rShell1.setKitCellCursor(0, aCell, &aAnchor);
    Scheduler::ProcessEventsToIdle();
    CPPUNIT_ASSERT_EQUAL(SCCOL(0), rViewData1.GetCurX());
    CPPUNIT_ASSERT_EQUAL(SCROW(1), rViewData1.GetCurY());
    CPPUNIT_ASSERT(rViewData1.GetMarkData().IsMarked());
    // A2:C5 should be selected
    CPPUNIT_ASSERT_EQUAL(ScRange(0, 1, 0, 2, 4, 0), rViewData1.GetMarkData().GetMarkArea());
    CPPUNIT_ASSERT(aView1.m_bOwnCursorInvalidated);
    CPPUNIT_ASSERT(aView2.m_bViewCursorInvalidated);

    // Read the state back the way kit does after the command, which sets
    // the view first.
    // {"commandName": ".uno:CellCursorState",
    //  "commandValues": {"part": 0, "cursor": {"cell": [0, 1], "visible": true},
    //                    "selection": [[0, 1, 2, 4]]}}
    KitHelper::setView(nView1);
    boost::property_tree::ptree aTree = getCommandResponse(*pModelObj, ".uno:CellCursorState");
    CPPUNIT_ASSERT_EQUAL(0, aTree.get<int>("commandValues.part"));
    const ScAddress aExpectedAnchor(0, 1, 0);
    CPPUNIT_ASSERT_EQUAL(aExpectedAnchor, toAddress(aTree.get_child("commandValues.cursor.cell")));
    CPPUNIT_ASSERT(aTree.get<bool>("commandValues.cursor.visible"));
    std::vector<ScRange> aSelection = toRanges(aTree.get_child("commandValues.selection"));
    CPPUNIT_ASSERT_EQUAL(std::size_t(1), aSelection.size());
    const ScRange aExpectedSelection(0, 1, 0, 2, 4, 0);
    CPPUNIT_ASSERT_EQUAL(aExpectedSelection, aSelection[0]);

    // Press Shift+Down to extend the same selection from A2:C5 to A2:C6.
    // Set the view first, as kit does before each input.
    KitHelper::setView(nView1);
    pModelObj->postKeyEvent(COKitKeyEventType::DOWN, 0, awt::Key::DOWN | KEY_SHIFT);
    pModelObj->postKeyEvent(COKitKeyEventType::UP, 0, awt::Key::DOWN | KEY_SHIFT);
    Scheduler::ProcessEventsToIdle();
    // A2:C6 should be selected
    CPPUNIT_ASSERT_EQUAL(ScRange(0, 1, 0, 2, 5, 0), rViewData1.GetMarkData().GetMarkArea());

    // Check that the view receives the selection as cell ranges.
    // {"part": 0, "ranges": [[0, 1, 2, 5]]}
    CPPUNIT_ASSERT_EQUAL(0, aView1.m_aCellSelection.get<int>("part"));
    aSelection = toRanges(aView1.m_aCellSelection.get_child("ranges"));
    CPPUNIT_ASSERT_EQUAL(std::size_t(1), aSelection.size());
    CPPUNIT_ASSERT_EQUAL(ScRange(0, 1, 0, 2, 5, 0), aSelection[0]);

    // Check that the other view hears of the same selection.
    // {"viewId": "0", "part": "0", "mode": "0", "ranges": [[0, 1, 2, 5]]}
    CPPUNIT_ASSERT_EQUAL(nView1, aView2.m_aCellViewSelection.get<int>("viewId"));
    aSelection = toRanges(aView2.m_aCellViewSelection.get_child("ranges"));
    CPPUNIT_ASSERT_EQUAL(std::size_t(1), aSelection.size());
    CPPUNIT_ASSERT_EQUAL(ScRange(0, 1, 0, 2, 5, 0), aSelection[0]);

    // Check that the other view keeps its own cursor in A1.
    CPPUNIT_ASSERT_EQUAL(SCCOL(0), rViewData2.GetCurX());
    CPPUNIT_ASSERT_EQUAL(SCROW(0), rViewData2.GetCurY());

    // Select E3 alone by putting the anchor on the cursor cell, which differs
    // from a cell cursor with no selection.
    aCell = { 4, 2 }; // E3
    rShell1.setKitCellCursor(0, aCell, &aCell);
    Scheduler::ProcessEventsToIdle();
    CPPUNIT_ASSERT_EQUAL(SCCOL(4), rViewData1.GetCurX());
    CPPUNIT_ASSERT_EQUAL(SCROW(2), rViewData1.GetCurY());
    CPPUNIT_ASSERT(rViewData1.GetMarkData().IsMarked());
    // E3 is selected and marked
    CPPUNIT_ASSERT_EQUAL(ScRange(4, 2, 0, 4, 2, 0), rViewData1.GetMarkData().GetMarkArea());

    // Move the cursor to D7 with no anchor, which should clear the selection.
    aCell = { 3, 6 }; // D7
    rShell1.setKitCellCursor(0, aCell, nullptr);
    Scheduler::ProcessEventsToIdle();
    // cell cursor is on D7 but no selection
    CPPUNIT_ASSERT_EQUAL(SCCOL(3), rViewData1.GetCurX());
    CPPUNIT_ASSERT_EQUAL(SCROW(6), rViewData1.GetCurY());
    CPPUNIT_ASSERT(!rViewData1.GetMarkData().IsMarked());
    CPPUNIT_ASSERT(!rViewData1.GetMarkData().IsMultiMarked());
    // {"part": 0, "ranges": []}
    CPPUNIT_ASSERT(aView1.m_aCellSelection.get_child("ranges").empty());
    CPPUNIT_ASSERT(aView2.m_aCellViewSelection.get_child("ranges").empty());
    KitHelper::setView(nView1);
    aTree = getCommandResponse(*pModelObj, ".uno:CellCursorState");
    const ScAddress aExpectedCursor(3, 6, 0);
    CPPUNIT_ASSERT_EQUAL(aExpectedCursor, toAddress(aTree.get_child("commandValues.cursor.cell")));
    CPPUNIT_ASSERT(aTree.get_child("commandValues.selection").empty());

    // Attempt to set a cell cursor on a non-current sheet should be ignored.
    aCell = { 0, 0 };
    rShell1.setKitCellCursor(1, aCell, nullptr);
    CPPUNIT_ASSERT_EQUAL(SCCOL(3), rViewData1.GetCurX());
    CPPUNIT_ASSERT_EQUAL(SCROW(6), rViewData1.GetCurY());
    CPPUNIT_ASSERT(!rViewData1.GetMarkData().IsMarked());

    // Attempt to set a cell cursor outside the sheet should be ignored.
    aCell = { -1, 0 };
    rShell1.setKitCellCursor(0, aCell, nullptr);
    CPPUNIT_ASSERT_EQUAL(SCCOL(3), rViewData1.GetCurX());
    CPPUNIT_ASSERT_EQUAL(SCROW(6), rViewData1.GetCurY());
    CPPUNIT_ASSERT(!rViewData1.GetMarkData().IsMarked());

    // Attempt to select from an anchor outside the sheet should be ignored.
    aCell = { 0, 0 };
    aAnchor = { -1, 0 };
    rShell1.setKitCellCursor(0, aCell, &aAnchor);
    CPPUNIT_ASSERT_EQUAL(SCCOL(3), rViewData1.GetCurX());
    CPPUNIT_ASSERT_EQUAL(SCROW(6), rViewData1.GetCurY());
    CPPUNIT_ASSERT(!rViewData1.GetMarkData().IsMarked());

    // Read the state back after the refused moves, which the client uses to
    // put its own cursor back.
    KitHelper::setView(nView1);
    aTree = getCommandResponse(*pModelObj, ".uno:CellCursorState");
    CPPUNIT_ASSERT_EQUAL(aExpectedCursor, toAddress(aTree.get_child("commandValues.cursor.cell")));
    CPPUNIT_ASSERT(aTree.get_child("commandValues.selection").empty());

    // Merge A1:C1 and move the cursor to B1, which the merge covers.  The
    // cursor should go to A1, where the merged cell starts.
    ScDocument* pDoc = pModelObj->GetDocument();
    pDoc->DoMerge(0, 0, 2, 0, 0); // A1:C1
    aCell = { 1, 0 }; // B1
    rShell1.setKitCellCursor(0, aCell, nullptr);
    Scheduler::ProcessEventsToIdle();
    CPPUNIT_ASSERT_EQUAL(SCCOL(0), rViewData1.GetCurX());
    CPPUNIT_ASSERT_EQUAL(SCROW(0), rViewData1.GetCurY());

    // Select from the anchor B1 to D3.  The anchor and the cursor should go
    // to A1.
    aCell = { 3, 2 }; // D3
    aAnchor = { 1, 0 }; // B1
    rShell1.setKitCellCursor(0, aCell, &aAnchor);
    Scheduler::ProcessEventsToIdle();
    CPPUNIT_ASSERT_EQUAL(SCCOL(0), rViewData1.GetCurX());
    CPPUNIT_ASSERT_EQUAL(SCROW(0), rViewData1.GetCurY());
    // A1:D3 should be selected
    CPPUNIT_ASSERT_EQUAL(ScRange(0, 0, 0, 3, 2, 0), rViewData1.GetMarkData().GetMarkArea());
}

// A view with the local cell cursor on receives its selection as cell ranges
// only, and no area of the fill handle.
CPPUNIT_TEST_FIXTURE(ScTiledRenderingTest, testLocalCellCursorMode)
{
    ScModelObj* pModelObj = createDoc("empty.ods");
    CPPUNIT_ASSERT(pModelObj);
    ScTestViewCallback aView;
    ScTabViewShell* pView = dynamic_cast<ScTabViewShell*>(SfxViewShell::Current());
    CPPUNIT_ASSERT(pView);
    Scheduler::ProcessEventsToIdle();

    // Call the view through SfxViewShell, as the kit command does.
    SfxViewShell& rShell = *pView;

    // Start with the local cell cursor off
    rShell.setKitLocalCellCursor(false);

    // Select A1:D3.
    SfxCellPosition aCell{ 3, 2 }; // D3
    SfxCellPosition aAnchor{ 0, 0 }; // A1
    rShell.setKitCellCursor(0, aCell, &aAnchor);
    Scheduler::ProcessEventsToIdle();
    std::vector<ScRange> aSelection = toRanges(aView.m_aCellSelection.get_child("ranges"));
    CPPUNIT_ASSERT_EQUAL(std::size_t(1), aSelection.size());
    CPPUNIT_ASSERT_EQUAL(ScRange(0, 0, 0, 3, 2, 0), aSelection[0]);
    // For a single selection, both textselection and cellselectionarea should
    // contain the same rectangle.
    CPPUNIT_ASSERT(!aView.m_aTextSelections.empty());
    CPPUNIT_ASSERT(!aView.m_aCellSelectionAreas.empty());
    const tools::Rectangle aSelectionRect = toRectangle(aView.m_aTextSelections.back());
    CPPUNIT_ASSERT_EQUAL(Point(0, 0), aSelectionRect.TopLeft());
    CPPUNIT_ASSERT(!aSelectionRect.IsEmpty());
    CPPUNIT_ASSERT_EQUAL(aSelectionRect, toRectangle(aView.m_aCellSelectionAreas.back()));
    // The view should also receive the area of the fill handle, which sits on
    // the bottom-right corner of the selection.
    CPPUNIT_ASSERT(!aView.m_aCellAutoFillAreas.empty());
    const tools::Rectangle aFillRect = toRectangle(aView.m_aCellAutoFillAreas.back());
    CPPUNIT_ASSERT(aFillRect.Contains(aSelectionRect.BottomRight()));
    // The cell cursor state is only for a view with the local cell cursor on.
    CPPUNIT_ASSERT(aView.m_bOwnCursorInvalidated);
    CPPUNIT_ASSERT(aView.m_aCellCursorState.empty());

    // Switch the view to the local cell cursor and select B5:C6.  The view
    // should receive the cursor and the selection as one cell cursor state,
    // and no rectangles, cellcursor, cellselection or area of the fill handle.
    rShell.setKitLocalCellCursor(true);
    aView.m_bOwnCursorInvalidated = false;
    aView.m_aCellSelection.clear();
    aView.m_aTextSelections.clear();
    aView.m_aCellSelectionAreas.clear();
    aView.m_aCellAutoFillAreas.clear();
    aCell = { 2, 5 }; // C6
    aAnchor = { 1, 4 }; // B5
    rShell.setKitCellCursor(0, aCell, &aAnchor);
    Scheduler::ProcessEventsToIdle();
    // {"part": 0, "cursor": {"cell": [1, 4], "visible": true},
    //  "selection": [[1, 4, 2, 5]]}
    CPPUNIT_ASSERT_EQUAL(0, aView.m_aCellCursorState.get<int>("part"));
    CPPUNIT_ASSERT_EQUAL(ScAddress(1, 4, 0),
                         toAddress(aView.m_aCellCursorState.get_child("cursor.cell")));
    CPPUNIT_ASSERT(aView.m_aCellCursorState.get<bool>("cursor.visible"));
    aSelection = toRanges(aView.m_aCellCursorState.get_child("selection"));
    CPPUNIT_ASSERT_EQUAL(std::size_t(1), aSelection.size());
    CPPUNIT_ASSERT_EQUAL(ScRange(1, 4, 0, 2, 5, 0), aSelection[0]);
    CPPUNIT_ASSERT(!aView.m_bOwnCursorInvalidated);
    CPPUNIT_ASSERT(aView.m_aCellSelection.empty());
    CPPUNIT_ASSERT(aView.m_aTextSelections.empty());
    CPPUNIT_ASSERT(aView.m_aCellSelectionAreas.empty());
    CPPUNIT_ASSERT(aView.m_aCellAutoFillAreas.empty());

    // Move the cursor to D7 to clear the selection.
    aCell = { 3, 6 }; // D7
    rShell.setKitCellCursor(0, aCell, nullptr);
    Scheduler::ProcessEventsToIdle();
    CPPUNIT_ASSERT_EQUAL(ScAddress(3, 6, 0),
                         toAddress(aView.m_aCellCursorState.get_child("cursor.cell")));
    CPPUNIT_ASSERT(aView.m_aCellCursorState.get_child("selection").empty());
    CPPUNIT_ASSERT(!aView.m_bOwnCursorInvalidated);
    CPPUNIT_ASSERT(aView.m_aCellSelection.empty());
    CPPUNIT_ASSERT(aView.m_aTextSelections.empty());
    CPPUNIT_ASSERT(aView.m_aCellSelectionAreas.empty());
    CPPUNIT_ASSERT(aView.m_aCellAutoFillAreas.empty());

    // Hide the cell cursor, then show it again.  The state should report
    // each change.
    ScGridWindow* pGridWindow = pView->GetViewData().GetActiveWin();
    CPPUNIT_ASSERT(pGridWindow);
    pGridWindow->DeleteCursorOverlay();
    Scheduler::ProcessEventsToIdle();
    CPPUNIT_ASSERT(!aView.m_aCellCursorState.get<bool>("cursor.visible"));
    pGridWindow->UpdateCursorOverlay();
    Scheduler::ProcessEventsToIdle();
    CPPUNIT_ASSERT(aView.m_aCellCursorState.get<bool>("cursor.visible"));
}

// A view with the local cell cursor on receives the selections of the other
// views as cell ranges only.
CPPUNIT_TEST_FIXTURE(ScTiledRenderingTest, testLocalCellCursorOtherViews)
{
    ScModelObj* pModelObj = createDoc("empty.ods");
    CPPUNIT_ASSERT(pModelObj);
    int nView1 = KitHelper::getCurrentView();
    ScTestViewCallback aView1;
    ScTabViewShell* pView1 = dynamic_cast<ScTabViewShell*>(SfxViewShell::Current());
    CPPUNIT_ASSERT(pView1);
    KitHelper::createView();
    int nView2 = KitHelper::getCurrentView();
    ScTestViewCallback aView2;
    ScTabViewShell* pView2 = dynamic_cast<ScTabViewShell*>(SfxViewShell::Current());
    CPPUNIT_ASSERT(pView2);
    Scheduler::ProcessEventsToIdle();

    // Call the views through SfxViewShell, as the kit command does.
    SfxViewShell& rShell1 = *pView1;
    SfxViewShell& rShell2 = *pView2;

    // Start with the local cell cursor off in both views.
    rShell1.setKitLocalCellCursor(false);
    rShell2.setKitLocalCellCursor(false);

    // Select A1:D3 in view 1.  View 2 should receive it both as rectangles
    // and as cell ranges.
    aView2.m_bTextViewSelectionInvalidated = false;
    KitHelper::setView(nView1);
    SfxCellPosition aCell{ 3, 2 }; // D3
    SfxCellPosition aAnchor{ 0, 0 }; // A1
    rShell1.setKitCellCursor(0, aCell, &aAnchor);
    Scheduler::ProcessEventsToIdle();
    CPPUNIT_ASSERT(aView2.m_bTextViewSelectionInvalidated);
    std::vector<ScRange> aSelection = toRanges(aView2.m_aCellViewSelection.get_child("ranges"));
    CPPUNIT_ASSERT_EQUAL(std::size_t(1), aSelection.size());
    CPPUNIT_ASSERT_EQUAL(ScRange(0, 0, 0, 3, 2, 0), aSelection[0]);

    // Switch view 2 to the local cell cursor and select B5:C6 in view 1.
    // View 2 should receive it as cell ranges only.
    rShell2.setKitLocalCellCursor(true);
    aView2.m_bTextViewSelectionInvalidated = false;
    aCell = { 2, 5 }; // C6
    aAnchor = { 1, 4 }; // B5
    rShell1.setKitCellCursor(0, aCell, &aAnchor);
    Scheduler::ProcessEventsToIdle();
    CPPUNIT_ASSERT(!aView2.m_bTextViewSelectionInvalidated);
    aSelection = toRanges(aView2.m_aCellViewSelection.get_child("ranges"));
    CPPUNIT_ASSERT_EQUAL(std::size_t(1), aSelection.size());
    CPPUNIT_ASSERT_EQUAL(ScRange(1, 4, 0, 2, 5, 0), aSelection[0]);

    // Move the cursor of view 1 to D7 to clear its selection.
    aCell = { 3, 6 }; // D7
    rShell1.setKitCellCursor(0, aCell, nullptr);
    Scheduler::ProcessEventsToIdle();
    CPPUNIT_ASSERT(!aView2.m_bTextViewSelectionInvalidated);
    CPPUNIT_ASSERT(aView2.m_aCellViewSelection.get_child("ranges").empty());

    // Select E2:F3 in view 2.  View 1, which has the local cell cursor off,
    // should still receive it both as rectangles and as cell ranges.
    aView1.m_bTextViewSelectionInvalidated = false;
    KitHelper::setView(nView2);
    aCell = { 5, 2 }; // F3
    aAnchor = { 4, 1 }; // E2
    rShell2.setKitCellCursor(0, aCell, &aAnchor);
    Scheduler::ProcessEventsToIdle();
    CPPUNIT_ASSERT(aView1.m_bTextViewSelectionInvalidated);
    aSelection = toRanges(aView1.m_aCellViewSelection.get_child("ranges"));
    CPPUNIT_ASSERT_EQUAL(std::size_t(1), aSelection.size());
    CPPUNIT_ASSERT_EQUAL(ScRange(4, 1, 0, 5, 2, 0), aSelection[0]);
}

// A Ctrl+click on a selected cell deselects it, and the view receives a
// cell selection without that cell.
CPPUNIT_TEST_FIXTURE(ScTiledRenderingTest, testCtrlClickDeselectsCell)
{
    ScModelObj* pModelObj = createDoc("empty.ods");
    CPPUNIT_ASSERT(pModelObj);
    ScTestViewCallback aView;

    // Click the middle of C4, with the modifier keys given.
    const ScDocument& rDoc = *pModelObj->GetDocument();
    const ScAddress aC4(2, 3, 0);
    const tools::Long nCellLeft = rDoc.GetColOffset(aC4.Col(), 0);
    const tools::Long nCellTop = rDoc.GetRowOffset(aC4.Row(), 0);
    const tools::Long nX = nCellLeft + rDoc.GetColWidth(aC4.Col(), 0) / 2;
    const tools::Long nY = nCellTop + rDoc.GetRowHeight(aC4.Row(), 0) / 2;
    auto clickC4 = [&](int nModifier) {
        pModelObj->postMouseEvent(COKitMouseEventType::BUTTONDOWN, nX, nY, 1, MOUSE_LEFT,
                                  nModifier);
        pModelObj->postMouseEvent(COKitMouseEventType::BUTTONUP, nX, nY, 1, MOUSE_LEFT,
                                  nModifier);
        Scheduler::ProcessEventsToIdle();
    };

    // Put the cursor on C4, then Ctrl+click C4 to select it.
    clickC4(0);
    clickC4(KEY_MOD1);
    // {"part": 0, "ranges": [[2, 3, 2, 3]]}
    const std::vector<ScRange> aOnlyC4{ ScRange(aC4) };
    assertRangesEqual(aOnlyC4, toRanges(aView.m_aCellSelection.get_child("ranges")));

    // Ctrl+click C4 again to deselect it.
    clickC4(KEY_MOD1);
    // {"part": 0, "ranges": []}
    CPPUNIT_ASSERT(aView.m_aCellSelection.get_child("ranges").empty());
}

CPPUNIT_PLUGIN_IMPLEMENT();

/* vim:set shiftwidth=4 softtabstop=4 expandtab: */
