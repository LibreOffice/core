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

#include <compareoptionsdlg.hxx>

#include <comphelper/configuration.hxx>
#include <officecfg/Office/Writer.hxx>

SwCompareOptionsDlg::SwCompareOptionsDlg(weld::Window* pParent)
    : GenericDialogController(pParent, u"modules/swriter/ui/compareoptionsdialog.ui"_ustr,
                              u"CompareOptionsDialog"_ustr)
    , m_xTables(m_xBuilder->weld_check_button(u"tables"_ustr))
    , m_xTextFrames(m_xBuilder->weld_check_button(u"textframes"_ustr))
    , m_xHeadersFooters(m_xBuilder->weld_check_button(u"headersfooters"_ustr))
    , m_xFootnotesEndnotes(m_xBuilder->weld_check_button(u"footnotesendnotes"_ustr))
    , m_xFormatting(m_xBuilder->weld_check_button(u"formatting"_ustr))
    , m_xMovedText(m_xBuilder->weld_check_button(u"movedtext"_ustr))
    , m_xAuthor(m_xBuilder->weld_entry(u"author"_ustr))
    , m_xOk(m_xBuilder->weld_button(u"ok"_ustr))
{
    m_xTables->set_active(officecfg::Office::Writer::Comparison::CompareTables::get());
    m_xTextFrames->set_active(officecfg::Office::Writer::Comparison::CompareTextFrames::get());
    m_xHeadersFooters->set_active(
        officecfg::Office::Writer::Comparison::CompareHeadersFooters::get());
    m_xFootnotesEndnotes->set_active(
        officecfg::Office::Writer::Comparison::CompareFootnotesEndnotes::get());
    m_xFormatting->set_active(officecfg::Office::Writer::Comparison::CompareFormatting::get());
    m_xMovedText->set_active(officecfg::Office::Writer::Comparison::DetectMovedText::get());
    m_xAuthor->set_text(officecfg::Office::Writer::Comparison::Author::get());

    m_xOk->connect_clicked(LINK(this, SwCompareOptionsDlg, OkHdl));
}

IMPL_LINK_NOARG(SwCompareOptionsDlg, OkHdl, weld::Button&, void)
{
    std::shared_ptr<comphelper::ConfigurationChanges> pChanges(
        comphelper::ConfigurationChanges::create());
    officecfg::Office::Writer::Comparison::CompareTables::set(m_xTables->get_active(), pChanges);
    officecfg::Office::Writer::Comparison::CompareTextFrames::set(m_xTextFrames->get_active(),
                                                                  pChanges);
    officecfg::Office::Writer::Comparison::CompareHeadersFooters::set(
        m_xHeadersFooters->get_active(), pChanges);
    officecfg::Office::Writer::Comparison::CompareFootnotesEndnotes::set(
        m_xFootnotesEndnotes->get_active(), pChanges);
    officecfg::Office::Writer::Comparison::CompareFormatting::set(m_xFormatting->get_active(),
                                                                  pChanges);
    officecfg::Office::Writer::Comparison::DetectMovedText::set(m_xMovedText->get_active(),
                                                                pChanges);
    officecfg::Office::Writer::Comparison::Author::set(m_xAuthor->get_text().trim(), pChanges);
    pChanges->commit();

    m_xDialog->response(RET_OK);
}

/* vim:set shiftwidth=4 softtabstop=4 expandtab cinoptions=b1,g0,N-s cinkeys+=0=break: */
