/* -*- Mode: C++; tab-width: 4; indent-tabs-mode: nil; c-basic-offset: 4 -*- */
/*
 * This file is part of the Collabora Office project.
 *
 * This Source Code Form is subject to the terms of the Mozilla Public
 * License, v. 2.0. If a copy of the MPL was not distributed with this
 * file, You can obtain one at http://mozilla.org/MPL/2.0/.
 */

#include <sdpage.hxx>
#include <ViewShell.hxx>
#include <View.hxx>
#include <Window.hxx>

#include "sdmodeltestbase.hxx"
#include <tools/color.hxx>
#include <tools/hostfilter.hxx>
#include <tools/urlobj.hxx>

#include <editeng/eeitem.hxx>
#include <editeng/editobj.hxx>
#include <editeng/editview.hxx>
#include <editeng/outliner.hxx>
#include <editeng/outlobj.hxx>
#include <editeng/numitem.hxx>
#include <editeng/lrspitem.hxx>
#include <editeng/unoprnms.hxx>

#include <com/sun/star/table/XTable.hpp>
#include <svx/svdotable.hxx>
#include <svx/xfillit0.hxx>
#include <svx/xfilluseslidebackgrounditem.hxx>
#include <svx/xflclit.hxx>
#include <svx/xlineit0.hxx>
#include <svx/xlnclit.hxx>
#include <svx/sdooitm.hxx>
#include <svx/svdograf.hxx>
#include <sfx2/linkmgr.hxx>
#include <vcl/vectorgraphicdata.hxx>
#include <drawinglayer/tools/primitive2dxmldump.hxx>
#include <comphelper/embeddedobjectcontainer.hxx>
#include <docmodel/theme/ThemeStyleRef.hxx>
#include <svx/svdobj.hxx>
#include <svx/svdpagv.hxx>
#include <editeng/editeng.hxx>
#include <svx/svdoutl.hxx>
#include <svx/sdrhittesthelper.hxx>
#include <svx/svdpage.hxx>
#include <osl/file.hxx>
#include <sot/exchange.hxx>
#include <animations/animationnodehelper.hxx>

#include <com/sun/star/awt/FontWeight.hpp>
#include <com/sun/star/awt/XBitmap.hpp>
#include <com/sun/star/awt/Gradient.hpp>
#include <com/sun/star/document/XEventsSupplier.hpp>
#include <com/sun/star/presentation/ClickAction.hpp>
#include <com/sun/star/presentation/XPresentationPage.hpp>
#include <com/sun/star/presentation/XPresentationSupplier.hpp>
#include <com/sun/star/drawing/BitmapMode.hpp>
#include <com/sun/star/drawing/PolyPolygonBezierCoords.hpp>
#include <com/sun/star/drawing/ColorMode.hpp>
#include <com/sun/star/drawing/XMasterPagesSupplier.hpp>
#include <com/sun/star/drawing/XGluePointsSupplier.hpp>
#include <com/sun/star/drawing/GluePoint2.hpp>
#include <com/sun/star/drawing/TextHorizontalAdjust.hpp>
#include <com/sun/star/drawing/TextVerticalAdjust.hpp>
#include <com/sun/star/container/XIdentifierAccess.hpp>
#include <com/sun/star/container/XNamed.hpp>
#include <com/sun/star/animations/XAnimationNodeSupplier.hpp>
#include <com/sun/star/animations/XAnimate.hpp>
#include <com/sun/star/chart/DataLabelPlacement.hpp>
#include <com/sun/star/chart/XChartDocument.hpp>
#include <com/sun/star/chart2/XChartDocument.hpp>
#include <com/sun/star/chart2/XDataSeriesContainer.hpp>
#include <com/sun/star/chart2/XCoordinateSystemContainer.hpp>
#include <com/sun/star/chart2/XChartTypeContainer.hpp>
#include <com/sun/star/style/ParagraphAdjust.hpp>
#include <com/sun/star/awt/FontFamily.hpp>
#include <com/sun/star/awt/FontPitch.hpp>
#include <com/sun/star/style/TabStop.hpp>
#include <com/sun/star/style/LineSpacing.hpp>
#include <com/sun/star/style/LineSpacingMode.hpp>
#include <com/sun/star/text/GraphicCrop.hpp>
#include <com/sun/star/text/WritingMode2.hpp>
#include <com/sun/star/text/XTextColumns.hpp>
#include <com/sun/star/ucb/UniversalContentBroker.hpp>
#include <com/sun/star/ucb/XContentProvider.hpp>
#include <cpo/xml/dom/XDocument.hpp>
#include <com/sun/star/datatransfer/XTransferable.hpp>
#include <com/sun/star/datatransfer/clipboard/XClipboard.hpp>

#include <comphelper/kit.hxx>
#include <comphelper/sequenceashashmap.hxx>
#include <comphelper/graphicmimetype.hxx>
#include <comphelper/compbase.hxx>
#include <comphelper/processfactory.hxx>
#include <comphelper/scopeguard.hxx>
#include <sfx2/linkmgr.hxx>
#include <unotest/mockhttpserver.hxx>
#include <vcl/BitmapReadAccess.hxx>
#include <vcl/dibtools.hxx>
#include <sdresid.hxx>
#include <stlpool.hxx>
#include <strings.hrc>

using namespace ::com::sun::star;
using namespace ::cpo;

class SdImportTest2 : public SdModelTestBase
{
public:
    SdImportTest2()
        : SdModelTestBase(u"/sd/qa/unit/data/"_ustr)
    {
    }

protected:
    bool checkPattern(int nShapeNumber, std::vector<sal_uInt8>& rExpected);
};

CPPUNIT_TEST_FIXTURE(SdImportTest2, testTdf157529)
{
    createSdImpressDoc("pptx/tdf157529.pptx");

    uno::Reference<beans::XPropertySet> xShape1(getShapeFromPage(0, 0));
    CPPUNIT_ASSERT(xShape1.is());
    sal_Int16 nTransparence1;
    xShape1->getPropertyValue(u"FillTransparence"_ustr) >>= nTransparence1;

    // Without the fix in place, this test would have failed with
    // Expected: transparence value: 100%
    // Actual  : transparence value: 0%
    CPPUNIT_ASSERT_EQUAL(sal_Int16(100), nTransparence1);

    uno::Reference<beans::XPropertySet> xShape2(getShapeFromPage(1, 0));
    CPPUNIT_ASSERT(xShape2.is());
    sal_Int16 nTransparence2;
    xShape2->getPropertyValue(u"FillTransparence"_ustr) >>= nTransparence2;

    // Without the fix in place, this test would have failed with
    // Expected: transparence value: 100%
    // Actual  : transparence value: 0%
    CPPUNIT_ASSERT_EQUAL(sal_Int16(100), nTransparence2);
}

// A shape drawn with the styles of the theme behind it says which of them it takes, so that the
// theme is what decides what the shape looks like.
CPPUNIT_TEST_FIXTURE(SdImportTest2, testShapeNamesTheStylesOfItsTheme)
{
    // Given a slide whose shape is drawn with the first line, fill and effect style of its theme:
    createSdImpressDoc("pptx/shape-soft-edges.pptx");

    SdXImpressDocument* pDocument = dynamic_cast<SdXImpressDocument*>(mxComponent.get());
    CPPUNIT_ASSERT(pDocument);
    SdPage* pPage = pDocument->GetDoc()->GetSdPage(0, PageKind::Standard);
    CPPUNIT_ASSERT(pPage);
    CPPUNIT_ASSERT_GREATER(size_t(0), pPage->GetObjCount());

    // Then the shape names those styles rather than only the values they work out to.
    const model::ThemeStyleRefs& rRefs = pPage->GetObj(0)->GetThemeStyleRefs();
    CPPUNIT_ASSERT(rRefs.isStated());
    CPPUNIT_ASSERT_GREATER(sal_Int32(0), rRefs.maFill.mnIndex);
    CPPUNIT_ASSERT_GREATER(sal_Int32(0), rRefs.maLine.mnIndex);
}

CPPUNIT_TEST_FIXTURE(SdImportTest2, testTdf160490)
{
    createSdImpressDoc("pptx/tdf160490.pptx");

    uno::Reference<drawing::XShape> xShape1(getShapeFromPage(0, 0), uno::UNO_QUERY);
    CPPUNIT_ASSERT(xShape1.is());
    sal_Int32 nHeight1 = xShape1->getSize().Height;

    // Without the fix in place, this test would have failed with
    // Expected: placeholder height: 3726
    // Actual  : placeholder height: 3476
    CPPUNIT_ASSERT_EQUAL(sal_Int32(3726), nHeight1);

    uno::Reference<drawing::XShape> xShape2(getShapeFromPage(0, 1), uno::UNO_QUERY);
    CPPUNIT_ASSERT(xShape2.is());
    sal_Int32 nHeight2 = xShape2->getSize().Height;

    // Without the fix in place, this test would have failed with
    // Expected: placeholder height: 3365
    // Actual  : placeholder height: 3116
    CPPUNIT_ASSERT_EQUAL(sal_Int32(3365), nHeight2);
}

CPPUNIT_TEST_FIXTURE(SdImportTest2, testTdf165321)
{
    createSdImpressDoc("pptx/tdf165321.pptx");

    uno::Reference<container::XIndexAccess> xGroupShape(getShapeFromPage(0, 0),
                                                        uno::UNO_QUERY_THROW);
    uno::Reference<drawing::XShape> xShape(xGroupShape->getByIndex(0), uno::UNO_QUERY_THROW);
    CPPUNIT_ASSERT(xShape.is());
    // Without the fix in place, this test would have failed with
    // Expected: shape height: 3597
    // Actual  : shape height: 3
    CPPUNIT_ASSERT_EQUAL(sal_Int32(3597), xShape->getSize().Height);
    CPPUNIT_ASSERT_EQUAL(sal_Int32(6592), xShape->getSize().Width);

    xShape.set(xGroupShape->getByIndex(1), uno::UNO_QUERY_THROW);
    CPPUNIT_ASSERT(xShape.is());
    // Without the fix in place, this test would have failed with
    // Expected: shape height: 3597
    // Actual  : shape height: 3
    CPPUNIT_ASSERT_EQUAL(sal_Int32(3597), xShape->getSize().Height);
    CPPUNIT_ASSERT_EQUAL(sal_Int32(6402), xShape->getSize().Width);
}

CPPUNIT_TEST_FIXTURE(SdImportTest2, testTdf165341)
{
    createSdImpressDoc("pptx/tdf165341.pptx");

    uno::Reference<drawing::XShape> xShape(getShapeFromPage(0, 0), uno::UNO_QUERY);
    CPPUNIT_ASSERT(xShape.is());
    drawing::TextHorizontalAdjust eHori;
    CPPUNIT_ASSERT(xShape->getPropertyValue(u"TextHorizontalAdjust"_ustr) >>= eHori);
    drawing::TextVerticalAdjust eVert;
    CPPUNIT_ASSERT(xShape->getPropertyValue(u"TextVerticalAdjust"_ustr) >>= eVert);
    CPPUNIT_ASSERT_EQUAL(drawing::TextHorizontalAdjust::TextHorizontalAdjust_CENTER, eHori);
    CPPUNIT_ASSERT_EQUAL(drawing::TextVerticalAdjust::TextVerticalAdjust_TOP, eVert);
}

CPPUNIT_TEST_FIXTURE(SdImportTest2, testTdf157285)
{
    createSdImpressDoc("pptx/tdf157285.pptx");

    uno::Reference<drawing::XShape> xShape1(getShapeFromPage(0, 0), uno::UNO_QUERY);
    CPPUNIT_ASSERT(xShape1.is());
    sal_Int32 nHeight1 = xShape1->getSize().Height;

    // Without the fix in place, this test would have failed with
    // Expected: placeholder height: 2565
    // Actual  : placeholder height: 3435
    CPPUNIT_ASSERT_EQUAL(sal_Int32(2565), nHeight1);

    uno::Reference<drawing::XShape> xShape2(getShapeFromPage(1, 0), uno::UNO_QUERY);
    CPPUNIT_ASSERT(xShape2.is());
    sal_Int32 nHeight2 = xShape2->getSize().Height;

    // Without the fix in place, this test would have failed with
    // Expected: placeholder height: 1180
    // Actual  : placeholder height: 11303
    CPPUNIT_ASSERT_EQUAL(sal_Int32(1180), nHeight2);
}

CPPUNIT_TEST_FIXTURE(SdImportTest2, testTdf152186)
{
    createSdImpressDoc("pptx/tdf152186.pptx");
    saveAndReload(TestFilter::PPTX_2007);

    bool bHasShadow = bool();
    const SdrPage* pPage = GetPage(1);
    for (size_t i = 0; i < pPage->GetObjCount(); ++i)
    {
        uno::Reference<beans::XPropertySet> xShape(getShapeFromPage(i, 0));
        CPPUNIT_ASSERT(xShape->getPropertyValue(u"Shadow"_ustr) >>= bHasShadow);
        CPPUNIT_ASSERT(!bHasShadow);
    }
}

CPPUNIT_TEST_FIXTURE(SdImportTest2, testTdf93868)
{
    createSdImpressDoc("pptx/tdf93868.pptx");

    const SdrPage* pPage = &(GetPage(1)->TRG_GetMasterPage());
    CPPUNIT_ASSERT_EQUAL(size_t(5), pPage->GetObjCount());
    CPPUNIT_ASSERT_EQUAL(drawing::FillStyle_SOLID,
                         pPage->GetObj(0)->GetMergedItem(XATTR_FILLSTYLE).GetValue());

    CPPUNIT_ASSERT_EQUAL(drawing::FillStyle_NONE,
                         pPage->GetObj(1)->GetMergedItem(XATTR_FILLSTYLE).GetValue());
    CPPUNIT_ASSERT_EQUAL(true,
                         pPage->GetObj(1)->GetMergedItem(XATTR_FILLUSESLIDEBACKGROUND).GetValue());
}

CPPUNIT_TEST_FIXTURE(SdImportTest2, testTdf95932)
{
    createSdImpressDoc("pptx/tdf95932.pptx");

    const SdrPage* pPage = GetPage(1);
    SdrObject* const pObj = pPage->GetObj(1);
    CPPUNIT_ASSERT(pObj);

    const XFillStyleItem& rStyleItem = pObj->GetMergedItem(XATTR_FILLSTYLE);
    CPPUNIT_ASSERT_EQUAL(drawing::FillStyle_SOLID, rStyleItem.GetValue());
    const XFillColorItem& rColorItem = pObj->GetMergedItem(XATTR_FILLCOLOR);
    CPPUNIT_ASSERT_EQUAL(Color(0x76bf3d), rColorItem.GetColorValue());
}

CPPUNIT_TEST_FIXTURE(SdImportTest2, testTdf99030)
{
    createSdImpressDoc("pptx/tdf99030.pptx");

    uno::Reference<drawing::XMasterPagesSupplier> xDoc(mxComponent, uno::UNO_QUERY_THROW);
    uno::Reference<drawing::XDrawPage> xPage(xDoc->getMasterPages()->getDrawPageByIndex(0),
                                             uno::UNO_SET_THROW);
    uno::Reference<beans::XPropertySet> xPropSet(xPage, uno::UNO_QUERY);

    Color nFillColor;
    cpo::uno::Any aAny = xPropSet->getPropertyValue(u"Background"_ustr);
    if (aAny.hasValue())
    {
        uno::Reference<beans::XPropertySet> xBackgroundPropSet;
        aAny >>= xBackgroundPropSet;
        xBackgroundPropSet->getPropertyValue(u"FillColor"_ustr) >>= nFillColor;
    }
    CPPUNIT_ASSERT_EQUAL(Color(0x676A55), nFillColor);
}

CPPUNIT_TEST_FIXTURE(SdImportTest2, testTdf49561)
{
    createSdImpressDoc("ppt/tdf49561.ppt");

    uno::Reference<drawing::XMasterPagesSupplier> xDoc(mxComponent, uno::UNO_QUERY_THROW);
    uno::Reference<drawing::XDrawPage> xPage(xDoc->getMasterPages()->getDrawPageByIndex(0),
                                             uno::UNO_SET_THROW);
    CPPUNIT_ASSERT_EQUAL(sal_Int32(5), xPage->getCount());

    uno::Reference<beans::XPropertySet> xShape(getShape(3, xPage));
    uno::Reference<text::XTextRange> xParagraph(getParagraphFromShape(0, xShape));
    uno::Reference<text::XTextRange> xRun(getRunFromParagraph(0, xParagraph));
    uno::Reference<beans::XPropertySet> xPropSet(xRun, uno::UNO_QUERY_THROW);

    float fCharHeight = 0;
    CPPUNIT_ASSERT(xPropSet->getPropertyValue(u"CharHeight"_ustr) >>= fCharHeight);
    CPPUNIT_ASSERT_EQUAL(12.f, fCharHeight);

    OUString aCharFontName;
    CPPUNIT_ASSERT(xPropSet->getPropertyValue(u"CharFontName"_ustr) >>= aCharFontName);
    CPPUNIT_ASSERT_EQUAL(u"Stencil"_ustr, aCharFontName);
}

CPPUNIT_TEST_FIXTURE(SdImportTest2, testTdf103473)
{
    createSdImpressDoc("pptx/tdf103473.pptx");

    const SdrPage* pPage = GetPage(1);
    SdrTextObj* const pObj = dynamic_cast<SdrTextObj* const>(pPage->GetObj(0));
    CPPUNIT_ASSERT(pObj);
    ::tools::Rectangle aRect = pObj->GetGeoRect();
    CPPUNIT_ASSERT_EQUAL(tools::Long(3629), aRect.Left());
    CPPUNIT_ASSERT_EQUAL(tools::Long(4431), aRect.Top());
    CPPUNIT_ASSERT_EQUAL(tools::Long(8353), aRect.Right());
    CPPUNIT_ASSERT_EQUAL(tools::Long(9155), aRect.Bottom());
}

CPPUNIT_TEST_FIXTURE(SdImportTest2, testAoo124143)
{
    createSdDrawDoc("odg/ooo124143-1.odg");

    uno::Reference<beans::XPropertySet> const xImage(getShapeFromPage(0, 0));
    uno::Reference<drawing::XGluePointsSupplier> const xGPS(xImage, uno::UNO_QUERY);
    uno::Reference<container::XIdentifierAccess> const xGluePoints(xGPS->getGluePoints(),
                                                                   uno::UNO_QUERY);

    cpo::uno::Sequence<sal_Int32> const ids(xGluePoints->getIdentifiers());
    CPPUNIT_ASSERT_EQUAL(sal_Int32(6), ids.getLength());
    CPPUNIT_ASSERT_EQUAL(sal_Int32(0), ids[0]);
    CPPUNIT_ASSERT_EQUAL(sal_Int32(1), ids[1]);
    CPPUNIT_ASSERT_EQUAL(sal_Int32(2), ids[2]);
    CPPUNIT_ASSERT_EQUAL(sal_Int32(3), ids[3]);
    CPPUNIT_ASSERT_EQUAL(sal_Int32(4), ids[4]);
    CPPUNIT_ASSERT_EQUAL(sal_Int32(5), ids[5]);

    // interesting ones are custom 4, 5
    drawing::GluePoint2 glue4;
    xGluePoints->getByIdentifier(4) >>= glue4;
    CPPUNIT_ASSERT_EQUAL(sal_Int32(2470), glue4.Position.X);
    CPPUNIT_ASSERT_EQUAL(sal_Int32(-1810), glue4.Position.Y);

    drawing::GluePoint2 glue5;
    xGluePoints->getByIdentifier(5) >>= glue5;
    CPPUNIT_ASSERT_EQUAL(sal_Int32(-2975), glue5.Position.X);
    CPPUNIT_ASSERT_EQUAL(sal_Int32(-2165), glue5.Position.Y);

    // now check connectors
    uno::Reference<beans::XPropertySet> const xEllipse(getShapeFromPage(1, 0));
    uno::Reference<beans::XPropertySet> const xConn1(getShapeFromPage(2, 0));
    CPPUNIT_ASSERT_EQUAL(sal_Int32(1),
                         xConn1->getPropertyValue(u"StartGluePointIndex"_ustr).get<sal_Int32>());
    CPPUNIT_ASSERT_EQUAL(
        xEllipse,
        xConn1->getPropertyValue(u"StartShape"_ustr).get<uno::Reference<beans::XPropertySet>>());
    CPPUNIT_ASSERT_EQUAL(sal_Int32(4),
                         xConn1->getPropertyValue(u"EndGluePointIndex"_ustr).get<sal_Int32>());
    CPPUNIT_ASSERT_EQUAL(
        xImage,
        xConn1->getPropertyValue(u"EndShape"_ustr).get<uno::Reference<beans::XPropertySet>>());
    uno::Reference<beans::XPropertySet> const xConn2(getShapeFromPage(3, 0));
    CPPUNIT_ASSERT_EQUAL(sal_Int32(3),
                         xConn2->getPropertyValue(u"StartGluePointIndex"_ustr).get<sal_Int32>());
    CPPUNIT_ASSERT_EQUAL(
        xEllipse,
        xConn2->getPropertyValue(u"StartShape"_ustr).get<uno::Reference<beans::XPropertySet>>());
    CPPUNIT_ASSERT_EQUAL(sal_Int32(5),
                         xConn2->getPropertyValue(u"EndGluePointIndex"_ustr).get<sal_Int32>());
    CPPUNIT_ASSERT_EQUAL(
        xImage,
        xConn2->getPropertyValue(u"EndShape"_ustr).get<uno::Reference<beans::XPropertySet>>());
}

CPPUNIT_TEST_FIXTURE(SdImportTest2, testTdf103567)
{
    createSdImpressDoc("odp/tdf103567.odp");
    for (int i = 0; i < 4; ++i)
    {
        uno::Reference<beans::XPropertySet> const xShape(getShapeFromPage(i, 0));
        uno::Reference<document::XEventsSupplier> const xEventsSupplier(xShape, uno::UNO_QUERY);
        uno::Reference<container::XNameAccess> const xEvents(xEventsSupplier->getEvents());
        OString const msg("shape " + OString::number(i) + ": ");

        CPPUNIT_ASSERT(xEvents->hasByName(u"OnClick"_ustr));
        cpo::uno::Sequence<beans::PropertyValue> props;
        xEvents->getByName(u"OnClick"_ustr) >>= props;
        comphelper::SequenceAsHashMap const map(props);
        {
            auto iter(map.find(u"EventType"_ustr));
            CPPUNIT_ASSERT_MESSAGE(OString(msg + "no EventType").getStr(), iter != map.end());
            CPPUNIT_ASSERT_EQUAL_MESSAGE(msg.getStr(), u"Presentation"_ustr,
                                         iter->second.get<OUString>());
        }
        {
            auto iter(map.find(u"ClickAction"_ustr));
            CPPUNIT_ASSERT_MESSAGE(OString(msg + "no ClickAction").getStr(), iter != map.end());
            if (i % 2 == 0)
            {
                CPPUNIT_ASSERT_EQUAL_MESSAGE(msg.getStr(), css::presentation::ClickAction_DOCUMENT,
                                             iter->second.get<css::presentation::ClickAction>());
            }
            else
            {
                CPPUNIT_ASSERT_EQUAL_MESSAGE(msg.getStr(), css::presentation::ClickAction_NEXTPAGE,
                                             iter->second.get<css::presentation::ClickAction>());
            }
        }
        if (i % 2 == 0)
        {
            auto iter(map.find(u"Bookmark"_ustr));
            CPPUNIT_ASSERT_MESSAGE(OString(msg + "no Bookmark").getStr(), iter != map.end());
            CPPUNIT_ASSERT_EQUAL_MESSAGE(msg.getStr(), u"http://example.com/"_ustr,
                                         iter->second.get<OUString>());
        }
    }
}

CPPUNIT_TEST_FIXTURE(SdImportTest2, testTdf103792)
{
    // Title text shape on the actual slide contained no text neither a placeholder text.

    createSdImpressDoc("pptx/tdf103792.pptx");

    const SdrPage* pPage = GetPage(1);
    CPPUNIT_ASSERT_MESSAGE("No page found", pPage != nullptr);
    SdrObject* pObj = pPage->GetObj(0);
    CPPUNIT_ASSERT_MESSAGE("Wrong object", pObj != nullptr);
    SdrTextObj* pTxtObj = DynCastSdrTextObj(pObj);
    CPPUNIT_ASSERT_MESSAGE("Not a text object", pTxtObj != nullptr);

    const EditTextObject& aEdit = pTxtObj->GetOutlinerParaObject()->GetTextObject();
    CPPUNIT_ASSERT_EQUAL(u"Click to add Title"_ustr, aEdit.GetText(0));
}

CPPUNIT_TEST_FIXTURE(SdImportTest2, testTdf148685)
{
    createSdImpressDoc("pptx/tdf148685.pptx");
    uno::Reference<beans::XPropertySet> xShape(getShapeFromPage(1, 0));

    uno::Reference<text::XTextRange> const xParagraph(getParagraphFromShape(0, xShape));

    uno::Reference<text::XTextRange> xRun(getRunFromParagraph(0, xParagraph));
    CPPUNIT_ASSERT_EQUAL(u"TEXT "_ustr, xRun->getString());

    uno::Reference<beans::XPropertySet> xPropSet(xRun, uno::UNO_QUERY_THROW);

    Color nCharUnderlineColor;
    xPropSet->getPropertyValue(u"CharUnderlineColor"_ustr) >>= nCharUnderlineColor;
    CPPUNIT_ASSERT_EQUAL(Color(0xA1467E), nCharUnderlineColor);

    xRun.set(getRunFromParagraph(1, xParagraph));

    CPPUNIT_ASSERT_EQUAL(u"TE"_ustr, xRun->getString());

    xPropSet.set(xRun, uno::UNO_QUERY_THROW);

    xPropSet->getPropertyValue(u"CharUnderlineColor"_ustr) >>= nCharUnderlineColor;

    // Without the fix in place, this test would have failed with
    // - Expected: Color: R:255 G:255 B:255 A:255
    // - Actual  : Color: R:161 G:70 B:126 A:0
    CPPUNIT_ASSERT_EQUAL(COL_AUTO, nCharUnderlineColor);

    xRun.set(getRunFromParagraph(2, xParagraph));
    CPPUNIT_ASSERT_EQUAL(u"XT"_ustr, xRun->getString());

    xPropSet.set(xRun, uno::UNO_QUERY_THROW);

    xPropSet->getPropertyValue(u"CharUnderlineColor"_ustr) >>= nCharUnderlineColor;
    CPPUNIT_ASSERT_EQUAL(COL_AUTO, nCharUnderlineColor);
}

