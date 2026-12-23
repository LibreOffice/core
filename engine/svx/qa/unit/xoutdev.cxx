/* -*- Mode: C++; tab-width: 4; indent-tabs-mode: nil; c-basic-offset: 4 -*- */
/*
 * This file is part of the Collabora Office project.
 *
 * This Source Code Form is subject to the terms of the Mozilla Public
 * License, v. 2.0. If a copy of the MPL was not distributed with this
 * file, You can obtain one at http://mozilla.org/MPL/2.0/.
 */

#include <test/unoapi_test.hxx>

#include <com/sun/star/drawing/XDrawPagesSupplier.hpp>
#include <com/sun/star/beans/XPropertySet.hpp>
#include <cpo/uno/TypeClass.hpp>

#include <sal/types.h>
#include <tools/stream.hxx>
#include <unotools/tempfile.hxx>
#include <vcl/graph.hxx>
#include <vcl/graphicfilter.hxx>
#include <svx/unomid.hxx>
#include <svx/xdash.hxx>
#include <svx/xflhtit.hxx>
#include <svx/xhatch.hxx>
#include <svx/xlndsit.hxx>
#include <svx/xoutbmp.hxx>
#include <vcl/filter/PDFiumLibrary.hxx>
#include <docmodel/uno/UnoComplexColor.hxx>

using namespace com::sun::star;
using namespace ::cpo;

class XOutdevTest : public UnoApiTest
{
public:
    XOutdevTest()
        : UnoApiTest(u"svx/qa/unit/data/"_ustr)
    {
    }
};

CPPUNIT_TEST_FIXTURE(XOutdevTest, testPdfGraphicExport)
{
    auto pPdfium = vcl::pdf::PDFiumLibrary::get();
    if (!pPdfium)
    {
        return;
    }

    // Import the graphic.
    Graphic aGraphic;
    OUString aURL = createFileURL(u"graphic.pdf");
    SvFileStream aStream(aURL, StreamMode::READ);
    CPPUNIT_ASSERT_EQUAL(ERRCODE_NONE,
                         GraphicFilter::GetGraphicFilter().ImportGraphic(aGraphic, aURL, aStream));

    // Export it.
    XOutFlags const eFlags = XOutFlags::DontExpandFilename | XOutFlags::DontAddExtension
                             | XOutFlags::UseNativeIfPossible;
    OUString aTempURL = maTempFile.GetURL();
    XOutBitmap::WriteGraphic(aGraphic, aTempURL, u"pdf"_ustr, eFlags);

    // Assert that the output looks like a PDF.
    SvStream* pStream = maTempFile.GetStream(StreamMode::READ);
    CPPUNIT_ASSERT(pStream->TellEnd() > 5);
    sal_uInt8 sFirstBytes[5];
    pStream->ReadBytes(sFirstBytes, 5);
    CPPUNIT_ASSERT_EQUAL(static_cast<sal_uInt8>('%'), sFirstBytes[0]);
    CPPUNIT_ASSERT_EQUAL(static_cast<sal_uInt8>('P'), sFirstBytes[1]);
    CPPUNIT_ASSERT_EQUAL(static_cast<sal_uInt8>('D'), sFirstBytes[2]);
    CPPUNIT_ASSERT_EQUAL(static_cast<sal_uInt8>('F'), sFirstBytes[3]);
    CPPUNIT_ASSERT_EQUAL(static_cast<sal_uInt8>('-'), sFirstBytes[4]);
}

CPPUNIT_TEST_FIXTURE(XOutdevTest, testTdf60684)
{
    Graphic aGraphic;
    OUString aURL = createFileURL(u"tdf60684.jpg");
    SvFileStream aStream(aURL, StreamMode::READ);
    CPPUNIT_ASSERT_EQUAL(ERRCODE_NONE,
                         GraphicFilter::GetGraphicFilter().ImportGraphic(aGraphic, aURL, aStream));

    // Export it.
    XOutFlags const eFlags = XOutFlags::DontExpandFilename | XOutFlags::DontAddExtension
                             | XOutFlags::UseNativeIfPossible;
    OUString aTempURL = maTempFile.GetURL();
    XOutBitmap::WriteGraphic(aGraphic, aTempURL, u"png"_ustr, eFlags);

    SvStream* pStream = maTempFile.GetStream(StreamMode::READ);
    CPPUNIT_ASSERT(pStream->TellEnd() > 4);
    sal_uInt8 sFirstBytes[4];
    pStream->ReadBytes(sFirstBytes, 4);

    //Checks if the file's header matches a PNG's expected header
    CPPUNIT_ASSERT_EQUAL(static_cast<sal_uInt8>('P'), sFirstBytes[1]);
    CPPUNIT_ASSERT_EQUAL(static_cast<sal_uInt8>('N'), sFirstBytes[2]);
    CPPUNIT_ASSERT_EQUAL(static_cast<sal_uInt8>('G'), sFirstBytes[3]);
}

