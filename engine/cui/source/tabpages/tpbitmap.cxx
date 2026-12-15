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
#include <stdlib.h>
#include <o3tl/untaint.hxx>
#include <tools/urlobj.hxx>
#include <svx/drawitem.hxx>
#include <svx/xbtmpit.hxx>
#include <svx/svxids.hrc>
#include <strings.hrc>
#include <svx/xfillit0.hxx>
#include <svx/xtable.hxx>
#include <svx/xflbmsxy.hxx>
#include <svx/xflbmtit.hxx>
#include <svx/xflbstit.hxx>
#include <svx/xflbmsli.hxx>
#include <svx/xflbmpit.hxx>
#include <svx/xflboxy.hxx>
#include <svx/xflbtoxy.hxx>
#include <cuitabarea.hxx>
#include <dialmgr.hxx>
#include <svx/dlgutil.hxx>
#include <svl/intitem.hxx>
#include <sfx2/bindings.hxx>
#include <sfx2/objsh.hxx>
#include <sfx2/cokitfilepicker.hxx>
#include <sfx2/opengrf.hxx>
#include <sfx2/viewfrm.hxx>
#include <vcl/graphicfilter.hxx>
#include <vcl/image.hxx>
#include <vcl/svapp.hxx>
#include <vcl/weld.hxx>
#include <svx/svxdlg.hxx>
#include <sfx2/viewsh.hxx>
#include <sfx2/dialoghelper.hxx>
#include <sal/log.hxx>
#include <comphelper/kit.hxx>
#include <svtools/unitconv.hxx>
#include <tools/debug.hxx>
#include <unotools/pathoptions.hxx>

#include <unordered_set>

using namespace com::sun::star;

namespace {

enum BitmapStyle
{
    CUSTOM,
    TILED,
    STRETCHED
};

enum TileOffset
{
    ROW,
    COLUMN
};

// The graphics of the images in the installation's palette, the first folder of the palette path.
const std::unordered_set<OString>& GetShippedBitmapIds()
{
    static const std::unordered_set<OString> aIds = [] {
        std::unordered_set<OString> aResult;
        XBitmapListRef xShipped = XPropertyList::AsBitmapList(XPropertyList::CreatePropertyList(
            XPropertyListType::Bitmap, SvtPathOptions().GetPalettePath().getToken(0, ';'),
            u""_ustr));
        if (xShipped.is() && xShipped->Load())
        {
            for (tools::Long i = 0; i < xShipped->Count(); ++i)
                aResult.insert(xShipped->GetBitmap(i)->GetGraphicObject().GetUniqueID());
        }
        return aResult;
    }();
    return aIds;
}

}

SvxBitmapTabPage::SvxBitmapTabPage(weld::Container* pPage, weld::DialogController* pController, const SfxItemSet& rInAttrs)
    : SfxTabPage(pPage, pController, u"cui/ui/imagetabpage.ui"_ustr, u"ImageTabPage"_ustr, &rInAttrs)
    , m_rOutAttrs(rInAttrs)
    , m_nBitmapListState(ChangeType::NONE)
    , m_fObjectWidth(0.0)
    , m_fObjectHeight(0.0)
    , m_bLogicalSize(false)
    , m_aFillAttributeSet(rInAttrs.getPool(), WhichRangesContainer(XATTR_FILL_FIRST, XATTR_FILL_LAST))
    , mpView(nullptr)
    , aIconSize(60, 64)
    , m_xBitmapLB(m_xBuilder->weld_icon_view(u"image_iconview"_ustr))
    , m_xBitmapStyleLB(m_xBuilder->weld_combo_box(u"imagestyle"_ustr))
    , m_xSizeBox(m_xBuilder->weld_container(u"sizebox"_ustr))
    , m_xTsbScale(m_xBuilder->weld_check_button(u"scaletsb"_ustr))
    , m_xBitmapWidth(m_xBuilder->weld_metric_spin_button(u"width"_ustr, FieldUnit::PERCENT))
    , m_xBitmapHeight(m_xBuilder->weld_metric_spin_button(u"height"_ustr, FieldUnit::PERCENT))
    , m_xPositionBox(m_xBuilder->weld_container(u"posbox"_ustr))
    , m_xPositionLB(m_xBuilder->weld_combo_box(u"positionlb"_ustr))
    , m_xPositionOffBox(m_xBuilder->weld_container(u"posoffbox"_ustr))
    , m_xPositionOffX(m_xBuilder->weld_metric_spin_button(u"posoffx"_ustr, FieldUnit::PERCENT))
    , m_xPositionOffY(m_xBuilder->weld_metric_spin_button(u"posoffy"_ustr, FieldUnit::PERCENT))
    , m_xTileOffBox(m_xBuilder->weld_container(u"tileoffbox"_ustr))
    , m_xTileOffLB(m_xBuilder->weld_combo_box(u"tileofflb"_ustr))
    , m_xTileOffset(m_xBuilder->weld_metric_spin_button(u"tileoffmtr"_ustr, FieldUnit::PERCENT))
    , m_xBtnImport(m_xBuilder->weld_button(u"BTN_IMPORT"_ustr))
    , m_xCtlBitmapPreview(new weld::CustomWeld(*m_xBuilder, u"CTL_IMAGE_PREVIEW"_ustr, m_aCtlBitmapPreview))
    , m_xAlive(std::make_shared<bool>(true))
{
    // setting the output device
    m_aFillAttributeSet.Put( XFillStyleItem(drawing::FillStyle_BITMAP) );
    m_aFillAttributeSet.Put( XFillBitmapItem(OUString(), Graphic()) );
    m_aCtlBitmapPreview.SetAttributes(m_aFillAttributeSet);

    m_xBitmapLB->connect_selection_changed(LINK(this, SvxBitmapTabPage, ModifyBitmapHdl));
    m_xBitmapLB->connect_mouse_press(LINK(this, SvxBitmapTabPage, MousePressHdl));
    m_xBitmapLB->connect_key_press(LINK(this, SvxBitmapTabPage, KeyPressHdl));
    m_xBitmapLB->connect_query_tooltip(LINK(this, SvxBitmapTabPage, QueryTooltipHdl));

    m_xBitmapStyleLB->connect_changed( LINK(this, SvxBitmapTabPage, ModifyBitmapStyleHdl) );
    Link<weld::MetricSpinButton&, void> aLink1( LINK(this, SvxBitmapTabPage, ModifyBitmapSizeHdl) );
    m_xBitmapWidth->connect_value_changed( aLink1 );
    m_xBitmapHeight->connect_value_changed( aLink1 );
    m_xTsbScale->connect_toggled(LINK(this, SvxBitmapTabPage, ClickScaleHdl));
    m_xPositionLB->connect_changed( LINK( this, SvxBitmapTabPage, ModifyBitmapPositionHdl ) );
    Link<weld::MetricSpinButton&, void> aLink( LINK( this, SvxBitmapTabPage, ModifyPositionOffsetHdl ) );
    m_xPositionOffX->connect_value_changed(aLink);
    m_xPositionOffY->connect_value_changed(aLink);
    m_xTileOffset->connect_value_changed( LINK( this, SvxBitmapTabPage, ModifyTileOffsetHdl ) );
    m_xBtnImport->connect_clicked( LINK(this, SvxBitmapTabPage, ClickImportHdl) );
    if (comphelper::COKit::isActive())
    {
        if (sfx2::COKitFilePicker::isAvailable())
            m_xBtnImport->set_label(CuiResId(RID_CUISTR_ADD_IMAGE));
        else
            m_xBtnImport->hide();
    }

    // Calculate size of display boxes
    Size aSize = getDrawPreviewOptimalSize(m_aCtlBitmapPreview.GetDrawingArea()->get_ref_device());
    m_xCtlBitmapPreview->set_size_request(aSize.Width(), aSize.Height());

    SfxItemPool* pPool = m_aFillAttributeSet.GetPool();
    mePoolUnit = pPool->GetMetric( XATTR_FILLBMP_SIZEX );
    meFieldUnit = GetModuleFieldUnit( rInAttrs );
    SetFieldUnit( *m_xBitmapWidth, meFieldUnit, true );
    SetFieldUnit( *m_xBitmapHeight, meFieldUnit, true );

    SfxViewShell* pViewShell = SfxViewShell::Current();
    if( pViewShell )
        mpView = pViewShell->GetDrawView();
    DBG_ASSERT( mpView, "no valid view (!)" );
}

