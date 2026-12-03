/* -*- Mode: C++; tab-width: 4; indent-tabs-mode: nil; c-basic-offset: 4 -*- */
/*
 * This file is part of the Collabora Office project.
 *
 * This Source Code Form is subject to the terms of the Mozilla Public
 * License, v. 2.0. If a copy of the MPL was not distributed with this
 * file, You can obtain one at http://mozilla.org/MPL/2.0/.
 */

#include <swmodeltestbase.hxx>

#include <com/sun/star/text/VertOrientation.hpp>
#include <com/sun/star/drawing/XDrawPageSupplier.hpp>

#include <comphelper/kit.hxx>
#include <svx/svdpage.hxx>
#include <svx/svdview.hxx>

#include <wrtsh.hxx>
#include <fmtanchr.hxx>
#include <IDocumentDrawModelAccess.hxx>
#include <drawdoc.hxx>
#include <dcontact.hxx>
#include <frameformats.hxx>
#include <unotxdoc.hxx>
#include <docsh.hxx>
#include <swdtflvr.hxx>
#include <caption.hxx>
#include <view.hxx>
#include <formatflysplit.hxx>
#include <itabenum.hxx>
#include <frmmgr.hxx>
#include <UndoManager.hxx>
#include <IDocumentRedlineAccess.hxx>
#include <redline.hxx>
#include <ndtxt.hxx>

using namespace css;
using namespace ::cpo;
using namespace ::cpo::uno;

/// Covers sw/source/core/frmedt/ fixes.
class SwCoreFrmedtTest : public SwModelTestBase
{
public:
    SwCoreFrmedtTest()
        : SwModelTestBase(u"/sw/qa/core/frmedt/data/"_ustr)
    {
    }
};

CPPUNIT_TEST_FIXTURE(SwCoreFrmedtTest, testTextboxReanchor)
{
    // Load a document with a textframe and a textbox(shape+textframe).
    createSwDoc("textbox-reanchor.odt");
    SwDoc* pDoc = getSwDoc();
    SdrPage* pDrawPage = pDoc->getIDocumentDrawModelAccess().GetDrawModel()->GetPage(0);
    SdrObject* pDrawShape = pDrawPage->GetObj(1);
    CPPUNIT_ASSERT_EQUAL(u"draw shape"_ustr, pDrawShape->GetName());

    // Select the shape of the textbox.
    Point aPoint;
    SwWrtShell* pShell = getSwDocShell()->GetWrtShell();
    pShell->SelectObj(aPoint, /*nFlag=*/0, pDrawShape);

    // Anchor the shape of the textbox into its own textframe.
    SdrObject* pTextFrameObj = pDrawPage->GetObj(2);
    CPPUNIT_ASSERT(pTextFrameObj);
    SwFrameFormat* pTextFrameFormat = FindFrameFormat(pTextFrameObj);
    CPPUNIT_ASSERT(pTextFrameFormat);
    CPPUNIT_ASSERT_EQUAL(u"Frame2"_ustr, pTextFrameFormat->GetName().toString());
    SwFrameFormat* pDrawShapeFormat = FindFrameFormat(pDrawShape);
    SwNodeOffset nOldAnchor = pDrawShapeFormat->GetAnchor().GetAnchorNode()->GetIndex();
    pShell->FindAnchorPos(pTextFrameObj->GetLastBoundRect().Center(), true);
    SwNodeOffset nNewAnchor = pDrawShapeFormat->GetAnchor().GetAnchorNode()->GetIndex();
    // Without the accompanying fix in place, this test would have failed with:
    // - Expected: 6
    // - Actual  : 9
    // i.e. SwFEShell allowed to anchor the textframe of a textbox into itself.
    CPPUNIT_ASSERT_EQUAL(nOldAnchor, nNewAnchor);
}

