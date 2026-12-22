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

#include "VectorBlockEntries.hxx"

#include <address.hxx>
#include <sal/types.h>
#include <tools/color.hxx>

#include <functional>
#include <map>
#include <optional>
#include <string_view>
#include <utility>
#include <vector>

class ScDocument;

namespace tools
{
class JsonWriter;
}

namespace sc
{
/** The tracked changes that the change view settings show on one sheet, as entries of the blocks
    of cells. A change is named by the number of the change, and travels with the block that holds
    the first cell of its mark. Each change carries the version of its last change, and a block
    records the version at which each change left it.
 */
class TrackedChangesContent
{
public:
    /// A block keeps the records of the tracked changes that left it while there are at most
    /// this many, or no more than the changes it still holds.
    static constexpr size_t constKeptRemovedChanges = 64;

    /// The tracked changes or the change view settings may have changed.
    void markDirty() { mbDirty = true; }
    /// Whether a paint of rPainted can change the tracked changes that the sheet shows, other
    /// than a new change. A new change counts up the number of the last change instead.
    bool paintReaches(const ScRange& rPainted, const ScDocument& rDocument) const;
    /** Compare the tracked changes that the sheet nTab shows with the ones written before. The
        changed ones get a new version from rVerTracker, and rBumpBlock gives it to the blocks they
        joined or left. rHoldsBlock tells the blocks the sheet holds, the only ones that keep the
        records of the changes that left them. */
    void resolve(ScDocument& rDocument, SCTAB nTab, svx::vector::PartVersionTracker& rVerTracker,
                 const vector::BumpBlock& rBumpBlock,
                 const std::function<bool(const vector::BlockKey&)>& rHoldsBlock);
    /// Write the trackedChanges node of the block with the changes that changed after nFrom, or
    /// nothing when no change of the block did.
    void writeBlock(tools::JsonWriter& rWriter, const vector::BlockKey& rKey,
                    vector::Version nFrom) const;
    /// The version at which the blocks that hold changes, or the cells their marks reach, last
    /// changed.
    vector::Version blocksVersion() const { return maReachJson.mnVersion; }
    /// Write the trackedChanges node of the sheet, with the blocks that hold changes.
    void writeSheet(tools::JsonWriter& rWriter) const;

private:
    /// What the mark of a tracked change shows.
    struct ChangeMark
    {
        /// The name of the type of the change, as the JSON gives it.
        std::string_view maType;
        /// The color of the type, or that of the author when the type has none.
        Color maColor;
        /// The cells the change put its content into.
        std::optional<ScRange> moRange;
        /// The cells a move took its content from.
        std::optional<ScRange> moFrom;

        bool operator==(const ChangeMark&) const = default;
    };

    /// A tracked change shown on the sheet, as it was last written.
    struct ChangeState
    {
        vector::EntryState maEntry;
        ChangeMark maMark;
        /// The block holding the first cell of the mark, which the change travels with.
        vector::BlockKey maBlock;
        /// The cells the marks of the change go around.
        ScRange maCells;
    };

    /// The JSON of the content of a tracked change.
    static OString writeChangeContent(const ChangeMark& rMark);
    /** Drop the records of the changes that left a block once there are more of them than
        constKeptRemovedChanges and than the changes the block holds, and the records of the
        blocks the sheet does not hold. */
    void dropRemovedChanges(const std::function<bool(const vector::BlockKey&)>& rHoldsBlock);

    /// The tracked changes or the change view settings may have changed.
    bool mbDirty = true;
    /// The number of the last tracked change when the changes were last compared, or 0 when
    /// nothing was recorded.
    sal_uInt64 mnActionMax = 0;
    /// The tracked changes shown on the sheet, by the number of the change.
    std::map<sal_uInt64, ChangeState> maChanges;
    /// The numbers of the changes in maChanges with the block each travels with, sorted by block
    /// and then by number.
    std::vector<std::pair<vector::BlockKey, sal_uInt64>> maChangesByBlock;
    /// The changes that left a block. A change whose mark moved to another block left the one it
    /// was in.
    vector::RemovedEntries maRemovedChanges;
    /// The version after which the records of the changes that left a block are complete, by
    /// block. The records up to it were dropped. A block that is not here has all its records.
    std::map<vector::BlockKey, vector::Version> maRemovedChangesFrom;
    /// The blocks that hold changes, each with the cells the marks of its changes reach.
    std::map<vector::BlockKey, ScRange> maReach;
    /// The JSON of maReach, with the version at which it last changed.
    vector::EntryState maReachJson;
};
}

/* vim:set shiftwidth=4 softtabstop=4 expandtab cinoptions=b1,g0,N-s cinkeys+=0=break: */
