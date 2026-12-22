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
#include <rtl/string.hxx>
#include <rtl/ustring.hxx>
#include <sal/types.h>
#include <svx/VectorPart.hxx>
#include <tools/color.hxx>

#include <cassert>
#include <compare>
#include <cstddef>
#include <functional>
#include <map>
#include <string_view>
#include <utility>
#include <vector>

namespace tools
{
class JsonWriter;
}

/// The blocks of cells of a sheet in vector rendering, and the entries they carry: the drawing
/// objects and the tracked changes, each named by an id and carried by one block.
namespace sc::vector
{
/// The number of rows in a block of cells.
constexpr SCROW constBlockRows = 64;
/// The number of columns in a block of cells.
constexpr SCCOL constBlockColumns = 16;

/// A block of cells, by block row and block column. The keys sort by row, then by column.
struct BlockKey
{
    sal_Int32 mnRow = 0;
    sal_Int32 mnColumn = 0;

    auto operator<=>(const BlockKey&) const = default;

    SCROW firstRow() const { return mnRow * constBlockRows; }
    SCCOL firstColumn() const { return SCCOL(mnColumn * constBlockColumns); }
    /// Not clamped to the sheet, so it can be past the last row or column.
    SCROW lastRow() const { return firstRow() + constBlockRows - 1; }
    SCCOL lastColumn() const { return SCCOL(firstColumn() + constBlockColumns - 1); }

    /// The block as "row:column", the way a request and an answer name it.
    OUString toString() const;
};

/// A set of rows of one block. A row is counted from the first row of the block.
class BlockRowSet
{
public:
    BlockRowSet() = default;

    static BlockRowSet none() { return BlockRowSet(); }
    static BlockRowSet all() { return BlockRowSet(~sal_uInt64(0)); }
    /// The rows from nFirst to nLast, both included.
    static BlockRowSet range(SCROW nFirst, SCROW nLast)
    {
        assert(0 <= nFirst && nFirst <= nLast && nLast < constBlockRows);
        return BlockRowSet((~sal_uInt64(0) >> (63 - (nLast - nFirst))) << nFirst);
    }

    bool empty() const { return mnBits == 0; }
    bool has(size_t nRow) const { return (mnBits >> nRow) & 0x1; }

    bool operator==(const BlockRowSet&) const = default;

    BlockRowSet& operator|=(const BlockRowSet& rRows)
    {
        mnBits |= rRows.mnBits;
        return *this;
    }

    /// The rows that are in both sets.
    BlockRowSet operator&(const BlockRowSet& rRows) const
    {
        return BlockRowSet(mnBits & rRows.mnBits);
    }

    void remove(const BlockRowSet& rRows) { mnBits &= ~rRows.mnBits; }

private:
    explicit BlockRowSet(sal_uInt64 nBits)
        : mnBits(nBits)
    {
    }

    static_assert(constBlockRows == 64, "the rows of a block are the bits of a sal_uInt64");