CPPUNIT_TEST_FIXTURE(SwCoreFrmedtTest, testVertPosFromBottomBoundingBox)
{
    // Insert a shape and anchor it vertically in a way, so its position is from the top of the page
    // bottom margin area.
    createSwDoc();
    uno::Reference<css::lang::XMultiServiceFactory> xFactory(mxComponent, uno::UNO_QUERY);
    uno::Reference<drawing::XShape> xShape(
        xFactory->createInstance(u"com.sun.star.drawing.RectangleShape"_ustr), uno::UNO_QUERY);
    xShape->setSize(awt::Size(10000, 10000));
    xShape->setPropertyValue(u"AnchorType"_ustr,
                                  cpo::uno::Any(text::TextContentAnchorType_AT_CHARACTER));
    xShape->setPropertyValue(u"VertOrient"_ustr, cpo::uno::Any(text::VertOrientation::NONE));
    xShape->setPropertyValue(u"VertOrientRelation"_ustr,
                                  cpo::uno::Any(text::RelOrientation::PAGE_PRINT_AREA_BOTTOM));
    xShape->setPropertyValue(u"VertOrientPosition"_ustr,
                                  cpo::uno::Any(static_cast<sal_Int32>(-11000)));
    uno::Reference<drawing::XDrawPageSupplier> xDrawPageSupplier(mxComponent, uno::UNO_QUERY);
    xDrawPageSupplier->getDrawPage()->add(xShape);

    // Get the absolute position of the top of the page bottom margin area.
    xmlDocUniquePtr pXmlDoc = parseLayoutDump();
    SwTwips nPagePrintAreaBottom = getXPath(pXmlDoc, "//page/infos/prtBounds", "bottom").toInt32();

    // Calculate the allowed bounding box of the shape, e.g. the shape's position & size dialog uses
    // this to limit the vertical position to sensible values.
    SwWrtShell* pWrtShell = getSwDocShell()->GetWrtShell();
    SwRect aBoundRect;
    RndStdIds eAnchorType = RndStdIds::FLY_AT_CHAR;
    SwDoc* pDoc = getSwDoc();
    const auto& rFrameFormats = *pDoc->GetFrameFormats();
    const SwFormatAnchor* pFormatAhchor = &rFrameFormats[0]->GetAnchor();
    sal_Int16 eHoriRelOrient = text::RelOrientation::PAGE_FRAME;
    sal_Int16 eVertRelOrient = text::RelOrientation::PAGE_PRINT_AREA_BOTTOM;
    bool bFollowTextFlow = false;
    bool bMirror = false;
    Size aPercentSize;
    pWrtShell->CalcBoundRect(aBoundRect, eAnchorType, eHoriRelOrient, eVertRelOrient, pFormatAhchor,
                             bFollowTextFlow, bMirror, nullptr, &aPercentSize);

    // Without the accompanying fix in place, this test would have failed with:
    // - Expected: -14705
    // - Actual  : -1134
    // i.e. UI did not allow anchoring a shape 10cm above the bottom of the page due to wrong
    // bounding box.
    CPPUNIT_ASSERT_EQUAL(-1 * nPagePrintAreaBottom, aBoundRect.Pos().getY());
}

CPPUNIT_TEST_FIXTURE(SwCoreFrmedtTest, testPasteFlyInTextBox)
{
    // Given a document that contains a textbox, which contains an sw image (fly frame)
    createSwDoc("paste-fly-in-textbox.docx");
    SwDocShell* pDocShell = getSwDocShell();
    SwWrtShell* pWrtShell = pDocShell->GetWrtShell();
    SwDoc* pDoc = pDocShell->GetDoc();
    SdrPage* pPage = pDoc->getIDocumentDrawModelAccess().GetDrawModel()->GetPage(0);
    SdrObject* pObject = pPage->GetObj(0);
    pWrtShell->SelectObj(Point(), 0, pObject);
    CPPUNIT_ASSERT_EQUAL(static_cast<size_t>(3), pDoc->GetSpzFrameFormats()->GetFormatCount());
    rtl::Reference<SwTransferable> pTransfer = new SwTransferable(*pWrtShell);
    pTransfer->Cut();
    CPPUNIT_ASSERT_EQUAL(static_cast<size_t>(0), pDoc->GetSpzFrameFormats()->GetFormatCount());
    TransferableDataHelper aHelper(pTransfer);

    // When pasting that to an empty document.
    SwTransferable::Paste(*pWrtShell, aHelper);

    // Then we should have the image only once: 3 formats (draw+fly formats for the textbox and a
    // fly format for the image).
    // Without the accompanying fix in place, this test would have failed with:
    // - Expected: 3
    // - Actual  : 4
    // i.e. the image was pasted twice.
    CPPUNIT_ASSERT_EQUAL(static_cast<size_t>(3), pDoc->GetSpzFrameFormats()->GetFormatCount());
}