CPPUNIT_TEST_FIXTURE(SdImportTest2, testTdf103876)
{
    // Title text shape's placeholder text did not inherit the corresponding text properties

    createSdImpressDoc("pptx/tdf103876.pptx");
    uno::Reference<beans::XPropertySet> xShape(getShapeFromPage(0, 0));

    // Check paragraph alignment
    sal_Int16 nParaAdjust = 0;
    xShape->getPropertyValue(u"ParaAdjust"_ustr) >>= nParaAdjust;
    CPPUNIT_ASSERT_EQUAL(style::ParagraphAdjust_CENTER,
                         static_cast<style::ParagraphAdjust>(nParaAdjust));

    // Check character color
    Color nCharColor;
    xShape->getPropertyValue(u"CharColor"_ustr) >>= nCharColor;
    CPPUNIT_ASSERT_EQUAL(COL_LIGHTRED, nCharColor);
}

CPPUNIT_TEST_FIXTURE(SdImportTest2, testTdf79007)
{
    createSdImpressDoc("pptx/tdf79007.pptx");

    uno::Reference<beans::XPropertySet> xShape1(getShapeFromPage(0, 0));
    CPPUNIT_ASSERT_MESSAGE("Not a shape", xShape1.is());

    // Check we map mso washout to our watermark
    drawing::ColorMode aColorMode1;
    xShape1->getPropertyValue(u"GraphicColorMode"_ustr) >>= aColorMode1;
    CPPUNIT_ASSERT_EQUAL(drawing::ColorMode_WATERMARK, aColorMode1);

    sal_Int16 nContrast1;
    xShape1->getPropertyValue(u"AdjustContrast"_ustr) >>= nContrast1;
    CPPUNIT_ASSERT_EQUAL(static_cast<sal_Int16>(0), nContrast1);

    sal_Int16 nLuminance1;
    xShape1->getPropertyValue(u"AdjustLuminance"_ustr) >>= nLuminance1;
    CPPUNIT_ASSERT_EQUAL(static_cast<sal_Int16>(0), nLuminance1);

    uno::Reference<beans::XPropertySet> xShape2(getShapeFromPage(1, 0));
    CPPUNIT_ASSERT_MESSAGE("Not a shape", xShape2.is());

    // Check we map mso grayscale to our grayscale
    drawing::ColorMode aColorMode2;
    xShape2->getPropertyValue(u"GraphicColorMode"_ustr) >>= aColorMode2;
    CPPUNIT_ASSERT_EQUAL(drawing::ColorMode_GREYS, aColorMode2);

    sal_Int16 nContrast2;
    xShape2->getPropertyValue(u"AdjustContrast"_ustr) >>= nContrast2;
    CPPUNIT_ASSERT_EQUAL(static_cast<sal_Int16>(0), nContrast2);

    sal_Int16 nLuminance2;
    xShape2->getPropertyValue(u"AdjustLuminance"_ustr) >>= nLuminance2;
    CPPUNIT_ASSERT_EQUAL(static_cast<sal_Int16>(0), nLuminance2);

    uno::Reference<beans::XPropertySet> xShape3(getShapeFromPage(2, 0));
    CPPUNIT_ASSERT_MESSAGE("Not a shape", xShape3.is());

    // Check we map mso black/white to our black/white
    drawing::ColorMode aColorMode3;
    xShape3->getPropertyValue(u"GraphicColorMode"_ustr) >>= aColorMode3;
    CPPUNIT_ASSERT_EQUAL(drawing::ColorMode_MONO, aColorMode3);

    sal_Int16 nContrast3;
    xShape3->getPropertyValue(u"AdjustContrast"_ustr) >>= nContrast3;
    CPPUNIT_ASSERT_EQUAL(static_cast<sal_Int16>(0), nContrast3);

    sal_Int16 nLuminance3;
    xShape3->getPropertyValue(u"AdjustLuminance"_ustr) >>= nLuminance3;
    CPPUNIT_ASSERT_EQUAL(static_cast<sal_Int16>(0), nLuminance3);
}

CPPUNIT_TEST_FIXTURE(SdImportTest2, testTdf119649)
{
    createSdImpressDoc("pptx/tdf119649.pptx");
    uno::Reference<beans::XPropertySet> xShape(getShapeFromPage(1, 0));

    // Get first paragraph of the text
    uno::Reference<text::XTextRange> const xParagraph(getParagraphFromShape(0, xShape));

    uno::Reference<text::XTextRange> xRun(getRunFromParagraph(0, xParagraph));
    CPPUNIT_ASSERT_EQUAL(u"default_color("_ustr, xRun->getString());

    uno::Reference<beans::XPropertySet> xPropSet(xRun, uno::UNO_QUERY_THROW);

    Color nCharColor;
    xPropSet->getPropertyValue(u"CharColor"_ustr) >>= nCharColor;
    CPPUNIT_ASSERT_EQUAL(COL_AUTO, nCharColor);

    xRun.set(getRunFromParagraph(1, xParagraph));

    // Without the fix in place, this test would have failed with
    // - Expected: colored_text
    // - Actual  : colored_text)
    CPPUNIT_ASSERT_EQUAL(u"colored_text"_ustr, xRun->getString());

    xPropSet.set(xRun, uno::UNO_QUERY_THROW);

    xPropSet->getPropertyValue(u"CharColor"_ustr) >>= nCharColor;
    CPPUNIT_ASSERT_EQUAL(Color(0xCE181E), nCharColor);

    xRun.set(getRunFromParagraph(2, xParagraph));
    CPPUNIT_ASSERT_EQUAL(u")"_ustr, xRun->getString());

    xPropSet.set(xRun, uno::UNO_QUERY_THROW);

    xPropSet->getPropertyValue(u"CharColor"_ustr) >>= nCharColor;
    CPPUNIT_ASSERT_EQUAL(COL_AUTO, nCharColor);
}

CPPUNIT_TEST_FIXTURE(SdImportTest2, testTdf118776)
{
    createSdImpressDoc("pptx/tdf118776.pptx");
    uno::Reference<beans::XPropertySet> xShape(getShapeFromPage(0, 0));

    // Get first paragraph of the text
    uno::Reference<text::XTextRange> const xParagraph(getParagraphFromShape(0, xShape));

    // Get first run of the paragraph
    uno::Reference<text::XTextRange> xRun(getRunFromParagraph(0, xParagraph));
    uno::Reference<beans::XPropertySet> xPropSet(xRun, uno::UNO_QUERY_THROW);
    sal_Int16 nTransparency = 0;
    xPropSet->getPropertyValue(u"CharTransparence"_ustr) >>= nTransparency;

    // Import noFill color as 99% transparency
    CPPUNIT_ASSERT_EQUAL(static_cast<sal_Int16>(99), nTransparency);
}

CPPUNIT_TEST_FIXTURE(SdImportTest2, testTdf129686)
{
    createSdImpressDoc("pptx/tdf129686.pptx");
    uno::Reference<beans::XPropertySet> xShape(getShapeFromPage(0, 0));

    // Get first paragraph of the text
    uno::Reference<text::XTextRange> const xParagraph(getParagraphFromShape(0, xShape));

    // Get first run of the paragraph
    uno::Reference<text::XTextRange> xRun(getRunFromParagraph(0, xParagraph));
    uno::Reference<beans::XPropertySet> xPropSet(xRun, uno::UNO_QUERY_THROW);
    sal_Int16 nTransparency = 0;
    xPropSet->getPropertyValue(u"CharTransparence"_ustr) >>= nTransparency;

    // 0 = no transparency, 100 (default) = completely transparent (unless COL_AUTO)
    CPPUNIT_ASSERT_EQUAL(static_cast<sal_Int16>(0), nTransparency);
}

CPPUNIT_TEST_FIXTURE(SdImportTest2, testTdf104015)
{
    // Shape fill, line and effect properties were not inherited from master slide shape

    createSdImpressDoc("pptx/tdf104015.pptx");

    const SdrPage* pPage = GetPage(1);
    CPPUNIT_ASSERT_MESSAGE("No page found", pPage != nullptr);
    SdrObject* const pObj = pPage->GetObj(0);
    CPPUNIT_ASSERT_MESSAGE("Wrong object", pObj != nullptr);
    // Should have a red fill color
    {
        const XFillStyleItem& rStyleItem = pObj->GetMergedItem(XATTR_FILLSTYLE);
        CPPUNIT_ASSERT_EQUAL(drawing::FillStyle_SOLID, rStyleItem.GetValue());
        const XFillColorItem& rColorItem = pObj->GetMergedItem(XATTR_FILLCOLOR);
        CPPUNIT_ASSERT_EQUAL(COL_LIGHTRED, rColorItem.GetColorValue());
    }
    // Should have a blue line
    {
        const XLineStyleItem& rStyleItem = pObj->GetMergedItem(XATTR_LINESTYLE);
        CPPUNIT_ASSERT_EQUAL(drawing::LineStyle_SOLID, rStyleItem.GetValue());

        const XLineColorItem& rColorItem = pObj->GetMergedItem(XATTR_LINECOLOR);
        CPPUNIT_ASSERT_EQUAL(COL_LIGHTBLUE, rColorItem.GetColorValue());
    }
    // Should have some shadow
    {
        const SdrOnOffItem& rShadowItem = pObj->GetMergedItem(SDRATTR_SHADOW);
        CPPUNIT_ASSERT(rShadowItem.GetValue());
    }
}

CPPUNIT_TEST_FIXTURE(SdImportTest2, testTdf104201)
{
    // Group shape properties did not overwrite the child shapes' fill

    createSdImpressDoc("pptx/tdf104201.pptx");

    const SdrPage* pPage = GetPage(1);
    CPPUNIT_ASSERT_MESSAGE("No page found", pPage != nullptr);

    // First shape has red fill, but this should be overwritten by green group fill
    {
        SdrObject* const pObj = pPage->GetObj(0);
        CPPUNIT_ASSERT_MESSAGE("Wrong object", pObj != nullptr);
        const XFillStyleItem& rStyleItem = pObj->GetMergedItem(XATTR_FILLSTYLE);
        CPPUNIT_ASSERT_EQUAL(drawing::FillStyle_SOLID, rStyleItem.GetValue());
        const XFillColorItem& rColorItem = pObj->GetMergedItem(XATTR_FILLCOLOR);
        CPPUNIT_ASSERT_EQUAL(COL_LIGHTGREEN, rColorItem.GetColorValue());
    }
    // Second shape has blue fill, but this should be overwritten by green group fill
    {
        SdrObject* const pObj = pPage->GetObj(0);
        CPPUNIT_ASSERT_MESSAGE("Wrong object", pObj != nullptr);
        const XFillStyleItem& rStyleItem = pObj->GetMergedItem(XATTR_FILLSTYLE);
        CPPUNIT_ASSERT_EQUAL(drawing::FillStyle_SOLID, rStyleItem.GetValue());
        const XFillColorItem& rColorItem = pObj->GetMergedItem(XATTR_FILLCOLOR);
        CPPUNIT_ASSERT_EQUAL(COL_LIGHTGREEN, rColorItem.GetColorValue());
    }
}

CPPUNIT_TEST_FIXTURE(SdImportTest2, testTdf103477)
{
    createSdImpressDoc("pptx/tdf103477.pptx");

    const SdrPage* pPage = GetPage(1);

    SdrTextObj* pTxtObj = DynCastSdrTextObj(pPage->GetObj(6));
    CPPUNIT_ASSERT_MESSAGE("no text object", pTxtObj != nullptr);

    const EditTextObject& aEdit = pTxtObj->GetOutlinerParaObject()->GetTextObject();
    const SvxNumBulletItem* pNumFmt = aEdit.GetParaAttribs(0).GetItem(EE_PARA_NUMBULLET);
    CPPUNIT_ASSERT(pNumFmt);
    CPPUNIT_ASSERT_EQUAL_MESSAGE("Bullet's color is wrong!", COL_BLACK,
                                 pNumFmt->GetNumRule().GetLevel(1).GetBulletColor());
}

CPPUNIT_TEST_FIXTURE(SdImportTest2, testTdf164640)
{
    createSdImpressDoc();

    SdXImpressDocument* pXImpressDocument = dynamic_cast<SdXImpressDocument*>(mxComponent.get());
    CPPUNIT_ASSERT(pXImpressDocument);
    SdDrawDocument* pDoc = pXImpressDocument->GetDoc();

    SdStyleSheetPool* const pPool(pDoc->GetSdStyleSheetPool());

    for (sal_Int32 nLevel = 1; nLevel < 10; nLevel++)
    {
        OString aMsg = "Fails on level " + OString::number(nLevel);

        OUString aStyleName(SdResId(STR_PSEUDOSHEET_OUTLINE) + " " + OUString::number(nLevel));
        SfxStyleSheetBase* pStyleSheet = pPool->Find(aStyleName, SfxStyleFamily::Pseudo);
        CPPUNIT_ASSERT(pStyleSheet);

        const SvxNumBulletItem& rNumFmt = pStyleSheet->GetItemSet().Get(EE_PARA_NUMBULLET);
        // Each level of the list keeps its own indent, not the indent of the first level
        const SvxNumRule& rNumRule = rNumFmt.GetNumRule();
        for (sal_uInt16 nListLevel = 0; nListLevel < 10; nListLevel++)
        {
            const SvxNumberFormat& rFormat = rNumRule.GetLevel(nListLevel);
            CPPUNIT_ASSERT_EQUAL_MESSAGE(aMsg.getStr(), sal_UCS4(0x2022), rFormat.GetBulletChar());
            CPPUNIT_ASSERT_EQUAL_MESSAGE(aMsg.getStr(), sal_Int32(635 + nListLevel * 1270),
                                         rFormat.GetAbsLSpace());
        }
    }
}

CPPUNIT_TEST_FIXTURE(SdImportTest2, testTdf105150)
{
    createSdImpressDoc("pptx/tdf105150.pptx");
    const SdrPage* pPage = GetPage(1);
    const SdrObject* pObj = pPage->GetObj(1);
    auto& rFillStyleItem = pObj->GetMergedItem(XATTR_FILLSTYLE);
    // This was drawing::FillStyle_NONE, <p:sp useBgFill="1"> was ignored when
    // the slide didn't have an explicit background fill.
    CPPUNIT_ASSERT_EQUAL(drawing::FillStyle_NONE, rFillStyleItem.GetValue());
    auto& rFillBackgroundItem = pObj->GetMergedItem(XATTR_FILLUSESLIDEBACKGROUND);
    CPPUNIT_ASSERT_EQUAL(true, rFillBackgroundItem.GetValue());
}

CPPUNIT_TEST_FIXTURE(SdImportTest2, testTdf123684)
{
    createSdImpressDoc("pptx/tdf123684.pptx");
    const SdrPage* pPage = GetPage(1);
    const SdrObject* pObj = pPage->GetObj(0);
    auto& rFillStyleItem = pObj->GetMergedItem(XATTR_FILLSTYLE);
    // Without the accompanying fix in place, this test would have failed with 'Expected: 0; Actual:
    // 1', i.e. the shape's fill was FillStyle_SOLID, making the text of the shape unreadable.
    CPPUNIT_ASSERT_EQUAL(drawing::FillStyle_NONE, rFillStyleItem.GetValue());
}

CPPUNIT_TEST_FIXTURE(SdImportTest2, testTdf105150PPT)
{
    createSdImpressDoc("ppt/tdf105150.ppt");
    const SdrPage* pPage = GetPage(1);
    const SdrObject* pObj = pPage->GetObj(1);
    // This was drawing::FillStyle_NONE, the shape's mso_fillBackground was
    // ignored when the slide didn't have an explicit background fill.
    auto& rFillStyleItem = pObj->GetMergedItem(XATTR_FILLSTYLE);
    CPPUNIT_ASSERT_EQUAL(drawing::FillStyle_NONE, rFillStyleItem.GetValue());
    auto& rFillBackgroundItem = pObj->GetMergedItem(XATTR_FILLUSESLIDEBACKGROUND);
    CPPUNIT_ASSERT_EQUAL(true, rFillBackgroundItem.GetValue());
}

CPPUNIT_TEST_FIXTURE(SdImportTest2, testTdf104445)
{
    // Extra bullets were added to the first shape

    createSdImpressDoc("pptx/tdf104445.pptx");

    // First shape should not have bullet
    {
        uno::Reference<beans::XPropertySet> xShape(getShapeFromPage(0, 0));
        uno::Reference<text::XText> xText
            = uno::Reference<text::XTextRange>(xShape, uno::UNO_QUERY_THROW)->getText();
        CPPUNIT_ASSERT_MESSAGE("Not a text shape", xText.is());
        uno::Reference<beans::XPropertySet> xPropSet(xText, uno::UNO_QUERY_THROW);

        uno::Reference<container::XIndexAccess> xNumRule;
        xPropSet->getPropertyValue(u"NumberingRules"_ustr) >>= xNumRule;
        cpo::uno::Sequence<beans::PropertyValue> aBulletProps;
        xNumRule->getByIndex(0) >>= aBulletProps;

        for (beans::PropertyValue const& rProp : aBulletProps)
        {
            if (rProp.Name == "NumberingType")
                CPPUNIT_ASSERT_EQUAL(sal_Int16(style::NumberingType::NUMBER_NONE),
                                     rProp.Value.get<sal_Int16>());
            if (rProp.Name == "LeftMargin")
                CPPUNIT_ASSERT_EQUAL(sal_Int32(0), rProp.Value.get<sal_Int32>());
        }
    }
    // Second shape should have bullet set
    {
        uno::Reference<beans::XPropertySet> xShape(getShapeFromPage(1, 0));
        uno::Reference<text::XText> xText
            = uno::Reference<text::XTextRange>(xShape, uno::UNO_QUERY_THROW)->getText();
        CPPUNIT_ASSERT_MESSAGE("Not a text shape", xText.is());
        uno::Reference<beans::XPropertySet> xPropSet(xText, uno::UNO_QUERY_THROW);

        uno::Reference<container::XIndexAccess> xNumRule;
        xPropSet->getPropertyValue(u"NumberingRules"_ustr) >>= xNumRule;
        cpo::uno::Sequence<beans::PropertyValue> aBulletProps;
        xNumRule->getByIndex(0) >>= aBulletProps;

        for (beans::PropertyValue const& rProp : aBulletProps)
        {
            if (rProp.Name == "NumberingType")
                CPPUNIT_ASSERT_EQUAL(sal_Int16(style::NumberingType::CHAR_SPECIAL),
                                     rProp.Value.get<sal_Int16>());
            if (rProp.Name == "LeftMargin")
                CPPUNIT_ASSERT_EQUAL(sal_Int32(635), rProp.Value.get<sal_Int32>());
        }
    }
}

namespace
{
bool checkPatternValues(std::vector<sal_uInt8>& rExpected, const Bitmap& rBitmap)
{
    bool bResult = true;

    const Color aFGColor(COL_LIGHTRED);
    const Color aBGColor(COL_WHITE);

    BitmapScopedReadAccess pAccess(rBitmap);
    for (tools::Long y = 0; y < pAccess->Height(); ++y)
    {
        Scanline pScanline = pAccess->GetScanline(y);
        for (tools::Long x = 0; x < pAccess->Width(); ++x)
        {
            Color aColor = pAccess->GetPixelFromData(pScanline, x);
            sal_uInt8 aValue = rExpected[y * 8 + x];

            if (aValue == 1 && aColor != aFGColor)
                bResult = false;
            else if (aValue == 0 && aColor != aBGColor)
                bResult = false;
        }
    }

    return bResult;
}

} // end anonymous namespace

bool SdImportTest2::checkPattern(int nShapeNumber, std::vector<sal_uInt8>& rExpected)
{
    uno::Reference<beans::XPropertySet> xShape(getShapeFromPage(nShapeNumber, 0));
    CPPUNIT_ASSERT_MESSAGE("Not a shape", xShape.is());

    Bitmap aBitmap;
    if (xShape.is())
    {
        cpo::uno::Any aBitmapAny = xShape->getPropertyValue(u"FillBitmap"_ustr);
        uno::Reference<awt::XBitmap> xBitmap;
        if (aBitmapAny >>= xBitmap)
        {
            cpo::uno::Sequence<sal_Int8> aBitmapSequence(xBitmap->getDIB());
            SvMemoryStream aBitmapStream(aBitmapSequence.getArray(), aBitmapSequence.getLength(),
                                         StreamMode::READ);
            ReadDIB(aBitmap, aBitmapStream, true);
        }
    }
    CPPUNIT_ASSERT_EQUAL(tools::Long(8), aBitmap.GetSizePixel().Width());
    CPPUNIT_ASSERT_EQUAL(tools::Long(8), aBitmap.GetSizePixel().Height());
    return checkPatternValues(rExpected, aBitmap);
}

/* Test checks that importing a PPT file with all supported fill patterns is
 * correctly imported as a tiled fill bitmap with the expected pattern.
 */
