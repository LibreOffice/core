/* -*- Mode: C++; tab-width: 4; indent-tabs-mode: nil; c-basic-offset: 4 -*- */
/*
 * This file is part of the Collabora Office project.
 *
 * This Source Code Form is subject to the terms of the Mozilla Public
 * License, v. 2.0. If a copy of the MPL was not distributed with this
 * file, You can obtain one at http://mozilla.org/MPL/2.0/.
 *
 */

#include <test/bootstrapfixture.hxx>

#include <vcl/virdev.hxx>
#include <vcl/BitmapReadAccess.hxx>
#include <vcl/graph.hxx>
#include <vcl/graphicfilter.hxx>
#include <tools/stream.hxx>
#include <drawinglayer/geometry/viewinformation2d.hxx>
#include <drawinglayer/primitive2d/fillgradientprimitive2d.hxx>
#include <drawinglayer/primitive2d/maskprimitive2d.hxx>
#include <drawinglayer/processor2d/baseprocessor2d.hxx>
#include <drawinglayer/processor2d/processor2dtools.hxx>
#include <drawinglayer/primitive2d/textprimitive2d.hxx>
#include <basegfx/matrix/b2dhommatrixtools.hxx>
#include <basegfx/polygon/b2dpolygontools.hxx>
#include <basegfx/utils/bgradient.hxx>
#include <com/sun/star/lang/Locale.hpp>
#include <drawinglayer/attribute/fillgraphicattribute.hxx>
#include <drawinglayer/attribute/sdrlightattribute3d.hxx>
#include <drawinglayer/attribute/sdrlightingattribute3d.hxx>
#include <drawinglayer/attribute/sdrsceneattribute3d.hxx>
#include <drawinglayer/geometry/viewinformation3d.hxx>
#include <drawinglayer/primitive2d/sceneprimitive2d.hxx>
#include <drawinglayer/primitive3d/polygonprimitive3d.hxx>
#include <drawinglayer/primitive3d/polypolygonprimitive3d.hxx>
#include <primitive3d/textureprimitive3d.hxx>
#include <basegfx/matrix/b3dhommatrix.hxx>
#include <basegfx/polygon/b3dpolygon.hxx>
#include <basegfx/polygon/b3dpolypolygon.hxx>
#include <com/sun/star/beans/PropertyValue.hpp>

using namespace drawinglayer;

class VclPixelProcessor2DTest : public test::BootstrapFixture
{
    // if enabled - check the result images with:
    // "xdg-open ./workdir/CppunitTest/drawinglayer_processors.test.core/"
    static constexpr const bool mbExportBitmap = false;

    void exportDevice(const OUString& filename, const VclPtr<VirtualDevice>& device)
    {
        if (mbExportBitmap)
        {
            Bitmap aBitmap(device->GetBitmap(Point(0, 0), device->GetOutputSizePixel()));
            SvFileStream aStream(filename, StreamMode::WRITE | StreamMode::TRUNC);
            GraphicFilter::GetGraphicFilter().compressAsPNG(aBitmap, aStream);
        }
    }

public:
    VclPixelProcessor2DTest()
        : BootstrapFixture(true, false)
    {
    }

