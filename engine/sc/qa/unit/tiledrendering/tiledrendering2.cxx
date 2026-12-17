/* -*- Mode: C++; tab-width: 4; indent-tabs-mode: nil; c-basic-offset: 4 -*- */
/*
 * This file is part of the Collabora Office project.
 *
 * This Source Code Form is subject to the terms of the Mozilla Public
 * License, v. 2.0. If a copy of the MPL was not distributed with this
 * file, You can obtain one at http://mozilla.org/MPL/2.0/.
 */

#include <sctiledrenderingtest.hxx>

#include <algorithm>
#include <sstream>
#include <tuple>
#include <utility>

#include <com/sun/star/awt/Key.hpp>
#include <com/sun/star/datatransfer/XTransferable2.hpp>
#include <com/sun/star/document/UpdateDocMode.hpp>

#include <comphelper/propertyvalue.hxx>
#include <comphelper/propertysequence.hxx>
#include <comphelper/kit.hxx>
#include <comphelper/servicehelper.hxx>
#include <sfx2/kit/helper.hxx>
#include <sfx2/kit/ParsedCommand.hxx>
#include <sfx2/kit/unocommandlist.hxx>
#include <tools/json_writer.hxx>
#include <vcl/ITiledRenderable.hxx>
#include <boost/property_tree/json_parser.hpp>
#include <vcl/BitmapReadAccess.hxx>
#include <vcl/filter/PDFiumLibrary.hxx>
#include <tools/stream.hxx>
#include <vcl/scheduler.hxx>
#include <COKit/COKit.hxx>

#include <sctestviewcallback.hxx>
#include <attrib.hxx>
#include <conditio.hxx>
#include <docfunc.hxx>
#include <docsh.hxx>
#include <document.hxx>
#include <Sparkline.hxx>
#include <SparklineGroup.hxx>
#include <docuno.hxx>
#include <globstr.hrc>
#include <sc.hrc>
#include <scmod.hxx>
#include <scresid.hxx>
#include <tabprotection.hxx>
#include <sfx2/bindings.hxx>
#include <sfx2/dispatch.hxx>
#include <sfx2/linkmgr.hxx>
#include <sfx2/viewfrm.hxx>
#include <svx/hlnkitem.hxx>
#include <tabvwsh.hxx>
#include <viewdata.hxx>
#include <markdata.hxx>
#include <postit.hxx>
#include <editeng/editobj.hxx>
#include <editeng/editview.hxx>
#include <comphelper/scopeguard.hxx>
#include <editeng/editeng.hxx>
#include <editeng/eeitem.hxx>
#include <svl/itemset.hxx>
#include <svl/srchitem.hxx>
#include <svx/svdpage.hxx>
#include <editeng/outliner.hxx>
#include <basegfx/polygon/b2dpolypolygon.hxx>
#include <svx/sdtagitm.hxx>
#include <svx/svddef.hxx>
#include <svx/svdmark.hxx>
#include <svx/svdopath.hxx>
#include <svx/svdorect.hxx>
#include <svx/svdview.hxx>
#include <svx/svdoutl.hxx>
#include <svx/xfillit0.hxx>
#include <svx/xflclit.hxx>
#include <svtools/colorcfg.hxx>
#include <svtools/stringtransfer.hxx>
#include <drwlayer.hxx>
#include <editeng/flditem.hxx>
#include <editeng/fhgtitem.hxx>
#include <global.hxx>
#include <scitems.hxx>
#include <o3tl/unit_conversion.hxx>
#include <vcl/virdev.hxx>
#include <svx/svdpage.hxx>
#include <svx/svdobj.hxx>
#include <drwlayer.hxx>
#include <drawview.hxx>

using namespace com::sun::star;
using namespace ::cpo;

CPPUNIT_TEST_FIXTURE(ScTiledRenderingTest, testSidebarLocale)
{
    ScModelObj* pModelObj = createDoc("chart.ods");
    int nView1 = KitHelper::getCurrentView();
    ScTestViewCallback aView1;
    SfxViewShell* pView1 = SfxViewShell::Current();
    pView1->SetKitLocale(u"en-US"_ustr);
    KitHelper::createView();
    ScTestViewCallback aView2;
    SfxViewShell* pView2 = SfxViewShell::Current();
    pView2->SetKitLocale(u"de-DE"_ustr);
    TestKitCallbackWrapper::InitializeSidebar();
    Scheduler::ProcessEventsToIdle();
    aView2.m_aStateChanges.clear();

    pModelObj->postMouseEvent(COKitMouseEventType::BUTTONDOWN, /*x=*/1, /*y=*/1, /*count=*/2,
                              /*buttons=*/1, /*modifier=*/0);
    pModelObj->postMouseEvent(COKitMouseEventType::BUTTONUP, /*x=*/1, /*y=*/1, /*count=*/2,
                              /*buttons=*/1, /*modifier=*/0);
    KitHelper::setView(nView1);
    Scheduler::ProcessEventsToIdle();

    auto it = aView2.m_aStateChanges.find(".uno:SidebarDeck.PropertyDeck");
    CPPUNIT_ASSERT(it != aView2.m_aStateChanges.end());
    std::string aLocale = it->second.get<std::string>("locale");
    CPPUNIT_ASSERT_EQUAL(std::string("de-DE"), aLocale);
}

CPPUNIT_TEST_FIXTURE(ScTiledRenderingTest, testCopyMultiSelection)
{
    // Given a document with A1 and A3 as selected cells:
    ScModelObj* pModelObj = createDoc("multi-selection.ods");
    ScTestViewCallback aView1;
    // Get the center of A3:
    cpo::uno::Sequence<beans::PropertyValue> aPropertyValues = {
        comphelper::makePropertyValue(u"ToPoint"_ustr, u"$A$3"_ustr),
    };
    dispatchCommand(mxComponent, u".uno:GoToCell"_ustr, aPropertyValues);
    Point aPoint = aView1.m_aCellCursorBounds.Center();
    // Go to A1:
    aPropertyValues = {
        comphelper::makePropertyValue(u"ToPoint"_ustr, u"$A$1"_ustr),
    };
    dispatchCommand(mxComponent, u".uno:GoToCell"_ustr, aPropertyValues);
    // Ctrl-click on A3:
    int nCtrl = KEY_MOD1;
    pModelObj->postMouseEvent(COKitMouseEventType::BUTTONDOWN, aPoint.getX(), aPoint.getY(), 1,
                              MOUSE_LEFT, nCtrl);

    // When getting the selection:
    uno::Reference<datatransfer::XTransferable> xTransferable = pModelObj->getSelection();

    // Make sure we get A1+A3 instead of an error:
    CPPUNIT_ASSERT(xTransferable.is());

    // Also make sure that just 2 cells is classified as a simple selection:
    uno::Reference<datatransfer::XTransferable2> xTransferable2(xTransferable, uno::UNO_QUERY);
    CPPUNIT_ASSERT(xTransferable2.is());
    // Without the fix, the text selection was complex.
    CPPUNIT_ASSERT(!xTransferable2->isComplex());
}

CPPUNIT_TEST_FIXTURE(ScTiledRenderingTest, testCursorJumpOnFailedSearch)
{
    createDoc("empty.ods");
    ScTestViewCallback aView;

    // Go to lower cell
    cpo::uno::Sequence<beans::PropertyValue> aPropertyValues = {
        comphelper::makePropertyValue(u"ToPoint"_ustr, u"$C$3"_ustr),
    };
    dispatchCommand(mxComponent, u".uno:GoToCell"_ustr, aPropertyValues);

    tools::Rectangle aInitialCursor = aView.m_aCellCursorBounds;

    // Search for a non-existing string using the start point parameters
    aPropertyValues = comphelper::InitPropertySequence(
        { { u"SearchItem.SearchString"_ustr, cpo::uno::Any(u"No-existing"_ustr) },
          { u"SearchItem.Backward"_ustr, cpo::uno::Any(false) },
          { u"SearchItem.SearchStartPointX"_ustr, cpo::uno::Any(static_cast<sal_Int32>(100)) },
          { u"SearchItem.SearchStartPointY"_ustr, cpo::uno::Any(static_cast<sal_Int32>(100)) } });
    dispatchCommand(mxComponent, u".uno:ExecuteSearch"_ustr, aPropertyValues);

    tools::Rectangle aFinalCursor = aView.m_aCellCursorBounds;

    // Without the fix, the cursor jumps even when no match is found
    CPPUNIT_ASSERT_EQUAL(aInitialCursor, aFinalCursor);
}

CPPUNIT_TEST_FIXTURE(ScTiledRenderingTest, testReplaceAllInCommentsNotifiesViews)
{
    // Replace All with comments as the search scope changes the note text, and the view learns
    // about the new text through the comment callback.
    ScModelObj* pModelObj = createDoc("empty.ods");
    ScDocument* pDoc = pModelObj->GetDocument();
    ScTestViewCallback aView;

    ScTabViewShell* pTabViewShell = dynamic_cast<ScTabViewShell*>(SfxViewShell::Current());
    CPPUNIT_ASSERT(pTabViewShell);
    pTabViewShell->SetCursor(1, 1);
    dispatchCommand(mxComponent, u".uno:InsertAnnotation"_ustr,
                    comphelper::InitPropertySequence(
                        { { u"Text"_ustr, cpo::uno::Any(u"hello world"_ustr) } }));
    CPPUNIT_ASSERT_EQUAL(std::string("Add"),
                         aView.m_aCommentCallbackResult.get<std::string>("action"));
    const std::string aCommentId = aView.m_aCommentCallbackResult.get<std::string>("id");

    // A threaded comment carries its root text separately from the caption; the callback and
    // the file export read that copy, so it has to follow the replacement as well.
    ScPostIt* pNote = pDoc->GetNote(ScAddress(1, 1, 0));
    CPPUNIT_ASSERT(pNote);
    auto pThreaded = std::make_unique<ScThreadedCommentData>();
    pThreaded->maRoot.maText = u"hello world"_ustr;
    pNote->SetThreadedCommentData(std::move(pThreaded));

    // Replace All covers the whole sheet, so the cursor cell does not matter.
    pTabViewShell->SetCursor(5, 5);
    dispatchCommand(
        mxComponent, u".uno:ExecuteSearch"_ustr,
        comphelper::InitPropertySequence(
            { { u"SearchItem.SearchString"_ustr, cpo::uno::Any(u"hello"_ustr) },
              { u"SearchItem.ReplaceString"_ustr, cpo::uno::Any(u"hi"_ustr) },
              { u"SearchItem.Command"_ustr,
                cpo::uno::Any(static_cast<sal_Int32>(SvxSearchCmd::REPLACE_ALL)) },
              { u"SearchItem.CellType"_ustr,
                cpo::uno::Any(static_cast<sal_Int32>(SvxSearchCellType::NOTE)) } }));

    CPPUNIT_ASSERT_EQUAL(u"hi world"_ustr, pNote->GetText());
    CPPUNIT_ASSERT_EQUAL(u"hi world"_ustr, pNote->GetThreadedCommentData()->maRoot.maText);
    CPPUNIT_ASSERT_EQUAL(std::string("Modify"),
                         aView.m_aCommentCallbackResult.get<std::string>("action"));
    CPPUNIT_ASSERT_EQUAL(aCommentId, aView.m_aCommentCallbackResult.get<std::string>("id"));
    CPPUNIT_ASSERT_EQUAL(std::string("hi world"),
                         aView.m_aCommentCallbackResult.get<std::string>("text"));
}

CPPUNIT_TEST_FIXTURE(ScTiledRenderingTest, testReplaceAllInThreadedCommentChangesRootOnly)
{
    // Replace All in a threaded comment changes the text of the root entry, which is the text the
    // view shows, and leaves the replies alone. The caption here holds the whole thread as one
    // text, as an XLSX import gives it, and a match in the reply part of it is not replaced.
    ScModelObj* pModelObj = createDoc("empty.ods");
    ScDocument* pDoc = pModelObj->GetDocument();

    ScTabViewShell* pTabViewShell = dynamic_cast<ScTabViewShell*>(SfxViewShell::Current());
    CPPUNIT_ASSERT(pTabViewShell);
    pTabViewShell->SetCursor(1, 1);
    dispatchCommand(mxComponent, u".uno:InsertAnnotation"_ustr,
                    comphelper::InitPropertySequence(
                        { { u"Text"_ustr,
                            cpo::uno::Any(u"[Threaded comment]\n\nComment:\n    hello world\n"
                                          "Reply:\n    hello again"_ustr) } }));

    ScPostIt* pNote = pDoc->GetNote(ScAddress(1, 1, 0));
    CPPUNIT_ASSERT(pNote);
    auto pThreaded = std::make_unique<ScThreadedCommentData>();
    pThreaded->maRoot.maText = u"hello world"_ustr;
    ScThreadedCommentEntry aReply;
    aReply.maText = u"hello again"_ustr;
    pThreaded->maReplies.push_back(aReply);
    pNote->SetThreadedCommentData(std::move(pThreaded));

    pTabViewShell->SetCursor(5, 5);
    dispatchCommand(
        mxComponent, u".uno:ExecuteSearch"_ustr,
        comphelper::InitPropertySequence(
            { { u"SearchItem.SearchString"_ustr, cpo::uno::Any(u"hello"_ustr) },
              { u"SearchItem.ReplaceString"_ustr, cpo::uno::Any(u"hi"_ustr) },
              { u"SearchItem.Command"_ustr,
                cpo::uno::Any(static_cast<sal_Int32>(SvxSearchCmd::REPLACE_ALL)) },
              { u"SearchItem.CellType"_ustr,
                cpo::uno::Any(static_cast<sal_Int32>(SvxSearchCellType::NOTE)) } }));

    const ScThreadedCommentData* pData = pNote->GetThreadedCommentData();
    CPPUNIT_ASSERT(pData);
    CPPUNIT_ASSERT_EQUAL(u"hi world"_ustr, pData->maRoot.maText);
    CPPUNIT_ASSERT_EQUAL(u"hi world"_ustr, pNote->GetText());
    CPPUNIT_ASSERT_EQUAL(size_t(1), pData->maReplies.size());
    CPPUNIT_ASSERT_EQUAL(u"hello again"_ustr, pData->maReplies[0].maText);
}

CPPUNIT_TEST_FIXTURE(ScTiledRenderingTest, testReplaceInCommentAndUndoNotifyViews)
{
    // Replace with comments as the search scope changes the text of the comment at the cursor,
    // and Undo gives the old text back. The view learns each text through the comment callback.
    ScModelObj* pModelObj = createDoc("empty.ods");
    ScDocument* pDoc = pModelObj->GetDocument();
    ScTestViewCallback aView;

    ScTabViewShell* pTabViewShell = dynamic_cast<ScTabViewShell*>(SfxViewShell::Current());
    CPPUNIT_ASSERT(pTabViewShell);
    pTabViewShell->SetCursor(1, 1);
    dispatchCommand(mxComponent, u".uno:InsertAnnotation"_ustr,
                    comphelper::InitPropertySequence(
                        { { u"Text"_ustr, cpo::uno::Any(u"hello world"_ustr) } }));
    const std::string aCommentId = aView.m_aCommentCallbackResult.get<std::string>("id");

    // Replace starts the search at the cursor cell, so it changes the comment there.
    dispatchCommand(
        mxComponent, u".uno:ExecuteSearch"_ustr,
        comphelper::InitPropertySequence(
            { { u"SearchItem.SearchString"_ustr, cpo::uno::Any(u"hello"_ustr) },
              { u"SearchItem.ReplaceString"_ustr, cpo::uno::Any(u"hi"_ustr) },
              { u"SearchItem.Command"_ustr,
                cpo::uno::Any(static_cast<sal_Int32>(SvxSearchCmd::REPLACE)) },
              { u"SearchItem.CellType"_ustr,
                cpo::uno::Any(static_cast<sal_Int32>(SvxSearchCellType::NOTE)) } }));

    ScPostIt* pNote = pDoc->GetNote(ScAddress(1, 1, 0));
    CPPUNIT_ASSERT(pNote);
    CPPUNIT_ASSERT_EQUAL(u"hi world"_ustr, pNote->GetText());
    CPPUNIT_ASSERT_EQUAL(std::string("Modify"),
                         aView.m_aCommentCallbackResult.get<std::string>("action"));
    CPPUNIT_ASSERT_EQUAL(aCommentId, aView.m_aCommentCallbackResult.get<std::string>("id"));
    CPPUNIT_ASSERT_EQUAL(std::string("hi world"),
                         aView.m_aCommentCallbackResult.get<std::string>("text"));

    dispatchCommand(mxComponent, u".uno:Undo"_ustr, {});

    CPPUNIT_ASSERT_EQUAL(u"hello world"_ustr, pNote->GetText());
    CPPUNIT_ASSERT_EQUAL(std::string("Modify"),
                         aView.m_aCommentCallbackResult.get<std::string>("action"));
    CPPUNIT_ASSERT_EQUAL(aCommentId, aView.m_aCommentCallbackResult.get<std::string>("id"));
    CPPUNIT_ASSERT_EQUAL(std::string("hello world"),
                         aView.m_aCommentCallbackResult.get<std::string>("text"));
}

CPPUNIT_TEST_FIXTURE(ScTiledRenderingTest, testLocaleFormulaSeparator)
{
    ScModelObj* pModelObj = createDoc("empty.ods");
    ScTabViewShell* pView = dynamic_cast<ScTabViewShell*>(SfxViewShell::Current());
    ScDocument* pDoc = pModelObj->GetDocument();

    ScAddress addr(2, 0, 0);
    typeCharsInCell("=subtotal(9,A1:A8", addr.Col(), addr.Row(), pView, pModelObj, false, true);
    // Without the fix it would fail with
    // - Expected: 0
    // - Actual  : Err:508
    CPPUNIT_ASSERT_EQUAL(u"0"_ustr, pDoc->GetString(addr));
}

CPPUNIT_TEST_FIXTURE(ScTiledRenderingTest, testDecimalSeparatorInfo)
{
    createDoc("decimal-separator.ods");

    ScTestViewCallback aView1;

    // Go to cell A1.
    cpo::uno::Sequence<beans::PropertyValue> aPropertyValues
        = { comphelper::makePropertyValue(u"ToPoint"_ustr, u"$A$1"_ustr) };
    dispatchCommand(mxComponent, u".uno:GoToCell"_ustr, aPropertyValues);

    // Cell A1 has language set to English. Decimal separator should be ".".
    CPPUNIT_ASSERT_EQUAL(std::string("."), aView1.decimalSeparator);

    // Go to cell B1.
    aPropertyValues = { comphelper::makePropertyValue(u"ToPoint"_ustr, u"B$1"_ustr) };
    dispatchCommand(mxComponent, u".uno:GoToCell"_ustr, aPropertyValues);

    // Cell B1 has language set to Turkish. Decimal separator should be ",".
    CPPUNIT_ASSERT_EQUAL(std::string(","), aView1.decimalSeparator);
}

