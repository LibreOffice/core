/* -*- Mode: C++; tab-width: 4; indent-tabs-mode: nil; c-basic-offset: 4 -*- */
/*
 * This file is part of the Collabora Office project.
 *
 * This Source Code Form is subject to the terms of the Mozilla Public
 * License, v. 2.0. If a copy of the MPL was not distributed with this
 * file, You can obtain one at http://mozilla.org/MPL/2.0/.
 */

#include "sdmodeltestbase.hxx"

#include <test/unoapi_test.hxx>

#include <boost/property_tree/json_parser.hpp>

#include <com/sun/star/beans/XPropertySet.hpp>
#include <com/sun/star/text/XTextRange.hpp>

#include <comphelper/propertysequence.hxx>
#include <tools/json_writer.hxx>
#include <vcl/scheduler.hxx>
#include <sfx2/dispatch.hxx>
#include <svl/stritem.hxx>
#include <svx/unoapi.hxx>
#include <svx/annotation/Annotation.hxx>
#include <svx/annotation/ObjectAnnotationData.hxx>
#include <svx/svdorect.hxx>
#include <svx/svdview.hxx>
#include <svx/svxids.hrc>

#include <DrawDocShell.hxx>
#include <unomodel.hxx>
#include <sdpage.hxx>
#include <ViewShell.hxx>
#include <DrawViewShell.hxx>

using namespace css;
using namespace ::cpo;

class AnnotationTest : public SdModelTestBase
{
public:
    AnnotationTest()
        : SdModelTestBase(u"/sd/qa/unit/data/"_ustr)
    {
    }
};

CPPUNIT_TEST_FIXTURE(AnnotationTest, testAnnotation)
{
    createSdDrawDoc();

    auto pXImpressDocument = dynamic_cast<SdXImpressDocument*>(mxComponent.get());
    sd::ViewShell* pViewShell = pXImpressDocument->GetDocShell()->GetViewShell();

    SdPage* pPage = pViewShell->GetActualPage();
    CPPUNIT_ASSERT_EQUAL(size_t(0), pPage->GetObjCount());

    {
        rtl::Reference<sdr::annotation::Annotation> xAnnotation = pPage->createAnnotation();
        CPPUNIT_ASSERT_EQUAL(size_t(0), pPage->GetObjCount());

        xAnnotation->setAuthor(u"A"_ustr);
        uno::Reference<text::XText> xText(xAnnotation->getTextRange());
        xText->setString(u"X"_ustr);

        xAnnotation->setPosition(geometry::RealPoint2D(0.0, 0.0));
        xAnnotation->setSize(geometry::RealSize2D(10.0, 10.0));

        pPage->addAnnotation(xAnnotation, -1);

        CPPUNIT_ASSERT_EQUAL(size_t(1), pPage->getAnnotations().size());
        CPPUNIT_ASSERT_EQUAL(size_t(1), pPage->GetObjCount());
    }

    SdrObject* pObject = pPage->GetObj(0);
    CPPUNIT_ASSERT_EQUAL(SdrObjKind::Annotation, pObject->GetObjIdentifier());

    {
        rtl::Reference<sdr::annotation::Annotation> xAnnotation = pPage->createAnnotation();
        CPPUNIT_ASSERT_EQUAL(size_t(1), pPage->GetObjCount());

        xAnnotation->setAuthor(u"B"_ustr);
        uno::Reference<text::XText> xText(xAnnotation->getTextRange());
        xText->setString(u"XXX"_ustr);

        xAnnotation->setPosition(geometry::RealPoint2D(10.0, 10.0));
        xAnnotation->setSize(geometry::RealSize2D(10.0, 10.0));
        sdr::annotation::CreationInfo aInfo;
        aInfo.meType = sdr::annotation::AnnotationType::Square;
        aInfo.maColor = COL_LIGHTRED;
        xAnnotation->setCreationInfo(aInfo);

        pPage->addAnnotation(xAnnotation, -1);

        CPPUNIT_ASSERT_EQUAL(size_t(2), pPage->getAnnotations().size());
        CPPUNIT_ASSERT_EQUAL(size_t(2), pPage->GetObjCount());
    }
}

CPPUNIT_TEST_FIXTURE(AnnotationTest, testAnnotationInsert)
{
    createSdDrawDoc();

    auto pXImpressDocument = dynamic_cast<SdXImpressDocument*>(mxComponent.get());
    sd::ViewShell* pViewShell = pXImpressDocument->GetDocShell()->GetViewShell();

    SdPage* pPage = pViewShell->GetActualPage();
    CPPUNIT_ASSERT_EQUAL(size_t(0), pPage->GetObjCount());

    dispatchCommand(mxComponent, u".uno:InsertAnnotation"_ustr, {});

    CPPUNIT_ASSERT_EQUAL(size_t(1), pPage->GetObjCount());
    CPPUNIT_ASSERT_EQUAL(size_t(1), pPage->getAnnotations().size());
}

CPPUNIT_TEST_FIXTURE(AnnotationTest, testAnnotationInsertOnSelectedShape)
{
    createSdDrawDoc();

    auto pXImpressDocument = dynamic_cast<SdXImpressDocument*>(mxComponent.get());
    sd::ViewShell* pViewShell = pXImpressDocument->GetDocShell()->GetViewShell();
    SdPage* pPage = pViewShell->GetActualPage();

    // A shape away from the top left corner of the page, and selected.
    rtl::Reference<SdrRectObj> pShape = new SdrRectObj(
        pPage->getSdrModelFromSdrPage(), tools::Rectangle(Point(5000, 4000), Size(6000, 3000)));
    pPage->InsertObject(pShape.get());
    SdrView* pView = pViewShell->GetView();
    pView->MarkObj(pShape.get(), pView->GetSdrPageView());

    dispatchCommand(mxComponent, u".uno:InsertAnnotation"_ustr, {});

    // The comment marker sits on the top right corner of the shape. Without a selected shape it
    // would be at the top left corner of the page.
    // The marker is 5 mm wide, and its centre is on the corner.
    const tools::Rectangle aShapeRect = pShape->GetSnapRect();
    const double fExpectedX = (aShapeRect.Right() - 250) / 100.0; // mm
    const double fExpectedY = (aShapeRect.Top() - 250) / 100.0;
    CPPUNIT_ASSERT_EQUAL(size_t(1), pPage->getAnnotations().size());
    geometry::RealPoint2D aPosition = pPage->getAnnotations().at(0)->getPosition();
    CPPUNIT_ASSERT_DOUBLES_EQUAL(fExpectedX, aPosition.X, 1E-4);
    CPPUNIT_ASSERT_DOUBLES_EQUAL(fExpectedY, aPosition.Y, 1E-4);

    // A second comment on the same shape goes below the first one.
    pView->UnmarkAll();
    pView->MarkObj(pShape.get(), pView->GetSdrPageView());
    dispatchCommand(mxComponent, u".uno:InsertAnnotation"_ustr, {});

    CPPUNIT_ASSERT_EQUAL(size_t(2), pPage->getAnnotations().size());
    aPosition = pPage->getAnnotations().at(1)->getPosition();
    CPPUNIT_ASSERT_DOUBLES_EQUAL(fExpectedX, aPosition.X, 1E-4);
    CPPUNIT_ASSERT_DOUBLES_EQUAL(fExpectedY + 5.0, aPosition.Y, 1E-4);
}