CPPUNIT_TEST_FIXTURE(SwCoreFrmedtTest, testPasteDrawingAtCursorKit)
{
    // Given a document with 3 pages in COKit, with a shape anchored on the first page:
    comphelper::COKit::setActive(true);
    createSwDoc();
    getSwTextDoc()->initializeForTiledRendering(cpo::uno::Sequence<beans::PropertyValue>());
    SwDocShell* pDocShell = getSwDocShell();
    SwWrtShell* pWrtShell = pDocShell->GetWrtShell();
    SwDoc* pDoc = pDocShell->GetDoc();
    pWrtShell->InsertPageBreak();
    pWrtShell->InsertPageBreak();
    pWrtShell->SttEndDoc(/*bStt=*/true);
    uno::Reference<css::lang::XMultiServiceFactory> xFactory(mxComponent, uno::UNO_QUERY);
    uno::Reference<drawing::XShape> xShape(
        xFactory->createInstance(u"com.sun.star.drawing.RectangleShape"_ustr), uno::UNO_QUERY);
    xShape->setSize(awt::Size(5000, 2000));
    uno::Reference<drawing::XDrawPageSupplier> xDrawPageSupplier(mxComponent, uno::UNO_QUERY);
    xDrawPageSupplier->getDrawPage()->add(xShape);

    // Copy the shape and keep only the drawing format, the way it arrives from a presentation:
    SdrPage* pPage = pDoc->getIDocumentDrawModelAccess().GetDrawModel()->GetPage(0);
    pWrtShell->SelectObj(Point(), 0, pPage->GetObj(0));
    rtl::Reference<SwTransferable> pTransfer = new SwTransferable(*pWrtShell);
    pTransfer->Copy();
    TransferableDataHelper aCopied(pTransfer);
    cpo::uno::Sequence<sal_Int8> aDrawing
        = aCopied.GetSequence(SotClipboardFormatId::DRAWING, OUString());
    CPPUNIT_ASSERT(aDrawing.hasElements());
    rtl::Reference<TransferDataContainer> pDrawingOnly = new TransferDataContainer;
    pDrawingOnly->CopyAnyData(SotClipboardFormatId::DRAWING,
                              reinterpret_cast<const char*>(aDrawing.getConstArray()),
                              aDrawing.getLength());

    // When pasting it with the cursor at the end of the last page:
    pWrtShell->UnSelectFrame();
    pWrtShell->LeaveSelFrameMode();
    pWrtShell->SttEndDoc(/*bStt=*/false);
    SwNodeOffset nCursorNode = pWrtShell->GetCursor()->GetPoint()->GetNodeIndex();
    sw::FrameFormats<sw::SpzFrameFormat*>& rFormats = *pDoc->GetSpzFrameFormats();
    CPPUNIT_ASSERT(rFormats[0]->GetAnchor().GetContentAnchor()->GetNodeIndex() != nCursorNode);
    TransferableDataHelper aHelper(pDrawingOnly);
    SwTransferable::Paste(*pWrtShell, aHelper);

    // Then the pasted shape is anchored in the paragraph of the cursor:
    CPPUNIT_ASSERT_EQUAL(static_cast<size_t>(2), rFormats.size());
    const SwPosition* pAnchor = rFormats[1]->GetAnchor().GetContentAnchor();
    CPPUNIT_ASSERT(pAnchor);
    // Without the accompanying fix in place, this test would have failed with:
    // - Expected: 11
    // - Actual  : 9
    // i.e. the shape kept the position it had in the copied model, so it was anchored in the
    // paragraph on the first page.
    CPPUNIT_ASSERT_EQUAL(nCursorNode, pAnchor->GetNodeIndex());
}

CPPUNIT_TEST_FIXTURE(SwCoreFrmedtTest, testTextBoxSelectCursorPos)
{
    // Given a document with a fly+draw format pair (textbox):
    createSwDoc("paste-fly-in-textbox.docx");

    // When selecting the fly format:
    SwDoc* pDoc = getSwDoc();
    SdrPage* pPage = pDoc->getIDocumentDrawModelAccess().GetDrawModel()->GetPage(0);
    SdrObject* pFlyObject = pPage->GetObj(1);
    SwContact* pFlyContact = static_cast<SwContact*>(pFlyObject->GetUserCall());
    CPPUNIT_ASSERT_EQUAL(static_cast<sal_uInt16>(RES_FLYFRMFMT), pFlyContact->GetFormat()->Which());
    SwWrtShell* pWrtShell = getSwDocShell()->GetWrtShell();
    pWrtShell->SelectObj(Point(), 0, pFlyObject);

    // Then make sure the cursor is the anchor of the draw format:
    SdrObject* pDrawObject = pPage->GetObj(0);
    SwDrawContact* pDrawContact = static_cast<SwDrawContact*>(pDrawObject->GetUserCall());
    SwFrameFormat* pDrawFormat = pDrawContact->GetFormat();
    CPPUNIT_ASSERT_EQUAL(static_cast<sal_uInt16>(RES_DRAWFRMFMT), pDrawFormat->Which());
    SwNodeOffset nAnchor = pDrawFormat->GetAnchor().GetContentAnchor()->GetNode().GetIndex();
    SwNodeOffset nCursor = pWrtShell->GetCurrentShellCursor().GetPointNode().GetIndex();
    // Without the accompanying fix in place, this test would have failed with:
    // - Expected: 15 (anchor of draw format)
    // - Actual  : 6 (in-fly-format position)
    // i.e. the cursor had a broken position after trying to select the fly format.
    CPPUNIT_ASSERT_EQUAL(nAnchor, nCursor);
}