CPPUNIT_TEST_FIXTURE(ScTiledRenderingTest, testCool11739LocaleDialogFieldUnit)
{
    createDoc("empty.ods");
    SfxViewShell* pView1 = SfxViewShell::Current();
    pView1->SetKitLocale(u"fr-FR"_ustr);

    ScModule* pMod = ScModule::get();
    FieldUnit eMetric = pMod->GetMetric();

    // Without the fix, it fails with
    // - Expected: 2
    // - Actual  : 8
    // where 2 is FieldUnit::CM and 8 is FieldUnit::INCH
    CPPUNIT_ASSERT_EQUAL(FieldUnit::CM, eMetric);
}

CPPUNIT_TEST_FIXTURE(ScTiledRenderingTest, testSplitPanes)
{
    createDoc("split-panes.ods");

    save(TestFilter::ODS);

    xmlDocUniquePtr pSettings = parseExport(u"settings.xml"_ustr);
    CPPUNIT_ASSERT(pSettings);

    // Without the fix in place, this test would have failed with
    // - Expected: 0
    // - Actual  : 2
    assertXPathContent(pSettings,
                       "/office:document-settings/office:settings/config:config-item-set[1]/"
                       "config:config-item-map-indexed/config:config-item-map-entry/"
                       "config:config-item-map-named/config:config-item-map-entry/"
                       "config:config-item[@config:name='VerticalSplitMode']",
                       u"0");
}

CPPUNIT_TEST_FIXTURE(ScTiledRenderingTest, testSplitPanesXLSX)
{
    createDoc("split-panes.xlsx");

    save(TestFilter::XLSX);

    xmlDocUniquePtr pSheet = parseExport(u"xl/worksheets/sheet1.xml"_ustr);
    CPPUNIT_ASSERT(pSheet);

    // Without the fix in place, this test would have failed with
    // - Expected: topRight
    // - Actual  : bottomRight
    // which also results in invalid XLSX
    assertXPath(pSheet, "/x:worksheet/x:sheetViews/x:sheetView/x:pane", "activePane", u"topRight");
}

CPPUNIT_TEST_FIXTURE(ScTiledRenderingTest, testTdf167042)
{
    ScModelObj* pModelObj = createDoc("tdf167042.ods");
    ScDocument* pDoc = pModelObj->GetDocument();
    ScTestViewCallback aView1;

    cpo::uno::Sequence<beans::PropertyValue> aPropertyValues
        = { comphelper::makePropertyValue(u"ToPoint"_ustr, u"$A$1"_ustr) };
    dispatchCommand(mxComponent, u".uno:GoToCell"_ustr, aPropertyValues);

    Point aPoint = aView1.m_aCellCursorBounds.Center();

    aPropertyValues = { comphelper::makePropertyValue(u"ToPoint"_ustr, u"$B$1"_ustr) };
    dispatchCommand(mxComponent, u".uno:GoToCell"_ustr, aPropertyValues);

    // Check that we have the comment on A1
    CPPUNIT_ASSERT_MESSAGE("There should be a note on A1", pDoc->HasNote(ScAddress(0, 0, 0)));
    ScPostIt* pNote = pDoc->GetNote(ScAddress(0, 0, 0));
    CPPUNIT_ASSERT(pNote);
    CPPUNIT_ASSERT_EQUAL(u"test1"_ustr, pNote->GetText());

    cpo::uno::Sequence aArgs{ comphelper::makePropertyValue(u"PersistentCopy"_ustr, false) };
    dispatchCommand(mxComponent, u".uno:FormatPaintbrush"_ustr, aArgs);

    pModelObj->postMouseEvent(COKitMouseEventType::BUTTONDOWN, aPoint.getX(), aPoint.getY(), 1,
                              MOUSE_LEFT, 0);
    pModelObj->postMouseEvent(COKitMouseEventType::BUTTONUP, aPoint.getX(), aPoint.getY(), 1,
                              MOUSE_LEFT, 0);

    // Check that FormatPaintbrush worked
    vcl::Font aFont;
    pDoc->GetPattern(0, 0, 0)->fillFontOnly(aFont);
    CPPUNIT_ASSERT_EQUAL_MESSAGE("font should be bold A1", WEIGHT_BOLD,
                                 aFont.GetWeightMaybeAskConfig());

    // Check that we still have the comment on A1 after FormatPaintbrush
    pNote = pDoc->GetNote(ScAddress(0, 0, 0));
    CPPUNIT_ASSERT(pNote);
    CPPUNIT_ASSERT_EQUAL(u"test1"_ustr, pNote->GetText());

    dispatchCommand(mxComponent, u".uno:Undo"_ustr, {});

    // Check that we still have the comment on A1 after Undo
    pNote = pDoc->GetNote(ScAddress(0, 0, 0));
    CPPUNIT_ASSERT(pNote);
    // Without the fix in place, this test would have failed with
    // - Expected : test1
    // - Actual :
    CPPUNIT_ASSERT_EQUAL(u"test1"_ustr, pNote->GetText());
}

CPPUNIT_TEST_FIXTURE(ScTiledRenderingTest, testBreakPageView)
{
    // Give a file in page break view mode
    ScModelObj* pModelObj = createDoc("page-view.xlsx");

    // Paint a tile not at the top or left
    size_t nCanvasSize = 1024;
    size_t nTileSize = 256;
    std::vector<unsigned char> aPixmap(nCanvasSize * nCanvasSize * 4, 0);
    ScopedVclPtrInstance<VirtualDevice> xDevice(DeviceFormat::WITHOUT_ALPHA);
    xDevice->SetBackground(Wallpaper(COL_TRANSPARENT));
    xDevice->SetOutputSizePixelScaleOffsetAndKitBuffer(Size(nCanvasSize, nCanvasSize), 1.0, Point(),
                                                       aPixmap.data());
    pModelObj->paintTile(*xDevice, nCanvasSize, nCanvasSize, 3840, 3840, 3840, 3840);
    xDevice->EnableMapMode(false);
    Bitmap aBitmap = xDevice->GetBitmap(Point(0, 0), Size(nTileSize, nTileSize));

    // Top left pixel should be white, not blue
    BitmapScopedReadAccess pAccess(aBitmap);
    Color aColor(pAccess->GetPixel(0, 0));
    // Without the fix in place, this test fails with
    // - Expected: rgba[ffffffff]
    // - Actual  : rgba[000080ff]
    CPPUNIT_ASSERT_EQUAL(Color(255, 255, 255), aColor);
}

CPPUNIT_TEST_FIXTURE(ScTiledRenderingTest, testAutoFontColorRedBackgroundEditCell)
{
    // A1 has an opaque pure-red fill, automatic font color and rich text, so it is drawn
    // through the EditEngine rather than as a plain string (as misspelled text is, too).
    ScModelObj* pModelObj = createDoc("auto-font-color-red-bg-edit.fods");
    ScDocument* pDoc = pModelObj->GetDocument();
    CPPUNIT_ASSERT_EQUAL(CELLTYPE_EDIT, pDoc->GetCellType(ScAddress(0, 0, 0)));

    size_t nCanvasSize = 256;
    std::vector<unsigned char> aPixmap(nCanvasSize * nCanvasSize * 4, 0);
    ScopedVclPtrInstance<VirtualDevice> xDevice(DeviceFormat::WITHOUT_ALPHA);
    xDevice->SetBackground(Wallpaper(COL_TRANSPARENT));
    xDevice->SetOutputSizePixelScaleOffsetAndKitBuffer(Size(nCanvasSize, nCanvasSize), 1.0, Point(),
                                                       aPixmap.data());
    pModelObj->paintTile(*xDevice, nCanvasSize, nCanvasSize, 0, 0, 3840, 3840);
    xDevice->EnableMapMode(false);
    Bitmap aBitmap = xDevice->GetBitmap(Point(0, 0), Size(nCanvasSize, nCanvasSize));

    // A1 is 2in x 0.6in, i.e. 192 x 57 pixels at 100% zoom: count the text pixels inside it.
    BitmapScopedReadAccess pAccess(aBitmap);
    int nWhite = 0;
    int nDark = 0;
    for (tools::Long nY = 2; nY < 54; ++nY)
    {
        for (tools::Long nX = 2; nX < 188; ++nX)
        {
            Color aColor(pAccess->GetPixel(nY, nX));
            if (aColor.GetRed() > 200 && aColor.GetGreen() > 200 && aColor.GetBlue() > 200)
                ++nWhite;
            else if (aColor.GetRed() < 100 && aColor.GetGreen() < 100 && aColor.GetBlue() < 100)
                ++nDark;
        }
    }

    // The automatic text color on red must be black, as for a plain string cell.
    // Without the fix in place, this test would have failed with
    // - Expected: 0
    // - Actual  : 567
    CPPUNIT_ASSERT_EQUAL(0, nWhite);
    CPPUNIT_ASSERT(nDark > 0);
}

static void lcl_drag(ScModelObj* pModelObj, Point aFrom, Point aTo, int nModifier)
{
    // No modifiers in button down to start a drag
    pModelObj->postMouseEvent(COKitMouseEventType::BUTTONDOWN, aFrom.getX(), aFrom.getY(), 1,
                              MOUSE_LEFT, 0);
    Scheduler::ProcessEventsToIdle();
    // Need a clear motion so it is detected as a drag
    const int nSteps = 5;
    for (int i = 1; i <= nSteps; ++i)
    {
        pModelObj->postMouseEvent(
            COKitMouseEventType::MOVE, aFrom.getX() + (aTo.getX() - aFrom.getX()) * i / nSteps,
            aFrom.getY() + (aTo.getY() - aFrom.getY()) * i / nSteps, 1, MOUSE_LEFT, nModifier);
        Scheduler::ProcessEventsToIdle();
    }
    pModelObj->postMouseEvent(COKitMouseEventType::BUTTONUP, aTo.getX(), aTo.getY(), 1, MOUSE_LEFT,
                              nModifier);
    Scheduler::ProcessEventsToIdle();
}

CPPUNIT_TEST_FIXTURE(ScTiledRenderingTest, testDragDropMove)
{
    // Document has A1=A, B1=B, A2=C, B2=D, D1=E, D2=F.
    ScModelObj* pModelObj = createDoc("cell_drag.fods");
    ScTestViewCallback aView;
    ScDocument* pDoc = pModelObj->GetDocument();

    dispatchCommand(mxComponent, u".uno:GoToCell"_ustr,
                    { comphelper::makePropertyValue(u"ToPoint"_ustr, u"$A$1"_ustr) });
    Point aFrom = aView.m_aCellCursorBounds.TopLeft() + Point(10, 10);
    dispatchCommand(mxComponent, u".uno:GoToCell"_ustr,
                    { comphelper::makePropertyValue(u"ToPoint"_ustr, u"$D$1"_ustr) });
    Point aTo = aView.m_aCellCursorBounds.TopLeft() + Point(10, 10);

    dispatchCommand(mxComponent, u".uno:GoToCell"_ustr,
                    { comphelper::makePropertyValue(u"ToPoint"_ustr, u"$A$1:$B$2"_ustr) });
    Scheduler::ProcessEventsToIdle();

    lcl_drag(pModelObj, aFrom, aTo, 0);

    CPPUNIT_ASSERT_EQUAL(u""_ustr, pDoc->GetString(ScAddress(0, 0, 0)));
    CPPUNIT_ASSERT_EQUAL(u""_ustr, pDoc->GetString(ScAddress(1, 0, 0)));
    CPPUNIT_ASSERT_EQUAL(u""_ustr, pDoc->GetString(ScAddress(0, 1, 0)));
    CPPUNIT_ASSERT_EQUAL(u""_ustr, pDoc->GetString(ScAddress(1, 1, 0)));
    CPPUNIT_ASSERT_EQUAL(u"A"_ustr, pDoc->GetString(ScAddress(3, 0, 0)));
    CPPUNIT_ASSERT_EQUAL(u"B"_ustr, pDoc->GetString(ScAddress(4, 0, 0)));
    CPPUNIT_ASSERT_EQUAL(u"C"_ustr, pDoc->GetString(ScAddress(3, 1, 0)));
    CPPUNIT_ASSERT_EQUAL(u"D"_ustr, pDoc->GetString(ScAddress(4, 1, 0)));
}

CPPUNIT_TEST_FIXTURE(ScTiledRenderingTest, testDragDropCopy)
{
    ScModelObj* pModelObj = createDoc("cell_drag.fods");
    ScTestViewCallback aView;
    ScDocument* pDoc = pModelObj->GetDocument();

    dispatchCommand(mxComponent, u".uno:GoToCell"_ustr,
                    { comphelper::makePropertyValue(u"ToPoint"_ustr, u"$A$1"_ustr) });
    Point aFrom = aView.m_aCellCursorBounds.TopLeft() + Point(10, 10);
    dispatchCommand(mxComponent, u".uno:GoToCell"_ustr,
                    { comphelper::makePropertyValue(u"ToPoint"_ustr, u"$D$1"_ustr) });
    Point aTo = aView.m_aCellCursorBounds.TopLeft() + Point(10, 10);

    dispatchCommand(mxComponent, u".uno:GoToCell"_ustr,
                    { comphelper::makePropertyValue(u"ToPoint"_ustr, u"$A$1:$B$2"_ustr) });
    Scheduler::ProcessEventsToIdle();

    lcl_drag(pModelObj, aFrom, aTo, KEY_MOD1); // Ctrl

    CPPUNIT_ASSERT_EQUAL(u"A"_ustr, pDoc->GetString(ScAddress(0, 0, 0)));
    CPPUNIT_ASSERT_EQUAL(u"B"_ustr, pDoc->GetString(ScAddress(1, 0, 0)));
    CPPUNIT_ASSERT_EQUAL(u"C"_ustr, pDoc->GetString(ScAddress(0, 1, 0)));
    CPPUNIT_ASSERT_EQUAL(u"D"_ustr, pDoc->GetString(ScAddress(1, 1, 0)));
    CPPUNIT_ASSERT_EQUAL(u"A"_ustr, pDoc->GetString(ScAddress(3, 0, 0)));
    CPPUNIT_ASSERT_EQUAL(u"B"_ustr, pDoc->GetString(ScAddress(4, 0, 0)));
    CPPUNIT_ASSERT_EQUAL(u"C"_ustr, pDoc->GetString(ScAddress(3, 1, 0)));
    CPPUNIT_ASSERT_EQUAL(u"D"_ustr, pDoc->GetString(ScAddress(4, 1, 0)));
}

CPPUNIT_TEST_FIXTURE(ScTiledRenderingTest, testDragDropInsert)
{
    // Alt-drag A1:B1 to D2: insert-move into a different row.
    // F at D2 should be pushed right, and A/B placed at D2:E2.
    // Row 1 source is cleared; row 2 is not affected by the cleanup.
    ScModelObj* pModelObj = createDoc("cell_drag.fods");
    ScTestViewCallback aView;
    ScDocument* pDoc = pModelObj->GetDocument();

    dispatchCommand(mxComponent, u".uno:GoToCell"_ustr,
                    { comphelper::makePropertyValue(u"ToPoint"_ustr, u"$A$1"_ustr) });
    Point aFrom = aView.m_aCellCursorBounds.TopLeft() + Point(10, 10);
    dispatchCommand(mxComponent, u".uno:GoToCell"_ustr,
                    { comphelper::makePropertyValue(u"ToPoint"_ustr, u"$D$2"_ustr) });
    Point aTo = aView.m_aCellCursorBounds.TopLeft() + Point(10, 10);

    dispatchCommand(mxComponent, u".uno:GoToCell"_ustr,
                    { comphelper::makePropertyValue(u"ToPoint"_ustr, u"$A$1:$B$1"_ustr) });
    Scheduler::ProcessEventsToIdle();

    lcl_drag(pModelObj, aFrom, aTo, KEY_MOD2); // Alt

    CPPUNIT_ASSERT_EQUAL(u""_ustr, pDoc->GetString(ScAddress(0, 0, 0))); // A1
    CPPUNIT_ASSERT_EQUAL(u""_ustr, pDoc->GetString(ScAddress(1, 0, 0))); // B1
    CPPUNIT_ASSERT_EQUAL(u"E"_ustr, pDoc->GetString(ScAddress(3, 0, 0))); // D1
    CPPUNIT_ASSERT_EQUAL(u"A"_ustr, pDoc->GetString(ScAddress(3, 1, 0))); // D2
    CPPUNIT_ASSERT_EQUAL(u"B"_ustr, pDoc->GetString(ScAddress(4, 1, 0))); // E2
    CPPUNIT_ASSERT_EQUAL(u"F"_ustr, pDoc->GetString(ScAddress(5, 1, 0))); // F2 (was D2)
}

CPPUNIT_TEST_FIXTURE(ScTiledRenderingTest, testPageBackgroundRemoteNotFetched)
{
    // Page background image with a remote URL must not fetch
    // the URL during paint when link updates are not allowed.
    cpo::uno::Sequence<beans::PropertyValue> aParams = {
        comphelper::makePropertyValue(u"UpdateDocMode"_ustr,
                                      sal_Int16(css::document::UpdateDocMode::NO_UPDATE)),
    };
    loadWithParams(createFileURL(u"page-background-link.fods"), aParams);
    ScModelObj* pModelObj = comphelper::getFromUnoTunnel<ScModelObj>(mxComponent);
    CPPUNIT_ASSERT(pModelObj);
    pModelObj->initializeForTiledRendering({});

    ScopedVclPtrInstance<VirtualDevice> pDevice(DeviceFormat::WITHOUT_ALPHA);
    pDevice->SetOutputSizePixel(Size(1024, 768));
    pModelObj->paintTile(*pDevice, 1024, 768, 0, 0, 15360, 7680);
}

CPPUNIT_TEST_FIXTURE(ScTiledRenderingTest, testShapeBackgroundRemoteNotFetched)
{
    // Shape fill bitmap with a remote URL must not fetch
    // the URL during paint when link updates are not allowed.
    cpo::uno::Sequence<beans::PropertyValue> aParams = {
        comphelper::makePropertyValue(u"UpdateDocMode"_ustr,
                                      sal_Int16(css::document::UpdateDocMode::NO_UPDATE)),
    };
    loadWithParams(createFileURL(u"shape-background-link.fods"), aParams);
    ScModelObj* pModelObj = comphelper::getFromUnoTunnel<ScModelObj>(mxComponent);
    CPPUNIT_ASSERT(pModelObj);

    // The shape's deferred remote fill bitmap is registered as an external
    // link as the shape is imported, so it appears in Edit, Links to External
    // Files and can be updated or broken.
    const sfx2::LinkManager* pLinkMgr = pModelObj->GetDocument()->GetLinkManager();
    CPPUNIT_ASSERT(pLinkMgr);
    CPPUNIT_ASSERT_MESSAGE("shape fill bitmap link should be registered",
                           !pLinkMgr->GetLinks().empty());

    pModelObj->initializeForTiledRendering({});

    ScopedVclPtrInstance<VirtualDevice> pDevice(DeviceFormat::WITHOUT_ALPHA);
    pDevice->SetOutputSizePixel(Size(1024, 768));
    pModelObj->paintTile(*pDevice, 1024, 768, 0, 0, 15360, 7680);
}

