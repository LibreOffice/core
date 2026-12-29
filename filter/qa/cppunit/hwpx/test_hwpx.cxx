/* -*- Mode: C++; tab-width: 4; indent-tabs-mode: nil; c-basic-offset: 4 -*- */
/*
 * This file is part of the LibreOffice project.
 *
 * This Source Code Form is subject to the terms of the Mozilla Public
 * License, v. 2.0. If a copy of the MPL was not distributed with this
 * file, You can obtain one at http://mozilla.org/MPL/2.0/.
 */

#include <sal/config.h>

#include <test/unoapi_test.hxx>

#include <com/sun/star/document/XExtendedFilterDetection.hpp>
#include <comphelper/propertyvalue.hxx>

using namespace com::sun::star;

namespace
{
class HwpxFilterTest : public UnoApiTest
{
public:
    HwpxFilterTest()
        : UnoApiTest(u"/filter/qa/cppunit/hwpx/data/"_ustr)
    {
    }
};

CPPUNIT_TEST_FIXTURE(HwpxFilterTest, testDetectExample)
{
    uno::Reference<document::XExtendedFilterDetection> xDetector(
        getMultiServiceFactory()->createInstance(u"com.sun.star.comp.Writer.HWPXImportFilter"_ustr),
        uno::UNO_QUERY_THROW);

    uno::Sequence<beans::PropertyValue> aDescriptor{ comphelper::makePropertyValue(
        u"URL"_ustr, createFileURL(u"example.hwpx")) };

    CPPUNIT_ASSERT_EQUAL(u"writer_HWPX"_ustr, xDetector->detect(aDescriptor));
}

CPPUNIT_TEST_FIXTURE(HwpxFilterTest, testRejectsNonZip)
{
    uno::Reference<document::XExtendedFilterDetection> xDetector(
        getMultiServiceFactory()->createInstance(u"com.sun.star.comp.Writer.HWPXImportFilter"_ustr),
        uno::UNO_QUERY_THROW);

    uno::Sequence<beans::PropertyValue> aDescriptor{ comphelper::makePropertyValue(
        u"URL"_ustr, createFileURL(u"not-hwpx.txt")) };

    CPPUNIT_ASSERT(xDetector->detect(aDescriptor).isEmpty());
}

CPPUNIT_TEST_FIXTURE(HwpxFilterTest, testRejectsWrongMime)
{
    uno::Reference<document::XExtendedFilterDetection> xDetector(
        getMultiServiceFactory()->createInstance(u"com.sun.star.comp.Writer.HWPXImportFilter"_ustr),
        uno::UNO_QUERY_THROW);

    uno::Sequence<beans::PropertyValue> aDescriptor{ comphelper::makePropertyValue(
        u"URL"_ustr, createFileURL(u"wrong-mime.hwpx")) };

    CPPUNIT_ASSERT(xDetector->detect(aDescriptor).isEmpty());
}

CPPUNIT_TEST_FIXTURE(HwpxFilterTest, testRejectsMissingSection)
{
    uno::Reference<document::XExtendedFilterDetection> xDetector(
        getMultiServiceFactory()->createInstance(u"com.sun.star.comp.Writer.HWPXImportFilter"_ustr),
        uno::UNO_QUERY_THROW);

    uno::Sequence<beans::PropertyValue> aDescriptor{ comphelper::makePropertyValue(
        u"URL"_ustr, createFileURL(u"missing-section.hwpx")) };

    CPPUNIT_ASSERT(xDetector->detect(aDescriptor).isEmpty());
}
}

CPPUNIT_PLUGIN_IMPLEMENT();