CPPUNIT_TEST_FIXTURE(SwCoreFrmedtTest, testSplitFlyInsertCaption)
{
    // Given a document with a full-page floating table:
    createSwDoc("floating-table-caption.docx");

    // When trying to insert a caption below that table:
    SwWrtShell* pWrtShell = getSwDocShell()->GetWrtShell();
    pWrtShell->GotoTable(UIName(u"Table1"_ustr));
    InsCaptionOpt aOpt;
    SwView& rView = pWrtShell->GetView();
    aOpt.SetCategory(u"Table"_ustr);
    aOpt.SetCaption(u"Numbers English-German"_ustr);
    // After, not before.
    aOpt.SetPos(1);
    // Without the accompanying fix in place, this call never finished, layout didn't handle content
    // after the table in a floating table.
    rView.InsertCaption(&aOpt);

    // Then make sure the insertion finishes and now this is just a plain table-in-frame:
    SwDoc* pDoc = getSwDoc();
    sw::SpzFrameFormats& rFlys = *pDoc->GetSpzFrameFormats();
    sw::SpzFrameFormat* pFly = rFlys[0];
    CPPUNIT_ASSERT(!pFly->GetAttrSet().GetFlySplit().GetValue());
}

CPPUNIT_TEST_FIXTURE(SwCoreFrmedtTest, testSplitFlyUnfloat)
{
    // Given a document with a floating table:
    createSwDoc();
    SwDoc* pDoc = getSwDocShell()->GetDoc();
    CPPUNIT_ASSERT(pDoc->GetUndoManager().IsUndoEnabled());
    pDoc->GetUndoManager().EnableUndo(false);
    sw::FrameFormats<sw::SpzFrameFormat*>& rFlyFormats = *pDoc->GetSpzFrameFormats();
    CPPUNIT_ASSERT(rFlyFormats.empty());
    // Insert a table:
    SwWrtShell* pWrtShell = getSwDocShell()->GetWrtShell();
    SwInsertTableOptions aTableOptions(SwInsertTableFlags::DefaultBorder, 0);
    pWrtShell->InsertTable(aTableOptions, /*nRows=*/2, /*nCols=*/1);
    pWrtShell->MoveTable(GotoPrevTable, fnTableStart);
    pWrtShell->GoPrevCell();
    pWrtShell->Insert(u"A1"_ustr);
    pWrtShell->GoNextCell();
    pWrtShell->Insert(u"A2"_ustr);
    // Select cell:
    pWrtShell->SelAll();
    // Select table:
    pWrtShell->SelAll();
    // Wrap the table in a text frame:
    SwFlyFrameAttrMgr aMgr(true, pWrtShell, Frmmgr_Type::TEXT, nullptr);
    pWrtShell->StartAllAction();
    aMgr.InsertFlyFrame(RndStdIds::FLY_AT_PARA, aMgr.GetPos(), aMgr.GetSize());
    pWrtShell->EndAllAction();
    CPPUNIT_ASSERT(!rFlyFormats.empty());
    CPPUNIT_ASSERT_EQUAL(static_cast<size_t>(1), pDoc->GetTableFrameFormatCount(/*bUsed=*/true));
    pDoc->GetUndoManager().EnableUndo(true);

    // When marking that frame and unfloating it:
    selectShape(1);
    pWrtShell->UnfloatFlyFrame();

    // Then make sure the frame is removed, but the table is still part of the document:
    // Without the accompanying fix in place (empty SwFEShell::UnfloatFlyFrame()), this test would
    // have failed, the frame was not removed.
    CPPUNIT_ASSERT(rFlyFormats.empty());
    CPPUNIT_ASSERT_EQUAL(static_cast<size_t>(1), pDoc->GetTableFrameFormatCount(/*bUsed=*/true));

    // When undoing the conversion to inline:
    CPPUNIT_ASSERT_EQUAL(static_cast<size_t>(1), pDoc->GetUndoManager().GetUndoActionCount());
    pDoc->GetUndoManager().Undo();

    // Then the undo stack had 2 undo actions and undo-all crashed.
    CPPUNIT_ASSERT(!rFlyFormats.empty());
    CPPUNIT_ASSERT_EQUAL(static_cast<size_t>(1), pDoc->GetTableFrameFormatCount(/*bUsed=*/true));
}

