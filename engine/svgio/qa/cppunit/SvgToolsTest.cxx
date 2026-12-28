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

#include <sal/config.h>

#include <string_view>
#include <vector>

#include <cppunit/TestAssert.h>
#include <cppunit/TestFixture.h>
#include <cppunit/extensions/HelperMacros.h>

#include <basegfx/color/bcolor.hxx>
#include <basegfx/range/b2drange.hxx>
#include <rtl/ustring.hxx>

#include <SvgNumber.hxx>
#include <svgtools.hxx>

namespace
{
class TestTools : public CppUnit::TestFixture
{
    void testFilterMatrix();
    void testLocalUrl();
    void testUrlEndingAtBracket();
    void testUrlEndingAtQuote();
    void testColorEndingAtRgb();

public:
    CPPUNIT_TEST_SUITE(TestTools);
    CPPUNIT_TEST(testFilterMatrix);
    CPPUNIT_TEST(testLocalUrl);
    CPPUNIT_TEST(testUrlEndingAtBracket);
    CPPUNIT_TEST(testUrlEndingAtQuote);
    CPPUNIT_TEST(testColorEndingAtRgb);
    CPPUNIT_TEST_SUITE_END();
};

class TestInfoProvider : public svgio::svgreader::InfoProvider
{
public:
    basegfx::B2DRange getCurrentViewPort() const override { return {}; }
    double getCurrentFontSize() const override { return 12.0; }
    double getCurrentXHeight() const override { return 5.0; }
};

void TestTools::testFilterMatrix()
{
    TestInfoProvider aInfoProvider;
    // Without the fix in place, reading the values with an "x" never ended
    for (std::u16string_view aValue : { u"1 0.5", u" 1, 0.5 ", u"1 0.5 x", u"1 0.5 x 1" })
    {
        const std::vector<double> aResult
            = svgio::svgreader::readFilterMatrix(aValue, aInfoProvider);
        CPPUNIT_ASSERT_EQUAL(size_t(2), aResult.size());
        CPPUNIT_ASSERT_EQUAL(1.0, aResult[0]);
        CPPUNIT_ASSERT_EQUAL(0.5, aResult[1]);
    }
}

void TestTools::testLocalUrl()
{
    for (const OUString& rValue :
         { u"url(#a)"_ustr, u"url( #a)"_ustr, u"url(\"#a\")"_ustr, u"url('#a')"_ustr })
    {
        OUString aURL;
        CPPUNIT_ASSERT(svgio::svgreader::readLocalUrl(rValue, aURL));
        CPPUNIT_ASSERT_EQUAL(u"a"_ustr, aURL);
    }
}

void TestTools::testUrlEndingAtBracket()
{
    for (const OUString& rValue : { u"url("_ustr, u"url( "_ustr })
    {
        OUString aURL(u"old"_ustr);
        CPPUNIT_ASSERT(svgio::svgreader::readLocalUrl(rValue, aURL));
        CPPUNIT_ASSERT_EQUAL(OUString(), aURL);
    }
}

void TestTools::testUrlEndingAtQuote()
{
    for (const OUString& rValue : { u"url(\""_ustr, u"url('"_ustr, u"url(\" "_ustr })
    {
        OUString aURL(u"old"_ustr);
        CPPUNIT_ASSERT(svgio::svgreader::readLocalUrl(rValue, aURL));
        CPPUNIT_ASSERT_EQUAL(OUString(), aURL);
    }
}

void TestTools::testColorEndingAtRgb()
{
    basegfx::BColor aColor;
    svgio::svgreader::SvgNumber aOpacity;
    CPPUNIT_ASSERT(!svgio::svgreader::read_color(u"rgb"_ustr, aColor, aOpacity));
}

CPPUNIT_TEST_SUITE_REGISTRATION(TestTools);
}

/* vim:set shiftwidth=4 softtabstop=4 expandtab cinoptions=b1,g0,N-s cinkeys+=0=break: */