    // Test that drawing only a part of a gradient draws the proper part of it.
    void tdf139000_draw_clipped_gradient()
    {
        ScopedVclPtr<VirtualDevice> device
            = VclPtr<VirtualDevice>::Create(DeviceFormat::WITHOUT_ALPHA);
        device->SetOutputSizePixel(Size(100, 200));
        device->SetBackground(Wallpaper(COL_RED));
        device->Erase();

        drawinglayer::geometry::ViewInformation2D view;
        std::unique_ptr<processor2d::BaseProcessor2D> processor(
            processor2d::createProcessor2DFromOutputDevice(*device, view));
        CPPUNIT_ASSERT(processor);

        // A bit of history: this test did not originally test supported functionality. It
        // was apparently based on the *misunderstanding* that in the version of the
        // constructor of FillGradientPrimitive2D (and similar others) with two ranges the
        // 2nd B2DRange parameter 'OutputRange' is a 'clipping' parameter. This is *not*
        // the case --- it is in fact the *contrary*, it is there to *extend* the
        // usual definition/paintRange of a gradient:
        // It was originally needed to correctly display TextFrames (TF) in Writer: If you
        // have a TF in SW filled with a gradient and that TF has sub-frames, it inherits
        // the gradient fill. Since you can freely move those sub-TFs even outside the
        // parent TF there has to be a way to not only paint gradients in their definition
        // range (classical, all DrawObjects do that), but extended from that. This is
        // needed e.g. for linear gradients, but - dependent of e.g. the center settings -
        // also for all other ones, all can have geometry 'outside' the DefinitionRange.
        // This is now also used in various other locations which is proof that this is
        // useful and needed. It is possible to see that basic history/reason for this
        // parameter by following the git history and why and under which circumstances
        // that parameter was originally added. Other hints are: It is *not* named
        // 'ClipRange'. Using a B2DRange to define a ClipRange topology would be bad due
        // to not being transformable, a PolyPolygon would be used in that case. Using as
        // clipping mechanism would offer a 2nd principle to add clipping for primitives
        // besides MaskPrimitive2D - always bad style in a sub-system. A quick look
        // on it's usages gives hints, too.
        // This means that when defining an outputRange that resides completely *inside*
        // the definitionRange *no change* at all is done by definition since this does
        // not *extend* the target area of the gradient paint region at all. If an
        // implementation does clip and limit output to 'outputRange' that should do no
        // harm, but is not the expected/reliable way to paint primitives clipped.
        // That's why all DrawObjects with gradient fill (and other fills do the same)
        // embed the fill that is defined for a range (usually the BoundRange of a
        // PolyPolygon) in a MaskPrimitive2D defined by the outline PolyPolygon of the
        // shape. Nothing speaks against renderers detecting that combination and do
        // something optimized if they want to, especially SDPRs, but this is not
        // required. The standard embedded clipping of the implementations of the
        // MaskPrimitive2D do the right thing.
        // This test intends to paint the lower part of a gradient, so define the
        // gradient for the full target range and embed it to a MaskPrimitive2D
        // defining the lower part of that area to do that.

        basegfx::B2DRange definitionRange(0, 0, 100, 200);
        basegfx::B2DRange outputRange(0, 100, 100, 200); // Paint only lower half of the gradient.

        const primitive2d::Primitive2DContainer primitives{
            rtl::Reference<primitive2d::MaskPrimitive2D>(new primitive2d::MaskPrimitive2D(
                basegfx::B2DPolyPolygon(basegfx::utils::createPolygonFromRect(outputRange)),
                primitive2d::Primitive2DContainer{
                    rtl::Reference<primitive2d::FillGradientPrimitive2D>(
                        new primitive2d::FillGradientPrimitive2D(
                            definitionRange, attribute::FillGradientAttribute(
                                                 css::awt::GradientStyle_LINEAR, 0, 0, 0, 0,
                                                 basegfx::BColorStops(COL_WHITE.getBColor(),
                                                                      COL_BLACK.getBColor())))) }))
        };
        processor->process(primitives);

        exportDevice(u"test-tdf139000.png"_ustr, device);
        Bitmap bitmap = device->GetBitmap(Point(), device->GetOutputSizePixel());
        BitmapScopedReadAccess access(bitmap);
        // The upper half should keep its red background color.
        CPPUNIT_ASSERT_EQUAL(BitmapColor(COL_RED), access->GetColor(Point(0, 99)));
        // First line of the gradient should not be the start color, but something halfway.
        CPPUNIT_ASSERT_LESS(static_cast<sal_uInt16>(16),
                            access->GetColor(Point(0, 100)).GetColorError(COL_GRAY));
        // Last line of the gradient should be the end color, or close.
        CPPUNIT_ASSERT_LESS(static_cast<sal_uInt16>(16),
                            access->GetColor(Point(0, 199)).GetColorError(COL_BLACK));
    }

    // The advances put "b" at 5000, far past where the font puts it.
    void testTextRangeReachesItsAdvances()
    {
        const rtl::Reference<primitive2d::TextSimplePortionPrimitive2D> pText(
            new primitive2d::TextSimplePortionPrimitive2D(
                basegfx::utils::createScaleB2DHomMatrix(1000, 1000), u"ab"_ustr, 0, 2,
                { 5000, 5600 }, {},
                attribute::FontAttribute(u"Liberation Sans"_ustr, OUString(), 400),
                css::lang::Locale(), basegfx::BColor()));
        CPPUNIT_ASSERT_GREATER(5000.0,
                               pText->getB2DRange(geometry::ViewInformation2D()).getMaxX());
    }

