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

#include <sctiledrenderingtest.hxx>

#include <o3tl/unit_conversion.hxx>
#include <sfx2/viewsh.hxx>
#include <tools/gen.hxx>
#include <vcl/scheduler.hxx>

#include <address.hxx>
#include <document.hxx>
#include <docuno.hxx>
#include <sctestviewcallback.hxx>
#include <tabvwsh.hxx>

#include <algorithm>

CPPUNIT_TEST_FIXTURE(ScTiledRenderingTest, testResizedArrayInvalidation)
{
    ScModelObj* pModelObj = createDoc("empty.ods");
    CPPUNIT_ASSERT(pModelObj);
    ScTabViewShell* pView = dynamic_cast<ScTabViewShell*>(SfxViewShell::Current());
    CPPUNIT_ASSERT(pView);
    ScDocument* pDoc = pModelObj->GetDocument();
    CPPUNIT_ASSERT(pDoc);

    ScTestViewCallback aView;
    Scheduler::ProcessEventsToIdle();
    aView.m_aInvalidations.clear();

    // Enter a formula in A1 that fills A1:A5 once it is calculated.
    pView->SetCursor(0, 0);
    pView->EnterDataToCurrentCell(u"=SEQUENCE(5)"_ustr, true);
    Scheduler::ProcessEventsToIdle();

    // Paint the tile with A1; the formula should be calculated and its result
    // should spread to A5.
    getTile(pModelObj, 0, 0, 3840, 3840);
    Scheduler::ProcessEventsToIdle();
    CPPUNIT_ASSERT_EQUAL(1.0, pDoc->GetValue(ScAddress(0, 0, 0)));
    CPPUNIT_ASSERT_EQUAL(5.0, pDoc->GetValue(ScAddress(0, 4, 0)));

    // Every cell that the array filled should be invalidated.
    for (SCROW nRow = 1; nRow <= 4; ++nRow)
    {
        const tools::Rectangle aCell = pDoc->GetMMRect(0, nRow, 0, nRow, 0);
        const Point aCellCenter
            = o3tl::convert(aCell.Center(), o3tl::Length::mm100, o3tl::Length::twip);

        const bool bInvalidated = std::ranges::any_of(
            aView.m_aInvalidations, [&aCellCenter](const tools::Rectangle& rInvalidation)
            { return rInvalidation.Contains(aCellCenter); });

        CPPUNIT_ASSERT_MESSAGE(OString("row " + OString::number(nRow)).getStr(), bInvalidated);
    }
}

CPPUNIT_PLUGIN_IMPLEMENT();

/* vim:set shiftwidth=4 softtabstop=4 expandtab: */
