/* -*- Mode: C++; tab-width: 4; indent-tabs-mode: nil; c-basic-offset: 4 -*- */
/*
 * This file is part of the Collabora Office project.
 *
 * This Source Code Form is subject to the terms of the Mozilla Public
 * License, v. 2.0. If a copy of the MPL was not distributed with this
 * file, You can obtain one at http://mozilla.org/MPL/2.0/.
 */

#include <swmodeltestbase.hxx>

#include <boost/property_tree/json_parser.hpp>

#include <com/sun/star/drawing/XDrawPageSupplier.hpp>
#include <com/sun/star/text/XTextDocument.hpp>

#include <COKit/COKit.hxx>
#include <comphelper/kit.hxx>
#include <comphelper/propertyvalue.hxx>
#include <sfx2/kit/helper.hxx>
#include <sfx2/viewfrm.hxx>
#include <svx/svdobj.hxx>
#include <svx/svdview.hxx>
#include <test/kitcallback.hxx>
#include <vcl/event.hxx>
#include <vcl/ptrstyle.hxx>
#include <vcl/scheduler.hxx>

#include <cmdid.h>
#include <cntfrm.hxx>
#include <docsh.hxx>
#include <edtwin.hxx>
#include <flyfrm.hxx>
#include <fmtinfmt.hxx>
#include <frameformats.hxx>
#include <IDocumentRedlineAccess.hxx>
#include <itabenum.hxx>
#include <tabfrm.hxx>
#include <unotxdoc.hxx>
#include <view.hxx>
#include <viscrs.hxx>
#include <wrtsh.hxx>

using namespace css;
using namespace ::cpo;
using namespace ::cpo::uno;

namespace
{
/// Covers sw/source/uibase/docvw/ fixes.
class Test : public SwModelTestBase
{
};
}

CPPUNIT_TEST_FIXTURE(Test, testShiftClickOnImage)
{
    // Given a document with a fly frame:
    createSwDoc();
    SwDoc* pDoc = getSwDoc();
    SwWrtShell* pWrtShell = getSwDocShell()->GetWrtShell();
    uno::Reference<lang::XMultiServiceFactory> xMSF(mxComponent, uno::UNO_QUERY);
    uno::Reference<text::XTextDocument> xTextDocument(mxComponent, uno::UNO_QUERY);
    uno::Reference<text::XText> xText = xTextDocument->getText();
    uno::Reference<text::XTextCursor> xCursor = xText->createTextCursor();
    uno::Reference<beans::XPropertySet> xTextGraphic(
        xMSF->createInstance(u"com.sun.star.text.TextGraphicObject"_ustr), uno::UNO_QUERY);
    xTextGraphic->setPropertyValue(u"AnchorType"_ustr,
                                   cpo::uno::Any(text::TextContentAnchorType_AS_CHARACTER));
    xTextGraphic->setPropertyValue(u"Size"_ustr, cpo::uno::Any(awt::Size(5000, 5000)));
    uno::Reference<text::XTextContent> xTextContent(xTextGraphic, uno::UNO_QUERY);
    xText->insertTextContent(xCursor, xTextContent, false);
    pWrtShell->SttEndDoc(/*bStt=*/false);

    // When shift-clicking on that fly frame:
    auto& rSpzFormats = *pDoc->GetSpzFrameFormats();
    auto pFrameFormat = dynamic_cast<SwFlyFrameFormat*>(rSpzFormats[0]);
    CPPUNIT_ASSERT(pFrameFormat);
    SwFlyFrame* pFlyFrame = pFrameFormat->GetFrame();
    vcl::Window& rEditWin = getSwDocShell()->GetView()->GetEditWin();
    Point aFlyCenter = rEditWin.LogicToPixel(pFlyFrame->getFrameArea().Center());
    MouseEvent aClickEvent(aFlyCenter, 1, MouseEventModifiers::SIMPLECLICK, MOUSE_LEFT, KEY_SHIFT);
    rEditWin.MouseButtonDown(aClickEvent);
    rEditWin.MouseButtonUp(aClickEvent);

    // Then make sure that the fly frame is selected:
    SelectionType eType = pWrtShell->GetSelectionType();
    // Without the accompanying fix in place, this test would have failed with:
    // - Expected: 2 (SelectionType::Graphic)
    // - Actual  : 1 (SelectionType::Text)
    // i.e. the fly frame was not selected, while a plain click or ctrl-click selected it.
    CPPUNIT_ASSERT_EQUAL(SelectionType::Graphic, eType);
}

