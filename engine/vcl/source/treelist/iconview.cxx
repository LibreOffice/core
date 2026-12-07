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

#include <comphelper/random.hxx>
#include <vcl/filter/PngImageWriter.hxx>
#include <vcl/toolkit/treelistentry.hxx>
#include <vcl/toolkit/viewdataentry.hxx>
#include <iconview.hxx>
#include "iconviewimpl.hxx"
#include <vcl/uitest/uiobject.hxx>
#include <tools/json_writer.hxx>
#include <vcl/kit.hxx>
#include <vcl/toolkit/svlbitm.hxx>
#include <vcl/cvtgrf.hxx>

namespace
{
const int separatorHeight = 10;
const int nSpacing = 5; // 5 pixels from top, from bottom, between icon and label

// A new value for a filling of an icon view, which no other filling of any icon view had before.
// The values of a process start at a random point, so those of a later process differ too.
sal_uInt32 nextImageGeneration()
{
    static sal_uInt32 nLastGeneration
        = comphelper::rng::uniform_uint_distribution(0, SAL_MAX_UINT32);
    return ++nLastGeneration;
}
}

IconView::IconView(vcl::Window* pParent, WinBits nBits)
    : SvTreeListBox(pParent, nBits)
    , m_nImageGeneration(nextImageGeneration())
{
    m_nColumnCount = 1;
    mbCenterAndClipText = true;
    SetEntryWidth(0);

    pImpl.reset(new IconViewImpl(this, GetModel(), GetStyle()));
}

Size IconView::GetEntrySize(const SvTreeListEntry& entry) const
{
    if (entry.IsSeparator())
        return { GetEntryWidth() * GetColumnCount(), separatorHeight };
    return { GetEntryWidth(), GetEntryHeight() };
}

void IconView::SetFixedColumnCount(short nColumnCount)
{
    m_nFixedColumnCount = nColumnCount;
    m_nColumnCount = nColumnCount;
}

void IconView::UpdateEntrySize(const SvTreeListEntry& rEntry)
{
    const SvLBoxContextBmp* pBitmapItem
        = static_cast<const SvLBoxContextBmp*>(rEntry.GetFirstItem(SvLBoxItemType::ContextBmp));
    const Size aImageSize = pBitmapItem ? pBitmapItem->GetBitmap1().GetSizePixel() : Size();
    // provide some minimum width if text exists (will be ellipsized if it doesn't fit completely)
    const tools::Long nMinTextWidth = rEntry.GetFirstItem(SvLBoxItemType::String) ? 100 : 0;

    int spacing = nSpacing * 2;
    const short nMinHeight = aImageSize.getHeight() + spacing;
    const short nMinWidth = std::max(aImageSize.getWidth() + spacing, nMinTextWidth);

    bool bChanged = false;
    if (nMinWidth > GetEntryWidth())
    {
        SetEntryWidth(nMinWidth);
        bChanged = true;
    }
    if (nMinHeight > GetEntryHeight())
    {
        SetEntryHeight(nMinHeight);
        bChanged = true;
    }

    if (bChanged)
        Resize();
}

bool IconView::HasSeparatorEntry() const
{
    for (sal_uInt32 i = 0; i < GetEntryCount(); i++)
    {
        SvTreeListEntry* pEntry = GetEntry(i);
        if (pEntry && pEntry->IsSeparator())
            return true;
    }

    return false;
}

void IconView::CalcEntryHeight(SvTreeListEntry const* pEntry)
{
    int nHeight = nSpacing * 2;
    SvViewDataEntry* pViewData = GetViewDataEntry(pEntry);
    const size_t nCount = pEntry->ItemCount();
    bool bHasIcon = false;
    for (size_t nCur = 0; nCur < nCount; ++nCur)
    {
        nHeight += SvLBoxItem::GetHeight(pViewData, nCur);

        if (!bHasIcon && pEntry->GetItem(nCur).GetType() == SvLBoxItemType::ContextBmp)
            bHasIcon = true;
    }

    if (bHasIcon && nCount > 1)
        nHeight += nSpacing; // between icon and label

    if (nHeight > nEntryHeight)
    {
        nEntryHeight = nHeight;
        Control::SetFont(GetFont());
        pImpl->SetEntryHeight();
    }
}

