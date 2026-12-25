/* -*- Mode: C++; tab-width: 4; indent-tabs-mode: nil; c-basic-offset: 4 -*- */
/*
 * This file is part of the Collabora Office project.
 *
 * This Source Code Form is subject to the terms of the Mozilla Public
 * License, v. 2.0. If a copy of the MPL was not distributed with this
 * file, You can obtain one at http://mozilla.org/MPL/2.0/.
 */

#include <formulabuffer.hxx>
#include <externallinkbuffer.hxx>
#include <formulacell.hxx>
#include <document.hxx>
#include <documentimport.hxx>

#include <autonamecache.hxx>
#include <tokenarray.hxx>
#include <formula/token.hxx>
#include <sharedformulagroups.hxx>
#include <externalrefmgr.hxx>
#include <tokenstringcontext.hxx>
#include <o3tl/safeint.hxx>
#include <oox/token/tokens.hxx>
#include <oox/helper/progressbar.hxx>
#include <svl/sharedstringpool.hxx>
#include <svl/numformat.hxx>
#include <sal/log.hxx>
#include <algorithm>
#include <cmath>
#include <initializer_list>
#include <memory>
#include <utility>
#include <comphelper/string.hxx>

using namespace ::cpo::uno;
using namespace ::com::sun::star::sheet;
using namespace ::cpo::uno;

namespace oox::xls {

void stripRedundantParentheses(ScTokenArray& rArray,
                               std::initializer_list<OpCode> aTriggerOpCodes)
{
    sal_uInt16 nPosition = 0;
    while (nPosition + 4 < rArray.GetLen())
    {
        const OpCode eTrigger = rArray.TokenAt(nPosition)->GetOpCode();
        const bool bIsTrigger = std::find(aTriggerOpCodes.begin(),
                                          aTriggerOpCodes.end(),
                                          eTrigger)
                                != aTriggerOpCodes.end();
        if (!bIsTrigger
            || rArray.TokenAt(nPosition + 1)->GetOpCode() != ocOpen
            || rArray.TokenAt(nPosition + 2)->GetOpCode() != ocOpen)
        {
            ++nPosition;
            continue;
        }
        // Strip only when the inner pair fully spans the wrapper's
        // argument.
        sal_uInt16 nDepth = 2;
        for (sal_uInt16 nScan = nPosition + 3; nScan < rArray.GetLen(); ++nScan)
        {
            OpCode eOp = rArray.TokenAt(nScan)->GetOpCode();
            if (nDepth == 1)
            {
                if (eOp == ocClose)
                {
                    rArray.RemoveToken(nScan - 1, 1);
                    rArray.RemoveToken(nPosition + 2, 1);
                }
                break;
            }
            if (eOp == ocOpen)
                ++nDepth;
            else if (eOp == ocClose)
                --nDepth;
        }
        ++nPosition;
    }
}

// Rewrite each four-token span
//   ocAnchorArray ocOpen <push> ocClose
// to
//   <push> ocSpill
// so the parse array matches the native postfix form. Inverse of what the export does.
void liftAnchorArrayToPostfix(ScTokenArray& rArray)
{
    sal_uInt16 nPosition = 0;
    while (nPosition + 1 < rArray.GetLen())
    {
        if (rArray.TokenAt(nPosition)->GetOpCode() == ocAnchorArray
            && rArray.TokenAt(nPosition + 1)->GetOpCode() == ocOpen)
        {
            // Find the parenthesis that closes the one right after the
            // spill opcode, tracking nesting so a parenthesised operand
            // such as ((A1)) is taken whole.
            sal_uInt16 nClose = nPosition + 2;
            sal_uInt16 nDepth = 1;
            while (nClose < rArray.GetLen())
            {
                const OpCode eInner = rArray.TokenAt(nClose)->GetOpCode();
                if (eInner == ocOpen)
                    ++nDepth;
                else if (eInner == ocClose && --nDepth == 0)
                    break;
                ++nClose;
            }
            if (nClose < rArray.GetLen())
            {
                // Put the postfix operator behind the operand and drop the
                // wrapper parentheses, keeping any inner ones.
                rArray.ReplaceToken(nClose, new formula::FormulaByteToken(ocSpill),
                                    formula::FormulaTokenArray::CODE_ONLY);
                rArray.RemoveToken(nPosition + 1, 1);
                rArray.RemoveToken(nPosition, 1);
                continue;
            }
        }
        ++nPosition;
    }
}

namespace {

/**
 * Cache the token array for the last cell position in each column. We use
 * one cache per sheet.
 */
class CachedTokenArray
{
public:
    CachedTokenArray(const CachedTokenArray&) = delete;
    const CachedTokenArray& operator=(const CachedTokenArray&) = delete;