CPPUNIT_TEST_FIXTURE(SdImportTest2, testPatternImport)
{
    createSdImpressDoc("ppt/FillPatterns.ppt");

    std::vector<sal_uInt8> aExpectedPattern1 = {
        1, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0,
        0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 1, 0, 0, 0, 0, 0, 0, 0,
        0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0,
    };
    std::vector<sal_uInt8> aExpectedPattern2 = {
        1, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 1, 0,
        0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 1, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0,
        0, 0, 0, 0, 0, 0, 0, 0, 1, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0,
    };
    std::vector<sal_uInt8> aExpectedPattern3 = {
        1, 0, 0, 0, 1, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 1, 0, 0, 0,
        1, 0, 0, 0, 0, 0, 0, 0, 0, 0, 1, 0, 0, 0, 1, 0, 0, 0, 0, 0, 0, 0,
        0, 0, 0, 0, 0, 0, 1, 0, 0, 0, 1, 0, 0, 0, 0, 0, 0, 0, 0, 0,
    };
    std::vector<sal_uInt8> aExpectedPattern4 = {
        1, 0, 0, 0, 1, 0, 0, 0, 0, 0, 1, 0, 0, 0, 1, 0, 1, 0, 0, 0, 1, 0,
        0, 0, 0, 0, 1, 0, 0, 0, 1, 0, 1, 0, 0, 0, 1, 0, 0, 0, 0, 0, 1, 0,
        0, 0, 1, 0, 1, 0, 0, 0, 1, 0, 0, 0, 0, 0, 1, 0, 0, 0, 1, 0,
    };
    std::vector<sal_uInt8> aExpectedPattern5 = {
        1, 0, 1, 0, 1, 0, 1, 0, 0, 1, 0, 0, 0, 1, 0, 0, 1, 0, 1, 0, 1, 0,
        1, 0, 0, 0, 0, 1, 0, 0, 0, 1, 1, 0, 1, 0, 1, 0, 1, 0, 0, 1, 0, 0,
        0, 1, 0, 0, 1, 0, 1, 0, 1, 0, 1, 0, 0, 0, 0, 1, 0, 0, 0, 1,
    };
    std::vector<sal_uInt8> aExpectedPattern6 = {
        1, 0, 1, 0, 1, 0, 1, 0, 0, 1, 0, 1, 0, 1, 0, 1, 1, 0, 1, 0, 1, 0,
        1, 0, 0, 1, 0, 1, 0, 0, 0, 1, 1, 0, 1, 0, 1, 0, 1, 0, 0, 1, 0, 1,
        0, 1, 0, 1, 1, 0, 1, 0, 1, 0, 1, 0, 0, 0, 0, 1, 0, 1, 0, 1,
    };
    std::vector<sal_uInt8> aExpectedPattern7 = {
        1, 0, 1, 0, 1, 0, 1, 0, 0, 1, 0, 1, 0, 1, 0, 1, 1, 0, 1, 0, 1, 0,
        1, 0, 0, 1, 0, 1, 0, 1, 0, 1, 1, 0, 1, 0, 1, 0, 1, 0, 0, 1, 0, 1,
        0, 1, 0, 1, 1, 0, 1, 0, 1, 0, 1, 0, 0, 1, 0, 1, 0, 1, 0, 1,
    };
    std::vector<sal_uInt8> aExpectedPattern8 = {
        1, 1, 1, 0, 1, 1, 1, 0, 0, 1, 0, 1, 0, 1, 0, 1, 1, 0, 1, 1, 1, 0,
        1, 1, 0, 1, 0, 1, 0, 1, 0, 1, 1, 1, 1, 0, 1, 1, 1, 0, 0, 1, 0, 1,
        0, 1, 0, 1, 1, 0, 1, 1, 1, 0, 1, 1, 0, 1, 0, 1, 0, 1, 0, 1,
    };
    std::vector<sal_uInt8> aExpectedPattern9 = {
        0, 1, 1, 1, 0, 1, 1, 1, 1, 1, 0, 1, 1, 1, 0, 1, 0, 1, 1, 1, 0, 1,
        1, 1, 1, 1, 0, 1, 1, 1, 0, 1, 0, 1, 1, 1, 0, 1, 1, 1, 1, 1, 0, 1,
        1, 1, 0, 1, 0, 1, 1, 1, 0, 1, 1, 1, 1, 1, 0, 1, 1, 1, 0, 1,
    };
    std::vector<sal_uInt8> aExpectedPattern10 = {
        0, 1, 1, 1, 0, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 0, 1, 1, 1,
        0, 1, 1, 1, 1, 1, 1, 1, 1, 1, 0, 1, 1, 1, 0, 1, 1, 1, 1, 1, 1, 1,
        1, 1, 1, 1, 1, 1, 0, 1, 1, 1, 0, 1, 1, 1, 1, 1, 1, 1, 1, 1,
    };
    std::vector<sal_uInt8> aExpectedPattern11 = {
        1, 1, 1, 0, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1,
        1, 0, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 0, 1, 1, 1, 1, 1, 1, 1, 1,
        1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 0, 1, 1, 1, 1, 1, 1, 1, 1,
    };
    std::vector<sal_uInt8> aExpectedPattern12 = {
        1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1,
        1, 1, 1, 1, 1, 1, 0, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1,
        1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 0, 1, 1, 1, 1, 1, 1, 1,
    };
    std::vector<sal_uInt8> aExpectedPatternLine1 = {
        1, 0, 0, 0, 1, 0, 0, 0, 0, 1, 0, 0, 0, 1, 0, 0, 0, 0, 1, 0, 0, 0,
        1, 0, 0, 0, 0, 1, 0, 0, 0, 1, 1, 0, 0, 0, 1, 0, 0, 0, 0, 1, 0, 0,
        0, 1, 0, 0, 0, 0, 1, 0, 0, 0, 1, 0, 0, 0, 0, 1, 0, 0, 0, 1,
    };
    std::vector<sal_uInt8> aExpectedPatternLine2 = {
        0, 0, 0, 1, 0, 0, 0, 1, 0, 0, 1, 0, 0, 0, 1, 0, 0, 1, 0, 0, 0, 1,
        0, 0, 1, 0, 0, 0, 1, 0, 0, 0, 0, 0, 0, 1, 0, 0, 0, 1, 0, 0, 1, 0,
        0, 0, 1, 0, 0, 1, 0, 0, 0, 1, 0, 0, 1, 0, 0, 0, 1, 0, 0, 0,
    };
    std::vector<sal_uInt8> aExpectedPatternLine3 = {
        1, 1, 0, 0, 1, 1, 0, 0, 0, 1, 1, 0, 0, 1, 1, 0, 0, 0, 1, 1, 0, 0,
        1, 1, 1, 0, 0, 1, 1, 0, 0, 1, 1, 1, 0, 0, 1, 1, 0, 0, 0, 1, 1, 0,
        0, 1, 1, 0, 0, 0, 1, 1, 0, 0, 1, 1, 1, 0, 0, 1, 1, 0, 0, 1,
    };
    std::vector<sal_uInt8> aExpectedPatternLine4 = {
        0, 0, 1, 1, 0, 0, 1, 1, 0, 1, 1, 0, 0, 1, 1, 0, 1, 1, 0, 0, 1, 1,
        0, 0, 1, 0, 0, 1, 1, 0, 0, 1, 0, 0, 1, 1, 0, 0, 1, 1, 0, 1, 1, 0,
        0, 1, 1, 0, 1, 1, 0, 0, 1, 1, 0, 0, 1, 0, 0, 1, 1, 0, 0, 1,
    };
    std::vector<sal_uInt8> aExpectedPatternLine5 = {
        1, 1, 0, 0, 0, 0, 0, 1, 1, 1, 1, 0, 0, 0, 0, 0, 0, 1, 1, 1, 0, 0,
        0, 0, 0, 0, 1, 1, 1, 0, 0, 0, 0, 0, 0, 1, 1, 1, 0, 0, 0, 0, 0, 0,
        1, 1, 1, 0, 0, 0, 0, 0, 0, 1, 1, 1, 1, 0, 0, 0, 0, 0, 1, 1,
    };
    std::vector<sal_uInt8> aExpectedPatternLine6 = {
        1, 0, 0, 0, 0, 0, 1, 1, 0, 0, 0, 0, 0, 1, 1, 1, 0, 0, 0, 0, 1, 1,
        1, 0, 0, 0, 0, 1, 1, 1, 0, 0, 0, 0, 1, 1, 1, 0, 0, 0, 0, 1, 1, 1,
        0, 0, 0, 0, 1, 1, 1, 0, 0, 0, 0, 0, 1, 1, 0, 0, 0, 0, 0, 1,
    };
    std::vector<sal_uInt8> aExpectedPatternLine7 = {
        1, 0, 0, 0, 1, 0, 0, 0, 1, 0, 0, 0, 1, 0, 0, 0, 1, 0, 0, 0, 1, 0,
        0, 0, 1, 0, 0, 0, 1, 0, 0, 0, 1, 0, 0, 0, 1, 0, 0, 0, 1, 0, 0, 0,
        1, 0, 0, 0, 1, 0, 0, 0, 1, 0, 0, 0, 1, 0, 0, 0, 1, 0, 0, 0,
    };
    std::vector<sal_uInt8> aExpectedPatternLine8 = {
        1, 1, 1, 1, 1, 1, 1, 1, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0,
        0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 1, 1, 1, 1, 1, 1, 1, 1, 0, 0, 0, 0,
        0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0,
    };
    std::vector<sal_uInt8> aExpectedPatternLine9 = {
        0, 1, 0, 1, 0, 1, 0, 1, 0, 1, 0, 1, 0, 1, 0, 1, 0, 1, 0, 1, 0, 1,
        0, 1, 0, 1, 0, 1, 0, 1, 0, 1, 0, 1, 0, 1, 0, 1, 0, 1, 0, 1, 0, 1,
        0, 1, 0, 1, 0, 1, 0, 1, 0, 1, 0, 1, 0, 1, 0, 1, 0, 1, 0, 1,
    };
    std::vector<sal_uInt8> aExpectedPatternLine10 = {
        1, 1, 1, 1, 1, 1, 1, 1, 0, 0, 0, 0, 0, 0, 0, 0, 1, 1, 1, 1, 1, 1,
        1, 1, 0, 0, 0, 0, 0, 0, 0, 0, 1, 1, 1, 1, 1, 1, 1, 1, 0, 0, 0, 0,
        0, 0, 0, 0, 1, 1, 1, 1, 1, 1, 1, 1, 0, 0, 0, 0, 0, 0, 0, 0,
    };
    std::vector<sal_uInt8> aExpectedPatternLine11 = {
        1, 1, 0, 0, 1, 1, 0, 0, 1, 1, 0, 0, 1, 1, 0, 0, 1, 1, 0, 0, 1, 1,
        0, 0, 1, 1, 0, 0, 1, 1, 0, 0, 1, 1, 0, 0, 1, 1, 0, 0, 1, 1, 0, 0,
        1, 1, 0, 0, 1, 1, 0, 0, 1, 1, 0, 0, 1, 1, 0, 0, 1, 1, 0, 0,
    };
    std::vector<sal_uInt8> aExpectedPatternLine12 = {
        1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 0, 0, 0, 0, 0, 0,
        0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1,
        1, 1, 1, 1, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0,
    };

    CPPUNIT_ASSERT_MESSAGE("Pattern1 - 5%", checkPattern(0, aExpectedPattern1));
    CPPUNIT_ASSERT_MESSAGE("Pattern2 - 10%", checkPattern(1, aExpectedPattern2));
    CPPUNIT_ASSERT_MESSAGE("Pattern3 - 20%", checkPattern(2, aExpectedPattern3));
    CPPUNIT_ASSERT_MESSAGE("Pattern4 - 25%", checkPattern(3, aExpectedPattern4));
    CPPUNIT_ASSERT_MESSAGE("Pattern5 - 30%", checkPattern(4, aExpectedPattern5));
    CPPUNIT_ASSERT_MESSAGE("Pattern6 - 40%", checkPattern(5, aExpectedPattern6));
    CPPUNIT_ASSERT_MESSAGE("Pattern7 - 50%", checkPattern(6, aExpectedPattern7));
    CPPUNIT_ASSERT_MESSAGE("Pattern8 - 60%", checkPattern(7, aExpectedPattern8));
    CPPUNIT_ASSERT_MESSAGE("Pattern9 - 70%", checkPattern(8, aExpectedPattern9));
    CPPUNIT_ASSERT_MESSAGE("Pattern10 - 75%", checkPattern(9, aExpectedPattern10));
    CPPUNIT_ASSERT_MESSAGE("Pattern11 - 80%", checkPattern(10, aExpectedPattern11));
    CPPUNIT_ASSERT_MESSAGE("Pattern12 - 90%", checkPattern(11, aExpectedPattern12));

    CPPUNIT_ASSERT_MESSAGE("Pattern13 - Light downward diagonal",
                           checkPattern(12, aExpectedPatternLine1));
    CPPUNIT_ASSERT_MESSAGE("Pattern14 - Light upward diagonal",
                           checkPattern(13, aExpectedPatternLine2));
    CPPUNIT_ASSERT_MESSAGE("Pattern15 - Dark downward diagonal",
                           checkPattern(14, aExpectedPatternLine3));
    CPPUNIT_ASSERT_MESSAGE("Pattern16 - Dark upward diagonal",
                           checkPattern(15, aExpectedPatternLine4));
    CPPUNIT_ASSERT_MESSAGE("Pattern17 - Wide downward diagonal",
                           checkPattern(16, aExpectedPatternLine5));
    CPPUNIT_ASSERT_MESSAGE("Pattern18 - Wide upward diagonal",
                           checkPattern(17, aExpectedPatternLine6));

    CPPUNIT_ASSERT_MESSAGE("Pattern19 - Light vertical", checkPattern(18, aExpectedPatternLine7));
    CPPUNIT_ASSERT_MESSAGE("Pattern20 - Light horizontal", checkPattern(19, aExpectedPatternLine8));
    CPPUNIT_ASSERT_MESSAGE("Pattern21 - Narrow vertical", checkPattern(20, aExpectedPatternLine9));
    CPPUNIT_ASSERT_MESSAGE("Pattern22 - Narrow horizontal",
                           checkPattern(21, aExpectedPatternLine10));
    CPPUNIT_ASSERT_MESSAGE("Pattern23 - Dark vertical", checkPattern(22, aExpectedPatternLine11));
    CPPUNIT_ASSERT_MESSAGE("Pattern24 - Dark horizontal", checkPattern(23, aExpectedPatternLine12));

    // TODO: other patterns in the test document
}

CPPUNIT_TEST_FIXTURE(SdImportTest2, testColumnWidthIsTheNearestStep)
{
    // Each of the three columns is as wide as the document states, to the nearest step the model
    // measures in, so the table keeps the width it was given as closely as it can be held.
    createSdImpressDoc("pptx/tdf100926.pptx");
    const SdrPage* pPage = GetPage(1);
    CPPUNIT_ASSERT(pPage != nullptr);

    sdr::table::SdrTableObj* pTableObj = dynamic_cast<sdr::table::SdrTableObj*>(pPage->GetObj(0));
    CPPUNIT_ASSERT(pTableObj != nullptr);

    uno::Reference<table::XTable> xTable(pTableObj->getTable());
    uno::Reference<container::XIndexAccess> xColumns(xTable->getColumns(), uno::UNO_QUERY_THROW);
    CPPUNIT_ASSERT_EQUAL(sal_Int32(3), xColumns->getCount());

    for (sal_Int32 nColumn = 0; nColumn < 3; ++nColumn)
    {
        uno::Reference<beans::XPropertySet> xColumn(xColumns->getByIndex(nColumn),
                                                    uno::UNO_QUERY_THROW);
        sal_Int32 nWidth = 0;
        xColumn->getPropertyValue(u"Width"_ustr) >>= nWidth;
        CPPUNIT_ASSERT_EQUAL(sal_Int32(7526), nWidth);
    }
}

CPPUNIT_TEST_FIXTURE(SdImportTest2, testTdf100926)
{
    createSdImpressDoc("pptx/tdf100926.pptx");
    const SdrPage* pPage = GetPage(1);
    CPPUNIT_ASSERT(pPage != nullptr);

    sdr::table::SdrTableObj* pTableObj = dynamic_cast<sdr::table::SdrTableObj*>(pPage->GetObj(0));
    CPPUNIT_ASSERT(pTableObj != nullptr);
    uno::Reference<table::XCellRange> xTable(pTableObj->getTable(), uno::UNO_QUERY_THROW);

    sal_Int32 nRotation = 0;
    uno::Reference<beans::XPropertySet> xCell(xTable->getCellByPosition(0, 0),
                                              uno::UNO_QUERY_THROW);
    xCell->getPropertyValue(u"RotateAngle"_ustr) >>= nRotation;
    CPPUNIT_ASSERT_EQUAL(sal_Int32(27000), nRotation);

    xCell.set(xTable->getCellByPosition(1, 0), uno::UNO_QUERY_THROW);
    xCell->getPropertyValue(u"RotateAngle"_ustr) >>= nRotation;
    CPPUNIT_ASSERT_EQUAL(sal_Int32(9000), nRotation);

    xCell.set(xTable->getCellByPosition(2, 0), uno::UNO_QUERY_THROW);
    xCell->getPropertyValue(u"RotateAngle"_ustr) >>= nRotation;
    CPPUNIT_ASSERT_EQUAL(sal_Int32(0), nRotation);
}

CPPUNIT_TEST_FIXTURE(SdImportTest2, testTdf89064)
{
    createSdImpressDoc("pptx/tdf89064.pptx");
    uno::Reference<presentation::XPresentationPage> xPage(getPage(0), uno::UNO_QUERY_THROW);
    uno::Reference<drawing::XDrawPage> xNotesPage(xPage->getNotesPage(), uno::UNO_SET_THROW);
    CPPUNIT_ASSERT_EQUAL(static_cast<sal_Int32>(1), xNotesPage->getCount());
}

CPPUNIT_TEST_FIXTURE(SdImportTest2, testNotesPageTheme)
{
    // The notes master of this document names a theme of its own.
    createSdImpressDoc("pptx/tdf104788.pptx");
    uno::Reference<presentation::XPresentationPage> xPage(getPage(0), uno::UNO_QUERY_THROW);
    uno::Reference<drawing::XDrawPage> xNotesPage(xPage->getNotesPage(), uno::UNO_SET_THROW);
    for (sal_Int32 nShape = 0; nShape < xNotesPage->getCount(); ++nShape)
    {
        uno::Reference<text::XText> xText(xNotesPage->getShapeByIndex(nShape), uno::UNO_QUERY);
        if (!xText.is())
            continue;
        uno::Reference<container::XEnumerationAccess> xParagraphs(xText, uno::UNO_QUERY_THROW);
        uno::Reference<container::XEnumeration> xEnum(xParagraphs->createEnumeration());
        while (xEnum->hasMoreElements())
        {
            uno::Reference<container::XEnumerationAccess> xPortions(xEnum->nextElement(),
                                                                    uno::UNO_QUERY);
            if (!xPortions.is())
                continue;
            uno::Reference<container::XEnumeration> xPortionEnum(xPortions->createEnumeration());
            while (xPortionEnum->hasMoreElements())
            {
                uno::Reference<beans::XPropertySet> xPortion(xPortionEnum->nextElement(),
                                                             uno::UNO_QUERY);
                if (!xPortion.is())
                    continue;
                OUString aFontName;
                xPortion->getPropertyValue(u"CharFontName"_ustr) >>= aFontName;
                // The text takes the font the theme names, not the name of the slot it sits in.
                CPPUNIT_ASSERT_EQUAL_MESSAGE("unresolved theme font on a notes page", false,
                                             aFontName.startsWith("+"));
            }
        }
    }
}

CPPUNIT_TEST_FIXTURE(SdImportTest2, testTdf108925)
{
    // Test document contains bulleting with too small bullet size (1%) which breaks the lower constraint
    // So it should be converted to the lowest allowed value (25%).

    createSdImpressDoc("odp/tdf108925.odp");
    const SdrPage* pPage = GetPage(1);
    SdrTextObj* pTxtObj = DynCastSdrTextObj(pPage->GetObj(0));
    CPPUNIT_ASSERT_MESSAGE("No text object", pTxtObj != nullptr);
    const EditTextObject& aEdit = pTxtObj->GetOutlinerParaObject()->GetTextObject();

    const SvxNumBulletItem* pNumFmt = aEdit.GetParaAttribs(0).GetItem(EE_PARA_NUMBULLET);
    CPPUNIT_ASSERT(pNumFmt);
    CPPUNIT_ASSERT_EQUAL(sal_uInt16(25), pNumFmt->GetNumRule().GetLevel(0).GetBulletRelSize());
}

CPPUNIT_TEST_FIXTURE(SdImportTest2, testTdf109067)
{
    createSdImpressDoc("pptx/tdf109067.pptx");
    uno::Reference<beans::XPropertySet> xShape(getShapeFromPage(0, 0), uno::UNO_SET_THROW);
    awt::Gradient gradient;
    CPPUNIT_ASSERT(xShape->getPropertyValue(u"FillGradient"_ustr) >>= gradient);
    CPPUNIT_ASSERT_EQUAL(sal_Int16(450), gradient.Angle);
}

CPPUNIT_TEST_FIXTURE(SdImportTest2, testTdf109187)
{
    createSdImpressDoc("pptx/tdf109187.pptx");
    uno::Reference<beans::XPropertySet> xArrow1(getShapeFromPage(0, 0), uno::UNO_SET_THROW);
    awt::Gradient aGradient1;
    CPPUNIT_ASSERT(xArrow1->getPropertyValue(u"FillGradient"_ustr) >>= aGradient1);
    CPPUNIT_ASSERT_EQUAL(sal_Int16(2250), aGradient1.Angle);
    uno::Reference<beans::XPropertySet> xArrow2(getShapeFromPage(1, 0), uno::UNO_SET_THROW);
    awt::Gradient aGradient2;
    CPPUNIT_ASSERT(xArrow2->getPropertyValue(u"FillGradient"_ustr) >>= aGradient2);
    CPPUNIT_ASSERT_EQUAL(sal_Int16(1350), aGradient2.Angle);
}

CPPUNIT_TEST_FIXTURE(SdImportTest2, testTdf108926)
{
    createSdImpressDoc("pptx/tdf108926.ppt");
    uno::Reference<presentation::XPresentationPage> xPage(getPage(0), uno::UNO_QUERY_THROW);
    uno::Reference<drawing::XDrawPage> xNotesPage(xPage->getNotesPage(), uno::UNO_SET_THROW);
    CPPUNIT_ASSERT_EQUAL(static_cast<sal_Int32>(2), xNotesPage->getCount());

    // Second object should be imported as an empty presentation shape
    uno::Reference<beans::XPropertySet> xPresentationShape(xNotesPage->getShapeByIndex(1));
    CPPUNIT_ASSERT(xPresentationShape.is());
    bool bIsEmptyPresObject = false;
    xPresentationShape->getPropertyValue(u"IsEmptyPresentationObject"_ustr) >>= bIsEmptyPresObject;
    CPPUNIT_ASSERT(bIsEmptyPresObject);
}

CPPUNIT_TEST_FIXTURE(SdImportTest2, testTdf100065)
{
    createSdImpressDoc("pptx/tdf100065.pptx");

    uno::Reference<container::XIndexAccess> xGroupShape1(getShapeFromPage(0, 0),
                                                         uno::UNO_QUERY_THROW);
    uno::Reference<beans::XPropertySet> xShape1(xGroupShape1->getByIndex(1), uno::UNO_QUERY_THROW);
    sal_Int32 nAngle1;
    CPPUNIT_ASSERT(xShape1->getPropertyValue(u"RotateAngle"_ustr) >>= nAngle1);
    CPPUNIT_ASSERT_EQUAL(sal_Int32(2000), nAngle1);

    uno::Reference<container::XIndexAccess> xGroupShape2(getShapeFromPage(1, 0),
                                                         uno::UNO_QUERY_THROW);
    uno::Reference<beans::XPropertySet> xShape2(xGroupShape2->getByIndex(0), uno::UNO_QUERY_THROW);
    sal_Int32 nAngle2;
    CPPUNIT_ASSERT(xShape2->getPropertyValue(u"RotateAngle"_ustr) >>= nAngle2);
    CPPUNIT_ASSERT_EQUAL(sal_Int32(18000), nAngle2);
}

CPPUNIT_TEST_FIXTURE(SdImportTest2, testTdf90626)
{
    createSdImpressDoc("pptx/tdf90626.pptx");
    const SdrPage* pPage = GetPage(1);
    SdrTextObj* pTxtObj = DynCastSdrTextObj(pPage->GetObj(1));
    CPPUNIT_ASSERT_MESSAGE("No text object", pTxtObj != nullptr);
    const EditTextObject& aEdit = pTxtObj->GetOutlinerParaObject()->GetTextObject();
    for (int i = 0; i < 4; i++)
    {
        const SvxNumBulletItem* pNumFmt = aEdit.GetParaAttribs(i).GetItem(EE_PARA_NUMBULLET);
        CPPUNIT_ASSERT(pNumFmt);
        CPPUNIT_ASSERT_DOUBLES_EQUAL(tools::Long(372),
                                     pNumFmt->GetNumRule().GetLevel(0).GetGraphicSize().getHeight(),
                                     tools::Long(1));
    }
}

CPPUNIT_TEST_FIXTURE(SdImportTest2, testTdf138148)
{
    createSdImpressDoc("pptx/tdf138148.pptx");
    const SdrPage* pPage = GetPage(1);
    SdrTextObj* pTxtObj = DynCastSdrTextObj(pPage->GetObj(0));
    CPPUNIT_ASSERT_MESSAGE("No text object", pTxtObj != nullptr);
    const EditTextObject& aEdit = pTxtObj->GetOutlinerParaObject()->GetTextObject();
    for (int i = 0; i < 2; i++)
    {
        const SvxNumBulletItem* pNumFmt = aEdit.GetParaAttribs(i).GetItem(EE_PARA_NUMBULLET);
        CPPUNIT_ASSERT(pNumFmt);
        CPPUNIT_ASSERT_DOUBLES_EQUAL(tools::Long(444),
                                     pNumFmt->GetNumRule().GetLevel(0).GetGraphicSize().getHeight(),
                                     tools::Long(1));

        // Without the fix in place, this test would have failed with
        // - Expected: 148
        // - Actual  : 444
        CPPUNIT_ASSERT_DOUBLES_EQUAL(tools::Long(148),
                                     pNumFmt->GetNumRule().GetLevel(0).GetGraphicSize().getWidth(),
                                     tools::Long(1));
    }
}

CPPUNIT_TEST_FIXTURE(SdImportTest2, testTdf114488)
{
    // This doc has two images - one WMF and the other PNG (fallback image).
    // When loading this doc, the WMF image should be preferred over the PNG image.

    createSdDrawDoc("odg/tdf114488.fodg");
    uno::Reference<beans::XPropertySet> xShape(getShapeFromPage(0, 0), uno::UNO_SET_THROW);
    uno::Reference<graphic::XGraphic> xGraphic;
    xShape->getPropertyValue(u"Graphic"_ustr) >>= xGraphic;
    CPPUNIT_ASSERT(xGraphic.is());
    OUString sMimeType(comphelper::GraphicMimeTypeHelper::GetMimeTypeForXGraphic(xGraphic));
    CPPUNIT_ASSERT_EQUAL(u"image/x-wmf"_ustr, sMimeType);
}

CPPUNIT_TEST_FIXTURE(SdImportTest2, testTdf134174)
{
    createSdImpressDoc("pptx/tdf134174.pptx");
    uno::Reference<beans::XPropertySet> xShape(getShapeFromPage(0, 0), uno::UNO_SET_THROW);
    CPPUNIT_ASSERT(xShape.is());

    uno::Reference<graphic::XGraphic> xGraphic;
    xShape->getPropertyValue(u"FillBitmap"_ustr) >>= xGraphic;
    CPPUNIT_ASSERT(xGraphic.is());

    Graphic aGraphic(xGraphic);
    Bitmap aBitmap(aGraphic.GetBitmap());
    CPPUNIT_ASSERT_EQUAL(Color(0x8b21db), aBitmap.GetPixelColor(0, 0));
}

CPPUNIT_TEST_FIXTURE(SdImportTest2, testTdf134210)
{
    createSdImpressDoc("pptx/tdf134210.pptx");
    uno::Reference<beans::XPropertySet> xShape(getShapeFromPage(0, 0), uno::UNO_SET_THROW);
    CPPUNIT_ASSERT(xShape.is());

    uno::Reference<graphic::XGraphic> xGraphic;
    xShape->getPropertyValue(u"FillBitmap"_ustr) >>= xGraphic;
    CPPUNIT_ASSERT(xGraphic.is());

    Graphic aGraphic(xGraphic);
    Bitmap aBitmap(aGraphic.GetBitmap());
    CPPUNIT_ASSERT_EQUAL(Color(0x605741), aBitmap.GetPixelColor(0, 0));
}

CPPUNIT_TEST_FIXTURE(SdImportTest2, testTdf114913)
{
    createSdImpressDoc("pptx/tdf114913.pptx");
    SdrTextObj* pTxtObj = DynCastSdrTextObj(GetPage(1)->GetObj(1));
    CPPUNIT_ASSERT_MESSAGE("No text object", pTxtObj != nullptr);
    const SvxNumBulletItem* pItem
        = pTxtObj->GetOutlinerParaObject()->GetTextObject().GetParaAttribs(0).GetItem(
            EE_PARA_NUMBULLET);
    CPPUNIT_ASSERT(pItem);
    CPPUNIT_ASSERT_EQUAL(tools::Long(692),
                         pItem->GetNumRule().GetLevel(0).GetGraphicSize().getHeight());
}

CPPUNIT_TEST_FIXTURE(SdImportTest2, testPptIndentsMetroBlob)
{
    createSdImpressDoc("ppt/indent_multiple_spacings.ppt");
    const SdrPage* pPage = GetPage(1);
    SdrTextObj* pTxtObj = DynCastSdrTextObj(pPage->GetObj(0));
    const EditTextObject& aEdit = pTxtObj->GetOutlinerParaObject()->GetTextObject();
    const SvxNumBulletItem* pNumFmt = aEdit.GetParaAttribs(0).GetItem(EE_PARA_NUMBULLET);
    CPPUNIT_ASSERT_EQUAL(sal_Int32(0), pNumFmt->GetNumRule().GetLevel(0).GetAbsLSpace());
    CPPUNIT_ASSERT_EQUAL(sal_Int32(952), pNumFmt->GetNumRule().GetLevel(1).GetAbsLSpace());
    CPPUNIT_ASSERT_EQUAL(sal_Int32(2540), pNumFmt->GetNumRule().GetLevel(2).GetAbsLSpace());
    CPPUNIT_ASSERT_EQUAL(sal_Int32(3810), pNumFmt->GetNumRule().GetLevel(3).GetAbsLSpace());
}