CPPUNIT_TEST_FIXTURE(AnnotationTest, testAnnotationOnShapeFollowsShape)
{
    createSdDrawDoc();

    auto pXImpressDocument = dynamic_cast<SdXImpressDocument*>(mxComponent.get());
    sd::ViewShell* pViewShell = pXImpressDocument->GetDocShell()->GetViewShell();
    SdPage* pPage = pViewShell->GetActualPage();

    rtl::Reference<SdrRectObj> pShape = new SdrRectObj(
        pPage->getSdrModelFromSdrPage(), tools::Rectangle(Point(5000, 4000), Size(6000, 3000)));
    pPage->InsertObject(pShape.get());
    SdrView* pView = pViewShell->GetView();
    pView->MarkObj(pShape.get(), pView->GetSdrPageView());

    dispatchCommand(mxComponent, u".uno:InsertAnnotation"_ustr, {});
    CPPUNIT_ASSERT_EQUAL(size_t(1), pPage->getAnnotations().size());
    rtl::Reference<sdr::annotation::Annotation> xAnnotation = pPage->getAnnotations().at(0);
    const geometry::RealPoint2D aStart = xAnnotation->getPosition();

    // Moving the shape moves its comment by the same distance.
    pView->UnmarkAll();
    pView->MarkObj(pShape.get(), pView->GetSdrPageView());
    pView->MoveMarkedObj(Size(2000, 1000));
    geometry::RealPoint2D aPosition = xAnnotation->getPosition();
    CPPUNIT_ASSERT_DOUBLES_EQUAL(aStart.X + 20.0, aPosition.X, 1E-4);
    CPPUNIT_ASSERT_DOUBLES_EQUAL(aStart.Y + 10.0, aPosition.Y, 1E-4);

    // Undoing the move puts the comment back as well.
    dispatchCommand(mxComponent, u".uno:Undo"_ustr, {});
    aPosition = xAnnotation->getPosition();
    CPPUNIT_ASSERT_DOUBLES_EQUAL(aStart.X, aPosition.X, 1E-4);
    CPPUNIT_ASSERT_DOUBLES_EQUAL(aStart.Y, aPosition.Y, 1E-4);

    // Making the shape wider to the right moves the comment with its top right corner.
    pShape->SetSnapRect(tools::Rectangle(Point(5000, 4000), Size(7000, 3000)));
    aPosition = xAnnotation->getPosition();
    CPPUNIT_ASSERT_DOUBLES_EQUAL(aStart.X + 10.0, aPosition.X, 1E-4);
    CPPUNIT_ASSERT_DOUBLES_EQUAL(aStart.Y, aPosition.Y, 1E-4);
}

CPPUNIT_TEST_FIXTURE(AnnotationTest, testAnnotationDeleteAll)
{
    createSdDrawDoc();

    auto pXImpressDocument = dynamic_cast<SdXImpressDocument*>(mxComponent.get());
    sd::ViewShell* pViewShell = pXImpressDocument->GetDocShell()->GetViewShell();

    SdPage* pPage = pViewShell->GetActualPage();
    CPPUNIT_ASSERT_EQUAL(size_t(0), pPage->GetObjCount());

    dispatchCommand(mxComponent, u".uno:InsertAnnotation"_ustr, {});
    dispatchCommand(mxComponent, u".uno:InsertAnnotation"_ustr, {});
    dispatchCommand(mxComponent, u".uno:InsertAnnotation"_ustr, {});

    CPPUNIT_ASSERT_EQUAL(size_t(3), pPage->GetObjCount());

    dispatchCommand(mxComponent, u".uno:DeleteAllAnnotation"_ustr, {});

    CPPUNIT_ASSERT_EQUAL(size_t(0), pPage->GetObjCount());
    CPPUNIT_ASSERT_EQUAL(size_t(0), pPage->getAnnotations().size());

    dispatchCommand(mxComponent, u".uno:Undo"_ustr, {});

    CPPUNIT_ASSERT_EQUAL(size_t(3), pPage->GetObjCount());
    CPPUNIT_ASSERT_EQUAL(size_t(3), pPage->getAnnotations().size());
}

CPPUNIT_TEST_FIXTURE(AnnotationTest, testAnnotationDeleteAllByAuthor)
{
    createSdDrawDoc();

    auto pXImpressDocument = dynamic_cast<SdXImpressDocument*>(mxComponent.get());
    sd::ViewShell* pViewShell = pXImpressDocument->GetDocShell()->GetViewShell();

    SdPage* pPage = pViewShell->GetActualPage();
    CPPUNIT_ASSERT_EQUAL(size_t(0), pPage->GetObjCount());

    dispatchCommand(mxComponent, u".uno:InsertAnnotation"_ustr, {});
    dispatchCommand(mxComponent, u".uno:InsertAnnotation"_ustr, {});
    dispatchCommand(mxComponent, u".uno:InsertAnnotation"_ustr, {});

    CPPUNIT_ASSERT_EQUAL(size_t(3), pPage->GetObjCount());

    pPage->getAnnotations().at(0)->setAuthor(u"A"_ustr);
    pPage->getAnnotations().at(1)->setAuthor(u"A"_ustr);
    pPage->getAnnotations().at(2)->setAuthor(u"A"_ustr);

    // tdf#161899: Without the fix in place, this test would have crashed here
    const SfxStringItem aItem(SID_DELETEALLBYAUTHOR_POSTIT, u"A"_ustr);
    pViewShell->GetDispatcher()->ExecuteList(SID_DELETEALLBYAUTHOR_POSTIT, SfxCallMode::ASYNCHRON,
                                             { &aItem });
    Scheduler::ProcessEventsToIdle();

    CPPUNIT_ASSERT_EQUAL(size_t(0), pPage->GetObjCount());
    CPPUNIT_ASSERT_EQUAL(size_t(0), pPage->getAnnotations().size());

    dispatchCommand(mxComponent, u".uno:Undo"_ustr, {});

    CPPUNIT_ASSERT_EQUAL(size_t(3), pPage->GetObjCount());
    CPPUNIT_ASSERT_EQUAL(size_t(3), pPage->getAnnotations().size());
}

CPPUNIT_TEST_FIXTURE(AnnotationTest, testAnnotationDelete)
{
    createSdDrawDoc();

    auto pXImpressDocument = dynamic_cast<SdXImpressDocument*>(mxComponent.get());
    sd::ViewShell* pViewShell = pXImpressDocument->GetDocShell()->GetViewShell();

    SdPage* pPage = pViewShell->GetActualPage();
    CPPUNIT_ASSERT_EQUAL(size_t(0), pPage->GetObjCount());

    dispatchCommand(mxComponent, u".uno:InsertAnnotation"_ustr, {});
    dispatchCommand(mxComponent, u".uno:InsertAnnotation"_ustr, {});
    dispatchCommand(mxComponent, u".uno:InsertAnnotation"_ustr, {});

    CPPUNIT_ASSERT_EQUAL(size_t(3), pPage->GetObjCount());
    CPPUNIT_ASSERT_EQUAL(size_t(3), pPage->getAnnotations().size());

    sal_uInt64 nAnnot1ID = pPage->getAnnotations().at(0)->GetId();
    sal_uInt64 nAnnot3ID = pPage->getAnnotations().at(2)->GetId();

    auto xAnnotation = pPage->getAnnotations().at(1);

    cpo::uno::Sequence<beans::PropertyValue> aPropertyValues(comphelper::InitPropertySequence({
        { u"Id"_ustr, cpo::uno::Any(OUString::number(xAnnotation->GetId())) },
    }));
    dispatchCommand(mxComponent, u".uno:DeleteAnnotation"_ustr, aPropertyValues);

    CPPUNIT_ASSERT_EQUAL(size_t(2), pPage->GetObjCount());
    CPPUNIT_ASSERT_EQUAL(size_t(2), pPage->getAnnotations().size());

    CPPUNIT_ASSERT_EQUAL(nAnnot1ID, pPage->getAnnotations().at(0)->GetId());
    CPPUNIT_ASSERT_EQUAL(nAnnot3ID, pPage->getAnnotations().at(1)->GetId());
}

