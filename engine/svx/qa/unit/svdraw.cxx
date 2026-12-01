/* -*- Mode: C++; tab-width: 4; indent-tabs-mode: nil; c-basic-offset: 4 -*- */
/*
 * This file is part of the Collabora Office project.
 *
 * This Source Code Form is subject to the terms of the Mozilla Public
 * License, v. 2.0. If a copy of the MPL was not distributed with this
 * file, You can obtain one at http://mozilla.org/MPL/2.0/.
 */

#include <config_pdfimport.h>
#include <test/unoapixml_test.hxx>
#include <cstring>

#include <com/sun/star/document/XUndoManagerSupplier.hpp>
#include <com/sun/star/drawing/TextVerticalAdjust.hpp>
#include <com/sun/star/beans/XPropertySet.hpp>
#include <com/sun/star/drawing/XDrawPagesSupplier.hpp>
#include <com/sun/star/drawing/XDrawPage.hpp>
#include <com/sun/star/text/XTextRange.hpp>
#include <com/sun/star/drawing/FillStyle.hpp>
#include <com/sun/star/drawing/LineStyle.hpp>
#include <com/sun/star/drawing/PolyPolygonBezierCoords.hpp>
#include <com/sun/star/drawing/HomogenMatrix3.hpp>
#include <com/sun/star/drawing/ShadeMode.hpp>
#include <com/sun/star/drawing/XShapes.hpp>
#include <com/sun/star/drawing/XDrawView.hpp>
#include <com/sun/star/xml/crypto/SEInitializer.hpp>
#include <com/sun/star/view/XSelectionSupplier.hpp>

#include <extendedprimitive2dxmldump.hxx>
#include <rtl/ustring.hxx>
#include <vcl/virdev.hxx>
#include <svx/sdr/contact/displayinfo.hxx>
#include <svx/sdr/contact/viewcontact.hxx>
#include <svx/sdr/contact/viewobjectcontact.hxx>
#include <svx/svdtrans.hxx>
#include <svx/svdorect.hxx>
#include <svx/svdopath.hxx>
#include <svx/sdangitm.hxx>
#include <svx/unopage.hxx>
#include <svx/svdview.hxx>
#include <svx/svddef.hxx>
#include <svx/svdobj.hxx>
#include <svx/svx3ditems.hxx>
#include <svx/xlineit0.hxx>
#include <svx/xlnstwit.hxx>
#include <svx/svdogrp.hxx>
#include <svx/svdocirc.hxx>
#include <basegfx/matrix/b2dhommatrixtools.hxx>
#include <basegfx/numeric/ftools.hxx>
#include <svx/svdhdl.hxx>
#include <svx/svdograf.hxx>
#include <svx/sdgcpitm.hxx>
#include <vcl/svapp.hxx>
#include <vcl/gfxlink.hxx>
#include <vcl/graphicfilter.hxx>
#include <test/pngtesttools.hxx>
#include <comphelper/scopeguard.hxx>
#include <comphelper/propertyvalue.hxx>
#include <sfx2/viewsh.hxx>
#include <svl/itempool.hxx>
#include <svl/intitem.hxx>
#include <svx/svxids.hrc>
#include <svx/svdomedia.hxx>
#include <vcl/filter/PDFiumLibrary.hxx>
#include <comphelper/sequenceashashmap.hxx>
#include <sfx2/sfxbasemodel.hxx>
#include <svx/signaturelinehelper.hxx>
#include <sfx2/objsh.hxx>

#include <sdr/contact/objectcontactofobjlistpainter.hxx>
#include <com/sun/star/drawing/XShapes.hpp>
#include <svx/svddef.hxx>
#include <svl/eitem.hxx>
#include <tools/XPath.hxx>

using namespace ::com::sun::star;
using namespace ::cpo;

namespace
{
class CountingRect final : public SdrRectObj
{
    std::size_t& mrLayerReadCount;

public:
    CountingRect(SdrModel& rModel, const tools::Rectangle& rRect,
                 std::size_t& rLayerReadCount)
        : SdrRectObj(rModel, rRect)
        , mrLayerReadCount(rLayerReadCount)
    {
    }

    SdrLayerID GetLayer() const override
    {
        ++mrLayerReadCount;
        return SdrObject::GetLayer();
    }
};

/// Tests for svx/source/svdraw/ code.
class SvdrawTest : public UnoApiXmlTest
{
private:
    uno::Reference<xml::crypto::XSEInitializer> mxSEInitializer;
    uno::Reference<xml::crypto::XXMLSecurityContext> mxSecurityContext;

public:
    SvdrawTest()
        : UnoApiXmlTest(u"svx/qa/unit/data/"_ustr)
    {
    }

