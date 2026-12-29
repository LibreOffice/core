/* -*- Mode: C++; tab-width: 4; indent-tabs-mode: nil; c-basic-offset: 4; fill-column: 100 -*- */
/*
 * This file is part of the LibreOffice project.
 *
 * This Source Code Form is subject to the terms of the Mozilla Public
 * License, v. 2.0. If a copy of the MPL was not distributed with this
 * file, You can obtain one at http://mozilla.org/MPL/2.0/.
 */

#include "functions_test.hxx"

class AggregationFunctionsTest : public FunctionsTest
{
public:
    AggregationFunctionsTest();

    void testAggregationFormulasXLSX();

    CPPUNIT_TEST_SUITE(AggregationFunctionsTest);
    CPPUNIT_TEST(testAggregationFormulasXLSX);
    CPPUNIT_TEST_SUITE_END();
};

void AggregationFunctionsTest::testAggregationFormulasXLSX()
{
    OUString aDirectoryURL
        = m_directories.getURLFromSrc(u"/sc/qa/unit/data/functions/aggregation/xlsx/");
    recursiveScan(test::pass, u"Calc Office Open XML"_ustr, aDirectoryURL, OUString(),
                  XLSX_FORMAT_TYPE, SotClipboardFormatId::NONE, 0, false);
}

AggregationFunctionsTest::AggregationFunctionsTest()
    : FunctionsTest()
{
}

CPPUNIT_TEST_SUITE_REGISTRATION(AggregationFunctionsTest);

CPPUNIT_PLUGIN_IMPLEMENT();

/* vim:set shiftwidth=4 softtabstop=4 expandtab: */