SvxBitmapTabPage::~SvxBitmapTabPage()
{
    *m_xAlive = false;
    if (m_pMenuSelectEvent)
        Application::RemoveUserEvent(m_pMenuSelectEvent);
    m_xMenu.reset();
    m_xMenuBuilder.reset();
    m_xBitmapLB.reset();
    m_xCtlBitmapPreview.reset();

    if (m_nBitmapListState & ChangeType::MODIFIED)
    {
        m_pBitmapList->SetPath(AreaTabHelper::GetPalettePath());
        m_pBitmapList->Save();

        // ToolBoxControls are informed:
        SfxObjectShell* pShell = SfxObjectShell::Current();
        if (pShell)
            pShell->PutItem(SvxBitmapListItem(m_pBitmapList, SID_BITMAP_LIST));
    }
}

void SvxBitmapTabPage::Construct()
{
    FillPresetListBox();
}

void SvxBitmapTabPage::FillPresetListBox()
{
    m_xBitmapLB->clear();

    m_xBitmapLB->freeze();
    for (tools::Long nId = 0; nId < m_pBitmapList->Count(); nId++)
    {
        const XBitmapEntry* pEntry = m_pBitmapList->GetBitmap(nId);

        OUString sId = OUString::number(nId);
        Bitmap aBitmap = m_pBitmapList->GetBitmapForPreview(nId, aIconSize);
        auto aVDev = GetVirtualDevice(aBitmap);
        Bitmap aBmp = aVDev->GetBitmap(Point(), aVDev->GetOutputSizePixel());
        OUString sImageName = pEntry->GetName();

        if (!m_xBitmapLB->get_id(nId).isEmpty())
        {
            m_xBitmapLB->set_image(nId, *aVDev);
            m_xBitmapLB->set_id(nId, sId);
            m_xBitmapLB->set_text(nId, sImageName);
        }
        else
        {
            m_xBitmapLB->insert(-1, &sImageName, &sId, &aBmp, nullptr);
        }
    }

    m_xBitmapLB->thaw();

    m_aShownNames.clear();
    for (tools::Long nId = 0; nId < m_pBitmapList->Count(); nId++)
        m_aShownNames.push_back(m_pBitmapList->GetBitmap(nId)->GetName());
}

bool SvxBitmapTabPage::RefillStaleGrid()
{
    // The list belongs to the document, so another view can change it while this page is open.
    const tools::Long nCount = m_pBitmapList->Count();
    bool bStale = static_cast<tools::Long>(m_aShownNames.size()) != nCount;
    for (tools::Long i = 0; i < nCount && !bStale; ++i)
        bStale = m_aShownNames[i] != m_pBitmapList->GetBitmap(i)->GetName();
    if (!bStale)
        return false;

    FillPresetListBox();
    if (nCount > 0)
        m_xBitmapLB->select(GetAppliedBitmapPos());
    return true;
}

sal_Int32 SvxBitmapTabPage::GetAppliedBitmapPos()
{
    const XFillStyleItem* pFillStyleItem = m_rOutAttrs.GetItemIfSet(GetWhich(XATTR_FILLSTYLE));
    if (pFillStyleItem && pFillStyleItem->GetValue() == drawing::FillStyle_BITMAP)
    {
        const XFillBitmapItem* pBitmapItem
            = m_rOutAttrs.GetItemIfSet(GetWhich(XATTR_FILLBITMAP));
        if (pBitmapItem && !pBitmapItem->isPattern())
        {
            const sal_Int32 nPos = SearchBitmapList(pBitmapItem->GetGraphicObject());
            if (nPos != -1)
                return nPos;
        }
    }
    return 0;
}

void SvxBitmapTabPage::ActivatePage( const SfxItemSet& rSet )
{
    const XFillBitmapItem& aItem( rSet.Get(XATTR_FILLBITMAP) );

    sal_Int32 nPos( 0 );
    if ( !aItem.isPattern() )
    {
        const GraphicObject& aGraphicObj = aItem.GetGraphicObject();
        if (aGraphicObj.GetType() != GraphicType::Bitmap)
            return;

        nPos = SearchBitmapList(aGraphicObj);
        if (nPos == -1)
            nPos = AddBitmap(aGraphicObj, aItem.GetName(), /*OnlyForThisDocument=*/true);
    }
    else
    {
        m_xBitmapWidth->set_value( 100, FieldUnit::NONE );
        m_xBitmapHeight->set_value( 100, FieldUnit::NONE );
        const_cast<SfxItemSet&>(rSet).Put( XFillBmpSizeXItem( GetCoreValue( *m_xBitmapWidth, mePoolUnit ) ) );
        const_cast<SfxItemSet&>(rSet).Put( XFillBmpSizeYItem( GetCoreValue( *m_xBitmapHeight, mePoolUnit ) ) );
    }

    OUString sId = m_xBitmapLB->get_id( static_cast<size_t>( nPos ) );
    sal_uInt32 nId = !sId.isEmpty() ? sId.toInt32() : 0;
    m_xBitmapLB->select( nId );
}

