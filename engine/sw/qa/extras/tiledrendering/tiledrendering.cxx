/* -*- Mode: C++; tab-width: 4; indent-tabs-mode: nil; c-basic-offset: 4 -*- */
/*
 * This file is part of the Collabora Office project.
 *
 * This Source Code Form is subject to the terms of the Mozilla Public
 * License, v. 2.0. If a copy of the MPL was not distributed with this
 * file, You can obtain one at http://mozilla.org/MPL/2.0/.
 */

#include <swtiledrenderingtest.hxx>

#include <config_vclplug.h>

#include <string>
#include <string_view>

#include <boost/property_tree/json_parser.hpp>

#include <com/sun/star/document/XRedlinesSupplier.hpp>
#include <com/sun/star/frame/XStorable.hpp>
#include <com/sun/star/drawing/FillStyle.hpp>
#include <com/sun/star/drawing/XDrawPage.hpp>
#include <com/sun/star/drawing/XDrawPageSupplier.hpp>
#include <com/sun/star/beans/XPropertySet.hpp>
#include <com/sun/star/frame/Desktop.hpp>
#include <com/sun/star/text/XTextViewCursorSupplier.hpp>
#include <com/sun/star/text/XTextField.hpp>
#include <com/sun/star/text/AuthorDisplayFormat.hpp>
#include <com/sun/star/datatransfer/XTransferable2.hpp>
#include <com/sun/star/frame/XDispatchResultListener.hpp>
#include <com/sun/star/frame/DispatchResultState.hpp>
#include <com/sun/star/util/XSearchable.hpp>
#include <com/sun/star/util/XSearchDescriptor.hpp>

#include <test/helper/transferable.hxx>
#include <comphelper/dispatchcommand.hxx>
#include <comphelper/propertysequence.hxx>
#include <comphelper/scopeguard.hxx>
#include <svx/svdomedia.hxx>
#include <svx/svdpage.hxx>
#include <svx/svdview.hxx>
#include <svx/svdhdl.hxx>
#include <svx/svdoutl.hxx>
#include <svx/xfillit0.hxx>
#include <svx/xflclit.hxx>
#include <editeng/editeng.hxx>
#include <vcl/virdev.hxx>
#include <vcl/filter/PngImageWriter.hxx>
#include <vcl/pdf/PDFPageObjectType.hxx>
#include <vcl/filter/PDFiumLibrary.hxx>
#include <editeng/editview.hxx>
#include <editeng/outliner.hxx>
#include <editeng/colritem.hxx>
#include <editeng/wghtitem.hxx>
#include <svl/srchitem.hxx>
#include <svl/slstitm.hxx>
#include <svl/stritem.hxx>
#include <svl/voiditem.hxx>
#include <sfx2/viewsh.hxx>
#include <sfx2/bindings.hxx>
#include <sfx2/dispatch.hxx>
#include <sfx2/viewfrm.hxx>
#include <vcl/scheduler.hxx>
#include <vcl/keycodes.hxx>
#include <vcl/vclevent.hxx>
#include <vcl/BitmapReadAccess.hxx>
#include <vcl/ITiledRenderable.hxx>
#include <vcl/themecolors.hxx>
#include <tools/json_writer.hxx>
#include <comphelper/processfactory.hxx>
#include <comphelper/propertyvalue.hxx>
#include <COKit/COKitTypes.hxx>
#include <sfx2/kit/helper.hxx>
#include <comphelper/kit.hxx>
#include <comphelper/string.hxx>
#include <unotools/searchopt.hxx>

#include <svx/sdr/overlay/overlayselection.hxx>
#include <svx/sdr/overlay/overlaymanager.hxx>
#include <svx/sdrpaintwindow.hxx>
#include <drawdoc.hxx>
#include <ndtxt.hxx>
#include <view.hxx>
#include <viscrs.hxx>
#include <UndoManager.hxx>
#include <cmdid.h>
#include <redline.hxx>
#include <IDocumentDrawModelAccess.hxx>
#include <IDocumentRedlineAccess.hxx>
#include <flddat.hxx>
#include <basesh.hxx>
#include <txtfrm.hxx>
#include <rootfrm.hxx>
#include <fmtanchr.hxx>
#include <docsh.hxx>
#include <itabenum.hxx>
#include <wrtsh.hxx>
#include <flyfrm.hxx>
#include <o3tl/string_view.hxx>
#include <unotxdoc.hxx>
#include <textcontentcontrol.hxx>
#include <swtestviewcallback.hxx>

using namespace css;
using namespace ::cpo;
using namespace ::cpo::uno;

static std::ostream& operator<<(std::ostream& os, ViewShellId id)
{
    os << static_cast<sal_Int32>(id);
    return os;
}

CPPUNIT_TEST_FIXTURE(SwTiledRenderingTest, testRegisterCallback)
{
    createDoc("dummy.fodt");
    SwWrtShell* pWrtShell = getSwDocShell()->GetWrtShell();
    setupCOKitViewCallback(pWrtShell->GetSfxViewShell());
    // Insert a character at the beginning of the document.
    pWrtShell->Insert(u"x"_ustr);
    Scheduler::ProcessEventsToIdle();

    // Check that the top left 256x256px tile would be invalidated.
    CPPUNIT_ASSERT(!m_aInvalidation.IsEmpty());
    tools::Rectangle aTopLeft(0, 0, 256*15, 256*15); // 1 px = 15 twips, assuming 96 DPI.
    CPPUNIT_ASSERT(m_aInvalidation.Overlaps(aTopLeft));
}

CPPUNIT_TEST_FIXTURE(SwTiledRenderingTest, testPostKeyEvent)
{
    createDoc("dummy.fodt");
    SwWrtShell* pWrtShell = getSwDocShell()->GetWrtShell();
    pWrtShell->Right(SwCursorSkipMode::Chars, /*bSelect=*/false, 1, /*bBasicCall=*/false);
    SwShellCursor* pShellCursor = pWrtShell->getShellCursor(false);
    // Did we manage to go after the first character?
    CPPUNIT_ASSERT_EQUAL(static_cast<sal_Int32>(1), pShellCursor->GetPoint()->GetContentIndex());

    emulateTyping(u"x");
    // Did we manage to insert the character after the first one?
    CPPUNIT_ASSERT_EQUAL(u"Axaa bbb."_ustr, pShellCursor->GetPoint()->GetNode().GetTextNode()->GetText());
}

CPPUNIT_TEST_FIXTURE(SwTiledRenderingTest, testPostMouseEvent)
{
    SwXTextDocument* pXTextDocument = createDoc("dummy.fodt");
    SwWrtShell* pWrtShell = getSwDocShell()->GetWrtShell();
    pWrtShell->Right(SwCursorSkipMode::Chars, /*bSelect=*/false, 1, /*bBasicCall=*/false);
    SwShellCursor* pShellCursor = pWrtShell->getShellCursor(false);
    // Did we manage to go after the first character?
    CPPUNIT_ASSERT_EQUAL(static_cast<sal_Int32>(1), pShellCursor->GetPoint()->GetContentIndex());

    Point aStart = pShellCursor->GetSttPos();
    aStart.setX(aStart.getX() - 1000);
    pXTextDocument->postMouseEvent(COKitMouseEventType::BUTTONDOWN, aStart.getX(), aStart.getY(), 1, MOUSE_LEFT, 0);
    pXTextDocument->postMouseEvent(COKitMouseEventType::BUTTONUP, aStart.getX(), aStart.getY(), 1, MOUSE_LEFT, 0);
    Scheduler::ProcessEventsToIdle();
    // The new cursor position must be before the first word.
    CPPUNIT_ASSERT_EQUAL(static_cast<sal_Int32>(0), pShellCursor->GetPoint()->GetContentIndex());
}

CPPUNIT_TEST_FIXTURE(SwTiledRenderingTest, testSetTextSelection)
{
    SwXTextDocument* pXTextDocument = createDoc("dummy.fodt");
    SwWrtShell* pWrtShell = getSwDocShell()->GetWrtShell();
    // Move the cursor into the second word.
    pWrtShell->Right(SwCursorSkipMode::Chars, /*bSelect=*/false, 5, /*bBasicCall=*/false);
    // Create a selection on the word.
    pWrtShell->SelWrd();
    SwShellCursor* pShellCursor = pWrtShell->getShellCursor(false);
    // Did we indeed manage to select the second word?
    CPPUNIT_ASSERT_EQUAL(u"bbb"_ustr, pShellCursor->GetText());

    // Now use setTextSelection() to move the start of the selection 1000 twips left.
    Point aStart = pShellCursor->GetSttPos();
    aStart.setX(aStart.getX() - 1000);
    pXTextDocument->setTextSelection(COKitSetTextSelectionType::START, aStart.getX(), aStart.getY());
    // The new selection must include the first word, too -- but not the ending dot.
    CPPUNIT_ASSERT_EQUAL(u"Aaa bbb"_ustr, pShellCursor->GetText());

    // Next: test that COKitSetTextSelectionType::RESET + COKitSetTextSelectionType::END can be used to create a selection.
    pXTextDocument->setTextSelection(COKitSetTextSelectionType::RESET, aStart.getX(), aStart.getY());
    pXTextDocument->setTextSelection(COKitSetTextSelectionType::END, aStart.getX() + 1000, aStart.getY());
    CPPUNIT_ASSERT_EQUAL(u"Aaa b"_ustr, pShellCursor->GetText());
}

CPPUNIT_TEST_FIXTURE(SwTiledRenderingTest, testSelectionEndWithCursorIsMarked)
{
    SwXTextDocument* pXTextDocument = createDoc("dummy.fodt");
    SwWrtShell* pWrtShell = getSwDocShell()->GetWrtShell();
    setupCOKitViewCallback(pWrtShell->GetSfxViewShell());

    // Forward selection, the cursor is on its end.
    pWrtShell->Right(SwCursorSkipMode::Chars, /*bSelect=*/false, 5, /*bBasicCall=*/false);
    pWrtShell->SelWrd();
    SwShellCursor* pShellCursor = pWrtShell->getShellCursor(false);
    CPPUNIT_ASSERT_EQUAL(u"bbb"_ustr, pShellCursor->GetText());
    Scheduler::ProcessEventsToIdle();
    CPPUNIT_ASSERT_EQUAL(sal_Int32(-1), m_sTextSelectionStart.indexOf(", cursor"));
    CPPUNIT_ASSERT(m_sTextSelectionEnd.indexOf(", cursor") != -1);

    // Backward selection, the cursor is on its start.
    Point aBeforeAnchor = pShellCursor->GetSttPos();
    aBeforeAnchor.setX(aBeforeAnchor.getX() - 1000);
    pXTextDocument->setTextSelection(COKitSetTextSelectionType::END, aBeforeAnchor.getX(),
                                     aBeforeAnchor.getY());
    Scheduler::ProcessEventsToIdle();
    CPPUNIT_ASSERT_EQUAL(u"Aaa "_ustr, pShellCursor->GetText());
    CPPUNIT_ASSERT(m_sTextSelectionStart.indexOf(", cursor") != -1);
    CPPUNIT_ASSERT_EQUAL(sal_Int32(-1), m_sTextSelectionEnd.indexOf(", cursor"));
}

CPPUNIT_TEST_FIXTURE(SwTiledRenderingTest, testGetTextSelection)
{
    SwXTextDocument* pXTextDocument = createDoc("shape-with-text.fodt");
    // No crash, just empty output for unexpected mime type.
    CPPUNIT_ASSERT_EQUAL(OString(), apitest::helper::transferable::getTextSelection(pXTextDocument->getSelection(), "foo/bar"_ostr));

    SwWrtShell* pWrtShell = getSwDocShell()->GetWrtShell();
    // Move the cursor into the first word.
    pWrtShell->Right(SwCursorSkipMode::Chars, /*bSelect=*/false, 2, /*bBasicCall=*/false);
    // Create a selection by on the word.
    pWrtShell->SelWrd();

    // Make sure that we selected text from the body text.
    CPPUNIT_ASSERT_EQUAL("Hello"_ostr, apitest::helper::transferable::getTextSelection(pXTextDocument->getSelection(), "text/plain;charset=utf-8"_ostr));

    // Make sure we produce something for HTML.
    CPPUNIT_ASSERT(!apitest::helper::transferable::getTextSelection(pXTextDocument->getSelection(), "text/html"_ostr).isEmpty());

    // Now select some shape text and check again.
    SdrPage* pPage = pWrtShell->GetDoc()->getIDocumentDrawModelAccess().GetDrawModel()->GetPage(0);
    SdrObject* pObject = pPage->GetObj(0);
    SdrView* pView = pWrtShell->GetDrawView();
    pView->SdrBeginTextEdit(pObject);
    CPPUNIT_ASSERT(pView->GetTextEditObject());
    EditView& rEditView = pView->GetTextEditOutlinerView()->GetEditView();
    ESelection aWordSelection(0, 0, 0, 5);
    rEditView.SetSelection(aWordSelection);
    CPPUNIT_ASSERT_EQUAL("Shape"_ostr, apitest::helper::transferable::getTextSelection(pXTextDocument->getSelection(), "text/plain;charset=utf-8"_ostr));
}

CPPUNIT_TEST_FIXTURE(SwTiledRenderingTest, testGetTextSelectionLineLimit)
{
    SwXTextDocument* pXTextDocument = createDoc("estonian.odt");

    SwWrtShell* pWrtShell = getSwDocShell()->GetWrtShell();
    // Move the cursor into the first word.
    pWrtShell->Right(SwCursorSkipMode::Chars, /*bSelect=*/false, 2, /*bBasicCall=*/false);
    // Create a selection.
    pWrtShell->SelAll();

    OString sPlainText = apitest::helper::transferable::getTextSelection(pXTextDocument->getSelection(), "text/plain;charset=utf-8"_ostr);

    CPPUNIT_ASSERT_EQUAL(u8"Estonian employs the Latin script as the basis for its alphabet, which adds the letters ä, ö, ü, and õ, plus the later additions š and ž. The letters c, q, w, x and y are limited to proper names of foreign origin, and f, z, š, and ž appear in loanwords and foreign names only. Ö and Ü are pronounced similarly to their equivalents in Swedish and German. Unlike in standard German but like Swedish (when followed by 'r') and Finnish, Ä is pronounced [æ], as in English mat. The vowels Ä, Ö and Ü are clearly separate phonemes and inherent in Estonian, although the letter shapes come from German. The letter õ denotes /ɤ/, unrounded /o/, or a close-mid back unrounded vowel. It is almost identical to the Bulgarian ъ /ɤ̞/ and the Vietnamese ơ, and is also used to transcribe the Russian ы."_ostr, sPlainText.trim());

    OString sHtmlText = apitest::helper::transferable::getTextSelection(pXTextDocument->getSelection(), "text/html"_ostr);

    int nStart = sHtmlText.indexOf(u8"Estonian");

    CPPUNIT_ASSERT(sHtmlText.match(u8"Estonian employs the <a href=\"https://en.wikipedia.org/wiki/Latin_script\">Latin script</a> as the basis for <a href=\"https://en.wikipedia.org/wiki/Estonian_alphabet\">its alphabet</a>, which adds the letters <a href=\"https://en.wikipedia.org/wiki/%C3%84\"><i>ä</i></a>, <a href=\"https://en.wikipedia.org/wiki/%C3%96\"><i>ö</i></a>, <a href=\"https://en.wikipedia.org/wiki/%C3%9C\"><i>ü</i></a>, and <a href=\"https://en.wikipedia.org/wiki/%C3%95\"><i>õ</i></a>, plus the later additions <a href=\"https://en.wikipedia.org/wiki/%C5%A0\"><i>š</i></a> and <a href=\"https://en.wikipedia.org/wiki/%C5%BD\"><i>ž</i></a>. The letters <i>c</i>, <i>q</i>, <i>w</i>, <i>x</i> and <i>y</i> are limited to <a href=\"https://en.wikipedia.org/wiki/Proper_names\">proper names</a> of foreign origin, and <i>f</i>, <i>z</i>, <i>š</i>, and <i>ž</i> appear in loanwords and foreign names only. <i>Ö</i> and <i>Ü</i> are pronounced similarly to their equivalents in Swedish and German. Unlike in standard German but like Swedish (when followed by 'r') and Finnish, <i>Ä</i> is pronounced [æ], as in English <i>mat</i>. The vowels Ä, Ö and Ü are clearly separate <a href=\"https://en.wikipedia.org/wiki/Phonemes\">phonemes</a> and inherent in Estonian, although the letter shapes come from German. The letter <a href=\"https://en.wikipedia.org/wiki/%C3%95\"><i>õ</i></a> denotes /ɤ/, unrounded /o/, or a <a href=\"https://en.wikipedia.org/wiki/Close-mid_back_unrounded_vowel\">close-mid back unrounded vowel</a>. It is almost identical to the <a href=\"https://en.wikipedia.org/wiki/Bulgarian_language\">Bulgarian</a> <a href=\"https://en.wikipedia.org/wiki/%D0%AA\">ъ</a> /ɤ̞/ and the <a href=\"https://en.wikipedia.org/wiki/Vietnamese_language\">Vietnamese</a> <a href=\"https://en.wikipedia.org/wiki/%C6%A0\">ơ</a>, and is also used to transcribe the Russian <a href=\"https://en.wikipedia.org/wiki/%D0%AB\">ы</a>.", nStart));
}

CPPUNIT_TEST_FIXTURE(SwTiledRenderingTest, testGetTextSelectionMultiLine)
{
    // Test will check if correct number of new line marks / paragraphs is generated
    SwXTextDocument* pXTextDocument = createDoc("multiline.odt");

    SwWrtShell* pWrtShell = getSwDocShell()->GetWrtShell();
    // Create a selection.
    pWrtShell->SelAll();

    OString sPlainText = apitest::helper::transferable::getTextSelection(pXTextDocument->getSelection(), "text/plain;charset=utf-8"_ostr);

    CPPUNIT_ASSERT_EQUAL(u8"Heading" SAL_NEWLINE_STRING
"Let's have text; we need to be able to select the text inside the shape, but also the various individual ones too:" SAL_NEWLINE_STRING
SAL_NEWLINE_STRING
SAL_NEWLINE_STRING
SAL_NEWLINE_STRING
SAL_NEWLINE_STRING
SAL_NEWLINE_STRING
"And this is all for Writer shape objects" SAL_NEWLINE_STRING
"Heading on second page"_ostr, sPlainText.trim());

    OString sHtmlText = apitest::helper::transferable::getTextSelection(pXTextDocument->getSelection(), "text/html"_ostr);

    int nStart = sHtmlText.indexOf(u8"Heading");

    CPPUNIT_ASSERT(sHtmlText.match(u8"Heading</h2>" SAL_NEWLINE_STRING
"<p>Let's have text; we need to be able to select the text inside the shape, but also the various individual ones too:</p>" SAL_NEWLINE_STRING
"<p><br/><br/></p>" SAL_NEWLINE_STRING
"<p><br/><br/></p>" SAL_NEWLINE_STRING
"<p><br/><br/></p>" SAL_NEWLINE_STRING
"<p><br/><br/></p>" SAL_NEWLINE_STRING
"<p><br/><br/></p>" SAL_NEWLINE_STRING
"<h1 class=\"western\">And this is all for Writer shape objects</h1>" SAL_NEWLINE_STRING
"<h2 class=\"western\">Heading on second page</h2>", nStart));
}

CPPUNIT_TEST_FIXTURE(SwTiledRenderingTest, testSetGraphicSelection)
{
    SwXTextDocument* pXTextDocument = createDoc("shape.fodt");
    SwWrtShell* pWrtShell = getSwDocShell()->GetWrtShell();
    SdrPage* pPage = pWrtShell->GetDoc()->getIDocumentDrawModelAccess().GetDrawModel()->GetPage(0);
    SdrObject* pObject = pPage->GetObj(0);
    pWrtShell->SelectObj(Point(), 0, pObject);
    SdrHdlList handleList(nullptr);
    pObject->AddToHdlList(handleList);
    // Make sure the rectangle has 8 handles: at each corner and at the center of each edge.
    CPPUNIT_ASSERT_EQUAL(static_cast<size_t>(8), handleList.GetHdlCount());
    // Take the bottom center one.
    SdrHdl* pHdl = handleList.GetHdl(6);
    CPPUNIT_ASSERT_EQUAL(int(SdrHdlKind::Lower), static_cast<int>(pHdl->GetKind()));
    tools::Rectangle aShapeBefore = pObject->GetSnapRect();
    // Resize.
    pXTextDocument->setGraphicSelection(COKitSetGraphicSelectionType::START, pHdl->GetPos().getX(), pHdl->GetPos().getY());
    pXTextDocument->setGraphicSelection(COKitSetGraphicSelectionType::END, pHdl->GetPos().getX(), pHdl->GetPos().getY() + 1000);
    tools::Rectangle aShapeAfter = pObject->GetSnapRect();
    // Check that a resize happened, but aspect ratio is not kept.
    CPPUNIT_ASSERT_EQUAL(aShapeBefore.getOpenWidth(), aShapeAfter.getOpenWidth());
    CPPUNIT_ASSERT_EQUAL(aShapeBefore.getOpenHeight() + 1000, aShapeAfter.getOpenHeight());
}

CPPUNIT_TEST_FIXTURE(SwTiledRenderingTest, testTdf168318)
{
    SwXTextDocument* pXTextDocument = createDoc("tdf168318.fodt");
    SwWrtShell* pWrtShell = getSwDocShell()->GetWrtShell();
    SdrPage* pPage = pWrtShell->GetDoc()->getIDocumentDrawModelAccess().GetDrawModel()->GetPage(0);
    SdrObject* pObject = pPage->GetObj(0);
    pWrtShell->SelectObj(Point(), 0, pObject);
    SdrHdlList handleList(nullptr);
    pObject->AddToHdlList(handleList);
    // Make sure the rectangle has 8 handles: at each corner and at the center of each edge.
    CPPUNIT_ASSERT_EQUAL(static_cast<size_t>(8), handleList.GetHdlCount());
    // Take the bottom center one.
    SdrHdl* pHdl = handleList.GetHdl(6);
    CPPUNIT_ASSERT_EQUAL(int(SdrHdlKind::Lower), static_cast<int>(pHdl->GetKind()));
    tools::Rectangle aShapeBefore = pObject->GetSnapRect();
    // Resize.
    pXTextDocument->setGraphicSelection(COKitSetGraphicSelectionType::START, pHdl->GetPos().getX(), pHdl->GetPos().getY());
    pXTextDocument->setGraphicSelection(COKitSetGraphicSelectionType::END, pHdl->GetPos().getX(), pHdl->GetPos().getY() + 1000);
    tools::Rectangle aShapeAfter = pObject->GetSnapRect();

    // Without the fix in place, this test would have failed here
    CPPUNIT_ASSERT(aShapeBefore.getOpenWidth() < aShapeAfter.getOpenWidth());
    CPPUNIT_ASSERT(aShapeBefore.getOpenHeight() < aShapeAfter.getOpenHeight());
}

CPPUNIT_TEST_FIXTURE(SwTiledRenderingTest, testResetSelection)
{
    SwXTextDocument* pXTextDocument = createDoc("shape.fodt");
    SwWrtShell* pWrtShell = getSwDocShell()->GetWrtShell();
    // Select one character.
    pWrtShell->Right(SwCursorSkipMode::Chars, /*bSelect=*/true, 1, /*bBasicCall=*/false);
    SwShellCursor* pShellCursor = pWrtShell->getShellCursor(false);
    // We have a text selection.
    CPPUNIT_ASSERT(pShellCursor->HasMark());

    pXTextDocument->resetSelection();
    // We no longer have a text selection.
    CPPUNIT_ASSERT(!pShellCursor->HasMark());

    SdrPage* pPage = pWrtShell->GetDoc()->getIDocumentDrawModelAccess().GetDrawModel()->GetPage(0);
    SdrObject* pObject = pPage->GetObj(0);
    Point aPoint = pObject->GetSnapRect().Center();
    // Select the shape.
    pWrtShell->EnterSelFrameMode(&aPoint);
    // We have a graphic selection.
    CPPUNIT_ASSERT(pWrtShell->IsSelFrameMode());

    pXTextDocument->resetSelection();
    // We no longer have a graphic selection.
    CPPUNIT_ASSERT(!pWrtShell->IsSelFrameMode());
}

CPPUNIT_TEST_FIXTURE(SwTiledRenderingTest, testInsertShape)
{
    SwXTextDocument* pXTextDocument = createDoc("2-pages.odt");
    SwWrtShell* pWrtShell = getSwDocShell()->GetWrtShell();

    pXTextDocument->setClientVisibleArea(tools::Rectangle(0, 0, 10000, 4000));
    comphelper::dispatchCommand(u".uno:BasicShapes.circle"_ustr, cpo::uno::Sequence<beans::PropertyValue>());

    // check that the shape was inserted in the visible area, not outside
    IDocumentDrawModelAccess &rDrawModelAccess = pWrtShell->GetDoc()->getIDocumentDrawModelAccess();
    SdrPage* pPage = rDrawModelAccess.GetDrawModel()->GetPage(0);
    SdrObject* pObject = pPage->GetObj(0);

    CPPUNIT_ASSERT_EQUAL(tools::Rectangle(Point(3441, 441), Size(3403, 3403)), pObject->GetSnapRect());

    // check that it is in the foreground layer
    CPPUNIT_ASSERT_EQUAL(rDrawModelAccess.GetHeavenId().get(), pObject->GetLayer().get());
}

static void lcl_search(bool bBackward)
{
    cpo::uno::Sequence<beans::PropertyValue> aPropertyValues(comphelper::InitPropertySequence(
                {
                {u"SearchItem.SearchString"_ustr, cpo::uno::Any(u"shape"_ustr)},
                {u"SearchItem.Backward"_ustr, cpo::uno::Any(bBackward)}
                }));
    comphelper::dispatchCommand(u".uno:ExecuteSearch"_ustr, aPropertyValues);
}

CPPUNIT_TEST_FIXTURE(SwTiledRenderingTest, testSearch)
{
    createDoc("search.odt");
    SwWrtShell* pWrtShell = getSwDocShell()->GetWrtShell();
    setupCOKitViewCallback(pWrtShell->GetSfxViewShell());
    SwNodeOffset nNode = pWrtShell->getShellCursor(false)->Start()->GetNode().GetIndex();

    // First hit, in the second paragraph, before the shape.
    lcl_search(false);
    CPPUNIT_ASSERT(!pWrtShell->GetDrawView()->GetTextEditObject());
    SwNodeOffset nActual = pWrtShell->getShellCursor(false)->Start()->GetNode().GetIndex();
    CPPUNIT_ASSERT_EQUAL(nNode + 1, nActual);
    /// Make sure we get search result selection for normal find as well, not only find all.
    CPPUNIT_ASSERT(!m_aSearchResultSelection.empty());

    // Next hit, in the shape.
    lcl_search(false);
    CPPUNIT_ASSERT(pWrtShell->GetDrawView()->GetTextEditObject());

    // Next hit, in the shape, still.
    lcl_search(false);
    CPPUNIT_ASSERT(pWrtShell->GetDrawView()->GetTextEditObject());

    // Last hit, in the last paragraph, after the shape.
    lcl_search(false);
    CPPUNIT_ASSERT(!pWrtShell->GetDrawView()->GetTextEditObject());
    nActual = pWrtShell->getShellCursor(false)->Start()->GetNode().GetIndex();
    CPPUNIT_ASSERT_EQUAL(nNode + 7, nActual);

    // Now change direction and make sure that the first 2 hits are in the shape, but not the 3rd one.
    lcl_search(true);
    CPPUNIT_ASSERT(pWrtShell->GetDrawView()->GetTextEditObject());
    lcl_search(true);
    CPPUNIT_ASSERT(pWrtShell->GetDrawView()->GetTextEditObject());
    lcl_search(true);
    CPPUNIT_ASSERT(!pWrtShell->GetDrawView()->GetTextEditObject());
    nActual = pWrtShell->getShellCursor(false)->Start()->GetNode().GetIndex();
    CPPUNIT_ASSERT_EQUAL(nNode + 1, nActual);
}

CPPUNIT_TEST_FIXTURE(SwTiledRenderingTest, testFindAllWithShape)
{
    createDoc("search.odt");
    SwWrtShell* pWrtShell = getSwDocShell()->GetWrtShell();
    setupCOKitViewCallback(pWrtShell->GetSfxViewShell());

    // The document has a shape anchored to a paragraph, and its text matches as well.
    uno::Reference<util::XSearchable> xSearchable(mxComponent, uno::UNO_QUERY_THROW);
    uno::Reference<util::XSearchDescriptor> xDescriptor = xSearchable->createSearchDescriptor();
    xDescriptor->setSearchString(u"shape"_ustr);

    // Without the fix in place, this test would have failed with
    // - Expected: 2
    // - Actual  : 4
    // the search having stepped into the shape's text edit and counted its matches as well.
    uno::Reference<container::XIndexAccess> xResults(xSearchable->findAll(xDescriptor),
                                                    uno::UNO_SET_THROW);
    CPPUNIT_ASSERT_EQUAL(sal_Int32(2), xResults->getCount());
}

CPPUNIT_TEST_FIXTURE(SwTiledRenderingTest, testSearchViewArea)
{
    createDoc("search.odt");
    SwWrtShell* pWrtShell = getSwDocShell()->GetWrtShell();
    // Go to the second page, 1-based.
    pWrtShell->GotoPage(2, false);
    SwShellCursor* pShellCursor = pWrtShell->getShellCursor(false);
    // Get the ~top left corner of the second page.
    Point aPoint = pShellCursor->GetSttPos();

    // Go back to the first page, search while the cursor is there, but the
    // visible area is the second page.
    pWrtShell->GotoPage(1, false);
    cpo::uno::Sequence<beans::PropertyValue> aPropertyValues(comphelper::InitPropertySequence(
                {
                {u"SearchItem.SearchString"_ustr, cpo::uno::Any(u"Heading"_ustr)},
                {u"SearchItem.Backward"_ustr, cpo::uno::Any(false)},
                {u"SearchItem.SearchStartPointX"_ustr, cpo::uno::Any(static_cast<sal_Int32>(aPoint.getX()))},
                {u"SearchItem.SearchStartPointY"_ustr, cpo::uno::Any(static_cast<sal_Int32>(aPoint.getY()))}
                }));
    comphelper::dispatchCommand(u".uno:ExecuteSearch"_ustr, aPropertyValues);
    // This was just "Heading", i.e. SwView::SearchAndWrap() did not search from only the top of the second page.
    CPPUNIT_ASSERT_EQUAL(u"Heading on second page"_ustr, pShellCursor->GetPoint()->GetNode().GetTextNode()->GetText());
}

CPPUNIT_TEST_FIXTURE(SwTiledRenderingTest, testSearchTextFrame)
{
    createDoc("search.odt");
    SwWrtShell* pWrtShell = getSwDocShell()->GetWrtShell();
    setupCOKitViewCallback(pWrtShell->GetSfxViewShell());
    cpo::uno::Sequence<beans::PropertyValue> aPropertyValues(comphelper::InitPropertySequence(
                {
                {u"SearchItem.SearchString"_ustr, cpo::uno::Any(u"TextFrame"_ustr)},
                {u"SearchItem.Backward"_ustr, cpo::uno::Any(false)},
                }));
    comphelper::dispatchCommand(u".uno:ExecuteSearch"_ustr, aPropertyValues);
    // This was empty: nothing was highlighted after searching for 'TextFrame'.
    CPPUNIT_ASSERT(!m_aTextSelection.isEmpty());
}

CPPUNIT_TEST_FIXTURE(SwTiledRenderingTest, testSearchTextFrameWrapAround)
{
    createDoc("search.odt");
    SwWrtShell* pWrtShell = getSwDocShell()->GetWrtShell();
    setupCOKitViewCallback(pWrtShell->GetSfxViewShell());
    cpo::uno::Sequence<beans::PropertyValue> aPropertyValues(comphelper::InitPropertySequence(
                {
                {u"SearchItem.SearchString"_ustr, cpo::uno::Any(u"TextFrame"_ustr)},
                {u"SearchItem.Backward"_ustr, cpo::uno::Any(false)},
                }));
    comphelper::dispatchCommand(u".uno:ExecuteSearch"_ustr, aPropertyValues);
    CPPUNIT_ASSERT(m_bFound);
    comphelper::dispatchCommand(u".uno:ExecuteSearch"_ustr, aPropertyValues);
    // This failed, i.e. the second time 'not found' was reported, instead of wrapping around.
    CPPUNIT_ASSERT(m_bFound);
}

CPPUNIT_TEST_FIXTURE(SwTiledRenderingTest, testDocumentSizeChanged)
{
    // Get the current document size.
    SwXTextDocument* pXTextDocument = createDoc("2-pages.odt");
    SwWrtShell* pWrtShell = getSwDocShell()->GetWrtShell();
    setupCOKitViewCallback(pWrtShell->GetSfxViewShell());
    Size aSize = pXTextDocument->getDocumentSize();

    // Delete the second page and see how the size changes.
    pWrtShell->Down(false);
    pWrtShell->DelLeft();
    // Document width should not change, this was 0.
    CPPUNIT_ASSERT_EQUAL(aSize.getWidth(), m_aDocumentSize.getWidth());
    // Document height should be smaller now.
    CPPUNIT_ASSERT(aSize.getHeight() > m_aDocumentSize.getHeight());
}

CPPUNIT_TEST_FIXTURE(SwTiledRenderingTest, testDocumentSizeChangedOutsideAction)
{
    // The view learns the document size also when the layout reports it outside an action.
    SwXTextDocument* pXTextDocument = createDoc("2-pages.odt");
    SwWrtShell* pWrtShell = getSwDocShell()->GetWrtShell();
    setupCOKitViewCallback(pWrtShell->GetSfxViewShell());
    m_aDocumentSize = Size();

    // A cursor placed on a page that is formatted only then reports the size like this, after
    // the action around the cursor move has ended.
    CPPUNIT_ASSERT(!pWrtShell->ActionPend());
    pWrtShell->SizeChgNotify();

    CPPUNIT_ASSERT_EQUAL(pXTextDocument->getDocumentSize(), m_aDocumentSize);
}

CPPUNIT_TEST_FIXTURE(SwTiledRenderingTest, testSearchAll)
{
    createDoc("search.odt");
    SwWrtShell* pWrtShell = getSwDocShell()->GetWrtShell();
    setupCOKitViewCallback(pWrtShell->GetSfxViewShell());
    cpo::uno::Sequence<beans::PropertyValue> aPropertyValues(comphelper::InitPropertySequence(
                {
                {u"SearchItem.SearchString"_ustr, cpo::uno::Any(u"shape"_ustr)},
                {u"SearchItem.Backward"_ustr, cpo::uno::Any(false)},
                {u"SearchItem.Command"_ustr, cpo::uno::Any(static_cast<sal_uInt16>(SvxSearchCmd::FIND_ALL))},
                }));
    comphelper::dispatchCommand(u".uno:ExecuteSearch"_ustr, aPropertyValues);
    // This was 0; should be 2 results in the body text.
    CPPUNIT_ASSERT_EQUAL(static_cast<std::size_t>(2), m_aSearchResultSelection.size());
    // Writer documents are always a single part.
    CPPUNIT_ASSERT_EQUAL(0, m_aSearchResultPart[0]);
}

