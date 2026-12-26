/* -*- Mode: C++; tab-width: 4; indent-tabs-mode: nil; c-basic-offset: 4 -*- */
/*
 * This file is part of the Collabora Office project.
 *
 * This Source Code Form is subject to the terms of the Mozilla Public
 * License, v. 2.0. If a copy of the MPL was not distributed with this
 * file, You can obtain one at http://mozilla.org/MPL/2.0/.
 */

#include "sdmodeltestbase.hxx"

#include <com/sun/star/beans/XPropertySet.hpp>
#include <com/sun/star/drawing/EnhancedCustomShapeAdjustmentValue.hpp>
#include <com/sun/star/drawing/FillStyle.hpp>
#include <com/sun/star/drawing/LineStyle.hpp>
#include <com/sun/star/drawing/TextFitToSizeType.hpp>
#include <com/sun/star/drawing/XShape.hpp>
#include <com/sun/star/style/ParagraphAdjust.hpp>
#include <com/sun/star/text/XText.hpp>
#include <com/sun/star/graphic/XGraphic.hpp>
#include <com/sun/star/awt/Gradient2.hpp>
#include <com/sun/star/awt/Rectangle.hpp>
#include <cpo/xml/dom/XDocument.hpp>
#include <tools/color.hxx>

#include <svx/svdoashp.hxx>
#include <svx/svdpage.hxx>
#include <svx/svdogrp.hxx>
#include <svx/svditer.hxx>
#include <svx/svdotext.hxx>
#include <svx/sdtfsitm.hxx>
#include <svx/sdooitm.hxx>
#include <svx/sdtagitm.hxx>
#include <svx/xflclit.hxx>
#include <svx/svdundo.hxx>
#include <comphelper/scopeguard.hxx>
#include <comphelper/sequenceashashmap.hxx>
#include <osl/process.h>
#include <o3tl/unit_conversion.hxx>
#include <oox/drawingml/drawingmltypes.hxx>
#include <svx/diagram/DiagramHelper_svx.hxx>
#include <svx/svdview.hxx>
#include <editeng/editview.hxx>
#include <editeng/outliner.hxx>
#include <vcl/scheduler.hxx>
#include <unomodel.hxx>
#include <ViewShell.hxx>

using namespace ::com::sun::star;
using namespace ::cpo;

namespace
{
/// Gets one child of xShape, which one is specified by nIndex.
uno::Reference<drawing::XShape> getChildShape(const uno::Reference<drawing::XShape>& xShape,
                                              sal_Int32 nIndex)
{
    uno::Reference<container::XIndexAccess> xGroup(xShape, uno::UNO_QUERY);
    CPPUNIT_ASSERT(xGroup.is());

    CPPUNIT_ASSERT(xGroup->getCount() > nIndex);

    uno::Reference<drawing::XShape> xRet(xGroup->getByIndex(nIndex), uno::UNO_QUERY);
    CPPUNIT_ASSERT(xRet.is());

    return xRet;
}

/// Gets the name of the geometry that xShape is drawn with, XML_prstGeom in the file format.
OUString getShapeGeometryType(const uno::Reference<beans::XPropertySet>& xShape)
{
    comphelper::SequenceAsHashMap aGeometry(xShape->getPropertyValue(u"CustomShapeGeometry"_ustr));
    CPPUNIT_ASSERT(aGeometry[u"Type"_ustr].has<OUString>());

    return aGeometry[u"Type"_ustr].get<OUString>();
}

void collectDiagramTexts(const svx::diagram::DiagramHelper_svx& rHelper,
                         const OUString& rParentId, std::vector<OUString>& rTexts)
{
    for (const std::pair<OUString, OUString>& rChild : rHelper.getDiagramChildren(rParentId))
    {
        rTexts.push_back(rChild.second);
        collectDiagramTexts(rHelper, rChild.first, rTexts);
    }
}

uno::Reference<drawing::XShape> findChildShapeByText(const uno::Reference<drawing::XShape>& xShape,
                                                     const OUString& sText)
{
    uno::Reference<text::XText> xText(xShape, uno::UNO_QUERY);
    if (xText.is() && xText->getString() == sText)
        return xShape;

    uno::Reference<container::XIndexAccess> xGroup(xShape, uno::UNO_QUERY);
    if (!xGroup.is())
        return uno::Reference<drawing::XShape>();

    for (sal_Int32 i = 0; i < xGroup->getCount(); i++)
    {
        uno::Reference<drawing::XShape> xChildShape(xGroup->getByIndex(i), uno::UNO_QUERY);
        uno::Reference<drawing::XShape> xReturnShape = findChildShapeByText(xChildShape, sText);
        if (xReturnShape.is())
            return xReturnShape;
    }

    return uno::Reference<drawing::XShape>();
}

/// how many shapes below xShape, xShape itself included, show the text rText
sal_Int32 countShapesByText(const uno::Reference<drawing::XShape>& xShape, const OUString& rText)
{
    sal_Int32 nCount(0);
    uno::Reference<text::XText> xText(xShape, uno::UNO_QUERY);
    if (xText.is() && xText->getString() == rText)
        nCount++;

    uno::Reference<container::XIndexAccess> xGroup(xShape, uno::UNO_QUERY);
    if (xGroup.is())
        for (sal_Int32 i = 0; i < xGroup->getCount(); i++)
            nCount += countShapesByText(
                uno::Reference<drawing::XShape>(xGroup->getByIndex(i), uno::UNO_QUERY), rText);

    return nCount;
}
/// the font size of the first run of xShape, without the shape's autofit scale
double firstRunSize(const uno::Reference<drawing::XShape>& xShape)
{
    uno::Reference<container::XEnumerationAccess> xParagraphs(xShape, uno::UNO_QUERY_THROW);
    uno::Reference<container::XEnumerationAccess> xParagraph(
        xParagraphs->createEnumeration()->nextElement(), uno::UNO_QUERY_THROW);
    uno::Reference<beans::XPropertySet> xRun(xParagraph->createEnumeration()->nextElement(),
                                             uno::UNO_QUERY_THROW);
    return xRun->getPropertyValue(u"CharHeight"_ustr).get<double>();
}
/// the size the first run of xShape is shown at, with the shape's autofit scale
double shownTextSize(const uno::Reference<drawing::XShape>& xShape)
{
    double fScale = 0;
    CPPUNIT_ASSERT(xShape->getPropertyValue(u"TextFitToSizeFontScale"_ustr) >>= fScale);
    const double fHeight(firstRunSize(xShape));
    return fScale > 0 ? fHeight * fScale / 100.0 : fHeight;
}
}

class SdImportTestSmartArt : public SdModelTestBase
{
public:
    SdImportTestSmartArt()
        : SdModelTestBase(u"/sd/qa/unit/data/"_ustr)
    {
    }

    void setUp() override
    {
        SdModelTestBase::setUp();

        // prevent showing warning message box
        osl_setEnvironment(u"OOX_NO_SMARTART_WARNING"_ustr.pData, u"1"_ustr.pData);
    }

protected:
    /// Lays the Diagram on the first page out again and hands back its root shape.
    uno::Reference<drawing::XShape> reLayoutDiagram()
    {
        uno::Reference<drawing::XShape> xDiagram(getShapeFromPage(0, 0), uno::UNO_QUERY);
        SdrObject* pDiagram(SdrObject::getSdrObjectFromXShape(xDiagram));
        CPPUNIT_ASSERT(nullptr != pDiagram);
        CPPUNIT_ASSERT(pDiagram->isDiagram());

        pDiagram->getDiagramHelper()->reLayout();

        return uno::Reference<drawing::XShape>(getShapeFromPage(0, 0), uno::UNO_QUERY);
    }
};


CPPUNIT_TEST_FIXTURE(SdImportTestSmartArt, testBase)
{
    createSdImpressDoc("pptx/smartart1.pptx");
    uno::Reference<drawing::XShapes> xShapeGroup(getShapeFromPage(0, 0), uno::UNO_QUERY_THROW);
    CPPUNIT_ASSERT_EQUAL(sal_Int32(6), xShapeGroup->getCount());

    uno::Reference<text::XText> xText0(xShapeGroup->getShapeByIndex(1), uno::UNO_QUERY_THROW);
    CPPUNIT_ASSERT_EQUAL(u"a"_ustr, xText0->getString());
    uno::Reference<text::XText> xText1(xShapeGroup->getShapeByIndex(2), uno::UNO_QUERY_THROW);
    CPPUNIT_ASSERT_EQUAL(u"b"_ustr, xText1->getString());
    uno::Reference<text::XText> xText2(xShapeGroup->getShapeByIndex(3), uno::UNO_QUERY_THROW);
    CPPUNIT_ASSERT_EQUAL(u"c"_ustr, xText2->getString());
    uno::Reference<text::XText> xText3(xShapeGroup->getShapeByIndex(4), uno::UNO_QUERY_THROW);
    CPPUNIT_ASSERT_EQUAL(u"d"_ustr, xText3->getString());
    uno::Reference<text::XText> xText4(xShapeGroup->getShapeByIndex(5), uno::UNO_QUERY_THROW);
    CPPUNIT_ASSERT_EQUAL(u"e"_ustr, xText4->getString());

    uno::Reference<beans::XPropertySet> xShape(xShapeGroup->getShapeByIndex(1), uno::UNO_QUERY_THROW);

    Color nFillColor;
    xShape->getPropertyValue(u"FillColor"_ustr) >>= nFillColor;
    CPPUNIT_ASSERT_EQUAL(Color(0x4F81BD), nFillColor);

    sal_Int16 nParaAdjust = 0;
    uno::Reference<text::XTextRange> xParagraph(getParagraphFromShape(0, xShape));
    uno::Reference<beans::XPropertySet> xPropSet(xParagraph, uno::UNO_QUERY_THROW);
    xPropSet->getPropertyValue(u"ParaAdjust"_ustr) >>= nParaAdjust;
    CPPUNIT_ASSERT_EQUAL(style::ParagraphAdjust_CENTER,
                         static_cast<style::ParagraphAdjust>(nParaAdjust));

    uno::Reference<drawing::XShape> xShape0(xShapeGroup->getShapeByIndex(1), uno::UNO_SET_THROW);
    uno::Reference<drawing::XShape> xShape1(xShapeGroup->getShapeByIndex(2), uno::UNO_SET_THROW);
    uno::Reference<drawing::XShape> xShape2(xShapeGroup->getShapeByIndex(3), uno::UNO_SET_THROW);
    uno::Reference<drawing::XShape> xShape3(xShapeGroup->getShapeByIndex(4), uno::UNO_SET_THROW);
    uno::Reference<drawing::XShape> xShape4(xShapeGroup->getShapeByIndex(5), uno::UNO_SET_THROW);

    /*
     *  Arrangement
     *     (LTR)
     *  ╭─────────╮
     *  │  0   1  │
     *  │  2   3  │
     *  │    4    │
     *  ╰─────────╯
     */
    CPPUNIT_ASSERT_EQUAL(xShape0->getPosition().Y, xShape1->getPosition().Y);
    CPPUNIT_ASSERT_EQUAL(xShape2->getPosition().Y, xShape3->getPosition().Y);

    CPPUNIT_ASSERT_EQUAL(xShape0->getPosition().X, xShape2->getPosition().X);
    CPPUNIT_ASSERT_EQUAL(xShape1->getPosition().X, xShape3->getPosition().X);

    CPPUNIT_ASSERT_EQUAL(xShape2->getPosition().Y - xShape0->getPosition().Y,
                         xShape4->getPosition().Y - xShape2->getPosition().Y);
    CPPUNIT_ASSERT_EQUAL(xShape1->getPosition().X - xShape0->getPosition().X,
                         xShape3->getPosition().X - xShape2->getPosition().X);
    CPPUNIT_ASSERT_DOUBLES_EQUAL(xShape2->getPosition().X + xShape3->getPosition().X,
                                 2 * xShape4->getPosition().X, 1);

    CPPUNIT_ASSERT(xShape2->getPosition().Y > xShape0->getPosition().Y);
    CPPUNIT_ASSERT(xShape4->getPosition().Y > xShape2->getPosition().Y);
    CPPUNIT_ASSERT(xShape0->getPosition().X < xShape1->getPosition().X);
    CPPUNIT_ASSERT(xShape2->getPosition().X < xShape3->getPosition().X);
    CPPUNIT_ASSERT((xShape2->getPosition().X < xShape4->getPosition().X));
    CPPUNIT_ASSERT((xShape3->getPosition().X > xShape4->getPosition().X));
}

CPPUNIT_TEST_FIXTURE(SdImportTestSmartArt, testChildren)
{
    createSdImpressDoc("pptx/smartart-children.pptx");
    uno::Reference<drawing::XShapes> xShapeGroup(getShapeFromPage(0, 0), uno::UNO_QUERY_THROW);
    CPPUNIT_ASSERT_EQUAL(sal_Int32(3), xShapeGroup->getCount());

    uno::Reference<drawing::XShapes> xShapeGroup0(xShapeGroup->getShapeByIndex(1), uno::UNO_QUERY_THROW);
    CPPUNIT_ASSERT_EQUAL(sal_Int32(2), xShapeGroup0->getCount());
    uno::Reference<text::XText> xTextA(xShapeGroup0->getShapeByIndex(0), uno::UNO_QUERY_THROW);
    CPPUNIT_ASSERT_EQUAL(u"a"_ustr, xTextA->getString());

    uno::Reference<drawing::XShapes> xChildren0(xShapeGroup0->getShapeByIndex(1), uno::UNO_QUERY_THROW);
    CPPUNIT_ASSERT_EQUAL(sal_Int32(2), xChildren0->getCount());
    uno::Reference<drawing::XShapes> xChildB(xChildren0->getShapeByIndex(0), uno::UNO_QUERY_THROW);
    uno::Reference<text::XText> xTextB(xChildB->getShapeByIndex(0), uno::UNO_QUERY_THROW);
    CPPUNIT_ASSERT_EQUAL(u"b"_ustr, xTextB->getString());
    uno::Reference<drawing::XShapes> xChildC(xChildren0->getShapeByIndex(1), uno::UNO_QUERY_THROW);
    uno::Reference<text::XText> xTextC(xChildC->getShapeByIndex(0), uno::UNO_QUERY_THROW);
    CPPUNIT_ASSERT_EQUAL(u"c"_ustr, xTextC->getString());

    uno::Reference<drawing::XShapes> xShapeGroup1(xShapeGroup->getShapeByIndex(2), uno::UNO_QUERY_THROW);
    CPPUNIT_ASSERT_EQUAL(sal_Int32(2), xShapeGroup1->getCount());
    uno::Reference<text::XText> xTextX(xShapeGroup1->getShapeByIndex(0), uno::UNO_QUERY_THROW);
    CPPUNIT_ASSERT_EQUAL(u"x"_ustr, xTextX->getString());

    uno::Reference<drawing::XShapes> xChildren1(xShapeGroup1->getShapeByIndex(1), uno::UNO_QUERY_THROW);
    CPPUNIT_ASSERT_EQUAL(sal_Int32(2), xChildren1->getCount());
    uno::Reference<drawing::XShapes> xChildY(xChildren1->getShapeByIndex(0), uno::UNO_QUERY_THROW);
    uno::Reference<text::XText> xTextY(xChildY->getShapeByIndex(0), uno::UNO_QUERY_THROW);
    CPPUNIT_ASSERT_EQUAL(u"y"_ustr, xTextY->getString());
    uno::Reference<drawing::XShapes> xChildZ(xChildren1->getShapeByIndex(1), uno::UNO_QUERY_THROW);
    uno::Reference<text::XText> xTextZ(xChildZ->getShapeByIndex(0), uno::UNO_QUERY_THROW);
    CPPUNIT_ASSERT_EQUAL(u"z"_ustr, xTextZ->getString());
}

CPPUNIT_TEST_FIXTURE(SdImportTestSmartArt, testText)
{
    createSdImpressDoc("pptx/smartart-text.pptx");
    uno::Reference<drawing::XShapes> xShapeGroup(getShapeFromPage(0, 0), uno::UNO_QUERY_THROW);
    uno::Reference<drawing::XShapes> xShapeGroup2(xShapeGroup->getShapeByIndex(1), uno::UNO_QUERY_THROW);

    uno::Reference<text::XText> xText0(xShapeGroup2->getShapeByIndex(0), uno::UNO_QUERY_THROW);
    CPPUNIT_ASSERT(xText0->getString().isEmpty());

    uno::Reference<text::XText> xText1(xShapeGroup2->getShapeByIndex(1), uno::UNO_QUERY_THROW);
    CPPUNIT_ASSERT_EQUAL(u"test"_ustr, xText1->getString());
}

CPPUNIT_TEST_FIXTURE(SdImportTestSmartArt, testCnt)
{
    createSdImpressDoc("pptx/smartart-cnt.pptx");
    uno::Reference<drawing::XShapes> xShapeGroup(getShapeFromPage(0, 0), uno::UNO_QUERY_THROW);
    sal_Int32 nCount = xShapeGroup->getCount();
    sal_Int32 nCorrect = 0;
    for (sal_Int32 i = 0; i < nCount; i++)
    {
        uno::Reference<text::XText> xText(xShapeGroup->getShapeByIndex(i), uno::UNO_QUERY);
        if (xText.is() && !xText->getString().isEmpty())
            nCorrect++;
    }
    CPPUNIT_ASSERT_EQUAL(sal_Int32(3), nCorrect);
}

CPPUNIT_TEST_FIXTURE(SdImportTestSmartArt, testDir)
{
    createSdImpressDoc("pptx/smartart-dir.pptx");
    uno::Reference<drawing::XShapes> xShapeGroup(getShapeFromPage(0, 0), uno::UNO_QUERY_THROW);
    CPPUNIT_ASSERT_EQUAL(sal_Int32(3), xShapeGroup->getCount());

    uno::Reference<drawing::XShape> xShape0(xShapeGroup->getShapeByIndex(1), uno::UNO_SET_THROW);
    uno::Reference<drawing::XShape> xShape1(xShapeGroup->getShapeByIndex(2), uno::UNO_SET_THROW);
    CPPUNIT_ASSERT(xShape0->getPosition().X > xShape1->getPosition().X);
}

CPPUNIT_TEST_FIXTURE(SdImportTestSmartArt, testTdf148665)
{
    // Without the fix in place, this test would have crashed at import time
    createSdImpressDoc("pptx/tdf148665.pptx");
    uno::Reference<drawing::XShapes> xShapeGroup(getShapeFromPage(0, 0), uno::UNO_QUERY_THROW);
    CPPUNIT_ASSERT_EQUAL(sal_Int32(4), xShapeGroup->getCount());

    uno::Reference<text::XText> xText0(xShapeGroup->getShapeByIndex(1), uno::UNO_QUERY_THROW);
    CPPUNIT_ASSERT_EQUAL(u"\nFufufu"_ustr, xText0->getString());
    uno::Reference<text::XText> xText1(xShapeGroup->getShapeByIndex(2), uno::UNO_QUERY_THROW);
    CPPUNIT_ASSERT_EQUAL(u"Susu"_ustr, xText1->getString());
    uno::Reference<text::XText> xText2(xShapeGroup->getShapeByIndex(3), uno::UNO_QUERY_THROW);
    CPPUNIT_ASSERT_EQUAL(u"Sasa Haha"_ustr, xText2->getString());
}

CPPUNIT_TEST_FIXTURE(SdImportTestSmartArt, testTdf148921)
{
    createSdImpressDoc("pptx/tdf148921.pptx");
    uno::Reference<drawing::XShapes> xShapeGroup(getShapeFromPage(0, 0), uno::UNO_QUERY_THROW);
    CPPUNIT_ASSERT_EQUAL(sal_Int32(2), xShapeGroup->getCount());

    uno::Reference<drawing::XShapes> xShapeGroup2(xShapeGroup->getShapeByIndex(1), uno::UNO_QUERY_THROW);

    // Without the fix in place, this test would have failed with
    // - Expected: 2
    // - Actual  : 4
    CPPUNIT_ASSERT_EQUAL(sal_Int32(2), xShapeGroup2->getCount());

    uno::Reference<drawing::XShape> xShape0(xShapeGroup2->getShapeByIndex(0), uno::UNO_SET_THROW);
    uno::Reference<drawing::XShape> xShape1(xShapeGroup2->getShapeByIndex(1), uno::UNO_SET_THROW);

    CPPUNIT_ASSERT(xShape0->getPosition().X < xShape1->getPosition().X);
    CPPUNIT_ASSERT(xShape0->getPosition().Y < xShape1->getPosition().Y);
    CPPUNIT_ASSERT(xShape0->getSize().Height > xShape1->getSize().Height);
    CPPUNIT_ASSERT(xShape0->getSize().Width > xShape1->getSize().Width);
}

CPPUNIT_TEST_FIXTURE(SdImportTestSmartArt, testMaxDepth)
{
    createSdImpressDoc("pptx/smartart-maxdepth.pptx");
    uno::Reference<drawing::XShapes> xShapeGroup(getShapeFromPage(0, 0), uno::UNO_QUERY_THROW);
    CPPUNIT_ASSERT_EQUAL(sal_Int32(3), xShapeGroup->getCount());

    uno::Reference<text::XText> xText0(xShapeGroup->getShapeByIndex(1), uno::UNO_QUERY_THROW);
    CPPUNIT_ASSERT_EQUAL(u"first"_ustr, xText0->getString());
    uno::Reference<text::XText> xText1(xShapeGroup->getShapeByIndex(2), uno::UNO_QUERY_THROW);
    CPPUNIT_ASSERT_EQUAL(u"second"_ustr, xText1->getString());

    uno::Reference<drawing::XShape> xShape0(xShapeGroup->getShapeByIndex(1), uno::UNO_SET_THROW);
    uno::Reference<drawing::XShape> xShape1(xShapeGroup->getShapeByIndex(2), uno::UNO_SET_THROW);
    CPPUNIT_ASSERT_EQUAL(xShape0->getPosition().Y,
                         xShape1->getPosition().Y); // Confirms shapes are in same Y axis-level.
}

CPPUNIT_TEST_FIXTURE(SdImportTestSmartArt, testRotation)
{
    createSdImpressDoc("pptx/smartart-rotation.pptx");
    uno::Reference<drawing::XShapes> xShapeGroup(getShapeFromPage(0, 0), uno::UNO_QUERY_THROW);

    uno::Reference<beans::XPropertySet> xShape0(xShapeGroup->getShapeByIndex(1), uno::UNO_QUERY_THROW);
    CPPUNIT_ASSERT_EQUAL(sal_Int32(0),
                         xShape0->getPropertyValue(u"RotateAngle"_ustr).get<sal_Int32>());

    uno::Reference<beans::XPropertySet> xShape1(xShapeGroup->getShapeByIndex(2), uno::UNO_QUERY_THROW);
    CPPUNIT_ASSERT_EQUAL(sal_Int32(24000),
                         xShape1->getPropertyValue(u"RotateAngle"_ustr).get<sal_Int32>());

    uno::Reference<beans::XPropertySet> xShape2(xShapeGroup->getShapeByIndex(3), uno::UNO_QUERY_THROW);
    CPPUNIT_ASSERT_EQUAL(sal_Int32(12000),
                         xShape2->getPropertyValue(u"RotateAngle"_ustr).get<sal_Int32>());
}

CPPUNIT_TEST_FIXTURE(SdImportTestSmartArt, testTurnedShapeLiesWithItsDiagonalFlat)
{
    // a flat box turned by 75 degrees: the shape stops where its diagonal lies flat, two corners
    // on the long sides of the box, as the reference program draws it
    createSdImpressDoc("pptx/smartart-turned-shape-flat-diagonal.pptx");
    SdrObject* pDiagram(SdrObject::getSdrObjectFromXShape(getShapeFromPage(0, 0)));
    CPPUNIT_ASSERT(nullptr != pDiagram);
    pDiagram->getDiagramHelper()->reLayout();

    uno::Reference<container::XIndexAccess> xDiagram(getShapeFromPage(0, 0), uno::UNO_QUERY);
    CPPUNIT_ASSERT(xDiagram.is());
    uno::Reference<drawing::XShape> xTurned;
    for (sal_Int32 n = 0; n < xDiagram->getCount() && !xTurned.is(); ++n)
    {
        uno::Reference<beans::XPropertySet> xChild(xDiagram->getByIndex(n), uno::UNO_QUERY);
        if (xChild.is() && xChild->getPropertyValue(u"RotateAngle"_ustr).get<sal_Int32>() != 0)
            xTurned.set(xChild, uno::UNO_QUERY);
    }
    CPPUNIT_ASSERT(xTurned.is());
    CPPUNIT_ASSERT_DOUBLES_EQUAL(3623.0, double(xTurned->getSize().Width), 5.0);
    CPPUNIT_ASSERT_DOUBLES_EQUAL(13523.0, double(xTurned->getSize().Height), 5.0);
}

CPPUNIT_TEST_FIXTURE(SdImportTestSmartArt, testTextAutoRotation)
{
    createSdImpressDoc("pptx/smartart-autoTxRot.pptx");

    auto testText = [&](int pageNo, sal_Int32 txtNo, const OUString& expTx, sal_Int32 expShRot,
                        sal_Int32 expTxRot) {
        OString msgText = "Page: " + OString::number(pageNo) + " text: " + OString::number(txtNo);
        uno::Reference<drawing::XShapes> xShapeGroup(getShapeFromPage(0, pageNo),
                                                     uno::UNO_QUERY_THROW);

        txtNo++; //skip background
        uno::Reference<text::XText> xTxt(xShapeGroup->getShapeByIndex(txtNo), uno::UNO_QUERY_THROW);
        CPPUNIT_ASSERT_EQUAL_MESSAGE(msgText.getStr(), expTx, xTxt->getString());
        uno::Reference<beans::XPropertySet> xTxtProps(xTxt, uno::UNO_QUERY_THROW);
        CPPUNIT_ASSERT_EQUAL_MESSAGE(
            msgText.getStr(), expShRot,
            xTxtProps->getPropertyValue(u"RotateAngle"_ustr).get<sal_Int32>());

        auto aGeomPropSeq = xTxtProps->getPropertyValue(u"CustomShapeGeometry"_ustr)
                                .get<cpo::uno::Sequence<beans::PropertyValue>>();
        comphelper::SequenceAsHashMap aCustomShapeGeometry(aGeomPropSeq);

        auto it = aCustomShapeGeometry.find(u"TextPreRotateAngle"_ustr);
        if (it == aCustomShapeGeometry.end())
        {
            CPPUNIT_ASSERT_EQUAL_MESSAGE(msgText.getStr(), sal_Int32(0), expTxRot);
        }
        else
        {
            CPPUNIT_ASSERT_EQUAL_MESSAGE(msgText.getStr(), expTxRot, it->second.get<sal_Int32>());
        }
    };

    // Slide 1: absent autoTxRot => defaults to "upr"
    testText(0, 0, u"a"_ustr, 0, 0);
    testText(0, 1, u"b"_ustr, 33750, 0);
    testText(0, 2, u"c"_ustr, 31500, 0);
    testText(0, 3, u"d"_ustr, 29250, 90);
    testText(0, 4, u"e"_ustr, 27000, 90);
    testText(0, 5, u"f"_ustr, 24750, 90);
    testText(0, 6, u"g"_ustr, 22500, 180);
    testText(0, 7, u"h"_ustr, 20250, 180);
    testText(0, 8, u"i"_ustr, 18000, 180);
    testText(0, 9, u"j"_ustr, 15750, 180);
    testText(0, 10, u"k"_ustr, 13500, 180);
    testText(0, 11, u"l"_ustr, 11250, 270);
    testText(0, 12, u"m"_ustr, 9000, 270);
    testText(0, 13, u"n"_ustr, 6750, 270);
    testText(0, 14, u"o"_ustr, 4500, 0);
    testText(0, 15, u"p"_ustr, 2250, 0);

    // Slide 2: autoTxRot == "none"
    testText(1, 0, u"a"_ustr, 0, 0);
    testText(1, 1, u"b"_ustr, 33750, 0);
    testText(1, 2, u"c"_ustr, 31500, 0);
    testText(1, 3, u"d"_ustr, 29250, 0);
    testText(1, 4, u"e"_ustr, 27000, 0);
    testText(1, 5, u"f"_ustr, 24750, 0);
    testText(1, 6, u"g"_ustr, 22500, 0);
    testText(1, 7, u"h"_ustr, 20250, 0);
    testText(1, 8, u"i"_ustr, 18000, 0);
    testText(1, 9, u"j"_ustr, 15750, 0);
    testText(1, 10, u"k"_ustr, 13500, 0);
    testText(1, 11, u"l"_ustr, 11250, 0);
    testText(1, 12, u"m"_ustr, 9000, 0);
    testText(1, 13, u"n"_ustr, 6750, 0);
    testText(1, 14, u"o"_ustr, 4500, 0);
    testText(1, 15, u"p"_ustr, 2250, 0);

    // Slide 3: autoTxRot == "grav"
    testText(2, 0, u"a"_ustr, 0, 0);
    testText(2, 1, u"b"_ustr, 33750, 0);
    testText(2, 2, u"c"_ustr, 31500, 0);
    testText(2, 3, u"d"_ustr, 29250, 0);
    testText(2, 4, u"e"_ustr, 27000, 0);
    testText(2, 5, u"f"_ustr, 24750, 180);
    testText(2, 6, u"g"_ustr, 22500, 180);
    testText(2, 7, u"h"_ustr, 20250, 180);
    testText(2, 8, u"i"_ustr, 18000, 180);
    testText(2, 9, u"j"_ustr, 15750, 180);
    testText(2, 10, u"k"_ustr, 13500, 180);
    testText(2, 11, u"l"_ustr, 11250, 180);
    testText(2, 12, u"m"_ustr, 9000, 0);
    testText(2, 13, u"n"_ustr, 6750, 0);
    testText(2, 14, u"o"_ustr, 4500, 0);
    testText(2, 15, u"p"_ustr, 2250, 0);
}

CPPUNIT_TEST_FIXTURE(SdImportTestSmartArt, testBasicProcess)
{
    //FIXME : so far this only introduce the test document, but the actual importer was not fixed yet.
}

CPPUNIT_TEST_FIXTURE(SdImportTestSmartArt, testPyramid)
{
    //FIXME : so far this only introduce the test document, but the actual importer was not fixed yet.
}

CPPUNIT_TEST_FIXTURE(SdImportTestSmartArt, testPyramidOneChild)
{
    // Load a document with a pyra algorithm in it.
    // Without the accompanying fix in place, this test would have crashed.
    createSdImpressDoc("pptx/smartart-pyramid-1child.pptx");
    uno::Reference<drawing::XShape> xGroup(getShapeFromPage(0, 0), uno::UNO_QUERY);
    uno::Reference<text::XTextRange> xText(getChildShape(getChildShape(xGroup, 1), 1),
                                           uno::UNO_QUERY);
    // Verify that the text of the only child is imported correctly.
    CPPUNIT_ASSERT_EQUAL(u"A"_ustr, xText->getString());
}

CPPUNIT_TEST_FIXTURE(SdImportTestSmartArt, testChevron)
{
    createSdImpressDoc("pptx/smartart-chevron.pptx");
    uno::Reference<drawing::XShapes> xShapeGroup(getShapeFromPage(0, 0), uno::UNO_QUERY_THROW);
    CPPUNIT_ASSERT_EQUAL(sal_Int32(4), xShapeGroup->getCount());

    uno::Reference<text::XText> xText0(xShapeGroup->getShapeByIndex(1), uno::UNO_QUERY_THROW);
    CPPUNIT_ASSERT_EQUAL(u"a"_ustr, xText0->getString());
    uno::Reference<text::XText> xText1(xShapeGroup->getShapeByIndex(2), uno::UNO_QUERY_THROW);
    CPPUNIT_ASSERT_EQUAL(u"b"_ustr, xText1->getString());
    uno::Reference<text::XText> xText2(xShapeGroup->getShapeByIndex(3), uno::UNO_QUERY_THROW);
    CPPUNIT_ASSERT_EQUAL(u"c"_ustr, xText2->getString());

    uno::Reference<drawing::XShape> xShape0(xShapeGroup->getShapeByIndex(1), uno::UNO_SET_THROW);
    uno::Reference<drawing::XShape> xShape1(xShapeGroup->getShapeByIndex(2), uno::UNO_SET_THROW);
    uno::Reference<drawing::XShape> xShape2(xShapeGroup->getShapeByIndex(3), uno::UNO_SET_THROW);

    CPPUNIT_ASSERT(xShape0->getPosition().X < xShape1->getPosition().X);
    CPPUNIT_ASSERT(xShape1->getPosition().X < xShape2->getPosition().X);
    CPPUNIT_ASSERT_EQUAL(xShape0->getPosition().Y, xShape1->getPosition().Y);
    CPPUNIT_ASSERT_EQUAL(xShape1->getPosition().Y, xShape2->getPosition().Y);
}

CPPUNIT_TEST_FIXTURE(SdImportTestSmartArt, testCycle)
{
    createSdImpressDoc("pptx/smartart-cycle.pptx");
    uno::Reference<drawing::XShapes> xGroup(getShapeFromPage(0, 0), uno::UNO_QUERY);
    CPPUNIT_ASSERT(xGroup.is());

    // 11 children: background, 5 shapes, 5 connectors
    CPPUNIT_ASSERT_EQUAL(static_cast<sal_Int32>(11), xGroup->getCount());

    uno::Reference<drawing::XShape> xShape0(xGroup->getShapeByIndex(1), uno::UNO_SET_THROW);
    uno::Reference<drawing::XShape> xShapeConn(xGroup->getShapeByIndex(2), uno::UNO_SET_THROW);
    uno::Reference<drawing::XShape> xShape2(xGroup->getShapeByIndex(3), uno::UNO_SET_THROW);

    uno::Reference<text::XText> xText0(xShape0, uno::UNO_QUERY_THROW);
    CPPUNIT_ASSERT_EQUAL(u"a"_ustr, xText0->getString());
    uno::Reference<text::XText> xText2(xShape2, uno::UNO_QUERY_THROW);
    CPPUNIT_ASSERT_EQUAL(u"b"_ustr, xText2->getString());

    // xShapeConn is connector between shapes 0 and 2
    // it should lay between them and be rotated 0 -> 2
    CPPUNIT_ASSERT(xShape0->getPosition().X < xShapeConn->getPosition().X);
    CPPUNIT_ASSERT(xShape0->getPosition().Y < xShapeConn->getPosition().Y);
    CPPUNIT_ASSERT(xShapeConn->getPosition().Y < xShape2->getPosition().Y);
    uno::Reference<beans::XPropertySet> xPropSetConn(xShapeConn, uno::UNO_QUERY_THROW);
    CPPUNIT_ASSERT_EQUAL(sal_Int32(32400),
                         xPropSetConn->getPropertyValue(u"RotateAngle"_ustr).get<sal_Int32>());

    // The five connectors stand evenly around the ring, so every connector
    // is turned a fifth of a full turn further than the one before it
    const sal_Int32 aConnectorAngles[] = { 32400, 25200, 18000, 10800, 3600 };
    for (sal_Int32 i = 0; i < 5; ++i)
    {
        uno::Reference<beans::XPropertySet> xConnector(xGroup->getShapeByIndex(2 + 2 * i),
                                                       uno::UNO_QUERY_THROW);
        CPPUNIT_ASSERT_EQUAL(aConnectorAngles[i],
                             xConnector->getPropertyValue(u"RotateAngle"_ustr).get<sal_Int32>());
    }

    // Make sure that we have an arrow shape between the two shapes
    comphelper::SequenceAsHashMap aCustomShapeGeometry(
        xPropSetConn->getPropertyValue(u"CustomShapeGeometry"_ustr));
    CPPUNIT_ASSERT(aCustomShapeGeometry[u"Type"_ustr].has<OUString>());
    OUString aType = aCustomShapeGeometry[u"Type"_ustr].get<OUString>();
    CPPUNIT_ASSERT_EQUAL(u"ooxml-rightArrow"_ustr, aType);
}

CPPUNIT_TEST_FIXTURE(SdImportTestSmartArt, testHierarchy)
{
    //FIXME : so far this only introduce the test document, but the actual importer was not fixed yet.
}

CPPUNIT_TEST_FIXTURE(SdImportTestSmartArt, testmatrix)
{
    //FIXME : so far this only introduce the test document, but the actual importer was not fixed yet.
}

CPPUNIT_TEST_FIXTURE(SdImportTestSmartArt, testvenndiagram)
{
    //FIXME : so far this only introduce the test document, but the actual importer was not fixed yet.
}

