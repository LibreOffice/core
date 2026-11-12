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

#include <memory>
#include <undoback.hxx>
#include <drawdoc.hxx>
#include <DrawDocShell.hxx>
#include <app.hrc>
#include <unokywds.hxx>
#include <sfx2/bindings.hxx>
#include <sfx2/viewfrm.hxx>
#include <svx/svdlayer.hxx>

#include <sdpage.hxx>
#include <sdresid.hxx>
#include <strings.hrc>

#include <com/sun/star/drawing/FillStyle.hpp>

#include <svl/itemset.hxx>

#include <svx/xdef.hxx>
#include <svx/xfillit0.hxx>
#include <svx/xbtmpit.hxx>

SdBackgroundObjUndoAction::SdBackgroundObjUndoAction(
    SdDrawDocument& rDoc,
    SdPage& rPage,
    const SfxItemSet& rItemSet)
:   SdUndoAction(rDoc),
    mrPage(rPage),
    mpItemSet(std::make_unique<SfxItemSet>(rItemSet)),
    mbHasFillBitmap(false)
{
    OUString aString( SdResId( STR_UNDO_CHANGE_PAGEFORMAT ) );
    SetComment( aString );
    saveFillBitmap(*mpItemSet);
}

void SdBackgroundObjUndoAction::ImplRestoreBackgroundObj()
{
    std::unique_ptr<SfxItemSet> pNew = std::make_unique<SfxItemSet>(mrPage.getSdrPageProperties().GetItemSet());
    mrPage.getSdrPageProperties().ClearItem();
    if (bool(mpFillBitmapItem))
        restoreFillBitmap(*mpItemSet);
    mpFillBitmapItem.reset();
    mbHasFillBitmap = false;
    mrPage.getSdrPageProperties().PutItemSet(*mpItemSet);
    mpItemSet = std::move(pNew);
    saveFillBitmap(*mpItemSet);

    // tell the page that it's visualization has changed
    mrPage.ActionChanged();
    SdMasterBackgroundUndoAction::UpdateViews(mrDoc);
}

void SdBackgroundObjUndoAction::Undo()
{
    ImplRestoreBackgroundObj();
}

void SdBackgroundObjUndoAction::Redo()
{
    ImplRestoreBackgroundObj();
}

SdUndoAction* SdBackgroundObjUndoAction::Clone() const
{
    std::unique_ptr<SdBackgroundObjUndoAction> pCopy = std::make_unique<SdBackgroundObjUndoAction>(mrDoc, mrPage, *mpItemSet);
    if (mpFillBitmapItem)
        pCopy->mpFillBitmapItem.reset(mpFillBitmapItem->Clone());
    pCopy->mbHasFillBitmap = mbHasFillBitmap;
    return pCopy.release();
}

void SdBackgroundObjUndoAction::saveFillBitmap(SfxItemSet &rItemSet)
{
    if (const XFillBitmapItem *pItem = rItemSet.GetItemIfSet(XATTR_FILLBITMAP, false))
        mpFillBitmapItem.reset(pItem->Clone());
    if (bool(mpFillBitmapItem))
    {
        if (const XFillStyleItem* pItem = rItemSet.GetItemIfSet(XATTR_FILLSTYLE, false))
            mbHasFillBitmap = pItem->GetValue() == css::drawing::FillStyle_BITMAP;
        rItemSet.ClearItem(XATTR_FILLBITMAP);
        if (mbHasFillBitmap)
            rItemSet.ClearItem(XATTR_FILLSTYLE);
    }
}

void SdBackgroundObjUndoAction::restoreFillBitmap(SfxItemSet &rItemSet)
{
    rItemSet.Put(*mpFillBitmapItem);
    if (mbHasFillBitmap)
        rItemSet.Put(XFillStyleItem(css::drawing::FillStyle_BITMAP));
}

SdMasterBackgroundUndoAction::SdMasterBackgroundUndoAction(SdDrawDocument& rDoc, SdPage& rPage,
                                                           bool bShow)
    : SdUndoAction(rDoc)
    , mrPage(rPage)
    , mbShow(bShow)
{
    SetComment(SdResId(STR_UNDO_CHANGE_PAGEFORMAT));
}

void SdMasterBackgroundUndoAction::Undo() { ShowMasterBackground(mrDoc, mrPage, !mbShow); }

void SdMasterBackgroundUndoAction::Redo() { ShowMasterBackground(mrDoc, mrPage, mbShow); }

void SdMasterBackgroundUndoAction::ShowMasterBackground(SdDrawDocument& rDoc, SdPage& rPage,
                                                        bool bShow)
{
    SdrLayerIDSet aVisibleLayers = rPage.TRG_GetMasterPageVisibleLayers();
    aVisibleLayers.Set(rDoc.GetLayerAdmin().GetLayerID(sUNO_LayerName_background), bShow);
    rPage.SetMasterPageVisibleLayers(aVisibleLayers);
    UpdateViews(rDoc);
}

void SdMasterBackgroundUndoAction::ClearFill(SdPage& rPage)
{
    SdrPageProperties& rProperties = rPage.getSdrPageProperties();
    rProperties.ClearItem(XATTR_FILLBITMAP);
    rProperties.ClearItem(XATTR_FILLGRADIENT);
    rProperties.ClearItem(XATTR_FILLHATCH);
    rProperties.PutItem(XFillStyleItem(css::drawing::FillStyle_NONE));
}

bool SdMasterBackgroundUndoAction::IsMasterBackgroundOn(SdDrawDocument& rDoc, SdPage& rPage)
{
    // A master slide has no master slide of its own, and its fill is its background.
    if (!rPage.TRG_HasMasterPage())
        return true;
    SdrLayerID aBackgroundId = rDoc.GetLayerAdmin().GetLayerID(sUNO_LayerName_background);
    return rPage.TRG_GetMasterPageVisibleLayers().IsSet(aBackgroundId);
}

bool SdMasterBackgroundUndoAction::IsMasterBackgroundUsed(SdDrawDocument& rDoc, SdPage& rPage)
{
    return IsMasterBackgroundOn(rDoc, rPage)
           && (rPage.IsMasterPage()
               || rPage.getSdrPageProperties().GetItemSet().Get(XATTR_FILLSTYLE).GetValue()
                      == css::drawing::FillStyle_NONE);
}

void SdMasterBackgroundUndoAction::UpdateViews(SdDrawDocument& rDoc)
{
    SfxObjectShell* pDocShell = rDoc.GetDocSh();
    for (SfxViewFrame* pFrame = SfxViewFrame::GetFirst(pDocShell, false); pFrame;
         pFrame = SfxViewFrame::GetNext(*pFrame, pDocShell, false))
        pFrame->GetBindings().Invalidate(SID_DISPLAY_MASTER_BACKGROUND);
}

/* vim:set shiftwidth=4 softtabstop=4 expandtab: */
