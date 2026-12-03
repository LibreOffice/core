/* -*- Mode: C++; tab-width: 4; indent-tabs-mode: nil; c-basic-offset: 4 -*- */
/*
 * This file is part of the Collabora Office project.
 *
 * This Source Code Form is subject to the terms of the Mozilla Public
 * License, v. 2.0. If a copy of the MPL was not distributed with this
 * file, You can obtain one at http://mozilla.org/MPL/2.0/.
 */

#include <sal/config.h>

#include "sdmodeltestbase.hxx"
#include <sdpage.hxx>
#include <com/sun/star/presentation/AnimationSpeed.hpp>
#include <com/sun/star/presentation/XPresentationPage.hpp>
#include <sdtiledrenderingtest.hxx>

#include <comphelper/processfactory.hxx>
#include <comphelper/scopeguard.hxx>
#include <comphelper/sequenceashashmap.hxx>
#include <comphelper/sequence.hxx>
#include <editeng/editobj.hxx>
#include <editeng/outlobj.hxx>
#include <editeng/colritem.hxx>
#include <editeng/eeitem.hxx>
#include <editeng/numitem.hxx>
#include <editeng/tstpitem.hxx>
#include <osl/process.h>
#include <unotools/saveopt.hxx>

#include <svx/svdotext.hxx>
#include <svx/svdograf.hxx>
#include <svx/svdogrp.hxx>
#include <svx/svdomedia.hxx>
#include <rtl/ustring.hxx>

#include <com/sun/star/drawing/BitmapMode.hpp>
#include <com/sun/star/drawing/FillStyle.hpp>
#include <com/sun/star/drawing/TextVerticalAdjust.hpp>
#include <com/sun/star/drawing/XDrawPage.hpp>
#include <com/sun/star/drawing/XDrawPagesSupplier.hpp>
#include <com/sun/star/drawing/ShapeCollection.hpp>
#include <com/sun/star/drawing/XShapeGrouper.hpp>
#include <com/sun/star/drawing/XMasterPagesSupplier.hpp>
#include <com/sun/star/drawing/EnhancedCustomShapeAdjustmentValue.hpp>
#include <com/sun/star/beans/XPropertySet.hpp>
#include <com/sun/star/awt/XBitmap.hpp>
#include <com/sun/star/graphic/XGraphic.hpp>
#include <com/sun/star/graphic/GraphicType.hpp>
#include <com/sun/star/style/TabStop.hpp>
#include <com/sun/star/style/XStyleFamiliesSupplier.hpp>
#include <com/sun/star/table/BorderLine2.hpp>
#include <com/sun/star/text/WritingMode2.hpp>
#include <com/sun/star/text/XTextColumns.hpp>

#include <svx/svdotable.hxx>
#include <vcl/filter/PDFiumLibrary.hxx>

using namespace css;
using namespace css::animations;
using namespace ::cpo;

class SdExportTest1 : public SdModelTestBase
{
public:
    SdExportTest1()
        : SdModelTestBase(u"/sd/qa/unit/data/"_ustr)
    {
    }

protected:
    uno::Reference<awt::XBitmap> getBitmapFromTable(OUString const& rName);
};

uno::Reference<awt::XBitmap> SdExportTest1::getBitmapFromTable(OUString const& rName)
{
    uno::Reference<awt::XBitmap> xBitmap;

    uno::Reference<css::lang::XMultiServiceFactory> xFactory(mxComponent, uno::UNO_QUERY);

    try
    {
        uno::Reference<container::XNameAccess> xBitmapTable(
            xFactory->createInstance(u"com.sun.star.drawing.BitmapTable"_ustr), uno::UNO_QUERY);
        cpo::uno::Any rValue = xBitmapTable->getByName(rName);
        if (rValue.has<uno::Reference<awt::XBitmap>>())
        {
            return rValue.get<uno::Reference<awt::XBitmap>>();
        }
    }
    catch (const cpo::uno::Exception& /*rEx*/)
    {
    }

    return xBitmap;
}

CPPUNIT_TEST_FIXTURE(SdExportTest1, testBackgroundImage)
{
    // Initial bug: N821567

    // Check if Slide background image is imported from PPTX and exported to PPTX, PPT and ODP correctly

    OUString bgImageName;
    createSdImpressDoc("pptx/n821567.pptx");

    // Check that imported background image from PPTX exists
    {
        uno::Reference<drawing::XDrawPagesSupplier> xDoc(mxComponent, uno::UNO_QUERY_THROW);
        CPPUNIT_ASSERT_EQUAL_MESSAGE("not exactly one page", static_cast<sal_Int32>(1),
                                     xDoc->getDrawPages()->getCount());
        uno::Reference<drawing::XDrawPage> xPage(getPage(0));

        uno::Reference<beans::XPropertySet> xPropertySet(xPage, uno::UNO_QUERY);
        cpo::uno::Any aAny = xPropertySet->getPropertyValue(u"Background"_ustr);
        if (aAny.has<uno::Reference<beans::XPropertySet>>())
        {
            uno::Reference<beans::XPropertySet> xBackgroundPropSet;
            aAny >>= xBackgroundPropSet;
            aAny = xBackgroundPropSet->getPropertyValue(u"FillBitmapName"_ustr);
            aAny >>= bgImageName;
        }
        CPPUNIT_ASSERT_EQUAL_MESSAGE("Slide Background is not imported from PPTX correctly",
                                     u"msFillBitmap 1"_ustr, bgImageName);

        uno::Reference<awt::XBitmap> xBitmap = getBitmapFromTable(bgImageName);
        CPPUNIT_ASSERT_MESSAGE("Slide Background Bitmap is missing when imported from PPTX",
                               xBitmap.is());
    }

    // Save as PPTX, reload and check again so we make sure exporting to PPTX is working correctly
    {
        saveAndReload(TestFilter::PPTX);
        uno::Reference<drawing::XDrawPagesSupplier> xDoc(mxComponent, uno::UNO_QUERY_THROW);
        CPPUNIT_ASSERT_EQUAL_MESSAGE("not exactly one page", static_cast<sal_Int32>(1),
                                     xDoc->getDrawPages()->getCount());
        uno::Reference<drawing::XDrawPage> xPage(getPage(0));

        uno::Reference<beans::XPropertySet> xPropertySet(xPage, uno::UNO_QUERY);
        cpo::uno::Any aAny = xPropertySet->getPropertyValue(u"Background"_ustr);
        if (aAny.hasValue())
        {
            uno::Reference<beans::XPropertySet> xBackgroundPropSet;
            aAny >>= xBackgroundPropSet;
            aAny = xBackgroundPropSet->getPropertyValue(u"FillBitmapName"_ustr);
            aAny >>= bgImageName;
        }
        CPPUNIT_ASSERT_EQUAL_MESSAGE("Slide Background is not exported from PPTX correctly",
                                     u"msFillBitmap 1"_ustr, bgImageName);

        uno::Reference<awt::XBitmap> xBitmap = getBitmapFromTable(bgImageName);
        CPPUNIT_ASSERT_MESSAGE("Slide Background Bitmap is missing when exported from PPTX",
                               xBitmap.is());
    }

    // Save as ODP, reload and check again so we make sure exporting and importing to ODP is working correctly
    {
        saveAndReload(TestFilter::ODP);
        uno::Reference<drawing::XDrawPagesSupplier> xDoc(mxComponent, uno::UNO_QUERY_THROW);
        CPPUNIT_ASSERT_EQUAL_MESSAGE("not exactly one page", static_cast<sal_Int32>(1),
                                     xDoc->getDrawPages()->getCount());
        uno::Reference<drawing::XDrawPage> xPage(getPage(0));

        uno::Reference<beans::XPropertySet> xPropertySet(xPage, uno::UNO_QUERY);
        cpo::uno::Any aAny = xPropertySet->getPropertyValue(u"Background"_ustr);
        if (aAny.hasValue())
        {
            uno::Reference<beans::XPropertySet> xBackgroundPropSet;
            aAny >>= xBackgroundPropSet;
            aAny = xBackgroundPropSet->getPropertyValue(u"FillBitmapName"_ustr);
            aAny >>= bgImageName;
        }
        CPPUNIT_ASSERT_EQUAL_MESSAGE(
            "Slide Background is not exported or imported from ODP correctly",
            u"msFillBitmap 1"_ustr, bgImageName);

        uno::Reference<awt::XBitmap> xBitmap = getBitmapFromTable(bgImageName);
        CPPUNIT_ASSERT_MESSAGE(
            "Slide Background Bitmap is missing when exported or imported from ODP", xBitmap.is());
    }
}