CPPUNIT_TEST_FIXTURE(SdImportTestSmartArt, testInvertedPyramid)
{
    //FIXME : so far this only introduce the test document, but the actual importer was not fixed yet.
}

CPPUNIT_TEST_FIXTURE(SdImportTestSmartArt, testMultidirectional)
{
    // similar document as cycle, but arrows are pointing in both directions
    createSdImpressDoc("pptx/smartart-multidirectional.pptx");
    uno::Reference<drawing::XShapes> xGroup(getShapeFromPage(0, 0), uno::UNO_QUERY);
    CPPUNIT_ASSERT(xGroup.is());

    // 7 children: background, 3 shapes, 3 connectors
    CPPUNIT_ASSERT_EQUAL(static_cast<sal_Int32>(7), xGroup->getCount());

    uno::Reference<drawing::XShape> xShapeConn(xGroup->getShapeByIndex(2), uno::UNO_SET_THROW);
    uno::Reference<beans::XPropertySet> xPropSetConn(xShapeConn, uno::UNO_QUERY_THROW);
    comphelper::SequenceAsHashMap aCustomShapeGeometry(
        xPropSetConn->getPropertyValue(u"CustomShapeGeometry"_ustr));
    CPPUNIT_ASSERT(aCustomShapeGeometry[u"Type"_ustr].has<OUString>());
    OUString aType = aCustomShapeGeometry[u"Type"_ustr].get<OUString>();
    CPPUNIT_ASSERT_EQUAL(u"ooxml-leftRightArrow"_ustr, aType);
}

CPPUNIT_TEST_FIXTURE(SdImportTestSmartArt, testHorizontalBulletList)
{
    //FIXME : so far this only introduce the test document, but the actual importer was not fixed yet.
}

CPPUNIT_TEST_FIXTURE(SdImportTestSmartArt, testEquation)
{
    //FIXME : so far this only introduce the test document, but the actual importer was not fixed yet.
}

CPPUNIT_TEST_FIXTURE(SdImportTestSmartArt, testBasicRadicals)
{
    //FIXME : so far this only introduce the test document, but the actual importer was not fixed yet.
}

CPPUNIT_TEST_FIXTURE(SdImportTestSmartArt, testSegmentedCycle)
{
    //FIXME : so far this only introduce the test document, but the actual importer was not fixed yet.
}

CPPUNIT_TEST_FIXTURE(SdImportTestSmartArt, testBaseRtoL)
{
    createSdImpressDoc("pptx/smartart-rightoleftblockdiagram.pptx");
    uno::Reference<drawing::XShapes> xShapeGroup(getShapeFromPage(0, 0), uno::UNO_QUERY_THROW);
    CPPUNIT_ASSERT_EQUAL(sal_Int32(6), xShapeGroup->getCount());

    uno::Reference<text::XText> xText0(xShapeGroup->getShapeByIndex(1), uno::UNO_QUERY_THROW);
    CPPUNIT_ASSERT_EQUAL(u"a"_ustr, xText0->getString());
    uno::Reference<text::XText> xText1(xShapeGroup->getShapeByIndex(2), uno::UNO_QUERY_THROW);
    CPPUNIT_ASSERT_EQUAL(u"b"_ustr, xText1->getString());
    uno::Reference<text::XText> xText2(xShapeGroup->getShapeByIndex(3), uno::UNO_QUERY_THROW);
    CPPUNIT_ASSERT_EQUAL(u"c"_ustr, xText2->getString());
    uno::Reference<text::XText> xText3(xShapeGroup->getShapeByIndex(4), uno::UNO_QUERY_THROW);
    CPPUNIT_ASSERT_EQUAL(u"d"_ustr, xText3->getString());
    uno::Reference<text::XText> xText4(xShapeGroup->getShapeByIndex(5), uno::UNO_QUERY_THROW);
    CPPUNIT_ASSERT_EQUAL(u"e"_ustr, xText4->getString());

    uno::Reference<beans::XPropertySet> xShape(xShapeGroup->getShapeByIndex(1), uno::UNO_QUERY_THROW);

    Color nFillColor;
    xShape->getPropertyValue(u"FillColor"_ustr) >>= nFillColor;
    CPPUNIT_ASSERT_EQUAL(Color(0x4F81BD), nFillColor);

    sal_Int16 nParaAdjust = 0;
    uno::Reference<text::XTextRange> xParagraph(getParagraphFromShape(0, xShape));
    uno::Reference<beans::XPropertySet> xPropSet(xParagraph, uno::UNO_QUERY_THROW);
    xPropSet->getPropertyValue(u"ParaAdjust"_ustr) >>= nParaAdjust;
    CPPUNIT_ASSERT_EQUAL(style::ParagraphAdjust_CENTER,
                         static_cast<style::ParagraphAdjust>(nParaAdjust));

    uno::Reference<drawing::XShape> xShape0(xShapeGroup->getShapeByIndex(1), uno::UNO_SET_THROW);
    uno::Reference<drawing::XShape> xShape1(xShapeGroup->getShapeByIndex(2), uno::UNO_SET_THROW);
    uno::Reference<drawing::XShape> xShape2(xShapeGroup->getShapeByIndex(3), uno::UNO_SET_THROW);
    uno::Reference<drawing::XShape> xShape3(xShapeGroup->getShapeByIndex(4), uno::UNO_SET_THROW);
    uno::Reference<drawing::XShape> xShape4(xShapeGroup->getShapeByIndex(5), uno::UNO_SET_THROW);

    /*
     *  Arrangement
     *     (RTL)
     *  ╭─────────╮
     *  │  1   0  │
     *  │  3   2  │
     *  │    4    │
     *  ╰─────────╯
     */
    CPPUNIT_ASSERT_EQUAL(xShape0->getPosition().Y, xShape1->getPosition().Y);
    CPPUNIT_ASSERT_EQUAL(xShape2->getPosition().Y, xShape3->getPosition().Y);

    CPPUNIT_ASSERT_EQUAL(xShape0->getPosition().X, xShape2->getPosition().X);
    CPPUNIT_ASSERT_EQUAL(xShape1->getPosition().X, xShape3->getPosition().X);

    CPPUNIT_ASSERT_EQUAL(xShape2->getPosition().Y - xShape0->getPosition().Y,
                         xShape4->getPosition().Y - xShape2->getPosition().Y);
    CPPUNIT_ASSERT_EQUAL(xShape1->getPosition().X - xShape0->getPosition().X,
                         xShape3->getPosition().X - xShape2->getPosition().X);
    CPPUNIT_ASSERT_DOUBLES_EQUAL(xShape2->getPosition().X + xShape3->getPosition().X,
                                 2 * xShape4->getPosition().X, 1);

    CPPUNIT_ASSERT(xShape2->getPosition().Y > xShape0->getPosition().Y);
    CPPUNIT_ASSERT(xShape4->getPosition().Y > xShape2->getPosition().Y);
    CPPUNIT_ASSERT(xShape0->getPosition().X > xShape1->getPosition().X);
    CPPUNIT_ASSERT(xShape2->getPosition().X > xShape3->getPosition().X);
    CPPUNIT_ASSERT((xShape2->getPosition().X > xShape4->getPosition().X));
    CPPUNIT_ASSERT((xShape3->getPosition().X < xShape4->getPosition().X));
}

CPPUNIT_TEST_FIXTURE(SdImportTestSmartArt, testVerticalBoxList)
{
    createSdImpressDoc("pptx/smartart-vertical-box-list.pptx");
    uno::Reference<drawing::XShapes> xShapeGroup(getShapeFromPage(0, 0), uno::UNO_QUERY_THROW);
    // Without the accompanying fix in place, this test would have failed with
    // 'actual: 0'.
    CPPUNIT_ASSERT_EQUAL(static_cast<sal_Int32>(3), xShapeGroup->getCount());

    uno::Reference<drawing::XShapes> xFirstChild(xShapeGroup->getShapeByIndex(1), uno::UNO_QUERY);
    CPPUNIT_ASSERT(xFirstChild.is());
    uno::Reference<drawing::XShape> xParentText(xFirstChild->getShapeByIndex(1));
    CPPUNIT_ASSERT(xParentText.is());
    // Without the accompanying fix in place, this test would have failed with
    // 'actual: 7361', i.e. the width was not the 70% of the parent as the
    // constraint wanted.
    CPPUNIT_ASSERT_EQUAL(static_cast<sal_Int32>(11852), xParentText->getSize().Width);

    uno::Reference<drawing::XShape> xChildText(xShapeGroup->getShapeByIndex(2));
    CPPUNIT_ASSERT(xChildText.is());
    // Without the accompanying fix in place, this test would have failed with
    // 'actual: 7361' (and with the fix: 'actual: 16932', i.e. the width of the
    // parent).
    CPPUNIT_ASSERT_GREATER(static_cast<sal_Int32>(10000), xChildText->getSize().Width);

    // Assert that the right edge of the parent text is closer to the slide
    // boundary than the right edge of the parent text.
    // Without the accompanying fix in place, this test would have failed with
    // 'Expected greater than: 25656, Actual  : 21165'.
    CPPUNIT_ASSERT_GREATER(xParentText->getPosition().X + xParentText->getSize().Width,
                           xChildText->getPosition().X + xChildText->getSize().Width);
}

CPPUNIT_TEST_FIXTURE(SdImportTestSmartArt, testVerticalBracketList)
{
    createSdImpressDoc("pptx/vertical-bracket-list.pptx");
    uno::Reference<drawing::XShapes> xShapeGroup(getShapeFromPage(0, 0), uno::UNO_QUERY_THROW);
    CPPUNIT_ASSERT_EQUAL(static_cast<sal_Int32>(2), xShapeGroup->getCount());

    uno::Reference<drawing::XShapes> xFirstChild(xShapeGroup->getShapeByIndex(1), uno::UNO_QUERY);
    CPPUNIT_ASSERT(xFirstChild.is());
    // Without the accompanying fix in place, this test would have failed with
    // 'actual: 2', i.e. one child shape (with its "A" text) was missing.
    CPPUNIT_ASSERT_EQUAL(static_cast<sal_Int32>(3), xFirstChild->getCount());
}

CPPUNIT_TEST_FIXTURE(SdImportTestSmartArt, testTableList)
{
    createSdImpressDoc("pptx/table-list.pptx");
    uno::Reference<drawing::XShapes> xShapeGroup(getShapeFromPage(0, 0), uno::UNO_QUERY);
    CPPUNIT_ASSERT(xShapeGroup.is());
    CPPUNIT_ASSERT_EQUAL(static_cast<sal_Int32>(4), xShapeGroup->getCount());

    uno::Reference<text::XText> xParentText(xShapeGroup->getShapeByIndex(1), uno::UNO_QUERY);
    CPPUNIT_ASSERT(xParentText.is());
    CPPUNIT_ASSERT_EQUAL(u"Parent"_ustr, xParentText->getString());
    uno::Reference<drawing::XShape> xParent(xParentText, uno::UNO_QUERY);
    CPPUNIT_ASSERT(xParent.is());
    int nParentRight = xParent->getPosition().X + xParent->getSize().Width;

    uno::Reference<drawing::XShapes> xChildren(xShapeGroup->getShapeByIndex(2), uno::UNO_QUERY);
    CPPUNIT_ASSERT(xChildren.is());
    uno::Reference<text::XText> xChild2Text(xChildren->getShapeByIndex(1), uno::UNO_QUERY);
    CPPUNIT_ASSERT(xChild2Text.is());
    CPPUNIT_ASSERT_EQUAL(u"Child 2"_ustr, xChild2Text->getString());
    uno::Reference<drawing::XShape> xChild2(xChild2Text, uno::UNO_QUERY);
    CPPUNIT_ASSERT(xChild2.is());
    int nChild2Right = xChild2->getPosition().X + xChild2->getSize().Width;

    // Without the accompanying fix in place, this test would have failed with
    // 'Expected less than: 100, Actual  : 22014', i.e. the second child was
    // shifted to the right too much.
    CPPUNIT_ASSERT_LESS(100, abs(nChild2Right - nParentRight));
}

CPPUNIT_TEST_FIXTURE(SdImportTestSmartArt, testAccentProcess)
{
    createSdImpressDoc("pptx/smartart-accent-process.pptx");
    uno::Reference<drawing::XShapes> xGroup(getShapeFromPage(0, 0), uno::UNO_QUERY);
    CPPUNIT_ASSERT(xGroup.is());
    // 3 children: first pair, connector, second pair.
    CPPUNIT_ASSERT_EQUAL(static_cast<sal_Int32>(4), xGroup->getCount());
    uno::Reference<drawing::XShape> xGroupShape(xGroup, uno::UNO_QUERY);
    CPPUNIT_ASSERT(xGroupShape.is());

    // The pair is a parent (shape + text) and a child, so 3 shapes in total.
    // The order is important, first is at the back, last is at the front.
    uno::Reference<drawing::XShapes> xFirstPair(xGroup->getShapeByIndex(1), uno::UNO_QUERY);
    CPPUNIT_ASSERT(xFirstPair.is());
    CPPUNIT_ASSERT_EQUAL(static_cast<sal_Int32>(3), xFirstPair->getCount());

    uno::Reference<text::XText> xFirstParentText(xFirstPair->getShapeByIndex(1), uno::UNO_QUERY);
    CPPUNIT_ASSERT(xFirstParentText.is());
    CPPUNIT_ASSERT_EQUAL(u"a"_ustr, xFirstParentText->getString());
    uno::Reference<drawing::XShape> xFirstParent(xFirstParentText, uno::UNO_QUERY);
    CPPUNIT_ASSERT(xFirstParent.is());
    int nFirstParentTop = xFirstParent->getPosition().Y;

    uno::Reference<text::XText> xFirstChildText(xFirstPair->getShapeByIndex(2), uno::UNO_QUERY);
    CPPUNIT_ASSERT(xFirstChildText.is());
    CPPUNIT_ASSERT_EQUAL(u"b"_ustr, xFirstChildText->getString());
    uno::Reference<drawing::XShape> xFirstChild(xFirstChildText, uno::UNO_QUERY);
    CPPUNIT_ASSERT(xFirstChild.is());

    {
        uno::Reference<container::XEnumerationAccess> xParasAccess(xFirstChildText, uno::UNO_QUERY);
        uno::Reference<container::XEnumeration> xParas = xParasAccess->createEnumeration();
        uno::Reference<beans::XPropertySet> xPara(xParas->nextElement(), uno::UNO_QUERY);
        // Without the accompanying fix in place, this test would have failed
        // with 'Expected: 0; Actual  : 1270', i.e. there was a large
        // unexpected left margin.
        CPPUNIT_ASSERT_EQUAL(static_cast<sal_Int32>(0),
                             xPara->getPropertyValue(u"ParaLeftMargin"_ustr).get<sal_Int32>());

        uno::Reference<container::XIndexAccess> xRules(
            xPara->getPropertyValue(u"NumberingRules"_ustr), uno::UNO_QUERY);
        comphelper::SequenceAsHashMap aRule(xRules->getByIndex(0));
        CPPUNIT_ASSERT_EQUAL(u"•"_ustr, aRule[u"BulletChar"_ustr].get<OUString>());
    }

    int nFirstChildTop = xFirstChild->getPosition().Y;
    int nFirstChildRight = xFirstChild->getPosition().X + xFirstChild->getSize().Width;

    // First child is below the first parent.
    // Without the accompanying fix in place, this test would have failed with
    // 'Expected less than: 3881, Actual  : 3881', i.e. xFirstChild was not
    // below xFirstParent (a good position is 9081).
    CPPUNIT_ASSERT_LESS(nFirstChildTop, nFirstParentTop);

    // Make sure that we have an arrow shape between the two pairs.
    uno::Reference<beans::XPropertySet> xArrow(xGroup->getShapeByIndex(2));
    CPPUNIT_ASSERT(xArrow.is());
    comphelper::SequenceAsHashMap aCustomShapeGeometry(
        xArrow->getPropertyValue(u"CustomShapeGeometry"_ustr));
    // Without the accompanying fix in place, this test would have failed, i.e.
    // the custom shape lacked a type -> arrow was not visible.
    CPPUNIT_ASSERT(aCustomShapeGeometry[u"Type"_ustr].has<OUString>());
    OUString aType = aCustomShapeGeometry[u"Type"_ustr].get<OUString>();
    CPPUNIT_ASSERT_EQUAL(u"ooxml-rightArrow"_ustr, aType);

    // Make sure that height of the arrow is less than its width.
    uno::Reference<drawing::XShape> xArrowShape(xArrow, uno::UNO_QUERY);
    CPPUNIT_ASSERT(xArrowShape.is());
    awt::Size aArrowSize = xArrowShape->getSize();
    CPPUNIT_ASSERT_LESS(aArrowSize.Width, aArrowSize.Height);

    uno::Reference<drawing::XShapes> xSecondPair(xGroup->getShapeByIndex(3), uno::UNO_QUERY);
    CPPUNIT_ASSERT(xSecondPair.is());
    CPPUNIT_ASSERT_EQUAL(static_cast<sal_Int32>(3), xSecondPair->getCount());
    uno::Reference<text::XText> xSecondParentText(xSecondPair->getShapeByIndex(1), uno::UNO_QUERY);
    CPPUNIT_ASSERT(xSecondParentText.is());
    // Without the accompanying fix in place, this test would have failed with
    // 'Expected: cc; Actual  : c', i.e. non-first runs on data points were ignored.
    CPPUNIT_ASSERT_EQUAL(u"cc"_ustr, xSecondParentText->getString());
    uno::Reference<drawing::XShape> xSecondParent(xSecondParentText, uno::UNO_QUERY);
    CPPUNIT_ASSERT(xSecondParent.is());
    int nSecondParentLeft = xSecondParent->getPosition().X;
    // Without the accompanying fix in place, this test would have failed with
    // 'Expected less than: 12700; Actual  : 18540', i.e. the "b" and "c"
    // shapes overlapped.
    CPPUNIT_ASSERT_LESS(nSecondParentLeft, nFirstChildRight);
}

CPPUNIT_TEST_FIXTURE(SdImportTestSmartArt, testContinuousBlockProcess)
{
    createSdImpressDoc("pptx/smartart-continuous-block-process.pptx");
    uno::Reference<drawing::XShapes> xGroup(getShapeFromPage(0, 0), uno::UNO_QUERY);
    CPPUNIT_ASSERT(xGroup.is());
    // 3 children: diagram background, background arrow, foreground.
    CPPUNIT_ASSERT_EQUAL(static_cast<sal_Int32>(3), xGroup->getCount());

    uno::Reference<drawing::XShapes> xLinear(xGroup->getShapeByIndex(2), uno::UNO_QUERY);
    CPPUNIT_ASSERT(xLinear.is());
    // 3 children: A, B and C.
    CPPUNIT_ASSERT_EQUAL(static_cast<sal_Int32>(3), xLinear->getCount());

    uno::Reference<text::XText> xA(xLinear->getShapeByIndex(0), uno::UNO_QUERY);
    CPPUNIT_ASSERT(xA.is());
    CPPUNIT_ASSERT_EQUAL(u"A"_ustr, xA->getString());
    uno::Reference<drawing::XShape> xAShape(xA, uno::UNO_QUERY);
    CPPUNIT_ASSERT(xAShape.is());
    // Without the accompanying fix in place, this test would have failed: the
    // theoretically correct value is 5462 mm100 (16933 is the total width, and
    // need to divide that to 1, 0.5, 1, 0.5 and 1 units), while the old value
    // was 4703 and the new one is 5461.
    CPPUNIT_ASSERT_GREATER(static_cast<sal_Int32>(5000), xAShape->getSize().Width);
}

CPPUNIT_TEST_FIXTURE(SdImportTestSmartArt, testOrgChart)
{
    // Simple org chart with 1 manager and 1 employee only.
    createSdImpressDoc("pptx/smartart-org-chart.pptx");
    uno::Reference<drawing::XShape> xGroup(getShapeFromPage(0, 0), uno::UNO_QUERY);
    CPPUNIT_ASSERT(xGroup.is());

    uno::Reference<text::XText> xManager(
        getChildShape(getChildShape(getChildShape(xGroup, 1), 0), 0), uno::UNO_QUERY);
    CPPUNIT_ASSERT(xManager.is());
    // Without the accompanying fix in place, this test would have failed: this
    // was just "Manager", and the second paragraph was lost.
    CPPUNIT_ASSERT_EQUAL(u"Manager\nSecond para"_ustr, xManager->getString());

    uno::Reference<container::XEnumerationAccess> xParaEnumAccess(xManager, uno::UNO_QUERY);
    uno::Reference<container::XEnumeration> xParaEnum = xParaEnumAccess->createEnumeration();
    uno::Reference<text::XTextRange> xPara(xParaEnum->nextElement(), uno::UNO_QUERY);
    uno::Reference<container::XEnumerationAccess> xRunEnumAccess(xPara, uno::UNO_QUERY);
    uno::Reference<container::XEnumeration> xRunEnum = xRunEnumAccess->createEnumeration();
    uno::Reference<beans::XPropertySet> xRun(xRunEnum->nextElement(), uno::UNO_QUERY);
    Color nActualColor;
    xRun->getPropertyValue(u"CharColor"_ustr) >>= nActualColor;
    // Without the accompanying fix in place, this test would have failed: the
    // "Manager" font color was black, not white.
    CPPUNIT_ASSERT_EQUAL(COL_WHITE, nActualColor);

    uno::Reference<drawing::XShape> xManagerShape(xManager, uno::UNO_QUERY);
    CPPUNIT_ASSERT(xManagerShape.is());

    awt::Point aManagerPos = xManagerShape->getPosition();
    awt::Size aManagerSize = xManagerShape->getSize();

    // Make sure that the manager has 2 employees.
    uno::Reference<drawing::XShapes> xEmployees(getChildShape(getChildShape(xGroup, 1), 2),
                                                uno::UNO_QUERY);
    CPPUNIT_ASSERT(xEmployees.is());
    // 4 children: connector, 1st employee, connector, 2nd employee.
    CPPUNIT_ASSERT_EQUAL(static_cast<sal_Int32>(4), xEmployees->getCount());

    uno::Reference<text::XText> xEmployee(
        getChildShape(
            getChildShape(getChildShape(getChildShape(getChildShape(xGroup, 1), 2), 1), 0), 0),
        uno::UNO_QUERY);
    CPPUNIT_ASSERT(xEmployee.is());
    CPPUNIT_ASSERT_EQUAL(u"Employee"_ustr, xEmployee->getString());

    uno::Reference<drawing::XShape> xEmployeeShape(xEmployee, uno::UNO_QUERY);
    CPPUNIT_ASSERT(xEmployeeShape.is());

    awt::Point aEmployeePos = xEmployeeShape->getPosition();
    awt::Size aEmployeeSize = xEmployeeShape->getSize();

    // Without the accompanying fix in place, this test would have failed: the
    // two shapes were overlapping, i.e. "manager" was not above "employee".
    CPPUNIT_ASSERT_GREATER(aManagerPos.Y, aEmployeePos.Y);

    // Make sure that the second employee is on the right of the first one.
    // Without the accompanying fix in place, this test would have failed, as
    // the second employee was below the first one.
    uno::Reference<text::XText> xEmployee2(
        getChildShape(
            getChildShape(getChildShape(getChildShape(getChildShape(xGroup, 1), 2), 3), 0), 0),
        uno::UNO_QUERY);
    CPPUNIT_ASSERT(xEmployee2.is());
    CPPUNIT_ASSERT_EQUAL(u"Employee2"_ustr, xEmployee2->getString());

    uno::Reference<drawing::XShape> xEmployee2Shape(xEmployee2, uno::UNO_QUERY);
    CPPUNIT_ASSERT(xEmployee2Shape.is());

    awt::Point aEmployee2Pos = xEmployee2Shape->getPosition();
    //awt::Size aEmployee2Size = xEmployee2Shape->getSize();
    CPPUNIT_ASSERT_GREATER(aEmployeePos.X, aEmployee2Pos.X);

    // the manager stands in the middle above its two employees
    CPPUNIT_ASSERT_DOUBLES_EQUAL(aManagerPos.X + aManagerSize.Width / 2.0,
                                 (aEmployeePos.X + aEmployee2Pos.X + aEmployeeSize.Width) / 2.0,
                                 3.0);

    // Make sure that assistant is above employees.
    uno::Reference<text::XText> xAssistant(
        getChildShape(
            getChildShape(getChildShape(getChildShape(getChildShape(xGroup, 1), 1), 1), 0), 0),
        uno::UNO_QUERY);
    CPPUNIT_ASSERT_EQUAL(u"Assistant"_ustr, xAssistant->getString());

    uno::Reference<drawing::XShape> xAssistantShape(xAssistant, uno::UNO_QUERY);
    CPPUNIT_ASSERT(xAssistantShape.is());

    awt::Point aAssistantPos = xAssistantShape->getPosition();
    // Without the accompanying fix in place, this test would have failed: the
    // assistant shape was below the employee shape.
    CPPUNIT_ASSERT_GREATER(aAssistantPos.Y, aEmployeePos.Y);

    // Make sure the connector of the assistant is above the shape.
    uno::Reference<drawing::XShape> xAssistantConnector
        = getChildShape(getChildShape(getChildShape(xGroup, 1), 1), 0);
    CPPUNIT_ASSERT(xAssistantConnector.is());
    //awt::Point aAssistantConnectorPos = xAssistantConnector->getPosition();
    // This failed, the vertical positions of the connector and the shape of
    // the assistant were the same.
    //CPPUNIT_ASSERT_LESS(aAssistantPos.Y, aAssistantConnectorPos.Y);
    // connectors are hidden as they don't work correctly

    // Make sure the height of xManager and xManager2 is the same.
    uno::Reference<text::XText> xManager2(
        getChildShape(getChildShape(getChildShape(xGroup, 2), 0), 0), uno::UNO_QUERY);
    CPPUNIT_ASSERT(xManager2.is());
    CPPUNIT_ASSERT_EQUAL(u"Manager2"_ustr, xManager2->getString());

    uno::Reference<drawing::XShape> xManager2Shape(xManager2, uno::UNO_QUERY);
    CPPUNIT_ASSERT(xManager2Shape.is());

    awt::Size aManager2Size = xManager2Shape->getSize();
    // Without the accompanying fix in place, this test would have failed:
    // xManager2's height was 3 times larger than xManager's height.
    CPPUNIT_ASSERT_EQUAL(aManagerSize.Height, aManager2Size.Height);

    // Make sure the employee nodes use the free space on the right, since
    // manager2 has no assistants / employees.
    //CPPUNIT_ASSERT_GREATER(aManagerSize.Width, aEmployeeSize.Width + aEmployee2Size.Width);
    // currently disabled as causes problems in complex charts

    // Without the accompanying fix in place, this test would have failed: an
    // employee was exactly the third of the total height, without any spacing.
    CPPUNIT_ASSERT_LESS(xGroup->getSize().Height / 3, aEmployeeSize.Height);
}

CPPUNIT_TEST_FIXTURE(SdImportTestSmartArt, testCycleMatrix)
{
    createSdImpressDoc("pptx/smartart-cycle-matrix.pptx");
    uno::Reference<drawing::XShape> xGroup(getShapeFromPage(0, 0), uno::UNO_QUERY);
    CPPUNIT_ASSERT(xGroup.is());

    // Without the accompanying fix in place, this test would have failed: the height was 12162,
    // which is not the mm100 equivalent of the 4064000 EMU in the input file.
    CPPUNIT_ASSERT_EQUAL(static_cast<sal_Int32>(11288), xGroup->getSize().Height);

    uno::Reference<text::XText> xA1(getChildShape(getChildShape(xGroup, 2), 0), uno::UNO_QUERY);
    CPPUNIT_ASSERT(xA1.is());
    CPPUNIT_ASSERT_EQUAL(u"A1"_ustr, xA1->getString());

    // Test fill color of B1, should be orange.
    uno::Reference<text::XText> xB1(getChildShape(getChildShape(xGroup, 2), 1), uno::UNO_QUERY);
    CPPUNIT_ASSERT(xB1.is());
    CPPUNIT_ASSERT_EQUAL(u"B1"_ustr, xB1->getString());

    uno::Reference<beans::XPropertySet> xB1Props(xB1, uno::UNO_QUERY);
    CPPUNIT_ASSERT(xB1Props.is());
    Color nFillColor;
    xB1Props->getPropertyValue(u"FillColor"_ustr) >>= nFillColor;
    // Without the accompanying fix in place, this test would have failed: the background color was
    // 0x4f81bd, i.e. blue, not orange.
    CPPUNIT_ASSERT_EQUAL(Color(0xf79646), nFillColor);

    // Without the accompanying fix in place, this test would have failed: the
    // content of the "A2" shape was lost.
    uno::Reference<text::XText> xA2(getChildShape(getChildShape(getChildShape(xGroup, 1), 0), 1),
                                    uno::UNO_QUERY);
    CPPUNIT_ASSERT(xA2.is());
    CPPUNIT_ASSERT_EQUAL(u"A2"_ustr, xA2->getString());

    // Test that the layout of shapes is like this:
    // A2 B2
    // D2 C2

    uno::Reference<drawing::XShape> xA2Shape(xA2, uno::UNO_QUERY);
    CPPUNIT_ASSERT(xA2Shape.is());

    uno::Reference<text::XText> xB2(getChildShape(getChildShape(getChildShape(xGroup, 1), 1), 1),
                                    uno::UNO_QUERY);
    CPPUNIT_ASSERT(xB2.is());
    CPPUNIT_ASSERT_EQUAL(u"B2"_ustr, xB2->getString());
    uno::Reference<drawing::XShape> xB2Shape(xB2, uno::UNO_QUERY);
    CPPUNIT_ASSERT(xB2Shape.is());

    // Test line color of B2, should be orange.
    uno::Reference<beans::XPropertySet> xB2Props(xB2, uno::UNO_QUERY);
    CPPUNIT_ASSERT(xB2Props.is());
    Color nLineColor = 0;
    xB2Props->getPropertyValue(u"LineColor"_ustr) >>= nLineColor;
    CPPUNIT_ASSERT_EQUAL(Color(0xf79646), nLineColor);

    uno::Reference<text::XText> xC2(getChildShape(getChildShape(getChildShape(xGroup, 1), 2), 1),
                                    uno::UNO_QUERY);
    CPPUNIT_ASSERT(xC2.is());
    // Without the accompanying fix in place, this test would have failed, i.e. the order of the
    // lines in the shape were wrong: C2-1\nC2-4\nC2-3\nC2-2.
    CPPUNIT_ASSERT_EQUAL(u"C2-1\nC2-2\nC2-3\nC2-4"_ustr, xC2->getString());
    uno::Reference<drawing::XShape> xC2Shape(xC2, uno::UNO_QUERY);
    CPPUNIT_ASSERT(xC2Shape.is());

    uno::Reference<text::XText> xD2(getChildShape(getChildShape(getChildShape(xGroup, 1), 3), 1),
                                    uno::UNO_QUERY);
    CPPUNIT_ASSERT(xD2.is());
    CPPUNIT_ASSERT_EQUAL(u"D2"_ustr, xD2->getString());
    uno::Reference<drawing::XShape> xD2Shape(xD2, uno::UNO_QUERY);
    CPPUNIT_ASSERT(xD2Shape.is());

    // Without the accompanying fix in place, this test would have failed, i.e.
    // the A2 and B2 shapes had the same horizontal position, while B2 should
    // be on the right of A2.
    CPPUNIT_ASSERT_GREATER(xA2Shape->getPosition().X, xB2Shape->getPosition().X);
    CPPUNIT_ASSERT_EQUAL(xA2Shape->getPosition().Y, xB2Shape->getPosition().Y);
    CPPUNIT_ASSERT_GREATER(xA2Shape->getPosition().X, xC2Shape->getPosition().X);
    CPPUNIT_ASSERT_GREATER(xA2Shape->getPosition().Y, xC2Shape->getPosition().Y);
    CPPUNIT_ASSERT_EQUAL(xA2Shape->getPosition().X, xD2Shape->getPosition().X);
    CPPUNIT_ASSERT_GREATER(xA2Shape->getPosition().Y, xD2Shape->getPosition().Y);

    // Without the accompanying fix in place, this test would have failed: width was expected to be
    // 4887, was actually 7331.
    uno::Reference<drawing::XShape> xA1Shape(xA1, uno::UNO_QUERY);
    CPPUNIT_ASSERT(xA1Shape.is());
    CPPUNIT_ASSERT_EQUAL(xA1Shape->getSize().Height, xA1Shape->getSize().Width);
}

CPPUNIT_TEST_FIXTURE(SdImportTestSmartArt, testPictureStrip)
{
    createSdImpressDoc("pptx/smartart-picture-strip.pptx");
    uno::Reference<drawing::XShape> xGroup(getShapeFromPage(0, 0), uno::UNO_QUERY);
    CPPUNIT_ASSERT(xGroup.is());

    uno::Reference<beans::XPropertySet> xFirstImage(getChildShape(getChildShape(xGroup, 1), 1));
    CPPUNIT_ASSERT(xFirstImage.is());
    drawing::FillStyle eFillStyle = drawing::FillStyle_NONE;
    xFirstImage->getPropertyValue(u"FillStyle"_ustr) >>= eFillStyle;
    // Without the accompanying fix in place, this test would have failed: fill style was solid, not
    // bitmap.
    CPPUNIT_ASSERT_EQUAL(drawing::FillStyle_BITMAP, eFillStyle);

    uno::Reference<graphic::XGraphic> xGraphic;
    xFirstImage->getPropertyValue(u"FillBitmap"_ustr) >>= xGraphic;
    Graphic aFirstGraphic(xGraphic);

    uno::Reference<beans::XPropertySet> xSecondImage(getChildShape(getChildShape(xGroup, 2), 1));
    CPPUNIT_ASSERT(xSecondImage.is());
    eFillStyle = drawing::FillStyle_NONE;
    xSecondImage->getPropertyValue(u"FillStyle"_ustr) >>= eFillStyle;
    CPPUNIT_ASSERT_EQUAL(drawing::FillStyle_BITMAP, eFillStyle);

    xSecondImage->getPropertyValue(u"FillBitmap"_ustr) >>= xGraphic;
    Graphic aSecondGraphic(xGraphic);
    // Without the accompanying fix in place, this test would have failed: both xFirstImage and
    // xSecondImage had the bitmap fill from the second shape.
    CPPUNIT_ASSERT(aFirstGraphic.GetChecksum() != aSecondGraphic.GetChecksum());

    // Test that the 3 images are in a single column, in 3 rows.
    uno::Reference<drawing::XShape> xFirstImageShape(xFirstImage, uno::UNO_QUERY);
    CPPUNIT_ASSERT(xFirstImage.is());
    uno::Reference<drawing::XShape> xSecondImageShape(xSecondImage, uno::UNO_QUERY);
    CPPUNIT_ASSERT(xSecondImage.is());
    uno::Reference<drawing::XShape> xThirdImageShape = getChildShape(getChildShape(xGroup, 3), 1);
    CPPUNIT_ASSERT(xThirdImageShape.is());
    // Without the accompanying fix in place, this test would have failed: the first and the second
    // image were in the same row.
    CPPUNIT_ASSERT_EQUAL(xFirstImageShape->getPosition().X, xSecondImageShape->getPosition().X);
    CPPUNIT_ASSERT_EQUAL(xSecondImageShape->getPosition().X, xThirdImageShape->getPosition().X);
    CPPUNIT_ASSERT_GREATER(xFirstImageShape->getPosition().Y, xSecondImageShape->getPosition().Y);
    CPPUNIT_ASSERT_GREATER(xSecondImageShape->getPosition().Y, xThirdImageShape->getPosition().Y);

    // Make sure that the title shape doesn't overlap with the diagram.
    // Note that real "no overlap" is asserted here, though in fact what we want is a less strict
    // condition: that no text part of the title shape and the diagram overlaps.
    uno::Reference<drawing::XShape> xTitle(getShapeFromPage(1, 0), uno::UNO_QUERY);
    CPPUNIT_ASSERT(xTitle.is());
    // Without the accompanying fix in place, this test would have failed with 'Expected greater
    // than: 2873; Actual  : 2320', i.e. the title shape and the diagram overlapped.
    uno::Reference<drawing::XShape> xFirstPair = getChildShape(xGroup, 1);
    CPPUNIT_ASSERT_GREATER(xTitle->getPosition().Y + xTitle->getSize().Height - 1069,
                           xFirstPair->getPosition().Y);

    // Make sure that left margin is 60% of width (if you count width in points and margin in mms).
    uno::Reference<beans::XPropertySet> xFirstText(getChildShape(getChildShape(xGroup, 1), 0));
    CPPUNIT_ASSERT(xFirstText.is());
    sal_Int32 nTextLeftDistance = 0;
    xFirstText->getPropertyValue(u"TextLeftDistance"_ustr) >>= nTextLeftDistance;
    uno::Reference<drawing::XShape> xFirstTextShape(xFirstText, uno::UNO_QUERY);
    CPPUNIT_ASSERT(xFirstTextShape.is());
    sal_Int32 nWidth = xFirstTextShape->getSize().Width;
    double fFactor = oox::drawingml::convertPointToMms(0.6);
    // Without the accompanying fix in place, this test would have failed with 'Expected: 3440,
    // Actual  : 263', i.e. the left margin was too small. The width and the margin round to
    // hundredths of a millimetre each on its own, so they may be one apart.
    CPPUNIT_ASSERT_DOUBLES_EQUAL(nWidth * fFactor, double(nTextLeftDistance), 1.0);

    // Make sure that aspect ratio is not ignored, i.e. width is not larger than height 3 times.
    awt::Size aFirstPairSize = xFirstPair->getSize();
    // Without the accompanying fix in place, this test would have failed: bad width was 16932, good
    // width is 12540. The width and the height round to hundredths of a millimetre each on its
    // own, so the width may be a hundredth over and three times the height three under.
    CPPUNIT_ASSERT_LESSEQUAL(aFirstPairSize.Height * 3 + 4, aFirstPairSize.Width);
}