    // a white square in smooth shading that faces away from the only light, with no ambient
    // light, is black, also where all its corners are black
    void testSmoothShadingKeepsBlackCorners()
    {
        ScopedVclPtr<VirtualDevice> device
            = VclPtr<VirtualDevice>::Create(DeviceFormat::WITHOUT_ALPHA);
        device->SetOutputSizePixel(Size(100, 100));
        device->SetBackground(Wallpaper(COL_RED));
        device->Erase();

        basegfx::B3DPolygon aSquare;
        aSquare.append(basegfx::B3DPoint(-0.5, -0.5, 0.0));
        aSquare.append(basegfx::B3DPoint(0.5, -0.5, 0.0));
        aSquare.append(basegfx::B3DPoint(0.5, 0.5, 0.0));
        aSquare.append(basegfx::B3DPoint(-0.5, 0.5, 0.0));
        aSquare.setClosed(true);
        for (sal_uInt32 nPoint = 0; nPoint < aSquare.count(); ++nPoint)
            aSquare.setNormal(nPoint, basegfx::B3DVector(0.0, 0.0, -1.0));

        const primitive3d::Primitive3DContainer aChildren{ primitive3d::Primitive3DReference(
            new primitive3d::PolyPolygonMaterialPrimitive3D(
                basegfx::B3DPolyPolygon(aSquare),
                attribute::MaterialAttribute3D(COL_WHITE.getBColor()), true)) };
        const attribute::SdrSceneAttribute aScene(0.0, 0.0, css::drawing::ProjectionMode_PARALLEL,
                                                  css::drawing::ShadeMode_SMOOTH, false);
        const attribute::SdrLightingAttribute aLighting(
            basegfx::BColor(),
            { attribute::Sdr3DLightAttribute(COL_WHITE.getBColor(),
                                             basegfx::B3DVector(0.0, 0.0, 1.0), false) });
        // the device space from -1 to 1 goes to the view from 0 to 1, upside down
        basegfx::B3DHomMatrix aDeviceToView;
        aDeviceToView.scale(0.5, -0.5, 0.5);
        aDeviceToView.translate(0.5, 0.5, 0.5);
        const geometry::ViewInformation3D aView3D(basegfx::B3DHomMatrix(), basegfx::B3DHomMatrix(),
                                                  basegfx::B3DHomMatrix(), aDeviceToView, 0.0,
                                                  {});

        std::unique_ptr<processor2d::BaseProcessor2D> processor(
            processor2d::createProcessor2DFromOutputDevice(*device,
                                                           geometry::ViewInformation2D()));
        processor->process(primitive2d::Primitive2DContainer{ new primitive2d::ScenePrimitive2D(
            aChildren, aScene, aLighting, basegfx::utils::createScaleB2DHomMatrix(100, 100),
            aView3D) });

        exportDevice(u"test-smooth-black.png"_ustr, device);
        Bitmap bitmap = device->GetBitmap(Point(), device->GetOutputSizePixel());
        BitmapScopedReadAccess access(bitmap);
        CPPUNIT_ASSERT_EQUAL(BitmapColor(COL_BLACK), access->GetColor(Point(50, 50)));
    }

    // a fat 3D line of radius 80 pixels that points straight at the eye, its flat end lit head
    // on, in front of red
    Bitmap renderFatLineEndOn(double fTransparence)
    {
        ScopedVclPtr<VirtualDevice> pDevice
            = VclPtr<VirtualDevice>::Create(DeviceFormat::WITHOUT_ALPHA);
        pDevice->SetOutputSizePixel(Size(200, 200));
        pDevice->SetBackground(Wallpaper(COL_RED));
        pDevice->Erase();

        basegfx::B3DPolygon aLine;
        aLine.append(basegfx::B3DPoint(0.0, 0.0, -0.5));
        aLine.append(basegfx::B3DPoint(0.0, 0.0, 0.5));
        primitive3d::Primitive3DContainer aChildren{ primitive3d::Primitive3DReference(
            new primitive3d::PolygonStrokePrimitive3D(
                aLine,
                attribute::LineAttribute(COL_BLUE.getBColor(), 1.6, basegfx::B2DLineJoin::Round,
                                         css::drawing::LineCap_BUTT),
                attribute::StrokeAttribute())) };
        if (fTransparence > 0.0)
            aChildren = primitive3d::Primitive3DContainer{ primitive3d::Primitive3DReference(
                new primitive3d::UnifiedTransparenceTexturePrimitive3D(fTransparence,
                                                                       aChildren)) };

        const attribute::SdrSceneAttribute aScene(0.0, 0.0, css::drawing::ProjectionMode_PARALLEL,
                                                  css::drawing::ShadeMode_SMOOTH, false);
        const attribute::SdrLightingAttribute aLighting(
            basegfx::BColor(),
            { attribute::Sdr3DLightAttribute(COL_WHITE.getBColor(),
                                             basegfx::B3DVector(0.0, 0.0, -1.0), false) });
        basegfx::B3DHomMatrix aDeviceToView;
        aDeviceToView.scale(0.5, -0.5, 0.5);
        aDeviceToView.translate(0.5, 0.5, 0.5);
        const geometry::ViewInformation3D aView3D(basegfx::B3DHomMatrix(), basegfx::B3DHomMatrix(),
                                                  basegfx::B3DHomMatrix(), aDeviceToView, 0.0,
                                                  {});

        std::unique_ptr<processor2d::BaseProcessor2D> pProcessor(
            processor2d::createProcessor2DFromOutputDevice(*pDevice,
                                                           geometry::ViewInformation2D()));
        pProcessor->process(primitive2d::Primitive2DContainer{ new primitive2d::ScenePrimitive2D(
            aChildren, aScene, aLighting, basegfx::utils::createScaleB2DHomMatrix(200, 200),
            aView3D) });
        exportDevice(fTransparence > 0.0 ? u"test-fat-line-transparent.png"_ustr
                                         : u"test-fat-line.png"_ustr,
                     pDevice);
        return pDevice->GetBitmap(Point(), pDevice->GetOutputSizePixel());
    }

