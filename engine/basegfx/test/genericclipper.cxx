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

#include <algorithm>
#include <cmath>

#include <cppunit/TestAssert.h>
#include <cppunit/TestFixture.h>
#include <cppunit/extensions/HelperMacros.h>

#include <basegfx/polygon/b2dpolygon.hxx>
#include <basegfx/polygon/b2dpolygontools.hxx>
#include <basegfx/polygon/b2dpolypolygontools.hxx>
#include <basegfx/polygon/b2dpolypolygoncutter.hxx>
#include <basegfx/polygon/b2dpolypolygon.hxx>
#include <basegfx/polygon/b2dpolygonclipper.hxx>
#include <basegfx/curve/b2dcubicbezier.hxx>

using namespace ::basegfx;

namespace basegfx2d
{

class genericclipper : public CppUnit::TestFixture
{
private:
    B2DPolygon aSelfIntersecting;
    B2DPolygon aShiftedRectangle;

public:
    // initialise your test code values here.
    void setUp() override
    {
        aSelfIntersecting.append(B2DPoint(0,  0));
        aSelfIntersecting.append(B2DPoint(0,  100));
        aSelfIntersecting.append(B2DPoint(75, 100));
        aSelfIntersecting.append(B2DPoint(75, 50));
        aSelfIntersecting.append(B2DPoint(25, 50));
        aSelfIntersecting.append(B2DPoint(25, 150));
        aSelfIntersecting.append(B2DPoint(100,150));
        aSelfIntersecting.append(B2DPoint(100,0));
        aSelfIntersecting.setClosed(true);

        aShiftedRectangle = utils::createPolygonFromRect(
            B2DRange(0,90,20,150));
    }


    void validate(const char* pName,
                  const char* pValidSvgD,
                  B2DPolyPolygon (*pFunc)(const B2DPolyPolygon&, const B2DPolyPolygon&)) const
    {
        const B2DPolyPolygon aSelfIntersect(
            utils::prepareForPolygonOperation(aSelfIntersecting));
        const B2DPolyPolygon aRect(
            utils::prepareForPolygonOperation(aShiftedRectangle));
#if OSL_DEBUG_LEVEL > 2
        fprintf(stderr, "%s input LHS - svg:d=\"%s\"\n",
                pName, OUStringToOString(
                    basegfx::utils::exportToSvgD(
                        aSelfIntersect, true, true, false),
                    RTL_TEXTENCODING_UTF8).getStr() );
        fprintf(stderr, "%s input RHS - svg:d=\"%s\"\n",
                pName, OUStringToOString(
                    basegfx::utils::exportToSvgD(
                        aRect, true, true, false),
                    RTL_TEXTENCODING_UTF8).getStr() );
#endif

        const B2DPolyPolygon aRes=
            pFunc(aSelfIntersect, aRect);

#if OSL_DEBUG_LEVEL > 2
        fprintf(stderr, "%s - svg:d=\"%s\"\n",
                pName, OUStringToOString(
                    basegfx::utils::exportToSvgD(aRes, true, true, false),
                    RTL_TEXTENCODING_UTF8).getStr() );
#endif

        OUString aValid=OUString::createFromAscii(pValidSvgD);

        CPPUNIT_ASSERT_EQUAL_MESSAGE(pName,
                               aValid, basegfx::utils::exportToSvgD(aRes, true, true, false));
    }

    void validateOr()
    {
        const char* const pValid="m0 0h100v150h-75v-50h-5v50h-20v-50zm75 100v-50h-50v50z";
        validate("validateOr", pValid, &utils::solvePolygonOperationOr);
    }

    void validateXor()
    {
        const char* const pValid="m0 0h100v150h-75v-50h-5v-10h-20zm0 100h20v50h-20zm75 0v-50h-50v50z";
        validate("validateXor", pValid, &utils::solvePolygonOperationXor);
    }

    void validateAnd()
    {
        const char* const pValid="m0 100v-10h20v10z";
        validate("validateAnd", pValid, &utils::solvePolygonOperationAnd);
    }

    void validateDiff()
    {
        const char* const pValid="m0 0h100v150h-75v-50h-5v-10h-20zm75 100v-50h-50v50z";
        validate("validateDiff", pValid, &utils::solvePolygonOperationDiff);
    }

    // Change the following lines only, if you add, remove or rename
    // member functions of the current class,
    // because these macros are need by auto register mechanism.