CPPUNIT_TEST_FIXTURE(SdImportTestSmartArt, testInteropGrabBag)
{
    createSdImpressDoc("pptx/smartart-interopgrabbag.pptx");
    uno::Reference<drawing::XShape> xGroup(getShapeFromPage(0, 0), uno::UNO_QUERY);
    CPPUNIT_ASSERT(xGroup.is());

    SdrObject* pObj = SdrObject::getSdrObjectFromXShape(xGroup);
    CPPUNIT_ASSERT(nullptr != pObj);
    CPPUNIT_ASSERT(pObj->isDiagram());

    const std::shared_ptr<svx::diagram::DiagramHelper_svx>& rIDiagramHelper(
        pObj->getDiagramHelper());
    CPPUNIT_ASSERT(rIDiagramHelper);

    CPPUNIT_ASSERT(rIDiagramHelper->getOOXDomValue(svx::diagram::DomMapFlag::OOXData).hasValue());
    CPPUNIT_ASSERT(rIDiagramHelper->getOOXDomValue(svx::diagram::DomMapFlag::OOXLayout).hasValue());
    CPPUNIT_ASSERT(rIDiagramHelper->getOOXDomValue(svx::diagram::DomMapFlag::OOXStyle).hasValue());
    CPPUNIT_ASSERT(rIDiagramHelper->getOOXDomValue(svx::diagram::DomMapFlag::OOXColor).hasValue());
    CPPUNIT_ASSERT(
        rIDiagramHelper->getOOXDomValue(svx::diagram::DomMapFlag::OOXDrawing).hasValue());
}

CPPUNIT_TEST_FIXTURE(SdImportTestSmartArt, testBackground)
{
    createSdImpressDoc("pptx/smartart-background.pptx");
    uno::Reference<drawing::XShapes> xGroup(getShapeFromPage(0, 0), uno::UNO_QUERY);
    CPPUNIT_ASSERT(xGroup.is());

    // background should fill whole diagram
    uno::Reference<drawing::XShape> xShapeGroup(xGroup, uno::UNO_QUERY);
    uno::Reference<drawing::XShape> xShape(xGroup->getShapeByIndex(0));
    CPPUNIT_ASSERT_EQUAL(xShape->getPosition().X, xShapeGroup->getPosition().X);
    CPPUNIT_ASSERT_EQUAL(xShape->getPosition().Y, xShapeGroup->getPosition().Y);
    CPPUNIT_ASSERT_EQUAL(xShape->getSize().Width, xShapeGroup->getSize().Width);
    CPPUNIT_ASSERT_EQUAL(xShape->getSize().Height, xShapeGroup->getSize().Height);

    uno::Reference<beans::XPropertySet> xPropertySet(xShape, uno::UNO_QUERY_THROW);
    drawing::FillStyle eFillStyle = drawing::FillStyle_NONE;
    xPropertySet->getPropertyValue(u"FillStyle"_ustr) >>= eFillStyle;
    CPPUNIT_ASSERT_EQUAL(drawing::FillStyle_SOLID, eFillStyle);

    Color nFillColor;
    xPropertySet->getPropertyValue(u"FillColor"_ustr) >>= nFillColor;
    CPPUNIT_ASSERT_EQUAL(Color(0x339933), nFillColor);

    bool bMoveProtect = false;
    xPropertySet->getPropertyValue(u"MoveProtect"_ustr) >>= bMoveProtect;
    CPPUNIT_ASSERT_EQUAL(true, bMoveProtect);

    bool bSizeProtect = false;
    xPropertySet->getPropertyValue(u"SizeProtect"_ustr) >>= bSizeProtect;
    CPPUNIT_ASSERT_EQUAL(true, bSizeProtect);
}

CPPUNIT_TEST_FIXTURE(SdImportTestSmartArt, testBackgroundDrawingmlFallback)
{
    // same as testBackground, but test file contains drawingML fallback

    createSdImpressDoc("pptx/smartart-background-drawingml-fallback.pptx");
    uno::Reference<drawing::XShapes> xGroup(getShapeFromPage(0, 0), uno::UNO_QUERY);
    CPPUNIT_ASSERT(xGroup.is());

    // background should fill whole diagram
    uno::Reference<drawing::XShape> xShapeGroup(xGroup, uno::UNO_QUERY);
    uno::Reference<drawing::XShape> xShape(xGroup->getShapeByIndex(0));
    CPPUNIT_ASSERT_EQUAL(xShape->getPosition().X, xShapeGroup->getPosition().X);
    CPPUNIT_ASSERT_EQUAL(xShape->getPosition().Y, xShapeGroup->getPosition().Y);
    CPPUNIT_ASSERT_EQUAL(xShape->getSize().Width, xShapeGroup->getSize().Width);
    CPPUNIT_ASSERT_EQUAL(xShape->getSize().Height, xShapeGroup->getSize().Height);

    uno::Reference<beans::XPropertySet> xPropertySet(xShape, uno::UNO_QUERY_THROW);
    drawing::FillStyle eFillStyle = drawing::FillStyle_NONE;
    xPropertySet->getPropertyValue(u"FillStyle"_ustr) >>= eFillStyle;
    CPPUNIT_ASSERT_EQUAL(drawing::FillStyle_SOLID, eFillStyle);

    Color nFillColor;
    xPropertySet->getPropertyValue(u"FillColor"_ustr) >>= nFillColor;
    CPPUNIT_ASSERT_EQUAL(Color(0x339933), nFillColor);

    bool bMoveProtect = false;
    xPropertySet->getPropertyValue(u"MoveProtect"_ustr) >>= bMoveProtect;
    CPPUNIT_ASSERT_EQUAL(true, bMoveProtect);

    bool bSizeProtect = false;
    xPropertySet->getPropertyValue(u"SizeProtect"_ustr) >>= bSizeProtect;
    CPPUNIT_ASSERT_EQUAL(true, bSizeProtect);
}

CPPUNIT_TEST_FIXTURE(SdImportTestSmartArt, testCenterCycle)
{
    createSdImpressDoc("pptx/smartart-center-cycle.pptx");
    uno::Reference<drawing::XShapes> xGroup(getShapeFromPage(0, 0), uno::UNO_QUERY);
    CPPUNIT_ASSERT(xGroup.is());

    uno::Reference<drawing::XShapes> xGroupNested(xGroup->getShapeByIndex(1), uno::UNO_QUERY);
    CPPUNIT_ASSERT(xGroupNested.is());

    uno::Reference<drawing::XShape> xShapeCenter(xGroupNested->getShapeByIndex(0));
    uno::Reference<drawing::XShape> xShapeA(xGroupNested->getShapeByIndex(1));
    uno::Reference<drawing::XShape> xShapeB(xGroupNested->getShapeByIndex(2));
    uno::Reference<drawing::XShape> xShapeC(xGroupNested->getShapeByIndex(3));

    uno::Reference<text::XText> xTextCenter(xShapeCenter, uno::UNO_QUERY);
    CPPUNIT_ASSERT(xTextCenter.is());
    CPPUNIT_ASSERT_EQUAL(u"center"_ustr, xTextCenter->getString());

    CPPUNIT_ASSERT_LESS(xShapeCenter->getPosition().Y, xShapeA->getPosition().Y);
    CPPUNIT_ASSERT_GREATER(xShapeCenter->getPosition().X, xShapeB->getPosition().X);
    CPPUNIT_ASSERT_GREATER(xShapeCenter->getPosition().Y, xShapeB->getPosition().Y);
    CPPUNIT_ASSERT_LESS(xShapeCenter->getPosition().X, xShapeC->getPosition().X);
    CPPUNIT_ASSERT_GREATER(xShapeCenter->getPosition().Y, xShapeC->getPosition().Y);
}

CPPUNIT_TEST_FIXTURE(SdImportTestSmartArt, testFontSize)
{
    createSdImpressDoc("pptx/smartart-font-size.pptx");

    uno::Reference<drawing::XShapes> xGroup1(getShapeFromPage(0, 0), uno::UNO_QUERY);
    uno::Reference<beans::XPropertySet> xShape1(xGroup1->getShapeByIndex(1));
    uno::Reference<text::XTextRange> xParagraph1(getParagraphFromShape(0, xShape1));
    uno::Reference<text::XTextRange> xRun1(getRunFromParagraph(0, xParagraph1));
    uno::Reference<beans::XPropertySet> xPropSet1(xRun1, uno::UNO_QUERY);
    double fFontSize1 = xPropSet1->getPropertyValue(u"CharHeight"_ustr).get<double>();
    CPPUNIT_ASSERT_DOUBLES_EQUAL(65.0, fFontSize1, 0.01);

    uno::Reference<drawing::XShapes> xGroup2(getShapeFromPage(1, 0), uno::UNO_QUERY);
    uno::Reference<beans::XPropertySet> xShape2(xGroup2->getShapeByIndex(1));
    uno::Reference<text::XTextRange> xParagraph2(getParagraphFromShape(0, xShape2));
    uno::Reference<text::XTextRange> xRun2(getRunFromParagraph(0, xParagraph2));
    uno::Reference<beans::XPropertySet> xPropSet2(xRun2, uno::UNO_QUERY);
    double fFontSize2 = xPropSet2->getPropertyValue(u"CharHeight"_ustr).get<double>();
    CPPUNIT_ASSERT_EQUAL(32.0, fFontSize2);

    uno::Reference<drawing::XShapes> xGroup3(getShapeFromPage(2, 0), uno::UNO_QUERY);
    uno::Reference<beans::XPropertySet> xShape3(xGroup3->getShapeByIndex(1));
    drawing::TextFitToSizeType eTextFitToSize = drawing::TextFitToSizeType_NONE;
    xShape3->getPropertyValue(u"TextFitToSize"_ustr) >>= eTextFitToSize;
    CPPUNIT_ASSERT_EQUAL(drawing::TextFitToSizeType_AUTOFIT, eTextFitToSize);
}

CPPUNIT_TEST_FIXTURE(SdImportTestSmartArt, testVerticalBlockList)
{
    createSdImpressDoc("pptx/smartart-vertical-block-list.pptx");
    uno::Reference<drawing::XShapes> xGroup(getShapeFromPage(0, 0), uno::UNO_QUERY);
    CPPUNIT_ASSERT(xGroup.is());

    uno::Reference<drawing::XShapes> xGroup1(xGroup->getShapeByIndex(1), uno::UNO_QUERY);
    CPPUNIT_ASSERT_EQUAL(static_cast<sal_Int32>(2), xGroup1->getCount());
    uno::Reference<drawing::XShape> xShapeA(xGroup1->getShapeByIndex(1));
    uno::Reference<drawing::XShape> xShapeBC(xGroup1->getShapeByIndex(0));
    uno::Reference<text::XText> xTextA(xShapeA, uno::UNO_QUERY);
    uno::Reference<text::XText> xTextBC(xShapeBC, uno::UNO_QUERY);
    CPPUNIT_ASSERT_EQUAL(u"a"_ustr, xTextA->getString());
    CPPUNIT_ASSERT_EQUAL(u"b\nc"_ustr, xTextBC->getString());

    uno::Reference<beans::XPropertySet> xPropSetBC(xShapeBC);
    CPPUNIT_ASSERT_EQUAL(sal_Int32(27000),
                         xPropSetBC->getPropertyValue(u"RotateAngle"_ustr).get<sal_Int32>());

    // BC shape is rotated 90*, so width and height is swapped
    CPPUNIT_ASSERT_GREATER(xShapeA->getSize().Width, xShapeBC->getSize().Height);
    CPPUNIT_ASSERT_LESS(xShapeA->getSize().Height, xShapeBC->getSize().Width);
    CPPUNIT_ASSERT_GREATER(xShapeA->getPosition().X, xShapeBC->getPosition().X);
    CPPUNIT_ASSERT_GREATER(xShapeA->getPosition().Y, xShapeBC->getPosition().Y);

    uno::Reference<drawing::XShapes> xGroup3(xGroup->getShapeByIndex(3), uno::UNO_QUERY);
    CPPUNIT_ASSERT_EQUAL(static_cast<sal_Int32>(1), xGroup3->getCount());
    uno::Reference<drawing::XShape> xShapeEmpty(xGroup3->getShapeByIndex(0));
    uno::Reference<text::XText> xTextEmpty(xShapeEmpty, uno::UNO_QUERY);
    CPPUNIT_ASSERT_EQUAL(u"empty"_ustr, xTextEmpty->getString());

    CPPUNIT_ASSERT_EQUAL(xShapeA->getSize().Width, xShapeEmpty->getSize().Width);
    CPPUNIT_ASSERT_EQUAL(xShapeA->getSize().Height, xShapeEmpty->getSize().Height);
    CPPUNIT_ASSERT_EQUAL(xShapeA->getPosition().X, xShapeEmpty->getPosition().X);
    CPPUNIT_ASSERT_GREATER(xShapeA->getPosition().Y + 2 * xShapeA->getSize().Height,
                           xShapeEmpty->getPosition().Y);

    uno::Reference<drawing::XShape> xGroupShape(xGroup, uno::UNO_QUERY);
    CPPUNIT_ASSERT_EQUAL(xGroupShape->getPosition().Y + xGroupShape->getSize().Height,
                         xShapeEmpty->getPosition().Y + xShapeEmpty->getSize().Height);
}

CPPUNIT_TEST_FIXTURE(SdImportTestSmartArt, testMissingBulletAndIndent)
{
    createSdImpressDoc("pptx/smartart-missing-bullet.pptx");
    uno::Reference<drawing::XShapes> xGroup(getShapeFromPage(0, 0), uno::UNO_QUERY);
    uno::Reference<drawing::XShapes> xGroup1(xGroup->getShapeByIndex(2), uno::UNO_QUERY);
    uno::Reference<drawing::XShapes> xGroup2(xGroup1->getShapeByIndex(0), uno::UNO_QUERY);
    uno::Reference<text::XText> xText(xGroup2->getShapeByIndex(0), uno::UNO_QUERY);
    CPPUNIT_ASSERT(xText.is());

    uno::Reference<container::XEnumerationAccess> xParasAccess(xText, uno::UNO_QUERY);
    uno::Reference<container::XEnumeration> xParas = xParasAccess->createEnumeration();
    xParas->nextElement(); // skip parent

    uno::Reference<beans::XPropertySet> xPara1(xParas->nextElement(), uno::UNO_QUERY);
    CPPUNIT_ASSERT(xPara1.is());

    sal_Int16 nNumberingLevel = -1;
    xPara1->getPropertyValue(u"NumberingLevel"_ustr) >>= nNumberingLevel;
    CPPUNIT_ASSERT_EQUAL(sal_Int16(1), nNumberingLevel);

    uno::Reference<container::XIndexAccess> xNumRule;
    xPara1->getPropertyValue(u"NumberingRules"_ustr) >>= xNumRule;
    cpo::uno::Sequence<beans::PropertyValue> aBulletProps;
    xNumRule->getByIndex(1) >>= aBulletProps;

    for (beans::PropertyValue const& rProp : aBulletProps)
    {
        if (rProp.Name == "LeftMargin")
            CPPUNIT_ASSERT_EQUAL(sal_Int32(309), rProp.Value.get<sal_Int32>());
    }
}

CPPUNIT_TEST_FIXTURE(SdImportTestSmartArt, testBulletList)
{
    createSdImpressDoc("pptx/smartart-bullet-list.pptx");
    uno::Reference<drawing::XShapes> xGroup(getShapeFromPage(0, 0), uno::UNO_QUERY);
    CPPUNIT_ASSERT(xGroup.is());

    uno::Reference<text::XText> xText(xGroup->getShapeByIndex(1), uno::UNO_QUERY);
    uno::Reference<container::XEnumerationAccess> xParasAccess(xText, uno::UNO_QUERY);
    uno::Reference<container::XEnumeration> xParas = xParasAccess->createEnumeration();
    xParas->nextElement(); // skip parent

    // child levels should have bullets
    uno::Reference<beans::XPropertySet> xPara1(xParas->nextElement(), uno::UNO_QUERY);
    uno::Reference<container::XIndexAccess> xRules1(
        xPara1->getPropertyValue(u"NumberingRules"_ustr), uno::UNO_QUERY);
    comphelper::SequenceAsHashMap aRule1(xRules1->getByIndex(1));
    CPPUNIT_ASSERT_EQUAL(u"•"_ustr, aRule1[u"BulletChar"_ustr].get<OUString>());

    uno::Reference<beans::XPropertySet> xPara2(xParas->nextElement(), uno::UNO_QUERY);
    uno::Reference<container::XIndexAccess> xRules2(
        xPara2->getPropertyValue(u"NumberingRules"_ustr), uno::UNO_QUERY);
    comphelper::SequenceAsHashMap aRule2(xRules2->getByIndex(2));
    CPPUNIT_ASSERT_EQUAL(u"•"_ustr, aRule2[u"BulletChar"_ustr].get<OUString>());
}

CPPUNIT_TEST_FIXTURE(SdImportTestSmartArt, testRecursion)
{
    createSdImpressDoc("pptx/smartart-recursion.pptx");

    uno::Reference<drawing::XShapes> xGroup(getShapeFromPage(0, 0), uno::UNO_QUERY);
    uno::Reference<drawing::XShapes> xGroup1(xGroup->getShapeByIndex(1), uno::UNO_QUERY);

    uno::Reference<drawing::XShapes> xGroupA(xGroup1->getShapeByIndex(0), uno::UNO_QUERY);
    uno::Reference<text::XText> xTextA(xGroupA->getShapeByIndex(0), uno::UNO_QUERY);
    CPPUNIT_ASSERT_EQUAL(u"A"_ustr, xTextA->getString());

    uno::Reference<drawing::XShapes> xGroupB(xGroup1->getShapeByIndex(1), uno::UNO_QUERY);
    // a connector before each of them, B1 with children, B2 with children
    CPPUNIT_ASSERT_EQUAL(static_cast<sal_Int32>(4), xGroupB->getCount());

    uno::Reference<drawing::XShapes> xGroupB1(xGroupB->getShapeByIndex(1), uno::UNO_QUERY);

    uno::Reference<drawing::XShapes> xGroupB1a(xGroupB1->getShapeByIndex(0), uno::UNO_QUERY);
    uno::Reference<text::XText> xTextB1(xGroupB1a->getShapeByIndex(0), uno::UNO_QUERY);
    CPPUNIT_ASSERT_EQUAL(u"B1"_ustr, xTextB1->getString());

    uno::Reference<drawing::XShape> xGroupC12(xGroupB1->getShapeByIndex(1));
    uno::Reference<text::XText> xTextC1(
        getChildShape(getChildShape(getChildShape(xGroupC12, 1), 0), 0), uno::UNO_QUERY);
    CPPUNIT_ASSERT_EQUAL(u"C1"_ustr, xTextC1->getString());
    uno::Reference<text::XText> xTextC2(
        getChildShape(getChildShape(getChildShape(xGroupC12, 3), 0), 0), uno::UNO_QUERY);
    CPPUNIT_ASSERT_EQUAL(u"C2"_ustr, xTextC2->getString());

    uno::Reference<drawing::XShapes> xGroupB2(xGroupB->getShapeByIndex(3), uno::UNO_QUERY);

    uno::Reference<drawing::XShapes> xGroupB2a(xGroupB2->getShapeByIndex(0), uno::UNO_QUERY);
    uno::Reference<text::XText> xTextB2(xGroupB2a->getShapeByIndex(0), uno::UNO_QUERY);
    CPPUNIT_ASSERT_EQUAL(u"B2"_ustr, xTextB2->getString());

    uno::Reference<drawing::XShape> xGroupC3(xGroupB2->getShapeByIndex(1));
    uno::Reference<text::XText> xTextC3(
        getChildShape(getChildShape(getChildShape(xGroupC3, 1), 0), 0), uno::UNO_QUERY);
    CPPUNIT_ASSERT_EQUAL(u"C3"_ustr, xTextC3->getString());
}

CPPUNIT_TEST_FIXTURE(SdImportTestSmartArt, testDataFollow)
{
    // checks if data nodes are followed correctly
    // different variables are set for two presentation points with the same name
    // they should be layouted differently - one horizontally and one vertically

    createSdImpressDoc("pptx/smartart-data-follow.pptx");

    uno::Reference<drawing::XShapes> xGroup(getShapeFromPage(0, 0), uno::UNO_QUERY);

    uno::Reference<drawing::XShapes> xGroupLeft(xGroup->getShapeByIndex(1), uno::UNO_QUERY);
    uno::Reference<drawing::XShape> xGroupB(xGroupLeft->getShapeByIndex(1));
    uno::Reference<drawing::XShape> xShapeB1
        = getChildShape(getChildShape(getChildShape(xGroupB, 1), 0), 0);
    uno::Reference<text::XText> xTextB1(xShapeB1, uno::UNO_QUERY);
    CPPUNIT_ASSERT_EQUAL(u"B1"_ustr, xTextB1->getString());
    uno::Reference<drawing::XShape> xShapeB2
        = getChildShape(getChildShape(getChildShape(xGroupB, 3), 0), 0);
    uno::Reference<text::XText> xTextB2(xShapeB2, uno::UNO_QUERY);
    CPPUNIT_ASSERT_EQUAL(u"B2"_ustr, xTextB2->getString());

    CPPUNIT_ASSERT_EQUAL(xShapeB1->getPosition().Y, xShapeB2->getPosition().Y);
    CPPUNIT_ASSERT_GREATEREQUAL(xShapeB1->getPosition().X + xShapeB1->getSize().Width,
                                xShapeB2->getPosition().X);

    uno::Reference<drawing::XShapes> xGroupRight(xGroup->getShapeByIndex(2), uno::UNO_QUERY);
    uno::Reference<drawing::XShape> xGroupC(xGroupRight->getShapeByIndex(1));
    uno::Reference<drawing::XShape> xShapeC1
        = getChildShape(getChildShape(getChildShape(xGroupC, 1), 0), 0);
    uno::Reference<text::XText> xTextC1(xShapeC1, uno::UNO_QUERY);
    CPPUNIT_ASSERT_EQUAL(u"C1"_ustr, xTextC1->getString());
    uno::Reference<drawing::XShape> xShapeC2
        = getChildShape(getChildShape(getChildShape(xGroupC, 3), 0), 0);
    uno::Reference<text::XText> xTextC2(xShapeC2, uno::UNO_QUERY);
    CPPUNIT_ASSERT_EQUAL(u"C2"_ustr, xTextC2->getString());

    CPPUNIT_ASSERT_EQUAL(xShapeC1->getPosition().X, xShapeC2->getPosition().X);
    CPPUNIT_ASSERT_GREATEREQUAL(xShapeC1->getPosition().Y + xShapeC1->getSize().Height,
                                xShapeC2->getPosition().Y);
}

CPPUNIT_TEST_FIXTURE(SdImportTestSmartArt, testOrgChart2)
{
    createSdImpressDoc("pptx/smartart-org-chart2.pptx");
    uno::Reference<drawing::XShape> xGroup(getShapeFromPage(0, 0), uno::UNO_QUERY);

    uno::Reference<drawing::XShape> xShapeC1 = findChildShapeByText(xGroup, u"C1"_ustr);
    uno::Reference<drawing::XShape> xShapeC2 = findChildShapeByText(xGroup, u"C2"_ustr);
    uno::Reference<drawing::XShape> xShapeC3 = findChildShapeByText(xGroup, u"C3"_ustr);
    uno::Reference<drawing::XShape> xShapeC4 = findChildShapeByText(xGroup, u"C4"_ustr);
    uno::Reference<drawing::XShape> xShapeD1 = findChildShapeByText(xGroup, u"D1"_ustr);
    uno::Reference<drawing::XShape> xShapeD2 = findChildShapeByText(xGroup, u"D2"_ustr);

    CPPUNIT_ASSERT(xShapeC1.is());
    CPPUNIT_ASSERT(xShapeC2.is());
    CPPUNIT_ASSERT(xShapeC3.is());
    CPPUNIT_ASSERT(xShapeC4.is());
    CPPUNIT_ASSERT(xShapeD1.is());
    CPPUNIT_ASSERT(xShapeD2.is());

    CPPUNIT_ASSERT_EQUAL(xShapeC1->getPosition().Y, xShapeC2->getPosition().Y);
    CPPUNIT_ASSERT_GREATEREQUAL(xShapeC1->getPosition().X + xShapeC1->getSize().Width,
                                xShapeC2->getPosition().X);

    CPPUNIT_ASSERT_EQUAL(xShapeC3->getPosition().X, xShapeC4->getPosition().X);
    CPPUNIT_ASSERT_GREATEREQUAL(xShapeC3->getPosition().Y + xShapeC3->getSize().Height,
                                xShapeC4->getPosition().Y);

    CPPUNIT_ASSERT_EQUAL(xShapeD1->getPosition().X, xShapeD2->getPosition().X);
    CPPUNIT_ASSERT_GREATEREQUAL(xShapeD1->getPosition().Y + xShapeD1->getSize().Height,
                                xShapeD2->getPosition().Y);

    CPPUNIT_ASSERT_GREATEREQUAL(xShapeC2->getPosition().X, xShapeD1->getPosition().X);
    CPPUNIT_ASSERT_GREATEREQUAL(xShapeC2->getPosition().Y + xShapeC2->getSize().Height,
                                xShapeD1->getPosition().Y);

    CPPUNIT_ASSERT_GREATEREQUAL(xShapeD1->getPosition().X + xShapeD1->getSize().Width,
                                xShapeC4->getPosition().X);
}

CPPUNIT_TEST_FIXTURE(SdImportTestSmartArt, testTdf131553)
{
    createSdImpressDoc("pptx/tdf131553.pptx");

    const SdrPage* pPage = GetPage(1);
    const SdrObjGroup* pObjGroup = dynamic_cast<SdrObjGroup*>(pPage->GetObj(0));
    CPPUNIT_ASSERT(pObjGroup);
    const SdrObject* pObj = pObjGroup->GetSubList()->GetObj(1);
    CPPUNIT_ASSERT_MESSAGE("no object", pObj != nullptr);
    CPPUNIT_ASSERT_EQUAL(SdrObjKind::OLE2, pObj->GetObjIdentifier());
}

CPPUNIT_TEST_FIXTURE(SdImportTestSmartArt, testFillColorList)
{
    createSdImpressDoc("pptx/fill-color-list.pptx");
    uno::Reference<drawing::XShape> xGroup(getShapeFromPage(0, 0), uno::UNO_QUERY);
    uno::Reference<drawing::XShape> xShape = getChildShape(getChildShape(xGroup, 1), 0);
    uno::Reference<beans::XPropertySet> xPropertySet(xShape, uno::UNO_QUERY_THROW);
    Color nFillColor;
    xPropertySet->getPropertyValue(u"FillColor"_ustr) >>= nFillColor;
    // Without the accompanying fix in place, this test would have failed with:
    // - Expected: 12603469 (0xc0504d)
    // - Actual  : 16225862 (0xf79646)
    // i.e. the background of the "A" shape was orange-ish, rather than red-ish.
    CPPUNIT_ASSERT_EQUAL(Color(0xC0504D), nFillColor);

    // The color list of the style label gives every column the next color of the list,
    // so the "B" and "C" shapes are filled with its second and third color
    uno::Reference<drawing::XShape> xShapeB = findChildShapeByText(xGroup, u"B"_ustr);
    CPPUNIT_ASSERT(xShapeB.is());
    uno::Reference<beans::XPropertySet> xPropertySetB(xShapeB, uno::UNO_QUERY_THROW);
    xPropertySetB->getPropertyValue(u"FillColor"_ustr) >>= nFillColor;
    CPPUNIT_ASSERT_EQUAL(Color(0x9BBB59), nFillColor);

    uno::Reference<drawing::XShape> xShapeC = findChildShapeByText(xGroup, u"C"_ustr);
    CPPUNIT_ASSERT(xShapeC.is());
    uno::Reference<beans::XPropertySet> xPropertySetC(xShapeC, uno::UNO_QUERY_THROW);
    xPropertySetC->getPropertyValue(u"FillColor"_ustr) >>= nFillColor;
    CPPUNIT_ASSERT_EQUAL(Color(0x8064A2), nFillColor);

    // Without the accompanying fix in place, this test would have failed with:
    // - Expected: 2239
    // - Actual  : 5199
    // i.e. the "A" shape's height/width aspect ratio was not 0.4 but rather close to 1.0, even if
    // ppt/diagrams/layout1.xml's <dgm:constr type="h" refType="w" op="lte" fact="0.4"/> requested
    // 0.4.
    awt::Size aActualSize = xShape->getSize();
    CPPUNIT_ASSERT_EQUAL(static_cast<sal_Int32>(2239), aActualSize.Height);

    // Without the accompanying fix in place, this test would have failed with:
    // - Expected greater than: 1738 (2766)
    // - Actual  : 1738
    // i.e. the columns were not centered vertically.
    sal_Int32 nGroupTop = xGroup->getPosition().Y;
    sal_Int32 nShapeTop = xShape->getPosition().Y;
    CPPUNIT_ASSERT_GREATER(nGroupTop, nShapeTop);

    // The "A" box and the empty description area under it are centered vertically
    // in the diagram, so the space above them is as large as the space below them
    uno::Reference<drawing::XShape> xColumn = getChildShape(xGroup, 1);
    sal_Int32 nColumnTop = xColumn->getPosition().Y;
    sal_Int32 nColumnBottom = nColumnTop + xColumn->getSize().Height;
    sal_Int32 nGroupBottom = nGroupTop + xGroup->getSize().Height;
    CPPUNIT_ASSERT_DOUBLES_EQUAL(nColumnTop - nGroupTop, nGroupBottom - nColumnBottom, 2);
}

CPPUNIT_TEST_FIXTURE(SdImportTestSmartArt, testTdf134221)
{
    createSdImpressDoc("pptx/smartart-tdf134221.pptx");
    saveAndReload(TestFilter::PPTX);
    uno::Reference<drawing::XShape> xGroup(getShapeFromPage(0, 0), uno::UNO_QUERY);
    uno::Reference<drawing::XShape> xShapeB = findChildShapeByText(xGroup, u"B"_ustr);
    CPPUNIT_ASSERT(xShapeB.is());
    uno::Reference<beans::XPropertySet> xTxtProps(xShapeB, uno::UNO_QUERY_THROW);

    CPPUNIT_ASSERT_EQUAL(static_cast<sal_Int32>(-248),
                         xTxtProps->getPropertyValue(u"TextUpperDistance"_ustr).get<sal_Int32>());
}

CPPUNIT_TEST_FIXTURE(SdImportTestSmartArt, testLinearRule)
{
    createSdImpressDoc("pptx/smartart-linear-rule.pptx");

    uno::Reference<drawing::XShape> xGroup(getShapeFromPage(0, 0), uno::UNO_QUERY);
    // Last child, then first child inside that.
    // It is first as backgroundArrow is last, but chOrder="t" is set to reverse the order.
    uno::Reference<drawing::XShape> xShape = getChildShape(getChildShape(xGroup, 1), 0);

    // Without the accompanying fix in place, this test would have failed with:
    // - Expected greater than: 17500 (19867)
    // - Actual  : 4966
    // i.e. the width of the background arrow was too small.
    CPPUNIT_ASSERT_GREATER(static_cast<sal_Int32>(17500), xShape->getSize().Width);

    // Without the accompanying fix in place, this test would have failed with:
    // - Expected: 3160
    // - Actual  : 8770
    // i.e. there was unexpected spacing on the left of the arrow.
    // Then the imported version of the test document failed with:
    // - Expected: 3160
    // - Actual  : 19828
    // i.e. the spacing on the left of the arrow was so large that the shape was mostly outside the
    // slide.
    sal_Int32 nGroupLeft = xGroup->getPosition().X;
    sal_Int32 nArrowLeft = xShape->getPosition().X;
    CPPUNIT_ASSERT_EQUAL(nGroupLeft, nArrowLeft);

    // Without the accompanying fix in place, this test would have failed with:
    // - Expected less or equal than: 10092
    // - Actual  : 20183
    // i.e. the arrow height was larger than the canvas given to the smartart on slide 1.
    CPPUNIT_ASSERT_LESSEQUAL(static_cast<sal_Int32>(10092), xShape->getSize().Height);
}

CPPUNIT_TEST_FIXTURE(SdImportTestSmartArt, testLinearRuleVert)
{
    createSdImpressDoc("pptx/smartart-linear-rule-vert.pptx");

    uno::Reference<drawing::XShape> xGroup(getShapeFromPage(0, 0), uno::UNO_QUERY);
    // Get the P1 shape.
    uno::Reference<drawing::XShape> xShape = getChildShape(getChildShape(xGroup, 1), 1);
    uno::Reference<text::XTextRange> xShapeText(xShape, uno::UNO_QUERY);
    CPPUNIT_ASSERT_EQUAL(u"P1"_ustr, xShapeText->getString());

    // Without the accompanying fix in place, this test would have failed with:
    // - Expected: 2020
    // - Actual  : 10308
    // i.e. the first item on the vertical linear layout used ~all space, the other items were not
    // visible. The parent text is 0.82 of the font high, as millimetres; the child texts are
    // empty and 0.7 of the font high.
    CPPUNIT_ASSERT_EQUAL(static_cast<sal_Int32>(3033), xShape->getSize().Height);
}

CPPUNIT_TEST_FIXTURE(SdImportTestSmartArt, testHierarchyConnectorsStartAtTheMiddleOfTheTurnedRoot)
{
    // the roots are turned by their layout node and keep their text turned (grav); each
    // elbow connector starts at the middle of its root, upwards or downwards
    createSdImpressDoc("pptx/smartart-hierarchy-turned-root.pptx");
    uno::Reference<drawing::XShape> xDiagram(reLayoutDiagram());

    std::vector<sal_Int32> aRootMiddles;
    std::vector<std::pair<awt::Rectangle, bool>> aConnectors;
    std::function<void(const uno::Reference<drawing::XShape>&)> aCollect
        = [&](const uno::Reference<drawing::XShape>& xShape) {
              uno::Reference<container::XIndexAccess> xChildren(xShape, uno::UNO_QUERY);
              if (xChildren.is())
              {
                  for (sal_Int32 n = 0; n < xChildren->getCount(); ++n)
                      aCollect(uno::Reference<drawing::XShape>(xChildren->getByIndex(n),
                                                               uno::UNO_QUERY));
                  return;
              }
              uno::Reference<beans::XPropertySet> xProperties(xShape);
              comphelper::SequenceAsHashMap aGeometry(
                  xProperties->getPropertyValue(u"CustomShapeGeometry"_ustr));
              const OUString aType(aGeometry[u"Type"_ustr].get<OUString>());
              const awt::Point aAt(xShape->getPosition());
              const awt::Size aSize(xShape->getSize());
              if (aType == "ooxml-bentConnector3")
              {
                  bool bMirroredY(false);
                  aGeometry[u"MirroredY"_ustr] >>= bMirroredY;
                  aConnectors.emplace_back(
                      awt::Rectangle(aAt.X, aAt.Y, aSize.Width, aSize.Height), bMirroredY);
                  return;
              }
              sal_Int32 nRotation(0);
              xProperties->getPropertyValue(u"RotateAngle"_ustr) >>= nRotation;
              if (nRotation == 0)
                  return;
              // the root's text runs along the turned shape
              double fTextTurn(-1.0);
              aGeometry[u"TextPreRotateAngle"_ustr] >>= fTextTurn;
              CPPUNIT_ASSERT_EQUAL(0.0, fTextTurn);
              // the middle of the root as it is drawn, turned
              awt::Rectangle aDrawn;
              xProperties->getPropertyValue(u"BoundRect"_ustr) >>= aDrawn;
              aRootMiddles.push_back(aDrawn.Y + aDrawn.Height / 2);
          };
    aCollect(xDiagram);
    CPPUNIT_ASSERT_EQUAL(size_t(4), aRootMiddles.size());
    CPPUNIT_ASSERT_GREATER(size_t(4), aConnectors.size());

    // upwards a connector starts at the bottom of its box, downwards at the top
    for (const auto& [rBox, bMirroredY] : aConnectors)
    {
        const sal_Int32 nStart(bMirroredY ? rBox.Y + rBox.Height : rBox.Y);
        CPPUNIT_ASSERT(std::any_of(aRootMiddles.begin(), aRootMiddles.end(),
                                   [nStart](sal_Int32 nMiddle) {
                                       return std::abs(nStart - nMiddle) <= 5;
                                   }));
    }
}

