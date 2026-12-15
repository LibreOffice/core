/* -*- Mode: C++; tab-width: 4; indent-tabs-mode: nil; c-basic-offset: 4 -*- */
/*
 * This file is part of the Collabora Office project.
 *
 * This Source Code Form is subject to the terms of the Mozilla Public
 * License, v. 2.0. If a copy of the MPL was not distributed with this
 * file, You can obtain one at http://mozilla.org/MPL/2.0/.
 *
 * This file incorporates work covered by the following license notice:
 *
 *   Licensed to the Apache Software Foundation (ASF) under one or more
 *   contributor license agreements. See the NOTICE file distributed
 *   with this work for additional information regarding copyright
 *   ownership. The ASF licenses this file to you under the Apache
 *   License, Version 2.0 (the "License"); you may not use this file
 *   except in compliance with the License. You may obtain a copy of
 *   the License at http://www.apache.org/licenses/LICENSE-2.0 .
 */

#include <sfx2/app.hxx>
#include <vcl/svapp.hxx>
#include <vcl/weld.hxx>
#include <svx/dataaccessdescriptor.hxx>
#include <svx/svdpage.hxx>
#include <svx/svdoole2.hxx>
#include <com/sun/star/sdb/CommandType.hpp>
#include <unotools/charclass.hxx>
#include <comphelper/kit.hxx>
#include <osl/diagnose.h>

#include <dbdocfun.hxx>
#include <dbdata.hxx>
#include <tablestyle.hxx>
#include <undodat.hxx>
#include <undocell.hxx>
#include <viewdata.hxx>
#include <docsh.hxx>
#include <docfunc.hxx>
#include <global.hxx>
#include <globstr.hrc>
#include <scresid.hxx>
#include <globalnames.hxx>
#include <tabvwsh.hxx>
#include <patattr.hxx>
#include <rangenam.hxx>
#include <olinetab.hxx>
#include <dpobject.hxx>
#include <dpsave.hxx>
#include <dociter.hxx>
#include <editable.hxx>
#include <attrib.hxx>
#include <drwlayer.hxx>
#include <dpshttab.hxx>
#include <hints.hxx>
#include <queryentry.hxx>
#include <markdata.hxx>
#include <progress.hxx>
#include <undosort.hxx>
#include <inputopt.hxx>
#include <scmod.hxx>

#include <chartlis.hxx>
#include <ChartTools.hxx>
#include <operation/CreatePivotTableOperation.hxx>
#include <operation/QueryOperation.hxx>
#include <operation/RemovePivotTableOperation.hxx>
#include <operation/ReplacePivotTableOperation.hxx>
#include <operation/SortOperation.hxx>
#include <operation/SubTotalsOperation.hxx>
#include <operation/UpdatePivotTableOperation.hxx>

#include <algorithm>
#include <memory>

using namespace ::com::sun::star;

namespace
{
bool lcl_GetCursorPos(const ScDocShell& rDocShell, ScAddress& rPos)
{
    ScTabViewShell* pViewSh = ScTabViewShell::GetActiveViewShell();
    if (!pViewSh || pViewSh->GetViewData().GetDocShell() != &rDocShell)
        return false;
    rPos = pViewSh->GetViewData().GetCurPos();
    return true;
}

bool lcl_HasFilterHiddenRows(const ScDocument& rDoc, const ScDBData& rDBData)
{
    ScRange aRange;
    rDBData.GetArea(aRange);
    if (!rDoc.HasFilteredRows(aRange.aStart.Row(), aRange.aEnd.Row(), aRange.aStart.Tab()))
        return false;

    ScQueryParam aParam;
    rDBData.GetQueryParam(aParam);
    return aParam.bInplace; // a filter with a copy-to target never hid a row here
}
}

bool ScDBDocFunc::AddDBTable(const OUString& rName, const ScRange& rRange, bool bHeader,
                             bool bRecord, bool bApi, const OUString& rStyleName)
{
    ScDocShellModificator aModificator(rDocShell);

    ScDocument& rDoc = rDocShell.GetDocument();
    ScDBCollection* pDocColl = rDoc.GetDBCollection();
    if (bRecord && !rDoc.IsUndoEnabled())
        bRecord = false;

    if (rStyleName.isEmpty())
    {
        if (!bApi)
            rDocShell.ErrorMessage(STR_TABLE_ERR_ADD);
        return false;
    }

    std::unique_ptr<ScDBCollection> pUndoColl;
    if (bRecord)
        pUndoColl.reset(new ScDBCollection(*pDocColl));

    // If a database range already covers exactly this area, reuse it and
    // promote it into a table rather than layering a second, overlapping
    // range on top.
    ScDBData* pExisting = pDocColl->GetDBAtArea(rRange.aStart.Tab(), rRange.aStart.Col(),
                                                rRange.aStart.Row(), rRange.aEnd.Col(),
                                                rRange.aEnd.Row());

    // The exact range is already a styled table; don't create a duplicate.
    if (pExisting && pExisting->GetTableStyleInfo())
    {
        if (!bApi)
            rDocShell.ErrorMessage(STR_TABLE_ERR_ADD);
        return false;
    }

    bool bReuseNamed
        = pExisting
          && pDocColl->getNamedDBs().findByPointer(pExisting) != pDocColl->getNamedDBs().end();
    bool bReuseAnon
        = pExisting && !bReuseNamed && rDoc.GetAnonymousDBData(rRange.aStart.Tab()) == pExisting;

    ScTableStyleParam aStyleParam;
    aStyleParam.maStyleID = rStyleName;

    bool bOk = true;

    if (bReuseNamed)
    {
        // The reused range takes the name of the new table, inside the same undo step.
        const OUString aOldName = pExisting->GetName();
        if (aOldName != rName && !pDocColl->getNamedDBs().rename(aOldName, rName))
        {
            if (!bApi)
                rDocShell.ErrorMessage(STR_TABLE_ERR_ADD);
            return false;
        }
        pExisting->SetHeader(bHeader);
        pExisting->SetAutoFilter(true);
        pExisting->SetTableStyleInfo(aStyleParam);
        rDoc.ApplyFlagsTab(rRange.aStart.Col(), rRange.aStart.Row(), rRange.aEnd.Col(),
                           rRange.aStart.Row(), rRange.aStart.Tab(), ScMF::Auto);
    }
    else
    {
        std::unique_ptr<ScDBData> pNew;
        if (bReuseAnon)
        {
            // Migrate the anonymous range into the named range
            pNew.reset(new ScDBData(rName, *pExisting));
            pNew->SetHeader(bHeader);
            pNew->SetTableStyleInfo(aStyleParam);
        }
        else
        {
            pNew.reset(new ScDBData(rName, rRange.aStart.Tab(), rRange.aStart.Col(),
                                    rRange.aStart.Row(), rRange.aEnd.Col(), rRange.aEnd.Row(),
                                    true, bHeader, false, u""_ustr, rStyleName));
        }
        pNew->SetAutoFilter(true);
        rDoc.ApplyFlagsTab(rRange.aStart.Col(), rRange.aStart.Row(), rRange.aEnd.Col(),
                           rRange.aStart.Row(), rRange.aStart.Tab(), ScMF::Auto);

        if (bReuseAnon)
            rDoc.SetAnonymousDBData(rRange.aStart.Tab(), nullptr);

        bool bCompile = !rDoc.IsImportingXML();
        if (bCompile)
            rDoc.PreprocessDBDataUpdate();

        bOk = pDocColl->getNamedDBs().insert(std::move(pNew));
        if (bCompile)
            rDoc.CompileHybridFormula();
    }

    if (!bOk && !bApi)
    {
        rDocShell.ErrorMessage(STR_TABLE_ERR_ADD);
        return false;
    }

    rDocShell.PostPaint(rRange, PaintPartFlags::Grid | PaintPartFlags::Left | PaintPartFlags::Top | PaintPartFlags::Size);

    ScAddress aCursorPos;
    const bool bHaveCursor = bRecord && lcl_GetCursorPos(rDocShell, aCursorPos);

    if (bRecord)
    {
        ViewShellId nViewShellId(-1);
        if (ScTabViewShell* pViewSh = ScTabViewShell::GetActiveViewShell())
            nViewShellId = pViewSh->GetViewShellId();
        rDocShell.GetUndoManager()->EnterListAction(u""_ustr, u""_ustr, 0, nViewShellId);
        // First child: restores the cursor on Undo (run last when the list is
        // undone in reverse), so the header fills below can't drag it away.
        if (bHaveCursor)
            rDocShell.GetUndoManager()->AddUndoAction(
                std::make_unique<ScUndoCursorMove>(rDocShell, aCursorPos));
    }

    // A styled table's header row must not be empty nor contain duplicate
    // names; fill blanks and disambiguate duplicates in place (Excel-style).
    // Must run before the redo snapshot below so the generated names recorded
    // here ride along in the ScUndoDBTable redo collection; otherwise Redo
    // restores an empty generated-name set and a later Remove can't strip them.
    if (bHeader)
    {
        if (ScDBData* pInserted
            = bReuseNamed ? pExisting : pDocColl->getNamedDBs().findByName(rName))
            FillEmptyHeaderColumnNames(*pInserted);
    }

    if (bRecord)
    {
        rDocShell.GetUndoManager()->AddUndoAction(
            std::make_unique<ScUndoDBTable>(rDocShell, rName, true/*bInsert*/, std::move(pUndoColl),
                                           std::make_unique<ScDBCollection>(*pDocColl)));
        // Last child: restores the cursor on Redo (run last when the list is
        // redone in order).
        if (bHaveCursor)
            rDocShell.GetUndoManager()->AddUndoAction(
                std::make_unique<ScUndoCursorMove>(rDocShell, aCursorPos));
        rDocShell.GetUndoManager()->LeaveListAction();
    }

    aModificator.SetDocumentModified();
    SfxGetpApp()->Broadcast(SfxHint(SfxHintId::ScDbAreasChanged));
    return true;
}