CPPUNIT_TEST_FIXTURE(SwTiledRenderingTest, testSearchAllNotifications)
{
    createDoc("search.odt");
    SwWrtShell* pWrtShell = getSwDocShell()->GetWrtShell();
    setupCOKitViewCallback(pWrtShell->GetSfxViewShell());
    // Reset notification counter before search.
    m_nSelectionBeforeSearchResult = 0;
    cpo::uno::Sequence<beans::PropertyValue> aPropertyValues(comphelper::InitPropertySequence(
                {
                {u"SearchItem.SearchString"_ustr, cpo::uno::Any(u"shape"_ustr)},
                {u"SearchItem.Backward"_ustr, cpo::uno::Any(false)},
                {u"SearchItem.Command"_ustr, cpo::uno::Any(static_cast<sal_uInt16>(SvxSearchCmd::FIND_ALL))},
                }));
    comphelper::dispatchCommand(u".uno:ExecuteSearch"_ustr, aPropertyValues);
    Scheduler::ProcessEventsToIdle();

    // This was 5, make sure that we get no notifications about selection changes during search.
    CPPUNIT_ASSERT_EQUAL(0, m_nSelectionBeforeSearchResult);
    // But we do get the selection afterwards.
    CPPUNIT_ASSERT(m_nSelectionAfterSearchResult > 0);
}

CPPUNIT_TEST_FIXTURE(SwTiledRenderingTest, testPageDownInvalidation)
{
    SwXTextDocument* pXTextDocument = createDoc("pagedown-invalidation.odt");
    cpo::uno::Sequence<beans::PropertyValue> aPropertyValues(comphelper::InitPropertySequence(
                {
                {u".uno:HideWhitespace"_ustr, cpo::uno::Any(true)},
                }));
    pXTextDocument->initializeForTiledRendering(aPropertyValues);
    SwWrtShell* pWrtShell = getSwDocShell()->GetWrtShell();
    setupCOKitViewCallback(pWrtShell->GetSfxViewShell());
    comphelper::dispatchCommand(u".uno:PageDown"_ustr, cpo::uno::Sequence<beans::PropertyValue>());

    // This was 2.
    CPPUNIT_ASSERT_EQUAL(0, m_nInvalidations);
}

CPPUNIT_TEST_FIXTURE(SwTiledRenderingTest, testPartHash)
{
    SwXTextDocument* pXTextDocument = createDoc("pagedown-invalidation.odt");
    int nParts = pXTextDocument->getParts();
    for (int it = 0; it < nParts; it++)
    {
        CPPUNIT_ASSERT(!pXTextDocument->getPartHash(it).isEmpty());
    }
}

CPPUNIT_TEST_FIXTURE(SwTiledRenderingTest, testMissingInvalidation)
{
    // Create two views.
    SwXTextDocument* pXTextDocument = createDoc("dummy.fodt");
    SwTestViewCallback aView1;
    int nView1 = KitHelper::getCurrentView();
    KitHelper::createView();
    SwTestViewCallback aView2;
    int nView2 = KitHelper::getCurrentView();

    // First view: put the cursor into the first word.
    KitHelper::setView(nView1);
    SwWrtShell* pWrtShell = getSwDocShell()->GetWrtShell();
    pWrtShell->Right(SwCursorSkipMode::Chars, /*bSelect=*/false, 1, /*bBasicCall=*/false);

    // Second view: select the first word.
    KitHelper::setView(nView2);
    CPPUNIT_ASSERT(getSwDocShell()->GetWrtShell() != pWrtShell);
    pWrtShell = getSwDocShell()->GetWrtShell();
    pWrtShell->Right(SwCursorSkipMode::Chars, /*bSelect=*/false, 1, /*bBasicCall=*/false);
    pWrtShell->SelWrd();

    // Now delete the selected word and make sure both views are invalidated.
    Scheduler::ProcessEventsToIdle();
    aView1.m_bTilesInvalidated = false;
    aView2.m_bTilesInvalidated = false;
    pXTextDocument->postKeyEvent(COKitKeyEventType::DOWN, 0, awt::Key::DELETE);
    pXTextDocument->postKeyEvent(COKitKeyEventType::UP, 0, awt::Key::DELETE);
    Scheduler::ProcessEventsToIdle();
    CPPUNIT_ASSERT(aView1.m_bTilesInvalidated);
    CPPUNIT_ASSERT(aView2.m_bTilesInvalidated);
}

CPPUNIT_TEST_FIXTURE(SwTiledRenderingTest, testViewCursors)
{
    createDoc("dummy.fodt");
    SwTestViewCallback aView1;
    KitHelper::createView();
    SwTestViewCallback aView2;

    Scheduler::ProcessEventsToIdle();
    CPPUNIT_ASSERT(aView1.m_bOwnCursorInvalidated);
    CPPUNIT_ASSERT(aView1.m_bViewCursorInvalidated);
    CPPUNIT_ASSERT(aView2.m_bOwnCursorInvalidated);
    // This failed: the cursor position of view1 was only known to view2 once
    // it changed.
    CPPUNIT_ASSERT(aView2.m_bViewCursorInvalidated);

    // Make sure that aView1 gets a view-only selection notification, while
    // aView2 gets a real selection notification.
    aView1.m_bOwnSelectionSet = false;
    aView1.m_bViewSelectionSet = false;
    aView2.m_bOwnSelectionSet = false;
    aView2.m_bViewSelectionSet = false;
    SwWrtShell* pWrtShell = getSwDocShell()->GetWrtShell();
    // Move the cursor into the second word.
    pWrtShell->Right(SwCursorSkipMode::Chars, /*bSelect=*/false, 5, /*bBasicCall=*/false);
    // Create a selection on the word.
    pWrtShell->SelWrd();
    Scheduler::ProcessEventsToIdle();
    SwShellCursor* pShellCursor = pWrtShell->getShellCursor(false);
    // Did we indeed manage to select the second word?
    CPPUNIT_ASSERT_EQUAL(u"bbb"_ustr, pShellCursor->GetText());
    CPPUNIT_ASSERT(!aView1.m_bOwnSelectionSet);
    // This failed, aView1 did not get notification about selection changes in
    // aView2.
    CPPUNIT_ASSERT(aView1.m_bViewSelectionSet);
    CPPUNIT_ASSERT(aView2.m_bOwnSelectionSet);
    CPPUNIT_ASSERT(!aView2.m_bViewSelectionSet);
}

CPPUNIT_TEST_FIXTURE(SwTiledRenderingTest, testShapeViewCursors)
{
    // Load a document and create a view, so we have 2 ones.
    SwXTextDocument* pXTextDocument = createDoc("shape.fodt");
    SwTestViewCallback aView1;
    KitHelper::createView();
    pXTextDocument->initializeForTiledRendering(cpo::uno::Sequence<beans::PropertyValue>());
    SwTestViewCallback aView2;
    SwWrtShell* pWrtShell2 = getSwDocShell()->GetWrtShell();

    // Start shape text in the second view.
    SdrPage* pPage = pWrtShell2->GetDoc()->getIDocumentDrawModelAccess().GetDrawModel()->GetPage(0);
    SdrObject* pObject = pPage->GetObj(0);
    SdrView* pView = pWrtShell2->GetDrawView();
    pWrtShell2->GetView().BeginTextEdit(pObject, pView->GetSdrPageView(), pWrtShell2->GetWin());
    emulateTyping(u"x");
    // Press a key in the second view, while the first one observes this.
    aView1.m_bViewCursorInvalidated = false;
    aView2.m_bOwnCursorInvalidated = false;
    const tools::Rectangle aLastOwnCursor1 = aView1.m_aOwnCursor;
    const tools::Rectangle aLastViewCursor1 = aView1.m_aViewCursor;
    const tools::Rectangle aLastOwnCursor2 = aView2.m_aOwnCursor;
    const tools::Rectangle aLastViewCursor2 = aView2.m_aViewCursor;

    emulateTyping(u"y");
    // Make sure that aView1 gets a view-only cursor notification, while
    // aView2 gets a real cursor notification.
    CPPUNIT_ASSERT_EQUAL(aView1.m_aOwnCursor, aLastOwnCursor1);
    CPPUNIT_ASSERT(aView1.m_bViewCursorInvalidated);
    CPPUNIT_ASSERT(aLastViewCursor1 != aView1.m_aViewCursor);
    CPPUNIT_ASSERT(aView2.m_bOwnCursorInvalidated);
    CPPUNIT_ASSERT(aLastOwnCursor2 != aView2.m_aOwnCursor);
    CPPUNIT_ASSERT_EQUAL(aLastViewCursor2, aView2.m_aViewCursor);
}

CPPUNIT_TEST_FIXTURE(SwTiledRenderingTest, testViewCursorVisibility)
{
    // Load a document that has a shape and create two views.
    SwXTextDocument* pXTextDocument = createDoc("shape.fodt");
    SwTestViewCallback aView1;
    KitHelper::createView();
    pXTextDocument->initializeForTiledRendering(cpo::uno::Sequence<beans::PropertyValue>());
    SwTestViewCallback aView2;
    // This failed, initially the view cursor in the second view wasn't visible.
    CPPUNIT_ASSERT(aView2.m_bViewCursorVisible);

    // Click on the shape in the second view.
    aView1.m_bViewCursorVisible = true;
    SwWrtShell* pWrtShell = getSwDocShell()->GetWrtShell();
    SdrPage* pPage = pWrtShell->GetDoc()->getIDocumentDrawModelAccess().GetDrawModel()->GetPage(0);
    SdrObject* pObject = pPage->GetObj(0);
    Point aCenter = pObject->GetSnapRect().Center();
    pXTextDocument->postMouseEvent(COKitMouseEventType::BUTTONDOWN, aCenter.getX(), aCenter.getY(), 1, MOUSE_LEFT, 0);
    pXTextDocument->postMouseEvent(COKitMouseEventType::BUTTONUP, aCenter.getX(), aCenter.getY(), 1, MOUSE_LEFT, 0);
    Scheduler::ProcessEventsToIdle();
    // Make sure the "view/text" cursor of the first view gets a notification.
    CPPUNIT_ASSERT(!aView1.m_bViewCursorVisible);
}

CPPUNIT_TEST_FIXTURE(SwTiledRenderingTest, testViewCursorCleanup)
{
    // Load a document that has a shape and create two views.
    SwXTextDocument* pXTextDocument = createDoc("shape.fodt");
    SwTestViewCallback aView1;
    int nView2 = KitHelper::createView();
    pXTextDocument->initializeForTiledRendering(cpo::uno::Sequence<beans::PropertyValue>());
    {
        SwTestViewCallback aView2;

        // Click on the shape in the second view.
        SwWrtShell* pWrtShell = getSwDocShell()->GetWrtShell();
        SdrPage* pPage = pWrtShell->GetDoc()->getIDocumentDrawModelAccess().GetDrawModel()->GetPage(0);
        SdrObject* pObject = pPage->GetObj(0);
        Point aCenter = pObject->GetSnapRect().Center();
        aView1.m_bGraphicViewSelection = false;
        pXTextDocument->postMouseEvent(COKitMouseEventType::BUTTONDOWN, aCenter.getX(), aCenter.getY(), 1, MOUSE_LEFT, 0);
        pXTextDocument->postMouseEvent(COKitMouseEventType::BUTTONUP, aCenter.getX(), aCenter.getY(), 1, MOUSE_LEFT, 0);
        Scheduler::ProcessEventsToIdle();
        // Make sure there is a graphic view selection on the first view.
        CPPUNIT_ASSERT(aView1.m_bGraphicViewSelection);
    }
    // Now destroy the second view.
    KitHelper::destroyView(nView2);
    Scheduler::ProcessEventsToIdle();
    CPPUNIT_ASSERT_EQUAL(static_cast<std::size_t>(1), KitHelper::getViewsCount(0));
    // Make sure that the graphic view selection on the first view is cleaned up.
    CPPUNIT_ASSERT(!aView1.m_bGraphicViewSelection);
}

CPPUNIT_TEST_FIXTURE(SwTiledRenderingTest, testViewLock)
{
    // Load a document that has a shape and create two views.
    SwXTextDocument* pXTextDocument = createDoc("shape.fodt");
    SwTestViewCallback aView1;
    KitHelper::createView();
    pXTextDocument->initializeForTiledRendering(cpo::uno::Sequence<beans::PropertyValue>());
    SwTestViewCallback aView2;

    // Begin text edit in the second view and assert that the first gets a lock
    // notification.
    SwWrtShell* pWrtShell = getSwDocShell()->GetWrtShell();
    SdrPage* pPage = pWrtShell->GetDoc()->getIDocumentDrawModelAccess().GetDrawModel()->GetPage(0);
    SdrObject* pObject = pPage->GetObj(0);
    SdrView* pView = pWrtShell->GetDrawView();
    aView1.m_bViewLock = false;
    pWrtShell->GetView().BeginTextEdit(pObject, pView->GetSdrPageView(), pWrtShell->GetWin());
    CPPUNIT_ASSERT(aView1.m_bViewLock);

    // End text edit in the second view, and assert that the lock is removed in
    // the first view.
    pWrtShell->EndTextEdit();
    CPPUNIT_ASSERT(!aView1.m_bViewLock);
}

CPPUNIT_TEST_FIXTURE(SwTiledRenderingTest, testTextEditViewInvalidations)
{
    // Load a document that has a shape and create two views.
    SwXTextDocument* pXTextDocument = createDoc("shape.fodt");
    SwTestViewCallback aView1;
    KitHelper::createView();
    pXTextDocument->initializeForTiledRendering(cpo::uno::Sequence<beans::PropertyValue>());
    SwTestViewCallback aView2;

    // Begin text edit in the second view.
    SwWrtShell* pWrtShell = getSwDocShell()->GetWrtShell();
    SdrPage* pPage = pWrtShell->GetDoc()->getIDocumentDrawModelAccess().GetDrawModel()->GetPage(0);
    SdrObject* pObject = pPage->GetObj(0);
    SdrView* pView = pWrtShell->GetDrawView();
    pWrtShell->GetView().BeginTextEdit(pObject, pView->GetSdrPageView(), pWrtShell->GetWin());
    emulateTyping(u"x");

    // Assert that both views are invalidated when pressing a key while in text edit.
    aView1.m_bTilesInvalidated = false;
    emulateTyping(u"y");

    CPPUNIT_ASSERT(aView1.m_bTilesInvalidated);

    pWrtShell->EndTextEdit();
}

CPPUNIT_TEST_FIXTURE(SwTiledRenderingTest, testUndoInvalidations)
{
    // Load a document and create two views.
    SwXTextDocument* pXTextDocument = createDoc("dummy.fodt");
    SwTestViewCallback aView1;
    int nView1 = KitHelper::getCurrentView();
    KitHelper::createView();
    pXTextDocument->initializeForTiledRendering(cpo::uno::Sequence<beans::PropertyValue>());
    SwTestViewCallback aView2;
    KitHelper::setView(nView1);

    // Insert a character the end of the document.
    SwWrtShell* pWrtShell = getSwDocShell()->GetWrtShell();
    pWrtShell->EndOfSection();
    emulateTyping(u"c");
    // ProcessEventsToIdle resets the view; set it again
    KitHelper::setView(nView1);
    SwShellCursor* pShellCursor = pWrtShell->getShellCursor(false);
    CPPUNIT_ASSERT_EQUAL(u"Aaa bbb.c"_ustr, pShellCursor->GetPoint()->GetNode().GetTextNode()->GetText());

    // Undo and assert that both views are invalidated.
    Scheduler::ProcessEventsToIdle();
    aView1.m_bTilesInvalidated = false;
    aView2.m_bTilesInvalidated = false;
    comphelper::dispatchCommand(u".uno:Undo"_ustr, {});
    Scheduler::ProcessEventsToIdle();
    CPPUNIT_ASSERT(aView1.m_bTilesInvalidated);
    // Undo was dispatched on the first view, this second view was not invalidated.
    CPPUNIT_ASSERT(aView2.m_bTilesInvalidated);
}

CPPUNIT_TEST_FIXTURE(SwTiledRenderingTest, testUndoLimiting)
{
    // Load a document and create two views.
    SwXTextDocument* pXTextDocument = createDoc("dummy.fodt");
    SwWrtShell* pWrtShell1 = getSwDocShell()->GetWrtShell();
    int nView1 = KitHelper::getCurrentView();
    int nView2 = KitHelper::createView();
    pXTextDocument->initializeForTiledRendering(cpo::uno::Sequence<beans::PropertyValue>());

    // Insert a character the end of the document in the second view.
    SwWrtShell* pWrtShell2 = getSwDocShell()->GetWrtShell();
    pWrtShell2->EndOfSection();
    emulateTyping(u"c");
    SwShellCursor* pShellCursor = pWrtShell2->getShellCursor(false);
    CPPUNIT_ASSERT_EQUAL(u"Aaa bbb.c"_ustr, pShellCursor->GetPoint()->GetNode().GetTextNode()->GetText());

    // Assert that the first view can't undo, but the second view can.
    CPPUNIT_ASSERT(!pWrtShell1->GetLastUndoInfo(nullptr, nullptr, &pWrtShell1->GetView()));
    CPPUNIT_ASSERT(pWrtShell2->GetLastUndoInfo(nullptr, nullptr, &pWrtShell2->GetView()));

    KitHelper::setView(nView1);
    SfxViewShell::Current()->setCOKitViewCallback(nullptr);
    KitHelper::setView(nView2);
    SfxViewShell::Current()->setCOKitViewCallback(nullptr);
}

CPPUNIT_TEST_FIXTURE(SwTiledRenderingTest, testUndoReordering)
{
    // Create two views and a document of 2 paragraphs.
    SwXTextDocument* pXTextDocument = createDoc();
    SwWrtShell* pWrtShell1 = getSwDocShell()->GetWrtShell();
    int nView1 = KitHelper::getCurrentView();
    int nView2 = KitHelper::createView();
    pXTextDocument->initializeForTiledRendering(cpo::uno::Sequence<beans::PropertyValue>());
    SwWrtShell* pWrtShell2 = getSwDocShell()->GetWrtShell();
    pWrtShell2->SplitNode();
    KitHelper::setView(nView1);
    pWrtShell1->SttEndDoc(/*bStt=*/true);
    SwTextNode* pTextNode1 = pWrtShell1->GetCursor()->GetPointNode().GetTextNode();
    // View 1 types into the first paragraph.
    emulateTyping(u"a");
    KitHelper::setView(nView2);
    pWrtShell2->SttEndDoc(/*bStt=*/false);
    SwTextNode* pTextNode2 = pWrtShell2->GetCursor()->GetPointNode().GetTextNode();
    // View 2 types into the second paragraph.
    emulateTyping(u"z");
    CPPUNIT_ASSERT_EQUAL(u"a"_ustr, pTextNode1->GetText());
    CPPUNIT_ASSERT_EQUAL(u"z"_ustr, pTextNode2->GetText());

    // When view 1 presses undo:
    KitHelper::setView(nView1);
    dispatchCommand(mxComponent, u".uno:Undo"_ustr, {});

    // Then make sure view 1's last undo action is invoked, out of order:
    // Without the accompanying fix in place, this test would have failed with:
    // - Expression: pTextNode1->GetText().isEmpty()
    // i.e. the "a" in the first paragraph was not removed.
    CPPUNIT_ASSERT(pTextNode1->GetText().isEmpty());
    // Last undo action is not invoked, as it belongs to view 2.
    CPPUNIT_ASSERT_EQUAL(u"z"_ustr, pTextNode2->GetText());
    KitHelper::setView(nView1);
    SfxViewShell::Current()->setCOKitViewCallback(nullptr);
    KitHelper::setView(nView2);
    SfxViewShell::Current()->setCOKitViewCallback(nullptr);
}

CPPUNIT_TEST_FIXTURE(SwTiledRenderingTest, testUndoReorderingRedo)
{
    // Create two views and a document of 2 paragraphs.
    SwXTextDocument* pXTextDocument = createDoc();
    SwWrtShell* pWrtShell1 = getSwDocShell()->GetWrtShell();
    int nView1 = KitHelper::getCurrentView();
    int nView2 = KitHelper::createView();
    pXTextDocument->initializeForTiledRendering(cpo::uno::Sequence<beans::PropertyValue>());
    SwWrtShell* pWrtShell2 = getSwDocShell()->GetWrtShell();
    pWrtShell2->SplitNode();
    KitHelper::setView(nView1);
    pWrtShell1->SttEndDoc(/*bStt=*/true);
    SwTextNode* pTextNode1 = pWrtShell1->GetCursor()->GetPointNode().GetTextNode();
    // View 1 types into the first paragraph, twice.
    emulateTyping(u"f");
    // Go to the start of the paragraph, to avoid grouping.
    pWrtShell1->SttEndDoc(/*bStt=*/true);
    emulateTyping(u"s");
    KitHelper::setView(nView2);
    pWrtShell2->SttEndDoc(/*bStt=*/false);
    SwTextNode* pTextNode2 = pWrtShell2->GetCursor()->GetPointNode().GetTextNode();
    // View 2 types into the second paragraph.
    emulateTyping(u"z");
    CPPUNIT_ASSERT_EQUAL(u"sf"_ustr, pTextNode1->GetText());
    CPPUNIT_ASSERT_EQUAL(u"z"_ustr, pTextNode2->GetText());

    // When view 1 presses undo, twice:
    KitHelper::setView(nView1);
    dispatchCommand(mxComponent, u".uno:Undo"_ustr, {});
    // First just s(econd) is erased:
    CPPUNIT_ASSERT_EQUAL(u"f"_ustr, pTextNode1->GetText());
    dispatchCommand(mxComponent, u".uno:Undo"_ustr, {});

    // Then make sure view 1's undo actions are invoked, out of order:
    // Without the accompanying fix in place, this test would have failed with:
    // - Expression: pTextNode1->GetText().isEmpty()
    // i.e. out of order undo was executed only once, not twice.
    CPPUNIT_ASSERT(pTextNode1->GetText().isEmpty());
    // The top undo action is not invoked, as it belongs to view 2.
    CPPUNIT_ASSERT_EQUAL(u"z"_ustr, pTextNode2->GetText());
    KitHelper::setView(nView1);
    SfxViewShell::Current()->setCOKitViewCallback(nullptr);
    KitHelper::setView(nView2);
    SfxViewShell::Current()->setCOKitViewCallback(nullptr);
}

CPPUNIT_TEST_FIXTURE(SwTiledRenderingTest, testUndoReorderingRedo2)
{
    // Create two views.
    SwXTextDocument* pXTextDocument = createDoc();
    SwWrtShell* pWrtShell1 = getSwDocShell()->GetWrtShell();
    int nView1 = KitHelper::getCurrentView();
    int nView2 = KitHelper::createView();
    pXTextDocument->initializeForTiledRendering(cpo::uno::Sequence<beans::PropertyValue>());
    SwWrtShell* pWrtShell2 = getSwDocShell()->GetWrtShell();

    // Type in the first view.
    KitHelper::setView(nView1);
    pWrtShell1->SttEndDoc(/*bStt=*/true);
    pXTextDocument->postKeyEvent(COKitKeyEventType::DOWN, 'f', 0);
    pXTextDocument->postKeyEvent(COKitKeyEventType::UP, 'f', 0);
    Scheduler::ProcessEventsToIdle();

    // Type to the same paragraph in the second view.
    KitHelper::setView(nView2);
    pWrtShell2->SttEndDoc(/*bStt=*/true);
    pXTextDocument->postKeyEvent(COKitKeyEventType::DOWN, 's', 0);
    pXTextDocument->postKeyEvent(COKitKeyEventType::UP, 's', 0);
    Scheduler::ProcessEventsToIdle();

    // Delete in the first view and undo.
    KitHelper::setView(nView1);
    pXTextDocument->postKeyEvent(COKitKeyEventType::DOWN, 0, awt::Key::BACKSPACE);
    pXTextDocument->postKeyEvent(COKitKeyEventType::UP, 0, awt::Key::BACKSPACE);
    Scheduler::ProcessEventsToIdle();
    dispatchCommand(mxComponent, u".uno:Undo"_ustr, {});
    Scheduler::ProcessEventsToIdle();

    // Query the undo state, now that a "delete" is on the redo stack and an "insert" belongs to the
    // view on the undo stack, so the types are different.
    SwUndoId nUndoId(SwUndoId::EMPTY);
    // Without the accompanying fix in place, this test would have failed with:
    // runtime error: downcast which does not point to an object of type 'const SwUndoInsert'
    // note: object is of type 'SwUndoDelete'
    // in an UBSan build.
    pWrtShell1->GetLastUndoInfo(nullptr, &nUndoId, &pWrtShell1->GetView());
}

CPPUNIT_TEST_FIXTURE(SwTiledRenderingTest, testUndoReorderingMulti)
{
    // Create two views and a document of 2 paragraphs.
    SwXTextDocument* pXTextDocument = createDoc();
    SwWrtShell* pWrtShell1 = getSwDocShell()->GetWrtShell();
    int nView1 = KitHelper::getCurrentView();
    int nView2 = KitHelper::createView();
    pXTextDocument->initializeForTiledRendering(cpo::uno::Sequence<beans::PropertyValue>());
    SwWrtShell* pWrtShell2 = getSwDocShell()->GetWrtShell();
    pWrtShell2->SplitNode();
    KitHelper::setView(nView1);
    pWrtShell1->SttEndDoc(/*bStt=*/true);
    SwTextNode* pTextNode1 = pWrtShell1->GetCursor()->GetPointNode().GetTextNode();
    // View 1 types into the first paragraph.
    emulateTyping(u"a");
    KitHelper::setView(nView2);
    pWrtShell2->SttEndDoc(/*bStt=*/false);
    SwTextNode* pTextNode2 = pWrtShell2->GetCursor()->GetPointNode().GetTextNode();
    // View 2 types into the second paragraph, twice.
    emulateTyping(u"x");
    // Go to the start of the paragraph, to avoid grouping.
    pWrtShell2->SttPara();
    emulateTyping(u"y");
    CPPUNIT_ASSERT_EQUAL(u"a"_ustr, pTextNode1->GetText());
    CPPUNIT_ASSERT_EQUAL(u"yx"_ustr, pTextNode2->GetText());

    // When view 1 presses undo:
    KitHelper::setView(nView1);
    dispatchCommand(mxComponent, u".uno:Undo"_ustr, {});

    // Then make sure view 1's undo action is invoked, out of order:
    // Without the accompanying fix in place, this test would have failed with:
    // - Expression: pTextNode1->GetText().isEmpty()
    // i.e. out of order undo was not executed, the first paragraph was still "a".
    CPPUNIT_ASSERT(pTextNode1->GetText().isEmpty());
    // The top 2 undo actions are not invoked, as they belong to view 2.
    CPPUNIT_ASSERT_EQUAL(u"yx"_ustr, pTextNode2->GetText());
    KitHelper::setView(nView1);
    SfxViewShell::Current()->setCOKitViewCallback(nullptr);
    KitHelper::setView(nView2);
    SfxViewShell::Current()->setCOKitViewCallback(nullptr);
}

CPPUNIT_TEST_FIXTURE(SwTiledRenderingTest, testUndoShapeLimiting)
{
    // Load a document and create a view.
    SwXTextDocument* pXTextDocument = createDoc("shape.fodt");
    SwWrtShell* pWrtShell1 = getSwDocShell()->GetWrtShell();
    int nView1 = KitHelper::getCurrentView();
    int nView2 = KitHelper::createView();
    pXTextDocument->initializeForTiledRendering(cpo::uno::Sequence<beans::PropertyValue>());
    SwWrtShell* pWrtShell2 = getSwDocShell()->GetWrtShell();

    // Start shape text in the second view.
    SdrPage* pPage = pWrtShell2->GetDoc()->getIDocumentDrawModelAccess().GetDrawModel()->GetPage(0);
    SdrObject* pObject = pPage->GetObj(0);
    SdrView* pView = pWrtShell2->GetDrawView();
    pWrtShell2->GetView().BeginTextEdit(pObject, pView->GetSdrPageView(), pWrtShell2->GetWin());
    emulateTyping(u"x");
    pWrtShell2->EndTextEdit();

    // Assert that the first view can't and the second view can undo the insertion.
    SwDoc* pDoc = getSwDocShell()->GetDoc();
    sw::UndoManager& rUndoManager = pDoc->GetUndoManager();
    rUndoManager.SetView(&pWrtShell1->GetView());
    // This was 1: first view could undo the change of the second view.
    CPPUNIT_ASSERT_EQUAL(static_cast<size_t>(0), rUndoManager.GetUndoActionCount());
    rUndoManager.SetView(&pWrtShell2->GetView());
    CPPUNIT_ASSERT_EQUAL(static_cast<size_t>(1), rUndoManager.GetUndoActionCount());

    rUndoManager.SetView(nullptr);

    KitHelper::setView(nView1);
    SfxViewShell::Current()->setCOKitViewCallback(nullptr);
    KitHelper::setView(nView2);
    SfxViewShell::Current()->setCOKitViewCallback(nullptr);
}

CPPUNIT_TEST_FIXTURE(SwTiledRenderingTest, testInsertFiles)
{
    // A media file and then a picture go in as one undo step.
    SwXTextDocument* pXTextDocument = createDoc("dummy.fodt");
    SwWrtShell* pWrtShell = getSwDocShell()->GetWrtShell();
    sw::UndoManager& rUndoManager = pWrtShell->GetDoc()->GetUndoManager();
    CPPUNIT_ASSERT_EQUAL(static_cast<size_t>(0), rUndoManager.GetUndoActionCount());

    pXTextDocument->insertFiles(
        { { m_directories.getURLFromSrc(u"sd/qa/unit/data/video-320x240.webm"),
            vcl::InsertFileKind::Media },
          { createFileURL(u"fill.png"), vcl::InsertFileKind::Graphic } });

    // Without the deselection in insertFiles the picture did not go in: the media object was
    // still selected.
    CPPUNIT_ASSERT_EQUAL(static_cast<size_t>(1), pWrtShell->GetFlyCount(FLYCNTTYPE_GRF));
    SdrPage* pPage = pWrtShell->GetDoc()->getIDocumentDrawModelAccess().GetDrawModel()->GetPage(0);
    bool bHasMedia = false;
    for (const rtl::Reference<SdrObject>& pObj : *pPage)
        bHasMedia = bHasMedia || dynamic_cast<SdrMediaObj*>(pObj.get()) != nullptr;
    CPPUNIT_ASSERT(bHasMedia);
    CPPUNIT_ASSERT_EQUAL(static_cast<size_t>(1), rUndoManager.GetUndoActionCount());
}

CPPUNIT_TEST_FIXTURE(SwTiledRenderingTest, testUndoDispatch)
{
    // Load a document and create two views.
    SwXTextDocument* pXTextDocument = createDoc("dummy.fodt");
    int nView1 = KitHelper::getCurrentView();
    KitHelper::createView();
    pXTextDocument->initializeForTiledRendering(cpo::uno::Sequence<beans::PropertyValue>());
    int nView2 = KitHelper::getCurrentView();

    // Insert a character in the first view.
    KitHelper::setView(nView1);
    emulateTyping(u"c");

    // Click before the first word in the second view.
    KitHelper::setView(nView2);
    SwWrtShell* pWrtShell = getSwDocShell()->GetWrtShell();
    SwShellCursor* pShellCursor = pWrtShell->getShellCursor(false);
    Point aStart = pShellCursor->GetSttPos();
    aStart.setX(aStart.getX() - 1000);
    pXTextDocument->postMouseEvent(COKitMouseEventType::BUTTONDOWN, aStart.getX(), aStart.getY(), 1, MOUSE_LEFT, 0);
    pXTextDocument->postMouseEvent(COKitMouseEventType::BUTTONUP, aStart.getX(), aStart.getY(), 1, MOUSE_LEFT, 0);
    Scheduler::ProcessEventsToIdle();
    uno::Reference<frame::XDesktop> xDesktop = frame::Desktop::create(comphelper::getProcessComponentContext());
    uno::Reference<frame::XFrame> xFrame2 = xDesktop->getActiveFrame();

    // Now switch back to the first view, and make sure that the active frame is updated.
    KitHelper::setView(nView1);
    uno::Reference<frame::XFrame> xFrame1 = xDesktop->getActiveFrame();
    // This failed: setView() did not update the active frame.
    CPPUNIT_ASSERT(xFrame1 != xFrame2);

    KitHelper::setView(nView1);
    SfxViewShell::Current()->setCOKitViewCallback(nullptr);
    KitHelper::setView(nView2);
    SfxViewShell::Current()->setCOKitViewCallback(nullptr);
}

CPPUNIT_TEST_FIXTURE(SwTiledRenderingTest, testUndoRepairDispatch)
{
    // Load a document and create two views.
    SwXTextDocument* pXTextDocument = createDoc("dummy.fodt");
    int nView1 = KitHelper::getCurrentView();
    KitHelper::createView();
    pXTextDocument->initializeForTiledRendering(cpo::uno::Sequence<beans::PropertyValue>());
    int nView2 = KitHelper::getCurrentView();

    // Insert a character in the first view.
    KitHelper::setView(nView1);
    emulateTyping(u"c");

    // Assert that by default the second view can't undo the action.
    KitHelper::setView(nView2);
    SwDoc* pDoc = getSwDocShell()->GetDoc();
    sw::UndoManager& rUndoManager = pDoc->GetUndoManager();
    CPPUNIT_ASSERT_EQUAL(static_cast<size_t>(1), rUndoManager.GetUndoActionCount());
    comphelper::dispatchCommand(u".uno:Undo"_ustr, {});
    Scheduler::ProcessEventsToIdle();
    CPPUNIT_ASSERT_EQUAL(static_cast<size_t>(1), rUndoManager.GetUndoActionCount());

    // But the same is allowed in repair mode.
    KitHelper::setView(nView2);
    CPPUNIT_ASSERT_EQUAL(static_cast<size_t>(1), rUndoManager.GetUndoActionCount());
    cpo::uno::Sequence<beans::PropertyValue> aPropertyValues(comphelper::InitPropertySequence(
                {
                {u"Repair"_ustr, cpo::uno::Any(true)}
                }));
    comphelper::dispatchCommand(u".uno:Undo"_ustr, aPropertyValues);
    Scheduler::ProcessEventsToIdle();
    // This was 1: repair mode couldn't undo the action, either.
    CPPUNIT_ASSERT_EQUAL(static_cast<size_t>(0), rUndoManager.GetUndoActionCount());

    KitHelper::setView(nView1);
    SfxViewShell::Current()->setCOKitViewCallback(nullptr);
    KitHelper::setView(nView2);
    SfxViewShell::Current()->setCOKitViewCallback(nullptr);
}

CPPUNIT_TEST_FIXTURE(SwTiledRenderingTest, testShapeTextUndoShells)
{
    // Load a document and create a view.
    createDoc("shape.fodt");
    sal_Int32 nView1 = KitHelper::getCurrentView();

    // Begin text edit.
    SwWrtShell* pWrtShell = getSwDocShell()->GetWrtShell();
    SdrPage* pPage = pWrtShell->GetDoc()->getIDocumentDrawModelAccess().GetDrawModel()->GetPage(0);
    SdrObject* pObject = pPage->GetObj(0);
    SdrView* pView = pWrtShell->GetDrawView();
    pWrtShell->GetView().BeginTextEdit(pObject, pView->GetSdrPageView(), pWrtShell->GetWin());
    emulateTyping(u"x");
    pWrtShell->EndTextEdit();

    // Make sure that the undo item remembers who created it.
    SwDoc* pDoc = getSwDocShell()->GetDoc();
    sw::UndoManager& rUndoManager = pDoc->GetUndoManager();
    CPPUNIT_ASSERT_EQUAL(size_t(1), rUndoManager.GetUndoActionCount());
    CPPUNIT_ASSERT_EQUAL(u"Edit text of Shape 'Shape1'"_ustr, rUndoManager.GetUndoActionComment(0));

    // This was -1: the view shell id for the undo action wasn't known.
    CPPUNIT_ASSERT_EQUAL(ViewShellId(nView1), rUndoManager.GetUndoAction()->GetViewShellId());
}

