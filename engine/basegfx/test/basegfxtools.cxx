/* -*- Mode: C++; tab-width: 4; indent-tabs-mode: nil; c-basic-offset: 4 -*- */
/*
 * This file is part of the Collabora Office project.
 *
 * This Source Code Form is subject to the terms of the Mozilla Public
 * License, v. 2.0. If a copy of the MPL was not distributed with this
 * file, You can obtain one at http://mozilla.org/MPL/2.0/.
 *
 * This file incorporates work covered by the following license notice:
 *
 *   Licensed to the Apache Software Foundation (ASF) under one or more
 *   contributor license agreements. See the NOTICE file distributed
 *   with this work for additional information regarding copyright
 *   ownership. The ASF licenses this file to you under the Apache
 *   License, Version 2.0 (the "License"); you may not use this file
 *   except in compliance with the License. You may obtain a copy of
 *   the License at http://www.apache.org/licenses/LICENSE-2.0 .
 */

#include <cppunit/TestAssert.h>
#include <cppunit/TestFixture.h>
#include <cppunit/extensions/HelperMacros.h>

#include <basegfx/utils/keystoplerp.hxx>
#include <basegfx/utils/gradienttools.hxx>
#include <basegfx/matrix/b2dhommatrixtools.hxx>
#include <basegfx/numeric/ftools.hxx>
#include <basegfx/range/b2drange.hxx>
#include <rtl/string.hxx>

#include <algorithm>
#include <cmath>
#include <limits>

using namespace ::basegfx;

namespace basegfxtools
{
class KeyStopLerpTest : public CppUnit::TestFixture
{
    utils::KeyStopLerp maKeyStops;

    static std::vector<double> getTestVector() { return { 0.1, 0.5, 0.9 }; }

public:
    KeyStopLerpTest()
        : maKeyStops(getTestVector())
    {
    }

    void test()
    {
        double fAlpha;
        std::ptrdiff_t nIndex;

        std::tie(nIndex, fAlpha) = maKeyStops.lerp(-1.0);
        CPPUNIT_ASSERT_EQUAL_MESSAGE("-1.0", std::ptrdiff_t(0), nIndex);
        CPPUNIT_ASSERT_EQUAL_MESSAGE("-1.0", 0.0, fAlpha);

        std::tie(nIndex, fAlpha) = maKeyStops.lerp(0.1);
        CPPUNIT_ASSERT_EQUAL_MESSAGE("0.1", std::ptrdiff_t(0), nIndex);
        CPPUNIT_ASSERT_EQUAL_MESSAGE("0.1", 0.0, fAlpha);

        std::tie(nIndex, fAlpha) = maKeyStops.lerp(0.3);
        CPPUNIT_ASSERT_EQUAL_MESSAGE("0.3", std::ptrdiff_t(0), nIndex);
        CPPUNIT_ASSERT_MESSAGE("0.3", fTools::equal(fAlpha, 0.5));

        std::tie(nIndex, fAlpha) = maKeyStops.lerp(0.5);
        CPPUNIT_ASSERT_EQUAL_MESSAGE("0.5", std::ptrdiff_t(0), nIndex);
        CPPUNIT_ASSERT_MESSAGE("0.5", fTools::equal(fAlpha, 1.0));

        std::tie(nIndex, fAlpha) = maKeyStops.lerp(0.51);
        CPPUNIT_ASSERT_EQUAL_MESSAGE("0.51", std::ptrdiff_t(1), nIndex);
        CPPUNIT_ASSERT_MESSAGE("0.51", fTools::equal(fAlpha, 0.025));

        std::tie(nIndex, fAlpha) = maKeyStops.lerp(0.9);
        CPPUNIT_ASSERT_EQUAL_MESSAGE("0.51", std::ptrdiff_t(1), nIndex);
        CPPUNIT_ASSERT_MESSAGE("0.51", fTools::equal(fAlpha, 1.0));

        std::tie(nIndex, fAlpha) = maKeyStops.lerp(1.0);
        CPPUNIT_ASSERT_EQUAL_MESSAGE("0.51", std::ptrdiff_t(1), nIndex);
        CPPUNIT_ASSERT_DOUBLES_EQUAL_MESSAGE("0.51", 1.0, fAlpha, 1E-12);
    }