void ScDBDocFunc::FillEmptyHeaderColumnNames(ScDBData& rData, SCCOL nFirstCol, SCCOL nLastCol)
{
    if (!rData.HasHeader())
        return;

    ScDocument& rDoc = rDocShell.GetDocument();
    const ScRange aHeader = rData.GetHeaderArea();
    if (!aHeader.IsValid())
        return;

    const SCTAB nTab = aHeader.aStart.Tab();
    const SCROW nRow = aHeader.aStart.Row();
    const SCCOL nHdrCol1 = aHeader.aStart.Col();
    const SCCOL nHdrCol2 = aHeader.aEnd.Col();

    const SCCOL nCol1 = (nFirstCol < 0) ? nHdrCol1 : std::max(nFirstCol, nHdrCol1);
    const SCCOL nCol2 = (nLastCol < 0) ? nHdrCol2 : std::min(nLastCol, nHdrCol2);
    if (nCol1 > nCol2)
        return;

    std::vector<OUString> aExisting;
    aExisting.reserve(static_cast<size_t>(nHdrCol2 - nHdrCol1 + 1));
    for (SCCOL nCol = nHdrCol1; nCol <= nHdrCol2; ++nCol)
        aExisting.push_back(rDoc.GetString(nCol, nRow, nTab));

    // Header names compare case-insensitively, matching the engine's own
    // de-duplication (ScDBData::SetTableColumnName via GetTransliteration); a
    // plain == compare would wrongly let "Column1"/"column1" coexist.
    auto bNameTaken = [&aExisting](const OUString& rName) {
        return std::any_of(aExisting.begin(), aExisting.end(), [&rName](const OUString& rSeen)
                           { return ScGlobal::GetTransliteration().isEqual(rName, rSeen); });
    };
    // True if rName already appears in a header cell left of nCol (the first
    // occurrence is the keeper; later duplicates are the ones renamed).
    auto bSeenOnLeft = [&aExisting, nHdrCol1](const OUString& rName, SCCOL nCol) {
        for (SCCOL c = nHdrCol1; c < nCol; ++c)
            if (ScGlobal::GetTransliteration().isEqual(rName, aExisting[c - nHdrCol1]))
                return true;
        return false;
    };

    const OUString aColumn(ScResId(STR_COLUMN));
    ScDocFunc& rFunc = rDocShell.GetDocFunc();
    bool bWrote = false;
    for (SCCOL nCol = nCol1; nCol <= nCol2; ++nCol)
    {
        const SCCOL nOffset = nCol - nHdrCol1;
        OUString aName;
        bool bGenerated = false;

        if (rDoc.GetCellType(ScAddress(nCol, nRow, nTab)) == CELLTYPE_NONE)
        {
            // Empty header cell: reuse a cached name if there is one, else fill
            // with a default "Column#" placeholder. Only a freshly synthesized
            // placeholder is tracked (so it can be stripped again on
            // remove/header-off); a reused cached name is real and stays.
            aName = rData.GetTableColumnName(nCol);
            if (aName.isEmpty() || bNameTaken(aName))
            {
                sal_Int32 nNumber = nOffset + 1;
                do
                {
                    aName = aColumn + OUString::number(nNumber);
                    ++nNumber;
                } while (bNameTaken(aName));
                bGenerated = true;
            }
        }
        else
        {
            // Non-empty header duplicating an earlier one: disambiguate in
            // place, Excel-style ("x" -> "x2"). This is real header content,
            // not a placeholder, so it is not tracked as generated.
            const OUString aText = aExisting[nOffset];
            if (!bSeenOnLeft(aText, nCol))
                continue;  // unique so far, leave it untouched
            sal_Int32 nNumber = 2;
            do
            {
                aName = aText + OUString::number(nNumber);
                ++nNumber;
            } while (bNameTaken(aName));
        }

        rFunc.SetStringCell(ScAddress(nCol, nRow, nTab), aName, false);
        aExisting[nOffset] = aName;
        if (bGenerated)
            rData.AddGeneratedHeaderName(aName);
        bWrote = true;
    }

    if (bWrote)
        rData.RefreshTableColumnNames(&rDoc);
}

void ScDBDocFunc::FillInsertedColumnHeaders(SCTAB nTab, SCCOL nCol1, SCCOL nCol2)
{
    if (nCol1 > nCol2)
        return;

    ScDBCollection* pColl = rDocShell.GetDocument().GetDBCollection();
    if (!pColl)
        return;

    for (const auto& rxData : pColl->getNamedDBs())
    {
        ScDBData* pData = rxData.get();
        if (!pData->GetTableStyleInfo() || !pData->HasHeader())
            continue;
        ScRange aArea;
        pData->GetArea(aArea);
        if (aArea.aStart.Tab() != nTab)
            continue;

        FillEmptyHeaderColumnNames(*pData, nCol1, nCol2);
    }
}

void ScDBDocFunc::RestoreHeaderColumnNames(ScDBData& rData, const std::vector<OUString>& rPrevNames)
{
    if (!rData.GetTableStyleInfo() || !rData.HasHeader())
        return;

    const ScRange aHeader = rData.GetHeaderArea();
    if (!aHeader.IsValid())
        return;

    ScDocument& rDoc = rDocShell.GetDocument();
    ScDocFunc& rFunc = rDocShell.GetDocFunc();
    const SCTAB nTab = aHeader.aStart.Tab();
    const SCROW nRow = aHeader.aStart.Row();
    const SCCOL nStartCol = aHeader.aStart.Col();
    const SCCOL nEndCol = aHeader.aEnd.Col();

    std::vector<OUString> aCur;
    aCur.reserve(static_cast<size_t>(nEndCol - nStartCol + 1));
    for (SCCOL nCol = nStartCol; nCol <= nEndCol; ++nCol)
        aCur.push_back(rDoc.GetString(nCol, nRow, nTab));

    auto getPrev = [&rPrevNames, nStartCol, &rData](SCCOL nCol) -> OUString
    {
        const size_t nOffset = static_cast<size_t>(nCol - nStartCol);
        if (nOffset < rPrevNames.size() && !rPrevNames[nOffset].isEmpty())
            return rPrevNames[nOffset];

        return rData.GetTableColumnName(nCol);
    };

    SfxUndoManager* pUndoMgr = rDocShell.GetUndoManager();
    const bool bUndo = rDoc.IsUndoEnabled() && pUndoMgr;
    const bool bHavePrevAction = bUndo && pUndoMgr->GetUndoActionCount() > 0;
    bool bListOpen = false;

    /* The user's edit that triggered this restore is already a top-level undo
    action. We open a list action lazily on the first corrective write and
    close it with LeaveAndMergeListAction, so the edit and our correction
    collapse into a single undo step */
    auto writeBack = [&](SCCOL nCol, const OUString& rName)
    {
        if (bUndo && !bListOpen)
        {
            ViewShellId nViewShellId(-1);
            if (ScTabViewShell* pViewSh = ScTabViewShell::GetActiveViewShell())
                nViewShellId = pViewSh->GetViewShellId();
            pUndoMgr->EnterListAction(u""_ustr, u""_ustr, 0, nViewShellId);
            bListOpen = true;
        }
        rFunc.SetStringCell(ScAddress(nCol, nRow, nTab), rName, false);
    };

    const auto& rTransliteration = ScGlobal::GetTransliteration();

    for (SCCOL nCol = nStartCol; nCol <= nEndCol; ++nCol)
    {
        const OUString& rHeader = aCur[nCol - nStartCol];

        // If a header cell is cleared by user, put back the pevious value
        if (rDoc.GetCellType(ScAddress(nCol, nRow, nTab)) == CELLTYPE_NONE)
        {
            const OUString aPrev = getPrev(nCol);
            if (!aPrev.isEmpty())
                writeBack(nCol, aPrev);
            continue;
        }

        // A header cell duplicating another header, revert it to its previous name.
        bool bReverted = false;
        for (SCCOL nOther = nStartCol; nOther <= nEndCol && !bReverted; ++nOther)
        {
            if (nOther != nCol && rTransliteration.isEqual(rHeader, aCur[nOther - nStartCol]))
            {
                const OUString aPrev = getPrev(nCol);
                if (!aPrev.isEmpty() && !rTransliteration.isEqual(aPrev, rHeader))
                {
                    writeBack(nCol, aPrev);
                    bReverted = true;
                }
                break;
            }
        }

        // A header cell holds a name, so a number or a formula entered there need to become a text
        const CellType eType = rDoc.GetCellType(ScAddress(nCol, nRow, nTab));
        if (!bReverted && eType != CELLTYPE_STRING && eType != CELLTYPE_EDIT)
            writeBack(nCol, rHeader);
    }

    // Release a generated name whose origin column no longer holds it: once the
    // user moved or overwrote it, a later user-typed copy of that string must
    // not be cleared as a placeholder on table removal / header-off.
    for (SCCOL nCol = nStartCol; nCol <= nEndCol; ++nCol)
    {
        const size_t nOffset = static_cast<size_t>(nCol - nStartCol);
        if (nOffset >= rPrevNames.size())
            break;
        const OUString& aPrev = rPrevNames[nOffset];
        if (aPrev.isEmpty() || !rData.IsGeneratedHeaderName(aPrev))
            continue;
        if (!rTransliteration.isEqual(aPrev, rDoc.GetString(nCol, nRow, nTab)))
            rData.RemoveGeneratedHeaderName(aPrev);
    }

    if (bListOpen)
    {
        if (bHavePrevAction)
            pUndoMgr->LeaveAndMergeListAction();
        else
            pUndoMgr->LeaveListAction();
    }
}

