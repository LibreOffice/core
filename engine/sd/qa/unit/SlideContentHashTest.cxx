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
#include <functional>
#include <memory>
#include <set>
#include <sstream>
#include <vector>

#include <boost/property_tree/json_parser.hpp>
#include <com/sun/star/awt/FontWeight.hpp>
#include <com/sun/star/awt/Point.hpp>
#include <com/sun/star/awt/Size.hpp>
#include <com/sun/star/beans/XPropertySet.hpp>
#include <com/sun/star/beans/XPropertyState.hpp>
#include <com/sun/star/container/XNameAccess.hpp>
#include <com/sun/star/container/XNamed.hpp>
#include <com/sun/star/drawing/XDrawPageDuplicator.hpp>
#include <com/sun/star/drawing/FillStyle.hpp>
#include <com/sun/star/drawing/XDrawPages.hpp>
#include <com/sun/star/drawing/XDrawPagesSupplier.hpp>
#include <com/sun/star/drawing/XMasterPageTarget.hpp>
#include <com/sun/star/drawing/XMasterPagesSupplier.hpp>
#include <com/sun/star/drawing/XShapes.hpp>
#include <com/sun/star/frame/XStorable.hpp>
#include <com/sun/star/graphic/XGraphic.hpp>
#include <com/sun/star/lang/IllegalArgumentException.hpp>
#include <com/sun/star/lang/XMultiServiceFactory.hpp>
#include <com/sun/star/office/XAnnotation.hpp>
#include <com/sun/star/office/XAnnotationAccess.hpp>
#include <com/sun/star/presentation/XPresentationPage.hpp>
#include <com/sun/star/style/XStyleFamiliesSupplier.hpp>
#include <com/sun/star/table/XTable.hpp>
#include <com/sun/star/table/XTableColumns.hpp>
#include <com/sun/star/text/ControlCharacter.hpp>
#include <com/sun/star/text/XText.hpp>
#include <com/sun/star/text/XTextColumns.hpp>
#include <com/sun/star/text/XTextCursor.hpp>
#include <comphelper/processfactory.hxx>
#include <comphelper/propertyvalue.hxx>
#include <comphelper/scopeguard.hxx>
#include <sfx2/kit/ParsedCommand.hxx>
#include <sfx2/kit/helper.hxx>
#include <sfx2/viewsh.hxx>
#include <svl/undo.hxx>
#include <tools/json_writer.hxx>
#include <unotools/tempfile.hxx>
#include <vcl/bitmap.hxx>
#include <vcl/graph.hxx>

#include <DrawDocShell.hxx>
#include <SlideContentHash.hxx>
#include <SlideLinkManager.hxx>
#include <View.hxx>
#include <ViewShell.hxx>
#include <drawdoc.hxx>
#include <unomodel.hxx>

using namespace css;
using namespace ::cpo;

