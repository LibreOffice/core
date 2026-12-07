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

#include <sal/config.h>

#include <stdio.h>

#include <utility>
#include <vcl/svapp.hxx>
#include <svl/eitem.hxx>
#include <svl/intitem.hxx>
#include <svl/itempool.hxx>

#include <rtl/textenc.h>
#include <svx/ucsubset.hxx>
#include <vcl/settings.hxx>
#include <vcl/fontcharmap.hxx>
#include <vcl/virdev.hxx>
#include <svl/stritem.hxx>
#include <o3tl/string_view.hxx>
#include <o3tl/temporary.hxx>
#include <officecfg/Office/Common.hxx>
#include <com/sun/star/beans/PropertyValue.hpp>
#include <comphelper/processfactory.hxx>
#include <comphelper/propertyvalue.hxx>
#include <comphelper/dispatchcommand.hxx>
#include <com/sun/star/datatransfer/clipboard/SystemClipboard.hpp>
#include <vcl/unohelp2.hxx>
#include <vcl/event.hxx>
#include <vcl/keycod.hxx>
#include <vcl/filter/PngImageWriter.hxx>
#include <comphelper/kit.hxx>

#include <svx/dialmgr.hxx>
#include <svx/cuicharmap.hxx>
#include <svx/strings.hrc>
#include <sfx2/app.hxx>
#include <svx/svxids.hrc>
#include <editeng/editids.hrc>
#include <editeng/fontitem.hxx>
#include <unicode/uchar.h>
#include <unicode/utypes.h>

using namespace css;

sal_UCS4 SvxCharacterMap::m_cSelectedChar = ' ';  // Initialize with space

SvxCharacterMap::SvxCharacterMap(weld::Widget* pParent, const SfxItemSet* pSet,
                                 cpo::uno::Reference<css::frame::XFrame> xFrame)
    : SfxDialogController(pParent, u"cui/ui/specialcharacters.ui"_ustr, u"SpecialCharactersDialog"_ustr)
    , m_xVirDev(VclPtr<VirtualDevice>::Create())
    , m_isSearchMode(true)
    , m_xFrame(std::move(xFrame))
    , m_aCharmapContents(*m_xBuilder, m_xVirDev, true)
    , m_aShowChar(m_xVirDev)
    , m_xOKBtn(m_xFrame.is() ? m_xBuilder->weld_button(u"insert"_ustr) : m_xBuilder->weld_button(u"ok"_ustr))
    , m_xFontText(m_xBuilder->weld_label(u"fontft"_ustr))
    , m_xFontLB(m_xBuilder->weld_combo_box(u"fontlb"_ustr))
    , m_xSubsetText(m_xBuilder->weld_label(u"subsetft"_ustr))
    , m_xSubsetLB(m_xBuilder->weld_combo_box(u"subsetlb"_ustr))
    , m_xSearchText(m_xBuilder->weld_entry(u"search"_ustr))
    , m_xHexCodeText(m_xBuilder->weld_entry(u"hexvalue"_ustr))
    , m_xDecimalCodeText(m_xBuilder->weld_entry(u"decimalvalue"_ustr))
    , m_xFavouritesBtn(m_xBuilder->weld_button(u"favbtn"_ustr))
    , m_xCharName(m_xBuilder->weld_label(u"charname"_ustr))
    , m_xShowChar(new weld::CustomWeld(*m_xBuilder, u"showchar"_ustr, m_aShowChar))
    , m_xShowSetArea(m_xBuilder->weld_scrolled_window(u"showscroll"_ustr))
    , m_xSearchSetArea(m_xBuilder->weld_scrolled_window(u"searchscroll"_ustr))
    , m_xShowSet(m_xBuilder->weld_icon_view(u"showcharset"_ustr))
    , m_xSearchSet(m_xBuilder->weld_icon_view(u"searchcharset"_ustr))
{
    m_aShowChar.SetCentered(true);
    m_xFontLB->make_sorted();
    //lock the size request of this widget to the width of all possible entries
    fillAllSubsets(*m_xSubsetLB);
    m_xSubsetLB->set_size_request(m_xSubsetLB->get_preferred_size().Width(), -1);
    m_xCharName->set_size_request(m_aShowChar.get_preferred_size().Width(), m_xCharName->get_text_height() * 4);
    //lock the size request of this widget to the width of the original .ui string
    m_xHexCodeText->set_size_request(m_xHexCodeText->get_preferred_size().Width(), -1);

    init();

    const SfxInt32Item* pCharItem = SfxItemSet::GetItem<SfxInt32Item>(pSet, SID_ATTR_CHAR, false);
    if ( pCharItem )
        SetChar( pCharItem->GetValue() );

    const SfxBoolItem* pDisableItem = SfxItemSet::GetItem<SfxBoolItem>(pSet, FN_PARAM_2, false);
    if ( pDisableItem && pDisableItem->GetValue() )
        DisableFontSelection();

    const SvxFontItem* pFontItem = SfxItemSet::GetItem(pSet, SID_ATTR_CHAR_FONT, false);
    const SfxStringItem* pFontNameItem = SfxItemSet::GetItem(pSet, SID_FONT_NAME, false);
    if ( pFontItem )
    {
        vcl::Font aTmpFont( pFontItem->GetFamilyName(), pFontItem->GetStyleName(), GetCharFont().GetFontSize() );
        aTmpFont.SetCharSet( pFontItem->GetCharSet() );
        aTmpFont.SetPitch( pFontItem->GetPitch() );
        SetCharFont( aTmpFont );
    }
    else if ( pFontNameItem )
    {
        vcl::Font aTmpFont( GetCharFont() );
        aTmpFont.SetFamilyName( pFontNameItem->GetValue() );
        SetCharFont( aTmpFont );
    }

    m_xOutputSet.reset(new SfxAllItemSet(pSet ? *pSet->GetPool() : SfxGetpApp()->GetPool()));
    m_xShowSet->show();
    m_xSearchSet->hide();
}

void SvxCharacterMap::prepForRun()
{
    if (m_cSelectedChar == 0 || m_cSelectedChar == ' ')
    {
        m_xOKBtn->set_sensitive(false);
        setFavButtonState(u"", u"");
    }
    else
    {
        // using the new UCS4 constructor
        OUString aOUStr(&m_cSelectedChar, 1);
        m_aShowChar.SetText(aOUStr);

        setFavButtonState(aOUStr, m_aShowChar.GetFont().GetFamilyName());
        m_xOKBtn->set_sensitive(true);
    }
}

short SvxCharacterMap::run()
{
    prepForRun();
    return SfxDialogController::run();
}

void SvxCharacterMap::SetChar( sal_UCS4 c )
{
    selectCharacter(c);
    // selectCharacter uses weld::IconView::select() which is programmatic
    // so the selection callback is not triggered, call it directly
    if (!m_isSearchMode)
        CharSelectHdl(*m_xShowSet);
    else
        CharSelectHdl(*m_xSearchSet);
    setFavButtonState(OUString(&c, 1), m_aFont.GetFamilyName());
}

sal_UCS4 SvxCharacterMap::GetChar() const
{
    return m_aShowChar.GetText().iterateCodePoints(&o3tl::temporary(sal_Int32(0)));
}

void SvxCharacterMap::DisableFontSelection()
{
    m_xFontText->set_sensitive(false);
    m_xFontLB->set_sensitive(false);
}