CPPUNIT_TEST_FIXTURE(SdImportTest2, testPptHangingIndentMetroBlob)
{
    // Verify hanging indent from metroBlob is applied correctly.
    createSdImpressDoc("ppt/hanging-indent.ppt");
    const SdrPage* pPage = GetPage(1);
    SdrTextObj* pTxtObj = DynCastSdrTextObj(pPage->GetObj(0));
    const EditTextObject& aEdit = pTxtObj->GetOutlinerParaObject()->GetTextObject();

    const SvxNumBulletItem* pNum1 = aEdit.GetParaAttribs(1).GetItem(EE_PARA_NUMBULLET);
    CPPUNIT_ASSERT_EQUAL(sal_Int32(1500), pNum1->GetNumRule().GetLevel(1).GetAbsLSpace());
    CPPUNIT_ASSERT_EQUAL(sal_Int32(-1500), pNum1->GetNumRule().GetLevel(1).GetFirstLineOffset());

    const SvxNumBulletItem* pNum2 = aEdit.GetParaAttribs(2).GetItem(EE_PARA_NUMBULLET);
    CPPUNIT_ASSERT_EQUAL(sal_Int32(952), pNum2->GetNumRule().GetLevel(1).GetAbsLSpace());
    CPPUNIT_ASSERT_EQUAL(sal_Int32(-952), pNum2->GetNumRule().GetLevel(1).GetFirstLineOffset());
}

CPPUNIT_TEST_FIXTURE(SdImportTest2, testPptIndentationBullets)
{
    createSdImpressDoc("ppt/ppt-indentation-bullets.ppt");
    const SdrPage* pPage = GetPage(1);
    SdrTextObj* pObj = DynCastSdrTextObj(pPage->GetObj(0));
    const EditTextObject& aE = pObj->GetOutlinerParaObject()->GetTextObject();

    const SvxNumBulletItem* pNum = aE.GetParaAttribs(0).GetItem(EE_PARA_NUMBULLET);
    CPPUNIT_ASSERT_EQUAL(sal_Int32(2500), pNum->GetNumRule().GetLevel(0).GetAbsLSpace());
    CPPUNIT_ASSERT_EQUAL(sal_Int32(-1500), pNum->GetNumRule().GetLevel(0).GetFirstLineOffset());
    const SvxNumBulletItem* pNum1 = aE.GetParaAttribs(1).GetItem(EE_PARA_NUMBULLET);
    CPPUNIT_ASSERT_EQUAL(sal_Int32(3000), pNum1->GetNumRule().GetLevel(0).GetAbsLSpace());
    CPPUNIT_ASSERT_EQUAL(sal_Int32(-1500), pNum1->GetNumRule().GetLevel(0).GetFirstLineOffset());
    const SvxNumBulletItem* pNum2 = aE.GetParaAttribs(2).GetItem(EE_PARA_NUMBULLET);
    CPPUNIT_ASSERT_EQUAL(sal_Int32(3000), pNum2->GetNumRule().GetLevel(0).GetAbsLSpace());
    CPPUNIT_ASSERT_EQUAL(sal_Int32(-1000), pNum2->GetNumRule().GetLevel(0).GetFirstLineOffset());
}

CPPUNIT_TEST_FIXTURE(SdImportTest2, testTdf114821)
{
    cpo::uno::Any aAny;

    createSdImpressDoc("pptx/tdf114821.pptx");

    uno::Reference<beans::XPropertySet> xPropSet(getShapeFromPage(0, 0));
    aAny = xPropSet->getPropertyValue(u"Model"_ustr);
    CPPUNIT_ASSERT_MESSAGE("The shape doesn't have the property", aAny.hasValue());

    uno::Reference<chart::XChartDocument> xChartDoc;
    aAny >>= xChartDoc;
    CPPUNIT_ASSERT_MESSAGE("failed to load chart", xChartDoc.is());
    uno::Reference<chart2::XChartDocument> xChart2Doc(xChartDoc, uno::UNO_QUERY);
    CPPUNIT_ASSERT_MESSAGE("failed to load chart", xChart2Doc.is());

    uno::Reference<chart2::XDiagram> xBCooSysCnt(xChart2Doc->getFirstDiagram());
    cpo::uno::Sequence<uno::Reference<chart2::XCoordinateSystem>> aCooSysSeq(
        xBCooSysCnt->getCoordinateSystems());
    uno::Reference<chart2::XChartTypeContainer> xCTCnt(aCooSysSeq[0], uno::UNO_QUERY);

    uno::Reference<chart2::XChartType> xDSCnt(xCTCnt->getChartTypes()[0]);
    CPPUNIT_ASSERT_MESSAGE("failed to load data series", xDSCnt.is());
    cpo::uno::Sequence<uno::Reference<chart2::XDataSeries>> aSeriesSeq(xDSCnt->getDataSeries());
    CPPUNIT_ASSERT_EQUAL_MESSAGE("Invalid Series count", static_cast<sal_Int32>(1),
                                 aSeriesSeq.getLength());

    // These Labels have custom position, so the exported LabelPlacement (reference point) by MSO is OUTSIDE/OUTEND
    // Check the first label
    const cpo::uno::Reference<css::beans::XPropertySet> aPropSet0(
        aSeriesSeq[0]->getDataPointByIndex(0));
    CPPUNIT_ASSERT(aPropSet0.is());
    sal_Int32 aPlacement;
    aPropSet0->getPropertyValue(u"LabelPlacement"_ustr) >>= aPlacement;
    CPPUNIT_ASSERT_EQUAL(css::chart::DataLabelPlacement::OUTSIDE, aPlacement);

    // Check the second label
    const cpo::uno::Reference<css::beans::XPropertySet> aPropSet1(
        aSeriesSeq[0]->getDataPointByIndex(1));
    CPPUNIT_ASSERT(aPropSet1.is());
    aPropSet1->getPropertyValue(u"LabelPlacement"_ustr) >>= aPlacement;
    CPPUNIT_ASSERT_EQUAL(css::chart::DataLabelPlacement::OUTSIDE, aPlacement);

    // Check the third label
    const cpo::uno::Reference<css::beans::XPropertySet> aPropSet2(
        aSeriesSeq[0]->getDataPointByIndex(2));
    CPPUNIT_ASSERT(aPropSet2.is());
    aPropSet2->getPropertyValue(u"LabelPlacement"_ustr) >>= aPlacement;
    CPPUNIT_ASSERT_EQUAL(css::chart::DataLabelPlacement::OUTSIDE, aPlacement);
}

CPPUNIT_TEST_FIXTURE(SdImportTest2, testTdf115394)
{
    createSdImpressDoc("pptx/tdf115394.pptx");
    double fTransitionDuration;

    SdXImpressDocument* pXImpressDocument = dynamic_cast<SdXImpressDocument*>(mxComponent.get());
    CPPUNIT_ASSERT(pXImpressDocument);
    SdDrawDocument* pDoc = pXImpressDocument->GetDoc();

    // Slow in MS formats
    SdPage* pPage1 = pDoc->GetSdPage(0, PageKind::Standard);
    fTransitionDuration = pPage1->getTransitionDuration();
    CPPUNIT_ASSERT_EQUAL(1.0, fTransitionDuration);

    // Medium in MS formats
    SdPage* pPage2 = pDoc->GetSdPage(1, PageKind::Standard);
    fTransitionDuration = pPage2->getTransitionDuration();
    CPPUNIT_ASSERT_EQUAL(0.75, fTransitionDuration);

    // Fast in MS formats
    SdPage* pPage3 = pDoc->GetSdPage(2, PageKind::Standard);
    fTransitionDuration = pPage3->getTransitionDuration();
    CPPUNIT_ASSERT_EQUAL(0.5, fTransitionDuration);

    // Custom values
    SdPage* pPage4 = pDoc->GetSdPage(3, PageKind::Standard);
    fTransitionDuration = pPage4->getTransitionDuration();
    CPPUNIT_ASSERT_EQUAL(0.25, fTransitionDuration);

    SdPage* pPage5 = pDoc->GetSdPage(4, PageKind::Standard);
    fTransitionDuration = pPage5->getTransitionDuration();
    CPPUNIT_ASSERT_EQUAL(4.25, fTransitionDuration);
}

CPPUNIT_TEST_FIXTURE(SdImportTest2, testTdf115394PPT)
{
    createSdImpressDoc("ppt/tdf115394.ppt");
    double fTransitionDuration;

    SdXImpressDocument* pXImpressDocument = dynamic_cast<SdXImpressDocument*>(mxComponent.get());
    CPPUNIT_ASSERT(pXImpressDocument);
    SdDrawDocument* pDoc = pXImpressDocument->GetDoc();

    // Fast
    SdPage* pPage1 = pDoc->GetSdPage(0, PageKind::Standard);
    fTransitionDuration = pPage1->getTransitionDuration();
    CPPUNIT_ASSERT_EQUAL(0.5, fTransitionDuration);

    // Medium
    SdPage* pPage2 = pDoc->GetSdPage(1, PageKind::Standard);
    fTransitionDuration = pPage2->getTransitionDuration();
    CPPUNIT_ASSERT_EQUAL(0.75, fTransitionDuration);

    // Slow
    SdPage* pPage3 = pDoc->GetSdPage(2, PageKind::Standard);
    fTransitionDuration = pPage3->getTransitionDuration();
    CPPUNIT_ASSERT_EQUAL(1.0, fTransitionDuration);
}

CPPUNIT_TEST_FIXTURE(SdImportTest2, testTdf51340)
{
    // Line spacing was not inherited from upper levels (slide layout, master slide)

    createSdImpressDoc("pptx/tdf51340.pptx");
    uno::Reference<beans::XPropertySet> xShape(getShapeFromPage(1, 0));

    // First paragraph has a 90% line spacing set on master slide
    uno::Reference<text::XTextRange> xParagraph(getParagraphFromShape(0, xShape));
    uno::Reference<beans::XPropertySet> xPropSet(xParagraph, uno::UNO_QUERY_THROW);
    css::style::LineSpacing aSpacing;
    xPropSet->getPropertyValue(u"ParaLineSpacing"_ustr) >>= aSpacing;
    CPPUNIT_ASSERT_EQUAL(css::style::LineSpacingMode::PROP, aSpacing.Mode);
    CPPUNIT_ASSERT_EQUAL(static_cast<sal_Int16>(90), aSpacing.Height);

    // Second paragraph has a 125% line spacing set on slide layout
    xParagraph.set(getParagraphFromShape(1, xShape));
    xPropSet.set(xParagraph, uno::UNO_QUERY_THROW);
    xPropSet->getPropertyValue(u"ParaLineSpacing"_ustr) >>= aSpacing;
    CPPUNIT_ASSERT_EQUAL(css::style::LineSpacingMode::PROP, aSpacing.Mode);
    CPPUNIT_ASSERT_EQUAL(static_cast<sal_Int16>(125), aSpacing.Height);

    // Third paragraph has a 70% line spacing set directly on normal slide (master slide property is overridden)
    xParagraph.set(getParagraphFromShape(2, xShape));
    xPropSet.set(xParagraph, uno::UNO_QUERY_THROW);
    xPropSet->getPropertyValue(u"ParaLineSpacing"_ustr) >>= aSpacing;
    CPPUNIT_ASSERT_EQUAL(css::style::LineSpacingMode::PROP, aSpacing.Mode);
    CPPUNIT_ASSERT_EQUAL(static_cast<sal_Int16>(70), aSpacing.Height);

    // Fourth paragraph has a 190% line spacing set directly on normal slide (slide layout property is overridden)
    xParagraph.set(getParagraphFromShape(3, xShape));
    xPropSet.set(xParagraph, uno::UNO_QUERY_THROW);
    xPropSet->getPropertyValue(u"ParaLineSpacing"_ustr) >>= aSpacing;
    CPPUNIT_ASSERT_EQUAL(css::style::LineSpacingMode::PROP, aSpacing.Mode);
    CPPUNIT_ASSERT_EQUAL(static_cast<sal_Int16>(190), aSpacing.Height);
}

CPPUNIT_TEST_FIXTURE(SdImportTest2, testTdf116899)
{
    // This is a PPT created in Impress and roundtripped in PP, the key times become [1, -1] in PP,
    //  a time of -1 (-1000) in PPT means key times have to be distributed evenly between 0 and 1

    createSdImpressDoc("ppt/tdf116899.ppt");

    uno::Reference<drawing::XDrawPagesSupplier> xDoc(mxComponent, uno::UNO_QUERY_THROW);
    uno::Reference<drawing::XDrawPage> xPage(xDoc->getDrawPages()->getDrawPageByIndex(0),
                                             uno::UNO_SET_THROW);
    uno::Reference<animations::XAnimationNodeSupplier> xAnimNodeSupplier(xPage,
                                                                         uno::UNO_QUERY_THROW);
    uno::Reference<animations::XAnimationNode> xRootNode(xAnimNodeSupplier->getAnimationNode());
    std::vector<uno::Reference<animations::XAnimationNode>> aAnimVector;
    anim::create_deep_vector(xRootNode, aAnimVector);
    uno::Reference<animations::XAnimate> xNode(aAnimVector[8], uno::UNO_QUERY_THROW);
    CPPUNIT_ASSERT_EQUAL_MESSAGE("Number of key times in the animation node isn't 2.",
                                 static_cast<sal_Int32>(2), xNode->getKeyTimes().getLength());
    CPPUNIT_ASSERT_EQUAL_MESSAGE(
        "First key time in the animation node isn't 0, key times aren't normalized.", 0.,
        xNode->getKeyTimes()[0]);
    CPPUNIT_ASSERT_EQUAL_MESSAGE(
        "Second key time in the animation node isn't 1, key times aren't normalized.", 1.,
        xNode->getKeyTimes()[1]);
}

CPPUNIT_TEST_FIXTURE(SdImportTest2, testTdf77747)
{
    createSdImpressDoc("ppt/tdf77747.ppt");
    SdrTextObj* pTxtObj = DynCastSdrTextObj(GetPage(1)->GetObj(0));
    CPPUNIT_ASSERT_MESSAGE("No text object", pTxtObj != nullptr);
    const SvxNumBulletItem* pNumFmt
        = pTxtObj->GetOutlinerParaObject()->GetTextObject().GetParaAttribs(0).GetItem(
            EE_PARA_NUMBULLET);
    CPPUNIT_ASSERT(pNumFmt);
    CPPUNIT_ASSERT_EQUAL_MESSAGE("Bullet's suffix is wrong!", u"-"_ustr,
                                 pNumFmt->GetNumRule().GetLevel(0).GetSuffix());
    CPPUNIT_ASSERT_EQUAL_MESSAGE("Bullet's numbering type is wrong!", SVX_NUM_NUMBER_HEBREW,
                                 pNumFmt->GetNumRule().GetLevel(0).GetNumberingType());
}

CPPUNIT_TEST_FIXTURE(SdImportTest2, testTdf116266)
{
    createSdImpressDoc("odp/tdf116266.odp");
    SdXImpressDocument* pXImpressDocument = dynamic_cast<SdXImpressDocument*>(mxComponent.get());
    CPPUNIT_ASSERT(pXImpressDocument);
    SdDrawDocument* pDoc = pXImpressDocument->GetDoc();
    sfx2::LinkManager* rLinkManager = pDoc->GetLinkManager();
    // The document contains one SVG stored as a link.
    CPPUNIT_ASSERT_EQUAL(size_t(1), rLinkManager->GetLinks().size());
}

CPPUNIT_TEST_FIXTURE(SdImportTest2, testPptCrop)
{
    createSdImpressDoc("ppt/crop.ppt");

    uno::Reference<beans::XPropertySet> xPropertySet(getShapeFromPage(/*nShape=*/1, /*nPage=*/0));
    text::GraphicCrop aCrop;
    xPropertySet->getPropertyValue(u"GraphicCrop"_ustr) >>= aCrop;
    // These were all 0, lazy-loading broke cropping.
    CPPUNIT_ASSERT_GREATER(static_cast<sal_Int32>(0), aCrop.Top);
    CPPUNIT_ASSERT_GREATER(static_cast<sal_Int32>(0), aCrop.Bottom);
    CPPUNIT_ASSERT_GREATER(static_cast<sal_Int32>(0), aCrop.Left);
    CPPUNIT_ASSERT_GREATER(static_cast<sal_Int32>(0), aCrop.Right);
}

CPPUNIT_TEST_FIXTURE(SdImportTest2, testTdf149206)
{
    // Check that the image is cropped
    createSdImpressDoc("pptx/tdf149206.pptx");

    uno::Reference<beans::XPropertySet> xPropertySet(getShapeFromPage(/*nShape=*/0, /*nPage=*/0));
    text::GraphicCrop aCrop;
    xPropertySet->getPropertyValue(u"GraphicCrop"_ustr) >>= aCrop;

    CPPUNIT_ASSERT_EQUAL(static_cast<sal_Int32>(0), aCrop.Top);

    // Without the fix in place, this test would have failed with
    // - Expected: 5937
    // - Actual  : 0
    CPPUNIT_ASSERT_EQUAL(static_cast<sal_Int32>(5937), aCrop.Bottom);
    CPPUNIT_ASSERT_EQUAL(static_cast<sal_Int32>(0), aCrop.Left);
    CPPUNIT_ASSERT_EQUAL(static_cast<sal_Int32>(0), aCrop.Right);
}

CPPUNIT_TEST_FIXTURE(SdImportTest2, testtdf163852)
{
    // Check that the svg image is cropped
    createSdImpressDoc("pptx/tdf163852.pptx");

    uno::Reference<beans::XPropertySet> xPropertySet(getShapeFromPage(/*nShape=*/1, /*nPage=*/0));
    text::GraphicCrop aCrop;
    xPropertySet->getPropertyValue(u"GraphicCrop"_ustr) >>= aCrop;

    CPPUNIT_ASSERT_EQUAL(static_cast<sal_Int32>(0), aCrop.Top);
    CPPUNIT_ASSERT_EQUAL(static_cast<sal_Int32>(0), aCrop.Left);
    CPPUNIT_ASSERT_EQUAL(static_cast<sal_Int32>(0), aCrop.Right);
    CPPUNIT_ASSERT_EQUAL(static_cast<sal_Int32>(688), aCrop.Bottom);
}

CPPUNIT_TEST_FIXTURE(SdImportTest2, testTdf149785)
{
    // Without the fix in place, this test would have failed to load the file
    createSdImpressDoc("pptx/tdf149785.pptx");

    const SdrPage* pPage = GetPage(1);
    CPPUNIT_ASSERT_EQUAL(size_t(1), pPage->GetObjCount());
}

CPPUNIT_TEST_FIXTURE(SdImportTest2, testTdf149985)
{
    // Without the fix in place, this test would have failed to load the file
    createSdImpressDoc("pptx/tdf149985.pptx");

    const SdrPage* pPage = GetPage(1);
    CPPUNIT_ASSERT_EQUAL(size_t(1), pPage->GetObjCount());
}

CPPUNIT_TEST_FIXTURE(SdImportTest2, testTdf166030)
{
    // Without the fix in place, no bullet spacing was applied
    createSdImpressDoc("ppt/tdf166030.ppt");
    const SdrPage* pPage = GetPage(1);
    SdrTextObj* pTxtObj = DynCastSdrTextObj(pPage->GetObj(0));
    const EditTextObject& aEdit = pTxtObj->GetOutlinerParaObject()->GetTextObject();
    const SvxNumBulletItem* pNumFmt = aEdit.GetParaAttribs(1).GetItem(EE_PARA_NUMBULLET);
    const SvxNumberFormat& rFmt = pNumFmt->GetNumRule().GetLevel(1);
    CPPUNIT_ASSERT_EQUAL(sal_Int32(952), rFmt.GetAbsLSpace());
}

CPPUNIT_TEST_FIXTURE(SdImportTest2, testTdf150770)
{
    // Without the fix in place, this test would have failed to load the file
    createSdImpressDoc("pptx/tdf150770.pptx");
    uno::Reference<drawing::XDrawPagesSupplier> xDoc(mxComponent, uno::UNO_QUERY);
    CPPUNIT_ASSERT_EQUAL(sal_Int32(4), xDoc->getDrawPages()->getCount());
}

CPPUNIT_TEST_FIXTURE(SdImportTest2, testTdf120028)
{
    // Check that the text shape has 4 columns.
    createSdImpressDoc("pptx/tdf120028.pptx");
    uno::Reference<drawing::XDrawPagesSupplier> xDoc(mxComponent, uno::UNO_QUERY);
    CPPUNIT_ASSERT(xDoc.is());

    uno::Reference<drawing::XDrawPage> xPage(xDoc->getDrawPages()->getDrawPageByIndex(0));
    CPPUNIT_ASSERT(xPage.is());

    uno::Reference<beans::XPropertySet> xShape(getShape(0, xPage));
    uno::Reference<text::XTextColumns> xCols(xShape->getPropertyValue(u"TextColumns"_ustr),
                                             uno::UNO_QUERY_THROW);
    CPPUNIT_ASSERT_EQUAL(static_cast<sal_Int16>(4), xCols->getColumnCount());
    uno::Reference<beans::XPropertySet> xColProps(xCols, uno::UNO_QUERY_THROW);
    CPPUNIT_ASSERT_EQUAL(cpo::uno::Any(sal_Int32(0)),
                         xColProps->getPropertyValue(u"AutomaticDistance"_ustr));

    // Check font size in the shape.
    uno::Reference<text::XTextRange> xParagraph(getParagraphFromShape(0, xShape));
    uno::Reference<text::XTextRange> xRun(getRunFromParagraph(0, xParagraph));
    uno::Reference<beans::XPropertySet> xPropSet(xRun, uno::UNO_QUERY_THROW);
    double fCharHeight = 0;
    xPropSet->getPropertyValue(u"CharHeight"_ustr) >>= fCharHeight;
    CPPUNIT_ASSERT_DOUBLES_EQUAL(13.5, fCharHeight, 1E-12);

    double fFontScale = 0.0;
    xShape->getPropertyValue(u"TextFitToSizeFontScale"_ustr) >>= fFontScale;
    CPPUNIT_ASSERT_DOUBLES_EQUAL(92.0, fFontScale, 1E1);
}

CPPUNIT_TEST_FIXTURE(SdImportTest2, testDescriptionImport)
{
    createSdImpressDoc("pptx/altdescription.pptx");

    uno::Reference<beans::XPropertySet> xPropertySet(getShapeFromPage(/*nShape=*/2, /*nPage=*/0));
    OUString sDesc;

    xPropertySet->getPropertyValue(u"Description"_ustr) >>= sDesc;

    CPPUNIT_ASSERT_EQUAL(u"We Can Do It!"_ustr, sDesc);
}

CPPUNIT_TEST_FIXTURE(SdImportTest2, testTdf83247)
{
    auto GetPause = [this](const OUString& sSrc) {
        loadFromFile(sSrc);
        uno::Reference<presentation::XPresentationSupplier> xPresentationSupplier(mxComponent,
                                                                                  uno::UNO_QUERY);
        uno::Reference<beans::XPropertySet> xPresentationProps(
            xPresentationSupplier->getPresentation(), uno::UNO_QUERY_THROW);

        auto retVal = xPresentationProps->getPropertyValue(u"Pause"_ustr);
        return retVal.get<sal_Int32>();
    };

    // 1. Check that presentation:pause attribute is imported correctly
    CPPUNIT_ASSERT_EQUAL(sal_Int32(10), GetPause(u"odp/loopPause10.odp"_ustr));

    // 2. ODF compliance: if presentation:pause attribute is absent, it must be treated as 0
    CPPUNIT_ASSERT_EQUAL(sal_Int32(0), GetPause(u"odp/loopNoPause.odp"_ustr));

    // 3. Import PPT: pause should be 0
    CPPUNIT_ASSERT_EQUAL(sal_Int32(0), GetPause(u"ppt/loopNoPause.ppt"_ustr));
}

CPPUNIT_TEST_FIXTURE(SdImportTest2, testTdf47365)
{
    createSdImpressDoc("pptx/loopNoPause.pptx");
    uno::Reference<presentation::XPresentationSupplier> xPresentationSupplier(mxComponent,
                                                                              uno::UNO_QUERY_THROW);
    uno::Reference<beans::XPropertySet> xPresentationProps(xPresentationSupplier->getPresentation(),
                                                           uno::UNO_QUERY_THROW);

    const bool bEndlessVal = xPresentationProps->getPropertyValue(u"IsEndless"_ustr).get<bool>();
    const sal_Int32 nPauseVal
        = xPresentationProps->getPropertyValue(u"Pause"_ustr).get<sal_Int32>();

    // Check that we import "loop" attribute of the presentation, and don't introduce any pauses
    CPPUNIT_ASSERT(bEndlessVal);
    CPPUNIT_ASSERT_EQUAL(sal_Int32(0), nPauseVal);
}

CPPUNIT_TEST_FIXTURE(SdImportTest2, testTdf122899)
{
    // tdf122899 FILEOPEN: ppt: old kind arc from MS Office 97 is broken
    // Error was, that the path coordinates of a mso_sptArc shape were read as sal_Int16
    // although they are unsigned 16 bit. This leads to wrong positions of start and end
    // point and results to a huge shape width in the test document.
    createSdImpressDoc("ppt/tdf122899_Arc_90_to_91_clockwise.ppt");
    uno::Reference<drawing::XDrawPagesSupplier> xDrawPagesSupplier(mxComponent,
                                                                   uno::UNO_QUERY_THROW);
    CPPUNIT_ASSERT_MESSAGE("Could not get XDrawPagesSupplier", xDrawPagesSupplier.is());
    uno::Reference<drawing::XDrawPages> xDrawPages(xDrawPagesSupplier->getDrawPages());
    uno::Reference<drawing::XDrawPage> xDrawPage(xDrawPages->getDrawPageByIndex(0), uno::UNO_SET_THROW);
    CPPUNIT_ASSERT_MESSAGE("Could not get xDrawPage", xDrawPage.is());
    uno::Reference<drawing::XShape> xShape(xDrawPage->getShapeByIndex(0));
    CPPUNIT_ASSERT_MESSAGE("Could not get xShape", xShape.is());
    awt::Rectangle aFrameRect;
    xShape->getPropertyValue(UNO_NAME_MISC_OBJ_FRAMERECT) >>= aFrameRect;
    // original width is 9cm, add some tolerance
    CPPUNIT_ASSERT_LESS(static_cast<sal_Int32>(9020), aFrameRect.Width);
}