std::vector<ScDBDocFunc::TableRepair> ScDBDocFunc::GetTablesLosingData(
    const ScMarkData& rMark, const ScRange& rRange, DelCellCmd eCmd) const
{
    const ScDocument& rDoc = rDocShell.GetDocument();
    std::vector<TableRepair> aNames;

    if (eCmd != DelCellCmd::Rows && eCmd != DelCellCmd::CellsUp)
        return aNames;

    ScRange aBand(rRange);
    if (eCmd == DelCellCmd::Rows)
    {
        aBand.aStart.SetCol(0);
        aBand.aEnd.SetCol(rDoc.MaxCol());
    }

    for (const SCTAB nTab : rMark)
    {
        aBand.aStart.SetTab(nTab);
        aBand.aEnd.SetTab(nTab);

        for (const ScDBData* pData : rDoc.GetAllNamedDBsInArea(aBand))
        {
            if (!pData->HasHeader())
                continue;

            ScRange aArea;
            pData->GetArea(aArea);

            // A cell shift moves the Table's area only when it spans the whole width of it.
            if (eCmd == DelCellCmd::CellsUp
                && (aBand.aStart.Col() > aArea.aStart.Col()
                    || aBand.aEnd.Col() < aArea.aEnd.Col()))
                continue;

            // Taking the header row promotes the row below it instead, or drops the range
            // when the whole of it goes. Neither is a repair.
            if (aBand.aStart.Row() <= aArea.aStart.Row())
                continue;

            // The Total Row is part of the area, so it is not a row that may be given back.
            const SCROW nFirstData = aArea.aStart.Row() + 1;
            const SCROW nLastData = aArea.aEnd.Row() - (pData->HasTotals() ? 1 : 0);

            const bool bTotalsGone = pData->HasTotals() && aBand.aStart.Row() <= aArea.aEnd.Row()
                                     && aBand.aEnd.Row() >= aArea.aEnd.Row();
            const bool bAllDataGone = nFirstData <= nLastData && aBand.aStart.Row() <= nFirstData
                                      && aBand.aEnd.Row() >= nLastData;
            if (!bTotalsGone && !bAllDataGone)
                continue;

            aNames.push_back({ pData->GetUpperName(), bTotalsGone });
        }
    }

    return aNames;
}

void ScDBDocFunc::RepairTablesAfterDelete(const std::vector<TableRepair>& rRepairs,
                                          DelCellCmd eCmd, bool bRecord, bool bApi)
{
    for (const TableRepair& rRepair : rRepairs)
    {
        // The Total Row first: without it the table needs one row less, which is what
        // deciding whether a data row is owed depends on.
        if (rRepair.mbTotalsGone)
            DropTableTotals(rRepair.maUpperName);
        RestoreTableDataRow(rRepair.maUpperName, eCmd, bRecord, bApi);
    }
}

void ScDBDocFunc::DropTableTotals(const OUString& rUpperName)
{
    ScDBCollection* pDBs = rDocShell.GetDocument().GetDBCollection();
    if (!pDBs)
        return;

    const ScDBData* pData = pDBs->getNamedDBs().findByUpperName(rUpperName);
    if (!pData || !pData->HasTotals())
        return;

    ScDBData aNoTotals(*pData);
    aNoTotals.SetTotals(false);
    ScSubTotalParam aParam;
    aNoTotals.GetSubTotalParam(aParam);
    ScDBData::ClearTotalRowParam(aParam);
    aNoTotals.SetSubTotalParam(aParam);
    ModifyDBData(aNoTotals);
}

void ScDBDocFunc::RestoreTableDataRow(const OUString& rUpperName, DelCellCmd eCmd,
                                      bool bRecord, bool bApi)
{
    ScDocument& rDoc = rDocShell.GetDocument();
    ScDBCollection* pDBs = rDoc.GetDBCollection();
    if (!pDBs)
        return;

    // Re-resolve by name: the deletion may have dropped the Table, and an earlier repair on the
    // same sheet may have shifted it.
    ScDBData* pData = pDBs->getNamedDBs().findByUpperName(rUpperName);
    if (!pData)
        return;

    ScRange aArea;
    pData->GetArea(aArea);
    if (aArea.aEnd.Row() - aArea.aStart.Row() >= pData->GetMinRowSpan())
        return;

    const SCROW nNewRow = aArea.aStart.Row() + 1;
    const ScRange aInsert(aArea.aStart.Col(), nNewRow, aArea.aStart.Tab(), aArea.aEnd.Col(),
                          nNewRow, aArea.aStart.Tab());
    rDocShell.GetDocFunc().InsertCells(
        aInsert, nullptr, eCmd == DelCellCmd::Rows ? INS_INSROWS_BEFORE : INS_CELLSDOWN, bRecord,
        bApi);

    // The insert widens the area on its own only when it lands inside it, which is the case for a
    // Table with a Total Row but not for one that is down to its header row.
    pData = pDBs->getNamedDBs().findByUpperName(rUpperName);
    if (!pData)
        return;

    pData->GetArea(aArea);
    const SCROW nMissing = pData->GetMinRowSpan() - (aArea.aEnd.Row() - aArea.aStart.Row());
    if (nMissing <= 0)
        return;

    ScDBData aNewData(*pData);
    aArea.aEnd.IncRow(nMissing);
    aNewData.SetArea(aArea);
    ModifyDBData(aNewData);
}

bool ScDBDocFunc::DeleteDBTable(const ScDBData* pDBObj, bool bRecord, bool bApi)
{
    bool bDone = false;
    ScDocument& rDoc = rDocShell.GetDocument();
    ScDBCollection* pDocColl = rDoc.GetDBCollection();
    if (bRecord && !rDoc.IsUndoEnabled())
        bRecord = false;

    ScDBCollection::NamedDBs& rDBs = pDocColl->getNamedDBs();
    auto const iter = rDBs.findByPointer(pDBObj);
    if (iter != rDBs.end())
    {
        ScDocShellModificator aModificator(rDocShell);

        OUString aTableName = iter->get()->GetName();
        ScRange aRange;
        iter->get()->GetArea(aRange);

        // Collect the header cells we auto-generated that still hold the
        // generated value, so removing the table also removes the placeholder
        // "Column#" names we added.
        const ScDBData* pDel = iter->get();
        const ScRange aHeaderArea = pDel->GetHeaderArea();
        std::vector<SCCOL> aClearCols;
        if (aHeaderArea.IsValid())
        {
            for (SCCOL nCol = aHeaderArea.aStart.Col(); nCol <= aHeaderArea.aEnd.Col(); ++nCol)
            {
                if (pDel->IsGeneratedHeaderName(
                        rDoc.GetString(nCol, aHeaderArea.aStart.Row(), aHeaderArea.aStart.Tab())))
                    aClearCols.push_back(nCol);
            }
        }

        const bool bShowRows = lcl_HasFilterHiddenRows(rDoc, *pDel);
        const bool bGroup = bRecord && (!aClearCols.empty() || bShowRows);
        ScAddress aCursorPos;
        const bool bHaveCursor = bGroup && lcl_GetCursorPos(rDocShell, aCursorPos);
        if (bGroup)
        {
            ViewShellId nViewShellId(-1);
            if (ScTabViewShell* pViewSh = ScTabViewShell::GetActiveViewShell())
                nViewShellId = pViewSh->GetViewShellId();
            rDocShell.GetUndoManager()->EnterListAction(u""_ustr, u""_ustr, 0, nViewShellId);
            // First child: restores the cursor on Undo (see AddDBTable), so the
            // header-cell clears below can't drag it to a cleared cell.
            if (bHaveCursor)
                rDocShell.GetUndoManager()->AddUndoAction(
                    std::make_unique<ScUndoCursorMove>(rDocShell, aCursorPos));
        }

        // Clear each generated header cell with its own simple-range mark: a
        // multi-mark DeleteContents records an undo that degrades across a
        // redo->undo cycle ("bMarked, but no mark"), failing to restore them.
        const SCROW nHdrRow = aHeaderArea.aStart.Row();
        const SCTAB nHdrTab = aHeaderArea.aStart.Tab();
        for (SCCOL nCol : aClearCols)
        {
            ScMarkData aMark(rDoc.GetSheetLimits());
            aMark.SelectTable(nHdrTab, true);
            aMark.SetMarkArea(ScRange(nCol, nHdrRow, nHdrTab));
            rDocShell.GetDocFunc().DeleteContents(aMark, InsertDeleteFlags::CONTENTS, bRecord, bApi);
        }

        // The filter goes away with the Table, so its hidden rows have to come back.
        if (bShowRows)
            ShowFilteredRows(*pDel, bRecord, bApi);

        std::unique_ptr<ScDBCollection> pUndoColl;
        if (bRecord)
            pUndoColl.reset(new ScDBCollection(*pDocColl));

        rDoc.PreprocessDBDataUpdate();
        rDBs.erase(iter);
        rDoc.CompileHybridFormula();

        if (aRange.IsValid())
        {
            rDoc.RemoveFlagsTab(aRange.aStart.Col(), aRange.aStart.Row(), aRange.aEnd.Col(),
                                aRange.aStart.Row(), aRange.aStart.Tab(), ScMF::Auto);
            rDocShell.PostPaint(aRange, PaintPartFlags::Grid | PaintPartFlags::Left
                                            | PaintPartFlags::Top | PaintPartFlags::Size);
        }

        if (bRecord)
        {
            rDocShell.GetUndoManager()->AddUndoAction(
                std::make_unique<ScUndoDBTable>(rDocShell, aTableName, false/*bInsert*/, std::move(pUndoColl),
                                                std::make_unique<ScDBCollection>(*pDocColl)));
        }

        if (bGroup)
        {
            // Last child: restores the cursor on Redo.
            if (bHaveCursor)
                rDocShell.GetUndoManager()->AddUndoAction(
                    std::make_unique<ScUndoCursorMove>(rDocShell, aCursorPos));
            rDocShell.GetUndoManager()->LeaveListAction();
        }

        aModificator.SetDocumentModified();
        SfxGetpApp()->Broadcast(SfxHint(SfxHintId::ScDbAreasChanged));
        bDone = true;
    }
    else if (!bApi)
    {
        rDocShell.ErrorMessage(STR_TABLE_ERR_DEL);
    }

    return bDone;
}

