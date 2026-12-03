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

#include <CellRangeInventory.hxx>

#include <attrib.hxx>
#include <dbdata.hxx>
#include <dociter.hxx>
#include <document.hxx>
#include <editable.hxx>
#include <markdata.hxx>
#include <MatrixFormulas.hxx>
#include <patattr.hxx>
#include <SparklineGroup.hxx>

#include <tools/json_writer.hxx>

#include <algorithm>
#include <optional>
#include <set>
#include <string_view>

namespace sc
{
namespace
{
// Get the range of the cell at rPos, widened to its merged area.
ScRange getMergedCellRange(ScDocument& rDoc, const ScAddress& rPos)
{
    ScRange aRange(rPos);
    if (rDoc.IsMerged(rPos))
        rDoc.ExtendMerge(aRange);
    return aRange;
}

// Write the column and row indexes of a range into an open array.
void putRangeIndexes(tools::JsonWriter& rWriter, const ScRange& rRange)
{
    rWriter.putSimpleValue(rRange.aStart.Col());
    rWriter.putSimpleValue(rRange.aStart.Row());
    rWriter.putSimpleValue(rRange.aEnd.Col());
    rWriter.putSimpleValue(rRange.aEnd.Row());
}

// Get the range of a database range that is a styled table; none for a regular one.
std::optional<ScRange> getTableRange(const ScDBData& rData)
{
    if (!rData.GetTableStyleInfo())
        return std::nullopt;

    ScRange aRange;
    rData.GetArea(aRange);
    return aRange;
}

// Write a cell address as R1C1, with the row and the column counted from 1.
OString toR1C1(const ScAddress& rPos)
{
    const ScAddress::Details aR1C1(formula::FormulaGrammar::CONV_XL_R1C1);
    const OUString aAddress = rPos.Format(ScRefFlags::ADDR_ABS, nullptr, aR1C1);
    return OUStringToOString(aAddress, RTL_TEXTENCODING_ASCII_US);
}

// Get the key of an entry in the inventory.
std::u16string_view toKey(std::u16string_view aKey) { return aKey; }

OString toKey(const OString& rKey) { return rKey; }

OString toKey(const ScAddress& rPos) { return toR1C1(rPos); }

// Write the values of an entry that differ from pOld, or all of them when
// there is no old entry.
void putChangedValues(tools::JsonWriter& rWriter, const TableRangeEntry* pOld,
                      const TableRangeEntry& rNew)
{
    if (!pOld || pOld->aRange != rNew.aRange)
        putRange(rWriter, "range", rNew.aRange);
    if (!pOld || pOld->bEditable != rNew.bEditable)
        rWriter.put("editable", rNew.bEditable);
}

// For now, sparkline group only has one attribute, and we always write the
// whole range, not delta.
void putChangedValues(tools::JsonWriter& rWriter, const SparklineGroupRangeEntry*,
                      const SparklineGroupRangeEntry& rNew)
{
    // The ranges of a group are one value.
    const auto aRanges = rWriter.startArray("ranges");
    for (const ScRange& rRange : rNew)
        putRange(rWriter, rRange);
}

// For a simple range, write the whole thing, not delta.
void putChangedValues(tools::JsonWriter& rWriter, const ScRange*, const ScRange& rNew)
{
    putRange(rWriter, "range", rNew);
}

void putChangedValues(tools::JsonWriter& rWriter, const DynamicArrayRangeEntry* pOld,
                      const DynamicArrayRangeEntry& rNew)
{
    if (!pOld || pOld->aRange != rNew.aRange)
        putRange(rWriter, "range", rNew.aRange);
    if (!pOld || pOld->bBlocked != rNew.bBlocked)
        rWriter.put("blocked", rNew.bBlocked);
}

// Write every entry of one kind under aKind.
template <typename Entries>
void putEntries(tools::JsonWriter& rWriter, std::string_view aKind, const Entries& rEntries)
{
    const auto aKindNode = rWriter.startNode(aKind);
    for (const auto& [rKey, rEntry] : rEntries)
    {
        const auto aEntryNode = rWriter.startNode(toKey(rKey));
        putChangedValues(rWriter, nullptr, rEntry);
    }
}

/** Collect the entries of one kind that differ between rOld and rNew. */
template <typename Entries>
EntryChanges<Entries> collectEntryChanges(const Entries& rOld, const Entries& rNew)
{
    EntryChanges<Entries> aChanges;

    // Go through all new entries and compare them against the old entries.
    for (const auto& [rKey, rEntry] : rNew)
    {
        const auto itOld = rOld.find(rKey);
        const auto* pOldEntry = itOld == rOld.end() ? nullptr : &itOld->second;
        if (pOldEntry && *pOldEntry == rEntry)
            // Nothing changed - skip it
            continue;

        aChanges[rKey] = { pOldEntry, &rEntry };
    }

    // Collect removed entries in the new collection.
    for (const auto& [rKey, rEntry] : rOld)
    {
        if (!rNew.contains(rKey))
            aChanges[rKey] = { &rEntry, nullptr };
    }

    return aChanges;
}

/**
 * Write the changed entries of one kind under aKind.  Write nothing when
 * there is none.
 */
template <typename Changes>
void putEntryChanges(tools::JsonWriter& rWriter, std::string_view aKind, const Changes& rChanges)
{
    if (rChanges.empty())
        return;

    const auto aKindNode = rWriter.startNode(aKind);
    for (const auto& [rKey, rChange] : rChanges)
    {
        if (!rChange.pNew)
        {
            rWriter.putNull(toKey(rKey));
            continue;
        }

        const auto aEntryNode = rWriter.startNode(toKey(rKey));
        putChangedValues(rWriter, rChange.pOld, *rChange.pNew);
    }
}

/**
 * Get the inventory of sheet nTab, which is empty when the sheet has no
 * entry.
 */
const SheetRangeInventory& getSheetInventory(const DocumentRangeInventory& rInventory, SCTAB nTab)
{
    static const SheetRangeInventory aEmpty;
    const auto it = rInventory.find(nTab);
    return it == rInventory.end() ? aEmpty : it->second;
}

// Test whether the cells of rRange can be edited.
bool isEditable(const ScDocument& rDoc, const ScRange& rRange)
{
    return ScEditableTester::CreateAndTestBlock(rDoc, rRange.aStart.Tab(), rRange.aStart.Col(),
                                                rRange.aStart.Row(), rRange.aEnd.Col(),
                                                rRange.aEnd.Row())
        .IsEditable();
}
}

void putRange(tools::JsonWriter& rWriter, std::string_view aName, const ScRange& rRange)
{
    const auto aArray = rWriter.startArray(aName);
    putRangeIndexes(rWriter, rRange);
}

void putRange(tools::JsonWriter& rWriter, const ScRange& rRange)
{
    const auto aArray = rWriter.startAnonArray();
    putRangeIndexes(rWriter, rRange);
}

void putMarkedRanges(tools::JsonWriter& rWriter, std::string_view aName,
                     const ScMarkData& rMarkData, SCTAB nTab)
{
    ScRangeList aMarkedRanges;
    rMarkData.FillRangeListWithMarks(&aMarkedRanges, false, nTab);

    const auto aArray = rWriter.startArray(aName);
    for (const ScRange& rRange : aMarkedRanges)
        putRange(rWriter, rRange);
}

TableRangeEntries collectTableRangeEntries(const ScDocument& rDoc, SCTAB nTab)
{
    TableRangeEntries aEntries;

    const ScDBCollection* pDBs = rDoc.GetDBCollection();
    if (!pDBs)
        return aEntries;

    for (const auto& rxData : pDBs->getNamedDBs())
    {
        std::optional<ScRange> oRange = getTableRange(*rxData);
        if (!oRange || oRange->aStart.Tab() != nTab)
            continue;

        aEntries[rxData->GetName()] = { *oRange, isEditable(rDoc, *oRange) };
    }

    return aEntries;
}

DocumentRangeInventory collectDocumentRangeInventory(ScDocument& rDoc)
{
    DocumentRangeInventory aInventory;

    if (const ScDBCollection* pDBs = rDoc.GetDBCollection())
    {
        for (const auto& rxData : pDBs->getNamedDBs())
        {
            std::optional<ScRange> oRange = getTableRange(*rxData);
            if (!oRange)
                continue;

            TableRangeEntries& rTables = aInventory[oRange->aStart.Tab()].aTables;
            rTables[rxData->GetName()] = { *oRange, isEditable(rDoc, *oRange) };
        }
    }

    for (SCTAB nTab = 0; nTab < rDoc.GetTableCount(); ++nTab)
    {
        SparklineGroupRangeEntries aGroups = collectSparklineGroupRangeEntries(rDoc, nTab);
        if (!aGroups.empty())
            aInventory[nTab].aSparklineGroups = std::move(aGroups);

        MergedCellRanges aMergedCells = collectMergedCellRanges(rDoc, nTab);
        if (!aMergedCells.empty())
            aInventory[nTab].aMergedCells = std::move(aMergedCells);

        DynamicArrayRangeEntries aDynamicArrays = collectDynamicArrayRangeEntries(rDoc, nTab);
        if (!aDynamicArrays.empty())
            aInventory[nTab].aDynamicArrays = std::move(aDynamicArrays);
    }

    return aInventory;
}

MergedCellRanges collectMergedCellRanges(ScDocument& rDoc, SCTAB nTab)
{
    MergedCellRanges aRanges;

    // A merged cell allocates the columns it starts in.
    const SCCOL nLastCol = rDoc.GetAllocatedColumnsCount(nTab) - 1;
    const SCROW nLastRow = rDoc.MaxRow();
    if (nLastCol < 0
        || !rDoc.HasAttrib(0, 0, nTab, nLastCol, nLastRow, nTab, HasAttrFlags::Merged))
        return aRanges;

    ScDocAttrIterator aIter(rDoc, nTab, 0, 0, nLastCol, nLastRow);
    SCCOL nCol = 0;
    SCROW nRow1 = 0;
    SCROW nRow2 = 0;
    while (const ScPatternAttr* pPattern = aIter.GetNext(nCol, nRow1, nRow2))
    {
        const ScMergeAttr& rMerge = pPattern->GetItem(ATTR_MERGE);
        if (!rMerge.IsMerged())
            continue;

        // Each row of the run starts a merged cell of the same size.
        const SCCOL nColSpan = std::max<SCCOL>(1, rMerge.GetColMerge());
        const SCROW nRowSpan = std::max<SCROW>(1, rMerge.GetRowMerge());
        for (SCROW nRow = nRow1; nRow <= nRow2; nRow += nRowSpan)
        {
            const ScAddress aOrigin(nCol, nRow, nTab);
            const ScAddress aLastCell(nCol + nColSpan - 1, nRow + nRowSpan - 1, nTab);
            aRanges.emplace(aOrigin, ScRange(aOrigin, aLastCell));
        }
    }

    return aRanges;
}

SparklineGroupRangeEntries collectSparklineGroupRangeEntries(ScDocument& rDoc, SCTAB nTab)
{
    SparklineGroupRangeEntries aEntries;
    for (const auto& [rPos, pGroup] : rDoc.GetSparklinePositions(nTab))
    {
        // A new group gets an empty entry here.
        SparklineGroupRangeEntry& rEntry = aEntries[pGroup->getID().getString()];
        rEntry.Join(getMergedCellRange(rDoc, rPos));
    }
    return aEntries;
}

DynamicArrayRangeEntries collectDynamicArrayRangeEntries(const ScDocument& rDoc, SCTAB nTab)
{
    DynamicArrayRangeEntries aEntries;

    const MatrixFormulas& rFormulas = rDoc.GetMatrixFormulas();
    const auto& rExpandedArrays = rFormulas.getExpandedDynamicArrays();
    const auto& rBlockedArrays = rFormulas.getSpilledFormulaCells();
    for (const auto* pOrigins : { &rExpandedArrays, &rBlockedArrays })
    {
        for (const ScAddress& rOrigin : *pOrigins)
        {
            if (rOrigin.Tab() != nTab)
                continue;

            ScRange aRange;
            bool bBlocked = false;
            if (rFormulas.getDynamicArrayOutputRange(rOrigin, aRange, bBlocked))
                aEntries[rOrigin] = { aRange, bBlocked };
        }
    }

    return aEntries;
}

void writeCellRangeInventory(tools::JsonWriter& rWriter, ScDocument& rDoc, SCTAB nTab)
{
    // part means sheet index
    rWriter.put("part", static_cast<sal_Int32>(nTab));

    putEntries(rWriter, "tables", collectTableRangeEntries(rDoc, nTab));
    putEntries(rWriter, "sparklineGroups", collectSparklineGroupRangeEntries(rDoc, nTab));
    putEntries(rWriter, "mergedCells", collectMergedCellRanges(rDoc, nTab));
    putEntries(rWriter, "dynamicArrays", collectDynamicArrayRangeEntries(rDoc, nTab));
}

bool SheetInventoryChanges::empty() const { return size() == 0; }

std::size_t SheetInventoryChanges::size() const
{
    std::size_t nCount = aTables.size();
    nCount += aSparklineGroups.size();
    nCount += aMergedCells.size();
    nCount += aDynamicArrays.size();
    return nCount;
}

void SheetInventoryChanges::write(tools::JsonWriter& rWriter, SCTAB nTab) const
{
    rWriter.put("part", static_cast<sal_Int32>(nTab));

    putEntryChanges(rWriter, "tables", aTables);
    putEntryChanges(rWriter, "sparklineGroups", aSparklineGroups);
    putEntryChanges(rWriter, "mergedCells", aMergedCells);
    putEntryChanges(rWriter, "dynamicArrays", aDynamicArrays);
}

SheetInventoryChanges SheetRangeInventory::collectChanges(const SheetRangeInventory& rNew) const
{
    SheetInventoryChanges aChanges;
    aChanges.aTables = collectEntryChanges(aTables, rNew.aTables);
    aChanges.aSparklineGroups = collectEntryChanges(aSparklineGroups, rNew.aSparklineGroups);
    aChanges.aMergedCells = collectEntryChanges(aMergedCells, rNew.aMergedCells);
    aChanges.aDynamicArrays = collectEntryChanges(aDynamicArrays, rNew.aDynamicArrays);
    return aChanges;
}

DocumentInventoryChanges collectDocumentInventoryChanges(const DocumentRangeInventory& rOld,
                                                         const DocumentRangeInventory& rNew)
{
    // Collect the index of every sheet that either inventory holds.
    std::set<SCTAB> aTabs;
    for (const auto& [nTab, rSheet] : rOld)
        aTabs.insert(nTab);
    for (const auto& [nTab, rSheet] : rNew)
        aTabs.insert(nTab);

    DocumentInventoryChanges aChanges;
    for (SCTAB nTab : aTabs)
    {
        const SheetRangeInventory& rOldSheet = getSheetInventory(rOld, nTab);
        const SheetRangeInventory& rNewSheet = getSheetInventory(rNew, nTab);
        SheetInventoryChanges aSheetChanges = rOldSheet.collectChanges(rNewSheet);
        if (!aSheetChanges.empty())
            aChanges[nTab] = std::move(aSheetChanges);
    }

    return aChanges;
}

void writeSheetInventoryDelta(tools::JsonWriter& rWriter, SCTAB nTab,
                              const SheetRangeInventory& rOld, const SheetRangeInventory& rNew)
{
    rOld.collectChanges(rNew).write(rWriter, nTab);
}

} // namespace sc

/* vim:set shiftwidth=4 softtabstop=4 expandtab cinoptions=b1,g0,N-s cinkeys+=0=break: */