CPPUNIT_TEST_FIXTURE(SdImportTestSmartArt, testAutofitSync)
{
    createSdImpressDoc("pptx/smartart-autofit-sync.pptx");

    uno::Reference<drawing::XShape> xDiagram(getShapeFromPage(0, 0), uno::UNO_QUERY);
    uno::Reference<drawing::XShape> xMiddle = getChildShape(xDiagram, 2);
    // the size a text is seen at: the size of its first run, scaled by the shape's autofit
    const double fFirstSize(shownTextSize(getChildShape(getChildShape(xMiddle, 0), 0)));
    const double fSecondSize(shownTextSize(getChildShape(getChildShape(xMiddle, 2), 0)));

    // both texts share one font: one shown size, below the stated 65pt
    CPPUNIT_ASSERT_LESS(65.0, fFirstSize);
    CPPUNIT_ASSERT_DOUBLES_EQUAL(fSecondSize, fFirstSize, 0.01);

    // Without the accompanying fix in place, this test would have failed with:
    // - Expected: 0 (drawing::TextFitToSizeType_NONE)
    // - Actual  : 3 (TextFitToSizeType_AUTOFIT)
    // i.e. the 3rd shape had font size as direct formatting, but its automatic text scale was not
    // disabled.
    uno::Reference<beans::XPropertySet> xThirdInner(getChildShape(getChildShape(xMiddle, 4), 0));
    drawing::TextFitToSizeType eType{};
    CPPUNIT_ASSERT(xThirdInner->getPropertyValue(u"TextFitToSize"_ustr) >>= eType);
    CPPUNIT_ASSERT_EQUAL(drawing::TextFitToSizeType_NONE, eType);
}

CPPUNIT_TEST_FIXTURE(SdImportTestSmartArt, testSnakeRows)
{
    // Load a smartart which contains a snake algorithm.
    // The expected layout of the 6 children is a 3x2 grid.
    createSdImpressDoc("pptx/smartart-snake-rows.pptx");

    uno::Reference<drawing::XShapes> xDiagram(getShapeFromPage(0, 0), uno::UNO_QUERY);
    // Collect the top positions of the real child shapes, the first child being the background
    // that covers the whole diagram. The rows stand in the middle of the background's height,
    // so its top is not one of theirs.
    std::set<sal_Int32> aYPositions;
    for (sal_Int32 nChild = 1; nChild < xDiagram->getCount(); ++nChild)
    {
        uno::Reference<drawing::XShape> xChild(xDiagram->getShapeByIndex(nChild));
        aYPositions.insert(xChild->getPosition().Y);
    }

    // Without the accompanying fix in place, this test would have failed with:
    // - Expected: 2
    // - Actual  : 3
    // i.e. an unwanted row appeared.
    CPPUNIT_ASSERT_EQUAL(static_cast<size_t>(2), aYPositions.size());
}

CPPUNIT_TEST_FIXTURE(SdImportTestSmartArt, testCompositeInferRight)
{
    // Load a smartart which contains a composite algorithm.
    // One constraint says that the left of the text should be the right of the image.
    createSdImpressDoc("pptx/smartart-composite-infer-right.pptx");

    uno::Reference<drawing::XShape> xDiagram(getShapeFromPage(0, 0), uno::UNO_QUERY);
    uno::Reference<drawing::XShape> xMiddle = getChildShape(xDiagram, 1);
    uno::Reference<drawing::XShape> xImage = getChildShape(xMiddle, 1);
    uno::Reference<drawing::XShape> xText = getChildShape(xMiddle, 2);
    sal_Int32 nRightOfImage = xImage->getPosition().X + xImage->getSize().Width;
    sal_Int32 nLeftOfText = xText->getPosition().X;

    // Without the accompanying fix in place, this test would have failed with:
    // - Expected greater than: 7925
    // - Actual  : 2430
    // i.e. the text was overlapping with the image.
    CPPUNIT_ASSERT_GREATER(nRightOfImage, nLeftOfText);
}

CPPUNIT_TEST_FIXTURE(SdImportTestSmartArt, testTdf149551Pie)
{
    // The file contains a diagram of type "Basic Pie".
    createSdImpressDoc("pptx/tdf149551_SmartArt_Pie.pptx");
    uno::Reference<drawing::XShape> xGroup(getShapeFromPage(0, 0), uno::UNO_QUERY);
    // shape at index 0 is the background shape
    uno::Reference<drawing::XShape> xShape = getChildShape(xGroup, 1);
    CPPUNIT_ASSERT(xShape.is());
    auto pCustomShape = dynamic_cast<SdrObjCustomShape*>(SdrObject::getSdrObjectFromXShape(xShape));
    CPPUNIT_ASSERT(pCustomShape);
    tools::Rectangle aTextRect;
    pCustomShape->TakeTextAnchorRect(aTextRect);
    // without fix the text area rectangle had LT [7787,3420] and RB[16677,12312]. The values from
    // txXfrm were ignored.
    // The used tolerance is estimated.
    CPPUNIT_ASSERT_DOUBLES_EQUAL(sal_Int32(12658), sal_Int32(aTextRect.Left()), 4);
    CPPUNIT_ASSERT_DOUBLES_EQUAL(sal_Int32(5073), sal_Int32(aTextRect.Top()), 4);
    CPPUNIT_ASSERT_DOUBLES_EQUAL(sal_Int32(15627), sal_Int32(aTextRect.Right()), 4);
    CPPUNIT_ASSERT_DOUBLES_EQUAL(sal_Int32(7990), sal_Int32(aTextRect.Bottom()), 4);
}

CPPUNIT_TEST_FIXTURE(SdImportTestSmartArt, testTdf149551Pyramid)
{
    // The file contains a diagram of type "Basic Pyramid".
    createSdImpressDoc("pptx/tdf149551_SmartArt_Pyramid.pptx");
    uno::Reference<drawing::XShape> xGroup(getShapeFromPage(0, 0), uno::UNO_QUERY);
    // index 0 is the background shape, the middle trapezoid has a txXfrm narrower than
    // its box
    uno::Reference<drawing::XShape> xShape = getChildShape(xGroup, 2);
    CPPUNIT_ASSERT(xShape.is());
    auto pCustomShape = dynamic_cast<SdrObjCustomShape*>(SdrObject::getSdrObjectFromXShape(xShape));
    CPPUNIT_ASSERT(pCustomShape);
    tools::Rectangle aTextRect;
    pCustomShape->TakeTextAnchorRect(aTextRect);
    // the text area is the txXfrm less the insets
    // The used tolerance is estimated.
    CPPUNIT_ASSERT_DOUBLES_EQUAL(sal_Int32(8568), sal_Int32(aTextRect.Left()), 4);
    CPPUNIT_ASSERT_DOUBLES_EQUAL(sal_Int32(6254), sal_Int32(aTextRect.Top()), 4);
    CPPUNIT_ASSERT_DOUBLES_EQUAL(sal_Int32(15432), sal_Int32(aTextRect.Right()), 4);
    CPPUNIT_ASSERT_DOUBLES_EQUAL(sal_Int32(9741), sal_Int32(aTextRect.Bottom()), 4);
}

CPPUNIT_TEST_FIXTURE(SdImportTestSmartArt, testTdf149551Venn)
{
    // The file contains a diagram of type "Stacked Venn".
    createSdImpressDoc("pptx/tdf149551_SmartArt_Venn.pptx");
    uno::Reference<drawing::XShape> xGroup(getShapeFromPage(0, 0), uno::UNO_QUERY);
    // shape at index 0 is the background shape
    uno::Reference<drawing::XShape> xShape = getChildShape(xGroup, 1);
    CPPUNIT_ASSERT(xShape.is());
    auto pCustomShape = dynamic_cast<SdrObjCustomShape*>(SdrObject::getSdrObjectFromXShape(xShape));
    CPPUNIT_ASSERT(pCustomShape);
    tools::Rectangle aTextRect;
    pCustomShape->TakeTextAnchorRect(aTextRect);
    // without fix the text area rectangle had LT [6865,3396] and RB[17136,4600]. The values from
    // txXfrm were ignored.
    // The used tolerance is estimated.
    CPPUNIT_ASSERT_DOUBLES_EQUAL(sal_Int32(10333), sal_Int32(aTextRect.Left()), 4);
    CPPUNIT_ASSERT_DOUBLES_EQUAL(sal_Int32(3395), sal_Int32(aTextRect.Top()), 4);
    CPPUNIT_ASSERT_DOUBLES_EQUAL(sal_Int32(13666), sal_Int32(aTextRect.Right()), 4);
    CPPUNIT_ASSERT_DOUBLES_EQUAL(sal_Int32(4599), sal_Int32(aTextRect.Bottom()), 4);
}

CPPUNIT_TEST_FIXTURE(SdImportTestSmartArt, testTdf149551Gear)
{
    // The file contains a diagram of type "Gear".
    createSdImpressDoc("pptx/tdf149551_SmartArt_Gear.pptx");
    uno::Reference<drawing::XShape> xGroup(getShapeFromPage(0, 0), uno::UNO_QUERY);
    // shape at index 0 is the background shape
    uno::Reference<drawing::XShape> xShape = getChildShape(xGroup, 1);
    CPPUNIT_ASSERT(xShape.is());
    auto pCustomShape = dynamic_cast<SdrObjCustomShape*>(SdrObject::getSdrObjectFromXShape(xShape));
    CPPUNIT_ASSERT(pCustomShape);
    tools::Rectangle aTextRect;
    pCustomShape->TakeTextAnchorRect(aTextRect);
    // without fix the text area rectangle had LT [4101,1014] and RB[8019,4932]. The values from
    // txXfrm were ignored.
    // The used tolerance is estimated.
    CPPUNIT_ASSERT_DOUBLES_EQUAL(sal_Int32(6605), sal_Int32(aTextRect.Left()), 4);
    CPPUNIT_ASSERT_DOUBLES_EQUAL(sal_Int32(5787), sal_Int32(aTextRect.Top()), 4);
    CPPUNIT_ASSERT_DOUBLES_EQUAL(sal_Int32(9894), sal_Int32(aTextRect.Right()), 4);
    CPPUNIT_ASSERT_DOUBLES_EQUAL(sal_Int32(8614), sal_Int32(aTextRect.Bottom()), 4);
}

CPPUNIT_TEST_FIXTURE(SdImportTestSmartArt, testTdf145528Matrix)
{
    // The file contains a diagram of type "Titled Matrix". Such is build from shapes of type
    // 'round1Rect'.
    createSdImpressDoc("pptx/tdf145528_SmartArt_Matrix.pptx");
    uno::Reference<drawing::XShape> xGroup(getShapeFromPage(0, 0), uno::UNO_QUERY);
    // expected values; for turned text the corner inset of round1Rect is in the turned
    // text area, so the turned shapes are off by half of it
    sal_Int32 nLeft[]{ 3854, 12001, 12294, 18355 };
    sal_Int32 nTop[]{ 10145, 1999, 12499, 5852 };
    // nWidth = 10292, nHeight = 4499
    // Without the fix in place the values were
    // nLeft {2001, 12001, 12001, 22001}
    // nTop {7999. 1999, 13999, 7999}
    // nWidth {6000, 10000, 10000, 6000}
    // nHeight {10000, 6000, 6000, 10000}
    tools::Rectangle aTextRect;
    for (auto i : { 1, 2, 3, 4 }) // shape at index 0 is the background shape
    {
        uno::Reference<drawing::XShape> xShape = getChildShape(xGroup, i);
        CPPUNIT_ASSERT(xShape.is());
        auto pCustomShape
            = dynamic_cast<SdrObjCustomShape*>(SdrObject::getSdrObjectFromXShape(xShape));
        CPPUNIT_ASSERT(pCustomShape);
        pCustomShape->TakeTextAnchorRect(aTextRect);
        CPPUNIT_ASSERT_DOUBLES_EQUAL(nLeft[i - 1], sal_Int32(aTextRect.Left()), 4);
        CPPUNIT_ASSERT_DOUBLES_EQUAL(nTop[i - 1], sal_Int32(aTextRect.Top()), 4);
        CPPUNIT_ASSERT_DOUBLES_EQUAL(sal_Int32(10001), sal_Int32(aTextRect.GetWidth()), 4);
        CPPUNIT_ASSERT_DOUBLES_EQUAL(sal_Int32(4500), sal_Int32(aTextRect.GetHeight()), 4);
    }
}

CPPUNIT_TEST_FIXTURE(SdImportTestSmartArt, testTdf135953TextPosition)
{
    // The file contains a diagram of type "Detailed Process". There the text area rectangle
    // is at the left edge of the shape and rotated there.
    createSdImpressDoc("pptx/tdf135953_SmartArt_textposition.pptx");
    uno::Reference<drawing::XShape> xGroup(getShapeFromPage(0, 0), uno::UNO_QUERY);
    // shape at index 0 is the background shape
    uno::Reference<drawing::XShape> xShape = getChildShape(xGroup, 1);
    CPPUNIT_ASSERT(xShape.is());
    auto pCustomShape = dynamic_cast<SdrObjCustomShape*>(SdrObject::getSdrObjectFromXShape(xShape));
    CPPUNIT_ASSERT(pCustomShape);
    tools::Rectangle aTextRect;
    pCustomShape->TakeTextAnchorRect(aTextRect);
    // without fix the text area rectangle had LT[-2213,2336] and RB[4123,4575]. It was not
    // considered that the txXfrm and the preset text area rectangle have different centers in this
    // case and thus the text was far off.
    // The used tolerance is estimated.
    CPPUNIT_ASSERT_DOUBLES_EQUAL(sal_Int32(3339), sal_Int32(aTextRect.Left()), 4);
    CPPUNIT_ASSERT_DOUBLES_EQUAL(sal_Int32(-1544), sal_Int32(aTextRect.Top()), 4);
    CPPUNIT_ASSERT_DOUBLES_EQUAL(sal_Int32(9441), sal_Int32(aTextRect.Right()), 4);
    CPPUNIT_ASSERT_DOUBLES_EQUAL(sal_Int32(461), sal_Int32(aTextRect.Bottom()), 4);
}

CPPUNIT_TEST_FIXTURE(SdImportTestSmartArt, testTdf132302RightArrow)
{
    // The file contains a diagram of type "Process Arrows". It uses shapes of type "rightArrow".
    // The text starts not at the left edge but in the middle to have space for a circle. Error was
    // that the text starts left and so was hidden by the circle.
    createSdImpressDoc("pptx/tdf132302_SmartArt_rightArrow.pptx");
    uno::Reference<drawing::XShape> xGroup(getShapeFromPage(0, 0), uno::UNO_QUERY);
    // shape at index 0 is the background shape
    uno::Reference<drawing::XShape> xShape = getChildShape(xGroup, 1);
    CPPUNIT_ASSERT(xShape.is());
    auto pCustomShape = dynamic_cast<SdrObjCustomShape*>(SdrObject::getSdrObjectFromXShape(xShape));
    CPPUNIT_ASSERT(pCustomShape);
    tools::Rectangle aTextRect;
    pCustomShape->TakeTextAnchorRect(aTextRect);
    // without fix the text area rectangle had LT[2790,59] and RB[11591,7940]. Position and size
    // given in txXfrm in drawing.xml were not considered.
    // The used tolerance is estimated.
    CPPUNIT_ASSERT_DOUBLES_EQUAL(sal_Int32(5078), sal_Int32(aTextRect.Left()), 4);
    CPPUNIT_ASSERT_DOUBLES_EQUAL(sal_Int32(1257), sal_Int32(aTextRect.Top()), 4);
    CPPUNIT_ASSERT_DOUBLES_EQUAL(sal_Int32(9190), sal_Int32(aTextRect.Right()), 4);
    CPPUNIT_ASSERT_DOUBLES_EQUAL(sal_Int32(6741), sal_Int32(aTextRect.Bottom()), 4);
}

CPPUNIT_TEST_FIXTURE(SdImportTestSmartArt, testAddNodeTakesLookFromANode)
{
    // This layout represents the Diagram as a whole with a background arrow, and that arrow comes
    // before the nodes. A node that is added without anything selected takes its representation
    // from one of the nodes that are already there, so it looks like a node and not like that arrow.
    createSdImpressDoc("pptx/smartart-continuous-block-process.pptx");

    uno::Reference<drawing::XShape> xGroup(getShapeFromPage(0, 0), uno::UNO_QUERY);
    CPPUNIT_ASSERT(xGroup.is());

    SdrObject* pObj = SdrObject::getSdrObjectFromXShape(xGroup);
    CPPUNIT_ASSERT(nullptr != pObj);
    CPPUNIT_ASSERT(pObj->isDiagram());

    const std::shared_ptr<svx::diagram::DiagramHelper_svx>& rIDiagramHelper(
        pObj->getDiagramHelper());
    CPPUNIT_ASSERT(rIDiagramHelper);
    CPPUNIT_ASSERT_EQUAL(size_t(3), rIDiagramHelper->getDiagramChildren(OUString()).size());

    const OUString aAddedId(
        rIDiagramHelper->addDiagramNode(u"D"_ustr, pObj->getSdrModelFromSdrObject(),
                                        /*rAnchorNode=*/EMPTY_OUSTRING, /*bAsChild=*/false));
    CPPUNIT_ASSERT(!aAddedId.isEmpty());
    rIDiagramHelper->reLayout();

    CPPUNIT_ASSERT_EQUAL(size_t(4), rIDiagramHelper->getDiagramChildren(OUString()).size());

    // the shape that draws one of the nodes that were already there, and the one that draws the
    // node that was added
    uno::Reference<beans::XPropertySet> xNode(findChildShapeByText(xGroup, u"A"_ustr));
    uno::Reference<beans::XPropertySet> xAdded(findChildShapeByText(xGroup, u"D"_ustr));
    CPPUNIT_ASSERT(xNode.is());
    CPPUNIT_ASSERT(xAdded.is());

    CPPUNIT_ASSERT_EQUAL(getShapeGeometryType(xNode), getShapeGeometryType(xAdded));
    CPPUNIT_ASSERT_EQUAL(xNode->getPropertyValue(u"FillColor"_ustr),
                         xAdded->getPropertyValue(u"FillColor"_ustr));

    // that is not the look of the background arrow, which this layout draws the Diagram with
    uno::Reference<beans::XPropertySet> xArrow(getChildShape(xGroup, 1));
    CPPUNIT_ASSERT(xArrow.is());
    CPPUNIT_ASSERT_EQUAL(u"ooxml-rightArrow"_ustr, getShapeGeometryType(xArrow));
    CPPUNIT_ASSERT(xArrow->getPropertyValue(u"FillColor"_ustr)
                   != xAdded->getPropertyValue(u"FillColor"_ustr));
}

namespace
{
/// Gets the texts of the shapes that xGroup holds, in the order they are drawn in.
std::vector<OUString> getTextsInDrawingOrder(const uno::Reference<drawing::XShape>& xGroup)
{
    std::vector<OUString> aRetval;
    uno::Reference<container::XIndexAccess> xShapes(xGroup, uno::UNO_QUERY_THROW);

    for (sal_Int32 a(0); a < xShapes->getCount(); a++)
    {
        uno::Reference<text::XText> xText(xShapes->getByIndex(a), uno::UNO_QUERY);

        if (xText.is())
            aRetval.push_back(xText->getString());
    }

    return aRetval;
}
}

CPPUNIT_TEST_FIXTURE(SdImportTestSmartArt, testAddNodeKeepsTheDrawingOrder)
{
    // The layout represents the nodes in the order they are in, so adding a node has to put it
    // in that order and not behind everything else. This one goes in front of all nodes, and
    // it is placed in front of them
    createSdImpressDoc("pptx/smartart-continuous-block-process.pptx");

    uno::Reference<drawing::XShape> xGroup(getShapeFromPage(0, 0), uno::UNO_QUERY);
    CPPUNIT_ASSERT(xGroup.is());

    SdrObject* pObj = SdrObject::getSdrObjectFromXShape(xGroup);
    CPPUNIT_ASSERT(nullptr != pObj);
    CPPUNIT_ASSERT(pObj->isDiagram());

    const std::shared_ptr<svx::diagram::DiagramHelper_svx>& rIDiagramHelper(
        pObj->getDiagramHelper());
    CPPUNIT_ASSERT(rIDiagramHelper);

    // the nodes hang in a container of their own, which the background shape of the layout hangs
    // beside
    uno::Reference<drawing::XShape> xNodes(getChildShape(xGroup, 2));
    const std::vector<OUString> aBefore(getTextsInDrawingOrder(xNodes));
    CPPUNIT_ASSERT_EQUAL(size_t(3), aBefore.size());
    CPPUNIT_ASSERT_EQUAL(u"A"_ustr, aBefore[0]);
    CPPUNIT_ASSERT_EQUAL(u"C"_ustr, aBefore[2]);

    const OUString aAddedId(
        rIDiagramHelper->addDiagramNode(u"D"_ustr, pObj->getSdrModelFromSdrObject(),
                                        /*rAnchorNode=*/EMPTY_OUSTRING, /*bAsChild=*/false));
    CPPUNIT_ASSERT(!aAddedId.isEmpty());
    rIDiagramHelper->reLayout();

    const std::vector<OUString> aAfter(getTextsInDrawingOrder(getChildShape(xGroup, 2)));
    CPPUNIT_ASSERT_EQUAL(size_t(4), aAfter.size());
    CPPUNIT_ASSERT_EQUAL(u"D"_ustr, aAfter[0]);
    CPPUNIT_ASSERT_EQUAL(u"A"_ustr, aAfter[1]);
    CPPUNIT_ASSERT_EQUAL(u"B"_ustr, aAfter[2]);
    CPPUNIT_ASSERT_EQUAL(u"C"_ustr, aAfter[3]);
}

CPPUNIT_TEST_FIXTURE(SdImportTestSmartArt, testAddNodeBehindOneKeepsTheDrawingOrder)
{
    // A node that is added behind one of the nodes is represented in that place as well,
    // between the node it goes behind and the one that followed it
    createSdImpressDoc("pptx/smartart-continuous-block-process.pptx");

    uno::Reference<drawing::XShape> xGroup(getShapeFromPage(0, 0), uno::UNO_QUERY);
    SdrObject* pObj = SdrObject::getSdrObjectFromXShape(xGroup);
    CPPUNIT_ASSERT(nullptr != pObj);
    CPPUNIT_ASSERT(pObj->isDiagram());

    const std::shared_ptr<svx::diagram::DiagramHelper_svx>& rIDiagramHelper(
        pObj->getDiagramHelper());
    CPPUNIT_ASSERT(rIDiagramHelper);

    // the first of the nodes, which is what the shape that draws it names
    SdrObject* pFirstNode(
        SdrObject::getSdrObjectFromXShape(findChildShapeByText(xGroup, u"A"_ustr)));
    CPPUNIT_ASSERT(nullptr != pFirstNode);

    const OUString aAddedId(rIDiagramHelper->addDiagramNode(
        u"D"_ustr, pObj->getSdrModelFromSdrObject(), pFirstNode->getDiagramDataModelID(),
        /*bAsChild=*/false));
    CPPUNIT_ASSERT(!aAddedId.isEmpty());
    rIDiagramHelper->reLayout();

    const std::vector<OUString> aAfter(getTextsInDrawingOrder(getChildShape(xGroup, 2)));
    CPPUNIT_ASSERT_EQUAL(size_t(4), aAfter.size());
    CPPUNIT_ASSERT_EQUAL(u"A"_ustr, aAfter[0]);
    CPPUNIT_ASSERT_EQUAL(u"D"_ustr, aAfter[1]);
    CPPUNIT_ASSERT_EQUAL(u"B"_ustr, aAfter[2]);
    CPPUNIT_ASSERT_EQUAL(u"C"_ustr, aAfter[3]);
}

namespace
{
/// The place and the size that a shape covers, in 1/100 mm.
struct ShapeBox
{
    sal_Int32 nX = 0;
    sal_Int32 nY = 0;
    sal_Int32 nWidth = 0;
    sal_Int32 nHeight = 0;

    sal_Int32 getRight() const { return nX + nWidth; }
    sal_Int32 getBottom() const { return nY + nHeight; }
    sal_Int32 getMiddleY() const { return nY + nHeight / 2; }
};

// The layout counts in whole units of 1/100 mm and rounds at several steps along the way, so a
// handful of units apart is as near as two runs of it place the same shape.
bool isNear(sal_Int32 nOne, sal_Int32 nOther)
{
    const sal_Int32 nTolerance = 15;
    return nOne - nOther <= nTolerance && nOther - nOne <= nTolerance;
}

ShapeBox getShapeBox(const uno::Reference<drawing::XShape>& xShape)
{
    CPPUNIT_ASSERT(xShape.is());
    const awt::Point aPosition(xShape->getPosition());
    const awt::Size aSize(xShape->getSize());
    return { aPosition.X, aPosition.Y, aSize.Width, aSize.Height };
}

/// The box of the shape below xShape that carries rText.
ShapeBox getShapeBoxByText(const uno::Reference<drawing::XShape>& xShape, const OUString& rText)
{
    const uno::Reference<drawing::XShape> xFound(findChildShapeByText(xShape, rText));
    CPPUNIT_ASSERT_MESSAGE(OUStringToOString(rText, RTL_TEXTENCODING_UTF8).getStr(), xFound.is());
    return getShapeBox(xFound);
}

/// Every shape below xShape, xShape itself included, that is drawn with the named geometry.
void collectShapesWithGeometry(const uno::Reference<drawing::XShape>& xShape,
                               const OUString& rGeometry,
                               std::vector<uno::Reference<drawing::XShape>>& rShapes)
{
    if (xShape.is()
        && xShape->getPropertySetInfo()->hasPropertyByName(u"CustomShapeGeometry"_ustr))
    {
        // A shape drawn with no geometry at all names no type, and it is none that is looked for.
        comphelper::SequenceAsHashMap aGeometry(
            xShape->getPropertyValue(u"CustomShapeGeometry"_ustr));
        const cpo::uno::Any aType(aGeometry[u"Type"_ustr]);

        if (aType.has<OUString>() && aType.get<OUString>() == rGeometry)
            rShapes.push_back(xShape);
    }

    uno::Reference<container::XIndexAccess> xGroup(xShape, uno::UNO_QUERY);
    if (!xGroup.is())
        return;

    for (sal_Int32 i = 0; i < xGroup->getCount(); i++)
        collectShapesWithGeometry(
            uno::Reference<drawing::XShape>(xGroup->getByIndex(i), uno::UNO_QUERY), rGeometry,
            rShapes);
}

void assertSameBox(std::string_view rWhat, const ShapeBox& rExpected, const ShapeBox& rActual)
{
    CPPUNIT_ASSERT_DOUBLES_EQUAL_MESSAGE(OString(OString::Concat(rWhat) + " x").getStr(),
                                         static_cast<double>(rExpected.nX),
                                         static_cast<double>(rActual.nX), 15.0);
    CPPUNIT_ASSERT_DOUBLES_EQUAL_MESSAGE(OString(OString::Concat(rWhat) + " y").getStr(),
                                         static_cast<double>(rExpected.nY),
                                         static_cast<double>(rActual.nY), 15.0);
    CPPUNIT_ASSERT_DOUBLES_EQUAL_MESSAGE(OString(OString::Concat(rWhat) + " width").getStr(),
                                         static_cast<double>(rExpected.nWidth),
                                         static_cast<double>(rActual.nWidth), 15.0);
    CPPUNIT_ASSERT_DOUBLES_EQUAL_MESSAGE(OString(OString::Concat(rWhat) + " height").getStr(),
                                         static_cast<double>(rExpected.nHeight),
                                         static_cast<double>(rActual.nHeight), 15.0);
}

/// Reads the box of each named node, so that the places they hold can be compared with the places
/// they hold after something has moved them.
std::vector<std::pair<OUString, ShapeBox>>
readNodeBoxes(const uno::Reference<drawing::XShape>& xShape, const std::vector<OUString>& rTexts)
{
    std::vector<std::pair<OUString, ShapeBox>> aBoxes;
    for (const OUString& rText : rTexts)
        aBoxes.emplace_back(rText, getShapeBoxByText(xShape, rText));
    return aBoxes;
}
}

CPPUNIT_TEST_FIXTURE(SdImportTestSmartArt, testRelayoutKeepsEveryNodeOfATwoParentHierarchy)
{
    createSdImpressDoc("pptx/smartart-hierarchy3-two-parents.pptx");

    // Two parents carrying two children each. Laying the Diagram out again once left the second
    // parent and both of its children undrawn.
    const uno::Reference<drawing::XShape> xLaidOut(reLayoutDiagram());

    for (const OUString& rText : { u"ParentA"_ustr, u"ChildA1"_ustr, u"ChildA2"_ustr,
                                   u"ParentB"_ustr, u"ChildB1"_ustr, u"ChildB2"_ustr })
        CPPUNIT_ASSERT_MESSAGE(OUStringToOString(rText, RTL_TEXTENCODING_UTF8).getStr(),
                               findChildShapeByText(xLaidOut, rText).is());
}

CPPUNIT_TEST_FIXTURE(SdImportTestSmartArt, testRelayoutPlacesHierarchyNodesWhereTheImportDid)
{
    createSdImpressDoc("pptx/smartart-hierarchy3-two-parents.pptx");

    // The drawing that arrives with the document is where each node belongs.
    const std::vector<OUString> aNodes{ u"ParentA"_ustr, u"ChildA1"_ustr, u"ChildA2"_ustr,
                                        u"ParentB"_ustr, u"ChildB1"_ustr, u"ChildB2"_ustr };
    const uno::Reference<drawing::XShape> xImported(getShapeFromPage(0, 0), uno::UNO_QUERY);
    const std::vector<std::pair<OUString, ShapeBox>> aImported(readNodeBoxes(xImported, aNodes));

    const uno::Reference<drawing::XShape> xLaidOut(reLayoutDiagram());

    for (const auto& rNode : aImported)
        assertSameBox(OUStringToOString(rNode.first, RTL_TEXTENCODING_UTF8), rNode.second,
                      getShapeBoxByText(xLaidOut, rNode.first));
}

CPPUNIT_TEST_FIXTURE(SdImportTestSmartArt, testRelayoutDrawsABentConnectorToEachChild)
{
    createSdImpressDoc("pptx/smartart-hierarchy3-two-parents.pptx");

    const uno::Reference<drawing::XShape> xLaidOut(reLayoutDiagram());

    std::vector<uno::Reference<drawing::XShape>> aElbowShapes;
    collectShapesWithGeometry(xLaidOut, u"ooxml-bentConnector2"_ustr, aElbowShapes);
    CPPUNIT_ASSERT_EQUAL(size_t(4), aElbowShapes.size());

    std::vector<ShapeBox> aElbows;
    for (const uno::Reference<drawing::XShape>& rElbow : aElbowShapes)
        aElbows.push_back(getShapeBox(rElbow));

    const struct
    {
        OUString aParent;
        OUString aChild;
    } aBranches[] = { { u"ParentA"_ustr, u"ChildA1"_ustr }, { u"ParentA"_ustr, u"ChildA2"_ustr },
                      { u"ParentB"_ustr, u"ChildB1"_ustr }, { u"ParentB"_ustr, u"ChildB2"_ustr } };

    for (const auto& rBranch : aBranches)
    {
        const ShapeBox aParent(getShapeBoxByText(xLaidOut, rBranch.aParent));
        const ShapeBox aChild(getShapeBoxByText(xLaidOut, rBranch.aChild));
        const OString aWhat(OUStringToOString(rBranch.aChild, RTL_TEXTENCODING_UTF8) + " elbow");

        // The elbow reaches the left side of the child at the height of its middle.
        bool bReachesTheChild = false;
        for (const ShapeBox& rElbow : aElbows)
        {
            if (!isNear(rElbow.getBottom(), aChild.getMiddleY())
                || !isNear(rElbow.getRight(), aChild.nX))
                continue;

            bReachesTheChild = true;

            // It starts where the parent ends, and runs down the lane between the two.
            CPPUNIT_ASSERT_DOUBLES_EQUAL_MESSAGE(aWhat.getStr(),
                                                 static_cast<double>(aParent.getBottom()),
                                                 static_cast<double>(rElbow.nY), 15.0);
            const bool bElbowPosCompare(rElbow.nX > aParent.nX && rElbow.nX < aChild.nX);
            CPPUNIT_ASSERT_MESSAGE(aWhat.getStr(), bElbowPosCompare);
            break;
        }

        CPPUNIT_ASSERT_MESSAGE(aWhat.getStr(), bReachesTheChild);
    }
}

CPPUNIT_TEST_FIXTURE(SdImportTestSmartArt, testRelayoutPlacesProcessNodesWhereTheImportDid)
{
    createSdImpressDoc("pptx/smartart-hprocess9-four-nodes.pptx");

    // Four boxes standing in a row. The gaps between them came out wider than the layout asks for,
    // which carried every box further to the right than the one before it.
    const std::vector<OUString> aNodes{ u"Aaaa"_ustr, u"This\nIs a\nLink"_ustr, u"Cccc"_ustr,
                                        u"Dddd"_ustr };
    const uno::Reference<drawing::XShape> xImported(getShapeFromPage(0, 0), uno::UNO_QUERY);
    const std::vector<std::pair<OUString, ShapeBox>> aImported(readNodeBoxes(xImported, aNodes));

    const uno::Reference<drawing::XShape> xLaidOut(reLayoutDiagram());

    for (const auto& rNode : aImported)
        assertSameBox(OUStringToOString(rNode.first, RTL_TEXTENCODING_UTF8), rNode.second,
                      getShapeBoxByText(xLaidOut, rNode.first));
}

CPPUNIT_TEST_FIXTURE(SdImportTestSmartArt, testRelayoutShowsTheTextOfADrawnShapeOnce)
{
    // the drawing has one shape for the arrow and the hidden text node over it, with the
    // children's text in it
    createSdImpressDoc("pptx/smartart-drawing-shape-and-text-node.pptx");
    const OUString aChildren(u"Twenty-one\nTwenty-two"_ustr);
    CPPUNIT_ASSERT_EQUAL(sal_Int32(1),
                         countShapesByText(uno::Reference<drawing::XShape>(
                                               getShapeFromPage(0, 0), uno::UNO_QUERY),
                                           aChildren));

    // laid out again the text node shows the text, the arrow none
    CPPUNIT_ASSERT_EQUAL(sal_Int32(1), countShapesByText(reLayoutDiagram(), aChildren));
}

CPPUNIT_TEST_FIXTURE(SdImportTestSmartArt, testArrowDotStandsOverTheTopOfItsBox)
{
    // the dot at the tip of the arrow is centred a little above the top of its composite
    createSdImpressDoc("pptx/smartart-arrow-dot-above-its-box.pptx");
    std::vector<uno::Reference<drawing::XShape>> aEllipses;
    collectShapesWithGeometry(uno::Reference<drawing::XShape>(getShapeFromPage(0, 0),
                                                              uno::UNO_QUERY),
                              u"ooxml-ellipse"_ustr, aEllipses);
    CPPUNIT_ASSERT(!aEllipses.empty());

    // the dots are the smallest ellipses, the arrow's rows of them the topmost
    sal_Int32 nDot(SAL_MAX_INT32);
    for (const auto& xEllipse : aEllipses)
        nDot = std::min(nDot, xEllipse->getSize().Width);
    std::vector<sal_Int32> aRows;
    for (const auto& xEllipse : aEllipses)
        if (xEllipse->getSize().Width == nDot)
            aRows.push_back(xEllipse->getPosition().Y);
    std::sort(aRows.begin(), aRows.end());
    aRows.erase(std::unique(aRows.begin(), aRows.end(),
                            [](sal_Int32 nA, sal_Int32 nB) { return nB - nA < 5; }),
                aRows.end());
    CPPUNIT_ASSERT(aRows.size() >= 3);

    // the tip stands a step above the next row, as that row does above the one after it
    CPPUNIT_ASSERT_DOUBLES_EQUAL(double(aRows[2] - aRows[1]), double(aRows[1] - aRows[0]), 5.0);
}