namespace
{
template <typename ItemValue, typename ItemType>
void checkFontAttributes(const SdrTextObj* pObj, ItemValue nVal, sal_uInt32 nId)
{
    CPPUNIT_ASSERT_MESSAGE("no object", pObj != nullptr);
    const EditTextObject& aEdit = pObj->GetOutlinerParaObject()->GetTextObject();
    std::vector<EECharAttrib> rLst;
    aEdit.GetCharAttribs(0, rLst);
    for (std::vector<EECharAttrib>::reverse_iterator it = rLst.rbegin(); it != rLst.rend(); ++it)
    {
        const ItemType* pAttrib = dynamic_cast<const ItemType*>((*it).pAttr);
        if (pAttrib && pAttrib->Which() == nId)
        {
            CPPUNIT_ASSERT_EQUAL(nVal, static_cast<ItemValue>(pAttrib->GetValue()));
        }
    }
}
}

CPPUNIT_TEST_FIXTURE(SdExportTest1, testTransparentBackground)
{
    createSdImpressDoc("odp/transparent_background.odp");
    saveAndReload(TestFilter::ODP);

    // The first text span has a transparent character background and the second one has yellow
    xmlDocUniquePtr pXmlDoc = parseExport(u"content.xml"_ustr);
    assertXPath(pXmlDoc, "//style:style[@style:family='text']/"
                         "style:text-properties[@fo:background-color='transparent']");
    assertXPath(pXmlDoc, "//style:style[@style:family='text']/"
                         "style:text-properties[@fo:background-color='#ffff00']");

    const SdrPage* pPage = GetPage(1);

    const SdrTextObj* pObj1 = DynCastSdrTextObj(pPage->GetObj(0));
    checkFontAttributes<Color, SvxColorItem>(pObj1, COL_TRANSPARENT, EE_CHAR_BKGCOLOR);

    const SdrTextObj* pObj2 = DynCastSdrTextObj(pPage->GetObj(1));
    checkFontAttributes<Color, SvxColorItem>(pObj2, COL_YELLOW, EE_CHAR_BKGCOLOR);
}

CPPUNIT_TEST_FIXTURE(SdExportTest1, testTdf162283)
{
    createSdImpressDoc("pptx/tdf162283.pptx");
    saveAndReload(TestFilter::PPT);

    uno::Reference<drawing::XDrawPage> xPage(getPage(0));
    uno::Reference<beans::XPropertySet> xPropSet(getShape(0, xPage));

    CPPUNIT_ASSERT(xPropSet.is());
    auto aGeomPropSeq = xPropSet->getPropertyValue(u"CustomShapeGeometry"_ustr)
                            .get<cpo::uno::Sequence<beans::PropertyValue>>();
    auto aGeomPropVec
        = comphelper::sequenceToContainer<std::vector<beans::PropertyValue>>(aGeomPropSeq);

    sal_Int32 nWidth = 0, nHeight = 0, nAdjValue = 0;

    auto aIt1 = std::find_if(
        aGeomPropVec.begin(), aGeomPropVec.end(),
        [](const beans::PropertyValue& rValue) { return rValue.Name == u"ViewBox"_ustr; });
    if (aIt1 != aGeomPropVec.end())
    {
        awt::Rectangle aViewBox;
        aIt1->Value >>= aViewBox;
        nWidth = aViewBox.Width;
        nHeight = aViewBox.Height;
    }

    auto aIt2 = std::find_if(
        aGeomPropVec.begin(), aGeomPropVec.end(),
        [](const beans::PropertyValue& rValue) { return rValue.Name == u"AdjustmentValues"_ustr; });
    if (aIt2 != aGeomPropVec.end())
    {
        cpo::uno::Sequence<drawing::EnhancedCustomShapeAdjustmentValue> aAdjustment;
        aIt2->Value >>= aAdjustment;
        aAdjustment[0].Value >>= nAdjValue;
    }

    CPPUNIT_ASSERT_EQUAL(sal_Int32(21600), nWidth);
    CPPUNIT_ASSERT_EQUAL(sal_Int32(21600), nHeight);
    CPPUNIT_ASSERT_EQUAL(sal_Int32(6688), nAdjValue);
}

CPPUNIT_TEST_FIXTURE(SdExportTest1, testDecorative)
{
    createSdImpressDoc("pptx/tdf141058-1.pptx");

    auto doTest = [this](OString const test) {
        ::std::set<OString> const decorative = {
            "Picture 6"_ostr,
            "Rectangle 7"_ostr,
            "Group 24"_ostr,
            "Connector: Elbow 9"_ostr,
            "Connector: Elbow 11"_ostr,
            "Connector: Elbow 14"_ostr,
            "Connector: Elbow 17"_ostr,
            "Straight Arrow Connector 21"_ostr,
            "Straight Arrow Connector 22"_ostr,
            "Straight Arrow Connector 23"_ostr,
        };

        uno::Reference<drawing::XDrawPage> const xPage(getPage(0));
        CPPUNIT_ASSERT_EQUAL_MESSAGE(test.getStr(), sal_Int32(5), xPage->getCount());
        auto nDecorative(0);
        auto nShapes(0);
        auto nInnerDecorative(0);
        auto nInnerShapes(0);
        for (auto i = xPage->getCount(); i != 0; --i)
        {
            uno::Reference<beans::XPropertySet> xShape(getShape(i - 1, xPage));
            uno::Reference<container::XNamed> xNamed(xShape, uno::UNO_QUERY);
            OString const name(OUStringToOString(xNamed->getName(), RTL_TEXTENCODING_UTF8));
            if (decorative.find(name) != decorative.end())
            {
                CPPUNIT_ASSERT_MESSAGE(OString(test + name).getStr(),
                                       xShape->getPropertyValue(u"Decorative"_ustr).get<bool>());
                ++nDecorative;
            }
            else
            {
                CPPUNIT_ASSERT_MESSAGE(OString(test + name).getStr(),
                                       !xShape->getPropertyValue(u"Decorative"_ustr).get<bool>());
                ++nShapes;
            }
            uno::Reference<drawing::XShapes> const xShapes(xShape, uno::UNO_QUERY);
            if (xShapes.is())
            {
                for (auto j = xShapes->getCount(); j != 0; --j)
                {
                    uno::Reference<drawing::XShape> xInnerShape(xShapes->getShapeByIndex(j - 1));
                    uno::Reference<container::XNamed> xInnerNamed(xInnerShape, uno::UNO_QUERY);
                    OString const innerName(
                        OUStringToOString(xInnerNamed->getName(), RTL_TEXTENCODING_UTF8));
                    if (decorative.find(innerName) != decorative.end())
                    {
                        CPPUNIT_ASSERT_MESSAGE(
                            OString(test + innerName).getStr(),
                            xInnerShape->getPropertyValue(u"Decorative"_ustr).get<bool>());
                        ++nInnerDecorative;
                    }
                    else
                    {
                        CPPUNIT_ASSERT_MESSAGE(
                            OString(test + innerName).getStr(),
                            !xInnerShape->getPropertyValue(u"Decorative"_ustr).get<bool>());
                        ++nInnerShapes;
                    }
                }
            }
        }
        CPPUNIT_ASSERT_EQUAL_MESSAGE(test.getStr(), static_cast<decltype(nDecorative)>(3),
                                     nDecorative);
        CPPUNIT_ASSERT_EQUAL_MESSAGE(test.getStr(), static_cast<decltype(nShapes)>(2), nShapes);
        CPPUNIT_ASSERT_EQUAL_MESSAGE(test.getStr(), static_cast<decltype(nInnerDecorative)>(7),
                                     nInnerDecorative);
        CPPUNIT_ASSERT_EQUAL_MESSAGE(test.getStr(), static_cast<decltype(nInnerShapes)>(16),
                                     nInnerShapes);
    };

    doTest("initial pptx load: "_ostr);

    saveAndReload(TestFilter::PPTX);
    doTest("reload OOXML: "_ostr);

    saveAndReload(TestFilter::ODP);
    doTest("reload ODF: "_ostr);
}