void SvxCharacterMap::init()
{
    m_aFont = m_xVirDev->GetFont();
    m_aFont.SetTransparent( true );
    m_aFont.SetFamily( FAMILY_DONTKNOW );
    m_aFont.SetPitch( PITCH_DONTKNOW );
    m_aFont.SetCharSet( RTL_TEXTENCODING_DONTKNOW );

    OUString aDefStr( m_aFont.GetFamilyName() );
    OUString aLastName;
    int nCount = m_xVirDev->GetFontFaceCollectionCount();
    std::vector<weld::ComboBoxEntry> aEntries;
    aEntries.reserve(nCount);
    for (int i = 0; i < nCount; ++i)
    {
        OUString aFontName( m_xVirDev->GetFontMetricFromCollection( i ).GetFamilyName() );
        if (aFontName != aLastName)
        {
            aLastName = aFontName;
            aEntries.emplace_back(aFontName, OUString::number(i));
        }
    }
    m_xFontLB->insert_vector(aEntries, true);
    // the font may not be in the list =>
    // try to find a font name token in list and select found font,
    // else select topmost entry
    bool bFound = (m_xFontLB->find_text(aDefStr) != -1);
    if (!bFound)
    {
        sal_Int32 nIndex = 0;
        do
        {
            OUString aToken = aDefStr.getToken(0, ';', nIndex);
            if (m_xFontLB->find_text(aToken) != -1)
            {
                aDefStr = aToken;
                bFound = true;
                break;
            }
        }
        while ( nIndex >= 0 );
    }

    if (bFound)
        m_xFontLB->set_active_text(aDefStr);
    else if (m_xFontLB->get_count())
        m_xFontLB->set_active(0);

    FontSelectHdl(*m_xFontLB);
    if (m_xSubsetLB->get_count())
        m_xSubsetLB->set_active(0);

    m_xFontLB->connect_changed(LINK(this, SvxCharacterMap, FontSelectHdl));
    m_xSubsetLB->connect_changed(LINK(this, SvxCharacterMap, SubsetSelectHdl));
    m_xOKBtn->connect_clicked(LINK(this, SvxCharacterMap, InsertClickHdl));
    m_xOKBtn->show();

    m_xShowSet->connect_item_activated(LINK(this, SvxCharacterMap, CharDoubleClickHdl));
    m_xShowSet->connect_selection_changed(LINK(this, SvxCharacterMap, CharSelectHdl));
    m_xShowSet->connect_key_press(LINK(this, SvxCharacterMap, CharKeyPressHdl));
    m_xShowSet->connect_query_tooltip(LINK(this, SvxCharacterMap, ShowCharQueryTooltipHdl));
    m_xShowSet->connect_get_image(LINK(this, SvxCharacterMap, GetShowImageHdl));
    if(m_xShowSetArea)
        m_xShowSetArea->connect_vadjustment_value_changed(LINK(this, SvxCharacterMap, ShowSetScrollHdl));
    m_xShowSet->connect_top_row_scrolled(LINK(this, SvxCharacterMap, ShowSetTopRowScrolledHdl));

    m_xSearchSet->connect_item_activated(LINK(this, SvxCharacterMap, CharDoubleClickHdl));
    m_xSearchSet->connect_selection_changed(LINK(this, SvxCharacterMap, CharSelectHdl));
    m_xSearchSet->connect_key_press(LINK(this, SvxCharacterMap, CharKeyPressHdl));
    m_xSearchSet->connect_query_tooltip(LINK(this, SvxCharacterMap, SearchCharQueryTooltipHdl));
    m_xSearchSet->connect_get_image(LINK(this, SvxCharacterMap, GetSearchImageHdl));
    if(m_xSearchSetArea)
        m_xSearchSetArea->connect_vadjustment_value_changed(LINK(this, SvxCharacterMap, SearchSetScrollHdl));

    if (!comphelper::COKit::isActive())
    {
        m_xShowSet->connect_mouse_press(LINK(this, SvxCharacterMap, ShowCharMousePressHdl));
        m_xSearchSet->connect_mouse_press(LINK(this, SvxCharacterMap, SearchCharMousePressHdl));
    }

    m_xDecimalCodeText->connect_changed(LINK(this, SvxCharacterMap, DecimalCodeChangeHdl));
    m_xHexCodeText->connect_changed(LINK(this, SvxCharacterMap, HexCodeChangeHdl));
    m_xFavouritesBtn->connect_clicked(LINK(this, SvxCharacterMap, FavSelectHdl));

    // tdf#117038 set the buttons width to its max possible width so it doesn't
    // make layout change when the label changes
    m_xFavouritesBtn->set_label(SvxResId(RID_SVXSTR_REMOVE_FAVORITES));
    auto nMaxWidth = m_xFavouritesBtn->get_preferred_size().Width();
    m_xFavouritesBtn->set_label(SvxResId(RID_SVXSTR_ADD_FAVORITES));
    nMaxWidth = std::max(nMaxWidth, m_xFavouritesBtn->get_preferred_size().Width());
    m_xFavouritesBtn->set_size_request(nMaxWidth, -1);

    if (m_cSelectedChar == 0 || m_cSelectedChar == ' ')
    {
        m_xOKBtn->set_sensitive(false);
    }
    else
    {
        // using the new UCS4 constructor
        OUString aOUStr(&m_cSelectedChar, 1);
        m_aShowChar.SetText(aOUStr);

        setFavButtonState(aOUStr, aDefStr);
        m_xOKBtn->set_sensitive(true);
    }

    m_aCharmapContents.init(true,
                            LINK(this, SvxCharacterMap, CharClickHdl),
                            LINK(this, SvxCharacterMap, UpdateFavHdl),
                            LINK(this, SvxCharacterMap, UpdateRecentHdl));
    m_aCharmapContents.setInsertHdl(LINK(this, SvxCharacterMap, CharViewInsertHdl));
    m_aCharmapContents.setReturnHdl(LINK(this, SvxCharacterMap, CharViewReturnHdl));

    setCharName(90);

    m_xSearchText->connect_focus_in(LINK(this, SvxCharacterMap, SearchFieldGetFocusHdl));
    m_xSearchText->connect_changed(LINK(this, SvxCharacterMap, SearchUpdateHdl));
    m_aCharmapContents.loadFavCharacterList();
}

void SvxCharacterMap::setFavButtonState(std::u16string_view sTitle, std::u16string_view rFont)
{
    if (sTitle.empty() || rFont.empty())
    {
        m_xFavouritesBtn->set_sensitive(false);
        return;
    }
    else
        m_xFavouritesBtn->set_sensitive(true);

    if (m_aCharmapContents.isFavChar(sTitle, rFont))
    {
        m_xFavouritesBtn->set_label(SvxResId(RID_SVXSTR_REMOVE_FAVORITES));
    }
    else
    {
        if (m_aCharmapContents.FavCharListIsFull())
            m_xFavouritesBtn->set_sensitive(false);

        m_xFavouritesBtn->set_label(SvxResId(RID_SVXSTR_ADD_FAVORITES));
    }
}