namespace
{
/// A text of the shape of a content hash that the content of no slide gives.
constexpr OUString gGivenHash
    = u"0123456789abcdef0123456789abcdef0123456789abcdef0123456789abcdef"_ustr;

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
    /// Adds a table of two columns that stands in a placeholder to xPage.
    uno::Reference<table::XTable>
    addPlaceholderTable(const uno::Reference<drawing::XDrawPage>& xPage)
    {
        uno::Reference<drawing::XShape> xTableShape(
            uno::Reference<lang::XMultiServiceFactory>(mxComponent, uno::UNO_QUERY_THROW)
                ->createInstance(u"com.sun.star.presentation.TableShape"_ustr),
            uno::UNO_QUERY_THROW);
        uno::Reference<drawing::XShapes>(xPage, uno::UNO_QUERY_THROW)->add(xTableShape);
        uno::Reference<table::XTable> xTable;
        uno::Reference<beans::XPropertySet>(xTableShape, uno::UNO_QUERY_THROW)
            ->getPropertyValue(u"Model"_ustr)
            >>= xTable;
        CPPUNIT_ASSERT(xTable.is());
        xTable->getColumns()->insertByIndex(1, 1);
        return xTable;
    }
    /// The content hash of each slide as it is now.
    std::vector<OUString> getHashes();
    /// The content hash that each slide holds.
    std::vector<OUString> getHeldHashes();
    /// Saves the loaded presentation, then writes its slides rPages to a new file, the way a
    /// source writes its slides out for another document, and returns the URL of the file. No
    /// page stands for every slide.
    OUString exportSlides(const std::vector<sal_Int32>& rPages = {});
    /// Saves the presentation to a new file and loads that file in its place.
    void saveAndLoad();
    /// Asserts that the hashes differ from rBefore at the slides rChanged and nowhere else.
    void assertChanged(const std::vector<OUString>& rBefore, const std::set<size_t>& rChanged);
    /// Asserts that the hashes differ from rBefore in the part for the master page at the slides
    /// rChanged and nowhere else, and that the part for the slide differs at no slide.
    void assertDesignChanged(const std::vector<OUString>& rBefore,
                             const std::set<size_t>& rChanged);
    /// Sets the character colour of the style rStyle of the master page nMaster to nColor.
    void setMasterStyleColor(sal_Int32 nMaster, const OUString& rStyle, sal_Int32 nColor);
    /// Gives the master page nMaster a background of the solid colour nColor.
    void setMasterBackground(sal_Int32 nMaster, sal_Int32 nColor);
    /// The fill colour of the background of the master page the slide nSlide uses, or -1.
    sal_Int32 getBackground(sal_Int32 nSlide);
    /// The name of the master page the slide nSlide uses.
    OUString getMasterName(sal_Int32 nSlide);
    /// Loads a new presentation and links every slide of the file rUrl to Source.odp.
    void linkSlides(const OUString& rUrl);
    /// Runs rEdit in an undo step, as an edit of somebody's is recorded.
    void editInUndoStep(const std::function<void()>& rEdit);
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

OUString SlideContentHashTest::exportSlides(const std::vector<sal_Int32>& rPages)
{
    // A slide holds the hash of what it held when the presentation was last written.
    storePresentation(newFile());
    const OUString aUrl = newFile();
    CPPUNIT_ASSERT(getDocument().exportPages(rPages, aUrl));
    return aUrl;
}

std::vector<OUString> SlideContentHashTest::getHeldHashes()
{
    std::vector<OUString> aHashes;
    uno::Reference<drawing::XDrawPages> xSlides = getSlides();
    for (sal_Int32 nSlide = 0; nSlide < xSlides->getCount(); ++nSlide)
    {
        OUString aHash;
        uno::Reference<beans::XPropertySet>(getPage(xSlides, nSlide), uno::UNO_QUERY_THROW)
            ->getPropertyValue(u"ContentHash"_ustr)
            >>= aHash;
        aHashes.push_back(aHash);
    }
    return aHashes;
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
        CPPUNIT_ASSERT_EQUAL(sal_Int32(64), rHash.getLength());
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

void SlideContentHashTest::assertDesignChanged(const std::vector<OUString>& rBefore,
                                               const std::set<size_t>& rChanged)
{
    assertChanged(rBefore, rChanged);
    const std::vector<OUString> aNow = getHashes();
    for (size_t nSlide = 0; nSlide < aNow.size(); ++nSlide)
        CPPUNIT_ASSERT_EQUAL_MESSAGE("slide " + std::to_string(nSlide),
                                     OUString(sd::GetOwnContentHash(rBefore[nSlide])),
                                     OUString(sd::GetOwnContentHash(aNow[nSlide])));
}

void SlideContentHashTest::setMasterStyleColor(sal_Int32 nMaster, const OUString& rStyle,
                                               sal_Int32 nColor)
{
    const OUString aMasterName
        = uno::Reference<container::XNamed>(getPage(getMasters(), nMaster), uno::UNO_QUERY_THROW)
              ->getName();
    uno::Reference<container::XNameAccess> xStyles(
        uno::Reference<style::XStyleFamiliesSupplier>(mxComponent, uno::UNO_QUERY_THROW)
            ->getStyleFamilies()
            ->getByName(aMasterName),
        uno::UNO_QUERY_THROW);
    uno::Reference<beans::XPropertySet>(xStyles->getByName(rStyle), uno::UNO_QUERY_THROW)
        ->setPropertyValue(u"CharColor"_ustr, uno::Any(nColor));
}

void SlideContentHashTest::setMasterBackground(sal_Int32 nMaster, sal_Int32 nColor)
{
    uno::Reference<beans::XPropertySet> xBackground(
        uno::Reference<lang::XMultiServiceFactory>(mxComponent, uno::UNO_QUERY_THROW)
            ->createInstance(u"com.sun.star.drawing.Background"_ustr),
        uno::UNO_QUERY_THROW);
    xBackground->setPropertyValue(u"FillStyle"_ustr, uno::Any(drawing::FillStyle_SOLID));
    xBackground->setPropertyValue(u"FillColor"_ustr, uno::Any(nColor));
    uno::Reference<beans::XPropertySet>(getPage(getMasters(), nMaster), uno::UNO_QUERY_THROW)
        ->setPropertyValue(u"Background"_ustr, uno::Any(xBackground));
}

sal_Int32 SlideContentHashTest::getBackground(sal_Int32 nSlide)
{
    uno::Reference<drawing::XMasterPageTarget> xTarget(getPage(getSlides(), nSlide),
                                                       uno::UNO_QUERY_THROW);
    uno::Reference<beans::XPropertySet> xMaster(xTarget->getMasterPage(), uno::UNO_QUERY_THROW);
    uno::Reference<beans::XPropertySet> xBackground;
    xMaster->getPropertyValue(u"Background"_ustr) >>= xBackground;
    sal_Int32 nColor = -1;
    if (xBackground.is())
        xBackground->getPropertyValue(u"FillColor"_ustr) >>= nColor;
    return nColor;
}

void SlideContentHashTest::linkSlides(const OUString& rUrl)
{
    newPresentation();
    CPPUNIT_ASSERT(getDocument().insertPagesFromFile(
        rUrl, "{\"link\":true,\"source\":\"Source.odp\","
              "\"lastModifiedTime\":\"2026-11-01T09:00:00Z\"}"_ostr));
}

void SlideContentHashTest::editInUndoStep(const std::function<void()>& rEdit)
{
    SfxUndoManager* pUndoManager = getDocument().GetDocShell()->GetUndoManager();
    pUndoManager->EnterListAction(u"Edit"_ustr, OUString(), 0, ViewShellId(-1));
    rEdit();
    pUndoManager->LeaveListAction();
}

OUString SlideContentHashTest::getMasterName(sal_Int32 nSlide)
{
    uno::Reference<drawing::XMasterPageTarget> xTarget(getPage(getSlides(), nSlide),
                                                       uno::UNO_QUERY_THROW);
    return uno::Reference<container::XNamed>(xTarget->getMasterPage(), uno::UNO_QUERY_THROW)
        ->getName();
}

// Slides of different content hash differently, and a document that was saved and read again
// reports the hashes it reported before
CPPUNIT_TEST_FIXTURE(SlideContentHashTest, testHashSurvivesSaveAndLoad)
{
    // The deck is read from a file twice first. A document that was never saved writes some
    // defaults another way, and a master page that was made with no placeholders gets them at
    // the first read and their size at the second.
    createDeck();
    saveAndLoad();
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

// The notes of a slide are part of what the slide holds: a changed note changes the hash of its
// slide alone
CPPUNIT_TEST_FIXTURE(SlideContentHashTest, testNotesChangeChangesOneSlide)
{
    createDeck();
    const std::vector<OUString> aHashes = getHashes();

    uno::Reference<presentation::XPresentationPage> xSlide(getPage(getSlides(), 1),
                                                           uno::UNO_QUERY_THROW);
    uno::Reference<text::XText>(
        findLastShape(xSlide->getNotesPage(), u"com.sun.star.presentation.NotesShape"),
        uno::UNO_QUERY_THROW)
        ->setString(u"A note for the presenter"_ustr);
    assertChanged(aHashes, { 1 });
}

// A copy of a slide takes no comment along, so a comment leaves the hash of its slide as it is
CPPUNIT_TEST_FIXTURE(SlideContentHashTest, testCommentLeavesHash)
{
    createDeck();
    const std::vector<OUString> aHashes = getHashes();

    uno::Reference<office::XAnnotationAccess> xComments(getPage(getSlides(), 0),
                                                        uno::UNO_QUERY_THROW);
    uno::Reference<office::XAnnotation> xComment = xComments->createAndInsertAnnotation();
    xComment->getTextRange()->setString(u"A comment"_ustr);
    assertChanged(aHashes, {});
}

// The columns a text is set in are part of what the slide holds
CPPUNIT_TEST_FIXTURE(SlideContentHashTest, testTextColumnsChangeChangesOneSlide)
{
    createDeck();
    const std::vector<OUString> aHashes = getHashes();

    uno::Reference<text::XTextColumns> xColumns(
        comphelper::getProcessServiceFactory()->createInstance(
            u"com.sun.star.text.TextColumns"_ustr),
        uno::UNO_QUERY_THROW);
    xColumns->setColumnCount(2);
    uno::Reference<beans::XPropertySet>(
        findLastShape(getPage(getSlides(), 2), u"com.sun.star.drawing.RectangleShape"),
        uno::UNO_QUERY_THROW)
        ->setPropertyValue(u"TextColumns"_ustr, uno::Any(xColumns));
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

// A changed master page changes the part for the master page in the hash of every slide that
// uses it, and of no other slide
CPPUNIT_TEST_FIXTURE(SlideContentHashTest, testMasterPageChangeChangesItsSlides)
{
    createDeck();
    const std::vector<OUString> aHashes = getHashes();

    setBoxText(getPage(getMasters(), 1), u"Design 2, revised"_ustr);
    assertDesignChanged(aHashes, { 1, 3 });
}

// A changed style of a master page that a placeholder of a slide uses changes the part for the
// master page in the hash of that slide, and leaves the part for the slide
CPPUNIT_TEST_FIXTURE(SlideContentHashTest, testMasterPageStyleOfPlaceholderLeavesSlidePart)
{
    // The third slide gets a title placeholder with a text, which takes the title style of the
    // first master page.
    createDeck();
    uno::Reference<beans::XPropertySet>(getPage(getSlides(), 2), uno::UNO_QUERY_THROW)
        ->setPropertyValue(u"Layout"_ustr, uno::Any(sal_Int16(19)));
    uno::Reference<text::XText>(
        findLastShape(getPage(getSlides(), 2), u"com.sun.star.presentation.TitleTextShape"),
        uno::UNO_QUERY_THROW)
        ->setString(u"Title"_ustr);
    const std::vector<OUString> aHashes = getHashes();

    setMasterStyleColor(0, u"title"_ustr, 0x654321);
    assertDesignChanged(aHashes, { 0, 2 });
}

// A shape that takes a style of another master page than the one its slide uses counts the
// values of that style in the part for the slide
CPPUNIT_TEST_FIXTURE(SlideContentHashTest, testStyleOfOtherMasterPageCountsInSlidePart)
{
    // The first slide was given the first master page through the API, and its placeholders
    // still take the styles of the second master page, which it used before.
    createDeck();
    const std::vector<OUString> aHashes = getHashes();

    setMasterStyleColor(1, u"title"_ustr, 0x654321);
    const std::vector<OUString> aNow = getHashes();
    CPPUNIT_ASSERT(sd::GetOwnContentHash(aHashes[0]) != sd::GetOwnContentHash(aNow[0]));
    CPPUNIT_ASSERT_EQUAL(OUString(sd::GetDesignHash(aHashes[0])),
                         OUString(sd::GetDesignHash(aNow[0])));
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

// A slide holds the hash of what it held when the presentation was last read or written, and
// an edit leaves that hash until the next write
CPPUNIT_TEST_FIXTURE(SlideContentHashTest, testSlideHoldsHashOfLastWrite)
{
    createDeck();
    storePresentation(newFile());
    const std::vector<OUString> aHashes = getHashes();
    CPPUNIT_ASSERT(std::ranges::equal(aHashes, getHeldHashes()));

    setBoxText(getPage(getSlides(), 2), u"Slide 3, revised"_ustr);
    CPPUNIT_ASSERT(std::ranges::equal(aHashes, getHeldHashes()));
    assertChanged(aHashes, { 2 });

    storePresentation(newFile());
    const std::vector<OUString> aWritten = getHeldHashes();
    CPPUNIT_ASSERT(std::ranges::equal(getHashes(), aWritten));

    // The file holds the hashes, and a read takes them from it.
    saveAndLoad();
    CPPUNIT_ASSERT(std::ranges::equal(aWritten, getHeldHashes()));
}

// A presentation that this program wrote is read with the hashes its file holds
CPPUNIT_TEST_FIXTURE(SlideContentHashTest, testFileOfThisProgramKeepsItsHashes)
{
    // The slides written out of a presentation hold the hashes that its slides hold. The first
    // slide holds a hash that no content gives, so that a hash made anew would show.
    createDeck();
    uno::Reference<beans::XPropertySet>(getPage(getSlides(), 0), uno::UNO_QUERY_THROW)
        ->setPropertyValue(u"ContentHash"_ustr, uno::Any(gGivenHash));
    const OUString aUrl = newFile();
    CPPUNIT_ASSERT(getDocument().exportPages({}, aUrl));
    const std::vector<OUString> aSourceHashes = getHeldHashes();
    CPPUNIT_ASSERT_EQUAL(gGivenHash, aSourceHashes[0]);
    for (const OUString& rHash : aSourceHashes)
        CPPUNIT_ASSERT_EQUAL(sal_Int32(64), rHash.getLength());

    loadPresentation(aUrl);
    CPPUNIT_ASSERT(std::ranges::equal(aSourceHashes, getHeldHashes()));
}

// A presentation that another program wrote last is read without the hashes its file holds,
// since that program may have changed a slide and left its hash. A slide gets a new hash when
// its hash is first asked for
CPPUNIT_TEST_FIXTURE(SlideContentHashTest, testFileOfOtherProgramGetsNewHashes)
{
    loadPresentation(m_directories.getURLFromSrc(u"/sd/qa/unit/data/",
                                                 u"slide-content-hash-other-generator.fodp"));
    const std::vector<OUString> aRead = getHeldHashes();
    CPPUNIT_ASSERT_EQUAL(static_cast<size_t>(1), aRead.size());
    CPPUNIT_ASSERT_EQUAL(OUString(), aRead[0]);

    const std::vector<sd::SlideContentHash> aAsked
        = sd::GetSlideContentHashes(*getDocument().GetDoc());
    CPPUNIT_ASSERT_EQUAL(static_cast<size_t>(1), aAsked.size());
    CPPUNIT_ASSERT(aAsked[0].maHash != gGivenHash);
    CPPUNIT_ASSERT_EQUAL(sal_Int32(64), aAsked[0].maHash.getLength());
    CPPUNIT_ASSERT(std::ranges::equal(getHashes(), getHeldHashes()));
}

// A text that is no content hash is not taken as the hash of a slide
CPPUNIT_TEST_FIXTURE(SlideContentHashTest, testSlideTakesOnlyAContentHash)
{
    createDeck();
    uno::Reference<beans::XPropertySet> xSlide(getPage(getSlides(), 0), uno::UNO_QUERY_THROW);
    CPPUNIT_ASSERT_THROW(xSlide->setPropertyValue(u"ContentHash"_ustr, uno::Any(u"changed"_ustr)),
                         lang::IllegalArgumentException);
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
        CPPUNIT_ASSERT_EQUAL(sal_Int32(64), pLink->maSourceHash.getLength());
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

// An update that keeps the units reads a linked presentation from a file that holds the one
// source slide that changed: that slide is replaced, and the presentation and its other slides
// stay as they are
CPPUNIT_TEST_FIXTURE(SlideContentHashTest, testRefreshKeepsPresentation)
{
    // The source writes its four slides out, has the text of its third slide changed, and writes
    // that slide alone out.
    createDeck();
    const OUString aFirstUrl = exportSlides();
    setBoxText(getPage(getSlides(), 2), u"Slide 3, revised"_ustr);
    const OUString aChangedUrl = exportSlides({ 2 });

    // Another presentation links the whole source after the one slide of its own.
    newPresentation();
    CPPUNIT_ASSERT(getDocument().insertPagesFromFile(
        aFirstUrl, "{\"link\":true,\"as\":\"presentation\",\"source\":\"Source.odp\","
                   "\"sourceName\":\"Source.odp\","
                   "\"lastModifiedTime\":\"2026-11-01T09:00:00Z\"}"_ostr));
    const std::vector<OUString> aIds = getSlideIds();
    CPPUNIT_ASSERT_EQUAL(static_cast<size_t>(5), aIds.size());
    sd::SlideLinkManager& rLinks = getDocument().GetDoc()->GetSlideLinkManager();
    OUString aPresentationId;
    for (const sd::SlideLinkRecord& rLink : rLinks.GetLinks())
    {
        if (rLink.meKind == sd::SlideLinkKind::Presentation)
            aPresentationId = rLink.maId;
    }
    CPPUNIT_ASSERT(!aPresentationId.isEmpty());

    CPPUNIT_ASSERT_EQUAL(sal_Int32(1), getDocument().refreshSlideLink(
                                           u"presentation"_ustr, aPresentationId,
                                           u"Source.odp"_ustr, aChangedUrl,
                                           u"2026-11-02T09:00:00Z"_ustr, OUString(), nullptr,
                                           /*bKeepUnits=*/true));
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

    // The presentation is still linked, and spans the slide that was read in place of the old
    // one.
    const sd::SlideLinkRecord* pPresentation
        = rLinks.Find(sd::SlideLinkKind::Presentation, aPresentationId);
    CPPUNIT_ASSERT(pPresentation);
    CPPUNIT_ASSERT(std::equal(aRefreshedIds.begin() + 1, aRefreshedIds.end(),
                              pPresentation->maSlides.begin(), pPresentation->maSlides.end()));

    // The same file read for every link of the source finds every slide up to date.
    CPPUNIT_ASSERT_EQUAL(sal_Int32(0), getDocument().refreshSlideLinks(
                                           u"Source.odp"_ustr, aChangedUrl,
                                           u"2026-11-03T09:00:00Z"_ustr, nullptr,
                                           /*bKeepUnits=*/true));
    CPPUNIT_ASSERT(std::ranges::equal(aRefreshedIds, getSlideIds()));
}

// A linked presentation whose source gained a slide, lost one and had one changed keeps every
// slide that did not change, in the order the source has them now
CPPUNIT_TEST_FIXTURE(SlideContentHashTest, testRefreshPresentationKeepsUnchangedSlides)
{
    // The source writes its four slides out. Then its second slide goes, its third one gets a
    // new text and a copy of itself after it, and the source writes every slide out again.
    createDeck();
    const OUString aFirstUrl = exportSlides();
    uno::Reference<drawing::XDrawPages> xSlides = getSlides();
    xSlides->remove(getPage(xSlides, 1));
    setBoxText(getPage(xSlides, 1), u"Slide 3, revised"_ustr);
    uno::Reference<drawing::XDrawPageDuplicator>(mxComponent, uno::UNO_QUERY_THROW)
        ->duplicate(getPage(xSlides, 1));
    const OUString aChangedUrl = exportSlides();

    newPresentation();
    CPPUNIT_ASSERT(getDocument().insertPagesFromFile(
        aFirstUrl, "{\"link\":true,\"as\":\"presentation\",\"source\":\"Source.odp\","
                   "\"sourceName\":\"Source.odp\","
                   "\"lastModifiedTime\":\"2026-11-01T09:00:00Z\"}"_ostr));
    const std::vector<OUString> aIds = getSlideIds();
    CPPUNIT_ASSERT_EQUAL(static_cast<size_t>(5), aIds.size());
    sd::SlideLinkManager& rLinks = getDocument().GetDoc()->GetSlideLinkManager();
    OUString aPresentationId;
    for (const sd::SlideLinkRecord& rLink : rLinks.GetLinks())
    {
        if (rLink.meKind == sd::SlideLinkKind::Presentation)
            aPresentationId = rLink.maId;
    }

    // The changed slide and the new one are read. The first and the last slide of the source
    // did not change, so they stay the pages they are, around the two that were read.
    CPPUNIT_ASSERT_EQUAL(sal_Int32(2), getDocument().refreshSlideLink(
                                           u"presentation"_ustr, aPresentationId,
                                           u"Source.odp"_ustr, aChangedUrl,
                                           u"2026-11-02T09:00:00Z"_ustr, OUString()));
    const std::vector<OUString> aRefreshedIds = getSlideIds();
    CPPUNIT_ASSERT_EQUAL(static_cast<size_t>(5), aRefreshedIds.size());
    CPPUNIT_ASSERT_EQUAL(aIds[0], aRefreshedIds[0]);
    CPPUNIT_ASSERT_EQUAL(aIds[1], aRefreshedIds[1]);
    CPPUNIT_ASSERT_EQUAL(aIds[4], aRefreshedIds[4]);
    for (size_t nSlide = 2; nSlide < 4; ++nSlide)
        CPPUNIT_ASSERT_EQUAL(std::ptrdiff_t(0), std::ranges::count(aIds, aRefreshedIds[nSlide]));

    // The presentation is still linked, over the slides it holds now, each linked on its own.
    const sd::SlideLinkRecord* pPresentation
        = rLinks.Find(sd::SlideLinkKind::Presentation, aPresentationId);
    CPPUNIT_ASSERT(pPresentation);
    CPPUNIT_ASSERT(std::equal(aRefreshedIds.begin() + 1, aRefreshedIds.end(),
                              pPresentation->maSlides.begin(), pPresentation->maSlides.end()));
    for (size_t nSlide = 1; nSlide < aRefreshedIds.size(); ++nSlide)
        CPPUNIT_ASSERT(rLinks.Find(sd::SlideLinkKind::Slide, aRefreshedIds[nSlide]));

    // The same file read again finds nothing to read.
    CPPUNIT_ASSERT_EQUAL(sal_Int32(0), getDocument().refreshSlideLink(
                                           u"presentation"_ustr, aPresentationId,
                                           u"Source.odp"_ustr, aChangedUrl,
                                           u"2026-11-03T09:00:00Z"_ustr, OUString()));
    CPPUNIT_ASSERT(std::ranges::equal(aRefreshedIds, getSlideIds()));
}

// A linked slide whose source slide the file leaves out stays as it is when another slide of
// the file has taken the name its source slide had
CPPUNIT_TEST_FIXTURE(SlideContentHashTest, testRefreshFollowsIdentifierNotName)
{
    const auto setName = [this](sal_Int32 nSlide, const OUString& rName)
    {
        uno::Reference<container::XNamed>(getPage(getSlides(), nSlide), uno::UNO_QUERY_THROW)
            ->setName(rName);
    };

    // The second slide of the source is named. Once the slides are written out, it gets another
    // name, the third slide takes the name it had and a new text, and the third slide alone is
    // written out.
    createDeck();
    setName(1, u"Title"_ustr);
    const OUString aFirstUrl = exportSlides();
    setName(1, u"Agenda"_ustr);
    setName(2, u"Title"_ustr);
    setBoxText(getPage(getSlides(), 2), u"Slide 3, revised"_ustr);
    const OUString aChangedUrl = exportSlides({ 2 });

    newPresentation();
    CPPUNIT_ASSERT(getDocument().insertPagesFromFile(
        aFirstUrl, "{\"link\":true,\"source\":\"Source.odp\","
                   "\"lastModifiedTime\":\"2026-11-01T09:00:00Z\"}"_ostr));
    const std::vector<OUString> aIds = getSlideIds();

    // The link of the second slide finds no slide of its identifier in the file, and the slide
    // named as its source slide was is another slide.
    CPPUNIT_ASSERT_EQUAL(sal_Int32(1),
                         getDocument().refreshSlideLinks(u"Source.odp"_ustr, aChangedUrl,
                                                         u"2026-11-02T09:00:00Z"_ustr));
    const std::vector<OUString> aRefreshedIds = getSlideIds();
    CPPUNIT_ASSERT_EQUAL(aIds.size(), aRefreshedIds.size());
    CPPUNIT_ASSERT_EQUAL(aIds[2], aRefreshedIds[2]);
    CPPUNIT_ASSERT(aIds[3] != aRefreshedIds[3]);
}

// An update replaces the master page here in place when the source changed it alone: every slide
// on it shows the new design, no slide is read again, and the document holds as many master pages
// as before. One undo puts the old design back
CPPUNIT_TEST_FIXTURE(SlideContentHashTest, testRefreshReplacesChangedMasterPage)
{
    // The first master page of the source, which its first and third slide use, has a
    // background. The slides are written out, the background changes, and they are written out
    // again.
    createDeck();
    setMasterBackground(0, 0x112233);
    const OUString aFirstUrl = exportSlides();
    const std::vector<OUString> aHashes = getHashes();
    setMasterBackground(0, 0x445566);
    assertDesignChanged(aHashes, { 0, 2 });
    const OUString aChangedUrl = exportSlides();

    linkSlides(aFirstUrl);
    const sal_Int32 nMasters = getMasters()->getCount();
    const std::vector<OUString> aIds = getSlideIds();
    const OUString aMasterName = getMasterName(1);
    CPPUNIT_ASSERT_EQUAL(sal_Int32(0x112233), getBackground(1));
    CPPUNIT_ASSERT_EQUAL(sal_Int32(0x112233), getBackground(3));

    // The file that holds the slides as they were brings no master page.
    CPPUNIT_ASSERT_EQUAL(sal_Int32(0), getDocument().refreshSlideLinks(
                                           u"Source.odp"_ustr, aFirstUrl,
                                           u"2026-11-01T10:00:00Z"_ustr));
    CPPUNIT_ASSERT_EQUAL(nMasters, getMasters()->getCount());

    // One of the two slides on the changed master page is updated on its own. The master page
    // they share is replaced, under its name, so both show the new background and both count as
    // updated.
    CPPUNIT_ASSERT_EQUAL(sal_Int32(2), getDocument().refreshSlideLink(
                                           u"slide"_ustr, aIds[1], u"Source.odp"_ustr, aChangedUrl,
                                           u"2026-11-02T09:00:00Z"_ustr, OUString()));
    CPPUNIT_ASSERT_EQUAL(sal_Int32(0x445566), getBackground(1));
    CPPUNIT_ASSERT_EQUAL(sal_Int32(0x445566), getBackground(3));
    CPPUNIT_ASSERT(getBackground(2) != sal_Int32(0x445566));
    CPPUNIT_ASSERT_EQUAL(nMasters, getMasters()->getCount());
    CPPUNIT_ASSERT_EQUAL(aMasterName, getMasterName(1));
    CPPUNIT_ASSERT(std::ranges::equal(aIds, getSlideIds()));

    // The update is one step to undo and to redo.
    SfxUndoManager* pUndoManager = getDocument().GetDocShell()->GetUndoManager();
    pUndoManager->Undo();
    CPPUNIT_ASSERT_EQUAL(sal_Int32(0x112233), getBackground(1));
    CPPUNIT_ASSERT_EQUAL(sal_Int32(0x112233), getBackground(3));
    CPPUNIT_ASSERT_EQUAL(nMasters, getMasters()->getCount());
    CPPUNIT_ASSERT_EQUAL(aMasterName, getMasterName(1));
    pUndoManager->Redo();
    CPPUNIT_ASSERT_EQUAL(sal_Int32(0x445566), getBackground(1));
    CPPUNIT_ASSERT_EQUAL(sal_Int32(0x445566), getBackground(3));

    // An update of every link finds every slide up to date, the other slide on the replaced
    // master page as well.
    CPPUNIT_ASSERT_EQUAL(sal_Int32(0),
                         getDocument().refreshSlideLinks(u"Source.odp"_ustr, aChangedUrl,
                                                         u"2026-11-03T09:00:00Z"_ustr));
    CPPUNIT_ASSERT(std::ranges::equal(aIds, getSlideIds()));
    CPPUNIT_ASSERT_EQUAL(nMasters, getMasters()->getCount());
}

// A slide whose source slide changed in its own content and in its master page is read again
// after its master page here was replaced, and takes that master page: the document gains no
// master page, and the other slide on it stays the page it is with the new design
CPPUNIT_TEST_FIXTURE(SlideContentHashTest, testRefreshReadsSlideOntoReplacedMasterPage)
{
    createDeck();
    setMasterBackground(0, 0x112233);
    const OUString aFirstUrl = exportSlides();
    setMasterBackground(0, 0x445566);
    setBoxText(getPage(getSlides(), 0), u"Slide 1, revised"_ustr);
    const OUString aChangedUrl = exportSlides();

    linkSlides(aFirstUrl);
    const sal_Int32 nMasters = getMasters()->getCount();
    const std::vector<OUString> aIds = getSlideIds();
    const OUString aMasterName = getMasterName(1);

    // The first linked slide is read again, and the third one stays with the new design. Both
    // count as updated.
    CPPUNIT_ASSERT_EQUAL(sal_Int32(2),
                         getDocument().refreshSlideLinks(u"Source.odp"_ustr, aChangedUrl,
                                                         u"2026-11-02T09:00:00Z"_ustr));
    const std::vector<OUString> aRefreshedIds = getSlideIds();
    CPPUNIT_ASSERT(aIds[1] != aRefreshedIds[1]);
    CPPUNIT_ASSERT_EQUAL(aIds[3], aRefreshedIds[3]);
    CPPUNIT_ASSERT_EQUAL(sal_Int32(0x445566), getBackground(1));
    CPPUNIT_ASSERT_EQUAL(sal_Int32(0x445566), getBackground(3));
    CPPUNIT_ASSERT_EQUAL(aMasterName, getMasterName(1));
    CPPUNIT_ASSERT_EQUAL(aMasterName, getMasterName(3));
    CPPUNIT_ASSERT_EQUAL(nMasters, getMasters()->getCount());
}

// An update of a linked presentation whose source changed a master page alone keeps every slide,
// and the slides on that master page show the new design
CPPUNIT_TEST_FIXTURE(SlideContentHashTest, testRefreshPresentationReplacesChangedMasterPage)
{
    createDeck();
    setMasterBackground(0, 0x112233);
    const OUString aFirstUrl = exportSlides();
    setMasterBackground(0, 0x445566);
    const OUString aChangedUrl = exportSlides();

    newPresentation();
    CPPUNIT_ASSERT(getDocument().insertPagesFromFile(
        aFirstUrl, "{\"link\":true,\"as\":\"presentation\",\"source\":\"Source.odp\","
                   "\"sourceName\":\"Source.odp\","
                   "\"lastModifiedTime\":\"2026-11-01T09:00:00Z\"}"_ostr));
    const sal_Int32 nMasters = getMasters()->getCount();
    const std::vector<OUString> aIds = getSlideIds();
    OUString aPresentationId;
    for (const sd::SlideLinkRecord& rLink :
         getDocument().GetDoc()->GetSlideLinkManager().GetLinks())
    {
        if (rLink.meKind == sd::SlideLinkKind::Presentation)
            aPresentationId = rLink.maId;
    }
    CPPUNIT_ASSERT(!aPresentationId.isEmpty());

    // The two slides on the changed master page count as updated.
    CPPUNIT_ASSERT_EQUAL(sal_Int32(2),
                         getDocument().refreshSlideLink(u"presentation"_ustr, aPresentationId,
                                                        u"Source.odp"_ustr, aChangedUrl,
                                                        u"2026-11-02T09:00:00Z"_ustr, OUString()));
    CPPUNIT_ASSERT(std::ranges::equal(aIds, getSlideIds()));
    CPPUNIT_ASSERT_EQUAL(sal_Int32(0x445566), getBackground(1));
    CPPUNIT_ASSERT_EQUAL(sal_Int32(0x445566), getBackground(3));
    CPPUNIT_ASSERT_EQUAL(nMasters, getMasters()->getCount());

    CPPUNIT_ASSERT_EQUAL(sal_Int32(0),
                         getDocument().refreshSlideLink(u"presentation"_ustr, aPresentationId,
                                                        u"Source.odp"_ustr, aChangedUrl,
                                                        u"2026-11-03T09:00:00Z"_ustr, OUString()));
}

// A slide whose source slide uses another master page now is read again and takes that master page
CPPUNIT_TEST_FIXTURE(SlideContentHashTest, testRefreshReadsSlideOnOtherMasterPage)
{
    createDeck();
    const OUString aFirstUrl = exportSlides();
    uno::Reference<drawing::XMasterPageTarget>(getPage(getSlides(), 0), uno::UNO_QUERY_THROW)
        ->setMasterPage(getPage(getMasters(), 1));
    const OUString aChangedUrl = exportSlides();

    linkSlides(aFirstUrl);
    const sal_Int32 nMasters = getMasters()->getCount();
    const std::vector<OUString> aIds = getSlideIds();
    CPPUNIT_ASSERT(getMasterName(1) != getMasterName(2));

    CPPUNIT_ASSERT_EQUAL(sal_Int32(1),
                         getDocument().refreshSlideLinks(u"Source.odp"_ustr, aChangedUrl,
                                                         u"2026-11-02T09:00:00Z"_ustr));
    CPPUNIT_ASSERT(aIds[1] != getSlideIds()[1]);
    CPPUNIT_ASSERT_EQUAL(getMasterName(2), getMasterName(1));
    CPPUNIT_ASSERT_EQUAL(nMasters, getMasters()->getCount());
}

// A file that holds one slide on a master page that changed is enough for every linked slide on
// that master page: the slide the file leaves out takes the new design with its master page, its
// link is up to date, and it is not listed as a slide the update left alone
CPPUNIT_TEST_FIXTURE(SlideContentHashTest, testRefreshTakesDesignForSlideLeftOutOfFile)
{
    createDeck();
    setMasterBackground(0, 0x112233);
    const OUString aFirstUrl = exportSlides();
    setMasterBackground(0, 0x445566);
    const OUString aChangedUrl = exportSlides({ 0 });
    const std::vector<OUString> aChangedHashes = getHashes();

    linkSlides(aFirstUrl);
    const std::vector<OUString> aIds = getSlideIds();

    std::vector<OString> aNotUpdated;
    CPPUNIT_ASSERT_EQUAL(sal_Int32(2),
                         getDocument().refreshSlideLinks(u"Source.odp"_ustr, aChangedUrl,
                                                         u"2026-11-02T09:00:00Z"_ustr, &aNotUpdated,
                                                         /*bKeepUnits=*/true));
    CPPUNIT_ASSERT(std::ranges::equal(aIds, getSlideIds()));
    CPPUNIT_ASSERT_EQUAL(sal_Int32(0x445566), getBackground(1));
    CPPUNIT_ASSERT_EQUAL(sal_Int32(0x445566), getBackground(3));
    const sd::SlideLinkRecord* pLink
        = getDocument().GetDoc()->GetSlideLinkManager().Find(sd::SlideLinkKind::Slide, aIds[3]);
    CPPUNIT_ASSERT(pLink);
    CPPUNIT_ASSERT_EQUAL(aChangedHashes[2], pLink->maSourceHash);
    CPPUNIT_ASSERT_EQUAL(std::ptrdiff_t(0), std::ranges::count(aNotUpdated, aIds[3].toUtf8()));
    // The slides on the other master page are not in the file either and stay as they are.
    CPPUNIT_ASSERT(std::ranges::find(aNotUpdated, aIds[2].toUtf8()) != aNotUpdated.end());
}

// A kept slide stays as it is when the source changed its own content and its master page. When no
// other slide brings the new design, the master page here keeps the old one, and the link of the
// kept slide still records the old design, so a later update takes the new design with the master
// page and the slide keeps its edits
CPPUNIT_TEST_FIXTURE(SlideContentHashTest, testRefreshLeavesDesignChangeOfKeptSlideForLater)
{
    // The file holds the first slide of the source alone. The source changes the background of
    // the master page of that slide and the text of the slide.
    createDeck();
    setMasterBackground(0, 0x112233);
    const OUString aFirstUrl = exportSlides({ 0 });
    const std::vector<OUString> aFirstHashes = getHashes();
    setMasterBackground(0, 0x445566);
    setBoxText(getPage(getSlides(), 0), u"Slide 1, revised"_ustr);
    const OUString aChangedUrl = exportSlides({ 0 });
    const std::vector<OUString> aChangedHashes = getHashes();

    linkSlides(aFirstUrl);
    const std::vector<OUString> aIds = getSlideIds();
    sd::SlideLinkManager& rLinks = getDocument().GetDoc()->GetSlideLinkManager();
    CPPUNIT_ASSERT(rLinks.MarkEdited(aIds[1]));

    // The edited slide is kept. It stays the page it is, and its master page keeps the old
    // design.
    CPPUNIT_ASSERT_EQUAL(sal_Int32(0),
                         getDocument().refreshSlideLinks(u"Source.odp"_ustr, aChangedUrl,
                                                         u"2026-11-02T09:00:00Z"_ustr, nullptr,
                                                         /*bKeepUnits=*/false, { aIds[1] }));
    CPPUNIT_ASSERT(std::ranges::equal(aIds, getSlideIds()));
    CPPUNIT_ASSERT_EQUAL(sal_Int32(0x112233), getBackground(1));

    // The link records the new content of the source slide with the old design.
    const sd::SlideLinkRecord* pLink = rLinks.Find(sd::SlideLinkKind::Slide, aIds[1]);
    CPPUNIT_ASSERT(pLink);
    CPPUNIT_ASSERT(pLink->mbEdited);
    CPPUNIT_ASSERT_EQUAL(OUString(OUString::Concat(sd::GetOwnContentHash(aChangedHashes[0]))
                                  + sd::GetDesignHash(aFirstHashes[0])),
                         pLink->maSourceHash);

    // An update that keeps no slide gives the master page here the new design. The slide stays the
    // page it is, still edited, and its link is up to date.
    CPPUNIT_ASSERT_EQUAL(sal_Int32(1),
                         getDocument().refreshSlideLinks(u"Source.odp"_ustr, aChangedUrl,
                                                         u"2026-11-03T09:00:00Z"_ustr));
    CPPUNIT_ASSERT(std::ranges::equal(aIds, getSlideIds()));
    CPPUNIT_ASSERT_EQUAL(sal_Int32(0x445566), getBackground(1));
    pLink = rLinks.Find(sd::SlideLinkKind::Slide, aIds[1]);
    CPPUNIT_ASSERT(pLink);
    CPPUNIT_ASSERT(pLink->mbEdited);
    CPPUNIT_ASSERT_EQUAL(aChangedHashes[0], pLink->maSourceHash);
}

// A kept slide on a master page that another slide brings the new design to shows that design, and
// its link records it, so a later update finds every slide up to date. Only the other slide counts
// as updated
CPPUNIT_TEST_FIXTURE(SlideContentHashTest, testRefreshKeptSlideRecordsDesignBroughtByOtherSlide)
{
    // The source changes the background of its first master page, which its first and third
    // slide use, and the text of its first slide.
    createDeck();
    setMasterBackground(0, 0x112233);
    const OUString aFirstUrl = exportSlides();
    setMasterBackground(0, 0x445566);
    setBoxText(getPage(getSlides(), 0), u"Slide 1, revised"_ustr);
    const OUString aChangedUrl = exportSlides();
    const std::vector<OUString> aChangedHashes = getHashes();

    linkSlides(aFirstUrl);
    const std::vector<OUString> aIds = getSlideIds();
    sd::SlideLinkManager& rLinks = getDocument().GetDoc()->GetSlideLinkManager();
    CPPUNIT_ASSERT(rLinks.MarkEdited(aIds[1]));

    CPPUNIT_ASSERT_EQUAL(sal_Int32(1),
                         getDocument().refreshSlideLinks(u"Source.odp"_ustr, aChangedUrl,
                                                         u"2026-11-02T09:00:00Z"_ustr, nullptr,
                                                         /*bKeepUnits=*/false, { aIds[1] }));
    CPPUNIT_ASSERT(std::ranges::equal(aIds, getSlideIds()));
    CPPUNIT_ASSERT_EQUAL(sal_Int32(0x445566), getBackground(1));
    CPPUNIT_ASSERT_EQUAL(sal_Int32(0x445566), getBackground(3));
    const sd::SlideLinkRecord* pLink = rLinks.Find(sd::SlideLinkKind::Slide, aIds[1]);
    CPPUNIT_ASSERT(pLink);
    CPPUNIT_ASSERT(pLink->mbEdited);
    CPPUNIT_ASSERT_EQUAL(aChangedHashes[0], pLink->maSourceHash);

    CPPUNIT_ASSERT_EQUAL(sal_Int32(0),
                         getDocument().refreshSlideLinks(u"Source.odp"_ustr, aChangedUrl,
                                                         u"2026-11-03T09:00:00Z"_ustr));
    CPPUNIT_ASSERT(std::ranges::equal(aIds, getSlideIds()));
}

// An update of a linked presentation that keeps a slide leaves a changed design of that slide for
// a later update, the same way an update of the slide links does
CPPUNIT_TEST_FIXTURE(SlideContentHashTest, testRefreshPresentationLeavesDesignChangeOfKeptSlide)
{
    createDeck();
    setMasterBackground(0, 0x112233);
    const OUString aFirstUrl = exportSlides({ 0 });
    const std::vector<OUString> aFirstHashes = getHashes();
    setMasterBackground(0, 0x445566);
    setBoxText(getPage(getSlides(), 0), u"Slide 1, revised"_ustr);
    const OUString aChangedUrl = exportSlides({ 0 });
    const std::vector<OUString> aChangedHashes = getHashes();

    newPresentation();
    CPPUNIT_ASSERT(getDocument().insertPagesFromFile(
        aFirstUrl, "{\"link\":true,\"as\":\"presentation\",\"keepDesign\":true,"
                   "\"source\":\"Source.odp\",\"sourceName\":\"Source.odp\","
                   "\"lastModifiedTime\":\"2026-11-01T09:00:00Z\"}"_ostr));
    const std::vector<OUString> aIds = getSlideIds();
    sd::SlideLinkManager& rLinks = getDocument().GetDoc()->GetSlideLinkManager();
    OUString aPresentationId;
    for (const sd::SlideLinkRecord& rLink : rLinks.GetLinks())
    {
        if (rLink.meKind == sd::SlideLinkKind::Presentation)
            aPresentationId = rLink.maId;
    }
    CPPUNIT_ASSERT(!aPresentationId.isEmpty());
    const OUString aKeptId = aIds.back();
    CPPUNIT_ASSERT(rLinks.MarkEdited(aKeptId));

    CPPUNIT_ASSERT_EQUAL(sal_Int32(0), getDocument().refreshSlideLink(
                                           u"presentation"_ustr, aPresentationId,
                                           u"Source.odp"_ustr, aChangedUrl,
                                           u"2026-11-02T09:00:00Z"_ustr, OUString(), nullptr,
                                           /*bKeepUnits=*/false, { aKeptId }));
    CPPUNIT_ASSERT(std::ranges::equal(aIds, getSlideIds()));
    const sal_Int32 nKept = static_cast<sal_Int32>(aIds.size()) - 1;
    CPPUNIT_ASSERT_EQUAL(sal_Int32(0x112233), getBackground(nKept));
    const sd::SlideLinkRecord* pLink = rLinks.Find(sd::SlideLinkKind::Slide, aKeptId);
    CPPUNIT_ASSERT(pLink);
    CPPUNIT_ASSERT_EQUAL(OUString(OUString::Concat(sd::GetOwnContentHash(aChangedHashes[0]))
                                  + sd::GetDesignHash(aFirstHashes[0])),
                         pLink->maSourceHash);

    CPPUNIT_ASSERT_EQUAL(sal_Int32(1),
                         getDocument().refreshSlideLink(u"presentation"_ustr, aPresentationId,
                                                        u"Source.odp"_ustr, aChangedUrl,
                                                        u"2026-11-03T09:00:00Z"_ustr, OUString()));
    CPPUNIT_ASSERT(std::ranges::equal(aIds, getSlideIds()));
    CPPUNIT_ASSERT_EQUAL(sal_Int32(0x445566), getBackground(nKept));
    pLink = rLinks.Find(sd::SlideLinkKind::Slide, aKeptId);
    CPPUNIT_ASSERT(pLink);
    CPPUNIT_ASSERT(pLink->mbEdited);
    CPPUNIT_ASSERT_EQUAL(aChangedHashes[0], pLink->maSourceHash);
}

// Each slide reports the master page it uses with its hash, and each slide link the master page
// its slide uses here, which is the one of the source slide while the master page here follows it
CPPUNIT_TEST_FIXTURE(SlideContentHashTest, testListsMasterPageOfEachSlide)
{
    createDeck();
    const OUString aFirstUrl = exportSlides();
    std::vector<OUString> aSourceMasters;
    {
        tools::JsonWriter aJsonWriter;
        getDocument().getCommandValues(
            aJsonWriter, KitParsedCommand::parse(std::string_view(".uno:SlideContentHashes")));
        std::stringstream aStream(std::string(aJsonWriter.finishAndGetAsOString()));
        boost::property_tree::ptree aTree;
        boost::property_tree::read_json(aStream, aTree);
        for (const auto& rSlide : aTree.get_child("slides"))
            aSourceMasters.push_back(OUString::fromUtf8(rSlide.second.get<std::string>("master")));
    }
    CPPUNIT_ASSERT_EQUAL(static_cast<size_t>(4), aSourceMasters.size());
    CPPUNIT_ASSERT_EQUAL(aSourceMasters[0], aSourceMasters[2]);
    CPPUNIT_ASSERT(aSourceMasters[0] != aSourceMasters[1]);

    linkSlides(aFirstUrl);
    tools::JsonWriter aJsonWriter;
    CPPUNIT_ASSERT(getDocument().getSlideLinks(aJsonWriter));
    std::stringstream aStream(std::string(aJsonWriter.finishAndGetAsOString()));
    boost::property_tree::ptree aTree;
    boost::property_tree::read_json(aStream, aTree);
    std::vector<OUString> aMasters;
    for (const auto& rLink : aTree.get_child("links"))
        aMasters.push_back(OUString::fromUtf8(rLink.second.get<std::string>("master")));
    CPPUNIT_ASSERT(std::ranges::equal(aSourceMasters, aMasters));
}

// A master page here that somebody edited is the document's own design. An update leaves it as it
// is when the source changed its master page, and a slide read again takes it as it is. The mark
// is part of the undo step of the edit and is saved with the document
CPPUNIT_TEST_FIXTURE(SlideContentHashTest, testRefreshLeavesEditedMasterPage)
{
    // The source changes the background of its first master page and the text of its third
    // slide, which uses that master page.
    createDeck();
    setMasterBackground(0, 0x112233);
    const OUString aFirstUrl = exportSlides();
    setMasterBackground(0, 0x445566);
    setBoxText(getPage(getSlides(), 2), u"Slide 3, revised"_ustr);
    const OUString aChangedUrl = exportSlides();
    const std::vector<OUString> aChangedHashes = getHashes();

    linkSlides(aFirstUrl);
    const sal_Int32 nMasters = getMasters()->getCount();
    const std::vector<OUString> aIds = getSlideIds();
    SdDrawDocument* pDoc = getDocument().GetDoc();
    const sd::SlideLinkManager& rLinks = pDoc->GetSlideLinkManager();
    SdPage& rMaster
        = static_cast<SdPage&>(pDoc->GetSdPage(1, PageKind::Standard)->TRG_GetMasterPage());
    SdrObject* pBox = rMaster.GetObj(rMaster.GetObjCount() - 1);

    // A change with no undo step in hand is no edit.
    pBox->Move(Size(100, 100));
    CPPUNIT_ASSERT(rLinks.GetOwnDesigns().empty());

    // Somebody moves the box of the master page, which makes it the document's own design, in
    // the undo step of the move.
    SfxUndoManager* pUndoManager = getDocument().GetDocShell()->GetUndoManager();
    editInUndoStep([&] { pBox->Move(Size(100, 100)); });
    CPPUNIT_ASSERT_EQUAL(static_cast<size_t>(1), rLinks.GetOwnDesigns().size());
    CPPUNIT_ASSERT_EQUAL(rMaster.GetGuid().getOUString(), rLinks.GetOwnDesigns()[0].maId);
    CPPUNIT_ASSERT_EQUAL(u"Source.odp"_ustr, rLinks.GetOwnDesigns()[0].maSource);
    pUndoManager->Undo();
    CPPUNIT_ASSERT(rLinks.GetOwnDesigns().empty());
    pUndoManager->Redo();
    CPPUNIT_ASSERT_EQUAL(static_cast<size_t>(1), rLinks.GetOwnDesigns().size());

    // The slides on the master page follow it, which is no edit of theirs, so they keep their
    // links with no edited mark.
    for (size_t nSlide = 1; nSlide < aIds.size(); ++nSlide)
    {
        const sd::SlideLinkRecord* pLink = rLinks.Find(sd::SlideLinkKind::Slide, aIds[nSlide]);
        CPPUNIT_ASSERT_MESSAGE("slide " + std::to_string(nSlide), pLink);
        CPPUNIT_ASSERT_MESSAGE("slide " + std::to_string(nSlide), !pLink->mbEdited);
    }

    // The first linked slide stays as it is. The third one is read again and takes the master
    // page here as well, so no slide shows the new background and no master page comes in.
    CPPUNIT_ASSERT_EQUAL(sal_Int32(1),
                         getDocument().refreshSlideLinks(u"Source.odp"_ustr, aChangedUrl,
                                                         u"2026-11-02T09:00:00Z"_ustr));
    const std::vector<OUString> aRefreshedIds = getSlideIds();
    CPPUNIT_ASSERT_EQUAL(aIds[1], aRefreshedIds[1]);
    CPPUNIT_ASSERT(aIds[3] != aRefreshedIds[3]);
    CPPUNIT_ASSERT_EQUAL(sal_Int32(0x112233), getBackground(1));
    CPPUNIT_ASSERT_EQUAL(sal_Int32(0x112233), getBackground(3));
    CPPUNIT_ASSERT_EQUAL(nMasters, getMasters()->getCount());

    // Every link records the hash of its source slide, so a second update finds nothing to do.
    for (size_t nSlide = 1; nSlide < aRefreshedIds.size(); ++nSlide)
    {
        const std::string aMessage = "slide " + std::to_string(nSlide);
        const sd::SlideLinkRecord* pLink
            = rLinks.Find(sd::SlideLinkKind::Slide, aRefreshedIds[nSlide]);
        CPPUNIT_ASSERT_MESSAGE(aMessage, pLink);
        CPPUNIT_ASSERT_EQUAL_MESSAGE(aMessage, aChangedHashes[nSlide - 1], pLink->maSourceHash);
    }
    CPPUNIT_ASSERT_EQUAL(sal_Int32(0),
                         getDocument().refreshSlideLinks(u"Source.odp"_ustr, aChangedUrl,
                                                         u"2026-11-03T09:00:00Z"_ustr));

    // The mark is saved with the document.
    const OUString aMasterId = rMaster.GetGuid().getOUString();
    saveAndLoad();
    const std::vector<sd::SlideLinkOwnDesign>& rOwnDesigns
        = getDocument().GetDoc()->GetSlideLinkManager().GetOwnDesigns();
    CPPUNIT_ASSERT_EQUAL(static_cast<size_t>(1), rOwnDesigns.size());
    CPPUNIT_ASSERT_EQUAL(aMasterId, rOwnDesigns[0].maId);
}

// A linked slide that uses another master page here than the one its source slide uses is read
// again. When the file holds that slide alone, the master page here that follows the changed
// source master page is still replaced, and the slide left out of the file on it takes the new
// design
CPPUNIT_TEST_FIXTURE(SlideContentHashTest, testRefreshReplacesMasterPageOfSlideOnOtherMaster)
{
    createDeck();
    setMasterBackground(0, 0x112233);
    const OUString aFirstUrl = exportSlides();
    setMasterBackground(0, 0x445566);
    const OUString aChangedUrl = exportSlides({ 0 });

    linkSlides(aFirstUrl);
    // The first linked slide takes the other master page of the source here, through the API,
    // which keeps its link.
    uno::Reference<drawing::XMasterPageTarget>(getPage(getSlides(), 1), uno::UNO_QUERY_THROW)
        ->setMasterPage(uno::Reference<drawing::XMasterPageTarget>(getPage(getSlides(), 2),
                                                                   uno::UNO_QUERY_THROW)
                            ->getMasterPage());
    const std::vector<OUString> aIds = getSlideIds();
    CPPUNIT_ASSERT(
        getDocument().GetDoc()->GetSlideLinkManager().Find(sd::SlideLinkKind::Slide, aIds[1]));

    CPPUNIT_ASSERT_EQUAL(sal_Int32(2),
                         getDocument().refreshSlideLinks(u"Source.odp"_ustr, aChangedUrl,
                                                         u"2026-11-02T09:00:00Z"_ustr, nullptr,
                                                         /*bKeepUnits=*/true));
    const std::vector<OUString> aRefreshedIds = getSlideIds();
    CPPUNIT_ASSERT(aIds[1] != aRefreshedIds[1]);
    CPPUNIT_ASSERT_EQUAL(aIds[3], aRefreshedIds[3]);
    CPPUNIT_ASSERT_EQUAL(sal_Int32(0x445566), getBackground(1));
    CPPUNIT_ASSERT_EQUAL(sal_Int32(0x445566), getBackground(3));
    CPPUNIT_ASSERT_EQUAL(getMasterName(3), getMasterName(1));
}

// An edit of a notes master page here is an edit of the design it belongs to
CPPUNIT_TEST_FIXTURE(SlideContentHashTest, testNotesMasterEditMarksOwnDesign)
{
    createDeck();
    const OUString aFirstUrl = exportSlides();
    linkSlides(aFirstUrl);
    SdDrawDocument* pDoc = getDocument().GetDoc();
    const SdPage& rMaster
        = static_cast<SdPage&>(pDoc->GetSdPage(1, PageKind::Standard)->TRG_GetMasterPage());
    SdPage& rNotesMaster
        = static_cast<SdPage&>(pDoc->GetSdPage(1, PageKind::Notes)->TRG_GetMasterPage());
    CPPUNIT_ASSERT(rNotesMaster.GetObjCount() > 0);

    editInUndoStep([&] { rNotesMaster.GetObj(0)->Move(Size(100, 100)); });

    const std::vector<sd::SlideLinkOwnDesign>& rOwnDesigns
        = pDoc->GetSlideLinkManager().GetOwnDesigns();
    CPPUNIT_ASSERT_EQUAL(static_cast<size_t>(1), rOwnDesigns.size());
    CPPUNIT_ASSERT_EQUAL(rMaster.GetGuid().getOUString(), rOwnDesigns[0].maId);
}

// A master page of the document's own design that leaves the document takes its mark along, so a
// master page that comes in later under its identifier follows its source. An undo gives the
// mark back with the page
CPPUNIT_TEST_FIXTURE(SlideContentHashTest, testOwnDesignGoesWithItsMasterPage)
{
    createDeck();
    const OUString aFirstUrl = exportSlides();
    linkSlides(aFirstUrl);
    SdDrawDocument* pDoc = getDocument().GetDoc();
    const sd::SlideLinkManager& rLinks = pDoc->GetSlideLinkManager();
    SdPage& rMaster
        = static_cast<SdPage&>(pDoc->GetSdPage(1, PageKind::Standard)->TRG_GetMasterPage());
    SfxUndoManager* pUndoManager = getDocument().GetDocShell()->GetUndoManager();
    editInUndoStep([&] { rMaster.GetObj(rMaster.GetObjCount() - 1)->Move(Size(100, 100)); });
    CPPUNIT_ASSERT_EQUAL(static_cast<size_t>(1), rLinks.GetOwnDesigns().size());

    // The slides on the master page take the other master page of the source, so the master
    // page leaves the document.
    const OUString aOtherLayout = SdDrawDocument::GetBaseLayoutName(
        pDoc->GetSdPage(2, PageKind::Standard)->GetLayoutName());
    const OUString aMasterId = rMaster.GetGuid().getOUString();
    pDoc->SetMasterPage(1, aOtherLayout, pDoc, /*bMaster=*/true, /*bCheckMasters=*/false);
    CPPUNIT_ASSERT_EQUAL(getMasterName(2), getMasterName(1));
    CPPUNIT_ASSERT(rLinks.GetOwnDesigns().empty());

    pUndoManager->Undo();
    CPPUNIT_ASSERT(getMasterName(2) != getMasterName(1));
    CPPUNIT_ASSERT_EQUAL(static_cast<size_t>(1), rLinks.GetOwnDesigns().size());
    CPPUNIT_ASSERT_EQUAL(aMasterId, rLinks.GetOwnDesigns()[0].maId);
}

// A replaced master page brings the styles of its own layout and leaves those of another master
// page here whose name starts with its name
CPPUNIT_TEST_FIXTURE(SlideContentHashTest, testRefreshLeavesStylesOfMasterPageOfLongerName)
{
    createDeck();
    uno::Reference<container::XNamed>(getPage(getMasters(), 0), uno::UNO_QUERY_THROW)
        ->setName(u"Theme"_ustr);
    uno::Reference<container::XNamed>(getPage(getMasters(), 1), uno::UNO_QUERY_THROW)
        ->setName(u"Theme Dark"_ustr);
    setMasterBackground(0, 0x112233);
    const OUString aFirstUrl = exportSlides();
    setMasterBackground(0, 0x445566);
    const OUString aChangedUrl = exportSlides();

    linkSlides(aFirstUrl);
    CPPUNIT_ASSERT_EQUAL(u"Theme"_ustr, getMasterName(1));
    CPPUNIT_ASSERT_EQUAL(u"Theme Dark"_ustr, getMasterName(2));
    uno::Reference<beans::XPropertySet> xDarkTitle(
        uno::Reference<container::XNameAccess>(
            uno::Reference<style::XStyleFamiliesSupplier>(mxComponent, uno::UNO_QUERY_THROW)
                ->getStyleFamilies()
                ->getByName(u"Theme Dark"_ustr),
            uno::UNO_QUERY_THROW)
            ->getByName(u"title"_ustr),
        uno::UNO_QUERY_THROW);
    xDarkTitle->setPropertyValue(u"CharColor"_ustr, uno::Any(sal_Int32(0x123456)));

    CPPUNIT_ASSERT_EQUAL(sal_Int32(2),
                         getDocument().refreshSlideLinks(u"Source.odp"_ustr, aChangedUrl,
                                                         u"2026-11-02T09:00:00Z"_ustr));
    CPPUNIT_ASSERT_EQUAL(sal_Int32(0x445566), getBackground(1));
    sal_Int32 nColor = 0;
    xDarkTitle->getPropertyValue(u"CharColor"_ustr) >>= nColor;
    CPPUNIT_ASSERT_EQUAL(sal_Int32(0x123456), nColor);
}

// An update that leaves a master page of the document's own design as it is, while the links on
// it take the new design of the source, is one step to undo
CPPUNIT_TEST_FIXTURE(SlideContentHashTest, testRefreshOfOwnDesignIsOneUndoStep)
{
    createDeck();
    setMasterBackground(0, 0x112233);
    const OUString aFirstUrl = exportSlides();
    const std::vector<OUString> aFirstHashes = getHashes();
    setMasterBackground(0, 0x445566);
    const OUString aChangedUrl = exportSlides();

    linkSlides(aFirstUrl);
    const std::vector<OUString> aIds = getSlideIds();
    SdDrawDocument* pDoc = getDocument().GetDoc();
    const sd::SlideLinkManager& rLinks = pDoc->GetSlideLinkManager();
    SdPage& rMaster
        = static_cast<SdPage&>(pDoc->GetSdPage(1, PageKind::Standard)->TRG_GetMasterPage());
    SfxUndoManager* pUndoManager = getDocument().GetDocShell()->GetUndoManager();
    editInUndoStep([&] { rMaster.GetObj(rMaster.GetObjCount() - 1)->Move(Size(100, 100)); });
    const size_t nUndoActions = pUndoManager->GetUndoActionCount();

    CPPUNIT_ASSERT_EQUAL(sal_Int32(0),
                         getDocument().refreshSlideLinks(u"Source.odp"_ustr, aChangedUrl,
                                                         u"2026-11-02T09:00:00Z"_ustr));
    CPPUNIT_ASSERT_EQUAL(sal_Int32(0x112233), getBackground(1));
    CPPUNIT_ASSERT_EQUAL(nUndoActions + 1, pUndoManager->GetUndoActionCount());

    // The undo of the update puts the links back on the design they recorded, so the undo of the
    // edit after it leaves a master page that follows its source and links that are out of date.
    pUndoManager->Undo();
    const sd::SlideLinkRecord* pLink = rLinks.Find(sd::SlideLinkKind::Slide, aIds[1]);
    CPPUNIT_ASSERT(pLink);
    CPPUNIT_ASSERT_EQUAL(aFirstHashes[0], pLink->maSourceHash);
    pUndoManager->Undo();
    CPPUNIT_ASSERT(rLinks.GetOwnDesigns().empty());
}

// A changed style of a master page here, in an undo step, makes the master page the document's own
// design
CPPUNIT_TEST_FIXTURE(SlideContentHashTest, testMasterStyleEditMarksOwnDesign)
{
    // The second slide of the source has a title placeholder, which uses the title style of the
    // second master page.
    createDeck();
    uno::Reference<beans::XPropertySet>(getPage(getSlides(), 1), uno::UNO_QUERY_THROW)
        ->setPropertyValue(u"Layout"_ustr, uno::Any(sal_Int16(19)));
    uno::Reference<text::XText>(
        findLastShape(getPage(getSlides(), 1), u"com.sun.star.presentation.TitleTextShape"),
        uno::UNO_QUERY_THROW)
        ->setString(u"Title"_ustr);
    const OUString aFirstUrl = exportSlides();

    linkSlides(aFirstUrl);
    const sd::SlideLinkManager& rLinks = getDocument().GetDoc()->GetSlideLinkManager();

    sal_Int32 nMaster = 0;
    while (uno::Reference<container::XNamed>(getPage(getMasters(), nMaster), uno::UNO_QUERY_THROW)
               ->getName()
           != getMasterName(2))
        ++nMaster;

    editInUndoStep([&] { setMasterStyleColor(nMaster, u"title"_ustr, 0x654321); });

    CPPUNIT_ASSERT_EQUAL(static_cast<size_t>(1), rLinks.GetOwnDesigns().size());
    CPPUNIT_ASSERT_EQUAL(getDocument()
                             .GetDoc()
                             ->GetSdPage(2, PageKind::Standard)
                             ->TRG_GetMasterPage()
                             .GetGuid()
                             .getOUString(),
                         rLinks.GetOwnDesigns()[0].maId);
}

// The slides on a master page follow a moved object of that master page, which is no edit of
// theirs, so they keep their links with no edited mark
CPPUNIT_TEST_FIXTURE(SlideContentHashTest, testMasterObjectMoveKeepsSlideLinks)
{
    createDeck();
    linkSlides(exportSlides());
    SdDrawDocument* pDoc = getDocument().GetDoc();
    SdPage& rMaster
        = static_cast<SdPage&>(pDoc->GetSdPage(1, PageKind::Standard)->TRG_GetMasterPage());
    editInUndoStep([&] { rMaster.GetObj(rMaster.GetObjCount() - 1)->Move(Size(100, 100)); });

    const std::vector<OUString> aIds = getSlideIds();
    for (size_t nSlide = 1; nSlide < aIds.size(); ++nSlide)
    {
        const sd::SlideLinkRecord* pLink
            = pDoc->GetSlideLinkManager().Find(sd::SlideLinkKind::Slide, aIds[nSlide]);
        CPPUNIT_ASSERT_MESSAGE("slide " + std::to_string(nSlide), pLink);
        CPPUNIT_ASSERT_MESSAGE("slide " + std::to_string(nSlide), !pLink->mbEdited);
    }
}

// A master page that comes in from another file brings the styles of its own layout, and leaves
// the styles of a master page here whose name starts with its name
CPPUNIT_TEST_FIXTURE(SlideContentHashTest, testMasterPageOfFileLeavesStylesOfLongerName)
{
    // The file holds the master pages "Theme" and "Theme Dark". Here the first one goes by
    // another name afterwards, and the title of "Theme Dark" takes a colour of its own.
    createDeck();
    uno::Reference<container::XNamed>(getPage(getMasters(), 0), uno::UNO_QUERY_THROW)
        ->setName(u"Theme"_ustr);
    uno::Reference<container::XNamed>(getPage(getMasters(), 1), uno::UNO_QUERY_THROW)
        ->setName(u"Theme Dark"_ustr);
    const OUString aUrl = exportSlides();
    uno::Reference<container::XNamed>(getPage(getMasters(), 0), uno::UNO_QUERY_THROW)
        ->setName(u"Other"_ustr);
    setMasterStyleColor(1, u"title"_ustr, 0x123456);

    // The first slide takes the master page "Theme" of the file.
    SdDrawDocument* pDoc = getDocument().GetDoc();
    SdDrawDocument* pFile = pDoc->OpenBookmarkDoc(aUrl, /*bNoDialogs=*/true);
    CPPUNIT_ASSERT(pFile);
    pDoc->SetMasterPage(0, u"Theme", pFile, /*bMaster=*/true, /*bCheckMasters=*/false);
    pDoc->CloseBookmarkDoc();
    CPPUNIT_ASSERT_EQUAL(u"Theme"_ustr, getMasterName(0));

    sal_Int32 nColor = 0;
    uno::Reference<beans::XPropertySet>(
        uno::Reference<container::XNameAccess>(
            uno::Reference<style::XStyleFamiliesSupplier>(mxComponent, uno::UNO_QUERY_THROW)
                ->getStyleFamilies()
                ->getByName(u"Theme Dark"_ustr),
            uno::UNO_QUERY_THROW)
            ->getByName(u"title"_ustr),
        uno::UNO_QUERY_THROW)
        ->getPropertyValue(u"CharColor"_ustr)
        >>= nColor;
    CPPUNIT_ASSERT_EQUAL(sal_Int32(0x123456), nColor);
}

// The cells of a table that stands in a placeholder are part of what the slide holds
CPPUNIT_TEST_FIXTURE(SlideContentHashTest, testCellChangeInPlaceholderTableChangesOneSlide)
{
    createDeck();
    const uno::Reference<table::XTable> xTable = addPlaceholderTable(getPage(getSlides(), 1));
    const std::vector<OUString> aHashes = getHashes();

    // The second cell is not the one a text edit of the table starts in, and its fill colour
    // leaves the size of the table as it is.
    uno::Reference<beans::XPropertySet> xCell(xTable->getCellByPosition(1, 0),
                                              uno::UNO_QUERY_THROW);
    xCell->setPropertyValue(u"FillStyle"_ustr, uno::Any(drawing::FillStyle_SOLID));
    xCell->setPropertyValue(u"FillColor"_ustr, uno::Any(sal_Int32(0x123456)));
    assertChanged(aHashes, { 1 });
}

// The text of a table cell is part of what the slide holds
CPPUNIT_TEST_FIXTURE(SlideContentHashTest, testCellTextChangeChangesOneSlide)
{
    createDeck();
    const uno::Reference<table::XTable> xTable = addPlaceholderTable(getPage(getSlides(), 1));
    uno::Reference<text::XText> xCellText(xTable->getCellByPosition(1, 0), uno::UNO_QUERY_THROW);
    xCellText->setString(u"A cell"_ustr);
    const std::vector<OUString> aHashes = getHashes();

    xCellText->setString(u"A cell, revised"_ustr);
    assertChanged(aHashes, { 1 });
}

// The styles of a master page are part of its design: a changed style of an outline level
// changes the hash of every slide that uses the master page, and of no other slide
CPPUNIT_TEST_FIXTURE(SlideContentHashTest, testOutlineStyleChangeChangesSlidesOfItsMasterPage)
{
    createDeck();
    const std::vector<OUString> aHashes = getHashes();

    // No shape of the deck uses the style of the second outline level.
    setMasterStyleColor(1, u"outline2"_ustr, 0x654321);
    assertDesignChanged(aHashes, { 1, 3 });
}

// A slide reports the same hash while one of its texts is edited and after the edit ended
CPPUNIT_TEST_FIXTURE(SlideContentHashTest, testTextEditLeavesHash)
{
    createDeck();
    const std::vector<OUString> aHashes = getHashes();

    sd::ViewShell* pViewShell = getDocument().GetDocShell()->GetViewShell();
    CPPUNIT_ASSERT(pViewShell);
    SdrView* pView = pViewShell->GetView();
    SdPage* pPage = pViewShell->GetActualPage();
    CPPUNIT_ASSERT(pPage);
    CPPUNIT_ASSERT(pView->SdrBeginTextEdit(pPage->GetObj(pPage->GetObjCount() - 1)));
    assertChanged(aHashes, {});

    pView->SdrEndTextEdit();
    assertChanged(aHashes, {});
}

// A run of text reports the same hash whatever order its attributes were set in
CPPUNIT_TEST_FIXTURE(SlideContentHashTest, testAttributeOrderLeavesHash)
{
    createDeck();
    uno::Reference<text::XText> xText(
        findLastShape(getPage(getSlides(), 2), u"com.sun.star.drawing.RectangleShape"),
        uno::UNO_QUERY_THROW);
    uno::Reference<text::XTextCursor> xCursor = xText->createTextCursor();
    xCursor->gotoStart(false);
    xCursor->goRight(3, true);
    uno::Reference<beans::XPropertySet> xRun(xCursor, uno::UNO_QUERY_THROW);
    xRun->setPropertyValue(u"CharWeight"_ustr, uno::Any(awt::FontWeight::BOLD));
    xRun->setPropertyValue(u"CharColor"_ustr, uno::Any(sal_Int32(0xFF0000)));
    const std::vector<OUString> aHashes = getHashes();

    uno::Reference<beans::XPropertyState> xRunState(xCursor, uno::UNO_QUERY_THROW);
    xRunState->setPropertyToDefault(u"CharWeight"_ustr);
    xRunState->setPropertyToDefault(u"CharColor"_ustr);
    assertChanged(aHashes, { 2 });

    xRun->setPropertyValue(u"CharColor"_ustr, uno::Any(sal_Int32(0xFF0000)));
    xRun->setPropertyValue(u"CharWeight"_ustr, uno::Any(awt::FontWeight::BOLD));
    assertChanged(aHashes, {});
}

// A tab and a line break are different content: a line break in the place of a tab changes the
// hash of its slide
CPPUNIT_TEST_FIXTURE(SlideContentHashTest, testLineBreakInPlaceOfTabChangesOneSlide)
{
    createDeck();
    uno::Reference<text::XText> xText(
        findLastShape(getPage(getSlides(), 2), u"com.sun.star.drawing.RectangleShape"),
        uno::UNO_QUERY_THROW);
    xText->setString(u"A\tB"_ustr);
    const std::vector<OUString> aHashes = getHashes();

    xText->setString(u"A"_ustr);
    xText->insertControlCharacter(xText->getEnd(), text::ControlCharacter::LINE_BREAK, false);
    xText->insertString(xText->getEnd(), u"B"_ustr, false);
    assertChanged(aHashes, { 2 });
}

// A slide reports the same hash whichever view asks for it
CPPUNIT_TEST_FIXTURE(SlideContentHashTest, testDeviceOfViewLeavesHash)
{
    createDeck();
    const std::vector<OUString> aHashes = getHashes();

    // A view on a tablet words the prompt of an empty placeholder, such as the one for the
    // notes of each slide, another way than a view on a desktop. A view takes its form factor
    // when it is created.
    KitHelper::setDeviceFormFactor(u"tablet");
    comphelper::ScopeGuard aFormFactorGuard([] { KitHelper::setDeviceFormFactor(u""); });
    KitHelper::setView(KitHelper::createView());
    CPPUNIT_ASSERT(SfxViewShell::Current()->isKitTablet());
    assertChanged(aHashes, {});
}
}

CPPUNIT_PLUGIN_IMPLEMENT();

/* vim:set shiftwidth=4 softtabstop=4 expandtab cinoptions=b1,g0,N-s cinkeys+=0=break: */
