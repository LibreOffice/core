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

#include <sal/config.h>

#include <cppunit/TestAssert.h>
#include <cppunit/TestFixture.h>
#include <cppunit/extensions/HelperMacros.h>

#include <cpo/uno/Any.hxx>
#include <cpo/uno/TypeClass.hpp>

#include <tools/gen.hxx>

#include <svl/memberid.h>
#include <svl/rectitem.hxx>

namespace
{
class RectangleItemTest : public CppUnit::TestFixture
{
};

CPPUNIT_TEST_FIXTURE(RectangleItemTest, testMembersAreUnoLongs)
{
    // QueryValue puts each member as a UNO long, which PutValue accepts
    const SfxRectangleItem aItem(1, tools::Rectangle(Point(10, 20), Size(30, 40)));
    cpo::uno::Any aValue;

    CPPUNIT_ASSERT(aItem.QueryValue(aValue, MID_RECT_LEFT));
    CPPUNIT_ASSERT_EQUAL(cpo::uno::TypeClass_LONG, aValue.getValueTypeClass());
    SfxRectangleItem aCopy(1, tools::Rectangle(Point(1, 2), Size(3, 4)));
    CPPUNIT_ASSERT(aCopy.PutValue(aValue, MID_RECT_LEFT));

    CPPUNIT_ASSERT(aItem.QueryValue(aValue, MID_RECT_RIGHT));
    CPPUNIT_ASSERT_EQUAL(cpo::uno::TypeClass_LONG, aValue.getValueTypeClass());
    CPPUNIT_ASSERT(aCopy.PutValue(aValue, MID_RECT_RIGHT));

    CPPUNIT_ASSERT(aItem.QueryValue(aValue, MID_WIDTH));
    CPPUNIT_ASSERT_EQUAL(cpo::uno::TypeClass_LONG, aValue.getValueTypeClass());
    CPPUNIT_ASSERT(aCopy.PutValue(aValue, MID_WIDTH));

    CPPUNIT_ASSERT(aItem.QueryValue(aValue, MID_HEIGHT));
    CPPUNIT_ASSERT_EQUAL(cpo::uno::TypeClass_LONG, aValue.getValueTypeClass());
    CPPUNIT_ASSERT(aCopy.PutValue(aValue, MID_HEIGHT));

    CPPUNIT_ASSERT_EQUAL(aItem.GetValue(), aCopy.GetValue());
}
}

/* vim:set shiftwidth=4 softtabstop=4 expandtab cinoptions=b1,g0,N-s cinkeys+=0=break: */