    struct Item
    {
        SCROW mnRow;
        ScFormulaCell* mpCell;

        Item(const Item&) = delete;
        const Item& operator=(const Item&) = delete;

        Item() : mnRow(-1), mpCell(nullptr) {}
    };

    explicit CachedTokenArray( const ScDocument& rDoc ) :
        maCxt(rDoc, formula::FormulaGrammar::GRAM_OOXML) {}

    Item* get( const ScAddress& rPos, std::u16string_view rFormula )
    {
        // Check if a token array is cached for this column.
        ColCacheType::iterator it = maCache.find(rPos.Col());
        if (it == maCache.end())
            return nullptr;

        Item& rCached = *it->second;
        const ScTokenArray& rCode = *rCached.mpCell->GetCode();
        OUString aPredicted = rCode.CreateString(maCxt, rPos);
        if (rFormula == aPredicted)
            return &rCached;

        return nullptr;
    }

    /** The cached item of the column when its cell is the one directly above rPos. */
    Item* getAbove( const ScAddress& rPos )
    {
        ColCacheType::iterator it = maCache.find(rPos.Col());
        if (it == maCache.end() || it->second->mnRow + 1 != rPos.Row())
            return nullptr;
        return it->second.get();
    }

    void store( const ScAddress& rPos, ScFormulaCell* pCell )
    {
        ColCacheType::iterator it = maCache.find(rPos.Col());
        if (it == maCache.end())
        {
            // Create an entry for this column.
            std::pair<ColCacheType::iterator,bool> r =
                maCache.emplace(rPos.Col(), std::make_unique<Item>());
            if (!r.second)
                // Insertion failed.
                return;

            it = r.first;
        }

        Item& rItem = *it->second;
        rItem.mnRow = rPos.Row();
        rItem.mpCell = pCell;
    }

private:
    typedef std::unordered_map<SCCOL, std::unique_ptr<Item>> ColCacheType;
    ColCacheType maCache;
    sc::TokenStringContext maCxt;
};

void applySharedFormulas(
    ScDocumentImport& rDoc,
    const Sequence<ExternalLinkInfo>& rExternalLinks,
    std::vector<FormulaBuffer::SharedFormulaEntry>& rSharedFormulas,
    std::vector<FormulaBuffer::SharedFormulaDesc>& rCells,
    WorkbookHelper& rWorkbookHelper)
{
    sc::SharedFormulaGroups aGroups;
    {
        // Process shared formulas first.
        for (const FormulaBuffer::SharedFormulaEntry& rEntry : rSharedFormulas)
        {
            const ScAddress& aPos = rEntry.maAddress;
            sal_Int32 nId = rEntry.mnSharedId;
            const OUString& rTokenStr = rEntry.maTokenStr;

            ScCompiler aComp(rDoc.getDoc(), aPos, formula::FormulaGrammar::GRAM_OOXML, true, false);
            aComp.SetExternalLinks(rExternalLinks);
            std::unique_ptr<ScTokenArray> pArray = aComp.CompileString(rTokenStr);
            if (pArray)
            {
                stripRedundantParentheses(*pArray, {ocSingleValue});
                liftAnchorArrayToPostfix(*pArray);
                aComp.CompileTokenArray(); // Generate RPN tokens.
                aGroups.set(nId, std::move(pArray), aPos);
            }
        }
    }

    {
        svl::SharedStringPool& rStrPool = rDoc.getDoc().GetSharedStringPool();
        const bool bGeneratorKnownGood = rWorkbookHelper.isGeneratorKnownGood();
        bool bHasCalculatedFormulaCells = rWorkbookHelper.hasCalculatedFormulaCells();
        // Process formulas that use shared formulas.
        for (const FormulaBuffer::SharedFormulaDesc& rDesc : rCells)
        {
            const ScAddress& aPos = rDesc.maAddress;
            const sc::SharedFormulaGroupEntry* pEntry = aGroups.getEntry(rDesc.mnSharedId);
            if (!pEntry)
                continue;

            const ScTokenArray* pArray = pEntry->getTokenArray();
            assert(pArray);
            const ScAddress& rOrigin = pEntry->getOrigin();
            assert(rOrigin.IsValid());

            ScFormulaCell* pCell;
            // In case of shared-formula along a row, do not let
            // these cells share the same token objects.
            // If we do, any reference-updates on these cells
            // (while editing) will mess things up. Pass the cloned array as a
            // pointer and not as reference to avoid any further allocation.
            // Neither along a column with an external reference: such cells are never grouped.
            if (rOrigin.Col() != aPos.Col() || pArray->HasExternalRef() || pArray->HasExternalRefRPN())
                pCell = new ScFormulaCell(rDoc.getDoc(), aPos, pArray->Clone());
            else
                pCell = new ScFormulaCell(rDoc.getDoc(), aPos, *pArray);

            if (rDesc.mbDynamicArrayMaster)
                pCell->SetDynamicArrayMaster(true);

            // OOXML expresses the @ of a plain =@ref# cell by leaving it out, so put it back.
            // The cm attribute is the cell's own, so one member of the group can be a master.
            ScTokenArray* pCellCode = pCell->GetCode();
            if (!rDesc.mbDynamicArrayMaster && pCellCode->GetLen() == 2
                && pCellCode->TokenAt(0)->GetType() == formula::svSingleRef
                && pCellCode->TokenAt(1)->GetOpCode() == ocSpill)
            {
                ScFormulaCell::ResolveImplicitIntersection(*pCellCode, rDoc.getDoc(), aPos);
            }

            rDoc.setFormulaCell(aPos, pCell);
            const bool bNeedNumberFormat = ((rDoc.getDoc().GetNumberFormat(
                            aPos.Col(), aPos.Row(), aPos.Tab()) % SV_COUNTRY_LANGUAGE_OFFSET) == 0);
            if (bNeedNumberFormat)
                pCell->SetNeedNumberFormat(true);

            if (rDesc.maCellValue.isEmpty())
            {
                // No cached cell value. Mark it for re-calculation.
                pCell->SetDirty();
                // Recalc even if AutoCalc is disabled. Must be after
                // SetDirty() as it also calls SetDirtyVar().
                pCell->AddRecalcMode( ScRecalcMode::ONLOAD_ONCE);
                continue;
            }

            // Set cached formula results. For now, we only use boolean,
            // numeric and string-formula results. Find out how to utilize
            // cached results of other types.
            switch (rDesc.mnValueType)
            {
                case XML_b:
                    // boolean value.
                    if (bNeedNumberFormat)
                    {
                        rDoc.getDoc().SetNumberFormat( aPos,
                                rDoc.getDoc().GetFormatTable()->GetStandardFormat( SvNumFormatType::LOGICAL));
                    }
                    if (rDesc.maCellValue == "1" || rDesc.maCellValue == "0")
                        pCell->SetResultDouble(rDesc.maCellValue == "1" ? 1.0 : 0.0);
                    else
                    {
                        // Recalc even if AutoCalc is disabled.
                        pCell->AddRecalcMode( ScRecalcMode::ONLOAD_ONCE);
                    }
                break;
                case XML_n:
                    // numeric value.
                    {
                        const double fVal = rDesc.maCellValue.toDouble();
                        if (!std::isfinite(fVal))
                            break;
                        if (!bHasCalculatedFormulaCells && fVal != 0.0)
                        {
                            rWorkbookHelper.setCalculatedFormulaCells();
                            bHasCalculatedFormulaCells = true;
                        }
                        pCell->SetResultDouble(fVal);
                        /* TODO: is it on purpose that we never reset dirty here
                         * and thus recalculate anyway if cell was dirty? Or is it
                         * never dirty and therefore set dirty below otherwise? This
                         * is different from the non-shared case in
                         * applyCellFormulaValues(). */
                    }
                break;
                case XML_str:
                    if (bGeneratorKnownGood)
                    {
                        // See applyCellFormulaValues
                        svl::SharedString aSS = rStrPool.intern(rDesc.maCellValue);
                        pCell->SetResultToken(new formula::FormulaStringToken(std::move(aSS)));
                        // If we don't reset dirty, then e.g. disabling macros makes all cells
                        // that use macro functions to show #VALUE!
                        pCell->ResetDirty();
                        pCell->SetChanged(false);
                        break;
                    }
                    [[fallthrough]];
                default:
                    // Mark it for re-calculation.
                    pCell->SetDirty();
                    // Recalc even if AutoCalc is disabled. Must be after
                    // SetDirty() as it also calls SetDirtyVar().
                    pCell->AddRecalcMode( ScRecalcMode::ONLOAD_ONCE);
            }
        }
    }
}

/** A new cell at rPos in the formula group of rAbove, the cell directly above it. */
ScFormulaCell* joinGroupAbove( ScDocumentImport& rDoc, const ScAddress& rPos, ScFormulaCell& rAbove )
{
    ScFormulaCellGroupRef xGroup = rAbove.GetCellGroup();
    if (!xGroup)
        // The cell above is not grouped yet. Start a new group.
        xGroup = rAbove.CreateCellGroup(1, false);
    ++xGroup->mnLength;
    return new ScFormulaCell(rDoc.getDoc(), rPos, xGroup);
}

void applyCellFormulas(
    ScDocumentImport& rDoc, CachedTokenArray& rCache,
    const Sequence<ExternalLinkInfo>& rExternalLinks,
    const std::vector<FormulaBuffer::TokenAddressItem>& rCells )
{
    for (const FormulaBuffer::TokenAddressItem& rItem : rCells)
    {
        const ScAddress& aPos = rItem.maAddress;
        CachedTokenArray::Item* p = rCache.get(aPos, rItem.maTokenStr);
        if (p)
        {
            // Use the cached version to avoid re-compilation.

            ScFormulaCell* pCell = nullptr;
            if (p->mnRow + 1 == aPos.Row())
            {
                // Put them in the same formula group.
                assert(p->mpCell->aPos.Row() == p->mnRow);
                pCell = joinGroupAbove(rDoc, aPos, *p->mpCell);
            }
            else
                pCell = new ScFormulaCell(rDoc.getDoc(), aPos, p->mpCell->GetCode()->Clone());

            if (rItem.mbDynamicArrayMaster)
                pCell->SetDynamicArrayMaster(true);

            rDoc.setFormulaCell(aPos, pCell);
            if (rDoc.getDoc().GetNumberFormat(aPos.Col(), aPos.Row(), aPos.Tab()) % SV_COUNTRY_LANGUAGE_OFFSET == 0)
                pCell->SetNeedNumberFormat(true);

            // Update the cache.
            p->mnRow = aPos.Row();
            p->mpCell = pCell;
            continue;
        }

        ScCompiler aCompiler(rDoc.getDoc(), aPos, formula::FormulaGrammar::GRAM_OOXML, true, false);
        aCompiler.SetExternalLinks(rExternalLinks);
        std::unique_ptr<ScTokenArray> pCode = aCompiler.CompileString(rItem.maTokenStr);
        if (!pCode)
            continue;

        stripRedundantParentheses(*pCode, {ocSingleValue});
        liftAnchorArrayToPostfix(*pCode);
        aCompiler.CompileTokenArray(); // Generate RPN tokens.
        // OOXML leaves the @ of a plain =@ref# cell out of the text, expressing it by
        // keeping the cell a non-array formula, so put it back. Anything wider keeps its
        // _xlfn.SINGLE, so only the bare shape qualifies: one reference and the operator,
        // not even parentheses. A dynamic-array master spills instead, so it gets no @.
        if (!rItem.mbDynamicArrayMaster && pCode->GetLen() == 2
            && pCode->TokenAt(0)->GetType() == formula::svSingleRef
            && pCode->TokenAt(1)->GetOpCode() == ocSpill)
        {
            ScFormulaCell::ResolveImplicitIntersection(*pCode, rDoc.getDoc(), aPos);
        }

        // An equivalent formula can be written differently from the text the cache predicts, for
        // example FALSE where the prediction has FALSE(), so the compiled tokens are compared with
        // the formula directly above, and an equal formula joins its group.
        std::unique_ptr<ScFormulaCell> pCompiled(new ScFormulaCell(rDoc.getDoc(), aPos, std::move(pCode)));
        CachedTokenArray::Item* pAbove = rCache.getAbove(aPos);
        ScFormulaCell* pCell;
        if (pAbove && pCompiled->CompareByTokenArray(*pAbove->mpCell) == ScFormulaCell::EqualRelativeRef)
            pCell = joinGroupAbove(rDoc, aPos, *pAbove->mpCell);
        else
            pCell = pCompiled.release();
        if (rItem.mbDynamicArrayMaster)
            pCell->SetDynamicArrayMaster(true);
        rDoc.setFormulaCell(aPos, pCell);
        if (rDoc.getDoc().GetNumberFormat(aPos.Col(), aPos.Row(), aPos.Tab()) % SV_COUNTRY_LANGUAGE_OFFSET == 0)
            pCell->SetNeedNumberFormat(true);
        rCache.store(aPos, pCell);
    }
}

void applyArrayFormulas(
    ScDocumentImport& rDoc,
    const Sequence<ExternalLinkInfo>& rExternalLinks,
    const std::vector<FormulaBuffer::TokenRangeAddressItem>& rArrays )
{
    for (const FormulaBuffer::TokenRangeAddressItem& rAddressItem : rArrays)
    {
        const ScAddress& aPos = rAddressItem.maTokenAndAddress.maAddress;

        ScCompiler aComp(rDoc.getDoc(), aPos, formula::FormulaGrammar::GRAM_OOXML);
        aComp.SetExternalLinks(rExternalLinks);
        std::unique_ptr<ScTokenArray> pArray(aComp.CompileString(rAddressItem.maTokenAndAddress.maTokenStr));
        if (pArray)
        {
            stripRedundantParentheses(*pArray, {ocSingleValue});
            liftAnchorArrayToPostfix(*pArray);

            // A single-cell t="array" that starts with @ imports as
            // a plain ScFormulaCell, not a CSE array. The @ collapses
            // the operand to a scalar, so the cell reads back as
            // =@(expr) instead of {=@(expr)}.
            const sal_uInt16 nParseLength = pArray->GetLen();
            const formula::FormulaToken* pFirst = nParseLength ? pArray->GetArray()[0] : nullptr;
            const bool bSingleCellRange
                = rAddressItem.maRange.aStart == rAddressItem.maRange.aEnd;
            if (bSingleCellRange && pFirst
                && pFirst->GetOpCode() == ocSingleValue)
            {
                aComp.CompileTokenArray();
                ScFormulaCell* pCell = new ScFormulaCell(rDoc.getDoc(), aPos,
                                                        std::move(pArray));
                rDoc.setFormulaCell(aPos, pCell);
                continue;
            }

            rDoc.setMatrixCells(rAddressItem.maRange, *pArray,
                                formula::FormulaGrammar::GRAM_OOXML,
                                rAddressItem.mbCachedSpill);
            if (rAddressItem.mbDynamicArrayMaster)
            {
                ScFormulaCell* pMaster = rDoc.getDoc().GetFormulaCell(aPos);
                if (pMaster)
                    pMaster->SetDynamicArrayMaster(true);
            }
        }
    }
}

void applyCellFormulaValues(
    ScDocumentImport& rDoc, const std::vector<FormulaBuffer::FormulaValue>& rVector, WorkbookHelper& rWorkbookHelper )
{
    svl::SharedStringPool& rStrPool = rDoc.getDoc().GetSharedStringPool();
    const bool bGeneratorKnownGood = rWorkbookHelper.isGeneratorKnownGood();
    bool bHasCalculatedFormulaCells = rWorkbookHelper.hasCalculatedFormulaCells();

    for (const FormulaBuffer::FormulaValue& rValue : rVector)
    {
        const ScAddress& aCellPos = rValue.maAddress;
        ScFormulaCell* pCell = rDoc.getDoc().GetFormulaCell(aCellPos);
        const OUString& rValueStr = rValue.maValueStr;
        bool bIsCellHasLineBreaks = false;

        if (!pCell)
            continue;

        switch (rValue.mnCellType)
        {
            case XML_n:
            {
                const double fVal = rValueStr.toDouble();
                if (!std::isfinite(fVal))
                    break;
                if (!bHasCalculatedFormulaCells && fVal != 0.0)
                {
                    rWorkbookHelper.setCalculatedFormulaCells();
                    bHasCalculatedFormulaCells = true;
                }
                pCell->SetResultDouble(fVal);
                pCell->ResetDirty();
                pCell->SetChanged(false);
            }
            break;
            case XML_str:
                // check if source string has line breaks.
                if (comphelper::string::indexOfAny(rValueStr, u"\n\r", 0) != -1)
                    bIsCellHasLineBreaks = true;

                // Excel uses t="str" for string results (per definition
                // ECMA-376 18.18.11 ST_CellType (Cell Type) "Cell containing a
                // formula string.", but that 't' Cell Data Type attribute, "an
                // enumeration representing the cell's data type", is meant for
                // the content of the <v> element). We follow that. Other
                // applications might not and instead use t="str" for the cell
                // content if formula. Setting an otherwise numeric result as
                // string result fouls things up, set result strings only for
                // documents claiming to be generated by a known good
                // generator. See tdf#98481
                if (bGeneratorKnownGood)
                {
                    if (bIsCellHasLineBreaks)
                    {
                        // Recalc even if AutoCalc is disabled.
                        pCell->AddRecalcMode(ScRecalcMode::ONLOAD_ONCE);
                    }

                    svl::SharedString aSS = rStrPool.intern(rValueStr);
                    pCell->SetResultToken(new formula::FormulaStringToken(std::move(aSS)));
                    pCell->ResetDirty();
                    pCell->SetChanged(false);
                }
            break;
            default:
                ;
        }
    }
}

void processSheetFormulaCells(
    ScDocumentImport& rDoc, FormulaBuffer::SheetItem& rItem,
    const Sequence<ExternalLinkInfo>& rExternalLinks, WorkbookHelper& rWorkbookHelper )
{
    if (rItem.mpSharedFormulaEntries && rItem.mpSharedFormulaIDs)
        applySharedFormulas(rDoc, rExternalLinks, *rItem.mpSharedFormulaEntries,
                            *rItem.mpSharedFormulaIDs, rWorkbookHelper);

    if (rItem.mpCellFormulas)
    {
        CachedTokenArray aCache(rDoc.getDoc());
        applyCellFormulas(rDoc, aCache, rExternalLinks, *rItem.mpCellFormulas);
    }

    if (rItem.mpArrayFormulas)
        applyArrayFormulas(rDoc, rExternalLinks, *rItem.mpArrayFormulas);

    if (rItem.mpCellFormulaValues)
        applyCellFormulaValues(rDoc, *rItem.mpCellFormulaValues, rWorkbookHelper);
}

void processDataTables(ScDocumentImport& rDoc, const std::vector<ScRange>& rDataTables)
{
    for (const auto& rRange : rDataTables)
    {
        for (SCCOL nCol = rRange.aStart.Col(); nCol <= rRange.aEnd.Col(); ++nCol)
        {
            for (SCROW nRow = rRange.aStart.Row(); nRow <= rRange.aEnd.Row(); ++nRow)
            {
                ScAddress aAddr(nCol, nRow, rRange.aStart.Tab());
                if (ScFormulaCell* pCell = rDoc.getDoc().GetFormulaCell(aAddr))
                    pCell->SetDirty();
            }
        }
    }
}

}

FormulaBuffer::SharedFormulaEntry::SharedFormulaEntry(
    const ScAddress& rAddr,
    OUString aTokenStr, sal_Int32 nSharedId ) :
    maAddress(rAddr), maTokenStr(std::move(aTokenStr)), mnSharedId(nSharedId) {}

FormulaBuffer::SharedFormulaDesc::SharedFormulaDesc(
        const ScAddress& rAddr, sal_Int32 nSharedId,
        OUString aCellValue, sal_Int32 nValueType, bool bDynamicArrayMaster)
    : maAddress(rAddr)
    , maCellValue(std::move(aCellValue))
    , mnSharedId(nSharedId)
    , mnValueType(nValueType)
    , mbDynamicArrayMaster(bDynamicArrayMaster)
{}

FormulaBuffer::SheetItem::SheetItem() :
    mpCellFormulas(nullptr),
    mpArrayFormulas(nullptr),
    mpCellFormulaValues(nullptr),
    mpSharedFormulaEntries(nullptr),
    mpSharedFormulaIDs(nullptr) {}

FormulaBuffer::FormulaBuffer( const WorkbookHelper& rHelper ) : WorkbookHelper( rHelper )
{
}

void FormulaBuffer::SetSheetCount( SCTAB nSheets )
{
    maCellFormulas.resize( nSheets );
    maCellArrayFormulas.resize( nSheets );
    maSharedFormulas.resize( nSheets );
    maSharedFormulaIds.resize( nSheets );
    maCellFormulaValues.resize( nSheets );
}

void FormulaBuffer::finalizeImport()
{
    ISegmentProgressBarRef xFormulaBar = getProgressBar().createSegment( getProgressBar().getFreeLength() );

    ScDocumentImport& rDoc = getDocImport();
    rDoc.getDoc().SetAutoNameCache(std::make_unique<ScAutoNameCache>(rDoc.getDoc()));
    ScExternalRefManager::ApiGuard aExtRefGuard(rDoc.getDoc());

    SCTAB nTabCount = rDoc.getDoc().GetTableCount();

    // Fetch all the formulas to process first.
    std::vector<SheetItem> aSheetItems;
    aSheetItems.reserve(nTabCount);
    for (SCTAB nTab = 0; nTab < nTabCount; ++nTab)
        aSheetItems.push_back(getSheetItem(nTab));

    for (SheetItem& rItem : aSheetItems)
        processSheetFormulaCells(rDoc, rItem, getExternalLinks().getLinkInfos(),
                *this);

    processDataTables(rDoc, maDataTables);

    // With formula results being set and not recalculated we need to
    // force-trigger adding all linked external files to the LinkManager,
    // and registering the cells that refer to them.
    rDoc.getDoc().GetExternalRefManager()->addFilesToLinkManager();
    rDoc.getDoc().GetExternalRefManager()->insertAllRefCells();

    rDoc.getDoc().SetAutoNameCache(nullptr);

    xFormulaBar->setPosition( 1.0 );
}

FormulaBuffer::SheetItem FormulaBuffer::getSheetItem( SCTAB nTab )
{
    std::scoped_lock aGuard(maMtxData);

    SheetItem aItem;

    if( o3tl::make_unsigned(nTab) >= maCellFormulas.size() )
    {
        SAL_WARN( "sc", "Tab " << nTab << " out of bounds " << maCellFormulas.size() );
        return aItem;
    }

    if( !maCellFormulas[ nTab ].empty() )
        aItem.mpCellFormulas = &maCellFormulas[ nTab ];
    if( !maCellArrayFormulas[ nTab ].empty() )
        aItem.mpArrayFormulas = &maCellArrayFormulas[ nTab ];
    if( !maCellFormulaValues[ nTab ].empty() )
        aItem.mpCellFormulaValues = &maCellFormulaValues[ nTab ];
    if( !maSharedFormulas[ nTab ].empty() )
        aItem.mpSharedFormulaEntries = &maSharedFormulas[ nTab ];
    if( !maSharedFormulaIds[ nTab ].empty() )
        aItem.mpSharedFormulaIDs = &maSharedFormulaIds[ nTab ];

    return aItem;
}

void FormulaBuffer::createSharedFormulaMapEntry(
    const ScAddress& rAddress,
    sal_Int32 nSharedId, const OUString& rTokens )
{
    assert( rAddress.Tab() >= 0 && o3tl::make_unsigned(rAddress.Tab()) < maSharedFormulas.size() );
    std::vector<SharedFormulaEntry>& rSharedFormulas = maSharedFormulas[ rAddress.Tab() ];
    SharedFormulaEntry aEntry(rAddress, rTokens, nSharedId);
    rSharedFormulas.push_back( aEntry );
}

void FormulaBuffer::setCellFormula(const ScAddress& rAddress, const OUString& rTokenStr,
                                   bool bDynamicArrayMaster)
{
    assert( rAddress.Tab() >= 0 && o3tl::make_unsigned(rAddress.Tab()) < maCellFormulas.size() );
    maCellFormulas[rAddress.Tab()].emplace_back(rTokenStr, rAddress, bDynamicArrayMaster);
}

void FormulaBuffer::setCellFormula(
    const ScAddress& rAddress, sal_Int32 nSharedId, const OUString& rCellValue, sal_Int32 nValueType,
    bool bDynamicArrayMaster)
{
    assert( rAddress.Tab() >= 0 && o3tl::make_unsigned(rAddress.Tab()) < maSharedFormulaIds.size() );
    maSharedFormulaIds[rAddress.Tab()].emplace_back(rAddress, nSharedId, rCellValue, nValueType,
                                                    bDynamicArrayMaster);
}

void FormulaBuffer::setCellArrayFormula(const ScRange& rRangeAddress, const ScAddress& rTokenAddress,
                                        const OUString& rTokenStr, bool bCachedSpill,
                                        bool bDynamicArrayMaster)
{

    TokenAddressItem tokenPair( rTokenStr, rTokenAddress );
    assert( rRangeAddress.aStart.Tab() >= 0 && o3tl::make_unsigned(rRangeAddress.aStart.Tab()) < maCellArrayFormulas.size() );
    maCellArrayFormulas[rRangeAddress.aStart.Tab()].emplace_back(tokenPair, rRangeAddress, bCachedSpill, bDynamicArrayMaster);
}

void FormulaBuffer::setCellFormulaValue(
        const ScAddress& rAddress, const OUString& rValueStr, sal_Int32 nCellType )
{
    assert( rAddress.Tab() >= 0 && o3tl::make_unsigned(rAddress.Tab()) < maCellFormulaValues.size() );
    FormulaValue aVal;
    aVal.maAddress = rAddress;
    aVal.maValueStr = rValueStr;
    aVal.mnCellType = nCellType;
    maCellFormulaValues[rAddress.Tab()].push_back(aVal);
}

}

/* vim:set shiftwidth=4 softtabstop=4 expandtab: */
