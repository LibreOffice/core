/* -*- Mode: C++; tab-width: 4; indent-tabs-mode: nil; c-basic-offset: 4; fill-column: 100 -*- */
/*
 * This file is part of the Collabora Office project.
 *
 * This Source Code Form is subject to the terms of the Mozilla Public
 * License, v. 2.0. If a copy of the MPL was not distributed with this
 * file, You can obtain one at http://mozilla.org/MPL/2.0/.
 */

#include <test/bootstrapfixture.hxx>

#include <vcl/ImageTree.hxx>
#include <vcl/bitmap.hxx>
#include <vcl/settings.hxx>
#include <vcl/svapp.hxx>

namespace
{
class ImageTreeTest : public test::BootstrapFixture
{
public:
    ImageTreeTest()
        : BootstrapFixture(true, false)
    {
    }
};

CPPUNIT_TEST_FIXTURE(ImageTreeTest, testLinkedIconRenderedOnce)
{
    // Given an icon that links.txt of the theme maps to another file, cmd/sc_linestyle:
    const OUString aTheme = Application::GetSettings().GetStyleSettings().DetermineIconTheme();
    Bitmap aFirst, aSecond, aTarget;

    // When it is loaded twice, and then under the name of the file it links to:
    CPPUNIT_ASSERT(ImageTree::get().loadImage(u"cmd/sc_xlinestyle.png"_ustr, aTheme, aFirst, true));
    CPPUNIT_ASSERT(ImageTree::get().loadImage(u"cmd/sc_xlinestyle.png"_ustr, aTheme, aSecond, true));
    CPPUNIT_ASSERT(ImageTree::get().loadImage(u"cmd/sc_linestyle.png"_ustr, aTheme, aTarget, true));

    // Then all three share the one bitmap that the first load rendered. Without the fix in place,
    // each load of the linked name rendered the icon again.
    CPPUNIT_ASSERT(aFirst.ImplGetSalBitmap());
    CPPUNIT_ASSERT_EQUAL(aFirst.ImplGetSalBitmap(), aSecond.ImplGetSalBitmap());
    CPPUNIT_ASSERT_EQUAL(aFirst.ImplGetSalBitmap(), aTarget.ImplGetSalBitmap());
}
}

CPPUNIT_PLUGIN_IMPLEMENT();

/* vim:set shiftwidth=4 softtabstop=4 expandtab: */