CPPUNIT_TEST_FIXTURE(AnnotationTest, testAnnotationInsertUndoRedo)
{
    createSdDrawDoc();

    auto pXImpressDocument = dynamic_cast<SdXImpressDocument*>(mxComponent.get());
    sd::ViewShell* pViewShell = pXImpressDocument->GetDocShell()->GetViewShell();

    SdPage* pPage = pViewShell->GetActualPage();
    CPPUNIT_ASSERT_EQUAL(size_t(0), pPage->GetObjCount());

    dispatchCommand(mxComponent, u".uno:InsertAnnotation"_ustr, {});
    dispatchCommand(mxComponent, u".uno:InsertAnnotation"_ustr, {});

    CPPUNIT_ASSERT_EQUAL(size_t(2), pPage->GetObjCount());
    SdrObject* pObject = pPage->GetObj(0);
    CPPUNIT_ASSERT_EQUAL(SdrObjKind::Annotation, pObject->GetObjIdentifier());

    sal_uInt64 nAnnot1ID = pPage->getAnnotations().at(0)->GetId();
    sal_uInt64 nAnnot2ID = pPage->getAnnotations().at(1)->GetId();

    dispatchCommand(mxComponent, u".uno:Undo"_ustr, {});
    CPPUNIT_ASSERT_EQUAL(size_t(1), pPage->GetObjCount());
    CPPUNIT_ASSERT_EQUAL(size_t(1), pPage->getAnnotations().size());
    CPPUNIT_ASSERT_EQUAL(nAnnot1ID, pPage->getAnnotations().at(0)->GetId());

    dispatchCommand(mxComponent, u".uno:Redo"_ustr, {});
    CPPUNIT_ASSERT_EQUAL(size_t(2), pPage->GetObjCount());
    CPPUNIT_ASSERT_EQUAL(size_t(2), pPage->getAnnotations().size());
    CPPUNIT_ASSERT_EQUAL(nAnnot1ID, pPage->getAnnotations().at(0)->GetId());
    CPPUNIT_ASSERT_EQUAL(nAnnot2ID, pPage->getAnnotations().at(1)->GetId());

    dispatchCommand(mxComponent, u".uno:DeleteAnnotation"_ustr, {});

    CPPUNIT_ASSERT_EQUAL(size_t(1), pPage->GetObjCount());
    CPPUNIT_ASSERT_EQUAL(size_t(1), pPage->getAnnotations().size());
    CPPUNIT_ASSERT_EQUAL(nAnnot1ID, pPage->getAnnotations().at(0)->GetId());

    dispatchCommand(mxComponent, u".uno:Undo"_ustr, {});

    CPPUNIT_ASSERT_EQUAL(size_t(2), pPage->GetObjCount());
    CPPUNIT_ASSERT_EQUAL(size_t(2), pPage->getAnnotations().size());
    CPPUNIT_ASSERT_EQUAL(nAnnot1ID, pPage->getAnnotations().at(0)->GetId());
    CPPUNIT_ASSERT_EQUAL(nAnnot2ID, pPage->getAnnotations().at(1)->GetId());
}

CPPUNIT_TEST_FIXTURE(AnnotationTest, testAnnotationPositionUpdate)
{
    createSdDrawDoc();

    auto pXImpressDocument = dynamic_cast<SdXImpressDocument*>(mxComponent.get());
    sd::ViewShell* pViewShell = pXImpressDocument->GetDocShell()->GetViewShell();

    // Check current page
    SdPage* pPage = pViewShell->GetActualPage();

    // Should have no objects yet
    CPPUNIT_ASSERT_EQUAL(size_t(0), pPage->GetObjCount());

    // Insert new annotation
    cpo::uno::Sequence<beans::PropertyValue> aArgs;
    aArgs = comphelper::InitPropertySequence({
        { u"Text"_ustr, cpo::uno::Any(u"Comment"_ustr) },
    });
    dispatchCommand(mxComponent, u".uno:InsertAnnotation"_ustr, aArgs);

    // 1 object in the page now
    CPPUNIT_ASSERT_EQUAL(size_t(1), pPage->GetObjCount());
    // .. and is an annotation object
    SdrObject* pObject = pPage->GetObj(0);
    CPPUNIT_ASSERT_EQUAL(SdrObjKind::Annotation, pObject->GetObjIdentifier());
    auto& pAnnotationData = pObject->getAnnotationData();
    CPPUNIT_ASSERT(pAnnotationData);

    // Remember the annotation ID
    sal_uInt64 nID = pAnnotationData->mxAnnotation->GetId();

    // Current annotation position
    CPPUNIT_ASSERT_EQUAL(tools::Long(0), pObject->GetLogicRect().Left());
    CPPUNIT_ASSERT_EQUAL(tools::Long(0), pObject->GetLogicRect().Top());

    // Move the object
    pObject->Move({ 200, 200 });

    // Object at a new position
    CPPUNIT_ASSERT_EQUAL(tools::Long(200),
                         pObject->GetLogicRect().Left()); // in 100th of an mm (hmm)
    CPPUNIT_ASSERT_EQUAL(tools::Long(200), pObject->GetLogicRect().Top());

    // Position of the annotation would be the same as the object (2.0 mm equals 200 hmm)
    CPPUNIT_ASSERT_DOUBLES_EQUAL(2.0, pAnnotationData->mxAnnotation->getPosition().X, 1E-4); // mm
    CPPUNIT_ASSERT_DOUBLES_EQUAL(2.0, pAnnotationData->mxAnnotation->getPosition().Y, 1E-4);

    // Change the annotation position
    aArgs = comphelper::InitPropertySequence(
        { { u"Id"_ustr, cpo::uno::Any(OUString::number(nID)) },
          { u"PositionX"_ustr, cpo::uno::Any(sal_Int32(1440)) }, // 1440 twips = 2540 hmm
          { u"PositionY"_ustr, cpo::uno::Any(sal_Int32(14400)) } });

    dispatchCommand(mxComponent, u".uno:EditAnnotation"_ustr, aArgs);

    // Position of the annotation changed again
    CPPUNIT_ASSERT_DOUBLES_EQUAL(25.4, pAnnotationData->mxAnnotation->getPosition().X,
                                 1E-4); // in mm
    CPPUNIT_ASSERT_DOUBLES_EQUAL(254.0, pAnnotationData->mxAnnotation->getPosition().Y, 1E-4);

    // Position of the annotation object changed also to the same value
    CPPUNIT_ASSERT_EQUAL(tools::Long(2540), pObject->GetLogicRect().Left()); // in hmm
    CPPUNIT_ASSERT_EQUAL(tools::Long(25400), pObject->GetLogicRect().Top());
}

