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

#include "TrackedChangesContent.hxx"
#include "VectorBlockEntries.hxx"

#include <address.hxx>
#include <drawinglayer/primitive2d/Primitive2DContainer.hxx>
#include <tools/color.hxx>
#include <scdllapi.h>
#include <cpo/uno/Reference.hxx>
#include <drawinglayer/processor2d/Primitive2dJsonProcessor.hxx>
#include <drawinglayer/processor2d/VectorResourceCache.hxx>
#include <rtl/ref.hxx>
#include <rtl/string.hxx>
#include <sal/types.h>
#include <svl/lstner.hxx>
#include <svx/VectorPart.hxx>
#include <tools/Guid.hxx>
#include <tools/gen.hxx>
#include <tools/long.hxx>

#include <map>
#include <memory>
#include <optional>
#include <set>
#include <string_view>
#include <unordered_map>
#include <unordered_set>
#include <utility>
#include <vector>

class ScDocShell;
class ScDocument;
class ScTabViewShell;
class ScRange;
class SfxHint;
class SdrObject;

namespace tools
{
class JsonWriter;
}

namespace sc
{
class ChartModifyListener;
class SheetListener;
struct CellPrimitiveLayers;

/// The text a view types into a cell, with the cells it covers and the fill behind it.
struct CellEditContent
{
    SCCOL mnStartColumn;
    SCROW mnStartRow;
    SCCOL mnEndColumn;
    SCROW mnEndRow;
    /// The text, in twips from the upper left corner of the start cell.
    drawinglayer::primitive2d::Primitive2DContainer maContent;
    Color maBackground;
};

/// The text rViewShell types into a cell of the sheet nTab, if it edits one there.
std::optional<CellEditContent> cellEditContentOf(ScTabViewShell& rViewShell, SCTAB nTab);

/** The content of the area of the sheet an embedded spreadsheet shows, for the container to draw
    while the spreadsheet is active in place: the page, the grid, the cells and the text a view
    types into one, in twips from the upper left corner of the area. rSize is set to the size of
    the area, in twips.
 */
drawinglayer::primitive2d::Primitive2DContainer inPlaceContentOf(ScDocShell& rDocShell,
                                                                 Size& rSize);

/** The content of the sheets of one document as JSON primitives, for clients that draw it
    themselves.

    The part is a sheet. Its id is the GUID of the table of the sheet, in the form
    tools::Guid::getString writes it, so a sheet keeps its id, its state and its versions when it
    moves to another index, and when other sheets are inserted or deleted. Every answer and push
    looks the sheet index up from the GUID, and a hint that names a sheet index goes to the state
    of the sheet that is at the index then. The undo of a sheet delete makes a new table, so the
    sheet it brings back is a new part with a new id.

    The cells are cut into blocks of a fixed number of rows and columns, named by block row and
    block column. The cells are laid out in the exact geometry of the document, and each position of
    their primitives is written relative to the cells, as [column, offset] or [row, offset] (see
    CellPositionJsonProcessor), so the content stays right when a column or a row changes size. A
    block has parts: the borders of the whole block, and the other layers of each row. A drawing
    object is named by its unique id and anchored to a cell, in twips from the top-left corner of
    that cell. It travels with the block that holds its anchor cell, and the sheet names the blocks
    whose objects paint over which cells. A tracked change that the change view settings show is
    named by the number of the change, and travels the same way with the block that holds the first
    cell of its mark, and the sheet names the blocks whose change marks reach which cells.

    The mode of a request names nothing about the content: a sheet is held once for each mode a
    client asks for, so a client gets its answers and pushes in the mode it asked in.

    Every block part and drawing object carries the version of its last change, and a block the
    newest version of its parts. Versions count up from svx::vector::Version::First per sheet in
    the document epoch. A
    change that leaves the JSON as it was keeps the version, so a client gets only changed parts.
 */
class SAL_DLLPUBLIC_RTTI VectorContent final : public SfxListener
{
public:
    /// The mode the browser asks in.
    static constexpr sal_Int32 constCellPositionsMode = -1;
    /// The most changed blocks built again at once while no view tells what it shows. Otherwise
    /// only the changed blocks a view shows are built, and the others are named stale, so each is
    /// built again when a client asks for it.
    static constexpr size_t constEagerBlocks = 16;
    /// The most bytes of compressed block JSON the document keeps, over all its sheets. The JSON
    /// of the blocks used longest ago is dropped beyond it, and such a block is built again when
    /// a client asks for it or a push carries it, with the versions of its parts kept where they
    /// did not change. The JSON of a dense block is large, but its rows repeat each other, so it
    /// compresses well.
    static constexpr size_t constHeldContentBytes = 8 * 1024 * 1024;