DeactivateRC SvxBitmapTabPage::DeactivatePage( SfxItemSet* _pSet )
{
    if( _pSet )
        FillItemSet( _pSet );

    return DeactivateRC::LeavePage;
}


bool SvxBitmapTabPage::FillItemSet( SfxItemSet* rAttrs )
{
    rAttrs->Put(XFillStyleItem(drawing::FillStyle_BITMAP));
    RefillStaleGrid();
    OUString sId = m_xBitmapLB->get_selected_id();
    sal_Int32 nPos = !sId.isEmpty() ? sId.toInt32() : -1;
    if (const XBitmapEntry* pXBitmapEntry = nPos != -1 ? m_pBitmapList->GetBitmap(nPos) : nullptr)
    {
        const OUString aString(pXBitmapEntry->GetName());
        rAttrs->Put(XFillBitmapItem(aString, pXBitmapEntry->GetGraphicObject()));
    }

    BitmapStyle eStylePos = static_cast<BitmapStyle>(m_xBitmapStyleLB->get_active());
    bool bIsStretched( eStylePos == STRETCHED );
    bool bIsTiled( eStylePos == TILED );

    rAttrs->Put( XFillBmpTileItem(bIsTiled) );
    rAttrs->Put( XFillBmpStretchItem(bIsStretched) );

    if(!bIsStretched)
    {
        Size aSetBitmapSize;
        switch(eStylePos)
        {
            case CUSTOM:
            case TILED:
            {
                sal_Int64 nWidthPercent = m_xBitmapWidth->get_value(FieldUnit::NONE);
                sal_Int64 nHeightPercent = m_xBitmapHeight->get_value(FieldUnit::NONE);
                if (m_xTsbScale->get_sensitive() && m_xTsbScale->get_state() == TRISTATE_TRUE)
                {
                    aSetBitmapSize.setWidth(o3tl::saturating_toggle_sign(nWidthPercent));
                    aSetBitmapSize.setHeight(o3tl::saturating_toggle_sign(nHeightPercent));
                }
                else if (!m_bLogicalSize)
                {
                    aSetBitmapSize.setWidth( GetCoreValue(*m_xBitmapWidth, mePoolUnit) );
                    aSetBitmapSize.setHeight( GetCoreValue(*m_xBitmapHeight, mePoolUnit) );
                }
                else
                {
                    rAttrs->Put( XFillBmpSizeLogItem(true) );
                    aSetBitmapSize.setWidth( 0 );
                    aSetBitmapSize.setHeight( 0 );
                }

                break;
            }
            default:
                break;
        }

        rAttrs->Put( XFillBmpSizeXItem( aSetBitmapSize.Width() ) );
        rAttrs->Put( XFillBmpSizeYItem( aSetBitmapSize.Height() ) );
    }

    if (m_xPositionLB->get_sensitive())
        rAttrs->Put( XFillBmpPosItem( static_cast<RectPoint>( m_xPositionLB->get_active() ) ) );
    if (m_xPositionOffX->get_sensitive())
        rAttrs->Put( XFillBmpPosOffsetXItem(m_xPositionOffX->get_value(FieldUnit::PERCENT)));
    if (m_xPositionOffY->get_sensitive())
        rAttrs->Put( XFillBmpPosOffsetYItem(m_xPositionOffY->get_value(FieldUnit::PERCENT)));
    if (m_xTileOffBox->get_sensitive())
    {
        TileOffset eValue = static_cast<TileOffset>(m_xTileOffLB->get_active());
        sal_uInt16 nOffsetValue = static_cast<sal_uInt16>(m_xTileOffset->get_value(FieldUnit::PERCENT));
        sal_uInt16 nRowOff = (eValue == ROW) ? nOffsetValue : 0;
        sal_uInt16 nColOff = (eValue == COLUMN) ? nOffsetValue : 0;
        rAttrs->Put( XFillBmpTileOffsetXItem(nRowOff) );
        rAttrs->Put( XFillBmpTileOffsetYItem(nColOff) );
    }
    return true;
}