CPPUNIT_TEST_FIXTURE(ScTiledRenderingTest, testBulletImageRemoteNotFetched)
{
    // text:list-level-style-image with a remote URL must not fetch
    // the URL during paint when link updates are not allowed.
    // Currently the editeng rendering path silently skips unresolved
    // GraphicExternalLink graphics. If someone adds fetching here,
    // this test should catch it.
    cpo::uno::Sequence<beans::PropertyValue> aParams = {
        comphelper::makePropertyValue(u"UpdateDocMode"_ustr,
                                      sal_Int16(css::document::UpdateDocMode::NO_UPDATE)),
    };
    loadWithParams(createFileURL(u"bullet-image-link.fods"), aParams);
    ScModelObj* pModelObj = comphelper::getFromUnoTunnel<ScModelObj>(mxComponent);
    CPPUNIT_ASSERT(pModelObj);
    pModelObj->initializeForTiledRendering({});

    ScopedVclPtrInstance<VirtualDevice> pDevice(DeviceFormat::WITHOUT_ALPHA);
    pDevice->SetOutputSizePixel(Size(1024, 768));
    pModelObj->paintTile(*pDevice, 1024, 768, 0, 0, 15360, 7680);
}

CPPUNIT_TEST_FIXTURE(ScTiledRenderingTest, testFormImageRemoteNotFetched)
{
    // Form image button with a remote ImageURL must not fetch the
    // URL during import when link updates are not allowed.
    cpo::uno::Sequence<beans::PropertyValue> aParams = {
        comphelper::makePropertyValue(u"UpdateDocMode"_ustr,
                                      sal_Int16(css::document::UpdateDocMode::NO_UPDATE)),
    };
    loadWithParams(createFileURL(u"form-image-link.fods"), aParams);
    ScModelObj* pModelObj = comphelper::getFromUnoTunnel<ScModelObj>(mxComponent);
    CPPUNIT_ASSERT(pModelObj);
    pModelObj->initializeForTiledRendering({});

    ScopedVclPtrInstance<VirtualDevice> pDevice(DeviceFormat::WITHOUT_ALPHA);
    pDevice->SetOutputSizePixel(Size(1024, 768));
    pModelObj->paintTile(*pDevice, 1024, 768, 0, 0, 15360, 7680);
}

CPPUNIT_TEST_FIXTURE(ScTiledRenderingTest, testEditTextPaintStartInTiledMode)
{
    // A short right-aligned number in a cell far from the left of the sheet is
    // edited in place. It fits its column, so the in-edit text stays right
    // anchored and the edit view's visible-document left is large. In tiled
    // rendering the paint must subtract that offset so the right-anchored text
    // lands on the cell's own tile. Skipping the subtraction (an earlier broad
    // fix did that for every kit edit) draws the text off the tile, so the cell
    // rendered blank while typing.
    comphelper::COKit::setCompatFlag(comphelper::COKit::Compat::scPrintTwipsMsgs);
    ScModelObj* pModelObj = createDoc("empty.ods");
    CPPUNIT_ASSERT(pModelObj);
    ScTabViewShell* pView = dynamic_cast<ScTabViewShell*>(SfxViewShell::Current());
    CPPUNIT_ASSERT(pView);

    // a short number in a cell far to the right (column AI, row 736)
    typeCharsInCell("12345", 34, 735, pView, pModelObj, /*bInEdit*/ false, /*bCommit*/ false);
    Scheduler::ProcessEventsToIdle();

    ScViewData& rVD = pView->GetViewData();
    EditView* pEditView = rVD.GetEditView(rVD.GetEditActivePart());
    CPPUNIT_ASSERT(pEditView);

    // a right-anchored cell this far right has a large visible-document left
    const tools::Long nVisDocLeft = pEditView->GetVisArea().Left();
    CPPUNIT_ASSERT_MESSAGE("precondition: far right-aligned cell has a non-zero "
                           "visible-document left",
                           nVisDocLeft > 0);

    // the paint start subtracts that offset, mapping the right-anchored text onto
    // the cell, rather than staying at the output area top-left
    const Point aStartPos = pEditView->CalculateTextPaintStartPosition();
    CPPUNIT_ASSERT_EQUAL(pEditView->GetOutputArea().Left() - nVisDocLeft, aStartPos.X());
}

namespace
{
// A text field takes up a single character of the paragraph text.
constexpr sal_Unicode CH_FIELD = u'\x0001';

// Reads a cell back as the text it displays, with each hyperlink written out as
// [displayed text](url), so that an assertion shows how much of the cell the link covers.
OUString lcl_getCellTextWithLinks(ScDocument& rDocument, const ScAddress& rPosition)
{
    const EditTextObject* pEditText = rDocument.GetEditText(rPosition);
    if (!pEditText)
        return rDocument.GetString(rPosition);

    OUStringBuffer aBuffer;
    for (sal_Int32 nPara = 0; nPara < pEditText->GetParagraphCount(); ++nPara)
    {
        if (nPara > 0)
            aBuffer.append('\n');

        const OUString aParaText = pEditText->GetText(nPara);
        std::vector<EECharAttrib> aAttribs;
        pEditText->GetCharAttribs(nPara, aAttribs);
        size_t nField = 0;
        for (sal_Int32 nIndex = 0; nIndex < aParaText.getLength(); ++nIndex)
        {
            // A hyperlink span covers its text, which shows as the label of the link.
            auto aSpanIt = std::find_if(aAttribs.begin(), aAttribs.end(),
                                        [nIndex](const EECharAttrib& rAttrib) {
                                            return rAttrib.pAttr->Which() == EE_CHAR_URL
                                                   && rAttrib.nStart == nIndex;
                                        });
            if (aSpanIt != aAttribs.end())
            {
                auto pSpanURLField = dynamic_cast<const SvxURLField*>(
                    static_cast<const SvxFieldItem*>(aSpanIt->pAttr)->GetField());
                CPPUNIT_ASSERT(pSpanURLField);
                aBuffer.append(OUString::Concat("[")
                               + aParaText.subView(aSpanIt->nStart,
                                                   aSpanIt->nEnd - aSpanIt->nStart)
                               + "](" + pSpanURLField->GetURL() + ")");
                // GetFieldData counts a span too.
                ++nField;
                nIndex = aSpanIt->nEnd - 1;
                continue;
            }

            if (aParaText[nIndex] != CH_FIELD)
            {
                aBuffer.append(aParaText[nIndex]);
                continue;
            }

            const SvxFieldData* pField
                = pEditText->GetFieldData(nPara, nField++, text::textfield::Type::URL);
            auto pURLField = dynamic_cast<const SvxURLField*>(pField);
            CPPUNIT_ASSERT(pURLField);
            aBuffer.append("[" + pURLField->GetRepresentation() + "](" + pURLField->GetURL() + ")");
        }
    }

    return aBuffer.makeStringAndClear();
}

// Places the caret in the text of the cell that is being edited, and selects from nStart to
// nEnd. Clicking into the text is what puts the cell into the table input mode, so the mode is
// set here too.
void lcl_selectInCell(ScTabViewShell* pView, sal_Int32 nStart, sal_Int32 nEnd)
{
    ScModule::get()->SetInputMode(SC_INPUT_TABLE);

    ScViewData& rViewData = pView->GetViewData();
    EditView* pEditView = rViewData.GetEditView(rViewData.GetEditActivePart());
    CPPUNIT_ASSERT(pEditView);
    pEditView->SetSelection(ESelection(0, nStart, 0, nEnd));
}

// The text the hyperlink dialog would show in its Text entry for the current selection.
OUString lcl_getHyperlinkDialogText(ScTabViewShell* pView)
{
    std::unique_ptr<SvxHyperlinkItem> pState;
    pView->GetViewFrame().GetBindings().QueryState(SID_HYPERLINK_GETLINK, pState);
    CPPUNIT_ASSERT(pState);
    return pState->GetName();
}

cpo::uno::Sequence<beans::PropertyValue> lcl_hyperlinkArgs(const OUString& rText,
                                                           const OUString& rURL)
{
    return {
        comphelper::makePropertyValue(u"Hyperlink.Text"_ustr, cpo::uno::Any(rText)),
        comphelper::makePropertyValue(u"Hyperlink.URL"_ustr, cpo::uno::Any(rURL)),
    };
}
}

CPPUNIT_TEST_FIXTURE(ScTiledRenderingTest, testInsertHyperlinkOverSelectionInCell)
{
    ScModelObj* pModelObj = createDoc("empty.ods");
    ScTabViewShell* pView = dynamic_cast<ScTabViewShell*>(SfxViewShell::Current());
    CPPUNIT_ASSERT(pView);
    ScDocument* pDoc = pModelObj->GetDocument();

    const ScAddress aA1(0, 0, 0);
    typeCharsInCell("Docs and reference", aA1.Col(), aA1.Row(), pView, pModelObj, /*bInEdit*/ false,
                    /*bCommit*/ true);
    pView->SetCursor(aA1.Col(), aA1.Row());

    // the word "reference" is selected inside the cell
    lcl_selectInCell(pView, 9, 18);

    // the dialog offers the selected text, so that confirming it keeps that word as the label
    CPPUNIT_ASSERT_EQUAL(u"reference"_ustr, lcl_getHyperlinkDialogText(pView));

    dispatchCommand(mxComponent, u".uno:SetHyperlink"_ustr,
                    lcl_hyperlinkArgs(u"reference"_ustr, u"http://www.example.com/"_ustr));
    ScModule::get()->InputEnterHandler();

    // Only the selected word becomes the link. Without the fix the whole cell did:
    // - Expected: Docs and [reference](http://www.example.com/)
    // - Actual  : [Docs and reference](http://www.example.com/)
    CPPUNIT_ASSERT_EQUAL(u"Docs and [reference](http://www.example.com/)"_ustr,
                         lcl_getCellTextWithLinks(*pDoc, aA1));
}

CPPUNIT_TEST_FIXTURE(ScTiledRenderingTest, testInsertHyperlinkWithoutSelectionCoversWholeCell)
{
    ScModelObj* pModelObj = createDoc("empty.ods");
    ScTabViewShell* pView = dynamic_cast<ScTabViewShell*>(SfxViewShell::Current());
    CPPUNIT_ASSERT(pView);
    ScDocument* pDoc = pModelObj->GetDocument();

    const ScAddress aA1(0, 0, 0);
    typeCharsInCell("Docs and reference", aA1.Col(), aA1.Row(), pView, pModelObj, /*bInEdit*/ false,
                    /*bCommit*/ true);
    pView->SetCursor(aA1.Col(), aA1.Row());

    // the caret sits in the cell with nothing selected
    lcl_selectInCell(pView, 18, 18);

    // with nothing selected the dialog offers the whole cell
    CPPUNIT_ASSERT_EQUAL(u"Docs and reference"_ustr, lcl_getHyperlinkDialogText(pView));

    dispatchCommand(mxComponent, u".uno:SetHyperlink"_ustr,
                    lcl_hyperlinkArgs(u"Docs and reference"_ustr, u"http://www.example.com/"_ustr));
    ScModule::get()->InputEnterHandler();

    // the link covers the whole cell
    CPPUNIT_ASSERT_EQUAL(u"[Docs and reference](http://www.example.com/)"_ustr,
                         lcl_getCellTextWithLinks(*pDoc, aA1));
}

CPPUNIT_TEST_FIXTURE(ScTiledRenderingTest, testInsertHyperlinkInOOXMLCoversWholeCell)
{
    // An OOXML format stores a single hyperlink per cell and no link on part of a cell's text,
    // so a link there covers the whole cell even when only some of the text is selected.
    ScModelObj* pModelObj = createDoc("empty.xlsx");
    ScTabViewShell* pView = dynamic_cast<ScTabViewShell*>(SfxViewShell::Current());
    CPPUNIT_ASSERT(pView);
    ScDocument* pDoc = pModelObj->GetDocument();

    const ScAddress aA1(0, 0, 0);
    typeCharsInCell("Docs and reference", aA1.Col(), aA1.Row(), pView, pModelObj, /*bInEdit*/ false,
                    /*bCommit*/ true);
    pView->SetCursor(aA1.Col(), aA1.Row());

    lcl_selectInCell(pView, 9, 18);

    // the dialog offers the whole cell, not the selected word
    CPPUNIT_ASSERT_EQUAL(u"Docs and reference"_ustr, lcl_getHyperlinkDialogText(pView));

    dispatchCommand(mxComponent, u".uno:SetHyperlink"_ustr,
                    lcl_hyperlinkArgs(u"Docs and reference"_ustr, u"http://www.example.com/"_ustr));
    ScModule::get()->InputEnterHandler();

    CPPUNIT_ASSERT_EQUAL(u"[Docs and reference](http://www.example.com/)"_ustr,
                         lcl_getCellTextWithLinks(*pDoc, aA1));
}

CPPUNIT_TEST_FIXTURE(ScTiledRenderingTest, testInsertHyperlinkDropsTheCellsOtherLink)
{
    // A cell holds a single hyperlink, so linking a selection turns the link the rest of the
    // cell carries back into plain text.
    ScModelObj* pModelObj = createDoc("empty.ods");
    ScTabViewShell* pView = dynamic_cast<ScTabViewShell*>(SfxViewShell::Current());
    CPPUNIT_ASSERT(pView);
    ScDocument* pDoc = pModelObj->GetDocument();

    const ScAddress aA1(0, 0, 0);
    typeCharsInCell("Docs and reference", aA1.Col(), aA1.Row(), pView, pModelObj, /*bInEdit*/ false,
                    /*bCommit*/ true);
    pView->SetCursor(aA1.Col(), aA1.Row());

    // "Docs" is linked first
    lcl_selectInCell(pView, 0, 4);
    dispatchCommand(mxComponent, u".uno:SetHyperlink"_ustr,
                    lcl_hyperlinkArgs(u"Docs"_ustr, u"http://www.example.com/docs"_ustr));

    // "reference" is linked next. The first link keeps its text, so the word still starts at
    // index 9.
    lcl_selectInCell(pView, 9, 18);
    dispatchCommand(mxComponent, u".uno:SetHyperlink"_ustr,
                    lcl_hyperlinkArgs(u"reference"_ustr, u"http://www.example.com/reference"_ustr));
    ScModule::get()->InputEnterHandler();

    // the newer link stays and "Docs" is left as plain text
    CPPUNIT_ASSERT_EQUAL(u"Docs and [reference](http://www.example.com/reference)"_ustr,
                         lcl_getCellTextWithLinks(*pDoc, aA1));

    // both links go away together, because they were added in one edit of the cell
    dispatchCommand(mxComponent, u".uno:Undo"_ustr, {});
    CPPUNIT_ASSERT_EQUAL(u"Docs and reference"_ustr, lcl_getCellTextWithLinks(*pDoc, aA1));
}

CPPUNIT_TEST_FIXTURE(ScTiledRenderingTest, testHyperlinkOverSelectionSavedToOOXML)
{
    // A link on part of a cell's text is what ODF stores. An OOXML format has nowhere to put
    // it, so on the way out the link grows to cover the whole cell.
    ScModelObj* pModelObj = createDoc("empty.ods");
    ScTabViewShell* pView = dynamic_cast<ScTabViewShell*>(SfxViewShell::Current());
    CPPUNIT_ASSERT(pView);

    const ScAddress aA1(0, 0, 0);
    typeCharsInCell("Docs and references", aA1.Col(), aA1.Row(), pView, pModelObj,
                    /*bInEdit*/ false, /*bCommit*/ true);
    pView->SetCursor(aA1.Col(), aA1.Row());

    // the word "references" is selected and linked
    lcl_selectInCell(pView, 9, 19);
    dispatchCommand(mxComponent, u".uno:SetHyperlink"_ustr,
                    lcl_hyperlinkArgs(u"references"_ustr, u"http://www.example.com/"_ustr));
    ScModule::get()->InputEnterHandler();

    CPPUNIT_ASSERT_EQUAL(u"Docs and [references](http://www.example.com/)"_ustr,
                         lcl_getCellTextWithLinks(*pModelObj->GetDocument(), aA1));

    saveAndReload(TestFilter::XLSX);

    ScDocument* pReloadedDoc = comphelper::getFromUnoTunnel<ScModelObj>(mxComponent)->GetDocument();
    CPPUNIT_ASSERT(pReloadedDoc);

    // the whole cell carries the link now, and the text it displays is unchanged
    CPPUNIT_ASSERT_EQUAL(u"[Docs and references](http://www.example.com/)"_ustr,
                         lcl_getCellTextWithLinks(*pReloadedDoc, aA1));
}

CPPUNIT_TEST_FIXTURE(ScTiledRenderingTest, testEditingHyperlinkCellAllowsCursorInTheMiddle)
{
    // A cell whose whole content is a hyperlink to that same address shows the address as plain
    // text while it is edited, and gets the link back when the edit is committed.
    ScModelObj* pModelObj = createDoc("empty.ods");
    ScTabViewShell* pView = dynamic_cast<ScTabViewShell*>(SfxViewShell::Current());
    CPPUNIT_ASSERT(pView);
    ScDocument* pDoc = pModelObj->GetDocument();

    const ScAddress aA1(0, 0, 0);
    typeCharsInCell("foo@example.com", aA1.Col(), aA1.Row(), pView, pModelObj, /*bInEdit*/ false,
                    /*bCommit*/ true);
    pView->SetCursor(aA1.Col(), aA1.Row());

    lcl_selectInCell(pView, 0, 15);
    dispatchCommand(mxComponent, u".uno:SetHyperlink"_ustr,
                    lcl_hyperlinkArgs(u"foo@example.com"_ustr, u"mailto:foo@example.com"_ustr));
    ScModule::get()->InputEnterHandler();

    CPPUNIT_ASSERT_EQUAL(u"[foo@example.com](mailto:foo@example.com)"_ustr,
                         lcl_getCellTextWithLinks(*pDoc, aA1));

    // When editing that cell again:
    lcl_selectInCell(pView, 0, 0);

    // Then its text is plain again, one character per letter of the address, so the cursor
    // can be placed anywhere in it, not just before or after one field character.
    // Without the fix in place, this test would have failed with:
    // - Expected: 15
    // - Actual  : 1
    ScViewData& rViewData = pView->GetViewData();
    EditView* pEditView = rViewData.GetEditView(rViewData.GetEditActivePart());
    CPPUNIT_ASSERT(pEditView);
    CPPUNIT_ASSERT_EQUAL(sal_Int32(15), pEditView->getEditEngine().GetTextLen(0));

    const SfxItemSet aAttribs = pEditView->getEditEngine().GetAttribs(ESelection::All());
    CPPUNIT_ASSERT_EQUAL(SfxItemState::DEFAULT, aAttribs.GetItemState(EE_FEATURE_FIELD, false));
    CPPUNIT_ASSERT(pEditView->getEditEngine().GetFieldInfo(0).empty());

    // Committing unchanged re-creates the link, the same way committing a freshly typed
    // address already does.
    ScModule::get()->InputEnterHandler();
    CPPUNIT_ASSERT_EQUAL(u"[foo@example.com](mailto:foo@example.com)"_ustr,
                         lcl_getCellTextWithLinks(*pDoc, aA1));
}