void SvxCharacterMap::SetCharFont( const vcl::Font& rFont )
{
    // first get the underlying info in order to get font names
    // like "Times New Roman;Times" resolved
    vcl::Font aTmp(m_xVirDev->GetFontMetric(rFont));

    // tdf#56363 - search font family without the font feature after the colon
    OUString sFontFamilyName = aTmp.GetFamilyName();
    if (const sal_Int32 nIndex = sFontFamilyName.indexOf(":"); nIndex != -1)
        sFontFamilyName = sFontFamilyName.copy(0, nIndex);
    if (sFontFamilyName == "StarSymbol" && m_xFontLB->find_text(sFontFamilyName) == -1)
    {
        //if for some reason, like font in an old document, StarSymbol is requested and it's not available, then
        //try OpenSymbol instead
        aTmp.SetFamilyName(u"OpenSymbol"_ustr);
    }

    if (m_xFontLB->find_text(sFontFamilyName) == -1)
        return;

    m_xFontLB->set_active_text(sFontFamilyName);
    m_aFont = std::move(aTmp);
    FontSelectHdl(*m_xFontLB);
    if (m_xSubsetLB->get_count())
        m_xSubsetLB->set_active(0);
}

void SvxCharacterMap::fillAllSubsets(weld::ComboBox& rListBox)
{
    SubsetMap aAll(nullptr);
    std::vector<weld::ComboBoxEntry> aEntries;
    for (auto & subset : aAll.GetSubsetMap())
        aEntries.emplace_back(subset.GetName());
    rListBox.insert_vector(aEntries, true);
}

void SvxCharacterMap::insertCharToDoc(const OUString& sGlyph)
{
    if (sGlyph.isEmpty())
        return;

    if (m_xFrame.is()) {
        cpo::uno::Sequence<beans::PropertyValue> aArgs{
            comphelper::makePropertyValue(u"Symbols"_ustr, sGlyph),
            comphelper::makePropertyValue(u"FontName"_ustr, m_aFont.GetFamilyName())
        };
        comphelper::dispatchCommand(u".uno:InsertSymbol"_ustr, m_xFrame, aArgs);

        m_aCharmapContents.updateRecentCharacterList(sGlyph, m_aFont.GetFamilyName());

    } else {
        sal_UCS4 cChar = sGlyph.iterateCodePoints(&o3tl::temporary(sal_Int32(0)));
        const SfxItemPool* pPool = m_xOutputSet->GetPool();
        m_xOutputSet->Put( SfxStringItem( SID_CHARMAP, sGlyph ) );
        m_xOutputSet->Put( SvxFontItem( m_aFont.GetFamilyTypeMaybeAskConfig(), m_aFont.GetFamilyName(),
            m_aFont.GetStyleName(), m_aFont.GetPitchMaybeAskConfig(), m_aFont.GetCharSet(), pPool->GetWhichIDFromSlotID(SID_ATTR_CHAR_FONT) ) );
        m_xOutputSet->Put( SfxStringItem( SID_FONT_NAME, m_aFont.GetFamilyName() ) );
        m_xOutputSet->Put( SfxInt32Item( SID_ATTR_CHAR, cChar ) );
    }
}

void SvxCharacterMap::populateShowCharModel()
{
    m_xShowSet->clear();
    m_xShowSet->freeze();

    if (m_xFontCharMap.is())
    {
        // Online never paints the glyphs locally: the client fetches each
        // visible cell through GetShowImageHdl. Drawing every glyph in the
        // font up front would instead render thousands of bitmaps and ship
        // them to no one, freezing the dialog. So give each cell a blank
        // placeholder for sizing and the accessible name now, and leave the
        // glyph itself to the on demand path. All cells share one placeholder
        // bitmap, so a font with thousands of glyphs fills the view quickly.
        const bool bRenderOnDemand = comphelper::COKit::isActive();
        const Bitmap aPlaceholder = bRenderOnDemand ? generatePlaceholderBitmap() : Bitmap();

        sal_Int32 nId = 0;
        for (sal_UCS4 cChar = m_xFontCharMap->GetFirstChar(); ;
             cChar = m_xFontCharMap->GetNextChar(cChar))
        {
            OUString sId = OUString::number(cChar);
            if (bRenderOnDemand)
                appendOnDemandEntry(*m_xShowSet, nId, sId, aPlaceholder);
            else
                m_xShowSet->append(sId, u""_ustr, nullptr);
            m_aShowCharPos[sId] = nId;
            ++nId;

            if (cChar == m_xFontCharMap->GetLastChar())
                break;
        }
    }

    m_xShowSet->thaw();

    // The desktop iconview paints from the model, so it still needs the real
    // glyph bitmaps; render them in background batches.
    if (!comphelper::COKit::isActive())
    {
        m_nShowSetRenderedCount = 0;
        renderShowSetBatch(0, RENDER_BATCH_SIZE);
        scheduleShowSetBackgroundRendering();
    }
}

void SvxCharacterMap::renderShowSetBatch(sal_Int32 nStartPos, sal_Int32 nCount)
{
    if (!m_xFontCharMap.is())
        return;

    m_xShowSet->freeze();

    sal_Int32 nTotalItems = m_xShowSet->n_children();
    sal_Int32 nEndPos = std::min(nStartPos + nCount, nTotalItems);

    for (sal_Int32 i = nStartPos; i < nEndPos; ++i)
    {
        OUString sId = m_xShowSet->get_id(i);
        if (sId.isEmpty())
            continue;

        sal_UCS4 cChar = getCharacterFromId(sId);
        m_xShowSet->set_image(i, *generateCharGraphic(cChar));
        m_xShowSet->set_item_accessible_description(i, getCharacterNameFromId(sId));
    }

    m_xShowSet->thaw();
    m_nShowSetRenderedCount = nEndPos;
}


IMPL_LINK_NOARG(SvxCharacterMap, ShowSetScrollHdl, weld::ScrolledWindow&, void)
{
    scheduleShowSetBackgroundRendering();
}

// The block the top row ends in is the one the rest of the view goes on with, even when
// it starts partway along that row.
IMPL_LINK(SvxCharacterMap, ShowSetTopRowScrolledHdl, int, nLastPos, void)
{
    if (m_isSearchMode || !m_pSubsetMap)
        return;

    const OUString sId = m_xShowSet->get_id(nLastPos);
    if (sId.isEmpty())
        return;

    if (const Subset* pSubset = m_pSubsetMap->GetSubsetByUnicode(getCharacterFromId(sId)))
        m_xSubsetLB->set_active_text(pSubset->GetName());
}

void SvxCharacterMap::scheduleShowSetBackgroundRendering()
{
    // Online fetches glyphs on demand, so there is nothing to render ahead.
    if (comphelper::COKit::isActive())
        return;

    // Only schedule if there are items left to render
    if (m_nShowRenderIdleEvent || m_nShowSetRenderedCount >= m_xShowSet->n_children())
        return;

    m_nShowRenderIdleEvent = Application::PostUserEvent(
        LINK(this, SvxCharacterMap, ShowRenderIdleHdl));
}

IMPL_LINK_NOARG(SvxCharacterMap, ShowRenderIdleHdl, void*, void)
{
    m_nShowRenderIdleEvent = nullptr;

    if (m_nShowSetRenderedCount >= m_xShowSet->n_children())
        return;

    renderShowSetBatch(m_nShowSetRenderedCount, RENDER_BATCH_SIZE);

    // Schedule next batch if more items remain
    if (m_nShowSetRenderedCount < m_xShowSet->n_children())
    {
        m_nShowRenderIdleEvent = Application::PostUserEvent(
            LINK(this, SvxCharacterMap, ShowRenderIdleHdl));
    }
}