CPPUNIT_TEST_FIXTURE(AnnotationTest, testAnnotationDuplicatePage)
{
    // Check the annotation object is properly cloned when duplicating the page.

    createSdDrawDoc();

    auto pXImpressDocument = dynamic_cast<SdXImpressDocument*>(mxComponent.get());
    sd::ViewShell* pViewShell = pXImpressDocument->GetDocShell()->GetViewShell();
    CPPUNIT_ASSERT(pViewShell);
    auto* pDrawViewShell = dynamic_cast<sd::DrawViewShell*>(pViewShell);
    CPPUNIT_ASSERT(pDrawViewShell);

    SdDrawDocument* pDocument = pXImpressDocument->GetDocShell()->GetDoc();
    CPPUNIT_ASSERT(pDocument);

    // 1 Page
    CPPUNIT_ASSERT_EQUAL(sal_uInt16(1), pDocument->GetSdPageCount(PageKind::Standard));

    // No objects yet
    SdrPage* pPage1 = pDrawViewShell->GetActualPage();
    CPPUNIT_ASSERT_EQUAL(size_t(0), pPage1->GetObjCount());

    // Inserted new annotation
    cpo::uno::Sequence<beans::PropertyValue> aArgs;

    aArgs = comphelper::InitPropertySequence({
        { u"Text"_ustr, cpo::uno::Any(u"Comment"_ustr) },
    });
    dispatchCommand(mxComponent, u".uno:InsertAnnotation"_ustr, aArgs);

    // Check state
    {
        // 1 Annotation in the page
        CPPUNIT_ASSERT_EQUAL(size_t(1), pPage1->getAnnotations().size());

        // 1 Object in the page
        CPPUNIT_ASSERT_EQUAL(size_t(1), pPage1->GetObjCount());

        // And the object is an annotation
        SdrObject* pObject = pPage1->GetObj(0);
        CPPUNIT_ASSERT_EQUAL(SdrObjKind::Annotation, pObject->GetObjIdentifier());
        CPPUNIT_ASSERT(pObject->isAnnotationObject());
        auto& rAnnotationData = pObject->getAnnotationData();

        // Get the annotation from the page 1
        auto xAnnotation = pPage1->getAnnotations().at(0);

        // Annotation in the object is the same as the one in the page
        CPPUNIT_ASSERT_EQUAL(xAnnotation.get(), rAnnotationData->mxAnnotation.get());

        // Check text of the annotation
        CPPUNIT_ASSERT_EQUAL(u"Comment"_ustr, xAnnotation->GetText());
    }

    // The moment the comment was written has to travel with the copy as well.
    const util::DateTime aDateTimeUTC(0, 3, 2, 1, 15, 6, 2026, true);
    pPage1->getAnnotations().at(0)->setDateTimeUTC(aDateTimeUTC);

    // Let's duplicate the page
    dispatchCommand(mxComponent, u".uno:DuplicatePage"_ustr, {});

    // 2 Pages
    CPPUNIT_ASSERT_EQUAL(sal_uInt16(2), pDocument->GetSdPageCount(PageKind::Standard));

    // Let's switch to the 2nd page
    CPPUNIT_ASSERT_EQUAL(true, pDrawViewShell->SwitchPage(1));

    // Check state
    {
        // Get the current page
        SdrPage* pPage2 = pDrawViewShell->GetActualPage();

        // Should not be the same page as previous page
        CPPUNIT_ASSERT(pPage2 != pPage1);

        // 1 Annotation in the page
        CPPUNIT_ASSERT_EQUAL(size_t(1), pPage2->getAnnotations().size());

        // 1 Object in the page
        CPPUNIT_ASSERT_EQUAL(size_t(1), pPage2->GetObjCount());

        // And the object is an annotation
        SdrObject* pObject = pPage2->GetObj(0);
        CPPUNIT_ASSERT_EQUAL(SdrObjKind::Annotation, pObject->GetObjIdentifier());
        CPPUNIT_ASSERT(pObject->isAnnotationObject());
        auto& rAnnotationData = pObject->getAnnotationData();

        // Get the annotation from the page 2
        auto xAnnotation = pPage2->getAnnotations().at(0);

        // Annotation in the object is the same as the one in the page
        CPPUNIT_ASSERT_EQUAL(xAnnotation.get(), rAnnotationData->mxAnnotation.get());

        // Check text of the annotation
        CPPUNIT_ASSERT_EQUAL(u"Comment"_ustr, xAnnotation->GetText());

        // The copy carries the same moment as the original
        CPPUNIT_ASSERT_EQUAL(aDateTimeUTC.Year, xAnnotation->getDateTimeUTC().Year);
        CPPUNIT_ASSERT_EQUAL(aDateTimeUTC.Hours, xAnnotation->getDateTimeUTC().Hours);
        CPPUNIT_ASSERT_EQUAL(aDateTimeUTC.Minutes, xAnnotation->getDateTimeUTC().Minutes);

        // Annotation in page 1 is not the same instance as annotation in page 2
        // We verify the annotation was copied
        CPPUNIT_ASSERT(pPage1->getAnnotations().at(0).get()
                       != pPage2->getAnnotations().at(0).get());
    }
}

CPPUNIT_TEST_FIXTURE(AnnotationTest, testAnnotationDuplicatePageAndUndo)
{
    // Insert annotation, duplicate, undo

    createSdDrawDoc();

    auto pXImpressDocument = dynamic_cast<SdXImpressDocument*>(mxComponent.get());
    sd::ViewShell* pViewShell = pXImpressDocument->GetDocShell()->GetViewShell();
    CPPUNIT_ASSERT(pViewShell);
    auto* pDrawViewShell = dynamic_cast<sd::DrawViewShell*>(pViewShell);
    CPPUNIT_ASSERT(pDrawViewShell);

    SdDrawDocument* pDocument = pXImpressDocument->GetDocShell()->GetDoc();
    CPPUNIT_ASSERT(pDocument);

    // Inserted new annotation
    cpo::uno::Sequence<beans::PropertyValue> aArgs;

    aArgs = comphelper::InitPropertySequence({
        { u"Text"_ustr, cpo::uno::Any(u"Comment"_ustr) },
    });

    dispatchCommand(mxComponent, u".uno:InsertAnnotation"_ustr, aArgs);

    // Duplicate
    dispatchCommand(mxComponent, u".uno:DuplicatePage"_ustr, {});

    // Undo
    dispatchCommand(mxComponent, u".uno:Undo"_ustr, {});
}

CPPUNIT_TEST_FIXTURE(AnnotationTest, testAnnotationTextUpdate)
{
    createSdDrawDoc();

    auto pXImpressDocument = dynamic_cast<SdXImpressDocument*>(mxComponent.get());
    sd::ViewShell* pViewShell = pXImpressDocument->GetDocShell()->GetViewShell();

    // Check current page
    SdPage* pPage = pViewShell->GetActualPage();

    // Should have no objects yet
    CPPUNIT_ASSERT_EQUAL(size_t(0), pPage->GetObjCount());

    // Should have no annotations yet
    CPPUNIT_ASSERT_EQUAL(size_t(0), pPage->getAnnotations().size());

    // New free text annotation
    rtl::Reference<sdr::annotation::Annotation> xAnnotation = pPage->createAnnotation();
    xAnnotation->setAuthor(u"B"_ustr);

    uno::Reference<text::XText> xText(xAnnotation->getTextRange());
    xText->setString(u"XXX"_ustr);

    xAnnotation->setPosition(geometry::RealPoint2D(1000.0, 1000.0));
    xAnnotation->setSize(geometry::RealSize2D(5000.0, 2000.0));

    sdr::annotation::CreationInfo aInfo;
    aInfo.meType = sdr::annotation::AnnotationType::FreeText;
    xAnnotation->setCreationInfo(aInfo);

    pPage->addAnnotation(xAnnotation, -1);

    CPPUNIT_ASSERT_EQUAL(size_t(1), pPage->getAnnotations().size());
    CPPUNIT_ASSERT_EQUAL(size_t(1), pPage->GetObjCount());

    SdrObject* pObject = pPage->GetObj(0);
    CPPUNIT_ASSERT_EQUAL(SdrObjKind::Text, pObject->GetObjIdentifier());

    SdrTextObj* pTextObject = static_cast<SdrTextObj*>(pObject);

    {
        OUString sText = pTextObject->GetOutlinerParaObject()->GetTextObject().GetText(0);
        CPPUNIT_ASSERT_EQUAL(u"XXX"_ustr, sText);

        CPPUNIT_ASSERT_EQUAL(u"XXX"_ustr, xAnnotation->GetText());
    }

    SdrView* pView = pViewShell->GetView();
    pView->SdrBeginTextEdit(pTextObject);
    CPPUNIT_ASSERT_EQUAL(true, pView->IsTextEdit());

    auto* pOutlinerView = pView->GetTextEditOutlinerView();
    CPPUNIT_ASSERT(pOutlinerView);
    auto& rEditView = pOutlinerView->GetEditView();
    rEditView.SetSelection(ESelection::All());
    rEditView.InsertText(u"ABC"_ustr);

    pView->SdrEndTextEdit();
    CPPUNIT_ASSERT_EQUAL(false, pView->IsTextEdit());

    {
        OUString sText = pTextObject->GetOutlinerParaObject()->GetTextObject().GetText(0);
        CPPUNIT_ASSERT_EQUAL(u"ABC"_ustr, sText);

        CPPUNIT_ASSERT_EQUAL(u"ABC"_ustr, pPage->getAnnotations().at(0)->GetText());
    }
}