bool ScDBDocFunc::ConvertTableToRange(const ScDBData* pDBObj, bool bApi)
{
    ScDocument& rDoc = rDocShell.GetDocument();
    ScDBCollection* pDocColl = rDoc.GetDBCollection();
    ScDBCollection::NamedDBs& rDBs = pDocColl->getNamedDBs();
    auto const iter = rDBs.findByPointer(pDBObj);
    if (iter == rDBs.end())
    {
        if (!bApi)
            rDocShell.ErrorMessage(STR_TABLE_ERR_DEL);
        return false;
    }

    ScRange aRange;
    pDBObj->GetArea(aRange);
    const SCTAB nTab = aRange.aStart.Tab();
    const bool bRecord = rDoc.IsUndoEnabled();
    const sal_uInt16 nIndex = pDBObj->GetIndex();

    ScDocShellModificator aModificator(rDocShell);

    // Formulas that reference this table through a structured reference (Table[Col]); they must
    // be flattened to plain ranges before the range is dropped, else they would become #REF!.
    std::vector<ScAddress> aRefCells;
    rDoc.CollectTableRefFormulas(nIndex, aRefCells);

    // Named expressions can hold structured references too; a cheap const pre-check decides whether
    // we take the (copy-all) range-name path, so nothing is copied when no name is affected.
    const bool bNamesAffected = rDoc.HasTableRefInNames(nIndex);

    // The Undo/Redo docs must span the table's tab plus every tab holding a referencing formula.
    SCTAB nTab1 = nTab;
    SCTAB nTab2 = nTab;
    for (const ScAddress& a : aRefCells)
    {
        nTab1 = std::min(nTab1, a.Tab());
        nTab2 = std::max(nTab2, a.Tab());
    }

    // When named expressions are also rewritten, group both changes into one "Convert Table to
    // Range" undo. The range-name child (ScUndoAllRangeNames, added first by ModifyAllRangeNames
    // below) is undone last, after the table's own child has re-added the database range, so the
    // restored structured names resolve against it again. Mirrors the grouping in ResizeTable().
    SfxUndoManager* pUndoMgr = rDocShell.GetUndoManager();
    const bool bShowRows = lcl_HasFilterHiddenRows(rDoc, *pDBObj);
    const bool bGroup = bRecord && (bNamesAffected || bShowRows);
    if (bGroup)
    {
        ViewShellId nViewShellId(-1);
        if (ScTabViewShell* pViewSh = ScTabViewShell::GetActiveViewShell())
            nViewShellId = pViewSh->GetViewShellId();
        pUndoMgr->EnterListAction(ScResId(STR_UNDO_CONVERT_CALCTABLE_TO_RANGE),
                                  ScResId(STR_UNDO_CONVERT_CALCTABLE_TO_RANGE), 0, nViewShellId);
    }

    // The filter goes away with the Table, so its hidden rows have to come back.
    if (bShowRows)
        ShowFilteredRows(*pDBObj, bRecord, bApi);

    // Flatten the named expressions first, while GetAreaRefRPN() still resolves against the live
    // range. ModifyAllRangeNames applies the flattened set and records the ScUndoAllRangeNames
    // child (capturing the still-structured old names itself).
    if (bNamesAffected)
    {
        std::map<OUString, ScRangeName> aFlatNames;
        if (rDoc.ConvertTableRefsToRangeInNames(nIndex, aFlatNames))
            rDocShell.GetDocFunc().ModifyAllRangeNames(aFlatNames);
    }

    // Snapshot the range's attributes and the still-structured referencing formulas before baking
    // (Undo restores this pristine state), then flatten the cells while the range still resolves.
    ScDocumentUniquePtr pUndoDoc;
    std::unique_ptr<ScDBCollection> pUndoColl;
    if (bRecord)
    {
        pUndoDoc.reset(new ScDocument(SCDOCMODE_UNDO));
        pUndoDoc->InitUndo(rDoc, nTab1, nTab2, false, false);
        rDoc.CopyToDocument(aRange, InsertDeleteFlags::ATTRIB, false, *pUndoDoc);
        for (const ScAddress& a : aRefCells)
            rDoc.CopyToDocument(ScRange(a), InsertDeleteFlags::CONTENTS, false, *pUndoDoc);
        pUndoColl.reset(new ScDBCollection(*pDocColl));
    }
    rDoc.ConvertTableRefsToRange(nIndex, aRefCells);

    // Bake the table style into direct cell attributes so the look survives the range removal.
    if (const ScTableStyleParam* pStyleInfo = pDBObj->GetTableStyleInfo())
    {
        if (const ScTableStyle* pStyle
            = rDoc.GetTableStyles()->GetTableStyle(pStyleInfo->maStyleID))
            pStyle->BakeInto(rDoc, *pDBObj);
    }

    // Erase the database range and clear the header's autofilter dropdown flags; the data,
    // header text and baked formatting stay.
    rDoc.PreprocessDBDataUpdate();
    rDBs.erase(iter);
    rDoc.CompileHybridFormula();
    rDoc.RemoveFlagsTab(aRange.aStart.Col(), aRange.aStart.Row(), aRange.aEnd.Col(),
                        aRange.aStart.Row(), nTab, ScMF::Auto);

    if (bRecord)
    {
        // Snapshot the baked, range-less attributes and the flattened formulas for Redo.
        ScDocumentUniquePtr pRedoDoc(new ScDocument(SCDOCMODE_UNDO));
        pRedoDoc->InitUndo(rDoc, nTab1, nTab2, false, false);
        rDoc.CopyToDocument(aRange, InsertDeleteFlags::ATTRIB, false, *pRedoDoc);
        for (const ScAddress& a : aRefCells)
            rDoc.CopyToDocument(ScRange(a), InsertDeleteFlags::CONTENTS, false, *pRedoDoc);

        pUndoMgr->AddUndoAction(std::make_unique<ScUndoConvertTableToRange>(
            rDocShell, aRange, std::move(pUndoDoc), std::move(pRedoDoc), std::move(pUndoColl),
            std::make_unique<ScDBCollection>(*pDocColl), aRefCells));
    }

    if (bGroup)
        pUndoMgr->LeaveListAction();

    rDocShell.PostPaint(aRange, PaintPartFlags::Grid | PaintPartFlags::Left | PaintPartFlags::Top
                                    | PaintPartFlags::Size);
    for (const ScAddress& a : aRefCells)
        rDocShell.PostPaint(ScRange(a), PaintPartFlags::Grid);
    aModificator.SetDocumentModified();
    SfxGetpApp()->Broadcast(SfxHint(SfxHintId::ScDbAreasChanged));
    return true;
}

bool ScDBDocFunc::AddDBRange( const OUString& rName, const ScRange& rRange )
{

    ScDocShellModificator aModificator( rDocShell );

    ScDocument& rDoc = rDocShell.GetDocument();
    ScDBCollection* pDocColl = rDoc.GetDBCollection();
    bool bUndo (rDoc.IsUndoEnabled());

    std::unique_ptr<ScDBCollection> pUndoColl;
    if (bUndo)
        pUndoColl.reset( new ScDBCollection( *pDocColl ) );

    std::unique_ptr<ScDBData> pNew(new ScDBData( rName, rRange.aStart.Tab(),
                                    rRange.aStart.Col(), rRange.aStart.Row(),
                                    rRange.aEnd.Col(), rRange.aEnd.Row() ));

    // #i55926# While loading XML, formula cells only have a single string token,
    // so CompileDBFormula would never find any name (index) tokens, and would
    // unnecessarily loop through all cells.
    bool bCompile = !rDoc.IsImportingXML();
    bool bOk;
    if ( bCompile )
        rDoc.PreprocessDBDataUpdate();
    if ( rName == STR_DB_LOCAL_NONAME )
    {
        rDoc.SetAnonymousDBData(rRange.aStart.Tab(), std::move(pNew));
        bOk = true;
    }
    else
    {
        bOk = pDocColl->getNamedDBs().insert(std::move(pNew));
    }
    if ( bCompile )
        rDoc.CompileHybridFormula();

    if (!bOk)
    {
        return false;
    }

    if (bUndo)
    {
        rDocShell.GetUndoManager()->AddUndoAction(
                        std::make_unique<ScUndoDBData>( rDocShell, rName, std::move(pUndoColl),
                            rName, std::make_unique<ScDBCollection>( *pDocColl ) ) );
    }

    aModificator.SetDocumentModified();
    SfxGetpApp()->Broadcast( SfxHint( SfxHintId::ScDbAreasChanged ) );
    return true;
}

void ScDBDocFunc::ShowFilteredRows(const ScDBData& rDBData, bool bRecord, bool bApi)
{
    ScRange aRange;
    rDBData.GetArea(aRange);
    ScQueryParam aParam;
    rDBData.GetQueryParam(aParam);

    // Same as switching the AutoFilter off: empty the query and run it, which shows the rows
    // and records the ScUndoQuery that hides them again on undo.
    for (SCCOL nCol = aParam.nCol1; nCol <= aParam.nCol2; nCol++)
        aParam.RemoveAllEntriesByField(nCol);

    aParam.bDuplicate = true;
    Query(aRange.aStart.Tab(), aParam, nullptr, bRecord, bApi);
}

bool ScDBDocFunc::DeleteDBRange(const OUString& rName)
{
    bool bDone = false;
    ScDocument& rDoc = rDocShell.GetDocument();
    ScDBCollection* pDocColl = rDoc.GetDBCollection();
    bool bUndo = rDoc.IsUndoEnabled();

    ScDBCollection::NamedDBs& rDBs = pDocColl->getNamedDBs();
    auto const iter = rDBs.findByUpperName2(ScGlobal::getCharClass().uppercase(rName));
    if (iter != rDBs.end())
    {
        ScDocShellModificator aModificator( rDocShell );

        std::unique_ptr<ScDBCollection> pUndoColl;
        if (bUndo)
            pUndoColl.reset( new ScDBCollection( *pDocColl ) );

        ScRange aRange;
        iter->get()->GetArea(aRange);

        rDoc.PreprocessDBDataUpdate();
        rDBs.erase(iter);
        rDoc.CompileHybridFormula();

        if (bUndo)
        {
            rDocShell.GetUndoManager()->AddUndoAction(
                            std::make_unique<ScUndoDBData>( rDocShell, rName, std::move(pUndoColl),
                                rName, std::make_unique<ScDBCollection>( *pDocColl ) ) );
        }

        aModificator.SetDocumentModified();
        SfxGetpApp()->Broadcast( SfxHint( SfxHintId::ScDbAreasChanged ) );
        bDone = true;
    }

    return bDone;
}