void IconView::Resize()
{
    Size aBoxSize = Control::GetOutputSizePixel();

    if (!aBoxSize.Width())
        return;

    if (m_nFixedColumnCount == -1)
        m_nColumnCount = nEntryWidth ? aBoxSize.Width() / nEntryWidth : 1;

    SvTreeListBox::Resize();
}

Size IconView::GetOptimalSize() const
{
    if (m_nFixedColumnCount != -1 && !HasSeparatorEntry())
    {
        // if a fixed amount of columns has been set and only icons (no separators) are used,
        // calculate size needed for those
        const short nRowCount = std::ceil(double(GetEntryCount()) / GetColumnCount());
        Size aSize(GetColumnCount() * nEntryWidth, nRowCount * nEntryHeight);
        if (GetStyle() & WB_VSCROLL)
            aSize.AdjustWidth(GetSettings().GetStyleSettings().GetScrollBarSize());

        return aSize;
    }

    return SvTreeListBox::GetOptimalSize();
}

tools::Rectangle IconView::GetFocusRect(const SvTreeListEntry* pEntry, tools::Long)
{
    return { GetEntryPosition(pEntry), GetEntrySize(*pEntry) };
}

void IconView::PaintEntry(SvTreeListEntry& rEntry, tools::Long nX, tools::Long nY,
                          vcl::RenderContext& rRenderContext)
{
    pImpl->UpdateContextBmpWidthMax(&rEntry);

    const Size entrySize = GetEntrySize(rEntry);
    short nTempEntryHeight = entrySize.Height();
    short nTempEntryWidth = entrySize.Width();

    Point aEntryPos(nX, nY);

    auto popIt = rRenderContext.ScopedPush(vcl::PushFlags::FILLCOLOR | vcl::PushFlags::LINECOLOR
                                           | vcl::PushFlags::FONT | vcl::PushFlags::TEXTCOLOR);
    const Color aBackupColor = rRenderContext.GetFillColor();

    const StyleSettings& rSettings = rRenderContext.GetSettings().GetStyleSettings();

    const Size aOutputSize = GetOutputSizePixel();
    if (aOutputSize.getHeight() < nTempEntryHeight)
        nTempEntryHeight = aOutputSize.getHeight();

    const SvViewDataEntry* pViewDataEntry = GetViewDataEntry(&rEntry);

    if (pViewDataEntry->IsHighlighted())
    {
        vcl::Font aHighlightFont(rRenderContext.GetFont());
        const Color aHighlightTextColor(rSettings.GetHighlightTextColor());
        aHighlightFont.SetColor(aHighlightTextColor);

        // set font color to highlight
        rRenderContext.SetTextColor(aHighlightTextColor);
        rRenderContext.SetFont(aHighlightFont);
    }

    bool bFillColorSet = false;
    // draw background
    if (!(nTreeFlags & SvTreeFlags::USESEL))
    {
        // set background pattern/color
        Wallpaper aWallpaper = rRenderContext.GetBackground();

        if (pViewDataEntry->IsHighlighted())
        {
            Color aNewWallColor = rSettings.GetHighlightColor();
            // if the face color is bright then the deactivate color is also bright
            // -> so you can't see any deactivate selection
            const WinBits nWindowStyle = GetStyle();
            const bool bHideSelection = (nWindowStyle & WB_HIDESELECTION) != 0 && !HasFocus();
            if (bHideSelection && !rSettings.GetFaceColor().IsBright()
                && aWallpaper.GetColor().IsBright() != rSettings.GetDeactiveColor().IsBright())
            {
                aNewWallColor = rSettings.GetDeactiveColor();
            }
            aWallpaper.SetColor(aNewWallColor);
        }

        Color aBackgroundColor = aWallpaper.GetColor();
        if (aBackgroundColor != COL_TRANSPARENT)
        {
            rRenderContext.SetFillColor(aBackgroundColor);
            bFillColorSet = true;
            // this case may occur for smaller horizontal resizes
            if (nTempEntryWidth > 1)
                rRenderContext.DrawRect({ aEntryPos, Size(nTempEntryWidth, nTempEntryHeight) });
        }
    }

    const size_t nItemCount = rEntry.ItemCount();
    size_t nIconItem = nItemCount;

    int nLabelHeight = 0;
    std::vector<size_t> aTextItems;

    for (size_t nCurItem = 0; nCurItem < nItemCount; ++nCurItem)
    {
        SvLBoxItem& rItem = rEntry.GetItem(nCurItem);
        SvLBoxItemType nItemType = rItem.GetType();

        if (nItemType == SvLBoxItemType::ContextBmp)
        {
            nIconItem = nCurItem;
            continue;
        }

        aTextItems.push_back(nCurItem);
        auto nItemHeight = SvLBoxItem::GetHeight(pViewDataEntry, nCurItem);
        nLabelHeight += nItemHeight;
    }

    int nLabelYPos = nY + nTempEntryHeight - nLabelHeight - nSpacing; // padding from bottom
    for (auto nCurItem : aTextItems)
    {
        aEntryPos.setY(nLabelYPos);

        auto nItemHeight = SvLBoxItem::GetHeight(pViewDataEntry, nCurItem);
        nLabelYPos += nItemHeight;

        rEntry.GetItem(nCurItem).Paint(aEntryPos, *this, rRenderContext, pViewDataEntry, rEntry);
    }

    if (bFillColorSet)
        rRenderContext.SetFillColor(aBackupColor);

    // draw icon
    if (nIconItem < nItemCount)
    {
        SvLBoxItem& rItem = rEntry.GetItem(nIconItem);
        auto nItemWidth = rItem.GetWidth(this, pViewDataEntry, nIconItem);
        auto nItemHeight = SvLBoxItem::GetHeight(pViewDataEntry, nIconItem);

        aEntryPos.setY(nY);

        // center horizontally
        aEntryPos.AdjustX((nTempEntryWidth - nItemWidth) / 2);
        // center vertically
        int nImageAreaHeight = nTempEntryHeight - nSpacing * 2; // spacings from top, from bottom
        if (nLabelHeight > 0)
        {
            nImageAreaHeight -= nLabelHeight + nSpacing; // spacing between icon and label
        }
        aEntryPos.AdjustY((nImageAreaHeight - nItemHeight) / 2 + nSpacing);

        rItem.Paint(aEntryPos, *this, rRenderContext, pViewDataEntry, rEntry);
    }
}