CPPUNIT_TEST_FIXTURE(SdExportTest1, testTdf142716)
{
    createSdImpressDoc("pptx/tdf142716.pptx");
    saveAndReload(TestFilter::PPTX);

    const SdrPage* pPage = GetPage(1);
    const SdrTextObj* pObj = DynCastSdrTextObj(pPage->GetObj(0));

    OUString sText = pObj->GetOutlinerParaObject()->GetTextObject().GetText(0);

    // Without fix "yyy" part will be lost.
    CPPUNIT_ASSERT_EQUAL(u"xxx and yyy"_ustr, sText);
}

CPPUNIT_TEST_FIXTURE(SdExportTest1, testMediaEmbedding)
{
    createSdImpressDoc("media_embedding.odp");
    saveAndReload(TestFilter::ODP);

    // The sound keeps the media type guessed from its file name
    xmlDocUniquePtr pXmlDoc = parseExport(u"content.xml"_ustr);
    assertXPath(pXmlDoc, "//draw:plugin[@xlink:href='Media/button-1.wav']", "mime-type",
                u"audio/x-wav");

    const SdrPage* pPage = GetPage(1);

    // Second object is a sound
    SdrMediaObj* pMediaObj = dynamic_cast<SdrMediaObj*>(pPage->GetObj(3));
    CPPUNIT_ASSERT_MESSAGE("missing media object", pMediaObj != nullptr);
    CPPUNIT_ASSERT_EQUAL(u"vnd.sun.star.Package:Media/button-1.wav"_ustr,
                         pMediaObj->getMediaProperties().getURL());
    CPPUNIT_ASSERT_EQUAL(u"audio/x-wav"_ustr, pMediaObj->getMediaProperties().getMimeType());
}

CPPUNIT_TEST_FIXTURE(SdExportTest1, testFillBitmapUnused)
{
    createSdImpressDoc("odp/fillbitmap2.odp");
    save(TestFilter::ODP);

    xmlDocUniquePtr pXmlDoc = parseExport(u"content.xml"_ustr);
    // shapes
    assertXPath(
        pXmlDoc,
        "//style:style[@style:family='graphic']/style:graphic-properties[@draw:fill='bitmap']", 1);
    assertXPath(
        pXmlDoc,
        "//style:style[@style:family='graphic']/style:graphic-properties[@draw:fill='bitmap']",
        "fill-image-name", u"nav_5f_up");
    assertXPath(
        pXmlDoc,
        "//style:style[@style:family='graphic']/style:graphic-properties[@draw:fill='solid']", 1);
    assertXPath(pXmlDoc,
                "//style:style[@style:family='graphic']/"
                "style:graphic-properties[@draw:fill='solid' and @draw:fill-image-name]",
                0);
    assertXPath(
        pXmlDoc,
        "//style:style[@style:family='graphic']/style:graphic-properties[@draw:fill='solid']",
        "fill-color", u"#808080");

    xmlDocUniquePtr pStyles = parseExport(u"styles.xml"_ustr);
    // master slide presentation style
    assertXPath(pStyles,
                "/office:document-styles/office:styles/style:style[@style:family='presentation' "
                "and @style:name='Default-background']/style:graphic-properties",
                "fill", u"bitmap");
    assertXPath(pStyles,
                "/office:document-styles/office:styles/style:style[@style:family='presentation' "
                "and @style:name='Default-background']/style:graphic-properties",
                "fill-image-name", u"nav_5f_up");
    assertXPath(pStyles,
                "/office:document-styles/office:styles/style:style[@style:family='presentation' "
                "and @style:name='Default_20_1-background']/style:graphic-properties",
                "fill", u"solid");
    assertXPath(pStyles,
                "/office:document-styles/office:styles/style:style[@style:family='presentation' "
                "and @style:name='Default_20_1-background']/style:graphic-properties",
                "fill-color", u"#808080");
    assertXPath(
        pStyles,
        "/office:document-styles/office:styles/style:style[@style:family='presentation' and "
        "@style:name='Default_20_1-background']/style:graphic-properties[@draw:fill-image-name]",
        0);
    // master slide drawing-page style
    assertXPath(pStyles,
                "/office:document-styles/office:automatic-styles/style:style[@style:name='Mdp1']/"
                "style:drawing-page-properties",
                "fill", u"bitmap");
    assertXPath(pStyles,
                "/office:document-styles/office:automatic-styles/style:style[@style:name='Mdp1']/"
                "style:drawing-page-properties",
                "fill-image-name", u"nav_5f_up");
    assertXPath(pStyles,
                "/office:document-styles/office:automatic-styles/style:style[@style:name='Mdp2']/"
                "style:drawing-page-properties",
                "fill", u"solid");
    assertXPath(pStyles,
                "/office:document-styles/office:automatic-styles/style:style[@style:name='Mdp2']/"
                "style:drawing-page-properties",
                "fill-color", u"#808080");
    assertXPath(pStyles,
                "/office:document-styles/office:automatic-styles/style:style[@style:name='Mdp2']/"
                "style:drawing-page-properties[@draw:fill-image-name]",
                0);

    // the named items
    assertXPath(pStyles, "/office:document-styles/office:styles/draw:fill-image", 1);
    assertXPath(pStyles, "/office:document-styles/office:styles/draw:fill-image", "name",
                u"nav_5f_up");
}

CPPUNIT_TEST_FIXTURE(SdExportTest1, testFdo84043)
{
    createSdImpressDoc("fdo84043.odp");
    saveAndReload(TestFilter::ODP);

    // the bug was duplicate attributes, causing crash in a build with asserts
    const SdrPage* pPage = GetPage(1);
    SdrObject const* pShape = pPage->GetObj(1);
    CPPUNIT_ASSERT_MESSAGE("no shape", pShape != nullptr);
}