CPPUNIT_TEST_FIXTURE(SdImportTest2, testOOXTheme)
{
    createSdImpressDoc("pptx/ooxtheme.pptx");

    uno::Reference<beans::XPropertySet> xPropSet(mxComponent, uno::UNO_QUERY_THROW);
    cpo::uno::Sequence<beans::PropertyValue> aGrabBag;
    xPropSet->getPropertyValue(u"InteropGrabBag"_ustr) >>= aGrabBag;

    bool bTheme = false;
    for (beans::PropertyValue const& prop : aGrabBag)
    {
        if (prop.Name == "OOXTheme")
        {
            bTheme = true;
            uno::Reference<cpo::xml::dom::XDocument> aThemeDom;
            CPPUNIT_ASSERT(prop.Value >>= aThemeDom); // PropertyValue of proper type
            CPPUNIT_ASSERT(aThemeDom); // Reference not empty
        }
    }
    CPPUNIT_ASSERT(bTheme); // Grab Bag has all the expected elements
}

CPPUNIT_TEST_FIXTURE(SdImportTest2, testCropToShape)
{
    createSdImpressDoc("pptx/crop-to-shape.pptx");
    uno::Reference<drawing::XDrawPagesSupplier> xDrawPagesSupplier(mxComponent,
                                                                   uno::UNO_QUERY_THROW);
    CPPUNIT_ASSERT_MESSAGE("Could not get XDrawPagesSupplier", xDrawPagesSupplier.is());
    uno::Reference<drawing::XDrawPages> xDrawPages(xDrawPagesSupplier->getDrawPages());
    uno::Reference<drawing::XDrawPage> xDrawPage(xDrawPages->getDrawPageByIndex(0), uno::UNO_SET_THROW);
    CPPUNIT_ASSERT_MESSAGE("Could not get xDrawPage", xDrawPage.is());
    uno::Reference<drawing::XShape> xShape(xDrawPage->getShapeByIndex(0));
    CPPUNIT_ASSERT_EQUAL(u"com.sun.star.drawing.CustomShape"_ustr, xShape->getShapeType());
    CPPUNIT_ASSERT_MESSAGE("Could not get xShape", xShape.is());
    uno::Reference<beans::XPropertySet> xShapeProps(xShape);
    css::drawing::FillStyle fillStyle;
    xShapeProps->getPropertyValue(u"FillStyle"_ustr) >>= fillStyle;
    CPPUNIT_ASSERT_EQUAL(css::drawing::FillStyle_BITMAP, fillStyle);
    css::drawing::BitmapMode bitmapmode;
    xShapeProps->getPropertyValue(u"FillBitmapMode"_ustr) >>= bitmapmode;
    CPPUNIT_ASSERT_EQUAL(css::drawing::BitmapMode_STRETCH, bitmapmode);
}

CPPUNIT_TEST_FIXTURE(SdImportTest2, testTdf127964)
{
    createSdImpressDoc("pptx/tdf127964.pptx");
    {
        const SdrPage* pPage = GetPage(1);
        const SdrObject* pObj = pPage->GetObj(0);
        auto& rFillStyleItem = pObj->GetMergedItem(XATTR_FILLSTYLE);
        CPPUNIT_ASSERT_EQUAL(drawing::FillStyle_NONE, rFillStyleItem.GetValue());
        auto& rFillBackgroundItem = pObj->GetMergedItem(XATTR_FILLUSESLIDEBACKGROUND);
        CPPUNIT_ASSERT_EQUAL(true, rFillBackgroundItem.GetValue());
    }

    saveAndReload(TestFilter::ODP);

    {
        const SdrPage* pPage = GetPage(1);
        const SdrObject* pObj = pPage->GetObj(0);
        auto& rFillStyleItem = pObj->GetMergedItem(XATTR_FILLSTYLE);
        CPPUNIT_ASSERT_EQUAL(drawing::FillStyle_NONE, rFillStyleItem.GetValue());
        auto& rFillBackgroundItem = pObj->GetMergedItem(XATTR_FILLUSESLIDEBACKGROUND);
        CPPUNIT_ASSERT_EQUAL(true, rFillBackgroundItem.GetValue());
    }
}

CPPUNIT_TEST_FIXTURE(SdImportTest2, testTdf48083)
{
    createSdImpressDoc("ppt/tdf48083.ppt");
    const SdrPage* pPage = GetPage(1);
    CPPUNIT_ASSERT_EQUAL(size_t(2), pPage->GetObjCount());
    const SdrObject* pObj = pPage->GetObj(1);
    auto& rFillStyleItem = pObj->GetMergedItem(XATTR_FILLSTYLE);
    CPPUNIT_ASSERT_EQUAL(drawing::FillStyle_NONE, rFillStyleItem.GetValue());
    auto& rFillBackgroundItem = pObj->GetMergedItem(XATTR_FILLUSESLIDEBACKGROUND);
    CPPUNIT_ASSERT_EQUAL(true, rFillBackgroundItem.GetValue());
}

CPPUNIT_TEST_FIXTURE(SdImportTest2, testTdf106638)
{
    createSdImpressDoc("pptx/tdf106638.pptx");
    uno::Reference<beans::XPropertySet> xShape(getShapeFromPage(0, 0));
    uno::Reference<text::XTextRange> const xPara(getParagraphFromShape(1, xShape));
    uno::Reference<text::XText> xText = xPara->getText();
    uno::Reference<text::XTextCursor> xTextCursor
        = xText->createTextCursorByRange(xPara->getStart());
    uno::Reference<beans::XPropertySet> xPropSet(xTextCursor, uno::UNO_QUERY_THROW);
    OUString aCharFontName;
    CPPUNIT_ASSERT(xTextCursor->goRight(1, true));
    // First character U+f0fe that uses Wingding
    xPropSet->getPropertyValue(u"CharFontName"_ustr) >>= aCharFontName;
    CPPUNIT_ASSERT_EQUAL(u"Wingdings"_ustr, aCharFontName);

    // The rest characters that do not use Wingding.
    CPPUNIT_ASSERT(xTextCursor->goRight(45, true));
    xPropSet->getPropertyValue(u"CharFontName"_ustr) >>= aCharFontName;
    CPPUNIT_ASSERT(aCharFontName != "Wingdings");
}

CPPUNIT_TEST_FIXTURE(SdImportTest2, testTdf128684)
{
    createSdImpressDoc("pptx/tdf128684.pptx");
    uno::Reference<drawing::XDrawPagesSupplier> xDoc(mxComponent, uno::UNO_QUERY);
    CPPUNIT_ASSERT(xDoc.is());
    uno::Reference<drawing::XDrawPage> xPage(xDoc->getDrawPages()->getDrawPageByIndex(0));
    CPPUNIT_ASSERT(xPage.is());
    uno::Reference<beans::XPropertySet> xShapeProperties(getShape(0, xPage));
    CPPUNIT_ASSERT(xShapeProperties.is());
    // Check text direction.
    sal_Int16 eWritingMode(text::WritingMode2::LR_TB);
    if (xShapeProperties->getPropertySetInfo()->hasPropertyByName(u"WritingMode"_ustr))
        xShapeProperties->getPropertyValue(u"WritingMode"_ustr) >>= eWritingMode;
    CPPUNIT_ASSERT_EQUAL(sal_Int16(text::WritingMode2::TB_RL90), eWritingMode);
    // Check shape rotation
    sal_Int32 nRotateAngle = 0;
    if (xShapeProperties->getPropertySetInfo()->hasPropertyByName(u"RotateAngle"_ustr))
        xShapeProperties->getPropertyValue(u"RotateAngle"_ustr) >>= nRotateAngle;
    CPPUNIT_ASSERT_EQUAL(static_cast<sal_Int32>(9000), nRotateAngle);
}

CPPUNIT_TEST_FIXTURE(SdImportTest2, testTdf113198)
{
    createSdImpressDoc("pptx/tdf113198.pptx");

    uno::Reference<beans::XPropertySet> xShape(getShapeFromPage(0, 0));
    sal_Int16 nParaAdjust = -1;
    xShape->getPropertyValue(u"ParaAdjust"_ustr) >>= nParaAdjust;
    CPPUNIT_ASSERT_EQUAL(style::ParagraphAdjust_CENTER,
                         static_cast<style::ParagraphAdjust>(nParaAdjust));
}

CPPUNIT_TEST_FIXTURE(SdImportTest2, testTdf49856)
{
    createSdImpressDoc("ppt/tdf49856.ppt");
    const SdrPage* pPage = GetPage(1);
    SdrTextObj* pTxtObj = DynCastSdrTextObj(pPage->GetObj(1));
    CPPUNIT_ASSERT_MESSAGE("No text object", pTxtObj != nullptr);
    const EditTextObject& aEdit = pTxtObj->GetOutlinerParaObject()->GetTextObject();
    const SvxNumBulletItem* pNumFmt = aEdit.GetParaAttribs(2).GetItem(EE_PARA_NUMBULLET);
    CPPUNIT_ASSERT(pNumFmt);
    const sal_UCS4 aBullet = pNumFmt->GetNumRule().GetLevel(0).GetBulletChar();
    CPPUNIT_ASSERT_EQUAL(u"More level 2"_ustr, aEdit.GetText(2));
    CPPUNIT_ASSERT_EQUAL(sal_UCS4(0x2022), aBullet);
}

CPPUNIT_TEST_FIXTURE(SdImportTest2, testShapeGlowEffectPPTXImpoer)
{
    createSdImpressDoc("pptx/shape-glow-effect.pptx");

    uno::Reference<beans::XPropertySet> xShape(getShapeFromPage(0, 0));
    sal_Int32 nRadius = -1;
    xShape->getPropertyValue(u"GlowEffectRadius"_ustr) >>= nRadius;
    CPPUNIT_ASSERT_EQUAL(sal_Int32(388), nRadius); // 139700 EMU = 388.0556 mm/100
    Color nColor;
    xShape->getPropertyValue(u"GlowEffectColor"_ustr) >>= nColor;
    CPPUNIT_ASSERT_EQUAL(Color(0xFFC000), nColor);
    sal_Int16 nTransparency;
    xShape->getPropertyValue(u"GlowEffectTransparency"_ustr) >>= nTransparency;
    CPPUNIT_ASSERT_EQUAL(sal_Int16(60), nTransparency);
}

CPPUNIT_TEST_FIXTURE(SdImportTest2, testShapeTextGlowEffectPPTXImport)
{
    createSdImpressDoc("pptx/shape-text-glow-effect.pptx");

    uno::Reference<beans::XPropertySet> xShape(getShapeFromPage(0, 0));
    sal_Int32 nRadius = -1;
    xShape->getPropertyValue(u"GlowTextEffectRadius"_ustr) >>= nRadius;
    CPPUNIT_ASSERT_EQUAL(sal_Int32(706), nRadius); // 20 pt = 706 mm/100
    Color nColor;
    xShape->getPropertyValue(u"GlowTextEffectColor"_ustr) >>= nColor;
    CPPUNIT_ASSERT_EQUAL(Color(0x4EA72E), nColor);
    sal_Int16 nTransparency;
    xShape->getPropertyValue(u"GlowTextEffectTransparency"_ustr) >>= nTransparency;
    CPPUNIT_ASSERT_EQUAL(sal_Int16(5), nTransparency);
}

CPPUNIT_TEST_FIXTURE(SdImportTest2, testShapeBlurPPTXImport)
{
    createSdImpressDoc("pptx/shape-blur-effect.pptx");

    uno::Reference<beans::XPropertySet> xShape(getShapeFromPage(0, 0));
    bool bHasShadow = false;
    xShape->getPropertyValue(u"Shadow"_ustr) >>= bHasShadow;
    CPPUNIT_ASSERT(bHasShadow);

    sal_Int32 nRadius = -1;
    xShape->getPropertyValue(u"ShadowBlur"_ustr) >>= nRadius;
    CPPUNIT_ASSERT_EQUAL(sal_Int32(388), nRadius); // 584200EMU=46pt - 139700EMU = 388Hmm = 11pt
}

CPPUNIT_TEST_FIXTURE(SdImportTest2, testGroupShadowPPTXImport)
{
    // The shadow of a group shows on the shapes in the group, also in a group inside it.
    createSdImpressDoc("pptx/group-shadow.pptx");

    uno::Reference<drawing::XShapes> xGroup(getShapeFromPage(0, 0), uno::UNO_QUERY_THROW);
    uno::Reference<drawing::XShapes> xInnerGroup(xGroup->getShapeByIndex(1), uno::UNO_QUERY_THROW);
    const std::pair<const char*, uno::Reference<beans::XPropertySet>> aInGroup[] = {
        { "In group", uno::Reference<beans::XPropertySet>(xGroup->getShapeByIndex(0)) },
        { "In inner group",
          uno::Reference<beans::XPropertySet>(xInnerGroup->getShapeByIndex(0)) },
    };
    auto getShadowColor = [](const uno::Reference<beans::XPropertySet>& xShape) {
        Color aColor;
        xShape->getPropertyValue(u"ShadowColor"_ustr) >>= aColor;
        return aColor;
    };
    for (auto const& [pName, xShape] : aInGroup)
    {
        CPPUNIT_ASSERT_MESSAGE(pName, xShape->getPropertyValue(u"Shadow"_ustr).get<bool>());
        CPPUNIT_ASSERT_EQUAL_MESSAGE(pName, COL_BLACK, getShadowColor(xShape));
        CPPUNIT_ASSERT_EQUAL_MESSAGE(
            pName, sal_Int16(60),
            xShape->getPropertyValue(u"ShadowTransparence"_ustr).get<sal_Int16>());
        CPPUNIT_ASSERT_EQUAL_MESSAGE(pName, sal_Int32(141),
                                     xShape->getPropertyValue(u"ShadowBlur"_ustr).get<sal_Int32>());
    }

    // A shape in the group with a shadow of its own keeps that shadow.
    uno::Reference<beans::XPropertySet> xOwnShadow(xGroup->getShapeByIndex(2), uno::UNO_QUERY_THROW);
    CPPUNIT_ASSERT(xOwnShadow->getPropertyValue(u"Shadow"_ustr).get<bool>());
    CPPUNIT_ASSERT_EQUAL(Color(0xFF0000), getShadowColor(xOwnShadow));

    // The group shadow follows the outline of the group, so a shape on an opaque rectangle of the
    // group casts none, but a shape on a half transparent rectangle does.
    auto hasShadow = [](const uno::Reference<drawing::XShape>& rShape) {
        uno::Reference<beans::XPropertySet> xShape(rShape, uno::UNO_QUERY_THROW);
        return xShape->getPropertyValue(u"Shadow"_ustr).get<bool>();
    };
    CPPUNIT_ASSERT(!hasShadow(xGroup->getShapeByIndex(3)));
    CPPUNIT_ASSERT(hasShadow(xGroup->getShapeByIndex(5)));
    uno::Reference<drawing::XShapes> xGroupOnOpaque(xGroup->getShapeByIndex(6), uno::UNO_QUERY_THROW);
    CPPUNIT_ASSERT(!hasShadow(xGroupOnOpaque->getShapeByIndex(0)));
    // The rectangle takes its fill from the theme, and the fill reference makes it half
    // transparent.
    CPPUNIT_ASSERT(hasShadow(xGroup->getShapeByIndex(9)));

    // A scaled group shadow has the size of the whole group, so the shapes in it get no copy.
    uno::Reference<drawing::XShapes> xScaledGroup(getShapeFromPage(1, 0), uno::UNO_QUERY_THROW);
    CPPUNIT_ASSERT(!hasShadow(xScaledGroup->getShapeByIndex(0)));

    uno::Reference<beans::XPropertySet> xOutside(getShapeFromPage(2, 0));
    CPPUNIT_ASSERT(!xOutside->getPropertyValue(u"Shadow"_ustr).get<bool>());

    // A shape with a reflection of its own also gets the group shadow, and the export writes the
    // shadow before the reflection, in the order of CT_EffectList.
    CPPUNIT_ASSERT(hasShadow(xGroup->getShapeByIndex(7)));
    save(TestFilter::PPTX);
    xmlDocUniquePtr pXmlDoc = parseExport(u"ppt/slides/slide1.xml"_ustr);
    assertXPathNodeName(
        pXmlDoc, "//p:sp[p:nvSpPr/p:cNvPr/@name='Own reflection']/p:spPr/a:effectLst/*[1]",
        "outerShdw");
    assertXPathNodeName(
        pXmlDoc, "//p:sp[p:nvSpPr/p:cNvPr/@name='Own reflection']/p:spPr/a:effectLst/*[2]",
        "reflection");
}

CPPUNIT_TEST_FIXTURE(SdImportTest2, testMirroredGraphic)
{
    createSdImpressDoc("pptx/mirrored-graphic.pptx");
    uno::Reference<beans::XPropertySet> xShape(getShapeFromPage(0, 0), uno::UNO_SET_THROW);
    CPPUNIT_ASSERT(xShape.is());
    uno::Reference<graphic::XGraphic> xGraphic;
    xShape->getPropertyValue(u"FillBitmap"_ustr) >>= xGraphic;
    CPPUNIT_ASSERT(xGraphic.is());
    Graphic aGraphic(xGraphic);
    Bitmap aBitmap(aGraphic.GetBitmap());
    CPPUNIT_ASSERT_EQUAL(Color(0x4f4955), aBitmap.GetPixelColor(0, 0));
}

CPPUNIT_TEST_FIXTURE(SdImportTest2, testTdf134210CropPosition)
{
    // We are testing crop position of bitmap in custom shapes. We should see only green with proper fix.

    createSdImpressDoc("pptx/crop-position.pptx");
    uno::Reference<beans::XPropertySet> xShape(getShapeFromPage(0, 0), uno::UNO_SET_THROW);
    CPPUNIT_ASSERT(xShape.is());
    uno::Reference<graphic::XGraphic> xGraphic;
    xShape->getPropertyValue(u"FillBitmap"_ustr) >>= xGraphic;
    CPPUNIT_ASSERT(xGraphic.is());
    Graphic aGraphic(xGraphic);
    Bitmap aBitmap(aGraphic.GetBitmap());
    CPPUNIT_ASSERT_EQUAL(Color(0x81d41a), aBitmap.GetPixelColor(0, 0));
}

CPPUNIT_TEST_FIXTURE(SdImportTest2, testGreysScaleGraphic)
{
    createSdImpressDoc("pptx/greysscale-graphic.pptx");
    uno::Reference<beans::XPropertySet> xShape(getShapeFromPage(0, 0), uno::UNO_SET_THROW);
    CPPUNIT_ASSERT(xShape.is());
    uno::Reference<graphic::XGraphic> xGraphic;
    xShape->getPropertyValue(u"FillBitmap"_ustr) >>= xGraphic;
    CPPUNIT_ASSERT(xGraphic.is());
    Graphic aGraphic(xGraphic);
    Bitmap aBitmap(aGraphic.GetBitmap());
    CPPUNIT_ASSERT_EQUAL(Color(0x3c3c3c), aBitmap.GetPixelColor(0, 0));
}

CPPUNIT_TEST_FIXTURE(SdImportTest2, testTdf103347)
{
    createSdImpressDoc("pptx/tdf103347.pptx");
    uno::Reference<drawing::XDrawPagesSupplier> xDoc(mxComponent, uno::UNO_QUERY_THROW);

    uno::Reference<drawing::XDrawPage> xPage1(xDoc->getDrawPages()->getDrawPageByIndex(0));
    uno::Reference<container::XNamed> xNamed1(xPage1, uno::UNO_QUERY_THROW);
    CPPUNIT_ASSERT_EQUAL(u"Hello"_ustr, xNamed1->getName());

    uno::Reference<drawing::XDrawPage> xPage2(xDoc->getDrawPages()->getDrawPageByIndex(1));
    uno::Reference<container::XNamed> xNamed2(xPage2, uno::UNO_QUERY_THROW);
    CPPUNIT_ASSERT_EQUAL(u"Hello (2)"_ustr, xNamed2->getName());

    uno::Reference<drawing::XDrawPage> xPage3(xDoc->getDrawPages()->getDrawPageByIndex(2));
    uno::Reference<container::XNamed> xNamed3(xPage3, uno::UNO_QUERY_THROW);
    CPPUNIT_ASSERT_EQUAL(u"Hello (3)"_ustr, xNamed3->getName());
}

CPPUNIT_TEST_FIXTURE(SdImportTest2, testHyperlinksOnShapes)
{
    createSdImpressDoc("pptx/tdf144616.pptx");

    for (sal_Int32 i = 0; i < 7; i++)
    {
        uno::Reference<beans::XPropertySet> xShape(getShapeFromPage(i, 0));
        uno::Reference<document::XEventsSupplier> xEventsSupplier(xShape, uno::UNO_QUERY);
        uno::Reference<container::XNameAccess> xEvents(xEventsSupplier->getEvents());

        cpo::uno::Sequence<beans::PropertyValue> props;
        xEvents->getByName(u"OnClick"_ustr) >>= props;
        comphelper::SequenceAsHashMap map(props);
        auto iter(map.find(u"ClickAction"_ustr));
        switch (i)
        {
            case 0:
                CPPUNIT_ASSERT_EQUAL(css::presentation::ClickAction_FIRSTPAGE,
                                     iter->second.get<css::presentation::ClickAction>());
                break;
            case 1:
                CPPUNIT_ASSERT_EQUAL(css::presentation::ClickAction_LASTPAGE,
                                     iter->second.get<css::presentation::ClickAction>());
                break;
            case 2:
                CPPUNIT_ASSERT_EQUAL(css::presentation::ClickAction_NEXTPAGE,
                                     iter->second.get<css::presentation::ClickAction>());
                break;
            case 3:
                CPPUNIT_ASSERT_EQUAL(css::presentation::ClickAction_PREVPAGE,
                                     iter->second.get<css::presentation::ClickAction>());
                break;
            case 4:
            {
                auto iter2(map.find(u"Bookmark"_ustr));
                CPPUNIT_ASSERT_EQUAL(u"Second slide"_ustr, iter2->second.get<OUString>());
            }
            break;
            case 5:
                CPPUNIT_ASSERT_EQUAL(css::presentation::ClickAction_STOPPRESENTATION,
                                     iter->second.get<css::presentation::ClickAction>());
                break;
            case 6:
            {
                auto iter1(map.find(u"Bookmark"_ustr));
                CPPUNIT_ASSERT_EQUAL(u"http://www.example.com/"_ustr,
                                     iter1->second.get<OUString>());
            }
            break;
            default:
                break;
        }
    }
}

CPPUNIT_TEST_FIXTURE(SdImportTest2, testTdf112209)
{
    createSdImpressDoc("pptx/tdf112209.pptx");
    uno::Reference<beans::XPropertySet> xShape(getShapeFromPage(0, 0), uno::UNO_SET_THROW);
    CPPUNIT_ASSERT(xShape.is());

    uno::Reference<graphic::XGraphic> xGraphic;
    xShape->getPropertyValue(u"FillBitmap"_ustr) >>= xGraphic;
    CPPUNIT_ASSERT(xGraphic.is());

    Graphic aGraphic(xGraphic);
    Bitmap aBitmap(aGraphic.GetBitmap());

    // Without the accompanying fix in place, this test would have failed with:
    // - Expected: Color: R:132 G:132 B:132 A:0
    // - Actual  : Color: R:21 G:170 B:236 A:0
    // i.e. the image color was blue instead of grey.
    CPPUNIT_ASSERT_EQUAL(Color(0x848484), aBitmap.GetPixelColor(0, 0));
}

CPPUNIT_TEST_FIXTURE(SdImportTest2, testTdf128596)
{
    createSdImpressDoc("pptx/tdf128596.pptx");
    uno::Reference<beans::XPropertySet> xShape(getShapeFromPage(0, 0), uno::UNO_SET_THROW);
    CPPUNIT_ASSERT(xShape.is());

    css::drawing::BitmapMode bitmapmode;
    xShape->getPropertyValue(u"FillBitmapMode"_ustr) >>= bitmapmode;
    CPPUNIT_ASSERT_EQUAL(css::drawing::BitmapMode_REPEAT, bitmapmode);
}

CPPUNIT_TEST_FIXTURE(SdImportTest2, testTdf96389_deftabstopISO29500)
{
    createSdImpressDoc("potx/tdf96389_deftabstopISO29500.potx");

    SdXImpressDocument* pXImpressDocument = dynamic_cast<SdXImpressDocument*>(mxComponent.get());
    CPPUNIT_ASSERT(pXImpressDocument);
    SdDrawDocument* pDoc = pXImpressDocument->GetDoc();

    sal_Int32 nDefTab = pDoc->GetDefaultTabulator();

    CPPUNIT_ASSERT_EQUAL(sal_Int32(2540), nDefTab);
}

CPPUNIT_TEST_FIXTURE(SdImportTest2, testTdf96389_deftabstopECMA)
{
    createSdImpressDoc("potx/tdf96389_deftabstopECMA.potx");

    SdXImpressDocument* pXImpressDocument = dynamic_cast<SdXImpressDocument*>(mxComponent.get());
    SdDrawDocument* pDoc = pXImpressDocument->GetDoc();

    sal_Int32 nDefTab = pDoc->GetDefaultTabulator();

    CPPUNIT_ASSERT_EQUAL(sal_Int32(2540), nDefTab);
}

CPPUNIT_TEST_FIXTURE(SdImportTest2, testCropToZero)
{
    // Must not crash because of division by zero
    // Also must not fail assertions because of passing negative value to CropQuotientsFromSrcRect
    createSdImpressDoc("pptx/croppedTo0.pptx");
}