CPPUNIT_TEST_FIXTURE(AnnotationTest, testAnnotationThreadedFields)
{
    // Threaded-comment fields (threaded/resolved/parentId) are carried by the
    // annotation model, survive toData/fromData and clone, and surface in the
    // Kit JSON so the Online client can show the resolve UI.
    createSdDrawDoc();

    auto pXImpressDocument = dynamic_cast<SdXImpressDocument*>(mxComponent.get());
    CPPUNIT_ASSERT(pXImpressDocument);
    sd::ViewShell* pViewShell = pXImpressDocument->GetDocShell()->GetViewShell();
    SdPage* pPage = pViewShell->GetActualPage();

    // A classic (non-threaded) annotation.
    rtl::Reference<sdr::annotation::Annotation> xFlat = pPage->createAnnotation();
    xFlat->setAuthor(u"Flat"_ustr);
    xFlat->setPosition(geometry::RealPoint2D(0.0, 0.0));
    xFlat->setSize(geometry::RealSize2D(10.0, 10.0));
    xFlat->getTextRange()->setString(u"flat"_ustr);
    pPage->addAnnotation(xFlat, -1);

    CPPUNIT_ASSERT(!xFlat->IsThreaded());
    CPPUNIT_ASSERT(!xFlat->IsResolved());
    CPPUNIT_ASSERT_EQUAL(sal_uInt64(0), xFlat->GetParentId());

    // A threaded root annotation, resolved.
    rtl::Reference<sdr::annotation::Annotation> xRoot = pPage->createAnnotation();
    xRoot->setAuthor(u"Root"_ustr);
    xRoot->setPosition(geometry::RealPoint2D(20.0, 0.0));
    xRoot->setSize(geometry::RealSize2D(10.0, 10.0));
    xRoot->getTextRange()->setString(u"root"_ustr);
    xRoot->SetThreaded(true);
    xRoot->SetResolved(true);
    pPage->addAnnotation(xRoot, -1);

    CPPUNIT_ASSERT(xRoot->IsThreaded());
    CPPUNIT_ASSERT(xRoot->IsResolved());
    CPPUNIT_ASSERT_EQUAL(sal_uInt64(0), xRoot->GetParentId());

    // A threaded reply referencing the root.
    rtl::Reference<sdr::annotation::Annotation> xReply = pPage->createAnnotation();
    xReply->setAuthor(u"Reply"_ustr);
    xReply->setPosition(geometry::RealPoint2D(40.0, 0.0));
    xReply->setSize(geometry::RealSize2D(10.0, 10.0));
    xReply->getTextRange()->setString(u"reply"_ustr);
    xReply->SetThreaded(true);
    xReply->SetParentId(xRoot->GetId());
    pPage->addAnnotation(xReply, -1);

    CPPUNIT_ASSERT(xReply->IsThreaded());
    CPPUNIT_ASSERT(!xReply->IsResolved());
    CPPUNIT_ASSERT_EQUAL(xRoot->GetId(), xReply->GetParentId());

    // toData / fromData round-trip carries the three new fields.
    sdr::annotation::AnnotationData aSaved;
    xReply->toData(aSaved);
    CPPUNIT_ASSERT(aSaved.m_Threaded);
    CPPUNIT_ASSERT(!aSaved.m_Resolved);
    CPPUNIT_ASSERT_EQUAL(xRoot->GetId(), aSaved.m_ParentId);

    // Flip the live annotation, then restore via fromData.
    xReply->SetThreaded(false);
    xReply->SetResolved(true);
    xReply->SetParentId(0);
    xReply->fromData(aSaved);
    CPPUNIT_ASSERT(xReply->IsThreaded());
    CPPUNIT_ASSERT(!xReply->IsResolved());
    CPPUNIT_ASSERT_EQUAL(xRoot->GetId(), xReply->GetParentId());

    // clone() propagates the fields.
    rtl::Reference<sdr::annotation::Annotation> xClone = xRoot->clone(pPage);
    CPPUNIT_ASSERT(xClone->IsThreaded());
    CPPUNIT_ASSERT(xClone->IsResolved());
    CPPUNIT_ASSERT_EQUAL(sal_uInt64(0), xClone->GetParentId());

    // Per-annotation ToJSON emits the new keys only when threaded.
    auto parseJson = [](std::string_view aText) {
        std::stringstream aStream{ std::string(aText) };
        boost::property_tree::ptree aTree;
        boost::property_tree::read_json(aStream, aTree);
        return aTree;
    };

    {
        auto aTree = parseJson(xFlat->ToJSON(sdr::annotation::CommentNotificationType::Modify));
        const auto& rComment = aTree.get_child("comment");
        CPPUNIT_ASSERT(!rComment.get_child_optional("threaded"));
        CPPUNIT_ASSERT(!rComment.get_child_optional("resolved"));
        CPPUNIT_ASSERT(!rComment.get_child_optional("parentId"));
    }
    {
        auto aTree = parseJson(xRoot->ToJSON(sdr::annotation::CommentNotificationType::Modify));
        const auto& rComment = aTree.get_child("comment");
        CPPUNIT_ASSERT_EQUAL(std::string("true"), rComment.get<std::string>("threaded"));
        CPPUNIT_ASSERT_EQUAL(std::string("true"), rComment.get<std::string>("resolved"));
        CPPUNIT_ASSERT_EQUAL(sal_uInt64(0), rComment.get<sal_uInt64>("parentId"));
    }
    {
        auto aTree = parseJson(xReply->ToJSON(sdr::annotation::CommentNotificationType::Modify));
        const auto& rComment = aTree.get_child("comment");
        CPPUNIT_ASSERT_EQUAL(std::string("true"), rComment.get<std::string>("threaded"));
        CPPUNIT_ASSERT_EQUAL(std::string("false"), rComment.get<std::string>("resolved"));
        CPPUNIT_ASSERT_EQUAL(xRoot->GetId(), rComment.get<sal_uInt64>("parentId"));
    }

    // Doc-level getPostIts dump: flat annotation has no threaded keys; root and
    // reply carry the expected values.
    tools::JsonWriter aWriter;
    pXImpressDocument->getPostIts(aWriter);
    auto aDocTree = parseJson(aWriter.finishAndGetAsOString());

    int nVerified = 0;
    for (const auto& rEntry : aDocTree.get_child("comments"))
    {
        const auto& rComment = rEntry.second;
        const sal_uInt64 nId = rComment.get<sal_uInt64>("id");
        if (nId == xFlat->GetId())
        {
            CPPUNIT_ASSERT(!rComment.get_child_optional("threaded"));
            CPPUNIT_ASSERT(!rComment.get_child_optional("resolved"));
            CPPUNIT_ASSERT(!rComment.get_child_optional("parentId"));
            ++nVerified;
        }
        else if (nId == xRoot->GetId())
        {
            CPPUNIT_ASSERT_EQUAL(std::string("true"), rComment.get<std::string>("threaded"));
            CPPUNIT_ASSERT_EQUAL(std::string("true"), rComment.get<std::string>("resolved"));
            CPPUNIT_ASSERT_EQUAL(sal_uInt64(0), rComment.get<sal_uInt64>("parentId"));
            ++nVerified;
        }
        else if (nId == xReply->GetId())
        {
            CPPUNIT_ASSERT_EQUAL(std::string("true"), rComment.get<std::string>("threaded"));
            CPPUNIT_ASSERT_EQUAL(std::string("false"), rComment.get<std::string>("resolved"));
            CPPUNIT_ASSERT_EQUAL(xRoot->GetId(), rComment.get<sal_uInt64>("parentId"));
            ++nVerified;
        }
    }
    CPPUNIT_ASSERT_EQUAL(3, nVerified);
}