CPPUNIT_TEST_FIXTURE(SdImportTestSmartArt, testRingArrowWithoutPadsRunsMostOfTheWay)
{
    // the arrows between the circles state no pads
    createSdImpressDoc("pptx/smartart-ring-arrow-without-pads.pptx");
    const uno::Reference<drawing::XShape> xDiagram(getShapeFromPage(0, 0), uno::UNO_QUERY);
    std::vector<uno::Reference<drawing::XShape>> aCircles, aArrows;
    collectShapesWithGeometry(xDiagram, u"ooxml-ellipse"_ustr, aCircles);
    collectShapesWithGeometry(xDiagram, u"ooxml-rightArrow"_ustr, aArrows);
    CPPUNIT_ASSERT_EQUAL(size_t(4), aCircles.size());
    CPPUNIT_ASSERT_EQUAL(size_t(4), aArrows.size());

    // the way between two neighbours, from edge to edge
    double fNearest(std::numeric_limits<double>::max());
    for (size_t a = 0; a < aCircles.size(); ++a)
        for (size_t b = a + 1; b < aCircles.size(); ++b)
        {
            const awt::Point aA(aCircles[a]->getPosition()), aB(aCircles[b]->getPosition());
            fNearest = std::min(fNearest, std::hypot(double(aA.X - aB.X), double(aA.Y - aB.Y)));
        }
    const double fWay(fNearest - aCircles[0]->getSize().Width);

    // 0.47 of it is left free, as for any connector without pads
    for (const auto& xArrow : aArrows)
        CPPUNIT_ASSERT_DOUBLES_EQUAL(0.53 * fWay, double(xArrow->getSize().Width), 0.01 * fWay);
}

CPPUNIT_TEST_FIXTURE(SdImportTestSmartArt, testAddedChildGetsTheSameConnectorLineAsItsSiblings)
{
    createSdImpressDoc("pptx/smartart-hierarchy3-two-parents.pptx");

    uno::Reference<drawing::XShape> xGroup(getShapeFromPage(0, 0), uno::UNO_QUERY);
    SdrObject* pDiagram(SdrObject::getSdrObjectFromXShape(xGroup));
    CPPUNIT_ASSERT(nullptr != pDiagram);
    CPPUNIT_ASSERT(pDiagram->isDiagram());

    const std::shared_ptr<svx::diagram::DiagramHelper_svx>& rHelper(pDiagram->getDiagramHelper());
    CPPUNIT_ASSERT(rHelper);

    // a node below the first of the two parents, which the shape that draws it names
    SdrObject* pParent(
        SdrObject::getSdrObjectFromXShape(findChildShapeByText(xGroup, u"ParentA"_ustr)));
    CPPUNIT_ASSERT(nullptr != pParent);

    CPPUNIT_ASSERT(!rHelper
                        ->addDiagramNode(u"NEW"_ustr, pDiagram->getSdrModelFromSdrObject(),
                                         pParent->getDiagramDataModelID(), /*bAsChild=*/true)
                        .isEmpty());
    rHelper->reLayout();

    // The elbow that reaches the node that was added is drawn like the ones that were there
    // already. A layout leaves the colour of a line to the Diagram and only the width and the
    // dash to the theme, so a shape that draws no line at all is what a Diagram that hands over
    // no colour ends up with.
    uno::Reference<drawing::XShape> xLaidOut(getShapeFromPage(0, 0), uno::UNO_QUERY);
    std::vector<uno::Reference<drawing::XShape>> aElbows;
    collectShapesWithGeometry(xLaidOut, u"ooxml-bentConnector2"_ustr, aElbows);
    CPPUNIT_ASSERT_EQUAL(size_t(5), aElbows.size());

    for (const uno::Reference<drawing::XShape>& rElbow : aElbows)
    {
        CPPUNIT_ASSERT(rElbow.is());

        drawing::LineStyle eLineStyle(drawing::LineStyle_NONE);
        rElbow->getPropertyValue(u"LineStyle"_ustr) >>= eLineStyle;
        CPPUNIT_ASSERT_EQUAL(drawing::LineStyle_SOLID, eLineStyle);

        CPPUNIT_ASSERT_EQUAL(aElbows.front()->getSize().Width, rElbow->getSize().Width);
        CPPUNIT_ASSERT_EQUAL(rElbow->getPropertyValue(u"LineWidth"_ustr),
                             uno::Reference<beans::XPropertySet>(aElbows.front(), uno::UNO_QUERY_THROW)
                                 ->getPropertyValue(u"LineWidth"_ustr));
        CPPUNIT_ASSERT_EQUAL(rElbow->getPropertyValue(u"LineColor"_ustr),
                             uno::Reference<beans::XPropertySet>(aElbows.front(), uno::UNO_QUERY_THROW)
                                 ->getPropertyValue(u"LineColor"_ustr));
    }
}

namespace
{
/// The height of a shape and the size of the letters of the text it holds.
struct BoxAndText
{
    sal_Int32 mnHeight = 0;
    float mfCharHeight = 0.0;
};

/// The layout lands a unit or two apart each time it runs, so heights are compared with that room.
void assertSameHeight(sal_Int32 nExpected, sal_Int32 nActual)
{
    CPPUNIT_ASSERT_MESSAGE(OString("expected height near "
                                   + OString::number(nExpected) + ", got "
                                   + OString::number(nActual)).getStr(),
                           std::abs(nExpected - nActual) <= 4);
}

BoxAndText readBoxAndText(const uno::Reference<drawing::XShape>& xDiagram, const OUString& rText)
{
    uno::Reference<drawing::XShape> xShape(findChildShapeByText(xDiagram, rText));
    CPPUNIT_ASSERT(xShape.is());

    BoxAndText aRetval;
    aRetval.mnHeight = xShape->getSize().Height;
    xShape->getPropertyValue(u"CharHeight"_ustr) >>= aRetval.mfCharHeight;

    // The text is shown at its size scaled by the shape's own fit to its box.
    double fFontScale(0.0);
    xShape->getPropertyValue(u"TextFitToSizeFontScale"_ustr) >>= fFontScale;
    if (fFontScale > 0.0)
        aRetval.mfCharHeight = static_cast<float>(aRetval.mfCharHeight * fFontScale / 100.0);

    return aRetval;
}
}

CPPUNIT_TEST_FIXTURE(SdImportTestSmartArt, testUndoOfAnAddedNodeBringsBackBoxesAndTextSizes)
{
    // A node that is added leaves the Diagram with one row more, so every row grows shorter and
    // the text in it smaller. Going back to the state before must undo both of those.
    createSdImpressDoc("pptx/smartart-hierarchy3-two-parents.pptx");

    uno::Reference<drawing::XShape> xDiagram(getShapeFromPage(0, 0), uno::UNO_QUERY);
    SdrObject* pDiagram(SdrObject::getSdrObjectFromXShape(xDiagram));
    CPPUNIT_ASSERT(nullptr != pDiagram);
    CPPUNIT_ASSERT(pDiagram->isDiagram());

    const std::shared_ptr<svx::diagram::DiagramHelper_svx>& rHelper(pDiagram->getDiagramHelper());
    CPPUNIT_ASSERT(rHelper);

    // The state is taken from the Diagram as it comes out of the file, which is where adding a
    // node takes it from as well.
    const BoxAndText aParentBefore(readBoxAndText(xDiagram, u"ParentA"_ustr));
    const BoxAndText aChildBefore(readBoxAndText(xDiagram, u"ChildB1"_ustr));

    // the state that going back lands on
    const std::shared_ptr<svx::diagram::DiagramDataState> aStateBefore(
        rHelper->extractDiagramDataState());

    SdrObject* pAnchor(
        SdrObject::getSdrObjectFromXShape(findChildShapeByText(xDiagram, u"ChildB1"_ustr)));
    CPPUNIT_ASSERT(nullptr != pAnchor);
    CPPUNIT_ASSERT(!rHelper
                        ->addDiagramNode(u"NEW"_ustr, pDiagram->getSdrModelFromSdrObject(),
                                         pAnchor->getDiagramDataModelID(), /*bAsChild=*/false)
                        .isEmpty());

    uno::Reference<drawing::XShape> xAdded(reLayoutDiagram());

    // The row that came along made every row shorter, and the text went with it. The node that was
    // added holds text of the same size as the ones beside it.
    const BoxAndText aParentAfterAdd(readBoxAndText(xAdded, u"ParentA"_ustr));
    const BoxAndText aChildAfterAdd(readBoxAndText(xAdded, u"ChildB1"_ustr));
    const BoxAndText aNewAfterAdd(readBoxAndText(xAdded, u"NEW"_ustr));

    CPPUNIT_ASSERT_LESS(aParentBefore.mnHeight, aParentAfterAdd.mnHeight);
    CPPUNIT_ASSERT_LESS(aChildBefore.mfCharHeight, aChildAfterAdd.mfCharHeight);
    CPPUNIT_ASSERT_EQUAL(aChildAfterAdd.mfCharHeight, aNewAfterAdd.mfCharHeight);

    // what undoing the node that was added does
    rHelper->applyDiagramDataState(aStateBefore);
    uno::Reference<drawing::XShape> xUndone(reLayoutDiagram());

    // Every shape covers what it covered before and holds text of the size it held, so that going
    // back and forth over the same node leaves the Diagram as it was.
    const BoxAndText aParentAfterUndo(readBoxAndText(xUndone, u"ParentA"_ustr));
    const BoxAndText aChildAfterUndo(readBoxAndText(xUndone, u"ChildB1"_ustr));

    assertSameHeight(aParentBefore.mnHeight, aParentAfterUndo.mnHeight);
    assertSameHeight(aChildBefore.mnHeight, aChildAfterUndo.mnHeight);
    CPPUNIT_ASSERT_EQUAL(aParentBefore.mfCharHeight, aParentAfterUndo.mfCharHeight);
    CPPUNIT_ASSERT_EQUAL(aChildBefore.mfCharHeight, aChildAfterUndo.mfCharHeight);
}

namespace
{
// the shapes the Diagram holds at its top level
std::vector<uno::Reference<drawing::XShape>> topLevelShapes(const uno::Reference<drawing::XShape>& xDiagram)
{
    uno::Reference<drawing::XShapes> xShapes(xDiagram, uno::UNO_QUERY_THROW);
    std::vector<uno::Reference<drawing::XShape>> aShapes;
    for (sal_Int32 n = 0; n < xShapes->getCount(); ++n)
        aShapes.emplace_back(xShapes->getByIndex(n), uno::UNO_QUERY_THROW);
    return aShapes;
}

uno::Reference<cpo::xml::dom::XDocument> domOf(const svx::diagram::DiagramHelper_svx& rHelper,
                                          svx::diagram::DomMapFlag eFlag)
{
    uno::Reference<cpo::xml::dom::XDocument> xDom;
    rHelper.getOOXDomValue(eFlag) >>= xDom;
    return xDom;
}
}

CPPUNIT_TEST_FIXTURE(SdImportTestSmartArt, testUndoOfAnAddedNodeBringsBackTheLoadedDiagram)
{
    // Going back from a node that was added gives the Diagram as it came out of the file: the
    // same shapes, and the parts of the file that saving writes out again unchanged.
    createSdImpressDoc("pptx/smartart-hierarchy3-two-parents.pptx");

    uno::Reference<drawing::XShape> xDiagram(getShapeFromPage(0, 0), uno::UNO_QUERY);
    SdrObject* pDiagram(SdrObject::getSdrObjectFromXShape(xDiagram));
    CPPUNIT_ASSERT(nullptr != pDiagram);
    const std::shared_ptr<svx::diagram::DiagramHelper_svx>& rHelper(pDiagram->getDiagramHelper());
    CPPUNIT_ASSERT(rHelper);
    SdrModel& rModel(pDiagram->getSdrModelFromSdrObject());
    rModel.EnableUndo(true);

    const std::vector<uno::Reference<drawing::XShape>> aLoaded(topLevelShapes(xDiagram));
    const uno::Reference<cpo::xml::dom::XDocument> xData(
        domOf(*rHelper, svx::diagram::DomMapFlag::OOXData));
    const uno::Reference<cpo::xml::dom::XDocument> xDrawing(
        domOf(*rHelper, svx::diagram::DomMapFlag::OOXDrawing));
    CPPUNIT_ASSERT(xData.is());
    CPPUNIT_ASSERT(xDrawing.is());
    std::vector<awt::Rectangle> aBoxes;
    for (const uno::Reference<drawing::XShape>& rShape : aLoaded)
        aBoxes.emplace_back(rShape->getPosition().X, rShape->getPosition().Y,
                            rShape->getSize().Width, rShape->getSize().Height);

    const auto aAssertLoaded = [&]() {
        const std::vector<uno::Reference<drawing::XShape>> aNow(topLevelShapes(xDiagram));
        CPPUNIT_ASSERT_EQUAL(aLoaded.size(), aNow.size());
        for (size_t n = 0; n < aLoaded.size(); ++n)
        {
            CPPUNIT_ASSERT_EQUAL(aLoaded[n], aNow[n]);
            CPPUNIT_ASSERT_EQUAL(aBoxes[n].X, aNow[n]->getPosition().X);
            CPPUNIT_ASSERT_EQUAL(aBoxes[n].Y, aNow[n]->getPosition().Y);
            CPPUNIT_ASSERT_EQUAL(aBoxes[n].Width, aNow[n]->getSize().Width);
            CPPUNIT_ASSERT_EQUAL(aBoxes[n].Height, aNow[n]->getSize().Height);
        }
        CPPUNIT_ASSERT_EQUAL(xData, domOf(*rHelper, svx::diagram::DomMapFlag::OOXData));
        CPPUNIT_ASSERT_EQUAL(xDrawing, domOf(*rHelper, svx::diagram::DomMapFlag::OOXDrawing));
    };

    SdrObject* pAnchor(
        SdrObject::getSdrObjectFromXShape(findChildShapeByText(xDiagram, u"ChildB1"_ustr)));
    CPPUNIT_ASSERT(nullptr != pAnchor);
    CPPUNIT_ASSERT(!rHelper->addDiagramNode(u"NEW"_ustr, rModel, pAnchor->getDiagramDataModelID(),
                                            /*bAsChild=*/false)
                        .isEmpty());
    rHelper->reLayout();

    // the changed Diagram has no part of the file left to write out as it was
    CPPUNIT_ASSERT(findChildShapeByText(xDiagram, u"NEW"_ustr).is());
    CPPUNIT_ASSERT(!domOf(*rHelper, svx::diagram::DomMapFlag::OOXData).is());
    CPPUNIT_ASSERT(!domOf(*rHelper, svx::diagram::DomMapFlag::OOXDrawing).is());

    SfxUndoManager* pUndoManager(getSdDocShell()->GetUndoManager());
    pUndoManager->Undo();
    aAssertLoaded();

    // forth and back again
    pUndoManager->Redo();
    CPPUNIT_ASSERT(findChildShapeByText(xDiagram, u"NEW"_ustr).is());
    CPPUNIT_ASSERT(!domOf(*rHelper, svx::diagram::DomMapFlag::OOXData).is());
    pUndoManager->Undo();
    aAssertLoaded();
}

CPPUNIT_TEST_FIXTURE(SdImportTestSmartArt, testUndoOfAColourBeforeAnAddedNodeReachesTheShape)
{
    // A colour given to a node before another node was added goes away again when both are undone.
    createSdImpressDoc("pptx/smartart-hierarchy3-two-parents.pptx");

    uno::Reference<drawing::XShape> xDiagram(getShapeFromPage(0, 0), uno::UNO_QUERY);
    SdrObject* pDiagram(SdrObject::getSdrObjectFromXShape(xDiagram));
    CPPUNIT_ASSERT(nullptr != pDiagram);
    const std::shared_ptr<svx::diagram::DiagramHelper_svx>& rHelper(pDiagram->getDiagramHelper());
    CPPUNIT_ASSERT(rHelper);
    SdrModel& rModel(pDiagram->getSdrModelFromSdrObject());
    rModel.EnableUndo(true);

    const auto aColourOf = [&](const OUString& rText) {
        uno::Reference<beans::XPropertySet> xShape(findChildShapeByText(xDiagram, rText),
                                                   uno::UNO_QUERY_THROW);
        return xShape->getPropertyValue(u"FillColor"_ustr).get<sal_Int32>();
    };
    const sal_Int32 nLoaded(aColourOf(u"ChildB1"_ustr));
    CPPUNIT_ASSERT(nLoaded != sal_Int32(COL_LIGHTRED));

    // the colour as a view gives it, with its undo
    SdrObject* pChild(
        SdrObject::getSdrObjectFromXShape(findChildShapeByText(xDiagram, u"ChildB1"_ustr)));
    CPPUNIT_ASSERT(nullptr != pChild);
    rModel.AddUndo(rModel.GetSdrUndoFactory().CreateUndoAttrObject(*pChild));
    pChild->SetMergedItem(XFillColorItem(OUString(), COL_LIGHTRED));
    CPPUNIT_ASSERT_EQUAL(sal_Int32(COL_LIGHTRED), aColourOf(u"ChildB1"_ustr));

    CPPUNIT_ASSERT(!rHelper->addDiagramNode(u"NEW"_ustr, rModel, pChild->getDiagramDataModelID(),
                                            /*bAsChild=*/false)
                        .isEmpty());
    rHelper->reLayout();
    CPPUNIT_ASSERT_EQUAL(sal_Int32(COL_LIGHTRED), aColourOf(u"ChildB1"_ustr));

    SfxUndoManager* pUndoManager(getSdDocShell()->GetUndoManager());
    pUndoManager->Undo();
    CPPUNIT_ASSERT(!findChildShapeByText(xDiagram, u"NEW"_ustr).is());
    CPPUNIT_ASSERT_EQUAL(sal_Int32(COL_LIGHTRED), aColourOf(u"ChildB1"_ustr));
    pUndoManager->Undo();
    CPPUNIT_ASSERT_EQUAL(nLoaded, aColourOf(u"ChildB1"_ustr));
}

CPPUNIT_TEST_FIXTURE(SdImportTestSmartArt, testUndoOfAColourBringsBackTheLoadedParts)
{
    // A colour drops the parts of the file that saving would write out unchanged, and its undo
    // brings them back.
    createSdImpressDoc("pptx/smartart-hierarchy3-two-parents.pptx");

    uno::Reference<drawing::XShape> xDiagram(getShapeFromPage(0, 0), uno::UNO_QUERY);
    SdrObject* pDiagram(SdrObject::getSdrObjectFromXShape(xDiagram));
    CPPUNIT_ASSERT(nullptr != pDiagram);
    const std::shared_ptr<svx::diagram::DiagramHelper_svx>& rHelper(pDiagram->getDiagramHelper());
    CPPUNIT_ASSERT(rHelper);
    SdrModel& rModel(pDiagram->getSdrModelFromSdrObject());
    rModel.EnableUndo(true);

    const uno::Reference<cpo::xml::dom::XDocument> xData(
        domOf(*rHelper, svx::diagram::DomMapFlag::OOXData));
    const uno::Reference<cpo::xml::dom::XDocument> xDrawing(
        domOf(*rHelper, svx::diagram::DomMapFlag::OOXDrawing));
    CPPUNIT_ASSERT(xData.is());
    CPPUNIT_ASSERT(xDrawing.is());

    // the colour as a view gives it, in a bracket with its undo
    SdrObject* pChild(
        SdrObject::getSdrObjectFromXShape(findChildShapeByText(xDiagram, u"ChildB1"_ustr)));
    CPPUNIT_ASSERT(nullptr != pChild);
    rModel.BegUndo();
    rModel.AddUndo(rModel.GetSdrUndoFactory().CreateUndoAttrObject(*pChild));
    pChild->SetMergedItem(XFillColorItem(OUString(), COL_LIGHTRED));
    rModel.EndUndo();
    CPPUNIT_ASSERT(!domOf(*rHelper, svx::diagram::DomMapFlag::OOXData).is());
    CPPUNIT_ASSERT(!domOf(*rHelper, svx::diagram::DomMapFlag::OOXDrawing).is());

    SfxUndoManager* pUndoManager(getSdDocShell()->GetUndoManager());
    pUndoManager->Undo();
    CPPUNIT_ASSERT_EQUAL(xData, domOf(*rHelper, svx::diagram::DomMapFlag::OOXData));
    CPPUNIT_ASSERT_EQUAL(xDrawing, domOf(*rHelper, svx::diagram::DomMapFlag::OOXDrawing));

    pUndoManager->Redo();
    CPPUNIT_ASSERT(!domOf(*rHelper, svx::diagram::DomMapFlag::OOXData).is());
    CPPUNIT_ASSERT(!domOf(*rHelper, svx::diagram::DomMapFlag::OOXDrawing).is());
}

CPPUNIT_TEST_FIXTURE(SdImportTestSmartArt, testRegenerateIsOneUndoStep)
{
    // Regenerate on its own can be undone, and after a node was added it goes back together with
    // the node.
    createSdImpressDoc("pptx/smartart-hierarchy3-two-parents.pptx");
    SdXImpressDocument* pDocument(dynamic_cast<SdXImpressDocument*>(mxComponent.get()));
    CPPUNIT_ASSERT(pDocument);
    SdrView* pView(pDocument->GetDocShell()->GetViewShell()->GetView());
    CPPUNIT_ASSERT(pView);

    uno::Reference<drawing::XShape> xDiagram(getShapeFromPage(0, 0), uno::UNO_QUERY);
    SdrObject* pDiagram(SdrObject::getSdrObjectFromXShape(xDiagram));
    CPPUNIT_ASSERT(nullptr != pDiagram);
    const std::shared_ptr<svx::diagram::DiagramHelper_svx>& rHelper(pDiagram->getDiagramHelper());
    CPPUNIT_ASSERT(rHelper);
    SdrModel& rModel(pDiagram->getSdrModelFromSdrObject());
    SfxUndoManager* pUndoManager(getSdDocShell()->GetUndoManager());
    const std::vector<uno::Reference<drawing::XShape>> aLoaded(topLevelShapes(xDiagram));
    const uno::Reference<cpo::xml::dom::XDocument> xDrawing(
        domOf(*rHelper, svx::diagram::DomMapFlag::OOXDrawing));
    CPPUNIT_ASSERT(xDrawing.is());

    const auto aRegenerate = [&]() {
        pView->UnmarkAll();
        pView->MarkObj(pDiagram, pView->GetSdrPageView());
        dispatchCommand(mxComponent, u".uno:RegenerateDiagram"_ustr, {});
        Scheduler::ProcessEventsToIdle();
    };
    const auto aAssertLoaded = [&]() {
        const std::vector<uno::Reference<drawing::XShape>> aNow(topLevelShapes(xDiagram));
        CPPUNIT_ASSERT_EQUAL(aLoaded.size(), aNow.size());
        for (size_t n = 0; n < aLoaded.size(); ++n)
            CPPUNIT_ASSERT_EQUAL(aLoaded[n], aNow[n]);
        CPPUNIT_ASSERT_EQUAL(xDrawing, domOf(*rHelper, svx::diagram::DomMapFlag::OOXDrawing));
    };

    const size_t nLoaded(pUndoManager->GetUndoActionCount());
    aRegenerate();
    CPPUNIT_ASSERT_EQUAL(nLoaded + 1, pUndoManager->GetUndoActionCount());
    CPPUNIT_ASSERT(aLoaded[0] != topLevelShapes(xDiagram)[0]);
    pUndoManager->Undo();
    aAssertLoaded();

    SdrObject* pAnchor(
        SdrObject::getSdrObjectFromXShape(findChildShapeByText(xDiagram, u"ChildB1"_ustr)));
    CPPUNIT_ASSERT(nullptr != pAnchor);
    CPPUNIT_ASSERT(!rHelper->addDiagramNode(u"NEW"_ustr, rModel, pAnchor->getDiagramDataModelID(),
                                            /*bAsChild=*/false)
                        .isEmpty());
    aRegenerate();
    CPPUNIT_ASSERT(findChildShapeByText(xDiagram, u"NEW"_ustr).is());
    CPPUNIT_ASSERT_EQUAL(nLoaded + 1, pUndoManager->GetUndoActionCount());
    pUndoManager->Undo();
    aAssertLoaded();
}

CPPUNIT_TEST_FIXTURE(SdImportTestSmartArt, testNodeTextShrinksToItsBoxOnAFreshlyLoadedDiagram)
{
    createSdImpressDoc("pptx/smartart-hierarchy3-two-parents.pptx");

    uno::Reference<drawing::XShape> xDiagram(getShapeFromPage(0, 0), uno::UNO_QUERY);
    SdrObjGroup* pGroup(dynamic_cast<SdrObjGroup*>(SdrObject::getSdrObjectFromXShape(xDiagram)));
    CPPUNIT_ASSERT(nullptr != pGroup);

    SdrObjListIter aIter(*pGroup, SdrIterMode::DeepNoGroups);
    sal_Int32 nNodes(0);

    while (aIter.IsMore())
    {
        SdrObject* pCandidate(aIter.Next());

        if (nullptr == pCandidate || nullptr == pCandidate->GetOutlinerParaObject()
            || pCandidate->getDiagramDataModelID().isEmpty())
            continue;

        ++nNodes;

        // A Diagram that comes straight out of a file gives the same answer about its text as one
        // whose shapes were just built again, so text shrinks to its box while it is typed in
        // either case. The drawing that the file carries as a fallback states no such thing.
        CPPUNIT_ASSERT_EQUAL(
            static_cast<sal_Int32>(drawing::TextFitToSizeType_AUTOFIT),
            static_cast<sal_Int32>(pCandidate->GetMergedItem(SDRATTR_TEXT_FITTOSIZE).GetValue()));
        CPPUNIT_ASSERT(!pCandidate->GetMergedItem(SDRATTR_TEXT_AUTOGROWHEIGHT).GetValue());
    }

    CPPUNIT_ASSERT_EQUAL(sal_Int32(6), nNodes);
}

CPPUNIT_TEST_FIXTURE(SdImportTestSmartArt, testEachNodeReadsBackTheTextItHolds)
{
    createSdImpressDoc("pptx/Bullet_Timeline_one_Event.pptx");

    uno::Reference<drawing::XShape> xDiagram(getShapeFromPage(0, 0), uno::UNO_QUERY);
    SdrObject* pDiagram(SdrObject::getSdrObjectFromXShape(xDiagram));
    CPPUNIT_ASSERT(nullptr != pDiagram);

    const std::shared_ptr<svx::diagram::DiagramHelper_svx>& rHelper(pDiagram->getDiagramHelper());
    CPPUNIT_ASSERT(rHelper);

    // The layout of this file builds ten shapes for the node that holds "Birth" and gives every
    // one of them that node as its association, so a node reads back the text it holds only when
    // the shape showing it is the one the presOf connection names.
    const std::vector<std::pair<OUString, OUString>> aTopLevel(
        rHelper->getDiagramChildren(EMPTY_OUSTRING));
    CPPUNIT_ASSERT_EQUAL(size_t(1), aTopLevel.size());
    CPPUNIT_ASSERT_EQUAL(u"Birth"_ustr, aTopLevel[0].second);

    // The node below it is named in no association at all.
    const std::vector<std::pair<OUString, OUString>> aBelow(
        rHelper->getDiagramChildren(aTopLevel[0].first));
    CPPUNIT_ASSERT_EQUAL(size_t(1), aBelow.size());
    CPPUNIT_ASSERT_EQUAL(u"coming to family"_ustr, aBelow[0].second);
}

CPPUNIT_TEST_FIXTURE(SdImportTestSmartArt, testNodeKeepsItsParagraphsInASharedShape)
{
    createSdImpressDoc("pptx/smartart-shared-shape-paragraphs.pptx");

    // one shape shows the children of a node, and the first child has two paragraphs
    const auto aChildTexts = [this]() {
        uno::Reference<drawing::XShape> xDiagram(getShapeFromPage(0, 0), uno::UNO_QUERY);
        SdrObject* pDiagram(SdrObject::getSdrObjectFromXShape(xDiagram));
        CPPUNIT_ASSERT(nullptr != pDiagram);
        const std::shared_ptr<svx::diagram::DiagramHelper_svx>& rHelper(
            pDiagram->getDiagramHelper());
        CPPUNIT_ASSERT(rHelper);
        const std::vector<std::pair<OUString, OUString>> aTopLevel(
            rHelper->getDiagramChildren(EMPTY_OUSTRING));
        CPPUNIT_ASSERT(!aTopLevel.empty());
        std::vector<OUString> aTexts;
        for (const std::pair<OUString, OUString>& rChild :
             rHelper->getDiagramChildren(aTopLevel[0].first))
            aTexts.push_back(rChild.second);
        return aTexts;
    };

    const OUString aFirst(u"Eleven and twelve and thirteen and fourteen and fifteen and sixteen "
                          "and seventeen"_ustr);
    const std::vector<OUString> aExpected{ aFirst + "\n" + aFirst, u"Twelve"_ustr,
                                           u"Thirteen"_ustr };
    CPPUNIT_ASSERT_EQUAL(aExpected.size(), aChildTexts().size());
    for (size_t n = 0; n < aExpected.size(); ++n)
        CPPUNIT_ASSERT_EQUAL(aExpected[n], aChildTexts()[n]);

    // the next child still starts after both paragraphs once the file is written again
    saveAndReload(TestFilter::PPTX);
    CPPUNIT_ASSERT_EQUAL(aExpected.size(), aChildTexts().size());
    for (size_t n = 0; n < aExpected.size(); ++n)
        CPPUNIT_ASSERT_EQUAL(aExpected[n], aChildTexts()[n]);
}

namespace
{
// the shape of the Diagram whose text starts with rStart
SdrObject* findShapeByTextStart(SdrObject& rDiagram, std::u16string_view rStart)
{
    SdrObjListIter aIter(rDiagram, SdrIterMode::DeepNoGroups);
    while (aIter.IsMore())
    {
        SdrObject* pCandidate(aIter.Next());
        uno::Reference<text::XText> xText(pCandidate->getUnoShape(), uno::UNO_QUERY);
        if (xText.is() && xText->getString().startsWith(rStart))
            return pCandidate;
    }
    return nullptr;
}

// the texts of the nodes below the first node at the top level
std::vector<OUString> textsBelowFirstNode(const svx::diagram::DiagramHelper_svx& rHelper)
{
    const std::vector<std::pair<OUString, OUString>> aTopLevel(
        rHelper.getDiagramChildren(EMPTY_OUSTRING));
    CPPUNIT_ASSERT(!aTopLevel.empty());
    std::vector<OUString> aTexts;
    for (const std::pair<OUString, OUString>& rChild :
         rHelper.getDiagramChildren(aTopLevel[0].first))
        aTexts.push_back(rChild.second);
    return aTexts;
}
}

CPPUNIT_TEST_FIXTURE(SdImportTestSmartArt, testParagraphTypedIntoASharedShapeIsANode)
{
    createSdImpressDoc("pptx/smartart-shared-shape-paragraphs.pptx");

    SdrObject* pDiagram(SdrObject::getSdrObjectFromXShape(getShapeFromPage(0, 0)));
    CPPUNIT_ASSERT(nullptr != pDiagram);
    const std::shared_ptr<svx::diagram::DiagramHelper_svx>& rHelper(pDiagram->getDiagramHelper());
    CPPUNIT_ASSERT(rHelper);
    SdrModel& rModel(pDiagram->getSdrModelFromSdrObject());
    rModel.EnableUndo(true);

    // one shape shows the children Eleven (of two paragraphs), Twelve and Thirteen
    SdrObject* pShared(findShapeByTextStart(*pDiagram, u"Eleven"));
    CPPUNIT_ASSERT(nullptr != pShared);
    uno::Reference<text::XText> xText(pShared->getUnoShape(), uno::UNO_QUERY);
    const OUString aFirst(u"Eleven and twelve and thirteen and fourteen and fifteen and sixteen "
                          "and seventeen"_ustr);
    const OUString aBefore(xText->getString());

    // Enter after Twelve and a new paragraph, as typed into the shape
    rHelper->textEditEnding(*pShared);
    xText->setString(aFirst + "\n" + aFirst + "\nTwelve\nNew\nThirteen");
    rHelper->textEditEnded(*pShared, rModel, true);

    const std::vector<OUString> aExpected{ aFirst + "\n" + aFirst, u"Twelve"_ustr, u"New"_ustr,
                                           u"Thirteen"_ustr };
    CPPUNIT_ASSERT_EQUAL(aExpected.size(), textsBelowFirstNode(*rHelper).size());
    for (size_t n = 0; n < aExpected.size(); ++n)
        CPPUNIT_ASSERT_EQUAL(aExpected[n], textsBelowFirstNode(*rHelper)[n]);

    // one undo brings back the three children and the text from before
    getSdDocShell()->GetUndoManager()->Undo();
    CPPUNIT_ASSERT_EQUAL(size_t(3), textsBelowFirstNode(*rHelper).size());
    pShared = findShapeByTextStart(*pDiagram, u"Eleven");
    CPPUNIT_ASSERT(nullptr != pShared);
    xText.set(pShared->getUnoShape(), uno::UNO_QUERY);
    CPPUNIT_ASSERT_EQUAL(aBefore, xText->getString());

    // the line Thirteen taken out takes its node with it
    rHelper->textEditEnding(*pShared);
    xText->setString(aFirst + "\n" + aFirst + "\nTwelve");
    rHelper->textEditEnded(*pShared, rModel, true);
    const std::vector<OUString> aLeft(textsBelowFirstNode(*rHelper));
    CPPUNIT_ASSERT_EQUAL(size_t(2), aLeft.size());
    CPPUNIT_ASSERT_EQUAL(OUString(aFirst + "\n" + aFirst), aLeft[0]);
    CPPUNIT_ASSERT_EQUAL(u"Twelve"_ustr, aLeft[1]);
}

CPPUNIT_TEST_FIXTURE(SdImportTestSmartArt, testTypingIntoASharedShapeChangesItsNodes)
{
    // the text edit goes by the nodes with the advanced Diagram features only
    if (!SdrObject::useAdvancedDiagramFeatures())
        return;

    createSdImpressDoc("pptx/smartart-shared-shape-paragraphs.pptx");
    SdXImpressDocument* pDocument(dynamic_cast<SdXImpressDocument*>(mxComponent.get()));
    CPPUNIT_ASSERT(pDocument);
    SdrView* pView(pDocument->GetDocShell()->GetViewShell()->GetView());
    CPPUNIT_ASSERT(pView);

    SdrObject* pDiagram(SdrObject::getSdrObjectFromXShape(getShapeFromPage(0, 0)));
    CPPUNIT_ASSERT(nullptr != pDiagram);
    const std::shared_ptr<svx::diagram::DiagramHelper_svx>& rHelper(pDiagram->getDiagramHelper());
    CPPUNIT_ASSERT(rHelper);
    const OUString aFirst(u"Eleven and twelve and thirteen and fourteen and fifteen and sixteen "
                          "and seventeen"_ustr);

    // the shape shows Eleven in paragraphs 0 and 1, Twelve in 2 and Thirteen in 3
    const auto aEdit = [&](const ESelection& rSelection, std::u16string_view rText) {
        SdrObject* pShared(findShapeByTextStart(*pDiagram, u"Eleven"));
        CPPUNIT_ASSERT(nullptr != pShared);
        Scheduler::ProcessEventsToIdle();
        pView->SdrBeginTextEdit(pShared);
        CPPUNIT_ASSERT(pView->IsTextEdit());
        EditView& rEditView(pView->GetTextEditOutlinerView()->GetEditView());
        rEditView.SetSelection(rSelection);
        if (rText.empty())
            rEditView.DeleteSelected();
        else
            rEditView.InsertText(OUString(rText));
        pView->SdrEndTextEdit();
        Scheduler::ProcessEventsToIdle();
    };

    // Enter after Twelve and New
    aEdit(ESelection(2, 6), u"\nNew");
    const std::vector<OUString> aAdded(textsBelowFirstNode(*rHelper));
    CPPUNIT_ASSERT_EQUAL(size_t(4), aAdded.size());
    CPPUNIT_ASSERT_EQUAL(OUString(aFirst + "\n" + aFirst), aAdded[0]);
    CPPUNIT_ASSERT_EQUAL(u"Twelve"_ustr, aAdded[1]);
    CPPUNIT_ASSERT_EQUAL(u"New"_ustr, aAdded[2]);
    CPPUNIT_ASSERT_EQUAL(u"Thirteen"_ustr, aAdded[3]);

    // one undo takes the node and the paragraph back
    pDocument->GetDocShell()->GetUndoManager()->Undo();
    Scheduler::ProcessEventsToIdle();
    const std::vector<OUString> aUndone(textsBelowFirstNode(*rHelper));
    CPPUNIT_ASSERT_EQUAL(size_t(3), aUndone.size());
    CPPUNIT_ASSERT_EQUAL(u"Twelve"_ustr, aUndone[1]);
    CPPUNIT_ASSERT_EQUAL(u"Thirteen"_ustr, aUndone[2]);

    // the line Thirteen with its paragraph break taken out
    aEdit(ESelection(2, 6, 3, 8), u"");
    const std::vector<OUString> aLeft(textsBelowFirstNode(*rHelper));
    CPPUNIT_ASSERT_EQUAL(size_t(2), aLeft.size());
    CPPUNIT_ASSERT_EQUAL(u"Twelve"_ustr, aLeft[1]);
}