namespace
{
/// Interception implementation that catches the graphic dialog.
class GraphicDialogInterceptor : public cppu::WeakImplHelper<frame::XDispatchProviderInterceptor>
{
    uno::Reference<frame::XDispatchProvider> m_xMaster;
    uno::Reference<frame::XDispatchProvider> m_xSlave;
    int m_nGraphicDialogs = 0;

public:
    // XDispatchProviderInterceptor
    uno::Reference<frame::XDispatchProvider> getMasterDispatchProvider() override;
    uno::Reference<frame::XDispatchProvider> getSlaveDispatchProvider() override;
    void setMasterDispatchProvider(
        const uno::Reference<frame::XDispatchProvider>& xNewSupplier) override;
    void
    setSlaveDispatchProvider(const uno::Reference<frame::XDispatchProvider>& xNewSupplier) override;

    // XDispatchProvider
    uno::Reference<frame::XDispatch> queryDispatch(const util::URL& rURL,
                                                            const OUString& rTargetFrameName,
                                                            sal_Int32 SearchFlags) override;
    cpo::uno::Sequence<uno::Reference<frame::XDispatch>>
    queryDispatches(const cpo::uno::Sequence<frame::DispatchDescriptor>& rRequests) override;

    int GetGraphicDialogs() const;
};
}

uno::Reference<frame::XDispatchProvider> GraphicDialogInterceptor::getMasterDispatchProvider()
{
    return m_xMaster;
}

uno::Reference<frame::XDispatchProvider> GraphicDialogInterceptor::getSlaveDispatchProvider()
{
    return m_xSlave;
}

void GraphicDialogInterceptor::setMasterDispatchProvider(
    const uno::Reference<frame::XDispatchProvider>& xNewSupplier)
{
    m_xMaster = xNewSupplier;
}

void GraphicDialogInterceptor::setSlaveDispatchProvider(
    const uno::Reference<frame::XDispatchProvider>& xNewSupplier)
{
    m_xSlave = xNewSupplier;
}

uno::Reference<frame::XDispatch>
GraphicDialogInterceptor::queryDispatch(const util::URL& rURL, const OUString& rTargetFrameName,
                                        sal_Int32 nSearchFlags)
{
    if (rURL.Complete == ".uno:GraphicDialog")
    {
        ++m_nGraphicDialogs;
    }

    return m_xSlave->queryDispatch(rURL, rTargetFrameName, nSearchFlags);
}

cpo::uno::Sequence<uno::Reference<frame::XDispatch>> GraphicDialogInterceptor::queryDispatches(
    const cpo::uno::Sequence<frame::DispatchDescriptor>& /*rRequests*/)
{
    return {};
}

int GraphicDialogInterceptor::GetGraphicDialogs() const { return m_nGraphicDialogs; }