CPPUNIT_TEST_FIXTURE(SwTiledRenderingTest, testShapeTextUndoGroupShells)
{
    // Load a document and create a view.
    SwXTextDocument* pXTextDocument = createDoc("shape.fodt");
    SwTestViewCallback aView1;
    sal_Int32 nView1 = KitHelper::getCurrentView();

    // Begin text edit.
    SwWrtShell* pWrtShell = getSwDocShell()->GetWrtShell();
    SdrPage* pPage = pWrtShell->GetDoc()->getIDocumentDrawModelAccess().GetDrawModel()->GetPage(0);
    SdrObject* pObject = pPage->GetObj(0);
    SdrView* pView = pWrtShell->GetDrawView();
    pWrtShell->GetView().BeginTextEdit(pObject, pView->GetSdrPageView(), pWrtShell->GetWin());
    emulateTyping(u"x");
    pXTextDocument->postKeyEvent(COKitKeyEventType::DOWN, 0, awt::Key::BACKSPACE);
    pXTextDocument->postKeyEvent(COKitKeyEventType::UP, 0, awt::Key::BACKSPACE);
    Scheduler::ProcessEventsToIdle();

    // Make sure that the undo item remembers who created it.
    SwDoc* pDoc = getSwDocShell()->GetDoc();
    sw::UndoManager& rUndoManager = pDoc->GetUndoManager();
    CPPUNIT_ASSERT_EQUAL(size_t(0), rUndoManager.GetUndoActionCount());

    pWrtShell->EndTextEdit();
    pWrtShell->GetView().BeginTextEdit(pObject, pView->GetSdrPageView(), pWrtShell->GetWin());

    CPPUNIT_ASSERT_EQUAL(size_t(1), rUndoManager.GetUndoActionCount());
    CPPUNIT_ASSERT_EQUAL(u"Edit text of Shape 'Shape1'"_ustr, rUndoManager.GetUndoActionComment(0));

    // This was -1: the view shell id for the (top) undo list action wasn't known.
    CPPUNIT_ASSERT_EQUAL(ViewShellId(nView1), rUndoManager.GetUndoAction()->GetViewShellId());

    // Create an editeng text selection in the first view.
    EditView& rEditView = pView->GetTextEditOutlinerView()->GetEditView();
    emulateTyping(u"x");
    // 0th para, 0th char -> 0th para, 1st char.
    ESelection aWordSelection(0, 0, 0, 1);
    rEditView.SetSelection(aWordSelection);

    // Create a second view, and make sure that the new view sees the same
    // cursor position as the old one.
    KitHelper::createView();
    pXTextDocument->initializeForTiledRendering({});
    SwTestViewCallback aView2;
    // Difference was 935 twips, the new view didn't see the editeng cursor of
    // the old one. The new difference should be <1px, but here we deal with twips.
    CPPUNIT_ASSERT(std::abs(aView1.m_aOwnCursor.Top() - aView2.m_aViewCursor.Top()) < 10);
    // This was false, editeng text selection of the first view wasn't noticed
    // by the second view.
    CPPUNIT_ASSERT(aView2.m_bViewSelectionSet);
    // This was false, the new view wasn't aware of the shape text lock created
    // by the old view.
    CPPUNIT_ASSERT(aView2.m_bViewLock);
}

CPPUNIT_TEST_FIXTURE(SwTiledRenderingTest, testTrackChanges)
{
    // Load a document.
    createDoc("dummy.fodt");

    // Turn on track changes, type "zzz" at the end, and move to the start.
    uno::Reference<beans::XPropertySet> xPropertySet(mxComponent, uno::UNO_QUERY);
    xPropertySet->setPropertyValue(u"RecordChanges"_ustr, cpo::uno::Any(true));
    SwWrtShell* pWrtShell = getSwDocShell()->GetWrtShell();
    SwTestViewCallback aView(pWrtShell->GetSfxViewShell());
    pWrtShell->EndOfSection();
    pWrtShell->Insert(u"zzz"_ustr);
    pWrtShell->StartOfSection();

    // Get the redline just created
    const SwRedlineTable& rTable = pWrtShell->GetDoc()->getIDocumentRedlineAccess().GetRedlineTable();
    CPPUNIT_ASSERT_EQUAL(static_cast<SwRedlineTable::size_type>(1), rTable.size());
    SwRangeRedline* pRedline = rTable[0];

    // Reject the change by id, while the cursor does not cover the tracked change.
    cpo::uno::Sequence<beans::PropertyValue> aPropertyValues(comphelper::InitPropertySequence(
                {
                {u"RejectTrackedChange"_ustr, cpo::uno::Any(o3tl::narrowing<sal_uInt16>(pRedline->GetId()))}
                }));
    comphelper::dispatchCommand(u".uno:RejectTrackedChange"_ustr, aPropertyValues);
    Scheduler::ProcessEventsToIdle();

    // Assert that the reject was performed.
    SwShellCursor* pShellCursor = pWrtShell->getShellCursor(false);
    // This was 'Aaa bbb.zzz', the change wasn't rejected.
    CPPUNIT_ASSERT_EQUAL(u"Aaa bbb."_ustr, pShellCursor->GetPoint()->GetNode().GetTextNode()->GetText());
}

CPPUNIT_TEST_FIXTURE(SwTiledRenderingTest, testTrackChangesCallback)
{
    // Load a document.
    createDoc("dummy.fodt");
    SwWrtShell* pWrtShell = getSwDocShell()->GetWrtShell();
    setupCOKitViewCallback(pWrtShell->GetSfxViewShell());

    // Turn on track changes and type "x".
    uno::Reference<beans::XPropertySet> xPropertySet(mxComponent, uno::UNO_QUERY);
    xPropertySet->setPropertyValue(u"RecordChanges"_ustr, cpo::uno::Any(true));
    m_nRedlineTableSizeChanged = 0;
    pWrtShell->Insert(u"x"_ustr);

    // Assert that we get exactly one notification about the redline insert.
    // This was 0, as COKitCallbackType::REDLINE_TABLE_SIZE_CHANGED wasn't sent.
    CPPUNIT_ASSERT_EQUAL(1, m_nRedlineTableSizeChanged);

    CPPUNIT_ASSERT_EQUAL(-1, m_nTrackedChangeIndex);
    pWrtShell->Left(SwCursorSkipMode::Chars, /*bSelect=*/false, 1, /*bBasicCall=*/false);
    SfxItemSet aSet(pWrtShell->GetDoc()->GetAttrPool(), svl::Items<FN_REDLINE_ACCEPT_DIRECT, FN_REDLINE_ACCEPT_DIRECT>);
    SfxVoidItem aItem(FN_REDLINE_ACCEPT_DIRECT);
    aSet.Put(aItem);
    pWrtShell->GetView().GetState(aSet);
    // This failed, COKitCallbackType::STATE_CHANGED wasn't sent.
    CPPUNIT_ASSERT_EQUAL(0, m_nTrackedChangeIndex);
}

CPPUNIT_TEST_FIXTURE(SwTiledRenderingTest, testRedlineUpdateCallback)
{
    // Load a document.
    createDoc("dummy.fodt");
    SwWrtShell* pWrtShell = getSwDocShell()->GetWrtShell();
    setupCOKitViewCallback(pWrtShell->GetSfxViewShell());

    // Turn on track changes, type "xx" and delete the second one.
    uno::Reference<beans::XPropertySet> xPropertySet(mxComponent, uno::UNO_QUERY);
    xPropertySet->setPropertyValue(u"RecordChanges"_ustr, cpo::uno::Any(true));
    pWrtShell->Insert(u"xx"_ustr);
    m_nRedlineTableEntryModified = 0;
    pWrtShell->DelLeft();

    // Assert that we get exactly one notification about the redline update.
    // This was 0, as COKitCallbackType::REDLINE_TABLE_ENTRY_MODIFIED wasn't sent.
    CPPUNIT_ASSERT_EQUAL(1, m_nRedlineTableEntryModified);

    // Turn off the change tracking mode, make some modification to left of the
    // redline so that its position changes
    xPropertySet->setPropertyValue(u"RecordChanges"_ustr, cpo::uno::Any(false));
    pWrtShell->Left(SwCursorSkipMode::Chars, /*bSelect=*/false, 1, /*bBasicCall=*/false);
    pWrtShell->Insert(u"This text is left of the redline"_ustr);

    // Position of the redline has changed => Modify callback
    CPPUNIT_ASSERT_EQUAL(2, m_nRedlineTableEntryModified);

    pWrtShell->DelLeft();
    // Deletion also emits Modify callback
    CPPUNIT_ASSERT_EQUAL(3, m_nRedlineTableEntryModified);

    // Make changes to the right of the redline => no position change in redline
    pWrtShell->Right(SwCursorSkipMode::Chars, /*bSelect=*/false, 100/*Go enough right */, /*bBasicCall=*/false);
    pWrtShell->Insert(u"This text is right of the redline"_ustr);

    // No Modify callbacks
    CPPUNIT_ASSERT_EQUAL(3, m_nRedlineTableEntryModified);
}

CPPUNIT_TEST_FIXTURE(SwTiledRenderingTest, testRedlineNotificationPerChange)
{
    // Load a document.
    createDoc("dummy.fodt");
    SwWrtShell* pWrtShell = getSwDocShell()->GetWrtShell();
    setupCOKitViewCallback(pWrtShell->GetSfxViewShell());

    // Type a few words, then turn on track changes, so that rewriting them records a change of its
    // own for each rather than editing one insertion of the same author.
    pWrtShell->Insert(u"one two three four five six seven eight"_ustr);
    uno::Reference<beans::XPropertySet> xPropertySet(mxComponent, uno::UNO_QUERY);
    xPropertySet->setPropertyValue(u"RecordChanges"_ustr, cpo::uno::Any(true));

    // Rotate the case of all of it, which records each word as a change of its own.
    m_nRedlineTableSizeChanged = 0;
    m_nRedlineTableEntryModified = 0;
    pWrtShell->SelPara(nullptr);
    dispatchCommand(mxComponent, u".uno:ChangeCaseRotateCase"_ustr, {});

    // The client hears of every one of them
    const SwRedlineTable& rTable
        = pWrtShell->GetDoc()->getIDocumentRedlineAccess().GetRedlineTable();
    CPPUNIT_ASSERT_EQUAL(SwRedlineTable::size_type(18), rTable.size());
    CPPUNIT_ASSERT_EQUAL(18, m_nRedlineTableSizeChanged);

    // ... once the change is through, rather than once per text node update on the way. Without the
    // fix in place, this was 97, each one measuring a redline by formatting the layout in the
    // middle of the change that was moving it.
    CPPUNIT_ASSERT_EQUAL(0, m_nRedlineTableEntryModified);
}

static void addDarkLightThemes(const Color& rDarkColor, const Color& rLightColor)
{
    // Add a minimal dark scheme
    {
        svtools::EditableColorConfig aColorConfig;
        svtools::ColorConfigValue aValue;
        aValue.bIsVisible = true;
        aValue.nColor = rDarkColor;
        aColorConfig.SetColorValue(svtools::DOCCOLOR, aValue);
        aColorConfig.AddScheme(u"Dark"_ustr);
    }
    // Add a minimal light scheme
    {
        svtools::EditableColorConfig aColorConfig;
        svtools::ColorConfigValue aValue;
        aValue.bIsVisible = true;
        aValue.nColor = rLightColor;
        aColorConfig.SetColorValue(svtools::DOCCOLOR, aValue);
        aColorConfig.AddScheme(u"Light"_ustr);
    }
}

// Helper function to send a theme command with a named theme to the current view
static void dispatchThemeCommand(SwDocShell* pDocShell, const OUString& rCommand,
                                 const OUString& rThemeName)
{
    SwView* pView = pDocShell->GetView();
    uno::Reference<frame::XFrame> xFrame = pView->GetViewFrame().GetFrame().GetFrameInterface();
    cpo::uno::Sequence<beans::PropertyValue> aPropertyValues = comphelper::InitPropertySequence(
        {
            { u"NewTheme"_ustr, cpo::uno::Any(rThemeName) },
        }
    );
    comphelper::dispatchCommand(rCommand, xFrame, aPropertyValues);
}

CPPUNIT_TEST_FIXTURE(SwTiledRenderingTest, testGetViewRenderState)
{
    addDarkLightThemes(COL_BLACK, COL_WHITE);
    SwXTextDocument* pXTextDocument = createDoc();
    int nFirstViewId = KitHelper::getCurrentView();
    SwTestViewCallback aView1;
    {
        SwViewOption aViewOptions;
        aViewOptions.SetViewMetaChars(true);
        aViewOptions.SetOnlineSpell(true);
        getSwDocShell()->GetWrtShell()->ApplyViewOptions(aViewOptions);
    }
    CPPUNIT_ASSERT_EQUAL("PS;Default"_ostr, pXTextDocument->getViewRenderState());

    // Create a second view
    KitHelper::createView();
    int nSecondViewId = KitHelper::getCurrentView();
    SwTestViewCallback aView2;
    {
        // Give the second view different options
        SwViewOption aViewOptions;
        aViewOptions.SetViewMetaChars(false);
        aViewOptions.SetOnlineSpell(true);
        getSwDocShell()->GetWrtShell()->ApplyViewOptions(aViewOptions);
    }
    CPPUNIT_ASSERT_EQUAL("S;Default"_ostr, pXTextDocument->getViewRenderState());

    // Switch back to the first view, and check that the options string is the same
    KitHelper::setView(nFirstViewId);
    CPPUNIT_ASSERT_EQUAL("PS;Default"_ostr, pXTextDocument->getViewRenderState());

    // Switch back to the second view, and change to dark mode
    KitHelper::setView(nSecondViewId);
    {
        SwView* pView = getSwDocShell()->GetView();
        uno::Reference<frame::XFrame> xFrame = pView->GetViewFrame().GetFrame().GetFrameInterface();
        cpo::uno::Sequence<beans::PropertyValue> aPropertyValues = comphelper::InitPropertySequence({});
        comphelper::dispatchCommand(u".uno:ChangeTheme"_ustr, xFrame, aPropertyValues);
    }
    CPPUNIT_ASSERT_EQUAL("S;Dark"_ostr, pXTextDocument->getViewRenderState());
    // Switch back to the first view, and check that the options string is the same
    KitHelper::setView(nFirstViewId);
    CPPUNIT_ASSERT_EQUAL("PS;Default"_ostr, pXTextDocument->getViewRenderState());
}

// Helper function to get a tile to a bitmap
static Bitmap getTile(SwXTextDocument* pXTextDocument)
{
    size_t nCanvasSize = 1024;
    size_t nTileSize = 256;
    std::vector<unsigned char> aPixmap(nCanvasSize * nCanvasSize * 4, 0);
    ScopedVclPtrInstance<VirtualDevice> pDevice(DeviceFormat::WITHOUT_ALPHA);
    pDevice->SetBackground(Wallpaper(COL_TRANSPARENT));
    pDevice->SetOutputSizePixelScaleOffsetAndKitBuffer(Size(nCanvasSize, nCanvasSize),
            1.0, Point(), aPixmap.data());
    pXTextDocument->paintTile(*pDevice, nCanvasSize, nCanvasSize, 0, 0, 15360, 7680);
    pDevice->EnableMapMode(false);
    return pDevice->GetBitmap(Point(0, 0), Size(nTileSize, nTileSize));
}

// Helper function to get a tile to a bitmap and check the pixel color
static Color getTilePixelColor(SwXTextDocument* pXTextDocument, int nPixelX, int nPixelY)
{
    Bitmap aBitmap = getTile(pXTextDocument);
    BitmapScopedReadAccess pAccess(aBitmap);
    Color aActualColor(pAccess->GetPixel(nPixelX, nPixelY));
    return aActualColor;
}

// Helper function to count the pixels of a tile that are light, so that text painted in a light
// variant on a dark document background is counted and the background itself is not
static int countLightPixels(Bitmap aBitmap)
{
    const Size aSize = aBitmap.GetSizePixel();
    BitmapScopedReadAccess pAccess(aBitmap);
    int nCount = 0;
    for (tools::Long y = 0; y < aSize.Height(); ++y)
    {
        for (tools::Long x = 0; x < aSize.Width(); ++x)
        {
            if (!Color(pAccess->GetPixel(y, x)).IsDark())
                ++nCount;
        }
    }
    return nCount;
}

// Test that changing the theme in one view doesn't change it in the other view
CPPUNIT_TEST_FIXTURE(SwTiledRenderingTest, testThemeViewSeparation)
{
    Color aDarkColor(0x1c, 0x1c, 0x1c);
    addDarkLightThemes(aDarkColor, COL_WHITE);
    SwXTextDocument* pXTextDocument = createDoc();
    int nFirstViewId = KitHelper::getCurrentView();
    SwTestViewCallback aView1;
    // Set first view to light scheme
    {
        SwView* pView = getSwDocShell()->GetView();
        uno::Reference<frame::XFrame> xFrame = pView->GetViewFrame().GetFrame().GetFrameInterface();
        cpo::uno::Sequence<beans::PropertyValue> aPropertyValues = comphelper::InitPropertySequence(
            {
                { u"NewTheme"_ustr, cpo::uno::Any(u"Light"_ustr) },
            }
        );
        comphelper::dispatchCommand(u".uno:ChangeTheme"_ustr, xFrame, aPropertyValues);
    }
    // First view is in light scheme
    CPPUNIT_ASSERT_EQUAL(COL_WHITE, getTilePixelColor(pXTextDocument, 255, 255));
    // Create second view
    KitHelper::createView();
    int nSecondViewId = KitHelper::getCurrentView();
    SwTestViewCallback aView2;
    // Set second view to dark scheme
    {
        SwView* pView = getSwDocShell()->GetView();
        uno::Reference<frame::XFrame> xFrame = pView->GetViewFrame().GetFrame().GetFrameInterface();
        cpo::uno::Sequence<beans::PropertyValue> aPropertyValues = comphelper::InitPropertySequence(
            {
                { u"NewTheme"_ustr, cpo::uno::Any(u"Dark"_ustr) },
            }
        );
        comphelper::dispatchCommand(u".uno:ChangeTheme"_ustr, xFrame, aPropertyValues);
    }
    CPPUNIT_ASSERT_EQUAL(aDarkColor, getTilePixelColor(pXTextDocument, 255, 255));
    // First view still in light scheme
    KitHelper::setView(nFirstViewId);
    CPPUNIT_ASSERT_EQUAL(COL_WHITE, getTilePixelColor(pXTextDocument, 255, 255));
    // Second view still in dark scheme
    KitHelper::setView(nSecondViewId);
    CPPUNIT_ASSERT_EQUAL(aDarkColor, getTilePixelColor(pXTextDocument, 255, 255));
    // Switch second view back to light scheme
    {
        SwView* pView = getSwDocShell()->GetView();
        uno::Reference<frame::XFrame> xFrame = pView->GetViewFrame().GetFrame().GetFrameInterface();
        cpo::uno::Sequence<beans::PropertyValue> aPropertyValues = comphelper::InitPropertySequence(
            {
                { u"NewTheme"_ustr, cpo::uno::Any(u"Light"_ustr) },
            }
        );
        comphelper::dispatchCommand(u".uno:ChangeTheme"_ustr, xFrame, aPropertyValues);
    }
    // Now in light scheme
    CPPUNIT_ASSERT_EQUAL(COL_WHITE, getTilePixelColor(pXTextDocument, 255, 255));
}

// Test that changing the theme in one view doesn't change it in the other view
CPPUNIT_TEST_FIXTURE(SwTiledRenderingTest, testInvertBackgroundViewSeparation)
{
    Color aDarkColor(0x1c, 0x1c, 0x1c);
    addDarkLightThemes(aDarkColor, COL_WHITE);
    SwXTextDocument* pXTextDocument = createDoc();
    int nFirstViewId = KitHelper::getCurrentView();
    SwTestViewCallback aView1;
    // Set view to dark scheme
    {
        SwView* pView = getSwDocShell()->GetView();
        uno::Reference<frame::XFrame> xFrame = pView->GetViewFrame().GetFrame().GetFrameInterface();
        cpo::uno::Sequence<beans::PropertyValue> aPropertyValues = comphelper::InitPropertySequence(
            {
                { u"NewTheme"_ustr, cpo::uno::Any(u"Dark"_ustr) },
            }
        );
        comphelper::dispatchCommand(u".uno:ChangeTheme"_ustr, xFrame, aPropertyValues);
    }
    // First view is in dark scheme
    CPPUNIT_ASSERT_EQUAL(aDarkColor, getTilePixelColor(pXTextDocument, 255, 255));
    // Create second view
    KitHelper::createView();
    int nSecondViewId = KitHelper::getCurrentView();
    SwTestViewCallback aView2;
    // Set second view to dark scheme
    {
        SwView* pView = getSwDocShell()->GetView();
        uno::Reference<frame::XFrame> xFrame = pView->GetViewFrame().GetFrame().GetFrameInterface();
        cpo::uno::Sequence<beans::PropertyValue> aPropertyValues = comphelper::InitPropertySequence(
            {
                { u"NewTheme"_ustr, cpo::uno::Any(u"Dark"_ustr) },
            }
        );
        comphelper::dispatchCommand(u".uno:ChangeTheme"_ustr, xFrame, aPropertyValues);
    }
    CPPUNIT_ASSERT_EQUAL(aDarkColor, getTilePixelColor(pXTextDocument, 255, 255));

    // Set view 1 to invert document background
    KitHelper::setView(nFirstViewId);
    {
        SwView* pView = getSwDocShell()->GetView();
        uno::Reference<frame::XFrame> xFrame = pView->GetViewFrame().GetFrame().GetFrameInterface();
        cpo::uno::Sequence<beans::PropertyValue> aPropertyValues = comphelper::InitPropertySequence(
            {
                { u"NewTheme"_ustr, cpo::uno::Any(u"Light"_ustr) },
            }
        );
        comphelper::dispatchCommand(u".uno:InvertBackground"_ustr, xFrame, aPropertyValues);
    }
    // First view has inverted background
    CPPUNIT_ASSERT_EQUAL(COL_WHITE, getTilePixelColor(pXTextDocument, 255, 255));

    KitHelper::setView(nSecondViewId);
    // Second view still has regular background
    CPPUNIT_ASSERT_EQUAL(aDarkColor, getTilePixelColor(pXTextDocument, 255, 255));

    // Set view 2 to invert document background
    {
        SwView* pView = getSwDocShell()->GetView();
        uno::Reference<frame::XFrame> xFrame = pView->GetViewFrame().GetFrame().GetFrameInterface();
        cpo::uno::Sequence<beans::PropertyValue> aPropertyValues = comphelper::InitPropertySequence(
            {
                { u"NewTheme"_ustr, cpo::uno::Any(u"Light"_ustr) },
            }
        );
        comphelper::dispatchCommand(u".uno:InvertBackground"_ustr, xFrame, aPropertyValues);
    }
    // Second view has inverted background
    CPPUNIT_ASSERT_EQUAL(COL_WHITE, getTilePixelColor(pXTextDocument, 255, 255));

    KitHelper::setView(nFirstViewId);
    // First view still has inverted background
    CPPUNIT_ASSERT_EQUAL(COL_WHITE, getTilePixelColor(pXTextDocument, 255, 255));

    KitHelper::setView(nSecondViewId);
    // Set view 2 to regular document background
    {
        SwView* pView = getSwDocShell()->GetView();
        uno::Reference<frame::XFrame> xFrame = pView->GetViewFrame().GetFrame().GetFrameInterface();
        cpo::uno::Sequence<beans::PropertyValue> aPropertyValues = comphelper::InitPropertySequence(
            {
                { u"NewTheme"_ustr, cpo::uno::Any(u"Dark"_ustr) },
            }
        );
        comphelper::dispatchCommand(u".uno:InvertBackground"_ustr, xFrame, aPropertyValues);
    }
    // Second view has regular background
    CPPUNIT_ASSERT_EQUAL(aDarkColor, getTilePixelColor(pXTextDocument, 255, 255));

    KitHelper::setView(nFirstViewId);
    // First view still has inverted background
    CPPUNIT_ASSERT_EQUAL(COL_WHITE, getTilePixelColor(pXTextDocument, 255, 255));
}

// Test that the automatic font color of a shape being edited is resolved against the fill of
// that shape, not against the page background
CPPUNIT_TEST_FIXTURE(SwTiledRenderingTest, testShapeTextEditAutoColorOnDarkPage)
{
    Color aDarkColor(0x1c, 0x1c, 0x1c);
    addDarkLightThemes(aDarkColor, COL_WHITE);
    SwXTextDocument* pXTextDocument = createDoc("shape-with-text.fodt");

    // Give the document a dark page background
    {
        SwView* pSwView = getSwDocShell()->GetView();
        uno::Reference<frame::XFrame> xFrame
            = pSwView->GetViewFrame().GetFrame().GetFrameInterface();
        cpo::uno::Sequence<beans::PropertyValue> aPropertyValues
            = comphelper::InitPropertySequence({
                { u"NewTheme"_ustr, cpo::uno::Any(u"Dark"_ustr) },
            });
        comphelper::dispatchCommand(u".uno:ChangeTheme"_ustr, xFrame, aPropertyValues);
    }

    SwWrtShell* pWrtShell = getSwDocShell()->GetWrtShell();
    SdrPage* pPage = pWrtShell->GetDoc()->getIDocumentDrawModelAccess().GetDrawModel()->GetPage(0);
    SdrObject* pObject = pPage->GetObj(0);

    // Fill the shape with white
    pObject->SetMergedItem(XFillStyleItem(drawing::FillStyle_SOLID));
    pObject->SetMergedItem(XFillColorItem(OUString(), COL_WHITE));

    SdrView* pView = pWrtShell->GetDrawView();
    pView->SdrBeginTextEdit(pObject);
    CPPUNIT_ASSERT(pView->GetTextEditObject());

    // Render, so the text edit paint path picks the background to resolve the auto color against
    getTilePixelColor(pXTextDocument, 255, 255);

    // Without the accompanying fix this was COL_WHITE, i.e. white text on the white shape while
    // the shape was edited, turning dark only once text edit ended
    CPPUNIT_ASSERT_EQUAL(COL_BLACK,
                         pView->GetTextEditOutliner()->GetEditEngine().GetAutoColor());
}

// Test that changing the theme sends the document background color as COKitCallbackType::DOCUMENT_BACKGROUND_COLOR
CPPUNIT_TEST_FIXTURE(SwTiledRenderingTest, testThemeChangeBackgroundCallback)
{
    Color aDarkColor(0x1c, 0x1c, 0x1c);
    addDarkLightThemes(aDarkColor, COL_WHITE);
    createDoc();
    SwTestViewCallback aView;

    SwView* pView = getSwDocShell()->GetView();
    uno::Reference<frame::XFrame> xFrame = pView->GetViewFrame().GetFrame().GetFrameInterface();

    {
        cpo::uno::Sequence<beans::PropertyValue> aPropertyValues = comphelper::InitPropertySequence(
            {
                { u"NewTheme"_ustr, cpo::uno::Any(u"Dark"_ustr) },
            }
        );
        comphelper::dispatchCommand(u".uno:ChangeTheme"_ustr, xFrame, aPropertyValues);
    }
    CPPUNIT_ASSERT_EQUAL("1c1c1c"_ostr, aView.m_aDocColor);

    {
        cpo::uno::Sequence<beans::PropertyValue> aPropertyValues = comphelper::InitPropertySequence(
            {
                { u"NewTheme"_ustr, cpo::uno::Any(u"Light"_ustr) },
            }
        );
        comphelper::dispatchCommand(u".uno:ChangeTheme"_ustr, xFrame, aPropertyValues);
    }
    CPPUNIT_ASSERT_EQUAL("ffffff"_ostr, aView.m_aDocColor);
}

// Text with a dark color of its own is painted in a light variant once the document background is
// inverted, also when the color scheme of the view stays light
CPPUNIT_TEST_FIXTURE(SwTiledRenderingTest, testInvertedBackgroundLightensText)
{
    const Color aDarkColor(0x1c, 0x1c, 0x1c);
    addDarkLightThemes(aDarkColor, COL_WHITE);
    SwXTextDocument* pXTextDocument = createDoc();
    SwTestViewCallback aView;
    dispatchThemeCommand(getSwDocShell(), u".uno:ChangeTheme"_ustr, u"Light"_ustr);

    // An automatic color is resolved against the background and would stay readable on its own, so
    // the text needs a color of its own to show the mapping.
    SwWrtShell* pWrtShell = getSwDocShell()->GetWrtShell();
    pWrtShell->Insert(u"Lorem ipsum dolor sit amet"_ustr);
    pWrtShell->SelAll();
    pWrtShell->SetAttrItem(SvxColorItem(COL_BLACK, RES_CHRATR_COLOR));
    // Leave the text unselected, a selection is painted with colors of its own.
    pWrtShell->EndOfSection();
    Scheduler::ProcessEventsToIdle();

    SfxItemSet aSet(getSwDocShell()->GetDoc()->GetAttrPool(),
                    svl::Items<RES_CHRATR_COLOR, RES_CHRATR_COLOR>);
    pWrtShell->GetCursor()->GetPoint()->GetNode().GetTextNode()->GetParaAttr(aSet, 0, 1);
    CPPUNIT_ASSERT_EQUAL(COL_BLACK, aSet.Get(RES_CHRATR_COLOR).GetValue());

    // The document background is inverted on its own, the color scheme of the view stays light.
    dispatchThemeCommand(getSwDocShell(), u".uno:InvertBackground"_ustr, u"Dark"_ustr);
    CPPUNIT_ASSERT_EQUAL(aDarkColor, getTilePixelColor(pXTextDocument, 255, 255));

    // Without the fix the text kept its own black on the dark background, so the tile had no light
    // pixel at all.
    CPPUNIT_ASSERT(countLightPixels(getTile(pXTextDocument)) > 0);
}

// A table's default border is painted in a light variant once the document background is
// inverted, also when the color scheme of the view stays light.
CPPUNIT_TEST_FIXTURE(SwTiledRenderingTest, testInvertedBackgroundLightensTableBorder)
{
    const Color aDarkColor(0x1c, 0x1c, 0x1c);
    addDarkLightThemes(aDarkColor, COL_WHITE);
    SwXTextDocument* pXTextDocument = createDoc();
    SwTestViewCallback aView;
    dispatchThemeCommand(getSwDocShell(), u".uno:ChangeTheme"_ustr, u"Light"_ustr);

    // A table's default border color is a literal black, not an automatic color that would
    // already track the background on its own, so this needs that default to show the mapping.
    SwWrtShell* pWrtShell = getSwDocShell()->GetWrtShell();
    SwInsertTableOptions aTableOptions(SwInsertTableFlags::DefaultBorder, 0);
    pWrtShell->InsertTable(aTableOptions, 2, 2);
    Scheduler::ProcessEventsToIdle();

    // The document background is inverted on its own, the color scheme of the view stays light.
    dispatchThemeCommand(getSwDocShell(), u".uno:InvertBackground"_ustr, u"Dark"_ustr);
    CPPUNIT_ASSERT_EQUAL(aDarkColor, getTilePixelColor(pXTextDocument, 255, 255));

    // Without the fix the table's border kept its own black on the dark background, so the tile
    // had no light pixel at all.
    CPPUNIT_ASSERT(countLightPixels(getTile(pXTextDocument)) > 0);
}

CPPUNIT_TEST_FIXTURE(SwTiledRenderingTest, testSetViewGraphicSelection)
{
    // Load a document.
    SwXTextDocument* pXTextDocument = createDoc("frame.odt");
    int nView1 = KitHelper::getCurrentView();
    SwTestViewCallback aView1;
    // Create a second view, and switch back to the first view.
    KitHelper::createView();
    pXTextDocument->initializeForTiledRendering({});
    KitHelper::setView(nView1);

    // Mark the textframe in the first view.
    SwWrtShell* pWrtShell = getSwDocShell()->GetWrtShell();
    SdrPage* pPage = pWrtShell->GetDoc()->getIDocumentDrawModelAccess().GetDrawModel()->GetPage(0);
    SdrObject* pObject = pPage->GetObj(0);
    SdrView* pView = pWrtShell->GetDrawView();
    pView->MarkObj(pObject, pView->GetSdrPageView());
    CPPUNIT_ASSERT(aView1.m_bGraphicSelection);

    // Now start to switch to the second view (part of setView()).
    pWrtShell->ShellLoseFocus();
    // This failed, mark handles were hidden in the first view.
    CPPUNIT_ASSERT(!pView->areMarkHandlesHidden());
}

CPPUNIT_TEST_FIXTURE(SwTiledRenderingTest, testCreateViewGraphicSelection)
{
    // Load a document.
    createDoc("frame.odt");
    SwTestViewCallback aView1;

    // Mark the textframe in the first view.
    SwWrtShell* pWrtShell = getSwDocShell()->GetWrtShell();
    SdrPage* pPage = pWrtShell->GetDoc()->getIDocumentDrawModelAccess().GetDrawModel()->GetPage(0);
    SdrObject* pObject = pPage->GetObj(0);
    SdrView* pView = pWrtShell->GetDrawView();
    aView1.m_bGraphicSelection = true;
    pView->MarkObj(pObject, pView->GetSdrPageView());
    pWrtShell->HideCursor();
    CPPUNIT_ASSERT(aView1.m_bGraphicSelection);

    // Create a second view.
    KitHelper::createView();
    // This was false, creating a second view cleared the selection of the
    // first one.
    CPPUNIT_ASSERT(aView1.m_bGraphicSelection);

    // Make sure that the hidden text cursor isn't visible in the second view, either.
    SwTestViewCallback aView2(SfxViewShell::Current(),
            [](SwTestViewCallback& rView) { rView.m_bViewCursorVisible = true; });
    // This was true, the second view didn't get the visibility of the text
    // cursor of the first view.
    CPPUNIT_ASSERT(!aView2.m_bViewCursorVisible);
    // This was false, the second view didn't get the graphic selection of the
    // first view.
    CPPUNIT_ASSERT(aView2.m_bGraphicViewSelection);
}

CPPUNIT_TEST_FIXTURE(SwTiledRenderingTest, testCreateViewTextSelection)
{
    // Load a document.
    createDoc("dummy.fodt");
    SwTestViewCallback aView1;

    // Create a text selection:
    SwWrtShell* pWrtShell = getSwDocShell()->GetWrtShell();
    // Move the cursor into the second word.
    pWrtShell->Right(SwCursorSkipMode::Chars, /*bSelect=*/false, 5, /*bBasicCall=*/false);
    // Create a selection on the word.
    pWrtShell->SelWrd();
    SwShellCursor* pShellCursor = pWrtShell->getShellCursor(false);
    // Did we indeed manage to select the second word?
    CPPUNIT_ASSERT_EQUAL(u"bbb"_ustr, pShellCursor->GetText());

    // Create a second view.
    KitHelper::createView();

    // Make sure that the text selection is visible in the second view.
    SwTestViewCallback aView2;
    // This failed, the second view didn't get the text selection of the first view.
    CPPUNIT_ASSERT(!aView2.m_aViewSelection.isEmpty());
}

CPPUNIT_TEST_FIXTURE(SwTiledRenderingTest, testCreateViewCursorAtDocumentStart)
{
    // Given a document with three pages, where the cursor of the first view is on the last page:
    createDoc("3pages.odt");
    SwView* pView1 = getSwDocShell()->GetView();
    SwWrtShell& rWrtShell1 = pView1->GetWrtShell();
    rWrtShell1.SttEndDoc(/*bStt=*/false);
    sal_uInt16 nPhysicalPage = 0;
    sal_uInt16 nVirtualPage = 0;
    rWrtShell1.GetPageNum(nPhysicalPage, nVirtualPage);
    CPPUNIT_ASSERT_EQUAL(sal_uInt16(3), nPhysicalPage);

    // When a second view joins the document:
    KitHelper::createView();
    SwView* pView2 = dynamic_cast<SwView*>(SfxViewShell::Current());
    CPPUNIT_ASSERT(pView2);
    CPPUNIT_ASSERT(pView2 != pView1);

    // Then the cursor of the second view is on the first page, as it is in a view that loads the
    // document:
    pView2->GetWrtShell().GetPageNum(nPhysicalPage, nVirtualPage);
    // Without the fix in place, this was 3: the second view started at the cursor of the first.
    CPPUNIT_ASSERT_EQUAL(sal_uInt16(1), nPhysicalPage);

    // And the cursor of the first view stays on the last page:
    rWrtShell1.GetPageNum(nPhysicalPage, nVirtualPage);
    CPPUNIT_ASSERT_EQUAL(sal_uInt16(3), nPhysicalPage);
}