    explicit VectorContent(ScDocShell& rDocShell);
    virtual ~VectorContent() override;

    /// Answer the commands of svx::vector::PartCommand, other than Graphic and Font.
    void getCommandValues(tools::JsonWriter& rWriter, std::string_view rCommand);
    /// Answer a VectorRenderingGraphics or a VectorRenderingFont command, as
    /// svx::vector::answerResourceCommand does.
    std::string getVectorResource(std::string_view rCommand) const;
    /// The bytes of block JSON kept, over all sheets.
    SC_DLLPUBLIC size_t heldContentBytes() const;
    /// Keep at most nBytes of block JSON, instead of constHeldContentBytes.
    void setHeldContentBudget(size_t nBytes) { mnHeldContentBudget = nBytes; }

    /// Write the changes of a sheet since it was last pushed, or nothing when it did not change.
    void pushDelta(tools::JsonWriter& rWriter, std::string_view rPartId, sal_Int32 nMode);
    /// Drop the state of the sheet that rPartId names.
    void forgetSheet(std::string_view rPartId);

    /// Take a hint about painted ranges, finished changes, or inserted, removed, moved sheets. The
    /// sheets a hint names are the indexes they have when the hint comes.
    void documentHint(const SfxHint& rHint);

    /// The cells of the range got new results, or get them when they are next read.
    void cellsChanged(const ScRange& rRange);

    /// The text of a cell or a shape that is edited in place on the sheet changed.
    void textEditChanged(SCTAB nTab);

    /// The chart with this model, on the sheet, changed.
    void chartChanged(SCTAB nTab, const cpo::uno::Reference<cpo::uno::XInterface>& rChart);

    /// Write the entry of an object that is not on a sheet yet, as drawn on sheet nTab, into the
    /// open array, in twips from the top-left corner of the sheet. The browser shows it while the
    /// object is dragged out.
    void writeObjectOnNoSheet(tools::JsonWriter& rWriter, SCTAB nTab, SdrObject& rObject);

    /// The block that holds a cell.
    static vector::BlockKey blockOf(SCCOL nColumn, SCROW nRow)
    {
        return { nRow / vector::constBlockRows, nColumn / vector::constBlockColumns };
    }

    virtual void Notify(SfxBroadcaster& rBroadcaster, const SfxHint& rHint) override;

private:
    using BlockKey = vector::BlockKey;
    using BlockRowSet = vector::BlockRowSet;
    using EntryState = vector::EntryState;
    using RemovedEntries = vector::RemovedEntries;
    using Version = svx::vector::Version;

    /// The far blocks whose text overflows into a block from one side, and the columns read to
    /// find them. A change in other columns does not change them.
    struct OverflowSources
    {
        std::set<BlockKey> maBlocks;
        SCCOL mnFirstColumn = 0;
        SCCOL mnLastColumn = 0;
    };

    /**
     * Stores several byte sequences, or parts, joined and compressed as one
     * buffer.
     */
    class PackedParts
    {
    public:
        /**
         * Join the parts, compress them as one and store the result. A
         * failed compression leaves the object empty.
         */
        void pack(const std::vector<OString>& rParts);

        /**
         * Decompress the stored buffer and split it into its parts. Return no
         * parts when nothing is stored.
         */
        std::vector<OString> unpack() const;

        void clear();
        bool empty() const { return maBytes.empty(); }

        /** Get the size of stored compressed bytes. */
        std::size_t size() const { return maBytes.size(); }

    private:
        std::vector<char> maBytes;
        /** End offsets of the uncompressed parts. */
        std::vector<sal_Int32> maEnds;
    };