    // the result of each operation on rA and rB covers what the operation says for the areas of
    // rA and rB, both filled even-odd, at points of a grid that lie off the integer outlines
    static void checkOperations(const char* pName, const char* pSvgA, const char* pSvgB)
    {
        B2DPolyPolygon aA, aB;
        CPPUNIT_ASSERT(utils::importFromSvgD(aA, OUString::createFromAscii(pSvgA), false, nullptr));
        CPPUNIT_ASSERT(utils::importFromSvgD(aB, OUString::createFromAscii(pSvgB), false, nullptr));
        checkOperations(pName, aA, aB);
    }

    static void checkOperations(const char* pName, const B2DPolyPolygon& aA,
                                const B2DPolyPolygon& aB)
    {
        B2DRange aRange(aA.getB2DRange());
        aRange.expand(aB.getB2DRange());

        const struct
        {
            const char* mpName;
            B2DPolyPolygon (*mpFunc)(const B2DPolyPolygon&, const B2DPolyPolygon&);
            bool (*mpExpected)(bool, bool);
        } aOperations[] = {
            { "or", &utils::solvePolygonOperationOr, [](bool bA, bool bB) { return bA || bB; } },
            { "and", &utils::solvePolygonOperationAnd, [](bool bA, bool bB) { return bA && bB; } },
            { "xor", &utils::solvePolygonOperationXor, [](bool bA, bool bB) { return bA != bB; } },
            { "diff", &utils::solvePolygonOperationDiff, [](bool bA, bool bB) { return bA && !bB; } },
        };

        const B2DPolyPolygon aFlatA(utils::adaptiveSubdivideByAngle(aA));
        const B2DPolyPolygon aFlatB(utils::adaptiveSubdivideByAngle(aB));
        for (const auto& rOperation : aOperations)
        {
            const B2DPolyPolygon aResult(
                utils::adaptiveSubdivideByAngle(rOperation.mpFunc(aA, aB)));
            const OString aMessage(OString::Concat(pName) + ", " + rOperation.mpName);
            for (int nX = 0; nX < 40; ++nX)
                for (int nY = 0; nY < 40; ++nY)
                {
                    const B2DPoint aPoint(aRange.getMinX() + (nX + 0.37) * aRange.getWidth() / 40,
                                          aRange.getMinY() + (nY + 0.61) * aRange.getHeight() / 40);
                    CPPUNIT_ASSERT_EQUAL_MESSAGE(
                        aMessage.getStr(),
                        rOperation.mpExpected(utils::isInside(aFlatA, aPoint),
                                              utils::isInside(aFlatB, aPoint)),
                        utils::isInside(aResult, aPoint));
                }
        }
    }

    void testOperationsOnSharedOutlines()
    {
        // two polygons that share a part of their outlines
        checkOperations("partially intersecting", "m0 0 v 5  h 3 h 1 h 1 h 1 v -2 v -3 z",
                        "m3 7 v -2 h 1 h 1 h 1 v -2 h 1 v 3 z");

        // the first polygon is a part of the second one
        checkOperations("full subset", "m0 0 v 5  h 3 h 1 h 1 v -5 z",
                        "m3 10 v -5 h 1 h 1 v -5 h -5 v 5 h 3 z");

        // the same, turning the other way
        checkOperations("full subset, opposite direction", "m0 0 v 5 h 3 h 1 h 1 v -5 z",
                        "m3 10 v -5 h -1 h -1 h -1 v -5 h 5 v 5 h 2 z");

        // the same with a curve on the shared part
        checkOperations("full subset, plus curves", "m0 0 v 5  h 3 h 1 h 1 c 2 0 2 0 0 -5 z",
                        "m3 10 v -5 h 1 h 1 c 2 0 2 0 0 -5 h -5 v 5 h 3 z");
    }

    static void checkLine(const char* pName, const B2DPolygon& rLine,
                          std::initializer_list<B2DPoint> aExpected, double fTolerance = 1e-9)
    {
        CPPUNIT_ASSERT_EQUAL_MESSAGE(pName, sal_uInt32(aExpected.size()), rLine.count());
        sal_uInt32 nIndex(0);
        for (const B2DPoint& rPoint : aExpected)
        {
            CPPUNIT_ASSERT_DOUBLES_EQUAL_MESSAGE(pName, rPoint.getX(),
                                                 rLine.getB2DPoint(nIndex).getX(), fTolerance);
            CPPUNIT_ASSERT_DOUBLES_EQUAL_MESSAGE(pName, rPoint.getY(),
                                                 rLine.getB2DPoint(nIndex).getY(), fTolerance);
            nIndex++;
        }
    }