    // Change the following lines only, if you add, remove or rename
    // member functions of the current class,
    // because these macros are need by auto register mechanism.

    CPPUNIT_TEST_SUITE(KeyStopLerpTest);
    CPPUNIT_TEST(test);
    CPPUNIT_TEST_SUITE_END();
};

CPPUNIT_TEST_SUITE_REGISTRATION(basegfxtools::KeyStopLerpTest);

class EllipticalGradientTest : public CppUnit::TestFixture
{
    // every point of a step the elliptical gradient paints gives back the place of that step
    static void checkSteps(const B2DRange& rArea, double fAngle)
    {
        const ODFGradientInfo aInfo(
            utils::createEllipticalODFGradientInfo(rArea, B2DVector(0.5, 0.5), 0, 0.0, fAngle));
        const double fAspectRatio(aInfo.getAspectRatio());
        const bool bWide(fAspectRatio > 1.0);

        for (double fStep : { 0.0, 0.1, 0.25, 0.5, 0.75, 0.9 })
        {
            // as GeoTexSvxGradientElliptical scales the unit circle for a step
            const B2DHomMatrix aStep(aInfo.getTextureTransform()
                                     * utils::createScaleB2DHomMatrix(
                                         1.0 - (bWide ? fStep / fAspectRatio : fStep),
                                         1.0 - (bWide ? fStep : fStep * fAspectRatio)));

            for (double fAround : { 0.0, 0.3, 0.8, 1.2, 1.5707963267948966, 2.5, 4.0 })
            {
                const B2DPoint aPoint(aStep * B2DPoint(std::cos(fAround), std::sin(fAround)));
                CPPUNIT_ASSERT_DOUBLES_EQUAL(fStep, utils::getEllipticalGradientAlpha(aPoint, aInfo),
                                             1e-9);
            }
        }

        // the middle lies on the line the last step shrinks to
        CPPUNIT_ASSERT_DOUBLES_EQUAL(1.0, utils::getEllipticalGradientAlpha(rArea.getCenter(), aInfo),
                                     1e-9);

        // the table of the steps gives the same place within one of its 256 steps, all over
        // the area and past it
        const utils::EllipticalGradientTable aTable(fAspectRatio);

        for (int nX(-10); nX <= 110; nX++)
        {
            for (int nY(-10); nY <= 110; nY++)
            {
                const B2DPoint aPoint(rArea.getMinX() + rArea.getWidth() * nX / 100.0,
                                      rArea.getMinY() + rArea.getHeight() * nY / 100.0);
                CPPUNIT_ASSERT_DOUBLES_EQUAL(utils::getEllipticalGradientAlpha(aPoint, aInfo),
                                             aTable.getAlpha(aPoint, aInfo), 1.0 / 256.0);
            }
        }

        CPPUNIT_ASSERT_DOUBLES_EQUAL(1.0, aTable.getAlpha(rArea.getCenter(), aInfo), 1e-9);
    }

public:
    void testWide() { checkSteps(B2DRange(0, 0, 3000, 1000), 0.0); }

    void testHigh() { checkSteps(B2DRange(100, 200, 1100, 2700), 0.0); }

    void testTurned() { checkSteps(B2DRange(0, 0, 2000, 1200), 0.7); }

    void testRound() { checkSteps(B2DRange(0, 0, 1500, 1500), 0.0); }

