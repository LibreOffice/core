/* -*- Mode: C++; tab-width: 4; indent-tabs-mode: nil; c-basic-offset: 4; fill-column: 100 -*- */
/*
 * This file is part of the LibreOffice project.
 *
 * This Source Code Form is subject to the terms of the Mozilla Public
 * License, v. 2.0. If a copy of the MPL was not distributed with this
 * file, You can obtain one at http://mozilla.org/MPL/2.0/.
 */

#include "functions_test.hxx"

class StatisticalFunctionsTest : public FunctionsTest
{
public:
    StatisticalFunctionsTest();

    void testStatisticalFormulasFODS();

    CPPUNIT_TEST_SUITE(StatisticalFunctionsTest);
    CPPUNIT_TEST(testStatisticalFormulasFODS);
    CPPUNIT_TEST_SUITE_END();

};

void StatisticalFunctionsTest::testStatisticalFormulasFODS()
{
    // FIXME: Sheet2.A10 '=COUNTIF($I$13:$I$15,0)' result: '2', expected: '3'
    maIgnoredExportFunctions.insert(u"=COUNTIF($I$13:$I$15,0)"_ustr);
    // FIXME: Sheet2.A11 '=COUNTIF($I$13:$I$15,"")' result: '2', expected: '3'
    maIgnoredExportFunctions.insert(u"=COUNTIF($I$13:$I$15,\"\")"_ustr);
    // FIXME: Sheet2.A10 '=COUNTIFS($I$13:$I$15,0)' result: '2', expected: '3'
    maIgnoredExportFunctions.insert(u"=COUNTIFS($I$13:$I$15,0)"_ustr);
    // FIXME: Sheet2.A11 '=COUNTIFS($I$13:$I$15,"")' result: '2', expected: '3'
    maIgnoredExportFunctions.insert(u"=COUNTIFS($I$13:$I$15,\"\")"_ustr);
    // FIXME: Sheet2.A49 '{=FORECAST.ETS.MULT(V31:V41,X8:X31,V8:V31,W3,W4,W5)}' result: '61.972929587150425', expected: '61.972929587150503'
    maIgnoredExportFunctions.insert(u"{=FORECAST.ETS.MULT(V31:V41,X8:X31,V8:V31,W3,W4,W5)}"_ustr);

    OUString aDirectoryURL = m_directories.getURLFromSrc(u"/sc/qa/unit/data/functions/statistical/fods/");
    recursiveScan(test::pass, u"OpenDocument Spreadsheet Flat XML"_ustr, aDirectoryURL,
            u"com.sun.star.comp.filter.OdfFlatXml,,com.sun.star.comp.Calc.XMLOasisImporter,com.sun.star.comp.Calc.XMLOasisExporter,,,true"_ustr,
            FODS_FORMAT_TYPE, SotClipboardFormatId::NONE, 0, false);
}

StatisticalFunctionsTest::StatisticalFunctionsTest():
    FunctionsTest()
{
}

CPPUNIT_TEST_SUITE_REGISTRATION(StatisticalFunctionsTest);

CPPUNIT_PLUGIN_IMPLEMENT();

/* vim:set shiftwidth=4 softtabstop=4 expandtab: */
