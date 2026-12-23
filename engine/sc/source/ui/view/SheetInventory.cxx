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

#include <SheetInventory.hxx>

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
void putRangeIndexes(tools::JsonWriter& rWriter, const Range2D& rRange)
{
    rWriter.putSimpleValue(rRange.aStart.nCol);
    rWriter.putSimpleValue(rRange.aStart.nRow);
    rWriter.putSimpleValue(rRange.aEnd.nCol);
    rWriter.putSimpleValue(rRange.aEnd.nRow);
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
OString toR1C1(const Address2D& rPos)
{
    const ScAddress::Details aR1C1(formula::FormulaGrammar::CONV_XL_R1C1);
    const ScAddress aPos(rPos.nCol, rPos.nRow, 0);
    const OUString aAddress = aPos.Format(ScRefFlags::ADDR_ABS, nullptr, aR1C1);
    return OUStringToOString(aAddress, RTL_TEXTENCODING_ASCII_US);
}

// Get the key of an entry in the inventory.
std::u16string_view toKey(std::u16string_view aKey) { return aKey; }

OString toKey(const OString& rKey) { return rKey; }

OString toKey(const Address2D& rPos) { return toR1C1(rPos); }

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
    for (const Range2D& rRange : rNew)
        putRange(rWriter, rRange);
}

// For a simple range, write the whole thing, not delta.
void putChangedValues(tools::JsonWriter& rWriter, const Range2D*, const Range2D& rNew)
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

// Test whether the cells of rRange can be edited.
bool isEditable(const ScDocument& rDoc, const ScRange& rRange)
{
    return ScEditableTester::CreateAndTestBlock(rDoc, rRange.aStart.Tab(), rRange.aStart.Col(),
                                                rRange.aStart.Row(), rRange.aEnd.Col(),
                                                rRange.aEnd.Row())
        .IsEditable();
}
}

void putRange(tools::JsonWriter& rWriter, std::string_view aName, const Range2D& rRange)
{
    const auto aArray = rWriter.startArray(aName);
    putRangeIndexes(rWriter, rRange);
}

void putRange(tools::JsonWriter& rWriter, const Range2D& rRange)
{
    const auto aArray = rWriter.startAnonArray();
    putRangeIndexes(rWriter, rRange);
}

void putMarkedRanges(tools::JsonWriter& rWriter, std::string_view aName,
                     const ScMarkData& rMarkData, SCTAB nTab)
{
    ScRangeList aMarkedRanges;
    if (rMarkData.IsMarkNegative())
    {
        // Apply the deselecting block first, or its range counts as marked.
        ScMarkData aAppliedMark(rMarkData);
        aAppliedMark.SetMarking(false);
        aAppliedMark.MarkToMulti();
        aAppliedMark.FillRangeListWithMarks(&aMarkedRanges, false, nTab);
    }
    else
        rMarkData.FillRangeListWithMarks(&aMarkedRanges, false, nTab);

    const auto aArray = rWriter.startArray(aName);
    for (const ScRange& rRange : aMarkedRanges)
        putRange(rWriter, Range2D(rRange));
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

        aEntries[rxData->GetName()] = { Range2D(*oRange), isEditable(rDoc, *oRange) };
    }

    return aEntries;
}

DocumentInventory collectDocumentInventory(ScDocument& rDoc)
{
    DocumentInventory aInventory;

    if (const ScDBCollection* pDBs = rDoc.GetDBCollection())
    {
        for (const auto& rxData : pDBs->getNamedDBs())
        {
            std::optional<ScRange> oRange = getTableRange(*rxData);
            if (!oRange)
                continue;

            const tools::Guid aTabId = rDoc.GetTabGuid(oRange->aStart.Tab());
            TableRangeEntries& rTables = aInventory[aTabId].aTables;
            rTables[rxData->GetName()] = { Range2D(*oRange), isEditable(rDoc, *oRange) };
        }
    }

    for (SCTAB nTab = 0; nTab < rDoc.GetTableCount(); ++nTab)
    {
        const tools::Guid aTabId = rDoc.GetTabGuid(nTab);

        SparklineGroupRangeEntries aGroups = collectSparklineGroupRangeEntries(rDoc, nTab);
        if (!aGroups.empty())
            aInventory[aTabId].aSparklineGroups = std::move(aGroups);

        MergedCellRanges aMergedCells = collectMergedCellRanges(rDoc, nTab);
        if (!aMergedCells.empty())
            aInventory[aTabId].aMergedCells = std::move(aMergedCells);

        DynamicArrayRangeEntries aDynamicArrays = collectDynamicArrayRangeEntries(rDoc, nTab);
        if (!aDynamicArrays.empty())
            aInventory[aTabId].aDynamicArrays = std::move(aDynamicArrays);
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
            const Address2D aOrigin(nCol, nRow);
            const Address2D aLastCell(nCol + nColSpan - 1, nRow + nRowSpan - 1);
            aRanges.emplace(aOrigin, Range2D(aOrigin, aLastCell));
        }
    }

    return aRanges;
}

