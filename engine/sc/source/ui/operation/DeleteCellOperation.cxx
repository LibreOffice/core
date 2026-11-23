/* -*- Mode: C++; tab-width: 4; indent-tabs-mode: nil; c-basic-offset: 4 -*- */
/*
 * This file is part of the Collabora Office project.
 *
 * This Source Code Form is subject to the terms of the Mozilla Public
 * License, v. 2.0. If a copy of the MPL was not distributed with this
 * file, You can obtain one at http://mozilla.org/MPL/2.0/.
 */

#include <operation/DeleteCellOperation.hxx>

#include <docfuncutil.hxx>
#include <docfunc.hxx>
#include <markdata.hxx>
#include <MatrixFormulas.hxx>
#include <editable.hxx>
#include <address.hxx>

#include <memory>

namespace sc
{
DeleteCellOperation::DeleteCellOperation(ScDocFunc& rDocFunc, ScDocShell& rDocShell,
                                         ScAddress const& rPosition, const ScMarkData& rMark,
                                         InsertDeleteFlags nFlags, bool bRecord, bool bApi)
    : Operation(OperationType::DeleteCell, bRecord, bApi)
    , mrDocFunc(rDocFunc)
    , mrDocShell(rDocShell)
    , mrPosition(rPosition)
    , mrMark(rMark)
    , mnFlags(nFlags)
{
}

bool DeleteCellOperation::runImplementation()
{
    ScDocShellModificator aModificator(mrDocShell);

    ScDocument& rDoc = mrDocShell.GetDocument();

    if (mbRecord && !rDoc.IsUndoEnabled())
        mbRecord = false;

    // Convert taking sheet view sorting into account
    ScAddress aPosition = convertAddress(mrPosition);
    ScMarkData aMarkData = convertMark(mrMark);

    ScEditableTester aTester = ScEditableTester::CreateAndTestSelectedBlock(
        rDoc, aPosition.Col(), aPosition.Row(), aPosition.Col(), aPosition.Row(), aMarkData);
    if (!aTester.IsEditable())
    {
        mrDocShell.ErrorMessage(aTester.GetMessageId());
        return false;
    }

    // no objects on protected tabs
    bool bObjects = (mnFlags & InsertDeleteFlags::OBJECTS)
                    && !sc::DocFuncUtil::hasProtectedTab(rDoc, aMarkData);

    sal_uInt16 nExtFlags = 0; // extra flags are needed only if attributes are deleted
    if (mnFlags & InsertDeleteFlags::ATTRIB)
        mrDocShell.UpdatePaintExt(nExtFlags, ScRange(aPosition));

    //  order of operations:
    //  1) BeginDrawUndo
    //  2) delete objects (DrawUndo is filled)
    //  3) copy contents for undo
    //  4) delete contents
    //  5) add undo-action

    bool bDrawUndo = bObjects || (mnFlags & InsertDeleteFlags::NOTE); // needed for shown notes
    if (bDrawUndo && mbRecord)
        rDoc.BeginDrawUndo();

    if (bObjects)
        rDoc.DeleteObjectsInArea(aPosition.Col(), aPosition.Row(), aPosition.Col(), aPosition.Row(),
                                 aMarkData);

    // To keep track of all non-empty cells within the deleted area.
    std::shared_ptr<ScSimpleUndo::DataSpansType> pDataSpans;

    ScDocumentUniquePtr pUndoDoc;
    std::vector<ScAddress> aRestoreExpandedMatrices;
    if (mbRecord)
    {
        pUndoDoc = sc::DocFuncUtil::createDeleteContentsUndoDoc(rDoc, aMarkData, ScRange(aPosition),
                                                                mnFlags, false);
        pDataSpans = sc::DocFuncUtil::getNonEmptyCellSpans(rDoc, aMarkData, ScRange(aPosition));
        aRestoreExpandedMatrices
            = rDoc.GetMatrixFormulas().collectExpandedDynamicArraysInRange(aMarkData,
                                                                           ScRange(aPosition));
    }

    tools::Long nBefore(mrDocShell.GetTwipWidthHint(aPosition));
    rDoc.DeleteArea(aPosition.Col(), aPosition.Row(), aPosition.Col(), aPosition.Row(), aMarkData,
                    mnFlags);

    if (mbRecord)
    {
        sc::DocFuncUtil::addDeleteContentsUndo(
            mrDocShell.GetUndoManager(), mrDocShell, aMarkData, ScRange(aPosition),
            std::move(pUndoDoc), mnFlags, pDataSpans, false, bDrawUndo, aRestoreExpandedMatrices);
    }

    // Measured after the delete, when the cleared cell lets the spill reach
    // its new, wider extent.
    SCCOL nEndCol = aPosition.Col();
    mrDocShell.ExtendForOverflowingText(aPosition, nEndCol);

    if (!mrDocFunc.AdjustRowHeight(ScRange(aPosition), true, mbApi))
        mrDocShell.PostPaint(aPosition.Col(), aPosition.Row(), aPosition.Tab(), nEndCol,
                             aPosition.Row(), aPosition.Tab(), PaintPartFlags::Grid, nExtFlags,
                             nBefore);

    syncSheetViews();

    aModificator.SetDocumentModified();

    mrDocShell.ResolveSpilledOutputs();

    return true;
}
} // end sc namespace

/* vim:set shiftwidth=4 softtabstop=4 expandtab: */