CPPUNIT_TEST_FIXTURE(SdImportTestSmartArt, testNodeReadsItsTextWhenMoreThanOneShapeIsNamedForIt)
{
    createSdImpressDoc("pptx/Horizontal_Organization_Chart.pptx");

    uno::Reference<drawing::XShape> xDiagram(getShapeFromPage(0, 0), uno::UNO_QUERY);
    SdrObject* pDiagram(SdrObject::getSdrObjectFromXShape(xDiagram));
    CPPUNIT_ASSERT(nullptr != pDiagram);

    const std::shared_ptr<svx::diagram::DiagramHelper_svx>& rHelper(pDiagram->getDiagramHelper());
    CPPUNIT_ASSERT(rHelper);

    std::vector<OUString> aTexts;
    collectDiagramTexts(*rHelper, EMPTY_OUSTRING, aTexts);

    // Two shapes are identified for every node here, one representing its text and one drawing
    // the line to it, and the file writes the two in no fixed order. Every node still returns its
    // own text, whichever of the two the file writes first.
    CPPUNIT_ASSERT_EQUAL(size_t(6), aTexts.size());

    for (const OUString& rExpected : { u"One"_ustr, u"Two"_ustr, u"Eleven"_ustr, u"Twelve"_ustr,
                                       u"Assistent"_ustr, u"Sekret\u00e4rin"_ustr })
    {
        CPPUNIT_ASSERT_MESSAGE(OUStringToOString(rExpected, RTL_TEXTENCODING_UTF8).getStr(),
                               std::find(aTexts.begin(), aTexts.end(), rExpected) != aTexts.end());
    }
}

CPPUNIT_TEST_FIXTURE(SdImportTestSmartArt, testEachNodeGetsItsOwnParagraphOfASharedShape)
{
    createSdImpressDoc("pptx/Bar_List.pptx");

    uno::Reference<drawing::XShape> xDiagram(getShapeFromPage(0, 0), uno::UNO_QUERY);
    SdrObject* pDiagram(SdrObject::getSdrObjectFromXShape(xDiagram));
    CPPUNIT_ASSERT(nullptr != pDiagram);

    const std::shared_ptr<svx::diagram::DiagramHelper_svx>& rHelper(pDiagram->getDiagramHelper());
    CPPUNIT_ASSERT(rHelper);

    std::vector<OUString> aTexts;
    collectDiagramTexts(*rHelper, EMPTY_OUSTRING, aTexts);

    // One shape represents four of these Points, one paragraph of it each, and two more shapes
    // represent three each. A Point that reads the whole shape gets the text of its neighbours
    // with it, so every Point gets the paragraph that mnDestOrder gives it. "Three" is
    // represented by a shape of its own and keeps all of it.
    const std::vector<OUString> aExpected{ u"One"_ustr,         u"Eleven"_ustr,
                                           u"Twelve"_ustr,      u"Thirteen"_ustr,
                                           u"Two"_ustr,         u"Twenty-one"_ustr,
                                           u"Twenty-two"_ustr,  u"Three"_ustr,
                                           u"Four"_ustr,        u"Forty-one"_ustr,
                                           u"Forty-two"_ustr };

    CPPUNIT_ASSERT_EQUAL(aExpected.size(), aTexts.size());

    for (size_t a(0); a < aExpected.size(); a++)
        CPPUNIT_ASSERT_EQUAL(aExpected[a], aTexts[a]);
}

CPPUNIT_TEST_FIXTURE(SdImportTestSmartArt, testNodeTakesTheShapeThatHoldsTextWhenSeveralAreDrawn)
{
    createSdImpressDoc("pptx/Segmented_Cycle_oneColor.pptx");

    uno::Reference<drawing::XShape> xDiagram(getShapeFromPage(0, 0), uno::UNO_QUERY);
    SdrObject* pDiagram(SdrObject::getSdrObjectFromXShape(xDiagram));
    CPPUNIT_ASSERT(nullptr != pDiagram);

    const std::shared_ptr<svx::diagram::DiagramHelper_svx>& rHelper(pDiagram->getDiagramHelper());
    CPPUNIT_ASSERT(rHelper);

    std::vector<OUString> aTexts;
    collectDiagramTexts(*rHelper, EMPTY_OUSTRING, aTexts);

    // Two shapes are drawn for every node of this file, one holding the text of it and its
    // siblings and one drawing the segment around them, and the file names the two in no fixed
    // order. Being drawn tells them apart in no way, so the shape that holds text is taken.
    const std::vector<OUString> aExpected{ u"One"_ustr,        u"Eleven"_ustr,
                                           u"Twelve"_ustr,     u"Thirteen"_ustr,
                                           u"Two"_ustr,        u"Twenty-one"_ustr,
                                           u"Twenty-two"_ustr, u"Three"_ustr,
                                           u"Four"_ustr,       u"Forty-one"_ustr,
                                           u"Forty-two"_ustr,  u"Five"_ustr };

    CPPUNIT_ASSERT_EQUAL(aExpected.size(), aTexts.size());

    for (size_t a(0); a < aExpected.size(); a++)
        CPPUNIT_ASSERT_EQUAL(aExpected[a], aTexts[a]);
}

CPPUNIT_TEST_FIXTURE(SdImportTestSmartArt, testNodeTextsAfterOdpRoundTrip)
{
    // The node texts the Diagram dialog lists come back from ODP too, where the Diagram is built
    // from the data it saved.
    osl_setEnvironment(u"ACTIVATE_ADVANCED_DIAGRAM_FEATURES"_ustr.pData, u"1"_ustr.pData);
    comphelper::ScopeGuard aGuard(
        [] { osl_clearEnvironment(u"ACTIVATE_ADVANCED_DIAGRAM_FEATURES"_ustr.pData); });
    createSdImpressDoc("pptx/smartart-snake-rows.pptx");
    saveAndReload(TestFilter::ODP);

    uno::Reference<drawing::XShape> xDiagram(getShapeFromPage(0, 0), uno::UNO_QUERY);
    SdrObject* pDiagram(SdrObject::getSdrObjectFromXShape(xDiagram));
    CPPUNIT_ASSERT(nullptr != pDiagram);
    const std::shared_ptr<svx::diagram::DiagramHelper_svx>& rHelper(pDiagram->getDiagramHelper());
    CPPUNIT_ASSERT(rHelper);

    std::vector<OUString> aTexts;
    collectDiagramTexts(*rHelper, OUString(), aTexts);
    CPPUNIT_ASSERT_EQUAL(size_t(12), aTexts.size());
    CPPUNIT_ASSERT_EQUAL(u"Parent 1"_ustr, aTexts[0]);
    CPPUNIT_ASSERT_EQUAL(u"Child 6"_ustr, aTexts[11]);
}

CPPUNIT_TEST_FIXTURE(SdImportTestSmartArt, testArrowMarginsAndTheFontOfTheTextsBelow)
{
    // the arrows state rMarg in points and bMarg as part of their height, the texts
    // below an arrow are at most as large as its text
    createSdImpressDoc("pptx/smartart-increasing-arrows-margins.pptx");
    uno::Reference<drawing::XShape> xDiagram(getShapeFromPage(0, 0), uno::UNO_QUERY);

    uno::Reference<drawing::XShape> xArrow(findChildShapeByText(xDiagram, u"One"_ustr));
    CPPUNIT_ASSERT(xArrow.is());
    uno::Reference<beans::XPropertySet> xArrowProperties(xArrow, uno::UNO_QUERY_THROW);
    // "rMarg val=20" is 20 points
    CPPUNIT_ASSERT_EQUAL(
        sal_Int32(705),
        xArrowProperties->getPropertyValue(u"TextRightDistance"_ustr).get<sal_Int32>());
    // "bMarg refType=h fact=0.45" is 0.45 of the height in millimetres, as points
    const double fBottom(0.45 * xArrow->getSize().Height / 100.0 * 2540.0 / 72.0);
    CPPUNIT_ASSERT_DOUBLES_EQUAL(
        fBottom,
        xArrowProperties->getPropertyValue(u"TextLowerDistance"_ustr).get<sal_Int32>(), 2.0);

    uno::Reference<drawing::XShape> xBelow(
        findChildShapeByText(xDiagram, u"Eleven\nTwelve\nThirteen"_ustr));
    CPPUNIT_ASSERT(xBelow.is());
    CPPUNIT_ASSERT_LESSEQUAL(shownTextSize(xArrow), shownTextSize(xBelow));
}

CPPUNIT_TEST_FIXTURE(SdImportTestSmartArt, testFontBoundInABranchNotTakenHasNoEffect)
{
    // the copy's layout binds the arrows' text to half of the texts below, but only in the
    // branch for a single entry, and the data has four
    createSdImpressDoc("pptx/smartart-increasing-arrows-margins.pptx");
    uno::Reference<drawing::XShape> xDiagram(getShapeFromPage(0, 0), uno::UNO_QUERY);
    uno::Reference<drawing::XShape> xArrow(findChildShapeByText(xDiagram, u"One"_ustr));
    CPPUNIT_ASSERT(xArrow.is());
    const double fWithout(shownTextSize(xArrow));

    createSdImpressDoc("pptx/smartart-font-bound-in-untaken-branch.pptx");
    xDiagram.set(getShapeFromPage(0, 0), uno::UNO_QUERY);
    xArrow = findChildShapeByText(xDiagram, u"One"_ustr);
    CPPUNIT_ASSERT(xArrow.is());
    CPPUNIT_ASSERT_DOUBLES_EQUAL(fWithout, shownTextSize(xArrow), 0.5);
}

CPPUNIT_TEST_FIXTURE(SdImportTestSmartArt, testSecondFontTiedByNameIsOneFont)
{
    // the children's texts of the first node and of the second have two names, and the layout
    // ties the second font of the one to the other's
    createSdImpressDoc("pptx/smartart-second-font-tied-by-name.pptx");
    uno::Reference<drawing::XShape> xDiagram(getShapeFromPage(0, 0), uno::UNO_QUERY);
    uno::Reference<drawing::XShape> xFirst(
        findChildShapeByText(xDiagram, u"Eleven\nTwelve\nThirteen\nLevel 3a\nLevel 3b"_ustr));
    uno::Reference<drawing::XShape> xSecond(
        findChildShapeByText(xDiagram, u"Twenty-one\nTwenty-two"_ustr));
    CPPUNIT_ASSERT(xFirst.is());
    CPPUNIT_ASSERT(xSecond.is());
    CPPUNIT_ASSERT_DOUBLES_EQUAL(shownTextSize(xFirst), shownTextSize(xSecond), 0.5);
}

CPPUNIT_TEST_FIXTURE(SdImportTestSmartArt, testMarginOfTheSecondFontIsKept)
{
    // the children's text node takes its second font for all its text and states its margins
    // as 0.15 of that font
    createSdImpressDoc("pptx/smartart-second-font-tied-by-name.pptx");
    uno::Reference<drawing::XShape> xDiagram(getShapeFromPage(0, 0), uno::UNO_QUERY);
    uno::Reference<drawing::XShape> xChildren(
        findChildShapeByText(xDiagram, u"Twenty-one\nTwenty-two"_ustr));
    CPPUNIT_ASSERT(xChildren.is());
    uno::Reference<beans::XPropertySet> xProperties(xChildren);
    const sal_Int32 nLeft(xProperties->getPropertyValue(u"TextLeftDistance"_ustr).get<sal_Int32>());
    uno::Reference<container::XEnumerationAccess> xParagraphs(xChildren, uno::UNO_QUERY);
    uno::Reference<container::XEnumerationAccess> xParagraph(
        xParagraphs->createEnumeration()->nextElement(), uno::UNO_QUERY);
    uno::Reference<beans::XPropertySet> xRun(xParagraph->createEnumeration()->nextElement(),
                                             uno::UNO_QUERY);
    const double fFont(xRun->getPropertyValue(u"CharHeight"_ustr).get<float>());
    // a point is 2540 / 72 hundredths of a millimetre
    CPPUNIT_ASSERT_DOUBLES_EQUAL(0.15 * fFont * 2540.0 / 72.0, double(nLeft), 3.0);
}

CPPUNIT_TEST_FIXTURE(SdImportTestSmartArt, testHiddenShapeWithoutAdjustmentsHasTheWholeBox)
{
    // the accent texts beside the pyramid are hidden trapezoids that state no adjustments,
    // their text has the whole box; in the trapezoid's text area they would come out at 24
    createSdImpressDoc("pptx/smartart-pyramid-accent-text.pptx");
    uno::Reference<drawing::XShape> xDiagram(getShapeFromPage(0, 0), uno::UNO_QUERY);
    uno::Reference<drawing::XShape> xAccent(
        findChildShapeByText(xDiagram, u"Eleven\nTwelve\nThirteen"_ustr));
    CPPUNIT_ASSERT(xAccent.is());
    CPPUNIT_ASSERT_DOUBLES_EQUAL(25.0, shownTextSize(xAccent), 0.5);
}

CPPUNIT_TEST_FIXTURE(SdImportTestSmartArt, testRowTextBreaksWithinItsBox)
{
    // the row gives its texts one width, so Twenty-one and Twenty-two break after the hyphen
    // and the second node needs five lines; the texts come down until those fit, at 31 they
    // stood over the box
    createSdImpressDoc("pptx/smartart-row-text-breaks-in-its-box.pptx");
    uno::Reference<drawing::XShape> xDiagram(getShapeFromPage(0, 0), uno::UNO_QUERY);
    uno::Reference<drawing::XShape> xSecond(
        findChildShapeByText(xDiagram, u"Two\nTwenty-one\nTwenty-two"_ustr));
    CPPUNIT_ASSERT(xSecond.is());
    CPPUNIT_ASSERT_DOUBLES_EQUAL(27.0, shownTextSize(xSecond), 0.5);
}

CPPUNIT_TEST_FIXTURE(SdImportTestSmartArt, testTextMarginOfAnotherNodesWidth)
{
    // the texts keep 1.8 of their accent circle's width to the left, its millimetres taken as
    // points; read as a part of the text's own width it left no room at all
    createSdImpressDoc("pptx/smartart-text-margin-of-another-node.pptx");
    uno::Reference<drawing::XShape> xDiagram(getShapeFromPage(0, 0), uno::UNO_QUERY);
    uno::Reference<drawing::XShape> xText(findChildShapeByText(xDiagram, u"One"_ustr));
    CPPUNIT_ASSERT(xText.is());
    std::vector<uno::Reference<drawing::XShape>> aCircles;
    collectShapesWithGeometry(xDiagram, u"ooxml-ellipse"_ustr, aCircles);
    CPPUNIT_ASSERT(!aCircles.empty());

    // a point is 2540 / 72 hundredths of a millimetre
    const double fCircleMm(aCircles.front()->getSize().Width / 100.0);
    CPPUNIT_ASSERT_DOUBLES_EQUAL(
        1.8 * fCircleMm * 2540.0 / 72.0,
        double(xText->getPropertyValue(u"TextLeftDistance"_ustr).get<sal_Int32>()), 5.0);
    CPPUNIT_ASSERT_GREATER(5.5, shownTextSize(xText));
}

CPPUNIT_TEST_FIXTURE(SdImportTestSmartArt, testGrowingTextMarginOfAnotherNodesWidth)
{
    // The same texts with a height that grows: the left side stays 1.8 of the accent circle's
    // width, and is no part of the text's own width.
    createSdImpressDoc("pptx/smartart-text-margin-of-another-node-grows.pptx");
    uno::Reference<drawing::XShape> xDiagram(getShapeFromPage(0, 0), uno::UNO_QUERY);
    uno::Reference<drawing::XShape> xText(findChildShapeByText(xDiagram, u"One"_ustr));
    CPPUNIT_ASSERT(xText.is());
    std::vector<uno::Reference<drawing::XShape>> aCircles;
    collectShapesWithGeometry(xDiagram, u"ooxml-ellipse"_ustr, aCircles);
    CPPUNIT_ASSERT(!aCircles.empty());

    // a point is 2540 / 72 hundredths of a millimetre
    const double fCircleMm(aCircles.front()->getSize().Width / 100.0);
    CPPUNIT_ASSERT_DOUBLES_EQUAL(
        1.8 * fCircleMm * 2540.0 / 72.0,
        double(xText->getPropertyValue(u"TextLeftDistance"_ustr).get<sal_Int32>()), 5.0);
}

CPPUNIT_TEST_FIXTURE(SdImportTestSmartArt, testThirdLevelHasTheSecondLevelsFont)
{
    // the children's text shows a child and its children, Level 3a one level further down
    createSdImpressDoc("pptx/smartart-third-level-font.pptx");
    uno::Reference<drawing::XShape> xDiagram(getShapeFromPage(0, 0), uno::UNO_QUERY);
    uno::Reference<text::XText> xText(
        findChildShapeByText(xDiagram, u"Forty-one\nForty-two\nLevel 3a\nLevel 3b"_ustr),
        uno::UNO_QUERY);
    CPPUNIT_ASSERT(xText.is());
    std::map<OUString, double> aSizes;
    uno::Reference<container::XEnumerationAccess> xParagraphs(xText, uno::UNO_QUERY);
    uno::Reference<container::XEnumeration> xEnumeration(xParagraphs->createEnumeration());
    while (xEnumeration->hasMoreElements())
    {
        uno::Reference<text::XTextRange> xParagraph(xEnumeration->nextElement(), uno::UNO_QUERY);
        uno::Reference<beans::XPropertySet> xStart(xParagraph->getStart(), uno::UNO_QUERY);
        aSizes[xParagraph->getString()] = xStart->getPropertyValue(u"CharHeight"_ustr).get<float>();
    }
    CPPUNIT_ASSERT_DOUBLES_EQUAL(aSizes[u"Forty-one"_ustr], aSizes[u"Level 3a"_ustr], 0.5);
}

CPPUNIT_TEST_FIXTURE(SdImportTestSmartArt, testWidthGrowsOnlyUntilTheTextFits)
{
    // Four's text has room for one more line, so "Forty-one long item" breaks and the box
    // stays narrow; Seven's four lines fill the box, so its long sentence makes it wide
    createSdImpressDoc("pptx/smartart-width-grows-until-text-fits.pptx");
    uno::Reference<drawing::XShape> xDiagram(getShapeFromPage(0, 0), uno::UNO_QUERY);
    uno::Reference<drawing::XShape> xFour(
        findChildShapeByText(xDiagram, u"Four\nForty-one long item\nForty-two"_ustr));
    uno::Reference<drawing::XShape> xSeven(findChildShapeByText(
        xDiagram, u"Seven\nThis is a long sentence.\nhandkerchief\nrefrigerator"_ustr));
    CPPUNIT_ASSERT(xFour.is());
    CPPUNIT_ASSERT(xSeven.is());
    CPPUNIT_ASSERT_LESS(0.6 * xSeven->getSize().Width, double(xFour->getSize().Width));
}

CPPUNIT_TEST_FIXTURE(SdImportTestSmartArt, testHiddenTextIsDrawnOverItsNode)
{
    // the layout states the hidden text node before the node it is written on
    createSdImpressDoc("pptx/smartart-hidden-text-over-its-node.pptx");
    uno::Reference<drawing::XShapes> xDiagram(getShapeFromPage(0, 0), uno::UNO_QUERY);
    CPPUNIT_ASSERT(xDiagram.is());
    sal_Int32 nText(-1), nNode(-1);
    awt::Point aTextAt;
    for (sal_Int32 i = 0; i < xDiagram->getCount(); ++i)
    {
        uno::Reference<drawing::XShape> xShape(xDiagram->getByIndex(i), uno::UNO_QUERY);
        uno::Reference<text::XText> xText(xShape, uno::UNO_QUERY);
        if (xText.is() && xText->getString().startsWith("One"))
        {
            nText = i;
            aTextAt = xShape->getPosition();
        }
    }
    CPPUNIT_ASSERT(nText >= 0);
    for (sal_Int32 i = 0; i < xDiagram->getCount(); ++i)
    {
        uno::Reference<drawing::XShape> xShape(xDiagram->getByIndex(i), uno::UNO_QUERY);
        uno::Reference<text::XText> xText(xShape, uno::UNO_QUERY);
        if (i != nText && xText.is() && xText->getString().isEmpty()
            && std::abs(xShape->getPosition().X - aTextAt.X) < 5
            && std::abs(xShape->getPosition().Y - aTextAt.Y) < 5)
            nNode = i;
    }
    CPPUNIT_ASSERT(nNode >= 0);
    CPPUNIT_ASSERT_GREATER(nNode, nText);
}

CPPUNIT_TEST_FIXTURE(SdImportTestSmartArt, testHiddenArrowKeepsItsTextRoom)
{
    // the parent's text node is a turned arrow with its geometry hidden, its text has the
    // arrow's stem, a half of the box across
    createSdImpressDoc("pptx/smartart-hidden-arrow-text-room.pptx");
    uno::Reference<drawing::XShape> xDiagram(getShapeFromPage(0, 0), uno::UNO_QUERY);
    uno::Reference<drawing::XShape> xParent(findChildShapeByText(xDiagram, u"One"_ustr));
    uno::Reference<drawing::XShape> xChildren(
        findChildShapeByText(xDiagram, u"Eleven\nTwelve\nThirteen"_ustr));
    CPPUNIT_ASSERT(xParent.is());
    CPPUNIT_ASSERT(xChildren.is());
    CPPUNIT_ASSERT_LESS(shownTextSize(xChildren), shownTextSize(xParent));
}

CPPUNIT_TEST_FIXTURE(SdImportTestSmartArt, testHiddenTextStandsInItsArrowsTextArea)
{
    // the hidden text node draws nothing, and its text stands where the arrow it is written on
    // has its text, the arrow's stem
    createSdImpressDoc("pptx/smartart-hidden-arrow-text-room.pptx");
    uno::Reference<drawing::XShape> xDiagram(getShapeFromPage(0, 0), uno::UNO_QUERY);
    uno::Reference<drawing::XShape> xText(findChildShapeByText(xDiagram, u"One"_ustr));
    CPPUNIT_ASSERT(xText.is());
    auto pText(dynamic_cast<SdrObjCustomShape*>(SdrObject::getSdrObjectFromXShape(xText)));
    CPPUNIT_ASSERT(pText);
    std::vector<uno::Reference<drawing::XShape>> aArrows;
    collectShapesWithGeometry(xDiagram, u"ooxml-rightArrow"_ustr, aArrows);
    SdrObjCustomShape* pArrow(nullptr);
    for (const auto& xArrow : aArrows)
    {
        auto pOne(dynamic_cast<SdrObjCustomShape*>(SdrObject::getSdrObjectFromXShape(xArrow)));
        if (pOne && pOne->GetSnapRect() == pText->GetSnapRect())
            pArrow = pOne;
    }
    CPPUNIT_ASSERT(pArrow);
    tools::Rectangle aTextArea, aArrowArea;
    CPPUNIT_ASSERT(pText->GetTextBounds(aTextArea));
    CPPUNIT_ASSERT(pArrow->GetTextBounds(aArrowArea));
    CPPUNIT_ASSERT_EQUAL(aArrowArea, aTextArea);
}

CPPUNIT_TEST_FIXTURE(SdImportTestSmartArt, testTransitionOfNoWidthLeavesNoGap)
{
    // the row states its transitions as 0 of its width, so the nodes stand side by side
    createSdImpressDoc("pptx/smartart-sibtrans-factor-zero.pptx");
    SdrObject* pDiagram(SdrObject::getSdrObjectFromXShape(getShapeFromPage(0, 0)));
    CPPUNIT_ASSERT(nullptr != pDiagram);
    pDiagram->getDiagramHelper()->reLayout();

    std::vector<tools::Rectangle> aNodes;
    for (const std::u16string_view aStart : { u"1", u"2", u"Three" })
    {
        SdrObject* pNode(findShapeByTextStart(*pDiagram, aStart));
        CPPUNIT_ASSERT(nullptr != pNode);
        aNodes.push_back(pNode->GetSnapRect());
    }
    std::sort(aNodes.begin(), aNodes.end(),
              [](const tools::Rectangle& rA, const tools::Rectangle& rB) {
                  return rA.Left() < rB.Left();
              });
    for (size_t n = 1; n < aNodes.size(); ++n)
        CPPUNIT_ASSERT_LESSEQUAL(tools::Long(5),
                                 std::abs(aNodes[n].Left() - aNodes[n - 1].Right()));
}

CPPUNIT_TEST_FIXTURE(SdImportTestSmartArt, testFontSetByHandIsTheOneMeasured)
{
    // every text is set to DejaVu Serif by hand while the theme has Calibri, and the arrows'
    // texts hold one line of it at 25 points
    createSdImpressDoc("pptx/smartart-font-set-by-hand.pptx");
    SdrObject* pDiagram(SdrObject::getSdrObjectFromXShape(getShapeFromPage(0, 0)));
    CPPUNIT_ASSERT(nullptr != pDiagram);
    pDiagram->getDiagramHelper()->reLayout();

    uno::Reference<drawing::XShape> xDiagram(getShapeFromPage(0, 0), uno::UNO_QUERY);
    uno::Reference<drawing::XShape> xArrow(findChildShapeByText(xDiagram, u"One"_ustr));
    CPPUNIT_ASSERT(xArrow.is());
    CPPUNIT_ASSERT_DOUBLES_EQUAL(25.0, shownTextSize(xArrow), 0.5);
}

CPPUNIT_TEST_FIXTURE(SdImportTestSmartArt, testFixedHeightTextShrinksBeforeItGrows)
{
    // the nodes are 60 mm high and their rules shrink the font before the height may grow, so
    // the node with the level 2 texts stays in line with the others
    createSdImpressDoc("pptx/smartart-fixed-height.pptx");
    SdrObject* pDiagram(SdrObject::getSdrObjectFromXShape(getShapeFromPage(0, 1)));
    CPPUNIT_ASSERT(nullptr != pDiagram);
    pDiagram->getDiagramHelper()->reLayout();

    uno::Reference<drawing::XShape> xDiagram(getShapeFromPage(0, 1), uno::UNO_QUERY);
    uno::Reference<drawing::XShape> xOne(findChildShapeByText(xDiagram, u"One"_ustr));
    uno::Reference<drawing::XShape> xTwo(
        findChildShapeByText(xDiagram, u"Two\nLevel 2 first\nLevel 2 second"_ustr));
    CPPUNIT_ASSERT(xOne.is());
    CPPUNIT_ASSERT(xTwo.is());
    CPPUNIT_ASSERT_EQUAL(xOne->getPosition().Y, xTwo->getPosition().Y);
}

CPPUNIT_TEST_FIXTURE(SdImportTestSmartArt, testNegativeStartAngleIsTheSameOnTheTurn)
{
    // Phased_Process states its arcs from -135 to -45 degrees, and the preset pins an angle below
    // 0 to 0: the arcs go from 225 to 315
    createSdImpressDoc("pptx/smartart-negative-start-angle.pptx");
    uno::Reference<drawing::XShape> xDiagram(getShapeFromPage(0, 0), uno::UNO_QUERY);
    std::vector<uno::Reference<drawing::XShape>> aArcs;
    collectShapesWithGeometry(xDiagram, u"ooxml-blockArc"_ustr, aArcs);
    CPPUNIT_ASSERT(!aArcs.empty());
    for (const auto& xArc : aArcs)
    {
        uno::Reference<beans::XPropertySet> xProperties(xArc, uno::UNO_QUERY);
        comphelper::SequenceAsHashMap aGeometry(
            xProperties->getPropertyValue(u"CustomShapeGeometry"_ustr));
        uno::Sequence<drawing::EnhancedCustomShapeAdjustmentValue> aAdjustments;
        aGeometry[u"AdjustmentValues"_ustr] >>= aAdjustments;
        CPPUNIT_ASSERT(aAdjustments.getLength() >= 2);
        sal_Int32 nStart(0), nEnd(0);
        aAdjustments[0].Value >>= nStart;
        aAdjustments[1].Value >>= nEnd;
        CPPUNIT_ASSERT_EQUAL(sal_Int32(225 * 60000), nStart);
        CPPUNIT_ASSERT_EQUAL(sal_Int32(315 * 60000), nEnd);
    }
}

CPPUNIT_TEST_FIXTURE(SdImportTestSmartArt, testNodeSizeByPointTypeShrinksWithTheRow)
{
    // the row states its nodes "w for ch ptType node refType h fact 0.2" and "h ... fact 0.8",
    // five of them and four arcs are too wide for it, so the nodes shrink and keep their ratio
    createSdImpressDoc("pptx/smartart-node-size-by-point-type.pptx");
    uno::Reference<drawing::XShape> xDiagram(getShapeFromPage(0, 0), uno::UNO_QUERY);
    uno::Reference<drawing::XShape> xNode(findChildShapeByText(xDiagram, u"1"_ustr));
    CPPUNIT_ASSERT(xNode.is());
    const awt::Size aNode(xNode->getSize());
    CPPUNIT_ASSERT_DOUBLES_EQUAL(4.0 * aNode.Width, double(aNode.Height), 4.0);
    CPPUNIT_ASSERT_LESS(0.8 * xDiagram->getSize().Height, double(aNode.Height));
}

// the shapes of a Diagram drawn with the given geometry, by their drawn boxes
static std::vector<tools::Rectangle> drawnBoxesOf(const uno::Reference<drawing::XShape>& xDiagram,
                                                  const OUString& rGeometry)
{
    std::vector<uno::Reference<drawing::XShape>> aShapes;
    collectShapesWithGeometry(xDiagram, rGeometry, aShapes);
    std::vector<tools::Rectangle> aBoxes;
    for (const auto& xShape : aShapes)
        aBoxes.push_back(SdrObject::getSdrObjectFromXShape(xShape)->GetSnapRect());
    return aBoxes;
}

CPPUNIT_TEST_FIXTURE(SdImportTestSmartArt, testRingOfThreeStandsInItsWideFrame)
{
    // the connectors between the three nodes stand inside the ring, so the ring reaches down
    // only half way below its middle and fills the height of the frame from its top
    createSdImpressDoc("pptx/smartart-ring-of-three-in-a-wide-frame.pptx");
    uno::Reference<drawing::XShape> xDiagram(getShapeFromPage(0, 0), uno::UNO_QUERY);
    const tools::Rectangle aFrame(drawnBoxesOf(xDiagram, u"ooxml-rect"_ustr).at(0));
    const std::vector<tools::Rectangle> aNodes(drawnBoxesOf(xDiagram, u"ooxml-ellipse"_ustr));
    CPPUNIT_ASSERT_EQUAL(size_t(3), aNodes.size());
    for (const tools::Rectangle& rNode : aNodes)
    {
        CPPUNIT_ASSERT_GREATEREQUAL(aFrame.Top() - 10, rNode.Top());
        CPPUNIT_ASSERT_LESSEQUAL(aFrame.Bottom() + 10, rNode.Bottom());
    }
}

CPPUNIT_TEST_FIXTURE(SdImportTestSmartArt, testRingOfTwoWithRadialEnds)
{
    // two nodes on a line across the frame stand apart as far as the frame lets them, and the
    // arrows with radial ends run between where the nodes cross the ring, above and below
    createSdImpressDoc("pptx/smartart-ring-of-two-radial-ends.pptx");
    uno::Reference<drawing::XShape> xDiagram(getShapeFromPage(0, 0), uno::UNO_QUERY);
    const tools::Rectangle aFrame(drawnBoxesOf(xDiagram, u"ooxml-rect"_ustr).at(0));
    const std::vector<tools::Rectangle> aNodes(drawnBoxesOf(xDiagram, u"ooxml-ellipse"_ustr));
    CPPUNIT_ASSERT_EQUAL(size_t(2), aNodes.size());
    CPPUNIT_ASSERT_LESS(tools::Long(20), std::abs(std::min(aNodes[0].Left(), aNodes[1].Left())
                                                  - aFrame.Left()));
    CPPUNIT_ASSERT_LESS(tools::Long(20), std::abs(std::max(aNodes[0].Right(), aNodes[1].Right())
                                                  - aFrame.Right()));
    const std::vector<tools::Rectangle> aArrows(
        drawnBoxesOf(xDiagram, u"ooxml-rightArrow"_ustr));
    CPPUNIT_ASSERT_EQUAL(size_t(2), aArrows.size());
    // the drawing has their middles 0.97 of the frame's height apart
    CPPUNIT_ASSERT_GREATER(tools::Long(0.9 * aFrame.GetHeight()),
                           std::abs(aArrows[0].Center().Y() - aArrows[1].Center().Y()));
}

CPPUNIT_TEST_FIXTURE(SdImportTestSmartArt, testTextAsWideAsItsWordKeepsItsFont)
{
    // the box of "Three" is as wide as its one word, and the word fits it at the font the other
    // texts of the group fit at
    createSdImpressDoc("pptx/smartart-text-as-wide-as-its-word.pptx");
    SdrObject* pDiagram(SdrObject::getSdrObjectFromXShape(getShapeFromPage(0, 0)));
    CPPUNIT_ASSERT(nullptr != pDiagram);
    pDiagram->getDiagramHelper()->reLayout();
    uno::Reference<drawing::XShape> xDiagram(getShapeFromPage(0, 0), uno::UNO_QUERY);
    uno::Reference<drawing::XShape> xThree(findChildShapeByText(xDiagram, u"Three"_ustr));
    CPPUNIT_ASSERT(xThree.is());
    uno::Reference<container::XEnumerationAccess> xParagraphs(xThree, uno::UNO_QUERY);
    uno::Reference<container::XEnumerationAccess> xParagraph(
        xParagraphs->createEnumeration()->nextElement(), uno::UNO_QUERY);
    uno::Reference<beans::XPropertySet> xRun(xParagraph->createEnumeration()->nextElement(),
                                             uno::UNO_QUERY);
    CPPUNIT_ASSERT_DOUBLES_EQUAL(36.0, xRun->getPropertyValue(u"CharHeight"_ustr).get<double>(),
                                 0.5);
}

CPPUNIT_TEST_FIXTURE(SdImportTestSmartArt, testCurvedTransitionIsNotCentred)
{
    // the curved connector between the two composites is drawn as an arrow that reaches below
    // the frame; it is no node, so the nodes stand where the layout puts them, 0.15 of the
    // frame's height from its top
    createSdImpressDoc("pptx/smartart-curved-transition-not-centred.pptx");
    SdrObject* pDiagram(SdrObject::getSdrObjectFromXShape(getShapeFromPage(0, 0)));
    CPPUNIT_ASSERT(nullptr != pDiagram);
    pDiagram->getDiagramHelper()->reLayout();
    uno::Reference<drawing::XShape> xDiagram(getShapeFromPage(0, 0), uno::UNO_QUERY);
    const tools::Rectangle aFrame(drawnBoxesOf(xDiagram, u"ooxml-rect"_ustr).at(0));
    uno::Reference<drawing::XShape> xTwo(findChildShapeByText(xDiagram, u"Two"_ustr));
    CPPUNIT_ASSERT(xTwo.is());
    const tools::Long nTop(SdrObject::getSdrObjectFromXShape(xTwo)->GetSnapRect().Top());
    CPPUNIT_ASSERT_LESS(tools::Long(20),
                        std::abs(nTop - aFrame.Top() - tools::Long(0.15 * aFrame.GetHeight())));
}

