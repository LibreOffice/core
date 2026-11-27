/* -*- Mode: C++; tab-width: 4; indent-tabs-mode: nil; c-basic-offset: 4 -*- */
/*
 * This file is part of the Collabora Office project.
 *
 * This Source Code Form is subject to the terms of the Mozilla Public
 * License, v. 2.0. If a copy of the MPL was not distributed with this
 * file, You can obtain one at http://mozilla.org/MPL/2.0/.
 */

#include <test/bootstrapfixture.hxx>

#include <tools/JsonPath.hxx>
#include <tools/json_writer.hxx>
#include <vcl/builder.hxx>
#include <vcl/wrkwin.hxx>

namespace
{
class DisposedDumpTest : public test::BootstrapFixture
{
public:
    DisposedDumpTest()
        : BootstrapFixture(true, false)
    {
    }
};

CPPUNIT_TEST_FIXTURE(DisposedDumpTest, testDumpDisposedWidgets)
{
    // Given widgets of each kind that are disposed while something still holds them, as a
    // queued dialog update does when the part of the dialog that owns them goes away:
    ScopedVclPtrInstance<WorkWindow> xWindow(nullptr, WB_APP | WB_STDWORK);
    VclBuilder aBuilder(xWindow.get(), m_directories.getURLFromSrc(u"/vcl/qa/cppunit/data/"),
                        u"disposeddump.ui"_ustr, OUString(), {}, false);

    // Leaves first, so that each widget is disposed on its own before its container. The text,
    // tree and icon views scroll themselves, so their scrolled windows are not widgets of their
    // own, and the labels of the expander, the frame and the notebook page become their titles.
    const std::u16string_view aIds[]
        = { u"drawingarea",   u"textview",      u"treeview",    u"headertreeview",
            u"iconview",      u"viewportlabel", u"viewport",    u"scrolledwindow",
            u"button",        u"togglebutton",  u"checkbutton", u"radiobutton",
            u"menubutton",    u"linkbutton",    u"entry",       u"spinbutton",
            u"listbox",       u"combobox",      u"label",       u"image",
            u"separator",     u"progressbar",   u"scale",       u"calendar",
            u"expanderchild", u"expander",      u"gridlabel",   u"grid",
            u"frame",         u"page1",         u"notebook",    u"verticalnotebook",
            u"customwidget",  u"toolbar",       u"box" };

    for (const std::u16string_view& rId : aIds)
    {
        VclPtr<vcl::Window> xWidget = aBuilder.get(rId);
        CPPUNIT_ASSERT_MESSAGE(OUString(rId).toUtf8().getStr(), xWidget);
        xWidget->disposeOnce();

        // When it is dumped for the client:
        tools::JsonWriter aJsonWriter;
        xWidget->DumpAsPropertyTree(aJsonWriter);

        // Then nothing crashes. Without the fixes in place, a disposed drawing area asked its
        // implementation, which is gone, for its preferred size, and other widgets read their
        // text, size or parts that dispose had freed.
        aJsonWriter.finishAndGetAsOString();
    }
}

CPPUNIT_TEST_FIXTURE(DisposedDumpTest, testDrawingAreaPictureSizeIsInPixels)
{
    // a drawing area that draws in 1/100 mm, as the 3D preview does
    ScopedVclPtrInstance<WorkWindow> xWindow(nullptr, WB_APP | WB_STDWORK);
    VclBuilder aBuilder(xWindow.get(), m_directories.getURLFromSrc(u"/vcl/qa/cppunit/data/"),
                        u"disposeddump.ui"_ustr, OUString(), {}, false);
    VclPtr<vcl::Window> xArea = aBuilder.get(u"drawingarea");
    CPPUNIT_ASSERT(xArea);
    xArea->SetSizePixel(Size(170, 143));
    xArea->GetOutDev()->SetMapMode(MapMode(MapUnit::Map100thMM));

    tools::JsonWriter aJsonWriter;
    xArea->DumpAsPropertyTree(aJsonWriter);
    const OString aJson = aJsonWriter.finishAndGetAsOString();
    auto oJson = tools::JsonPath::parse(std::string_view(aJson.getStr(), aJson.getLength()));
    CPPUNIT_ASSERT(oJson);

    // the picture goes out in pixels, so its size is told in pixels, not in 1/100 mm
    CPPUNIT_ASSERT_EQUAL(sal_Int64(170), oJson->getInt("imagewidth").value_or(0));
    CPPUNIT_ASSERT_EQUAL(sal_Int64(143), oJson->getInt("imageheight").value_or(0));
}

CPPUNIT_TEST_FIXTURE(DisposedDumpTest, testSliderTellsItIsVertical)
{
    ScopedVclPtrInstance<WorkWindow> xWindow(nullptr, WB_APP | WB_STDWORK);
    VclBuilder aBuilder(xWindow.get(), m_directories.getURLFromSrc(u"/vcl/qa/cppunit/data/"),
                        u"disposeddump.ui"_ustr, OUString(), {}, false);
    for (const bool bVertical : { false, true })
    {
        VclPtr<vcl::Window> xSlider = aBuilder.get(bVertical ? u"verticalscale" : u"scale");
        CPPUNIT_ASSERT(xSlider);
        tools::JsonWriter aJsonWriter;
        xSlider->DumpAsPropertyTree(aJsonWriter);
        const OString aJson = aJsonWriter.finishAndGetAsOString();
        auto oJson = tools::JsonPath::parse(std::string_view(aJson.getStr(), aJson.getLength()));
        CPPUNIT_ASSERT(oJson);
        // a horizontal one leaves the field out
        CPPUNIT_ASSERT_EQUAL(bVertical, oJson->getBool("vertical").value_or(false));
    }
}
}

CPPUNIT_PLUGIN_IMPLEMENT();

/* vim:set shiftwidth=4 softtabstop=4 expandtab: */