void SvxCharacterMap::populateSearchCharModel()
{
    m_xSearchSet->clear();
    m_xSearchSet->freeze();

    // See populateShowCharModel: online renders glyphs on demand.
    const bool bRenderOnDemand = comphelper::COKit::isActive();
    const Bitmap aPlaceholder = bRenderOnDemand ? generatePlaceholderBitmap() : Bitmap();

    sal_Int32 nId = 0;
    for (const auto& [nIndex, cChar] : m_aSearchItemList)
    {
        OUString sId = OUString::number(cChar);
        if (bRenderOnDemand)
            appendOnDemandEntry(*m_xSearchSet, nId, sId, aPlaceholder);
        else
            m_xSearchSet->append(sId, u""_ustr, nullptr);
        m_aSearchCharPos[sId] = nId;
        ++nId;
    }

    m_xSearchSet->thaw();

    if (!bRenderOnDemand)
    {
        m_nSearchSetRenderedCount = 0;
        renderSearchSetBatch(0, RENDER_BATCH_SIZE);
        scheduleSearchSetBackgroundRendering();
    }
}

void SvxCharacterMap::renderSearchSetBatch(sal_Int32 nStartPos, sal_Int32 nCount)
{
    m_xSearchSet->freeze();

    sal_Int32 nTotalItems = m_xSearchSet->n_children();
    sal_Int32 nEndPos = std::min(nStartPos + nCount, nTotalItems);

    for (sal_Int32 i = nStartPos; i < nEndPos; ++i)
    {
        OUString sId = m_xSearchSet->get_id(i);
        if (sId.isEmpty())
            continue;

        sal_UCS4 cChar = getCharacterFromId(sId);
        m_xSearchSet->set_image(i, *generateCharGraphic(cChar));
        m_xSearchSet->set_item_accessible_description(i, getCharacterNameFromId(sId));
    }

    m_xSearchSet->thaw();
    m_nSearchSetRenderedCount = nEndPos;
}

IMPL_LINK_NOARG(SvxCharacterMap, SearchSetScrollHdl, weld::ScrolledWindow&, void)
{
    scheduleSearchSetBackgroundRendering();
}

void SvxCharacterMap::scheduleSearchSetBackgroundRendering()
{
    // Online fetches glyphs on demand, so there is nothing to render ahead.
    if (comphelper::COKit::isActive())
        return;

    // Only schedule if there are items left to render
    if (m_nSearchRenderIdleEvent || m_nSearchSetRenderedCount >= m_xSearchSet->n_children())
        return;

    m_nSearchRenderIdleEvent = Application::PostUserEvent(
        LINK(this, SvxCharacterMap, SearchRenderIdleHdl));
}

IMPL_LINK_NOARG(SvxCharacterMap, SearchRenderIdleHdl, void*, void)
{
    m_nSearchRenderIdleEvent = nullptr;

    if (m_nSearchSetRenderedCount >= m_xSearchSet->n_children())
        return;

    renderSearchSetBatch(m_nSearchSetRenderedCount, RENDER_BATCH_SIZE);

    // Schedule next batch if more items remain
    if (m_nSearchSetRenderedCount < m_xSearchSet->n_children())
    {
        m_nSearchRenderIdleEvent = Application::PostUserEvent(
            LINK(this, SvxCharacterMap, SearchRenderIdleHdl));
    }
}

ScopedVclPtr<VirtualDevice> SvxCharacterMap::generateCharGraphic(sal_UCS4 cChar)
{
    VclPtr<VirtualDevice> pVirDev = VclPtr<VirtualDevice>::Create();
    pVirDev->SetOutputSizePixel(Size(48, 48));

    vcl::Font aRenderFont = m_aFont;
    Size aFontSize = aRenderFont.GetFontSize();
    aFontSize.setHeight(24);
    aRenderFont.SetFontSize(aFontSize);
    pVirDev->SetFont(aRenderFont);
    pVirDev->SetBackground(Application::GetSettings().GetStyleSettings().GetWindowColor());
    pVirDev->Erase();

    OUString sChar(&cChar, 1);
    if (m_aCharmapContents.isFavChar(sChar, m_aFont.GetFamilyName()))
    {
        const StyleSettings& rStyleSettings = Application::GetSettings().GetStyleSettings();
        Color aHighlightColor(rStyleSettings.GetHighlightColor());
        pVirDev->SetLineColor(aHighlightColor);
        pVirDev->DrawRect(tools::Rectangle(Point(0, 0), Size(48, 48)));
    }
    Size aTextSize(pVirDev->GetTextWidth(sChar), pVirDev->GetTextHeight());
    Point aPoint((48 - aTextSize.Width()) / 2, (48 - aTextSize.Height()) / 2);
    pVirDev->DrawText(aPoint, sChar);

    return pVirDev;
}

Bitmap SvxCharacterMap::generatePlaceholderBitmap()
{
    ScopedVclPtr<VirtualDevice> pVirDev = VclPtr<VirtualDevice>::Create();
    pVirDev->SetOutputSizePixel(Size(48, 48));
    pVirDev->SetBackground(Application::GetSettings().GetStyleSettings().GetWindowColor());
    pVirDev->Erase();
    return pVirDev->GetBitmap(Point(0, 0), pVirDev->GetOutputSizePixel());
}

void SvxCharacterMap::appendOnDemandEntry(weld::IconView& rIconView, sal_Int32 nPos,
                                          const OUString& rId, const Bitmap& rPlaceholder)
{
    rIconView.insert(-1, nullptr, &rId, &rPlaceholder, nullptr);
    rIconView.set_item_accessible_description(nPos, getCharacterNameFromId(rId));
}

OString SvxCharacterMap::encodeCharGraphic(sal_UCS4 cChar)
{
    ScopedVclPtr<VirtualDevice> pVirDev = generateCharGraphic(cChar);
    Bitmap aBitmap = pVirDev->GetBitmap(Point(0, 0), pVirDev->GetOutputSizePixel());
    return vcl::encodeBitmapAsPngDataUri(aBitmap);
}

bool SvxCharacterMap::getCharImageOnDemand(weld::IconView& rIconView,
                                           const weld::encoded_image_query& rQuery)
{
    const weld::TreeIter& rIter = std::get<1>(rQuery);
    OUString sId = rIconView.get_id(rIter);
    if (sId.isEmpty())
        return false;

    OString sPng = encodeCharGraphic(getCharacterFromId(sId));
    if (sPng.isEmpty())
        return false;

    OUString& rResult = std::get<0>(rQuery);
    rResult = OStringToOUString(sPng, RTL_TEXTENCODING_ASCII_US);
    return true;
}

IMPL_LINK(SvxCharacterMap, GetShowImageHdl, const weld::encoded_image_query&, rQuery, bool)
{
    return getCharImageOnDemand(*m_xShowSet, rQuery);
}

IMPL_LINK(SvxCharacterMap, GetSearchImageHdl, const weld::encoded_image_query&, rQuery, bool)
{
    return getCharImageOnDemand(*m_xSearchSet, rQuery);
}