    struct BlockState
    {
        /// The newest version of the parts of the block, its objects included.
        Version mnVersion = Version::NotSet;
        /// The version the block was first written at. No earlier version of the block exists.
        Version mnCreatedVersion = Version::NotSet;
        /// The version a client asked for the block at, after it was named stale: by a push to
        /// every client, or by the answer that first wrote it to the one client that holds it.
        /// Each client asks for it again before it draws from it, so the pushes leave out the
        /// parts up to this version.
        Version mnAskedVersion = Version::NotSet;
        /// The rows that may have changed. The borders of the whole block are looked at again
        /// either way.
        BlockRowSet maDirtyRows;
        /// The block was named stale since rows of it were last marked, so the clients know to ask
        /// for it: by a push, or by the answer that first wrote it, when only that client held it.
        bool mbStaleSent = false;
        /// The use count of the document when the block was last built or asked for.
        sal_uInt64 mnLastUse = 0;
        /**
         * JSON parts of the block. The first part stores the borders,
         * and each part after it stores one row:
         *
         *   {borders}{row 0}{row 1} ... {row 63}
         *
         * If a row has nothing to draw, no bytes are stored.
         */
        PackedParts maPacked;
        /// The JSON of the range the cells of the block cover.
        OString maBounds;
        /// The version and hash of the borders of the whole block, whose JSON is in maPacked. A
        /// hash of 0 means there are none.
        EntryState maBorders;
        /// The version and hash of the other layers of each block row, from the first on. A row
        /// that draws nothing has a hash of 0.
        std::vector<EntryState> maRows;
        /// The far blocks whose text overflows into the block from the left and from the right,
        /// found again after a change in the columns they were found from.
        std::optional<OverflowSources> moFromLeft;
        std::optional<OverflowSources> moFromRight;

        /**
         * Check whether the block content may be outdated and need a re-sync
         * with the document.
         */
        bool dirty() const { return !maDirtyRows.empty(); }
    };

    /// A block as it was just written, in the parts of BlockState. The parts carry no version.
    struct BlockContent
    {
        OString maBounds;
        EntryState maBorders;
        /// Only the rows that the write was asked for are written. The others are empty and say
        /// nothing about the block.
        std::vector<EntryState> maRows;
    };

    /// Rows or columns inserted or removed, which moved the cells after them.
    struct Shift
    {
        bool mbRows;
        /// The first row or column moved, and how far. Removed ones lie before it, by a negative
        /// distance.
        SCCOLROW mnAt;
        SCCOLROW mnBy;
        /// The columns, for rows, or the rows, for columns, across which the cells moved.
        SCCOLROW mnAcrossFirst;
        SCCOLROW mnAcrossLast;
    };

    /// A drawing object as it was last written.
    struct ObjectState
    {
        EntryState maEntry;
        /// The cell the object is anchored to, which its content is written from.
        ScAddress maAnchor;
        /// The block holding the anchor cell, which the object travels with.
        BlockKey maBlock;
        /// The cells the object paints over.
        ScRange maCells;
        /// The snap rectangle of the object in 1/100 mm from the start of its anchor cell.
        tools::Rectangle maPlace;
        /// The box the object paints, in twips from the start of its anchor cell.
        tools::Rectangle maPaintedPlace;
    };

    struct SheetState : svx::vector::PartState
    {
        /// The id of the part: the GUID of the sheet in the form the document writes it.
        OString maPartId;
        /// The index of the sheet in the answer or push being written. Each one looks the index
        /// up from the GUID before it writes, so the index follows the sheet when it moves.
        SCTAB mnTab = 0;

        std::map<BlockKey, BlockState> maBlocks;

        /// Every drawing object may have changed.
        bool mbObjectsDirty = true;
        /// The drawing objects that may have changed, by id, when not every one may have.
        std::set<sal_uInt64> maDirtyObjects;
        /// Row or column sizes changed, which can move objects without an object change hint.
        bool mbSizesChanged = false;
        std::unordered_map<sal_uInt64, ObjectState> maObjects;
        /// The objects that left a block. An object that moved to another block left the one it
        /// was in.
        RemovedEntries maRemovedObjects;
        std::vector<sal_uInt64> maObjectOrder;
        /// The blocks that hold objects, each with the cells its objects paint over.
        EntryState maObjectBlocks;