    CPPUNIT_TEST_SUITE(EllipticalGradientTest);
    CPPUNIT_TEST(testWide);
    CPPUNIT_TEST(testHigh);
    CPPUNIT_TEST(testTurned);
    CPPUNIT_TEST(testRound);
    CPPUNIT_TEST_SUITE_END();
};

CPPUNIT_TEST_SUITE_REGISTRATION(basegfxtools::EllipticalGradientTest);

class NormalizeToRangeTest : public CppUnit::TestFixture
{
};

CPPUNIT_TEST_FIXTURE(NormalizeToRangeTest, testNormalizeToRangeInRange)
{
    CPPUNIT_ASSERT_EQUAL(0.5, normalizeToRange(0.5, 1.0));
    CPPUNIT_ASSERT_EQUAL(359.5, normalizeToRange(359.5, 360.0));
    CPPUNIT_ASSERT_EQUAL(std::numeric_limits<double>::denorm_min(),
                         normalizeToRange(std::numeric_limits<double>::denorm_min(), 1.0));
    CPPUNIT_ASSERT_EQUAL(std::nextafter(1.0, 0.0), normalizeToRange(std::nextafter(1.0, 0.0), 1.0));
    CPPUNIT_ASSERT_EQUAL(std::nextafter(2 * M_PI, 0.0),
                         normalizeToRange(std::nextafter(2 * M_PI, 0.0), 2 * M_PI));
}

CPPUNIT_TEST_FIXTURE(NormalizeToRangeTest, testNormalizeToRangeOutOfRange)
{
    CPPUNIT_ASSERT_EQUAL(0.5, normalizeToRange(-0.5, 1.0));
    CPPUNIT_ASSERT_EQUAL(0.5, normalizeToRange(3.5, 1.0));
    CPPUNIT_ASSERT_EQUAL(0.5, normalizeToRange(-3.5, 1.0));
    CPPUNIT_ASSERT_DOUBLES_EQUAL(0.7, normalizeToRange(-0.3, 1.0), 1e-15);
    CPPUNIT_ASSERT_DOUBLES_EQUAL(0.3, normalizeToRange(-0.7, 1.0), 1e-15);
    CPPUNIT_ASSERT_DOUBLES_EQUAL(0.3, normalizeToRange(3.3, 1.0), 1e-15);
    CPPUNIT_ASSERT_DOUBLES_EQUAL(0.7, normalizeToRange(3.7, 1.0), 1e-15);
    CPPUNIT_ASSERT_DOUBLES_EQUAL(0.7, normalizeToRange(-3.3, 1.0), 1e-15);
    CPPUNIT_ASSERT_DOUBLES_EQUAL(0.3, normalizeToRange(-3.7, 1.0), 1e-15);
    CPPUNIT_ASSERT_EQUAL(270.0, normalizeToRange(-90.0, 360.0));
    CPPUNIT_ASSERT_EQUAL(90.0, normalizeToRange(450.0, 360.0));
    CPPUNIT_ASSERT_EQUAL(270.0, normalizeToRange(-450.0, 360.0));
    CPPUNIT_ASSERT_EQUAL(1.5 * M_PI, normalizeToRange(-M_PI_2, 2 * M_PI));
}

CPPUNIT_TEST_FIXTURE(NormalizeToRangeTest, testNormalizeToRangeWholeTurns)
{
    // a power of two times the range is exact: 0.0, never -0.0
    for (double fRange : { 1.0, 360.0, 3600.0, 2 * M_PI })
    {
        for (double fTurns : { -4.0, -2.0, -1.0, 0.0, 1.0, 2.0, 4.0 })
        {
            double fResult = normalizeToRange(fTurns * fRange, fRange);
            OString sMsg = "fRange " + OString::number(fRange) + ", turns "
                           + OString::number(fTurns) + ", result " + OString::number(fResult);
            CPPUNIT_ASSERT_EQUAL_MESSAGE(sMsg.getStr(), 0.0, fResult);
            CPPUNIT_ASSERT_MESSAGE(sMsg.getStr(), !std::signbit(fResult));
        }
    }
    CPPUNIT_ASSERT(!std::signbit(normalizeToRange(-0.0, 1.0)));
}

CPPUNIT_TEST_FIXTURE(NormalizeToRangeTest, testNormalizeToRangeNearRangeEnds)
{
    // adding fRange rounds up to fRange
    CPPUNIT_ASSERT_EQUAL(0.0, normalizeToRange(-1e-20, 360.0));
    CPPUNIT_ASSERT_EQUAL(0.0, normalizeToRange(-std::numeric_limits<double>::denorm_min(), 360.0));
    CPPUNIT_ASSERT_EQUAL(0.0, normalizeToRange(-0x1p-54, 1.0)); // a tie, to even
    // the negative remainder nearest to 0 that stays below fRange
    CPPUNIT_ASSERT_EQUAL(std::nextafter(1.0, 0.0), normalizeToRange(-0x1p-53, 1.0));
    constexpr double fInf = std::numeric_limits<double>::infinity();
    // just below -fRange
    CPPUNIT_ASSERT_EQUAL(std::nextafter(360.0, 0.0),
                         normalizeToRange(std::nextafter(-360.0, -fInf), 360.0));
    CPPUNIT_ASSERT_EQUAL(std::nextafter(2 * M_PI, 0.0),
                         normalizeToRange(std::nextafter(-2 * M_PI, -fInf), 2 * M_PI));
    // just either side of two turns
    CPPUNIT_ASSERT_EQUAL(std::nextafter(720.0, fInf) - 720.0,
                         normalizeToRange(std::nextafter(720.0, fInf), 360.0));
    CPPUNIT_ASSERT_EQUAL(std::nextafter(720.0, 0.0) - 360.0,
                         normalizeToRange(std::nextafter(720.0, 0.0), 360.0));
}

CPPUNIT_TEST_FIXTURE(NormalizeToRangeTest, testNormalizeToRangeNearWholeTurns)
{
    for (double fRange : { 0.1, 1.0, 360.0, 3600.0, 2 * M_PI })
    {
        for (int nTurns = -1000; nTurns <= 1000; ++nTurns)
        {
            double fTurns = nTurns * fRange;
            // a hair below the turns, on them, a hair above
            for (int nSide : { -1, 0, 1 })
            {
                constexpr double fInf = std::numeric_limits<double>::infinity();
                double v = nSide == 0 ? fTurns : std::nextafter(fTurns, nSide * fInf);
                double fResult = normalizeToRange(v, fRange);
                OString sMsg = "fRange " + OString::number(fRange) + ", turns "
                               + OString::number(nTurns) + ", side " + OString::number(nSide)
                               + ", result " + OString::number(fResult);
                CPPUNIT_ASSERT_MESSAGE(sMsg.getStr(), fResult >= 0.0);
                CPPUNIT_ASSERT_MESSAGE(sMsg.getStr(), fResult < fRange);
                // at the start of a turn or at its end
                CPPUNIT_ASSERT_MESSAGE(sMsg.getStr(), std::min(fResult, fRange - fResult) < 1e-6);
            }
        }
    }
}

CPPUNIT_TEST_FIXTURE(NormalizeToRangeTest, testNormalizeToRangeManyTurns)
{
    // the exact remainder
    CPPUNIT_ASSERT_EQUAL(16.25, normalizeToRange(0x1p40 + 0.25, 360.0));
    CPPUNIT_ASSERT_EQUAL(5.169555510874936, normalizeToRange(12345678.9, 2 * M_PI));
    CPPUNIT_ASSERT_EQUAL(128.0, normalizeToRange(std::numeric_limits<double>::max(), 360.0));
    CPPUNIT_ASSERT_EQUAL(232.0, normalizeToRange(std::numeric_limits<double>::lowest(), 360.0));
}

CPPUNIT_TEST_FIXTURE(NormalizeToRangeTest, testNormalizeToRangeNotFinite)
{
    CPPUNIT_ASSERT(std::isnan(normalizeToRange(std::numeric_limits<double>::quiet_NaN(), 360.0)));
    constexpr double fInf = std::numeric_limits<double>::infinity();
    CPPUNIT_ASSERT(std::isnan(normalizeToRange(fInf, 360.0)));
    CPPUNIT_ASSERT(std::isnan(normalizeToRange(-fInf, 360.0)));
}
} // namespace basegfxtools

/* vim:set shiftwidth=4 softtabstop=4 expandtab: */