CPPUNIT_TEST_FIXTURE(SwTiledRenderingTest, testRedlineColors)
{
    // Load a document.
    SwXTextDocument* pXTextDocument = createDoc("dummy.fodt");

    // Turn on track changes, type "zzz" at the end.
    uno::Reference<beans::XPropertySet> xPropertySet(mxComponent, uno::UNO_QUERY);
    xPropertySet->setPropertyValue(u"RecordChanges"_ustr, cpo::uno::Any(true));
    SwWrtShell* pWrtShell = getSwDocShell()->GetWrtShell();
    pWrtShell->EndOfSection();
    pWrtShell->Insert(u"zzz"_ustr);

    // Assert that info about exactly one author is returned.
    tools::JsonWriter aJsonWriter;
    pXTextDocument->getTrackedChangeAuthors(aJsonWriter);
    std::stringstream aStream((std::string(aJsonWriter.finishAndGetAsOString())));
    boost::property_tree::ptree aTree;
    boost::property_tree::read_json(aStream, aTree);
    CPPUNIT_ASSERT_EQUAL(static_cast<size_t>(1), aTree.get_child("authors").size());
}

CPPUNIT_TEST_FIXTURE(SwTiledRenderingTest, testCommentEndTextEdit)
{
    // Create a document, type a character and remember the cursor position.
    SwXTextDocument* pXTextDocument = createDoc();
    SwTestViewCallback aView1;
    emulateTyping(u"x");
    tools::Rectangle aBodyCursor = aView1.m_aOwnCursor;

    // Create a comment and type a character there as well.
    const int nCtrlAltC = KEY_MOD1 + KEY_MOD2 + 512 + 'c' - 'a';
    pXTextDocument->postKeyEvent(COKitKeyEventType::DOWN, 'c', nCtrlAltC);
    pXTextDocument->postKeyEvent(COKitKeyEventType::UP, 'c', nCtrlAltC);
    emulateTyping(u"x");
    // End comment text edit by clicking in the body text area, and assert that
    // no unexpected cursor callbacks are emitted at origin (top left corner of
    // the document).
    aView1.m_bOwnCursorAtOrigin = false;
    pXTextDocument->postMouseEvent(COKitMouseEventType::BUTTONDOWN, aBodyCursor.Left(), aBodyCursor.Top(), 1, MOUSE_LEFT, 0);
    pXTextDocument->postMouseEvent(COKitMouseEventType::BUTTONUP, aBodyCursor.Left(), aBodyCursor.Top(), 1, MOUSE_LEFT, 0);
    Scheduler::ProcessEventsToIdle();
    // This failed, the cursor was at 0, 0 at some point during end text edit
    // of the comment.
    CPPUNIT_ASSERT(!aView1.m_bOwnCursorAtOrigin);

    // Hit enter and expect invalidation.
    Scheduler::ProcessEventsToIdle();
    aView1.m_bTilesInvalidated = false;
    pXTextDocument->postKeyEvent(COKitKeyEventType::DOWN, 0, KEY_RETURN);
    pXTextDocument->postKeyEvent(COKitKeyEventType::UP, 0, KEY_RETURN);
    Scheduler::ProcessEventsToIdle();
    CPPUNIT_ASSERT(aView1.m_bTilesInvalidated);
}

CPPUNIT_TEST_FIXTURE(SwTiledRenderingTest, testCommentInsert)
{
    // Load a document with an as-char image in it.
    createDoc("image-comment.odt");
    SwView* pView = getSwDocShell()->GetView();

    selectShape(1);

    // Add a comment.
    uno::Reference<frame::XFrame> xFrame = pView->GetViewFrame().GetFrame().GetFrameInterface();
    cpo::uno::Sequence<beans::PropertyValue> aPropertyValues = comphelper::InitPropertySequence(
            {
            {u"Text"_ustr, cpo::uno::Any(u"some text"_ustr)},
            {u"Author"_ustr, cpo::uno::Any(u"me"_ustr)},
            });
    SwTestViewCallback aView;
    comphelper::dispatchCommand(u".uno:InsertAnnotation"_ustr, xFrame, aPropertyValues);
    Scheduler::ProcessEventsToIdle();
    OString aAnchorPos(aView.m_aComment.get_child("anchorPos").get_value<std::string>());
    // Without the accompanying fix in place, this test would have failed with
    // - Expected: 1418, 1418, 0, 0
    // - Actual  : 1418, 1418, 1024, 1024
    // i.e. the anchor position was a non-empty rectangle.
    CPPUNIT_ASSERT_EQUAL("1418, 1418, 0, 0"_ostr, aAnchorPos);
}

CPPUNIT_TEST_FIXTURE(SwTiledRenderingTest, testCursorPosition)
{
    // Load a document and register a callback, should get an own cursor.
    SwXTextDocument* pXTextDocument = createDoc();
    SwTestViewCallback aView1;

    // Create a second view, so the first view gets a collaborative cursor.
    KitHelper::createView();
    pXTextDocument->initializeForTiledRendering({});
    SwTestViewCallback aView2;

    // Make sure the two are exactly the same.
    // This failed, own cursor was at '1418, 1418', collaborative cursor was at
    // '1425, 1425', due to pixel alignment.
    CPPUNIT_ASSERT_EQUAL(aView1.m_aOwnCursor.toString(), aView1.m_aViewCursor.toString());
}

CPPUNIT_TEST_FIXTURE(SwTiledRenderingTest, testPaintCallbacks)
{
    // Test that paintTile() never results in callbacks, which can cause a
    // paint <-> invalidate loop.

    // Load a document and register a callback for the first view.
    SwXTextDocument* pXTextDocument = createDoc();
    SwTestViewCallback aView1;

    // Create a second view and paint a tile on that second view.
    KitHelper::createView();
    int nCanvasWidth = 256;
    int nCanvasHeight = 256;
    std::vector<unsigned char> aBuffer(nCanvasWidth * nCanvasHeight * 4);
    ScopedVclPtrInstance<VirtualDevice> pDevice(DeviceFormat::WITHOUT_ALPHA);
    pDevice->SetOutputSizePixelScaleOffsetAndKitBuffer(Size(nCanvasWidth, nCanvasHeight), 1.0, Point(), aBuffer.data());
    // Make sure that painting a tile in the second view doesn't invoke
    // callbacks on the first view.
    aView1.m_bCalled = false;
    pXTextDocument->paintTile(*pDevice, nCanvasWidth, nCanvasHeight, /*nTilePosX=*/0, /*nTilePosY=*/0, /*nTileWidth=*/3840, /*nTileHeight=*/3840);
    CPPUNIT_ASSERT(!aView1.m_bCalled);
}

namespace
{
class TestResultListener : public cppu::WeakImplHelper<css::frame::XDispatchResultListener>
{
public:
    sal_uInt32 m_nDocRepair;

    TestResultListener()
        : m_nDocRepair(0)
    {
    }

    virtual void dispatchFinished(const css::frame::DispatchResultEvent& rEvent) override
    {
        if (rEvent.State == frame::DispatchResultState::SUCCESS)
        {
            rEvent.Result >>= m_nDocRepair;
        }
    }

    virtual void disposing(const css::lang::EventObject&) override {}
};
}

CPPUNIT_TEST_FIXTURE(SwTiledRenderingTest, testUndoRepairResult)
{
    // Load a document and create two views.
    SwXTextDocument* pXTextDocument = createDoc("dummy.fodt");
    int nView1 = KitHelper::getCurrentView();
    KitHelper::createView();
    rtl::Reference<TestResultListener> pResult2 = new TestResultListener();
    pXTextDocument->initializeForTiledRendering(cpo::uno::Sequence<beans::PropertyValue>());
    int nView2 = KitHelper::getCurrentView();

    // Insert a character in the second view.
    KitHelper::setView(nView2);
    emulateTyping(u"b");

    // Insert a character in the first view.
    KitHelper::setView(nView1);
    emulateTyping(u"a");

    // Assert that by default the second view can't undo the action.
    KitHelper::setView(nView2);
    comphelper::dispatchCommand(u".uno:Undo"_ustr, {}, pResult2);
    Scheduler::ProcessEventsToIdle();
    CPPUNIT_ASSERT_EQUAL(static_cast<sal_uInt32>(SID_REPAIRPACKAGE), pResult2->m_nDocRepair);

    KitHelper::setView(nView1);
    SfxViewShell::Current()->setCOKitViewCallback(nullptr);
    KitHelper::setView(nView2);
    SfxViewShell::Current()->setCOKitViewCallback(nullptr);
}

CPPUNIT_TEST_FIXTURE(SwTiledRenderingTest, testRedoRepairResult)
{
    // Load a document and create two views.
    SwXTextDocument* pXTextDocument = createDoc("dummy.fodt");
    int nView1 = KitHelper::getCurrentView();
    KitHelper::createView();
    rtl::Reference<TestResultListener> pResult2 = new TestResultListener();
    pXTextDocument->initializeForTiledRendering(cpo::uno::Sequence<beans::PropertyValue>());
    int nView2 = KitHelper::getCurrentView();

    // Insert a character in the second view.
    KitHelper::setView(nView2);
    emulateTyping(u"b");

    // Insert a character in the first view.
    KitHelper::setView(nView1);
    emulateTyping(u"a");

    comphelper::dispatchCommand(u".uno:Undo"_ustr, {}, pResult2);
    CPPUNIT_ASSERT_EQUAL(static_cast<sal_uInt32>(0), pResult2->m_nDocRepair);

    // Assert that by default the second view can't redo the action.
    KitHelper::setView(nView2);
    comphelper::dispatchCommand(u".uno:Redo"_ustr, {}, pResult2);
    Scheduler::ProcessEventsToIdle();
    CPPUNIT_ASSERT_EQUAL(static_cast<sal_uInt32>(SID_REPAIRPACKAGE), pResult2->m_nDocRepair);

    KitHelper::setView(nView1);
    SfxViewShell::Current()->setCOKitViewCallback(nullptr);
    KitHelper::setView(nView2);
    SfxViewShell::Current()->setCOKitViewCallback(nullptr);
}

namespace {

    void checkUndoRepairStates(SwXTextDocument* pXTextDocument, SwView* pView1, SwView* pView2)
    {
        SfxItemSet aItemSet1(pXTextDocument->GetDocShell()->GetDoc()->GetAttrPool(), svl::Items<SID_UNDO, SID_UNDO>);
        SfxItemSet aItemSet2(pXTextDocument->GetDocShell()->GetDoc()->GetAttrPool(), svl::Items<SID_UNDO, SID_UNDO>);
        // first view, undo enabled
        pView1->GetState(aItemSet1);
        CPPUNIT_ASSERT_EQUAL(SfxItemState::SET, aItemSet1.GetItemState(SID_UNDO));
        const SfxUInt32Item *pUnsetItem = dynamic_cast<const SfxUInt32Item*>(aItemSet1.GetItem(SID_UNDO));
        CPPUNIT_ASSERT(!pUnsetItem);
        // second view, undo conflict
        pView2->GetState(aItemSet2);
        CPPUNIT_ASSERT_EQUAL(SfxItemState::SET, aItemSet2.GetItemState(SID_UNDO));
        const SfxUInt32Item* pUInt32Item = dynamic_cast<const SfxUInt32Item*>(aItemSet2.GetItem(SID_UNDO));
        CPPUNIT_ASSERT(pUInt32Item);
        CPPUNIT_ASSERT_EQUAL(static_cast<sal_uInt32>(SID_REPAIRPACKAGE), pUInt32Item->GetValue());
    };

}

CPPUNIT_TEST_FIXTURE(SwTiledRenderingTest, testDisableUndoRepair)
{
    // Create two views.
    SwXTextDocument* pXTextDocument = createDoc("dummy.fodt");
    SwTestViewCallback aView1;
    SwView* pView1 = dynamic_cast<SwView*>(SfxViewShell::Current());
    CPPUNIT_ASSERT(pView1);
    int nView1 = KitHelper::getCurrentView();
    KitHelper::createView();
    SwTestViewCallback aView2;
    SwView* pView2 = dynamic_cast<SwView*>(SfxViewShell::Current());
    CPPUNIT_ASSERT(pView2);
    int nView2 = KitHelper::getCurrentView();

    {
        SfxItemSet aItemSet1(getSwDocShell()->GetDoc()->GetAttrPool(), svl::Items<SID_UNDO, SID_UNDO>);
        SfxItemSet aItemSet2(getSwDocShell()->GetDoc()->GetAttrPool(), svl::Items<SID_UNDO, SID_UNDO>);
        pView1->GetState(aItemSet1);
        CPPUNIT_ASSERT_EQUAL(SfxItemState::DISABLED, aItemSet1.GetItemState(SID_UNDO));
        pView2->GetState(aItemSet2);
        CPPUNIT_ASSERT_EQUAL(SfxItemState::DISABLED, aItemSet2.GetItemState(SID_UNDO));
    }

    // Insert a character in the first view.
    KitHelper::setView(nView1);
    emulateTyping(u"k");
    checkUndoRepairStates(pXTextDocument, pView1, pView2);

    // Insert a character in the second view.
    KitHelper::setView(nView2);
    emulateTyping(u"u");
    {
        SfxItemSet aItemSet1(getSwDocShell()->GetDoc()->GetAttrPool(), svl::Items<SID_UNDO, SID_UNDO>);
        SfxItemSet aItemSet2(getSwDocShell()->GetDoc()->GetAttrPool(), svl::Items<SID_UNDO, SID_UNDO>);
        // second view, undo enabled
        pView2->GetState(aItemSet2);
        CPPUNIT_ASSERT_EQUAL(SfxItemState::SET, aItemSet2.GetItemState(SID_UNDO));
        const SfxUInt32Item *pUnsetItem = dynamic_cast<const SfxUInt32Item*>(aItemSet2.GetItem(SID_UNDO));
        CPPUNIT_ASSERT(!pUnsetItem);
        // first view, undo conflict
        pView1->GetState(aItemSet1);
        CPPUNIT_ASSERT_EQUAL(SfxItemState::SET, aItemSet1.GetItemState(SID_UNDO));
        const SfxUInt32Item* pUInt32Item = dynamic_cast<const SfxUInt32Item*>(aItemSet1.GetItem(SID_UNDO));
        CPPUNIT_ASSERT(pUInt32Item);
        CPPUNIT_ASSERT_EQUAL(static_cast<sal_uInt32>(SID_REPAIRPACKAGE), pUInt32Item->GetValue());
    }

    // Insert a character in the first view.
    KitHelper::setView(nView1);
    emulateTyping(u"l");
    checkUndoRepairStates(pXTextDocument, pView1, pView2);
}

CPPUNIT_TEST_FIXTURE(SwTiledRenderingTest, testAllTrackedChanges)
{
    // Load a document.
    createDoc("dummy.fodt");

    uno::Reference<beans::XPropertySet> xPropSet(mxComponent, uno::UNO_QUERY);
    xPropSet->setPropertyValue(u"RecordChanges"_ustr, cpo::uno::Any(true));

    // view #1
    SwView* pView1 = dynamic_cast<SwView*>(SfxViewShell::Current());
    CPPUNIT_ASSERT(pView1);
    SwWrtShell* pWrtShell1 = pView1->GetWrtShellPtr();

    // view #2
    int nView1 = KitHelper::getCurrentView();
    int nView2 = KitHelper::createView();
    SwView* pView2 = dynamic_cast<SwView*>(SfxViewShell::Current());
    CPPUNIT_ASSERT(pView2);
    CPPUNIT_ASSERT(pView1 != pView2);
    SwWrtShell* pWrtShell2 = pView2->GetWrtShellPtr();
    // Insert text and reject all
    {
        pWrtShell1->StartOfSection();
        pWrtShell1->Insert(u"hxx"_ustr);

        pWrtShell2->EndOfSection();
        pWrtShell2->Insert(u"cxx"_ustr);
    }

    // Get the redline
    const SwRedlineTable& rTable = pWrtShell2->GetDoc()->getIDocumentRedlineAccess().GetRedlineTable();
    CPPUNIT_ASSERT_EQUAL(static_cast<SwRedlineTable::size_type>(2), rTable.size());
    {
        SfxVoidItem aItem(FN_REDLINE_REJECT_ALL);
        pView1->GetViewFrame().GetDispatcher()->ExecuteList(FN_REDLINE_REJECT_ALL,
                SfxCallMode::SYNCHRON, { &aItem });
    }

    // The reject all was performed.
    CPPUNIT_ASSERT_EQUAL(static_cast<SwRedlineTable::size_type>(0), rTable.size());
    {
        SwShellCursor* pShellCursor = pWrtShell1->getShellCursor(false);
        CPPUNIT_ASSERT_EQUAL(u"Aaa bbb."_ustr, pShellCursor->GetPoint()->GetNode().GetTextNode()->GetText());
    }

    // Insert text and accept all
    {
        pWrtShell1->StartOfSection();
        pWrtShell1->Insert(u"hyy"_ustr);

        pWrtShell2->EndOfSection();
        pWrtShell2->Insert(u"cyy"_ustr);
    }

    CPPUNIT_ASSERT_EQUAL(static_cast<SwRedlineTable::size_type>(2), rTable.size());
    {
        SfxVoidItem aItem(FN_REDLINE_ACCEPT_ALL);
        pView1->GetViewFrame().GetDispatcher()->ExecuteList(FN_REDLINE_ACCEPT_ALL,
                SfxCallMode::SYNCHRON, { &aItem });
    }

    // The accept all was performed
    CPPUNIT_ASSERT_EQUAL(static_cast<SwRedlineTable::size_type>(0), rTable.size());
    {
        SwShellCursor* pShellCursor = pWrtShell2->getShellCursor(false);
        CPPUNIT_ASSERT_EQUAL(u"hyyAaa bbb.cyy"_ustr, pShellCursor->GetPoint()->GetNode().GetTextNode()->GetText());
    }

    KitHelper::setView(nView1);
    SfxViewShell::Current()->setCOKitViewCallback(nullptr);
    KitHelper::setView(nView2);
    SfxViewShell::Current()->setCOKitViewCallback(nullptr);
}

CPPUNIT_TEST_FIXTURE(SwTiledRenderingTest, testDocumentRepair)
{
    // Create two views.
    createDoc("dummy.fodt");
    // view #1
    SfxViewShell* pView1 = SfxViewShell::Current();

    // view #2
    int nView1 = KitHelper::getCurrentView();
    KitHelper::createView();
    SfxViewShell* pView2 = SfxViewShell::Current();
    int nView2 = KitHelper::getCurrentView();
    CPPUNIT_ASSERT(pView1 != pView2);
    {
        std::unique_ptr<SfxBoolItem> pItem1;
        std::unique_ptr<SfxBoolItem> pItem2;
        pView1->GetViewFrame().GetBindings().QueryState(SID_DOC_REPAIR, pItem1);
        pView2->GetViewFrame().GetBindings().QueryState(SID_DOC_REPAIR, pItem2);
        CPPUNIT_ASSERT(pItem1);
        CPPUNIT_ASSERT(pItem2);
        CPPUNIT_ASSERT_EQUAL(false, pItem1->GetValue());
        CPPUNIT_ASSERT_EQUAL(false, pItem2->GetValue());
    }

    // Insert a character in the second view.
    KitHelper::setView(nView2);
    emulateTyping(u"u");
    {
        std::unique_ptr<SfxBoolItem> pItem1;
        std::unique_ptr<SfxBoolItem> pItem2;
        pView1->GetViewFrame().GetBindings().QueryState(SID_DOC_REPAIR, pItem1);
        pView2->GetViewFrame().GetBindings().QueryState(SID_DOC_REPAIR, pItem2);
        CPPUNIT_ASSERT(pItem1);
        CPPUNIT_ASSERT(pItem2);
        CPPUNIT_ASSERT_EQUAL(true, pItem1->GetValue());
        CPPUNIT_ASSERT_EQUAL(true, pItem2->GetValue());
    }

    KitHelper::setView(nView1);
    SfxViewShell::Current()->setCOKitViewCallback(nullptr);
    KitHelper::setView(nView2);
    SfxViewShell::Current()->setCOKitViewCallback(nullptr);
}

namespace {

    void checkPageHeaderOrFooter(const SfxViewShell* pViewShell, TypedWhichId<SfxStringListItem> nWhich, bool bValue)
    {
        cpo::uno::Sequence<OUString> aSeq;
        SfxPoolItemHolder aResult;
        pViewShell->GetDispatcher()->QueryState(nWhich, aResult);
        const SfxStringListItem* pListItem(static_cast<const SfxStringListItem*>(aResult.getItem()));
        CPPUNIT_ASSERT(pListItem);
        pListItem->GetStringList(aSeq);
        if (bValue)
        {
            CPPUNIT_ASSERT_EQUAL(sal_Int32(1), aSeq.getLength());
            CPPUNIT_ASSERT_EQUAL(u"Default Page Style"_ustr, aSeq[0]);
        }
        else
            CPPUNIT_ASSERT(!aSeq.hasElements());
    };

}

CPPUNIT_TEST_FIXTURE(SwTiledRenderingTest, testPageHeader)
{
    createDoc("dummy.fodt");
    SfxViewShell* pViewShell = SfxViewShell::Current();
    // Check Page Header State
    checkPageHeaderOrFooter(pViewShell, FN_INSERT_PAGEHEADER, false);
    // Insert Page Header
    {
        SfxStringItem aStyle(FN_INSERT_PAGEHEADER, u"Default Page Style"_ustr);
        SfxBoolItem aItem(FN_PARAM_1, true);
        pViewShell->GetDispatcher()->ExecuteList(FN_INSERT_PAGEHEADER, SfxCallMode::API | SfxCallMode::SYNCHRON, {&aStyle, &aItem});
    }
    // Check Page Header State
    checkPageHeaderOrFooter(pViewShell, FN_INSERT_PAGEHEADER, true);

    // Remove Page Header
    {
        SfxStringItem aStyle(FN_INSERT_PAGEHEADER, u"Default Page Style"_ustr);
        SfxBoolItem aItem(FN_PARAM_1, false);
        pViewShell->GetDispatcher()->ExecuteList(FN_INSERT_PAGEHEADER, SfxCallMode::API | SfxCallMode::SYNCHRON, {&aStyle, &aItem});
    }
    // Check Page Header State
    checkPageHeaderOrFooter(pViewShell, FN_INSERT_PAGEHEADER, false);
}

CPPUNIT_TEST_FIXTURE(SwTiledRenderingTest, testPageFooter)
{
    createDoc("dummy.fodt");
    SfxViewShell* pViewShell = SfxViewShell::Current();
    // Check Page Footer State
    checkPageHeaderOrFooter(pViewShell, FN_INSERT_PAGEFOOTER, false);
    // Insert Page Footer
    {
        SfxStringItem aPageStyle(FN_INSERT_PAGEFOOTER, u"Default Page Style"_ustr);
        SfxBoolItem aItem(FN_PARAM_1, true);
        pViewShell->GetDispatcher()->ExecuteList(FN_INSERT_PAGEFOOTER, SfxCallMode::API | SfxCallMode::SYNCHRON, {&aPageStyle, &aItem});
    }
    // Check Page Footer State
    checkPageHeaderOrFooter(pViewShell, FN_INSERT_PAGEFOOTER, true);

    // Remove Page Footer
    {
        SfxStringItem aPageStyle(FN_INSERT_PAGEFOOTER, u"Default Page Style"_ustr);
        SfxBoolItem aItem(FN_PARAM_1, false);
        pViewShell->GetDispatcher()->ExecuteList(FN_INSERT_PAGEFOOTER, SfxCallMode::API | SfxCallMode::SYNCHRON, {&aPageStyle, &aItem});
    }
    // Check Footer State
    checkPageHeaderOrFooter(pViewShell, FN_INSERT_PAGEFOOTER, false);
}

CPPUNIT_TEST_FIXTURE(SwTiledRenderingTest, testTdf115088)
{
    // We have three lines in the test document and we try to copy the second and third line
    // To the beginning of the document
    SwXTextDocument* pXTextDocument = createDoc("tdf115088.odt");

    // Select and copy second and third line
    pXTextDocument->postKeyEvent(COKitKeyEventType::DOWN, 0, KEY_HOME | KEY_MOD1);
    pXTextDocument->postKeyEvent(COKitKeyEventType::UP, 0, KEY_HOME | KEY_MOD1);
    pXTextDocument->postKeyEvent(COKitKeyEventType::DOWN, 0, KEY_DOWN);
    pXTextDocument->postKeyEvent(COKitKeyEventType::UP, 0, KEY_DOWN);
    pXTextDocument->postKeyEvent(COKitKeyEventType::DOWN, 0, KEY_DOWN | KEY_SHIFT);
    pXTextDocument->postKeyEvent(COKitKeyEventType::UP, 0, KEY_DOWN | KEY_SHIFT);
    pXTextDocument->postKeyEvent(COKitKeyEventType::DOWN, 0, KEY_RIGHT | KEY_SHIFT);
    pXTextDocument->postKeyEvent(COKitKeyEventType::UP, 0, KEY_RIGHT | KEY_SHIFT);
    Scheduler::ProcessEventsToIdle();
    comphelper::dispatchCommand(u".uno:Copy"_ustr, cpo::uno::Sequence<beans::PropertyValue>());

    // Move cursor to the beginning of the first line and paste
    pXTextDocument->postKeyEvent(COKitKeyEventType::DOWN, 0, KEY_HOME | KEY_MOD1);
    pXTextDocument->postKeyEvent(COKitKeyEventType::UP, 0, KEY_HOME | KEY_MOD1);
    Scheduler::ProcessEventsToIdle();
    comphelper::dispatchCommand(u".uno:PasteUnformatted"_ustr, cpo::uno::Sequence<beans::PropertyValue>());
    Scheduler::ProcessEventsToIdle();

    // Check the resulting text in the document. (it was 1Text\n1\n1\n1)
    CPPUNIT_ASSERT_EQUAL(u"1" SAL_NEWLINE_STRING "1Text" SAL_NEWLINE_STRING "1" SAL_NEWLINE_STRING
                         "1"_ustr, pXTextDocument->getText()->getString());
}

CPPUNIT_TEST_FIXTURE(SwTiledRenderingTest, testRedlineField)
{
    // Load a document.
    createDoc("dummy.fodt");
    SwWrtShell* pWrtShell = getSwDocShell()->GetWrtShell();

    // Turn on track changes and type "x".
    uno::Reference<beans::XPropertySet> xPropertySet(mxComponent, uno::UNO_QUERY);
    xPropertySet->setPropertyValue(u"RecordChanges"_ustr, cpo::uno::Any(true));

    SwDateTimeField aDate(static_cast<SwDateTimeFieldType*>(pWrtShell->GetFieldType(0, SwFieldIds::DateTime)));
    //aDate->SetDateTime(::DateTime(::DateTime::SYSTEM));
    pWrtShell->InsertField2(aDate);

    // Get the redline just created
    const SwRedlineTable& rTable = pWrtShell->GetDoc()->getIDocumentRedlineAccess().GetRedlineTable();
    CPPUNIT_ASSERT_EQUAL(static_cast<SwRedlineTable::size_type>(1), rTable.size());
    SwRangeRedline* pRedline = rTable[0];
    CPPUNIT_ASSERT(pRedline->GetDescr().indexOf(aDate.GetFieldName())!= -1);
}

#if !ENABLE_HEADLESS
CPPUNIT_TEST_FIXTURE(SwTiledRenderingTest, testIMESupport)
{
    SwXTextDocument* pXTextDocument = createDoc("dummy.fodt");
    VclPtr<vcl::Window> pDocWindow = pXTextDocument->getDocWindow();

    SwView* pView = dynamic_cast<SwView*>(SfxViewShell::Current());
    assert(pView);
    SwWrtShell* pWrtShell = pView->GetWrtShellPtr();

    // sequence of chinese IME compositions when 'nihao' is typed in an IME
    const std::vector<OString> aUtf8Inputs{ "年"_ostr, "你"_ostr, "你好"_ostr, "你哈"_ostr, "你好"_ostr, "你好"_ostr };
    std::vector<OUString> aInputs;
    std::transform(aUtf8Inputs.begin(), aUtf8Inputs.end(),
            std::back_inserter(aInputs), [](OString aInput) {
            return OUString::fromUtf8(aInput);
            });
    for (const auto& aInput: aInputs)
    {
        pDocWindow->PostExtTextInputEvent(VclEventId::ExtTextInput, aInput);
    }
    pDocWindow->PostExtTextInputEvent(VclEventId::EndExtTextInput, u""_ustr);

    // the cursor should be at position 2nd
    SwShellCursor* pShellCursor = pWrtShell->getShellCursor(false);
    CPPUNIT_ASSERT_EQUAL(static_cast<sal_Int32>(2), pShellCursor->GetPoint()->GetContentIndex());

    // content contains only the last IME composition, not all
    CPPUNIT_ASSERT_EQUAL(OUString(aInputs[aInputs.size() - 1] + "Aaa bbb."), pShellCursor->GetPoint()->GetNode().GetTextNode()->GetText());
}
#endif

CPPUNIT_TEST_FIXTURE(SwTiledRenderingTest, testIMEFormattingAtEndOfParagraph)
{
    SwXTextDocument* pXTextDocument = createDoc("dummy.fodt");
    VclPtr<vcl::Window> pDocWindow = pXTextDocument->getDocWindow();

    SwView* pView = dynamic_cast<SwView*>(SfxViewShell::Current());
    assert(pView);
    SwWrtShell* pWrtShell = pView->GetWrtShellPtr();

    // delete all characters

    for (int i = 0; i < 9; i++)
    {
        pXTextDocument->postKeyEvent(COKitKeyEventType::DOWN, 0, KEY_DELETE);
        pXTextDocument->postKeyEvent(COKitKeyEventType::UP, 0, KEY_DELETE);
    }

    Scheduler::ProcessEventsToIdle();

    pDocWindow->PostExtTextInputEvent(VclEventId::ExtTextInput, u"a"_ustr);
    pDocWindow->PostExtTextInputEvent(VclEventId::EndExtTextInput, u""_ustr);

    // status: "a"

    comphelper::dispatchCommand(u".uno:Bold"_ustr, cpo::uno::Sequence<beans::PropertyValue>());
    Scheduler::ProcessEventsToIdle();

    pDocWindow->PostExtTextInputEvent(VclEventId::ExtTextInput, u"b"_ustr);
    pDocWindow->PostExtTextInputEvent(VclEventId::EndExtTextInput, u""_ustr);

    pXTextDocument->postKeyEvent(COKitKeyEventType::DOWN, 0, KEY_RETURN);
    pXTextDocument->postKeyEvent(COKitKeyEventType::UP, 0, KEY_RETURN);
    Scheduler::ProcessEventsToIdle();

    // status: "a<bold>b</bold>\n"

    pDocWindow->PostExtTextInputEvent(VclEventId::ExtTextInput, u"a"_ustr);
    pDocWindow->PostExtTextInputEvent(VclEventId::EndExtTextInput, u""_ustr);

    std::unique_ptr<SvxWeightItem> pWeightItem;
    pView->GetViewFrame().GetBindings().QueryState(SID_ATTR_CHAR_WEIGHT, pWeightItem);
    CPPUNIT_ASSERT(pWeightItem);

    CPPUNIT_ASSERT_EQUAL(FontWeight::WEIGHT_BOLD, pWeightItem->GetWeight());

    pXTextDocument->postKeyEvent(COKitKeyEventType::DOWN, 0, KEY_RETURN);
    pXTextDocument->postKeyEvent(COKitKeyEventType::UP, 0, KEY_RETURN);
    Scheduler::ProcessEventsToIdle();

    // status: "a<bold>b</bold>\n
    //          <bold>a</bold>\n"

    comphelper::dispatchCommand(u".uno:Bold"_ustr, cpo::uno::Sequence<beans::PropertyValue>());
    Scheduler::ProcessEventsToIdle();

    pDocWindow->PostExtTextInputEvent(VclEventId::ExtTextInput, u"b"_ustr);
    pDocWindow->PostExtTextInputEvent(VclEventId::EndExtTextInput, u""_ustr);

    std::unique_ptr<SvxWeightItem> pWeightItem2;
    pView->GetViewFrame().GetBindings().QueryState(SID_ATTR_CHAR_WEIGHT, pWeightItem2);
    CPPUNIT_ASSERT(pWeightItem2);

    CPPUNIT_ASSERT_EQUAL(FontWeight::WEIGHT_NORMAL, pWeightItem2->GetWeight());

    // status: "a<bold>b</bold>\n
    //          <bold>a</bold>\n"
    //          b"

    comphelper::dispatchCommand(u".uno:Bold"_ustr, cpo::uno::Sequence<beans::PropertyValue>());
    Scheduler::ProcessEventsToIdle();

    pDocWindow->PostExtTextInputEvent(VclEventId::ExtTextInput, u"a"_ustr);
    pDocWindow->PostExtTextInputEvent(VclEventId::EndExtTextInput, u""_ustr);

    std::unique_ptr<SvxWeightItem> pWeightItem3;
    pView->GetViewFrame().GetBindings().QueryState(SID_ATTR_CHAR_WEIGHT, pWeightItem3);
    CPPUNIT_ASSERT(pWeightItem3);

    CPPUNIT_ASSERT_EQUAL(FontWeight::WEIGHT_BOLD, pWeightItem3->GetWeight());

    comphelper::dispatchCommand(u".uno:Bold"_ustr, cpo::uno::Sequence<beans::PropertyValue>());
    Scheduler::ProcessEventsToIdle();

    pDocWindow->PostExtTextInputEvent(VclEventId::ExtTextInput, u"b"_ustr);
    pDocWindow->PostExtTextInputEvent(VclEventId::EndExtTextInput, u""_ustr);

    std::unique_ptr<SvxWeightItem> pWeightItem4;
    pView->GetViewFrame().GetBindings().QueryState(SID_ATTR_CHAR_WEIGHT, pWeightItem4);
    CPPUNIT_ASSERT(pWeightItem4);

    CPPUNIT_ASSERT_EQUAL(FontWeight::WEIGHT_NORMAL, pWeightItem4->GetWeight());

    // status: "a<bold>b</bold>\n
    //          <bold>a</bold>\n"
    //          b<bold>a</bold>b"

    // the cursor should be at position 3rd
    SwShellCursor* pShellCursor = pWrtShell->getShellCursor(false);
    CPPUNIT_ASSERT_EQUAL(static_cast<sal_Int32>(3), pShellCursor->GetPoint()->GetContentIndex());

    // check the content
    CPPUNIT_ASSERT_EQUAL(u"bab"_ustr, pShellCursor->GetPoint()->GetNode().GetTextNode()->GetText());

    // check the actual weight format of the text
    SvxWeightItem aBoldWeightItem(WEIGHT_BOLD, RES_CHRATR_WEIGHT);
    SfxItemSet aSet(getSwDocShell()->GetDoc()->GetAttrPool(), svl::Items<RES_CHRATR_WEIGHT, RES_CHRATR_WEIGHT>);
    pShellCursor->GetPoint()->GetNode().GetTextNode()->GetParaAttr(aSet, 0, 1);
    SfxPoolItem const* pPoolItem = aSet.GetItem(RES_CHRATR_WEIGHT);
    CPPUNIT_ASSERT(*pPoolItem != aBoldWeightItem); // b not bold
    aSet.ClearItem();
    pShellCursor->GetPoint()->GetNode().GetTextNode()->GetParaAttr(aSet, 1, 2);
    pPoolItem = aSet.GetItem(RES_CHRATR_WEIGHT);
    CPPUNIT_ASSERT(pPoolItem->operator==(aBoldWeightItem)); // a bold
    aSet.ClearItem();
    pShellCursor->GetPoint()->GetNode().GetTextNode()->GetParaAttr(aSet, 2, 3);
    pPoolItem = aSet.GetItem(RES_CHRATR_WEIGHT);
    CPPUNIT_ASSERT(*pPoolItem != aBoldWeightItem); // b not bold
}