bool ScDBDocFunc::HasNamedRange(const OUString& rName, const ScDocument& rDoc)
{
    const OUString aUpperName = ScGlobal::getCharClass().uppercase(rName);
    if (rDoc.GetRangeName().findByUpperName(aUpperName))
        return true;
    for (SCTAB nTab = 0; nTab < rDoc.GetTableCount(); ++nTab)
    {
        const ScRangeName* pSheetNames = rDoc.GetRangeName(nTab);
        if (pSheetNames && pSheetNames->findByUpperName(aUpperName))
            return true;
    }
    return false;
}

TranslateId ScDBDocFunc::GetTableNameError(const OUString& rName, const ScDocument& rDoc)
{
    switch (ScRangeData::IsNameValid(rName, rDoc))
    {
        case ScRangeData::IsNameValidType::NAME_INVALID_CELL_REF:
            return STR_ERR_NAME_INVALID_CELL_REF;
        case ScRangeData::IsNameValidType::NAME_INVALID_BAD_STRING:
            return STR_ERR_NAME_INVALID;
        case ScRangeData::IsNameValidType::NAME_VALID:
            break;
    }
    if (HasNamedRange(rName, rDoc))
        return STR_NEWTABNAMENOTUNIQUE;
    return {};
}

bool ScDBDocFunc::RenameDBRange( const OUString& rOld, const OUString& rNew )
{
    ScDocument& rDoc = rDocShell.GetDocument();
    ScDBCollection::NamedDBs& rDBs = rDoc.GetDBCollection()->getNamedDBs();

    ScDocShellModificator aModificator( rDocShell );

    // Rename in place (keeping the same ScDBData object at its index) so index-based
    // references - structured refs =Table[col] and plain DB-area refs - follow the new name
    // automatically, exactly like a sheet rename. A destroy-and-recreate would drop the
    // binding those references resolve through and corrupt =Table[col] formulas.
    if (!rDBs.rename(rOld, rNew))
        return false;

    if (rDoc.IsUndoEnabled())
        rDocShell.GetUndoManager()->AddUndoAction(
            std::make_unique<ScUndoRenameDBData>( rDocShell, rOld, rNew ) );

    aModificator.SetDocumentModified();
    SfxGetpApp()->Broadcast( SfxHint( SfxHintId::ScDbAreasChanged ) );
    return true;
}

void ScDBDocFunc::ModifyDBData( const ScDBData& rNewData )
{
    ScDocument& rDoc = rDocShell.GetDocument();
    ScDBCollection* pDocColl = rDoc.GetDBCollection();
    bool bUndo = rDoc.IsUndoEnabled();

    ScDBData* pData = nullptr;
    if (rNewData.GetName() == STR_DB_LOCAL_NONAME)
    {
        ScRange aRange;
        rNewData.GetArea(aRange);
        SCTAB nTab = aRange.aStart.Tab();
        pData = rDoc.GetAnonymousDBData(nTab);
    }
    else
        pData = pDocColl->getNamedDBs().findByUpperName(rNewData.GetUpperName());

    if (!pData)
        return;

    ScDocShellModificator aModificator( rDocShell );
    ScRange aOldRange, aNewRange;
    pData->GetArea(aOldRange);
    rNewData.GetArea(aNewRange);
    bool bAreaChanged = ( aOldRange != aNewRange );     // then a recompilation is needed
    bool bOldAutoFilter = pData->HasAutoFilter();
    bool bNewAutoFilter = rNewData.HasAutoFilter();
    const bool bOldHasHeader = pData->HasHeader();
    const bool bNewHasHeader = rNewData.HasHeader();

    std::unique_ptr<ScDBCollection> pUndoColl;
    OUString sOldName;
    if (bUndo)
    {
        pUndoColl.reset( new ScDBCollection( *pDocColl ) );
        sOldName = pData->GetName();
    }

    // The index the existing formulas were compiled against; operator= takes rNewData's.
    const sal_uInt16 nDBIndex = pData->GetIndex();

    *pData = rNewData;
    if (bAreaChanged || bOldAutoFilter != bNewAutoFilter) {
        if (bAreaChanged)
            rDoc.CompileDBFormula(nDBIndex);
        if (bOldAutoFilter && !bNewAutoFilter)
        {
            rDoc.RemoveFlagsTab(aOldRange.aStart.Col(), aOldRange.aStart.Row(), aOldRange.aEnd.Col(), aOldRange.aEnd.Row(), aOldRange.aStart.Tab(), ScMF::Auto);
        }
        else if (bOldAutoFilter && bNewAutoFilter)
        {
            rDoc.RemoveFlagsTab(aOldRange.aStart.Col(), aOldRange.aStart.Row(), aOldRange.aEnd.Col(), aOldRange.aEnd.Row(), aOldRange.aStart.Tab(), ScMF::Auto);
            rDoc.ApplyFlagsTab(aNewRange.aStart.Col(), aNewRange.aStart.Row(), aNewRange.aEnd.Col(), aNewRange.aStart.Row(), aNewRange.aStart.Tab(), ScMF::Auto);
        }
        else if (!bOldAutoFilter && bNewAutoFilter)
        {
            rDoc.ApplyFlagsTab(aNewRange.aStart.Col(), aNewRange.aStart.Row(), aNewRange.aEnd.Col(), aNewRange.aStart.Row(), aNewRange.aStart.Tab(), ScMF::Auto);
        }
    }

    rDocShell.PostPaint(ScRange(0, 0, aOldRange.aStart.Tab(), rDoc.MaxCol(), rDoc.MaxRow(), aOldRange.aEnd.Tab()),
        PaintPartFlags::Grid | PaintPartFlags::Left | PaintPartFlags::Top | PaintPartFlags::Size);

    const bool bStyled = pData->GetTableStyleInfo() != nullptr;
    const bool bHeaderDisabled = bStyled && bOldHasHeader && !bNewHasHeader;
    const bool bHeaderEnabled = bStyled && !bOldHasHeader && bNewHasHeader;
    const bool bColumnsChanged = bStyled && bNewHasHeader
                                 && (aNewRange.aStart.Col() != aOldRange.aStart.Col()
                                     || aNewRange.aEnd.Col() != aOldRange.aEnd.Col());

    // Get auto-generated header names
    std::vector<SCCOL> aClearCols;
    if (bHeaderDisabled)
    {
        const SCTAB nTab = aOldRange.aStart.Tab();
        const SCROW nRow = aOldRange.aStart.Row();
        for (SCCOL nCol = aOldRange.aStart.Col(); nCol <= aOldRange.aEnd.Col(); ++nCol)
        {
            if (pData->IsGeneratedHeaderName(rDoc.GetString(nCol, nRow, nTab)))
                aClearCols.push_back(nCol);
        }
    }
    else if (bColumnsChanged)
    {
        // Table shrank in size, remove auto-generated header names
        const SCTAB nTab = aOldRange.aStart.Tab();
        const SCROW nRow = aOldRange.aStart.Row();
        for (SCCOL nCol = aOldRange.aStart.Col(); nCol < aNewRange.aStart.Col(); ++nCol)
        {
            if (pData->IsGeneratedHeaderName(rDoc.GetString(nCol, nRow, nTab)))
                aClearCols.push_back(nCol);
        }
        for (SCCOL nCol = static_cast<SCCOL>(aNewRange.aEnd.Col() + 1);
             nCol <= aOldRange.aEnd.Col(); ++nCol)
        {
            if (pData->IsGeneratedHeaderName(rDoc.GetString(nCol, nRow, nTab)))
                aClearCols.push_back(nCol);
        }

        // Drop the stored Total Row formulas for the columns the resize removed (no shift here).
        pData->AdjustTotalsRowFormulas(0, 0, aNewRange.aStart.Col(), aNewRange.aEnd.Col());
    }

    // Group the cell writes with the range/setting-change undo so one Undo reverts both.
    const bool bGroup = bUndo && (bHeaderEnabled || bColumnsChanged || !aClearCols.empty());
    ScAddress aCursorPos;
    const bool bHaveCursor = bGroup && lcl_GetCursorPos(rDocShell, aCursorPos);

    if (bUndo && bGroup)
    {
        ViewShellId nViewShellId(-1);
        if (ScTabViewShell* pViewSh = ScTabViewShell::GetActiveViewShell())
            nViewShellId = pViewSh->GetViewShellId();
        rDocShell.GetUndoManager()->EnterListAction(ScResId(STR_UNDO_DBDATA),
                                                    ScResId(STR_UNDO_DBDATA), 0, nViewShellId);
        // First child: restores the cursor on Undo (see AddDBTable), so the
        // header fill/clear below can't drag it to a touched cell.
        if (bHaveCursor)
            rDocShell.GetUndoManager()->AddUndoAction(
                std::make_unique<ScUndoCursorMove>(rDocShell, aCursorPos));
    }

    // Fill/clear the generated names before snapshotting *pDocColl for the redo
    // collection below, so the tracking set rides along on Redo (same ordering
    // constraint as AddDBTable). Otherwise a redone expand loses the set and a
    // later shrink can't strip the orphaned "Column#" placeholders.
    if (!aClearCols.empty())
    {
        // Per-cell simple-range deletes: a multi-mark DeleteContents records an
        // undo that degrades across redo->undo ("bMarked, but no mark").
        const SCROW nHdrRow = aOldRange.aStart.Row();
        const SCTAB nHdrTab = aOldRange.aStart.Tab();
        for (SCCOL nCol : aClearCols)
        {
            ScMarkData aMark(rDoc.GetSheetLimits());
            aMark.SelectTable(nHdrTab, true);
            aMark.SetMarkArea(ScRange(nCol, nHdrRow, nHdrTab));
            rDocShell.GetDocFunc().DeleteContents(aMark, InsertDeleteFlags::CONTENTS, bUndo, false);
        }
    }
    else if (bHeaderEnabled)
    {
        FillEmptyHeaderColumnNames(*pData);
    }
    else if (bColumnsChanged)
    {
        if (aNewRange.aStart.Col() < aOldRange.aStart.Col())
            FillEmptyHeaderColumnNames(*pData, aNewRange.aStart.Col(),
                                       static_cast<SCCOL>(aOldRange.aStart.Col() - 1));
        if (aNewRange.aEnd.Col() > aOldRange.aEnd.Col())
            FillEmptyHeaderColumnNames(*pData, static_cast<SCCOL>(aOldRange.aEnd.Col() + 1),
                                       aNewRange.aEnd.Col());
    }

    if (bUndo)
        rDocShell.GetUndoManager()->AddUndoAction(
                        std::make_unique<ScUndoDBData>( rDocShell, sOldName, std::move(pUndoColl),
                            rNewData.GetName(), std::make_unique<ScDBCollection>( *pDocColl ) ) );

    if (bGroup)
    {
        // Last child: restores the cursor on Redo.
        if (bHaveCursor)
            rDocShell.GetUndoManager()->AddUndoAction(
                std::make_unique<ScUndoCursorMove>(rDocShell, aCursorPos));
        rDocShell.GetUndoManager()->LeaveListAction();
    }

    aModificator.SetDocumentModified();
}