    // the pixels whose middle lies between fFrom and fTo pixels away from the middle of the
    // picture
    static std::vector<Point> pixelsBetween(double fFrom, double fTo)
    {
        std::vector<Point> aPixels;
        for (tools::Long nY = 0; nY < 200; ++nY)
        {
            for (tools::Long nX = 0; nX < 200; ++nX)
            {
                const double fDistance(std::hypot(nX - 99.5, nY - 99.5));
                if (fDistance >= fFrom && fDistance <= fTo)
                    aPixels.emplace_back(nX, nY);
            }
        }
        return aPixels;
    }

    static std::string nameOf(const Point& rPixel)
    {
        return "pixel " + std::to_string(rPixel.X()) + "," + std::to_string(rPixel.Y());
    }

    // a fat 3D line is round however near one looks: seen end on its outline is a circle of 80
    // pixels, where a tube of eight sides cuts in to 74 pixels in the middle of each side
    void testFatLineIsRound()
    {
        Bitmap aBitmap(renderFatLineEndOn(0.0));
        BitmapScopedReadAccess pAccess(aBitmap);
        for (const Point& rPixel : pixelsBetween(75.5, 76.5))
            CPPUNIT_ASSERT_EQUAL_MESSAGE(nameOf(rPixel), BitmapColor(COL_BLUE),
                                         pAccess->GetColor(rPixel));
        for (const Point& rPixel : pixelsBetween(83.5, 84.5))
            CPPUNIT_ASSERT_EQUAL_MESSAGE(nameOf(rPixel), BitmapColor(COL_RED),
                                         pAccess->GetColor(rPixel));
    }

    // a fat 3D line of half transparence shows half of the red behind it, and is round as well
    void testTransparentFatLineIsRound()
    {
        Bitmap aBitmap(renderFatLineEndOn(0.5));
        BitmapScopedReadAccess pAccess(aBitmap);
        for (const Point& rPixel : pixelsBetween(75.5, 76.5))
        {
            const BitmapColor aColor(pAccess->GetColor(rPixel));
            CPPUNIT_ASSERT_MESSAGE(nameOf(rPixel), std::abs(aColor.GetRed() - 64) < 8);
            CPPUNIT_ASSERT_EQUAL_MESSAGE(nameOf(rPixel), sal_uInt8(0), aColor.GetGreen());
            CPPUNIT_ASSERT_MESSAGE(nameOf(rPixel), std::abs(aColor.GetBlue() - 64) < 8);
        }
        for (const Point& rPixel : pixelsBetween(83.5, 84.5))
            CPPUNIT_ASSERT_EQUAL_MESSAGE(nameOf(rPixel), BitmapColor(COL_RED),
                                         pAccess->GetColor(rPixel));
    }