void SvxBitmapTabPage::Reset( const SfxItemSet* rAttrs )
{
    double transfWidth = 0.0;
    double transfHeight = 0.0;
    double fUIScale  = 1.0;
    if (mpView)
    {
        double fModelUIScale = mpView->GetModel().GetUIScale();
        if (fModelUIScale == 0)
            SAL_WARN("cui.tabpages", "zero UIScale");
        else
            fUIScale = fModelUIScale;

        if (mpView->GetMarkedObjectList().GetMarkCount() != 0)
        {
            SfxItemSet rGeoAttr(mpView->GetGeoAttrFromMarked());
            transfWidth = static_cast<double>(GetItem( rGeoAttr, SID_ATTR_TRANSFORM_WIDTH )->GetValue());
            transfHeight= static_cast<double>(GetItem( rGeoAttr, SID_ATTR_TRANSFORM_HEIGHT )->GetValue());
        }
    }
    m_fObjectWidth = std::max( transfWidth, 1.0 );
    m_fObjectHeight = std::max( transfHeight, 1.0 );
    double fTmpWidth((OutputDevice::LogicToLogic(static_cast<sal_Int32>(m_fObjectWidth), mePoolUnit, MapUnit::Map100thMM )) / fUIScale);
    m_fObjectWidth = fTmpWidth;

    double fTmpHeight((OutputDevice::LogicToLogic(static_cast<sal_Int32>(m_fObjectHeight), mePoolUnit, MapUnit::Map100thMM )) / fUIScale);
    m_fObjectHeight = fTmpHeight;

    const XFillBitmapItem& aItem( rAttrs->Get(XATTR_FILLBITMAP) );

    if(!aItem.isPattern())
    {
        m_aFillAttributeSet.Put( aItem );
        m_aCtlBitmapPreview.SetAttributes(m_aFillAttributeSet);
        m_aCtlBitmapPreview.Invalidate();
    }
    else
        m_xCtlBitmapPreview->set_sensitive(false);

    std::unique_ptr<GraphicObject> pGraphicObject;
    pGraphicObject.reset( new GraphicObject(aItem.GetGraphicObject()) );

    Bitmap aBmp(pGraphicObject->GetGraphic().GetBitmap());
    Size aTempBitmapSize = aBmp.GetSizePixel();
    rBitmapSize = Application::GetDefaultDevice()->PixelToLogic(aTempBitmapSize, MapMode(MapUnit::Map100thMM));
    CalculateBitmapPresetSize();

    bool bTiled = false; bool bStretched = false;
    if(rAttrs->GetItemState( XATTR_FILLBMP_TILE ) != SfxItemState::INVALID)
        bTiled = rAttrs->Get( XATTR_FILLBMP_TILE ).GetValue();
    if(rAttrs->GetItemState( XATTR_FILLBMP_STRETCH ) != SfxItemState::INVALID)
        bStretched = rAttrs->Get( XATTR_FILLBMP_STRETCH ).GetValue();

    if (bTiled)
        m_xBitmapStyleLB->set_active(static_cast<sal_Int32>(TILED));
    else if (bStretched)
        m_xBitmapStyleLB->set_active(static_cast<sal_Int32>(STRETCHED));
    else
        m_xBitmapStyleLB->set_active(static_cast<sal_Int32>(CUSTOM));

    tools::Long nWidth = 0;
    tools::Long nHeight = 0;

    if(rAttrs->GetItemState(XATTR_FILLBMP_SIZELOG) != SfxItemState::INVALID)
    {
        if (rAttrs->Get( XATTR_FILLBMP_SIZELOG ).GetValue())
            m_xTsbScale->set_state(TRISTATE_FALSE);
        else
            m_xTsbScale->set_state(TRISTATE_TRUE);
    }
    else
        m_xTsbScale->set_state(TRISTATE_INDET);

    TriState eRelative = TRISTATE_FALSE;
    if(rAttrs->GetItemState(XATTR_FILLBMP_SIZEX) != SfxItemState::INVALID)
    {
        nWidth = static_cast<const XFillBmpSizeXItem&>( rAttrs->Get( XATTR_FILLBMP_SIZEX ) ).GetValue();
        if(nWidth == 0)
            nWidth = rBitmapSize.Width();
        else if(nWidth < 0)
        {
            m_bLogicalSize = true;
            eRelative = TRISTATE_TRUE;
            nWidth = std::abs(nWidth);
        }
    }

    if(rAttrs->GetItemState( XATTR_FILLBMP_SIZEY ) != SfxItemState::INVALID)
    {
        nHeight = rAttrs->Get( XATTR_FILLBMP_SIZEY ).GetValue();
        if(nHeight == 0)
            nHeight = rBitmapSize.Height();
        else if(nHeight < 0)
        {
            m_bLogicalSize = true;
            eRelative = TRISTATE_TRUE;
            nHeight = std::abs(nHeight);
        }
    }
    m_xTsbScale->set_state(eRelative);
    ClickScaleHdl(*m_xTsbScale);


    if(!rBitmapSize.IsEmpty())
    {
        if (eRelative == TRISTATE_TRUE)
        {
            m_xBitmapWidth->set_value(nWidth, FieldUnit::NONE);
            m_xBitmapHeight->set_value(nHeight, FieldUnit::NONE);
        }
        else
        {
            SetMetricValue(*m_xBitmapWidth, nWidth, mePoolUnit);
            SetMetricValue(*m_xBitmapHeight, nHeight, mePoolUnit);
        }
    }

    if( rAttrs->GetItemState( XATTR_FILLBMP_POS ) != SfxItemState::INVALID )
    {
        RectPoint eValue = rAttrs->Get( XATTR_FILLBMP_POS ).GetValue();
        m_xPositionLB->set_active( static_cast< sal_Int32 >(eValue) );
    }

    if( rAttrs->GetItemState( XATTR_FILLBMP_POSOFFSETX ) != SfxItemState::INVALID )
    {
        sal_Int32 nValue = rAttrs->Get( XATTR_FILLBMP_POSOFFSETX ).GetValue();
        m_xPositionOffX->set_value(nValue, FieldUnit::PERCENT);
    }
    else
        m_xPositionOffX->set_text(u""_ustr);

    if( rAttrs->GetItemState( XATTR_FILLBMP_POSOFFSETY ) != SfxItemState::INVALID )
    {
        sal_Int32 nValue = rAttrs->Get( XATTR_FILLBMP_POSOFFSETY ).GetValue();
        m_xPositionOffY->set_value(nValue, FieldUnit::PERCENT);
    }
    else
        m_xPositionOffY->set_text(u""_ustr);

    if( rAttrs->GetItemState( XATTR_FILLBMP_TILEOFFSETX ) != SfxItemState::INVALID)
    {
        sal_Int32 nValue = rAttrs->Get( XATTR_FILLBMP_TILEOFFSETX ).GetValue();
        if(nValue > 0)
        {
            m_xTileOffLB->set_active(static_cast<sal_Int32>(ROW));
            m_xTileOffset->set_value(nValue, FieldUnit::PERCENT);
        }
    }

    if( rAttrs->GetItemState( XATTR_FILLBMP_TILEOFFSETY ) != SfxItemState::INVALID )
    {
        sal_Int32 nValue = rAttrs->Get( XATTR_FILLBMP_TILEOFFSETY ).GetValue();
        if(nValue > 0)
        {
            m_xTileOffLB->set_active(static_cast<sal_Int32>(COLUMN));
            m_xTileOffset->set_value(nValue, FieldUnit::PERCENT);
        }
    }

    ClickBitmapHdl_Impl();
}

std::unique_ptr<SfxTabPage> SvxBitmapTabPage::Create(weld::Container* pPage, weld::DialogController* pController, const SfxItemSet* rAttrs)
{
    return std::make_unique<SvxBitmapTabPage>(pPage, pController, *rAttrs);
}

void SvxBitmapTabPage::ClickBitmapHdl_Impl()
{
    m_xCtlBitmapPreview->set_sensitive(true);

    ModifyBitmapHdl(*m_xBitmapLB);
}

void SvxBitmapTabPage::CalculateBitmapPresetSize()
{
    if(rBitmapSize.IsEmpty())
        return;

    tools::Long nObjectWidth = static_cast<tools::Long>(m_fObjectWidth);
    tools::Long nObjectHeight = static_cast<tools::Long>(m_fObjectHeight);

    if(std::abs(rBitmapSize.Width() - nObjectWidth) < std::abs(rBitmapSize.Height() - nObjectHeight))
    {
        rFilledSize.setWidth( nObjectWidth );
        rFilledSize.setHeight( rBitmapSize.Height()*nObjectWidth/rBitmapSize.Width() );
        rZoomedSize.setWidth( rBitmapSize.Width()*nObjectHeight/rBitmapSize.Height() );
        rZoomedSize.setHeight( nObjectHeight );
    }
    else
    {
        rFilledSize.setWidth( rBitmapSize.Width()*nObjectHeight/rBitmapSize.Height() );
        rFilledSize.setHeight( nObjectHeight );
        rZoomedSize.setWidth( nObjectWidth );
        rZoomedSize.setHeight( rBitmapSize.Height()*nObjectWidth/rBitmapSize.Width() );
    }
}