CPPUNIT_TEST_FIXTURE(SdExportTest1, testTdf97630)
{
    createSdImpressDoc("fit-to-size.fodp");
    {
        uno::Reference<drawing::XDrawPage> xDP(getPage(0));

        drawing::TextFitToSizeType tmp;
        // text shapes
        uno::Reference<beans::XPropertySet> xShape0(xDP->getShapeByIndex(0));
        xShape0->getPropertyValue(u"TextFitToSize"_ustr) >>= tmp;
        CPPUNIT_ASSERT_EQUAL(drawing::TextFitToSizeType_NONE, tmp);
        uno::Reference<beans::XPropertySet> xShape1(xDP->getShapeByIndex(1));
        xShape1->getPropertyValue(u"TextFitToSize"_ustr) >>= tmp;
        CPPUNIT_ASSERT_EQUAL(drawing::TextFitToSizeType_PROPORTIONAL, tmp);
        uno::Reference<beans::XPropertySet> xShape2(xDP->getShapeByIndex(2));
        xShape2->getPropertyValue(u"TextFitToSize"_ustr) >>= tmp;
        CPPUNIT_ASSERT_EQUAL(drawing::TextFitToSizeType_ALLLINES, tmp);
        uno::Reference<beans::XPropertySet> xShape3(xDP->getShapeByIndex(3));
        xShape3->getPropertyValue(u"TextFitToSize"_ustr) >>= tmp;
        CPPUNIT_ASSERT_EQUAL(drawing::TextFitToSizeType_AUTOFIT, tmp);

        // fontworks
        uno::Reference<beans::XPropertySet> xShape4(xDP->getShapeByIndex(4));
        xShape4->getPropertyValue(u"TextFitToSize"_ustr) >>= tmp;
        CPPUNIT_ASSERT_EQUAL(drawing::TextFitToSizeType_NONE, tmp);
        uno::Reference<beans::XPropertySet> xShape5(xDP->getShapeByIndex(5));
        xShape5->getPropertyValue(u"TextFitToSize"_ustr) >>= tmp;
        CPPUNIT_ASSERT_EQUAL(drawing::TextFitToSizeType_ALLLINES, tmp);
    }

    saveAndReload(TestFilter::ODP);

    {
        uno::Reference<drawing::XDrawPage> xDP(getPage(0));

        drawing::TextFitToSizeType tmp;
        // text shapes
        uno::Reference<beans::XPropertySet> xShape0(xDP->getShapeByIndex(0));
        xShape0->getPropertyValue(u"TextFitToSize"_ustr) >>= tmp;
        CPPUNIT_ASSERT_EQUAL(drawing::TextFitToSizeType_NONE, tmp);
        uno::Reference<beans::XPropertySet> xShape1(xDP->getShapeByIndex(1));
        xShape1->getPropertyValue(u"TextFitToSize"_ustr) >>= tmp;
        CPPUNIT_ASSERT_EQUAL(drawing::TextFitToSizeType_PROPORTIONAL, tmp);
        uno::Reference<beans::XPropertySet> xShape2(xDP->getShapeByIndex(2));
        xShape2->getPropertyValue(u"TextFitToSize"_ustr) >>= tmp;
        CPPUNIT_ASSERT_EQUAL(drawing::TextFitToSizeType_PROPORTIONAL, tmp);
        uno::Reference<beans::XPropertySet> xShape3(xDP->getShapeByIndex(3));
        xShape3->getPropertyValue(u"TextFitToSize"_ustr) >>= tmp;
        CPPUNIT_ASSERT_EQUAL(drawing::TextFitToSizeType_AUTOFIT, tmp);

        // fontworks
        uno::Reference<beans::XPropertySet> xShape4(xDP->getShapeByIndex(4));
        xShape4->getPropertyValue(u"TextFitToSize"_ustr) >>= tmp;
        CPPUNIT_ASSERT_EQUAL(drawing::TextFitToSizeType_NONE, tmp);
        uno::Reference<beans::XPropertySet> xShape5(xDP->getShapeByIndex(5));
        xShape5->getPropertyValue(u"TextFitToSize"_ustr) >>= tmp;
        CPPUNIT_ASSERT_EQUAL(drawing::TextFitToSizeType_PROPORTIONAL, tmp);
    }

    xmlDocUniquePtr pXmlDoc = parseExport(u"content.xml"_ustr);
    // text shapes
    assertXPath(pXmlDoc,
                "//style:style[@style:family='presentation']/"
                "style:graphic-properties[@draw:fit-to-size='false' and "
                "@style:shrink-to-fit='false']",
                1);
    assertXPath(pXmlDoc,
                "//style:style[@style:family='presentation']/"
                "style:graphic-properties[@draw:fit-to-size='true' and "
                "@style:shrink-to-fit='false']",
                2);
    assertXPath(pXmlDoc,
                "//style:style[@style:family='presentation']/"
                "style:graphic-properties[@draw:fit-to-size='false' and "
                "@style:shrink-to-fit='true']",
                1);
    // fontworks
    assertXPath(pXmlDoc,
                "//style:style[@style:family='graphic']/"
                "style:graphic-properties[@draw:fit-to-size='false' and "
                "@style:shrink-to-fit='false']",
                1);
    assertXPath(pXmlDoc,
                "//style:style[@style:family='graphic']/"
                "style:graphic-properties[@draw:fit-to-size='true' and "
                "@style:shrink-to-fit='false']",
                1);
}

// A shape keeps the place its text sits in even while it holds no text.
CPPUNIT_TEST_FIXTURE(SdExportTest1, testEmptyShapeKeepsWhereItsTextSits)
{
    // Given a presentation whose notes frames hold no notes and keep their text at the top:
    createSdImpressDoc("ppt/FillPatterns.ppt");

    auto aNotesFrame = [this]() -> uno::Reference<beans::XPropertySet> {
        uno::Reference<presentation::XPresentationPage> xSlide(getPage(0), uno::UNO_QUERY_THROW);
        uno::Reference<drawing::XDrawPage> xNotes(xSlide->getNotesPage(), uno::UNO_SET_THROW);
        return uno::Reference<beans::XPropertySet>(xNotes->getByIndex(1), uno::UNO_QUERY_THROW);
    };
    CPPUNIT_ASSERT_EQUAL(drawing::TextVerticalAdjust_TOP,
                         aNotesFrame()
                             ->getPropertyValue(u"TextVerticalAdjust"_ustr)
                             .get<drawing::TextVerticalAdjust>());

    saveAndReload(TestFilter::PPT);

    // Without the fix in place, the saved file left the text of a frame that holds none in the
    // middle, so notes written into it afterwards would have started halfway down.
    CPPUNIT_ASSERT_EQUAL(drawing::TextVerticalAdjust_TOP,
                         aNotesFrame()
                             ->getPropertyValue(u"TextVerticalAdjust"_ustr)
                             .get<drawing::TextVerticalAdjust>());
}

// A master page states no text for a placeholder that the document left empty.
CPPUNIT_TEST_FIXTURE(SdExportTest1, testEmptyMasterPlaceholderStatesNoText)
{
    // Given a presentation whose masters hold outline placeholders with no text of their own:
    createSdImpressDoc("pptx/bnc887230.pptx");

    save(TestFilter::ODP);

    // Each of them is saved as a placeholder waiting for text.
    xmlDocUniquePtr pStyles = parseExport(u"styles.xml"_ustr);
    static constexpr OString aOutlinePlaceholders
        = "/office:document-styles/office:master-styles/style:master-page"
          "/draw:frame[@presentation:class='outline']"_ostr;
    assertXPath(pStyles, aOutlinePlaceholders + "[@presentation:placeholder='true']", 24);

    // Without the fix in place, the prompt that such a placeholder shows was saved as text of
    // the document, in the language of whoever saved the file.
    assertXPath(pStyles, aOutlinePlaceholders + "//text:p", 0);
}