    void setUp() override;
    void checkCropResolution(TestFilter eFilter, bool bNative, bool bCustomPreferredSize = false);

#if ENABLE_PDFIMPORT
    uno::Reference<xml::crypto::XXMLSecurityContext>& getSecurityContext()
    {
        return mxSecurityContext;
    }
#endif

protected:
    SdrPage* getFirstDrawPageWithAssert();
};

CPPUNIT_TEST_FIXTURE(SvdrawTest, testGroupSetLayerScalesWithChildren)
{
    constexpr std::size_t nRectsPerGroup = 32;
    constexpr std::size_t nRectCount = nRectsPerGroup * 2;
    std::size_t nLayerReadCount = 0;
    std::unique_ptr<SdrModel> pModel(new SdrModel(nullptr, nullptr, true));
    rtl::Reference<SdrObjGroup> pOuter(new SdrObjGroup(*pModel));
    rtl::Reference<SdrObjGroup> pFirstInner(new SdrObjGroup(*pModel));
    rtl::Reference<SdrObjGroup> pSecondInner(new SdrObjGroup(*pModel));

    for (std::size_t i = 0; i < nRectsPerGroup; ++i)
    {
        rtl::Reference<CountingRect> pRect(new CountingRect(
            *pModel, tools::Rectangle(Point(100 * i, 0), Size(100, 100)), nLayerReadCount));
        pRect->NbcSetLayer(SdrLayerID(1));
        pFirstInner->InsertObject(pRect.get());
    }
    for (std::size_t i = 0; i < nRectsPerGroup; ++i)
    {
        rtl::Reference<CountingRect> pRect(new CountingRect(
            *pModel, tools::Rectangle(Point(100 * i, 100), Size(100, 100)), nLayerReadCount));
        pRect->NbcSetLayer(SdrLayerID(1));
        pSecondInner->InsertObject(pRect.get());
    }
    pOuter->InsertObject(pFirstInner.get());
    pOuter->InsertObject(pSecondInner.get());
    pOuter->NbcSetLayer(SdrLayerID(1));

    nLayerReadCount = 0;
    pOuter->NbcSetLayer(SdrLayerID(2));

    CPPUNIT_ASSERT(nLayerReadCount <= 16 * nRectCount);
    CPPUNIT_ASSERT_EQUAL(sal_Int16(2), static_cast<sal_Int16>(pOuter->GetLayer()));
    CPPUNIT_ASSERT_EQUAL(sal_Int16(2), static_cast<sal_Int16>(pFirstInner->GetLayer()));
    CPPUNIT_ASSERT_EQUAL(sal_Int16(2), static_cast<sal_Int16>(pSecondInner->GetLayer()));
}

void SvdrawTest::setUp()
{
    UnoApiTest::setUp();
    MacrosTest::setUpX509(m_directories, u"svx_unit"_ustr);

    mxSEInitializer = xml::crypto::SEInitializer::create(m_xContext);
    mxSecurityContext = mxSEInitializer->createSecurityContext(OUString());
}

SdrPage* SvdrawTest::getFirstDrawPageWithAssert()
{
    uno::Reference<drawing::XDrawPagesSupplier> xDrawPagesSupplier(mxComponent,
                                                                   uno::UNO_QUERY_THROW);
    CPPUNIT_ASSERT(xDrawPagesSupplier.is());
    uno::Reference<drawing::XDrawPages> xDrawPages(xDrawPagesSupplier->getDrawPages());
    uno::Reference<drawing::XDrawPage> xDrawPage(xDrawPages->getDrawPageByIndex(0), uno::UNO_SET_THROW);
    CPPUNIT_ASSERT(xDrawPage.is());

    auto pDrawPage = dynamic_cast<SvxDrawPage*>(xDrawPage.get());
    CPPUNIT_ASSERT(pDrawPage);
    return pDrawPage->GetSdrPage();
}

xmlDocUniquePtr lcl_dumpAndParseFirstObjectWithAssert(SdrPage* pSdrPage)
{
    ScopedVclPtrInstance<VirtualDevice> aVirtualDevice;
    sdr::contact::ObjectContactOfObjListPainter aObjectContact(*aVirtualDevice,
                                                               { pSdrPage->GetObj(0) }, nullptr);
    const auto& rDrawPageVOContact
        = pSdrPage->GetViewContact().GetViewObjectContact(aObjectContact);
    sdr::contact::DisplayInfo aDisplayInfo;
    drawinglayer::primitive2d::Primitive2DContainer xPrimitiveSequence;
    rDrawPageVOContact.getPrimitive2DSequenceHierarchy(aDisplayInfo, xPrimitiveSequence);

    svx::ExtendedPrimitive2dXmlDump aDumper;
    xmlDocUniquePtr pXmlDoc = aDumper.dumpAndParse(xPrimitiveSequence);
    CPPUNIT_ASSERT(pXmlDoc);
    return pXmlDoc;
}

void SvdrawTest::checkCropResolution(TestFilter eFilter, bool bNative, bool bCustomPreferredSize)
{
    OutputDevice* pDevice = Application::GetDefaultDevice();
    const sal_Int32 nOriginalDPIX = pDevice->GetDPIX();
    const sal_Int32 nOriginalDPIY = pDevice->GetDPIY();
    comphelper::ScopeGuard aRestoreDPI([&] {
        pDevice->SetDPIX(nOriginalDPIX);
        pDevice->SetDPIY(nOriginalDPIY);
    });
    const auto cropScale = [](const SdrGrafObj& rObject) {
        const auto& rCrop = rObject.GetMergedItemSet().Get(SDRATTR_GRAFCROP);
        const Size aSize = rObject.GetLogicRect().GetSize();
        return rObject.GetGraphicObject().calculateCropScaling(aSize.Width(), aSize.Height(),
                                                               rCrop.GetLeft(), rCrop.GetTop(),
                                                               rCrop.GetRight(), rCrop.GetBottom());
    };

    // Preserve the appearance seen by the author, including on a HiDPI display.
    for (sal_Int32 nAuthorDPI : { 96, 144 })
    {
        pDevice->SetDPIX(nAuthorDPI);
        pDevice->SetDPIY(nAuthorDPI);
        loadFromFile(u"tdf92375-crop.odp");
        SdrPage* pPage = getFirstDrawPageWithAssert();
        CPPUNIT_ASSERT_EQUAL(size_t(2), pPage->GetObjCount());
        auto* pWithoutDPI = dynamic_cast<SdrGrafObj*>(pPage->GetObj(0));
        auto* pWithDPI = dynamic_cast<SdrGrafObj*>(pPage->GetObj(1));
        CPPUNIT_ASSERT(pWithoutDPI);
        CPPUNIT_ASSERT(pWithDPI);
        if (!bNative)
        {
            // A clipboard bitmap has no native PNG to copy on export.
            pWithoutDPI->SetGraphic(Graphic(pWithoutDPI->GetGraphic().GetBitmap()));
            CPPUNIT_ASSERT(!pWithoutDPI->GetGraphic().IsGfxLink());
        }
        if (bCustomPreferredSize)
        {
            Graphic aGraphic(pWithoutDPI->GetGraphic());
            aGraphic.SetPrefSize(Size(200, 100));
            pWithoutDPI->SetGraphic(aGraphic);
            CPPUNIT_ASSERT(pWithoutDPI->GetGraphic().IsGfxLink());
        }
        const auto aWithoutDPI = cropScale(*pWithoutDPI);
        const auto aWithDPI = cropScale(*pWithDPI);
        const Size aPhysicalSize = pDevice->PixelToLogic(pWithoutDPI->GetGraphic().GetPrefSize(),
                                                         MapMode(MapUnit::Map100thMM));
        const GfxLink aOriginalWithDPI = pWithDPI->GetGraphic().GetGfxLink();
        save(eFilter);
        CPPUNIT_ASSERT_EQUAL(MapUnit::MapPixel,
                             pWithoutDPI->GetGraphic().GetPrefMapMode().GetMapUnit());
        mxComponent->dispose();
        mxComponent.clear();

        pDevice->SetDPIX(nAuthorDPI == 96 ? 144 : 96);
        pDevice->SetDPIY(nAuthorDPI == 96 ? 144 : 96);
        loadFromURL(maTempFile.GetURL());
        pPage = getFirstDrawPageWithAssert();
        CPPUNIT_ASSERT_EQUAL(size_t(2), pPage->GetObjCount());
        pWithoutDPI = dynamic_cast<SdrGrafObj*>(pPage->GetObj(0));
        pWithDPI = dynamic_cast<SdrGrafObj*>(pPage->GetObj(1));
        CPPUNIT_ASSERT(pWithoutDPI);
        CPPUNIT_ASSERT(pWithDPI);
        const auto aReloadedWithoutDPI = cropScale(*pWithoutDPI);
        const auto aReloadedWithDPI = cropScale(*pWithDPI);
        // PNG resolution and the imported physical size use integer units.
        // Their conversion may lose one hundredth of a millimetre.
        const Graphic& rReloaded = pWithoutDPI->GetGraphic();
        CPPUNIT_ASSERT_EQUAL(MapUnit::Map100thMM, rReloaded.GetPrefMapMode().GetMapUnit());
        CPPUNIT_ASSERT_DOUBLES_EQUAL(double(aPhysicalSize.Width()),
                                     double(rReloaded.GetPrefSize().Width()), 1.0);
        CPPUNIT_ASSERT_DOUBLES_EQUAL(double(aPhysicalSize.Height()),
                                     double(rReloaded.GetPrefSize().Height()), 1.0);
        CPPUNIT_ASSERT_DOUBLES_EQUAL(aWithoutDPI.getX(), aReloadedWithoutDPI.getX(), 0.005);
        CPPUNIT_ASSERT_DOUBLES_EQUAL(aWithoutDPI.getY(), aReloadedWithoutDPI.getY(), 0.005);
        CPPUNIT_ASSERT_DOUBLES_EQUAL(aWithDPI.getX(), aReloadedWithDPI.getX(), 0.001);
        CPPUNIT_ASSERT_DOUBLES_EQUAL(aWithDPI.getY(), aReloadedWithDPI.getY(), 0.001);
        const GfxLink aReloadedWithDPILink = pWithDPI->GetGraphic().GetGfxLink();
        CPPUNIT_ASSERT_EQUAL(aOriginalWithDPI.GetDataSize(), aReloadedWithDPILink.GetDataSize());
        CPPUNIT_ASSERT_EQUAL(0,
                             std::memcmp(aOriginalWithDPI.GetData(), aReloadedWithDPILink.GetData(),
                                         aOriginalWithDPI.GetDataSize()));
        mxComponent->dispose();
        mxComponent.clear();
    }
}

CPPUNIT_TEST_FIXTURE(SvdrawTest, testTdf92375) { checkCropResolution(TestFilter::ODP, true); }

CPPUNIT_TEST_FIXTURE(SvdrawTest, testTdf92375Flat) { checkCropResolution(TestFilter::FODP, true); }

CPPUNIT_TEST_FIXTURE(SvdrawTest, testTdf92375Bitmap)
{
    checkCropResolution(TestFilter::ODP, false);
}

CPPUNIT_TEST_FIXTURE(SvdrawTest, testTdf92375FlatBitmap)
{
    checkCropResolution(TestFilter::FODP, false);
}

CPPUNIT_TEST_FIXTURE(SvdrawTest, testTdf92375PreferredSize)
{
    checkCropResolution(TestFilter::ODP, true, true);
}

CPPUNIT_TEST_FIXTURE(SvdrawTest, testTdf92375FlatPreferredSize)
{
    checkCropResolution(TestFilter::FODP, true, true);
}

CPPUNIT_TEST_FIXTURE(SvdrawTest, testPngWithManifestKeepsBytesOnSave)
{
    // An image that carries a content credentials manifest is saved byte for byte unchanged.
    for (TestFilter eFilter : { TestFilter::ODP, TestFilter::FODP })
    {
        loadFromFile(u"tdf92375-crop.odp");
        SdrPage* pPage = getFirstDrawPageWithAssert();
        auto* pImage = dynamic_cast<SdrGrafObj*>(pPage->GetObj(0));
        CPPUNIT_ASSERT(pImage);
        const GfxLink aOriginalLink = pImage->GetGraphic().GetGfxLink();
        SvMemoryStream aOriginal(const_cast<sal_uInt8*>(aOriginalLink.GetData()),
                                 aOriginalLink.GetDataSize(), StreamMode::READ);
        std::vector<sal_uInt8> aWithManifest
            = PngTestTools::insertChunkAfterHeader(aOriginal, "caBX", "synthetic manifest");
        SvMemoryStream aWithManifestStream(aWithManifest.data(), aWithManifest.size(),
                                           StreamMode::READ);
        Graphic aGraphic;
        CPPUNIT_ASSERT_EQUAL(ERRCODE_NONE, GraphicFilter::GetGraphicFilter().ImportGraphic(
                                               aGraphic, u"", aWithManifestStream));
        CPPUNIT_ASSERT_EQUAL(GfxLinkType::NativePng, aGraphic.GetGfxLink().GetType());
        // The image has no pHYs chunk, which is the case where saving adds a physical size.
        CPPUNIT_ASSERT_EQUAL(MapUnit::MapPixel, aGraphic.GetPrefMapMode().GetMapUnit());
        pImage->SetGraphic(aGraphic);

        save(eFilter);
        mxComponent->dispose();
        mxComponent.clear();
        loadFromURL(maTempFile.GetURL());
        pPage = getFirstDrawPageWithAssert();
        pImage = dynamic_cast<SdrGrafObj*>(pPage->GetObj(0));
        CPPUNIT_ASSERT(pImage);
        const GfxLink aSavedLink = pImage->GetGraphic().GetGfxLink();
        CPPUNIT_ASSERT_EQUAL(sal_uInt32(aWithManifest.size()), aSavedLink.GetDataSize());
        CPPUNIT_ASSERT_EQUAL(
            0, std::memcmp(aWithManifest.data(), aSavedLink.GetData(), aWithManifest.size()));
        mxComponent->dispose();
        mxComponent.clear();
    }
}

bool lcl_boolItem(const SdrObject& rObject, sal_uInt16 nWhich)
{
    return static_cast<const SfxBoolItem&>(rObject.GetMergedItem(nWhich)).GetValue();
}

CPPUNIT_TEST_FIXTURE(SvdrawTest, testCopyOf3DObjectKeepsItsSettings)
{
    // a copy of an extrusion or a lathe object looks like the object, so a drag shown on a copy
    // or a pasted copy builds the same lids
    loadFromURL(u"private:factory/sdraw"_ustr);
    uno::Reference<lang::XMultiServiceFactory> xFactory(mxComponent, uno::UNO_QUERY);
    uno::Reference<drawing::XDrawPagesSupplier> xDrawPagesSupplier(mxComponent, uno::UNO_QUERY);
    uno::Reference<drawing::XDrawPage> xDrawPage(
        xDrawPagesSupplier->getDrawPages()->getDrawPageByIndex(0));
    uno::Reference<drawing::XShape> xScene(
        xFactory->createInstance(u"com.sun.star.drawing.Shape3DSceneObject"_ustr),
        uno::UNO_QUERY_THROW);
    xDrawPage->add(xScene);
    uno::Reference<drawing::XShapes> xSceneShapes(xScene, uno::UNO_QUERY_THROW);

    const auto aAdded = [&](const OUString& rService) {
        uno::Reference<drawing::XShape> xShape(xFactory->createInstance(rService),
                                               uno::UNO_QUERY_THROW);
        xSceneShapes->add(xShape);
        // settings unlike those a new object gets
        uno::Reference<beans::XPropertySet> xProperties(xShape, uno::UNO_QUERY_THROW);
        xProperties->setPropertyValue(u"D3DCharacterMode"_ustr, uno::Any(true));
        xProperties->setPropertyValue(u"D3DCloseFront"_ustr, uno::Any(false));
        SdrObject* pObject(SdrObject::getSdrObjectFromXShape(xShape));
        CPPUNIT_ASSERT(pObject);
        return pObject;
    };

    for (const OUString& rService : { u"com.sun.star.drawing.Shape3DExtrudeObject"_ustr,
                                      u"com.sun.star.drawing.Shape3DLatheObject"_ustr })
    {
        SdrObject* pObject(aAdded(rService));
        rtl::Reference<SdrObject> pCopy(pObject->CloneSdrObject(pObject->getSdrModelFromSdrObject()));
        CPPUNIT_ASSERT_MESSAGE(rService.toUtf8().getStr(),
                               lcl_boolItem(*pCopy, SDRATTR_3DOBJ_CHARACTER_MODE));
        CPPUNIT_ASSERT_MESSAGE(rService.toUtf8().getStr(),
                               !lcl_boolItem(*pCopy, SDRATTR_3DOBJ_CLOSE_FRONT));
    }
}

CPPUNIT_TEST_FIXTURE(SvdrawTest, testSemiTransparentText)
{
    // Create a new Draw document with a rectangle.
    loadFromURL(u"private:factory/sdraw"_ustr);
    uno::Reference<lang::XMultiServiceFactory> xFactory(mxComponent, uno::UNO_QUERY);
    uno::Reference<drawing::XShape> xShape(
        xFactory->createInstance(u"com.sun.star.drawing.RectangleShape"_ustr), uno::UNO_QUERY);
    xShape->setSize(awt::Size(10000, 10000));
    xShape->setPosition(awt::Point(1000, 1000));

    uno::Reference<drawing::XDrawPagesSupplier> xDrawPagesSupplier(mxComponent, uno::UNO_QUERY);
    uno::Reference<drawing::XDrawPage> xDrawPage(xDrawPagesSupplier->getDrawPages()->getDrawPageByIndex(0));
    xDrawPage->add(xShape);

    // Add semi-transparent text on the rectangle.
    uno::Reference<text::XTextRange> xShapeText(xShape, uno::UNO_QUERY);
    xShapeText->getText()->setString(u"hello"_ustr);

    uno::Reference<beans::XPropertySet> xShapeProperties(xShape);
    xShapeProperties->setPropertyValue(u"CharColor"_ustr, cpo::uno::Any(COL_RED));
    sal_Int16 nTransparence = 75;
    xShapeProperties->setPropertyValue(u"CharTransparence"_ustr, cpo::uno::Any(nTransparence));

    // Generates drawinglayer primitives for the page.
    auto pDrawPage = dynamic_cast<SvxDrawPage*>(xDrawPage.get());
    CPPUNIT_ASSERT(pDrawPage);
    SdrPage* pSdrPage = pDrawPage->GetSdrPage();
    xmlDocUniquePtr pDocument = lcl_dumpAndParseFirstObjectWithAssert(pSdrPage);

    // Make sure the text is semi-transparent.
    // Without the accompanying fix in place, this test would have failed with:
    // - Expected: 1
    // - Actual  : 0
    // - XPath '//unifiedtransparence' number of nodes is incorrect
    // i.e. the text was just plain red, not semi-transparent.
    sal_Int16 fTransparence
        = getXPath(pDocument, "//unifiedtransparence", "transparence").toInt32();
    CPPUNIT_ASSERT_EQUAL(nTransparence, fTransparence);
}

CPPUNIT_TEST_FIXTURE(SvdrawTest, testHandlePathObjScale)
{
    // Given a path object:
    loadFromURL(u"private:factory/sdraw"_ustr);
    uno::Reference<lang::XMultiServiceFactory> xFactory(mxComponent, uno::UNO_QUERY);
    uno::Reference<drawing::XShape> xShape(
        xFactory->createInstance(u"com.sun.star.drawing.ClosedBezierShape"_ustr), uno::UNO_QUERY);

    // When setting its scale by both using setSize() and scaling in a transform matrix:
    // Set size and basic properties.
    xShape->setPosition(awt::Point(2512, 6062));
    xShape->setSize(awt::Size(112, 112));
    uno::Reference<beans::XPropertySet> xShapeProps(xShape);
    xShapeProps->setPropertyValue(u"FillStyle"_ustr, cpo::uno::Any(drawing::FillStyle_SOLID));
    xShapeProps->setPropertyValue(u"LineStyle"_ustr, cpo::uno::Any(drawing::LineStyle_SOLID));
    xShapeProps->setPropertyValue(u"FillColor"_ustr, cpo::uno::Any(static_cast<sal_Int32>(0)));
    // Add it to the draw page.
    uno::Reference<drawing::XDrawPagesSupplier> xDrawPagesSupplier(mxComponent, uno::UNO_QUERY);
    uno::Reference<drawing::XDrawPage> xDrawPage(xDrawPagesSupplier->getDrawPages()->getDrawPageByIndex(0));
    xDrawPage->add(xShape);
    // Set polygon coordinates.
    drawing::PolyPolygonBezierCoords aPolyPolygonBezierCoords;
    aPolyPolygonBezierCoords.Coordinates = {
        {
            awt::Point(2624, 6118),
            awt::Point(2624, 6087),
            awt::Point(2599, 6062),
            awt::Point(2568, 6062),
            awt::Point(2537, 6062),
            awt::Point(2512, 6087),
            awt::Point(2512, 6118),
            awt::Point(2512, 6149),
            awt::Point(2537, 6175),
            awt::Point(2568, 6174),
            awt::Point(2599, 6174),
            awt::Point(2625, 6149),
            awt::Point(2624, 6118),
        },
    };
    aPolyPolygonBezierCoords.Flags = {
        {
            drawing::PolygonFlags_NORMAL,
            drawing::PolygonFlags_CONTROL,
            drawing::PolygonFlags_CONTROL,
            drawing::PolygonFlags_NORMAL,
            drawing::PolygonFlags_CONTROL,
            drawing::PolygonFlags_CONTROL,
            drawing::PolygonFlags_NORMAL,
            drawing::PolygonFlags_CONTROL,
            drawing::PolygonFlags_CONTROL,
            drawing::PolygonFlags_NORMAL,
            drawing::PolygonFlags_CONTROL,
            drawing::PolygonFlags_CONTROL,
            drawing::PolygonFlags_NORMAL,
        },
    };
    xShapeProps->setPropertyValue(u"PolyPolygonBezier"_ustr,
                                  cpo::uno::Any(aPolyPolygonBezierCoords));
    drawing::HomogenMatrix3 aMatrix;
    aMatrix.Line1.Column1 = 56;
    aMatrix.Line2.Column1 = -97;
    aMatrix.Line3.Column1 = 0;
    aMatrix.Line1.Column2 = 97;
    aMatrix.Line2.Column2 = 56;
    aMatrix.Line3.Column2 = 0;
    aMatrix.Line1.Column3 = 3317;
    aMatrix.Line2.Column3 = 5583;
    aMatrix.Line3.Column3 = 1;
    xShapeProps->setPropertyValue(u"Transformation"_ustr, cpo::uno::Any(aMatrix));

    // Then make sure the scaling is only applied once:
    // Without the accompanying fix in place, this test would have failed with:
    // - Expected: 113
    // - Actual  : 12566
    // i.e. the scaling was applied twice.
    CPPUNIT_ASSERT_EQUAL(static_cast<sal_Int32>(113), xShape->getSize().Width);
}

CPPUNIT_TEST_FIXTURE(SvdrawTest, testTextEditEmptyGrabBag)
{
    // Adapted this test to work with a *real* SmartArt/Diagram (SA). The former
    // test created a 'fake' one and checked if on TextEdit The GrabBag gets deleted.
    // The updated SA text edit *tries* to keep the SA Data (in DiagramHelper_svx
    // attached to SdrObjGroup). It clears the GrabBag, but only if a 'real' SA
    // exists.
    // Thus I added a bugdoc for that task which contains a 'real' SA to test
    // if GrabBag gets cleared on change of the SA model data.

    // load document
    loadFromFile(u"tdf132368.pptx");

    // get DrawPage
    uno::Reference<drawing::XDrawPagesSupplier> xDrawPagesSupplier(mxComponent, uno::UNO_QUERY);
    uno::Reference<drawing::XDrawPage> xDrawPage(xDrawPagesSupplier->getDrawPages()->getDrawPageByIndex(0));

    // get 1st object, this is the SA. Get as GroupObject
    uno::Reference<drawing::XShape> xShape(xDrawPage->getByIndex(0), uno::UNO_QUERY);
    uno::Reference<drawing::XShapes> xGroupShape(xShape, uno::UNO_QUERY);

    // get the GrabBag. After import there may be values, but none anymore
    // starting with 'OOX.*', these are now at the DiagramHelper
    cpo::uno::Sequence<beans::PropertyValue> aGrabBag;
    uno::Reference<beans::XPropertySet> xGroupProps(xGroupShape, uno::UNO_QUERY);
    xGroupProps->getPropertyValue(u"InteropGrabBag"_ustr) >>= aGrabBag;

    if (aGrabBag.hasElements())
    {
        for (sal_Int32 i = 0; i < aGrabBag.getLength(); ++i)
        {
            if (aGrabBag[i].Name.startsWith("OOX"))
                CPPUNIT_ASSERT(false);
        }
    }

    // get the 1st text shape (containing 'A'). There is a BGShape and an Arrow
    // in indices before
    uno::Reference<drawing::XShape> xShapeA(xGroupShape->getByIndex(2), uno::UNO_QUERY);

    // TextEdit: insert a char at the start
    SfxViewShell* pViewShell = SfxViewShell::Current();
    CPPUNIT_ASSERT(pViewShell);
    SdrView* pSdrView = pViewShell->GetDrawView();
    SdrObject* pObject = SdrObject::getSdrObjectFromXShape(xShapeA);
    pSdrView->SdrBeginTextEdit(pObject);
    EditView& rEditView = pSdrView->GetTextEditOutlinerView()->GetEditView();
    rEditView.InsertText(u"X"_ustr);
    pSdrView->SdrEndTextEdit();

    // make sure the grab-bag is empty after change
    xGroupProps->getPropertyValue(u"InteropGrabBag"_ustr) >>= aGrabBag;
    CPPUNIT_ASSERT(!aGrabBag.hasElements());

    // get SdrObjGroup and check, it should still be a Diagram
    SdrObjGroup* pGroup = dynamic_cast<SdrObjGroup*>(SdrObject::getSdrObjectFromXShape(xShape));
    CPPUNIT_ASSERT(nullptr != pGroup);
    CPPUNIT_ASSERT(pGroup->isDiagram());
}

CPPUNIT_TEST_FIXTURE(SvdrawTest, testLineGivesUpItsTurnWhenItIsNoLineAnyMore)
{
    std::unique_ptr<SdrModel> pModel(new SdrModel(nullptr, nullptr, true));
    rtl::Reference<SdrPage> pPage(new SdrPage(*pModel, false));
    pPage->SetSize(Size(10000, 10000));
    pModel->InsertPage(pPage.get(), 0);

    // a line down to the right is turned along its direction, as a line is
    basegfx::B2DPolygon aLine;
    aLine.append(basegfx::B2DPoint(1000, 1000));
    aLine.append(basegfx::B2DPoint(5000, 3000));
    rtl::Reference<SdrPathObj> pLine
        = new SdrPathObj(*pModel, SdrObjKind::Line, basegfx::B2DPolyPolygon(aLine));
    pPage->NbcInsertObject(pLine.get());
    CPPUNIT_ASSERT_EQUAL(SdrObjKind::Line, pLine->GetObjIdentifier());
    CPPUNIT_ASSERT(pLine->GetRotateAngle() != 0_deg100);

    // a point added makes it a polyline, which stands upright around its points
    basegfx::B2DPolygon aThree(aLine);
    aThree.insert(1, basegfx::B2DPoint(3000, 1000));
    pLine->SetPathPoly(basegfx::B2DPolyPolygon(aThree));
    CPPUNIT_ASSERT_EQUAL(SdrObjKind::PolyLine, pLine->GetObjIdentifier());
    CPPUNIT_ASSERT_EQUAL(sal_Int32(0), pLine->GetRotateAngle().get());

    // a line made a curve stands upright as well, its frame as high as the line goes down
    rtl::Reference<SdrPathObj> pOther
        = new SdrPathObj(*pModel, SdrObjKind::Line, basegfx::B2DPolyPolygon(aLine));
    rtl::Reference<SdrObject> pCurve = pOther->ConvertToPolyObj(true, false);
    CPPUNIT_ASSERT_EQUAL(SdrObjKind::PathLine, pCurve->GetObjIdentifier());
    CPPUNIT_ASSERT_EQUAL(sal_Int32(0), pCurve->GetRotateAngle().get());
    basegfx::B2DHomMatrix aMatrix;
    basegfx::B2DPolyPolygon aPath;
    pCurve->TRGetBaseGeometry(aMatrix, aPath);
    basegfx::B2DTuple aScale;
    basegfx::B2DTuple aTranslate;
    double fRotate(0.0);
    double fShearX(0.0);
    aMatrix.decompose(aScale, aTranslate, fRotate, fShearX);
    CPPUNIT_ASSERT_DOUBLES_EQUAL(4000.0, aScale.getX(), 1.0);
    CPPUNIT_ASSERT_DOUBLES_EQUAL(2000.0, aScale.getY(), 1.0);
}

CPPUNIT_TEST_FIXTURE(SvdrawTest, testRectangleObject)
{
    std::unique_ptr<SdrModel> pModel(new SdrModel(nullptr, nullptr, true));
    rtl::Reference<SdrPage> pPage(new SdrPage(*pModel, false));
    pPage->SetSize(Size(1000, 1000));
    pModel->InsertPage(pPage.get(), 0);

    tools::Rectangle aSize(Point(), Size(100, 100));
    rtl::Reference<SdrRectObj> pRectangle = new SdrRectObj(*pModel, aSize);
    pPage->NbcInsertObject(pRectangle.get());
    pRectangle->SetMergedItem(XLineStyleItem(drawing::LineStyle_SOLID));
    pRectangle->SetMergedItem(XLineStartWidthItem(200));

    ScopedVclPtrInstance<VirtualDevice> aVirtualDevice;
    aVirtualDevice->SetOutputSize(Size(2000, 2000));

    SdrView aView(*pModel, aVirtualDevice);
    aView.hideMarkHandles();
    aView.ShowSdrPage(pPage.get());

    sdr::contact::ObjectContactOfObjListPainter aObjectContact(*aVirtualDevice,
                                                               { pPage->GetObj(0) }, nullptr);
    const sdr::contact::ViewObjectContact& rDrawPageVOContact
        = pPage->GetViewContact().GetViewObjectContact(aObjectContact);

    sdr::contact::DisplayInfo aDisplayInfo;
    drawinglayer::primitive2d::Primitive2DContainer xPrimitiveSequence;
    rDrawPageVOContact.getPrimitive2DSequenceHierarchy(aDisplayInfo, xPrimitiveSequence);

    svx::ExtendedPrimitive2dXmlDump aDumper;
    xmlDocUniquePtr pXmlDoc = aDumper.dumpAndParse(xPrimitiveSequence);

    tools::XPath aPath(pXmlDoc.get());
    CPPUNIT_ASSERT(aPath.create("/primitive2D"));

    auto aPolyPoly = aPath.create("/primitive2D/sdrrectangle/group/polypolygoncolor");
    CPPUNIT_ASSERT(aPolyPoly);
    CPPUNIT_ASSERT_EQUAL(u"#729fcf"_ustr, aPolyPoly->attribute("color"));

    auto aPolyPolyPath = aPath.create(aPolyPoly, "/polypolygon");
    CPPUNIT_ASSERT(aPolyPolyPath);
    CPPUNIT_ASSERT_EQUAL(1, aPolyPolyPath->count());
    auto aPolyPolyElement = aPolyPolyPath->at(0);
    CPPUNIT_ASSERT_EQUAL(u"99"_ustr, aPolyPolyElement->attribute(
                                         "height")); // weird Rectangle is created with size 100
    CPPUNIT_ASSERT_EQUAL(u"99"_ustr, aPolyPolyElement->attribute("width"));
    CPPUNIT_ASSERT_EQUAL(u"0"_ustr, aPolyPolyElement->attribute("minx"));
    CPPUNIT_ASSERT_EQUAL(u"0"_ustr, aPolyPolyElement->attribute("miny"));
    CPPUNIT_ASSERT_EQUAL(u"99"_ustr, aPolyPolyElement->attribute("maxx"));
    CPPUNIT_ASSERT_EQUAL(u"99"_ustr, aPolyPolyElement->attribute("maxy"));

    auto aPolyPath
        = aPath.create("/primitive2D/sdrrectangle/group/polypolygoncolor/polypolygon/polygon");
    CPPUNIT_ASSERT(aPolyPath);
    auto aPoints = aPath.create(aPolyPath, "/point");
    CPPUNIT_ASSERT_EQUAL(5, aPoints->count());
    CPPUNIT_ASSERT_EQUAL(u"49.5"_ustr, aPoints->at(0)->attribute("x"));
    CPPUNIT_ASSERT_EQUAL(u"99"_ustr, aPoints->at(0)->attribute("y"));
    CPPUNIT_ASSERT_EQUAL(u"0"_ustr, aPoints->at(1)->attribute("x"));
    CPPUNIT_ASSERT_EQUAL(u"99"_ustr, aPoints->at(1)->attribute("y"));
    CPPUNIT_ASSERT_EQUAL(u"0"_ustr, aPoints->at(2)->attribute("x"));
    CPPUNIT_ASSERT_EQUAL(u"0"_ustr, aPoints->at(2)->attribute("y"));
    CPPUNIT_ASSERT_EQUAL(u"99"_ustr, aPoints->at(3)->attribute("x"));
    CPPUNIT_ASSERT_EQUAL(u"0"_ustr, aPoints->at(3)->attribute("y"));
    CPPUNIT_ASSERT_EQUAL(u"99"_ustr, aPoints->at(4)->attribute("x"));
    CPPUNIT_ASSERT_EQUAL(u"99"_ustr, aPoints->at(4)->attribute("y"));

    auto aStrokePath = aPath.create("/primitive2D/sdrrectangle/group/polygonstroke");
    CPPUNIT_ASSERT(aStrokePath);
    CPPUNIT_ASSERT_EQUAL(1, aStrokePath->count());

    auto aLinePath = aPath.create(aStrokePath, "/line");
    CPPUNIT_ASSERT_EQUAL(u"#3465a4"_ustr, aLinePath->attribute("color"));
    CPPUNIT_ASSERT_EQUAL(u"0"_ustr, aLinePath->attribute("width"));
    CPPUNIT_ASSERT_EQUAL(u"Round"_ustr, aLinePath->attribute("linejoin"));
    CPPUNIT_ASSERT_EQUAL(u"BUTT"_ustr, aLinePath->attribute("linecap"));

    auto aLineContentPath = aPath.create(aStrokePath, "/polygon");
    CPPUNIT_ASSERT_EQUAL(u"49.5,99 0,99 0,0 99,0 99,99"_ustr, aLineContentPath->content());

    // If solid line, then there is no line stroke information
    CPPUNIT_ASSERT_EQUAL(0, aPath.create(aStrokePath, "/stroke")->count());

    pPage->RemoveObject(0);
}

CPPUNIT_TEST_FIXTURE(SvdrawTest, testUndoOfTypingGivesTheFrameItsSizeBack)
{
    // Undoing the typing in a text frame puts the frame back at the size it had before that text
    // was there. A frame that grows to fit its text is made taller while the text is being typed,
    // and handing the earlier text back does not on its own take that height off again.
    loadFromURL(u"private:factory/sdraw"_ustr);
    uno::Reference<lang::XMultiServiceFactory> xFactory(mxComponent, uno::UNO_QUERY);
    uno::Reference<drawing::XShape> xFrame(
        xFactory->createInstance(u"com.sun.star.drawing.TextShape"_ustr), uno::UNO_QUERY);
    uno::Reference<drawing::XDrawPagesSupplier> xDrawPagesSupplier(mxComponent, uno::UNO_QUERY);
    uno::Reference<drawing::XDrawPage> xDrawPage(xDrawPagesSupplier->getDrawPages()->getDrawPageByIndex(0));
    xDrawPage->add(xFrame);
    xFrame->setPropertyValue(u"TextAutoGrowHeight"_ustr, uno::Any(true));
    xFrame->setPropertyValue(u"TextAutoGrowWidth"_ustr, uno::Any(false));
    xFrame->setPosition(awt::Point(1000, 1000));
    xFrame->setSize(awt::Size(6000, 1000));
    const sal_Int32 nHeightBeforeTyping = xFrame->getSize().Height;

    SfxViewShell* pViewShell = SfxViewShell::Current();
    CPPUNIT_ASSERT(pViewShell);
    SdrView* pSdrView = pViewShell->GetDrawView();
    SdrObject* pObject = SdrObject::getSdrObjectFromXShape(xFrame);
    pSdrView->SdrBeginTextEdit(pObject);
    pSdrView->GetTextEditOutlinerView()->GetEditView().InsertText(
        u"one\ntwo\nthree\nfour\nfive\nsix"_ustr);
    pSdrView->SdrEndTextEdit();

    const sal_Int32 nHeightAfterTyping = xFrame->getSize().Height;
    CPPUNIT_ASSERT_GREATER(nHeightBeforeTyping, nHeightAfterTyping);

    uno::Reference<document::XUndoManagerSupplier> xUndoManagerSupplier(mxComponent,
                                                                        uno::UNO_QUERY);
    xUndoManagerSupplier->getUndoManager()->undo();

    // Without the fix the frame kept the height it had grown to while the text was being typed.
    CPPUNIT_ASSERT_EQUAL(nHeightBeforeTyping, xFrame->getSize().Height);
}

CPPUNIT_TEST_FIXTURE(SvdrawTest, testUndoOfTypingKeepsAMoveMadeMeanwhile)
{
    // Undoing the typing in an empty text frame gives the frame back its earlier size where it
    // stands now. A move made after the typing, for example by another user, stays in place.
    loadFromURL(u"private:factory/sdraw"_ustr);
    uno::Reference<lang::XMultiServiceFactory> xFactory(mxComponent, uno::UNO_QUERY);
    uno::Reference<drawing::XShape> xFrame(
        xFactory->createInstance(u"com.sun.star.drawing.TextShape"_ustr), uno::UNO_QUERY);
    uno::Reference<drawing::XDrawPagesSupplier> xDrawPagesSupplier(mxComponent, uno::UNO_QUERY);
    uno::Reference<drawing::XDrawPage> xDrawPage(xDrawPagesSupplier->getDrawPages()->getDrawPageByIndex(0));
    xDrawPage->add(xFrame);
    uno::Reference<beans::XPropertySet> xFrameProperties(xFrame);
    xFrameProperties->setPropertyValue(u"TextAutoGrowHeight"_ustr, uno::Any(true));
    xFrameProperties->setPropertyValue(u"TextAutoGrowWidth"_ustr, uno::Any(false));
    xFrameProperties->setPropertyValue(u"TextVerticalAdjust"_ustr,
                                       uno::Any(drawing::TextVerticalAdjust_TOP));
    xFrame->setPosition(awt::Point(1000, 1000));
    xFrame->setSize(awt::Size(6000, 1000));
    const awt::Size aSizeBeforeTyping = xFrame->getSize();

    SdrView* pSdrView = SfxViewShell::Current()->GetDrawView();
    pSdrView->SdrBeginTextEdit(SdrObject::getSdrObjectFromXShape(xFrame));
    pSdrView->GetTextEditOutlinerView()->GetEditView().InsertText(
        u"one\ntwo\nthree\nfour\nfive\nsix"_ustr);
    pSdrView->SdrEndTextEdit();
    CPPUNIT_ASSERT_GREATER(aSizeBeforeTyping.Height, xFrame->getSize().Height);

    // The frame is moved without an undo step of its own.
    xFrame->setPosition(awt::Point(2000, 3000));

    uno::Reference<document::XUndoManagerSupplier> xUndoManagerSupplier(mxComponent,
                                                                        uno::UNO_QUERY);
    xUndoManagerSupplier->getUndoManager()->undo();

    // Without the fix the frame either kept the height it had grown to, or went back to where it
    // stood before the typing.
    CPPUNIT_ASSERT_EQUAL(aSizeBeforeTyping.Height, xFrame->getSize().Height);
    CPPUNIT_ASSERT_EQUAL(sal_Int32(2000), xFrame->getPosition().X);
    CPPUNIT_ASSERT_EQUAL(sal_Int32(3000), xFrame->getPosition().Y);
}

CPPUNIT_TEST_FIXTURE(SvdrawTest, testAutoHeightMultiColShape)
{
    // Given a document containing a shape that has:
    // 1) automatic height (resize shape to fix text)
    // 2) multiple columns (2)
    loadFromFile(u"auto-height-multi-col-shape.pptx");

    // Make sure the in-file shape height is kept, even if nominally the shape height is
    // automatic:
    uno::Reference<drawing::XDrawPagesSupplier> xDrawPagesSupplier(mxComponent, uno::UNO_QUERY);
    uno::Reference<drawing::XDrawPage> xDrawPage(xDrawPagesSupplier->getDrawPages()->getDrawPageByIndex(0));
    uno::Reference<drawing::XShape> xShape(xDrawPage->getByIndex(0), uno::UNO_QUERY);
    // Without the accompanying fix in place, this test would have failed with:
    // - Expected: 6882
    // - Actual  : 3452
    // i.e. the shape height was smaller than expected, leading to a 2 columns layout instead of
    // laying out all the text in the first column.
    // 2477601 is from slide1.xml, <a:ext cx="4229467" cy="2477601"/>.
    CPPUNIT_ASSERT_DOUBLES_EQUAL(
        static_cast<sal_Int32>(o3tl::convert(2477601, o3tl::Length::emu, o3tl::Length::mm100)),
        xShape->getSize().Height, 1);
}

CPPUNIT_TEST_FIXTURE(SvdrawTest, testFontWorks)
{
    loadFromFile(u"FontWork.odg");

    uno::Reference<drawing::XDrawPagesSupplier> xDrawPagesSupplier(mxComponent,
                                                                   uno::UNO_QUERY_THROW);
    CPPUNIT_ASSERT(xDrawPagesSupplier.is());
    uno::Reference<drawing::XDrawPages> xDrawPages(xDrawPagesSupplier->getDrawPages());
    uno::Reference<drawing::XDrawPage> xDrawPage(xDrawPages->getDrawPageByIndex(0), uno::UNO_SET_THROW);
    CPPUNIT_ASSERT(xDrawPage.is());
    uno::Reference<drawing::XShape> xShape(xDrawPage->getByIndex(0), uno::UNO_QUERY);
    CPPUNIT_ASSERT(xShape.is());

    auto pDrawPage = dynamic_cast<SvxDrawPage*>(xDrawPage.get());
    CPPUNIT_ASSERT(pDrawPage);
    SdrPage* pSdrPage = pDrawPage->GetSdrPage();
    xmlDocUniquePtr pXmlDoc = lcl_dumpAndParseFirstObjectWithAssert(pSdrPage);

    tools::XPath aXPath(pXmlDoc.get());
    CPPUNIT_ASSERT_EQUAL(1, aXPath.create("/primitive2D")->count());
    CPPUNIT_ASSERT_EQUAL(u"Perspective"_ustr,
                         aXPath.create("//scene")->attribute("projectionMode"));

    auto aFillPath = aXPath.create("//scene/extrude3D[1]/fill");
    CPPUNIT_ASSERT_EQUAL(u"#ff0000"_ustr, aFillPath->attribute("color"));

    auto aMaterialPath = aXPath.create("//scene/extrude3D[1]/object3Dattributes/material");
    CPPUNIT_ASSERT_EQUAL(u"#ff0000"_ustr, aMaterialPath->attribute("color"));

    // ODF default 50% is represented by Specular Intensity = 2^5. The relationship is not linear.
    CPPUNIT_ASSERT_EQUAL(u"32"_ustr, aMaterialPath->attribute("specularIntensity"));
}

CPPUNIT_TEST_FIXTURE(SvdrawTest, testTdf148000_EOLinCurvedText)
{
    std::vector<OUString> aFilenames
        = { u"tdf148000_EOLinCurvedText.pptx"_ustr, u"tdf148000_EOLinCurvedText_New.odp"_ustr,
            u"tdf148000_EOLinCurvedText_Legacy.odp"_ustr };

    for (int i = 0; i < 3; i++)
    {
        loadFromFile(aFilenames[i]);

        SdrPage* pSdrPage = getFirstDrawPageWithAssert();

        xmlDocUniquePtr pXmlDoc = lcl_dumpAndParseFirstObjectWithAssert(pSdrPage);
        tools::XPath aXPath(pXmlDoc.get());

        // this is a group shape, hence 2 nested objectinfo
        auto aBasePath = aXPath.create("/primitive2D/objectinfo[4]/objectinfo/unhandled/group/"
                                       "unhandled/group/polypolygoncolor/polypolygon");

        // The text is: "O" + eop + "O" + eol + "O"
        // It should be displayed as 3 line of text. (1 "O" letter in every line)

        sal_Int32 nY1 = aXPath.create(aBasePath, "/polygon[1]/point[1]")->attribute("y").toInt32();
        sal_Int32 nY2 = aXPath.create(aBasePath, "/polygon[3]/point[1]")->attribute("y").toInt32();
        sal_Int32 nY3 = aXPath.create(aBasePath, "/polygon[5]/point[1]")->attribute("y").toInt32();

        sal_Int32 nDiff21 = nY2 - nY1;
        sal_Int32 nDiff32 = nY3 - nY2;

        // the 2. "O" must be positioned much lower as the 1. "O". (the eop break the line)
        CPPUNIT_ASSERT_GREATER(sal_Int32(300), nDiff21);
        if (i < 2)
        {
            // the 3. "O" must be positioned even lower with 1 line. (the eol must break the line as well)
            CPPUNIT_ASSERT_LESS(sal_Int32(50), abs(nDiff32 - nDiff21));
        }
        else
        {
            // In legacy mode, the 3. "O" must be positioned about the same high as the 2. "O"
            // the eol not break the line.
            CPPUNIT_ASSERT_LESS(sal_Int32(50), nDiff32);
        }
    }
}

CPPUNIT_TEST_FIXTURE(SvdrawTest, testTdf148000_CurvedTextWidth)
{
    std::vector<OUString> aFilenames
        = { u"tdf148000_CurvedTextWidth.pptx"_ustr, u"tdf148000_CurvedTextWidth_New.odp"_ustr,
            u"tdf148000_CurvedTextWidth_Legacy.odp"_ustr };

    for (int i = 0; i < 3; i++)
    {
        loadFromFile(aFilenames[i]);

        SdrPage* pSdrPage = getFirstDrawPageWithAssert();

        xmlDocUniquePtr pXmlDoc = lcl_dumpAndParseFirstObjectWithAssert(pSdrPage);
        tools::XPath aXPath(pXmlDoc.get());

        auto aBasePath = aXPath.create("/primitive2D/objectinfo[4]/objectinfo/unhandled/group/"
                                       "unhandled/group/polypolygoncolor/polypolygon");

        // The text is: 7 line od "OOOOOOO"
        // Take the x coord of the 4 "O" on the corners
        sal_Int32 nX1 = aXPath.create(aBasePath, "/polygon[1]/point[1]")->attribute("x").toInt32();
        sal_Int32 nX2 = aXPath.create(aBasePath, "/polygon[13]/point[1]")->attribute("x").toInt32();
        sal_Int32 nX3 = aXPath.create(aBasePath, "/polygon[85]/point[1]")->attribute("x").toInt32();
        sal_Int32 nX4 = aXPath.create(aBasePath, "/polygon[97]/point[1]")->attribute("x").toInt32();

        if (i < 2)
        {
            // All the lines should be positioned similar (start/end is similar)
            CPPUNIT_ASSERT_LESS(sal_Int32(150), abs(nX3 - nX1));
            CPPUNIT_ASSERT_LESS(sal_Int32(150), abs(nX4 - nX2));
        }
        else
        {
            // In legacy mode, the outer lines become much wider
            CPPUNIT_ASSERT_GREATER(sal_Int32(1500), nX3 - nX1);
            CPPUNIT_ASSERT_GREATER(sal_Int32(1500), nX2 - nX4);
        }
    }
}

CPPUNIT_TEST_FIXTURE(SvdrawTest, testSurfaceMetal)
{
    loadFromFile(u"tdf140321_metal.odp");

    SdrPage* pSdrPage = getFirstDrawPageWithAssert();

    xmlDocUniquePtr pXmlDoc = lcl_dumpAndParseFirstObjectWithAssert(pSdrPage);

    // ODF specifies for metal = true specular color as rgb(200,200,200) and adding 15 to specularity
    // Together with extrusion-first-light-level 67% and extrusion-specularity 80% factor is
    // 0.67*0.8 * 200/255 = 0.42 and color #6b6b6b
    assertXPath(pXmlDoc, "(//material)[1]", "specular", u"#6b6b6b");
    // 3D specularIntensity = 2^(50/10) + 15 = 47, with default extrusion-shininess 50%
    assertXPath(pXmlDoc, "(//material)[1]", "specularIntensity", u"47");
}

CPPUNIT_TEST_FIXTURE(SvdrawTest, testExtrusionPhong)
{
    loadFromFile(u"tdf140321_phong.odp");

    SdrPage* pSdrPage = getFirstDrawPageWithAssert();

    xmlDocUniquePtr pXmlDoc = lcl_dumpAndParseFirstObjectWithAssert(pSdrPage);

    // The rendering method and normals kind were always 'Flat' without the patch.
    assertXPath(pXmlDoc, "//scene", "shadeMode", u"Phong");
    assertXPath(pXmlDoc, "//object3Dattributes", "normalsKind", u"Specific");
}

CPPUNIT_TEST_FIXTURE(SvdrawTest, testSurfaceMattePPT)
{
    loadFromFile(u"tdf140321_Matte_import.ppt");

    SdrPage* pSdrPage = getFirstDrawPageWithAssert();

    xmlDocUniquePtr pXmlDoc = lcl_dumpAndParseFirstObjectWithAssert(pSdrPage);

    // The preset 'matte' sets the specularity of material to 0. But that alone does not make the
    // rendering 'matte' in LO. To get a 'matte' effect in LO, specularity of the light need to be
    // false in addition. To get this, first light is set off and values from first light are copied
    // to forth light, as only first light is specular. Because first and third lights are off, the
    // forth light is the second one in the dump. The gray color corresponding to
    // FirstLightLevel = 38000/2^16 is #949494.
    assertXPath(pXmlDoc, "(//material)[1]", "specular", u"#000000");
    assertXPath(pXmlDoc, "(//light)[2]", "color", u"#949494");
    // To make the second light soft, part of its intensity is moved to lights 5,6,7 and 8.
    assertXPath(pXmlDoc, "(//light)[1]", "color", u"#1e1e1e");
    assertXPath(pXmlDoc, "(//light)[3]", "color", u"#3b3b3b");
    // The 3D property specularIntensity is not related to 'extrusion-specularity' but to
    // 'extrusion-shininess'. specularIntensity = 2^(shininess/10), here default 32.
    assertXPath(pXmlDoc, "(//material)[1]", "specularIntensity", u"32");
}

CPPUNIT_TEST_FIXTURE(SvdrawTest, testMaterialSpecular)
{
    loadFromFile(u"tdf140321_material_specular.odp");

    SdrPage* pSdrPage = getFirstDrawPageWithAssert();

    xmlDocUniquePtr pXmlDoc = lcl_dumpAndParseFirstObjectWithAssert(pSdrPage);
    CPPUNIT_ASSERT(pXmlDoc);

    // 3D specular color is derived from properties 'extrusion-specularity' and 'extrusion-first-light
    // -level'. 3D specularIntensity is derived from property 'draw:extrusion-shininess'. Both are
    // object properties, not scene properties. Those were wrong in various forms before the patch.
    // Specularity = 77% * first-light-level 67% = 0.5159, which corresponds to gray color #848484.
    assertXPath(pXmlDoc, "(//material)[1]", "specular", u"#848484");
    // extrusion-shininess 50% corresponds to 3D specularIntensity 32, use 2^(50/10).
    assertXPath(pXmlDoc, "(//material)[1]", "specularIntensity", u"32");
    // extrusion-first-light-level 67% corresponds to gray color #ababab, use 255 * 0.67.
    assertXPath(pXmlDoc, "(//light)[1]", "color", u"#ababab");
    // The first light is harsh, the second light soft. So the 3D scene should have 6 lights (1+1+4).
    assertXPath(pXmlDoc, "//light", 6);
}

CPPUNIT_TEST_FIXTURE(SvdrawTest, testVideoSnapshot)
{
    // Given a slide with a media shape, containing a 4 sec video, red-green-blue-black being the 4
    // seconds:
    loadFromFile(u"video-snapshot.pptx");
    SdrPage* pSdrPage = getFirstDrawPageWithAssert();
    auto pSdrMediaObj = dynamic_cast<SdrMediaObj*>(pSdrPage->GetObj(0));

    // When getting the red snapshot of the video:
    Graphic aSnapshot(pSdrMediaObj->getSnapshot());

    // Then make sure the color is correct:
    const Bitmap& rBitmap = aSnapshot.GetBitmapRef();
    // Without the accompanying fix in place, this test would have failed with:
    // - Expected: rgba[ff0000ff]
    // - Actual  : rgba[000000ff]
    // i.e. the preview was black, not ~red; since we seeked 3 secs into the video, while PowerPoint
    // doesn't do that.
    CPPUNIT_ASSERT_EQUAL(Color(0xfe, 0x0, 0x0), rBitmap.GetPixelColor(0, 0));

    // Without the accompanying fix in place, this test would have failed with:
    // - Expected: 321
    // - Actual  : 640
    // i.e. ~25% crop from left and right should result in half width, but it was not reduced.
    CPPUNIT_ASSERT_EQUAL(static_cast<tools::Long>(321), rBitmap.GetSizePixel().getWidth());
}

CPPUNIT_TEST_FIXTURE(SvdrawTest, testPageViewDrawLayerClip)
{
    // Given a document with 2 pages, first page footer has an off-page line shape:
    loadFromFile(u"page-view-draw-layer-clip.docx");

    // When saving that document to PDF:
    save(TestFilter::PDF_WRITER);

    // Then make sure that line shape gets clipped:
    std::unique_ptr<vcl::pdf::PDFiumDocument> pDoc = parsePDFExport();
    if (!pDoc)
    {
        return;
    }
    std::unique_ptr<vcl::pdf::PDFiumPage> pPage1 = pDoc->openPage(0);
    CPPUNIT_ASSERT_EQUAL(3, pPage1->getObjectCount());
    std::unique_ptr<vcl::pdf::PDFiumPage> pPage2 = pDoc->openPage(1);
    // Without the accompanying fix in place, this test would have failed with:
    // - Expected: 2
    // - Actual  : 3
    // i.e. the 2nd page had a line shape from the first page's footer.
    CPPUNIT_ASSERT_EQUAL(2, pPage2->getObjectCount());
}

CPPUNIT_TEST_FIXTURE(SvdrawTest, testRectangleObjectMove)
{
    std::unique_ptr<SdrModel> pModel(new SdrModel(nullptr, nullptr, true));
    rtl::Reference<SdrPage> pPage(new SdrPage(*pModel, false));
    pPage->SetSize(Size(50000, 50000));
    pModel->InsertPage(pPage.get(), 0);

    tools::Rectangle aRect(Point(), Size(100, 100));
    rtl::Reference<SdrRectObj> pRectangleObject = new SdrRectObj(*pModel, aRect);
    pPage->NbcInsertObject(pRectangleObject.get());

    CPPUNIT_ASSERT_EQUAL(tools::Rectangle(Point(), Size(100, 100)),
                         pRectangleObject->GetLogicRect());
    pRectangleObject->NbcMove({ 100, 100 });
    CPPUNIT_ASSERT_EQUAL(tools::Rectangle(Point(100, 100), Size(100, 100)),
                         pRectangleObject->GetLogicRect());

    pPage->RemoveObject(0);
}

CPPUNIT_TEST_FIXTURE(SvdrawTest, testMoveProtectedShapeIgnoresGeoAttr)
{
    // cool#7286: SdrEditView::SetGeoAttrToMarked is what commits a shape drag
    // done with the mouse. It checked only whether the marked object could
    // move at all, never whether its position was protected, so a
    // position-protected shape still moved.
    std::unique_ptr<SdrModel> pModel(new SdrModel(nullptr, nullptr, true));
    rtl::Reference<SdrPage> pPage(new SdrPage(*pModel, false));
    pPage->SetSize(Size(50000, 50000));
    pModel->InsertPage(pPage.get(), 0);

    tools::Rectangle aRect(Point(100, 100), Size(100, 100));
    rtl::Reference<SdrRectObj> pRectangleObject = new SdrRectObj(*pModel, aRect);
    pPage->NbcInsertObject(pRectangleObject.get());
    pRectangleObject->SetMoveProtect(true);

    ScopedVclPtrInstance<VirtualDevice> aVirtualDevice;
    SdrView aView(*pModel, aVirtualDevice);
    aView.ShowSdrPage(pPage.get());
    aView.MarkObj(pRectangleObject.get(), aView.GetSdrPageView());

    SfxItemSet aNewPos(pModel->GetItemPool(),
                       svl::Items<SID_ATTR_TRANSFORM_POS_X, SID_ATTR_TRANSFORM_POS_Y>);
    aNewPos.Put(SfxInt32Item(SID_ATTR_TRANSFORM_POS_X, 500));
    aNewPos.Put(SfxInt32Item(SID_ATTR_TRANSFORM_POS_Y, 500));
    aView.SetGeoAttrToMarked(aNewPos);

    // Without the fix, this would have moved the shape to (500, 500),
    // ignoring the protection flag.
    CPPUNIT_ASSERT_EQUAL(tools::Rectangle(Point(100, 100), Size(100, 100)),
                         pRectangleObject->GetLogicRect());

    pPage->RemoveObject(0);
}

CPPUNIT_TEST_FIXTURE(SvdrawTest, testResizeProtectedShapeIgnoresGeoAttr)
{
    // cool#7286: same gap as testMoveProtectedShapeIgnoresGeoAttr, but for
    // the size protection flag.
    std::unique_ptr<SdrModel> pModel(new SdrModel(nullptr, nullptr, true));
    rtl::Reference<SdrPage> pPage(new SdrPage(*pModel, false));
    pPage->SetSize(Size(50000, 50000));
    pModel->InsertPage(pPage.get(), 0);

    tools::Rectangle aRect(Point(100, 100), Size(100, 100));
    rtl::Reference<SdrRectObj> pRectangleObject = new SdrRectObj(*pModel, aRect);
    pPage->NbcInsertObject(pRectangleObject.get());
    pRectangleObject->SetResizeProtect(true);

    ScopedVclPtrInstance<VirtualDevice> aVirtualDevice;
    SdrView aView(*pModel, aVirtualDevice);
    aView.ShowSdrPage(pPage.get());
    aView.MarkObj(pRectangleObject.get(), aView.GetSdrPageView());

    SfxItemSet aNewSize(pModel->GetItemPool(),
                        svl::Items<SID_ATTR_TRANSFORM_WIDTH, SID_ATTR_TRANSFORM_HEIGHT>);
    aNewSize.Put(SfxUInt32Item(SID_ATTR_TRANSFORM_WIDTH, 500));
    aNewSize.Put(SfxUInt32Item(SID_ATTR_TRANSFORM_HEIGHT, 500));
    aView.SetGeoAttrToMarked(aNewSize);

    // Without the fix, this would have grown the shape to 500x500, ignoring
    // the protection flag.
    CPPUNIT_ASSERT_EQUAL(tools::Rectangle(Point(100, 100), Size(100, 100)),
                         pRectangleObject->GetLogicRect());

    pPage->RemoveObject(0);
}

CPPUNIT_TEST_FIXTURE(SvdrawTest, testRotateAboutPointInDocumentCoordinates)
{
    // With addPageMargin the point to turn about arrives in document coordinates. A square
    // turned about its own middle stays where it is, whatever margin the page has.
    std::unique_ptr<SdrModel> pModel(new SdrModel(nullptr, nullptr, true));
    rtl::Reference<SdrPage> pPage(new SdrPage(*pModel, false));
    pPage->SetSize(Size(50000, 50000));
    pPage->SetBorder(1000, 1000, 1000, 1000);
    pModel->InsertPage(pPage.get(), 0);

    tools::Rectangle aRect(Point(10000, 10000), Size(2000, 2000));
    rtl::Reference<SdrRectObj> pRectangleObject = new SdrRectObj(*pModel, aRect);
    pPage->NbcInsertObject(pRectangleObject.get());

    ScopedVclPtrInstance<VirtualDevice> aVirtualDevice;
    SdrView aView(*pModel, aVirtualDevice);
    aView.ShowSdrPage(pPage.get());
    aView.MarkObj(pRectangleObject.get(), aView.GetSdrPageView());

    const Point aCenter(aRect.Center());
    SfxItemSet aTurn(pModel->GetItemPool(),
                     svl::Items<SID_ATTR_TRANSFORM_ROT_X, SID_ATTR_TRANSFORM_DELTA_ANGLE>);
    aTurn.Put(SfxInt32Item(SID_ATTR_TRANSFORM_ROT_X, aCenter.X()));
    aTurn.Put(SfxInt32Item(SID_ATTR_TRANSFORM_ROT_Y, aCenter.Y()));
    aTurn.Put(SdrAngleItem(SID_ATTR_TRANSFORM_DELTA_ANGLE, 9000_deg100));
    aView.SetGeoAttrToMarked(aTurn, /*addPageMargin=*/true);

    // Without the fix, the page margin went on top of the point, and the square landed a margin
    // away from where it started.
    const Point aNewCenter(pRectangleObject->GetSnapRect().Center());
    CPPUNIT_ASSERT_DOUBLES_EQUAL(double(aCenter.X()), double(aNewCenter.X()), 2.0);
    CPPUNIT_ASSERT_DOUBLES_EQUAL(double(aCenter.Y()), double(aNewCenter.Y()), 2.0);

    pPage->RemoveObject(0);
}

CPPUNIT_TEST_FIXTURE(SvdrawTest, testHandleDragTurnsByTheAngleItIsAskedFor)
{
    // A handle drag is given the point the handle should move to, and the shape turns so that
    // the handle lands on that point. When several shapes are selected, each one turns about
    // its own middle. A drag to a point twenty degrees round turns the shape by twenty
    // degrees, so the shapes follow the pointer all the way round.
    std::unique_ptr<SdrModel> pModel(new SdrModel(nullptr, nullptr, true));
    rtl::Reference<SdrPage> pPage(new SdrPage(*pModel, false));
    pPage->SetSize(Size(50000, 50000));
    pModel->InsertPage(pPage.get(), 0);

    rtl::Reference<SdrRectObj> pFirstObject(
        new SdrRectObj(*pModel, tools::Rectangle(Point(10000, 10000), Size(2000, 2000))));
    pPage->NbcInsertObject(pFirstObject.get());
    rtl::Reference<SdrRectObj> pSecondObject(
        new SdrRectObj(*pModel, tools::Rectangle(Point(20000, 10000), Size(2000, 2000))));
    pPage->NbcInsertObject(pSecondObject.get());

    ScopedVclPtrInstance<VirtualDevice> aVirtualDevice;
    SdrView aView(*pModel, aVirtualDevice);
    aView.ShowSdrPage(pPage.get());
    aView.MarkObj(pFirstObject.get(), aView.GetSdrPageView());
    aView.MarkObj(pSecondObject.get(), aView.GetSdrPageView());

    // Every object of the selection carries a rotate handle above its middle.
    const SdrHdlList& rHandleList = aView.GetHdlList();
    sal_uInt32 nRotateHandle = 0;
    const SdrHdl* pRotateHandle = nullptr;
    for (size_t nHandle = 0; nHandle < rHandleList.GetHdlCount(); ++nHandle)
    {
        if (rHandleList.GetHdl(nHandle)->GetKind() == SdrHdlKind::Rotate)
        {
            nRotateHandle = nHandle;
            pRotateHandle = rHandleList.GetHdl(nHandle);
            break;
        }
    }
    CPPUNIT_ASSERT(pRotateHandle);

    const SdrObject* pTurnedObject = pRotateHandle->GetObj();
    CPPUNIT_ASSERT(pTurnedObject);
    const Point aCentre(pTurnedObject->GetSnapRect().Center());
    const double fRadius = aCentre.Y() - pRotateHandle->GetPos().Y();
    const double fTurn = basegfx::deg2rad(20.0);
    const Point aTarget(aCentre.X() - basegfx::fround(fRadius * sin(fTurn)),
                        aCentre.Y() - basegfx::fround(fRadius * cos(fTurn)));

    // A mouse event that carries the shift key switches angle snapping on, and the view keeps
    // it on until another mouse event arrives.
    aView.SetAngleSnapEnabled(true);
    CPPUNIT_ASSERT(aView.MoveShapeHandle(nRotateHandle, aTarget, /*aObjectOrdNum=*/-1,
                                         /*bPreview=*/false));

    // Without the fix the snap rounded the turn to the nearest fifteen degrees, so the shapes
    // stood still until the pointer had passed the next multiple of fifteen.
    CPPUNIT_ASSERT_DOUBLES_EQUAL(2000.0, double(pTurnedObject->GetRotateAngle().get()), 20.0);

    // The view keeps the snapping it had before the drag.
    CPPUNIT_ASSERT(aView.IsAngleSnapEnabled());

    pPage->RemoveObject(1);
    pPage->RemoveObject(0);
}

CPPUNIT_TEST_FIXTURE(SvdrawTest, testHandleDragResizesTowardsThePointAlone)
{
    // A drag of the handle in the middle of the right edge takes that edge to the point it is
    // given. The object grows as wide as the point stands and keeps the height it had.
    std::unique_ptr<SdrModel> pModel(new SdrModel(nullptr, nullptr, true));
    rtl::Reference<SdrPage> pPage(new SdrPage(*pModel, false));
    pPage->SetSize(Size(50000, 50000));
    pModel->InsertPage(pPage.get(), 0);

    rtl::Reference<SdrRectObj> pFirstObject(
        new SdrRectObj(*pModel, tools::Rectangle(Point(10000, 10000), Size(2000, 2000))));
    pPage->NbcInsertObject(pFirstObject.get());
    rtl::Reference<SdrRectObj> pSecondObject(
        new SdrRectObj(*pModel, tools::Rectangle(Point(20000, 10000), Size(2000, 2000))));
    pPage->NbcInsertObject(pSecondObject.get());

    ScopedVclPtrInstance<VirtualDevice> aVirtualDevice;
    SdrView aView(*pModel, aVirtualDevice);
    aView.ShowSdrPage(pPage.get());
    aView.MarkObj(pFirstObject.get(), aView.GetSdrPageView());
    aView.MarkObj(pSecondObject.get(), aView.GetSdrPageView());

    const SdrHdlList& rHandleList = aView.GetHdlList();
    sal_uInt32 nRightHandle = 0;
    const SdrHdl* pRightHandle = nullptr;
    for (size_t nHandle = 0; nHandle < rHandleList.GetHdlCount(); ++nHandle)
    {
        const SdrHdl* pCandidate = rHandleList.GetHdl(nHandle);
        if (pCandidate->GetKind() == SdrHdlKind::Right
            && pCandidate->GetObj() == pFirstObject.get())
        {
            nRightHandle = nHandle;
            pRightHandle = pCandidate;
            break;
        }
    }
    CPPUNIT_ASSERT(pRightHandle);

    const tools::Rectangle aBefore(pFirstObject->GetSnapRect());
    const Point aTarget(pRightHandle->GetPos().X() + 1000, pRightHandle->GetPos().Y());

    // A mouse event that carries the shift key leaves the view keeping the ratio of whatever is
    // resized next, and the view keeps that until another mouse event arrives.
    aView.SetOrtho(true);
    aView.SetResizeAtCenter(true);
    CPPUNIT_ASSERT(aView.MoveShapeHandle(nRightHandle, aTarget, /*aObjectOrdNum=*/-1,
                                         /*bPreview=*/false));

    // Without the fix the ratio was kept, so a drag to the right made the object taller as well
    // as wider.
    const tools::Rectangle aAfter(pFirstObject->GetSnapRect());
    CPPUNIT_ASSERT_EQUAL(aBefore.GetHeight(), aAfter.GetHeight());
    CPPUNIT_ASSERT_DOUBLES_EQUAL(double(aBefore.GetWidth() + 1000), double(aAfter.GetWidth()), 2.0);

    // The left edge stands where it stood, because the drag takes the right edge alone to the
    // point it is given.
    CPPUNIT_ASSERT_EQUAL(aBefore.Left(), aAfter.Left());

    // The view keeps the settings it had before the drag.
    CPPUNIT_ASSERT(aView.IsOrtho());
    CPPUNIT_ASSERT(aView.IsResizeAtCenter());

    pPage->RemoveObject(1);
    pPage->RemoveObject(0);
}

CPPUNIT_TEST_FIXTURE(SvdrawTest, testRectangleObjectRotate)
{
    std::unique_ptr<SdrModel> pModel(new SdrModel(nullptr, nullptr, true));
    rtl::Reference<SdrPage> pPage(new SdrPage(*pModel, false));
    pPage->SetSize(Size(50000, 50000));
    pModel->InsertPage(pPage.get(), 0);

    {
        tools::Rectangle aObjectSize(Point(), Size(100, 100));
        rtl::Reference<SdrRectObj> pRectangleObject = new SdrRectObj(*pModel, aObjectSize);
        pPage->NbcInsertObject(pRectangleObject.get());

        CPPUNIT_ASSERT_EQUAL(tools::Rectangle(Point(0, 0), Size(100, 100)),
                             pRectangleObject->GetLogicRect());
        CPPUNIT_ASSERT_EQUAL(tools::Rectangle(Point(0, 0), Size(100, 100)),
                             pRectangleObject->GetSnapRect());
        CPPUNIT_ASSERT_EQUAL(tools::Rectangle(Point(-1, -1), Size(102, 102)),
                             pRectangleObject->GetCurrentBoundRect());

        auto angle = 9000_deg100;
        double angleRadians = toRadians(angle);
        pRectangleObject->NbcRotate(aObjectSize.Center(), angle, std::sin(angleRadians),
                                    std::cos(angleRadians));

        CPPUNIT_ASSERT_EQUAL(tools::Rectangle(Point(0, 98), Size(100, 100)),
                             pRectangleObject->GetLogicRect());
        CPPUNIT_ASSERT_EQUAL(tools::Rectangle(Point(0, -1), Size(100, 100)),
                             pRectangleObject->GetSnapRect());
        CPPUNIT_ASSERT_EQUAL(tools::Rectangle(Point(-1, -2), Size(102, 102)),
                             pRectangleObject->GetCurrentBoundRect());

        pPage->RemoveObject(0);
    }

    {
        tools::Rectangle aObjectSize(Point(), Size(100, 100));
        rtl::Reference<SdrRectObj> pRectangleObject = new SdrRectObj(*pModel, aObjectSize);
        pPage->NbcInsertObject(pRectangleObject.get());

        CPPUNIT_ASSERT_EQUAL(tools::Rectangle(Point(0, 0), Size(100, 100)),
                             pRectangleObject->GetLogicRect());
        CPPUNIT_ASSERT_EQUAL(tools::Rectangle(Point(0, 0), Size(100, 100)),
                             pRectangleObject->GetSnapRect());
        CPPUNIT_ASSERT_EQUAL(tools::Rectangle(Point(-1, -1), Size(102, 102)),
                             pRectangleObject->GetCurrentBoundRect());

        auto angle = -4500_deg100;
        double angleRadians = toRadians(angle);
        pRectangleObject->NbcRotate(aObjectSize.Center(), angle, std::sin(angleRadians),
                                    std::cos(angleRadians));

        CPPUNIT_ASSERT_EQUAL(tools::Rectangle(Point(49, -20), Size(100, 100)),
                             pRectangleObject->GetLogicRect());
        CPPUNIT_ASSERT_EQUAL(tools::Rectangle(Point(-21, -20), Size(141, 141)),
                             pRectangleObject->GetSnapRect());
        CPPUNIT_ASSERT_EQUAL(tools::Rectangle(Point(-22, -21), Size(143, 143)),
                             pRectangleObject->GetCurrentBoundRect());

        pPage->RemoveObject(0);
    }
}

CPPUNIT_TEST_FIXTURE(SvdrawTest, testCirclePieceTakesItsTransformationAsTheWholeEllipse)
{
    // a piece of a circle reads a transformation as its whole ellipse, the way it hands it out
    std::unique_ptr<SdrModel> pModel(new SdrModel(nullptr, nullptr, true));
    rtl::Reference<SdrPage> pPage(new SdrPage(*pModel, false));
    pPage->SetSize(Size(50000, 50000));
    pModel->InsertPage(pPage.get(), 0);

    const tools::Rectangle aEllipse(Point(1000, 1000), Size(4000, 3000));
    for (const SdrCircKind eKind : { SdrCircKind::Section, SdrCircKind::Arc, SdrCircKind::Cut })
    {
        // a quarter, so the box round the piece is much smaller than its ellipse
        rtl::Reference<SdrCircObj> pPiece
            = new SdrCircObj(*pModel, eKind, aEllipse, 0_deg100, 9000_deg100);
        pPage->NbcInsertObject(pPiece.get());

        // given back what it handed out, it stays as it is
        basegfx::B2DHomMatrix aTransformation;
        basegfx::B2DPolyPolygon aPolyPolygon;
        pPiece->TRGetBaseGeometry(aTransformation, aPolyPolygon);
        pPiece->TRSetBaseGeometry(aTransformation, aPolyPolygon);
        CPPUNIT_ASSERT_EQUAL(aEllipse, pPiece->GetLogicRect());

        // twice as wide, the left side staying
        pPiece->TRSetBaseGeometry(
            basegfx::utils::createScaleTranslateB2DHomMatrix(8000, 3000, 1000, 1000),
            aPolyPolygon);
        CPPUNIT_ASSERT_EQUAL(tools::Rectangle(Point(1000, 1000), Size(8000, 3000)),
                             pPiece->GetLogicRect());

        pPage->RemoveObject(0);
    }

    // a mirror turns the quarter over, from 0 to 90 degrees to 90 to 180, on an ellipse of the
    // same size
    rtl::Reference<SdrCircObj> pSection
        = new SdrCircObj(*pModel, SdrCircKind::Section, aEllipse, 0_deg100, 9000_deg100);
    pPage->NbcInsertObject(pSection.get());
    pSection->TRSetBaseGeometry(
        basegfx::utils::createScaleTranslateB2DHomMatrix(-4000, 3000, 5000, 1000),
        basegfx::B2DPolyPolygon());
    CPPUNIT_ASSERT_EQUAL(aEllipse.GetSize(), pSection->GetLogicRect().GetSize());
    CPPUNIT_ASSERT_DOUBLES_EQUAL(9000.0, double(pSection->GetStartAngle().get()), 5.0);
    CPPUNIT_ASSERT_DOUBLES_EQUAL(18000.0, double(pSection->GetEndAngle().get()), 5.0);

    pPage->RemoveObject(0);
}

CPPUNIT_TEST_FIXTURE(SvdrawTest, testRotatePoint)
{
    {
        auto angle = 18000_deg100;
        double angleRadians = toRadians(angle);
        Point aPoint(2000, 1000);
        Point aReference(1000, 1000);
        RotatePoint(aPoint, aReference, std::sin(angleRadians), std::cos(angleRadians));

        CPPUNIT_ASSERT_EQUAL(Point(0, 1000), aPoint);
    }

    {
        auto angle = 9000_deg100;
        double angleRadians = toRadians(angle);
        Point aPoint(2000, 1000);
        Point aReference(1000, 1000);
        RotatePoint(aPoint, aReference, std::sin(angleRadians), std::cos(angleRadians));

        CPPUNIT_ASSERT_EQUAL(Point(1000, 0), aPoint);
    }

    {
        auto angle = 18000_deg100;
        double angleRadians = toRadians(angle);
        Point aPoint(100, 100);
        Point aReference(200, 200);
        RotatePoint(aPoint, aReference, std::sin(angleRadians), std::cos(angleRadians));

        CPPUNIT_ASSERT_EQUAL(Point(300, 300), aPoint);
    }
}

CPPUNIT_TEST_FIXTURE(SvdrawTest, testClipVerticalTextOverflow)
{
    // File contains a slide with 4 rectangle shapes with text inside
    // each have <a:bodyPr vertOverflow="clip">
    // 1-) Text overflowing the rectangle
    // 2-) Text not overflowing the rectangle
    // 3-) (Vertical text) Text overflowing the rectangle
    // 4-) (Vertical text) Text not overflowing the rectangle
    loadFromFile(u"clip-vertical-overflow.pptx");

    SdrPage* pSdrPage = getFirstDrawPageWithAssert();
    xmlDocUniquePtr pDocument = lcl_dumpAndParseFirstObjectWithAssert(pSdrPage);

    // Test vertically overflowing text
    // Without the accompanying fix in place, this test would have failed with:
    // equality assertion failed
    // - Expected: 6
    // - Actual  : 13
    // - In <>, XPath contents of child does not match
    // i.e. the vertically overflowing text wasn't clipped & overflowing text
    // was drawn anyways.
    assertXPathContent(pDocument, "count((//sdrblocktext)[4]//textsimpleportion)", u"6");

    // make sure text is aligned correctly after the overflowing text is clipped
    assertXPath(pDocument, "((//sdrblocktext)[4]//textsimpleportion)[1]", "y", u"3710");
    assertXPath(pDocument, "((//sdrblocktext)[4]//textsimpleportion)[6]", "y", u"7520");

    // make sure the text that isn't overflowing is still aligned properly
    assertXPathContent(pDocument, "count((//sdrblocktext)[5]//textsimpleportion)", u"3");
    assertXPathDoubleValue(pDocument, "((//sdrblocktext)[5]//textsimpleportion)[1]", "y", 5034.5,
                           0.001);
    assertXPathDoubleValue(pDocument, "((//sdrblocktext)[5]//textsimpleportion)[3]", "y", 6558.5,
                           0.001);

    // Test vertically overflowing text, with vertical text direction
    assertXPathContent(pDocument, "count((//sdrblocktext)[6]//textsimpleportion)", u"12");
    // make sure text is aligned correctly after the overflowing text is clipped
    assertXPath(pDocument, "((//sdrblocktext)[6]//textsimpleportion)[1]", "x", u"13003");
    assertXPath(pDocument, "((//sdrblocktext)[6]//textsimpleportion)[12]", "x", u"4621");

    // make sure the text that isn't overflowing is still aligned properly
    assertXPathContent(pDocument, "count((//sdrblocktext)[7]//textsimpleportion)", u"3");
    assertXPath(pDocument, "((//sdrblocktext)[7]//textsimpleportion)[1]", "x", u"25456");
    assertXPath(pDocument, "((//sdrblocktext)[7]//textsimpleportion)[3]", "x", u"23932");
}

CPPUNIT_TEST_FIXTURE(SvdrawTest, testClipVerticalTextOverflowIntoInsets)
{
    // The slide has two short rectangles with vertOverflow="clip". Each leaves its single line of
    // text the same room, which is less than the line needs but more than the rectangle lacks, so
    // the line is taller than the rectangle minus its insets and shorter than the rectangle. The
    // first splits that room evenly above and below, the second takes all of it from below.
    loadFromFile(u"clip-vertical-overflow-insets.pptx");

    SdrPage* pSdrPage = getFirstDrawPageWithAssert();
    xmlDocUniquePtr pDocument = lcl_dumpAndParseFirstObjectWithAssert(pSdrPage);

    // Without the accompanying fix in place, this test would have failed with:
    // - Expected: 2
    // - Actual  : 0
    // i.e. both lines were clipped away and the rectangles showed no text at all. Text reaching
    // past the insets is centred in the rectangle rather than in the room left for it, so the
    // line of the second one sits between its edges instead of above its top.
    assertXPathContent(pDocument, "count(//textsimpleportion[@text='One line'])", u"2");
}

CPPUNIT_TEST_FIXTURE(SvdrawTest, testContourText)
{
    loadFromFile(u"tdf84507_polygoncontourtext.fodg");
    SdrPage* pSdrPage = getFirstDrawPageWithAssert();
    xmlDocUniquePtr pXmlDoc = lcl_dumpAndParseFirstObjectWithAssert(pSdrPage);

    // The shape is rotated by 180°. The rotated shape has position (10000|12000) and size 6000x4000.
    // Text should be inside the shape and start at the bottom-right of the shape because of 180°
    // rotation. Without fix the text was rotated but positioned left-top of the shape. The first
    // line of text has started at (10000|7353), last line at (10000|5007).
    assertXPath(pXmlDoc, "(//textsimpleportion)[1]", "x", u"15998");
    assertXPath(pXmlDoc, "(//textsimpleportion)[1]", "y", u"11471");
    assertXPath(pXmlDoc, "(//textsimpleportion)[4]", "x", u"15998");
    assertXPath(pXmlDoc, "(//textsimpleportion)[4]", "y", u"9488");
}

CPPUNIT_TEST_FIXTURE(SvdrawTest, testContourTextCJK)
{
    loadFromFile(u"tdf128433_rectanglecontourtext_CJK.fodg");
    SdrPage* pSdrPage = getFirstDrawPageWithAssert();
    xmlDocUniquePtr pXmlDoc = lcl_dumpAndParseFirstObjectWithAssert(pSdrPage);

    // The rectangle has position (10000|4000) and size 4000x6000. The text in the rectangle is set
    // to tb-rl writing mode. Without fix the text was positioned left from the shape. The first line
    // of text has started at (9327|4000), the last line at (8489|4000).
    // The expected values are for font "Microsoft Yahei". Substitute fonts can have a different
    // metric despite having the same font size. Thus test with tolerance.
    // First line
    assertXPathDoubleValue(pXmlDoc, "(//textsimpleportion)[1]", "x", 13327.0, 150.0);
    // Second line
    assertXPathDoubleValue(pXmlDoc, "(//textsimpleportion)[3]", "x", 12489.0, 400.0);
}

CPPUNIT_TEST_FIXTURE(SvdrawTest, testTdf161724)
{
    loadFromFile(u"tdf161724.pptx");

    SdrPage* pSdrPage = getFirstDrawPageWithAssert();
    xmlDocUniquePtr pXmlDoc = lcl_dumpAndParseFirstObjectWithAssert(pSdrPage);

    sal_Int16 nBmpPosX = getXPath(pXmlDoc, "//bitmap", "xy13").toInt32();
    sal_Int16 nBmpPosY = getXPath(pXmlDoc, "//bitmap", "xy23").toInt32();
    sal_Int16 nBmpWidth = getXPath(pXmlDoc, "//bitmap", "xy11").toInt32();
    sal_Int16 nBmpHeight = getXPath(pXmlDoc, "//bitmap", "xy22").toInt32();

    // Without the fix in place, all these values would have been completely different
    CPPUNIT_ASSERT_EQUAL(sal_Int16(0), nBmpPosX);
    CPPUNIT_ASSERT_EQUAL(sal_Int16(6356), nBmpPosY);
    CPPUNIT_ASSERT_EQUAL(sal_Int16(9901), nBmpWidth);
    CPPUNIT_ASSERT_EQUAL(sal_Int16(12693), nBmpHeight);
}

CPPUNIT_TEST_FIXTURE(SvdrawTest, testVisualSignResize)
{
#if ENABLE_PDFIMPORT
    // Given a read-only document with a just inserted signature line:
    cpo::uno::Sequence<beans::PropertyValue> aArgs
        = { comphelper::makePropertyValue(u"ReadOnly"_ustr, true) };
    loadWithParams(createFileURL(u"empty.pdf"), aArgs);
    SfxBaseModel* pBaseModel = dynamic_cast<SfxBaseModel*>(mxComponent.get());
    CPPUNIT_ASSERT(pBaseModel);
    SfxObjectShell* pObjectShell = pBaseModel->GetObjectShell();
    CPPUNIT_ASSERT(pObjectShell);
    CPPUNIT_ASSERT(pObjectShell->IsReadOnly());
    // Add a signature line to the 2nd page.
    uno::Reference<lang::XMultiServiceFactory> xFactory(mxComponent, uno::UNO_QUERY);
    uno::Reference<drawing::XShape> xShape(
        xFactory->createInstance(u"com.sun.star.drawing.GraphicObjectShape"_ustr), uno::UNO_QUERY);
    xShape->setPosition(awt::Point(1000, 1000));
    xShape->setSize(awt::Size(10000, 10000));
    uno::Reference<drawing::XDrawPagesSupplier> xSupplier(mxComponent, uno::UNO_QUERY);
    uno::Reference<drawing::XDrawPages> xDrawPages = xSupplier->getDrawPages();
    CPPUNIT_ASSERT_EQUAL(static_cast<sal_Int32>(1), xDrawPages->getCount());

    uno::Reference<frame::XModel> xModel(mxComponent, uno::UNO_QUERY);
    uno::Reference<drawing::XDrawView> xController(xModel->getCurrentController(), uno::UNO_QUERY);
    uno::Reference<drawing::XDrawPage> xDrawPage(xDrawPages->getDrawPageByIndex(0));
    xController->setCurrentPage(xDrawPage);
    xDrawPage->add(xShape);
    // Select it and assign a certificate.
    uno::Reference<view::XSelectionSupplier> xSelectionSupplier(pBaseModel->getCurrentController(),
                                                                uno::UNO_QUERY);
    xSelectionSupplier->select(cpo::uno::Any(xShape));
    auto xEnv = getSecurityContext()->getSecurityEnvironment();
    auto xCert = GetValidCertificate(xEnv->getPersonalCertificates(), xEnv);
    if (!xCert)
    {
        return;
    }
    SfxViewShell* pViewShell
        = SfxViewShell::Get(uno::Reference<frame::XController>(xController, uno::UNO_QUERY));
    svl::crypto::CertificateOrName aCertificateOrName;
    aCertificateOrName.m_xCertificate = xCert;
    svx::SignatureLineHelper::setShapeCertificate(pViewShell, aCertificateOrName);
    pObjectShell->SetModified(false);

    // When resizing the shape by moving the bottom right (last) handle towards top right:
    aArgs = {
        comphelper::makePropertyValue(u"HandleNum"_ustr, static_cast<sal_Int32>(7)),
        comphelper::makePropertyValue(u"NewPosX"_ustr, static_cast<sal_Int32>(1500)),
        comphelper::makePropertyValue(u"NewPosY"_ustr, static_cast<sal_Int32>(1500)),
    };
    dispatchCommand(mxComponent, u".uno:MoveShapeHandle"_ustr, aArgs);

    // Then make sure the size decreases:
    // Without the accompanying fix in place, this test would have failed with:
    // - Expected less than: 10000
    // - Actual  : 10000
    // i.e. you could not resize even a just inserted signature line in a read-only view.
    CPPUNIT_ASSERT_LESS(static_cast<sal_Int32>(10000), xShape->getSize().Width);
    CPPUNIT_ASSERT_LESS(static_cast<sal_Int32>(10000), xShape->getSize().Height);
#endif
}

CPPUNIT_TEST_FIXTURE(SvdrawTest, testGraphicClipPolyPolygonRoundTrip)
{
    // Create a draw document with a graphic-object shape:
    loadFromURL(u"private:factory/sdraw"_ustr);
    auto xFactory = mxComponent.queryThrow<lang::XMultiServiceFactory>();
    auto xShape = xFactory->createInstance(u"com.sun.star.drawing.GraphicObjectShape"_ustr)
                      .queryThrow<drawing::XShape>();
    xShape->setPosition(awt::Point(1000, 1000));
    xShape->setSize(awt::Size(5000, 4000));
    auto xDrawPage = mxComponent.queryThrow<drawing::XDrawPagesSupplier>()
                         ->getDrawPages()
                         ->getDrawPageByIndex(0);
    xDrawPage->add(xShape);
    auto xShapeProps = xShape.queryThrow<beans::XPropertySet>();

    // The default value of GraphicClipPolyPolygon is empty.
    drawing::PolyPolygonBezierCoords aDefault;
    xShapeProps->getPropertyValue(u"GraphicClipPolyPolygon"_ustr) >>= aDefault;
    CPPUNIT_ASSERT_EQUAL(sal_Int32(0), aDefault.Coordinates.getLength());

    // When setting a clip polygon of two contours - an outer rectangle and a
    // reverse-wound inner one, that is a frame with a hole:
    drawing::PolyPolygonBezierCoords aClip;
    aClip.Coordinates
        = { { awt::Point(0, 0), awt::Point(5000, 0), awt::Point(5000, 4000), awt::Point(0, 4000) },
            { awt::Point(1000, 1000), awt::Point(1000, 3000), awt::Point(4000, 3000),
              awt::Point(4000, 1000) } };
    aClip.Flags = { { drawing::PolygonFlags_NORMAL, drawing::PolygonFlags_NORMAL,
                      drawing::PolygonFlags_NORMAL, drawing::PolygonFlags_NORMAL },
                    { drawing::PolygonFlags_NORMAL, drawing::PolygonFlags_NORMAL,
                      drawing::PolygonFlags_NORMAL, drawing::PolygonFlags_NORMAL } };
    xShapeProps->setPropertyValue(u"GraphicClipPolyPolygon"_ustr, cpo::uno::Any(aClip));

    // Then the property round-trips: the read-back polygon has the same
    // contour count, point counts, and key coordinates in both contours.
    drawing::PolyPolygonBezierCoords aRead;
    xShapeProps->getPropertyValue(u"GraphicClipPolyPolygon"_ustr) >>= aRead;
    CPPUNIT_ASSERT_EQUAL(sal_Int32(2), aRead.Coordinates.getLength());
    CPPUNIT_ASSERT_EQUAL(sal_Int32(4), aRead.Coordinates[0].getLength());
    CPPUNIT_ASSERT_EQUAL(sal_Int32(4), aRead.Coordinates[1].getLength());
    CPPUNIT_ASSERT_EQUAL(sal_Int32(5000), aRead.Coordinates[0][1].X);
    CPPUNIT_ASSERT_EQUAL(sal_Int32(0), aRead.Coordinates[0][1].Y);
    CPPUNIT_ASSERT_EQUAL(sal_Int32(1000), aRead.Coordinates[1][0].X);
    CPPUNIT_ASSERT_EQUAL(sal_Int32(1000), aRead.Coordinates[1][0].Y);
    CPPUNIT_ASSERT_EQUAL(sal_Int32(4000), aRead.Coordinates[1][2].X);
    CPPUNIT_ASSERT_EQUAL(sal_Int32(3000), aRead.Coordinates[1][2].Y);

    // Clearing the property restores the default empty value.
    xShapeProps->setPropertyValue(u"GraphicClipPolyPolygon"_ustr,
                                  cpo::uno::Any(drawing::PolyPolygonBezierCoords()));
    drawing::PolyPolygonBezierCoords aCleared;
    xShapeProps->getPropertyValue(u"GraphicClipPolyPolygon"_ustr) >>= aCleared;
    CPPUNIT_ASSERT_EQUAL(sal_Int32(0), aCleared.Coordinates.getLength());
}

CPPUNIT_TEST_FIXTURE(SvdrawTest, testGraphicClipPolyPolygonODFRoundTrip)
{
    // Create a draw document with a graphic-object shape carrying a clip polygon:
    loadFromURL(u"private:factory/sdraw"_ustr);
    auto xFactory = mxComponent.queryThrow<lang::XMultiServiceFactory>();
    auto xShape = xFactory->createInstance(u"com.sun.star.drawing.GraphicObjectShape"_ustr)
                      .queryThrow<drawing::XShape>();
    xShape->setPosition(awt::Point(1000, 1000));
    xShape->setSize(awt::Size(5000, 4000));
    mxComponent.queryThrow<drawing::XDrawPagesSupplier>()
        ->getDrawPages()
        ->getDrawPageByIndex(0)
        ->add(xShape);
    // Two contours - an outer rectangle and a reverse-wound inner one - so that the
    // svg:d encoding of a second subpath after a close is exercised.
    drawing::PolyPolygonBezierCoords aClip;
    aClip.Coordinates
        = { { awt::Point(0, 0), awt::Point(5000, 0), awt::Point(5000, 4000), awt::Point(0, 4000) },
            { awt::Point(1000, 1000), awt::Point(1000, 3000), awt::Point(4000, 3000),
              awt::Point(4000, 1000) } };
    aClip.Flags = { { drawing::PolygonFlags_NORMAL, drawing::PolygonFlags_NORMAL,
                      drawing::PolygonFlags_NORMAL, drawing::PolygonFlags_NORMAL },
                    { drawing::PolygonFlags_NORMAL, drawing::PolygonFlags_NORMAL,
                      drawing::PolygonFlags_NORMAL, drawing::PolygonFlags_NORMAL } };
    xShape.queryThrow<beans::XPropertySet>()->setPropertyValue(u"GraphicClipPolyPolygon"_ustr,
                                                               cpo::uno::Any(aClip));

    // Save and reload as ODG; both contours survive the round-trip.
    saveAndReload(TestFilter::ODG);
    auto xReloadedShape = mxComponent.queryThrow<drawing::XDrawPagesSupplier>()
                              ->getDrawPages()
                              ->getDrawPageByIndex(0)
                              ->getByIndex(0)
                              .queryThrow<drawing::XShape>();
    drawing::PolyPolygonBezierCoords aReloaded;
    xReloadedShape.queryThrow<beans::XPropertySet>()->getPropertyValue(
        u"GraphicClipPolyPolygon"_ustr)
        >>= aReloaded;
    CPPUNIT_ASSERT_EQUAL(sal_Int32(2), aReloaded.Coordinates.getLength());
    CPPUNIT_ASSERT_EQUAL(sal_Int32(4), aReloaded.Coordinates[0].getLength());
    CPPUNIT_ASSERT_EQUAL(sal_Int32(4), aReloaded.Coordinates[1].getLength());
    CPPUNIT_ASSERT_EQUAL(sal_Int32(5000), aReloaded.Coordinates[0][1].X);
    CPPUNIT_ASSERT_EQUAL(sal_Int32(0), aReloaded.Coordinates[0][1].Y);
    CPPUNIT_ASSERT_EQUAL(sal_Int32(1000), aReloaded.Coordinates[1][0].X);
    CPPUNIT_ASSERT_EQUAL(sal_Int32(1000), aReloaded.Coordinates[1][0].Y);
    CPPUNIT_ASSERT_EQUAL(sal_Int32(4000), aReloaded.Coordinates[1][2].X);
    CPPUNIT_ASSERT_EQUAL(sal_Int32(3000), aReloaded.Coordinates[1][2].Y);
}

CPPUNIT_TEST_FIXTURE(SvdrawTest, testValidOrganizationChartExport)
{
    // The document contains a smartart diagram based on template "Horizontal Organization Chart".
    // When the document was saved with our own version of data.xml, the exported file was invalid
    // in regard to OOXML.

    // load document
    loadFromFile(u"cool16158_Horizontal_Organization_Chart.pptx");

    // We need to make a change to the diagram to force creating an own data.xml file instead of
    // using the GrabBag. When the implementation is changed to always write our own data.xml,
    // this part can be removed from the test.
    uno::Reference<drawing::XDrawPagesSupplier> xDrawPagesSupplier(mxComponent, uno::UNO_QUERY);
    uno::Reference<drawing::XDrawPage> xDrawPage(xDrawPagesSupplier->getDrawPages()->getDrawPageByIndex(0));
    uno::Reference<drawing::XShapes> xSmartArt(xDrawPage->getByIndex(0), uno::UNO_QUERY);
    // Get the 1st text shape. There is a BGShape in indices before.
    uno::Reference<drawing::XShape> xShape(xSmartArt->getByIndex(1), uno::UNO_QUERY);
    // TextEdit: Insert a char at the start
    SfxViewShell* pViewShell = SfxViewShell::Current();
    CPPUNIT_ASSERT(pViewShell);
    SdrView* pSdrView = pViewShell->GetDrawView();
    SdrObject* pObject = SdrObject::getSdrObjectFromXShape(xShape);
    pSdrView->SdrBeginTextEdit(pObject);
    EditView& rEditView = pSdrView->GetTextEditOutlinerView()->GetEditView();
    rEditView.InsertText(u"A"_ustr);
    pSdrView->SdrEndTextEdit();

    // Save the file. That will run validate(). Without fix validation failed.
    save(TestFilter::PPTX);
}

CPPUNIT_TEST_FIXTURE(SvdrawTest, testQrCodeEditLabelNamesTheKindOfCode)
{
    std::unique_ptr<SdrModel> pModel(new SdrModel(nullptr, nullptr, true));
    rtl::Reference<SdrGrafObj> pImage = new SdrGrafObj(*pModel);

    // A plain image has no code to edit.
    CPPUNIT_ASSERT(pImage->getQrCodeEditLabel().isEmpty());

    css::drawing::BarCode aBarCode;
    aBarCode.Payload = u"https://www.collaboraonline.com/"_ustr;
    aBarCode.Type = 0;
    pImage->setQrCode(aBarCode);
    CPPUNIT_ASSERT_EQUAL(u"~Edit QR Code..."_ustr, pImage->getQrCodeEditLabel());

    aBarCode.Type = 1;
    pImage->setQrCode(aBarCode);
    CPPUNIT_ASSERT_EQUAL(u"~Edit Barcode..."_ustr, pImage->getQrCodeEditLabel());

    // A type that this version does not know is still offered for editing.
    aBarCode.Type = 2;
    pImage->setQrCode(aBarCode);
    CPPUNIT_ASSERT_EQUAL(u"~Edit..."_ustr, pImage->getQrCodeEditLabel());
}

CPPUNIT_TEST_FIXTURE(SvdrawTest, testQrCodeKeepsItsAspectRatioWhenResized)
{
    std::unique_ptr<SdrModel> pModel(new SdrModel(nullptr, nullptr, true));
    rtl::Reference<SdrPage> pPage(new SdrPage(*pModel, false));
    pPage->SetSize(Size(10000, 10000));
    pModel->InsertPage(pPage.get(), 0);

    rtl::Reference<SdrGrafObj> pImage
        = new SdrGrafObj(*pModel, Graphic(), tools::Rectangle(Point(1000, 1000), Size(2000, 2000)));
    css::drawing::BarCode aBarCode;
    aBarCode.Payload = u"https://www.collaboraonline.com/"_ustr;
    aBarCode.Type = 0;
    pImage->setQrCode(aBarCode);
    pPage->NbcInsertObject(pImage.get());

    ScopedVclPtrInstance<VirtualDevice> aVirtualDevice;
    SdrView aView(*pModel, aVirtualDevice);
    aView.ShowSdrPage(pPage.get());
    aView.MarkObj(pImage.get(), aView.GetSdrPageView());
    CPPUNIT_ASSERT(aView.IsAspectRatioFixed());
    // A slanted QR code is not square either.
    CPPUNIT_ASSERT(!aView.IsShearAllowed());

    // Drag the lower right corner to a place that would make the code wider than it is high.
    const SdrHdlList& rHandles = aView.GetHdlList();
    SdrHdl* pCorner = rHandles.GetHdl(SdrHdlKind::LowerRight);
    CPPUNIT_ASSERT(pCorner);
    aView.MoveShapeHandle(rHandles.GetHdlNum(pCorner), Point(6000, 4000));

    // The QR code stays square.
    Size aSize = pImage->GetLogicRect().GetSize();
    CPPUNIT_ASSERT(aSize.Width() > 2000);
    CPPUNIT_ASSERT_EQUAL(aSize.Width(), aSize.Height());

    // A barcode can be stretched.
    aBarCode.Type = 1;
    pImage->setQrCode(aBarCode);
    aView.UnmarkAll();
    aView.MarkObj(pImage.get(), aView.GetSdrPageView());
    CPPUNIT_ASSERT(!aView.IsAspectRatioFixed());
    CPPUNIT_ASSERT(aView.IsShearAllowed());
    pCorner = rHandles.GetHdl(SdrHdlKind::LowerRight);
    CPPUNIT_ASSERT(pCorner);
    aView.MoveShapeHandle(rHandles.GetHdlNum(pCorner), Point(9000, 6000));

    aSize = pImage->GetLogicRect().GetSize();
    CPPUNIT_ASSERT(aSize.Width() != aSize.Height());
}

CPPUNIT_TEST_FIXTURE(SvdrawTest, testDiagramConnectorKeepsItsIdentifier)
{
    // The file holds a diagram of type "Basic Target", whose items are joined by connectors.
    // A diagram gives every shape it draws an identifier, and the file states one for each of
    // those connectors, which are line shapes rather than custom shapes.
    loadFromFile(u"diagram_with_connectors.pptx");

    uno::Reference<drawing::XDrawPagesSupplier> xDrawPagesSupplier(mxComponent, uno::UNO_QUERY);
    uno::Reference<drawing::XDrawPage> xDrawPage(xDrawPagesSupplier->getDrawPages()->getDrawPageByIndex(0));
    uno::Reference<drawing::XShapes> xSmartArt(xDrawPage->getByIndex(0), uno::UNO_QUERY);
    CPPUNIT_ASSERT(xSmartArt.is());

    sal_Int32 nConnectors(0);
    for (sal_Int32 i = 0; i < xSmartArt->getCount(); ++i)
    {
        uno::Reference<drawing::XShape> xShape(xSmartArt->getByIndex(i), uno::UNO_QUERY);
        if (!xShape.is() || xShape->getShapeType() != u"com.sun.star.drawing.LineShape")
            continue;

        ++nConnectors;
        SdrObject* pObject(SdrObject::getSdrObjectFromXShape(xShape));
        CPPUNIT_ASSERT(pObject);

        // Without the fix only a custom shape could hold the identifier, so a connector came
        // out of the import without one and passed for the shape behind the diagram.
        CPPUNIT_ASSERT(!pObject->getDiagramDataModelID().isEmpty());
        CPPUNIT_ASSERT(!pObject->isDiagramBackgroundShape());
    }

    CPPUNIT_ASSERT_EQUAL(static_cast<sal_Int32>(8), nConnectors);
}

CPPUNIT_TEST_FIXTURE(SvdrawTest, testSceneMergedItem)
{
    // A 3D scene that holds a cube.
    loadFromURL(u"private:factory/sdraw"_ustr);
    uno::Reference<lang::XMultiServiceFactory> xFactory(mxComponent, uno::UNO_QUERY);
    uno::Reference<drawing::XShape> xScene(
        xFactory->createInstance(u"com.sun.star.drawing.Shape3DSceneObject"_ustr), uno::UNO_QUERY);
    xScene->setSize(awt::Size(10000, 10000));
    uno::Reference<drawing::XDrawPagesSupplier> xDrawPagesSupplier(mxComponent, uno::UNO_QUERY);
    xDrawPagesSupplier->getDrawPages()->getDrawPageByIndex(0)->add(xScene);
    uno::Reference<drawing::XShape> xCube(
        xFactory->createInstance(u"com.sun.star.drawing.Shape3DCubeObject"_ustr), uno::UNO_QUERY);
    uno::Reference<drawing::XShapes>(xScene, uno::UNO_QUERY_THROW)->add(xCube);

    xScene->setPropertyValue(u"D3DSceneAmbientColor"_ustr, uno::Any(COL_RED));
    xScene->setPropertyValue(u"D3DSceneDistance"_ustr, uno::Any(sal_Int32(2000)));
    xScene->setPropertyValue(u"D3DSceneShadeMode"_ustr, uno::Any(drawing::ShadeMode_FLAT));

    // GetMergedItem() reads most scene items without merging the cube, and gives the item of
    // the merged set
    SdrObject* pScene = SdrObject::getSdrObjectFromXShape(xScene);
    CPPUNIT_ASSERT(pScene);
    std::vector<std::unique_ptr<SfxPoolItem>> aItems;
    for (sal_uInt16 nWhich = SDRATTR_3DSCENE_FIRST; nWhich <= SDRATTR_3DSCENE_LAST; ++nWhich)
        aItems.emplace_back(pScene->GetMergedItem(nWhich).Clone());
    const SfxItemSet& rMerged = pScene->GetMergedItemSet();
    for (sal_uInt16 nWhich = SDRATTR_3DSCENE_FIRST; nWhich <= SDRATTR_3DSCENE_LAST; ++nWhich)
        CPPUNIT_ASSERT_MESSAGE(OString::number(nWhich).getStr(),
                               SfxPoolItem::areSame(*aItems[nWhich - SDRATTR_3DSCENE_FIRST],
                                                    rMerged.Get(nWhich)));
}

CPPUNIT_TEST_FIXTURE(SvdrawTest, testNestedSceneShadeMode)
{
    // A scene in a scene, each with its own shade mode, and a cube in the inner scene.
    loadFromURL(u"private:factory/sdraw"_ustr);
    uno::Reference<lang::XMultiServiceFactory> xFactory(mxComponent, uno::UNO_QUERY);
    uno::Reference<drawing::XShape> xOuter(
        xFactory->createInstance(u"com.sun.star.drawing.Shape3DSceneObject"_ustr), uno::UNO_QUERY);
    xOuter->setSize(awt::Size(10000, 10000));
    uno::Reference<drawing::XDrawPagesSupplier> xDrawPagesSupplier(mxComponent, uno::UNO_QUERY);
    xDrawPagesSupplier->getDrawPages()->getDrawPageByIndex(0)->add(xOuter);
    uno::Reference<drawing::XShape> xInner(
        xFactory->createInstance(u"com.sun.star.drawing.Shape3DSceneObject"_ustr), uno::UNO_QUERY);
    uno::Reference<drawing::XShapes>(xOuter, uno::UNO_QUERY_THROW)->add(xInner);
    uno::Reference<drawing::XShape> xCube(
        xFactory->createInstance(u"com.sun.star.drawing.Shape3DCubeObject"_ustr), uno::UNO_QUERY);
    uno::Reference<drawing::XShapes>(xInner, uno::UNO_QUERY_THROW)->add(xCube);

    uno::Reference<beans::XPropertySet>(xOuter, uno::UNO_QUERY_THROW)
        ->setPropertyValue(u"D3DSceneShadeMode"_ustr, uno::Any(drawing::ShadeMode_PHONG));
    uno::Reference<beans::XPropertySet> xInnerProps(xInner, uno::UNO_QUERY_THROW);
    xInnerProps->setPropertyValue(u"D3DSceneShadeMode"_ustr, uno::Any(drawing::ShadeMode_FLAT));

    // Without the fix in place, the inner scene merged the shade mode of the outer scene, which
    // its cube carries, so it gave the default:
    // - Expected: FLAT
    // - Actual  : SMOOTH
    SdrObject* pInner = SdrObject::getSdrObjectFromXShape(xInner);
    CPPUNIT_ASSERT(pInner);
    CPPUNIT_ASSERT_EQUAL(sal_uInt16(drawing::ShadeMode_FLAT),
                         pInner->GetMergedItemSet().Get(SDRATTR_3DSCENE_SHADE_MODE).GetValue());
    CPPUNIT_ASSERT_EQUAL(uno::Any(drawing::ShadeMode_FLAT),
                         xInnerProps->getPropertyValue(u"D3DSceneShadeMode"_ustr));
}
}

/* vim:set shiftwidth=4 softtabstop=4 expandtab: */