    /// One bit for each row.
    sal_uInt64 mnBits = 0;
};

using Version = svx::vector::Version;

struct EntryState
{
    Version mnVersion = Version::NotSet;
    /// The JSON of the content, which is compared to see whether the entry changed. Empty for a
    /// block whose content was dropped.
    OString maContent;
    /// The hash of the content, 0 for no content, which decides whether the entry changed after
    /// its content was dropped.
    sal_uInt64 mnHash = 0;
    /// The ids of the text styles that the content names.
    std::vector<sal_Int32> maTextStyles;
};

/// The version at which an entry left a block, by block and the id of the entry.
using RemovedEntries = std::map<std::pair<BlockKey, sal_uInt64>, Version>;

/// Give the block a version, when the sheet holds the block and the version is newer than its own.
using BumpBlock = std::function<void(const BlockKey& rKey, Version nVersion)>;

/// The color as #rrggbb.
OString colorToHex(const Color& rColor);
/// Write the first and the last column and row of rCells as startColumn, startRow, endColumn,
/// and endRow.
void writeCells(tools::JsonWriter& rWriter, const ScRange& rCells);
/// The JSON array of the blocks, each with the cells its entries reach.
OString blockCellsJson(const std::map<BlockKey, ScRange>& rBlockCells);
/// Write the id, the version, and the content of an entry of a block.
void writeEntry(tools::JsonWriter& rWriter, sal_uInt64 nId, const EntryState& rEntry);
/// The ids of the entries that left the block after nFrom.
std::vector<sal_uInt64> removedEntries(const RemovedEntries& rRemoved, const BlockKey& rKey,
                                       Version nFrom);
/// Write the array aName of the ids.
void writeIds(tools::JsonWriter& rWriter, std::string_view aName,
              const std::vector<sal_uInt64>& rIds);

/** Make the entries just written in rWritten the ones held in rHeld. An entry has maEntry, maBlock,
    and maCells. An entry whose content or block changed gets a new version from rVersions, and
    rBumpBlock gives it to the blocks the entry joined or left. An entry that rWritten does not name
    left its block, which rRemoved records. rBlocks gets a new version when the blocks that hold
    entries, each with the cells its entries reach, changed. Return those cells by block. */
template <class Entries>
std::map<BlockKey, ScRange> takeWritten(Entries& rHeld, Entries& rWritten, RemovedEntries& rRemoved,
                                        EntryState& rBlocks, svx::vector::PartVersions& rVersions,
                                        const BumpBlock& rBumpBlock)
{
    for (auto& [nId, rEntry] : rWritten)
    {
        rRemoved.erase({ rEntry.maBlock, nId });
        auto aIterator = rHeld.find(nId);
        if (aIterator != rHeld.end()
            && aIterator->second.maEntry.maContent == rEntry.maEntry.maContent
            && aIterator->second.maBlock == rEntry.maBlock)
        {
            // The rest of the entry, such as the cells an object paints over after a change of
            // row or column sizes, follows without a new version.
            rEntry.maEntry.mnVersion = aIterator->second.maEntry.mnVersion;
            aIterator->second = std::move(rEntry);
            continue;
        }
        const Version nVersion(rVersions.countUp());
        if (aIterator != rHeld.end() && aIterator->second.maBlock != rEntry.maBlock)
        {
            // The entry moved to another block, and left the one it was in.
            rRemoved[{ aIterator->second.maBlock, nId }] = nVersion;
            rBumpBlock(aIterator->second.maBlock, nVersion);
        }
        rEntry.maEntry.mnVersion = nVersion;
        rBumpBlock(rEntry.maBlock, nVersion);
        rHeld[nId] = std::move(rEntry);
    }

    for (auto aIterator = rHeld.begin(); aIterator != rHeld.end();)
    {
        if (rWritten.find(aIterator->first) == rWritten.end())
        {
            const Version nVersion(rVersions.countUp());
            rRemoved[{ aIterator->second.maBlock, aIterator->first }] = nVersion;
            rBumpBlock(aIterator->second.maBlock, nVersion);
            aIterator = rHeld.erase(aIterator);
        }
        else
            ++aIterator;
    }

    // Each block that holds entries, with the cells its entries reach.
    std::map<BlockKey, ScRange> aBlockCells;
    for (const auto& [nId, rEntry] : rHeld)
    {
        auto [aIterator, bInserted] = aBlockCells.try_emplace(rEntry.maBlock, rEntry.maCells);
        if (!bInserted)
            aIterator->second.ExtendTo(rEntry.maCells);
    }
    OString aBlocks = blockCellsJson(aBlockCells);
    if (rBlocks.mnVersion == Version::NotSet || rBlocks.maContent != aBlocks)
    {
        rBlocks.maContent = std::move(aBlocks);
        rBlocks.mnVersion = Version(rVersions.countUp());
    }
    return aBlockCells;
}
}

/* vim:set shiftwidth=4 softtabstop=4 expandtab cinoptions=b1,g0,N-s cinkeys+=0=break: */