bool ScDBDocFunc::ResizeTable(const ScDBData& rOldData, const ScRange& rNewArea, bool bApi)
{
    ScDocument& rDoc = rDocShell.GetDocument();

    ScRange aNewRange = rNewArea;
    aNewRange.PutInOrder();

    ScDBData aNewDBData(rOldData);
    aNewDBData.SetArea(aNewRange.aStart.Tab(), aNewRange.aStart.Col(), aNewRange.aStart.Row(),
                       aNewRange.aEnd.Col(), aNewRange.aEnd.Row());

    ScRange aOldRange;
    rOldData.GetArea(aOldRange);

    // Refuse growing over another structure up front, before any change is applied.
    if (rOldData.WouldResizeOverlap(rDoc, aNewRange))
    {
        if (!bApi)
            rDocShell.ErrorMessageAsync(STR_MSSG_TABLE_OVERLAP);
        return false;
    }

    // The Total Row lives inside the Table's range, so a Table that has one needs a row more
    // than a plain one to keep a data row.
    if (aNewRange.aEnd.Row() - aNewRange.aStart.Row() < rOldData.GetMinRowSpan())
    {
        if (!bApi)
            rDocShell.ErrorMessageAsync(STR_MSSG_TABLE_RESIZE_NO_DATA);
        return false;
    }

    // A row-span change on a Total-Row table relocates the total (DoTableSubTotals still
    // guards straddle/tear); otherwise a plain range change.
    if (aNewDBData.HasTotals()
        && (aOldRange.aEnd.Row() != aNewRange.aEnd.Row()
            || aOldRange.aStart.Row() != aNewRange.aStart.Row()))
    {
        const OUString aName = rOldData.GetName();
        const bool bColumnsChanged = aNewRange.aStart.Col() != aOldRange.aStart.Col()
                                     || aNewRange.aEnd.Col() != aOldRange.aEnd.Col();

        // One "Resize Table" undo for the whole resize. (The Total Row toggle goes
        // straight through DoTableSubTotals and keeps its own "Table Total Row" entry.)
        const bool bGroup = rDoc.IsUndoEnabled();
        if (bGroup)
        {
            ViewShellId nViewShellId(-1);
            if (ScTabViewShell* pViewSh = ScTabViewShell::GetActiveViewShell())
                nViewShellId = pViewSh->GetViewShellId();
            rDocShell.GetUndoManager()->EnterListAction(ScResId(STR_UNDO_RESIZE_CALCTABLE),
                                                        ScResId(STR_UNDO_RESIZE_CALCTABLE), 0, nViewShellId);
        }

        // The column extent, autofilter flags and generated header names are ModifyDBData's
        // job (with ScUndoDBData undo/redo): apply the column change first, keeping the old
        // rows, so we don't reimplement (and drift from) that logic here.
        if (bColumnsChanged)
        {
            ScDBData aColData(rOldData);
            aColData.SetArea(aOldRange.aStart.Tab(), aNewRange.aStart.Col(),
                             aOldRange.aStart.Row(), aNewRange.aEnd.Col(), aOldRange.aEnd.Row());
            ModifyDBData(aColData);
        }

        // Relocate the Total Row to the new row span on the (possibly re-columned) live table.
        bool bOk = true;
        if (ScDBData* pLive = rDoc.GetDBCollection()->getNamedDBs().findByName(aName))
        {
            ScDBData aRowData(*pLive);
            aRowData.SetArea(aNewRange.aStart.Tab(), aNewRange.aStart.Col(),
                             aNewRange.aStart.Row(), aNewRange.aEnd.Col(), aNewRange.aEnd.Row());
            ScSubTotalParam aSubTotalParam;
            pLive->GetSubTotalParam(aSubTotalParam);
            pLive->CreateTotalRowParam(aSubTotalParam);
            aRowData.SetSubTotalParam(aSubTotalParam);
            aSubTotalParam.bRemoveOnly = false;
            aSubTotalParam.bReplace = true;
            bOk = DoTableSubTotals(aRowData.GetTab(), aRowData, aSubTotalParam, true, bApi);
        }

        if (bGroup)
            rDocShell.GetUndoManager()->LeaveListAction();
        return bOk;
    }

    // Same "Resize Table" history entry as the total-row path above; ModifyDBData keeps its
    // own grouping (range change + any generated header cells) as a child of this list action.
    const bool bGroup = rDoc.IsUndoEnabled();
    if (bGroup)
    {
        ViewShellId nViewShellId(-1);
        if (ScTabViewShell* pViewSh = ScTabViewShell::GetActiveViewShell())
            nViewShellId = pViewSh->GetViewShellId();
        rDocShell.GetUndoManager()->EnterListAction(ScResId(STR_UNDO_RESIZE_CALCTABLE),
                                                    ScResId(STR_UNDO_RESIZE_CALCTABLE), 0, nViewShellId);
    }

    ModifyDBData(aNewDBData);

    if (bGroup)
        rDocShell.GetUndoManager()->LeaveListAction();
    return true;
}

void ScDBDocFunc::ModifyAllDBData( const ScDBCollection& rNewColl, const std::vector<ScRange>& rDelAreaList )
{
    ScDocShellModificator aModificator(rDocShell);
    ScDocument& rDoc = rDocShell.GetDocument();
    ScDBCollection* pOldColl = rDoc.GetDBCollection();
    std::unique_ptr<ScDBCollection> pUndoColl;
    bool bRecord = rDoc.IsUndoEnabled();

    for (const auto& rDelArea : rDelAreaList)
    {
        // unregistering target in SBA no longer necessary
        const ScAddress& rStart = rDelArea.aStart;
        const ScAddress& rEnd   = rDelArea.aEnd;
        rDocShell.DBAreaDeleted(
            rStart.Tab(), rStart.Col(), rStart.Row(), rEnd.Col());
    }

    if (bRecord)
        pUndoColl.reset( new ScDBCollection( *pOldColl ) );

    //  register target in SBA no longer necessary

    rDoc.PreprocessDBDataUpdate();
    rDoc.SetDBCollection( std::unique_ptr<ScDBCollection>(new ScDBCollection( rNewColl )) );
    rDoc.CompileHybridFormula();
    pOldColl = nullptr;
    rDocShell.PostPaint(ScRange(0, 0, 0, rDoc.MaxCol(), rDoc.MaxRow(), MAXTAB), PaintPartFlags::Grid);
    aModificator.SetDocumentModified();
    SfxGetpApp()->Broadcast( SfxHint( SfxHintId::ScDbAreasChanged ) );

    if (bRecord)
    {
        rDocShell.GetUndoManager()->AddUndoAction(
            std::make_unique<ScUndoDBData>(rDocShell, u""_ustr, std::move(pUndoColl),
                 u""_ustr, std::make_unique<ScDBCollection>(rNewColl)));
    }
}

