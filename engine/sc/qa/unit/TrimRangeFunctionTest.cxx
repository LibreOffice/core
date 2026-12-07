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

#include "helper/FunctionTestBase.hxx"

#include <address.hxx>
#include <document.hxx>

// The second sheet holds the data that the whole row cases read.
class TrimRangeFunctionTest : public FunctionTestBase
{
};

CPPUNIT_TEST_FIXTURE(TrimRangeFunctionTest, testTrimRangeXlsxRoundTrip)
{
    createScDoc("functions/spreadsheet/xlsx/TrimRangeFixture.xlsx");

    checkVerdicts("on import");
    checkVerdictsThroughRoundTrip(TestFilter::XLSX);
}

CPPUNIT_TEST_FIXTURE(TrimRangeFunctionTest, testTrimRangeOdsRoundTrip)
{
    createScDoc("functions/spreadsheet/xlsx/TrimRangeFixture.xlsx");

    checkVerdictsThroughRoundTrip(TestFilter::ODS);
}

/* vim:set shiftwidth=4 softtabstop=4 expandtab cinoptions=b1,g0,N-s cinkeys+=0=break: */