CPPUNIT_TEST_FIXTURE(ScTiledRenderingTest, testRemoveHyperlinkFromAddressCell)
{
    // The Remove button of the hyperlink popup leaves the address as plain text in the cell.
    ScModelObj* pModelObj = createDoc("empty.ods");
    ScTabViewShell* pView = dynamic_cast<ScTabViewShell*>(SfxViewShell::Current());
    CPPUNIT_ASSERT(pView);
    ScDocument* pDoc = pModelObj->GetDocument();

    const ScAddress aA1(0, 0, 0);
    typeCharsInCell("foo@example.com", aA1.Col(), aA1.Row(), pView, pModelObj, /*bInEdit*/ false,
                    /*bCommit*/ true);
    pView->SetCursor(aA1.Col(), aA1.Row());

    lcl_selectInCell(pView, 0, 15);
    dispatchCommand(mxComponent, u".uno:SetHyperlink"_ustr,
                    lcl_hyperlinkArgs(u"foo@example.com"_ustr, u"mailto:foo@example.com"_ustr));
    ScModule::get()->InputEnterHandler();
    CPPUNIT_ASSERT_EQUAL(u"[foo@example.com](mailto:foo@example.com)"_ustr,
                         lcl_getCellTextWithLinks(*pDoc, aA1));

    // The popup passes the position of the click on the link, which is near the start of the
    // address because the text is left-aligned.
    ScViewData& rViewData = pView->GetViewData();
    const Point aCellStart = rViewData.GetScrPos(aA1.Col(), aA1.Row(), SC_SPLIT_TOPLEFT, true);
    const Point aCellEnd
        = rViewData.GetScrPos(aA1.Col() + 1, aA1.Row() + 1, SC_SPLIT_TOPLEFT, true);
    const sal_Int32 nClickX = (aCellStart.X() + 10) / rViewData.GetPPTX();
    const sal_Int32 nClickY = (aCellStart.Y() + aCellEnd.Y()) / 2 / rViewData.GetPPTY();
    dispatchCommand(mxComponent, u".uno:RemoveHyperlink"_ustr,
                    { comphelper::makePropertyValue(u"PositionX"_ustr, nClickX),
                      comphelper::makePropertyValue(u"PositionY"_ustr, nClickY) });

    // Without the fix in place, this test would have failed with:
    // - Expected: foo@example.com
    // - Actual  : [foo@example.com](mailto:foo@example.com)
    CPPUNIT_ASSERT_EQUAL(u"foo@example.com"_ustr, lcl_getCellTextWithLinks(*pDoc, aA1));
}

CPPUNIT_TEST_FIXTURE(ScTiledRenderingTest, testHyperlinkCellKeepsLinkWhenTextIsTypedBeforeIt)
{
    ScModelObj* pModelObj = createDoc("empty.ods");
    ScTabViewShell* pView = dynamic_cast<ScTabViewShell*>(SfxViewShell::Current());
    CPPUNIT_ASSERT(pView);
    ScDocument* pDoc = pModelObj->GetDocument();

    const ScAddress aA1(0, 0, 0);
    typeCharsInCell("https://www.example.com/", aA1.Col(), aA1.Row(), pView, pModelObj,
                    /*bInEdit*/ false, /*bCommit*/ true);
    pView->SetCursor(aA1.Col(), aA1.Row());

    lcl_selectInCell(pView, 0, 24);
    dispatchCommand(mxComponent, u".uno:SetHyperlink"_ustr,
                    lcl_hyperlinkArgs(u"https://www.example.com/"_ustr,
                                      u"https://www.example.com/"_ustr));
    ScModule::get()->InputEnterHandler();

    CPPUNIT_ASSERT_EQUAL(u"[https://www.example.com/](https://www.example.com/)"_ustr,
                         lcl_getCellTextWithLinks(*pDoc, aA1));

    // A word is typed in front of the address, which leaves the cursor before the address when
    // the edit is committed.
    lcl_selectInCell(pView, 0, 0);
    typeCharsInCell("Visit ", aA1.Col(), aA1.Row(), pView, pModelObj, /*bInEdit*/ true,
                    /*bCommit*/ false);
    ScModule::get()->InputEnterHandler();

    // Without the fix in place, this test would have failed with:
    // - Expected: Visit [https://www.example.com/](https://www.example.com/)
    // - Actual  : Visit https://www.example.com/
    CPPUNIT_ASSERT_EQUAL(u"Visit [https://www.example.com/](https://www.example.com/)"_ustr,
                         lcl_getCellTextWithLinks(*pDoc, aA1));
}

CPPUNIT_TEST_FIXTURE(ScTiledRenderingTest, testHyperlinkCellEditedInsideAddressBecomesPlainText)
{
    ScModelObj* pModelObj = createDoc("empty.ods");
    ScTabViewShell* pView = dynamic_cast<ScTabViewShell*>(SfxViewShell::Current());
    CPPUNIT_ASSERT(pView);
    ScDocument* pDoc = pModelObj->GetDocument();

    const ScAddress aA1(0, 0, 0);
    typeCharsInCell("https://www.example.com/", aA1.Col(), aA1.Row(), pView, pModelObj,
                    /*bInEdit*/ false, /*bCommit*/ true);
    pView->SetCursor(aA1.Col(), aA1.Row());

    lcl_selectInCell(pView, 0, 24);
    dispatchCommand(mxComponent, u".uno:SetHyperlink"_ustr,
                    lcl_hyperlinkArgs(u"https://www.example.com/"_ustr,
                                      u"https://www.example.com/"_ustr));
    ScModule::get()->InputEnterHandler();

    CPPUNIT_ASSERT_EQUAL(u"[https://www.example.com/](https://www.example.com/)"_ustr,
                         lcl_getCellTextWithLinks(*pDoc, aA1));

    // The "a" of "example" is deleted, which leaves the cursor in the middle of the address when
    // the edit is committed. The word at the cursor then ends at the dot before "com".
    lcl_selectInCell(pView, 15, 15);
    pModelObj->postKeyEvent(COKitKeyEventType::DOWN, 0, awt::Key::BACKSPACE);
    pModelObj->postKeyEvent(COKitKeyEventType::UP, 0, awt::Key::BACKSPACE);
    Scheduler::ProcessEventsToIdle();
    ScModule::get()->InputEnterHandler();

    // Without the fix in place, the part of the address in front of the cursor became a link of
    // its own, with a target read from that part of the text.
    CPPUNIT_ASSERT_EQUAL(u"https://www.exmple.com/"_ustr, lcl_getCellTextWithLinks(*pDoc, aA1));
}

CPPUNIT_TEST_FIXTURE(ScTiledRenderingTest, testEditingHyperlinkCellKeepsItsOwnLinkText)
{
    // A link whose text is not its address carries text the user gave it. Editing the cell keeps
    // that link with its own text.
    ScModelObj* pModelObj = createDoc("empty.ods");
    ScTabViewShell* pView = dynamic_cast<ScTabViewShell*>(SfxViewShell::Current());
    CPPUNIT_ASSERT(pView);
    ScDocument* pDoc = pModelObj->GetDocument();

    const ScAddress aA1(0, 0, 0);
    typeCharsInCell("LibreOffice", aA1.Col(), aA1.Row(), pView, pModelObj, /*bInEdit*/ false,
                    /*bCommit*/ true);
    pView->SetCursor(aA1.Col(), aA1.Row());

    lcl_selectInCell(pView, 0, 11);
    dispatchCommand(mxComponent, u".uno:SetHyperlink"_ustr,
                    lcl_hyperlinkArgs(u"LibreOffice"_ustr, u"http://www.libreoffice.org/"_ustr));
    ScModule::get()->InputEnterHandler();

    CPPUNIT_ASSERT_EQUAL(u"[LibreOffice](http://www.libreoffice.org/)"_ustr,
                         lcl_getCellTextWithLinks(*pDoc, aA1));

    // When editing that cell again, the link stays a link: its text is still marked with the
    // address the user gave it.
    lcl_selectInCell(pView, 0, 0);

    ScViewData& rViewData = pView->GetViewData();
    EditView* pEditView = rViewData.GetEditView(rViewData.GetEditActivePart());
    CPPUNIT_ASSERT(pEditView);
    CPPUNIT_ASSERT_EQUAL(sal_Int32(11), pEditView->getEditEngine().GetTextLen(0));

    const std::vector<EFieldInfo> aFieldInfos = pEditView->getEditEngine().GetFieldInfo(0);
    CPPUNIT_ASSERT_EQUAL(size_t(1), aFieldInfos.size());
    CPPUNIT_ASSERT(aFieldInfos[0].bTextIsSpanned);
    CPPUNIT_ASSERT_EQUAL(u"LibreOffice"_ustr, aFieldInfos[0].aCurrentText);
    auto pURLField = dynamic_cast<const SvxURLField*>(aFieldInfos[0].pFieldItem->GetField());
    CPPUNIT_ASSERT(pURLField);
    CPPUNIT_ASSERT_EQUAL(u"http://www.libreoffice.org/"_ustr, pURLField->GetURL());

    // Committing the edit keeps the link, with the text the user gave it.
    ScModule::get()->InputEnterHandler();
    CPPUNIT_ASSERT_EQUAL(u"[LibreOffice](http://www.libreoffice.org/)"_ustr,
                         lcl_getCellTextWithLinks(*pDoc, aA1));
}

CPPUNIT_TEST_FIXTURE(ScTiledRenderingTest, testPasteURLOverHyperlinkAddressReplacesIt)
{
    // Pasting an address over the selected address of a hyperlink cell puts the pasted address in
    // the cell, so the cell shows the new address and links to it.
    ScModelObj* pModelObj = createDoc("empty.ods");
    ScTabViewShell* pView = dynamic_cast<ScTabViewShell*>(SfxViewShell::Current());
    CPPUNIT_ASSERT(pView);
    ScDocument* pDoc = pModelObj->GetDocument();

    const ScAddress aA1(0, 0, 0);
    typeCharsInCell("https://www.example.com/", aA1.Col(), aA1.Row(), pView, pModelObj,
                    /*bInEdit*/ false, /*bCommit*/ true);
    pView->SetCursor(aA1.Col(), aA1.Row());

    lcl_selectInCell(pView, 0, 24);
    dispatchCommand(mxComponent, u".uno:SetHyperlink"_ustr,
                    lcl_hyperlinkArgs(u"https://www.example.com/"_ustr,
                                      u"https://www.example.com/"_ustr));
    ScModule::get()->InputEnterHandler();
    CPPUNIT_ASSERT_EQUAL(u"[https://www.example.com/](https://www.example.com/)"_ustr,
                         lcl_getCellTextWithLinks(*pDoc, aA1));

    // The whole address is selected and a new address is pasted over it.
    lcl_selectInCell(pView, 0, 24);
    ScViewData& rViewData = pView->GetViewData();
    EditView* pEditView = rViewData.GetEditView(rViewData.GetEditActivePart());
    CPPUNIT_ASSERT(pEditView);
    pEditView->GetClipboard()->setContents(
        new svt::OStringTransferable(u"https://www.collaboraoffice.com/"_ustr), {});
    dispatchCommand(mxComponent, u".uno:Paste"_ustr, {});
    ScModule::get()->InputEnterHandler();

    // Without the fix in place, this test would have failed with:
    // - Expected: [https://www.collaboraoffice.com/](https://www.collaboraoffice.com/)
    // - Actual  : [https://www.example.com/](https://www.example.com/)
    CPPUNIT_ASSERT_EQUAL(
        u"[https://www.collaboraoffice.com/](https://www.collaboraoffice.com/)"_ustr,
        lcl_getCellTextWithLinks(*pDoc, aA1));
}

CPPUNIT_TEST_FIXTURE(ScTiledRenderingTest, testPasteCopiedTextOverSelectionInCell)
{
    // Text copied from the cell being edited and pasted over a selection in that cell replaces the
    // selection.
    ScModelObj* pModelObj = createDoc("empty.ods");
    ScTabViewShell* pView = dynamic_cast<ScTabViewShell*>(SfxViewShell::Current());
    CPPUNIT_ASSERT(pView);
    ScDocument* pDoc = pModelObj->GetDocument();

    const ScAddress aA1(0, 0, 0);
    pView->SetCursor(aA1.Col(), aA1.Row());
    ScModule::get()->SetInputMode(SC_INPUT_TABLE);
    ScViewData& rViewData = pView->GetViewData();
    EditView* pEditView = rViewData.GetEditView(rViewData.GetEditActivePart());
    CPPUNIT_ASSERT(pEditView);
    pEditView->InsertText(u"Hello world"_ustr);

    pEditView->SetSelection(ESelection(0, 6, 0, 11));
    pEditView->Copy();
    pEditView->SetSelection(ESelection(0, 0, 0, 5));
    dispatchCommand(mxComponent, u".uno:Paste"_ustr, {});
    ScModule::get()->InputEnterHandler();

    CPPUNIT_ASSERT_EQUAL(u"world world"_ustr, pDoc->GetString(aA1));
}

namespace
{
// Double-clicks the document position given in twips, which starts the edit of the cell there.
void lcl_doubleClick(ScModelObj* pModelObj, int nX, int nY)
{
    pModelObj->postMouseEvent(COKitMouseEventType::BUTTONDOWN, nX, nY, /*count=*/1,
                              /*buttons=*/1, /*modifier=*/0);
    pModelObj->postMouseEvent(COKitMouseEventType::BUTTONUP, nX, nY, /*count=*/1,
                              /*buttons=*/1, /*modifier=*/0);
    pModelObj->postMouseEvent(COKitMouseEventType::BUTTONDOWN, nX, nY, /*count=*/2,
                              /*buttons=*/1, /*modifier=*/0);
    pModelObj->postMouseEvent(COKitMouseEventType::BUTTONUP, nX, nY, /*count=*/2,
                              /*buttons=*/1, /*modifier=*/0);
    Scheduler::ProcessEventsToIdle();
}
}

CPPUNIT_TEST_FIXTURE(ScTiledRenderingTest, testLaterViewEditsAutolinkedCellWiderThanItsWindow)
{
    // A cell holds words followed by a web address, the address as a hyperlink, and the text is
    // wider than the widest column. A view created after the cell got its content, at the same
    // zoom as the first view, shows the whole text on one line when it double-clicks the cell.
    ScModelObj* pModelObj = createDoc("empty.ods");
    ScTabViewShell* pView1 = dynamic_cast<ScTabViewShell*>(SfxViewShell::Current());
    CPPUNIT_ASSERT(pView1);
    ScDocument* pDoc = pModelObj->GetDocument();
    pModelObj->setClientZoom(256, 256, 3840, 3840);

    // Column A is as wide as a column can be, wider than the window a view is created with,
    // and the big font makes the text wider than the column.
    const ScAddress aA1(0, 0, 0);
    pDoc->SetColWidth(aA1.Col(), aA1.Tab(), MAX_COL_WIDTH);
    pDoc->SetRowHeight(aA1.Row(), aA1.Tab(), 4000);
    pDoc->ApplyAttr(aA1.Col(), aA1.Row(), aA1.Tab(),
                    SvxFontHeightItem(150 * 20, 100, ATTR_FONT_HEIGHT));

    typeCharsInCell("Blablabla blablabla blablabla blablabla www.example.com", aA1.Col(),
                    aA1.Row(), pView1, pModelObj, /*bInEdit*/ false, /*bCommit*/ true);
    CPPUNIT_ASSERT(lcl_getCellTextWithLinks(*pDoc, aA1)
                       .startsWith(u"Blablabla blablabla blablabla blablabla [www.example.com]("));
    // The first view sits on some other cell while the second one edits, and it has drawn
    // tiles, so its window spans the document.
    pView1->SetCursor(2, 4);
    getTile(pModelObj, 0, 0, 3840, 3840);

    // A second view joins at the same zoom and edits the cell. Its tiles are painted through
    // the window of the first view, so it never sizes its own window by painting.
    KitHelper::createView();
    ScTabViewShell* pView2 = dynamic_cast<ScTabViewShell*>(SfxViewShell::Current());
    CPPUNIT_ASSERT(pView2);
    CPPUNIT_ASSERT(pView2 != pView1);
    pModelObj->setClientZoom(256, 256, 3840, 3840);
    // A later layout pass of the frame, as the sidebar or a sheet switch causes, sizes the
    // windows of the view again.
    pView2->GetViewFrame().Resize(/*bForce*/ true);
    Scheduler::ProcessEventsToIdle();

    // The double click lands on the first word, in front of the address, so it starts an edit
    // rather than following the link.
    lcl_doubleClick(pModelObj, 100, 100);
    ScViewData& rViewData = pView2->GetViewData();
    EditView* pEditView = rViewData.GetEditView(rViewData.GetEditActivePart());
    CPPUNIT_ASSERT(pEditView);
    CPPUNIT_ASSERT_EQUAL(u"Blablabla blablabla blablabla blablabla www.example.com"_ustr,
                         pEditView->getEditEngine().GetText(0));

    // The edit area reaches into column B and the text stays on one line. Without the fix in
    // place, the area and the paper of the edit stopped at the window the view was created
    // with, the text wrapped there, and the address moved whole to a second line that the
    // one-row edit area does not show. This test would have failed with:
    // - Expected greater than: 0
    // - Actual  : 0
    CPPUNIT_ASSERT_GREATER(aA1.Col(), rViewData.GetEditEndCol());
    CPPUNIT_ASSERT_EQUAL(sal_Int32(1), pEditView->getEditEngine().GetLineCount(0));
}