CPPUNIT_TEST_FIXTURE(SdImportTest2, testTdf144092TableHeight)
{
    createSdImpressDoc("pptx/tdf144092-tableHeight.pptx");

    uno::Reference<drawing::XShape> xTableShape(getShapeFromPage(0, 0), uno::UNO_QUERY);

    // Without the accompanying fix in place, this test would have failed with:
    // - Expected: 7885
    // - Actual  : 4595
    // i.e. the table height wasn't corrected by expanding less than minimum sized rows.
    CPPUNIT_ASSERT_EQUAL(sal_Int32(7885), xTableShape->getSize().Height);
}

CPPUNIT_TEST_FIXTURE(SdImportTest2, testTdf89928BlackWhiteThreshold)
{
    // A slide with two graphics, one with color HSV{0,0,74%} and one with HSV{0,0,76%}
    // where both have an applied 75% Black/White Color Effect.

    createSdImpressDoc("pptx/tdf89928-blackWhiteEffectThreshold.pptx");

    // First graphic should appear black
    {
        uno::Reference<beans::XPropertySet> xShape(getShapeFromPage(0, 0), uno::UNO_SET_THROW);
        uno::Reference<graphic::XGraphic> xGraphic;
        xShape->getPropertyValue(u"Graphic"_ustr) >>= xGraphic;
        CPPUNIT_ASSERT(xGraphic.is());

        Graphic aGraphic(xGraphic);
        Bitmap aBitmap(aGraphic.GetBitmap());

        // Without the accompanying fix in place, this test would have failed with:
        // - Expected: Color: R:0 G:0 B:0 A:0
        // - Actual  : Color: R:189 G:189 B:189 A:0
        CPPUNIT_ASSERT_EQUAL(Color(ColorTransparency, 0x000000), aBitmap.GetPixelColor(0, 0));
    }

    // Second graphic should appear white
    {
        uno::Reference<beans::XPropertySet> xShape(getShapeFromPage(1, 0), uno::UNO_SET_THROW);
        uno::Reference<graphic::XGraphic> xGraphic;
        xShape->getPropertyValue(u"Graphic"_ustr) >>= xGraphic;
        CPPUNIT_ASSERT(xGraphic.is());

        Graphic aGraphic(xGraphic);
        Bitmap aBitmap(aGraphic.GetBitmap());

        CPPUNIT_ASSERT_EQUAL(Color(ColorTransparency, 0xFFFFFF), aBitmap.GetPixelColor(0, 0));
    }
}

CPPUNIT_TEST_FIXTURE(SdImportTest2, testTdf151547TransparentWhiteText)
{
    createSdImpressDoc("pptx/tdf151547-transparent-white-text.pptx");

    uno::Reference<beans::XPropertySet> xShape(getShapeFromPage(0, 0));
    uno::Reference<text::XTextRange> xParagraph(getParagraphFromShape(0, xShape));
    uno::Reference<text::XTextRange> xRun(getRunFromParagraph(0, xParagraph));
    uno::Reference<beans::XPropertySet> xPropSet(xRun, uno::UNO_QUERY_THROW);

    Color nCharColor;
    xPropSet->getPropertyValue(u"CharColor"_ustr) >>= nCharColor;
    // Without the accompanying fix in place, this test would have failed with:
    // - Expected: Color: R:255 G:255 B:254 A:255
    // - Actual  : Color: R:255 G:255 B:255 A:255
    // i.e. fully transparent white text color was interpreted as COL_AUTO
    CPPUNIT_ASSERT_EQUAL(Color(ColorTransparency, 0xFFFFFFFE), nCharColor);
}

CPPUNIT_TEST_FIXTURE(SdImportTest2, testTdf149961AutofitIndentation)
{
    createSdImpressDoc("pptx/tdf149961-autofitIndentation.pptx");

    const SdrPage* pPage = GetPage(1);

    {
        SdrTextObj* pTxtObj = DynCastSdrTextObj(pPage->GetObj(0));
        CPPUNIT_ASSERT_MESSAGE("no text object", pTxtObj != nullptr);

        const EditTextObject& aEdit = pTxtObj->GetOutlinerParaObject()->GetTextObject();
        const SvxNumBulletItem* pNumFmt = aEdit.GetParaAttribs(0).GetItem(EE_PARA_NUMBULLET);
        CPPUNIT_ASSERT(pNumFmt);

        CPPUNIT_ASSERT_EQUAL(sal_Int32(3175), pNumFmt->GetNumRule().GetLevel(0).GetAbsLSpace());
        CPPUNIT_ASSERT_EQUAL(sal_Int32(-3175),
                             pNumFmt->GetNumRule().GetLevel(0).GetFirstLineOffset());
    }

    {
        SdrTextObj* pTxtObj = DynCastSdrTextObj(pPage->GetObj(1));
        CPPUNIT_ASSERT_MESSAGE("no text object", pTxtObj != nullptr);

        const EditTextObject& aEdit = pTxtObj->GetOutlinerParaObject()->GetTextObject();
        const SvxNumBulletItem* pNumFmt = aEdit.GetParaAttribs(0).GetItem(EE_PARA_NUMBULLET);
        CPPUNIT_ASSERT(pNumFmt);

        // Spacing doesn't change when it is scaled
        CPPUNIT_ASSERT_EQUAL(sal_Int32(3175), pNumFmt->GetNumRule().GetLevel(0).GetAbsLSpace());
        CPPUNIT_ASSERT_EQUAL(sal_Int32(-3175),
                             pNumFmt->GetNumRule().GetLevel(0).GetFirstLineOffset());
    }
}

CPPUNIT_TEST_FIXTURE(SdImportTest2, testBulletMarginIndentMapping)
{
    createSdImpressDoc("pptx/bullet-indent.pptx");

    SdrTextObj* pTxtObj = DynCastSdrTextObj(GetPage(1)->GetObj(1));
    CPPUNIT_ASSERT_MESSAGE("no text object", pTxtObj != nullptr);
    // Per-paragraph numbering (GetParaAttribs); the shape default would miss the per-para value.
    const EditTextObject& aEdit = pTxtObj->GetOutlinerParaObject()->GetTextObject();

    auto checkPara = [&aEdit](sal_Int32 nPara) {
        const SvxNumBulletItem* pNumFmt = aEdit.GetParaAttribs(nPara).GetItem(EE_PARA_NUMBULLET);
        CPPUNIT_ASSERT(pNumFmt);
        // Bullet at 0, text at |indent| = 0.9cm. Without the fix in place, this test would have
        // failed with
        // - Expected: 900
        // - Actual  : 0
        // i.e. the text stayed at AbsLSpace=0, collapsing the bullet->text gap.
        CPPUNIT_ASSERT_EQUAL(sal_Int32(900), pNumFmt->GetNumRule().GetLevel(0).GetAbsLSpace());
        CPPUNIT_ASSERT_EQUAL(sal_Int32(-900),
                             pNumFmt->GetNumRule().GetLevel(0).GetFirstLineOffset());
    };

    checkPara(0); // first-line indent (+0.9cm)
    checkPara(1); // hanging indent (-0.9cm)
}

CPPUNIT_TEST_FIXTURE(SdImportTest2, testTdf149588TransparentSolidFill)
{
    createSdImpressDoc("pptx/tdf149588_transparentSolidFill.pptx");
    saveAndReload(TestFilter::PPTX_2007);

    uno::Reference<beans::XPropertySet> xShape(getShapeFromPage(6, 0));
    uno::Reference<text::XTextRange> xParagraph(getParagraphFromShape(0, xShape));
    uno::Reference<text::XTextRange> xRun(getRunFromParagraph(0, xParagraph));
    uno::Reference<beans::XPropertySet> xPropSet(xRun, uno::UNO_QUERY_THROW);

    Color nCharColor;
    xPropSet->getPropertyValue(u"CharColor"_ustr) >>= nCharColor;
    // Without the accompanying fix in place, this test would have failed with:
    // - Expected: Color: R:99 G:99 B:99 A   51  (T:204)
    // - Actual  : Color: R:99 G:99 B:99 A: 255  (T:  0)
    CPPUNIT_ASSERT_EQUAL(Color(ColorTransparency, 0xCC636363), nCharColor);
}

CPPUNIT_TEST_FIXTURE(SdImportTest2, testOverflowBehaviorClip)
{
    createSdImpressDoc("odp/style-overflow-behavior-clip.fodp");
    {
        uno::Reference<beans::XPropertySet> xPropSet(getShapeFromPage(0, 0));
        // Without the accompanying fix in place, this test would have failed with:
        // - Expected: 1
        // - Actual  : 0
        CPPUNIT_ASSERT_EQUAL(
            true, xPropSet->getPropertyValue(u"TextClipVerticalOverflow"_ustr).get<bool>());
    }

    saveAndReload(TestFilter::ODP);
    {
        uno::Reference<beans::XPropertySet> xPropSet(getShapeFromPage(0, 0));
        CPPUNIT_ASSERT_EQUAL(
            true, xPropSet->getPropertyValue(u"TextClipVerticalOverflow"_ustr).get<bool>());
    }
}

CPPUNIT_TEST_FIXTURE(SdImportTest2, testIndentDuplication)
{
    createSdImpressDoc("pptx/formatting-bullet-indent.pptx");
    uno::Reference<beans::XPropertySet> xShape(getShapeFromPage(2, 0));

    uno::Reference<beans::XPropertySet> const xParagraph1(getParagraphFromShape(0, xShape),
                                                          uno::UNO_QUERY_THROW);
    sal_Int32 nIndent1;
    xParagraph1->getPropertyValue(u"ParaFirstLineIndent"_ustr) >>= nIndent1;
    CPPUNIT_ASSERT_EQUAL(sal_Int32(2500), nIndent1);

    uno::Reference<beans::XPropertySet> const xParagraph2(getParagraphFromShape(1, xShape),
                                                          uno::UNO_QUERY_THROW);
    sal_Int32 nIndent2;
    xParagraph2->getPropertyValue(u"ParaFirstLineIndent"_ustr) >>= nIndent2;
    CPPUNIT_ASSERT_EQUAL(sal_Int32(0), nIndent2);
}

CPPUNIT_TEST_FIXTURE(SdImportTest2, test_srcRect_smallNegBound)
{
    // Given a cropped custom shape, with a srcRect having a small negative value in one of bounds
    createSdImpressDoc("pptx/tdf153008-srcRect-smallNegBound.pptx");

    uno::Reference<graphic::XGraphic> xGraphic(
        getShapeFromPage(0, 0)->getPropertyValue(u"FillBitmap"_ustr), uno::UNO_QUERY_THROW);

    Bitmap aBitmap(Graphic(xGraphic).GetBitmap());

    // Properly cropped bitmap should have black pixels close to left edge, near vertical center.
    // Before the fix, the gear was distorted, and this area was white.
    auto yMiddle = aBitmap.GetSizePixel().Height() / 2;
    auto x5Percent = aBitmap.GetSizePixel().Width() / 20;
    CPPUNIT_ASSERT(aBitmap.GetPixelColor(x5Percent, yMiddle).IsDark());
    // Just in case, check that the corner is bright (it is in fact yellow)
    CPPUNIT_ASSERT(aBitmap.GetPixelColor(0, 0).IsBright());
}

CPPUNIT_TEST_FIXTURE(SdImportTest2, testTdf153012)
{
    // Given a chart with a data point with solid fill of "Background 1, Darker 15%" color,
    // where the 'bg1' is mapped in the slide to "dk1", but in the chart to "lt1":
    createSdImpressDoc("pptx/chart_pt_color_bg1.pptx");

    uno::Reference<chart2::XChartDocument> xChart2Doc(
        getShapeFromPage(0, 0)->getPropertyValue(u"Model"_ustr), uno::UNO_QUERY_THROW);

    uno::Reference<chart2::XCoordinateSystemContainer> xCooSysCnt(xChart2Doc->getFirstDiagram(),
                                                                  uno::UNO_QUERY_THROW);

    uno::Reference<chart2::XChartTypeContainer> xCTCnt(xCooSysCnt->getCoordinateSystems()[0],
                                                       uno::UNO_QUERY_THROW);

    uno::Reference<chart2::XDataSeriesContainer> xDSCnt(xCTCnt->getChartTypes()[0],
                                                        uno::UNO_QUERY_THROW);

    cpo::uno::Sequence<uno::Reference<chart2::XDataSeries>> aSeriesSeq(xDSCnt->getDataSeries());
    CPPUNIT_ASSERT_EQUAL(sal_Int32(1), aSeriesSeq.getLength());

    cpo::uno::Reference<css::beans::XPropertySet> xPropSet1(aSeriesSeq[0]->getDataPointByIndex(1),
                                                            uno::UNO_SET_THROW);
    Color aFillColor;
    xPropSet1->getPropertyValue(u"FillColor"_ustr) >>= aFillColor;
    // The color must arrive correctly. Without the fix, it would fail:
    // - Expected: rgba[d9d9d9ff]
    // - Actual  : rgba[000000ff]
    CPPUNIT_ASSERT_EQUAL(Color(0xd9d9d9), aFillColor);
}

CPPUNIT_TEST_FIXTURE(SdImportTest2, testMasterSlides)
{
    createSdImpressDoc("pptx/master-slides.pptx");
    uno::Reference<drawing::XMasterPagesSupplier> xMasterPagesSupplier(mxComponent,
                                                                       uno::UNO_QUERY_THROW);
    uno::Reference<drawing::XDrawPages> xMasterPages(xMasterPagesSupplier->getMasterPages());
    CPPUNIT_ASSERT(xMasterPages.is());
    CPPUNIT_ASSERT_EQUAL(sal_Int32(7), xMasterPages->getCount());
}

CPPUNIT_TEST_FIXTURE(SdImportTest2, testTdf161023)
{
    // Given a shape with three paragraphs (18pt), all directly assigned a smaller font (10pt)
    createSdImpressDoc("odp/tdf161023.fodp");
    auto shape = getShapeFromPage(0, 0);

    // 1st paragraph, not empty
    {
        auto paragraph(getParagraphFromShape(0, shape));
        CPPUNIT_ASSERT_EQUAL(u"a"_ustr, paragraph->getString());
        auto run(getRunFromParagraph(0, paragraph));
        CPPUNIT_ASSERT_EQUAL(u"a"_ustr, run->getString());
        uno::Reference<beans::XPropertySet> xPropSet(run, uno::UNO_QUERY_THROW);
        double fCharHeight = 0;
        xPropSet->getPropertyValue(u"CharHeight"_ustr) >>= fCharHeight;
        CPPUNIT_ASSERT_EQUAL(10.0, fCharHeight);
        // No more runs
        CPPUNIT_ASSERT_THROW(getRunFromParagraph(1, paragraph), container::NoSuchElementException);
    }

    // Empty 2nd paragraph, consisting of a single span: this span was treated as "paragraph mark"
    {
        auto paragraph(getParagraphFromShape(1, shape));
        CPPUNIT_ASSERT_EQUAL(u""_ustr, paragraph->getString());
        auto run(getRunFromParagraph(0, paragraph));
        CPPUNIT_ASSERT_EQUAL(u""_ustr, run->getString());
        uno::Reference<beans::XPropertySet> xPropSet(run, uno::UNO_QUERY_THROW);
        double fCharHeight = 0;
        xPropSet->getPropertyValue(u"CharHeight"_ustr) >>= fCharHeight;
        // Without the fix, this would fail with
        // - Expected: 10
        // - Actual  : 18
        CPPUNIT_ASSERT_EQUAL(10.0, fCharHeight);
        // No more runs
        CPPUNIT_ASSERT_THROW(getRunFromParagraph(1, paragraph), container::NoSuchElementException);
    }

    // 3rd paragraph, not empty
    {
        auto paragraph(getParagraphFromShape(2, shape));
        CPPUNIT_ASSERT_EQUAL(u"c"_ustr, paragraph->getString());
        auto run(getRunFromParagraph(0, paragraph));
        CPPUNIT_ASSERT_EQUAL(u"c"_ustr, run->getString());
        uno::Reference<beans::XPropertySet> xPropSet(run, uno::UNO_QUERY_THROW);
        double fCharHeight = 0;
        xPropSet->getPropertyValue(u"CharHeight"_ustr) >>= fCharHeight;
        CPPUNIT_ASSERT_EQUAL(10.0, fCharHeight);
        // No more runs
        CPPUNIT_ASSERT_THROW(getRunFromParagraph(1, paragraph), container::NoSuchElementException);
    }
}

CPPUNIT_TEST_FIXTURE(SdImportTest2, testTdf161430)
{
    // Without the bug fix this opens with the classic solid 'blue' background used in "Outline 1"
    // as seen in slide 3
    createSdImpressDoc("odp/tdf161430.odp");
    SdXImpressDocument* pXImpressDocument = dynamic_cast<SdXImpressDocument*>(mxComponent.get());
    CPPUNIT_ASSERT(pXImpressDocument);
    SdDrawDocument* pDoc = pXImpressDocument->GetDoc();

    SdStyleSheetPool* const pPool(pDoc->GetSdStyleSheetPool());

    OUString aStyleName(SdResId(STR_PSEUDOSHEET_OUTLINE) + " 1");
    SfxStyleSheetBase* pStyleSheet = pPool->Find(aStyleName, SfxStyleFamily::Pseudo);
    CPPUNIT_ASSERT(pStyleSheet);

    const XFillStyleItem& rFillStyle = pStyleSheet->GetItemSet().Get(XATTR_FILLSTYLE);
    drawing::FillStyle eXFS = rFillStyle.GetValue();
    CPPUNIT_ASSERT_EQUAL(drawing::FillStyle_NONE, eXFS);
}

CPPUNIT_TEST_FIXTURE(SdImportTest2, tdf158512)
{
    // First shape on first slide should have no fill to avoid hiding background
    createSdImpressDoc("pptx/tdf158512.pptx");

    const SdrPage* pPage = GetPage(1);
    CPPUNIT_ASSERT_EQUAL(size_t(2), pPage->GetObjCount());
    CPPUNIT_ASSERT_EQUAL(drawing::FillStyle_NONE,
                         pPage->GetObj(0)->GetMergedItem(XATTR_FILLSTYLE).GetValue());
    CPPUNIT_ASSERT_EQUAL(false,
                         pPage->GetObj(0)->GetMergedItem(XATTR_FILLUSESLIDEBACKGROUND).GetValue());
}

CPPUNIT_TEST_FIXTURE(SdImportTest2, testTdf169524)
{
    createSdImpressDoc("pptx/tdf169524.pptx");
    uno::Reference<beans::XPropertySet> xShape(getShapeFromPage(0, 0));
    uno::Reference<beans::XPropertySet> const xParagraph(getParagraphFromShape(8, xShape),
                                                         uno::UNO_QUERY_THROW);
    sal_Int32 nLeftMargin;
    xParagraph->getPropertyValue(u"ParaLeftMargin"_ustr) >>= nLeftMargin;
    CPPUNIT_ASSERT_EQUAL(sal_Int32(0), nLeftMargin);
}

CPPUNIT_TEST_FIXTURE(SdImportTest2, testTdf168109)
{
    createSdImpressDoc("odp/tdf168109.fodp");

    // Slide 1
    {
        auto xPage = getPage(0).queryThrow<presentation::XPresentationPage>();
        auto xNotesPage = xPage->getNotesPage();
        auto xThumbnail = getShape(0, xNotesPage);
        auto xDescriptor = xThumbnail.queryThrow<drawing::XShapeDescriptor>();

        CPPUNIT_ASSERT_EQUAL(u"com.sun.star.presentation.PageShape"_ustr,
                             xDescriptor->getShapeType());
        CPPUNIT_ASSERT_EQUAL(cpo::uno::Any(sal_Int32(1)),
                             xThumbnail->getPropertyValue(u"PageNumber"_ustr));
    }

    // Slide 2
    {
        auto xPage = getPage(1).queryThrow<presentation::XPresentationPage>();
        auto xNotesPage = xPage->getNotesPage();
        auto xThumbnail = getShape(0, xNotesPage);
        auto xDescriptor = xThumbnail.queryThrow<drawing::XShapeDescriptor>();

        CPPUNIT_ASSERT_EQUAL(u"com.sun.star.presentation.PageShape"_ustr,
                             xDescriptor->getShapeType());
        CPPUNIT_ASSERT_EQUAL(cpo::uno::Any(sal_Int32(2)),
                             xThumbnail->getPropertyValue(u"PageNumber"_ustr));
    }
}

CPPUNIT_TEST_FIXTURE(SdImportTest2, testTdf163741)
{
    createSdImpressDoc("pptx/tdf163741.pptx");

    // Shape "Shape 1" has <p:ph type="body" idx="4294967295"/>.
    // idx=4294967295 (UINT32_MAX) is a sentinel meaning "no placeholder link".
    // It must NOT match any layout placeholder; font size should come from
    // the slide master's bodyStyle (18pt), not from a layout placeholder (10pt).
    uno::Reference<beans::XPropertySet> xShape(getShapeFromPage(0, 0));
    uno::Reference<text::XTextRange> xParagraph(getParagraphFromShape(0, xShape));
    uno::Reference<text::XTextRange> xRun(getRunFromParagraph(0, xParagraph));
    uno::Reference<beans::XPropertySet> xPropSet(xRun, uno::UNO_QUERY_THROW);

    double fCharHeight = 0;
    xPropSet->getPropertyValue(u"CharHeight"_ustr) >>= fCharHeight;
    CPPUNIT_ASSERT_EQUAL(18.0, fCharHeight);
}

// A title that stands outside the placeholders of its layout still looks like the titles of its
// master.
CPPUNIT_TEST_FIXTURE(SdImportTest2, testTitleOutsideTheLayoutFollowsTheMasterTitleStyle)
{
    // Given a title on a layout that has no title of its own, under a master whose titles are
    // bold and centred, have a colour of their own and throw a shadow:
    createSdImpressDoc("pptx/title-outside-the-layout.pptx");

    uno::Reference<beans::XPropertySet> xShape(getShapeFromPage(0, 0));
    uno::Reference<text::XTextRange> xParagraph(getParagraphFromShape(0, xShape));
    uno::Reference<beans::XPropertySet> xParagraphProps(xParagraph, uno::UNO_QUERY_THROW);
    uno::Reference<beans::XPropertySet> xRun(getRunFromParagraph(0, xParagraph),
                                             uno::UNO_QUERY_THROW);

    // Then the title shows the way the master asks for, at the size the run gives it.
    CPPUNIT_ASSERT_EQUAL(44.0f, xRun->getPropertyValue(u"CharHeight"_ustr).get<float>());
    CPPUNIT_ASSERT_EQUAL(awt::FontWeight::BOLD,
                         xRun->getPropertyValue(u"CharWeight"_ustr).get<float>());
    CPPUNIT_ASSERT_EQUAL(sal_Int32(0x333399),
                         xRun->getPropertyValue(u"CharColor"_ustr).get<sal_Int32>());
    CPPUNIT_ASSERT(xRun->getPropertyValue(u"CharShadowed"_ustr).get<bool>());
    CPPUNIT_ASSERT_EQUAL(
        sal_Int16(style::ParagraphAdjust_CENTER),
        xParagraphProps->getPropertyValue(u"ParaAdjust"_ustr).get<sal_Int16>());
}

CPPUNIT_TEST_FIXTURE(SdImportTest2, testTdf163343_brokenAnimation)
{
    // File has <anim:animate smil:values="" smil:keyTimes="0;1"/>: empty values with non-empty
    // keyTimes must not prevent the file from opening.
    createSdImpressDoc("odp/tdf163343.odp");
    CPPUNIT_ASSERT_EQUAL(sal_uInt16(1),
                         getSdDocShell()->GetDoc()->GetSdPageCount(PageKind::Standard));
}

CPPUNIT_TEST_FIXTURE(SdImportTest2, testHTMLClipboardImport)
{
    class HTMLTransferable : public comphelper::WeakImplHelper<datatransfer::XTransferable>
    {
    public:
        HTMLTransferable(const OUString& url)
            : m_aFileURL(url)
        {
        }

        // XTransferable
        cpo::uno::Any getTransferData(const datatransfer::DataFlavor& aFlavor) override
        {
            if (!isDataFlavorSupported(aFlavor))
                return {};
            SvFileStream aStream(m_aFileURL, StreamMode::READ);
            cpo::uno::Sequence<sal_Int8> bytes(aStream.remainingSize());
            aStream.ReadBytes(bytes.getArray(), aStream.remainingSize());
            return cpo::uno::Any(bytes);
        }
        cpo::uno::Sequence<datatransfer::DataFlavor> getTransferDataFlavors() override
        {
            return { getHTMLFlavor() };
        }
        bool isDataFlavorSupported(const datatransfer::DataFlavor& aFlavor) override
        {
            return aFlavor.MimeType.equalsIgnoreAsciiCase(getHTMLFlavor().MimeType);
        }

    private:
        OUString m_aFileURL;

        static datatransfer::DataFlavor getHTMLFlavor()
        {
            datatransfer::DataFlavor ret;
            CPPUNIT_ASSERT(SotExchange::GetFormatDataFlavor(SotClipboardFormatId::HTML, ret));
            return ret;
        }
    };

    createSdImpressDoc("empty.fodp");
    auto xContext(comphelper::getProcessComponentContext());
    auto xClipboard = xContext->getServiceManager()
                          ->createInstanceWithContext(
                              u"com.sun.star.datatransfer.clipboard.SystemClipboard"_ustr, xContext)
                          .queryThrow<datatransfer::clipboard::XClipboard>();
    if (comphelper::COKit::isActive())
    {
        // The Kit keeps a clipboard per view, so name the one this window is to paste from
        getSdDocShell()->GetViewShell()->GetActiveWindow()->SetClipboard(xClipboard);
    }
    xClipboard->setContents(new HTMLTransferable(createFileURL(u"html.clipboard.html")), {});

    dispatchCommand(mxComponent, u".uno:Paste"_ustr, {});

    const SdrPage* pPage = GetPage(1);
    SdrGrafObj* const pObject = dynamic_cast<SdrGrafObj* const>(pPage->GetObj(0));
    CPPUNIT_ASSERT(pObject);
    CPPUNIT_ASSERT(!pObject->IsLinkedGraphic());

    const GraphicObject& rGraphicObj = pObject->GetGraphicObject(true);
    const Graphic& rGraphic = rGraphicObj.GetGraphic();
    CPPUNIT_ASSERT_EQUAL(int(GraphicType::Bitmap), int(rGraphic.GetType()));
    CPPUNIT_ASSERT_EQUAL(sal_uLong(16848), rGraphic.GetSizeBytes());

    const Bitmap& rBitmap = rGraphic.GetBitmapRef();
    const Color aBorderColor = rBitmap.GetPixelColor(4, 4);
    Color aExpectedBorderColor(0x00, 0x00, 0x00);
    CPPUNIT_ASSERT_EQUAL(aExpectedBorderColor, aBorderColor);

    const Color aFillColor = rBitmap.GetPixelColor(20, 20);
    Color aExpectedFillColor(0xff, 0x00, 0x00);
    CPPUNIT_ASSERT_EQUAL(aExpectedFillColor, aFillColor);
}