CPPUNIT_TEST_FIXTURE(SwCoreFrmedtTest, testInsertOnGrfNodeAsChar)
{
    // Given a selected as-char image:
    createSwDoc();
    SwDoc* pDoc = getSwDocShell()->GetDoc();
    SwWrtShell* pWrtShell = getSwDocShell()->GetWrtShell();
    {
        SfxItemSet aFrameSet(pDoc->GetAttrPool(), svl::Items<RES_FRMATR_BEGIN, RES_FRMATR_END - 1>);
        SwFormatAnchor aAnchor(RndStdIds::FLY_AS_CHAR);
        aFrameSet.Put(aAnchor);
        Graphic aGrf;
        pWrtShell->SwFEShell::Insert(OUString(), OUString(), &aGrf, &aFrameSet);
    }

    // When inserting another as-char image:
    SfxItemSet aFrameSet(pDoc->GetAttrPool(), svl::Items<RES_FRMATR_BEGIN, RES_FRMATR_END - 1>);
    SwFormatAnchor aAnchor(RndStdIds::FLY_AS_CHAR);
    aFrameSet.Put(aAnchor);
    Graphic aGrf;
    // Without the accompanying fix in place, this call crashed, we try to set a graphic node as an
    // anchor of an as-char image (which should be a text node).
    pWrtShell->SwFEShell::Insert(OUString(), OUString(), &aGrf, &aFrameSet);

    // Then make sure that the anchor of the second image is next to the first anchor:
    CPPUNIT_ASSERT(pDoc->GetSpzFrameFormats());
    sw::FrameFormats<sw::SpzFrameFormat*>& rFormats = *pDoc->GetSpzFrameFormats();
    CPPUNIT_ASSERT_EQUAL(static_cast<size_t>(2), rFormats.size());
    const sw::SpzFrameFormat& rFormat1 = *rFormats[0];
    const SwPosition* pAnchor1 = rFormat1.GetAnchor().GetContentAnchor();
    const sw::SpzFrameFormat& rFormat2 = *rFormats[1];
    const SwPosition* pAnchor2 = rFormat2.GetAnchor().GetContentAnchor();
    CPPUNIT_ASSERT_EQUAL(pAnchor1->nNode, pAnchor2->nNode);
    CPPUNIT_ASSERT_EQUAL(pAnchor1->GetContentIndex() + 1, pAnchor2->GetContentIndex());
}

CPPUNIT_TEST_FIXTURE(SwCoreFrmedtTest, testGotoObjFromCaretLine)
{
    // Given a document with an as-char frame at the start of each line, and a small one at the end:
    createSwDoc("goto-obj-caret-line.fodt");
    SwWrtShell* pWrtShell = getSwDocShell()->GetWrtShell();
    auto selectFromCaret = [pWrtShell](bool bNext) {
        CPPUNIT_ASSERT(pWrtShell->GotoObj(bNext, GotoObjFlags::Any));
        OUString aName = pWrtShell->GetFlyFrameFormat()->GetName().toString();
        pWrtShell->UnSelectFrame();
        pWrtShell->LeaveSelFrameMode();
        return aName;
    };

    // When selecting the next object from the start of the first line:
    pWrtShell->SttEndDoc(/*bStt=*/true);
    // Then the frame after the caret on that line is selected, not Frame2 below it.
    CPPUNIT_ASSERT_EQUAL(u"Frame1"_ustr, selectFromCaret(/*bNext=*/true));

    // When selecting the next object from the end of the first line, after its frame:
    pWrtShell->SttEndDoc(/*bStt=*/true);
    pWrtShell->EndPara();
    // Then the frame of the next line is selected.
    CPPUNIT_ASSERT_EQUAL(u"Frame2"_ustr, selectFromCaret(/*bNext=*/true));

    // When selecting the previous object from the start of the second line:
    pWrtShell->SttEndDoc(/*bStt=*/true);
    pWrtShell->FwdPara();
    // Then the frame of the first line is selected, not the one after the caret.
    CPPUNIT_ASSERT_EQUAL(u"Frame1"_ustr, selectFromCaret(/*bNext=*/false));

    // When selecting the next object from the end of the last line, after a small frame:
    pWrtShell->SttEndDoc(/*bStt=*/false);
    // Then the frames of that line are passed, and the selection wraps around to the first one.
    CPPUNIT_ASSERT_EQUAL(u"Frame1"_ustr, selectFromCaret(/*bNext=*/true));
}