// The automatic font color of a shape being edited has to be resolved against the fill of
// that shape, not against the page background
CPPUNIT_TEST_FIXTURE(ScTiledRenderingTest, testShapeTextEditAutoColorOnDarkPage)
{
    // Register a dark scheme, so that .uno:ChangeTheme "Dark" gives a dark page background
    {
        svtools::EditableColorConfig aColorConfig;
        svtools::ColorConfigValue aValue;
        aValue.bIsVisible = true;
        aValue.nColor = Color(0x1c, 0x1c, 0x1c);
        aColorConfig.SetColorValue(svtools::DOCCOLOR, aValue);
        aColorConfig.AddScheme(u"Dark"_ustr);
    }
    ScModelObj* pModelObj = createDoc("shape.ods");

    // Give the document a dark page background
    cpo::uno::Sequence<beans::PropertyValue> aPropertyValues = comphelper::InitPropertySequence({
        { u"NewTheme"_ustr, cpo::uno::Any(u"Dark"_ustr) },
    });
    dispatchCommand(mxComponent, u".uno:ChangeTheme"_ustr, aPropertyValues);

    const ScViewData* pViewData = ScDocShell::GetViewData();
    CPPUNIT_ASSERT(pViewData);
    SdrPage* pDrawPage = pViewData->GetDocument().GetDrawLayer()->GetPage(0);
    SdrObject* pObject = pDrawPage->GetObj(0);
    CPPUNIT_ASSERT(pObject);

    // Fill the shape with white
    pObject->SetMergedItem(XFillStyleItem(drawing::FillStyle_SOLID));
    pObject->SetMergedItem(XFillColorItem(OUString(), COL_WHITE));

    SdrView* pView = pViewData->GetViewShell()->GetScDrawView();
    pView->SdrBeginTextEdit(pObject);
    CPPUNIT_ASSERT(pView->GetTextEditObject());

    // Render, so the text edit paint path picks the background to resolve the auto color against
    {
        size_t nCanvasSize = 1024;
        std::vector<unsigned char> aPixmap(nCanvasSize * nCanvasSize * 4, 0);
        ScopedVclPtrInstance<VirtualDevice> xDevice(DeviceFormat::WITHOUT_ALPHA);
        xDevice->SetBackground(Wallpaper(COL_TRANSPARENT));
        xDevice->SetOutputSizePixelScaleOffsetAndKitBuffer(Size(nCanvasSize, nCanvasSize), 1.0,
                                                           Point(), aPixmap.data());
        pModelObj->paintTile(*xDevice, nCanvasSize, nCanvasSize, 0, 0, 15360, 7680);
    }

    // Without the accompanying fix this was COL_WHITE, i.e. white text on the white shape while
    // the shape was edited, turning dark only once text edit ended
    CPPUNIT_ASSERT_EQUAL(COL_BLACK, pView->GetTextEditOutliner()->GetEditEngine().GetAutoColor());
    pView->SdrEndTextEdit();
}

CPPUNIT_TEST_FIXTURE(ScTiledRenderingTest, testTextBoxTextPaintedOnce)
{
    ScModelObj* pModelObj = createDoc("shape-textbox.ods");
    const ScViewData* pViewData = ScDocShell::GetViewData();
    CPPUNIT_ASSERT(pViewData);
    SdrObject* pObject = pViewData->GetDocument().GetDrawLayer()->GetPage(0)->GetObj(0);
    CPPUNIT_ASSERT(pObject);

    // Fill the shape with white
    pObject->SetMergedItem(XFillStyleItem(drawing::FillStyle_SOLID));
    pObject->SetMergedItem(XFillColorItem(OUString(), COL_WHITE));

    SdrView* pView = pViewData->GetViewShell()->GetScDrawView();
    pView->SdrBeginTextEdit(pObject);
    OutlinerView* pOutlinerView = pView->GetTextEditOutlinerView();
    CPPUNIT_ASSERT(pOutlinerView);

    // Clear the edited text, so only the shape's own text could show up on the tile
    pOutlinerView->SelectRange(0, pOutlinerView->GetOutliner().GetParagraphCount());
    pOutlinerView->InsertText(OUString());

    Bitmap aBitmap = getTile(pModelObj, 0, 0, 3840, 3840);
    BitmapScopedReadAccess pAccess(aBitmap);
    bool bTextOnTile(false);
    for (tools::Long nY = 8; nY < 248 && !bTextOnTile; ++nY)
    {
        for (tools::Long nX = 8; nX < 248 && !bTextOnTile; ++nX)
            bTextOnTile = Color(pAccess->GetPixel(nY, nX)) != COL_WHITE;
    }

    // Without the fix the shape's own text was still painted on the tile
    CPPUNIT_ASSERT(!bTextOnTile);
    pView->SdrEndTextEdit();
}

// This lives apart from the other tile tests because rendering a document with a chart
// leaves a shell of the chart behind, which upsets tests that ask for the render state
// of the current view afterwards.
// In dark mode a chart that has no background of its own follows the dark document
// background, the same as the sheet around it does.
CPPUNIT_TEST_FIXTURE(ScTiledRenderingTest, testChartBackgroundFollowsDarkMode)
{
    const Color aDarkColor(0x1c, 0x1c, 0x1c);
    {
        svtools::EditableColorConfig aColorConfig;
        svtools::ColorConfigValue aValue;
        aValue.bIsVisible = true;
        aValue.nColor = aDarkColor;
        aColorConfig.SetColorValue(svtools::DOCCOLOR, aValue);
        aColorConfig.AddScheme(u"DarkTest"_ustr);
    }

    // The chart of this document sits at the top left corner of the sheet and is bigger than
    // the tile rendered below, so the whole tile is chart
    ScModelObj* pModelObj = createDoc("chart.ods");
    ScTestViewCallback aView;
    const OUString aOldScheme(svtools::EditableColorConfig().GetCurrentSchemeName());
    comphelper::ScopeGuard aRestoreScheme([this, aOldScheme] {
        dispatchCommand(
            mxComponent, u".uno:ChangeTheme"_ustr,
            comphelper::InitPropertySequence({ { u"NewTheme"_ustr, cpo::uno::Any(aOldScheme) } }));
    });
    dispatchCommand(
        mxComponent, u".uno:ChangeTheme"_ustr,
        comphelper::InitPropertySequence({ { u"NewTheme"_ustr, cpo::uno::Any(u"DarkTest"_ustr) } }));

    // The rest of the test says nothing unless the document background really is dark now
    const SfxViewShell* pViewShell = SfxViewShell::Current();
    CPPUNIT_ASSERT(pViewShell);
    CPPUNIT_ASSERT_EQUAL(aDarkColor, pViewShell->GetColorConfigColor(svtools::DOCCOLOR));

    Bitmap aBitmap = getTile(pModelObj, 0, 0, 3840, 3840);
    BitmapScopedReadAccess pAccess(aBitmap);

    // Without the accompanying fix the automatic background of the chart was not resolved for
    // the rendering view, so the chart stayed light while the sheet around it went dark
    CPPUNIT_ASSERT_EQUAL(aDarkColor, Color(pAccess->GetPixel(5, 5)));
}

// This lives next to testChartBackgroundFollowsDarkMode() for the same reason, rendering a
// document with a chart leaves a shell of the chart behind.
// The automatic font color of a chart is chosen for contrast against the background it sits
// on, which for a chart with no background of its own is the document background of the view.
// A session renders the document before the theme of its view arrives, so what the first
// render made of an automatic color must not be what every later render gets.
CPPUNIT_TEST_FIXTURE(ScTiledRenderingTest, testChartTextFollowsDarkMode)
{
    const Color aDarkColor(0x1c, 0x1c, 0x1c);
    const OUString aOldScheme(svtools::EditableColorConfig().GetCurrentSchemeName());
    {
        // Add a dark scheme, but leave the one the document is loaded with in charge
        svtools::EditableColorConfig aColorConfig;
        svtools::ColorConfigValue aValue;
        aValue.bIsVisible = true;
        aValue.nColor = aDarkColor;
        aColorConfig.SetColorValue(svtools::DOCCOLOR, aValue);
        aColorConfig.AddScheme(u"DarkTest"_ustr);
        aColorConfig.LoadScheme(aOldScheme);
    }

    // The chart of this document sits at the top left corner of the sheet and is bigger than
    // the tile rendered below, so the whole tile is chart
    ScModelObj* pModelObj = createDoc("chart.ods");
    ScTestViewCallback aView;
    comphelper::ScopeGuard aRestoreScheme([this, aOldScheme] {
        dispatchCommand(
            mxComponent, u".uno:ChangeTheme"_ustr,
            comphelper::InitPropertySequence({ { u"NewTheme"_ustr, cpo::uno::Any(aOldScheme) } }));
    });

    // Render it once before the view has a theme, as a session does
    getTile(pModelObj, 0, 0, 3840, 3840);

    dispatchCommand(
        mxComponent, u".uno:ChangeTheme"_ustr,
        comphelper::InitPropertySequence({ { u"NewTheme"_ustr, cpo::uno::Any(u"DarkTest"_ustr) } }));

    // The rest of the test says nothing unless the document background really is dark now
    const SfxViewShell* pViewShell = SfxViewShell::Current();
    CPPUNIT_ASSERT(pViewShell);
    CPPUNIT_ASSERT_EQUAL(aDarkColor, pViewShell->GetColorConfigColor(svtools::DOCCOLOR));

    Bitmap aBitmap = getTile(pModelObj, 0, 0, 3840, 3840);
    BitmapScopedReadAccess pAccess(aBitmap);

    // The top left corner of the chart holds the topmost label of the value axis and nothing
    // else, so a pixel that is not the dark background there is the text
    bool bLightText(false);
    for (tools::Long nY = 0; nY < 90 && !bLightText; ++nY)
    {
        for (tools::Long nX = 0; nX < 120 && !bLightText; ++nX)
            bLightText = Color(pAccess->GetPixel(nY, nX)).IsBright();
    }

    // Without the accompanying fix the text kept the color the first render had picked for it,
    // so the chart of a dark sheet was labelled in black
    CPPUNIT_ASSERT(bLightText);
}

// The automatic font color of a chart is chosen for contrast against the chart area when the chart
// has a fill of its own, whatever the document background of the view is.
CPPUNIT_TEST_FIXTURE(ScTiledRenderingTest, testChartTextOnWhiteChartAreaInDarkMode)
{
    const Color aDarkColor(0x1c, 0x1c, 0x1c);
    {
        svtools::EditableColorConfig aColorConfig;
        svtools::ColorConfigValue aValue;
        aValue.bIsVisible = true;
        aValue.nColor = aDarkColor;
        aColorConfig.SetColorValue(svtools::DOCCOLOR, aValue);
        aColorConfig.AddScheme(u"DarkTest"_ustr);
    }

    // The chart area and the plot area of this chart are filled white, its text has the
    // automatic font color
    ScModelObj* pModelObj = createDoc("chart-white-area.xlsx");
    ScTestViewCallback aView;
    const OUString aOldScheme(svtools::EditableColorConfig().GetCurrentSchemeName());
    comphelper::ScopeGuard aRestoreScheme([this, aOldScheme] {
        dispatchCommand(
            mxComponent, u".uno:ChangeTheme"_ustr,
            comphelper::InitPropertySequence({ { u"NewTheme"_ustr, cpo::uno::Any(aOldScheme) } }));
    });
    dispatchCommand(mxComponent, u".uno:ChangeTheme"_ustr,
                    comphelper::InitPropertySequence(
                        { { u"NewTheme"_ustr, cpo::uno::Any(u"DarkTest"_ustr) } }));

    const SfxViewShell* pViewShell = SfxViewShell::Current();
    CPPUNIT_ASSERT(pViewShell);
    CPPUNIT_ASSERT_EQUAL(aDarkColor, pViewShell->GetColorConfigColor(svtools::DOCCOLOR));

    // The tile shows the chart area above the plot area, where the title is the only thing on the
    // white fill
    Bitmap aBitmap = getTile(pModelObj, 4056, 0, 3840, 3840);
    BitmapScopedReadAccess pAccess(aBitmap);
    bool bDarkText(false);
    // Row 0 is the border of the chart area
    for (tools::Long nY = 4; nY < pAccess->Height() && !bDarkText; ++nY)
    {
        for (tools::Long nX = 0; nX < pAccess->Width() && !bDarkText; ++nX)
            bDarkText = Color(pAccess->GetPixel(nY, nX)).IsDark();
    }

    // Without the accompanying fix the automatic font color was chosen against the dark
    // document background, so the title was white on the white chart area
    CPPUNIT_ASSERT(bDarkText);
}

// A dark document background is what the view of a session looks like, not what its paper
// looks like, so the automatic text color of a chart has to be picked for white when the
// target is a PDF rather than a view.
CPPUNIT_TEST_FIXTURE(ScTiledRenderingTest, testChartTextNotExportedDarkToPdf)
{
    const Color aDarkColor(0x1c, 0x1c, 0x1c);
    const OUString aOldScheme(svtools::EditableColorConfig().GetCurrentSchemeName());
    {
        svtools::EditableColorConfig aColorConfig;
        svtools::ColorConfigValue aValue;
        aValue.bIsVisible = true;
        aValue.nColor = aDarkColor;
        aColorConfig.SetColorValue(svtools::DOCCOLOR, aValue);
        aColorConfig.AddScheme(u"DarkTest"_ustr);
        aColorConfig.LoadScheme(aOldScheme);
    }

    ScModelObj* pModelObj = createDoc("chart.ods");
    ScTestViewCallback aView;
    comphelper::ScopeGuard aRestoreScheme([this, aOldScheme] {
        dispatchCommand(
            mxComponent, u".uno:ChangeTheme"_ustr,
            comphelper::InitPropertySequence({ { u"NewTheme"_ustr, cpo::uno::Any(aOldScheme) } }));
    });
    dispatchCommand(
        mxComponent, u".uno:ChangeTheme"_ustr,
        comphelper::InitPropertySequence({ { u"NewTheme"_ustr, cpo::uno::Any(u"DarkTest"_ustr) } }));

    const SfxViewShell* pViewShell = SfxViewShell::Current();
    CPPUNIT_ASSERT(pViewShell);
    CPPUNIT_ASSERT_EQUAL(aDarkColor, pViewShell->GetColorConfigColor(svtools::DOCCOLOR));

    // The session looks at the chart before it exports it
    getTile(pModelObj, 0, 0, 3840, 3840);

    cpo::uno::Sequence<css::beans::PropertyValue> aArgs{
        comphelper::makePropertyValue(u"SynchronMode"_ustr, true),
        comphelper::makePropertyValue(u"URL"_ustr, maTempFile.GetURL())
    };
    dispatchCommand(mxComponent, u".uno:ExportDirectToPDF"_ustr, aArgs);

    std::shared_ptr<vcl::pdf::PDFium> pPDFium = vcl::pdf::PDFiumLibrary::get();
    if (!pPDFium)
        return;

    SvFileStream aPDFFile(maTempFile.GetURL(), StreamMode::READ);
    SvMemoryStream aMemory;
    aMemory.WriteStream(aPDFFile);
    std::unique_ptr<vcl::pdf::PDFiumDocument> pPdfDocument
        = pPDFium->openDocument(aMemory.GetData(), aMemory.GetSize(), OString());
    CPPUNIT_ASSERT(pPdfDocument);
    CPPUNIT_ASSERT(pPdfDocument->getPageCount() > 0);
    std::unique_ptr<vcl::pdf::PDFiumPage> pPage = pPdfDocument->openPage(0);
    CPPUNIT_ASSERT(pPage);

    // Without the accompanying fix the labels of the chart came out in the white the dark view
    // needs, so the paper had white text on white
    int nTexts(0);
    for (int nObject = 0; nObject < pPage->getObjectCount(); ++nObject)
    {
        std::unique_ptr<vcl::pdf::PDFiumPageObject> pPageObject = pPage->getObject(nObject);
        if (pPageObject->getType() != vcl::pdf::PDFPageObjectType::Text)
            continue;
        ++nTexts;
        CPPUNIT_ASSERT_EQUAL(COL_BLACK, pPageObject->getFillColor());
    }

    // and the assert above says nothing unless the chart labels really are in there
    CPPUNIT_ASSERT(nTexts > 0);
}

CPPUNIT_TEST_FIXTURE(ScTiledRenderingTest, testPasteShapeAtCellCursor)
{
    // A shape copied and then pasted with the cell cursor further down the sheet lands at the
    // cursor, not back on top of the shape it was copied from.
    ScModelObj* pModelObj = createDoc("shape-paste-position.fods");
    ScTabViewShell* pView = dynamic_cast<ScTabViewShell*>(SfxViewShell::Current());
    CPPUNIT_ASSERT(pView);
    ScDocument* pDoc = pModelObj->GetDocument();

    ScDrawLayer* pDrawLayer = pDoc->GetDrawLayer();
    CPPUNIT_ASSERT(pDrawLayer);
    SdrPage* pPage = pDrawLayer->GetPage(0);
    CPPUNIT_ASSERT(pPage);
    CPPUNIT_ASSERT_EQUAL(size_t(1), pPage->GetObjCount());
    const tools::Rectangle aSourceRectangle = pPage->GetObj(0)->GetSnapRect();

    ScDrawView* pDrawView = pView->GetScDrawView();
    CPPUNIT_ASSERT(pDrawView);
    pDrawView->MarkObj(pPage->GetObj(0), pDrawView->GetSdrPageView());
    Scheduler::ProcessEventsToIdle();
    dispatchCommand(mxComponent, u".uno:Copy"_ustr, {});

    // Use a large enough row so that the gridofffset errors are noticible.
    pDrawView->UnmarkAllObj();
    const SCROW nTargetRow = 1999;
    pView->SetCursor(0, nTargetRow);
    Scheduler::ProcessEventsToIdle();

    dispatchCommand(mxComponent, u".uno:Paste"_ustr, {});
    Scheduler::ProcessEventsToIdle();

    CPPUNIT_ASSERT_EQUAL(size_t(2), pPage->GetObjCount());
    const tools::Rectangle aPastedRectangle = pPage->GetObj(1)->GetSnapRect();

    // The copy is clear of the original, which it used to sit exactly on top of.
    CPPUNIT_ASSERT_GREATER(aSourceRectangle.Bottom(), aPastedRectangle.Top());

    // TopLeft of target cell should match the pasted rectangle's TopLeft.
    const tools::Rectangle aTargetCell = pDoc->GetMMRect(0, nTargetRow, 0, nTargetRow, 0);
    CPPUNIT_ASSERT_DOUBLES_EQUAL(double(aTargetCell.Top()), double(aPastedRectangle.Top()), 2.0);
    CPPUNIT_ASSERT_DOUBLES_EQUAL(double(aTargetCell.Left()), double(aPastedRectangle.Left()), 2.0);
}

// A formula written in US English syntax has to reach the cell whatever language the
// view is in, and come back out in the language of the view.
CPPUNIT_TEST_FIXTURE(ScTiledRenderingTest, testSetCellFormulaReadsEnglish)
{
    ScModelObj* pModelObj = createDoc("empty.ods");
    ScDocShell* pDocSh = dynamic_cast<ScDocShell*>(pModelObj->GetEmbeddedObject());
    CPPUNIT_ASSERT(pDocSh);
    ScDocument& rDoc = pDocSh->GetDocument();

    rDoc.SetValue(ScAddress(0, 0, 0), 2.0);
    rDoc.SetValue(ScAddress(0, 1, 0), 3.0);

    // A German view separates formula arguments with a semicolon. Re-reading the formula
    // options is what picks the separators of the new locale up.
    SfxViewShell* pView = SfxViewShell::Current();
    CPPUNIT_ASSERT(pView);
    pView->SetKitLocale(u"de-DE"_ustr);
    pDocSh->SetFormulaOptions(ScModule::get()->GetFormulaOptions());

    cpo::uno::Sequence<beans::PropertyValue> aArgs(comphelper::InitPropertySequence(
        { { u"Cell"_ustr, cpo::uno::Any(u"C1"_ustr) },
          { u"Formula"_ustr, cpo::uno::Any(u"=SUM(A1,A2)"_ustr) } }));
    dispatchCommand(mxComponent, u".uno:SetCellFormula"_ustr, aArgs);
    Scheduler::ProcessEventsToIdle();

    const ScAddress aTarget(2, 0, 0);
    CPPUNIT_ASSERT_EQUAL(u"5"_ustr, rDoc.GetString(aTarget));
    CPPUNIT_ASSERT_EQUAL(5.0, rDoc.GetValue(aTarget));

    const OUString aShown = rDoc.GetFormula(2, 0, 0);
    const OUString aMessage = "the German view shows: " + aShown;
    CPPUNIT_ASSERT_MESSAGE(OUStringToOString(aMessage, RTL_TEXTENCODING_UTF8).getStr(),
                           aShown.indexOf(';') >= 0);
}