bool ScDBDocFunc::RepeatDB( const OUString& rDBName, bool bApi, bool bIsUnnamed, SCTAB aTab )
{
    //! use also for ScDBFunc::RepeatDB !

    bool bDone = false;
    ScDocument& rDoc = rDocShell.GetDocument();
    bool bRecord = true;
    if (!rDoc.IsUndoEnabled())
        bRecord = false;
    ScDBData* pDBData = nullptr;
    if (bIsUnnamed)
    {
        pDBData = rDoc.GetAnonymousDBData( aTab );
    }
    else
    {
        ScDBCollection* pColl = rDoc.GetDBCollection();
        if (pColl)
            pDBData = pColl->getNamedDBs().findByUpperName(ScGlobal::getCharClass().uppercase(rDBName));
    }

    if ( pDBData )
    {
        ScQueryParam aQueryParam;
        pDBData->GetQueryParam( aQueryParam );
        bool bQuery = aQueryParam.GetEntry(0).bDoQuery;

        ScSortParam aSortParam;
        pDBData->GetSortParam( aSortParam );
        bool bSort = aSortParam.maKeyState[0].bDoSort;

        ScSubTotalParam aSubTotalParam;
        pDBData->GetSubTotalParam( aSubTotalParam );
        bool bSubTotal = aSubTotalParam.aGroups[0].bActive && !aSubTotalParam.bRemoveOnly;

        if ( bQuery || bSort || bSubTotal )
        {
            bool bQuerySize = false;
            ScRange aOldQuery;
            ScRange aNewQuery;
            if (bQuery && !aQueryParam.bInplace)
            {
                ScDBData* pDest = rDoc.GetDBAtCursor( aQueryParam.nDestCol, aQueryParam.nDestRow,
                                                        aQueryParam.nDestTab, ScDBDataPortion::TOP_LEFT );
                if (pDest && pDest->IsDoSize())
                {
                    pDest->GetArea( aOldQuery );
                    bQuerySize = true;
                }
            }

            SCTAB nTab;
            SCCOL nStartCol;
            SCROW nStartRow;
            SCCOL nEndCol;
            SCROW nEndRow;
            pDBData->GetArea( nTab, nStartCol, nStartRow, nEndCol, nEndRow );

            //!     Undo needed data only ?

            ScDocumentUniquePtr pUndoDoc;
            std::unique_ptr<ScOutlineTable> pUndoTab;
            std::unique_ptr<ScRangeName> pUndoRange;
            std::unique_ptr<ScDBCollection> pUndoDB;

            if (bRecord)
            {
                SCTAB nTabCount = rDoc.GetTableCount();
                pUndoDoc.reset(new ScDocument( SCDOCMODE_UNDO ));
                ScOutlineTable* pTable = rDoc.GetOutlineTable( nTab );
                if (pTable)
                {
                    pUndoTab.reset(new ScOutlineTable( *pTable ));

                    // column/row state
                    SCCOLROW nOutStartCol, nOutEndCol;
                    SCCOLROW nOutStartRow, nOutEndRow;
                    pTable->GetColArray().GetRange( nOutStartCol, nOutEndCol );
                    pTable->GetRowArray().GetRange( nOutStartRow, nOutEndRow );

                    pUndoDoc->InitUndo( rDoc, nTab, nTab, true, true );
                    rDoc.CopyToDocument(static_cast<SCCOL>(nOutStartCol), 0,
                                        nTab, static_cast<SCCOL>(nOutEndCol), rDoc.MaxRow(), nTab,
                                        InsertDeleteFlags::NONE, false, *pUndoDoc);
                    rDoc.CopyToDocument(0, static_cast<SCROW>(nOutStartRow),
                                        nTab, rDoc.MaxCol(), static_cast<SCROW>(nOutEndRow), nTab,
                                        InsertDeleteFlags::NONE, false, *pUndoDoc);
                }
                else
                    pUndoDoc->InitUndo( rDoc, nTab, nTab, false, true );

                //  secure data range - incl. filtering result
                rDoc.CopyToDocument(0, nStartRow, nTab, rDoc.MaxCol(), nEndRow, nTab, InsertDeleteFlags::ALL, false, *pUndoDoc);

                //  all formulas because of references
                rDoc.CopyToDocument(0, 0, 0, rDoc.MaxCol(), rDoc.MaxRow(), nTabCount-1, InsertDeleteFlags::FORMULA, false, *pUndoDoc);

                //  ranges of DB and other
                ScRangeName& rDocRange = rDoc.GetRangeName();
                if (!rDocRange.empty())
                    pUndoRange.reset(new ScRangeName( rDocRange ));
                ScDBCollection* pDocDB = rDoc.GetDBCollection();
                if (!pDocDB->empty())
                    pUndoDB.reset(new ScDBCollection( *pDocDB ));
            }

            if (bSort && bSubTotal)
            {
                //  sort without SubTotals

                aSubTotalParam.bRemoveOnly = true;      // will be reset again further down
                DoSubTotals( nTab, aSubTotalParam, false, bApi );
            }

            if (bSort)
            {
                pDBData->GetSortParam( aSortParam );            // range may have changed
                (void)SortTab( nTab, aSortParam, false, false, bApi );
            }
            if (bQuery)
            {
                pDBData->GetQueryParam( aQueryParam );          // range may have changed
                ScRange aAdvSource;
                if (pDBData->GetAdvancedQuerySource(aAdvSource))
                    Query( nTab, aQueryParam, &aAdvSource, false, bApi );
                else
                    Query( nTab, aQueryParam, nullptr, false, bApi );

                //  at not-inplace the table may have been converted
//              if ( !aQueryParam.bInplace && aQueryParam.nDestTab != nTab )
//                  SetTabNo( nTab );
            }
            if (bSubTotal)
            {
                pDBData->GetSubTotalParam( aSubTotalParam );    // range may have changed
                aSubTotalParam.bRemoveOnly = false;
                DoSubTotals( nTab, aSubTotalParam, false, bApi );
            }

            if (bRecord)
            {
                SCTAB nDummyTab;
                SCCOL nDummyCol;
                SCROW nDummyRow;
                SCROW nNewEndRow;
                pDBData->GetArea( nDummyTab, nDummyCol,nDummyRow, nDummyCol,nNewEndRow );

                const ScRange* pOld = nullptr;
                const ScRange* pNew = nullptr;
                if (bQuerySize)
                {
                    ScDBData* pDest = rDoc.GetDBAtCursor( aQueryParam.nDestCol, aQueryParam.nDestRow,
                                                            aQueryParam.nDestTab, ScDBDataPortion::TOP_LEFT );
                    if (pDest)
                    {
                        pDest->GetArea( aNewQuery );
                        pOld = &aOldQuery;
                        pNew = &aNewQuery;
                    }
                }

                rDocShell.GetUndoManager()->AddUndoAction(
                    std::make_unique<ScUndoRepeatDB>( rDocShell, nTab,
                                            nStartCol, nStartRow, nEndCol, nEndRow,
                                            nNewEndRow,
                                            //nCurX, nCurY,
                                            nStartCol, nStartRow,
                                            std::move(pUndoDoc), std::move(pUndoTab),
                                            std::move(pUndoRange), std::move(pUndoDB),
                                            pOld, pNew ) );
            }

            rDocShell.PostPaint(ScRange(0, 0, nTab, rDoc.MaxCol(), rDoc.MaxRow(), nTab),
                                PaintPartFlags::Grid | PaintPartFlags::Left | PaintPartFlags::Top | PaintPartFlags::Size);
            bDone = true;
        }
        else if (!bApi)     // "Don't execute any operations"
            rDocShell.ErrorMessage(STR_MSSG_REPEATDB_0);
    }

    return bDone;
}

bool ScDBDocFunc::SortTab(SCTAB nTab, const ScSortParam& rSortParam, bool bRecord, bool bPaint, bool bApi)
{
    sc::SortOperation aOperation(rDocShell, nTab, rSortParam, bRecord, bPaint, bApi);
    return aOperation.run();
}

bool ScDBDocFunc::Query( SCTAB nTab, const ScQueryParam& rQueryParam,
                        const ScRange* pAdvSource, bool bRecord, bool bApi )
{
    sc::QueryOperation aOperation(rDocShell, nTab, rQueryParam, pAdvSource, bRecord, bApi);
    return aOperation.run();
}

void ScDBDocFunc::DoSubTotals( SCTAB nTab, const ScSubTotalParam& rParam,
                               bool bRecord, bool bApi )
{
    sc::SubTotalsOperation aOperation(rDocShell, nTab, rParam, bRecord, bApi);
    aOperation.run();
}

