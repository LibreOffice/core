/* -*- Mode: C++; tab-width: 4; indent-tabs-mode: nil; c-basic-offset: 4 -*- */
/*
 * This file is part of the Collabora Office project.
 *
 * This Source Code Form is subject to the terms of the Mozilla Public
 * License, v. 2.0. If a copy of the MPL was not distributed with this
 * file, You can obtain one at http://mozilla.org/MPL/2.0/.
 */

#include <swmodeltestbase.hxx>

#include <com/sun/star/awt/Size.hpp>
#include <com/sun/star/beans/XPropertySet.hpp>
#include <com/sun/star/drawing/XDrawPageSupplier.hpp>
#include <com/sun/star/drawing/XShapeGroup.hpp>
#include <com/sun/star/drawing/XShapeGrouper.hpp>
#include <com/sun/star/drawing/XShapes.hpp>
#include <com/sun/star/drawing/XShape.hpp>
#include <com/sun/star/document/XUndoManager.hpp>
#include <com/sun/star/document/XUndoManagerSupplier.hpp>
#include <com/sun/star/lang/XMultiServiceFactory.hpp>
#include <com/sun/star/text/TextContentAnchorType.hpp>
#include <com/sun/star/text/XTextContent.hpp>
#include <com/sun/star/text/XTextCursor.hpp>
#include <com/sun/star/text/XTextDocument.hpp>
#include <com/sun/star/text/XText.hpp>
#include <com/sun/star/util/XModifiable.hpp>
#include <cpo/uno/Any.hxx>
#include <cpo/uno/Reference.hxx>

#include <array>
#include <initializer_list>
#include <utility>
#include <vector>

#include <comphelper/propertyvalue.hxx>
#include <editeng/opaqitem.hxx>
#include <svx/svdobj.hxx>
#include <svx/svdogrp.hxx>

#include <IDocumentDrawModelAccess.hxx>
#include <IDocumentLayoutAccess.hxx>
#include <contentindex.hxx>
#include <dcontact.hxx>
#include <doc.hxx>
#include <fmtanchr.hxx>
#include <fmtfsize.hxx>
#include <fmtsrnd.hxx>
#include <frmatr.hxx>
#include <fmtwrapinfluenceonobjpos.hxx>
#include <frameformats.hxx>
#include <ndtxt.hxx>
#include <pagefrm.hxx>
#include <rootfrm.hxx>
#include <sortedobjs.hxx>
#include <wrtsh.hxx>

using namespace css;
using namespace ::cpo::uno;
namespace awt = css::awt;
namespace beans = css::beans;
namespace drawing = css::drawing;
namespace document = css::document;
namespace lang = css::lang;
namespace text = css::text;
namespace util = css::util;

namespace
{
/// Covers sw/source/core/layout/sortedobjs.cxx fixes.
class Test : public SwModelTestBase
{
public:
    Test()
        : SwModelTestBase(u"/sw/qa/core/layout/data/"_ustr)
    {
    }

    void insertBodyText(const OUString& rText)
    {
        Reference<text::XTextDocument> xDocument(mxComponent, UNO_QUERY);
        Reference<text::XText> xText = xDocument->getText();
        xText->insertString(xText->getStart(), rText, /*bAbsorb=*/false);
    }

    Reference<beans::XPropertySet>
    insertObject(const OUString& rService, sal_Int32 nOffset,
                 std::initializer_list<std::pair<OUString, Any>> aProperties)
    {
        Reference<lang::XMultiServiceFactory> xFactory(mxComponent, UNO_QUERY);
        Reference<text::XTextDocument> xDocument(mxComponent, UNO_QUERY);
        Reference<text::XText> xText = xDocument->getText();
        Reference<text::XTextCursor> xCursor = xText->createTextCursor();
        xCursor->gotoStart(/*bExpand=*/false);
        if (nOffset)
            CPPUNIT_ASSERT(xCursor->goRight(nOffset, /*bExpand=*/false));
        Reference<beans::XPropertySet> xProps(xFactory->createInstance(rService), UNO_QUERY_THROW);
        if (rService.startsWith("com.sun.star.drawing."))
        {
            Reference<drawing::XShape> xShape(xProps, UNO_QUERY_THROW);
            xShape->setSize(awt::Size(1000, 1000));
        }
        for (const auto& [rName, rValue] : aProperties)
            xProps->setPropertyValue(rName, rValue);
        Reference<text::XTextContent> xContent(xProps, UNO_QUERY_THROW);
        xText->insertTextContent(xCursor, xContent, /*bAbsorb=*/false);
        return xProps;
    }