CPPUNIT_TEST_FIXTURE(SwCoreFrmedtTest, testInsertImageCaptionTracked)
{
    // Given a document with an image, with change tracking on:
    createSwDoc("caption-image.fodt");
    SwDoc* pDoc = getSwDoc();
    IDocumentRedlineAccess& rIDRA = pDoc->getIDocumentRedlineAccess();
    rIDRA.SetRedlineFlags(RedlineFlags::On | RedlineFlags::ShowInsert | RedlineFlags::ShowDelete);
    SwWrtShell* pWrtShell = getSwDocShell()->GetWrtShell();
    pWrtShell->GotoFly(UIName(u"img1"_ustr), FLYCNTTYPE_GRF, false);

    // When inserting a caption below the image:
    InsCaptionOpt aOpt;
    aOpt.SetCategory(u"Figure"_ustr);
    aOpt.SetCaption(u"Cat"_ustr);
    aOpt.SetPos(1);
    pWrtShell->GetView().InsertCaption(&aOpt);

    // Then the caption is a tracked insertion that covers the whole caption paragraph:
    const SwRedlineTable& rTable = rIDRA.GetRedlineTable();
    // Without the fix in place, this test would have failed with:
    // - Expected: 1
    // - Actual  : 0
    // i.e. the caption was inserted without a tracked change.
    CPPUNIT_ASSERT_EQUAL(static_cast<SwRedlineTable::size_type>(1), rTable.size());
    const SwRangeRedline* pRedline = rTable[0];
    CPPUNIT_ASSERT_EQUAL(RedlineType::Insert, pRedline->GetType());
    const SwTextNode* pCaption = pRedline->Start()->GetNode().GetTextNode();
    CPPUNIT_ASSERT(pCaption);
    CPPUNIT_ASSERT(pCaption->GetText().endsWith(u"Cat"));
    CPPUNIT_ASSERT_EQUAL(sal_Int32(0), pRedline->Start()->GetContentIndex());
    CPPUNIT_ASSERT_EQUAL(pCaption->GetText().getLength(), pRedline->End()->GetContentIndex());

    // Undo removes the tracked change together with the caption, and redo brings both back:
    pWrtShell->Undo();
    CPPUNIT_ASSERT(rTable.empty());
    // Only the image is left, the frame of the caption is gone.
    CPPUNIT_ASSERT_EQUAL(static_cast<size_t>(1), pDoc->GetSpzFrameFormats()->size());
    pWrtShell->Redo();
    CPPUNIT_ASSERT_EQUAL(static_cast<SwRedlineTable::size_type>(1), rTable.size());

    // Rejecting the change removes the caption text:
    const SwTextNode* pRedoCaption = rTable[0]->Start()->GetNode().GetTextNode();
    pWrtShell->RejectRedline(0);
    CPPUNIT_ASSERT(rTable.empty());
    // The image stays, only the caption text goes.
    CPPUNIT_ASSERT_EQUAL(static_cast<size_t>(2), pDoc->GetSpzFrameFormats()->size());
    CPPUNIT_ASSERT(pRedoCaption->GetText().isEmpty());
}

CPPUNIT_TEST_FIXTURE(SwCoreFrmedtTest, testInsertTableCaptionTracked)
{
    // Given a document with a table and one paragraph after it, with change tracking on:
    createSwDoc();
    SwDoc* pDoc = getSwDoc();
    SwWrtShell* pWrtShell = getSwDocShell()->GetWrtShell();
    SwInsertTableOptions aTableOptions(SwInsertTableFlags::DefaultBorder, 0);
    pWrtShell->InsertTable(aTableOptions, /*nRows=*/1, /*nCols=*/1);
    IDocumentRedlineAccess& rIDRA = pDoc->getIDocumentRedlineAccess();
    rIDRA.SetRedlineFlags(RedlineFlags::On | RedlineFlags::ShowInsert | RedlineFlags::ShowDelete);
    pWrtShell->GotoTable(UIName(u"Table1"_ustr));
    // The table counts as one paragraph.
    CPPUNIT_ASSERT_EQUAL(2, getParagraphs());
    const OUString aStyle = getProperty<OUString>(getParagraph(2), u"ParaStyleName"_ustr);

    // When inserting a caption below the table:
    InsCaptionOpt aOpt;
    aOpt.SetCategory(u"Table"_ustr);
    aOpt.SetCaption(u"Numbers"_ustr);
    aOpt.SetPos(1);
    pWrtShell->GetView().InsertCaption(&aOpt);
    CPPUNIT_ASSERT_EQUAL(3, getParagraphs());

    // Then the caption paragraph is a tracked insertion, and rejecting it removes the paragraph
    // and leaves the paragraph after the table as it was:
    const SwRedlineTable& rTable = rIDRA.GetRedlineTable();
    // Without the fix in place, this test would have failed with:
    // - Expected: 1
    // - Actual  : 0
    CPPUNIT_ASSERT_EQUAL(static_cast<SwRedlineTable::size_type>(1), rTable.size());
    CPPUNIT_ASSERT_EQUAL(RedlineType::Insert, rTable[0]->GetType());
    pWrtShell->RejectRedline(0);
    CPPUNIT_ASSERT_EQUAL(2, getParagraphs());
    CPPUNIT_ASSERT_EQUAL(aStyle, getProperty<OUString>(getParagraph(2), u"ParaStyleName"_ustr));
}

