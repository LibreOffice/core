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

#include "slidedecktest.hxx"

#include <algorithm>
#include <memory>
#include <set>
#include <vector>

#include <com/sun/star/awt/Point.hpp>
#include <com/sun/star/awt/Size.hpp>
#include <com/sun/star/beans/XPropertySet.hpp>
#include <com/sun/star/drawing/XDrawPages.hpp>
#include <com/sun/star/drawing/XDrawPagesSupplier.hpp>
#include <com/sun/star/drawing/XMasterPageTarget.hpp>
#include <com/sun/star/drawing/XMasterPagesSupplier.hpp>
#include <com/sun/star/drawing/XShapes.hpp>
#include <com/sun/star/frame/XStorable.hpp>
#include <com/sun/star/graphic/XGraphic.hpp>
#include <com/sun/star/lang/XMultiServiceFactory.hpp>
#include <com/sun/star/text/XText.hpp>
#include <comphelper/propertyvalue.hxx>
#include <unotools/tempfile.hxx>
#include <vcl/bitmap.hxx>
#include <vcl/graph.hxx>

#include <SlideContentHash.hxx>
#include <SlideLinkManager.hxx>
#include <drawdoc.hxx>
#include <unomodel.hxx>

using namespace css;
using namespace ::cpo;

namespace
{
/// Tests the content hash a slide reports, which says whether a copy of the slide in another
/// document still holds what the slide holds.
class SlideContentHashTest : public SlideDeckTest
{
protected:
    /// Loads a new presentation of four slides. Each slide holds one box with a text and a fill
    /// colour of its own, and the slides use two master pages in turn.
    void createDeck();
    /// Adds a box with the text rText and the fill colour nFillColor to xPage.
    void addBox(const uno::Reference<drawing::XDrawPage>& xPage, const OUString& rText,
                sal_Int32 nFillColor)
    {
        addTextBox(xPage, awt::Point(2000, 2000), awt::Size(8000, 4000), rText, nFillColor);
    }
    std::vector<OUString> getHashes();
    /// Writes every slide of the loaded presentation to a new file, the way a source writes
    /// its slides out for another document, and returns the URL of the file.
    OUString exportSlides();
    /// Saves the presentation to a new file and loads that file in its place.
    void saveAndLoad();
    /// Asserts that the hashes differ from rBefore at the slides rChanged and nowhere else.
    void assertChanged(const std::vector<OUString>& rBefore, const std::set<size_t>& rChanged);
};

void SlideContentHashTest::createDeck()
{
    newPresentation();

    uno::Reference<drawing::XDrawPages> xMasters = getMasters();
    xMasters->insertNewByIndex(0);
    for (sal_Int32 nMaster = 0; nMaster < 2; ++nMaster)
        addBox(getPage(xMasters, nMaster), "Design " + OUString::number(nMaster + 1),
               0x808080 + nMaster);

    uno::Reference<drawing::XDrawPages> xSlides = getSlides();
    while (xSlides->getCount() < 4)
        xSlides->insertNewByIndex(xSlides->getCount() - 1);
    for (sal_Int32 nSlide = 0; nSlide < 4; ++nSlide)
    {
        const uno::Reference<drawing::XDrawPage> xSlide = getPage(xSlides, nSlide);
        uno::Reference<drawing::XMasterPageTarget>(xSlide, uno::UNO_QUERY_THROW)
            ->setMasterPage(getPage(xMasters, nSlide % 2));
        addBox(xSlide, "Slide " + OUString::number(nSlide + 1), 0x102030 * (nSlide + 1));
    }
}

void SlideContentHashTest::saveAndLoad()
{
    const OUString aUrl = newFile();
    storePresentation(aUrl);
    loadPresentation(aUrl);
}

OUString SlideContentHashTest::exportSlides()
{
    const OUString aUrl = newFile();
    CPPUNIT_ASSERT(getDocument().exportPages({}, aUrl));
    return aUrl;
}

std::vector<OUString> SlideContentHashTest::getHashes()
{
    SdDrawDocument* pDoc = getDocument().GetDoc();
    std::vector<OUString> aHashes;
    for (const sd::SlideContentHash& rSlide : sd::ComputeSlideContentHashes(*pDoc))
        aHashes.push_back(rSlide.maHash);
    CPPUNIT_ASSERT_EQUAL(static_cast<size_t>(pDoc->GetSdPageCount(PageKind::Standard)),
                         aHashes.size());
    for (const OUString& rHash : aHashes)
        CPPUNIT_ASSERT_EQUAL(sal_Int32(32), rHash.getLength());
    return aHashes;
}

void SlideContentHashTest::assertChanged(const std::vector<OUString>& rBefore,
                                         const std::set<size_t>& rChanged)
{
    const std::vector<OUString> aNow = getHashes();
    CPPUNIT_ASSERT_EQUAL(rBefore.size(), aNow.size());
    for (size_t nSlide = 0; nSlide < aNow.size(); ++nSlide)
    {
        const std::string aMessage = "slide " + std::to_string(nSlide);
        if (rChanged.contains(nSlide))
            CPPUNIT_ASSERT_MESSAGE(aMessage, rBefore[nSlide] != aNow[nSlide]);
        else
            CPPUNIT_ASSERT_EQUAL_MESSAGE(aMessage, rBefore[nSlide], aNow[nSlide]);
    }
}

// Slides of different content hash differently, and a document that was saved and read again
// reports the hashes it reported before
CPPUNIT_TEST_FIXTURE(SlideContentHashTest, testHashSurvivesSaveAndLoad)
{
    // The deck is read from a file first, since a document that was never saved writes some
    // defaults another way.
    createDeck();
    saveAndLoad();
    const std::vector<OUString> aHashes = getHashes();
    CPPUNIT_ASSERT_EQUAL(static_cast<size_t>(4),
                         std::set<OUString>(aHashes.begin(), aHashes.end()).size());

    saveAndLoad();
    assertChanged(aHashes, {});
}

// A presentation of a format that keeps no slide identifiers is read again, and each slide
// reports the hash it reported before
CPPUNIT_TEST_FIXTURE(SlideContentHashTest, testHashSurvivesReadingPptxAgain)
{
    const OUString aUrl
        = m_directories.getURLFromSrc(u"/sd/qa/unit/data/pptx/", u"slide-section-test.pptx");
    loadPresentation(aUrl);
    const std::vector<OUString> aHashes = getHashes();
    CPPUNIT_ASSERT(aHashes.size() > 1);

    loadPresentation(aUrl);
    assertChanged(aHashes, {});
}

// A changed text changes the hash of its slide alone
CPPUNIT_TEST_FIXTURE(SlideContentHashTest, testTextChangeChangesOneSlide)
{
    createDeck();
    const std::vector<OUString> aHashes = getHashes();

    setBoxText(getPage(getSlides(), 2), u"Slide 3, revised"_ustr);
    assertChanged(aHashes, { 2 });
}

// A shape with a look of its own on one slide leaves the later slides as they are. Its style
// takes a generated name before the styles of the later slides, which moves their names on.
CPPUNIT_TEST_FIXTURE(SlideContentHashTest, testNewStyleOnEarlierSlideLeavesLaterSlides)
{
    createDeck();
    const std::vector<OUString> aHashes = getHashes();

    addBox(getPage(getSlides(), 0), u"A new box"_ustr, 0xABCDEF);
    assertChanged(aHashes, { 0 });
}

// A slide keeps its hash when it moves to another position and when it is given another name
CPPUNIT_TEST_FIXTURE(SlideContentHashTest, testPositionAndNameLeaveHash)
{
    createDeck();
    const std::vector<OUString> aHashes = getHashes();

    uno::Reference<container::XNamed>(getSlides()->getByIndex(3), uno::UNO_QUERY_THROW)
        ->setName(u"Closing"_ustr);
    assertChanged(aHashes, {});

    // The first slide goes, which moves every other slide one position up.
    uno::Reference<drawing::XDrawPages> xSlides = getSlides();
    xSlides->remove(getPage(xSlides, 0));
    const std::vector<OUString> aMoved = getHashes();
    CPPUNIT_ASSERT_EQUAL(static_cast<size_t>(3), aMoved.size());
    for (size_t nSlide = 0; nSlide < aMoved.size(); ++nSlide)
        CPPUNIT_ASSERT_EQUAL_MESSAGE("slide " + std::to_string(nSlide), aHashes[nSlide + 1],
                                     aMoved[nSlide]);
}

// A changed master page changes the hash of every slide that uses it, and of no other slide
CPPUNIT_TEST_FIXTURE(SlideContentHashTest, testMasterPageChangeChangesItsSlides)
{
    createDeck();
    const std::vector<OUString> aHashes = getHashes();

    setBoxText(getPage(getMasters(), 1), u"Design 2, revised"_ustr);
    assertChanged(aHashes, { 1, 3 });
}

// An image counts by its content: another image in its place changes the hash of its slide
CPPUNIT_TEST_FIXTURE(SlideContentHashTest, testImageChangeChangesOneSlide)
{
    createDeck();
    uno::Reference<drawing::XShape> xImage(
        uno::Reference<lang::XMultiServiceFactory>(mxComponent, uno::UNO_QUERY_THROW)
            ->createInstance(u"com.sun.star.drawing.GraphicObjectShape"_ustr),
        uno::UNO_QUERY_THROW);
    uno::Reference<drawing::XShapes>(getPage(getSlides(), 1), uno::UNO_QUERY_THROW)->add(xImage);
    xImage->setSize(awt::Size(4000, 3000));

    const auto setImageColor = [&xImage](const Color& rColor)
    {
        Bitmap aBitmap(Size(16, 16), vcl::PixelFormat::N24_BPP);
        aBitmap.Erase(rColor);
        uno::Reference<beans::XPropertySet>(xImage, uno::UNO_QUERY_THROW)
            ->setPropertyValue(u"Graphic"_ustr, uno::Any(Graphic(aBitmap).GetXGraphic()));
    };
    setImageColor(COL_RED);
    const std::vector<OUString> aHashes = getHashes();

    setImageColor(COL_BLUE);
    assertChanged(aHashes, { 1 });
}

// An update of linked slides replaces the slide whose source slide changed and leaves every
// other slide the page it is
CPPUNIT_TEST_FIXTURE(SlideContentHashTest, testRefreshLeavesUnchangedSlides)
{
    // The source writes its four slides out, has the text of its third slide changed, and writes
    // its slides out again.
    createDeck();
    const OUString aFirstUrl = exportSlides();
    setBoxText(getPage(getSlides(), 2), u"Slide 3, revised"_ustr);
    const OUString aChangedUrl = exportSlides();

    // Another presentation links the four slides after the one slide of its own.
    newPresentation();
    CPPUNIT_ASSERT(getDocument().insertPagesFromFile(
        aFirstUrl, "{\"link\":true,\"source\":\"Source.odp\","
                   "\"lastModifiedTime\":\"2026-11-01T09:00:00Z\"}"_ostr));
    const std::vector<OUString> aIds = getSlideIds();
    CPPUNIT_ASSERT_EQUAL(static_cast<size_t>(5), aIds.size());
    sd::SlideLinkManager& rLinks = getDocument().GetDoc()->GetSlideLinkManager();
    for (size_t nSlide = 1; nSlide < aIds.size(); ++nSlide)
    {
        const sd::SlideLinkRecord* pLink = rLinks.Find(sd::SlideLinkKind::Slide, aIds[nSlide]);
        CPPUNIT_ASSERT(pLink);
        CPPUNIT_ASSERT_EQUAL(sal_Int32(32), pLink->maSourceHash.getLength());
    }

    // The update reads every slide of the source and replaces the one that changed. A replaced
    // slide is a page of its own, so it alone holds a new identifier.
    CPPUNIT_ASSERT_EQUAL(sal_Int32(1),
                         getDocument().refreshSlideLinks(u"Source.odp"_ustr, aChangedUrl,
                                                         u"2026-11-02T09:00:00Z"_ustr));
    const std::vector<OUString> aRefreshedIds = getSlideIds();
    CPPUNIT_ASSERT_EQUAL(aIds.size(), aRefreshedIds.size());
    for (size_t nSlide = 0; nSlide < aIds.size(); ++nSlide)
    {
        const std::string aMessage = "slide " + std::to_string(nSlide);
        if (nSlide == 3)
            CPPUNIT_ASSERT_MESSAGE(aMessage, aIds[nSlide] != aRefreshedIds[nSlide]);
        else
            CPPUNIT_ASSERT_EQUAL_MESSAGE(aMessage, aIds[nSlide], aRefreshedIds[nSlide]);
    }

    // Every link records the time of this read, the ones that were left as well, so that none
    // of them counts as out of date.
    for (size_t nSlide = 1; nSlide < aRefreshedIds.size(); ++nSlide)
    {
        const sd::SlideLinkRecord* pLink
            = rLinks.Find(sd::SlideLinkKind::Slide, aRefreshedIds[nSlide]);
        CPPUNIT_ASSERT(pLink);
        CPPUNIT_ASSERT_EQUAL(u"2026-11-02T09:00:00Z"_ustr, pLink->maLastModifiedTime);
    }

    // The links keep the hashes when the document is saved and read again, so an update from
    // the same slides replaces nothing.
    saveAndLoad();
    CPPUNIT_ASSERT_EQUAL(sal_Int32(0),
                         getDocument().refreshSlideLinks(u"Source.odp"_ustr, aChangedUrl,
                                                         u"2026-11-03T09:00:00Z"_ustr));
    CPPUNIT_ASSERT(std::ranges::equal(aRefreshedIds, getSlideIds()));
}
}

CPPUNIT_PLUGIN_IMPLEMENT();

/* vim:set shiftwidth=4 softtabstop=4 expandtab cinoptions=b1,g0,N-s cinkeys+=0=break: */