CPPUNIT_TEST_FIXTURE(XOutdevTest, testFillColorThemeUnoApi)
{
    // Given an empty Impress document with a (title) shape:
    loadFromURL(u"private:factory/simpress"_ustr);

    // When setting the theme index of the shape's fill color:
    uno::Reference<drawing::XDrawPagesSupplier> xPagesSupplier(mxComponent, uno::UNO_QUERY);
    uno::Reference<drawing::XDrawPage> xPage(xPagesSupplier->getDrawPages()->getDrawPageByIndex(0));
    uno::Reference<beans::XPropertySet> xShape(xPage->getByIndex(0), uno::UNO_QUERY);
    // Set theme color
    {
        model::ComplexColor aComplexColor;
        aComplexColor.setThemeColor(model::ThemeColorType::Accent1);
        aComplexColor.addTransformation({ model::TransformationType::LumMod, 2000 });
        aComplexColor.addTransformation({ model::TransformationType::LumOff, 8000 });
        xShape->setPropertyValue(u"FillComplexColor"_ustr,
                                 cpo::uno::Any(model::color::createXComplexColor(aComplexColor)));
    }

    // Then make sure the value we read back is the expected one:
    {
        uno::Reference<util::XComplexColor> xComplexColor;
        CPPUNIT_ASSERT(xShape->getPropertyValue(u"FillComplexColor"_ustr) >>= xComplexColor);
        CPPUNIT_ASSERT(xComplexColor.is());
        auto aComplexColor = model::color::getFromXComplexColor(xComplexColor);
        CPPUNIT_ASSERT_EQUAL(model::ThemeColorType::Accent1, aComplexColor.getThemeColorType());
        CPPUNIT_ASSERT_EQUAL(model::TransformationType::LumMod,
                             aComplexColor.getTransformations()[0].meType);
        CPPUNIT_ASSERT_EQUAL(static_cast<sal_Int32>(2000),
                             aComplexColor.getTransformations()[0].mnValue);
        CPPUNIT_ASSERT_EQUAL(model::TransformationType::LumOff,
                             aComplexColor.getTransformations()[1].meType);
        CPPUNIT_ASSERT_EQUAL(static_cast<sal_Int32>(8000),
                             aComplexColor.getTransformations()[1].mnValue);
    }
}

CPPUNIT_TEST_FIXTURE(XOutdevTest, testFillHatchDistanceIsUnoLong)
{
    // QueryValue puts Distance as a UNO long, which PutValue accepts
    const XFillHatchItem aItem(XHatch(COL_BLACK, css::drawing::HatchStyle_SINGLE, 250));
    cpo::uno::Any aValue;

    CPPUNIT_ASSERT(aItem.QueryValue(aValue, MID_HATCH_DISTANCE));
    CPPUNIT_ASSERT_EQUAL(cpo::uno::TypeClass_LONG, aValue.getValueTypeClass());
    XFillHatchItem aCopy;
    CPPUNIT_ASSERT(aCopy.PutValue(aValue, MID_HATCH_DISTANCE));
    CPPUNIT_ASSERT_EQUAL(tools::Long(250), aCopy.GetHatchValue().GetDistance());
}

CPPUNIT_TEST_FIXTURE(XOutdevTest, testLineDashLengthsAreUnoLongs)
{
    // QueryValue puts each length as a UNO long, truncated, which PutValue accepts
    const XLineDashItem aItem(XDash(css::drawing::DashStyle_RECT, 1, 150.7, 1, 250, 350));
    cpo::uno::Any aValue;

    CPPUNIT_ASSERT(aItem.QueryValue(aValue, MID_LINEDASH_DOTLEN));
    CPPUNIT_ASSERT_EQUAL(cpo::uno::TypeClass_LONG, aValue.getValueTypeClass());
    CPPUNIT_ASSERT_EQUAL(sal_Int32(150), aValue.get<sal_Int32>());
    XLineDashItem aCopy;
    CPPUNIT_ASSERT(aCopy.PutValue(aValue, MID_LINEDASH_DOTLEN));

    CPPUNIT_ASSERT(aItem.QueryValue(aValue, MID_LINEDASH_DASHLEN));
    CPPUNIT_ASSERT_EQUAL(cpo::uno::TypeClass_LONG, aValue.getValueTypeClass());
    CPPUNIT_ASSERT(aCopy.PutValue(aValue, MID_LINEDASH_DASHLEN));

    CPPUNIT_ASSERT(aItem.QueryValue(aValue, MID_LINEDASH_DISTANCE));
    CPPUNIT_ASSERT_EQUAL(cpo::uno::TypeClass_LONG, aValue.getValueTypeClass());
    CPPUNIT_ASSERT(aCopy.PutValue(aValue, MID_LINEDASH_DISTANCE));

    CPPUNIT_ASSERT_EQUAL(150.0, aCopy.GetDashValue().GetDotLen());
    CPPUNIT_ASSERT_EQUAL(250.0, aCopy.GetDashValue().GetDashLen());
    CPPUNIT_ASSERT_EQUAL(350.0, aCopy.GetDashValue().GetDistance());
}

/* vim:set shiftwidth=4 softtabstop=4 expandtab: */