    void testLineThroughSquare()
    {
        // a line through a square is cut at both sides of it
        const B2DPolyPolygon aLine(B2DPolygon{ { -1, 1 }, { 3, 1 } });
        const B2DPolyPolygon aSquare(utils::createPolygonFromRect(B2DRange(0, 0, 2, 2)));

        const B2DPolyPolygon aInside(
            utils::clipPolyPolygonOnPolyPolygon(aLine, aSquare, true, true));
        CPPUNIT_ASSERT_EQUAL(sal_uInt32(1), aInside.count());
        CPPUNIT_ASSERT(!aInside.getB2DPolygon(0).isClosed());
        checkLine("inside", aInside.getB2DPolygon(0), { { 0, 1 }, { 2, 1 } });

        const B2DPolyPolygon aOutside(
            utils::clipPolyPolygonOnPolyPolygon(aLine, aSquare, false, true));
        CPPUNIT_ASSERT_EQUAL(sal_uInt32(2), aOutside.count());
        checkLine("outside 1", aOutside.getB2DPolygon(0), { { -1, 1 }, { 0, 1 } });
        checkLine("outside 2", aOutside.getB2DPolygon(1), { { 2, 1 }, { 3, 1 } });
    }

    void testClosedLine()
    {
        // a closed line half in the clip gives one open line per side, the outer one runs on
        // over the start of the closed one
        B2DPolygon aSquareLine{ { 0, 0 }, { 2, 0 }, { 2, 2 }, { 0, 2 } };
        aSquareLine.setClosed(true);
        const B2DPolyPolygon aClip(utils::createPolygonFromRect(B2DRange(1, -1, 3, 3)));

        const B2DPolyPolygon aInside(
            utils::clipPolyPolygonOnPolyPolygon(B2DPolyPolygon(aSquareLine), aClip, true, true));
        CPPUNIT_ASSERT_EQUAL(sal_uInt32(1), aInside.count());
        CPPUNIT_ASSERT(!aInside.getB2DPolygon(0).isClosed());
        checkLine("inside", aInside.getB2DPolygon(0), { { 1, 0 }, { 2, 0 }, { 2, 2 }, { 1, 2 } });

        const B2DPolyPolygon aOutside(
            utils::clipPolyPolygonOnPolyPolygon(B2DPolyPolygon(aSquareLine), aClip, false, true));
        CPPUNIT_ASSERT_EQUAL(sal_uInt32(1), aOutside.count());
        checkLine("outside", aOutside.getB2DPolygon(0), { { 1, 2 }, { 0, 2 }, { 0, 0 }, { 1, 0 } });

        // all of it inside stays as it is, closed
        const B2DPolyPolygon aWhole(utils::clipPolyPolygonOnPolyPolygon(
            B2DPolyPolygon(aSquareLine),
            B2DPolyPolygon(utils::createPolygonFromRect(B2DRange(-1, -1, 3, 3))), true, true));
        CPPUNIT_ASSERT_EQUAL(B2DPolyPolygon(aSquareLine), aWhole);
    }

    void testClosedLoopOfOneSegment()
    {
        // a closed line of one curved segment is a loop through its only point; the part
        // inside the clip runs over that point, down to it and up again
        B2DPolygon aLoop;
        aLoop.append(B2DPoint(0, 0));
        aLoop.setControlPoints(0, B2DPoint(10, 10), B2DPoint(-10, 10));
        aLoop.setClosed(true);
        const B2DPolyPolygon aClip(utils::createPolygonFromRect(B2DRange(-5, -1, 5, 2)));

        const B2DPolyPolygon aInside(
            utils::clipPolyPolygonOnPolyPolygon(B2DPolyPolygon(aLoop), aClip, true, true));
        CPPUNIT_ASSERT_EQUAL(sal_uInt32(1), aInside.count());
        const B2DPolygon aPart(aInside.getB2DPolygon(0));
        CPPUNIT_ASSERT_EQUAL(sal_uInt32(3), aPart.count());
        CPPUNIT_ASSERT_EQUAL(B2DPoint(0, 0), aPart.getB2DPoint(1));
        // the curves of the part stay in the clip
        CPPUNIT_ASSERT_DOUBLES_EQUAL(2.0, aPart.getB2DRange().getMaxY(), 1e-9);
    }