        /// The tracked changes shown on the sheet.
        TrackedChangesContent maTrackedChanges;

        EntryState maSheet;
        /// The text edits as they were last pushed.
        OString maLastTextEdits;
        /// A text edit changed since the last push. The push goes out even when the edits read
        /// the same, because a client shows what it typed until the engine answers.
        bool mbTextEditChanged = false;
        /// The rows and columns moved since the last push, which tells the clients, so they show
        /// a stale block moved the same way until it is built again.
        std::vector<Shift> maShifts;
    };

    /** A block asked for, with the version of it that the asking client has. */
    struct BlockRequest
    {
        BlockKey maKey;
        Version mnClientVersion = Version::Whole;
    };

    /// Answer a request for the primitives of a sheet.
    void writeRequestedSheet(tools::JsonWriter& rWriter, const svx::vector::PartRequest& rRequest);
    /// Write the answer or the push for the sheet. nMode is only named back in the header.
    void writeVectorPrimitives(tools::JsonWriter& rWriter, SheetState& rState, sal_Int32 nMode,
                               const std::vector<BlockRequest>& rBlocks, Version nSinceVersion,
                               bool bPush, std::optional<sal_Int64> oRequestId = std::nullopt);

    /**
     * Compare the sheet with what was written last, and count the version
     * up for what differs. Return the requested blocks that were built only
     * in the rows a view shows.
     */
    std::set<BlockKey> resolveAll(SheetState& rState, const std::vector<BlockRequest>& rBlocks,
                                  Version nSince, bool bPush);

    /** Check whether a push has something to send while the version is unchanged. */
    static bool isPushDue(const SheetState& rState, std::string_view rTextEdits);

    /** Write the fields that come before "from" and "version". */
    void writeHeader(tools::JsonWriter& rWriter, const SheetState& rState, bool bDelta,
                     sal_Int32 nMode, const std::vector<BlockRequest>& rBlocks, bool bPush,
                     std::optional<sal_Int64> oRequestId) const;

    /** Write the content of the sheet that is newer than nSince. */
    void writeEntries(tools::JsonWriter& rWriter, SheetState& rState,
                      const std::vector<BlockRequest>& rBlocks, Version nSince, bool bPush,
                      const std::set<BlockKey>& rPartlyBuilt, const OString& rTextEdits);

    void listenToDrawLayer();
    /// Listen for the cells that get new results on the sheet with this GUID, which is at nTab.
    void listenToSheet(const tools::Guid& rGuid, SCTAB nTab);
    /// The state of the sheet at nTab, which is made when no client asked for the sheet before.
    SheetState& sheetState(SCTAB nTab);
    /// Follow a change of the sheet list: drop the state of each sheet that left the document,
    /// listen to each held sheet at the index it has now, and compare each held sheet with the
    /// document again.
    void sheetListChanged();
    /// Mark the rows of the range in every held block of its block rows.
    void markRangeDirty(const ScRange& rRange);
    static void markRowsDirty(BlockState& rBlock, BlockRowSet aRows);
    void markObjectDirty(SCTAB nTab, sal_uInt64 nId);
    /// The state of the sheet at nTab, or nullptr when no client asked for the sheet.
    SheetState* stateOf(SCTAB nTab);
    /// Tell the views that the sheet at nTab changed, when a client asked for the sheet.
    void notifyViews(SCTAB nTab);
    /// Tell the views that the sheet with this GUID changed, when a client asked for the sheet.
    void notifyViewsOf(const tools::Guid& rGuid);
    /// Tell the views of the sheets whose cells changed since they were last told.
    void notifyChangedSheets();

    /// Build the rows that a view shows of the blocks that may have changed since the last push
    /// again. The other blocks and rows wait for a client to ask for them, as the blocks named
    /// stale before do, apart from their rows a view shows when bPush. While no view tells what
    /// it shows, up to constEagerBlocks changed blocks are built wherever they are.
    void resolveDirtyBlocks(SheetState& rState, bool bPush);
    /// Whether a row or column shift since the last push moved cells of the block.
    static bool isShifted(const SheetState& rState, const BlockKey& rKey);
    /// A range of blocks, both ends included, and the rows of the sheet that a view shows of them.
    struct BlockRange
    {
        sal_Int32 mnFirstRow;
        sal_Int32 mnLastRow;
        sal_Int32 mnFirstColumn;
        sal_Int32 mnLastColumn;
        SCROW mnFirstShownRow;
        SCROW mnLastShownRow;

