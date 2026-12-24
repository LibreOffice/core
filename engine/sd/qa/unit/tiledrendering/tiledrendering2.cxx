/* -*- Mode: C++; tab-width: 4; indent-tabs-mode: nil; c-basic-offset: 4 -*- */
/*
 * This file is part of the Collabora Office project.
 *
 * This Source Code Form is subject to the terms of the Mozilla Public
 * License, v. 2.0. If a copy of the MPL was not distributed with this
 * file, You can obtain one at http://mozilla.org/MPL/2.0/.
 */

#include <config_pdfimport.h>
#include <algorithm>
#include <unotools/tempfile.hxx>
#include <sdtiledrenderingtest.hxx>

#include <sfx2/kit/componenthelpers.hxx>
#include <sfx2/kit/ParsedCommand.hxx>
#include <sfx2/kit/helper.hxx>
#include <sfx2/sidebar/Sidebar.hxx>
#include <svx/svxids.hrc>
#include <sfx2/viewfrm.hxx>
#include <sfx2/bindings.hxx>
#include <sfx2/dispatch.hxx>
#include <vcl/jsdialog/executor.hxx>
#include <vcl/scheduler.hxx>
#include <com/sun/star/accessibility/XAccessible.hpp>
#include <com/sun/star/accessibility/XAccessibleContext.hpp>
#include <com/sun/star/document/UpdateDocMode.hpp>
#include <com/sun/star/drawing/FillStyle.hpp>
#include <com/sun/star/drawing/XDrawPages.hpp>
#include <com/sun/star/drawing/XDrawPagesSupplier.hpp>
#include <com/sun/star/drawing/XMasterPageTarget.hpp>
#include <com/sun/star/drawing/XMasterPagesSupplier.hpp>
#include <comphelper/kit.hxx>
#include <comphelper/dispatchcommand.hxx>
#include <comphelper/propertyvalue.hxx>
#include <i18nlangtag/languagetag.hxx>
#include <comphelper/sequenceashashmap.hxx>
#include <editeng/editobj.hxx>
#include <editeng/outlobj.hxx>
#include <editeng/eeitem.hxx>
#include <editeng/flditem.hxx>
#include <editeng/editeng.hxx>
#include <editeng/outliner.hxx>
#include <editeng/fhgtitem.hxx>
#include <editeng/section.hxx>
#include <editeng/lspcitem.hxx>
#include <editeng/ulspitem.hxx>
#include <editeng/kernitem.hxx>
#include <editeng/lrspitem.hxx>
#include <osl/thread.hxx>
#include <rtl/strbuf.hxx>
#include <rtl/ustrbuf.hxx>
#include <svl/cryptosign.hxx>
#include <svl/style.hxx>
#include <svl/undo.hxx>
#include <drawinglayer/primitive2d/Tools.hxx>
#include <drawinglayer/processor2d/hittestprocessor2d.hxx>
#include <svx/sdr/contact/displayinfo.hxx>
#include <svx/sdr/contact/objectcontact.hxx>
#include <svx/sdr/contact/viewcontact.hxx>
#include <svx/sdr/contact/viewobjectcontact.hxx>
#include <svx/sdrhittesthelper.hxx>
#include <svx/sdrpagewindow.hxx>
#include <svx/svdhdl.hxx>
#include <svx/svdpagv.hxx>
#include <svx/unoapi.hxx>
#include <svx/svdograf.hxx>
#include <svx/svdorect.hxx>
#include <svx/svdoole2.hxx>
#include <sfx2/ipclient.hxx>
#include <com/sun/star/embed/EmbedVerbs.hpp>
#include <com/sun/star/embed/XEmbeddedObject.hpp>
#include <com/sun/star/sheet/XSpreadsheetDocument.hpp>
#include <com/sun/star/table/XCellRange.hpp>
#include <com/sun/star/table/XCell.hpp>
#include <com/sun/star/text/XText.hpp>
#include <com/sun/star/text/textfield/Type.hpp>
#include <comphelper/scopeguard.hxx>
#include <comphelper/string.hxx>
#include <cppuhelper/weakref.hxx>
#include <boost/property_tree/json_parser.hpp>
#include <sstream>
#include <com/sun/star/container/XIndexAccess.hpp>
#include <svx/sdtagitm.hxx>
#include <svx/sdtaitm.hxx>
#include <svx/svdoashp.hxx>
#include <svx/svdotable.hxx>
#include <svx/svdoutl.hxx>
#include <svx/svdotext.hxx>
#include <svx/xfillit0.hxx>
#include <svx/xflclit.hxx>
#include <sfx2/linkmgr.hxx>
#include <tools/date.hxx>
#include <tools/json_writer.hxx>

#include <vcl/BitmapReadAccess.hxx>
#include <vcl/event.hxx>
#include <vcl/keycodes.hxx>
#include <vcl/svapp.hxx>
#include <vcl/virdev.hxx>
#include <vcl/window.hxx>

#include <tools/UnitConversion.hxx>

#include <functional>
#include <set>

#include <CustomAnimationEffect.hxx>
#include <DrawDocShell.hxx>
#include <DrawViewShell.hxx>
#include <SlideSectionManager.hxx>
#include <View.hxx>
#include <ViewShell.hxx>
#include <ViewShellBase.hxx>
#include <Window.hxx>
#include <drawdoc.hxx>
#include <fupoor.hxx>
#include <sdpage.hxx>
#include <sdresid.hxx>
#include <strings.hrc>
#include <bitmaps.hlst>
#include <SlideLink.hxx>
#include <SlideLinkManager.hxx>
#include <unomodel.hxx>

using namespace css;
using namespace ::cpo;

CPPUNIT_TEST_FIXTURE(SdTiledRenderingTest, testSidebarSwitchDeck)
{
    // Given an impress document, with a visible sidebar (ModifyPage deck):
    createDoc("dummy.odp");
    SdTestViewCallback aView;
    sfx2::sidebar::Sidebar::Setup(u"");
    Scheduler::ProcessEventsToIdle();
    aView.m_aStateChanges.clear();

    // When switching to the MasterSlidesPanel deck:
    dispatchCommand(mxComponent, u".uno:MasterSlidesPanel"_ustr, {});

    // Then make sure notifications are sent for both the old and the new decks:
    auto it = aView.m_aStateChanges.find(".uno:ModifyPage");
    // Without the accompanying fix in place, this test would have failed, the notification for the
    // old deck was missing.
    CPPUNIT_ASSERT(it != aView.m_aStateChanges.end());
    boost::property_tree::ptree aTree = it->second;
    CPPUNIT_ASSERT(aTree.get_child_optional("state").has_value());
    CPPUNIT_ASSERT_EQUAL(std::string("false"), aTree.get_child("state").get_value<std::string>());
    it = aView.m_aStateChanges.find(".uno:MasterSlidesPanel");
    CPPUNIT_ASSERT(it != aView.m_aStateChanges.end());
}

CPPUNIT_TEST_FIXTURE(SdTiledRenderingTest, testSidebarLayoutsKeptOnViewSwitch)
{
    // Given an Impress document with the Layouts sidebar panel (ModifyPage deck) open in the first
    // of two views:
    SdXImpressDocument* pXImpressDocument = createDoc("dummy.odp");
    int nView1 = KitHelper::getCurrentView();
    SfxViewShell* pViewShell1 = SfxViewShell::Current();
    SdTestViewCallback aView1;
    sfx2::sidebar::Sidebar::Setup(u"");
    Scheduler::ProcessEventsToIdle();
    CPPUNIT_ASSERT(aView1.m_aJSDialogSelectCounts["layoutpanel_icons"] > 0);
    int nView2 = KitHelper::createView();
    pXImpressDocument->initializeForTiledRendering({});
    SdTestViewCallback aView2;
    Scheduler::ProcessEventsToIdle();
    aView1.m_aJSDialogSelectCounts.clear();

    // When the two views take turns, as they do while two users work at the same time. In the
    // running program each switch marks every state of the first view as dirty, so the first view
    // reads the unchanged vertical text state again. The test does that by hand:
    SfxBindings& rBindings1 = pViewShell1->GetViewFrame().GetBindings();
    for (int i = 0; i < 3; ++i)
    {
        KitHelper::setView(nView1);
        KitHelper::setView(nView2);
        rBindings1.Invalidate(SID_VERTICALTEXT_STATE);
        rBindings1.Update(SID_VERTICALTEXT_STATE);
        Scheduler::ProcessEventsToIdle();
    }

    // Then the panel of the first view keeps its content:
    // Without the accompanying fix in place, this test would have failed with:
    // - Expected: 0
    // - Actual  : 6
    // i.e. the panel was filled again and sent its selection on each switch, which the client
    // shows as a flicker.
    CPPUNIT_ASSERT_EQUAL(0, aView1.m_aJSDialogSelectCounts["layoutpanel_icons"]);
}

namespace
{
/// Describes each step of the primitive hit test of rShape at rPos, in the order the view takes
/// them, and the page and layer state the hit test depends on. rCachedRange is the object range
/// the view had before anything here rebuilt the primitives. The steps after the cached range
/// check rebuild the primitives, which can repair a stale range, so they only run with bRebuild.
std::string lcl_describeHitTest(sd::ViewShell& rViewShell, const SdrObject& rShape,
                                const Point& rPos, const basegfx::B2DRange& rCachedRange,
                                bool bRebuild)
{
    SdrView* pView = rViewShell.GetView();
    std::ostringstream aState;
    aState << "{current view " << (SfxViewShell::Current() == &rViewShell.GetViewShellBase());
    SdPage* pActualPage = rViewShell.GetActualPage();
    SdrPage* pShapePage = rShape.getSdrPageFromSdrObject();
    aState << ", actual page is the shape's page " << (pActualPage == pShapePage);
    if (pActualPage)
        aState << ", actual page number " << pActualPage->GetPageNum() << ", canvas page "
               << pActualPage->IsCanvasPage();
    aState << ", page count " << rShape.getSdrModelFromSdrObject().GetPageCount();
    auto pDrawViewShell = dynamic_cast<sd::DrawViewShell*>(&rViewShell);
    aState << ", preview edit mode " << (pDrawViewShell && pDrawViewShell->IsInPreviewEditMode());
    aState << ", shape visible " << rShape.IsVisible() << ", inserted " << rShape.IsInserted()
           << ", order " << rShape.GetOrdNum() << " of "
           << (pShapePage ? pShapePage->GetObjCount() : 0) << ", layer " << rShape.GetLayer().get()
           << ", bound rect " << rShape.GetCurrentBoundRect();
    aState << ", hit tolerance " << pView->getHitTolLog();
    SdrPageView* pPageView = pView->GetSdrPageView();
    if (!pPageView)
    {
        aState << ", no page view}";
        return aState.str();
    }
    aState << ", page view shows the shape's page " << (pPageView->GetPage() == pShapePage)
           << ", layer visible " << pPageView->GetVisibleLayers().IsSet(rShape.GetLayer())
           << ", layer locked " << pPageView->GetLockedLayers().IsSet(rShape.GetLayer())
           << ", page windows " << pPageView->PageWindowCount();
    if (!pPageView->PageWindowCount())
    {
        aState << "}";
        return aState.str();
    }
    sdr::contact::ObjectContact& rObjectContact = pPageView->GetPageWindow(0)->GetObjectContact();
    const drawinglayer::geometry::ViewInformation2D& rViewInformation
        = rObjectContact.getViewInformation2D();
    aState << ", redirector " << (rObjectContact.GetViewObjectContactRedirector() != nullptr)
           << ", viewport " << rViewInformation.getViewport()
           << ", visualized page is the shape's page "
           << (GetSdrPageFromXDrawPage(rViewInformation.getVisualizedPage()) == pShapePage);
    const basegfx::B2DPoint aPosition(rPos.X(), rPos.Y());
    const double fTolerance = pView->getHitTolLog();
    basegfx::B2DRange aGrownRange(rCachedRange);
    aGrownRange.grow(fTolerance);
    aState << ", cached range " << rCachedRange << ", cached range contains click "
           << aGrownRange.isInside(aPosition);
    const sdr::contact::ViewObjectContact& rViewObjectContact
        = rShape.GetViewContact().GetViewObjectContact(rObjectContact);
    const sdr::contact::DisplayInfo aDisplayInfo;
    if (pShapePage)
        aState << ", page check visibility "
               << pShapePage->checkVisibility(rViewObjectContact, aDisplayInfo, true);
    if (!bRebuild)
    {
        aState << "}";
        return aState.str();
    }
    const drawinglayer::primitive2d::Primitive2DContainer aSequence(
        rViewObjectContact.getPrimitive2DSequence(aDisplayInfo));
    aState << ", primitives " << aSequence.size() << " with range "
           << aSequence.getB2DRange(rViewInformation) << " of types";
    for (const auto& rPrimitive : aSequence)
        aState << " " << drawinglayer::primitive2d::idToString(rPrimitive->getPrimitive2DID());
    drawinglayer::processor2d::HitTestProcessor2D aHitTest(rViewInformation, aPosition,
                                                           { fTolerance, fTolerance }, false);
    aHitTest.process(aSequence);
    aState << ", primitives hit " << aHitTest.getHit() << ", range after rebuild "
           << rViewObjectContact.getObjectRange() << ", object primitive hit "
           << (SdrObjectPrimitiveHit(rShape, rPos, { fTolerance, fTolerance }, *pPageView,
                                     &pPageView->GetVisibleLayers(), false)
               == &rShape)
           << "}";
    return aState.str();
}

/// Describes what the view does with a click at rPos, for a test that fails on CI only. With
/// bRebuild the hit test is also described past the steps that rebuild the primitives.
std::string lcl_describeClick(sd::ViewShell& rViewShell, const SdrObject& rShape, const Point& rPos,
                              bool bRebuild)
{
    SdrView* pView = rViewShell.GetView();
    // Copied before the hit test below, which may rebuild the primitives and the range with them.
    basegfx::B2DRange aCachedRange;
    if (SdrPageView* pCurrentPageView = pView->GetSdrPageView();
        pCurrentPageView && pCurrentPageView->PageWindowCount())
        aCachedRange
            = rShape.GetViewContact()
                  .GetViewObjectContact(pCurrentPageView->GetPageWindow(0)->GetObjectContact())
                  .getObjectRange();
    sd::Window* pWindow = rViewShell.GetActiveWindow();
    const rtl::Reference<sd::FuPoor>& xFunction = rViewShell.GetCurrentFunction();
    auto pDrawViewShell = dynamic_cast<sd::DrawViewShell*>(&rViewShell);
    SdrPageView* pPageView = nullptr;
    const SdrObject* pHit = pView->PickObj(rPos, pView->getHitTolLog(), pPageView);
    const char* pHitName = pHit == &rShape ? "the shape" : "nothing";
    if (pHit && pHit != &rShape)
        pHitName = "another object";
    std::ostringstream aState;
    aState << "function slot ";
    aState << (xFunction.is() ? OString::number(xFunction->GetSlotID()) : "none"_ostr);
    aState << ", focus " << pWindow->HasFocus();
    aState << ", marked objects " << pView->GetMarkedObjectList().GetMarkCount();
    aState << ", shape marked " << pView->IsObjMarked(&rShape);
    aState << ", action " << pView->IsAction();
    aState << ", text edit " << pView->IsTextEdit();
    aState << ", input locked " << (pDrawViewShell && pDrawViewShell->IsInputLocked());
    aState << ", map mode " << pWindow->IsMapModeEnabled();
    aState << ", click maps to " << pWindow->PixelToLogic(rPos);
    aState << ", hit " << pHitName;
    aState << ", shape " << rShape.GetSnapRect();
    aState << ", hit test "
           << lcl_describeHitTest(rViewShell, rShape, rPos, aCachedRange, bRebuild);
    return aState.str();
}

struct ClickProbe
{
    sd::ViewShell* pViewShell;
    const SdrObject* pShape;
    Point aPos;
    std::string aState = "never ran";
};

void lcl_probeClick(void* pInstance, void*)
{
    auto pProbe = static_cast<ClickProbe*>(pInstance);
    pProbe->aState = lcl_describeClick(*pProbe->pViewShell, *pProbe->pShape, pProbe->aPos, false);
}
}

CPPUNIT_TEST_FIXTURE(SdTiledRenderingTest, testSidebarFieldCommitsBeforeTextEdit)
{
    // Given a selected shape, and a column count typed into the sidebar, so that the field keeps
    // the focus:
    SdXImpressDocument* pXImpressDocument = createDoc("dummy.odp");
    SdTestViewCallback aView;
    sd::ViewShell* pViewShell = pXImpressDocument->GetDocShell()->GetViewShell();
    SdrView* pView = pViewShell->GetView();
    sfx2::sidebar::Sidebar::Setup(u"");
    Scheduler::ProcessEventsToIdle();
    dispatchCommand(mxComponent, u".uno:BasicShapes.quadrat"_ustr, {});
    Scheduler::ProcessEventsToIdle();
    SdrObject* pShape = pView->GetMarkedObjectList().GetMark(0)->GetMarkedSdrObj();
    const OUString sSidebarId
        = OUString::number(reinterpret_cast<sal_uInt64>(SfxViewShell::Current())) + "sidebar";
    StringMap aValue{ { u"type"_ustr, u"spinfield"_ustr },
                      { u"cmd"_ustr, u"value"_ustr },
                      { u"data"_ustr, u"3"_ustr } };
    CPPUNIT_ASSERT(jsdialog::ExecuteAction(sSidebarId, u"FLD_COL_NUMBER"_ustr, aValue));
    Scheduler::ProcessEventsToIdle();
    CPPUNIT_ASSERT_EQUAL(sal_Int16(3), DynCastSdrTextObj(pShape)->GetTextColumnsNumber());

    // When the shape is double-clicked to edit its text:
    SfxUndoManager* pUndoManager = pXImpressDocument->GetDocShell()->GetUndoManager();
    const size_t nUndoCount = pUndoManager->GetUndoActionCount();
    const Point aCenter = pShape->GetSnapRect().Center();
    const int nX = o3tl::toTwips(aCenter.getX(), o3tl::Length::mm100);
    const int nY = o3tl::toTwips(aCenter.getY(), o3tl::Length::mm100);
    // This fails now and then on CI only: the button-down does not select the shape. The message
    // tells what the view did before the click, between the two buttons and after them. The probe
    // is a user event like the mouse events, so it runs between them without changing the timing.
    const std::string aBefore = lcl_describeClick(*pViewShell, *pShape, aCenter, false);
    ClickProbe aAfterDown{ pViewShell, pShape, aCenter };
    pXImpressDocument->postMouseEvent(COKitMouseEventType::BUTTONDOWN, nX, nY, 2, MOUSE_LEFT, 0);
    Application::PostUserEvent(LINK_NONMEMBER(&aAfterDown, lcl_probeClick));
    pXImpressDocument->postMouseEvent(COKitMouseEventType::BUTTONUP, nX, nY, 2, MOUSE_LEFT, 0);
    Scheduler::ProcessEventsToIdle();

    // Then the text of the shape is edited. Without the fix in place, the field took its value
    // again when text edit took the focus, which ended the text tool while it was starting text
    // edit, and the document crashed.
    std::ostringstream aState;
    aState << "before the click: " << aBefore << "; after the button-down: " << aAfterDown.aState
           << "; at the end: " << lcl_describeClick(*pViewShell, *pShape, aCenter, true)
           << ", undo actions added:";
    for (size_t i = pUndoManager->GetUndoActionCount(); i > nUndoCount; --i)
        aState << " '" << pUndoManager->GetUndoActionComment(i - nUndoCount - 1) << "'";
    CPPUNIT_ASSERT_MESSAGE(aState.str(), pView->IsTextEdit());
    CPPUNIT_ASSERT_EQUAL(pShape, static_cast<SdrObject*>(pView->GetTextEditObject()));
}

CPPUNIT_TEST_FIXTURE(SdTiledRenderingTest, testSidebarSizeOfShapeLargerThanWorkArea)
{
    // Given a shape much larger than the slide, turned by 180 degrees, selected with the sidebar
    // open:
    SdXImpressDocument* pXImpressDocument = createDoc("huge-rotated-ellipse.fodp");
    SdTestViewCallback aView;
    sd::ViewShell* pViewShell = pXImpressDocument->GetDocShell()->GetViewShell();
    SdrView* pView = pViewShell->GetView();
    sfx2::sidebar::Sidebar::Setup(u"");
    Scheduler::ProcessEventsToIdle();
    SdrObject* pShape = pViewShell->GetActualPage()->GetObj(0);
    pView->MarkObj(pShape, pView->GetSdrPageView());
    Scheduler::ProcessEventsToIdle();
    const OUString sSidebarId
        = OUString::number(reinterpret_cast<sal_uInt64>(SfxViewShell::Current())) + "sidebar";

    // When a width, a height and a position of 3 inches are typed into the sidebar:
    StringMap aValue{ { u"type"_ustr, u"spinfield"_ustr },
                      { u"cmd"_ustr, u"value"_ustr },
                      { u"data"_ustr, u"3"_ustr } };
    for (const OUString& rField : { u"selectwidth"_ustr, u"selectheight"_ustr,
                                    u"horizontalpos"_ustr, u"verticalpos"_ustr })
    {
        CPPUNIT_ASSERT(jsdialog::ExecuteAction(sSidebarId, rField, aValue));
        Scheduler::ProcessEventsToIdle();
        // The sidebar learns the new geometry when the bindings update, which runs on a timer.
        SfxViewShell::Current()->GetViewFrame().GetBindings().Update();
    }

    // Then the shape takes that size and that position. Without the fix in place, the fields
    // limited the values to a range worked out for a shape that fits on the slide, and the shape
    // kept its size and its position.
    CPPUNIT_ASSERT_EQUAL(tools::Rectangle(7620, 7620, 15240, 15240),
                         pShape->GetSnapRect());
}

CPPUNIT_TEST_FIXTURE(SdTiledRenderingTest, testSidebarSizeTakesTheTypedDecimals)
{
    // Given a selected shape with the sidebar open:
    SdXImpressDocument* pXImpressDocument = createDoc("dummy.odp");
    SdTestViewCallback aView;
    sd::ViewShell* pViewShell = pXImpressDocument->GetDocShell()->GetViewShell();
    SdrView* pView = pViewShell->GetView();
    sfx2::sidebar::Sidebar::Setup(u"");
    Scheduler::ProcessEventsToIdle();
    dispatchCommand(mxComponent, u".uno:BasicShapes.quadrat"_ustr, {});
    Scheduler::ProcessEventsToIdle();
    SdrObject* pShape = pView->GetMarkedObjectList().GetMark(0)->GetMarkedSdrObj();
    const OUString sSidebarId
        = OUString::number(reinterpret_cast<sal_uInt64>(SfxViewShell::Current())) + "sidebar";

    // When a width of 4.1 inches is typed into the sidebar:
    StringMap aValue{ { u"type"_ustr, u"spinfield"_ustr },
                      { u"cmd"_ustr, u"value"_ustr },
                      { u"data"_ustr, u"4.1"_ustr } };
    CPPUNIT_ASSERT(jsdialog::ExecuteAction(sSidebarId, u"selectwidth"_ustr, aValue));
    Scheduler::ProcessEventsToIdle();

    // Then the shape is 4.1 inches wide. Without the fix in place, it was 4.09 inches wide
    // (10389 instead of 10414).
    CPPUNIT_ASSERT_EQUAL(tools::Long(10414), pShape->GetLogicRect().getOpenWidth());
}

CPPUNIT_TEST_FIXTURE(SdTiledRenderingTest, testSidebarLayoutsContextMenuUsesClickedLayout)
{
    // The context menu of the Layouts panel acts on the layout that was right-clicked. The first
    // slide has the Title Slide layout, at position 1 of the panel.
    SdXImpressDocument* pXImpressDocument = createDoc("dummy.odp");
    SdTestViewCallback aView;
    sfx2::sidebar::Sidebar::Setup(u"");
    Scheduler::ProcessEventsToIdle();
    const OUString sSidebarId
        = OUString::number(reinterpret_cast<sal_uInt64>(SfxViewShell::Current())) + "sidebar";

    // Right-click the Title, Content layout at position 2 the way the client does: a select, then
    // a context menu request with the row and the pointer position as URI-encoded JSON.
    StringMap aSelect{ { u"type"_ustr, u"iconview"_ustr },
                       { u"cmd"_ustr, u"select"_ustr },
                       { u"data"_ustr, u"2"_ustr } };
    CPPUNIT_ASSERT(jsdialog::ExecuteAction(sSidebarId, u"layoutpanel_icons"_ustr, aSelect));
    StringMap aContextMenu{
        { u"type"_ustr, u"iconview"_ustr },
        { u"cmd"_ustr, u"contextmenu"_ustr },
        { u"data"_ustr, u"%7B%22row%22%3A2%2C%22clientX%22%3A500%2C%22clientY%22%3A300%7D"_ustr }
    };
    CPPUNIT_ASSERT(jsdialog::ExecuteAction(sSidebarId, u"layoutpanel_icons"_ustr, aContextMenu));
    Scheduler::ProcessEventsToIdle();

    StringMap aApply{ { u"type"_ustr, u"menu"_ustr },
                      { u"cmd"_ustr, u"select"_ustr },
                      { u"data"_ustr, u"apply"_ustr } };
    // A context menu is registered under the notifier of the view that opened it.
    const OUString sMenuId = OUString::number(reinterpret_cast<sal_uInt64>(
                                 static_cast<const vcl::ICOKitNotifier*>(SfxViewShell::Current())))
                             + "menu";
    CPPUNIT_ASSERT(jsdialog::ExecuteAction(sMenuId, u"__MENU__"_ustr, aApply));
    Scheduler::ProcessEventsToIdle();

    // Without the accompanying fix in place, this test would have failed with:
    // - Expected: 1
    // - Actual  : 20
    // i.e. the context menu acted on the Blank Slide layout at position 0.
    sd::ViewShell* pViewShell = pXImpressDocument->GetDocShell()->GetViewShell();
    CPPUNIT_ASSERT_EQUAL(AUTOLAYOUT_TITLE_CONTENT, pViewShell->GetActualPage()->GetAutoLayout());
}

namespace
{
/// The animation list in the newest jsdialog message that carries its rows, or null.
const boost::property_tree::ptree* findLastAnimationList(const SdTestViewCallback& rView)
{
    std::function<const boost::property_tree::ptree*(const boost::property_tree::ptree&)> aFind
        = [&aFind](const boost::property_tree::ptree& rNode) -> const boost::property_tree::ptree*
    {
        if (rNode.get("id", "") == "custom_animation_list" && rNode.get_child_optional("entries"))
            return &rNode;
        for (const auto& rChild : rNode)
        {
            if (const boost::property_tree::ptree* pFound = aFind(rChild.second))
                return pFound;
        }
        return nullptr;
    };
    for (auto it = rView.m_aJSDialogMessages.rbegin(); it != rView.m_aJSDialogMessages.rend(); ++it)
    {
        if (const boost::property_tree::ptree* pFound = aFind(*it))
            return pFound;
    }
    return nullptr;
}

bool hasCustomEntryRenderer(const boost::property_tree::ptree& rNode)
{
    return rNode.get_child_optional("customEntryRenderer")
           || std::any_of(rNode.begin(), rNode.end(),
                          [](const auto& rChild) { return hasCustomEntryRenderer(rChild.second); });
}

/// The cells of the top-level row nRow of rList, as the client gets them.
std::vector<boost::property_tree::ptree> getAnimationListCells(const boost::property_tree::ptree& rList,
                                                               size_t nRow)
{
    const boost::property_tree::ptree& rEntries = rList.get_child("entries");
    CPPUNIT_ASSERT_GREATER(nRow, rEntries.size());
    std::vector<boost::property_tree::ptree> aCells;
    for (const auto& rCell : std::next(rEntries.begin(), nRow)->second.get_child("columns"))
        aCells.push_back(rCell.second);
    return aCells;
}

void checkAnimationListRow(const boost::property_tree::ptree& rList, size_t nRow,
                           const std::string& rDescription, const OUString& rStartImage,
                           const OUString& rEffectImage, const std::string& rEffectName,
                           TranslateId aStart)
{
    std::vector<boost::property_tree::ptree> aCells = getAnimationListCells(rList, nRow);
    CPPUNIT_ASSERT_EQUAL(size_t(5), aCells.size());
    CPPUNIT_ASSERT_EQUAL(rDescription, aCells[0].get<std::string>("text"));
    CPPUNIT_ASSERT_EQUAL(rStartImage.toUtf8(), OString(aCells[1].get("collapsed", "")));
    CPPUNIT_ASSERT_EQUAL(rEffectImage.toUtf8(), OString(aCells[2].get<std::string>("collapsed")));
    CPPUNIT_ASSERT_EQUAL(rEffectName, aCells[3].get<std::string>("text"));
    CPPUNIT_ASSERT_EQUAL(SdResId(aStart).toUtf8(), OString(aCells[4].get<std::string>("text")));
}
}

CPPUNIT_TEST_FIXTURE(SdTiledRenderingTest, testAnimationListRowsDescribeEffectsInColumns)
{
    // The client builds each row of the animation list from text and icon columns, and the effect
    // menu of a row acts on that row. The first slide has an entrance, an exit, and another
    // entrance, each starting on click.
    SdXImpressDocument* pXImpressDocument = createDoc("anim.odp");
    SdTestViewCallback aView;
    sfx2::sidebar::Sidebar::Setup(u"");
    Scheduler::ProcessEventsToIdle();
    dispatchCommand(mxComponent, u".uno:SidebarDeck.SdCustomAnimationDeck"_ustr, {});
    Scheduler::ProcessEventsToIdle();
    std::shared_ptr<sd::MainSequence> pMainSequence
        = pXImpressDocument->GetDocShell()->GetViewShell()->GetActualPage()->getMainSequence();

    const boost::property_tree::ptree* pList = findLastAnimationList(aView);
    CPPUNIT_ASSERT(pList);
    CPPUNIT_ASSERT_EQUAL(std::string("tree"), pList->get<std::string>("role"));
    CPPUNIT_ASSERT(!hasCustomEntryRenderer(*pList));
    checkAnimationListRow(*pList, 0, "Shape 'Slide 1 Rectangle Orange'",
                          BMP_CUSTOMANIMATION_ON_CLICK, BMP_CUSTOMANIMATION_ENTRANCE_EFFECT,
                          "Entrance: Fade In", STR_CUSTOMANIMATION_ON_CLICK);
    checkAnimationListRow(*pList, 1, "Shape 'Slide 1 Rectangle Green'",
                          BMP_CUSTOMANIMATION_ON_CLICK, BMP_CUSTOMANIMATION_EXIT_EFFECT,
                          "Exit: Disappear", STR_CUSTOMANIMATION_ON_CLICK);
    checkAnimationListRow(*pList, 2, "Shape 'Slide 1 Rectangle Red 1'",
                          BMP_CUSTOMANIMATION_ON_CLICK, BMP_CUSTOMANIMATION_ENTRANCE_EFFECT,
                          "Entrance: Rise Up", STR_CUSTOMANIMATION_ON_CLICK);

    const OUString sSidebarId
        = OUString::number(reinterpret_cast<sal_uInt64>(SfxViewShell::Current())) + "sidebar";
    const OUString sMenuId = OUString::number(reinterpret_cast<sal_uInt64>(
                                 static_cast<const vcl::ICOKitNotifier*>(SfxViewShell::Current())))
                             + "menu";
    const auto chooseFromEffectMenu = [&](std::u16string_view aRow, const OUString& rItem)
    {
        StringMap aContextMenu{ { u"type"_ustr, u"treeview"_ustr },
                                { u"cmd"_ustr, u"contextmenu"_ustr },
                                { u"data"_ustr, OUString(aRow) } };
        CPPUNIT_ASSERT(
            jsdialog::ExecuteAction(sSidebarId, u"custom_animation_list"_ustr, aContextMenu));
        Scheduler::ProcessEventsToIdle();
        StringMap aChoice{ { u"type"_ustr, u"menu"_ustr },
                           { u"cmd"_ustr, u"select"_ustr },
                           { u"data"_ustr, rItem } };
        CPPUNIT_ASSERT(jsdialog::ExecuteAction(sMenuId, u"__MENU__"_ustr, aChoice));
        // The sequence rebuilds on a timer, and asking for its root node runs that rebuild now.
        pMainSequence->getRootNode();
        Scheduler::ProcessEventsToIdle();
    };

    // When the first effect is made to start with the previous one through its menu:
    aView.m_aJSDialogMessages.clear();
    chooseFromEffectMenu(u"0", u"withprev"_ustr);

    // Then its row has no start icon, and says when it starts:
    pList = findLastAnimationList(aView);
    CPPUNIT_ASSERT(pList);
    checkAnimationListRow(*pList, 0, "Shape 'Slide 1 Rectangle Orange'", OUString(),
                          BMP_CUSTOMANIMATION_ENTRANCE_EFFECT, "Entrance: Fade In",
                          STR_CUSTOMANIMATION_WITH_PREVIOUS);
    CPPUNIT_ASSERT_EQUAL(std::string(), getAnimationListCells(*pList, 0)[1].get<std::string>("text"));

    // When Remove is chosen in the menu of the second row, the second effect, the exit, is gone:
    chooseFromEffectMenu(u"1", u"remove"_ustr);
    OUStringBuffer aPresetIds;
    for (auto it = pMainSequence->getBegin(); it != pMainSequence->getEnd(); ++it)
        aPresetIds.append((*it)->getPresetId() + " ");
    CPPUNIT_ASSERT_EQUAL(u"ooo-entrance-fade-in ooo-entrance-rise-up "_ustr,
                         aPresetIds.makeStringAndClear());
}

#if ENABLE_PDFIMPORT
CPPUNIT_TEST_FIXTURE(SdTiledRenderingTest, testInsertSignatureLineExternal)
{
    // Given a PDF to be signed:
    cpo::uno::Sequence<beans::PropertyValue> aArgs
        = { comphelper::makePropertyValue(u"ReadOnly"_ustr, true) };
    createTempCopy(u"empty.pdf");
    loadWithParams(maTempFile.GetURL(), aArgs);
    SdXImpressDocument* pImpressDocument = dynamic_cast<SdXImpressDocument*>(mxComponent.get());
    pImpressDocument->initializeForTiledRendering({});
    sd::ViewShell* pViewShell = pImpressDocument->GetDocShell()->GetViewShell();
    sd::View* pView = pViewShell->GetView();
    pViewShell->GetViewShell()->SetKitAuthor(u"myauthor"_ustr);
    SdTestViewCallback aView;

    // When inserting a signature line for electronic (external) signing:
    aArgs = {
        comphelper::makePropertyValue(u"External"_ustr, true),
    };
    // Without the accompanying fix in place, this test would hang here in the certificate chooser
    // dialog.
    dispatchCommand(mxComponent, u".uno:InsertSignatureLine"_ustr, aArgs);
    // Signature line is selected right after inserting:
    CPPUNIT_ASSERT(pViewShell->GetViewShell()->GetSignPDFCertificate().Is());

    // Then make sure the shape is marked as a signature line:
    std::vector<SdrObject*> aMarkedObjects = pView->GetMarkedObjects();
    CPPUNIT_ASSERT_EQUAL(static_cast<size_t>(1), aMarkedObjects.size());
    cpo::uno::Any aAny;
    aMarkedObjects[0]->GetGrabBagItem(aAny);
    comphelper::SequenceAsHashMap aMap(aAny);
    CPPUNIT_ASSERT(aMap.contains(u"SignatureCertificate"_ustr));
    // Also verify that this is exposed at a COKit level:
    OString aShapeSelection = "[" + aView.m_ShapeSelection + "]";
    const char* pShapeSelectionStr = aShapeSelection.getStr();
    std::stringstream aStream(pShapeSelectionStr);
    boost::property_tree::ptree aTree;
    boost::property_tree::read_json(aStream, aTree);
    int nCount = 0;
    bool bSignature = false;
    for (const auto& i : aTree)
    {
        ++nCount;
        if (nCount <= 5)
        {
            // x, y, w, h, part
            continue;
        }
        boost::property_tree::ptree aProps = i.second;
        // Without the accompanying fix in place, this test would have failed with:
        // - No such node (isSignature)
        bSignature = aProps.get<bool>("isSignature");
    }
    CPPUNIT_ASSERT(bSignature);

    // Make sure there is no leaked selection after signing is finished:
    OUString aSigUrl = createFileURL(u"signature.pkcs7");
    SvFileStream aSigStream(aSigUrl, StreamMode::READ);
    auto aSigValue
        = OUString::fromUtf8(read_uInt8s_ToOString(aSigStream, aSigStream.remainingSize()));
    aArgs = {
        comphelper::makePropertyValue(u"SignatureTime"_ustr, u"1643201995722"_ustr),
        comphelper::makePropertyValue(u"SignatureValue"_ustr, aSigValue),
    };
    dispatchCommand(mxComponent, u".uno:Signature"_ustr, aArgs);
    // Signature line is not selected after finishing signing:
    CPPUNIT_ASSERT(!pViewShell->GetViewShell()->GetSignPDFCertificate().Is());
}
#endif

CPPUNIT_TEST_FIXTURE(SdTiledRenderingTest, testNotesViewInvalidations)
{
    // Given a document with 2 slides.
    SdXImpressDocument* pXImpressDocument = createDoc("NotesView.odp");
    SdTestViewCallback aView;
    CPPUNIT_ASSERT_EQUAL(2, pXImpressDocument->getParts());

    // Switching to the second slide.
    pXImpressDocument->setPart(1);

    Scheduler::ProcessEventsToIdle();

    aView.invalidatedAll = false;

    // Switching to notes view.
    dispatchCommand(mxComponent, u".uno:NotesMode"_ustr,
                    cpo::uno::Sequence<beans::PropertyValue>());

    CPPUNIT_ASSERT_EQUAL(true, aView.invalidatedAll);
    CPPUNIT_ASSERT_EQUAL(1, aView.partOfInvalidation);
    CPPUNIT_ASSERT_EQUAL(2, aView.editModeOfInvalidation);
}

CPPUNIT_TEST_FIXTURE(SdTiledRenderingTest, testNotesPanelPasteSpecialUnformatted)
{
    // Given a copy of the title text of the first slide, and the notes pane open with the focus in
    // it.
    SdXImpressDocument* pXImpressDocument = createDoc("2slides.odp");
    SdTestViewCallback aView;
    sd::ViewShell* pViewShell = pXImpressDocument->GetDocShell()->GetViewShell();
    SdrView* pView = pViewShell->GetView();
    SdrObject* pTitle = pViewShell->GetActualPage()->GetObj(0);
    pView->MarkObj(pTitle, pView->GetSdrPageView());
    pView->SdrBeginTextEdit(pTitle);
    OutlinerView* pOutlinerView = pView->GetTextEditOutlinerView();
    CPPUNIT_ASSERT(pOutlinerView);
    pOutlinerView->GetEditView().SetSelection(ESelection(0, 0, 0, 11)); // "First slide"
    dispatchCommand(mxComponent, u".uno:Copy"_ustr, {});
    pView->SdrEndTextEdit();
    pView->UnmarkAll();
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
    const OUString sNotesPanelId
        = OUString::number(reinterpret_cast<sal_uInt64>(&pViewShell->GetViewShellBase()))
          + "notespanel";
    StringMap aFocus{ { u"type"_ustr, u"customwidget"_ustr },
                      { u"cmd"_ustr, u"focus"_ustr },
                      { u"data"_ustr, u"{}"_ustr } };
    // The pane opens on a later update of the view configuration, which waits on a timer.
    bool bFocused = false;
    for (int i = 0; i < 100 && !bFocused; ++i)
    {
        Scheduler::ProcessEventsToIdle();
        bFocused = jsdialog::ExecuteAction(sNotesPanelId, u"notesedit"_ustr, aFocus);
        if (!bFocused)
            osl::Thread::wait(std::chrono::milliseconds(50));
    }
    CPPUNIT_ASSERT(bFocused);
    Scheduler::ProcessEventsToIdle();

    // When the text is pasted with Paste Special as unformatted text, which the dialog offers in
    // its second row, after the text with its formatting.
    dispatchCommand(mxComponent, u".uno:PasteSpecial"_ustr, {});
    Scheduler::ProcessEventsToIdle();
    OUString sDialogId;
    for (vcl::Window* pWindow = Application::GetFirstTopLevelWindow(); pWindow;
         pWindow = Application::GetNextTopLevelWindow(pWindow))
    {
        vcl::Window* pDialog = pWindow->GetWindow(GetWindowType::Client);
        if (pDialog && pDialog->IsDialog())
            sDialogId = OUString::number(static_cast<sal_uInt64>(pDialog->GetKitWindowId()));
    }
    CPPUNIT_ASSERT(!sDialogId.isEmpty());
    StringMap aSelect{ { u"type"_ustr, u"treeview"_ustr },
                       { u"cmd"_ustr, u"select"_ustr },
                       { u"data"_ustr, u"1"_ustr } };
    CPPUNIT_ASSERT(jsdialog::ExecuteAction(sDialogId, u"list"_ustr, aSelect));
    StringMap aClick{ { u"type"_ustr, u"responsebutton"_ustr },
                      { u"cmd"_ustr, u"click"_ustr },
                      { u"data"_ustr, OUString::number(RET_OK) } };
    // Without the accompanying fix in place, the paste crashed here.
    CPPUNIT_ASSERT(jsdialog::ExecuteAction(sDialogId, u"ok"_ustr, aClick));
    Scheduler::ProcessEventsToIdle();
    StringMap aBlur{ { u"type"_ustr, u"customwidget"_ustr },
                     { u"cmd"_ustr, u"blur"_ustr },
                     { u"data"_ustr, u"{}"_ustr } };
    CPPUNIT_ASSERT(jsdialog::ExecuteAction(sNotesPanelId, u"notesedit"_ustr, aBlur));
    Scheduler::ProcessEventsToIdle();

    // Then the notes of the slide hold the text.
    SdPage* pNotesPage = pXImpressDocument->GetDoc()->GetSdPage(0, PageKind::Notes);
    auto pNotes = dynamic_cast<SdrTextObj*>(pNotesPage->GetPresObj(PresObjKind::Notes));
    CPPUNIT_ASSERT(pNotes);
    const OutlinerParaObject* pParaObject = pNotes->GetOutlinerParaObject();
    CPPUNIT_ASSERT(pParaObject);
    CPPUNIT_ASSERT_EQUAL(u"First slide"_ustr, pParaObject->GetTextObject().GetText(0));
}

namespace
{
/// Answers the modal dialog that a dispatched command opens. The answer runs as an event in the
/// event loop of the dialog, so it can also change the document while the dialog is open.
class DialogAnswer
{
public:
    explicit DialogAnswer(std::function<void(vcl::Window&)> aAnswer)
        : maAnswer(std::move(aAnswer))
    {
    }

    /// Queues the answer. Call this before the command is dispatched.
    void post() { Application::PostUserEvent(LINK(this, DialogAnswer, Answer)); }

    /// Whether a dialog was open when the answer ran.
    bool isAnswered() const { return mbAnswered; }

private:
    DECL_LINK(Answer, void*, void);

    std::function<void(vcl::Window&)> maAnswer;
    bool mbAnswered = false;
};

IMPL_LINK_NOARG(DialogAnswer, Answer, void*, void)
{
    vcl::Window* pDialog = nullptr;
    for (vcl::Window* pWindow = Application::GetFirstTopLevelWindow(); pWindow;
         pWindow = Application::GetNextTopLevelWindow(pWindow))
    {
        vcl::Window* pClient = pWindow->GetWindow(GetWindowType::Client);
        if (pClient && pClient->IsDialog())
            pDialog = pClient;
    }
    if (!pDialog)
        return;

    mbAnswered = true;
    maAnswer(*pDialog);
}
}

CPPUNIT_TEST_FIXTURE(SdTiledRenderingTest, testParagraphDialogTextEditEnds)
{
    // Given a text edit in the title of the first slide.
    SdXImpressDocument* pXImpressDocument = createDoc("2slides.odp");
    SdTestViewCallback aView;
    sd::ViewShell* pViewShell = pXImpressDocument->GetDocShell()->GetViewShell();
    SdrView* pView = pViewShell->GetView();
    auto pTitle = dynamic_cast<SdrTextObj*>(pViewShell->GetActualPage()->GetObj(0));
    CPPUNIT_ASSERT(pTitle);
    pView->MarkObj(pTitle, pView->GetSdrPageView());
    pView->SdrBeginTextEdit(pTitle);
    CPPUNIT_ASSERT(pView->GetTextEditOutlinerView());

    // The paragraph dialog sets the indent before the text and presses OK. When the text edit is
    // to end while the dialog is open, it ends first.
    OUString sIndent;
    bool bEndTextEdit = false;
    bool bIndentSet = false;
    bool bClosed = false;
    auto aSetIndent = [&](vcl::Window& rDialog) {
        if (bEndTextEdit)
            pView->SdrEndTextEdit();
        const OUString sDialogId
            = OUString::number(static_cast<sal_uInt64>(rDialog.GetKitWindowId()));
        StringMap aValue{ { u"type"_ustr, u"spinfield"_ustr },
                          { u"cmd"_ustr, u"value"_ustr },
                          { u"data"_ustr, sIndent } };
        bIndentSet = jsdialog::ExecuteAction(sDialogId, u"spinED_LEFTINDENT"_ustr, aValue);
        StringMap aClick{ { u"type"_ustr, u"responsebutton"_ustr },
                          { u"cmd"_ustr, u"click"_ustr },
                          { u"data"_ustr, OUString::number(RET_OK) } };
        bClosed = jsdialog::ExecuteAction(sDialogId, u"ok"_ustr, aClick);
    };

    // When the dialog is answered while the text edit goes on.
    sIndent = u"1"_ustr;
    DialogAnswer aAnswer(aSetIndent);
    aAnswer.post();
    dispatchCommand(mxComponent, u".uno:ParagraphDialog"_ustr, {});

    // Then the paragraph gets the indent.
    CPPUNIT_ASSERT(aAnswer.isAnswered());
    CPPUNIT_ASSERT(bIndentSet);
    CPPUNIT_ASSERT(bClosed);
    OutlinerView* pOutlinerView = pView->GetTextEditOutlinerView();
    CPPUNIT_ASSERT(pOutlinerView);
    const sal_Int32 nIndent
        = pOutlinerView->GetOutliner().GetParaAttribs(0).Get(EE_PARA_LRSPACE).ResolveTextLeft({});
    CPPUNIT_ASSERT(nIndent > 0);
    const sal_Int32 nShapeIndent = pTitle->GetMergedItem(EE_PARA_LRSPACE).ResolveTextLeft({});

    // When the text edit ends while the dialog is open, and the dialog is answered after that.
    sIndent = u"2"_ustr;
    bEndTextEdit = true;
    bIndentSet = false;
    bClosed = false;
    DialogAnswer aAnswerAfterEnd(aSetIndent);
    aAnswerAfterEnd.post();
    dispatchCommand(mxComponent, u".uno:ParagraphDialog"_ustr, {});

    // Then neither the paragraph nor the shape changes, because the attributes are for the text
    // that was selected when the dialog opened. Without the accompanying fix in place, the indent
    // was set on the whole shape.
    CPPUNIT_ASSERT(aAnswerAfterEnd.isAnswered());
    CPPUNIT_ASSERT(bIndentSet);
    CPPUNIT_ASSERT(bClosed);
    CPPUNIT_ASSERT(!pView->IsTextEdit());
    const OutlinerParaObject* pParaObject = pTitle->GetOutlinerParaObject();
    CPPUNIT_ASSERT(pParaObject);
    CPPUNIT_ASSERT_EQUAL(
        nIndent,
        pParaObject->GetTextObject().GetParaAttribs(0).Get(EE_PARA_LRSPACE).ResolveTextLeft({}));
    CPPUNIT_ASSERT_EQUAL(nShapeIndent, pTitle->GetMergedItem(EE_PARA_LRSPACE).ResolveTextLeft({}));
}

namespace
{
/// Finds the child window of rParent, at any depth, that has the id rId in its .ui file.
vcl::Window* findChildWindow(vcl::Window& rParent, std::u16string_view rId)
{
    for (vcl::Window* pChild = rParent.GetWindow(GetWindowType::FirstChild); pChild;
         pChild = pChild->GetWindow(GetWindowType::Next))
    {
        if (pChild->get_id() == rId)
            return pChild;
        if (vcl::Window* pFound = findChildWindow(*pChild, rId))
            return pFound;
    }
    return nullptr;
}

/// Presses and releases the space key on the button with the id rId in rDialog, which clicks it.
bool clickButton(vcl::Window& rDialog, std::u16string_view rId)
{
    vcl::Window* pButton = findChildWindow(rDialog, rId);
    if (!pButton)
        return false;

    const KeyEvent aSpace(' ', vcl::KeyCode(KEY_SPACE));
    pButton->KeyInput(aSpace);
    pButton->KeyUp(aSpace);
    return true;
}
}

CPPUNIT_TEST_FIXTURE(SdTiledRenderingTest, testModifyFieldDialogTextEditEnds)
{
    // Given a date field that follows the current date, at the start of the title of the first
    // slide.
    SdXImpressDocument* pXImpressDocument = createDoc("2slides.odp");
    SdTestViewCallback aView;
    sd::ViewShell* pViewShell = pXImpressDocument->GetDocShell()->GetViewShell();
    SdrView* pView = pViewShell->GetView();
    auto pTitle = dynamic_cast<SdrTextObj*>(pViewShell->GetActualPage()->GetObj(0));
    CPPUNIT_ASSERT(pTitle);
    pView->MarkObj(pTitle, pView->GetSdrPageView());
    pView->SdrBeginTextEdit(pTitle);
    OutlinerView* pOutlinerView = pView->GetTextEditOutlinerView();
    CPPUNIT_ASSERT(pOutlinerView);
    pOutlinerView->SetSelection(ESelection(0, 0));
    pOutlinerView->InsertField(
        SvxFieldItem(SvxDateField(Date(1, 1, 2000), SvxDateType::Var), EE_FEATURE_FIELD));
    pView->SdrEndTextEdit();

    // The date type of the field, as the title holds it outside of a text edit.
    auto getDateType = [pTitle]() {
        const OutlinerParaObject* pParaObject = pTitle->GetOutlinerParaObject();
        CPPUNIT_ASSERT(pParaObject);
        auto pDateField = dynamic_cast<const SvxDateField*>(
            pParaObject->GetTextObject().GetFieldData(0, 0, css::text::textfield::Type::DATE));
        CPPUNIT_ASSERT(pDateField);
        return pDateField->GetType();
    };
    CPPUNIT_ASSERT_EQUAL(SvxDateType::Var, getDateType());

    // The edit field dialog picks the date type given and presses OK. When the text edit is to end
    // while the dialog is open, it ends first.
    OUString sTypeButton;
    bool bEndTextEdit = false;
    bool bTypePicked = false;
    bool bClosed = false;
    auto aPickType = [&](vcl::Window& rDialog) {
        if (bEndTextEdit)
            pView->SdrEndTextEdit();
        bTypePicked = clickButton(rDialog, sTypeButton);
        bClosed = clickButton(rDialog, u"ok");
    };
    // Starts a text edit in the title with the field selected.
    auto selectField = [&]() {
        pView->SdrBeginTextEdit(pTitle);
        OutlinerView* pFieldView = pView->GetTextEditOutlinerView();
        CPPUNIT_ASSERT(pFieldView);
        pFieldView->SetSelection(ESelection(0, 0, 0, 1));
        CPPUNIT_ASSERT(pFieldView->GetFieldAtSelection());
    };

    // When the dialog is answered while the text edit goes on.
    selectField();
    sTypeButton = u"fixedRB"_ustr;
    DialogAnswer aAnswer(aPickType);
    aAnswer.post();
    dispatchCommand(mxComponent, u".uno:ModifyField"_ustr, {});

    // Then the field gets the type picked.
    CPPUNIT_ASSERT(aAnswer.isAnswered());
    CPPUNIT_ASSERT(bTypePicked);
    CPPUNIT_ASSERT(bClosed);
    CPPUNIT_ASSERT(pView->IsTextEdit());
    pView->SdrEndTextEdit();
    CPPUNIT_ASSERT_EQUAL(SvxDateType::Fix, getDateType());

    // When the text edit ends while the dialog is open, and the dialog is answered after that.
    selectField();
    sTypeButton = u"varRB"_ustr;
    bEndTextEdit = true;
    bTypePicked = false;
    bClosed = false;
    DialogAnswer aAnswerAfterEnd(aPickType);
    aAnswerAfterEnd.post();
    dispatchCommand(mxComponent, u".uno:ModifyField"_ustr, {});

    // Then the field keeps its type, because the change is for the field that was selected when the
    // dialog opened. Without the accompanying fix in place, the answer of the dialog was applied
    // after the text edit had ended.
    CPPUNIT_ASSERT(aAnswerAfterEnd.isAnswered());
    CPPUNIT_ASSERT(bTypePicked);
    CPPUNIT_ASSERT(bClosed);
    CPPUNIT_ASSERT(!pView->IsTextEdit());
    CPPUNIT_ASSERT_EQUAL(SvxDateType::Fix, getDateType());
}

CPPUNIT_TEST_FIXTURE(SdTiledRenderingTest, testNotesPanelTypingCreatesNotesObject)
{
    // Given a slide whose notes page has no notes object, and the notes pane open.
    SdXImpressDocument* pXImpressDocument = createDoc("2slides.odp");
    SdTestViewCallback aView;
    sd::ViewShell* pViewShell = pXImpressDocument->GetDocShell()->GetViewShell();
    SdPage* pNotesPage = pXImpressDocument->GetDoc()->GetSdPage(0, PageKind::Notes);
    SdrObject* pOldNotes = pNotesPage->GetPresObj(PresObjKind::Notes);
    CPPUNIT_ASSERT(pOldNotes);
    SfxStyleSheet* pNotesStyle = pOldNotes->GetStyleSheet();
    CPPUNIT_ASSERT(pNotesStyle);
    SdrObjList* pNotesObjects = pNotesPage;
    rtl::Reference<SdrObject> xOldNotes = pNotesObjects->RemoveObject(pOldNotes->GetOrdNum());
    CPPUNIT_ASSERT(!pNotesPage->GetPresObj(PresObjKind::Notes));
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
    const OUString sNotesPanelId
        = OUString::number(reinterpret_cast<sal_uInt64>(&pViewShell->GetViewShellBase()))
          + "notespanel";
    StringMap aFocus{ { u"type"_ustr, u"customwidget"_ustr },
                      { u"cmd"_ustr, u"focus"_ustr },
                      { u"data"_ustr, u"{}"_ustr } };
    StringMap aBlur{ { u"type"_ustr, u"customwidget"_ustr },
                     { u"cmd"_ustr, u"blur"_ustr },
                     { u"data"_ustr, u"{}"_ustr } };
    // The pane opens on a later update of the view configuration, which waits on a timer.
    bool bFocused = false;
    for (int i = 0; i < 100 && !bFocused; ++i)
    {
        Scheduler::ProcessEventsToIdle();
        bFocused = jsdialog::ExecuteAction(sNotesPanelId, u"notesedit"_ustr, aFocus);
        if (!bFocused)
            osl::Thread::wait(std::chrono::milliseconds(50));
    }
    CPPUNIT_ASSERT(bFocused);
    Scheduler::ProcessEventsToIdle();

    // When the pane only gets and loses the focus, or the notes style changes while the pane shows
    // the placeholder, the notes page stays as it is.
    CPPUNIT_ASSERT(jsdialog::ExecuteAction(sNotesPanelId, u"notesedit"_ustr, aBlur));
    Scheduler::ProcessEventsToIdle();
    CPPUNIT_ASSERT(!pNotesPage->GetPresObj(PresObjKind::Notes));
    pNotesStyle->Broadcast(SfxHint(SfxHintId::DataChanged));
    Scheduler::ProcessEventsToIdle();
    CPPUNIT_ASSERT(!pNotesPage->GetPresObj(PresObjKind::Notes));

    // When text is typed in the pane.
    CPPUNIT_ASSERT(jsdialog::ExecuteAction(sNotesPanelId, u"notesedit"_ustr, aFocus));
    Scheduler::ProcessEventsToIdle();
    StringMap aText{ { u"type"_ustr, u"customwidget"_ustr },
                     { u"cmd"_ustr, u"text"_ustr },
                     { u"data"_ustr, u"{\"text\":\"Speaker notes\"}"_ustr } };
    CPPUNIT_ASSERT(jsdialog::ExecuteAction(sNotesPanelId, u"notesedit"_ustr, aText));
    CPPUNIT_ASSERT(jsdialog::ExecuteAction(sNotesPanelId, u"notesedit"_ustr, aBlur));
    Scheduler::ProcessEventsToIdle();

    // Then the notes page has a notes object again, where the master page has its own, and it
    // holds the text as plain text. Without the accompanying fix in place, the typing was lost,
    // because there was no object to keep it.
    auto pNotes = dynamic_cast<SdrTextObj*>(pNotesPage->GetPresObj(PresObjKind::Notes));
    CPPUNIT_ASSERT(pNotes);
    CPPUNIT_ASSERT(!pNotes->IsEmptyPresObj());
    SdrObject* pMasterNotes = static_cast<SdPage&>(pNotesPage->TRG_GetMasterPage())
                                  .GetPresObj(PresObjKind::Notes);
    CPPUNIT_ASSERT(pMasterNotes);
    CPPUNIT_ASSERT_EQUAL(pMasterNotes->GetLogicRect(), pNotes->GetLogicRect());
    const OutlinerParaObject* pParaObject = pNotes->GetOutlinerParaObject();
    CPPUNIT_ASSERT(pParaObject);
    CPPUNIT_ASSERT_EQUAL(OutlinerMode::TextObject, pParaObject->GetOutlinerMode());
    CPPUNIT_ASSERT_EQUAL(u"Speaker notes"_ustr, pParaObject->GetTextObject().GetText(0));
}

namespace
{
/// Processes events until the notes pane of rView shows rText. The pane opens on a later update
/// of the view configuration, which waits on a timer.
void waitForNotesPanelText(const SdTestViewCallback& rView, const std::string& rText)
{
    for (int i = 0; i < 100 && rView.m_aNotesPanelText != rText; ++i)
    {
        Scheduler::ProcessEventsToIdle();
        if (rView.m_aNotesPanelText != rText)
            osl::Thread::wait(std::chrono::milliseconds(50));
    }
}

/// The id of the notes pane of the current view, as its jsdialog actions name it.
OUString currentNotesPanelId()
{
    auto pBase = dynamic_cast<sd::ViewShellBase*>(SfxViewShell::Current());
    CPPUNIT_ASSERT(pBase);
    return OUString::number(reinterpret_cast<sal_uInt64>(pBase)) + "notespanel";
}

/// Makes nView the current view, with the UI in the qtz pseudo-language, which gives every UI
/// string another text without any translations installed. A view language falls back to an
/// installed one, and the tests have only en-US, so the UI language is set directly.
void setViewInQtz(int nView)
{
    KitHelper::setView(nView);
    comphelper::COKit::setLanguageTag(LanguageTag(u"qtz"_ustr));
}
}

CPPUNIT_TEST_FIXTURE(SdTiledRenderingTest, testNotesPanelShowsPlaceholderInItsViewLanguage)
{
    // Given a presentation in two views, the second one in the qtz pseudo-language:
    comphelper::ScopeGuard aResetLanguage(
        [] { comphelper::COKit::setLanguageTag(LanguageTag(u"en-US"_ustr)); });
    SdXImpressDocument* pXImpressDocument = createDoc("2slides.odp");
    const int nView1 = KitHelper::getCurrentView();
    SdTestViewCallback aView1;
    const int nView2 = KitHelper::createView();
    pXImpressDocument->initializeForTiledRendering({});
    SdTestViewCallback aView2;
    // The second view takes the focus on a posted event, which runs here, before the first view
    // becomes current again.
    Scheduler::ProcessEventsToIdle();

    // The pane stays open for the documents that the later tests load, so it closes again when
    // this test ends.
    comphelper::ScopeGuard aClosePane(
        [this]
        {
            dispatchCommand(mxComponent, u".uno:BottomPaneImpress"_ustr,
                            { comphelper::makePropertyValue(u"BottomPaneImpress"_ustr, false) });
            Scheduler::ProcessEventsToIdle();
        });
    const std::string aEnglishPlaceholder("Click to add Notes");
    KitHelper::setView(nView1);
    dispatchCommand(mxComponent, u".uno:BottomPaneImpress"_ustr,
                    { comphelper::makePropertyValue(u"BottomPaneImpress"_ustr, true) });
    waitForNotesPanelText(aView1, aEnglishPlaceholder);
    CPPUNIT_ASSERT_EQUAL(aEnglishPlaceholder, aView1.m_aNotesPanelText);

    // When the second view inserts a slide, its empty notes store the placeholder in qtz:
    setViewInQtz(nView2);
    dispatchCommand(mxComponent, u".uno:BottomPaneImpress"_ustr,
                    { comphelper::makePropertyValue(u"BottomPaneImpress"_ustr, true) });
    dispatchCommand(mxComponent, u".uno:InsertPage"_ustr, {});
    Scheduler::ProcessEventsToIdle();
    SdPage* pNotesPage = pXImpressDocument->GetDoc()->GetSdPage(1, PageKind::Notes);
    auto pNotes = dynamic_cast<SdrTextObj*>(pNotesPage->GetPresObj(PresObjKind::Notes));
    CPPUNIT_ASSERT(pNotes);
    CPPUNIT_ASSERT(pNotes->IsEmptyPresObj());
    CPPUNIT_ASSERT(pNotes->GetOutlinerParaObject()->GetTextObject().GetText(0)
                   != OUString::fromUtf8(aEnglishPlaceholder));

    // Then the first view shows that slide's placeholder in its own language. Without the
    // accompanying fix in place, this test would have failed: the pane showed the stored qtz text.
    KitHelper::setView(nView1);
    aView1.m_aNotesPanelText.clear();
    pXImpressDocument->setPart(1);
    waitForNotesPanelText(aView1, aEnglishPlaceholder);
    CPPUNIT_ASSERT_EQUAL(aEnglishPlaceholder, aView1.m_aNotesPanelText);

    // When the second view enters its pane on the same slide and leaves it without typing, the
    // notes get their placeholder back while the second view is the current one:
    setViewInQtz(nView2);
    pXImpressDocument->setPart(1);
    const OUString sNotesPanelId2 = currentNotesPanelId();
    StringMap aFocus{ { u"type"_ustr, u"customwidget"_ustr },
                      { u"cmd"_ustr, u"focus"_ustr },
                      { u"data"_ustr, u"{}"_ustr } };
    StringMap aBlur{ { u"type"_ustr, u"customwidget"_ustr },
                     { u"cmd"_ustr, u"blur"_ustr },
                     { u"data"_ustr, u"{}"_ustr } };
    bool bFocused = false;
    for (int i = 0; i < 100 && !bFocused; ++i)
    {
        Scheduler::ProcessEventsToIdle();
        bFocused = jsdialog::ExecuteAction(sNotesPanelId2, u"notesedit"_ustr, aFocus);
        if (!bFocused)
            osl::Thread::wait(std::chrono::milliseconds(50));
    }
    CPPUNIT_ASSERT(bFocused);
    Scheduler::ProcessEventsToIdle();
    aView1.m_aNotesPanelText.clear();
    CPPUNIT_ASSERT(jsdialog::ExecuteAction(sNotesPanelId2, u"notesedit"_ustr, aBlur));
    Scheduler::ProcessEventsToIdle();

    // Then the first pane shows the placeholder in its own language again.
    CPPUNIT_ASSERT_EQUAL(aEnglishPlaceholder, aView1.m_aNotesPanelText);
}

CPPUNIT_TEST_FIXTURE(SdTiledRenderingTest, testNotesPanelShowsNoPlaceholderInReadOnlyView)
{
    // Given a slide with empty notes, in a view that is read-only:
    SdXImpressDocument* pXImpressDocument = createDoc("2slides.odp");
    const int nView = KitHelper::getCurrentView();
    SdTestViewCallback aView;
    KitHelper::setViewReadOnly(nView, true);
    Scheduler::ProcessEventsToIdle();

    // When the notes pane opens:
    // The pane stays open for the documents that the later tests load, so it closes again when
    // this test ends.
    comphelper::ScopeGuard aClosePane(
        [this]
        {
            dispatchCommand(mxComponent, u".uno:BottomPaneImpress"_ustr,
                            { comphelper::makePropertyValue(u"BottomPaneImpress"_ustr, false) });
            Scheduler::ProcessEventsToIdle();
        });
    aView.m_aNotesPanelText = "no update";
    dispatchCommand(mxComponent, u".uno:BottomPaneImpress"_ustr,
                    { comphelper::makePropertyValue(u"BottomPaneImpress"_ustr, true) });
    waitForNotesPanelText(aView, std::string());

    // Then the pane shows the empty notes with no text. Without the accompanying fix in place, this
    // test would have failed: the pane asked the user to click to add notes.
    CPPUNIT_ASSERT_EQUAL(std::string(), aView.m_aNotesPanelText);

    // When the notes style changes, the notes in the document stay empty.
    SdPage* pNotesPage = pXImpressDocument->GetDoc()->GetSdPage(0, PageKind::Notes);
    SdrObject* pNotes = pNotesPage->GetPresObj(PresObjKind::Notes);
    pNotes->GetStyleSheet()->Broadcast(SfxHint(SfxHintId::DataChanged));
    Scheduler::ProcessEventsToIdle();
    CPPUNIT_ASSERT(pNotes->IsEmptyPresObj());

    // When the view can be edited again, the pane shows the placeholder.
    const std::string aPlaceholder("Click to add Notes");
    KitHelper::setViewReadOnly(nView, false);
    waitForNotesPanelText(aView, aPlaceholder);
    CPPUNIT_ASSERT_EQUAL(aPlaceholder, aView.m_aNotesPanelText);
}

CPPUNIT_TEST_FIXTURE(SdTiledRenderingTest, testNotesPanelFocusEndsSlideTextEdit)
{
    // Given the notes pane open, and typing in a table cell on the slide, which puts the table and
    // the text tool bar shells on the shell stack above the main view shell.
    SdXImpressDocument* pXImpressDocument = createDoc("2slides.odp");
    SdTestViewCallback aView;
    sd::ViewShell* pViewShell = pXImpressDocument->GetDocShell()->GetViewShell();
    sd::ViewShellBase& rBase = pViewShell->GetViewShellBase();
    SdrView* pView = pViewShell->GetView();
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
    auto findNotesPanelViewShell = [&rBase]() -> sd::ViewShell* {
        for (sal_uInt16 nIndex = 0; SfxShell* pShell = rBase.GetSubShell(nIndex); ++nIndex)
        {
            sd::ViewShell* pNotesShell = dynamic_cast<sd::ViewShell*>(pShell);
            if (pNotesShell && pNotesShell->GetShellType() == sd::ViewShell::ST_NOTESPANEL)
                return pNotesShell;
        }
        return nullptr;
    };
    // The pane opens on a later update of the view configuration, which waits on a timer.
    for (int i = 0; i < 100 && !findNotesPanelViewShell(); ++i)
    {
        Scheduler::ProcessEventsToIdle();
        if (!findNotesPanelViewShell())
            osl::Thread::wait(std::chrono::milliseconds(50));
    }
    CPPUNIT_ASSERT(findNotesPanelViewShell());
    dispatchCommand(mxComponent, u".uno:InsertTable"_ustr,
                    { comphelper::makePropertyValue(u"Rows"_ustr, sal_Int32(2)),
                      comphelper::makePropertyValue(u"Columns"_ustr, sal_Int32(2)) });
    pXImpressDocument->postKeyEvent(COKitKeyEventType::DOWN, 'x', 0);
    pXImpressDocument->postKeyEvent(COKitKeyEventType::UP, 'x', 0);
    Scheduler::ProcessEventsToIdle();
    CPPUNIT_ASSERT(pView->IsTextEdit());

    // When the notes pane gets the focus, which ends the text edit while the shells above the
    // notes shell are deactivated, and the tool bar shells leave the shell stack.
    // Without the accompanying fix in place, this crashed, because the shell stack ran out before
    // the notes shell was found on it.
    const OUString sNotesPanelId
        = OUString::number(reinterpret_cast<sal_uInt64>(&rBase)) + "notespanel";
    StringMap aFocus{ { u"type"_ustr, u"customwidget"_ustr },
                      { u"cmd"_ustr, u"focus"_ustr },
                      { u"data"_ustr, u"{}"_ustr } };
    CPPUNIT_ASSERT(jsdialog::ExecuteAction(sNotesPanelId, u"notesedit"_ustr, aFocus));
    Scheduler::ProcessEventsToIdle();

    // Then the text edit is over, and each shell is on the shell stack once.
    CPPUNIT_ASSERT(!pView->IsTextEdit());
    std::set<SfxShell*> aShells;
    sal_uInt16 nCount = 0;
    for (; SfxShell* pShell = rBase.GetSubShell(nCount); ++nCount)
        aShells.insert(pShell);
    CPPUNIT_ASSERT_EQUAL(static_cast<size_t>(nCount), aShells.size());
    CPPUNIT_ASSERT(aShells.count(pViewShell));
    CPPUNIT_ASSERT(aShells.count(findNotesPanelViewShell()));
    StringMap aBlur{ { u"type"_ustr, u"customwidget"_ustr },
                     { u"cmd"_ustr, u"blur"_ustr },
                     { u"data"_ustr, u"{}"_ustr } };
    CPPUNIT_ASSERT(jsdialog::ExecuteAction(sNotesPanelId, u"notesedit"_ustr, aBlur));
    Scheduler::ProcessEventsToIdle();
}

CPPUNIT_TEST_FIXTURE(SdTiledRenderingTest, testHandleDragAcrossPreviewOfOtherSlide)
{
    // Given a shape selected on the first slide, and its lower handle pressed and dragged.
    SdXImpressDocument* pXImpressDocument = createDoc("2slides.odp");
    SdTestViewCallback aView;
    sd::ViewShell* pViewShell = pXImpressDocument->GetDocShell()->GetViewShell();
    SdrView* pView = pViewShell->GetView();
    SdrObject* pObject = pViewShell->GetActualPage()->GetObj(0);
    pView->MarkObj(pObject, pView->GetSdrPageView());
    Scheduler::ProcessEventsToIdle();
    SdrHdl* pLowerHdl = pView->GetHdlList().GetHdl(SdrHdlKind::Lower);
    CPPUNIT_ASSERT(pLowerHdl);
    const int nX = o3tl::convert(pLowerHdl->GetPos().X(), o3tl::Length::mm100, o3tl::Length::twip);
    const int nY = o3tl::convert(pLowerHdl->GetPos().Y(), o3tl::Length::mm100, o3tl::Length::twip);
    pXImpressDocument->postMouseEvent(COKitMouseEventType::BUTTONDOWN, nX, nY, 1, MOUSE_LEFT, 0);
    pXImpressDocument->postMouseEvent(COKitMouseEventType::MOVE, nX, nY + 300, 1, MOUSE_LEFT, 0);
    Scheduler::ProcessEventsToIdle();
    CPPUNIT_ASSERT(pView->IsDragObj());

    // When a preview of the second slide is painted through this view before the button is
    // released: the kit shows that slide in the view for the paint, and then shows the first
    // slide again and selects the shape once more, which gives the shape new handles.
    pXImpressDocument->setPart(1, false);
    pXImpressDocument->setPart(0, false);
    pView->MarkObj(pObject, pView->GetSdrPageView());
    Scheduler::ProcessEventsToIdle();
    CPPUNIT_ASSERT(!pView->IsDragObj());

    // Then the button is released without a crash. Without the accompanying fix in place, the
    // release read the handle pressed at button down, which was deleted with the old handles.
    pXImpressDocument->postMouseEvent(COKitMouseEventType::BUTTONUP, nX, nY + 300, 1, MOUSE_LEFT,
                                      0);
    Scheduler::ProcessEventsToIdle();
    CPPUNIT_ASSERT(!pView->IsDragObj());
    CPPUNIT_ASSERT(pView->IsObjMarked(pObject));
}

CPPUNIT_TEST_FIXTURE(SdTiledRenderingTest, testMarkingObjectsStateFollowsFrameDrag)
{
    // Given a slide whose title starts 1.4 cm from the left edge, so the strip left of it is
    // empty:
    SdXImpressDocument* pXImpressDocument = createDoc("dummy.odp");
    SdTestViewCallback aView;
    sd::ViewShell* pViewShell = pXImpressDocument->GetDocShell()->GetViewShell();
    SdrView* pView = pViewShell->GetView();
    Scheduler::ProcessEventsToIdle();
    aView.m_aStateChanged.clear();

    // When the mouse is pressed in that strip and dragged down inside it:
    pXImpressDocument->postMouseEvent(COKitMouseEventType::BUTTONDOWN, 300, 300, 1, MOUSE_LEFT, 0);
    pXImpressDocument->postMouseEvent(COKitMouseEventType::MOVE, 700, 3000, 1, MOUSE_LEFT, 0);
    Scheduler::ProcessEventsToIdle();

    // Then the mouse draws a frame to mark objects, and the client is told so:
    CPPUNIT_ASSERT(pView->IsMarkObj());
    auto hasState = [&aView](const std::string& rState) {
        return std::find(aView.m_aStateChanged.begin(), aView.m_aStateChanged.end(), rState)
               != aView.m_aStateChanged.end();
    };
    CPPUNIT_ASSERT(hasState(".uno:MarkingObjects=true"));
    CPPUNIT_ASSERT(!hasState(".uno:MarkingObjects=false"));

    // And when the button is released, the client is told that the frame is gone:
    aView.m_aStateChanged.clear();
    pXImpressDocument->postMouseEvent(COKitMouseEventType::BUTTONUP, 700, 3000, 1, MOUSE_LEFT, 0);
    Scheduler::ProcessEventsToIdle();
    CPPUNIT_ASSERT(!pView->IsMarkObj());
    CPPUNIT_ASSERT(hasState(".uno:MarkingObjects=false"));
}

#if ENABLE_PDFIMPORT
CPPUNIT_TEST_FIXTURE(SdTiledRenderingTest, testPdfiumLinks)
{
    // Given a pdf file with links:
    SdXImpressDocument* pDoc = createDoc("link_2p.pdf");
    SdTestViewCallback aView;

    auto get_links_array = [&aView]() -> boost::property_tree::ptree {
        auto it = aView.m_aStateChanges.find("PageLinks");
        CPPUNIT_ASSERT(it != aView.m_aStateChanges.end());
        boost::property_tree::ptree pTree = it->second;
        auto it2 = pTree.find("state");
        CPPUNIT_ASSERT(it2 != pTree.not_found());
        auto it3 = it2->second.find("links");
        CPPUNIT_ASSERT(it3 != pTree.not_found());
        return it3->second;
    };

    // First page has a link
    pDoc->setPart(0);
    auto links = get_links_array();
    CPPUNIT_ASSERT_EQUAL(static_cast<size_t>(1), links.size());
    // auto pLinkInfo = links.get_child("");
    auto pLinkInfo = links.begin()->second;
    CPPUNIT_ASSERT_EQUAL(std::string("767.28x292.999@(1133.86,2013)"),
                         pLinkInfo.get_child("rectangle").get_value<std::string>());
    CPPUNIT_ASSERT_EQUAL(std::string("http://cidac.pt/"),
                         pLinkInfo.get_child("uri").get_value<std::string>());

    // Second doesn't
    pDoc->setPart(1);
    links = get_links_array();
    CPPUNIT_ASSERT_EQUAL(static_cast<size_t>(0), links.size());
}
#endif

CPPUNIT_TEST_FIXTURE(SdTiledRenderingTest, testSlideBackgroundRemoteNotFetched)
{
    // Slide background fill image with a remote URL must not fetch
    // the URL during paint when link updates are not allowed.
    cpo::uno::Sequence<beans::PropertyValue> aParams = {
        comphelper::makePropertyValue(u"UpdateDocMode"_ustr,
                                      sal_Int16(css::document::UpdateDocMode::NO_UPDATE)),
    };
    loadWithParams(createFileURL(u"slide-background-link.fodp"), aParams);
    SdXImpressDocument* pImpressDocument = dynamic_cast<SdXImpressDocument*>(mxComponent.get());
    CPPUNIT_ASSERT(pImpressDocument);

    // The slide's deferred remote background fill bitmap is registered as an
    // external link as the page is imported, so it appears in Edit, Links to
    // External Files and can be updated or broken.
    sfx2::LinkManager* pLinkMgr = pImpressDocument->GetDoc()->GetLinkManager();
    CPPUNIT_ASSERT(pLinkMgr);
    CPPUNIT_ASSERT_MESSAGE("slide background fill bitmap link should be registered",
                           !pLinkMgr->GetLinks().empty());

    pImpressDocument->initializeForTiledRendering({});

    ScopedVclPtrInstance<VirtualDevice> pDevice(DeviceFormat::WITHOUT_ALPHA);
    pDevice->SetOutputSizePixel(Size(1024, 768));
    pImpressDocument->paintTile(*pDevice, 1024, 768, 0, 0, 15360, 7680);
}

CPPUNIT_TEST_FIXTURE(SdTiledRenderingTest, testMasterPageBackgroundRemoteNotFetched)
{
    // A master page background fill image with a remote URL must not fetch
    // the URL during paint when link updates are not allowed. The master
    // background lands on the master's presentation style sheet, not on the
    // page item set, so the link is registered through the SfxStyleSheet path
    // rather than the SdrPage one.
    cpo::uno::Sequence<beans::PropertyValue> aParams = {
        comphelper::makePropertyValue(u"UpdateDocMode"_ustr,
                                      sal_Int16(css::document::UpdateDocMode::NO_UPDATE)),
    };
    loadWithParams(createFileURL(u"master-page-background-link.fodp"), aParams);
    SdXImpressDocument* pImpressDocument = dynamic_cast<SdXImpressDocument*>(mxComponent.get());
    CPPUNIT_ASSERT(pImpressDocument);

    sfx2::LinkManager* pLinkMgr = pImpressDocument->GetDoc()->GetLinkManager();
    CPPUNIT_ASSERT(pLinkMgr);
    CPPUNIT_ASSERT_MESSAGE("master page background fill bitmap link should be registered",
                           !pLinkMgr->GetLinks().empty());

    pImpressDocument->initializeForTiledRendering({});

    ScopedVclPtrInstance<VirtualDevice> pDevice(DeviceFormat::WITHOUT_ALPHA);
    pDevice->SetOutputSizePixel(Size(1024, 768));
    pImpressDocument->paintTile(*pDevice, 1024, 768, 0, 0, 15360, 7680);
}

CPPUNIT_TEST_FIXTURE(SdTiledRenderingTest, testBulletImageRemoteNotFetched)
{
    // text:list-level-style-image with a remote URL must not fetch
    // the URL during paint when link updates are not allowed.
    // Currently the editeng rendering path silently skips unresolved
    // GraphicExternalLink graphics (GraphicType::Default is not handled
    // by create2DDecompositionOfGraphic). If someone adds fetching here,
    // this test should catch it.
    cpo::uno::Sequence<beans::PropertyValue> aParams = {
        comphelper::makePropertyValue(u"UpdateDocMode"_ustr,
                                      sal_Int16(css::document::UpdateDocMode::NO_UPDATE)),
    };
    loadWithParams(createFileURL(u"bullet-image-link.fodp"), aParams);
    SdXImpressDocument* pImpressDocument = dynamic_cast<SdXImpressDocument*>(mxComponent.get());
    CPPUNIT_ASSERT(pImpressDocument);
    pImpressDocument->initializeForTiledRendering({});

    ScopedVclPtrInstance<VirtualDevice> pDevice(DeviceFormat::WITHOUT_ALPHA);
    pDevice->SetOutputSizePixel(Size(1024, 768));
    pImpressDocument->paintTile(*pDevice, 1024, 768, 0, 0, 15360, 7680);
}

CPPUNIT_TEST_FIXTURE(SdTiledRenderingTest, testShapeFillRemoteNotFetched)
{
    // draw:fill-image with a remote URL on a shape must not fetch
    // the URL during paint when link updates are not allowed.
    cpo::uno::Sequence<beans::PropertyValue> aParams = {
        comphelper::makePropertyValue(u"UpdateDocMode"_ustr,
                                      sal_Int16(css::document::UpdateDocMode::NO_UPDATE)),
    };
    loadWithParams(createFileURL(u"shape-fill-link.fodp"), aParams);
    SdXImpressDocument* pImpressDocument = dynamic_cast<SdXImpressDocument*>(mxComponent.get());
    CPPUNIT_ASSERT(pImpressDocument);
    pImpressDocument->initializeForTiledRendering({});

    ScopedVclPtrInstance<VirtualDevice> pDevice(DeviceFormat::WITHOUT_ALPHA);
    pDevice->SetOutputSizePixel(Size(1024, 768));
    pImpressDocument->paintTile(*pDevice, 1024, 768, 0, 0, 15360, 7680);
}

CPPUNIT_TEST_FIXTURE(SdTiledRenderingTest, testFormImageRemoteNotFetched)
{
    // Form image button with a remote ImageURL must not fetch the
    // URL during import when link updates are not allowed.
    cpo::uno::Sequence<beans::PropertyValue> aParams = {
        comphelper::makePropertyValue(u"UpdateDocMode"_ustr,
                                      sal_Int16(css::document::UpdateDocMode::NO_UPDATE)),
    };
    loadWithParams(createFileURL(u"form-image-link.fodp"), aParams);
    SdXImpressDocument* pImpressDocument = dynamic_cast<SdXImpressDocument*>(mxComponent.get());
    CPPUNIT_ASSERT(pImpressDocument);
    pImpressDocument->initializeForTiledRendering({});

    ScopedVclPtrInstance<VirtualDevice> pDevice(DeviceFormat::WITHOUT_ALPHA);
    pDevice->SetOutputSizePixel(Size(1024, 768));
    pImpressDocument->paintTile(*pDevice, 1024, 768, 0, 0, 15360, 7680);
}

CPPUNIT_TEST_FIXTURE(SdTiledRenderingTest, testInsertChartAtClientVisibleCenter)
{
    // Given a Draw document, and a client looking at the lower part of the page:
    SdXImpressDocument* pXImpressDocument = createDoc("dummy.odg");
    const ::tools::Rectangle aVisibleArea(Point(1000, 6000), Size(9000, 4000));
    pXImpressDocument->setClientVisibleArea(aVisibleArea);

    // When inserting a chart:
    sd::ViewShell* pViewShell = pXImpressDocument->GetDocShell()->GetViewShell();
    dispatchCommand(mxComponent, u".uno:InsertObjectChart"_ustr, {});
    Scheduler::ProcessEventsToIdle();

    // Then it lands where the client looks. Without the accompanying fix in place,
    // this test would have failed: the chart was centred on the kit window's own
    // geometry, a fixed spot of the page outside the client's view.
    SdPage* pPage = pViewShell->GetActualPage();
    CPPUNIT_ASSERT_EQUAL(size_t(1), pPage->GetObjCount());
    const ::tools::Rectangle aObject = pPage->GetObj(0)->GetLogicRect();
    CPPUNIT_ASSERT_DOUBLES_EQUAL(double(convertTwipToMm100(aVisibleArea.Center().X())),
                                 double(aObject.Center().X()), 2.0);
    CPPUNIT_ASSERT_DOUBLES_EQUAL(double(convertTwipToMm100(aVisibleArea.Center().Y())),
                                 double(aObject.Center().Y()), 2.0);
}

// The slide-import fixtures live in the shared sd data directory, next to
// the ones the misc-tests suite uses, rather than being copied per suite.
constexpr OUString gSlideImportDataDir = u"/sd/qa/unit/data/"_ustr;

namespace
{
/// The links rDocument reports, parsed.
boost::property_tree::ptree readLinks(SdXImpressDocument& rDocument)
{
    tools::JsonWriter aJsonWriter;
    const bool bWritten = rDocument.getSlideLinks(aJsonWriter);
    const OString aLinks = aJsonWriter.finishAndGetAsOString();
    CPPUNIT_ASSERT(bWritten);
    std::stringstream aStream((std::string(aLinks)));
    boost::property_tree::ptree aTree;
    boost::property_tree::read_json(aStream, aTree);
    return aTree;
}

/// The links rDocument reports, each as parsed JSON, in the order they are reported.
std::vector<boost::property_tree::ptree> readLinkList(SdXImpressDocument& rDocument)
{
    const boost::property_tree::ptree aTree = readLinks(rDocument);
    std::vector<boost::property_tree::ptree> aLinks;
    for (const auto& rLink : aTree.get_child("links"))
        aLinks.push_back(rLink.second);
    return aLinks;
}

/// The identifier of the slide at nIndex of rDoc.
OUString getSlideId(SdDrawDocument& rDoc, sal_uInt16 nIndex)
{
    SdPage* pPage = rDoc.GetSdPage(nIndex, PageKind::Standard);
    CPPUNIT_ASSERT(pPage);
    return pPage->GetGuid().getOUString();
}

/// The link of the slide at nIndex of rDoc, or nothing when the slide is linked to nothing.
const sd::SlideLinkRecord* findSlideLink(SdDrawDocument& rDoc, sal_uInt16 nIndex)
{
    return rDoc.GetSlideLinkManager().Find(sd::SlideLinkKind::Slide, getSlideId(rDoc, nIndex));
}

/// The link of the section at nSection of rDoc, or nothing when the section is linked to nothing.
const sd::SlideLinkRecord* findSectionLink(SdDrawDocument& rDoc, sal_Int32 nSection)
{
    const sd::SlideSectionManager& rSections = rDoc.GetSectionManager();
    CPPUNIT_ASSERT(nSection >= 0);
    CPPUNIT_ASSERT(nSection < rSections.GetSectionCount());
    return rDoc.GetSlideLinkManager().Find(sd::SlideLinkKind::Section,
                                           rSections.GetSection(nSection).maId);
}

/// The text the slide at nIndex of rDoc shows, taking its shapes in order.
OUString getSlideText(SdDrawDocument& rDoc, sal_uInt16 nIndex)
{
    SdPage* pPage = rDoc.GetSdPage(nIndex, PageKind::Standard);
    CPPUNIT_ASSERT(pPage);
    OUStringBuffer aText;
    for (size_t nObject = 0; nObject < pPage->GetObjCount(); ++nObject)
    {
        auto* pTextObject = dynamic_cast<SdrTextObj*>(pPage->GetObj(nObject));
        if (pTextObject && !pTextObject->IsEmptyPresObj() && pTextObject->GetOutlinerParaObject())
            aText.append(pTextObject->GetOutlinerParaObject()->GetTextObject().GetText(0));
    }
    return aText.makeStringAndClear();
}

/// The shape at nObject on slide nIndex of rDoc, which holds text.
SdrTextObj& getTextShape(SdDrawDocument& rDoc, sal_uInt16 nIndex, size_t nObject)
{
    SdPage* pPage = rDoc.GetSdPage(nIndex, PageKind::Standard);
    CPPUNIT_ASSERT(pPage);
    auto* pTextObject = dynamic_cast<SdrTextObj*>(pPage->GetObj(nObject));
    CPPUNIT_ASSERT(pTextObject);
    CPPUNIT_ASSERT(pTextObject->GetOutlinerParaObject());
    return *pTextObject;
}

/// The letter sizes the runs of the text of the shape at nObject on slide nIndex carry, in
/// hundredths of a millimetre and in the order the runs stand in.
std::vector<sal_uInt32> getRunLetterSizes(SdDrawDocument& rDoc, sal_uInt16 nIndex, size_t nObject)
{
    SdrTextObj* pTextObject = &getTextShape(rDoc, nIndex, nObject);

    std::vector<editeng::Section> aSections;
    pTextObject->GetOutlinerParaObject()->GetTextObject().GetAllSections(aSections);

    std::vector<sal_uInt32> aSizes;
    for (const editeng::Section& rSection : aSections)
        for (const SfxPoolItem* pItem : rSection.maAttributes)
            if (pItem->Which() == EE_CHAR_FONTHEIGHT)
                aSizes.push_back(static_cast<const SvxFontHeightItem*>(pItem)->GetHeight());
    return aSizes;
}
}

CPPUNIT_TEST_FIXTURE(SdTiledRenderingTest, testSlideLinkList)
{
    loadFromURL(m_directories.getURLFromSrc(gSlideImportDataDir, u"slide-import-target.odp"));
    SdXImpressDocument* pXImpressDocument = dynamic_cast<SdXImpressDocument*>(mxComponent.get());
    CPPUNIT_ASSERT(pXImpressDocument);
    pXImpressDocument->initializeForTiledRendering({});
    SdDrawDocument* pDoc = pXImpressDocument->GetDoc();

    // A document whose slides are all its own reports no links at all.
    CPPUNIT_ASSERT(readLinks(*pXImpressDocument).get_child("links").empty());

    // Two slides of one source and one of another are inserted as links, and one slide is inserted
    // as a plain copy.
    const OUString aFirstUrl
        = m_directories.getURLFromSrc(gSlideImportDataDir, u"slide-import-source.odp");
    CPPUNIT_ASSERT(pXImpressDocument->insertPagesFromFile(
        aFirstUrl, "{\"slides\":[0,1],\"at\":0,\"link\":true,\"source\":\"Q3 #1 100%.odp\"}"_ostr));
    CPPUNIT_ASSERT(pXImpressDocument->insertPagesFromFile(
        aFirstUrl, "{\"slides\":[0],\"at\":0,\"source\":\"Q3 #1 100%.odp\"}"_ostr));

    const OUString aSecondUrl
        = m_directories.getURLFromSrc(gSlideImportDataDir, u"slide-import-sections.odp");
    CPPUNIT_ASSERT(pXImpressDocument->insertPagesFromFile(
        aSecondUrl, "{\"slides\":[0],\"link\":true,\"source\":\"Support deck.odp\"}"_ostr));

    // Each linked slide is reported once, in document order, with the source it was linked to
    // and the slide of it. The plain copy belongs to no source and is left out.
    const std::vector<boost::property_tree::ptree> aLinks = readLinkList(*pXImpressDocument);
    CPPUNIT_ASSERT_EQUAL(static_cast<size_t>(3), aLinks.size());
    CPPUNIT_ASSERT_EQUAL(std::string("slide"), aLinks[0].get<std::string>("unit"));
    CPPUNIT_ASSERT_EQUAL(std::string("Q3 #1 100%.odp"), aLinks[0].get<std::string>("source"));
    CPPUNIT_ASSERT_EQUAL(std::string("SourceA"), aLinks[0].get<std::string>("name"));
    CPPUNIT_ASSERT_EQUAL(std::string(), aLinks[0].get<std::string>("parent"));
    CPPUNIT_ASSERT_EQUAL(std::string("Q3 #1 100%.odp"), aLinks[1].get<std::string>("source"));
    CPPUNIT_ASSERT_EQUAL(std::string("TargetOne"), aLinks[1].get<std::string>("name"));
    CPPUNIT_ASSERT_EQUAL(std::string("Support deck.odp"), aLinks[2].get<std::string>("source"));

    // A page is named by the identifier it keeps for the whole session, not by its position. The
    // plain copy landed before the linked pages, so the first of them is the second slide.
    const std::string aPartId(OUStringToOString(getSlideId(*pDoc, 1), RTL_TEXTENCODING_ASCII_US));
    CPPUNIT_ASSERT_EQUAL(aPartId, aLinks[0].get<std::string>("id"));
    std::vector<std::string> aSlides;
    for (const auto& rSlide : aLinks[0].get_child("slides"))
        aSlides.push_back(rSlide.second.get_value<std::string>());
    CPPUNIT_ASSERT_EQUAL(static_cast<size_t>(1), aSlides.size());
    CPPUNIT_ASSERT_EQUAL(aPartId, aSlides[0]);
}

CPPUNIT_TEST_FIXTURE(SdTiledRenderingTest, testSlideImportLink)
{
    loadFromURL(m_directories.getURLFromSrc(gSlideImportDataDir, u"slide-import-target.odp"));
    SdXImpressDocument* pXImpressDocument = dynamic_cast<SdXImpressDocument*>(mxComponent.get());
    CPPUNIT_ASSERT(pXImpressDocument);
    pXImpressDocument->initializeForTiledRendering({});
    SdDrawDocument* pDoc = pXImpressDocument->GetDoc();

    // The file the slides are read from is one thing and the source document
    // they belong to is another: here the file stands in for a document the
    // user knows by a name that carries characters a reference has to escape.
    const OUString aSourceUrl
        = m_directories.getURLFromSrc(gSlideImportDataDir, u"slide-import-source.odp");

    // A slide inserted as a link reports the source document, the slide of it that it came
    // from, and the time that source was last modified.
    CPPUNIT_ASSERT(pXImpressDocument->insertPagesFromFile(
        aSourceUrl, "{\"slides\":[0],\"at\":1,\"link\":true,"
                    "\"source\":\"Q3 #1 100%.odp\",\"lastModifiedTime\":\"2020-09-13T12:26:40Z\"}"_ostr));
    const sd::SlideLinkRecord* pLinked = findSlideLink(*pDoc, 1);
    CPPUNIT_ASSERT(pLinked);
    CPPUNIT_ASSERT_EQUAL(u"Q3 #1 100%.odp"_ustr, pLinked->maSource);
    CPPUNIT_ASSERT_EQUAL(u"SourceA"_ustr, pLinked->maName);
    CPPUNIT_ASSERT_EQUAL(u"2020-09-13T12:26:40Z"_ustr, pLinked->maLastModifiedTime);

    // A slide inserted from the same file without asking for a link is a plain copy, which is
    // linked to nothing.
    CPPUNIT_ASSERT(pXImpressDocument->insertPagesFromFile(
        aSourceUrl, "{\"slides\":[0],\"at\":2,\"source\":\"Q3 #1 100%.odp\"}"_ostr));
    CPPUNIT_ASSERT(!findSlideLink(*pDoc, 2));

    // An insert that names no source document has nothing for a link to record, so one that
    // asks for links inserts nothing at all.
    const int nPartsBefore = pXImpressDocument->getParts();
    CPPUNIT_ASSERT(
        !pXImpressDocument->insertPagesFromFile(aSourceUrl, "{\"slides\":[0],\"link\":true}"_ostr));
    CPPUNIT_ASSERT_EQUAL(nPartsBefore, pXImpressDocument->getParts());

    // The source is a persistent link the storage resolves, so one of the shape of an address
    // is recorded as it is.
    CPPUNIT_ASSERT(pXImpressDocument->insertPagesFromFile(
        aSourceUrl,
        "{\"slides\":[0],\"link\":true,\"source\":\"https://storage.example/files/42\"}"_ostr));
    CPPUNIT_ASSERT_EQUAL(nPartsBefore + 1, pXImpressDocument->getParts());
    const sd::SlideLinkRecord* pAddressed
        = findSlideLink(*pDoc, static_cast<sal_uInt16>(nPartsBefore));
    CPPUNIT_ASSERT(pAddressed);
    CPPUNIT_ASSERT_EQUAL(u"https://storage.example/files/42"_ustr, pAddressed->maSource);
}

CPPUNIT_TEST_FIXTURE(SdTiledRenderingTest, testSlideImportScalesLetterSizes)
{
    // A slide that comes from a deck whose pages are wider than this document's is fitted to
    // the page it lands on, and the letters it shows are fitted along with it, so the slide
    // reads the same as it did in the deck it came from.
    loadFromURL(m_directories.getURLFromSrc(gSlideImportDataDir, u"slide-import-target.odp"));
    SdXImpressDocument* pXImpressDocument = dynamic_cast<SdXImpressDocument*>(mxComponent.get());
    CPPUNIT_ASSERT(pXImpressDocument);
    pXImpressDocument->initializeForTiledRendering({});
    SdDrawDocument* pDoc = pXImpressDocument->GetDoc();

    // The source page is 50.8cm by 28.575cm and keeps no border, so the slide is fitted to the
    // room this document's own page leaves, which is a little over half of that.
    SdPage* pPage = pDoc->GetSdPage(0, PageKind::Standard);
    CPPUNIT_ASSERT(pPage);
    const double fScale
        = double(pPage->GetSize().Height() - pPage->GetUpperBorder() - pPage->GetLowerBorder())
          / 28575.0;

    const OUString aSourceUrl
        = m_directories.getURLFromSrc(gSlideImportDataDir, u"slide-import-wide-source.odp");
    CPPUNIT_ASSERT(
        pXImpressDocument->insertPagesFromFile(aSourceUrl, "{\"slides\":[0],\"at\":0}"_ostr));

    // The title holds one run of 80pt and the text box below it one run of 40pt, which are
    // 2822 and 1411 hundredths of a millimetre. Without the accompanying fix in place, this
    // test would have failed: the shapes were fitted to the smaller page and the letters kept
    // the size they had, so the text ran past the shape that held it and past the page.
    const std::vector<sal_uInt32> aTitleSizes = getRunLetterSizes(*pDoc, 0, 0);
    CPPUNIT_ASSERT_EQUAL(static_cast<size_t>(1), aTitleSizes.size());
    CPPUNIT_ASSERT_DOUBLES_EQUAL(2822.0 * fScale, static_cast<double>(aTitleSizes[0]), 4.0);

    const std::vector<sal_uInt32> aBodySizes = getRunLetterSizes(*pDoc, 0, 1);
    CPPUNIT_ASSERT_EQUAL(static_cast<size_t>(1), aBodySizes.size());
    CPPUNIT_ASSERT_DOUBLES_EQUAL(1411.0 * fScale, static_cast<double>(aBodySizes[0]), 4.0);

    // The room the title paragraph keeps for each of its lines and above itself is a length of
    // its own rather than a share of the letter size, so it is fitted to the page as well. It
    // was 3cm and 1cm in the deck the slide came from.
    const SfxItemSet& rParagraph
        = getTextShape(*pDoc, 0, 0).GetOutlinerParaObject()->GetTextObject().GetParaAttribs(0);
    CPPUNIT_ASSERT_DOUBLES_EQUAL(
        3000.0 * fScale,
        static_cast<double>(rParagraph.Get(EE_PARA_SBL).GetLineHeight()), 4.0);
    CPPUNIT_ASSERT_DOUBLES_EQUAL(
        1000.0 * fScale, static_cast<double>(rParagraph.Get(EE_PARA_ULSPACE).GetUpper()), 4.0);

    // The shapes are fitted to the page they landed on, and the text within them no longer
    // asks for more room than they hold, so neither one grew past the page.
    for (size_t nObject = 0; nObject < pPage->GetObjCount(); ++nObject)
        CPPUNIT_ASSERT(pPage->GetObj(nObject)->GetLogicRect().GetHeight()
                       <= pPage->GetSize().Height());
}

CPPUNIT_TEST_FIXTURE(SdTiledRenderingTest, testTextFollowsEachDirectionsOwnScale)
{
    // A page that changes shape as well as size scales by a different amount across than it does
    // down. A length that runs across the text follows the one, and a length that runs down it
    // follows the other, so the text keeps the shape the page gives it.
    loadFromURL(m_directories.getURLFromSrc(gSlideImportDataDir, u"slide-import-target.odp"));
    SdXImpressDocument* pXImpressDocument = dynamic_cast<SdXImpressDocument*>(mxComponent.get());
    CPPUNIT_ASSERT(pXImpressDocument);
    pXImpressDocument->initializeForTiledRendering({});
    SdDrawDocument* pDoc = pXImpressDocument->GetDoc();

    const OUString aSourceUrl
        = m_directories.getURLFromSrc(gSlideImportDataDir, u"slide-import-wide-source.odp");
    CPPUNIT_ASSERT(
        pXImpressDocument->insertPagesFromFile(aSourceUrl, "{\"slides\":[0],\"at\":0}"_ostr));

    // The room between one letter and the next runs across the text; the room a paragraph keeps
    // above itself runs down it. Both are held by the shape here rather than by the text.
    SdrTextObj& rShape = getTextShape(*pDoc, 0, 1);
    rShape.SetMergedItem(SvxKerningItem(400, EE_CHAR_KERNING));
    rShape.SetMergedItem(SvxULSpaceItem(800, 0, EE_PARA_ULSPACE));

    rShape.scaleText(0.5, 0.25);

    // Without the accompanying fix in place, this test would have failed: both lengths took the
    // scale for down the text, so the room between the letters came out at a quarter.
    const SfxItemSet& rShapeSet = rShape.GetMergedItemSet();
    CPPUNIT_ASSERT_EQUAL(sal_Int16(200), rShapeSet.Get(EE_CHAR_KERNING).GetValue());
    CPPUNIT_ASSERT_EQUAL(sal_uInt16(200), rShapeSet.Get(EE_PARA_ULSPACE).GetUpper());
}

CPPUNIT_TEST_FIXTURE(SdTiledRenderingTest, testSlideLinkFollowsSourceSlidePosition)
{
    // A slide travels to another presentation in a file written out of its own deck. An insert
    // that names the position the slide holds in the source links the page to that position: the
    // position in the source deck, not the one the slide took in the file it travelled in.
    loadFromURL(
        m_directories.getURLFromSrc(gSlideImportDataDir, u"slide-import-unnamed-source.fodp"));
    SdXImpressDocument* pSourceDocument = dynamic_cast<SdXImpressDocument*>(mxComponent.get());
    CPPUNIT_ASSERT(pSourceDocument);
    pSourceDocument->initializeForTiledRendering({});

    // The third slide of the source travels on its own, so it stands first in the file it goes in.
    utl::TempFileNamed aOneSlide(u"", true, u".odp");
    aOneSlide.EnableKillingFile();
    CPPUNIT_ASSERT(pSourceDocument->exportPages({ 2 }, aOneSlide.GetURL()));

    // A refresh reads the whole source deck, so the pages stand there as they do in the source.
    utl::TempFileNamed aWholeDeck(u"", true, u".odp");
    aWholeDeck.EnableKillingFile();
    CPPUNIT_ASSERT(pSourceDocument->exportPages({}, aWholeDeck.GetURL()));

    // The same deck once its third slide has been moved to the front and its content revised. The
    // slides keep the identifiers they hold in the deck above.
    loadFromURL(
        m_directories.getURLFromSrc(gSlideImportDataDir, u"slide-import-unnamed-moved.fodp"));
    SdXImpressDocument* pMovedDocument = dynamic_cast<SdXImpressDocument*>(mxComponent.get());
    CPPUNIT_ASSERT(pMovedDocument);
    pMovedDocument->initializeForTiledRendering({});
    utl::TempFileNamed aMovedDeck(u"", true, u".odp");
    aMovedDeck.EnableKillingFile();
    CPPUNIT_ASSERT(pMovedDocument->exportPages({}, aMovedDeck.GetURL()));

    // A deck of three slides of its own, standing where the slides of the source deck stood, and
    // the same again with a name of its own on every slide.
    loadFromURL(
        m_directories.getURLFromSrc(gSlideImportDataDir, u"slide-import-unnamed-replaced.fodp"));
    SdXImpressDocument* pReplacedDocument = dynamic_cast<SdXImpressDocument*>(mxComponent.get());
    CPPUNIT_ASSERT(pReplacedDocument);
    pReplacedDocument->initializeForTiledRendering({});
    utl::TempFileNamed aReplacedDeck(u"", true, u".odp");
    aReplacedDeck.EnableKillingFile();
    CPPUNIT_ASSERT(pReplacedDocument->exportPages({}, aReplacedDeck.GetURL()));

    loadFromURL(
        m_directories.getURLFromSrc(gSlideImportDataDir, u"slide-import-named-replaced.fodp"));
    SdXImpressDocument* pNamedDocument = dynamic_cast<SdXImpressDocument*>(mxComponent.get());
    CPPUNIT_ASSERT(pNamedDocument);
    pNamedDocument->initializeForTiledRendering({});
    utl::TempFileNamed aNamedDeck(u"", true, u".odp");
    aNamedDeck.EnableKillingFile();
    CPPUNIT_ASSERT(pNamedDocument->exportPages({}, aNamedDeck.GetURL()));

    loadFromURL(m_directories.getURLFromSrc(gSlideImportDataDir, u"slide-import-target.odp"));
    SdXImpressDocument* pXImpressDocument = dynamic_cast<SdXImpressDocument*>(mxComponent.get());
    CPPUNIT_ASSERT(pXImpressDocument);
    pXImpressDocument->initializeForTiledRendering({});
    SdDrawDocument* pDoc = pXImpressDocument->GetDoc();

    // The third slide of the source travelled on its own, so it stands first in the file the
    // insert reads. The insert names the position it holds in the source, which is the third.
    CPPUNIT_ASSERT(pXImpressDocument->insertPagesFromFile(
        aOneSlide.GetURL(),
        "{\"at\":1,\"link\":true,\"sourcePositions\":[3],\"source\":\"Q3 deck.odp\"}"_ostr));

    const sd::SlideLinkRecord* pLinked = findSlideLink(*pDoc, 1);
    CPPUNIT_ASSERT(pLinked);
    CPPUNIT_ASSERT_EQUAL(u"Source three"_ustr, getSlideText(*pDoc, 1));
    CPPUNIT_ASSERT_EQUAL(u"Q3 deck.odp"_ustr, pLinked->maSource);
    CPPUNIT_ASSERT_EQUAL(u"Slide 3"_ustr, pLinked->maName);

    // The page is linked to the position and to no identifier, so nothing but the position says
    // which slide it reads.
    CPPUNIT_ASSERT_EQUAL(u"Slide 3"_ustr, pLinked->maSourceId);

    // A refresh reading the whole source deck reads the slide standing at that position, which is
    // the slide the page came from as long as the source holds it there.
    CPPUNIT_ASSERT_EQUAL(static_cast<sal_Int32>(1),
                         pXImpressDocument->refreshSlideLinks(u"Q3 deck.odp"_ustr,
                                                              aWholeDeck.GetURL(),
                                                              u"2021-01-01T00:00:00Z"_ustr));
    CPPUNIT_ASSERT_EQUAL(u"Source three"_ustr, getSlideText(*pDoc, 1));
    pLinked = findSlideLink(*pDoc, 1);
    CPPUNIT_ASSERT(pLinked);
    CPPUNIT_ASSERT_EQUAL(u"Slide 3"_ustr, pLinked->maName);

    // The slide the page came from moved to the front of the source, so another slide stands at
    // the position the page follows, and that is the slide it reads. The page keeps the position.
    CPPUNIT_ASSERT_EQUAL(static_cast<sal_Int32>(1),
                         pXImpressDocument->refreshSlideLinks(u"Q3 deck.odp"_ustr,
                                                              aMovedDeck.GetURL(),
                                                              u"2022-02-02T00:00:00Z"_ustr));
    CPPUNIT_ASSERT_EQUAL(u"Source two"_ustr, getSlideText(*pDoc, 1));
    const sd::SlideLinkRecord* pMoved = findSlideLink(*pDoc, 1);
    CPPUNIT_ASSERT(pMoved);
    CPPUNIT_ASSERT_EQUAL(u"Slide 3"_ustr, pMoved->maName);
    CPPUNIT_ASSERT_EQUAL(u"Slide 3"_ustr, pMoved->maSourceId);

    // The slides of the source are other slides now, and the page reads the one standing at its
    // position.
    CPPUNIT_ASSERT_EQUAL(static_cast<sal_Int32>(1),
                         pXImpressDocument->refreshSlideLinks(u"Q3 deck.odp"_ustr,
                                                              aReplacedDeck.GetURL(),
                                                              u"2023-03-03T00:00:00Z"_ustr));
    CPPUNIT_ASSERT_EQUAL(u"Other three"_ustr, getSlideText(*pDoc, 1));

    // The slide standing at that position carries a name of its own. The page follows the
    // position rather than a name, so it reads that slide and keeps the position it records.
    CPPUNIT_ASSERT_EQUAL(static_cast<sal_Int32>(1), pXImpressDocument->refreshSlideLinks(
                                                        u"Q3 deck.odp"_ustr, aNamedDeck.GetURL(),
                                                        u"2024-04-04T00:00:00Z"_ustr));
    CPPUNIT_ASSERT_EQUAL(u"Named three"_ustr, getSlideText(*pDoc, 1));
    const sd::SlideLinkRecord* pNamed = findSlideLink(*pDoc, 1);
    CPPUNIT_ASSERT(pNamed);
    CPPUNIT_ASSERT_EQUAL(u"Slide 3"_ustr, pNamed->maName);
    CPPUNIT_ASSERT_EQUAL(u"Slide 3"_ustr, pNamed->maSourceId);
}

CPPUNIT_TEST_FIXTURE(SdTiledRenderingTest, testSlideLinkTracksSourceSlideByIdentifier)
{
    // An insert that asks for no position name records no name for a slide that carries none of
    // its own, so the page follows the identifier of the slide it came from and nothing else.
    loadFromURL(
        m_directories.getURLFromSrc(gSlideImportDataDir, u"slide-import-unnamed-source.fodp"));
    SdXImpressDocument* pSourceDocument = dynamic_cast<SdXImpressDocument*>(mxComponent.get());
    CPPUNIT_ASSERT(pSourceDocument);
    pSourceDocument->initializeForTiledRendering({});

    utl::TempFileNamed aOneSlide(u"", true, u".odp");
    aOneSlide.EnableKillingFile();
    CPPUNIT_ASSERT(pSourceDocument->exportPages({ 2 }, aOneSlide.GetURL()));

    // The same deck with that slide moved to the front and its content revised, and a deck of
    // three slides of its own standing where the slides of the source stood.
    loadFromURL(
        m_directories.getURLFromSrc(gSlideImportDataDir, u"slide-import-unnamed-moved.fodp"));
    SdXImpressDocument* pMovedDocument = dynamic_cast<SdXImpressDocument*>(mxComponent.get());
    CPPUNIT_ASSERT(pMovedDocument);
    pMovedDocument->initializeForTiledRendering({});
    utl::TempFileNamed aMovedDeck(u"", true, u".odp");
    aMovedDeck.EnableKillingFile();
    CPPUNIT_ASSERT(pMovedDocument->exportPages({}, aMovedDeck.GetURL()));

    loadFromURL(
        m_directories.getURLFromSrc(gSlideImportDataDir, u"slide-import-unnamed-replaced.fodp"));
    SdXImpressDocument* pReplacedDocument = dynamic_cast<SdXImpressDocument*>(mxComponent.get());
    CPPUNIT_ASSERT(pReplacedDocument);
    pReplacedDocument->initializeForTiledRendering({});
    utl::TempFileNamed aReplacedDeck(u"", true, u".odp");
    aReplacedDeck.EnableKillingFile();
    CPPUNIT_ASSERT(pReplacedDocument->exportPages({}, aReplacedDeck.GetURL()));

    loadFromURL(m_directories.getURLFromSrc(gSlideImportDataDir, u"slide-import-target.odp"));
    SdXImpressDocument* pXImpressDocument = dynamic_cast<SdXImpressDocument*>(mxComponent.get());
    CPPUNIT_ASSERT(pXImpressDocument);
    pXImpressDocument->initializeForTiledRendering({});
    SdDrawDocument* pDoc = pXImpressDocument->GetDoc();

    CPPUNIT_ASSERT(pXImpressDocument->insertPagesFromFile(
        aOneSlide.GetURL(), "{\"at\":1,\"link\":true,\"source\":\"Q3 deck.odp\"}"_ostr));
    const sd::SlideLinkRecord* pLinked = findSlideLink(*pDoc, 1);
    CPPUNIT_ASSERT(pLinked);
    CPPUNIT_ASSERT_EQUAL(u"Q3 deck.odp"_ustr, pLinked->maSource);
    CPPUNIT_ASSERT_EQUAL(OUString(), pLinked->maName);
    CPPUNIT_ASSERT_EQUAL(u"{33333333-3333-3333-3333-333333333333}"_ustr, pLinked->maSourceId);

    // The slide moved to the front of the source, and the page reads it there and stays nameless.
    CPPUNIT_ASSERT_EQUAL(static_cast<sal_Int32>(1),
                         pXImpressDocument->refreshSlideLinks(u"Q3 deck.odp"_ustr,
                                                              aMovedDeck.GetURL(),
                                                              u"2022-02-02T00:00:00Z"_ustr));
    CPPUNIT_ASSERT_EQUAL(u"Source three, revised"_ustr, getSlideText(*pDoc, 1));
    const sd::SlideLinkRecord* pMoved = findSlideLink(*pDoc, 1);
    CPPUNIT_ASSERT(pMoved);
    CPPUNIT_ASSERT_EQUAL(OUString(), pMoved->maName);
    CPPUNIT_ASSERT_EQUAL(u"{33333333-3333-3333-3333-333333333333}"_ustr, pMoved->maSourceId);

    // The slide the page came from is gone from the source, and the slides standing in its place
    // are other slides. The page keeps the content it holds, and the slide it holds is reported.
    std::vector<OString> aNotUpdated;
    CPPUNIT_ASSERT_EQUAL(static_cast<sal_Int32>(0),
                         pXImpressDocument->refreshSlideLinks(u"Q3 deck.odp"_ustr,
                                                              aReplacedDeck.GetURL(),
                                                              u"2023-03-03T00:00:00Z"_ustr,
                                                              &aNotUpdated));
    CPPUNIT_ASSERT_EQUAL(u"Source three, revised"_ustr, getSlideText(*pDoc, 1));
    pMoved = findSlideLink(*pDoc, 1);
    CPPUNIT_ASSERT(pMoved);
    CPPUNIT_ASSERT_EQUAL(u"2022-02-02T00:00:00Z"_ustr, pMoved->maLastModifiedTime);

    // The slide that was left alone is reported, so the user can be told which one it was.
    CPPUNIT_ASSERT_EQUAL(static_cast<size_t>(1), aNotUpdated.size());
    CPPUNIT_ASSERT_EQUAL(pDoc->GetSdPage(1, PageKind::Standard)->GetGuid().getString(),
                         aNotUpdated[0]);
}

CPPUNIT_TEST_FIXTURE(SdTiledRenderingTest, testSlideLinkModifiedTimeRoundtrip)
{
    loadFromURL(m_directories.getURLFromSrc(gSlideImportDataDir, u"slide-import-target.odp"));
    SdXImpressDocument* pXImpressDocument = dynamic_cast<SdXImpressDocument*>(mxComponent.get());
    CPPUNIT_ASSERT(pXImpressDocument);
    SdDrawDocument* pDoc = pXImpressDocument->GetDoc();

    const OUString aSourceUrl
        = m_directories.getURLFromSrc(gSlideImportDataDir, u"slide-import-source.odp");
    CPPUNIT_ASSERT(pXImpressDocument->insertPagesFromFile(
        aSourceUrl, "{\"slides\":[0],\"at\":1,\"link\":true,\"source\":\"Q3 deck.odp\","
                    "\"lastModifiedTime\":\"2020-09-13T12:26:40Z\"}"_ostr));
    const sd::SlideLinkRecord* pLinked = findSlideLink(*pDoc, 1);
    CPPUNIT_ASSERT(pLinked);
    CPPUNIT_ASSERT_EQUAL(u"2020-09-13T12:26:40Z"_ustr, pLinked->maLastModifiedTime);

    // The time the source was last modified survives a save to ODF and the load back.
    saveAndReload(TestFilter::ODP);
    SdXImpressDocument* pReloaded = dynamic_cast<SdXImpressDocument*>(mxComponent.get());
    CPPUNIT_ASSERT(pReloaded);
    pLinked = findSlideLink(*pReloaded->GetDoc(), 1);
    CPPUNIT_ASSERT(pLinked);
    CPPUNIT_ASSERT_EQUAL(u"2020-09-13T12:26:40Z"_ustr, pLinked->maLastModifiedTime);
}

CPPUNIT_TEST_FIXTURE(SdTiledRenderingTest, testSlideLinkNameRoundtrip)
{
    loadFromURL(m_directories.getURLFromSrc(gSlideImportDataDir, u"slide-import-target.odp"));
    SdXImpressDocument* pXImpressDocument = dynamic_cast<SdXImpressDocument*>(mxComponent.get());
    CPPUNIT_ASSERT(pXImpressDocument);
    SdDrawDocument* pDoc = pXImpressDocument->GetDoc();

    const OUString aSourceUrl
        = m_directories.getURLFromSrc(gSlideImportDataDir, u"slide-import-source.odp");
    CPPUNIT_ASSERT(pXImpressDocument->insertPagesFromFile(
        aSourceUrl, "{\"slides\":[0],\"at\":1,\"link\":true,\"source\":\"Q3 deck.odp\"}"_ostr));

    // The link records the name of its source slide, which holds characters a reference would
    // have to escape.
    const sd::SlideLinkRecord* pLinked = findSlideLink(*pDoc, 1);
    CPPUNIT_ASSERT(pLinked);
    sd::SlideLinkRecord aRenamed = *pLinked;
    aRenamed.maName = u"Q3 #1 100%"_ustr;
    CPPUNIT_ASSERT(pDoc->GetSlideLinkManager().Set({ aRenamed }, OUString()));

    // Both the source document and the slide name come back as they were.
    saveAndReload(TestFilter::ODP);
    SdXImpressDocument* pReloaded = dynamic_cast<SdXImpressDocument*>(mxComponent.get());
    CPPUNIT_ASSERT(pReloaded);
    pLinked = findSlideLink(*pReloaded->GetDoc(), 1);
    CPPUNIT_ASSERT(pLinked);
    CPPUNIT_ASSERT_EQUAL(u"Q3 deck.odp"_ustr, pLinked->maSource);
    CPPUNIT_ASSERT_EQUAL(u"Q3 #1 100%"_ustr, pLinked->maName);
}

CPPUNIT_TEST_FIXTURE(SdTiledRenderingTest, testSlideLinkRefresh)
{
    loadFromURL(m_directories.getURLFromSrc(gSlideImportDataDir, u"slide-import-target.odp"));
    SdXImpressDocument* pXImpressDocument = dynamic_cast<SdXImpressDocument*>(mxComponent.get());
    CPPUNIT_ASSERT(pXImpressDocument);
    pXImpressDocument->initializeForTiledRendering({});
    SdDrawDocument* pDoc = pXImpressDocument->GetDoc();

    // One slide of the source deck is inserted as a link and the same slide as a plain copy.
    const OUString aSourceUrl
        = m_directories.getURLFromSrc(gSlideImportDataDir, u"slide-import-source.odp");
    CPPUNIT_ASSERT(pXImpressDocument->insertPagesFromFile(
        aSourceUrl, "{\"slides\":[0],\"at\":1,\"link\":true,\"source\":\"Q3 deck.odp\"}"_ostr));
    CPPUNIT_ASSERT(pXImpressDocument->insertPagesFromFile(
        aSourceUrl, "{\"slides\":[0],\"at\":2,\"source\":\"Q3 deck.odp\"}"_ostr));

    // The linked slide is given a name of its own, so that keeping the name of the slide in this
    // document rather than the name of the slide it came from is what the refresh has to do.
    pDoc->GetSdPage(1, PageKind::Standard)->SetName(u"Q3 numbers"_ustr);
    const int nParts = pXImpressDocument->getParts();
    CPPUNIT_ASSERT_EQUAL(u"Source title"_ustr, getSlideText(*pDoc, 1));

    SfxUndoManager* pUndoManager = pDoc->GetDocSh()->GetUndoManager();
    const size_t nUndoActions = pUndoManager->GetUndoActionCount();

    // The source deck changed, and the file staged for the refresh holds the changed slides.
    const OUString aChangedUrl
        = m_directories.getURLFromSrc(gSlideImportDataDir, u"slide-link-source-changed.odp");
    CPPUNIT_ASSERT_EQUAL(static_cast<sal_Int32>(1),
                         pXImpressDocument->refreshSlideLinks(u"Q3 deck.odp"_ustr, aChangedUrl,
                                                              u"2021-01-01T00:00:00Z"_ustr));

    // The linked slide shows the new content, and it kept its position, its name and its link.
    CPPUNIT_ASSERT_EQUAL(u"Source title, revised"_ustr, getSlideText(*pDoc, 1));
    CPPUNIT_ASSERT_EQUAL(nParts, pXImpressDocument->getParts());
    CPPUNIT_ASSERT_EQUAL(u"Q3 numbers"_ustr, pDoc->GetSdPage(1, PageKind::Standard)->GetName());
    const sd::SlideLinkRecord* pLinked = findSlideLink(*pDoc, 1);
    CPPUNIT_ASSERT(pLinked);
    CPPUNIT_ASSERT_EQUAL(u"Q3 deck.odp"_ustr, pLinked->maSource);
    CPPUNIT_ASSERT_EQUAL(u"SourceA"_ustr, pLinked->maName);
    // The refreshed link records the source time the refresh was given.
    CPPUNIT_ASSERT_EQUAL(u"2021-01-01T00:00:00Z"_ustr, pLinked->maLastModifiedTime);

    // The plain copy of the same slide belongs to no source and keeps what it holds.
    CPPUNIT_ASSERT_EQUAL(u"Source title"_ustr, getSlideText(*pDoc, 2));

    // The whole refresh is one undo step, and undoing it brings the old content back with the link.
    CPPUNIT_ASSERT_EQUAL(nUndoActions + 1, pUndoManager->GetUndoActionCount());
    pUndoManager->Undo();
    CPPUNIT_ASSERT_EQUAL(u"Source title"_ustr, getSlideText(*pDoc, 1));
    CPPUNIT_ASSERT_EQUAL(nParts, pXImpressDocument->getParts());
    CPPUNIT_ASSERT_EQUAL(u"Q3 numbers"_ustr, pDoc->GetSdPage(1, PageKind::Standard)->GetName());
    pLinked = findSlideLink(*pDoc, 1);
    CPPUNIT_ASSERT(pLinked);
    CPPUNIT_ASSERT_EQUAL(u"Q3 deck.odp"_ustr, pLinked->maSource);
    CPPUNIT_ASSERT_EQUAL(u"SourceA"_ustr, pLinked->maName);

    // A source no page of this document is linked to refreshes nothing at all.
    CPPUNIT_ASSERT_EQUAL(static_cast<sal_Int32>(-1),
                         pXImpressDocument->refreshSlideLinks(u"Other deck.odp"_ustr, aChangedUrl,
                                                              OUString()));

    // The slides are read from a local file, so a location that would have to be fetched is
    // refused.
    CPPUNIT_ASSERT_EQUAL(static_cast<sal_Int32>(-1),
                         pXImpressDocument->refreshSlideLinks(u"Q3 deck.odp"_ustr,
                                                              u"https://example.com/deck.odp"_ustr,
                                                              OUString()));

    // A file that holds no slide the linked page records leaves that slide as it is, and a refresh
    // that changes nothing is no undo step of its own.
    CPPUNIT_ASSERT_EQUAL(
        static_cast<sal_Int32>(0),
        pXImpressDocument->refreshSlideLinks(
            u"Q3 deck.odp"_ustr,
            m_directories.getURLFromSrc(gSlideImportDataDir, u"slide-import-target.odp"),
            OUString()));
    CPPUNIT_ASSERT_EQUAL(u"Source title"_ustr, getSlideText(*pDoc, 1));
    CPPUNIT_ASSERT_EQUAL(nUndoActions, pUndoManager->GetUndoActionCount());
}

CPPUNIT_TEST_FIXTURE(SdTiledRenderingTest, testSlideLinkRefreshOnePage)
{
    loadFromURL(m_directories.getURLFromSrc(gSlideImportDataDir, u"slide-import-target.odp"));
    SdXImpressDocument* pXImpressDocument = dynamic_cast<SdXImpressDocument*>(mxComponent.get());
    CPPUNIT_ASSERT(pXImpressDocument);
    pXImpressDocument->initializeForTiledRendering({});
    SdDrawDocument* pDoc = pXImpressDocument->GetDoc();

    // Two slides of one source are inserted as links, in front of the page the document had.
    const OUString aSourceUrl
        = m_directories.getURLFromSrc(gSlideImportDataDir, u"slide-import-source.odp");
    CPPUNIT_ASSERT(pXImpressDocument->insertPagesFromFile(
        aSourceUrl, "{\"slides\":[0,1],\"at\":0,\"link\":true,\"source\":\"Q3 deck.odp\"}"_ostr));
    const OUString aFirstId = pDoc->GetSdPage(0, PageKind::Standard)->GetGuid().getOUString();
    const OUString aSecondId = pDoc->GetSdPage(1, PageKind::Standard)->GetGuid().getOUString();

    // The source deck changed. Reading the second page alone leaves the first one the page it is,
    // with the content and the time it holds, and reads the second one again: a refreshed page is
    // the page read for it, so it holds a new identifier and the time of this read.
    const OUString aChangedUrl
        = m_directories.getURLFromSrc(gSlideImportDataDir, u"slide-link-source-changed.odp");
    CPPUNIT_ASSERT_EQUAL(static_cast<sal_Int32>(1),
                         pXImpressDocument->refreshSlideLink(
                             u"slide"_ustr, aSecondId, u"Q3 deck.odp"_ustr, aChangedUrl,
                             u"2021-01-01T00:00:00Z"_ustr, OUString()));
    CPPUNIT_ASSERT_EQUAL(aFirstId, getSlideId(*pDoc, 0));
    CPPUNIT_ASSERT_EQUAL(u"Source title"_ustr, getSlideText(*pDoc, 0));
    const sd::SlideLinkRecord* pFirst = findSlideLink(*pDoc, 0);
    CPPUNIT_ASSERT(pFirst);
    CPPUNIT_ASSERT_EQUAL(OUString(), pFirst->maLastModifiedTime);
    CPPUNIT_ASSERT(aSecondId != getSlideId(*pDoc, 1));
    const sd::SlideLinkRecord* pSecond = findSlideLink(*pDoc, 1);
    CPPUNIT_ASSERT(pSecond);
    CPPUNIT_ASSERT_EQUAL(u"2021-01-01T00:00:00Z"_ustr, pSecond->maLastModifiedTime);

    // A page that is not linked to the source, and an identifier that names no page, refresh
    // nothing.
    CPPUNIT_ASSERT_EQUAL(static_cast<sal_Int32>(-1),
                         pXImpressDocument->refreshSlideLink(u"slide"_ustr, getSlideId(*pDoc, 2),
                                                             u"Q3 deck.odp"_ustr, aChangedUrl,
                                                             OUString(), OUString()));
    CPPUNIT_ASSERT_EQUAL(static_cast<sal_Int32>(-1),
                         pXImpressDocument->refreshSlideLink(
                             u"slide"_ustr, u"{00000000-0000-0000-0000-000000000000}"_ustr,
                             u"Q3 deck.odp"_ustr, aChangedUrl, OUString(), OUString()));
}

CPPUNIT_TEST_FIXTURE(SdTiledRenderingTest, testSlideLinkRefreshKeepsSections)
{
    loadFromURL(m_directories.getURLFromSrc(gSlideImportDataDir, u"slide-import-target.odp"));
    SdXImpressDocument* pXImpressDocument = dynamic_cast<SdXImpressDocument*>(mxComponent.get());
    CPPUNIT_ASSERT(pXImpressDocument);
    pXImpressDocument->initializeForTiledRendering({});
    SdDrawDocument* pDoc = pXImpressDocument->GetDoc();

    // Two slides of one source are inserted as links, so a refresh reads them as one run of pages.
    const OUString aSourceUrl
        = m_directories.getURLFromSrc(gSlideImportDataDir, u"slide-import-source.odp");
    CPPUNIT_ASSERT(pXImpressDocument->insertPagesFromFile(
        aSourceUrl, "{\"slides\":[0,1],\"at\":0,\"link\":true,\"source\":\"Q3 deck.odp\"}"_ostr));

    // A section starts on each of the two linked slides.
    sd::SlideSectionManager& rSections = pDoc->GetSectionManager();
    rSections.AddSection(0, u"Opening"_ustr);
    rSections.AddSection(1, u"Details"_ustr);
    CPPUNIT_ASSERT_EQUAL(sal_Int32(2), rSections.GetSectionCount());

    // Both linked slides are refreshed together, and every section still starts on the slide it
    // did.
    CPPUNIT_ASSERT_EQUAL(
        static_cast<sal_Int32>(2),
        pXImpressDocument->refreshSlideLinks(
            u"Q3 deck.odp"_ustr,
            m_directories.getURLFromSrc(gSlideImportDataDir, u"slide-link-source-changed.odp"),
            OUString()));
    CPPUNIT_ASSERT_EQUAL(u"Source title, revised"_ustr, getSlideText(*pDoc, 0));
    CPPUNIT_ASSERT_EQUAL(sal_Int32(2), rSections.GetSectionCount());
    CPPUNIT_ASSERT_EQUAL(u"Opening"_ustr, rSections.GetSection(0).maName);
    CPPUNIT_ASSERT_EQUAL(sal_Int32(0), rSections.GetSection(0).mnStartIndex);
    CPPUNIT_ASSERT_EQUAL(u"Details"_ustr, rSections.GetSection(1).maName);
    CPPUNIT_ASSERT_EQUAL(sal_Int32(1), rSections.GetSection(1).mnStartIndex);

    // The slide that starts the second section is refreshed alone, and the section still starts
    // on it.
    const OUString aSecondId = getSlideId(*pDoc, 1);
    CPPUNIT_ASSERT_EQUAL(
        static_cast<sal_Int32>(1),
        pXImpressDocument->refreshSlideLink(
            u"slide"_ustr, aSecondId, u"Q3 deck.odp"_ustr,
            m_directories.getURLFromSrc(gSlideImportDataDir, u"slide-link-source-changed.odp"),
            OUString(), OUString()));
    CPPUNIT_ASSERT(aSecondId != getSlideId(*pDoc, 1));
    CPPUNIT_ASSERT_EQUAL(sal_Int32(2), rSections.GetSectionCount());
    CPPUNIT_ASSERT_EQUAL(sal_Int32(0), rSections.GetSection(0).mnStartIndex);
    CPPUNIT_ASSERT_EQUAL(sal_Int32(1), rSections.GetSection(1).mnStartIndex);
    CPPUNIT_ASSERT_EQUAL(sal_Int32(2), rSections.GetSectionIndexForSlide(2) + 1);
}

// A linked section stays linked when a slide of it is refreshed in place, and when that refresh is
// undone
CPPUNIT_TEST_FIXTURE(SdTiledRenderingTest, testSlideLinkRefreshKeepsSectionLink)
{
    loadFromURL(m_directories.getURLFromSrc(gSlideImportDataDir, u"slide-import-target.odp"));
    SdXImpressDocument* pXImpressDocument = dynamic_cast<SdXImpressDocument*>(mxComponent.get());
    CPPUNIT_ASSERT(pXImpressDocument);
    pXImpressDocument->initializeForTiledRendering({});
    SdDrawDocument* pDoc = pXImpressDocument->GetDoc();

    const OUString aSourceUrl
        = m_directories.getURLFromSrc(gSlideImportDataDir, u"slide-import-source.odp");
    CPPUNIT_ASSERT(pXImpressDocument->insertPagesFromFile(
        aSourceUrl, "{\"slides\":[0,1],\"at\":0,\"link\":true,\"source\":\"Q3 deck.odp\"}"_ostr));

    // The two linked slides make up the first section.
    sd::SlideSectionManager& rSections = pDoc->GetSectionManager();
    rSections.AddSection(0, u"Q3"_ustr);
    rSections.AddSection(2, u"Own slides"_ustr);
    sd::SlideLinkRecord aLink;
    aLink.meKind = sd::SlideLinkKind::Section;
    aLink.maId = rSections.GetSection(0).maId;
    aLink.maSource = u"Q3 deck.odp"_ustr;
    aLink.maSourceId = u"{6A4F0F6E-2B6C-4B47-9F43-7C3C1D2E5A10}"_ustr;
    aLink.maName = u"Q3"_ustr;
    aLink.maSlides = rSections.GetSectionPageGuids(0);
    CPPUNIT_ASSERT(pDoc->GetSlideLinkManager().Set({ aLink }, OUString()));

    CPPUNIT_ASSERT_EQUAL(
        static_cast<sal_Int32>(1),
        pXImpressDocument->refreshSlideLink(
            u"slide"_ustr, getSlideId(*pDoc, 0), u"Q3 deck.odp"_ustr,
            m_directories.getURLFromSrc(gSlideImportDataDir, u"slide-link-source-changed.odp"),
            OUString(), OUString()));
    CPPUNIT_ASSERT_EQUAL(u"Source title, revised"_ustr, getSlideText(*pDoc, 0));
    CPPUNIT_ASSERT(findSectionLink(*pDoc, 0));

    pXImpressDocument->GetDocShell()->GetUndoManager()->Undo();
    CPPUNIT_ASSERT_EQUAL(u"Source title"_ustr, getSlideText(*pDoc, 0));
    CPPUNIT_ASSERT(findSectionLink(*pDoc, 0));
}

// Slides inserted as a linked section go in as a section of their own, which the link list reports
// with its source section and its slides, and the whole insert is one undo step
CPPUNIT_TEST_FIXTURE(SdTiledRenderingTest, testSlideImportLinkSection)
{
    loadFromURL(m_directories.getURLFromSrc(gSlideImportDataDir, u"slide-import-target.odp"));
    SdXImpressDocument* pXImpressDocument = dynamic_cast<SdXImpressDocument*>(mxComponent.get());
    CPPUNIT_ASSERT(pXImpressDocument);
    pXImpressDocument->initializeForTiledRendering({});
    SdDrawDocument* pDoc = pXImpressDocument->GetDoc();

    // The slides go in at the end of the deck, after the two slides of the document.
    const OUString aSourceUrl
        = m_directories.getURLFromSrc(gSlideImportDataDir, u"slide-import-sections.odp");
    CPPUNIT_ASSERT(pXImpressDocument->insertPagesFromFile(
        aSourceUrl, "{\"slides\":[0,1],\"at\":2,\"link\":true,\"source\":\"Q3 deck.odp\","
                    "\"lastModifiedTime\":\"2026-10-20T09:15:00Z\","
                    "\"as\":\"section\",\"sourceId\":\"{D2A46A4F-3C82-4E7B-A6B3-9F1E5C0D7A21}\","
                    "\"sourceName\":\"Opening\"}"_ostr));
    CPPUNIT_ASSERT_EQUAL(sal_uInt16(4), pDoc->GetSdPageCount(PageKind::Standard));
    CPPUNIT_ASSERT_EQUAL(u"TargetOne"_ustr, pDoc->GetSdPage(0, PageKind::Standard)->GetName());

    sd::SlideSectionManager& rSections = pDoc->GetSectionManager();
    CPPUNIT_ASSERT_EQUAL(sal_Int32(1), rSections.GetSectionCount());
    CPPUNIT_ASSERT_EQUAL(sal_Int32(2), rSections.GetSection(0).mnStartIndex);
    CPPUNIT_ASSERT_EQUAL(u"Opening"_ustr, rSections.GetSection(0).maName);

    // The section comes first, then each of its slides under it.
    const std::vector<boost::property_tree::ptree> aLinks = readLinkList(*pXImpressDocument);
    CPPUNIT_ASSERT_EQUAL(static_cast<size_t>(3), aLinks.size());
    const boost::property_tree::ptree& rLinked = aLinks[0];
    const std::string aSectionId(
        OUStringToOString(rSections.GetSection(0).maId, RTL_TEXTENCODING_UTF8));
    CPPUNIT_ASSERT_EQUAL(std::string("section"), rLinked.get<std::string>("unit"));
    CPPUNIT_ASSERT_EQUAL(aSectionId, rLinked.get<std::string>("id"));
    CPPUNIT_ASSERT_EQUAL(std::string(), rLinked.get<std::string>("parent"));
    CPPUNIT_ASSERT_EQUAL(std::string("Q3 deck.odp"), rLinked.get<std::string>("source"));
    CPPUNIT_ASSERT_EQUAL(std::string("{D2A46A4F-3C82-4E7B-A6B3-9F1E5C0D7A21}"),
                         rLinked.get<std::string>("sourceId"));
    CPPUNIT_ASSERT_EQUAL(std::string("Opening"), rLinked.get<std::string>("name"));
    CPPUNIT_ASSERT_EQUAL(std::string("2026-10-20T09:15:00Z"),
                         rLinked.get<std::string>("lastModifiedTime"));

    // The section spans the pages it holds here, and each slide of it names the page it is here,
    // the section it is under and the source slide it was read from.
    std::vector<std::string> aSlides;
    for (const auto& rSlide : rLinked.get_child("slides"))
        aSlides.push_back(rSlide.second.get_value<std::string>());
    CPPUNIT_ASSERT_EQUAL(static_cast<size_t>(2), aSlides.size());
    for (sal_uInt16 i = 0; i < 2; ++i)
    {
        const std::string aPageId(
            OUStringToOString(getSlideId(*pDoc, 2 + i), RTL_TEXTENCODING_ASCII_US));
        CPPUNIT_ASSERT_EQUAL(aPageId, aSlides[i]);
        CPPUNIT_ASSERT_EQUAL(std::string("slide"), aLinks[1 + i].get<std::string>("unit"));
        CPPUNIT_ASSERT_EQUAL(aPageId, aLinks[1 + i].get<std::string>("id"));
        CPPUNIT_ASSERT_EQUAL(aSectionId, aLinks[1 + i].get<std::string>("parent"));
        const sd::SlideLinkRecord* pSlide = findSlideLink(*pDoc, 2 + i);
        CPPUNIT_ASSERT(pSlide);
        CPPUNIT_ASSERT_EQUAL(OUStringToOString(pSlide->maSourceId, RTL_TEXTENCODING_UTF8),
                             OString(aLinks[1 + i].get<std::string>("sourceId")));
    }

    pXImpressDocument->GetDocShell()->GetUndoManager()->Undo();
    CPPUNIT_ASSERT_EQUAL(sal_uInt16(2), pDoc->GetSdPageCount(PageKind::Standard));
    CPPUNIT_ASSERT_EQUAL(sal_Int32(0), rSections.GetSectionCount());
    CPPUNIT_ASSERT(readLinks(*pXImpressDocument).get_child("links").empty());

    // Redo gives the section its link back as well.
    pXImpressDocument->GetDocShell()->GetUndoManager()->Redo();
    CPPUNIT_ASSERT(findSectionLink(*pDoc, 0));
}

// Every view learns that the link list changed when a slide goes into the last section, which is
// linked, although no section starts on another slide afterwards
CPPUNIT_TEST_FIXTURE(SdTiledRenderingTest, testSlideImportLinkSectionEditNotifiesViews)
{
    loadFromURL(m_directories.getURLFromSrc(gSlideImportDataDir, u"slide-import-target.odp"));
    SdXImpressDocument* pXImpressDocument = dynamic_cast<SdXImpressDocument*>(mxComponent.get());
    CPPUNIT_ASSERT(pXImpressDocument);
    pXImpressDocument->initializeForTiledRendering({});
    SdDrawDocument* pDoc = pXImpressDocument->GetDoc();
    SdTestViewCallback aView;

    const OUString aSourceUrl
        = m_directories.getURLFromSrc(gSlideImportDataDir, u"slide-import-sections.odp");
    CPPUNIT_ASSERT(pXImpressDocument->insertPagesFromFile(
        aSourceUrl, "{\"slides\":[0,1],\"link\":true,\"source\":\"Q3 deck.odp\","
                    "\"as\":\"section\",\"sourceId\":\"{D2A46A4F-3C82-4E7B-A6B3-9F1E5C0D7A21}\","
                    "\"sourceName\":\"Opening\"}"_ostr));
    CPPUNIT_ASSERT(findSectionLink(*pDoc, 0));
    CPPUNIT_ASSERT(aView.m_nSlideLinksChanged > 0);

    // A new slide at the end of the deck joins the linked section, which is the last one.
    aView.m_nSlideLinksChanged = 0;
    uno::Reference<drawing::XDrawPagesSupplier> xPagesSupplier(mxComponent, uno::UNO_QUERY_THROW);
    xPagesSupplier->getDrawPages()->insertNewByIndex(3);
    CPPUNIT_ASSERT(!findSectionLink(*pDoc, 0));
    CPPUNIT_ASSERT_EQUAL(1, aView.m_nSlideLinksChanged);
}

// A section link with an identifier that names no section of the source inserts nothing
CPPUNIT_TEST_FIXTURE(SdTiledRenderingTest, testSlideImportLinkSectionNeedsSectionIdentifier)
{
    loadFromURL(m_directories.getURLFromSrc(gSlideImportDataDir, u"slide-import-target.odp"));
    SdXImpressDocument* pXImpressDocument = dynamic_cast<SdXImpressDocument*>(mxComponent.get());
    CPPUNIT_ASSERT(pXImpressDocument);
    pXImpressDocument->initializeForTiledRendering({});

    const OUString aSourceUrl
        = m_directories.getURLFromSrc(gSlideImportDataDir, u"slide-import-sections.odp");
    CPPUNIT_ASSERT(!pXImpressDocument->insertPagesFromFile(
        aSourceUrl, "{\"slides\":[0,1],\"link\":true,\"source\":\"Q3 deck.odp\","
                    "\"as\":\"section\",\"sourceId\":\"Opening\"}"_ostr));
    CPPUNIT_ASSERT_EQUAL(sal_uInt16(2),
                         pXImpressDocument->GetDoc()->GetSdPageCount(PageKind::Standard));
}

namespace
{
/// Inserts the first two slides of rSourceUrl before slide nAt, or at the end for -1, as a section
/// linked to the source section "Opening" of "Q3 deck.odp", and returns the identifier of the new
/// section.
OUString insertLinkedSection(SdXImpressDocument& rXImpressDocument, const OUString& rSourceUrl,
                             sal_Int32 nAt = -1)
{
    const sal_Int32 nSlideCount = rXImpressDocument.getParts();
    CPPUNIT_ASSERT(rXImpressDocument.insertPagesFromFile(
        rSourceUrl,
        "{\"slides\":[0,1],\"at\":" + OString::number(nAt)
            + ",\"link\":true,\"source\":\"Q3 deck.odp\","
              "\"lastModifiedTime\":\"2026-10-20T09:15:00Z\","
              "\"as\":\"section\",\"sourceId\":\"{D2A46A4F-3C82-4E7B-A6B3-9F1E5C0D7A21}\","
              "\"sourceName\":\"Opening\"}"));
    const sd::SlideSectionManager& rSections = rXImpressDocument.GetDoc()->GetSectionManager();
    const sal_Int32 nSection
        = rSections.GetSectionIndexForSlide(nAt >= 0 && nAt < nSlideCount ? nAt : nSlideCount);
    CPPUNIT_ASSERT(findSectionLink(*rXImpressDocument.GetDoc(), nSection));
    return rSections.GetSection(nSection).maId;
}

/// The name of the section that slide nSlide of rDoc starts, or an empty string when it starts
/// none.
OUString sectionStartingAt(SdDrawDocument& rDoc, sal_Int32 nSlide)
{
    const sd::SlideSectionManager& rSections = rDoc.GetSectionManager();
    for (sal_Int32 i = 0; i < rSections.GetSectionCount(); ++i)
        if (rSections.GetSection(i).mnStartIndex == nSlide)
            return rSections.GetSection(i).maName;
    return OUString();
}
}

// A linked section goes in where the user asked, in a deck with no sections, and the slides after
// it go into a section of their own. Undo and redo take the slides and the sections together.
CPPUNIT_TEST_FIXTURE(SdTiledRenderingTest, testSlideImportLinkSectionGoesInAtPosition)
{
    loadFromURL(m_directories.getURLFromSrc(gSlideImportDataDir, u"slide-import-target.odp"));
    SdXImpressDocument* pXImpressDocument = dynamic_cast<SdXImpressDocument*>(mxComponent.get());
    CPPUNIT_ASSERT(pXImpressDocument);
    pXImpressDocument->initializeForTiledRendering({});
    SdDrawDocument* pDoc = pXImpressDocument->GetDoc();
    sd::SlideSectionManager& rSections = pDoc->GetSectionManager();
    SfxUndoManager* pUndoManager = pDoc->GetDocSh()->GetUndoManager();
    const size_t nUndoActions = pUndoManager->GetUndoActionCount();

    insertLinkedSection(
        *pXImpressDocument,
        m_directories.getURLFromSrc(gSlideImportDataDir, u"slide-import-sections.odp"), 1);

    CPPUNIT_ASSERT_EQUAL(sal_uInt16(4), pDoc->GetSdPageCount(PageKind::Standard));
    CPPUNIT_ASSERT_EQUAL(u"TargetOne"_ustr, pDoc->GetSdPage(0, PageKind::Standard)->GetName());
    CPPUNIT_ASSERT_EQUAL(u"TargetTwo"_ustr, pDoc->GetSdPage(3, PageKind::Standard)->GetName());
    CPPUNIT_ASSERT_EQUAL(sal_Int32(2), rSections.GetSectionCount());
    CPPUNIT_ASSERT_EQUAL(u"Opening"_ustr, sectionStartingAt(*pDoc, 1));
    CPPUNIT_ASSERT(findSectionLink(*pDoc, rSections.GetSectionIndexForSlide(1)));
    CPPUNIT_ASSERT_EQUAL(SdResId(STR_DEFAULT_SLIDE_SECTION_NAME), sectionStartingAt(*pDoc, 3));

    CPPUNIT_ASSERT_EQUAL(nUndoActions + 1, pUndoManager->GetUndoActionCount());
    pUndoManager->Undo();
    CPPUNIT_ASSERT_EQUAL(sal_uInt16(2), pDoc->GetSdPageCount(PageKind::Standard));
    CPPUNIT_ASSERT_EQUAL(sal_Int32(0), rSections.GetSectionCount());

    pUndoManager->Redo();
    CPPUNIT_ASSERT_EQUAL(sal_uInt16(4), pDoc->GetSdPageCount(PageKind::Standard));
    CPPUNIT_ASSERT_EQUAL(sal_Int32(2), rSections.GetSectionCount());
    CPPUNIT_ASSERT_EQUAL(u"Opening"_ustr, sectionStartingAt(*pDoc, 1));
    CPPUNIT_ASSERT(findSectionLink(*pDoc, rSections.GetSectionIndexForSlide(1)));
    CPPUNIT_ASSERT_EQUAL(SdResId(STR_DEFAULT_SLIDE_SECTION_NAME), sectionStartingAt(*pDoc, 3));
}

// A linked section that goes in before the first slide comes before the section that started
// there, and one that goes in inside a section splits it, so the rest keeps the name of that
// section
CPPUNIT_TEST_FIXTURE(SdTiledRenderingTest, testSlideImportLinkSectionSplitsSection)
{
    const OUString aSourceUrl
        = m_directories.getURLFromSrc(gSlideImportDataDir, u"slide-import-sections.odp");
    {
        loadFromURL(m_directories.getURLFromSrc(gSlideImportDataDir, u"slide-import-target.odp"));
        SdXImpressDocument* pXImpressDocument
            = dynamic_cast<SdXImpressDocument*>(mxComponent.get());
        CPPUNIT_ASSERT(pXImpressDocument);
        pXImpressDocument->initializeForTiledRendering({});
        SdDrawDocument* pDoc = pXImpressDocument->GetDoc();
        sd::SlideSectionManager& rSections = pDoc->GetSectionManager();
        rSections.AddSection(0, u"First"_ustr);
        rSections.AddSection(1, u"Second"_ustr);

        insertLinkedSection(*pXImpressDocument, aSourceUrl, 0);

        CPPUNIT_ASSERT_EQUAL(sal_Int32(3), rSections.GetSectionCount());
        CPPUNIT_ASSERT_EQUAL(u"Opening"_ustr, sectionStartingAt(*pDoc, 0));
        CPPUNIT_ASSERT(findSectionLink(*pDoc, 0));
        CPPUNIT_ASSERT_EQUAL(u"First"_ustr, sectionStartingAt(*pDoc, 2));
        CPPUNIT_ASSERT_EQUAL(u"TargetOne"_ustr, pDoc->GetSdPage(2, PageKind::Standard)->GetName());
        CPPUNIT_ASSERT_EQUAL(u"Second"_ustr, sectionStartingAt(*pDoc, 3));
        CPPUNIT_ASSERT_EQUAL(u"TargetTwo"_ustr, pDoc->GetSdPage(3, PageKind::Standard)->GetName());
    }
    {
        loadFromURL(m_directories.getURLFromSrc(gSlideImportDataDir, u"slide-import-target.odp"));
        SdXImpressDocument* pXImpressDocument
            = dynamic_cast<SdXImpressDocument*>(mxComponent.get());
        CPPUNIT_ASSERT(pXImpressDocument);
        pXImpressDocument->initializeForTiledRendering({});
        SdDrawDocument* pDoc = pXImpressDocument->GetDoc();
        sd::SlideSectionManager& rSections = pDoc->GetSectionManager();
        rSections.AddSection(0, u"First"_ustr);

        insertLinkedSection(*pXImpressDocument, aSourceUrl, 1);

        CPPUNIT_ASSERT_EQUAL(sal_Int32(3), rSections.GetSectionCount());
        CPPUNIT_ASSERT_EQUAL(u"First"_ustr, sectionStartingAt(*pDoc, 0));
        CPPUNIT_ASSERT_EQUAL(sal_Int32(1), rSections.GetSectionSlideCount(0));
        CPPUNIT_ASSERT_EQUAL(u"Opening"_ustr, sectionStartingAt(*pDoc, 1));
        CPPUNIT_ASSERT(findSectionLink(*pDoc, 1));
        CPPUNIT_ASSERT_EQUAL(u"First"_ustr, sectionStartingAt(*pDoc, 3));
        CPPUNIT_ASSERT_EQUAL(u"TargetTwo"_ustr, pDoc->GetSdPage(3, PageKind::Standard)->GetName());
    }
}

// A section link reads every slide by the identifier of its source slide, so an insert that links
// the pages to positions inserts nothing
CPPUNIT_TEST_FIXTURE(SdTiledRenderingTest, testSlideImportLinkSectionNeedsLinkedSlides)
{
    loadFromURL(m_directories.getURLFromSrc(gSlideImportDataDir, u"slide-import-target.odp"));
    SdXImpressDocument* pXImpressDocument = dynamic_cast<SdXImpressDocument*>(mxComponent.get());
    CPPUNIT_ASSERT(pXImpressDocument);
    pXImpressDocument->initializeForTiledRendering({});
    SdDrawDocument* pDoc = pXImpressDocument->GetDoc();

    const OUString aSourceUrl
        = m_directories.getURLFromSrc(gSlideImportDataDir, u"slide-import-sections.odp");
    CPPUNIT_ASSERT(!pXImpressDocument->insertPagesFromFile(
        aSourceUrl, "{\"slides\":[0,1],\"link\":true,\"source\":\"Q3 deck.odp\","
                    "\"sourcePositions\":[1,2],\"as\":\"section\","
                    "\"sourceId\":\"{D2A46A4F-3C82-4E7B-A6B3-9F1E5C0D7A21}\"}"_ostr));
    CPPUNIT_ASSERT_EQUAL(sal_uInt16(2), pDoc->GetSdPageCount(PageKind::Standard));
}

// A linked section read from a file reaches the views as unlinked when a slide is inserted into it
CPPUNIT_TEST_FIXTURE(SdTiledRenderingTest, testSlideImportLinkSectionLoadedEditNotifiesViews)
{
    loadFromURL(m_directories.getURLFromSrc(gSlideImportDataDir, u"slide-import-target.odp"));
    SdXImpressDocument* pXImpressDocument = dynamic_cast<SdXImpressDocument*>(mxComponent.get());
    CPPUNIT_ASSERT(pXImpressDocument);
    pXImpressDocument->initializeForTiledRendering({});
    insertLinkedSection(
        *pXImpressDocument,
        m_directories.getURLFromSrc(gSlideImportDataDir, u"slide-import-sections.odp"));

    saveAndReload(TestFilter::ODP);
    pXImpressDocument = dynamic_cast<SdXImpressDocument*>(mxComponent.get());
    CPPUNIT_ASSERT(pXImpressDocument);
    pXImpressDocument->initializeForTiledRendering({});
    SdDrawDocument* pDoc = pXImpressDocument->GetDoc();
    CPPUNIT_ASSERT(findSectionLink(*pDoc, 0));
    SdTestViewCallback aView;

    uno::Reference<drawing::XDrawPagesSupplier> xPagesSupplier(mxComponent, uno::UNO_QUERY_THROW);
    xPagesSupplier->getDrawPages()->insertNewByIndex(3);
    CPPUNIT_ASSERT(!findSectionLink(*pDoc, 0));
    CPPUNIT_ASSERT(aView.m_nSlideLinksChanged > 0);
}

// Slides that make up a source section and are not linked go in as a plain section with the name of
// the source section, and the slides and the section are one undo step
CPPUNIT_TEST_FIXTURE(SdTiledRenderingTest, testSlideImportSectionWithoutLink)
{
    loadFromURL(m_directories.getURLFromSrc(gSlideImportDataDir, u"slide-import-target.odp"));
    SdXImpressDocument* pXImpressDocument = dynamic_cast<SdXImpressDocument*>(mxComponent.get());
    CPPUNIT_ASSERT(pXImpressDocument);
    pXImpressDocument->initializeForTiledRendering({});
    SdDrawDocument* pDoc = pXImpressDocument->GetDoc();
    sd::SlideSectionManager& rSections = pDoc->GetSectionManager();
    SfxUndoManager* pUndoManager = pDoc->GetDocSh()->GetUndoManager();
    const size_t nUndoActions = pUndoManager->GetUndoActionCount();

    CPPUNIT_ASSERT(pXImpressDocument->insertPagesFromFile(
        m_directories.getURLFromSrc(gSlideImportDataDir, u"slide-import-sections.odp"),
        "{\"slides\":[0,1],\"at\":1,\"as\":\"section\","
        "\"sourceId\":\"{D2A46A4F-3C82-4E7B-A6B3-9F1E5C0D7A21}\","
        "\"sourceName\":\"Opening\"}"_ostr));

    CPPUNIT_ASSERT_EQUAL(sal_uInt16(4), pDoc->GetSdPageCount(PageKind::Standard));
    CPPUNIT_ASSERT_EQUAL(sal_Int32(2), rSections.GetSectionCount());
    CPPUNIT_ASSERT_EQUAL(u"Opening"_ustr, sectionStartingAt(*pDoc, 1));
    CPPUNIT_ASSERT_EQUAL(sal_Int32(2), rSections.GetSectionSlideCount(0));
    CPPUNIT_ASSERT(!findSectionLink(*pDoc, 0));
    CPPUNIT_ASSERT_EQUAL(SdResId(STR_DEFAULT_SLIDE_SECTION_NAME), sectionStartingAt(*pDoc, 3));
    for (sal_uInt16 nSlide = 1; nSlide < 3; ++nSlide)
        CPPUNIT_ASSERT(!findSlideLink(*pDoc, nSlide));
    CPPUNIT_ASSERT(readLinks(*pXImpressDocument).get_child("links").empty());

    CPPUNIT_ASSERT_EQUAL(nUndoActions + 1, pUndoManager->GetUndoActionCount());
    pUndoManager->Undo();
    CPPUNIT_ASSERT_EQUAL(sal_uInt16(2), pDoc->GetSdPageCount(PageKind::Standard));
    CPPUNIT_ASSERT_EQUAL(sal_Int32(0), rSections.GetSectionCount());

    pUndoManager->Redo();
    CPPUNIT_ASSERT_EQUAL(sal_uInt16(4), pDoc->GetSdPageCount(PageKind::Standard));
    CPPUNIT_ASSERT_EQUAL(u"Opening"_ustr, sectionStartingAt(*pDoc, 1));
    CPPUNIT_ASSERT_EQUAL(SdResId(STR_DEFAULT_SLIDE_SECTION_NAME), sectionStartingAt(*pDoc, 3));
}

namespace
{
/// Writes the slides rPages of the presentation xComponent out to a file of its own at rFileUrl,
/// the way a source document writes out the slides another document reads.
void exportSlides(const uno::Reference<lang::XComponent>& xComponent,
                  const std::vector<sal_Int32>& rPages, const OUString& rFileUrl)
{
    SdXImpressDocument* pDocument = dynamic_cast<SdXImpressDocument*>(xComponent.get());
    CPPUNIT_ASSERT(pDocument);
    pDocument->initializeForTiledRendering({});
    CPPUNIT_ASSERT(pDocument->exportPages(rPages, rFileUrl));
}
}

// Slides inserted with the design of their source can be undone and redone, and each step brings
// the slides and their design back
CPPUNIT_TEST_FIXTURE(SdTiledRenderingTest, testSlideImportKeepDesignUndoRedo)
{
    utl::TempFileNamed aSourceDeck(u"", true, u".odp");
    aSourceDeck.EnableKillingFile();
    loadFromURL(
        m_directories.getURLFromSrc(gSlideImportDataDir, u"slide-import-unnamed-source.fodp"));
    exportSlides(mxComponent, { 0, 1 }, aSourceDeck.GetURL());

    loadFromURL(m_directories.getURLFromSrc(gSlideImportDataDir, u"slide-import-target.odp"));
    SdXImpressDocument* pXImpressDocument = dynamic_cast<SdXImpressDocument*>(mxComponent.get());
    CPPUNIT_ASSERT(pXImpressDocument);
    pXImpressDocument->initializeForTiledRendering({});
    SdDrawDocument* pDoc = pXImpressDocument->GetDoc();
    const sal_uInt16 nMasters = pDoc->GetMasterSdPageCount(PageKind::Standard);

    CPPUNIT_ASSERT(pXImpressDocument->insertPagesFromFile(aSourceDeck.GetURL(), "{}"_ostr));
    CPPUNIT_ASSERT_EQUAL(sal_uInt16(4), pDoc->GetSdPageCount(PageKind::Standard));
    const sal_uInt16 nMastersInserted = pDoc->GetMasterSdPageCount(PageKind::Standard);
    CPPUNIT_ASSERT(nMastersInserted > nMasters);

    SfxUndoManager* pUndoManager = pDoc->GetDocSh()->GetUndoManager();
    pUndoManager->Undo();
    CPPUNIT_ASSERT_EQUAL(sal_uInt16(2), pDoc->GetSdPageCount(PageKind::Standard));
    CPPUNIT_ASSERT_EQUAL(nMasters, pDoc->GetMasterSdPageCount(PageKind::Standard));

    pUndoManager->Redo();
    CPPUNIT_ASSERT_EQUAL(sal_uInt16(4), pDoc->GetSdPageCount(PageKind::Standard));
    CPPUNIT_ASSERT_EQUAL(nMastersInserted, pDoc->GetMasterSdPageCount(PageKind::Standard));
    CPPUNIT_ASSERT_EQUAL(u"Source one"_ustr, getSlideText(*pDoc, 2));

    // A second round goes the same way.
    pUndoManager->Undo();
    pUndoManager->Redo();
    CPPUNIT_ASSERT_EQUAL(sal_uInt16(4), pDoc->GetSdPageCount(PageKind::Standard));
}


// An update of a linked section gives it the slides its source section holds now, in source order,
// takes the new name of the source section, and is one undo step
CPPUNIT_TEST_FIXTURE(SdTiledRenderingTest, testSlideLinkUpdateSection)
{
    // The source section holds the first two slides of the source deck, and later the second
    // slide revised, a new slide, and the first slide moved to the end.
    utl::TempFileNamed aSectionDeck(u"", true, u".odp");
    aSectionDeck.EnableKillingFile();
    loadFromURL(
        m_directories.getURLFromSrc(gSlideImportDataDir, u"slide-import-unnamed-source.fodp"));
    exportSlides(mxComponent, { 0, 1 }, aSectionDeck.GetURL());
    utl::TempFileNamed aUpdatedDeck(u"", true, u".odp");
    aUpdatedDeck.EnableKillingFile();
    loadFromURL(
        m_directories.getURLFromSrc(gSlideImportDataDir, u"slide-section-update-source.fodp"));
    exportSlides(mxComponent, {}, aUpdatedDeck.GetURL());

    loadFromURL(m_directories.getURLFromSrc(gSlideImportDataDir, u"slide-import-target.odp"));
    SdXImpressDocument* pXImpressDocument = dynamic_cast<SdXImpressDocument*>(mxComponent.get());
    CPPUNIT_ASSERT(pXImpressDocument);
    pXImpressDocument->initializeForTiledRendering({});
    SdDrawDocument* pDoc = pXImpressDocument->GetDoc();
    const OUString aSectionId = insertLinkedSection(*pXImpressDocument, aSectionDeck.GetURL());

    // The second slide is renamed here with no undo step, which is no edit, so the update replaces
    // it with its revised source slide.
    pDoc->GetSdPage(3, PageKind::Standard)->SetName(u"Edited here"_ustr);

    SfxUndoManager* pUndoManager = pDoc->GetDocSh()->GetUndoManager();
    const size_t nUndoActions = pUndoManager->GetUndoActionCount();

    CPPUNIT_ASSERT_EQUAL(
        static_cast<sal_Int32>(2),
        pXImpressDocument->refreshSlideLink(u"section"_ustr, aSectionId, u"Q3 deck.odp"_ustr,
                                            aUpdatedDeck.GetURL(), u"2026-10-22T10:00:00Z"_ustr,
                                            u"Opening, revised"_ustr));

    CPPUNIT_ASSERT_EQUAL(sal_uInt16(5), pDoc->GetSdPageCount(PageKind::Standard));
    CPPUNIT_ASSERT_EQUAL(u"TargetOne"_ustr, pDoc->GetSdPage(0, PageKind::Standard)->GetName());
    CPPUNIT_ASSERT_EQUAL(u"TargetTwo"_ustr, pDoc->GetSdPage(1, PageKind::Standard)->GetName());
    CPPUNIT_ASSERT_EQUAL(u"Source two, revised"_ustr, getSlideText(*pDoc, 2));
    CPPUNIT_ASSERT_EQUAL(u"Source four"_ustr, getSlideText(*pDoc, 3));
    CPPUNIT_ASSERT_EQUAL(u"Source one"_ustr, getSlideText(*pDoc, 4));

    sd::SlideSectionManager& rSections = pDoc->GetSectionManager();
    CPPUNIT_ASSERT_EQUAL(sal_Int32(1), rSections.GetSectionCount());
    CPPUNIT_ASSERT_EQUAL(aSectionId, rSections.GetSection(0).maId);
    CPPUNIT_ASSERT_EQUAL(sal_Int32(2), rSections.GetSection(0).mnStartIndex);
    CPPUNIT_ASSERT_EQUAL(u"Opening, revised"_ustr, rSections.GetSection(0).maName);
    const sd::SlideLinkRecord* pLink = findSectionLink(*pDoc, 0);
    CPPUNIT_ASSERT(pLink);
    CPPUNIT_ASSERT_EQUAL(u"{D2A46A4F-3C82-4E7B-A6B3-9F1E5C0D7A21}"_ustr, pLink->maSourceId);
    CPPUNIT_ASSERT_EQUAL(u"Opening, revised"_ustr, pLink->maName);
    CPPUNIT_ASSERT_EQUAL(u"2026-10-22T10:00:00Z"_ustr, pLink->maLastModifiedTime);
    CPPUNIT_ASSERT(bool(rSections.GetSectionPageGuids(0) == pLink->maSlides));

    // Each slide of the section is linked to its source slide on its own as well.
    const std::vector<OUString> aSourceGuids = { u"{22222222-2222-2222-2222-222222222222}"_ustr,
                                                 u"{44444444-4444-4444-4444-444444444444}"_ustr,
                                                 u"{11111111-1111-1111-1111-111111111111}"_ustr };
    for (sal_uInt16 i = 0; i < 3; ++i)
    {
        const sd::SlideLinkRecord* pSlide = findSlideLink(*pDoc, 2 + i);
        CPPUNIT_ASSERT(pSlide);
        CPPUNIT_ASSERT_EQUAL(u"Q3 deck.odp"_ustr, pSlide->maSource);
        CPPUNIT_ASSERT_EQUAL(aSourceGuids[i], pSlide->maSourceId);
        CPPUNIT_ASSERT_EQUAL(u"2026-10-22T10:00:00Z"_ustr, pSlide->maLastModifiedTime);
        CPPUNIT_ASSERT_EQUAL(aSectionId, pDoc->GetSlideLinkManager().GetParent(*pSlide));
    }

    // One undo brings the old slides, the old name and the old link back.
    CPPUNIT_ASSERT_EQUAL(nUndoActions + 1, pUndoManager->GetUndoActionCount());
    pUndoManager->Undo();
    CPPUNIT_ASSERT_EQUAL(sal_uInt16(4), pDoc->GetSdPageCount(PageKind::Standard));
    CPPUNIT_ASSERT_EQUAL(u"Source one"_ustr, getSlideText(*pDoc, 2));
    CPPUNIT_ASSERT_EQUAL(u"Source two"_ustr, getSlideText(*pDoc, 3));
    CPPUNIT_ASSERT_EQUAL(u"Opening"_ustr, rSections.GetSection(0).maName);
    pLink = findSectionLink(*pDoc, 0);
    CPPUNIT_ASSERT(pLink);
    CPPUNIT_ASSERT_EQUAL(u"2026-10-20T09:15:00Z"_ustr, pLink->maLastModifiedTime);
    CPPUNIT_ASSERT(findSlideLink(*pDoc, 2));

    // Redo brings the update back with the source design its slides came with.
    pUndoManager->Redo();
    CPPUNIT_ASSERT_EQUAL(sal_uInt16(5), pDoc->GetSdPageCount(PageKind::Standard));
    CPPUNIT_ASSERT_EQUAL(u"Source four"_ustr, getSlideText(*pDoc, 3));
    CPPUNIT_ASSERT_EQUAL(u"Opening, revised"_ustr, rSections.GetSection(0).maName);
    CPPUNIT_ASSERT(findSectionLink(*pDoc, 0));
    CPPUNIT_ASSERT(findSlideLink(*pDoc, 3));
}

// A linked section in the middle of the deck is updated in place: the section after it keeps its
// slides and starts after the fresh ones, and updating twice from one file leaves the masters of
// the source once in the document
CPPUNIT_TEST_FIXTURE(SdTiledRenderingTest, testSlideLinkUpdateSectionInMiddle)
{
    utl::TempFileNamed aSectionDeck(u"", true, u".odp");
    aSectionDeck.EnableKillingFile();
    loadFromURL(
        m_directories.getURLFromSrc(gSlideImportDataDir, u"slide-import-unnamed-source.fodp"));
    exportSlides(mxComponent, { 0, 1 }, aSectionDeck.GetURL());
    utl::TempFileNamed aUpdatedDeck(u"", true, u".odp");
    aUpdatedDeck.EnableKillingFile();
    loadFromURL(
        m_directories.getURLFromSrc(gSlideImportDataDir, u"slide-section-update-source.fodp"));
    exportSlides(mxComponent, {}, aUpdatedDeck.GetURL());

    loadFromURL(m_directories.getURLFromSrc(gSlideImportDataDir, u"slide-import-target.odp"));
    SdXImpressDocument* pXImpressDocument = dynamic_cast<SdXImpressDocument*>(mxComponent.get());
    CPPUNIT_ASSERT(pXImpressDocument);
    pXImpressDocument->initializeForTiledRendering({});
    SdDrawDocument* pDoc = pXImpressDocument->GetDoc();
    const OUString aSectionId
        = insertLinkedSection(*pXImpressDocument, aSectionDeck.GetURL(), /*nAt=*/1);
    sd::SlideSectionManager& rSections = pDoc->GetSectionManager();

    CPPUNIT_ASSERT_EQUAL(
        static_cast<sal_Int32>(2),
        pXImpressDocument->refreshSlideLink(u"section"_ustr, aSectionId, u"Q3 deck.odp"_ustr,
                                            aUpdatedDeck.GetURL(), OUString(), OUString()));
    CPPUNIT_ASSERT_EQUAL(sal_uInt16(5), pDoc->GetSdPageCount(PageKind::Standard));
    CPPUNIT_ASSERT_EQUAL(u"TargetOne"_ustr, pDoc->GetSdPage(0, PageKind::Standard)->GetName());
    CPPUNIT_ASSERT_EQUAL(u"Source two, revised"_ustr, getSlideText(*pDoc, 1));
    CPPUNIT_ASSERT_EQUAL(u"Source one"_ustr, getSlideText(*pDoc, 3));
    CPPUNIT_ASSERT_EQUAL(u"TargetTwo"_ustr, pDoc->GetSdPage(4, PageKind::Standard)->GetName());
    const sal_Int32 nSection = rSections.GetSectionIndexForId(aSectionId);
    CPPUNIT_ASSERT_EQUAL(sal_Int32(1), rSections.GetSection(nSection).mnStartIndex);
    CPPUNIT_ASSERT_EQUAL(sal_Int32(3), rSections.GetSectionSlideCount(nSection));
    CPPUNIT_ASSERT(findSectionLink(*pDoc, nSection));
    CPPUNIT_ASSERT_EQUAL(SdResId(STR_DEFAULT_SLIDE_SECTION_NAME), sectionStartingAt(*pDoc, 4));

    // The same file read again holds nothing the section does not hold already, so no slide is
    // read.
    const sal_uInt16 nMasters = pDoc->GetMasterSdPageCount(PageKind::Standard);
    CPPUNIT_ASSERT_EQUAL(static_cast<sal_Int32>(0),
                         pXImpressDocument->refreshSlideLink(
                             u"section"_ustr, aSectionId, u"Q3 deck.odp"_ustr,
                             aUpdatedDeck.GetURL(), OUString(), OUString()));
    CPPUNIT_ASSERT_EQUAL(nMasters, pDoc->GetMasterSdPageCount(PageKind::Standard));

    pDoc->GetDocSh()->GetUndoManager()->Undo();
    pDoc->GetDocSh()->GetUndoManager()->Undo();
    CPPUNIT_ASSERT_EQUAL(sal_uInt16(4), pDoc->GetSdPageCount(PageKind::Standard));
    CPPUNIT_ASSERT_EQUAL(u"Source one"_ustr, getSlideText(*pDoc, 1));
    CPPUNIT_ASSERT_EQUAL(SdResId(STR_DEFAULT_SLIDE_SECTION_NAME), sectionStartingAt(*pDoc, 3));
    CPPUNIT_ASSERT(findSectionLink(*pDoc, rSections.GetSectionIndexForId(aSectionId)));
}

// A section renamed in this document keeps its own name when its source section is renamed
CPPUNIT_TEST_FIXTURE(SdTiledRenderingTest, testSlideLinkUpdateSectionKeepsLocalName)
{
    // The source section holds the first two slides of the source deck, and later the second
    // slide revised, a new slide, and the first slide moved to the end.
    utl::TempFileNamed aSectionDeck(u"", true, u".odp");
    aSectionDeck.EnableKillingFile();
    loadFromURL(
        m_directories.getURLFromSrc(gSlideImportDataDir, u"slide-import-unnamed-source.fodp"));
    exportSlides(mxComponent, { 0, 1 }, aSectionDeck.GetURL());
    utl::TempFileNamed aUpdatedDeck(u"", true, u".odp");
    aUpdatedDeck.EnableKillingFile();
    loadFromURL(
        m_directories.getURLFromSrc(gSlideImportDataDir, u"slide-section-update-source.fodp"));
    exportSlides(mxComponent, {}, aUpdatedDeck.GetURL());

    loadFromURL(m_directories.getURLFromSrc(gSlideImportDataDir, u"slide-import-target.odp"));
    SdXImpressDocument* pXImpressDocument = dynamic_cast<SdXImpressDocument*>(mxComponent.get());
    CPPUNIT_ASSERT(pXImpressDocument);
    pXImpressDocument->initializeForTiledRendering({});
    const OUString aSectionId = insertLinkedSection(*pXImpressDocument, aSectionDeck.GetURL());

    sd::SlideSectionManager& rSections = pXImpressDocument->GetDoc()->GetSectionManager();
    rSections.RenameSection(0, u"Our opening"_ustr);

    CPPUNIT_ASSERT_EQUAL(static_cast<sal_Int32>(2),
                         pXImpressDocument->refreshSlideLink(
                             u"section"_ustr, aSectionId, u"Q3 deck.odp"_ustr,
                             aUpdatedDeck.GetURL(), OUString(), u"Opening, revised"_ustr));
    CPPUNIT_ASSERT_EQUAL(u"Our opening"_ustr, rSections.GetSection(0).maName);
    const sd::SlideLinkRecord* pLink = findSectionLink(*pXImpressDocument->GetDoc(), 0);
    CPPUNIT_ASSERT(pLink);
    CPPUNIT_ASSERT_EQUAL(u"Opening, revised"_ustr, pLink->maName);
}

// Only a section that is linked to the named source is updated, and a refused update changes
// nothing
CPPUNIT_TEST_FIXTURE(SdTiledRenderingTest, testSlideLinkUpdateSectionNeedsLinkedSection)
{
    // The source section holds the first two slides of the source deck, and later the second
    // slide revised, a new slide, and the first slide moved to the end.
    utl::TempFileNamed aSectionDeck(u"", true, u".odp");
    aSectionDeck.EnableKillingFile();
    loadFromURL(
        m_directories.getURLFromSrc(gSlideImportDataDir, u"slide-import-unnamed-source.fodp"));
    exportSlides(mxComponent, { 0, 1 }, aSectionDeck.GetURL());
    utl::TempFileNamed aUpdatedDeck(u"", true, u".odp");
    aUpdatedDeck.EnableKillingFile();
    loadFromURL(
        m_directories.getURLFromSrc(gSlideImportDataDir, u"slide-section-update-source.fodp"));
    exportSlides(mxComponent, {}, aUpdatedDeck.GetURL());

    loadFromURL(m_directories.getURLFromSrc(gSlideImportDataDir, u"slide-import-target.odp"));
    SdXImpressDocument* pXImpressDocument = dynamic_cast<SdXImpressDocument*>(mxComponent.get());
    CPPUNIT_ASSERT(pXImpressDocument);
    pXImpressDocument->initializeForTiledRendering({});
    SdDrawDocument* pDoc = pXImpressDocument->GetDoc();
    const OUString aSectionId = insertLinkedSection(*pXImpressDocument, aSectionDeck.GetURL());
    const OUString aFileUrl = aUpdatedDeck.GetURL();

    CPPUNIT_ASSERT_EQUAL(static_cast<sal_Int32>(-1),
                         pXImpressDocument->refreshSlideLink(u"section"_ustr, aSectionId,
                                                             u"Other deck.odp"_ustr, aFileUrl,
                                                             OUString(), OUString()));
    CPPUNIT_ASSERT_EQUAL(static_cast<sal_Int32>(-1),
                         pXImpressDocument->refreshSlideLink(
                             u"section"_ustr, u"{00000000-0000-0000-0000-000000000000}"_ustr,
                             u"Q3 deck.odp"_ustr, aFileUrl, OUString(), OUString()));

    // A slide inserted into the section unlinks it, so there is no source section to follow.
    uno::Reference<drawing::XDrawPagesSupplier> xPagesSupplier(mxComponent, uno::UNO_QUERY_THROW);
    xPagesSupplier->getDrawPages()->insertNewByIndex(3);
    CPPUNIT_ASSERT_EQUAL(static_cast<sal_Int32>(-1),
                         pXImpressDocument->refreshSlideLink(u"section"_ustr, aSectionId,
                                                             u"Q3 deck.odp"_ustr, aFileUrl,
                                                             OUString(), OUString()));
    CPPUNIT_ASSERT_EQUAL(sal_uInt16(5), pDoc->GetSdPageCount(PageKind::Standard));
    CPPUNIT_ASSERT_EQUAL(u"Source one"_ustr, getSlideText(*pDoc, 2));
}

// A section unlinked from its source section keeps its slides, and each of them stays linked to its
// source slide. Undo links the section again, and redo unlinks it again.
CPPUNIT_TEST_FIXTURE(SdTiledRenderingTest, testSlideLinkBreakSection)
{
    utl::TempFileNamed aSectionDeck(u"", true, u".odp");
    aSectionDeck.EnableKillingFile();
    loadFromURL(
        m_directories.getURLFromSrc(gSlideImportDataDir, u"slide-import-unnamed-source.fodp"));
    exportSlides(mxComponent, { 0, 1 }, aSectionDeck.GetURL());

    loadFromURL(m_directories.getURLFromSrc(gSlideImportDataDir, u"slide-import-target.odp"));
    SdXImpressDocument* pXImpressDocument = dynamic_cast<SdXImpressDocument*>(mxComponent.get());
    CPPUNIT_ASSERT(pXImpressDocument);
    pXImpressDocument->initializeForTiledRendering({});
    SdDrawDocument* pDoc = pXImpressDocument->GetDoc();
    const OUString aSectionId = insertLinkedSection(*pXImpressDocument, aSectionDeck.GetURL());
    sd::SlideSectionManager& rSections = pDoc->GetSectionManager();

    SfxUndoManager* pUndoManager = pDoc->GetDocSh()->GetUndoManager();
    const size_t nUndoActions = pUndoManager->GetUndoActionCount();

    CPPUNIT_ASSERT(pXImpressDocument->breakSlideLink(u"section"_ustr, aSectionId, /*bDeep=*/false));
    CPPUNIT_ASSERT_EQUAL(nUndoActions + 1, pUndoManager->GetUndoActionCount());
    CPPUNIT_ASSERT_EQUAL(sal_Int32(1), rSections.GetSectionCount());
    CPPUNIT_ASSERT_EQUAL(sal_Int32(2), rSections.GetSectionSlideCount(0));
    CPPUNIT_ASSERT(!findSectionLink(*pDoc, 0));
    // The slides keep their own links, and are listed under no section any more.
    for (const boost::property_tree::ptree& rLink : readLinkList(*pXImpressDocument))
    {
        CPPUNIT_ASSERT_EQUAL(std::string("slide"), rLink.get<std::string>("unit"));
        CPPUNIT_ASSERT_EQUAL(std::string(), rLink.get<std::string>("parent"));
    }
    for (sal_uInt16 nSlide = 2; nSlide < 4; ++nSlide)
        CPPUNIT_ASSERT(findSlideLink(*pDoc, nSlide));

    // A section that is no longer linked has no link to take off.
    CPPUNIT_ASSERT(
        !pXImpressDocument->breakSlideLink(u"section"_ustr, aSectionId, /*bDeep=*/false));
    CPPUNIT_ASSERT_EQUAL(nUndoActions + 1, pUndoManager->GetUndoActionCount());

    pUndoManager->Undo();
    const sd::SlideLinkRecord* pLink = findSectionLink(*pDoc, 0);
    CPPUNIT_ASSERT(pLink);
    CPPUNIT_ASSERT_EQUAL(u"{D2A46A4F-3C82-4E7B-A6B3-9F1E5C0D7A21}"_ustr, pLink->maSourceId);

    pUndoManager->Redo();
    CPPUNIT_ASSERT(!findSectionLink(*pDoc, 0));
    CPPUNIT_ASSERT(findSlideLink(*pDoc, 2));
}

// A section unlinked together with its slides keeps its slides as slides of this document alone.
// One undo gives the section and each slide their links back, and redo takes them off again.
CPPUNIT_TEST_FIXTURE(SdTiledRenderingTest, testSlideLinkBreakSectionAndSlides)
{
    utl::TempFileNamed aSectionDeck(u"", true, u".odp");
    aSectionDeck.EnableKillingFile();
    loadFromURL(
        m_directories.getURLFromSrc(gSlideImportDataDir, u"slide-import-unnamed-source.fodp"));
    exportSlides(mxComponent, { 0, 1 }, aSectionDeck.GetURL());

    loadFromURL(m_directories.getURLFromSrc(gSlideImportDataDir, u"slide-import-target.odp"));
    SdXImpressDocument* pXImpressDocument = dynamic_cast<SdXImpressDocument*>(mxComponent.get());
    CPPUNIT_ASSERT(pXImpressDocument);
    pXImpressDocument->initializeForTiledRendering({});
    SdDrawDocument* pDoc = pXImpressDocument->GetDoc();
    const OUString aSectionId = insertLinkedSection(*pXImpressDocument, aSectionDeck.GetURL());
    sd::SlideSectionManager& rSections = pDoc->GetSectionManager();

    SfxUndoManager* pUndoManager = pDoc->GetDocSh()->GetUndoManager();
    const size_t nUndoActions = pUndoManager->GetUndoActionCount();

    // An identifier that names no section changes nothing.
    CPPUNIT_ASSERT(!pXImpressDocument->breakSlideLink(
        u"section"_ustr, u"{00000000-0000-0000-0000-000000000000}"_ustr, /*bDeep=*/true));
    CPPUNIT_ASSERT_EQUAL(nUndoActions, pUndoManager->GetUndoActionCount());

    CPPUNIT_ASSERT(pXImpressDocument->breakSlideLink(u"section"_ustr, aSectionId, /*bDeep=*/true));
    CPPUNIT_ASSERT_EQUAL(nUndoActions + 1, pUndoManager->GetUndoActionCount());
    CPPUNIT_ASSERT_EQUAL(sal_Int32(2), rSections.GetSectionSlideCount(0));
    CPPUNIT_ASSERT(!findSectionLink(*pDoc, 0));
    CPPUNIT_ASSERT_EQUAL(u"Source one"_ustr, getSlideText(*pDoc, 2));
    CPPUNIT_ASSERT_EQUAL(u"Source two"_ustr, getSlideText(*pDoc, 3));
    for (sal_uInt16 nSlide = 2; nSlide < 4; ++nSlide)
        CPPUNIT_ASSERT(!findSlideLink(*pDoc, nSlide));
    CPPUNIT_ASSERT(readLinks(*pXImpressDocument).get_child("links").empty());

    pUndoManager->Undo();
    CPPUNIT_ASSERT(findSectionLink(*pDoc, 0));
    for (sal_uInt16 nSlide = 2; nSlide < 4; ++nSlide)
        CPPUNIT_ASSERT(findSlideLink(*pDoc, nSlide));

    pUndoManager->Redo();
    CPPUNIT_ASSERT(!findSectionLink(*pDoc, 0));
    for (sal_uInt16 nSlide = 2; nSlide < 4; ++nSlide)
        CPPUNIT_ASSERT(!findSlideLink(*pDoc, nSlide));
}

// A section link finds its section in a file that lists sections by the identifier of the source
// section, and takes the slides of that section alone; a file that lists other sections but not
// that one refreshes nothing
CPPUNIT_TEST_FIXTURE(SdTiledRenderingTest, testSlideLinkRefreshSectionByIdentifier)
{
    // The source deck holds the section "Opening" with one slide and the section "Details" with
    // another, and the whole deck is written out, sections and all.
    utl::TempFileNamed aWholeDeck(u"", true, u".odp");
    aWholeDeck.EnableKillingFile();
    loadFromURL(m_directories.getURLFromSrc(gSlideImportDataDir, u"slide-import-sections.odp"));
    exportSlides(mxComponent, {}, aWholeDeck.GetURL());

    loadFromURL(m_directories.getURLFromSrc(gSlideImportDataDir, u"slide-import-target.odp"));
    SdXImpressDocument* pXImpressDocument = dynamic_cast<SdXImpressDocument*>(mxComponent.get());
    CPPUNIT_ASSERT(pXImpressDocument);
    pXImpressDocument->initializeForTiledRendering({});
    SdDrawDocument* pDoc = pXImpressDocument->GetDoc();

    // Both slides of the deck go in as the section "Opening", which the source holds one slide in.
    const OUString aSectionId = insertLinkedSection(*pXImpressDocument, aWholeDeck.GetURL());
    sd::SlideSectionManager& rSections = pDoc->GetSectionManager();
    CPPUNIT_ASSERT_EQUAL(sal_Int32(2), rSections.GetSectionSlideCount(0));

    // The refresh leaves the section the one slide the file lists under it, out of the two it
    // holds. That slide did not change, so it stays the page it is and no slide is read.
    CPPUNIT_ASSERT_EQUAL(static_cast<sal_Int32>(0),
                         pXImpressDocument->refreshSlideLink(
                             u"section"_ustr, aSectionId, u"Q3 deck.odp"_ustr, aWholeDeck.GetURL(),
                             OUString(), OUString()));
    CPPUNIT_ASSERT_EQUAL(sal_uInt16(3), pDoc->GetSdPageCount(PageKind::Standard));
    CPPUNIT_ASSERT_EQUAL(sal_Int32(1), rSections.GetSectionSlideCount(0));
    CPPUNIT_ASSERT(findSectionLink(*pDoc, 0));

    // A section the file lists nothing for keeps the slide it holds, which is reported: the link
    // follows another section now, which the deck does not hold.
    const sd::SlideLinkRecord* pLink = findSectionLink(*pDoc, 0);
    CPPUNIT_ASSERT(pLink);
    sd::SlideLinkRecord aOther = *pLink;
    aOther.maSourceId = u"{00000000-0000-4000-8000-000000000000}"_ustr;
    CPPUNIT_ASSERT(pDoc->GetSlideLinkManager().Set({ aOther }, OUString()));
    std::vector<OString> aNotUpdated;
    CPPUNIT_ASSERT_EQUAL(static_cast<sal_Int32>(0),
                         pXImpressDocument->refreshSlideLink(
                             u"section"_ustr, aSectionId, u"Q3 deck.odp"_ustr, aWholeDeck.GetURL(),
                             OUString(), OUString(), &aNotUpdated));
    CPPUNIT_ASSERT_EQUAL(sal_uInt16(3), pDoc->GetSdPageCount(PageKind::Standard));
    CPPUNIT_ASSERT_EQUAL(static_cast<size_t>(1), aNotUpdated.size());
    CPPUNIT_ASSERT_EQUAL(OUStringToOString(getSlideId(*pDoc, 2), RTL_TEXTENCODING_ASCII_US),
                         aNotUpdated[0]);
    CPPUNIT_ASSERT(findSectionLink(*pDoc, 0));
}

// A refresh of a source reads every link to it that is under no other link from one file: a
// linked slide on its own, and a linked section as a whole, in one undo step
CPPUNIT_TEST_FIXTURE(SdTiledRenderingTest, testSlideLinkRefreshSource)
{
    utl::TempFileNamed aSourceDeck(u"", true, u".odp");
    aSourceDeck.EnableKillingFile();
    loadFromURL(
        m_directories.getURLFromSrc(gSlideImportDataDir, u"slide-import-unnamed-source.fodp"));
    exportSlides(mxComponent, {}, aSourceDeck.GetURL());
    utl::TempFileNamed aUpdatedDeck(u"", true, u".odp");
    aUpdatedDeck.EnableKillingFile();
    loadFromURL(
        m_directories.getURLFromSrc(gSlideImportDataDir, u"slide-section-update-source.fodp"));
    exportSlides(mxComponent, {}, aUpdatedDeck.GetURL());

    loadFromURL(m_directories.getURLFromSrc(gSlideImportDataDir, u"slide-import-target.odp"));
    SdXImpressDocument* pXImpressDocument = dynamic_cast<SdXImpressDocument*>(mxComponent.get());
    CPPUNIT_ASSERT(pXImpressDocument);
    pXImpressDocument->initializeForTiledRendering({});
    SdDrawDocument* pDoc = pXImpressDocument->GetDoc();

    // The first slide of the source goes in on its own at the front, and the other two as a
    // section at the end.
    CPPUNIT_ASSERT(pXImpressDocument->insertPagesFromFile(
        aSourceDeck.GetURL(),
        "{\"slides\":[0],\"at\":0,\"link\":true,\"source\":\"Q3 deck.odp\"}"_ostr));
    CPPUNIT_ASSERT(pXImpressDocument->insertPagesFromFile(
        aSourceDeck.GetURL(),
        "{\"slides\":[1,2],\"link\":true,\"source\":\"Q3 deck.odp\","
        "\"as\":\"section\",\"sourceId\":\"{D2A46A4F-3C82-4E7B-A6B3-9F1E5C0D7A21}\","
        "\"sourceName\":\"Opening\"}"_ostr));
    CPPUNIT_ASSERT_EQUAL(sal_uInt16(5), pDoc->GetSdPageCount(PageKind::Standard));
    CPPUNIT_ASSERT_EQUAL(u"Source one"_ustr, getSlideText(*pDoc, 0));
    CPPUNIT_ASSERT_EQUAL(u"Source two"_ustr, getSlideText(*pDoc, 3));

    SfxUndoManager* pUndoManager = pDoc->GetDocSh()->GetUndoManager();
    const size_t nUndoActions = pUndoManager->GetUndoActionCount();

    // The slide it follows holds in the file what it held before, so the slide is left as it is.
    // The section reads the three slides the file lists under its source section, which count
    // once.
    const OUString aSlideId = getSlideId(*pDoc, 0);
    CPPUNIT_ASSERT_EQUAL(static_cast<sal_Int32>(3),
                         pXImpressDocument->refreshSlideLinks(u"Q3 deck.odp"_ustr,
                                                              aUpdatedDeck.GetURL(),
                                                              u"2026-10-22T10:00:00Z"_ustr));
    CPPUNIT_ASSERT_EQUAL(sal_uInt16(6), pDoc->GetSdPageCount(PageKind::Standard));
    CPPUNIT_ASSERT_EQUAL(aSlideId, getSlideId(*pDoc, 0));
    CPPUNIT_ASSERT_EQUAL(u"Source one"_ustr, getSlideText(*pDoc, 0));
    CPPUNIT_ASSERT_EQUAL(u"Source two, revised"_ustr, getSlideText(*pDoc, 3));
    CPPUNIT_ASSERT_EQUAL(u"Source four"_ustr, getSlideText(*pDoc, 4));
    CPPUNIT_ASSERT_EQUAL(u"Source one"_ustr, getSlideText(*pDoc, 5));
    const sd::SlideLinkRecord* pSlide = findSlideLink(*pDoc, 0);
    CPPUNIT_ASSERT(pSlide);
    CPPUNIT_ASSERT_EQUAL(u"2026-10-22T10:00:00Z"_ustr, pSlide->maLastModifiedTime);
    const sd::SlideLinkRecord* pSection = findSectionLink(*pDoc, 0);
    CPPUNIT_ASSERT(pSection);
    CPPUNIT_ASSERT_EQUAL(u"2026-10-22T10:00:00Z"_ustr, pSection->maLastModifiedTime);
    CPPUNIT_ASSERT_EQUAL(static_cast<size_t>(3), pSection->maSlides.size());

    // The section takes the name the file lists for its source section, since the refresh of
    // a source names none itself.
    CPPUNIT_ASSERT_EQUAL(u"Opening, revised"_ustr, pSection->maName);
    CPPUNIT_ASSERT_EQUAL(u"Opening, revised"_ustr, pDoc->GetSectionManager().GetSection(0).maName);

    // The whole refresh is one undo step.
    CPPUNIT_ASSERT_EQUAL(nUndoActions + 1, pUndoManager->GetUndoActionCount());
    pUndoManager->Undo();
    CPPUNIT_ASSERT_EQUAL(sal_uInt16(5), pDoc->GetSdPageCount(PageKind::Standard));
    CPPUNIT_ASSERT_EQUAL(u"Source two"_ustr, getSlideText(*pDoc, 3));
    CPPUNIT_ASSERT_EQUAL(u"Opening"_ustr, pDoc->GetSectionManager().GetSection(0).maName);
    CPPUNIT_ASSERT(findSlideLink(*pDoc, 0));
    CPPUNIT_ASSERT(findSectionLink(*pDoc, 0));
}

CPPUNIT_TEST_FIXTURE(SdTiledRenderingTest, testSlideLinkSourceNotFetched)
{
    loadFromURL(m_directories.getURLFromSrc(gSlideImportDataDir, u"slide-import-target.odp"));
    SdXImpressDocument* pXImpressDocument = dynamic_cast<SdXImpressDocument*>(mxComponent.get());
    CPPUNIT_ASSERT(pXImpressDocument);
    pXImpressDocument->initializeForTiledRendering({});
    SdDrawDocument* pDoc = pXImpressDocument->GetDoc();

    const OUString aSourceUrl
        = m_directories.getURLFromSrc(gSlideImportDataDir, u"slide-import-source.odp");
    CPPUNIT_ASSERT(pXImpressDocument->insertPagesFromFile(
        aSourceUrl, "{\"slides\":[0],\"at\":1,\"link\":true,\"source\":\"Q3 deck.odp\"}"_ostr));

    // A linked slide holds no link with the sfx2 link manager: its link is a record of the
    // document, which only a refresh with a staged file reads.
    pDoc->GetSdPage(1, PageKind::Standard)->ConnectLink();
    sfx2::LinkManager* pLinkManager = pDoc->GetLinkManager();
    CPPUNIT_ASSERT(pLinkManager);
    CPPUNIT_ASSERT(pLinkManager->GetLinks().empty());

    // Updating all links reaches nothing, so the slide keeps the content it holds, with its link.
    pLinkManager->UpdateAllLinks(/*bAskUpdate=*/false, u""_ustr);
    CPPUNIT_ASSERT_EQUAL(u"Source title"_ustr, getSlideText(*pDoc, 1));
    const sd::SlideLinkRecord* pLinked = findSlideLink(*pDoc, 1);
    CPPUNIT_ASSERT(pLinked);
    CPPUNIT_ASSERT_EQUAL(u"Q3 deck.odp"_ustr, pLinked->maSource);
    CPPUNIT_ASSERT_EQUAL(u"SourceA"_ustr, pLinked->maName);
}

CPPUNIT_TEST_FIXTURE(SdTiledRenderingTest, testSlideLinkBreak)
{
    loadFromURL(m_directories.getURLFromSrc(gSlideImportDataDir, u"slide-import-target.odp"));
    SdXImpressDocument* pXImpressDocument = dynamic_cast<SdXImpressDocument*>(mxComponent.get());
    CPPUNIT_ASSERT(pXImpressDocument);
    pXImpressDocument->initializeForTiledRendering({});
    SdDrawDocument* pDoc = pXImpressDocument->GetDoc();

    // Two slides of one source are inserted as links, so that taking the source off one of them
    // leaves the other linked.
    const OUString aSourceUrl
        = m_directories.getURLFromSrc(gSlideImportDataDir, u"slide-import-source.odp");
    CPPUNIT_ASSERT(pXImpressDocument->insertPagesFromFile(
        aSourceUrl, "{\"slides\":[0,1],\"at\":0,\"link\":true,\"source\":\"Q3 deck.odp\"}"_ostr));

    SfxUndoManager* pUndoManager = pDoc->GetDocSh()->GetUndoManager();
    const size_t nUndoActions = pUndoManager->GetUndoActionCount();

    // The first of the two keeps the content it holds and belongs to no source any more, and the
    // second is still linked to the source both came from.
    const OUString aFirstId = getSlideId(*pDoc, 0);
    CPPUNIT_ASSERT(pXImpressDocument->breakSlideLink(u"slide"_ustr, aFirstId, /*bDeep=*/false));
    CPPUNIT_ASSERT_EQUAL(u"Source title"_ustr, getSlideText(*pDoc, 0));
    CPPUNIT_ASSERT(!findSlideLink(*pDoc, 0));
    CPPUNIT_ASSERT_EQUAL(nUndoActions + 1, pUndoManager->GetUndoActionCount());

    const std::vector<boost::property_tree::ptree> aLinks = readLinkList(*pXImpressDocument);
    CPPUNIT_ASSERT_EQUAL(static_cast<size_t>(1), aLinks.size());
    CPPUNIT_ASSERT_EQUAL(std::string("TargetOne"), aLinks[0].get<std::string>("name"));

    // A page that belongs to no source, an identifier that names no page at all, and a kind of no
    // link leave the document as it is.
    CPPUNIT_ASSERT(!pXImpressDocument->breakSlideLink(u"slide"_ustr, aFirstId, /*bDeep=*/false));
    CPPUNIT_ASSERT(!pXImpressDocument->breakSlideLink(
        u"slide"_ustr, u"{00000000-0000-0000-0000-000000000000}"_ustr, /*bDeep=*/false));
    CPPUNIT_ASSERT(!pXImpressDocument->breakSlideLink(u"deck"_ustr, getSlideId(*pDoc, 1),
                                                      /*bDeep=*/false));

    // A refresh of the source reads the slide of the page that is still linked and leaves the other
    // one alone.
    const OUString aChangedUrl
        = m_directories.getURLFromSrc(gSlideImportDataDir, u"slide-link-source-changed.odp");
    CPPUNIT_ASSERT_EQUAL(static_cast<sal_Int32>(1),
                         pXImpressDocument->refreshSlideLinks(u"Q3 deck.odp"_ustr, aChangedUrl,
                                                              u"2021-01-01T00:00:00Z"_ustr));
    CPPUNIT_ASSERT_EQUAL(u"Source title"_ustr, getSlideText(*pDoc, 0));

    // Undoing the refresh and then the break gives the page the source and the slide it recorded
    // back.
    pUndoManager->Undo();
    pUndoManager->Undo();
    CPPUNIT_ASSERT_EQUAL(nUndoActions, pUndoManager->GetUndoActionCount());
    const sd::SlideLinkRecord* pRestored = findSlideLink(*pDoc, 0);
    CPPUNIT_ASSERT(pRestored);
    CPPUNIT_ASSERT_EQUAL(u"Q3 deck.odp"_ustr, pRestored->maSource);
    CPPUNIT_ASSERT_EQUAL(u"SourceA"_ustr, pRestored->maName);
}

// An edit of a slide linked on its own leaves the slide linked and marks its link as edited, in
// the undo step of the edit.
CPPUNIT_TEST_FIXTURE(SdTiledRenderingTest, testSlideLinkEditMarksSlideLinkedOnItsOwn)
{
    loadFromURL(m_directories.getURLFromSrc(gSlideImportDataDir, u"slide-import-target.odp"));
    SdXImpressDocument* pXImpressDocument = dynamic_cast<SdXImpressDocument*>(mxComponent.get());
    CPPUNIT_ASSERT(pXImpressDocument);
    pXImpressDocument->initializeForTiledRendering({});
    SdDrawDocument* pDoc = pXImpressDocument->GetDoc();

    // One slide of the source deck is inserted as a link, and the whole insertion leaves it linked.
    const OUString aSourceUrl
        = m_directories.getURLFromSrc(gSlideImportDataDir, u"slide-import-source.odp");
    CPPUNIT_ASSERT(pXImpressDocument->insertPagesFromFile(
        aSourceUrl, "{\"slides\":[0],\"at\":1,\"link\":true,\"source\":\"Q3 deck.odp\"}"_ostr));
    CPPUNIT_ASSERT_EQUAL(static_cast<size_t>(1),
                         readLinks(*pXImpressDocument).get_child("links").size());

    SfxUndoManager* pUndoManager = pDoc->GetDocSh()->GetUndoManager();
    const size_t nUndoActions = pUndoManager->GetUndoActionCount();

    sd::ViewShell* pViewShell = pDoc->GetDocSh()->GetViewShell();
    CPPUNIT_ASSERT(pViewShell);
    sd::View* pView = pViewShell->GetView();
    SdPage* pLinked = pDoc->GetSdPage(1, PageKind::Standard);
    CPPUNIT_ASSERT(pLinked);
    CPPUNIT_ASSERT(pLinked->GetObjCount() > 0);
    SdrObject* pObject = pLinked->GetObj(0);

    // A change with no undo step in hand is the engine's own work on the page, the shape a link
    // update or an embedded object gives it, so the page keeps its link.
    pObject->Move(Size(100, 100));
    CPPUNIT_ASSERT(findSlideLink(*pDoc, 1));
    CPPUNIT_ASSERT_EQUAL(nUndoActions, pUndoManager->GetUndoActionCount());

    // A shape of the linked slide is moved by somebody editing it.
    pXImpressDocument->setPart(1);
    const Point aStart = pObject->GetSnapRect().TopLeft();
    pView->MarkObj(pObject, pView->GetSdrPageView());
    pView->MoveMarkedObj(Size(500, 500));

    // The slide is still linked to its source slide, and its link says that it was edited here.
    CPPUNIT_ASSERT(findSlideLink(*pDoc, 1));
    CPPUNIT_ASSERT(findSlideLink(*pDoc, 1)->mbEdited);
    CPPUNIT_ASSERT_EQUAL(u"SourceA"_ustr, findSlideLink(*pDoc, 1)->maName);
    CPPUNIT_ASSERT_EQUAL(static_cast<size_t>(1),
                         readLinks(*pXImpressDocument).get_child("links").size());
    CPPUNIT_ASSERT(
        readLinks(*pXImpressDocument).get_child("links").front().second.get<bool>("edited"));

    // The edit and the mark are one undo step, so one undo puts the shape back where it was and
    // takes the mark off, and a redo sets both again.
    CPPUNIT_ASSERT_EQUAL(nUndoActions + 1, pUndoManager->GetUndoActionCount());
    pUndoManager->Undo();
    CPPUNIT_ASSERT_EQUAL(nUndoActions, pUndoManager->GetUndoActionCount());
    CPPUNIT_ASSERT_EQUAL(aStart, pObject->GetSnapRect().TopLeft());
    const sd::SlideLinkRecord* pRestored = findSlideLink(*pDoc, 1);
    CPPUNIT_ASSERT(pRestored);
    CPPUNIT_ASSERT(!pRestored->mbEdited);
    CPPUNIT_ASSERT_EQUAL(u"Q3 deck.odp"_ustr, pRestored->maSource);
    CPPUNIT_ASSERT(
        !readLinks(*pXImpressDocument).get_child("links").front().second.get<bool>("edited"));
    pUndoManager->Redo();
    CPPUNIT_ASSERT(findSlideLink(*pDoc, 1)->mbEdited);

    // A page linked to a file by its path belongs to the older linked-page feature, which no
    // refresh of a source document reaches, so an edit of it leaves what it records alone.
    SdPage* pPathLinked = pDoc->GetSdPage(0, PageKind::Standard);
    CPPUNIT_ASSERT(pPathLinked);
    CPPUNIT_ASSERT(pPathLinked->GetObjCount() > 0);
    pPathLinked->SetFileName(u"file:///decks/q3.odp"_ustr);
    pPathLinked->SetBookmarkName(u"Slide 1"_ustr);
    pXImpressDocument->setPart(0);
    pView->MarkObj(pPathLinked->GetObj(0), pView->GetSdrPageView());
    pView->MoveMarkedObj(Size(500, 500));
    CPPUNIT_ASSERT_EQUAL(u"file:///decks/q3.odp"_ustr, pPathLinked->GetFileName());
    CPPUNIT_ASSERT_EQUAL(u"Slide 1"_ustr, pPathLinked->GetBookmarkName());
}

// Clear Direct Formatting on a selected outline box removes its direct formatting, and the box
// keeps the outline style of level 1.
CPPUNIT_TEST_FIXTURE(SdTiledRenderingTest, testSetDefaultOnOutlineBoxKeepsOutlineStyle)
{
    // Given an outline box with a direct fill, selected on its slide:
    SdXImpressDocument* pXImpressDocument = createDoc("2slides.odp");
    pXImpressDocument->setPart(1);
    sd::ViewShell* pViewShell = pXImpressDocument->GetDocShell()->GetViewShell();
    SdPage* pPage = pViewShell->GetActualPage();
    SdrObject* pOutline = pPage->GetPresObj(PresObjKind::Outline);
    CPPUNIT_ASSERT(pOutline);
    SfxStyleSheet* pLevel1
        = static_cast<SfxStyleSheet*>(pXImpressDocument->GetDoc()->GetStyleSheetPool()->Find(
            pPage->GetLayoutName() + " 1", SfxStyleFamily::Page));
    CPPUNIT_ASSERT(pLevel1);
    pOutline->SetMergedItem(XFillStyleItem(drawing::FillStyle_SOLID));
    SdrView* pView = pViewShell->GetView();
    pView->MarkObj(pOutline, pView->GetSdrPageView());

    // When its direct formatting is cleared:
    dispatchCommand(mxComponent, u".uno:SetDefault"_ustr, {});

    // Then the fill is gone, and the box has the outline style of level 1 and follows it:
    CPPUNIT_ASSERT_EQUAL(SfxItemState::DEFAULT,
                         pOutline->GetMergedItemSet().GetItemState(XATTR_FILLSTYLE, false));
    CPPUNIT_ASSERT_EQUAL(pLevel1, pOutline->GetStyleSheet());
    CPPUNIT_ASSERT(pOutline->IsListening(*pLevel1));
}

namespace
{
/// Moves the first shape of the slide at nIndex of rXImpressDocument, as somebody editing the
/// slide does.
void editSlide(SdXImpressDocument& rXImpressDocument, sal_uInt16 nIndex)
{
    SdDrawDocument* pDoc = rXImpressDocument.GetDoc();
    sd::ViewShell* pViewShell = pDoc->GetDocSh()->GetViewShell();
    CPPUNIT_ASSERT(pViewShell);
    sd::View* pView = pViewShell->GetView();
    SdPage* pPage = pDoc->GetSdPage(nIndex, PageKind::Standard);
    CPPUNIT_ASSERT(pPage);
    CPPUNIT_ASSERT(pPage->GetObjCount() > 0);
    rXImpressDocument.setPart(nIndex);
    pView->UnmarkAllObj();
    pView->MarkObj(pPage->GetObj(0), pView->GetSdrPageView());
    pView->MoveMarkedObj(Size(500, 500));
}

/// Whether the link list of rDocument reports the slide rSlideId as edited.
bool isListedAsEdited(SdXImpressDocument& rDocument, std::u16string_view rSlideId)
{
    const std::string aSlideId(OUStringToOString(rSlideId, RTL_TEXTENCODING_ASCII_US));
    for (const boost::property_tree::ptree& rLink : readLinkList(rDocument))
    {
        if (rLink.get<std::string>("unit") == "slide" && rLink.get<std::string>("id") == aSlideId)
            return rLink.get<bool>("edited");
    }
    CPPUNIT_FAIL("the link list does not hold the slide");
    return false;
}
}

// An edited slide of a linked section stays linked to its source slide and is reported as edited,
// and undoing the edit makes it unedited again
CPPUNIT_TEST_FIXTURE(SdTiledRenderingTest, testSlideLinkEditMarksSlideUnderSection)
{
    utl::TempFileNamed aSectionDeck(u"", true, u".odp");
    aSectionDeck.EnableKillingFile();
    loadFromURL(
        m_directories.getURLFromSrc(gSlideImportDataDir, u"slide-import-unnamed-source.fodp"));
    exportSlides(mxComponent, { 0, 1 }, aSectionDeck.GetURL());

    loadFromURL(m_directories.getURLFromSrc(gSlideImportDataDir, u"slide-import-target.odp"));
    SdXImpressDocument* pXImpressDocument = dynamic_cast<SdXImpressDocument*>(mxComponent.get());
    CPPUNIT_ASSERT(pXImpressDocument);
    pXImpressDocument->initializeForTiledRendering({});
    SdDrawDocument* pDoc = pXImpressDocument->GetDoc();
    const OUString aSectionId = insertLinkedSection(*pXImpressDocument, aSectionDeck.GetURL());
    const OUString aEditedId = getSlideId(*pDoc, 3);
    const OUString aSourceId = findSlideLink(*pDoc, 3)->maSourceId;
    CPPUNIT_ASSERT(!isListedAsEdited(*pXImpressDocument, aEditedId));

    SdTestViewCallback aView;
    aView.m_nSlideLinksChanged = 0;
    SfxUndoManager* pUndoManager = pDoc->GetDocSh()->GetUndoManager();
    const size_t nUndoActions = pUndoManager->GetUndoActionCount();
    SdrObject* pShape = pDoc->GetSdPage(3, PageKind::Standard)->GetObj(0);
    const Point aStart = pShape->GetSnapRect().TopLeft();

    editSlide(*pXImpressDocument, 3);

    // The slide is the same page under the same section, still linked to the same source slide,
    // and every view learns that the list changed.
    const sd::SlideLinkRecord* pEdited = findSlideLink(*pDoc, 3);
    CPPUNIT_ASSERT(pEdited);
    CPPUNIT_ASSERT(pEdited->mbEdited);
    CPPUNIT_ASSERT_EQUAL(aEditedId, pEdited->maId);
    CPPUNIT_ASSERT_EQUAL(aSourceId, pEdited->maSourceId);
    CPPUNIT_ASSERT_EQUAL(aSectionId, pDoc->GetSlideLinkManager().GetParent(*pEdited));
    CPPUNIT_ASSERT(isListedAsEdited(*pXImpressDocument, aEditedId));
    CPPUNIT_ASSERT_EQUAL(1, aView.m_nSlideLinksChanged);

    // The section and the slide nobody edited are as they were.
    CPPUNIT_ASSERT(findSectionLink(*pDoc, 0));
    CPPUNIT_ASSERT(!findSectionLink(*pDoc, 0)->mbEdited);
    CPPUNIT_ASSERT(!findSlideLink(*pDoc, 2)->mbEdited);
    CPPUNIT_ASSERT(!isListedAsEdited(*pXImpressDocument, getSlideId(*pDoc, 2)));

    // A second edit of the slide is a second undo step, and undoing it leaves the slide edited,
    // because the first edit still stands.
    CPPUNIT_ASSERT_EQUAL(nUndoActions + 1, pUndoManager->GetUndoActionCount());
    editSlide(*pXImpressDocument, 3);
    CPPUNIT_ASSERT_EQUAL(nUndoActions + 2, pUndoManager->GetUndoActionCount());
    CPPUNIT_ASSERT_EQUAL(1, aView.m_nSlideLinksChanged);
    pUndoManager->Undo();
    CPPUNIT_ASSERT(findSlideLink(*pDoc, 3)->mbEdited);

    // Undoing the first edit puts the shape back and the slide is unedited again.
    pUndoManager->Undo();
    CPPUNIT_ASSERT_EQUAL(nUndoActions, pUndoManager->GetUndoActionCount());
    CPPUNIT_ASSERT_EQUAL(aStart, pShape->GetSnapRect().TopLeft());
    CPPUNIT_ASSERT(findSlideLink(*pDoc, 3));
    CPPUNIT_ASSERT(!findSlideLink(*pDoc, 3)->mbEdited);
    CPPUNIT_ASSERT(!isListedAsEdited(*pXImpressDocument, aEditedId));
    CPPUNIT_ASSERT_EQUAL(2, aView.m_nSlideLinksChanged);

    // Redo edits the slide again.
    pUndoManager->Redo();
    CPPUNIT_ASSERT(findSlideLink(*pDoc, 3)->mbEdited);
    CPPUNIT_ASSERT(isListedAsEdited(*pXImpressDocument, aEditedId));
}

// A document saved with an edited slide under a linked section still reports that slide as edited
// after it is loaded again, and the slide nobody edited as unedited
CPPUNIT_TEST_FIXTURE(SdTiledRenderingTest, testSlideLinkEditedRoundtripODP)
{
    utl::TempFileNamed aSectionDeck(u"", true, u".odp");
    aSectionDeck.EnableKillingFile();
    loadFromURL(
        m_directories.getURLFromSrc(gSlideImportDataDir, u"slide-import-unnamed-source.fodp"));
    exportSlides(mxComponent, { 0, 1 }, aSectionDeck.GetURL());

    loadFromURL(m_directories.getURLFromSrc(gSlideImportDataDir, u"slide-import-target.odp"));
    SdXImpressDocument* pXImpressDocument = dynamic_cast<SdXImpressDocument*>(mxComponent.get());
    CPPUNIT_ASSERT(pXImpressDocument);
    pXImpressDocument->initializeForTiledRendering({});
    insertLinkedSection(*pXImpressDocument, aSectionDeck.GetURL());
    editSlide(*pXImpressDocument, 3);
    const OUString aEditedId = getSlideId(*pXImpressDocument->GetDoc(), 3);
    const OUString aSourceId = findSlideLink(*pXImpressDocument->GetDoc(), 3)->maSourceId;

    saveAndReload(TestFilter::ODP);
    pXImpressDocument = dynamic_cast<SdXImpressDocument*>(mxComponent.get());
    CPPUNIT_ASSERT(pXImpressDocument);
    pXImpressDocument->initializeForTiledRendering({});
    SdDrawDocument* pDoc = pXImpressDocument->GetDoc();

    CPPUNIT_ASSERT(findSectionLink(*pDoc, 0));
    const sd::SlideLinkRecord* pEdited = findSlideLink(*pDoc, 3);
    CPPUNIT_ASSERT(pEdited);
    CPPUNIT_ASSERT(pEdited->mbEdited);
    CPPUNIT_ASSERT_EQUAL(aEditedId, pEdited->maId);
    CPPUNIT_ASSERT_EQUAL(aSourceId, pEdited->maSourceId);
    CPPUNIT_ASSERT(isListedAsEdited(*pXImpressDocument, aEditedId));
    CPPUNIT_ASSERT(findSlideLink(*pDoc, 2));
    CPPUNIT_ASSERT(!findSlideLink(*pDoc, 2)->mbEdited);
    CPPUNIT_ASSERT(!isListedAsEdited(*pXImpressDocument, getSlideId(*pDoc, 2)));
}

// An update that reads an edited slide again leaves it unedited, whether the slide is updated alone
// or with its section, and undoing the update makes it edited again
CPPUNIT_TEST_FIXTURE(SdTiledRenderingTest, testSlideLinkUpdateMakesEditedSlideUnedited)
{
    // The source section holds the first two slides of the source deck, and later the second
    // slide revised, a new slide, and the first slide moved to the end.
    utl::TempFileNamed aSectionDeck(u"", true, u".odp");
    aSectionDeck.EnableKillingFile();
    loadFromURL(
        m_directories.getURLFromSrc(gSlideImportDataDir, u"slide-import-unnamed-source.fodp"));
    exportSlides(mxComponent, { 0, 1 }, aSectionDeck.GetURL());
    utl::TempFileNamed aUpdatedDeck(u"", true, u".odp");
    aUpdatedDeck.EnableKillingFile();
    loadFromURL(
        m_directories.getURLFromSrc(gSlideImportDataDir, u"slide-section-update-source.fodp"));
    exportSlides(mxComponent, {}, aUpdatedDeck.GetURL());

    loadFromURL(m_directories.getURLFromSrc(gSlideImportDataDir, u"slide-import-target.odp"));
    SdXImpressDocument* pXImpressDocument = dynamic_cast<SdXImpressDocument*>(mxComponent.get());
    CPPUNIT_ASSERT(pXImpressDocument);
    pXImpressDocument->initializeForTiledRendering({});
    SdDrawDocument* pDoc = pXImpressDocument->GetDoc();
    const OUString aSectionId = insertLinkedSection(*pXImpressDocument, aSectionDeck.GetURL());
    SfxUndoManager* pUndoManager = pDoc->GetDocSh()->GetUndoManager();

    // The slide alone is read again from its source slide, which was revised.
    editSlide(*pXImpressDocument, 3);
    const OUString aEditedId = getSlideId(*pDoc, 3);
    CPPUNIT_ASSERT(findSlideLink(*pDoc, 3)->mbEdited);
    CPPUNIT_ASSERT_EQUAL(static_cast<sal_Int32>(1),
                         pXImpressDocument->refreshSlideLink(
                             u"slide"_ustr, aEditedId, u"Q3 deck.odp"_ustr, aUpdatedDeck.GetURL(),
                             u"2026-10-22T10:00:00Z"_ustr, OUString()));
    CPPUNIT_ASSERT(aEditedId != getSlideId(*pDoc, 3));
    CPPUNIT_ASSERT_EQUAL(u"Source two, revised"_ustr, getSlideText(*pDoc, 3));
    CPPUNIT_ASSERT(findSlideLink(*pDoc, 3));
    CPPUNIT_ASSERT(!findSlideLink(*pDoc, 3)->mbEdited);
    CPPUNIT_ASSERT(!isListedAsEdited(*pXImpressDocument, getSlideId(*pDoc, 3)));

    // Undoing the update gives the edited slide back, edited.
    pUndoManager->Undo();
    CPPUNIT_ASSERT_EQUAL(aEditedId, getSlideId(*pDoc, 3));
    CPPUNIT_ASSERT(findSlideLink(*pDoc, 3)->mbEdited);

    // The section takes the slides its source section holds now: the revised slide and a new one
    // are read, and the first slide, which only moved to the end, stays.
    CPPUNIT_ASSERT_EQUAL(static_cast<sal_Int32>(2),
                         pXImpressDocument->refreshSlideLink(
                             u"section"_ustr, aSectionId, u"Q3 deck.odp"_ustr,
                             aUpdatedDeck.GetURL(), u"2026-10-22T10:00:00Z"_ustr, OUString()));
    for (sal_uInt16 nSlide = 2; nSlide < 5; ++nSlide)
    {
        CPPUNIT_ASSERT(findSlideLink(*pDoc, nSlide));
        CPPUNIT_ASSERT(!findSlideLink(*pDoc, nSlide)->mbEdited);
        CPPUNIT_ASSERT(!isListedAsEdited(*pXImpressDocument, getSlideId(*pDoc, nSlide)));
    }

    pUndoManager->Undo();
    CPPUNIT_ASSERT_EQUAL(aEditedId, getSlideId(*pDoc, 3));
    CPPUNIT_ASSERT(findSlideLink(*pDoc, 3)->mbEdited);
    CPPUNIT_ASSERT(!findSlideLink(*pDoc, 2)->mbEdited);
}

// An update leaves an edited slide whose source slide did not change as it is, edited, whether the
// slide is updated alone or with its section
CPPUNIT_TEST_FIXTURE(SdTiledRenderingTest, testSlideLinkUpdateLeavesEditedSlideOfUnchangedSource)
{
    // The source section holds three slides, and its first two are linked here as the section.
    utl::TempFileNamed aSourceDeck(u"", true, u".odp");
    aSourceDeck.EnableKillingFile();
    loadFromURL(
        m_directories.getURLFromSrc(gSlideImportDataDir, u"slide-section-update-source.fodp"));
    exportSlides(mxComponent, {}, aSourceDeck.GetURL());

    loadFromURL(m_directories.getURLFromSrc(gSlideImportDataDir, u"slide-import-target.odp"));
    SdXImpressDocument* pXImpressDocument = dynamic_cast<SdXImpressDocument*>(mxComponent.get());
    CPPUNIT_ASSERT(pXImpressDocument);
    pXImpressDocument->initializeForTiledRendering({});
    SdDrawDocument* pDoc = pXImpressDocument->GetDoc();
    const OUString aSectionId = insertLinkedSection(*pXImpressDocument, aSourceDeck.GetURL());
    editSlide(*pXImpressDocument, 3);
    const OUString aEditedId = getSlideId(*pDoc, 3);

    CPPUNIT_ASSERT_EQUAL(static_cast<sal_Int32>(0),
                         pXImpressDocument->refreshSlideLink(
                             u"slide"_ustr, aEditedId, u"Q3 deck.odp"_ustr, aSourceDeck.GetURL(),
                             u"2026-10-22T10:00:00Z"_ustr, OUString()));
    CPPUNIT_ASSERT_EQUAL(aEditedId, getSlideId(*pDoc, 3));
    CPPUNIT_ASSERT(findSlideLink(*pDoc, 3)->mbEdited);

    // The section takes the third slide of its source section, and the edited slide stays.
    CPPUNIT_ASSERT_EQUAL(static_cast<sal_Int32>(1),
                         pXImpressDocument->refreshSlideLink(
                             u"section"_ustr, aSectionId, u"Q3 deck.odp"_ustr, aSourceDeck.GetURL(),
                             u"2026-10-23T10:00:00Z"_ustr, OUString()));
    CPPUNIT_ASSERT_EQUAL(sal_uInt16(5), pDoc->GetSdPageCount(PageKind::Standard));
    CPPUNIT_ASSERT_EQUAL(aEditedId, getSlideId(*pDoc, 3));
    CPPUNIT_ASSERT(findSlideLink(*pDoc, 3)->mbEdited);
    CPPUNIT_ASSERT(isListedAsEdited(*pXImpressDocument, aEditedId));
    CPPUNIT_ASSERT_EQUAL(u"2026-10-23T10:00:00Z"_ustr, findSlideLink(*pDoc, 3)->maLastModifiedTime);
}

// Unlinking a section leaves each of its slides linked on its own, the edited one still marked.
// Undo gives the section its link back.
CPPUNIT_TEST_FIXTURE(SdTiledRenderingTest, testSlideLinkBreakSectionKeepsEditedSlideLinked)
{
    utl::TempFileNamed aSectionDeck(u"", true, u".odp");
    aSectionDeck.EnableKillingFile();
    loadFromURL(
        m_directories.getURLFromSrc(gSlideImportDataDir, u"slide-import-unnamed-source.fodp"));
    exportSlides(mxComponent, { 0, 1 }, aSectionDeck.GetURL());

    loadFromURL(m_directories.getURLFromSrc(gSlideImportDataDir, u"slide-import-target.odp"));
    SdXImpressDocument* pXImpressDocument = dynamic_cast<SdXImpressDocument*>(mxComponent.get());
    CPPUNIT_ASSERT(pXImpressDocument);
    pXImpressDocument->initializeForTiledRendering({});
    SdDrawDocument* pDoc = pXImpressDocument->GetDoc();
    const OUString aSectionId = insertLinkedSection(*pXImpressDocument, aSectionDeck.GetURL());
    editSlide(*pXImpressDocument, 3);

    CPPUNIT_ASSERT(pXImpressDocument->breakSlideLink(u"section"_ustr, aSectionId, /*bDeep=*/false));
    CPPUNIT_ASSERT(!findSectionLink(*pDoc, 0));
    CPPUNIT_ASSERT(findSlideLink(*pDoc, 3));
    CPPUNIT_ASSERT(findSlideLink(*pDoc, 3)->mbEdited);
    CPPUNIT_ASSERT(findSlideLink(*pDoc, 2));
    CPPUNIT_ASSERT_EQUAL(static_cast<size_t>(2), readLinkList(*pXImpressDocument).size());

    SfxUndoManager* pUndoManager = pDoc->GetDocSh()->GetUndoManager();
    pUndoManager->Undo();
    CPPUNIT_ASSERT(findSectionLink(*pDoc, 0));
    CPPUNIT_ASSERT(findSlideLink(*pDoc, 3)->mbEdited);

    pUndoManager->Redo();
    CPPUNIT_ASSERT(!findSectionLink(*pDoc, 0));
    CPPUNIT_ASSERT(findSlideLink(*pDoc, 3)->mbEdited);
    CPPUNIT_ASSERT(findSlideLink(*pDoc, 2));
}

// An edited slide of a linked section stays linked on its own, still marked as edited, once the
// link of its section ends, and so does the slide nobody edited
CPPUNIT_TEST_FIXTURE(SdTiledRenderingTest, testSlideLinkEditedSlideStaysLinkedWhenSectionLinkEnds)
{
    utl::TempFileNamed aSectionDeck(u"", true, u".odp");
    aSectionDeck.EnableKillingFile();
    loadFromURL(
        m_directories.getURLFromSrc(gSlideImportDataDir, u"slide-import-unnamed-source.fodp"));
    exportSlides(mxComponent, { 0, 1 }, aSectionDeck.GetURL());

    loadFromURL(m_directories.getURLFromSrc(gSlideImportDataDir, u"slide-import-target.odp"));
    SdXImpressDocument* pXImpressDocument = dynamic_cast<SdXImpressDocument*>(mxComponent.get());
    CPPUNIT_ASSERT(pXImpressDocument);
    pXImpressDocument->initializeForTiledRendering({});
    SdDrawDocument* pDoc = pXImpressDocument->GetDoc();
    insertLinkedSection(*pXImpressDocument, aSectionDeck.GetURL());
    editSlide(*pXImpressDocument, 3);
    CPPUNIT_ASSERT(findSlideLink(*pDoc, 3));

    // A new slide at the end of the deck joins the linked section, which ends its link.
    uno::Reference<drawing::XDrawPagesSupplier> xPagesSupplier(mxComponent, uno::UNO_QUERY_THROW);
    xPagesSupplier->getDrawPages()->insertNewByIndex(3);
    CPPUNIT_ASSERT(!findSectionLink(*pDoc, 0));
    CPPUNIT_ASSERT(findSlideLink(*pDoc, 3));
    CPPUNIT_ASSERT(findSlideLink(*pDoc, 3)->mbEdited);
    CPPUNIT_ASSERT(findSlideLink(*pDoc, 2));
    const std::vector<boost::property_tree::ptree> aLinks = readLinkList(*pXImpressDocument);
    CPPUNIT_ASSERT_EQUAL(static_cast<size_t>(2), aLinks.size());
    CPPUNIT_ASSERT(!aLinks[0].get<bool>("edited"));
    CPPUNIT_ASSERT(aLinks[1].get<bool>("edited"));
}

// A written presentation carries the sections of the pages it holds, under the identifiers and
// names they have in the writing document, trimmed to the written pages
CPPUNIT_TEST_FIXTURE(SdTiledRenderingTest, testExportPagesWritesSections)
{
    loadFromURL(m_directories.getURLFromSrc(gSlideImportDataDir, u"slide-import-sections.odp"));
    SdXImpressDocument* pXImpressDocument = dynamic_cast<SdXImpressDocument*>(mxComponent.get());
    CPPUNIT_ASSERT(pXImpressDocument);
    pXImpressDocument->initializeForTiledRendering({});
    const sd::SlideSectionManager& rSections = pXImpressDocument->GetDoc()->GetSectionManager();
    CPPUNIT_ASSERT_EQUAL(sal_Int32(2), rSections.GetSectionCount());
    const OUString aOpeningId = rSections.GetSection(0).maId;
    const OUString aDetailsId = rSections.GetSection(1).maId;

    // The pages are written in the other order, so the sections come in that order as well.
    utl::TempFileNamed aWritten(u"", true, u".odp");
    aWritten.EnableKillingFile();
    CPPUNIT_ASSERT(pXImpressDocument->exportPages({ 1, 0 }, aWritten.GetURL()));

    uno::Reference<lang::XComponent> xWritten(loadFromDesktop(aWritten.GetURL()));
    SdXImpressDocument* pWrittenDocument = dynamic_cast<SdXImpressDocument*>(xWritten.get());
    CPPUNIT_ASSERT(pWrittenDocument);
    const sd::SlideSectionManager& rWritten = pWrittenDocument->GetDoc()->GetSectionManager();
    CPPUNIT_ASSERT_EQUAL(sal_Int32(2), rWritten.GetSectionCount());
    CPPUNIT_ASSERT_EQUAL(u"Details"_ustr, rWritten.GetSection(0).maName);
    CPPUNIT_ASSERT_EQUAL(aDetailsId, rWritten.GetSection(0).maId);
    CPPUNIT_ASSERT_EQUAL(sal_Int32(0), rWritten.GetSection(0).mnStartIndex);
    CPPUNIT_ASSERT_EQUAL(u"Opening"_ustr, rWritten.GetSection(1).maName);
    CPPUNIT_ASSERT_EQUAL(aOpeningId, rWritten.GetSection(1).maId);
    CPPUNIT_ASSERT_EQUAL(sal_Int32(1), rWritten.GetSection(1).mnStartIndex);
    xWritten->dispose();

    // A write of one page carries the section of that page alone.
    CPPUNIT_ASSERT(pXImpressDocument->exportPages({ 1 }, aWritten.GetURL()));
    xWritten = loadFromDesktop(aWritten.GetURL());
    pWrittenDocument = dynamic_cast<SdXImpressDocument*>(xWritten.get());
    CPPUNIT_ASSERT(pWrittenDocument);
    const sd::SlideSectionManager& rOneWritten = pWrittenDocument->GetDoc()->GetSectionManager();
    CPPUNIT_ASSERT_EQUAL(sal_Int32(1), rOneWritten.GetSectionCount());
    CPPUNIT_ASSERT_EQUAL(aDetailsId, rOneWritten.GetSection(0).maId);
    xWritten->dispose();
}

CPPUNIT_TEST_FIXTURE(SdTiledRenderingTest, testExportPages)
{
    loadFromURL(m_directories.getURLFromSrc(gSlideImportDataDir, u"slide-import-source.odp"));
    SdXImpressDocument* pXImpressDocument = dynamic_cast<SdXImpressDocument*>(mxComponent.get());
    CPPUNIT_ASSERT(pXImpressDocument);
    pXImpressDocument->initializeForTiledRendering({});
    SdDrawDocument* pDoc = pXImpressDocument->GetDoc();
    const sal_uInt16 nPages = pDoc->GetSdPageCount(PageKind::Standard);
    CPPUNIT_ASSERT(nPages > 1);

    // Two of the pages are written out as a presentation of their own.
    utl::TempFileNamed aWritten(u"", true, u".odp");
    aWritten.EnableKillingFile();
    CPPUNIT_ASSERT(pXImpressDocument->exportPages({ 1, 0 }, aWritten.GetURL()));

    // The document that was written holds those pages, in the order they were asked for, and
    // the document they came from is as it was.
    CPPUNIT_ASSERT_EQUAL(nPages, pDoc->GetSdPageCount(PageKind::Standard));

    uno::Reference<lang::XComponent> xWritten(loadFromDesktop(aWritten.GetURL()));
    SdXImpressDocument* pWrittenDocument = dynamic_cast<SdXImpressDocument*>(xWritten.get());
    CPPUNIT_ASSERT(pWrittenDocument);
    SdDrawDocument* pWritten = pWrittenDocument->GetDoc();
    CPPUNIT_ASSERT_EQUAL(static_cast<sal_uInt16>(2), pWritten->GetSdPageCount(PageKind::Standard));
    CPPUNIT_ASSERT_EQUAL(getSlideText(*pDoc, 1), getSlideText(*pWritten, 0));
    CPPUNIT_ASSERT_EQUAL(getSlideText(*pDoc, 0), getSlideText(*pWritten, 1));

    // A slide is a standard page and the notes page that belongs to it, so the written
    // document holds one notes page per slide and each slide finds its own.
    CPPUNIT_ASSERT_EQUAL(static_cast<sal_uInt16>(2), pWritten->GetSdPageCount(PageKind::Notes));
    for (sal_uInt16 nPage = 0; nPage < 2; ++nPage)
    {
        const SdPage* pSlide = pWritten->GetSdPage(nPage, PageKind::Standard);
        const SdPage* pNotes = pWritten->GetSdPage(nPage, PageKind::Notes);
        CPPUNIT_ASSERT(pSlide);
        CPPUNIT_ASSERT(pNotes);
        CPPUNIT_ASSERT_EQUAL(static_cast<sal_uInt16>(pSlide->GetPageNum() + 1),
                             pNotes->GetPageNum());
    }

    xWritten->dispose();

    // A page can be found by the identifier it keeps
    const OUString aGuid = pDoc->GetSdPage(1, PageKind::Standard)->GetGuid().getOUString();
    CPPUNIT_ASSERT_EQUAL(sal_Int32(1), pXImpressDocument->getSlideIndexOfGuid(aGuid));
    CPPUNIT_ASSERT_EQUAL(sal_Int32(-1),
                         pXImpressDocument->getSlideIndexOfGuid(
                             u"{99999999-9999-9999-9999-999999999999}"_ustr));

    // A page the document does not hold is written by nobody.
    utl::TempFileNamed aRefused(u"", true, u".odp");
    aRefused.EnableKillingFile();
    CPPUNIT_ASSERT(!pXImpressDocument->exportPages({ 0, nPages }, aRefused.GetURL()));

    // An empty list writes every page.
    utl::TempFileNamed aWhole(u"", true, u".odp");
    aWhole.EnableKillingFile();
    CPPUNIT_ASSERT(pXImpressDocument->exportPages({}, aWhole.GetURL()));
    uno::Reference<lang::XComponent> xWhole(loadFromDesktop(aWhole.GetURL()));
    SdXImpressDocument* pWholeDocument = dynamic_cast<SdXImpressDocument*>(xWhole.get());
    CPPUNIT_ASSERT(pWholeDocument);
    CPPUNIT_ASSERT_EQUAL(nPages, pWholeDocument->GetDoc()->GetSdPageCount(PageKind::Standard));
    xWhole->dispose();
}

// Leaving the master view puts the view back on the slide it was on, not on the first slide.
CPPUNIT_TEST_FIXTURE(SdTiledRenderingTest, testSlideKeptWhenLeavingMasterView)
{
    SdXImpressDocument* pXImpressDocument = createDoc("2slides.odp");
    Scheduler::ProcessEventsToIdle();

    pXImpressDocument->setPart(1);
    Scheduler::ProcessEventsToIdle();
    CPPUNIT_ASSERT_EQUAL(1, pXImpressDocument->getPart());

    pXImpressDocument->setEditMode(1);
    Scheduler::ProcessEventsToIdle();
    CPPUNIT_ASSERT_EQUAL(1, pXImpressDocument->getEditMode());

    pXImpressDocument->setEditMode(0);
    Scheduler::ProcessEventsToIdle();
    CPPUNIT_ASSERT_EQUAL(0, pXImpressDocument->getEditMode());

    // Without the fix the view came back on the first slide.
    CPPUNIT_ASSERT_EQUAL(1, pXImpressDocument->getPart());
}

// A view that goes through the master view comes back on its own slide, even when another view
// selected a different slide in the meantime.
CPPUNIT_TEST_FIXTURE(SdTiledRenderingTest, testSlideKeptWhenLeavingMasterViewTwoViews)
{
    SdXImpressDocument* pXImpressDocument = createDoc("2slides.odp");
    const int nView1 = KitHelper::getCurrentView();
    pXImpressDocument->setPart(1);
    Scheduler::ProcessEventsToIdle();

    KitHelper::createView();
    pXImpressDocument->initializeForTiledRendering({});
    const int nView2 = KitHelper::getCurrentView();
    pXImpressDocument->setPart(0);
    Scheduler::ProcessEventsToIdle();
    CPPUNIT_ASSERT_EQUAL(0, pXImpressDocument->getPart());

    KitHelper::setView(nView1);
    CPPUNIT_ASSERT_EQUAL(1, pXImpressDocument->getPart());

    pXImpressDocument->setEditMode(1);
    Scheduler::ProcessEventsToIdle();
    pXImpressDocument->setEditMode(0);
    Scheduler::ProcessEventsToIdle();

    // Without the fix the first view followed the second view's selection to the first slide.
    CPPUNIT_ASSERT_EQUAL(0, pXImpressDocument->getEditMode());
    CPPUNIT_ASSERT_EQUAL(1, pXImpressDocument->getPart());

    KitHelper::setView(nView2);
    CPPUNIT_ASSERT_EQUAL(0, pXImpressDocument->getPart());
}

CPPUNIT_TEST_FIXTURE(SdTiledRenderingTest, testAnimatedGifSelectableOutsidePaintedTile)
{
    // An animated GIF is selected by a click, whichever area of the slide was painted last.
    SdXImpressDocument* pXImpressDocument = createDoc("animated-gif.fodp");
    sd::ViewShell* pViewShell = pXImpressDocument->GetDocShell()->GetViewShell();
    SdrObject* pGif = pViewShell->GetActualPage()->GetObj(0);
    CPPUNIT_ASSERT(static_cast<SdrGrafObj*>(pGif)->IsAnimated());

    // The tile is the top left corner of the slide, away from the GIF.
    ScopedVclPtrInstance<VirtualDevice> pDevice(DeviceFormat::WITHOUT_ALPHA);
    pDevice->SetOutputSizePixel(Size(256, 256));
    pXImpressDocument->paintTile(*pDevice, 256, 256, 0, 0, 2268, 2268);

    const Point aCenter = pGif->GetSnapRect().Center();
    const int nX = o3tl::toTwips(aCenter.getX(), o3tl::Length::mm100);
    const int nY = o3tl::toTwips(aCenter.getY(), o3tl::Length::mm100);
    pXImpressDocument->postMouseEvent(COKitMouseEventType::BUTTONDOWN, nX, nY, 1, MOUSE_LEFT, 0);
    pXImpressDocument->postMouseEvent(COKitMouseEventType::BUTTONUP, nX, nY, 1, MOUSE_LEFT, 0);
    Scheduler::ProcessEventsToIdle();

    // Without the accompanying fix in place, the click selected nothing.
    const SdrMarkList& rMarkList = pViewShell->GetView()->GetMarkedObjectList();
    CPPUNIT_ASSERT_EQUAL(static_cast<size_t>(1), rMarkList.GetMarkCount());
    CPPUNIT_ASSERT_EQUAL(pGif, rMarkList.GetMark(0)->GetMarkedSdrObj());
}

CPPUNIT_TEST_FIXTURE(SdTiledRenderingTest, testCtrlClickTogglesSelection)
{
    // Given a slide with a group of two shapes and two plain shapes, the first with text:
    SdXImpressDocument* pXImpressDocument = createDoc("ctrl-click-selection.fodp");
    sd::ViewShell* pViewShell = pXImpressDocument->GetDocShell()->GetViewShell();
    SdrView* pView = pViewShell->GetView();
    SdPage* pPage = pViewShell->GetActualPage();
    SdrObject* pGroup = pPage->GetObj(0);
    SdrObject* pGrouped1 = pGroup->GetSubList()->GetObj(0);
    SdrObject* pGrouped2 = pGroup->GetSubList()->GetObj(1);
    SdrObject* pFirst = pPage->GetObj(1);
    SdrObject* pSecond = pPage->GetObj(2);
    const SdrMarkList& rMarkList = pView->GetMarkedObjectList();

    auto click = [pXImpressDocument](const SdrObject* pObject, int nModifier)
    {
        const Point aCenter = pObject->GetSnapRect().Center();
        const int nX = o3tl::toTwips(aCenter.getX(), o3tl::Length::mm100);
        const int nY = o3tl::toTwips(aCenter.getY(), o3tl::Length::mm100);
        pXImpressDocument->postMouseEvent(COKitMouseEventType::BUTTONDOWN, nX, nY, 1, MOUSE_LEFT,
                                          nModifier);
        pXImpressDocument->postMouseEvent(COKitMouseEventType::BUTTONUP, nX, nY, 1, MOUSE_LEFT,
                                          nModifier);
        Scheduler::ProcessEventsToIdle();
    };

    // A ctrl-click on the text of a shape selects the shape and starts no text editing.
    click(pFirst, KEY_MOD1);
    CPPUNIT_ASSERT(!pView->IsTextEdit());
    CPPUNIT_ASSERT_EQUAL(static_cast<size_t>(1), rMarkList.GetMarkCount());
    CPPUNIT_ASSERT(pView->IsObjMarked(pFirst));

    // A ctrl-click adds a shape to the selection, and a second one removes it again.
    click(pSecond, KEY_MOD1);
    CPPUNIT_ASSERT_EQUAL(static_cast<size_t>(2), rMarkList.GetMarkCount());
    CPPUNIT_ASSERT(pView->IsObjMarked(pSecond));
    click(pSecond, KEY_MOD1);
    CPPUNIT_ASSERT_EQUAL(static_cast<size_t>(1), rMarkList.GetMarkCount());
    CPPUNIT_ASSERT(pView->IsObjMarked(pFirst));

    // With a top level shape selected, a ctrl-click on a grouped shape adds the whole group,
    // and a ctrl-click on the other grouped shape removes the group again.
    click(pGrouped1, KEY_MOD1);
    CPPUNIT_ASSERT_EQUAL(static_cast<size_t>(2), rMarkList.GetMarkCount());
    CPPUNIT_ASSERT(pView->IsObjMarked(pGroup));
    click(pGrouped2, KEY_MOD1);
    CPPUNIT_ASSERT_EQUAL(static_cast<size_t>(1), rMarkList.GetMarkCount());
    CPPUNIT_ASSERT(pView->IsObjMarked(pFirst));

    // With nothing selected, a ctrl-click on a grouped shape selects just that shape, and a
    // ctrl-click on its sibling adds the sibling.
    pView->UnmarkAll();
    click(pGrouped1, KEY_MOD1);
    CPPUNIT_ASSERT_EQUAL(static_cast<size_t>(1), rMarkList.GetMarkCount());
    CPPUNIT_ASSERT(pView->IsObjMarked(pGrouped1));
    click(pGrouped2, KEY_MOD1);
    CPPUNIT_ASSERT_EQUAL(static_cast<size_t>(2), rMarkList.GetMarkCount());
    CPPUNIT_ASSERT(pView->IsObjMarked(pGrouped2));

    // A plain click still replaces the selection.
    click(pSecond, 0);
    CPPUNIT_ASSERT_EQUAL(static_cast<size_t>(1), rMarkList.GetMarkCount());
    CPPUNIT_ASSERT(pView->IsObjMarked(pSecond));

    // The Command key of a macOS client adds to the selection and removes from it like ctrl.
    click(pFirst, KEY_MOD3);
    CPPUNIT_ASSERT(!pView->IsTextEdit());
    CPPUNIT_ASSERT_EQUAL(static_cast<size_t>(2), rMarkList.GetMarkCount());
    CPPUNIT_ASSERT(pView->IsObjMarked(pFirst));
    click(pFirst, KEY_MOD3);
    CPPUNIT_ASSERT_EQUAL(static_cast<size_t>(1), rMarkList.GetMarkCount());
    CPPUNIT_ASSERT(pView->IsObjMarked(pSecond));
}

CPPUNIT_TEST_FIXTURE(SdTiledRenderingTest, testCtrlClickTable)
{
    // Given a slide with a shape and a table of two rows and two columns:
    SdXImpressDocument* pXImpressDocument = createDoc("ctrl-click-selection.fodp");
    sd::ViewShell* pViewShell = pXImpressDocument->GetDocShell()->GetViewShell();
    SdrView* pView = pViewShell->GetView();
    SdPage* pPage = pViewShell->GetActualPage();
    SdrObject* pSecond = pPage->GetObj(2);
    SdrObject* pTable = pPage->GetObj(3);
    const SdrMarkList& rMarkList = pView->GetMarkedObjectList();

    auto click = [pXImpressDocument](const Point& rPosition, int nModifier)
    {
        const int nX = o3tl::toTwips(rPosition.getX(), o3tl::Length::mm100);
        const int nY = o3tl::toTwips(rPosition.getY(), o3tl::Length::mm100);
        pXImpressDocument->postMouseEvent(COKitMouseEventType::BUTTONDOWN, nX, nY, 1, MOUSE_LEFT,
                                          nModifier);
        pXImpressDocument->postMouseEvent(COKitMouseEventType::BUTTONUP, nX, nY, 1, MOUSE_LEFT,
                                          nModifier);
        Scheduler::ProcessEventsToIdle();
    };
    const tools::Rectangle aTableRect = pTable->GetSnapRect();
    const Point aFirstCell(aTableRect.Left() + aTableRect.GetWidth() / 4,
                           aTableRect.Top() + aTableRect.GetHeight() / 4);

    // With nothing selected, a ctrl-click into a cell puts the cursor into the cell.
    click(aFirstCell, KEY_MOD1);
    CPPUNIT_ASSERT(pView->IsTextEdit());
    CPPUNIT_ASSERT_EQUAL(pTable, static_cast<SdrObject*>(pView->GetTextEditObject()));

    // With a shape selected, a ctrl-click into a cell adds the table to the selection, and a
    // second one removes it again.
    click(pSecond->GetSnapRect().Center(), 0);
    CPPUNIT_ASSERT(!pView->IsTextEdit());
    CPPUNIT_ASSERT_EQUAL(static_cast<size_t>(1), rMarkList.GetMarkCount());
    CPPUNIT_ASSERT(pView->IsObjMarked(pSecond));
    click(aFirstCell, KEY_MOD1);
    CPPUNIT_ASSERT(!pView->IsTextEdit());
    CPPUNIT_ASSERT_EQUAL(static_cast<size_t>(2), rMarkList.GetMarkCount());
    CPPUNIT_ASSERT(pView->IsObjMarked(pTable));
    click(aFirstCell, KEY_MOD1);
    CPPUNIT_ASSERT_EQUAL(static_cast<size_t>(1), rMarkList.GetMarkCount());
    CPPUNIT_ASSERT(pView->IsObjMarked(pSecond));

    // With only the table selected, a ctrl-click into a cell puts the cursor into the cell.
    pView->UnmarkAll();
    pView->MarkObj(pTable, pView->GetSdrPageView());
    click(aFirstCell, KEY_MOD1);
    CPPUNIT_ASSERT(pView->IsTextEdit());
    CPPUNIT_ASSERT_EQUAL(pTable, static_cast<SdrObject*>(pView->GetTextEditObject()));
}

namespace
{
/// The parts that the view saw invalidated whole in the given edit mode, in ascending order and
/// each followed by a space. The part nLeftOutPart is not listed.
OString wholePartInvalidationsInMode(const SdTestViewCallback& rView, int nWantedMode,
                                     int nLeftOutPart = -1)
{
    std::set<int> aParts;
    for (const auto& [nPart, nMode] : rView.m_aWholePartInvalidations)
    {
        if (nMode == nWantedMode && nPart != nLeftOutPart)
            aParts.insert(nPart);
    }
    OStringBuffer aBuffer;
    for (const int nPart : aParts)
        aBuffer.append(OString::number(nPart) + " ");
    return aBuffer.makeStringAndClear();
}
}

CPPUNIT_TEST_FIXTURE(SdTiledRenderingTest, testMasterBackgroundInvalidatesItsSlides)
{
    // Given a presentation of 8 slides, whose third slide uses a master of its own while the others
    // share the first master:
    SdXImpressDocument* pXImpressDocument = createDoc("dummy.odp");
    SdDrawDocument* pDoc = pXImpressDocument->GetDocShell()->GetDoc();
    CPPUNIT_ASSERT_EQUAL(sal_uInt16(8), pDoc->GetSdPageCount(PageKind::Standard));
    uno::Reference<drawing::XMasterPagesSupplier> xMastersSupplier(mxComponent,
                                                                   uno::UNO_QUERY_THROW);
    uno::Reference<drawing::XDrawPage> xOtherMaster
        = xMastersSupplier->getMasterPages()->insertNewByIndex(1);
    uno::Reference<drawing::XDrawPagesSupplier> xPagesSupplier(mxComponent, uno::UNO_QUERY_THROW);
    uno::Reference<drawing::XMasterPageTarget> xThirdSlide(
        xPagesSupplier->getDrawPages()->getDrawPageByIndex(2), uno::UNO_QUERY_THROW);
    xThirdSlide->setMasterPage(xOtherMaster);
    SdPage* pMasterPage = pDoc->GetMasterSdPage(0, PageKind::Standard);

    // When the view is in master view and the background of the first master changes:
    SdTestViewCallback aView;
    dispatchCommand(mxComponent, u".uno:SlideMasterPage"_ustr, {});
    CPPUNIT_ASSERT_EQUAL(1, pXImpressDocument->getEditMode());
    aView.m_aWholePartInvalidations.clear();
    SfxStyleSheet* pStyleSheet = pMasterPage->getSdrPageProperties().GetStyleSheet();
    CPPUNIT_ASSERT(pStyleSheet);
    pStyleSheet->GetItemSet().Put(XFillStyleItem(drawing::FillStyle_SOLID));
    pStyleSheet->GetItemSet().Put(XFillColorItem(OUString(), COL_LIGHTRED));
    pStyleSheet->Broadcast(SfxHint(SfxHintId::DataChanged));

    // Then every slide that uses the master, and the notes page of each, is invalidated whole,
    // although the view shows none of them, and the slide with the other master is left alone.
    // Without the accompanying fix in place, this test would have failed: only the master itself
    // was invalidated.
    CPPUNIT_ASSERT_EQUAL("0 1 3 4 5 6 7 "_ostr, wholePartInvalidationsInMode(aView, 0));
    CPPUNIT_ASSERT_EQUAL("0 1 3 4 5 6 7 "_ostr, wholePartInvalidationsInMode(aView, 2));
}

CPPUNIT_TEST_FIXTURE(SdTiledRenderingTest, testOtherMasterInvalidatesItsSlides)
{
    // Given a presentation of 8 slides that share one master, with a second master that no slide
    // uses yet, shown in normal view on the first slide:
    SdXImpressDocument* pXImpressDocument = createDoc("dummy.odp");
    SdDrawDocument* pDoc = pXImpressDocument->GetDocShell()->GetDoc();
    CPPUNIT_ASSERT_EQUAL(sal_uInt16(8), pDoc->GetSdPageCount(PageKind::Standard));
    uno::Reference<drawing::XMasterPagesSupplier> xMastersSupplier(mxComponent,
                                                                   uno::UNO_QUERY_THROW);
    xMastersSupplier->getMasterPages()->insertNewByIndex(1);
    SdPage* pOtherMaster = pDoc->GetMasterSdPage(1, PageKind::Standard);
    const OUString aLayoutName = pOtherMaster->GetLayoutName();
    const std::u16string_view aBaseLayoutName
        = std::u16string_view(aLayoutName).substr(0, aLayoutName.indexOf(SD_LT_SEPARATOR));
    CPPUNIT_ASSERT_EQUAL(0, pXImpressDocument->getPart());
    SfxUndoManager* pUndoManager = pXImpressDocument->GetDocShell()->GetUndoManager();
    const size_t nUndoCountBefore = pUndoManager->GetUndoActionCount();
    SdTestViewCallback aView;
    aView.m_aWholePartInvalidations.clear();

    // When the third, fourth and fifth slides are put under the second master, the way the
    // master slide templates assign a master to the selected slides:
    for (sal_uInt16 nPage = 2; nPage <= 4; ++nPage)
        pDoc->SetMasterPage(nPage, aBaseLayoutName, pDoc, false, false);
    CPPUNIT_ASSERT_EQUAL(static_cast<SdrPage*>(pOtherMaster),
                         &pDoc->GetSdPage(3, PageKind::Standard)->TRG_GetMasterPage());

    // Then those slides and their notes pages are invalidated whole, although the view shows none
    // of them. Without the accompanying fix in place, this test would have failed: nothing was
    // invalidated, and the previews of the slides kept showing the first master.
    CPPUNIT_ASSERT_EQUAL("2 3 4 "_ostr, wholePartInvalidationsInMode(aView, 0));
    CPPUNIT_ASSERT_EQUAL("2 3 4 "_ostr, wholePartInvalidationsInMode(aView, 2));

    // And when the change is undone, the slides are invalidated again.
    aView.m_aWholePartInvalidations.clear();
    while (pUndoManager->GetUndoActionCount() > nUndoCountBefore)
        pUndoManager->Undo();
    CPPUNIT_ASSERT(&pDoc->GetSdPage(3, PageKind::Standard)->TRG_GetMasterPage() != pOtherMaster);
    CPPUNIT_ASSERT_EQUAL("2 3 4 "_ostr, wholePartInvalidationsInMode(aView, 0));
}

namespace
{
/// The parts that the view saw invalidated in the given edit mode by an invalidation that covers
/// rArea, in twips, in ascending order and each followed by a space.
OString partsInvalidatedOver(const SdTestViewCallback& rView, int nWantedMode,
                             const tools::Rectangle& rArea)
{
    std::set<int> aParts;
    for (const auto& [eType, rPayload] : rView.m_aCallbacks)
    {
        if (eType != COKitCallbackType::INVALIDATE_TILES)
            continue;
        // The payload is "<x>, <y>, <width>, <height>, <part>, <mode>" or "EMPTY, <part>, <mode>".
        const cpo::uno::Sequence<OUString> aFields
            = comphelper::string::convertCommaSeparated(OUString::fromUtf8(rPayload));
        if (aFields.getLength() == 3 && aFields[0] == "EMPTY")
        {
            if (aFields[2].toInt32() == nWantedMode)
                aParts.insert(aFields[1].toInt32());
            continue;
        }
        if (aFields.getLength() < 6 || aFields[5].toInt32() != nWantedMode)
            continue;
        const sal_Int32 nLeft = aFields[0].toInt32();
        const sal_Int32 nTop = aFields[1].toInt32();
        const tools::Rectangle aInvalidated(nLeft, nTop, nLeft + aFields[2].toInt32(),
                                            nTop + aFields[3].toInt32());
        if (aInvalidated.Contains(rArea))
            aParts.insert(aFields[4].toInt32());
    }
    OStringBuffer aBuffer;
    for (const int nPart : aParts)
        aBuffer.append(OString::number(nPart) + " ");
    return aBuffer.makeStringAndClear();
}
}

CPPUNIT_TEST_FIXTURE(SdTiledRenderingTest, testMasterObjectInvalidatesItsSlides)
{
    // Given a presentation of 8 slides that share one master, shown in normal view on the first
    // slide:
    SdXImpressDocument* pXImpressDocument = createDoc("dummy.odp");
    SdDrawDocument* pDoc = pXImpressDocument->GetDocShell()->GetDoc();
    CPPUNIT_ASSERT_EQUAL(sal_uInt16(8), pDoc->GetSdPageCount(PageKind::Standard));
    CPPUNIT_ASSERT_EQUAL(0, pXImpressDocument->getEditMode());
    CPPUNIT_ASSERT_EQUAL(0, pXImpressDocument->getPart());
    SdPage* pMasterPage = pDoc->GetMasterSdPage(0, PageKind::Standard);
    SdTestViewCallback aView;

    // When an object is added to the master, as a background video is:
    const tools::Rectangle aObjectArea(Point(1000, 2000), Size(3000, 4000));
    rtl::Reference<SdrRectObj> pObject = new SdrRectObj(*pDoc, aObjectArea);
    aView.m_aCallbacks.clear();
    pMasterPage->InsertObject(pObject.get(), 0);

    // Then the area of the object is invalidated on every slide that uses the master, and the
    // slide preview on the notes page of each, although the view shows only the first slide.
    // Without the accompanying fix in place, this test would have failed: no slide was
    // invalidated, so the slides showed the master without the object until the document was
    // loaded again.
    const tools::Rectangle aObjectAreaInTwips
        = o3tl::convert(pObject->GetCurrentBoundRect(), o3tl::Length::mm100, o3tl::Length::twip);
    const SdrObject* pPreview
        = pDoc->GetSdPage(0, PageKind::Notes)->GetPresObj(PresObjKind::Page);
    CPPUNIT_ASSERT(pPreview);
    const tools::Rectangle aPreviewAreaInTwips
        = o3tl::convert(pPreview->GetCurrentBoundRect(), o3tl::Length::mm100, o3tl::Length::twip);
    CPPUNIT_ASSERT_EQUAL("0 1 2 3 4 5 6 7 "_ostr,
                         partsInvalidatedOver(aView, 0, aObjectAreaInTwips));
    CPPUNIT_ASSERT_EQUAL("0 1 2 3 4 5 6 7 "_ostr,
                         partsInvalidatedOver(aView, 2, aPreviewAreaInTwips));

    // And when the object is removed from the master again:
    aView.m_aCallbacks.clear();
    pMasterPage->RemoveObject(pObject->GetOrdNum());

    // Then the slides and the previews on their notes pages are invalidated over its area again.
    CPPUNIT_ASSERT_EQUAL("0 1 2 3 4 5 6 7 "_ostr,
                         partsInvalidatedOver(aView, 0, aObjectAreaInTwips));
    CPPUNIT_ASSERT_EQUAL("0 1 2 3 4 5 6 7 "_ostr,
                         partsInvalidatedOver(aView, 2, aPreviewAreaInTwips));
}

CPPUNIT_TEST_FIXTURE(SdTiledRenderingTest, testSlideLayoutKeepsOtherSlidesOfItsMaster)
{
    // Given a presentation of 8 slides that share one master, shown in normal view:
    SdXImpressDocument* pXImpressDocument = createDoc("dummy.odp");
    SdDrawDocument* pDoc = pXImpressDocument->GetDocShell()->GetDoc();
    CPPUNIT_ASSERT_EQUAL(sal_uInt16(8), pDoc->GetSdPageCount(PageKind::Standard));
    CPPUNIT_ASSERT_EQUAL(0, pXImpressDocument->getEditMode());
    SdTestViewCallback aView;
    aView.m_aWholePartInvalidations.clear();

    // When the second slide gets another layout, which leaves the background of the master as it
    // was:
    pDoc->GetSdPage(1, PageKind::Standard)->SetAutoLayout(AUTOLAYOUT_TITLE_CONTENT, true);

    // Then no other slide of the master and no notes page is invalidated whole. Without the
    // accompanying fix in place, this test would have failed: the master announced a change of its
    // background, and every slide of the master was invalidated.
    CPPUNIT_ASSERT_EQUAL(""_ostr, wholePartInvalidationsInMode(aView, 0, 1));
    CPPUNIT_ASSERT_EQUAL(""_ostr, wholePartInvalidationsInMode(aView, 2));
}

CPPUNIT_TEST_FIXTURE(SdTiledRenderingTest, testSlidePropertiesInMasterViewKeepsActualSlide)
{
    // Given a presentation of 8 slides and 9 masters, shown in master view on the last master:
    SdXImpressDocument* pXImpressDocument = createDoc("dummy.odp");
    SdDrawDocument* pDoc = pXImpressDocument->GetDocShell()->GetDoc();
    CPPUNIT_ASSERT_EQUAL(sal_uInt16(8), pDoc->GetSdPageCount(PageKind::Standard));
    uno::Reference<drawing::XMasterPagesSupplier> xMastersSupplier(mxComponent,
                                                                   uno::UNO_QUERY_THROW);
    uno::Reference<drawing::XDrawPages> xMasters = xMastersSupplier->getMasterPages();
    while (xMasters->getCount() < 9)
        xMasters->insertNewByIndex(xMasters->getCount());
    CPPUNIT_ASSERT_EQUAL(sal_uInt16(9), pDoc->GetMasterSdPageCount(PageKind::Standard));
    sd::ViewShell* pViewShell = pXImpressDocument->GetDocShell()->GetViewShell();
    SdPage* pFirstSlide = pDoc->GetSdPage(0, PageKind::Standard);
    CPPUNIT_ASSERT_EQUAL(pFirstSlide, pViewShell->GetActualPage());
    dispatchCommand(mxComponent, u".uno:SlideMasterPage"_ustr, {});
    CPPUNIT_ASSERT_EQUAL(1, pXImpressDocument->getEditMode());
    pXImpressDocument->setPart(8);

    // When the Slide Properties sidebar is toggled:
    dispatchCommand(mxComponent, u".uno:ModifyPage"_ustr, {});

    // Then the view still sits on the slide it came from. Without the accompanying fix in place,
    // this test would have failed: the position of the master in the master list was read as a
    // slide position, and with no ninth slide the view was left without a page, so the next
    // status bar update crashed.
    CPPUNIT_ASSERT_EQUAL(pFirstSlide, pViewShell->GetActualPage());
}

CPPUNIT_TEST_FIXTURE(SdTiledRenderingTest, testNewMasterInMasterViewNotifiesPartCount)
{
    // Given a presentation with one master, shown in master view:
    SdXImpressDocument* pXImpressDocument = createDoc("dummy.odp");
    sd::ViewShell* pViewShell = pXImpressDocument->GetDocShell()->GetViewShell();
    setupCOKitViewCallback(pViewShell->GetViewShellBase());
    dispatchCommand(mxComponent, u".uno:SlideMasterPage"_ustr, {});
    CPPUNIT_ASSERT_EQUAL(1, pXImpressDocument->getEditMode());
    CPPUNIT_ASSERT_EQUAL(1, pXImpressDocument->getParts());

    // When a new master is added:
    m_aDocumentSizeCondition.reset();
    dispatchCommand(mxComponent, u".uno:InsertMasterPage"_ustr, {});

    // Then the view hears that the size of the document changed, so the client asks for the new
    // count of parts, which is the count of masters in master view. Without the accompanying fix
    // in place, this test would have failed: nothing was sent, and the slide pane kept showing one
    // master.
    CPPUNIT_ASSERT_EQUAL(2, pXImpressDocument->getParts());
    CPPUNIT_ASSERT_EQUAL(osl::Condition::result_ok,
                         m_aDocumentSizeCondition.wait(std::chrono::seconds(2)));
}

CPPUNIT_TEST_FIXTURE(SdTiledRenderingTest, testA11yNumberedParagraphPrefix)
{
    // Given a text box whose first paragraph is "1. plain BOLD end", with screen reader support on:
    loadFromURL(m_directories.getURLFromSrc(u"/sd/qa/unit/a11y/data/bulleted-runs.fodp"));
    auto pXImpressDocument = dynamic_cast<SdXImpressDocument*>(mxComponent.get());
    CPPUNIT_ASSERT(pXImpressDocument);
    pXImpressDocument->initializeForTiledRendering({});
    SdTestViewCallback aView;
    sd::ViewShell* pViewShell = pXImpressDocument->GetDocShell()->GetViewShell();
    pViewShell->GetViewShell()->SetKitAccessibilityState(true);

    // When editing starts at the beginning of that paragraph:
    SdrView* pView = pViewShell->GetView();
    pView->MarkObj(pViewShell->GetActualPage()->GetObj(0), pView->GetSdrPageView());
    pXImpressDocument->postKeyEvent(COKitKeyEventType::DOWN, 0, KEY_RETURN);
    pXImpressDocument->postKeyEvent(COKitKeyEventType::UP, 0, KEY_RETURN);
    Scheduler::ProcessEventsToIdle();
    pXImpressDocument->postKeyEvent(COKitKeyEventType::DOWN, 0, KEY_MOD1 | KEY_HOME);
    pXImpressDocument->postKeyEvent(COKitKeyEventType::UP, 0, KEY_MOD1 | KEY_HOME);
    Scheduler::ProcessEventsToIdle();

    // Then the paragraph text has no list prefix, as the label is not part of it:
    CPPUNIT_ASSERT_EQUAL(std::string("plain BOLD end"),
                         aView.m_aA11yFocusedParagraph.get<std::string>("content"));
    // Without the fix, it was 6, the length of the first formatting run.
    CPPUNIT_ASSERT_EQUAL(0, aView.m_aA11yFocusedParagraph.get<int>("listPrefixLength", 0));
}

/// The payloads of the callbacks of type eType that rView was sent, in the order they arrived.
static std::vector<boost::property_tree::ptree> callbackPayloads(const SdTestViewCallback& rView,
                                                                 COKitCallbackType eType)
{
    std::vector<boost::property_tree::ptree> aPayloads;
    for (const auto& [eCallbackType, aPayload] : rView.m_aCallbacks)
    {
        if (eCallbackType != eType)
            continue;
        std::stringstream aStream(aPayload.getStr());
        boost::property_tree::read_json(aStream, aPayloads.emplace_back());
    }
    return aPayloads;
}

/// Clicks into the cell in column nColumn and row nRow of the first table on the first slide.
static void clickIntoCell(SdXImpressDocument* pXImpressDocument, sal_Int32 nColumn, sal_Int32 nRow)
{
    sd::ViewShell* pViewShell = pXImpressDocument->GetDocShell()->GetViewShell();
    SdPage* pPage = pViewShell->GetActualPage();
    sdr::table::SdrTableObj* pTableObject = nullptr;
    for (size_t nObject = 0; nObject < pPage->GetObjCount() && !pTableObject; ++nObject)
        pTableObject = dynamic_cast<sdr::table::SdrTableObj*>(pPage->GetObj(nObject));
    CPPUNIT_ASSERT(pTableObject);

    tools::Rectangle aCell;
    pTableObject->getCellBounds(sdr::table::CellPos(nColumn, nRow), aCell);
    const int nX = o3tl::toTwips(aCell.Center().X(), o3tl::Length::mm100);
    const int nY = o3tl::toTwips(aCell.Center().Y(), o3tl::Length::mm100);
    pXImpressDocument->postMouseEvent(COKitMouseEventType::BUTTONDOWN, nX, nY, 1, MOUSE_LEFT, 0);
    pXImpressDocument->postMouseEvent(COKitMouseEventType::BUTTONUP, nX, nY, 1, MOUSE_LEFT, 0);
    Scheduler::ProcessEventsToIdle();
    CPPUNIT_ASSERT(pViewShell->GetView()->IsTextEdit());
}

/// Turns screen reader support on and clicks into the first cell of the table on the first slide.
static void clickIntoFirstCell(SdXImpressDocument* pXImpressDocument)
{
    sd::ViewShell* pViewShell = pXImpressDocument->GetDocShell()->GetViewShell();
    pViewShell->GetViewShell()->SetKitAccessibilityState(true);
    clickIntoCell(pXImpressDocument, 0, 0);
}

CPPUNIT_TEST_FIXTURE(SdTiledRenderingTest, testA11yEditingInTableCell)
{
    // Given a slide with a table, with screen reader support on, when the user clicks into the
    // first cell:
    SdXImpressDocument* pXImpressDocument = createDoc("table.odp");
    SdTestViewCallback aView;
    clickIntoFirstCell(pXImpressDocument);
    SdrView* pView = pXImpressDocument->GetDocShell()->GetViewShell()->GetView();

    // Then the view is told that text editing started inside the selected object, the same as for
    // a text box. A cell of a slide table is not a spreadsheet cell, so "cell" is 0.
    std::vector<boost::property_tree::ptree> aStates
        = callbackPayloads(aView, COKitCallbackType::A11Y_EDITING_IN_SELECTION_STATE);
    CPPUNIT_ASSERT(!aStates.empty());
    CPPUNIT_ASSERT_EQUAL(1, aStates.back().get<int>("enabled", 0));
    CPPUNIT_ASSERT_EQUAL(0, aStates.back().get<int>("cell", -1));

    // When the user moves on to the next cell with Tab:
    aView.m_aCallbacks.clear();
    pXImpressDocument->postKeyEvent(COKitKeyEventType::DOWN, 0, KEY_TAB);
    pXImpressDocument->postKeyEvent(COKitKeyEventType::UP, 0, KEY_TAB);
    Scheduler::ProcessEventsToIdle();
    CPPUNIT_ASSERT(pView->IsTextEdit());

    // Then the view hears nothing about the selection or about editing, so text editing stays on
    // for it, and a screen reader does not announce the table again. The view is told about the
    // paragraph of the next cell, although both cells are empty.
    CPPUNIT_ASSERT(callbackPayloads(aView, COKitCallbackType::A11Y_SELECTION_CHANGED).empty());
    CPPUNIT_ASSERT(
        callbackPayloads(aView, COKitCallbackType::A11Y_EDITING_IN_SELECTION_STATE).empty());
    std::vector<boost::property_tree::ptree> aParagraphs
        = callbackPayloads(aView, COKitCallbackType::A11Y_FOCUS_CHANGED);
    CPPUNIT_ASSERT(!aParagraphs.empty());
    CPPUNIT_ASSERT_EQUAL(1, aParagraphs.back().get<int>("force", 0));

    // When the user leaves the cell with Escape, the table staying selected:
    pXImpressDocument->postKeyEvent(COKitKeyEventType::DOWN, 0, KEY_ESCAPE);
    pXImpressDocument->postKeyEvent(COKitKeyEventType::UP, 0, KEY_ESCAPE);
    Scheduler::ProcessEventsToIdle();
    CPPUNIT_ASSERT(!pView->IsTextEdit());

    // Then the view is told that text editing ended.
    aStates = callbackPayloads(aView, COKitCallbackType::A11Y_EDITING_IN_SELECTION_STATE);
    CPPUNIT_ASSERT(!aStates.empty());
    CPPUNIT_ASSERT_EQUAL(0, aStates.back().get<int>("enabled", 1));
}

CPPUNIT_TEST_FIXTURE(SdTiledRenderingTest, testA11yCellSelectionEndsTableEditing)
{
    // Given a table with screen reader support on, and text editing in its first cell:
    SdXImpressDocument* pXImpressDocument = createDoc("table.odp");
    SdTestViewCallback aView;
    clickIntoFirstCell(pXImpressDocument);
    SdrView* pView = pXImpressDocument->GetDocShell()->GetViewShell()->GetView();

    // When the user selects the first two cells with Shift+Down:
    aView.m_aCallbacks.clear();
    pXImpressDocument->postKeyEvent(COKitKeyEventType::DOWN, 0, KEY_SHIFT | KEY_DOWN);
    pXImpressDocument->postKeyEvent(COKitKeyEventType::UP, 0, KEY_SHIFT | KEY_DOWN);
    Scheduler::ProcessEventsToIdle();
    CPPUNIT_ASSERT(!pView->IsTextEdit());

    // Then the view is told that text editing ended.
    std::vector<boost::property_tree::ptree> aStates
        = callbackPayloads(aView, COKitCallbackType::A11Y_EDITING_IN_SELECTION_STATE);
    CPPUNIT_ASSERT(!aStates.empty());
    CPPUNIT_ASSERT_EQUAL(0, aStates.back().get<int>("enabled", 1));
}

CPPUNIT_TEST_FIXTURE(SdTiledRenderingTest, testA11ySelectedTableIsAnnounced)
{
    // Given a slide with a table whose first cell says "Hello", with screen reader support on:
    SdXImpressDocument* pXImpressDocument = createDoc("table.odp");
    SdTestViewCallback aView;
    sd::ViewShell* pViewShell = pXImpressDocument->GetDocShell()->GetViewShell();
    pViewShell->GetViewShell()->SetKitAccessibilityState(true);
    SdrView* pView = pViewShell->GetView();
    auto pTableObject
        = dynamic_cast<sdr::table::SdrTableObj*>(pViewShell->GetActualPage()->GetObj(0));
    CPPUNIT_ASSERT(pTableObject);
    uno::Reference<text::XText> xCellText(pTableObject->getTable()->getCellByPosition(0, 0),
                                          uno::UNO_QUERY_THROW);
    xCellText->setString(u"Hello"_ustr);

    // When the table gets selected:
    pView->MarkObj(pTableObject, pView->GetSdrPageView());
    Scheduler::ProcessEventsToIdle();

    // Then the view is told about the selected table and about the text in its cells.
    std::vector<boost::property_tree::ptree> aSelections
        = callbackPayloads(aView, COKitCallbackType::A11Y_SELECTION_CHANGED);
    CPPUNIT_ASSERT(!aSelections.empty());
    CPPUNIT_ASSERT_EQUAL(std::string("create"), aSelections.back().get<std::string>("action"));
    CPPUNIT_ASSERT(aSelections.back().get<std::string>("text", "").starts_with("Hello"));

    // When the selected table is deleted:
    pView->DeleteMarkedObj();
    Scheduler::ProcessEventsToIdle();

    // Then the view is told that the selected table was deleted.
    aSelections = callbackPayloads(aView, COKitCallbackType::A11Y_SELECTION_CHANGED);
    CPPUNIT_ASSERT(!aSelections.empty());
    CPPUNIT_ASSERT_EQUAL(std::string("delete"), aSelections.back().get<std::string>("action"));
}

CPPUNIT_TEST_FIXTURE(SdTiledRenderingTest, testA11yEditingInNewTableRow)
{
    // Given a table of two rows with screen reader support on, and text editing in its first cell:
    SdXImpressDocument* pXImpressDocument = createDoc("table.odp");
    SdTestViewCallback aView;
    clickIntoFirstCell(pXImpressDocument);

    // When the user inserts a row below the first one, clicks off the table and then clicks into
    // the cell of the new row:
    dispatchCommand(mxComponent, u".uno:InsertRowsAfter"_ustr, {});
    pXImpressDocument->postMouseEvent(COKitMouseEventType::BUTTONDOWN, 100, 100, 1, MOUSE_LEFT, 0);
    pXImpressDocument->postMouseEvent(COKitMouseEventType::BUTTONUP, 100, 100, 1, MOUSE_LEFT, 0);
    Scheduler::ProcessEventsToIdle();
    aView.m_aCallbacks.clear();
    clickIntoCell(pXImpressDocument, 0, 1);

    // Then the view is told that text editing started, the same as for a cell that was there
    // before, and it is told about the paragraph of the new cell.
    std::vector<boost::property_tree::ptree> aStates
        = callbackPayloads(aView, COKitCallbackType::A11Y_EDITING_IN_SELECTION_STATE);
    CPPUNIT_ASSERT(!aStates.empty());
    CPPUNIT_ASSERT_EQUAL(1, aStates.back().get<int>("enabled", 0));
    CPPUNIT_ASSERT(!callbackPayloads(aView, COKitCallbackType::A11Y_FOCUS_CHANGED).empty());

    // When the row is deleted, undo brings it back, and the user clicks into its cell again:
    dispatchCommand(mxComponent, u".uno:DeleteRows"_ustr, {});
    dispatchCommand(mxComponent, u".uno:Undo"_ustr, {});
    pXImpressDocument->postMouseEvent(COKitMouseEventType::BUTTONDOWN, 100, 100, 1, MOUSE_LEFT, 0);
    pXImpressDocument->postMouseEvent(COKitMouseEventType::BUTTONUP, 100, 100, 1, MOUSE_LEFT, 0);
    Scheduler::ProcessEventsToIdle();
    aView.m_aCallbacks.clear();
    clickIntoCell(pXImpressDocument, 0, 1);

    // Then the view is told that text editing started.
    aStates = callbackPayloads(aView, COKitCallbackType::A11Y_EDITING_IN_SELECTION_STATE);
    CPPUNIT_ASSERT(!aStates.empty());
    CPPUNIT_ASSERT_EQUAL(1, aStates.back().get<int>("enabled", 0));
}

CPPUNIT_TEST_FIXTURE(SdTiledRenderingTest, testA11yEditingInLargeTable)
{
    // Given a slide with screen reader support on, and a table of 11 columns and 10 rows on it:
    SdXImpressDocument* pXImpressDocument = createDoc("dummy.odp");
    SdTestViewCallback aView;
    pXImpressDocument->GetDocShell()->GetViewShell()->GetViewShell()->SetKitAccessibilityState(
        true);
    dispatchCommand(mxComponent, u".uno:InsertTable"_ustr,
                    { comphelper::makePropertyValue(u"Columns"_ustr, sal_Int32(11)),
                      comphelper::makePropertyValue(u"Rows"_ustr, sal_Int32(10)) });

    // When the user clicks into the last cell, which is cell 110:
    aView.m_aCallbacks.clear();
    clickIntoCell(pXImpressDocument, 10, 9);

    // Then the view is told that text editing started, the same as for the first cell.
    // Without the accompanying fix in place, the view was told nothing for any cell after the
    // first 100.
    std::vector<boost::property_tree::ptree> aStates
        = callbackPayloads(aView, COKitCallbackType::A11Y_EDITING_IN_SELECTION_STATE);
    CPPUNIT_ASSERT(!aStates.empty());
    CPPUNIT_ASSERT_EQUAL(1, aStates.back().get<int>("enabled", 0));

    // When the user inserts a row below the last one, clicks off the table and then clicks into
    // the last cell of the new row:
    dispatchCommand(mxComponent, u".uno:InsertRowsAfter"_ustr, {});
    pXImpressDocument->postMouseEvent(COKitMouseEventType::BUTTONDOWN, 100, 100, 1, MOUSE_LEFT, 0);
    pXImpressDocument->postMouseEvent(COKitMouseEventType::BUTTONUP, 100, 100, 1, MOUSE_LEFT, 0);
    Scheduler::ProcessEventsToIdle();
    aView.m_aCallbacks.clear();
    clickIntoCell(pXImpressDocument, 10, 10);

    // Then the view is told that text editing started.
    aStates = callbackPayloads(aView, COKitCallbackType::A11Y_EDITING_IN_SELECTION_STATE);
    CPPUNIT_ASSERT(!aStates.empty());
    CPPUNIT_ASSERT_EQUAL(1, aStates.back().get<int>("enabled", 0));
}

CPPUNIT_TEST_FIXTURE(SdTiledRenderingTest, testA11yEditingInPlaceholderTable)
{
    // Given a new slide with screen reader support on, and a table inserted into the empty
    // content placeholder of its layout, so that the table is a presentation object:
    SdXImpressDocument* pXImpressDocument = createDoc("dummy.odp");
    SdTestViewCallback aView;
    sd::ViewShell* pViewShell = pXImpressDocument->GetDocShell()->GetViewShell();
    pViewShell->GetViewShell()->SetKitAccessibilityState(true);
    dispatchCommand(mxComponent, u".uno:InsertPage"_ustr, {});
    Scheduler::ProcessEventsToIdle();
    dispatchCommand(mxComponent, u".uno:InsertTable"_ustr,
                    { comphelper::makePropertyValue(u"Columns"_ustr, sal_Int32(5)),
                      comphelper::makePropertyValue(u"Rows"_ustr, sal_Int32(3)) });
    SdPage* pPage = pViewShell->GetActualPage();
    sdr::table::SdrTableObj* pTableObject = nullptr;
    for (size_t nObject = 0; nObject < pPage->GetObjCount() && !pTableObject; ++nObject)
        pTableObject = dynamic_cast<sdr::table::SdrTableObj*>(pPage->GetObj(nObject));
    CPPUNIT_ASSERT(pTableObject);
    CPPUNIT_ASSERT(pPage->GetPresObjKind(pTableObject) != PresObjKind::NONE);
    // When the user clicks into a cell of that table:
    aView.m_aCallbacks.clear();
    clickIntoCell(pXImpressDocument, 1, 1);

    // Then the view is told that text editing started, the same as for a table outside a
    // placeholder.
    // Without the accompanying fix in place, the view was told nothing, because the table was
    // exposed as an embedded object without cells.
    std::vector<boost::property_tree::ptree> aStates
        = callbackPayloads(aView, COKitCallbackType::A11Y_EDITING_IN_SELECTION_STATE);
    CPPUNIT_ASSERT(!aStates.empty());
    CPPUNIT_ASSERT_EQUAL(1, aStates.back().get<int>("enabled", 0));
}

CPPUNIT_TEST_FIXTURE(SdTiledRenderingTest, testA11yEditingAfterTextReplaced)
{
    // Given a text box with screen reader support on:
    loadFromURL(m_directories.getURLFromSrc(u"/sd/qa/unit/a11y/data/bulleted-runs.fodp"));
    auto pXImpressDocument = dynamic_cast<SdXImpressDocument*>(mxComponent.get());
    CPPUNIT_ASSERT(pXImpressDocument);
    pXImpressDocument->initializeForTiledRendering({});
    SdTestViewCallback aView;
    sd::ViewShell* pViewShell = pXImpressDocument->GetDocShell()->GetViewShell();
    pViewShell->GetViewShell()->SetKitAccessibilityState(true);
    SdrView* pView = pViewShell->GetView();
    SdrObject* pShape = pViewShell->GetActualPage()->GetObj(0);

    // When its text is replaced with four paragraphs while nobody edits it, and the user then
    // starts to edit it:
    uno::Reference<text::XText> xText(pShape->getUnoShape(), uno::UNO_QUERY_THROW);
    xText->setString(u"one\ntwo\nthree\nfour"_ustr);
    Scheduler::ProcessEventsToIdle();
    aView.m_aCallbacks.clear();
    pView->MarkObj(pShape, pView->GetSdrPageView());
    pXImpressDocument->postKeyEvent(COKitKeyEventType::DOWN, 0, KEY_RETURN);
    pXImpressDocument->postKeyEvent(COKitKeyEventType::UP, 0, KEY_RETURN);
    Scheduler::ProcessEventsToIdle();
    CPPUNIT_ASSERT(pView->IsTextEdit());

    // Then the view is told that text editing started.
    std::vector<boost::property_tree::ptree> aStates
        = callbackPayloads(aView, COKitCallbackType::A11Y_EDITING_IN_SELECTION_STATE);
    CPPUNIT_ASSERT(!aStates.empty());
    CPPUNIT_ASSERT_EQUAL(1, aStates.back().get<int>("enabled", 0));
}

CPPUNIT_TEST_FIXTURE(SdTiledRenderingTest, testA11yReplacedParagraphsReleased)
{
    // Given a text box of ten paragraphs that was edited with screen reader support on:
    loadFromURL(m_directories.getURLFromSrc(u"/sd/qa/unit/a11y/data/bulleted-runs.fodp"));
    auto pXImpressDocument = dynamic_cast<SdXImpressDocument*>(mxComponent.get());
    CPPUNIT_ASSERT(pXImpressDocument);
    pXImpressDocument->initializeForTiledRendering({});
    SdTestViewCallback aView;
    sd::ViewShell* pViewShell = pXImpressDocument->GetDocShell()->GetViewShell();
    pViewShell->GetViewShell()->SetKitAccessibilityState(true);
    SdrView* pView = pViewShell->GetView();
    SdrObject* pShape = pViewShell->GetActualPage()->GetObj(0);
    const auto xText = pShape->getUnoShape().queryThrow<text::XText>();
    xText->setString(u"1\n2\n3\n4\n5\n6\n7\n8\n9\n10"_ustr);
    auto pressKey = [pXImpressDocument](int nKeyCode) {
        pXImpressDocument->postKeyEvent(COKitKeyEventType::DOWN, 0, nKeyCode);
        pXImpressDocument->postKeyEvent(COKitKeyEventType::UP, 0, nKeyCode);
        Scheduler::ProcessEventsToIdle();
    };
    auto startEditing = [&] {
        pView->MarkObj(pShape, pView->GetSdrPageView());
        pressKey(KEY_RETURN);
        CPPUNIT_ASSERT(pView->IsTextEdit());
    };
    startEditing();
    pressKey(KEY_ESCAPE);
    std::vector<uno::WeakReference<css::accessibility::XAccessible>> aParagraphs;
    {
        const uno::Reference<css::accessibility::XAccessibleContext> xSlide
            = pViewShell->GetActiveWindow()->GetAccessible()->getAccessibleContext();
        for (sal_Int64 i = 0; i < xSlide->getAccessibleChildCount() && aParagraphs.empty(); ++i)
        {
            const uno::Reference<css::accessibility::XAccessibleContext> xChild
                = xSlide->getAccessibleChild(i)->getAccessibleContext();
            for (sal_Int64 j = 0; j < xChild->getAccessibleChildCount(); ++j)
                aParagraphs.emplace_back(xChild->getAccessibleChild(j));
        }
    }
    CPPUNIT_ASSERT_EQUAL(size_t(10), aParagraphs.size());
    auto countAlive = [&aParagraphs] {
        return std::ranges::count_if(aParagraphs,
                                     [](const auto& rParagraph) { return rParagraph.get().is(); });
    };
    CPPUNIT_ASSERT_EQUAL(std::ptrdiff_t(10), countAlive());

    // When its text is replaced while nobody edits it, and the user edits it again, which replaces
    // the objects of all its paragraphs:
    xText->setString(u"1\n2\n3\n4\n5\n6\n7\n8\n9\n10\n11\n12"_ustr);
    Scheduler::ProcessEventsToIdle();
    CPPUNIT_ASSERT_EQUAL(std::ptrdiff_t(10), countAlive());
    startEditing();

    // Then none of the old objects is kept.
    // Without the fix, the screen reader support kept all ten objects.
    CPPUNIT_ASSERT_EQUAL(std::ptrdiff_t(0), countAlive());
}

CPPUNIT_TEST_FIXTURE(SdTiledRenderingTest, testA11yEditTextShortenedMeanwhile)
{
    // Given a text box of ten paragraphs that was edited with screen reader support on:
    loadFromURL(m_directories.getURLFromSrc(u"/sd/qa/unit/a11y/data/bulleted-runs.fodp"));
    auto pXImpressDocument = dynamic_cast<SdXImpressDocument*>(mxComponent.get());
    CPPUNIT_ASSERT(pXImpressDocument);
    pXImpressDocument->initializeForTiledRendering({});
    SdTestViewCallback aView;
    sd::ViewShell* pViewShell = pXImpressDocument->GetDocShell()->GetViewShell();
    pViewShell->GetViewShell()->SetKitAccessibilityState(true);
    SdrView* pView = pViewShell->GetView();
    SdrObject* pShape = pViewShell->GetActualPage()->GetObj(0);
    const auto xText = pShape->getUnoShape().queryThrow<text::XText>();
    xText->setString(u"1\n2\n3\n4\n5\n6\n7\n8\n9\n10"_ustr);
    auto pressKey = [pXImpressDocument](int nKeyCode) {
        pXImpressDocument->postKeyEvent(COKitKeyEventType::DOWN, 0, nKeyCode);
        pXImpressDocument->postKeyEvent(COKitKeyEventType::UP, 0, nKeyCode);
        Scheduler::ProcessEventsToIdle();
    };
    auto startEditing = [&] {
        pView->MarkObj(pShape, pView->GetSdrPageView());
        pressKey(KEY_RETURN);
        CPPUNIT_ASSERT(pView->IsTextEdit());
    };
    startEditing();
    pressKey(KEY_ESCAPE);

    // When its text is replaced with two paragraphs through the API while nobody edits it, and the
    // user edits it again:
    xText->setString(u"one\ntwo"_ustr);
    Scheduler::ProcessEventsToIdle();
    startEditing();

    // Then the paragraph with the caret is reported.
    // Without the fix, reading the text of a removed paragraph's object aborted a debug build.
    CPPUNIT_ASSERT_EQUAL(std::string("two"),
                         aView.m_aA11yFocusedParagraph.get<std::string>("content", ""));
}

// A view that shows the slide of another view's text edit keeps the cursor of its window. The
// outliner view that follows that text edit in this view goes away with the text edit, so a text
// edit of this view must not find the cursor of that outliner view on the window and restore it at
// its end.
CPPUNIT_TEST_FIXTURE(SdTiledRenderingTest, testShowPageKeepsWindowCursor)
{
    SdXImpressDocument* pXImpressDocument = createDoc("2slides.odp");
    const int nView1 = KitHelper::getCurrentView();
    KitHelper::createView();
    pXImpressDocument->initializeForTiledRendering({});
    const int nView2 = KitHelper::getCurrentView();
    pXImpressDocument->setPart(1);
    Scheduler::ProcessEventsToIdle();

    // The first view edits the title of the first slide.
    KitHelper::setView(nView1);
    sd::ViewShell* pViewShell1 = pXImpressDocument->GetDocShell()->GetViewShell();
    SdrView* pView1 = pViewShell1->GetView();
    pView1->SdrBeginTextEdit(pViewShell1->GetActualPage()->GetObj(0));
    CPPUNIT_ASSERT(pView1->GetTextEditObject());

    // The second view goes to the first slide.
    KitHelper::setView(nView2);
    sd::ViewShell* pViewShell2 = pXImpressDocument->GetDocShell()->GetViewShell();
    CPPUNIT_ASSERT(pViewShell1 != pViewShell2);
    vcl::Window* pWindow2 = pViewShell2->GetActiveWindow();
    vcl::Cursor* pCursor2 = pWindow2->GetCursor();
    pXImpressDocument->setPart(0);
    Scheduler::ProcessEventsToIdle();
    CPPUNIT_ASSERT_EQUAL(0, pXImpressDocument->getPart());

    // Without the fix in place, the window of the second view showed the cursor of the outliner
    // view that the first view's text edit deletes when it ends.
    CPPUNIT_ASSERT_EQUAL(pCursor2, pWindow2->GetCursor());
}

/// Puts a link to rURL at the cursor of the text being edited, with the cursor just after it.
static void insertLinkAtCursor(SdrView* pView, const OUString& rURL)
{
    OutlinerView* pOutlinerView = pView->GetTextEditOutlinerView();
    CPPUNIT_ASSERT(pOutlinerView);
    pOutlinerView->InsertField(
        SvxFieldItem(SvxURLField(rURL, u"link"_ustr, SvxURLFormat::Repr), EE_FEATURE_FIELD));
    CPPUNIT_ASSERT(pOutlinerView->GetFieldAtSelection(/*AlsoCheckBeforeCursor=*/true));
}

CPPUNIT_TEST_FIXTURE(SdTiledRenderingTest, testOpenHyperlinkOnlyOrdinaryProtocols)
{
    SdXImpressDocument* pXImpressDocument = createDoc("2slides.odp");
    SdTestViewCallback aView;
    sd::ViewShell* pViewShell = pXImpressDocument->GetDocShell()->GetViewShell();
    SdrView* pView = pViewShell->GetView();
    SdrObject* pTitle = pViewShell->GetActualPage()->GetObj(0);
    pView->MarkObj(pTitle, pView->GetSdrPageView());
    pView->SdrBeginTextEdit(pTitle);
    CPPUNIT_ASSERT(pView->GetTextEditObject());

    // A link to a dispatch command is not passed to the client.
    insertLinkAtCursor(pView, u".uno:About"_ustr);
    pViewShell->GetViewFrame()->GetDispatcher()->Execute(SID_OPEN_HYPERLINK, SfxCallMode::SYNCHRON);
    CPPUNIT_ASSERT(aView.m_aHyperlinkClicked.isEmpty());

    // A web link is.
    insertLinkAtCursor(pView, u"https://www.example.com/"_ustr);
    pViewShell->GetViewFrame()->GetDispatcher()->Execute(SID_OPEN_HYPERLINK, SfxCallMode::SYNCHRON);
    CPPUNIT_ASSERT_EQUAL("https://www.example.com/"_ostr, aView.m_aHyperlinkClicked);
}

CPPUNIT_TEST_FIXTURE(SdTiledRenderingTest, testTextColumnsFillInEditMode)
{
    // Given a rectangle shape with its text in three columns, much taller than its three lines of
    // text:
    SdXImpressDocument* pXImpressDocument = createDoc("2slides.odp");
    sd::ViewShell* pViewShell = pXImpressDocument->GetDocShell()->GetViewShell();
    SdrView* pView = pViewShell->GetView();
    rtl::Reference<SdrObjCustomShape> pShape = new SdrObjCustomShape(*pXImpressDocument->GetDoc());
    const OUString aType(u"rectangle"_ustr);
    pShape->MergeDefaultAttributes(&aType);
    pShape->SetLogicRect(::tools::Rectangle(Point(1000, 1000), Size(15000, 8000)));
    SfxItemSet aSet(pShape->GetMergedItemSet());
    aSet.Put(SdrTextHorzAdjustItem(SDRTEXTHORZADJUST_BLOCK));
    aSet.Put(makeSdrTextAutoGrowHeightItem(false));
    pShape->SetMergedItemSet(aSet);
    pShape->SetTextColumnsNumber(3);
    pViewShell->GetActualPage()->InsertObject(pShape.get());
    pShape->SetText(u"A\nB\nC"_ustr);

    // When editing its text:
    pView->MarkObj(pShape.get(), pView->GetSdrPageView());
    pView->SdrBeginTextEdit(pShape.get());
    SdrOutliner* pOutliner = pView->GetTextEditOutliner();
    CPPUNIT_ASSERT(pOutliner);
    CPPUNIT_ASSERT_EQUAL(sal_Int32(3), pOutliner->GetParagraphCount());

    // Then all three lines stay in the first column, as they are outside edit mode, so the text
    // is as high as the three lines together:
    const EditEngine& rEditEngine = pOutliner->GetEditEngine();
    sal_uInt32 nLinesHeight = 0;
    for (sal_Int32 nPara = 0; nPara < 3; ++nPara)
        nLinesHeight += rEditEngine.GetTextHeight(nPara);
    // Without the fix in place, the lines were spread over the three columns, and the text was
    // only as high as one line.
    CPPUNIT_ASSERT_EQUAL(nLinesHeight, rEditEngine.GetTextHeight());
}

namespace
{
/// The spreadsheet object of embedded-spreadsheet.odp that holds the revenue table.
SdrOle2Obj* revenueSheetOf(sd::ViewShell& rViewShell)
{
    SdrOle2Obj* pSheet = nullptr;
    for (const rtl::Reference<SdrObject>& pObject : *rViewShell.getCurrentPage())
    {
        SdrOle2Obj* pOle = dynamic_cast<SdrOle2Obj*>(pObject.get());
        // the larger of the two sheets holds the table
        if (pOle && (!pSheet || pOle->GetLogicRect().GetWidth() > pSheet->GetLogicRect().GetWidth()))
            pSheet = pOle;
    }
    CPPUNIT_ASSERT(pSheet);
    return pSheet;
}

/// The spreadsheet object of embedded-spreadsheet.odp that holds the revenue table, active in
/// place in the view after this.
SdrOle2Obj* activateRevenueSheet(sd::ViewShell& rViewShell)
{
    SdrOle2Obj* pSheet = revenueSheetOf(rViewShell);
    rViewShell.ActivateObject(pSheet, embed::EmbedVerbs::MS_OLEVERB_PRIMARY);
    Scheduler::ProcessEventsToIdle();
    return pSheet;
}

/// The rectangle of the last payload of the type that the view was sent, empty for none.
tools::Rectangle lastRectangleOf(const SdTestViewCallback& rView, COKitCallbackType eType)
{
    for (auto it = rView.m_aCallbacks.rbegin(); it != rView.m_aCallbacks.rend(); ++it)
    {
        if (it->first != eType || it->second == "EMPTY")
            continue;
        cpo::uno::Sequence<OUString> aFields
            = comphelper::string::convertCommaSeparated(OUString::fromUtf8(it->second));
        CPPUNIT_ASSERT(aFields.getLength() >= 4);
        return tools::Rectangle(Point(aFields[0].toInt32(), aFields[1].toInt32()),
                                Size(aFields[2].toInt32(), aFields[3].toInt32()));
    }
    return {};
}

uno::Reference<table::XCellRange> firstSheetOf(const SdrOle2Obj& rSheet)
{
    uno::Reference<sheet::XSpreadsheetDocument> xDocument(rSheet.getXModel(), uno::UNO_QUERY);
    CPPUNIT_ASSERT(xDocument.is());
    uno::Reference<container::XIndexAccess> xSheets(xDocument->getSheets(), uno::UNO_QUERY);
    return uno::Reference<table::XCellRange>(xSheets->getByIndex(0), uno::UNO_QUERY);
}

void typeText(SdXImpressDocument& rDocument, std::string_view aText)
{
    for (char c : aText)
    {
        rDocument.postKeyEvent(COKitKeyEventType::DOWN, c, 0);
        rDocument.postKeyEvent(COKitKeyEventType::UP, c, 0);
    }
    Scheduler::ProcessEventsToIdle();
}
}

CPPUNIT_TEST_FIXTURE(SdTiledRenderingTest, testEmbeddedSpreadsheetEditInPlace)
{
    // Given a slide with a spreadsheet that shows A1:J21 of its sheet, active in place:
    comphelper::COKit::setCompatFlag(comphelper::COKit::Compat::scPrintTwipsMsgs);
    comphelper::ScopeGuard aResetFlags([] { comphelper::COKit::resetCompatFlag(); });
    SdXImpressDocument* pXImpressDocument = createDoc("embedded-spreadsheet.odp");
    SdTestViewCallback aView;
    sd::ViewShell* pViewShell = pXImpressDocument->GetDocShell()->GetViewShell();
    SdrOle2Obj* pSheet = activateRevenueSheet(*pViewShell);
    SfxInPlaceClient* pIPClient = pViewShell->GetViewShell()->GetIPClient();
    CPPUNIT_ASSERT(pIPClient);
    comphelper::ScopeGuard aLeave([pIPClient] {
        pIPClient->DeactivateObject();
        Scheduler::ProcessEventsToIdle();
    });
    // The cell cursor shows on A1, at the corner of the object.
    const Point aCorner = o3tl::convert(pIPClient->GetObjArea().TopLeft(), o3tl::Length::mm100,
                                        o3tl::Length::twip);
    tools::Rectangle aCursor = lastRectangleOf(aView, COKitCallbackType::CELL_CURSOR);
    CPPUNIT_ASSERT_DOUBLES_EQUAL(double(aCorner.X()), double(aCursor.Left()), 1.0);
    CPPUNIT_ASSERT_DOUBLES_EQUAL(double(aCorner.Y()), double(aCursor.Top()), 1.0);

    // When B2 is clicked, in the middle of its 1280 x 256 twips, and 777 is typed into it:
    aView.m_aCallbacks.clear();
    const Point aB2(aCorner.X() + 1280 + 640, aCorner.Y() + 256 + 128);
    pXImpressDocument->postMouseEvent(COKitMouseEventType::BUTTONDOWN, aB2.X(), aB2.Y(), 1,
                                      MOUSE_LEFT, 0);
    pXImpressDocument->postMouseEvent(COKitMouseEventType::BUTTONUP, aB2.X(), aB2.Y(), 1,
                                      MOUSE_LEFT, 0);
    Scheduler::ProcessEventsToIdle();

    // Then the cell cursor goes to B2, in the coordinates of the slide. Without the fix, the
    // click went to the slide and the spreadsheet reported nothing.
    aCursor = lastRectangleOf(aView, COKitCallbackType::CELL_CURSOR);
    CPPUNIT_ASSERT_DOUBLES_EQUAL(double(aCorner.X() + 1280), double(aCursor.Left()), 1.0);
    CPPUNIT_ASSERT_DOUBLES_EQUAL(double(aCorner.Y() + 256), double(aCursor.Top()), 1.0);

    typeText(*pXImpressDocument, "777");
    // The caret of the cell shows in the coordinates of the slide too, inside B2.
    bool bCaretInB2 = false;
    for (const std::pair<COKitCallbackType, OString>& rCallback : aView.m_aCallbacks)
    {
        if (rCallback.first != COKitCallbackType::INVALIDATE_VISIBLE_CURSOR)
            continue;
        boost::property_tree::ptree aTree;
        std::stringstream aStream((std::string(rCallback.second)));
        boost::property_tree::read_json(aStream, aTree);
        cpo::uno::Sequence<OUString> aFields = comphelper::string::convertCommaSeparated(
            OUString::fromUtf8(aTree.get<std::string>("rectangle")));
        const Point aCaret(aFields[0].toInt32(), aFields[1].toInt32());
        // the edit area of the cell reaches a little over its edges
        tools::Rectangle aB2Area(aCursor.TopLeft(), Size(1280, 256));
        aB2Area.expand(15);
        bCaretInB2 = aB2Area.Contains(aCaret);
        // the caret is given in the document alone, not relative to a point of the sheet
        CPPUNIT_ASSERT(!aTree.get_optional<std::string>("refpoint"));
    }
    CPPUNIT_ASSERT(bCaretInB2);

    pXImpressDocument->postKeyEvent(COKitKeyEventType::DOWN, 0, KEY_RETURN);
    pXImpressDocument->postKeyEvent(COKitKeyEventType::UP, 0, KEY_RETURN);
    Scheduler::ProcessEventsToIdle();

    // And Enter puts 777 into B2 and goes on to B3.
    CPPUNIT_ASSERT_EQUAL(u"777"_ustr, firstSheetOf(*pSheet)->getCellByPosition(1, 1)->getFormula());
    aCursor = lastRectangleOf(aView, COKitCallbackType::CELL_CURSOR);
    CPPUNIT_ASSERT_DOUBLES_EQUAL(double(aCorner.Y() + 512), double(aCursor.Top()), 1.0);

    // The cursor of the view of the spreadsheet is no cursor of another view of the slide.
    for (const std::pair<COKitCallbackType, OString>& rCallback : aView.m_aCallbacks)
        CPPUNIT_ASSERT(rCallback.first != COKitCallbackType::CELL_VIEW_CURSOR);
}

CPPUNIT_TEST_FIXTURE(SdTiledRenderingTest, testEmbeddedSpreadsheetVectorContentFollowsTyping)
{
    // Given a view that draws the slide from its objects, with the revenue spreadsheet active in
    // place and B2 selected:
    SdXImpressDocument* pXImpressDocument = createDoc("embedded-spreadsheet.odp");
    SdTestViewCallback aView;
    sd::ViewShell* pViewShell = pXImpressDocument->GetDocShell()->GetViewShell();
    pViewShell->GetViewShell()->setDrawsFromObjects(true);
    const OString aPartId = pViewShell->getCurrentPage()->GetGuid().getString();
    {
        // the client holds the slide
        tools::JsonWriter aWriter;
        const OString aCommand = ".uno:VectorPrimitives?partid=" + aPartId + "&mode=0";
        pXImpressDocument->getCommandValues(aWriter,
                                            KitParsedCommand::parse(std::string_view(aCommand)));
        aWriter.finishAndGetAsOString();
    }
    SdrOle2Obj* pSheet = activateRevenueSheet(*pViewShell);
    SfxInPlaceClient* pIPClient = pViewShell->GetViewShell()->GetIPClient();
    CPPUNIT_ASSERT(pIPClient);
    comphelper::ScopeGuard aLeave([pIPClient] {
        pIPClient->DeactivateObject();
        Scheduler::ProcessEventsToIdle();
    });
    const Point aCorner = o3tl::convert(pIPClient->GetObjArea().TopLeft(), o3tl::Length::mm100,
                                        o3tl::Length::twip);
    const Point aB2(aCorner.X() + 1280 + 640, aCorner.Y() + 256 + 128);
    pXImpressDocument->postMouseEvent(COKitMouseEventType::BUTTONDOWN, aB2.X(), aB2.Y(), 1,
                                      MOUSE_LEFT, 0);
    pXImpressDocument->postMouseEvent(COKitMouseEventType::BUTTONUP, aB2.X(), aB2.Y(), 1,
                                      MOUSE_LEFT, 0);
    Scheduler::ProcessEventsToIdle();
    {
        tools::JsonWriter aWriter;
        pXImpressDocument->pushVectorPrimitivesDelta(aWriter, std::string_view(aPartId), 0);
        aWriter.finishAndGetAsOString();
    }

    // When 777 is typed into the cell, which is not put into the cell yet:
    typeText(*pXImpressDocument, "777");
    CPPUNIT_ASSERT_EQUAL(u"245000"_ustr,
                         firstSheetOf(*pSheet)->getCellByPosition(1, 1)->getFormula());

    // Then the slide sends the spreadsheet again, with the text being typed and the cells around
    // it. Without the fix, the slide kept the picture of the spreadsheet from before it was
    // active.
    tools::JsonWriter aWriter;
    pXImpressDocument->pushVectorPrimitivesDelta(aWriter, std::string_view(aPartId), 0);
    const OString aDelta = aWriter.finishAndGetAsOString();
    const OString aId = OString::number(sal_Int64(pSheet->GetUniqueID()));
    CPPUNIT_ASSERT(aDelta.indexOf(rtl::Concat2View("\"id\": " + aId)) >= 0);
    CPPUNIT_ASSERT(aDelta.indexOf("\"text\": \"777\"") >= 0);
    CPPUNIT_ASSERT(aDelta.indexOf("\"text\": \"Revenue\"") >= 0);
}

CPPUNIT_TEST_FIXTURE(SdTiledRenderingTest, testObjectSentAgainGoesOutUnchanged)
{
    // A client that laid a change on an object which the engine refused gets the object as it
    // stands with the next delta, though the object did not change.
    SdXImpressDocument* pXImpressDocument = createDoc("dummy.odp");
    sd::ViewShell* pViewShell = pXImpressDocument->GetDocShell()->GetViewShell();
    pViewShell->GetViewShell()->setDrawsFromObjects(true);
    SdPage* pPage = pViewShell->getCurrentPage();
    CPPUNIT_ASSERT(pPage->GetObjCount() > 0);
    const sal_uInt64 nObjectId = pPage->GetObj(0)->GetUniqueID();
    const OString aPartId = pPage->GetGuid().getString();
    const auto pushedDelta = [pXImpressDocument, &aPartId]() {
        tools::JsonWriter aWriter;
        pXImpressDocument->pushVectorPrimitivesDelta(aWriter, std::string_view(aPartId), 0);
        return aWriter.finishAndGetAsOString();
    };
    {
        // the client holds the slide
        tools::JsonWriter aWriter;
        const OString aCommand = ".uno:VectorPrimitives?partid=" + aPartId + "&mode=0";
        pXImpressDocument->getCommandValues(aWriter,
                                            KitParsedCommand::parse(std::string_view(aCommand)));
        aWriter.finishAndGetAsOString();
    }
    const OString aEntry = "\"id\": " + OString::number(sal_Int64(nObjectId));
    CPPUNIT_ASSERT(pushedDelta().indexOf(aEntry) < 0);

    pXImpressDocument->resendVectorObjects({ nObjectId });
    CPPUNIT_ASSERT(pushedDelta().indexOf(aEntry) >= 0);

    // once sent, the object goes out only when it changes again
    CPPUNIT_ASSERT(pushedDelta().indexOf(aEntry) < 0);
}

CPPUNIT_TEST_FIXTURE(SdTiledRenderingTest, testEmbeddedSpreadsheetSecondView)
{
    // Given a slide shown in two views, with the spreadsheet active in place in the first one:
    comphelper::COKit::setCompatFlag(comphelper::COKit::Compat::scPrintTwipsMsgs);
    comphelper::ScopeGuard aResetFlags([] { comphelper::COKit::resetCompatFlag(); });
    SdXImpressDocument* pXImpressDocument = createDoc("embedded-spreadsheet.odp");
    sd::ViewShell* pViewShell1 = pXImpressDocument->GetDocShell()->GetViewShell();
    const int nView1 = KitHelper::getCurrentView();
    SdTestViewCallback aView1;
    const int nView2 = KitHelper::createView();
    SfxViewShell* pViewShell2 = SfxViewShell::Current();
    SdTestViewCallback aView2;
    KitHelper::setView(nView1);
    activateRevenueSheet(*pViewShell1);
    SfxInPlaceClient* pIPClient = pViewShell1->GetViewShell()->GetIPClient();
    CPPUNIT_ASSERT(pIPClient);
    comphelper::ScopeGuard aLeave([pIPClient, nView1] {
        KitHelper::setView(nView1);
        pIPClient->DeactivateObject();
        Scheduler::ProcessEventsToIdle();
    });
    const tools::Rectangle aObject = o3tl::convert(pIPClient->GetObjArea(), o3tl::Length::mm100,
                                                   o3tl::Length::twip);
    const Point aB2(aObject.Left() + 1280 + 640, aObject.Top() + 256 + 128);

    // When the first view types into B2, its view current as for any event of its client:
    KitHelper::setView(nView1);
    aView2.m_aCallbacks.clear();
    aView2.m_aInvalidations.clear();
    pXImpressDocument->postMouseEvent(COKitMouseEventType::BUTTONDOWN, aB2.X(), aB2.Y(), 1,
                                      MOUSE_LEFT, 0);
    pXImpressDocument->postMouseEvent(COKitMouseEventType::BUTTONUP, aB2.X(), aB2.Y(), 1,
                                      MOUSE_LEFT, 0);
    Scheduler::ProcessEventsToIdle();
    CPPUNIT_ASSERT_DOUBLES_EQUAL(double(aObject.Left() + 1280),
                                 double(lastRectangleOf(aView1, COKitCallbackType::CELL_CURSOR).Left()),
                                 1.0);
    typeText(*pXImpressDocument, "7");

    // Then the second view is told to paint the area of the spreadsheet again, as its tiles show
    // the spreadsheet as it is being edited. Without the fix, only the first view was told.
    bool bInvalidated = false;
    for (const tools::Rectangle& rInvalidation : aView2.m_aInvalidations)
        bInvalidated = bInvalidated || rInvalidation.Overlaps(aObject);
    CPPUNIT_ASSERT(bInvalidated);
    // And the cell cursor of the first view is not one of the second view.
    for (const std::pair<COKitCallbackType, OString>& rCallback : aView2.m_aCallbacks)
        CPPUNIT_ASSERT(rCallback.first != COKitCallbackType::CELL_CURSOR);

    // When the second view double-clicks the spreadsheet that the first view edits:
    KitHelper::setView(nView2);
    aView2.m_aCallbacks.clear();
    for (int nCount : { 1, 2 })
    {
        pXImpressDocument->postMouseEvent(COKitMouseEventType::BUTTONDOWN, aB2.X(), aB2.Y(),
                                          nCount, MOUSE_LEFT, 0);
        pXImpressDocument->postMouseEvent(COKitMouseEventType::BUTTONUP, aB2.X(), aB2.Y(),
                                          nCount, MOUSE_LEFT, 0);
        Scheduler::ProcessEventsToIdle();
    }

    // Then the second view does not select the spreadsheet, which stays with the first view, as a
    // chart that another view edits does.
    for (const std::pair<COKitCallbackType, OString>& rCallback : aView2.m_aCallbacks)
        CPPUNIT_ASSERT(rCallback.first != COKitCallbackType::GRAPHIC_SELECTION
                       || rCallback.second == "EMPTY");
    CPPUNIT_ASSERT(!pViewShell2->GetIPClient());
    CPPUNIT_ASSERT(pIPClient->IsObjectInPlaceActive());
}

CPPUNIT_TEST_FIXTURE(SdTiledRenderingTest, testEmbeddedSpreadsheetTakesViewSettings)
{
    // Given a view of a slide that the client gave a timezone and blocked commands:
    SdXImpressDocument* pXImpressDocument = createDoc("embedded-spreadsheet.odp");
    sd::ViewShell* pViewShell = pXImpressDocument->GetDocShell()->GetViewShell();
    SfxViewShell* pSfxViewShell = pViewShell->GetViewShell();
    const int nView = KitHelper::getCurrentView();
    SdTestViewCallback aView;
    KitHelper::setViewTimezone(nView, true, u"Europe/Budapest"_ustr);
    KitHelper::setBlockedCommandList(nView, ".uno:Bold");

    // When the spreadsheet is active in place in that view:
    activateRevenueSheet(*pViewShell);
    SfxInPlaceClient* pIPClient = pSfxViewShell->GetIPClient();
    CPPUNIT_ASSERT(pIPClient);
    comphelper::ScopeGuard aLeave([pIPClient] {
        pIPClient->DeactivateObject();
        Scheduler::ProcessEventsToIdle();
    });
    SfxViewShell* pCalcViewShell = KitCalcHelper(pSfxViewShell).GetCalcViewShell();
    CPPUNIT_ASSERT(pCalcViewShell);

    // Then the view of the spreadsheet has the same settings. Without the fix, it had only the
    // language and the locale.
    CPPUNIT_ASSERT_EQUAL(u"Europe/Budapest"_ustr, pCalcViewShell->GetKitTimezone().second);
    CPPUNIT_ASSERT(pCalcViewShell->isBlockedCommand(u".uno:Bold"_ustr));
    CPPUNIT_ASSERT(!pCalcViewShell->IsKitReadOnlyView());

    // And a setting the client changes while the spreadsheet is active reaches it too.
    KitHelper::setViewReadOnly(nView, true);
    CPPUNIT_ASSERT(pCalcViewShell->IsKitReadOnlyView());
    KitHelper::setAllowChangeComments(nView, true);
    CPPUNIT_ASSERT(pCalcViewShell->IsAllowChangeComments());
}

CPPUNIT_TEST_FIXTURE(SdTiledRenderingTest, testEmbeddedSpreadsheetStretched)
{
    // Given a spreadsheet object that is drawn twice as wide as the area of the sheet it shows,
    // active in place:
    comphelper::COKit::setCompatFlag(comphelper::COKit::Compat::scPrintTwipsMsgs);
    comphelper::ScopeGuard aResetFlags([] { comphelper::COKit::resetCompatFlag(); });
    SdXImpressDocument* pXImpressDocument = createDoc("embedded-spreadsheet.odp");
    SdTestViewCallback aView;
    sd::ViewShell* pViewShell = pXImpressDocument->GetDocShell()->GetViewShell();
    SdrOle2Obj* pSheet = revenueSheetOf(*pViewShell);
    tools::Rectangle aWide(pSheet->GetLogicRect());
    aWide.setWidth(aWide.GetWidth() * 2);
    pSheet->SetLogicRect(aWide);
    pViewShell->ActivateObject(pSheet, embed::EmbedVerbs::MS_OLEVERB_PRIMARY);
    Scheduler::ProcessEventsToIdle();
    SfxInPlaceClient* pIPClient = pViewShell->GetViewShell()->GetIPClient();
    CPPUNIT_ASSERT(pIPClient);
    comphelper::ScopeGuard aLeave([pIPClient] {
        pIPClient->DeactivateObject();
        Scheduler::ProcessEventsToIdle();
    });
    const double fScaleX = pIPClient->GetScaleWidth();
    CPPUNIT_ASSERT(std::abs(fScaleX - 1.0) > 0.1);

    // When B2 is clicked in its middle, where the object draws it:
    const Point aCorner = o3tl::convert(pIPClient->GetObjArea().TopLeft(), o3tl::Length::mm100,
                                        o3tl::Length::twip);
    const Point aB2(aCorner.X() + std::round((1280 + 640) * fScaleX), aCorner.Y() + 256 + 128);
    pXImpressDocument->postMouseEvent(COKitMouseEventType::BUTTONDOWN, aB2.X(), aB2.Y(), 1,
                                      MOUSE_LEFT, 0);
    pXImpressDocument->postMouseEvent(COKitMouseEventType::BUTTONUP, aB2.X(), aB2.Y(), 1,
                                      MOUSE_LEFT, 0);
    Scheduler::ProcessEventsToIdle();

    // Then the cell cursor is on B2, drawn as wide as the object draws the cell. The cursor of a
    // cell is a twip narrower than its column.
    const tools::Rectangle aCursor = lastRectangleOf(aView, COKitCallbackType::CELL_CURSOR);
    CPPUNIT_ASSERT(aCursor.Contains(aB2));
    CPPUNIT_ASSERT_DOUBLES_EQUAL(1279 * fScaleX, double(aCursor.GetWidth()), 2.0);
}

namespace
{
/// The link of the one presentation linked into rDoc, or nothing when none holds.
const sd::SlideLinkRecord* findPresentationLink(SdDrawDocument& rDoc)
{
    for (const sd::SlideLinkRecord& rRecord : rDoc.GetSlideLinkManager().GetLinks())
    {
        if (rRecord.meKind == sd::SlideLinkKind::Presentation)
            return rDoc.GetSlideLinkManager().Find(sd::SlideLinkKind::Presentation, rRecord.maId);
    }
    return nullptr;
}

/// Inserts every slide of the file at rSourceUrl before slide nAt, or at the end for -1, as the
/// whole presentation "Q3 deck.odp" linked to it, and returns the identifier of the link.
OUString insertLinkedPresentation(SdXImpressDocument& rXImpressDocument, const OUString& rSourceUrl,
                                  sal_Int32 nAt = -1)
{
    CPPUNIT_ASSERT(rXImpressDocument.insertPagesFromFile(
        rSourceUrl, "{\"at\":" + OString::number(nAt)
                        + ",\"link\":true,\"source\":\"Q3 deck.odp\","
                          "\"lastModifiedTime\":\"2026-10-20T09:15:00Z\","
                          "\"as\":\"presentation\",\"sourceName\":\"Q3 deck.odp\"}"));
    const sd::SlideLinkRecord* pLink = findPresentationLink(*rXImpressDocument.GetDoc());
    CPPUNIT_ASSERT(pLink);
    return pLink->maId;
}

/// Makes slide nSlide of the document xComponent the current one and runs the command rCommand
/// on it.
void dispatchOnSlide(const uno::Reference<lang::XComponent>& xComponent, sal_Int32 nSlide,
                     const OUString& rCommand)
{
    SdXImpressDocument* pXImpressDocument = dynamic_cast<SdXImpressDocument*>(xComponent.get());
    CPPUNIT_ASSERT(pXImpressDocument);
    pXImpressDocument->setPart(nSlide);
    Scheduler::ProcessEventsToIdle();
    unotest::MacrosTest::dispatchCommand(xComponent, rCommand, {});
}
}

// A presentation inserted whole goes in as the sections of the file, with the slides outside any
// section in a section named after the file, under one link over them all, one per section the
// file identifies and one per slide, and the whole insert is one undo step
CPPUNIT_TEST_FIXTURE(SdTiledRenderingTest, testSlideImportLinkPresentation)
{
    loadFromURL(m_directories.getURLFromSrc(gSlideImportDataDir, u"slide-import-target.odp"));
    SdXImpressDocument* pXImpressDocument = dynamic_cast<SdXImpressDocument*>(mxComponent.get());
    CPPUNIT_ASSERT(pXImpressDocument);
    pXImpressDocument->initializeForTiledRendering({});
    SdDrawDocument* pDoc = pXImpressDocument->GetDoc();
    sd::SlideSectionManager& rSections = pDoc->GetSectionManager();
    SfxUndoManager* pUndoManager = pDoc->GetDocSh()->GetUndoManager();
    const size_t nUndoActions = pUndoManager->GetUndoActionCount();

    // The four slides of the file go in between the two slides of the document.
    const OUString aPresentationId = insertLinkedPresentation(
        *pXImpressDocument,
        m_directories.getURLFromSrc(gSlideImportDataDir, u"slide-import-presentation.odp"), 1);
    CPPUNIT_ASSERT_EQUAL(sal_uInt16(6), pDoc->GetSdPageCount(PageKind::Standard));
    CPPUNIT_ASSERT_EQUAL(u"TargetOne"_ustr, pDoc->GetSdPage(0, PageKind::Standard)->GetName());
    CPPUNIT_ASSERT_EQUAL(u"Intro text"_ustr, getSlideText(*pDoc, 1));
    CPPUNIT_ASSERT_EQUAL(u"TargetTwo"_ustr, pDoc->GetSdPage(5, PageKind::Standard)->GetName());

    // The slide of the file in no section sits in a section named after the file, then come the
    // sections of the file, and the slide after the presentation keeps a section apart.
    CPPUNIT_ASSERT_EQUAL(sal_Int32(4), rSections.GetSectionCount());
    CPPUNIT_ASSERT_EQUAL(u"Q3 deck.odp"_ustr, sectionStartingAt(*pDoc, 1));
    CPPUNIT_ASSERT_EQUAL(u"Opening"_ustr, sectionStartingAt(*pDoc, 2));
    CPPUNIT_ASSERT_EQUAL(u"Closing"_ustr, sectionStartingAt(*pDoc, 4));
    CPPUNIT_ASSERT_EQUAL(SdResId(STR_DEFAULT_SLIDE_SECTION_NAME), sectionStartingAt(*pDoc, 5));

    // The section named after the file is linked to the slides of the file outside any section,
    // which it names by no identifier.
    const sd::SlideLinkRecord* pLoose = findSectionLink(*pDoc, 0);
    CPPUNIT_ASSERT(pLoose);
    CPPUNIT_ASSERT_EQUAL(OUString(), pLoose->maSourceId);
    CPPUNIT_ASSERT_EQUAL(u"Q3 deck.odp"_ustr, pLoose->maName);
    CPPUNIT_ASSERT(findSectionLink(*pDoc, 1));
    CPPUNIT_ASSERT(findSectionLink(*pDoc, 2));

    const sd::SlideLinkRecord* pLink
        = pDoc->GetSlideLinkManager().Find(sd::SlideLinkKind::Presentation, aPresentationId);
    CPPUNIT_ASSERT(pLink);
    CPPUNIT_ASSERT_EQUAL(u"Q3 deck.odp"_ustr, pLink->maSource);
    CPPUNIT_ASSERT_EQUAL(OUString(), pLink->maSourceId);
    CPPUNIT_ASSERT_EQUAL(u"Q3 deck.odp"_ustr, pLink->maName);
    CPPUNIT_ASSERT_EQUAL(u"2026-10-20T09:15:00Z"_ustr, pLink->maLastModifiedTime);
    CPPUNIT_ASSERT_EQUAL(static_cast<size_t>(4), pLink->maSlides.size());
    CPPUNIT_ASSERT_EQUAL(static_cast<size_t>(3), pLink->maSections.size());
    CPPUNIT_ASSERT_EQUAL(rSections.GetSection(0).maId, pLink->maSections[0]);
    CPPUNIT_ASSERT_EQUAL(rSections.GetSection(2).maId, pLink->maSections[2]);

    // The presentation comes first, then its sections and slides in document order, each under
    // the innermost link that spans it.
    const std::vector<boost::property_tree::ptree> aLinks = readLinkList(*pXImpressDocument);
    CPPUNIT_ASSERT_EQUAL(static_cast<size_t>(8), aLinks.size());
    const std::string aPresentation(OUStringToOString(aPresentationId, RTL_TEXTENCODING_ASCII_US));
    CPPUNIT_ASSERT_EQUAL(std::string("presentation"), aLinks[0].get<std::string>("unit"));
    CPPUNIT_ASSERT_EQUAL(aPresentation, aLinks[0].get<std::string>("id"));
    CPPUNIT_ASSERT_EQUAL(std::string(), aLinks[0].get<std::string>("parent"));
    CPPUNIT_ASSERT_EQUAL(std::string(), aLinks[0].get<std::string>("sourceId"));
    CPPUNIT_ASSERT_EQUAL(static_cast<size_t>(4), aLinks[0].get_child("slides").size());
    CPPUNIT_ASSERT_EQUAL(std::string("section"), aLinks[1].get<std::string>("unit"));
    CPPUNIT_ASSERT_EQUAL(std::string("Q3 deck.odp"), aLinks[1].get<std::string>("name"));
    CPPUNIT_ASSERT_EQUAL(std::string(), aLinks[1].get<std::string>("sourceId"));
    CPPUNIT_ASSERT_EQUAL(aPresentation, aLinks[1].get<std::string>("parent"));
    CPPUNIT_ASSERT_EQUAL(std::string("slide"), aLinks[2].get<std::string>("unit"));
    CPPUNIT_ASSERT_EQUAL(aLinks[1].get<std::string>("id"), aLinks[2].get<std::string>("parent"));
    CPPUNIT_ASSERT_EQUAL(std::string("section"), aLinks[3].get<std::string>("unit"));
    CPPUNIT_ASSERT_EQUAL(std::string("Opening"), aLinks[3].get<std::string>("name"));
    CPPUNIT_ASSERT_EQUAL(aPresentation, aLinks[3].get<std::string>("parent"));
    const std::string aOpening = aLinks[3].get<std::string>("id");
    CPPUNIT_ASSERT_EQUAL(std::string("slide"), aLinks[4].get<std::string>("unit"));
    CPPUNIT_ASSERT_EQUAL(aOpening, aLinks[4].get<std::string>("parent"));
    CPPUNIT_ASSERT_EQUAL(aOpening, aLinks[5].get<std::string>("parent"));
    CPPUNIT_ASSERT_EQUAL(std::string("section"), aLinks[6].get<std::string>("unit"));
    CPPUNIT_ASSERT_EQUAL(std::string("Closing"), aLinks[6].get<std::string>("name"));
    CPPUNIT_ASSERT_EQUAL(aPresentation, aLinks[6].get<std::string>("parent"));
    CPPUNIT_ASSERT_EQUAL(aLinks[6].get<std::string>("id"), aLinks[7].get<std::string>("parent"));

    CPPUNIT_ASSERT_EQUAL(nUndoActions + 1, pUndoManager->GetUndoActionCount());
    pUndoManager->Undo();
    CPPUNIT_ASSERT_EQUAL(sal_uInt16(2), pDoc->GetSdPageCount(PageKind::Standard));
    CPPUNIT_ASSERT_EQUAL(sal_Int32(0), rSections.GetSectionCount());
    CPPUNIT_ASSERT(readLinks(*pXImpressDocument).get_child("links").empty());

    pUndoManager->Redo();
    CPPUNIT_ASSERT_EQUAL(sal_uInt16(6), pDoc->GetSdPageCount(PageKind::Standard));
    CPPUNIT_ASSERT_EQUAL(sal_Int32(4), rSections.GetSectionCount());
    CPPUNIT_ASSERT(
        pDoc->GetSlideLinkManager().Find(sd::SlideLinkKind::Presentation, aPresentationId));
}

// A presentation inserted whole without a link goes in as the sections of the file and nothing
// is linked
CPPUNIT_TEST_FIXTURE(SdTiledRenderingTest, testSlideImportPresentationWithoutLink)
{
    loadFromURL(m_directories.getURLFromSrc(gSlideImportDataDir, u"slide-import-target.odp"));
    SdXImpressDocument* pXImpressDocument = dynamic_cast<SdXImpressDocument*>(mxComponent.get());
    CPPUNIT_ASSERT(pXImpressDocument);
    pXImpressDocument->initializeForTiledRendering({});
    SdDrawDocument* pDoc = pXImpressDocument->GetDoc();

    CPPUNIT_ASSERT(pXImpressDocument->insertPagesFromFile(
        m_directories.getURLFromSrc(gSlideImportDataDir, u"slide-import-presentation.odp"),
        "{\"as\":\"presentation\",\"sourceName\":\"Q3 deck.odp\"}"_ostr));
    CPPUNIT_ASSERT_EQUAL(sal_uInt16(6), pDoc->GetSdPageCount(PageKind::Standard));
    const sd::SlideSectionManager& rSections = pDoc->GetSectionManager();
    CPPUNIT_ASSERT_EQUAL(sal_Int32(3), rSections.GetSectionCount());
    CPPUNIT_ASSERT_EQUAL(u"Q3 deck.odp"_ustr, sectionStartingAt(*pDoc, 2));
    CPPUNIT_ASSERT_EQUAL(u"Opening"_ustr, sectionStartingAt(*pDoc, 3));
    CPPUNIT_ASSERT_EQUAL(u"Closing"_ustr, sectionStartingAt(*pDoc, 5));
    CPPUNIT_ASSERT(readLinks(*pXImpressDocument).get_child("links").empty());

    // A whole presentation is every page of the file, so an insert that names pages, positions
    // or a unit of the source inserts nothing.
    CPPUNIT_ASSERT(!pXImpressDocument->insertPagesFromFile(
        m_directories.getURLFromSrc(gSlideImportDataDir, u"slide-import-presentation.odp"),
        "{\"slides\":[0],\"as\":\"presentation\",\"sourceName\":\"Q3 deck.odp\"}"_ostr));
    CPPUNIT_ASSERT(!pXImpressDocument->insertPagesFromFile(
        m_directories.getURLFromSrc(gSlideImportDataDir, u"slide-import-presentation.odp"),
        "{\"as\":\"presentation\",\"sourceId\":\"{D2A46A4F-3C82-4E7B-A6B3-9F1E5C0D7A21}\"}"_ostr));
    CPPUNIT_ASSERT_EQUAL(sal_uInt16(6), pDoc->GetSdPageCount(PageKind::Standard));
}

// A presentation link ends when a section is added, taken away or moved inside its run, and undo
// gives it back each time, while a renamed section leaves it, and the views hear of each change
CPPUNIT_TEST_FIXTURE(SdTiledRenderingTest, testSlideLinkPresentationEndsOnSectionChange)
{
    loadFromURL(m_directories.getURLFromSrc(gSlideImportDataDir, u"slide-import-target.odp"));
    SdXImpressDocument* pXImpressDocument = dynamic_cast<SdXImpressDocument*>(mxComponent.get());
    CPPUNIT_ASSERT(pXImpressDocument);
    pXImpressDocument->initializeForTiledRendering({});
    SdDrawDocument* pDoc = pXImpressDocument->GetDoc();
    sd::SlideSectionManager& rSections = pDoc->GetSectionManager();
    SfxUndoManager* pUndoManager = pDoc->GetDocSh()->GetUndoManager();

    // The presentation spans slides 2 to 5: the file's loose slide, then Opening on 3 and 4, then
    // Closing on 5.
    const OUString aPresentationId = insertLinkedPresentation(
        *pXImpressDocument,
        m_directories.getURLFromSrc(gSlideImportDataDir, u"slide-import-presentation.odp"));
    const sd::SlideLinkManager& rLinks = pDoc->GetSlideLinkManager();
    const auto bHolds = [&rLinks, &aPresentationId]
    { return rLinks.Find(sd::SlideLinkKind::Presentation, aPresentationId) != nullptr; };
    SdTestViewCallback aView;

    // A section added inside Opening splits it.
    dispatchOnSlide(mxComponent, 4, u".uno:AddSlideSection"_ustr);
    CPPUNIT_ASSERT_EQUAL(sal_Int32(4), rSections.GetSectionCount());
    CPPUNIT_ASSERT(!bHolds());
    CPPUNIT_ASSERT(aView.m_nSlideLinksChanged > 0);
    aView.m_nSlideLinksChanged = 0;
    pUndoManager->Undo();
    CPPUNIT_ASSERT(bHolds());
    CPPUNIT_ASSERT(aView.m_nSlideLinksChanged > 0);

    // A section renamed is the same section.
    rSections.RenameSection(1, u"Mine"_ustr);
    CPPUNIT_ASSERT(bHolds());
    rSections.RenameSection(1, u"Opening"_ustr);

    // Closing taken away merges its slide into Opening.
    dispatchOnSlide(mxComponent, 5, u".uno:RemoveSlideSection"_ustr);
    CPPUNIT_ASSERT_EQUAL(sal_Int32(2), rSections.GetSectionCount());
    CPPUNIT_ASSERT(!bHolds());
    pUndoManager->Undo();
    CPPUNIT_ASSERT(bHolds());

    // Closing moved before Opening changes the order of the sections.
    aView.m_nSlideLinksChanged = 0;
    dispatchOnSlide(mxComponent, 5, u".uno:MoveSlideSectionUp"_ustr);
    CPPUNIT_ASSERT_EQUAL(u"Closing"_ustr, sectionStartingAt(*pDoc, 3));
    CPPUNIT_ASSERT(!bHolds());
    CPPUNIT_ASSERT(aView.m_nSlideLinksChanged > 0);
    pUndoManager->Undo();
    CPPUNIT_ASSERT_EQUAL(u"Opening"_ustr, sectionStartingAt(*pDoc, 3));
    CPPUNIT_ASSERT(bHolds());
}

// A presentation refreshed from its source takes every page and section of the file: a section
// the file still lists is read again under the identifier it has here and follows a rename in
// the source, one the file no longer lists goes, a new one comes in, and the slides outside any
// section stay in the section named after the file. Undo gives everything back, and a section
// renamed here keeps its name
CPPUNIT_TEST_FIXTURE(SdTiledRenderingTest, testSlideLinkRefreshPresentation)
{
    loadFromURL(m_directories.getURLFromSrc(gSlideImportDataDir, u"slide-import-target.odp"));
    SdXImpressDocument* pXImpressDocument = dynamic_cast<SdXImpressDocument*>(mxComponent.get());
    CPPUNIT_ASSERT(pXImpressDocument);
    pXImpressDocument->initializeForTiledRendering({});
    SdDrawDocument* pDoc = pXImpressDocument->GetDoc();
    sd::SlideSectionManager& rSections = pDoc->GetSectionManager();
    sd::SlideLinkManager& rLinks = pDoc->GetSlideLinkManager();

    const OUString aPresentationId = insertLinkedPresentation(
        *pXImpressDocument,
        m_directories.getURLFromSrc(gSlideImportDataDir, u"slide-import-presentation.odp"));
    const OUString aLooseId = rSections.GetSection(0).maId;
    const OUString aOpeningId = rSections.GetSection(1).maId;
    const OUString aClosingId = rSections.GetSection(2).maId;
    const OUString aChangedUrl = m_directories.getURLFromSrc(
        gSlideImportDataDir, u"slide-import-presentation-changed.odp");

    // The changed file holds the loose slide and Opening with one slide, both revised, Opening
    // renamed Kickoff, no Closing, and a new section Wrap-up with two slides.
    CPPUNIT_ASSERT_EQUAL(static_cast<sal_Int32>(4),
                         pXImpressDocument->refreshSlideLink(
                             u"presentation"_ustr, aPresentationId, u"Q3 deck.odp"_ustr,
                             aChangedUrl, u"2026-11-04T10:00:00Z"_ustr, u"Q3 deck v2.odp"_ustr));
    CPPUNIT_ASSERT_EQUAL(sal_uInt16(6), pDoc->GetSdPageCount(PageKind::Standard));
    CPPUNIT_ASSERT_EQUAL(u"Intro text, revised"_ustr, getSlideText(*pDoc, 2));
    CPPUNIT_ASSERT_EQUAL(u"Opening one, revised"_ustr, getSlideText(*pDoc, 3));
    CPPUNIT_ASSERT_EQUAL(u"Wrap one"_ustr, getSlideText(*pDoc, 4));
    CPPUNIT_ASSERT_EQUAL(u"Wrap two"_ustr, getSlideText(*pDoc, 5));

    CPPUNIT_ASSERT_EQUAL(sal_Int32(3), rSections.GetSectionCount());
    CPPUNIT_ASSERT_EQUAL(u"Q3 deck v2.odp"_ustr, sectionStartingAt(*pDoc, 2));
    CPPUNIT_ASSERT_EQUAL(aLooseId, rSections.GetSection(0).maId);
    CPPUNIT_ASSERT_EQUAL(u"Q3 deck v2.odp"_ustr, findSectionLink(*pDoc, 0)->maName);
    CPPUNIT_ASSERT_EQUAL(u"Kickoff"_ustr, sectionStartingAt(*pDoc, 3));
    CPPUNIT_ASSERT_EQUAL(aOpeningId, rSections.GetSection(1).maId);
    CPPUNIT_ASSERT_EQUAL(u"Wrap-up"_ustr, sectionStartingAt(*pDoc, 4));
    CPPUNIT_ASSERT(rSections.GetSection(2).maId != aClosingId);

    const sd::SlideLinkRecord* pLink
        = rLinks.Find(sd::SlideLinkKind::Presentation, aPresentationId);
    CPPUNIT_ASSERT(pLink);
    CPPUNIT_ASSERT_EQUAL(u"Q3 deck v2.odp"_ustr, pLink->maName);
    CPPUNIT_ASSERT_EQUAL(u"2026-11-04T10:00:00Z"_ustr, pLink->maLastModifiedTime);
    CPPUNIT_ASSERT_EQUAL(static_cast<size_t>(4), pLink->maSlides.size());
    CPPUNIT_ASSERT_EQUAL(static_cast<size_t>(3), pLink->maSections.size());
    CPPUNIT_ASSERT_EQUAL(rSections.GetSection(2).maId, pLink->maSections[2]);

    const sd::SlideLinkRecord* pKickoff = findSectionLink(*pDoc, 1);
    CPPUNIT_ASSERT(pKickoff);
    CPPUNIT_ASSERT_EQUAL(u"{D2A46A4F-3C82-4E7B-A6B3-9F1E5C0D7A21}"_ustr, pKickoff->maSourceId);
    CPPUNIT_ASSERT_EQUAL(u"Kickoff"_ustr, pKickoff->maName);
    const sd::SlideLinkRecord* pWrapUp = findSectionLink(*pDoc, 2);
    CPPUNIT_ASSERT(pWrapUp);
    CPPUNIT_ASSERT_EQUAL(u"{7A21D2A4-6A4F-4C82-8E7B-A6B39F1E5C0D}"_ustr, pWrapUp->maSourceId);
    CPPUNIT_ASSERT(!rLinks.Find(sd::SlideLinkKind::Section, aClosingId));
    CPPUNIT_ASSERT_EQUAL(static_cast<size_t>(8), readLinkList(*pXImpressDocument).size());

    pXImpressDocument->GetDocShell()->GetUndoManager()->Undo();
    CPPUNIT_ASSERT_EQUAL(sal_uInt16(6), pDoc->GetSdPageCount(PageKind::Standard));
    CPPUNIT_ASSERT_EQUAL(u"Intro text"_ustr, getSlideText(*pDoc, 2));
    CPPUNIT_ASSERT_EQUAL(u"Closing one"_ustr, getSlideText(*pDoc, 5));
    CPPUNIT_ASSERT_EQUAL(sal_Int32(3), rSections.GetSectionCount());
    CPPUNIT_ASSERT_EQUAL(u"Q3 deck.odp"_ustr, sectionStartingAt(*pDoc, 2));
    CPPUNIT_ASSERT_EQUAL(u"Opening"_ustr, sectionStartingAt(*pDoc, 3));
    CPPUNIT_ASSERT_EQUAL(u"Closing"_ustr, sectionStartingAt(*pDoc, 5));
    CPPUNIT_ASSERT_EQUAL(aClosingId, rSections.GetSection(2).maId);
    pLink = rLinks.Find(sd::SlideLinkKind::Presentation, aPresentationId);
    CPPUNIT_ASSERT(pLink);
    CPPUNIT_ASSERT_EQUAL(u"Q3 deck.odp"_ustr, pLink->maName);
    CPPUNIT_ASSERT(findSectionLink(*pDoc, 2));
    CPPUNIT_ASSERT_EQUAL(static_cast<size_t>(8), readLinkList(*pXImpressDocument).size());

    // A refresh of the whole source reads the presentation once, with the links under it, and
    // names it as before. A section renamed here keeps its name.
    rSections.RenameSection(1, u"Mine"_ustr);
    CPPUNIT_ASSERT_EQUAL(static_cast<sal_Int32>(4),
                         pXImpressDocument->refreshSlideLinks(u"Q3 deck.odp"_ustr, aChangedUrl,
                                                              u"2026-11-04T10:00:00Z"_ustr));
    CPPUNIT_ASSERT_EQUAL(u"Q3 deck.odp"_ustr, sectionStartingAt(*pDoc, 2));
    CPPUNIT_ASSERT_EQUAL(u"Mine"_ustr, sectionStartingAt(*pDoc, 3));
    CPPUNIT_ASSERT_EQUAL(aOpeningId, rSections.GetSection(1).maId);
    pLink = rLinks.Find(sd::SlideLinkKind::Presentation, aPresentationId);
    CPPUNIT_ASSERT(pLink);
    CPPUNIT_ASSERT_EQUAL(u"Q3 deck.odp"_ustr, pLink->maName);
    CPPUNIT_ASSERT_EQUAL(u"Kickoff"_ustr, findSectionLink(*pDoc, 1)->maName);
}

// A section or a slide refreshed inside a linked presentation leaves the presentation linked,
// spanning the fresh slides
CPPUNIT_TEST_FIXTURE(SdTiledRenderingTest, testSlideLinkRefreshInsidePresentation)
{
    loadFromURL(m_directories.getURLFromSrc(gSlideImportDataDir, u"slide-import-target.odp"));
    SdXImpressDocument* pXImpressDocument = dynamic_cast<SdXImpressDocument*>(mxComponent.get());
    CPPUNIT_ASSERT(pXImpressDocument);
    pXImpressDocument->initializeForTiledRendering({});
    SdDrawDocument* pDoc = pXImpressDocument->GetDoc();
    sd::SlideSectionManager& rSections = pDoc->GetSectionManager();
    sd::SlideLinkManager& rLinks = pDoc->GetSlideLinkManager();

    const OUString aPresentationId = insertLinkedPresentation(
        *pXImpressDocument,
        m_directories.getURLFromSrc(gSlideImportDataDir, u"slide-import-presentation.odp"));
    const OUString aOpeningId = rSections.GetSection(1).maId;
    const OUString aChangedUrl = m_directories.getURLFromSrc(
        gSlideImportDataDir, u"slide-import-presentation-changed.odp");

    // Opening alone takes the one slide the file lists for it now.
    CPPUNIT_ASSERT_EQUAL(static_cast<sal_Int32>(1),
                         pXImpressDocument->refreshSlideLink(u"section"_ustr, aOpeningId,
                                                             u"Q3 deck.odp"_ustr, aChangedUrl,
                                                             OUString(), OUString()));
    CPPUNIT_ASSERT_EQUAL(sal_uInt16(5), pDoc->GetSdPageCount(PageKind::Standard));
    CPPUNIT_ASSERT_EQUAL(u"Opening one, revised"_ustr, getSlideText(*pDoc, 3));
    CPPUNIT_ASSERT_EQUAL(u"Kickoff"_ustr, sectionStartingAt(*pDoc, 3));
    const sd::SlideLinkRecord* pLink
        = rLinks.Find(sd::SlideLinkKind::Presentation, aPresentationId);
    CPPUNIT_ASSERT(pLink);
    CPPUNIT_ASSERT_EQUAL(static_cast<size_t>(3), pLink->maSlides.size());
    CPPUNIT_ASSERT_EQUAL(getSlideId(*pDoc, 3), pLink->maSlides[1]);

    // The section of the slides outside any section, alone, takes those slides of the file.
    const OUString aLooseId = rSections.GetSection(0).maId;
    CPPUNIT_ASSERT_EQUAL(static_cast<sal_Int32>(1),
                         pXImpressDocument->refreshSlideLink(u"section"_ustr, aLooseId,
                                                             u"Q3 deck.odp"_ustr, aChangedUrl,
                                                             OUString(), OUString()));
    CPPUNIT_ASSERT_EQUAL(u"Intro text, revised"_ustr, getSlideText(*pDoc, 2));
    CPPUNIT_ASSERT_EQUAL(aLooseId, rSections.GetSection(0).maId);
    CPPUNIT_ASSERT_EQUAL(u"Q3 deck.odp"_ustr, sectionStartingAt(*pDoc, 2));
    pLink = rLinks.Find(sd::SlideLinkKind::Presentation, aPresentationId);
    CPPUNIT_ASSERT(pLink);
    CPPUNIT_ASSERT_EQUAL(getSlideId(*pDoc, 2), pLink->maSlides[0]);

    // One slide alone is read again in place.
    const OUString aOpenOneId = getSlideId(*pDoc, 3);
    CPPUNIT_ASSERT_EQUAL(static_cast<sal_Int32>(1),
                         pXImpressDocument->refreshSlideLink(u"slide"_ustr, aOpenOneId,
                                                             u"Q3 deck.odp"_ustr, aChangedUrl,
                                                             OUString(), OUString()));
    CPPUNIT_ASSERT(aOpenOneId != getSlideId(*pDoc, 3));
    pLink = rLinks.Find(sd::SlideLinkKind::Presentation, aPresentationId);
    CPPUNIT_ASSERT(pLink);
    CPPUNIT_ASSERT_EQUAL(getSlideId(*pDoc, 3), pLink->maSlides[1]);

    for (int nStep = 0; nStep < 3; ++nStep)
        pXImpressDocument->GetDocShell()->GetUndoManager()->Undo();
    CPPUNIT_ASSERT_EQUAL(sal_uInt16(6), pDoc->GetSdPageCount(PageKind::Standard));
    CPPUNIT_ASSERT_EQUAL(u"Intro text"_ustr, getSlideText(*pDoc, 2));
    CPPUNIT_ASSERT_EQUAL(u"Opening one"_ustr, getSlideText(*pDoc, 3));
    CPPUNIT_ASSERT(rLinks.Find(sd::SlideLinkKind::Presentation, aPresentationId));
}

// Unlinking a presentation leaves its sections and slides linked on their own, unlinking it with
// its contents takes every link inside off, and undo gives each back
CPPUNIT_TEST_FIXTURE(SdTiledRenderingTest, testSlideLinkBreakPresentation)
{
    loadFromURL(m_directories.getURLFromSrc(gSlideImportDataDir, u"slide-import-target.odp"));
    SdXImpressDocument* pXImpressDocument = dynamic_cast<SdXImpressDocument*>(mxComponent.get());
    CPPUNIT_ASSERT(pXImpressDocument);
    pXImpressDocument->initializeForTiledRendering({});
    SdDrawDocument* pDoc = pXImpressDocument->GetDoc();
    sd::SlideLinkManager& rLinks = pDoc->GetSlideLinkManager();
    sd::SlideSectionManager& rSections = pDoc->GetSectionManager();
    SfxUndoManager* pUndoManager = pDoc->GetDocSh()->GetUndoManager();

    const OUString aPresentationId = insertLinkedPresentation(
        *pXImpressDocument,
        m_directories.getURLFromSrc(gSlideImportDataDir, u"slide-import-presentation.odp"));

    CPPUNIT_ASSERT(pXImpressDocument->breakSlideLink(u"presentation"_ustr, aPresentationId,
                                                     /*bDeep=*/false));
    CPPUNIT_ASSERT(!rLinks.Find(sd::SlideLinkKind::Presentation, aPresentationId));
    CPPUNIT_ASSERT(findSectionLink(*pDoc, 0));
    CPPUNIT_ASSERT(findSectionLink(*pDoc, 1));
    CPPUNIT_ASSERT(findSlideLink(*pDoc, 2));
    CPPUNIT_ASSERT_EQUAL(static_cast<size_t>(7), readLinkList(*pXImpressDocument).size());
    CPPUNIT_ASSERT(
        !pXImpressDocument->breakSlideLink(u"presentation"_ustr, aPresentationId, false));

    pUndoManager->Undo();
    CPPUNIT_ASSERT(rLinks.Find(sd::SlideLinkKind::Presentation, aPresentationId));
    CPPUNIT_ASSERT_EQUAL(static_cast<size_t>(8), readLinkList(*pXImpressDocument).size());

    CPPUNIT_ASSERT(pXImpressDocument->breakSlideLink(u"presentation"_ustr, aPresentationId,
                                                     /*bDeep=*/true));
    CPPUNIT_ASSERT(readLinks(*pXImpressDocument).get_child("links").empty());

    pUndoManager->Undo();
    CPPUNIT_ASSERT_EQUAL(static_cast<size_t>(8), readLinkList(*pXImpressDocument).size());

    // A section unlinked on its own is replaced on the next refresh of the presentation like
    // any other section, under a new identifier, the section of the slides outside any section
    // included.
    const OUString aLooseId = rSections.GetSection(0).maId;
    CPPUNIT_ASSERT(pXImpressDocument->breakSlideLink(u"section"_ustr, aLooseId, false));
    CPPUNIT_ASSERT_EQUAL(static_cast<sal_Int32>(4),
                         pXImpressDocument->refreshSlideLink(
                             u"presentation"_ustr, aPresentationId, u"Q3 deck.odp"_ustr,
                             m_directories.getURLFromSrc(gSlideImportDataDir,
                                                         u"slide-import-presentation-changed.odp"),
                             OUString(), OUString()));
    CPPUNIT_ASSERT(rSections.GetSection(0).maId != aLooseId);
    CPPUNIT_ASSERT_EQUAL(u"Q3 deck.odp"_ustr, sectionStartingAt(*pDoc, 2));
    CPPUNIT_ASSERT(findSectionLink(*pDoc, 0));
    CPPUNIT_ASSERT_EQUAL(static_cast<size_t>(8), readLinkList(*pXImpressDocument).size());
}

// A presentation link is saved with the slides it spans and read back over the sections that
// hold them, under the identifier it had
CPPUNIT_TEST_FIXTURE(SdTiledRenderingTest, testSlideLinkPresentationRoundtripODP)
{
    loadFromURL(m_directories.getURLFromSrc(gSlideImportDataDir, u"slide-import-target.odp"));
    SdXImpressDocument* pXImpressDocument = dynamic_cast<SdXImpressDocument*>(mxComponent.get());
    CPPUNIT_ASSERT(pXImpressDocument);
    pXImpressDocument->initializeForTiledRendering({});
    const OUString aPresentationId = insertLinkedPresentation(
        *pXImpressDocument,
        m_directories.getURLFromSrc(gSlideImportDataDir, u"slide-import-presentation.odp"));
    const std::vector<OUString> aSections
        = pXImpressDocument->GetDoc()
              ->GetSlideLinkManager()
              .Find(sd::SlideLinkKind::Presentation, aPresentationId)
              ->maSections;

    saveAndReload(TestFilter::ODP);
    pXImpressDocument = dynamic_cast<SdXImpressDocument*>(mxComponent.get());
    CPPUNIT_ASSERT(pXImpressDocument);
    pXImpressDocument->initializeForTiledRendering({});
    SdDrawDocument* pDoc = pXImpressDocument->GetDoc();

    const sd::SlideLinkRecord* pLink
        = pDoc->GetSlideLinkManager().Find(sd::SlideLinkKind::Presentation, aPresentationId);
    CPPUNIT_ASSERT(pLink);
    CPPUNIT_ASSERT_EQUAL(u"Q3 deck.odp"_ustr, pLink->maName);
    CPPUNIT_ASSERT_EQUAL(u"2026-10-20T09:15:00Z"_ustr, pLink->maLastModifiedTime);
    CPPUNIT_ASSERT_EQUAL(static_cast<size_t>(4), pLink->maSlides.size());
    CPPUNIT_ASSERT(bool(aSections == pLink->maSections));
    const sd::SlideLinkRecord* pLoose = findSectionLink(*pDoc, 0);
    CPPUNIT_ASSERT(pLoose);
    CPPUNIT_ASSERT_EQUAL(OUString(), pLoose->maSourceId);
    const std::vector<boost::property_tree::ptree> aLinks = readLinkList(*pXImpressDocument);
    CPPUNIT_ASSERT_EQUAL(static_cast<size_t>(8), aLinks.size());
    CPPUNIT_ASSERT_EQUAL(std::string("presentation"), aLinks[0].get<std::string>("unit"));
}

// An edited slide of a linked presentation stays linked to its source slide and is reported as
// edited. It stays so when the presentation is unlinked.
CPPUNIT_TEST_FIXTURE(SdTiledRenderingTest, testSlideLinkEditMarksSlideUnderPresentation)
{
    loadFromURL(m_directories.getURLFromSrc(gSlideImportDataDir, u"slide-import-target.odp"));
    SdXImpressDocument* pXImpressDocument = dynamic_cast<SdXImpressDocument*>(mxComponent.get());
    CPPUNIT_ASSERT(pXImpressDocument);
    pXImpressDocument->initializeForTiledRendering({});
    SdDrawDocument* pDoc = pXImpressDocument->GetDoc();
    sd::SlideLinkManager& rLinks = pDoc->GetSlideLinkManager();
    const OUString aPresentationId = insertLinkedPresentation(
        *pXImpressDocument,
        m_directories.getURLFromSrc(gSlideImportDataDir, u"slide-import-presentation.odp"));
    const OUString aEditedId = getSlideId(*pDoc, 3);
    const OUString aSourceId = findSlideLink(*pDoc, 3)->maSourceId;
    const size_t nLinks = readLinkList(*pXImpressDocument).size();

    editSlide(*pXImpressDocument, 3);

    const sd::SlideLinkRecord* pEdited = findSlideLink(*pDoc, 3);
    CPPUNIT_ASSERT(pEdited);
    CPPUNIT_ASSERT(pEdited->mbEdited);
    CPPUNIT_ASSERT_EQUAL(aSourceId, pEdited->maSourceId);
    CPPUNIT_ASSERT(isListedAsEdited(*pXImpressDocument, aEditedId));
    CPPUNIT_ASSERT(rLinks.Find(sd::SlideLinkKind::Presentation, aPresentationId));
    CPPUNIT_ASSERT_EQUAL(nLinks, readLinkList(*pXImpressDocument).size());

    // The sections of the presentation keep their own links, and the edited slide keeps its own.
    CPPUNIT_ASSERT(
        pXImpressDocument->breakSlideLink(u"presentation"_ustr, aPresentationId, /*bDeep=*/false));
    CPPUNIT_ASSERT(!rLinks.Find(sd::SlideLinkKind::Presentation, aPresentationId));
    CPPUNIT_ASSERT(findSlideLink(*pDoc, 3));
    CPPUNIT_ASSERT(findSlideLink(*pDoc, 3)->mbEdited);
    CPPUNIT_ASSERT(isListedAsEdited(*pXImpressDocument, aEditedId));
}

// An update of a section that keeps an edited slide leaves that slide as it is, still edited, in
// the place its source slide has in the source now, and replaces the other slides. The section and
// the kept slide are up to date afterwards. Undo gives the old slides, links and marks back.
CPPUNIT_TEST_FIXTURE(SdTiledRenderingTest, testSlideLinkUpdateSectionKeepsEditedSlide)
{
    // The source section holds the first two slides of the source deck, and later the second
    // slide revised, a new slide, and the first slide moved to the end.
    utl::TempFileNamed aSectionDeck(u"", true, u".odp");
    aSectionDeck.EnableKillingFile();
    loadFromURL(
        m_directories.getURLFromSrc(gSlideImportDataDir, u"slide-import-unnamed-source.fodp"));
    exportSlides(mxComponent, { 0, 1 }, aSectionDeck.GetURL());
    utl::TempFileNamed aUpdatedDeck(u"", true, u".odp");
    aUpdatedDeck.EnableKillingFile();
    loadFromURL(
        m_directories.getURLFromSrc(gSlideImportDataDir, u"slide-section-update-source.fodp"));
    exportSlides(mxComponent, {}, aUpdatedDeck.GetURL());

    loadFromURL(m_directories.getURLFromSrc(gSlideImportDataDir, u"slide-import-target.odp"));
    SdXImpressDocument* pXImpressDocument = dynamic_cast<SdXImpressDocument*>(mxComponent.get());
    CPPUNIT_ASSERT(pXImpressDocument);
    pXImpressDocument->initializeForTiledRendering({});
    SdDrawDocument* pDoc = pXImpressDocument->GetDoc();
    const OUString aSectionId = insertLinkedSection(*pXImpressDocument, aSectionDeck.GetURL());
    sd::SlideSectionManager& rSections = pDoc->GetSectionManager();

    // The second slide of the section is edited here.
    editSlide(*pXImpressDocument, 3);
    const OUString aKeptId = getSlideId(*pDoc, 3);
    const OUString aFirstId = getSlideId(*pDoc, 2);
    SfxUndoManager* pUndoManager = pDoc->GetDocSh()->GetUndoManager();
    const size_t nUndoActions = pUndoManager->GetUndoActionCount();

    // The new slide of the source section is read, the first slide, which only moved to the end,
    // stays, and none is left out.
    std::vector<OString> aNotUpdated;
    CPPUNIT_ASSERT_EQUAL(
        static_cast<sal_Int32>(1),
        pXImpressDocument->refreshSlideLink(u"section"_ustr, aSectionId, u"Q3 deck.odp"_ustr,
                                            aUpdatedDeck.GetURL(), u"2026-10-22T10:00:00Z"_ustr,
                                            OUString(), &aNotUpdated, false, { aKeptId }));
    CPPUNIT_ASSERT(aNotUpdated.empty());

    // The kept slide stands first, where the source has its source slide now, with the content
    // it had here.
    CPPUNIT_ASSERT_EQUAL(sal_uInt16(5), pDoc->GetSdPageCount(PageKind::Standard));
    CPPUNIT_ASSERT_EQUAL(aKeptId, getSlideId(*pDoc, 2));
    CPPUNIT_ASSERT_EQUAL(u"Source two"_ustr, getSlideText(*pDoc, 2));
    CPPUNIT_ASSERT_EQUAL(u"Source four"_ustr, getSlideText(*pDoc, 3));
    CPPUNIT_ASSERT_EQUAL(u"Source one"_ustr, getSlideText(*pDoc, 4));
    CPPUNIT_ASSERT_EQUAL(aFirstId, getSlideId(*pDoc, 4));

    // The kept slide is still edited and still follows its source slide, and the two fresh
    // slides are not edited. All three are as up to date as the section.
    const sd::SlideLinkRecord* pKept = findSlideLink(*pDoc, 2);
    CPPUNIT_ASSERT(pKept);
    CPPUNIT_ASSERT(pKept->mbEdited);
    CPPUNIT_ASSERT(isListedAsEdited(*pXImpressDocument, aKeptId));
    CPPUNIT_ASSERT_EQUAL(u"{22222222-2222-2222-2222-222222222222}"_ustr, pKept->maSourceId);
    for (sal_uInt16 nSlide = 2; nSlide < 5; ++nSlide)
    {
        const sd::SlideLinkRecord* pSlide = findSlideLink(*pDoc, nSlide);
        CPPUNIT_ASSERT(pSlide);
        CPPUNIT_ASSERT_EQUAL(nSlide == 2, pSlide->mbEdited);
        CPPUNIT_ASSERT_EQUAL(u"2026-10-22T10:00:00Z"_ustr, pSlide->maLastModifiedTime);
        CPPUNIT_ASSERT_EQUAL(aSectionId, pDoc->GetSlideLinkManager().GetParent(*pSlide));
    }
    CPPUNIT_ASSERT_EQUAL(sal_Int32(1), rSections.GetSectionCount());
    CPPUNIT_ASSERT_EQUAL(sal_Int32(2), rSections.GetSection(0).mnStartIndex);
    const sd::SlideLinkRecord* pSection = findSectionLink(*pDoc, 0);
    CPPUNIT_ASSERT(pSection);
    CPPUNIT_ASSERT_EQUAL(u"2026-10-22T10:00:00Z"_ustr, pSection->maLastModifiedTime);
    CPPUNIT_ASSERT_EQUAL(static_cast<size_t>(3), pSection->maSlides.size());
    CPPUNIT_ASSERT(bool(rSections.GetSectionPageGuids(0) == pSection->maSlides));

    // One undo brings the old slides back in their old order, the kept slide edited as before
    // and its link as old as the section.
    CPPUNIT_ASSERT_EQUAL(nUndoActions + 1, pUndoManager->GetUndoActionCount());
    pUndoManager->Undo();
    CPPUNIT_ASSERT_EQUAL(sal_uInt16(4), pDoc->GetSdPageCount(PageKind::Standard));
    CPPUNIT_ASSERT_EQUAL(aFirstId, getSlideId(*pDoc, 2));
    CPPUNIT_ASSERT_EQUAL(aKeptId, getSlideId(*pDoc, 3));
    CPPUNIT_ASSERT(!findSlideLink(*pDoc, 2)->mbEdited);
    CPPUNIT_ASSERT(findSlideLink(*pDoc, 3)->mbEdited);
    CPPUNIT_ASSERT_EQUAL(u"2026-10-20T09:15:00Z"_ustr, findSlideLink(*pDoc, 3)->maLastModifiedTime);
    CPPUNIT_ASSERT_EQUAL(u"2026-10-20T09:15:00Z"_ustr,
                         findSectionLink(*pDoc, 0)->maLastModifiedTime);

    // Redo keeps the slide again.
    pUndoManager->Redo();
    CPPUNIT_ASSERT_EQUAL(sal_uInt16(5), pDoc->GetSdPageCount(PageKind::Standard));
    CPPUNIT_ASSERT_EQUAL(aKeptId, getSlideId(*pDoc, 2));
    CPPUNIT_ASSERT(findSlideLink(*pDoc, 2)->mbEdited);
    CPPUNIT_ASSERT_EQUAL(u"Source four"_ustr, getSlideText(*pDoc, 3));
    CPPUNIT_ASSERT(!findSlideLink(*pDoc, 3)->mbEdited);
    CPPUNIT_ASSERT(findSectionLink(*pDoc, 0));
}

// A kept slide whose source slide the source section no longer holds stays in the section,
// directly after the slide that takes the place of the slide that stood before it.
CPPUNIT_TEST_FIXTURE(SdTiledRenderingTest, testSlideLinkUpdateSectionKeepsSlideWithNoSourceSlide)
{
    // The source section holds the second and the third slide of the source deck, and later the
    // second slide revised, a new slide and the first slide, and the third slide no more.
    utl::TempFileNamed aSectionDeck(u"", true, u".odp");
    aSectionDeck.EnableKillingFile();
    loadFromURL(
        m_directories.getURLFromSrc(gSlideImportDataDir, u"slide-import-unnamed-source.fodp"));
    exportSlides(mxComponent, { 1, 2 }, aSectionDeck.GetURL());
    utl::TempFileNamed aUpdatedDeck(u"", true, u".odp");
    aUpdatedDeck.EnableKillingFile();
    loadFromURL(
        m_directories.getURLFromSrc(gSlideImportDataDir, u"slide-section-update-source.fodp"));
    exportSlides(mxComponent, {}, aUpdatedDeck.GetURL());

    loadFromURL(m_directories.getURLFromSrc(gSlideImportDataDir, u"slide-import-target.odp"));
    SdXImpressDocument* pXImpressDocument = dynamic_cast<SdXImpressDocument*>(mxComponent.get());
    CPPUNIT_ASSERT(pXImpressDocument);
    pXImpressDocument->initializeForTiledRendering({});
    SdDrawDocument* pDoc = pXImpressDocument->GetDoc();
    const OUString aSectionId = insertLinkedSection(*pXImpressDocument, aSectionDeck.GetURL());
    CPPUNIT_ASSERT_EQUAL(u"Source three"_ustr, getSlideText(*pDoc, 3));

    editSlide(*pXImpressDocument, 3);
    const OUString aKeptId = getSlideId(*pDoc, 3);

    std::vector<OString> aNotUpdated;
    CPPUNIT_ASSERT_EQUAL(
        static_cast<sal_Int32>(3),
        pXImpressDocument->refreshSlideLink(u"section"_ustr, aSectionId, u"Q3 deck.odp"_ustr,
                                            aUpdatedDeck.GetURL(), u"2026-10-22T10:00:00Z"_ustr,
                                            OUString(), &aNotUpdated, false, { aKeptId }));
    CPPUNIT_ASSERT(aNotUpdated.empty());

    CPPUNIT_ASSERT_EQUAL(sal_uInt16(6), pDoc->GetSdPageCount(PageKind::Standard));
    CPPUNIT_ASSERT_EQUAL(u"Source two, revised"_ustr, getSlideText(*pDoc, 2));
    CPPUNIT_ASSERT_EQUAL(aKeptId, getSlideId(*pDoc, 3));
    CPPUNIT_ASSERT_EQUAL(u"Source three"_ustr, getSlideText(*pDoc, 3));
    CPPUNIT_ASSERT_EQUAL(u"Source four"_ustr, getSlideText(*pDoc, 4));
    CPPUNIT_ASSERT_EQUAL(u"Source one"_ustr, getSlideText(*pDoc, 5));

    // The kept slide is still linked to the slide the source no longer holds in the section,
    // edited, under the section, which spans all four slides.
    const sd::SlideLinkRecord* pKept = findSlideLink(*pDoc, 3);
    CPPUNIT_ASSERT(pKept);
    CPPUNIT_ASSERT(pKept->mbEdited);
    CPPUNIT_ASSERT_EQUAL(u"{33333333-3333-3333-3333-333333333333}"_ustr, pKept->maSourceId);
    CPPUNIT_ASSERT_EQUAL(aSectionId, pDoc->GetSlideLinkManager().GetParent(*pKept));
    const sd::SlideLinkRecord* pSection = findSectionLink(*pDoc, 0);
    CPPUNIT_ASSERT(pSection);
    CPPUNIT_ASSERT_EQUAL(static_cast<size_t>(4), pSection->maSlides.size());
    CPPUNIT_ASSERT_EQUAL(u"2026-10-22T10:00:00Z"_ustr, pSection->maLastModifiedTime);

    pDoc->GetDocSh()->GetUndoManager()->Undo();
    CPPUNIT_ASSERT_EQUAL(sal_uInt16(4), pDoc->GetSdPageCount(PageKind::Standard));
    CPPUNIT_ASSERT_EQUAL(u"Source two"_ustr, getSlideText(*pDoc, 2));
    CPPUNIT_ASSERT_EQUAL(aKeptId, getSlideId(*pDoc, 3));
    CPPUNIT_ASSERT(findSlideLink(*pDoc, 3)->mbEdited);
}

// An update that names a slide to keep which is not an edited slide under the link is refused,
// and the document stays as it is.
CPPUNIT_TEST_FIXTURE(SdTiledRenderingTest, testSlideLinkUpdateKeepNeedsEditedSlideUnderLink)
{
    utl::TempFileNamed aSectionDeck(u"", true, u".odp");
    aSectionDeck.EnableKillingFile();
    loadFromURL(
        m_directories.getURLFromSrc(gSlideImportDataDir, u"slide-import-unnamed-source.fodp"));
    exportSlides(mxComponent, { 0, 1 }, aSectionDeck.GetURL());
    utl::TempFileNamed aUpdatedDeck(u"", true, u".odp");
    aUpdatedDeck.EnableKillingFile();
    loadFromURL(
        m_directories.getURLFromSrc(gSlideImportDataDir, u"slide-section-update-source.fodp"));
    exportSlides(mxComponent, {}, aUpdatedDeck.GetURL());

    loadFromURL(m_directories.getURLFromSrc(gSlideImportDataDir, u"slide-import-target.odp"));
    SdXImpressDocument* pXImpressDocument = dynamic_cast<SdXImpressDocument*>(mxComponent.get());
    CPPUNIT_ASSERT(pXImpressDocument);
    pXImpressDocument->initializeForTiledRendering({});
    SdDrawDocument* pDoc = pXImpressDocument->GetDoc();
    const OUString aSectionId = insertLinkedSection(*pXImpressDocument, aSectionDeck.GetURL());
    editSlide(*pXImpressDocument, 3);
    const OUString aUneditedId = getSlideId(*pDoc, 2);
    const OUString aEditedId = getSlideId(*pDoc, 3);
    SfxUndoManager* pUndoManager = pDoc->GetDocSh()->GetUndoManager();
    const size_t nUndoActions = pUndoManager->GetUndoActionCount();

    const auto aUpdate
        = [&](const OUString& rUnit, const OUString& rId, const std::vector<OUString>& rKeepSlides)
    {
        return pXImpressDocument->refreshSlideLink(
            rUnit, rId, u"Q3 deck.odp"_ustr, aUpdatedDeck.GetURL(), u"2026-10-22T10:00:00Z"_ustr,
            OUString(), nullptr, false, rKeepSlides);
    };
    // A slide of the section that nobody edited, alone and next to the edited one.
    CPPUNIT_ASSERT_EQUAL(sd::SlideLinkManager::KeepRefused,
                         aUpdate(u"section"_ustr, aSectionId, { aUneditedId }));
    CPPUNIT_ASSERT_EQUAL(sd::SlideLinkManager::KeepRefused,
                         aUpdate(u"section"_ustr, aSectionId, { aEditedId, aUneditedId }));
    // A slide outside the section, and a name that is no identifier.
    CPPUNIT_ASSERT_EQUAL(sd::SlideLinkManager::KeepRefused,
                         aUpdate(u"section"_ustr, aSectionId, { getSlideId(*pDoc, 0) }));
    CPPUNIT_ASSERT_EQUAL(sd::SlideLinkManager::KeepRefused,
                         aUpdate(u"section"_ustr, aSectionId, { u"slide 4"_ustr }));
    // The update of the other slide alone does not reach the edited slide.
    CPPUNIT_ASSERT_EQUAL(sd::SlideLinkManager::KeepRefused,
                         aUpdate(u"slide"_ustr, aUneditedId, { aEditedId }));
    // The update of the whole source refuses the same way.
    CPPUNIT_ASSERT_EQUAL(sd::SlideLinkManager::KeepRefused,
                         pXImpressDocument->refreshSlideLinks(
                             u"Q3 deck.odp"_ustr, aUpdatedDeck.GetURL(),
                             u"2026-10-22T10:00:00Z"_ustr, nullptr, false, { aUneditedId }));

    CPPUNIT_ASSERT_EQUAL(nUndoActions, pUndoManager->GetUndoActionCount());
    CPPUNIT_ASSERT_EQUAL(sal_uInt16(4), pDoc->GetSdPageCount(PageKind::Standard));
    CPPUNIT_ASSERT_EQUAL(aUneditedId, getSlideId(*pDoc, 2));
    CPPUNIT_ASSERT_EQUAL(aEditedId, getSlideId(*pDoc, 3));
    CPPUNIT_ASSERT(findSlideLink(*pDoc, 3)->mbEdited);
    CPPUNIT_ASSERT_EQUAL(u"2026-10-20T09:15:00Z"_ustr,
                         findSectionLink(*pDoc, 0)->maLastModifiedTime);

    // The update of the whole source keeps the edited slide of the section.
    CPPUNIT_ASSERT_EQUAL(static_cast<sal_Int32>(1),
                         pXImpressDocument->refreshSlideLinks(
                             u"Q3 deck.odp"_ustr, aUpdatedDeck.GetURL(),
                             u"2026-10-22T10:00:00Z"_ustr, nullptr, false, { aEditedId }));
    CPPUNIT_ASSERT_EQUAL(aEditedId, getSlideId(*pDoc, 2));
    CPPUNIT_ASSERT(findSlideLink(*pDoc, 2)->mbEdited);
    CPPUNIT_ASSERT_EQUAL(nUndoActions + 1, pUndoManager->GetUndoActionCount());
}

// An update that keeps an edited slide linked on its own replaces nothing. The slide stays
// edited, and its link is as up to date as the source.
CPPUNIT_TEST_FIXTURE(SdTiledRenderingTest, testSlideLinkUpdateKeepsEditedSlideLinkedOnItsOwn)
{
    loadFromURL(m_directories.getURLFromSrc(gSlideImportDataDir, u"slide-import-target.odp"));
    SdXImpressDocument* pXImpressDocument = dynamic_cast<SdXImpressDocument*>(mxComponent.get());
    CPPUNIT_ASSERT(pXImpressDocument);
    pXImpressDocument->initializeForTiledRendering({});
    SdDrawDocument* pDoc = pXImpressDocument->GetDoc();

    // One slide of the source deck is inserted as a link, and somebody edits it here.
    const OUString aSourceUrl
        = m_directories.getURLFromSrc(gSlideImportDataDir, u"slide-import-source.odp");
    CPPUNIT_ASSERT(pXImpressDocument->insertPagesFromFile(
        aSourceUrl, "{\"slides\":[0],\"at\":1,\"link\":true,\"source\":\"Q3 deck.odp\"}"_ostr));
    editSlide(*pXImpressDocument, 1);
    const OUString aEditedId = getSlideId(*pDoc, 1);
    CPPUNIT_ASSERT(findSlideLink(*pDoc, 1)->mbEdited);

    CPPUNIT_ASSERT_EQUAL(
        static_cast<sal_Int32>(0),
        pXImpressDocument->refreshSlideLinks(
            u"Q3 deck.odp"_ustr,
            m_directories.getURLFromSrc(gSlideImportDataDir, u"slide-link-source-changed.odp"),
            u"2026-11-04T10:00:00Z"_ustr, nullptr, false, { aEditedId }));
    CPPUNIT_ASSERT_EQUAL(aEditedId, getSlideId(*pDoc, 1));
    CPPUNIT_ASSERT(findSlideLink(*pDoc, 1)->mbEdited);
    CPPUNIT_ASSERT_EQUAL(u"2026-11-04T10:00:00Z"_ustr, findSlideLink(*pDoc, 1)->maLastModifiedTime);
}

// An update of a whole presentation that keeps edited slides puts a kept slide into the section
// the source has its source slide in now, and a kept slide the source no longer holds after the
// slide that stood before it. Undo gives the old slides and sections back, and redo the updated
// ones.
CPPUNIT_TEST_FIXTURE(SdTiledRenderingTest, testSlideLinkUpdatePresentationKeepsEditedSlides)
{
    loadFromURL(m_directories.getURLFromSrc(gSlideImportDataDir, u"slide-import-target.odp"));
    SdXImpressDocument* pXImpressDocument = dynamic_cast<SdXImpressDocument*>(mxComponent.get());
    CPPUNIT_ASSERT(pXImpressDocument);
    pXImpressDocument->initializeForTiledRendering({});
    SdDrawDocument* pDoc = pXImpressDocument->GetDoc();
    sd::SlideSectionManager& rSections = pDoc->GetSectionManager();
    sd::SlideLinkManager& rLinks = pDoc->GetSlideLinkManager();

    // The presentation holds one slide outside any section, Opening with two slides and Closing
    // with one.
    const OUString aPresentationId = insertLinkedPresentation(
        *pXImpressDocument,
        m_directories.getURLFromSrc(gSlideImportDataDir, u"slide-import-presentation.odp"));
    const OUString aOpeningId = rSections.GetSection(1).maId;
    const OUString aChangedUrl = m_directories.getURLFromSrc(
        gSlideImportDataDir, u"slide-import-presentation-changed.odp");

    // The first slide of Opening and the slide of Closing are edited here.
    editSlide(*pXImpressDocument, 3);
    editSlide(*pXImpressDocument, 5);
    const OUString aOpeningSlideId = getSlideId(*pDoc, 3);
    const OUString aClosingSlideId = getSlideId(*pDoc, 5);
    SfxUndoManager* pUndoManager = pDoc->GetDocSh()->GetUndoManager();
    const size_t nUndoActions = pUndoManager->GetUndoActionCount();

    // The changed file holds the loose slide and Opening with its first slide, both revised,
    // Opening renamed Kickoff, no Closing, and a new section Wrap-up with two slides. Three of
    // its four slides are read.
    std::vector<OString> aNotUpdated;
    CPPUNIT_ASSERT_EQUAL(static_cast<sal_Int32>(3),
                         pXImpressDocument->refreshSlideLink(
                             u"presentation"_ustr, aPresentationId, u"Q3 deck.odp"_ustr,
                             aChangedUrl, u"2026-11-04T10:00:00Z"_ustr, OUString(), &aNotUpdated,
                             false, { aOpeningSlideId, aClosingSlideId }));
    CPPUNIT_ASSERT(aNotUpdated.empty());

    // The kept slide of Opening is in Kickoff with the content it had here, and the slide of
    // Closing follows it there, because the slide that stood between them is gone.
    CPPUNIT_ASSERT_EQUAL(sal_uInt16(7), pDoc->GetSdPageCount(PageKind::Standard));
    CPPUNIT_ASSERT_EQUAL(u"Intro text, revised"_ustr, getSlideText(*pDoc, 2));
    CPPUNIT_ASSERT_EQUAL(aOpeningSlideId, getSlideId(*pDoc, 3));
    CPPUNIT_ASSERT_EQUAL(u"Opening one"_ustr, getSlideText(*pDoc, 3));
    CPPUNIT_ASSERT_EQUAL(aClosingSlideId, getSlideId(*pDoc, 4));
    CPPUNIT_ASSERT_EQUAL(u"Closing one"_ustr, getSlideText(*pDoc, 4));
    CPPUNIT_ASSERT_EQUAL(u"Wrap one"_ustr, getSlideText(*pDoc, 5));
    CPPUNIT_ASSERT_EQUAL(u"Wrap two"_ustr, getSlideText(*pDoc, 6));

    CPPUNIT_ASSERT_EQUAL(sal_Int32(3), rSections.GetSectionCount());
    CPPUNIT_ASSERT_EQUAL(sal_Int32(2), rSections.GetSection(0).mnStartIndex);
    CPPUNIT_ASSERT_EQUAL(u"Kickoff"_ustr, sectionStartingAt(*pDoc, 3));
    CPPUNIT_ASSERT_EQUAL(aOpeningId, rSections.GetSection(1).maId);
    CPPUNIT_ASSERT_EQUAL(u"Wrap-up"_ustr, sectionStartingAt(*pDoc, 5));

    // The presentation and its sections hold, up to date, and the kept slides are edited and
    // as up to date.
    const sd::SlideLinkRecord* pLink
        = rLinks.Find(sd::SlideLinkKind::Presentation, aPresentationId);
    CPPUNIT_ASSERT(pLink);
    CPPUNIT_ASSERT_EQUAL(u"2026-11-04T10:00:00Z"_ustr, pLink->maLastModifiedTime);
    CPPUNIT_ASSERT_EQUAL(static_cast<size_t>(5), pLink->maSlides.size());
    const sd::SlideLinkRecord* pKickoff = findSectionLink(*pDoc, 1);
    CPPUNIT_ASSERT(pKickoff);
    CPPUNIT_ASSERT_EQUAL(static_cast<size_t>(2), pKickoff->maSlides.size());
    for (sal_uInt16 nSlide = 2; nSlide < 7; ++nSlide)
    {
        const sd::SlideLinkRecord* pSlide = findSlideLink(*pDoc, nSlide);
        CPPUNIT_ASSERT(pSlide);
        CPPUNIT_ASSERT_EQUAL(nSlide == 3 || nSlide == 4, pSlide->mbEdited);
        CPPUNIT_ASSERT_EQUAL(u"2026-11-04T10:00:00Z"_ustr, pSlide->maLastModifiedTime);
    }

    // One undo brings the old slides and sections back, the two slides edited as before.
    CPPUNIT_ASSERT_EQUAL(nUndoActions + 1, pUndoManager->GetUndoActionCount());
    pUndoManager->Undo();
    CPPUNIT_ASSERT_EQUAL(sal_uInt16(6), pDoc->GetSdPageCount(PageKind::Standard));
    CPPUNIT_ASSERT_EQUAL(u"Intro text"_ustr, getSlideText(*pDoc, 2));
    CPPUNIT_ASSERT_EQUAL(aOpeningSlideId, getSlideId(*pDoc, 3));
    CPPUNIT_ASSERT_EQUAL(u"Opening two"_ustr, getSlideText(*pDoc, 4));
    CPPUNIT_ASSERT_EQUAL(aClosingSlideId, getSlideId(*pDoc, 5));
    CPPUNIT_ASSERT_EQUAL(u"Opening"_ustr, sectionStartingAt(*pDoc, 3));
    CPPUNIT_ASSERT_EQUAL(u"Closing"_ustr, sectionStartingAt(*pDoc, 5));
    CPPUNIT_ASSERT(findSlideLink(*pDoc, 3)->mbEdited);
    CPPUNIT_ASSERT(!findSlideLink(*pDoc, 4)->mbEdited);
    CPPUNIT_ASSERT(findSlideLink(*pDoc, 5)->mbEdited);
    pLink = rLinks.Find(sd::SlideLinkKind::Presentation, aPresentationId);
    CPPUNIT_ASSERT(pLink);
    CPPUNIT_ASSERT_EQUAL(u"2026-10-20T09:15:00Z"_ustr, pLink->maLastModifiedTime);

    // A redo gives the updated slides again, with the two kept slides in their places, edited
    // and up to date.
    pUndoManager->Redo();
    CPPUNIT_ASSERT_EQUAL(sal_uInt16(7), pDoc->GetSdPageCount(PageKind::Standard));
    CPPUNIT_ASSERT_EQUAL(u"Intro text, revised"_ustr, getSlideText(*pDoc, 2));
    CPPUNIT_ASSERT_EQUAL(aOpeningSlideId, getSlideId(*pDoc, 3));
    CPPUNIT_ASSERT_EQUAL(u"Opening one"_ustr, getSlideText(*pDoc, 3));
    CPPUNIT_ASSERT_EQUAL(aClosingSlideId, getSlideId(*pDoc, 4));
    CPPUNIT_ASSERT_EQUAL(u"Closing one"_ustr, getSlideText(*pDoc, 4));
    CPPUNIT_ASSERT_EQUAL(u"Wrap one"_ustr, getSlideText(*pDoc, 5));
    CPPUNIT_ASSERT_EQUAL(u"Wrap two"_ustr, getSlideText(*pDoc, 6));
    CPPUNIT_ASSERT_EQUAL(sal_Int32(3), rSections.GetSectionCount());
    CPPUNIT_ASSERT_EQUAL(u"Kickoff"_ustr, sectionStartingAt(*pDoc, 3));
    CPPUNIT_ASSERT_EQUAL(u"Wrap-up"_ustr, sectionStartingAt(*pDoc, 5));
    for (sal_uInt16 nSlide = 2; nSlide < 7; ++nSlide)
    {
        const sd::SlideLinkRecord* pSlide = findSlideLink(*pDoc, nSlide);
        CPPUNIT_ASSERT(pSlide);
        CPPUNIT_ASSERT_EQUAL(nSlide == 3 || nSlide == 4, pSlide->mbEdited);
        CPPUNIT_ASSERT_EQUAL(u"2026-11-04T10:00:00Z"_ustr, pSlide->maLastModifiedTime);
    }
    pLink = rLinks.Find(sd::SlideLinkKind::Presentation, aPresentationId);
    CPPUNIT_ASSERT(pLink);
    CPPUNIT_ASSERT_EQUAL(u"2026-11-04T10:00:00Z"_ustr, pLink->maLastModifiedTime);
    CPPUNIT_ASSERT_EQUAL(static_cast<size_t>(5), pLink->maSlides.size());
}

// An update that keeps every slide of a presentation reads no slide and still leaves the
// presentation up to date, with every slide in place and edited.
CPPUNIT_TEST_FIXTURE(SdTiledRenderingTest, testSlideLinkUpdateWithEverySlideKept)
{
    loadFromURL(m_directories.getURLFromSrc(gSlideImportDataDir, u"slide-import-target.odp"));
    SdXImpressDocument* pXImpressDocument = dynamic_cast<SdXImpressDocument*>(mxComponent.get());
    CPPUNIT_ASSERT(pXImpressDocument);
    pXImpressDocument->initializeForTiledRendering({});
    SdDrawDocument* pDoc = pXImpressDocument->GetDoc();
    const OUString aSourceUrl
        = m_directories.getURLFromSrc(gSlideImportDataDir, u"slide-import-presentation.odp");
    const OUString aPresentationId = insertLinkedPresentation(*pXImpressDocument, aSourceUrl);

    std::vector<OUString> aSlideIds;
    for (sal_uInt16 nSlide = 2; nSlide < 6; ++nSlide)
    {
        editSlide(*pXImpressDocument, nSlide);
        aSlideIds.push_back(getSlideId(*pDoc, nSlide));
    }

    SdTestViewCallback aView;
    std::vector<OString> aNotUpdated;
    CPPUNIT_ASSERT_EQUAL(static_cast<sal_Int32>(0),
                         pXImpressDocument->refreshSlideLink(
                             u"presentation"_ustr, aPresentationId, u"Q3 deck.odp"_ustr, aSourceUrl,
                             u"2026-11-04T10:00:00Z"_ustr, OUString(), &aNotUpdated, false,
                             aSlideIds));
    CPPUNIT_ASSERT(aNotUpdated.empty());

    CPPUNIT_ASSERT_EQUAL(sal_uInt16(6), pDoc->GetSdPageCount(PageKind::Standard));
    for (sal_uInt16 nSlide = 2; nSlide < 6; ++nSlide)
    {
        CPPUNIT_ASSERT_EQUAL(aSlideIds[nSlide - 2], getSlideId(*pDoc, nSlide));
        CPPUNIT_ASSERT(findSlideLink(*pDoc, nSlide)->mbEdited);
    }
    CPPUNIT_ASSERT_EQUAL(sal_Int32(3), pDoc->GetSectionManager().GetSectionCount());
    const sd::SlideLinkRecord* pLink
        = pDoc->GetSlideLinkManager().Find(sd::SlideLinkKind::Presentation, aPresentationId);
    CPPUNIT_ASSERT(pLink);
    CPPUNIT_ASSERT_EQUAL(u"2026-11-04T10:00:00Z"_ustr, pLink->maLastModifiedTime);

    // Undo makes the links as old as before, and the views are told, although no slide and no
    // mark changed.
    aView.m_nSlideLinksChanged = 0;
    pDoc->GetDocSh()->GetUndoManager()->Undo();
    pLink = pDoc->GetSlideLinkManager().Find(sd::SlideLinkKind::Presentation, aPresentationId);
    CPPUNIT_ASSERT(pLink);
    CPPUNIT_ASSERT_EQUAL(u"2026-10-20T09:15:00Z"_ustr, pLink->maLastModifiedTime);
    CPPUNIT_ASSERT(aView.m_nSlideLinksChanged > 0);
}

CPPUNIT_TEST_FIXTURE(SdTiledRenderingTest, testClickBesideTextOfRotatedVerticalTextBox)
{
    // Given a vertical text box, its single column of text at the right edge, which is turned by
    // 90 degrees, so its line of text runs along the top edge of the page:
    SdXImpressDocument* pXImpressDocument = createDoc("vertical-text-box.fodp");
    sd::ViewShell* pViewShell = pXImpressDocument->GetDocShell()->GetViewShell();
    SdrObject* pObject = pViewShell->GetActualPage()->GetObj(0);
    Point aCenter = pObject->GetCurrentBoundRect().Center();
    pObject->Rotate(aCenter, 9000_deg100, 1.0, 0.0);
    ::tools::Rectangle aRect = pObject->GetCurrentBoundRect();
    // The empty part of the box, about a line away from the text, and the text itself.
    Point aBesideText = o3tl::convert(aCenter, o3tl::Length::mm100, o3tl::Length::twip);
    Point aOnText = o3tl::convert(Point(aCenter.getX(), aRect.Top() + 300), o3tl::Length::mm100,
                                  o3tl::Length::twip);

    // When the user clicks the empty part of the box:
    pXImpressDocument->postMouseEvent(COKitMouseEventType::BUTTONDOWN, aBesideText.getX(),
                                      aBesideText.getY(), 1, MOUSE_LEFT, 0);
    pXImpressDocument->postMouseEvent(COKitMouseEventType::BUTTONUP, aBesideText.getX(),
                                      aBesideText.getY(), 1, MOUSE_LEFT, 0);
    Scheduler::ProcessEventsToIdle();

    // Then the click selects the box and leaves its text alone:
    sd::View* pView = pViewShell->GetView();
    CPPUNIT_ASSERT_EQUAL(size_t(1), pView->GetMarkedObjectList().GetMarkCount());
    CPPUNIT_ASSERT(!pView->IsTextEdit());

    // And a click on the text still edits it:
    pXImpressDocument->postMouseEvent(COKitMouseEventType::BUTTONDOWN, aOnText.getX(),
                                      aOnText.getY(), 1, MOUSE_LEFT, 0);
    pXImpressDocument->postMouseEvent(COKitMouseEventType::BUTTONUP, aOnText.getX(),
                                      aOnText.getY(), 1, MOUSE_LEFT, 0);
    Scheduler::ProcessEventsToIdle();
    CPPUNIT_ASSERT(pView->IsTextEdit());
}

CPPUNIT_TEST_FIXTURE(SdTiledRenderingTest, testMasterTextEditContinuesAfterSlideViewCloses)
{
    // Given a second view that shows the first slide:
    SdXImpressDocument* pXImpressDocument = createDoc("2slides.odp");
    const int nView1 = KitHelper::getCurrentView();
    KitHelper::createView();
    pXImpressDocument->initializeForTiledRendering({});
    const int nView2 = KitHelper::getCurrentView();
    Scheduler::ProcessEventsToIdle();
    CPPUNIT_ASSERT_EQUAL(0, pXImpressDocument->getPart());

    // And the first view editing the title on the master page of that slide:
    KitHelper::setView(nView1);
    pXImpressDocument->setEditMode(1);
    Scheduler::ProcessEventsToIdle();
    KitHelper::setView(nView1);
    CPPUNIT_ASSERT_EQUAL(1, pXImpressDocument->getEditMode());
    sd::ViewShell* pViewShell1 = pXImpressDocument->GetDocShell()->GetViewShell();
    SdrView* pView1 = pViewShell1->GetView();
    SdPage* pMasterPage = static_cast<SdPage*>(pView1->GetSdrPageView()->GetPage());
    CPPUNIT_ASSERT(pMasterPage->IsMasterPage());
    SdrObject* pTitle = pMasterPage->GetPresObj(PresObjKind::Title);
    CPPUNIT_ASSERT(pTitle);
    pView1->SdrBeginTextEdit(pTitle);
    CPPUNIT_ASSERT(pView1->IsTextEdit());
    SdrOutliner* pOutliner = pView1->GetTextEditOutliner();
    // The window of the second view shows the title too, so it is told about the edit.
    CPPUNIT_ASSERT_EQUAL(size_t(2), pOutliner->GetViewCount());

    // When the second view closes:
    KitHelper::destroyView(nView2);
    Scheduler::ProcessEventsToIdle();
    KitHelper::setView(nView1);

    // Then the edit of the title keeps only the window of the first view:
    CPPUNIT_ASSERT_EQUAL(size_t(1), pOutliner->GetViewCount());

    // And the first view goes on editing the title:
    OutlinerView* pOutlinerView = pView1->GetTextEditOutlinerView();
    pOutlinerView->InsertText(u"one\ntwo\nthree\nfour"_ustr);
    Scheduler::ProcessEventsToIdle();
    CPPUNIT_ASSERT(pView1->IsTextEdit());
    CPPUNIT_ASSERT_EQUAL(sal_Int32(4), pOutliner->GetParagraphCount());
}

namespace
{
/// The images on the page.
std::vector<const Graphic*> imagesOf(const SdPage& rPage)
{
    std::vector<const Graphic*> aImages;
    for (const rtl::Reference<SdrObject>& pObject : rPage)
    {
        if (const auto* pGraphicObject = dynamic_cast<const SdrGrafObj*>(pObject.get()))
            aImages.push_back(&pGraphicObject->GetGraphic());
    }
    return aImages;
}

/// The number of images on the page that are decoded.
int countDecodedImages(const SdPage& rPage)
{
    int nDecoded = 0;
    for (const Graphic* pImage : imagesOf(rPage))
    {
        if (pImage->isAvailable())
            ++nDecoded;
    }
    return nDecoded;
}
}

CPPUNIT_TEST_FIXTURE(SdTiledRenderingTest, testSlideSwitchDecodesImagesForTileClient)
{
    // Given a presentation with two images on its second slide, drawn by a client from tiles:
    SdXImpressDocument* pXImpressDocument = createDoc("two-images-on-second-slide.odp");
    const SdPage* pPage = pXImpressDocument->GetDoc()->GetSdPage(1, PageKind::Standard);
    CPPUNIT_ASSERT_EQUAL(size_t(2), imagesOf(*pPage).size());
    CPPUNIT_ASSERT_EQUAL(0, countDecodedImages(*pPage));

    // When the client switches to the second slide:
    pXImpressDocument->setPart(1);
    Scheduler::ProcessEventsToIdle();

    // Then both images are decoded, ready to paint the tiles:
    CPPUNIT_ASSERT_EQUAL(2, countDecodedImages(*pPage));
}

CPPUNIT_TEST_FIXTURE(SdTiledRenderingTest, testSlideSwitchKeepsImagesEncodedForVectorClient)
{
    // Given a presentation with two images on its second slide, drawn by a client from vector
    // primitives:
    const ViewShellDocId nDocId = comphelper::COKit::getDocId();
    comphelper::COKit::setDrawnFromVectors(nDocId);
    comphelper::ScopeGuard aGuard([nDocId] { comphelper::COKit::clearDrawnFromVectors(nDocId); });
    SdXImpressDocument* pXImpressDocument = createDoc("two-images-on-second-slide.odp");
    const SdPage* pPage = pXImpressDocument->GetDoc()->GetSdPage(1, PageKind::Standard);
    CPPUNIT_ASSERT_EQUAL(size_t(2), imagesOf(*pPage).size());

    // When the client switches to the second slide:
    pXImpressDocument->setPart(1);
    Scheduler::ProcessEventsToIdle();

    // Then both images stay encoded, as the client is sent their encoded bytes:
    CPPUNIT_ASSERT_EQUAL(0, countDecodedImages(*pPage));
}

CPPUNIT_TEST_FIXTURE(SdTiledRenderingTest, testTileClientJoiningVectorDocumentPaintsImages)
{
    // Given a presentation opened by a client that draws from vector primitives, with two images
    // on its second slide:
    const ViewShellDocId nDocId = comphelper::COKit::getDocId();
    comphelper::COKit::setDrawnFromVectors(nDocId);
    comphelper::ScopeGuard aGuard([nDocId] { comphelper::COKit::clearDrawnFromVectors(nDocId); });
    SdXImpressDocument* pXImpressDocument = createDoc("two-images-on-second-slide.odp");
    const SdPage* pPage = pXImpressDocument->GetDoc()->GetSdPage(1, PageKind::Standard);
    CPPUNIT_ASSERT_EQUAL(size_t(2), imagesOf(*pPage).size());

    // When a second client that draws from tiles joins and switches to the second slide:
    KitHelper::createView();
    pXImpressDocument->initializeForTiledRendering({});
    pXImpressDocument->setPart(1);
    Scheduler::ProcessEventsToIdle();

    // Then the switch leaves both images encoded, as the document belongs to the vector client:
    CPPUNIT_ASSERT_EQUAL(0, countDecodedImages(*pPage));

    // And when the tile client paints the whole slide, 28cm by 15.75cm, at 20 pixels per cm:
    const Size aSlideSize(o3tl::toTwips(28000, o3tl::Length::mm100),
                          o3tl::toTwips(15750, o3tl::Length::mm100));
    const Size aTileSize(560, 315);
    ScopedVclPtrInstance<VirtualDevice> pDevice(DeviceFormat::WITHOUT_ALPHA);
    pDevice->SetOutputSizePixel(aTileSize);
    pXImpressDocument->paintTile(*pDevice, aTileSize.Width(), aTileSize.Height(), 0, 0,
                                 aSlideSize.Width(), aSlideSize.Height());
    pDevice->EnableMapMode(false);
    Bitmap aBitmap = pDevice->GetBitmap(Point(0, 0), aTileSize);

    // Then the painting decodes both images and the tile shows them. The red image is centered at
    // 6cm by 8cm and the blue one at 18cm by 8cm.
    CPPUNIT_ASSERT_EQUAL(2, countDecodedImages(*pPage));
    BitmapScopedReadAccess pAccess(aBitmap);
    const Color aRed(pAccess->GetPixel(160, 120));
    CPPUNIT_ASSERT_GREATER(sal_uInt8(150), aRed.GetRed());
    CPPUNIT_ASSERT_LESS(sal_uInt8(100), aRed.GetBlue());
    const Color aBlue(pAccess->GetPixel(160, 360));
    CPPUNIT_ASSERT_GREATER(sal_uInt8(150), aBlue.GetBlue());
    CPPUNIT_ASSERT_LESS(sal_uInt8(100), aBlue.GetRed());
}

CPPUNIT_TEST_FIXTURE(SdTiledRenderingTest, testSlideLinkKeptSourceRoundtripODP)
{
    loadFromURL(m_directories.getURLFromSrc(gSlideImportDataDir, u"slide-import-target.odp"));
    SdXImpressDocument* pXImpressDocument = dynamic_cast<SdXImpressDocument*>(mxComponent.get());
    CPPUNIT_ASSERT(pXImpressDocument);
    pXImpressDocument->initializeForTiledRendering({});
    sd::SlideLinkManager& rLinks = pXImpressDocument->GetDoc()->GetSlideLinkManager();

    // A source is kept with no slide linked to it, once, and takes a new name.
    CPPUNIT_ASSERT(pXImpressDocument->addSlideLinkSource(u"library/shapes"_ustr, u"Shapes"_ustr));
    CPPUNIT_ASSERT(pXImpressDocument->addSlideLinkSource(u"library/icons"_ustr, u"Icons.odp"_ustr));
    CPPUNIT_ASSERT(
        !pXImpressDocument->addSlideLinkSource(u"library/icons"_ustr, u"Icons.odp"_ustr));
    CPPUNIT_ASSERT(
        pXImpressDocument->addSlideLinkSource(u"library/shapes"_ustr, u"Shapes.odp"_ustr));
    // A source that cannot be read back is refused.
    CPPUNIT_ASSERT(!pXImpressDocument->addSlideLinkSource(OUString(), u"No link.odp"_ustr));
    CPPUNIT_ASSERT(!pXImpressDocument->addSlideLinkSource(u"library/\x0001"_ustr, OUString()));
    CPPUNIT_ASSERT_EQUAL(static_cast<size_t>(2), rLinks.GetSources().size());
    CPPUNIT_ASSERT(rLinks.GetLinks().empty());

    // The list a client reads names the kept sources next to the links.
    tools::JsonWriter aJsonWriter;
    CPPUNIT_ASSERT(pXImpressDocument->getSlideLinks(aJsonWriter));
    std::stringstream aStream((std::string(aJsonWriter.finishAndGetAsOString())));
    boost::property_tree::ptree aTree;
    boost::property_tree::read_json(aStream, aTree);
    std::vector<std::string> aListed;
    for (const auto& rSource : aTree.get_child("sources"))
        aListed.push_back(rSource.second.get<std::string>("source") + "="
                          + rSource.second.get<std::string>("name"));
    CPPUNIT_ASSERT_EQUAL(static_cast<size_t>(2), aListed.size());
    CPPUNIT_ASSERT_EQUAL(std::string("library/shapes=Shapes.odp"), aListed[0]);
    CPPUNIT_ASSERT_EQUAL(std::string("library/icons=Icons.odp"), aListed[1]);

    // The kept sources survive a save to ODF and the load back, in order and under the
    // identifiers they were recorded with.
    const std::vector<sd::SlideLinkSource> aKept = rLinks.GetSources();
    CPPUNIT_ASSERT_EQUAL(u"library/shapes"_ustr, aKept[0].maSource);
    CPPUNIT_ASSERT_EQUAL(u"Shapes.odp"_ustr, aKept[0].maName);
    CPPUNIT_ASSERT_EQUAL(u"library/icons"_ustr, aKept[1].maSource);
    CPPUNIT_ASSERT(aKept[0].maId.startsWith("{"));
    CPPUNIT_ASSERT(aKept[0].maId != aKept[1].maId);
    saveAndReload(TestFilter::ODP);
    pXImpressDocument = dynamic_cast<SdXImpressDocument*>(mxComponent.get());
    CPPUNIT_ASSERT(pXImpressDocument);
    pXImpressDocument->initializeForTiledRendering({});
    sd::SlideLinkManager& rReloaded = pXImpressDocument->GetDoc()->GetSlideLinkManager();
    CPPUNIT_ASSERT(bool(aKept == rReloaded.GetSources()));
    // A kept source is no link: the list of links stays empty.
    CPPUNIT_ASSERT(rReloaded.GetLinks().empty());

    // A source goes on its own, and undo brings it back.
    CPPUNIT_ASSERT(pXImpressDocument->removeSlideLinkSource(u"library/shapes"_ustr));
    CPPUNIT_ASSERT(!pXImpressDocument->removeSlideLinkSource(u"library/shapes"_ustr));
    CPPUNIT_ASSERT_EQUAL(static_cast<size_t>(1), rReloaded.GetSources().size());
    CPPUNIT_ASSERT_EQUAL(u"library/icons"_ustr, rReloaded.GetSources()[0].maSource);
    pXImpressDocument->GetDocShell()->GetUndoManager()->Undo();
    CPPUNIT_ASSERT(bool(aKept == rReloaded.GetSources()));
}

CPPUNIT_TEST_FIXTURE(SdTiledRenderingTest, testSlideLinkPresentationTakesKeptSource)
{
    loadFromURL(m_directories.getURLFromSrc(gSlideImportDataDir, u"slide-import-target.odp"));
    SdXImpressDocument* pXImpressDocument = dynamic_cast<SdXImpressDocument*>(mxComponent.get());
    CPPUNIT_ASSERT(pXImpressDocument);
    pXImpressDocument->initializeForTiledRendering({});

    // The source is kept with nothing linked to it, and the whole presentation is linked after.
    CPPUNIT_ASSERT(pXImpressDocument->addSlideLinkSource(u"Q3 deck.odp"_ustr, u"Q3 deck.odp"_ustr));
    const OUString aKeptId
        = pXImpressDocument->GetDoc()->GetSlideLinkManager().GetSources()[0].maId;
    const OUString aPresentationId = insertLinkedPresentation(
        *pXImpressDocument,
        m_directories.getURLFromSrc(gSlideImportDataDir, u"slide-import-presentation.odp"));

    // The link holds under the identifier the kept source had, and the source is kept once.
    CPPUNIT_ASSERT_EQUAL(aKeptId, aPresentationId);
    CPPUNIT_ASSERT_EQUAL(
        static_cast<size_t>(1),
        pXImpressDocument->GetDoc()->GetSlideLinkManager().GetSources().size());

    // Saved, the two are one record: the link comes back with its slides and the source kept.
    saveAndReload(TestFilter::ODP);
    pXImpressDocument = dynamic_cast<SdXImpressDocument*>(mxComponent.get());
    CPPUNIT_ASSERT(pXImpressDocument);
    pXImpressDocument->initializeForTiledRendering({});
    {
        sd::SlideLinkManager& rLinks = pXImpressDocument->GetDoc()->GetSlideLinkManager();
        const sd::SlideLinkRecord* pLink
            = rLinks.Find(sd::SlideLinkKind::Presentation, aPresentationId);
        CPPUNIT_ASSERT(pLink);
        CPPUNIT_ASSERT_EQUAL(static_cast<size_t>(4), pLink->maSlides.size());
        CPPUNIT_ASSERT_EQUAL(static_cast<size_t>(1), rLinks.GetSources().size());
        CPPUNIT_ASSERT_EQUAL(aKeptId, rLinks.GetSources()[0].maId);
    }

    // With the link taken off, the source stays kept under the same identifier, with no slides.
    CPPUNIT_ASSERT(pXImpressDocument->breakSlideLink(u"presentation"_ustr, aPresentationId,
                                                     /*bDeep=*/true));
    saveAndReload(TestFilter::ODP);
    pXImpressDocument = dynamic_cast<SdXImpressDocument*>(mxComponent.get());
    CPPUNIT_ASSERT(pXImpressDocument);
    sd::SlideLinkManager& rLinks = pXImpressDocument->GetDoc()->GetSlideLinkManager();
    CPPUNIT_ASSERT(!rLinks.Find(sd::SlideLinkKind::Presentation, aPresentationId));
    CPPUNIT_ASSERT(rLinks.GetLinks().empty());
    CPPUNIT_ASSERT_EQUAL(static_cast<size_t>(1), rLinks.GetSources().size());
    CPPUNIT_ASSERT_EQUAL(aKeptId, rLinks.GetSources()[0].maId);
    CPPUNIT_ASSERT_EQUAL(u"Q3 deck.odp"_ustr, rLinks.GetSources()[0].maSource);
}

// A source kept by linking the whole of it stays kept when an earlier keep is undone
CPPUNIT_TEST_FIXTURE(SdTiledRenderingTest, testSlideLinkKeptSourceUndoLeavesOtherSources)
{
    loadFromURL(m_directories.getURLFromSrc(gSlideImportDataDir, u"slide-import-target.odp"));
    SdXImpressDocument* pXImpressDocument = dynamic_cast<SdXImpressDocument*>(mxComponent.get());
    CPPUNIT_ASSERT(pXImpressDocument);
    pXImpressDocument->initializeForTiledRendering({});
    sd::SlideLinkManager& rLinks = pXImpressDocument->GetDoc()->GetSlideLinkManager();

    CPPUNIT_ASSERT(
        pXImpressDocument->addSlideLinkSource(u"library/icons"_ustr, u"Icons.odp"_ustr));
    insertLinkedPresentation(
        *pXImpressDocument,
        m_directories.getURLFromSrc(gSlideImportDataDir, u"slide-import-presentation.odp"));
    CPPUNIT_ASSERT_EQUAL(static_cast<size_t>(2), rLinks.GetSources().size());
    const OUString aLinkedSource = rLinks.GetSources()[1].maSource;

    // The linking is undone and then the keep. The linked source is the one still kept.
    SfxUndoManager* pUndoManager = pXImpressDocument->GetDocShell()->GetUndoManager();
    pUndoManager->Undo();
    CPPUNIT_ASSERT(rLinks.GetLinks().empty());
    pUndoManager->Undo();
    CPPUNIT_ASSERT_EQUAL(static_cast<size_t>(1), rLinks.GetSources().size());
    CPPUNIT_ASSERT_EQUAL(aLinkedSource, rLinks.GetSources()[0].maSource);

    // Redo keeps the first source again, in the place it had.
    pUndoManager->Redo();
    CPPUNIT_ASSERT_EQUAL(static_cast<size_t>(2), rLinks.GetSources().size());
    CPPUNIT_ASSERT_EQUAL(u"library/icons"_ustr, rLinks.GetSources()[0].maSource);
}

CPPUNIT_TEST_FIXTURE(SdTiledRenderingTest, testSidebarComboBoxRenderEntryPastEnd)
{
    // Given a selected shape, so that the sidebar has the line panel with its arrow style list,
    // whose entries the client asks for as images. The sidebar has the line panel on a phone, and
    // a view takes its form factor when it is created.
    KitHelper::setDeviceFormFactor(u"mobile");
    comphelper::ScopeGuard aFormFactorGuard([] { KitHelper::setDeviceFormFactor(u""); });
    createDoc("dummy.odp");
    SdTestViewCallback aView;
    sfx2::sidebar::Sidebar::Setup(u"");
    Scheduler::ProcessEventsToIdle();
    dispatchCommand(mxComponent, u".uno:BasicShapes.quadrat"_ustr, {});
    Scheduler::ProcessEventsToIdle();
    // The bindings send the state of the shape to the sidebar on a timer, and the arrow style
    // list is filled from that state. Update the bindings now, so that the list has its entries.
    SfxViewShell::Current()->GetViewFrame().GetBindings().Update();
    Scheduler::ProcessEventsToIdle();
    const OUString sSidebarId
        = OUString::number(reinterpret_cast<sal_uInt64>(SfxViewShell::Current())) + "sidebar";
    const std::string aControlId("startarrowstyle");

    auto aRenderEntry = [&](const OUString& rPos) {
        aView.m_aJSDialogMessages.clear();
        StringMap aRender{ { u"type"_ustr, u"combobox"_ustr },
                           { u"cmd"_ustr, u"render_entry"_ustr },
                           { u"data"_ustr, OUString(rPos + ";100;100") } };
        CPPUNIT_ASSERT(
            jsdialog::ExecuteAction(sSidebarId, OUString::fromUtf8(aControlId), aRender));
        Scheduler::ProcessEventsToIdle();
    };
    auto aHasImage = [&](const std::string& rPos) {
        return std::any_of(aView.m_aJSDialogMessages.begin(), aView.m_aJSDialogMessages.end(),
                           [&](const boost::property_tree::ptree& rMessage) {
                               return rMessage.get("data.control_id", "") == aControlId
                                      && rMessage.get("data.action_type", "") == "rendered_entry"
                                      && rMessage.get("data.pos", "") == rPos;
                           });
    };
    auto aHasUpdate = [&]() {
        return std::any_of(aView.m_aJSDialogMessages.begin(), aView.m_aJSDialogMessages.end(),
                           [&](const boost::property_tree::ptree& rMessage) {
                               return rMessage.get("action", "") == "update"
                                      && rMessage.get("control.id", "") == aControlId;
                           });
    };

    // When the client asks for the first entry, it gets its image:
    aRenderEntry(u"0"_ustr);
    CPPUNIT_ASSERT(aHasImage("0"));

    // When the client asks for an entry past the end of the list, as it does when the list
    // changed while the request was on its way:
    aRenderEntry(u"1000"_ustr);

    // Then it gets the current state of the list, to ask again from, and no image.
    CPPUNIT_ASSERT(!aHasImage("1000"));
    CPPUNIT_ASSERT(aHasUpdate());
}

namespace
{
/// Starts text edit in the title "First slide" of 2slides.odp.
OutlinerView* beginTitleEdit(SdXImpressDocument& rDocument)
{
    sd::ViewShell* pViewShell = rDocument.GetDocShell()->GetViewShell();
    SdrView* pView = pViewShell->GetView();
    SdrObject* pTitle = pViewShell->GetActualPage()->GetObj(0);
    pView->MarkObj(pTitle, pView->GetSdrPageView());
    pView->SdrBeginTextEdit(pTitle);
    OutlinerView* pOutlinerView = pView->GetTextEditOutlinerView();
    CPPUNIT_ASSERT(pOutlinerView);
    return pOutlinerView;
}
}

CPPUNIT_TEST_FIXTURE(SdTiledRenderingTest, testQuickLineBreakReplacesBackwardRange)
{
    // Given a title in edit mode, with the cursor at its start:
    SdXImpressDocument* pXImpressDocument = createDoc("2slides.odp");
    OutlinerView* pOutlinerView = beginTitleEdit(*pXImpressDocument);
    pOutlinerView->SetSelection(ESelection(0, 0));

    // When a line break replaces " slide", given as a range from its end backwards:
    EditEngine& rEditEngine = pOutlinerView->GetEditView().getEditEngine();
    rEditEngine.QuickInsertLineBreak(ESelection(0, 11, 0, 5));

    // Then the line break takes the place of that text:
    CPPUNIT_ASSERT_EQUAL(sal_Int32(1), rEditEngine.GetParagraphCount());
    CPPUNIT_ASSERT_EQUAL(u"First\n"_ustr, rEditEngine.GetText(0));
}

CPPUNIT_TEST_FIXTURE(SdTiledRenderingTest, testLineBreakReplacesBackwardSelection)
{
    // Given a title in edit mode, with " slide" selected from its end backwards:
    SdXImpressDocument* pXImpressDocument = createDoc("2slides.odp");
    OutlinerView* pOutlinerView = beginTitleEdit(*pXImpressDocument);
    pOutlinerView->SetSelection(ESelection(0, 11, 0, 5));

    // When a line break is typed:
    pXImpressDocument->postKeyEvent(COKitKeyEventType::DOWN, 0, KEY_SHIFT | KEY_RETURN);
    pXImpressDocument->postKeyEvent(COKitKeyEventType::UP, 0, KEY_SHIFT | KEY_RETURN);
    Scheduler::ProcessEventsToIdle();

    // Then the line break takes the place of the selected text, and the cursor is after it:
    EditEngine& rEditEngine = pOutlinerView->GetEditView().getEditEngine();
    CPPUNIT_ASSERT_EQUAL(sal_Int32(1), rEditEngine.GetParagraphCount());
    CPPUNIT_ASSERT_EQUAL(u"First\n"_ustr, rEditEngine.GetText(0));
    CPPUNIT_ASSERT_EQUAL(ESelection(0, 6), pOutlinerView->GetSelection());
}

CPPUNIT_TEST_FIXTURE(SdTiledRenderingTest, testParagraphBreakReplacesSelectionAcrossParagraphs)
{
    // Given a shape with the paragraphs "One" and "Two" in edit mode, with "ne" and "T" selected:
    SdXImpressDocument* pXImpressDocument = createDoc("2slides.odp");
    sd::ViewShell* pViewShell = pXImpressDocument->GetDocShell()->GetViewShell();
    SdrView* pView = pViewShell->GetView();
    rtl::Reference<SdrObjCustomShape> pShape = new SdrObjCustomShape(*pXImpressDocument->GetDoc());
    const OUString aType(u"rectangle"_ustr);
    pShape->MergeDefaultAttributes(&aType);
    pShape->SetLogicRect(::tools::Rectangle(Point(1000, 1000), Size(10000, 5000)));
    pViewShell->GetActualPage()->InsertObject(pShape.get());
    pShape->SetText(u"One\nTwo"_ustr);
    pView->MarkObj(pShape.get(), pView->GetSdrPageView());
    pView->SdrBeginTextEdit(pShape.get());
    OutlinerView* pOutlinerView = pView->GetTextEditOutlinerView();
    CPPUNIT_ASSERT(pOutlinerView);
    pOutlinerView->SetSelection(ESelection(0, 1, 1, 1));

    // When Enter is pressed:
    pXImpressDocument->postKeyEvent(COKitKeyEventType::DOWN, 0, KEY_RETURN);
    pXImpressDocument->postKeyEvent(COKitKeyEventType::UP, 0, KEY_RETURN);
    Scheduler::ProcessEventsToIdle();

    // Then a new paragraph starts in place of the selected text, with the cursor at its start:
    EditEngine& rEditEngine = pOutlinerView->GetEditView().getEditEngine();
    CPPUNIT_ASSERT_EQUAL(sal_Int32(2), rEditEngine.GetParagraphCount());
    CPPUNIT_ASSERT_EQUAL(u"O"_ustr, rEditEngine.GetText(0));
    CPPUNIT_ASSERT_EQUAL(u"wo"_ustr, rEditEngine.GetText(1));
    CPPUNIT_ASSERT_EQUAL(ESelection(1, 0), pOutlinerView->GetSelection());
}

CPPUNIT_TEST_FIXTURE(SdTiledRenderingTest, testRenameMasterDialogAsync)
{
    // Given a presentation in the master view, and an answer that waits for a dialog.
    createDoc("2slides.odp");
    SdTestViewCallback aView;
    dispatchCommand(mxComponent, u".uno:SlideMasterPage"_ustr, {});
    DialogAnswer aAnswer([](vcl::Window& rDialog) {
        StringMap aClick{ { u"type"_ustr, u"responsebutton"_ustr },
                          { u"cmd"_ustr, u"click"_ustr },
                          { u"data"_ustr, OUString::number(RET_CANCEL) } };
        jsdialog::ExecuteAction(
            OUString::number(static_cast<sal_uInt64>(rDialog.GetKitWindowId())), u"cancel"_ustr,
            aClick);
    });
    aAnswer.post();

    // When the dialog is opened, without the event loop that the dispatchCommand of the test runs.
    comphelper::dispatchCommand(u".uno:RenameMasterPage"_ustr, {});

    // Then the command returns before the answer, and the dialog is still open to take it.
    CPPUNIT_ASSERT(!aAnswer.isAnswered());
    Scheduler::ProcessEventsToIdle();
    CPPUNIT_ASSERT(aAnswer.isAnswered());
}

CPPUNIT_PLUGIN_IMPLEMENT();

/* vim:set shiftwidth=4 softtabstop=4 expandtab: */
