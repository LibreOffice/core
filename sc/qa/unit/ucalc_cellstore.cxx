/* -*- Mode: C++; tab-width: 4; indent-tabs-mode: nil; c-basic-offset: 4 -*- */
/*
 * This file is part of the LibreOffice project.
 *
 * This Source Code Form is subject to the terms of the Mozilla Public
 * License, v. 2.0. If a copy of the MPL was not distributed with this
 * file, You can obtain one at http://mozilla.org/MPL/2.0/.
 */

#include <sal/config.h>
#include "helper/qahelper.hxx"

#include <address.hxx>
#include <document.hxx>
#include <formulacell.hxx>
#include <mtvcellfunc.hxx>

/** Tests for the functions that walk the cell store of a column. */
class CellStoreTest : public ScUcalcTestBase
{
};

CPPUNIT_TEST_FIXTURE(CellStoreTest, testProcessFormulaEditTextRows)
{
    m_pDoc->InsertTab(0, u"Test"_ustr);

    // Two blocks of formula cells with an empty row in between.  The store
    // owns the cells.
    sc::CellStoreType aStore(10);
    for (SCROW nRow : { 1, 2, 3, 5, 6 })
        aStore.set(nRow, new ScFormulaCell(*m_pDoc, ScAddress(0, nRow, 0)));

    struct RowChecker
    {
        size_t mnCount = 0;

        void operator()(size_t nRow, const ScFormulaCell* pCell)
        {
            // The row passed must be the row of the cell passed.
            CPPUNIT_ASSERT_EQUAL(pCell->aPos.Row(), static_cast<SCROW>(nRow));
            ++mnCount;
        }

        void operator()(size_t /*nRow*/, const EditTextObject* /*pCell*/) {}
    };

    RowChecker aFunc;
    sc::ProcessFormulaEditText(aStore, aFunc);
    CPPUNIT_ASSERT_EQUAL(size_t(5), aFunc.mnCount);

    m_pDoc->DeleteTab(0);
}

CPPUNIT_PLUGIN_IMPLEMENT();

/* vim:set shiftwidth=4 softtabstop=4 expandtab: */