CPPUNIT_TEST_FIXTURE(AnnotationTest, testModernCommentImport)
{
    // A presentation whose comments are held in the newer comment part keeps them on load, as
    // one thread with the replies hanging off its root.
    createSdImpressDoc("pptx/modern-comments.pptx");

    auto pXImpressDocument = dynamic_cast<SdXImpressDocument*>(mxComponent.get());
    CPPUNIT_ASSERT(pXImpressDocument);
    SdPage* pPage = pXImpressDocument->GetDoc()->GetSdPage(0, PageKind::Standard);
    CPPUNIT_ASSERT(pPage);

    // Without the accompanying fix in place, this test would have failed with an expected 3 but
    // an actual 0: the part was not read at all, so every comment was dropped on load.
    auto const& rAnnotations = pPage->getAnnotations();
    CPPUNIT_ASSERT_EQUAL(size_t(3), rAnnotations.size());

    // The author comes from the separate author list the entries refer to by id.
    for (auto const& xAnnotation : rAnnotations)
    {
        CPPUNIT_ASSERT_EQUAL(u"Comment Author"_ustr, xAnnotation->getAuthor());
        CPPUNIT_ASSERT_EQUAL(u"CA"_ustr, xAnnotation->getInitials());
        CPPUNIT_ASSERT(xAnnotation->IsThreaded());
    }

    // The thread root comes first, then its two replies in the order the file lists them.
    CPPUNIT_ASSERT_EQUAL(u"Make this colorful"_ustr, rAnnotations[0]->GetText());
    CPPUNIT_ASSERT_EQUAL(u"Nice and big"_ustr, rAnnotations[1]->GetText());
    CPPUNIT_ASSERT_EQUAL(u"Faster"_ustr, rAnnotations[2]->GetText());

    CPPUNIT_ASSERT_EQUAL(sal_uInt64(0), rAnnotations[0]->GetParentId());
    CPPUNIT_ASSERT_EQUAL(rAnnotations[0]->GetId(), rAnnotations[1]->GetParentId());
    CPPUNIT_ASSERT_EQUAL(rAnnotations[0]->GetId(), rAnnotations[2]->GetParentId());

    // The created value is a moment in UTC, so it is recorded as one and not only as a wall
    // clock. Without that a reader in another zone is shown the author's clock as their own.
    for (auto const& xAnnotation : rAnnotations)
        CPPUNIT_ASSERT_EQUAL(xAnnotation->getDateTime().Year, xAnnotation->getDateTimeUTC().Year);
    CPPUNIT_ASSERT_EQUAL(sal_uInt16(22), rAnnotations[0]->getDateTimeUTC().Minutes);

    // The time each entry carries is kept as the file has it.
    util::DateTime aDateTime = rAnnotations[0]->getDateTime();
    CPPUNIT_ASSERT_EQUAL(sal_Int16(2026), aDateTime.Year);
    CPPUNIT_ASSERT_EQUAL(sal_uInt16(8), aDateTime.Month);
    CPPUNIT_ASSERT_EQUAL(sal_uInt16(21), aDateTime.Day);
    CPPUNIT_ASSERT_EQUAL(sal_uInt16(16), aDateTime.Hours);
    CPPUNIT_ASSERT_EQUAL(sal_uInt16(22), aDateTime.Minutes);
    CPPUNIT_ASSERT_EQUAL(sal_uInt16(22), aDateTime.Seconds);
}

CPPUNIT_TEST_FIXTURE(AnnotationTest, testAnnotationDateUtcOdfRoundtrip)
{
    // An annotation records the moment it was written beside the author's wall clock, and that
    // moment survives a save and reload.
    createSdImpressDoc();
    dispatchCommand(mxComponent, u".uno:InsertAnnotation"_ustr, {});

    auto pXImpressDocument = dynamic_cast<SdXImpressDocument*>(mxComponent.get());
    CPPUNIT_ASSERT(pXImpressDocument);
    SdPage* pPage = pXImpressDocument->GetDoc()->GetSdPage(0, PageKind::Standard);
    CPPUNIT_ASSERT_EQUAL(size_t(1), pPage->getAnnotations().size());

    // Inserting an annotation records a moment, so the year is a real one rather than the zero
    // that stands for "nothing recorded".
    CPPUNIT_ASSERT(pPage->getAnnotations()[0]->getDateTimeUTC().Year != 0);

    // A known moment, so what lands in the file can be compared against it.
    util::DateTime aDateTimeUTC(0, 3, 2, 1, 15, 6, 2026, true);
    pPage->getAnnotations()[0]->setDateTimeUTC(aDateTimeUTC);

    // Saving a presentation that has an annotation does not pass export validation, because the
    // element is written in the officeooo namespace rather than the office one. That predates
    // this and is why nothing here round-trips a presentation with a comment.
    skipValidation();
    saveAndReload(TestFilter::ODP);
    auto pReloaded = dynamic_cast<SdXImpressDocument*>(mxComponent.get());
    CPPUNIT_ASSERT(pReloaded);
    SdPage* pReloadedPage = pReloaded->GetDoc()->GetSdPage(0, PageKind::Standard);
    CPPUNIT_ASSERT_EQUAL(size_t(1), pReloadedPage->getAnnotations().size());

    // Without the accompanying fix in place, this test would have failed: ODF kept the wall
    // clock alone, so the zone it was read in was lost.
    util::DateTime aReloaded = pReloadedPage->getAnnotations()[0]->getDateTimeUTC();
    CPPUNIT_ASSERT_EQUAL(sal_Int16(2026), aReloaded.Year);
    CPPUNIT_ASSERT_EQUAL(sal_uInt16(6), aReloaded.Month);
    CPPUNIT_ASSERT_EQUAL(sal_uInt16(15), aReloaded.Day);
    CPPUNIT_ASSERT_EQUAL(sal_uInt16(1), aReloaded.Hours);
    CPPUNIT_ASSERT_EQUAL(sal_uInt16(2), aReloaded.Minutes);
    CPPUNIT_ASSERT_EQUAL(sal_uInt16(3), aReloaded.Seconds);
}

CPPUNIT_TEST_FIXTURE(AnnotationTest, testAnnotationDateUtcPptxRoundtrip)
{
    // A comment written in one timezone and read in another has to show the moment it was
    // written. Only the wall clock survives a PPTX round trip today, and a wall clock with no
    // zone read by someone elsewhere is their own clock, so the time shown is wrong by the
    // difference between the two zones.
    createSdImpressDoc();
    dispatchCommand(mxComponent, u".uno:InsertAnnotation"_ustr, {});

    auto pXImpressDocument = dynamic_cast<SdXImpressDocument*>(mxComponent.get());
    CPPUNIT_ASSERT(pXImpressDocument);
    SdPage* pPage = pXImpressDocument->GetDoc()->GetSdPage(0, PageKind::Standard);
    CPPUNIT_ASSERT_EQUAL(size_t(1), pPage->getAnnotations().size());

    // What an author in Europe/Copenhagen leaves behind on a August afternoon: the clock they
    // read, and the moment it stood for, two hours behind it.
    pPage->getAnnotations()[0]->setDateTime(util::DateTime(0, 0, 30, 14, 20, 8, 2026, false));
    pPage->getAnnotations()[0]->setDateTimeUTC(util::DateTime(0, 0, 30, 12, 20, 8, 2026, true));

    saveAndReload(TestFilter::PPTX);

    auto pReloaded = dynamic_cast<SdXImpressDocument*>(mxComponent.get());
    CPPUNIT_ASSERT(pReloaded);
    SdPage* pReloadedPage = pReloaded->GetDoc()->GetSdPage(0, PageKind::Standard);
    CPPUNIT_ASSERT_EQUAL(size_t(1), pReloadedPage->getAnnotations().size());
    auto const& xReloaded = pReloadedPage->getAnnotations()[0];

    // Without the accompanying fix in place, this test would have failed with an expected 2026
    // and an actual 0: only the older comment part was written, which has nowhere to put a
    // moment, so a reader in Asia/Kolkata was shown 14:30 on their own clock for a comment
    // written at 18:00 theirs.
    util::DateTime aDateTimeUTC = xReloaded->getDateTimeUTC();
    CPPUNIT_ASSERT_EQUAL(sal_Int16(2026), aDateTimeUTC.Year);
    CPPUNIT_ASSERT_EQUAL(sal_uInt16(12), aDateTimeUTC.Hours);
    CPPUNIT_ASSERT_EQUAL(sal_uInt16(30), aDateTimeUTC.Minutes);

    // The author's own clock does not come back, and cannot: the part that carries the moment
    // holds one time per comment and that time is the moment. Every reader is shown the right
    // time on their own clock from it, so nothing is lost that a reader sees.
    CPPUNIT_ASSERT_EQUAL(sal_uInt16(12), xReloaded->getDateTime().Hours);
}

