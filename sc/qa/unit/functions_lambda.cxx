/* -*- Mode: C++; tab-width: 4; indent-tabs-mode: nil; c-basic-offset: 4; fill-column: 100 -*- */
/*
 * This file is part of the LibreOffice project.
 *
 * This Source Code Form is subject to the terms of the Mozilla Public
 * License, v. 2.0. If a copy of the MPL was not distributed with this
 * file, You can obtain one at http://mozilla.org/MPL/2.0/.
 */

#include "functions_test.hxx"

class LambdaFunctionsTest : public FunctionsTest
{
public:
    LambdaFunctionsTest();

    void testLambdaFormulasFODS();

    CPPUNIT_TEST_SUITE(LambdaFunctionsTest);
    CPPUNIT_TEST(testLambdaFormulasFODS);
    CPPUNIT_TEST_SUITE_END();
};

void LambdaFunctionsTest::testLambdaFormulasFODS()
{
    // FIXME: Sheet2.A10 '=LAMBDA(x, IF(ISOMITTED(x),12,5))()' result: '0', expected: '12'
    maIgnoredExportFunctions.insert(u"=LAMBDA(x, IF(ISOMITTED(x),12,5))()"_ustr);
    // FIXME: Sheet2.A39 '=LAMBDA(x,y,z, x + y + z)(7)' result: '0', expected: '7'
    maIgnoredExportFunctions.insert(u"=LAMBDA(x,y,z, x + y + z)(7)"_ustr);
    // FIXME: Sheet2.A40 '=LAMBDA(x,y,z, x & y & z)("xy")' result: '#VALUE!', expected: 'xy'
    maIgnoredExportFunctions.insert(u"=LAMBDA(x,y,z, x & y & z)(\"xy\")"_ustr);
    // FIXME: Sheet2.A47 '=LAMBDA(x, y, 0)' result: 'λ', expected: ''
    maIgnoredExportFunctions.insert(u"=LAMBDA(x, y, 0)"_ustr);

    OUString aDirectoryURL
        = m_directories.getURLFromSrc(u"/sc/qa/unit/data/functions/lambda/fods/");
    recursiveScan(
        test::pass, u"OpenDocument Spreadsheet Flat XML"_ustr, aDirectoryURL,
        u"com.sun.star.comp.filter.OdfFlatXml,,com.sun.star.comp.Calc.XMLOasisImporter,com.sun.star.comp.Calc.XMLOasisExporter,,,true"_ustr,
        FODS_FORMAT_TYPE, SotClipboardFormatId::NONE, 0, false);
}

LambdaFunctionsTest::LambdaFunctionsTest()
    : FunctionsTest()
{
}

CPPUNIT_TEST_SUITE_REGISTRATION(LambdaFunctionsTest);

CPPUNIT_PLUGIN_IMPLEMENT();

/* vim:set shiftwidth=4 softtabstop=4 expandtab: */
