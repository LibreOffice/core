/* -*- Mode: C++; tab-width: 4; indent-tabs-mode: nil; c-basic-offset: 4 -*- */
/*
 * This file is part of the LibreOffice project.
 *
 * This Source Code Form is subject to the terms of the Mozilla Public
 * License, v. 2.0. If a copy of the MPL was not distributed with this
 * file, You can obtain one at http://mozilla.org/MPL/2.0/.
 */

#include <condformatmgr.hxx>
#include <condformathelper.hxx>
#include <condformatdlg.hxx>
#include <document.hxx>
#include <conditio.hxx>
#include <o3tl/safeint.hxx>
#include <svtools/viewoptions.hxx>
#include <vcl/vclenum.hxx>
#include <vcl/weld/Dialog.hxx>
#include <vcl/windowstate.hxx>

ScCondFormatManagerWindow::ScCondFormatManagerWindow(weld::TreeView& rTreeView,
    ScDocument& rDoc, ScConditionalFormatList* pFormatList)
    : mrTreeView(rTreeView)
    , mrDoc(rDoc)
    , mpFormatList(pFormatList)
{
    mrTreeView.set_size_request(mrTreeView.get_approximate_digit_width() * 70,
                                mrTreeView.get_height_rows(20));
    setColSizes();

    Init();
    mrTreeView.set_selection_mode(SelectionMode::Multiple);
}

void ScCondFormatManagerWindow::Init()
{
    mrTreeView.freeze();

    if (mpFormatList)
    {
        int nRow = 0;
        OUString sRangeStr;
        for(const auto& rItem : *mpFormatList)
        {
            const ScRangeList& aRange = rItem->GetRange();
            aRange.Format(sRangeStr, ScRefFlags::VALID, mrDoc, mrDoc.GetAddressConvention());
            mrTreeView.append(OUString::number(rItem->GetKey()), sRangeStr);
            mrTreeView.set_text(
                nRow, ScCondFormatHelper::GetExpression(*rItem, aRange.GetTopLeftCorner()), 1);
            ++nRow;
        }
    }

    mrTreeView.thaw();

    if (mpFormatList && !mpFormatList->empty())
        mrTreeView.select(0);
}

void ScCondFormatManagerWindow::DeleteSelection()
{
    auto aSelectedRows = mrTreeView.get_selected_rows();
    std::sort(aSelectedRows.begin(), aSelectedRows.end());
    for (auto it = aSelectedRows.rbegin(); it != aSelectedRows.rend(); ++it)
    {
        sal_Int32 nIndex = mrTreeView.get_id(*it).toInt32();
        mpFormatList->erase(nIndex);
        mrTreeView.remove(*it);
    }
}

void ScCondFormatManagerWindow::MoveSelection(const bool bUp)
{
    const int nSelectedEntry = mrTreeView.get_selected_index();
    const int nTargetEntry = bUp ? nSelectedEntry - 1 : nSelectedEntry + 1;

    // tdf#148154 - nothing selected or the entry is already at the top/bottom of the list
    if (nSelectedEntry == -1 || nTargetEntry < 0 || nTargetEntry >= mrTreeView.n_children())
        return;

    // tdf#148154 - swap the keys of the conditional formats to change their priority
    const OUString aSelectedId = mrTreeView.get_id(nSelectedEntry);
    const OUString aTargetId = mrTreeView.get_id(nTargetEntry);
    mpFormatList->SwapKeys(aSelectedId.toUInt32(), aTargetId.toUInt32());

    // tdf#148154 - swap the entries and reassign the ids to match the swapped keys
    mrTreeView.swap(nSelectedEntry, nTargetEntry);
    mrTreeView.set_id(nSelectedEntry, aSelectedId);
    mrTreeView.set_id(nTargetEntry, aTargetId);

    // tdf#148154 - update the selection to the new position of the entry
    mrTreeView.unselect_all();
    mrTreeView.select(nTargetEntry);
    mrTreeView.scroll_to_row(nTargetEntry);
}

ScConditionalFormat* ScCondFormatManagerWindow::GetSelection()
{
    int nEntry = mrTreeView.get_selected_index();
    if (nEntry == -1)
        return nullptr;

    sal_Int32 nIndex = mrTreeView.get_id(nEntry).toInt32();
    return mpFormatList->GetFormat(nIndex);
}

void ScCondFormatManagerWindow::setColSizes()
{
    std::vector<int> aWidths
    {
        o3tl::narrowing<int>(mrTreeView.get_size_request().Width() / 2)
    };
    mrTreeView.set_column_fixed_widths(aWidths);
}

