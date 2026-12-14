/* -*- Mode: C++; tab-width: 4; indent-tabs-mode: nil; c-basic-offset: 4 -*- */
/*
 * This file is part of the Collabora Office project.
 *
 * This Source Code Form is subject to the terms of the Mozilla Public
 * License, v. 2.0. If a copy of the MPL was not distributed with this
 * file, You can obtain one at http://mozilla.org/MPL/2.0/.
 */

#include <sdtiledrenderingtest.hxx>

#include <comphelper/propertysequence.hxx>
#include <com/sun/star/awt/FontWeight.hpp>
#include <com/sun/star/beans/XPropertySet.hpp>
#include <com/sun/star/container/XEnumerationAccess.hpp>
#include <com/sun/star/table/XCellRange.hpp>
#include <com/sun/star/text/XTextRange.hpp>
#include <editeng/editview.hxx>
#include <editeng/outliner.hxx>
#include <sdpage.hxx>
#include <svx/svdotable.hxx>
#include <unomodel.hxx>
#include <ViewShell.hxx>
#include <View.hxx>
#include <DrawDocShell.hxx>
#include <vcl/keycodes.hxx>

using namespace css;
using namespace ::cpo;

namespace
{
CPPUNIT_TEST_FIXTURE(SdTiledRenderingTest, testMergedPasteTableShape)
{
    // Load the document.
    SdXImpressDocument* pXImpressDocument = createDoc("table-shape.fodp");
    sd::ViewShell* pViewShell = pXImpressDocument->GetDocShell()->GetViewShell();
    SdPage* pActualPage = pViewShell->GetActualPage();
    SdrObject* pObject = pActualPage->GetObj(0);
    auto pTableObject = dynamic_cast<sdr::table::SdrTableObj*>(pObject);
    CPPUNIT_ASSERT(pTableObject);
    SdrView* pView = pViewShell->GetView();
    pView->MarkObj(pTableObject, pView->GetSdrPageView());

    // Create a cell selection and set the cell-level font height.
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

    // Build a formatted clipboard source in A1: "before" at 20pt bold. Font
    // height is outside the merged-paste character whitelist and bold is on it,
    // so after a merged paste into B1 the font height should drop to the
    // destination cell's 12pt while bold survives.
    pTableObject->setActiveCell(sdr::table::CellPos(0, 0));
    pView->SdrBeginTextEdit(pTableObject);
    EditView& rSrcEditView = pView->GetTextEditOutlinerView()->GetEditView();
    rSrcEditView.SetSelection(ESelection(0, 0, 0, 6));
    CPPUNIT_ASSERT_EQUAL(u"before"_ustr, rSrcEditView.GetSelected());
    aArgs = {};
    dispatchCommand(mxComponent, u".uno:Bold"_ustr, aArgs);
    aArgs = comphelper::InitPropertySequence({
        { u"FontHeight.Height"_ustr, cpo::uno::Any(static_cast<float>(20)) },
    });
    dispatchCommand(mxComponent, u".uno:FontHeight"_ustr, aArgs);
    rSrcEditView.SetSelection(ESelection(0, 0, 0, 6));
    aArgs = {};
    dispatchCommand(mxComponent, u".uno:Copy"_ustr, aArgs);
    pView->SdrEndTextEdit();

    // Merge-paste at the start of B1.
    pTableObject->setActiveCell(sdr::table::CellPos(1, 0));
    pView->SdrBeginTextEdit(pTableObject);
    EditView& rEditView = pView->GetTextEditOutlinerView()->GetEditView();
    rEditView.SetSelection(ESelection(0, 0, 0, 0));
    aArgs = comphelper::InitPropertySequence({
        { u"Merged"_ustr, cpo::uno::Any(true) },
    });
    dispatchCommand(mxComponent, u".uno:Paste"_ustr, aArgs);
    pView->SdrEndTextEdit();

    // B1 should now be "beforehello": "before" (pasted) at 12pt bold and
    // "hello" (original) at 12pt.
    uno::Reference<table::XCellRange> xTable = pTableObject->getTable();
    uno::Reference<text::XTextRange> xCell(xTable->getCellByPosition(1, 0), uno::UNO_QUERY);
    uno::Reference<container::XEnumerationAccess> xText(xCell->getText(), uno::UNO_QUERY);
    uno::Reference<container::XEnumerationAccess> xParagraph(
        xText->createEnumeration()->nextElement(), uno::UNO_QUERY);
    uno::Reference<container::XEnumeration> xPortions = xParagraph->createEnumeration();

    uno::Reference<text::XTextRange> xPasted(xPortions->nextElement(), uno::UNO_QUERY);
    CPPUNIT_ASSERT_EQUAL(u"before"_ustr, xPasted->getString());
    uno::Reference<beans::XPropertySet> xPastedProps(xPasted, uno::UNO_QUERY);
    int nPastedHeight = xPastedProps->getPropertyValue(u"CharHeight"_ustr).get<float>();
    // Without the merged-paste character filter firing for the whole paste,
    // this test would have failed with:
    // - Expected: 12
    // - Actual  : 20
    // i.e. "before" kept its source 20pt instead of taking the destination
    // cell's 12pt.
    CPPUNIT_ASSERT_EQUAL(12, nPastedHeight);
    float fPastedWeight = {};
    xPastedProps->getPropertyValue(u"CharWeight"_ustr) >>= fPastedWeight;
    CPPUNIT_ASSERT_EQUAL(awt::FontWeight::BOLD, fPastedWeight);

    uno::Reference<text::XTextRange> xOrig(xPortions->nextElement(), uno::UNO_QUERY);
    CPPUNIT_ASSERT_EQUAL(u"hello"_ustr, xOrig->getString());
    uno::Reference<beans::XPropertySet> xOrigProps(xOrig, uno::UNO_QUERY);
    int nOrigHeight = xOrigProps->getPropertyValue(u"CharHeight"_ustr).get<float>();
    CPPUNIT_ASSERT_EQUAL(12, nOrigHeight);
}
}

CPPUNIT_PLUGIN_IMPLEMENT();

/* vim:set shiftwidth=4 softtabstop=4 expandtab: */