FactoryFunction IconView::GetUITestFactory() const { return IconViewUIObject::create; }

OUString IconView::renderEntry(int pos, int dpiscale) const
{
    SvTreeListEntry* pEntry = GetEntry(pos);
    if (!pEntry)
        return u""_ustr;

    OUString sResult;
    const bool bHandled = maDumpImageHdl.IsSet()
                          && maDumpImageHdl.Call(encoded_image_query(sResult, pEntry, dpiscale));

    if (!bHandled)
    {
        if (const SvLBoxItem* pIt = pEntry->GetFirstItem(SvLBoxItemType::ContextBmp))
        {
            const SvLBoxContextBmp* pBmpItem = static_cast<const SvLBoxContextBmp*>(pIt);
            if (pBmpItem)
                return OStringToOUString(
                    vcl::encodeBitmapAsPngDataUri(pBmpItem->GetBitmap1().GetBitmap()),
                    RTL_TEXTENCODING_ASCII_US);
        }
    }

    return sResult;
}

void IconView::DumpEntryAndSiblings(tools::JsonWriter& rJsonWriter, SvTreeListEntry* pEntry)
{
    while (pEntry)
    {
        auto aNode = rJsonWriter.startStruct();

        // simple listbox value
        const SvLBoxItem* pIt = pEntry->GetFirstItem(SvLBoxItemType::String);
        if (pIt && !pEntry->IsSeparator())
            rJsonWriter.put("text", static_cast<const SvLBoxString*>(pIt)->GetText());

        pIt = pEntry->GetFirstItem(SvLBoxItemType::ContextBmp);
        if (pIt)
        {
            const SvLBoxContextBmp* pBmpItem = static_cast<const SvLBoxContextBmp*>(pIt);
            const Image& rImage = pBmpItem->GetBitmap1();
            Size i = rImage.GetSizePixel();
            rJsonWriter.put("width", i.getWidth());
            rJsonWriter.put("height", i.getHeight());
            // Send checksum to allow client to detect if the image alone changes.
            rJsonWriter.put("imagechecksum",
                            OUString::number(rImage.GetBitmap().GetChecksum(), 16));

            // The client draws a command's icon itself, and shows an icon of its own or the one
            // of the icon theme for an image of the theme. It asks for the others, and for the
            // images that code draws.
            const OUString* pId = static_cast<const OUString*>(pEntry->GetUserData());
            const OUString& rIconPath = rImage.GetStock();
            if (pId && pId->startsWith(".uno:"))
                rJsonWriter.put("command", *pId);
            else if (!rIconPath.isEmpty() && !maDumpImageHdl.IsSet())
            {
                const OUString sIconName = vcl::kit::svgIconName(rIconPath);
                if (!sIconName.isEmpty())
                    rJsonWriter.put("icon", sIconName);
                rJsonWriter.put("iconpath", rIconPath);
            }
            else
                rJsonWriter.put("ondemand", true);
        }

        if (const OUString tooltip = GetEntryTooltip(pEntry); !tooltip.isEmpty())
            rJsonWriter.put("tooltip", tooltip);

        if (IsSelected(pEntry))
            rJsonWriter.put("selected", true);

        if (pEntry->IsSeparator())
            rJsonWriter.put("separator", true);

        rJsonWriter.put("row", GetModel()->GetAbsPos(pEntry));

        pEntry = pEntry->NextSibling();
    }
}