// A shape keeps the name it was given.
CPPUNIT_TEST_FIXTURE(SdExportTest1, testShapeNameKeptInPpt)
{
    // Given a slide that holds a shape the user has named:
    createSdImpressDoc();
    uno::Reference<lang::XMultiServiceFactory> xFactory(mxComponent, uno::UNO_QUERY_THROW);
    uno::Reference<drawing::XShape> xRectangle(
        xFactory->createInstance(u"com.sun.star.drawing.RectangleShape"_ustr), uno::UNO_QUERY_THROW);
    xRectangle->setPosition(awt::Point(1000, 1000));
    xRectangle->setSize(awt::Size(5000, 3000));
    getPage(0)->add(xRectangle);
    uno::Reference<container::XNamed>(xRectangle, uno::UNO_QUERY_THROW)
        ->setName(u"The one to animate"_ustr);

    saveAndReload(TestFilter::PPT);

    // Without the accompanying fix in place, the saved file held no name for the shape, so the
    // shape came back without one and could no longer be found by it.
    uno::Reference<drawing::XDrawPage> xPage(getPage(0));
    OUString aName;
    for (sal_Int32 nShape = 0; nShape < xPage->getCount(); ++nShape)
    {
        uno::Reference<container::XNamed> xNamed(xPage->getByIndex(nShape), uno::UNO_QUERY_THROW);
        if (!xNamed->getName().isEmpty())
            aName = xNamed->getName();
    }
    CPPUNIT_ASSERT_EQUAL(u"The one to animate"_ustr, aName);
}

// A group keeps the name it was given.
CPPUNIT_TEST_FIXTURE(SdExportTest1, testGroupNameKeptInPpt)
{
    // Given a slide that holds a group of two shapes, which the user has named:
    createSdImpressDoc();
    uno::Reference<lang::XMultiServiceFactory> xFactory(mxComponent, uno::UNO_QUERY_THROW);
    uno::Reference<drawing::XShapes> xToGroup
        = drawing::ShapeCollection::create(comphelper::getProcessComponentContext());
    for (sal_Int32 nShape = 0; nShape < 2; ++nShape)
    {
        uno::Reference<drawing::XShape> xRectangle(
            xFactory->createInstance(u"com.sun.star.drawing.RectangleShape"_ustr),
            uno::UNO_QUERY_THROW);
        xRectangle->setPosition(awt::Point(1000 + nShape * 6000, 1000));
        xRectangle->setSize(awt::Size(5000, 3000));
        getPage(0)->add(xRectangle);
        xToGroup->add(xRectangle);
    }
    uno::Reference<drawing::XShapeGrouper> xGrouper(getPage(0), uno::UNO_QUERY_THROW);
    uno::Reference<container::XNamed>(xGrouper->group(xToGroup), uno::UNO_QUERY_THROW)
        ->setName(u"The pair"_ustr);

    saveAndReload(TestFilter::PPT);

    // Without the accompanying fix in place, the saved file held no name for the group, so the
    // group came back without one.
    uno::Reference<drawing::XDrawPage> xPage(getPage(0));
    OUString aNameOfTheGroup;
    for (sal_Int32 nShape = 0; nShape < xPage->getCount(); ++nShape)
    {
        uno::Reference<drawing::XShapes> xShapes(xPage->getByIndex(nShape), uno::UNO_QUERY);
        if (xShapes.is())
            aNameOfTheGroup
                = uno::Reference<container::XNamed>(xShapes, uno::UNO_QUERY_THROW)->getName();
    }
    CPPUNIT_ASSERT_EQUAL(u"The pair"_ustr, aNameOfTheGroup);
}

// A line that holds text carries its name once.
CPPUNIT_TEST_FIXTURE(SdExportTest1, testNamedLineWithTextKeepsOneName)
{
    // Given a slide that holds a line with text on it, which the user has named:
    createSdImpressDoc();
    uno::Reference<lang::XMultiServiceFactory> xFactory(mxComponent, uno::UNO_QUERY_THROW);
    uno::Reference<drawing::XShape> xLine(
        xFactory->createInstance(u"com.sun.star.drawing.LineShape"_ustr), uno::UNO_QUERY_THROW);
    xLine->setPosition(awt::Point(1000, 1000));
    xLine->setSize(awt::Size(5000, 0));
    getPage(0)->add(xLine);
    uno::Reference<container::XNamed>(xLine, uno::UNO_QUERY_THROW)->setName(u"The arrow"_ustr);
    uno::Reference<text::XText>(xLine, uno::UNO_QUERY_THROW)->setString(u"Here"_ustr);

    saveAndReload(TestFilter::PPT);

    // The text of a line is written as a shape of its own beside it, and the name belongs to
    // the line, so exactly one shape carries it. Without the accompanying fix in place the
    // line came back without its name.
    uno::Reference<drawing::XDrawPage> xPage(getPage(0));
    sal_Int32 nNamed = 0;
    for (sal_Int32 nShape = 0; nShape < xPage->getCount(); ++nShape)
    {
        uno::Reference<container::XNamed> xNamed(xPage->getByIndex(nShape), uno::UNO_QUERY_THROW);
        if (xNamed->getName() == u"The arrow")
            ++nNamed;
    }
    CPPUNIT_ASSERT_EQUAL(sal_Int32(1), nNamed);
}

// A table keeps the name it was given.
CPPUNIT_TEST_FIXTURE(SdExportTest1, testTableNameKeptInPpt)
{
    // Given a slide that holds a table the user has named:
    createSdImpressDoc();
    uno::Reference<lang::XMultiServiceFactory> xFactory(mxComponent, uno::UNO_QUERY_THROW);
    uno::Reference<drawing::XShape> xTable(
        xFactory->createInstance(u"com.sun.star.drawing.TableShape"_ustr), uno::UNO_QUERY_THROW);
    xTable->setPosition(awt::Point(1000, 1000));
    xTable->setSize(awt::Size(8000, 4000));
    getPage(0)->add(xTable);
    uno::Reference<container::XNamed>(xTable, uno::UNO_QUERY_THROW)->setName(u"The figures"_ustr);

    saveAndReload(TestFilter::PPT);

    // Without the accompanying fix in place, the saved file held no name for the table, so the
    // table came back without one.
    uno::Reference<drawing::XDrawPage> xPage(getPage(0));
    OUString aName;
    for (sal_Int32 nShape = 0; nShape < xPage->getCount(); ++nShape)
    {
        uno::Reference<container::XNamed> xNamed(xPage->getByIndex(nShape), uno::UNO_QUERY_THROW);
        if (!xNamed->getName().isEmpty())
            aName = xNamed->getName();
    }
    CPPUNIT_ASSERT_EQUAL(u"The figures"_ustr, aName);
}

// Text keeps the language of its east asian part.
CPPUNIT_TEST_FIXTURE(SdExportTest1, testEastAsianLanguageKeptInPpt)
{
    // Given a slide whose text is in English and whose east asian text is in Chinese:
    createSdImpressDoc();
    uno::Reference<beans::XPropertySet> xSlideProperties(getPage(0), uno::UNO_QUERY_THROW);
    xSlideProperties->setPropertyValue(u"Layout"_ustr, uno::Any(sal_Int16(0)));
    uno::Reference<text::XText>(getPage(0)->getByIndex(0), uno::UNO_QUERY_THROW)
        ->setString(u"The title"_ustr);

    auto aRun = [this]() -> uno::Reference<beans::XPropertySet> {
        return uno::Reference<beans::XPropertySet>(
            getRunFromParagraph(0, getParagraphFromShape(0, getShapeFromPage(0, 0))),
            uno::UNO_QUERY_THROW);
    };
    aRun()->setPropertyValue(u"CharLocale"_ustr,
                             uno::Any(lang::Locale(u"en"_ustr, u"US"_ustr, OUString())));
    aRun()->setPropertyValue(u"CharLocaleAsian"_ustr,
                             uno::Any(lang::Locale(u"zh"_ustr, u"CN"_ustr, OUString())));

    saveAndReload(TestFilter::PPT);

    // Without the accompanying fix in place, the file held one language for the whole text and
    // the reader gave it to the east asian part as well, so the Chinese read as English.
    CPPUNIT_ASSERT_EQUAL(
        u"zh"_ustr,
        aRun()->getPropertyValue(u"CharLocaleAsian"_ustr).get<lang::Locale>().Language);
    CPPUNIT_ASSERT_EQUAL(
        u"en"_ustr, aRun()->getPropertyValue(u"CharLocale"_ustr).get<lang::Locale>().Language);
}