CPPUNIT_TEST_FIXTURE(Test, testShiftDoubleClickOnImage)
{
    // Given a document with a fly frame, and an interceptor to catch the graphic dialog:
    createSwDoc();
    SwDoc* pDoc = getSwDoc();
    SwWrtShell* pWrtShell = getSwDocShell()->GetWrtShell();
    uno::Reference<lang::XMultiServiceFactory> xMSF(mxComponent, uno::UNO_QUERY);
    uno::Reference<text::XTextDocument> xTextDocument(mxComponent, uno::UNO_QUERY);
    uno::Reference<text::XText> xText = xTextDocument->getText();
    uno::Reference<text::XTextCursor> xCursor = xText->createTextCursor();
    uno::Reference<beans::XPropertySet> xTextGraphic(
        xMSF->createInstance(u"com.sun.star.text.TextGraphicObject"_ustr), uno::UNO_QUERY);
    xTextGraphic->setPropertyValue(u"AnchorType"_ustr,
                                   cpo::uno::Any(text::TextContentAnchorType_AS_CHARACTER));
    xTextGraphic->setPropertyValue(u"Size"_ustr, cpo::uno::Any(awt::Size(5000, 5000)));
    uno::Reference<text::XTextContent> xTextContent(xTextGraphic, uno::UNO_QUERY);
    xText->insertTextContent(xCursor, xTextContent, false);
    pWrtShell->SttEndDoc(/*bStt=*/false);
    uno::Reference<frame::XModel> xModel(mxComponent, uno::UNO_QUERY);
    uno::Reference<frame::XDispatchProviderInterception> xRegistration(
        xModel->getCurrentController()->getFrame(), uno::UNO_QUERY);
    rtl::Reference pInterceptor(new GraphicDialogInterceptor);
    xRegistration->registerDispatchProviderInterceptor(pInterceptor);

    // When shift-double-clicking on that fly frame:
    auto& rSpzFormats = *pDoc->GetSpzFrameFormats();
    auto pFrameFormat = dynamic_cast<SwFlyFrameFormat*>(rSpzFormats[0]);
    CPPUNIT_ASSERT(pFrameFormat);
    SwFlyFrame* pFlyFrame = pFrameFormat->GetFrame();
    vcl::Window& rEditWin = getSwDocShell()->GetView()->GetEditWin();
    Point aFlyCenter = rEditWin.LogicToPixel(pFlyFrame->getFrameArea().Center());
    MouseEvent aClickEvent(aFlyCenter, 1, MouseEventModifiers::SIMPLECLICK, MOUSE_LEFT, KEY_SHIFT);
    rEditWin.MouseButtonDown(aClickEvent);
    rEditWin.MouseButtonUp(aClickEvent);
    aClickEvent
        = MouseEvent(aFlyCenter, 2, MouseEventModifiers::SIMPLECLICK, MOUSE_LEFT, KEY_SHIFT);
    rEditWin.MouseButtonDown(aClickEvent);
    rEditWin.MouseButtonUp(aClickEvent);

    // Then make sure that the fly frame's dialog is dispatched:
    int nGraphicDialogs = pInterceptor->GetGraphicDialogs();
    // Without the accompanying fix in place, this test would have failed with:
    // - Expected greater than: 0 (2)
    // - Actual  : 0
    // i.e. the fly frame's dialog was not dispatched, while a plain click or ctrl-click dispatched
    // it.
    CPPUNIT_ASSERT_GREATER(0, nGraphicDialogs);
}

namespace
{
/// Test COKit callback, handling just COKitCallbackType::TOOLTIP.
struct TooltipCallback
{
    std::string text;
    std::string rect;
    std::string anchorRectangles;
    std::string redlineType;

    static void callback(COKitCallbackType eType, const char* pPayload, void* pData);
    void callbackImpl(COKitCallbackType eType, const char* pPayload);
};

void TooltipCallback::callback(COKitCallbackType eType, const char* pPayload, void* pData)
{
    static_cast<TooltipCallback*>(pData)->callbackImpl(eType, pPayload);
}

void TooltipCallback::callbackImpl(COKitCallbackType eType, const char* pPayload)
{
    if (eType == COKitCallbackType::TOOLTIP)
    {
        std::stringstream aStream(pPayload);
        boost::property_tree::ptree aTree;
        boost::property_tree::read_json(aStream, aTree);
        text = aTree.get_child("text").get_value<std::string>();
        rect = aTree.get_child("rectangle").get_value<std::string>();
        auto it = aTree.find("anchorRectangles");
        if (it != aTree.not_found())
        {
            std::vector<std::string> aRects;
            for (const auto& rRect : it->second)
                aRects.push_back(rRect.second.get_value<std::string>());
            std::stringstream aRectStream;
            for (size_t i = 0; i < aRects.size(); ++i)
            {
                if (i > 0)
                    aRectStream << "; ";
                aRectStream << aRects[i];
            }
            anchorRectangles = aRectStream.str();
        }
        auto itType = aTree.find("redlineType");
        if (itType != aTree.not_found())
            redlineType = itType->second.get_value<std::string>();
    }
}
}