CPPUNIT_TEST_FIXTURE(SwTiledRenderingTest, testIMEFormattingAfterHeader)
{
    SwXTextDocument* pXTextDocument = createDoc("dummy.fodt");
    VclPtr<vcl::Window> pDocWindow = pXTextDocument->getDocWindow();

    SwView* pView = dynamic_cast<SwView*>(SfxViewShell::Current());
    assert(pView);

    // delete all characters

    comphelper::dispatchCommand(u".uno:SelectAll"_ustr, cpo::uno::Sequence<beans::PropertyValue>());
    Scheduler::ProcessEventsToIdle();

    pXTextDocument->postKeyEvent(COKitKeyEventType::DOWN, 0, KEY_DELETE);
    pXTextDocument->postKeyEvent(COKitKeyEventType::UP, 0, KEY_DELETE);

    Scheduler::ProcessEventsToIdle();

    pDocWindow->PostExtTextInputEvent(VclEventId::ExtTextInput, u"a"_ustr);
    pDocWindow->PostExtTextInputEvent(VclEventId::EndExtTextInput, u""_ustr);

    pXTextDocument->postKeyEvent(COKitKeyEventType::DOWN, 0, KEY_RETURN);
    pXTextDocument->postKeyEvent(COKitKeyEventType::UP, 0, KEY_RETURN);
    Scheduler::ProcessEventsToIdle();

    // status: "a\n"

    comphelper::dispatchCommand(
        u".uno:StyleApply?Style:string=Heading 2&FamilyName:string=ParagraphStyles"_ustr,
        cpo::uno::Sequence<beans::PropertyValue>());
    Scheduler::ProcessEventsToIdle();

    pDocWindow->PostExtTextInputEvent(VclEventId::ExtTextInput, u"b"_ustr);
    pDocWindow->PostExtTextInputEvent(VclEventId::EndExtTextInput, u""_ustr);

    pDocWindow->PostExtTextInputEvent(VclEventId::ExtTextInput, u"b"_ustr);
    pDocWindow->PostExtTextInputEvent(VclEventId::EndExtTextInput, u""_ustr);
    Scheduler::ProcessEventsToIdle();

    std::unique_ptr<SvxWeightItem> pWeightItem;
    pView->GetViewFrame().GetBindings().QueryState(SID_ATTR_CHAR_WEIGHT, pWeightItem);
    CPPUNIT_ASSERT(pWeightItem);

    CPPUNIT_ASSERT_EQUAL(FontWeight::WEIGHT_BOLD, pWeightItem->GetWeight());

    pXTextDocument->postKeyEvent(COKitKeyEventType::DOWN, 0, KEY_RETURN);
    pXTextDocument->postKeyEvent(COKitKeyEventType::UP, 0, KEY_RETURN);
    Scheduler::ProcessEventsToIdle();

    // status: "a\n
    //          <h2>bb</h2>\n"

    pDocWindow->PostExtTextInputEvent(VclEventId::ExtTextInput, u"c"_ustr);
    pDocWindow->PostExtTextInputEvent(VclEventId::EndExtTextInput, u""_ustr);
    Scheduler::ProcessEventsToIdle();

    // status: "a\n
    //          <h2>bb</h2>\n"
    //          c"

    std::unique_ptr<SvxWeightItem> pWeightItem2;
    pView->GetViewFrame().GetBindings().QueryState(SID_ATTR_CHAR_WEIGHT, pWeightItem2);
    CPPUNIT_ASSERT(pWeightItem2);

    CPPUNIT_ASSERT_EQUAL(FontWeight::WEIGHT_NORMAL, pWeightItem2->GetWeight());
}

CPPUNIT_TEST_FIXTURE(SwTiledRenderingTest, testSplitNodeRedlineCallback)
{
    // Load a document.
    SwXTextDocument* pXTextDocument = createDoc("splitnode_redline_callback.fodt");
    SwWrtShell* pWrtShell = getSwDocShell()->GetWrtShell();
    setupCOKitViewCallback(pWrtShell->GetSfxViewShell());

    // 1. test case
    // Move cursor between the two tracked changes
    pXTextDocument->postKeyEvent(COKitKeyEventType::DOWN, 0, KEY_DOWN);
    pXTextDocument->postKeyEvent(COKitKeyEventType::UP, 0, KEY_DOWN);
    pXTextDocument->postKeyEvent(COKitKeyEventType::DOWN, 0, KEY_DOWN);
    pXTextDocument->postKeyEvent(COKitKeyEventType::UP, 0, KEY_DOWN);
    pXTextDocument->postKeyEvent(COKitKeyEventType::DOWN, 0, KEY_DOWN);
    pXTextDocument->postKeyEvent(COKitKeyEventType::UP, 0, KEY_DOWN);
    pXTextDocument->postKeyEvent(COKitKeyEventType::DOWN, 0, KEY_DOWN);
    pXTextDocument->postKeyEvent(COKitKeyEventType::UP, 0, KEY_DOWN);
    pXTextDocument->postKeyEvent(COKitKeyEventType::DOWN, 0, KEY_DOWN);
    pXTextDocument->postKeyEvent(COKitKeyEventType::UP, 0, KEY_DOWN);
    Scheduler::ProcessEventsToIdle();

    // Add a new line
    m_nRedlineTableEntryModified = 0;
    pXTextDocument->postKeyEvent(COKitKeyEventType::DOWN, 0, KEY_RETURN);
    pXTextDocument->postKeyEvent(COKitKeyEventType::UP, 0, KEY_RETURN);
    Scheduler::ProcessEventsToIdle();

    // Assert that we get a notification about redline modification
    // The redline after the inserted node gets a different vertical position
    CPPUNIT_ASSERT_EQUAL(1, m_nRedlineTableEntryModified);

    // 2. test case
    // Move cursor back to the first line, so adding new line will affect both tracked changes
    pXTextDocument->postKeyEvent(COKitKeyEventType::DOWN, 0, KEY_HOME | KEY_MOD1);
    pXTextDocument->postKeyEvent(COKitKeyEventType::UP, 0, KEY_HOME | KEY_MOD1);
    Scheduler::ProcessEventsToIdle();

    // Add a new line
    m_nRedlineTableEntryModified = 0;
    pXTextDocument->postKeyEvent(COKitKeyEventType::DOWN, 0, KEY_RETURN);
    pXTextDocument->postKeyEvent(COKitKeyEventType::UP, 0, KEY_RETURN);
    Scheduler::ProcessEventsToIdle();
    CPPUNIT_ASSERT_EQUAL(2, m_nRedlineTableEntryModified);

    // 3. test case
    // Move cursor to the end of the document, so adding a new line won't affect any tracked changes
    pXTextDocument->postKeyEvent(COKitKeyEventType::DOWN, 0, KEY_END | KEY_MOD1);
    pXTextDocument->postKeyEvent(COKitKeyEventType::UP, 0, KEY_END | KEY_MOD1);
    Scheduler::ProcessEventsToIdle();

    // Add a new line
    m_nRedlineTableEntryModified = 0;
    pXTextDocument->postKeyEvent(COKitKeyEventType::DOWN, 0, KEY_RETURN);
    pXTextDocument->postKeyEvent(COKitKeyEventType::UP, 0, KEY_RETURN);
    Scheduler::ProcessEventsToIdle();
    CPPUNIT_ASSERT_EQUAL(0, m_nRedlineTableEntryModified);
}

CPPUNIT_TEST_FIXTURE(SwTiledRenderingTest, testDeleteNodeRedlineCallback)
{
    // Load a document.
    SwXTextDocument* pXTextDocument = createDoc("removenode_redline_callback.fodt");
    SwWrtShell* pWrtShell = getSwDocShell()->GetWrtShell();
    setupCOKitViewCallback(pWrtShell->GetSfxViewShell());

    // 1. test case
    // Move cursor between the two tracked changes
    pXTextDocument->postKeyEvent(COKitKeyEventType::DOWN, 0, KEY_DOWN);
    pXTextDocument->postKeyEvent(COKitKeyEventType::UP, 0, KEY_DOWN);
    pXTextDocument->postKeyEvent(COKitKeyEventType::DOWN, 0, KEY_DOWN);
    pXTextDocument->postKeyEvent(COKitKeyEventType::UP, 0, KEY_DOWN);
    pXTextDocument->postKeyEvent(COKitKeyEventType::DOWN, 0, KEY_DOWN);
    pXTextDocument->postKeyEvent(COKitKeyEventType::UP, 0, KEY_DOWN);
    pXTextDocument->postKeyEvent(COKitKeyEventType::DOWN, 0, KEY_DOWN);
    pXTextDocument->postKeyEvent(COKitKeyEventType::UP, 0, KEY_DOWN);
    pXTextDocument->postKeyEvent(COKitKeyEventType::DOWN, 0, KEY_DOWN);
    pXTextDocument->postKeyEvent(COKitKeyEventType::UP, 0, KEY_DOWN);
    Scheduler::ProcessEventsToIdle();

    // Remove one (empty) line
    m_nRedlineTableEntryModified = 0;
    pXTextDocument->postKeyEvent(COKitKeyEventType::DOWN, 0, KEY_DELETE);
    pXTextDocument->postKeyEvent(COKitKeyEventType::UP, 0, KEY_DELETE);
    Scheduler::ProcessEventsToIdle();

    // Assert that we get a notification about redline modification
    // The redline after the removed node gets a different vertical position
    CPPUNIT_ASSERT_EQUAL(1, m_nRedlineTableEntryModified);

    // 2. test case
    // Move cursor back to the first line, so removing one line will affect both tracked changes
    pXTextDocument->postKeyEvent(COKitKeyEventType::DOWN, 0, KEY_HOME | KEY_MOD1);
    pXTextDocument->postKeyEvent(COKitKeyEventType::UP, 0, KEY_HOME | KEY_MOD1);
    Scheduler::ProcessEventsToIdle();

    // Remove a new line
    m_nRedlineTableEntryModified = 0;
    pXTextDocument->postKeyEvent(COKitKeyEventType::DOWN, 0, KEY_DELETE);
    pXTextDocument->postKeyEvent(COKitKeyEventType::UP, 0, KEY_DELETE);
    Scheduler::ProcessEventsToIdle();
    CPPUNIT_ASSERT_EQUAL(2, m_nRedlineTableEntryModified);

    // 3. test case
    // Move cursor to the end of the document, so removing one line won't affect any tracked changes
    pXTextDocument->postKeyEvent(COKitKeyEventType::DOWN, 0, KEY_END | KEY_MOD1);
    pXTextDocument->postKeyEvent(COKitKeyEventType::UP, 0, KEY_END | KEY_MOD1);
    Scheduler::ProcessEventsToIdle();

    // Remove a line
    m_nRedlineTableEntryModified = 0;
    pXTextDocument->postKeyEvent(COKitKeyEventType::DOWN, 0, KEY_BACKSPACE);
    pXTextDocument->postKeyEvent(COKitKeyEventType::UP, 0, KEY_BACKSPACE);
    Scheduler::ProcessEventsToIdle();
    CPPUNIT_ASSERT_EQUAL(0, m_nRedlineTableEntryModified);
}


CPPUNIT_TEST_FIXTURE(SwTiledRenderingTest, testVisCursorInvalidation)
{
    SwXTextDocument* pXTextDocument = createDoc("dummy.fodt");
    SwTestViewCallback aView1;
    int nView1 = KitHelper::getCurrentView();

    KitHelper::createView();
    int nView2 = KitHelper::getCurrentView();
    SwTestViewCallback aView2;
    Scheduler::ProcessEventsToIdle();

    // Move visible cursor in the first view
    KitHelper::setView(nView1);
    Scheduler::ProcessEventsToIdle();

    aView1.m_bOwnCursorInvalidated = false;
    aView1.m_bViewCursorInvalidated = false;
    aView2.m_bOwnCursorInvalidated = false;
    aView2.m_bViewCursorInvalidated = false;

    pXTextDocument->postKeyEvent(COKitKeyEventType::DOWN, 0, KEY_RIGHT);
    pXTextDocument->postKeyEvent(COKitKeyEventType::UP, 0, KEY_RIGHT);
    Scheduler::ProcessEventsToIdle();

    CPPUNIT_ASSERT(!aView1.m_bViewCursorInvalidated);
    CPPUNIT_ASSERT(aView1.m_bOwnCursorInvalidated);
    CPPUNIT_ASSERT(aView2.m_bViewCursorInvalidated);
    CPPUNIT_ASSERT(!aView2.m_bOwnCursorInvalidated);

    // Insert text in the second view which moves the other view's cursor too
    KitHelper::setView(nView2);

    Scheduler::ProcessEventsToIdle();
    aView1.m_bOwnCursorInvalidated = false;
    aView1.m_bViewCursorInvalidated = false;
    aView2.m_bOwnCursorInvalidated = false;
    aView2.m_bViewCursorInvalidated = false;

    emulateTyping(u"x");

    CPPUNIT_ASSERT(aView1.m_bViewCursorInvalidated);
    CPPUNIT_ASSERT(aView1.m_bOwnCursorInvalidated);
    CPPUNIT_ASSERT(aView2.m_bViewCursorInvalidated);
    CPPUNIT_ASSERT(aView2.m_bOwnCursorInvalidated);
    // Each view is told which view its own cursor moved for.
    CPPUNIT_ASSERT_EQUAL(nView1, aView1.m_nOwnCursorInvalidatedBy);
    CPPUNIT_ASSERT_EQUAL(nView2, aView2.m_nOwnCursorInvalidatedBy);
    // Check that views have correct location for the other's cursor.
    CPPUNIT_ASSERT_EQUAL(aView1.m_aOwnCursor, aView2.m_aViewCursor);
    CPPUNIT_ASSERT_EQUAL(aView2.m_aOwnCursor, aView1.m_aViewCursor);
    // Their cursors should be on the same line, first view's more to the right.
    CPPUNIT_ASSERT_EQUAL(aView1.m_aOwnCursor.getY(), aView2.m_aOwnCursor.getY());
    CPPUNIT_ASSERT_GREATER(aView2.m_aOwnCursor.getX(), aView1.m_aOwnCursor.getX());
}

CPPUNIT_TEST_FIXTURE(SwTiledRenderingTest, testVisCursorInvalidationViewIdNotCurrent)
{
    // With two views and view2 active, Hide/Show on view1's own SwVisibleCursor
    // must invalidate view1 and carry view1's id (not the active view's).
    createDoc("dummy.fodt");
    SwTestViewCallback aView1;
    SwView* pView1 = dynamic_cast<SwView*>(SfxViewShell::Current());
    CPPUNIT_ASSERT(pView1);
    int nView1 = KitHelper::getCurrentView();

    KitHelper::createView();
    SwTestViewCallback aView2;
    int nView2 = KitHelper::getCurrentView();
    CPPUNIT_ASSERT(nView1 != nView2);
    Scheduler::ProcessEventsToIdle();

    KitHelper::setView(nView2);
    Scheduler::ProcessEventsToIdle();
    CPPUNIT_ASSERT(SfxViewShell::Current() != static_cast<SfxViewShell*>(pView1));

    aView1.m_bOwnCursorInvalidated = false;
    aView1.m_nOwnCursorInvalidatedBy = -1;

    SwVisibleCursor* pVisCursor = pView1->GetWrtShell().GetVisibleCursor();
    CPPUNIT_ASSERT(pVisCursor);
    pVisCursor->Hide();
    pVisCursor->Show();
    Scheduler::ProcessEventsToIdle();

    CPPUNIT_ASSERT(aView1.m_bOwnCursorInvalidated);
    CPPUNIT_ASSERT_EQUAL(nView1, aView1.m_nOwnCursorInvalidatedBy);
}

CPPUNIT_TEST_FIXTURE(SwTiledRenderingTest, testViewCursorCarriesTheViewThatMovedIt)
{
    // A view is told which view moved another view's caret, so a caret that moved only because
    // someone else's edit shifted the text under it is told apart from its owner working there.
    SwXTextDocument* pXTextDocument = createDoc("dummy.fodt");
    SwTestViewCallback aView1;
    int nView1 = KitHelper::getCurrentView();

    KitHelper::createView();
    SwTestViewCallback aView2;
    int nView2 = KitHelper::getCurrentView();
    CPPUNIT_ASSERT(nView1 != nView2);
    Scheduler::ProcessEventsToIdle();

    // The first view moves its own caret.
    KitHelper::setView(nView1);
    Scheduler::ProcessEventsToIdle();
    aView2.m_nViewCursorMovedBy = -1;

    pXTextDocument->postKeyEvent(COKitKeyEventType::DOWN, 0, KEY_RIGHT);
    pXTextDocument->postKeyEvent(COKitKeyEventType::UP, 0, KEY_RIGHT);
    Scheduler::ProcessEventsToIdle();

    CPPUNIT_ASSERT_EQUAL(nView1, aView2.m_nViewCursorMovedBy);

    // The second view types on the same line, which shifts the first view's caret.
    KitHelper::setView(nView2);
    Scheduler::ProcessEventsToIdle();
    aView2.m_nViewCursorMovedBy = -1;

    emulateTyping(u"x");

    // The caret belongs to the first view, and the second view is the one that moved it.
    CPPUNIT_ASSERT_EQUAL(nView2, aView2.m_nViewCursorMovedBy);
}

CPPUNIT_TEST_FIXTURE(SwTiledRenderingTest, testDeselectCustomShape)
{
    SwXTextDocument* pXTextDocument = createDoc("dummy.fodt");
    SwWrtShell* pWrtShell = getSwDocShell()->GetWrtShell();
    SwShellCursor* pShellCursor = pWrtShell->getShellCursor(false);
    Point aStart = pShellCursor->GetSttPos();
    aStart.setX(aStart.getX() - 1000);
    aStart.setY(aStart.getY() - 1000);

    comphelper::dispatchCommand(u".uno:BasicShapes.hexagon"_ustr, cpo::uno::Sequence<beans::PropertyValue>());
    Scheduler::ProcessEventsToIdle();
    CPPUNIT_ASSERT_EQUAL(static_cast<size_t>(1), pWrtShell->GetDrawView()->GetMarkedObjectList().GetMarkCount());

    pXTextDocument->postMouseEvent(COKitMouseEventType::BUTTONDOWN, aStart.getX(), aStart.getY(), 1, MOUSE_LEFT, 0);
    pXTextDocument->postMouseEvent(COKitMouseEventType::BUTTONUP, aStart.getX(), aStart.getY(), 1, MOUSE_LEFT, 0);
    Scheduler::ProcessEventsToIdle();
    CPPUNIT_ASSERT_EQUAL(static_cast<size_t>(0), pWrtShell->GetDrawView()->GetMarkedObjectList().GetMarkCount());
}

CPPUNIT_TEST_FIXTURE(SwTiledRenderingTest, testSemiTransparent)
{
    // Load a document where the top left tile contains a semi-transparent rectangle shape.
    SwXTextDocument* pXTextDocument = createDoc("semi-transparent.odt");

    // Render a larger area, and then get the color of the bottom right corner of our tile.
    size_t nCanvasWidth = 1024;
    size_t nCanvasHeight = 512;
    size_t nTileSize = 256;
    std::vector<unsigned char> aPixmap(nCanvasWidth * nCanvasHeight * 4, 0);
    ScopedVclPtrInstance<VirtualDevice> pDevice(DeviceFormat::WITHOUT_ALPHA);
    pDevice->SetBackground(Wallpaper(COL_TRANSPARENT));
    pDevice->SetOutputSizePixelScaleOffsetAndKitBuffer(Size(nCanvasWidth, nCanvasHeight),
            1.0, Point(), aPixmap.data());
    pXTextDocument->paintTile(*pDevice, nCanvasWidth, nCanvasHeight, /*nTilePosX=*/0,
            /*nTilePosY=*/0, /*nTileWidth=*/15360, /*nTileHeight=*/7680);
    pDevice->EnableMapMode(false);
    Bitmap aBitmap = pDevice->GetBitmap(Point(0, 0), Size(nTileSize, nTileSize));
    BitmapScopedReadAccess pAccess(aBitmap);
    Color aColor(pAccess->GetPixel(255, 255));

    // Without the accompanying fix in place, this test would have failed with 'Expected greater or
    // equal than: 190; Actual: 159'. This means the semi-transparent gray rectangle was darker than
    // expected, as it was painted twice.
    CPPUNIT_ASSERT_GREATEREQUAL(190, static_cast<int>(aColor.GetRed()));
    CPPUNIT_ASSERT_GREATEREQUAL(190, static_cast<int>(aColor.GetGreen()));
    CPPUNIT_ASSERT_GREATEREQUAL(190, static_cast<int>(aColor.GetBlue()));
}

CPPUNIT_TEST_FIXTURE(SwTiledRenderingTest, testHighlightNumbering)
{
    // Load a document where the top left tile contains a semi-transparent rectangle shape.
    SwXTextDocument* pXTextDocument = createDoc("tdf114799_highlight.docx");

    // Render a larger area, and then get the color of the bottom right corner of our tile.
    size_t nCanvasWidth = 1024;
    size_t nCanvasHeight = 512;
    size_t nTileSize = 256;
    std::vector<unsigned char> aPixmap(nCanvasWidth * nCanvasHeight * 4, 0);
    ScopedVclPtrInstance<VirtualDevice> pDevice(DeviceFormat::WITHOUT_ALPHA);
    pDevice->SetBackground(Wallpaper(COL_TRANSPARENT));
    pDevice->SetOutputSizePixelScaleOffsetAndKitBuffer(Size(nCanvasWidth, nCanvasHeight),
            1.0, Point(), aPixmap.data());
    pXTextDocument->paintTile(*pDevice, nCanvasWidth, nCanvasHeight, /*nTilePosX=*/0,
            /*nTilePosY=*/0, /*nTileWidth=*/15360, /*nTileHeight=*/7680);
    pDevice->EnableMapMode(false);
    Bitmap aBitmap = pDevice->GetBitmap(Point(0, 0), Size(nTileSize, nTileSize));
    BitmapScopedReadAccess pAccess(aBitmap);

    // Yellow highlighting over numbering
    Color aColor(pAccess->GetPixel(103, 148));
    CPPUNIT_ASSERT_EQUAL(COL_YELLOW, aColor);
}

CPPUNIT_TEST_FIXTURE(SwTiledRenderingTest, testHighlightNumbering_shd)
{
    // Load a document where the top left tile contains a semi-transparent rectangle shape.
    SwXTextDocument* pXTextDocument = createDoc("tdf114799_shd.docx");

    // Render a larger area, and then get the color of the bottom right corner of our tile.
    size_t nCanvasWidth = 1024;
    size_t nCanvasHeight = 512;
    size_t nTileSize = 256;
    std::vector<unsigned char> aPixmap(nCanvasWidth * nCanvasHeight * 4, 0);
    ScopedVclPtrInstance<VirtualDevice> pDevice(DeviceFormat::WITHOUT_ALPHA);
    pDevice->SetBackground(Wallpaper(COL_TRANSPARENT));
    pDevice->SetOutputSizePixelScaleOffsetAndKitBuffer(Size(nCanvasWidth, nCanvasHeight),
            1.0, Point(), aPixmap.data());
    pXTextDocument->paintTile(*pDevice, nCanvasWidth, nCanvasHeight, /*nTilePosX=*/0,
            /*nTilePosY=*/0, /*nTileWidth=*/15360, /*nTileHeight=*/7680);
    pDevice->EnableMapMode(false);
    Bitmap aBitmap = pDevice->GetBitmap(Point(0, 0), Size(nTileSize, nTileSize));
    BitmapScopedReadAccess pAccess(aBitmap);

    // No highlighting over numbering - w:shd does not apply to numbering.
    Color aColor(pAccess->GetPixel(103, 148));
    CPPUNIT_ASSERT_EQUAL(COL_WHITE, aColor);
}

CPPUNIT_TEST_FIXTURE(SwTiledRenderingTest, testPilcrowRedlining)
{
    // Load a document where the top left tile contains
    // paragraph and line break symbols with redlining.
    SwXTextDocument* pXTextDocument = createDoc("pilcrow-redlining.fodt");

    // show non printing characters, including pilcrow and
    // line break symbols with redlining
    comphelper::dispatchCommand(u".uno:ControlCodes"_ustr, {});

    // Render a larger area, and then get the color of the bottom right corner of our tile.
    size_t nCanvasWidth = 2048;
    size_t nCanvasHeight = 1024;
    size_t nTileSize = 512;
    std::vector<unsigned char> aPixmap(nCanvasWidth * nCanvasHeight * 4, 0);
    ScopedVclPtrInstance<VirtualDevice> pDevice(DeviceFormat::WITHOUT_ALPHA);
    pDevice->SetBackground(Wallpaper(COL_TRANSPARENT));
    pDevice->SetOutputSizePixelScaleOffsetAndKitBuffer(Size(nCanvasWidth, nCanvasHeight),
            1.0, Point(), aPixmap.data());
    pXTextDocument->paintTile(*pDevice, nCanvasWidth, nCanvasHeight, /*nTilePosX=*/0,
            /*nTilePosY=*/0, /*nTileWidth=*/15360, /*nTileHeight=*/7680);
    pDevice->EnableMapMode(false);
    Bitmap aBitmap = pDevice->GetBitmap(Point(100, 100), Size(nTileSize, nTileSize));
    BitmapScopedReadAccess pAccess(aBitmap);

    const char* aTexts[] = {
        "Insert paragraph break",
        "Insert paragraph break (empty line)",
        "Delete paragraph break",
        "Delete paragraph break (empty line)",
        "Insert line break",
        "Insert line break (empty line)",
        "Delete line break",
        "Delete line break (empty line)"
    };

    // Check redlining (strike out and underline) over the paragraph and line break symbols
    for (int nLine = 0; nLine < 8; ++nLine)
    {
        bool bHasRedlineColor = false;
        for (int i = 0; i < 36 && !bHasRedlineColor; ++i)
        {
            int nY = 96 + nLine * 36 + i;
            for (sal_uInt32 j = 0; j < nTileSize - 1; ++j)
            {
                Color aColor(pAccess->GetPixel(nY, j));
                Color aColor2(pAccess->GetPixel(nY+1, j));
                Color aColor3(pAccess->GetPixel(nY, j+1));
                Color aColor4(pAccess->GetPixel(nY+1, j+1));
                // 4-pixel same color square sign strike out or underline of redlining
                // if its color is not white, black or non-printing character color
                if ( aColor == aColor2 && aColor == aColor3 && aColor == aColor4 &&
                        aColor != COL_WHITE && aColor != COL_BLACK &&
                        aColor != Color(0x268BD2) )
                {
                    bHasRedlineColor = true;
                    break;
                }
            }
        }

        CPPUNIT_ASSERT_MESSAGE(aTexts[nLine], bHasRedlineColor);
    }

    comphelper::dispatchCommand(u".uno:ControlCodes"_ustr, {});
}

CPPUNIT_TEST_FIXTURE(SwTiledRenderingTest, testDoubleUnderlineAndStrikeOut)
{
    // Load a document where the tracked text moving is visible with
    // double underline and strike out character formatting
    SwXTextDocument* pXTextDocument = createDoc("double-underline_and_strike-out.fodt");

    // Render a larger area, and then get the color of the bottom right corner of our tile.
    size_t nCanvasWidth = 700;
    size_t nCanvasHeight = 350;
    size_t nTileSize = 350;
    std::vector<unsigned char> aPixmap(nCanvasWidth * nCanvasHeight * 4, 0);
    ScopedVclPtrInstance<VirtualDevice> pDevice(DeviceFormat::WITHOUT_ALPHA);
    pDevice->SetBackground(Wallpaper(COL_TRANSPARENT));
    pDevice->SetOutputSizePixelScaleOffsetAndKitBuffer(Size(nCanvasWidth, nCanvasHeight),
            1.0, Point(), aPixmap.data());
    pXTextDocument->paintTile(*pDevice, nCanvasWidth, nCanvasHeight, /*nTilePosX=*/0,
            /*nTilePosY=*/0, /*nTileWidth=*/15360, /*nTileHeight=*/7680);
    pDevice->EnableMapMode(false);
    Bitmap aBitmap = pDevice->GetBitmap(Point(0, 0), Size(nTileSize, nTileSize));
    BitmapScopedReadAccess pAccess(aBitmap);
    bool bGreenLine = false;
    size_t nGreenLine = 0;
    // count green horizontal lines by tracking a column of pixels counting the
    // separated continuous green pixel sequences.
    for (size_t nLine = 0; nLine < nTileSize; ++nLine)
    {
        Color aColor(pAccess->GetPixel(nLine, 100));
        if ( aColor == COL_GREEN )
        {
            if ( bGreenLine == false )
            {
                ++nGreenLine;
                bGreenLine = true;
            }
        }
        else
            bGreenLine = false;
    }
    // tdf#152214 this was 0 (missing double underline and double strike out)
    CPPUNIT_ASSERT_EQUAL(size_t(4), nGreenLine);
}

CPPUNIT_TEST_FIXTURE(SwTiledRenderingTest, testTdf43244_SpacesOnMargin)
{
    // Load a document where the top left tile contains
    // paragraph and line break symbols with redlining.
    SwXTextDocument* pXTextDocument = createDoc("tdf43244_SpacesOnMargin.odt");

    // show non printing characters, including pilcrow and
    // line break symbols with redlining
    comphelper::dispatchCommand(u".uno:ControlCodes"_ustr, {});

    // Render a larger area, and then get the colors from the right side of the page.
    size_t nCanvasWidth = 1024;
    size_t nCanvasHeight = 512;
    size_t nTileSize = 64;
    std::vector<unsigned char> aPixmap(nCanvasWidth * nCanvasHeight * 4, 0);
    ScopedVclPtrInstance<VirtualDevice> pDevice(DeviceFormat::WITHOUT_ALPHA);
    pDevice->SetBackground(Wallpaper(COL_TRANSPARENT));
    pDevice->SetOutputSizePixelScaleOffsetAndKitBuffer(Size(nCanvasWidth, nCanvasHeight),
            1.0, Point(), aPixmap.data());
    pXTextDocument->paintTile(*pDevice, nCanvasWidth, nCanvasHeight, /*nTilePosX=*/0,
        /*nTilePosY=*/0, /*nTileWidth=*/15360, /*nTileHeight=*/7680);
    pDevice->EnableMapMode(false);
    Bitmap aBitmap = pDevice->GetBitmap(Point(730, 120), Size(nTileSize, nTileSize));
    BitmapScopedReadAccess pAccess(aBitmap);

    //Test if we see any spaces on the right margin in a 47x48 rectangle
    bool bSpaceFound = false;
    for (int i = 1; i < 48 && !bSpaceFound; i++)
    {
        for (int j = 0; j < i; j++)
        {
            Color aColor2(pAccess->GetPixel(j, i));
            Color aColor1(pAccess->GetPixel(i, j + 1));

            if (aColor1.GetRed() < 255 || aColor2.GetRed() < 255)
            {
                bSpaceFound = true;
                break;
            }
        }
    }
    CPPUNIT_ASSERT(bSpaceFound);

    comphelper::dispatchCommand(u".uno:ControlCodes"_ustr, {});
}

CPPUNIT_TEST_FIXTURE(SwTiledRenderingTest, testClipText)
{
    // Load a document where the top left tile contains table text with
    // too small line height, but with top and bottom paragraph margins,
    // avoiding of clipping top and bottom parts of the characters.
    SwXTextDocument* pXTextDocument = createDoc("tdf117448.fodt");

    // Render a larger area, and then get the top and bottom of the text in that tile
    size_t nCanvasWidth = 1024;
    size_t nCanvasHeight = 512;
    size_t nTileSize = 256;
    std::vector<unsigned char> aPixmap(nCanvasWidth * nCanvasHeight * 4, 0);
    ScopedVclPtrInstance<VirtualDevice> pDevice(DeviceFormat::WITHOUT_ALPHA);
    pDevice->SetBackground(Wallpaper(COL_TRANSPARENT));
    pDevice->SetOutputSizePixelScaleOffsetAndKitBuffer(Size(nCanvasWidth, nCanvasHeight),
            1.0, Point(), aPixmap.data());
    pXTextDocument->paintTile(*pDevice, nCanvasWidth, nCanvasHeight, /*nTilePosX=*/0,
            /*nTilePosY=*/0, /*nTileWidth=*/15360, /*nTileHeight=*/7680);
    pDevice->EnableMapMode(false);
    Bitmap aBitmap = pDevice->GetBitmap(Point(0, 0), Size(nTileSize, nTileSize));
    BitmapScopedReadAccess pAccess(aBitmap);

    // check top margin, it's not white completely (i.e. showing top of letter "T")
    bool bClipTop = true;
    for (int i = 0; i < 150; i++)
    {
        Color aTopTextColor(pAccess->GetPixel(98, 98 + i));
        if (aTopTextColor.GetRed() < 255)
        {
            bClipTop = false;
            break;
        }
    }
    CPPUNIT_ASSERT(!bClipTop);
    // switch off because of false alarm on some platform, maybe related to font replacements
#if 0
    // check bottom margin, it's not white completely (i.e. showing bottom of letter "g")
    bool bClipBottom = true;
    for (int i = 0; i < 150; i++)
    {
        Color aBottomTextColor(pAccess->GetPixel(110, 98 + i));
        if (aBottomTextColor.R < 255)
        {
            bClipBottom = false;
            break;
        }
    }
    CPPUNIT_ASSERT(!bClipBottom);
#endif
}

CPPUNIT_TEST_FIXTURE(SwTiledRenderingTest, testAnchorTypes)
{
    createDoc("shape.fodt");
    selectShape(1);

    SwDoc* pDoc = getSwDocShell()->GetDoc();
    SwView* pView = getSwDocShell()->GetView();
    SfxItemSet aSet(pDoc->GetAttrPool(), svl::Items<FN_TOOL_ANCHOR_PAGE, FN_TOOL_ANCHOR_PAGE>);
    SfxBoolItem aItem(FN_TOOL_ANCHOR_PAGE);
    aSet.Put(aItem);
    auto pShell = dynamic_cast<SwBaseShell*>(pView->GetCurShell());
    pShell->GetState(aSet);
    // Without the accompanying fix in place, this test would have failed, setting the anchor type
    // to other than as/at-char was possible.
    CPPUNIT_ASSERT(!aSet.HasItem(FN_TOOL_ANCHOR_PAGE));
}

CPPUNIT_TEST_FIXTURE(SwTiledRenderingTest, testLanguageStatus)
{
    createDoc("dummy.fodt");
    SwView* pView = getSwDocShell()->GetView();
    std::unique_ptr<SfxPoolItem> pItem;
    pView->GetViewFrame().GetBindings().QueryState(SID_LANGUAGE_STATUS, pItem);
    auto pStringListItem = dynamic_cast<SfxStringListItem*>(pItem.get());
    CPPUNIT_ASSERT(pStringListItem);

    cpo::uno::Sequence< OUString > aList;
    pStringListItem->GetStringList(aList);
    CPPUNIT_ASSERT_EQUAL(u"English (USA);en-US"_ustr, aList[0]);
}