IMPL_LINK_NOARG(SvxBitmapTabPage, ModifyBitmapHdl, weld::IconView&, void)
{
    RefillStaleGrid();

    std::unique_ptr<GraphicObject> pGraphicObject;
    OUString sId = m_xBitmapLB->get_selected_id();
    sal_Int32 nPos = !sId.isEmpty() ? sId.toInt32() : -1;

    if (const XBitmapEntry* pEntry = nPos != -1 ? m_pBitmapList->GetBitmap(nPos) : nullptr)
    {
        pGraphicObject.reset(new GraphicObject(pEntry->GetGraphicObject()));
    }
    else
    {
        if(const XFillStyleItem* pFillStyleItem = m_rOutAttrs.GetItemIfSet(GetWhich(XATTR_FILLSTYLE)))
        {
            const drawing::FillStyle eXFS(pFillStyleItem->GetValue());

            const XFillBitmapItem* pBitmapItem;
            if((drawing::FillStyle_BITMAP == eXFS) && (pBitmapItem = m_rOutAttrs.GetItemIfSet(GetWhich(XATTR_FILLBITMAP))))
            {
                pGraphicObject.reset(new GraphicObject(pBitmapItem->GetGraphicObject()));
            }
        }

        if(!pGraphicObject && m_xBitmapLB->n_children() > 0)
        {
            m_xBitmapLB->select(0);
            pGraphicObject.reset(new GraphicObject(m_pBitmapList->GetBitmap(0)->GetGraphicObject()));
        }
    }

    if(pGraphicObject)
    {
        Bitmap aBmp(pGraphicObject->GetGraphic().GetBitmap());
        Size aTempBitmapSize = aBmp.GetSizePixel();
        const double fUIScale = mpView ? mpView->GetModel().GetUIScale() : 1.0;
        Size aBitmapSize100mm = o3tl::convert(aTempBitmapSize, o3tl::Length::pt, o3tl::Length::mm100);

        rBitmapSize.setWidth(aBitmapSize100mm.Width() / fUIScale);
        rBitmapSize.setHeight(aBitmapSize100mm.Height() / fUIScale);
        CalculateBitmapPresetSize();
        ModifyBitmapStyleHdl( *m_xBitmapStyleLB );
        ModifyBitmapPositionHdl( *m_xPositionLB );

        m_aFillAttributeSet.ClearItem(XATTR_FILLBITMAP);
        m_aFillAttributeSet.Put(XFillStyleItem(drawing::FillStyle_BITMAP));
        m_aFillAttributeSet.Put(XFillBitmapItem(OUString(), *pGraphicObject));

        m_aCtlBitmapPreview.SetAttributes(m_aFillAttributeSet);
        m_aCtlBitmapPreview.Invalidate();
    }
    else
    {
        SAL_WARN("cui.tabpages", "SvxBitmapTabPage::ModifyBitmapHdl(): null pGraphicObject");
    }

}

IMPL_LINK(SvxBitmapTabPage, QueryTooltipHdl, const weld::TreeIter&, rIter, OUString)
{
    OUString sId = m_xBitmapLB->get_id(rIter);
    sal_Int32 nId = !sId.isEmpty() ? sId.toInt32() : -1;

    const XBitmapEntry* pEntry = nId >= 0 ? m_pBitmapList->GetBitmap(nId) : nullptr;
    return pEntry ? pEntry->GetName() : OUString();
}

IMPL_LINK(SvxBitmapTabPage, KeyPressHdl, const KeyEvent&, rKEvt, bool)
{
    if (rKEvt.GetKeyCode().GetCode() == KEY_DELETE)
    {
        ClickDeleteHdl();
        return true;
    }
    return false;
}

IMPL_LINK(SvxBitmapTabPage, MousePressHdl, const MouseEvent&, rMEvt, bool)
{
    if (!rMEvt.IsRight() || RefillStaleGrid())
        return false;

    const Point& pPos = rMEvt.GetPosPixel();
    for (int i = 0; i < m_xBitmapLB->n_children(); i++)
    {
        const ::tools::Rectangle aRect = m_xBitmapLB->get_rect(i);
        if (aRect.Contains(pPos))
        {
            ShowContextMenu(pPos, IsBitmapEditable(i));
            break;
        }
    }
    return false;
}

bool SvxBitmapTabPage::IsBitmapEditable(sal_Int32 nPos) const
{
    const XBitmapEntry* pEntry = m_pBitmapList->GetBitmap(nPos);
    if (!pEntry)
        return false;
    return !comphelper::COKit::isActive()
           || !GetShippedBitmapIds().contains(pEntry->GetGraphicObject().GetUniqueID());
}

void SvxBitmapTabPage::ShowContextMenu(const Point& pPos, bool bEditable)
{
    ::tools::Rectangle aRect(pPos, Size(1, 1));
    // With COKit the menu answers after popup_at_rect returns, so the page keeps it.
    m_xMenu.reset();
    m_xMenuBuilder = Application::CreateBuilder(m_xBitmapLB.get(), u"svx/ui/presetmenu.ui"_ustr);
    m_xMenu = m_xMenuBuilder->weld_menu(u"menu"_ustr);
    m_xMenu->set_sensitive(u"rename"_ustr, bEditable);
    m_xMenu->set_sensitive(u"delete"_ustr, bEditable);

    m_xMenu->connect_activate(LINK(this, SvxBitmapTabPage, OnPopupEnd));
    m_xMenu->popup_at_rect(m_xBitmapLB.get(), aRect);
}

IMPL_LINK(SvxBitmapTabPage, OnPopupEnd, const OUString&, sCommand, void)
{
    sLastItemIdent = sCommand;
    if (sLastItemIdent.isEmpty())
        return;

    // One event is posted at a time, and it runs the command chosen last.
    if (!m_pMenuSelectEvent)
        m_pMenuSelectEvent
            = Application::PostUserEvent(LINK(this, SvxBitmapTabPage, MenuSelectAsyncHdl));
}

IMPL_LINK_NOARG(SvxBitmapTabPage, MenuSelectAsyncHdl, void*, void)
{
    m_pMenuSelectEvent = nullptr;
    if (sLastItemIdent == u"rename")
    {
        ClickRenameHdl();
    }
    else if (sLastItemIdent == u"delete")
    {
        ClickDeleteHdl();
    }
}

void SvxBitmapTabPage::ClickRenameHdl()
{
    if (RefillStaleGrid())
        return;

    const OUString sId = m_xBitmapLB->get_selected_id();
    const sal_Int32 nPos = !sId.isEmpty() ? sId.toInt32() : -1;
    const XBitmapEntry* pEntry = nPos != -1 ? m_pBitmapList->GetBitmap(nPos) : nullptr;
    if (!pEntry || !IsBitmapEditable(nPos))
        return;

    runRenameDialog(pEntry->GetGraphicObject().GetUniqueID(), pEntry->GetName(),
                    pEntry->GetName());
}