CPPUNIT_TEST_FIXTURE(Test, testRedlineTooltipAnchorRectangles)
{
    // Set up COKit:
    comphelper::COKit::setActive(true);

    // Given a document with a redline:
    createSwDoc();
    getSwTextDoc()->initializeForTiledRendering(cpo::uno::Sequence<beans::PropertyValue>());
    SwWrtShell* pWrtShell = getSwDocShell()->GetWrtShell();
    TooltipCallback aCallback;
    TestKitCallbackWrapper aCallbackWrapper(&TooltipCallback::callback, &aCallback);
    pWrtShell->GetSfxViewShell()->setCOKitViewCallback(&aCallbackWrapper);
    aCallbackWrapper.setKitViewId(KitHelper::getView(*pWrtShell->GetSfxViewShell()));
    pWrtShell->SetRedlineFlagsAndCheckInsMode(RedlineFlags::On | RedlineFlags::ShowMask);
    pWrtShell->Insert(u"test"_ustr);

    // When moving the mouse over the redline:
    SwShellCursor* pShellCursor = pWrtShell->getShellCursor(false);
    CPPUNIT_ASSERT(pShellCursor);
    pWrtShell->EndOfSection(/*bSelect=*/false);
    Point aEnd = pShellCursor->GetSttPos();
    pWrtShell->StartOfSection(/*bSelect=*/false);
    Point aStart = pShellCursor->GetSttPos();
    Point aMiddle((aStart.getX() + aEnd.getX()) / 2, (aStart.getY() + aEnd.getY()) / 2);
    getSwTextDoc()->postMouseEvent(COKitMouseEventType::MOVE, aMiddle.getX(), aMiddle.getY(), 1, 0,
                                   0);
    Scheduler::ProcessEventsToIdle();

    // Then make sure the tooltip callback has redlineType and anchorRectangles:
    // Without the accompanying fix in place, this test would have failed, no anchor rectangles were
    // emitted.
    CPPUNIT_ASSERT(!aCallback.anchorRectangles.empty());
    CPPUNIT_ASSERT_EQUAL(std::string("Insert"), aCallback.redlineType);

    // Tear down COKit:
    pWrtShell->GetSfxViewShell()->setCOKitViewCallback(nullptr);
}

CPPUNIT_TEST_FIXTURE(Test, testHyperlinkTooltipTitle)
{
    // Set up COKit:
    comphelper::COKit::setActive(true);

    // Given a document with a hyperlink that has both a name and a title:
    createSwDoc();
    getSwTextDoc()->initializeForTiledRendering(cpo::uno::Sequence<beans::PropertyValue>());
    SwWrtShell* pWrtShell = getSwDocShell()->GetWrtShell();
    TooltipCallback aCallback;
    TestKitCallbackWrapper aCallbackWrapper(&TooltipCallback::callback, &aCallback);
    pWrtShell->GetSfxViewShell()->setCOKitViewCallback(&aCallbackWrapper);
    aCallbackWrapper.setKitViewId(KitHelper::getView(*pWrtShell->GetSfxViewShell()));
    SwFormatINetFormat aINetFormat(u"https://example.org/"_ustr, OUString());
    aINetFormat.SetName(u"Name tip"_ustr);
    aINetFormat.SetTitle(u"Title tip"_ustr);
    pWrtShell->Insert(u"example"_ustr);
    pWrtShell->SelAll();
    pWrtShell->SetAttrItem(aINetFormat);
    pWrtShell->ClearMark();

    // When moving the mouse over the hyperlink:
    SwShellCursor* pShellCursor = pWrtShell->getShellCursor(false);
    CPPUNIT_ASSERT(pShellCursor);
    pWrtShell->EndOfSection(/*bSelect=*/false);
    Point aEnd = pShellCursor->GetSttPos();
    pWrtShell->StartOfSection(/*bSelect=*/false);
    Point aStart = pShellCursor->GetSttPos();
    Point aMiddle((aStart.getX() + aEnd.getX()) / 2, (aStart.getY() + aEnd.getY()) / 2);
    getSwTextDoc()->postMouseEvent(COKitMouseEventType::MOVE, aMiddle.getX(), aMiddle.getY(), 1, 0,
                                   0);
    Scheduler::ProcessEventsToIdle();

    // Then make sure the tooltip is the title:
    // Without the accompanying fix in place, this test would have failed, the tooltip was the
    // name.
    CPPUNIT_ASSERT_EQUAL(std::string("Title tip"), aCallback.text);

    // Tear down COKit:
    pWrtShell->GetSfxViewShell()->setCOKitViewCallback(nullptr);
}