CPPUNIT_TEST_FIXTURE(SdImportTest2, testCool16078_clipPolygonBeforeTheImage)
{
    // Given an empty graphic placeholder whose only child is its clip polygon, which is what saving
    // an Impress deck writes - an empty presentation object has no image for the polygon to follow:
    createSdImpressDoc("odp/graphic-clip-poly-placeholder.fodp");

    // The polygon still reaches the shape. It used to be read only after a draw:image had made one,
    // so a placeholder saved to ODF came back unclipped, and the shape of that file is the shape
    // our own save writes.
    drawing::PolyPolygonBezierCoords aClip;
    CPPUNIT_ASSERT(getShapeFromPage(0, 0)->getPropertyValue(u"GraphicClipPolyPolygon"_ustr)
                   >>= aClip);
    CPPUNIT_ASSERT_EQUAL(sal_Int32(2), aClip.Coordinates.getLength());
    CPPUNIT_ASSERT_EQUAL(sal_Int32(4), aClip.Coordinates[0].getLength());
}

CPPUNIT_TEST_FIXTURE(SdImportTest2, testTdf166401_textTypedIntoPicturePlaceholder)
{
    // Given a slide whose picture placeholder holds text the author typed into it, which is what
    // PowerPoint shows in place of the image the placeholder never got:
    createSdImpressDoc("pptx/pic-placeholder-with-text.pptx");

    auto checkText = [this](const OString& rWhen)
    {
        auto xShape = getShapeFromPage(0, 0).queryThrow<drawing::XShape>();
        CPPUNIT_ASSERT_EQUAL_MESSAGE(rWhen.getStr(), u"Typed into a picture placeholder"_ustr,
                                     xShape.queryThrow<text::XTextRange>()->getString());

        // An outliner object represents the placeholder while it holds text, which is what makes
        // that text behave as text: it wraps in the frame, it is edited with an ordinary caret and
        // it takes the master's text styles. The text was dropped on import before, and a save
        // wrote no shape at all.
        CPPUNIT_ASSERT_EQUAL_MESSAGE(rWhen.getStr(),
                                     u"com.sun.star.presentation.OutlinerShape"_ustr,
                                     xShape->getShapeType());

        // The box is the one the layout gives the placeholder, not one grown to the text. The
        // tolerance is the rounding step between the file's 6096000 x 3429000 EMU and 1/100 mm.
        CPPUNIT_ASSERT_DOUBLES_EQUAL_MESSAGE(rWhen.getStr(), 16932.0,
                                             static_cast<double>(xShape->getSize().Width), 2.0);
        CPPUNIT_ASSERT_DOUBLES_EQUAL_MESSAGE(rWhen.getStr(), 9524.0,
                                             static_cast<double>(xShape->getSize().Height), 2.0);

        // What it is outlives what represents it: it is still the placeholder waiting for a
        // picture, so emptying its text shows the image prompt again and a save says so.
        CPPUNIT_ASSERT_EQUAL_MESSAGE(
            rWhen.getStr(), u"com.sun.star.presentation.GraphicObjectShape"_ustr,
            xShape.queryThrow<beans::XPropertySet>()
                ->getPropertyValue(u"PlaceholderShapeType"_ustr)
                .get<OUString>());
    };

    checkText("as imported"_ostr);

    // What the placeholder is outlives what represents it, so a round-trip keeps both the text and
    // the placeholder - the export states it as one, and reading it back represents it again.
    saveAndReload(TestFilter::PPTX);
    checkText("after a PPTX round-trip"_ostr);

    saveAndReload(TestFilter::ODP);
    checkText("after an ODP round-trip"_ostr);
}

CPPUNIT_TEST_FIXTURE(SdImportTest2, testTdf166401_typingSwitchesAnEmptyPlaceholder)
{
    // Given a slide with an empty picture placeholder. Impress offers an image rather than a caret
    // for one of those - FuText refuses text edit on an empty graphic placeholder - so this is the
    // edit session a caller drives itself:
    createSdImpressDoc("pptx/picture-placeholder-custom-prompt.pptx");
    sd::ViewShell* pViewShell = getSdDocShell()->GetViewShell();
    sd::View* pView = pViewShell->GetView();
    SdrPageView* pPageView = pView->GetSdrPageView();
    SdrObject* pObj = pViewShell->GetActualPage()->GetObj(0);
    pView->MarkObj(pObj, pPageView);

    // Text left in it makes an outliner object represent it, so it behaves as text at once.
    pView->SdrBeginTextEdit(pObj, pPageView, pViewShell->GetActiveWindow());
    // The prompt an empty placeholder shows is what typing replaces, which is what the edit view
    // hands the user selected.
    pView->GetTextEditOutlinerView()->GetEditView().SetSelection(ESelection::All());
    pView->GetTextEditOutlinerView()->GetEditView().InsertText(u"Typed by hand"_ustr);
    pView->SdrEndTextEdit();

    auto xText = getShapeFromPage(0, 0).queryThrow<drawing::XShape>();
    CPPUNIT_ASSERT_EQUAL(u"com.sun.star.presentation.OutlinerShape"_ustr, xText->getShapeType());
    CPPUNIT_ASSERT_EQUAL(u"Typed by hand"_ustr,
                         xText.queryThrow<text::XTextRange>()->getString());
    CPPUNIT_ASSERT_EQUAL(u"com.sun.star.presentation.GraphicObjectShape"_ustr,
                         xText.queryThrow<beans::XPropertySet>()
                             ->getPropertyValue(u"PlaceholderShapeType"_ustr)
                             .get<OUString>());

    // One undo step takes the typing back, and the placeholder waits for a picture again.
    dispatchCommand(mxComponent, u".uno:Undo"_ustr, {});
    auto xUndone = getShapeFromPage(0, 0).queryThrow<drawing::XShape>();
    CPPUNIT_ASSERT_EQUAL(u"com.sun.star.presentation.GraphicObjectShape"_ustr,
                         xUndone->getShapeType());
    bool bEmptyAgain = false;
    CPPUNIT_ASSERT(xUndone.queryThrow<beans::XPropertySet>()
                       ->getPropertyValue(u"IsEmptyPresentationObject"_ustr)
                   >>= bEmptyAgain);
    CPPUNIT_ASSERT_MESSAGE("the placeholder kept the typing", bEmptyAgain);

    // The identity has to be live after undo too, not the shape type the UNO shape cached when it
    // was created.
    CPPUNIT_ASSERT_EQUAL_MESSAGE("the placeholder identity did not survive undo",
                                 u"com.sun.star.presentation.GraphicObjectShape"_ustr,
                                 xUndone.queryThrow<beans::XPropertySet>()
                                     ->getPropertyValue(u"PlaceholderShapeType"_ustr)
                                     .get<OUString>());
}

CPPUNIT_TEST_FIXTURE(SdImportTest2, testTdf166401_emptyingHandsBackTheIdentity)
{
    createSdImpressDoc("pptx/pic-placeholder-with-text.pptx");

    auto styleNameOf = [](const uno::Reference<beans::XPropertySet>& xShape) -> OUString
    {
        SdrObject* pShapeObj
            = SdrObject::getSdrObjectFromXShape(xShape.queryThrow<drawing::XShape>());
        SfxStyleSheet* pStyle = pShapeObj ? pShapeObj->GetStyleSheet() : nullptr;
        return pStyle ? pStyle->GetName() : u"<none>"_ustr;
    };
    const drawing::FillStyle eFillBefore
        = getShapeFromPage(0, 0)->getPropertyValue(u"FillStyle"_ustr).get<drawing::FillStyle>();
    const sal_Int32 nFillColorBefore
        = getShapeFromPage(0, 0)->getPropertyValue(u"FillColor"_ustr).get<sal_Int32>();
    const OUString aStyleBefore = styleNameOf(getShapeFromPage(0, 0));

    // Deleting the whole text hands the placeholder its identity back: it shows what it waits for.
    sd::ViewShell* pViewShell = getSdDocShell()->GetViewShell();
    sd::View* pView = pViewShell->GetView();
    SdrPageView* pPageView = pView->GetSdrPageView();
    SdrObject* pObj = pViewShell->GetActualPage()->GetObj(0);
    pView->MarkObj(pObj, pPageView);
    pView->SdrBeginTextEdit(pObj, pPageView, pViewShell->GetActiveWindow());
    OutlinerView* pOutlinerView = pView->GetTextEditOutlinerView();
    CPPUNIT_ASSERT(pOutlinerView);
    pOutlinerView->GetEditView().SetSelection(ESelection::All());
    pOutlinerView->GetEditView().InsertText(OUString());
    pView->SdrEndTextEdit();

    auto xBack = getShapeFromPage(0, 0).queryThrow<drawing::XShape>();
    CPPUNIT_ASSERT_EQUAL(u"com.sun.star.presentation.GraphicObjectShape"_ustr,
                         xBack->getShapeType());
    bool bEmpty = false;
    CPPUNIT_ASSERT(xBack.queryThrow<beans::XPropertySet>()
                       ->getPropertyValue(u"IsEmptyPresentationObject"_ustr)
                   >>= bEmpty);
    CPPUNIT_ASSERT_MESSAGE("the placeholder did not take its identity back", bEmpty);

    // What it shows is the prompt the layout authors. An empty placeholder holds it as text the API
    // does not report, since a prompt is not content, so ask the object itself.
    SdrObject* pBack = SdrObject::getSdrObjectFromXShape(xBack);
    CPPUNIT_ASSERT(pBack);
    CPPUNIT_ASSERT(pBack->GetOutlinerParaObject());
    CPPUNIT_ASSERT_EQUAL(u"Custom prompt to insert an image"_ustr,
                         pBack->GetOutlinerParaObject()->GetTextObject().GetText(0));

    // One undo step takes back the whole deletion: the text is there again, held by the object that
    // represents a placeholder holding text.
    dispatchCommand(mxComponent, u".uno:Undo"_ustr, {});
    auto xUndone = getShapeFromPage(0, 0).queryThrow<drawing::XShape>();
    CPPUNIT_ASSERT_EQUAL(u"com.sun.star.presentation.OutlinerShape"_ustr, xUndone->getShapeType());
    // It is the object it was, styles and all: left with no style of its own it would fall back to
    // the pool defaults, which paint it in the default fill colour.
    CPPUNIT_ASSERT_EQUAL(eFillBefore, getShapeFromPage(0, 0)
                                          ->getPropertyValue(u"FillStyle"_ustr)
                                          .get<drawing::FillStyle>());
    CPPUNIT_ASSERT_EQUAL(
        nFillColorBefore,
        getShapeFromPage(0, 0)->getPropertyValue(u"FillColor"_ustr).get<sal_Int32>());
    CPPUNIT_ASSERT_EQUAL(aStyleBefore, styleNameOf(getShapeFromPage(0, 0)));
    CPPUNIT_ASSERT_EQUAL(u"Typed into a picture placeholder"_ustr,
                         xUndone.queryThrow<text::XTextRange>()->getString());

    // And it is what the page says it is, not the shape type cached at creation.
    CPPUNIT_ASSERT_EQUAL_MESSAGE("the placeholder identity did not survive undo",
                                 u"com.sun.star.presentation.GraphicObjectShape"_ustr,
                                 xUndone.queryThrow<beans::XPropertySet>()
                                     ->getPropertyValue(u"PlaceholderShapeType"_ustr)
                                     .get<OUString>());
}

CPPUNIT_TEST_FIXTURE(SdImportTest2, testTdf166401_aPictureWithTextKeepsThePicture)
{
    // Given a picture placeholder that holds a picture and text at once - a draw:image takes
    // draw-text after its data:
    createSdImpressDoc("odp/picture-placeholder-with-picture-and-text.fodp");

    // Then the picture decides what represents it. An outliner object has nowhere to keep a
    // picture, so handing the placeholder one for the sake of its text would lose the picture.
    auto xShape = getShapeFromPage(0, 0);
    CPPUNIT_ASSERT_EQUAL(u"com.sun.star.presentation.GraphicObjectShape"_ustr,
                         xShape.queryThrow<drawing::XShape>()->getShapeType());

    auto xGraphic = xShape->getPropertyValue(u"Graphic"_ustr).queryThrow<graphic::XGraphic>();
    CPPUNIT_ASSERT_EQUAL(u"image/png"_ustr,
                         comphelper::GraphicMimeTypeHelper::GetMimeTypeForXGraphic(xGraphic));

    // And the text it carries beside the picture is still there.
    CPPUNIT_ASSERT_EQUAL(u"A caption the author typed onto the picture"_ustr,
                         xShape.queryThrow<text::XTextRange>()->getString());
}

CPPUNIT_TEST_FIXTURE(SdImportTest2, testCool16078_aPathThatPaintsNothingClipsNothing)
{
    // Given a picture placeholder clipped to two paths that do not touch, the right one stating
    // fill="none":
    createSdImpressDoc("pptx/custgeom-nofill-path.pptx");

    // Only the left one bounds anything. PowerPoint leaves a path that paints nothing out of the
    // clip, which three renders of one picture agree on - the path plain, fill="none", and
    // stroke="0" - so the polygon holds that one contour.
    drawing::PolyPolygonBezierCoords aClip;
    CPPUNIT_ASSERT(getShapeFromPage(0, 0)->getPropertyValue(u"GraphicClipPolyPolygon"_ustr)
                   >>= aClip);
    CPPUNIT_ASSERT_EQUAL(sal_Int32(1), aClip.Coordinates.getLength());

    // And the area the nofill path covers is not picked, while the other one's is. The paths span
    // 0..3000000 and 6000000..9000000 of a 9000000 x 5000000 space, which is 0..8333 and
    // 16667..25000 in 1/100 mm.
    auto xPlaceholder = getShapeFromPage(0, 0).queryThrow<drawing::XShape>();
    SdrObject* pPlaceholder = SdrObject::getSdrObjectFromXShape(xPlaceholder);
    CPPUNIT_ASSERT(pPlaceholder);
    SdrPageView* pPageView = getSdDocShell()->GetViewShell()->GetView()->GetSdrPageView();
    CPPUNIT_ASSERT(pPageView);
    const Point aTopLeft(pPlaceholder->GetSnapRect().TopLeft());
    CPPUNIT_ASSERT_MESSAGE("the path that paints nothing clipped the picture in",
                           SdrObjectPrimitiveHit(*pPlaceholder, aTopLeft + Point(21000, 6000), {},
                                                 *pPageView, nullptr, false)
                               == nullptr);
    CPPUNIT_ASSERT_MESSAGE("the path that paints stopped being picked",
                           SdrObjectPrimitiveHit(*pPlaceholder, aTopLeft + Point(4000, 6000), {},
                                                 *pPageView, nullptr, false)
                               != nullptr);
}

CPPUNIT_TEST_FIXTURE(SdImportTest2, testCool16078_overlappingContoursLeaveAHole)
{
    // Given a placeholder clipped to two contours of one <a:path>, overlapping and wound the same
    // way, over a marker that sits in the overlap:
    createSdImpressDoc("pptx/custgeom-overlapping-contours.pptx");

    // The contours of one path are filled by the even-odd rule, so two turns cancel: their overlap
    // is a hole, and a click there passes through the placeholder as it does in PowerPoint. Asking
    // where a click lands walks the primitives the shape paints, so the mask clipping them answers
    // here just as it does on screen.
    auto checkHole = [this](const OString& rWhen)
    {
        auto xPlaceholder = getShapeFromPage(0, 0).queryThrow<drawing::XShape>();
        SdrObject* pPlaceholder = SdrObject::getSdrObjectFromXShape(xPlaceholder);
        CPPUNIT_ASSERT(pPlaceholder);
        SdrPageView* pPageView = getSdDocShell()->GetViewShell()->GetView()->GetSdrPageView();
        CPPUNIT_ASSERT(pPageView);
        const Point aTopLeft(pPlaceholder->GetSnapRect().TopLeft());
        auto picksAt = [pPlaceholder, pPageView, &aTopLeft](tools::Long nX, tools::Long nY)
        {
            // No tolerance, so the areas answer and the outline drawn around them does not.
            return SdrObjectPrimitiveHit(*pPlaceholder, aTopLeft + Point(nX, nY), {}, *pPageView,
                                         nullptr, false)
                   != nullptr;
        };
        const OString aFirst = rWhen + ", the first contour alone";
        const OString aSecond = rWhen + ", the second contour alone";
        const OString aOverlap = rWhen + ", the overlap of the two";
        CPPUNIT_ASSERT_MESSAGE(aFirst.getStr(), picksAt(5000, 4000));
        CPPUNIT_ASSERT_MESSAGE(aSecond.getStr(), picksAt(18000, 11000));
        CPPUNIT_ASSERT_MESSAGE(aOverlap.getStr(), !picksAt(11000, 8000));
    };

    checkHole("as imported"_ostr);

    // Saving states the area the two contours leave, which no longer needs a rule to be read: a
    // hole is a contour of its own by then, and both formats carry it as one.
    saveAndReload(TestFilter::PPTX);
    checkHole("after a PPTX round-trip"_ostr);

    saveAndReload(TestFilter::ODP);
    checkHole("after an ODP round-trip"_ostr);
}

CPPUNIT_TEST_FIXTURE(SdImportTest2, testCool16078_placeholderKeepsItsOutline)
{
    // Given a slide whose picture placeholder inherits, from its layout, an outline of two
    // <a:path> elements: a frame with two holes, one of them round, and a second path holding a
    // triangle that crosses the round one:
    createSdImpressDoc("pptx/custgeom-placeholder.pptx");

    // The outline arrives as the shape's clip polygon, in the shape's own coordinates and 1/100 mm,
    // and covers the same area whichever format it has just been through. Dropping it left a plain
    // rectangle, whose fill then covered the slide behind it.
    auto checkOutline = [this](const OString& rWhen)
    {
        drawing::PolyPolygonBezierCoords aClip;
        CPPUNIT_ASSERT(getShapeFromPage(0, 0)->getPropertyValue(u"GraphicClipPolyPolygon"_ustr)
                       >>= aClip);

        // The frame is 9000000 x 5000000 EMU and the path spans the same, so a point maps to
        // 1/100 mm by EMU alone: 9000000 becomes 25000, 5000000 becomes 13889. Each contour is
        // closed, so it states its first point again at the end.
        CPPUNIT_ASSERT_EQUAL_MESSAGE(rWhen.getStr(), sal_Int32(3), aClip.Coordinates.getLength());
        const awt::Point aExpected[2][5]
            = { { { 0, 0 }, { 25000, 0 }, { 25000, 13889 }, { 0, 13889 }, { 0, 0 } },
                { { 1111, 8889 }, { 1111, 13056 }, { 9722, 13056 }, { 9722, 8889 },
                  { 1111, 8889 } } };
        for (sal_Int32 nContour = 0; nContour < 2; ++nContour)
        {
            const OString aWhich = rWhen + ", contour " + OString::number(nContour);
            CPPUNIT_ASSERT_EQUAL_MESSAGE(aWhich.getStr(), sal_Int32(5),
                                         aClip.Coordinates[nContour].getLength());
            for (sal_Int32 nPoint = 0; nPoint < 5; ++nPoint)
            {
                const OString aWhere = aWhich + ", point " + OString::number(nPoint);
                CPPUNIT_ASSERT_EQUAL_MESSAGE(aWhere.getStr(), aExpected[nContour][nPoint].X,
                                             aClip.Coordinates[nContour][nPoint].X);
                CPPUNIT_ASSERT_EQUAL_MESSAGE(aWhere.getStr(), aExpected[nContour][nPoint].Y,
                                             aClip.Coordinates[nContour][nPoint].Y);
            }
        }

        // What the third contour is worth saying about is the area it leaves, so the shape is asked
        // where a click reaches it: the hit test walks the primitives it paints, so the mask
        // clipping them answers here just as it does on screen.
        auto xPlaceholder = getShapeFromPage(0, 0).queryThrow<drawing::XShape>();
        SdrObject* pPlaceholder = SdrObject::getSdrObjectFromXShape(xPlaceholder);
        CPPUNIT_ASSERT(pPlaceholder);
        SdrPageView* pPageView = getSdDocShell()->GetViewShell()->GetView()->GetSdrPageView();
        CPPUNIT_ASSERT(pPageView);
        const Point aTopLeft(pPlaceholder->GetSnapRect().TopLeft());
        struct Probe
        {
            std::string_view aWhat;
            Point aAt;
            bool bPicked;
        };
        const Probe aProbes[] = {
            { "the frame itself", { 2000, 2000 }, true },
            { "the rectangular hole", { 5400, 11000 }, false },
            // The round hole is a hole above the triangle and covered below it: a path of its own
            // is filled rather than cut out, so it takes a piece of that hole back. Reading the two
            // paths as one polygon subtracted the triangle instead, and the hole grew.
            { "the round hole, above the triangle", { 17500, 7500 }, false },
            { "the round hole, inside the triangle", { 17500, 11500 }, true },
        };
        for (const Probe& rProbe : aProbes)
        {
            const OString aWhere
                = rWhen + ", " + OString(rProbe.aWhat.data(), rProbe.aWhat.size());
            // No tolerance, so the areas answer and the outline drawn around them does not.
            CPPUNIT_ASSERT_EQUAL_MESSAGE(aWhere.getStr(), rProbe.bPicked,
                                         SdrObjectPrimitiveHit(*pPlaceholder, aTopLeft + rProbe.aAt,
                                                               {}, *pPageView, nullptr, false)
                                             != nullptr);
        }
    };

    checkOutline("as imported"_ostr);

    // Saving states the outline on the slide as well as on its layout, so reading the file back
    // gives the shape a geometry of its own where it used to have only the one it inherits. The
    // shape's own has to replace that, not join it: two geometries at once are not one this reads,
    // and the placeholder came back unclipped - PowerPoint meanwhile showed the very file
    // correctly.
    saveAndReload(TestFilter::PPTX);
    checkOutline("after a PPTX round-trip"_ostr);

    // ODF carries it as a coext:graphic-clip-poly child of the frame, and has the same to answer
    // for: the same outline, from the same document, through the other format.
    saveAndReload(TestFilter::ODP);
    checkOutline("after an ODP round-trip"_ostr);
}

CPPUNIT_TEST_FIXTURE(SdImportTest2, testCool16080_masterPageOrder)
{
    // Given a deck whose slide master lists eleven layouts, related as rId1 to rId11:
    createSdImpressDoc("pptx/master-and-eleven-layouts.pptx");

    // The master pages follow the order the slide master lists its layouts in. Without the fix
    // they followed the relations, which are keyed by the relationship id as a string, so the
    // tenth and eleventh layouts arrived right behind the first.
    static constexpr std::u16string_view aExpected[] = {
        u"Title Slide",
        u"Title and Content",
        u"Section Header",
        u"Two Content",
        u"Comparison",
        u"Title Only",
        u"Blank",
        u"Content with Caption",
        u"Picture with Caption",
        u"Title and Vertical Text",
        u"Vertical Title and Text",
    };

    auto xMasterPages = mxComponent.queryThrow<drawing::XMasterPagesSupplier>()->getMasterPages();
    CPPUNIT_ASSERT_EQUAL(sal_Int32(std::size(aExpected)), xMasterPages->getCount());
    for (sal_Int32 i = 0; i < xMasterPages->getCount(); ++i)
    {
        CPPUNIT_ASSERT_EQUAL(
            OUString(aExpected[i]),
            xMasterPages->getDrawPageByIndex(i).queryThrow<container::XNamed>()->getName());
    }
}

CPPUNIT_TEST_FIXTURE(SdImportTest2, testMasterOutlineLevelIndents)
{
    // The slide master's bodyStyle indents each level 0.5 inch further than the one above it,
    // starting at 0.25 inch, and includes a hanging indent of 0.25 inch
    createSdImpressDoc("pptx/master-and-eleven-layouts.pptx");

    uno::Reference<container::XNameAccess> xStyles(
        mxComponent.queryThrow<style::XStyleFamiliesSupplier>()->getStyleFamilies()->getStyleFamilyByName(
            u"Title and Content"_ustr),
        uno::UNO_QUERY_THROW);
    uno::Reference<beans::XPropertySet> xOutline1(xStyles->getByName(u"outline1"_ustr),
                                                  uno::UNO_QUERY_THROW);
    uno::Reference<container::XIndexAccess> xNumRules(
        xOutline1->getPropertyValue(u"NumberingRules"_ustr), uno::UNO_QUERY_THROW);

    for (sal_Int32 nLevel = 0; nLevel < 9; ++nLevel)
    {
        comphelper::SequenceAsHashMap aRule(xNumRules->getByIndex(nLevel));
        const OString aMessage = "level " + OString::number(nLevel + 1);
        // Without the fix in place, this test would have failed for level 2 with:
        // - Expected: 1905
        // - Actual  : 2400
        // i.e. the levels below the first kept the indents of the Impress default.
        CPPUNIT_ASSERT_EQUAL_MESSAGE(aMessage.getStr(), sal_Int32(635 + 1270 * nLevel),
                                     aRule[u"LeftMargin"_ustr].get<sal_Int32>());
        CPPUNIT_ASSERT_EQUAL_MESSAGE(aMessage.getStr(), sal_Int32(-635),
                                     aRule[u"FirstLineOffset"_ustr].get<sal_Int32>());
    }
}