void SvxBitmapTabPage::runRenameDialog(const OString& rGraphicId, const OUString& rOldName,
                                       const OUString& rName)
{
    SvxAbstractDialogFactory* pFact = SvxAbstractDialogFactory::Create();
    VclPtr<AbstractSvxNameDialog> pDlg(pFact->CreateSvxNameDialog(
        GetFrameWeld(), rName, CuiResId(RID_CUISTR_DESC_NEW_BITMAP)));

    std::shared_ptr<bool> xAlive = m_xAlive;
    pDlg->StartExecuteAsync([pDlg, rGraphicId, rOldName, xAlive, this](sal_Int32 nResult) {
        const OUString aName = pDlg->GetName().trim();
        pDlg->disposeOnce();
        if (nResult != RET_OK || !*xAlive)
            return;

        // The answer can come after the list changed, so the image is found again.
        RefillStaleGrid();
        const sal_Int32 nPos = SearchBitmapList(rGraphicId, rOldName);
        if (nPos == -1)
            return;

        if (aName.isEmpty())
        {
            runRenameDialog(rGraphicId, rOldName, rOldName);
            return;
        }

        const sal_Int32 nBitmapPos = SearchBitmapList(aName);
        if (nBitmapPos == nPos || nBitmapPos == -1)
        {
            m_pBitmapList->GetBitmap(nPos)->SetName(aName);
            m_xBitmapLB->set_text(nPos, aName);
            m_aShownNames[nPos] = aName;
            m_nBitmapListState |= ChangeType::MODIFIED;
            return;
        }

        // A dialog that has ended is not run again, so the next question is a new dialog.
        auto xWarnBox = std::make_shared<weld::MessageDialogController>(
            GetFrameWeld(), u"cui/ui/queryduplicatedialog.ui"_ustr, u"DuplicateNameDialog"_ustr);
        weld::DialogController::runAsync(
            xWarnBox, [rGraphicId, rOldName, aName, xAlive, this](sal_Int32 nWarnResult) {
                if (nWarnResult == RET_OK && *xAlive)
                    runRenameDialog(rGraphicId, rOldName, aName);
            });
    });
}

void SvxBitmapTabPage::ClickDeleteHdl()
{
    if (RefillStaleGrid())
        return;

    const OUString sId = m_xBitmapLB->get_selected_id();
    const sal_Int32 nPos = !sId.isEmpty() ? sId.toInt32() : -1;
    const XBitmapEntry* pEntry = nPos != -1 ? m_pBitmapList->GetBitmap(nPos) : nullptr;
    if (!pEntry || !IsBitmapEditable(nPos))
        return;

    const OString aGraphicId = pEntry->GetGraphicObject().GetUniqueID();
    const OUString aName = pEntry->GetName();
    auto xQueryBox = std::make_shared<weld::MessageDialogController>(
        GetFrameWeld(), u"cui/ui/querydeletebitmapdialog.ui"_ustr, u"AskDelBitmapDialog"_ustr);
    std::shared_ptr<bool> xAlive = m_xAlive;
    weld::DialogController::runAsync(
        xQueryBox, [aGraphicId, aName, xAlive, this](sal_Int32 nResult) {
            if (nResult != RET_YES || !*xAlive)
                return;
            // The answer can come after the list changed, so the image is found again.
            RefillStaleGrid();
            const sal_Int32 nIndex = SearchBitmapList(aGraphicId, aName);
            if (nIndex != -1)
                DeleteBitmap(nIndex);
        });
}

void SvxBitmapTabPage::DeleteBitmap(sal_Int32 nPos)
{
    m_pBitmapList->Remove( static_cast<sal_uInt16>(nPos) );
    m_xBitmapLB->remove( nPos );

    FillPresetListBox();

    sal_Int32 nNextId = nPos;
    if (nPos >= m_xBitmapLB->n_children())
        nNextId = m_xBitmapLB->n_children() - 1;

    // With COKit a right-click selects the image that the menu is for, so after the delete the
    // image of the object is selected again.
    if (comphelper::COKit::isActive())
        nNextId = GetAppliedBitmapPos();

    if(m_xBitmapLB->n_children() > 0)
        m_xBitmapLB->select(nNextId);

    m_aCtlBitmapPreview.Invalidate();
    ModifyBitmapHdl(*m_xBitmapLB);
    m_nBitmapListState |= ChangeType::MODIFIED;
}

IMPL_LINK_NOARG( SvxBitmapTabPage, ModifyBitmapSizeHdl, weld::MetricSpinButton&, void )
{
    m_bLogicalSize = false;
    if (m_xTsbScale->get_state() != TRISTATE_TRUE && static_cast<BitmapStyle>(m_xBitmapStyleLB->get_active()) != TILED)
    {
        sal_Int64 nWidthPercent = m_xBitmapWidth->denormalize(m_xBitmapWidth->get_value(FieldUnit::NONE));
        sal_Int64 nHeightPercent = m_xBitmapHeight->denormalize(m_xBitmapHeight->get_value(FieldUnit::NONE));
        if (nWidthPercent == 100 && nHeightPercent == 100)
            m_xBitmapStyleLB->set_active(static_cast<sal_Int32>(CUSTOM));
    }
    ModifyBitmapStyleHdl(*m_xBitmapStyleLB);

    m_aCtlBitmapPreview.SetAttributes(m_aFillAttributeSet);
    m_aCtlBitmapPreview.Invalidate();
}

IMPL_LINK_NOARG( SvxBitmapTabPage, ClickScaleHdl, weld::Toggleable&, void )
{
    if (m_xTsbScale->get_state() == TRISTATE_TRUE)
    {
        m_xBitmapWidth->set_digits( 0 );
        m_xBitmapWidth->set_unit(FieldUnit::PERCENT);
        m_xBitmapWidth->set_value(100, FieldUnit::NONE);
        m_xBitmapWidth->set_range(0, 100, FieldUnit::NONE);

        m_xBitmapHeight->set_digits( 0 );
        m_xBitmapHeight->set_unit(FieldUnit::PERCENT);
        m_xBitmapHeight->set_value(100, FieldUnit::NONE);
        m_xBitmapHeight->set_range(0, 100, FieldUnit::NONE);
    }
    else
    {
        m_xBitmapWidth->set_digits( 2 );
        m_xBitmapWidth->set_unit(meFieldUnit);
        m_xBitmapWidth->set_value(100, FieldUnit::NONE);
        m_xBitmapWidth->set_range(0, 999900, FieldUnit::NONE);

        m_xBitmapHeight->set_digits( 2 );
        m_xBitmapHeight->set_unit(meFieldUnit);
        m_xBitmapHeight->set_value(100, FieldUnit::NONE);
        m_xBitmapHeight->set_range(0, 999900, FieldUnit::NONE);
    }

    ModifyBitmapStyleHdl( *m_xBitmapStyleLB );
}