CPPUNIT_TEST_FIXTURE(SwTiledRenderingTest, testRedlineNotificationDuringSave)
{
    // Load a document with redlines which are hidden at a layout level.
    // It's an empty document, just settings.xml and content.xml are custom.
    createDoc("redline-notification-during-save.odt");
    SwWrtShell* pWrtShell = getSwDocShell()->GetWrtShell();
    setupCOKitViewCallback(pWrtShell->GetSfxViewShell());

    // Save the document.
    uno::Reference<frame::XStorable> xStorable(mxComponent, uno::UNO_QUERY);
    // Without the accompanying fix in place, this test would have never returned due to an infinite
    // loop while sending not needed COKit notifications for redline changes during save.
    xStorable->storeToURL(maTempFile.GetURL(),
                          { comphelper::makePropertyValue(u"FilterName"_ustr, u"writer8"_ustr) });
}

CPPUNIT_TEST_FIXTURE(SwTiledRenderingTest, testHyperlink)
{
    SwXTextDocument* pXTextDocument = createDoc("hyperlink.odt");
    SwWrtShell* pWrtShell = getSwDocShell()->GetWrtShell();
    setupCOKitViewCallback(pWrtShell->GetSfxViewShell());
    m_callbackWrapper.setKitViewId(KitHelper::getView(*pWrtShell->GetSfxViewShell()));
    SwShellCursor* pShellCursor = pWrtShell->getShellCursor(false);

    Point aStart = pShellCursor->GetSttPos();
    aStart.setX(aStart.getX() + 1800);
    pXTextDocument->postMouseEvent(COKitMouseEventType::BUTTONDOWN, aStart.getX(), aStart.getY(), 1,
            MOUSE_LEFT, 0);
    pXTextDocument->postMouseEvent(COKitMouseEventType::BUTTONUP, aStart.getX(), aStart.getY(), 1,
            MOUSE_LEFT, 0);
    Scheduler::ProcessEventsToIdle();

    CPPUNIT_ASSERT_EQUAL("hyperlink"_ostr, m_sHyperlinkText);
    CPPUNIT_ASSERT_EQUAL("http://example.com/"_ostr, m_sHyperlinkLink);
}

CPPUNIT_TEST_FIXTURE(SwTiledRenderingTest, testFieldmark)
{
    // Without the accompanying fix in place, this crashed on load.
    createDoc("fieldmark.docx");
}

CPPUNIT_TEST_FIXTURE(SwTiledRenderingTest, testFormProtectedContentControlAlias)
{
    // Given a form-protected document, whose first form field is in a content control with an alias,
    // when loading that document:
    // Without the fix in place, this test would have crashed here.
    createDoc("form-protected-content-control-alias.fodt");

    // Then the cursor is in the form field:
    SwWrtShell* pWrtShell = getSwDocShell()->GetWrtShell();
    CPPUNIT_ASSERT(pWrtShell->IsFormProtected());
    CPPUNIT_ASSERT(pWrtShell->GetCurrentFieldmark());
}

CPPUNIT_TEST_FIXTURE(SwTiledRenderingTest, testDropDownFormFieldButton)
{
    SwXTextDocument* pXTextDocument = createDoc("drop_down_form_field.odt");
    pXTextDocument->setClientVisibleArea(tools::Rectangle(0, 0, 10000, 4000));

    SwWrtShell* pWrtShell = getSwDocShell()->GetWrtShell();
    setupCOKitViewCallback(pWrtShell->GetSfxViewShell());

    // Move the cursor to trigger displaying of the field button.
    pWrtShell->Right(SwCursorSkipMode::Chars, /*bSelect=*/false, 1, /*bBasicCall=*/false);
    CPPUNIT_ASSERT(m_aFormFieldButton.isEmpty());

    // Do a tile rendering to trigger the button message with a valid text area
    size_t nCanvasWidth = 1024;
    size_t nCanvasHeight = 512;
    std::vector<unsigned char> aPixmap(nCanvasWidth * nCanvasHeight * 4, 0);
    ScopedVclPtrInstance<VirtualDevice> pDevice(DeviceFormat::WITHOUT_ALPHA);
    pDevice->SetBackground(Wallpaper(COL_TRANSPARENT));
    pDevice->SetOutputSizePixelScaleOffsetAndKitBuffer(Size(nCanvasWidth, nCanvasHeight),
            1.0, Point(), aPixmap.data());
    pXTextDocument->paintTile(*pDevice, nCanvasWidth, nCanvasHeight, /*nTilePosX=*/0,
            /*nTilePosY=*/0, /*nTileWidth=*/10000, /*nTileHeight=*/4000);

    CPPUNIT_ASSERT(!m_aFormFieldButton.isEmpty());
    {
        std::stringstream aStream((std::string(m_aFormFieldButton)));
        boost::property_tree::ptree aTree;
        boost::property_tree::read_json(aStream, aTree);

        OString sAction( aTree.get_child("action").get_value<std::string>() );
        CPPUNIT_ASSERT_EQUAL("show"_ostr, sAction);

        OString sType( aTree.get_child("type").get_value<std::string>() );
        CPPUNIT_ASSERT_EQUAL("drop-down"_ostr, sType);

        OString sTextArea( aTree.get_child("textArea").get_value<std::string>() );
        CPPUNIT_ASSERT_EQUAL("1538, 1418, 1025, 275"_ostr, sTextArea);

        boost::property_tree::ptree aItems = aTree.get_child("params").get_child("items");
        CPPUNIT_ASSERT_EQUAL(size_t(6), aItems.size());

        OStringBuffer aItemList;
        for (auto &item : aItems)
        {
            aItemList.append(item.second.get_value<std::string>().c_str()
                + OString::Concat(";"));
        }
        CPPUNIT_ASSERT_EQUAL("2019/2020;2020/2021;2021/2022;2022/2023;2023/2024;2024/2025;"_ostr, aItemList.toString());

        OString sSelected( aTree.get_child("params").get_child("selected").get_value<std::string>() );
        CPPUNIT_ASSERT_EQUAL("1"_ostr, sSelected);

        OString sPlaceholder( aTree.get_child("params").get_child("placeholderText").get_value<std::string>() );
        CPPUNIT_ASSERT_EQUAL("No Item specified"_ostr, sPlaceholder);
    }

    // Move the cursor back so the button becomes hidden.
    pWrtShell->Left(SwCursorSkipMode::Chars, /*bSelect=*/false, 1, /*bBasicCall=*/false);

    CPPUNIT_ASSERT(!m_aFormFieldButton.isEmpty());
    {
        std::stringstream aStream((std::string(m_aFormFieldButton)));
        boost::property_tree::ptree aTree;
        boost::property_tree::read_json(aStream, aTree);

        OString sAction( aTree.get_child("action").get_value<std::string>() );
        CPPUNIT_ASSERT_EQUAL("hide"_ostr, sAction);

        OString sType( aTree.get_child("type").get_value<std::string>() );
        CPPUNIT_ASSERT_EQUAL("drop-down"_ostr, sType);
    }
}

CPPUNIT_TEST_FIXTURE(SwTiledRenderingTest, testDropDownFormFieldButtonEditing)
{
    SwXTextDocument* pXTextDocument = createDoc("drop_down_form_field2.odt");
    pXTextDocument->setClientVisibleArea(tools::Rectangle(0, 0, 10000, 4000));

    SwWrtShell* pWrtShell = getSwDocShell()->GetWrtShell();
    setupCOKitViewCallback(pWrtShell->GetSfxViewShell());

    // Move the cursor to trigger displaying of the field button.
    pWrtShell->Right(SwCursorSkipMode::Chars, /*bSelect=*/false, 1, /*bBasicCall=*/false);
    CPPUNIT_ASSERT(m_aFormFieldButton.isEmpty());

    // Do a tile rendering to trigger the button message with a valid text area
    size_t nCanvasWidth = 1024;
    size_t nCanvasHeight = 512;
    std::vector<unsigned char> aPixmap(nCanvasWidth * nCanvasHeight * 4, 0);
    ScopedVclPtrInstance<VirtualDevice> pDevice(DeviceFormat::WITHOUT_ALPHA);
    pDevice->SetBackground(Wallpaper(COL_TRANSPARENT));
    pDevice->SetOutputSizePixelScaleOffsetAndKitBuffer(Size(nCanvasWidth, nCanvasHeight),
            1.0, Point(), aPixmap.data());
    pXTextDocument->paintTile(*pDevice, nCanvasWidth, nCanvasHeight, /*nTilePosX=*/0,
            /*nTilePosY=*/0, /*nTileWidth=*/10000, /*nTileHeight=*/4000);

    // The item with the index '1' is selected by default
    CPPUNIT_ASSERT(!m_aFormFieldButton.isEmpty());
    {
        std::stringstream aStream((std::string(m_aFormFieldButton)));
        boost::property_tree::ptree aTree;
        boost::property_tree::read_json(aStream, aTree);

        OString sSelected( aTree.get_child("params").get_child("selected").get_value<std::string>() );
        CPPUNIT_ASSERT_EQUAL("1"_ostr, sSelected);
    }
    m_aFormFieldButton = ""_ostr;

    // Trigger a form field event to select a different item.
    vcl::ITiledRenderable::StringMap aArguments;
    aArguments[u"type"_ustr] = u"drop-down"_ustr;
    aArguments[u"cmd"_ustr] = u"selected"_ustr;
    aArguments[u"data"_ustr] = u"3"_ustr;
    pXTextDocument->executeFromFieldEvent(aArguments);

    // Do a tile rendering to trigger the button message.
    pXTextDocument->paintTile(*pDevice, nCanvasWidth, nCanvasHeight, /*nTilePosX=*/0,
            /*nTilePosY=*/0, /*nTileWidth=*/10000, /*nTileHeight=*/4000);

    CPPUNIT_ASSERT(!m_aFormFieldButton.isEmpty());
    {
        std::stringstream aStream((std::string(m_aFormFieldButton)));
        boost::property_tree::ptree aTree;
        boost::property_tree::read_json(aStream, aTree);

        OString sSelected( aTree.get_child("params").get_child("selected").get_value<std::string>() );
        CPPUNIT_ASSERT_EQUAL("3"_ostr, sSelected);
    }
}

CPPUNIT_TEST_FIXTURE(SwTiledRenderingTest, testDropDownFormFieldButtonNoSelection)
{
    SwXTextDocument* pXTextDocument = createDoc("drop_down_form_field_noselection.odt");
    pXTextDocument->setClientVisibleArea(tools::Rectangle(0, 0, 10000, 4000));

    SwWrtShell* pWrtShell = getSwDocShell()->GetWrtShell();
    setupCOKitViewCallback(pWrtShell->GetSfxViewShell());

    // Move the cursor to trigger displaying of the field button.
    pWrtShell->Right(SwCursorSkipMode::Chars, /*bSelect=*/false, 1, /*bBasicCall=*/false);
    CPPUNIT_ASSERT(m_aFormFieldButton.isEmpty());

    // Do a tile rendering to trigger the button message with a valid text area
    size_t nCanvasWidth = 1024;
    size_t nCanvasHeight = 512;
    std::vector<unsigned char> aPixmap(nCanvasWidth * nCanvasHeight * 4, 0);
    ScopedVclPtrInstance<VirtualDevice> pDevice(DeviceFormat::WITHOUT_ALPHA);
    pDevice->SetBackground(Wallpaper(COL_TRANSPARENT));
    pDevice->SetOutputSizePixelScaleOffsetAndKitBuffer(Size(nCanvasWidth, nCanvasHeight),
            1.0, Point(), aPixmap.data());
    pXTextDocument->paintTile(*pDevice, nCanvasWidth, nCanvasHeight, /*nTilePosX=*/0,
            /*nTilePosY=*/0, /*nTileWidth=*/10000, /*nTileHeight=*/4000);

    // None of the items is selected
    CPPUNIT_ASSERT(!m_aFormFieldButton.isEmpty());
    {
        std::stringstream aStream((std::string(m_aFormFieldButton)));
        boost::property_tree::ptree aTree;
        boost::property_tree::read_json(aStream, aTree);

        OString sSelected( aTree.get_child("params").get_child("selected").get_value<std::string>() );
        CPPUNIT_ASSERT_EQUAL("-1"_ostr, sSelected);
    }
}

static void lcl_extractHandleParameters(std::string_view selection, sal_Int32& id, sal_Int32& x, sal_Int32& y)
{
    OString extraInfo( selection.substr(selection.find("{")) );
    std::stringstream aStream((std::string(extraInfo)));
    boost::property_tree::ptree aTree;
    boost::property_tree::read_json(aStream, aTree);
    boost::property_tree::ptree
        handle0 = aTree
        .get_child("handles")
        .get_child("kinds")
        .get_child("rectangle")
        .get_child("1")
        .begin()->second;
    id = handle0.get_child("id").get_value<int>();
    x = handle0.get_child("point").get_child("x").get_value<int>();
    y = handle0.get_child("point").get_child("y").get_value<int>();
}

CPPUNIT_TEST_FIXTURE(SwTiledRenderingTest, testMoveShapeHandle)
{
    createDoc("shape.fodt");

    SwWrtShell* pWrtShell = getSwDocShell()->GetWrtShell();
    setupCOKitViewCallback(pWrtShell->GetSfxViewShell());
    SdrPage* pPage = pWrtShell->GetDoc()->getIDocumentDrawModelAccess().GetDrawModel()->GetPage(0);
    SdrObject* pObject = pPage->GetObj(0);
    pWrtShell->SelectObj(Point(), 0, pObject);
    Scheduler::ProcessEventsToIdle();

    CPPUNIT_ASSERT(!m_ShapeSelection.isEmpty());
    {
        sal_Int32 id, x, y;
        lcl_extractHandleParameters(m_ShapeSelection, id, x ,y);
        sal_Int32 oldX = x;
        sal_Int32 oldY = y;
        cpo::uno::Sequence<beans::PropertyValue> aPropertyValues(comphelper::InitPropertySequence(
        {
            {u"HandleNum"_ustr, cpo::uno::Any(id)},
            {u"NewPosX"_ustr, cpo::uno::Any(x+1)},
            {u"NewPosY"_ustr, cpo::uno::Any(y+1)}
        }));
        comphelper::dispatchCommand(u".uno:MoveShapeHandle"_ustr, aPropertyValues);
        Scheduler::ProcessEventsToIdle();
        CPPUNIT_ASSERT(!m_ShapeSelection.isEmpty());
        lcl_extractHandleParameters(m_ShapeSelection, id, x ,y);
        CPPUNIT_ASSERT_EQUAL(x-1, oldX);
        CPPUNIT_ASSERT_EQUAL(y-1, oldY);
    }
}

CPPUNIT_TEST_FIXTURE(SwTiledRenderingTest, testDropDownFormFieldButtonNoItem)
{
    SwXTextDocument* pXTextDocument = createDoc("drop_down_form_field_noitem.odt");
    pXTextDocument->setClientVisibleArea(tools::Rectangle(0, 0, 10000, 4000));

    SwWrtShell* pWrtShell = getSwDocShell()->GetWrtShell();
    setupCOKitViewCallback(pWrtShell->GetSfxViewShell());

    // Move the cursor to trigger displaying of the field button.
    pWrtShell->Right(SwCursorSkipMode::Chars, /*bSelect=*/false, 1, /*bBasicCall=*/false);
    CPPUNIT_ASSERT(m_aFormFieldButton.isEmpty());

    // Do a tile rendering to trigger the button message with a valid text area
    size_t nCanvasWidth = 1024;
    size_t nCanvasHeight = 512;
    std::vector<unsigned char> aPixmap(nCanvasWidth * nCanvasHeight * 4, 0);
    ScopedVclPtrInstance<VirtualDevice> pDevice(DeviceFormat::WITHOUT_ALPHA);
    pDevice->SetBackground(Wallpaper(COL_TRANSPARENT));
    pDevice->SetOutputSizePixelScaleOffsetAndKitBuffer(Size(nCanvasWidth, nCanvasHeight),
                                                    1.0, Point(), aPixmap.data());
    pXTextDocument->paintTile(*pDevice, nCanvasWidth, nCanvasHeight, /*nTilePosX=*/0,
                              /*nTilePosY=*/0, /*nTileWidth=*/10000, /*nTileHeight=*/4000);

    // There is not item specified for the field
    CPPUNIT_ASSERT(!m_aFormFieldButton.isEmpty());
    {
        std::stringstream aStream((std::string(m_aFormFieldButton)));
        boost::property_tree::ptree aTree;
        boost::property_tree::read_json(aStream, aTree);

        boost::property_tree::ptree aItems = aTree.get_child("params").get_child("items");
        CPPUNIT_ASSERT_EQUAL(size_t(0), aItems.size());

        OString sSelected( aTree.get_child("params").get_child("selected").get_value<std::string>() );
        CPPUNIT_ASSERT_EQUAL("-1"_ostr, sSelected);
    }
}

CPPUNIT_TEST_FIXTURE(SwTiledRenderingTest, testTablePaintInvalidate)
{
    // Load a document with a table in it.
    SwXTextDocument* pXTextDocument = createDoc("table-paint-invalidate.odt");
    SwWrtShell* pWrtShell = getSwDocShell()->GetWrtShell();
    setupCOKitViewCallback(pWrtShell->GetSfxViewShell());
    // Enter the table.
    pWrtShell->Down(/*bSelect=*/false);
    Scheduler::ProcessEventsToIdle();
    m_nInvalidations = 0;

    // Paint a tile.
    size_t nCanvasWidth = 256;
    size_t nCanvasHeight = 256;
    std::vector<unsigned char> aPixmap(nCanvasWidth * nCanvasHeight * 4, 0);
    ScopedVclPtrInstance<VirtualDevice> pDevice(DeviceFormat::WITHOUT_ALPHA);
    pDevice->SetBackground(Wallpaper(COL_TRANSPARENT));
    pDevice->SetOutputSizePixelScaleOffsetAndKitBuffer(Size(nCanvasWidth, nCanvasHeight),
                                                    1.0, Point(), aPixmap.data());
    pXTextDocument->paintTile(*pDevice, nCanvasWidth, nCanvasHeight, m_aInvalidation.Left(),
                              m_aInvalidation.Top(), /*nTileWidth=*/1000,
                              /*nTileHeight=*/1000);
    Scheduler::ProcessEventsToIdle();

    // Without the accompanying fix in place, this test would have failed with
    // - Expected: 0
    // - Actual  : 5
    // i.e. paint generated an invalidation, which caused a loop.
    CPPUNIT_ASSERT_EQUAL(0, m_nInvalidations);
}

CPPUNIT_TEST_FIXTURE(SwTiledRenderingTest, testTableCommentRemoveCallback)
{
    // Load a document with a comment in a table.
    SwXTextDocument* pXTextDocument = createDoc("testTableCommentRemoveCallback.odt");
    SwWrtShell* pWrtShell = getSwDocShell()->GetWrtShell();
    setupCOKitViewCallback(pWrtShell->GetSfxViewShell());
    SwTestViewCallback aView;

    // delete all characters
    comphelper::dispatchCommand(u".uno:SelectAll"_ustr, cpo::uno::Sequence<beans::PropertyValue>());
    Scheduler::ProcessEventsToIdle();
    pXTextDocument->postKeyEvent(COKitKeyEventType::DOWN, 0, KEY_DELETE);
    pXTextDocument->postKeyEvent(COKitKeyEventType::UP, 0, KEY_DELETE);
    Scheduler::ProcessEventsToIdle();

    //check for comment remove callback
    OString sAction(aView.m_aComment.get_child("action").get_value<std::string>());
    CPPUNIT_ASSERT_EQUAL("Remove"_ostr, sAction);
}

CPPUNIT_TEST_FIXTURE(SwTiledRenderingTest, testSpellOnlineRenderParameter)
{
    SwXTextDocument* pXTextDocument = createDoc("dummy.fodt");
    SwWrtShell* pWrtShell = getSwDocShell()->GetWrtShell();
    const SwViewOption* pOpt = pWrtShell->GetViewOptions();
    bool bSet = pOpt->IsOnlineSpell();

    cpo::uno::Sequence<beans::PropertyValue> aPropertyValues(comphelper::InitPropertySequence(
    {
        {u".uno:SpellOnline"_ustr, cpo::uno::Any(!bSet)},
    }));
    pXTextDocument->initializeForTiledRendering(aPropertyValues);
    CPPUNIT_ASSERT_EQUAL(!bSet, pOpt->IsOnlineSpell());
}

CPPUNIT_TEST_FIXTURE(SwTiledRenderingTest, testExtTextInputReadOnly)
{
    // Create a document with a protected section + a normal paragraph after it.
    SwXTextDocument* pXTextDocument = createDoc();
    uno::Reference<text::XTextViewCursorSupplier> xController(
        pXTextDocument->getCurrentController(), uno::UNO_QUERY);
    uno::Reference<text::XTextViewCursor> xCursor = xController->getViewCursor();
    uno::Reference<text::XText> xText = xCursor->getText();
    uno::Reference<text::XTextContent> xSection(
        pXTextDocument->createInstance(u"com.sun.star.text.TextSection"_ustr), uno::UNO_QUERY);
    uno::Reference<beans::XPropertySet> xSectionProps(xSection, uno::UNO_QUERY);
    xSectionProps->setPropertyValue(u"IsProtected"_ustr, cpo::uno::Any(true));
    xText->insertTextContent(xCursor, xSection, /*bAbsorb=*/true);

    // First paragraph is the protected section, is it empty?
    VclPtr<vcl::Window> pEditWin = pXTextDocument->getDocWindow();
    CPPUNIT_ASSERT(pEditWin);
    CPPUNIT_ASSERT(getParagraph(1)->getString().isEmpty());

    // Try to type into the protected section, is it still empty?
    SwWrtShell* pWrtShell = getSwDocShell()->GetWrtShell();
    pWrtShell->SttEndDoc(/*bStt=*/true);
    KitHelper::postExtTextEventAsync(pEditWin, COKitExtTextInputType::TEXTINPUT, u"x"_ustr);
    KitHelper::postExtTextEventAsync(pEditWin, COKitExtTextInputType::TEXTINPUT_END, u"x"_ustr);
    Scheduler::ProcessEventsToIdle();
    // Without the accompanying fix in place, this test would have failed, as it was possible to
    // type into the protected section.
    CPPUNIT_ASSERT(getParagraph(1)->getString().isEmpty());

    // Second paragraph is a normal paragraph, is it empty?
    pWrtShell->Down(/*bSelect=*/false);
    CPPUNIT_ASSERT(getParagraph(2)->getString().isEmpty());

    // Try to type into the protected section, does it have the typed content?
    KitHelper::postExtTextEventAsync(pEditWin, COKitExtTextInputType::TEXTINPUT, u"x"_ustr);
    KitHelper::postExtTextEventAsync(pEditWin, COKitExtTextInputType::TEXTINPUT_END, u"x"_ustr);
    Scheduler::ProcessEventsToIdle();
    CPPUNIT_ASSERT_EQUAL(u"x"_ustr, getParagraph(2)->getString());
}

CPPUNIT_TEST_FIXTURE(SwTiledRenderingTest, testBulletDeleteInvalidation)
{
    // Given a document with 3 paragraphs: first 2 is bulleted, the last is not.
    createDoc();
    SwWrtShell* pWrtShell = getSwDocShell()->GetWrtShell();
    pWrtShell->SplitNode();
    pWrtShell->Up(/*bSelect=*/false);
    pWrtShell->StartAllAction();
    pWrtShell->BulletOn();
    pWrtShell->EndAllAction();
    pWrtShell->Insert2(u"a"_ustr);
    pWrtShell->SplitNode();
    pWrtShell->Insert2(u"b"_ustr);
    pWrtShell->Down(/*bSelect=*/false);
    pWrtShell->GetLayout()->PaintSwFrame(*pWrtShell->GetOut(),
                                         pWrtShell->GetLayout()->getFrameArea());
    Scheduler::ProcessEventsToIdle();
    setupCOKitViewCallback(pWrtShell->GetSfxViewShell());
    m_aInvalidations = tools::Rectangle();

    // When pressing backspace in the last paragraph.
    pWrtShell->DelLeft();

    // Then the first paragraph should not be invalidated.
    SwRootFrame* pRoot = pWrtShell->GetLayout();
    SwFrame* pPage = pRoot->GetLower();
    SwFrame* pBody = pPage->GetLower();
    SwFrame* pFirstText = pBody->GetLower();
    tools::Rectangle aFirstTextRect = pFirstText->getFrameArea().SVRect();
    CPPUNIT_ASSERT(!aFirstTextRect.Overlaps(m_aInvalidations));
}

CPPUNIT_TEST_FIXTURE(SwTiledRenderingTest, testTdf155349)
{
    createDoc();
    SwWrtShell* pWrtShell = getSwDocShell()->GetWrtShell();
    Scheduler::ProcessEventsToIdle();
    setupCOKitViewCallback(pWrtShell->GetSfxViewShell());
    pWrtShell->Insert2(u"a"_ustr);
    Scheduler::ProcessEventsToIdle();
    pWrtShell->Insert2(u"b"_ustr);
    m_bFullInvalidateSeen = false;
    Scheduler::ProcessEventsToIdle();
    // before fix for tdf#155349 the total area got invalidated when changing one line
    CPPUNIT_ASSERT(!m_bFullInvalidateSeen);
}

CPPUNIT_TEST_FIXTURE(SwTiledRenderingTest, testBulletNoNumInvalidation)
{
    // Given a document with 3 paragraphs: all are bulleted.
    createDoc();
    SwWrtShell* pWrtShell = getSwDocShell()->GetWrtShell();
    pWrtShell->StartAllAction();
    pWrtShell->BulletOn();
    pWrtShell->EndAllAction();
    pWrtShell->Insert2(u"a"_ustr);
    pWrtShell->SplitNode();
    pWrtShell->Insert2(u"b"_ustr);
    pWrtShell->SplitNode();
    pWrtShell->GetLayout()->PaintSwFrame(*pWrtShell->GetOut(),
                                         pWrtShell->GetLayout()->getFrameArea());
    Scheduler::ProcessEventsToIdle();
    setupCOKitViewCallback(pWrtShell->GetSfxViewShell());
    m_aInvalidations = tools::Rectangle();

    // When pressing backspace in the last paragraph to turn bullets off.
    pWrtShell->StartAllAction();
    pWrtShell->NumOrNoNum(/*bDelete=*/false);
    pWrtShell->EndAllAction();

    // Then the first paragraph should not be invalidated.
    SwRootFrame* pRoot = pWrtShell->GetLayout();
    SwFrame* pPage = pRoot->GetLower();
    SwFrame* pBody = pPage->GetLower();
    SwFrame* pFirstText = pBody->GetLower();
    tools::Rectangle aFirstTextRect = pFirstText->getFrameArea().SVRect();
    CPPUNIT_ASSERT(!aFirstTextRect.Overlaps(m_aInvalidations));
}

CPPUNIT_TEST_FIXTURE(SwTiledRenderingTest, testBulletMultiDeleteInvalidation)
{
    // Given a document with 5 paragraphs: all are bulleted.
    createDoc();
    SwWrtShell* pWrtShell = getSwDocShell()->GetWrtShell();
    pWrtShell->StartAllAction();
    pWrtShell->BulletOn();
    pWrtShell->EndAllAction();
    // There is already an initial text node, so type 5 times, but split 4 times.
    for (int i = 0; i < 4; ++i)
    {
        pWrtShell->Insert2(u"a"_ustr);
        pWrtShell->SplitNode();
    }
    pWrtShell->Insert2(u"a"_ustr);
    // Go to the end of the 4th para.
    pWrtShell->Up(/*bSelect=*/false);
    pWrtShell->GetLayout()->PaintSwFrame(*pWrtShell->GetOut(),
                                         pWrtShell->GetLayout()->getFrameArea());
    Scheduler::ProcessEventsToIdle();
    setupCOKitViewCallback(pWrtShell->GetSfxViewShell());
    m_aInvalidations = tools::Rectangle();

    // When selecting and deleting several bullets: select till the end of the 2nd para and delete.
    pWrtShell->Up(/*bSelect=*/true, /*nCount=*/2);
    pWrtShell->DelRight();

    // Then the first paragraph should not be invalidated.
    SwRootFrame* pRoot = pWrtShell->GetLayout();
    SwFrame* pPage = pRoot->GetLower();
    SwFrame* pBody = pPage->GetLower();
    SwFrame* pFirstText = pBody->GetLower();
    tools::Rectangle aFirstTextRect = pFirstText->getFrameArea().SVRect();
    CPPUNIT_ASSERT(!aFirstTextRect.Overlaps(m_aInvalidations));
}

CPPUNIT_TEST_FIXTURE(SwTiledRenderingTest, testCondCollCopy)
{
    // Given a document with a custom Text Body cond style:
    SwXTextDocument* pXTextDocument = createDoc("cond-coll-copy.odt");
    cpo::uno::Sequence<beans::PropertyValue> aPropertyValues
        = { comphelper::makePropertyValue(u"Style"_ustr, u"Text body"_ustr),
            comphelper::makePropertyValue(u"FamilyName"_ustr, u"ParagraphStyles"_ustr) };
    dispatchCommand(mxComponent, u".uno:StyleApply"_ustr, aPropertyValues);
    SwWrtShell* pWrtShell = getSwDocShell()->GetWrtShell();
    pWrtShell->SelAll();

    // When getting the text selection, then make sure it doesn't crash:
    uno::Reference<datatransfer::XTransferable2> xTransferable(pXTextDocument->getSelection(),
                                                               cpo::uno::UNO_QUERY);
    datatransfer::DataFlavor aFlavor;
    aFlavor.MimeType = u"text/plain;charset=utf-16"_ustr;
    aFlavor.DataType = cppu::UnoType<OUString>::get();
    CPPUNIT_ASSERT(xTransferable->isDataFlavorSupported(aFlavor));
    // Without the accompanying fix in place, this test would have crashed.
    xTransferable->getTransferData(aFlavor);
}

CPPUNIT_TEST_FIXTURE(SwTiledRenderingTest, testRedlinePortions)
{
    // Given a document with 3 portions: before insert redline (foo), the insert redline (ins) and after insert
    // redline (bar):
    createDoc();
    SwDocShell* pDocShell = getSwDocShell();
    SwView* pView = pDocShell->GetView();
    pView->SetRedlineAuthor(u"first"_ustr);
    pDocShell->SetView(pView);
    SwWrtShell* pWrtShell = pDocShell->GetWrtShell();
    pWrtShell->Insert(u"foo"_ustr);
    pDocShell->SetChangeRecording(true);
    pWrtShell->Insert(u"ins"_ustr);
    pDocShell->SetChangeRecording(false);
    pWrtShell->Insert(u"bar after"_ustr);

    // When deleting "fooinsbar":
    pView->SetRedlineAuthor(u"second"_ustr);
    pDocShell->SetView(pView);
    pWrtShell->SttEndDoc(/*bStt*/true);
    pWrtShell->Right(SwCursorSkipMode::Chars, /*bSelect=*/true, /*nCount=*/9, /*bBasicCall=*/false);
    pDocShell->SetChangeRecording(true);
    pWrtShell->Delete();

    // Then make sure that the portion list is updated, so "bar" can be marked as deleted without
    // marking " after" as well:
    xmlDocUniquePtr pXmlDoc = parseLayoutDump();
    assertXPath(pXmlDoc, "//SwParaPortion/SwLineLayout/SwLinePortion[1]", "portion", u"foo");
    assertXPath(pXmlDoc, "//SwParaPortion/SwLineLayout/SwLinePortion[2]", "portion", u"ins");
    // Without the accompanying fix in place, this test would have failed width:
    // - Expected: bar
    // - Actual  : bar after
    // i.e. the portion list was outdated, even " after" was marked as deleted.
    assertXPath(pXmlDoc, "//SwParaPortion/SwLineLayout/SwLinePortion[3]", "portion", u"bar");
    assertXPath(pXmlDoc, "//SwParaPortion/SwLineLayout/SwLinePortion[4]", "portion", u" after");
}

CPPUNIT_TEST_FIXTURE(SwTiledRenderingTest, testContentControl)
{
    // Given a document with a content control:
    SwXTextDocument* pXTextDocument = createDoc();
    uno::Reference<text::XText> xText = pXTextDocument->getText();
    uno::Reference<text::XTextCursor> xCursor = xText->createTextCursor();
    xText->insertString(xCursor, u"test"_ustr, /*bAbsorb=*/false);
    xCursor->gotoStart(/*bExpand=*/false);
    xCursor->gotoEnd(/*bExpand=*/true);
    uno::Reference<text::XTextContent> xContentControl(
        pXTextDocument->createInstance(u"com.sun.star.text.ContentControl"_ustr), uno::UNO_QUERY);
    uno::Reference<beans::XPropertySet> xContentControlProps(xContentControl, uno::UNO_QUERY);
    xContentControlProps->setPropertyValue(u"Alias"_ustr, cpo::uno::Any(u"my alias"_ustr));
    xText->insertTextContent(xCursor, xContentControl, /*bAbsorb=*/true);
    SwWrtShell* pWrtShell = getSwDocShell()->GetWrtShell();
    setupCOKitViewCallback(pWrtShell->GetSfxViewShell());
    pWrtShell->SttEndDoc(/*bStt=*/true);
    m_aContentControl.clear();

    // When entering that content control (chars 2-7 are the content control):
    pWrtShell->Right(SwCursorSkipMode::Chars, /*bSelect=*/false, /*nCount=*/5, /*bBasicCall=*/false);

    // Then make sure that the callback is emitted:
    // Without the accompanying fix in place, this test would have failed, no callback was emitted.
    CPPUNIT_ASSERT(!m_aContentControl.isEmpty());
    {
        std::stringstream aStream((std::string(m_aContentControl)));
        boost::property_tree::ptree aTree;
        boost::property_tree::read_json(aStream, aTree);
        OString sAction( aTree.get_child("action").get_value<std::string>() );
        CPPUNIT_ASSERT_EQUAL("show"_ostr, sAction);
        OString sRectangles( aTree.get_child("rectangles").get_value<std::string>() );
        CPPUNIT_ASSERT(!sRectangles.isEmpty());
        // Without the accompanying fix in place, this test would have failed width:
        // uncaught exception of type std::exception (or derived).
        // - No such node (alias)
        OString sAlias( aTree.get_child("alias").get_value<std::string>() );
        CPPUNIT_ASSERT_EQUAL("my alias"_ostr, sAlias);
    }

    // And when leaving that content control:
    pWrtShell->SttEndDoc(/*bStt=*/true);

    // Then make sure that the callback is emitted again:
    std::stringstream aStream((std::string(m_aContentControl)));
    boost::property_tree::ptree aTree;
    boost::property_tree::read_json(aStream, aTree);
    OString sAction( aTree.get_child("action").get_value<std::string>() );
    CPPUNIT_ASSERT_EQUAL("hide"_ostr, sAction);
}

