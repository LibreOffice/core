/* -*- Mode: C++; tab-width: 4; indent-tabs-mode: nil; c-basic-offset: 4 -*- */
/*
 * This file is part of the LibreOffice project.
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

#include <sfx2/dispatch.hxx>
#include <sal/log.hxx>

#include <uiitems.hxx>
#include <reffact.hxx>
#include <viewdata.hxx>
#include <document.hxx>
#include <docsh.hxx>
#include <scresid.hxx>
#include <queryentry.hxx>

#include <foptmgr.hxx>

#include <globstr.hrc>
#include <strings.hrc>

#include <filtdlg.hxx>
#include <svx/colorwindow.hxx>
#include <vcl/svapp.hxx>
#include <vcl/settings.hxx>
#include <vcl/virdev.hxx>
#include <vcl/weld/ComboBox.hxx>
#include <vcl/weld/Expander.hxx>
#include <vcl/weld/ScrolledWindow.hxx>
#include <vcl/weld/Dialog.hxx>
#include <vcl/weld/MessageDialog.hxx>
#include <vcl/weld/WaitObject.hxx>
#include <svl/numformat.hxx>
#include <svl/sharedstringpool.hxx>

#include <algorithm>
#include <limits>

#define INVALID_HEADER_POS std::numeric_limits<size_t>::max()

ScFilterDlg::EntryList::EntryList() :
    mnHeaderPos(INVALID_HEADER_POS) {}

ScFilterDlg::ScFilterDlg(SfxBindings* pB, SfxChildWindow* pCW, weld::Window* pParent, ScViewData& rData,
    const SfxItemSet& rArgSet)
    : ScAnyRefDlgController(pB, pCW, pParent,
        u"modules/scalc/ui/standardfilterdialog.ui"_ustr, u"StandardFilterDialog"_ustr)
    , aStrUndefined(ScResId(SCSTR_UNDEFINED))
    , aStrNone(ScResId(SCSTR_NONE))
    , aStrEmpty(ScResId(SCSTR_FILTER_EMPTY))
    , aStrNotEmpty(ScResId(SCSTR_FILTER_NOTEMPTY))
    , aStrColumn(ScResId(SCSTR_COLUMN_LETTER))
    , aStrFontColor(ScResId(SCSTR_FILTER_FONT_COLOR_COND))
    , aStrBackgroundColor(ScResId(SCSTR_FILTER_BACKGROUND_COLOR_COND))
    , nWhichQuery(rArgSet.GetPool()->GetWhichIDFromSlotID(SID_QUERY))
    , theQueryData(static_cast<const ScQueryItem&>(rArgSet.Get(nWhichQuery)).GetQueryData())
    , rViewData(rData)
    , rDoc(rViewData.GetDocument())
    , nSrcTab(rViewData.CurrentTabForData())
    , bRefInputMode(false)
    , m_xConditions(m_xBuilder->weld_container(u"conditions"_ustr))
    , m_xScrollBar(m_xBuilder->weld_scrolled_window(u"scrollbar"_ustr))
    , m_xBtnAddCondition(m_xBuilder->weld_button(u"addcondition"_ustr))
    , maScrollToEndIdle("ScFilterDlg Scroll To End Idle")
    , m_xExpander(m_xBuilder->weld_expander(u"more"_ustr))
    , m_xBtnClear(m_xBuilder->weld_button(u"clear"_ustr))
    , m_xBtnOk(m_xBuilder->weld_button(u"ok"_ustr))
    , m_xBtnCancel(m_xBuilder->weld_button(u"cancel"_ustr))
    , m_xBtnCase(m_xBuilder->weld_check_button(u"case"_ustr))
    , m_xBtnRegExp(m_xBuilder->weld_check_button(u"regexp"_ustr))
    , m_xBtnHeader(m_xBuilder->weld_check_button(u"header"_ustr))
    , m_xBtnUnique(m_xBuilder->weld_check_button(u"unique"_ustr))
    , m_xBtnCopyResult(m_xBuilder->weld_check_button(u"copyresult"_ustr))
    , m_xLbCopyArea(m_xBuilder->weld_combo_box(u"lbcopyarea"_ustr))
    , m_xEdCopyArea(new formula::RefEdit(m_xBuilder->weld_entry(u"edcopyarea"_ustr)))
    , m_xRbCopyArea(new formula::RefButton(m_xBuilder->weld_button(u"rbcopyarea"_ustr)))
    , m_xBtnDestPers(m_xBuilder->weld_check_button(u"destpers"_ustr))
    , m_xFtDbAreaLabel(m_xBuilder->weld_label(u"dbarealabel"_ustr))
    , m_xFtDbArea(m_xBuilder->weld_label(u"dbarea"_ustr))
{
    m_xExpander->connect_expanded(LINK(this, ScFilterDlg, MoreExpandedHdl));
    m_xEdCopyArea->SetReferences(this, m_xFtDbAreaLabel.get());
    m_xRbCopyArea->SetReferences(this, m_xEdCopyArea.get());

    Init();

    // Hack: RefInput control
    pTimer.reset( new Timer("ScFilterTimer") );
    pTimer->SetTimeout( 50 ); // Wait 50ms
    pTimer->SetInvokeHandler( LINK( this, ScFilterDlg, TimeOutHdl ) );
}

ScFilterDlg::~ScFilterDlg()
{
    maRows.clear();
    pOptionsMgr.reset();
    pOutItem.reset();

    // Hack: RefInput control
    pTimer->Stop();
    pTimer.reset();
}

ScFilterConditionRow::ScFilterConditionRow(weld::Container* pParent, size_t nRow)
    : m_xBuilder(Application::CreateBuilder(pParent, u"modules/scalc/ui/standardfilterrow.ui"_ustr))
    , m_xRow(m_xBuilder->weld_container(u"FilterRow"_ustr))
    , m_xFtConnect(m_xBuilder->weld_label(u"connectlabel"_ustr))
    , m_xFtField(m_xBuilder->weld_label(u"fieldlabel"_ustr))
    , m_xFtCondition(m_xBuilder->weld_label(u"condlabel"_ustr))
    , m_xFtValue(m_xBuilder->weld_label(u"vallabel"_ustr))
    , m_xLbConnect(m_xBuilder->weld_combo_box(u"connect"_ustr))
    , m_xLbField(m_xBuilder->weld_combo_box(u"field"_ustr))
    , m_xLbCondition(m_xBuilder->weld_combo_box(u"cond"_ustr))
    , m_xEdValue(m_xBuilder->weld_combo_box(u"val"_ustr))
    , m_xLbColor(m_xBuilder->weld_combo_box(u"color"_ustr))
    , m_xBtnRemove(m_xBuilder->weld_button(u"remove"_ustr))
    , m_pParent(pParent)
{
    // Row N has the ids connectN, fieldN, condN, valN, colorN and removeN, counted from 1.
    const OUString aNumber = OUString::number(nRow + 1);
    m_xLbConnect->set_buildable_name(u"connect"_ustr + aNumber);
    m_xLbField->set_buildable_name(u"field"_ustr + aNumber);
    m_xLbCondition->set_buildable_name(u"cond"_ustr + aNumber);
    m_xEdValue->set_buildable_name(u"val"_ustr + aNumber);
    m_xLbColor->set_buildable_name(u"color"_ustr + aNumber);
    m_xBtnRemove->set_buildable_name(u"remove"_ustr + aNumber);

    auto lcl_numbered = [&aNumber](TranslateId aId)
    { return ScGlobal::ReplaceOrAppend(ScResId(aId), u"%1", aNumber); };
    m_xLbConnect->set_accessible_name(lcl_numbered(SCSTR_FILTER_ROW_OPERATOR));
    m_xLbField->set_accessible_name(lcl_numbered(SCSTR_FILTER_ROW_FIELD));
    m_xLbCondition->set_accessible_name(lcl_numbered(SCSTR_FILTER_ROW_CONDITION));
    m_xEdValue->set_accessible_name(lcl_numbered(SCSTR_FILTER_ROW_VALUE));
    m_xLbColor->set_accessible_name(lcl_numbered(SCSTR_FILTER_ROW_COLOR));

    m_xEdValue->set_entry_width_chars(10);
    m_xEdValue->set_entry_completion(false);
    m_xLbColor->set_visible(false);
    assert(m_xLbCondition->find_text(ScResId(SCSTR_FILTER_FONT_COLOR_COND)) != -1);
    assert(m_xLbCondition->find_text(ScResId(SCSTR_FILTER_BACKGROUND_COLOR_COND)) != -1);

    // Wide enough for a field name of ten characters.
    m_xLbField->append_text(u"0000000000"_ustr);
    m_xLbField->set_active(0);
    m_xLbField->set_size_request(m_xLbField->get_preferred_size().Width(), -1);
    m_xLbField->clear();

    // Each row is a grid of its own, so each column gets a fixed width that fits both the
    // header and the widget below it. The columns of all rows then line up under the headers
    // of the first row.
    auto lcl_alignColumn = [](weld::Widget& rHeader, weld::Widget& rWidget)
    {
        const int nWidth = std::max(rHeader.get_preferred_size().Width(),
                                    rWidget.get_preferred_size().Width());
        rHeader.set_size_request(nWidth, -1);
        rWidget.set_size_request(nWidth, -1);
    };
    lcl_alignColumn(*m_xFtConnect, *m_xLbConnect);
    lcl_alignColumn(*m_xFtField, *m_xLbField);
    lcl_alignColumn(*m_xFtCondition, *m_xLbCondition);

    // The first row shows the column headers and has no operator, because no condition
    // comes before it.
    if (nRow == 0)
        m_xLbConnect->hide();
    else
    {
        m_xFtConnect->hide();
        m_xFtField->hide();
        m_xFtCondition->hide();
        m_xFtValue->hide();
    }
}

ScFilterConditionRow::~ScFilterConditionRow()
{
    m_pParent->move(m_xRow.get(), nullptr);
}

namespace {
ScopedVclPtr<VirtualDevice> lcl_getColorImage(const Color &rColor)
{
    const StyleSettings& rStyleSettings = Application::GetSettings().GetStyleSettings();
    Size aImageSize(rStyleSettings.GetListBoxPreviewDefaultPixelSize());

    VclPtrInstance<VirtualDevice> xDevice;
    xDevice->SetOutputSize(aImageSize);
    const tools::Rectangle aRect(Point(0, 0), aImageSize);
    if (rColor == COL_NONE_COLOR)
    {
        const Color aW(COL_WHITE);
        const Color aG(0xef, 0xef, 0xef);
        xDevice->DrawCheckered(aRect.TopLeft(), aRect.GetSize(), 8, aW, aG);
        xDevice->SetFillColor();
    }
    else
    {
        xDevice->SetFillColor(rColor);
    }

    xDevice->DrawRect(aRect);

    return xDevice;
}
}

void ScFilterDlg::Init()
{
    m_xBtnClear->connect_clicked   ( LINK( this, ScFilterDlg, BtnClearHdl ) );
    m_xBtnOk->connect_clicked      ( LINK( this, ScFilterDlg, EndDlgHdl ) );
    m_xBtnCancel->connect_clicked  ( LINK( this, ScFilterDlg, EndDlgHdl ) );
    m_xBtnHeader->connect_toggled  ( LINK( this, ScFilterDlg, CheckBoxHdl ) );
    m_xBtnCase->connect_toggled    ( LINK( this, ScFilterDlg, CheckBoxHdl ) );

    m_xBtnAddCondition->connect_clicked(LINK(this, ScFilterDlg, BtnAddConditionHdl));
    maScrollToEndIdle.SetInvokeHandler(LINK(this, ScFilterDlg, ScrollToEndHdl));

    // Option initialization:
    pOptionsMgr.reset( new ScFilterOptionsMgr(
                            rViewData,
                            theQueryData,
                            m_xBtnCase.get(),
                            m_xBtnRegExp.get(),
                            m_xBtnHeader.get(),
                            m_xBtnUnique.get(),
                            m_xBtnCopyResult.get(),
                            m_xBtnDestPers.get(),
                            m_xLbCopyArea.get(),
                            m_xEdCopyArea.get(),
                            m_xRbCopyArea.get(),
                            m_xFtDbAreaLabel.get(),
                            m_xFtDbArea.get(),
                            aStrUndefined ) );
    // The filter stops at the first unused entry. So the dialog has one row for each entry before
    // it, and at least one row, and the entries from it on are cleared.
    size_t nRows = 0;
    while (nRows < theQueryData.GetEntryCount() && theQueryData.GetEntry(nRows).bDoQuery)
        ++nRows;
    for (SCSIZE i = nRows; i < theQueryData.GetEntryCount(); ++i)
        theQueryData.GetEntry(i).Clear();
    while (maRows.size() < std::max<size_t>(nRows, 1))
        AppendRow();

    // Select the entries
    for (size_t i = 0; i < maRows.size(); ++i)
    {
        size_t nFieldSelPos = 0;

        ScQueryEntry& rEntry = theQueryData.GetEntry(i);
        const bool bShowEntry = rEntry.bDoQuery;
        if ( rEntry.bDoQuery )
            nFieldSelPos = GetFieldSelPos( static_cast<SCCOL>(rEntry.nField) );
        else if ( i == 0 )
        {
            // The first condition starts with the column of the cell cursor and the default
            // condition and value.
            nFieldSelPos = GetFieldSelPos(rViewData.GetCurX());
            rEntry.nField = nFieldSelPos ? (theQueryData.nCol1 +
                static_cast<SCCOL>(nFieldSelPos) - 1) : static_cast<SCCOL>(0);
            rEntry.bDoQuery=true;
            if (maRefreshExceptQuery.size() < i + 1)
                maRefreshExceptQuery.resize(i + 1, false);
            maRefreshExceptQuery[i] = true;
        }
        FillRow(i, nFieldSelPos, bShowEntry);
    }

    // Disable/Enable Logic:
    for (size_t i = 1; i < maRows.size(); ++i)
    {
        const bool bPrevFieldSet = maRows[i - 1]->m_xLbField->get_active() != 0;
        if (bPrevFieldSet && maRows[i]->m_xLbField->get_active() != 0)
            maRows[i]->m_xLbConnect->set_active(
                static_cast<sal_uInt16>(theQueryData.GetEntry(i).eConnect));
        else
            maRows[i]->m_xLbConnect->set_active(-1);

        if (!bPrevFieldSet)
            maRows[i]->m_xLbConnect->set_sensitive(false);
        if (!bPrevFieldSet || maRows[i]->m_xLbConnect->get_active() == -1)
            SetRowSensitive(i, false);
    }

    UpdateAddCondition();
    UpdateConditionsHeight();

    if (rDoc.GetChangeTrack() != nullptr)
        m_xBtnCopyResult->set_sensitive(false);
}

void ScFilterDlg::Close()
{
    rViewData.GetDocShell()->CancelAutoDBRange();

    DoClose( ScFilterDlgWrapper::GetChildWindowId() );
}

// Mouse-selected cell area becomes the new selection and is shown in the
// reference text box

void ScFilterDlg::SetReference( const ScRange& rRef, ScDocument& rDocP )
{
    if ( bRefInputMode )    // Only possible if in reference edit mode
    {
        if ( rRef.aStart != rRef.aEnd )
            RefInputStart( m_xEdCopyArea.get() );
        OUString aRefStr(rRef.aStart.Format(ScRefFlags::ADDR_ABS_3D, &rDocP, rDocP.GetAddressConvention()));
        m_xEdCopyArea->SetRefString( aRefStr );
    }
}

void ScFilterDlg::SetActive()
{
    if ( bRefInputMode )
    {
        m_xEdCopyArea->GrabFocus();
        m_xEdCopyArea->GetModifyHdl().Call( *m_xEdCopyArea );
    }
    else
        m_xDialog->grab_focus();

    RefInputDone();
}

void ScFilterDlg::FillFieldList(weld::ComboBox& rField)
{
    rField.freeze();
    rField.clear();
    rField.append_text(aStrNone);

    OUString aFieldName;
    SCTAB   nTab        = nSrcTab;
    SCCOL   nFirstCol   = theQueryData.nCol1;
    SCROW   nFirstRow   = theQueryData.nRow1;
    SCCOL   nMaxCol     = theQueryData.nCol2;
    SCCOL   col = 0;

    for ( col=nFirstCol; col<=nMaxCol; col++ )
    {
        aFieldName = rDoc.GetString(col, nFirstRow, nTab);
        if (!m_xBtnHeader->get_active() || aFieldName.isEmpty())
        {
            aFieldName = ScGlobal::ReplaceOrAppend( aStrColumn, u"%1", ScColToAlpha( col ));
        }
        rField.append_text(aFieldName);
    }

    rField.thaw();
}

void ScFilterDlg::AppendRow()
{
    const size_t nRow = maRows.size();
    maRows.push_back(std::make_unique<ScFilterConditionRow>(m_xConditions.get(), nRow));
    ScFilterConditionRow& rRow = *maRows.back();

    rRow.m_xLbConnect->connect_changed(LINK(this, ScFilterDlg, ConnectSelectHdl));
    rRow.m_xLbField->connect_changed(LINK(this, ScFilterDlg, FieldSelectHdl));
    rRow.m_xLbCondition->connect_changed(LINK(this, ScFilterDlg, ConditionSelectHdl));
    rRow.m_xEdValue->connect_changed(LINK(this, ScFilterDlg, ValModifyHdl));
    rRow.m_xLbColor->connect_changed(LINK(this, ScFilterDlg, ColorSelectHdl));
    rRow.m_xBtnRemove->connect_clicked(LINK(this, ScFilterDlg, BtnRemoveHdl));

    FillFieldList(*rRow.m_xLbField);
    rRow.m_xLbField->set_active(0);
    rRow.m_xLbCondition->set_active(0);
    ClearValueList(nRow + 1);

    // A row shows the query entry with the same index.
    if (theQueryData.GetEntryCount() < maRows.size())
        theQueryData.Resize(maRows.size());
}

void ScFilterDlg::RemoveRowsFrom(size_t nRow)
{
    while (maRows.size() > nRow)
        maRows.pop_back();
    UpdateAddCondition();
    UpdateConditionsHeight();
}

void ScFilterDlg::UpdateAddCondition()
{
    // A new condition joins the last one, so the last row needs a field first.
    m_xBtnAddCondition->set_sensitive(maRows.back()->m_xLbField->get_active() > 0);
}

void ScFilterDlg::UpdateConditionsHeight()
{
    // The list shows up to this many rows and scrolls for the others.
    constexpr size_t nVisibleRows = 5;
    if (maRows.size() <= nVisibleRows)
    {
        // Without a vertical scroll bar the list takes the height of its rows and its frame.
        m_xScrollBar->set_vpolicy(VclPolicyType::NEVER);
        m_xScrollBar->set_size_request(-1, -1);
    }
    else if (m_xScrollBar->get_vpolicy() == VclPolicyType::NEVER)
    {
        // The list keeps the height that it has with the first rows only.
        for (size_t i = nVisibleRows; i < maRows.size(); ++i)
            maRows[i]->m_xRow->hide();
        m_xScrollBar->set_size_request(-1, m_xScrollBar->get_preferred_size().Height());
        for (size_t i = nVisibleRows; i < maRows.size(); ++i)
            maRows[i]->m_xRow->show();
        m_xScrollBar->set_vpolicy(VclPolicyType::AUTOMATIC);
    }
    // The dialog grows when its content needs more height, and otherwise keeps the size that the
    // user gave it.
    if (m_xDialog->get_visible()
        && m_xDialog->get_preferred_size().Height() > m_xDialog->get_size().Height())
        m_xDialog->resize_to_request();
}

size_t ScFilterDlg::FindRow(const weld::Widget& rWidget) const
{
    for (size_t i = 0; i < maRows.size(); ++i)
    {
        const ScFilterConditionRow& rRow = *maRows[i];
        if (&rWidget == rRow.m_xLbConnect.get() || &rWidget == rRow.m_xLbField.get()
            || &rWidget == rRow.m_xLbCondition.get() || &rWidget == rRow.m_xEdValue.get()
            || &rWidget == rRow.m_xLbColor.get() || &rWidget == rRow.m_xBtnRemove.get())
            return i;
    }
    assert(false && "widget is not in a condition row");
    return 0;
}

void ScFilterDlg::SetRowSensitive(size_t nRow, bool bSensitive)
{
    maRows[nRow]->m_xLbField->set_sensitive(bSensitive);
    maRows[nRow]->m_xLbCondition->set_sensitive(bSensitive);
    maRows[nRow]->m_xEdValue->set_sensitive(bSensitive);
    maRows[nRow]->m_xLbColor->set_sensitive(bSensitive);
    // Every row after the first can be removed, even before its operator is chosen.
    maRows[nRow]->m_xBtnRemove->set_sensitive(bSensitive || nRow > 0);
}

void ScFilterDlg::ClearFirstRow()
{
    theQueryData.GetEntry(0).Clear();
    FillRow(0, 0, false);
    SetRowSensitive(0, true);
}

void ScFilterDlg::ClearEntriesFrom(size_t nEntry)
{
    SCSIZE nCount = theQueryData.GetEntryCount();
    if (maRefreshExceptQuery.size() < std::max<size_t>(nCount, nEntry) + 1)
        maRefreshExceptQuery.resize(std::max<size_t>(nCount, nEntry) + 1, false);
    for (SCSIZE i = nEntry; i < nCount; ++i)
    {
        ScQueryEntry& rEntry = theQueryData.GetEntry(i);
        // The row of entry nEntry keeps its operator and condition, and its value box is empty,
        // so the entry has no value either. A colour stays, because the colour list of the row
        // selects it again. The entries after it have no row.
        if (i == nEntry)
        {
            rEntry.bDoQuery = false;
            rEntry.nField = static_cast<SCCOL>(0);
            if (!rEntry.IsQueryByTextColor() && !rEntry.IsQueryByBackgroundColor())
            {
                rEntry.GetQueryItems().clear();
                rEntry.GetQueryItems().emplace_back();
            }
        }
        else
            rEntry.Clear();
        maRefreshExceptQuery[i] = false;
    }
    maRefreshExceptQuery[nEntry] = true;
}

void ScFilterDlg::UpdateValueList( size_t nList )
{
    bool bCaseSens = m_xBtnCase->get_active();

    if (nList > 0 && nList <= maRows.size())
    {
        weld::ComboBox* pValList = maRows[nList-1]->m_xEdValue.get();
        const sal_Int32 nFieldSelPos = maRows[nList-1]->m_xLbField->get_active();
        OUString aCurValue = pValList->get_active_text();

        std::unique_ptr<weld::WaitObject> xWaiter;
        std::vector<weld::ComboBoxEntry> aEntries;
        aEntries.emplace_back(aStrNotEmpty);
        aEntries.emplace_back(aStrEmpty);

        // The row compares its value as a date when its column holds dates.
        if (maHasDates.size() < nList)
            maHasDates.resize(nList, false);
        maHasDates[nList-1] = false;

        if (nFieldSelPos)
        {
            xWaiter.reset(new weld::WaitObject(m_xDialog.get()));     // even if only the list box has content
            SCCOL nColumn = theQueryData.nCol1 + static_cast<SCCOL>(nFieldSelPos) - 1;
            EntryList* pList = nullptr;
            if (!m_EntryLists.count(nColumn))
            {
                SCTAB nTab       = nSrcTab;
                SCROW nFirstRow = theQueryData.nRow1;
                SCROW nLastRow   = theQueryData.nRow2;

                // first without the first line
                std::pair<EntryListsMap::iterator, bool> r =
                    m_EntryLists.insert(std::make_pair(nColumn, std::make_unique<EntryList>()));
                if (!r.second)
                    // insertion failed.
                    return;

                pList = r.first->second.get();
                rDoc.GetFilterEntriesArea(
                    nColumn, nFirstRow+1, nLastRow,
                    nTab, bCaseSens, pList->maFilterEntries);

                // Entry for the first line
                //! Entry (pHdrEntry) doesn't generate collection?

                pList->mnHeaderPos = INVALID_HEADER_POS;
                ScFilterEntries aHdrColl;
                rDoc.GetFilterEntriesArea(
                    nColumn, nFirstRow, nFirstRow, nTab, true, aHdrColl );
                if (!aHdrColl.empty())
                {
                    // See if the header value is already in the list.
                    std::vector<ScTypedStrData>::iterator itBeg = pList->maFilterEntries.begin(), itEnd = pList->maFilterEntries.end();
                    if (std::none_of(itBeg, itEnd, FindTypedStrData(aHdrColl.front(), bCaseSens)))
                    {
                        // Not in the list. Insert it.
                        pList->maFilterEntries.push_back(aHdrColl.front());
                        if (bCaseSens)
                            std::sort(pList->maFilterEntries.begin(), pList->maFilterEntries.end(), ScTypedStrData::LessCaseSensitive());
                        else
                            std::sort(pList->maFilterEntries.begin(), pList->maFilterEntries.end(), ScTypedStrData::LessCaseInsensitive());

                        // Record its position.
                        itBeg = pList->maFilterEntries.begin();
                        itEnd = pList->maFilterEntries.end();
                        auto it = std::find_if(itBeg, itEnd, FindTypedStrData(aHdrColl.front(), bCaseSens));
                        pList->mnHeaderPos = std::distance(itBeg, it);
                    }
                }
            }
            else
                pList = m_EntryLists[nColumn].get();

            assert(pList);
            maHasDates[nList-1] = pList->maFilterEntries.mbHasDates;

            for (const auto& rEntry : pList->maFilterEntries)
                aEntries.emplace_back(rEntry.GetString());
        }
        pValList->insert_vector(aEntries, false);
        pValList->set_entry_text(aCurValue);
    }

    UpdateHdrInValueList( nList );
}

void ScFilterDlg::UpdateHdrInValueList( size_t nList )
{
    //! GetText / SetText ??

    if (nList == 0 || nList > maRows.size())
        return;

    size_t nFieldSelPos = maRows[nList-1]->m_xLbField->get_active();
    if (!nFieldSelPos)
        return;

    SCCOL nColumn = theQueryData.nCol1 + static_cast<SCCOL>(nFieldSelPos) - 1;
    if (!m_EntryLists.count(nColumn))
    {
        OSL_FAIL("column not yet initialized");
        return;
    }

    size_t const nPos = m_EntryLists[nColumn]->mnHeaderPos;
    if (nPos == INVALID_HEADER_POS)
        return;

    weld::ComboBox* pValList = maRows[nList-1]->m_xEdValue.get();
    int nListPos = nPos + 2;                 // for "empty" and "non-empty"

    const ScTypedStrData& rHdrEntry = m_EntryLists[nColumn]->maFilterEntries.maStrData[nPos];

    const OUString& aHdrStr = rHdrEntry.GetString();
    bool bWasThere = nListPos < pValList->get_count() && aHdrStr == pValList->get_text(nListPos);
    bool bInclude = !m_xBtnHeader->get_active();

    if (bInclude)           // Include entry
    {
        if (!bWasThere)
            pValList->insert_text(nListPos, aHdrStr);
    }
    else                    // Omit entry
    {
        if (bWasThere)
            pValList->remove(nListPos);
    }
}

void ScFilterDlg::ClearValueList( size_t nList )
{
    if (nList > 0 && nList <= maRows.size())
    {
        weld::ComboBox* pValList = maRows[nList-1]->m_xEdValue.get();
        pValList->clear();
        pValList->append_text( aStrNotEmpty );
        pValList->append_text( aStrEmpty );
        pValList->set_entry_text( OUString() );
    }
}

void ScFilterDlg::UpdateColorList(size_t nList)
{
    if (nList <= 0 || nList > maRows.size())
        return;

    size_t nPos = nList - 1;
    ScQueryEntry& rEntry = theQueryData.GetEntry(nPos);
    const sal_Int32 nFieldSelPos = maRows[nPos]->m_xLbField->get_active();
    if (!nFieldSelPos)
        return;

    SCCOL nColumn = theQueryData.nCol1 + static_cast<SCCOL>(nFieldSelPos) - 1;
    EntryList* pList = m_EntryLists[nColumn].get();
    if (!pList)
        return;

    std::set<Color> aColors;
    OUString sSelectedCondition = maRows[nPos]->m_xLbCondition->get_active_text();
    if (sSelectedCondition == aStrFontColor)
        aColors = pList->maFilterEntries.getTextColors();
    else if (sSelectedCondition == aStrBackgroundColor)
        aColors = pList->maFilterEntries.getBackgroundColors();
    else
        return;

    maRows[nPos]->m_xLbColor->clear();
    for (const auto& rColor : aColors)
    {
        OUString sId = rColor.AsRGBHexString();
        if (rColor == COL_AUTO)
        {
            OUString sText = sSelectedCondition == aStrFontColor
                                 ? ScResId(SCSTR_FILTER_AUTOMATIC_COLOR)
                                 : ScResId(SCSTR_FILTER_NO_FILL);
            maRows[nPos]->m_xLbColor->append(sId, sText);
        }
        else
        {
            maRows[nPos]->m_xLbColor->append(sId, OUString(), *lcl_getColorImage(rColor));
        }

        const auto& rItem = rEntry.GetQueryItem();
        if (rItem.maColor == rColor
            && ((sSelectedCondition == aStrFontColor && rItem.meType == ScQueryEntry::ByTextColor)
                || (sSelectedCondition == aStrBackgroundColor
                    && rItem.meType == ScQueryEntry::ByBackgroundColor)))
        {
            maRows[nPos]->m_xLbColor->set_active_id(sId);
        }
    }
}

size_t ScFilterDlg::GetFieldSelPos( SCCOL nField )
{
    if ( nField >= theQueryData.nCol1 && nField <= theQueryData.nCol2 )
        return static_cast<size_t>(nField) - theQueryData.nCol1 + 1;
    else
        return 0;
}

ScQueryItem* ScFilterDlg::GetOutputItem()
{
    ScAddress       theCopyPos;
    ScQueryParam    theParam( theQueryData );
    bool            bCopyPosOk = false;

    if ( m_xBtnCopyResult->get_active() )
    {
        ScRefFlags nResult = theCopyPos.Parse(
            m_xEdCopyArea->GetText(), rDoc, rDoc.GetAddressConvention());
        bCopyPosOk = (nResult & ScRefFlags::VALID) == ScRefFlags::VALID;
    }

    if ( m_xBtnCopyResult->get_active() && bCopyPosOk )
    {
        theParam.bInplace   = false;
        theParam.nDestTab   = theCopyPos.Tab();
        theParam.nDestCol   = theCopyPos.Col();
        theParam.nDestRow   = theCopyPos.Row();
    }
    else
    {
        theParam.bInplace   = true;
        theParam.nDestTab   = 0;
        theParam.nDestCol   = 0;
        theParam.nDestRow   = 0;
    }

    theParam.bHasHeader     = m_xBtnHeader->get_active();
    theParam.bByRow         = true;
    theParam.bDuplicate     = !m_xBtnUnique->get_active();
    theParam.bCaseSens      = m_xBtnCase->get_active();
    theParam.eSearchType    = m_xBtnRegExp->get_active() ? utl::SearchParam::SearchType::Regexp : utl::SearchParam::SearchType::Normal;
    theParam.bDestPers      = m_xBtnDestPers->get_active();

    // only set the three - reset everything else

    pOutItem.reset( new ScQueryItem( nWhichQuery, &theParam ) );

    return pOutItem.get();
}

bool ScFilterDlg::IsRefInputMode() const
{
    return bRefInputMode;
}

// Handler:

IMPL_LINK( ScFilterDlg, BtnClearHdl, weld::Button&, rBtn, void )
{
    if ( &rBtn != m_xBtnClear.get() )
        return;

    RemoveRowsFrom(1);
    ClearEntriesFrom(0);
    ClearFirstRow();
    UpdateAddCondition();
}

IMPL_LINK( ScFilterDlg, EndDlgHdl, weld::Button&, rBtn, void )
{
    if ( &rBtn == m_xBtnOk.get() )
    {
        bool bAreaInputOk = true;

        if ( m_xBtnCopyResult->get_active() )
        {
            if ( !pOptionsMgr->VerifyPosStr( m_xEdCopyArea->GetText() ) )
            {
                if (!m_xExpander->get_expanded())
                  m_xExpander->set_expanded(true);

                std::unique_ptr<weld::MessageDialog> xBox(Application::CreateMessageDialog(m_xDialog.get(),
                                                          VclMessageType::Warning, VclButtonsType::Ok,
                                                          ScResId(STR_INVALID_TABREF)));
                xBox->run();
                m_xEdCopyArea->GrabFocus();
                bAreaInputOk = false;
            }
        }

        if ( bAreaInputOk )
        {
            SetDispatcherLock( false );
            SwitchToDocument();
            GetBindings().GetDispatcher()->ExecuteList(FID_FILTER_OK,
                                      SfxCallMode::SLOT | SfxCallMode::RECORD,
                                      { GetOutputItem() });
            response(RET_OK);
        }
    }
    else if ( &rBtn == m_xBtnCancel.get() )
    {
        response(RET_CANCEL);
    }
}

IMPL_LINK_NOARG(ScFilterDlg, MoreExpandedHdl, weld::Expander&, void)
{
    if ( m_xExpander->get_expanded() )
        pTimer->Start();
    else
    {
        pTimer->Stop();
        bRefInputMode = false;
        //@BugID 54702 Enable/disable only in Basic class
        //SFX_APPWINDOW->Disable(FALSE);        //! general method in ScAnyRefDlg
    }
}

IMPL_LINK( ScFilterDlg, TimeOutHdl, Timer*, _pTimer, void )
{
    // Check if RefInputMode is still true every 50ms
    if (_pTimer == pTimer.get() && m_xDialog->has_toplevel_focus())
        bRefInputMode = (m_xEdCopyArea->GetWidget()->has_focus() || m_xRbCopyArea->GetWidget()->has_focus());

    if ( m_xExpander->get_expanded() )
        pTimer->Start();
}

IMPL_LINK(ScFilterDlg, ConnectSelectHdl, weld::ComboBox&, rLb, void)
{
    const size_t nRow = FindRow(rLb);

    SetRowSensitive(nRow, true);
    // The values Empty and Not Empty go with the condition = only.
    const OUString aValue = maRows[nRow]->m_xEdValue->get_active_text();
    if (aValue == aStrEmpty || aValue == aStrNotEmpty)
        maRows[nRow]->m_xLbCondition->set_sensitive(false);

    theQueryData.GetEntry(nRow).eConnect = static_cast<ScQueryConnect>(rLb.get_active());
    if (maRefreshExceptQuery.size() < nRow + 1)
        maRefreshExceptQuery.resize(nRow + 1, false);
    maRefreshExceptQuery[nRow] = true;
}

IMPL_LINK(ScFilterDlg, FieldSelectHdl, weld::ComboBox&, rLb, void)
{
    const size_t nRow = FindRow(rLb);

    const sal_Int32 nField = rLb.get_active();
    if (nField == 0)
    {
        // tdf#82008 - remove a single query entry and keep the following criteria
        RemoveQueryEntry(nRow, false);
        return;
    }

    UpdateValueList(nRow + 1);
    UpdateColorList(nRow + 1);
    if (nRow + 1 < maRows.size())
        maRows[nRow + 1]->m_xLbConnect->set_sensitive(true);
    UpdateAddCondition();
    ScQueryEntry& rEntry = theQueryData.GetEntry(nRow);
    rEntry.bDoQuery = true;
    rEntry.nField = theQueryData.nCol1 + static_cast<SCCOL>(nField) - 1;
}

IMPL_LINK(ScFilterDlg, ConditionSelectHdl, weld::ComboBox&, rLb, void)
{
    const size_t nRow = FindRow(rLb);

    ScQueryOp eOp;
    bool bEnableColorLb = false;
    if (rLb.get_active_text() == aStrFontColor || rLb.get_active_text() == aStrBackgroundColor)
    {
        bEnableColorLb = true;
        eOp = SC_EQUAL;
    }
    else
    {
        eOp = static_cast<ScQueryOp>(rLb.get_active());
    }

    maRows[nRow]->m_xLbColor->set_visible(bEnableColorLb);
    maRows[nRow]->m_xLbColor->set_sensitive(bEnableColorLb);
    maRows[nRow]->m_xEdValue->set_visible(!bEnableColorLb);
    UpdateColorList(nRow + 1);

    theQueryData.GetEntry(nRow).eOp = eOp;
}

IMPL_LINK(ScFilterDlg, ColorSelectHdl, weld::ComboBox&, rLb, void)
{
    const size_t nRow = FindRow(rLb);

    ScQueryEntry& rEntry = theQueryData.GetEntry(nRow);
    Color aColor = Color::STRtoRGB(rLb.get_active_id());
    if (maRows[nRow]->m_xLbCondition->get_active_text() == aStrFontColor)
    {
        rEntry.SetQueryByTextColor(aColor);
    }
    else if (maRows[nRow]->m_xLbCondition->get_active_text() == aStrBackgroundColor)
    {
        rEntry.SetQueryByBackgroundColor(aColor);
    }
}

IMPL_LINK( ScFilterDlg, CheckBoxHdl, weld::Toggleable&, rBox, void )
{
    //  Column headers:
    //      Field list: Columnxx <-> column header string
    //      Value list: Column header value not applicable.
    //  Upper/lower case:
    //      Value list: completely new

    if ( &rBox == m_xBtnHeader.get() )              // Field list and value list
    {
        for (size_t i = 0; i < maRows.size(); ++i)
        {
            weld::ComboBox& rField = *maRows[i]->m_xLbField;
            const sal_Int32 nCurrentSelection = rField.get_active();
            FillFieldList(rField);
            rField.set_active(nCurrentSelection);
            UpdateHdrInValueList(i + 1);
        }
    }

    if ( &rBox != m_xBtnCase.get() )            // Complete value list
        return;

    m_EntryLists.clear();
    for (size_t i = 1; i <= maRows.size(); ++i)
    {
        UpdateValueList(i); // current text is recorded
        UpdateColorList(i);
    }
}

IMPL_LINK( ScFilterDlg, ValModifyHdl, weld::ComboBox&, rEd, void )
{
    const size_t nRow = FindRow(rEd);
    OUString aStrVal = rEd.get_active_text();
    weld::ComboBox* pLbCond = maRows[nRow]->m_xLbCondition.get();
    weld::ComboBox* pLbField = maRows[nRow]->m_xLbField.get();

    if ( aStrEmpty == aStrVal || aStrNotEmpty == aStrVal )
    {
        pLbCond->set_active_text(OUString('='));
        pLbCond->set_sensitive(false);
    }
    else
        pLbCond->set_sensitive(true);

    if (maHasDates.size() < nRow + 1)
        maHasDates.resize(nRow + 1, false);
    if (maRefreshExceptQuery.size() < nRow + 1)
        maRefreshExceptQuery.resize(nRow + 1, false);

    ScQueryEntry& rEntry = theQueryData.GetEntry( nRow );
    ScQueryEntry::Item& rItem = rEntry.GetQueryItem();
    bool bDoThis = (pLbField->get_active() != 0);
    rEntry.bDoQuery = bDoThis;

    if ( !(rEntry.bDoQuery || maRefreshExceptQuery[nRow]) )
        return;

    bool bByEmptyOrNotByEmpty = false;
    if ( aStrEmpty == aStrVal )
    {
        bByEmptyOrNotByEmpty = true;
        rEntry.SetQueryByEmpty();
    }
    else if ( aStrNotEmpty == aStrVal )
    {
        bByEmptyOrNotByEmpty = true;
        rEntry.SetQueryByNonEmpty();
    }
    else
    {
        rItem.maString = rDoc.GetSharedStringPool().intern(aStrVal);
        rItem.mfVal = 0.0;

        sal_uInt32 nIndex = 0;
        bool bNumber = rDoc.GetFormatTable()->IsNumberFormat(
            rItem.maString.getString(), nIndex, rItem.mfVal);
        rItem.meType = bNumber ? ScQueryEntry::ByValue : ScQueryEntry::ByString;
    }

    const sal_Int32 nField = pLbField->get_active();
    rEntry.nField = nField ? (theQueryData.nCol1 +
        static_cast<SCCOL>(nField) - 1) : static_cast<SCCOL>(0);

    ScQueryOp eOp  = static_cast<ScQueryOp>(pLbCond->get_active());
    rEntry.eOp     = eOp;
    if (maHasDates[nRow] && !bByEmptyOrNotByEmpty)
        rItem.meType = ScQueryEntry::ByDate;
}

IMPL_LINK( ScFilterDlg, BtnRemoveHdl, weld::Button&, rBtn, void )
{
    // tdf#82008 - remove a single query entry and keep the following criteria
    RemoveQueryEntry(FindRow(rBtn), true);
}

void ScFilterDlg::RemoveQueryEntry(SCSIZE nRowToDelete, bool bRemoveLastRow)
{
    // Check that the index is sensible
    SCSIZE nCount = theQueryData.GetEntryCount();
    if (nRowToDelete >= nCount)
    {
        SAL_WARN( "sc", "ScFilterDlg::RemoveQueryEntry: could not delete row - invalid index.");
        return;
    }

    // Resize maRefreshExceptQuery
    if (maRefreshExceptQuery.size() < nCount + 1)
        maRefreshExceptQuery.resize(nCount + 1, false);

    // Each row shows the query entry with the same index. The entries after the removed one move
    // up by one, unused ones too, and the entry of the last row is cleared.
    const SCSIZE nLastRow = std::min<SCSIZE>(maRows.size(), nCount) - 1;
    for (SCSIZE i = nRowToDelete; i < nLastRow; ++i)
    {
        theQueryData.GetEntry(i) = theQueryData.GetEntry(i + 1);
        maRefreshExceptQuery[i] = maRefreshExceptQuery[i + 1];
    }
    theQueryData.GetEntry(nLastRow).Clear();
    maRefreshExceptQuery[nLastRow] = false;

    // Always enable the very first row
    if (!theQueryData.GetEntry(0).bDoQuery)
    {
        maRefreshExceptQuery[0] = true;
    }

    // The conditions after the removed one moved up by one, so the last row can go. Otherwise
    // the last row stays with an unused entry.
    if (bRemoveLastRow && maRows.size() > 1)
        RemoveRowsFrom(maRows.size() - 1);

    // Refresh the UI
    RefreshRows();

    // Special handling if the very first row was cleared
    if (!theQueryData.GetEntry(0).bDoQuery)
        ClearFirstRow();
    UpdateAddCondition();
}

IMPL_LINK_NOARG(ScFilterDlg, BtnAddConditionHdl, weld::Button&, void)
{
    AppendRow();
    const size_t nRow = maRows.size() - 1;

    // The new row shows the default condition and an empty value, and its query entry holds
    // the same. The entry stays unused until its operator is chosen.
    theQueryData.GetEntry(nRow).Clear();
    if (maRefreshExceptQuery.size() < nRow + 1)
        maRefreshExceptQuery.resize(nRow + 1, false);
    maRefreshExceptQuery[nRow] = false;

    maRows[nRow]->m_xLbConnect->set_active(-1);
    SetRowSensitive(nRow, false);
    UpdateAddCondition();
    UpdateConditionsHeight();
    // The operator is the first choice of the new condition, so it gets the keyboard focus. Add
    // Condition stays disabled until the condition has its field.
    maRows[nRow]->m_xLbConnect->grab_focus();

    // The new row is the last one in the list. The list has its new height only after the next
    // layout, so the list scrolls to its end when the main loop is idle.
    maScrollToEndIdle.Start();
}

IMPL_LINK_NOARG(ScFilterDlg, ScrollToEndHdl, Timer*, void)
{
    m_xScrollBar->vadjustment_set_value(m_xScrollBar->vadjustment_get_upper());
}

void ScFilterDlg::RefreshRows()
{
    for (size_t i = 0; i < maRows.size(); ++i)
    {
        size_t nFieldSelPos = 0;

        if (maRefreshExceptQuery.size() < i + 2)
            maRefreshExceptQuery.resize(i + 2, false);

        ScQueryEntry& rEntry = theQueryData.GetEntry(i);
        const bool bShowEntry = rEntry.bDoQuery || maRefreshExceptQuery[i];
        if (bShowEntry)
        {
            if(rEntry.bDoQuery)
               nFieldSelPos = GetFieldSelPos( static_cast<SCCOL>(rEntry.nField) );

            maRows[i]->m_xLbField->set_sensitive(true);
            maRows[i]->m_xEdValue->set_sensitive(true);
            maRows[i]->m_xBtnRemove->set_sensitive(true);

            if (i + 1 < maRows.size())
            {
                maRows[i + 1]->m_xLbConnect->set_sensitive(rEntry.bDoQuery);
                const ScQueryEntry& rNext = theQueryData.GetEntry(i + 1);
                if (rNext.bDoQuery || maRefreshExceptQuery[i + 1])
                    maRows[i + 1]->m_xLbConnect->set_active(
                        static_cast<sal_uInt16>(rNext.eConnect));
                else
                    maRows[i + 1]->m_xLbConnect->set_active(-1);
            }
        }
        else
        {
            if (i + 1 < maRows.size())
            {
                maRows[i + 1]->m_xLbConnect->set_active(-1);
                maRows[i + 1]->m_xLbConnect->set_sensitive(false);
            }
            SetRowSensitive(i, false);
        }
        FillRow(i, nFieldSelPos, bShowEntry);
    }
}

void ScFilterDlg::FillRow(size_t nRow, size_t nFieldSelPos, bool bShowEntry)
{
    ScFilterConditionRow& rRow = *maRows[nRow];
    OUString aValueText;
    size_t nConditionPos = 0;

    rRow.m_xLbColor->set_visible(false);
    rRow.m_xEdValue->set_visible(true);

    if (bShowEntry)
    {
        const ScQueryEntry& rEntry = theQueryData.GetEntry(nRow);
        nConditionPos = static_cast<size_t>(rEntry.eOp);
        // The values Empty and Not Empty go with the condition = only.
        rRow.m_xLbCondition->set_sensitive(!rEntry.IsQueryByEmpty() && !rEntry.IsQueryByNonEmpty());
        if (rEntry.IsQueryByEmpty())
            aValueText = aStrEmpty;
        else if (rEntry.IsQueryByNonEmpty())
            aValueText = aStrNotEmpty;
        else if (rEntry.IsQueryByTextColor() || rEntry.IsQueryByBackgroundColor())
        {
            nConditionPos = rRow.m_xLbCondition->find_text(
                rEntry.IsQueryByTextColor() ? aStrFontColor : aStrBackgroundColor);
            rRow.m_xEdValue->set_visible(false);
            rRow.m_xLbColor->set_visible(true);
            rRow.m_xLbColor->set_sensitive(true);
        }
        else
        {
            const ScQueryEntry::Item& rItem = rEntry.GetQueryItem();
            SetValString(rItem.maString.getString(), rItem, aValueText);
        }
    }

    rRow.m_xLbField->set_active(nFieldSelPos);
    rRow.m_xLbCondition->set_active(nConditionPos);
    rRow.m_xEdValue->set_entry_text(aValueText);
    UpdateValueList(nRow + 1);
    UpdateColorList(nRow + 1);
}

void ScFilterDlg::SetValString( const OUString& rQueryStr, const ScQueryEntry::Item& rItem,
    OUString& rValStr )
{
    if (rQueryStr.isEmpty())
    {
        if (rItem.meType == ScQueryEntry::ByValue)
        {
            rValStr = rDoc.GetFormatTable()->GetInputLineString(rItem.mfVal, 0);
        }
        else if (rItem.meType == ScQueryEntry::ByDate)
        {
            SvNumberFormatter* pFormatter = rDoc.GetFormatTable();
            rValStr = pFormatter->GetInputLineString(rItem.mfVal,
                                           pFormatter->GetStandardFormat( SvNumFormatType::DATE));
        }
        else
        {
            SAL_WARN( "sc", "ScFilterDlg::SetValString: empty query string, really?");
            rValStr = rQueryStr;
        }
    }
    else
    {
        // XXX NOTE: if not ByString we just assume this has been
        // set to a proper string corresponding to the numeric
        // value earlier!
        rValStr = rQueryStr;
    }
}

/* vim:set shiftwidth=4 softtabstop=4 expandtab: */