ScCondFormatManagerDlg::ScCondFormatManagerDlg(weld::Window* pParent, ScDocument& rDoc,
                                               const ScConditionalFormatList* pFormatList)
    : GenericDialogController(pParent, u"modules/scalc/ui/condformatmanager.ui"_ustr,
                              u"CondFormatManager"_ustr)
    , m_bModified(false)
    , m_xFormatList(pFormatList ? new ScConditionalFormatList(*pFormatList) : nullptr)
    , m_xBtnAdd(m_xBuilder->weld_button(u"add"_ustr))
    , m_xBtnRemove(m_xBuilder->weld_button(u"remove"_ustr))
    , m_xBtnEdit(m_xBuilder->weld_button(u"edit"_ustr))
    , m_xBtnUp(m_xBuilder->weld_button(u"up"_ustr))
    , m_xBtnDown(m_xBuilder->weld_button(u"down"_ustr))
    , m_xTreeView(m_xBuilder->weld_tree_view(u"CONTAINER"_ustr))
    , m_xCtrlManager(new ScCondFormatManagerWindow(*m_xTreeView, rDoc, m_xFormatList.get()))
{
    m_xBtnRemove->connect_clicked(LINK(this, ScCondFormatManagerDlg, RemoveBtnHdl));
    m_xBtnEdit->connect_clicked(LINK(this, ScCondFormatManagerDlg, EditBtnClickHdl));
    m_xBtnAdd->connect_clicked(LINK(this, ScCondFormatManagerDlg, AddBtnHdl));
    m_xBtnUp->connect_clicked(LINK(this, ScCondFormatManagerDlg, UpBtnHdl));
    m_xBtnDown->connect_clicked(LINK(this, ScCondFormatManagerDlg, DownBtnHdl));
    m_xTreeView->connect_selection_changed(LINK(this, ScCondFormatManagerDlg, SelectionChangedHdl));
    m_xTreeView->connect_item_activated(LINK(this, ScCondFormatManagerDlg, EditBtnHdl));

    SvtViewOptions aDlgOpt(EViewType::Dialog, u"CondFormatDialog"_ustr);
    if (aDlgOpt.Exists())
        m_xDialog->set_window_state(aDlgOpt.GetWindowState());

    UpdateButtonSensitivity();
}

ScCondFormatManagerDlg::~ScCondFormatManagerDlg()
{
   // tdf#101285 - Remember position of dialog
    SvtViewOptions aDlgOpt(EViewType::Dialog, u"CondFormatDialog"_ustr);
    aDlgOpt.SetWindowState(m_xDialog->get_window_state(vcl::WindowDataMask::Pos));
}

std::unique_ptr<ScConditionalFormatList> ScCondFormatManagerDlg::GetConditionalFormatList()
{
    return std::move(m_xFormatList);
}

void ScCondFormatManagerDlg::UpdateButtonSensitivity()
{
    bool bNewSensitivity = m_xFormatList && !m_xFormatList->empty();
    m_xBtnRemove->set_sensitive(bNewSensitivity);
    m_xBtnEdit->set_sensitive(bNewSensitivity);

    // tdf#148154 - moving is only possible for a single selected entry
    const bool bSingleSelection = m_xTreeView->count_selected_rows() == 1;
    const int nSelectedEntry = m_xTreeView->get_selected_index();
    // tdf#148154 - entry is already at the top/bottom of the list
    m_xBtnUp->set_sensitive(bSingleSelection && nSelectedEntry > 0);
    m_xBtnDown->set_sensitive(bSingleSelection && nSelectedEntry + 1 < m_xTreeView->n_children());
}

// Get the current conditional format selected.
//
ScConditionalFormat* ScCondFormatManagerDlg::GetCondFormatSelected()
{
    return m_xCtrlManager->GetSelection();
}

void ScCondFormatManagerDlg::Edit()
{
    ScConditionalFormat* pFormat = m_xCtrlManager->GetSelection();

    if (!pFormat)
        return;

    m_bModified = true;
    m_xDialog->response( DLG_RET_EDIT );
}

IMPL_LINK_NOARG(ScCondFormatManagerDlg, RemoveBtnHdl, weld::Button&, void)
{
    m_xCtrlManager->DeleteSelection();
    m_bModified = true;
    UpdateButtonSensitivity();
}

IMPL_LINK_NOARG(ScCondFormatManagerDlg, EditBtnClickHdl, weld::Button&, void)
{
    Edit();
}

IMPL_LINK_NOARG(ScCondFormatManagerDlg, EditBtnHdl, const weld::TreeIter&, bool)
{
    Edit();
    return true;
}

IMPL_LINK_NOARG(ScCondFormatManagerDlg, AddBtnHdl, weld::Button&, void)
{
    m_bModified = true;
    m_xDialog->response( DLG_RET_ADD );
}

IMPL_LINK_NOARG(ScCondFormatManagerDlg, UpBtnHdl, weld::Button&, void)
{
    m_xCtrlManager->MoveSelection(true);
    SetModified();
}

IMPL_LINK_NOARG(ScCondFormatManagerDlg, DownBtnHdl, weld::Button&, void)
{
    m_xCtrlManager->MoveSelection(false);
    SetModified();
}

IMPL_LINK_NOARG(ScCondFormatManagerDlg, SelectionChangedHdl, weld::ItemView&, void)
{
    UpdateButtonSensitivity();
}

void ScCondFormatManagerDlg::SetModified()
{
    m_bModified = true;
    UpdateButtonSensitivity();
}

bool ScCondFormatManagerDlg::CondFormatsChanged() const
{
    return m_bModified;
}

/* vim:set shiftwidth=4 softtabstop=4 expandtab: */