CPPUNIT_TEST_FIXTURE(AnnotationTest, testCommentPositionPptxRoundtrip)
{
    // A comment stays where it was placed on the slide through a PPTX round trip.
    createSdImpressDoc();
    dispatchCommand(mxComponent, u".uno:InsertAnnotation"_ustr, {});

    auto pXImpressDocument = dynamic_cast<SdXImpressDocument*>(mxComponent.get());
    CPPUNIT_ASSERT(pXImpressDocument);
    SdPage* pPage = pXImpressDocument->GetDoc()->GetSdPage(0, PageKind::Standard);
    CPPUNIT_ASSERT_EQUAL(size_t(1), pPage->getAnnotations().size());
    pPage->getAnnotations()[0]->setPosition(geometry::RealPoint2D(50.0, 75.5));

    saveAndReload(TestFilter::PPTX);

    auto pReloaded = dynamic_cast<SdXImpressDocument*>(mxComponent.get());
    CPPUNIT_ASSERT(pReloaded);
    SdPage* pReloadedPage = pReloaded->GetDoc()->GetSdPage(0, PageKind::Standard);
    CPPUNIT_ASSERT_EQUAL(size_t(1), pReloadedPage->getAnnotations().size());

    // Without the accompanying fix in place, this test would have failed with an expected 50 and
    // an actual 0: the newer comment part had no position, and on load it is read in place of
    // the older part, which had one.
    geometry::RealPoint2D aPosition = pReloadedPage->getAnnotations()[0]->getPosition();
    CPPUNIT_ASSERT_DOUBLES_EQUAL(50.0, aPosition.X, 0.01);
    CPPUNIT_ASSERT_DOUBLES_EQUAL(75.5, aPosition.Y, 0.01);
}

CPPUNIT_TEST_FIXTURE(AnnotationTest, testOlderCommentPartPptxRoundtrip)
{
    // A presentation that had its comments in the older comment part only keeps them there. Once
    // a thread is resolved, which only the newer part can hold, all comments go into that one.
    createSdImpressDoc("pptx/pres-with-notes.pptx");
    save(TestFilter::PPTX);

    // Without the accompanying fix in place, this test would have failed with an expected 1 and
    // an actual 0: the comments always went into the newer part.
    xmlDocUniquePtr pRelations = parseExport(u"ppt/slides/_rels/slide1.xml.rels"_ustr);
    assertXPath(pRelations,
                "/rels:Relationships/rels:Relationship[@Target='../comments/comment1.xml']", 1);
    assertXPath(pRelations,
                "/rels:Relationships/rels:Relationship[@Target='../comments/modernComment_1.xml']",
                0);
    xmlDocUniquePtr pPresentationRelations = parseExport(u"ppt/_rels/presentation.xml.rels"_ustr);
    assertXPath(pPresentationRelations,
                "/rels:Relationships/rels:Relationship[@Target='commentAuthors.xml']", 1);
    assertXPath(pPresentationRelations,
                "/rels:Relationships/rels:Relationship[@Target='authors.xml']", 0);

    auto pXImpressDocument = dynamic_cast<SdXImpressDocument*>(mxComponent.get());
    CPPUNIT_ASSERT(pXImpressDocument);
    SdPage* pPage = pXImpressDocument->GetDoc()->GetSdPage(0, PageKind::Standard);
    CPPUNIT_ASSERT(!pPage->getAnnotations().empty());
    pPage->getAnnotations()[0]->SetThreaded(true);
    pPage->getAnnotations()[0]->SetResolved(true);
    save(TestFilter::PPTX);

    pRelations = parseExport(u"ppt/slides/_rels/slide1.xml.rels"_ustr);
    assertXPath(pRelations,
                "/rels:Relationships/rels:Relationship[@Target='../comments/comment1.xml']", 0);
    assertXPath(pRelations,
                "/rels:Relationships/rels:Relationship[@Target='../comments/modernComment_1.xml']",
                1);
    xmlDocUniquePtr pComments = parseExport(u"ppt/comments/modernComment_1.xml"_ustr);
    assertXPath(pComments, "/p188:cmLst/p188:cm[1]", "status", u"resolved");
}

CPPUNIT_TEST_FIXTURE(AnnotationTest, testCommentResolvedPptxRoundtrip)
{
    // A resolved comment stays resolved through a PPTX round trip, and an open one stays open.
    createSdImpressDoc();
    for (const auto& rText : { u"Done"_ustr, u"Open"_ustr })
    {
        dispatchCommand(mxComponent, u".uno:InsertAnnotation"_ustr,
                        comphelper::InitPropertySequence({ { u"Text"_ustr, cpo::uno::Any(rText) } }));
    }

    auto pXImpressDocument = dynamic_cast<SdXImpressDocument*>(mxComponent.get());
    CPPUNIT_ASSERT(pXImpressDocument);
    SdPage* pPage = pXImpressDocument->GetDoc()->GetSdPage(0, PageKind::Standard);
    CPPUNIT_ASSERT_EQUAL(size_t(2), pPage->getAnnotations().size());
    pPage->getAnnotations()[0]->SetThreaded(true);
    pPage->getAnnotations()[0]->SetResolved(true);

    saveAndReload(TestFilter::PPTX);

    xmlDocUniquePtr pXml = parseExport(u"ppt/comments/modernComment_1.xml"_ustr);
    assertXPath(pXml, "/p188:cmLst/p188:cm[1]", "status", u"resolved");
    assertXPathNoAttribute(pXml, "/p188:cmLst/p188:cm[2]", "status");

    auto pReloaded = dynamic_cast<SdXImpressDocument*>(mxComponent.get());
    CPPUNIT_ASSERT(pReloaded);
    SdPage* pReloadedPage = pReloaded->GetDoc()->GetSdPage(0, PageKind::Standard);
    auto const& rAnnotations = pReloadedPage->getAnnotations();
    CPPUNIT_ASSERT_EQUAL(size_t(2), rAnnotations.size());

    // Without the accompanying fix in place, this test would have failed: the status was neither
    // written nor read, so every comment came back open.
    CPPUNIT_ASSERT_EQUAL(u"Done"_ustr, rAnnotations[0]->GetText());
    CPPUNIT_ASSERT(rAnnotations[0]->IsResolved());
    CPPUNIT_ASSERT_EQUAL(u"Open"_ustr, rAnnotations[1]->GetText());
    CPPUNIT_ASSERT(!rAnnotations[1]->IsResolved());
}