        bool holds(const BlockKey& rKey) const
        {
            return rKey.mnRow >= mnFirstRow && rKey.mnRow <= mnLastRow
                   && rKey.mnColumn >= mnFirstColumn && rKey.mnColumn <= mnLastColumn;
        }
        /// The shown rows of a block in the range.
        BlockRowSet shownRows(sal_Int32 nBlockRow) const;
    };
    /// The blocks of the sheet that the views show, from the visible areas their clients told:
    /// those in each area with one more block left and right, which the browser draws from too,
    /// and those of the frozen rows and columns beside the area. Only the rows in an area are
    /// shown, from the first row of a merged area that reaches into it from the block above.
    std::vector<BlockRange> shownBlocks(SCTAB nTab) const;
    /// The blocks of the sheet that one view shows, as in shownBlocks.
    void addShownBlocks(std::vector<BlockRange>& rShown, const ScTabViewShell& rViewShell,
                        SCTAB nTab) const;
    /// The rows to build of a block that no client holds yet: those that the asking view shows,
    /// or all of them when it shows none.
    static BlockRowSet firstBuiltRows(const SheetState& rState, const BlockKey& rKey,
                                      const std::vector<BlockRange>& rShown);
    /// The row at a position down the sheet, in twips, or the last row for a position past its
    /// end.
    static SCROW rowAt(const ScDocument& rDocument, SCTAB nTab, tools::Long nTwips);
    /// The column at a position across the sheet, in twips, or the last column for a position
    /// past its end.
    static SCCOL columnAt(const ScDocument& rDocument, SCTAB nTab, tools::Long nTwips);
    /// The index of the sheet whose GUID the part id is, or nothing when the id names no sheet of
    /// the document. An id names a sheet in the one form the document writes it in.
    std::optional<SCTAB> sheetOfPartId(std::string_view rPartId) const;
    /// The cell an object not inside a group is anchored to. An object anchored to the page takes
    /// the cell under its top-left corner, the way the office anchors it when asked to.
    static ScAddress anchorCellOf(const ScDocument& rDocument, SCTAB nTab, SdrObject& rObject);
    /// The top-left corner of a cell in twips from the top-left of the sheet. On a sheet laid out
    /// right to left the sheet is mirrored, so the corner is left of the origin.
    static Point cellStartTwips(const ScDocument& rDocument, SCTAB nTab, const ScAddress& rCell);
    /// The cells a box in twips paints over, or the anchor cell alone for an empty box.
    static ScRange cellsOf(const ScDocument& rDocument, SCTAB nTab,
                           const tools::Rectangle& rBoxTwips, const ScAddress& rAnchor);
    /// The JSON of the layers of one block part, with their paint range and text styles, and the
    /// positions relative to the cells from the origin cell on. The JSON is empty when the layers
    /// draw nothing.
    void writeLayers(const CellPrimitiveLayers& rLayers, SCTAB nTab, SCCOL nOriginColumn,
                     SCROW nOriginRow, OString& rContent, std::vector<sal_Int32>& rUsedTextStyles,
                     const std::set<BlockKey>& rReachingBlocks = {});
    /** The blocks two or more blocks left of or above the given block that hold the first cell
        of a merged area reaching into it. The block of the first cell draws the whole area, and
        a client holds only the blocks next to its view, so it asks for these too.
     */
    static std::set<BlockKey> reachingBlocks(const ScDocument& rDocument, SCTAB nTab,
                                             const BlockKey& rKey);
    /** The blocks two or more blocks left of the given block, or right of it, that hold a cell
        whose text may overflow into it over empty cells. The block of the cell draws the whole
        text, so a client asks for these too, as for a merged area.
     */
    static OverflowSources overflowSources(ScDocument& rDocument, SCTAB nTab,
                                           const BlockKey& rKey, bool bFromRight);
    /// Whether a push since nSince writes the entry of the block.
    static bool isPushed(const BlockState& rBlock, Version nSince);
    /// The version after which a push since nSince writes the parts of the block.
    static Version pushedFrom(const BlockState& rBlock, Version nSince);
    /// Name the held blocks of a push since nSince that may have changed and were not built
    /// again: those not named in a push before, and those whose entry the push writes, which a
    /// client would take as up to date.
    static void writeStaleBlocks(tools::JsonWriter& rWriter, const SheetState& rState,
                                 Version nSince);
    /// Build the block again where it may have changed, or whole where its content was dropped,
    /// and give the changed parts a new version. Of a held block and of a new one only the rows
    /// in aRows are built, and the other changed rows stay marked.
    void resolveBlock(SheetState& rState, const BlockKey& rKey,
                      BlockRowSet aRows = BlockRowSet::all());
    /// Drop the JSON of the blocks used longest ago, of any sheet, beyond the budget.
    void dropOldContent();
    static sal_uInt64 contentHash(std::string_view rContent);
    /// Write the borders of the block, which name the far blocks drawing into it, and the rows
    /// in aBuiltRows.
    BlockContent writeBlockContent(const SheetState& rState, const BlockKey& rKey,
                                   BlockRowSet aBuiltRows,
                                   const std::set<BlockKey>& rReachingBlocks);
    void resolveObjects(SheetState& rState);
    /// Write the object from its anchor cell, and record the cells it paints over in rCells and
    /// the box it paints from the start of that cell in rPaintedPlace.
    OString writeObjectContent(SdrObject& rObject, const ScAddress& rAnchor, ScRange& rCells,
                               tools::Rectangle& rPaintedPlace);
    /// Gives a held block of the sheet the version of a change to its entries, so the block is
    /// sent again.
    static vector::BumpBlock bumpBlockOf(SheetState& rState);
    void resolveSheet(SheetState& rState);
    OString writeTextEdits(SCTAB nTab);
    /// The shape whose text the view edits on the sheet, or nullptr.
    static const SdrObject* shapeTextEditOn(ScTabViewShell& rViewShell, SCTAB nTab);
    /// Whether a view edits the text of a shape on the sheet.
    bool anyShapeTextEditOn(SCTAB nTab) const;

