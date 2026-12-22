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

#include <VectorBlockEntries.hxx>

#include <tools/json_writer.hxx>

namespace sc::vector
{
OString colorToHex(const Color& rColor) { return "#" + rColor.AsRGBHexString().toUtf8(); }

void writeCells(tools::JsonWriter& rWriter, const ScRange& rCells)
{
    rWriter.put("startColumn", sal_Int32(rCells.aStart.Col()));
    rWriter.put("startRow", sal_Int32(rCells.aStart.Row()));
    rWriter.put("endColumn", sal_Int32(rCells.aEnd.Col()));
    rWriter.put("endRow", sal_Int32(rCells.aEnd.Row()));
}

OUString BlockKey::toString() const
{
    return OUString::number(mnRow) + ":" + OUString::number(mnColumn);
}

OString blockCellsJson(const std::map<BlockKey, ScRange>& rBlockCells)
{
    tools::JsonWriter aWriter;
    {
        auto aArray = aWriter.startArray("blocks");
        for (const auto& [rKey, rCells] : rBlockCells)
        {
            auto aEntry = aWriter.startStruct();
            aWriter.put("blockRow", rKey.mnRow);
            aWriter.put("blockColumn", rKey.mnColumn);
            writeCells(aWriter, rCells);
        }
    }
    // Return only the array, which becomes the value of a field in the answer.
    const OString aDocument = aWriter.finishAndGetAsOString();
    const sal_Int32 nStart = aDocument.indexOf('[');
    const sal_Int32 nEnd = aDocument.lastIndexOf(']');
    return nStart >= 0 && nEnd >= nStart ? aDocument.copy(nStart, nEnd - nStart + 1) : "[]"_ostr;
}

void writeEntry(tools::JsonWriter& rWriter, sal_uInt64 nId, const EntryState& rEntry)
{
    rWriter.put("id", sal_Int64(nId));
    rWriter.put("version", sal_Int64(rEntry.mnVersion.get()));
    rWriter.putRaw(Concat2View("\"content\": " + rEntry.maContent));
}

std::vector<sal_uInt64> removedEntries(const RemovedEntries& rRemoved, const BlockKey& rKey,
                                       Version nFrom)
{
    std::vector<sal_uInt64> aIds;
    for (auto aIterator = rRemoved.lower_bound({ rKey, 0 });
         aIterator != rRemoved.end() && aIterator->first.first == rKey; ++aIterator)
    {
        if (aIterator->second > nFrom)
            aIds.push_back(aIterator->first.second);
    }
    return aIds;
}

void writeIds(tools::JsonWriter& rWriter, std::string_view aName,
              const std::vector<sal_uInt64>& rIds)
{
    auto aArray = rWriter.startArray(aName);
    for (const sal_uInt64 nId : rIds)
        rWriter.putSimpleValue(sal_Int64(nId));
}
}

/* vim:set shiftwidth=4 softtabstop=4 expandtab cinoptions=b1,g0,N-s cinkeys+=0=break: */