CPPUNIT_TEST_FIXTURE(SwCoreFrmedtTest, testInsertShapeCaptionTracked)
{
    // Given a document with a shape, with change tracking on:
    createSwDoc();
    SwDoc* pDoc = getSwDoc();
    SwWrtShell* pWrtShell = getSwDocShell()->GetWrtShell();
    uno::Reference<css::lang::XMultiServiceFactory> xFactory(mxComponent, uno::UNO_QUERY);
    uno::Reference<drawing::XShape> xShape(
        xFactory->createInstance(u"com.sun.star.drawing.RectangleShape"_ustr), uno::UNO_QUERY);
    xShape->setSize(awt::Size(5000, 2000));
    uno::Reference<drawing::XDrawPageSupplier> xDrawPageSupplier(mxComponent, uno::UNO_QUERY);
    xDrawPageSupplier->getDrawPage()->add(xShape);
    IDocumentRedlineAccess& rIDRA = pDoc->getIDocumentRedlineAccess();
    rIDRA.SetRedlineFlags(RedlineFlags::On | RedlineFlags::ShowInsert | RedlineFlags::ShowDelete);
    SdrPage* pPage = pDoc->getIDocumentDrawModelAccess().GetDrawModel()->GetPage(0);
    pWrtShell->SelectObj(Point(), 0, pPage->GetObj(0));

    // When inserting a caption for the shape:
    InsCaptionOpt aOpt;
    aOpt.SetCategory(u"Figure"_ustr);
    aOpt.SetCaption(u"Box"_ustr);
    pWrtShell->GetView().InsertCaption(&aOpt);

    // Then the caption text is a tracked insertion:
    const SwRedlineTable& rTable = rIDRA.GetRedlineTable();
    CPPUNIT_ASSERT_EQUAL(static_cast<SwRedlineTable::size_type>(1), rTable.size());
    const SwRangeRedline* pRedline = rTable[0];
    CPPUNIT_ASSERT_EQUAL(RedlineType::Insert, pRedline->GetType());
    const SwTextNode* pCaption = pRedline->Start()->GetNode().GetTextNode();
    CPPUNIT_ASSERT(pCaption);
    CPPUNIT_ASSERT(pCaption->GetText().endsWith(u"Box"));

    // And rejecting the change removes the caption text, but the shape and the frame stay:
    pWrtShell->RejectRedline(0);
    CPPUNIT_ASSERT(rTable.empty());
    CPPUNIT_ASSERT_EQUAL(static_cast<size_t>(2), pDoc->GetSpzFrameFormats()->size());
    CPPUNIT_ASSERT(pCaption->GetText().isEmpty());
}