    /// Write a block with the parts, objects, and tracked changes changed after nFrom, which is all
    /// a client holding the block at nFrom or later lacks. Add the text styles those parts name to
    /// rTextStyles.
    static void writeBlockEntry(tools::JsonWriter& rWriter, const SheetState& rState,
                                const BlockKey& rKey, const BlockState& rBlock, Version nFrom,
                                std::set<sal_Int32>& rTextStyles);

    ScDocShell& mrDocShell;
    drawinglayer::VectorResourceCache maResources;
    /// The font attributes of the cell text of every sheet, which the text names by id.
    drawinglayer::TextStyleTable maTextStyles;
    /// Listens to written charts, which change with their data without a drawing layer hint.
    rtl::Reference<ChartModifyListener> mxChartListener;
    /// Hears of cells with new results on each served sheet, which come without a paint. The key
    /// is the GUID of the sheet.
    std::unordered_map<tools::Guid, std::unique_ptr<SheetListener>> maSheetListeners;
    /// The GUIDs of the sheets with cells changed since the views were last told.
    std::unordered_set<tools::Guid> maChangedSheets;
    /// The state of each sheet a client asked for, by the GUID of the sheet.
    svx::vector::PartTable<tools::Guid, SheetState> maSheets;
    /// Counts the uses of the blocks of every sheet, so the ones used longest ago are known.
    sal_uInt64 mnUseCount = 0;
    /// The most bytes of block JSON kept, constHeldContentBytes unless set otherwise.
    size_t mnHeldContentBudget = constHeldContentBytes;
    /// An answer or a push is being written from a sheet state.
    bool mbWriting = false;
    /// The sheet list changed during the write in progress, which is followed once the write is
    /// done.
    bool mbSheetListChangePending = false;
};
}

/* vim:set shiftwidth=4 softtabstop=4 expandtab cinoptions=b1,g0,N-s cinkeys+=0=break: */