CPPUNIT_TEST_FIXTURE(SdImportTestSmartArt, testElbowStartsUnderTheShapeOfTheNode)
{
    // the root's cell holds its text 0.9 of the cell high and a title that hangs below it, the
    // elbows down to the children start right under the text and not under the title
    createSdImpressDoc("pptx/smartart-elbow-from-the-shape-of-the-node.pptx");
    SdrObject* pDiagram(SdrObject::getSdrObjectFromXShape(getShapeFromPage(0, 0)));
    CPPUNIT_ASSERT(nullptr != pDiagram);
    pDiagram->getDiagramHelper()->reLayout();
    uno::Reference<drawing::XShape> xDiagram(getShapeFromPage(0, 0), uno::UNO_QUERY);
    uno::Reference<drawing::XShape> xRoot(findChildShapeByText(xDiagram, u"One"_ustr));
    CPPUNIT_ASSERT(xRoot.is());
    const tools::Long nRootBottom(SdrObject::getSdrObjectFromXShape(xRoot)->GetSnapRect().Bottom());
    const std::vector<tools::Rectangle> aElbows(
        drawnBoxesOf(xDiagram, u"ooxml-bentConnector3"_ustr));
    CPPUNIT_ASSERT_EQUAL(size_t(3), aElbows.size());
    for (const tools::Rectangle& rElbow : aElbows)
        CPPUNIT_ASSERT_LESS(tools::Long(20), std::abs(rElbow.Top() - nRootBottom));
}

CPPUNIT_TEST_FIXTURE(SdImportTestSmartArt, testConnectorKeepsItsTextOnReLayout)
{
    // the connectors between the nodes show the texts of their sibling transitions
    createSdImpressDoc("pptx/smartart-connector-text.pptx");
    uno::Reference<drawing::XShape> xDiagram(reLayoutDiagram());

    for (const OUString& rText : { u"A"_ustr, u"B"_ustr, u"C"_ustr })
    {
        uno::Reference<drawing::XShape> xConnector(findChildShapeByText(xDiagram, rText));
        CPPUNIT_ASSERT_MESSAGE(rText.toUtf8().getStr(), xConnector.is());
        comphelper::SequenceAsHashMap aGeometry(
            xConnector->getPropertyValue(u"CustomShapeGeometry"_ustr));
        // the connectors are curved lines, dim 1D, connRout longCurve
        CPPUNIT_ASSERT_EQUAL(u"ooxml-arc"_ustr, aGeometry[u"Type"_ustr].get<OUString>());
    }
}

CPPUNIT_TEST_FIXTURE(SdImportTestSmartArt, testTextAcrossItsTurnedBoxIsFitted)
{
    // the chevrons are turned by a quarter and may grow in height, their text stays upright
    createSdImpressDoc("pptx/smartart-turned-text-across.pptx");
    uno::Reference<drawing::XShape> xDiagram(reLayoutDiagram());

    uno::Reference<text::XText> xText(findChildShapeByText(xDiagram, u"One"_ustr),
                                      uno::UNO_QUERY_THROW);
    uno::Reference<container::XEnumerationAccess> xParagraphs(xText, uno::UNO_QUERY_THROW);
    uno::Reference<container::XEnumerationAccess> xParagraph(
        xParagraphs->createEnumeration()->nextElement(), uno::UNO_QUERY_THROW);
    uno::Reference<beans::XPropertySet> xRun(xParagraph->createEnumeration()->nextElement(),
                                             uno::UNO_QUERY_THROW);
    // the growing height only widens the text, the line has to fit the chevron's depth
    CPPUNIT_ASSERT_EQUAL(28.0, xRun->getPropertyValue(u"CharHeight"_ustr).get<double>());
}

CPPUNIT_TEST_FIXTURE(SdImportTestSmartArt, testFontStatedAsPartFitsOnItsOwn)
{
    // the nodes start at 0.78 of the middle's font, without op, so both fit their own boxes
    createSdImpressDoc("pptx/smartart-font-part-fits-alone.pptx");
    uno::Reference<drawing::XShape> xDiagram(reLayoutDiagram());

    auto aFirstRunHeight = [&xDiagram](const OUString& rText) {
        uno::Reference<container::XEnumerationAccess> xParagraphs(
            findChildShapeByText(xDiagram, rText), uno::UNO_QUERY_THROW);
        uno::Reference<container::XEnumerationAccess> xParagraph(
            xParagraphs->createEnumeration()->nextElement(), uno::UNO_QUERY_THROW);
        uno::Reference<beans::XPropertySet> xRun(xParagraph->createEnumeration()->nextElement(),
                                                 uno::UNO_QUERY_THROW);
        return xRun->getPropertyValue(u"CharHeight"_ustr).get<double>();
    };
    // the middle is not pulled down with the nodes
    CPPUNIT_ASSERT_EQUAL(60.0, aFirstRunHeight(u"One"_ustr));
    CPPUNIT_ASSERT_EQUAL(22.0, aFirstRunHeight(u"Thirteen"_ustr));
}

CPPUNIT_TEST_FIXTURE(SdImportTestSmartArt, testHierarchyElbowBendsHalfWayDownTheGap)
{
    // each child hangs on an elbow: down from the root, across half way down the gap and down
    // into the child, a bent connector turned by a quarter
    createSdImpressDoc("pptx/smartart-hierarchy-elbow-bends-in-gap.pptx");
    uno::Reference<drawing::XShape> xDiagram(reLayoutDiagram());

    std::vector<uno::Reference<drawing::XShape>> aElbows;
    collectShapesWithGeometry(xDiagram, u"ooxml-bentConnector3"_ustr, aElbows);
    CPPUNIT_ASSERT_EQUAL(size_t(3), aElbows.size());
    for (const auto& xElbow : aElbows)
    {
        uno::Reference<beans::XPropertySet> xProperties(xElbow, uno::UNO_QUERY_THROW);
        sal_Int32 nTurn(0);
        xProperties->getPropertyValue(u"RotateAngle"_ustr) >>= nTurn;
        CPPUNIT_ASSERT_EQUAL(sal_Int32(9000), nTurn % 18000);
        comphelper::SequenceAsHashMap aGeometry(
            xProperties->getPropertyValue(u"CustomShapeGeometry"_ustr));
        const auto aAdjustments(
            aGeometry[u"AdjustmentValues"_ustr]
                .get<uno::Sequence<drawing::EnhancedCustomShapeAdjustmentValue>>());
        CPPUNIT_ASSERT(aAdjustments.hasElements());
        CPPUNIT_ASSERT_EQUAL(sal_Int32(50000), aAdjustments[0].Value.get<sal_Int32>());
    }
}

CPPUNIT_TEST_FIXTURE(SdImportTestSmartArt, testHierarchyStraightConnectorsRunStraight)
{
    // the connectors say connRout stra and go straight from the root to each child, none bends
    createSdImpressDoc("pptx/smartart-hierarchy-straight-connectors.pptx");
    uno::Reference<drawing::XShape> xDiagram(reLayoutDiagram());

    CPPUNIT_ASSERT(drawnBoxesOf(xDiagram, u"ooxml-bentConnector3"_ustr).empty());
    const tools::Rectangle aRoot(
        SdrObject::getSdrObjectFromXShape(findChildShapeByText(xDiagram, u"Firma"_ustr))
            ->GetSnapRect());
    const std::vector<tools::Rectangle> aConnectors(
        drawnBoxesOf(xDiagram, u"ooxml-rightArrow"_ustr));
    CPPUNIT_ASSERT_EQUAL(size_t(3), aConnectors.size());
    // all three start at the bottom middle of the root
    for (const tools::Rectangle& rConnector : aConnectors)
    {
        CPPUNIT_ASSERT_LESS(tools::Long(20), std::abs(rConnector.Top() - aRoot.Bottom()));
        CPPUNIT_ASSERT_LESSEQUAL(aRoot.Center().X() + 20, rConnector.Left());
        CPPUNIT_ASSERT_GREATEREQUAL(aRoot.Center().X() - 20, rConnector.Right());
    }

    // each arrow is all tip and no head, as in the reference program
    std::vector<uno::Reference<drawing::XShape>> aArrows;
    collectShapesWithGeometry(xDiagram, u"ooxml-rightArrow"_ustr, aArrows);
    CPPUNIT_ASSERT_EQUAL(size_t(3), aArrows.size());
    for (const auto& xArrow : aArrows)
    {
        uno::Reference<beans::XPropertySet> xProperties(xArrow, uno::UNO_QUERY_THROW);
        comphelper::SequenceAsHashMap aGeometry(
            xProperties->getPropertyValue(u"CustomShapeGeometry"_ustr));
        const auto aAdjustments(
            aGeometry[u"AdjustmentValues"_ustr]
                .get<uno::Sequence<drawing::EnhancedCustomShapeAdjustmentValue>>());
        CPPUNIT_ASSERT_EQUAL(sal_Int32(2), aAdjustments.getLength());
        CPPUNIT_ASSERT_EQUAL(sal_Int32(100000), aAdjustments[0].Value.get<sal_Int32>());
        CPPUNIT_ASSERT_EQUAL(sal_Int32(100000), aAdjustments[1].Value.get<sal_Int32>());
    }
}

CPPUNIT_TEST_FIXTURE(SdImportTestSmartArt, testLineConnectorHasItsArrowAtTheEnd)
{
    // the elbows are lines, dim 1D, with endSty arr: each has an arrow at its end only
    createSdImpressDoc("pptx/smartart-line-connector-arrows.pptx");
    uno::Reference<drawing::XShape> xDiagram(reLayoutDiagram());

    std::vector<uno::Reference<drawing::XShape>> aElbows;
    collectShapesWithGeometry(xDiagram, u"ooxml-bentConnector3"_ustr, aElbows);
    CPPUNIT_ASSERT_EQUAL(size_t(3), aElbows.size());
    for (const auto& xElbow : aElbows)
    {
        uno::Reference<beans::XPropertySet> xProperties(xElbow, uno::UNO_QUERY_THROW);
        CPPUNIT_ASSERT(!xProperties->getPropertyValue(u"LineEndName"_ustr).get<OUString>().isEmpty());
        CPPUNIT_ASSERT(xProperties->getPropertyValue(u"LineStartName"_ustr).get<OUString>().isEmpty());
    }
}

CPPUNIT_TEST_FIXTURE(SdImportTestSmartArt, testAssistantKeepsItsTextOnReLayout)
{
    // Mary is the assistant of Boss, a point of type asst
    createSdImpressDoc("pptx/smartart-sideways-hierarchy-assistant.pptx");
    uno::Reference<drawing::XShape> xDiagram(reLayoutDiagram());
    CPPUNIT_ASSERT(findChildShapeByText(xDiagram, u"Mary"_ustr).is());
}

CPPUNIT_TEST_FIXTURE(SdImportTestSmartArt, testGradientFillKeepsTheTransparencyOfItsColor)
{
    // A Radial Venn whose colors are half transparent and whose style fills with a gradient: the
    // circles stay half transparent in the gradient.
    createSdImpressDoc("pptx/smartart-gradient-fill-transparency.pptx");
    uno::Reference<drawing::XShape> xDiagram(reLayoutDiagram());

    uno::Reference<beans::XPropertySet> xCircle(findChildShapeByText(xDiagram, u"Center 49pt"_ustr),
                                                uno::UNO_QUERY_THROW);
    CPPUNIT_ASSERT_EQUAL(drawing::FillStyle_GRADIENT,
                         xCircle->getPropertyValue(u"FillStyle"_ustr).get<drawing::FillStyle>());
    awt::Gradient2 aTransparence;
    CPPUNIT_ASSERT(xCircle->getPropertyValue(u"FillTransparenceGradient"_ustr) >>= aTransparence);
    CPPUNIT_ASSERT(aTransparence.ColorStops.hasElements());
    for (const awt::ColorStop& rStop : aTransparence.ColorStops)
        CPPUNIT_ASSERT_DOUBLES_EQUAL(0.5, rStop.StopColor.Red, 0.01);
}

CPPUNIT_TEST_FIXTURE(SdImportTestSmartArt, testGradientFillKeepsItsColorOverHalfTransparent)
{
    // The colors of the Radial Venn are more than half transparent: the circles keep their color
    // and are transparent by that much.
    createSdImpressDoc("pptx/smartart-gradient-fill-transparency-over-half.pptx");
    uno::Reference<drawing::XShape> xDiagram(reLayoutDiagram());

    uno::Reference<beans::XPropertySet> xCircle(findChildShapeByText(xDiagram, u"Center 49pt"_ustr),
                                                uno::UNO_QUERY_THROW);
    CPPUNIT_ASSERT_EQUAL(drawing::FillStyle_GRADIENT,
                         xCircle->getPropertyValue(u"FillStyle"_ustr).get<drawing::FillStyle>());
    awt::Gradient2 aGradient;
    CPPUNIT_ASSERT(xCircle->getPropertyValue(u"FillGradient"_ustr) >>= aGradient);
    CPPUNIT_ASSERT(aGradient.ColorStops.hasElements());
    for (const awt::ColorStop& rStop : aGradient.ColorStops)
        CPPUNIT_ASSERT(rStop.StopColor.Red < 0.99 || rStop.StopColor.Green < 0.99
                       || rStop.StopColor.Blue < 0.99);
    awt::Gradient2 aTransparence;
    CPPUNIT_ASSERT(xCircle->getPropertyValue(u"FillTransparenceGradient"_ustr) >>= aTransparence);
    CPPUNIT_ASSERT(aTransparence.ColorStops.hasElements());
    for (const awt::ColorStop& rStop : aTransparence.ColorStops)
        CPPUNIT_ASSERT_DOUBLES_EQUAL(0.6, rStop.StopColor.Red, 0.01);
}

CPPUNIT_TEST_FIXTURE(SdImportTestSmartArt, testOrgChartAssistantsStandInRowsBesideTheLine)
{
    // An Organization Chart whose root has three assistants and three children: the assistants
    // stand in two rows between the root and its children, by turns left and right of the line
    // down from the root, half a gap off it.
    createSdImpressDoc("pptx/smartart-org-chart-assistant-rows.pptx");
    uno::Reference<drawing::XShape> xDiagram(reLayoutDiagram());

    const auto aBox = [&](const OUString& rText) {
        uno::Reference<drawing::XShape> xShape(findChildShapeByText(xDiagram, rText));
        CPPUNIT_ASSERT(xShape.is());
        return awt::Rectangle(xShape->getPosition().X, xShape->getPosition().Y,
                              xShape->getSize().Width, xShape->getSize().Height);
    };
    const awt::Rectangle aRoot(aBox(u"One"_ustr));
    const awt::Rectangle aFirst(aBox(u"Assistant 1"_ustr));
    const awt::Rectangle aSecond(aBox(u"Assistant 2"_ustr));
    const awt::Rectangle aThird(aBox(u"Assistant 3"_ustr));
    const awt::Rectangle aChild(aBox(u"Twelve"_ustr));
    const awt::Rectangle aNextChild(aBox(u"Thirteen"_ustr));
    const sal_Int32 nLine(aRoot.X + aRoot.Width / 2);

    // every box is as large as the root
    for (const awt::Rectangle& rOther : { aFirst, aSecond, aThird, aChild })
    {
        CPPUNIT_ASSERT_DOUBLES_EQUAL(double(aRoot.Width), double(rOther.Width), 3.0);
        CPPUNIT_ASSERT_DOUBLES_EQUAL(double(aRoot.Height), double(rOther.Height), 3.0);
    }

    // one row of two, the first left and the second right of the line, each off it by half the
    // gap between two children
    const double fHalfGap((aNextChild.X - (aChild.X + aChild.Width)) / 2.0);
    CPPUNIT_ASSERT_GREATER(0.0, fHalfGap);
    CPPUNIT_ASSERT_EQUAL(aFirst.Y, aSecond.Y);
    CPPUNIT_ASSERT_DOUBLES_EQUAL(fHalfGap, double(nLine - (aFirst.X + aFirst.Width)), 3.0);
    CPPUNIT_ASSERT_DOUBLES_EQUAL(fHalfGap, double(aSecond.X - nLine), 3.0);
    // the third starts the next row on the left
    CPPUNIT_ASSERT_GREATER(aFirst.Y + aFirst.Height, aThird.Y);
    CPPUNIT_ASSERT_EQUAL(aFirst.X, aThird.X);
    // the children come below the rows, the middle one right below the root
    CPPUNIT_ASSERT_GREATER(aThird.Y + aThird.Height, aChild.Y);
    CPPUNIT_ASSERT_DOUBLES_EQUAL(double(nLine), double(aChild.X + aChild.Width / 2), 3.0);
}

CPPUNIT_TEST_FIXTURE(SdImportTestSmartArt, testSidewaysHierarchyBranchReachesBesideTheRowAbove)
{
    // A Horizontal Hierarchy whose third child has children of its own: the child takes the next
    // row, and its children reach up beside the row above where nothing stands.
    createSdImpressDoc("pptx/smartart-sideways-hierarchy-contour.pptx");
    uno::Reference<drawing::XShape> xDiagram(reLayoutDiagram());

    const auto aTop = [&](const OUString& rText) {
        uno::Reference<drawing::XShape> xShape(findChildShapeByText(xDiagram, rText));
        CPPUNIT_ASSERT(xShape.is());
        return xShape->getPosition().Y;
    };
    const sal_Int32 nRow(aTop(u"Twelve"_ustr) - aTop(u"Eleven"_ustr));
    CPPUNIT_ASSERT_GREATER(sal_Int32(0), nRow);

    CPPUNIT_ASSERT_DOUBLES_EQUAL(double(nRow), double(aTop(u"Thirteen"_ustr) - aTop(u"Twelve"_ustr)),
                                 3.0);
    CPPUNIT_ASSERT_LESS(aTop(u"Thirteen"_ustr), aTop(u"Level 3a"_ustr));
    // the next root goes by what stands lowest beside it
    CPPUNIT_ASSERT_DOUBLES_EQUAL(double(nRow), double(aTop(u"Two"_ustr) - aTop(u"Level 3b"_ustr)),
                                 3.0);
}

CPPUNIT_TEST_FIXTURE(SdImportTestSmartArt, testSidewaysHierarchyAssistantStandsInTheGap)
{
    // Boss stands beside Paul, John and Tim; his assistant Mary stands between them, above
    // the line from Boss to his children
    createSdImpressDoc("pptx/smartart-sideways-hierarchy-assistant.pptx");
    uno::Reference<drawing::XShape> xDiagram(reLayoutDiagram());

    auto aBoxOf = [&xDiagram](const OUString& rText) {
        uno::Reference<drawing::XShape> xShape(findChildShapeByText(xDiagram, rText));
        CPPUNIT_ASSERT(xShape.is());
        return SdrObject::getSdrObjectFromXShape(xShape)->GetSnapRect();
    };
    const tools::Rectangle aBoss(aBoxOf(u"Boss"_ustr));
    const tools::Rectangle aMary(aBoxOf(u"Mary"_ustr));
    const tools::Rectangle aPaul(aBoxOf(u"Paul"_ustr));
    CPPUNIT_ASSERT_EQUAL(aBoss.GetSize(), aMary.GetSize());
    CPPUNIT_ASSERT_GREATER(aBoss.Right(), aMary.Left());
    CPPUNIT_ASSERT_LESS(aPaul.Left(), aMary.Right());
    CPPUNIT_ASSERT_LESS(aBoss.Center().Y(), aMary.Bottom());
    // the assistant comes into the line to it from below
    CPPUNIT_ASSERT_EQUAL(size_t(1), drawnBoxesOf(xDiagram, u"ooxml-bentConnector2"_ustr).size());
}

// the connectors of a Diagram drawn with the given geometry
static std::vector<uno::Reference<drawing::XShape>>
connectorsDrawnAs(const uno::Reference<drawing::XShape>& xDiagram, const OUString& rGeometry)
{
    std::vector<uno::Reference<drawing::XShape>> aShapes;
    collectShapesWithGeometry(xDiagram, rGeometry, aShapes);
    return aShapes;
}

// whether the line of xShape has an arrow at its start, and one at its end
static std::pair<bool, bool> lineArrowsOf(const uno::Reference<drawing::XShape>& xShape)
{
    uno::Reference<beans::XPropertySet> xProperties(xShape, uno::UNO_QUERY_THROW);
    return { !xProperties->getPropertyValue(u"LineStartName"_ustr).get<OUString>().isEmpty(),
             !xProperties->getPropertyValue(u"LineEndName"_ustr).get<OUString>().isEmpty() };
}

CPPUNIT_TEST_FIXTURE(SdImportTestSmartArt, testFlowLineConnectorStraight)
{
    // a line, dim 1D, connRout stra, from the right of one circle to the top left of the next
    createSdImpressDoc("pptx/smartart-flow-line-straight.pptx");
    uno::Reference<drawing::XShape> xDiagram(reLayoutDiagram());
    const auto aLines(connectorsDrawnAs(xDiagram, u"ooxml-line"_ustr));
    CPPUNIT_ASSERT_EQUAL(size_t(2), aLines.size());
    for (const auto& xLine : aLines)
    {
        CPPUNIT_ASSERT(!lineArrowsOf(xLine).first);
        CPPUNIT_ASSERT(lineArrowsOf(xLine).second);
    }
}

CPPUNIT_TEST_FIXTURE(SdImportTestSmartArt, testFlowLineConnectorBend)
{
    // connRout bend draws the line as an elbow
    createSdImpressDoc("pptx/smartart-flow-line-bend.pptx");
    uno::Reference<drawing::XShape> xDiagram(reLayoutDiagram());
    const auto aElbows(connectorsDrawnAs(xDiagram, u"ooxml-bentConnector3"_ustr));
    CPPUNIT_ASSERT_EQUAL(size_t(2), aElbows.size());
    for (const auto& xElbow : aElbows)
    {
        CPPUNIT_ASSERT(!lineArrowsOf(xElbow).first);
        CPPUNIT_ASSERT(lineArrowsOf(xElbow).second);
    }
}

CPPUNIT_TEST_FIXTURE(SdImportTestSmartArt, testFlowLineConnectorCurves)
{
    // connRout curve and longCurve draw half a circle over the way, above and below it; the
    // arc runs clockwise, so the one below runs from its end and has its arrow at its start
    for (const auto& [rFile, bBelow] :
         { std::make_pair(u"pptx/smartart-flow-line-curve.pptx"_ustr, false),
           std::make_pair(u"pptx/smartart-flow-line-long-curve.pptx"_ustr, true) })
    {
        createSdImpressDoc(OUStringToOString(rFile, RTL_TEXTENCODING_UTF8).getStr());
        uno::Reference<drawing::XShape> xDiagram(reLayoutDiagram());
        const tools::Rectangle aNode(
            SdrObject::getSdrObjectFromXShape(findChildShapeByText(xDiagram, u"One"_ustr))
                ->GetSnapRect());
        const auto aArcs(connectorsDrawnAs(xDiagram, u"ooxml-arc"_ustr));
        CPPUNIT_ASSERT_EQUAL(size_t(2), aArcs.size());
        for (const auto& xArc : aArcs)
        {
            const tools::Rectangle aDrawn(SdrObject::getSdrObjectFromXShape(xArc)->GetSnapRect());
            if (bBelow)
                CPPUNIT_ASSERT_GREATER(aNode.Bottom(), aDrawn.Bottom());
            else
                CPPUNIT_ASSERT_LESS(aNode.Top(), aDrawn.Top());
            CPPUNIT_ASSERT_EQUAL(bBelow, lineArrowsOf(xArc).first);
            CPPUNIT_ASSERT_EQUAL(!bBelow, lineArrowsOf(xArc).second);
        }
    }
}

CPPUNIT_TEST_FIXTURE(SdImportTestSmartArt, testDiagramReferenceInMainNamespace)
{
    // A diagram's graphic frame can refer to its parts with a:relIds (in the main DrawingML
    // namespace, unlike dgm:relIds)
    createSdImpressDoc("pptx/smartart-relids-main-namespace.pptx");

    uno::Reference<drawing::XShape> xDiagram(getShapeFromPage(0, 0), uno::UNO_QUERY);
    SdrObject* pDiagram(SdrObject::getSdrObjectFromXShape(xDiagram));
    CPPUNIT_ASSERT(pDiagram);
    // Without the fix in place, this test would have failed here: the diagram was read as an
    // empty group, with none of its nodes and their text
    CPPUNIT_ASSERT(pDiagram->isDiagram());
    CPPUNIT_ASSERT(findChildShapeByText(xDiagram, u"One"_ustr).is());
    CPPUNIT_ASSERT(findChildShapeByText(xDiagram, u"Two"_ustr).is());
    CPPUNIT_ASSERT(findChildShapeByText(xDiagram, u"Three"_ustr).is());
}

CPPUNIT_TEST_FIXTURE(SdImportTestSmartArt, testRingConnectorRunsOnTheRing)
{
    // a curved connector of a ring between text nodes runs on the ring from the box of one
    // node to the box of the next: a line is an arc, a body the arrow its ends ask for
    const std::pair<OUString, OUString> aCases[] = {
        { u"pptx/smartart-ring-arc-line.pptx"_ustr, u"ooxml-arc"_ustr },
        { u"pptx/smartart-ring-arc-end-arrow.pptx"_ustr, u"ooxml-circularArrow"_ustr },
        { u"pptx/smartart-ring-arc-start-arrow.pptx"_ustr, u"ooxml-leftCircularArrow"_ustr },
        { u"pptx/smartart-ring-arc-both-arrows.pptx"_ustr, u"ooxml-leftRightCircularArrow"_ustr },
        { u"pptx/smartart-ring-arc-no-arrow.pptx"_ustr, u"ooxml-blockArc"_ustr },
    };
    for (const auto& [rFile, rGeometry] : aCases)
    {
        createSdImpressDoc(OUStringToOString(rFile, RTL_TEXTENCODING_UTF8).getStr());
        uno::Reference<drawing::XShape> xDiagram(reLayoutDiagram());
        const std::vector<tools::Rectangle> aArcs(drawnBoxesOf(xDiagram, rGeometry));
        CPPUNIT_ASSERT_EQUAL_MESSAGE(rGeometry.toUtf8().getStr(), size_t(5), aArcs.size());
        // all of them share the ring's square
        for (const tools::Rectangle& rArc : aArcs)
        {
            CPPUNIT_ASSERT_LESS(tools::Long(5), std::abs(rArc.Center().X() - aArcs[0].Center().X()));
            CPPUNIT_ASSERT_LESS(tools::Long(5), std::abs(rArc.GetWidth() - aArcs[0].GetWidth()));
        }
    }
}

CPPUNIT_TEST_FIXTURE(SdImportTestSmartArt, testTwoNodeRingArcsKeepTheirPads)
{
    // two nodes on a ring, right to left with a diam of less than nothing and left to right:
    // each line runs on the ring and leaves begPad and endPad of the way between the node boxes
    // free, 0.2 of it
    createSdImpressDoc("pptx/smartart-two-node-ring-arcs.pptx");
    for (sal_Int32 nDiagram = 0; nDiagram < 2; ++nDiagram)
    {
        uno::Reference<drawing::XShape> xDiagram(getShapeFromPage(nDiagram, 0), uno::UNO_QUERY);
        SdrObject* pDiagram(SdrObject::getSdrObjectFromXShape(xDiagram));
        CPPUNIT_ASSERT(pDiagram);
        CPPUNIT_ASSERT(pDiagram->isDiagram());
        pDiagram->getDiagramHelper()->reLayout();
        xDiagram.set(getShapeFromPage(nDiagram, 0), uno::UNO_QUERY);

        std::vector<uno::Reference<drawing::XShape>> aArcs;
        collectShapesWithGeometry(xDiagram, u"ooxml-arc"_ustr, aArcs);
        CPPUNIT_ASSERT_EQUAL(size_t(2), aArcs.size());
        for (const auto& xArc : aArcs)
        {
            uno::Reference<beans::XPropertySet> xProperties(xArc, uno::UNO_QUERY_THROW);
            comphelper::SequenceAsHashMap aGeometry(
                xProperties->getPropertyValue(u"CustomShapeGeometry"_ustr));
            const auto aAdjustments(
                aGeometry[u"AdjustmentValues"_ustr]
                    .get<uno::Sequence<drawing::EnhancedCustomShapeAdjustmentValue>>());
            CPPUNIT_ASSERT_EQUAL(sal_Int32(2), aAdjustments.getLength());
            // the box of each node leaves the ring 36.1 degrees from its middle, and the pads
            // take 18.5 degrees more at each end, the arc above or below spans 70.7 degrees
            const double fStart(aAdjustments[0].Value.get<sal_Int32>() / 60000.0);
            const double fEnd(aAdjustments[1].Value.get<sal_Int32>() / 60000.0);
            CPPUNIT_ASSERT_DOUBLES_EQUAL(70.7, std::fmod(fEnd - fStart + 360.0, 360.0), 1.0);
            CPPUNIT_ASSERT(std::abs(fStart - 234.6) < 1.0 || std::abs(fStart - 54.6) < 1.0);
        }
    }
}

CPPUNIT_TEST_FIXTURE(SdImportTestSmartArt, testFlowBlockArrowBendsRound)
{
    // a curved connector with a body in a row is a block arrow bent round the circle through
    // its ends: curve over the row, longCurve and a diam of less than nothing under it
    const std::pair<OUString, bool> aCases[] = {
        { u"pptx/smartart-flow-block-arc-over.pptx"_ustr, true },
        { u"pptx/smartart-flow-block-arc-under.pptx"_ustr, false },
        { u"pptx/smartart-flow-block-arc-minus-diam.pptx"_ustr, false },
    };
    for (const auto& [rFile, bOver] : aCases)
    {
        createSdImpressDoc(OUStringToOString(rFile, RTL_TEXTENCODING_UTF8).getStr());
        uno::Reference<drawing::XShape> xDiagram(reLayoutDiagram());
        std::vector<uno::Reference<drawing::XShape>> aArrows;
        collectShapesWithGeometry(xDiagram, u"ooxml-circularArrow"_ustr, aArrows);
        collectShapesWithGeometry(xDiagram, u"ooxml-leftCircularArrow"_ustr, aArrows);
        CPPUNIT_ASSERT_EQUAL_MESSAGE(rFile.toUtf8().getStr(), size_t(2), aArrows.size());
        for (const auto& xArrow : aArrows)
        {
            uno::Reference<beans::XPropertySet> xProperties(xArrow, uno::UNO_QUERY_THROW);
            comphelper::SequenceAsHashMap aGeometry(
                xProperties->getPropertyValue(u"CustomShapeGeometry"_ustr));
            const bool bLeft(aGeometry[u"Type"_ustr].get<OUString>()
                             == u"ooxml-leftCircularArrow");
            const auto aAdjustments(
                aGeometry[u"AdjustmentValues"_ustr]
                    .get<uno::Sequence<drawing::EnhancedCustomShapeAdjustmentValue>>());
            const double fThird(aAdjustments[2].Value.get<sal_Int32>() / 60000.0);
            const double fFourth(aAdjustments[3].Value.get<sal_Int32>() / 60000.0);
            // the body runs clockwise from adj4 to adj3, or from adj3 to adj4 for the left one;
            // its middle lies above the circle's middle for angles past 180 degrees
            const double fFrom(bLeft ? fThird : fFourth), fTo(bLeft ? fFourth : fThird);
            const double fMiddle(
                std::fmod(fFrom + std::fmod(fTo - fFrom + 360.0, 360.0) / 2.0, 360.0));
            CPPUNIT_ASSERT_EQUAL_MESSAGE(rFile.toUtf8().getStr(), bOver, fMiddle > 180.0);
        }
    }
}

CPPUNIT_TEST_FIXTURE(SdImportTestSmartArt, testTextMarginsOfAGrownBox)
{
    // the boxes grow in width with their text and state all four margins as 0.2 of the font,
    // 26 pt, and keep them: "goose" stays one word in its box
    createSdImpressDoc("pptx/smartart-width-grows-until-text-fits.pptx");
    uno::Reference<drawing::XShape> xDiagram(reLayoutDiagram());
    uno::Reference<beans::XPropertySet> xBox(findChildShapeByText(xDiagram, u"One"_ustr),
                                             uno::UNO_QUERY_THROW);
    for (const OUString& rSide : { u"TextLeftDistance"_ustr, u"TextUpperDistance"_ustr,
                                   u"TextRightDistance"_ustr, u"TextLowerDistance"_ustr })
        CPPUNIT_ASSERT_EQUAL_MESSAGE(rSide.toUtf8().getStr(), sal_Int32(183),
                                     xBox->getPropertyValue(rSide).get<sal_Int32>());
}

CPPUNIT_TEST_FIXTURE(SdImportTestSmartArt, testNameFontIsNotTheTitleFont)
{
    // the names and the titles each state their font, one for all nodes, and the titles show
    // the transitions, at most as large as the names: the short title boxes keep the names
    // no smaller than their own room asks
    createSdImpressDoc("pptx/smartart-name-and-title-fonts.pptx");
    uno::Reference<drawing::XShape> xDiagram(reLayoutDiagram());
    auto aFirstRunHeight = [&xDiagram](const OUString& rText) {
        uno::Reference<container::XEnumerationAccess> xParagraphs(
            findChildShapeByText(xDiagram, rText), uno::UNO_QUERY_THROW);
        uno::Reference<container::XEnumerationAccess> xParagraph(
            xParagraphs->createEnumeration()->nextElement(), uno::UNO_QUERY_THROW);
        uno::Reference<beans::XPropertySet> xRun(xParagraph->createEnumeration()->nextElement(),
                                                 uno::UNO_QUERY_THROW);
        return xRun->getPropertyValue(u"CharHeight"_ustr).get<double>();
    };
    const double fName(aFirstRunHeight(u"One"_ustr));
    const double fTitle(aFirstRunHeight(u"Blau"_ustr));
    CPPUNIT_ASSERT_GREATER(1.5 * fTitle, fName);
}

CPPUNIT_TEST_FIXTURE(SdImportTestSmartArt, testNameAndTitleBoxesStayInTheirFrame)
{
    // A Name and Title Organization Chart: the title boxes hang out of the name boxes to the
    // right, and the chart is laid out with them, so the last one stays inside the Diagram.
    createSdImpressDoc("pptx/smartart-name-and-title-fonts.pptx");
    uno::Reference<drawing::XShape> xDiagram(reLayoutDiagram());
    // the right of the frame the file gives the Diagram; the group itself grows over all it holds
    const sal_Int32 nRight(o3tl::convert(sal_Int64(2032000 + 8128000), o3tl::Length::emu,
                                         o3tl::Length::mm100));

    for (const OUString& rTitle :
         { u"Blau"_ustr, u"Orange"_ustr, u"Hellgr\u00fcn"_ustr, u"Dunkelgr\u00fcn"_ustr })
    {
        uno::Reference<drawing::XShape> xTitle(findChildShapeByText(xDiagram, rTitle));
        CPPUNIT_ASSERT(xTitle.is());
        CPPUNIT_ASSERT_LESSEQUAL(nRight + 2, xTitle->getPosition().X + xTitle->getSize().Width);
    }

    // the name box keeps its height, the narrower width makes room for the title
    uno::Reference<drawing::XShape> xName(findChildShapeByText(xDiagram, u"One"_ustr));
    CPPUNIT_ASSERT(xName.is());
    CPPUNIT_ASSERT_DOUBLES_EQUAL(0.9 * 0.5 * 1.15,
                                 double(xName->getSize().Height) / xName->getSize().Width, 0.01);
}

CPPUNIT_TEST_FIXTURE(SdImportTestSmartArt, testTextWithItsOwnSizeHasMarginsOfThatSize)
{
    // A Horizontal Bullet List whose texts were set to 24 pt by hand: the margins stated as parts
    // of the font are parts of those 24 pt, not of the size the layout states, so "Eleven" stays
    // on one line.
    createSdImpressDoc("pptx/smartart-own-size-margins.pptx");
    uno::Reference<drawing::XShape> xDiagram(reLayoutDiagram());

    uno::Reference<beans::XPropertySet> xChildren(
        findChildShapeByText(xDiagram, u"Eleven\nTwelve\nThirteen"_ustr), uno::UNO_QUERY_THROW);
    const sal_Int32 nLeft(xChildren->getPropertyValue(u"TextLeftDistance"_ustr).get<sal_Int32>());
    // the layout states lMarg as 0.42 of the font
    CPPUNIT_ASSERT_DOUBLES_EQUAL(o3tl::convert(0.42 * 24, o3tl::Length::pt, o3tl::Length::mm100),
                                 double(nLeft), 5.0);
}