CPPUNIT_TEST_FIXTURE(Test, testResizeAfterTextEdit)
{
    // Given a document with a shape that has text, selected, and in text edit:
    createSwDoc();
    auto xFactory(mxComponent.queryThrow<lang::XMultiServiceFactory>());
    auto xShape(xFactory->createInstance(u"com.sun.star.drawing.RectangleShape"_ustr)
                    .queryThrow<drawing::XShape>());
    mxComponent.queryThrow<drawing::XDrawPageSupplier>()->getDrawPage()->add(xShape);
    xShape->setPosition(awt::Point(2000, 2000));
    xShape->setSize(awt::Size(5000, 5000));
    xShape.queryThrow<text::XText>()->setString(u"x"_ustr);
    SdrObject* pObject = SdrObject::getSdrObjectFromXShape(xShape);
    CPPUNIT_ASSERT(pObject);
    SwWrtShell* pWrtShell = getSwDocShell()->GetWrtShell();
    vcl::Window& rEditWin = getSwDocShell()->GetView()->GetEditWin();
    const Point aCenter = rEditWin.LogicToPixel(pObject->GetCurrentBoundRect().Center());
    // click to select the shape, then double-click to start editing its text
    for (sal_uInt16 nClicks : { 1, 2 })
    {
        MouseEvent aEvent(aCenter, nClicks, MouseEventModifiers::SIMPLECLICK, MOUSE_LEFT);
        rEditWin.MouseButtonDown(aEvent);
        rEditWin.MouseButtonUp(aEvent);
        Scheduler::ProcessEventsToIdle();
    }
    CPPUNIT_ASSERT(pWrtShell->GetDrawView()->IsTextEdit());

    // When dragging the bottom right handle, which first ends the text edit:
    const awt::Point aPosition = xShape->getPosition();
    const tools::Rectangle& rBound = pObject->GetCurrentBoundRect();
    const Point aFrom = rEditWin.LogicToPixel(rBound.BottomRight());
    const Point aTo = rEditWin.LogicToPixel(rBound.BottomRight() + Point(1000, 1000));
    rEditWin.MouseButtonDown(MouseEvent(aFrom, 1, MouseEventModifiers::SIMPLECLICK, MOUSE_LEFT));
    rEditWin.MouseMove(MouseEvent(aTo, 0, MouseEventModifiers::SIMPLEMOVE, MOUSE_LEFT));
    rEditWin.MouseMove(MouseEvent(aTo, 0, MouseEventModifiers::SIMPLEMOVE, MOUSE_LEFT));
    rEditWin.MouseButtonUp(MouseEvent(aTo, 1, MouseEventModifiers::SIMPLECLICK, MOUSE_LEFT));
    Scheduler::ProcessEventsToIdle();

    // Then the shape grew where it stands:
    // Without the accompanying fix in place, this test would have failed with:
    // - Expected: 2000
    // - Actual  : 6260
    // i.e. the drag took its start from the click before the one that ended the text edit, so it
    // moved the shape rather than resizing it.
    CPPUNIT_ASSERT_EQUAL(aPosition.X, xShape->getPosition().X);
    CPPUNIT_ASSERT_EQUAL(aPosition.Y, xShape->getPosition().Y);
    CPPUNIT_ASSERT_GREATER(sal_Int32(5000), xShape->getSize().Width);
}

