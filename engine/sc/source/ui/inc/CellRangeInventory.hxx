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

#include <address.hxx>
#include <rangelst.hxx>
#include <scdllapi.h>

#include <rtl/string.hxx>
#include <rtl/ustring.hxx>

#include <map>
#include <string_view>

class ScDocument;
class ScMarkData;

namespace tools
{
class JsonWriter;
}

namespace sc
{
/**
 * One styled table: its range, and whether its cells can be edited.
 */
struct TableRangeEntry
{
    ScRange aRange;
    bool bEditable = false;

    bool operator==(const TableRangeEntry&) const = default;
};

/**
 * One dynamic array: the range its result fills, or needs when it is blocked.
 */
struct DynamicArrayRangeEntry
{
    ScRange aRange;
    bool bBlocked = false;

    bool operator==(const DynamicArrayRangeEntry&) const = default;
};

/**
 * One sparkline group: the cells it covers.
 */
using SparklineGroupRangeEntry = ScRangeList;

/**
 * The styled tables of a sheet, by table name.
 */
using TableRangeEntries = std::map<OUString, TableRangeEntry>;

/**
 * The sparkline groups of a sheet, by the UUID of the group.
 */
using SparklineGroupRangeEntries = std::map<OString, SparklineGroupRangeEntry>;

/**
 * The merged cells of a sheet, each as the range it covers, by origin.
 */
using MergedCellRanges = std::map<ScAddress, ScRange>;

/**
 * The dynamic arrays of a sheet, by origin.
 */
using DynamicArrayRangeEntries = std::map<ScAddress, DynamicArrayRangeEntry>;

/**
 * The cell ranges of interest in one sheet.
 */
struct SheetRangeInventory
{
    TableRangeEntries aTables;
    SparklineGroupRangeEntries aSparklineGroups;
    MergedCellRanges aMergedCells;
    DynamicArrayRangeEntries aDynamicArrays;

    bool operator==(const SheetRangeInventory&) const = default;
};

/**
 * The inventory of every sheet that has any ranges of interest, keyed by sheet index.
 */
using DocumentRangeInventory = std::map<SCTAB, SheetRangeInventory>;

/**
 * Write a range as [startCol, startRow, endCol, endRow] under aName.
 */
void putRange(tools::JsonWriter& rWriter, std::string_view aName, const ScRange& rRange);

/**
 * Write a range as [startCol, startRow, endCol, endRow] into an array.
 */
void putRange(tools::JsonWriter& rWriter, const ScRange& rRange);

/**
 * Write the marked ranges of sheet nTab as an array of ranges under aName.
 */
void putMarkedRanges(tools::JsonWriter& rWriter, std::string_view aName,
                     const ScMarkData& rMarkData, SCTAB nTab);

/**
 * Collect the styled tables of sheet nTab.
 */
TableRangeEntries collectTableRangeEntries(const ScDocument& rDoc, SCTAB nTab);

/**
 * Collect the inventory of every sheet.
 */
DocumentRangeInventory collectDocumentRangeInventory(ScDocument& rDoc);

/**
 * Collect the cells of each sparkline group of sheet nTab.
 */
SparklineGroupRangeEntries collectSparklineGroupRangeEntries(ScDocument& rDoc, SCTAB nTab);

/**
 * Collect the merged cells of sheet nTab.
 */
MergedCellRanges collectMergedCellRanges(ScDocument& rDoc, SCTAB nTab);

/**
 * Collect the dynamic arrays of sheet nTab that fill or need more than one cell.
 */
DynamicArrayRangeEntries collectDynamicArrayRangeEntries(const ScDocument& rDoc, SCTAB nTab);

/**
 * Write the inventory of sheet nTab.
 */
void writeCellRangeInventory(tools::JsonWriter& rWriter, ScDocument& rDoc, SCTAB nTab);

/**
 * Write what differs between two inventories of sheet nTab: a new entry
 * whole, a changed entry with its changed values only, and a removed entry
 * as null.
 */
SC_DLLPUBLIC void writeSheetInventoryDelta(tools::JsonWriter& rWriter, SCTAB nTab,
                                           const SheetRangeInventory& rOld,
                                           const SheetRangeInventory& rNew);

} // namespace sc

/* vim:set shiftwidth=4 softtabstop=4 expandtab cinoptions=b1,g0,N-s cinkeys+=0=break: */