void SvxCharacterMap::selectCharacter(sal_UCS4 cChar)
{
    if (!m_xFontCharMap.is())
    {
        m_xVirDev->SetFont(m_aFont);
        m_xVirDev->GetFontCharMap(m_xFontCharMap);
    }

    if (!m_xFontCharMap->HasChar(cChar))
    {
        cChar = m_xFontCharMap->GetNextChar((cChar > 0) ? cChar - 1 : cChar);
    }

    OUString sId = OUString::number(cChar);
    const auto& posMap = m_isSearchMode ? m_aSearchCharPos : m_aShowCharPos;
    auto it = posMap.find(sId);

    if (it == posMap.end())
        return; // Character not in current view

    sal_Int32 pos = it->second;

    if (!m_isSearchMode && pos < m_xShowSet->n_children())
    {
        m_xShowSet->select(pos);
        CharSelectHdl(*m_xShowSet);
    }
    else if (m_isSearchMode && pos < m_xSearchSet->n_children())
    {
        m_xSearchSet->select(pos);
        CharSelectHdl(*m_xSearchSet);
    }
}

sal_UCS4 SvxCharacterMap::getCharacterFromId(std::u16string_view rId)
{
    OUString sId(rId.data(), rId.size());

    return static_cast<sal_UCS4>(sId.toUInt32());
}

IMPL_LINK_NOARG(SvxCharacterMap, FontSelectHdl, weld::ComboBox&, void)
{
    const sal_uInt32 nFont = m_xFontLB->get_active_id().toUInt32();
    m_aFont = m_xVirDev->GetFontMetricFromCollection(nFont);
    m_aFont.SetWeight( WEIGHT_DONTKNOW );
    m_aFont.SetItalic( ITALIC_NONE );
    m_aFont.SetWidthType( WIDTH_DONTKNOW );
    m_aFont.SetPitch( PITCH_DONTKNOW );
    m_aFont.SetFamily( FAMILY_DONTKNOW );

    m_aShowChar.SetFont( m_aFont );
    m_xVirDev->SetFont(m_aFont);
    m_xVirDev->GetFontCharMap(m_xFontCharMap);

    // setup unicode subset listbar with font specific subsets,
    // hide unicode subset listbar for symbol fonts
    // TODO: get info from the Font once it provides it
    m_pSubsetMap.reset();
    m_xSubsetLB->clear();

    bool bNeedSubset = (m_aFont.GetCharSet() != RTL_TEXTENCODING_SYMBOL);
    if (bNeedSubset)
    {
        m_pSubsetMap.reset(new SubsetMap( m_xFontCharMap ));

        // update subset listbox for new font's unicode subsets
        for (auto const& subset : m_pSubsetMap->GetSubsetMap())
        {
            m_xSubsetLB->append(weld::toId(&subset), subset.GetName());
            // NOTE: subset must live at least as long as the selected font
        }

        if (m_xSubsetLB->get_count() <= 1)
            bNeedSubset = false;
    }

    m_xSubsetText->set_sensitive(bNeedSubset);
    m_xSubsetLB->set_sensitive(bNeedSubset);

    if (m_isSearchMode)
    {
        // tdf#137294 do this after modifying m_xSubsetLB sensitivity to
        // restore insensitive for the search case
        SearchUpdateHdl(*m_xSearchText);
        // SearchUpdateHdl may have toggled m_isSearchMode to false
        // (when search text is empty), so check again
        if (m_isSearchMode)
            CharSelectHdl(*m_xSearchSet);
        else
            populateShowCharModel();
    }
    else
    {
        populateShowCharModel();
    }

    if (m_cSelectedChar != 0 && m_cSelectedChar != ' ')
    {
        // Restore the previous selection
        selectCharacter(m_cSelectedChar);
    }
    else
    {
        sal_UCS4 cChar = m_xFontCharMap->GetFirstChar(); // Select the first char
        selectCharacter(cChar);
    }
}

void SvxCharacterMap::toggleSearchView(bool state)
{
    m_isSearchMode = state;
    m_xHexCodeText->set_editable(!state);
    m_xDecimalCodeText->set_editable(!state);
    m_xSubsetLB->set_sensitive(!state);

    if (state)
    {
        m_xSearchSet->show();
        m_xShowSet->hide();
    }
    else
    {
        m_xSearchSet->hide();
        m_xShowSet->show();
    }
}

void SvxCharacterMap::setCharName(sal_UCS4 nDecimalValue)
{
    /* get the character name */
    UErrorCode errorCode = U_ZERO_ERROR;
    // icu has a private uprv_getMaxCharNameLength function which returns the max possible
    // length of this property. Unicode 3.2 max char name length was 83
    char buffer[100];
    u_charName(nDecimalValue, U_UNICODE_CHAR_NAME, buffer, sizeof(buffer), &errorCode);
    if (U_SUCCESS(errorCode))
        m_xCharName->set_label(OUString::createFromAscii(buffer));
}

IMPL_LINK_NOARG(SvxCharacterMap, SubsetSelectHdl, weld::ComboBox&, void)
{
    const sal_Int32 nPos = m_xSubsetLB->get_active();
    const Subset* pSubset = weld::fromId<const Subset*>(m_xSubsetLB->get_active_id());

    if( pSubset && !m_isSearchMode)
    {
        sal_UCS4 cFirst = pSubset->GetRangeMin();
        selectCharacter(cFirst);

        setFavButtonState(OUString(&cFirst, 1), m_aFont.GetFamilyName());
        m_xSubsetLB->set_active(nPos);
    }
    else if( pSubset && m_isSearchMode)
    {
        selectSearchSetCharFromSubset(pSubset);

        const Subset* curSubset = nullptr;
        if( m_pSubsetMap )
            curSubset = m_pSubsetMap->GetSubsetByUnicode( m_cSelectedChar );
        if( curSubset )
            m_xSubsetLB->set_active_text(curSubset->GetName());
        else
            m_xSubsetLB->set_active(-1);

        setFavButtonState(OUString(&m_cSelectedChar, 1), m_aFont.GetFamilyName());
    }
}

void SvxCharacterMap::selectSearchSetCharFromSubset(const Subset* pSubset)
{
    if (!m_xFontCharMap.is())
    {
        m_xVirDev->SetFont(m_aFont);
        m_xVirDev->GetFontCharMap(m_xFontCharMap);
    }

    sal_UCS4 cChar = pSubset->GetRangeMin();
    sal_Int32 foundPos = -1;

    // Find first character from subset that exists in search results
    while (cChar <= pSubset->GetRangeMax() && foundPos == -1)
    {
        auto it = std::find_if (m_aSearchItemList.begin(), m_aSearchItemList.end(),
            [cChar](const auto& pair) {
                return pair.second == cChar;
            });

        if (it != m_aSearchItemList.end())
        {
            OUString sId = OUString::number(cChar);
            auto posIt = m_aSearchCharPos.find(sId);
            if (posIt != m_aSearchCharPos.end())
            {
                foundPos = posIt->second;
                break;
            }
        }
        cChar++;
    }

    if (foundPos >= 0 && foundPos < m_xSearchSet->n_children())
    {
        m_xSearchSet->select(foundPos);
        m_cSelectedChar = cChar;
    }
    else if (m_xSearchSet->n_children() > 0 && !m_aSearchItemList.empty())
    {
        m_xSearchSet->select(0);
        m_cSelectedChar = m_aSearchItemList.begin()->second;
    }
}

IMPL_LINK_NOARG(SvxCharacterMap, SearchFieldGetFocusHdl, weld::Widget&, void)
{
    m_xOKBtn->set_sensitive(false);
}