CPPUNIT_TEST_FIXTURE(Test, testClickOnEdgeOfFrameAroundTable)
{
    // Given a table wrapped in a frame, as Insert > Frame does with a selected table, so the table
    // fills the frame:
    createSwDoc();
    SwDoc* pDoc = getSwDoc();
    SwWrtShell* pWrtShell = getSwDocShell()->GetWrtShell();
    dispatchCommand(mxComponent, u".uno:InsertTable"_ustr,
                    { comphelper::makePropertyValue(u"Columns"_ustr, sal_Int16(2)),
                      comphelper::makePropertyValue(u"Rows"_ustr, sal_Int16(3)) });
    dispatchCommand(mxComponent, u".uno:SelectTable"_ustr, {});
    dispatchCommand(mxComponent, u".uno:InsertFrame"_ustr,
                    { comphelper::makePropertyValue(u"AnchorType"_ustr, sal_uInt16(0)) });
    auto& rSpzFormats = *pDoc->GetSpzFrameFormats();
    CPPUNIT_ASSERT_EQUAL(size_t(1), rSpzFormats.size());
    auto pFrameFormat = dynamic_cast<SwFlyFrameFormat*>(rSpzFormats[0]);
    CPPUNIT_ASSERT(pFrameFormat);
    SwFlyFrame* pFlyFrame = pFrameFormat->GetFrame();
    CPPUNIT_ASSERT(pFlyFrame->Lower());
    CPPUNIT_ASSERT(pFlyFrame->Lower()->IsTabFrame());

    // When clicking 3 pixels inside each edge of the frame, where the mouse pointer already says
    // that the frame is there:
    vcl::Window& rEditWin = getSwDocShell()->GetView()->GetEditWin();
    const SwRect& rFly = pFlyFrame->getFrameArea();
    Point aTopLeft = rEditWin.LogicToPixel(rFly.TopLeft());
    Point aBottomRight = rEditWin.LogicToPixel(rFly.BottomRight());
    Point aCenter = rEditWin.LogicToPixel(rFly.Center());
    const std::pair<const char*, Point> aEdges[] = {
        { "top", Point(aCenter.X(), aTopLeft.Y() + 3) },
        { "left", Point(aTopLeft.X() + 3, aCenter.Y()) },
        { "right", Point(aBottomRight.X() - 3, aCenter.Y()) },
        { "bottom", Point(aCenter.X(), aBottomRight.Y() - 3) },
    };
    for (const auto& [pEdge, aPoint] : aEdges)
    {
        pWrtShell->EnterStdMode();
        if (pWrtShell->IsFrameSelected())
            pWrtShell->UnSelectFrame();
        pWrtShell->SttEndDoc(/*bStt=*/true);
        rEditWin.MouseMove(MouseEvent(aPoint, 0, MouseEventModifiers::SIMPLEMOVE));
        MouseEvent aClickEvent(aPoint, 1, MouseEventModifiers::SIMPLECLICK, MOUSE_LEFT);
        rEditWin.MouseButtonDown(aClickEvent);
        rEditWin.MouseButtonUp(aClickEvent);

        // Then make sure that the frame is selected:
        // Without the accompanying fix in place, this test would have failed on each edge, the
        // click put the cursor into the table: ShouldObjectBeSelected() picked with a smaller
        // tolerance than the one that had already turned the pointer into an arrow.
        CPPUNIT_ASSERT_MESSAGE(pEdge, pWrtShell->IsFrameSelected());
    }
}

CPPUNIT_TEST_FIXTURE(Test, testClickBesideInlineImageFollowsPointer)
{
    // Given an image anchored as character between two pieces of text:
    createSwDoc();
    SwDoc* pDoc = getSwDoc();
    SwWrtShell* pWrtShell = getSwDocShell()->GetWrtShell();
    uno::Reference<lang::XMultiServiceFactory> xMSF(mxComponent, uno::UNO_QUERY);
    uno::Reference<text::XTextDocument> xTextDocument(mxComponent, uno::UNO_QUERY);
    uno::Reference<text::XText> xText = xTextDocument->getText();
    xText->setString(u"abcd"_ustr);
    uno::Reference<text::XTextCursor> xCursor = xText->createTextCursor();
    xCursor->gotoStart(/*bExpand=*/false);
    xCursor->goRight(2, /*bExpand=*/false);
    uno::Reference<beans::XPropertySet> xTextGraphic(
        xMSF->createInstance(u"com.sun.star.text.TextGraphicObject"_ustr), uno::UNO_QUERY);
    xTextGraphic->setPropertyValue(u"AnchorType"_ustr,
                                   cpo::uno::Any(text::TextContentAnchorType_AS_CHARACTER));
    xTextGraphic->setPropertyValue(u"Size"_ustr, cpo::uno::Any(awt::Size(5000, 5000)));
    uno::Reference<text::XTextContent> xTextContent(xTextGraphic, uno::UNO_QUERY);
    xText->insertTextContent(xCursor, xTextContent, false);
    pWrtShell->SttEndDoc(/*bStt=*/true);

    // When clicking 3 and 7 pixels right of the image:
    auto& rSpzFormats = *pDoc->GetSpzFrameFormats();
    auto pFrameFormat = dynamic_cast<SwFlyFrameFormat*>(rSpzFormats[0]);
    CPPUNIT_ASSERT(pFrameFormat);
    SwFlyFrame* pFlyFrame = pFrameFormat->GetFrame();
    vcl::Window& rEditWin = getSwDocShell()->GetView()->GetEditWin();
    const SwRect& rFly = pFlyFrame->getFrameArea();
    for (tools::Long nDistance : { 3, 7 })
    {
        pWrtShell->EnterStdMode();
        if (pWrtShell->IsFrameSelected())
            pWrtShell->UnSelectFrame();
        pWrtShell->SttEndDoc(/*bStt=*/true);
        Point aPoint(rEditWin.LogicToPixel(rFly.BottomRight()).X() + nDistance,
                     rEditWin.LogicToPixel(rFly.Center()).Y());
        rEditWin.MouseMove(MouseEvent(aPoint, 0, MouseEventModifiers::SIMPLEMOVE));
        const bool bArrow = rEditWin.GetPointer() == PointerStyle::Arrow;
        MouseEvent aClickEvent(aPoint, 1, MouseEventModifiers::SIMPLECLICK, MOUSE_LEFT);
        rEditWin.MouseButtonDown(aClickEvent);
        rEditWin.MouseButtonUp(aClickEvent);

        // Then make sure that the click selects the image where the pointer is an arrow, and
        // places the text cursor where the pointer is the text cursor:
        // Without the fix in place, this test would have failed at 3 pixels, the click placed the
        // text cursor while the pointer was an arrow.
        OString aMessage = "distance: " + OString::number(nDistance);
        CPPUNIT_ASSERT_EQUAL_MESSAGE(aMessage.getStr(), nDistance == 3, bArrow);
        CPPUNIT_ASSERT_EQUAL_MESSAGE(aMessage.getStr(), bArrow, pWrtShell->IsFrameSelected());
    }
}

