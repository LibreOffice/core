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

#include <cppunit/TestAssert.h>
#include <cppunit/TestFixture.h>
#include <cppunit/extensions/HelperMacros.h>

#include <basegfx/matrix/b2dhommatrixtools.hxx>
#include <basegfx/numeric/ftools.hxx>
#include <drawinglayer/geometry/viewinformation2d.hxx>
#include <drawinglayer/primitive2d/Primitive2DContainer.hxx>
#include <drawinglayer/primitive2d/wrongspellprimitive2d.hxx>
#include <rtl/ref.hxx>

#include <string>

using namespace drawinglayer;

namespace
{
/// A view that shows 20 units of the document in one pixel, so a wave is 160 units long.
geometry::ViewInformation2D twentyUnitsPerPixel()
{
    geometry::ViewInformation2D aView;
    aView.setViewTransformation(basegfx::utils::createScaleB2DHomMatrix(0.05, 0.05));
    return aView;
}

/// The range that the wave drawn for the view covers.
basegfx::B2DRange drawnRange(const primitive2d::WrongSpellPrimitive2D& rMark,
                             const geometry::ViewInformation2D& rView)
{
    primitive2d::Primitive2DContainer aDrawn;
    rMark.get2DDecomposition(aDrawn, rView);
    return aDrawn.getB2DRange(rView);
}

rtl::Reference<primitive2d::WrongSpellPrimitive2D> markOnWord(double fFontHeight, double fAngle,
                                                              double fStart, double fStop)
{
    return new primitive2d::WrongSpellPrimitive2D(
        basegfx::utils::createScaleShearXRotateTranslateB2DHomMatrix(
            fFontHeight, fFontHeight, 0.0, basegfx::deg2rad(fAngle), 1000.0, 2000.0),
        fStart, fStop, basegfx::BColor(1.0, 0.0, 0.0));
}

class WrongSpellPrimitive2DTest : public CppUnit::TestFixture
{
};

CPPUNIT_TEST_FIXTURE(WrongSpellPrimitive2DTest, testRangeHoldsTheDrawnWave)
{
    // The range of a spelling mark holds the whole wave that is drawn for it, in any direction of
    // the text, and is no more than a quarter of a wave larger on any side.
    const geometry::ViewInformation2D aView(twentyUnitsPerPixel());
    // The length of each word in waves. A word that does not end on a whole wave ends on part of
    // one, and the wave reaches furthest past the end of the word when that part is 0.21 of a
    // wave. A word shorter than 0.2 of a wave gets no wave segment at all.
    for (const double fWaves : { 10.1, 10.21, 10.35, 10.5, 18.75, 11.0, 0.15 })
    {
        for (const double fAngle : { 0.0, 30.0, 90.0, 200.0 })
        {
            // The font height of 400 units makes one wave of 160 units 0.4 long on the word.
            const rtl::Reference<primitive2d::WrongSpellPrimitive2D> xMark(
                markOnWord(400.0, fAngle, 0.0, fWaves * 0.4));
            const basegfx::B2DRange aDrawn(drawnRange(*xMark, aView));
            const basegfx::B2DRange aRange(xMark->getB2DRange(aView));
            const std::string sWord("word of " + std::to_string(fWaves) + " waves at "
                                    + std::to_string(fAngle) + " degrees");

            CPPUNIT_ASSERT_MESSAGE(sWord, !aDrawn.isEmpty());
            CPPUNIT_ASSERT_MESSAGE(sWord, aRange.isInside(aDrawn));
            basegfx::B2DRange aNear(aDrawn);
            aNear.grow(40.0);
            CPPUNIT_ASSERT_MESSAGE(sWord, aNear.isInside(aRange));
        }
    }
}

CPPUNIT_TEST_FIXTURE(WrongSpellPrimitive2DTest, testRangeIsEmptyWithoutWave)
{
    // A mark that draws no wave has an empty range.
    const geometry::ViewInformation2D aView(twentyUnitsPerPixel());

    // A word that ends where it starts.
    const rtl::Reference<primitive2d::WrongSpellPrimitive2D> xEmptyWord(
        markOnWord(400.0, 0.0, 2.0, 2.0));
    CPPUNIT_ASSERT(drawnRange(*xEmptyWord, aView).isEmpty());
    CPPUNIT_ASSERT(xEmptyWord->getB2DRange(aView).isEmpty());

    // A font under five pixels high.
    const rtl::Reference<primitive2d::WrongSpellPrimitive2D> xSmallFont(
        markOnWord(80.0, 0.0, 0.0, 7.5));
    CPPUNIT_ASSERT(drawnRange(*xSmallFont, aView).isEmpty());
    CPPUNIT_ASSERT(xSmallFont->getB2DRange(aView).isEmpty());
}
}

/* vim:set shiftwidth=4 softtabstop=4 expandtab cinoptions=b1,g0,N-s cinkeys+=0=break: */