// A protected sheet stays protected: the command refuses the cell the user could not
// have typed into either.
CPPUNIT_TEST_FIXTURE(ScTiledRenderingTest, testSetCellFormulaRespectsProtection)
{
    ScModelObj* pModelObj = createDoc("empty.ods");
    ScDocShell* pDocSh = dynamic_cast<ScDocShell*>(pModelObj->GetEmbeddedObject());
    CPPUNIT_ASSERT(pDocSh);
    ScDocument& rDoc = pDocSh->GetDocument();

    ScTableProtection aProtection;
    aProtection.setProtected(true);
    rDoc.SetTabProtection(0, &aProtection);

    cpo::uno::Sequence<beans::PropertyValue> aArgs(comphelper::InitPropertySequence(
        { { u"Cell"_ustr, cpo::uno::Any(u"D4"_ustr) },
          { u"Formula"_ustr, cpo::uno::Any(u"=1+1"_ustr) } }));
    dispatchCommand(mxComponent, u".uno:SetCellFormula"_ustr, aArgs);
    Scheduler::ProcessEventsToIdle();

    CPPUNIT_ASSERT_EQUAL(CELLTYPE_NONE, rDoc.GetCellType(ScAddress(3, 3, 0)));
}

CPPUNIT_TEST_FIXTURE(ScTiledRenderingTest, testExportKeepsCondFormatTilesValid)
{
    // Downloading a copy of a sheet must leave the other collaborators' tiles alone.
    ScModelObj* pModelObj = createDoc("empty.ods");
    CPPUNIT_ASSERT(pModelObj);
    ScDocument* pDoc = pModelObj->GetDocument();
    CPPUNIT_ASSERT(pDoc);

    // A condition comparing against a plain number holds no formula cell and no
    // relative reference, so a recalculation has nothing to redo for it.
    const ScRange aCondFormatRange(0, 0, 0, 3, 20, 0);
    auto pFormat = std::make_unique<ScConditionalFormat>(1, *pDoc);
    pFormat->SetRange(ScRangeList(aCondFormatRange));
    pFormat->AddEntry(new ScCondFormatEntry(ScConditionMode::Greater, u"5"_ustr, u""_ustr, *pDoc,
                                            ScAddress(0, 0, 0), ScResId(STR_STYLENAME_RESULT)));
    const sal_uInt32 nKey = pDoc->AddCondFormat(std::move(pFormat), 0);
    pDoc->AddCondFormatData(ScRangeList(aCondFormatRange), 0, nKey);
    Scheduler::ProcessEventsToIdle();

    ScTestViewCallback aView;
    aView.ClearAllInvalids();

    // The xlsx filter forces a calculation pass per sheet, which walks the
    // conditional formats. This is the "Download as xlsx" path.
    save(TestFilter::XLSX);
    Scheduler::ProcessEventsToIdle();

    CPPUNIT_ASSERT_EQUAL_MESSAGE("Exporting a copy must not invalidate tiles", size_t(0),
                                 aView.m_aInvalidations.size());
    CPPUNIT_ASSERT_MESSAGE("Exporting a copy must not flag a full-tile invalidation",
                           !aView.m_bFullInvalidateTiles);
    CPPUNIT_ASSERT_MESSAGE("Exporting a copy must not raise the tile-invalidate flag",
                           !aView.m_bInvalidateTiles);
}

// Puts the cell cursor on rAddress and returns the centre of that cell.
static Point lcl_cellCenter(const cpo::uno::Reference<css::lang::XComponent>& xComponent,
                            const ScTestViewCallback& rView, const OUString& rAddress)
{
    unotest::MacrosTest::dispatchCommand(
        xComponent, u".uno:GoToCell"_ustr,
        { comphelper::makePropertyValue(u"ToPoint"_ustr, rAddress) });
    return rView.m_aCellCursorBounds.Center();
}

static void lcl_select(const cpo::uno::Reference<css::lang::XComponent>& xComponent,
                       const OUString& rRange)
{
    unotest::MacrosTest::dispatchCommand(
        xComponent, u".uno:GoToCell"_ustr,
        { comphelper::makePropertyValue(u"ToPoint"_ustr, rRange) });
    Scheduler::ProcessEventsToIdle();
}

CPPUNIT_TEST_FIXTURE(ScTiledRenderingTest, testDragDropInsertWholeColumn)
{
    // Given a document where row 1 holds A to F, each letter in the column of that name:
    ScModelObj* pModelObj = createDoc("column_drag.fods");
    ScTestViewCallback aView;
    Point aFrom = lcl_cellCenter(mxComponent, aView, u"$B$1"_ustr);
    Point aTo = lcl_cellCenter(mxComponent, aView, u"$E$1"_ustr);
    lcl_select(mxComponent, u"$B:$B"_ustr);

    // When Alt-dragging the whole column B from the middle of B1 to the middle of E1, so the
    // first move already leaves column B:
    lcl_drag(pModelObj, aFrom, aTo, KEY_MOD2);

    // Then column B moves in front of column E:
    // Without the fix in place, this test would have failed with:
    // - Expected: ACDBEF
    // - Actual  : ABCDEF
    ScDocument* pDoc = pModelObj->GetDocument();
    OUString aRow;
    for (SCCOL nCol = 0; nCol < 6; ++nCol)
        aRow += pDoc->GetString(ScAddress(nCol, 0, 0));
    CPPUNIT_ASSERT_EQUAL(u"ACDBEF"_ustr, aRow);
}

CPPUNIT_TEST_FIXTURE(ScTiledRenderingTest, testCommandClickAddsCellToSelection)
{
    // Given a document where A1 is selected:
    ScModelObj* pModelObj = createDoc("cell_drag.fods");
    ScTestViewCallback aView;
    Point aFirst = lcl_cellCenter(mxComponent, aView, u"$A$1"_ustr);
    Point aSecond = lcl_cellCenter(mxComponent, aView, u"$C$3"_ustr);
    pModelObj->postMouseEvent(COKitMouseEventType::BUTTONDOWN, aFirst.getX(), aFirst.getY(), 1,
                              MOUSE_LEFT, 0);
    pModelObj->postMouseEvent(COKitMouseEventType::BUTTONUP, aFirst.getX(), aFirst.getY(), 1,
                              MOUSE_LEFT, 0);
    Scheduler::ProcessEventsToIdle();

    // When clicking C3 with the macOS Command key, which a kit client sends as KEY_MOD3:
    pModelObj->postMouseEvent(COKitMouseEventType::BUTTONDOWN, aSecond.getX(), aSecond.getY(), 1,
                              MOUSE_LEFT, KEY_MOD3);
    pModelObj->postMouseEvent(COKitMouseEventType::BUTTONUP, aSecond.getX(), aSecond.getY(), 1,
                              MOUSE_LEFT, KEY_MOD3);
    Scheduler::ProcessEventsToIdle();

    // Then A1 and C3 are both selected, and the cells between them are not, the same as with Ctrl:
    ScTabViewShell* pView = dynamic_cast<ScTabViewShell*>(SfxViewShell::Current());
    CPPUNIT_ASSERT(pView);
    const ScMarkData& rMark = pView->GetViewData().GetMarkData();
    CPPUNIT_ASSERT(rMark.IsCellMarked(0, 0));
    CPPUNIT_ASSERT(rMark.IsCellMarked(2, 2));
    CPPUNIT_ASSERT(!rMark.IsCellMarked(1, 1));
}

CPPUNIT_TEST_FIXTURE(ScTiledRenderingTest, testDragDropCopyCommand)
{
    // Given a document with A1=A and D1=E:
    ScModelObj* pModelObj = createDoc("cell_drag.fods");
    ScTestViewCallback aView;
    Point aFrom = lcl_cellCenter(mxComponent, aView, u"$A$1"_ustr);
    Point aTo = lcl_cellCenter(mxComponent, aView, u"$D$1"_ustr);
    lcl_select(mxComponent, u"$A$1:$B$2"_ustr);

    // When dragging A1:B2 to D1 with the macOS Command key, which a kit client sends as KEY_MOD3:
    lcl_drag(pModelObj, aFrom, aTo, KEY_MOD3);

    // Then A1:B2 is copied, the same as with Ctrl:
    // Without the fix in place, this test would have failed with:
    // - Expected: A
    // - Actual  :
    ScDocument* pDoc = pModelObj->GetDocument();
    CPPUNIT_ASSERT_EQUAL(u"A"_ustr, pDoc->GetString(ScAddress(0, 0, 0)));
    CPPUNIT_ASSERT_EQUAL(u"A"_ustr, pDoc->GetString(ScAddress(3, 0, 0)));
}

CPPUNIT_TEST_FIXTURE(ScTiledRenderingTest, testDragDropCopyPointer)
{
    // Given a document with A1:B2 filled and selected:
    ScModelObj* pModelObj = createDoc("cell_drag.fods");
    ScTestViewCallback aView;
    Point aFrom = lcl_cellCenter(mxComponent, aView, u"$A$1"_ustr);
    Point aTo = lcl_cellCenter(mxComponent, aView, u"$D$1"_ustr);
    lcl_select(mxComponent, u"$A$1:$B$2"_ustr);
    ScTabViewShell* pViewShell = dynamic_cast<ScTabViewShell*>(SfxViewShell::Current());
    CPPUNIT_ASSERT(pViewShell);
    vcl::Window* pGridWindow = pViewShell->GetViewData().GetActiveWin();
    const PointerStyle ePointerBefore = pGridWindow->GetPointer();
    aView.m_aMousePointers.clear();

    // When Ctrl-dragging the selection to D1:
    lcl_drag(pModelObj, aFrom, aTo, KEY_MOD1);

    // Then the pointer shows a copy while dragging, and is back as it was after the drop.
    // Without the fix in place, this test would have failed, as the pointer did not change.
    CPPUNIT_ASSERT(std::find(aView.m_aMousePointers.begin(), aView.m_aMousePointers.end(), "copy")
                   != aView.m_aMousePointers.end());
    CPPUNIT_ASSERT_EQUAL(ePointerBefore, pGridWindow->GetPointer());
}

CPPUNIT_TEST_FIXTURE(ScTiledRenderingTest, testDragDropRefusedPointer)
{
    // Given a document with A1:B1 filled and selected:
    ScModelObj* pModelObj = createDoc("cell_drag.fods");
    ScTestViewCallback aView;
    Point aFrom = lcl_cellCenter(mxComponent, aView, u"$A$1"_ustr);
    Point aTo = lcl_cellCenter(mxComponent, aView, u"$B$1"_ustr);
    lcl_select(mxComponent, u"$A$1:$B$1"_ustr);
    aView.m_aMousePointers.clear();

    // When Alt-dragging it onto B1, an insert that overlaps its own source, which Calc refuses:
    lcl_drag(pModelObj, aFrom, aTo, KEY_MOD2);

    // Then the pointer shows that the drop is not allowed.
    // Without the fix in place, this test would have failed, as the pointer did not change.
    CPPUNIT_ASSERT(
        std::find(aView.m_aMousePointers.begin(), aView.m_aMousePointers.end(), "not-allowed")
        != aView.m_aMousePointers.end());
}

CPPUNIT_TEST_FIXTURE(ScTiledRenderingTest, testDragDropMovePointer)
{
    // Given a document with A1:B2 filled and selected:
    ScModelObj* pModelObj = createDoc("cell_drag.fods");
    ScTestViewCallback aView;
    Point aFrom = lcl_cellCenter(mxComponent, aView, u"$A$1"_ustr);
    Point aTo = lcl_cellCenter(mxComponent, aView, u"$D$1"_ustr);
    lcl_select(mxComponent, u"$A$1:$B$2"_ustr);
    aView.m_aMousePointers.clear();

    // When dragging the selection to D1 without a modifier:
    lcl_drag(pModelObj, aFrom, aTo, 0);

    // Then the pointer shows a move while dragging.
    // Without the fix in place, this test would have failed, as the client got the default pointer.
    CPPUNIT_ASSERT(std::find(aView.m_aMousePointers.begin(), aView.m_aMousePointers.end(), "move")
                   != aView.m_aMousePointers.end());
}

CPPUNIT_TEST_FIXTURE(ScTiledRenderingTest, testPaintOtherSheetKeepsSelection)
{
    // Given a document where A1:A2 of the second sheet is selected:
    ScModelObj* pModelObj = createDoc("two_sheets.ods");
    ScTestViewCallback aView;
    lcl_select(mxComponent, u"$Sheet2.$A$1:$A$2"_ustr);
    ScTabViewShell* pView = dynamic_cast<ScTabViewShell*>(SfxViewShell::Current());
    CPPUNIT_ASSERT(pView);
    ScViewData& rViewData = pView->GetViewData();
    CPPUNIT_ASSERT_EQUAL(SCTAB(1), rViewData.GetTabNumber());

    // When a tile of the first sheet is painted, which switches the view there and back:
    pModelObj->setPart(0, /*bAllowChangeFocus=*/false);
    pModelObj->setPart(1, /*bAllowChangeFocus=*/false);
    Scheduler::ProcessEventsToIdle();

    // Then the selection is still A1:A2 of the second sheet.
    // Without the fix in place, this test would have failed, as nothing was selected any more.
    const ScMarkData& rMark = rViewData.GetMarkData();
    CPPUNIT_ASSERT(rMark.IsMarked());
    CPPUNIT_ASSERT_EQUAL(ScRange(0, 0, 1, 0, 1, 1), rMark.GetMarkArea());
}

CPPUNIT_TEST_FIXTURE(ScTiledRenderingTest, testCreateShapeInRectangle)
{
    // A shape dragged out in the client is made in its rectangle, not in the default size in the
    // middle of what the client shows.
    createDoc("empty.ods");
    ScViewData* pViewData = ScDocShell::GetViewData();
    CPPUNIT_ASSERT(pViewData);

    cpo::uno::Sequence<beans::PropertyValue> aArgs(comphelper::InitPropertySequence({
        { u"X"_ustr, cpo::uno::Any(sal_Int32(1500)) },
        { u"Y"_ustr, cpo::uno::Any(sal_Int32(1000)) },
        { u"Width"_ustr, cpo::uno::Any(sal_Int32(4000)) },
        { u"Height"_ustr, cpo::uno::Any(sal_Int32(3000)) },
    }));
    dispatchCommand(mxComponent, u".uno:BasicShapes.rectangle"_ustr, aArgs);

    SdrPage* pDrawPage = pViewData->GetDocument().GetDrawLayer()->GetPage(0);
    CPPUNIT_ASSERT_EQUAL(size_t(1), pDrawPage->GetObjCount());
    SdrObject* pShape = pDrawPage->GetObj(0);
    CPPUNIT_ASSERT_EQUAL(SdrObjKind::CustomShape, pShape->GetObjIdentifier());
    const tools::Rectangle aRectangle = pShape->GetLogicRect();
    CPPUNIT_ASSERT_EQUAL(o3tl::convert(1500, o3tl::Length::twip, o3tl::Length::mm100),
                         static_cast<sal_Int64>(aRectangle.Left()));
    CPPUNIT_ASSERT_EQUAL(o3tl::convert(1000, o3tl::Length::twip, o3tl::Length::mm100),
                         static_cast<sal_Int64>(aRectangle.Top()));
    CPPUNIT_ASSERT_EQUAL(o3tl::convert(4000, o3tl::Length::twip, o3tl::Length::mm100),
                         static_cast<sal_Int64>(aRectangle.GetWidth()));
    CPPUNIT_ASSERT_EQUAL(o3tl::convert(3000, o3tl::Length::twip, o3tl::Length::mm100),
                         static_cast<sal_Int64>(aRectangle.GetHeight()));

    // The new shape is the selection, and one undo step takes it away.
    const SdrMarkList& rMarkList = pViewData->GetViewShell()->GetScDrawView()->GetMarkedObjectList();
    CPPUNIT_ASSERT_EQUAL(size_t(1), rMarkList.GetMarkCount());
    CPPUNIT_ASSERT_EQUAL(pShape, rMarkList.GetMark(0)->GetMarkedSdrObj());
    dispatchCommand(mxComponent, u".uno:Undo"_ustr, {});
    CPPUNIT_ASSERT_EQUAL(size_t(0), pDrawPage->GetObjCount());

    // A second shape of the same kind dragged out right after the first one is made too; the
    // request did not turn the active tool off.
    dispatchCommand(mxComponent, u".uno:BasicShapes.rectangle"_ustr, aArgs);
    dispatchCommand(mxComponent, u".uno:BasicShapes.rectangle"_ustr, aArgs);
    CPPUNIT_ASSERT_EQUAL(size_t(2), pDrawPage->GetObjCount());
}

CPPUNIT_TEST_FIXTURE(ScTiledRenderingTest, testShapeGhost)
{
    // The engine sends the preview of a shape, as in Impress, and leaves the document and the
    // drawing tool unchanged.
    ScModelObj* pModelObj = createDoc("empty.ods");
    ScViewData* pViewData = ScDocShell::GetViewData();
    CPPUNIT_ASSERT(pViewData);
    ScDocShell* pDocShell = pViewData->GetDocShell();
    const size_t nUndoCount = pDocShell->GetUndoManager()->GetUndoActionCount();
    const bool bModified = pDocShell->IsModified();

    auto commandValuesOf = [pModelObj](std::string_view aCommand) {
        tools::JsonWriter aWriter;
        static_cast<vcl::ITiledRenderable*>(pModelObj)->getCommandValues(
            aWriter, KitParsedCommand::parse(aCommand));
        std::stringstream aStream((std::string(aWriter.finishAndGetAsOString())));
        boost::property_tree::ptree aTree;
        boost::property_tree::read_json(aStream, aTree);
        return aTree.get_child("commandValues");
    };

    const boost::property_tree::ptree aValues
        = commandValuesOf(".uno:ShapeGhost?Shape=FlowChartShapes.flowchart-process");
    CPPUNIT_ASSERT_EQUAL(std::string("FlowChartShapes.flowchart-process"),
                         aValues.get<std::string>("shape"));
    CPPUNIT_ASSERT(aValues.get<sal_Int64>("width") > 0);
    CPPUNIT_ASSERT(aValues.get<sal_Int64>("height") > 0);
    const std::string aKey = aValues.get<std::string>("styleKey");
    CPPUNIT_ASSERT(!aKey.empty());
    const boost::property_tree::ptree& rEntry = aValues.get_child("objects").front().second;
    CPPUNIT_ASSERT(!rEntry.get_child("primitives").empty());

    // Asking for the key alone gives the key of the preview.
    CPPUNIT_ASSERT_EQUAL(aKey,
                         commandValuesOf(".uno:ShapeStyleKey").get<std::string>("styleKey"));

    CPPUNIT_ASSERT(
        commandValuesOf(".uno:ShapeGhost?Shape=BasicShapes.circle").get<bool>("asWideAsHigh"));

    // Other commands get no preview yet, so the browser shows the frame.
    const boost::property_tree::ptree aLine = commandValuesOf(".uno:ShapeGhost?Shape=MeasureLine");
    CPPUNIT_ASSERT_EQUAL(std::string("MeasureLine"), aLine.get<std::string>("shape"));
    CPPUNIT_ASSERT(!aLine.get_child_optional("objects"));

    SdrPage* pDrawPage = pViewData->GetDocument().GetDrawLayer()->GetPage(0);
    CPPUNIT_ASSERT_EQUAL(size_t(0), pDrawPage->GetObjCount());
    CPPUNIT_ASSERT_EQUAL(nUndoCount, pDocShell->GetUndoManager()->GetUndoActionCount());
    CPPUNIT_ASSERT_EQUAL(bModified, pDocShell->IsModified());
    CPPUNIT_ASSERT(pViewData->GetScDrawView()->GetCurrentObjIdentifier()
                   != SdrObjKind::CustomShape);
}