namespace
{
std::string_view selectionModeToString(SelectionMode eMode)
{
    switch (eMode)
    {
        case SelectionMode::Single:
            return "single";
        case SelectionMode::Multiple:
            return "multiple";
        default:
            return "single";
    }
}
}

void IconView::ModelNotification(SvListAction nActionId, SvTreeListEntry* pEntry1,
                                 SvTreeListEntry* pEntry2, sal_uInt32 nPos)
{
    if (nActionId == SvListAction::CLEARED)
        m_nImageGeneration = nextImageGeneration();
    SvTreeListBox::ModelNotification(nActionId, pEntry1, pEntry2, nPos);
}

void IconView::DumpAsPropertyTree(tools::JsonWriter& rJsonWriter)
{
    SvTreeListBox::DumpAsPropertyTree(rJsonWriter);
    rJsonWriter.put("type", "iconview");
    rJsonWriter.put("singleclickactivate", GetActivateOnSingleClick());
    rJsonWriter.put("selectionmode", selectionModeToString(GetSelectionMode()));
    rJsonWriter.put("textWithIconEnabled", IsTextColumnEnabled());
    if (maTopRowScrolledHdl.IsSet())
        rJsonWriter.put("notifytoprowscrolled", true);
    // An image drawn on request depends on more than the text of its entry, like the font of a
    // character, so an entry of the next filling may have another image under the same text.
    if (maDumpImageHdl.IsSet())
        rJsonWriter.put("imagegeneration", static_cast<sal_Int64>(m_nImageGeneration));
    auto aNode = rJsonWriter.startArray("entries");
    DumpEntryAndSiblings(rJsonWriter, First());
}

/* vim:set shiftwidth=4 softtabstop=4 expandtab: */