CPPUNIT_TEST_FIXTURE(AnnotationTest, testModernCommentPptxRoundtrip)
{
    // A thread of comments keeps its shape through a PPTX round trip, because the newer comment
    // part has somewhere to put the replies.
    createSdImpressDoc("pptx/modern-comments.pptx");

    saveAndReload(TestFilter::PPTX);

    auto pXImpressDocument = dynamic_cast<SdXImpressDocument*>(mxComponent.get());
    CPPUNIT_ASSERT(pXImpressDocument);
    SdPage* pPage = pXImpressDocument->GetDoc()->GetSdPage(0, PageKind::Standard);
    CPPUNIT_ASSERT(pPage);

    // Without the accompanying fix in place, this test would have failed: the older part was the
    // only one written, and it flattens a thread into separate comments.
    auto const& rAnnotations = pPage->getAnnotations();
    CPPUNIT_ASSERT_EQUAL(size_t(3), rAnnotations.size());
    CPPUNIT_ASSERT_EQUAL(u"Make this colorful"_ustr, rAnnotations[0]->GetText());
    CPPUNIT_ASSERT_EQUAL(u"Nice and big"_ustr, rAnnotations[1]->GetText());
    CPPUNIT_ASSERT_EQUAL(u"Faster"_ustr, rAnnotations[2]->GetText());

    CPPUNIT_ASSERT_EQUAL(sal_uInt64(0), rAnnotations[0]->GetParentId());
    CPPUNIT_ASSERT_EQUAL(rAnnotations[0]->GetId(), rAnnotations[1]->GetParentId());
    CPPUNIT_ASSERT_EQUAL(rAnnotations[0]->GetId(), rAnnotations[2]->GetParentId());

    // The moment each entry was written comes back too, for the replies as well as the root.
    CPPUNIT_ASSERT_EQUAL(sal_uInt16(22), rAnnotations[0]->getDateTimeUTC().Minutes);
    CPPUNIT_ASSERT_EQUAL(sal_uInt16(22), rAnnotations[0]->getDateTimeUTC().Seconds);
    CPPUNIT_ASSERT_EQUAL(sal_uInt16(22), rAnnotations[1]->getDateTimeUTC().Minutes);
    CPPUNIT_ASSERT_EQUAL(sal_uInt16(39), rAnnotations[1]->getDateTimeUTC().Seconds);
    CPPUNIT_ASSERT_EQUAL(sal_uInt16(23), rAnnotations[2]->getDateTimeUTC().Minutes);
    CPPUNIT_ASSERT_EQUAL(sal_uInt16(5), rAnnotations[2]->getDateTimeUTC().Seconds);

    // Every entry, a reply included, names its author and the author's initials through the
    // author list that is saved beside the comments.
    for (auto const& xAnnotation : rAnnotations)
    {
        CPPUNIT_ASSERT_EQUAL(u"Comment Author"_ustr, xAnnotation->getAuthor());
        CPPUNIT_ASSERT_EQUAL(u"CA"_ustr, xAnnotation->getInitials());
        CPPUNIT_ASSERT(xAnnotation->IsThreaded());
    }
}

CPPUNIT_TEST_FIXTURE(AnnotationTest, testReplyToAReplyPptxRoundtrip)
{
    // A comment can answer a reply, which the PDF import makes of a chain of popup annotations.
    // The newer comment part holds one level of replies, so such an answer keeps its text as a
    // reply to the comment that starts the thread.
    createSdImpressDoc();
    for (const auto& rText : { u"Root"_ustr, u"First answer"_ustr, u"Second answer"_ustr })
    {
        dispatchCommand(mxComponent, u".uno:InsertAnnotation"_ustr,
                        comphelper::InitPropertySequence({ { u"Text"_ustr, cpo::uno::Any(rText) } }));
    }

    auto pXImpressDocument = dynamic_cast<SdXImpressDocument*>(mxComponent.get());
    CPPUNIT_ASSERT(pXImpressDocument);
    SdPage* pPage = pXImpressDocument->GetDoc()->GetSdPage(0, PageKind::Standard);
    CPPUNIT_ASSERT_EQUAL(size_t(3), pPage->getAnnotations().size());
    pPage->getAnnotations()[1]->SetParentId(pPage->getAnnotations()[0]->GetId());
    pPage->getAnnotations()[2]->SetParentId(pPage->getAnnotations()[1]->GetId());

    saveAndReload(TestFilter::PPTX);

    auto pReloaded = dynamic_cast<SdXImpressDocument*>(mxComponent.get());
    CPPUNIT_ASSERT(pReloaded);
    SdPage* pReloadedPage = pReloaded->GetDoc()->GetSdPage(0, PageKind::Standard);

    // Without the accompanying fix in place, this test would have failed with an expected 3 and
    // an actual 2: an answer to a reply was written into no entry at all, so its text was in no
    // part of the file.
    auto const& rAnnotations = pReloadedPage->getAnnotations();
    CPPUNIT_ASSERT_EQUAL(size_t(3), rAnnotations.size());
    CPPUNIT_ASSERT_EQUAL(u"Root"_ustr, rAnnotations[0]->GetText());
    CPPUNIT_ASSERT_EQUAL(u"First answer"_ustr, rAnnotations[1]->GetText());
    CPPUNIT_ASSERT_EQUAL(u"Second answer"_ustr, rAnnotations[2]->GetText());

    CPPUNIT_ASSERT_EQUAL(sal_uInt64(0), rAnnotations[0]->GetParentId());
    CPPUNIT_ASSERT_EQUAL(rAnnotations[0]->GetId(), rAnnotations[1]->GetParentId());
    CPPUNIT_ASSERT_EQUAL(rAnnotations[0]->GetId(), rAnnotations[2]->GetParentId());
}

CPPUNIT_TEST_FIXTURE(AnnotationTest, testReplyWithoutRootPptxRoundtrip)
{
    // Deleting a comment leaves its replies on the page, each still naming the comment as its
    // parent. Such a reply has to survive a PPTX round trip as a comment of its own.
    createSdImpressDoc();
    for (const auto& rText : { u"Root"_ustr, u"Reply"_ustr })
    {
        dispatchCommand(mxComponent, u".uno:InsertAnnotation"_ustr,
                        comphelper::InitPropertySequence({ { u"Text"_ustr, cpo::uno::Any(rText) } }));
    }

    auto pXImpressDocument = dynamic_cast<SdXImpressDocument*>(mxComponent.get());
    CPPUNIT_ASSERT(pXImpressDocument);
    SdPage* pPage = pXImpressDocument->GetDoc()->GetSdPage(0, PageKind::Standard);
    CPPUNIT_ASSERT_EQUAL(size_t(2), pPage->getAnnotations().size());

    auto xRoot = pPage->getAnnotations()[0];
    auto xReply = pPage->getAnnotations()[1];
    xReply->SetParentId(xRoot->GetId());
    pPage->removeAnnotation(xRoot);
    CPPUNIT_ASSERT_EQUAL(size_t(1), pPage->getAnnotations().size());

    saveAndReload(TestFilter::PPTX);

    auto pReloaded = dynamic_cast<SdXImpressDocument*>(mxComponent.get());
    CPPUNIT_ASSERT(pReloaded);
    SdPage* pReloadedPage = pReloaded->GetDoc()->GetSdPage(0, PageKind::Standard);

    // Without the accompanying fix in place, this test would have failed with an expected 1 and
    // an actual 0: the reply was only ever written inside the entry it answered, which was
    // gone, so the newer comment part had no trace of it and the older part is not read when
    // the newer one is there.
    CPPUNIT_ASSERT_EQUAL(size_t(1), pReloadedPage->getAnnotations().size());
    CPPUNIT_ASSERT_EQUAL(u"Reply"_ustr, pReloadedPage->getAnnotations()[0]->GetText());
    CPPUNIT_ASSERT_EQUAL(sal_uInt64(0), pReloadedPage->getAnnotations()[0]->GetParentId());
}

CPPUNIT_PLUGIN_IMPLEMENT();

/* vim:set shiftwidth=4 softtabstop=4 expandtab: */