CPPUNIT_TEST_FIXTURE(SwTiledRenderingTest, testDropDownContentControl)
{
    // Given a document with a dropdown content control:
    SwXTextDocument* pXTextDocument = createDoc();
    SwWrtShell* pWrtShell = getSwDocShell()->GetWrtShell();
    setupCOKitViewCallback(pWrtShell->GetSfxViewShell());
    uno::Reference<lang::XMultiServiceFactory> xMSF(mxComponent, uno::UNO_QUERY);
    uno::Reference<text::XTextDocument> xTextDocument(mxComponent, uno::UNO_QUERY);
    uno::Reference<text::XText> xText = xTextDocument->getText();
    uno::Reference<text::XTextCursor> xCursor = xText->createTextCursor();
    xText->insertString(xCursor, u"choose an item"_ustr, /*bAbsorb=*/false);
    xCursor->gotoStart(/*bExpand=*/false);
    xCursor->gotoEnd(/*bExpand=*/true);
    uno::Reference<text::XTextContent> xContentControl(
        xMSF->createInstance(u"com.sun.star.text.ContentControl"_ustr), uno::UNO_QUERY);
    uno::Reference<beans::XPropertySet> xContentControlProps(xContentControl, uno::UNO_QUERY);
    {
        cpo::uno::Sequence<beans::PropertyValues> aListItems = {
            {
                comphelper::makePropertyValue(u"DisplayText"_ustr, cpo::uno::Any(u"red"_ustr)),
                comphelper::makePropertyValue(u"Value"_ustr, cpo::uno::Any(u"R"_ustr)),
            },
            {
                comphelper::makePropertyValue(u"DisplayText"_ustr, cpo::uno::Any(u"green"_ustr)),
                comphelper::makePropertyValue(u"Value"_ustr, cpo::uno::Any(u"G"_ustr)),
            },
            {
                comphelper::makePropertyValue(u"DisplayText"_ustr, cpo::uno::Any(u"blue"_ustr)),
                comphelper::makePropertyValue(u"Value"_ustr, cpo::uno::Any(u"B"_ustr)),
            },
        };
        xContentControlProps->setPropertyValue(u"ListItems"_ustr, cpo::uno::Any(aListItems));
    }
    xText->insertTextContent(xCursor, xContentControl, /*bAbsorb=*/true);
    pWrtShell->SttEndDoc(/*bStt=*/true);
    m_aContentControl.clear();

    // When entering that content control:
    pWrtShell->Right(SwCursorSkipMode::Chars, /*bSelect=*/false, /*nCount=*/1, /*bBasicCall=*/false);

    // Then make sure that the callback is emitted:
    CPPUNIT_ASSERT(!m_aContentControl.isEmpty());
    {
        std::stringstream aStream((std::string(m_aContentControl)));
        boost::property_tree::ptree aTree;
        boost::property_tree::read_json(aStream, aTree);
        OString sAction( aTree.get_child("action").get_value<std::string>() );
        CPPUNIT_ASSERT_EQUAL("show"_ostr, sAction);
        OString sRectangles( aTree.get_child("rectangles").get_value<std::string>() );
        CPPUNIT_ASSERT(!sRectangles.isEmpty());
        boost::optional<boost::property_tree::ptree&> oItems = aTree.get_child_optional("items");
        CPPUNIT_ASSERT(oItems);
        static const std::vector<std::string> vExpected = { "red", "green", "blue" };
        size_t i = 0;
        for (const auto& rItem : *oItems)
        {
            CPPUNIT_ASSERT_EQUAL(vExpected[i++], rItem.second.get_value<std::string>());
        }
    }

    // And when selecting the 2nd item (green):
    std::map<OUString, OUString> aArguments;
    aArguments.emplace("type", "drop-down");
    aArguments.emplace("selected", "1");
    pXTextDocument->executeContentControlEvent(aArguments);

    // Then make sure that the document is updated accordingly:
    SwTextNode* pTextNode = pWrtShell->GetCursor()->GetPointNode().GetTextNode();
    // Without the accompanying fix in place, this test would have failed with:
    // - Expected: green
    // - Actual  : choose an item
    // i.e. the document text was not updated.
    CPPUNIT_ASSERT_EQUAL(u"green"_ustr, pTextNode->GetExpandText(pWrtShell->GetLayout()));
}

CPPUNIT_TEST_FIXTURE(SwTiledRenderingTest, testDropDownContentControlAltDown)
{
    // Given a document with a dropdown content control:
    SwXTextDocument* pXTextDocument = createDoc();
    SwWrtShell* pWrtShell = getSwDocShell()->GetWrtShell();
    setupCOKitViewCallback(pWrtShell->GetSfxViewShell());
    auto xMSF = mxComponent.queryThrow<lang::XMultiServiceFactory>();
    uno::Reference<text::XText> xText = mxComponent.queryThrow<text::XTextDocument>()->getText();
    uno::Reference<text::XTextCursor> xCursor = xText->createTextCursor();
    xText->insertString(xCursor, u"choose an item"_ustr, /*bAbsorb=*/false);
    xCursor->gotoStart(/*bExpand=*/false);
    xCursor->gotoEnd(/*bExpand=*/true);
    auto xContentControl = xMSF->createInstance(u"com.sun.star.text.ContentControl"_ustr)
                               .queryThrow<text::XTextContent>();
    auto xContentControlProps = xContentControl.queryThrow<beans::XPropertySet>();
    {
        cpo::uno::Sequence<beans::PropertyValues> aListItems = {
            {
                comphelper::makePropertyValue(u"DisplayText"_ustr, cpo::uno::Any(u"red"_ustr)),
                comphelper::makePropertyValue(u"Value"_ustr, cpo::uno::Any(u"R"_ustr)),
            },
            {
                comphelper::makePropertyValue(u"DisplayText"_ustr, cpo::uno::Any(u"green"_ustr)),
                comphelper::makePropertyValue(u"Value"_ustr, cpo::uno::Any(u"G"_ustr)),
            },
        };
        xContentControlProps->setPropertyValue(u"ListItems"_ustr, cpo::uno::Any(aListItems));
    }
    xText->insertTextContent(xCursor, xContentControl, /*bAbsorb=*/true);
    pWrtShell->SttEndDoc(/*bStt=*/true);
    pWrtShell->Right(SwCursorSkipMode::Chars, /*bSelect=*/false, /*nCount=*/1,
                     /*bBasicCall=*/false);
    m_aContentControls.clear();

    // When pressing Alt+Down in it:
    pXTextDocument->postKeyEvent(COKitKeyEventType::DOWN, 0, KEY_DOWN | KEY_MOD2);
    pXTextDocument->postKeyEvent(COKitKeyEventType::UP, 0, KEY_DOWN | KEY_MOD2);
    Scheduler::ProcessEventsToIdle();

    // Then the client is asked to show the list:
    // Without the fix, no popup was asked for, as the list was a popup of the engine nobody saw.
    CPPUNIT_ASSERT(std::ranges::any_of(m_aContentControls, [](const OString& rPayload) {
        std::stringstream aStream((std::string(rPayload)));
        boost::property_tree::ptree aTree;
        boost::property_tree::read_json(aStream, aTree);
        return aTree.get<std::string>("action") == "popup";
    }));
}

CPPUNIT_TEST_FIXTURE(SwTiledRenderingTest, testPictureContentControl)
{
    // Given a document with a picture content control:
    SwXTextDocument* pXTextDocument = createDoc();
    SwWrtShell* pWrtShell = getSwDocShell()->GetWrtShell();
    setupCOKitViewCallback(pWrtShell->GetSfxViewShell());
    uno::Reference<lang::XMultiServiceFactory> xMSF(mxComponent, uno::UNO_QUERY);
    uno::Reference<text::XTextDocument> xTextDocument(mxComponent, uno::UNO_QUERY);
    uno::Reference<text::XText> xText = xTextDocument->getText();
    uno::Reference<text::XTextCursor> xCursor = xText->createTextCursor();
    uno::Reference<beans::XPropertySet> xTextGraphic(
        xMSF->createInstance(u"com.sun.star.text.TextGraphicObject"_ustr), uno::UNO_QUERY);
    xTextGraphic->setPropertyValue(u"AnchorType"_ustr,
                                   cpo::uno::Any(text::TextContentAnchorType_AS_CHARACTER));
    uno::Reference<text::XTextContent> xTextContent(xTextGraphic, uno::UNO_QUERY);
    xText->insertTextContent(xCursor, xTextContent, false);
    xCursor->gotoStart(/*bExpand=*/false);
    xCursor->gotoEnd(/*bExpand=*/true);
    uno::Reference<text::XTextContent> xContentControl(
        xMSF->createInstance(u"com.sun.star.text.ContentControl"_ustr), uno::UNO_QUERY);
    uno::Reference<beans::XPropertySet> xContentControlProps(xContentControl, uno::UNO_QUERY);
    xContentControlProps->setPropertyValue(u"ShowingPlaceHolder"_ustr, cpo::uno::Any(true));
    xContentControlProps->setPropertyValue(u"Picture"_ustr, cpo::uno::Any(true));
    xText->insertTextContent(xCursor, xContentControl, /*bAbsorb=*/true);
    pWrtShell->SttEndDoc(/*bStt=*/true);
    m_aContentControl.clear();

    // When clicking on that content control:
    pWrtShell->GotoObj(/*bNext=*/true, GotoObjFlags::Any);
    pWrtShell->EnterSelFrameMode();
    const SwFrameFormat* pFlyFormat = pWrtShell->GetFlyFrameFormat();
    const SwFormatAnchor& rFormatAnchor = pFlyFormat->GetAnchor();
    const SwNode* pAnchorNode = rFormatAnchor.GetAnchorNode();
    const SwTextNode* pTextNode = pAnchorNode->GetTextNode();
    SwTextAttr* pAttr = pTextNode->GetTextAttrForCharAt(0, RES_TXTATR_CONTENTCONTROL);
    auto pTextContentControl = static_txtattr_cast<SwTextContentControl*>(pAttr);
    auto& rFormatContentControl
        = static_cast<SwFormatContentControl&>(pTextContentControl->GetAttr());
    pWrtShell->GotoContentControl(rFormatContentControl);

    // Then make sure that the callback is emitted:
    // Without the accompanying fix in place, this test would have failed, no callback was emitted.
    CPPUNIT_ASSERT(!m_aContentControl.isEmpty());
    std::stringstream aStream((std::string(m_aContentControl)));
    boost::property_tree::ptree aTree;
    boost::property_tree::read_json(aStream, aTree);
    OString sAction( aTree.get_child("action").get_value<std::string>() );
    CPPUNIT_ASSERT_EQUAL("change-picture"_ostr, sAction);

    // And when clicking again, as after a cancelled file picker:
    m_aContentControl.clear();
    pWrtShell->GotoContentControl(rFormatContentControl);

    // Then make sure that the placeholder still asks for a picture:
    // Without the accompanying fix in place, this test would have failed, the placeholder was
    // taken as the picture once the file picker was asked for.
    CPPUNIT_ASSERT(!m_aContentControl.isEmpty());

    // And when replacing the image:
    std::map<OUString, OUString> aArguments;
    aArguments.emplace("type", "picture");
    OUString aURL = m_directories.getURLFromSrc(u"sw/qa/extras/uiwriter/data/ole2.png");
    aArguments.emplace("changed", aURL);
    pXTextDocument->executeContentControlEvent(aArguments);

    // Then make sure that the document is updated accordingly:
    uno::Reference<drawing::XShape> xShape = getShape(1);
    auto xGraphic = getProperty<uno::Reference<beans::XPropertySet>>(xShape, u"Graphic"_ustr);
    // Without the accompanying fix in place, this test would have failed, xGraphic was empty after
    // executeContentControlEvent().
    CPPUNIT_ASSERT(xGraphic.is());
    CPPUNIT_ASSERT_EQUAL(u"image/png"_ustr, getProperty<OUString>(xGraphic, u"MimeType"_ustr));
    CPPUNIT_ASSERT(!rFormatContentControl.GetContentControl()->GetShowingPlaceHolder());

}

CPPUNIT_TEST_FIXTURE(SwTiledRenderingTest, testDateContentControl)
{
    // Given a document with a date content control:
    SwXTextDocument* pXTextDocument = createDoc();
    SwWrtShell* pWrtShell = getSwDocShell()->GetWrtShell();
    setupCOKitViewCallback(pWrtShell->GetSfxViewShell());
    uno::Reference<lang::XMultiServiceFactory> xMSF(mxComponent, uno::UNO_QUERY);
    uno::Reference<text::XTextDocument> xTextDocument(mxComponent, uno::UNO_QUERY);
    uno::Reference<text::XText> xText = xTextDocument->getText();
    uno::Reference<text::XTextCursor> xCursor = xText->createTextCursor();
    xText->insertString(xCursor, u"choose a date"_ustr, /*bAbsorb=*/false);
    xCursor->gotoStart(/*bExpand=*/false);
    xCursor->gotoEnd(/*bExpand=*/true);
    uno::Reference<text::XTextContent> xContentControl(
        xMSF->createInstance(u"com.sun.star.text.ContentControl"_ustr), uno::UNO_QUERY);
    uno::Reference<beans::XPropertySet> xContentControlProps(xContentControl, uno::UNO_QUERY);
    xContentControlProps->setPropertyValue(u"Date"_ustr, cpo::uno::Any(true));
    xContentControlProps->setPropertyValue(u"DateFormat"_ustr, cpo::uno::Any(u"YYYY-MM-DD"_ustr));
    xContentControlProps->setPropertyValue(u"DateLanguage"_ustr, cpo::uno::Any(u"en-US"_ustr));
    xText->insertTextContent(xCursor, xContentControl, /*bAbsorb=*/true);
    pWrtShell->SttEndDoc(/*bStt=*/true);
    m_aContentControl.clear();

    // When entering that content control:
    pWrtShell->Right(SwCursorSkipMode::Chars, /*bSelect=*/false, /*nCount=*/1, /*bBasicCall=*/false);

    // Then make sure that the callback is emitted:
    CPPUNIT_ASSERT(!m_aContentControl.isEmpty());
    {
        std::stringstream aStream((std::string(m_aContentControl)));
        boost::property_tree::ptree aTree;
        boost::property_tree::read_json(aStream, aTree);
        OString sAction( aTree.get_child("action").get_value<std::string>() );
        CPPUNIT_ASSERT_EQUAL("show"_ostr, sAction);
        OString sRectangles( aTree.get_child("rectangles").get_value<std::string>() );
        CPPUNIT_ASSERT(!sRectangles.isEmpty());
        boost::optional<boost::property_tree::ptree&> oDate = aTree.get_child_optional("date");
        CPPUNIT_ASSERT(oDate);
    }

    // And when selecting a date:
    std::map<OUString, OUString> aArguments;
    aArguments.emplace("type", "date");
    aArguments.emplace("selected", "2022-05-30T00:00:00Z");
    pXTextDocument->executeContentControlEvent(aArguments);

    // Then make sure that the document is updated accordingly:
    SwTextNode* pTextNode = pWrtShell->GetCursor()->GetPointNode().GetTextNode();
    // Without the accompanying fix in place, this test would have failed with:
    // - Expected: 2022-05-30
    // - Actual  : choose a date
    // i.e. the document text was not updated.
    CPPUNIT_ASSERT_EQUAL(u"2022-05-30"_ustr, pTextNode->GetExpandText(pWrtShell->GetLayout()));
}

CPPUNIT_TEST_FIXTURE(SwTiledRenderingTest, testDateContentControlAltDown)
{
    // Given a document with a date content control holding a date:
    SwXTextDocument* pXTextDocument = createDoc();
    SwWrtShell* pWrtShell = getSwDocShell()->GetWrtShell();
    setupCOKitViewCallback(pWrtShell->GetSfxViewShell());
    auto xMSF = mxComponent.queryThrow<lang::XMultiServiceFactory>();
    uno::Reference<text::XText> xText = mxComponent.queryThrow<text::XTextDocument>()->getText();
    uno::Reference<text::XTextCursor> xCursor = xText->createTextCursor();
    xText->insertString(xCursor, u"2026-10-21"_ustr, /*bAbsorb=*/false);
    xCursor->gotoStart(/*bExpand=*/false);
    xCursor->gotoEnd(/*bExpand=*/true);
    auto xContentControl = xMSF->createInstance(u"com.sun.star.text.ContentControl"_ustr)
                               .queryThrow<text::XTextContent>();
    auto xContentControlProps = xContentControl.queryThrow<beans::XPropertySet>();
    xContentControlProps->setPropertyValue(u"Date"_ustr, cpo::uno::Any(true));
    xContentControlProps->setPropertyValue(u"DateFormat"_ustr, cpo::uno::Any(u"YYYY-MM-DD"_ustr));
    xContentControlProps->setPropertyValue(u"DateLanguage"_ustr, cpo::uno::Any(u"en-US"_ustr));
    xContentControlProps->setPropertyValue(u"CurrentDate"_ustr,
                                           cpo::uno::Any(u"2026-10-21T00:00:00Z"_ustr));
    xText->insertTextContent(xCursor, xContentControl, /*bAbsorb=*/true);
    pWrtShell->SttEndDoc(/*bStt=*/true);
    m_aContentControls.clear();

    // When entering it, and pressing Alt+Down there:
    pWrtShell->Right(SwCursorSkipMode::Chars, /*bSelect=*/false, /*nCount=*/1,
                     /*bBasicCall=*/false);
    pXTextDocument->postKeyEvent(COKitKeyEventType::DOWN, 0, KEY_DOWN | KEY_MOD2);
    pXTextDocument->postKeyEvent(COKitKeyEventType::UP, 0, KEY_DOWN | KEY_MOD2);
    Scheduler::ProcessEventsToIdle();

    // Then the client gets the date to open the calendar on, and is asked to open it:
    // Without the fix, there was no current date, and no popup was asked for.
    std::vector<boost::property_tree::ptree> aTrees;
    for (const OString& rPayload : m_aContentControls)
    {
        std::stringstream aStream((std::string(rPayload)));
        boost::property_tree::read_json(aStream, aTrees.emplace_back());
    }
    CPPUNIT_ASSERT(!aTrees.empty());
    CPPUNIT_ASSERT_EQUAL(std::string("show"), aTrees.front().get<std::string>("action"));
    CPPUNIT_ASSERT_EQUAL(std::string("2026-10-21T00:00:00Z"),
                         aTrees.front().get<std::string>("currentDate", ""));
    CPPUNIT_ASSERT(std::ranges::any_of(aTrees, [](const boost::property_tree::ptree& rTree) {
        return rTree.get<std::string>("action") == "popup";
    }));
}

CPPUNIT_TEST_FIXTURE(SwTiledRenderingTest, testAuthorField)
{
    SwXTextDocument* pXTextDocument = createDoc();
    static constexpr OUString sAuthor(u"Abcd Xyz"_ustr);

    cpo::uno::Sequence<beans::PropertyValue> aPropertyValues1(comphelper::InitPropertySequence(
    {
        {u".uno:Author"_ustr, cpo::uno::Any(sAuthor)},
    }));
    pXTextDocument->initializeForTiledRendering(aPropertyValues1);

    auto insertAuthorField = [this]()
    {
        uno::Reference<lang::XMultiServiceFactory> const xMSF(mxComponent, uno::UNO_QUERY_THROW);
        uno::Reference<text::XTextDocument> const xTD(mxComponent, uno::UNO_QUERY_THROW);

        auto const xText = xTD->getText();
        auto const xTextCursor = xText->createTextCursor();
        CPPUNIT_ASSERT(xTextCursor.is());

        xTextCursor->gotoEnd(false);

        uno::Reference<text::XTextField> const xTextField(
            xMSF->createInstance(u"com.sun.star.text.textfield.Author"_ustr), uno::UNO_QUERY_THROW);

        uno::Reference<beans::XPropertySet> xTextFieldProps(xTextField, uno::UNO_QUERY_THROW);
        xTextFieldProps->setPropertyValue(u"FullName"_ustr, cpo::uno::Any(true));

        xText->insertTextContent(xTextCursor, xTextField, false);
    };

    insertAuthorField();
    Scheduler::ProcessEventsToIdle();

    xmlDocUniquePtr pXmlDoc = parseLayoutDump();

    assertXPath(pXmlDoc, "/root/page[1]/body/txt[1]/SwParaPortion[1]/SwLineLayout[1]/SwFieldPortion[1]", "expand", sAuthor);
}

CPPUNIT_TEST_FIXTURE(SwTiledRenderingTest, testSavedAuthorField)
{
    SwXTextDocument* pXTextDocument = createDoc("savedauthorfield.odt");
    static constexpr OUString sAuthor(u"XYZ ABCD"_ustr);
    cpo::uno::Sequence<beans::PropertyValue> aPropertyValues1(comphelper::InitPropertySequence(
    {
        {u".uno:Author"_ustr, cpo::uno::Any(sAuthor)},
    }));
    pXTextDocument->initializeForTiledRendering(aPropertyValues1);

    Scheduler::ProcessEventsToIdle();

    xmlDocUniquePtr pXmlDoc = parseLayoutDump();
    assertXPath(pXmlDoc, "/root/page[1]/body/txt[1]/SwParaPortion[1]/SwLineLayout[1]/SwFieldPortion[1]", "expand", sAuthor);
}

CPPUNIT_TEST_FIXTURE(SwTiledRenderingTest, testRedlineCommentSavedEmpty)
{
    // Given a recorded insertion with the comment "Old", and the cursor inside the insertion:
    SwXTextDocument* pXTextDoc = createDoc();
    SwWrtShell* pWrtShell = pXTextDoc->GetDocShell()->GetWrtShell();
    pWrtShell->SetRedlineFlagsAndCheckInsMode(RedlineFlags::On | RedlineFlags::ShowMask);
    pWrtShell->Insert(u"test"_ustr);
    pWrtShell->Left(SwCursorSkipMode::Chars, /*bSelect=*/false, 1, /*bBasicCall=*/false);
    // The comment of the only tracked change in the document.
    auto redlineComment = [this]() {
        auto xRedlinesSupplier = mxComponent.queryThrow<document::XRedlinesSupplier>();
        auto xEnumeration = xRedlinesSupplier->getRedlines()->createEnumeration();
        CPPUNIT_ASSERT(xEnumeration->hasMoreElements());
        auto xRedline = xEnumeration->nextElement().queryThrow<beans::XPropertySet>();
        CPPUNIT_ASSERT(!xEnumeration->hasMoreElements());
        return xRedline->getPropertyValue(u"RedlineComment"_ustr).get<OUString>();
    };
    dispatchCommand(mxComponent, u".uno:CommentChangeTracking"_ustr,
                    { comphelper::makePropertyValue(u"Text"_ustr, u"Old"_ustr) });
    CPPUNIT_ASSERT_EQUAL(u"Old"_ustr, redlineComment());

    // When the client saves the comment empty:
    dispatchCommand(mxComponent, u".uno:CommentChangeTracking"_ustr,
                    { comphelper::makePropertyValue(u"Text"_ustr, OUString()) });

    // Then the comment is removed, without a dialog to answer:
    CPPUNIT_ASSERT_EQUAL(OUString(), redlineComment());
}

CPPUNIT_TEST_FIXTURE(SwTiledRenderingTest, testRedlineTooltip)
{
    SwXTextDocument* pXTextDoc = createDoc();
    SwWrtShell* pWrtShell = pXTextDoc->GetDocShell()->GetWrtShell();
    CPPUNIT_ASSERT(pWrtShell);
    setupCOKitViewCallback(pWrtShell->GetSfxViewShell());
    pWrtShell->SetRedlineFlagsAndCheckInsMode(RedlineFlags::On | RedlineFlags::ShowMask);
    uno::Reference<text::XText> xText(pXTextDoc->getText(), uno::UNO_SET_THROW);
    xText->insertString(xText->getEnd(), u"test"_ustr, /*bAbsorb=*/false);

    SwShellCursor* pShellCursor = pWrtShell->getShellCursor(false);
    CPPUNIT_ASSERT(pShellCursor);

    pWrtShell->EndOfSection(/*bSelect=*/false);
    Point aEnd = pShellCursor->GetSttPos();
    pWrtShell->StartOfSection(/*bSelect=*/false);
    Point aStart = pShellCursor->GetSttPos();
    Point aMiddle((aStart.getX() + aEnd.getX()) / 2, (aStart.getY() + aEnd.getY()) / 2);
    pXTextDoc->postMouseEvent(COKitMouseEventType::MOVE, aMiddle.getX(), aMiddle.getY(), 1, 0, 0);
    Scheduler::ProcessEventsToIdle();

    CPPUNIT_ASSERT(m_aTooltip.text.starts_with("Inserted: "));

    std::vector<OUString> vec = comphelper::string::split(OUString::fromUtf8(m_aTooltip.rect), ',');
    CPPUNIT_ASSERT_EQUAL(size_t(4), vec.size());
    CPPUNIT_ASSERT(vec[0].toInt32() != 0);
    CPPUNIT_ASSERT(vec[1].toInt32() != 0);
    CPPUNIT_ASSERT(vec[2].toInt32() != 0);
    CPPUNIT_ASSERT(vec[3].toInt32() != 0);
}

// toggling Formatting Marks on/off for one view should have no effect on other views
CPPUNIT_TEST_FIXTURE(SwTiledRenderingTest, testToggleFormattingMarks)
{
    SwXTextDocument* pXTextDocument = createDoc();
    int nView1 = KitHelper::getCurrentView();

    KitHelper::createView();
    int nView2 = KitHelper::getCurrentView();
    pXTextDocument->initializeForTiledRendering(cpo::uno::Sequence<beans::PropertyValue>());

    KitHelper::setView(nView1);
    SwTestViewCallback aView1;

    KitHelper::setView(nView2);
    SwTestViewCallback aView2;

    OString sOrigView2RenderState = pXTextDocument->getViewRenderState();

    comphelper::dispatchCommand(u".uno:ControlCodes"_ustr, {});

    Scheduler::ProcessEventsToIdle();

    // 1. change to view #2 shouldn't result in an update to view #1 renderstate
    CPPUNIT_ASSERT(aView1.m_aViewRenderState.isEmpty());
    // 2. toggling on ControlCodes should result in view #2 render state reporting
    // 'P' for Pilcrow
    CPPUNIT_ASSERT_EQUAL(OString("P" + sOrigView2RenderState), aView2.m_aViewRenderState);
}

// toggling chart into dark mode should switch not leave text as black
CPPUNIT_TEST_FIXTURE(SwTiledRenderingTest, testSwitchingChartToDarkMode)
{
    addDarkLightThemes(COL_BLACK, COL_WHITE);
    SwXTextDocument* pXTextDocument = createDoc("large-chart-labels.odt");
    CPPUNIT_ASSERT(pXTextDocument);

    SwView* pView = getSwDocShell()->GetView();
    uno::Reference<frame::XFrame> xFrame = pView->GetViewFrame().GetFrame().GetFrameInterface();
    cpo::uno::Sequence<beans::PropertyValue> aPropertyValues = comphelper::InitPropertySequence(
        {
            { u"NewTheme"_ustr, cpo::uno::Any(u"Dark"_ustr) },
        }
    );
    comphelper::dispatchCommand(u".uno:ChangeTheme"_ustr, xFrame, aPropertyValues);
    CPPUNIT_ASSERT_EQUAL("S;Dark"_ostr, pXTextDocument->getViewRenderState());

    Bitmap aBitmap(getTile(pXTextDocument));
    Size aSize = aBitmap.GetSizePixel();

#ifdef DBGDUMP
    SvFileStream aNew("/tmp/dump.png", StreamMode::WRITE | StreamMode::TRUNC);
    vcl::PngImageWriter aPNGWriter(aNew);
    aPNGWriter.write(aBitmap);
#endif

    int nBlackPixels = 0;
    int nWhitePixels = 0;
    BitmapScopedReadAccess pAccess(aBitmap);
    for (tools::Long x = 0; x < aSize.Width(); ++x)
    {
        for (tools::Long y = 0; y < aSize.Height(); ++y)
        {
            Color aActualColor(pAccess->GetPixel(y, x));
            if (aActualColor.IsDark()) // ignore antialiasing
                ++nBlackPixels;
            else
                ++nWhitePixels;
        }
    }
    // text in white on black background should have both colors dominated by black
    // background
    CPPUNIT_ASSERT(nBlackPixels > 0);
    CPPUNIT_ASSERT(nWhitePixels > 0);
    CPPUNIT_ASSERT(nBlackPixels > nWhitePixels);
}

static OUString getPdfTextAndAssertFillColor(const OUString& rURL, const Color& rExpectedColor)
{
    std::shared_ptr<vcl::pdf::PDFium> pPDFium = vcl::pdf::PDFiumLibrary::get();
    CPPUNIT_ASSERT(pPDFium);

    SvFileStream aPDFFile(rURL, StreamMode::READ);
    SvMemoryStream aMemory;
    aMemory.WriteStream(aPDFFile);
    std::unique_ptr<vcl::pdf::PDFiumDocument> pPdfDocument
        = pPDFium->openDocument(aMemory.GetData(), aMemory.GetSize(), OString());
    CPPUNIT_ASSERT(pPdfDocument);

    OUString aText;
    int nTextObjectCount = 0;
    for (int nPage = 0; nPage < pPdfDocument->getPageCount(); ++nPage)
    {
        auto pPage = pPdfDocument->openPage(nPage);
        CPPUNIT_ASSERT(pPage);
        auto pTextPage = pPage->getTextPage();
        CPPUNIT_ASSERT(pTextPage);
        for (int nObject = 0; nObject < pPage->getObjectCount(); ++nObject)
        {
            auto pObject = pPage->getObject(nObject);
            if (pObject->getType() != vcl::pdf::PDFPageObjectType::Text)
                continue;

            ++nTextObjectCount;
            CPPUNIT_ASSERT_EQUAL(rExpectedColor, pObject->getFillColor());
            aText += pObject->getText(pTextPage);
        }
    }
    CPPUNIT_ASSERT(nTextObjectCount > 0);
    return aText;
}

// Regressions for tdf#172906 and tdf#173040: automatic textbox text must
// remain visible in the exported PDF, and normal paragraph text must remain.
CPPUNIT_TEST_FIXTURE(SwTiledRenderingTest, testTdf172906Tdf173040DarkModeTextBoxPDF)
{
    if (!vcl::pdf::PDFiumLibrary::get())
        return;

    const bool bOriginalWhiteBackground = ThemeColors::UseOnlyWhiteDocBackground();
    comphelper::ScopeGuard aRestore(
        [bOriginalWhiteBackground]
        { ThemeColors::SetUseOnlyWhiteDocBackground(bOriginalWhiteBackground); });
    ThemeColors::SetUseOnlyWhiteDocBackground(false);
    addDarkLightThemes(COL_BLACK, COL_WHITE);

    SwXTextDocument* pXTextDocument = createDoc("tdf173040-black-background.odt");
    CPPUNIT_ASSERT(pXTextDocument);

    SwView* pView = getSwDocShell()->GetView();
    uno::Reference<frame::XFrame> xFrame = pView->GetViewFrame().GetFrame().GetFrameInterface();
    uno::Sequence<beans::PropertyValue> aPropertyValues = comphelper::InitPropertySequence({
        { "NewTheme", uno::Any(u"Dark"_ustr) },
    });
    comphelper::dispatchCommand(u".uno:ChangeTheme"_ustr, xFrame, aPropertyValues);
    CPPUNIT_ASSERT_EQUAL("S;Dark"_ostr, pXTextDocument->getViewRenderState());

    uno::Sequence<css::beans::PropertyValue> aExportArgs{
        comphelper::makePropertyValue(u"SynchronMode"_ustr, true),
        comphelper::makePropertyValue(u"URL"_ustr, maTempFile.GetURL())
    };
    dispatchCommand(mxComponent, u".uno:ExportDirectToPDF"_ustr, aExportArgs);

    OUString aPDFText = getPdfTextAndAssertFillColor(maTempFile.GetURL(), COL_BLACK);
    CPPUNIT_ASSERT(aPDFText.indexOf(u"This is some usual text") >= 0);
    CPPUNIT_ASSERT(aPDFText.indexOf(u"This is a text box") >= 0);
}

// The checked-background setting keeps the document color light for export.
CPPUNIT_TEST_FIXTURE(SwTiledRenderingTest, testTdf172906CheckedBackgroundPDF)
{
    if (!vcl::pdf::PDFiumLibrary::get())
        return;

    const bool bOriginalWhiteBackground = ThemeColors::UseOnlyWhiteDocBackground();
    comphelper::ScopeGuard aRestore(
        [bOriginalWhiteBackground]
        { ThemeColors::SetUseOnlyWhiteDocBackground(bOriginalWhiteBackground); });
    ThemeColors::SetUseOnlyWhiteDocBackground(true);
    addDarkLightThemes(COL_BLACK, COL_WHITE);

    SwXTextDocument* pXTextDocument = createDoc("tdf173040-black-background.odt");
    CPPUNIT_ASSERT(pXTextDocument);

    SwView* pView = getSwDocShell()->GetView();
    uno::Reference<frame::XFrame> xFrame = pView->GetViewFrame().GetFrame().GetFrameInterface();
    uno::Sequence<beans::PropertyValue> aPropertyValues = comphelper::InitPropertySequence({
        { "NewTheme", uno::Any(u"Dark"_ustr) },
    });
    comphelper::dispatchCommand(u".uno:ChangeTheme"_ustr, xFrame, aPropertyValues);
    CPPUNIT_ASSERT_EQUAL("S;Dark"_ostr, pXTextDocument->getViewRenderState());

    uno::Sequence<css::beans::PropertyValue> aExportArgs{
        comphelper::makePropertyValue(u"SynchronMode"_ustr, true),
        comphelper::makePropertyValue(u"URL"_ustr, maTempFile.GetURL())
    };
    dispatchCommand(mxComponent, u".uno:ExportDirectToPDF"_ustr, aExportArgs);

    OUString aPDFText = getPdfTextAndAssertFillColor(maTempFile.GetURL(), COL_BLACK);
    CPPUNIT_ASSERT(aPDFText.indexOf(u"This is a text box") >= 0);
}

static OUString getPdfTextAndAssertTargetFillColor(const OUString& rURL,
                                                   std::u16string_view rTargetText,
                                                   const Color& rTargetColor,
                                                   const Color& rOtherColor)
{
    std::shared_ptr<vcl::pdf::PDFium> pPDFium = vcl::pdf::PDFiumLibrary::get();
    CPPUNIT_ASSERT(pPDFium);

    SvFileStream aPDFFile(rURL, StreamMode::READ);
    SvMemoryStream aMemory;
    aMemory.WriteStream(aPDFFile);
    std::unique_ptr<vcl::pdf::PDFiumDocument> pPdfDocument
        = pPDFium->openDocument(aMemory.GetData(), aMemory.GetSize(), OString());
    CPPUNIT_ASSERT(pPdfDocument);

    OUString aText;
    int nTextObjectCount = 0;
    bool bTargetFound = false;
    for (int nPage = 0; nPage < pPdfDocument->getPageCount(); ++nPage)
    {
        auto pPage = pPdfDocument->openPage(nPage);
        CPPUNIT_ASSERT(pPage);
        auto pTextPage = pPage->getTextPage();
        CPPUNIT_ASSERT(pTextPage);
        for (int nObject = 0; nObject < pPage->getObjectCount(); ++nObject)
        {
            auto pObject = pPage->getObject(nObject);
            if (pObject->getType() != vcl::pdf::PDFPageObjectType::Text)
                continue;

            ++nTextObjectCount;
            OUString aObjectText = pObject->getText(pTextPage);
            const bool bTarget = aObjectText.indexOf(rTargetText) >= 0;
            if (bTarget)
                bTargetFound = true;
            CPPUNIT_ASSERT_EQUAL(bTarget ? rTargetColor : rOtherColor, pObject->getFillColor());
            aText += aObjectText;
        }
    }
    CPPUNIT_ASSERT(nTextObjectCount > 0);
    CPPUNIT_ASSERT(bTargetFound);
    return aText;
}