void SvxCharacterMap::clearSearchCharModel()
{
    m_xSearchSet->clear();
    m_aSearchItemList.clear();
}

IMPL_LINK_NOARG(SvxCharacterMap, SearchUpdateHdl, weld::Entry&, void)
{
    if (!m_xSearchText->get_text().isEmpty())
    {
        clearSearchCharModel();

        OUString aKeyword = m_xSearchText->get_text().trim().toAsciiLowerCase();
        OUString hex_code;
        if (std::u16string_view rest; aKeyword.startsWith("u+", &rest))
            if (auto n = o3tl::toInt32(rest, 16))
                hex_code = OUString::number(n, 16); // this removes leading zeroes

        toggleSearchView(true);

        sal_Int32 nIndex = 0;
        for (sal_UCS4 ucs4 = m_xFontCharMap->GetFirstChar(); ; ucs4 = m_xFontCharMap->GetNextChar(ucs4))
        {
            bool bAdded = false;
            UErrorCode errorCode = U_ZERO_ERROR;
            char buffer[100];
            u_charName(ucs4, U_UNICODE_CHAR_NAME, buffer, sizeof(buffer), &errorCode);

            if (U_SUCCESS(errorCode))
            {
                OUString sName = OUString::createFromAscii(buffer);
                if (!sName.isEmpty() && sName.toAsciiLowerCase().indexOf(aKeyword) >= 0)
                {
                    m_aSearchItemList[nIndex++] = ucs4;
                    bAdded = true;
                }
            }
            if (!bAdded && !hex_code.isEmpty())
            {
                OUString actual_number = OUString::number(ucs4, 16);
                if (actual_number.startsWith(hex_code))
                    m_aSearchItemList[nIndex++] = ucs4;
            }
            if (ucs4 == m_xFontCharMap->GetLastChar())
                break;
        }

        populateSearchCharModel();
    }
    else
    {
        toggleSearchView(false);
    }
}

IMPL_LINK(SvxCharacterMap, CharClickHdl, SvxCharView*, rView, void)
{
    rView->GrabFocus();

    SetCharFont(rView->GetFont());
    m_aShowChar.SetText(rView->GetText());
    m_aShowChar.SetFont(rView->GetFont());
    m_aShowChar.Invalidate();

    // Get the hexadecimal code
    OUString charValue = rView->GetText();
    sal_UCS4 cChar = charValue.iterateCodePoints(&o3tl::temporary(sal_Int32(1)), -1);
    OUString aHexText = OUString::number(cChar, 16).toAsciiUpperCase();

    // Get the decimal code
    OUString aDecimalText = OUString::number(cChar);

    auto& posMap = m_isSearchMode ? m_aSearchCharPos : m_aShowCharPos;
    auto it = posMap.find(aDecimalText);

    if (it != posMap.end())
    {
        sal_Int32 pos = it->second;

        if (!m_isSearchMode)
        {
            m_xShowSet->select(pos);
            m_cSelectedChar = cChar;
        }
        else
        {
            m_xSearchSet->select(pos);
            m_cSelectedChar = cChar;
        }
    }

    setFavButtonState(rView->GetText(), rView->GetFont().GetFamilyName());//check state

    m_xHexCodeText->set_text(aHexText);
    m_xDecimalCodeText->set_text(aDecimalText);
    setCharName(cChar);

    rView->Invalidate();
    m_xOKBtn->set_sensitive(true);
}

IMPL_LINK(SvxCharacterMap, CharViewInsertHdl, SvxCharView*, pView, void)
{
    CharClickHdl(pView);

    const bool bFromRecent = m_aCharmapContents.isRecentCharView(pView);
    insertCurrentCharacter();

    // inserting moves the character to the front of the recent list, so follow
    // it with the selection and the focus instead of leaving them on a tile
    // that now holds a different character
    if (bFromRecent)
        m_aCharmapContents.GrabFocusToFirstRecent();
}

IMPL_LINK(SvxCharacterMap, CharViewReturnHdl, SvxCharView*, pView, void)
{
    CharClickHdl(pView);
    InsertClickHdl(*m_xOKBtn);
}

void SvxCharacterMap::insertCurrentCharacter()
{
    const OUString sChar = m_aShowChar.GetText();
    if (sChar.isEmpty())
        return;

    insertCharToDoc(sChar);
    if (!m_xFrame.is())
        m_aCharmapContents.updateRecentCharacterList(sChar, m_aFont.GetFamilyName());
}

IMPL_LINK_NOARG(SvxCharacterMap, CharDoubleClickHdl, weld::IconView&, bool)
{
    insertCurrentCharacter();
    return true;
}

IMPL_LINK(SvxCharacterMap, CharKeyPressHdl, const KeyEvent&, rKEvt, bool)
{
    const vcl::KeyCode& rKey = rKEvt.GetKeyCode();
    if (rKey.GetModifier())
        return false;

    // Space inserts the selected character and leaves the dialog open, Return
    // hands over to the insert button, which inserts and closes
    if (rKey.GetCode() == KEY_SPACE)
    {
        insertCurrentCharacter();
        return true;
    }

    if (rKey.GetCode() == KEY_RETURN)
    {
        if (m_xOKBtn->get_sensitive())
            InsertClickHdl(*m_xOKBtn);
        return true;
    }

    return false;
}

IMPL_LINK(SvxCharacterMap, CharSelectHdl, weld::IconView&, rIconView, void)
{
    auto aSelectedId = rIconView.get_selected_id();
    if (!aSelectedId.isEmpty())
    {
        sal_UCS4 cChar = getCharacterFromId(aSelectedId);
        m_cSelectedChar = cChar;

        OUString aText(&cChar, 1);
        m_aShowChar.SetText(aText);
        m_aShowChar.SetFont(m_aFont);
        m_aShowChar.Invalidate();

        OUString aHexText = OUString::number(cChar, 16).toAsciiUpperCase();
        OUString aDecimalText = OUString::number(cChar);

        if (!m_xHexCodeText->get_text().equalsIgnoreAsciiCase(aHexText))
            m_xHexCodeText->set_text(aHexText);
        if (m_xDecimalCodeText->get_text() != aDecimalText)
            m_xDecimalCodeText->set_text(aDecimalText);

        setCharName(cChar);

        const Subset* pSubset = nullptr;
        if (m_pSubsetMap)
            pSubset = m_pSubsetMap->GetSubsetByUnicode(cChar);
        if (pSubset)
            m_xSubsetLB->set_active_text(pSubset->GetName());
        else
            m_xSubsetLB->set_active(-1);

        setFavButtonState(aText, m_aFont.GetFamilyName());
        m_xOKBtn->set_sensitive(true);
    }
}

IMPL_LINK(SvxCharacterMap, ShowCharMousePressHdl, const MouseEvent&, rMEvt, bool)
{
    if (!rMEvt.IsRight())
        return false;

    const Point& pPos = rMEvt.GetPosPixel();
    contextMenuHdl(*m_xShowSet, pPos, false);
    return true;
}

IMPL_LINK(SvxCharacterMap, SearchCharMousePressHdl, const MouseEvent&, rMEvt, bool)
{
    if (!rMEvt.IsRight())
        return false;

    const Point& pPos = rMEvt.GetPosPixel();
    contextMenuHdl(*m_xSearchSet, pPos, true);
    return true;
}

