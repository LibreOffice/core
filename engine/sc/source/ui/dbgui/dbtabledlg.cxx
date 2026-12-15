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
#include <sal/config.h>

#include <cassert>

#include <comphelper/string.hxx>
#include <unotools/charclass.hxx>
#include <vcl/svapp.hxx>
#include <vcl/weld.hxx>
#include <o3tl/string_view.hxx>

#include <reffact.hxx>
#include <document.hxx>
#include <globstr.hrc>
#include <scresid.hxx>
#include <dbtabledlg.hxx>
#include <dbdocfun.hxx>
#include <tablestyle.hxx>

ScDbTableDlg::ScDbTableDlg(SfxBindings* pB, SfxChildWindow* pCW, weld::Window* pParent,
                           ScViewData& rViewData)
    : ScAnyRefDlgController(pB, pCW, pParent, u"modules/scalc/ui/definetablerangedialog.ui"_ustr,
                            u"tablerangedialog"_ustr)
    , m_rViewData(rViewData)
    , rDoc(rViewData.GetDocument())
    , bRefInputMode(true)
    , aAddrDetails(rDoc.GetAddressConvention(), 0, 0)
    , m_xEdName(m_xBuilder->weld_entry(u"name"_ustr))
    , m_xAssignFrame(m_xBuilder->weld_frame(u"rangeframe"_ustr))
    , m_xEdAssign(new formula::RefEdit(m_xBuilder->weld_entry(u"assign"_ustr)))
    , m_xRbAssign(new formula::RefButton(m_xBuilder->weld_button(u"assgnrb"_ustr)))
    , m_xOptions(m_xBuilder->weld_widget(u"options"_ustr))
    , m_xBtnHeader(m_xBuilder->weld_check_button(u"bheaders"_ustr))
    , m_xBtnOk(m_xBuilder->weld_button(u"ok"_ustr))
    , m_xBtnCancel(m_xBuilder->weld_button(u"cancel"_ustr))
{
    m_xEdAssign->SetReferences(this, m_xAssignFrame.get());
    m_xRbAssign->SetReferences(this, m_xEdAssign.get());

    Init();
}

ScDbTableDlg::~ScDbTableDlg()
{
    if (m_xInfoBox)
        m_xInfoBox->response(RET_OK);
}

void ScDbTableDlg::Init()
{
    m_xBtnHeader->set_active(true); // Default: with column headers

    m_xBtnOk->connect_clicked(LINK(this, ScDbTableDlg, OkBtnHdl));
    m_xBtnCancel->connect_clicked(LINK(this, ScDbTableDlg, CancelBtnHdl));
    m_xEdAssign->SetModifyHdl(LINK(this, ScDbTableDlg, AssModifyHdl));

    SCCOL nStartCol, nEndCol = 0;
    SCROW nStartRow, nEndRow = 0;
    SCTAB nStartTab, nEndTab = 0;

    m_rViewData.GetSimpleArea(nStartCol, nStartRow, nStartTab, nEndCol, nEndRow, nEndTab);
    theCurArea = ScRange(nStartCol, nStartRow, nStartTab, nEndCol, nEndRow, nEndTab);
    OUString theAreaStr = theCurArea.Format(rDoc, ScRefFlags::RANGE_ABS_3D, aAddrDetails);
    m_xEdAssign->SetText(theAreaStr);
    UpdateSuggestedName();
    m_xEdName->select_region(0, -1);

    bInvalid = false;
}

namespace
{
// The area of a table made from the given range. A table is at least two rows high.
ScRange getTableArea(const ScRange& rRange)
{
    ScRange aArea(rRange);
    if (aArea.aStart.Row() == aArea.aEnd.Row())
        aArea.aEnd.IncRow();
    return aArea;
}
}

OUString ScDbTableDlg::SuggestName(const ScRange& rRange) const
{
    const ScRange aTableArea = getTableArea(rRange);
    // A plain database range covering exactly this area becomes the table, so its name is
    // the one to keep.
    for (const ScDBData* pDBData : rDoc.GetAllNamedDBsInArea(aTableArea))
    {
        ScRange aArea;
        pDBData->GetArea(aArea);
        if (aArea == aTableArea && !pDBData->GetTableStyleInfo())
            return pDBData->GetName();
    }

    const OUString aTable = ScResId(STR_CALC_TABLE);
    ScDBCollection::NamedDBs& rDBs = rDoc.GetDBCollection()->getNamedDBs();
    OUString aNewName;
    tools::Long nCount = 0;
    do
    {
        ++nCount;
        aNewName = aTable + OUString::number(nCount);
    } while (rDBs.findByUpperName(ScGlobal::getCharClass().uppercase(aNewName))
             || ScDBDocFunc::HasNamedRange(aNewName, rDoc));
    return aNewName;
}

void ScDbTableDlg::UpdateSuggestedName()
{
    // A name the user typed stays as it is.
    if (m_xEdName->get_text() != m_aSuggestedName)
        return;
    m_aSuggestedName = SuggestName(theCurArea);
    m_xEdName->set_text(m_aSuggestedName);
}

void ScDbTableDlg::SetReference(const ScRange& rRef, ScDocument& rDocP)
{
    if (!m_xEdAssign->GetWidget()->get_sensitive())
        return;

    if (rRef.aStart != rRef.aEnd)
        RefInputStart(m_xEdAssign.get());

    theCurArea = rRef;

    OUString aRefStr(theCurArea.Format(rDocP, ScRefFlags::RANGE_ABS_3D, aAddrDetails));
    m_xEdAssign->SetRefString(aRefStr);
    m_xOptions->set_sensitive(true);
    UpdateSuggestedName();
}