CPPUNIT_TEST_FIXTURE(SdImportTestSmartArt, testBulletIndentGoesWithOwnSize)
{
    // The same Horizontal Bullet List: the bullet indent of the child texts goes with the 24 pt
    // given by hand, so "Forty-one" has room for itself on its line.
    createSdImpressDoc("pptx/smartart-own-size-margins.pptx");
    uno::Reference<drawing::XShape> xDiagram(reLayoutDiagram());

    uno::Reference<container::XEnumerationAccess> xParagraphs(
        findChildShapeByText(xDiagram, u"Forty-one\nForty-two"_ustr), uno::UNO_QUERY_THROW);
    uno::Reference<beans::XPropertySet> xParagraph(
        xParagraphs->createEnumeration()->nextElement(), uno::UNO_QUERY_THROW);
    uno::Reference<container::XIndexAccess> xRules(
        xParagraph->getPropertyValue(u"NumberingRules"_ustr), uno::UNO_QUERY_THROW);
    uno::Sequence<beans::PropertyValue> aLevel;
    xRules->getByIndex(0) >>= aLevel;
    sal_Int32 nLeftMargin(0);
    for (const beans::PropertyValue& rProperty : aLevel)
        if (rProperty.Name == "LeftMargin")
            rProperty.Value >>= nLeftMargin;
    // 228600 EMU, the indent of a 24 pt bullet, in whole hundredths of a millimetre rounded down
    CPPUNIT_ASSERT_EQUAL(sal_Int32(635), nLeftMargin);
}

CPPUNIT_TEST_FIXTURE(SdImportTestSmartArt, testTextWithoutStatedFontStartsAt36)
{
    // A Radial Cluster with one node in the middle: the layout states no font for the middle, so
    // its text starts at 36 pt, where "One" fits, as the reference program draws it.
    createSdImpressDoc("pptx/smartart-unstated-font-starts-at-36.pptx");
    uno::Reference<drawing::XShape> xDiagram(reLayoutDiagram());

    uno::Reference<container::XEnumerationAccess> xParagraphs(
        findChildShapeByText(xDiagram, u"One"_ustr), uno::UNO_QUERY_THROW);
    uno::Reference<container::XEnumerationAccess> xParagraph(
        xParagraphs->createEnumeration()->nextElement(), uno::UNO_QUERY_THROW);
    uno::Reference<beans::XPropertySet> xRun(xParagraph->createEnumeration()->nextElement(),
                                             uno::UNO_QUERY_THROW);
    CPPUNIT_ASSERT_EQUAL(36.0, xRun->getPropertyValue(u"CharHeight"_ustr).get<double>());
}

CPPUNIT_TEST_FIXTURE(SdImportTestSmartArt, testSecondFontTextsShareOneSize)
{
    // A Target List states one second font for the texts of all children, "secFontSz for ch op
    // equ": the three child texts get one size, and their margins are parts of it.
    createSdImpressDoc("pptx/smartart-second-font-group.pptx");
    uno::Reference<drawing::XShape> xDiagram(reLayoutDiagram());

    std::vector<double> aSizes;
    for (const OUString& rText : { u"Eleven\nTwelve\nThirteen"_ustr,
                                   u"Twenty-one\nTwenty-two"_ustr, u"Forty-one\nForty-two"_ustr })
    {
        uno::Reference<drawing::XShape> xShape(findChildShapeByText(xDiagram, rText));
        CPPUNIT_ASSERT(xShape.is());
        uno::Reference<container::XEnumerationAccess> xParagraphs(xShape, uno::UNO_QUERY_THROW);
        uno::Reference<container::XEnumerationAccess> xParagraph(
            xParagraphs->createEnumeration()->nextElement(), uno::UNO_QUERY_THROW);
        uno::Reference<beans::XPropertySet> xRun(xParagraph->createEnumeration()->nextElement(),
                                                 uno::UNO_QUERY_THROW);
        aSizes.push_back(xRun->getPropertyValue(u"CharHeight"_ustr).get<double>());

        // the layout states the margins as 0.3 of the second font
        uno::Reference<beans::XPropertySet> xProperties(xShape, uno::UNO_QUERY_THROW);
        CPPUNIT_ASSERT_DOUBLES_EQUAL(
            o3tl::convert(0.3 * aSizes.back(), o3tl::Length::pt, o3tl::Length::mm100),
            double(xProperties->getPropertyValue(u"TextLeftDistance"_ustr).get<sal_Int32>()), 5.0);
    }
    CPPUNIT_ASSERT_EQUAL(aSizes[0], aSizes[1]);
    CPPUNIT_ASSERT_EQUAL(aSizes[0], aSizes[2]);
}

CPPUNIT_TEST_FIXTURE(SdImportTestSmartArt, testMarginStatedAsPartOfASizeIsInPoints)
{
    // A Picture Organization Chart keeps its text right of the picture with "lMarg refType w
    // fact 1.05" stated by the composite: 1.05 of the width in millimetres, taken as points, as
    // the reference program does, so the names have room and fit at a readable size.
    createSdImpressDoc("pptx/smartart-margin-of-a-size.pptx");
    uno::Reference<drawing::XShape> xDiagram(reLayoutDiagram());

    uno::Reference<drawing::XShape> xName(findChildShapeByText(xDiagram, u"One"_ustr));
    CPPUNIT_ASSERT(xName.is());
    uno::Reference<beans::XPropertySet> xProperties(xName, uno::UNO_QUERY_THROW);
    const double fWidthMm(xName->getSize().Width / 100.0);
    CPPUNIT_ASSERT_DOUBLES_EQUAL(
        o3tl::convert(1.05 * fWidthMm, o3tl::Length::pt, o3tl::Length::mm100),
        double(xProperties->getPropertyValue(u"TextLeftDistance"_ustr).get<sal_Int32>()), 5.0);

    uno::Reference<container::XEnumerationAccess> xParagraphs(xName, uno::UNO_QUERY_THROW);
    uno::Reference<container::XEnumerationAccess> xParagraph(
        xParagraphs->createEnumeration()->nextElement(), uno::UNO_QUERY_THROW);
    uno::Reference<beans::XPropertySet> xRun(xParagraph->createEnumeration()->nextElement(),
                                             uno::UNO_QUERY_THROW);
    CPPUNIT_ASSERT_GREATER(10.0, xRun->getPropertyValue(u"CharHeight"_ustr).get<double>());
}

CPPUNIT_TEST_FIXTURE(SdImportTestSmartArt, testMarginStatedAsAnotherSideTakesItsValue)
{
    // A Trapezoid List states its right margin as its left one, "rMarg refType lMarg": both
    // sides get the same margin.
    createSdImpressDoc("pptx/smartart-margin-as-other-side.pptx");
    uno::Reference<drawing::XShape> xDiagram(reLayoutDiagram());

    uno::Reference<beans::XPropertySet> xText(
        findChildShapeByText(xDiagram, u"Three"_ustr), uno::UNO_QUERY_THROW);
    const sal_Int32 nLeft(xText->getPropertyValue(u"TextLeftDistance"_ustr).get<sal_Int32>());
    CPPUNIT_ASSERT_GREATER(sal_Int32(0), nLeft);
    CPPUNIT_ASSERT_EQUAL(nLeft, xText->getPropertyValue(u"TextRightDistance"_ustr).get<sal_Int32>());
}

CPPUNIT_TEST_FIXTURE(SdImportTestSmartArt, testTurnedTextIsFittedInItsOwnBox)
{
    // A Circle Accent Timeline turns its texts by 295 degrees. Their font is fitted in the box
    // the text has once turned, not in the larger one it covers while the layout runs, so the
    // longest word decides as in the reference program.
    createSdImpressDoc("pptx/smartart-turned-text-own-box.pptx");
    uno::Reference<drawing::XShape> xDiagram(reLayoutDiagram());

    const auto aRunHeight = [&](const OUString& rText) {
        uno::Reference<container::XEnumerationAccess> xParagraphs(
            findChildShapeByText(xDiagram, rText), uno::UNO_QUERY_THROW);
        uno::Reference<container::XEnumerationAccess> xParagraph(
            xParagraphs->createEnumeration()->nextElement(), uno::UNO_QUERY_THROW);
        uno::Reference<beans::XPropertySet> xRun(xParagraph->createEnumeration()->nextElement(),
                                                 uno::UNO_QUERY_THROW);
        return xRun->getPropertyValue(u"CharHeight"_ustr).get<double>();
    };
    CPPUNIT_ASSERT_EQUAL(31.0, aRunHeight(u"Three"_ustr));
    CPPUNIT_ASSERT_EQUAL(17.0, aRunHeight(u"Thirteen"_ustr));
}

CPPUNIT_TEST_FIXTURE(SdImportTestSmartArt, testArialTextFirstLineIsLower)
{
    // An Upward Arrow in Arial shows its texts at 23 pt in the reference program. The first line
    // of a text is lower than the pitch from one line to the next, so 23 pt still fits.
    createSdImpressDoc("pptx/smartart-arial-first-line.pptx");
    uno::Reference<drawing::XShape> xDiagram(reLayoutDiagram());

    uno::Reference<container::XEnumerationAccess> xParagraphs(
        findChildShapeByText(xDiagram, u"Three"_ustr), uno::UNO_QUERY_THROW);
    uno::Reference<container::XEnumerationAccess> xParagraph(
        xParagraphs->createEnumeration()->nextElement(), uno::UNO_QUERY_THROW);
    uno::Reference<beans::XPropertySet> xRun(xParagraph->createEnumeration()->nextElement(),
                                             uno::UNO_QUERY_THROW);
    CPPUNIT_ASSERT_EQUAL(23.0, xRun->getPropertyValue(u"CharHeight"_ustr).get<double>());
}

CPPUNIT_TEST_FIXTURE(SdImportTestSmartArt, testArialTextThatGrowsKeepsItsFirstLine)
{
    // A Bracket List in Arial shows its texts at 34 pt in the reference program. Its child texts
    // grow with their text, and there the first line is as high as the ones after it.
    createSdImpressDoc("pptx/smartart-arial-growing-first-line.pptx");
    uno::Reference<drawing::XShape> xDiagram(reLayoutDiagram());

    uno::Reference<container::XEnumerationAccess> xParagraphs(
        findChildShapeByText(xDiagram, u"One"_ustr), uno::UNO_QUERY_THROW);
    uno::Reference<container::XEnumerationAccess> xParagraph(
        xParagraphs->createEnumeration()->nextElement(), uno::UNO_QUERY_THROW);
    uno::Reference<beans::XPropertySet> xRun(xParagraph->createEnumeration()->nextElement(),
                                             uno::UNO_QUERY_THROW);
    CPPUNIT_ASSERT_EQUAL(34.0, xRun->getPropertyValue(u"CharHeight"_ustr).get<double>());

    // three lines of child text, 49.08 mm high in the reference program
    uno::Reference<drawing::XShape> xChildText(
        findChildShapeByText(xDiagram, u"Eleven\nTwelve\nThirteen"_ustr));
    CPPUNIT_ASSERT(xChildText.is());
    CPPUNIT_ASSERT_DOUBLES_EQUAL(4908.0, double(xChildText->getSize().Height), 10.0);
}

CPPUNIT_TEST_FIXTURE(SdImportTestSmartArt, testChildTextsTakeTheChildSpaceAfter)
{
    // The same Bracket List: its child texts have the space after of a child, 15 percent of the
    // font, which the fit measured with, and not the 35 percent of a parent.
    createSdImpressDoc("pptx/smartart-arial-growing-first-line.pptx");
    uno::Reference<drawing::XShape> xDiagram(reLayoutDiagram());

    uno::Reference<container::XEnumerationAccess> xParagraphs(
        findChildShapeByText(xDiagram, u"Eleven\nTwelve\nThirteen"_ustr), uno::UNO_QUERY_THROW);
    uno::Reference<beans::XPropertySet> xFirst(xParagraphs->createEnumeration()->nextElement(),
                                               uno::UNO_QUERY_THROW);
    // 15 percent of 34 pt in mm100
    CPPUNIT_ASSERT_DOUBLES_EQUAL(
        180.0, double(xFirst->getPropertyValue(u"ParaBottomMargin"_ustr).get<sal_Int32>()), 5.0);
}

CPPUNIT_TEST_FIXTURE(SdImportTestSmartArt, testOnePassLoopsColourByTheirPlace)
{
    // A Target List states the last place of the colour list for all its texts, and the reference
    // program still gives each text the border of its node's place.
    createSdImpressDoc("pptx/smartart-second-font-group.pptx");
    uno::Reference<drawing::XShape> xDiagram(reLayoutDiagram());

    std::set<sal_Int32> aBorders;
    for (const OUString& rText : { u"One"_ustr, u"Two"_ustr, u"Three"_ustr, u"Four"_ustr })
    {
        uno::Reference<drawing::XShape> xText(findChildShapeByText(xDiagram, rText));
        CPPUNIT_ASSERT(xText.is());
        aBorders.insert(xText->getPropertyValue(u"LineColor"_ustr).get<sal_Int32>());
    }
    CPPUNIT_ASSERT_EQUAL(size_t(4), aBorders.size());
}

CPPUNIT_TEST_FIXTURE(SdImportTestSmartArt, testTrailingTabTakesNoRoomInTheFit)
{
    // A Hierarchy List in Arial shows its child texts at 54 pt in the reference program, one of
    // them ends with a tab. At 55 pt a word is too wide for its box.
    createSdImpressDoc("pptx/smartart-arial-trailing-tab.pptx");
    uno::Reference<drawing::XShape> xDiagram(reLayoutDiagram());

    for (const OUString& rText : { u"ChildA1\t"_ustr, u"ChildA2"_ustr })
    {
        CPPUNIT_ASSERT_EQUAL(54.0, firstRunSize(findChildShapeByText(xDiagram, rText)));
    }
}

CPPUNIT_TEST_FIXTURE(SdImportTestSmartArt, testSnakeCellIsOnStepsOfItsWidth)
{
    // A Circular Bending Process in Arial shows the text of its first circle at 29 pt in the
    // reference program. The circles are a whole 2048th of the snake's width, a little smaller
    // than the height would allow, and 30 pt does not fit into them.
    createSdImpressDoc("pptx/smartart-snake-cell-steps.pptx");
    uno::Reference<drawing::XShape> xDiagram(reLayoutDiagram());

    uno::Reference<drawing::XShape> xFirst(
        findChildShapeByText(xDiagram, u"One\nEleven\nTwelve\nThirteen"_ustr));
    CPPUNIT_ASSERT(xFirst.is());
    // the height allows 580.99 of 2048
    CPPUNIT_ASSERT_DOUBLES_EQUAL(580.0 * xDiagram->getSize().Width / 2048.0,
                                 double(xFirst->getSize().Width), 2.0);

    uno::Reference<container::XEnumerationAccess> xParagraphs(xFirst, uno::UNO_QUERY_THROW);
    uno::Reference<container::XEnumerationAccess> xParagraph(
        xParagraphs->createEnumeration()->nextElement(), uno::UNO_QUERY_THROW);
    uno::Reference<beans::XPropertySet> xRun(xParagraph->createEnumeration()->nextElement(),
                                             uno::UNO_QUERY_THROW);
    CPPUNIT_ASSERT_EQUAL(29.0, xRun->getPropertyValue(u"CharHeight"_ustr).get<double>());
}

CPPUNIT_TEST_FIXTURE(SdImportTestSmartArt, testSnakeTriangleTakesTheLayoutTurnOnce)
{
    // The same Circular Bending Process: its triangles have rot 90 in the layout, which comes on
    // top of the way the flow goes, down, right and up, once, and their boxes lie across.
    createSdImpressDoc("pptx/smartart-snake-cell-steps.pptx");
    uno::Reference<drawing::XShape> xDiagram(reLayoutDiagram());

    std::vector<uno::Reference<drawing::XShape>> aTriangles;
    collectShapesWithGeometry(xDiagram, u"ooxml-triangle"_ustr, aTriangles);
    std::vector<sal_Int32> aTurns;
    for (const uno::Reference<drawing::XShape>& xTriangle : aTriangles)
    {
        aTurns.push_back(xTriangle->getPropertyValue(u"RotateAngle"_ustr).get<sal_Int32>());
        // the unturned box lies across the flow
        const awt::Size aSize(xTriangle->getSize());
        CPPUNIT_ASSERT_GREATER(aSize.Height, aSize.Width);
    }
    std::sort(aTurns.begin(), aTurns.end());
    CPPUNIT_ASSERT_EQUAL(size_t(3), aTurns.size());
    CPPUNIT_ASSERT_EQUAL(sal_Int32(0), aTurns[0]);
    CPPUNIT_ASSERT_EQUAL(sal_Int32(18000), aTurns[1]);
    CPPUNIT_ASSERT_EQUAL(sal_Int32(27000), aTurns[2]);
}

CPPUNIT_TEST_FIXTURE(SdImportTestSmartArt, testArialWordsAreMeasuredAtTheirOwnWidth)
{
    // A Trapezoid List in Arial shows its texts at 34 pt in the reference program. Its words are
    // as wide as the font makes them, kerned, and at 35 pt the widest one is wider than its room.
    createSdImpressDoc("pptx/smartart-arial-word-widths.pptx");
    uno::Reference<drawing::XShape> xDiagram(reLayoutDiagram());

    uno::Reference<container::XEnumerationAccess> xParagraphs(
        findChildShapeByText(xDiagram, u"Three"_ustr), uno::UNO_QUERY_THROW);
    uno::Reference<container::XEnumerationAccess> xParagraph(
        xParagraphs->createEnumeration()->nextElement(), uno::UNO_QUERY_THROW);
    uno::Reference<beans::XPropertySet> xRun(xParagraph->createEnumeration()->nextElement(),
                                             uno::UNO_QUERY_THROW);
    CPPUNIT_ASSERT_EQUAL(34.0, xRun->getPropertyValue(u"CharHeight"_ustr).get<double>());
}

CPPUNIT_TEST_FIXTURE(SdImportTestSmartArt, testSnakeLineConnectorsAreDrawn)
{
    // A Repeating Bending Process joins its nodes with lines, dim 1D and connRout bend: along a
    // row straight across, and from the end of a row to the start of the next one down, across
    // and down again, from the second of the points begPts and endPts list
    createSdImpressDoc("pptx/smartart-snake-line-connectors.pptx");
    uno::Reference<drawing::XShape> xDiagram(reLayoutDiagram());

    std::vector<uno::Reference<drawing::XShape>> aConnectors;
    collectShapesWithGeometry(xDiagram, u"ooxml-bentConnector3"_ustr, aConnectors);
    CPPUNIT_ASSERT_EQUAL(size_t(3), aConnectors.size());
    sal_Int32 nTurned(0);
    for (const auto& xConnector : aConnectors)
    {
        uno::Reference<beans::XPropertySet> xProperties(xConnector, uno::UNO_QUERY_THROW);
        if (xProperties->getPropertyValue(u"RotateAngle"_ustr).get<sal_Int32>() != 0)
            ++nTurned;
    }
    CPPUNIT_ASSERT_EQUAL(sal_Int32(1), nTurned);
}

CPPUNIT_TEST_FIXTURE(SdImportTestSmartArt, testSnakeLineConnectorTextStandsInItsMiddle)
{
    // The connectors of a Repeating Bending Process carry texts, 1 to 3. Each stands centred in
    // the middle of its line at its own size, upright also on the line to the next row, which is
    // turned by a quarter.
    createSdImpressDoc("pptx/smartart-snake-connector-text.pptx");
    uno::Reference<drawing::XShape> xDiagram(reLayoutDiagram());

    uno::Reference<drawing::XShape> xToNextRow(findChildShapeByText(xDiagram, u"2"_ustr));
    CPPUNIT_ASSERT(xToNextRow.is());
    uno::Reference<beans::XPropertySet> xProperties(xToNextRow, uno::UNO_QUERY_THROW);
    CPPUNIT_ASSERT_EQUAL(drawing::TextFitToSizeType_NONE,
                         xProperties->getPropertyValue(u"TextFitToSize"_ustr)
                             .get<drawing::TextFitToSizeType>());
    comphelper::SequenceAsHashMap aGeometry(
        xProperties->getPropertyValue(u"CustomShapeGeometry"_ustr));
    CPPUNIT_ASSERT_EQUAL(90.0, aGeometry[u"TextPreRotateAngle"_ustr].get<double>());

    uno::Reference<container::XEnumerationAccess> xParagraphs(xToNextRow, uno::UNO_QUERY_THROW);
    uno::Reference<beans::XPropertySet> xParagraph(
        xParagraphs->createEnumeration()->nextElement(), uno::UNO_QUERY_THROW);
    CPPUNIT_ASSERT_EQUAL(sal_Int16(style::ParagraphAdjust_CENTER),
                         xParagraph->getPropertyValue(u"ParaAdjust"_ustr).get<sal_Int16>());
}

CPPUNIT_TEST_FIXTURE(SdImportTestSmartArt, testOrgChartColumnBranchHangsRightOfItsLine)
{
    // An Organization Chart with five roots side by side, where the nodes of the third level
    // stand in a column below their parent, linDir fromT and chAlign l: every box is of one size,
    // the column stands alignOff 0.25 of a box right of the parent's left, a level apart, and
    // each of its nodes has its connector.
    createSdImpressDoc("pptx/smartart-org-chart-column-branch.pptx");
    uno::Reference<drawing::XShape> xDiagram(reLayoutDiagram());

    const auto aBox = [&](const OUString& rText) {
        uno::Reference<drawing::XShape> xShape(findChildShapeByText(xDiagram, rText));
        CPPUNIT_ASSERT(xShape.is());
        return SdrObject::getSdrObjectFromXShape(xShape)->GetSnapRect();
    };
    const tools::Rectangle aThirteen(aBox(u"Thirteen"_ustr));
    const tools::Rectangle aFirst(aBox(u"Level 3a"_ustr));
    const tools::Rectangle aSecond(aBox(u"Level 3b"_ustr));
    for (const OUString& rText : { u"One"_ustr, u"Zero"_ustr, u"Level 3c"_ustr, u"Forty-two"_ustr })
        CPPUNIT_ASSERT_DOUBLES_EQUAL(double(aThirteen.GetWidth()),
                                     double(aBox(rText).GetWidth()), 2.0);
    CPPUNIT_ASSERT_DOUBLES_EQUAL(aThirteen.Left() + aThirteen.GetWidth() / 4.0,
                                 double(aFirst.Left()), 2.0);
    CPPUNIT_ASSERT_EQUAL(aFirst.Left(), aSecond.Left());
    CPPUNIT_ASSERT_GREATER(aFirst.Bottom(), aSecond.Top());

    std::vector<uno::Reference<drawing::XShape>> aConnectors;
    collectShapesWithGeometry(xDiagram, u"ooxml-bentConnector2"_ustr, aConnectors);
    CPPUNIT_ASSERT_EQUAL(size_t(3), aConnectors.size());
}

CPPUNIT_TEST_FIXTURE(SdImportTestSmartArt, testSidewaysAssistantsPackByLevels)
{
    // A Horizontal Organization Chart whose nodes have assistants: each assistant stands in the
    // level after its node, half a step above it, and the rows are packed by their levels, so
    // two rows that each have an assistant stand one step apart, as the roots do.
    createSdImpressDoc("pptx/smartart-sideways-assistant-levels.pptx");
    uno::Reference<drawing::XShape> xDiagram(reLayoutDiagram());

    const auto aTop = [&](const OUString& rText) {
        uno::Reference<drawing::XShape> xShape(findChildShapeByText(xDiagram, rText));
        CPPUNIT_ASSERT(xShape.is());
        return double(SdrObject::getSdrObjectFromXShape(xShape)->GetSnapRect().Top());
    };
    const double fStep(aTop(u"Two"_ustr) - aTop(u"One"_ustr));
    CPPUNIT_ASSERT_GREATER(0.0, fStep);
    CPPUNIT_ASSERT_DOUBLES_EQUAL(fStep, aTop(u"Eleven"_ustr) - aTop(u"Thirteen"_ustr), 3.0);
    CPPUNIT_ASSERT_DOUBLES_EQUAL(fStep / 2.0, aTop(u"Thirteen"_ustr) - aTop(u"Assistant 1"_ustr),
                                 3.0);
    CPPUNIT_ASSERT_DOUBLES_EQUAL(fStep / 2.0, aTop(u"One"_ustr) - aTop(u"Assistant 2"_ustr), 3.0);
}

CPPUNIT_TEST_FIXTURE(SdImportTestSmartArt, testTableHierarchyNodesAreEquallyHigh)
{
    // A Table Hierarchy states every node equally high, "h for des ptType=node op=equ", and every
    // node and column as high as a node, "h refType=userH". A column of a node with a row of
    // children below needs two nodes and a gap, its sibling without children one node, and the
    // three levels fill the height, assistants included.
    createSdImpressDoc("pptx/smartart-table-hierarchy-equal-nodes.pptx");
    uno::Reference<drawing::XShape> xDiagram(reLayoutDiagram());

    const auto aBox = [&](const OUString& rText) {
        uno::Reference<drawing::XShape> xShape(findChildShapeByText(xDiagram, rText));
        CPPUNIT_ASSERT(xShape.is());
        return SdrObject::getSdrObjectFromXShape(xShape)->GetSnapRect();
    };
    const tools::Rectangle aOne(aBox(u"One"_ustr));
    const tools::Rectangle aThirteen(aBox(u"Thirteen"_ustr));
    const tools::Rectangle aBelow(aBox(u"Assistant 1"_ustr));
    for (const OUString& rText : { u"Assistant 2"_ustr, u"Thirteen"_ustr, u"Assistant 1"_ustr,
                                   u"Two"_ustr })
        CPPUNIT_ASSERT_DOUBLES_EQUAL(double(aOne.GetHeight()), double(aBox(rText).GetHeight()),
                                     3.0);
    CPPUNIT_ASSERT_DOUBLES_EQUAL(double(aThirteen.Top() - aOne.Bottom()),
                                 double(aBelow.Top() - aThirteen.Bottom()), 3.0);
    CPPUNIT_ASSERT_DOUBLES_EQUAL(double(xDiagram->getSize().Height),
                                 double(aBelow.Bottom() - aOne.Top()), 10.0);
}

CPPUNIT_TEST_FIXTURE(SdImportTestSmartArt, testOrgChartAssistantIsAChildWhereLayoutPicksNone)
{
    // A hierarchy whose layout takes every node into the row of children, forEach ptType=node,
    // and picks no assistants of its own: an assistant stands in that row like any child, and
    // every box is of one size.
    createSdImpressDoc("pptx/smartart-org-chart-assistant-as-child.pptx");
    uno::Reference<drawing::XShape> xDiagram(reLayoutDiagram());

    const auto aBox = [&](const OUString& rText) {
        uno::Reference<drawing::XShape> xShape(findChildShapeByText(xDiagram, rText));
        CPPUNIT_ASSERT(xShape.is());
        return SdrObject::getSdrObjectFromXShape(xShape)->GetSnapRect();
    };
    const tools::Rectangle aOne(aBox(u"One"_ustr));
    const tools::Rectangle aAssistant(aBox(u"Assistant 2"_ustr));
    for (const OUString& rText :
         { u"Thirteen\nAssistant 1"_ustr, u"Eleven\nAssistant 3"_ustr, u"Two"_ustr })
    {
        const tools::Rectangle aOther(aBox(rText));
        CPPUNIT_ASSERT_DOUBLES_EQUAL(double(aOne.GetWidth()), double(aOther.GetWidth()), 3.0);
        if (rText != u"Two")
            CPPUNIT_ASSERT_DOUBLES_EQUAL(double(aAssistant.Top()), double(aOther.Top()), 3.0);
    }
    CPPUNIT_ASSERT_DOUBLES_EQUAL(double(aOne.GetWidth()), double(aAssistant.GetWidth()), 3.0);
}

CPPUNIT_TEST_FIXTURE(SdImportTestSmartArt, testDataSizeOfTextNotSetByHandFollowsDiagram)
{
    // The data gives the child texts 20 pt, but no point says its text was set by hand, custT.
    // Such a text takes the Diagram's font, as the reference program does, which fits them
    // much larger.
    createSdImpressDoc("pptx/smartart-data-size-not-by-hand.pptx");
    uno::Reference<drawing::XShape> xDiagram(reLayoutDiagram());

    uno::Reference<container::XEnumerationAccess> xParagraphs(
        findChildShapeByText(xDiagram, u"ChildA2"_ustr), uno::UNO_QUERY_THROW);
    uno::Reference<container::XEnumerationAccess> xParagraph(
        xParagraphs->createEnumeration()->nextElement(), uno::UNO_QUERY_THROW);
    uno::Reference<beans::XPropertySet> xRun(xParagraph->createEnumeration()->nextElement(),
                                             uno::UNO_QUERY_THROW);
    CPPUNIT_ASSERT_GREATER(30.0, xRun->getPropertyValue(u"CharHeight"_ustr).get<double>());
}

CPPUNIT_TEST_FIXTURE(SdImportTestSmartArt, testFixedTextWordsFitItsOwnBox)
{
    // A Sub-Step Process in Arial shows the texts of its circles at 18 pt in the reference
    // program. The circles are fixed boxes, larger than their share of the row, and the words
    // of their texts are fitted to the circles themselves, where "Three" fits at 18 pt.
    createSdImpressDoc("pptx/smartart-fixed-text-own-box-words.pptx");
    uno::Reference<drawing::XShape> xDiagram(reLayoutDiagram());

    uno::Reference<container::XEnumerationAccess> xParagraphs(
        findChildShapeByText(xDiagram, u"Three"_ustr), uno::UNO_QUERY_THROW);
    uno::Reference<container::XEnumerationAccess> xParagraph(
        xParagraphs->createEnumeration()->nextElement(), uno::UNO_QUERY_THROW);
    uno::Reference<beans::XPropertySet> xRun(xParagraph->createEnumeration()->nextElement(),
                                             uno::UNO_QUERY_THROW);
    CPPUNIT_ASSERT_GREATEREQUAL(18.0, xRun->getPropertyValue(u"CharHeight"_ustr).get<double>());
}

CPPUNIT_TEST_FIXTURE(SdImportTestSmartArt, testTextMeasuredOnTheReferenceDevice)
{
    // The circles of a Sub-Step Process in Arial hold "Three" at 18 pt in the reference program,
    // at 19 pt it is wider than the circle. Measured at the screen's resolution the word came
    // out narrower at 19 pt than the font makes it, so it seemed to fit.
    createSdImpressDoc("pptx/smartart-fixed-text-own-box-words.pptx");
    uno::Reference<drawing::XShape> xDiagram(reLayoutDiagram());

    uno::Reference<container::XEnumerationAccess> xParagraphs(
        findChildShapeByText(xDiagram, u"Three"_ustr), uno::UNO_QUERY_THROW);
    uno::Reference<container::XEnumerationAccess> xParagraph(
        xParagraphs->createEnumeration()->nextElement(), uno::UNO_QUERY_THROW);
    uno::Reference<beans::XPropertySet> xRun(xParagraph->createEnumeration()->nextElement(),
                                             uno::UNO_QUERY_THROW);
    CPPUNIT_ASSERT_EQUAL(18.0, xRun->getPropertyValue(u"CharHeight"_ustr).get<double>());
}

CPPUNIT_TEST_FIXTURE(SdImportTestSmartArt, testGrowingTextCornersFollowTheStatedHeight)
{
    // The rounded boxes of this Diagram grow with their text but are stated much higher than it.
    // Their corners, and so the room for "Middle", follow the height they have, not the one of
    // the text: the reference program shows the texts at 40 pt, at 41 "Middle" is too wide.
    createSdImpressDoc("pptx/smartart-growing-text-stated-height-corners.pptx");
    uno::Reference<drawing::XShape> xDiagram(reLayoutDiagram());

    uno::Reference<container::XEnumerationAccess> xParagraphs(
        findChildShapeByText(xDiagram, u"Middle"_ustr), uno::UNO_QUERY_THROW);
    uno::Reference<container::XEnumerationAccess> xParagraph(
        xParagraphs->createEnumeration()->nextElement(), uno::UNO_QUERY_THROW);
    uno::Reference<beans::XPropertySet> xRun(xParagraph->createEnumeration()->nextElement(),
                                             uno::UNO_QUERY_THROW);
    CPPUNIT_ASSERT_EQUAL(40.0, xRun->getPropertyValue(u"CharHeight"_ustr).get<double>());
}

CPPUNIT_TEST_FIXTURE(SdImportTestSmartArt, testSidewaysRowBranchBesideItsNode)
{
    // A Horizontal Organization Chart whose node One hangs its children left, hierBranch l: the
    // branch runs along a row, linDir fromL, and the children stand side by side right of One,
    // its alignOff of 0.75 of a box lower than its top.
    createSdImpressDoc("pptx/smartart-sideways-row-branch.pptx");
    uno::Reference<drawing::XShape> xDiagram(reLayoutDiagram());

    const auto aBox = [&](const OUString& rText) {
        uno::Reference<drawing::XShape> xShape(findChildShapeByText(xDiagram, rText));
        CPPUNIT_ASSERT(xShape.is());
        return SdrObject::getSdrObjectFromXShape(xShape)->GetSnapRect();
    };
    const tools::Rectangle aOne(aBox(u"One"_ustr));
    const tools::Rectangle aEleven(aBox(u"Eleven"_ustr));
    const tools::Rectangle aTwelve(aBox(u"Twelve"_ustr));
    CPPUNIT_ASSERT_EQUAL(aEleven.Top(), aTwelve.Top());
    CPPUNIT_ASSERT_DOUBLES_EQUAL(aOne.Top() + 0.75 * aOne.GetHeight(), double(aEleven.Top()), 5.0);
    CPPUNIT_ASSERT_GREATER(aOne.Right(), aEleven.Left());
    CPPUNIT_ASSERT_GREATER(aEleven.Right(), aTwelve.Left());
}

CPPUNIT_TEST_FIXTURE(SdImportTestSmartArt, testChildOfNoSizeKeepsTheFontOfItsGroup)
{
    // A Captioned Pictures whose third node has no children: its child text is laid out with no
    // size and shows nothing, so the child texts of the other nodes still get their font.
    createSdImpressDoc("pptx/smartart-zero-size-child.pptx");
    uno::Reference<drawing::XShape> xDiagram(reLayoutDiagram());

    for (const OUString& rText : { u"Eleven\nTwelve\nThirteen"_ustr,
                                   u"Twenty-one\nTwenty-two"_ustr, u"Forty-one\nForty-two"_ustr })
    {
        CPPUNIT_ASSERT_EQUAL(7.0, firstRunSize(findChildShapeByText(xDiagram, rText)));
    }
}

CPPUNIT_TEST_FIXTURE(SdImportTestSmartArt, testRingMiddleShrinksInSteps)
{
    // A Converging Radial whose middle may shrink to 0.27 of the ring: the middle goes down in 32
    // steps to the first that stands in the frame, the 31st here, and the ring fills the rest.
    createSdImpressDoc("pptx/smartart-ring-middle-steps.pptx");
    uno::Reference<drawing::XShape> xDiagram(reLayoutDiagram());

    uno::Reference<drawing::XShape> xMiddle(findChildShapeByText(xDiagram, u"One"_ustr));
    CPPUNIT_ASSERT(xMiddle.is());
    CPPUNIT_ASSERT_DOUBLES_EQUAL(1.0 - 31 * 0.73 / 32.0,
                                 static_cast<double>(xMiddle->getSize().Width)
                                     / xDiagram->getSize().Width,
                                 0.001);

    CPPUNIT_ASSERT_EQUAL(42.0, firstRunSize(findChildShapeByText(xDiagram, u"Eleven"_ustr)));
}

CPPUNIT_TEST_FIXTURE(SdImportTestSmartArt, testTextsWithoutFontAreFittedOneByOne)
{
    // A Radial Cluster whose child texts have no font stated at all and no font refers to them:
    // each one is fitted on its own, the longer word comes out smaller.
    createSdImpressDoc("pptx/smartart-unstated-font-one-by-one.pptx");
    uno::Reference<drawing::XShape> xDiagram(reLayoutDiagram());

    const auto aFontOf = [&xDiagram](const OUString& rText) {
        return firstRunSize(findChildShapeByText(xDiagram, rText));
    };
    CPPUNIT_ASSERT_EQUAL(22.0, aFontOf(u"Eleven"_ustr));
    CPPUNIT_ASSERT_EQUAL(22.0, aFontOf(u"Twelve"_ustr));
    CPPUNIT_ASSERT_EQUAL(19.0, aFontOf(u"Thirteen"_ustr));
}

CPPUNIT_PLUGIN_IMPLEMENT();

/* vim:set shiftwidth=4 softtabstop=4 expandtab: */