CPPUNIT_TEST_FIXTURE(SwCoreFrmedtTest, testGotoAnchoredObjFromCaretLine)
{
    // Given frames anchored to characters of the second and the fourth paragraph and to the third
    // paragraph, with their tops at the tops of their paragraphs, one anchored as a character
    // in the fourth, and one anchored to the fifth paragraph below its text:
    createSwDoc("goto-obj-anchored-caret-line.fodt");
    SwWrtShell* pWrtShell = getSwDocShell()->GetWrtShell();
    auto selectFromParagraph = [pWrtShell](int nParagraph, bool bAtEnd, bool bNext) {
        pWrtShell->SttEndDoc(/*bStt=*/true);
        for (int i = 0; i < nParagraph; ++i)
            pWrtShell->FwdPara();
        if (bAtEnd)
            pWrtShell->EndPara();
        CPPUNIT_ASSERT(pWrtShell->GotoObj(bNext, GotoObjFlags::Any));
        const SdrMarkList& rMarks = pWrtShell->GetDrawView()->GetMarkedObjectList();
        CPPUNIT_ASSERT_EQUAL(size_t(1), rMarks.GetMarkCount());
        const SdrObject* pObject = rMarks.GetMark(0)->GetMarkedSdrObj();
        OUString aName = FindFrameFormat(pObject)->GetName().toString();
        pWrtShell->UnSelectFrame();
        pWrtShell->LeaveSelFrameMode();
        return aName;
    };

    // When selecting the next object from the start of the second paragraph, the frame anchored
    // after the caret is selected, not ParaFrame below it:
    CPPUNIT_ASSERT_EQUAL(u"CharFrame"_ustr, selectFromParagraph(1, /*bAtEnd=*/false, true));
    // The previous object from the end of that paragraph is the same frame:
    CPPUNIT_ASSERT_EQUAL(u"CharFrame"_ustr, selectFromParagraph(1, /*bAtEnd=*/true, false));
    // The next object from the start of the third paragraph is the frame anchored to it:
    CPPUNIT_ASSERT_EQUAL(u"ParaFrame"_ustr, selectFromParagraph(2, /*bAtEnd=*/false, true));
    // The next object from the start of the fourth paragraph is the first one anchored in its
    // second line, as a character:
    CPPUNIT_ASSERT_EQUAL(u"InlineFrame"_ustr, selectFromParagraph(3, /*bAtEnd=*/false, true));
    // The previous object from its end is the last one anchored in it, to a character:
    CPPUNIT_ASSERT_EQUAL(u"LateFrame"_ustr, selectFromParagraph(3, /*bAtEnd=*/true, false));
    // The previous object from the end of the fifth paragraph is the frame anchored to it, not
    // LateFrame above:
    CPPUNIT_ASSERT_EQUAL(u"BelowFrame"_ustr, selectFromParagraph(4, /*bAtEnd=*/true, false));
    // The next object from there is still the frame drawn below the caret:
    CPPUNIT_ASSERT_EQUAL(u"BelowFrame"_ustr, selectFromParagraph(4, /*bAtEnd=*/true, true));
}

CPPUNIT_TEST_FIXTURE(SwCoreFrmedtTest, testLeaveAnchoredImage)
{
    // Given an image anchored to a character of the first paragraph and one anchored to the second
    // paragraph, both drawn to the right of the text:
    createSwDoc("leave-anchored-image.fodt");
    SwWrtShell* pWrtShell = getSwDocShell()->GetWrtShell();
    auto leaveFromParagraph = [this, pWrtShell](int nParagraph, const OUString& rImage) {
        pWrtShell->SttEndDoc(/*bStt=*/true);
        for (int i = 0; i < nParagraph; ++i)
            pWrtShell->FwdPara();
        // select as Shift+F4 (FN_CNTNT_TO_NEXT_FRAME) does
        CPPUNIT_ASSERT(pWrtShell->GotoObj(/*bNext=*/true, GotoObjFlags::Any));
        pWrtShell->HideCursor();
        pWrtShell->EnterSelFrameMode();
        CPPUNIT_ASSERT(pWrtShell->IsFrameSelected());
        CPPUNIT_ASSERT_EQUAL(rImage, pWrtShell->GetFlyFrameFormat()->GetName().toString());
        dispatchCommand(mxComponent, u".uno:Escape"_ustr, {});
        CPPUNIT_ASSERT(!pWrtShell->IsFrameSelected());
        const SwPosition& rPoint = *pWrtShell->GetCursor()->GetPoint();
        return std::pair(rPoint.GetNode().GetTextNode()->GetText(), rPoint.GetContentIndex());
    };

    // When leaving the selected image anchored to a character with Escape, the cursor is at its
    // anchor:
    const std::pair aChar = leaveFromParagraph(0, u"CharImage"_ustr);
    CPPUNIT_ASSERT_EQUAL(u"Tied here."_ustr, aChar.first);
    // Without the fix, it was at the end of the paragraph, left of the image.
    CPPUNIT_ASSERT_EQUAL(sal_Int32(5), aChar.second);
    // The cursor leaving the image anchored to a paragraph is at the start of that paragraph:
    const std::pair aPara = leaveFromParagraph(1, u"ParaImage"_ustr);
    CPPUNIT_ASSERT_EQUAL(u"Beside an image."_ustr, aPara.first);
    // Without the fix, it was at the end of that paragraph.
    CPPUNIT_ASSERT_EQUAL(sal_Int32(0), aPara.second);
}

CPPUNIT_PLUGIN_IMPLEMENT();

/* vim:set shiftwidth=4 softtabstop=4 expandtab: */