void ScDbTableDlg::Close() { DoClose(ScTableLayoutWrapper::GetChildWindowId()); }

void ScDbTableDlg::SetActive()
{
    m_xEdAssign->GrabFocus();
    RefInputDone();
}

bool ScDbTableDlg::IsRefInputMode() const { return bRefInputMode; }

void ScDbTableDlg::ErrorBox(const OUString& rString)
{
    if (m_xInfoBox)
        m_xInfoBox->response(RET_OK);

    m_xInfoBox = std::shared_ptr<weld::MessageDialog>(Application::CreateMessageDialog(
        m_xDialog.get(), VclMessageType::Warning, VclButtonsType::Ok, rString));

    m_xInfoBox->runAsync(m_xInfoBox, [this](sal_Int32) { m_xInfoBox = nullptr; });
}

IMPL_LINK_NOARG(ScDbTableDlg, OkBtnHdl, weld::Button&, void)
{
    bInvalid = false;

    OUString aNewArea = m_xEdAssign->GetText();

    if (aNewArea.isEmpty())
        return;

    ScRange aTmpRange;
    if (aTmpRange.ParseAny(aNewArea, rDoc, aAddrDetails) & ScRefFlags::VALID)
    {
        theCurArea = getTableArea(aTmpRange);

        std::vector<const ScDBData*> aDBData = rDoc.GetAllNamedDBsInArea(theCurArea);
        const ScDBData* pReused = nullptr;

        for (const ScDBData* pDBData : aDBData)
        {
            ScRange aArea;
            pDBData->GetArea(aArea);
            // Overlapping a styled table is never allowed. Overlapping a plain
            // database range is allowed only when it is the exact same area, in
            // which case AddDBTable() reuses and promotes it into a table
            // instead of overlaying a second range on top.
            if (pDBData->GetTableStyleInfo() || aArea != theCurArea)
            {
                bInvalid = true;
                theCurArea = ScRange();
                break;
            }
            pReused = pDBData;
        }

        if (bInvalid)
        {
            ErrorBox(ScResId(STR_INVALIDTABLE));
            m_xEdAssign->SelectAll();
            m_xEdAssign->GrabFocus();
            return;
        }

        // An empty field takes the name the dialog would suggest.
        const OUString aSuggestedName = SuggestName(theCurArea);
        OUString aNewName = comphelper::string::strip(m_xEdName->get_text(), ' ');
        if (aNewName.isEmpty())
            aNewName = aSuggestedName;

        // The suggested name is taken unchecked. It can be the name of an imported database range,
        // which may hold characters that a typed name may not.
        TranslateId pNameError;
        if (aNewName != aSuggestedName)
            pNameError = ScDBDocFunc::GetTableNameError(aNewName, rDoc);
        if (!pNameError)
        {
            // The reused range may keep its own name, any other match is a clash.
            const ScDBData* pSameName = rDoc.GetDBCollection()->getNamedDBs().findByUpperName(
                ScGlobal::getCharClass().uppercase(aNewName));
            if (pSameName && pSameName != pReused)
                pNameError = STR_MSSG_TABLE_RENAME_DUPLICATE;
        }

        if (pNameError)
        {
            ErrorBox(ScResId(pNameError));
            m_xEdName->select_region(0, -1);
            m_xEdName->grab_focus();
            return;
        }

        OUString aDefault = u""_ustr;
        if (const ScTableStyles* pTableStyles = rDoc.GetTableStyles())
        {
            // New tables use the document's chosen default style. If the stored
            // name is no longer available, fall back to the built-in default.
            const OUString& rDefaultName = pTableStyles->GetDefaultStyleName();
            if (pTableStyles->GetTableStyle(rDefaultName))
                aDefault = rDefaultName;
            else if (pTableStyles->GetTableStyle(u"TableStyleMedium2"_ustr))
                aDefault = u"TableStyleMedium2"_ustr;
        }

        ScDBDocFunc aFunc(*m_rViewData.GetDocShell());
        bInvalid = !aFunc.AddDBTable(aNewName, ScRange(theCurArea.aStart, theCurArea.aEnd),
                                     m_xBtnHeader->get_active(), true, false, aDefault);

        m_xEdAssign->SetText(u""_ustr);
        m_xBtnHeader->set_active(true);
        theCurArea = ScRange();
    }
    else
    {
        ErrorBox(ScResId(STR_ERR_INVALID_AREA));
        m_xEdAssign->SelectAll();
        m_xEdAssign->GrabFocus();
        bInvalid = true;
    }

    if (!bInvalid)
        response(RET_OK);
}

IMPL_LINK_NOARG(ScDbTableDlg, CancelBtnHdl, weld::Button&, void) { response(RET_CANCEL); }

IMPL_LINK_NOARG(ScDbTableDlg, AssModifyHdl, formula::RefEdit&, void)
{
    ScRange aTmpRange;
    OUString aText = m_xEdAssign->GetText();
    if (aTmpRange.ParseAny(aText, rDoc, aAddrDetails) & ScRefFlags::VALID)
    {
        theCurArea = aTmpRange;
        UpdateSuggestedName();
    }

    if (!aText.isEmpty())
    {
        m_xBtnHeader->set_sensitive(true);
    }
    else
    {
        m_xBtnHeader->set_sensitive(false);
    }
}

/* vim:set shiftwidth=4 softtabstop=4 expandtab: */
