/* -*- Mode: C++; tab-width: 4; indent-tabs-mode: nil; c-basic-offset: 4 -*- */
/*
 * This file is part of the Collabora Office project.
 *
 * This Source Code Form is subject to the terms of the Mozilla Public
 * License, v. 2.0. If a copy of the MPL was not distributed with this
 * file, You can obtain one at http://mozilla.org/MPL/2.0/.
 */

#include <sdmodeltestbase.hxx>

#include <comphelper/propertysequence.hxx>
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
/// Covers sd/source/ui/view/ fixes.
class Test : public SdModelTestBase
{
public:
    Test()
        : SdModelTestBase(u"/sd/qa/ui/view/data/"_ustr)
    {
    }
};

CPPUNIT_TEST_FIXTURE(Test, testMergedPasteTableShapeEmptyCell)
{
    // Load the document.
    createSdImpressDoc("table-shape.fodp");
    auto pXImpressDocument = dynamic_cast<SdXImpressDocument*>(mxComponent.get());
    sd::ViewShell* pViewShell = getSdDocShell()->GetViewShell();
    SdPage* pActualPage = pViewShell->GetActualPage();
    SdrObject* pObject = pActualPage->GetObj(0);
    auto pTableObject = dynamic_cast<sdr::table::SdrTableObj*>(pObject);
    CPPUNIT_ASSERT(pTableObject);
    SdrView* pView = pViewShell->GetView();
    pView->MarkObj(pTableObject, pView->GetSdrPageView());

    // Set 12pt as the table-level font height on C1.
    pXImpressDocument->postKeyEvent(COKitKeyEventType::DOWN, 0, KEY_LEFT);
    pXImpressDocument->postKeyEvent(COKitKeyEventType::UP, 0, KEY_LEFT);
    pXImpressDocument->postKeyEvent(COKitKeyEventType::DOWN, 0, KEY_RIGHT);
    pXImpressDocument->postKeyEvent(COKitKeyEventType::UP, 0, KEY_RIGHT);
    pXImpressDocument->postKeyEvent(COKitKeyEventType::DOWN, 0, KEY_RIGHT);
    pXImpressDocument->postKeyEvent(COKitKeyEventType::UP, 0, KEY_RIGHT);
    cpo::uno::Sequence<beans::PropertyValue> aArgs = comphelper::InitPropertySequence({
        { u"FontHeight.Height"_ustr, cpo::uno::Any(static_cast<float>(12)) },
    });
    dispatchCommand(mxComponent, u".uno:FontHeight"_ustr, aArgs);

    // Enter text edit on C1, copy its "after" to the clipboard, then clear
    // the cell so the destination is an empty paragraph whose only character
    // format is the cell's own 12pt.
    pTableObject->setActiveCell(sdr::table::CellPos(2, 0));
    pView->SdrBeginTextEdit(pTableObject);
    EditView& rEditView = pView->GetTextEditOutlinerView()->GetEditView();
    rEditView.SetSelection(ESelection(0, 0, 0, 5));
    CPPUNIT_ASSERT_EQUAL(u"after"_ustr, rEditView.GetSelected());
    aArgs = {};
    dispatchCommand(mxComponent, u".uno:Copy"_ustr, aArgs);
    rEditView.DeleteSelected();

    // Merge-paste "after" at position 0 in the empty cell.
    rEditView.SetSelection(ESelection(0, 0, 0, 0));
    aArgs = comphelper::InitPropertySequence({
        { u"Merged"_ustr, cpo::uno::Any(true) },
    });
    dispatchCommand(mxComponent, u".uno:Paste"_ustr, aArgs);
    pView->SdrEndTextEdit();

    // The pasted text should inherit the cell's 12pt, not the slide
    // stylesheet default 18pt.
    uno::Reference<table::XCellRange> xTable = pTableObject->getTable();
    uno::Reference<text::XTextRange> xCell(xTable->getCellByPosition(2, 0), uno::UNO_QUERY);
    uno::Reference<container::XEnumerationAccess> xText(xCell->getText(), uno::UNO_QUERY);
    uno::Reference<container::XEnumerationAccess> xParagraph(
        xText->createEnumeration()->nextElement(), uno::UNO_QUERY);
    uno::Reference<container::XEnumeration> xPortions(xParagraph->createEnumeration());
    uno::Reference<text::XTextRange> xPortion(xPortions->nextElement(), uno::UNO_QUERY);
    CPPUNIT_ASSERT_EQUAL(u"after"_ustr, xPortion->getString());
    uno::Reference<beans::XPropertySet> xPropertySet(xPortion, uno::UNO_QUERY);
    int nHeight = xPropertySet->getPropertyValue(u"CharHeight"_ustr).get<float>();
    // Without the accompanying fix in place, this test would have failed with:
    // - Expected: 12
    // - Actual  : 18
    // i.e. the pasted text had unexpected big font size.
    CPPUNIT_ASSERT_EQUAL(12, nHeight);
}
}

CPPUNIT_PLUGIN_IMPLEMENT();

/* vim:set shiftwidth=4 softtabstop=4 expandtab: */
