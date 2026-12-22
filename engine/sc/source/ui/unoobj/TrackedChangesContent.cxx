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

#include <TrackedChangesContent.hxx>

#include <ShownChanges.hxx>
#include <VectorContent.hxx>

#include <chgtrack.hxx>
#include <document.hxx>

#include <tools/json_writer.hxx>

#include <algorithm>
#include <iterator>
#include <limits>

namespace
{
std::string_view changeTypeName(ScChangeActionType eType)
{
    switch (eType)
    {
        case SC_CAT_INSERT_COLS:
            return "insertColumns";
        case SC_CAT_INSERT_ROWS:
            return "insertRows";
        case SC_CAT_INSERT_TABS:
            return "insertSheet";
        case SC_CAT_DELETE_COLS:
            return "deleteColumns";
        case SC_CAT_DELETE_ROWS:
            return "deleteRows";
        case SC_CAT_DELETE_TABS:
            return "deleteSheet";
        case SC_CAT_MOVE:
            return "move";
        case SC_CAT_CONTENT:
            return "content";
        case SC_CAT_REJECT:
            return "reject";
        default:
            return "unknown";
    }
}
}

namespace sc
{
bool TrackedChangesContent::paintReaches(const ScRange& rPainted, const ScDocument& rDocument) const
{
    // Accepting or rejecting changes and a change of the change view settings paint the whole
    // sheet. Anything else that changes a shown mark, such as an undo or a merge, paints the cells
    // of the mark.
    if (rPainted.aStart.Col() == 0 && rPainted.aStart.Row() == 0
        && rPainted.aEnd.Col() >= rDocument.MaxCol() && rPainted.aEnd.Row() >= rDocument.MaxRow())
        return true;
    for (const auto& [rKey, rCells] : maReach)
    {
        if (rCells.Intersects(rPainted))
            return true;
    }
    return false;
}

void TrackedChangesContent::resolve(ScDocument& rDocument, SCTAB nTab,
                                    svx::vector::PartVersionTracker& rVerTracker,
                                    const vector::BumpBlock& rBumpBlock,
                                    const std::function<bool(const vector::BlockKey&)>& rHoldsBlock)
{
    const ScChangeTrack* pTrack = rDocument.GetChangeTrack();
    const sal_uInt64 nActionMax = pTrack ? pTrack->GetActionMax() : 0;
    if (!mbDirty && nActionMax == mnActionMax)
        return;
    // Clear the mark before the write, so a hint during it marks the changes again.
    mbDirty = false;
    mnActionMax = nActionMax;

    // Where each shown change put its content on the sheet and, for a move, where it took the
    // content from, in the order the changes were made. A move between sheets shows only one of
    // the two here, and a move on the sheet shows twice in a row.
    std::vector<std::pair<sal_uInt64, ChangeMark>> aShown;
    forEachShownChange(
        rDocument, nTab, ScRange(0, 0, nTab, rDocument.MaxCol(), rDocument.MaxRow(), nTab),
        [&aShown, &rDocument](const ShownChange& rChange)
        {
            const sal_uInt64 nId = rChange.mrAction.GetActionNumber();
            if (aShown.empty() || aShown.back().first != nId)
                aShown.emplace_back(nId, ChangeMark{ changeTypeName(rChange.mrAction.GetType()),
                                                     rChange.maColor, std::nullopt, std::nullopt });
            ChangeMark& rMark = aShown.back().second;
            // The mark of one cell goes around the whole merged area the cell starts.
            ScRange aRange = rChange.maRange;
            if (aRange.aStart == aRange.aEnd)
                rDocument.ExtendMerge(aRange);
            (rChange.mbMoveSource ? rMark.moFrom : rMark.moRange) = aRange;
        });

    std::map<sal_uInt64, ChangeState> aWritten;
    for (auto& [nId, rMark] : aShown)
    {
        ChangeState& rChange = aWritten.emplace_hint(aWritten.end(), nId, ChangeState())->second;
        // A mark that shows as it did keeps its JSON, so a new change writes only its own JSON,
        // however many changes the sheet has.
        auto aHeld = maChanges.find(nId);
        rChange.maEntry.maContent = aHeld != maChanges.end() && aHeld->second.maMark == rMark
                                        ? aHeld->second.maEntry.maContent
                                        : writeChangeContent(rMark);
        const ScRange& rFirst = rMark.moRange ? *rMark.moRange : *rMark.moFrom;
        rChange.maBlock = VectorContent::blockOf(rFirst.aStart.Col(), rFirst.aStart.Row());
        rChange.maCells = rFirst;
        if (rMark.moRange && rMark.moFrom)
            rChange.maCells.ExtendTo(*rMark.moFrom);
        rChange.maMark = std::move(rMark);
    }

    maReach = vector::takeWritten(maChanges, aWritten, maRemovedChanges, maReachJson, rVerTracker,
                                  rBumpBlock);

    maChangesByBlock.clear();
    maChangesByBlock.reserve(maChanges.size());
    for (const auto& [nId, rChange] : maChanges)
        maChangesByBlock.emplace_back(rChange.maBlock, nId);
    std::sort(maChangesByBlock.begin(), maChangesByBlock.end());
    dropRemovedChanges(rHoldsBlock);
}

OString TrackedChangesContent::writeChangeContent(const ChangeMark& rMark)
{
    tools::JsonWriter aWriter;
    aWriter.put("type", rMark.maType);
    aWriter.put("color", vector::colorToHex(rMark.maColor));
    if (rMark.moRange)
    {
        auto aNode = aWriter.startNode("range");
        vector::writeCells(aWriter, *rMark.moRange);
    }
    if (rMark.moFrom)
    {
        auto aNode = aWriter.startNode("from");
        vector::writeCells(aWriter, *rMark.moFrom);
    }
    return aWriter.finishAndGetAsOString();
}

void TrackedChangesContent::dropRemovedChanges(
    const std::function<bool(const vector::BlockKey&)>& rHoldsBlock)
{
    using ChangeOfBlock = std::pair<vector::BlockKey, sal_uInt64>;
    constexpr sal_uInt64 nLastId = std::numeric_limits<sal_uInt64>::max();
    auto aRecord = maRemovedChanges.begin();
    while (aRecord != maRemovedChanges.end())
    {
        const vector::BlockKey aKey = aRecord->first.first;
        const auto aEnd = maRemovedChanges.upper_bound(ChangeOfBlock(aKey, nLastId));
        // A client holds only blocks that the sheet holds.
        if (!rHoldsBlock(aKey))
        {
            aRecord = maRemovedChanges.erase(aRecord, aEnd);
            continue;
        }
        const size_t nRecords = static_cast<size_t>(std::distance(aRecord, aEnd));
        const size_t nHeld = static_cast<size_t>(
            std::upper_bound(maChangesByBlock.begin(), maChangesByBlock.end(),
                             ChangeOfBlock(aKey, nLastId))
            - std::lower_bound(maChangesByBlock.begin(), maChangesByBlock.end(),
                               ChangeOfBlock(aKey, 0)));
        if (nRecords <= constKeptRemovedChanges || nRecords <= nHeld)
        {
            aRecord = aEnd;
            continue;
        }
        // Once the records outnumber the changes of the block, a client that holds the block from
        // before them gets all its changes, which is less to send.
        vector::Version nNewest = vector::Version::NotSet;
        for (auto aIterator = aRecord; aIterator != aEnd; ++aIterator)
            nNewest = std::max(nNewest, aIterator->second);
        vector::Version& rFrom = maRemovedChangesFrom[aKey];
        rFrom = std::max(rFrom, nNewest);
        aRecord = maRemovedChanges.erase(aRecord, aEnd);
    }
}

void TrackedChangesContent::writeBlock(tools::JsonWriter& rWriter, const vector::BlockKey& rKey,
                                       vector::Version nFrom) const
{
    // The tracked changes whose marks start in the block: the ones added or changed after nFrom,
    // in the order they were made, and the ones that left the block after nFrom. A client that
    // holds the block from before the dropped records gets all the changes of the block instead.
    // A block with none of these has no node.
    const auto aRemovedFrom = maRemovedChangesFrom.find(rKey);
    const bool bAllChanges = nFrom != vector::Version::Whole
                             && aRemovedFrom != maRemovedChangesFrom.end()
                             && nFrom < aRemovedFrom->second;
    const vector::Version nChangesFrom = bAllChanges ? vector::Version::Whole : nFrom;
    const std::vector<sal_uInt64> aRemovedChanges
        = nChangesFrom != vector::Version::Whole
              ? vector::removedEntries(maRemovedChanges, rKey, nChangesFrom)
              : std::vector<sal_uInt64>();
    std::vector<sal_uInt64> aChangedChanges;
    for (auto aIterator = std::lower_bound(maChangesByBlock.begin(), maChangesByBlock.end(),
                                           std::pair<vector::BlockKey, sal_uInt64>(rKey, 0));
         aIterator != maChangesByBlock.end() && aIterator->first == rKey; ++aIterator)
    {
        if (maChanges.at(aIterator->second).maEntry.mnVersion > nChangesFrom)
            aChangedChanges.push_back(aIterator->second);
    }
    if (!bAllChanges && aRemovedChanges.empty() && aChangedChanges.empty())
        return;

    auto aTrackedChanges = rWriter.startNode("trackedChanges");
    rWriter.put("allChanges", bAllChanges);
    {
        auto aChanged = rWriter.startArray("changed");
        for (const sal_uInt64 nId : aChangedChanges)
        {
            auto aChange = rWriter.startStruct();
            vector::writeEntry(rWriter, nId, maChanges.at(nId).maEntry);
        }
    }
    vector::writeIds(rWriter, "removed", aRemovedChanges);
}

void TrackedChangesContent::writeSheet(tools::JsonWriter& rWriter) const
{
    auto aTrackedChanges = rWriter.startNode("trackedChanges");
    rWriter.putRaw(Concat2View("\"blocks\": " + maReachJson.maContent));
}
}

/* vim:set shiftwidth=4 softtabstop=4 expandtab cinoptions=b1,g0,N-s cinkeys+=0=break: */