    void testCurvedLine()
    {
        // a curve cut by the clip stays a curve, on the same course as before
        B2DPolygon aCurve;
        aCurve.append(B2DPoint(-1, 0));
        aCurve.appendBezierSegment(B2DPoint(0, 2), B2DPoint(2, 2), B2DPoint(3, 0));
        const B2DPolyPolygon aClip(utils::createPolygonFromRect(B2DRange(0, -1, 2, 3)));

        const B2DPolyPolygon aInside(
            utils::clipPolyPolygonOnPolyPolygon(B2DPolyPolygon(aCurve), aClip, true, true));
        CPPUNIT_ASSERT_EQUAL(sal_uInt32(1), aInside.count());
        const B2DPolygon aPart(aInside.getB2DPolygon(0));
        CPPUNIT_ASSERT_EQUAL(sal_uInt32(2), aPart.count());
        CPPUNIT_ASSERT(aPart.areControlPointsUsed());
        B2DCubicBezier aSegment;
        aPart.getBezierSegment(0, aSegment);
        CPPUNIT_ASSERT_DOUBLES_EQUAL(0.0, aSegment.getStartPoint().getX(), 1e-9);
        CPPUNIT_ASSERT_DOUBLES_EQUAL(2.0, aSegment.getEndPoint().getX(), 1e-9);
        // the curve is symmetric, so the middle of the part is the middle of the curve
        B2DCubicBezier aWhole;
        aCurve.getBezierSegment(0, aWhole);
        const B2DPoint aExpected(aWhole.interpolatePoint(0.5));
        CPPUNIT_ASSERT_DOUBLES_EQUAL(aExpected.getX(), aSegment.interpolatePoint(0.5).getX(), 1e-9);
        CPPUNIT_ASSERT_DOUBLES_EQUAL(aExpected.getY(), aSegment.interpolatePoint(0.5).getY(), 1e-9);
    }

    void testLineOnClipBorder()
    {
        // a line on the border of the clip counts as inside
        const B2DPolyPolygon aLine(B2DPolygon{ { 0, 0 }, { 2, 0 } });
        const B2DPolyPolygon aSquare(utils::createPolygonFromRect(B2DRange(0, 0, 2, 2)));

        CPPUNIT_ASSERT_EQUAL(aLine, utils::clipPolyPolygonOnPolyPolygon(aLine, aSquare, true, true));
        CPPUNIT_ASSERT_EQUAL(sal_uInt32(0),
                             utils::clipPolyPolygonOnPolyPolygon(aLine, aSquare, false, true)
                                 .count());
    }

    void testLineOfNoLength()
    {
        // a line from a point to itself stays as it is where its point is kept
        const B2DPolyPolygon aCircle(utils::createPolygonFromCircle(B2DPoint(0, 0), 2));
        const B2DPolyPolygon aIn(B2DPolygon{ { 1, 0 }, { 1, 0 } });
        // in the box of the circle, but outside of it
        const B2DPolyPolygon aOut(B2DPolygon{ { 1.8, 1.8 }, { 1.8, 1.8 } });

        auto clip = [&](const B2DPolyPolygon& rLine, bool bInside)
        { return utils::clipPolyPolygonOnPolyPolygon(rLine, aCircle, bInside, true); };
        CPPUNIT_ASSERT(bool(aIn == clip(aIn, true)));
        CPPUNIT_ASSERT_EQUAL(sal_uInt32(0), clip(aIn, false).count());
        CPPUNIT_ASSERT_EQUAL(sal_uInt32(0), clip(aOut, true).count());
        CPPUNIT_ASSERT(bool(aOut == clip(aOut, false)));
    }

    void testLineNearCrossingOutlines()
    {
        // a line passing closer than the flattening to where two circle outlines cross, nearly
        // along one of them, is cut where it crosses the true curves
        const double fAngle(M_PI * 7.0 / 36.0 + 0.01);
        const B2DVector aDirection(std::cos(fAngle), std::sin(fAngle));
        const B2DVector aNormal(-aDirection.getY(), aDirection.getX());
        const B2DPoint aStart(B2DPoint(6, 8) - aNormal * 0.0012 - aDirection * 3.0);
        const B2DPoint aEnd(aStart + aDirection * 6.0);
        B2DPolyPolygon aCircles;
        aCircles.append(utils::createPolygonFromCircle(B2DPoint(0, 0), 10));
        aCircles.append(utils::createPolygonFromCircle(B2DPoint(12, 0), 10));

        const B2DPolyPolygon aOutside(utils::clipPolyPolygonOnPolyPolygon(
            B2DPolyPolygon(B2DPolygon{ aStart, aEnd }), aCircles, false, true));
        CPPUNIT_ASSERT_EQUAL(sal_uInt32(2), aOutside.count());
        // the distances along the line to the true crossings, found by bisection on the curves
        checkLine("short", aOutside.getB2DPolygon(0),
                  { aStart + aDirection * 2.9519406396, aStart + aDirection * 3.0003834588 }, 1e-7);
        checkLine("long", aOutside.getB2DPolygon(1), { aStart + aDirection * 3.5007105413, aEnd },
                  1e-7);
    }