CPPUNIT_TEST_FIXTURE(Test, testClickBesideTableRowWithChangeBarFollowsPointer)
{
    // Given a document with a table of one row and two columns, where the second cell has a
    // tracked insertion, so the row has a change bar left of the table:
    createSwDoc();
    SwWrtShell* pWrtShell = getSwDocShell()->GetWrtShell();
    pWrtShell->InsertTable(SwInsertTableOptions(SwInsertTableFlags::DefaultBorder, 0), /*nRows=*/1,
                           /*nCols=*/2);
    pWrtShell->SttEndDoc(/*bStt=*/true);
    pWrtShell->GoNextCell();
    pWrtShell->SetRedlineFlagsAndCheckInsMode(RedlineFlags::On | RedlineFlags::ShowMask);
    pWrtShell->Insert(u"Inserted"_ustr);
    const SwFrame* pCellText = pWrtShell->GetCurrFrame();
    const SwTableFrame* pTable = pCellText->FindTabFrame();
    const SwTwips nTableLeft = pTable->getFrameArea().Left();

    // When clicking 1 to 20 pixels left of the table:
    vcl::Window& rEditWin = getSwDocShell()->GetView()->GetEditWin();
    const Point aTableLeft
        = rEditWin.LogicToPixel(Point(nTableLeft, pCellText->getFrameArea().Center().Y()));
    bool bRowSelected = false;
    bool bChangeSelected = false;
    for (tools::Long nDistance = 1; nDistance <= 20; ++nDistance)
    {
        pWrtShell->EnterStdMode();
        pWrtShell->SttEndDoc(/*bStt=*/true);
        Point aPoint(aTableLeft.X() - nDistance, aTableLeft.Y());
        rEditWin.MouseMove(MouseEvent(aPoint, 0, MouseEventModifiers::SIMPLEMOVE));
        const bool bRowSelectPointer = rEditWin.GetPointer() == PointerStyle::TabSelectE;
        MouseEvent aClickEvent(aPoint, 1, MouseEventModifiers::SIMPLECLICK, MOUSE_LEFT);
        rEditWin.MouseButtonDown(aClickEvent);
        rEditWin.MouseButtonUp(aClickEvent);
        getSwDocShell()->GetView()->GetViewFrame().SetChildWindow(FN_REDLINE_ACCEPT, false);

        // Then make sure that the click selects the row where the pointer is the row selection
        // arrow:
        // Without the fix in place, this test would have failed at a distance of 4 pixels,
        // because the click selected the tracked change while the pointer was the row selection
        // arrow.
        OString aMessage = "distance: " + OString::number(nDistance);
        CPPUNIT_ASSERT_EQUAL_MESSAGE(aMessage.getStr(), bRowSelectPointer,
                                     pWrtShell->IsTableMode());
        bRowSelected |= pWrtShell->IsTableMode();
        bChangeSelected |= pWrtShell->GetSelText() == "Inserted";
    }
    // Both the row and the tracked change can be selected by a click beside the table.
    CPPUNIT_ASSERT(bRowSelected);
    CPPUNIT_ASSERT(bChangeSelected);
}

CPPUNIT_PLUGIN_IMPLEMENT();

/* vim:set shiftwidth=4 softtabstop=4 expandtab: */
