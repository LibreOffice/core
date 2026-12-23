/* -*- Mode: C++; tab-width: 4; indent-tabs-mode: nil; c-basic-offset: 4 -*- */
/*
 * This file is part of the Collabora Office project.
 *
 * This Source Code Form is subject to the terms of the Mozilla Public
 * License, v. 2.0. If a copy of the MPL was not distributed with this
 * file, You can obtain one at http://mozilla.org/MPL/2.0/.
 */

#include <sdtiledrenderingtest.hxx>
#include <VectorPrimitivesJson.hxx>

#include <app.hrc>
#include <test/helper/transferable.hxx>
#include <tools/JsonPath.hxx>
#include <tools/json_writer.hxx>
#include <test/JsonTestTools.hxx>
#include <boost/property_tree/json_parser.hpp>
#include <comphelper/dispatchcommand.hxx>
#include <com/sun/star/frame/DispatchResultState.hpp>
#include <com/sun/star/frame/XDispatchResultListener.hpp>
#include <com/sun/star/beans/XPropertySet.hpp>
#include <com/sun/star/form/FormComponentType.hpp>
#include <svx/svdlayer.hxx>
#include <svx/svdoashp.hxx>
#include <svx/f3dchild.hxx>
#include <vcl/jsdialog/executor.hxx>
#include <algorithm>
#include <cmath>
#include <functional>
#include <map>
#include <optional>
#include <set>
#include <string_view>
#include <vector>
#include <COKit/COKit.hxx>
#include <sal/log.hxx>
#include <comphelper/propertysequence.hxx>
#include <comphelper/propertyvalue.hxx>
#include <comphelper/string.hxx>
#include <comphelper/hash.hxx>
#include <comphelper/sequenceashashmap.hxx>
#include <cppuhelper/implbase.hxx>
#include <editeng/colritem.hxx>
#include <editeng/eeitem.hxx>
#include <editeng/editids.hrc>
#include <editeng/editeng.hxx>
#include <editeng/editobj.hxx>
#include <editeng/editview.hxx>
#include <editeng/flditem.hxx>
#include <editeng/numitem.hxx>
#include <editeng/wghtitem.hxx>
#include <editeng/outliner.hxx>
#include <editeng/fhgtitem.hxx>
#include <editeng/outlobj.hxx>
#include <osl/conditn.hxx>
#include <osl/thread.hxx>
#include <sfx2/dispatch.hxx>
#include <sfx2/viewfrm.hxx>
#include <sfx2/sfxsids.hrc>
#include <svl/stritem.hxx>
#include <svl/intitem.hxx>
#include <svl/lstner.hxx>
#include <svx/sdgcpitm.hxx>
#include <svx/unoapi.hxx>
#include <svx/svdhdl.hxx>
#include <svx/svdograf.hxx>
#include <svx/svdopage.hxx>
#include <svx/svdoedge.hxx>
#include <svx/svdopath.hxx>
#include <basegfx/polygon/b2dpolygontools.hxx>
#include <svx/svdorect.hxx>
#include <svx/svdotable.hxx>
#include <svx/svdouno.hxx>
#include <svx/svdoutl.hxx>
#include <svx/sdtagitm.hxx>
#include <svx/sdtfsitm.hxx>
#include <svx/xfillit0.hxx>
#include <svx/xfilluseslidebackgrounditem.hxx>
#include <svx/xflclit.hxx>
#include <svx/xfltrit.hxx>
#include <svx/xlnedit.hxx>
#include <svx/xlnstit.hxx>
#include <svx/xlineit0.hxx>
#include <svx/xflgrit.hxx>
#include <svx/xlnwtit.hxx>
#include <com/sun/star/animations/XAnimateMotion.hpp>
#include <com/sun/star/animations/XAnimationNode.hpp>
#include <com/sun/star/animations/XAnimationNodeSupplier.hpp>
#include <com/sun/star/awt/Size.hpp>
#include <com/sun/star/awt/XLayoutConstrains.hpp>
#include <com/sun/star/container/XEnumerationAccess.hpp>
#include <com/sun/star/drawing/XMasterPagesSupplier.hpp>
#include <com/sun/star/table/XCellRange.hpp>
#include <com/sun/star/text/XText.hpp>
#include <svtools/colorcfg.hxx>
#include <unotools/datetime.hxx>
#include <o3tl/string_view.hxx>
#include <o3tl/unit_conversion.hxx>

#include <DrawDocShell.hxx>
#include <TransitionPreset.hxx>
#include <DrawViewShell.hxx>
#include <ViewShellBase.hxx>
#include <ViewShell.hxx>
#include <DrawViewShell.hxx>
#include <Window.hxx>
#include <svx/svdpagv.hxx>
#include <SlideshowLayerRenderer.hxx>
#include <sdpage.hxx>
#include <svx/svdomedia.hxx>
#include <unomodel.hxx>
#include <drawdoc.hxx>
#include <PreviewEditMode.hxx>
#include <SlideSectionManager.hxx>
#include <undo/undomanager.hxx>
#include <sfx2/request.hxx>
#include <unopage.hxx>

#include <svx/svxids.hrc>
#include <pres.hxx>
#include <navigatr.hxx>
#include <vcl/cursor.hxx>
#include <vcl/scheduler.hxx>
#include <vcl/vclevent.hxx>
#include <vcl/BitmapReadAccess.hxx>
#include <vcl/virdev.hxx>
#include <sfx2/sidebar/Sidebar.hxx>
#include <vcl/BitmapTools.hxx>
#include <vcl/filter/PngImageWriter.hxx>
#include <unotools/tempfile.hxx>
#include <osl/file.hxx>
#include <vcl/mapmod.hxx>
#include <vcl/outdev.hxx>
#include <vcl/svapp.hxx>
#include <com/sun/star/text/GraphicCrop.hpp>
#include <rtl/strbuf.hxx>
#include <sfx2/kit/callback.hxx>
#include <sfx2/kit/ParsedCommand.hxx>
#include <sfx2/kit/helper.hxx>
#include <comphelper/kit.hxx>
#include <comphelper/scopeguard.hxx>
#include <tools/datetime.hxx>

#include <config_cairo_rgba.h>

#include <chrono>
#include <thread>
#include <cstdlib>
#include <string_view>

using namespace css;
using namespace ::cpo;

static std::ostream& operator<<(std::ostream& os, ViewShellId id)
{
    os << static_cast<sal_Int32>(id);
    return os;
}

CPPUNIT_TEST_FIXTURE(SdTiledRenderingTest, testCreateDestroy)
{
    createDoc("dummy.odp");
    // Nothing to do, the tearDown call should cleanup.
}

CPPUNIT_TEST_FIXTURE(SdTiledRenderingTest, testCreateView)
{
    createDoc("dummy.odp");

    KitHelper::createView();
}

CPPUNIT_TEST_FIXTURE(SdTiledRenderingTest, testRegisterCallback)
{
    SdXImpressDocument* pXImpressDocument = createDoc("dummy.odp");
    sd::ViewShell* pViewShell = pXImpressDocument->GetDocShell()->GetViewShell();
    setupCOKitViewCallback(pViewShell->GetViewShellBase());

    // Start text edit of the empty title shape.
    SdPage* pActualPage = pViewShell->GetActualPage();
    SdrObject* pObject = pActualPage->GetObj(0);
    SdrView* pView = pViewShell->GetView();
    pView->SdrBeginTextEdit(pObject);
    CPPUNIT_ASSERT(pView->GetTextEditObject());

    // Check that the top left 256x256px tile would be invalidated.
    CPPUNIT_ASSERT(!m_aInvalidation.IsEmpty());
    ::tools::Rectangle aTopLeft(0, 0, 256*15, 256*15); // 1 px = 15 twips, assuming 96 DPI.
    CPPUNIT_ASSERT(m_aInvalidation.Overlaps(aTopLeft));
}

CPPUNIT_TEST_FIXTURE(SdTiledRenderingTest, testPostKeyEvent)
{
    SdXImpressDocument* pXImpressDocument = createDoc("dummy.odp");
    sd::ViewShell* pViewShell = pXImpressDocument->GetDocShell()->GetViewShell();
    SdPage* pActualPage = pViewShell->GetActualPage();
    SdrObject* pObject = pActualPage->GetObj(0);
    CPPUNIT_ASSERT_EQUAL(SdrObjKind::TitleText, pObject->GetObjIdentifier());
    SdrTextObj* pTextObj = static_cast<SdrTextObj*>(pObject);
    SdrView* pView = pViewShell->GetView();
    pView->MarkObj(pTextObj, pView->GetSdrPageView());
    SfxStringItem aInputString(SID_ATTR_CHAR, u"x"_ustr);
    pViewShell->GetViewFrame()->GetDispatcher()->ExecuteList(SID_ATTR_CHAR,
            SfxCallMode::SYNCHRON, { &aInputString });

    pXImpressDocument->postKeyEvent(COKitKeyEventType::DOWN, 'x', 0);
    pXImpressDocument->postKeyEvent(COKitKeyEventType::UP, 'x', 0);
    Scheduler::ProcessEventsToIdle();

    CPPUNIT_ASSERT(pView->GetTextEditObject());
    EditView& rEditView = pView->GetTextEditOutlinerView()->GetEditView();
    // Did we manage to enter a second character?
    CPPUNIT_ASSERT_EQUAL(static_cast<sal_Int32>(2), rEditView.GetSelection().start.nIndex);
    ESelection aWordSelection(0, 0, 0, 2); // start para, start char, end para, end char.
    rEditView.SetSelection(aWordSelection);
    // Did we enter the expected character?
    CPPUNIT_ASSERT_EQUAL(u"xx"_ustr, rEditView.GetSelected());
}

CPPUNIT_TEST_FIXTURE(SdTiledRenderingTest, testPostMouseEvent)
{
    SdXImpressDocument* pXImpressDocument = createDoc("dummy.odp");
    sd::ViewShell* pViewShell = pXImpressDocument->GetDocShell()->GetViewShell();
    SdPage* pActualPage = pViewShell->GetActualPage();
    SdrObject* pObject = pActualPage->GetObj(0);
    CPPUNIT_ASSERT_EQUAL(SdrObjKind::TitleText, pObject->GetObjIdentifier());
    SdrTextObj* pTextObj = static_cast<SdrTextObj*>(pObject);
    SdrView* pView = pViewShell->GetView();
    pView->MarkObj(pTextObj, pView->GetSdrPageView());
    SfxStringItem aInputString(SID_ATTR_CHAR, u"x"_ustr);
    pViewShell->GetViewFrame()->GetDispatcher()->ExecuteList(SID_ATTR_CHAR,
            SfxCallMode::SYNCHRON, { &aInputString });
    CPPUNIT_ASSERT(pView->GetTextEditObject());
    EditView& rEditView = pView->GetTextEditOutlinerView()->GetEditView();
    // Did we manage to go after the first character?
    CPPUNIT_ASSERT_EQUAL(static_cast<sal_Int32>(1), rEditView.GetSelection().start.nIndex);

    vcl::Cursor* pCursor = rEditView.GetCursor();
    Point aPosition(pCursor->GetPos().getX(), pCursor->GetPos().getY() + pCursor->GetSize().Height() / 2);
    aPosition.setX(aPosition.getX() - 1000);
    pXImpressDocument->postMouseEvent(COKitMouseEventType::BUTTONDOWN,
                                      o3tl::toTwips(aPosition.getX(), o3tl::Length::mm100), o3tl::toTwips(aPosition.getY(), o3tl::Length::mm100),
                                      1, MOUSE_LEFT, 0);
    pXImpressDocument->postMouseEvent(COKitMouseEventType::BUTTONUP,
                                      o3tl::toTwips(aPosition.getX(), o3tl::Length::mm100), o3tl::toTwips(aPosition.getY(), o3tl::Length::mm100),
                                      1, MOUSE_LEFT, 0);
    Scheduler::ProcessEventsToIdle();
    CPPUNIT_ASSERT(pView->GetTextEditObject());
    // The new cursor position must be before the first word.
    CPPUNIT_ASSERT_EQUAL(static_cast<sal_Int32>(0), rEditView.GetSelection().start.nIndex);
}

namespace
{
/// The title placeholder of the current page of dummy.odp, with the text "Hello" in place of its
/// prompt.
SdrObject* helloTitle(sd::ViewShell* pViewShell)
{
    SdrObject* pObject = pViewShell->GetActualPage()->GetObj(0);
    CPPUNIT_ASSERT_EQUAL(SdrObjKind::TitleText, pObject->GetObjIdentifier());
    uno::Reference<text::XTextRange> xShape(pObject->getUnoShape(), uno::UNO_QUERY);
    xShape->setString(u"Hello"_ustr);
    return pObject;
}

/// Moves the mouse to the middle of the object, without a press.
void restMouseOnCenter(SdXImpressDocument* pXImpressDocument, const SdrObject* pObject)
{
    const Point aCenter = pObject->GetLogicRect().Center();
    pXImpressDocument->postMouseEvent(COKitMouseEventType::MOVE,
                                      o3tl::toTwips(aCenter.getX(), o3tl::Length::mm100),
                                      o3tl::toTwips(aCenter.getY(), o3tl::Length::mm100), 1, 0, 0);
    Scheduler::ProcessEventsToIdle();
}
}

CPPUNIT_TEST_FIXTURE(SdTiledRenderingTest, testTypingOnSelectedObjectAppends)
{
    // Typing on a selected text object starts its edit with the typed text at the end of the
    // text, wherever the mouse is.
    SdXImpressDocument* pXImpressDocument = createDoc("dummy.odp");
    sd::ViewShell* pViewShell = pXImpressDocument->GetDocShell()->GetViewShell();
    SdrObject* pObject = helloTitle(pViewShell);
    SdrView* pView = pViewShell->GetView();
    CPPUNIT_ASSERT(!pView->IsTextEdit());

    // The mouse rests on the text, as after a click there and Escape.
    restMouseOnCenter(pXImpressDocument, pObject);

    pView->MarkObj(pObject, pView->GetSdrPageView());
    pXImpressDocument->postKeyEvent(COKitKeyEventType::DOWN, 'x', 0);
    pXImpressDocument->postKeyEvent(COKitKeyEventType::UP, 'x', 0);
    Scheduler::ProcessEventsToIdle();

    CPPUNIT_ASSERT(pView->IsTextEdit());
    EditView& rEditView = pView->GetTextEditOutlinerView()->GetEditView();
    CPPUNIT_ASSERT_EQUAL(static_cast<sal_Int32>(6), rEditView.GetSelection().start.nIndex);
    CPPUNIT_ASSERT_EQUAL(u"Hellox"_ustr, rEditView.getEditEngine().GetText(0));
}

CPPUNIT_TEST_FIXTURE(SdTiledRenderingTest, testTextToolOnSelectedObjectPutsTheCaretAtTheEnd)
{
    // The text tool begins the edit without a press, so the caret goes to the end of the text,
    // wherever the mouse is.
    SdXImpressDocument* pXImpressDocument = createDoc("dummy.odp");
    sd::ViewShell* pViewShell = pXImpressDocument->GetDocShell()->GetViewShell();
    SdrObject* pObject = helloTitle(pViewShell);
    SdrView* pView = pViewShell->GetView();

    restMouseOnCenter(pXImpressDocument, pObject);

    pView->MarkObj(pObject, pView->GetSdrPageView());
    dispatchCommand(mxComponent, u".uno:Text"_ustr, {});

    CPPUNIT_ASSERT(pView->IsTextEdit());
    EditView& rEditView = pView->GetTextEditOutlinerView()->GetEditView();
    CPPUNIT_ASSERT_EQUAL(static_cast<sal_Int32>(5), rEditView.GetSelection().start.nIndex);
}

CPPUNIT_TEST_FIXTURE(SdTiledRenderingTest, testPressWithTheTextToolPutsTheCaretThere)
{
    // A press on the text starts the edit with the caret at the press, also while the text tool
    // runs.
    SdXImpressDocument* pXImpressDocument = createDoc("dummy.odp");
    sd::ViewShell* pViewShell = pXImpressDocument->GetDocShell()->GetViewShell();
    SdrObject* pObject = helloTitle(pViewShell);
    SdrView* pView = pViewShell->GetView();
    pView->MarkObj(pObject, pView->GetSdrPageView());
    pView->SdrBeginTextEdit(pObject);
    OutlinerView* pOutlinerView = pView->GetTextEditOutlinerView();
    // The press goes where the caret shows between "He" and "llo". An empty selection moves the
    // caret only when it is shown again.
    pOutlinerView->SetSelection(ESelection(0, 2));
    pOutlinerView->ShowCursor(/*bGotoCursor=*/false);
    const vcl::Cursor* pCursor = pOutlinerView->GetEditView().GetCursor();
    const Point aPress(pCursor->GetPos().getX(),
                       pCursor->GetPos().getY() + pCursor->GetSize().Height() / 2);
    pView->SdrEndTextEdit();
    pView->UnmarkAll();
    CPPUNIT_ASSERT(!pView->IsTextEdit());

    dispatchCommand(mxComponent, u".uno:Text"_ustr, {});
    CPPUNIT_ASSERT(pViewShell->GetCurrentFunction());
    CPPUNIT_ASSERT_EQUAL(sal_uInt16(SID_ATTR_CHAR), pViewShell->GetCurrentFunction()->GetSlotID());

    pXImpressDocument->postMouseEvent(
        COKitMouseEventType::BUTTONDOWN, o3tl::toTwips(aPress.getX(), o3tl::Length::mm100),
        o3tl::toTwips(aPress.getY(), o3tl::Length::mm100), 1, MOUSE_LEFT, 0);
    pXImpressDocument->postMouseEvent(
        COKitMouseEventType::BUTTONUP, o3tl::toTwips(aPress.getX(), o3tl::Length::mm100),
        o3tl::toTwips(aPress.getY(), o3tl::Length::mm100), 1, MOUSE_LEFT, 0);
    Scheduler::ProcessEventsToIdle();

    CPPUNIT_ASSERT(pView->IsTextEdit());
    EditView& rEditView = pView->GetTextEditOutlinerView()->GetEditView();
    CPPUNIT_ASSERT_EQUAL(static_cast<sal_Int32>(2), rEditView.GetSelection().start.nIndex);
}

CPPUNIT_TEST_FIXTURE(SdTiledRenderingTest, testSetTextSelection)
{
    SdXImpressDocument* pXImpressDocument = createDoc("dummy.odp");
    uno::Reference<drawing::XDrawPage> xDrawPage(pXImpressDocument->getDrawPages()->getDrawPageByIndex(0));
    uno::Reference<text::XTextRange> xShape(xDrawPage->getShapeByIndex(0), uno::UNO_QUERY);
    xShape->setString(u"Aaa bbb."_ustr);
    // Create a selection on the second word.
    sd::ViewShell* pViewShell = pXImpressDocument->GetDocShell()->GetViewShell();
    SdPage* pActualPage = pViewShell->GetActualPage();
    SdrObject* pObject = pActualPage->GetObj(0);
    SdrView* pView = pViewShell->GetView();
    pView->SdrBeginTextEdit(pObject);
    CPPUNIT_ASSERT(pView->GetTextEditObject());
    EditView& rEditView = pView->GetTextEditOutlinerView()->GetEditView();
    ESelection aWordSelection(0, 4, 0, 7);
    rEditView.SetSelection(aWordSelection);
    // Did we indeed manage to select the second word?
    CPPUNIT_ASSERT_EQUAL(u"bbb"_ustr, rEditView.GetSelected());

    // Now use setTextSelection() to move the end of the selection 1000 twips right.
    vcl::Cursor* pCursor = rEditView.GetCursor();
    Point aEnd = pCursor->GetPos();
    aEnd.setX(aEnd.getX() + 1000);
    pXImpressDocument->setTextSelection(COKitSetTextSelectionType::END, aEnd.getX(), aEnd.getY());
    // The new selection must include the ending dot, too -- but not the first word.
    CPPUNIT_ASSERT_EQUAL(u"bbb."_ustr, rEditView.GetSelected());
}

// A reset of the text selection moves the cursor and leaves no text selected.
CPPUNIT_TEST_FIXTURE(SdTiledRenderingTest, testResetTextSelection)
{
    SdXImpressDocument* pXImpressDocument = createDoc("dummy.odp");
    uno::Reference<drawing::XDrawPage> xDrawPage(pXImpressDocument->getDrawPages()->getDrawPageByIndex(0));
    uno::Reference<text::XTextRange> xShape(xDrawPage->getShapeByIndex(0), uno::UNO_QUERY);
    xShape->setString(u"Aaa bbb."_ustr);
    sd::ViewShell* pViewShell = pXImpressDocument->GetDocShell()->GetViewShell();
    SdPage* pActualPage = pViewShell->GetActualPage();
    SdrObject* pObject = pActualPage->GetObj(0);
    SdrView* pView = pViewShell->GetView();
    pView->SdrBeginTextEdit(pObject);
    CPPUNIT_ASSERT(pView->GetTextEditObject());
    EditView& rEditView = pView->GetTextEditOutlinerView()->GetEditView();

    // The cursor visits the end of the text, so that its position there is known. An empty
    // selection leaves the position of the cursor to the caller, so it is updated here.
    rEditView.SetSelection(ESelection(0, 8, 0, 8));
    rEditView.ShowCursor();
    vcl::Cursor* pCursor = rEditView.GetCursor();
    Point aEndOfText(pCursor->GetPos().getX(), pCursor->GetPos().getY() + pCursor->GetSize().Height() / 2);
    rEditView.SetSelection(ESelection(0, 0, 0, 0));

    pXImpressDocument->setTextSelection(COKitSetTextSelectionType::RESET,
                                        o3tl::toTwips(aEndOfText.getX(), o3tl::Length::mm100),
                                        o3tl::toTwips(aEndOfText.getY(), o3tl::Length::mm100));

    CPPUNIT_ASSERT_EQUAL(ESelection(0, 8, 0, 8), rEditView.GetSelection());
}

CPPUNIT_TEST_FIXTURE(SdTiledRenderingTest, testGetTextSelection)
{
    SdXImpressDocument* pXImpressDocument = createDoc("dummy.odp");
    uno::Reference<drawing::XDrawPage> xDrawPage(pXImpressDocument->getDrawPages()->getDrawPageByIndex(0));
    uno::Reference<text::XTextRange> xShape(xDrawPage->getShapeByIndex(0), uno::UNO_QUERY);
    xShape->setString(u"Shape"_ustr);
    // Create a selection on the shape text.
    sd::ViewShell* pViewShell = pXImpressDocument->GetDocShell()->GetViewShell();
    SdPage* pActualPage = pViewShell->GetActualPage();
    SdrObject* pObject = pActualPage->GetObj(0);
    SdrView* pView = pViewShell->GetView();
    pView->SdrBeginTextEdit(pObject);
    CPPUNIT_ASSERT(pView->GetTextEditObject());
    EditView& rEditView = pView->GetTextEditOutlinerView()->GetEditView();
    ESelection aWordSelection(0, 0, 0, 5);
    rEditView.SetSelection(aWordSelection);
    // Did we indeed manage to copy the selected text?
    CPPUNIT_ASSERT_EQUAL("Shape"_ostr, apitest::helper::transferable::getTextSelection(pXImpressDocument->getSelection(), "text/plain;charset=utf-8"_ostr));

    // Make sure returned RTF is not empty.
    CPPUNIT_ASSERT(!apitest::helper::transferable::getTextSelection(pXImpressDocument->getSelection(), "text/rtf"_ostr).isEmpty());
}

CPPUNIT_TEST_FIXTURE(SdTiledRenderingTest, testSetGraphicSelection)
{
    SdXImpressDocument* pXImpressDocument = createDoc("shape.odp");
    sd::ViewShell* pViewShell = pXImpressDocument->GetDocShell()->GetViewShell();
    SdPage* pPage = pViewShell->GetActualPage();
    SdrObject* pObject = pPage->GetObj(0);
    SdrHdlList handleList(nullptr);
    pObject->AddToHdlList(handleList);
    // Make sure the rectangle has 8 handles: at each corner and at the center of each edge.
    CPPUNIT_ASSERT_EQUAL(static_cast<size_t>(8), handleList.GetHdlCount());
    // Take the bottom center one.
    SdrHdl* pHdl = handleList.GetHdl(6);
    CPPUNIT_ASSERT_EQUAL(int(SdrHdlKind::Lower), static_cast<int>(pHdl->GetKind()));
    ::tools::Rectangle aShapeBefore = pObject->GetSnapRect();
    // Resize.
    pXImpressDocument->setGraphicSelection(COKitSetGraphicSelectionType::START, o3tl::toTwips(pHdl->GetPos().getX(), o3tl::Length::mm100), o3tl::toTwips(pHdl->GetPos().getY(), o3tl::Length::mm100));
    pXImpressDocument->setGraphicSelection(COKitSetGraphicSelectionType::END, o3tl::toTwips(pHdl->GetPos().getX(), o3tl::Length::mm100), o3tl::toTwips(pHdl->GetPos().getY() + 1000, o3tl::Length::mm100));

    // Assert that view shell ID tracking works.
    sal_Int32 nView1 = KitHelper::getCurrentView();
    SdDrawDocument* pDocument = pXImpressDocument->GetDoc();
    sd::UndoManager* pUndoManager = pDocument->GetUndoManager();
    CPPUNIT_ASSERT_EQUAL(static_cast<size_t>(1), pUndoManager->GetUndoActionCount());
    auto pListAction = dynamic_cast<SfxListUndoAction*>(pUndoManager->GetUndoAction());
    CPPUNIT_ASSERT(pListAction);
    for (size_t i = 0; i < pListAction->maUndoActions.size(); ++i)
        // The second item was -1 here, view shell ID wasn't known.
        CPPUNIT_ASSERT_EQUAL(ViewShellId(nView1), pListAction->GetUndoAction(i)->GetViewShellId());

    ::tools::Rectangle aShapeAfter = pObject->GetSnapRect();
    // Check that a resize happened, but aspect ratio is not kept.
    CPPUNIT_ASSERT_EQUAL(aShapeBefore.getOpenWidth(), aShapeAfter.getOpenWidth());
    CPPUNIT_ASSERT(aShapeBefore.getOpenHeight() < aShapeAfter.getOpenHeight());
}

CPPUNIT_TEST_FIXTURE(SdTiledRenderingTest, testUndoShells)
{
    // Load a document and set the page size.
    SdXImpressDocument* pXImpressDocument = createDoc("shape.odp");
    cpo::uno::Sequence<beans::PropertyValue> aPropertyValues(comphelper::InitPropertySequence(
    {
        {u"AttributePageSize.Width"_ustr, cpo::uno::Any(static_cast<sal_Int32>(10000))},
        {u"AttributePageSize.Height"_ustr, cpo::uno::Any(static_cast<sal_Int32>(10000))},
    }));
    dispatchCommand(mxComponent, u".uno:AttributePageSize"_ustr, aPropertyValues);

    // Assert that view shell ID tracking works for SdUndoAction subclasses.
    SdDrawDocument* pDocument = pXImpressDocument->GetDoc();
    sd::UndoManager* pUndoManager = pDocument->GetUndoManager();
    CPPUNIT_ASSERT_EQUAL(static_cast<size_t>(1), pUndoManager->GetUndoActionCount());
    sal_Int32 nView1 = KitHelper::getCurrentView();
    // This was -1, SdUndoGroup did not track what view shell created it.
    CPPUNIT_ASSERT_EQUAL(ViewShellId(nView1), pUndoManager->GetUndoAction()->GetViewShellId());
}

CPPUNIT_TEST_FIXTURE(SdTiledRenderingTest, testResetSelection)
{
    SdXImpressDocument* pXImpressDocument = createDoc("dummy.odp");
    uno::Reference<drawing::XDrawPage> xDrawPage(pXImpressDocument->getDrawPages()->getDrawPageByIndex(0));
    uno::Reference<text::XTextRange> xShape(xDrawPage->getShapeByIndex(0), uno::UNO_QUERY);
    xShape->setString(u"Aaa bbb."_ustr);
    // Create a selection on the second word.
    sd::ViewShell* pViewShell = pXImpressDocument->GetDocShell()->GetViewShell();
    SdPage* pActualPage = pViewShell->GetActualPage();
    SdrObject* pObject = pActualPage->GetObj(0);
    SdrView* pView = pViewShell->GetView();
    pView->SdrBeginTextEdit(pObject);
    CPPUNIT_ASSERT(pView->GetTextEditObject());
    EditView& rEditView = pView->GetTextEditOutlinerView()->GetEditView();
    ESelection aWordSelection(0, 4, 0, 7);
    rEditView.SetSelection(aWordSelection);
    // Did we indeed manage to select the second word?
    CPPUNIT_ASSERT_EQUAL(u"bbb"_ustr, rEditView.GetSelected());

    // Now use resetSelection() to reset the selection.
    pXImpressDocument->resetSelection();
    CPPUNIT_ASSERT(!pView->GetTextEditObject());
}

namespace
{

std::vector<OUString> getCurrentParts(SdXImpressDocument* pDocument)
{
    int parts = pDocument->getParts();
    std::vector<OUString> result;

    result.reserve(parts);
    for (int i = 0; i < parts; i++)
    {
        result.push_back(pDocument->getPartName(i));
    }

    return result;
}

}

CPPUNIT_TEST_FIXTURE(SdTiledRenderingTest, testInsertDeletePage)
{
    SdXImpressDocument* pXImpressDocument = createDoc("insert-delete.odp");
    sd::ViewShell* pViewShell = pXImpressDocument->GetDocShell()->GetViewShell();
    setupCOKitViewCallback(pViewShell->GetViewShellBase());

    SdDrawDocument* pDoc = pXImpressDocument->GetDocShell()->GetDoc();
    CPPUNIT_ASSERT(pDoc);

    std::vector<OUString> aInserted =
    {
        u"Slide 1"_ustr, u"Slide 2"_ustr, u"Slide 3"_ustr, u"Slide 4"_ustr, u"Slide 5"_ustr,
        u"Slide 6"_ustr, u"Slide 7"_ustr, u"Slide 8"_ustr, u"Slide 9"_ustr, u"Slide 10"_ustr, u"Slide 11"_ustr
    };

    std::vector<OUString> aDeleted =
    {
        u"Slide 1"_ustr
    };

    // the document has 1 slide
    CPPUNIT_ASSERT_EQUAL(static_cast<sal_uInt16>(1), pDoc->GetSdPageCount(PageKind::Standard));

    cpo::uno::Sequence<beans::PropertyValue> aArgs;

    // Insert slides
    m_aDocumentSizeCondition.reset();
    for (unsigned it = 1; it <= 10; it++)
        dispatchCommand(mxComponent, u".uno:InsertPage"_ustr, aArgs);

    osl::Condition::Result aResult = m_aDocumentSizeCondition.wait(std::chrono::seconds(2));
    CPPUNIT_ASSERT_EQUAL(osl::Condition::result_ok, aResult);

    // Verify inserted slides
    std::vector<OUString> aPageList(getCurrentParts(pXImpressDocument));
    CPPUNIT_ASSERT_EQUAL(aPageList.size(), aInserted.size());

    for (auto it1 = aPageList.begin(), it2 = aInserted.begin(); it1 != aPageList.end(); ++it1, ++it2)
    {
        CPPUNIT_ASSERT_EQUAL(*it1, *it2);
    }

    // Delete slides
    m_aDocumentSizeCondition.reset();
    for (unsigned it = 1; it <= 10; it++)
        dispatchCommand(mxComponent, u".uno:DeletePage"_ustr, aArgs);

    aResult = m_aDocumentSizeCondition.wait(std::chrono::seconds(2));
    CPPUNIT_ASSERT_EQUAL(osl::Condition::result_ok, aResult);

    // Verify deleted slides
    aPageList = getCurrentParts(pXImpressDocument);
    CPPUNIT_ASSERT_EQUAL(aPageList.size(), aDeleted.size());
    for (auto it1 = aPageList.begin(), it2 = aDeleted.begin(); it1 != aPageList.end(); ++it1, ++it2)
    {
        CPPUNIT_ASSERT_EQUAL(*it1, *it2);
    }

    // Undo deleted slides
    m_aDocumentSizeCondition.reset();
    for (unsigned it = 1; it <= 10; it++)
        dispatchCommand(mxComponent, u".uno:Undo"_ustr, aArgs);

    aResult = m_aDocumentSizeCondition.wait(std::chrono::seconds(2));
    CPPUNIT_ASSERT_EQUAL(osl::Condition::result_ok, aResult);

    // Verify inserted slides
    aPageList = getCurrentParts(pXImpressDocument);
    CPPUNIT_ASSERT_EQUAL(aPageList.size(), aInserted.size());
    for (auto it1 = aPageList.begin(), it2 = aInserted.begin(); it1 != aPageList.end(); ++it1, ++it2)
    {
        CPPUNIT_ASSERT_EQUAL(*it1, *it2);
    }

    // Redo deleted slides
    m_aDocumentSizeCondition.reset();
    for (unsigned it = 1; it <= 10; it++)
        dispatchCommand(mxComponent, u".uno:Redo"_ustr, aArgs);

    aResult = m_aDocumentSizeCondition.wait(std::chrono::seconds(2));
    CPPUNIT_ASSERT_EQUAL(osl::Condition::result_ok, aResult);

    // Verify deleted slides
    aPageList = getCurrentParts(pXImpressDocument);
    CPPUNIT_ASSERT_EQUAL(aPageList.size(), aDeleted.size());
    for (auto it1 = aPageList.begin(), it2 = aDeleted.begin(); it1 != aPageList.end(); ++it1, ++it2)
    {
        CPPUNIT_ASSERT_EQUAL(*it1, *it2);
    }

    // the document has 1 slide
    CPPUNIT_ASSERT_EQUAL(static_cast<sal_uInt16>(1), pDoc->GetSdPageCount(PageKind::Standard));
}

CPPUNIT_TEST_FIXTURE(SdTiledRenderingTest, testInsertTable)
{
    SdXImpressDocument* pXImpressDocument = createDoc("dummy.odp");

    cpo::uno::Sequence<beans::PropertyValue> aArgs(comphelper::InitPropertySequence(
    {
        { u"Rows"_ustr, cpo::uno::Any(sal_Int32(3)) },
        { u"Columns"_ustr, cpo::uno::Any(sal_Int32(5)) }
    }));

    dispatchCommand(mxComponent, u".uno:InsertTable"_ustr, aArgs);

    // get the table
    sd::ViewShell* pViewShell = pXImpressDocument->GetDocShell()->GetViewShell();
    SdPage* pActualPage = pViewShell->GetActualPage();
    SdrObject* pObject = pActualPage->GetObj(1);
    CPPUNIT_ASSERT(pObject);

    // check that the table is not in the top left corner
    Point aPos(pObject->GetRelativePos());

    CPPUNIT_ASSERT(aPos.X() != 0);
    CPPUNIT_ASSERT(aPos.Y() != 0);
}

CPPUNIT_TEST_FIXTURE(SdTiledRenderingTest, testDeleteTable)
{
    SdXImpressDocument* pXImpressDocument = createDoc("dummy.odp");

    cpo::uno::Sequence<beans::PropertyValue> aArgs(comphelper::InitPropertySequence(
    {
        { u"Rows"_ustr, cpo::uno::Any(sal_Int32(3)) },
        { u"Columns"_ustr, cpo::uno::Any(sal_Int32(5)) }
    }));

    dispatchCommand(mxComponent, u".uno:InsertTable"_ustr, aArgs);
    sd::ViewShell* pViewShell = pXImpressDocument->GetDocShell()->GetViewShell();
    SdrView* pSdrView = pViewShell->GetView();
    const SdrMarkList& rMarkList = pSdrView->GetMarkedObjectList();
    CPPUNIT_ASSERT(rMarkList.GetMarkCount());
    pXImpressDocument->postKeyEvent(COKitKeyEventType::DOWN, 0, KEY_MOD1 | awt::Key::A);
    pXImpressDocument->postKeyEvent(COKitKeyEventType::UP, 0, KEY_MOD1 | awt::Key::A);
    pXImpressDocument->postKeyEvent(COKitKeyEventType::DOWN, 0, KEY_DELETE);
    pXImpressDocument->postKeyEvent(COKitKeyEventType::UP, 0, KEY_DELETE);
    Scheduler::ProcessEventsToIdle();
    CPPUNIT_ASSERT(!rMarkList.GetMarkCount());
}

CPPUNIT_TEST_FIXTURE(SdTiledRenderingTest, testPartHash)
{
    SdXImpressDocument* pDoc = createDoc("dummy.odp");

    int nParts = pDoc->getParts();
    for (int it = 0; it < nParts; it++)
    {
        CPPUNIT_ASSERT(!pDoc->getPartHash(it).isEmpty());
    }

    // check part that it does not exists
    CPPUNIT_ASSERT(pDoc->getPartHash(100).isEmpty());
}

CPPUNIT_TEST_FIXTURE(SdTiledRenderingTest, testResizeTable)
{
    // Load the document.
    SdXImpressDocument* pXImpressDocument = createDoc("table.odp");
    sd::ViewShell* pViewShell = pXImpressDocument->GetDocShell()->GetViewShell();
    SdPage* pActualPage = pViewShell->GetActualPage();
    SdrObject* pObject = pActualPage->GetObj(0);
    auto pTableObject = dynamic_cast<sdr::table::SdrTableObj*>(pObject);
    CPPUNIT_ASSERT(pTableObject);

    // Select the table by marking it + starting and ending text edit.
    SdrView* pView = pViewShell->GetView();
    pView->MarkObj(pObject, pView->GetSdrPageView());
    pView->SdrBeginTextEdit(pObject);
    pView->SdrEndTextEdit();

    // Remember the original row heights.
    uno::Reference<table::XColumnRowRange> xTable = pTableObject->getTable();
    uno::Reference<container::XIndexAccess> xRows = xTable->getRows();
    uno::Reference<beans::XPropertySet> xRow1(xRows->getByIndex(0), uno::UNO_QUERY);
    sal_Int32 nExpectedRow1 = xRow1->getPropertyValue(u"Size"_ustr).get<sal_Int32>();
    uno::Reference<beans::XPropertySet> xRow2(xRows->getByIndex(1), uno::UNO_QUERY);
    sal_Int32 nExpectedRow2 = xRow2->getPropertyValue(u"Size"_ustr).get<sal_Int32>();

    // Resize the upper row, decrease its height by 1 cm.
    uno::Sequence<beans::PropertyValue> aArgs(comphelper::InitPropertySequence({
        { u"BorderType"_ustr, uno::Any(u"row-middle"_ustr) },
        { u"Index"_ustr, uno::Any(sal_uInt16(0)) },
        { u"Offset"_ustr, uno::Any(sal_Int32(o3tl::toTwips(-1000, o3tl::Length::mm100))) },
    }));
    dispatchCommand(mxComponent, u".uno:TableChangeCurrentBorderPosition"_ustr, aArgs);

    // Remember the resized row heights.
    sal_Int32 nResizedRow1 = xRow1->getPropertyValue(u"Size"_ustr).get<sal_Int32>();
    CPPUNIT_ASSERT(nResizedRow1 < nExpectedRow1);
    sal_Int32 nResizedRow2 = xRow2->getPropertyValue(u"Size"_ustr).get<sal_Int32>();
    CPPUNIT_ASSERT_EQUAL(nExpectedRow2, nResizedRow2);

    // Now undo the resize.
    pXImpressDocument->GetDocShell()->GetUndoManager()->Undo();

    // Check the undo result.
    sal_Int32 nActualRow1 = xRow1->getPropertyValue(u"Size"_ustr).get<sal_Int32>();
    CPPUNIT_ASSERT_EQUAL(nExpectedRow1, nActualRow1);
    sal_Int32 nActualRow2 = xRow2->getPropertyValue(u"Size"_ustr).get<sal_Int32>();
    // Expected was 4000, actual was 4572, i.e. the second row after undo was larger than expected.
    CPPUNIT_ASSERT_EQUAL(nExpectedRow2, nActualRow2);
}

CPPUNIT_TEST_FIXTURE(SdTiledRenderingTest, testResizeTableColumn)
{
    // Load the document.
    SdXImpressDocument* pXImpressDocument = createDoc("table-column.odp");
    sd::ViewShell* pViewShell = pXImpressDocument->GetDocShell()->GetViewShell();
    SdPage* pActualPage = pViewShell->GetActualPage();
    SdrObject* pObject = pActualPage->GetObj(0);
    auto pTableObject = dynamic_cast<sdr::table::SdrTableObj*>(pObject);
    CPPUNIT_ASSERT(pTableObject);

    // Select the table by marking it + starting and ending text edit.
    SdrView* pView = pViewShell->GetView();
    pView->MarkObj(pObject, pView->GetSdrPageView());
    pView->SdrBeginTextEdit(pObject);
    pView->SdrEndTextEdit();

    // Remember the original cell widths.
    xmlDocUniquePtr pXmlDoc = parseXmlDump();
    OString aPrefix = "/SdDrawDocument/SdrModel/maPages/SdPage/SdrPage/SdrObjList/SdrTableObj/SdrTableObjImpl/TableLayouter/columns/"_ostr;
    sal_Int32 nExpectedColumn1 = getXPath(pXmlDoc, aPrefix + "TableLayouter_Layout[1]", "size").toInt32();
    sal_Int32 nExpectedColumn2 = getXPath(pXmlDoc, aPrefix + "TableLayouter_Layout[2]", "size").toInt32();
    pXmlDoc = nullptr;

    // Resize the left column, decrease its width by 1 cm.
    uno::Sequence<beans::PropertyValue> aArgs(comphelper::InitPropertySequence({
        { u"BorderType"_ustr, uno::Any(u"column-middle"_ustr) },
        { u"Index"_ustr, uno::Any(sal_uInt16(0)) },
        { u"Offset"_ustr, uno::Any(sal_Int32(o3tl::toTwips(-1000, o3tl::Length::mm100))) },
    }));
    dispatchCommand(mxComponent, u".uno:TableChangeCurrentBorderPosition"_ustr, aArgs);

    // Remember the resized column widths.
    pXmlDoc = parseXmlDump();
    sal_Int32 nResizedColumn1 = getXPath(pXmlDoc, aPrefix + "TableLayouter_Layout[1]", "size").toInt32();
    CPPUNIT_ASSERT(nResizedColumn1 < nExpectedColumn1);
    sal_Int32 nResizedColumn2 = getXPath(pXmlDoc, aPrefix + "TableLayouter_Layout[2]", "size").toInt32();
    CPPUNIT_ASSERT(nResizedColumn2 > nExpectedColumn2);
    pXmlDoc = nullptr;

    // Now undo the resize.
    pXImpressDocument->GetDocShell()->GetUndoManager()->Undo();

    // Check the undo result.
    pXmlDoc = parseXmlDump();
    sal_Int32 nActualColumn1 = getXPath(pXmlDoc, aPrefix + "TableLayouter_Layout[1]", "size").toInt32();
    // Expected was 7049, actual was 6048, i.e. the first column width after undo was 1cm smaller than expected.
    CPPUNIT_ASSERT_EQUAL(nExpectedColumn1, nActualColumn1);
    sal_Int32 nActualColumn2 = getXPath(pXmlDoc, aPrefix + "TableLayouter_Layout[2]", "size").toInt32();
    CPPUNIT_ASSERT_EQUAL(nExpectedColumn2, nActualColumn2);
    pXmlDoc = nullptr;
}

CPPUNIT_TEST_FIXTURE(SdTiledRenderingTest, testDragInnerTableEdgeKeepsSize)
{
    SdXImpressDocument* pXImpressDocument = createDoc("table.odp");
    sd::ViewShell* pViewShell = pXImpressDocument->GetDocShell()->GetViewShell();
    SdrObject* pObject = pViewShell->GetActualPage()->GetObj(0);
    auto pTableObject = dynamic_cast<sdr::table::SdrTableObj*>(pObject);
    CPPUNIT_ASSERT(pTableObject);

    // Select the table by marking it + starting and ending text edit.
    SdrView* pView = pViewShell->GetView();
    pView->MarkObj(pObject, pView->GetSdrPageView());
    pView->SdrBeginTextEdit(pObject);
    pView->SdrEndTextEdit();

    uno::Reference<table::XColumnRowRange> xTable = pTableObject->getTable();
    uno::Reference<beans::XPropertySet> xRow1(xTable->getRows()->getByIndex(0), uno::UNO_QUERY);
    sal_Int32 nExpectedRow1 = xRow1->getPropertyValue(u"Size"_ustr).get<sal_Int32>();

    // Drag the edge between the two rows up by 1 cm.
    Point aInnerRowEdge = pObject->GetSnapRect().Center();
    pXImpressDocument->setGraphicSelection(COKitSetGraphicSelectionType::START, o3tl::toTwips(aInnerRowEdge.getX(), o3tl::Length::mm100), o3tl::toTwips(aInnerRowEdge.getY(), o3tl::Length::mm100));
    pXImpressDocument->setGraphicSelection(COKitSetGraphicSelectionType::END, o3tl::toTwips(aInnerRowEdge.getX(), o3tl::Length::mm100), o3tl::toTwips(aInnerRowEdge.getY() - 1000, o3tl::Length::mm100));

    // The rows are resized with the markers outside the table, so the upper row keeps its height.
    sal_Int32 nActualRow1 = xRow1->getPropertyValue(u"Size"_ustr).get<sal_Int32>();
    CPPUNIT_ASSERT_EQUAL(nExpectedRow1, nActualRow1);
}

CPPUNIT_TEST_FIXTURE(SdTiledRenderingTest, testInnerTableEdgePointerDuringTextEdit)
{
    SdXImpressDocument* pXImpressDocument = createDoc("table.odp");
    sd::ViewShell* pViewShell = pXImpressDocument->GetDocShell()->GetViewShell();
    SdrObject* pObject = pViewShell->GetActualPage()->GetObj(0);
    auto pTableObject = dynamic_cast<sdr::table::SdrTableObj*>(pObject);
    CPPUNIT_ASSERT(pTableObject);

    // Add a third row, so the edge between the second and the third row is away from the top cell.
    uno::Reference<table::XColumnRowRange> xTable = pTableObject->getTable();
    xTable->getRows()->insertByIndex(2, 1);
    ::tools::Rectangle aThirdCell;
    pTableObject->getCellBounds(sdr::table::CellPos(0, 2), aThirdCell);

    // Edit the text of the top cell.
    SdrView* pView = pViewShell->GetView();
    pView->MarkObj(pObject, pView->GetSdrPageView());
    pTableObject->setActiveCell(sdr::table::CellPos(0, 0));
    pView->SdrBeginTextEdit(pObject);
    CPPUNIT_ASSERT(pView->IsTextEdit());

    // The table is not moved from an edge inside it while a cell is being edited, so the pointer
    // there is the plain arrow.
    const Point aInnerRowEdge(aThirdCell.Center().X(), aThirdCell.Top());
    CPPUNIT_ASSERT_EQUAL(PointerStyle::Arrow,
                         pView->GetPreferredPointer(aInnerRowEdge,
                                                    pViewShell->GetActiveWindow()->GetOutDev()));
}

CPPUNIT_TEST_FIXTURE(SdTiledRenderingTest, testResizeTableColumnDuringTextEdit)
{
    SdXImpressDocument* pXImpressDocument = createDoc("table-column.odp");
    sd::ViewShell* pViewShell = pXImpressDocument->GetDocShell()->GetViewShell();
    SdPage* pActualPage = pViewShell->GetActualPage();
    SdrObject* pObject = pActualPage->GetObj(0);
    auto pTableObject = dynamic_cast<sdr::table::SdrTableObj*>(pObject);
    CPPUNIT_ASSERT(pTableObject);

    // Put a long word without spaces into the first cell.
    SdrView* pView = pViewShell->GetView();
    pView->MarkObj(pObject, pView->GetSdrPageView());
    pTableObject->setActiveCell(sdr::table::CellPos(0, 0));
    pView->SdrBeginTextEdit(pObject);
    pView->GetTextEditOutlinerView()->InsertText(
        u"https://www.collaboraoffice.com/downloads/Collabora-Office-Flatpak-Nightly/"_ustr);
    pView->SdrEndTextEdit();

    // Edit the cell again, without changing its text.
    pTableObject->setActiveCell(sdr::table::CellPos(0, 0));
    pView->SdrBeginTextEdit(pObject);
    CPPUNIT_ASSERT(pView->IsTextEdit());
    Scheduler::ProcessEventsToIdle();

    // Make the first column 4 cm narrower while the cell is still being edited.
    uno::Sequence<beans::PropertyValue> aArgs(comphelper::InitPropertySequence({
        { u"BorderType"_ustr, uno::Any(u"column-middle"_ustr) },
        { u"Index"_ustr, uno::Any(sal_uInt16(0)) },
        { u"Offset"_ustr, uno::Any(sal_Int32(o3tl::toTwips(-4000, o3tl::Length::mm100))) },
    }));
    dispatchCommand(mxComponent, u".uno:TableChangeCurrentBorderPosition"_ustr, aArgs);
    CPPUNIT_ASSERT(pView->IsTextEdit());

    // The first row grows, so the text that now wraps onto more lines still fits inside the cell.
    // Without the fix, the cell kept its old height of about half the text height.
    ::tools::Rectangle aCellRect;
    pTableObject->getCellBounds(sdr::table::CellPos(0, 0), aCellRect);
    sal_Int32 nTextHeight = pView->GetTextEditOutliner()->GetTextHeight();
    CPPUNIT_ASSERT_GREATEREQUAL(nTextHeight, static_cast<sal_Int32>(aCellRect.GetHeight()));
}

CPPUNIT_TEST_FIXTURE(SdTiledRenderingTest, testTableRowFitsTextAfterUndo)
{
    SdXImpressDocument* pXImpressDocument = createDoc("table.odp");
    sd::ViewShell* pViewShell = pXImpressDocument->GetDocShell()->GetViewShell();
    SdrObject* pObject = pViewShell->GetActualPage()->GetObj(0);
    auto pTableObject = dynamic_cast<sdr::table::SdrTableObj*>(pObject);
    CPPUNIT_ASSERT(pTableObject);
    SdrView* pView = pViewShell->GetView();

    auto typeKey = [pXImpressDocument](int nCharCode, int nKeyCode) {
        pXImpressDocument->postKeyEvent(COKitKeyEventType::DOWN, nCharCode, nKeyCode);
        pXImpressDocument->postKeyEvent(COKitKeyEventType::UP, nCharCode, nKeyCode);
        Scheduler::ProcessEventsToIdle();
    };

    // Type six lines into the second cell, so the text is taller than the row was.
    pView->MarkObj(pObject, pView->GetSdrPageView());
    pTableObject->setActiveCell(sdr::table::CellPos(0, 1));
    pView->SdrBeginTextEdit(pObject);
    for (char cLine : std::string_view("abcdef"))
    {
        if (cLine != 'a')
            typeKey(0, KEY_RETURN);
        typeKey(cLine, 0);
    }
    pView->SdrEndTextEdit();

    // Delete the last three lines, then undo that outside text edit.
    pView->SdrBeginTextEdit(pObject);
    typeKey(0, KEY_MOD1 | KEY_END);
    for (int i = 0; i < 6; ++i)
        typeKey(0, KEY_BACKSPACE);
    pView->SdrEndTextEdit();
    pXImpressDocument->GetDocShell()->GetUndoManager()->Undo();

    // The row grows again to hold the six lines.
    uno::Reference<table::XCellRange> xCells = pTableObject->getTable();
    uno::Reference<awt::XLayoutConstrains> xCell(xCells->getCellByPosition(0, 1),
                                                 uno::UNO_QUERY);
    sal_Int32 nTextHeight = xCell->getMinimumSize().Height;
    xmlDocUniquePtr pXmlDoc = parseXmlDump();
    sal_Int32 nRowHeight
        = getXPath(pXmlDoc,
                   "/SdDrawDocument/SdrModel/maPages/SdPage/SdrPage/SdrObjList/SdrTableObj/"
                   "SdrTableObjImpl/TableLayouter/rows/TableLayouter_Layout[2]",
                   "size")
              .toInt32();
    // Without the accompanying fix in place, this test would have failed: the row kept the
    // height it had for three lines and the restored text ran past the cell.
    CPPUNIT_ASSERT_GREATEREQUAL(nTextHeight, nRowHeight);
}

CPPUNIT_TEST_FIXTURE(SdTiledRenderingTest, testViewCursors)
{
    // Create two views.
    SdXImpressDocument* pXImpressDocument = createDoc("shape.odp");
    SdTestViewCallback aView1;
    KitHelper::createView();
    SdTestViewCallback aView2;

    // Select the shape in the second view.
    sd::ViewShell* pViewShell = pXImpressDocument->GetDocShell()->GetViewShell();
    SdPage* pActualPage = pViewShell->GetActualPage();
    SdrObject* pObject = pActualPage->GetObj(0);
    SdrView* pView = pViewShell->GetView();
    pView->MarkObj(pObject, pView->GetSdrPageView());
    Scheduler::ProcessEventsToIdle();

    // First view notices that there was a selection change in the other view.
    CPPUNIT_ASSERT(aView1.m_bGraphicViewSelectionInvalidated);
    // Second view notices that there was a selection change in its own view.
    CPPUNIT_ASSERT(aView2.m_bGraphicSelectionInvalidated);
}

CPPUNIT_TEST_FIXTURE(SdTiledRenderingTest, testSlideTransitionOtherView)
{
    // Given an Impress document, with the Slide Transition sidebar panel open in the first
    // of two views co-editing the presentation:
    SdXImpressDocument* pXImpressDocument = createDoc("dummy.odp");
    SdTestViewCallback aView1;
    sfx2::sidebar::Sidebar::Setup(u"");
    Scheduler::ProcessEventsToIdle();
    dispatchCommand(mxComponent, u".uno:SidebarDeck.SdSlideTransitionDeck"_ustr, {});
    Scheduler::ProcessEventsToIdle();

    // Let the panel's deferred entry population timer run, so its gallery holds real
    // entries and the initial ("no transition") entry gets selected, the same as when a
    // user actually opens it.
    osl::Thread::wait(std::chrono::milliseconds(250));
    Scheduler::ProcessEventsToIdle();
    CPPUNIT_ASSERT(aView1.m_aJSDialogSelectCounts["transitions_icons"] > 0);
    aView1.m_aJSDialogSelectCounts.clear();

    KitHelper::createView();
    pXImpressDocument->initializeForTiledRendering(cpo::uno::Sequence<beans::PropertyValue>());
    SdTestViewCallback aView2;

    // When the second (now current) view sets the transition to a real preset, through the
    // property set, the same path the transition dispatch commands go through:
    const sd::TransitionPresetList& rPresets = sd::TransitionPreset::getTransitionPresetList();
    CPPUNIT_ASSERT(!rPresets.empty());
    const sd::TransitionPresetPtr& pPreset = rPresets.front();

    uno::Reference<beans::XPropertySet> xPage(
        pXImpressDocument->getDrawPages()->getDrawPageByIndex(0), uno::UNO_QUERY);
    xPage->setPropertyValue(u"TransitionType"_ustr, cpo::uno::Any(pPreset->getTransition()));
    xPage->setPropertyValue(u"TransitionSubtype"_ustr, cpo::uno::Any(pPreset->getSubtype()));
    xPage->setPropertyValue(u"TransitionDirection"_ustr, cpo::uno::Any(pPreset->getDirection()));
    xPage->setPropertyValue(u"TransitionFadeColor"_ustr, cpo::uno::Any(pPreset->getFadeColor()));
    Scheduler::ProcessEventsToIdle();

    // Then the first view's panel must pick up the new transition too, instead of showing a
    // stale value until the user navigates away from the slide and back.
    CPPUNIT_ASSERT(aView1.m_aJSDialogSelectCounts["transitions_icons"] > 0);
}

CPPUNIT_TEST_FIXTURE(SdTiledRenderingTest, testSlideTransitionNoRedundantSelectOnOtherEdit)
{
    // Given an Impress document with the Slide Transition sidebar panel open:
    SdXImpressDocument* pXImpressDocument = createDoc("dummy.odp");
    SdTestViewCallback aView;
    sfx2::sidebar::Sidebar::Setup(u"");
    Scheduler::ProcessEventsToIdle();
    dispatchCommand(mxComponent, u".uno:SidebarDeck.SdSlideTransitionDeck"_ustr, {});
    Scheduler::ProcessEventsToIdle();

    // Let the panel's deferred entry population timer run, so its gallery holds real
    // entries and a real one gets selected, the same as when a user actually opens it.
    osl::Thread::wait(std::chrono::milliseconds(250));
    Scheduler::ProcessEventsToIdle();

    // Sanity check the capture plumbing itself: building the panel selects the current
    // slide's transition, so this must have produced at least one recorded "select" action.
    // Without this check, a broken capture (wrong JSON field names, wrong control id) would
    // make the counter stay at 0 no matter what happens below, passing for the wrong reason.
    CPPUNIT_ASSERT(aView.m_aJSDialogSelectCounts["transitions_icons"] > 0);

    // Ignore the "select" actions sent while the panel was being built and populated.
    aView.m_aJSDialogSelectCounts.clear();

    // When another user edits the document without touching the current slide's
    // transition, twice, to rule out a one-shot fluke:
    pXImpressDocument->GetDocShell()->SetModified(true);
    Scheduler::ProcessEventsToIdle();
    pXImpressDocument->GetDocShell()->SetModified(true);
    Scheduler::ProcessEventsToIdle();

    // Then the panel must not resend a selection for an entry that is already selected.
    // Without the fix in place, this test would have failed: updateControls() reselected
    // the same entry unconditionally on every resync, sending a redundant "select" action
    // that resets the scroll position of every other user's gallery.
    CPPUNIT_ASSERT_EQUAL(0, aView.m_aJSDialogSelectCounts["transitions_icons"]);
}

CPPUNIT_TEST_FIXTURE(SdTiledRenderingTest, testViewCursorParts)
{
    // Create two views.
    SdXImpressDocument* pXImpressDocument = createDoc("shape.odp");
    SdTestViewCallback aView1;
    KitHelper::createView();
    pXImpressDocument->initializeForTiledRendering(cpo::uno::Sequence<beans::PropertyValue>());
    SdTestViewCallback aView2;

    // Select the shape in the second view.
    sd::ViewShell* pViewShell = pXImpressDocument->GetDocShell()->GetViewShell();
    SdPage* pActualPage = pViewShell->GetActualPage();
    SdrObject* pObject = pActualPage->GetObj(0);
    SdrView* pView = pViewShell->GetView();
    pView->MarkObj(pObject, pView->GetSdrPageView());
    Scheduler::ProcessEventsToIdle();
    // First view notices that there was a selection change in the other view.
    CPPUNIT_ASSERT(aView1.m_bGraphicViewSelectionInvalidated);
    pView->UnmarkAllObj(pView->GetSdrPageView());

    // Now switch to the second part in the second view.
    pXImpressDocument->setPart(1);
    aView2.m_nPart = 1;
    aView1.m_bGraphicViewSelectionInvalidated = false;
    pActualPage = pViewShell->GetActualPage();
    pObject = pActualPage->GetObj(0);
    pView->MarkObj(pObject, pView->GetSdrPageView());
    Scheduler::ProcessEventsToIdle();
    // First view ignores view selection, as it would be for part 1, and it's in part 0.
    // This failed when the "part" was always 0 in the callback.
    CPPUNIT_ASSERT(!aView1.m_bGraphicViewSelectionInvalidated);
}

CPPUNIT_TEST_FIXTURE(SdTiledRenderingTest, testCursorViews)
{
    // Create the first view.
    SdXImpressDocument* pXImpressDocument = createDoc("title-shape.odp");
    int nView1 = KitHelper::getCurrentView();
    SdTestViewCallback aView1;

    // Begin text edit on the only object on the slide.
    sd::ViewShell* pViewShell = pXImpressDocument->GetDocShell()->GetViewShell();
    SdrView* pView = pViewShell->GetView();
    pXImpressDocument->postKeyEvent(COKitKeyEventType::DOWN, 0, awt::Key::TAB);
    pXImpressDocument->postKeyEvent(COKitKeyEventType::UP, 0, awt::Key::TAB);
    pXImpressDocument->postKeyEvent(COKitKeyEventType::DOWN, 'x', 0);
    pXImpressDocument->postKeyEvent(COKitKeyEventType::UP, 'x', 0);
    Scheduler::ProcessEventsToIdle();
    CPPUNIT_ASSERT(pView->IsTextEdit());

    // Make sure that cursor state is not changed just because we create a second view.
    aView1.m_bCursorVisibleChanged = false;
    KitHelper::createView();
    pXImpressDocument->initializeForTiledRendering(cpo::uno::Sequence<beans::PropertyValue>());
    Scheduler::ProcessEventsToIdle();
    CPPUNIT_ASSERT(!aView1.m_bCursorVisibleChanged);

    // Make sure that typing in the first view causes an invalidation in the
    // second view as well, even if the second view was created after begin
    // text edit in the first view.
    SdTestViewCallback aView2;
    // This failed: the second view didn't get a lock notification, even if the
    // first view already started text edit.
    CPPUNIT_ASSERT(aView2.m_bViewLock);
    // The second view also sees the border of the shape whose text the first view edits.
    CPPUNIT_ASSERT(aView2.m_bGraphicViewSelectionInvalidated);
    KitHelper::setView(nView1);
    aView2.m_bTilesInvalidated = false;
    pXImpressDocument->postKeyEvent(COKitKeyEventType::DOWN, 'x', 0);
    pXImpressDocument->postKeyEvent(COKitKeyEventType::UP, 'x', 0);
    Scheduler::ProcessEventsToIdle();
    // This failed: the second view was not invalidated when pressing a key in
    // the first view.
    CPPUNIT_ASSERT(aView2.m_bTilesInvalidated);
}

CPPUNIT_TEST_FIXTURE(SdTiledRenderingTest, testViewOnOtherSlideGetsEachChangeOnce)
{
    // A presentation is open in three views. The first two show the first slide, and the third
    // one shows the second slide.
    SdXImpressDocument* pXImpressDocument = createDoc("dummy.odp");
    int nView1 = KitHelper::getCurrentView();
    SdTestViewCallback aView1;
    KitHelper::createView();
    pXImpressDocument->initializeForTiledRendering({});
    SdTestViewCallback aView2;
    KitHelper::createView();
    pXImpressDocument->initializeForTiledRendering({});
    SdTestViewCallback aView3;
    pXImpressDocument->setPart(1);
    Scheduler::ProcessEventsToIdle();

    // The first view types into a shape on the first slide, and the second view shows the
    // typing as well.
    KitHelper::setView(nView1);
    sd::ViewShell* pViewShell = pXImpressDocument->GetDocShell()->GetViewShell();
    pXImpressDocument->postKeyEvent(COKitKeyEventType::DOWN, 0, awt::Key::TAB);
    pXImpressDocument->postKeyEvent(COKitKeyEventType::UP, 0, awt::Key::TAB);
    pXImpressDocument->postKeyEvent(COKitKeyEventType::DOWN, 0, awt::Key::F2);
    pXImpressDocument->postKeyEvent(COKitKeyEventType::UP, 0, awt::Key::F2);
    Scheduler::ProcessEventsToIdle();
    CPPUNIT_ASSERT(pViewShell->GetView()->IsTextEdit());
    aView1.m_aInvalidations.clear();
    aView3.m_aInvalidations.clear();
    aView3.m_aInvalidationParts.clear();
    pXImpressDocument->postKeyEvent(COKitKeyEventType::DOWN, 'x', 0);
    pXImpressDocument->postKeyEvent(COKitKeyEventType::UP, 'x', 0);
    Scheduler::ProcessEventsToIdle();

    // The third view gets the changes of the first slide once, the same ones the first view
    // gets, and not a second copy from the second view.
    CPPUNIT_ASSERT(!aView3.m_aInvalidations.empty());
    for (int nPart : aView3.m_aInvalidationParts)
        CPPUNIT_ASSERT_EQUAL(0, nPart);
    CPPUNIT_ASSERT_EQUAL(aView1.m_aInvalidations.size(), aView3.m_aInvalidations.size());
}

CPPUNIT_TEST_FIXTURE(SdTiledRenderingTest, testChangeToUnshownSlideInvalidatesItForCurrentView)
{
    // A presentation is open in two views. The first one shows the second slide, and the second
    // one shows the first slide.
    SdXImpressDocument* pXImpressDocument = createDoc("dummy.odp");
    int nView1 = KitHelper::getCurrentView();
    SdTestViewCallback aView1;
    pXImpressDocument->setPart(1);
    KitHelper::createView();
    pXImpressDocument->initializeForTiledRendering({});
    SdTestViewCallback aView2;
    pXImpressDocument->setPart(0);
    // The second view paints the first slide, the way a client showing it would.
    std::vector<unsigned char> aPixmap(256 * 256 * 4, 0);
    ScopedVclPtrInstance<VirtualDevice> pDevice(DeviceFormat::WITHOUT_ALPHA);
    pDevice->SetOutputSizePixelScaleOffsetAndKitBuffer(Size(256, 256), 1.0, Point(),
                                                       aPixmap.data());
    pXImpressDocument->paintTile(*pDevice, 256, 256, 0, 0, 15360, 15360);
    Scheduler::ProcessEventsToIdle();

    // The first view, which is current, moves a shape on the first slide, a slide it does not
    // show.
    KitHelper::setView(nView1);
    SdPage* pFirstSlide
        = pXImpressDocument->GetDocShell()->GetDoc()->GetSdPage(0, PageKind::Standard);
    SdrObject* pObject = pFirstSlide->GetObj(0);
    aView1.m_aInvalidations.clear();
    aView1.m_aInvalidationParts.clear();
    pObject->Move(Size(1000, 1000));
    Scheduler::ProcessEventsToIdle();

    // The first view is told that the first slide changed, so it can redraw its preview of that
    // slide.
    CPPUNIT_ASSERT(std::find(aView1.m_aInvalidationParts.begin(),
                             aView1.m_aInvalidationParts.end(), 0)
                   != aView1.m_aInvalidationParts.end());
}

CPPUNIT_TEST_FIXTURE(SdTiledRenderingTest, testCursorVisibility_SingleClick)
{
    // Single-clicking in a text box enters editing only
    // when it's on the text, even if it's the default text.

    // Load doc.
    SdXImpressDocument* pXImpressDocument = createDoc("dummy.odp");
    SdTestViewCallback aView1;

    // Begin text edit on the only object on the slide.
    sd::ViewShell* pViewShell = pXImpressDocument->GetDocShell()->GetViewShell();
    SdPage* pActualPage = pViewShell->GetActualPage();
    SdrObject* pObject1 = pActualPage->GetObj(0);
    CPPUNIT_ASSERT(pObject1 != nullptr);
    CPPUNIT_ASSERT_EQUAL(SdrObjKind::TitleText, pObject1->GetObjIdentifier());
    SdrTextObj* pTextObject = static_cast<SdrTextObj*>(pObject1);

    // Click once outside of the text (in the first quartile) => no editing.
    const ::tools::Rectangle aRect = pTextObject->GetCurrentBoundRect();
    const auto cornerX = o3tl::toTwips(aRect.Left() + (aRect.getOpenWidth() / 4), o3tl::Length::mm100);
    const auto cornerY = o3tl::toTwips(aRect.Top() + (aRect.getOpenHeight() / 4), o3tl::Length::mm100);
    pXImpressDocument->postMouseEvent(COKitMouseEventType::BUTTONDOWN,
                                      cornerX, cornerY,
                                      1, MOUSE_LEFT, 0);
    pXImpressDocument->postMouseEvent(COKitMouseEventType::BUTTONUP,
                                      cornerX, cornerY,
                                      1, MOUSE_LEFT, 0);
    Scheduler::ProcessEventsToIdle();

    // No editing.
    CPPUNIT_ASSERT(!pViewShell->GetView()->IsTextEdit());
    CPPUNIT_ASSERT(!aView1.m_bCursorVisible);

    // Click again, now on the text, in the center, to start editing.
    const auto centerX = o3tl::toTwips(aRect.Left() + (aRect.getOpenWidth() / 2), o3tl::Length::mm100);
    const auto centerY = o3tl::toTwips(aRect.Top() + (aRect.getOpenHeight() / 2), o3tl::Length::mm100);
    pXImpressDocument->postMouseEvent(COKitMouseEventType::BUTTONDOWN,
                                      centerX, centerY,
                                      1, MOUSE_LEFT, 0);
    pXImpressDocument->postMouseEvent(COKitMouseEventType::BUTTONUP,
                                      centerX, centerY,
                                      1, MOUSE_LEFT, 0);
    Scheduler::ProcessEventsToIdle();

    // We must be in text editing mode and have cursor visible.
    CPPUNIT_ASSERT(pViewShell->GetView()->IsTextEdit());
    CPPUNIT_ASSERT(aView1.m_bCursorVisible);
}


CPPUNIT_TEST_FIXTURE(SdTiledRenderingTest, testCursorVisibility_DoubleClick)
{
    // Double-clicking anywhere in the TextBox should start editing.

    // Create the first view.
    SdXImpressDocument* pXImpressDocument = createDoc("dummy.odp");
    SdTestViewCallback aView1;

    // Begin text edit on the only object on the slide.
    sd::ViewShell* pViewShell = pXImpressDocument->GetDocShell()->GetViewShell();
    SdPage* pActualPage = pViewShell->GetActualPage();
    SdrObject* pObject1 = pActualPage->GetObj(0);
    CPPUNIT_ASSERT(pObject1 != nullptr);
    CPPUNIT_ASSERT_EQUAL(SdrObjKind::TitleText, pObject1->GetObjIdentifier());
    SdrTextObj* pTextObject = static_cast<SdrTextObj*>(pObject1);

    // Double-click outside the text to enter edit mode.
    const ::tools::Rectangle aRect = pTextObject->GetCurrentBoundRect();
    const auto cornerX = o3tl::toTwips(aRect.Left() + (aRect.getOpenWidth() / 4), o3tl::Length::mm100);
    const auto cornerY = o3tl::toTwips(aRect.Top() + (aRect.getOpenHeight() / 4), o3tl::Length::mm100);
    pXImpressDocument->postMouseEvent(COKitMouseEventType::BUTTONDOWN,
                                      cornerX, cornerY,
                                      2, MOUSE_LEFT, 0);
    pXImpressDocument->postMouseEvent(COKitMouseEventType::BUTTONUP,
                                      cornerX, cornerY,
                                      2, MOUSE_LEFT, 0);
    Scheduler::ProcessEventsToIdle();

    // We must be in text editing mode and have cursor visible.
    CPPUNIT_ASSERT(pViewShell->GetView()->IsTextEdit());
    CPPUNIT_ASSERT(aView1.m_bCursorVisible);
}

CPPUNIT_TEST_FIXTURE(SdTiledRenderingTest, testEmptyGraphicBulletParagraphClick)
{
    // Clicking an empty graphic-bullet paragraph must enter text-edit mode.
    SdXImpressDocument* pXImpressDocument = createDoc("empty-paragraph-click.odp");
    SdTestViewCallback aView1;

    sd::ViewShell* pViewShell = pXImpressDocument->GetDocShell()->GetViewShell();
    SdPage* pActualPage = pViewShell->GetActualPage();
    SdrObject* pObject = pActualPage->GetObj(0);
    CPPUNIT_ASSERT(pObject);
    CPPUNIT_ASSERT_EQUAL(SdrObjKind::OutlineText, pObject->GetObjIdentifier());
    SdrTextObj* pTextObject = static_cast<SdrTextObj*>(pObject);

    // X: 2 cm from left (near the bullet — hit-test X-tolerance is 2 cm).
    // Y: vertical middle of the 3-paragraph box — lands on the empty row.
    const ::tools::Rectangle aRect = pTextObject->GetCurrentBoundRect();
    const auto nX = o3tl::toTwips(aRect.Left() + 2000, o3tl::Length::mm100);
    const auto nY
        = o3tl::toTwips(aRect.Top() + aRect.getOpenHeight() / 2, o3tl::Length::mm100);

    pXImpressDocument->postMouseEvent(COKitMouseEventType::BUTTONDOWN, nX, nY, 1, MOUSE_LEFT, 0);
    pXImpressDocument->postMouseEvent(COKitMouseEventType::BUTTONUP, nX, nY, 1, MOUSE_LEFT, 0);
    Scheduler::ProcessEventsToIdle();

    // Must be in text-edit mode with cursor visible.
    CPPUNIT_ASSERT(pViewShell->GetView()->IsTextEdit());
    CPPUNIT_ASSERT(aView1.m_bCursorVisible);

    // Cursor must be on the middle empty paragraph (index 1), not a neighbour.
    EditView& rEditView = pViewShell->GetView()->GetTextEditOutlinerView()->GetEditView();
    CPPUNIT_ASSERT_EQUAL(sal_Int32(1), rEditView.GetSelection().start.nPara);
}

/// Selects an object of the current slide and starts to edit its text, as a user does by
/// pressing Enter.
static void beginTextEditByEnter(SdXImpressDocument* pXImpressDocument, size_t nObject = 0)
{
    sd::ViewShell* pViewShell = pXImpressDocument->GetDocShell()->GetViewShell();
    SdrView* pView = pViewShell->GetView();
    pView->MarkObj(pViewShell->GetActualPage()->GetObj(nObject), pView->GetSdrPageView());
    pXImpressDocument->postKeyEvent(COKitKeyEventType::DOWN, 0, KEY_RETURN);
    pXImpressDocument->postKeyEvent(COKitKeyEventType::UP, 0, KEY_RETURN);
    Scheduler::ProcessEventsToIdle();
    CPPUNIT_ASSERT(pView->IsTextEdit());
}

/// Clicks the left mouse button nClicks times at a point of the text being edited, given in
/// 100th mm from the top left corner of its paper.
static void clickAtTextPos(SdXImpressDocument* pXImpressDocument, const EditView& rEditView,
                           const Point& rPaperPos, int nClicks)
{
    const Point aPos = rPaperPos + rEditView.GetOutputArea().TopLeft()
                       - rEditView.GetVisArea().TopLeft();
    const auto nX = o3tl::toTwips(aPos.X(), o3tl::Length::mm100);
    const auto nY = o3tl::toTwips(aPos.Y(), o3tl::Length::mm100);
    for (int nClick = 1; nClick <= nClicks; ++nClick)
    {
        pXImpressDocument->postMouseEvent(COKitMouseEventType::BUTTONDOWN, nX, nY, nClick,
                                          MOUSE_LEFT, 0);
        pXImpressDocument->postMouseEvent(COKitMouseEventType::BUTTONUP, nX, nY, nClick,
                                          MOUSE_LEFT, 0);
    }
    Scheduler::ProcessEventsToIdle();
}

/// Asserts that the whole of the paragraphs nFirstPara to nLastPara of the edited text is
/// selected, and nothing else.
static void assertParagraphsSelected(SdrView* pView, sal_Int32 nFirstPara, sal_Int32 nLastPara)
{
    OutlinerView* pOutlinerView = pView->GetTextEditOutlinerView();
    CPPUNIT_ASSERT(pOutlinerView);
    ESelection aSelection = pOutlinerView->GetSelection();
    aSelection.Adjust();
    CPPUNIT_ASSERT_EQUAL(nFirstPara, aSelection.start.nPara);
    CPPUNIT_ASSERT_EQUAL(sal_Int32(0), aSelection.start.nIndex);
    CPPUNIT_ASSERT_EQUAL(nLastPara, aSelection.end.nPara);
    CPPUNIT_ASSERT_EQUAL(pOutlinerView->GetOutliner().GetEditEngine().GetTextLen(nLastPara),
                         aSelection.end.nIndex);
}

CPPUNIT_TEST_FIXTURE(SdTiledRenderingTest, testBulletClickZones)
{
    // Given a bulleted item "Text" being edited in the outline placeholder, with the cursor at
    // its end:
    SdXImpressDocument* pXImpressDocument = createDoc("paste_text_onslide.odp");
    sd::ViewShell* pViewShell = pXImpressDocument->GetDocShell()->GetViewShell();
    SdrView* pView = pViewShell->GetView();
    beginTextEditByEnter(pXImpressDocument, 1);
    OutlinerView* pOutlinerView = pView->GetTextEditOutlinerView();
    CPPUNIT_ASSERT(pOutlinerView);
    pOutlinerView->SetSelection(ESelection(0, 4));
    Outliner& rOutliner = pOutlinerView->GetOutliner();
    const EditView& rEditView = pOutlinerView->GetEditView();
    const EBulletInfo aBulletInfo = rOutliner.GetBulletInfo(0);
    CPPUNIT_ASSERT(aBulletInfo.bVisible);
    // The first character of the item, as tall as its line.
    const tools::Rectangle aFirstCharacter
        = rOutliner.GetEditEngine().GetCharacterBounds(EPaM(0, 0));

    // When the bullet is clicked, then the whole item is selected:
    clickAtTextPos(pXImpressDocument, rEditView, aBulletInfo.aBounds.Center(), 1);
    CPPUNIT_ASSERT(pView->IsTextEdit());
    assertParagraphsSelected(pView, 0, 0);

    // When the space between the bullet and the text is clicked, then the cursor moves to the
    // start of the item and no text is selected. Without the fix in place, the whole space kept
    // for the bullet selected the item:
    pOutlinerView->SetSelection(ESelection(0, 4));
    const tools::Long nGap
        = aBulletInfo.aBounds.Right() + aFirstCharacter.GetHeight() / 5;
    CPPUNIT_ASSERT_LESS(aFirstCharacter.Left(), nGap);
    clickAtTextPos(pXImpressDocument, rEditView, Point(nGap, aBulletInfo.aBounds.Center().Y()),
                   1);
    ESelection aSelection = pView->GetTextEditOutlinerView()->GetSelection();
    CPPUNIT_ASSERT(!aSelection.HasRange());
    CPPUNIT_ASSERT_EQUAL(sal_Int32(0), aSelection.start.nPara);
    CPPUNIT_ASSERT_EQUAL(sal_Int32(0), aSelection.start.nIndex);

    // When the bullet is clicked three times, then the item stays selected:
    pOutlinerView->SetSelection(ESelection(0, 4));
    clickAtTextPos(pXImpressDocument, rEditView, aBulletInfo.aBounds.Center(), 3);
    assertParagraphsSelected(pView, 0, 0);
}

CPPUNIT_TEST_FIXTURE(SdTiledRenderingTest, testBulletClickSelectsSubItems)
{
    // Given a bulleted item of several words with a sub-item, being edited in the outline
    // placeholder:
    SdXImpressDocument* pXImpressDocument = createDoc("paste_text_onslide.odp");
    sd::ViewShell* pViewShell = pXImpressDocument->GetDocShell()->GetViewShell();
    SdrView* pView = pViewShell->GetView();
    beginTextEditByEnter(pXImpressDocument, 1);
    OutlinerView* pOutlinerView = pView->GetTextEditOutlinerView();
    CPPUNIT_ASSERT(pOutlinerView);
    Outliner& rOutliner = pOutlinerView->GetOutliner();
    pOutlinerView->SetSelection(ESelection(0, 4));
    for (char16_t cCharacter : u" of several words")
    {
        if (!cCharacter)
            break;
        pXImpressDocument->postKeyEvent(COKitKeyEventType::DOWN, cCharacter, 0);
        pXImpressDocument->postKeyEvent(COKitKeyEventType::UP, cCharacter, 0);
    }
    for (sal_uInt16 nKey : { KEY_RETURN, KEY_TAB })
    {
        pXImpressDocument->postKeyEvent(COKitKeyEventType::DOWN, 0, nKey);
        pXImpressDocument->postKeyEvent(COKitKeyEventType::UP, 0, nKey);
    }
    pXImpressDocument->postKeyEvent(COKitKeyEventType::DOWN, 'x', 0);
    pXImpressDocument->postKeyEvent(COKitKeyEventType::UP, 'x', 0);
    Scheduler::ProcessEventsToIdle();
    CPPUNIT_ASSERT_EQUAL(u"Text of several words"_ustr, rOutliner.GetEditEngine().GetText(0));
    CPPUNIT_ASSERT_EQUAL(sal_Int32(2), rOutliner.GetParagraphCount());
    CPPUNIT_ASSERT_EQUAL(sal_Int16(rOutliner.GetDepth(0) + 1), rOutliner.GetDepth(1));
    const EditView& rEditView = pOutlinerView->GetEditView();
    const EBulletInfo aBulletInfo = rOutliner.GetBulletInfo(0);
    CPPUNIT_ASSERT(aBulletInfo.bVisible);

    // When the bullet of the item is clicked once, twice or three times, then each time the item
    // and its sub-item are selected, so that a drag moves them together, and the sub-item stays
    // shown. Without the fix in place, the second click of a double click selected the first
    // word:
    for (int nClicks = 1; nClicks <= 3; ++nClicks)
    {
        pOutlinerView->SetSelection(ESelection(0, 4));
        clickAtTextPos(pXImpressDocument, rEditView, aBulletInfo.aBounds.Center(), nClicks);
        CPPUNIT_ASSERT(rOutliner.IsExpanded(0));
        assertParagraphsSelected(pView, 0, 1);
    }
}

/// Returns the position of the left edge of a character of the text being edited, at the vertical
/// middle of the character, in twips.
static Point getCharacterPosition(const OutlinerView& rOutlinerView, sal_Int32 nPara,
                                  sal_Int32 nIndex)
{
    const EditView& rEditView = rOutlinerView.GetEditView();
    ::tools::Rectangle aBounds
        = rEditView.getEditEngine().GetCharacterBounds(EPaM(nPara, nIndex));
    Point aPosition(aBounds.Left() + 1, aBounds.Center().Y());
    aPosition += rEditView.GetOutputArea().TopLeft() - rEditView.GetVisArea().TopLeft();
    return o3tl::convert(aPosition, o3tl::Length::mm100, o3tl::Length::twip);
}

CPPUNIT_TEST_FIXTURE(SdTiledRenderingTest, testDragTextSelection)
{
    // Given a text being edited, with "Para" of its first paragraph selected:
    SdXImpressDocument* pXImpressDocument = createDoc("empty-paragraph-click.odp");
    sd::ViewShell* pViewShell = pXImpressDocument->GetDocShell()->GetViewShell();
    SdrView* pView = pViewShell->GetView();
    beginTextEditByEnter(pXImpressDocument);
    OutlinerView* pOutlinerView = pView->GetTextEditOutlinerView();
    CPPUNIT_ASSERT(pOutlinerView);
    pOutlinerView->SetSelection(ESelection(0, 0, 0, 4));

    // When the selection is dragged to the start of the third paragraph:
    const Point aStart = getCharacterPosition(*pOutlinerView, 0, 1);
    const Point aEnd = getCharacterPosition(*pOutlinerView, 2, 0);
    pXImpressDocument->postMouseEvent(COKitMouseEventType::BUTTONDOWN, aStart.X(), aStart.Y(), 1,
                                      MOUSE_LEFT, 0);
    pXImpressDocument->postMouseEvent(COKitMouseEventType::MOVE, aEnd.X(), aEnd.Y(), 1,
                                      MOUSE_LEFT, 0);
    pXImpressDocument->postMouseEvent(COKitMouseEventType::MOVE, aEnd.X(), aEnd.Y(), 1,
                                      MOUSE_LEFT, 0);
    pXImpressDocument->postMouseEvent(COKitMouseEventType::BUTTONUP, aEnd.X(), aEnd.Y(), 1,
                                      MOUSE_LEFT, 0);
    Scheduler::ProcessEventsToIdle();

    // Then the selected text moves there. Without the fix in place, the text stayed where it was,
    // because the drag never ended with a drop.
    CPPUNIT_ASSERT(pView->IsTextEdit());
    EditEngine& rEditEngine = pView->GetTextEditOutlinerView()->GetEditView().getEditEngine();
    CPPUNIT_ASSERT_EQUAL(u"graph1"_ustr, rEditEngine.GetText(sal_Int32(0)));
    CPPUNIT_ASSERT_EQUAL(u"ParaParagraph3"_ustr, rEditEngine.GetText(sal_Int32(2)));
}

CPPUNIT_TEST_FIXTURE(SdTiledRenderingTest, testClientOpensURLFieldCtrlClickedInTextEdit) {
    // Given a text being edited, with a URL field at the start of its first paragraph:
    SdXImpressDocument * const document = createDoc("empty-paragraph-click.odp");
    SdTestViewCallback callback;
    sd::ViewShell * const viewShell = document->GetDocShell()->GetViewShell();
    SdrView * const view = viewShell->GetView();
    beginTextEditByEnter(document);
    OutlinerView * const outlinerView = view->GetTextEditOutlinerView();
    CPPUNIT_ASSERT(outlinerView);
    outlinerView->SetSelection(ESelection(0, 0, 0, 4));
    outlinerView->InsertField(SvxFieldItem(
        SvxURLField(u"https://cool.example/page.odp"_ustr, u"link"_ustr, SvxURLFormat::Repr),
        EE_FEATURE_FIELD));

    // When Ctrl+clicking the field:
    auto const field = getCharacterPosition(*outlinerView, 0, 0);
    document->postMouseEvent(
        COKitMouseEventType::BUTTONDOWN, field.X(), field.Y(), 1, MOUSE_LEFT, KEY_MOD1);
    document->postMouseEvent(
        COKitMouseEventType::BUTTONUP, field.X(), field.Y(), 1, MOUSE_LEFT, KEY_MOD1);
    Scheduler::ProcessEventsToIdle();

    // Then the client is told to open the URL:
    CPPUNIT_ASSERT_EQUAL("https://cool.example/page.odp"_ostr, callback.m_aHyperlinkClicked);
}

CPPUNIT_TEST_FIXTURE(SdTiledRenderingTest, testLocalDocumentOpensForeignObjectOnItsOwn) {
    // Given a document from a local file, with an object of a foreign type selected:
    SdXImpressDocument * const document = createDoc("foreign-object.fodp");
    sd::ViewShell * const viewShell = document->GetDocShell()->GetViewShell();
    SdrView * const view = viewShell->GetView();
    view->MarkObj(viewShell->GetActualPage()->GetObj(0), view->GetSdrPageView());
    auto const frames = mxDesktop->getFrames()->getCount();

    // When activating the object:
    document->postKeyEvent(COKitKeyEventType::DOWN, 0, KEY_RETURN);
    document->postKeyEvent(COKitKeyEventType::UP, 0, KEY_RETURN);
    Scheduler::ProcessEventsToIdle();

    // Then the object opens as a document of its own, in a frame of its own:
    CPPUNIT_ASSERT_EQUAL(frames + 1, mxDesktop->getFrames()->getCount());
    uno::Reference<util::XCloseable> const frame(
        mxDesktop->getFrames()->getByIndex(frames), uno::UNO_QUERY_THROW);
    frame->close(true);
}

CPPUNIT_TEST_FIXTURE(SdTiledRenderingTest, testRemoteDocumentOpensNoForeignObjectOnItsOwn) {
    // Given a document from a remote server, with an object of a foreign type selected:
    loadWithParams(
        createFileURL(u"foreign-object.fodp"),
        comphelper::InitPropertySequence({ { u"RemoteDocument"_ustr, uno::Any(true) } }));
    auto const document = dynamic_cast<SdXImpressDocument *>(mxComponent.get());
    CPPUNIT_ASSERT(document);
    document->initializeForTiledRendering({});
    sd::ViewShell * const viewShell = document->GetDocShell()->GetViewShell();
    SdrView * const view = viewShell->GetView();
    view->MarkObj(viewShell->GetActualPage()->GetObj(0), view->GetSdrPageView());
    auto const frames = mxDesktop->getFrames()->getCount();

    // When activating the object:
    document->postKeyEvent(COKitKeyEventType::DOWN, 0, KEY_RETURN);
    document->postKeyEvent(COKitKeyEventType::UP, 0, KEY_RETURN);
    Scheduler::ProcessEventsToIdle();

    // Then no document of its own opens:
    CPPUNIT_ASSERT_EQUAL(frames, mxDesktop->getFrames()->getCount());
}

CPPUNIT_TEST_FIXTURE(SdTiledRenderingTest, testCursorVisibility_MultiView)
{
    // Create the first view.
    SdXImpressDocument* pXImpressDocument = createDoc("dummy.odp");
    const int nView1 = KitHelper::getCurrentView();
    SdTestViewCallback aView1;

    // Begin text edit on the only object on the slide.
    sd::ViewShell* pViewShell = pXImpressDocument->GetDocShell()->GetViewShell();
    SdPage* pActualPage = pViewShell->GetActualPage();
    SdrObject* pObject1 = pActualPage->GetObj(0);
    CPPUNIT_ASSERT(pObject1);
    CPPUNIT_ASSERT_EQUAL(SdrObjKind::TitleText, pObject1->GetObjIdentifier());
    SdrTextObj* pTextObject = static_cast<SdrTextObj*>(pObject1);

    // Make sure that cursor state is not changed just because we create a second view.
    KitHelper::createView();
    pXImpressDocument->initializeForTiledRendering(cpo::uno::Sequence<beans::PropertyValue>());
    const int nView2 = KitHelper::getCurrentView();
    Scheduler::ProcessEventsToIdle();
    CPPUNIT_ASSERT_EQUAL(false, aView1.m_bCursorVisibleChanged);
    CPPUNIT_ASSERT_EQUAL(false, aView1.m_aViewCursorVisibilities[nView2]);

    // Also check that the second view gets the notifications.
    SdTestViewCallback aView2;

    KitHelper::setView(nView1);

    ::tools::Rectangle aRect = pTextObject->GetCurrentBoundRect();
    const auto centerX = o3tl::toTwips(aRect.Left() + (aRect.getOpenWidth() / 2), o3tl::Length::mm100);
    const auto centerY = o3tl::toTwips(aRect.Top() + (aRect.getOpenHeight() / 2), o3tl::Length::mm100);
    pXImpressDocument->postMouseEvent(COKitMouseEventType::BUTTONDOWN,
                                      centerX, centerY,
                                      2, MOUSE_LEFT, 0);
    pXImpressDocument->postMouseEvent(COKitMouseEventType::BUTTONUP,
                                      centerX, centerY,
                                      2, MOUSE_LEFT, 0);
    Scheduler::ProcessEventsToIdle();

    // We must be in text editing mode and have cursor visible.
    CPPUNIT_ASSERT(pViewShell->GetView()->IsTextEdit());
    CPPUNIT_ASSERT(aView1.m_bCursorVisible);
    CPPUNIT_ASSERT_EQUAL(false, aView1.m_aViewCursorVisibilities[nView2]);

    CPPUNIT_ASSERT_EQUAL(false, aView2.m_bCursorVisible);
    CPPUNIT_ASSERT_EQUAL(false, aView2.m_aViewCursorVisibilities[nView1]);
    CPPUNIT_ASSERT_EQUAL(false, aView2.m_aViewCursorVisibilities[nView2]);
}

CPPUNIT_TEST_FIXTURE(SdTiledRenderingTest, testCursorVisibility_Escape)
{
    // Load doc.
    SdXImpressDocument* pXImpressDocument = createDoc("dummy.odp");
    SdTestViewCallback aView1;

    // Begin text edit on the only object on the slide.
    sd::ViewShell* pViewShell = pXImpressDocument->GetDocShell()->GetViewShell();
    SdPage* pActualPage = pViewShell->GetActualPage();
    SdrObject* pObject1 = pActualPage->GetObj(0);
    CPPUNIT_ASSERT(pObject1 != nullptr);
    CPPUNIT_ASSERT_EQUAL(SdrObjKind::TitleText, pObject1->GetObjIdentifier());
    SdrTextObj* pTextObject = static_cast<SdrTextObj*>(pObject1);

    // Click once on the text to start editing.
    const ::tools::Rectangle aRect = pTextObject->GetCurrentBoundRect();
    const auto centerX = o3tl::toTwips(aRect.Left() + (aRect.getOpenWidth() / 2), o3tl::Length::mm100);
    const auto centerY = o3tl::toTwips(aRect.Top() + (aRect.getOpenHeight() / 2), o3tl::Length::mm100);
    pXImpressDocument->postMouseEvent(COKitMouseEventType::BUTTONDOWN,
                                      centerX, centerY,
                                      1, MOUSE_LEFT, 0);
    pXImpressDocument->postMouseEvent(COKitMouseEventType::BUTTONUP,
                                      centerX, centerY,
                                      1, MOUSE_LEFT, 0);
    Scheduler::ProcessEventsToIdle();

    // We must be in text editing mode and have cursor visible.
    CPPUNIT_ASSERT(pViewShell->GetView()->IsTextEdit());
    CPPUNIT_ASSERT(aView1.m_bCursorVisible);

    // End editing by pressing the escape key.
    pXImpressDocument->postKeyEvent(COKitKeyEventType::DOWN, 0, awt::Key::ESCAPE);
    pXImpressDocument->postKeyEvent(COKitKeyEventType::UP, 0, awt::Key::ESCAPE);
    Scheduler::ProcessEventsToIdle();

    // We must be in text editing mode and have cursor visible.
    CPPUNIT_ASSERT(!pViewShell->GetView()->IsTextEdit());
    CPPUNIT_ASSERT_EQUAL(false, aView1.m_bCursorVisible);
}

CPPUNIT_TEST_FIXTURE(SdTiledRenderingTest, testViewLock)
{
    // Load a document that has a shape and create two views.
    SdXImpressDocument* pXImpressDocument = createDoc("shape.odp");
    SdTestViewCallback aView1;
    KitHelper::createView();
    pXImpressDocument->initializeForTiledRendering(cpo::uno::Sequence<beans::PropertyValue>());

    // Begin text edit in the second view and assert that the first gets a lock
    // notification.
    sd::ViewShell* pViewShell = pXImpressDocument->GetDocShell()->GetViewShell();
    SdPage* pActualPage = pViewShell->GetActualPage();
    SdrObject* pObject = pActualPage->GetObj(0);
    SdrView* pView = pViewShell->GetView();
    aView1.m_bViewLock = false;
    pView->SdrBeginTextEdit(pObject);
    CPPUNIT_ASSERT(aView1.m_bViewLock);

    // End text edit in the second view, and assert that the lock is removed in
    // the first view.
    pView->SdrEndTextEdit();
    CPPUNIT_ASSERT(!aView1.m_bViewLock);
}

CPPUNIT_TEST_FIXTURE(SdTiledRenderingTest, testTextEditLockedAndTakeOver)
{
    // A view that cannot edit a shape learns which view holds it, and can take the shape over with
    // the text of that view kept.
    SdXImpressDocument* pXImpressDocument = createDoc("title-shape.odp");
    int nView1 = KitHelper::getCurrentView();
    SdTestViewCallback aView1;
    sd::ViewShell* pViewShell1 = pXImpressDocument->GetDocShell()->GetViewShell();
    SdrView* pView1 = pViewShell1->GetView();
    KitHelper::createView();
    pXImpressDocument->initializeForTiledRendering(cpo::uno::Sequence<beans::PropertyValue>());
    int nView2 = KitHelper::getCurrentView();
    SdTestViewCallback aView2;
    sd::ViewShell* pViewShell2 = pXImpressDocument->GetDocShell()->GetViewShell();
    SdrView* pView2 = pViewShell2->GetView();
    CPPUNIT_ASSERT(pView1 != pView2);

    // The first view types into the shape.
    KitHelper::setView(nView1);
    pXImpressDocument->postKeyEvent(COKitKeyEventType::DOWN, 0, awt::Key::TAB);
    pXImpressDocument->postKeyEvent(COKitKeyEventType::UP, 0, awt::Key::TAB);
    pXImpressDocument->postKeyEvent(COKitKeyEventType::DOWN, 'x', 0);
    pXImpressDocument->postKeyEvent(COKitKeyEventType::UP, 'x', 0);
    Scheduler::ProcessEventsToIdle();
    CPPUNIT_ASSERT(pView1->IsTextEdit());

    // The second view types into the same shape. It cannot edit the shape, and it learns that
    // the first view holds it.
    KitHelper::setView(nView2);
    pXImpressDocument->postKeyEvent(COKitKeyEventType::DOWN, 0, awt::Key::TAB);
    pXImpressDocument->postKeyEvent(COKitKeyEventType::UP, 0, awt::Key::TAB);
    pXImpressDocument->postKeyEvent(COKitKeyEventType::DOWN, 'y', 0);
    pXImpressDocument->postKeyEvent(COKitKeyEventType::UP, 'y', 0);
    Scheduler::ProcessEventsToIdle();
    CPPUNIT_ASSERT(!pView2->IsTextEdit());
    CPPUNIT_ASSERT_EQUAL(nView1, aView2.m_nTextEditLockedViewId);
    CPPUNIT_ASSERT_EQUAL(std::string("refused"), aView2.m_aTextEditLockedReason);

    // The second view takes the shape over. The text of the first view stays in the shape, and
    // the first view learns that the second view edits the shape now.
    SfxInt32Item aViewId(FN_PARAM_1, nView1);
    SfxStringItem aObjectId(FN_PARAM_2,
                            OUString::number(pView1->GetTextEditObject()->GetUniqueID()));
    pViewShell2->GetViewFrame()->GetDispatcher()->ExecuteList(
        SID_TAKE_OVER_TEXT_EDIT, SfxCallMode::SYNCHRON, { &aViewId, &aObjectId });
    Scheduler::ProcessEventsToIdle();
    CPPUNIT_ASSERT(!pView1->IsTextEdit());
    CPPUNIT_ASSERT(pView2->IsTextEdit());
    SdrTextObj* pTextObject = pView2->GetTextEditObject();
    CPPUNIT_ASSERT(pTextObject);
    CPPUNIT_ASSERT_EQUAL(u"Drawing in the slidex"_ustr,
                         pTextObject->GetOutlinerParaObject()->GetTextObject().GetText(0));
    CPPUNIT_ASSERT_EQUAL(nView2, aView1.m_nTextEditLockedViewId);
    CPPUNIT_ASSERT_EQUAL(std::string("takenover"), aView1.m_aTextEditLockedReason);

    // The text of the first view is an undo step of the first view, as when its own user leaves
    // the text.
    SfxUndoManager* pUndoManager = pXImpressDocument->GetDocShell()->GetUndoManager();
    CPPUNIT_ASSERT(pUndoManager->GetUndoActionCount() > 0);
    CPPUNIT_ASSERT_EQUAL(sal_Int32(pViewShell1->GetViewShellBase().GetViewShellId()),
                         sal_Int32(pUndoManager->GetUndoAction()->GetViewShellId()));
}

CPPUNIT_TEST_FIXTURE(SdTiledRenderingTest, testClientOpensURLFieldClickedInTextOfOtherView)
{
    // Given a shape with a URL field, whose text a first view edits:
    SdXImpressDocument* pXImpressDocument = createDoc("title-shape.odp");
    int nView1 = KitHelper::getCurrentView();
    sd::ViewShell* pViewShell1 = pXImpressDocument->GetDocShell()->GetViewShell();
    SdrView* pView1 = pViewShell1->GetView();
    SdrObject* pShape = pViewShell1->GetActualPage()->GetObj(0);
    pView1->MarkObj(pShape, pView1->GetSdrPageView());
    pView1->SdrBeginTextEdit(pShape);
    OutlinerView* pOutlinerView = pView1->GetTextEditOutlinerView();
    CPPUNIT_ASSERT(pOutlinerView);
    pOutlinerView->SetSelection(ESelection(0, 0, 0, 0));
    pOutlinerView->InsertField(SvxFieldItem(
        SvxURLField(u"https://cool.example/page.odp"_ustr, u"link"_ustr, SvxURLFormat::Repr),
        EE_FEATURE_FIELD));
    // The middle of the field, away from the handles of the shape when it is selected.
    const Point aFieldStart = getCharacterPosition(*pOutlinerView, 0, 0);
    const Point aFieldEnd = getCharacterPosition(*pOutlinerView, 0, 1);
    const Point aField((aFieldStart.X() + aFieldEnd.X()) / 2, aFieldStart.Y());
    pView1->SdrEndTextEdit();
    pView1->MarkObj(pShape, pView1->GetSdrPageView());
    pView1->SdrBeginTextEdit(pShape);
    CPPUNIT_ASSERT(pView1->IsTextEdit());

    KitHelper::createView();
    pXImpressDocument->initializeForTiledRendering(cpo::uno::Sequence<beans::PropertyValue>());
    int nView2 = KitHelper::getCurrentView();
    SdTestViewCallback aView2;
    SdrView* pView2 = pXImpressDocument->GetDocShell()->GetViewShell()->GetView();
    CPPUNIT_ASSERT(pView1 != pView2);

    // When a second view clicks the field:
    pXImpressDocument->postMouseEvent(COKitMouseEventType::BUTTONDOWN, aField.X(), aField.Y(), 1,
                                      MOUSE_LEFT, 0);
    pXImpressDocument->postMouseEvent(COKitMouseEventType::BUTTONUP, aField.X(), aField.Y(), 1,
                                      MOUSE_LEFT, 0);
    Scheduler::ProcessEventsToIdle();

    // Then the client of the second view is told to open the URL, and the first view keeps
    // editing the text. Without the fix in place, the click only asked to edit the text, which
    // the first view holds, so the second view could not open the link.
    CPPUNIT_ASSERT_EQUAL("https://cool.example/page.odp"_ostr, aView2.m_aHyperlinkClicked);
    CPPUNIT_ASSERT(!pView2->IsTextEdit());

    // The same holds when the second view has the shape selected, as after a click on its text
    // away from the field.
    aView2.m_aHyperlinkClicked.clear();
    pView2->MarkObj(pShape, pView2->GetSdrPageView());
    KitHelper::setView(nView2);
    pXImpressDocument->postMouseEvent(COKitMouseEventType::BUTTONDOWN, aField.X(), aField.Y(), 1,
                                      MOUSE_LEFT, 0);
    pXImpressDocument->postMouseEvent(COKitMouseEventType::BUTTONUP, aField.X(), aField.Y(), 1,
                                      MOUSE_LEFT, 0);
    Scheduler::ProcessEventsToIdle();
    CPPUNIT_ASSERT_EQUAL("https://cool.example/page.odp"_ostr, aView2.m_aHyperlinkClicked);
    CPPUNIT_ASSERT(!pView2->IsTextEdit());
    KitHelper::setView(nView1);
    CPPUNIT_ASSERT(pView1->IsTextEdit());
}

CPPUNIT_TEST_FIXTURE(SdTiledRenderingTest, testViewLockChangedOnlyOnTextChange)
{
    // The views learn when the text of a locked shape changes, and not when its caret only moves.
    SdXImpressDocument* pXImpressDocument = createDoc("title-shape.odp");
    int nView1 = KitHelper::getCurrentView();
    SdTestViewCallback aView1;
    sd::View* pView1 = pXImpressDocument->GetDocShell()->GetViewShell()->GetView();
    KitHelper::createView();
    pXImpressDocument->initializeForTiledRendering(cpo::uno::Sequence<beans::PropertyValue>());
    SdTestViewCallback aView2;

    // The first view types into the shape. The second view learns that the text changed, and so
    // does the first view.
    KitHelper::setView(nView1);
    pXImpressDocument->postKeyEvent(COKitKeyEventType::DOWN, 0, awt::Key::TAB);
    pXImpressDocument->postKeyEvent(COKitKeyEventType::UP, 0, awt::Key::TAB);
    pXImpressDocument->postKeyEvent(COKitKeyEventType::DOWN, 'x', 0);
    pXImpressDocument->postKeyEvent(COKitKeyEventType::UP, 'x', 0);
    Scheduler::ProcessEventsToIdle();
    CPPUNIT_ASSERT(pView1->IsTextEdit());
    CPPUNIT_ASSERT(aView2.m_bViewLock);
    CPPUNIT_ASSERT_EQUAL(1, aView2.m_nViewLockChanged);
    CPPUNIT_ASSERT_EQUAL(1, aView1.m_nViewLockChanged);

    // The first view moves the caret. The text stays as it was, so no view hears of a change.
    pXImpressDocument->postKeyEvent(COKitKeyEventType::DOWN, 0, awt::Key::LEFT);
    pXImpressDocument->postKeyEvent(COKitKeyEventType::UP, 0, awt::Key::LEFT);
    pXImpressDocument->postKeyEvent(COKitKeyEventType::DOWN, 0, awt::Key::HOME);
    pXImpressDocument->postKeyEvent(COKitKeyEventType::UP, 0, awt::Key::HOME);
    Scheduler::ProcessEventsToIdle();
    CPPUNIT_ASSERT(pView1->IsTextEdit());
    CPPUNIT_ASSERT_EQUAL(1, aView2.m_nViewLockChanged);
    CPPUNIT_ASSERT_EQUAL(1, aView1.m_nViewLockChanged);

    // The first view makes the text bold. That changes the text, so the second view hears of it
    // once a second has passed since the last message.
    pXImpressDocument->postKeyEvent(COKitKeyEventType::DOWN, 0, KEY_SHIFT + KEY_END);
    pXImpressDocument->postKeyEvent(COKitKeyEventType::UP, 0, KEY_SHIFT + KEY_END);
    dispatchCommand(mxComponent, u".uno:Bold"_ustr, {});
    Scheduler::ProcessEventsToIdle();
    CPPUNIT_ASSERT(pView1->IsTextEdit());
    if (pView1->GetTextEditModifiedTimer().IsActive())
        pView1->GetTextEditModifiedTimer().Invoke();
    CPPUNIT_ASSERT_EQUAL(2, aView2.m_nViewLockChanged);
}

CPPUNIT_TEST_FIXTURE(SdTiledRenderingTest, testViewLockUnchangedInEmptyPlaceholder)
{
    // The prompt of an empty placeholder goes away when a view starts to edit it, and no view hears
    // of a change of the text as long as nobody types.
    SdXImpressDocument* pXImpressDocument = createDoc("dummy.odp");
    int nView1 = KitHelper::getCurrentView();
    SdTestViewCallback aView1;
    sd::ViewShell* pViewShell1 = pXImpressDocument->GetDocShell()->GetViewShell();
    SdrView* pView1 = pViewShell1->GetView();
    SdrObject* pPlaceholder = pViewShell1->GetActualPage()->GetObj(0);
    CPPUNIT_ASSERT(pPlaceholder->IsEmptyPresObj());
    KitHelper::createView();
    pXImpressDocument->initializeForTiledRendering(cpo::uno::Sequence<beans::PropertyValue>());
    SdTestViewCallback aView2;

    // The first view clicks into the empty title.
    KitHelper::setView(nView1);
    const ::tools::Rectangle aRect = pPlaceholder->GetCurrentBoundRect();
    const auto nX = o3tl::toTwips(aRect.Center().X(), o3tl::Length::mm100);
    const auto nY = o3tl::toTwips(aRect.Center().Y(), o3tl::Length::mm100);
    pXImpressDocument->postMouseEvent(COKitMouseEventType::BUTTONDOWN, nX, nY, 1, MOUSE_LEFT, 0);
    pXImpressDocument->postMouseEvent(COKitMouseEventType::BUTTONUP, nX, nY, 1, MOUSE_LEFT, 0);
    Scheduler::ProcessEventsToIdle();
    CPPUNIT_ASSERT_EQUAL(static_cast<SdrTextObj*>(pPlaceholder), pView1->GetTextEditObject());
    CPPUNIT_ASSERT(aView2.m_bViewLock);
    CPPUNIT_ASSERT_EQUAL(0, aView1.m_nViewLockChanged);
    CPPUNIT_ASSERT_EQUAL(0, aView2.m_nViewLockChanged);
}

CPPUNIT_TEST_FIXTURE(SdTiledRenderingTest, testViewLockUnchangedOnTakeOverOfEmptyPlaceholder)
{
    // A view that takes over an empty placeholder and types nothing has not changed its text, and
    // neither has the view that edited it before.
    SdXImpressDocument* pXImpressDocument = createDoc("dummy.odp");
    int nView1 = KitHelper::getCurrentView();
    SdTestViewCallback aView1;
    sd::ViewShell* pViewShell1 = pXImpressDocument->GetDocShell()->GetViewShell();
    SdrView* pView1 = pViewShell1->GetView();
    SdrObject* pPlaceholder = pViewShell1->GetActualPage()->GetObj(0);
    CPPUNIT_ASSERT(pPlaceholder->IsEmptyPresObj());
    KitHelper::createView();
    pXImpressDocument->initializeForTiledRendering(cpo::uno::Sequence<beans::PropertyValue>());
    SdTestViewCallback aView2;
    sd::ViewShell* pViewShell2 = pXImpressDocument->GetDocShell()->GetViewShell();
    SdrView* pView2 = pViewShell2->GetView();
    CPPUNIT_ASSERT(pView1 != pView2);

    // The first view clicks into the empty title.
    KitHelper::setView(nView1);
    const ::tools::Rectangle aRect = pPlaceholder->GetCurrentBoundRect();
    const auto nX = o3tl::toTwips(aRect.Center().X(), o3tl::Length::mm100);
    const auto nY = o3tl::toTwips(aRect.Center().Y(), o3tl::Length::mm100);
    pXImpressDocument->postMouseEvent(COKitMouseEventType::BUTTONDOWN, nX, nY, 1, MOUSE_LEFT, 0);
    pXImpressDocument->postMouseEvent(COKitMouseEventType::BUTTONUP, nX, nY, 1, MOUSE_LEFT, 0);
    Scheduler::ProcessEventsToIdle();
    CPPUNIT_ASSERT(pView1->IsTextEdit());

    // The second view takes the title over.
    KitHelper::setView(KitHelper::getView(pViewShell2->GetViewShellBase()));
    SfxInt32Item aViewId(FN_PARAM_1, nView1);
    SfxStringItem aObjectId(FN_PARAM_2, OUString::number(pPlaceholder->GetUniqueID()));
    pViewShell2->GetViewFrame()->GetDispatcher()->ExecuteList(
        SID_TAKE_OVER_TEXT_EDIT, SfxCallMode::SYNCHRON, { &aViewId, &aObjectId });
    Scheduler::ProcessEventsToIdle();
    CPPUNIT_ASSERT(!pView1->IsTextEdit());
    CPPUNIT_ASSERT_EQUAL(static_cast<SdrTextObj*>(pPlaceholder), pView2->GetTextEditObject());
    CPPUNIT_ASSERT_EQUAL(0, aView1.m_nViewLockChanged);
    CPPUNIT_ASSERT_EQUAL(0, aView2.m_nViewLockChanged);
}

CPPUNIT_TEST_FIXTURE(SdTiledRenderingTest, testViewLockUnchangedOnLeavingEmptyPlaceholder)
{
    // A view that leaves an empty placeholder for another shape and types nothing has changed the
    // text of neither shape.
    SdXImpressDocument* pXImpressDocument = createDoc("2slides.odp");
    int nView1 = KitHelper::getCurrentView();
    SdTestViewCallback aView1;
    sd::ViewShell* pViewShell1 = pXImpressDocument->GetDocShell()->GetViewShell();
    SdrView* pView1 = pViewShell1->GetView();
    SdrObject* pTitle = pViewShell1->GetActualPage()->GetObj(0);
    SdrObject* pPlaceholder = pViewShell1->GetActualPage()->GetObj(1);
    CPPUNIT_ASSERT(!pTitle->IsEmptyPresObj());
    CPPUNIT_ASSERT(pPlaceholder->IsEmptyPresObj());
    KitHelper::createView();
    pXImpressDocument->initializeForTiledRendering(cpo::uno::Sequence<beans::PropertyValue>());
    SdTestViewCallback aView2;

    // The first view clicks into the empty subtitle.
    KitHelper::setView(nView1);
    const ::tools::Rectangle aRect = pPlaceholder->GetCurrentBoundRect();
    const auto nX = o3tl::toTwips(aRect.Center().X(), o3tl::Length::mm100);
    const auto nY = o3tl::toTwips(aRect.Center().Y(), o3tl::Length::mm100);
    pXImpressDocument->postMouseEvent(COKitMouseEventType::BUTTONDOWN, nX, nY, 1, MOUSE_LEFT, 0);
    pXImpressDocument->postMouseEvent(COKitMouseEventType::BUTTONUP, nX, nY, 1, MOUSE_LEFT, 0);
    Scheduler::ProcessEventsToIdle();
    CPPUNIT_ASSERT_EQUAL(static_cast<SdrTextObj*>(pPlaceholder), pView1->GetTextEditObject());

    // The first view leaves the subtitle, which gets its prompt back, and edits the title at once.
    pView1->SdrEndTextEdit();
    CPPUNIT_ASSERT(pPlaceholder->IsEmptyPresObj());
    pView1->SdrBeginTextEdit(pTitle);
    Scheduler::ProcessEventsToIdle();
    CPPUNIT_ASSERT_EQUAL(static_cast<SdrTextObj*>(pTitle), pView1->GetTextEditObject());
    CPPUNIT_ASSERT_EQUAL(0, aView1.m_nViewLockChanged);
    CPPUNIT_ASSERT_EQUAL(0, aView2.m_nViewLockChanged);
}

CPPUNIT_TEST_FIXTURE(SdTiledRenderingTest, testViewLockUnchangedOnFormatByOtherView)
{
    // When another view formats a shape whose text a view edits, the user of the editing view has
    // not changed the text.
    SdXImpressDocument* pXImpressDocument = createDoc("title-shape.odp");
    int nView1 = KitHelper::getCurrentView();
    SdTestViewCallback aView1;
    SdrView* pView1 = pXImpressDocument->GetDocShell()->GetViewShell()->GetView();
    KitHelper::createView();
    pXImpressDocument->initializeForTiledRendering(cpo::uno::Sequence<beans::PropertyValue>());
    int nView2 = KitHelper::getCurrentView();
    SdTestViewCallback aView2;
    SdrView* pView2 = pXImpressDocument->GetDocShell()->GetViewShell()->GetView();
    CPPUNIT_ASSERT(pView1 != pView2);

    // The first view types into the shape.
    KitHelper::setView(nView1);
    pXImpressDocument->postKeyEvent(COKitKeyEventType::DOWN, 0, awt::Key::TAB);
    pXImpressDocument->postKeyEvent(COKitKeyEventType::UP, 0, awt::Key::TAB);
    pXImpressDocument->postKeyEvent(COKitKeyEventType::DOWN, 'x', 0);
    pXImpressDocument->postKeyEvent(COKitKeyEventType::UP, 'x', 0);
    Scheduler::ProcessEventsToIdle();
    SdrTextObj* pTextObject = pView1->GetTextEditObject();
    CPPUNIT_ASSERT(pTextObject);
    CPPUNIT_ASSERT_EQUAL(1, aView1.m_nViewLockChanged);
    CPPUNIT_ASSERT_EQUAL(1, aView2.m_nViewLockChanged);

    // The second view selects the shape and makes it bold.
    KitHelper::setView(nView2);
    pView2->MarkObj(pTextObject, pView2->GetSdrPageView());
    dispatchCommand(mxComponent, u".uno:Bold"_ustr, {});
    Scheduler::ProcessEventsToIdle();
    CPPUNIT_ASSERT_EQUAL(pTextObject, pView1->GetTextEditObject());
    CPPUNIT_ASSERT_EQUAL(1, aView1.m_nViewLockChanged);
    CPPUNIT_ASSERT_EQUAL(1, aView2.m_nViewLockChanged);
}

CPPUNIT_TEST_FIXTURE(SdTiledRenderingTest, testTextEditRequestOutlivesEarlierChange)
{
    // A change of the text made before a request for it, whose message still waits, does not reach
    // the other views after the request, so it does not end the request.
    SdXImpressDocument* pXImpressDocument = createDoc("title-shape.odp");
    int nView1 = KitHelper::getCurrentView();
    SdTestViewCallback aView1;
    sd::View* pView1 = pXImpressDocument->GetDocShell()->GetViewShell()->GetView();
    KitHelper::createView();
    pXImpressDocument->initializeForTiledRendering(cpo::uno::Sequence<beans::PropertyValue>());
    int nView2 = KitHelper::getCurrentView();
    SdTestViewCallback aView2;
    sd::ViewShell* pViewShell2 = pXImpressDocument->GetDocShell()->GetViewShell();

    // The first view types two characters. The message for the first one goes out at once, and the
    // one for the second waits until a second has passed.
    KitHelper::setView(nView1);
    pXImpressDocument->postKeyEvent(COKitKeyEventType::DOWN, 0, awt::Key::TAB);
    pXImpressDocument->postKeyEvent(COKitKeyEventType::UP, 0, awt::Key::TAB);
    pXImpressDocument->postKeyEvent(COKitKeyEventType::DOWN, 'x', 0);
    pXImpressDocument->postKeyEvent(COKitKeyEventType::UP, 'x', 0);
    Scheduler::ProcessEventsToIdle();
    pXImpressDocument->postKeyEvent(COKitKeyEventType::DOWN, 'y', 0);
    pXImpressDocument->postKeyEvent(COKitKeyEventType::UP, 'y', 0);
    Scheduler::ProcessEventsToIdle();
    CPPUNIT_ASSERT(pView1->IsTextEdit());
    const int nChangedBefore = aView2.m_nViewLockChanged;
    CPPUNIT_ASSERT(nChangedBefore >= 1);

    // The second view asks for the shape. No view hears of a change after that.
    KitHelper::setView(nView2);
    SfxInt32Item aView1Id(FN_PARAM_1, nView1);
    SfxStringItem aObjectId(FN_PARAM_2,
                            OUString::number(pView1->GetTextEditObject()->GetUniqueID()));
    pViewShell2->GetViewFrame()->GetDispatcher()->ExecuteList(
        SID_REQUEST_TEXT_EDIT, SfxCallMode::SYNCHRON, { &aView1Id, &aObjectId });
    Scheduler::ProcessEventsToIdle();
    CPPUNIT_ASSERT_EQUAL(std::string("requested"), aView1.m_aTextEditLockedReason);
    CPPUNIT_ASSERT(!pView1->GetTextEditModifiedTimer().IsActive());
    CPPUNIT_ASSERT_EQUAL(nChangedBefore, aView2.m_nViewLockChanged);
    CPPUNIT_ASSERT_EQUAL(nChangedBefore, aView1.m_nViewLockChanged);
}

CPPUNIT_TEST_FIXTURE(SdTiledRenderingTest, testViewLockChangedOnEndOfEdit)
{
    // A change of the text whose message still waits when the edit ends reaches the other views
    // before they learn that the edit ended.
    SdXImpressDocument* pXImpressDocument = createDoc("title-shape.odp");
    int nView1 = KitHelper::getCurrentView();
    SdTestViewCallback aView1;
    sd::View* pView1 = pXImpressDocument->GetDocShell()->GetViewShell()->GetView();
    KitHelper::createView();
    pXImpressDocument->initializeForTiledRendering(cpo::uno::Sequence<beans::PropertyValue>());
    SdTestViewCallback aView2;

    // The first view types two characters. The message for the second one may still wait.
    KitHelper::setView(nView1);
    pXImpressDocument->postKeyEvent(COKitKeyEventType::DOWN, 0, awt::Key::TAB);
    pXImpressDocument->postKeyEvent(COKitKeyEventType::UP, 0, awt::Key::TAB);
    pXImpressDocument->postKeyEvent(COKitKeyEventType::DOWN, 'x', 0);
    pXImpressDocument->postKeyEvent(COKitKeyEventType::UP, 'x', 0);
    Scheduler::ProcessEventsToIdle();
    pXImpressDocument->postKeyEvent(COKitKeyEventType::DOWN, 'y', 0);
    pXImpressDocument->postKeyEvent(COKitKeyEventType::UP, 'y', 0);
    Scheduler::ProcessEventsToIdle();
    CPPUNIT_ASSERT(pView1->IsTextEdit());

    // The first view leaves the shape. The second view has heard of both changes, and the lock is
    // gone.
    pView1->SdrEndTextEdit();
    Scheduler::ProcessEventsToIdle();
    CPPUNIT_ASSERT(!pView1->IsTextEdit());
    CPPUNIT_ASSERT_EQUAL(2, aView2.m_nViewLockChanged);
    CPPUNIT_ASSERT_EQUAL(2, aView1.m_nViewLockChanged);
    CPPUNIT_ASSERT(!aView2.m_bViewLock);
}

CPPUNIT_TEST_FIXTURE(SdTiledRenderingTest, testTextEditRequestRejectAndReturn)
{
    // A view can ask for a shape, be rejected, take the shape over and give it back, and the other
    // view learns of each step.
    SdXImpressDocument* pXImpressDocument = createDoc("title-shape.odp");
    int nView1 = KitHelper::getCurrentView();
    SdTestViewCallback aView1;
    sd::ViewShell* pViewShell1 = pXImpressDocument->GetDocShell()->GetViewShell();
    SdrView* pView1 = pViewShell1->GetView();
    KitHelper::createView();
    pXImpressDocument->initializeForTiledRendering(cpo::uno::Sequence<beans::PropertyValue>());
    int nView2 = KitHelper::getCurrentView();
    SdTestViewCallback aView2;
    sd::ViewShell* pViewShell2 = pXImpressDocument->GetDocShell()->GetViewShell();
    SdrView* pView2 = pViewShell2->GetView();
    CPPUNIT_ASSERT(pView1 != pView2);

    // The first view types into the shape.
    KitHelper::setView(nView1);
    pXImpressDocument->postKeyEvent(COKitKeyEventType::DOWN, 0, awt::Key::TAB);
    pXImpressDocument->postKeyEvent(COKitKeyEventType::UP, 0, awt::Key::TAB);
    pXImpressDocument->postKeyEvent(COKitKeyEventType::DOWN, 'x', 0);
    pXImpressDocument->postKeyEvent(COKitKeyEventType::UP, 'x', 0);
    Scheduler::ProcessEventsToIdle();
    CPPUNIT_ASSERT(pView1->IsTextEdit());

    // The second view asks for the shape, and the first view learns that.
    KitHelper::setView(nView2);
    SfxInt32Item aView1Id(FN_PARAM_1, nView1);
    SfxStringItem aObjectId(FN_PARAM_2,
                            OUString::number(pView1->GetTextEditObject()->GetUniqueID()));
    pViewShell2->GetViewFrame()->GetDispatcher()->ExecuteList(
        SID_REQUEST_TEXT_EDIT, SfxCallMode::SYNCHRON, { &aView1Id, &aObjectId });
    Scheduler::ProcessEventsToIdle();
    CPPUNIT_ASSERT_EQUAL(nView2, aView1.m_nTextEditLockedViewId);
    CPPUNIT_ASSERT_EQUAL(std::string("requested"), aView1.m_aTextEditLockedReason);

    // The first view goes on with the text, and the second view learns that.
    KitHelper::setView(nView1);
    SfxInt32Item aView2Id(FN_PARAM_1, nView2);
    pViewShell1->GetViewFrame()->GetDispatcher()->ExecuteList(SID_REJECT_TEXT_EDIT_REQUEST,
                                                              SfxCallMode::SYNCHRON, { &aView2Id });
    Scheduler::ProcessEventsToIdle();
    CPPUNIT_ASSERT(pView1->IsTextEdit());
    CPPUNIT_ASSERT_EQUAL(nView1, aView2.m_nTextEditLockedViewId);
    CPPUNIT_ASSERT_EQUAL(std::string("rejected"), aView2.m_aTextEditLockedReason);

    // The second view takes the shape over, types, and gives the shape back. The first view edits
    // the shape again, with the text of both views in it.
    KitHelper::setView(nView2);
    pViewShell2->GetViewFrame()->GetDispatcher()->ExecuteList(
        SID_TAKE_OVER_TEXT_EDIT, SfxCallMode::SYNCHRON, { &aView1Id, &aObjectId });
    Scheduler::ProcessEventsToIdle();
    CPPUNIT_ASSERT(pView2->IsTextEdit());
    pXImpressDocument->postKeyEvent(COKitKeyEventType::DOWN, 'y', 0);
    pXImpressDocument->postKeyEvent(COKitKeyEventType::UP, 'y', 0);
    Scheduler::ProcessEventsToIdle();
    pViewShell2->GetViewFrame()->GetDispatcher()->ExecuteList(
        SID_RETURN_TEXT_EDIT, SfxCallMode::SYNCHRON, { &aView1Id, &aObjectId });
    Scheduler::ProcessEventsToIdle();
    CPPUNIT_ASSERT(!pView2->IsTextEdit());
    CPPUNIT_ASSERT(pView1->IsTextEdit());
    CPPUNIT_ASSERT_EQUAL(nView2, KitHelper::getCurrentView());
    SdrTextObj* pTextObject = pView1->GetTextEditObject();
    CPPUNIT_ASSERT(pTextObject);
    CPPUNIT_ASSERT_EQUAL(u"Drawing in the slidexy"_ustr,
                         pTextObject->GetOutlinerParaObject()->GetTextObject().GetText(0));
    CPPUNIT_ASSERT_EQUAL(nView2, aView1.m_nTextEditLockedViewId);
    CPPUNIT_ASSERT_EQUAL(std::string("returned"), aView1.m_aTextEditLockedReason);

    // The first view types on in the shape.
    KitHelper::setView(nView1);
    pXImpressDocument->postKeyEvent(COKitKeyEventType::DOWN, 'z', 0);
    pXImpressDocument->postKeyEvent(COKitKeyEventType::UP, 'z', 0);
    Scheduler::ProcessEventsToIdle();
    pView1->SdrEndTextEdit();
    CPPUNIT_ASSERT_EQUAL(u"Drawing in the slidexyz"_ustr,
                         pTextObject->GetOutlinerParaObject()->GetTextObject().GetText(0));
}

CPPUNIT_TEST_FIXTURE(SdTiledRenderingTest, testReturnTextEditToViewThatEditsOtherText)
{
    // A view that edits other text when a shape is given back to it goes on with that text, and the
    // shape stays with the view that took it over.
    SdXImpressDocument* pXImpressDocument = createDoc("TextBoxAndRect.odg");
    int nView1 = KitHelper::getCurrentView();
    SdrView* pView1 = pXImpressDocument->GetDocShell()->GetViewShell()->GetView();
    KitHelper::createView();
    pXImpressDocument->initializeForTiledRendering(cpo::uno::Sequence<beans::PropertyValue>());
    sd::ViewShell* pViewShell2 = pXImpressDocument->GetDocShell()->GetViewShell();
    SdrView* pView2 = pViewShell2->GetView();
    CPPUNIT_ASSERT(pView1 != pView2);

    // The first view types into the text box, and the second view takes it over.
    KitHelper::setView(nView1);
    pXImpressDocument->postKeyEvent(COKitKeyEventType::DOWN, 0, awt::Key::TAB);
    pXImpressDocument->postKeyEvent(COKitKeyEventType::UP, 0, awt::Key::TAB);
    pXImpressDocument->postKeyEvent(COKitKeyEventType::DOWN, 'x', 0);
    pXImpressDocument->postKeyEvent(COKitKeyEventType::UP, 'x', 0);
    Scheduler::ProcessEventsToIdle();
    SdrTextObj* pTextBox = pView1->GetTextEditObject();
    CPPUNIT_ASSERT(pTextBox);
    KitHelper::setView(KitHelper::getView(pViewShell2->GetViewShellBase()));
    SfxInt32Item aView1Id(FN_PARAM_1, nView1);
    SfxStringItem aObjectId(FN_PARAM_2, OUString::number(pTextBox->GetUniqueID()));
    pViewShell2->GetViewFrame()->GetDispatcher()->ExecuteList(
        SID_TAKE_OVER_TEXT_EDIT, SfxCallMode::SYNCHRON, { &aView1Id, &aObjectId });
    Scheduler::ProcessEventsToIdle();
    CPPUNIT_ASSERT_EQUAL(pTextBox, pView2->GetTextEditObject());

    // The first view types into the rectangle.
    KitHelper::setView(nView1);
    pXImpressDocument->postKeyEvent(COKitKeyEventType::DOWN, 0, awt::Key::TAB);
    pXImpressDocument->postKeyEvent(COKitKeyEventType::UP, 0, awt::Key::TAB);
    pXImpressDocument->postKeyEvent(COKitKeyEventType::DOWN, 'y', 0);
    pXImpressDocument->postKeyEvent(COKitKeyEventType::UP, 'y', 0);
    Scheduler::ProcessEventsToIdle();
    SdrTextObj* pRectangle = pView1->GetTextEditObject();
    CPPUNIT_ASSERT(pRectangle);
    CPPUNIT_ASSERT(pRectangle != pTextBox);

    // The second view gives the text box back. The first view goes on with the rectangle, and the
    // second view keeps the text box.
    KitHelper::setView(KitHelper::getView(pViewShell2->GetViewShellBase()));
    pViewShell2->GetViewFrame()->GetDispatcher()->ExecuteList(
        SID_RETURN_TEXT_EDIT, SfxCallMode::SYNCHRON, { &aView1Id, &aObjectId });
    Scheduler::ProcessEventsToIdle();
    CPPUNIT_ASSERT_EQUAL(pRectangle, pView1->GetTextEditObject());
    CPPUNIT_ASSERT_EQUAL(pTextBox, pView2->GetTextEditObject());
}

CPPUNIT_TEST_FIXTURE(SdTiledRenderingTest, testTextEditCommandsNeedTheirShapeAndView)
{
    // A take over names the shape it is for, a rejection answers only a view that asked, and a
    // shape goes back only to the view it was taken from, while the user of that view can edit.
    SdXImpressDocument* pXImpressDocument = createDoc("title-shape.odp");
    int nView1 = KitHelper::getCurrentView();
    SdTestViewCallback aView1;
    sd::ViewShell* pViewShell1 = pXImpressDocument->GetDocShell()->GetViewShell();
    SdrView* pView1 = pViewShell1->GetView();
    KitHelper::createView();
    pXImpressDocument->initializeForTiledRendering(cpo::uno::Sequence<beans::PropertyValue>());
    int nView2 = KitHelper::getCurrentView();
    SdTestViewCallback aView2;
    sd::ViewShell* pViewShell2 = pXImpressDocument->GetDocShell()->GetViewShell();
    SdrView* pView2 = pViewShell2->GetView();
    CPPUNIT_ASSERT(pView1 != pView2);

    // The first view types into the shape.
    KitHelper::setView(nView1);
    pXImpressDocument->postKeyEvent(COKitKeyEventType::DOWN, 0, awt::Key::TAB);
    pXImpressDocument->postKeyEvent(COKitKeyEventType::UP, 0, awt::Key::TAB);
    pXImpressDocument->postKeyEvent(COKitKeyEventType::DOWN, 'x', 0);
    pXImpressDocument->postKeyEvent(COKitKeyEventType::UP, 'x', 0);
    Scheduler::ProcessEventsToIdle();
    SdrTextObj* pTextObject = pView1->GetTextEditObject();
    CPPUNIT_ASSERT(pTextObject);

    // A take over for another shape leaves the shape with the first view.
    KitHelper::setView(nView2);
    SfxInt32Item aView1Id(FN_PARAM_1, nView1);
    SfxStringItem aOtherObjectId(FN_PARAM_2, OUString::number(pTextObject->GetUniqueID() + 1));
    pViewShell2->GetViewFrame()->GetDispatcher()->ExecuteList(
        SID_TAKE_OVER_TEXT_EDIT, SfxCallMode::SYNCHRON, { &aView1Id, &aOtherObjectId });
    Scheduler::ProcessEventsToIdle();
    CPPUNIT_ASSERT_EQUAL(pTextObject, pView1->GetTextEditObject());
    CPPUNIT_ASSERT(!pView2->IsTextEdit());

    // The second view did not ask for the shape, so a rejection does not reach it.
    KitHelper::setView(nView1);
    SfxInt32Item aView2Id(FN_PARAM_1, nView2);
    pViewShell1->GetViewFrame()->GetDispatcher()->ExecuteList(SID_REJECT_TEXT_EDIT_REQUEST,
                                                              SfxCallMode::SYNCHRON, { &aView2Id });
    Scheduler::ProcessEventsToIdle();
    CPPUNIT_ASSERT_EQUAL(std::string(), aView2.m_aTextEditLockedReason);

    // The first view did not take the shape from the second view, so it cannot give it to it.
    SfxStringItem aObjectId(FN_PARAM_2, OUString::number(pTextObject->GetUniqueID()));
    pViewShell1->GetViewFrame()->GetDispatcher()->ExecuteList(
        SID_RETURN_TEXT_EDIT, SfxCallMode::SYNCHRON, { &aView2Id, &aObjectId });
    Scheduler::ProcessEventsToIdle();
    CPPUNIT_ASSERT_EQUAL(pTextObject, pView1->GetTextEditObject());
    CPPUNIT_ASSERT(!pView2->IsTextEdit());

    // The second view takes the shape over.
    KitHelper::setView(nView2);
    pViewShell2->GetViewFrame()->GetDispatcher()->ExecuteList(
        SID_TAKE_OVER_TEXT_EDIT, SfxCallMode::SYNCHRON, { &aView1Id, &aObjectId });
    Scheduler::ProcessEventsToIdle();
    CPPUNIT_ASSERT_EQUAL(pTextObject, pView2->GetTextEditObject());

    // The user of the first view can no longer edit, so the shape stays with the second view.
    KitHelper::setViewReadOnly(nView1, true);
    pViewShell2->GetViewFrame()->GetDispatcher()->ExecuteList(
        SID_RETURN_TEXT_EDIT, SfxCallMode::SYNCHRON, { &aView1Id, &aObjectId });
    Scheduler::ProcessEventsToIdle();
    CPPUNIT_ASSERT_EQUAL(pTextObject, pView2->GetTextEditObject());
    CPPUNIT_ASSERT(!pView1->IsTextEdit());

    // The user of the first view can edit again, and gets the shape back.
    KitHelper::setViewReadOnly(nView1, false);
    pViewShell2->GetViewFrame()->GetDispatcher()->ExecuteList(
        SID_RETURN_TEXT_EDIT, SfxCallMode::SYNCHRON, { &aView1Id, &aObjectId });
    Scheduler::ProcessEventsToIdle();
    CPPUNIT_ASSERT_EQUAL(pTextObject, pView1->GetTextEditObject());
    CPPUNIT_ASSERT(!pView2->IsTextEdit());
}

CPPUNIT_TEST_FIXTURE(SdTiledRenderingTest, testResizeAfterReadOnlyView)
{
    // A placeholder selected in viewing mode can be resized and moved once the view can edit.
    SdXImpressDocument* pXImpressDocument = createDoc("dummy.odp");
    int nView = KitHelper::getCurrentView();
    sd::ViewShell* pViewShell = pXImpressDocument->GetDocShell()->GetViewShell();
    SdrObject* pObject = pViewShell->GetActualPage()->GetObj(0);
    SdrView* pView = pViewShell->GetView();

    KitHelper::setViewReadOnly(nView, true);
    pView->MarkObj(pObject, pView->GetSdrPageView());
    CPPUNIT_ASSERT(!pView->IsResizeAllowed());
    KitHelper::setViewReadOnly(nView, false);
    CPPUNIT_ASSERT(pView->IsResizeAllowed());
    CPPUNIT_ASSERT(pView->IsMoveAllowed());
}

CPPUNIT_TEST_FIXTURE(SdTiledRenderingTest, testSelectionHandlesAfterReadOnlyView)
{
    // A shape selected in viewing mode shows its handles once the view can edit, without a new
    // click on it.
    SdXImpressDocument* pXImpressDocument = createDoc("shape.odp");
    SdTestViewCallback aView;
    int nView = KitHelper::getCurrentView();
    sd::ViewShell* pViewShell = pXImpressDocument->GetDocShell()->GetViewShell();
    SdrObject* pObject = pViewShell->GetActualPage()->GetObj(0);
    SdrView* pView = pViewShell->GetView();

    KitHelper::setViewReadOnly(nView, true);
    pView->MarkObj(pObject, pView->GetSdrPageView());
    aView.m_bGraphicSelectionInvalidated = false;

    KitHelper::setViewReadOnly(nView, false);
    CPPUNIT_ASSERT(aView.m_bGraphicSelectionInvalidated);
    CPPUNIT_ASSERT(aView.m_ShapeSelection != "EMPTY");
}

CPPUNIT_TEST_FIXTURE(SdTiledRenderingTest, testTypeAfterReadOnlyView)
{
    // A text edit started in viewing mode accepts typing only once the view can edit.
    SdXImpressDocument* pXImpressDocument = createDoc("dummy.odp");
    int nView = KitHelper::getCurrentView();
    sd::ViewShell* pViewShell = pXImpressDocument->GetDocShell()->GetViewShell();
    SdrObject* pObject = pViewShell->GetActualPage()->GetObj(0);
    SdrView* pView = pViewShell->GetView();

    KitHelper::setViewReadOnly(nView, true);
    const ::tools::Rectangle aRect = pObject->GetCurrentBoundRect();
    const auto nX = o3tl::toTwips(aRect.Center().X(), o3tl::Length::mm100);
    const auto nY = o3tl::toTwips(aRect.Center().Y(), o3tl::Length::mm100);
    pXImpressDocument->postMouseEvent(COKitMouseEventType::BUTTONDOWN, nX, nY, 1, MOUSE_LEFT, 0);
    pXImpressDocument->postMouseEvent(COKitMouseEventType::BUTTONUP, nX, nY, 1, MOUSE_LEFT, 0);
    Scheduler::ProcessEventsToIdle();
    CPPUNIT_ASSERT(pView->IsTextEdit());
    EditEngine& rEditEngine = pView->GetTextEditOutlinerView()->GetEditView().getEditEngine();

    pXImpressDocument->postKeyEvent(COKitKeyEventType::DOWN, 'y', 0);
    pXImpressDocument->postKeyEvent(COKitKeyEventType::UP, 'y', 0);
    Scheduler::ProcessEventsToIdle();
    CPPUNIT_ASSERT_EQUAL(OUString(), rEditEngine.GetText());

    KitHelper::setViewReadOnly(nView, false);
    CPPUNIT_ASSERT(pView->IsTextEdit());
    pXImpressDocument->postKeyEvent(COKitKeyEventType::DOWN, 'x', 0);
    pXImpressDocument->postKeyEvent(COKitKeyEventType::UP, 'x', 0);
    Scheduler::ProcessEventsToIdle();
    CPPUNIT_ASSERT_EQUAL(u"x"_ustr, rEditEngine.GetText());
}

CPPUNIT_TEST_FIXTURE(SdTiledRenderingTest, testUndoLimiting)
{
    // Create the first view.
    SdXImpressDocument* pXImpressDocument = createDoc("title-shape.odp");
    sd::ViewShell* pViewShell1 = pXImpressDocument->GetDocShell()->GetViewShell();
    int nView1 = KitHelper::getCurrentView();
    KitHelper::createView();
    sd::ViewShell* pViewShell2 = pXImpressDocument->GetDocShell()->GetViewShell();
    CPPUNIT_ASSERT(pViewShell1 != pViewShell2);

    // Begin text edit on the only object on the slide.
    KitHelper::setView(nView1);
    pXImpressDocument->postKeyEvent(COKitKeyEventType::DOWN, 0, awt::Key::TAB);
    pXImpressDocument->postKeyEvent(COKitKeyEventType::UP, 0, awt::Key::TAB);
    pXImpressDocument->postKeyEvent(COKitKeyEventType::DOWN, 'x', 0);
    pXImpressDocument->postKeyEvent(COKitKeyEventType::UP, 'x', 0);
    Scheduler::ProcessEventsToIdle();
    CPPUNIT_ASSERT(pViewShell1->GetView()->IsTextEdit());

    // View2 UNDO stack should be empty
    {
        SfxRequest aReq2(SID_UNDO, SfxCallMode::SLOT, pXImpressDocument->GetDocShell()->GetDoc()->GetPool());
        aReq2.AppendItem(SfxUInt16Item(SID_UNDO, 1));
        pViewShell2->ExecuteSlot(aReq2);
        const auto* pReturnValue = aReq2.GetReturnValue().getItem();
        CPPUNIT_ASSERT(!pReturnValue);
    }

    // View1 can UNDO
    {
        SfxRequest aReq1(SID_UNDO, SfxCallMode::SLOT, pXImpressDocument->GetDocShell()->GetDoc()->GetPool());
        aReq1.AppendItem(SfxUInt16Item(SID_UNDO, 1));
        pViewShell1->ExecuteSlot(aReq1);
        CPPUNIT_ASSERT(aReq1.IsDone());
    }

    // View1 can REDO
    {
        SfxRequest aReq1(SID_REDO, SfxCallMode::SLOT, pXImpressDocument->GetDocShell()->GetDoc()->GetPool());
        aReq1.AppendItem(SfxUInt16Item(SID_REDO, 1));
        pViewShell1->ExecuteSlot(aReq1);
        CPPUNIT_ASSERT(aReq1.IsDone());
    }

    // Exit text edit mode
    pXImpressDocument->postKeyEvent(COKitKeyEventType::DOWN, 0, awt::Key::ESCAPE);
    pXImpressDocument->postKeyEvent(COKitKeyEventType::UP, 0, awt::Key::ESCAPE);
    Scheduler::ProcessEventsToIdle();

    CPPUNIT_ASSERT(!pViewShell1->GetView()->IsTextEdit());

    // Now check view2 cannot undo actions.
    {
        SfxRequest aReq2(SID_UNDO, SfxCallMode::SLOT, pXImpressDocument->GetDocShell()->GetDoc()->GetPool());
        aReq2.AppendItem(SfxUInt16Item(SID_UNDO, 1));
        pViewShell2->ExecuteSlot(aReq2);
        const SfxUInt32Item* pUInt32Item = dynamic_cast<const SfxUInt32Item*>(aReq2.GetReturnValue().getItem());
        CPPUNIT_ASSERT(pUInt32Item);
        CPPUNIT_ASSERT_EQUAL(static_cast< sal_uInt32 >(SID_REPAIRPACKAGE), pUInt32Item->GetValue());
    }

    // Now check view1 can undo action
    {
        SfxRequest aReq1(SID_UNDO, SfxCallMode::SLOT, pXImpressDocument->GetDocShell()->GetDoc()->GetPool());
        aReq1.AppendItem(SfxUInt16Item(SID_UNDO, 1));
        pViewShell1->ExecuteSlot(aReq1);
        CPPUNIT_ASSERT(aReq1.IsDone());
    }
}

CPPUNIT_TEST_FIXTURE(SdTiledRenderingTest, testCreateViewGraphicSelection)
{
    // Load a document and register a callback.
    SdXImpressDocument* pXImpressDocument = createDoc("shape.odp");
    SdTestViewCallback aView1;

    // Select the only shape in the document and assert that the graphic selection is changed.
    sd::ViewShell* pViewShell = pXImpressDocument->GetDocShell()->GetViewShell();
    SdPage* pActualPage = pViewShell->GetActualPage();
    SdrObject* pObject = pActualPage->GetObj(0);
    SdrView* pView = pViewShell->GetView();
    aView1.m_bGraphicSelectionInvalidated = false;
    pView->MarkObj(pObject, pView->GetSdrPageView());
    CPPUNIT_ASSERT(aView1.m_bGraphicSelectionInvalidated);

    // Now create a new view.
    aView1.m_bGraphicSelectionInvalidated = false;
    KitHelper::createView();
    pXImpressDocument->initializeForTiledRendering({});
    // This failed, creating a new view affected the graphic selection of an
    // existing view.
    CPPUNIT_ASSERT(!aView1.m_bGraphicSelectionInvalidated);

    // Check that when the first view has a shape selected and we register a
    // callback on the second view, then it gets a "graphic view selection".
    SdTestViewCallback aView2;
    // This failed, the created new view had no "view selection" of the first
    // view's selected shape.
    CPPUNIT_ASSERT(aView2.m_bGraphicViewSelectionInvalidated);
}

CPPUNIT_TEST_FIXTURE(SdTiledRenderingTest, testCreateViewTextCursor)
{
    // Load a document and register a callback.
    SdXImpressDocument* pXImpressDocument = createDoc("title-shape.odp");
    SdTestViewCallback aView1;

    // Begin text edit.
    pXImpressDocument->postKeyEvent(COKitKeyEventType::DOWN, 0, awt::Key::TAB);
    pXImpressDocument->postKeyEvent(COKitKeyEventType::UP, 0, awt::Key::TAB);
    pXImpressDocument->postKeyEvent(COKitKeyEventType::DOWN, 'x', 0);
    pXImpressDocument->postKeyEvent(COKitKeyEventType::UP, 'x', 0);
    Scheduler::ProcessEventsToIdle();
    sd::ViewShell* pViewShell = pXImpressDocument->GetDocShell()->GetViewShell();
    SdrView* pSdrView = pViewShell->GetView();
    CPPUNIT_ASSERT(pSdrView->IsTextEdit());

    // Create an editeng text selection.
    EditView& rEditView = pSdrView->GetTextEditOutlinerView()->GetEditView();
    // 0th para, 0th char -> 0th para, 1st char.
    ESelection aWordSelection(0, 0, 0, 1);
    rEditView.SetSelection(aWordSelection);

    // Make sure that creating a new view either doesn't affect the previous
    // one, or at least the effect is not visible at the end.
    aView1.m_aViewCursorInvalidations.clear();
    aView1.m_aViewCursorVisibilities.clear();
    KitHelper::createView();
    pXImpressDocument->initializeForTiledRendering({});
    SdTestViewCallback aView2;
    bool bFoundCursor = false;
    for (const auto& rInvalidation : aView1.m_aViewCursorInvalidations)
    {
        auto itVisibility = aView1.m_aViewCursorVisibilities.find(rInvalidation.first);
        // For each cursor invalidation: if there is no visibility or the visibility is true, that's a problem.
        if (itVisibility == aView1.m_aViewCursorVisibilities.end() || itVisibility->second)
        {
            bFoundCursor = true;
            break;
        }
    }
    // This failed: the second view created an unexpected view cursor in the
    // first view.
    CPPUNIT_ASSERT(!bFoundCursor);
    // This failed: the text view selection of the first view wasn't seen by
    // the second view.
    CPPUNIT_ASSERT(aView2.m_bViewSelectionSet);
}

CPPUNIT_TEST_FIXTURE(SdTiledRenderingTest, testTdf102223)
{
    // Load the document.
    SdXImpressDocument* pXImpressDocument = createDoc("tdf102223.odp");
    sd::ViewShell* pViewShell = pXImpressDocument->GetDocShell()->GetViewShell();
    SdPage* pActualPage = pViewShell->GetActualPage();
    auto pTableObject = dynamic_cast<sdr::table::SdrTableObj*>(pActualPage->GetObj(2));
    CPPUNIT_ASSERT(pTableObject);
    SdrView* pView = pViewShell->GetView();

    // select contents of cell
    ::tools::Rectangle aRect = pTableObject->GetCurrentBoundRect();
    pXImpressDocument->postMouseEvent(COKitMouseEventType::BUTTONDOWN,
                                      o3tl::toTwips(aRect.Left() + 2, o3tl::Length::mm100), o3tl::toTwips(aRect.Top() + 2, o3tl::Length::mm100),
                                      1, MOUSE_LEFT, 0);
    pXImpressDocument->postMouseEvent(COKitMouseEventType::BUTTONUP,
                                      o3tl::toTwips(aRect.Left() + 2, o3tl::Length::mm100), o3tl::toTwips(aRect.Top() + 2, o3tl::Length::mm100),
                                      1, MOUSE_LEFT, 0);
    Scheduler::ProcessEventsToIdle();
    pView->SdrBeginTextEdit(pTableObject);
    CPPUNIT_ASSERT(pView->GetTextEditObject());
    EditView& rEditView = pView->GetTextEditOutlinerView()->GetEditView();
    rEditView.SetSelection(ESelection(0, 0, 0, 3)); // start para, start char, end para, end char.
    CPPUNIT_ASSERT_EQUAL(u"Red"_ustr, rEditView.GetSelected());
    CPPUNIT_ASSERT_EQUAL(
        int(1411), static_cast<int>(rEditView.GetAttribs().Get(EE_CHAR_FONTHEIGHT).GetHeight()));

    // cut contents of cell
    cpo::uno::Sequence<beans::PropertyValue> aArgs;
    dispatchCommand(mxComponent, u".uno:Cut"_ustr, aArgs);

    pView->SdrEndTextEdit(false);
    pView->SdrBeginTextEdit(pTableObject);
    CPPUNIT_ASSERT(pView->GetTextEditObject());
    EditView& rEditView2 = pView->GetTextEditOutlinerView()->GetEditView();
    rEditView2.SetSelection(ESelection(0, 0, 0, 1)); // start para, start char, end para, end char.
    CPPUNIT_ASSERT_EQUAL(
        int(1411), static_cast<int>(rEditView2.GetAttribs().Get(EE_CHAR_FONTHEIGHT).GetHeight()));
}

CPPUNIT_TEST_FIXTURE(SdTiledRenderingTest, testTdf118354)
{
    // Load the document.
    SdXImpressDocument* pXImpressDocument = createDoc("tdf118354.odp");

    sd::ViewShell* pViewShell = pXImpressDocument->GetDocShell()->GetViewShell();
    SdPage* pActualPage = pViewShell->GetActualPage();

    CPPUNIT_ASSERT_EQUAL(static_cast<size_t>(2), pActualPage->GetObjCount());

    auto pTableObject = dynamic_cast<sdr::table::SdrTableObj*>(pActualPage->GetObj(0));
    CPPUNIT_ASSERT(pTableObject);

    // Without the fix, it would crash here
    ::tools::Rectangle aRect = pTableObject->GetCurrentBoundRect();
    pXImpressDocument->postMouseEvent(COKitMouseEventType::BUTTONDOWN,
                                      o3tl::toTwips(aRect.Left() + 2, o3tl::Length::mm100), o3tl::toTwips(aRect.Top() + 2, o3tl::Length::mm100),
                                      1, MOUSE_LEFT, 0);
    pXImpressDocument->postMouseEvent(COKitMouseEventType::BUTTONUP,
                                      o3tl::toTwips(aRect.Left() + 2, o3tl::Length::mm100), o3tl::toTwips(aRect.Top() + 2, o3tl::Length::mm100),
                                      1, MOUSE_LEFT, 0);
    Scheduler::ProcessEventsToIdle();

    SdrView* pView = pViewShell->GetView();
    auto pMarkedObj = dynamic_cast<sdr::table::SdrTableObj*>(pView->GetMarkedObjectList().GetMark(0)->GetMarkedSdrObj());
    CPPUNIT_ASSERT_EQUAL(pMarkedObj, pTableObject);
}

CPPUNIT_TEST_FIXTURE(SdTiledRenderingTest, testPostKeyEventInvalidation)
{
    // Load a document and begin text edit on the first slide.
    SdXImpressDocument* pXImpressDocument = createDoc("2slides.odp");
    CPPUNIT_ASSERT_EQUAL(0, pXImpressDocument->getPart());
    SdTestViewCallback aView1;
    sd::ViewShell* pViewShell = pXImpressDocument->GetDocShell()->GetViewShell();
    SdrView* pView = pViewShell->GetView();
    pXImpressDocument->postKeyEvent(COKitKeyEventType::DOWN, 0, KEY_TAB);
    pXImpressDocument->postKeyEvent(COKitKeyEventType::UP, 0, KEY_TAB);
    pXImpressDocument->postKeyEvent(COKitKeyEventType::DOWN, 0, KEY_F2);
    pXImpressDocument->postKeyEvent(COKitKeyEventType::UP, 0, KEY_F2);
    Scheduler::ProcessEventsToIdle();
    CPPUNIT_ASSERT(pView->GetTextEditObject());

    // Create a second view and begin text edit there as well, in parallel.
    KitHelper::createView();
    pXImpressDocument->initializeForTiledRendering({});
    SdTestViewCallback aView2;
    pXImpressDocument->setPart(1);
    sd::ViewShell* pViewShell2 = pXImpressDocument->GetDocShell()->GetViewShell();
    SdrView* pView2 = pViewShell2->GetView();
    pXImpressDocument->postKeyEvent(COKitKeyEventType::DOWN, 0, KEY_TAB);
    pXImpressDocument->postKeyEvent(COKitKeyEventType::UP, 0, KEY_TAB);
    pXImpressDocument->postKeyEvent(COKitKeyEventType::DOWN, 0, KEY_F2);
    pXImpressDocument->postKeyEvent(COKitKeyEventType::UP, 0, KEY_F2);
    Scheduler::ProcessEventsToIdle();
    CPPUNIT_ASSERT(pView2->GetTextEditObject());

    // Now go left with the cursor in the second view and watch for
    // invalidations.
    aView2.m_bTilesInvalidated = false;
    pXImpressDocument->postKeyEvent(COKitKeyEventType::DOWN, 0, KEY_LEFT);
    pXImpressDocument->postKeyEvent(COKitKeyEventType::UP, 0, KEY_LEFT);
    Scheduler::ProcessEventsToIdle();
    // This failed: moving the cursor caused unexpected invalidation.
    CPPUNIT_ASSERT(!aView2.m_bTilesInvalidated);
}

CPPUNIT_TEST_FIXTURE(SdTiledRenderingTest, testTypingInvalidatesSlideForViewOnOtherSlide)
{
    // The first view shows the first slide, the second view the second slide.
    SdXImpressDocument* pXImpressDocument = createDoc("2slides.odp");
    int nView1 = KitHelper::getCurrentView();
    SdTestViewCallback aView1;
    KitHelper::createView();
    pXImpressDocument->initializeForTiledRendering({});
    SdTestViewCallback aView2;
    pXImpressDocument->setPart(1);
    Scheduler::ProcessEventsToIdle();

    // Type into the title of the first slide in the first view.
    KitHelper::setView(nView1);
    aView2.m_aInvalidations.clear();
    aView2.m_aInvalidationParts.clear();
    pXImpressDocument->postKeyEvent(COKitKeyEventType::DOWN, 0, KEY_TAB);
    pXImpressDocument->postKeyEvent(COKitKeyEventType::UP, 0, KEY_TAB);
    pXImpressDocument->postKeyEvent(COKitKeyEventType::DOWN, 'x', 0);
    pXImpressDocument->postKeyEvent(COKitKeyEventType::UP, 'x', 0);
    Scheduler::ProcessEventsToIdle();

    // The second view still shows a preview of the first slide, so it learns that the first
    // slide changed.
    CPPUNIT_ASSERT(!aView2.m_aInvalidations.empty());
    for (int nPart : aView2.m_aInvalidationParts)
        CPPUNIT_ASSERT_EQUAL(0, nPart);
}

// Rendering a slide-panel preview transiently switches the part (with
// bAllowChangeFocus false) to paint another slide and switches back. That must
// keep the selection of a shape that is being text-edited, otherwise the next
// copy is routed to an empty object copy and the selected text is lost.
CPPUNIT_TEST_FIXTURE(SdTiledRenderingTest, testKeepTextSelectionAcrossTransientPartSwitch)
{
    SdXImpressDocument* pXImpressDocument = createDoc("2slides.odp");
    CPPUNIT_ASSERT_EQUAL(0, pXImpressDocument->getPart());
    CPPUNIT_ASSERT(pXImpressDocument->getParts() >= 2);

    sd::ViewShell* pViewShell = pXImpressDocument->GetDocShell()->GetViewShell();
    SdrView* pView = pViewShell->GetView();

    // Edit the title of the first slide and select all of its text.
    SdrObject* pTitle = pViewShell->GetActualPage()->GetObj(0);
    pView->MarkObj(pTitle, pView->GetSdrPageView());
    pView->SdrBeginTextEdit(pTitle);
    CPPUNIT_ASSERT(pView->GetTextEditObject());
    OutlinerView* pOutlinerView = pView->GetTextEditOutlinerView();
    CPPUNIT_ASSERT(pOutlinerView);
    pOutlinerView->GetEditView().SetSelection(ESelection(0, 0, 0, 11)); // "First slide"
    CPPUNIT_ASSERT(pOutlinerView->GetEditView().HasSelection());

    CPPUNIT_ASSERT(pView->GetTextEditPageView());

    // Render a preview of the other slide: a transient switch to it and back.
    pXImpressDocument->setPart(1, /*bAllowChangeFocus=*/false);
    pXImpressDocument->setPart(0, /*bAllowChangeFocus=*/false);

    // The text edit and its page-view binding survive, so the object stays a
    // text edit with its selection. The transient render used to drop the
    // binding here, which broke the copy and made the selection vanish.
    CPPUNIT_ASSERT(pView->GetTextEditObject());
    CPPUNIT_ASSERT(pView->GetTextEditPageView());
    OutlinerView* pOutlinerViewAfter = pView->GetTextEditOutlinerView();
    CPPUNIT_ASSERT(pOutlinerViewAfter);
    CPPUNIT_ASSERT(pOutlinerViewAfter->GetEditView().HasSelection());

    // Copying targets the selected text, not an empty object copy.
    dispatchCommand(mxComponent, u".uno:Copy"_ustr, cpo::uno::Sequence<beans::PropertyValue>());
    cpo::uno::Reference<css::datatransfer::clipboard::XClipboard> xClipboard
        = pOutlinerViewAfter->GetEditView().GetClipboard();
    CPPUNIT_ASSERT_EQUAL("First slide"_ostr,
                         apitest::helper::transferable::getTextSelection(
                             xClipboard->getContents(), "text/plain;charset=utf-8"_ostr));
}

// A slide preview paints the whole slide into a device of a couple of hundred
// pixels, and the text being edited is laid out for that device. The reported
// text selection stays the measurement of the view: with a whole slide painted
// into 180 by 101 pixels one device pixel covers about 88 twips, which is how
// far the preview's own rectangles can sit from the text they cover.
CPPUNIT_TEST_FIXTURE(SdTiledRenderingTest, testPreviewRenderKeepsReportedTextSelection)
{
    SdXImpressDocument* pXImpressDocument = createDoc("dummy.odp");
    sd::ViewShell* pViewShell = pXImpressDocument->GetDocShell()->GetViewShell();
    setupCOKitViewCallback(pViewShell->GetViewShellBase());

    uno::Reference<drawing::XDrawPage> xDrawPage(
        pXImpressDocument->getDrawPages()->getDrawPageByIndex(0));
    uno::Reference<text::XTextRange> xShape(xDrawPage->getShapeByIndex(0), uno::UNO_QUERY);
    xShape->setString(u"Aaa bbb."_ustr);

    SdrView* pView = pViewShell->GetView();
    pView->SdrBeginTextEdit(pViewShell->GetActualPage()->GetObj(0));
    CPPUNIT_ASSERT(pView->GetTextEditObject());
    pView->GetTextEditOutlinerView()->GetEditView().SetSelection(ESelection(0, 4, 0, 7));
    Scheduler::ProcessEventsToIdle();
    CPPUNIT_ASSERT_EQUAL(static_cast<std::size_t>(1), m_aSelection.size());
    const ::tools::Rectangle aSelectionOfTheView = m_aSelection[0];

    // Paint a preview of the slide: the whole page into 180 by 101 pixels.
    const Size aPageSize = pXImpressDocument->getDocumentSize();
    std::vector<unsigned char> aPixmap(180 * 101 * 4, 0);
    ScopedVclPtrInstance<VirtualDevice> pDevice(DeviceFormat::WITHOUT_ALPHA);
    pDevice->SetOutputSizePixelScaleOffsetAndKitBuffer(Size(180, 101), 1.0, Point(),
                                                       aPixmap.data());
    pXImpressDocument->paintTile(*pDevice, 180, 101, 0, 0, aPageSize.Width(),
                                aPageSize.Height());
    Scheduler::ProcessEventsToIdle();

    // This failed: the preview reported the rectangle it measured for its own
    // device, which is narrower than the text.
    CPPUNIT_ASSERT_EQUAL(static_cast<std::size_t>(1), m_aSelection.size());
    CPPUNIT_ASSERT_EQUAL(aSelectionOfTheView, m_aSelection[0]);
}

// The slide sorter repaints the thumbnail of the slide after each change, and that
// paint is not a tile. The reported text selection still stays the measurement of
// the view, so the highlight does not change size when the thumbnail is updated.
CPPUNIT_TEST_FIXTURE(SdTiledRenderingTest, testThumbnailPaintKeepsReportedTextSelection)
{
    SdXImpressDocument* pXImpressDocument = createDoc("dummy.odp");
    sd::ViewShell* pViewShell = pXImpressDocument->GetDocShell()->GetViewShell();
    setupCOKitViewCallback(pViewShell->GetViewShellBase());

    uno::Reference<drawing::XDrawPage> xDrawPage(
        pXImpressDocument->getDrawPages()->getDrawPageByIndex(0));
    uno::Reference<text::XTextRange> xShape(xDrawPage->getShapeByIndex(0), uno::UNO_QUERY);
    xShape->setString(u"Aaa bbb."_ustr);

    SdrView* pView = pViewShell->GetView();
    pView->SdrBeginTextEdit(pViewShell->GetActualPage()->GetObj(0));
    CPPUNIT_ASSERT(pView->GetTextEditObject());
    pView->GetTextEditOutlinerView()->GetEditView().SetSelection(ESelection(0, 4, 0, 7));
    Scheduler::ProcessEventsToIdle();
    CPPUNIT_ASSERT_EQUAL(static_cast<std::size_t>(1), m_aSelection.size());
    const ::tools::Rectangle aSelectionOfTheView = m_aSelection[0];

    // Paint the whole slide into a device of 180 pixels width, outside of tile painting.
    const Size aPageSize = pViewShell->GetActualPage()->GetSize();
    ScopedVclPtrInstance<VirtualDevice> pDevice;
    pDevice->SetOutputSizePixel(Size(180, 180 * aPageSize.Height() / aPageSize.Width()));
    const double fScale
        = 180.0 / pDevice->LogicToPixel(aPageSize, MapMode(MapUnit::Map100thMM)).Width();
    pDevice->SetMapMode(MapMode(MapUnit::Map100thMM, Point(), fScale, fScale));
    pView->CompleteRedraw(pDevice.get(),
                          vcl::Region(::tools::Rectangle(Point(), aPageSize)));

    CPPUNIT_ASSERT_EQUAL(static_cast<std::size_t>(1), m_aSelection.size());
    CPPUNIT_ASSERT_EQUAL(aSelectionOfTheView, m_aSelection[0]);
}

// Two views edit text on two different slides at the same time. What one of
// them does reaches every view as a document change, and a view that has a
// slide with an empty placeholder on it rebuilds its layout tags and with them
// the handles of what it has marked. A view that is editing text keeps the
// text it selected through all of that.
CPPUNIT_TEST_FIXTURE(SdTiledRenderingTest, testTextSelectionSurvivesEditingInAnotherView)
{
    SdXImpressDocument* pXImpressDocument = createDoc("2slides.odp");
    CPPUNIT_ASSERT(pXImpressDocument->getParts() >= 2);

    // The first view edits the title of the first slide and selects some text.
    SdTestViewCallback aView1;
    const int nView1 = KitHelper::getCurrentView();
    sd::ViewShell* pViewShell1 = pXImpressDocument->GetDocShell()->GetViewShell();
    SdrView* pView1 = pViewShell1->GetView();
    SdrObject* pTitle1 = pViewShell1->GetActualPage()->GetObj(0);
    pView1->MarkObj(pTitle1, pView1->GetSdrPageView());
    pView1->SdrBeginTextEdit(pTitle1);
    CPPUNIT_ASSERT(pView1->GetTextEditObject());
    pView1->GetTextEditOutlinerView()->GetEditView().SetSelection(ESelection(0, 0, 0, 5));
    CPPUNIT_ASSERT(pView1->GetTextEditOutlinerView()->GetEditView().HasSelection());
    Scheduler::ProcessEventsToIdle();
    aView1.m_aTextSelections.clear();

    // The second view sits on the second slide and starts editing the title
    // there.
    KitHelper::createView();
    pXImpressDocument->initializeForTiledRendering({});
    SdTestViewCallback aView2;
    pXImpressDocument->setPart(1);
    sd::ViewShell* pViewShell2 = pXImpressDocument->GetDocShell()->GetViewShell();
    SdrView* pView2 = pViewShell2->GetView();
    CPPUNIT_ASSERT(pView2 != pView1);
    SdrObject* pTitle2 = pViewShell2->GetActualPage()->GetObj(0);
    pView2->MarkObj(pTitle2, pView2->GetSdrPageView());
    pView2->SdrBeginTextEdit(pTitle2);
    CPPUNIT_ASSERT(pView2->GetTextEditObject());
    pView2->GetTextEditOutlinerView()->GetEditView().SetSelection(ESelection(0, 0, 0, 6));
    Scheduler::ProcessEventsToIdle();

    // This failed: the first view was told that its text selection is gone.
    for (const OString& rSelection : aView1.m_aTextSelections)
        CPPUNIT_ASSERT_MESSAGE("the first view was told its selection is gone",
                               !rSelection.isEmpty());
    CPPUNIT_ASSERT(pView1->GetTextEditObject());
    CPPUNIT_ASSERT(pView1->GetTextEditOutlinerView()->GetEditView().HasSelection());

    // The same holds the other way round while the first view carries on typing.
    aView2.m_aTextSelections.clear();
    KitHelper::setView(nView1);
    pXImpressDocument->postKeyEvent(COKitKeyEventType::DOWN, 'x', 0);
    pXImpressDocument->postKeyEvent(COKitKeyEventType::UP, 'x', 0);
    Scheduler::ProcessEventsToIdle();

    for (const OString& rSelection : aView2.m_aTextSelections)
        CPPUNIT_ASSERT_MESSAGE("the second view was told its selection is gone",
                               !rSelection.isEmpty());
    CPPUNIT_ASSERT(pView2->GetTextEditObject());
    CPPUNIT_ASSERT(pView2->GetTextEditOutlinerView()->GetEditView().HasSelection());
}

// One view selects text in a shape on the first slide. A second view on the second slide inserts
// a shape and deletes it. The first view keeps editing its text with the same selection.
CPPUNIT_TEST_FIXTURE(SdTiledRenderingTest, testTextSelectionSurvivesShapeDeleteInAnotherView)
{
    SdXImpressDocument* pXImpressDocument = createDoc("2slides.odp");
    CPPUNIT_ASSERT(pXImpressDocument->getParts() >= 2);

    SdTestViewCallback aView1;
    sd::ViewShell* pViewShell1 = pXImpressDocument->GetDocShell()->GetViewShell();
    SdrView* pView1 = pViewShell1->GetView();
    SdrObject* pTitle1 = pViewShell1->GetActualPage()->GetObj(0);
    pView1->MarkObj(pTitle1, pView1->GetSdrPageView());
    pView1->SdrBeginTextEdit(pTitle1);
    CPPUNIT_ASSERT(pView1->GetTextEditObject());
    pView1->GetTextEditOutlinerView()->GetEditView().SetSelection(ESelection(0, 0, 0, 5));
    Scheduler::ProcessEventsToIdle();

    KitHelper::createView();
    pXImpressDocument->initializeForTiledRendering({});
    SdTestViewCallback aView2;
    pXImpressDocument->setPart(1);
    sd::ViewShell* pViewShell2 = pXImpressDocument->GetDocShell()->GetViewShell();
    SdrView* pView2 = pViewShell2->GetView();
    CPPUNIT_ASSERT(pView2 != pView1);
    SdPage* pPage2 = pViewShell2->GetActualPage();
    const size_t nObjectCount = pPage2->GetObjCount();

    dispatchCommand(mxComponent, u".uno:BasicShapes.rectangle"_ustr, {});
    Scheduler::ProcessEventsToIdle();
    CPPUNIT_ASSERT_EQUAL(nObjectCount + 1, pPage2->GetObjCount());
    CPPUNIT_ASSERT_EQUAL(static_cast<size_t>(1), pView2->GetMarkedObjectList().GetMarkCount());

    pXImpressDocument->postKeyEvent(COKitKeyEventType::DOWN, 0, KEY_DELETE);
    pXImpressDocument->postKeyEvent(COKitKeyEventType::UP, 0, KEY_DELETE);
    Scheduler::ProcessEventsToIdle();
    CPPUNIT_ASSERT_EQUAL(nObjectCount, pPage2->GetObjCount());

    // This failed: the first view left text edit and kept the shape marked.
    CPPUNIT_ASSERT(pView1->GetTextEditObject());
    CPPUNIT_ASSERT(pView1->GetTextEditOutlinerView()->GetEditView().HasSelection());
    CPPUNIT_ASSERT_EQUAL(ESelection(0, 0, 0, 5),
                         pView1->GetTextEditOutlinerView()->GetEditView().GetSelection());
}

// Making the selected text bold lays it out wider, and the reported text
// selection is the measurement of the new layout.
CPPUNIT_TEST_FIXTURE(SdTiledRenderingTest, testReportedTextSelectionFollowsBoldChange)
{
    SdXImpressDocument* pXImpressDocument = createDoc("dummy.odp");
    sd::ViewShell* pViewShell = pXImpressDocument->GetDocShell()->GetViewShell();
    setupCOKitViewCallback(pViewShell->GetViewShellBase());

    uno::Reference<drawing::XDrawPage> xDrawPage(
        pXImpressDocument->getDrawPages()->getDrawPageByIndex(0));
    uno::Reference<text::XTextRange> xShape(xDrawPage->getShapeByIndex(0), uno::UNO_QUERY);
    xShape->setString(u"Aaa bbb."_ustr);

    SdrView* pView = pViewShell->GetView();
    pView->SdrBeginTextEdit(pViewShell->GetActualPage()->GetObj(0));
    CPPUNIT_ASSERT(pView->GetTextEditObject());
    pView->GetTextEditOutlinerView()->GetEditView().SetSelection(ESelection(0, 0, 0, 3));
    Scheduler::ProcessEventsToIdle();
    CPPUNIT_ASSERT_EQUAL(static_cast<std::size_t>(1), m_aSelection.size());
    const ::tools::Rectangle aSelectionOfTheRegularText = m_aSelection[0];

    dispatchCommand(mxComponent, u".uno:Bold"_ustr, {});
    Scheduler::ProcessEventsToIdle();

    // This failed: the text had become bold and wider, while the rectangle
    // reported for it was still the one measured before the change.
    CPPUNIT_ASSERT_EQUAL(static_cast<std::size_t>(1), m_aSelection.size());
    CPPUNIT_ASSERT_GREATER(aSelectionOfTheRegularText.GetWidth(), m_aSelection[0].GetWidth());
}

// A click into the text being edited collapses its selection. The collapsed
// selection is reported, so the client stops drawing the one it had.
CPPUNIT_TEST_FIXTURE(SdTiledRenderingTest, testClickReportsCollapsedTextSelection)
{
    SdXImpressDocument* pXImpressDocument = createDoc("dummy.odp");
    sd::ViewShell* pViewShell = pXImpressDocument->GetDocShell()->GetViewShell();
    setupCOKitViewCallback(pViewShell->GetViewShellBase());

    uno::Reference<drawing::XDrawPage> xDrawPage(
        pXImpressDocument->getDrawPages()->getDrawPageByIndex(0));
    uno::Reference<text::XTextRange> xShape(xDrawPage->getShapeByIndex(0), uno::UNO_QUERY);
    xShape->setString(u"Aaa bbb."_ustr);

    SdrView* pView = pViewShell->GetView();
    pView->SdrBeginTextEdit(pViewShell->GetActualPage()->GetObj(0));
    CPPUNIT_ASSERT(pView->GetTextEditObject());
    EditView& rEditView = pView->GetTextEditOutlinerView()->GetEditView();
    rEditView.SetSelection(ESelection(0, 4, 0, 7));
    Scheduler::ProcessEventsToIdle();
    CPPUNIT_ASSERT_EQUAL(u"bbb"_ustr, rEditView.GetSelected());
    CPPUNIT_ASSERT_EQUAL(static_cast<std::size_t>(1), m_aSelection.size());

    // Click into the first word, left of the selection. The click goes straight to the edit
    // view, and the report is checked before a repaint of the window can report it too.
    sd::Window* pWindow = pViewShell->GetActiveWindow();
    CPPUNIT_ASSERT(pWindow);
    const Point aClickLogic(
        o3tl::convert(m_aSelection[0].Left() - 500, o3tl::Length::twip, o3tl::Length::mm100),
        o3tl::convert(m_aSelection[0].Center().Y(), o3tl::Length::twip, o3tl::Length::mm100));
    const MouseEvent aClick(pWindow->LogicToPixel(aClickLogic), /*nClicks=*/1,
                            MouseEventModifiers::SIMPLECLICK, MOUSE_LEFT);
    rEditView.MouseButtonDown(aClick);
    rEditView.MouseButtonUp(aClick);

    CPPUNIT_ASSERT(!rEditView.HasSelection());
    // This failed: the last reported selection was still the one of "bbb".
    CPPUNIT_ASSERT(m_aSelection.empty());
}

/**
 * tests a cut/paste bug around bullet items in a list and
 * graphic (bitmap) bullet items in a list (Tdf103083, Tdf166882)
 */
CPPUNIT_TEST_FIXTURE(SdTiledRenderingTest, testClipNumRules)
{
    std::vector<const char*> aFileNames = { "tdf103083.fodp", "tdf166882.odp" };
    for (const char* pFileName : aFileNames)
    {
        // Load the document.
        SdXImpressDocument* pXImpressDocument = createDoc(pFileName);
        CPPUNIT_ASSERT(pXImpressDocument);

        sd::ViewShell* pViewShell = pXImpressDocument->GetDocShell()->GetViewShell();
        SdPage* pActualPage = pViewShell->GetActualPage();

        SdrObject* pObject1 = pActualPage->GetObj(1);
        CPPUNIT_ASSERT_EQUAL(SdrObjKind::OutlineText, pObject1->GetObjIdentifier());
        SdrTextObj* pTextObject = static_cast<SdrTextObj*>(pObject1);

        SdrView* pView = pViewShell->GetView();

        // select contents of bullet item
        ::tools::Rectangle aRect = pTextObject->GetCurrentBoundRect();
        pXImpressDocument->postMouseEvent(COKitMouseEventType::BUTTONDOWN,
            o3tl::toTwips(aRect.Left() + 2, o3tl::Length::mm100), o3tl::toTwips(aRect.Top() + 2, o3tl::Length::mm100),
            1, MOUSE_LEFT, 0);
        pXImpressDocument->postMouseEvent(COKitMouseEventType::BUTTONUP,
            o3tl::toTwips(aRect.Left() + 2, o3tl::Length::mm100), o3tl::toTwips(aRect.Top() + 2, o3tl::Length::mm100),
            1, MOUSE_LEFT, 0);
        Scheduler::ProcessEventsToIdle();
        pView->SdrBeginTextEdit(pTextObject);
        CPPUNIT_ASSERT(pView->GetTextEditObject());
        EditView& rEditView = pView->GetTextEditOutlinerView()->GetEditView();
        rEditView.SetSelection(ESelection(2, 0, 2, 33)); // start para, start char, end para, end char.
        CPPUNIT_ASSERT_EQUAL(u"They have all the same formatting"_ustr, rEditView.GetSelected());
        SdrOutliner* pOutliner = pView->GetTextEditOutliner();
        CPPUNIT_ASSERT_EQUAL(u"No-Logo Content~LT~Gliederung 2"_ustr,
            pOutliner->GetStyleSheet(2)->GetName());
        const EditTextObject& aEdit = pTextObject->GetOutlinerParaObject()->GetTextObject();
        const SvxNumBulletItem* pNumFmt = aEdit.GetParaAttribs(2).GetItem(EE_PARA_NUMBULLET);
        SvxNumberFormat aNumFmt(pNumFmt->GetNumRule().GetLevel(2));

        // cut contents of bullet item
        dispatchCommand(mxComponent, u".uno:Cut"_ustr, cpo::uno::Sequence<beans::PropertyValue>());

        CPPUNIT_ASSERT(pView->GetTextEditObject());
        EditView& rEditView2 = pView->GetTextEditOutlinerView()->GetEditView();
        rEditView2.SetSelection(ESelection(2, 0, 2, 10)); // start para, start char, end para, end char.
        CPPUNIT_ASSERT_EQUAL(OUString(), rEditView2.GetSelected());

        // paste contents of bullet item
        dispatchCommand(mxComponent, u".uno:Paste"_ustr, cpo::uno::Sequence<beans::PropertyValue>());

        // send an ESC key to trigger the commit of the edit to the main model
        pXImpressDocument->postKeyEvent(COKitKeyEventType::DOWN, 0, awt::Key::ESCAPE);
        pXImpressDocument->postKeyEvent(COKitKeyEventType::UP, 0, awt::Key::ESCAPE);
        Scheduler::ProcessEventsToIdle();

        pView->SdrBeginTextEdit(pTextObject);
        CPPUNIT_ASSERT(pView->GetTextEditObject());
        pOutliner = pView->GetTextEditOutliner();
        EditView& rEditView3 = pView->GetTextEditOutlinerView()->GetEditView();
        rEditView3.SetSelection(ESelection(2, 0, 2, 33)); // start para, start char, end para, end char.
        CPPUNIT_ASSERT_EQUAL(u"They have all the same formatting"_ustr, rEditView3.GetSelected());
        CPPUNIT_ASSERT_EQUAL(u"No-Logo Content~LT~Gliederung 2"_ustr,
            pOutliner->GetStyleSheet(2)->GetName());

        const EditTextObject& aEdit2 = pTextObject->GetOutlinerParaObject()->GetTextObject();
        const SvxNumBulletItem* pNumFmt2 = aEdit2.GetParaAttribs(2).GetItem(EE_PARA_NUMBULLET);
        SvxNumberFormat aNumFmt2(pNumFmt2->GetNumRule().GetLevel(2));

        bool bEqual(aNumFmt2 == aNumFmt);
        CPPUNIT_ASSERT_MESSAGE("Bullet properties changed after paste", bEqual);
    }
}

/**
 * tests a clone-formatting bug around table cell attributes
 */
CPPUNIT_TEST_FIXTURE(SdTiledRenderingTest, testTdf104405)
{
    // Load the document.
    SdXImpressDocument* pXImpressDocument = createDoc("tdf104405.fodp");
    sd::ViewShell* pViewShell = pXImpressDocument->GetDocShell()->GetViewShell();
    SdPage* pActualPage = pViewShell->GetActualPage();
    SdrObject* pObject = pActualPage->GetObj(2);
    auto pTableObject = dynamic_cast<sdr::table::SdrTableObj*>(pObject);
    CPPUNIT_ASSERT(pTableObject);

    // select the middle cell
    SdrView* pView = pViewShell->GetView();
    pView->MarkObj(pTableObject, pView->GetSdrPageView());
    pTableObject->setActiveCell(sdr::table::CellPos(2,1));
    pView->SdrBeginTextEdit(pTableObject);
    EditView& rEditView = pView->GetTextEditOutlinerView()->GetEditView();
    rEditView.SetSelection(ESelection(0, 0, 0, 3)); // start para, start char, end para, end char.

    // trigger the clone-formatting/paintbrush command to copy formatting contents of cell
    cpo::uno::Sequence aArgs{ comphelper::makePropertyValue(u"PersistentCopy"_ustr, true) };
    dispatchCommand(mxComponent, u".uno:FormatPaintbrush"_ustr, aArgs);

    // now click on the table
    pView->MarkObj(pTableObject, pView->GetSdrPageView());
    pTableObject->setActiveCell(sdr::table::CellPos(0,0));
    pView->SdrEndTextEdit(false);
    pView->SdrBeginTextEdit(pTableObject);
    EditView& rEditView2 = pView->GetTextEditOutlinerView()->GetEditView();
    rEditView2.SetSelection(ESelection(0, 0, 0, 3)); // start para, start char, end para, end char.
    ::tools::Rectangle aRect = pTableObject->GetCurrentBoundRect();
    pXImpressDocument->postMouseEvent(COKitMouseEventType::BUTTONDOWN,
                                      o3tl::toTwips(aRect.Left(), o3tl::Length::mm100), o3tl::toTwips(aRect.Top(), o3tl::Length::mm100),
                                      1, MOUSE_LEFT, 0);
    pXImpressDocument->postMouseEvent(COKitMouseEventType::BUTTONUP,
                                      o3tl::toTwips(aRect.Left(), o3tl::Length::mm100), o3tl::toTwips(aRect.Top(), o3tl::Length::mm100),
                                      1, MOUSE_LEFT, 0);

    Scheduler::ProcessEventsToIdle();

    // check that the first cell has acquired the resulting vertical style
    xmlDocUniquePtr pXmlDoc = parseXmlDump();
    // the following name has a compiler-dependent part
    CPPUNIT_ASSERT_EQUAL(
        u"2"_ustr,
        getXPath(
            pXmlDoc,
            "/SdDrawDocument/SdrModel/maPages/SdPage/SdrPage/SdrObjList/SdrTableObj/SdrTableObjImpl"
                "/TableModel/Cell[1]/DefaultProperties/SfxItemSet/SdrTextVertAdjustItem",
            "value"));
}

namespace
{
/// This helper clicks in the middle of the given cell of a table on a slide.
void clickIntoCell(SdXImpressDocument& rDocument, sdr::table::SdrTableObj& rTable,
                   sal_Int32 nColumn, sal_Int32 nRow)
{
    ::tools::Rectangle aCellRect;
    rTable.getCellBounds(sdr::table::CellPos(nColumn, nRow), aCellRect);
    // The rectangle stays empty when the table has no cell at that column and row.
    CPPUNIT_ASSERT(!aCellRect.IsEmpty());
    const Point aCentre = aCellRect.Center();
    const int nX = o3tl::toTwips(aCentre.X(), o3tl::Length::mm100);
    const int nY = o3tl::toTwips(aCentre.Y(), o3tl::Length::mm100);
    rDocument.postMouseEvent(COKitMouseEventType::BUTTONDOWN, nX, nY, 1, MOUSE_LEFT, 0);
    rDocument.postMouseEvent(COKitMouseEventType::BUTTONUP, nX, nY, 1, MOUSE_LEFT, 0);
    Scheduler::ProcessEventsToIdle();
}

/// This helper selects the whole text of the cell that is being edited.
void selectEditedText(SdrView& rView)
{
    OutlinerView* pOutlinerView = rView.GetTextEditOutlinerView();
    CPPUNIT_ASSERT(pOutlinerView);
    const sal_Int32 nTextLength = pOutlinerView->GetOutliner().GetEditEngine().GetTextLen(0);
    pOutlinerView->SetSelection(ESelection(0, 0, 0, nTextLength));
}

/// This helper returns the character formatting of the text that is selected in the cell being
/// edited.
SfxItemSet getEditedTextAttributes(SdrView& rView)
{
    OutlinerView* pOutlinerView = rView.GetTextEditOutlinerView();
    CPPUNIT_ASSERT(pOutlinerView);
    return pOutlinerView->GetAttribs();
}
}

/// A single undo takes a cell that was painted with Clone Formatting back to the formatting
/// it had, while its text is still being edited.
CPPUNIT_TEST_FIXTURE(SdTiledRenderingTest, testCloneFormattingUndoInTableCell)
{
    SdXImpressDocument* pXImpressDocument = createDoc("table-clone-formatting.fodp");
    sd::ViewShell* pViewShell = pXImpressDocument->GetDocShell()->GetViewShell();
    SdPage* pActualPage = pViewShell->GetActualPage();
    auto pTableObject = dynamic_cast<sdr::table::SdrTableObj*>(pActualPage->GetObj(0));
    CPPUNIT_ASSERT(pTableObject);
    SdrView* pView = pViewShell->GetView();

    // The text of the first cell gets a highlight colour, which is the formatting that the
    // paintbrush carries to the second cell.
    clickIntoCell(*pXImpressDocument, *pTableObject, 0, 0);
    selectEditedText(*pView);
    const sal_uInt32 nFontHeight
        = getEditedTextAttributes(*pView).Get(EE_CHAR_FONTHEIGHT).GetHeight();
    cpo::uno::Sequence aColourArgs{ comphelper::makePropertyValue(u"CharBackColor"_ustr,
                                                                  sal_Int32(0xffff00)) };
    dispatchCommand(mxComponent, u".uno:CharBackColor"_ustr, aColourArgs);
    Scheduler::ProcessEventsToIdle();

    // The paintbrush stays active, the way it does after a double click on its icon, and the
    // second cell takes the formatting of the first one.
    cpo::uno::Sequence aBrushArgs{ comphelper::makePropertyValue(u"PersistentCopy"_ustr, true) };
    dispatchCommand(mxComponent, u".uno:FormatPaintbrush"_ustr, aBrushArgs);
    Scheduler::ProcessEventsToIdle();
    clickIntoCell(*pXImpressDocument, *pTableObject, 1, 0);
    selectEditedText(*pView);
    CPPUNIT_ASSERT_EQUAL(Color(0xffff00),
                         getEditedTextAttributes(*pView).Get(EE_CHAR_BKGCOLOR).GetValue());

    dispatchCommand(mxComponent, u".uno:Undo"_ustr, {});
    Scheduler::ProcessEventsToIdle();

    selectEditedText(*pView);
    const SfxItemSet aAttributes = getEditedTextAttributes(*pView);
    // Without the fix one undo took back only a part of the paste. The text lost the character
    // height it started with, so it was shown at the larger height it inherits.
    CPPUNIT_ASSERT_EQUAL(nFontHeight, aAttributes.Get(EE_CHAR_FONTHEIGHT).GetHeight());
    CPPUNIT_ASSERT_EQUAL(COL_AUTO, aAttributes.Get(EE_CHAR_BKGCOLOR).GetValue());
}

CPPUNIT_TEST_FIXTURE(SdTiledRenderingTest, testTdf81754)
{
    SdXImpressDocument* pXImpressDocument = createDoc("tdf81754.pptx");
    sd::ViewShell* pViewShell = pXImpressDocument->GetDocShell()->GetViewShell();
    SdPage* pActualPage = pViewShell->GetActualPage();
    SdrObject* pObject = pActualPage->GetObj(1);

    SdrTextObj* pTextObj = static_cast<SdrTextObj*>(pObject);
    SdrView* pView = pViewShell->GetView();
    pView->MarkObj(pTextObj, pView->GetSdrPageView());
    SfxStringItem aInputString(SID_ATTR_CHAR, u"x"_ustr);
    pViewShell->GetViewFrame()->GetDispatcher()->ExecuteList(SID_ATTR_CHAR,
            SfxCallMode::SYNCHRON, { &aInputString });

    pXImpressDocument->postKeyEvent(COKitKeyEventType::DOWN, 'x', 0);
    pXImpressDocument->postKeyEvent(COKitKeyEventType::UP, 'x', 0);
    Scheduler::ProcessEventsToIdle();

    // now save, reload, and assert that we did not lose the edit
    saveAndReload(TestFilter::PPTX);

    uno::Reference<drawing::XDrawPagesSupplier> xDrawPagesSupplier(mxComponent, uno::UNO_QUERY);
    uno::Reference<drawing::XDrawPage> xPage(xDrawPagesSupplier->getDrawPages()->getDrawPageByIndex(0));
    uno::Reference<text::XTextRange> xShape(xPage->getShapeByIndex(1), uno::UNO_QUERY);
    CPPUNIT_ASSERT_EQUAL(u"Somethingxx"_ustr, xShape->getString());
}

CPPUNIT_TEST_FIXTURE(SdTiledRenderingTest, testTdf105502)
{
    // Load the document.
    SdXImpressDocument* pXImpressDocument = createDoc("tdf105502.odp");
    sd::ViewShell* pViewShell = pXImpressDocument->GetDocShell()->GetViewShell();
    sd::Window* pWindow = pViewShell->GetActiveWindow();
    CPPUNIT_ASSERT(pWindow);
    SdPage* pActualPage = pViewShell->GetActualPage();
    SdrObject* pObject = pActualPage->GetObj(0);
    auto pTableObject = dynamic_cast<sdr::table::SdrTableObj*>(pObject);
    CPPUNIT_ASSERT(pTableObject);

    // Select the first row.
    sd::View* pView = pViewShell->GetView();
    pView->MarkObj(pObject, pView->GetSdrPageView());
    pView->SdrBeginTextEdit(pObject);
    rtl::Reference<sdr::SelectionController> xSelectionController(pView->getSelectionController());
    CPPUNIT_ASSERT(xSelectionController.is());
    SfxRequest aRequest(*pViewShell->GetViewFrame(), SID_TABLE_SELECT_ROW);
    xSelectionController->Execute(aRequest);

    // Assert that the A1:B1 selection succeeded.
    CPPUNIT_ASSERT(xSelectionController->hasSelectedCells());
    sdr::table::CellPos aFirstCell;
    sdr::table::CellPos aLastCell;
    xSelectionController->getSelectedCells(aFirstCell, aLastCell);
    CPPUNIT_ASSERT_EQUAL(static_cast<sal_Int32>(0), aFirstCell.mnCol);
    CPPUNIT_ASSERT_EQUAL(static_cast<sal_Int32>(0), aFirstCell.mnRow);
    CPPUNIT_ASSERT_EQUAL(static_cast<sal_Int32>(1), aLastCell.mnCol);
    CPPUNIT_ASSERT_EQUAL(static_cast<sal_Int32>(0), aLastCell.mnRow);

    // Grow font size for the selection.
    dispatchCommand(mxComponent, u".uno:Grow"_ustr, {});

    // Assert that the selected A1 has now a larger font than the unselected
    // A2.
    xmlDocUniquePtr pXmlDoc = parseXmlDump();
    sal_Int32 nA1Height = getXPath(pXmlDoc, "//Cell[1]/SdrText/OutlinerParaObject/EditTextObject/EditTextObjectParagraph/SfxItemSet/SvxFontHeightItem[1]", "height").toInt32();
    sal_Int32 nA2Height = getXPath(pXmlDoc, "//Cell[3]/SdrText/OutlinerParaObject/EditTextObject/EditTextObjectParagraph/attribs[1]/SvxFontHeightItem", "height").toInt32();
    // This failed when FuText::ChangeFontSize() never did "continue" in the
    // text loop, instead of doing so depending on what IsInSelection() returns.
    CPPUNIT_ASSERT(nA1Height > nA2Height);

    // Check that selection remains the same
    CPPUNIT_ASSERT(xSelectionController->hasSelectedCells());
    xSelectionController->getSelectedCells(aFirstCell, aLastCell);
    CPPUNIT_ASSERT_EQUAL(static_cast<sal_Int32>(0), aFirstCell.mnCol);
    CPPUNIT_ASSERT_EQUAL(static_cast<sal_Int32>(0), aFirstCell.mnRow);
    CPPUNIT_ASSERT_EQUAL(static_cast<sal_Int32>(1), aLastCell.mnCol);
    CPPUNIT_ASSERT_EQUAL(static_cast<sal_Int32>(0), aLastCell.mnRow);
}

CPPUNIT_TEST_FIXTURE(SdTiledRenderingTest, testShowAndUseGridCallbacks)
{
    /*
        Showing and hiding grid is done via one command. Command toggles the grid state.
        Also "snapping the objects to grid" feature is toggled via one command.
        Here we switch on and off these 2 features and check the callbacks.
    */

    SdXImpressDocument* pXImpressDocument = createDoc("dummy.odp");
    pXImpressDocument->initializeForTiledRendering(cpo::uno::Sequence<beans::PropertyValue>());

    SdTestViewCallback aView;

    dispatchCommand(mxComponent, u".uno:GridVisible"_ustr, cpo::uno::Sequence<beans::PropertyValue>());
    CPPUNIT_ASSERT(std::find(aView.m_aStateChanged.begin(), aView.m_aStateChanged.end(), ".uno:GridVisible=true") != aView.m_aStateChanged.end());

    dispatchCommand(mxComponent, u".uno:GridVisible"_ustr, cpo::uno::Sequence<beans::PropertyValue>());
    CPPUNIT_ASSERT(std::find(aView.m_aStateChanged.begin(), aView.m_aStateChanged.end(), ".uno:GridVisible=false") != aView.m_aStateChanged.end());

    // A presentation starts without the snap to the grid, so the first toggle turns it on.
    dispatchCommand(mxComponent, u".uno:GridUse"_ustr, cpo::uno::Sequence<beans::PropertyValue>());
    CPPUNIT_ASSERT(std::find(aView.m_aStateChanged.begin(), aView.m_aStateChanged.end(), ".uno:GridUse=true") != aView.m_aStateChanged.end());

    dispatchCommand(mxComponent, u".uno:GridUse"_ustr, cpo::uno::Sequence<beans::PropertyValue>());
    CPPUNIT_ASSERT(std::find(aView.m_aStateChanged.begin(), aView.m_aStateChanged.end(), ".uno:GridUse=false") != aView.m_aStateChanged.end());
}

CPPUNIT_TEST_FIXTURE(SdTiledRenderingTest, testSnapToGridOfTheDocumentIgnored)
{
    // The document was saved with the snap to the grid on, as every presentation saved before the
    // default changed was.
    SdXImpressDocument* pXImpressDocument = createDoc("dummy.odp");
    pXImpressDocument->initializeForTiledRendering(cpo::uno::Sequence<beans::PropertyValue>());

    sd::ViewShell* pViewShell = pXImpressDocument->GetDocShell()->GetViewShell();
    CPPUNIT_ASSERT(!pViewShell->GetDrawView()->IsGridSnap());
}

CPPUNIT_TEST_FIXTURE(SdTiledRenderingTest, testCommentCallbacks)
{
    // Load the document.
    SdXImpressDocument* pXImpressDocument = createDoc("dummy.odp", comphelper::InitPropertySequence(
    {
        {u".uno:Author"_ustr, cpo::uno::Any(u"Kit User1"_ustr)},
    }));
    SdTestViewCallback aView1;
    int nView1 = KitHelper::getCurrentView();

    KitHelper::createView();
    cpo::uno::Sequence<beans::PropertyValue> aArgs(comphelper::InitPropertySequence(
    {
        {u".uno:Author"_ustr, cpo::uno::Any(u"Kit User2"_ustr)},
    }));
    pXImpressDocument->initializeForTiledRendering(aArgs);
    SdTestViewCallback aView2;
    int nView2 = KitHelper::getCurrentView();

    KitHelper::setView(nView1);

    // Add a new comment
    aArgs = comphelper::InitPropertySequence(
    {
        {u"Text"_ustr, cpo::uno::Any(u"Comment"_ustr)},
    });
    dispatchCommand(mxComponent, u".uno:InsertAnnotation"_ustr, aArgs);

    // We received a COKitCallbackType::COMMENT callback with comment 'Add' action
    CPPUNIT_ASSERT_EQUAL(std::string("Add"), aView1.m_aCommentCallbackResult.get<std::string>("action"));
    CPPUNIT_ASSERT_EQUAL(std::string("Add"), aView2.m_aCommentCallbackResult.get<std::string>("action"));
    int nComment1 = aView1.m_aCommentCallbackResult.get<int>("id");
    CPPUNIT_ASSERT_EQUAL(nComment1, aView2.m_aCommentCallbackResult.get<int>("id"));
    css::util::DateTime aDateTime;
    OUString aDateTimeString = OUString::createFromAscii(aView1.m_aCommentCallbackResult.get<std::string>("dateTime"));
    CPPUNIT_ASSERT(utl::ISO8601parseDateTime(aDateTimeString, aDateTime));
    CPPUNIT_ASSERT_EQUAL(std::string("Kit User1"), aView1.m_aCommentCallbackResult.get<std::string>("author"));
    CPPUNIT_ASSERT_EQUAL(std::string("Kit User1"), aView2.m_aCommentCallbackResult.get<std::string>("author"));
    CPPUNIT_ASSERT_EQUAL(std::string("Comment"), aView1.m_aCommentCallbackResult.get<std::string>("text"));
    CPPUNIT_ASSERT_EQUAL(std::string("Comment"), aView2.m_aCommentCallbackResult.get<std::string>("text"));
    CPPUNIT_ASSERT(!aView1.m_aCommentCallbackResult.get<std::string>("part").empty());
    CPPUNIT_ASSERT(!aView2.m_aCommentCallbackResult.get<std::string>("part").empty());

    // Reply to a just added comment
    KitHelper::setView(nView2);
    aArgs = comphelper::InitPropertySequence(
    {
        {u"Id"_ustr, cpo::uno::Any(OUString::number(nComment1))},
        {u"Text"_ustr, cpo::uno::Any(u"Reply to comment"_ustr)},
    });
    dispatchCommand(mxComponent, u".uno:ReplyToAnnotation"_ustr, aArgs);

    // We received a COKitCallbackType::COMMENT callback with comment 'Modify' action
    CPPUNIT_ASSERT_EQUAL(std::string("Modify"), aView1.m_aCommentCallbackResult.get<std::string>("action"));
    CPPUNIT_ASSERT_EQUAL(std::string("Modify"), aView2.m_aCommentCallbackResult.get<std::string>("action"));
    CPPUNIT_ASSERT_EQUAL(nComment1, aView1.m_aCommentCallbackResult.get<int>("id"));
    CPPUNIT_ASSERT_EQUAL(nComment1, aView2.m_aCommentCallbackResult.get<int>("id"));
    CPPUNIT_ASSERT_EQUAL(std::string("Kit User2"), aView1.m_aCommentCallbackResult.get<std::string>("author"));
    CPPUNIT_ASSERT_EQUAL(std::string("Kit User2"), aView2.m_aCommentCallbackResult.get<std::string>("author"));
    OUString aReplyTextView1 = OUString::createFromAscii(aView1.m_aCommentCallbackResult.get<std::string>("text"));
    OUString aReplyTextView2 = OUString::createFromAscii(aView2.m_aCommentCallbackResult.get<std::string>("text"));
    CPPUNIT_ASSERT(aReplyTextView1.startsWith("Reply to Kit User1"));
    CPPUNIT_ASSERT(aReplyTextView1.endsWith("Reply to comment"));
    CPPUNIT_ASSERT(aReplyTextView2.startsWith("Reply to Kit User1"));
    CPPUNIT_ASSERT(aReplyTextView2.endsWith("Reply to comment"));
    CPPUNIT_ASSERT(!aView1.m_aCommentCallbackResult.get<std::string>("part").empty());
    CPPUNIT_ASSERT(!aView2.m_aCommentCallbackResult.get<std::string>("part").empty());

    // Edit this annotation now
    aArgs = comphelper::InitPropertySequence(
    {
        {u"Id"_ustr, cpo::uno::Any(OUString::number(nComment1))},
        {u"Text"_ustr, cpo::uno::Any(u"Edited comment"_ustr)},
    });
    dispatchCommand(mxComponent, u".uno:EditAnnotation"_ustr, aArgs);

    // We received a COKitCallbackType::COMMENT callback with comment 'Modify' action
    CPPUNIT_ASSERT_EQUAL(std::string("Modify"), aView1.m_aCommentCallbackResult.get<std::string>("action"));
    CPPUNIT_ASSERT_EQUAL(std::string("Modify"), aView2.m_aCommentCallbackResult.get<std::string>("action"));
    CPPUNIT_ASSERT_EQUAL(nComment1, aView1.m_aCommentCallbackResult.get<int>("id"));
    CPPUNIT_ASSERT_EQUAL(nComment1, aView2.m_aCommentCallbackResult.get<int>("id"));
    CPPUNIT_ASSERT(!aView1.m_aCommentCallbackResult.get<std::string>("part").empty());
    CPPUNIT_ASSERT(!aView2.m_aCommentCallbackResult.get<std::string>("part").empty());
    CPPUNIT_ASSERT_EQUAL(std::string("Edited comment"), aView1.m_aCommentCallbackResult.get<std::string>("text"));
    CPPUNIT_ASSERT_EQUAL(std::string("Edited comment"), aView2.m_aCommentCallbackResult.get<std::string>("text"));

    // Delete the comment
    aArgs = comphelper::InitPropertySequence(
    {
        {u"Id"_ustr, cpo::uno::Any(OUString::number(nComment1))},
    });
    dispatchCommand(mxComponent, u".uno:DeleteAnnotation"_ustr, aArgs);

    // We received a COKitCallbackType::COMMENT callback with comment 'Remove' action
    CPPUNIT_ASSERT_EQUAL(std::string("Remove"), aView1.m_aCommentCallbackResult.get<std::string>("action"));
    CPPUNIT_ASSERT_EQUAL(std::string("Remove"), aView2.m_aCommentCallbackResult.get<std::string>("action"));
    CPPUNIT_ASSERT_EQUAL(nComment1, aView1.m_aCommentCallbackResult.get<int>("id"));
    CPPUNIT_ASSERT_EQUAL(nComment1, aView2.m_aCommentCallbackResult.get<int>("id"));
}

CPPUNIT_TEST_FIXTURE(SdTiledRenderingTest, testCommentChangeImpress)
{
    cpo::uno::Sequence<beans::PropertyValue> aArgs;

    // Load the document.
    createDoc("dummy.odp", comphelper::InitPropertySequence(
    {
        {u".uno:Author"_ustr, cpo::uno::Any(u"Kit User1"_ustr)},
    }));

    SdTestViewCallback aView1;

    // Add a new comment
    aArgs = comphelper::InitPropertySequence(
    {
        {u"Text"_ustr, cpo::uno::Any(u"Comment"_ustr)},
    });
    dispatchCommand(mxComponent, u".uno:InsertAnnotation"_ustr, aArgs);

    CPPUNIT_ASSERT_EQUAL(std::string("Add"), aView1.m_aCommentCallbackResult.get<std::string>("action"));

    int nComment1 = aView1.m_aCommentCallbackResult.get<int>("id");

    CPPUNIT_ASSERT(!aView1.m_aCommentCallbackResult.get<std::string>("part").empty());
    CPPUNIT_ASSERT_EQUAL(std::string("Comment"), aView1.m_aCommentCallbackResult.get<std::string>("text"));
    CPPUNIT_ASSERT_EQUAL(std::string("0, 0, 500, 280"), aView1.m_aCommentCallbackResult.get<std::string>("rectangle"));

    // Edit this annotation now
    aArgs = comphelper::InitPropertySequence(
    {
        {u"Id"_ustr, cpo::uno::Any(OUString::number(nComment1))},
        {u"PositionX"_ustr, cpo::uno::Any(sal_Int32(10))},
        {u"PositionY"_ustr, cpo::uno::Any(sal_Int32(20))}
    });
    dispatchCommand(mxComponent, u".uno:EditAnnotation"_ustr, aArgs);

    CPPUNIT_ASSERT_EQUAL(std::string("Modify"), aView1.m_aCommentCallbackResult.get<std::string>("action"));
    CPPUNIT_ASSERT_EQUAL(std::string("Comment"), aView1.m_aCommentCallbackResult.get<std::string>("text"));
    CPPUNIT_ASSERT_EQUAL(std::string("10, 20, 500, 280"), aView1.m_aCommentCallbackResult.get<std::string>("rectangle"));
}

CPPUNIT_TEST_FIXTURE(SdTiledRenderingTest, testCommentChangeDraw)
{
    cpo::uno::Sequence<beans::PropertyValue> aArgs;

    // Load the document.
    createDoc("dummy.odg", comphelper::InitPropertySequence(
    {
        {u".uno:Author"_ustr, cpo::uno::Any(u"Kit User1"_ustr)},
    }));

    SdTestViewCallback aView1;

    // Add a new comment
    aArgs = comphelper::InitPropertySequence(
    {
        {u"Text"_ustr, cpo::uno::Any(u"Comment"_ustr)},
    });
    dispatchCommand(mxComponent, u".uno:InsertAnnotation"_ustr, aArgs);

    CPPUNIT_ASSERT_EQUAL(std::string("Add"), aView1.m_aCommentCallbackResult.get<std::string>("action"));

    int nComment1 = aView1.m_aCommentCallbackResult.get<int>("id");

    CPPUNIT_ASSERT(!aView1.m_aCommentCallbackResult.get<std::string>("part").empty());
    CPPUNIT_ASSERT_EQUAL(std::string("Comment"), aView1.m_aCommentCallbackResult.get<std::string>("text"));
    CPPUNIT_ASSERT_EQUAL(std::string("0, 0, 500, 280"), aView1.m_aCommentCallbackResult.get<std::string>("rectangle"));

    // Edit this annotation now
    aArgs = comphelper::InitPropertySequence(
    {
        {u"Id"_ustr, cpo::uno::Any(OUString::number(nComment1))},
        {u"PositionX"_ustr, cpo::uno::Any(sal_Int32(10))},
        {u"PositionY"_ustr, cpo::uno::Any(sal_Int32(20))}
    });
    dispatchCommand(mxComponent, u".uno:EditAnnotation"_ustr, aArgs);

    CPPUNIT_ASSERT_EQUAL(std::string("Modify"), aView1.m_aCommentCallbackResult.get<std::string>("action"));
    CPPUNIT_ASSERT_EQUAL(std::string("Comment"), aView1.m_aCommentCallbackResult.get<std::string>("text"));
    CPPUNIT_ASSERT_EQUAL(std::string("10, 20, 500, 280"), aView1.m_aCommentCallbackResult.get<std::string>("rectangle"));
}

CPPUNIT_TEST_FIXTURE(SdTiledRenderingTest, testMultiViewInsertDeletePage)
{
    // Load the document.
    SdXImpressDocument* pXImpressDocument = createDoc("dummy.odp");
    SdTestViewCallback aView1;
    int nView1 = KitHelper::getCurrentView();
    cpo::uno::Sequence<beans::PropertyValue> aArgs;
    SdDrawDocument* pDoc = pXImpressDocument->GetDocShell()->GetDoc();

    // Create second view
    KitHelper::createView();
    pXImpressDocument->initializeForTiledRendering(aArgs);
    SdTestViewCallback aView2;
    int nView2 = KitHelper::getCurrentView();

    // the document has 8 slides
    CPPUNIT_ASSERT_EQUAL(static_cast<sal_uInt16>(8), pDoc->GetSdPageCount(PageKind::Standard));

    // Switch to 5th page in 2nd view
    pXImpressDocument->setPart(4);

    // Insert slide in 1st view
    KitHelper::setView(nView1);
    dispatchCommand(mxComponent, u".uno:InsertPage"_ustr, aArgs);

    // See if the current slide number changed in 2nd view too
    KitHelper::setView(nView2);
    CPPUNIT_ASSERT_EQUAL(5, pXImpressDocument->getPart());

    // Delete the page in 1st view now
    KitHelper::setView(nView1);
    dispatchCommand(mxComponent, u".uno:DeletePage"_ustr, aArgs);

    // See if current slide number changed in 2nd view too
    KitHelper::setView(nView2);
    CPPUNIT_ASSERT_EQUAL(4, pXImpressDocument->getPart());
}

CPPUNIT_TEST_FIXTURE(SdTiledRenderingTest, testMultiViewInsertDeletePage2)
{
    // Load the document.
    SdXImpressDocument* pXImpressDocument = createDoc("dummy.odp");
    SdTestViewCallback aView1;
    int nView1 = KitHelper::getCurrentView();
    cpo::uno::Sequence<beans::PropertyValue> aArgs;
    SdDrawDocument* pDoc = pXImpressDocument->GetDocShell()->GetDoc();

    // Create second view
    KitHelper::createView();
    pXImpressDocument->initializeForTiledRendering(aArgs);
    SdTestViewCallback aView2;
    int nView2 = KitHelper::getCurrentView();

    // the document has 8 slides
    CPPUNIT_ASSERT_EQUAL(static_cast<sal_uInt16>(8), pDoc->GetSdPageCount(PageKind::Standard));

    // Switch to 5th page in 2nd view
    pXImpressDocument->setPart(4);

    // Begin text edit on the only object on the slide.
    sd::ViewShell* pViewShell = pXImpressDocument->GetDocShell()->GetViewShell();
    SdPage* pActualPage = pViewShell->GetActualPage();
    SdrObject* pObject1 = pActualPage->GetObj(0);
    CPPUNIT_ASSERT(pObject1 != nullptr);
    CPPUNIT_ASSERT_EQUAL(SdrObjKind::TitleText, pObject1->GetObjIdentifier());
    SdrTextObj* pTextObject = static_cast<SdrTextObj*>(pObject1);

    // Double-click outside the text to enter edit mode.
    const ::tools::Rectangle aRect = pTextObject->GetCurrentBoundRect();
    const auto cornerX = o3tl::toTwips(aRect.Left() + (aRect.getOpenWidth() / 4), o3tl::Length::mm100);
    const auto cornerY = o3tl::toTwips(aRect.Top() + (aRect.getOpenHeight() / 4), o3tl::Length::mm100);
    pXImpressDocument->postMouseEvent(COKitMouseEventType::BUTTONDOWN,
                                      cornerX, cornerY,
                                      2, MOUSE_LEFT, 0);
    pXImpressDocument->postMouseEvent(COKitMouseEventType::BUTTONUP,
                                      cornerX, cornerY,
                                      2, MOUSE_LEFT, 0);
    Scheduler::ProcessEventsToIdle();

    // We must be in text editing mode and have cursor visible.
    CPPUNIT_ASSERT(pViewShell->GetView()->IsTextEdit());

    // Insert slide in 1st view
    KitHelper::setView(nView1);
    dispatchCommand(mxComponent, u".uno:InsertPage"_ustr, aArgs);

    // See if the current slide number changed in 2nd view too
    KitHelper::setView(nView2);
    CPPUNIT_ASSERT_EQUAL(5, pXImpressDocument->getPart());

    // Delete the page in 1st view now
    KitHelper::setView(nView1);
    dispatchCommand(mxComponent, u".uno:DeletePage"_ustr, aArgs);

    // See if current slide number changed in 2nd view too
    KitHelper::setView(nView2);
    CPPUNIT_ASSERT_EQUAL(4, pXImpressDocument->getPart());

    // We must be still in text editing mode and have cursor visible.
    CPPUNIT_ASSERT(pViewShell->GetView()->IsTextEdit());
}

CPPUNIT_TEST_FIXTURE(SdTiledRenderingTest, testUndoSlideDeleteKeepsOtherViewOnItsSlide)
{
    // A view that types on a slide stays on that slide when another view deletes the slide before
    // it and brings it back, even when its next keystroke comes before the views catch up.
    SdXImpressDocument* pXImpressDocument = createDoc("dummy.odp");
    SdTestViewCallback aView1;
    int nView1 = KitHelper::getCurrentView();
    sd::ViewShell* pViewShell1 = pXImpressDocument->GetDocShell()->GetViewShell();

    KitHelper::createView();
    pXImpressDocument->initializeForTiledRendering({});
    SdTestViewCallback aView2;
    int nView2 = KitHelper::getCurrentView();

    // The second view types into the title of the fourth slide.
    pXImpressDocument->setPart(3);
    sd::ViewShell* pViewShell2 = pXImpressDocument->GetDocShell()->GetViewShell();
    SdPage* pPage2 = pViewShell2->GetActualPage();
    SdrTextObj* pTextObject = DynCastSdrTextObj(pPage2->GetObj(0));
    CPPUNIT_ASSERT(pTextObject);
    SdrView* pView2 = pViewShell2->GetView();
    pView2->MarkObj(pTextObject, pView2->GetSdrPageView());
    auto typeKey = [pXImpressDocument](int nCharCode) {
        pXImpressDocument->postKeyEvent(COKitKeyEventType::DOWN, nCharCode, 0);
        pXImpressDocument->postKeyEvent(COKitKeyEventType::UP, nCharCode, 0);
        Scheduler::ProcessEventsToIdle();
    };
    typeKey('a');
    CPPUNIT_ASSERT(pView2->IsTextEdit());

    // The first view deletes the third slide, which is the one before the slide of the second
    // view.
    KitHelper::setView(nView1);
    pXImpressDocument->setPart(2);
    dispatchCommand(mxComponent, u".uno:DeletePage"_ustr, {});
    Scheduler::ProcessEventsToIdle();
    KitHelper::setView(nView2);
    CPPUNIT_ASSERT_EQUAL(pPage2, pViewShell2->GetActualPage());
    typeKey('b');

    // The first view brings the slide back, and the next keystroke of the second view comes
    // before the views have processed their pending events.
    KitHelper::setView(nView1);
    SfxRequest aUndo(SID_UNDO, SfxCallMode::SLOT, pXImpressDocument->GetDoc()->GetPool());
    aUndo.AppendItem(SfxUInt16Item(SID_UNDO, 1));
    pViewShell1->ExecuteSlot(aUndo);
    CPPUNIT_ASSERT(aUndo.IsDone());
    KitHelper::setView(nView2);

    // The second view is on its own slide, which is the fourth slide again.
    CPPUNIT_ASSERT_EQUAL(pPage2, pViewShell2->GetActualPage());
    CPPUNIT_ASSERT_EQUAL(3, pXImpressDocument->getPart());
    typeKey('c');
    CPPUNIT_ASSERT_EQUAL(pPage2, pViewShell2->GetActualPage());

    // It still edits the title there, and has all that it typed.
    CPPUNIT_ASSERT(pView2->IsTextEdit());
    CPPUNIT_ASSERT_EQUAL(pTextObject, pView2->GetTextEditObject());
    const OUString aText = pView2->GetTextEditOutliner()->GetEditEngine().GetText();
    CPPUNIT_ASSERT_MESSAGE(aText.toUtf8().getStr(), aText.endsWith("abc"));
}

CPPUNIT_TEST_FIXTURE(SdTiledRenderingTest, testMasterInsertedByOtherViewKeepsViewOnItsMaster)
{
    // A view that shows a master page stays on that master page when another view inserts a
    // master page before it, and it stays there when it becomes the active view again.
    SdXImpressDocument* pXImpressDocument = createDoc("dummy.odp");
    SdDrawDocument* pDoc = pXImpressDocument->GetDoc();
    uno::Reference<drawing::XMasterPagesSupplier> xMasterPagesSupplier(mxComponent,
                                                                       uno::UNO_QUERY_THROW);
    uno::Reference<drawing::XDrawPages> xMasterPages = xMasterPagesSupplier->getMasterPages();
    // An extra master page at the end lets the first view show a master page that is not the
    // first one.
    xMasterPages->insertNewByIndex(xMasterPages->getCount());
    Scheduler::ProcessEventsToIdle();

    SdTestViewCallback aView1;
    int nView1 = KitHelper::getCurrentView();
    sd::ViewShell* pViewShell1 = pXImpressDocument->GetDocShell()->GetViewShell();
    pXImpressDocument->setEditMode(1);
    Scheduler::ProcessEventsToIdle();
    pXImpressDocument->setPart(1);
    Scheduler::ProcessEventsToIdle();
    SdrPage* pMasterPage = pDoc->GetMasterSdPage(1, PageKind::Standard);
    CPPUNIT_ASSERT_EQUAL(pMasterPage, pViewShell1->GetView()->GetSdrPageView()->GetPage());

    KitHelper::createView();
    pXImpressDocument->initializeForTiledRendering({});
    SdTestViewCallback aView2;
    Scheduler::ProcessEventsToIdle();

    // The second view inserts a master page in front of the one the first view shows.
    xMasterPages->insertNewByIndex(0);
    Scheduler::ProcessEventsToIdle();
    CPPUNIT_ASSERT_EQUAL(pMasterPage,
                         static_cast<SdrPage*>(pDoc->GetMasterSdPage(2, PageKind::Standard)));
    CPPUNIT_ASSERT_EQUAL(pMasterPage, pViewShell1->GetView()->GetSdrPageView()->GetPage());

    // The first view becomes the active view again and shows the same master page at its new
    // position.
    KitHelper::setView(nView1);
    CPPUNIT_ASSERT_EQUAL(pMasterPage, pViewShell1->GetView()->GetSdrPageView()->GetPage());
    CPPUNIT_ASSERT_EQUAL(2, pXImpressDocument->getPart());
}

CPPUNIT_TEST_FIXTURE(SdTiledRenderingTest, testDisableUndoRepair)
{
    // Load the document.
    SdXImpressDocument* pXImpressDocument = createDoc("dummy.odp");

    // Create View 1
    SfxViewShell* pView1 = SfxViewShell::Current();
    sd::ViewShell* pViewShell1 = pXImpressDocument->GetDocShell()->GetViewShell();
    int nView1 = KitHelper::getCurrentView();

    // Create View 2
    KitHelper::createView();
    SfxViewShell* pView2 = SfxViewShell::Current();
    sd::ViewShell* pViewShell2 = pXImpressDocument->GetDocShell()->GetViewShell();
    int nView2 = KitHelper::getCurrentView();

    // Check UNDO is disabled
    {
        std::unique_ptr<SfxPoolItem> pItem1;
        std::unique_ptr<SfxPoolItem> pItem2;
        CPPUNIT_ASSERT_EQUAL(SfxItemState::DISABLED, pView1->GetViewFrame().GetBindings().QueryState(SID_UNDO, pItem1));
        CPPUNIT_ASSERT_EQUAL(SfxItemState::DISABLED, pView2->GetViewFrame().GetBindings().QueryState(SID_UNDO, pItem2));
    }

    // Insert a character in the first view.
    KitHelper::setView(nView1);
    pXImpressDocument->postKeyEvent(COKitKeyEventType::DOWN, 0, awt::Key::TAB);
    pXImpressDocument->postKeyEvent(COKitKeyEventType::UP, 0, awt::Key::TAB);
    pXImpressDocument->postKeyEvent(COKitKeyEventType::DOWN, 'h', 0);
    pXImpressDocument->postKeyEvent(COKitKeyEventType::UP, 'h', 0);
    Scheduler::ProcessEventsToIdle();
    CPPUNIT_ASSERT(pViewShell1->GetView()->IsTextEdit());
    pXImpressDocument->postKeyEvent(COKitKeyEventType::DOWN, 0, awt::Key::ESCAPE);
    pXImpressDocument->postKeyEvent(COKitKeyEventType::UP, 0, awt::Key::ESCAPE);
    Scheduler::ProcessEventsToIdle();
    CPPUNIT_ASSERT(!pViewShell1->GetView()->IsTextEdit());

    // Check
    {
        std::unique_ptr<SfxPoolItem> xItem1;
        pView1->GetViewFrame().GetBindings().QueryState(SID_UNDO, xItem1);
        const auto* pUInt32Item1 = dynamic_cast<const SfxUInt32Item*>(xItem1.get());
        CPPUNIT_ASSERT(!pUInt32Item1);

        std::unique_ptr<SfxPoolItem> xItem2;
        pView2->GetViewFrame().GetBindings().QueryState(SID_UNDO, xItem2);
        const auto* pUInt32Item2 = dynamic_cast<const SfxUInt32Item*>(xItem2.get());
        CPPUNIT_ASSERT(pUInt32Item2);
        CPPUNIT_ASSERT_EQUAL(static_cast<sal_uInt32>(SID_REPAIRPACKAGE), pUInt32Item2->GetValue());
    }

    // Insert a character in the second view.
    KitHelper::setView(nView2);
    pXImpressDocument->setPart(1);
    pXImpressDocument->postKeyEvent(COKitKeyEventType::DOWN, 0, awt::Key::TAB);
    pXImpressDocument->postKeyEvent(COKitKeyEventType::UP, 0, awt::Key::TAB);
    pXImpressDocument->postKeyEvent(COKitKeyEventType::DOWN, 'c', 0);
    pXImpressDocument->postKeyEvent(COKitKeyEventType::UP, 'c', 0);
    Scheduler::ProcessEventsToIdle();
    CPPUNIT_ASSERT(pViewShell2->GetView()->IsTextEdit());
    pXImpressDocument->postKeyEvent(COKitKeyEventType::DOWN, 0, awt::Key::ESCAPE);
    pXImpressDocument->postKeyEvent(COKitKeyEventType::UP, 0, awt::Key::ESCAPE);
    Scheduler::ProcessEventsToIdle();
    CPPUNIT_ASSERT(!pViewShell2->GetView()->IsTextEdit());

    // Check
    {
        std::unique_ptr<SfxPoolItem> xItem1;
        pView1->GetViewFrame().GetBindings().QueryState(SID_UNDO, xItem1);
        const SfxUInt32Item* pUInt32Item = dynamic_cast<const SfxUInt32Item*>(xItem1.get());
        CPPUNIT_ASSERT(pUInt32Item);
        CPPUNIT_ASSERT_EQUAL(static_cast<sal_uInt32>(SID_REPAIRPACKAGE), pUInt32Item->GetValue());

        std::unique_ptr<SfxPoolItem> xItem2;
        pView2->GetViewFrame().GetBindings().QueryState(SID_UNDO, xItem2);
        CPPUNIT_ASSERT(!dynamic_cast< const SfxUInt32Item* >(xItem2.get()));
    }
}

CPPUNIT_TEST_FIXTURE(SdTiledRenderingTest, testDocumentRepair)
{
    // Create two views.
    SdXImpressDocument* pXImpressDocument = createDoc("dummy.odp");
    CPPUNIT_ASSERT(pXImpressDocument);

    // view #1
    SfxViewShell* pView1 = SfxViewShell::Current();

    // view #2
    KitHelper::createView();
    SfxViewShell* pView2 = SfxViewShell::Current();
    int nView2 = KitHelper::getCurrentView();
    sd::ViewShell* pViewShell2 = pXImpressDocument->GetDocShell()->GetViewShell();

    CPPUNIT_ASSERT(pView1 != pView2);
    {
        std::unique_ptr<SfxBoolItem> pItem1;
        pView1->GetViewFrame().GetBindings().QueryState(SID_DOC_REPAIR, pItem1);
        CPPUNIT_ASSERT(pItem1);
        CPPUNIT_ASSERT_EQUAL(false, pItem1->GetValue());

        std::unique_ptr<SfxBoolItem> pItem2;
        pView2->GetViewFrame().GetBindings().QueryState(SID_DOC_REPAIR, pItem2);
        CPPUNIT_ASSERT(pItem2);
        CPPUNIT_ASSERT_EQUAL(false, pItem2->GetValue());
    }

    // Insert a character in the second view.
    KitHelper::setView(nView2);
    pXImpressDocument->setPart(1);
    pXImpressDocument->postKeyEvent(COKitKeyEventType::DOWN, 0, awt::Key::TAB);
    pXImpressDocument->postKeyEvent(COKitKeyEventType::UP, 0, awt::Key::TAB);
    pXImpressDocument->postKeyEvent(COKitKeyEventType::DOWN, 'c', 0);
    pXImpressDocument->postKeyEvent(COKitKeyEventType::UP, 'c', 0);
    Scheduler::ProcessEventsToIdle();
    CPPUNIT_ASSERT(pViewShell2->GetView()->IsTextEdit());
    pXImpressDocument->postKeyEvent(COKitKeyEventType::DOWN, 0, awt::Key::ESCAPE);
    pXImpressDocument->postKeyEvent(COKitKeyEventType::UP, 0, awt::Key::ESCAPE);
    Scheduler::ProcessEventsToIdle();
    CPPUNIT_ASSERT(!pViewShell2->GetView()->IsTextEdit());

    {
        std::unique_ptr<SfxBoolItem> pItem1;
        pView1->GetViewFrame().GetBindings().QueryState(SID_DOC_REPAIR, pItem1);
        CPPUNIT_ASSERT(pItem1);
        CPPUNIT_ASSERT_EQUAL(true, pItem1->GetValue());

        std::unique_ptr<SfxBoolItem> pItem2;
        pView2->GetViewFrame().GetBindings().QueryState(SID_DOC_REPAIR, pItem2);
        CPPUNIT_ASSERT(pItem2);
        CPPUNIT_ASSERT_EQUAL(true, pItem2->GetValue());
    }
}

CPPUNIT_TEST_FIXTURE(SdTiledRenderingTest, testLanguageStatus)
{
    // Load the document.
    createDoc("dummy.odp");
    SfxViewShell* pView1 = SfxViewShell::Current();
    KitHelper::createView();
    SfxViewShell* pView2 = SfxViewShell::Current();
    {
        std::unique_ptr<SfxPoolItem> xItem1;
        std::unique_ptr<SfxPoolItem> xItem2;
        pView1->GetViewFrame().GetBindings().QueryState(SID_LANGUAGE_STATUS, xItem1);
        pView2->GetViewFrame().GetBindings().QueryState(SID_LANGUAGE_STATUS, xItem2);
        auto pStringItem = dynamic_cast<const SfxStringItem*>(xItem1.get());
        CPPUNIT_ASSERT(pStringItem);

        CPPUNIT_ASSERT_EQUAL(u"English (USA);en-US"_ustr, pStringItem->GetValue());

        CPPUNIT_ASSERT(dynamic_cast< const SfxStringItem* >(xItem2.get()));
    }
}

CPPUNIT_TEST_FIXTURE(SdTiledRenderingTest, testLanguageAllText)
{
    // Load the document, which has a single shape, with Hungarian text.
    createDoc("language-all-text.odp");

    // Set the language to English for all text.
    cpo::uno::Sequence<beans::PropertyValue> aArgs = comphelper::InitPropertySequence({
        { u"Language"_ustr, cpo::uno::Any(u"Default_English (USA)"_ustr) },
    });
    dispatchCommand(mxComponent, u".uno:LanguageStatus"_ustr, aArgs);

    // Assert that the shape text language was changed.
    uno::Reference<drawing::XDrawPagesSupplier> xDrawPagesSupplier(mxComponent, uno::UNO_QUERY);
    uno::Reference<drawing::XDrawPage> xPage(xDrawPagesSupplier->getDrawPages()->getDrawPageByIndex(0));
    uno::Reference<text::XTextRange> xShape(xPage->getShapeByIndex(0), uno::UNO_QUERY);
    uno::Reference<beans::XPropertySet> xRun(xShape, uno::UNO_QUERY_THROW);
    lang::Locale aLocale;
    xRun->getPropertyValue(u"CharLocale"_ustr) >>= aLocale;
    // Without the accompanying fix in place, this test would have failed with 'Expected: en;
    // Actual: hu', as the shape text language was not set.
    CPPUNIT_ASSERT_EQUAL(u"en"_ustr, aLocale.Language);
}

CPPUNIT_TEST_FIXTURE(SdTiledRenderingTest, testDefaultView)
{
    // Load the document with notes view.
    SdXImpressDocument* pXImpressDocument = createDoc("notes-view.odp");
    sd::ViewShell* pView = pXImpressDocument->GetDocShell()->GetViewShell();
    {
        std::unique_ptr<SfxBoolItem> pImpressView;
        std::unique_ptr<SfxBoolItem> pNotesView;
        pView->GetViewFrame()->GetBindings().QueryState(SID_NORMAL_MULTI_PANE_GUI, pImpressView);
        pView->GetViewFrame()->GetBindings().QueryState(SID_NOTES_MODE, pNotesView);
        CPPUNIT_ASSERT(pImpressView);
        CPPUNIT_ASSERT(pNotesView);
        CPPUNIT_ASSERT_EQUAL(true, pImpressView->GetValue());
        CPPUNIT_ASSERT_EQUAL(false, pNotesView->GetValue());
    }
}

CPPUNIT_TEST_FIXTURE(SdTiledRenderingTest, testIMESupport)
{
    // Load the document with notes view.
    SdXImpressDocument* pXImpressDocument = createDoc("dummy.odp");
    VclPtr<vcl::Window> pDocWindow = pXImpressDocument->getDocWindow();
    sd::ViewShell* pViewShell = pXImpressDocument->GetDocShell()->GetViewShell();
    SdrObject* pObject = pViewShell->GetActualPage()->GetObj(0);
    SdrTextObj* pTextObj = static_cast<SdrTextObj*>(pObject);
    SdrView* pView = pViewShell->GetView();
    pView->MarkObj(pTextObj, pView->GetSdrPageView());
    SfxStringItem aInputString(SID_ATTR_CHAR, u"x"_ustr);
    pViewShell->GetViewFrame()->GetDispatcher()->ExecuteList(SID_ATTR_CHAR,
                                                             SfxCallMode::SYNCHRON, { &aInputString });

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

    // the cursor should be at position 3rd
    EditView& rEditView = pView->GetTextEditOutlinerView()->GetEditView();
    CPPUNIT_ASSERT_EQUAL(static_cast<sal_Int32>(3), rEditView.GetSelection().start.nIndex);

    ESelection aWordSelection(0, 0, 0, 3); // start para, start char, end para, end char.
    rEditView.SetSelection(aWordSelection);
    // content contains only the last IME composition, not all
    CPPUNIT_ASSERT_EQUAL(OUString("x" + aInputs[aInputs.size() - 1]), rEditView.GetSelected());
}

CPPUNIT_TEST_FIXTURE(SdTiledRenderingTest, testTdf115783)
{
    // Load the document.
    SdXImpressDocument* pXImpressDocument = createDoc("tdf115783.fodp");
    sd::ViewShell* pViewShell = pXImpressDocument->GetDocShell()->GetViewShell();
    SdPage* pActualPage = pViewShell->GetActualPage();
    SdrObject* pObject = pActualPage->GetObj(0);
    auto pTableObject = dynamic_cast<sdr::table::SdrTableObj*>(pObject);
    CPPUNIT_ASSERT(pTableObject);
    SdrView* pView = pViewShell->GetView();
    pView->MarkObj(pTableObject, pView->GetSdrPageView());

    // Create a cell selection and set font height.
    // Go to the end of the B1 cell.
    pXImpressDocument->postKeyEvent(COKitKeyEventType::DOWN, 0, KEY_LEFT);
    pXImpressDocument->postKeyEvent(COKitKeyEventType::UP, 0, KEY_LEFT);
    // Create a B1->C1 cell selection.
    const int nShiftRight = KEY_SHIFT + KEY_RIGHT;
    pXImpressDocument->postKeyEvent(COKitKeyEventType::DOWN, 0, nShiftRight);
    pXImpressDocument->postKeyEvent(COKitKeyEventType::UP, 0, nShiftRight);
    cpo::uno::Sequence<beans::PropertyValue> aArgs = comphelper::InitPropertySequence({
        { u"FontHeight.Height"_ustr, cpo::uno::Any(static_cast<float>(12)) },
    });
    dispatchCommand(mxComponent, u".uno:FontHeight"_ustr, aArgs);

    // Create a text selection on the B1 cell.
    pTableObject->setActiveCell(sdr::table::CellPos(1, 0));
    pView->SdrBeginTextEdit(pTableObject);
    EditView& rEditView = pView->GetTextEditOutlinerView()->GetEditView();
    // Start para, start char, end para, end char.
    rEditView.SetSelection(ESelection(0, 0, 0, 5));
    CPPUNIT_ASSERT_EQUAL(u"hello"_ustr, rEditView.GetSelected());

    // Copy selection, paste at the start of the cell.
    aArgs = {};
    dispatchCommand(mxComponent, u".uno:Copy"_ustr, aArgs);
    rEditView.SetSelection(ESelection(0, 0, 0, 0));
    aArgs = {};
    dispatchCommand(mxComponent, u".uno:Paste"_ustr, aArgs);
    pView->SdrEndTextEdit();

    // And now verify that the cell has the correct font size.
    uno::Reference<table::XCellRange> xTable = pTableObject->getTable();
    CPPUNIT_ASSERT(xTable.is());
    uno::Reference<text::XTextRange> xCell(xTable->getCellByPosition(1, 0), uno::UNO_QUERY);
    CPPUNIT_ASSERT(xCell.is());
    uno::Reference<container::XEnumerationAccess> xText(xCell->getText(), uno::UNO_QUERY);
    CPPUNIT_ASSERT(xText.is());
    uno::Reference<container::XEnumerationAccess> xParagraph(
        xText->createEnumeration()->nextElement(), uno::UNO_QUERY);
    CPPUNIT_ASSERT(xParagraph.is());
    uno::Reference<text::XTextRange> xPortion(xParagraph->createEnumeration()->nextElement(),
                                              uno::UNO_QUERY);
    CPPUNIT_ASSERT(xPortion.is());
    // This failed, it was only "hello" as the paragraph had 2 portions: a
    // "hello" with 12pt size and a "hello" with 18pt.
    CPPUNIT_ASSERT_EQUAL(u"hellohello"_ustr, xPortion->getString());
    uno::Reference<beans::XPropertySet> xPropertySet(xPortion, uno::UNO_QUERY);
    int nHeight = xPropertySet->getPropertyValue(u"CharHeight"_ustr).get<float>();
    // Make sure that the single font size for the cell is the expected one.
    CPPUNIT_ASSERT_EQUAL(12, nHeight);
}

CPPUNIT_TEST_FIXTURE(SdTiledRenderingTest, testPasteTextOnSlide)
{
    // Load the document.
    SdXImpressDocument* pXImpressDocument = createDoc("paste_text_onslide.odp");
    CPPUNIT_ASSERT(pXImpressDocument);

    // select second text object
    pXImpressDocument->postKeyEvent(COKitKeyEventType::DOWN, 0, awt::Key::TAB);
    pXImpressDocument->postKeyEvent(COKitKeyEventType::UP, 0, awt::Key::TAB);
    pXImpressDocument->postKeyEvent(COKitKeyEventType::DOWN, 0, awt::Key::TAB);
    pXImpressDocument->postKeyEvent(COKitKeyEventType::UP, 0, awt::Key::TAB);
    Scheduler::ProcessEventsToIdle();

    // step into text editing
    pXImpressDocument->postKeyEvent(COKitKeyEventType::DOWN, '1', 0);
    pXImpressDocument->postKeyEvent(COKitKeyEventType::UP, '1', 0);
    Scheduler::ProcessEventsToIdle();

    // select full text
    pXImpressDocument->postKeyEvent(COKitKeyEventType::DOWN, 0, KEY_LEFT | KEY_SHIFT);
    pXImpressDocument->postKeyEvent(COKitKeyEventType::UP, 0, KEY_LEFT | KEY_SHIFT);
    pXImpressDocument->postKeyEvent(COKitKeyEventType::DOWN, 0, KEY_LEFT | KEY_SHIFT);
    pXImpressDocument->postKeyEvent(COKitKeyEventType::UP, 0, KEY_LEFT | KEY_SHIFT);
    pXImpressDocument->postKeyEvent(COKitKeyEventType::DOWN, 0, KEY_LEFT | KEY_SHIFT);
    pXImpressDocument->postKeyEvent(COKitKeyEventType::UP, 0, KEY_LEFT | KEY_SHIFT);
    pXImpressDocument->postKeyEvent(COKitKeyEventType::DOWN, 0, KEY_LEFT | KEY_SHIFT);
    pXImpressDocument->postKeyEvent(COKitKeyEventType::UP, 0, KEY_LEFT | KEY_SHIFT);
    pXImpressDocument->postKeyEvent(COKitKeyEventType::DOWN, 0, KEY_LEFT | KEY_SHIFT);
    pXImpressDocument->postKeyEvent(COKitKeyEventType::UP, 0, KEY_LEFT | KEY_SHIFT);
    pXImpressDocument->postKeyEvent(COKitKeyEventType::DOWN, 0, KEY_LEFT | KEY_SHIFT);
    pXImpressDocument->postKeyEvent(COKitKeyEventType::UP, 0, KEY_LEFT | KEY_SHIFT);
    Scheduler::ProcessEventsToIdle();

    // Copy some text
    dispatchCommand(mxComponent, u".uno:Copy"_ustr, cpo::uno::Sequence<beans::PropertyValue>());

    pXImpressDocument->postKeyEvent(COKitKeyEventType::DOWN, 0, awt::Key::ESCAPE);
    pXImpressDocument->postKeyEvent(COKitKeyEventType::UP, 0, awt::Key::ESCAPE);
    Scheduler::ProcessEventsToIdle();

    // Paste onto the slide
    dispatchCommand(mxComponent, u".uno:Paste"_ustr, cpo::uno::Sequence<beans::PropertyValue>());

    pXImpressDocument->postKeyEvent(COKitKeyEventType::DOWN, 0, awt::Key::ESCAPE);
    pXImpressDocument->postKeyEvent(COKitKeyEventType::UP, 0, awt::Key::ESCAPE);
    Scheduler::ProcessEventsToIdle();

    // Check the position of the newly added text shape, created for pasted text
    SdPage* pActualPage = pXImpressDocument->GetDocShell()->GetViewShell()->GetActualPage();
    CPPUNIT_ASSERT_EQUAL(static_cast<size_t>(3), pActualPage->GetObjCount());
    SdrObject* pObject = pActualPage->GetObj(2);
    CPPUNIT_ASSERT(pObject);
    SdrTextObj* pTextObj = DynCastSdrTextObj(pObject);
    CPPUNIT_ASSERT(pTextObj);
    CPPUNIT_ASSERT_EQUAL(SdrObjKind::Text, pTextObj->GetObjIdentifier());
    const Point aPos = pTextObj->GetLastBoundRect().TopLeft();
    CPPUNIT_ASSERT_EQUAL(static_cast<tools::Long>(0), aPos.getX());
    CPPUNIT_ASSERT_EQUAL(static_cast<tools::Long>(0), aPos.getY());
}

CPPUNIT_TEST_FIXTURE(SdTiledRenderingTest, testTdf115873)
{
    // Initialize the navigator.
    SdXImpressDocument* pXImpressDocument = createDoc("tdf115873.fodp");
    SfxViewShell* pViewShell = SfxViewShell::Current();
    CPPUNIT_ASSERT(pViewShell);
    SfxBindings& rBindings = pViewShell->GetViewFrame().GetBindings();
    auto xNavigator = std::make_unique<SdNavigatorWin>(nullptr, &rBindings, nullptr);
    xNavigator->InitTreeLB(pXImpressDocument->GetDoc());
    SdPageObjsTLV& rObjects = xNavigator->GetObjects();
    rObjects.SelectEntry(u"Slide 1");
    rObjects.Select();
    sd::ViewShell* pSdViewShell = pXImpressDocument->GetDocShell()->GetViewShell();
    SdrView* pSdrView = pSdViewShell->GetView();
    pSdrView->UnmarkAllObj(pSdrView->GetSdrPageView());

    // Make sure that no shapes are selected.
    const SdrMarkList& rMarkList = pSdrView->GetMarkedObjectList();
    Scheduler::ProcessEventsToIdle();
    CPPUNIT_ASSERT_EQUAL(static_cast<size_t>(0), rMarkList.GetMarkCount());

    // Single-click with the mouse.
    MouseEvent aMouseEvent(Point(0, 0), /*nClicks=*/1, MouseEventModifiers::NONE, MOUSE_LEFT);
    rObjects.MousePressHdl(aMouseEvent);
    rObjects.SelectEntry(u"Rectangle");
    rObjects.Select();
    rObjects.MouseReleaseHdl(aMouseEvent);
    Scheduler::ProcessEventsToIdle();
    // This failed, single-click did not result in a shape selection (only
    // double-click did).
    CPPUNIT_ASSERT_EQUAL(static_cast<size_t>(1), rMarkList.GetMarkCount());
}

CPPUNIT_TEST_FIXTURE(SdTiledRenderingTest, testTdf115873Group)
{
    // Initialize the navigator.
    SdXImpressDocument* pXImpressDocument = createDoc("tdf115873-group.fodp");
    SfxViewShell* pViewShell = SfxViewShell::Current();
    CPPUNIT_ASSERT(pViewShell);
    SfxBindings& rBindings = pViewShell->GetViewFrame().GetBindings();
    auto xNavigator = std::make_unique<SdNavigatorWin>(nullptr, &rBindings, nullptr);
    xNavigator->InitTreeLB(pXImpressDocument->GetDoc());
    SdPageObjsTLV& rObjects = xNavigator->GetObjects();
    // This failed, Fill() and IsEqualToDoc() were out of sync for group
    // shapes.
    CPPUNIT_ASSERT(rObjects.IsEqualToDoc(pXImpressDocument->GetDoc()));
}

CPPUNIT_TEST_FIXTURE(SdTiledRenderingTest, testCutSelectionChange)
{
    // Load the document.
    SdXImpressDocument* pXImpressDocument = createDoc("cut_selection_change.odp");
    CPPUNIT_ASSERT(pXImpressDocument);

    sd::ViewShell* pViewShell = pXImpressDocument->GetDocShell()->GetViewShell();
    setupCOKitViewCallback(pViewShell->GetViewShellBase());
    Scheduler::ProcessEventsToIdle();

    // Select first text object
    pXImpressDocument->postKeyEvent(COKitKeyEventType::DOWN, 0, awt::Key::TAB);
    pXImpressDocument->postKeyEvent(COKitKeyEventType::UP, 0, awt::Key::TAB);
    Scheduler::ProcessEventsToIdle();

    // step into text editing
    pXImpressDocument->postKeyEvent(COKitKeyEventType::DOWN, '1', 0);
    pXImpressDocument->postKeyEvent(COKitKeyEventType::UP, '1', 0);
    Scheduler::ProcessEventsToIdle();

    // select some text
    pXImpressDocument->postKeyEvent(COKitKeyEventType::DOWN, 0, KEY_LEFT | KEY_SHIFT);
    pXImpressDocument->postKeyEvent(COKitKeyEventType::UP, 0, KEY_LEFT | KEY_SHIFT);
    pXImpressDocument->postKeyEvent(COKitKeyEventType::DOWN, 0, KEY_LEFT | KEY_SHIFT);
    pXImpressDocument->postKeyEvent(COKitKeyEventType::UP, 0, KEY_LEFT | KEY_SHIFT);
    Scheduler::ProcessEventsToIdle();

    // Check that we have a selection before cutting
    CPPUNIT_ASSERT_EQUAL(static_cast<std::size_t>(1), m_aSelection.size());

    // Cut the selected text
    dispatchCommand(mxComponent, u".uno:Cut"_ustr, cpo::uno::Sequence<beans::PropertyValue>());

    // Selection is removed
    CPPUNIT_ASSERT_EQUAL(static_cast<std::size_t>(0), m_aSelection.size());
}

CPPUNIT_TEST_FIXTURE(SdTiledRenderingTest, testGetViewRenderState)
{
    // Add a pair of schemes, last added is the default
    svtools::EditableColorConfig aColorConfig;
    aColorConfig.AddScheme(u"Dark"_ustr);
    aColorConfig.AddScheme(u"Light"_ustr);

    SdXImpressDocument* pXImpressDocument = createDoc("dummy.odp");
    int nFirstViewId = KitHelper::getCurrentView();
    SdTestViewCallback aView1;
    CPPUNIT_ASSERT_EQUAL("S;Default"_ostr, pXImpressDocument->getViewRenderState());
    // Create a second view
    KitHelper::createView();
    SdTestViewCallback aView2;
    CPPUNIT_ASSERT_EQUAL("S;Default"_ostr, pXImpressDocument->getViewRenderState());
    // Set to dark scheme
    {
        cpo::uno::Sequence<beans::PropertyValue> aPropertyValues = comphelper::InitPropertySequence(
            {
                { u"NewTheme"_ustr, cpo::uno::Any(u"Dark"_ustr) },
            }
        );
        dispatchCommand(mxComponent, u".uno:ChangeTheme"_ustr, aPropertyValues);
    }
    CPPUNIT_ASSERT_EQUAL("S;Dark"_ostr, pXImpressDocument->getViewRenderState());
    // Switch back to the first view, and check that the options string is the same
    KitHelper::setView(nFirstViewId);
    CPPUNIT_ASSERT_EQUAL("S;Default"_ostr, pXImpressDocument->getViewRenderState());
}

// Helper function to send a theme command with a named theme to the current view
static void dispatchThemeCommand(const cpo::uno::Reference<css::lang::XComponent>& xComponent,
                                 const OUString& rCommand, const OUString& rThemeName)
{
    cpo::uno::Sequence<beans::PropertyValue> aPropertyValues = comphelper::InitPropertySequence(
        {
            { u"NewTheme"_ustr, cpo::uno::Any(rThemeName) },
        }
    );
    unotest::MacrosTest::dispatchCommand(xComponent, rCommand, aPropertyValues);
}

// Whether the view render state carries the letter that stands for a dark document background.
// The letters of the states that are on come before the semicolon; the name of the color scheme
// follows it and can hold a D of its own.
static bool hasDarkBackgroundLetter(std::string_view aViewRenderState)
{
    const std::string_view aStateLetters = aViewRenderState.substr(0, aViewRenderState.find(';'));
    return aStateLetters.find('D') != std::string_view::npos;
}

// The letter that stands for a dark document background marks the view whose background is dark.
// Two views with different backgrounds get different states, which is what keeps their tiles apart.
CPPUNIT_TEST_FIXTURE(SdTiledRenderingTest, testViewRenderStateMarksTheDarkView)
{
    SdXImpressDocument* pXImpressDocument = createDoc("dummy.odp");
    const int nFirstViewId = KitHelper::getCurrentView();
    SdTestViewCallback aView1;

    // The color configuration belongs to the process and every test in this file shares it, so put
    // the document background back on the way out, whatever the assertions below do.
    svtools::EditableColorConfig aColorConfig;
    const Color aDocColorBefore = aColorConfig.GetColorValue(svtools::DOCCOLOR).nColor;
    comphelper::ScopeGuard aRestoreDocColor(
        [aDocColorBefore]
        {
            svtools::EditableColorConfig aRestore;
            svtools::ColorConfigValue aValue;
            aValue.nColor = aDocColorBefore;
            aRestore.SetColorValue(svtools::DOCCOLOR, aValue);
        });

    // Start from a light background, whatever the tests before this one left behind.
    dispatchThemeCommand(mxComponent, u".uno:InvertBackground"_ustr, u"Light"_ustr);
    CPPUNIT_ASSERT(!hasDarkBackgroundLetter(pXImpressDocument->getViewRenderState()));

    // This view inverts its document background on its own.
    dispatchThemeCommand(mxComponent, u".uno:InvertBackground"_ustr, u"Dark"_ustr);
    CPPUNIT_ASSERT(hasDarkBackgroundLetter(pXImpressDocument->getViewRenderState()));

    // A second view goes back to a light background, which puts the light color back into the
    // color configuration of the process as well.
    KitHelper::createView();
    SdTestViewCallback aView2;
    dispatchThemeCommand(mxComponent, u".uno:InvertBackground"_ustr, u"Light"_ustr);
    CPPUNIT_ASSERT(!hasDarkBackgroundLetter(pXImpressDocument->getViewRenderState()));

    // Without the fix the letter followed the appearance mode of the process, which is one setting
    // for every view, so it was the light view that carried it and the dark one that did not.
    KitHelper::setView(nFirstViewId);
    CPPUNIT_ASSERT(hasDarkBackgroundLetter(pXImpressDocument->getViewRenderState()));
}

// The vector primitives of a page, as the document answers a request for them.
static OString vectorPrimitivesOf(SdXImpressDocument* pXImpressDocument, const SdPage* pPage)
{
    const OString aCommand = ".uno:VectorPrimitives?partid=" + pPage->GetGuid().getString();
    tools::JsonWriter aJsonWriter;
    pXImpressDocument->getCommandValues(aJsonWriter, KitParsedCommand::parse(
                                                         aCommand));
    return aJsonWriter.finishAndGetAsOString();
}

// One payload serves every view, so it reads the same from each of them. Whether a graphic on the
// document background is inverted is for the view that paints.
CPPUNIT_TEST_FIXTURE(SdTiledRenderingTest, testVectorPrimitivesAreTheSameForEveryView)
{
    SdXImpressDocument* pXImpressDocument = createDoc("dummy.odp");
    SdTestViewCallback aView1;

    svtools::EditableColorConfig aColorConfig;
    const Color aDocColorBefore = aColorConfig.GetColorValue(svtools::DOCCOLOR).nColor;
    comphelper::ScopeGuard aRestoreDocColor(
        [aDocColorBefore]
        {
            svtools::EditableColorConfig aRestore;
            svtools::ColorConfigValue aValue;
            aValue.nColor = aDocColorBefore;
            aRestore.SetColorValue(svtools::DOCCOLOR, aValue);
        });

    // A slide without a fill, its own or the master's, shows the document background.
    SdDrawDocument* pDocument = pXImpressDocument->GetDoc();
    SdPage* pSlide = pDocument->GetSdPage(0, PageKind::Standard);
    pSlide->getSdrPageProperties().PutItem(XFillStyleItem(drawing::FillStyle_NONE));
    pSlide->TRG_GetMasterPage().getSdrPageProperties().PutItem(
        XFillStyleItem(drawing::FillStyle_NONE));
    Bitmap aBitmap(Size(4, 4), vcl::PixelFormat::N24_BPP);
    aBitmap.Erase(COL_LIGHTBLUE);
    rtl::Reference<SdrGrafObj> pGraphic = new SdrGrafObj(
        *pDocument, Graphic(aBitmap), ::tools::Rectangle(Point(1000, 1000), Size(3000, 3000)));
    pSlide->InsertObject(pGraphic.get());

    dispatchThemeCommand(mxComponent, u".uno:InvertBackground"_ustr, u"Dark"_ustr);
    const OString aFromDarkView = vectorPrimitivesOf(pXImpressDocument, pSlide);

    KitHelper::createView();
    SdTestViewCallback aView2;
    dispatchThemeCommand(mxComponent, u".uno:InvertBackground"_ustr, u"Light"_ustr);
    const OString aFromLightView = vectorPrimitivesOf(pXImpressDocument, pSlide);

    CPPUNIT_ASSERT_EQUAL(aFromDarkView, aFromLightView);
    CPPUNIT_ASSERT_MESSAGE(aFromDarkView.getStr(), aFromDarkView.indexOf("\"invert\"") < 0);
}

// Helper function to paint a tile of the first slide and return it as a bitmap. The painted area
// is smaller than the page, so every pixel of the tile is page and none of it is the area around
// the page.
static Bitmap getTile(SdXImpressDocument* pXImpressDocument)
{
    size_t nCanvasSize = 1024;
    std::vector<unsigned char> aPixmap(nCanvasSize * nCanvasSize * 4, 0);
    ScopedVclPtrInstance<VirtualDevice> pDevice(DeviceFormat::WITHOUT_ALPHA);
    pDevice->SetBackground(Wallpaper(COL_TRANSPARENT));
    pDevice->SetOutputSizePixelScaleOffsetAndKitBuffer(Size(nCanvasSize, nCanvasSize),
            1.0, Point(), aPixmap.data());
    pXImpressDocument->paintTile(*pDevice, nCanvasSize, nCanvasSize, 0, 0, 15360, 7680);
    pDevice->EnableMapMode(false);
    return pDevice->GetBitmap(Point(0, 0), Size(nCanvasSize, nCanvasSize));
}

// Helper function to count the pixels of an area of a tile that are dark
static int countDarkPixels(Bitmap aBitmap, const tools::Rectangle& rArea)
{
    BitmapScopedReadAccess pAccess(aBitmap);
    int nCount = 0;
    for (tools::Long y = rArea.Top(); y <= rArea.Bottom(); ++y)
    {
        for (tools::Long x = rArea.Left(); x <= rArea.Right(); ++x)
        {
            if (Color(pAccess->GetPixel(y, x)).IsDark())
                ++nCount;
        }
    }
    return nCount;
}

// Helper function to count the pixels of a tile that are light, so that text painted in a light
// variant on a dark document background is counted and the background itself is not
static int countLightPixels(Bitmap aBitmap)
{
    const Size aSize = aBitmap.GetSizePixel();
    return aSize.Width() * aSize.Height()
           - countDarkPixels(aBitmap, tools::Rectangle(Point(), aSize));
}

// Helper function to get a tile to a bitmap and check the pixel color
static void assertTilePixelColor(SdXImpressDocument* pXImpressDocument, int nPixelX, int nPixelY, Color aColor)
{
    Bitmap aBitmap = getTile(pXImpressDocument);
    BitmapScopedReadAccess pAccess(aBitmap);
    Color aActualColor(pAccess->GetPixel(nPixelY, nPixelX));
    CPPUNIT_ASSERT_EQUAL(aColor, aActualColor);
}

// Registers a minimal scheme whose document background is the given color, so that
// .uno:ChangeTheme with that scheme name gives that page background. The scheme added last is the
// default one.
static void addScheme(const OUString& rSchemeName, const Color& rColor)
{
    svtools::EditableColorConfig aColorConfig;
    svtools::ColorConfigValue aValue;
    aValue.bIsVisible = true;
    aValue.nColor = rColor;
    aColorConfig.SetColorValue(svtools::DOCCOLOR, aValue);
    aColorConfig.AddScheme(rSchemeName);
}

namespace
{
// Puts the document background color of the color configuration back when it goes out of scope. The
// configuration holds one setting for the whole process, so a page left dark is painted dark
// everywhere later on.
class ScopedDocumentColor
{
    svtools::ColorConfigValue maOldValue;

public:
    ScopedDocumentColor()
        : maOldValue(svtools::EditableColorConfig().GetColorValue(svtools::DOCCOLOR))
    {
    }

    ~ScopedDocumentColor()
    {
        svtools::EditableColorConfig aColorConfig;
        aColorConfig.SetColorValue(svtools::DOCCOLOR, maOldValue);
    }
};
}

// Enters text edit on the shape and returns the automatic font color the paint path resolves
static Color getShapeTextEditAutoColor(SdXImpressDocument* pXImpressDocument, SdrObject* pObject,
                                       SdrView* pView)
{
    pView->SdrBeginTextEdit(pObject);
    CPPUNIT_ASSERT(pView->GetTextEditObject());

    // Render, so the text edit paint path picks the background to resolve the auto color against
    getTile(pXImpressDocument);

    Color aColor(pView->GetTextEditOutliner()->GetEditEngine().GetAutoColor());
    pView->SdrEndTextEdit();
    return aColor;
}

// The automatic font color of a shape being edited has to be resolved against the fill of
// that shape, not against the page background
CPPUNIT_TEST_FIXTURE(SdTiledRenderingTest, testShapeTextEditAutoColorOnDarkPageImpress)
{
    addScheme(u"Dark"_ustr, Color(0x1c, 0x1c, 0x1c));
    SdXImpressDocument* pXImpressDocument = createDoc("dummy.odp");

    // Give the document a dark page background
    cpo::uno::Sequence<beans::PropertyValue> aPropertyValues = comphelper::InitPropertySequence({
        { u"NewTheme"_ustr, cpo::uno::Any(u"Dark"_ustr) },
    });
    dispatchCommand(mxComponent, u".uno:ChangeTheme"_ustr, aPropertyValues);

    sd::ViewShell* pViewShell = pXImpressDocument->GetDocShell()->GetViewShell();
    SdrObject* pObject = pViewShell->GetActualPage()->GetObj(0);
    CPPUNIT_ASSERT(pObject);

    // Fill the shape with white
    pObject->SetMergedItem(XFillStyleItem(drawing::FillStyle_SOLID));
    pObject->SetMergedItem(XFillColorItem(OUString(), COL_WHITE));

    // Without the accompanying fix this was COL_WHITE, i.e. white text on the white shape while
    // the shape was edited, turning dark only once text edit ended
    CPPUNIT_ASSERT_EQUAL(
        COL_BLACK, getShapeTextEditAutoColor(pXImpressDocument, pObject, pViewShell->GetView()));
}

// A shape without a fill has to keep following the page background, so that its text stays
// readable on a dark page
CPPUNIT_TEST_FIXTURE(SdTiledRenderingTest, testShapeTextEditAutoColorUnfilledShapeDraw)
{
    addScheme(u"Dark"_ustr, Color(0x1c, 0x1c, 0x1c));
    SdXImpressDocument* pXImpressDocument = createDoc("TextBoxAndRect.odg");

    // Give the document a dark page background
    cpo::uno::Sequence<beans::PropertyValue> aPropertyValues = comphelper::InitPropertySequence({
        { u"NewTheme"_ustr, cpo::uno::Any(u"Dark"_ustr) },
    });
    dispatchCommand(mxComponent, u".uno:ChangeTheme"_ustr, aPropertyValues);

    sd::ViewShell* pViewShell = pXImpressDocument->GetDocShell()->GetViewShell();
    SdrObject* pObject = pViewShell->GetActualPage()->GetObj(0);
    CPPUNIT_ASSERT(pObject);

    pObject->SetMergedItem(XFillStyleItem(drawing::FillStyle_NONE));

    CPPUNIT_ASSERT_EQUAL(
        COL_WHITE, getShapeTextEditAutoColor(pXImpressDocument, pObject, pViewShell->GetView()));
}

// Leaves the first view on a light theme while a second view switches to a dark one. The color
// configuration of the process belongs to whichever view switched its theme last, so it now
// disagrees with the theme of the first view, which is current again on return.
static void switchSecondViewToDarkTheme(const cpo::uno::Reference<css::lang::XComponent>& xComponent)
{
    const int nFirstViewId = KitHelper::getCurrentView();
    dispatchThemeCommand(xComponent, u".uno:ChangeTheme"_ustr, u"Light"_ustr);
    KitHelper::createView();
    dispatchThemeCommand(xComponent, u".uno:ChangeTheme"_ustr, u"Dark"_ustr);
    KitHelper::setView(nFirstViewId);
}

// A shape fill that is not fully opaque is mixed with the page background of the view being
// painted when the automatic font color is resolved against it, not with the document background
// of the color configuration
CPPUNIT_TEST_FIXTURE(SdTiledRenderingTest, testShapeTextEditAutoColorTranslucentFill)
{
    addScheme(u"Dark"_ustr, Color(0x1c, 0x1c, 0x1c));
    addScheme(u"Light"_ustr, COL_WHITE);
    SdXImpressDocument* pXImpressDocument = createDoc("dummy.odp");
    sd::ViewShell* pViewShell = pXImpressDocument->GetDocShell()->GetViewShell();
    SdrObject* pObject = pViewShell->GetActualPage()->GetObj(0);
    CPPUNIT_ASSERT(pObject);
    switchSecondViewToDarkTheme(mxComponent);

    // Fill the shape with black that mostly lets the white page of this view through
    pObject->SetMergedItem(XFillStyleItem(drawing::FillStyle_SOLID));
    pObject->SetMergedItem(XFillColorItem(OUString(), COL_BLACK));
    pObject->SetMergedItem(XFillTransparenceItem(80));

    // The fill over the white page of this view is light, so the automatic font color is black;
    // without the accompanying fix the fill was mixed with the dark document background of the
    // color configuration, which the second view had put there, and the text of the light first
    // view came out white
    CPPUNIT_ASSERT_EQUAL(
        COL_BLACK, getShapeTextEditAutoColor(pXImpressDocument, pObject, pViewShell->GetView()));
}

// The fill of a table cell that is not fully opaque gets the same treatment while the cell is
// edited: mixed with the page background of the view being painted
CPPUNIT_TEST_FIXTURE(SdTiledRenderingTest, testTableCellTextEditAutoColorTranslucentFill)
{
    addScheme(u"Dark"_ustr, Color(0x1c, 0x1c, 0x1c));
    addScheme(u"Light"_ustr, COL_WHITE);
    SdXImpressDocument* pXImpressDocument = createDoc("table.odp");
    sd::ViewShell* pViewShell = pXImpressDocument->GetDocShell()->GetViewShell();
    SdrObject* pObject = pViewShell->GetActualPage()->GetObj(0);
    auto pTableObject = dynamic_cast<sdr::table::SdrTableObj*>(pObject);
    CPPUNIT_ASSERT(pTableObject);
    switchSecondViewToDarkTheme(mxComponent);

    // Fill the first cell, where text edit will start, with black that mostly lets the white
    // page of this view through
    uno::Reference<table::XCellRange> xCellRange(pTableObject->getTable(), uno::UNO_QUERY_THROW);
    uno::Reference<beans::XPropertySet> xCell(xCellRange->getCellByPosition(0, 0),
                                              uno::UNO_QUERY_THROW);
    xCell->setPropertyValue(u"FillStyle"_ustr, cpo::uno::Any(drawing::FillStyle_SOLID));
    xCell->setPropertyValue(u"FillColor"_ustr, cpo::uno::Any(COL_BLACK));
    xCell->setPropertyValue(u"FillTransparence"_ustr, cpo::uno::Any(sal_Int32(80)));

    // The cell background in this view is light, so the automatic font color is black
    CPPUNIT_ASSERT_EQUAL(
        COL_BLACK, getShapeTextEditAutoColor(pXImpressDocument, pObject, pViewShell->GetView()));
}

// Rendering the text of a table cell from the model resolves the same mix for the render target
CPPUNIT_TEST_FIXTURE(SdTiledRenderingTest, testTableCellAutoColorTranslucentFillRender)
{
    addScheme(u"Dark"_ustr, Color(0x1c, 0x1c, 0x1c));
    addScheme(u"Light"_ustr, COL_WHITE);
    SdXImpressDocument* pXImpressDocument = createDoc("table.odp");
    sd::ViewShell* pViewShell = pXImpressDocument->GetDocShell()->GetViewShell();
    SdrObject* pObject = pViewShell->GetActualPage()->GetObj(0);
    auto pTableObject = dynamic_cast<sdr::table::SdrTableObj*>(pObject);
    CPPUNIT_ASSERT(pTableObject);

    // Put text with an automatic color into the first cell and fill the cell with black that
    // mostly lets the white page of this view through
    uno::Reference<table::XCellRange> xCellRange(pTableObject->getTable(), uno::UNO_QUERY_THROW);
    uno::Reference<beans::XPropertySet> xCell(xCellRange->getCellByPosition(0, 0),
                                              uno::UNO_QUERY_THROW);
    uno::Reference<text::XText> xText(xCell, uno::UNO_QUERY_THROW);
    xText->setString(u"Automatic"_ustr);
    xCell->setPropertyValue(u"FillStyle"_ustr, cpo::uno::Any(drawing::FillStyle_SOLID));
    xCell->setPropertyValue(u"FillColor"_ustr, cpo::uno::Any(COL_BLACK));
    xCell->setPropertyValue(u"FillTransparence"_ustr, cpo::uno::Any(sal_Int32(80)));

    switchSecondViewToDarkTheme(mxComponent);

    // The first cell takes the upper half of the table; its region in the tile, which maps
    // 15360x7680 twips onto 1024x1024 pixels, stepped in a bit so the cell borders stay outside
    const ::tools::Rectangle aRect(pObject->GetLogicRect());
    const ::tools::Long nLeft(o3tl::toTwips(aRect.Left(), o3tl::Length::mm100) * 1024 / 15360 + 8);
    const ::tools::Long nRight(o3tl::toTwips(aRect.Right(), o3tl::Length::mm100) * 1024 / 15360 - 8);
    const ::tools::Long nTop(o3tl::toTwips(aRect.Top(), o3tl::Length::mm100) * 1024 / 7680 + 8);
    const ::tools::Long nBottom(
        o3tl::toTwips(aRect.Top() + aRect.GetHeight() / 2, o3tl::Length::mm100) * 1024 / 7680 - 8);

    Bitmap aBitmap = getTile(pXImpressDocument);
    BitmapScopedReadAccess pAccess(aBitmap);
    bool bDarkText(false);
    for (::tools::Long nY = nTop; nY <= nBottom && !bDarkText; ++nY)
    {
        for (::tools::Long nX = nLeft; nX <= nRight && !bDarkText; ++nX)
            bDarkText = Color(pAccess->GetPixel(nY, nX)).IsDark();
    }

    // The cell background in this light view is light, so the automatic text color has to be
    // dark; without the accompanying fix the mix was made against the dark document background
    // of the color configuration and the text of this view was painted white
    CPPUNIT_ASSERT(bDarkText);
}

// The notes text of a slide sits on the notes page, which has no fill of its own and whose master
// carries none either, so its automatic font color follows the document background of the view
// and not the fill of the master of the slide
CPPUNIT_TEST_FIXTURE(SdTiledRenderingTest, testNotesPageAutoColorWithDarkSlideMaster)
{
    addScheme(u"Light"_ustr, COL_WHITE);
    SdXImpressDocument* pXImpressDocument = createDoc("dummy.odp");
    dispatchThemeCommand(mxComponent, u".uno:ChangeTheme"_ustr, u"Light"_ustr);

    // Show the notes pages
    dispatchCommand(mxComponent, u".uno:NotesMode"_ustr,
                    cpo::uno::Sequence<beans::PropertyValue>());
    Scheduler::ProcessEventsToIdle();
    sd::ViewShell* pViewShell = pXImpressDocument->GetDocShell()->GetViewShell();
    SdPage* pNotesPage = pViewShell->GetActualPage();
    CPPUNIT_ASSERT(pNotesPage);
    CPPUNIT_ASSERT_EQUAL(PageKind::Notes, pNotesPage->GetPageKind());

    // Give the master of the slides a dark fill, as a dark template has
    SdDrawDocument* pDoc = pXImpressDocument->GetDoc();
    SdPage* pSlideMaster = pDoc->GetMasterSdPage(0, PageKind::Standard);
    CPPUNIT_ASSERT(pSlideMaster);
    pSlideMaster->getSdrPageProperties().PutItem(XFillStyleItem(drawing::FillStyle_SOLID));
    pSlideMaster->getSdrPageProperties().PutItem(
        XFillColorItem(OUString(), Color(0x1c, 0x1c, 0x1c)));

    // The notes text is edited on the white notes page, so its automatic color is black; without
    // the accompanying fix the notes page answered with the dark fill of the slide master and
    // the notes text was white on white
    SdrObject* pNotesObject = pNotesPage->GetPresObj(PresObjKind::Notes);
    CPPUNIT_ASSERT(pNotesObject);
    CPPUNIT_ASSERT_EQUAL(COL_BLACK, getShapeTextEditAutoColor(pXImpressDocument, pNotesObject,
                                                              pViewShell->GetView()));
}

// Collects the fill colors of the filled paths and the colors of the text in a PDF page object,
// also inside the form objects it holds
static void collectPdfColors(vcl::pdf::PDFiumPageObject& rObject, std::vector<Color>& rPathColors,
                             std::vector<Color>& rTextColors)
{
    switch (rObject.getType())
    {
        case vcl::pdf::PDFPageObjectType::Path:
        {
            vcl::pdf::PDFFillMode eFillMode;
            bool bStroke = false;
            rObject.getDrawMode(eFillMode, bStroke);
            if (eFillMode != vcl::pdf::PDFFillMode::None)
                rPathColors.push_back(rObject.getFillColor());
            break;
        }
        case vcl::pdf::PDFPageObjectType::Text:
            rTextColors.push_back(rObject.getFillColor());
            break;
        case vcl::pdf::PDFPageObjectType::Form:
            for (int i = 0; i < rObject.getFormObjectCount(); ++i)
                collectPdfColors(*rObject.getFormObject(i), rPathColors, rTextColors);
            break;
        default:
            break;
    }
}

// The notes pages exported to PDF for printing sit on white paper with dark notes text, also
// while the view has a dark color scheme. A notes page has no fill of its own, and the notes text
// here is stretched to fit its frame, which lays it out apart from ordinary text.
CPPUNIT_TEST_FIXTURE(SdTiledRenderingTest, testNotesPagesPdfOnWhiteWithDarkScheme)
{
    // Changing the theme writes the document color of the whole process, so the color that was
    // in place is put back at the end of the test.
    ScopedDocumentColor aScopedDocumentColor;

    addScheme(u"Dark"_ustr, Color(0x1c, 0x1c, 0x1c));
    SdXImpressDocument* pXImpressDocument = createDoc("dummy.odp");
    dispatchThemeCommand(mxComponent, u".uno:ChangeTheme"_ustr, u"Dark"_ustr);

    SdDrawDocument* pDoc = pXImpressDocument->GetDoc();
    SdPage* pNotesPage = pDoc->GetSdPage(0, PageKind::Notes);
    CPPUNIT_ASSERT(pNotesPage);
    auto pNotesObject = dynamic_cast<SdrTextObj*>(pNotesPage->GetPresObj(PresObjKind::Notes));
    CPPUNIT_ASSERT(pNotesObject);
    pNotesObject->SetEmptyPresObj(false);
    pNotesObject->SetText(u"Speaker notes"_ustr);
    // Fit to size applies only to a frame that keeps its width
    pNotesObject->SetMergedItem(makeSdrTextAutoGrowWidthItem(false));
    pNotesObject->SetMergedItem(SdrTextFitToSizeTypeItem(drawing::TextFitToSizeType_PROPORTIONAL));

    cpo::uno::Sequence<beans::PropertyValue> aFilterData(comphelper::InitPropertySequence({
        { u"ExportNotesPages"_ustr, cpo::uno::Any(true) },
        { u"ExportOnlyNotesPages"_ustr, cpo::uno::Any(true) },
    }));
    comphelper::SequenceAsHashMap aMediaDescriptor;
    aMediaDescriptor[u"FilterData"_ustr] <<= aFilterData;
    save(TestFilter::PDF_WRITER, aMediaDescriptor.getAsConstPropertyValueList());

    std::unique_ptr<vcl::pdf::PDFiumDocument> pPdfDocument = parsePDFExport();
    CPPUNIT_ASSERT(pPdfDocument);
    std::unique_ptr<vcl::pdf::PDFiumPage> pPdfPage = pPdfDocument->openPage(/*nIndex=*/0);
    CPPUNIT_ASSERT(pPdfPage);

    std::vector<Color> aPathColors;
    std::vector<Color> aTextColors;
    for (int i = 0; i < pPdfPage->getObjectCount(); ++i)
        collectPdfColors(*pPdfPage->getObject(i), aPathColors, aTextColors);

    // Every filled area on the page is light, so the page sits on white paper
    for (const Color& rColor : aPathColors)
        CPPUNIT_ASSERT_MESSAGE(OString("dark fill " + rColor.AsRGBHexString().toUtf8()).getStr(),
                               !rColor.IsDark());

    // The stretched notes text is dark, so it reads on the white page
    CPPUNIT_ASSERT(!aTextColors.empty());
    for (const Color& rColor : aTextColors)
        CPPUNIT_ASSERT_MESSAGE(OString("light text " + rColor.AsRGBHexString().toUtf8()).getStr(),
                               rColor.IsDark());
}

// A document loaded from a PDF is shown on white paper in a dark scheme, with its text as the
// PDF draws it
CPPUNIT_TEST_FIXTURE(SdTiledRenderingTest, testPdfDocumentOnWhiteWithDarkScheme)
{
    auto pPdfium = vcl::pdf::PDFiumLibrary::get();
    if (!pPdfium)
        return;

    ScopedDocumentColor aScopedDocumentColor;

    addScheme(u"Dark"_ustr, Color(0x1c, 0x1c, 0x1c));
    SdXImpressDocument* pXImpressDocument = createDoc("PDFSearch.pdf");
    dispatchThemeCommand(mxComponent, u".uno:ChangeTheme"_ustr, u"Dark"_ustr);

    // The left margin of the page is white
    assertTilePixelColor(pXImpressDocument, 40, 600, COL_WHITE);

    // The first line of text, "ABC 123 XYZ", is 58 to 98 points down and 187 to 408 points
    // across. A tile pixel is 7.5 twips tall and 15 twips wide. The page border is outside.
    const tools::Rectangle aFirstLine(Point(250, 155), Point(544, 261));
    CPPUNIT_ASSERT(countDarkPixels(getTile(pXImpressDocument), aFirstLine) > 0);
}

// Test that changing the theme in one view doesn't change it in the other view
CPPUNIT_TEST_FIXTURE(SdTiledRenderingTest, testThemeViewSeparation)
{
    Color aDarkColor(0x1c, 0x1c, 0x1c);
    addScheme(u"Dark"_ustr, aDarkColor);
    addScheme(u"Light"_ustr, COL_WHITE);
    SdXImpressDocument* pXImpressDocument = createDoc("dummy.odp");
    int nFirstViewId = KitHelper::getCurrentView();
    SdTestViewCallback aView1;
    // Switch first view to light scheme
    {
        cpo::uno::Sequence<beans::PropertyValue> aPropertyValues = comphelper::InitPropertySequence(
            {
                { u"NewTheme"_ustr, cpo::uno::Any(u"Light"_ustr) },
            }
        );
        dispatchCommand(mxComponent, u".uno:ChangeTheme"_ustr, aPropertyValues);
    }
    // First view is at light scheme
    assertTilePixelColor(pXImpressDocument, 255, 255, COL_WHITE);
    // Create second view
    KitHelper::createView();
    int nSecondViewId = KitHelper::getCurrentView();
    SdTestViewCallback aView2;
    // Set second view to dark scheme
    {
        cpo::uno::Sequence<beans::PropertyValue> aPropertyValues = comphelper::InitPropertySequence(
            {
                { u"NewTheme"_ustr, cpo::uno::Any(u"Dark"_ustr) },
            }
        );
        dispatchCommand(mxComponent, u".uno:ChangeTheme"_ustr, aPropertyValues);
    }
    assertTilePixelColor(pXImpressDocument, 255, 255, aDarkColor);
    // First view still in light scheme
    KitHelper::setView(nFirstViewId);
    assertTilePixelColor(pXImpressDocument, 255, 255, COL_WHITE);
    // Second view still in dark scheme
    KitHelper::setView(nSecondViewId);
    assertTilePixelColor(pXImpressDocument, 255, 255, Color(0x1c, 0x1c, 0x1c));
    // Switch second view back to light scheme
    {
        cpo::uno::Sequence<beans::PropertyValue> aPropertyValues = comphelper::InitPropertySequence(
            {
                { u"NewTheme"_ustr, cpo::uno::Any(u"Light"_ustr) },
            }
        );
        dispatchCommand(mxComponent, u".uno:ChangeTheme"_ustr, aPropertyValues);
    }
    // Now in light scheme
    assertTilePixelColor(pXImpressDocument, 255, 255, COL_WHITE);
}

// Text with a dark color of its own is painted in a light variant when the document background of
// the view is dark, also when the color scheme of the view stays light
CPPUNIT_TEST_FIXTURE(SdTiledRenderingTest, testInvertedBackgroundLightensText)
{
    // Inverting the background writes the document color of the whole process, so the light color
    // that was in place is put back at the end of the test.
    ScopedDocumentColor aScopedDocumentColor;

    // Inverting the background picks the second default document color, so the dark scheme has to
    // carry that same color for the two ways of turning the page dark to agree.
    const Color aDarkColor(0x1c, 0x1c, 0x1c);
    addScheme(u"Dark"_ustr, aDarkColor);
    addScheme(u"Light"_ustr, COL_WHITE);
    SdXImpressDocument* pXImpressDocument = createDoc("dummy.odp");
    SdTestViewCallback aView;
    dispatchThemeCommand(mxComponent, u".uno:ChangeTheme"_ustr, u"Light"_ustr);

    // The document background is inverted on its own, the color scheme of the view stays light.
    dispatchThemeCommand(mxComponent, u".uno:InvertBackground"_ustr, u"Dark"_ustr);
    assertTilePixelColor(pXImpressDocument, 255, 255, aDarkColor);

    // An automatic color is resolved against the background and stays readable on its own, so the
    // text needs a color of its own to show the mapping. The title placeholder is the only object
    // of the first slide, so its text is all there is to paint on top of the page.
    sd::ViewShell* pViewShell = pXImpressDocument->GetDocShell()->GetViewShell();
    SdrTextObj* pTextObj = static_cast<SdrTextObj*>(pViewShell->GetActualPage()->GetObj(0));
    pTextObj->SetText(u"Lorem ipsum dolor sit amet"_ustr);
    pTextObj->SetMergedItem(SvxColorItem(COL_BLACK, EE_CHAR_COLOR));
    Scheduler::ProcessEventsToIdle();
    CPPUNIT_ASSERT_EQUAL(COL_BLACK, pTextObj->GetMergedItem(EE_CHAR_COLOR).GetValue());

    // Without the fix the text kept its own black on the dark page, so the tile had no light pixel
    // at all.
    CPPUNIT_ASSERT(countLightPixels(getTile(pXImpressDocument)) > 0);
}

CPPUNIT_TEST_FIXTURE(SdTiledRenderingTest, testRegenerateDiagram)
{
    // Load the document.
    SdXImpressDocument* pXImpressDocument = createDoc("regenerate-diagram.pptx");
    CPPUNIT_ASSERT(pXImpressDocument);

    SdPage* pActualPage = pXImpressDocument->GetDocShell()->GetViewShell()->GetActualPage();
    CPPUNIT_ASSERT_EQUAL(static_cast<size_t>(4), pActualPage->GetObj(0)->GetSubList()->GetObjCount());

    // For new Diagram functionality entering group using UI is not allowed as long
    // as the group shape is a diagram. Do the same as before done by triggering UI
    // events directly in the model
    // Remove and free top-left entry (Box showing "A")
    // NOTE: DiagramSubObjects are now DeleteProtected and
    // inside RemoveObject IsDeleteProtect is checked, so
    // this intentionally no longer removes that object.
    // To remove it the diagram command to remove it including
    // the correct DiagramModelID of that object is needed, as
    // is done from the DiagramDialog
    pActualPage->GetObj(0)->GetSubList()->RemoveObject(1);

    // select diagram
    pXImpressDocument->postKeyEvent(COKitKeyEventType::DOWN, 0, awt::Key::TAB);
    pXImpressDocument->postKeyEvent(COKitKeyEventType::UP, 0, awt::Key::TAB);
    Scheduler::ProcessEventsToIdle();

    // see note above: four is correct for now
    CPPUNIT_ASSERT_EQUAL(static_cast<size_t>(4), pActualPage->GetObj(0)->GetSubList()->GetObjCount());

    // regenerate diagram
    dispatchCommand(mxComponent, u".uno:RegenerateDiagram"_ustr, cpo::uno::Sequence<beans::PropertyValue>());

    // diagram content (child shape count) should be the same as in the beginning
    // NOTE: This is due to regenerate-diagram.pptx *not* having a drawing.xml
    // and regenerate had to be done already at load time
    CPPUNIT_ASSERT_EQUAL(static_cast<size_t>(4), pActualPage->GetObj(0)->GetSubList()->GetObjCount());
}

CPPUNIT_TEST_FIXTURE(SdTiledRenderingTest, testInsertDeletePageInvalidation)
{
    // Load a document where no slide shows a page-number or page-count field.
    SdXImpressDocument* pXImpressDocument = createDoc("dummy.odp");
    SdTestViewCallback aView1;
    CPPUNIT_ASSERT_EQUAL(8, pXImpressDocument->getParts());

    // Insert a slide: tiles are keyed by each page's stable unique id, so the other slides
    // keep their tiles and no rectangle repaints. The view still fully invalidates the part
    // it switches to, so only the rectangle invalidations are counted here.
    aView1.m_aInvalidations.clear();
    dispatchCommand(mxComponent, u".uno:InsertPage"_ustr, cpo::uno::Sequence<beans::PropertyValue>());
    CPPUNIT_ASSERT_EQUAL(9, pXImpressDocument->getParts());
    CPPUNIT_ASSERT_EQUAL(size_t(0), aView1.m_aInvalidations.size());

    // Delete the slide again: the surviving slides keep their tiles the same way.
    aView1.m_aInvalidations.clear();
    dispatchCommand(mxComponent, u".uno:DeletePage"_ustr, cpo::uno::Sequence<beans::PropertyValue>());
    CPPUNIT_ASSERT_EQUAL(8, pXImpressDocument->getParts());
    CPPUNIT_ASSERT_EQUAL(size_t(0), aView1.m_aInvalidations.size());
}

CPPUNIT_TEST_FIXTURE(SdTiledRenderingTest, testInsertDeletePageFieldInvalidation)
{
    // A slide showing a page-number field renders a different number when a slide before it is
    // inserted or removed, so exactly that field's rectangle repaints.
    SdXImpressDocument* pXImpressDocument = createDoc("dummy.odp");
    SdDrawDocument* pDoc = pXImpressDocument->GetDocShell()->GetDoc();

    // Show the page number in a text box on the fifth slide.
    SdPage* pFieldPage = pDoc->GetSdPage(4, PageKind::Standard);
    rtl::Reference<SdrRectObj> pFieldObject
        = new SdrRectObj(*pDoc, ::tools::Rectangle(1000, 1000, 6000, 3000));
    pFieldPage->InsertObject(pFieldObject.get());
    SdrOutliner& rOutliner = pDoc->GetDrawOutliner();
    rOutliner.Clear();
    rOutliner.QuickInsertField(SvxFieldItem(SvxPageField(), EE_FEATURE_FIELD), ESelection());
    pFieldObject->SetOutlinerParaObject(rOutliner.CreateParaObject());
    const ::tools::Rectangle aFieldRectangle = o3tl::convert(
        pFieldObject->GetCurrentBoundRect(), o3tl::Length::mm100, o3tl::Length::twip);

    SdTestViewCallback aView;

    // Insert a slide before it, after the current first slide: only the field repaints.
    dispatchCommand(mxComponent, u".uno:InsertPage"_ustr, cpo::uno::Sequence<beans::PropertyValue>());
    CPPUNIT_ASSERT_EQUAL(size_t(1), aView.m_aInvalidations.size());
    CPPUNIT_ASSERT_EQUAL(aFieldRectangle, aView.m_aInvalidations[0]);

    // Delete the inserted slide: the field renders its old number again, so it repaints.
    aView.m_aInvalidations.clear();
    dispatchCommand(mxComponent, u".uno:DeletePage"_ustr, cpo::uno::Sequence<beans::PropertyValue>());
    CPPUNIT_ASSERT_EQUAL(size_t(1), aView.m_aInvalidations.size());
    CPPUNIT_ASSERT_EQUAL(aFieldRectangle, aView.m_aInvalidations[0]);

    // Insert a slide after the last one: the field's number does not change, so its slide
    // keeps its tiles and no rectangle repaints.
    pXImpressDocument->setPart(7);
    aView.m_aInvalidations.clear();
    dispatchCommand(mxComponent, u".uno:InsertPage"_ustr, cpo::uno::Sequence<beans::PropertyValue>());
    CPPUNIT_ASSERT_EQUAL(size_t(0), aView.m_aInvalidations.size());
}

CPPUNIT_TEST_FIXTURE(SdTiledRenderingTest, testSpellOnlineRenderParameter)
{
    // Load the document.
    SdXImpressDocument* pXImpressDocument = createDoc("dummy.odp");
    bool bSet = pXImpressDocument->GetDoc()->GetOnlineSpell();

    cpo::uno::Sequence<beans::PropertyValue> aPropertyValues =
    {
        comphelper::InitPropertySequence({ { u".uno:SpellOnline"_ustr, cpo::uno::Any(!bSet) } }),
    };
    pXImpressDocument->initializeForTiledRendering(aPropertyValues);
    CPPUNIT_ASSERT_EQUAL(!bSet, pXImpressDocument->GetDoc()->GetOnlineSpell());
}

CPPUNIT_TEST_FIXTURE(SdTiledRenderingTest, testSpellCheckingNotRestartedByOtherViews)
{
    // Background spell checking goes over the document once. Another user joining with spell
    // checking on, as it is already, and switching between the views leave that pass finished.
    SdXImpressDocument* pXImpressDocument = createDoc("dummy.odp");
    SdDrawDocument* pDoc = pXImpressDocument->GetDoc();
    auto aSpellOnline = [](bool bOn) {
        return comphelper::InitPropertySequence(
            { { u".uno:SpellOnline"_ustr, cpo::uno::Any(bOn) } });
    };

    // Switching spell checking on starts a pass, and the pass finishes.
    pXImpressDocument->initializeForTiledRendering(aSpellOnline(false));
    pXImpressDocument->initializeForTiledRendering(aSpellOnline(true));
    CPPUNIT_ASSERT(pDoc->IsOnlineSpellingRunning());
    Scheduler::ProcessEventsToIdle();
    CPPUNIT_ASSERT(!pDoc->IsOnlineSpellingRunning());

    int nView0 = KitHelper::getCurrentView();
    KitHelper::createView();
    pXImpressDocument->initializeForTiledRendering(aSpellOnline(true));
    CPPUNIT_ASSERT(!pDoc->IsOnlineSpellingRunning());

    KitHelper::setView(nView0);
    CPPUNIT_ASSERT(!pDoc->IsOnlineSpellingRunning());
}

CPPUNIT_TEST_FIXTURE(SdTiledRenderingTest, testSlideDuplicateUndo)
{
    // Create two views.
    SdXImpressDocument* pXImpressDocument = createDoc("duplicate-undo.odp");
    int nView0 = KitHelper::getCurrentView();
    KitHelper::createView();
    pXImpressDocument->initializeForTiledRendering({});
    int nView1 = KitHelper::getCurrentView();
    KitHelper::setView(nView0);

    // Switch to the 3rd slide on view 0, and start text editing.
    {
        pXImpressDocument->setPart(2);
        sd::ViewShell* pViewShell0 = pXImpressDocument->GetDocShell()->GetViewShell();
        SdrView* pView = pViewShell0->GetView();
        SdPage* pActualPage = pViewShell0->GetActualPage();
        SdrObject* pObject = pActualPage->GetObj(1);
        SdrTextObj* pTextObj = static_cast<SdrTextObj*>(pObject);
        pView->MarkObj(pTextObj, pView->GetSdrPageView());
        SfxStringItem aInputString(SID_ATTR_CHAR, u"x"_ustr);
        pViewShell0->GetViewFrame()->GetDispatcher()->ExecuteList(SID_ATTR_CHAR,
                SfxCallMode::SYNCHRON, { &aInputString });
        CPPUNIT_ASSERT(pView->IsTextEdit());
        CPPUNIT_ASSERT(pView->GetTextEditPageView());
    }

    // Duplicate the first slide on view 1 and undo it.
    KitHelper::setView(nView1);
    dispatchCommand(mxComponent, u".uno:DuplicatePage"_ustr, {});
    pXImpressDocument->setPart(0, /*bAllowChangeFocus=*/false);
    pXImpressDocument->setPart(1, /*bAllowChangeFocus=*/false);
    KitHelper::setView(nView0);
    pXImpressDocument->setPart(0, /*bAllowChangeFocus=*/false);
    pXImpressDocument->setPart(3, /*bAllowChangeFocus=*/false);
    KitHelper::setView(nView1);
    pXImpressDocument->getUndoManager()->undo();
    // Without the accompanying fix in place, this would have tried to access the outdated page view
    // pointer, potentially leading to a crash.
    pXImpressDocument->setPart(2, /*bAllowChangeFocus=*/false);

    // The duplicate shifted the edited object's page from part 2 to part 3, so the
    // earlier setPart(3) brought view 0 back onto that page. Its text-edit page view
    // must therefore point at the live page view, never at a deleted one.
    KitHelper::setView(nView0);
    sd::ViewShell* pViewShell0 = pXImpressDocument->GetDocShell()->GetViewShell();
    SdrView* pView0 = pViewShell0->GetView();
    CPPUNIT_ASSERT(pView0->IsTextEdit());
    CPPUNIT_ASSERT_EQUAL(pView0->GetSdrPageView(), pView0->GetTextEditPageView());
}

namespace
{

void lcl_extractHandleParameters(std::string_view selection, sal_uInt32& id, sal_uInt32& x, sal_uInt32& y)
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

    CPPUNIT_ASSERT(aTree.get_child("OrdNum").get_value<int>() >= 0);
    CPPUNIT_ASSERT(aTree.get_child("ObjectRectangles").size() >= 1);
    CPPUNIT_ASSERT(!aTree.get_child("typeString").get_value<std::string>().empty());
}

}

CPPUNIT_TEST_FIXTURE(SdTiledRenderingTest, testMoveShapeHandle)
{
    SdXImpressDocument* pXImpressDocument = createDoc("shape.odp");
    SdTestViewCallback aView1;
    sd::ViewShell* pViewShell = pXImpressDocument->GetDocShell()->GetViewShell();
    SdPage* pPage = pViewShell->GetActualPage();
    SdrObject* pObject = pPage->GetObj(0);
    SdrView* pView = pViewShell->GetView();
    pView->MarkObj(pObject, pView->GetSdrPageView());
    Scheduler::ProcessEventsToIdle();

    CPPUNIT_ASSERT(!aView1.m_ShapeSelection.isEmpty());
    {
        sal_uInt32 id, x, y;
        lcl_extractHandleParameters(aView1.m_ShapeSelection, id, x ,y);
        sal_uInt32 oldX = x;
        sal_uInt32 oldY = y;
        cpo::uno::Sequence<beans::PropertyValue> aPropertyValues(comphelper::InitPropertySequence(
        {
            {u"HandleNum"_ustr, cpo::uno::Any(id)},
            {u"NewPosX"_ustr, cpo::uno::Any(x+1)},
            {u"NewPosY"_ustr, cpo::uno::Any(y+1)}
        }));
        dispatchCommand(mxComponent, u".uno:MoveShapeHandle"_ustr, aPropertyValues);
        CPPUNIT_ASSERT(!aView1.m_ShapeSelection.isEmpty());
        lcl_extractHandleParameters(aView1.m_ShapeSelection, id, x ,y);
        CPPUNIT_ASSERT_EQUAL(x-1, oldX);
        CPPUNIT_ASSERT_EQUAL(y-1, oldY);
    }
}

namespace
{

// Collects every handle the selection message carries, flattening the kind groups.
std::vector<boost::property_tree::ptree> lcl_extractHandles(std::string_view selection)
{
    OString aExtraInfo(selection.substr(selection.find("{")));
    std::stringstream aStream((std::string(aExtraInfo)));
    boost::property_tree::ptree aTree;
    boost::property_tree::read_json(aStream, aTree);

    std::vector<boost::property_tree::ptree> aHandles;
    for (const auto& rGroup : aTree.get_child("handles").get_child("kinds"))
        for (const auto& rKind : rGroup.second)
            for (const auto& rHandle : rKind.second)
                aHandles.push_back(rHandle.second);

    return aHandles;
}

// Parses a drag preview message.
boost::property_tree::ptree lcl_parsePreview(std::string_view preview)
{
    std::stringstream aStream((std::string(preview)));
    boost::property_tree::ptree aTree;
    boost::property_tree::read_json(aStream, aTree);
    return aTree;
}

// Extent of every outline the drag preview message carries, in twips.
std::vector<tools::Rectangle> lcl_extractPreviewBoxes(std::string_view preview)
{
    const boost::property_tree::ptree aTree = lcl_parsePreview(preview);

    std::vector<tools::Rectangle> aBoxes;
    for (const auto& rPolygon : aTree.get_child("polygons"))
    {
        const OString aPoints(rPolygon.second.get_value<std::string>());
        tools::Rectangle aBox;
        sal_Int32 nPointIndex = 0;
        do
        {
            const std::string_view aPoint = o3tl::getToken(aPoints, 0, ' ', nPointIndex);
            sal_Int32 nCoordinate = 0;
            // Read the two coordinates in their own statements, so that they keep the order
            // they are written in.
            const tools::Long nX = o3tl::toInt64(o3tl::getToken(aPoint, 0, ',', nCoordinate));
            const tools::Long nY = o3tl::toInt64(o3tl::getToken(aPoint, 0, ',', nCoordinate));
            const Point aParsed(nX, nY);
            aBox.Union(tools::Rectangle(aParsed, aParsed));
        } while (nPointIndex >= 0);

        aBoxes.push_back(aBox);
    }

    return aBoxes;
}

// The two rectangles cover the same place, allowing for the rounding that the conversion to
// twips introduces.
void lcl_assertSameArea(const OString& rMessage, const tools::Rectangle& rExpected,
                        const tools::Rectangle& rActual)
{
    const double fTolerance = 2;
    CPPUNIT_ASSERT_DOUBLES_EQUAL_MESSAGE(std::string(rMessage) + " left",
        double(rExpected.Left()), double(rActual.Left()), fTolerance);
    CPPUNIT_ASSERT_DOUBLES_EQUAL_MESSAGE(std::string(rMessage) + " top",
        double(rExpected.Top()), double(rActual.Top()), fTolerance);
    CPPUNIT_ASSERT_DOUBLES_EQUAL_MESSAGE(std::string(rMessage) + " right",
        double(rExpected.Right()), double(rActual.Right()), fTolerance);
    CPPUNIT_ASSERT_DOUBLES_EQUAL_MESSAGE(std::string(rMessage) + " bottom",
        double(rExpected.Bottom()), double(rActual.Bottom()), fTolerance);
}

// The rectangle that a resize by two about the rectangle's own top-left corner gives.
tools::Rectangle lcl_doubledAboutTopLeft(const tools::Rectangle& rRect)
{
    tools::Rectangle aResult(rRect);
    aResult.SetRight(rRect.Left() + 2 * (rRect.Right() - rRect.Left()));
    aResult.SetBottom(rRect.Top() + 2 * (rRect.Bottom() - rRect.Top()));
    return aResult;
}

}

CPPUNIT_TEST_FIXTURE(SdTiledRenderingTest, testMultiSelectionHandleIndex)
{
    SdXImpressDocument* pXImpressDocument = createDoc("multi-selection.fodp");
    SdTestViewCallback aView;
    sd::ViewShell* pViewShell = pXImpressDocument->GetDocShell()->GetViewShell();
    SdPage* pPage = pViewShell->GetActualPage();
    SdrView* pView = pViewShell->GetView();

    SdrObject* pFirstObject = pPage->GetObj(0);
    SdrObject* pSecondObject = pPage->GetObj(1);
    CPPUNIT_ASSERT(pFirstObject);
    CPPUNIT_ASSERT(pSecondObject);

    pView->MarkObj(pFirstObject, pView->GetSdrPageView());
    pView->MarkObj(pSecondObject, pView->GetSdrPageView(), /*bUnmark=*/false);
    Scheduler::ProcessEventsToIdle();

    // Two marked objects each show their own handles instead of one shared frame.
    CPPUNIT_ASSERT(!pView->IsFrameDragSingles());
    CPPUNIT_ASSERT(!aView.m_ShapeSelection.isEmpty());

    // Every handle in the message says where it sits in the view's handle list, and that
    // place holds the very same handle. Several objects are marked here, so each object
    // contributes an id of its own that runs from zero again.
    const std::vector<boost::property_tree::ptree> aHandles
        = lcl_extractHandles(aView.m_ShapeSelection);
    CPPUNIT_ASSERT(!aHandles.empty());
    sal_Int32 nScalingHandleCount = 0;
    for (const boost::property_tree::ptree& rHandle : aHandles)
    {
        const size_t nIndex = rHandle.get_child("index").get_value<size_t>();
        const SdrHdl* pHandle = pView->GetHdlList().GetHdl(nIndex);
        CPPUNIT_ASSERT(pHandle);
        CPPUNIT_ASSERT_EQUAL(rHandle.get_child("kind").get_value<sal_Int32>(),
                             static_cast<sal_Int32>(pHandle->GetKind()));
        CPPUNIT_ASSERT_EQUAL(rHandle.get_child("id").get_value<sal_uInt32>(),
                             pHandle->GetObjHdlNum());

        // The handle also says which of the selected objects it belongs to, which is what
        // lets a client draw one set of handles per object.
        const sal_Int32 nObjectIndex = rHandle.get_child("objectIndex").get_value<sal_Int32>();
        if (pHandle->GetObj() == pFirstObject)
            CPPUNIT_ASSERT_EQUAL(sal_Int32(0), nObjectIndex);
        else if (pHandle->GetObj() == pSecondObject)
            CPPUNIT_ASSERT_EQUAL(sal_Int32(1), nObjectIndex);
        else
            CPPUNIT_ASSERT_EQUAL(sal_Int32(-1), nObjectIndex);

        if (pHandle->GetKind() >= SdrHdlKind::UpperLeft
            && pHandle->GetKind() <= SdrHdlKind::LowerRight)
        {
            ++nScalingHandleCount;
        }
    }

    // Both objects get a full set of scaling handles, not just the first one.
    CPPUNIT_ASSERT_EQUAL(sal_Int32(16), nScalingHandleCount);

    // Look up the bottom-right handle of the second object by the index the message gave it.
    size_t nDragIndex = 0;
    bool bHandleFound = false;
    for (const boost::property_tree::ptree& rHandle : aHandles)
    {
        const size_t nIndex = rHandle.get_child("index").get_value<size_t>();
        const SdrHdl* pHandle = pView->GetHdlList().GetHdl(nIndex);
        if (pHandle->GetKind() == SdrHdlKind::LowerRight && pHandle->GetObj() == pSecondObject)
        {
            nDragIndex = nIndex;
            bHandleFound = true;
            break;
        }
    }
    CPPUNIT_ASSERT(bHandleFound);

    const tools::Rectangle aFirstBefore(pFirstObject->GetSnapRect());
    const tools::Rectangle aSecondBefore(pSecondObject->GetSnapRect());

    // Drop the handle twice as far from its object's top-left corner as it started.
    const Point aDropPosition(
        aSecondBefore.Right() + (aSecondBefore.Right() - aSecondBefore.Left()),
        aSecondBefore.Bottom() + (aSecondBefore.Bottom() - aSecondBefore.Top()));
    pView->MoveShapeHandle(nDragIndex, aDropPosition, -1);
    Scheduler::ProcessEventsToIdle();

    // Both objects double, the one whose handle was not touched as well, and each of them
    // keeps its own top-left corner where it was.
    CPPUNIT_ASSERT_EQUAL(lcl_doubledAboutTopLeft(aSecondBefore), pSecondObject->GetSnapRect());
    CPPUNIT_ASSERT_EQUAL(lcl_doubledAboutTopLeft(aFirstBefore), pFirstObject->GetSnapRect());
}

CPPUNIT_TEST_FIXTURE(SdTiledRenderingTest, testMultiSelectionRotateHandles)
{
    SdXImpressDocument* pXImpressDocument = createDoc("multi-selection.fodp");
    SdTestViewCallback aView;
    sd::ViewShell* pViewShell = pXImpressDocument->GetDocShell()->GetViewShell();
    SdPage* pPage = pViewShell->GetActualPage();
    SdrView* pView = pViewShell->GetView();

    SdrObject* pFirstObject = pPage->GetObj(0);
    SdrObject* pSecondObject = pPage->GetObj(1);
    CPPUNIT_ASSERT(pFirstObject);
    CPPUNIT_ASSERT(pSecondObject);

    pView->MarkObj(pFirstObject, pView->GetSdrPageView());
    pView->MarkObj(pSecondObject, pView->GetSdrPageView(), /*bUnmark=*/false);
    Scheduler::ProcessEventsToIdle();
    CPPUNIT_ASSERT(!aView.m_ShapeSelection.isEmpty());

    // The rotate handles come in a group of their own, so a client can tell them apart from
    // the scaling handles and draw one for each selected object.
    OString aExtraInfo(
        aView.m_ShapeSelection.subView(aView.m_ShapeSelection.indexOf("{")));
    std::stringstream aStream((std::string(aExtraInfo)));
    boost::property_tree::ptree aTree;
    boost::property_tree::read_json(aStream, aTree);

    std::vector<size_t> aRotateIndexes;
    for (const auto& rKind : aTree.get_child("handles").get_child("kinds").get_child("rotate"))
    {
        // The group is keyed by the handle kind, and every rotate handle shares one kind.
        CPPUNIT_ASSERT_EQUAL(std::string("24"), rKind.first);
        for (const auto& rHandle : rKind.second)
            aRotateIndexes.push_back(rHandle.second.get_child("index").get_value<size_t>());
    }
    CPPUNIT_ASSERT_EQUAL(size_t(2), aRotateIndexes.size());

    // Each index names a rotate handle, and the two of them belong to different objects.
    std::set<const SdrObject*> aObjectsWithHandle;
    size_t nFirstObjectHandle = 0;
    for (const size_t nIndex : aRotateIndexes)
    {
        const SdrHdl* pHandle = pView->GetHdlList().GetHdl(nIndex);
        CPPUNIT_ASSERT(pHandle);
        CPPUNIT_ASSERT_EQUAL(SdrHdlKind::Rotate, pHandle->GetKind());
        aObjectsWithHandle.insert(pHandle->GetObj());
        if (pHandle->GetObj() == pFirstObject)
            nFirstObjectHandle = nIndex;
    }
    CPPUNIT_ASSERT_EQUAL(size_t(2), aObjectsWithHandle.size());
    CPPUNIT_ASSERT(aObjectsWithHandle.count(pFirstObject));
    CPPUNIT_ASSERT(aObjectsWithHandle.count(pSecondObject));

    const Point aFirstCenter(pFirstObject->GetSnapRect().Center());
    const Point aSecondCenter(pSecondObject->GetSnapRect().Center());

    // Dragging the first object's rotate handle a quarter turn about that object's center
    // turns the second object by the same amount, about its own center.
    pView->MoveShapeHandle(nFirstObjectHandle,
                           Point(aFirstCenter.X() + 2000, aFirstCenter.Y()), -1);
    Scheduler::ProcessEventsToIdle();

    CPPUNIT_ASSERT_EQUAL(aFirstCenter, pFirstObject->GetSnapRect().Center());
    CPPUNIT_ASSERT_EQUAL(aSecondCenter, pSecondObject->GetSnapRect().Center());
    CPPUNIT_ASSERT(pFirstObject->GetRotateAngle() != 0_deg100);
    CPPUNIT_ASSERT_EQUAL(pFirstObject->GetRotateAngle().get(),
                         pSecondObject->GetRotateAngle().get());
}

CPPUNIT_TEST_FIXTURE(SdTiledRenderingTest, testMultiSelectionDragPreview)
{
    SdXImpressDocument* pXImpressDocument = createDoc("multi-selection.fodp");
    SdTestViewCallback aView;
    sd::ViewShell* pViewShell = pXImpressDocument->GetDocShell()->GetViewShell();
    SdPage* pPage = pViewShell->GetActualPage();
    SdrView* pView = pViewShell->GetView();

    SdrObject* pFirstObject = pPage->GetObj(0);
    SdrObject* pSecondObject = pPage->GetObj(1);
    CPPUNIT_ASSERT(pFirstObject);
    CPPUNIT_ASSERT(pSecondObject);

    pView->MarkObj(pFirstObject, pView->GetSdrPageView());
    pView->MarkObj(pSecondObject, pView->GetSdrPageView(), /*bUnmark=*/false);
    Scheduler::ProcessEventsToIdle();

    size_t nDragIndex = 0;
    bool bHandleFound = false;
    for (size_t i = 0; i < pView->GetHdlList().GetHdlCount(); ++i)
    {
        const SdrHdl* pHandle = pView->GetHdlList().GetHdl(i);
        if (pHandle->GetKind() == SdrHdlKind::LowerRight && pHandle->GetObj() == pSecondObject)
        {
            nDragIndex = i;
            bHandleFound = true;
            break;
        }
    }
    CPPUNIT_ASSERT(bHandleFound);

    const tools::Rectangle aFirstBefore(pFirstObject->GetSnapRect());
    const tools::Rectangle aSecondBefore(pSecondObject->GetSnapRect());
    const Point aDropPosition(
        aSecondBefore.Right() + (aSecondBefore.Right() - aSecondBefore.Left()),
        aSecondBefore.Bottom() + (aSecondBefore.Bottom() - aSecondBefore.Top()));

    // Ask what dropping the handle here would produce.
    pView->MoveShapeHandle(nDragIndex, aDropPosition, -1, /*bPreview=*/true);
    Scheduler::ProcessEventsToIdle();

    // One outline per selected object, and the document is left as it was.
    const std::vector<tools::Rectangle> aPreviewBoxes
        = lcl_extractPreviewBoxes(aView.m_ShapeDragPreview);
    CPPUNIT_ASSERT_EQUAL(size_t(2), aPreviewBoxes.size());
    CPPUNIT_ASSERT_EQUAL(aFirstBefore, pFirstObject->GetSnapRect());
    CPPUNIT_ASSERT_EQUAL(aSecondBefore, pSecondObject->GetSnapRect());

    // Each outline says what to paint it with, so a client can show the shape rather than an
    // empty frame. Both objects here have a plain colour fill.
    const boost::property_tree::ptree aTree = lcl_parsePreview(aView.m_ShapeDragPreview);
    std::vector<OString> aFills;
    for (const auto& rFill : aTree.get_child("fills"))
        aFills.push_back(OString(rFill.second.get_value<std::string>()));

    CPPUNIT_ASSERT_EQUAL(aPreviewBoxes.size(), aFills.size());
    for (const OString& rFill : aFills)
        CPPUNIT_ASSERT_EQUAL(sal_Int32(6), rFill.getLength());

    // Now drop it at the very same place.
    pView->MoveShapeHandle(nDragIndex, aDropPosition, -1);
    Scheduler::ProcessEventsToIdle();

    // Each outline the preview reported covers the place its object ended up in. The preview
    // is in twips while the objects are in 100th mm.
    const tools::Rectangle aFirstAfter(
        o3tl::convert(pFirstObject->GetSnapRect(), o3tl::Length::mm100, o3tl::Length::twip));
    const tools::Rectangle aSecondAfter(
        o3tl::convert(pSecondObject->GetSnapRect(), o3tl::Length::mm100, o3tl::Length::twip));

    for (const tools::Rectangle& rPreviewBox : aPreviewBoxes)
    {
        // The two objects are far apart, so the nearer center says which one an outline is for.
        const bool bIsFirst
            = std::abs(rPreviewBox.Center().X() - aFirstAfter.Center().X())
              < std::abs(rPreviewBox.Center().X() - aSecondAfter.Center().X());
        lcl_assertSameArea(bIsFirst ? "first object"_ostr : "second object"_ostr,
                           bIsFirst ? aFirstAfter : aSecondAfter, rPreviewBox);
    }
}

CPPUNIT_TEST_FIXTURE(SdTiledRenderingTest, testPasteUndo)
{
    // Given a document with a textbox, containing "world":
    SdXImpressDocument* pXImpressDocument = createDoc("paste-undo.fodp");
    sd::ViewShell* pViewShell = pXImpressDocument->GetDocShell()->GetViewShell();
    SdPage* pActualPage = pViewShell->GetActualPage();
    SdrObject* pObject = pActualPage->GetObj(0);
    SdrView* pView = pViewShell->GetView();
    pView->MarkObj(pObject, pView->GetSdrPageView());
    pView->SdrBeginTextEdit(pObject);
    pXImpressDocument->postKeyEvent(COKitKeyEventType::DOWN, 0, KEY_HOME);
    pXImpressDocument->postKeyEvent(COKitKeyEventType::UP, 0, KEY_HOME);
    EditView& rEditView = pView->GetTextEditOutlinerView()->GetEditView();
    ESelection aWordSelection(0, 0, 0, 1); // "w" of "world"
    rEditView.SetSelection(aWordSelection);
    dispatchCommand(mxComponent, u".uno:Cut"_ustr, {});

    // When undoing a paste:
    dispatchCommand(mxComponent, u".uno:Paste"_ustr, {});
    dispatchCommand(mxComponent, u".uno:Undo"_ustr, {});

    // Then make sure the cursor position is still at the beginning:
    ESelection aSelection = rEditView.GetSelection();
    // Without the accompanying fix in place, this test would have failed with:
    // - Expected: 0
    // - Actual  : 4
    // i.e. the cursor position after undo was at the end of the line, not at the start, as
    // expected.
    CPPUNIT_ASSERT_EQUAL(static_cast<sal_Int32>(0), aSelection.start.nIndex);
}

CPPUNIT_TEST_FIXTURE(SdTiledRenderingTest, testShapeEditInMultipleViews)
{
    SdXImpressDocument* pXImpressDocument = createDoc("TextBoxAndRect.odg");
    pXImpressDocument->initializeForTiledRendering(cpo::uno::Sequence<beans::PropertyValue>());
    SdDrawDocument* pDocument = pXImpressDocument->GetDoc();

    // Create view 1
    const int nView1 = KitHelper::getCurrentView();
    sd::ViewShell* pViewShell1 = pXImpressDocument->GetDocShell()->GetViewShell();
    SdrView* pView1 = pViewShell1->GetView();
    Scheduler::ProcessEventsToIdle();

    // Create view 2
    KitHelper::createView();
    const int nView2 = KitHelper::getCurrentView();
    CPPUNIT_ASSERT(nView1 != nView2);

    sd::ViewShell* pViewShell2 = pXImpressDocument->GetDocShell()->GetViewShell();
    SdrView* pView2 = pViewShell2->GetView();
    Scheduler::ProcessEventsToIdle();

    // Switch to view 1
    KitHelper::setView(nView1);

    SdPage* pPage1 = pViewShell1->GetActualPage();

    SdrObject* pTextBoxObject = pPage1->GetObj(0);
    CPPUNIT_ASSERT_EQUAL(u"Text Box"_ustr, pTextBoxObject->GetName());

    SdrObject* pRectangleObject = pPage1->GetObj(1);
    CPPUNIT_ASSERT_EQUAL(u"Rect"_ustr, pRectangleObject->GetName());

    SdrObject* pTableObject = pPage1->GetObj(2);
    CPPUNIT_ASSERT_EQUAL(u"Table1"_ustr, pTableObject->GetName());

    // Scenario 1
    // 2 shapes - "Text Box" and "Rect"
    // View1 - "Text Box" enters text edit mode, View 2 - moves the "Rect" around
    {
        sd::UndoManager* pUndoManager = pDocument->GetUndoManager();
        CPPUNIT_ASSERT_EQUAL(size_t(0), pUndoManager->GetUndoActionCount());

        pView1->SdrBeginTextEdit(pTextBoxObject);
        CPPUNIT_ASSERT_EQUAL(true, pView1->IsTextEdit());
        CPPUNIT_ASSERT_EQUAL(false, pView2->IsTextEdit());

        // Local undo count for View1 is 0
        CPPUNIT_ASSERT_EQUAL(size_t(0), pView1->getViewLocalUndoManager()->GetUndoActionCount());
        // Write 'test' in View1
        SfxStringItem aInputString(SID_ATTR_CHAR, u"test"_ustr);
        pViewShell1->GetViewFrame()->GetDispatcher()->ExecuteList(SID_ATTR_CHAR, SfxCallMode::SYNCHRON, { &aInputString });
        // Local undo count for View1 is now 1
        CPPUNIT_ASSERT_EQUAL(size_t(1), pView1->getViewLocalUndoManager()->GetUndoActionCount());

        // Each scenario acts on a single shape, so start from an empty
        // selection. If a shape from an earlier scenario stayed selected,
        // the MoveShapeHandle call below would resize both selected shapes
        // together instead of just this one.
        pView2->UnmarkAllObj();
        // Mark rectangle object
        pView2->MarkObj(pRectangleObject, pView2->GetSdrPageView());

        // Check the initial position of the object
        tools::Rectangle aRectangle = pRectangleObject->GetLogicRect();
        CPPUNIT_ASSERT_EQUAL(tools::Long(6250), aRectangle.TopLeft().X());
        CPPUNIT_ASSERT_EQUAL(tools::Long(7000), aRectangle.TopLeft().Y());
        CPPUNIT_ASSERT_EQUAL(tools::Long(6501), aRectangle.GetWidth());
        CPPUNIT_ASSERT_EQUAL(tools::Long(4501), aRectangle.GetHeight());

        // On View2 - Move handle 0 on the shape to a new position - resize
        Point aNewPosition = aRectangle.TopLeft() + Point(-1250, -1000);
        pView2->MoveShapeHandle(0, aNewPosition, -1);
        Scheduler::ProcessEventsToIdle();
        CPPUNIT_ASSERT_EQUAL(size_t(1), pUndoManager->GetUndoActionCount());

        // Check the object has a new size
        // Dragging handle 0 moved the top-left corner, so the box grew.
        aRectangle = pRectangleObject->GetLogicRect();
        CPPUNIT_ASSERT_EQUAL(tools::Long(5000), aRectangle.TopLeft().X());
        CPPUNIT_ASSERT_EQUAL(tools::Long(6000), aRectangle.TopLeft().Y());
        CPPUNIT_ASSERT_EQUAL(tools::Long(7751), aRectangle.GetWidth());
        CPPUNIT_ASSERT_EQUAL(tools::Long(5501), aRectangle.GetHeight());

        // View1 is still in text edit mode...
        CPPUNIT_ASSERT_EQUAL(true, pView1->IsTextEdit());
        CPPUNIT_ASSERT_EQUAL(false, pView2->IsTextEdit());

        // On View2 - relative move the shape to a different position
        pView2->MoveMarkedObj(Size(1000, 2000), /*bCopy=*/false);
        Scheduler::ProcessEventsToIdle();
        CPPUNIT_ASSERT_EQUAL(size_t(2), pUndoManager->GetUndoActionCount());

        // Check the object is at a different position
        aRectangle = pRectangleObject->GetLogicRect();
        CPPUNIT_ASSERT_EQUAL(tools::Long(6000), aRectangle.TopLeft().X());
        CPPUNIT_ASSERT_EQUAL(tools::Long(8000), aRectangle.TopLeft().Y());
        CPPUNIT_ASSERT_EQUAL(tools::Long(7751), aRectangle.GetWidth());
        CPPUNIT_ASSERT_EQUAL(tools::Long(5501), aRectangle.GetHeight());

        // View1 is still in text edit mode...
        CPPUNIT_ASSERT_EQUAL(true, pView1->IsTextEdit());
        CPPUNIT_ASSERT_EQUAL(false, pView2->IsTextEdit());

        // End Text edit - check undo count increase from 2 -> 3
        CPPUNIT_ASSERT_EQUAL(size_t(2), pUndoManager->GetUndoActionCount());
        pView1->SdrEndTextEdit();
        Scheduler::ProcessEventsToIdle();
        CPPUNIT_ASSERT_EQUAL(size_t(3), pUndoManager->GetUndoActionCount());

        // Check that both views exited the text edit mode
        CPPUNIT_ASSERT_EQUAL(false, pView1->IsTextEdit());
        CPPUNIT_ASSERT_EQUAL(false, pView2->IsTextEdit());
    }

    // Scenario 2
    // 1 shapes - "Text Box"
    // View1 - "Text Box" enters text edit mode, View 2 - moves the "Text Box" around
    {
        sd::UndoManager* pUndoManager = pDocument->GetUndoManager();
        CPPUNIT_ASSERT_EQUAL(size_t(3), pUndoManager->GetUndoActionCount());

        pView1->SdrBeginTextEdit(pTextBoxObject);
        CPPUNIT_ASSERT_EQUAL(true, pView1->IsTextEdit());
        CPPUNIT_ASSERT_EQUAL(false, pView2->IsTextEdit());

        // Local undo count for View1 is 0
        CPPUNIT_ASSERT_EQUAL(size_t(0), pView1->getViewLocalUndoManager()->GetUndoActionCount());
        // Write 'test' in View1
        SfxStringItem aInputString(SID_ATTR_CHAR, u"test"_ustr);
        pViewShell1->GetViewFrame()->GetDispatcher()->ExecuteList(SID_ATTR_CHAR, SfxCallMode::SYNCHRON, { &aInputString });
        // Local undo count for View1 is now 1
        CPPUNIT_ASSERT_EQUAL(size_t(1), pView1->getViewLocalUndoManager()->GetUndoActionCount());

        // Drop the previous scenario's selection so only the text box is marked here.
        pView2->UnmarkAllObj();
        // Mark text box object
        pView2->MarkObj(pTextBoxObject, pView2->GetSdrPageView());

        // Check the initial position of the object
        tools::Rectangle aRectangle = pTextBoxObject->GetLogicRect();
        CPPUNIT_ASSERT_EQUAL(tools::Long(2250), aRectangle.TopLeft().X());
        CPPUNIT_ASSERT_EQUAL(tools::Long(2000), aRectangle.TopLeft().Y());
        CPPUNIT_ASSERT_EQUAL(tools::Long(4501), aRectangle.GetWidth());
        CPPUNIT_ASSERT_EQUAL(tools::Long(2001), aRectangle.GetHeight());

        // On View2 - drag handle 0 of the text box. While view1 is editing
        // this same box, the drag shifts the whole box by the delta instead
        // of resizing it.
        Point aNewPosition = aRectangle.TopLeft() + Point(-1250, -1000);
        pView2->MoveShapeHandle(0, aNewPosition, -1);
        Scheduler::ProcessEventsToIdle();
        CPPUNIT_ASSERT_EQUAL(size_t(4), pUndoManager->GetUndoActionCount());

        // Check the object has a new position
        // The box moved by the drag delta and kept its size.
        aRectangle = pTextBoxObject->GetLogicRect();
        CPPUNIT_ASSERT_EQUAL(tools::Long(1000), aRectangle.TopLeft().X());
        CPPUNIT_ASSERT_EQUAL(tools::Long(1000), aRectangle.TopLeft().Y());
        CPPUNIT_ASSERT_EQUAL(tools::Long(4501), aRectangle.GetWidth());
        CPPUNIT_ASSERT_EQUAL(tools::Long(2001), aRectangle.GetHeight());

        // View1 is still in text edit mode...
        CPPUNIT_ASSERT_EQUAL(true, pView1->IsTextEdit());
        CPPUNIT_ASSERT_EQUAL(false, pView2->IsTextEdit());

        // On View2 - relative move the shape to a different position
        pView2->MoveMarkedObj(Size(1000, 2000), /*bCopy=*/false);
        Scheduler::ProcessEventsToIdle();
        CPPUNIT_ASSERT_EQUAL(size_t(5), pUndoManager->GetUndoActionCount());

        // Check the object is at a different position
        aRectangle = pTextBoxObject->GetLogicRect();
        CPPUNIT_ASSERT_EQUAL(tools::Long(2000), aRectangle.TopLeft().X());
        CPPUNIT_ASSERT_EQUAL(tools::Long(3000), aRectangle.TopLeft().Y());
        CPPUNIT_ASSERT_EQUAL(tools::Long(4501), aRectangle.GetWidth());
        CPPUNIT_ASSERT_EQUAL(tools::Long(2001), aRectangle.GetHeight());

        // View1 is still in text edit mode...
        CPPUNIT_ASSERT_EQUAL(true, pView1->IsTextEdit());
        CPPUNIT_ASSERT_EQUAL(false, pView2->IsTextEdit());

        // End Text edit - check undo count increase from 5 -> 6
        CPPUNIT_ASSERT_EQUAL(size_t(5), pUndoManager->GetUndoActionCount());
        pView1->SdrEndTextEdit();
        Scheduler::ProcessEventsToIdle();
        CPPUNIT_ASSERT_EQUAL(size_t(6), pUndoManager->GetUndoActionCount());

        // Check that both views exited the text edit mode
        CPPUNIT_ASSERT_EQUAL(false, pView1->IsTextEdit());
        CPPUNIT_ASSERT_EQUAL(false, pView2->IsTextEdit());
    }

    // Scenario 3
    // 1 shapes - "Table1"
    // View1 - "Table1" enters text edit mode, View 2 - moves the "Table1" around
    {
        sd::UndoManager* pUndoManager = pDocument->GetUndoManager();
        CPPUNIT_ASSERT_EQUAL(size_t(6), pUndoManager->GetUndoActionCount());

        pView1->SdrBeginTextEdit(pTableObject);
        CPPUNIT_ASSERT_EQUAL(true, pView1->IsTextEdit());
        CPPUNIT_ASSERT_EQUAL(false, pView2->IsTextEdit());

        // Local undo count for View1 is 0
        CPPUNIT_ASSERT_EQUAL(size_t(0), pView1->getViewLocalUndoManager()->GetUndoActionCount());
        // Write 'test' in View1
        SfxStringItem aInputString(SID_ATTR_CHAR, u"test"_ustr);
        pViewShell1->GetViewFrame()->GetDispatcher()->ExecuteList(SID_ATTR_CHAR, SfxCallMode::SYNCHRON, { &aInputString });
        // Local undo count for View1 is now 1
        CPPUNIT_ASSERT_EQUAL(size_t(1), pView1->getViewLocalUndoManager()->GetUndoActionCount());

        // Drop the previous scenario's selection so only the table is marked here.
        pView2->UnmarkAllObj();
        // Mark table object
        pView2->MarkObj(pTableObject, pView2->GetSdrPageView());

        // Check the initial position of the table
        tools::Rectangle aRectangle = pTableObject->GetLogicRect();
        CPPUNIT_ASSERT_EQUAL(tools::Long(2919), aRectangle.TopLeft().X());
        CPPUNIT_ASSERT_EQUAL(tools::Long(18063), aRectangle.TopLeft().Y());
        CPPUNIT_ASSERT_EQUAL(tools::Long(14099), aRectangle.GetWidth());
        CPPUNIT_ASSERT_EQUAL(tools::Long(5999), aRectangle.GetHeight());

        // On View2 - relative move the shape to a different position
        pView2->MoveMarkedObj(Size(1000, 2000), /*bCopy=*/false);
        Scheduler::ProcessEventsToIdle();
        CPPUNIT_ASSERT_EQUAL(size_t(7), pUndoManager->GetUndoActionCount());

        // Check the object is at a different position
        aRectangle = pTableObject->GetLogicRect();
        CPPUNIT_ASSERT_EQUAL(tools::Long(3919), aRectangle.TopLeft().X());
        CPPUNIT_ASSERT_EQUAL(tools::Long(20063), aRectangle.TopLeft().Y());
        CPPUNIT_ASSERT_EQUAL(tools::Long(14099), aRectangle.GetWidth());
        CPPUNIT_ASSERT_EQUAL(tools::Long(5999), aRectangle.GetHeight());

        // View1 is still in text edit mode...
        CPPUNIT_ASSERT_EQUAL(true, pView1->IsTextEdit());
        CPPUNIT_ASSERT_EQUAL(false, pView2->IsTextEdit());

        // End Text edit - check undo count increase from 7 -> 8
        CPPUNIT_ASSERT_EQUAL(size_t(7), pUndoManager->GetUndoActionCount());
        pView1->SdrEndTextEdit();
        Scheduler::ProcessEventsToIdle();
        CPPUNIT_ASSERT_EQUAL(size_t(8), pUndoManager->GetUndoActionCount());

        // Check that both views exited the text edit mode
        CPPUNIT_ASSERT_EQUAL(false, pView1->IsTextEdit());
        CPPUNIT_ASSERT_EQUAL(false, pView2->IsTextEdit());
    }

    // Scenario 4
    // View1 - enters text edit mode in a shape on page A
    // View2 - enters text edit mode in a shape on page B
    // there is a view switch from B to A and back to B.
    // View2 should remain in shape edit mode and not exit
    // shape edit mode on switching back to view2
    {
        CPPUNIT_ASSERT_EQUAL(false, pView1->IsTextEdit());
        CPPUNIT_ASSERT_EQUAL(false, pView2->IsTextEdit());

        // Switch to view 1
        KitHelper::setView(nView1);
        pView1->SdrBeginTextEdit(pTextBoxObject);

        KitHelper::setView(nView2);
        pXImpressDocument->setPart(2);
        SdPage* pPage3 = pViewShell2->GetActualPage();

        CPPUNIT_ASSERT_MESSAGE("Page Change didn't work", pPage1 != pPage3);

        SdrObject* pPage3TextBoxObject = pPage3->GetObj(0);
        CPPUNIT_ASSERT_EQUAL(u"Text Box 1"_ustr, pPage3TextBoxObject->GetName());

        pView2->SdrBeginTextEdit(pPage3TextBoxObject);
        CPPUNIT_ASSERT_EQUAL(true, pView2->IsTextEdit());

        KitHelper::setView(nView1);
        pXImpressDocument->setPart(0);

        CPPUNIT_ASSERT_EQUAL(true, pView2->IsTextEdit());

        KitHelper::setView(nView2);
        pXImpressDocument->setPart(2);

        // Fails before fix
        CPPUNIT_ASSERT_EQUAL(true, pView2->IsTextEdit());
    }
}

CPPUNIT_TEST_FIXTURE(SdTiledRenderingTest, testEndTextEditAfterShapeDeleted)
{
    // View 1 text-edits a shape, view 2 deletes it. The model-change
    // notification makes view 1 end its text edit because the object is no
    // longer inserted. The undo manager must be swapped back cleanly.
    SdXImpressDocument* pXImpressDocument = createDoc("TextBoxAndRect.odg");
    pXImpressDocument->initializeForTiledRendering(cpo::uno::Sequence<beans::PropertyValue>());

    const int nView1 = KitHelper::getCurrentView();
    sd::ViewShell* pViewShell1 = pXImpressDocument->GetDocShell()->GetViewShell();
    SdrView* pView1 = pViewShell1->GetView();
    Scheduler::ProcessEventsToIdle();

    KitHelper::createView();
    sd::ViewShell* pViewShell2 = pXImpressDocument->GetDocShell()->GetViewShell();
    SdrView* pView2 = pViewShell2->GetView();
    Scheduler::ProcessEventsToIdle();

    KitHelper::setView(nView1);
    SdPage* pPage = pViewShell1->GetActualPage();
    SdrObject* pTextBoxObject = pPage->GetObj(0);
    CPPUNIT_ASSERT_EQUAL(u"Text Box"_ustr, pTextBoxObject->GetName());

    // view 1: start text editing the text box
    pView1->SdrBeginTextEdit(pTextBoxObject);
    CPPUNIT_ASSERT(pView1->IsTextEdit());
    CPPUNIT_ASSERT(pView1->getViewLocalUndoManager());

    // view 2: delete the shape; the model-change notification ends text
    // edit on view 1 because the object is no longer inserted
    pView2->MarkObj(pTextBoxObject, pView2->GetSdrPageView());
    pView2->DeleteMarkedObj();
    Scheduler::ProcessEventsToIdle();

    // view 1: text edit ended and the local undo manager was freed
    KitHelper::setView(nView1);
    CPPUNIT_ASSERT(!pView1->IsTextEdit());
    CPPUNIT_ASSERT(!pView1->getViewLocalUndoManager());
}

CPPUNIT_TEST_FIXTURE(SdTiledRenderingTest, testHiddenLayersReachANewView)
{
    // A view that starts listening is told which layers it hides at once, so a client that
    // joins or comes back hides the right layers from the start.
    createDoc("dummy.odg");
    SdTestViewCallback aView;
    auto it = aView.m_aStateChanges.find(".uno:LayerVisibility");
    CPPUNIT_ASSERT(it != aView.m_aStateChanges.end());
    CPPUNIT_ASSERT(it->second.get_child("state").empty());
}

CPPUNIT_TEST_FIXTURE(SdTiledRenderingTest, testHiddenLayersReachTheView)
{
    // A view drawn from the model has no page view of its own to ask which layers are hidden,
    // so the view is told, as a state change listing the ids of the layers it hides.
    SdXImpressDocument* pXImpressDocument = createDoc("dummy.odg");
    SdTestViewCallback aView;
    auto* pDrawViewShell
        = dynamic_cast<sd::DrawViewShell*>(pXImpressDocument->GetDocShell()->GetViewShell());
    CPPUNIT_ASSERT(pDrawViewShell);
    SdrPageView* pPageView = pDrawViewShell->GetView()->GetSdrPageView();
    CPPUNIT_ASSERT(pPageView);
    const SdrLayerAdmin& rLayerAdmin = pXImpressDocument->GetDoc()->GetLayerAdmin();
    const SdrLayer* pControls = rLayerAdmin.GetLayer(u"controls"_ustr);
    CPPUNIT_ASSERT(pControls);

    pPageView->SetLayerVisible(u"controls"_ustr, false);
    aView.m_aStateChanges.clear();
    pDrawViewShell->NotifyHiddenLayers();

    auto it = aView.m_aStateChanges.find(".uno:LayerVisibility");
    CPPUNIT_ASSERT(it != aView.m_aStateChanges.end());
    std::vector<sal_Int32> aHidden;
    for (const auto& rId : it->second.get_child("state"))
        aHidden.push_back(rId.second.get_value<sal_Int32>());
    CPPUNIT_ASSERT_EQUAL(size_t(1), aHidden.size());
    CPPUNIT_ASSERT_EQUAL(sal_Int32(pControls->GetID().get()), aHidden[0]);

    // Showing the layer again empties the list.
    pPageView->SetLayerVisible(u"controls"_ustr, true);
    aView.m_aStateChanges.clear();
    pDrawViewShell->NotifyHiddenLayers();
    it = aView.m_aStateChanges.find(".uno:LayerVisibility");
    CPPUNIT_ASSERT(it != aView.m_aStateChanges.end());
    CPPUNIT_ASSERT(it->second.get_child("state").empty());
}

CPPUNIT_TEST_FIXTURE(SdTiledRenderingTest, testSidebarHide)
{
    // Given an impress document, with a visible sidebar:
    createDoc("dummy.odp");
    SdTestViewCallback aView;
    sfx2::sidebar::Sidebar::Setup(u"");
    Scheduler::ProcessEventsToIdle();
    aView.m_aStateChanges.clear();

    // When hiding the slide layout deck:
    dispatchCommand(mxComponent, u".uno:ModifyPage"_ustr, {});

    // Then make sure we get a state change for this, in JSON format:
    auto it = aView.m_aStateChanges.find(".uno:ModifyPage");
    // Without the accompanying fix in place, this test would have failed, we got the state change
    // in plain text, which was inconsistent (show was JSON, hide was plain text).
    CPPUNIT_ASSERT(it != aView.m_aStateChanges.end());
}

namespace
{

void debugWriteImageToFile(unsigned step, const std::vector<sal_uInt8>& pBuffer,
    unsigned nViewWidth, unsigned nViewHeight, const char* sJSON)
{
    (void)step;
    (void)pBuffer;
    (void)nViewWidth;
    (void)nViewHeight;
    (void)sJSON;

#if false
    printf ("%u %s\n\n", step, sJSON);

    Bitmap aBitmap = vcl::bitmap::CreateFromData(pBuffer.data(), nViewWidth, nViewHeight, nViewWidth * 4, /*nBitsPerPixel*/32, true, true);

    OUString sFileName = "/tmp/slideshow_" + OUString::number(step) + ".png";
    SvFileStream aStream(sFileName, StreamMode::WRITE | StreamMode::TRUNC);
    vcl::PngImageWriter aPNGWriter(aStream);
    aPNGWriter.write(aBitmap);
#endif
}

template <typename T>
bool is_unique(std::vector<T> vec)
{
    std::sort(vec.begin(), vec.end());
    return std::unique(vec.begin(), vec.end()) == vec.end();
}

boost::property_tree::ptree const& child_at(boost::property_tree::ptree const& rTree, std::string_view aName, size_t nIndex)
{
    return std::next(rTree.get_child(std::string(aName)).find(""), nIndex)->second;
}

bool has_child(boost::property_tree::ptree const& rTree, std::string_view aName)
{
    return rTree.count(std::string(aName)) > 0;
}

// The first node of an exported animation tree with the given node name, rNode itself or one
// under it, or null when there is none.
const boost::property_tree::ptree* findAnimationNode(const boost::property_tree::ptree& rNode,
                                                     std::string_view aNodeName)
{
    if (rNode.get<std::string>("nodeName", "") == aNodeName)
        return &rNode;
    auto aChildren = rNode.get_child_optional("children");
    if (!aChildren)
        return nullptr;
    for (const auto& rChild : *aChildren)
        if (const boost::property_tree::ptree* pFound = findAnimationNode(rChild.second, aNodeName))
            return pFound;
    return nullptr;
}

void readJSON(boost::property_tree::ptree& rTree, std::string const& rJson)
{
    std::stringstream aStream(rJson);
    boost::property_tree::read_json(aStream, rTree);
}

} // end anonymous ns

CPPUNIT_TEST_FIXTURE(SdTiledRenderingTest, testPresentationInfo)
{
    SdXImpressDocument* pXImpressDocument = createDoc("PresentationInfoTest.odp");
    pXImpressDocument->initializeForTiledRendering(cpo::uno::Sequence<beans::PropertyValue>());

    sd::ViewShell* pViewShell = pXImpressDocument->GetDocShell()->GetViewShell();
    CPPUNIT_ASSERT(pViewShell);

    Scheduler::ProcessEventsToIdle();

    SdPage* pPage = pViewShell->GetActualPage();
    CPPUNIT_ASSERT(pPage);

    std::string aString = pXImpressDocument->getPresentationInfo();

    boost::property_tree::ptree aTree;
    std::stringstream aStream(aString);
    boost::property_tree::read_json(aStream, aTree);

    CPPUNIT_ASSERT_EQUAL(15875, aTree.get_child("docWidth").get_value<int>());
    CPPUNIT_ASSERT_EQUAL(8930,  aTree.get_child("docHeight").get_value<int>());

    CPPUNIT_ASSERT_EQUAL(size_t(5),  aTree.get_child("slides").size());

    // Slide Index 0
    {
        const boost::property_tree::ptree& rChild = child_at(aTree, "slides", 0);
        CPPUNIT_ASSERT_EQUAL(0, rChild.get_child("index").get_value<int>());
        CPPUNIT_ASSERT_EQUAL(false, rChild.get_child("empty").get_value<bool>());
        // Check only that these exist
        CPPUNIT_ASSERT(has_child(rChild, "hash"));
        CPPUNIT_ASSERT(has_child(rChild, "masterPage"));
        CPPUNIT_ASSERT(has_child(rChild, "masterPageObjectsVisibility"));

        // Transitions
        CPPUNIT_ASSERT_EQUAL(std::string("BarWipe"), rChild.get_child("transitionType").get_value<std::string>());
        CPPUNIT_ASSERT_EQUAL(std::string("TopToBottom"), rChild.get_child("transitionSubtype").get_value<std::string>());
        CPPUNIT_ASSERT_EQUAL(false, rChild.get_child("transitionDirection").get_value<bool>());
    }

    // Slide Index 1
    {
        const boost::property_tree::ptree& rChild = child_at(aTree, "slides", 1);
        CPPUNIT_ASSERT_EQUAL(1, rChild.get_child("index").get_value<int>());
        CPPUNIT_ASSERT_EQUAL(false, rChild.get_child("empty").get_value<bool>());
        // Check only that these exist
        CPPUNIT_ASSERT(has_child(rChild, "hash"));
        CPPUNIT_ASSERT(has_child(rChild, "masterPage"));
        CPPUNIT_ASSERT(has_child(rChild, "masterPageObjectsVisibility"));

        // Transitions
        CPPUNIT_ASSERT_EQUAL(std::string("FanWipe"), rChild.get_child("transitionType").get_value<std::string>());
        CPPUNIT_ASSERT_EQUAL(std::string("CenterTop"), rChild.get_child("transitionSubtype").get_value<std::string>());
        CPPUNIT_ASSERT_EQUAL(true, rChild.get_child("transitionDirection").get_value<bool>());

    }

    // Slide Index 2
    {
        const boost::property_tree::ptree& rChild = child_at(aTree, "slides", 2);
        CPPUNIT_ASSERT_EQUAL(2, rChild.get_child("index").get_value<int>());
        CPPUNIT_ASSERT_EQUAL(false, rChild.get_child("empty").get_value<bool>());
        // Check only that these exist
        CPPUNIT_ASSERT(has_child(rChild, "hash"));
        CPPUNIT_ASSERT(has_child(rChild, "masterPage"));
        CPPUNIT_ASSERT(has_child(rChild, "masterPageObjectsVisibility"));

        // Transitions
        CPPUNIT_ASSERT_EQUAL(std::string("BlindWipe"), rChild.get_child("transitionType").get_value<std::string>());
        CPPUNIT_ASSERT_EQUAL(std::string("Vertical"), rChild.get_child("transitionSubtype").get_value<std::string>());
        CPPUNIT_ASSERT_EQUAL(true, rChild.get_child("transitionDirection").get_value<bool>());
    }

    // Slide Index 3 - Hidden
    {
        const boost::property_tree::ptree& rChild = child_at(aTree, "slides", 3);
        CPPUNIT_ASSERT_EQUAL(3, rChild.get_child("index").get_value<int>());
        CPPUNIT_ASSERT_EQUAL(true, rChild.get_child("hidden").get_value<bool>());
    }

    // Slide Index 4
    {
        const boost::property_tree::ptree& rChild = child_at(aTree, "slides", 4);
        CPPUNIT_ASSERT_EQUAL(4, rChild.get_child("index").get_value<int>());
        CPPUNIT_ASSERT_EQUAL(false, rChild.get_child("empty").get_value<bool>());
        // Check only that these exist
        CPPUNIT_ASSERT(has_child(rChild, "hash"));
        CPPUNIT_ASSERT(has_child(rChild, "masterPage"));
        CPPUNIT_ASSERT(has_child(rChild, "masterPageObjectsVisibility"));

        // Transitions
        CPPUNIT_ASSERT_EQUAL(std::string("Fade"), rChild.get_child("transitionType").get_value<std::string>());
        CPPUNIT_ASSERT_EQUAL(std::string("FadeOverColor"), rChild.get_child("transitionSubtype").get_value<std::string>());
        CPPUNIT_ASSERT_EQUAL(true, rChild.get_child("transitionDirection").get_value<bool>());
    }
}

// The presentation info reports the size of the slides even while the canvas page, which is a
// much larger square, is the page on screen.
CPPUNIT_TEST_FIXTURE(SdTiledRenderingTest, testPresentationInfoSizeOnCanvasPage)
{
    SdXImpressDocument* pXImpressDocument = createDoc("PresentationInfoTest.odp");
    pXImpressDocument->initializeForTiledRendering(cpo::uno::Sequence<beans::PropertyValue>());

    Scheduler::ProcessEventsToIdle();

    dispatchCommand(mxComponent, u".uno:InsertCanvasSlide"_ustr, {});
    Scheduler::ProcessEventsToIdle();

    SdDrawDocument* pDocument = pXImpressDocument->GetDoc();
    CPPUNIT_ASSERT(pDocument->HasCanvasPage());
    CPPUNIT_ASSERT(pDocument->GetSdPage(0, PageKind::Standard)->IsCanvasPage());

    pXImpressDocument->setPart(0);
    Scheduler::ProcessEventsToIdle();

    boost::property_tree::ptree aTree;
    readJSON(aTree, pXImpressDocument->getPresentationInfo());

    CPPUNIT_ASSERT_EQUAL(15875, aTree.get_child("docWidth").get_value<int>());
    CPPUNIT_ASSERT_EQUAL(8930, aTree.get_child("docHeight").get_value<int>());
}

namespace
{
/// Deletes the canvas page that the first slide of pXImpressDocument is, lets another view join,
/// and checks that the joining view takes no slide for a canvas page.
void checkJoiningViewAfterCanvasPageDeleted(const uno::Reference<lang::XComponent>& xComponent,
                                             SdXImpressDocument* pXImpressDocument)
{
    SdDrawDocument* pDocument = pXImpressDocument->GetDoc();
    CPPUNIT_ASSERT(pDocument->HasCanvasPage());
    pXImpressDocument->setPart(0);
    Scheduler::ProcessEventsToIdle();
    unotest::MacrosTest::dispatchCommand(xComponent, u".uno:DeleteCanvasSlide"_ustr, {});
    Scheduler::ProcessEventsToIdle();
    CPPUNIT_ASSERT(!pDocument->HasCanvasPage());
    const sal_uInt16 nSlideCount = pDocument->GetSdPageCount(PageKind::Standard);
    SdPage* pFirstSlide = pDocument->GetSdPage(0, PageKind::Standard);
    const size_t nObjects = pFirstSlide->GetObjCount();
    CPPUNIT_ASSERT(nObjects > 0);

    // When another view joins:
    KitHelper::createView();
    Scheduler::ProcessEventsToIdle();

    // Then the first slide stays a slide, with its shapes. Without the fix the joining view read
    // view settings that still said that the document has a canvas page, and marked the first
    // slide as the canvas page.
    CPPUNIT_ASSERT(!pDocument->HasCanvasPage());
    CPPUNIT_ASSERT(!pFirstSlide->IsCanvasPage());
    CPPUNIT_ASSERT(!pFirstSlide->IsExcluded());
    CPPUNIT_ASSERT_EQUAL(nObjects, pFirstSlide->GetObjCount());
    CPPUNIT_ASSERT_EQUAL(nSlideCount, pDocument->GetSdPageCount(PageKind::Standard));
}
}

// A view that joins after the canvas page was deleted does not take a slide for the canvas page,
// although the view settings stored with the document, by the loading, say that it has one.
CPPUNIT_TEST_FIXTURE(SdTiledRenderingTest, testJoiningViewAfterCanvasPageDeleted)
{
    SdXImpressDocument* pXImpressDocument = createDoc("PresentationInfoTest.odp");
    pXImpressDocument->initializeForTiledRendering(cpo::uno::Sequence<beans::PropertyValue>());
    Scheduler::ProcessEventsToIdle();
    dispatchCommand(mxComponent, u".uno:InsertCanvasSlide"_ustr, {});
    Scheduler::ProcessEventsToIdle();

    saveAndReload(TestFilter::ODP);
    pXImpressDocument = dynamic_cast<SdXImpressDocument*>(mxComponent.get());
    CPPUNIT_ASSERT(pXImpressDocument);
    pXImpressDocument->initializeForTiledRendering(cpo::uno::Sequence<beans::PropertyValue>());
    Scheduler::ProcessEventsToIdle();
    checkJoiningViewAfterCanvasPageDeleted(mxComponent, pXImpressDocument);
}

// The same when the view settings stored with the document say that it has a canvas page because
// the document was saved after the canvas page was inserted, as an autosave does.
CPPUNIT_TEST_FIXTURE(SdTiledRenderingTest, testJoiningViewAfterSavedCanvasPageDeleted)
{
    SdXImpressDocument* pXImpressDocument = createDoc("PresentationInfoTest.odp");
    pXImpressDocument->initializeForTiledRendering(cpo::uno::Sequence<beans::PropertyValue>());
    Scheduler::ProcessEventsToIdle();
    dispatchCommand(mxComponent, u".uno:InsertCanvasSlide"_ustr, {});
    Scheduler::ProcessEventsToIdle();
    save(TestFilter::ODP);
    checkJoiningViewAfterCanvasPageDeleted(mxComponent, pXImpressDocument);
}

// Deleting the canvas page removes that page alone, even when other slides are selected too. A
// second request, made when the view no longer shows a canvas page, leaves the slides alone. Undo
// and redo of the deletion bring back and remove the canvas page together with its master page.
CPPUNIT_TEST_FIXTURE(SdTiledRenderingTest, testDeleteCanvasSlide)
{
    SdXImpressDocument* pXImpressDocument = createDoc("PresentationInfoTest.odp");
    pXImpressDocument->initializeForTiledRendering(cpo::uno::Sequence<beans::PropertyValue>());
    Scheduler::ProcessEventsToIdle();

    SdDrawDocument* pDocument = pXImpressDocument->GetDoc();
    const sal_uInt16 nSlideCount = pDocument->GetSdPageCount(PageKind::Standard);

    dispatchCommand(mxComponent, u".uno:InsertCanvasSlide"_ustr, {});
    Scheduler::ProcessEventsToIdle();
    CPPUNIT_ASSERT(pDocument->HasCanvasPage());
    CPPUNIT_ASSERT_EQUAL(sal_uInt16(nSlideCount + 1),
                         pDocument->GetSdPageCount(PageKind::Standard));

    // The first slide is selected as well as the canvas page on screen.
    pDocument->GetSdPage(1, PageKind::Standard)->SetSelected(true);
    Scheduler::ProcessEventsToIdle();

    const sal_uInt16 nMasterCount = pDocument->GetMasterSdPageCount(PageKind::Standard);

    dispatchCommand(mxComponent, u".uno:DeleteCanvasSlide"_ustr, {});
    Scheduler::ProcessEventsToIdle();
    CPPUNIT_ASSERT(!pDocument->HasCanvasPage());
    CPPUNIT_ASSERT_EQUAL(nSlideCount, pDocument->GetSdPageCount(PageKind::Standard));
    CPPUNIT_ASSERT_EQUAL(sal_uInt16(nMasterCount - 1),
                         pDocument->GetMasterSdPageCount(PageKind::Standard));

    dispatchCommand(mxComponent, u".uno:DeleteCanvasSlide"_ustr, {});
    Scheduler::ProcessEventsToIdle();
    CPPUNIT_ASSERT_EQUAL(nSlideCount, pDocument->GetSdPageCount(PageKind::Standard));

    // Undo brings back a working canvas page, with its master page.
    dispatchCommand(mxComponent, u".uno:Undo"_ustr, {});
    Scheduler::ProcessEventsToIdle();
    CPPUNIT_ASSERT(pDocument->HasCanvasPage());
    SdPage* pCanvasPage = pDocument->GetSdPage(0, PageKind::Standard);
    CPPUNIT_ASSERT(pCanvasPage->IsCanvasPage());
    CPPUNIT_ASSERT_EQUAL(sal_uInt16(nSlideCount + 1),
                         pDocument->GetSdPageCount(PageKind::Standard));
    CPPUNIT_ASSERT_EQUAL(nMasterCount, pDocument->GetMasterSdPageCount(PageKind::Standard));
    CPPUNIT_ASSERT(pCanvasPage->TRG_GetMasterPage().IsInserted());

    // Redo deletes the canvas page and its master page again.
    dispatchCommand(mxComponent, u".uno:Redo"_ustr, {});
    Scheduler::ProcessEventsToIdle();
    CPPUNIT_ASSERT(!pDocument->HasCanvasPage());
    CPPUNIT_ASSERT_EQUAL(nSlideCount, pDocument->GetSdPageCount(PageKind::Standard));
    CPPUNIT_ASSERT_EQUAL(sal_uInt16(nMasterCount - 1),
                         pDocument->GetMasterSdPageCount(PageKind::Standard));
}

// The canvas page joins the first section, and every other section keeps its slides.
CPPUNIT_TEST_FIXTURE(SdTiledRenderingTest, testInsertCanvasSlideKeepsSections)
{
    SdXImpressDocument* pXImpressDocument = createDoc("PresentationInfoTest.odp");
    pXImpressDocument->initializeForTiledRendering(cpo::uno::Sequence<beans::PropertyValue>());
    Scheduler::ProcessEventsToIdle();

    SdDrawDocument* pDocument = pXImpressDocument->GetDoc();
    CPPUNIT_ASSERT_GREATEREQUAL(sal_uInt16(2), pDocument->GetSdPageCount(PageKind::Standard));
    sd::SlideSectionManager& rSections = pDocument->GetSectionManager();
    rSections.AddSection(0, u"First"_ustr);
    rSections.AddSection(1, u"Second"_ustr);

    dispatchCommand(mxComponent, u".uno:InsertCanvasSlide"_ustr, {});
    Scheduler::ProcessEventsToIdle();

    CPPUNIT_ASSERT_EQUAL(sal_Int32(2), rSections.GetSectionCount());
    CPPUNIT_ASSERT_EQUAL(sal_Int32(0), rSections.GetSection(0).mnStartIndex);
    // The second section still starts at the slide it started at, now one position further on.
    CPPUNIT_ASSERT_EQUAL(sal_Int32(2), rSections.GetSection(1).mnStartIndex);

    dispatchCommand(mxComponent, u".uno:DeleteCanvasSlide"_ustr, {});
    Scheduler::ProcessEventsToIdle();

    CPPUNIT_ASSERT_EQUAL(sal_Int32(2), rSections.GetSectionCount());
    CPPUNIT_ASSERT_EQUAL(sal_Int32(0), rSections.GetSection(0).mnStartIndex);
    CPPUNIT_ASSERT_EQUAL(sal_Int32(1), rSections.GetSection(1).mnStartIndex);
}

// Inserting the canvas page is one undo step of the view that inserted it. Undo removes the canvas
// page with its master pages and gives the sections back their slides. Redo brings all of it back.
CPPUNIT_TEST_FIXTURE(SdTiledRenderingTest, testUndoInsertCanvasSlide)
{
    SdXImpressDocument* pXImpressDocument = createDoc("PresentationInfoTest.odp");
    pXImpressDocument->initializeForTiledRendering(cpo::uno::Sequence<beans::PropertyValue>());
    Scheduler::ProcessEventsToIdle();

    SdDrawDocument* pDocument = pXImpressDocument->GetDoc();
    const sal_uInt16 nSlideCount = pDocument->GetSdPageCount(PageKind::Standard);
    const sal_uInt16 nMasterCount = pDocument->GetMasterSdPageCount(PageKind::Standard);
    const sal_uInt16 nNotesMasterCount = pDocument->GetMasterSdPageCount(PageKind::Notes);
    sd::SlideSectionManager& rSections = pDocument->GetSectionManager();
    rSections.AddSection(0, u"First"_ustr);
    rSections.AddSection(1, u"Second"_ustr);
    SfxUndoManager* pUndoManager = pDocument->GetDocSh()->GetUndoManager();
    const size_t nUndoCount = pUndoManager->GetUndoActionCount();

    dispatchCommand(mxComponent, u".uno:InsertCanvasSlide"_ustr, {});
    Scheduler::ProcessEventsToIdle();
    CPPUNIT_ASSERT(pDocument->HasCanvasPage());

    // One undo step, owned by this view, so undoing it is no conflict with another user.
    CPPUNIT_ASSERT_EQUAL(nUndoCount + 1, pUndoManager->GetUndoActionCount());
    CPPUNIT_ASSERT_EQUAL(SfxViewShell::Current()->GetViewShellId(),
                         pUndoManager->GetUndoAction(0)->GetViewShellId());

    dispatchCommand(mxComponent, u".uno:Undo"_ustr, {});
    Scheduler::ProcessEventsToIdle();
    CPPUNIT_ASSERT(!pDocument->HasCanvasPage());
    CPPUNIT_ASSERT(!pDocument->GetSdPage(0, PageKind::Standard)->IsCanvasPage());
    CPPUNIT_ASSERT_EQUAL(nSlideCount, pDocument->GetSdPageCount(PageKind::Standard));
    CPPUNIT_ASSERT_EQUAL(nMasterCount, pDocument->GetMasterSdPageCount(PageKind::Standard));
    CPPUNIT_ASSERT_EQUAL(nNotesMasterCount, pDocument->GetMasterSdPageCount(PageKind::Notes));
    CPPUNIT_ASSERT_EQUAL(sal_Int32(1), rSections.GetSection(1).mnStartIndex);

    dispatchCommand(mxComponent, u".uno:Redo"_ustr, {});
    Scheduler::ProcessEventsToIdle();
    CPPUNIT_ASSERT(pDocument->HasCanvasPage());
    SdPage* pCanvasPage = pDocument->GetSdPage(0, PageKind::Standard);
    CPPUNIT_ASSERT(pCanvasPage->IsCanvasPage());
    CPPUNIT_ASSERT(pCanvasPage->TRG_GetMasterPage().IsInserted());
    CPPUNIT_ASSERT_EQUAL(sal_uInt16(nSlideCount + 1),
                         pDocument->GetSdPageCount(PageKind::Standard));
    CPPUNIT_ASSERT_EQUAL(sal_uInt16(nMasterCount + 1),
                         pDocument->GetMasterSdPageCount(PageKind::Standard));
    CPPUNIT_ASSERT_EQUAL(sal_Int32(2), rSections.GetSection(1).mnStartIndex);
}

// Notes with several paragraphs keep the paragraph breaks as newlines.
CPPUNIT_TEST_FIXTURE(SdTiledRenderingTest, testPresentationInfoNotesParagraphs)
{
    SdXImpressDocument* pXImpressDocument = createDoc("PresentationInfoNotes.fodp");
    pXImpressDocument->initializeForTiledRendering(cpo::uno::Sequence<beans::PropertyValue>());

    Scheduler::ProcessEventsToIdle();

    std::string aString = pXImpressDocument->getPresentationInfo();

    boost::property_tree::ptree aTree;
    std::stringstream aStream(aString);
    boost::property_tree::read_json(aStream, aTree);

    const boost::property_tree::ptree& rChild = child_at(aTree, "slides", 0);
    CPPUNIT_ASSERT_EQUAL(std::string("First notes paragraph\nSecond notes paragraph\n"
                                     "Plain and bold words\n"
                                     "First bullet item\nSecond bullet item\n"
                                     "First numbered item\nSecond numbered item\n"
                                     "Roman item\nClosing plain paragraph\n"
                                     "Nested bullet item\nOuter numbered item"),
                         rChild.get_child("notes").get_value<std::string>());
}

// Notes are also offered as an HTML fragment, so that a presenter view can show the bullet list
// and the character formatting of the notes.
CPPUNIT_TEST_FIXTURE(SdTiledRenderingTest, testPresentationInfoNotesHtml)
{
    SdXImpressDocument* pXImpressDocument = createDoc("PresentationInfoNotes.fodp");
    pXImpressDocument->initializeForTiledRendering(cpo::uno::Sequence<beans::PropertyValue>());

    Scheduler::ProcessEventsToIdle();

    std::string aString = pXImpressDocument->getPresentationInfo();

    boost::property_tree::ptree aTree;
    std::stringstream aStream(aString);
    boost::property_tree::read_json(aStream, aTree);

    const boost::property_tree::ptree& rChild = child_at(aTree, "slides", 0);
    CPPUNIT_ASSERT(has_child(rChild, "notesHtml"));
    std::string aNotesHtml = rChild.get_child("notesHtml").get_value<std::string>();

    // The plain paragraphs come out as paragraph elements.
    CPPUNIT_ASSERT(aNotesHtml.find("<p>First notes paragraph</p>") != std::string::npos);
    CPPUNIT_ASSERT(aNotesHtml.find("<p>Second notes paragraph</p>") != std::string::npos);

    // A bold run inside a paragraph comes out as a bold element.
    CPPUNIT_ASSERT(aNotesHtml.find("<b>bold</b>") != std::string::npos);

    // The two bullet items come out as list items inside an unnumbered list element.
    CPPUNIT_ASSERT(aNotesHtml.find("<ul>") != std::string::npos);
    CPPUNIT_ASSERT(aNotesHtml.find("<li>First bullet item</li>") != std::string::npos);
    CPPUNIT_ASSERT(aNotesHtml.find("<li>Second bullet item</li>") != std::string::npos);

    // The two numbered items come out as list items inside a numbered list element.
    CPPUNIT_ASSERT(aNotesHtml.find("<ol>") != std::string::npos);
    CPPUNIT_ASSERT(aNotesHtml.find("<li>First numbered item</li>") != std::string::npos);
    CPPUNIT_ASSERT(aNotesHtml.find("<li>Second numbered item</li>") != std::string::npos);

    // A roman numbering comes out as the type attribute of the numbered list element.
    CPPUNIT_ASSERT(aNotesHtml.find("<ol type=\"i\">") != std::string::npos);
    CPPUNIT_ASSERT(aNotesHtml.find("<li>Roman item</li>") != std::string::npos);

    // The bullet list closes before the decimal list opens, the decimal list closes before the
    // roman list opens, and the roman list closes before the paragraph that follows it, so every
    // list holds only the items of its own numbering.
    size_t nBulletListEnd = aNotesHtml.find("</ul>");
    size_t nDecimalListStart = aNotesHtml.find("<ol>");
    size_t nDecimalListEnd = aNotesHtml.find("</ol>");
    size_t nRomanListStart = aNotesHtml.find("<ol type=\"i\">");
    size_t nRomanListEnd = aNotesHtml.find("</ol>", nRomanListStart);
    size_t nClosingParagraph = aNotesHtml.find("<p>Closing plain paragraph</p>");
    CPPUNIT_ASSERT(nBulletListEnd != std::string::npos);
    CPPUNIT_ASSERT(nClosingParagraph != std::string::npos);
    CPPUNIT_ASSERT(nBulletListEnd < nDecimalListStart);
    CPPUNIT_ASSERT(nDecimalListEnd < nRomanListStart);
    CPPUNIT_ASSERT(nRomanListEnd < nClosingParagraph);

    // A list that starts one level deeper than any open list opens one element per level, each
    // taking the numbering format of its own level: a numbered outer element around a bullet
    // inner element. The outer item that follows lands in that same numbered element, after the
    // inner list has closed.
    size_t nOuterListStart = aNotesHtml.find("<ol>", nClosingParagraph);
    size_t nInnerListStart = aNotesHtml.find("<ul>", nClosingParagraph);
    size_t nNestedItem = aNotesHtml.find("<li>Nested bullet item</li>");
    size_t nInnerListEnd = aNotesHtml.find("</ul>", nNestedItem);
    size_t nOuterItem = aNotesHtml.find("<li>Outer numbered item</li>");
    size_t nOuterListEnd = aNotesHtml.find("</ol>", nOuterItem);
    CPPUNIT_ASSERT(nOuterListStart != std::string::npos);
    CPPUNIT_ASSERT(nOuterListEnd != std::string::npos);
    CPPUNIT_ASSERT(nOuterListStart < nInnerListStart);
    CPPUNIT_ASSERT(nInnerListStart < nNestedItem);
    CPPUNIT_ASSERT(nNestedItem < nInnerListEnd);
    CPPUNIT_ASSERT(nInnerListEnd < nOuterItem);
    CPPUNIT_ASSERT(nOuterItem < nOuterListEnd);
}

// A video that loops in the document also loops in the slideshow, and keeps its sound.
CPPUNIT_TEST_FIXTURE(SdTiledRenderingTest, testPresentationInfoVideoLoop)
{
    SdXImpressDocument* pXImpressDocument = createDoc("video-loop.pptx");
    Scheduler::ProcessEventsToIdle();

    boost::property_tree::ptree aTree;
    readJSON(aTree, pXImpressDocument->getPresentationInfo());

    const boost::property_tree::ptree& rVideo = child_at(child_at(aTree, "slides", 0), "videos", 0);
    CPPUNIT_ASSERT(rVideo.get<bool>("loop"));
    CPPUNIT_ASSERT(!rVideo.get<bool>("mute"));
}

// A slide with a background of its own shows it in place of the background video of its master
// page, in the editing view and in the slideshow. The other slide with that master page shows the
// video.
CPPUNIT_TEST_FIXTURE(SdTiledRenderingTest, testOwnBackgroundInPlaceOfVideoBackground)
{
    SdXImpressDocument* pXImpressDocument = createDoc("2slides.odp");
    dispatchCommand(mxComponent, u".uno:InsertVideoBackground"_ustr,
                    { comphelper::makePropertyValue(
                        u"FileName"_ustr,
                        m_directories.getURLFromSrc(u"/sd/qa/unit/data/video-320x240.webm")) });
    SdPage* pFirstSlide
        = pXImpressDocument->GetDocShell()->GetDoc()->GetSdPage(0, PageKind::Standard);
    pFirstSlide->getSdrPageProperties().PutItem(XFillStyleItem(drawing::FillStyle_SOLID));
    pFirstSlide->getSdrPageProperties().PutItem(XFillColorItem(OUString(), COL_LIGHTRED));
    Scheduler::ProcessEventsToIdle();

    boost::property_tree::ptree aTree;
    readJSON(aTree, pXImpressDocument->getPresentationInfo());
    CPPUNIT_ASSERT_EQUAL(size_t(0), child_at(aTree, "slides", 0).get_child("masterVideos").size());
    CPPUNIT_ASSERT_EQUAL(size_t(1), child_at(aTree, "slides", 1).get_child("masterVideos").size());

    pXImpressDocument->setPart(0);
    Scheduler::ProcessEventsToIdle();
    assertTilePixelColor(pXImpressDocument, 100, 100, COL_LIGHTRED);
}

// A slide shows its own fill whether the master background is shown or not, and the blue master
// fill only while it is shown.
CPPUNIT_TEST_FIXTURE(SdTiledRenderingTest, testMasterBackgroundVisibility)
{
    SdXImpressDocument* pXImpressDocument = createDoc("master-background-visibility.fodp");
    SdDrawDocument* pDocument = pXImpressDocument->GetDocShell()->GetDoc();
    const Color aExpected[] = { COL_LIGHTBLUE, COL_LIGHTRED, COL_LIGHTRED, COL_WHITE };
    for (sal_uInt16 nPart = 0; nPart < 4; ++nPart)
    {
        pXImpressDocument->setPart(nPart);
        Scheduler::ProcessEventsToIdle();
        assertTilePixelColor(pXImpressDocument, 100, 100, aExpected[nPart]);
        CPPUNIT_ASSERT_EQUAL(aExpected[nPart], pDocument->GetSdPage(nPart, PageKind::Standard)
                                                   ->GetPageBackgroundColor(COL_WHITE));
    }
}

// The command replaces the own fill of a slide with the master fill. On a slide that uses the
// master fill it switches between no background and the master fill.
CPPUNIT_TEST_FIXTURE(SdTiledRenderingTest, testMasterBackgroundToggle)
{
    SdXImpressDocument* pXImpressDocument = createDoc("master-background-visibility.fodp");

    pXImpressDocument->setPart(1);
    dispatchCommand(mxComponent, u".uno:DisplayMasterBackground"_ustr, {});
    Scheduler::ProcessEventsToIdle();
    assertTilePixelColor(pXImpressDocument, 100, 100, COL_LIGHTBLUE);

    pXImpressDocument->setPart(0);
    dispatchCommand(mxComponent, u".uno:DisplayMasterBackground"_ustr, {});
    Scheduler::ProcessEventsToIdle();
    assertTilePixelColor(pXImpressDocument, 100, 100, COL_WHITE);

    dispatchCommand(mxComponent, u".uno:DisplayMasterBackground"_ustr, {});
    Scheduler::ProcessEventsToIdle();
    assertTilePixelColor(pXImpressDocument, 100, 100, COL_LIGHTBLUE);
}

// The slideshow gets the background of a slide that hides the master background but has a fill
// of its own, and no background for one that has none.
CPPUNIT_TEST_FIXTURE(SdTiledRenderingTest, testPresentationInfoMasterBackgroundHidden)
{
    SdXImpressDocument* pXImpressDocument = createDoc("master-background-visibility.fodp");
    Scheduler::ProcessEventsToIdle();

    boost::property_tree::ptree aTree;
    readJSON(aTree, pXImpressDocument->getPresentationInfo());

    const boost::property_tree::ptree& rOwnFill = child_at(aTree, "slides", 2);
    CPPUNIT_ASSERT(rOwnFill.get<bool>("background.isCustom"));
    CPPUNIT_ASSERT_EQUAL(std::string("FF0000FF"),
                         rOwnFill.get<std::string>("background.fillColor"));

    CPPUNIT_ASSERT(!child_at(aTree, "slides", 3).get_child_optional("background"));

    // A gradient fill of the slide is named as its own background, without a single color.
    const boost::property_tree::ptree& rOwnGradient = child_at(aTree, "slides", 4);
    CPPUNIT_ASSERT(rOwnGradient.get<bool>("background.isCustom"));
    CPPUNIT_ASSERT(!rOwnGradient.get_child_optional("background.fillColor"));
}

// The node of an effect that plays letter by letter names its target and the title of the target,
// and gives the delay between the letters in seconds.
CPPUNIT_TEST_FIXTURE(SdTiledRenderingTest, testPresentationInfoIterate)
{
    SdXImpressDocument* pXImpressDocument = createDoc("PresentationInfoIterate.fodp");
    Scheduler::ProcessEventsToIdle();

    boost::property_tree::ptree aTree;
    readJSON(aTree, pXImpressDocument->getPresentationInfo());

    const boost::property_tree::ptree& rRoot
        = child_at(aTree, "slides", 0).get_child("animations").get_child("root");
    const boost::property_tree::ptree* pIterate = findAnimationNode(rRoot, "Iterate");
    CPPUNIT_ASSERT(pIterate);
    CPPUNIT_ASSERT(!pIterate->get<std::string>("targetElement").empty());
    CPPUNIT_ASSERT_EQUAL(std::string("Iterated text"), pIterate->get<std::string>("title"));
    CPPUNIT_ASSERT_EQUAL(std::string("0.1s"), pIterate->get<std::string>("iterateInterval"));
}

// An effect on a font attribute carries its value: the weight as the FontWeight number, the
// slant and underline by name, the family name, and the size relative to the text's.
CPPUNIT_TEST_FIXTURE(SdTiledRenderingTest, testPresentationInfoFontEffects)
{
    SdXImpressDocument* pXImpressDocument = createDoc("PresentationInfoFontEffects.fodp");
    Scheduler::ProcessEventsToIdle();

    boost::property_tree::ptree aTree;
    readJSON(aTree, pXImpressDocument->getPresentationInfo());

    const boost::property_tree::ptree& rRoot
        = child_at(aTree, "slides", 0).get_child("animations").get_child("root");
    std::map<std::string, std::string> aValues;
    std::function<void(const boost::property_tree::ptree&)> collectValues
        = [&](const boost::property_tree::ptree& rNode) {
              if (auto oAttribute = rNode.get_optional<std::string>("attributeName"))
                  aValues[*oAttribute] = rNode.get<std::string>("to", "");
              if (auto oChildren = rNode.get_child_optional("children"))
                  for (const auto& rChild : *oChildren)
                      collectValues(rChild.second);
          };
    collectValues(rRoot);

    CPPUNIT_ASSERT_EQUAL(std::string("8"), aValues["CharWeight"]);
    CPPUNIT_ASSERT_EQUAL(std::string("italic"), aValues["CharPosture"]);
    CPPUNIT_ASSERT_EQUAL(std::string("solid"), aValues["CharUnderline"]);
    CPPUNIT_ASSERT_EQUAL(std::string("Liberation Serif"), aValues["CharFontName"]);
    CPPUNIT_ASSERT_EQUAL(std::string("1.5"), aValues["CharHeight"]);
}

// An effect that pauses or resumes a video carries its command and target.
CPPUNIT_TEST_FIXTURE(SdTiledRenderingTest, testPresentationInfoCommand)
{
    SdXImpressDocument* pXImpressDocument = createDoc("PresentationInfoCommand.fodp");
    Scheduler::ProcessEventsToIdle();

    boost::property_tree::ptree aTree;
    readJSON(aTree, pXImpressDocument->getPresentationInfo());

    const boost::property_tree::ptree& rRoot
        = child_at(aTree, "slides", 0).get_child("animations").get_child("root");
    const boost::property_tree::ptree* pCommand = findAnimationNode(rRoot, "Command");
    CPPUNIT_ASSERT(pCommand);
    CPPUNIT_ASSERT_EQUAL(std::string("TogglePause"), pCommand->get<std::string>("command"));

    SdPage* pSlide = pXImpressDocument->GetDoc()->GetSdPage(0, PageKind::Standard);
    CPPUNIT_ASSERT_EQUAL(std::to_string(pSlide->GetObj(0)->GetUniqueID()),
                         pCommand->get<std::string>("targetElement"));
}

// A video carries the id of its shape, the target of an effect on it. A play command carries
// its start time.
CPPUNIT_TEST_FIXTURE(SdTiledRenderingTest, testPresentationInfoVideoId)
{
    SdXImpressDocument* pXImpressDocument = createDoc("video-loop.pptx");
    Scheduler::ProcessEventsToIdle();

    boost::property_tree::ptree aTree;
    readJSON(aTree, pXImpressDocument->getPresentationInfo());

    SdPage* pSlide = pXImpressDocument->GetDoc()->GetSdPage(0, PageKind::Standard);
    SdrObject* pMedia = nullptr;
    for (size_t nObject = 0; nObject < pSlide->GetObjCount(); ++nObject)
        if (pSlide->GetObj(nObject)->GetObjIdentifier() == SdrObjKind::Media)
            pMedia = pSlide->GetObj(nObject);
    CPPUNIT_ASSERT(pMedia);
    const std::string aId(std::to_string(pMedia->GetUniqueID()));

    const boost::property_tree::ptree& rVideo = child_at(child_at(aTree, "slides", 0), "videos", 0);
    CPPUNIT_ASSERT_EQUAL(aId, rVideo.get<std::string>("id"));

    const boost::property_tree::ptree& rRoot
        = child_at(aTree, "slides", 0).get_child("animations").get_child("root");
    const boost::property_tree::ptree* pPlay = findAnimationNode(rRoot, "Command");
    CPPUNIT_ASSERT(pPlay);
    CPPUNIT_ASSERT_EQUAL(std::string("Play"), pPlay->get<std::string>("command"));
    CPPUNIT_ASSERT_EQUAL(aId, pPlay->get<std::string>("targetElement"));
    CPPUNIT_ASSERT_EQUAL(0.0, pPlay->get<double>("mediaTime"));
}

CPPUNIT_TEST_FIXTURE(SdTiledRenderingTest, testA11yPresentationInfo)
{
    SdXImpressDocument* pXImpressDocument = createDoc("PresentationInfoTest.odp");
    pXImpressDocument->initializeForTiledRendering(cpo::uno::Sequence<beans::PropertyValue>());

    Scheduler::ProcessEventsToIdle();

    std::string aPresentInfo = pXImpressDocument->getPresentationInfo(true);

    boost::property_tree::ptree aTree;
    std::stringstream aStream(aPresentInfo);
    boost::property_tree::read_json(aStream, aTree);

    CPPUNIT_ASSERT_EQUAL(size_t(5),  aTree.get_child("slides").size());

    // Slide Index 0
    {
        const boost::property_tree::ptree& rChild = child_at(aTree, "slides", 0);
        CPPUNIT_ASSERT_EQUAL(0, rChild.get_child("index").get_value<int>());
        CPPUNIT_ASSERT_EQUAL(false, rChild.get_child("empty").get_value<bool>());

        CPPUNIT_ASSERT(rChild.get_child("a11y").get_value<std::string>().length() > 0);
        CPPUNIT_ASSERT(rChild.get_child("transitionLabel").get_value<std::string>().length() > 0);
    }
}

namespace
{
std::string GetSlideHash(SdXImpressDocument* pDoc, sal_Int32 nSlideNumber)
{
    try
    {
        rtl::Reference<SdDrawPagesAccess> xDrawPages = pDoc->getSdDrawPages();
        SdGenericDrawPage* pSlide(xDrawPages->getSdDrawPageByIndex(nSlideNumber));
        if (pSlide)
        {
            return GetInterfaceHash(cppu::getXWeak(pSlide));
        }
    }
    catch (cpo::uno::Exception&)
    {
        CPPUNIT_FAIL("SdXImpressDocument::createKitSlideRenderer: failed");
    }
    return {};
}

class SlideRendererChecker
{
private:
    SdXImpressDocument* mpXImpressDocument;
    sal_Int32 mnViewWidth;
    sal_Int32 mnViewHeight;
    sal_Int32 mnSlideNumber;
    int mnImageFileStep;

public:
    SlideRendererChecker(SdXImpressDocument* pXImpressDocument,
                         sal_Int32 nSlideNumber, sal_Int32 nViewWidth, sal_Int32 nViewHeight,
                         bool bRenderBackground = true, bool bRenderMasterPage = true)
        : mpXImpressDocument(pXImpressDocument)
        , mnViewWidth(nViewWidth)
        , mnViewHeight(nViewHeight)
        , mnSlideNumber(nSlideNumber)
        , mnImageFileStep(0)
    {
        CPPUNIT_ASSERT(mpXImpressDocument);
        SdDrawDocument* pDoc = mpXImpressDocument->GetDoc();
        CPPUNIT_ASSERT(pDoc);
        SdPage* pPage = pDoc->GetSdPage(sal_uInt16(mnSlideNumber), PageKind::Standard);
        CPPUNIT_ASSERT(pPage);

        std::string sHash = GetSlideHash(mpXImpressDocument, mnSlideNumber);
        CPPUNIT_ASSERT(mpXImpressDocument->createSlideRenderer(
            OString(sHash), mnSlideNumber, mnViewWidth, mnViewHeight, bRenderBackground,
            bRenderMasterPage));
    }

    void checkSlideSize(sal_Int32 nViewWidth, sal_Int32 nViewHeight) const
    {
        CPPUNIT_ASSERT_EQUAL(nViewWidth, mnViewWidth);
        CPPUNIT_ASSERT_EQUAL(nViewHeight, mnViewHeight);
    }

    void checkBackgroundLayer()
    {
        std::vector<sal_uInt8> pBuffer(mnViewWidth * mnViewHeight * 4);
        bool bIsBitmapLayer = false;
        double dScale = 1.0;
        std::string aJson;
        CPPUNIT_ASSERT(
            !mpXImpressDocument->renderNextSlideLayer(pBuffer.data(), bIsBitmapLayer, dScale, aJson));
        debugWriteImageToFile(mnImageFileStep++, pBuffer, mnViewWidth, mnViewHeight,
                              aJson.c_str());

        boost::property_tree::ptree aTree;
        readJSON(aTree, aJson);

        CPPUNIT_ASSERT_EQUAL(std::string("Background"),
                             aTree.get_child("group").get_value<std::string>());
        CPPUNIT_ASSERT_EQUAL(0, aTree.get_child("index").get_value<int>());
        CPPUNIT_ASSERT_EQUAL(std::string("bitmap"),
                             aTree.get_child("type").get_value<std::string>());
        CPPUNIT_ASSERT_EQUAL(true, has_child(aTree, "content"));
    }

    void checkTextFieldLayer(int nIndex, const std::string& rTextFieldType)
    {
        const std::string sMsg
            = "TextField Layer Type: " + rTextFieldType + " Index: " + std::to_string(nIndex);

        std::vector<sal_uInt8> pBuffer(mnViewWidth * mnViewHeight * 4);
        bool bIsBitmapLayer = false;
        double dScale = 1.0;
        std::string aJson;
        CPPUNIT_ASSERT_MESSAGE(
            sMsg, !mpXImpressDocument->renderNextSlideLayer(pBuffer.data(), bIsBitmapLayer, dScale, aJson));
        CPPUNIT_ASSERT_MESSAGE(sMsg, bIsBitmapLayer);

        debugWriteImageToFile(mnImageFileStep++, pBuffer, mnViewWidth, mnViewHeight,
                              aJson.c_str());

        boost::property_tree::ptree aTree;
        readJSON(aTree, aJson);

        CPPUNIT_ASSERT_EQUAL_MESSAGE(sMsg, std::string("TextFields"),
                                     aTree.get_child("group").get_value<std::string>());

        CPPUNIT_ASSERT_EQUAL_MESSAGE(sMsg, std::string("TextFields"),
                                     aTree.get_child("group").get_value<std::string>());
        CPPUNIT_ASSERT_EQUAL_MESSAGE(sMsg, nIndex, aTree.get_child("index").get_value<int>());
        CPPUNIT_ASSERT_EQUAL_MESSAGE(sMsg, true, has_child(aTree, "content"));
        {
            auto aContentChild = aTree.get_child("content");
            CPPUNIT_ASSERT_EQUAL_MESSAGE(sMsg, rTextFieldType,
                                         aContentChild.get_child("type").get_value<std::string>());
            CPPUNIT_ASSERT_EQUAL_MESSAGE(sMsg, true, has_child(aContentChild, "content"));
            auto aContentChildChild = aContentChild.get_child("content");
            CPPUNIT_ASSERT_EQUAL_MESSAGE(
                sMsg, std::string("%IMAGETYPE%"),
                aContentChildChild.get_child("type").get_value<std::string>());
            CPPUNIT_ASSERT_EQUAL_MESSAGE(
                sMsg, std::string("%IMAGECHECKSUM%"),
                aContentChildChild.get_child("checksum").get_value<std::string>());
        }
    }

    void checkPlaceholderLayer(int nIndex, const std::string& rTextFieldType)
    {
        const std::string sMsg
            = "Placeholder Layer Type: " + rTextFieldType + " Index: " + std::to_string(nIndex);

        std::vector<sal_uInt8> pBuffer(mnViewWidth * mnViewHeight * 4);
        bool bIsBitmapLayer = true;
        double dScale = 1.0;
        std::string aJson;
        CPPUNIT_ASSERT_MESSAGE(
            sMsg, !mpXImpressDocument->renderNextSlideLayer(pBuffer.data(), bIsBitmapLayer, dScale, aJson));
        CPPUNIT_ASSERT_MESSAGE(sMsg, !bIsBitmapLayer);

        boost::property_tree::ptree aTree;
        readJSON(aTree, aJson);

        CPPUNIT_ASSERT_EQUAL_MESSAGE(sMsg, std::string("MasterPage"),
                                     aTree.get_child("group").get_value<std::string>());
        CPPUNIT_ASSERT_EQUAL_MESSAGE(sMsg, nIndex, aTree.get_child("index").get_value<int>());
        CPPUNIT_ASSERT_EQUAL_MESSAGE(sMsg, std::string("placeholder"),
                                     aTree.get_child("type").get_value<std::string>());
        CPPUNIT_ASSERT_EQUAL_MESSAGE(sMsg, true, has_child(aTree, "content"));
        {
            auto aContentChild = aTree.get_child("content");
            CPPUNIT_ASSERT_EQUAL_MESSAGE(sMsg, rTextFieldType,
                                         aContentChild.get_child("type").get_value<std::string>());
        }
    }

    void checkPageLayer(int nIndex, const std::string& rGroup, bool bIsAnimated = false,
                        std::vector<sal_uInt8>* pLayerBuffer = nullptr)
    {
        const std::string sMsg = rGroup + " Layer Index: " + std::to_string(nIndex);

        std::vector<sal_uInt8> pBuffer(mnViewWidth * mnViewHeight * 4);
        bool bIsBitmapLayer = false;
        double dScale = 1.0;
        std::string aJson;
        CPPUNIT_ASSERT_MESSAGE(
            sMsg, !mpXImpressDocument->renderNextSlideLayer(pBuffer.data(), bIsBitmapLayer, dScale, aJson));
        CPPUNIT_ASSERT_MESSAGE(sMsg, bIsBitmapLayer);

        debugWriteImageToFile(mnImageFileStep++, pBuffer, mnViewWidth, mnViewHeight,
                              aJson.c_str());

        if (pLayerBuffer)
            *pLayerBuffer = pBuffer;

        boost::property_tree::ptree aTree;
        readJSON(aTree, aJson);

        CPPUNIT_ASSERT_EQUAL_MESSAGE(sMsg, rGroup,
                                     aTree.get_child("group").get_value<std::string>());
        CPPUNIT_ASSERT_EQUAL_MESSAGE(sMsg, nIndex, aTree.get_child("index").get_value<int>());

        if (!bIsAnimated)
        {
            CPPUNIT_ASSERT_EQUAL_MESSAGE(sMsg, std::string("bitmap"),
                                         aTree.get_child("type").get_value<std::string>());
            CPPUNIT_ASSERT_EQUAL_MESSAGE(sMsg, true, has_child(aTree, "content"));
        }
        else
        {
            CPPUNIT_ASSERT_EQUAL_MESSAGE(sMsg, std::string("animated"),
                                         aTree.get_child("type").get_value<std::string>());
            CPPUNIT_ASSERT_EQUAL_MESSAGE(sMsg, true, has_child(aTree, "content"));

            auto aContentChild = aTree.get_child("content");
            CPPUNIT_ASSERT_EQUAL_MESSAGE(sMsg, true, has_child(aContentChild, "hash"));
            CPPUNIT_ASSERT_EQUAL_MESSAGE(sMsg, true, has_child(aContentChild, "initVisible"));
            CPPUNIT_ASSERT_EQUAL_MESSAGE(sMsg, std::string("bitmap"),
                                         aContentChild.get_child("type").get_value<std::string>());
            CPPUNIT_ASSERT_EQUAL_MESSAGE(sMsg, true, has_child(aContentChild, "content"));

            auto aContentChildChild = aContentChild.get_child("content");
            CPPUNIT_ASSERT_EQUAL_MESSAGE(
                sMsg, std::string("%IMAGETYPE%"),
                aContentChildChild.get_child("type").get_value<std::string>());
            CPPUNIT_ASSERT_EQUAL_MESSAGE(
                sMsg, std::string("%IMAGECHECKSUM%"),
                aContentChildChild.get_child("checksum").get_value<std::string>());
        }
    }

    void checkFinalEmptyLayer()
    {
        std::vector<sal_uInt8> pBuffer(mnViewWidth * mnViewHeight * 4);
        bool bIsBitmapLayer = false;
        double dScale = 1.0;
        std::string aJson;
        CPPUNIT_ASSERT(
            mpXImpressDocument->renderNextSlideLayer(pBuffer.data(), bIsBitmapLayer, dScale, aJson));
        CPPUNIT_ASSERT(aJson.empty());
    }
};
} // end anonymous ns

// A video is drawn at its place in the stacking order of the slide, so its shape has a layer of
// its own, which names the video.
CPPUNIT_TEST_FIXTURE(SdTiledRenderingTest, testSlideshowLayerOfVideo)
{
    SdXImpressDocument* pXImpressDocument = createDoc("video-loop.pptx");
    Scheduler::ProcessEventsToIdle();

    boost::property_tree::ptree aInfo;
    readJSON(aInfo, pXImpressDocument->getPresentationInfo());
    const std::string aVideoId
        = child_at(child_at(aInfo, "slides", 0), "videos", 0).get<std::string>("id");

    sal_Int32 nViewWidth = 2000;
    sal_Int32 nViewHeight = 2000;
    CPPUNIT_ASSERT(pXImpressDocument->createSlideRenderer(
        OString(GetSlideHash(pXImpressDocument, 0)), 0, nViewWidth, nViewHeight, true, true));

    int nVideoLayers = 0;
    bool bDone = false;
    while (!bDone)
    {
        std::vector<sal_uInt8> aBuffer(nViewWidth * nViewHeight * 4);
        bool bIsBitmapLayer = false;
        double fScale = 1.0;
        std::string aJson;
        bDone = pXImpressDocument->renderNextSlideLayer(aBuffer.data(), bIsBitmapLayer, fScale,
                                                        aJson);
        if (aJson.empty())
            continue;
        boost::property_tree::ptree aLayer;
        readJSON(aLayer, aJson);
        if (aLayer.get<std::string>("videoId", "") == aVideoId)
            ++nVideoLayers;
    }
    CPPUNIT_ASSERT_EQUAL(1, nVideoLayers);
}

// A video on the master page is listed apart from the videos of the slide, and the master page
// layer of its shape names it.
CPPUNIT_TEST_FIXTURE(SdTiledRenderingTest, testSlideshowMasterPageVideo)
{
    SdXImpressDocument* pXImpressDocument = createDoc("SlideRenderingTest.odp");
    sd::ViewShell* pViewShell = pXImpressDocument->GetDocShell()->GetViewShell();
    SdrPage& rMasterPage = pViewShell->GetActualPage()->TRG_GetMasterPage();
    rtl::Reference<SdrMediaObj> xVideo(
        new SdrMediaObj(rMasterPage.getSdrModelFromSdrPage(), tools::Rectangle(0, 0, 2000, 2000)));
    rMasterPage.InsertObject(xVideo.get(), 0);
    Scheduler::ProcessEventsToIdle();

    boost::property_tree::ptree aInfo;
    readJSON(aInfo, pXImpressDocument->getPresentationInfo());
    const boost::property_tree::ptree& rSlide = child_at(aInfo, "slides", 0);
    CPPUNIT_ASSERT(rSlide.get_child("videos").empty());
    const std::string aVideoId = child_at(rSlide, "masterVideos", 0).get<std::string>("id");

    sal_Int32 nViewWidth = 2000;
    sal_Int32 nViewHeight = 2000;
    CPPUNIT_ASSERT(pXImpressDocument->createSlideRenderer(
        OString(GetSlideHash(pXImpressDocument, 0)), 0, nViewWidth, nViewHeight, true, true));

    int nVideoLayers = 0;
    bool bDone = false;
    while (!bDone)
    {
        std::vector<sal_uInt8> aBuffer(nViewWidth * nViewHeight * 4);
        bool bIsBitmapLayer = false;
        double fScale = 1.0;
        std::string aJson;
        bDone = pXImpressDocument->renderNextSlideLayer(aBuffer.data(), bIsBitmapLayer, fScale,
                                                        aJson);
        if (aJson.empty())
            continue;
        boost::property_tree::ptree aLayer;
        readJSON(aLayer, aJson);
        if (aLayer.get<std::string>("videoId", "") == aVideoId)
        {
            CPPUNIT_ASSERT_EQUAL(std::string("MasterPage"), aLayer.get<std::string>("group"));
            ++nVideoLayers;
        }
    }
    CPPUNIT_ASSERT_EQUAL(1, nVideoLayers);
}

namespace
{
/// A small image written to a temporary file, the way a poster uploaded by a client arrives.
/// The caller removes the file.
OUString writePosterFile(Color aColor)
{
    Bitmap aBitmap(Size(4, 4), vcl::PixelFormat::N24_BPP);
    aBitmap.Erase(aColor);
    utl::TempFileNamed aFile(u"", true, u".png");
    SvFileStream aStream(aFile.GetURL(), StreamMode::WRITE | StreamMode::TRUNC);
    vcl::PngImageWriter aWriter(aStream);
    CPPUNIT_ASSERT(aWriter.write(aBitmap));
    return aFile.GetURL();
}

/// The arguments of the command that gives a video shape its preview image.
uno::Sequence<beans::PropertyValue> videoPosterArguments(const OUString& rFileURL,
                                                         sal_uInt64 nObjectId)
{
    return comphelper::InitPropertySequence(
        { { u"FileName"_ustr, uno::Any(rFileURL) },
          { u"ObjectId"_ustr, uno::Any(OUString::number(nObjectId)) } });
}

/// Whether one of the invalidations the view got covers the shape, in the twips of the tiles.
bool isAreaInvalidated(const SdTestViewCallback& rView, const SdrObject& rObject)
{
    const tools::Rectangle aArea
        = o3tl::convert(rObject.GetCurrentBoundRect(), o3tl::Length::mm100, o3tl::Length::twip);
    return std::any_of(rView.m_aInvalidations.begin(), rView.m_aInvalidations.end(),
                       [&aArea](const tools::Rectangle& rInvalidation)
                       { return rInvalidation.Contains(aArea); });
}
}

// A client sends the preview image of a video, and the video keeps the first one it is given.
// The preview is saved with the video, so the document is modified. It is derived data, so it
// leaves the undo list alone. Every view hears that the presentation info changed.
CPPUNIT_TEST_FIXTURE(SdTiledRenderingTest, testSetVideoPoster)
{
    SdXImpressDocument* pXImpressDocument = createDoc("SlideRenderingTest.odp");
    SdTestViewCallback aView;
    sd::ViewShell* pViewShell = pXImpressDocument->GetDocShell()->GetViewShell();
    SdPage* pPage = pViewShell->GetActualPage();
    rtl::Reference<SdrMediaObj> xVideo(
        new SdrMediaObj(pPage->getSdrModelFromSdrPage(), tools::Rectangle(0, 0, 2000, 2000)));
    pPage->InsertObject(xVideo.get(), 0);
    Scheduler::ProcessEventsToIdle();
    pXImpressDocument->GetDocShell()->SetModified(false);
    const size_t nUndoActions = pXImpressDocument->GetDoc()->GetUndoManager()->GetUndoActionCount();

    boost::property_tree::ptree aInfo;
    readJSON(aInfo, pXImpressDocument->getPresentationInfo());
    const boost::property_tree::ptree& rVideo = child_at(child_at(aInfo, "slides", 0), "videos", 0);
    CPPUNIT_ASSERT_EQUAL(std::to_string(xVideo->GetUniqueID()), rVideo.get<std::string>("id"));
    CPPUNIT_ASSERT(!rVideo.get<bool>("hasPoster"));

    const int nInfoChanges = aView.m_nPresentationInfoChanged;
    aView.m_aInvalidations.clear();
    aView.m_aWholePartInvalidations.clear();
    const OUString aFirstFile = writePosterFile(COL_RED);
    dispatchCommand(mxComponent, u".uno:SetVideoPoster"_ustr,
                    videoPosterArguments(aFirstFile, xVideo->GetUniqueID()));
    Scheduler::ProcessEventsToIdle();

    const Graphic& rPoster = xVideo->getMediaProperties().getGraphic();
    CPPUNIT_ASSERT(!rPoster.IsNone());
    CPPUNIT_ASSERT_EQUAL(COL_RED, rPoster.GetBitmap().GetPixelColor(0, 0));
    // The file belongs to whoever staged it, so it stays where it is.
    osl::File aPosterFile(aFirstFile);
    CPPUNIT_ASSERT_EQUAL(osl::FileBase::E_None, aPosterFile.open(osl_File_OpenFlag_Read));
    aPosterFile.close();
    osl::File::remove(aFirstFile);
    CPPUNIT_ASSERT(pXImpressDocument->GetDocShell()->IsModified());
    CPPUNIT_ASSERT_EQUAL(nUndoActions,
                         pXImpressDocument->GetDoc()->GetUndoManager()->GetUndoActionCount());
    CPPUNIT_ASSERT(aView.m_nPresentationInfoChanged > nInfoChanges);
    // The tiles under the video are drawn again, and the rest of the slide is kept.
    CPPUNIT_ASSERT(isAreaInvalidated(aView, *xVideo));
    CPPUNIT_ASSERT(aView.m_aWholePartInvalidations.empty());

    readJSON(aInfo, pXImpressDocument->getPresentationInfo());
    CPPUNIT_ASSERT(child_at(child_at(aInfo, "slides", 0), "videos", 0).get<bool>("hasPoster"));

    // A second image, from another view that was slower, is dropped, and the document stays as
    // it is.
    pXImpressDocument->GetDocShell()->SetModified(false);
    const OUString aSecondFile = writePosterFile(COL_BLUE);
    dispatchCommand(mxComponent, u".uno:SetVideoPoster"_ustr,
                    videoPosterArguments(aSecondFile, xVideo->GetUniqueID()));
    Scheduler::ProcessEventsToIdle();
    osl::File::remove(aSecondFile);
    CPPUNIT_ASSERT_EQUAL(COL_RED,
                         xVideo->getMediaProperties().getGraphic().GetBitmap().GetPixelColor(0, 0));
    CPPUNIT_ASSERT(!pXImpressDocument->GetDocShell()->IsModified());
}

// A video on the slide master takes a preview the same way, and the slides using the master
// list it among their master videos.
CPPUNIT_TEST_FIXTURE(SdTiledRenderingTest, testSetVideoPosterOnMaster)
{
    SdXImpressDocument* pXImpressDocument = createDoc("SlideRenderingTest.odp");
    SdTestViewCallback aView;
    sd::ViewShell* pViewShell = pXImpressDocument->GetDocShell()->GetViewShell();
    SdrPage& rMasterPage = pViewShell->GetActualPage()->TRG_GetMasterPage();
    rtl::Reference<SdrMediaObj> xVideo(
        new SdrMediaObj(rMasterPage.getSdrModelFromSdrPage(), tools::Rectangle(0, 0, 2000, 2000)));
    rMasterPage.InsertObject(xVideo.get(), 0);
    Scheduler::ProcessEventsToIdle();
    pXImpressDocument->GetDocShell()->SetModified(false);

    boost::property_tree::ptree aInfo;
    readJSON(aInfo, pXImpressDocument->getPresentationInfo());
    CPPUNIT_ASSERT(
        !child_at(child_at(aInfo, "slides", 0), "masterVideos", 0).get<bool>("hasPoster"));

    aView.m_aInvalidations.clear();
    aView.m_aWholePartInvalidations.clear();
    const OUString aPosterFile = writePosterFile(COL_GREEN);
    dispatchCommand(mxComponent, u".uno:SetVideoPoster"_ustr,
                    videoPosterArguments(aPosterFile, xVideo->GetUniqueID()));
    Scheduler::ProcessEventsToIdle();
    osl::File::remove(aPosterFile);

    CPPUNIT_ASSERT(!xVideo->getMediaProperties().getGraphic().IsNone());
    CPPUNIT_ASSERT(pXImpressDocument->GetDocShell()->IsModified());
    CPPUNIT_ASSERT(isAreaInvalidated(aView, *xVideo));
    CPPUNIT_ASSERT(aView.m_aWholePartInvalidations.empty());
    readJSON(aInfo, pXImpressDocument->getPresentationInfo());
    CPPUNIT_ASSERT(
        child_at(child_at(aInfo, "slides", 0), "masterVideos", 0).get<bool>("hasPoster"));
}

// The context menu of a video offers to generate its preview image while the video is the one
// marked object and has no image yet. Media with sound only is never offered one.
CPPUNIT_TEST_FIXTURE(SdTiledRenderingTest, testGenerateVideoPosterState)
{
    SdXImpressDocument* pXImpressDocument = createDoc("SlideRenderingTest.odp");
    sd::ViewShell* pViewShell = pXImpressDocument->GetDocShell()->GetViewShell();
    SdPage* pPage = pViewShell->GetActualPage();
    rtl::Reference<SdrMediaObj> xVideo(
        new SdrMediaObj(pPage->getSdrModelFromSdrPage(), tools::Rectangle(0, 0, 2000, 2000)));
    pPage->InsertObject(xVideo.get(), 0);
    Scheduler::ProcessEventsToIdle();
    SfxBindings& rBindings = pViewShell->GetViewFrame()->GetBindings();
    std::unique_ptr<SfxPoolItem> pState;
    CPPUNIT_ASSERT_EQUAL(SfxItemState::DISABLED,
                         rBindings.QueryState(SID_GENERATE_VIDEO_POSTER, pState));

    sd::View* pView = pViewShell->GetView();
    pView->MarkObj(xVideo.get(), pView->GetSdrPageView());
    Scheduler::ProcessEventsToIdle();
    CPPUNIT_ASSERT_EQUAL(SfxItemState::DEFAULT,
                         rBindings.QueryState(SID_GENERATE_VIDEO_POSTER, pState));

    // Once the client sent the image, the video keeps its marking and the command is disabled.
    const OUString aPosterFile = writePosterFile(COL_RED);
    dispatchCommand(mxComponent, u".uno:SetVideoPoster"_ustr,
                    videoPosterArguments(aPosterFile, xVideo->GetUniqueID()));
    Scheduler::ProcessEventsToIdle();
    osl::File::remove(aPosterFile);
    CPPUNIT_ASSERT(pView->IsObjMarked(xVideo.get()));
    CPPUNIT_ASSERT_EQUAL(SfxItemState::DISABLED,
                         rBindings.QueryState(SID_GENERATE_VIDEO_POSTER, pState));

    rtl::Reference<SdrMediaObj> xAudio(
        new SdrMediaObj(pPage->getSdrModelFromSdrPage(), tools::Rectangle(0, 0, 2000, 2000)));
    avmedia::MediaItem aAudioItem;
    aAudioItem.setMimeType(u"audio/ogg"_ustr);
    xAudio->setMediaProperties(aAudioItem);
    pPage->InsertObject(xAudio.get(), 0);
    pView->UnmarkAll();
    pView->MarkObj(xAudio.get(), pView->GetSdrPageView());
    Scheduler::ProcessEventsToIdle();
    CPPUNIT_ASSERT_EQUAL(SfxItemState::DISABLED,
                         rBindings.QueryState(SID_GENERATE_VIDEO_POSTER, pState));
}

// An animated GIF is drawn at its place in the stacking order of the slide, so its shape has a
// layer of its own, which names the image.
CPPUNIT_TEST_FIXTURE(SdTiledRenderingTest, testSlideshowLayerOfAnimatedGif)
{
    SdXImpressDocument* pXImpressDocument = createDoc("animated-gif.fodp");
    Scheduler::ProcessEventsToIdle();

    boost::property_tree::ptree aInfo;
    readJSON(aInfo, pXImpressDocument->getPresentationInfo());
    const std::string aGifId
        = child_at(child_at(aInfo, "slides", 0), "gifs", 0).get<std::string>("id");

    sal_Int32 nViewWidth = 2000;
    sal_Int32 nViewHeight = 2000;
    CPPUNIT_ASSERT(pXImpressDocument->createSlideRenderer(
        OString(GetSlideHash(pXImpressDocument, 0)), 0, nViewWidth, nViewHeight, true, true));

    int nGifLayers = 0;
    bool bDone = false;
    while (!bDone)
    {
        std::vector<sal_uInt8> aBuffer(nViewWidth * nViewHeight * 4);
        bool bIsBitmapLayer = false;
        double fScale = 1.0;
        std::string aJson;
        bDone = pXImpressDocument->renderNextSlideLayer(aBuffer.data(), bIsBitmapLayer, fScale,
                                                        aJson);
        if (aJson.empty())
            continue;
        boost::property_tree::ptree aLayer;
        readJSON(aLayer, aJson);
        if (aLayer.get<std::string>("gifId", "") == aGifId)
            ++nGifLayers;
    }
    CPPUNIT_ASSERT_EQUAL(1, nGifLayers);
}

CPPUNIT_TEST_FIXTURE(SdTiledRenderingTest, testSlideshowLayeredRendering)
{
    // Check rendering of slideshow layers (as in the document):
    // - master slide layer
    // - main slide layer

    SdXImpressDocument* pXImpressDocument = createDoc("SlideRenderingTest.odp");
    pXImpressDocument->initializeForTiledRendering(cpo::uno::Sequence<beans::PropertyValue>());
    sd::ViewShell* pViewShell = pXImpressDocument->GetDocShell()->GetViewShell();
    CPPUNIT_ASSERT(pViewShell);
    SdPage* pPage = pViewShell->GetActualPage();
    CPPUNIT_ASSERT(pPage);
    std::string sHash = GetSlideHash(pXImpressDocument, 0);
    sal_Int32 nViewWidth = 2000;
    sal_Int32 nViewHeight = 2000;
    CPPUNIT_ASSERT(pXImpressDocument->createSlideRenderer(OString(sHash), 0, nViewWidth, nViewHeight, true, true));
    CPPUNIT_ASSERT_EQUAL(sal_Int32(2000), nViewWidth);
    CPPUNIT_ASSERT_EQUAL(sal_Int32(1125), nViewHeight);

    const Color aTransparentColor(ColorAlpha, 0x00000000);
    const tools::Long nLeft = 20;
    const tools::Long nRight = nViewWidth - 20;
    const tools::Long nTop = 20;
    const tools::Long nBottom = nViewHeight - 20;

    // Background Layer - TODO
    {
        std::vector<sal_uInt8> pBuffer(nViewWidth * nViewHeight * 4);
        bool bIsBitmapLayer = false;
        double dScale = 1.0;
        std::string aJson;
        CPPUNIT_ASSERT(!pXImpressDocument->renderNextSlideLayer(pBuffer.data(), bIsBitmapLayer, dScale, aJson));

        debugWriteImageToFile(0, pBuffer, nViewWidth, nViewHeight, aJson.c_str());

        boost::property_tree::ptree aTree;
        readJSON(aTree, aJson);

        CPPUNIT_ASSERT_EQUAL(std::string("Background"), aTree.get_child("group").get_value<std::string>());
        CPPUNIT_ASSERT_EQUAL(0, aTree.get_child("index").get_value<int>());
        CPPUNIT_ASSERT_EQUAL(std::string("bitmap"), aTree.get_child("type").get_value<std::string>());
        CPPUNIT_ASSERT_EQUAL(true, has_child(aTree, "content"));
        CPPUNIT_ASSERT_EQUAL(true, has_child(aTree, "slideHash"));
    }

    {
        std::vector<sal_uInt8> pBuffer(nViewWidth * nViewHeight * 4);
        bool bIsBitmapLayer = false;
        double dScale = 1.0;
        std::string aJson;
        CPPUNIT_ASSERT(!pXImpressDocument->renderNextSlideLayer(pBuffer.data(), bIsBitmapLayer, dScale, aJson));
        CPPUNIT_ASSERT(bIsBitmapLayer);
        // TODO - check JSON content

        Bitmap aBitmapEx = vcl::bitmap::CreateFromData(pBuffer.data(), nViewWidth, nViewHeight, nViewWidth * 4, /*nBitsPerPixel*/32, true, true);
        debugWriteImageToFile(1, pBuffer, nViewWidth, nViewHeight, aJson.c_str());

        // top-left corner
        CPPUNIT_ASSERT_EQUAL(aTransparentColor, aBitmapEx.GetPixelColor(nLeft, nTop));

        // bottom-left corner
        CPPUNIT_ASSERT_EQUAL(aTransparentColor, aBitmapEx.GetPixelColor(nLeft, nBottom));

        // bottom-right corner
        ::Color nColor = aBitmapEx.GetPixelColor(nRight, nBottom);
#if !ENABLE_CAIRO_RGBA
        CPPUNIT_ASSERT_EQUAL(Color(0xff, 0xd0, 0x40), nColor);
#else
        CPPUNIT_ASSERT_EQUAL(Color(0x40, 0xd0, 0xff), nColor);
#endif

        boost::property_tree::ptree aTree;
        readJSON(aTree, aJson);

        CPPUNIT_ASSERT_EQUAL(std::string("MasterPage"), aTree.get_child("group").get_value<std::string>());
        CPPUNIT_ASSERT_EQUAL(0, aTree.get_child("index").get_value<int>());
        CPPUNIT_ASSERT_EQUAL(std::string("bitmap"), aTree.get_child("type").get_value<std::string>());
        CPPUNIT_ASSERT_EQUAL(true, has_child(aTree, "content"));
        CPPUNIT_ASSERT_EQUAL(true, has_child(aTree, "slideHash"));
    }

    {
        std::vector<sal_uInt8> pBuffer(nViewWidth * nViewHeight * 4);
        bool bIsBitmapLayer = false;
        double dScale = 1.0;
        std::string aJson;
        CPPUNIT_ASSERT(!pXImpressDocument->renderNextSlideLayer(pBuffer.data(), bIsBitmapLayer, dScale, aJson));
        CPPUNIT_ASSERT(bIsBitmapLayer);
        // TODO - check JSON content
        debugWriteImageToFile(2, pBuffer, nViewWidth, nViewHeight, aJson.c_str());

        Bitmap aBitmapEx = vcl::bitmap::CreateFromData(pBuffer.data(), nViewWidth, nViewHeight, nViewWidth * 4, /*nBitsPerPixel*/32, true, true);

        // top-left corner
        ::Color nColor = aBitmapEx.GetPixelColor(nLeft, nTop);
#if !ENABLE_CAIRO_RGBA
        CPPUNIT_ASSERT_EQUAL(Color(0x00, 0x50, 0x90), nColor);
#else
        CPPUNIT_ASSERT_EQUAL(Color(0x90, 0x50, 0x00), nColor);
#endif

        // bottom-left corner
        CPPUNIT_ASSERT_EQUAL(aTransparentColor, aBitmapEx.GetPixelColor(nLeft, nBottom));

        // bottom-right corner
        CPPUNIT_ASSERT_EQUAL(aTransparentColor, aBitmapEx.GetPixelColor(nRight, nBottom));

        boost::property_tree::ptree aTree;
        readJSON(aTree, aJson);

        CPPUNIT_ASSERT_EQUAL(std::string("DrawPage"), aTree.get_child("group").get_value<std::string>());
        CPPUNIT_ASSERT_EQUAL(0, aTree.get_child("index").get_value<int>());
        CPPUNIT_ASSERT_EQUAL(std::string("bitmap"), aTree.get_child("type").get_value<std::string>());
        CPPUNIT_ASSERT_EQUAL(true, has_child(aTree, "content"));
        CPPUNIT_ASSERT_EQUAL(true, has_child(aTree, "slideHash"));
    }

    {
        std::vector<sal_uInt8> pBuffer(nViewWidth * nViewHeight * 4);
        bool bIsBitmapLayer = false;
        double dScale = 1.0;
        std::string aJson;
        CPPUNIT_ASSERT(pXImpressDocument->renderNextSlideLayer(pBuffer.data(), bIsBitmapLayer, dScale, aJson));
        CPPUNIT_ASSERT(aJson.empty());
    }
}

CPPUNIT_TEST_FIXTURE(SdTiledRenderingTest, testSlideRendererSizeFitsTheRequestedBox)
{
    // The slide size never exceeds the requested size in either direction.
    SdXImpressDocument* pXImpressDocument = createDoc("SlideRenderingTest.odp");
    std::string sHash = GetSlideHash(pXImpressDocument, 0);

    // A square box limits the 16:9 slide by width.
    sal_Int32 nViewWidth = 2000;
    sal_Int32 nViewHeight = 2000;
    CPPUNIT_ASSERT(pXImpressDocument->createSlideRenderer(OString(sHash), 0, nViewWidth, nViewHeight, true, true));
    CPPUNIT_ASSERT_EQUAL(sal_Int32(2000), nViewWidth);
    CPPUNIT_ASSERT_EQUAL(sal_Int32(1125), nViewHeight);

    // A wide box limits it by height, so the width shrinks to keep the ratio.
    nViewWidth = 2000;
    nViewHeight = 1000;
    CPPUNIT_ASSERT(pXImpressDocument->createSlideRenderer(OString(sHash), 0, nViewWidth, nViewHeight, true, true));
    CPPUNIT_ASSERT_EQUAL(sal_Int32(1777), nViewWidth);
    CPPUNIT_ASSERT_EQUAL(sal_Int32(1000), nViewHeight);

    // A 9:16 portrait slide in a box whose width was rounded up from its height. The height that
    // follows from that width is one pixel too tall, so the height stays at the requested value
    // and the width shrinks by one pixel instead.
    pXImpressDocument = createDoc("SlideRenderingTest_Portrait.odp");
    sHash = GetSlideHash(pXImpressDocument, 0);
    nViewWidth = 564;
    nViewHeight = 1001;
    CPPUNIT_ASSERT(pXImpressDocument->createSlideRenderer(OString(sHash), 0, nViewWidth, nViewHeight, true, true));
    CPPUNIT_ASSERT_EQUAL(sal_Int32(563), nViewWidth);
    CPPUNIT_ASSERT_EQUAL(sal_Int32(1001), nViewHeight);
}

CPPUNIT_TEST_FIXTURE(SdTiledRenderingTest, testSlideshowLayeredRendering_WithFields)
{
    // Check rendering of fields - each in own layer

    SdXImpressDocument* pXImpressDocument = createDoc("SlideRenderingTest_WithFields.odp");
    pXImpressDocument->initializeForTiledRendering(cpo::uno::Sequence<beans::PropertyValue>());
    sd::ViewShell* pViewShell = pXImpressDocument->GetDocShell()->GetViewShell();
    CPPUNIT_ASSERT(pViewShell);
    SdPage* pPage = pViewShell->GetActualPage();

    CPPUNIT_ASSERT(pPage);
    std::string sHash = GetSlideHash(pXImpressDocument, 0);
    sal_Int32 nViewWidth = 2000;
    sal_Int32 nViewHeight = 2000;
    CPPUNIT_ASSERT(pXImpressDocument->createSlideRenderer(OString(sHash), 0, nViewWidth, nViewHeight, true, true));
    CPPUNIT_ASSERT_EQUAL(sal_Int32(2000), nViewWidth);
    CPPUNIT_ASSERT_EQUAL(sal_Int32(1125), nViewHeight);

    const Color aTransparentColor(ColorAlpha, 0x00000000);
    const tools::Long nLeft = 20;
    const tools::Long nRight = nViewWidth - 20;
    const tools::Long nTop = 20;
    const tools::Long nBottom = nViewHeight - 20;
    const tools::Long nCenterX = nViewWidth / 2;

    // Background Layer
    {
        std::vector<sal_uInt8> pBuffer(nViewWidth * nViewHeight * 4);
        bool bIsBitmapLayer = false;
        double dScale = 1.0;
        std::string aJson;
        CPPUNIT_ASSERT(!pXImpressDocument->renderNextSlideLayer(pBuffer.data(), bIsBitmapLayer, dScale, aJson));
        debugWriteImageToFile(0, pBuffer, nViewWidth, nViewHeight, aJson.c_str());

        boost::property_tree::ptree aTree;
        readJSON(aTree, aJson);

        CPPUNIT_ASSERT_EQUAL(std::string("Background"), aTree.get_child("group").get_value<std::string>());
        CPPUNIT_ASSERT_EQUAL(0, aTree.get_child("index").get_value<int>());
        CPPUNIT_ASSERT_EQUAL(std::string("bitmap"), aTree.get_child("type").get_value<std::string>());
        CPPUNIT_ASSERT_EQUAL(true, has_child(aTree, "content"));
    }

    {
        std::vector<sal_uInt8> pBuffer(nViewWidth * nViewHeight * 4);
        bool bIsBitmapLayer = false;
        double dScale = 1.0;
        std::string aJson;
        CPPUNIT_ASSERT(!pXImpressDocument->renderNextSlideLayer(pBuffer.data(), bIsBitmapLayer, dScale, aJson));
        CPPUNIT_ASSERT(bIsBitmapLayer);

        debugWriteImageToFile(2, pBuffer, nViewWidth, nViewHeight, aJson.c_str());

        Bitmap aBitmapEx = vcl::bitmap::CreateFromData(pBuffer.data(), nViewWidth, nViewHeight, nViewWidth * 4, /*nBitsPerPixel*/32, true, true);

        // top-left corner
        CPPUNIT_ASSERT_EQUAL(aTransparentColor, aBitmapEx.GetPixelColor(nLeft, nTop));

        // bottom-left corner
        ::Color nColor = aBitmapEx.GetPixelColor(nLeft, nBottom);
#if !ENABLE_CAIRO_RGBA
        CPPUNIT_ASSERT_EQUAL(Color(0x90, 0x80, 0xff), nColor);
#else
        CPPUNIT_ASSERT_EQUAL(Color(0xff, 0x80, 0x90), nColor);
#endif

        // bottom-right corner
        CPPUNIT_ASSERT_EQUAL(aTransparentColor, aBitmapEx.GetPixelColor(nRight, nBottom));

        boost::property_tree::ptree aTree;
        readJSON(aTree, aJson);

        CPPUNIT_ASSERT_EQUAL(std::string("TextFields"), aTree.get_child("group").get_value<std::string>());
        CPPUNIT_ASSERT_EQUAL(0, aTree.get_child("index").get_value<int>());
        CPPUNIT_ASSERT_EQUAL(true, has_child(aTree, "content"));
    }

    {
        std::vector<sal_uInt8> pBuffer(nViewWidth * nViewHeight * 4);
        bool bIsBitmapLayer = false;
        double dScale = 1.0;
        std::string aJson;
        CPPUNIT_ASSERT(!pXImpressDocument->renderNextSlideLayer(pBuffer.data(), bIsBitmapLayer, dScale, aJson));
        CPPUNIT_ASSERT(bIsBitmapLayer);
        // TODO - check JSON content
        debugWriteImageToFile(3, pBuffer, nViewWidth, nViewHeight, aJson.c_str());

        Bitmap aBitmapEx = vcl::bitmap::CreateFromData(pBuffer.data(), nViewWidth, nViewHeight, nViewWidth * 4, /*nBitsPerPixel*/32, true, true);

        // top-left corner
        CPPUNIT_ASSERT_EQUAL(aTransparentColor, aBitmapEx.GetPixelColor(nLeft, nTop));

        // bottom-left corner
        CPPUNIT_ASSERT_EQUAL(aTransparentColor, aBitmapEx.GetPixelColor(nLeft, nBottom));

        // bottom-right corner
        CPPUNIT_ASSERT_EQUAL(aTransparentColor, aBitmapEx.GetPixelColor(nRight, nBottom));

        // bottom-center
        ::Color nColor = aBitmapEx.GetPixelColor(nCenterX, nBottom);
#if !ENABLE_CAIRO_RGBA
        CPPUNIT_ASSERT_EQUAL(Color(0x20, 0xaa, 0x00), nColor);
#else
        CPPUNIT_ASSERT_EQUAL(Color(0x00, 0xaa, 0x20), nColor);
#endif

        boost::property_tree::ptree aTree;
        readJSON(aTree, aJson);

        CPPUNIT_ASSERT_EQUAL(std::string("TextFields"), aTree.get_child("group").get_value<std::string>());
        CPPUNIT_ASSERT_EQUAL(1, aTree.get_child("index").get_value<int>());
        CPPUNIT_ASSERT_EQUAL(true, has_child(aTree, "content"));
    }

    {
        std::vector<sal_uInt8> pBuffer(nViewWidth * nViewHeight * 4);
        bool bIsBitmapLayer = false;
        double dScale = 1.0;
        std::string aJson;
        CPPUNIT_ASSERT(!pXImpressDocument->renderNextSlideLayer(pBuffer.data(), bIsBitmapLayer, dScale, aJson));
        CPPUNIT_ASSERT(bIsBitmapLayer);

        debugWriteImageToFile(4, pBuffer, nViewWidth, nViewHeight, aJson.c_str());

        Bitmap aBitmapEx = vcl::bitmap::CreateFromData(pBuffer.data(), nViewWidth, nViewHeight, nViewWidth * 4, /*nBitsPerPixel*/32, true, true);

        // top-left corner
        CPPUNIT_ASSERT_EQUAL(aTransparentColor, aBitmapEx.GetPixelColor(nLeft, nTop));

        // bottom-left corner
        CPPUNIT_ASSERT_EQUAL(aTransparentColor, aBitmapEx.GetPixelColor(nLeft, nBottom));

        // bottom-right corner
        ::Color nColor = aBitmapEx.GetPixelColor(nRight, nBottom);
#if !ENABLE_CAIRO_RGBA
        CPPUNIT_ASSERT_EQUAL(Color(0xff, 0xd0, 0x40), nColor);
#else
        CPPUNIT_ASSERT_EQUAL(Color(0x40, 0xd0, 0xff), nColor);
#endif

        boost::property_tree::ptree aTree;
        readJSON(aTree, aJson);

        CPPUNIT_ASSERT_EQUAL(std::string("MasterPage"), aTree.get_child("group").get_value<std::string>());
        CPPUNIT_ASSERT_EQUAL(0, aTree.get_child("index").get_value<int>());
        CPPUNIT_ASSERT_EQUAL(std::string("bitmap"), aTree.get_child("type").get_value<std::string>());
        CPPUNIT_ASSERT_EQUAL(true, has_child(aTree, "content"));
    }

    {
        std::vector<sal_uInt8> pBuffer(nViewWidth * nViewHeight * 4);
        bool bIsBitmapLayer = true;
        double dScale = 1.0;
        std::string aJson;
        CPPUNIT_ASSERT(
            !pXImpressDocument->renderNextSlideLayer(pBuffer.data(), bIsBitmapLayer, dScale, aJson));
        CPPUNIT_ASSERT(!bIsBitmapLayer);

        boost::property_tree::ptree aTree;
        readJSON(aTree, aJson);

        CPPUNIT_ASSERT_EQUAL(std::string("MasterPage"), aTree.get_child("group").get_value<std::string>());
        CPPUNIT_ASSERT_EQUAL(1, aTree.get_child("index").get_value<int>());
        CPPUNIT_ASSERT_EQUAL(std::string("placeholder"), aTree.get_child("type").get_value<std::string>());
        CPPUNIT_ASSERT_EQUAL(true, has_child(aTree, "content"));
    }

    {
        std::vector<sal_uInt8> pBuffer(nViewWidth * nViewHeight * 4);
        bool bIsBitmapLayer = true;
        double dScale = 1.0;
        std::string aJson;
        CPPUNIT_ASSERT(
            !pXImpressDocument->renderNextSlideLayer(pBuffer.data(), bIsBitmapLayer, dScale, aJson));
        CPPUNIT_ASSERT(!bIsBitmapLayer);

        boost::property_tree::ptree aTree;
        readJSON(aTree, aJson);

        CPPUNIT_ASSERT_EQUAL(std::string("MasterPage"), aTree.get_child("group").get_value<std::string>());
        CPPUNIT_ASSERT_EQUAL(2, aTree.get_child("index").get_value<int>());
        CPPUNIT_ASSERT_EQUAL(std::string("placeholder"), aTree.get_child("type").get_value<std::string>());
        CPPUNIT_ASSERT_EQUAL(true, has_child(aTree, "content"));
    }

    {
        std::vector<sal_uInt8> pBuffer(nViewWidth * nViewHeight * 4);
        bool bIsBitmapLayer = false;
        double dScale = 1.0;
        std::string aJson;
        CPPUNIT_ASSERT(!pXImpressDocument->renderNextSlideLayer(pBuffer.data(), bIsBitmapLayer, dScale, aJson));
        CPPUNIT_ASSERT(bIsBitmapLayer);

        debugWriteImageToFile(5, pBuffer, nViewWidth, nViewHeight, aJson.c_str());

        Bitmap aBitmapEx = vcl::bitmap::CreateFromData(pBuffer.data(), nViewWidth, nViewHeight, nViewWidth * 4, /*nBitsPerPixel*/32, true, true);

        // top-left corner
        ::Color nColor = aBitmapEx.GetPixelColor(nLeft, nTop);
#if !ENABLE_CAIRO_RGBA
        CPPUNIT_ASSERT_EQUAL(Color(0x00, 0x50, 0x90), nColor);
#else
        CPPUNIT_ASSERT_EQUAL(Color(0x90, 0x50, 0x00), nColor);
#endif

        // bottom-left corner
        CPPUNIT_ASSERT_EQUAL(aTransparentColor, aBitmapEx.GetPixelColor(nLeft, nBottom));

        // bottom-right corner
        CPPUNIT_ASSERT_EQUAL(aTransparentColor, aBitmapEx.GetPixelColor(nRight, nBottom));

        boost::property_tree::ptree aTree;
        readJSON(aTree, aJson);

        CPPUNIT_ASSERT_EQUAL(std::string("DrawPage"), aTree.get_child("group").get_value<std::string>());
        CPPUNIT_ASSERT_EQUAL(0, aTree.get_child("index").get_value<int>());
        CPPUNIT_ASSERT_EQUAL(std::string("bitmap"), aTree.get_child("type").get_value<std::string>());
        CPPUNIT_ASSERT_EQUAL(true, has_child(aTree, "content"));
    }

    {
        std::vector<sal_uInt8> pBuffer(nViewWidth * nViewHeight * 4);
        bool bIsBitmapLayer = false;
        double dScale = 1.0;
        std::string aJson;
        CPPUNIT_ASSERT(pXImpressDocument->renderNextSlideLayer(pBuffer.data(), bIsBitmapLayer, dScale, aJson));
        CPPUNIT_ASSERT(aJson.empty());
    }
}

CPPUNIT_TEST_FIXTURE(SdTiledRenderingTest, testSlideshowLayeredRendering_SlideNumber_Header_DateTime)
{
    SdXImpressDocument* pXImpressDocument = createDoc("SlideRenderingTest_SlideNumber_Header_DateTime.odp");
    pXImpressDocument->initializeForTiledRendering(cpo::uno::Sequence<beans::PropertyValue>());
    SlideRendererChecker aSlideRendererChecker(pXImpressDocument, 0, 2000, 2000);
    aSlideRendererChecker.checkSlideSize(2000, 1125);

    aSlideRendererChecker.checkBackgroundLayer();

    aSlideRendererChecker.checkTextFieldLayer(0, "SlideNumber");
    aSlideRendererChecker.checkTextFieldLayer(1, "Footer");
    aSlideRendererChecker.checkTextFieldLayer(2, "DateTime");

    aSlideRendererChecker.checkPlaceholderLayer(0, "DateTime");
    aSlideRendererChecker.checkPlaceholderLayer(1, "Footer");
    aSlideRendererChecker.checkPlaceholderLayer(2, "SlideNumber");

    aSlideRendererChecker.checkPageLayer(0, "DrawPage");

    aSlideRendererChecker.checkFinalEmptyLayer();
}

CPPUNIT_TEST_FIXTURE(SdTiledRenderingTest, testSlideshowLayeredRendering_PageNumber_In_Master_TextBox)
{
    // A plain text box on the master page contains a page number field
    // mixed with other text ("<number>/<count>"). The page number renders
    // differently on each slide, so the text box has to be emitted as a
    // per-slide text field layer plus a placeholder in the master page
    // layers, and not be baked into the master page bitmap that is cached
    // and shared by all slides using that master page.
    SdXImpressDocument* pXImpressDocument
        = createDoc("SlideRenderingTest_PageNumberInMasterTextBox.fodp");
    pXImpressDocument->initializeForTiledRendering(cpo::uno::Sequence<beans::PropertyValue>());

    for (sal_Int32 nSlide : { 0, 1 })
    {
        SlideRendererChecker aSlideRendererChecker(pXImpressDocument, nSlide, 2000, 2000);
        aSlideRendererChecker.checkSlideSize(2000, 1125);

        aSlideRendererChecker.checkBackgroundLayer();

        aSlideRendererChecker.checkTextFieldLayer(0, "Page");

        aSlideRendererChecker.checkPlaceholderLayer(0, "Page");

        aSlideRendererChecker.checkPageLayer(0, "DrawPage");

        aSlideRendererChecker.checkFinalEmptyLayer();
    }
}

CPPUNIT_TEST_FIXTURE(SdTiledRenderingTest, testSlideshowLayeredRendering_Skip_Background)
{
    SdXImpressDocument* pXImpressDocument = createDoc("SlideRenderingTest_SlideNumber_Header_DateTime.odp");
    pXImpressDocument->initializeForTiledRendering(cpo::uno::Sequence<beans::PropertyValue>());
    SlideRendererChecker aSlideRendererChecker(pXImpressDocument, 0, 2000, 2000, false, true);
    aSlideRendererChecker.checkSlideSize(2000, 1125);

    aSlideRendererChecker.checkTextFieldLayer(0, "SlideNumber");
    aSlideRendererChecker.checkTextFieldLayer(1, "Footer");
    aSlideRendererChecker.checkTextFieldLayer(2, "DateTime");

    aSlideRendererChecker.checkPlaceholderLayer(0, "DateTime");
    aSlideRendererChecker.checkPlaceholderLayer(1, "Footer");
    aSlideRendererChecker.checkPlaceholderLayer(2, "SlideNumber");

    aSlideRendererChecker.checkPageLayer(0, "DrawPage");

    aSlideRendererChecker.checkFinalEmptyLayer();
}

CPPUNIT_TEST_FIXTURE(SdTiledRenderingTest, testSlideshowLayeredRendering_Skip_MasterPage)
{
    SdXImpressDocument* pXImpressDocument = createDoc("SlideRenderingTest_SlideNumber_Header_DateTime.odp");
    pXImpressDocument->initializeForTiledRendering(cpo::uno::Sequence<beans::PropertyValue>());
    SlideRendererChecker aSlideRendererChecker(pXImpressDocument, 0, 2000, 2000, true, false);
    aSlideRendererChecker.checkSlideSize(2000, 1125);

    aSlideRendererChecker.checkBackgroundLayer();

    aSlideRendererChecker.checkTextFieldLayer(0, "SlideNumber");
    aSlideRendererChecker.checkTextFieldLayer(1, "Footer");
    aSlideRendererChecker.checkTextFieldLayer(2, "DateTime");

    aSlideRendererChecker.checkPageLayer(0, "DrawPage");

    aSlideRendererChecker.checkFinalEmptyLayer();
}

CPPUNIT_TEST_FIXTURE(SdTiledRenderingTest, testSlideshowLayeredRendering_Skip_Background_And_MasterPage)
{
    SdXImpressDocument* pXImpressDocument = createDoc("SlideRenderingTest_SlideNumber_Header_DateTime.odp");
    pXImpressDocument->initializeForTiledRendering(cpo::uno::Sequence<beans::PropertyValue>());
    SlideRendererChecker aSlideRendererChecker(pXImpressDocument, 0, 2000, 2000, false, false);
    aSlideRendererChecker.checkSlideSize(2000, 1125);

    aSlideRendererChecker.checkTextFieldLayer(0, "SlideNumber");
    aSlideRendererChecker.checkTextFieldLayer(1, "Footer");
    aSlideRendererChecker.checkTextFieldLayer(2, "DateTime");

    aSlideRendererChecker.checkPageLayer(0, "DrawPage");

    aSlideRendererChecker.checkFinalEmptyLayer();
}

CPPUNIT_TEST_FIXTURE(SdTiledRenderingTest, testSlideshowLayeredRendering_Animated_Shape_Inside_A_Group)
{
    // 1 not animated groups made up by 2 shapes
    // one of the 2 shapes is animated

    SdXImpressDocument* pXImpressDocument
        = createDoc("SlideRenderingTest_Animated_Shape_Inside_A_Group.odp");
    pXImpressDocument->initializeForTiledRendering(cpo::uno::Sequence<beans::PropertyValue>());
    SlideRendererChecker aSlideRendererChecker(pXImpressDocument, 0, 2000, 2000, false, false);
    aSlideRendererChecker.checkSlideSize(2000, 1125);

    // not animated group, no layer should be created for the animated shape
    aSlideRendererChecker.checkPageLayer(0, "DrawPage", /*bIsAnimated=*/ false);

    aSlideRendererChecker.checkFinalEmptyLayer();
}

CPPUNIT_TEST_FIXTURE(SdTiledRenderingTest, testSlideshowLayeredRendering_Animated_Group)
{
    // 1 animated groups made up by 2 not animated shapes
    // a single not animated shape

    SdXImpressDocument* pXImpressDocument = createDoc("SlideRenderingTest_Animated_Group.odp");
    pXImpressDocument->initializeForTiledRendering(cpo::uno::Sequence<beans::PropertyValue>());
    SlideRendererChecker aSlideRendererChecker(pXImpressDocument, 0, 2000, 2000, false, false);
    aSlideRendererChecker.checkSlideSize(2000, 1125);

    // animated group
    aSlideRendererChecker.checkPageLayer(0, "DrawPage", /*bIsAnimated=*/ true);

    // not animated shape
    aSlideRendererChecker.checkPageLayer(1, "DrawPage", /*bIsAnimated=*/ false);

    aSlideRendererChecker.checkFinalEmptyLayer();
}

CPPUNIT_TEST_FIXTURE(SdTiledRenderingTest, testSlideshowLayeredRendering_Shape_Before_Animated_Group)
{
    // a single not animated shape
    // followed by 1 animated group made up by 2 not animated shapes

    SdXImpressDocument* pXImpressDocument
        = createDoc("SlideRenderingTest_Shape_Before_Animated_Group.fodp");
    pXImpressDocument->initializeForTiledRendering(cpo::uno::Sequence<beans::PropertyValue>());
    SlideRendererChecker aSlideRendererChecker(pXImpressDocument, 0, 2000, 2000, false, false);
    aSlideRendererChecker.checkSlideSize(2000, 1125);

    // The slide is 28cm wide and renders 2000 pixels wide, so 1cm is about 71 pixels. The center
    // of the not animated rectangle is at (350, 234) and the center of the first rectangle of the
    // group is at (873, 470). The alpha byte of a pixel is 0 where the layer draws nothing.
    auto getAlpha = [](const std::vector<sal_uInt8>& rBuffer, int nX, int nY) {
        return int(rBuffer[(nY * 2000 + nX) * 4 + 3]);
    };

    // the not animated shape has a layer of its own, so it is visible from the start
    std::vector<sal_uInt8> aLayerBuffer;
    aSlideRendererChecker.checkPageLayer(0, "DrawPage", /*bIsAnimated=*/ false, &aLayerBuffer);
    CPPUNIT_ASSERT(getAlpha(aLayerBuffer, 350, 234) != 0);
    CPPUNIT_ASSERT_EQUAL(0, getAlpha(aLayerBuffer, 873, 470));

    // animated group, without the not animated shape
    aSlideRendererChecker.checkPageLayer(1, "DrawPage", /*bIsAnimated=*/ true, &aLayerBuffer);
    CPPUNIT_ASSERT_EQUAL(0, getAlpha(aLayerBuffer, 350, 234));
    CPPUNIT_ASSERT(getAlpha(aLayerBuffer, 873, 470) != 0);

    aSlideRendererChecker.checkFinalEmptyLayer();
}

CPPUNIT_TEST_FIXTURE(SdTiledRenderingTest, testSlideshowLayeredRendering_Animated_Groups)
{
    // 2 animated groups made up by 2 shapes each

    SdXImpressDocument* pXImpressDocument = createDoc("SlideRenderingTest_Animated_Groups.odp");
    pXImpressDocument->initializeForTiledRendering(cpo::uno::Sequence<beans::PropertyValue>());
    SlideRendererChecker aSlideRendererChecker(pXImpressDocument, 0, 2000, 2000, false, false);
    aSlideRendererChecker.checkSlideSize(2000, 1125);

    // 1st group
    aSlideRendererChecker.checkPageLayer(0, "DrawPage", /*bIsAnimated=*/ true);

    // 2nd group
    aSlideRendererChecker.checkPageLayer(1, "DrawPage", /*bIsAnimated=*/ true);

    aSlideRendererChecker.checkFinalEmptyLayer();
}

CPPUNIT_TEST_FIXTURE(SdTiledRenderingTest, testSlideshowLayeredRendering_Animated_MultiLevel_Group)
{
    // 3 1st level groups made up by 2 shapes each
    // the 1st group is not animated but one of its shape is
    // the 2nd group is animated, none of its shapes is
    // the 3rd group is animated with a color based effect
    // 1st and 2nd group are grouped together and the 2nd level group is animated

    SdXImpressDocument* pXImpressDocument = createDoc("SlideRenderingTest_Animated_MultiLevel_Group.odp");
    pXImpressDocument->initializeForTiledRendering(cpo::uno::Sequence<beans::PropertyValue>());
    SlideRendererChecker aSlideRendererChecker(pXImpressDocument, 0, 2000, 2000, false, false);
    aSlideRendererChecker.checkSlideSize(2000, 1125);

    // a single layer should be created for the highest level group,
    // embedded animated groups or animated shapes should be ignored
    aSlideRendererChecker.checkPageLayer(0, "DrawPage", /*bIsAnimated=*/ true);

    // a group with applied an effect based on color animations should not be animated
    aSlideRendererChecker.checkPageLayer(1, "DrawPage", /*bIsAnimated=*/ false);

    aSlideRendererChecker.checkFinalEmptyLayer();
}

CPPUNIT_TEST_FIXTURE(SdTiledRenderingTest, testSlideshowLayeredRendering_Animations)
{
    // Check rendering of animated objects - each in own layer

    SdXImpressDocument* pXImpressDocument = createDoc("SlideRenderingTest_Animations.odp");
    pXImpressDocument->initializeForTiledRendering(cpo::uno::Sequence<beans::PropertyValue>());
    sd::ViewShell* pViewShell = pXImpressDocument->GetDocShell()->GetViewShell();
    CPPUNIT_ASSERT(pViewShell);
    SdPage* pPage = pViewShell->GetActualPage();
    CPPUNIT_ASSERT(pPage);
    std::string sHash = GetSlideHash(pXImpressDocument, 0);
    sal_Int32 nViewWidth = 2000;
    sal_Int32 nViewHeight = 2000;
    CPPUNIT_ASSERT(pXImpressDocument->createSlideRenderer(OString(sHash), 0, nViewWidth, nViewHeight, true, true));
    CPPUNIT_ASSERT_EQUAL(sal_Int32(2000), nViewWidth);
    CPPUNIT_ASSERT_EQUAL(sal_Int32(1125), nViewHeight);

    {
        std::vector<sal_uInt8> pBuffer(nViewWidth * nViewHeight * 4);
        bool bIsBitmapLayer = false;
        double dScale = 1.0;
        std::string aJson;
        CPPUNIT_ASSERT(!pXImpressDocument->renderNextSlideLayer(pBuffer.data(), bIsBitmapLayer, dScale, aJson));
        CPPUNIT_ASSERT(bIsBitmapLayer);
        debugWriteImageToFile(0, pBuffer, nViewWidth, nViewHeight, aJson.c_str());

        boost::property_tree::ptree aTree;
        readJSON(aTree, aJson);

        CPPUNIT_ASSERT_EQUAL(std::string("Background"), aTree.get_child("group").get_value<std::string>());
        CPPUNIT_ASSERT_EQUAL(0, aTree.get_child("index").get_value<int>());
        CPPUNIT_ASSERT_EQUAL(std::string("bitmap"), aTree.get_child("type").get_value<std::string>());

        CPPUNIT_ASSERT_EQUAL(true, has_child(aTree, "content"));
        auto aContentChild = aTree.get_child("content");
        CPPUNIT_ASSERT_EQUAL(false, has_child(aContentChild, "hash"));
        CPPUNIT_ASSERT_EQUAL(false, has_child(aContentChild, "initVisible"));
        CPPUNIT_ASSERT_EQUAL(std::string("%IMAGETYPE%"), aContentChild.get_child("type").get_value<std::string>());
        CPPUNIT_ASSERT_EQUAL(std::string("%IMAGECHECKSUM%"), aContentChild.get_child("checksum").get_value<std::string>());
    }

    {
        std::vector<sal_uInt8> pBuffer(nViewWidth * nViewHeight * 4);
        bool bIsBitmapLayer = true;
        double dScale = 1.0;
        std::string aJson;
        CPPUNIT_ASSERT(
            !pXImpressDocument->renderNextSlideLayer(pBuffer.data(), bIsBitmapLayer, dScale, aJson));
        CPPUNIT_ASSERT(!bIsBitmapLayer);

        boost::property_tree::ptree aTree;
        readJSON(aTree, aJson);

        CPPUNIT_ASSERT_EQUAL(std::string("MasterPage"), aTree.get_child("group").get_value<std::string>());
        CPPUNIT_ASSERT_EQUAL(0, aTree.get_child("index").get_value<int>());
        CPPUNIT_ASSERT_EQUAL(std::string("placeholder"), aTree.get_child("type").get_value<std::string>());
        CPPUNIT_ASSERT_EQUAL(true, has_child(aTree, "content"));
        auto aContentChild = aTree.get_child("content");
        CPPUNIT_ASSERT_EQUAL(std::string("DateTime"), aContentChild.get_child("type").get_value<std::string>());
        CPPUNIT_ASSERT_EQUAL(true, has_child(aContentChild, "hash"));
    }

    {
        std::vector<sal_uInt8> pBuffer(nViewWidth * nViewHeight * 4);
        bool bIsBitmapLayer = true;
        double dScale = 1.0;
        std::string aJson;
        CPPUNIT_ASSERT(
            !pXImpressDocument->renderNextSlideLayer(pBuffer.data(), bIsBitmapLayer, dScale, aJson));
        CPPUNIT_ASSERT(!bIsBitmapLayer);

        boost::property_tree::ptree aTree;
        readJSON(aTree, aJson);

        CPPUNIT_ASSERT_EQUAL(std::string("MasterPage"), aTree.get_child("group").get_value<std::string>());
        CPPUNIT_ASSERT_EQUAL(1, aTree.get_child("index").get_value<int>());
        CPPUNIT_ASSERT_EQUAL(std::string("placeholder"), aTree.get_child("type").get_value<std::string>());
        CPPUNIT_ASSERT_EQUAL(true, has_child(aTree, "content"));
        auto aContentChild = aTree.get_child("content");
        CPPUNIT_ASSERT_EQUAL(std::string("Footer"), aContentChild.get_child("type").get_value<std::string>());
        CPPUNIT_ASSERT_EQUAL(true, has_child(aContentChild, "hash"));
    }

    {
        std::vector<sal_uInt8> pBuffer(nViewWidth * nViewHeight * 4);
        bool bIsBitmapLayer = true;
        double dScale = 1.0;
        std::string aJson;
        CPPUNIT_ASSERT(
            !pXImpressDocument->renderNextSlideLayer(pBuffer.data(), bIsBitmapLayer, dScale, aJson));
        CPPUNIT_ASSERT(!bIsBitmapLayer);

        boost::property_tree::ptree aTree;
        readJSON(aTree, aJson);

        CPPUNIT_ASSERT_EQUAL(std::string("MasterPage"), aTree.get_child("group").get_value<std::string>());
        CPPUNIT_ASSERT_EQUAL(2, aTree.get_child("index").get_value<int>());
        CPPUNIT_ASSERT_EQUAL(std::string("placeholder"), aTree.get_child("type").get_value<std::string>());
        CPPUNIT_ASSERT_EQUAL(true, has_child(aTree, "content"));
        auto aContentChild = aTree.get_child("content");
        CPPUNIT_ASSERT_EQUAL(std::string("SlideNumber"), aContentChild.get_child("type").get_value<std::string>());
        CPPUNIT_ASSERT_EQUAL(true, has_child(aContentChild, "hash"));
    }

    {
        std::vector<sal_uInt8> pBuffer(nViewWidth * nViewHeight * 4);
        bool bIsBitmapLayer = false;
        double dScale = 1.0;
        std::string aJson;
        CPPUNIT_ASSERT(!pXImpressDocument->renderNextSlideLayer(pBuffer.data(), bIsBitmapLayer, dScale, aJson));
        CPPUNIT_ASSERT(bIsBitmapLayer);
        debugWriteImageToFile(1, pBuffer, nViewWidth, nViewHeight, aJson.c_str());

        boost::property_tree::ptree aTree;
        readJSON(aTree, aJson);

        CPPUNIT_ASSERT_EQUAL(std::string("DrawPage"), aTree.get_child("group").get_value<std::string>());
        CPPUNIT_ASSERT_EQUAL(0, aTree.get_child("index").get_value<int>());
        CPPUNIT_ASSERT_EQUAL(std::string("animated"), aTree.get_child("type").get_value<std::string>());

        CPPUNIT_ASSERT_EQUAL(true, has_child(aTree, "content"));
        auto aContentChild = aTree.get_child("content");

        CPPUNIT_ASSERT_EQUAL(true, has_child(aContentChild, "hash"));
        CPPUNIT_ASSERT_EQUAL(std::string("true"), aContentChild.get_child("initVisible").get_value<std::string>());
        CPPUNIT_ASSERT_EQUAL(std::string("bitmap"), aContentChild.get_child("type").get_value<std::string>());

        CPPUNIT_ASSERT_EQUAL(true, has_child(aContentChild, "content"));
        auto aContentChildChild = aContentChild.get_child("content");
        CPPUNIT_ASSERT_EQUAL(std::string("%IMAGETYPE%"), aContentChildChild.get_child("type").get_value<std::string>());
        CPPUNIT_ASSERT_EQUAL(std::string("%IMAGECHECKSUM%"), aContentChildChild.get_child("checksum").get_value<std::string>());
    }

    {
        std::vector<sal_uInt8> pBuffer(nViewWidth * nViewHeight * 4);
        bool bIsBitmapLayer = false;
        double dScale = 1.0;
        std::string aJson;
        CPPUNIT_ASSERT(!pXImpressDocument->renderNextSlideLayer(pBuffer.data(), bIsBitmapLayer, dScale, aJson));
        CPPUNIT_ASSERT(bIsBitmapLayer);
        debugWriteImageToFile(2, pBuffer, nViewWidth, nViewHeight, aJson.c_str());

        boost::property_tree::ptree aTree;
        readJSON(aTree, aJson);

        CPPUNIT_ASSERT_EQUAL(std::string("DrawPage"), aTree.get_child("group").get_value<std::string>());
        CPPUNIT_ASSERT_EQUAL(1, aTree.get_child("index").get_value<int>());
        CPPUNIT_ASSERT_EQUAL(std::string("animated"), aTree.get_child("type").get_value<std::string>());

        CPPUNIT_ASSERT_EQUAL(true, has_child(aTree, "content"));
        auto aContentChild = aTree.get_child("content");

        CPPUNIT_ASSERT_EQUAL(true, has_child(aContentChild, "hash"));
        CPPUNIT_ASSERT_EQUAL(std::string("false"), aContentChild.get_child("initVisible").get_value<std::string>());
        CPPUNIT_ASSERT_EQUAL(std::string("bitmap"), aContentChild.get_child("type").get_value<std::string>());

        CPPUNIT_ASSERT_EQUAL(true, has_child(aContentChild, "content"));
        auto aContentChildChild = aContentChild.get_child("content");
        CPPUNIT_ASSERT_EQUAL(std::string("%IMAGETYPE%"), aContentChildChild.get_child("type").get_value<std::string>());
        CPPUNIT_ASSERT_EQUAL(std::string("%IMAGECHECKSUM%"), aContentChildChild.get_child("checksum").get_value<std::string>());
    }

    {
        std::vector<sal_uInt8> pBuffer(nViewWidth * nViewHeight * 4);
        bool bIsBitmapLayer = false;
        double dScale = 1.0;
        std::string aJson;
        CPPUNIT_ASSERT(pXImpressDocument->renderNextSlideLayer(pBuffer.data(), bIsBitmapLayer, dScale, aJson));
        CPPUNIT_ASSERT(aJson.empty());
    }
}

CPPUNIT_TEST_FIXTURE(SdTiledRenderingTest, testSlideshowLayeredRendering_Animations2)
{
    SdXImpressDocument* pXImpressDocument = createDoc("anim.odp");
    pXImpressDocument->initializeForTiledRendering(cpo::uno::Sequence<beans::PropertyValue>());
    sd::ViewShell* pViewShell = pXImpressDocument->GetDocShell()->GetViewShell();
    CPPUNIT_ASSERT(pViewShell);
    SdPage* pPage = pViewShell->GetActualPage();
    CPPUNIT_ASSERT(pPage);
    sal_Int32 nViewWidth = 2000;
    sal_Int32 nViewHeight = 2000;
    std::string sHash = GetSlideHash(pXImpressDocument, 0);
    CPPUNIT_ASSERT(pXImpressDocument->createSlideRenderer(OString(sHash), 0, nViewWidth, nViewHeight, true, true));
    CPPUNIT_ASSERT_EQUAL(sal_Int32(2000), nViewWidth);
    CPPUNIT_ASSERT_EQUAL(sal_Int32(1125), nViewHeight);

    {
        std::vector<sal_uInt8> pBuffer(nViewWidth * nViewHeight * 4);
        bool bIsBitmapLayer = false;
        double dScale = 1.0;
        std::string aJson;
        CPPUNIT_ASSERT(!pXImpressDocument->renderNextSlideLayer(pBuffer.data(), bIsBitmapLayer, dScale, aJson));
        CPPUNIT_ASSERT(bIsBitmapLayer);

        debugWriteImageToFile(0, pBuffer, nViewWidth, nViewHeight, aJson.c_str());

        boost::property_tree::ptree aTree;
        readJSON(aTree, aJson);

        CPPUNIT_ASSERT_EQUAL(std::string("Background"), aTree.get_child("group").get_value<std::string>());
        CPPUNIT_ASSERT_EQUAL(0, aTree.get_child("index").get_value<int>());
        CPPUNIT_ASSERT_EQUAL(std::string("bitmap"), aTree.get_child("type").get_value<std::string>());

        CPPUNIT_ASSERT_EQUAL(true, has_child(aTree, "content"));
        auto aContentChild = aTree.get_child("content");
        CPPUNIT_ASSERT_EQUAL(false, has_child(aContentChild, "hash"));
        CPPUNIT_ASSERT_EQUAL(false, has_child(aContentChild, "initVisible"));
        CPPUNIT_ASSERT_EQUAL(false, has_child(aContentChild, "bounds"));
        CPPUNIT_ASSERT_EQUAL(std::string("%IMAGETYPE%"), aContentChild.get_child("type").get_value<std::string>());
        CPPUNIT_ASSERT_EQUAL(std::string("%IMAGECHECKSUM%"), aContentChild.get_child("checksum").get_value<std::string>());
    }

    {
        std::vector<sal_uInt8> pBuffer(nViewWidth * nViewHeight * 4);
        bool bIsBitmapLayer = true;
        double dScale = 1.0;
        std::string aJson;
        CPPUNIT_ASSERT(
            !pXImpressDocument->renderNextSlideLayer(pBuffer.data(), bIsBitmapLayer, dScale, aJson));
        CPPUNIT_ASSERT(!bIsBitmapLayer);

        boost::property_tree::ptree aTree;
        readJSON(aTree, aJson);

        CPPUNIT_ASSERT_EQUAL(std::string("MasterPage"), aTree.get_child("group").get_value<std::string>());
        CPPUNIT_ASSERT_EQUAL(0, aTree.get_child("index").get_value<int>());
        CPPUNIT_ASSERT_EQUAL(std::string("placeholder"), aTree.get_child("type").get_value<std::string>());

        CPPUNIT_ASSERT_EQUAL(true, has_child(aTree, "content"));
        auto aContentChild = aTree.get_child("content");
        CPPUNIT_ASSERT_EQUAL(std::string("DateTime"), aContentChild.get_child("type").get_value<std::string>());
        CPPUNIT_ASSERT_EQUAL(true, has_child(aContentChild, "hash"));
    }

    {
        std::vector<sal_uInt8> pBuffer(nViewWidth * nViewHeight * 4);
        bool bIsBitmapLayer = true;
        double dScale = 1.0;
        std::string aJson;
        CPPUNIT_ASSERT(
            !pXImpressDocument->renderNextSlideLayer(pBuffer.data(), bIsBitmapLayer, dScale, aJson));
        CPPUNIT_ASSERT(!bIsBitmapLayer);

        boost::property_tree::ptree aTree;
        readJSON(aTree, aJson);

        CPPUNIT_ASSERT_EQUAL(std::string("MasterPage"), aTree.get_child("group").get_value<std::string>());
        CPPUNIT_ASSERT_EQUAL(1, aTree.get_child("index").get_value<int>());
        CPPUNIT_ASSERT_EQUAL(std::string("placeholder"), aTree.get_child("type").get_value<std::string>());
        CPPUNIT_ASSERT_EQUAL(true, has_child(aTree, "content"));
        auto aContentChild = aTree.get_child("content");
        CPPUNIT_ASSERT_EQUAL(std::string("Footer"), aContentChild.get_child("type").get_value<std::string>());
        CPPUNIT_ASSERT_EQUAL(true, has_child(aContentChild, "hash"));
    }

    {
        std::vector<sal_uInt8> pBuffer(nViewWidth * nViewHeight * 4);
        bool bIsBitmapLayer = true;
        double dScale = 1.0;
        std::string aJson;
        CPPUNIT_ASSERT(
            !pXImpressDocument->renderNextSlideLayer(pBuffer.data(), bIsBitmapLayer, dScale, aJson));
        CPPUNIT_ASSERT(!bIsBitmapLayer);

        boost::property_tree::ptree aTree;
        readJSON(aTree, aJson);

        CPPUNIT_ASSERT_EQUAL(std::string("MasterPage"), aTree.get_child("group").get_value<std::string>());
        CPPUNIT_ASSERT_EQUAL(2, aTree.get_child("index").get_value<int>());
        CPPUNIT_ASSERT_EQUAL(std::string("placeholder"), aTree.get_child("type").get_value<std::string>());
        CPPUNIT_ASSERT_EQUAL(true, has_child(aTree, "content"));
        auto aContentChild = aTree.get_child("content");
        CPPUNIT_ASSERT_EQUAL(std::string("SlideNumber"), aContentChild.get_child("type").get_value<std::string>());
        CPPUNIT_ASSERT_EQUAL(true, has_child(aContentChild, "hash"));
    }

    {
        std::vector<sal_uInt8> pBuffer(nViewWidth * nViewHeight * 4);
        bool bIsBitmapLayer = false;
        double dScale = 1.0;
        std::string aJson;
        CPPUNIT_ASSERT(!pXImpressDocument->renderNextSlideLayer(pBuffer.data(), bIsBitmapLayer, dScale, aJson));
        CPPUNIT_ASSERT(bIsBitmapLayer);

        debugWriteImageToFile(1, pBuffer, nViewWidth, nViewHeight, aJson.c_str());

        boost::property_tree::ptree aTree;
        readJSON(aTree, aJson);

        CPPUNIT_ASSERT_EQUAL(std::string("DrawPage"), aTree.get_child("group").get_value<std::string>());
        CPPUNIT_ASSERT_EQUAL(0, aTree.get_child("index").get_value<int>());
        CPPUNIT_ASSERT_EQUAL(std::string("bitmap"), aTree.get_child("type").get_value<std::string>());

        CPPUNIT_ASSERT_EQUAL(true, has_child(aTree, "content"));
        auto aContentChild = aTree.get_child("content");
        CPPUNIT_ASSERT_EQUAL(false, has_child(aContentChild, "hash"));
        CPPUNIT_ASSERT_EQUAL(false, has_child(aContentChild, "initVisible"));
        CPPUNIT_ASSERT_EQUAL(false, has_child(aContentChild, "bounds"));
        CPPUNIT_ASSERT_EQUAL(std::string("%IMAGETYPE%"), aContentChild.get_child("type").get_value<std::string>());
        CPPUNIT_ASSERT_EQUAL(std::string("%IMAGECHECKSUM%"), aContentChild.get_child("checksum").get_value<std::string>());
    }

    {
        std::vector<sal_uInt8> pBuffer(nViewWidth * nViewHeight * 4);
        bool bIsBitmapLayer = false;
        double dScale = 1.0;
        std::string aJson;
        CPPUNIT_ASSERT(!pXImpressDocument->renderNextSlideLayer(pBuffer.data(), bIsBitmapLayer, dScale, aJson));
        CPPUNIT_ASSERT(bIsBitmapLayer);

        debugWriteImageToFile(2, pBuffer, nViewWidth, nViewHeight, aJson.c_str());

        boost::property_tree::ptree aTree;
        readJSON(aTree, aJson);

        CPPUNIT_ASSERT_EQUAL(std::string("DrawPage"), aTree.get_child("group").get_value<std::string>());
        CPPUNIT_ASSERT_EQUAL(1, aTree.get_child("index").get_value<int>());
        CPPUNIT_ASSERT_EQUAL(std::string("animated"), aTree.get_child("type").get_value<std::string>());

        CPPUNIT_ASSERT_EQUAL(true, has_child(aTree, "content"));
        auto aContentChild = aTree.get_child("content");
        CPPUNIT_ASSERT_EQUAL(true, has_child(aContentChild, "hash"));
        CPPUNIT_ASSERT_EQUAL(std::string("false"), aContentChild.get_child("initVisible").get_value<std::string>());
        CPPUNIT_ASSERT_EQUAL(true, has_child(aContentChild, "bounds"));
        CPPUNIT_ASSERT_EQUAL(std::string("bitmap"), aContentChild.get_child("type").get_value<std::string>());

        CPPUNIT_ASSERT_EQUAL(true, has_child(aContentChild, "content"));
        auto aContentChildChild = aContentChild.get_child("content");
        CPPUNIT_ASSERT_EQUAL(std::string("%IMAGETYPE%"), aContentChildChild.get_child("type").get_value<std::string>());
        CPPUNIT_ASSERT_EQUAL(std::string("%IMAGECHECKSUM%"), aContentChildChild.get_child("checksum").get_value<std::string>());
    }

    {
        std::vector<sal_uInt8> pBuffer(nViewWidth * nViewHeight * 4);
        bool bIsBitmapLayer = false;
        double dScale = 1.0;
        std::string aJson;
        CPPUNIT_ASSERT(!pXImpressDocument->renderNextSlideLayer(pBuffer.data(), bIsBitmapLayer, dScale, aJson));
        CPPUNIT_ASSERT(bIsBitmapLayer);

        debugWriteImageToFile(3, pBuffer, nViewWidth, nViewHeight, aJson.c_str());

        boost::property_tree::ptree aTree;
        readJSON(aTree, aJson);

        CPPUNIT_ASSERT_EQUAL(std::string("DrawPage"), aTree.get_child("group").get_value<std::string>());
        CPPUNIT_ASSERT_EQUAL(2, aTree.get_child("index").get_value<int>());
        CPPUNIT_ASSERT_EQUAL(std::string("animated"), aTree.get_child("type").get_value<std::string>());

        CPPUNIT_ASSERT_EQUAL(true, has_child(aTree, "content"));
        auto aContentChild = aTree.get_child("content");
        CPPUNIT_ASSERT_EQUAL(true, has_child(aContentChild, "hash"));
        CPPUNIT_ASSERT_EQUAL(std::string("true"), aContentChild.get_child("initVisible").get_value<std::string>());
        CPPUNIT_ASSERT_EQUAL(true, has_child(aContentChild, "bounds"));
        CPPUNIT_ASSERT_EQUAL(std::string("bitmap"), aContentChild.get_child("type").get_value<std::string>());

        CPPUNIT_ASSERT_EQUAL(true, has_child(aContentChild, "content"));
        auto aContentChildChild = aContentChild.get_child("content");
        CPPUNIT_ASSERT_EQUAL(std::string("%IMAGETYPE%"), aContentChildChild.get_child("type").get_value<std::string>());
        CPPUNIT_ASSERT_EQUAL(std::string("%IMAGECHECKSUM%"), aContentChildChild.get_child("checksum").get_value<std::string>());
    }

    {
        std::vector<sal_uInt8> pBuffer(nViewWidth * nViewHeight * 4);
        bool bIsBitmapLayer = false;
        double dScale = 1.0;
        std::string aJson;
        CPPUNIT_ASSERT(!pXImpressDocument->renderNextSlideLayer(pBuffer.data(), bIsBitmapLayer, dScale, aJson));
        CPPUNIT_ASSERT(bIsBitmapLayer);

        debugWriteImageToFile(4, pBuffer, nViewWidth, nViewHeight, aJson.c_str());

        boost::property_tree::ptree aTree;
        readJSON(aTree, aJson);

        CPPUNIT_ASSERT_EQUAL(std::string("DrawPage"), aTree.get_child("group").get_value<std::string>());
        CPPUNIT_ASSERT_EQUAL(3, aTree.get_child("index").get_value<int>());
        CPPUNIT_ASSERT_EQUAL(std::string("bitmap"), aTree.get_child("type").get_value<std::string>());

        CPPUNIT_ASSERT_EQUAL(true, has_child(aTree, "content"));
        auto aContentChild = aTree.get_child("content");
        CPPUNIT_ASSERT_EQUAL(false, has_child(aContentChild, "hash"));
        CPPUNIT_ASSERT_EQUAL(false, has_child(aContentChild, "initVisible"));
        CPPUNIT_ASSERT_EQUAL(false, has_child(aContentChild, "bounds"));
        CPPUNIT_ASSERT_EQUAL(std::string("%IMAGETYPE%"), aContentChild.get_child("type").get_value<std::string>());
        CPPUNIT_ASSERT_EQUAL(std::string("%IMAGECHECKSUM%"), aContentChild.get_child("checksum").get_value<std::string>());
    }

    {
        std::vector<sal_uInt8> pBuffer(nViewWidth * nViewHeight * 4);
        bool bIsBitmapLayer = false;
        double dScale = 1.0;
        std::string aJson;
        CPPUNIT_ASSERT(!pXImpressDocument->renderNextSlideLayer(pBuffer.data(), bIsBitmapLayer, dScale, aJson));
        CPPUNIT_ASSERT(bIsBitmapLayer);

        debugWriteImageToFile(5, pBuffer, nViewWidth, nViewHeight, aJson.c_str());

        boost::property_tree::ptree aTree;
        readJSON(aTree, aJson);

        CPPUNIT_ASSERT_EQUAL(std::string("DrawPage"), aTree.get_child("group").get_value<std::string>());
        CPPUNIT_ASSERT_EQUAL(4, aTree.get_child("index").get_value<int>());
        CPPUNIT_ASSERT_EQUAL(std::string("animated"), aTree.get_child("type").get_value<std::string>());

        CPPUNIT_ASSERT_EQUAL(true, has_child(aTree, "content"));
        auto aContentChild = aTree.get_child("content");
        CPPUNIT_ASSERT_EQUAL(true, has_child(aContentChild, "hash"));
        CPPUNIT_ASSERT_EQUAL(std::string("false"), aContentChild.get_child("initVisible").get_value<std::string>());
        CPPUNIT_ASSERT_EQUAL(true, has_child(aContentChild, "bounds"));
        CPPUNIT_ASSERT_EQUAL(std::string("bitmap"), aContentChild.get_child("type").get_value<std::string>());

        CPPUNIT_ASSERT_EQUAL(true, has_child(aContentChild, "content"));
        auto aContentChildChild = aContentChild.get_child("content");
        CPPUNIT_ASSERT_EQUAL(std::string("%IMAGETYPE%"), aContentChildChild.get_child("type").get_value<std::string>());
        CPPUNIT_ASSERT_EQUAL(std::string("%IMAGECHECKSUM%"), aContentChildChild.get_child("checksum").get_value<std::string>());
    }

    {
        std::vector<sal_uInt8> pBuffer(nViewWidth * nViewHeight * 4);
        bool bIsBitmapLayer = false;
        double dScale = 1.0;
        std::string aJson;
        CPPUNIT_ASSERT(pXImpressDocument->renderNextSlideLayer(pBuffer.data(), bIsBitmapLayer, dScale, aJson));
        CPPUNIT_ASSERT(aJson.empty());
    }
}

CPPUNIT_TEST_FIXTURE(SdTiledRenderingTest, testSlideshowLayeredRendering_Animation_TextBox)
{
    // Check rendering of animated paragraphs in a text box

    SdXImpressDocument* pXImpressDocument = createDoc("SlideRenderingTest_TextBox.odp");
    pXImpressDocument->initializeForTiledRendering(cpo::uno::Sequence<beans::PropertyValue>());
    sd::ViewShell* pViewShell = pXImpressDocument->GetDocShell()->GetViewShell();
    CPPUNIT_ASSERT(pViewShell);
    SdPage* pPage = pViewShell->GetActualPage();
    CPPUNIT_ASSERT(pPage);
    sal_Int32 nViewWidth = 2000;
    sal_Int32 nViewHeight = 2000;

    std::string sHash = GetSlideHash(pXImpressDocument, 0);
    CPPUNIT_ASSERT(pXImpressDocument->createSlideRenderer(OString(sHash), 0, nViewWidth, nViewHeight, true, true));
    CPPUNIT_ASSERT_EQUAL(sal_Int32(2000), nViewWidth);
    CPPUNIT_ASSERT_EQUAL(sal_Int32(1125), nViewHeight);

    {
        std::vector<sal_uInt8> pBuffer(nViewWidth * nViewHeight * 4);
        bool bIsBitmapLayer = false;
        double dScale = 1.0;
        std::string aJson;
        CPPUNIT_ASSERT(!pXImpressDocument->renderNextSlideLayer(pBuffer.data(), bIsBitmapLayer, dScale, aJson));

        debugWriteImageToFile(0, pBuffer, nViewWidth, nViewHeight, aJson.c_str());

        boost::property_tree::ptree aTree;
        readJSON(aTree, aJson);

        CPPUNIT_ASSERT_EQUAL(std::string("Background"), aTree.get_child("group").get_value<std::string>());
        CPPUNIT_ASSERT_EQUAL(0, aTree.get_child("index").get_value<int>());
        CPPUNIT_ASSERT_EQUAL(std::string("bitmap"), aTree.get_child("type").get_value<std::string>());
        CPPUNIT_ASSERT_EQUAL(true, has_child(aTree, "slideHash"));

        CPPUNIT_ASSERT_EQUAL(true, has_child(aTree, "content"));
        auto aContentChild = aTree.get_child("content");
        CPPUNIT_ASSERT_EQUAL(std::string("%IMAGETYPE%"), aContentChild.get_child("type").get_value<std::string>());
        CPPUNIT_ASSERT_EQUAL(std::string("%IMAGECHECKSUM%"), aContentChild.get_child("checksum").get_value<std::string>());
    }

    {
        std::vector<sal_uInt8> pBuffer(nViewWidth * nViewHeight * 4);
        bool bIsBitmapLayer = false;
        double dScale = 1.0;
        std::string aJson;
        CPPUNIT_ASSERT(!pXImpressDocument->renderNextSlideLayer(pBuffer.data(), bIsBitmapLayer, dScale, aJson));

        debugWriteImageToFile(21, pBuffer, nViewWidth, nViewHeight, aJson.c_str());

        boost::property_tree::ptree aTree;
        readJSON(aTree, aJson);

        CPPUNIT_ASSERT_EQUAL(std::string("DrawPage"), aTree.get_child("group").get_value<std::string>());
        CPPUNIT_ASSERT_EQUAL(0, aTree.get_child("index").get_value<int>());
        CPPUNIT_ASSERT_EQUAL(std::string("bitmap"), aTree.get_child("type").get_value<std::string>());
        CPPUNIT_ASSERT_EQUAL(true, has_child(aTree, "slideHash"));

        CPPUNIT_ASSERT_EQUAL(true, has_child(aTree, "content"));
        auto aContentChild = aTree.get_child("content");
        CPPUNIT_ASSERT_EQUAL(std::string("%IMAGETYPE%"), aContentChild.get_child("type").get_value<std::string>());
        CPPUNIT_ASSERT_EQUAL(std::string("%IMAGECHECKSUM%"), aContentChild.get_child("checksum").get_value<std::string>());
    }

    {
        std::vector<sal_uInt8> pBuffer(nViewWidth * nViewHeight * 4);
        bool bIsBitmapLayer = false;
        double dScale = 1.0;
        std::string aJson;
        CPPUNIT_ASSERT(!pXImpressDocument->renderNextSlideLayer(pBuffer.data(), bIsBitmapLayer, dScale, aJson));

        debugWriteImageToFile(2, pBuffer, nViewWidth, nViewHeight, aJson.c_str());

        boost::property_tree::ptree aTree;
        readJSON(aTree, aJson);

        CPPUNIT_ASSERT_EQUAL(std::string("DrawPage"), aTree.get_child("group").get_value<std::string>());
        CPPUNIT_ASSERT_EQUAL(1, aTree.get_child("index").get_value<int>());
        CPPUNIT_ASSERT_EQUAL(std::string("animated"), aTree.get_child("type").get_value<std::string>());
        CPPUNIT_ASSERT_EQUAL(true, has_child(aTree, "slideHash"));

        CPPUNIT_ASSERT_EQUAL(true, has_child(aTree, "content"));
        auto aContentChild = aTree.get_child("content");
        CPPUNIT_ASSERT_EQUAL(true, has_child(aContentChild, "hash"));
        CPPUNIT_ASSERT_EQUAL(std::string("false"), aContentChild.get_child("initVisible").get_value<std::string>());
        CPPUNIT_ASSERT_EQUAL(std::string("bitmap"), aContentChild.get_child("type").get_value<std::string>());
        CPPUNIT_ASSERT_EQUAL(true, has_child(aContentChild, "bounds"));

        CPPUNIT_ASSERT_EQUAL(true, has_child(aContentChild, "content"));
        auto aContentChildChild = aContentChild.get_child("content");
        CPPUNIT_ASSERT_EQUAL(std::string("%IMAGETYPE%"), aContentChildChild.get_child("type").get_value<std::string>());
        CPPUNIT_ASSERT_EQUAL(std::string("%IMAGECHECKSUM%"), aContentChildChild.get_child("checksum").get_value<std::string>());
    }

    {
        std::vector<sal_uInt8> pBuffer(nViewWidth * nViewHeight * 4);
        bool bIsBitmapLayer = false;
        double dScale = 1.0;
        std::string aJson;
        CPPUNIT_ASSERT(!pXImpressDocument->renderNextSlideLayer(pBuffer.data(), bIsBitmapLayer, dScale, aJson));

        debugWriteImageToFile(3, pBuffer, nViewWidth, nViewHeight, aJson.c_str());

        boost::property_tree::ptree aTree;
        readJSON(aTree, aJson);

        CPPUNIT_ASSERT_EQUAL(std::string("DrawPage"), aTree.get_child("group").get_value<std::string>());
        CPPUNIT_ASSERT_EQUAL(2, aTree.get_child("index").get_value<int>());
        CPPUNIT_ASSERT_EQUAL(std::string("animated"), aTree.get_child("type").get_value<std::string>());
        CPPUNIT_ASSERT_EQUAL(true, has_child(aTree, "slideHash"));

        CPPUNIT_ASSERT_EQUAL(true, has_child(aTree, "content"));
        auto aContentChild = aTree.get_child("content");
        CPPUNIT_ASSERT_EQUAL(true, has_child(aContentChild, "hash"));
        CPPUNIT_ASSERT_EQUAL(std::string("false"), aContentChild.get_child("initVisible").get_value<std::string>());
        CPPUNIT_ASSERT_EQUAL(std::string("bitmap"), aContentChild.get_child("type").get_value<std::string>());
        CPPUNIT_ASSERT_EQUAL(true, has_child(aContentChild, "bounds"));

        CPPUNIT_ASSERT_EQUAL(true, has_child(aContentChild, "content"));
        auto aContentChildChild = aContentChild.get_child("content");
        CPPUNIT_ASSERT_EQUAL(std::string("%IMAGETYPE%"), aContentChildChild.get_child("type").get_value<std::string>());
        CPPUNIT_ASSERT_EQUAL(std::string("%IMAGECHECKSUM%"), aContentChildChild.get_child("checksum").get_value<std::string>());
    }

    {
        std::vector<sal_uInt8> pBuffer(nViewWidth * nViewHeight * 4);
        bool bIsBitmapLayer = false;
        double dScale = 1.0;
        std::string aJson;
        CPPUNIT_ASSERT(!pXImpressDocument->renderNextSlideLayer(pBuffer.data(), bIsBitmapLayer, dScale, aJson));

        debugWriteImageToFile(4, pBuffer, nViewWidth, nViewHeight, aJson.c_str());

        boost::property_tree::ptree aTree;
        readJSON(aTree, aJson);

        CPPUNIT_ASSERT_EQUAL(std::string("DrawPage"), aTree.get_child("group").get_value<std::string>());
        CPPUNIT_ASSERT_EQUAL(3, aTree.get_child("index").get_value<int>());
        CPPUNIT_ASSERT_EQUAL(std::string("animated"), aTree.get_child("type").get_value<std::string>());
        CPPUNIT_ASSERT_EQUAL(true, has_child(aTree, "slideHash"));

        CPPUNIT_ASSERT_EQUAL(true, has_child(aTree, "content"));
        auto aContentChild = aTree.get_child("content");
        CPPUNIT_ASSERT_EQUAL(true, has_child(aContentChild, "hash"));
        CPPUNIT_ASSERT_EQUAL(std::string("false"), aContentChild.get_child("initVisible").get_value<std::string>());
        CPPUNIT_ASSERT_EQUAL(std::string("bitmap"), aContentChild.get_child("type").get_value<std::string>());
        CPPUNIT_ASSERT_EQUAL(true, has_child(aContentChild, "bounds"));

        CPPUNIT_ASSERT_EQUAL(true, has_child(aContentChild, "content"));
        auto aContentChildChild = aContentChild.get_child("content");
        CPPUNIT_ASSERT_EQUAL(std::string("%IMAGETYPE%"), aContentChildChild.get_child("type").get_value<std::string>());
        CPPUNIT_ASSERT_EQUAL(std::string("%IMAGECHECKSUM%"), aContentChildChild.get_child("checksum").get_value<std::string>());
    }

    // Check we are done
    {
        std::vector<sal_uInt8> pBuffer(nViewWidth * nViewHeight * 4);
        bool bIsBitmapLayer = false;
        double dScale = 1.0;
        std::string aJson;
        CPPUNIT_ASSERT(pXImpressDocument->renderNextSlideLayer(pBuffer.data(), bIsBitmapLayer, dScale, aJson));
        CPPUNIT_ASSERT(aJson.empty());
    }
}

CPPUNIT_TEST_FIXTURE(SdTiledRenderingTest, testSlideshowLayeredRendering_Animation_TextBox_SecondParagraphMultipleEffects)
{
    // Check rendering of animated paragraphs in a text box when there are multiple effects for one paragraph

    SdXImpressDocument* pXImpressDocument = createDoc("SlideRenderingTest_Animations_SecondParagraphMultipleEffects.odp");
    pXImpressDocument->initializeForTiledRendering(cpo::uno::Sequence<beans::PropertyValue>());
    sd::ViewShell* pViewShell = pXImpressDocument->GetDocShell()->GetViewShell();
    CPPUNIT_ASSERT(pViewShell);
    SdPage* pPage = pViewShell->GetActualPage();
    CPPUNIT_ASSERT(pPage);
    sal_Int32 nViewWidth = 2000;
    sal_Int32 nViewHeight = 2000;

    std::string sHash = GetSlideHash(pXImpressDocument, 0);
    CPPUNIT_ASSERT(pXImpressDocument->createSlideRenderer(OString(sHash), 0, nViewWidth, nViewHeight, true, true));
    CPPUNIT_ASSERT_EQUAL(sal_Int32(2000), nViewWidth);
    CPPUNIT_ASSERT_EQUAL(sal_Int32(1125), nViewHeight);

    {
        std::vector<sal_uInt8> pBuffer(nViewWidth * nViewHeight * 4);
        bool bIsBitmapLayer = false;
        double dScale = 1.0;
        std::string aJson;
        CPPUNIT_ASSERT(!pXImpressDocument->renderNextSlideLayer(pBuffer.data(), bIsBitmapLayer, dScale, aJson));

        debugWriteImageToFile(1, pBuffer, nViewWidth, nViewHeight, aJson.c_str());

        boost::property_tree::ptree aTree;
        readJSON(aTree, aJson);

        CPPUNIT_ASSERT_EQUAL(std::string("Background"), aTree.get_child("group").get_value<std::string>());
        CPPUNIT_ASSERT_EQUAL(0, aTree.get_child("index").get_value<int>());
        CPPUNIT_ASSERT_EQUAL(std::string("bitmap"), aTree.get_child("type").get_value<std::string>());
        CPPUNIT_ASSERT_EQUAL(true, has_child(aTree, "slideHash"));

        CPPUNIT_ASSERT_EQUAL(true, has_child(aTree, "content"));
        auto aContentChild = aTree.get_child("content");
        CPPUNIT_ASSERT_EQUAL(std::string("%IMAGETYPE%"), aContentChild.get_child("type").get_value<std::string>());
        CPPUNIT_ASSERT_EQUAL(std::string("%IMAGECHECKSUM%"), aContentChild.get_child("checksum").get_value<std::string>());
    }

    {
        std::vector<sal_uInt8> pBuffer(nViewWidth * nViewHeight * 4);
        bool bIsBitmapLayer = false;
        double dScale = 1.0;
        std::string aJson;
        CPPUNIT_ASSERT(!pXImpressDocument->renderNextSlideLayer(pBuffer.data(), bIsBitmapLayer, dScale, aJson));

        debugWriteImageToFile(2, pBuffer, nViewWidth, nViewHeight, aJson.c_str());

        boost::property_tree::ptree aTree;
        readJSON(aTree, aJson);

        CPPUNIT_ASSERT_EQUAL(std::string("DrawPage"), aTree.get_child("group").get_value<std::string>());
        CPPUNIT_ASSERT_EQUAL(0, aTree.get_child("index").get_value<int>());
        CPPUNIT_ASSERT_EQUAL(std::string("bitmap"), aTree.get_child("type").get_value<std::string>());
        CPPUNIT_ASSERT_EQUAL(true, has_child(aTree, "slideHash"));

        CPPUNIT_ASSERT_EQUAL(true, has_child(aTree, "content"));
        auto aContentChild = aTree.get_child("content");
        CPPUNIT_ASSERT_EQUAL(std::string("%IMAGETYPE%"), aContentChild.get_child("type").get_value<std::string>());
        CPPUNIT_ASSERT_EQUAL(std::string("%IMAGECHECKSUM%"), aContentChild.get_child("checksum").get_value<std::string>());
    }

    {
        std::vector<sal_uInt8> pBuffer(nViewWidth * nViewHeight * 4);
        bool bIsBitmapLayer = false;
        double dScale = 1.0;
        std::string aJson;
        CPPUNIT_ASSERT(!pXImpressDocument->renderNextSlideLayer(pBuffer.data(), bIsBitmapLayer, dScale, aJson));

        debugWriteImageToFile(3, pBuffer, nViewWidth, nViewHeight, aJson.c_str());

        boost::property_tree::ptree aTree;
        readJSON(aTree, aJson);

        CPPUNIT_ASSERT_EQUAL(std::string("DrawPage"), aTree.get_child("group").get_value<std::string>());
        CPPUNIT_ASSERT_EQUAL(1, aTree.get_child("index").get_value<int>());
        CPPUNIT_ASSERT_EQUAL(std::string("animated"), aTree.get_child("type").get_value<std::string>());
        CPPUNIT_ASSERT_EQUAL(true, has_child(aTree, "slideHash"));

        CPPUNIT_ASSERT_EQUAL(true, has_child(aTree, "content"));
        auto aContentChild = aTree.get_child("content");
        CPPUNIT_ASSERT_EQUAL(true, has_child(aContentChild, "hash"));
        CPPUNIT_ASSERT_EQUAL(std::string("false"), aContentChild.get_child("initVisible").get_value<std::string>());
        CPPUNIT_ASSERT_EQUAL(std::string("bitmap"), aContentChild.get_child("type").get_value<std::string>());
        CPPUNIT_ASSERT_EQUAL(true, has_child(aContentChild, "bounds"));

        CPPUNIT_ASSERT_EQUAL(true, has_child(aContentChild, "content"));
        auto aContentChildChild = aContentChild.get_child("content");
        CPPUNIT_ASSERT_EQUAL(std::string("%IMAGETYPE%"), aContentChildChild.get_child("type").get_value<std::string>());
        CPPUNIT_ASSERT_EQUAL(std::string("%IMAGECHECKSUM%"), aContentChildChild.get_child("checksum").get_value<std::string>());
    }

    // Check we are done
    {
        std::vector<sal_uInt8> pBuffer(nViewWidth * nViewHeight * 4);
        bool bIsBitmapLayer = false;
        double dScale = 1.0;
        std::string aJson;
        CPPUNIT_ASSERT(pXImpressDocument->renderNextSlideLayer(pBuffer.data(), bIsBitmapLayer, dScale, aJson));
        CPPUNIT_ASSERT(aJson.empty());
    }
}

CPPUNIT_TEST_FIXTURE(SdTiledRenderingTest, testSlideshowLayeredRendering_Animation_DifferentKindOfTextBox)
{
    SdXImpressDocument* pXImpressDocument = createDoc("SlideRenderingTest_Animations_DifferentKindOfTextBox.odp");
    pXImpressDocument->initializeForTiledRendering(cpo::uno::Sequence<beans::PropertyValue>());
    sd::ViewShell* pViewShell = pXImpressDocument->GetDocShell()->GetViewShell();
    CPPUNIT_ASSERT(pViewShell);
    SdPage* pPage = pViewShell->GetActualPage();
    CPPUNIT_ASSERT(pPage);
    sal_Int32 nViewWidth = 2000;
    sal_Int32 nViewHeight = 2000;

    std::string sHash = GetSlideHash(pXImpressDocument, 0);
    CPPUNIT_ASSERT(pXImpressDocument->createSlideRenderer(OString(sHash), 0, nViewWidth, nViewHeight, true, true));
    CPPUNIT_ASSERT_EQUAL(sal_Int32(2000), nViewWidth);
    CPPUNIT_ASSERT_EQUAL(sal_Int32(1500), nViewHeight);

    std::vector<std::string> aBufferHashes;

    {
        std::vector<sal_uInt8> pBuffer(nViewWidth * nViewHeight * 4);
        bool bIsBitmapLayer = false;
        double dScale = 1.0;
        std::string aJson;
        CPPUNIT_ASSERT(!pXImpressDocument->renderNextSlideLayer(pBuffer.data(), bIsBitmapLayer, dScale, aJson));

        // Remember the hash of the buffer for uniqueness check
        auto aBufferHash = comphelper::Hash::calculateHash(pBuffer.data(), pBuffer.size(), comphelper::HashType::SHA1);
        aBufferHashes.push_back(comphelper::hashToString(aBufferHash));

        debugWriteImageToFile(1, pBuffer, nViewWidth, nViewHeight, aJson.c_str());

        boost::property_tree::ptree aTree;
        readJSON(aTree, aJson);

        CPPUNIT_ASSERT_EQUAL(std::string("Background"), aTree.get_child("group").get_value<std::string>());
        CPPUNIT_ASSERT_EQUAL(0, aTree.get_child("index").get_value<int>());
        CPPUNIT_ASSERT_EQUAL(std::string("bitmap"), aTree.get_child("type").get_value<std::string>());
        CPPUNIT_ASSERT_EQUAL(true, has_child(aTree, "slideHash"));

        CPPUNIT_ASSERT_EQUAL(true, has_child(aTree, "content"));
        auto aContentChild = aTree.get_child("content");
        CPPUNIT_ASSERT_EQUAL(std::string("%IMAGETYPE%"), aContentChild.get_child("type").get_value<std::string>());
        CPPUNIT_ASSERT_EQUAL(std::string("%IMAGECHECKSUM%"), aContentChild.get_child("checksum").get_value<std::string>());
    }

    {
        std::vector<sal_uInt8> pBuffer(nViewWidth * nViewHeight * 4);
        bool bIsBitmapLayer = false;
        double dScale = 1.0;
        std::string aJson;
        CPPUNIT_ASSERT(!pXImpressDocument->renderNextSlideLayer(pBuffer.data(), bIsBitmapLayer, dScale, aJson));

        // Remember the hash of the buffer for uniqueness check
        auto aBufferHash = comphelper::Hash::calculateHash(pBuffer.data(), pBuffer.size(), comphelper::HashType::SHA1);
        aBufferHashes.push_back(comphelper::hashToString(aBufferHash));

        debugWriteImageToFile(2, pBuffer, nViewWidth, nViewHeight, aJson.c_str());

        boost::property_tree::ptree aTree;
        readJSON(aTree, aJson);

        CPPUNIT_ASSERT_EQUAL(std::string("DrawPage"), aTree.get_child("group").get_value<std::string>());
        CPPUNIT_ASSERT_EQUAL(0, aTree.get_child("index").get_value<int>());
        CPPUNIT_ASSERT_EQUAL(std::string("bitmap"), aTree.get_child("type").get_value<std::string>());
        CPPUNIT_ASSERT_EQUAL(true, has_child(aTree, "slideHash"));

        CPPUNIT_ASSERT_EQUAL(true, has_child(aTree, "content"));
        auto aContentChild = aTree.get_child("content");
        CPPUNIT_ASSERT_EQUAL(std::string("%IMAGETYPE%"), aContentChild.get_child("type").get_value<std::string>());
        CPPUNIT_ASSERT_EQUAL(std::string("%IMAGECHECKSUM%"), aContentChild.get_child("checksum").get_value<std::string>());
    }

    {
        std::vector<sal_uInt8> pBuffer(nViewWidth * nViewHeight * 4);
        bool bIsBitmapLayer = false;
        double dScale = 1.0;
        std::string aJson;
        CPPUNIT_ASSERT(!pXImpressDocument->renderNextSlideLayer(pBuffer.data(), bIsBitmapLayer, dScale, aJson));

        // Remember the hash of the buffer for uniqueness check
        auto aBufferHash = comphelper::Hash::calculateHash(pBuffer.data(), pBuffer.size(), comphelper::HashType::SHA1);
        aBufferHashes.push_back(comphelper::hashToString(aBufferHash));

        debugWriteImageToFile(3, pBuffer, nViewWidth, nViewHeight, aJson.c_str());

        boost::property_tree::ptree aTree;
        readJSON(aTree, aJson);

        CPPUNIT_ASSERT_EQUAL(std::string("DrawPage"), aTree.get_child("group").get_value<std::string>());
        CPPUNIT_ASSERT_EQUAL(1, aTree.get_child("index").get_value<int>());
        CPPUNIT_ASSERT_EQUAL(std::string("animated"), aTree.get_child("type").get_value<std::string>());
        CPPUNIT_ASSERT_EQUAL(true, has_child(aTree, "slideHash"));

        CPPUNIT_ASSERT_EQUAL(true, has_child(aTree, "content"));
        auto aContentChild = aTree.get_child("content");
        CPPUNIT_ASSERT_EQUAL(true, has_child(aContentChild, "hash"));
        CPPUNIT_ASSERT_EQUAL(std::string("false"), aContentChild.get_child("initVisible").get_value<std::string>());
        CPPUNIT_ASSERT_EQUAL(std::string("bitmap"), aContentChild.get_child("type").get_value<std::string>());
        CPPUNIT_ASSERT_EQUAL(true, has_child(aContentChild, "bounds"));

        CPPUNIT_ASSERT_EQUAL(true, has_child(aContentChild, "content"));
        auto aContentChildChild = aContentChild.get_child("content");
        CPPUNIT_ASSERT_EQUAL(std::string("%IMAGETYPE%"), aContentChildChild.get_child("type").get_value<std::string>());
        CPPUNIT_ASSERT_EQUAL(std::string("%IMAGECHECKSUM%"), aContentChildChild.get_child("checksum").get_value<std::string>());
    }

    // check if all hashes are unique
    CPPUNIT_ASSERT(is_unique(aBufferHashes));

    // Check we are done
    {
        std::vector<sal_uInt8> pBuffer(nViewWidth * nViewHeight * 4);
        bool bIsBitmapLayer = false;
        double dScale = 1.0;
        std::string aJson;
        CPPUNIT_ASSERT(pXImpressDocument->renderNextSlideLayer(pBuffer.data(), bIsBitmapLayer, dScale, aJson));
        CPPUNIT_ASSERT(aJson.empty());
    }
}

namespace {

/// Test-local XTransferable that provides markdown content.
class MarkdownTransferable : public cppu::WeakImplHelper<css::datatransfer::XTransferable>
{
    css::datatransfer::DataFlavor m_aFlavor;
    OUString m_aString;

public:
    MarkdownTransferable(std::string_view rMarkdown)
    {
        m_aFlavor.MimeType = u"text/markdown"_ustr;
        m_aFlavor.HumanPresentableName = u"text/markdown"_ustr;
        m_aFlavor.DataType = cppu::UnoType<OUString>::get();
        m_aString = OUString(rMarkdown.data(), rMarkdown.size(), RTL_TEXTENCODING_UTF8);
    }

    cpo::uno::Any getTransferData(const css::datatransfer::DataFlavor& rFlavor) override
    {
        if (rFlavor.MimeType == m_aFlavor.MimeType && rFlavor.DataType == m_aFlavor.DataType)
            return cpo::uno::Any(m_aString);
        return {};
    }

    cpo::uno::Sequence<css::datatransfer::DataFlavor> getTransferDataFlavors() override
    {
        return { m_aFlavor };
    }

    bool isDataFlavorSupported(const css::datatransfer::DataFlavor& rFlavor) override
    {
        return rFlavor.MimeType == m_aFlavor.MimeType && rFlavor.DataType == m_aFlavor.DataType;
    }
};

} // anonymous namespace

CPPUNIT_TEST_FIXTURE(SdTiledRenderingTest, testPasteMarkdownInEditMode)
{
    // Given a document with a textbox in text edit mode:
    SdXImpressDocument* pXImpressDocument = createDoc("paste-undo.fodp");
    sd::ViewShell* pViewShell = pXImpressDocument->GetDocShell()->GetViewShell();
    SdPage* pActualPage = pViewShell->GetActualPage();
    SdrObject* pObject = pActualPage->GetObj(0);
    SdrView* pView = pViewShell->GetView();
    pView->MarkObj(pObject, pView->GetSdrPageView());
    pView->SdrBeginTextEdit(pObject);
    CPPUNIT_ASSERT(pView->GetTextEditObject());
    pXImpressDocument->postKeyEvent(COKitKeyEventType::DOWN, 0, KEY_HOME);
    pXImpressDocument->postKeyEvent(COKitKeyEventType::UP, 0, KEY_HOME);
    EditView& rEditView = pView->GetTextEditOutlinerView()->GetEditView();

    // Select all text:
    rEditView.SetSelection(ESelection(0, 0, EE_PARA_MAX, EE_TEXTPOS_MAX));

    // Set markdown content on the clipboard:
    cpo::uno::Reference<css::datatransfer::clipboard::XClipboard> xClip = rEditView.GetClipboard();
    CPPUNIT_ASSERT(xClip.is());
    xClip->setContents(new MarkdownTransferable("**bold** text"),
                       cpo::uno::Reference<css::datatransfer::clipboard::XClipboardOwner>());

    // When pasting:
    dispatchCommand(mxComponent, u".uno:Paste"_ustr, {});
    Scheduler::ProcessEventsToIdle();

    // Then the pasted text should contain "bold text" with bold formatting:
    SdrOutliner* pOutliner = pView->GetTextEditOutliner();
    CPPUNIT_ASSERT(pOutliner);
    const EditEngine& rEditEngine = pOutliner->GetEditEngine();
    OUString aText = rEditEngine.GetText();

    // Verify the markdown was parsed - text should contain the content:
    CPPUNIT_ASSERT_MESSAGE("Pasted text should contain 'bold'",
                           aText.indexOf("bold") >= 0);
    CPPUNIT_ASSERT_MESSAGE("Pasted text should contain 'text'",
                           aText.indexOf("text") >= 0);
    // The markdown asterisks should have been stripped (not literal **bold**):
    CPPUNIT_ASSERT_MESSAGE("Markdown should be parsed, not literal asterisks",
                           aText.indexOf("**") < 0);

    // Verify "bold" has WEIGHT_BOLD attribute by checking attributes at its position:
    OUString aPara0 = rEditEngine.GetText(sal_Int32(0));
    sal_Int32 nBoldStart = aPara0.indexOf("bold");
    CPPUNIT_ASSERT(nBoldStart >= 0);
    SfxItemSet aAttrs = rEditEngine.GetAttribs(0, nBoldStart, nBoldStart + 4);
    const SvxWeightItem& rWeight = aAttrs.Get(EE_CHAR_WEIGHT);
    CPPUNIT_ASSERT_EQUAL(WEIGHT_BOLD, rWeight.GetWeight());
}

namespace
{
/// Recursively traverse the JSON tree
void forEachPrimitive(const tools::JsonPath& rNode,
                      const std::function<void(const tools::JsonPath&)>& rVisitor)
{
    // Did we found a primitive
    if (rNode.has("type"))
        rVisitor(rNode);

    // Recurse into arrays
    for (const char* pArrayName : { "children", "primitives", "objects" })
    {
        if (const auto* pArray = rNode.find(pArrayName))
        {
            for (const auto& rChild : *pArray)
                forEachPrimitive(rNode.sub(rChild.second), rVisitor);
        }
    }
}

/// Collect all primitive types in the JSON tree
std::set<OString> collectPrimitiveTypes(const tools::JsonPath& rJson)
{
    std::set<OString> aTypes;
    forEachPrimitive(rJson, [&aTypes](const tools::JsonPath& rNode) {
        if (auto sType = rNode.getString("type"))
            aTypes.insert(*sType);
    });
    return aTypes;
}

/// Collect all "text" values from the JSON primitive tree.
std::vector<OString> collectPrimitiveTexts(const tools::JsonPath& rJson)
{
    std::vector<OString> aTexts;
    forEachPrimitive(rJson, [&aTexts](const tools::JsonPath& rNode)
    {
        if (auto sText = rNode.getString("text"))
            aTexts.push_back(*sText);
    });
    return aTexts;
}
} // anonymous namespace

CPPUNIT_TEST_FIXTURE(SdTiledRenderingTest, testPaintVectorPrimitives)
{
    SdXImpressDocument* pXImpressDocument = createDoc("SlideExample.odp");
    CPPUNIT_ASSERT(pXImpressDocument);

    // Request vector content for the first slide, named by its page id.
    const SdPage* pSlide = pXImpressDocument->GetDoc()->GetSdPage(0, PageKind::Standard);
    const OString aCommand = ".uno:VectorPrimitives?partid=" + pSlide->GetGuid().getString();
    tools::JsonWriter aJsonWriter;
    pXImpressDocument->getCommandValues(aJsonWriter, KitParsedCommand::parse(
                                                         aCommand));
    OString aResult = aJsonWriter.finishAndGetAsOString();

    // Is JSON empty
    CPPUNIT_ASSERT(!aResult.isEmpty());

    // Parse and verify JSON structure
    auto aJson = JsonTestTools::parseJson(aResult);

    // Must have a "vectorprimitives"
    CPPUNIT_ASSERT_EQUAL("vectorprimitives"_ostr, aJson.getString("/type").value_or(OString()));

    // The page is the first object, and it carries the page rectangle and
    // everything that lies behind the objects on it.
    CPPUNIT_ASSERT_EQUAL("page"_ostr, aJson.getString("/objects/0/kind").value_or(OString()));
    CPPUNIT_ASSERT(aJson.getInt("/objects/0/width").value_or(0) > 0);
    CPPUNIT_ASSERT(aJson.getInt("/objects/0/height").value_or(0) > 0);

    auto oMasterPrimitives = aJson.at("/objects/0/primitives");
    CPPUNIT_ASSERT(oMasterPrimitives.has_value());
    // The page carries what lies behind the objects and is its own: the document background
    // and the gradient the master defines. The master's placeholders this slide fills in are
    // objects of the slide rather than part of the page.
    size_t nNumberOfMasterPrimitives = 0;
    bool bHasDocumentBackground = false;
    bool bHasGradient = false;
    for (const auto& rPrimitive : oMasterPrimitives->tree())
    {
        ++nNumberOfMasterPrimitives;
        tools::JsonPath aPrimitive = oMasterPrimitives->sub(rPrimitive.second);
        OString sType = aPrimitive.getString("type").value_or(OString());
        if (sType == "backgroundcolor")
        {
            // The document background is a setting of the view, so it names no color.
            bHasDocumentBackground |= !aPrimitive.has("color");
        }
        else if (sType == "polyPolygonGradient")
        {
            bHasGradient = true;
            // Verify gradient has color stops
            CPPUNIT_ASSERT_EQUAL("linear"_ostr,
                                 aPrimitive.getString("gradient/style").value_or(OString()));
            CPPUNIT_ASSERT(aPrimitive.has("gradient/colorStops"));
        }
    }
    CPPUNIT_ASSERT_EQUAL(size_t(2), nNumberOfMasterPrimitives);
    CPPUNIT_ASSERT_MESSAGE("Expecting the document background", bHasDocumentBackground);
    CPPUNIT_ASSERT_MESSAGE("Expecting gradient background", bHasGradient);

    // Check slide objects
    auto oObjects = aJson.at("/objects");
    CPPUNIT_ASSERT(oObjects.has_value());
    for (const auto& rObject : oObjects->tree())
    {
        tools::JsonPath aObject = oObjects->sub(rObject.second);
        CPPUNIT_ASSERT(aObject.has("id"));
        CPPUNIT_ASSERT(aObject.has("primitives"));
    }

    // Check number of objects is what we expect: the page, the footer this slide fills in, and
    // the ten objects it holds of its own. The slide number is turned off on this slide, so it
    // gets no copy, and the text box the master carries is the master's to send.
    CPPUNIT_ASSERT_EQUAL(size_t(12), aJson.getSize("/objects").value_or(0));

    // A copy of a master placeholder says whose it is, so a reader draws it with the master
    // rather than with the objects of the slide.
    size_t nMasterContent = 0;
    for (const auto& rObject : oObjects->tree())
    {
        if (oObjects->sub(rObject.second).getBool("masterContent").value_or(false))
            ++nMasterContent;
    }
    CPPUNIT_ASSERT_EQUAL(size_t(1), nMasterContent);

    // Collect all primitive types in the JSON tree.
    std::set<OString> aTypes = collectPrimitiveTypes(aJson);

    // Verify specific primitive types are present
    CPPUNIT_ASSERT_MESSAGE("Expecting polyPolygonColor", aTypes.count("polyPolygonColor"_ostr) > 0);
    CPPUNIT_ASSERT_MESSAGE("Expecting textSimplePortion", aTypes.count("textSimplePortion"_ostr) > 0);
    CPPUNIT_ASSERT_MESSAGE("Expecting polygonStrokeArrow", aTypes.count("polygonStrokeArrow"_ostr) > 0);
    CPPUNIT_ASSERT_MESSAGE("Expecting graphic", aTypes.count("graphic"_ostr) > 0);
    CPPUNIT_ASSERT_MESSAGE("Expecting shadow", aTypes.count("shadow"_ostr) > 0);
    CPPUNIT_ASSERT_MESSAGE("Expecting glow", aTypes.count("glow"_ostr) > 0);
    CPPUNIT_ASSERT_MESSAGE("Expecting polyPolygonAlphaGradient", aTypes.count("polyPolygonAlphaGradient"_ostr) > 0);

    // No unknown primitives
    CPPUNIT_ASSERT_EQUAL_MESSAGE("No 'unknown' primitive type expected", size_t(0), aTypes.count("unknown"_ostr));

    // Verify that field placeholders have been replaced.
    std::vector<OString> aTexts = collectPrimitiveTexts(aJson);
    for (const auto& rText : aTexts)
    {
        CPPUNIT_ASSERT_MESSAGE("<number> was not replaced", rText.indexOf("<number>") < 0);
        CPPUNIT_ASSERT_MESSAGE("<date/time> was not replaced", rText.indexOf("<date/time>") < 0);
        CPPUNIT_ASSERT_MESSAGE("<footer> was not replaced", rText.indexOf("<footer>") < 0);
        CPPUNIT_ASSERT_MESSAGE("<header> was not replaced", rText.indexOf("<header>") < 0);
    }
}

CPPUNIT_TEST_FIXTURE(SdTiledRenderingTest, testPaintVectorPrimitivesMasterPagePlaceholderFilter)
{
    // Verify that Title and Outline placeholder text boxes on the master page
    // are filtered out when rendering a normal slide.

    SdXImpressDocument* pXImpressDocument = createDoc("MasterPagePlaceholderTest.fodp");
    CPPUNIT_ASSERT(pXImpressDocument);

    const SdPage* pSlide = pXImpressDocument->GetDoc()->GetSdPage(0, PageKind::Standard);
    const OString aCommand = ".uno:VectorPrimitives?partid=" + pSlide->GetGuid().getString();
    tools::JsonWriter aJsonWriter;
    pXImpressDocument->getCommandValues(aJsonWriter, KitParsedCommand::parse(
                                                         aCommand));
    OString aResult = aJsonWriter.finishAndGetAsOString();
    CPPUNIT_ASSERT(!aResult.isEmpty());

    auto aJson = JsonTestTools::parseJson(aResult);

    // The master page of the test document has only two presentation
    // placeholders (title + outline) which must be filtered out.
    auto oMasterPage = aJson.at("/objects/0");
    CPPUNIT_ASSERT(oMasterPage.has_value());
    CPPUNIT_ASSERT_EQUAL("page"_ostr, oMasterPage->getString("kind").value_or(OString()));

    std::vector<OString> aMasterTexts;
    forEachPrimitive(*oMasterPage, [&aMasterTexts](const tools::JsonPath& rNode)
    {
        if (auto sText = rNode.getString("text"))
            aMasterTexts.push_back(*sText);
    });
    CPPUNIT_ASSERT_EQUAL_MESSAGE(
        "Master page title/outline placeholder text must be filtered out",
        size_t(0), aMasterTexts.size());

    // The slide itself should still contain its rectangle, after the page.
    CPPUNIT_ASSERT_EQUAL(size_t(2), aJson.getSize("/objects").value_or(0));
}

#ifndef _WIN32 // osl_setTimezone has no effect on Windows
CPPUNIT_TEST_FIXTURE(SdTiledRenderingTest, testAnnotationDateTimeUsesViewTimezone)
{
    // A new annotation and a reply to it are both stamped with the clock of the timezone their
    // author reads.
    createDoc("dummy.odp", comphelper::InitPropertySequence({
                               { u".uno:Author"_ustr, cpo::uno::Any(u"Kit User1"_ustr) },
                           }));
    SdTestViewCallback aView;

    // The server keeps time in UTC and the author reads the clock in Kolkata, which is five and a
    // half hours ahead of it the whole year round.
    const std::pair<bool, OUString> aOldDefaultTimezone = KitHelper::getDefaultTimezone();
    comphelper::ScopeGuard aRestoreTimezone(
        [aOldDefaultTimezone]()
        {
            KitHelper::setDefaultTimezone(aOldDefaultTimezone.first, aOldDefaultTimezone.second);
            comphelper::COKit::setTimezone(aOldDefaultTimezone.first, aOldDefaultTimezone.second);
        });
    KitHelper::setDefaultTimezone(true, u"UTC"_ustr);
    comphelper::COKit::setTimezone(true, u"UTC"_ustr);
    KitHelper::setViewTimezone(KitHelper::getCurrentView(), true, u"Asia/Kolkata"_ustr);
    const tools::Time aAuthorOffset(5, 30);

    // Both readings are in the server's zone, so the annotation has to fall between them once the
    // author's offset is added.
    const DateTime aBefore(DateTime::SYSTEM);
    dispatchCommand(mxComponent, u".uno:InsertAnnotation"_ustr,
                    comphelper::InitPropertySequence({
                        { u"Text"_ustr, cpo::uno::Any(u"a comment"_ustr) },
                    }));
    Scheduler::ProcessEventsToIdle();
    const DateTime aAfter(DateTime::SYSTEM);

    // An annotation stamp carries whole seconds, so the lower bound drops its fraction too.
    DateTime aExpectedFrom = aBefore + aAuthorOffset;
    aExpectedFrom.SetNanoSec(0);
    const DateTime aExpectedTo = aAfter + aAuthorOffset;
    css::util::DateTime aParsed;
    OUString aDateTime = OUString::createFromAscii(
        aView.m_aCommentCallbackResult.get<std::string>("dateTime"));
    CPPUNIT_ASSERT(utl::ISO8601parseDateTime(aDateTime, aParsed));
    // Without the accompanying fix in place, this test would have failed: the annotation carried
    // the server's own reading of the clock, five and a half hours behind the author's.
    CPPUNIT_ASSERT(DateTime(aParsed).IsBetween(aExpectedFrom, aExpectedTo));

    const int nComment = aView.m_aCommentCallbackResult.get<int>("id");
    dispatchCommand(mxComponent, u".uno:ReplyToAnnotation"_ustr,
                    comphelper::InitPropertySequence({
                        { u"Id"_ustr, cpo::uno::Any(OUString::number(nComment)) },
                        { u"Text"_ustr, cpo::uno::Any(u"a reply"_ustr) },
                    }));
    Scheduler::ProcessEventsToIdle();
    const DateTime aAfterReply(DateTime::SYSTEM);

    // A reply carries the time it was written, in the same zone.
    aDateTime = OUString::createFromAscii(
        aView.m_aCommentCallbackResult.get<std::string>("dateTime"));
    CPPUNIT_ASSERT(utl::ISO8601parseDateTime(aDateTime, aParsed));
    CPPUNIT_ASSERT(DateTime(aParsed).IsBetween(aExpectedFrom, aAfterReply + aAuthorOffset));
}
#endif

CPPUNIT_TEST_FIXTURE(SdTiledRenderingTest, testOpenEditRaisesTheVectorVersion)
{
    // A reader that draws from the model hears nothing from the view object
    // contacts, so a change made while the text edit is still open has to raise
    // the part's version. Beginning the edit raises it anyway, so what matters is
    // that a further change inside the same edit raises it too.

    SdXImpressDocument* pXImpressDocument = createDoc("dummy.odp");
    CPPUNIT_ASSERT(pXImpressDocument);
    sd::ViewShell* pViewShell = pXImpressDocument->GetDocShell()->GetViewShell();
    setupCOKitViewCallback(pViewShell->GetViewShellBase());

    auto aPartVersion = [pXImpressDocument]() -> sal_Int64 {
        tools::JsonWriter aJsonWriter;
        const SdPage* pSlide = pXImpressDocument->GetDoc()->GetSdPage(0, PageKind::Standard);
        const OString aCommand = ".uno:VectorPrimitives?partid=" + pSlide->GetGuid().getString();
        pXImpressDocument->getCommandValues(
            aJsonWriter,
            KitParsedCommand::parse(aCommand));
        const OString aResult = aJsonWriter.finishAndGetAsOString();
        auto oJson
            = tools::JsonPath::parse(aResult);
        CPPUNIT_ASSERT(oJson.has_value());
        return oJson->getInt("/version").value_or(-1);
    };

    // The first pull is what marks the model as drawn from.
    aPartVersion();

    SdrView* pView = pViewShell->GetView();
    pView->SdrBeginTextEdit(pViewShell->GetActualPage()->GetObj(0));
    CPPUNIT_ASSERT(pView->GetTextEditObject());
    pView->GetTextEditOutlinerView()->GetEditView().InsertText(u"Hello"_ustr);

    // The text edit announces a change only once its update timer runs out,
    // which takes longer than EDIT_UPDATEDATA_TIMEOUT.
    osl::Thread::wait(std::chrono::milliseconds(500));
    Scheduler::ProcessEventsToIdle();

    CPPUNIT_ASSERT_MESSAGE("the edit ended on its own", pView->GetTextEditObject());
    const sal_Int64 nAfterFirst = aPartVersion();

    pView->GetTextEditOutlinerView()->GetEditView().InsertText(u" there"_ustr);
    osl::Thread::wait(std::chrono::milliseconds(500));
    Scheduler::ProcessEventsToIdle();

    CPPUNIT_ASSERT_MESSAGE("the edit ended on its own", pView->GetTextEditObject());
    const sal_Int64 nAfterSecond = aPartVersion();
    pView->SdrEndTextEdit();

    CPPUNIT_ASSERT_GREATER(nAfterFirst, nAfterSecond);
}

namespace
{
/** Sends one request to the cleanup command of the view that is current, and comes back once the
    session has dealt with it. No turn of the scheduler is run here, so a run the request set going
    is still under way when this returns. */
void requestCleanup(const OUString& rRequestJson)
{
    SfxViewShell* pViewShell = SfxViewShell::Current();
    CPPUNIT_ASSERT(pViewShell);

    SfxStringItem aRequest(FN_PARAM_1, rRequestJson);
    pViewShell->GetViewFrame().GetDispatcher()->ExecuteList(SID_PRESENTATION_CLEANUP,
                                                            SfxCallMode::SYNCHRON, { &aRequest });
}

/** Every message of the given kind the cleanup command sent to the view, in the order they
    arrived, counting from the nFrom-th result the view has seen. */
std::vector<boost::property_tree::ptree>
cleanupEvents(const SdTestViewCallback& rView, std::string_view aEvent, std::size_t nFrom = 0)
{
    std::vector<boost::property_tree::ptree> aFound;
    for (std::size_t nResult = nFrom; nResult < rView.m_aCommandResults.size(); ++nResult)
    {
        const boost::property_tree::ptree& rResult = rView.m_aCommandResults[nResult];
        if (rResult.get("commandName", std::string()) != ".uno:PresentationCleanup")
            continue;

        const auto oPayload = rResult.get_child_optional("result");
        if (oPayload && oPayload->get("event", std::string()) == aEvent)
            aFound.push_back(*oPayload);
    }

    return aFound;
}

/** The first such message, or nothing when none of that kind arrived. */
std::optional<boost::property_tree::ptree>
firstCleanupEvent(const SdTestViewCallback& rView, std::string_view aEvent, std::size_t nFrom = 0)
{
    const std::vector<boost::property_tree::ptree> aFound = cleanupEvents(rView, aEvent, nFrom);
    if (aFound.empty())
        return std::nullopt;

    return aFound.front();
}

/** The reply the request that went out under the given number was answered with. */
std::optional<boost::property_tree::ptree> cleanupReply(const SdTestViewCallback& rView,
                                                        int nRequestId)
{
    for (const boost::property_tree::ptree& rReply : cleanupEvents(rView, "reply"))
    {
        if (rReply.get("request", 0) == nRequestId)
            return rReply;
    }

    return std::nullopt;
}

/** Reads the reason a reply gives, which is empty for a request that was accepted. */
std::string cleanupReplyReason(const SdTestViewCallback& rView, int nRequestId)
{
    const auto oReply = cleanupReply(rView, nRequestId);
    CPPUNIT_ASSERT(oReply);
    return oReply->get("reason", std::string());
}

/** The number the client knows the first row of the given kind by, or -1 when the list holds no
    such row. */
int cleanupRowId(const boost::property_tree::ptree& rList, std::string_view aCategory)
{
    for (const auto& rRow : rList.get_child("rows"))
    {
        if (rRow.second.get("category", std::string()) == aCategory)
            return rRow.second.get("id", 0);
    }

    return -1;
}

/** The categories the list says its scan looked for, joined in the order the list names them. */
std::string cleanupScannedCategories(const boost::property_tree::ptree& rList)
{
    std::string aJoined;
    for (const auto& rEntry : rList.get_child("scanned"))
    {
        if (!aJoined.empty())
            aJoined += ",";

        aJoined += rEntry.second.get_value<std::string>();
    }

    return aJoined;
}

/** Answers whether a message of the given kind has arrived. Everything that produces one runs on
    this thread, so the run is driven to its end by the turns of the scheduler this loop takes. The
    short pause between rounds leaves the machine free between turns of the scheduler, and the
    ceiling is far above what the work takes on a machine that is busy with something else. */
bool waitForCleanupEvent(const SdTestViewCallback& rView, std::string_view aEvent,
                         std::size_t nFrom = 0)
{
    const auto aDeadline = std::chrono::steady_clock::now() + std::chrono::seconds(10);
    while (std::chrono::steady_clock::now() < aDeadline)
    {
        if (!cleanupEvents(rView, aEvent, nFrom).empty())
            return true;

        Scheduler::ProcessEventsToIdle();

        const TimeValue aPause{ 0, 5 * 1000 * 1000 };
        osl::Thread::wait(aPause);
    }

    return !cleanupEvents(rView, aEvent, nFrom).empty();
}

/** The image the given slide of the deck holds at the given place in its object list. */
SdrGrafObj& imageOnSlide(SdDrawDocument& rDocument, sal_uInt16 nSlide, sal_uInt32 nIndex)
{
    SdPage* pPage = rDocument.GetSdPage(nSlide, PageKind::Standard);
    CPPUNIT_ASSERT(pPage);

    auto* pObject = dynamic_cast<SdrGrafObj*>(pPage->GetObj(nIndex));
    CPPUNIT_ASSERT(pObject);

    return *pObject;
}

/** Keeps the right half and the bottom half of the picture the object draws off the slide. A crop
    is written in hundredths of a millimetre against the size of the whole picture, and a picture
    that knows itself in pixels is measured on the default device to get there. */
void cropAwayThreeQuarters(SdrGrafObj& rObject)
{
    const Graphic& rGraphic = rObject.GetGraphic();
    const MapMode aMap100(MapUnit::Map100thMM);
    const Size aPictureSize
        = rGraphic.GetPrefMapMode().GetMapUnit() == MapUnit::MapPixel
              ? Application::GetDefaultDevice()->PixelToLogic(rGraphic.GetPrefSize(), aMap100)
              : OutputDevice::LogicToLogic(rGraphic.GetPrefSize(), rGraphic.GetPrefMapMode(),
                                           aMap100);

    const text::GraphicCrop aCrop(0, aPictureSize.Height() / 2, 0, aPictureSize.Width() / 2);

    uno::Reference<beans::XPropertySet> xShape(rObject.getUnoShape());
    CPPUNIT_ASSERT(xShape.is());
    xShape->setPropertyValue(u"GraphicCrop"_ustr, cpo::uno::Any(aCrop));
}
}

CPPUNIT_TEST_FIXTURE(SdTiledRenderingTest, testPresentationCleanupScan)
{
    // A scan asked for over the cleanup command answers the request that asked for it, sends the
    // list of what it found, and says when the run has settled.
    loadFromURL(m_directories.getURLFromSrc(u"/sd/qa/unit/data/presentation-lint.fodp"));
    auto pXImpressDocument = dynamic_cast<SdXImpressDocument*>(mxComponent.get());
    CPPUNIT_ASSERT(pXImpressDocument);
    pXImpressDocument->initializeForTiledRendering(cpo::uno::Sequence<beans::PropertyValue>());
    SdTestViewCallback aView;

    cpo::uno::Sequence<beans::PropertyValue> aArgs = {
        comphelper::makePropertyValue(u"DataJson"_ustr,
                                      u"{\"action\":\"scan\",\"request\":7}"_ustr),
    };
    dispatchCommand(mxComponent, u".uno:PresentationCleanup"_ustr, aArgs);

    CPPUNIT_ASSERT_MESSAGE("the scan never reported finishing",
                           waitForCleanupEvent(aView, "finished"));

    const auto oReply = cleanupReply(aView, 7);
    CPPUNIT_ASSERT(oReply);
    CPPUNIT_ASSERT(oReply->get("ok", false));

    // The list names the oversized images of the deck, its hidden slide and the master slide no
    // slide uses. The speaker notes and the embedded objects are only reported for a deck that is
    // being prepared to hand out, which this scan did not ask for.
    const auto oList = firstCleanupEvent(aView, "list");
    CPPUNIT_ASSERT(oList);
    CPPUNIT_ASSERT_EQUAL(std::string("scan"), oList->get("reason", std::string()));
    CPPUNIT_ASSERT_EQUAL(1, oList->get("run", 0));

    std::multiset<std::string> aCategories;
    for (const auto& rRow : oList->get_child("rows"))
        aCategories.insert(rRow.second.get("category", std::string()));

    CPPUNIT_ASSERT_EQUAL(size_t(2), aCategories.count("image"));
    CPPUNIT_ASSERT_EQUAL(size_t(1), aCategories.count("hiddenSlide"));
    CPPUNIT_ASSERT_EQUAL(size_t(1), aCategories.count("unusedMaster"));
    CPPUNIT_ASSERT_EQUAL(size_t(4), aCategories.size());

    // A row carries the figures it is described by rather than a sentence, so the client writes
    // the row in the language of its own view. The two images of the first slide are told apart
    // by their number and each says what it is stored at.
    std::multiset<int> aImageNumbers;
    for (const auto& rRow : oList->get_child("rows"))
    {
        if (rRow.second.get("category", std::string()) != "image")
            continue;

        aImageNumbers.insert(rRow.second.get("imageNumber", 0));
        CPPUNIT_ASSERT_GREATER(0, rRow.second.get("dpi", 0));
        CPPUNIT_ASSERT_EQUAL(std::string(), rRow.second.get("text", std::string()));
    }
    CPPUNIT_ASSERT_EQUAL(size_t(1), aImageNumbers.count(1));
    CPPUNIT_ASSERT_EQUAL(size_t(1), aImageNumbers.count(2));

    // A master slide no slide builds on is named, since its row says which one it is.
    for (const auto& rRow : oList->get_child("rows"))
    {
        if (rRow.second.get("category", std::string()) != "unusedMaster")
            continue;

        CPPUNIT_ASSERT(!rRow.second.get("name", std::string()).empty());
    }

    // Encoding the smaller of the two images again would free up a few kilobytes, which is under
    // the floor the list keeps, so the measurement takes that row off the list before the run ends.
    const auto oFinished = firstCleanupEvent(aView, "finished");
    CPPUNIT_ASSERT(oFinished);
    CPPUNIT_ASSERT(!oFinished->get("stopped", true));
    CPPUNIT_ASSERT_EQUAL(3, oFinished->get_child("total").get("count", 0));

    // The totals say how big the file the document was loaded from is, so the client can tell
    // what fraction of the whole file the estimate stands for.
    CPPUNIT_ASSERT_GREATER(sal_Int64(0),
                           oFinished->get_child("total").get("documentBytes", sal_Int64(0)));

    // The scan settles once, however many rounds of measurement it took to get there.
    CPPUNIT_ASSERT_EQUAL(size_t(1), cleanupEvents(aView, "finished").size());
}

CPPUNIT_TEST_FIXTURE(SdTiledRenderingTest, testPresentationCleanupStopLeavesTheRowsUnmeasured)
{
    // Stopping a scan that is under way settles the run at once and says it was stopped. The rows
    // whose figure had not been worked out stay on the list carrying no figure.
    loadFromURL(m_directories.getURLFromSrc(u"/sd/qa/unit/data/presentation-lint.fodp"));
    auto pXImpressDocument = dynamic_cast<SdXImpressDocument*>(mxComponent.get());
    CPPUNIT_ASSERT(pXImpressDocument);
    pXImpressDocument->initializeForTiledRendering(cpo::uno::Sequence<beans::PropertyValue>());
    SdTestViewCallback aView;

    requestCleanup(u"{\"action\":\"scan\",\"request\":1}"_ustr);

    // The turn that measures the images of the deck has not come round yet, so the run is still
    // going when the request to stop it arrives.
    CPPUNIT_ASSERT(cleanupEvents(aView, "finished").empty());

    requestCleanup(u"{\"action\":\"stop\",\"request\":2}"_ustr);

    CPPUNIT_ASSERT_EQUAL(std::string(), cleanupReplyReason(aView, 2));

    const auto oFinished = firstCleanupEvent(aView, "finished");
    CPPUNIT_ASSERT(oFinished);
    CPPUNIT_ASSERT(oFinished->get("stopped", false));
    CPPUNIT_ASSERT_EQUAL(sal_Int64(0),
                         oFinished->get_child("total").get("estimated", sal_Int64(0)));

    // The rows the scan listed are all still there, and every image row says it carries no figure.
    const std::size_t nSeen = aView.m_aCommandResults.size();
    requestCleanup(u"{\"action\":\"list\",\"request\":3}"_ustr);

    const auto oList = firstCleanupEvent(aView, "list", nSeen);
    CPPUNIT_ASSERT(oList);
    CPPUNIT_ASSERT_EQUAL(std::string("request"), oList->get("reason", std::string()));
    CPPUNIT_ASSERT_EQUAL(4, oList->get_child("total").get("count", 0));

    int nImageRows = 0;
    for (const auto& rRow : oList->get_child("rows"))
    {
        if (rRow.second.get("category", std::string()) != "image")
            continue;

        ++nImageRows;
        CPPUNIT_ASSERT(!rRow.second.get("measured", true));
        CPPUNIT_ASSERT_EQUAL(sal_Int64(0), rRow.second.get("saving", sal_Int64(0)));
    }
    CPPUNIT_ASSERT_EQUAL(2, nImageRows);
}

CPPUNIT_TEST_FIXTURE(SdTiledRenderingTest, testPresentationCleanupListBeforeAnyScanIsEmpty)
{
    // Asking for the list before anything has been scanned answers with the list of a session that
    // has found nothing: no rows, and the number that names no list at all.
    loadFromURL(m_directories.getURLFromSrc(u"/sd/qa/unit/data/presentation-lint.fodp"));
    auto pXImpressDocument = dynamic_cast<SdXImpressDocument*>(mxComponent.get());
    CPPUNIT_ASSERT(pXImpressDocument);
    pXImpressDocument->initializeForTiledRendering(cpo::uno::Sequence<beans::PropertyValue>());
    SdTestViewCallback aView;

    requestCleanup(u"{\"action\":\"list\",\"request\":1}"_ustr);

    CPPUNIT_ASSERT_EQUAL(std::string(), cleanupReplyReason(aView, 1));

    const auto oList = firstCleanupEvent(aView, "list");
    CPPUNIT_ASSERT(oList);
    CPPUNIT_ASSERT_EQUAL(0, oList->get("run", -1));
    CPPUNIT_ASSERT_EQUAL(std::string("request"), oList->get("reason", std::string()));
    CPPUNIT_ASSERT_EQUAL(std::string("idle"), oList->get("status", std::string()));
    CPPUNIT_ASSERT_EQUAL(size_t(0), oList->get_child("rows").size());
    CPPUNIT_ASSERT_EQUAL(0, oList->get_child("total").get("count", -1));
}

CPPUNIT_TEST_FIXTURE(SdTiledRenderingTest, testPresentationCleanupListNamesWhatTheScanLookedFor)
{
    // The list names the kinds of problem the scan behind it looked for, so a category that turned
    // up nothing reads differently from one the settings left out.
    loadFromURL(m_directories.getURLFromSrc(u"/sd/qa/unit/data/presentation-lint.fodp"));
    auto pXImpressDocument = dynamic_cast<SdXImpressDocument*>(mxComponent.get());
    CPPUNIT_ASSERT(pXImpressDocument);
    pXImpressDocument->initializeForTiledRendering(cpo::uno::Sequence<beans::PropertyValue>());
    SdTestViewCallback aView;

    // Nothing has been scanned yet, so the session names no category at all.
    requestCleanup(u"{\"action\":\"list\",\"request\":1}"_ustr);

    const auto oBeforeScan = firstCleanupEvent(aView, "list");
    CPPUNIT_ASSERT(oBeforeScan);
    CPPUNIT_ASSERT_EQUAL(0, oBeforeScan->get("run", -1));
    CPPUNIT_ASSERT_EQUAL(std::string(), cleanupScannedCategories(*oBeforeScan));

    // A scan that names no settings of its own keeps the images in and leaves the stricter rules of
    // a deck being prepared to hand out out.
    std::size_t nSeen = aView.m_aCommandResults.size();
    requestCleanup(u"{\"action\":\"scan\",\"request\":2}"_ustr);
    CPPUNIT_ASSERT_MESSAGE("the scan never reported finishing",
                           waitForCleanupEvent(aView, "finished", nSeen));

    const auto oDefaults = firstCleanupEvent(aView, "list", nSeen);
    CPPUNIT_ASSERT(oDefaults);
    CPPUNIT_ASSERT_EQUAL(std::string("image,croppedImage,hiddenSlide,unusedMaster"),
                         cleanupScannedCategories(*oDefaults));

    // A target of zero dots per inch leaves every image alone, so neither kind of image row is
    // looked for.
    nSeen = aView.m_aCommandResults.size();
    requestCleanup(u"{\"action\":\"scan\",\"request\":3,\"options\":{\"resolution\":0}}"_ustr);
    CPPUNIT_ASSERT_MESSAGE("the scan never reported finishing",
                           waitForCleanupEvent(aView, "finished", nSeen));

    const auto oWithoutImages = firstCleanupEvent(aView, "list", nSeen);
    CPPUNIT_ASSERT(oWithoutImages);
    CPPUNIT_ASSERT_EQUAL(std::string("hiddenSlide,unusedMaster"),
                         cleanupScannedCategories(*oWithoutImages));

    // A deck being prepared to hand out adds the speaker notes and the embedded objects. The
    // resolution goes back in the request because a setting the last scan was given stands until
    // another scan changes it.
    nSeen = aView.m_aCommandResults.size();
    requestCleanup(u"{\"action\":\"scan\",\"request\":4,"
                   u"\"options\":{\"resolution\":150,\"forPublication\":true}}"_ustr);
    CPPUNIT_ASSERT_MESSAGE("the scan never reported finishing",
                           waitForCleanupEvent(aView, "finished", nSeen));

    const auto oForPublication = firstCleanupEvent(aView, "list", nSeen);
    CPPUNIT_ASSERT(oForPublication);
    CPPUNIT_ASSERT_EQUAL(
        std::string("image,croppedImage,hiddenSlide,unusedMaster,notes,embeddedObject"),
        cleanupScannedCategories(*oForPublication));
}

CPPUNIT_TEST_FIXTURE(SdTiledRenderingTest, testPresentationCleanupReleaseStartsAnEmptySession)
{
    // Letting the session go takes the list with it, so the next request is answered by a session
    // that has found nothing yet.
    loadFromURL(m_directories.getURLFromSrc(u"/sd/qa/unit/data/presentation-lint.fodp"));
    auto pXImpressDocument = dynamic_cast<SdXImpressDocument*>(mxComponent.get());
    CPPUNIT_ASSERT(pXImpressDocument);
    pXImpressDocument->initializeForTiledRendering(cpo::uno::Sequence<beans::PropertyValue>());
    SdTestViewCallback aView;

    requestCleanup(u"{\"action\":\"scan\",\"request\":1}"_ustr);
    CPPUNIT_ASSERT_MESSAGE("the scan never reported finishing",
                           waitForCleanupEvent(aView, "finished"));

    const auto oScanned = firstCleanupEvent(aView, "list");
    CPPUNIT_ASSERT(oScanned);
    CPPUNIT_ASSERT_EQUAL(1, oScanned->get("run", 0));
    CPPUNIT_ASSERT(oScanned->get_child("rows").size() > 0);

    requestCleanup(u"{\"action\":\"release\",\"request\":2}"_ustr);
    CPPUNIT_ASSERT_EQUAL(std::string(), cleanupReplyReason(aView, 2));

    const std::size_t nSeen = aView.m_aCommandResults.size();
    requestCleanup(u"{\"action\":\"list\",\"request\":3}"_ustr);

    const auto oList = firstCleanupEvent(aView, "list", nSeen);
    CPPUNIT_ASSERT(oList);
    CPPUNIT_ASSERT_EQUAL(0, oList->get("run", -1));
    CPPUNIT_ASSERT_EQUAL(size_t(0), oList->get_child("rows").size());
}

CPPUNIT_TEST_FIXTURE(SdTiledRenderingTest, testPresentationCleanupGoToMovesTheViewDuringARun)
{
    // Asking to be taken to a row shows the slide that row is about, and the request is taken
    // while the scan that listed the row is still going.
    loadFromURL(m_directories.getURLFromSrc(u"/sd/qa/unit/data/presentation-lint.fodp"));
    auto pXImpressDocument = dynamic_cast<SdXImpressDocument*>(mxComponent.get());
    CPPUNIT_ASSERT(pXImpressDocument);
    pXImpressDocument->initializeForTiledRendering(cpo::uno::Sequence<beans::PropertyValue>());
    SdTestViewCallback aView;

    CPPUNIT_ASSERT_EQUAL(0, pXImpressDocument->getPart());

    requestCleanup(u"{\"action\":\"scan\",\"request\":1}"_ustr);

    const auto oList = firstCleanupEvent(aView, "list");
    CPPUNIT_ASSERT(oList);

    // The row about the hidden slide names the second slide of the deck.
    const int nRowId = cleanupRowId(*oList, "hiddenSlide");
    CPPUNIT_ASSERT(nRowId > 0);

    CPPUNIT_ASSERT(cleanupEvents(aView, "finished").empty());

    requestCleanup(u"{\"action\":\"goTo\",\"request\":2,\"run\":1,\"row\":"
                   + OUString::number(nRowId) + "}");

    CPPUNIT_ASSERT_EQUAL(std::string(), cleanupReplyReason(aView, 2));
    CPPUNIT_ASSERT_EQUAL(1, pXImpressDocument->getPart());
}

CPPUNIT_TEST_FIXTURE(SdTiledRenderingTest, testPresentationCleanupRefusesARequestItCannotRead)
{
    // A request that is not readable JSON, one that names no action the session knows, and one
    // that leaves out the list or the row it is about are each answered as a bad request.
    loadFromURL(m_directories.getURLFromSrc(u"/sd/qa/unit/data/presentation-lint.fodp"));
    auto pXImpressDocument = dynamic_cast<SdXImpressDocument*>(mxComponent.get());
    CPPUNIT_ASSERT(pXImpressDocument);
    pXImpressDocument->initializeForTiledRendering(cpo::uno::Sequence<beans::PropertyValue>());
    SdTestViewCallback aView;

    // A request that cannot be read carries no number of its own, so its refusal goes out under
    // the number nothing the client sends can carry.
    requestCleanup(u"{\"action\":"_ustr);
    CPPUNIT_ASSERT_EQUAL(std::string("badRequest"), cleanupReplyReason(aView, 0));

    requestCleanup(u"{\"action\":\"polish\",\"request\":1}"_ustr);
    CPPUNIT_ASSERT_EQUAL(std::string("badRequest"), cleanupReplyReason(aView, 1));

    requestCleanup(u"{\"action\":\"fix\",\"request\":2,\"row\":1}"_ustr);
    CPPUNIT_ASSERT_EQUAL(std::string("badRequest"), cleanupReplyReason(aView, 2));

    requestCleanup(u"{\"action\":\"fix\",\"request\":3,\"run\":1}"_ustr);
    CPPUNIT_ASSERT_EQUAL(std::string("badRequest"), cleanupReplyReason(aView, 3));

    requestCleanup(u"{\"action\":\"fixAll\",\"request\":4}"_ustr);
    CPPUNIT_ASSERT_EQUAL(std::string("badRequest"), cleanupReplyReason(aView, 4));
}

CPPUNIT_TEST_FIXTURE(SdTiledRenderingTest, testPresentationCleanupRefusesARowOfAnOlderList)
{
    // The numbers of one list mean nothing in another, so a request that names a list the session
    // has moved on from is refused as stale.
    loadFromURL(m_directories.getURLFromSrc(u"/sd/qa/unit/data/presentation-lint.fodp"));
    auto pXImpressDocument = dynamic_cast<SdXImpressDocument*>(mxComponent.get());
    CPPUNIT_ASSERT(pXImpressDocument);
    pXImpressDocument->initializeForTiledRendering(cpo::uno::Sequence<beans::PropertyValue>());
    SdTestViewCallback aView;

    requestCleanup(u"{\"action\":\"scan\",\"request\":1}"_ustr);
    CPPUNIT_ASSERT_MESSAGE("the scan never reported finishing",
                           waitForCleanupEvent(aView, "finished"));

    const auto oList = firstCleanupEvent(aView, "list");
    CPPUNIT_ASSERT(oList);
    CPPUNIT_ASSERT_EQUAL(1, oList->get("run", 0));

    const int nRowId = cleanupRowId(*oList, "hiddenSlide");
    CPPUNIT_ASSERT(nRowId > 0);

    // A second scan sends a list of its own, and the numbers of the first one are refused from
    // then on.
    const std::size_t nSeen = aView.m_aCommandResults.size();
    requestCleanup(u"{\"action\":\"scan\",\"request\":2}"_ustr);
    CPPUNIT_ASSERT_MESSAGE("the second scan never reported finishing",
                           waitForCleanupEvent(aView, "finished", nSeen));

    const auto oSecondList = firstCleanupEvent(aView, "list", nSeen);
    CPPUNIT_ASSERT(oSecondList);
    CPPUNIT_ASSERT_EQUAL(2, oSecondList->get("run", 0));

    requestCleanup(u"{\"action\":\"fix\",\"request\":3,\"run\":1,\"row\":"
                   + OUString::number(nRowId) + "}");
    CPPUNIT_ASSERT_EQUAL(std::string("stale"), cleanupReplyReason(aView, 3));

    requestCleanup(u"{\"action\":\"fixAll\",\"request\":4,\"run\":1}"_ustr);
    CPPUNIT_ASSERT_EQUAL(std::string("stale"), cleanupReplyReason(aView, 4));
}

CPPUNIT_TEST_FIXTURE(SdTiledRenderingTest, testPresentationCleanupRefusesARowThatIsGone)
{
    // The measurement takes off the list every row that turns out not to be worth reading, and a
    // request about one of those rows is answered that it is gone.
    loadFromURL(m_directories.getURLFromSrc(u"/sd/qa/unit/data/presentation-lint.fodp"));
    auto pXImpressDocument = dynamic_cast<SdXImpressDocument*>(mxComponent.get());
    CPPUNIT_ASSERT(pXImpressDocument);
    pXImpressDocument->initializeForTiledRendering(cpo::uno::Sequence<beans::PropertyValue>());
    SdTestViewCallback aView;

    requestCleanup(u"{\"action\":\"scan\",\"request\":1}"_ustr);
    CPPUNIT_ASSERT_MESSAGE("the scan never reported finishing",
                           waitForCleanupEvent(aView, "finished"));

    // Encoding the smaller image of the deck again would free up too little to be worth a row, so
    // the measurement dropped it and said which number went. The measurement works through the
    // images in slices of the time it is given, and each slice reports what it worked out, so the
    // number that went is looked for over all of them.
    std::vector<int> aDropped;
    for (const auto& rMeasured : cleanupEvents(aView, "measured"))
    {
        for (const auto& rEntry : rMeasured.get_child("dropped"))
            aDropped.push_back(rEntry.second.get_value<int>());
    }

    CPPUNIT_ASSERT_EQUAL(size_t(1), aDropped.size());

    requestCleanup(u"{\"action\":\"fix\",\"request\":2,\"run\":1,\"row\":"
                   + OUString::number(aDropped[0]) + "}");
    CPPUNIT_ASSERT_EQUAL(std::string("gone"), cleanupReplyReason(aView, 2));

    requestCleanup(u"{\"action\":\"goTo\",\"request\":3,\"run\":1,\"row\":"
                   + OUString::number(aDropped[0]) + "}");
    CPPUNIT_ASSERT_EQUAL(std::string("gone"), cleanupReplyReason(aView, 3));
}

CPPUNIT_TEST_FIXTURE(SdTiledRenderingTest, testPresentationCleanupRefusesASecondScanWhileOneRuns)
{
    // One run of a session at a time, so a scan asked for while a scan is going is refused as busy
    // and the run that is going is left alone.
    loadFromURL(m_directories.getURLFromSrc(u"/sd/qa/unit/data/presentation-lint.fodp"));
    auto pXImpressDocument = dynamic_cast<SdXImpressDocument*>(mxComponent.get());
    CPPUNIT_ASSERT(pXImpressDocument);
    pXImpressDocument->initializeForTiledRendering(cpo::uno::Sequence<beans::PropertyValue>());
    SdTestViewCallback aView;

    requestCleanup(u"{\"action\":\"scan\",\"request\":1}"_ustr);
    CPPUNIT_ASSERT(cleanupEvents(aView, "finished").empty());

    requestCleanup(u"{\"action\":\"scan\",\"request\":2}"_ustr);
    CPPUNIT_ASSERT_EQUAL(std::string("busy"), cleanupReplyReason(aView, 2));

    requestCleanup(u"{\"action\":\"fixAll\",\"request\":3,\"run\":1}"_ustr);
    CPPUNIT_ASSERT_EQUAL(std::string("busy"), cleanupReplyReason(aView, 3));

    // The refused requests left the scan that was going to settle on its own, under the one list
    // it was gathering.
    CPPUNIT_ASSERT_MESSAGE("the scan never reported finishing",
                           waitForCleanupEvent(aView, "finished"));
    CPPUNIT_ASSERT_EQUAL(size_t(1), cleanupEvents(aView, "list").size());
}

CPPUNIT_TEST_FIXTURE(SdTiledRenderingTest, testPresentationCleanupRefusesAScanForAReadOnlyView)
{
    // A scan asked for by a view that holds the document read-only is refused with readOnly and
    // gathers no list. A request that only reads is still answered, and the same view once it may
    // write again gathers a list as usual.
    loadFromURL(m_directories.getURLFromSrc(u"/sd/qa/unit/data/presentation-lint.fodp"));
    auto pXImpressDocument = dynamic_cast<SdXImpressDocument*>(mxComponent.get());
    CPPUNIT_ASSERT(pXImpressDocument);
    pXImpressDocument->initializeForTiledRendering(cpo::uno::Sequence<beans::PropertyValue>());
    SdTestViewCallback aView;

    SfxViewShell* pViewShell = SfxViewShell::Current();
    CPPUNIT_ASSERT(pViewShell);
    pViewShell->SetKitReadOnlyView(true);

    requestCleanup(u"{\"action\":\"scan\",\"request\":1}"_ustr);

    const auto oRefused = cleanupReply(aView, 1);
    CPPUNIT_ASSERT(oRefused);
    CPPUNIT_ASSERT(!oRefused->get("ok", true));
    CPPUNIT_ASSERT_EQUAL(std::string("readOnly"), oRefused->get("reason", std::string()));
    CPPUNIT_ASSERT(cleanupEvents(aView, "list").empty());

    // Asking for the list reads the document and changes nothing, so the read-only view is served.
    requestCleanup(u"{\"action\":\"list\",\"request\":2}"_ustr);
    CPPUNIT_ASSERT_EQUAL(std::string(), cleanupReplyReason(aView, 2));

    const auto oEmptyList = firstCleanupEvent(aView, "list");
    CPPUNIT_ASSERT(oEmptyList);
    CPPUNIT_ASSERT_EQUAL(0, oEmptyList->get_child("total").get("count", -1));

    pViewShell->SetKitReadOnlyView(false);

    const std::size_t nSeen = aView.m_aCommandResults.size();
    requestCleanup(u"{\"action\":\"scan\",\"request\":3}"_ustr);
    CPPUNIT_ASSERT_MESSAGE("the scan never reported finishing",
                           waitForCleanupEvent(aView, "finished", nSeen));

    const auto oList = firstCleanupEvent(aView, "list", nSeen);
    CPPUNIT_ASSERT(oList);
    CPPUNIT_ASSERT_EQUAL(1, oList->get("run", 0));
    CPPUNIT_ASSERT(oList->get_child("rows").size() > 0);
}

CPPUNIT_TEST_FIXTURE(SdTiledRenderingTest, testPresentationCleanupRefusesAFixForAReadOnlyView)
{
    // A list gathered while the view could write stands once the view holds the document
    // read-only, and a cleanup asked for from then on is refused with readOnly. The deck keeps
    // every slide and every master slide it had.
    loadFromURL(m_directories.getURLFromSrc(u"/sd/qa/unit/data/presentation-lint.fodp"));
    auto pXImpressDocument = dynamic_cast<SdXImpressDocument*>(mxComponent.get());
    CPPUNIT_ASSERT(pXImpressDocument);
    pXImpressDocument->initializeForTiledRendering(cpo::uno::Sequence<beans::PropertyValue>());
    SdTestViewCallback aView;

    SdDrawDocument* pDocument = pXImpressDocument->GetDoc();
    CPPUNIT_ASSERT(pDocument);

    requestCleanup(u"{\"action\":\"scan\",\"request\":1}"_ustr);
    CPPUNIT_ASSERT_MESSAGE("the scan never reported finishing",
                           waitForCleanupEvent(aView, "finished"));

    const auto oScannedList = firstCleanupEvent(aView, "list");
    CPPUNIT_ASSERT(oScannedList);

    const int nRowId = cleanupRowId(*oScannedList, "hiddenSlide");
    CPPUNIT_ASSERT(nRowId > 0);

    const sal_uInt16 nPageCount = pDocument->GetSdPageCount(PageKind::Standard);
    const sal_uInt16 nMasterCount = pDocument->GetMasterSdPageCount(PageKind::Standard);

    SfxViewShell* pViewShell = SfxViewShell::Current();
    CPPUNIT_ASSERT(pViewShell);
    pViewShell->SetKitReadOnlyView(true);

    requestCleanup(u"{\"action\":\"fix\",\"request\":2,\"run\":1,\"row\":"
                   + OUString::number(nRowId) + "}");
    CPPUNIT_ASSERT_EQUAL(std::string("readOnly"), cleanupReplyReason(aView, 2));

    requestCleanup(u"{\"action\":\"fixAll\",\"request\":3,\"run\":1}"_ustr);
    CPPUNIT_ASSERT_EQUAL(std::string("readOnly"), cleanupReplyReason(aView, 3));

    CPPUNIT_ASSERT_EQUAL(nPageCount, pDocument->GetSdPageCount(PageKind::Standard));
    CPPUNIT_ASSERT_EQUAL(nMasterCount, pDocument->GetMasterSdPageCount(PageKind::Standard));

    pViewShell->SetKitReadOnlyView(false);
}

CPPUNIT_TEST_FIXTURE(SdTiledRenderingTest, testPresentationCleanupUndoDuringARunWaitsForTheRun)
{
    // Taking a cleanup back while another cleanup is working out what it needs asks for the list
    // afresh. That list is gathered once the cleanup that was going has made its changes, so it
    // tells of the document the undo left behind.
    loadFromURL(m_directories.getURLFromSrc(u"/sd/qa/unit/data/presentation-lint.fodp"));
    auto pXImpressDocument = dynamic_cast<SdXImpressDocument*>(mxComponent.get());
    CPPUNIT_ASSERT(pXImpressDocument);
    pXImpressDocument->initializeForTiledRendering(cpo::uno::Sequence<beans::PropertyValue>());
    SdTestViewCallback aView;

    SdDrawDocument* pDocument = pXImpressDocument->GetDoc();
    CPPUNIT_ASSERT(pDocument);

    SfxUndoManager* pUndoManager = pXImpressDocument->GetDocShell()->GetUndoManager();
    CPPUNIT_ASSERT(pUndoManager);

    requestCleanup(u"{\"action\":\"scan\",\"request\":1}"_ustr);
    CPPUNIT_ASSERT_MESSAGE("the scan never reported finishing",
                           waitForCleanupEvent(aView, "finished"));

    const auto oFirstList = firstCleanupEvent(aView, "list");
    CPPUNIT_ASSERT(oFirstList);

    const int nHiddenRowId = cleanupRowId(*oFirstList, "hiddenSlide");
    CPPUNIT_ASSERT(nHiddenRowId > 0);

    // Taking the hidden slide out reaches the rows around it, so the list is gathered again and
    // one undo entry is left behind for the undo below to take back.
    std::size_t nSeen = aView.m_aCommandResults.size();
    requestCleanup(u"{\"action\":\"fix\",\"request\":2,\"run\":1,\"row\":"
                   + OUString::number(nHiddenRowId) + "}");
    CPPUNIT_ASSERT_MESSAGE("the cleanup never reported ending",
                           waitForCleanupEvent(aView, "fixed", nSeen));
    CPPUNIT_ASSERT_EQUAL(sal_uInt16(2), pDocument->GetSdPageCount(PageKind::Standard));

    const auto oSecondList = firstCleanupEvent(aView, "list", nSeen);
    CPPUNIT_ASSERT(oSecondList);
    CPPUNIT_ASSERT_EQUAL(2, oSecondList->get("run", 0));

    const int nImageRowId = cleanupRowId(*oSecondList, "image");
    CPPUNIT_ASSERT(nImageRowId > 0);

    // The turn that works out what the image of the deck needs has not come round yet, so this
    // cleanup is still working that out when the undo arrives.
    nSeen = aView.m_aCommandResults.size();
    requestCleanup(u"{\"action\":\"fix\",\"request\":3,\"run\":2,\"row\":"
                   + OUString::number(nImageRowId) + "}");
    CPPUNIT_ASSERT(cleanupEvents(aView, "fixed", nSeen).empty());

    pUndoManager->Undo();

    // Nothing was gathered while the cleanup was going.
    CPPUNIT_ASSERT(cleanupEvents(aView, "list", nSeen).empty());

    CPPUNIT_ASSERT_MESSAGE("the cleanup never reported ending",
                           waitForCleanupEvent(aView, "fixed", nSeen));
    CPPUNIT_ASSERT_MESSAGE("the list the undo asked for never arrived",
                           waitForCleanupEvent(aView, "list", nSeen));

    // The cleanup made its changes and only then was the list gathered, under the reason that says
    // a cleanup was taken back.
    const std::vector<boost::property_tree::ptree> aFixed = cleanupEvents(aView, "fixed", nSeen);
    CPPUNIT_ASSERT_EQUAL(size_t(1), aFixed.size());
    CPPUNIT_ASSERT(!aFixed[0].get("cancelled", true));

    const std::vector<boost::property_tree::ptree> aLists = cleanupEvents(aView, "list", nSeen);
    CPPUNIT_ASSERT_EQUAL(size_t(1), aLists.size());
    CPPUNIT_ASSERT_EQUAL(std::string("undo"), aLists[0].get("reason", std::string()));
    CPPUNIT_ASSERT_EQUAL(3, aLists[0].get("run", 0));

    // The undo put the hidden slide back, and the list gathered afterwards names it again.
    CPPUNIT_ASSERT_EQUAL(sal_uInt16(3), pDocument->GetSdPageCount(PageKind::Standard));
    CPPUNIT_ASSERT(cleanupRowId(aLists[0], "hiddenSlide") > 0);
}

CPPUNIT_TEST_FIXTURE(SdTiledRenderingTest, testPresentationCleanupRefusesAScanWhileACleanupRuns)
{
    // A cleanup that is working out what it needs is left to finish, so a scan asked for in the
    // middle of it is refused as busy and the cleanup goes on to make its changes.
    loadFromURL(m_directories.getURLFromSrc(u"/sd/qa/unit/data/presentation-lint.fodp"));
    auto pXImpressDocument = dynamic_cast<SdXImpressDocument*>(mxComponent.get());
    CPPUNIT_ASSERT(pXImpressDocument);
    pXImpressDocument->initializeForTiledRendering(cpo::uno::Sequence<beans::PropertyValue>());
    SdTestViewCallback aView;

    SdDrawDocument* pDocument = pXImpressDocument->GetDoc();
    CPPUNIT_ASSERT(pDocument);

    requestCleanup(u"{\"action\":\"scan\",\"request\":1}"_ustr);
    CPPUNIT_ASSERT_MESSAGE("the scan never reported finishing",
                           waitForCleanupEvent(aView, "finished"));

    const sal_uInt16 nPageCount = pDocument->GetSdPageCount(PageKind::Standard);
    const sal_uInt16 nMasterCount = pDocument->GetMasterSdPageCount(PageKind::Standard);

    // The turn that works out what the image of the deck needs has not come round yet, so the
    // cleanup has changed nothing.
    const std::size_t nSeen = aView.m_aCommandResults.size();
    requestCleanup(u"{\"action\":\"fixAll\",\"request\":2,\"run\":1}"_ustr);
    CPPUNIT_ASSERT(cleanupEvents(aView, "fixed", nSeen).empty());

    requestCleanup(u"{\"action\":\"scan\",\"request\":3}"_ustr);
    CPPUNIT_ASSERT_EQUAL(std::string("busy"), cleanupReplyReason(aView, 3));

    CPPUNIT_ASSERT_MESSAGE("the cleanup never reported ending",
                           waitForCleanupEvent(aView, "fixed", nSeen));

    const std::vector<boost::property_tree::ptree> aFixed = cleanupEvents(aView, "fixed", nSeen);
    CPPUNIT_ASSERT_EQUAL(size_t(1), aFixed.size());
    CPPUNIT_ASSERT(!aFixed[0].get("cancelled", true));
    CPPUNIT_ASSERT_EQUAL(2, aFixed[0].get("request", 0));

    // The cleanup the scan did not disturb took the hidden slide and the unused master out.
    CPPUNIT_ASSERT_EQUAL(sal_uInt16(nPageCount - 1), pDocument->GetSdPageCount(PageKind::Standard));
    CPPUNIT_ASSERT_EQUAL(sal_uInt16(nMasterCount - 1),
                         pDocument->GetMasterSdPageCount(PageKind::Standard));
}

CPPUNIT_TEST_FIXTURE(SdTiledRenderingTest, testPresentationCleanupOfAnEmptyListEndsAtOnce)
{
    // A deck with nothing to clean up gathers an empty list, and a cleanup of that list ends where
    // it began. The session takes the next request straight away.
    createDoc("dummy.odp");
    SdTestViewCallback aView;

    requestCleanup(u"{\"action\":\"scan\",\"request\":1}"_ustr);
    CPPUNIT_ASSERT_MESSAGE("the scan never reported finishing",
                           waitForCleanupEvent(aView, "finished"));

    const auto oList = firstCleanupEvent(aView, "list");
    CPPUNIT_ASSERT(oList);
    CPPUNIT_ASSERT_EQUAL(1, oList->get("run", 0));
    CPPUNIT_ASSERT_EQUAL(size_t(0), oList->get_child("rows").size());
    CPPUNIT_ASSERT_EQUAL(0, oList->get_child("total").get("count", -1));

    requestCleanup(u"{\"action\":\"fixAll\",\"request\":2,\"run\":1}"_ustr);
    CPPUNIT_ASSERT_EQUAL(std::string(), cleanupReplyReason(aView, 2));

    const auto oFixed = firstCleanupEvent(aView, "fixed");
    CPPUNIT_ASSERT(oFixed);
    CPPUNIT_ASSERT_EQUAL(2, oFixed->get("request", 0));
    CPPUNIT_ASSERT(!oFixed->get("cancelled", true));
    CPPUNIT_ASSERT_EQUAL(size_t(0), oFixed->get_child("removed").size());

    // The session is ready for what comes next rather than sitting on the cleanup that ended.
    requestCleanup(u"{\"action\":\"scan\",\"request\":3}"_ustr);
    CPPUNIT_ASSERT_EQUAL(std::string(), cleanupReplyReason(aView, 3));
}

CPPUNIT_TEST_FIXTURE(SdTiledRenderingTest, testPresentationCleanupTrimsACroppedImage)
{
    // An image most of which a crop keeps off the slide reaches the client under its own kind, and
    // cleaning up that row trims the picture down to what the slides show.
    loadFromURL(m_directories.getURLFromSrc(u"/sd/qa/unit/data/presentation-lint.fodp"));
    auto pXImpressDocument = dynamic_cast<SdXImpressDocument*>(mxComponent.get());
    CPPUNIT_ASSERT(pXImpressDocument);
    pXImpressDocument->initializeForTiledRendering(cpo::uno::Sequence<beans::PropertyValue>());
    SdTestViewCallback aView;

    SdDrawDocument* pDocument = pXImpressDocument->GetDoc();
    CPPUNIT_ASSERT(pDocument);

    // The first and the third slide draw one and the same picture, and both are made to show the
    // same quarter of it, so the one copy the document holds stands for what all of them show.
    cropAwayThreeQuarters(imageOnSlide(*pDocument, 0, 0));
    cropAwayThreeQuarters(imageOnSlide(*pDocument, 2, 0));

    requestCleanup(u"{\"action\":\"scan\",\"request\":1}"_ustr);
    CPPUNIT_ASSERT_MESSAGE("the scan never reported finishing",
                           waitForCleanupEvent(aView, "finished"));

    const auto oList = firstCleanupEvent(aView, "list");
    CPPUNIT_ASSERT(oList);

    const int nRowId = cleanupRowId(*oList, "croppedImage");
    CPPUNIT_ASSERT(nRowId > 0);

    const std::size_t nSeen = aView.m_aCommandResults.size();
    requestCleanup(u"{\"action\":\"fix\",\"request\":2,\"run\":1,\"row\":"
                   + OUString::number(nRowId) + "}");
    CPPUNIT_ASSERT_MESSAGE("the cleanup never reported ending",
                           waitForCleanupEvent(aView, "fixed", nSeen));

    const auto oFixed = firstCleanupEvent(aView, "fixed", nSeen);
    CPPUNIT_ASSERT(oFixed);
    CPPUNIT_ASSERT(!oFixed->get("cancelled", true));

    // The row is off the list because the picture now holds no more than the slides show.
    std::set<int> aRemoved;
    for (const auto& rEntry : oFixed->get_child("removed"))
        aRemoved.insert(rEntry.second.get_value<int>());

    CPPUNIT_ASSERT_EQUAL(size_t(1), aRemoved.count(nRowId));

    const SdrGrafObj& rFirstImage = imageOnSlide(*pDocument, 0, 0);
    const SdrGrafCropItem& rCrop = rFirstImage.GetMergedItem(SDRATTR_GRAFCROP);
    CPPUNIT_ASSERT_EQUAL(sal_Int32(0), rCrop.GetRight());
    CPPUNIT_ASSERT_EQUAL(sal_Int32(0), rCrop.GetBottom());
}

CPPUNIT_TEST_FIXTURE(SdTiledRenderingTest, testPresentationCleanupOfAMasterUpdatesTheMasterView)
{
    // Given a deck with a master slide no slide uses, shown in master view:
    loadFromURL(m_directories.getURLFromSrc(u"/sd/qa/unit/data/presentation-lint.fodp"));
    auto pXImpressDocument = dynamic_cast<SdXImpressDocument*>(mxComponent.get());
    CPPUNIT_ASSERT(pXImpressDocument);
    pXImpressDocument->initializeForTiledRendering(cpo::uno::Sequence<beans::PropertyValue>());
    SdTestViewCallback aView;

    requestCleanup(u"{\"action\":\"scan\",\"request\":1}"_ustr);
    CPPUNIT_ASSERT_MESSAGE("the scan never reported finishing",
                           waitForCleanupEvent(aView, "finished"));

    const auto oList = firstCleanupEvent(aView, "list");
    CPPUNIT_ASSERT(oList);

    const int nRowId = cleanupRowId(*oList, "unusedMaster");
    CPPUNIT_ASSERT(nRowId > 0);

    dispatchCommand(mxComponent, u".uno:SlideMasterPage"_ustr, {});
    CPPUNIT_ASSERT_EQUAL(1, pXImpressDocument->getEditMode());
    Scheduler::ProcessEventsToIdle();
    const int nMasterCount = pXImpressDocument->getParts();

    // When only the row of that master is cleaned up:
    aView.m_nDocumentSizeChanged = 0;
    const std::size_t nSeen = aView.m_aCommandResults.size();
    requestCleanup(u"{\"action\":\"fix\",\"request\":2,\"run\":1,\"row\":"
                   + OUString::number(nRowId) + "}");
    CPPUNIT_ASSERT_MESSAGE("the cleanup never reported ending",
                           waitForCleanupEvent(aView, "fixed", nSeen));
    Scheduler::ProcessEventsToIdle();

    // Then the master view has one master fewer, and the client is told to fetch the list of
    // masters again. Without the accompanying fix in place, this test would have failed: the client
    // kept showing the master until the master view was opened again.
    CPPUNIT_ASSERT_EQUAL(nMasterCount - 1, pXImpressDocument->getParts());
    CPPUNIT_ASSERT_GREATER(0, aView.m_nDocumentSizeChanged);
}

CPPUNIT_TEST_FIXTURE(SdTiledRenderingTest, testPresentationCleanupOfNotesEmptiesTheNotesPane)
{
    // Given a slide with speaker notes, shown in the notes pane:
    loadFromURL(m_directories.getURLFromSrc(u"/sd/qa/unit/data/presentation-lint.fodp"));
    auto pXImpressDocument = dynamic_cast<SdXImpressDocument*>(mxComponent.get());
    CPPUNIT_ASSERT(pXImpressDocument);
    pXImpressDocument->initializeForTiledRendering(cpo::uno::Sequence<beans::PropertyValue>());
    SdTestViewCallback aView;

    dispatchCommand(mxComponent, u".uno:BottomPaneImpress"_ustr,
                    { comphelper::makePropertyValue(u"BottomPaneImpress"_ustr, true) });
    // The pane stays open for the documents that the later tests load, so it closes again when
    // this test ends.
    comphelper::ScopeGuard aClosePane(
        [this]
        {
            dispatchCommand(mxComponent, u".uno:BottomPaneImpress"_ustr,
                            { comphelper::makePropertyValue(u"BottomPaneImpress"_ustr, false) });
            Scheduler::ProcessEventsToIdle();
        });
    pXImpressDocument->setPart(2);

    // The pane opens on a later update of the view configuration, which waits on a timer.
    const std::string aNotes("Remember to mention the release schedule.");
    for (int i = 0; i < 100 && aView.m_aNotesPanelText != aNotes; ++i)
    {
        Scheduler::ProcessEventsToIdle();
        if (aView.m_aNotesPanelText != aNotes)
            osl::Thread::wait(std::chrono::milliseconds(50));
    }
    CPPUNIT_ASSERT_EQUAL(aNotes, aView.m_aNotesPanelText);

    requestCleanup(u"{\"action\":\"scan\",\"request\":1,"
                   u"\"options\":{\"forPublication\":true}}"_ustr);
    CPPUNIT_ASSERT_MESSAGE("the scan never reported finishing",
                           waitForCleanupEvent(aView, "finished"));

    const auto oList = firstCleanupEvent(aView, "list");
    CPPUNIT_ASSERT(oList);

    const int nRowId = cleanupRowId(*oList, "notes");
    CPPUNIT_ASSERT(nRowId > 0);

    // When the notes of that slide are removed:
    const std::size_t nSeen = aView.m_aCommandResults.size();
    requestCleanup(u"{\"action\":\"fix\",\"request\":2,\"run\":1,\"row\":"
                   + OUString::number(nRowId) + "}");
    CPPUNIT_ASSERT_MESSAGE("the cleanup never reported ending",
                           waitForCleanupEvent(aView, "fixed", nSeen));
    Scheduler::ProcessEventsToIdle();

    // Then the notes pane shows the notes empty at once. Without the accompanying fix in place,
    // this test would have failed: the pane kept the old text until the slide changed.
    CPPUNIT_ASSERT_EQUAL(std::string(), aView.m_aNotesPanelText);

    // Taking the cleanup back shows the notes in the pane again, and making it again empties them.
    dispatchCommand(mxComponent, u".uno:Undo"_ustr, {});
    Scheduler::ProcessEventsToIdle();
    CPPUNIT_ASSERT_EQUAL(aNotes, aView.m_aNotesPanelText);

    dispatchCommand(mxComponent, u".uno:Redo"_ustr, {});
    Scheduler::ProcessEventsToIdle();
    CPPUNIT_ASSERT_EQUAL(std::string(), aView.m_aNotesPanelText);
}

CPPUNIT_TEST_FIXTURE(SdTiledRenderingTest, testCanvasPreviewRectsBroadcast)
{
    SdXImpressDocument* pXImpressDocument = createDoc("dummy.odp");
    SdTestViewCallback aView;

    // Creating the canvas page announces the preview rectangles to the views.
    dispatchCommand(mxComponent, u".uno:InsertCanvasSlide"_ustr, {});

    auto it = aView.m_aStateChanges.find(".uno:CanvasPreviewRects");
    CPPUNIT_ASSERT(it != aView.m_aStateChanges.end());
    boost::property_tree::ptree aPreviews = it->second.get_child("state").get_child("previews");
    // dummy.odp has 8 slides, so one preview per slide.
    CPPUNIT_ASSERT_EQUAL(size_t(8), aPreviews.size());
    const boost::property_tree::ptree* pPreviewForPart1 = nullptr;
    for (const auto& rEntry : aPreviews)
    {
        CPPUNIT_ASSERT(rEntry.second.get<sal_Int64>("width") > 0);
        CPPUNIT_ASSERT(rEntry.second.get<sal_Int64>("height") > 0);
        if (rEntry.second.get<int>("part") == 1)
            pPreviewForPart1 = &rEntry.second;
    }
    CPPUNIT_ASSERT(pPreviewForPart1);

    // The payload matches the model: the preview object the document reports for part 1.
    SdDrawDocument* pDocument = pXImpressDocument->GetDoc();
    SdrPageObj* pPreview = pDocument->GetCanvasPreviewForPart(1);
    CPPUNIT_ASSERT(pPreview);
    const ::tools::Rectangle aSnap = pPreview->GetSnapRect();
    CPPUNIT_ASSERT_EQUAL(o3tl::toTwips(aSnap.Left(), o3tl::Length::mm100),
                         pPreviewForPart1->get<sal_Int64>("x"));
}

CPPUNIT_TEST_FIXTURE(SdTiledRenderingTest, testPreviewEditModeEnterLeave)
{
    SdXImpressDocument* pXImpressDocument = createDoc("dummy.odp");
    SdTestViewCallback aView;
    dispatchCommand(mxComponent, u".uno:InsertCanvasSlide"_ustr, {});

    cpo::uno::Sequence<css::beans::PropertyValue> aArgs(comphelper::InitPropertySequence({
        { u"Part"_ustr, cpo::uno::Any(sal_Int32(1)) },
    }));
    dispatchCommand(mxComponent, u".uno:EnterPreviewEdit"_ustr, aArgs);

    auto it = aView.m_aStateChanges.find(".uno:PreviewEditMode");
    CPPUNIT_ASSERT(it != aView.m_aStateChanges.end());
    boost::property_tree::ptree aState = it->second.get_child("state");
    CPPUNIT_ASSERT_EQUAL(true, aState.get<bool>("active"));
    CPPUNIT_ASSERT_EQUAL(1, aState.get<int>("part"));
    CPPUNIT_ASSERT(aState.get<sal_Int64>("slideWidth") > 0);

    // Entering starts from an empty shape selection.
    auto itSelection = aView.m_aStateChanges.find(".uno:PreviewShapeSelection");
    CPPUNIT_ASSERT(itSelection != aView.m_aStateChanges.end());
    boost::property_tree::ptree aSelectionState = itSelection->second.get_child("state");
    CPPUNIT_ASSERT_EQUAL(true, aSelectionState.get<bool>("empty"));

    // The mode is per view state on the shell.
    sd::DrawViewShell* pDrawViewShell
        = static_cast<sd::DrawViewShell*>(pXImpressDocument->GetDocShell()->GetViewShell());
    CPPUNIT_ASSERT(pDrawViewShell->IsInPreviewEditMode());

    // Select a shape on the slide, so the view holds a non-empty selection when the mode ends.
    SdPage* pSlide = pXImpressDocument->GetDoc()->GetSdPage(1, PageKind::Standard);
    SdrObject* pTitle = pSlide->GetObj(0);
    CPPUNIT_ASSERT(pTitle);
    pDrawViewShell->GetPreviewEditMode()->SetSelectedShape(pTitle);
    aSelectionState = aView.m_aStateChanges[".uno:PreviewShapeSelection"].get_child("state");
    CPPUNIT_ASSERT_EQUAL(false, aSelectionState.get<bool>("empty"));

    dispatchCommand(mxComponent, u".uno:LeavePreviewEdit"_ustr, {});
    aState = aView.m_aStateChanges[".uno:PreviewEditMode"].get_child("state");
    CPPUNIT_ASSERT_EQUAL(false, aState.get<bool>("active"));
    CPPUNIT_ASSERT(!pDrawViewShell->IsInPreviewEditMode());

    // Leaving empties the shape selection as well.
    aSelectionState = aView.m_aStateChanges[".uno:PreviewShapeSelection"].get_child("state");
    CPPUNIT_ASSERT_EQUAL(true, aSelectionState.get<bool>("empty"));
}

// Entering preview edit mode drops any marked object, so the mark the entering click put on the
// preview does not linger through the mode and come back as a selection when the mode ends.
CPPUNIT_TEST_FIXTURE(SdTiledRenderingTest, testPreviewEditModeEntryClearsMarks)
{
    SdXImpressDocument* pXImpressDocument = createDoc("dummy.odp");
    SdTestViewCallback aView;
    dispatchCommand(mxComponent, u".uno:InsertCanvasSlide"_ustr, {});

    // A click on a preview marks its page object; marking it directly stands in for the click.
    sd::ViewShell* pViewShell = pXImpressDocument->GetDocShell()->GetViewShell();
    SdrPageObj* pPreview = pXImpressDocument->GetDoc()->GetCanvasPreviewForPart(1);
    CPPUNIT_ASSERT(pPreview);
    SdrView* pView = pViewShell->GetView();
    pView->MarkObj(pPreview, pView->GetSdrPageView());
    CPPUNIT_ASSERT_EQUAL(size_t(1), pView->GetMarkedObjectList().GetMarkCount());

    cpo::uno::Sequence<css::beans::PropertyValue> aArgs(comphelper::InitPropertySequence({
        { u"Part"_ustr, cpo::uno::Any(sal_Int32(1)) },
    }));
    dispatchCommand(mxComponent, u".uno:EnterPreviewEdit"_ustr, aArgs);

    sd::DrawViewShell* pDrawViewShell
        = static_cast<sd::DrawViewShell*>(pXImpressDocument->GetDocShell()->GetViewShell());
    CPPUNIT_ASSERT(pDrawViewShell->IsInPreviewEditMode());
    CPPUNIT_ASSERT_EQUAL(size_t(0), pView->GetMarkedObjectList().GetMarkCount());
}

CPPUNIT_TEST_FIXTURE(SdTiledRenderingTest, testPreviewEditModeSurvivesPaintPartSwitch)
{
    SdXImpressDocument* pXImpressDocument = createDoc("dummy.odp");
    SdTestViewCallback aView;
    dispatchCommand(mxComponent, u".uno:InsertCanvasSlide"_ustr, {});

    cpo::uno::Sequence<css::beans::PropertyValue> aArgs(comphelper::InitPropertySequence({
        { u"Part"_ustr, cpo::uno::Any(sal_Int32(1)) },
    }));
    dispatchCommand(mxComponent, u".uno:EnterPreviewEdit"_ustr, aArgs);

    sd::DrawViewShell* pDrawViewShell
        = static_cast<sd::DrawViewShell*>(pXImpressDocument->GetDocShell()->GetViewShell());
    CPPUNIT_ASSERT(pDrawViewShell->IsInPreviewEditMode());
    const int nCanvasPart = pXImpressDocument->getPart();

    // Painting a tile of another part goes to that part and back again, keeping the focus where
    // it is. The mode stays on while that happens.
    pXImpressDocument->setPart(1, /*bAllowChangeFocus*/ false);
    CPPUNIT_ASSERT(pDrawViewShell->IsInPreviewEditMode());
    pXImpressDocument->setPart(nCanvasPart, /*bAllowChangeFocus*/ false);
    CPPUNIT_ASSERT(pDrawViewShell->IsInPreviewEditMode());
    boost::property_tree::ptree aState
        = aView.m_aStateChanges[".uno:PreviewEditMode"].get_child("state");
    CPPUNIT_ASSERT_EQUAL(true, aState.get<bool>("active"));

    // The user moving to another page ends the mode and tells the view.
    pXImpressDocument->setPart(1, /*bAllowChangeFocus*/ true);
    CPPUNIT_ASSERT(!pDrawViewShell->IsInPreviewEditMode());
    aState = aView.m_aStateChanges[".uno:PreviewEditMode"].get_child("state");
    CPPUNIT_ASSERT_EQUAL(false, aState.get<bool>("active"));
}

CPPUNIT_TEST_FIXTURE(SdTiledRenderingTest, testPreviewEditModeSurvivesSamePageSwitch)
{
    SdXImpressDocument* pXImpressDocument = createDoc("dummy.odp");
    SdTestViewCallback aView;
    dispatchCommand(mxComponent, u".uno:InsertCanvasSlide"_ustr, {});

    cpo::uno::Sequence<css::beans::PropertyValue> aArgs(comphelper::InitPropertySequence({
        { u"Part"_ustr, cpo::uno::Any(sal_Int32(1)) },
    }));
    dispatchCommand(mxComponent, u".uno:EnterPreviewEdit"_ustr, aArgs);

    sd::DrawViewShell* pDrawViewShell
        = static_cast<sd::DrawViewShell*>(pXImpressDocument->GetDocShell()->GetViewShell());
    CPPUNIT_ASSERT(pDrawViewShell->IsInPreviewEditMode());
    const int nCanvasPart = pXImpressDocument->getPart();

    // Selecting the page the view already shows keeps the view where it is, so the mode stays on
    // even though the focus is free to move.
    pXImpressDocument->setPart(nCanvasPart, /*bAllowChangeFocus*/ true);
    Scheduler::ProcessEventsToIdle();
    CPPUNIT_ASSERT(pDrawViewShell->IsInPreviewEditMode());
    boost::property_tree::ptree aState
        = aView.m_aStateChanges[".uno:PreviewEditMode"].get_child("state");
    CPPUNIT_ASSERT_EQUAL(true, aState.get<bool>("active"));

    // Moving to another page ends the mode and tells the view.
    pXImpressDocument->setPart(1, /*bAllowChangeFocus*/ true);
    CPPUNIT_ASSERT(!pDrawViewShell->IsInPreviewEditMode());
    aState = aView.m_aStateChanges[".uno:PreviewEditMode"].get_child("state");
    CPPUNIT_ASSERT_EQUAL(false, aState.get<bool>("active"));
}

CPPUNIT_TEST_FIXTURE(SdTiledRenderingTest, testPreviewEditModeDropsWhenSlideDies)
{
    SdXImpressDocument* pXImpressDocument = createDoc("dummy.odp");
    SdTestViewCallback aView;
    // A second slide, so one can be deleted while its preview is entered.
    dispatchCommand(mxComponent, u".uno:InsertPage"_ustr, {});
    dispatchCommand(mxComponent, u".uno:InsertCanvasSlide"_ustr, {});

    cpo::uno::Sequence<css::beans::PropertyValue> aArgs(comphelper::InitPropertySequence({
        { u"Part"_ustr, cpo::uno::Any(sal_Int32(2)) },
    }));
    dispatchCommand(mxComponent, u".uno:EnterPreviewEdit"_ustr, aArgs);
    sd::DrawViewShell* pDrawViewShell
        = static_cast<sd::DrawViewShell*>(pXImpressDocument->GetDocShell()->GetViewShell());
    CPPUNIT_ASSERT(pDrawViewShell->IsInPreviewEditMode());

    // Removing the slide removes its preview, which ends the mode and tells the view.
    SdDrawDocument* pDocument = pXImpressDocument->GetDoc();
    SdPage* pSlide = pDocument->GetSdPage(2, PageKind::Standard);
    pDocument->RemovePage(pSlide->GetPageNum());
    Scheduler::ProcessEventsToIdle();

    CPPUNIT_ASSERT(!pDrawViewShell->IsInPreviewEditMode());
    boost::property_tree::ptree aState
        = aView.m_aStateChanges[".uno:PreviewEditMode"].get_child("state");
    CPPUNIT_ASSERT_EQUAL(false, aState.get<bool>("active"));
}

CPPUNIT_TEST_FIXTURE(SdTiledRenderingTest, testPreviewEditModeEndsWhenOtherViewDeletesSlide)
{
    SdXImpressDocument* pXImpressDocument = createDoc("dummy.odp");
    SdTestViewCallback aView1;
    int nView1 = KitHelper::getCurrentView();

    // A second slide, so the first view can enter its preview while a second view deletes it.
    dispatchCommand(mxComponent, u".uno:InsertPage"_ustr, {});
    dispatchCommand(mxComponent, u".uno:InsertCanvasSlide"_ustr, {});

    cpo::uno::Sequence<css::beans::PropertyValue> aArgs(comphelper::InitPropertySequence({
        { u"Part"_ustr, cpo::uno::Any(sal_Int32(2)) },
    }));
    dispatchCommand(mxComponent, u".uno:EnterPreviewEdit"_ustr, aArgs);
    sd::DrawViewShell* pDrawViewShell1
        = static_cast<sd::DrawViewShell*>(pXImpressDocument->GetDocShell()->GetViewShell());
    CPPUNIT_ASSERT(pDrawViewShell1->IsInPreviewEditMode());

    // A second view opens the same slide directly and deletes it there.
    KitHelper::createView();
    pXImpressDocument->initializeForTiledRendering(cpo::uno::Sequence<beans::PropertyValue>());
    pXImpressDocument->setPart(2);
    dispatchCommand(mxComponent, u".uno:DeletePage"_ustr, {});
    Scheduler::ProcessEventsToIdle();

    // The first view's mode ends along with the deleted preview, and it is told so.
    KitHelper::setView(nView1);
    CPPUNIT_ASSERT(!pDrawViewShell1->IsInPreviewEditMode());
    boost::property_tree::ptree aState
        = aView1.m_aStateChanges[".uno:PreviewEditMode"].get_child("state");
    CPPUNIT_ASSERT_EQUAL(false, aState.get<bool>("active"));
}

CPPUNIT_TEST_FIXTURE(SdTiledRenderingTest, testPreviewEditModeGesture)
{
    SdXImpressDocument* pXImpressDocument = createDoc("dummy.odp");
    SdTestViewCallback aView;
    dispatchCommand(mxComponent, u".uno:InsertCanvasSlide"_ustr, {});

    SdDrawDocument* pDocument = pXImpressDocument->GetDoc();
    SdrPageObj* pPreview = pDocument->GetCanvasPreviewForPart(1);
    CPPUNIT_ASSERT(pPreview);
    const Point aCenter = pPreview->GetSnapRect().Center();
    const int nX = o3tl::toTwips(aCenter.X(), o3tl::Length::mm100);
    const int nY = o3tl::toTwips(aCenter.Y(), o3tl::Length::mm100);

    // Ctrl + double click on the preview enters preview edit mode.
    pXImpressDocument->postMouseEvent(COKitMouseEventType::BUTTONDOWN, nX, nY, 1,
                                      MOUSE_LEFT, KEY_MOD1);
    pXImpressDocument->postMouseEvent(COKitMouseEventType::BUTTONUP, nX, nY, 1,
                                      MOUSE_LEFT, KEY_MOD1);
    pXImpressDocument->postMouseEvent(COKitMouseEventType::BUTTONDOWN, nX, nY, 2,
                                      MOUSE_LEFT, KEY_MOD1);
    pXImpressDocument->postMouseEvent(COKitMouseEventType::BUTTONUP, nX, nY, 2,
                                      MOUSE_LEFT, KEY_MOD1);
    Scheduler::ProcessEventsToIdle();

    sd::DrawViewShell* pDrawViewShell
        = static_cast<sd::DrawViewShell*>(pXImpressDocument->GetDocShell()->GetViewShell());
    CPPUNIT_ASSERT(pDrawViewShell->IsInPreviewEditMode());
    // Still on the canvas page: the gesture did not switch to the slide.
    CPPUNIT_ASSERT(pDrawViewShell->GetActualPage()->IsCanvasPage());

    dispatchCommand(mxComponent, u".uno:LeavePreviewEdit"_ustr, {});
    CPPUNIT_ASSERT(!pDrawViewShell->IsInPreviewEditMode());

    // A plain double click switches the view to the slide the preview shows.
    pXImpressDocument->postMouseEvent(COKitMouseEventType::BUTTONDOWN, nX, nY, 1,
                                      MOUSE_LEFT, 0);
    pXImpressDocument->postMouseEvent(COKitMouseEventType::BUTTONUP, nX, nY, 1,
                                      MOUSE_LEFT, 0);
    pXImpressDocument->postMouseEvent(COKitMouseEventType::BUTTONDOWN, nX, nY, 2,
                                      MOUSE_LEFT, 0);
    pXImpressDocument->postMouseEvent(COKitMouseEventType::BUTTONUP, nX, nY, 2,
                                      MOUSE_LEFT, 0);
    Scheduler::ProcessEventsToIdle();

    CPPUNIT_ASSERT(!pDrawViewShell->GetActualPage()->IsCanvasPage());
    CPPUNIT_ASSERT(!pDrawViewShell->IsInPreviewEditMode());
}

CPPUNIT_TEST_FIXTURE(SdTiledRenderingTest, testPreviewEditModeClickRouting)
{
    SdXImpressDocument* pXImpressDocument = createDoc("dummy.odp");
    SdTestViewCallback aView;
    dispatchCommand(mxComponent, u".uno:InsertCanvasSlide"_ustr, {});

    cpo::uno::Sequence<css::beans::PropertyValue> aArgs(comphelper::InitPropertySequence({
        { u"Part"_ustr, cpo::uno::Any(sal_Int32(1)) },
    }));
    dispatchCommand(mxComponent, u".uno:EnterPreviewEdit"_ustr, aArgs);

    sd::DrawViewShell* pDrawViewShell
        = static_cast<sd::DrawViewShell*>(pXImpressDocument->GetDocShell()->GetViewShell());
    CPPUNIT_ASSERT(pDrawViewShell->IsInPreviewEditMode());

    // A single click on another preview moves the editing there directly.
    SdDrawDocument* pDocument = pXImpressDocument->GetDoc();
    SdrPageObj* pOtherPreview = pDocument->GetCanvasPreviewForPart(2);
    CPPUNIT_ASSERT(pOtherPreview);
    const Point aOtherCenter = pOtherPreview->GetSnapRect().Center();
    const int nOtherX = o3tl::toTwips(aOtherCenter.X(), o3tl::Length::mm100);
    const int nOtherY = o3tl::toTwips(aOtherCenter.Y(), o3tl::Length::mm100);
    pXImpressDocument->postMouseEvent(COKitMouseEventType::BUTTONDOWN, nOtherX, nOtherY,
                                      1, MOUSE_LEFT, 0);
    pXImpressDocument->postMouseEvent(COKitMouseEventType::BUTTONUP, nOtherX, nOtherY,
                                      1, MOUSE_LEFT, 0);
    Scheduler::ProcessEventsToIdle();

    CPPUNIT_ASSERT(pDrawViewShell->IsInPreviewEditMode());
    boost::property_tree::ptree aState
        = aView.m_aStateChanges[".uno:PreviewEditMode"].get_child("state");
    CPPUNIT_ASSERT_EQUAL(true, aState.get<bool>("active"));
    CPPUNIT_ASSERT_EQUAL(2, aState.get<int>("part"));
    // The switch starts with no shape selected on the new slide.
    boost::property_tree::ptree aSelection
        = aView.m_aStateChanges[".uno:PreviewShapeSelection"].get_child("state");
    CPPUNIT_ASSERT_EQUAL(true, aSelection.get<bool>("empty"));

    // A click on empty canvas, away from every preview, leaves the mode.
    SdPage* pCanvasPage = pDocument->GetSdPage(0, PageKind::Standard);
    const int nEmptyX
        = o3tl::toTwips(pCanvasPage->GetWidth() - 20000, o3tl::Length::mm100);
    const int nEmptyY
        = o3tl::toTwips(pCanvasPage->GetHeight() - 20000, o3tl::Length::mm100);
    pXImpressDocument->postMouseEvent(COKitMouseEventType::BUTTONDOWN, nEmptyX, nEmptyY,
                                      1, MOUSE_LEFT, 0);
    pXImpressDocument->postMouseEvent(COKitMouseEventType::BUTTONUP, nEmptyX, nEmptyY,
                                      1, MOUSE_LEFT, 0);
    Scheduler::ProcessEventsToIdle();

    CPPUNIT_ASSERT(!pDrawViewShell->IsInPreviewEditMode());
    aState = aView.m_aStateChanges[".uno:PreviewEditMode"].get_child("state");
    CPPUNIT_ASSERT_EQUAL(false, aState.get<bool>("active"));
}

CPPUNIT_TEST_FIXTURE(SdTiledRenderingTest, testPreviewShapeSelection)
{
    SdXImpressDocument* pXImpressDocument = createDoc("dummy.odp");
    SdTestViewCallback aView;
    dispatchCommand(mxComponent, u".uno:InsertCanvasSlide"_ustr, {});

    cpo::uno::Sequence<css::beans::PropertyValue> aArgs(comphelper::InitPropertySequence({
        { u"Part"_ustr, cpo::uno::Any(sal_Int32(1)) },
    }));
    dispatchCommand(mxComponent, u".uno:EnterPreviewEdit"_ustr, aArgs);

    SdDrawDocument* pDocument = pXImpressDocument->GetDoc();
    SdrPageObj* pPreview = pDocument->GetCanvasPreviewForPart(1);
    CPPUNIT_ASSERT(pPreview);

    // The slide's title shape, mapped into canvas space, is the click target.
    SdPage* pSlide = pDocument->GetSdPage(1, PageKind::Standard);
    SdrObject* pTitle = pSlide->GetObj(0);
    CPPUNIT_ASSERT(pTitle);
    const Point aCanvasPoint = SdDrawDocument::ConvertSlideRectangleToCanvas(
                                   pTitle->GetLogicRect(), *pPreview)
                                   .Center();
    const int nX = o3tl::toTwips(aCanvasPoint.X(), o3tl::Length::mm100);
    const int nY = o3tl::toTwips(aCanvasPoint.Y(), o3tl::Length::mm100);

    pXImpressDocument->postMouseEvent(COKitMouseEventType::BUTTONDOWN, nX, nY, 1,
                                      MOUSE_LEFT, 0);
    pXImpressDocument->postMouseEvent(COKitMouseEventType::BUTTONUP, nX, nY, 1,
                                      MOUSE_LEFT, 0);
    Scheduler::ProcessEventsToIdle();

    auto it = aView.m_aStateChanges.find(".uno:PreviewShapeSelection");
    CPPUNIT_ASSERT(it != aView.m_aStateChanges.end());
    boost::property_tree::ptree aState = it->second.get_child("state");
    CPPUNIT_ASSERT_EQUAL(false, aState.get<bool>("empty"));
    CPPUNIT_ASSERT(aState.get<sal_Int64>("width") > 0);

    // The shape stays where it is; nothing on the canvas page got marked.
    sd::DrawViewShell* pDrawViewShell
        = static_cast<sd::DrawViewShell*>(pXImpressDocument->GetDocShell()->GetViewShell());
    CPPUNIT_ASSERT_EQUAL(pTitle, pDrawViewShell->GetPreviewEditMode()->GetSelectedShape());

    // A click inside the preview but off every shape clears the selection.
    const ::tools::Rectangle aPreviewRectangle = pPreview->GetSnapRect();
    const Point aEmptySpot(aPreviewRectangle.Left() + aPreviewRectangle.GetWidth() / 20,
                           aPreviewRectangle.Bottom() - aPreviewRectangle.GetHeight() / 20);
    pXImpressDocument->postMouseEvent(COKitMouseEventType::BUTTONDOWN,
                                      o3tl::toTwips(aEmptySpot.X(), o3tl::Length::mm100),
                                      o3tl::toTwips(aEmptySpot.Y(), o3tl::Length::mm100), 1,
                                      MOUSE_LEFT, 0);
    pXImpressDocument->postMouseEvent(COKitMouseEventType::BUTTONUP,
                                      o3tl::toTwips(aEmptySpot.X(), o3tl::Length::mm100),
                                      o3tl::toTwips(aEmptySpot.Y(), o3tl::Length::mm100), 1,
                                      MOUSE_LEFT, 0);
    Scheduler::ProcessEventsToIdle();
    aState = aView.m_aStateChanges[".uno:PreviewShapeSelection"].get_child("state");
    CPPUNIT_ASSERT_EQUAL(true, aState.get<bool>("empty"));

    // A click on empty canvas space outside the preview leaves the mode.
    pXImpressDocument->postMouseEvent(COKitMouseEventType::BUTTONDOWN,
                                      o3tl::toTwips(aPreviewRectangle.Left(), o3tl::Length::mm100) / 2,
                                      o3tl::toTwips(aPreviewRectangle.Top(), o3tl::Length::mm100) / 2,
                                      1, MOUSE_LEFT, 0);
    pXImpressDocument->postMouseEvent(COKitMouseEventType::BUTTONUP,
                                      o3tl::toTwips(aPreviewRectangle.Left(), o3tl::Length::mm100) / 2,
                                      o3tl::toTwips(aPreviewRectangle.Top(), o3tl::Length::mm100) / 2,
                                      1, MOUSE_LEFT, 0);
    Scheduler::ProcessEventsToIdle();
    CPPUNIT_ASSERT(!pDrawViewShell->IsInPreviewEditMode());
}

CPPUNIT_TEST_FIXTURE(SdTiledRenderingTest, testDeletePreviewShape)
{
    SdXImpressDocument* pXImpressDocument = createDoc("dummy.odp");
    SdTestViewCallback aView;
    dispatchCommand(mxComponent, u".uno:InsertCanvasSlide"_ustr, {});
    cpo::uno::Sequence<css::beans::PropertyValue> aArgs(comphelper::InitPropertySequence({
        { u"Part"_ustr, cpo::uno::Any(sal_Int32(1)) },
    }));
    dispatchCommand(mxComponent, u".uno:EnterPreviewEdit"_ustr, aArgs);

    SdDrawDocument* pDocument = pXImpressDocument->GetDoc();
    SdPage* pSlide = pDocument->GetSdPage(1, PageKind::Standard);
    const size_t nObjectCount = pSlide->GetObjCount();
    SdrObject* pTitle = pSlide->GetObj(0);

    sd::DrawViewShell* pDrawViewShell
        = static_cast<sd::DrawViewShell*>(pXImpressDocument->GetDocShell()->GetViewShell());
    pDrawViewShell->GetPreviewEditMode()->SetSelectedShape(pTitle);

    dispatchCommand(mxComponent, u".uno:DeletePreviewShape"_ustr, {});

    CPPUNIT_ASSERT_EQUAL(nObjectCount - 1, pSlide->GetObjCount());
    boost::property_tree::ptree aState
        = aView.m_aStateChanges[".uno:PreviewShapeSelection"].get_child("state");
    CPPUNIT_ASSERT_EQUAL(true, aState.get<bool>("empty"));

    // Undo restores the shape with its presentation-object role intact.
    dispatchCommand(mxComponent, u".uno:Undo"_ustr, {});
    CPPUNIT_ASSERT_EQUAL(nObjectCount, pSlide->GetObjCount());
    CPPUNIT_ASSERT_EQUAL(PresObjKind::Title, pSlide->GetPresObjKind(pSlide->GetObj(0)));
}

CPPUNIT_TEST_FIXTURE(SdTiledRenderingTest, testInsertShapeIntoSlide)
{
    SdXImpressDocument* pXImpressDocument = createDoc("dummy.odp");
    dispatchCommand(mxComponent, u".uno:InsertCanvasSlide"_ustr, {});
    SdDrawDocument* pDocument = pXImpressDocument->GetDoc();
    SdPage* pSlide = pDocument->GetSdPage(1, PageKind::Standard);
    const size_t nObjectCount = pSlide->GetObjCount();

    // A 4000 x 3000 twip rectangle at slide position (2000, 1500).
    cpo::uno::Sequence<css::beans::PropertyValue> aArgs(comphelper::InitPropertySequence({
        { u"ShapeType"_ustr, cpo::uno::Any(u"rectangle"_ustr) },
        { u"Part"_ustr, cpo::uno::Any(sal_Int32(1)) },
        { u"X"_ustr, cpo::uno::Any(sal_Int32(2000)) },
        { u"Y"_ustr, cpo::uno::Any(sal_Int32(1500)) },
        { u"Width"_ustr, cpo::uno::Any(sal_Int32(4000)) },
        { u"Height"_ustr, cpo::uno::Any(sal_Int32(3000)) },
    }));
    dispatchCommand(mxComponent, u".uno:InsertShapeIntoSlide"_ustr, aArgs);

    CPPUNIT_ASSERT_EQUAL(nObjectCount + 1, pSlide->GetObjCount());
    SdrObject* pShape = pSlide->GetObj(pSlide->GetObjCount() - 1);
    CPPUNIT_ASSERT_EQUAL(SdrObjKind::CustomShape, pShape->GetObjIdentifier());
    const ::tools::Rectangle aRectangle = pShape->GetLogicRect();
    CPPUNIT_ASSERT_EQUAL(o3tl::convert(2000, o3tl::Length::twip, o3tl::Length::mm100),
                         static_cast<sal_Int64>(aRectangle.Left()));
    CPPUNIT_ASSERT_EQUAL(o3tl::convert(4000, o3tl::Length::twip, o3tl::Length::mm100),
                         static_cast<sal_Int64>(aRectangle.GetWidth()));

    // Undo removes it again.
    dispatchCommand(mxComponent, u".uno:Undo"_ustr, {});
    CPPUNIT_ASSERT_EQUAL(nObjectCount, pSlide->GetObjCount());
}

CPPUNIT_TEST_FIXTURE(SdTiledRenderingTest, testCreateCurveAlongPath)
{
    // a curve drawn in the client is made along the path drawn, with its curved segments
    SdXImpressDocument* pXImpressDocument = createDoc("dummy.odp");
    SdPage* pSlide = pXImpressDocument->GetDoc()->GetSdPage(0, PageKind::Standard);
    const size_t nObjectCount = pSlide->GetObjCount();

    cpo::uno::Sequence<css::beans::PropertyValue> aArgs(comphelper::InitPropertySequence({
        { u"Path"_ustr,
          cpo::uno::Any(u"{\"path\": [{\"points\": ["
                        "{\"x\": 1000, \"y\": 3000, \"aheadX\": 2000, \"aheadY\": 1000},"
                        "{\"x\": 5000, \"y\": 3000, \"behindX\": 4000, \"behindY\": 1000}"
                        "]}]}"_ustr) },
    }));
    dispatchCommand(mxComponent, u".uno:Bezier_Unfilled"_ustr, aArgs);

    CPPUNIT_ASSERT_EQUAL(nObjectCount + 1, pSlide->GetObjCount());
    auto pCurve = dynamic_cast<SdrPathObj*>(pSlide->GetObj(pSlide->GetObjCount() - 1));
    CPPUNIT_ASSERT(pCurve);
    const basegfx::B2DPolygon aCurve(pCurve->GetPathPoly().getB2DPolygon(0));
    CPPUNIT_ASSERT_EQUAL(sal_uInt32(2), aCurve.count());
    CPPUNIT_ASSERT(aCurve.areControlPointsUsed());
    CPPUNIT_ASSERT(!aCurve.isClosed());
    // the path arrives in twips and the model holds it in its own unit
    const double fToModel(o3tl::convert(1.0, o3tl::Length::twip, o3tl::Length::mm100));
    CPPUNIT_ASSERT_DOUBLES_EQUAL(1000 * fToModel, aCurve.getB2DPoint(0).getX(), 1.0);
    CPPUNIT_ASSERT_DOUBLES_EQUAL(5000 * fToModel, aCurve.getB2DPoint(1).getX(), 1.0);
    CPPUNIT_ASSERT_DOUBLES_EQUAL(2000 * fToModel, aCurve.getNextControlPoint(0).getX(), 1.0);
}

CPPUNIT_TEST_FIXTURE(SdTiledRenderingTest, testCreateCurveWithClosingCurve)
{
    // a closed curve keeps its points as given, with no point added where it closes: a single
    // point whose two weights span a loop, and a curved edge from the last point to the first
    SdXImpressDocument* pXImpressDocument = createDoc("dummy.odp");
    SdPage* pSlide = pXImpressDocument->GetDoc()->GetSdPage(0, PageKind::Standard);

    cpo::uno::Sequence<css::beans::PropertyValue> aArgs(comphelper::InitPropertySequence({
        { u"Path"_ustr,
          cpo::uno::Any(u"{\"path\": ["
                        "{\"closed\": true, \"points\": [{\"x\": 1000, \"y\": 3000,"
                        " \"behindX\": 2000, \"behindY\": 1000, \"aheadX\": 0, \"aheadY\": 1000}]},"
                        "{\"closed\": true, \"points\": [{\"x\": 4000, \"y\": 3000},"
                        " {\"x\": 6000, \"y\": 3000, \"aheadX\": 6000, \"aheadY\": 1000}]}"
                        "]}"_ustr) },
    }));
    dispatchCommand(mxComponent, u".uno:BezierFill"_ustr, aArgs);

    auto pCurve = dynamic_cast<SdrPathObj*>(pSlide->GetObj(pSlide->GetObjCount() - 1));
    CPPUNIT_ASSERT(pCurve);
    const basegfx::B2DPolyPolygon& rPath(pCurve->GetPathPoly());
    CPPUNIT_ASSERT_EQUAL(sal_uInt32(2), rPath.count());
    const basegfx::B2DPolygon aLoop(rPath.getB2DPolygon(0));
    CPPUNIT_ASSERT_EQUAL(sal_uInt32(1), aLoop.count());
    CPPUNIT_ASSERT(aLoop.isClosed());
    CPPUNIT_ASSERT(aLoop.isPrevControlPointUsed(0));
    CPPUNIT_ASSERT(aLoop.isNextControlPointUsed(0));
    const basegfx::B2DPolygon aClosing(rPath.getB2DPolygon(1));
    CPPUNIT_ASSERT_EQUAL(sal_uInt32(2), aClosing.count());
    CPPUNIT_ASSERT(aClosing.isClosed());
    // the edge back to the first point has one weight only, at its start
    CPPUNIT_ASSERT(aClosing.isNextControlPointUsed(1));
    CPPUNIT_ASSERT(!aClosing.isPrevControlPointUsed(0));
}

CPPUNIT_TEST_FIXTURE(SdTiledRenderingTest, testCreateClosedUnfilledPolygon)
{
    // an unfilled polygon drawn closed in the client stays closed, and has no fill
    SdXImpressDocument* pXImpressDocument = createDoc("dummy.odp");
    SdPage* pSlide = pXImpressDocument->GetDoc()->GetSdPage(0, PageKind::Standard);

    cpo::uno::Sequence<css::beans::PropertyValue> aArgs(comphelper::InitPropertySequence({
        { u"Path"_ustr,
          cpo::uno::Any(u"{\"path\": ["
                        "{\"closed\": true, \"points\": [{\"x\": 1000, \"y\": 1000},"
                        " {\"x\": 3000, \"y\": 1000}, {\"x\": 3000, \"y\": 3000}]},"
                        "{\"closed\": true, \"points\": [{\"x\": 4000, \"y\": 1000},"
                        " {\"x\": 6000, \"y\": 1000}, {\"x\": 5000, \"y\": 3000}]}"
                        "]}"_ustr) },
    }));
    dispatchCommand(mxComponent, u".uno:Polygon_Unfilled"_ustr, aArgs);

    auto pPolygon = dynamic_cast<SdrPathObj*>(pSlide->GetObj(pSlide->GetObjCount() - 1));
    CPPUNIT_ASSERT(pPolygon);
    CPPUNIT_ASSERT(pPolygon->IsClosed());
    const basegfx::B2DPolyPolygon& rPath(pPolygon->GetPathPoly());
    CPPUNIT_ASSERT_EQUAL(sal_uInt32(2), rPath.count());
    CPPUNIT_ASSERT(rPath.isClosed());
    // the start point is not repeated at the end
    CPPUNIT_ASSERT_EQUAL(sal_uInt32(3), rPath.getB2DPolygon(0).count());
    CPPUNIT_ASSERT_EQUAL(css::drawing::FillStyle_NONE,
                         pPolygon->GetMergedItem(XATTR_FILLSTYLE).GetValue());
}

CPPUNIT_TEST_FIXTURE(SdTiledRenderingTest, testCreateConnectorBetweenPoints)
{
    // a connector dragged out in the client from one shape to another is tied as the client says
    SdXImpressDocument* pXImpressDocument = createDoc("dummy.odp");
    SdPage* pSlide = pXImpressDocument->GetDoc()->GetSdPage(0, PageKind::Standard);

    // a box as X, Y, Width and Height, or two points as StartX, StartY, EndX and EndY, in twips
    const auto inTwips = [](sal_Int32 nX, sal_Int32 nY, sal_Int32 nX2, sal_Int32 nY2,
                            bool bPoints) {
        return comphelper::InitPropertySequence({
            { bPoints ? u"StartX"_ustr : u"X"_ustr, cpo::uno::Any(nX) },
            { bPoints ? u"StartY"_ustr : u"Y"_ustr, cpo::uno::Any(nY) },
            { bPoints ? u"EndX"_ustr : u"Width"_ustr, cpo::uno::Any(nX2) },
            { bPoints ? u"EndY"_ustr : u"Height"_ustr, cpo::uno::Any(nY2) },
        });
    };
    dispatchCommand(mxComponent, u".uno:BasicShapes.rectangle"_ustr,
                    inTwips(1000, 1000, 2000, 1000, false));
    SdrObject* pFirst = pSlide->GetObj(pSlide->GetObjCount() - 1);
    dispatchCommand(mxComponent, u".uno:BasicShapes.rectangle"_ustr,
                    inTwips(5000, 3000, 2000, 1000, false));
    SdrObject* pSecond = pSlide->GetObj(pSlide->GetObjCount() - 1);

    // from the middle of the right side of the first to the middle of the left side of the second,
    // tied to those two of the four sides
    cpo::uno::Sequence<css::beans::PropertyValue> aArgs(inTwips(3000, 1500, 5000, 3500, true));
    const OUString aTies(OUString::number(pFirst->GetUniqueID()) + " 1 "
                         + OUString::number(pSecond->GetUniqueID()) + " 3");
    aArgs.realloc(aArgs.getLength() + 1);
    aArgs.getArray()[aArgs.getLength() - 1] = comphelper::makePropertyValue(u"Ties"_ustr, aTies);
    SfxUndoManager* pUndoManager = pXImpressDocument->GetDoc()->GetUndoManager();
    const size_t nUndoCount = pUndoManager->GetUndoActionCount();
    dispatchCommand(mxComponent, u".uno:Connector"_ustr, aArgs);
    // made and tied as one step
    CPPUNIT_ASSERT_EQUAL(nUndoCount + 1, pUndoManager->GetUndoActionCount());

    auto pConnector = dynamic_cast<SdrEdgeObj*>(pSlide->GetObj(pSlide->GetObjCount() - 1));
    CPPUNIT_ASSERT(pConnector);
    CPPUNIT_ASSERT_EQUAL(pFirst, pConnector->GetConnectedNode(true));
    CPPUNIT_ASSERT_EQUAL(pSecond, pConnector->GetConnectedNode(false));
    // a middle of a side is one of the four every object has, counted from 0
    CPPUNIT_ASSERT(pConnector->GetConnection(true).IsAutoVertex());
    CPPUNIT_ASSERT_EQUAL(sal_uInt16(1), pConnector->GetConnection(true).GetConnectorId());
    CPPUNIT_ASSERT(pConnector->GetConnection(false).IsAutoVertex());
    CPPUNIT_ASSERT_EQUAL(sal_uInt16(3), pConnector->GetConnection(false).GetConnectorId());

    // the run leaves each shape the way its side faces: from the right side of the first to
    // the right, into the left side of the second from the left
    const basegfx::B2DPolygon aRun(pConnector->GetEdgeTrackPath().getB2DPolygon(0));
    CPPUNIT_ASSERT(aRun.count() >= 2);
    CPPUNIT_ASSERT_EQUAL(aRun.getB2DPoint(0).getY(), aRun.getB2DPoint(1).getY());
    CPPUNIT_ASSERT(aRun.getB2DPoint(1).getX() > aRun.getB2DPoint(0).getX());
    const sal_uInt32 nLast(aRun.count() - 1);
    CPPUNIT_ASSERT_EQUAL(aRun.getB2DPoint(nLast).getY(), aRun.getB2DPoint(nLast - 1).getY());
    CPPUNIT_ASSERT(aRun.getB2DPoint(nLast - 1).getX() < aRun.getB2DPoint(nLast).getX());

    // an end moved to a point with no object to tie to hangs free there
    const Point aFree(10000, 10000);
    pConnector->MoveEndTo(false, aFree, nullptr, -1);
    CPPUNIT_ASSERT(!pConnector->GetConnectedNode(false));
    CPPUNIT_ASSERT_EQUAL(pFirst, pConnector->GetConnectedNode(true));
    CPPUNIT_ASSERT_EQUAL(aFree, pConnector->GetPoint(1));
}

CPPUNIT_TEST_FIXTURE(SdTiledRenderingTest, testCreateLineBetweenPoints)
{
    // a line dragged out in the client goes from where the drag began to where it ended
    SdXImpressDocument* pXImpressDocument = createDoc("dummy.odp");
    SdDrawDocument* pDocument = pXImpressDocument->GetDoc();
    SdPage* pSlide = pDocument->GetSdPage(0, PageKind::Standard);
    const size_t nObjectCount = pSlide->GetObjCount();

    // towards the upper left, so a line laid from the corners of its rectangle would be turned
    cpo::uno::Sequence<css::beans::PropertyValue> aArgs(comphelper::InitPropertySequence({
        { u"StartX"_ustr, cpo::uno::Any(sal_Int32(5000)) },
        { u"StartY"_ustr, cpo::uno::Any(sal_Int32(4000)) },
        { u"EndX"_ustr, cpo::uno::Any(sal_Int32(1000)) },
        { u"EndY"_ustr, cpo::uno::Any(sal_Int32(1500)) },
    }));
    dispatchCommand(mxComponent, u".uno:LineArrowEnd"_ustr, aArgs);

    CPPUNIT_ASSERT_EQUAL(nObjectCount + 1, pSlide->GetObjCount());
    auto pLine = dynamic_cast<SdrPathObj*>(pSlide->GetObj(pSlide->GetObjCount() - 1));
    CPPUNIT_ASSERT(pLine);
    const basegfx::B2DPolygon aLine(pLine->GetPathPoly().getB2DPolygon(0));
    CPPUNIT_ASSERT_EQUAL(sal_uInt32(2), aLine.count());
    const auto mm100 = [](sal_Int32 nTwips) {
        return double(o3tl::convert(nTwips, o3tl::Length::twip, o3tl::Length::mm100));
    };
    CPPUNIT_ASSERT_EQUAL(mm100(5000), aLine.getB2DPoint(0).getX());
    CPPUNIT_ASSERT_EQUAL(mm100(4000), aLine.getB2DPoint(0).getY());
    CPPUNIT_ASSERT_EQUAL(mm100(1000), aLine.getB2DPoint(1).getX());
    CPPUNIT_ASSERT_EQUAL(mm100(1500), aLine.getB2DPoint(1).getY());
    // the arrow stays at the end the drag ended at
    CPPUNIT_ASSERT(pLine->GetMergedItem(XATTR_LINEEND).GetLineEndValue().count() > 0);
    CPPUNIT_ASSERT_EQUAL(sal_uInt32(0),
                         pLine->GetMergedItem(XATTR_LINESTART).GetLineStartValue().count());
}

CPPUNIT_TEST_FIXTURE(SdTiledRenderingTest, testCreateFormControlInRectangle)
{
    // a form control dragged out in the client is made in its rectangle, under the id it was
    // given, and selected
    SdXImpressDocument* pXImpressDocument = createDoc("dummy.odp");
    SdPage* pSlide = pXImpressDocument->GetDoc()->GetSdPage(0, PageKind::Standard);
    const size_t nObjectCount = pSlide->GetObjCount();

    // the client gives the control an id reserved for its view
    tools::JsonWriter aWriter;
    pXImpressDocument->getCommandValues(aWriter,
                                        KitParsedCommand::parse(".uno:ReserveObjectIds?Count=16"));
    std::stringstream aStream((std::string(aWriter.finishAndGetAsOString())));
    boost::property_tree::ptree aTree;
    boost::property_tree::read_json(aStream, aTree);
    const sal_uInt64 nGivenId = aTree.get<sal_uInt64>("commandValues.first") + 2;

    cpo::uno::Sequence<css::beans::PropertyValue> aArgs(comphelper::InitPropertySequence({
        { u"Identifier"_ustr, cpo::uno::Any(sal_uInt16(SdrObjKind::FormButton)) },
        { u"Inventor"_ustr, cpo::uno::Any(sal_uInt32(SdrInventor::FmForm)) },
        { u"X"_ustr, cpo::uno::Any(sal_Int32(1000)) },
        { u"Y"_ustr, cpo::uno::Any(sal_Int32(2000)) },
        { u"Width"_ustr, cpo::uno::Any(sal_Int32(3000)) },
        { u"Height"_ustr, cpo::uno::Any(sal_Int32(800)) },
        { u"Id"_ustr, cpo::uno::Any(sal_uInt32(nGivenId)) },
    }));
    dispatchCommand(mxComponent, u".uno:CreateControl"_ustr, aArgs);

    CPPUNIT_ASSERT_EQUAL(nObjectCount + 1, pSlide->GetObjCount());
    SdrObject* pControl = pSlide->GetObj(pSlide->GetObjCount() - 1);
    CPPUNIT_ASSERT_EQUAL(SdrInventor::FmForm, pControl->GetObjInventor());
    CPPUNIT_ASSERT_EQUAL(nGivenId, pControl->GetUniqueID());
    // a form control is one kind of object, and its model says which control it is
    auto pUnoControl = dynamic_cast<SdrUnoObj*>(pControl);
    CPPUNIT_ASSERT(pUnoControl);
    cpo::uno::Reference<css::beans::XPropertySet> xModel(pUnoControl->GetUnoControlModel(),
                                                         cpo::uno::UNO_QUERY_THROW);
    CPPUNIT_ASSERT_EQUAL(css::form::FormComponentType::COMMANDBUTTON,
                         xModel->getPropertyValue(u"ClassId"_ustr).get<sal_Int16>());
    const ::tools::Rectangle aRectangle = pControl->GetLogicRect();
    CPPUNIT_ASSERT_EQUAL(o3tl::convert(1000, o3tl::Length::twip, o3tl::Length::mm100),
                         static_cast<sal_Int64>(aRectangle.Left()));
    CPPUNIT_ASSERT_EQUAL(o3tl::convert(3000, o3tl::Length::twip, o3tl::Length::mm100),
                         static_cast<sal_Int64>(aRectangle.GetWidth()));

    sd::ViewShell* pViewShell = pXImpressDocument->GetDocShell()->GetViewShell();
    const SdrMarkList& rMarkList = pViewShell->GetView()->GetMarkedObjectList();
    CPPUNIT_ASSERT_EQUAL(size_t(1), rMarkList.GetMarkCount());
    CPPUNIT_ASSERT_EQUAL(pControl, rMarkList.GetMark(0)->GetMarkedSdrObj());

    // one undo step takes it away
    dispatchCommand(mxComponent, u".uno:Undo"_ustr, {});
    CPPUNIT_ASSERT_EQUAL(nObjectCount, pSlide->GetObjCount());
}

CPPUNIT_TEST_FIXTURE(SdTiledRenderingTest, testCreateShapeInRectangle)
{
    // a shape dragged out in the client is made in its rectangle, also partly beside the slide
    SdXImpressDocument* pXImpressDocument = createDoc("dummy.odp");
    SdDrawDocument* pDocument = pXImpressDocument->GetDoc();
    SdPage* pSlide = pDocument->GetSdPage(0, PageKind::Standard);
    const size_t nObjectCount = pSlide->GetObjCount();

    cpo::uno::Sequence<css::beans::PropertyValue> aArgs(comphelper::InitPropertySequence({
        { u"X"_ustr, cpo::uno::Any(sal_Int32(-500)) },
        { u"Y"_ustr, cpo::uno::Any(sal_Int32(1500)) },
        { u"Width"_ustr, cpo::uno::Any(sal_Int32(4000)) },
        { u"Height"_ustr, cpo::uno::Any(sal_Int32(3000)) },
    }));
    dispatchCommand(mxComponent, u".uno:BasicShapes.rectangle"_ustr, aArgs);

    CPPUNIT_ASSERT_EQUAL(nObjectCount + 1, pSlide->GetObjCount());
    SdrObject* pShape = pSlide->GetObj(pSlide->GetObjCount() - 1);
    CPPUNIT_ASSERT_EQUAL(SdrObjKind::CustomShape, pShape->GetObjIdentifier());
    const ::tools::Rectangle aRectangle = pShape->GetLogicRect();
    CPPUNIT_ASSERT_EQUAL(o3tl::convert(-500, o3tl::Length::twip, o3tl::Length::mm100),
                         static_cast<sal_Int64>(aRectangle.Left()));
    CPPUNIT_ASSERT_EQUAL(o3tl::convert(1500, o3tl::Length::twip, o3tl::Length::mm100),
                         static_cast<sal_Int64>(aRectangle.Top()));
    CPPUNIT_ASSERT_EQUAL(o3tl::convert(4000, o3tl::Length::twip, o3tl::Length::mm100),
                         static_cast<sal_Int64>(aRectangle.GetWidth()));
    CPPUNIT_ASSERT_EQUAL(o3tl::convert(3000, o3tl::Length::twip, o3tl::Length::mm100),
                         static_cast<sal_Int64>(aRectangle.GetHeight()));

    // the new shape is the selection
    sd::ViewShell* pViewShell = pXImpressDocument->GetDocShell()->GetViewShell();
    const SdrMarkList& rMarkList = pViewShell->GetView()->GetMarkedObjectList();
    CPPUNIT_ASSERT_EQUAL(size_t(1), rMarkList.GetMarkCount());
    CPPUNIT_ASSERT_EQUAL(pShape, rMarkList.GetMark(0)->GetMarkedSdrObj());

    // one undo step takes it away
    dispatchCommand(mxComponent, u".uno:Undo"_ustr, {});
    CPPUNIT_ASSERT_EQUAL(nObjectCount, pSlide->GetObjCount());
}

CPPUNIT_TEST_FIXTURE(SdTiledRenderingTest, testShapeGhost)
{
    // the shape shown while it is dragged out is described by the engine, and the document stays
    // as it was
    SdXImpressDocument* pXImpressDocument = createDoc("dummy.odp");
    SdDrawDocument* pDocument = pXImpressDocument->GetDoc();
    SdPage* pSlide = pDocument->GetSdPage(0, PageKind::Standard);
    const size_t nObjectCount = pSlide->GetObjCount();
    const size_t nUndoCount = pDocument->GetUndoManager()->GetUndoActionCount();

    tools::JsonWriter aWriter;
    pXImpressDocument->getCommandValues(
        aWriter, KitParsedCommand::parse(".uno:ShapeGhost?Shape=BasicShapes.rectangle"));
    std::stringstream aStream((std::string(aWriter.finishAndGetAsOString())));
    boost::property_tree::ptree aTree;
    boost::property_tree::read_json(aStream, aTree);
    const boost::property_tree::ptree& rValues = aTree.get_child("commandValues");
    CPPUNIT_ASSERT_EQUAL(std::string("BasicShapes.rectangle"), rValues.get<std::string>("shape"));
    CPPUNIT_ASSERT(rValues.get<sal_Int64>("width") > 0);
    CPPUNIT_ASSERT(rValues.get<sal_Int64>("height") > 0);
    CPPUNIT_ASSERT(!rValues.get<std::string>("styleKey").empty());
    const boost::property_tree::ptree& rEntry = rValues.get_child("objects").front().second;
    CPPUNIT_ASSERT(!rEntry.get_child("primitives").empty());
    // the client gives a created shape its own id, so the look promises none
    CPPUNIT_ASSERT(!rValues.get_child_optional("id"));

    // a dimension line is described too, with the measurement its look is laid out from
    tools::JsonWriter aMeasureWriter;
    pXImpressDocument->getCommandValues(
        aMeasureWriter, KitParsedCommand::parse(".uno:ShapeGhost?Shape=MeasureLine"));
    std::stringstream aMeasureStream((std::string(aMeasureWriter.finishAndGetAsOString())));
    boost::property_tree::ptree aMeasureTree;
    boost::property_tree::read_json(aMeasureStream, aMeasureTree);
    const boost::property_tree::ptree& rMeasure
        = aMeasureTree.get_child("commandValues.objects").front().second;
    CPPUNIT_ASSERT(rMeasure.get_child_optional("measurement"));
    CPPUNIT_ASSERT(!rMeasure.get_child("transform").empty());

    // a connector too, with the numbers its run is worked out from
    tools::JsonWriter aConnectorWriter;
    pXImpressDocument->getCommandValues(
        aConnectorWriter, KitParsedCommand::parse(".uno:ShapeGhost?Shape=ConnectorLinesArrowEnd"));
    std::stringstream aConnectorStream((std::string(aConnectorWriter.finishAndGetAsOString())));
    boost::property_tree::ptree aConnectorTree;
    boost::property_tree::read_json(aConnectorStream, aConnectorTree);
    const boost::property_tree::ptree& rConnector
        = aConnectorTree.get_child("commandValues.objects").front().second;
    CPPUNIT_ASSERT_EQUAL(std::string("three"), rConnector.get<std::string>("routing.kind"));

    // the document does not know of it
    CPPUNIT_ASSERT_EQUAL(nObjectCount, pSlide->GetObjCount());
    CPPUNIT_ASSERT_EQUAL(nUndoCount, pDocument->GetUndoManager()->GetUndoActionCount());
}

namespace
{
/// The values the document answers to that command.
boost::property_tree::ptree commandValuesOf(SdXImpressDocument& rDocument,
                                            std::string_view aCommand)
{
    tools::JsonWriter aWriter;
    rDocument.getCommandValues(aWriter, KitParsedCommand::parse(aCommand));
    std::stringstream aStream((std::string(aWriter.finishAndGetAsOString())));
    boost::property_tree::ptree aTree;
    boost::property_tree::read_json(aStream, aTree);
    return aTree.get_child("commandValues");
}
}

CPPUNIT_TEST_FIXTURE(SdTiledRenderingTest, testInteractionGhostIsTheCopy)
{
    // a drag of the client runs on a copy of the shape: the copy is answered as the shape with
    // its flat outline, marked as interaction data, and the shape and its undo stay as they are
    SdXImpressDocument* pXImpressDocument = createDoc("dummy.odp");
    SdDrawDocument* pDocument = pXImpressDocument->GetDoc();
    SdPage* pSlide = pDocument->GetSdPage(0, PageKind::Standard);
    cpo::uno::Sequence<css::beans::PropertyValue> aArgs(comphelper::InitPropertySequence({
        { u"X"_ustr, cpo::uno::Any(sal_Int32(1000)) },
        { u"Y"_ustr, cpo::uno::Any(sal_Int32(1000)) },
        { u"Width"_ustr, cpo::uno::Any(sal_Int32(4000)) },
        { u"Height"_ustr, cpo::uno::Any(sal_Int32(3000)) },
    }));
    dispatchCommand(mxComponent, u".uno:BasicShapes.round-rectangle"_ustr, aArgs);
    auto* pShape = dynamic_cast<SdrObjCustomShape*>(pSlide->GetObj(pSlide->GetObjCount() - 1));
    CPPUNIT_ASSERT(pShape);
    const sal_uInt64 nId = pShape->GetUniqueID();
    const basegfx::B2DPolyPolygon aWas = pShape->GetLineGeometry(true);
    const size_t nUndoCount = pDocument->GetUndoManager()->GetUndoActionCount();

    const boost::property_tree::ptree aBegun = commandValuesOf(
        *pXImpressDocument,
        rtl::Concat2View(".uno:BeginInteraction?Ids=" + OString::number(nId) + "&Generation=7"));
    CPPUNIT_ASSERT_EQUAL(nId, aBegun.get_child("ids").front().second.get_value<sal_uInt64>());

    // the corner point taken far into the copy rounds it more
    sd::View* pView = pXImpressDocument->GetDocShell()->GetViewShell()->GetView();
    auto* pClone = dynamic_cast<SdrObjCustomShape*>(pView->GetInteractionClone(nId));
    CPPUNIT_ASSERT(pClone);
    const css::awt::Point aPoint = pClone->GetInteractionHandles().front().aPosition;
    pClone->DragMoveCustomShapeHdl(Point(aPoint.X + 2000, aPoint.Y + 2000), 0, true);
    pClone->InvalidateRenderGeometry();

    const boost::property_tree::ptree aGhost
        = commandValuesOf(*pXImpressDocument, ".uno:InteractionGhost?Generation=7");
    CPPUNIT_ASSERT_EQUAL(sal_Int64(7), aGhost.get<sal_Int64>("generation"));
    CPPUNIT_ASSERT(aGhost.get<bool>("interaction"));
    const boost::property_tree::ptree& rEntry = aGhost.get_child("objects").front().second;
    CPPUNIT_ASSERT_EQUAL(nId, rEntry.get<sal_uInt64>("id"));
    CPPUNIT_ASSERT(!rEntry.get_child("primitives").empty());
    const boost::property_tree::ptree& rOutline = aGhost.get_child("outlines").front().second;
    CPPUNIT_ASSERT_EQUAL(nId, rOutline.get<sal_uInt64>("id"));
    CPPUNIT_ASSERT(!rOutline.get_child("outline").front().second.get_child("points").empty());

    // the shape and its undo did not change
    CPPUNIT_ASSERT(aWas.operator==(pShape->GetLineGeometry(true)));
    CPPUNIT_ASSERT(aWas != pClone->GetLineGeometry(true));
    CPPUNIT_ASSERT_EQUAL(nUndoCount, pDocument->GetUndoManager()->GetUndoActionCount());

    // the end drops the copy
    commandValuesOf(*pXImpressDocument, ".uno:EndInteraction?Generation=7");
    CPPUNIT_ASSERT(!pView->GetInteractionClone(nId));
}

namespace
{
/// The first checksum in rTree and below it, or 0 where there is none.
sal_Int64 firstChecksumIn(const boost::property_tree::ptree& rTree)
{
    for (const auto& rChild : rTree)
    {
        if (rChild.first == "checksum")
            return rChild.second.get_value<sal_Int64>();
        if (const sal_Int64 nFound = firstChecksumIn(rChild.second))
            return nFound;
    }
    return 0;
}
}

CPPUNIT_TEST_FIXTURE(SdTiledRenderingTest, testInteractionGhostPicturesStayApart)
{
    // the picture a ghost frame of a drag draws can be fetched while the drag runs, but is not
    // kept with the pictures of the document, and goes when the drag ends
    SdXImpressDocument* pXImpressDocument = createDoc("dummy.odp");
    SdDrawDocument* pDocument = pXImpressDocument->GetDoc();
    SdPage* pSlide = pDocument->GetSdPage(0, PageKind::Standard);
    Bitmap aBitmap(Size(4, 4), vcl::PixelFormat::N24_BPP);
    aBitmap.Erase(COL_LIGHTBLUE);
    rtl::Reference<SdrGrafObj> pGraphic = new SdrGrafObj(
        *pDocument, Graphic(aBitmap), ::tools::Rectangle(Point(1000, 1000), Size(3000, 3000)));
    pSlide->InsertObject(pGraphic.get());
    const sal_uInt64 nId = pGraphic->GetUniqueID();

    commandValuesOf(
        *pXImpressDocument,
        rtl::Concat2View(".uno:BeginInteraction?Ids=" + OString::number(nId) + "&Generation=3"));
    const boost::property_tree::ptree aGhost
        = commandValuesOf(*pXImpressDocument, ".uno:InteractionGhost?Generation=3");
    const sal_Int64 nChecksum = firstChecksumIn(aGhost.get_child("objects"));
    CPPUNIT_ASSERT(nChecksum != 0);

    drawinglayer::VectorResourceCache& rResources = pXImpressDocument->getVectorResources();
    const auto isFound = [&rResources, nChecksum]
    { return rResources.graphicAnswer(nChecksum).find("\"error\"") == std::string::npos; };
    CPPUNIT_ASSERT(isFound());
    CPPUNIT_ASSERT(!rResources.getBitmapCache().contains(nChecksum));

    commandValuesOf(*pXImpressDocument, ".uno:EndInteraction?Generation=3");
    CPPUNIT_ASSERT(!isFound());
}

namespace
{
/// The vector content of the page as the document answers a request for it: whole, or only what
/// changed since that version.
boost::property_tree::ptree vectorReplyOf(SdXImpressDocument* pXImpressDocument,
                                          const SdPage* pPage, sal_Int64 nSince = -1)
{
    OString aCommand = ".uno:VectorPrimitives?partid=" + pPage->GetGuid().getString();
    if (nSince >= 0)
        aCommand += "&since=" + OString::number(nSince)
                    + "&epoch=" + OString::number(pXImpressDocument->getVectorEpoch());
    tools::JsonWriter aJsonWriter;
    pXImpressDocument->getCommandValues(aJsonWriter, KitParsedCommand::parse(
                                                         aCommand));
    std::stringstream aStream(std::string(aJsonWriter.finishAndGetAsOString()));
    boost::property_tree::ptree aTree;
    boost::property_tree::read_json(aStream, aTree);
    return aTree;
}

/// The motion paths of the entry with that id in the reply, or nothing when the reply has no
/// entry for it.
std::optional<std::vector<boost::property_tree::ptree>>
motionPathsIn(const boost::property_tree::ptree& rReply, sal_uInt64 nId)
{
    const auto oObjects = rReply.get_child_optional("objects");
    if (!oObjects)
        return std::nullopt;
    for (const auto& rEntry : *oObjects)
    {
        if (rEntry.second.get<sal_uInt64>("id") != nId)
            continue;
        std::vector<boost::property_tree::ptree> aPaths;
        if (const auto oPaths = rEntry.second.get_child_optional("motionPaths"))
            for (const auto& rPath : *oPaths)
                aPaths.push_back(rPath.second);
        return aPaths;
    }
    return std::nullopt;
}

/// Calls the function for every motion animation under the node.
void forEachMotion(const uno::Reference<animations::XAnimationNode>& xNode,
                   const std::function<void(const uno::Reference<animations::XAnimateMotion>&)>& rDo)
{
    if (uno::Reference<animations::XAnimateMotion> xMotion{ xNode, uno::UNO_QUERY })
        rDo(xMotion);
    uno::Reference<container::XEnumerationAccess> xContainer(xNode, uno::UNO_QUERY);
    if (!xContainer)
        return;
    uno::Reference<container::XEnumeration> xChildren = xContainer->createEnumeration();
    while (xChildren->hasMoreElements())
        forEachMotion(
            uno::Reference<animations::XAnimationNode>(xChildren->nextElement(), uno::UNO_QUERY),
            rDo);
}
}

namespace
{
/// The changes that entry of the vector content names for engine copies, empty where none.
std::vector<std::string> engineGhostForOf(const boost::property_tree::ptree& rReply,
                                          sal_uInt64 nId)
{
    std::vector<std::string> aChanges;
    for (const auto& rEntry : rReply.get_child("objects"))
    {
        if (rEntry.second.get<sal_uInt64>("id", 0) != nId)
            continue;
        if (const auto oChanges = rEntry.second.get_child_optional("engineGhostFor"))
            for (const auto& rChange : *oChanges)
                aChanges.push_back(rChange.second.get_value<std::string>());
    }
    return aChanges;
}
}

CPPUNIT_TEST_FIXTURE(SdTiledRenderingTest, testEngineGhostForNamesWhatLooksItsOwn)
{
    // a hairline rectangle with a fill of one colour looks the same scaled as its picture
    // stretched, so a drag of it needs no copies; with a fat line the line keeps its width, so
    // a scale and a shear want copies, and a turn does not
    SdXImpressDocument* pXImpressDocument = createDoc("dummy.odp");
    SdDrawDocument* pDocument = pXImpressDocument->GetDoc();
    SdPage* pSlide = pDocument->GetSdPage(0, PageKind::Standard);
    const auto aRectangle = [&](sal_Int32 nLineWidth) {
        rtl::Reference<SdrRectObj> xRectangle
            = new SdrRectObj(*pDocument, ::tools::Rectangle(1000, 1000, 6000, 3000));
        xRectangle->SetMergedItem(XFillStyleItem(css::drawing::FillStyle_SOLID));
        xRectangle->SetMergedItem(XFillColorItem(OUString(), COL_LIGHTBLUE));
        xRectangle->SetMergedItem(XLineStyleItem(css::drawing::LineStyle_SOLID));
        xRectangle->SetMergedItem(XLineWidthItem(nLineWidth));
        pSlide->InsertObject(xRectangle.get());
        return xRectangle->GetUniqueID();
    };
    const sal_uInt64 nHairline = aRectangle(0);
    const sal_uInt64 nFat = aRectangle(200);

    const boost::property_tree::ptree aReply = vectorReplyOf(pXImpressDocument, pSlide);
    CPPUNIT_ASSERT(engineGhostForOf(aReply, nHairline).empty());
    const std::vector<std::string> aFat = engineGhostForOf(aReply, nFat);
    CPPUNIT_ASSERT_EQUAL(size_t(2), aFat.size());
    CPPUNIT_ASSERT_EQUAL(std::string("scale"), aFat[0]);
    CPPUNIT_ASSERT_EQUAL(std::string("shear"), aFat[1]);
}

namespace
{
/// The object entry of that id in a reply of the vector content.
boost::property_tree::ptree entryOf(const boost::property_tree::ptree& rReply, sal_uInt64 nId)
{
    for (const auto& rEntry : rReply.get_child("objects"))
        if (rEntry.second.get<sal_uInt64>("id", 0) == nId)
            return rEntry.second;
    return {};
}
}

CPPUNIT_TEST_FIXTURE(SdTiledRenderingTest, testObjectsTellWhatTheyCanBeTakenApartInto)
{
    // the client enables combine, split, break and the conversions from what each selected
    // object tells of itself, as the office's view reads it from the objects
    SdXImpressDocument* pXImpressDocument = createDoc("dummy.odp");
    SdDrawDocument* pDocument = pXImpressDocument->GetDoc();
    SdPage* pSlide = pDocument->GetSdPage(0, PageKind::Standard);
    rtl::Reference<SdrRectObj> xRectangle
        = new SdrRectObj(*pDocument, ::tools::Rectangle(1000, 1000, 3000, 3000));
    pSlide->InsertObject(xRectangle.get());
    basegfx::B2DPolyPolygon aTwoSquares;
    aTwoSquares.append(
        basegfx::utils::createPolygonFromRect(basegfx::B2DRange(0, 0, 1000, 1000)));
    aTwoSquares.append(
        basegfx::utils::createPolygonFromRect(basegfx::B2DRange(2000, 0, 3000, 1000)));
    rtl::Reference<SdrPathObj> xPath
        = new SdrPathObj(*pDocument, SdrObjKind::Polygon, std::move(aTwoSquares));
    pSlide->InsertObject(xPath.get());
    Bitmap aBitmap(Size(4, 4), vcl::PixelFormat::N24_BPP);
    aBitmap.Erase(COL_LIGHTBLUE);
    rtl::Reference<SdrGrafObj> xPicture = new SdrGrafObj(
        *pDocument, Graphic(aBitmap), ::tools::Rectangle(Point(5000, 1000), Size(2000, 2000)));
    pSlide->InsertObject(xPicture.get());
    rtl::Reference<SdrPageObj> xThumbnail = new SdrPageObj(
        *pDocument, ::tools::Rectangle(Point(8000, 1000), Size(2000, 2000)), pSlide);
    pSlide->InsertObject(xThumbnail.get());

    const boost::property_tree::ptree aReply = vectorReplyOf(pXImpressDocument, pSlide);
    const boost::property_tree::ptree aRectangle = entryOf(aReply, xRectangle->GetUniqueID());
    CPPUNIT_ASSERT(!aRectangle.get_optional<bool>("cannotBeCombined").has_value());
    CPPUNIT_ASSERT(!aRectangle.get_optional<bool>("canBeSplit").has_value());
    CPPUNIT_ASSERT(!aRectangle.get_optional<bool>("holdsBitmap").has_value());

    const boost::property_tree::ptree aPath = entryOf(aReply, xPath->GetUniqueID());
    CPPUNIT_ASSERT(aPath.get<bool>("canBeSplit", false));
    CPPUNIT_ASSERT(aPath.get<bool>("canBeBrokenIntoLines", false));

    // a bitmap holds no shapes to take apart
    const boost::property_tree::ptree aPicture = entryOf(aReply, xPicture->GetUniqueID());
    CPPUNIT_ASSERT(aPicture.get<bool>("holdsBitmap", false));
    CPPUNIT_ASSERT(!aPicture.get_optional<bool>("holdsMetafile").has_value());
    CPPUNIT_ASSERT(!aPicture.get_optional<bool>("breaksIntoShapes").has_value());

    // a picture of a slide cannot be made a path or a polygon
    const boost::property_tree::ptree aThumbnail = entryOf(aReply, xThumbnail->GetUniqueID());
    CPPUNIT_ASSERT(aThumbnail.get<bool>("cannotBeCombined", false));
}

namespace
{
/// Whether a primitive of that type is among the primitives of the tree, however deep.
bool holdsPrimitive(const boost::property_tree::ptree& rPrimitives, std::string_view aType,
                    boost::property_tree::ptree& rFound)
{
    for (const auto& rPrimitive : rPrimitives)
    {
        if (rPrimitive.second.get<std::string>("type", "") == aType)
        {
            rFound = rPrimitive.second;
            return true;
        }
        if (const auto oChildren = rPrimitive.second.get_child_optional("children"))
            if (holdsPrimitive(*oChildren, aType, rFound))
                return true;
    }
    return false;
}
}

CPPUNIT_TEST_FIXTURE(SdTiledRenderingTest, testSlideBackgroundFillTravelsAsItsOutline)
{
    // a shape filled with the slide background shows the page's background fill under it, which
    // the client draws from the page itself, so the shape names its outline only
    SdXImpressDocument* pXImpressDocument = createDoc("dummy.odp");
    SdDrawDocument* pDocument = pXImpressDocument->GetDoc();
    SdPage* pSlide = pDocument->GetSdPage(0, PageKind::Standard);
    rtl::Reference<SdrRectObj> xRectangle
        = new SdrRectObj(*pDocument, ::tools::Rectangle(1000, 1000, 6000, 3000));
    // the mode is read where the shape has no fill of its own
    xRectangle->SetMergedItem(XFillStyleItem(css::drawing::FillStyle_NONE));
    xRectangle->SetMergedItem(XFillUseSlideBackgroundItem(true));
    xRectangle->SetMergedItem(XLineStyleItem(css::drawing::LineStyle_NONE));
    pSlide->InsertObject(xRectangle.get());
    // a slanted gradient would keep its angle in a scale, but the page draws it, not the shape
    pSlide->getSdrPageProperties().PutItem(XFillStyleItem(drawing::FillStyle_GRADIENT));
    pSlide->getSdrPageProperties().PutItem(XFillGradientItem(basegfx::BGradient(
        basegfx::BColorStops{ basegfx::BColorStop(0.0, basegfx::BColor(1.0, 0.0, 0.0)),
                              basegfx::BColorStop(1.0, basegfx::BColor(0.0, 0.0, 1.0)) },
        css::awt::GradientStyle_LINEAR, 450_deg10)));

    const boost::property_tree::ptree aReply = vectorReplyOf(pXImpressDocument, pSlide);
    boost::property_tree::ptree aFill;
    bool bFound = false;
    for (const auto& rEntry : aReply.get_child("objects"))
        if (rEntry.second.get<sal_uInt64>("id", 0) == xRectangle->GetUniqueID())
            bFound = holdsPrimitive(rEntry.second.get_child("primitives"), "slideBackgroundFill",
                                    aFill);
    CPPUNIT_ASSERT(bFound);
    // the outline in twips: the shape is 5000 wide in the model's unit
    const std::string aPath = aFill.get<std::string>("path");
    CPPUNIT_ASSERT_MESSAGE(aPath, aPath.find("2834.64566929134") != std::string::npos);
    CPPUNIT_ASSERT(engineGhostForOf(aReply, xRectangle->GetUniqueID()).empty());
}

CPPUNIT_TEST_FIXTURE(SdTiledRenderingTest, testSetMotionPath)
{
    // a motion path the client edited is set where the path it started from is still there, and
    // one undo step takes it back
    SdXImpressDocument* pXImpressDocument = createDoc("motion-paths.fodp");
    SdPage* pSlide = pXImpressDocument->GetDoc()->GetSdPage(0, PageKind::Standard);
    const sal_uInt64 nMovedId = svx::vector::idOf(*pSlide->GetObj(0));

    const auto aLine = [](sal_Int64 nEndX, sal_Int64 nEndY) {
        return OUString::fromUtf8(R"({"path":[{"points":[{"x":0,"y":0},{"x":)"
                                  + std::to_string(nEndX) + R"(,"y":)" + std::to_string(nEndY)
                                  + "}]}]}");
    };
    const auto aSetPath = [&](sal_Int32 nIndex, const OUString& rPath, const OUString& rWas) {
        cpo::uno::Sequence<css::beans::PropertyValue> aArgs(comphelper::InitPropertySequence({
            { u"ObjectId"_ustr, cpo::uno::Any(OUString::number(nMovedId)) },
            { u"Index"_ustr, cpo::uno::Any(nIndex) },
            { u"Path"_ustr, cpo::uno::Any(rPath) },
            { u"Was"_ustr, cpo::uno::Any(rWas) },
        }));
        dispatchCommand(mxComponent, u".uno:SetMotionPath"_ustr, aArgs);
    };
    // the end of the first path, as the client gets it: whole, or in what changed since that
    // version, which holds the object only where a change of its paths was noticed
    const auto aFirstEnd = [&](sal_Int64 nSince = -1) {
        const auto aPaths
            = motionPathsIn(vectorReplyOf(pXImpressDocument, pSlide, nSince), nMovedId);
        CPPUNIT_ASSERT(aPaths);
        CPPUNIT_ASSERT_EQUAL(size_t(2), aPaths->size());
        const auto& rEnd
            = aPaths->front().get_child("path").front().second.get_child("points").back().second;
        return std::pair(rEnd.get<sal_Int64>("x"), rEnd.get<sal_Int64>("y"));
    };
    CPPUNIT_ASSERT_EQUAL(sal_Int64(1587), aFirstEnd().first);
    // the view stands on another slide than the object, as it may while the client shows one
    pXImpressDocument->setPart(1);

    // an edit that started from another path than the one there changes nothing
    aSetPath(0, aLine(2000, 500), aLine(900, 0));
    CPPUNIT_ASSERT_EQUAL(sal_Int64(1587), aFirstEnd().first);
    // nor does a place past the object's paths
    aSetPath(2, aLine(2000, 500), aLine(1587, 0));
    CPPUNIT_ASSERT_EQUAL(sal_Int64(1587), aFirstEnd().first);

    // started from the path there, the edit is set, and the second path stays; the object goes
    // out again with it
    sal_Int64 nVersion = vectorReplyOf(pXImpressDocument, pSlide).get<sal_Int64>("version");
    aSetPath(0, aLine(2000, 500), aLine(1587, 0));
    CPPUNIT_ASSERT_EQUAL(sal_Int64(2000), aFirstEnd(nVersion).first);
    CPPUNIT_ASSERT_EQUAL(sal_Int64(500), aFirstEnd(nVersion).second);

    // and so it does after an undo
    nVersion = vectorReplyOf(pXImpressDocument, pSlide).get<sal_Int64>("version");
    dispatchCommand(mxComponent, u".uno:Undo"_ustr, {});
    CPPUNIT_ASSERT_EQUAL(sal_Int64(1587), aFirstEnd(nVersion).first);
    CPPUNIT_ASSERT_EQUAL(sal_Int64(0), aFirstEnd(nVersion).second);
}

CPPUNIT_TEST_FIXTURE(SdTiledRenderingTest, testAddDrawnMotionPath)
{
    // a motion path the client drew gives each target an effect along it, as one undo step
    SdXImpressDocument* pXImpressDocument = createDoc("motion-paths.fodp");
    SdPage* pSlide = pXImpressDocument->GetDoc()->GetSdPage(0, PageKind::Standard);
    const sal_uInt64 nMovedId = svx::vector::idOf(*pSlide->GetObj(0));
    const sal_uInt64 nStillId = svx::vector::idOf(*pSlide->GetObj(1));

    const auto aPathsOf = [&](sal_uInt64 nId) {
        const auto aPaths = motionPathsIn(vectorReplyOf(pXImpressDocument, pSlide), nId);
        return aPaths ? aPaths->size() : size_t(0);
    };
    CPPUNIT_ASSERT_EQUAL(size_t(2), aPathsOf(nMovedId));
    CPPUNIT_ASSERT_EQUAL(size_t(0), aPathsOf(nStillId));

    // drawn in twips on the slide, beside the still rectangle, whose middle is at 6803 by 1701
    cpo::uno::Sequence<css::beans::PropertyValue> aArgs(comphelper::InitPropertySequence({
        { u"Kind"_ustr, cpo::uno::Any(u"polygon"_ustr) },
        { u"Targets"_ustr,
          cpo::uno::Any(OUString::fromUtf8(R"({"targets":[{"id":")" + std::to_string(nStillId)
                                           + R"("},{"id":")" + std::to_string(nMovedId)
                                           + R"("}]})")) },
        { u"Duration"_ustr, cpo::uno::Any(u"2"_ustr) },
        { u"Path"_ustr,
          cpo::uno::Any(
              u"{\"path\":[{\"points\":[{\"x\":8000,\"y\":2000},{\"x\":10000,\"y\":2000}]}]}"_ustr) },
    }));
    dispatchCommand(mxComponent, u".uno:AddMotionPath"_ustr, aArgs);

    CPPUNIT_ASSERT_EQUAL(size_t(3), aPathsOf(nMovedId));
    const auto aStillPaths = motionPathsIn(vectorReplyOf(pXImpressDocument, pSlide), nStillId);
    CPPUNIT_ASSERT(aStillPaths);
    CPPUNIT_ASSERT_EQUAL(size_t(1), aStillPaths->size());
    // the path lies where it was drawn, measured from the middle of what moves
    const auto& rStart
        = aStillPaths->front().get_child("path").front().second.get_child("points").front().second;
    CPPUNIT_ASSERT_DOUBLES_EQUAL(1197.0, rStart.get<double>("x"), 3.0);
    CPPUNIT_ASSERT_DOUBLES_EQUAL(299.0, rStart.get<double>("y"), 3.0);

    // one undo takes the effects of both targets away
    dispatchCommand(mxComponent, u".uno:Undo"_ustr, {});
    CPPUNIT_ASSERT_EQUAL(size_t(2), aPathsOf(nMovedId));
    CPPUNIT_ASSERT_EQUAL(size_t(0), aPathsOf(nStillId));
}

CPPUNIT_TEST_FIXTURE(SdTiledRenderingTest, testVectorMotionPaths)
{
    // an object travels with its motion paths, in twips from its middle, and a changed path
    // makes it travel again
    SdXImpressDocument* pXImpressDocument = createDoc("motion-paths.fodp");
    SdPage* pSlide = pXImpressDocument->GetDoc()->GetSdPage(0, PageKind::Standard);
    const sal_uInt64 nMovedId = svx::vector::idOf(*pSlide->GetObj(0));
    const sal_uInt64 nStillId = svx::vector::idOf(*pSlide->GetObj(1));

    // the page is 28 cm by 16 cm and the paths go a tenth of its width to the right, then a
    // fifth of its height down, both in the order they play
    const boost::property_tree::ptree aWhole = vectorReplyOf(pXImpressDocument, pSlide);
    std::vector<boost::property_tree::ptree> aPaths
        = motionPathsIn(aWhole, nMovedId).value_or(std::vector<boost::property_tree::ptree>());
    CPPUNIT_ASSERT_EQUAL(size_t(2), aPaths.size());
    const auto aCheckLine = [](const boost::property_tree::ptree& rPath, sal_Int64 nEndX,
                               sal_Int64 nEndY) {
        const auto& rPoints = rPath.get_child("path").front().second.get_child("points");
        CPPUNIT_ASSERT_EQUAL(size_t(2), rPoints.size());
        CPPUNIT_ASSERT_EQUAL(sal_Int64(0), rPoints.front().second.get<sal_Int64>("x"));
        CPPUNIT_ASSERT_EQUAL(sal_Int64(0), rPoints.front().second.get<sal_Int64>("y"));
        CPPUNIT_ASSERT_EQUAL(nEndX, rPoints.back().second.get<sal_Int64>("x"));
        CPPUNIT_ASSERT_EQUAL(nEndY, rPoints.back().second.get<sal_Int64>("y"));
    };
    aCheckLine(aPaths[0], 1587, 0);
    aCheckLine(aPaths[1], 0, 1814);
    CPPUNIT_ASSERT(!aPaths[0].get_child_optional("paragraph"));
    CPPUNIT_ASSERT(motionPathsIn(aWhole, nStillId).value().empty());

    // a path changed through the animation nodes sends the moved object again
    const sal_Int64 nVersion = aWhole.get<sal_Int64>("version");
    bool bFirst = true;
    uno::Reference<drawing::XDrawPagesSupplier> xPagesSupplier(mxComponent, uno::UNO_QUERY_THROW);
    uno::Reference<animations::XAnimationNodeSupplier> xSupplier(
        xPagesSupplier->getDrawPages()->getByIndex(0), uno::UNO_QUERY_THROW);
    forEachMotion(xSupplier->getAnimationNode(),
                  [&bFirst](const uno::Reference<animations::XAnimateMotion>& xMotion) {
                      if (std::exchange(bFirst, false))
                          xMotion->setPath(uno::Any(u"M 0 0 L 0.2 0"_ustr));
                  });
    // the main sequence takes in a change of its nodes after a short wait
    boost::property_tree::ptree aDelta;
    std::optional<std::vector<boost::property_tree::ptree>> oChanged;
    for (int nTry = 0; nTry < 100 && !oChanged; ++nTry)
    {
        Scheduler::ProcessEventsToIdle();
        aDelta = vectorReplyOf(pXImpressDocument, pSlide, nVersion);
        oChanged = motionPathsIn(aDelta, nMovedId);
        if (!oChanged)
            std::this_thread::sleep_for(std::chrono::milliseconds(10));
    }
    CPPUNIT_ASSERT(oChanged);
    // the object without paths stands still, so it is not sent again
    CPPUNIT_ASSERT(!motionPathsIn(aDelta, nStillId));
    aPaths = *oChanged;
    CPPUNIT_ASSERT_EQUAL(size_t(2), aPaths.size());
    aCheckLine(aPaths[0], 3175, 0);
}

namespace
{
/// Keeps the state and the result a dispatched command finished with.
class DispatchResultCatcher : public cppu::WeakImplHelper<css::frame::XDispatchResultListener>
{
public:
    sal_Int16 mnState = -1;
    cpo::uno::Any maResult;

    virtual void dispatchFinished(const css::frame::DispatchResultEvent& rEvent) override
    {
        mnState = rEvent.State;
        maResult = rEvent.Result;
    }

    virtual void disposing(const css::lang::EventObject&) override {}
};
}

CPPUNIT_TEST_FIXTURE(SdTiledRenderingTest, testDeleteReportsWhetherItDeleted)
{
    // a client that takes deleted objects away at once is told whether the engine deleted them
    SdXImpressDocument* pXImpressDocument = createDoc("dummy.odp");
    SdPage* pSlide = pXImpressDocument->GetDoc()->GetSdPage(0, PageKind::Standard);
    const size_t nObjectCount = pSlide->GetObjCount();

    cpo::uno::Sequence<css::beans::PropertyValue> aArgs(comphelper::InitPropertySequence({
        { u"X"_ustr, cpo::uno::Any(sal_Int32(1000)) },
        { u"Y"_ustr, cpo::uno::Any(sal_Int32(1500)) },
        { u"Width"_ustr, cpo::uno::Any(sal_Int32(4000)) },
        { u"Height"_ustr, cpo::uno::Any(sal_Int32(3000)) },
    }));
    dispatchCommand(mxComponent, u".uno:BasicShapes.rectangle"_ustr, aArgs);
    CPPUNIT_ASSERT_EQUAL(nObjectCount + 1, pSlide->GetObjCount());

    // the new shape is selected, and goes
    rtl::Reference<DispatchResultCatcher> xDeleted(new DispatchResultCatcher);
    comphelper::dispatchCommand(u".uno:Delete"_ustr, {}, xDeleted);
    Scheduler::ProcessEventsToIdle();
    CPPUNIT_ASSERT_EQUAL(nObjectCount, pSlide->GetObjCount());
    CPPUNIT_ASSERT_EQUAL(sal_Int16(css::frame::DispatchResultState::SUCCESS), xDeleted->mnState);

    // with nothing selected nothing goes, which is no success
    rtl::Reference<DispatchResultCatcher> xNothing(new DispatchResultCatcher);
    comphelper::dispatchCommand(u".uno:Delete"_ustr, {}, xNothing);
    Scheduler::ProcessEventsToIdle();
    CPPUNIT_ASSERT(sal_Int16(css::frame::DispatchResultState::SUCCESS) != xNothing->mnState);
}

// A client that inserts a video or a background video is told the id the new video has in the
// presentation info.
CPPUNIT_TEST_FIXTURE(SdTiledRenderingTest, testMediaInsertGivesVideoId)
{
    SdXImpressDocument* pXImpressDocument = createDoc("2slides.odp");
    const OUString aVideoURL = m_directories.getURLFromSrc(u"/sd/qa/unit/data/video-320x240.webm");

    rtl::Reference<DispatchResultCatcher> xVideo(new DispatchResultCatcher);
    comphelper::dispatchCommand(
        u".uno:InsertAVMedia"_ustr,
        { comphelper::makePropertyValue(u"URL"_ustr, aVideoURL),
          comphelper::makePropertyValue(u"IsLink"_ustr, false),
          comphelper::makePropertyValue(u"Size"_ustr, css::awt::Size(320, 240)) },
        xVideo);
    Scheduler::ProcessEventsToIdle();

    boost::property_tree::ptree aInfo;
    readJSON(aInfo, pXImpressDocument->getPresentationInfo());
    const boost::property_tree::ptree& rSlide = child_at(aInfo, "slides", 0);
    CPPUNIT_ASSERT_EQUAL(size_t(1), rSlide.get_child("videos").size());
    CPPUNIT_ASSERT_EQUAL(sal_Int16(css::frame::DispatchResultState::SUCCESS), xVideo->mnState);
    CPPUNIT_ASSERT_EQUAL(
        OUString::fromUtf8(child_at(rSlide, "videos", 0).get<std::string>("id")),
        xVideo->maResult.get<OUString>());

    rtl::Reference<DispatchResultCatcher> xBackground(new DispatchResultCatcher);
    comphelper::dispatchCommand(u".uno:InsertVideoBackground"_ustr,
                                { comphelper::makePropertyValue(u"FileName"_ustr, aVideoURL) },
                                xBackground);
    Scheduler::ProcessEventsToIdle();

    readJSON(aInfo, pXImpressDocument->getPresentationInfo());
    const boost::property_tree::ptree& rMasterVideos
        = child_at(aInfo, "slides", 0).get_child("masterVideos");
    CPPUNIT_ASSERT_EQUAL(size_t(1), rMasterVideos.size());
    CPPUNIT_ASSERT_EQUAL(
        OUString::fromUtf8(rMasterVideos.begin()->second.get<std::string>("id")),
        xBackground->maResult.get<OUString>());
}

CPPUNIT_TEST_FIXTURE(SdTiledRenderingTest, testCreateTextInRectangle)
{
    // a text dragged out is made in its rectangle with a fixed width, a text clicked grows in
    // width too, and either is edited at once, as with the office's text tool
    SdXImpressDocument* pXImpressDocument = createDoc("dummy.odp");
    SdPage* pSlide = pXImpressDocument->GetDoc()->GetSdPage(0, PageKind::Standard);
    sd::ViewShell* pViewShell = pXImpressDocument->GetDocShell()->GetViewShell();

    const size_t nObjectCount = pSlide->GetObjCount();
    // an empty text goes again when the next one is made, so each is told by where it stands
    // a click gives the text a small room at the point it starts from
    const auto textAt = [&](sal_Int32 nX, bool bGrow) {
        cpo::uno::Sequence<css::beans::PropertyValue> aArgs(comphelper::InitPropertySequence({
            { u"X"_ustr, cpo::uno::Any(nX) },
            { u"Y"_ustr, cpo::uno::Any(sal_Int32(1500)) },
            { u"Width"_ustr, cpo::uno::Any(sal_Int32(bGrow ? 90 : 4000)) },
            { u"Height"_ustr, cpo::uno::Any(sal_Int32(600)) },
            { u"Grow"_ustr, cpo::uno::Any(bGrow) },
        }));
        dispatchCommand(mxComponent, u".uno:Text"_ustr, aArgs);
        CPPUNIT_ASSERT(pViewShell->GetView()->IsTextEdit());
        SdrObject* pText = pSlide->GetObj(pSlide->GetObjCount() - 1);
        CPPUNIT_ASSERT_EQUAL(o3tl::convert(nX, o3tl::Length::twip, o3tl::Length::mm100),
                             static_cast<sal_Int64>(pText->GetLogicRect().Left()));
        CPPUNIT_ASSERT_EQUAL(o3tl::convert(1500, o3tl::Length::twip, o3tl::Length::mm100),
                             static_cast<sal_Int64>(pText->GetLogicRect().Top()));
        return pText->GetMergedItem(SDRATTR_TEXT_AUTOGROWWIDTH).GetValue();
    };

    // dragged: the width stays as dragged
    CPPUNIT_ASSERT(!textAt(1000, false));
    // clicked: it grows with the text; the text tool did not stay on for it, so this is a new
    // text, and the first, left empty, went again
    CPPUNIT_ASSERT(textAt(3000, true));
    CPPUNIT_ASSERT_EQUAL(nObjectCount + 1, pSlide->GetObjCount());
}

namespace
{
/// The first text portion anywhere under the node, an empty one too, or nothing.
std::optional<tools::JsonPath> firstPortionUnder(const tools::JsonPath& rNode)
{
    if (rNode.getString("type").value_or(OString()) == "textSimplePortion")
        return rNode;
    for (const auto& rChild : rNode.tree())
        if (auto oFound = firstPortionUnder(rNode.sub(rChild.second)))
            return oFound;
    return std::nullopt;
}
}

CPPUNIT_TEST_FIXTURE(SdTiledRenderingTest, testTextLookIsTheTextMadeAtOnce)
{
    // a text box made by a drag or a click can be shown, in its edit, before the engine made it,
    // from the look of Text: the text made then is served as the look has it, placed at its box
    SdXImpressDocument* pXImpressDocument = createDoc("dummy.odp");
    SdPage* pSlide = pXImpressDocument->GetDoc()->GetSdPage(0, PageKind::Standard);
    sd::ViewShell* pViewShell = pXImpressDocument->GetDocShell()->GetViewShell();
    const size_t nObjectCount = pSlide->GetObjCount();

    tools::JsonWriter aLookWriter;
    pXImpressDocument->getCommandValues(aLookWriter,
                                        KitParsedCommand::parse(".uno:ShapeGhost?Shape=Text"));
    const OString aLookJson = aLookWriter.finishAndGetAsOString();
    const auto oLook
        = tools::JsonPath::parse(aLookJson);
    CPPUNIT_ASSERT(oLook);
    // the look makes nothing in the document
    CPPUNIT_ASSERT_EQUAL(nObjectCount, pSlide->GetObjCount());

    for (const bool bGrows : { false, true })
    {
        const auto oTextLook = oLook->at(bGrows ? "/commandValues/grows" : "/commandValues");
        CPPUNIT_ASSERT(oTextLook);
        const auto oLookEntry = oTextLook->at("/objects/0");
        const auto oLookEdit = oTextLook->at("/objects/1");
        CPPUNIT_ASSERT(oLookEntry);
        CPPUNIT_ASSERT(oLookEdit);
        CPPUNIT_ASSERT_EQUAL("texteditoverlay"_ostr,
                             oLookEdit->getString("kind").value_or(OString()));
        CPPUNIT_ASSERT(oLookEntry->getBool("textEdit").value_or(false));

        // the box sent is as high as the look, and a text that grows starts at the least width
        const sal_Int32 nX = 1000;
        const sal_Int32 nY = 1500;
        cpo::uno::Sequence<css::beans::PropertyValue> aArgs(comphelper::InitPropertySequence({
            { u"X"_ustr, cpo::uno::Any(nX) },
            { u"Y"_ustr, cpo::uno::Any(nY) },
            { u"Width"_ustr, cpo::uno::Any(sal_Int32(bGrows ? 10 : 4000)) },
            { u"Height"_ustr,
              cpo::uno::Any(sal_Int32(oTextLook->getInt("height").value_or(0))) },
            { u"Grow"_ustr, cpo::uno::Any(bGrows) },
        }));
        dispatchCommand(mxComponent, u".uno:Text"_ustr, aArgs);
        CPPUNIT_ASSERT(pViewShell->GetView()->IsTextEdit());

        const OString aJson = vectorPrimitivesOf(pXImpressDocument, pSlide);
        const auto oServed
            = tools::JsonPath::parse(aJson);
        CPPUNIT_ASSERT(oServed);
        const auto oServedEdit = findEntryOfKind(*oServed, "texteditoverlay");
        CPPUNIT_ASSERT(oServedEdit);
        const sal_Int64 nTextId = oServedEdit->getInt("parent").value_or(0);
        std::optional<tools::JsonPath> oServedEntry;
        for (size_t nIndex = 0; nIndex < oServed->getSize("/objects").value_or(0); ++nIndex)
        {
            auto oEntry = oServed->at(
                rtl::Concat2View("/objects/" + OString::number(sal_Int32(nIndex))));
            if (oEntry && oEntry->getInt("id").value_or(0) == nTextId)
                oServedEntry = oEntry;
        }
        CPPUNIT_ASSERT(oServedEntry);

        CPPUNIT_ASSERT_DOUBLES_EQUAL(double(oTextLook->getInt("height").value_or(0)),
                                     double(oServedEntry->getInt("height").value_or(-1)), 1.0);
        if (bGrows)
            CPPUNIT_ASSERT_DOUBLES_EQUAL(double(oTextLook->getInt("width").value_or(0)),
                                         double(oServedEntry->getInt("width").value_or(-1)), 1.0);

        // the empty text starts where the look has it in its box, in the same font
        const auto oLookPortion = firstPortionUnder(*oLookEdit);
        const auto oServedPortion = firstPortionUnder(*oServedEdit);
        CPPUNIT_ASSERT(oLookPortion);
        CPPUNIT_ASSERT(oServedPortion);
        CPPUNIT_ASSERT_EQUAL(OString(), oLookPortion->getString("text").value_or("?"_ostr));
        for (const char* pKey : { "familyname", "fontcolor", "fontId" })
            CPPUNIT_ASSERT_EQUAL(oServedPortion->getString(pKey).value_or(OString()),
                                 oLookPortion->getString(pKey).value_or(OString()));
        for (const char* pKey : { "fontSize", "lineHeight", "lineAscent" })
            CPPUNIT_ASSERT_DOUBLES_EQUAL(oServedPortion->getDouble(pKey).value_or(0),
                                         oLookPortion->getDouble(pKey).value_or(-1), 1.0);
        // a text that grows has the room of a running edit to grow in
        if (bGrows)
            CPPUNIT_ASSERT_DOUBLES_EQUAL(oServedPortion->getDouble("lineWidth").value_or(-1),
                                         oLookPortion->getDouble("lineWidth").value_or(-1), 1.0);
        const sal_Int64 nLookX = oTextLook->getInt("x").value_or(0);
        const sal_Int64 nLookY = oTextLook->getInt("y").value_or(0);
        CPPUNIT_ASSERT_DOUBLES_EQUAL(oServedPortion->getDouble("/matrix/4").value_or(0) - nX,
                                     oLookPortion->getDouble("/matrix/4").value_or(-1) - nLookX,
                                     1.0);
        CPPUNIT_ASSERT_DOUBLES_EQUAL(oServedPortion->getDouble("/matrix/5").value_or(0) - nY,
                                     oLookPortion->getDouble("/matrix/5").value_or(-1) - nLookY,
                                     1.0);
    }
}

CPPUNIT_TEST_FIXTURE(SdTiledRenderingTest, testShapeLookCarriesItsEdit)
{
    // a shape made by a drag can be edited before the engine made it, from its look: an edit
    // begun on the shape made then is served as the look has it, placed at the shape's box
    SdXImpressDocument* pXImpressDocument = createDoc("dummy.odp");
    SdPage* pSlide = pXImpressDocument->GetDoc()->GetSdPage(0, PageKind::Standard);
    sd::ViewShell* pViewShell = pXImpressDocument->GetDocShell()->GetViewShell();

    for (const char* pShape : { "BasicShapes.rectangle", "BasicShapes.ellipse" })
    {
        tools::JsonWriter aLookWriter;
        pXImpressDocument->getCommandValues(
            aLookWriter, KitParsedCommand::parse(".uno:ShapeGhost?Shape=" + std::string(pShape)));
        const OString aLookJson = aLookWriter.finishAndGetAsOString();
        const auto oLook
            = tools::JsonPath::parse(aLookJson);
        CPPUNIT_ASSERT(oLook);
        const auto oLookEdit = oLook->at("/commandValues/objects/1");
        CPPUNIT_ASSERT(oLookEdit);
        CPPUNIT_ASSERT_EQUAL("texteditoverlay"_ostr,
                             oLookEdit->getString("kind").value_or(OString()));

        // the shape is made as large as the look, and its edit begun as typing begins it
        const sal_Int32 nX = 1000;
        const sal_Int32 nY = 1500;
        cpo::uno::Sequence<css::beans::PropertyValue> aArgs(comphelper::InitPropertySequence({
            { u"X"_ustr, cpo::uno::Any(nX) },
            { u"Y"_ustr, cpo::uno::Any(nY) },
            { u"Width"_ustr,
              cpo::uno::Any(sal_Int32(oLook->getInt("/commandValues/width").value_or(0))) },
            { u"Height"_ustr,
              cpo::uno::Any(sal_Int32(oLook->getInt("/commandValues/height").value_or(0))) },
        }));
        dispatchCommand(mxComponent, ".uno:" + OUString::createFromAscii(pShape), aArgs);
        SdrObject* pMade = pSlide->GetObj(pSlide->GetObjCount() - 1);
        CPPUNIT_ASSERT(pViewShell->GetView()->SdrBeginTextEdit(pMade));

        const OString aJson = vectorPrimitivesOf(pXImpressDocument, pSlide);
        const auto oServed
            = tools::JsonPath::parse(aJson);
        CPPUNIT_ASSERT(oServed);
        const auto oServedEdit = findEntryOfKind(*oServed, "texteditoverlay");
        CPPUNIT_ASSERT(oServedEdit);
        pViewShell->GetView()->SdrEndTextEdit();

        // the empty text starts where the look has it in the box, in the same font
        const auto oLookPortion = firstPortionUnder(*oLookEdit);
        const auto oServedPortion = firstPortionUnder(*oServedEdit);
        CPPUNIT_ASSERT(oLookPortion);
        CPPUNIT_ASSERT(oServedPortion);
        for (const char* pKey : { "familyname", "fontcolor", "fontId", "align" })
            CPPUNIT_ASSERT_EQUAL(oServedPortion->getString(pKey).value_or(OString()),
                                 oLookPortion->getString(pKey).value_or(OString()));
        for (const char* pKey : { "fontSize", "lineHeight", "lineWidth" })
            CPPUNIT_ASSERT_DOUBLES_EQUAL(oServedPortion->getDouble(pKey).value_or(0),
                                         oLookPortion->getDouble(pKey).value_or(-1), 1.0);
        const sal_Int64 nLookX = oLook->getInt("/commandValues/x").value_or(0);
        const sal_Int64 nLookY = oLook->getInt("/commandValues/y").value_or(0);
        CPPUNIT_ASSERT_DOUBLES_EQUAL(oServedPortion->getDouble("/matrix/4").value_or(0) - nX,
                                     oLookPortion->getDouble("/matrix/4").value_or(-1) - nLookX,
                                     1.0);
        // the box travels in whole twips and the shape is made in 1/100 mm, so its middle, where
        // the text stands, can move by a part of a twip
        CPPUNIT_ASSERT_DOUBLES_EQUAL(oServedPortion->getDouble("/matrix/5").value_or(0) - nY,
                                     oLookPortion->getDouble("/matrix/5").value_or(-1) - nLookY,
                                     2.0);
    }
}

CPPUNIT_TEST_FIXTURE(SdTiledRenderingTest, testClickOnSlideAfterTextSlotInTextEdit)
{
    // A text slot that arrives while the text tool is on comes from Ctrl+Enter to the next text,
    // from Enter on the selected text or from the insert text button. A click on an empty part
    // of the slide after any of them ends the edit and makes no new text.
    SdXImpressDocument* pXImpressDocument = createDoc("dummy.odp");
    // The third slide has a title and an outline, and is empty below the outline.
    pXImpressDocument->setPart(2);
    sd::ViewShell* pViewShell = pXImpressDocument->GetDocShell()->GetViewShell();
    SdPage* pSlide = pViewShell->GetActualPage();
    SdrView* pView = pViewShell->GetView();
    const size_t nObjectCount = pSlide->GetObjCount();
    CPPUNIT_ASSERT_EQUAL(size_t(2), nObjectCount);
    SdrObject* pTitle = pSlide->GetObj(0);
    SdrObject* pOutline = pSlide->GetObj(1);
    CPPUNIT_ASSERT_EQUAL(SdrObjKind::TitleText, pTitle->GetObjIdentifier());
    CPPUNIT_ASSERT_EQUAL(SdrObjKind::OutlineText, pOutline->GetObjIdentifier());

    const auto mouseAt = [&](const Point& rPoint, int nClicks) {
        const int nX = o3tl::toTwips(rPoint.X(), o3tl::Length::mm100);
        const int nY = o3tl::toTwips(rPoint.Y(), o3tl::Length::mm100);
        pXImpressDocument->postMouseEvent(COKitMouseEventType::BUTTONDOWN, nX, nY, nClicks,
                                          MOUSE_LEFT, 0);
        pXImpressDocument->postMouseEvent(COKitMouseEventType::BUTTONUP, nX, nY, nClicks,
                                          MOUSE_LEFT, 0);
        Scheduler::ProcessEventsToIdle();
    };
    const auto pressKey = [&](int nKeyCode) {
        pXImpressDocument->postKeyEvent(COKitKeyEventType::DOWN, 0, nKeyCode);
        pXImpressDocument->postKeyEvent(COKitKeyEventType::UP, 0, nKeyCode);
        Scheduler::ProcessEventsToIdle();
    };
    const auto editedObject = [&]() -> SdrObject* { return pView->GetTextEditObject(); };
    const auto editTitle = [&]() {
        mouseAt(pTitle->GetCurrentBoundRect().Center(), 2);
        CPPUNIT_ASSERT(pView->IsTextEdit());
        CPPUNIT_ASSERT_EQUAL(pTitle, editedObject());
    };
    // The outline ends at 17.1 cm and the slide is 21 cm high.
    const auto clickEmptySlide = [&]() {
        mouseAt(Point(14000, 19500), 1);
        CPPUNIT_ASSERT(!pView->IsTextEdit());
        CPPUNIT_ASSERT_EQUAL(nObjectCount, pSlide->GetObjCount());
        // A second click makes no text either.
        mouseAt(Point(10000, 19500), 1);
        CPPUNIT_ASSERT(!pView->IsTextEdit());
        CPPUNIT_ASSERT_EQUAL(nObjectCount, pSlide->GetObjCount());
    };

    // Ctrl+Enter goes to the next text.
    editTitle();
    pressKey(KEY_MOD1 | KEY_RETURN);
    CPPUNIT_ASSERT_EQUAL(pOutline, editedObject());
    clickEmptySlide();

    // Escape leaves the title selected, and Enter edits it again.
    editTitle();
    pressKey(KEY_ESCAPE);
    CPPUNIT_ASSERT(!pView->IsTextEdit());
    pressKey(KEY_RETURN);
    CPPUNIT_ASSERT_EQUAL(pTitle, editedObject());
    pressKey(KEY_ESCAPE);
    clickEmptySlide();

    // The insert text button, pressed while a text is edited, changes nothing in view.
    editTitle();
    dispatchCommand(mxComponent, u".uno:Text"_ustr,
                    comphelper::InitPropertySequence({ { u"CreateDirectly"_ustr,
                                                         cpo::uno::Any(true) } }));
    CPPUNIT_ASSERT_EQUAL(pTitle, editedObject());
    clickEmptySlide();
}

CPPUNIT_TEST_FIXTURE(SdTiledRenderingTest, testReservedObjectIds)
{
    // a client creates shapes under ids reserved for its view, which no other object takes
    SdXImpressDocument* pXImpressDocument = createDoc("dummy.odp");
    SdPage* pSlide = pXImpressDocument->GetDoc()->GetSdPage(0, PageKind::Standard);

    tools::JsonWriter aWriter;
    pXImpressDocument->getCommandValues(aWriter,
                                        KitParsedCommand::parse(".uno:ReserveObjectIds?Count=16"));
    std::stringstream aStream((std::string(aWriter.finishAndGetAsOString())));
    boost::property_tree::ptree aTree;
    boost::property_tree::read_json(aStream, aTree);
    const sal_uInt64 nFirst = aTree.get<sal_uInt64>("commandValues.first");
    CPPUNIT_ASSERT_EQUAL(16, aTree.get<int>("commandValues.count"));

    const auto shapeWithId = [&](sal_uInt32 nId) {
        cpo::uno::Sequence<css::beans::PropertyValue> aArgs(comphelper::InitPropertySequence({
            { u"X"_ustr, cpo::uno::Any(sal_Int32(1000)) },
            { u"Y"_ustr, cpo::uno::Any(sal_Int32(1500)) },
            { u"Width"_ustr, cpo::uno::Any(sal_Int32(4000)) },
            { u"Height"_ustr, cpo::uno::Any(sal_Int32(3000)) },
            { u"Id"_ustr, cpo::uno::Any(nId) },
        }));
        dispatchCommand(mxComponent, u".uno:BasicShapes.rectangle"_ustr, aArgs);
        return pSlide->GetObj(pSlide->GetObjCount() - 1)->GetUniqueID();
    };
    const auto reserved = [&](sal_uInt64 nId) { return nId >= nFirst && nId < nFirst + 16; };

    // a reserved id given is the id the shape gets
    CPPUNIT_ASSERT_EQUAL(nFirst + 3, shapeWithId(nFirst + 3));
    // an id is given once; given again, the shape takes an id of its own, outside the reserve
    CPPUNIT_ASSERT(!reserved(shapeWithId(nFirst + 3)));
    // an id never reserved is not taken either
    CPPUNIT_ASSERT(shapeWithId(1) != 1);
    CPPUNIT_ASSERT(!reserved(pSlide->GetObj(pSlide->GetObjCount() - 1)->GetUniqueID()));

    // a client may hold a second, larger set as its reserve, which lies after the first
    tools::JsonWriter aSecondWriter;
    pXImpressDocument->getCommandValues(aSecondWriter,
                                        KitParsedCommand::parse(".uno:ReserveObjectIds?Count=500"));
    std::stringstream aSecondStream((std::string(aSecondWriter.finishAndGetAsOString())));
    boost::property_tree::ptree aSecondTree;
    boost::property_tree::read_json(aSecondStream, aSecondTree);
    CPPUNIT_ASSERT_EQUAL(500, aSecondTree.get<int>("commandValues.count"));
    const sal_uInt64 nSecondFirst = aSecondTree.get<sal_uInt64>("commandValues.first");
    CPPUNIT_ASSERT(nSecondFirst >= nFirst + 16);
    CPPUNIT_ASSERT_EQUAL(nSecondFirst + 499, shapeWithId(nSecondFirst + 499));
}

CPPUNIT_TEST_FIXTURE(SdTiledRenderingTest, testShapeStyleKey)
{
    // a client keeps the looks of shapes as long as the key of the attributes stays the same
    SdXImpressDocument* pXImpressDocument = createDoc("dummy.odp");
    SdTestViewCallback aView;
    const auto styleKey = [&]() {
        tools::JsonWriter aWriter;
        pXImpressDocument->getCommandValues(aWriter, KitParsedCommand::parse(".uno:ShapeStyleKey"));
        std::stringstream aStream((std::string(aWriter.finishAndGetAsOString())));
        boost::property_tree::ptree aTree;
        boost::property_tree::read_json(aStream, aTree);
        return aTree.get<std::string>("commandValues.styleKey");
    };

    const std::string aKey = styleKey();
    CPPUNIT_ASSERT(!aKey.empty());
    // asked again with nothing changed, it is the same, though every new shape is another object
    CPPUNIT_ASSERT_EQUAL(aKey, styleKey());

    // new shapes take the fill colour of the default style, so the key changes with it
    SfxStyleSheet* pStyle = pXImpressDocument->GetDoc()->GetDefaultStyleSheet();
    CPPUNIT_ASSERT(pStyle);
    const std::unique_ptr<SfxPoolItem> pFillColor(pStyle->GetItemSet().Get(XATTR_FILLCOLOR).Clone());
    pStyle->GetItemSet().Put(XFillColorItem(OUString(), COL_LIGHTMAGENTA));
    pStyle->Broadcast(SfxHint(SfxHintId::DataChanged));
    const std::string aChangedKey = styleKey();
    CPPUNIT_ASSERT(aKey != aChangedKey);
    // the view is told the new key at once, without asking
    CPPUNIT_ASSERT(std::find(aView.m_aStateChanged.begin(), aView.m_aStateChanged.end(),
                             ".uno:ShapeStyleKey=" + aChangedKey)
                   != aView.m_aStateChanged.end());

    // a hint that changes nothing tells the view nothing
    aView.m_aStateChanged.clear();
    pStyle->Broadcast(SfxHint(SfxHintId::DataChanged));
    CPPUNIT_ASSERT(std::none_of(aView.m_aStateChanged.begin(), aView.m_aStateChanged.end(),
                                [](const std::string& rState)
                                { return rState.starts_with(".uno:ShapeStyleKey="); }));

    // the attributes as they were give the key they had
    pStyle->GetItemSet().Put(*pFillColor);
    pStyle->Broadcast(SfxHint(SfxHintId::DataChanged));
    CPPUNIT_ASSERT_EQUAL(aKey, styleKey());
}

CPPUNIT_TEST_FIXTURE(SdTiledRenderingTest, testMovePreviewShape)
{
    SdXImpressDocument* pXImpressDocument = createDoc("dummy.odp");
    SdTestViewCallback aView;
    dispatchCommand(mxComponent, u".uno:InsertCanvasSlide"_ustr, {});
    cpo::uno::Sequence<css::beans::PropertyValue> aArgs(comphelper::InitPropertySequence({
        { u"Part"_ustr, cpo::uno::Any(sal_Int32(1)) },
    }));
    dispatchCommand(mxComponent, u".uno:EnterPreviewEdit"_ustr, aArgs);

    SdDrawDocument* pDocument = pXImpressDocument->GetDoc();
    SdPage* pSlide = pDocument->GetSdPage(1, PageKind::Standard);
    SdrObject* pTitle = pSlide->GetObj(0);
    sd::DrawViewShell* pDrawViewShell
        = static_cast<sd::DrawViewShell*>(pXImpressDocument->GetDocShell()->GetViewShell());
    pDrawViewShell->GetPreviewEditMode()->SetSelectedShape(pTitle);

    cpo::uno::Sequence<css::beans::PropertyValue> aMoveArgs(comphelper::InitPropertySequence({
        { u"X"_ustr, cpo::uno::Any(sal_Int32(1000)) },
        { u"Y"_ustr, cpo::uno::Any(sal_Int32(2000)) },
        { u"Width"_ustr, cpo::uno::Any(sal_Int32(5000)) },
        { u"Height"_ustr, cpo::uno::Any(sal_Int32(2500)) },
    }));
    dispatchCommand(mxComponent, u".uno:MovePreviewShape"_ustr, aMoveArgs);

    const ::tools::Rectangle aRectangle = pTitle->GetLogicRect();
    CPPUNIT_ASSERT_EQUAL(o3tl::convert(1000, o3tl::Length::twip, o3tl::Length::mm100),
                         static_cast<sal_Int64>(aRectangle.Left()));
    CPPUNIT_ASSERT_EQUAL(o3tl::convert(5000, o3tl::Length::twip, o3tl::Length::mm100),
                         static_cast<sal_Int64>(aRectangle.GetWidth()));
    // The move refreshed the virtual selection marquee.
    boost::property_tree::ptree aState
        = aView.m_aStateChanges[".uno:PreviewShapeSelection"].get_child("state");
    CPPUNIT_ASSERT_EQUAL(false, aState.get<bool>("empty"));
    // The shape never left the slide.
    CPPUNIT_ASSERT_EQUAL(static_cast<SdrPage*>(pSlide), pTitle->getSdrPageFromSdrObject());
}

CPPUNIT_TEST_FIXTURE(SdTiledRenderingTest, testMovePreviewShapeOut)
{
    SdXImpressDocument* pXImpressDocument = createDoc("dummy.odp");
    SdTestViewCallback aView;
    dispatchCommand(mxComponent, u".uno:InsertCanvasSlide"_ustr, {});
    cpo::uno::Sequence<css::beans::PropertyValue> aArgs(comphelper::InitPropertySequence({
        { u"Part"_ustr, cpo::uno::Any(sal_Int32(1)) },
    }));
    dispatchCommand(mxComponent, u".uno:EnterPreviewEdit"_ustr, aArgs);

    SdDrawDocument* pDocument = pXImpressDocument->GetDoc();
    SdPage* pCanvasPage = pDocument->GetSdPage(0, PageKind::Standard);
    SdPage* pSlide = pDocument->GetSdPage(1, PageKind::Standard);
    SdrObject* pTitle = pSlide->GetObj(0);
    sd::DrawViewShell* pDrawViewShell
        = static_cast<sd::DrawViewShell*>(pXImpressDocument->GetDocShell()->GetViewShell());
    pDrawViewShell->GetPreviewEditMode()->SetSelectedShape(pTitle);
    const size_t nCanvasCount = pCanvasPage->GetObjCount();

    cpo::uno::Sequence<css::beans::PropertyValue> aOutArgs(comphelper::InitPropertySequence({
        { u"X"_ustr, cpo::uno::Any(sal_Int32(50000)) },
        { u"Y"_ustr, cpo::uno::Any(sal_Int32(60000)) },
        { u"Width"_ustr, cpo::uno::Any(sal_Int32(8000)) },
        { u"Height"_ustr, cpo::uno::Any(sal_Int32(4000)) },
    }));
    dispatchCommand(mxComponent, u".uno:MovePreviewShapeOut"_ustr, aOutArgs);

    CPPUNIT_ASSERT_EQUAL(nCanvasCount + 1, pCanvasPage->GetObjCount());
    CPPUNIT_ASSERT_EQUAL(static_cast<SdrPage*>(pCanvasPage), pTitle->getSdrPageFromSdrObject());
    // The shape left the slide, so the virtual selection is empty; the mode stays entered.
    boost::property_tree::ptree aState
        = aView.m_aStateChanges[".uno:PreviewShapeSelection"].get_child("state");
    CPPUNIT_ASSERT_EQUAL(true, aState.get<bool>("empty"));
    CPPUNIT_ASSERT(pDrawViewShell->IsInPreviewEditMode());
    // One undo step brings it back.
    dispatchCommand(mxComponent, u".uno:Undo"_ustr, {});
    CPPUNIT_ASSERT_EQUAL(static_cast<SdrPage*>(pSlide), pTitle->getSdrPageFromSdrObject());
}

CPPUNIT_TEST_FIXTURE(SdTiledRenderingTest, testDragShapeIntoPreview)
{
    SdXImpressDocument* pXImpressDocument = createDoc("dummy.odp");
    dispatchCommand(mxComponent, u".uno:InsertCanvasSlide"_ustr, {});
    SdDrawDocument* pDocument = pXImpressDocument->GetDoc();
    SdPage* pCanvasPage = pDocument->GetSdPage(0, PageKind::Standard);
    SdPage* pSlide = pDocument->GetSdPage(1, PageKind::Standard);
    SdrPageObj* pPreview = pDocument->GetCanvasPreviewForPart(1);
    CPPUNIT_ASSERT(pPreview);
    const ::tools::Rectangle aPreviewRectangle = pPreview->GetSnapRect();

    // A rectangle on the canvas page, clear of the preview, sized like a slide shape.
    const ::tools::Rectangle aShapeRectangle(
        Point(aPreviewRectangle.Left(), aPreviewRectangle.Bottom() + 5000), Size(3000, 2000));
    rtl::Reference<SdrRectObj> pShape = new SdrRectObj(*pDocument, aShapeRectangle);
    pCanvasPage->InsertObject(pShape.get());
    const size_t nSlideCount = pSlide->GetObjCount();
    SfxUndoManager* pUndoManager = pDocument->GetDocSh()->GetUndoManager();
    const size_t nUndoCount = pUndoManager->GetUndoActionCount();

    cpo::uno::Sequence<css::beans::PropertyValue> aArgs(comphelper::InitPropertySequence({
        { u"Part"_ustr, cpo::uno::Any(sal_Int32(1)) },
    }));
    dispatchCommand(mxComponent, u".uno:EnterPreviewEdit"_ustr, aArgs);

    auto toTwips = [](::tools::Long nValue) {
        return static_cast<int>(o3tl::toTwips(nValue, o3tl::Length::mm100));
    };
    const Point aFrom = aShapeRectangle.Center();
    const Point aTo = aPreviewRectangle.Center();

    // Click to mark, then press, drag past the threshold, and drop on the preview center.
    pXImpressDocument->postMouseEvent(COKitMouseEventType::BUTTONDOWN, toTwips(aFrom.X()),
                                      toTwips(aFrom.Y()), 1, MOUSE_LEFT, 0);
    pXImpressDocument->postMouseEvent(COKitMouseEventType::BUTTONUP, toTwips(aFrom.X()),
                                      toTwips(aFrom.Y()), 1, MOUSE_LEFT, 0);
    pXImpressDocument->postMouseEvent(COKitMouseEventType::BUTTONDOWN, toTwips(aFrom.X()),
                                      toTwips(aFrom.Y()), 1, MOUSE_LEFT, 0);
    pXImpressDocument->postMouseEvent(COKitMouseEventType::MOVE, toTwips(aFrom.X()) + 200,
                                      toTwips(aFrom.Y()) + 200, 1, MOUSE_LEFT, 0);
    pXImpressDocument->postMouseEvent(COKitMouseEventType::MOVE, toTwips(aTo.X()),
                                      toTwips(aTo.Y()), 1, MOUSE_LEFT, 0);
    pXImpressDocument->postMouseEvent(COKitMouseEventType::BUTTONUP, toTwips(aTo.X()),
                                      toTwips(aTo.Y()), 1, MOUSE_LEFT, 0);
    Scheduler::ProcessEventsToIdle();

    // The shape moved onto the slide, scaled up by the preview factor, in one undo step.
    CPPUNIT_ASSERT_EQUAL(nSlideCount + 1, pSlide->GetObjCount());
    CPPUNIT_ASSERT_EQUAL(static_cast<SdrPage*>(pSlide),
                         static_cast<SdrObject*>(pShape.get())->getSdrPageFromSdrObject());
    CPPUNIT_ASSERT(pShape->GetLogicRect().GetWidth() > aShapeRectangle.GetWidth());
    CPPUNIT_ASSERT_EQUAL(nUndoCount + 1, pUndoManager->GetUndoActionCount());
}

CPPUNIT_TEST_FIXTURE(SdTiledRenderingTest, testDragCanvasShapeNotifiesPreviewRects)
{
    SdXImpressDocument* pXImpressDocument = createDoc("dummy.odp");
    dispatchCommand(mxComponent, u".uno:InsertCanvasSlide"_ustr, {});
    SdDrawDocument* pDocument = pXImpressDocument->GetDoc();
    SdPage* pCanvasPage = pDocument->GetSdPage(0, PageKind::Standard);
    SdrPageObj* pPreview = pDocument->GetCanvasPreviewForPart(1);
    CPPUNIT_ASSERT(pPreview);
    const ::tools::Rectangle aPreviewRectangle = pPreview->GetSnapRect();

    // An ordinary rectangle on the canvas page, clear of the preview.
    const ::tools::Rectangle aShapeRectangle(
        Point(aPreviewRectangle.Left(), aPreviewRectangle.Bottom() + 5000), Size(3000, 2000));
    rtl::Reference<SdrRectObj> pShape = new SdrRectObj(*pDocument, aShapeRectangle);
    pCanvasPage->InsertObject(pShape.get());

    SdTestViewCallback aView;
    aView.m_aStateChanges.clear();

    auto toTwips = [](::tools::Long nValue) {
        return static_cast<int>(o3tl::toTwips(nValue, o3tl::Length::mm100));
    };
    const Point aFrom = aShapeRectangle.Center();
    // A plain move that stays on the canvas page and lands clear of the preview.
    const Point aTo(aFrom.X() + 6000, aFrom.Y());

    // Click to mark, then press, drag past the threshold, and drop away from the preview.
    pXImpressDocument->postMouseEvent(COKitMouseEventType::BUTTONDOWN, toTwips(aFrom.X()),
                                      toTwips(aFrom.Y()), 1, MOUSE_LEFT, 0);
    pXImpressDocument->postMouseEvent(COKitMouseEventType::BUTTONUP, toTwips(aFrom.X()),
                                      toTwips(aFrom.Y()), 1, MOUSE_LEFT, 0);
    pXImpressDocument->postMouseEvent(COKitMouseEventType::BUTTONDOWN, toTwips(aFrom.X()),
                                      toTwips(aFrom.Y()), 1, MOUSE_LEFT, 0);
    pXImpressDocument->postMouseEvent(COKitMouseEventType::MOVE, toTwips(aFrom.X()) + 200,
                                      toTwips(aFrom.Y()), 1, MOUSE_LEFT, 0);
    pXImpressDocument->postMouseEvent(COKitMouseEventType::MOVE, toTwips(aTo.X()),
                                      toTwips(aTo.Y()), 1, MOUSE_LEFT, 0);
    pXImpressDocument->postMouseEvent(COKitMouseEventType::BUTTONUP, toTwips(aTo.X()),
                                      toTwips(aTo.Y()), 1, MOUSE_LEFT, 0);
    Scheduler::ProcessEventsToIdle();

    // The shape stayed on the canvas page, moved by an ordinary drag.
    CPPUNIT_ASSERT_EQUAL(static_cast<SdrPage*>(pCanvasPage),
                         static_cast<SdrObject*>(pShape.get())->getSdrPageFromSdrObject());
    CPPUNIT_ASSERT(pShape->GetLogicRect().Center().X() > aShapeRectangle.Center().X());

    // The drag commit on the canvas page re-broadcasts the preview rectangles.
    auto it = aView.m_aStateChanges.find(".uno:CanvasPreviewRects");
    CPPUNIT_ASSERT(it != aView.m_aStateChanges.end());
}

CPPUNIT_TEST_FIXTURE(SdTiledRenderingTest, testCanvasSlideUndoStepsAreSeparate)
{
    SdXImpressDocument* pXImpressDocument = createDoc("dummy.odp");
    SdDrawDocument* pDocument = pXImpressDocument->GetDoc();
    sd::UndoManager* pUndoManager = pDocument->GetUndoManager();
    CPPUNIT_ASSERT_EQUAL(size_t(0), pUndoManager->GetUndoActionCount());

    // Adding the overview page is one undo step.
    dispatchCommand(mxComponent, u".uno:InsertCanvasSlide"_ustr, {});
    Scheduler::ProcessEventsToIdle();
    CPPUNIT_ASSERT(pDocument->HasCanvasPage());
    CPPUNIT_ASSERT_EQUAL(size_t(1), pUndoManager->GetUndoActionCount());

    // An edit made through a preview afterwards is an undo step of its own. Undoing it leaves the
    // overview page and the undo step that added it.
    cpo::uno::Sequence<css::beans::PropertyValue> aArgs(comphelper::InitPropertySequence({
        { u"ShapeType"_ustr, cpo::uno::Any(u"rectangle"_ustr) },
        { u"Part"_ustr, cpo::uno::Any(sal_Int32(1)) },
        { u"X"_ustr, cpo::uno::Any(sal_Int32(2000)) },
        { u"Y"_ustr, cpo::uno::Any(sal_Int32(1500)) },
        { u"Width"_ustr, cpo::uno::Any(sal_Int32(4000)) },
        { u"Height"_ustr, cpo::uno::Any(sal_Int32(3000)) },
    }));
    SdPage* pSlide = pDocument->GetSdPage(1, PageKind::Standard);
    const size_t nObjectCount = pSlide->GetObjCount();
    dispatchCommand(mxComponent, u".uno:InsertShapeIntoSlide"_ustr, aArgs);
    Scheduler::ProcessEventsToIdle();
    CPPUNIT_ASSERT_EQUAL(nObjectCount + 1, pSlide->GetObjCount());
    CPPUNIT_ASSERT_EQUAL(size_t(2), pUndoManager->GetUndoActionCount());

    dispatchCommand(mxComponent, u".uno:Undo"_ustr, {});
    Scheduler::ProcessEventsToIdle();
    CPPUNIT_ASSERT_EQUAL(nObjectCount, pSlide->GetObjCount());
    CPPUNIT_ASSERT(pDocument->HasCanvasPage());
    CPPUNIT_ASSERT_EQUAL(size_t(1), pUndoManager->GetUndoActionCount());
}

namespace
{
/// The view shell of the kit view that is current. Activating a view connects it to the
/// document shell.
sd::ViewShell* currentViewShell(SdXImpressDocument& rDocument)
{
    sd::ViewShell* pViewShell = rDocument.GetDocShell()->GetViewShell();
    CPPUNIT_ASSERT(pViewShell);
    return pViewShell;
}

/// Records the parts a view is told have changed, each with the mode of its page list.
class PartChangeRecorder : public CoKitCallbackInterface
{
public:
    std::vector<std::pair<OString, int>> maChanged;

    void viewCallback(COKitCallbackType, const OString&) override {}
    void viewCallbackWithViewId(COKitCallbackType, const OString&, int) override {}
    void viewInvalidateTilesCallback(const tools::Rectangle*, int, int) override {}
    void viewUpdatedCallback(COKitCallbackType) override {}
    void viewUpdatedCallbackPerViewId(COKitCallbackType, int, int) override {}
    void viewVectorPartChanged(const OString& rPartId, int nMode) override
    {
        maChanged.emplace_back(rPartId, nMode);
    }
    void viewAddPendingInvalidateTiles() override {}
    void dumpState(OStringBuffer&) override {}
};
}

// Two views can edit at once, each in an object of its own on the same slide. The slide then
// carries an entry for each running edit, named by the view that runs it, and each entry
// carries what that view typed.
CPPUNIT_TEST_FIXTURE(SdTiledRenderingTest, testTwoViewsEditingCarryTheirOwnEntries)
{
    SdXImpressDocument* pXImpressDocument = createDoc("2slides.odp");
    const int nView1 = KitHelper::getCurrentView();
    SdTestViewCallback aView1;
    sd::ViewShell* pViewShell1 = currentViewShell(*pXImpressDocument);
    SdPage* pSlide = pViewShell1->GetActualPage();
    SdrObject* pTitle = pSlide->GetObj(0);
    SdrObject* pSubtitle = pSlide->GetObj(1);

    KitHelper::createView();
    pXImpressDocument->initializeForTiledRendering({});
    const int nView2 = KitHelper::getCurrentView();
    SdTestViewCallback aView2;
    sd::ViewShell* pViewShell2 = currentViewShell(*pXImpressDocument);
    CPPUNIT_ASSERT(pViewShell1 != pViewShell2);

    KitHelper::setView(nView1);
    CPPUNIT_ASSERT(pViewShell1->GetView()->SdrBeginTextEdit(pTitle));
    pViewShell1->GetView()->GetTextEditOutlinerView()->GetEditView().InsertText(u"One"_ustr);

    KitHelper::setView(nView2);
    CPPUNIT_ASSERT(pViewShell2->GetView()->SdrBeginTextEdit(pSubtitle));
    pViewShell2->GetView()->GetTextEditOutlinerView()->GetEditView().InsertText(u"Two"_ustr);

    const OString aJson = vectorPrimitivesOf(pXImpressDocument, pSlide);
    const auto oJson = tools::JsonPath::parse(aJson);
    CPPUNIT_ASSERT(oJson.has_value());

    const std::vector<tools::JsonPath> aEntries = entriesOfKind(*oJson, "texteditoverlay");
    CPPUNIT_ASSERT_EQUAL(size_t(2), aEntries.size());
    for (const tools::JsonPath& rEntry : aEntries)
    {
        const sal_Int64 nViewId = rEntry.getInt("viewId").value_or(-1);
        CPPUNIT_ASSERT(nViewId == nView1 || nViewId == nView2);
        CPPUNIT_ASSERT_EQUAL(sal_Int64(-2 - nViewId), rEntry.getInt("id").value_or(0));
        const SdrObject* pEdited = nViewId == nView1 ? pTitle : pSubtitle;
        CPPUNIT_ASSERT_EQUAL(sal_Int64(pEdited->GetUniqueID()),
                             rEntry.getInt("parent").value_or(-1));
        CPPUNIT_ASSERT(
            findTextPortionUnder(rEntry, nViewId == nView1 ? "One"_ostr : "Two"_ostr).has_value());
        CPPUNIT_ASSERT(
            !findTextPortionUnder(rEntry, nViewId == nView1 ? "Two"_ostr : "One"_ostr).has_value());
    }

    pViewShell2->GetView()->SdrEndTextEdit();
    KitHelper::setView(nView1);
    pViewShell1->GetView()->SdrEndTextEdit();
}

// A keystroke in a running edit tells every view of the document that the slide changed, as
// soon as it lands. The model follows later, after a pause in the typing, which is too slow
// for a reader that draws the text from the model.
CPPUNIT_TEST_FIXTURE(SdTiledRenderingTest, testKeystrokeTellsEveryViewThePartChanged)
{
    SdXImpressDocument* pXImpressDocument = createDoc("dummy.odp");
    const int nView1 = KitHelper::getCurrentView();
    SfxViewShell* pShell1 = SfxViewShell::Current();
    sd::ViewShell* pViewShell1 = currentViewShell(*pXImpressDocument);
    SdPage* pSlide = pViewShell1->GetActualPage();
    SdrObject* pObject = pSlide->GetObj(0);

    KitHelper::createView();
    pXImpressDocument->initializeForTiledRendering({});
    SfxViewShell* pShell2 = SfxViewShell::Current();
    CPPUNIT_ASSERT(pShell1 != pShell2);

    PartChangeRecorder aRecorder1;
    PartChangeRecorder aRecorder2;
    pShell1->setCOKitViewCallback(&aRecorder1);
    pShell2->setCOKitViewCallback(&aRecorder2);
    comphelper::ScopeGuard aUnsetCallbacks(
        [pShell1, pShell2]
        {
            pShell1->setCOKitViewCallback(nullptr);
            pShell2->setCOKitViewCallback(nullptr);
        });

    // The first pull is what marks the model as drawn from.
    vectorPrimitivesOf(pXImpressDocument, pSlide);

    KitHelper::setView(nView1);
    CPPUNIT_ASSERT(pViewShell1->GetView()->SdrBeginTextEdit(pObject));
    aRecorder1.maChanged.clear();
    aRecorder2.maChanged.clear();

    pViewShell1->GetView()->GetTextEditOutlinerView()->GetEditView().InsertText(u"x"_ustr);

    const std::pair<OString, int> aExpected(pSlide->GetGuid().getString(), 0);
    for (const PartChangeRecorder* pRecorder : { &aRecorder1, &aRecorder2 })
    {
        CPPUNIT_ASSERT_MESSAGE("a view was not told of the keystroke",
                               !pRecorder->maChanged.empty());
        for (const auto& rChanged : pRecorder->maChanged)
        {
            CPPUNIT_ASSERT_EQUAL(aExpected.first, rChanged.first);
            CPPUNIT_ASSERT_EQUAL(aExpected.second, rChanged.second);
        }
    }

    pViewShell1->GetView()->SdrEndTextEdit();
}

CPPUNIT_TEST_FIXTURE(SdTiledRenderingTest, testEffects3DOpenAsDialog)
{
    // the online client shows dialogs but no docking windows, so the 3D effects come as a dialog
    // there, and the view reaches its controls as on the desktop
    SdXImpressDocument* pXImpressDocument = createDoc("dummy.odp");
    SdTestViewCallback aView;
    sd::ViewShell* pViewShell = pXImpressDocument->GetDocShell()->GetViewShell();
    SfxViewFrame* pFrame = pViewShell->GetViewFrame();
    const sal_uInt16 nId = Svx3DChildWindow::GetChildWindowId();

    dispatchCommand(mxComponent, u".uno:Window3D"_ustr, {});
    SfxChildWindow* pChildWindow = pFrame->GetChildWindow(nId);
    CPPUNIT_ASSERT(pChildWindow);
    CPPUNIT_ASSERT(pChildWindow->GetController());
    CPPUNIT_ASSERT(!pChildWindow->GetWindow());
    CPPUNIT_ASSERT(Svx3DChildWindow::GetEffects(pChildWindow));

    // its page buttons are toggle buttons that act on a click: the light page shows its preview
    const auto itWindowId = aView.m_aJSDialogWindowIds.find("Dialog3DEffects");
    CPPUNIT_ASSERT(itWindowId != aView.m_aJSDialogWindowIds.end());
    aView.m_aJSDialogActions.clear();
    StringMap aToggle{ { u"type"_ustr, u"pushbutton"_ustr }, { u"cmd"_ustr, u"toggle"_ustr } };
    CPPUNIT_ASSERT(jsdialog::ExecuteAction(OUString::fromUtf8(itWindowId->second), u"light"_ustr,
                                           aToggle));
    Scheduler::ProcessEventsToIdle();
    const std::pair<std::string, std::string> aPreviewShown("lightpreviewgrid", "show");
    CPPUNIT_ASSERT(std::find(aView.m_aJSDialogActions.begin(), aView.m_aJSDialogActions.end(),
                             aPreviewShown)
                   != aView.m_aJSDialogActions.end());

    // both previews carry their scene in 3D along with their picture, for a client to draw
    std::set<std::string> aWithTheirScene;
    std::function<void(const boost::property_tree::ptree&)> findPreviews
        = [&](const boost::property_tree::ptree& rNode) {
              const std::string aId = rNode.get<std::string>("id", "");
              const auto itScene = rNode.find("scenePrimitive");
              if (itScene != rNode.not_found()
                  && itScene->second.get<std::string>("type", "") == "drawinglayer:30"
                  && itScene->second.get_child_optional("scene3D")
                  && !itScene->second.get_child("primitives3D").empty())
                  aWithTheirScene.insert(aId);
              // the light preview says what a drag in it starts from
              const auto itState = rNode.find("lightControl");
              if (itState != rNode.not_found() && !itState->second.get_child("lights").empty())
                  aWithTheirScene.insert(aId + " drag");
              for (const auto& rChild : rNode)
                  findPreviews(rChild.second);
          };
    for (const boost::property_tree::ptree& rMessage : aView.m_aJSDialogMessages)
        findPreviews(rMessage);
    CPPUNIT_ASSERT_EQUAL(size_t(1), aWithTheirScene.count("preview"));
    CPPUNIT_ASSERT_EQUAL(size_t(1), aWithTheirScene.count("lightpreview"));
    CPPUNIT_ASSERT_EQUAL(size_t(1), aWithTheirScene.count("lightpreview drag"));

    // the same command closes it again
    dispatchCommand(mxComponent, u".uno:Window3D"_ustr, {});
    CPPUNIT_ASSERT(!pFrame->GetChildWindow(nId));
}

CPPUNIT_PLUGIN_IMPLEMENT();

/* vim:set shiftwidth=4 softtabstop=4 expandtab: */