    void testAreasCrossingAtFlatAngle()
    {
        // two circles crossing at a flat angle, their And meets them where the true curves cross
        const double fDistance(20.0 * std::cos(0.037 / 2.0));
        const B2DPolyPolygon aAnd(utils::solvePolygonOperationAnd(
            B2DPolyPolygon(utils::createPolygonFromCircle(B2DPoint(0, 0), 10)),
            B2DPolyPolygon(utils::createPolygonFromCircle(B2DPoint(fDistance, 0), 10))));
        CPPUNIT_ASSERT_EQUAL(sal_uInt32(1), aAnd.count());
        const B2DPolygon aOutline(aAnd.getB2DPolygon(0));
        // the true crossings, found by bisection on the curves
        for (const B2DPoint& rCrossing :
             { B2DPoint(9.99828879880572, 0.18501108197252),
               B2DPoint(9.99828879880572, -0.18501108197252) })
        {
            double fNearest(1.0);
            for (sal_uInt32 a = 0; a < aOutline.count(); a++)
                fNearest = std::min(fNearest,
                                    B2DVector(aOutline.getB2DPoint(a) - rCrossing).getLength());
            CPPUNIT_ASSERT_LESS(1e-9, fNearest);
        }
    }

    void testEdgeThroughLowestPointOfCircle()
    {
        // an edge of the rectangle runs through the lowest point of the circle, where its two
        // segments leave in opposite directions
        checkOperations(
            "edge through the lowest point of a circle",
            B2DPolyPolygon(utils::createPolygonFromCircle(B2DPoint(2, 6), 1.79188119365011)),
            B2DPolyPolygon(utils::createPolygonFromRect(B2DRange(2, 3, 3, 5))));
    }

    void testLineThroughAreaCorner()
    {
        // a line that only touches a corner of the area is outside of it
        const B2DPolyPolygon aLine(B2DPolygon{ { 2, 6 }, { 4, 0 } });
        B2DPolygon aTriangle{ { 2, 3 }, { 3, 3 }, { 1, 0 } };
        aTriangle.setClosed(true);

        CPPUNIT_ASSERT_EQUAL(sal_uInt32(0),
                             utils::clipPolyPolygonOnPolyPolygon(aLine, B2DPolyPolygon(aTriangle),
                                                                 true, true)
                                 .count());
        CPPUNIT_ASSERT_EQUAL(aLine, utils::clipPolyPolygonOnPolyPolygon(
                                        aLine, B2DPolyPolygon(aTriangle), false, true));
    }

    void testManyCrossingLines()
    {
        // lines that cross each other very often are clipped all the same
        B2DPolyPolygon aLines;
        for (int a = 0; a < 400; a++)
        {
            const double fOffset(-5.0 + a / 40.0);
            aLines.append(B2DPolygon{ { -20, -20 + fOffset }, { 20, 20 + fOffset } });
            aLines.append(B2DPolygon{ { -20, 20 + fOffset }, { 20, -20 + fOffset } });
        }
        const B2DPolyPolygon aInside(utils::clipPolyPolygonOnPolyPolygon(
            aLines, B2DPolyPolygon(utils::createPolygonFromCircle(B2DPoint(0, 0), 10)), true,
            true));
        CPPUNIT_ASSERT_EQUAL(sal_uInt32(800), aInside.count());
    }

    CPPUNIT_TEST_SUITE(genericclipper);
    CPPUNIT_TEST(validateOr);
    CPPUNIT_TEST(validateXor);
    CPPUNIT_TEST(validateAnd);
    CPPUNIT_TEST(validateDiff);
    CPPUNIT_TEST(testOperationsOnSharedOutlines);
    CPPUNIT_TEST(testLineThroughSquare);
    CPPUNIT_TEST(testClosedLine);
    CPPUNIT_TEST(testClosedLoopOfOneSegment);
    CPPUNIT_TEST(testCurvedLine);
    CPPUNIT_TEST(testLineOnClipBorder);
    CPPUNIT_TEST(testLineOfNoLength);
    CPPUNIT_TEST(testLineNearCrossingOutlines);
    CPPUNIT_TEST(testAreasCrossingAtFlatAngle);
    CPPUNIT_TEST(testEdgeThroughLowestPointOfCircle);
    CPPUNIT_TEST(testLineThroughAreaCorner);
    CPPUNIT_TEST(testManyCrossingLines);
    CPPUNIT_TEST_SUITE_END();
};

CPPUNIT_TEST_SUITE_REGISTRATION(basegfx2d::genericclipper);
} // namespace basegfx2d

/* vim:set shiftwidth=4 softtabstop=4 expandtab: */