// East asian text keeps its own language and the language of latin text beside it.
CPPUNIT_TEST_FIXTURE(SdExportTest1, testEastAsianTextKeepsBothItsLanguages)
{
    // Given a slide whose title is Japanese text, with Japanese as the east asian language and
    // English as the latin one:
    createSdImpressDoc();
    uno::Reference<beans::XPropertySet> xSlideProperties(getPage(0), uno::UNO_QUERY_THROW);
    xSlideProperties->setPropertyValue(u"Layout"_ustr, uno::Any(sal_Int16(0)));
    uno::Reference<text::XText>(getPage(0)->getByIndex(0), uno::UNO_QUERY_THROW)
        ->setString(u"\u3053\u3093\u306B\u3061\u306F"_ustr);

    auto aRun = [this]() -> uno::Reference<beans::XPropertySet> {
        return uno::Reference<beans::XPropertySet>(
            getRunFromParagraph(0, getParagraphFromShape(0, getShapeFromPage(0, 0))),
            uno::UNO_QUERY_THROW);
    };
    aRun()->setPropertyValue(u"CharLocale"_ustr,
                             uno::Any(lang::Locale(u"en"_ustr, u"US"_ustr, OUString())));
    aRun()->setPropertyValue(u"CharLocaleAsian"_ustr,
                             uno::Any(lang::Locale(u"ja"_ustr, u"JP"_ustr, OUString())));

    saveAndReload(TestFilter::PPT);

    // The file names the language of the text first, which is the Japanese one here, and the
    // language of the latin text second.
    CPPUNIT_ASSERT_EQUAL(
        u"ja"_ustr,
        aRun()->getPropertyValue(u"CharLocaleAsian"_ustr).get<lang::Locale>().Language);
    CPPUNIT_ASSERT_EQUAL(
        u"en"_ustr, aRun()->getPropertyValue(u"CharLocale"_ustr).get<lang::Locale>().Language);
}

// Text keeps its own language when the other language of its portion is of the same script.
CPPUNIT_TEST_FIXTURE(SdExportTest1, testTextKeepsItsLanguageBesideOneOfTheSameScript)
{
    // Given a slide whose title is German text, with English as the language of its east asian
    // text, which is written in a latin script just as the German is:
    createSdImpressDoc();
    uno::Reference<beans::XPropertySet> xSlideProperties(getPage(0), uno::UNO_QUERY_THROW);
    xSlideProperties->setPropertyValue(u"Layout"_ustr, uno::Any(sal_Int16(0)));
    uno::Reference<text::XText>(getPage(0)->getByIndex(0), uno::UNO_QUERY_THROW)
        ->setString(u"Der Titel"_ustr);

    auto aRun = [this]() -> uno::Reference<beans::XPropertySet> {
        return uno::Reference<beans::XPropertySet>(
            getRunFromParagraph(0, getParagraphFromShape(0, getShapeFromPage(0, 0))),
            uno::UNO_QUERY_THROW);
    };
    aRun()->setPropertyValue(u"CharLocale"_ustr,
                             uno::Any(lang::Locale(u"de"_ustr, u"DE"_ustr, OUString())));
    aRun()->setPropertyValue(u"CharLocaleAsian"_ustr,
                             uno::Any(lang::Locale(u"en"_ustr, u"US"_ustr, OUString())));

    saveAndReload(TestFilter::PPT);

    // The German text is still in German, and spell checking still has a language to work with.
    CPPUNIT_ASSERT_EQUAL(
        u"de"_ustr, aRun()->getPropertyValue(u"CharLocale"_ustr).get<lang::Locale>().Language);
}

// Text in a complex script keeps its language.
CPPUNIT_TEST_FIXTURE(SdExportTest1, testComplexScriptLanguageKeptInPpt)
{
    // Given a slide whose title is Arabic text, with English as the latin language and Arabic as
    // the language of complex text:
    createSdImpressDoc();
    uno::Reference<beans::XPropertySet> xSlideProperties(getPage(0), uno::UNO_QUERY_THROW);
    xSlideProperties->setPropertyValue(u"Layout"_ustr, uno::Any(sal_Int16(0)));
    uno::Reference<text::XText>(getPage(0)->getByIndex(0), uno::UNO_QUERY_THROW)
        ->setString(u"\u0645\u0631\u062D\u0628\u0627"_ustr);

    auto aRun = [this]() -> uno::Reference<beans::XPropertySet> {
        return uno::Reference<beans::XPropertySet>(
            getRunFromParagraph(0, getParagraphFromShape(0, getShapeFromPage(0, 0))),
            uno::UNO_QUERY_THROW);
    };
    aRun()->setPropertyValue(u"CharLocale"_ustr,
                             uno::Any(lang::Locale(u"en"_ustr, u"US"_ustr, OUString())));
    aRun()->setPropertyValue(u"CharLocaleComplex"_ustr,
                             uno::Any(lang::Locale(u"ar"_ustr, u"SA"_ustr, OUString())));

    saveAndReload(TestFilter::PPT);

    // The Arabic text is still in Arabic after the round trip, not in English.
    CPPUNIT_ASSERT_EQUAL(
        u"ar"_ustr,
        aRun()->getPropertyValue(u"CharLocaleComplex"_ustr).get<lang::Locale>().Language);
}

// A slide that the user arranges by hand keeps its placeholders.
CPPUNIT_TEST_FIXTURE(SdExportTest1, testSlideArrangedByHandKeepsItsPlaceholders)
{
    // Given a slide that holds the title and the subtitle of the presentation and is arranged by
    // hand rather than by one of the layouts:
    createSdImpressDoc();
    uno::Reference<beans::XPropertySet> xSlideProperties(getPage(0), uno::UNO_QUERY_THROW);
    xSlideProperties->setPropertyValue(u"Layout"_ustr, uno::Any(sal_Int16(0)));
    uno::Reference<text::XText>(getPage(0)->getByIndex(0), uno::UNO_QUERY_THROW)
        ->setString(u"The title"_ustr);
    uno::Reference<text::XText>(getPage(0)->getByIndex(1), uno::UNO_QUERY_THROW)
        ->setString(u"The subtitle"_ustr);
    xSlideProperties->setPropertyValue(u"Layout"_ustr, uno::Any(sal_Int16(20)));

    auto aShapeType = [this](sal_Int32 nShape) -> OUString {
        uno::Reference<drawing::XShape> xShape(getPage(0)->getByIndex(nShape),
                                               uno::UNO_QUERY_THROW);
        return xShape->getShapeType();
    };
    CPPUNIT_ASSERT_EQUAL(sal_Int32(2), getPage(0)->getCount());
    CPPUNIT_ASSERT_EQUAL(u"com.sun.star.presentation.TitleTextShape"_ustr, aShapeType(0));
    CPPUNIT_ASSERT_EQUAL(u"com.sun.star.presentation.SubtitleShape"_ustr, aShapeType(1));

    saveAndReload(TestFilter::PPT);

    // Without the accompanying fix in place, the saved slide named a layout with no room for
    // either one, so both came back as plain shapes that no longer follow the master.
    CPPUNIT_ASSERT_EQUAL(sal_Int32(2), getPage(0)->getCount());
    CPPUNIT_ASSERT_EQUAL(u"com.sun.star.presentation.TitleTextShape"_ustr, aShapeType(0));
    CPPUNIT_ASSERT_EQUAL(u"com.sun.star.presentation.SubtitleShape"_ustr, aShapeType(1));
}