void SvxCharacterMap::contextMenuHdl(weld::IconView& rIconView, const Point& pPos, bool bSearchMode)
{
    for (int i = 0; i < rIconView.n_children(); i++)
    {
        const ::tools::Rectangle aRect = rIconView.get_rect(i);
        if (aRect.Contains(pPos))
        {
            rIconView.select(i);
            OUString sId = rIconView.get_selected_id();
            if (!sId.isEmpty())
                m_cSelectedChar = getCharacterFromId(sId);
            createContextMenu(pPos, bSearchMode);
            break;
        }
    }
}

void SvxCharacterMap::createContextMenu(const Point& rPos, bool bSearchMode)
{
    ::tools::Rectangle aRect(rPos, Size(1, 1));

    std::unique_ptr<weld::Builder> xBuilder(
        Application::CreateBuilder(bSearchMode ? m_xSearchSet.get() : m_xShowSet.get(),
                                  u"svx/ui/charsetmenu.ui"_ustr));
    std::unique_ptr<weld::Menu> xMenu(xBuilder->weld_menu(u"charsetmenu"_ustr));

    OUString sChar(&m_cSelectedChar, 1);
    bool bIsFavorite = m_aCharmapContents.isFavChar(sChar, m_aFont.GetFamilyName());

    if (bIsFavorite || m_aCharmapContents.FavCharListIsFull())
        xMenu->set_visible(u"add"_ustr, false);
    else
        xMenu->set_visible(u"remove"_ustr, false);

    OUString sCommand = xMenu->popup_at_rect(
        bSearchMode ? m_xSearchSet.get() : m_xShowSet.get(), aRect);

    contextMenuSelect(sCommand);
}

void SvxCharacterMap::contextMenuSelect(std::u16string_view rIdent)
{
    if (rIdent.empty())
        return;

    if (rIdent == u"copy")
    {
        OUString sChar(&m_cSelectedChar, 1);
        copyToClipboard(sChar);
    }
    else if (rIdent == u"insert")
    {
        insertCharToDoc(OUString(&m_cSelectedChar, 1));
    }
    else if (rIdent == u"add" || rIdent == u"remove")
    {
        OUString sChar(&m_cSelectedChar, 1);
        modifyFavCharacterList(sChar, m_aFont.GetFamilyName());
        setFavButtonState(sChar, m_aFont.GetFamilyName());
        m_aCharmapContents.updateFavCharControl();
    }
}

void SvxCharacterMap::copyToClipboard(const OUString& rText)
{
    cpo::uno::Reference<css::datatransfer::clipboard::XClipboard> xClipboard =
        css::datatransfer::clipboard::SystemClipboard::create(
            comphelper::getProcessComponentContext());

    if (xClipboard.is())
    {
        vcl::unohelper::TextDataObject::CopyStringTo(rText, xClipboard);
    }
}

OUString SvxCharacterMap::getCharacterNameFromId(std::u16string_view sId)
{
    OUString aStr(sId);

    if (aStr.isEmpty())
        return OUString();

    sal_UCS4 cChar = getCharacterFromId(aStr);

    UErrorCode errorCode = U_ZERO_ERROR;
    char buffer[100];
    u_charName(cChar, U_UNICODE_CHAR_NAME, buffer, sizeof(buffer), &errorCode);

    if (U_SUCCESS(errorCode) && buffer[0] != '\0')
    {
        return OUString::createFromAscii(buffer);
    }

    // A code point without a formal Unicode name (control characters and
    // similar) takes the extended name, for example "<control-0000>", and
    // failing that its "U+" code point value, so every grid cell still has a
    // non-empty accessible name.
    errorCode = U_ZERO_ERROR;
    u_charName(cChar, U_EXTENDED_CHAR_NAME, buffer, sizeof(buffer), &errorCode);
    if (U_SUCCESS(errorCode) && buffer[0] != '\0')
    {
        return OUString::createFromAscii(buffer);
    }

    return "U+" + OUString::number(cChar, 16).toAsciiUpperCase();
}

IMPL_LINK(SvxCharacterMap, ShowCharQueryTooltipHdl, const weld::TreeIter&, iter, OUString)
{
    return getCharacterNameFromId(m_xShowSet->get_id(iter));
}

IMPL_LINK(SvxCharacterMap, SearchCharQueryTooltipHdl, const weld::TreeIter&, iter, OUString)
{
    return getCharacterNameFromId(m_xSearchSet->get_id(iter));
}

IMPL_LINK_NOARG(SvxCharacterMap, InsertClickHdl, weld::Button&, void)
{
    insertCurrentCharacter();
    m_xDialog->response(RET_OK);
}

IMPL_LINK_NOARG(SvxCharacterMap, FavSelectHdl, weld::Button&, void)
{
    modifyFavCharacterList(m_aShowChar.GetText(), m_aShowChar.GetFont().GetFamilyName());

    if (m_xFavouritesBtn->get_label().match(SvxResId(RID_SVXSTR_ADD_FAVORITES)))
    {
        setFavButtonState(m_aShowChar.GetText(), m_aShowChar.GetFont().GetFamilyName());
    }
    else
    {
        m_xFavouritesBtn->set_label(SvxResId(RID_SVXSTR_ADD_FAVORITES));
        m_xFavouritesBtn->set_sensitive(false);
    }

    m_aCharmapContents.updateFavCharControl();
}

void SvxCharacterMap::modifyFavCharacterList(const OUString& sChar, const OUString& sFont)
{
    if (m_aCharmapContents.isFavChar(sChar, sFont))
    {
        m_aCharmapContents.deleteFavCharacterFromList(sChar, sFont);
    }
    else
    {
        m_aCharmapContents.updateFavCharacterList(sChar, sFont);
    }

    rerenderCharacter(sChar, sFont);
}

IMPL_LINK(SvxCharacterMap, UpdateFavHdl, SfxCharmapContainer::CharChange*, pChange, void)
{
    if (!pChange)
    {
        m_aCharmapContents.loadFavCharacterList();
        return;
    }

    rerenderCharacter(pChange->sChar, pChange->sFont);

    if (pChange->bRemoved)
        setFavButtonState(pChange->sChar, pChange->sFont);
}

IMPL_LINK(SvxCharacterMap, UpdateRecentHdl, SfxCharmapContainer::CharChange*, pChange, void)
{
    if (!pChange)
    {
        m_aCharmapContents.loadRecentCharacterList();
        return;
    }

    rerenderCharacter(pChange->sChar, pChange->sFont);
}

void SvxCharacterMap::rerenderCharacter(std::u16string_view sChar, std::u16string_view sFont)
{
    OUString favChar(sChar.data(), sChar.size());
    OUString favCharFont(sFont.data(), sFont.size());

    if (favCharFont != m_aFont.GetFamilyName())
        return;

    sal_UCS4 cChar = favChar.iterateCodePoints(&o3tl::temporary(sal_Int32(0)));
    OUString sId = OUString::number(cChar);

    auto& posMap = m_isSearchMode ? m_aSearchCharPos : m_aShowCharPos;
    auto it = posMap.find(sId);

    if (it != posMap.end())
    {
        sal_Int32 pos = it->second;
        auto pVDev = generateCharGraphic(cChar);

        if (!m_isSearchMode)
            m_xShowSet->set_image(pos, *pVDev);
        else
            m_xSearchSet->set_image(pos, *pVDev);
    }
}