bool ScDBDocFunc::DoTableSubTotals( SCTAB nTab, const ScDBData& rNewData, const ScSubTotalParam& rParam,
                                    bool bRecord, bool bApi )
{
    bool bDo = !rParam.bRemoveOnly; // false = only delete
    // A resize (extend/shrink) relocates the total row: bReplace && bDo, unlike the toggle
    // (ON: bReplace=false; OFF: bRemoveOnly=true). It deletes that row where it was and
    // inserts it at the new bottom, so the row count comes out unchanged - which drives the
    // tear refusal and Undo/Redo handling below.
    const bool bResize = rParam.bReplace && bDo;

    ScDocument& rDoc = rDocShell.GetDocument();
    if (bRecord && !rDoc.IsUndoEnabled())
        bRecord = false;

    ScDBData* pDBData = rDoc.GetDBAtArea(nTab, rParam.nCol1, rParam.nRow1, rParam.nCol2, rParam.nRow2);
    if (!pDBData)
    {
        OSL_FAIL("SubTotals: no DBData");
        return false;
    }

    ScEditableTester aTester = ScEditableTester::CreateAndTestBlock(rDoc, nTab, 0, rParam.nRow1 + 1, rDoc.MaxCol(), rDoc.MaxRow());
    if (!aTester.IsEditable())
    {
        if (!bApi)
            rDocShell.ErrorMessageAsync(aTester.GetMessageId());
        return false;
    }

    if (rDoc.HasAttrib(rParam.nCol1, rParam.nRow1 + 1, nTab, rParam.nCol2, rParam.nRow2, nTab,
                       HasAttrFlags::Merged | HasAttrFlags::Overlapped))
    {
        if (!bApi)
            rDocShell.ErrorMessageAsync(STR_MSSG_INSERTCELLS_0); // don't insert into merged
        return false;
    }

    // Would a column-bounded row shift at the would-be total row tear a straddling structure
    // below? If so, a resize (which must shift to relocate the total) is refused outright; a
    // toggle may write the total cells in-place when the band is empty, and is refused only
    // when they are non-empty.
    const SCROW nShiftRow = rParam.nRow2 + 1;
    const bool bTearRisk = pDBData->HasTearRiskAtBand(rDoc, nShiftRow);
    bool bInPlace = false;
    if (bTearRisk)
    {
        if (bResize || (bDo && pDBData->IsBandBlockedAtRow(rDoc, nShiftRow)))
        {
            if (!bApi)
                rDocShell.ErrorMessageAsync(STR_MSSG_TABLE_STRADDLE);
            return false;
        }
        bInPlace = true;
    }

    // A resize must not reach into another structure: HasTearRiskAtBand catches only
    // wider/straddling ones from afar, WouldResizeOverlap catches a same-width/within-column
    // one once the new area reaches it.
    if (bResize)
    {
        ScRange aNewArea;
        rNewData.GetArea(aNewArea);
        if (pDBData->WouldResizeOverlap(rDoc, aNewArea))
        {
            if (!bApi)
                rDocShell.ErrorMessageAsync(STR_MSSG_TABLE_OVERLAP);
            return false;
        }
    }

    weld::WaitObject aWait(ScDocShell::GetActiveDialogParent());
    ScDocShellModificator aModificator(rDocShell);

    ScSubTotalParam aNewParam;
    rNewData.GetSubTotalParam(aNewParam); // end of range is being changed (new bottom)

    // Do only writes, removes or relocates the one total row, so nothing above the band
    // between the old and the new bottom changes. Keep in step with ScUndoTableTotals::Undo.
    const SCROW nNewBottomRow
        = bResize ? aNewParam.nRow2 : (bDo ? rParam.nRow2 + 1 : rParam.nRow2 - 1);
    const SCROW nBandStartRow = std::min(rParam.nRow2, nNewBottomRow);
    const SCROW nBandEndRow = std::max(rParam.nRow2, nNewBottomRow);

    ScDocumentUniquePtr pUndoDoc;
    std::unique_ptr<ScDBCollection> pUndoDB;

    if (bRecord) // secure old data
    {
        bool bOldFilter = bDo && rParam.bDoSort;

        pUndoDoc.reset(new ScDocument(SCDOCMODE_UNDO));
        pUndoDoc->InitUndo(rDoc, nTab, nTab, false, bOldFilter);

        //  secure data range - incl. filtering result
        rDoc.CopyToDocument(rParam.nCol1, nBandStartRow, nTab, rParam.nCol2, nBandEndRow, nTab,
                            InsertDeleteFlags::ALL, false, *pUndoDoc);

        //  ranges of DB
        ScDBCollection* pDocDB = rDoc.GetDBCollection();
        if (!pDocDB->empty())
            pUndoDB.reset(new ScDBCollection(*pDocDB));
    }

    if (rParam.bReplace)
        rDoc.RemoveTableSubTotals(nTab, aNewParam, rParam, bInPlace);
    bool bSuccess = true;
    if (bDo)
    {
        bSuccess = rDoc.DoTableSubTotals(nTab, aNewParam, bInPlace);
        rDoc.SetDrawPageSize(nTab);
    }
    ScRange aDirtyRange(aNewParam.nCol1, aNewParam.nRow1, nTab, aNewParam.nCol2, aNewParam.nRow2,
                        nTab);
    rDoc.SetDirty(aDirtyRange, true);

    // Need to store with the new values
    *pDBData = rNewData;
    if (bRecord)
    {
        ScDBCollection* pDocDB = rDoc.GetDBCollection();
        rDocShell.GetUndoManager()->AddUndoAction(std::make_unique<ScUndoTableTotals>(
            rDocShell, nTab, rParam, aNewParam.nRow2, std::move(pUndoDoc),
            std::move(pUndoDB), std::make_unique<ScDBCollection>(*pDocDB), rNewData.GetName(),
            bInPlace));
    }

    if (!bSuccess)
    {
        // "Cannot insert rows"
        if (!bApi)
            rDocShell.ErrorMessageAsync(STR_MSSG_DOSUBTOTALS_2);
    }

    // store
    pDBData->SetSubTotalParam(aNewParam);
    pDBData->SetArea(nTab, aNewParam.nCol1, aNewParam.nRow1, aNewParam.nCol2, aNewParam.nRow2);
    rDoc.CompileDBFormula(pDBData->GetIndex());

    rDocShell.PostPaint(ScRange(0, 0, nTab, rDoc.MaxCol(), rDoc.MaxRow(), nTab),
                        PaintPartFlags::Grid | PaintPartFlags::Left | PaintPartFlags::Top
                            | PaintPartFlags::Size);
    aModificator.SetDocumentModified();

    return true;
}

bool ScDBDocFunc::DataPilotUpdate( ScDPObject* pOldObj, const ScDPObject* pNewObj,
                                   bool bRecord, bool bApi, bool bAllowMove )
{
    if (!pOldObj)
    {
        if (!pNewObj)
            return false;

        sc::CreatePivotTableOperation aOperation(rDocShell, *pNewObj, bRecord, bApi);
        return aOperation.run();
    }

    if (!pNewObj)
    {
        sc::RemovePivotTableOperation aOperation(rDocShell, *pOldObj, bRecord, bApi);
        return aOperation.run();
    }

    if (pOldObj == pNewObj)
    {
        sc::UpdatePivotTableOperation aOperation(rDocShell, *pOldObj, bRecord, bApi);
        return aOperation.run();
    }

    sc::ReplacePivotTableOperation aOperation(rDocShell, pOldObj, pNewObj, bRecord, bApi,
                                              bAllowMove);
    return aOperation.run();
}

bool ScDBDocFunc::RemovePivotTable(const ScDPObject& rDPObj, bool bRecord, bool bApi)
{
    sc::RemovePivotTableOperation aOperation(rDocShell, rDPObj, bRecord, bApi);
    return aOperation.run();
}

bool ScDBDocFunc::CreatePivotTable(const ScDPObject& rDPObj, bool bRecord, bool bApi)
{
    sc::CreatePivotTableOperation aOperation(rDocShell, rDPObj, bRecord, bApi);
    return aOperation.run();
}

bool ScDBDocFunc::UpdatePivotTable(ScDPObject& rDPObj, bool bRecord, bool bApi,
                                   ScDPObject const* pUndoDPObj)
{
    sc::UpdatePivotTableOperation aOperation(rDocShell, rDPObj, bRecord, bApi, pUndoDPObj);
    return aOperation.run();
}

void ScDBDocFunc::RefreshPivotTables(const ScDPObject* pDPObj, bool bApi)
{
    ScDPCollection* pDPs = rDocShell.GetDocument().GetDPCollection();
    if (!pDPs)
        return;

    o3tl::sorted_vector<ScDPObject*> aRefs;
    TranslateId pErrId = pDPs->ReloadCache(pDPObj, aRefs);
    if (pErrId)
        return;

    for (ScDPObject* pObj : aRefs)
    {
        // This action is intentionally not undoable since it modifies cache.
        UpdatePivotTable(*pObj, false, bApi);
    }
}

void ScDBDocFunc::RefreshPivotTableGroups(ScDPObject* pDPObj)
{
    if (!pDPObj)
        return;

    ScDPCollection* pDPs = rDocShell.GetDocument().GetDPCollection();
    if (!pDPs)
        return;

    ScDPSaveData* pSaveData = pDPObj->GetSaveData();
    if (!pSaveData)
        return;

    if (!pDPs->HasTable(pDPObj))
    {
        // This table is under construction so no need for a whole update (UpdatePivotTable()).
        pDPObj->ReloadGroupTableData();
        return;
    }

    // Update all linked tables, if this table is part of the cache (ScDPCollection)
    o3tl::sorted_vector<ScDPObject*> aRefs;
    if (!pDPs->ReloadGroupsInCache(pDPObj, aRefs))
        return;

    // We allow pDimData being NULL.
    const ScDPDimensionSaveData* pDimData = pSaveData->GetExistingDimensionData();
    for (ScDPObject* pObj : aRefs)
    {
        if (pObj != pDPObj)
        {
            pSaveData = pObj->GetSaveData();
            if (pSaveData)
                pSaveData->SetDimensionData(pDimData);
        }

        // This action is intentionally not undoable since it modifies cache.
        UpdatePivotTable(*pObj, false, false);
    }
}

//      database import

void ScDBDocFunc::UpdateImport( const OUString& rTarget, const svx::ODataAccessDescriptor& rDescriptor )
{
    // rTarget is the name of a database range

    ScDocument& rDoc = rDocShell.GetDocument();
    ScDBCollection& rDBColl = *rDoc.GetDBCollection();
    const ScDBData* pData = rDBColl.getNamedDBs().findByUpperName(ScGlobal::getCharClass().uppercase(rTarget));
    if (!pData)
    {
        std::unique_ptr<weld::MessageDialog> xInfoBox(Application::CreateMessageDialog(ScDocShell::GetActiveDialogParent(),
                                                      VclMessageType::Info, VclButtonsType::Ok,
                                                      ScResId(STR_TARGETNOTFOUND)));
        xInfoBox->run();
        return;
    }

    SCTAB nTab;
    SCCOL nDummyCol;
    SCROW nDummyRow;
    pData->GetArea( nTab, nDummyCol,nDummyRow,nDummyCol,nDummyRow );

    ScImportParam aImportParam;
    pData->GetImportParam( aImportParam );

    OUString sDBName;
    OUString sDBTable;
    sal_Int32 nCommandType = 0;
    sDBName = rDescriptor.getDataSource();
    rDescriptor[svx::DataAccessDescriptorProperty::Command]     >>= sDBTable;
    rDescriptor[svx::DataAccessDescriptorProperty::CommandType] >>= nCommandType;

    aImportParam.aDBName    = sDBName;
    aImportParam.bSql       = ( nCommandType == sdb::CommandType::COMMAND );
    aImportParam.aStatement = sDBTable;
    aImportParam.bNative    = false;
    aImportParam.nType      = static_cast<sal_uInt8>( ( nCommandType == sdb::CommandType::QUERY ) ? ScDbQuery : ScDbTable );
    aImportParam.bImport    = true;

    bool bContinue = DoImport( nTab, aImportParam, &rDescriptor );

    //  repeat DB operations

    ScTabViewShell* pViewSh = rDocShell.GetBestViewShell();
    if (!pViewSh)
        return;

    ScRange aRange;
    pData->GetArea(aRange);
    pViewSh->MarkRange(aRange);         // select

    if ( bContinue )        // error at import -> abort
    {
        //  internal operations, if some are saved

        if ( pData->HasQueryParam() || pData->HasSortParam() || pData->HasSubTotalParam() )
            pViewSh->RepeatDB();

        //  pivot tables which have the range as source data

        rDocShell.RefreshPivotTables(aRange);
    }
}

/* vim:set shiftwidth=4 softtabstop=4 expandtab: */