// A slide that carries a layout of its own keeps it.
CPPUNIT_TEST_FIXTURE(SdExportTest1, testSlideKeepsTheLayoutItCarries)
{
    // Given a slide that carries the layout holding a title and four contents, with each of the
    // five filled in:
    createSdImpressDoc();
    uno::Reference<beans::XPropertySet> xSlideProperties(getPage(0), uno::UNO_QUERY_THROW);
    xSlideProperties->setPropertyValue(u"Layout"_ustr, uno::Any(sal_Int16(18)));
    CPPUNIT_ASSERT_EQUAL(sal_Int32(5), getPage(0)->getCount());
    for (sal_Int32 nShape = 0; nShape < 5; ++nShape)
    {
        uno::Reference<text::XText>(getPage(0)->getByIndex(nShape), uno::UNO_QUERY_THROW)
            ->setString(u"Some text"_ustr);
    }

    saveAndReload(TestFilter::PPT);

    // Without the accompanying fix in place, the four contents did not fit the layout the slide
    // carries, so the slide was saved with the layout for a single content and came back with
    // the other three contents as plain shapes.
    sal_Int16 nLayout = 0;
    uno::Reference<beans::XPropertySet>(getPage(0), uno::UNO_QUERY_THROW)
            ->getPropertyValue(u"Layout"_ustr)
        >>= nLayout;
    CPPUNIT_ASSERT_EQUAL(sal_Int16(18), nLayout);
    CPPUNIT_ASSERT_EQUAL(sal_Int32(5), getPage(0)->getCount());
}

// Each paragraph of a shape keeps the tab stops that go with its own indent.
CPPUNIT_TEST_FIXTURE(SdExportTest1, testPptParagraphKeepsTheTabStopsOfItsIndent)
{
    // Given a presentation whose three paragraphs are each indented one step further than the
    // one before, so that the tab stops of each start further to the right:
    createSdImpressDoc("ppt/indent_multiple_spacings.ppt");

    saveAndReload(TestFilter::PPT);

    // Without the accompanying fix in place, the tab stops of the first paragraph were written
    // as the tab stops of the whole shape, so the paragraph indented furthest came back with a
    // tab stop standing inside its own indent.
    const SdrPage* pPage = GetPage(1);
    SdrTextObj* pTextObject = DynCastSdrTextObj(pPage->GetObj(0));
    CPPUNIT_ASSERT(pTextObject);
    const EditTextObject& rText = pTextObject->GetOutlinerParaObject()->GetTextObject();
    const SvxTabStopItem* pTabStops = rText.GetParaAttribs(2).GetItem(EE_PARA_TABS);
    CPPUNIT_ASSERT(pTabStops);
    CPPUNIT_ASSERT(pTabStops->Count() > 0);
    CPPUNIT_ASSERT_EQUAL(sal_Int32(5080), (*pTabStops)[0].GetTabPos());
}

// A tab stop the user set survives, whatever distance it stands at.
CPPUNIT_TEST_FIXTURE(SdExportTest1, testPptKeepsTabStopsThatStandOnTheDefaultGrid)
{
    // Given a presentation whose default tab distance is 1250, and a paragraph with three tab
    // stops of its own, two of which stand on a multiple of that distance:
    createSdImpressDoc();
    uno::Reference<beans::XPropertySet>(mxComponent, uno::UNO_QUERY_THROW)
        ->setPropertyValue(u"TabStop"_ustr, uno::Any(sal_Int32(1250)));
    uno::Reference<beans::XPropertySet> xSlideProperties(getPage(0), uno::UNO_QUERY_THROW);
    xSlideProperties->setPropertyValue(u"Layout"_ustr, uno::Any(sal_Int16(1)));
    uno::Reference<text::XText> xText(getPage(0)->getByIndex(1), uno::UNO_QUERY_THROW);
    xText->setString(u"The text"_ustr);
    uno::Sequence<style::TabStop> aTabStops{ { 2500, style::TabAlign_LEFT, 0, 0 },
                                             { 3000, style::TabAlign_CENTER, 0, 0 },
                                             { 5000, style::TabAlign_LEFT, 0, 0 } };
    uno::Reference<beans::XPropertySet>(getParagraphFromShape(0, getShapeFromPage(1, 0)),
                                        uno::UNO_QUERY_THROW)
        ->setPropertyValue(u"ParaTabStops"_ustr, uno::Any(aTabStops));

    saveAndReload(TestFilter::PPT);

    // Without the accompanying fix in place, the last of the three was taken for one the reader
    // lays out by itself and was left out of the file, so a tab went to the next default stop
    // instead of to the place the user set.
    const SdrPage* pPage = GetPage(1);
    SdrTextObj* pTextObject = DynCastSdrTextObj(pPage->GetObj(1));
    CPPUNIT_ASSERT(pTextObject);
    const EditTextObject& rText = pTextObject->GetOutlinerParaObject()->GetTextObject();
    const SvxTabStopItem* pTabStops = rText.GetParaAttribs(0).GetItem(EE_PARA_TABS);
    CPPUNIT_ASSERT(pTabStops);
    bool bHoldsTheLastOne = false;
    for (sal_uInt16 nStop = 0; nStop < pTabStops->Count(); ++nStop)
    {
        // The file counts in coarser units than the document does, so the stop comes back a
        // unit or two away from where it was set.
        if (std::abs((*pTabStops)[nStop].GetTabPos() - 5000) <= 2)
            bHoldsTheLastOne = true;
    }
    CPPUNIT_ASSERT(bHoldsTheLastOne);
}

// Each paragraph keeps the tab stops of its own indent over more than one save.
CPPUNIT_TEST_FIXTURE(SdExportTest1, testPptParagraphKeepsItsTabStopsOverASecondSave)
{
    // Given a presentation whose default tab distance is 1250, which the file counts in coarser
    // units and gives back a little smaller, and a shape whose three paragraphs are each
    // indented further than the one before:
    createSdImpressDoc();
    uno::Reference<beans::XPropertySet>(mxComponent, uno::UNO_QUERY_THROW)
        ->setPropertyValue(u"TabStop"_ustr, uno::Any(sal_Int32(1250)));
    uno::Reference<lang::XMultiServiceFactory> xFactory(mxComponent, uno::UNO_QUERY_THROW);
    uno::Reference<drawing::XShape> xRectangle(
        xFactory->createInstance(u"com.sun.star.drawing.RectangleShape"_ustr),
        uno::UNO_QUERY_THROW);
    xRectangle->setPosition(awt::Point(1000, 1000));
    xRectangle->setSize(awt::Size(15000, 5000));
    getPage(0)->add(xRectangle);
    uno::Reference<text::XText>(xRectangle, uno::UNO_QUERY_THROW)
        ->setString(u"One\nTwo\nThree"_ustr);
    for (sal_Int32 nParagraph = 0; nParagraph < 3; ++nParagraph)
    {
        uno::Reference<beans::XPropertySet>(getParagraphFromShape(nParagraph, xRectangle),
                                            uno::UNO_QUERY_THROW)
            ->setPropertyValue(u"ParaLeftMargin"_ustr, uno::Any(nParagraph * sal_Int32(3000)));
    }

    saveAndReload(TestFilter::PPT);
    saveAndReload(TestFilter::PPT);

    // Without the accompanying fix in place, the stops the reader had laid out were taken for
    // stops of the user on the second save, so from then on every paragraph carried the stops
    // of the first one, which stand inside the indent of the last paragraph.
    const SdrPage* pPage = GetPage(1);
    const SvxTabStopItem* pTabStops = nullptr;
    for (size_t nObject = 0; nObject < pPage->GetObjCount(); ++nObject)
    {
        SdrTextObj* pTextObject = DynCastSdrTextObj(pPage->GetObj(nObject));
        if (!pTextObject || !pTextObject->GetOutlinerParaObject())
            continue;
        const EditTextObject& rText = pTextObject->GetOutlinerParaObject()->GetTextObject();
        if (rText.GetParagraphCount() == 3)
            pTabStops = rText.GetParaAttribs(2).GetItem(EE_PARA_TABS);
    }
    CPPUNIT_ASSERT(pTabStops);
    // The paragraph keeps a stop at its own beginning, and the first one past that is the one a
    // tab takes the text to.
    sal_Int32 nFirstStop = 0;
    for (sal_uInt16 nStop = 0; nStop < pTabStops->Count() && nFirstStop == 0; ++nStop)
        nFirstStop = (*pTabStops)[nStop].GetTabPos();
    CPPUNIT_ASSERT_GREATER(sal_Int32(6000), nFirstStop);
}