IMPL_LINK_NOARG( SvxBitmapTabPage, ModifyBitmapStyleHdl, weld::ComboBox&, void )
{
    BitmapStyle eStylePos = static_cast<BitmapStyle>(m_xBitmapStyleLB->get_active());
    bool bIsStretched( eStylePos == STRETCHED );
    bool bIsTiled( eStylePos == TILED );

    m_xSizeBox->set_sensitive( !bIsStretched );
    m_xPositionBox->set_sensitive( !bIsStretched );
    m_xPositionOffBox->set_sensitive( bIsTiled );
    m_xTileOffBox->set_sensitive( bIsTiled );

    m_aFillAttributeSet.Put( XFillBmpTileItem( bIsTiled ) );
    m_aFillAttributeSet.Put( XFillBmpStretchItem( bIsStretched ) );

    if(!bIsStretched)
    {
        Size aSetBitmapSize;
        switch(eStylePos)
        {
            case CUSTOM:
            case TILED:
            {
                if (m_xTsbScale->get_sensitive() && m_xTsbScale->get_state() == TRISTATE_TRUE)
                {
                    aSetBitmapSize.setWidth(o3tl::saturating_toggle_sign(m_xBitmapWidth->get_value(FieldUnit::NONE)));
                    aSetBitmapSize.setHeight(o3tl::saturating_toggle_sign(m_xBitmapHeight->get_value(FieldUnit::NONE)));
                }
                else
                {
                    aSetBitmapSize.setWidth( GetCoreValue( *m_xBitmapWidth, mePoolUnit ) );
                    aSetBitmapSize.setHeight( GetCoreValue( *m_xBitmapHeight, mePoolUnit ) );
                }
            }
                break;
            default:
                break;
        }

        m_aFillAttributeSet.Put( XFillBmpSizeXItem( aSetBitmapSize.Width() ) );
        m_aFillAttributeSet.Put( XFillBmpSizeYItem( aSetBitmapSize.Height() ) );
    }

    m_aCtlBitmapPreview.SetAttributes(m_aFillAttributeSet);
    m_aCtlBitmapPreview.Invalidate();
}

IMPL_LINK_NOARG(SvxBitmapTabPage, ModifyBitmapPositionHdl, weld::ComboBox&, void)
{
    if (m_xPositionLB->get_sensitive())
        m_aFillAttributeSet.Put( XFillBmpPosItem( static_cast< RectPoint >( m_xPositionLB->get_active() ) ) );

    m_aCtlBitmapPreview.SetAttributes(m_aFillAttributeSet);
    m_aCtlBitmapPreview.Invalidate();
}

IMPL_LINK_NOARG(SvxBitmapTabPage, ModifyPositionOffsetHdl, weld::MetricSpinButton&, void)
{
    if (m_xPositionOffX->get_sensitive())
        m_aFillAttributeSet.Put( XFillBmpPosOffsetXItem( m_xPositionOffX->get_value(FieldUnit::PERCENT) ) );

    if (m_xPositionOffY->get_sensitive())
        m_aFillAttributeSet.Put( XFillBmpPosOffsetYItem( m_xPositionOffY->get_value(FieldUnit::PERCENT) ) );

    m_aCtlBitmapPreview.SetAttributes(m_aFillAttributeSet);
    m_aCtlBitmapPreview.Invalidate();
}

IMPL_LINK_NOARG(SvxBitmapTabPage, ModifyTileOffsetHdl, weld::MetricSpinButton&, void)
{
    sal_uInt16 nTileXOff = 0;
    sal_uInt16 nTileYOff = 0;

    if(m_xTileOffLB->get_active() == static_cast<sal_Int32>(ROW))
        nTileXOff = o3tl::sanitizing_cast<sal_uInt16>(m_xTileOffset->get_value(FieldUnit::PERCENT));

    if(m_xTileOffLB->get_active() == static_cast<sal_Int32>(COLUMN))
        nTileYOff = o3tl::sanitizing_cast<sal_uInt16>(m_xTileOffset->get_value(FieldUnit::PERCENT));

    m_aFillAttributeSet.Put( XFillBmpTileOffsetXItem(nTileXOff) );
    m_aFillAttributeSet.Put( XFillBmpTileOffsetYItem(nTileYOff) );

    m_aCtlBitmapPreview.SetAttributes(m_aFillAttributeSet);
    m_aCtlBitmapPreview.Invalidate();
}

IMPL_LINK_NOARG(SvxBitmapTabPage, ClickImportHdl, weld::Button&, void)
{
    weld::Window* pDialogFrameWeld = GetFrameWeld();

    if (sfx2::COKitFilePicker::isAvailable())
    {
        std::shared_ptr<bool> xAlive = m_xAlive;
        sfx2::COKitFilePicker::pick(
            CuiResId(RID_CUISTR_ADD_IMAGE), sfx2::COKitFilePicker::graphicImportFilters(),
            [this, xAlive](const std::optional<OUString>& roUrl)
            {
                if (!*xAlive || !roUrl)
                    return;
                Graphic aSelectedGraphic;
                if (GraphicFilter::LoadGraphic(*roUrl, OUString(), aSelectedGraphic)
                    == ERRCODE_NONE)
                {
                    AskImportName(aSelectedGraphic, *roUrl);
                    return;
                }
                auto xBox = std::make_shared<weld::MessageDialogController>(
                    GetFrameWeld(), u"cui/ui/querynoloadedfiledialog.ui"_ustr,
                    u"NoLoadedFileDialog"_ustr);
                weld::DialogController::runAsync(xBox, [](sal_Int32) {});
            });
        return;
    }

    SvxOpenGraphicDialog aDlg(CuiResId(RID_CUISTR_ADD_IMAGE), pDialogFrameWeld);
    aDlg.EnableLink(false);

    if( aDlg.Execute() )
        return;

    Graphic         aGraphic;

    std::unique_ptr<weld::WaitObject> xWait(new weld::WaitObject(pDialogFrameWeld));
    ErrCode nError = aDlg.GetGraphic( aGraphic );
    xWait.reset();

    if( !nError )
    {
        AskImportName(aGraphic, aDlg.GetPath());
    }
    else
    {
        // graphic couldn't be loaded
        std::unique_ptr<weld::Builder> xBuilder(Application::CreateBuilder(pDialogFrameWeld, u"cui/ui/querynoloadedfiledialog.ui"_ustr));
        std::unique_ptr<weld::MessageDialog> xBox(xBuilder->weld_message_dialog(u"NoLoadedFileDialog"_ustr));
        xBox->run();
    }
}

void SvxBitmapTabPage::AskImportName(const Graphic& rGraphic, std::u16string_view rUrl)
{
    INetURLObject aURL(rUrl);
    runImportNameDialog(aURL.GetLastName().getToken(0, '.'), rGraphic);
}