void SvxCharacterMap::selectCharByCode(Radix radix)
{
    OUString aCodeString;
    switch(radix)
    {
        case Radix::decimal:
            aCodeString = m_xDecimalCodeText->get_text();
            break;
        case Radix::hexadecimal:
            aCodeString = m_xHexCodeText->get_text();
            break;
    }
    // Convert the code back to a character using the appropriate radix
    sal_UCS4 cChar = aCodeString.toUInt32(static_cast<sal_Int16>(radix));
    // Use FontCharMap::HasChar(sal_UCS4 cChar) to see if the desired character is in the font
    if (m_xFontCharMap->HasChar(cChar))
        // Select the corresponding character
        SetChar(cChar);
    else {
        m_xCharName->set_label(SvxResId(RID_SVXSTR_MISSING_CHAR));
        m_aShowChar.SetText(u" "_ustr);
        switch(radix)
        {
            case Radix::decimal:
                m_xHexCodeText->set_text(OUString::number(cChar, 16));
                break;
            case Radix::hexadecimal:
                m_xDecimalCodeText->set_text(OUString::number(cChar));
                break;
        }
    }
}

SvxCharacterMap::~SvxCharacterMap()
{
    if (m_nShowRenderIdleEvent)
        Application::RemoveUserEvent(m_nShowRenderIdleEvent);
    if (m_nSearchRenderIdleEvent)
        Application::RemoveUserEvent(m_nSearchRenderIdleEvent);
}

IMPL_LINK_NOARG(SvxCharacterMap, DecimalCodeChangeHdl, weld::Entry&, void)
{
    selectCharByCode(Radix::decimal);
}

IMPL_LINK_NOARG(SvxCharacterMap, HexCodeChangeHdl, weld::Entry&, void)
{
    selectCharByCode(Radix::hexadecimal);
}

// class SvxShowText =====================================================
SvxShowText::SvxShowText(const VclPtr<VirtualDevice>& rVirDev)
    : m_xVirDev(rVirDev)
    , mnY(0)
    , mbCenter(false)
{
}

void SvxShowText::SetDrawingArea(weld::DrawingArea* pDrawingArea)
{
    CustomWidgetController::SetDrawingArea(pDrawingArea);
    vcl::Font aFont = m_xVirDev->GetFont();
    Size aFontSize(aFont.GetFontSize().Width() * 5, aFont.GetFontSize().Height() * 5);
    aFont.SetFontSize(aFontSize);
    auto popIt = m_xVirDev->ScopedPush(PUSH_ALLFONT);
    m_xVirDev->SetFont(aFont);
    pDrawingArea->set_size_request(m_xVirDev->approximate_digit_width() + 2 * 12,
                                   m_xVirDev->LogicToPixel(aFontSize).Height() * 2);
}

void SvxShowText::Paint(vcl::RenderContext& rRenderContext, const tools::Rectangle&)
{
    rRenderContext.SetFont(m_aFont);

    Color aTextCol = rRenderContext.GetTextColor();
    Color aFillCol = rRenderContext.GetFillColor();
    Color aLineCol = rRenderContext.GetLineColor();

    const StyleSettings& rStyleSettings = Application::GetSettings().GetStyleSettings();
    const Color aWindowTextColor(rStyleSettings.GetDialogTextColor());
    const Color aWindowColor(rStyleSettings.GetWindowColor());
    const Color aShadowColor(rStyleSettings.GetShadowColor());
    rRenderContext.SetTextColor(aWindowTextColor);
    rRenderContext.SetFillColor(aWindowColor);

    const OUString aText = GetText();

    Size aSize(GetOutputSizePixel());
    tools::Long nAvailWidth = aSize.Width();
    tools::Long nWinHeight = aSize.Height();

    bool bGotBoundary = true;
    bool bShrankFont = false;
    vcl::Font aOrigFont(rRenderContext.GetFont());
    Size aFontSize(aOrigFont.GetFontSize());
    ::tools::Rectangle aBoundRect;

    for (tools::Long nFontHeight = aFontSize.Height(); nFontHeight > 0; nFontHeight -= 5)
    {
        if (!rRenderContext.GetTextBoundRect( aBoundRect, aText ) || aBoundRect.IsEmpty())
        {
            bGotBoundary = false;
            break;
        }
        if (!mbCenter)
            break;
        //only shrink in the single glyph large view mode
        tools::Long nTextWidth = aBoundRect.GetWidth();
        if (nAvailWidth > nTextWidth)
            break;
        vcl::Font aFont(aOrigFont);
        aFontSize.setHeight( nFontHeight );
        aFont.SetFontSize(aFontSize);
        rRenderContext.SetFont(aFont);
        mnY = (nWinHeight - rRenderContext.GetTextHeight()) / 2;
        bShrankFont = true;
    }

    Point aPoint(2, mnY);
    // adjust position using ink boundary if possible
    if (!bGotBoundary)
        aPoint.setX( (aSize.Width() - rRenderContext.GetTextWidth(aText)) / 2 );
    else
    {
        // adjust position before it gets out of bounds
        aBoundRect += aPoint;

        // shift back vertically if needed
        int nYLDelta = aBoundRect.Top();
        int nYHDelta = aSize.Height() - aBoundRect.Bottom();
        if ( nYLDelta <= 0 )
            aPoint.AdjustY( -(nYLDelta - 1) );
        else if ( nYHDelta <= 0 )
            aPoint.AdjustY(nYHDelta - 1 );

        if (mbCenter)
        {
            // move glyph to middle of cell
            aPoint.setX( -aBoundRect.Left() + (aSize.Width() - aBoundRect.GetWidth()) / 2 );
        }
        else
        {
            // shift back horizontally if needed
            int nXLDelta = aBoundRect.Left();
            int nXHDelta = aSize.Width() - aBoundRect.Right();
            if ( nXLDelta <= 0 )
                aPoint.AdjustX( -(nXLDelta - 1) );
            else if ( nXHDelta <= 0 )
                aPoint.AdjustX(nXHDelta - 1 );
        }
    }

    rRenderContext.SetLineColor(aShadowColor);
    rRenderContext.DrawRect(tools::Rectangle(Point(0, 0), aSize));
    rRenderContext.DrawText(aPoint, aText);
    rRenderContext.SetTextColor(aTextCol);
    rRenderContext.SetFillColor(aFillCol);
    rRenderContext.SetLineColor(aLineCol);
    if (bShrankFont)
        rRenderContext.SetFont(aOrigFont);
}

void SvxShowText::SetFont( const vcl::Font& rFont )
{
    tools::Long nWinHeight = GetOutputSizePixel().Height();

    m_aFont = rFont;
    m_aFont.SetWeight(WEIGHT_NORMAL);
    m_aFont.SetAlignment(ALIGN_TOP);
    m_aFont.SetFontSize(m_xVirDev->PixelToLogic(Size(0, nWinHeight / 2)));
    m_aFont.SetTransparent(true);

    m_xVirDev->Push(PUSH_ALLFONT);
    m_xVirDev->SetFont(m_aFont);
    mnY = (nWinHeight - m_xVirDev->GetTextHeight()) / 2;
    m_xVirDev->Pop();

    Invalidate();
}

void SvxShowText::Resize()
{
    SetFont(GetFont()); //force recalculation of size
}

void SvxShowText::SetText(const OUString& rText)
{
    m_sText = rText;
    Invalidate();
}

/* vim:set shiftwidth=4 softtabstop=4 expandtab: */