    Reference<beans::XPropertySet> insertPageRect(SdrLayerID nLayer)
    {
        return insertObject(u"com.sun.star.drawing.RectangleShape"_ustr, 0,
                            { { u"AnchorType"_ustr,
                                Any(text::TextContentAnchorType_AT_PAGE) },
                              { u"LayerID"_ustr, Any(static_cast<sal_Int16>(nLayer)) } });
    }

    SwSortedObjs& getPage1Objs()
    {
        SwRootFrame* pLayout = getSwDoc()->getIDocumentLayoutAccess().GetCurrentLayout();
        auto pPage = dynamic_cast<SwPageFrame*>(pLayout->Lower());
        CPPUNIT_ASSERT(pPage);
        CPPUNIT_ASSERT(pPage->GetSortedObjs());
        return *pPage->GetSortedObjs();
    }

    static size_t findPosition(const SwSortedObjs& rObjs, const SwFrameFormat* pFormat)
    {
        size_t nPosition = 0;
        while (nPosition < rObjs.size() && rObjs[nPosition]->GetFrameFormat() != pFormat)
            ++nPosition;
        CPPUNIT_ASSERT_MESSAGE("format is not in the sorted list", nPosition < rObjs.size());
        return nPosition;
    }
};

CPPUNIT_TEST_FIXTURE(Test, testSortedObjsInsert)
{
    // Given a document with two anchored objects, one is a fly frame in the header and the other is
    // a group shape where one inner shape has an associated fly frame:
    // When importing that document:
    // Then make sure that we don't try to do binary search on an unsorted container that leads to a
    // crash in debug builds:
    createSwDoc("sorted-objs-insert.docx");
}

CPPUNIT_TEST_FIXTURE(Test, testSortedObjsWrapLoop)
{
    // Given a document with shapes in a multi-column section, where the layout keeps moving one
    // shape and so changes its wrap mode to end the loop:
    // When importing that document and closing it:
    // Then make sure that the object lists stay sorted, which failed an assertion in debug builds
    // when the shapes were removed:
    createSwDoc("sorted-objs-wrap-loop.rtf");
}

CPPUNIT_TEST_FIXTURE(Test, testSortedObjsLayoutChangesWrapMode)
{
    // The opaque frame has wrap NONE and a relative height of 100%. Its layout changes the wrap
    // mode to THROUGH without notifying the format clients, so the sorted-object list must be
    // reordered before any later insertion relies on binary search.
    createSwDoc("sorted-objs-layout-wrap-change.fodt");
    calcLayout();

    SwRootFrame* pLayout = getSwDoc()->getIDocumentLayoutAccess().GetCurrentLayout();
    CPPUNIT_ASSERT(pLayout);
    auto pPage = dynamic_cast<SwPageFrame*>(pLayout->Lower());
    CPPUNIT_ASSERT(pPage);
    pPage = dynamic_cast<SwPageFrame*>(pPage->GetNext());
    CPPUNIT_ASSERT(pPage);
    SwSortedObjs* pObjs = pPage->GetSortedObjs();
    CPPUNIT_ASSERT(pObjs);
    CPPUNIT_ASSERT_EQUAL(size_t(3), pObjs->size());

    bool bFoundOpaqueFullHeightFrame = false;
    for (SwAnchoredObject* pObj : *pObjs)
    {
        const SwFrameFormat* pFormat = pObj->GetFrameFormat();
        CPPUNIT_ASSERT(pFormat);
        if (pFormat->GetFrameSize().GetHeightPercent() >= 100)
        {
            CPPUNIT_ASSERT(pFormat->GetOpaque().GetValue());
            CPPUNIT_ASSERT_EQUAL(text::WrapTextMode_THROUGH,
                                 pFormat->GetSurround().GetSurround());
            bFoundOpaqueFullHeightFrame = true;
        }
    }
    CPPUNIT_ASSERT(bFoundOpaqueFullHeightFrame);
    CPPUNIT_ASSERT(pObjs->is_sorted());
}

CPPUNIT_TEST_FIXTURE(Test, testSortedObjsDeleteTextBetweenAtCharObjects)
{
    createSwDoc();
    insertBodyText(u"0123456789"_ustr);
    const std::pair<OUString, Any> aAtChar{
        u"AnchorType"_ustr, Any(text::TextContentAnchorType_AT_CHARACTER) };
    Reference<beans::XPropertySet> xLater
        = insertObject(u"com.sun.star.drawing.RectangleShape"_ustr, 6, { aAtChar });
    Reference<beans::XPropertySet> xEarlier
        = insertObject(u"com.sun.star.drawing.RectangleShape"_ustr, 3, { aAtChar });
    SwFrameFormat* pLaterFormat = FindFrameFormat(SdrObject::getSdrObjectFromXShape(xLater));
    SwFrameFormat* pEarlierFormat = FindFrameFormat(SdrObject::getSdrObjectFromXShape(xEarlier));
    CPPUNIT_ASSERT(pLaterFormat);
    CPPUNIT_ASSERT(pEarlierFormat);
    calcLayout();
    SwSortedObjs& rObjs = getPage1Objs();
    CPPUNIT_ASSERT(findPosition(rObjs, pEarlierFormat) < findPosition(rObjs, pLaterFormat));

    const SwFormatAnchor& rLaterAnchor = pLaterFormat->GetAnchor();
    const SwFormatAnchor& rEarlierAnchor = pEarlierFormat->GetAnchor();
    SwTextNode* pTextNode = rEarlierAnchor.GetAnchorNode()->GetTextNode();
    CPPUNIT_ASSERT(pTextNode);
    SwContentIndex aDeleteStart(pTextNode, rEarlierAnchor.GetAnchorContentOffset());
    const sal_Int32 nDeleteLength
        = rLaterAnchor.GetAnchorContentOffset() - rEarlierAnchor.GetAnchorContentOffset();
    pLaterFormat->LockModify();
    pEarlierFormat->LockModify();
    SwWrtShell* pWrtShell = getSwDocShell()->GetWrtShell();
    pWrtShell->StartAllAction();
    pTextNode->EraseText(aDeleteStart, nDeleteLength);
    CPPUNIT_ASSERT_EQUAL(rLaterAnchor.GetAnchorContentOffset(),
                         rEarlierAnchor.GetAnchorContentOffset());
    pWrtShell->EndAllAction();
    calcLayout();
    pLaterFormat->UnlockModify();
    pEarlierFormat->UnlockModify();

    // The next insert outside layout must detect and repair the changed anchor order.
    insertPageRect(getSwDoc()->getIDocumentDrawModelAccess().GetHeavenId());
    calcLayout();
    SwSortedObjs& rUpdatedObjs = getPage1Objs();
    CPPUNIT_ASSERT(rUpdatedObjs.is_sorted());
    CPPUNIT_ASSERT(findPosition(rUpdatedObjs, pLaterFormat)
                   < findPosition(rUpdatedObjs, pEarlierFormat));
}

CPPUNIT_TEST_FIXTURE(Test, testSortedObjsGroupChildLayerChange)
{
    loadWithParams(u"private:factory/swriter"_ustr,
                   { comphelper::makePropertyValue(u"Hidden"_ustr, true) });
    insertBodyText(u"anchor"_ustr);
    const IDocumentDrawModelAccess& rDrawModel = getSwDoc()->getIDocumentDrawModelAccess();

    auto insertRect = [&](SdrLayerID nLayer) {
        Reference<beans::XPropertySet> xProperties
            = insertObject(u"com.sun.star.drawing.RectangleShape"_ustr, 0,
                           { { u"AnchorType"_ustr, Any(text::TextContentAnchorType_AT_PARAGRAPH) },
                             { u"Surround"_ustr, Any(text::WrapTextMode_PARALLEL) } });
        xProperties->setPropertyValue(u"LayerID"_ustr,
                                      Any(static_cast<sal_Int16>(nLayer)));
        return Reference<drawing::XShape>(xProperties, UNO_QUERY_THROW);
    };
    Reference<lang::XMultiServiceFactory> xFactory(mxComponent, UNO_QUERY_THROW);
    auto createRect = [&](SdrLayerID nLayer) {
        Reference<beans::XPropertySet> xProperties(
            xFactory->createInstance(u"com.sun.star.drawing.RectangleShape"_ustr), UNO_QUERY_THROW);
        Reference<drawing::XShape> xShape(xProperties, UNO_QUERY_THROW);
        xShape->setSize(awt::Size(1000, 1000));
        xProperties->setPropertyValue(
            u"AnchorType"_ustr, Any(text::TextContentAnchorType_AT_PARAGRAPH));
        xProperties->setPropertyValue(u"Surround"_ustr, Any(text::WrapTextMode_PARALLEL));
        xProperties->setPropertyValue(u"LayerID"_ustr,
                                      Any(static_cast<sal_Int16>(nLayer)));
        return xShape;
    };

    insertRect(rDrawModel.GetHeavenId());
    insertRect(rDrawModel.GetHeavenId());
    Reference<drawing::XDrawPageSupplier> xDrawPageSupplier(mxComponent, UNO_QUERY_THROW);
    Reference<drawing::XDrawPage> xDrawPage = xDrawPageSupplier->getDrawPage();
    Reference<drawing::XShapeGrouper> xGrouper(xDrawPage, UNO_QUERY_THROW);
    Reference<drawing::XShapes> xPageShapes(xDrawPage, UNO_QUERY_THROW);
    Reference<drawing::XShapeGroup> xGroup = xGrouper->group(xPageShapes);
    Reference<drawing::XShape> xGroupShape(xGroup, UNO_QUERY_THROW);
    Reference<drawing::XShapes> xGroupChildren(xGroup, UNO_QUERY_THROW);
    SdrObject* pGroupObject = SdrObject::getSdrObjectFromXShape(xGroupShape);
    CPPUNIT_ASSERT(pGroupObject);

    Reference<drawing::XShape> xPeer = insertRect(rDrawModel.GetHeavenId());
    SwFrameFormat* pGroupFormat = FindFrameFormat(pGroupObject);
    SwFrameFormat* pPeerFormat = FindFrameFormat(SdrObject::getSdrObjectFromXShape(xPeer));
    CPPUNIT_ASSERT(pGroupFormat);
    CPPUNIT_ASSERT(pPeerFormat);

    calcLayout();
    SwSortedObjs& rBefore = getPage1Objs();
    CPPUNIT_ASSERT(rBefore.is_sorted());
    CPPUNIT_ASSERT(findPosition(rBefore, pGroupFormat) < findPosition(rBefore, pPeerFormat));

    Reference<drawing::XShape> xNewChild = createRect(rDrawModel.GetHellId());
    xGroupChildren->add(xNewChild);
    CPPUNIT_ASSERT_EQUAL(static_cast<sal_Int16>(rDrawModel.GetHellId()),
                         static_cast<sal_Int16>(pGroupObject->GetLayer()));
    calcLayout();
    CPPUNIT_ASSERT(!getPage1Objs().is_sorted());

    // Inserting another page object must repair the list before the binary-search insertion.
    insertPageRect(rDrawModel.GetHeavenId());
    calcLayout();
    SwSortedObjs& rAfter = getPage1Objs();
    CPPUNIT_ASSERT(rAfter.is_sorted());
    CPPUNIT_ASSERT(findPosition(rAfter, pPeerFormat) < findPosition(rAfter, pGroupFormat));

    // Re-enter a nested layout scope after the group returns to the foreground, then change its
    // effective layer again before another insert in the outer scope.
    xGroupChildren->remove(xNewChild);
    {
        SwSortedObjsFreezeScope aScope;
        SwSortedObjs& rGroupObjs = getPage1Objs();
        SwAnchoredObject* pAnchoredGroup
            = rGroupObjs[findPosition(rGroupObjs, pGroupFormat)];
        rGroupObjs.CheckSortedBeforeInsert(pAnchoredGroup);

        // A child-layer change changes the group's effective layer without going through a
        // Writer format notification. The list must be rechecked inside the same scope.
        auto pGroup = dynamic_cast<SdrObjGroup*>(pGroupObject);
        CPPUNIT_ASSERT(pGroup);
        pGroup->GetSubList()->GetObj(0)->NbcSetLayer(rDrawModel.GetHellId());
        CPPUNIT_ASSERT(!rGroupObjs.is_sorted());
        rGroupObjs.CheckSortedBeforeInsert(pAnchoredGroup);
        CPPUNIT_ASSERT(rGroupObjs.is_sorted());
    }
}

CPPUNIT_TEST_FIXTURE(Test, testSortedObjsGroupUngroupAndAnchorChanges)
{
    loadWithParams(u"private:factory/swriter"_ustr,
                   { comphelper::makePropertyValue(u"Hidden"_ustr, true) });
    insertBodyText(u"anchor"_ustr);
    Reference<lang::XMultiServiceFactory> xFactory(mxComponent, UNO_QUERY_THROW);
    Reference<text::XTextDocument> xDocument(mxComponent, UNO_QUERY_THROW);
    Reference<text::XText> xText = xDocument->getText();
    for (int i = 0; i < 2; ++i)
    {
        Reference<beans::XPropertySet> xProperties(
            xFactory->createInstance(u"com.sun.star.drawing.RectangleShape"_ustr),
            UNO_QUERY_THROW);
        Reference<drawing::XShape> xShape(xProperties, UNO_QUERY_THROW);
        xShape->setSize(awt::Size(1000, 1000));
        xProperties->setPropertyValue(u"AnchorType"_ustr,
                                      Any(text::TextContentAnchorType_AT_PARAGRAPH));
        Reference<text::XTextContent> xContent(xProperties, UNO_QUERY_THROW);
        xText->insertTextContent(xText->getStart(), xContent, /*bAbsorb=*/false);
    }

    Reference<drawing::XDrawPageSupplier> xDrawPageSupplier(mxComponent, UNO_QUERY_THROW);
    Reference<drawing::XDrawPage> xDrawPage = xDrawPageSupplier->getDrawPage();
    Reference<drawing::XShapeGrouper> xGrouper(xDrawPage, UNO_QUERY_THROW);
    Reference<drawing::XShapes> xPageShapes(xDrawPage, UNO_QUERY_THROW);
    Reference<drawing::XShapeGroup> xGroup = xGrouper->group(xPageShapes);
    Reference<beans::XPropertySet> xGroupProperties(xGroup, UNO_QUERY_THROW);

    for (text::TextContentAnchorType eAnchor : { text::TextContentAnchorType_AT_CHARACTER,
                                                  text::TextContentAnchorType_AT_PARAGRAPH })
    {
        xGroupProperties->setPropertyValue(u"AnchorType"_ustr, Any(eAnchor));
        calcLayout();
        CPPUNIT_ASSERT(getPage1Objs().is_sorted());
    }

    xGrouper->ungroup(xGroup);
    calcLayout();
    CPPUNIT_ASSERT(getPage1Objs().is_sorted());
}

CPPUNIT_TEST_FIXTURE(Test, testGroupChildRemovalPreservesOrientationUndoAndModified)
{
    loadWithParams(u"private:factory/swriter"_ustr,
                   { comphelper::makePropertyValue(u"Hidden"_ustr, true) });
    insertBodyText(u"anchor"_ustr);
    Reference<lang::XMultiServiceFactory> xFactory(mxComponent, UNO_QUERY_THROW);
    Reference<text::XTextDocument> xDocument(mxComponent, UNO_QUERY_THROW);
    Reference<text::XText> xText = xDocument->getText();
    const std::array<awt::Point, 3> aPositions{ awt::Point(0, 0), awt::Point(500, 500),
                                                awt::Point(5000, 5000) };
    std::vector<Reference<drawing::XShape>> aShapes;
    for (const awt::Point& rPosition : aPositions)
    {
        Reference<beans::XPropertySet> xProperties(
            xFactory->createInstance(u"com.sun.star.drawing.RectangleShape"_ustr),
            UNO_QUERY_THROW);
        Reference<drawing::XShape> xShape(xProperties, UNO_QUERY_THROW);
        xShape->setSize(awt::Size(1000, 1000));
        xShape->setPosition(rPosition);
        xProperties->setPropertyValue(u"AnchorType"_ustr,
                                      Any(text::TextContentAnchorType_AT_PARAGRAPH));
        Reference<text::XTextContent> xContent(xProperties, UNO_QUERY_THROW);
        xText->insertTextContent(xText->getStart(), xContent, /*bAbsorb=*/false);
        aShapes.push_back(xShape);
    }
    calcLayout();

    Reference<drawing::XDrawPageSupplier> xDrawPageSupplier(mxComponent, UNO_QUERY_THROW);
    Reference<drawing::XDrawPage> xDrawPage = xDrawPageSupplier->getDrawPage();
    Reference<drawing::XShapeGrouper> xGrouper(xDrawPage, UNO_QUERY_THROW);
    Reference<drawing::XShapes> xPageShapes(xDrawPage, UNO_QUERY_THROW);
    Reference<drawing::XShapeGroup> xGroup = xGrouper->group(xPageShapes);
    Reference<drawing::XShapes> xGroupChildren(xGroup, UNO_QUERY_THROW);
    Reference<beans::XPropertySet> xGroupProperties(xGroup, UNO_QUERY_THROW);

    const sal_Int16 nHoriOrient
        = xGroupProperties->getPropertyValue(u"HoriOrient"_ustr).get<sal_Int16>();
    const sal_Int16 nVertOrient
        = xGroupProperties->getPropertyValue(u"VertOrient"_ustr).get<sal_Int16>();
    CPPUNIT_ASSERT_EQUAL(sal_Int16(0), nHoriOrient);
    CPPUNIT_ASSERT_EQUAL(sal_Int16(0), nVertOrient);
    Reference<document::XUndoManagerSupplier> xUndoSupplier(mxComponent, UNO_QUERY_THROW);
    Reference<document::XUndoManager> xUndoManager = xUndoSupplier->getUndoManager();
    xUndoManager->clear();
    Reference<util::XModifiable> xModifiable(mxComponent, UNO_QUERY_THROW);
    xModifiable->setModified(false);

    for (size_t i = 0; i < 2; ++i)
    {
        xGroupChildren->remove(aShapes[i]);
        CPPUNIT_ASSERT_EQUAL(
            nHoriOrient,
            xGroupProperties->getPropertyValue(u"HoriOrient"_ustr).get<sal_Int16>());
        CPPUNIT_ASSERT_EQUAL(
            nVertOrient,
            xGroupProperties->getPropertyValue(u"VertOrient"_ustr).get<sal_Int16>());
        CPPUNIT_ASSERT(!xUndoManager->isUndoPossible());
        CPPUNIT_ASSERT(!xModifiable->isModified());
    }
}
}

/* vim:set shiftwidth=4 softtabstop=4 expandtab: */