CPPUNIT_TEST_FIXTURE(ScTiledRenderingTest, testShapeStyleKey)
{
    // The browser keeps the shape previews while the style key stays the same, and the view gets
    // a changed key at once, as in Impress.
    ScModelObj* pModelObj = createDoc("empty.ods");
    ScTestViewCallback aView;
    ScViewData* pViewData = ScDocShell::GetViewData();
    CPPUNIT_ASSERT(pViewData);
    const auto styleKey = [pModelObj]() {
        tools::JsonWriter aWriter;
        static_cast<vcl::ITiledRenderable*>(pModelObj)->getCommandValues(
            aWriter, KitParsedCommand::parse(".uno:ShapeStyleKey"));
        std::stringstream aStream((std::string(aWriter.finishAndGetAsOString())));
        boost::property_tree::ptree aTree;
        boost::property_tree::read_json(aStream, aTree);
        return aTree.get<std::string>("commandValues.styleKey");
    };
    const auto toldKey = [&aView]() -> std::string {
        auto aState = aView.m_aStateChanges.find(".uno:ShapeStyleKey");
        return aState == aView.m_aStateChanges.end() ? std::string()
                                                     : aState->second.get<std::string>("state");
    };

    // The first key matches the key of a preview made after it, so the browser does not ask for
    // the preview again.
    const std::string aKey = styleKey();
    CPPUNIT_ASSERT(!aKey.empty());
    tools::JsonWriter aGhostWriter;
    static_cast<vcl::ITiledRenderable*>(pModelObj)->getCommandValues(
        aGhostWriter, KitParsedCommand::parse(".uno:ShapeGhost?Shape=BasicShapes.rectangle"));
    std::stringstream aGhostStream((std::string(aGhostWriter.finishAndGetAsOString())));
    boost::property_tree::ptree aGhost;
    boost::property_tree::read_json(aGhostStream, aGhost);
    CPPUNIT_ASSERT_EQUAL(aKey, aGhost.get<std::string>("commandValues.styleKey"));
    CPPUNIT_ASSERT_EQUAL(aKey, styleKey());

    // New shapes take the fill colour of the default style, so changing it changes the key.
    SfxStyleSheet* pStyle = pViewData->GetDocument().GetDrawLayer()->GetDefaultStyleSheet();
    CPPUNIT_ASSERT(pStyle);
    // The style may inherit its fill colour, so remember whether it has its own, to restore it
    // exactly.
    const SfxPoolItem* pFillColor = nullptr;
    const bool bOwnFillColor
        = pStyle->GetItemSet().GetItemState(XATTR_FILLCOLOR, false, &pFillColor)
          == SfxItemState::SET;
    const std::unique_ptr<SfxPoolItem> pOwnFillColor(bOwnFillColor ? pFillColor->Clone()
                                                                   : nullptr);
    pStyle->GetItemSet().Put(XFillColorItem(OUString(), COL_LIGHTMAGENTA));
    pStyle->Broadcast(SfxHint(SfxHintId::DataChanged));
    const std::string aChangedKey = styleKey();
    CPPUNIT_ASSERT(aKey != aChangedKey);
    // The view gets the new key without asking for it.
    CPPUNIT_ASSERT_EQUAL(aChangedKey, toldKey());

    // A change notification without a real change sends nothing.
    aView.m_aStateChanges.erase(".uno:ShapeStyleKey");
    pStyle->Broadcast(SfxHint(SfxHintId::DataChanged));
    CPPUNIT_ASSERT_EQUAL(std::string(), toldKey());

    // Restoring the fill colour gives the original key again.
    if (pOwnFillColor)
        pStyle->GetItemSet().Put(*pOwnFillColor);
    else
        pStyle->GetItemSet().ClearItem(XATTR_FILLCOLOR);
    pStyle->Broadcast(SfxHint(SfxHintId::DataChanged));
    CPPUNIT_ASSERT_EQUAL(aKey, styleKey());
    CPPUNIT_ASSERT_EQUAL(aKey, toldKey());
}

CPPUNIT_TEST_FIXTURE(ScTiledRenderingTest, testCreateTextBoxInRectangle)
{
    // A text box dragged out in the client is made in its rectangle and its text is edited. A
    // click makes a text box that grows in width with its text. The text command of Calc did not
    // take a rectangle, so nothing was made.
    createDoc("empty.ods");
    ScViewData* pViewData = ScDocShell::GetViewData();
    CPPUNIT_ASSERT(pViewData);
    ScDrawView* pDrawView = pViewData->GetViewShell()->GetScDrawView();

    cpo::uno::Sequence<beans::PropertyValue> aArgs(comphelper::InitPropertySequence({
        { u"X"_ustr, cpo::uno::Any(sal_Int32(1500)) },
        { u"Y"_ustr, cpo::uno::Any(sal_Int32(1000)) },
        { u"Width"_ustr, cpo::uno::Any(sal_Int32(4000)) },
        { u"Height"_ustr, cpo::uno::Any(sal_Int32(1500)) },
    }));
    dispatchCommand(mxComponent, u".uno:DrawText"_ustr, aArgs);

    SdrPage* pDrawPage = pViewData->GetDocument().GetDrawLayer()->GetPage(0);
    CPPUNIT_ASSERT_EQUAL(size_t(1), pDrawPage->GetObjCount());
    SdrObject* pText = pDrawPage->GetObj(0);
    CPPUNIT_ASSERT_EQUAL(SdrObjKind::Text, pText->GetObjIdentifier());
    const tools::Rectangle aRectangle = pText->GetLogicRect();
    CPPUNIT_ASSERT_EQUAL(o3tl::convert(1500, o3tl::Length::twip, o3tl::Length::mm100),
                         static_cast<sal_Int64>(aRectangle.Left()));
    CPPUNIT_ASSERT_EQUAL(o3tl::convert(1000, o3tl::Length::twip, o3tl::Length::mm100),
                         static_cast<sal_Int64>(aRectangle.Top()));
    CPPUNIT_ASSERT_EQUAL(o3tl::convert(4000, o3tl::Length::twip, o3tl::Length::mm100),
                         static_cast<sal_Int64>(aRectangle.GetWidth()));
    CPPUNIT_ASSERT(pDrawView->IsTextEdit());
    CPPUNIT_ASSERT_EQUAL(pText, static_cast<SdrObject*>(pDrawView->GetTextEditObject()));
    CPPUNIT_ASSERT(!pText->GetMergedItem(SDRATTR_TEXT_AUTOGROWWIDTH).GetValue());

    // A second text box, clicked, while the text of the first one is edited.
    pDrawView->GetTextEditOutlinerView()->InsertText(u"Hello"_ustr);
    cpo::uno::Sequence<beans::PropertyValue> aClickArgs(comphelper::InitPropertySequence({
        { u"X"_ustr, cpo::uno::Any(sal_Int32(1500)) },
        { u"Y"_ustr, cpo::uno::Any(sal_Int32(4000)) },
        { u"Width"_ustr, cpo::uno::Any(sal_Int32(90)) },
        { u"Height"_ustr, cpo::uno::Any(sal_Int32(90)) },
        { u"Grow"_ustr, cpo::uno::Any(true) },
    }));
    dispatchCommand(mxComponent, u".uno:DrawText"_ustr, aClickArgs);
    CPPUNIT_ASSERT_EQUAL(size_t(2), pDrawPage->GetObjCount());
    SdrObject* pClicked = pDrawPage->GetObj(1);
    CPPUNIT_ASSERT_EQUAL(SdrObjKind::Text, pClicked->GetObjIdentifier());
    CPPUNIT_ASSERT(pClicked->GetMergedItem(SDRATTR_TEXT_AUTOGROWWIDTH).GetValue());
    CPPUNIT_ASSERT_EQUAL(o3tl::convert(4000, o3tl::Length::twip, o3tl::Length::mm100),
                         static_cast<sal_Int64>(pClicked->GetLogicRect().Top()));
}

CPPUNIT_TEST_FIXTURE(ScTiledRenderingTest, testShapeTextEditTakesNoGridOffsetFromObjects)
{
    // A view that draws from the objects it holds places a shape where it is, so the text edited
    // in the shape is laid out where the shape shows its text. The edit took the grid offset of
    // the painted sheet, so its text and its caret moved away from the shape.
    comphelper::COKit::setCompatFlag(comphelper::COKit::Compat::scPrintTwipsMsgs);
    ScModelObj* pModelObj = createDoc("empty.ods");
    ScViewData* pViewData = ScDocShell::GetViewData();
    CPPUNIT_ASSERT(pViewData);
    pViewData->GetViewShell()->setDrawsFromObjects(true);

    cpo::uno::Sequence<beans::PropertyValue> aArgs(comphelper::InitPropertySequence({
        { u"X"_ustr, cpo::uno::Any(sal_Int32(1500)) },
        { u"Y"_ustr, cpo::uno::Any(sal_Int32(5000)) },
        { u"Width"_ustr, cpo::uno::Any(sal_Int32(4000)) },
        { u"Height"_ustr, cpo::uno::Any(sal_Int32(2000)) },
    }));
    dispatchCommand(mxComponent, u".uno:BasicShapes.rectangle"_ustr, aArgs);
    pModelObj->postKeyEvent(COKitKeyEventType::DOWN, 'H', 0);
    pModelObj->postKeyEvent(COKitKeyEventType::UP, 'H', 0);
    Scheduler::ProcessEventsToIdle();

    ScDrawView* pDrawView = pViewData->GetViewShell()->GetScDrawView();
    CPPUNIT_ASSERT(pDrawView->IsTextEdit());
    const tools::Rectangle aShape = pDrawView->GetTextEditObject()->GetLogicRect();
    const tools::Rectangle aEdit = pDrawView->GetTextEditOutlinerView()->GetOutputArea();
    // The shape has no text distances, so its single line spans the width of the shape and
    // stands in its middle. Without the fix the edit was 88 left and 34 above.
    CPPUNIT_ASSERT_DOUBLES_EQUAL(double(aShape.Left()), double(aEdit.Left()), 2.0);
    CPPUNIT_ASSERT_DOUBLES_EQUAL(double(aShape.Center().Y()), double(aEdit.Center().Y()), 2.0);
}

CPPUNIT_TEST_FIXTURE(ScTiledRenderingTest, testMouseSelectsShapeTextDrawnFromObjects)
{
    // Mouse selection in the edited text of a shape, in a view that draws from objects. The
    // shape is far down the sheet, where the grid offset is larger than a line of text.
    comphelper::COKit::setCompatFlag(comphelper::COKit::Compat::scPrintTwipsMsgs);
    ScModelObj* pModelObj = createDoc("empty.ods");
    ScViewData* pViewData = ScDocShell::GetViewData();
    CPPUNIT_ASSERT(pViewData);
    pViewData->GetViewShell()->setDrawsFromObjects(true);

    cpo::uno::Sequence<beans::PropertyValue> aArgs(comphelper::InitPropertySequence({
        { u"X"_ustr, cpo::uno::Any(sal_Int32(1500)) },
        { u"Y"_ustr, cpo::uno::Any(sal_Int32(180000)) },
        { u"Width"_ustr, cpo::uno::Any(sal_Int32(4000)) },
        { u"Height"_ustr, cpo::uno::Any(sal_Int32(2000)) },
    }));
    dispatchCommand(mxComponent, u".uno:BasicShapes.rectangle"_ustr, aArgs);
    for (int i = 0; i < 10; ++i)
    {
        pModelObj->postKeyEvent(COKitKeyEventType::DOWN, 'H', 0);
        pModelObj->postKeyEvent(COKitKeyEventType::UP, 'H', 0);
    }
    Scheduler::ProcessEventsToIdle();

    ScDrawView* pDrawView = pViewData->GetViewShell()->GetScDrawView();
    CPPUNIT_ASSERT(pDrawView->IsTextEdit());
    const tools::Rectangle aShape = pDrawView->GetTextEditObject()->GetLogicRect();
    const tools::Rectangle aEdit = pDrawView->GetTextEditOutlinerView()->GetOutputArea();
    const tools::Long nLineHeight
        = pDrawView->GetTextEditOutlinerView()->GetOutliner().GetTextHeight();

    // The single line stands in the middle of the shape, and the sheet shows it this far away.
    const Point aLineMiddle = aEdit.Center();
    basegfx::B2DVector aGridOffset;
    CPPUNIT_ASSERT(pDrawView->calculateGridOffsetForB2DRange(
        basegfx::B2DRange(aLineMiddle.X(), aLineMiddle.Y(), aLineMiddle.X(), aLineMiddle.Y()),
        aGridOffset));
    CPPUNIT_ASSERT_GREATER(double(nLineHeight), std::abs(aGridOffset.getY()));

    const Point aShown(aLineMiddle.X() + basegfx::fround<tools::Long>(aGridOffset.getX()),
                       aLineMiddle.Y() + basegfx::fround<tools::Long>(aGridOffset.getY()));
    const Point aFrom = o3tl::convert(Point(aShown.X() - 500, aShown.Y()), o3tl::Length::mm100,
                                      o3tl::Length::twip);
    const Point aTo = o3tl::convert(Point(aShown.X() + 500, aShown.Y()), o3tl::Length::mm100,
                                    o3tl::Length::twip);
    pModelObj->postMouseEvent(COKitMouseEventType::BUTTONDOWN, aFrom.X(), aFrom.Y(), 1, MOUSE_LEFT,
                              0);
    pModelObj->postMouseEvent(COKitMouseEventType::MOVE, aTo.X(), aTo.Y(), 1, MOUSE_LEFT, 0);
    pModelObj->postMouseEvent(COKitMouseEventType::BUTTONUP, aTo.X(), aTo.Y(), 1, MOUSE_LEFT, 0);
    Scheduler::ProcessEventsToIdle();

    // Without the fix the edit was over and the shape had moved.
    CPPUNIT_ASSERT(pDrawView->IsTextEdit());
    CPPUNIT_ASSERT(pDrawView->GetTextEditOutlinerView()->HasSelection());
    CPPUNIT_ASSERT_EQUAL(aShape, pDrawView->GetTextEditObject()->GetLogicRect());

    // A right click on the selected text keeps the edit too.
    const Point aMenu = o3tl::convert(aShown, o3tl::Length::mm100, o3tl::Length::twip);
    pModelObj->postMouseEvent(COKitMouseEventType::BUTTONDOWN, aMenu.X(), aMenu.Y(), 1,
                              MOUSE_RIGHT, 0);
    pModelObj->postMouseEvent(COKitMouseEventType::BUTTONUP, aMenu.X(), aMenu.Y(), 1, MOUSE_RIGHT,
                              0);
    Scheduler::ProcessEventsToIdle();
    CPPUNIT_ASSERT(pDrawView->IsTextEdit());
    CPPUNIT_ASSERT(pDrawView->GetTextEditOutlinerView()->HasSelection());
}

CPPUNIT_TEST_FIXTURE(ScTiledRenderingTest, testCreateLineBetweenPoints)
{
    // A line dragged out in the client is made between its two points, not in the default size in
    // the middle of what the client shows. A second line right after it is made too, and the
    // start of an arrow stays at its start.
    createDoc("empty.ods");
    ScViewData* pViewData = ScDocShell::GetViewData();
    CPPUNIT_ASSERT(pViewData);
    SdrPage* pDrawPage = nullptr;

    auto lineArgs = [](sal_Int32 nStartX, sal_Int32 nStartY, sal_Int32 nEndX, sal_Int32 nEndY) {
        return comphelper::InitPropertySequence({
            { u"StartX"_ustr, cpo::uno::Any(nStartX) },
            { u"StartY"_ustr, cpo::uno::Any(nStartY) },
            { u"EndX"_ustr, cpo::uno::Any(nEndX) },
            { u"EndY"_ustr, cpo::uno::Any(nEndY) },
        });
    };
    auto inMm100 = [](sal_Int32 nTwips) {
        return double(o3tl::convert(nTwips, o3tl::Length::twip, o3tl::Length::mm100));
    };
    // The start and the end of the line the object makes.
    auto pointsOf = [&pDrawPage](size_t nObject) {
        auto pPath = dynamic_cast<SdrPathObj*>(pDrawPage->GetObj(nObject));
        CPPUNIT_ASSERT(pPath);
        const basegfx::B2DPolygon aLine = pPath->GetPathPoly().getB2DPolygon(0);
        CPPUNIT_ASSERT_EQUAL(sal_uInt32(2), aLine.count());
        return std::make_pair(aLine.getB2DPoint(0), aLine.getB2DPoint(1));
    };

    dispatchCommand(mxComponent, u".uno:Line"_ustr, lineArgs(1500, 1000, 4500, 3000));
    pDrawPage = pViewData->GetDocument().GetDrawLayer()->GetPage(0);
    CPPUNIT_ASSERT_EQUAL(size_t(1), pDrawPage->GetObjCount());
    auto [aStart, aEnd] = pointsOf(0);
    CPPUNIT_ASSERT_EQUAL(inMm100(1500), aStart.getX());
    CPPUNIT_ASSERT_EQUAL(inMm100(1000), aStart.getY());
    CPPUNIT_ASSERT_EQUAL(inMm100(4500), aEnd.getX());
    CPPUNIT_ASSERT_EQUAL(inMm100(3000), aEnd.getY());

    dispatchCommand(mxComponent, u".uno:Line"_ustr, lineArgs(1500, 4000, 4500, 4000));
    CPPUNIT_ASSERT_EQUAL(size_t(2), pDrawPage->GetObjCount());

    // An arrow drawn from the right to the left keeps its start on the right.
    dispatchCommand(mxComponent, u".uno:LineArrowEnd"_ustr, lineArgs(4500, 5000, 1500, 5000));
    CPPUNIT_ASSERT_EQUAL(size_t(3), pDrawPage->GetObjCount());
    std::tie(aStart, aEnd) = pointsOf(2);
    CPPUNIT_ASSERT_EQUAL(inMm100(4500), aStart.getX());
    CPPUNIT_ASSERT_EQUAL(inMm100(1500), aEnd.getX());
}