SparklineGroupRangeEntries collectSparklineGroupRangeEntries(ScDocument& rDoc, SCTAB nTab)
{
    // Join the cells of each group into as few ranges as possible.
    std::map<OString, ScRangeList> aJoinedRanges;
    for (const auto& [rPos, pGroup] : rDoc.GetSparklinePositions(nTab))
    {
        // A new group gets an empty entry here.
        ScRangeList& rRanges = aJoinedRanges[pGroup->getID().getString()];
        rRanges.Join(getMergedCellRange(rDoc, rPos));
    }

    SparklineGroupRangeEntries aEntries;
    for (const auto& [rGroupId, rRanges] : aJoinedRanges)
    {
        SparklineGroupRangeEntry& rEntry = aEntries[rGroupId];
        for (const ScRange& rRange : rRanges)
            rEntry.emplace_back(rRange);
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
                aEntries[Address2D(rOrigin)] = { Range2D(aRange), bBlocked };
        }
    }

    return aEntries;
}

void writeSheetInventory(tools::JsonWriter& rWriter, ScDocument& rDoc, SCTAB nTab)
{
    // partId means the UUID of the sheet
    rWriter.put("partId", rDoc.GetTabGuid(nTab).getString());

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

void SheetInventoryChanges::write(tools::JsonWriter& rWriter, const tools::Guid& rTabId) const
{
    rWriter.put("partId", rTabId.getString());

    putEntryChanges(rWriter, "tables", aTables);
    putEntryChanges(rWriter, "sparklineGroups", aSparklineGroups);
    putEntryChanges(rWriter, "mergedCells", aMergedCells);
    putEntryChanges(rWriter, "dynamicArrays", aDynamicArrays);
}

SheetInventoryChanges SheetInventory::collectChanges(const SheetInventory& rNew) const
{
    SheetInventoryChanges aChanges;
    aChanges.aTables = collectEntryChanges(aTables, rNew.aTables);
    aChanges.aSparklineGroups = collectEntryChanges(aSparklineGroups, rNew.aSparklineGroups);
    aChanges.aMergedCells = collectEntryChanges(aMergedCells, rNew.aMergedCells);
    aChanges.aDynamicArrays = collectEntryChanges(aDynamicArrays, rNew.aDynamicArrays);
    return aChanges;
}

DocumentInventoryChanges collectDocumentInventoryChanges(const DocumentInventory& rOld,
                                                         const DocumentInventory& rNew)
{
    // A sheet that an inventory does not hold has no entry.
    static const SheetInventory aEmpty;

    DocumentInventoryChanges aChanges;

    // Compare every sheet of the old inventory against the new one.
    for (const auto& [rTabId, rOldSheet] : rOld)
    {
        const auto itNew = rNew.find(rTabId);
        const SheetInventory& rNewSheet = itNew == rNew.end() ? aEmpty : itNew->second;
        SheetInventoryChanges aSheetChanges = rOldSheet.collectChanges(rNewSheet);
        if (!aSheetChanges.empty())
            aChanges[rTabId] = std::move(aSheetChanges);
    }

    // Collect the sheets that only the new inventory holds.
    for (const auto& [rTabId, rNewSheet] : rNew)
    {
        if (rOld.contains(rTabId))
            continue;

        aChanges[rTabId] = aEmpty.collectChanges(rNewSheet);
    }

    return aChanges;
}

void writeSheetInventoryDelta(tools::JsonWriter& rWriter, const tools::Guid& rTabId,
                              const SheetInventory& rOld, const SheetInventory& rNew)
{
    rOld.collectChanges(rNew).write(rWriter, rTabId);
}

} // namespace sc

/* vim:set shiftwidth=4 softtabstop=4 expandtab cinoptions=b1,g0,N-s cinkeys+=0=break: */