void SvxBitmapTabPage::runImportNameDialog(const OUString& rName, const Graphic& rGraphic)
{
    SvxAbstractDialogFactory* pFact = SvxAbstractDialogFactory::Create();
    VclPtr<AbstractSvxNameDialog> pDlg(pFact->CreateSvxNameDialog(
        GetFrameWeld(), rName, CuiResId(RID_CUISTR_DESC_EXT_BITMAP)));

    std::shared_ptr<bool> xAlive = m_xAlive;
    pDlg->StartExecuteAsync([pDlg, rName, rGraphic, xAlive, this](sal_Int32 nResult) {
        const OUString aName = pDlg->GetName().trim();
        pDlg->disposeOnce();
        if (nResult != RET_OK || !*xAlive)
            return;

        if (aName.isEmpty())
        {
            runImportNameDialog(rName, rGraphic);
            return;
        }

        if (SearchBitmapList(aName) == -1)
        {
            RefillStaleGrid();
            ImportBitmap(aName, m_pBitmapList->Count(), rGraphic);
            return;
        }

        // A dialog that has ended is not run again, so the next question is a new dialog.
        auto xWarnBox = std::make_shared<weld::MessageDialogController>(
            GetFrameWeld(), u"cui/ui/queryduplicatedialog.ui"_ustr, u"DuplicateNameDialog"_ustr);
        weld::DialogController::runAsync(
            xWarnBox, [aName, rGraphic, xAlive, this](sal_Int32 nWarnResult) {
                if (nWarnResult == RET_OK && *xAlive)
                    runImportNameDialog(aName, rGraphic);
            });
    });
}

void SvxBitmapTabPage::ImportBitmap(const OUString& aName, tools::Long nCount,
                                    const Graphic& rGraphic)
{
    m_pBitmapList->Insert(std::make_unique<XBitmapEntry>(rGraphic, aName), nCount);

    OUString sId = nCount > 0 ? m_xBitmapLB->get_id(nCount - 1) : OUString();
    sal_Int32 nId = !sId.isEmpty() ? sId.toInt32() : -1;
    Bitmap aBitmap = m_pBitmapList->GetBitmapForPreview(nCount, aIconSize);
    ScopedVclPtr<VirtualDevice> pVDev = GetVirtualDevice(aBitmap);
    Bitmap aBmp = pVDev->GetBitmap(Point(), pVDev->GetOutputSizePixel());

    m_xBitmapLB->insert(nId + 1, &aName, &sId, &aBmp, nullptr);
    FillPresetListBox();

    m_xBitmapLB->select(nId + 1);
    m_nBitmapListState |= ChangeType::MODIFIED;

    ModifyBitmapHdl(*m_xBitmapLB);
}

ScopedVclPtr<VirtualDevice> SvxBitmapTabPage::GetVirtualDevice(Bitmap aBitmap)
{
    VclPtr<VirtualDevice> pVDev = VclPtr<VirtualDevice>::Create();
    const Point aNull(0, 0);
    if (pVDev->GetDPIScaleFactor() > 1)
        aBitmap.Scale(pVDev->GetDPIScaleFactor(), pVDev->GetDPIScaleFactor());
    const Size aSize(aBitmap.GetSizePixel());
    pVDev->SetOutputSizePixel(aSize);
    pVDev->DrawBitmap(aNull, aBitmap);

    return pVDev;
}

sal_Int32 SvxBitmapTabPage::SearchBitmapList(const GraphicObject& rGraphicObject)
{
    tools::Long nCount = m_pBitmapList->Count();
    sal_Int32 nPos = -1;

    for(tools::Long i = 0;i < nCount;i++)
    {
        if(rGraphicObject.GetUniqueID() == m_pBitmapList->GetBitmap( i )->GetGraphicObject().GetUniqueID())
        {
            nPos = i;
            break;
        }
    }
    return nPos;
}

sal_Int32 SvxBitmapTabPage::SearchBitmapList(std::string_view rGraphicId,
                                             std::u16string_view rBitmapName)
{
    for (tools::Long i = 0; i < m_pBitmapList->Count(); i++)
    {
        const XBitmapEntry* pEntry = m_pBitmapList->GetBitmap(i);
        if (rBitmapName == pEntry->GetName()
            && rGraphicId == pEntry->GetGraphicObject().GetUniqueID())
            return i;
    }
    return -1;
}

sal_Int32 SvxBitmapTabPage::SearchBitmapList(std::u16string_view rBitmapName)
{
    tools::Long nCount = m_pBitmapList->Count();
    bool bValidBitmapName = true;
    sal_Int32 nPos = -1;

    for(tools::Long i = 0;i < nCount && bValidBitmapName;i++)
    {
        if(rBitmapName == m_pBitmapList->GetBitmap( i )->GetName())
        {
            nPos = i;
            bValidBitmapName = false;
        }
    }
    return nPos;
}

tools::Long SvxBitmapTabPage::AddBitmap(const GraphicObject& rGraphicObject, const OUString& rName,
                                        bool bOnlyForThisDocument)
{
    const tools::Long nLastPos = m_pBitmapList->Count();

    auto xBitmapEntry = std::make_unique<XBitmapEntry>(rGraphicObject, rName);
    if (bOnlyForThisDocument)
        xBitmapEntry->SetSavingAllowed(false);
    m_pBitmapList->Insert(std::move(xBitmapEntry), nLastPos);

    Bitmap aBitmap = m_pBitmapList->GetBitmapForPreview(nLastPos, aIconSize);
    ScopedVclPtr<VirtualDevice> pVDev = GetVirtualDevice(aBitmap);
    Bitmap aBmp = pVDev->GetBitmap(Point(), pVDev->GetOutputSizePixel());

    OUString sId = nLastPos > 0 ? m_xBitmapLB->get_id(nLastPos - 1) : OUString();
    sal_Int32 nId = !sId.isEmpty() ? sId.toInt32() : -1;
    OUString sName(rName);
    OUString sNewId = OUString::number(nLastPos);
    m_xBitmapLB->insert(nId + 1, &sName, &sNewId, &aBmp, nullptr);
    FillPresetListBox();
    m_xBitmapLB->select(nId + 1);
    m_nBitmapListState |= ChangeType::MODIFIED;

    ModifyBitmapHdl(*m_xBitmapLB);

    // inform sidebar, etc. that the list of images has changed.
    SfxViewFrame* pViewFrame = SfxViewFrame::Current();
    if (pViewFrame)
        pViewFrame->GetBindings().Invalidate(SID_ATTR_PAGE_BITMAP, /*ClearCacheStatus=*/true);

    return nLastPos;
}

/* vim:set shiftwidth=4 softtabstop=4 expandtab: */