    // a face that runs along the border of a stretched picture, as a side of an extrusion does,
    // is filled with the edge of the picture in all its rows
    void testFaceOnPictureBorderIsFilled()
    {
        ScopedVclPtr<VirtualDevice> pDevice
            = VclPtr<VirtualDevice>::Create(DeviceFormat::WITHOUT_ALPHA);
        pDevice->SetOutputSizePixel(Size(100, 100));
        pDevice->SetBackground(Wallpaper(COL_RED));
        pDevice->Erase();

        // the whole face takes the bottom edge of the picture, a little outside by rounding
        const double fBottom(1.0 + 1e-6);
        basegfx::B3DPolygon aSquare;
        aSquare.append(basegfx::B3DPoint(-0.5, -0.5, 0.0));
        aSquare.append(basegfx::B3DPoint(0.5, -0.5, 0.0));
        aSquare.append(basegfx::B3DPoint(0.5, 0.5, 0.0));
        aSquare.append(basegfx::B3DPoint(-0.5, 0.5, 0.0));
        aSquare.setClosed(true);
        for (sal_uInt32 nPoint = 0; nPoint < aSquare.count(); ++nPoint)
        {
            aSquare.setNormal(nPoint, basegfx::B3DVector(0.0, 0.0, -1.0));
            aSquare.setTextureCoordinate(
                nPoint, basegfx::B2DPoint(nPoint == 1 || nPoint == 2 ? 1.0 : 0.0, fBottom));
        }

        Bitmap aPicture(Size(4, 4), vcl::PixelFormat::N24_BPP);
        aPicture.Erase(COL_BLUE);
        const primitive3d::Primitive3DContainer aChildren{ primitive3d::Primitive3DReference(
            new primitive3d::BitmapTexturePrimitive3D(
                attribute::FillGraphicAttribute(Graphic(aPicture),
                                                basegfx::B2DRange(0.0, 0.0, 1.0, 1.0), false),
                primitive3d::Primitive3DContainer{ primitive3d::Primitive3DReference(
                    new primitive3d::PolyPolygonMaterialPrimitive3D(
                        basegfx::B3DPolyPolygon(aSquare),
                        attribute::MaterialAttribute3D(COL_WHITE.getBColor()), true)) },
                basegfx::B2DVector(1.0, 1.0), false, false)) };
        const attribute::SdrSceneAttribute aScene(0.0, 0.0, css::drawing::ProjectionMode_PARALLEL,
                                                  css::drawing::ShadeMode_FLAT, false);
        const attribute::SdrLightingAttribute aLighting(COL_WHITE.getBColor(), {});
        // the face stands in front of the eye, as in every scene: texture points are divided by
        // the depth in the eye
        basegfx::B3DHomMatrix aOrientation;
        aOrientation.translate(0.0, 0.0, -2.0);
        basegfx::B3DHomMatrix aProjection;
        aProjection.scale(1.0, 1.0, 0.25);
        basegfx::B3DHomMatrix aDeviceToView;
        aDeviceToView.scale(0.5, -0.5, 0.5);
        aDeviceToView.translate(0.5, 0.5, 0.5);
        const geometry::ViewInformation3D aView3D(basegfx::B3DHomMatrix(), aOrientation,
                                                  aProjection, aDeviceToView, 0.0, {});

        std::unique_ptr<processor2d::BaseProcessor2D> pProcessor(
            processor2d::createProcessor2DFromOutputDevice(*pDevice,
                                                           geometry::ViewInformation2D()));
        pProcessor->process(primitive2d::Primitive2DContainer{ new primitive2d::ScenePrimitive2D(
            aChildren, aScene, aLighting, basegfx::utils::createScaleB2DHomMatrix(100, 100),
            aView3D) });
        exportDevice(u"test-face-on-picture-border.png"_ustr, pDevice);

        Bitmap aBitmap(pDevice->GetBitmap(Point(), pDevice->GetOutputSizePixel()));
        BitmapScopedReadAccess pAccess(aBitmap);
        for (tools::Long nY = 30; nY < 70; ++nY)
            for (tools::Long nX = 30; nX < 70; ++nX)
                CPPUNIT_ASSERT_EQUAL_MESSAGE(nameOf(Point(nX, nY)), BitmapColor(COL_BLUE),
                                             pAccess->GetColor(Point(nX, nY)));
    }

    CPPUNIT_TEST_SUITE(VclPixelProcessor2DTest);
    CPPUNIT_TEST(tdf139000_draw_clipped_gradient);
    CPPUNIT_TEST(testTextRangeReachesItsAdvances);
    CPPUNIT_TEST(testSmoothShadingKeepsBlackCorners);
    CPPUNIT_TEST(testFatLineIsRound);
    CPPUNIT_TEST(testTransparentFatLineIsRound);
    CPPUNIT_TEST(testFaceOnPictureBorderIsFilled);
    CPPUNIT_TEST_SUITE_END();
};

CPPUNIT_TEST_SUITE_REGISTRATION(VclPixelProcessor2DTest);

/* vim:set shiftwidth=4 softtabstop=4 expandtab: */
