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

#include <MatrixFormulas.hxx>

#include <cellvalue.hxx>
#include <document.hxx>
#include <formulacell.hxx>
#include <markdata.hxx>
#include <refdata.hxx>
#include <scmatrix.hxx>
#include <table.hxx>
#include <token.hxx>
#include <tokenarray.hxx>

#include <comphelper/configuration.hxx>
#include <formula/token.hxx>
#include <sal/log.hxx>
#include <svl/hint.hxx>

#include <algorithm>

namespace sc
{
MatrixFormulas::MatrixFormulas(ScDocument& rDoc)
    : mrDoc(rDoc)
{
}

std::vector<ScAddress>
MatrixFormulas::collectExpandedDynamicArraysInRange(const ScMarkData& rMark,
                                                    const ScRange& rRange) const
{
    std::vector<ScAddress> aResult;
    if (maExpandedDynamicArrays.empty())
        return aResult;
    for (const ScAddress& rPosition : maExpandedDynamicArrays)
    {
        if (!rMark.GetTableSelect(rPosition.Tab()))
            continue;
        if (rPosition.Col() < rRange.aStart.Col() || rPosition.Col() > rRange.aEnd.Col())
            continue;
        if (rPosition.Row() < rRange.aStart.Row() || rPosition.Row() > rRange.aEnd.Row())
            continue;
        aResult.push_back(rPosition);
    }
    return aResult;
}

bool MatrixFormulas::getDynamicArrayOutputRange(const ScAddress& rOrigin, ScRange& rRange,
                                                bool& rBlocked) const
{
    const ScFormulaCell* pCell = mrDoc.GetFormulaCell(rOrigin);
    if (!pCell || pCell->GetMatrixFlag() != ScMatrixMode::Formula)
        return false;

    SCCOL nColumns = 0;
    SCROW nRows = 0;
    rBlocked = maSpilledFormulaCells.contains(rOrigin);
    if (rBlocked)
    {
        // The blocked master keeps its full result matrix, so its dimensions give the wanted
        // range.
        ScConstMatrixRef pMatrix = pCell->GetRawResultMatrix();
        if (!pMatrix)
            return false;
        SCSIZE nMatrixColumns = 0;
        SCSIZE nMatrixRows = 0;
        pMatrix->GetDimensions(nMatrixColumns, nMatrixRows);
        nColumns = static_cast<SCCOL>(
            std::min<SCSIZE>(nMatrixColumns, mrDoc.MaxCol() - rOrigin.Col() + 1));
        nRows
            = static_cast<SCROW>(std::min<SCSIZE>(nMatrixRows, mrDoc.MaxRow() - rOrigin.Row() + 1));
    }
    else
    {
        if (!maExpandedDynamicArrays.contains(rOrigin))
            return false;
        pCell->GetMatColsRows(nColumns, nRows);
    }

    if (nColumns < 1 || nRows < 1 || (nColumns == 1 && nRows == 1))
        return false;

    rRange = ScRange(rOrigin.Col(), rOrigin.Row(), rOrigin.Tab(), rOrigin.Col() + nColumns - 1,
                     rOrigin.Row() + nRows - 1, rOrigin.Tab());
    return true;
}

bool MatrixFormulas::findDynamicArrayRangeAt(const ScAddress& rCell, ScRange& rRange,
                                             bool& rBlocked) const
{
    for (const auto* pOrigins : { &maExpandedDynamicArrays, &maSpilledFormulaCells })
    {
        for (const ScAddress& rOrigin : *pOrigins)
        {
            if (rOrigin.Tab() != rCell.Tab())
                continue;
            if (rOrigin.Col() > rCell.Col() || rOrigin.Row() > rCell.Row())
                continue;
            if (!getDynamicArrayOutputRange(rOrigin, rRange, rBlocked))
                continue;
            // A blocked master owns only its origin cell, the rest belongs to the cells that
            // block it.
            if (rBlocked ? rOrigin == rCell : rRange.Contains(rCell))
                return true;
        }
    }
    return false;
}

bool MatrixFormulas::isMatrixSpillBlocked(const ScRange& rRange, SCCOL nDeclCols,
                                          SCROW nDeclRows) const
{
    const ScAddress& rOrigin = rRange.aStart;
    for (SCCOL nCol = rRange.aStart.Col(); nCol <= rRange.aEnd.Col(); ++nCol)
    {
        for (SCROW nRow = rRange.aStart.Row(); nRow <= rRange.aEnd.Row(); ++nRow)
        {
            if (nCol < rOrigin.Col() + nDeclCols && nRow < rOrigin.Row() + nDeclRows)
                continue; // inside the already-declared sub-range
            ScRefCellValue aCell(mrDoc, ScAddress(nCol, nRow, rOrigin.Tab()));
            // A reference cell already belongs to a matrix - it's never a
            // foreign blocker. This also lets the spill check recover when
            // Undo restores reference cells inside a now collapsed master,
            // which should re-expand on the next reconciliation.
            if (aCell.getType() == CELLTYPE_FORMULA
                && aCell.getFormula()->GetMatrixFlag() == ScMatrixMode::Reference)
                continue;
            if (!aCell.isEmpty())
                return true;
        }
    }
    return false;
}

bool MatrixFormulas::hasMatrixBlocker(const ScRange& rRange) const
{
    const ScAddress& rOrigin = rRange.aStart;
    for (SCCOL nColumn = rRange.aStart.Col(); nColumn <= rRange.aEnd.Col(); ++nColumn)
    {
        for (SCROW nRow = rRange.aStart.Row(); nRow <= rRange.aEnd.Row(); ++nRow)
        {
            if (nColumn == rOrigin.Col() && nRow == rOrigin.Row())
                continue;
            ScRefCellValue aCell(mrDoc, ScAddress(nColumn, nRow, rOrigin.Tab()));
            if (aCell.getType() == CELLTYPE_FORMULA
                && aCell.getFormula()->GetMatrixFlag() == ScMatrixMode::Reference)
            {
                // Skip only this matrix's own reference cells. A reference
                // cell belonging to a different matrix is a real blocker.
                ScAddress aRefOrigin;
                if (aCell.getFormula()->GetMatrixOrigin(mrDoc, aRefOrigin) && aRefOrigin == rOrigin)
                    continue;
                return true;
            }
            if (!aCell.isEmpty())
                return true;
        }
    }
    return false;
}

void MatrixFormulas::insertMatrixFormula(SCCOL nCol1, SCROW nRow1, SCCOL nCol2, SCROW nRow2,
                                         const ScMarkData& rMark, const OUString& rFormula,
                                         const ScTokenArray* pArr,
                                         const formula::FormulaGrammar::Grammar eGram,
                                         bool bDynamicArrayMaster)
{
    PutInOrder(nCol1, nCol2);
    PutInOrder(nRow1, nRow2);
    nCol2 = std::min<SCCOL>(nCol2, mrDoc.MaxCol());
    nRow2 = std::min<SCROW>(nRow2, mrDoc.MaxRow());
    if (!rMark.GetSelectCount())
    {
        SAL_WARN("sc", "MatrixFormulas::insertMatrixFormula: No table marked");
        return;
    }
    if (comphelper::IsFuzzing())
    {
        // just too slow
        if (nCol2 - nCol1 > 64)
            return;
        if (nRow2 - nRow1 > 64)
            return;
    }
    assert(mrDoc.ValidColRow(nCol1, nRow1) && mrDoc.ValidColRow(nCol2, nRow2));

    SCTAB nTab1 = *rMark.begin();

    ScFormulaCell* pCell;
    ScAddress aPos(nCol1, nRow1, nTab1);
    if (pArr)
        pCell = new ScFormulaCell(mrDoc, aPos, *pArr, eGram, ScMatrixMode::Formula);
    else
        pCell = new ScFormulaCell(mrDoc, aPos, rFormula, eGram, ScMatrixMode::Formula);
    pCell->SetMatColsRows(nCol2 - nCol1 + 1, nRow2 - nRow1 + 1);
    if (bDynamicArrayMaster)
        pCell->SetDynamicArrayMaster(true);
    SCTAB nMax = mrDoc.GetTableCount();
    for (const auto& rTab : rMark)
    {
        if (rTab >= nMax)
            break;

        ScTable* pTable = mrDoc.FetchTable(rTab);
        if (!pTable)
            continue;

        if (rTab == nTab1)
        {
            pCell = pTable->SetFormulaCell(nCol1, nRow1, pCell);
            if (!pCell) //NULL if nCol1/nRow1 is invalid, which it can't be here
                break;
        }
        else
            pTable->SetFormulaCell(nCol1, nRow1,
                                   new ScFormulaCell(*pCell, mrDoc, ScAddress(nCol1, nRow1, rTab),
                                                     ScCloneFlags::StartListening));
    }

    // Check for spill on dynamic-array masters: if any non-origin cell in
    // the declared range is non-empty, collapse the master to 1x1 with a
    // re-evaluable #SPILL! error and don't create reference cells over the
    // blocker. A later cell change operation can re-resolve through the
    // runtime spill check and expand the matrix to the result dimensions.
    // Static array masters (flag off) keep the user-chosen range as is
    // and overwrite whatever sat there.
    if (bDynamicArrayMaster && (nCol2 > nCol1 || nRow2 > nRow1))
    {
        bool bSpillBlocked = false;
        for (const SCTAB& nTab : rMark)
        {
            if (nTab >= nMax)
                break;
            if (!mrDoc.FetchTable(nTab))
                continue;
            if (isMatrixSpillBlocked(ScRange(nCol1, nRow1, nTab, nCol2, nRow2, nTab)))
            {
                bSpillBlocked = true;
                break;
            }
        }
        if (bSpillBlocked)
        {
            pCell->MarkAsSpilled();
            return;
        }
    }

    ScSingleRefData aRefData;
    aRefData.InitFlags();
    aRefData.SetRelCol(0);
    aRefData.SetRelRow(0);
    aRefData.SetRelTab(0); // 2D matrix, always same sheet

    ScTokenArray aArr(mrDoc); // consists only of one single reference token.
    formula::FormulaToken* t = aArr.AddMatrixSingleReference(aRefData);

    for (const SCTAB& nTab : rMark)
    {
        if (nTab >= nMax)
            break;

        ScTable* pTab = mrDoc.FetchTable(nTab);
        if (!pTab)
            continue;

        for (SCCOL nCol : mrDoc.GetWritableColumnsRange(nTab, nCol1, nCol2))
        {
            aRefData.SetRelCol(nCol1 - nCol);
            for (SCROW nRow = nRow1; nRow <= nRow2; ++nRow)
            {
                if (nCol == nCol1 && nRow == nRow1)
                    // Skip the base position.
                    continue;

                // Reference in each cell must point to the origin cell relative to the current cell.
                aRefData.SetRelRow(nRow1 - nRow);
                static_cast<ScSingleRefToken*>(t)->GetSingleRef() = aRefData;
                // Token array must be cloned so that each formula cell receives its own copy.
                ScTokenArray aTokArr(aArr.CloneValue());
                aPos = ScAddress(nCol, nRow, nTab);
                pCell = new ScFormulaCell(mrDoc, aPos, aTokArr, eGram, ScMatrixMode::Reference);
                pTab->SetFormulaCell(nCol, nRow, pCell);
            }
        }
    }

    // Track every multi cell matrix master, so spill resolution can find it
    // again if a blocker is later placed inside its declared range.
    for (const SCTAB& nTab : rMark)
    {
        if (nTab >= nMax)
            break;
        if (!mrDoc.FetchTable(nTab))
            continue;
        markExpandedDynamicArray(ScAddress(nCol1, nRow1, nTab));
    }
}

// Resize a dynamic-array matrix formula at rOrigin to nNewCols x nNewRows,
// adding or removing reference cells to match.
// Must not run while an iterator over the cell store is live (see ResizeGuard).
void MatrixFormulas::resizeMatrixFormula(const ScAddress& rOrigin, SCCOL nNewCols, SCROW nNewRows)
{
    ScFormulaCell* pOrigin = mrDoc.GetFormulaCell(rOrigin);
    if (!pOrigin || pOrigin->GetMatrixFlag() != ScMatrixMode::Formula)
        return;
    if (nNewCols <= 0 || nNewRows <= 0)
        return;

    SCCOL nOldCols = 0;
    SCROW nOldRows = 0;
    pOrigin->GetMatColsRows(nOldCols, nOldRows);
    if (nNewCols == nOldCols && nNewRows == nOldRows)
        return; // nothing to do

    // A caller may be iterating the cell store (reached here from a row-height
    // or interpret walk via InterpretTail). Inserting or removing cells now
    // would invalidate that iterator - queue the resize and run it once the
    // guard is popped.
    if (isMatrixResizeGuarded())
    {
        markPendingMatrixResize(rOrigin);
        return;
    }

    SCTAB nTab = rOrigin.Tab();
    SCCOL nOriginColumn = rOrigin.Col();
    SCROW nOriginRow = rOrigin.Row();

    ScTable* pTab = mrDoc.FetchTable(nTab);
    if (!pTab)
        return;

    // Update the matrix dimensions on the origin cell.
    pOrigin->SetMatColsRows(nNewCols, nNewRows);

    // Clear reference cells that now fall outside the new matrix area.
    if (nNewCols < nOldCols || nNewRows < nOldRows)
    {
        SCCOL nOldEndColumn = nOriginColumn + nOldCols - 1;
        SCROW nOldEndRow = nOriginRow + nOldRows - 1;
        for (SCCOL nColumn = nOriginColumn; nColumn <= nOldEndColumn; ++nColumn)
        {
            for (SCROW nRow = nOriginRow; nRow <= nOldEndRow; ++nRow)
            {
                if (nColumn < nOriginColumn + nNewCols && nRow < nOriginRow + nNewRows)
                    continue; // still inside the new matrix area
                mrDoc.DeleteAreaTab(nColumn, nRow, nColumn, nRow, nTab, InsertDeleteFlags::ALL);
            }
        }
    }

    // Create reference cells for newly covered positions.
    if (nNewCols > nOldCols || nNewRows > nOldRows)
    {
        SCCOL nNewEndColumn = nOriginColumn + nNewCols - 1;
        SCROW nNewEndRow = nOriginRow + nNewRows - 1;

        ScSingleRefData aRefData;
        aRefData.InitFlags();
        aRefData.SetRelCol(0);
        aRefData.SetRelRow(0);
        aRefData.SetRelTab(0);

        ScTokenArray aArr(mrDoc);
        auto* pToken = static_cast<ScSingleRefToken*>(aArr.AddMatrixSingleReference(aRefData));

        for (SCCOL nColumn = nOriginColumn; nColumn <= nNewEndColumn; ++nColumn)
        {
            aRefData.SetRelCol(nOriginColumn - nColumn);
            for (SCROW nRow = nOriginRow; nRow <= nNewEndRow; ++nRow)
            {
                // Skip the origin cell and positions already covered by the old matrix.
                if (nColumn < nOriginColumn + nOldCols && nRow < nOriginRow + nOldRows)
                    continue;
                aRefData.SetRelRow(nOriginRow - nRow);
                pToken->GetSingleRef() = aRefData;
                ScTokenArray aTokArr(aArr.CloneValue());
                ScAddress aPos(nColumn, nRow, nTab);
                ScFormulaCell* pNewCell
                    = new ScFormulaCell(mrDoc, aPos, aTokArr, formula::FormulaGrammar::GRAM_DEFAULT,
                                        ScMatrixMode::Reference);
                pTab->SetFormulaCell(nColumn, nRow, pNewCell);
            }
        }
    }

    // Broadcast the affected area so listeners pick up the change and the
    // grid repaints the previously occupied / newly occupied cells.
    SCCOL nMaxColumn = std::max(nOldCols, nNewCols);
    SCROW nMaxRow = std::max(nOldRows, nNewRows);
    ScRange aAffected(nOriginColumn, nOriginRow, nTab, nOriginColumn + nMaxColumn - 1,
                      nOriginRow + nMaxRow - 1, nTab);
    mrDoc.BroadcastCells(aAffected, SfxHintId::ScDataChanged);

    // Track expanded-vs-collapsed state so the spill state fix-up can find
    // this matrix again if a blocker is later placed inside its range via
    // a path that doesn't itself notify the master.
    if (nNewCols > 1 || nNewRows > 1)
        markExpandedDynamicArray(rOrigin);
    else
        unmarkExpandedDynamicArray(rOrigin);

    maResizedRanges.Join(aAffected);
    mbStateChanged = true;
}

ScRangeList MatrixFormulas::popResizedRanges()
{
    ScRangeList aRanges;
    aRanges.swap(maResizedRanges);
    return aRanges;
}

// Drain the queue of dynamic-array formulas marked for a deferred resize
// (expand, contract, or collapse-on-#SPILL!).
void MatrixFormulas::processPendingMatrixResizes()
{
    if (maPendingMatrixResizes.empty())
        return;

    // A caller is iterating the cell store. Deleting or inserting cells now
    // would invalidate that iterator - defer until the guard is popped.
    if (isMatrixResizeGuarded())
        return;

    // Take a snapshot - resizeMatrixFormula may broadcast and reenter.
    std::unordered_set<ScAddress> aPending;
    aPending.swap(maPendingMatrixResizes);

    for (const ScAddress& rPos : aPending)
    {
        ScFormulaCell* pFormulaCell = mrDoc.GetFormulaCell(rPos);
        if (!pFormulaCell || pFormulaCell->GetMatrixFlag() != ScMatrixMode::Formula)
            continue;

        if (pFormulaCell->GetErrCode() == FormulaError::Spill)
        {
            // Collapse to 1x1: remove materialised reference cells, leaving
            // only the origin to show #SPILL!.
            resizeMatrixFormula(rPos, SCCOL(1), SCROW(1));
            continue;
        }

        SCCOL nDeclCols = 0;
        SCROW nDeclRows = 0;
        pFormulaCell->GetMatColsRows(nDeclCols, nDeclRows);

        const ScMatrix* pMatrix = pFormulaCell->GetMatrix();
        if (!pMatrix)
            continue;

        SCSIZE nResCols = 0;
        SCSIZE nResRows = 0;
        pMatrix->GetDimensions(nResCols, nResRows);

        if (SCSIZE(nDeclCols) == nResCols && SCSIZE(nDeclRows) == nResRows)
            continue; // already matches

        resizeMatrixFormula(rPos, static_cast<SCCOL>(nResCols), static_cast<SCROW>(nResRows));
    }
}

} // namespace sc

/* vim:set shiftwidth=4 softtabstop=4 expandtab: */