// A tile paint triggers a recalc which resizes a dynamic array.  Shrinking a
// dynamic array removes formula cells, and the test catches any code that
// accidentally references pointers to the formula cells after they get
// deleted.
CPPUNIT_TEST_FIXTURE(ScTiledRenderingTest, testPaintTileResizesDynamicArray)
{
    ScModelObj* pModelObj = createDoc("empty.ods");
    CPPUNIT_ASSERT(pModelObj);
    ScDocument* pDoc = pModelObj->GetDocument();
    ScTabViewShell* pView = dynamic_cast<ScTabViewShell*>(SfxViewShell::Current());
    CPPUNIT_ASSERT(pView);

    auto enterData = [pView](SCCOL nCol, SCROW nRow, const OUString& rData) {
        pView->SetCursor(nCol, nRow);
        pView->EnterDataToCurrentCell(rData, true);
        Scheduler::ProcessEventsToIdle();
    };

    // Switch off the grid lines, so that only the text of a cell differs from
    // the background.
    dispatchCommand(mxComponent, u".uno:ToggleSheetGrid"_ustr, {});

    // The tile covers 3840 twips with 256 pixels, which is 100% zoom.
    constexpr std::size_t nTilePixels = 256;
    constexpr tools::Long nTileTwips = 3840;
    constexpr tools::Long nTwipsPerPixel = nTileTwips / nTilePixels;

    // Paint the tile at the top left of the sheet.  The paint calculates the
    // formula cells of the tile.
    auto paintTopLeftTile = [pModelObj]() {
        std::vector<unsigned char> aPixmap(nTilePixels * nTilePixels * 4, 0);
        ScopedVclPtrInstance<VirtualDevice> xDevice(DeviceFormat::WITHOUT_ALPHA);
        xDevice->SetBackground(Wallpaper(COL_TRANSPARENT));
        xDevice->SetOutputSizePixelScaleOffsetAndKitBuffer(Size(nTilePixels, nTilePixels), 1.0,
                                                           Point(), aPixmap.data());
        pModelObj->paintTile(*xDevice, nTilePixels, nTilePixels, 0, 0, nTileTwips, nTileTwips);
        xDevice->EnableMapMode(false);
        return xDevice->GetBitmap(Point(0, 0), Size(nTilePixels, nTilePixels));
    };

    // Count the pixels of A4 in the tile that differ from the background.
    auto countTextPixelsInA4 = [pDoc](const Bitmap& rTile) {
        // Get the rectangle of A4 in pixels.  A4 starts below rows 1 to 3.
        const SCTAB nTab = 0;
        const SCCOL nCol1 = 0;
        const SCROW nRow1 = 0;
        const SCROW nRow3 = 2;
        const SCROW nRow4 = 3;
        const tools::Long nA4Top = pDoc->GetRowHeight(nRow1, nRow3, nTab) / nTwipsPerPixel;
        const tools::Long nA4Width = pDoc->GetColWidth(nCol1, nTab) / nTwipsPerPixel;
        const tools::Long nA4Height = pDoc->GetRowHeight(nRow4, nTab) / nTwipsPerPixel;
        const tools::Rectangle aA4(Point(0, nA4Top), Size(nA4Width, nA4Height));

        // Take the background from B4, which stays empty.
        BitmapScopedReadAccess pAccess(rTile);
        const Color aBackground(pAccess->GetPixel(aA4.Top(), aA4.Right() + 1));

        int nTextPixels = 0;
        for (tools::Long nY = aA4.Top(); nY <= aA4.Bottom(); ++nY)
        {
            for (tools::Long nX = aA4.Left(); nX <= aA4.Right(); ++nX)
            {
                const Color aColor(pAccess->GetPixel(nY, nX));
                if (aColor != aBackground)
                    ++nTextPixels;
            }
        }
        return nTextPixels;
    };

    // Enter an array in A2 that takes its size from A1, and paint the tile.
    // The array fills A2:A4, and the tile shows text in A4.
    enterData(0, 0, u"3"_ustr);
    enterData(0, 1, u"=SEQUENCE(A1)"_ustr);
    Bitmap aTile = paintTopLeftTile(); // triggers recalc
    CPPUNIT_ASSERT(countTextPixelsInA4(aTile) > 0);
    CPPUNIT_ASSERT_EQUAL(CELLTYPE_FORMULA, pDoc->GetCellType(ScAddress(0, 3, 0)));

    // Change A1 to 2.  The array is not calculated yet, so it still has a
    // cell in A4.
    enterData(0, 0, u"2"_ustr);
    CPPUNIT_ASSERT_EQUAL(CELLTYPE_FORMULA, pDoc->GetCellType(ScAddress(0, 3, 0)));

    // Paint the tile.  The array shrinks to A2:A3, and the tile shows no
    // text in A4.
    aTile = paintTopLeftTile(); // triggers recalc
    CPPUNIT_ASSERT_EQUAL(0, countTextPixelsInA4(aTile));
    CPPUNIT_ASSERT_EQUAL(CELLTYPE_NONE, pDoc->GetCellType(ScAddress(0, 3, 0)));
}

CPPUNIT_TEST_FIXTURE(ScTiledRenderingTest, testUngroupSparklinesInWholeSheet)
{
    // Ungroup Sparklines on the whole sheet gives each sparkline its own group, and undo puts them
    // back into the group they shared.
    createDoc("empty.ods");
    ScViewData* pViewData = ScDocShell::GetViewData();
    CPPUNIT_ASSERT(pViewData);
    ScDocShell* pDocShell = pViewData->GetDocShell();
    ScDocument& rDoc = pDocShell->GetDocument();
    std::shared_ptr<sc::SparklineGroup> pGroup = std::make_shared<sc::SparklineGroup>();
    CPPUNIT_ASSERT(pDocShell->GetDocFunc().InsertSparklines(
        ScRange(0, 0, 0, 2, 1, 0), ScRange(4, 0, 0, 4, 1, 0), pGroup)); // E1:E2
    const ScAddress aFirst(4, 0, 0);
    const ScAddress aSecond(4, 1, 0);
    CPPUNIT_ASSERT_EQUAL(rDoc.GetSparkline(aFirst)->getSparklineGroup(),
                         rDoc.GetSparkline(aSecond)->getSparklineGroup());

    dispatchCommand(mxComponent, u".uno:SelectAll"_ustr, {});
    dispatchCommand(mxComponent, u".uno:UngroupSparklines"_ustr, {});

    std::shared_ptr<sc::Sparkline> pFirst = rDoc.GetSparkline(aFirst);
    std::shared_ptr<sc::Sparkline> pSecond = rDoc.GetSparkline(aSecond);
    CPPUNIT_ASSERT(pFirst);
    CPPUNIT_ASSERT(pSecond);
    CPPUNIT_ASSERT(pFirst->getSparklineGroup() != pSecond->getSparklineGroup());
    CPPUNIT_ASSERT_EQUAL(ScRange(0, 0, 0, 2, 0, 0), pFirst->getInputRange()[0]);
    CPPUNIT_ASSERT_EQUAL(ScRange(0, 1, 0, 2, 1, 0), pSecond->getInputRange()[0]);

    dispatchCommand(mxComponent, u".uno:Undo"_ustr, {});
    CPPUNIT_ASSERT_EQUAL(pGroup, rDoc.GetSparkline(aFirst)->getSparklineGroup());
    CPPUNIT_ASSERT_EQUAL(pGroup, rDoc.GetSparkline(aSecond)->getSparklineGroup());
}

CPPUNIT_TEST_FIXTURE(ScTiledRenderingTest, testGroupSparklinesInWholeSheet)
{
    // Group Sparklines on the whole sheet puts every sparkline into the group of the sparkline at
    // the cursor.
    createDoc("empty.ods");
    ScViewData* pViewData = ScDocShell::GetViewData();
    CPPUNIT_ASSERT(pViewData);
    ScDocShell* pDocShell = pViewData->GetDocShell();
    ScDocument& rDoc = pDocShell->GetDocument();
    ScDocFunc& rDocFunc = pDocShell->GetDocFunc();
    std::shared_ptr<sc::SparklineGroup> pGroup = std::make_shared<sc::SparklineGroup>();
    CPPUNIT_ASSERT(rDocFunc.InsertSparklines(ScRange(0, 0, 0, 2, 0, 0), ScRange(4, 0, 0, 4, 0, 0),
                                             pGroup)); // E1
    CPPUNIT_ASSERT(rDocFunc.InsertSparklines(ScRange(0, 1, 0, 2, 1, 0), ScRange(4, 1, 0, 4, 1, 0),
                                             std::make_shared<sc::SparklineGroup>())); // E2
    const ScAddress aFirst(4, 0, 0);
    const ScAddress aSecond(4, 1, 0);
    CPPUNIT_ASSERT(rDoc.GetSparkline(aSecond)->getSparklineGroup() != pGroup);

    pViewData->GetView()->SetCursor(4, 0); // E1
    dispatchCommand(mxComponent, u".uno:SelectAll"_ustr, {});
    dispatchCommand(mxComponent, u".uno:GroupSparklines"_ustr, {});

    CPPUNIT_ASSERT_EQUAL(pGroup, rDoc.GetSparkline(aFirst)->getSparklineGroup());
    CPPUNIT_ASSERT_EQUAL(pGroup, rDoc.GetSparkline(aSecond)->getSparklineGroup());
}

CPPUNIT_TEST_FIXTURE(ScTiledRenderingTest, testUndoStateAfterInsertEndsShapeTextEdit)
{
    // A shape inserted while the text of a text box is edited, as the Fontwork gallery does,
    // ends the text edit. The undo and redo state then comes from the document again.
    createDoc("empty.ods");
    ScViewData* pViewData = ScDocShell::GetViewData();
    CPPUNIT_ASSERT(pViewData);
    ScTabViewShell* pViewShell = pViewData->GetViewShell();
    ScDrawView* pDrawView = pViewShell->GetScDrawView();

    cpo::uno::Sequence<beans::PropertyValue> aArgs(comphelper::InitPropertySequence({
        { u"X"_ustr, cpo::uno::Any(sal_Int32(1500)) },
        { u"Y"_ustr, cpo::uno::Any(sal_Int32(1000)) },
        { u"Width"_ustr, cpo::uno::Any(sal_Int32(4000)) },
        { u"Height"_ustr, cpo::uno::Any(sal_Int32(1500)) },
    }));
    dispatchCommand(mxComponent, u".uno:DrawText"_ustr, aArgs);
    CPPUNIT_ASSERT(pDrawView->IsTextEdit());
    pDrawView->GetTextEditOutlinerView()->InsertText(u"Hello"_ustr);

    SfxUndoManager* pDocumentUndoManager = pViewData->GetDocShell()->GetUndoManager();
    SfxDispatcher& rDispatcher = pViewData->GetDispatcher();
    CPPUNIT_ASSERT(rDispatcher.GetShell(0)->GetUndoManager() != pDocumentUndoManager);

    rtl::Reference<SdrRectObj> xShape = new SdrRectObj(
        pDrawView->GetModel(), tools::Rectangle(Point(1000, 4000), Size(3000, 2000)));
    pDrawView->InsertObjectAtView(xShape.get(), *pDrawView->GetSdrPageView());
    CPPUNIT_ASSERT(!pDrawView->IsTextEdit());

    // The shell on top of the view takes its undo actions from the document.
    CPPUNIT_ASSERT_EQUAL(pDocumentUndoManager, rDispatcher.GetShell(0)->GetUndoManager());
    pViewShell->GetViewFrame().GetBindings().Invalidate(SID_UNDO);
    Scheduler::ProcessEventsToIdle();
    CPPUNIT_ASSERT_EQUAL(pDocumentUndoManager, rDispatcher.GetShell(0)->GetUndoManager());
}

CPPUNIT_TEST_FIXTURE(ScTiledRenderingTest, testFillSelectionWithEmptyInputClearsCells)
{
    // Alt+Enter fills the selected cells with the input. When the user deleted all of the text
    // they typed, every selected cell is cleared, as Enter clears the cell at the cursor.
    ScModelObj* pModelObj = createDoc("empty.ods");
    CPPUNIT_ASSERT(pModelObj);
    ScDocument& rDoc = ScDocShell::GetViewData()->GetDocument();
    for (SCCOL nCol = 0; nCol < 2; ++nCol)
        for (SCROW nRow = 0; nRow < 2; ++nRow)
            rDoc.SetValue(ScAddress(nCol, nRow, 0), 42.0);

    cpo::uno::Sequence<beans::PropertyValue> aPropertyValues = {
        comphelper::makePropertyValue(u"ToPoint"_ustr, u"$A$1:$B$2"_ustr),
    };
    dispatchCommand(mxComponent, u".uno:GoToCell"_ustr, aPropertyValues);

    pModelObj->postKeyEvent(COKitKeyEventType::DOWN, 'x', 0);
    pModelObj->postKeyEvent(COKitKeyEventType::UP, 'x', 0);
    pModelObj->postKeyEvent(COKitKeyEventType::DOWN, 0, awt::Key::BACKSPACE);
    pModelObj->postKeyEvent(COKitKeyEventType::UP, 0, awt::Key::BACKSPACE);
    pModelObj->postKeyEvent(COKitKeyEventType::DOWN, 0, awt::Key::RETURN | KEY_MOD2);
    pModelObj->postKeyEvent(COKitKeyEventType::UP, 0, awt::Key::RETURN | KEY_MOD2);
    Scheduler::ProcessEventsToIdle();

    for (SCCOL nCol = 0; nCol < 2; ++nCol)
        for (SCROW nRow = 0; nRow < 2; ++nRow)
            CPPUNIT_ASSERT_EQUAL(CELLTYPE_NONE, rDoc.GetCellType(ScAddress(nCol, nRow, 0)));
}

CPPUNIT_TEST_FIXTURE(ScTiledRenderingTest, testMultiSelectionOfEmptyColumnsOnProtectedSheet)
{
    // On a protected sheet, the empty columns keep the protection of the default cell
    // attributes. A selection of several ranges that includes such cells is not editable, even
    // when its other cells are unprotected, so the commands that change the selected cells are
    // disabled.
    ScModelObj* pModelObj = createDoc("empty.ods");
    CPPUNIT_ASSERT(pModelObj);
    ScTabViewShell* pView = dynamic_cast<ScTabViewShell*>(SfxViewShell::Current());
    CPPUNIT_ASSERT(pView);
    ScDocument& rDoc = pView->GetViewData().GetDocument();

    rDoc.ApplyAttr(1, 1, 0, ScProtectionAttr(false));
    CPPUNIT_ASSERT_LESS(SCCOL(11), rDoc.GetAllocatedColumnsCount(0));

    ScTableProtection aProtection;
    aProtection.setProtected(true);
    rDoc.SetTabProtection(0, &aProtection);

    cpo::uno::Sequence<beans::PropertyValue> aPropertyValues = {
        comphelper::makePropertyValue(u"ToPoint"_ustr, u"$L$23:$N$41"_ustr),
    };
    dispatchCommand(mxComponent, u".uno:GoToCell"_ustr, aPropertyValues);

    // Ctrl+click in the unprotected B2 adds that cell to the selection.
    const tools::Long nX
        = rDoc.GetColWidth(SCCOL(0), SCTAB(0)) + rDoc.GetColWidth(SCCOL(1), SCTAB(0)) / 2;
    const tools::Long nY
        = rDoc.GetRowHeight(SCROW(0), SCTAB(0)) + rDoc.GetRowHeight(SCROW(1), SCTAB(0)) / 2;
    pModelObj->postMouseEvent(COKitMouseEventType::BUTTONDOWN, nX, nY, 1, MOUSE_LEFT, KEY_MOD1);
    pModelObj->postMouseEvent(COKitMouseEventType::BUTTONUP, nX, nY, 1, MOUSE_LEFT, KEY_MOD1);
    Scheduler::ProcessEventsToIdle();

    const ScMarkData& rMark = pView->GetViewData().GetMarkData();
    CPPUNIT_ASSERT(rMark.IsMultiMarked());
    CPPUNIT_ASSERT(rMark.IsCellMarked(1, 1));
    CPPUNIT_ASSERT(rMark.IsCellMarked(11, 22));

    // Clear Direct Formatting needs an editable selection.
    std::unique_ptr<SfxPoolItem> pState;
    CPPUNIT_ASSERT_EQUAL(SfxItemState::DISABLED, pView->GetViewFrame().GetBindings().QueryState(
                                                     SID_CELL_FORMAT_RESET, pState));
}

CPPUNIT_TEST_FIXTURE(ScTiledRenderingTest, testConditionalFormatMenuDisabledForShape)
{
    // Conditional formats apply to cells, so the view is told that the Conditional menu is
    // disabled while a shape is selected, and enabled again once the cells are selected.
    ScModelObj* pModelObj = createDoc("shape-paste-position.fods");
    ScTestViewCallback aView;
    ScTabViewShell* pView = dynamic_cast<ScTabViewShell*>(SfxViewShell::Current());
    CPPUNIT_ASSERT(pView);
    // The kit listens to the commands of the client when it loads the document.
    InitializeKitStatusUpdates(pView->GetViewFrame());
    SdrPage* pPage = pModelObj->GetDocument()->GetDrawLayer()->GetPage(0);
    CPPUNIT_ASSERT_EQUAL(size_t(1), pPage->GetObjCount());
    const auto menuState = [&aView]() -> std::string {
        auto aState = aView.m_aStateChanges.find(".uno:ConditionalFormatMenu");
        return aState == aView.m_aStateChanges.end() ? std::string()
                                                     : aState->second.get<std::string>("state");
    };

    ScDrawView* pDrawView = pView->GetScDrawView();
    CPPUNIT_ASSERT(pDrawView);
    pDrawView->MarkObj(pPage->GetObj(0), pDrawView->GetSdrPageView());
    Scheduler::ProcessEventsToIdle();
    pView->GetViewFrame().GetBindings().Update();
    CPPUNIT_ASSERT_EQUAL(std::string("disabled"), menuState());

    pModelObj->postKeyEvent(COKitKeyEventType::DOWN, 0, awt::Key::ESCAPE);
    pModelObj->postKeyEvent(COKitKeyEventType::UP, 0, awt::Key::ESCAPE);
    Scheduler::ProcessEventsToIdle();
    pView->GetViewFrame().GetBindings().Update();
    CPPUNIT_ASSERT_EQUAL(std::string("enabled"), menuState());
}

CPPUNIT_PLUGIN_IMPLEMENT();

/* vim:set shiftwidth=4 softtabstop=4 expandtab: */