static void assertPdfPageCornerColor(const OUString& rURL, const Color& rExpectedColor)
{
    std::shared_ptr<vcl::pdf::PDFium> pPDFium = vcl::pdf::PDFiumLibrary::get();
    CPPUNIT_ASSERT(pPDFium);

    SvFileStream aPDFFile(rURL, StreamMode::READ);
    SvMemoryStream aMemory;
    aMemory.WriteStream(aPDFFile);
    std::unique_ptr<vcl::pdf::PDFiumDocument> pPdfDocument
        = pPDFium->openDocument(aMemory.GetData(), aMemory.GetSize(), OString());
    CPPUNIT_ASSERT(pPdfDocument);
    auto pPage = pPdfDocument->openPage(0);
    CPPUNIT_ASSERT(pPage);

    int nWidth = static_cast<int>(pPage->getWidth());
    int nHeight = static_cast<int>(pPage->getHeight());
    auto pBitmap = pPDFium->createBitmap(nWidth, nHeight, 0);
    CPPUNIT_ASSERT(pBitmap);
    pBitmap->renderPageBitmap(pPdfDocument.get(), pPage.get(), 0, 0, nWidth, nHeight);
    Bitmap aBitmap = pBitmap->createBitmapFromBuffer();
    BitmapScopedReadAccess pReadAccess(aBitmap);
    CPPUNIT_ASSERT_EQUAL(rExpectedColor,
                         Color(pReadAccess->GetPixel(nHeight - 8, nWidth - 8)));
}

// A real dark Writer page-style fill remains the exported page background and
// keeps automatic textbox glyphs light (tdf#172906 and tdf#173040).
CPPUNIT_TEST_FIXTURE(SwTiledRenderingTest, testTdf172906BlackPageStyleTextBoxPDF)
{
    if (!vcl::pdf::PDFiumLibrary::get())
        return;

    const bool bOriginalWhiteBackground = ThemeColors::UseOnlyWhiteDocBackground();
    comphelper::ScopeGuard aRestore(
        [bOriginalWhiteBackground]
        { ThemeColors::SetUseOnlyWhiteDocBackground(bOriginalWhiteBackground); });
    ThemeColors::SetUseOnlyWhiteDocBackground(false);
    addDarkLightThemes(COL_BLACK, COL_WHITE);

    SwXTextDocument* pXTextDocument = createDoc("tdf173040-black-background.odt");
    CPPUNIT_ASSERT(pXTextDocument);

    SwView* pView = getSwDocShell()->GetView();
    uno::Reference<frame::XFrame> xFrame = pView->GetViewFrame().GetFrame().GetFrameInterface();
    uno::Sequence<beans::PropertyValue> aPropertyValues = comphelper::InitPropertySequence({
        { "NewTheme", uno::Any(u"Dark"_ustr) },
    });
    comphelper::dispatchCommand(u".uno:ChangeTheme"_ustr, xFrame, aPropertyValues);
    CPPUNIT_ASSERT_EQUAL("S;Dark"_ostr, pXTextDocument->getViewRenderState());

    uno::Reference<beans::XPropertySet> xPageStyle(
        getStyles(u"PageStyles"_ustr)->getByName(u"Standard"_ustr), uno::UNO_QUERY);
    xPageStyle->setPropertyValue(u"FillStyle"_ustr, uno::Any(drawing::FillStyle_SOLID));
    xPageStyle->setPropertyValue(u"FillColor"_ustr, uno::Any(sal_Int32(0)));
    xPageStyle->setPropertyValue(u"FillTransparence"_ustr, uno::Any(sal_Int16(0)));

    uno::Sequence<css::beans::PropertyValue> aExportArgs{
        comphelper::makePropertyValue(u"SynchronMode"_ustr, true),
        comphelper::makePropertyValue(u"URL"_ustr, maTempFile.GetURL())
    };
    dispatchCommand(mxComponent, u".uno:ExportDirectToPDF"_ustr, aExportArgs);

    assertPdfPageCornerColor(maTempFile.GetURL(), COL_BLACK);
    OUString aPDFText = getPdfTextAndAssertTargetFillColor(
        maTempFile.GetURL(), u"This is a text box", COL_WHITE, COL_WHITE);
    CPPUNIT_ASSERT(aPDFText.indexOf(u"This is some usual text") >= 0);
}

// Automatic text on a truly dark textbox fill must remain light in the PDF.
CPPUNIT_TEST_FIXTURE(SwTiledRenderingTest, testTdf173040DarkFillTextBoxPDF)
{
    if (!vcl::pdf::PDFiumLibrary::get())
        return;

    const bool bOriginalWhiteBackground = ThemeColors::UseOnlyWhiteDocBackground();
    comphelper::ScopeGuard aRestore(
        [bOriginalWhiteBackground]
        { ThemeColors::SetUseOnlyWhiteDocBackground(bOriginalWhiteBackground); });
    ThemeColors::SetUseOnlyWhiteDocBackground(false);
    addDarkLightThemes(COL_BLACK, COL_WHITE);

    SwXTextDocument* pXTextDocument = createDoc("tdf173040-black-background.odt");
    CPPUNIT_ASSERT(pXTextDocument);

    SwView* pView = getSwDocShell()->GetView();
    uno::Reference<frame::XFrame> xFrame = pView->GetViewFrame().GetFrame().GetFrameInterface();
    uno::Sequence<beans::PropertyValue> aPropertyValues = comphelper::InitPropertySequence({
        { "NewTheme", uno::Any(u"Dark"_ustr) },
    });
    comphelper::dispatchCommand(u".uno:ChangeTheme"_ustr, xFrame, aPropertyValues);

    uno::Reference<drawing::XDrawPageSupplier> xDrawPageSupplier(mxComponent, uno::UNO_QUERY);
    uno::Reference<drawing::XDrawPage> xDrawPage = xDrawPageSupplier->getDrawPage();
    CPPUNIT_ASSERT_EQUAL(sal_Int32(1), xDrawPage->getCount());
    uno::Reference<drawing::XShape> xShape(xDrawPage->getByIndex(0), uno::UNO_QUERY);
    uno::Reference<beans::XPropertySet> xShapeProperties = xShape;
    xShapeProperties->setPropertyValue(u"FillStyle"_ustr, uno::Any(drawing::FillStyle_SOLID));
    xShapeProperties->setPropertyValue(u"FillColor"_ustr, uno::Any(sal_Int32(0)));

    uno::Sequence<css::beans::PropertyValue> aExportArgs{
        comphelper::makePropertyValue(u"SynchronMode"_ustr, true),
        comphelper::makePropertyValue(u"URL"_ustr, maTempFile.GetURL())
    };
    dispatchCommand(mxComponent, u".uno:ExportDirectToPDF"_ustr, aExportArgs);

    OUString aPDFText = getPdfTextAndAssertTargetFillColor(
        maTempFile.GetURL(), u"This is a text box", COL_WHITE, COL_BLACK);
    CPPUNIT_ASSERT(aPDFText.indexOf(u"This is some usual text") >= 0);
}

// Toggle chart into dark mode and print as pdf. The automatic text
// color should render into pdf as blank and not as the white of
// the on-screen representation
CPPUNIT_TEST_FIXTURE(SwTiledRenderingTest, testPrintDarkModeChart)
{
    addDarkLightThemes(COL_BLACK, COL_WHITE);
    SwXTextDocument* pXTextDocument = createDoc("large-chart-labels.odt");
    CPPUNIT_ASSERT(pXTextDocument);

    SwView* pView = getSwDocShell()->GetView();
    uno::Reference<frame::XFrame> xFrame = pView->GetViewFrame().GetFrame().GetFrameInterface();
    cpo::uno::Sequence<beans::PropertyValue> aPropertyValues = comphelper::InitPropertySequence(
        {
            { u"NewTheme"_ustr, cpo::uno::Any(u"Dark"_ustr) },
        }
    );
    comphelper::dispatchCommand(u".uno:ChangeTheme"_ustr, xFrame, aPropertyValues);
    CPPUNIT_ASSERT_EQUAL("S;Dark"_ostr, pXTextDocument->getViewRenderState());

    cpo::uno::Sequence<css::beans::PropertyValue> args{
        comphelper::makePropertyValue(u"SynchronMode"_ustr, true),
        comphelper::makePropertyValue(u"URL"_ustr, maTempFile.GetURL())
    };
    dispatchCommand(mxComponent, u".uno:ExportDirectToPDF"_ustr, args);

    std::shared_ptr<vcl::pdf::PDFium> pPDFium = vcl::pdf::PDFiumLibrary::get();

    if (pPDFium)
    {
        SvFileStream aPDFFile(maTempFile.GetURL(), StreamMode::READ);
        SvMemoryStream aMemory;
        aMemory.WriteStream(aPDFFile);

        std::unique_ptr<vcl::pdf::PDFiumDocument> pPdfDocument
            = pPDFium->openDocument(aMemory.GetData(), aMemory.GetSize(), OString());
        CPPUNIT_ASSERT(pPdfDocument);
        CPPUNIT_ASSERT_EQUAL(1, pPdfDocument->getPageCount());

        auto pPage = pPdfDocument->openPage(0);
        CPPUNIT_ASSERT(pPage);

        int nPageObjectCount = pPage->getObjectCount();

        auto pTextPage = pPage->getTextPage();

        for (int i = 0; i < nPageObjectCount; ++i)
        {
            std::unique_ptr<vcl::pdf::PDFiumPageObject> pPageObject = pPage->getObject(i);
            // The text should all be black.
            if (pPageObject->getType() == vcl::pdf::PDFPageObjectType::Text)
                CPPUNIT_ASSERT_EQUAL(COL_BLACK, pPageObject->getFillColor());
        }
    }
}

CPPUNIT_TEST_FIXTURE(SwTiledRenderingTest, testTdf159626_yellowPatternFill)
{
    SwXTextDocument* pXTextDocument = createDoc("tdf159626_yellowPatternFill.docx");
    CPPUNIT_ASSERT(pXTextDocument);

    SwView* pView = getSwDocShell()->GetView();
    uno::Reference<frame::XFrame> xFrame = pView->GetViewFrame().GetFrame().GetFrameInterface();

    Bitmap aBitmap(getTile(pXTextDocument));
    Size aSize = aBitmap.GetSizePixel();

    int nPureYellowPixels = 0;
    int nEdgePlusGrayPlusAntialiasPixels = 0;
    BitmapScopedReadAccess pAccess(aBitmap);
    for (tools::Long x = 0; x < aSize.Width(); ++x)
    {
        for (tools::Long y = 0; y < aSize.Height(); ++y)
        {
            Color aActualColor(pAccess->GetPixel(y, x));
            if (aActualColor == COL_YELLOW)
                ++nPureYellowPixels;
            else
                ++nEdgePlusGrayPlusAntialiasPixels;
        }
    }
    // The page background pattern is 62 yellow/2 gray pixels - first pixel is gray(foreground)
    // Without the patch, the document was primarily gray.
    CPPUNIT_ASSERT(nPureYellowPixels > 0);
    CPPUNIT_ASSERT(nPureYellowPixels / 2 > nEdgePlusGrayPlusAntialiasPixels);
}

CPPUNIT_TEST_FIXTURE(SwTiledRenderingTest, testTdf159626_yellowPatternFillB)
{
    SwXTextDocument* pXTextDocument = createDoc("tdf159626_yellowPatternFillB.docx");
    CPPUNIT_ASSERT(pXTextDocument);

    SwView* pView = getSwDocShell()->GetView();
    uno::Reference<frame::XFrame> xFrame = pView->GetViewFrame().GetFrame().GetFrameInterface();

    Bitmap aBitmap(getTile(pXTextDocument));
    Size aSize = aBitmap.GetSizePixel();

    int nPureYellowPixels = 0;
    int nEdgePlusGrayPlusAntialiasPixels = 0;
    BitmapScopedReadAccess pAccess(aBitmap);
    for (tools::Long x = 0; x < aSize.Width(); ++x)
    {
        for (tools::Long y = 0; y < aSize.Height(); ++y)
        {
            Color aActualColor(pAccess->GetPixel(y, x));
            if (aActualColor == COL_YELLOW)
                ++nPureYellowPixels;
            else
                ++nEdgePlusGrayPlusAntialiasPixels;
        }
    }
    // The page background pattern is 62 yellow/2 gray pixels - first pixel is yellow(background)
    // LO already imported this correctly, as primarily yellow - ensure it stays that way.
    CPPUNIT_ASSERT(nPureYellowPixels > 0);
    CPPUNIT_ASSERT(nPureYellowPixels / 2 > nEdgePlusGrayPlusAntialiasPixels);
}

CPPUNIT_TEST_FIXTURE(SwTiledRenderingTest, testTdf159626_blackPatternFill)
{
    SwXTextDocument* pXTextDocument = createDoc("tdf159626_blackPatternFill.docx");

    SwView* pView = getSwDocShell()->GetView();
    uno::Reference<frame::XFrame> xFrame = pView->GetViewFrame().GetFrame().GetFrameInterface();

    Bitmap aBitmap(getTile(pXTextDocument));
    Size aSize = aBitmap.GetSizePixel();

    int nPureBlackPixels = 0;
    int nEdgePlusWhitePlusAntialiasPixels = 0;
    BitmapScopedReadAccess pAccess(aBitmap);
    for (tools::Long x = 0; x < aSize.Width(); ++x)
    {
        for (tools::Long y = 0; y < aSize.Height(); ++y)
        {
            Color aActualColor(pAccess->GetPixel(y, x));
            if (aActualColor == COL_BLACK)
                ++nPureBlackPixels;
            else
                ++nEdgePlusWhitePlusAntialiasPixels;
        }
    }
    // Both the foreground and background are defined as black, represented by a pattern with
    // 48 white/16 black pixels.
    // The document should be entirely black (except for text margin markings).
    CPPUNIT_ASSERT(nEdgePlusWhitePlusAntialiasPixels > 0);
    CPPUNIT_ASSERT(nPureBlackPixels / 10 > nEdgePlusWhitePlusAntialiasPixels);
}

CPPUNIT_TEST_FIXTURE(SwTiledRenderingTest, testFindAndReplaceInComments)
{
    SvtSearchOptions aSearchOpt;
    aSearchOpt.SetNotes(true);
    aSearchOpt.Commit();
    comphelper::ScopeGuard g([] {
            SvtSearchOptions aOpt;
            aOpt.SetNotes(false);
            aOpt.Commit();
            });

    SwXTextDocument* pXTextDocument = createDoc("findandreplaceincomments.odt");
    CPPUNIT_ASSERT(pXTextDocument);

    SwWrtShell* pWrtShell = pXTextDocument->GetDocShell()->GetWrtShell();
    Scheduler::ProcessEventsToIdle();
    setupCOKitViewCallback(pWrtShell->GetSfxViewShell());

    cpo::uno::Sequence<beans::PropertyValue> aPropertyValues(comphelper::InitPropertySequence({
        { u"SearchItem.SearchString"_ustr, cpo::uno::Any(u"test"_ustr) },
    }));
    comphelper::dispatchCommand(u".uno:ExecuteSearch"_ustr, aPropertyValues);
    Scheduler::ProcessEventsToIdle();

    // Without the accompanying fix in place, this test would have failed with:
    // - Expected greater than: 2000 (2108)
    // - Actual  : 1418
    CPPUNIT_ASSERT_GREATER(static_cast<tools::Long>(2000), m_aCursorRectangle.getY());
}

CPPUNIT_TEST_FIXTURE(SwTiledRenderingTest, testOverlaySelectionViewSwitch)
{
    // Load a document with 3 lines and create 2 views.
    createDoc("3lines.fodt");
    SwTestViewCallback aView1;
    int nView1 = KitHelper::getCurrentView();
    KitHelper::createView();
    SwTestViewCallback aView2;
    int nView2 = KitHelper::getCurrentView();

    // In view 1: make a multi-line selection (middle of line 1 through line 2
    // to middle of line 3), producing 3 selection rectangles.
    KitHelper::setView(nView1);
    SwWrtShell* pWrtShell = getSwDocShell()->GetWrtShell();
    // Move into the first line.
    pWrtShell->Right(SwCursorSkipMode::Chars, /*bSelect=*/false, 5, /*bBasicCall=*/false);
    // Select down through line 2 into line 3.
    pWrtShell->Down(/*bSelect=*/true, 2, /*bBasicCall=*/false);
    Scheduler::ProcessEventsToIdle();

    // Verify the selection is visible.
    CPPUNIT_ASSERT(!aView1.m_aOwnCursor.IsEmpty());

    // Switch to view 2 and back to view 1. This triggers the
    // ShellLoseFocus/ShellGetFocus cycle that destroys and recreates the
    // OverlaySelection.
    KitHelper::setView(nView2);
    KitHelper::setView(nView1);
    Scheduler::ProcessEventsToIdle();

    // The selection must still be present after the round-trip.
    SwShellCursor* pShellCursor = pWrtShell->getShellCursor(false);
    CPPUNIT_ASSERT(pShellCursor->HasMark());

    // Verify that the OverlaySelection::getBaseRange() override produces the
    // same result as computing from the full primitive sequence. The override
    // computes the bounding box directly from the input ranges; the base
    // class would build the full primitive sequence (including the expensive
    // solvePolygonOperationOr) and derive the range from that.
    const sdr::overlay::OverlaySelection* pOverlay = pShellCursor->GetCursorOverlay();
    CPPUNIT_ASSERT(pOverlay);
    CPPUNIT_ASSERT(!pOverlay->getRanges().empty());
    // Our fast override: computes range from the input rectangles.
    const basegfx::B2DRange aFastRange = pOverlay->getBaseRange();
    CPPUNIT_ASSERT(!aFastRange.isEmpty());
    // Build the full primitive sequence and derive range from that.
    const drawinglayer::primitive2d::Primitive2DContainer aSequence
        = pOverlay->getOverlayObjectPrimitive2DSequence();
    CPPUNIT_ASSERT(!aSequence.empty());
    SdrView* pSdrView = pWrtShell->GetDrawView();
    CPPUNIT_ASSERT(pSdrView);
    CPPUNIT_ASSERT(pSdrView->PaintWindowCount());
    SdrPaintWindow* pPaintWindow = pSdrView->GetPaintWindow(0);
    const rtl::Reference<sdr::overlay::OverlayManager>& xMgr
        = pPaintWindow->GetOverlayManager();
    CPPUNIT_ASSERT(xMgr.is());
    const basegfx::B2DRange aPrimitiveRange
        = aSequence.getB2DRange(xMgr->getCurrentViewInformation2D());
    CPPUNIT_ASSERT_EQUAL(aPrimitiveRange, aFastRange);
}

CPPUNIT_TEST_FIXTURE(SwTiledRenderingTest, testSetClientZoomWithoutView)
{
    SwXTextDocument* pXTextDocument = createDoc("dummy.fodt");
    SwDocShell* pDocShell = getSwDocShell();
    SwView* pView = pDocShell->GetView();
    CPPUNIT_ASSERT(pView);

    // As when the view the shell names is destroyed
    pDocShell->SetView(nullptr);
    comphelper::ScopeGuard aGuard([pDocShell, pView] { pDocShell->SetView(pView); });

    // Without the fix, this crashed
    pXTextDocument->setClientZoom(256, 256, 1920, 1920);
}

namespace
{
// Reads the "x, y, w, h" that opens a graphic selection payload.
tools::Rectangle lcl_getSelectionRectangle(std::string_view rSelection)
{
    sal_Int32 nIndex = 0;
    const tools::Long nX = o3tl::toInt32(o3tl::getToken(rSelection, 0, ',', nIndex));
    const tools::Long nY = o3tl::toInt32(o3tl::getToken(rSelection, 0, ',', nIndex));
    const tools::Long nWidth = o3tl::toInt32(o3tl::getToken(rSelection, 0, ',', nIndex));
    const tools::Long nHeight = o3tl::toInt32(o3tl::getToken(rSelection, 0, ',', nIndex));
    return tools::Rectangle(Point(nX, nY), Size(nWidth, nHeight));
}
}

CPPUNIT_TEST_FIXTURE(SwTiledRenderingTest, testSeveralImagesGraphicSelection)
{
    // With two images selected the graphic selection callback carries the rectangle around
    // both, and moving the selection moves that rectangle.
    createDoc("two-images.fodt");
    SwWrtShell* pWrtShell = getSwDocShell()->GetWrtShell();
    setupCOKitViewCallback(pWrtShell->GetSfxViewShell());
    SdrPage* pPage = pWrtShell->GetDoc()->getIDocumentDrawModelAccess().GetDrawModel()->GetPage(0);
    pWrtShell->SelectObj(Point(), 0, pPage->GetObj(0));
    pWrtShell->SelectObj(Point(), SW_ADD_SELECT, pPage->GetObj(1));
    Scheduler::ProcessEventsToIdle();

    std::vector<SwFlyFrame*> aFlyFrames = pWrtShell->GetSelectedFlyFrames();
    CPPUNIT_ASSERT_EQUAL(static_cast<size_t>(2), aFlyFrames.size());
    tools::Rectangle aUnion(aFlyFrames[0]->getFrameArea().SVRect());
    aUnion.Union(aFlyFrames[1]->getFrameArea().SVRect());

    CPPUNIT_ASSERT(!m_ShapeSelection.isEmpty());
    tools::Rectangle aSelection = lcl_getSelectionRectangle(m_ShapeSelection);
    CPPUNIT_ASSERT_EQUAL(aUnion.Left(), aSelection.Left());
    CPPUNIT_ASSERT_EQUAL(aUnion.Top(), aSelection.Top());
    // The payload width and height may be one twip off the frame areas.
    CPPUNIT_ASSERT_DOUBLES_EQUAL(aUnion.GetWidth(), aSelection.GetWidth(), 1);
    CPPUNIT_ASSERT_DOUBLES_EQUAL(aUnion.GetHeight(), aSelection.GetHeight(), 1);

    // The frame shell handles the transform command. The view switches to it on a timer
    // after a selection change, so do that switch here.
    pWrtShell->GetView().SelectShell();
    const tools::Long nDeltaX = 500;
    const tools::Long nDeltaY = 300;
    dispatchCommand(mxComponent, u".uno:TransformDialog"_ustr,
                    comphelper::InitPropertySequence(
                        { { u"TransformPosX"_ustr, cpo::uno::Any(sal_Int32(aSelection.Left() + nDeltaX)) },
                          { u"TransformPosY"_ustr, cpo::uno::Any(sal_Int32(aSelection.Top() + nDeltaY)) } }));
    Scheduler::ProcessEventsToIdle();

    tools::Rectangle aMovedSelection = lcl_getSelectionRectangle(m_ShapeSelection);
    CPPUNIT_ASSERT_EQUAL(aSelection.Left() + nDeltaX, aMovedSelection.Left());
    CPPUNIT_ASSERT_EQUAL(aSelection.Top() + nDeltaY, aMovedSelection.Top());
    CPPUNIT_ASSERT_EQUAL(aSelection.GetWidth(), aMovedSelection.GetWidth());
    CPPUNIT_ASSERT_EQUAL(aSelection.GetHeight(), aMovedSelection.GetHeight());
}

namespace
{
// Clicks at a point in the document the way the browser does, with the given modifier keys.
void lcl_click(SwXTextDocument& rDocument, const Point& rPoint, int nModifier)
{
    rDocument.postMouseEvent(COKitMouseEventType::BUTTONDOWN, rPoint.getX(), rPoint.getY(), 1,
                             MOUSE_LEFT, nModifier);
    rDocument.postMouseEvent(COKitMouseEventType::BUTTONUP, rPoint.getX(), rPoint.getY(), 1,
                             MOUSE_LEFT, nModifier);
    Scheduler::ProcessEventsToIdle();
}
}

CPPUNIT_TEST_FIXTURE(SwTiledRenderingTest, testSelectImagesAgainAfterUndoOfDeletion)
{
    // After two selected images are deleted and the deletion is undone, each image can be
    // selected again with a click, and the second one can join with a shift-click.
    SwXTextDocument* pXTextDocument = createDoc("two-images.fodt");
    SwWrtShell* pWrtShell = getSwDocShell()->GetWrtShell();
    setupCOKitViewCallback(pWrtShell->GetSfxViewShell());
    SdrPage* pPage = pWrtShell->GetDoc()->getIDocumentDrawModelAccess().GetDrawModel()->GetPage(0);
    const Point aFirstCenter(pPage->GetObj(0)->GetSnapRect().Center());
    const Point aSecondCenter(pPage->GetObj(1)->GetSnapRect().Center());

    lcl_click(*pXTextDocument, aFirstCenter, 0);
    lcl_click(*pXTextDocument, aSecondCenter, KEY_SHIFT);
    CPPUNIT_ASSERT_EQUAL(static_cast<size_t>(2), pWrtShell->GetSelectedFlyFrames().size());

    dispatchCommand(mxComponent, u".uno:Delete"_ustr, {});
    CPPUNIT_ASSERT_EQUAL(static_cast<size_t>(0), pPage->GetObjCount());

    dispatchCommand(mxComponent, u".uno:Undo"_ustr, {});
    Scheduler::ProcessEventsToIdle();
    CPPUNIT_ASSERT_EQUAL(static_cast<size_t>(2), pPage->GetObjCount());

    // The image that the undo did not select on its own.
    m_ShapeSelection.clear();
    lcl_click(*pXTextDocument, aSecondCenter, 0);
    std::vector<SwFlyFrame*> aFlyFrames = pWrtShell->GetSelectedFlyFrames();
    CPPUNIT_ASSERT_EQUAL(static_cast<size_t>(1), aFlyFrames.size());
    CPPUNIT_ASSERT(aFlyFrames[0]->getFrameArea().Contains(aSecondCenter));
    CPPUNIT_ASSERT(!m_ShapeSelection.isEmpty());
    CPPUNIT_ASSERT(m_ShapeSelection != "EMPTY");

    lcl_click(*pXTextDocument, aFirstCenter, 0);
    aFlyFrames = pWrtShell->GetSelectedFlyFrames();
    CPPUNIT_ASSERT_EQUAL(static_cast<size_t>(1), aFlyFrames.size());
    CPPUNIT_ASSERT(aFlyFrames[0]->getFrameArea().Contains(aFirstCenter));

    lcl_click(*pXTextDocument, aSecondCenter, KEY_SHIFT);
    CPPUNIT_ASSERT_EQUAL(static_cast<size_t>(2), pWrtShell->GetSelectedFlyFrames().size());
}

CPPUNIT_TEST_FIXTURE(SwTiledRenderingTest, testResizeSeveralImagesIsOneUndoStep)
{
    // Dragging a handle of a selection of two images resizes both as one undo step, and that
    // step brings both images back.
    createDoc("two-images.fodt");
    SwWrtShell* pWrtShell = getSwDocShell()->GetWrtShell();
    setupCOKitViewCallback(pWrtShell->GetSfxViewShell());
    SdrPage* pPage = pWrtShell->GetDoc()->getIDocumentDrawModelAccess().GetDrawModel()->GetPage(0);
    pWrtShell->SelectObj(Point(), 0, pPage->GetObj(0));
    pWrtShell->SelectObj(Point(), SW_ADD_SELECT, pPage->GetObj(1));
    Scheduler::ProcessEventsToIdle();
    std::vector<SwFlyFrame*> aFlyFrames = pWrtShell->GetSelectedFlyFrames();
    CPPUNIT_ASSERT_EQUAL(static_cast<size_t>(2), aFlyFrames.size());
    const SwRect aOldFirst(aFlyFrames[0]->getFrameArea());
    const SwRect aOldSecond(aFlyFrames[1]->getFrameArea());
    sw::UndoManager& rUndoManager = pWrtShell->GetDoc()->GetUndoManager();
    CPPUNIT_ASSERT_EQUAL(static_cast<size_t>(0), rUndoManager.GetUndoActionCount());

    // Drag the upper left handle of the selection up and to the left, the way the browser
    // sends a handle drag.
    CPPUNIT_ASSERT(!m_ShapeSelection.isEmpty());
    sal_Int32 nHandle, nX, nY;
    lcl_extractHandleParameters(m_ShapeSelection, nHandle, nX, nY);
    comphelper::dispatchCommand(u".uno:MoveShapeHandle"_ustr,
                                comphelper::InitPropertySequence(
                                    { { u"HandleNum"_ustr, cpo::uno::Any(nHandle) },
                                      { u"NewPosX"_ustr, cpo::uno::Any(nX - 500) },
                                      { u"NewPosY"_ustr, cpo::uno::Any(nY - 500) } }));
    Scheduler::ProcessEventsToIdle();

    aFlyFrames = pWrtShell->GetSelectedFlyFrames();
    CPPUNIT_ASSERT_EQUAL(static_cast<size_t>(2), aFlyFrames.size());
    CPPUNIT_ASSERT(aFlyFrames[0]->getFrameArea().Width() > aOldFirst.Width());
    CPPUNIT_ASSERT(aFlyFrames[1]->getFrameArea().Width() > aOldSecond.Width());
    CPPUNIT_ASSERT_EQUAL(static_cast<size_t>(1), rUndoManager.GetUndoActionCount());

    pWrtShell->Undo();
    aFlyFrames = pWrtShell->GetSelectedFlyFrames();
    CPPUNIT_ASSERT_EQUAL(static_cast<size_t>(2), aFlyFrames.size());
    CPPUNIT_ASSERT_EQUAL(aOldFirst.Width(), aFlyFrames[0]->getFrameArea().Width());
    CPPUNIT_ASSERT_EQUAL(aOldSecond.Width(), aFlyFrames[1]->getFrameArea().Width());
    CPPUNIT_ASSERT_EQUAL(aOldFirst.Left(), aFlyFrames[0]->getFrameArea().Left());
    CPPUNIT_ASSERT_EQUAL(static_cast<size_t>(0), rUndoManager.GetUndoActionCount());
}

CPPUNIT_TEST_FIXTURE(SwTiledRenderingTest, testShapeHandlePreviewKeepsTheImagesWhereTheyAre)
{
    // A preview request sends back an outline for each selected image and does not move the
    // images. The user can then see the drag while the mouse button is still down.
    createDoc("two-images.fodt");
    SwWrtShell* pWrtShell = getSwDocShell()->GetWrtShell();
    setupCOKitViewCallback(pWrtShell->GetSfxViewShell());
    SdrPage* pPage = pWrtShell->GetDoc()->getIDocumentDrawModelAccess().GetDrawModel()->GetPage(0);
    pWrtShell->SelectObj(Point(), 0, pPage->GetObj(0));
    pWrtShell->SelectObj(Point(), SW_ADD_SELECT, pPage->GetObj(1));
    Scheduler::ProcessEventsToIdle();
    std::vector<SwFlyFrame*> aFlyFrames = pWrtShell->GetSelectedFlyFrames();
    CPPUNIT_ASSERT_EQUAL(static_cast<size_t>(2), aFlyFrames.size());
    const SwRect aOldFirst(aFlyFrames[0]->getFrameArea());
    const SwRect aOldSecond(aFlyFrames[1]->getFrameArea());
    sw::UndoManager& rUndoManager = pWrtShell->GetDoc()->GetUndoManager();

    CPPUNIT_ASSERT(!m_ShapeSelection.isEmpty());
    sal_Int32 nHandle, nX, nY;
    lcl_extractHandleParameters(m_ShapeSelection, nHandle, nX, nY);
    comphelper::dispatchCommand(u".uno:MoveShapeHandle"_ustr,
                                comphelper::InitPropertySequence(
                                    { { u"HandleNum"_ustr, cpo::uno::Any(nHandle) },
                                      { u"NewPosX"_ustr, cpo::uno::Any(nX - 500) },
                                      { u"NewPosY"_ustr, cpo::uno::Any(nY - 500) },
                                      { u"Preview"_ustr, cpo::uno::Any(true) } }));
    Scheduler::ProcessEventsToIdle();

    // One outline for each selected image.
    CPPUNIT_ASSERT(!m_ShapeDragPreview.isEmpty());
    std::stringstream aStream{ std::string(m_ShapeDragPreview) };
    boost::property_tree::ptree aTree;
    boost::property_tree::read_json(aStream, aTree);
    CPPUNIT_ASSERT_EQUAL(static_cast<size_t>(2), aTree.get_child("polygons").size());

    // Both images keep the size they had and there is nothing to undo.
    aFlyFrames = pWrtShell->GetSelectedFlyFrames();
    CPPUNIT_ASSERT_EQUAL(static_cast<size_t>(2), aFlyFrames.size());
    CPPUNIT_ASSERT_EQUAL(aOldFirst.Width(), aFlyFrames[0]->getFrameArea().Width());
    CPPUNIT_ASSERT_EQUAL(aOldFirst.Height(), aFlyFrames[0]->getFrameArea().Height());
    CPPUNIT_ASSERT_EQUAL(aOldSecond.Width(), aFlyFrames[1]->getFrameArea().Width());
    CPPUNIT_ASSERT_EQUAL(aOldSecond.Height(), aFlyFrames[1]->getFrameArea().Height());
    CPPUNIT_ASSERT_EQUAL(static_cast<size_t>(0), rUndoManager.GetUndoActionCount());
}

CPPUNIT_TEST_FIXTURE(SwTiledRenderingTest, testUndoOfATurnKeepsEveryShapeSelected)
{
    // Turning several shapes at once is one undo step, and undoing it leaves every one of them
    // selected, so the handles stay where the user reaches for them.
    createDoc("two-shapes.fodt");
    SwWrtShell* pWrtShell = getSwDocShell()->GetWrtShell();
    SdrPage* pPage = pWrtShell->GetDoc()->getIDocumentDrawModelAccess().GetDrawModel()->GetPage(0);
    pWrtShell->SelectObj(Point(), 0, pPage->GetObj(0));
    pWrtShell->SelectObj(Point(), SW_ADD_SELECT, pPage->GetObj(1));
    Scheduler::ProcessEventsToIdle();

    SdrView* pView = pWrtShell->GetDrawView();
    CPPUNIT_ASSERT_EQUAL(static_cast<size_t>(2), pView->GetMarkedObjectList().GetMarkCount());

    // Every object of the selection carries a rotate handle above its middle.
    const SdrHdlList& rHandleList = pView->GetHdlList();
    sal_Int32 nRotateHandle = -1;
    const SdrHdl* pRotateHandle = nullptr;
    for (size_t nHandle = 0; nHandle < rHandleList.GetHdlCount(); ++nHandle)
    {
        if (rHandleList.GetHdl(nHandle)->GetKind() == SdrHdlKind::Rotate)
        {
            nRotateHandle = static_cast<sal_Int32>(nHandle);
            pRotateHandle = rHandleList.GetHdl(nHandle);
            break;
        }
    }
    CPPUNIT_ASSERT(pRotateHandle);

    // Take the handle to the right of the middle of its own object, which is a quarter turn.
    const SdrObject* pTurnedObject = pRotateHandle->GetObj();
    const Point aCentre(pTurnedObject->GetSnapRect().Center());
    const tools::Long nRadius = aCentre.Y() - pRotateHandle->GetPos().Y();
    comphelper::dispatchCommand(
        u".uno:MoveShapeHandle"_ustr,
        comphelper::InitPropertySequence(
            { { u"HandleNum"_ustr, cpo::uno::Any(nRotateHandle) },
              { u"NewPosX"_ustr, cpo::uno::Any(static_cast<sal_Int32>(aCentre.X() + nRadius)) },
              { u"NewPosY"_ustr, cpo::uno::Any(static_cast<sal_Int32>(aCentre.Y())) } }));
    Scheduler::ProcessEventsToIdle();
    CPPUNIT_ASSERT(pTurnedObject->GetRotateAngle() != 0_deg100);

    comphelper::dispatchCommand(u".uno:Undo"_ustr, {});
    Scheduler::ProcessEventsToIdle();

    // Without the fix the undo left one shape selected and dropped the other, so this failed
    // with:
    // - Expected: 2
    // - Actual  : 1
    CPPUNIT_ASSERT_EQUAL(static_cast<size_t>(2), pView->GetMarkedObjectList().GetMarkCount());
    CPPUNIT_ASSERT_EQUAL(sal_Int32(0), pTurnedObject->GetRotateAngle().get());
}

CPPUNIT_PLUGIN_IMPLEMENT();

/* vim:set shiftwidth=4 softtabstop=4 expandtab: */