CPPUNIT_TEST_FIXTURE(SdExportTest1, testImpressPasswordExport)
{
    std::vector<TestFilter> vFormat{ TestFilter::ODP, TestFilter::PPTX };

    for (size_t i = 0; i < vFormat.size(); i++)
    {
        createSdImpressDoc();

        saveAndReload(vFormat[i], /*pPassword*/ "test");
    }
}

// A list counted in Hebrew letters keeps its numbers.
CPPUNIT_TEST_FIXTURE(SdExportTest1, testHebrewNumberedListKeepsItsNumbers)
{
    // Given a presentation whose lines are counted in Hebrew letters, each followed by a minus:
    createSdImpressDoc("ppt/tdf77747.ppt");

    saveAndReload(TestFilter::PPT);

    SdrTextObj* pText = DynCastSdrTextObj(GetPage(1)->GetObj(0));
    CPPUNIT_ASSERT(pText);
    const SvxNumBulletItem* pNumbering
        = pText->GetOutlinerParaObject()->GetTextObject().GetParaAttribs(0).GetItem(
            EE_PARA_NUMBULLET);
    CPPUNIT_ASSERT(pNumbering);

    // Without the fix in place, the saved file said nothing of the way the lines are counted,
    // so they came back with a bullet in front of them instead of a letter.
    CPPUNIT_ASSERT_EQUAL(SVX_NUM_NUMBER_HEBREW,
                         pNumbering->GetNumRule().GetLevel(0).GetNumberingType());
    CPPUNIT_ASSERT_EQUAL(u"-"_ustr, pNumbering->GetNumRule().GetLevel(0).GetSuffix());
}

CPPUNIT_TEST_FIXTURE(SdExportTest1, testDrawPasswordExport)
{
    createSdDrawDoc();

    saveAndReload(TestFilter::ODG, /*pPassword*/ "test");
}

CPPUNIT_TEST_FIXTURE(SdExportTest1, testCool16078_placeholderOutlineToODF)
{
    // Given the same outline the OOXML export test uses - a frame with two holes, one of them
    // round, and a second <a:path> holding a triangle that crosses the round one:
    createSdImpressDoc("pptx/custgeom-placeholder.pptx");
    save(TestFilter::ODP);

    // ODF states it as a child of the frame, so that a placeholder keeps its outline here too.
    xmlDocUniquePtr pXmlDoc = parseExport(u"content.xml"_ustr);
    static constexpr OString aPath
        = "//draw:frame[@presentation:class='graphic']/coext:graphic-clip-poly"_ostr;
    assertXPath(pXmlDoc, aPath, 1);

    // Three contours, the same three the OOXML side writes: the second path adds none of its own,
    // its triangle taking a piece of the round hole back instead. A contour begins at each M of the
    // svg:d.
    const OUString aOutline = getXPath(pXmlDoc, aPath, "d");
    CPPUNIT_ASSERT_EQUAL(sal_Int32(3),
                         aOutline.getLength()
                             - aOutline.replaceAll(u"M"_ustr, u""_ustr).getLength());
    // The frame's own corner, where the outline starts.
    CPPUNIT_ASSERT(aOutline.startsWith("M0 0"));
}

// A slide that plays no sound keeps advancing the way it did.
// The picture a notes page shows of its slide belongs to the page.
CPPUNIT_TEST_FIXTURE(SdExportTest1, testNotesPictureStaysThePageOwn)
{
    // Given a presentation with a notes page for every slide:
    createSdImpressDoc("ppt/FillPatterns.ppt");

    saveAndReload(TestFilter::PPT);

    uno::Reference<presentation::XPresentationPage> xSlide(getPage(0), uno::UNO_QUERY_THROW);
    uno::Reference<drawing::XDrawPage> xNotes(xSlide->getNotesPage(), uno::UNO_SET_THROW);
    uno::Reference<beans::XPropertySet> xPicture(xNotes->getByIndex(0), uno::UNO_QUERY_THROW);
    CPPUNIT_ASSERT_EQUAL(
        u"com.sun.star.presentation.PageShape"_ustr,
        uno::Reference<drawing::XShape>(xPicture, uno::UNO_QUERY_THROW)->getShapeType());

    // The picture keeps the place and the size the page gives it and is not there to be filled.
    // Without the fix in place it came back as a shape of its own, free to be moved, resized
    // and written into.
    CPPUNIT_ASSERT(xPicture->getPropertyValue(u"IsEmptyPresentationObject"_ustr).get<bool>());
    CPPUNIT_ASSERT(xPicture->getPropertyValue(u"IsPlaceholderDependent"_ustr).get<bool>());
    CPPUNIT_ASSERT(xPicture->getPropertyValue(u"SizeProtect"_ustr).get<bool>());
}

CPPUNIT_TEST_FIXTURE(SdExportTest1, testSilentSlideKeepsItsAdvance)
{
    // Given a presentation whose slide states no transition, no sound and no time to wait:
    createSdImpressDoc("ppt/FillPatterns.ppt");

    uno::Reference<beans::XPropertySet> xBefore(getPage(0), uno::UNO_QUERY_THROW);
    CPPUNIT_ASSERT_EQUAL(sal_Int32(0), xBefore->getPropertyValue(u"Change"_ustr).get<sal_Int32>());

    saveAndReload(TestFilter::PPT);

    // Without the fix in place, this test would have failed with:
    // - Expected: 0
    // - Actual  : 2
    // i.e. the slide was written as one that advances on a click or on its own, and at a speed
    // the document never gave it.
    uno::Reference<beans::XPropertySet> xAfter(getPage(0), uno::UNO_QUERY_THROW);
    CPPUNIT_ASSERT_EQUAL(sal_Int32(0), xAfter->getPropertyValue(u"Change"_ustr).get<sal_Int32>());
    CPPUNIT_ASSERT_EQUAL(presentation::AnimationSpeed_MEDIUM,
                         xAfter->getPropertyValue(u"Speed"_ustr).get<presentation::AnimationSpeed>());
}

CPPUNIT_PLUGIN_IMPLEMENT();

/* vim:set shiftwidth=4 softtabstop=4 expandtab: */