CPPUNIT_TEST_FIXTURE(SdImportTest2, testCool16083_contentPlaceholderStaysEmpty)
{
    // Given four slides, each with one content placeholder, differing only in what the slide says
    // about its text - and a layout whose placeholder carries text of its own:
    createSdImpressDoc("pptx/content-placeholder-cases.pptx");

    // A placeholder the file gives no text to stays an empty presentation object, which is what
    // makes Impress offer the buttons that insert a table, a chart, a picture or a video. The
    // layout's text is a prompt, not content: taking it filled the placeholder and took those away.
    // A prompt the layout authors is a prompt too, and reaches the shape as CustomPromptText.
    struct Case
    {
        std::string_view aWhatTheSlideSays;
        bool bEmpty;
        OUString aText;
        OUString aPrompt;
    };
    static constexpr Case aCases[] = {
        { "no text body", true, u""_ustr, u""_ustr },
        { "an empty text body", true, u""_ustr, u""_ustr },
        { "a text body with content", false, u"Real content, typed by the author"_ustr, u""_ustr },
        { "no text body, prompt authored on the layout", true, u""_ustr,
          u"Custom prompt to insert content"_ustr },
    };

    for (size_t i = 0; i < std::size(aCases); ++i)
    {
        const Case& rCase = aCases[i];
        const OString aMessage = "slide " + OString::number(i + 1) + ", " + rCase.aWhatTheSlideSays;
        auto xShape = getShapeFromPage(0, i);
        bool bEmpty = false;
        CPPUNIT_ASSERT(xShape->getPropertyValue(u"IsEmptyPresentationObject"_ustr) >>= bEmpty);
        CPPUNIT_ASSERT_EQUAL_MESSAGE(aMessage.getStr(), rCase.bEmpty, bEmpty);

        OUString aText;
        CPPUNIT_ASSERT(xShape->getPropertyValue(u"CustomPromptText"_ustr) >>= aText);
        CPPUNIT_ASSERT_EQUAL_MESSAGE(aMessage.getStr(), rCase.aPrompt, aText);

        CPPUNIT_ASSERT_EQUAL_MESSAGE(aMessage.getStr(), rCase.aText,
                                     xShape.queryThrow<text::XTextRange>()->getString());

        // An empty one still holds the text to paint - the prompt - even though the UNO text of an
        // empty presentation object is empty by design. Losing it leaves a blank frame on screen,
        // which is only visible on the model. The stock prompt is localized, so only the authored
        // one is compared.
        SdrObject* pObject = SdrObject::getSdrObjectFromXShape(xShape);
        CPPUNIT_ASSERT(pObject);
        OutlinerParaObject* pParagraphs = pObject->GetOutlinerParaObject();
        CPPUNIT_ASSERT_MESSAGE(aMessage.getStr(), pParagraphs);
        if (!rCase.aPrompt.isEmpty())
            CPPUNIT_ASSERT_EQUAL_MESSAGE(aMessage.getStr(), rCase.aPrompt,
                                         pParagraphs->GetTextObject().GetText(0));
    }
}

CPPUNIT_TEST_FIXTURE(SdImportTest2, testEmptyPptHasOneSlide)
{
    // Given a PPT file that holds no slides at all:
    createSdImpressDoc("ppt/empty-deck.ppt");

    // The import gives it one empty slide with its notes page, and the notes page is not listed
    // as a second slide.
    SdDrawDocument* pDoc = getSdDocShell()->GetDoc();
    CPPUNIT_ASSERT_EQUAL(sal_uInt16(1), pDoc->GetSdPageCount(PageKind::Standard));
    CPPUNIT_ASSERT_EQUAL(sal_uInt16(1), pDoc->GetSdPageCount(PageKind::Notes));

    // The slide survives a round trip through PPTX.
    saveAndReload(TestFilter::PPTX);
    CPPUNIT_ASSERT_EQUAL(sal_uInt16(1),
                         getSdDocShell()->GetDoc()->GetSdPageCount(PageKind::Standard));
}

CPPUNIT_TEST_FIXTURE(SdImportTest2, testPlaceholderInheritsNoWrapFromLayout)
{
    // The layout's narrow body placeholder has wrap="none", and the slide's placeholder that
    // refers to it has an empty bodyPr.
    createSdImpressDoc("pptx/narrow-placeholder-no-wrap.pptx");

    // The slide's text stays on one line, wider than the box.
    uno::Reference<beans::XPropertySet> xShape(getShapeFromPage(0, 0));
    CPPUNIT_ASSERT_EQUAL(u"First contact"_ustr,
                         xShape.queryThrow<text::XTextRange>()->getString());
    CPPUNIT_ASSERT(!xShape->getPropertyValue(u"TextWordWrap"_ustr).get<bool>());
}

CPPUNIT_TEST_FIXTURE(SdImportTest2, testCool16279_LayoutPlaceholderKeepsMasterAutofit)
{
    // The slide master autofits the text of its title and body, and the Title and Content
    // layout's placeholders have an empty bodyPr, so they inherit that
    createSdImpressDoc("pptx/master-and-eleven-layouts.pptx");

    uno::Reference<drawing::XMasterPagesSupplier> xDoc(mxComponent, uno::UNO_QUERY);
    CPPUNIT_ASSERT(xDoc.is());
    uno::Reference<drawing::XShapes> xLayout(xDoc->getMasterPages()->getDrawPageByIndex(1),
                                             uno::UNO_QUERY_THROW);
    CPPUNIT_ASSERT_EQUAL(u"Title and Content"_ustr,
                         xLayout.queryThrow<container::XNamed>()->getName());

    static constexpr std::u16string_view aPlaceholders[] = { u"Title 1", u"Content Placeholder 2" };
    for (const std::u16string_view& aName : aPlaceholders)
    {
        uno::Reference<beans::XPropertySet> xShape;
        for (sal_Int32 i = 0; i < xLayout->getCount() && !xShape; i++)
        {
            if (xLayout->getShapeByIndex(i).queryThrow<container::XNamed>()->getName() == aName)
                xShape.set(xLayout->getShapeByIndex(i), uno::UNO_QUERY_THROW);
        }
        CPPUNIT_ASSERT(xShape);

        // Without the fix in place, this test would have failed with:
        // - Expected: 3 (TextFitToSizeType_AUTOFIT)
        // - Actual  : 0 (TextFitToSizeType_NONE)
        CPPUNIT_ASSERT_EQUAL_MESSAGE(
            OUString(aName).toUtf8().getStr(), drawing::TextFitToSizeType_AUTOFIT,
            xShape->getPropertyValue(u"TextFitToSize"_ustr).get<drawing::TextFitToSizeType>());
    }
}

CPPUNIT_TEST_FIXTURE(SdImportTest2, testCustomShapedLayoutPlaceholderNotOnSlide)
{
    // The layout holds two ellipse-shaped body placeholders, with the prompts "Prompt one" and
    // "Prompt two", and the slide fills only the first of them.
    createSdImpressDoc("pptx/narrow-placeholder-no-wrap.pptx");

    const auto checkLayoutPlaceholders = [this](const char* pWhen) {
        // Both prompts stay on the master page as placeholders, which the slide does not paint.
        SdDrawDocument* pDoc = getSdDocShell()->GetDoc();
        int nPromptsFound = 0;
        for (sal_uInt16 nMaster = 0; nMaster < pDoc->GetMasterSdPageCount(PageKind::Standard);
             ++nMaster)
        {
            SdPage* pMasterPage = pDoc->GetMasterSdPage(nMaster, PageKind::Standard);
            for (size_t nObject = 0; nObject < pMasterPage->GetObjCount(); ++nObject)
            {
                SdrObject* pObject = pMasterPage->GetObj(nObject);
                OutlinerParaObject* pParagraphs = pObject->GetOutlinerParaObject();
                if (!pParagraphs)
                    continue;
                const OUString aText = pParagraphs->GetTextObject().GetText(0);
                const OString aMessage = OString::Concat(pWhen) + ": " + aText.toUtf8();
                CPPUNIT_ASSERT_MESSAGE(aMessage.getStr(), pObject->IsNotVisibleAsMaster());
                if (aText == "Prompt one" || aText == "Prompt two")
                {
                    ++nPromptsFound;
                    CPPUNIT_ASSERT_EQUAL_MESSAGE(aMessage.getStr(), PresObjKind::Outline,
                                                 pMasterPage->GetPresObjKind(pObject));
                }
            }
        }
        CPPUNIT_ASSERT_EQUAL_MESSAGE(pWhen, 2, nPromptsFound);

        // The slide's own placeholder keeps the ellipse of the layout placeholder it refers to.
        uno::Reference<beans::XPropertySet> xShape(getShapeFromPage(0, 0));
        comphelper::SequenceAsHashMap aGeometry(
            xShape->getPropertyValue(u"CustomShapeGeometry"_ustr));
        CPPUNIT_ASSERT_EQUAL_MESSAGE(pWhen, u"ooxml-ellipse"_ustr,
                                     aGeometry[u"Type"_ustr].get<OUString>());
    };

    checkLayoutPlaceholders("after load");
    saveAndReload(TestFilter::PPTX);
    checkLayoutPlaceholders("after a PPTX round trip");
    saveAndReload(TestFilter::ODP);
    checkLayoutPlaceholders("after an ODP round trip");
}

namespace
{
SdrGrafObj* getSvgShape(SdDrawDocument& rDoc)
{
    SdrGrafObj* pGraphic
        = dynamic_cast<SdrGrafObj*>(rDoc.GetSdPage(0, PageKind::Standard)->GetObj(0));
    CPPUNIT_ASSERT(pGraphic);
    return pGraphic;
}

xmlDocUniquePtr dumpSvgShape(const SdrGrafObj& rGraphic)
{
    const std::shared_ptr<VectorGraphicData>& rData = rGraphic.GetGraphic().getVectorGraphicData();
    CPPUNIT_ASSERT(rData);
    drawinglayer::Primitive2dXmlDump aDumper;
    xmlDocUniquePtr pXml = aDumper.dumpAndParse(
        drawinglayer::primitive2d::Primitive2DContainer(rData->getPrimitive2DSequence()));
    CPPUNIT_ASSERT(pXml);
    return pXml;
}
}

CPPUNIT_TEST_FIXTURE(SdImportTest2, testSvgLinkedPictureWaitsForLinkUpdates)
{
    createSdDrawDoc("svg/linked-picture.svg");
    SdDrawDocument* pDoc = getSdDocShell()->GetDoc();

    // The picture beside the SVG is not shown yet, and is offered as one link.
    SdrGrafObj* pGraphic = getSvgShape(*pDoc);
    assertXPath(dumpSvgShape(*pGraphic), "//bitmap", 0);
    sfx2::LinkManager* pLinkManager = pDoc->GetLinkManager();
    CPPUNIT_ASSERT_EQUAL(size_t(1), pLinkManager->GetLinks().size());

    // A copy of the shape is an SVG inside the document, so it adds no link.
    rtl::Reference<SdrObject> xCopy = pGraphic->CloneSdrObject(*pDoc);
    pDoc->GetSdPage(0, PageKind::Standard)->InsertObject(xCopy.get());
    CPPUNIT_ASSERT_EQUAL(size_t(1), pLinkManager->GetLinks().size());

    // Once link updates are allowed, the picture is shown.
    getSdDocShell()->getEmbeddedObjectContainer().setUserAllowsLinkUpdate(true);
    pLinkManager->UpdateAllLinks(false, OUString());
    assertXPath(dumpSvgShape(*getSvgShape(*pDoc)), "//bitmap", 1);
}

CPPUNIT_TEST_FIXTURE(SdImportTest2, testSvgLinkedPictureInJailHasNoLink)
{
    // Given a server that keeps the documents in a jail:
    comphelper::ScopeGuard aReset([] { HostFilter::resetAllowedExtRefPaths(); });
    HostFilter::setAllowedExtRefPaths("");

    // When opening an SVG that refers to a picture beside it:
    createSdDrawDoc("svg/linked-picture.svg");
    SdDrawDocument* pDoc = getSdDocShell()->GetDoc();

    // Then the picture is not offered as a link, and is not shown when link updates are allowed:
    CPPUNIT_ASSERT(pDoc->GetLinkManager()->GetLinks().empty());
    getSdDocShell()->AllowLinkUpdate();
    assertXPath(dumpSvgShape(*getSvgShape(*pDoc)), "//bitmap", 0);
}

CPPUNIT_TEST_FIXTURE(SdImportTest2, testSvgLinkedPictureOfWorkingCopy)
{
    // Given an SVG loaded from a working copy somewhere else, as an app with an active Kit does:
    comphelper::COKit::setActive(true);
    const OUString aOriginalURL = createFileURL(u"svg/linked-picture.svg");
    utl::TempFileNamed aCopy(u"", true, u".svg"); // the extension makes it open in Draw
    aCopy.EnableKillingFile();
    CPPUNIT_ASSERT_EQUAL(osl::FileBase::E_None, osl::File::copy(aOriginalURL, aCopy.GetURL()));
    const OUString aWorkingURL
        = INetURLObject(aCopy.GetURL()).GetMainURL(INetURLObject::DecodeMechanism::NONE);
    comphelper::ScopeGuard aClear(
        [&aWorkingURL] { comphelper::COKit::clearOriginalDocumentUrl(aWorkingURL); });
    comphelper::COKit::setOriginalDocumentUrl(aWorkingURL, aOriginalURL);

    // When opening the copy:
    loadFromURL(aCopy.GetURL());
    SdDrawDocument* pDoc = getSdDocShell()->GetDoc();

    // Then the picture beside the original is offered, and is shown when link updates are allowed:
    CPPUNIT_ASSERT_EQUAL(size_t(1), pDoc->GetLinkManager()->GetLinks().size());
    getSdDocShell()->AllowLinkUpdate();
    assertXPath(dumpSvgShape(*getSvgShape(*pDoc)), "//bitmap", 1);
}

CPPUNIT_TEST_FIXTURE(SdImportTest2, testSvgPicturesOnWebServer)
{
    // Given a web server with a picture, and an SVG that shows it directly and in a filter:
    std::string aPicture;
    {
        SvFileStream aStream(createFileURL(u"svg/linked-picture.png"), StreamMode::READ);
        aPicture.resize(aStream.remainingSize());
        aStream.ReadBytes(aPicture.data(), aPicture.size());
    }
    CPPUNIT_ASSERT(!aPicture.empty());
    test::MockHttpServer aServer(2153, [&aPicture](const test::MockHttpServer::Request&) {
        return test::MockHttpServer::Response{ .aContentType = "image/png", .aBody = aPicture };
    });
    CPPUNIT_ASSERT(aServer.start());

    // The UCB of the test does not have the HTTP content provider on its own:
    uno::Reference<ucb::XContentProvider> xProvider
        = m_xContext->getServiceManager()
              ->createInstanceWithContext(u"com.sun.star.ucb.WebDAVContentProvider"_ustr,
                                          m_xContext)
              .queryThrow<ucb::XContentProvider>();
    ucb::UniversalContentBroker::create(m_xContext)
        ->registerContentProvider(xProvider, u"http"_ustr, true);
    comphelper::ScopeGuard aRestore([this, &xProvider] {
        ucb::UniversalContentBroker::create(m_xContext)
            ->deregisterContentProvider(xProvider, u"http"_ustr);
    });

    const OString aSource
        = "<svg xmlns=\"http://www.w3.org/2000/svg\""
          " xmlns:xlink=\"http://www.w3.org/1999/xlink\" width=\"200\" height=\"200\">"
          "<filter id=\"f\"><feImage xlink:href=\""
          + aServer.getUrl(u"/filter.png").toUtf8()
          + "\"/></filter><rect width=\"200\" height=\"200\" filter=\"url(#f)\"/>"
            "<image width=\"100\" height=\"100\" xlink:href=\""
          + aServer.getUrl(u"/image.png").toUtf8() + "\"/></svg>";
    utl::TempFileNamed aSvg(u"", true, u".svg"); // the extension makes it open in Draw
    aSvg.EnableKillingFile();
    aSvg.GetStream(StreamMode::WRITE)->WriteOString(aSource);
    aSvg.CloseStream();

    // When opening the SVG, then nothing is requested from the server:
    loadFromURL(aSvg.GetURL());
    SdDrawDocument* pDoc = getSdDocShell()->GetDoc();
    assertXPath(dumpSvgShape(*getSvgShape(*pDoc)), "//bitmap", 0);
    CPPUNIT_ASSERT(aServer.getRequests().empty());

    // When link updates are allowed, then both pictures are shown:
    getSdDocShell()->AllowLinkUpdate();
    assertXPath(dumpSvgShape(*getSvgShape(*pDoc)), "//bitmap", 2);
}

CPPUNIT_TEST_FIXTURE(SdImportTest2, testSvgWithDataPictureHasNoLink)
{
    createSdDrawDoc("svg/data-picture.svg");
    SdDrawDocument* pDoc = getSdDocShell()->GetDoc();

    // A picture held in the SVG is shown straight away, and nothing is offered as a link.
    assertXPath(dumpSvgShape(*getSvgShape(*pDoc)), "//bitmap", 1);
    CPPUNIT_ASSERT(pDoc->GetLinkManager()->GetLinks().empty());
}

// A PPTX video that repeats without end and is muted in the slideshow timing loops and is muted
// as a shape too.
CPPUNIT_TEST_FIXTURE(SdImportTest2, testPptxVideoLoopMute)
{
    createSdImpressDoc("pptx/video-loop-mute.pptx");
    uno::Reference<beans::XPropertySet> xVideo(getShapeFromPage(0, 0));
    CPPUNIT_ASSERT(xVideo->getPropertyValue(u"Loop"_ustr).get<bool>());
    CPPUNIT_ASSERT(xVideo->getPropertyValue(u"Mute"_ustr).get<bool>());
}

CPPUNIT_TEST_FIXTURE(SdImportTest2, testFlushFirstLineKeepsAutomaticTabStops)
{
    createSdImpressDoc("pptx/first-line-indent-tab-stops.pptx");
    uno::Reference<beans::XPropertySet> xShape(getShapeFromPage(0, 0));

    // The first line of the first paragraph starts where the rest of it does, so the paragraph
    // holds no tab stop of its own and the application works its stops out.
    uno::Reference<beans::XPropertySet> xFlush(getParagraphFromShape(0, xShape), uno::UNO_QUERY);
    uno::Sequence<style::TabStop> aFlushStops;
    CPPUNIT_ASSERT(xFlush->getPropertyValue(u"ParaTabStops"_ustr) >>= aFlushStops);
    CPPUNIT_ASSERT_EQUAL(sal_Int32(0), aFlushStops.getLength());

    // The first line of the second paragraph hangs out to the left, so the paragraph holds a stop
    // at the start of the text that the rest of the lines begin at.
    uno::Reference<beans::XPropertySet> xHanging(getParagraphFromShape(1, xShape), uno::UNO_QUERY);
    uno::Sequence<style::TabStop> aHangingStops;
    CPPUNIT_ASSERT(xHanging->getPropertyValue(u"ParaTabStops"_ustr) >>= aHangingStops);
    CPPUNIT_ASSERT_EQUAL(sal_Int32(1), aHangingStops.getLength());
    CPPUNIT_ASSERT_EQUAL(sal_Int32(0), aHangingStops[0].Position);
}

CPPUNIT_TEST_FIXTURE(SdImportTest2, testEasternFontKeepsItsPitchAndFamily)
{
    createSdImpressDoc("pptx/font-pitch-family.pptx");
    uno::Reference<beans::XPropertySet> xShape(getShapeFromPage(0, 0));

    // The eastern font of the third paragraph is of a fixed pitch and of the roman family, and
    // each of the two reads back as what it is.
    uno::Reference<beans::XPropertySet> xRun(
        getRunFromParagraph(0, getParagraphFromShape(2, xShape)), uno::UNO_QUERY_THROW);
    CPPUNIT_ASSERT_EQUAL(awt::FontPitch::FIXED,
                         xRun->getPropertyValue(u"CharFontPitchAsian"_ustr).get<sal_Int16>());
    CPPUNIT_ASSERT_EQUAL(sal_Int16(awt::FontFamily::ROMAN),
                         xRun->getPropertyValue(u"CharFontFamilyAsian"_ustr).get<sal_Int16>());
}

CPPUNIT_TEST_FIXTURE(SdImportTest2, testOwnLuminanceReplacesTheInheritedOne)
{
    createSdImpressDoc("pptx/theme-color-luminance.pptx");

    // The shape takes a placeholder whose text is black at a quarter of the full luminance, and
    // states black at half of it for itself, so its text is the half the shape asks for rather
    // than half of the quarter it would stand at otherwise.
    uno::Reference<beans::XPropertySet> xShape(getShapeFromPage(0, 0));
    uno::Reference<beans::XPropertySet> xRun(
        getRunFromParagraph(0, getParagraphFromShape(0, xShape)), uno::UNO_QUERY_THROW);
    // Without the fix in place, this test would have failed with:
    // - Expected: rgba[808080ff]
    // - Actual  : rgba[9f9f9fff]
    // i.e. the half was taken of the quarter the placeholder stands at.
    Color nCharColor;
    xRun->getPropertyValue(u"CharColor"_ustr) >>= nCharColor;
    CPPUNIT_ASSERT_EQUAL(Color(0x808080), nCharColor);
}

CPPUNIT_TEST_FIXTURE(SdImportTest2, testSlideDatePlainTextIsFixedDate)
{
    createSdImpressDoc("pptx/slide-date-plain-text.pptx");

    // The date placeholder of the slide holds plain text, which is the fixed date of the slide,
    // so the Header and Footer dialog edits it and the slide keeps no shape of its own.
    uno::Reference<drawing::XDrawPage> xPage(getPage(0));
    uno::Reference<beans::XPropertySet> xPageProperties(xPage, uno::UNO_QUERY_THROW);
    CPPUNIT_ASSERT_EQUAL(
        true, xPageProperties->getPropertyValue(u"IsDateTimeVisible"_ustr).get<bool>());
    CPPUNIT_ASSERT_EQUAL(true,
                         xPageProperties->getPropertyValue(u"IsDateTimeFixed"_ustr).get<bool>());
    CPPUNIT_ASSERT_EQUAL(u"Project title | 20.08.2019"_ustr,
                         xPageProperties->getPropertyValue(u"DateTimeText"_ustr).get<OUString>());
    CPPUNIT_ASSERT_EQUAL(sal_Int32(0), xPage->getCount());
}

CPPUNIT_TEST_FIXTURE(SdImportTest2, testSlideFooterInSeveralRunsIsFooterText)
{
    createSdImpressDoc("pptx/slide-footer-split-runs.pptx");

    // The footer placeholder of the slide holds its text in two runs that look the same, one of
    // them marked as misspelled, so the text is the footer text of the slide and the slide keeps no
    // shape of its own.
    uno::Reference<drawing::XDrawPage> xPage(getPage(0));
    uno::Reference<beans::XPropertySet> xPageProperties(xPage, uno::UNO_QUERY_THROW);
    CPPUNIT_ASSERT_EQUAL(true,
                         xPageProperties->getPropertyValue(u"IsFooterVisible"_ustr).get<bool>());
    CPPUNIT_ASSERT_EQUAL(u"First name Last name"_ustr,
                         xPageProperties->getPropertyValue(u"FooterText"_ustr).get<OUString>());
    CPPUNIT_ASSERT_EQUAL(sal_Int32(0), xPage->getCount());
}

CPPUNIT_TEST_FIXTURE(SdImportTest2, testSlideFooterAtInheritedPositionIsFooterText)
{
    createSdImpressDoc("pptx/slide-footer-own-position.pptx");

    // The footer of the first slide states the position it inherits from the layout, so it is
    // the footer text of the slide and the slide keeps no shape of its own.
    uno::Reference<drawing::XDrawPage> xFirstPage(getPage(0));
    uno::Reference<beans::XPropertySet> xFirstPageProperties(xFirstPage, uno::UNO_QUERY_THROW);
    CPPUNIT_ASSERT_EQUAL(
        true, xFirstPageProperties->getPropertyValue(u"IsFooterVisible"_ustr).get<bool>());
    CPPUNIT_ASSERT_EQUAL(
        u"Footer at the layout position"_ustr,
        xFirstPageProperties->getPropertyValue(u"FooterText"_ustr).get<OUString>());
    CPPUNIT_ASSERT_EQUAL(sal_Int32(0), xFirstPage->getCount());

    // The footer of the second slide is moved to the top, a place the footer text of the slide
    // cannot reach, so the slide keeps it as a shape of its own.
    uno::Reference<drawing::XDrawPage> xSecondPage(getPage(1));
    uno::Reference<beans::XPropertySet> xSecondPageProperties(xSecondPage, uno::UNO_QUERY_THROW);
    CPPUNIT_ASSERT_EQUAL(
        false, xSecondPageProperties->getPropertyValue(u"IsFooterVisible"_ustr).get<bool>());
    CPPUNIT_ASSERT_EQUAL(sal_Int32(1), xSecondPage->getCount());
}

CPPUNIT_TEST_FIXTURE(SdImportTest2, testNewPresentationHasWidescreenPPTXSize)
{
    // A new presentation has the slide size of a widescreen PPTX file, 13 1/3 x 7.5 inches
    createSdImpressDoc();
    uno::Reference<beans::XPropertySet> xNewPage(getPage(0), uno::UNO_QUERY_THROW);
    const sal_Int32 nNewWidth = xNewPage->getPropertyValue(u"Width"_ustr).get<sal_Int32>();
    const sal_Int32 nNewHeight = xNewPage->getPropertyValue(u"Height"_ustr).get<sal_Int32>();

    createSdImpressDoc("pptx/numbers-in-parentheses.pptx");
    uno::Reference<beans::XPropertySet> xPage(getPage(0), uno::UNO_QUERY_THROW);
    CPPUNIT_ASSERT_EQUAL(xPage->getPropertyValue(u"Width"_ustr).get<sal_Int32>(), nNewWidth);
    CPPUNIT_ASSERT_EQUAL(xPage->getPropertyValue(u"Height"_ustr).get<sal_Int32>(), nNewHeight);
}

CPPUNIT_PLUGIN_IMPLEMENT();

/* vim:set shiftwidth=4 softtabstop=4 expandtab: */
