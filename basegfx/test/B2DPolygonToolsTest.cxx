/* -*- Mode: C++; tab-width: 4; indent-tabs-mode: nil; c-basic-offset: 4 -*- */
/*
 * This file is part of the LibreOffice project.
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

#include <basegfx/curve/b2dcubicbezier.hxx>
#include <basegfx/polygon/b2dlinegeometry.hxx>
#include <basegfx/polygon/b2dpolygon.hxx>
#include <basegfx/polygon/b2dpolypolygon.hxx>
#include <basegfx/polygon/b2dpolypolygontools.hxx>
#include <basegfx/polygon/b2dpolygontools.hxx>
#include <basegfx/range/b2drange.hxx>
#include <basegfx/vector/b2enums.hxx>
#include <com/sun/star/drawing/LineCap.hpp>

namespace basegfx
{
class b2dpolygontools : public CppUnit::TestFixture
{
public:
    // insert your test code here.
    // this is only demonstration code
    void testIsRectangle()
    {
        B2DPolygon aRect1(utils::createPolygonFromRect(B2DRange(0, 0, 1, 1)));

        B2DPolygon aRect2{ { 0, 0 }, { 1, 0 }, { 1, 0.5 }, { 1, 1 }, { 0, 1 } };
        aRect2.setClosed(true);

        B2DPolygon aNonRect1{ { 0, 0 }, { 1, 0 }, { 0.5, 1 }, { 0.5, 0 } };
        aNonRect1.setClosed(true);

        B2DPolygon aNonRect2{ { 0, 0 }, { 1, 1 }, { 1, 0 }, { 0, 1 } };
        aNonRect2.setClosed(true);

        B2DPolygon aNonRect3{ { 0, 0 }, { 1, 0 }, { 1, 1 } };
        aNonRect3.setClosed(true);

        B2DPolygon aNonRect4{ { 0, 0 }, { 1, 0 }, { 1, 1 }, { 0, 1 } };

        B2DPolygon aNonRect5{ { 0, 0 }, { 1, 0 }, { 1, 1 }, { 0, 1 } };
        aNonRect5.setControlPoints(1, B2DPoint(1, 0), B2DPoint(-11, 0));
        aNonRect5.setClosed(true);

        CPPUNIT_ASSERT_MESSAGE("checking rectangle-ness of rectangle 1",
                               utils::isRectangle(aRect1));
        CPPUNIT_ASSERT_MESSAGE("checking rectangle-ness of rectangle 2",
                               utils::isRectangle(aRect2));
        CPPUNIT_ASSERT_MESSAGE("checking non-rectangle-ness of polygon 1",
                               !utils::isRectangle(aNonRect1));
        CPPUNIT_ASSERT_MESSAGE("checking non-rectangle-ness of polygon 2",
                               !utils::isRectangle(aNonRect2));
        CPPUNIT_ASSERT_MESSAGE("checking non-rectangle-ness of polygon 3",
                               !utils::isRectangle(aNonRect3));
        CPPUNIT_ASSERT_MESSAGE("checking non-rectangle-ness of polygon 4",
                               !utils::isRectangle(aNonRect4));
        CPPUNIT_ASSERT_MESSAGE("checking non-rectangle-ness of polygon 5",
                               !utils::isRectangle(aNonRect5));
    }

    void testCreateAreaGeometryCutEdge()
    {
        // a quarter circle around (0, 0), wider than its radius: the start and end lines on the
        // inner side cut at the center, and with caps at both ends the outline loses the part
        // beyond that cut; no extremum inside, so the edge stays one piece
        B2DPolygon aEdge;
        aEdge.append(B2DPoint(10, 0));
        aEdge.appendBezierSegment(B2DPoint(10, 5.5228), B2DPoint(5.5228, 10), B2DPoint(0, 10));

        for (const css::drawing::LineCap eCap :
             { css::drawing::LineCap_SQUARE, css::drawing::LineCap_ROUND })
        {
            // a large angle and the whole edge keep the curve in one piece
            const B2DPolyPolygon aArea(
                utils::createAreaGeometry(aEdge, 12.0, B2DLineJoin::Round, eCap, M_PI, 1.0));

            CPPUNIT_ASSERT_EQUAL(sal_uInt32(1), aArea.count());
            CPPUNIT_ASSERT(utils::isInside(aArea, B2DPoint(-1, -1)));
            const B2DPolygon& rOutline(aArea.getB2DPolygon(0));
            for (sal_uInt32 a = 0; a < rOutline.count(); a++)
                CPPUNIT_ASSERT(!rOutline.getB2DPoint(a).equal(B2DPoint(0, 0)));
        }
    }

    void testSubdivideByAngleFollowsSharpTurn()
    {
        // a curve whose end legs point almost against each other while it turns sharply in
        // between; the subdivision has to follow that turn, not only the legs
        B2DPolygon aCurve;
        aCurve.append(B2DPoint(0.601, 94.411));
        aCurve.appendBezierSegment(B2DPoint(82.002, 45.900), B2DPoint(89.380, 85.610),
                                   B2DPoint(59.531, 16.046));
        const B2DPolygon aFlat(utils::adaptiveSubdivideByAngle(aCurve));

        B2DCubicBezier aBezier;
        aCurve.getBezierSegment(0, aBezier);
        const B2DRange aRange(aCurve.getB2DRange());
        const double fTolerance(0.005 * std::max(aRange.getWidth(), aRange.getHeight()));
        for (int a = 0; a <= 1000; ++a)
        {
            const B2DPoint aPoint(aBezier.interpolatePoint(a / 1000.0));
            sal_uInt32 nEdge;
            double fCut;
            CPPUNIT_ASSERT_LESSEQUAL(
                fTolerance, utils::getSmallestDistancePointToPolygon(aFlat, aPoint, nEdge, fCut));
        }
    }

    // Change the following lines only, if you add, remove or rename
    // member functions of the current class,
    // because these macros are needed by auto register mechanism.

    CPPUNIT_TEST_SUITE(b2dpolygontools);
    CPPUNIT_TEST(testIsRectangle);
    CPPUNIT_TEST(testCreateAreaGeometryCutEdge);
    CPPUNIT_TEST(testSubdivideByAngleFollowsSharpTurn);
    CPPUNIT_TEST_SUITE_END();
}; // class b2dpolygontools

} // namespace basegfx

CPPUNIT_TEST_SUITE_REGISTRATION(basegfx::b2dpolygontools);

/* vim:set shiftwidth=4 softtabstop=4 expandtab: */
