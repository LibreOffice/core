/* -*- Mode: C++; tab-width: 4; indent-tabs-mode: nil; c-basic-offset: 4 -*- */
/*
 * This file is part of the Collabora Office project.
 *
 * This Source Code Form is subject to the terms of the Mozilla Public
 * License, v. 2.0. If a copy of the MPL was not distributed with this
 * file, You can obtain one at http://mozilla.org/MPL/2.0/.
 */

#include "../helper/qahelper.hxx"

#include <comphelper/compbase.hxx>
#include <docuno.hxx>
#include <comphelper/kit.hxx>
#include <editeng/brushitem.hxx>
#include <editeng/editview.hxx>
#include <editeng/editobj.hxx>
#include <editeng/fhgtitem.hxx>
#include <editeng/flditem.hxx>
#include <editeng/outliner.hxx>
#include <COKit/COKit.hxx>
#include <sfx2/bindings.hxx>
#include <sfx2/dispatch.hxx>
#include <sfx2/printer.hxx>
#include <sfx2/viewfrm.hxx>
#include <sfx2/viewsh.hxx>
#include <sot/exchange.hxx>
#include <svl/eitem.hxx>
#include <svx/hlnkitem.hxx>
#include <svx/svxids.hrc>
#include <svx/svdorect.hxx>
#include <svx/svdpage.hxx>
#include <toolkit/awt/vclxdevice.hxx>
#include <tools/stream.hxx>
#include <unotools/lingucfg.hxx>
#include <vcl/gdimtf.hxx>
#include <vcl/keycodes.hxx>
#include <vcl/metaact.hxx>
#include <vcl/print.hxx>
#include <vcl/scheduler.hxx>
#include <stlsheet.hxx>
#include <attrib.hxx>
#include <editutil.hxx>
#include <scitems.hxx>
#include <stlpool.hxx>
#include <svx/pageitem.hxx>
#include <svx/seclabel/SecLabelStore.hxx>
#include <svx/seclabel/StanagLabel.hxx>

#include <comphelper/processfactory.hxx>
#include <comphelper/propertysequence.hxx>
#include <comphelper/propertyvalue.hxx>
#include <comphelper/sequence.hxx>
#include <comphelper/servicehelper.hxx>
#include <com/sun/star/awt/Key.hpp>
#include <com/sun/star/awt/XDevice.hpp>
#include <com/sun/star/datatransfer/clipboard/XClipboard.hpp>
#include <com/sun/star/datatransfer/DataFlavor.hpp>
#include <com/sun/star/datatransfer/XTransferable.hpp>
#include <com/sun/star/sheet/GlobalSheetSettings.hpp>
#include <com/sun/star/style/XStyleFamiliesSupplier.hpp>
#include <com/sun/star/text/XTextRange.hpp>
#include <cpo/view/XRenderable.hpp>
#include <dbdata.hxx>
#include <drawview.hxx>
#include <document.hxx>
#include <chgtrack.hxx>
#include <docsh.hxx>
#include <formulacell.hxx>
#include <drwlayer.hxx>
#include <inputopt.hxx>
#include <patattr.hxx>
#include <postit.hxx>
#include <rangeutl.hxx>
#include <scitems.hxx>
#include <scmod.hxx>
#include <tabvwsh.hxx>
#include <undomanager.hxx>
#include <viewdata.hxx>

using namespace ::com::sun::star;
using namespace ::cpo;

class ScUiCalcTest2 : public ScModelTestBase
{
public:
    ScUiCalcTest2();
};

ScUiCalcTest2::ScUiCalcTest2()
    : ScModelTestBase(u"sc/qa/unit/uicalc/data"_ustr)
{
}

CPPUNIT_TEST_FIXTURE(ScUiCalcTest2, testTdf150499)
{
    createScDoc("tdf150499.xls");
    ScDocument* pDoc = getScDoc();

    CPPUNIT_ASSERT_EQUAL(static_cast<SCTAB>(2), pDoc->GetTableCount());

    cpo::uno::Sequence<beans::PropertyValue> aArgs(
        comphelper::InitPropertySequence({ { u"Index"_ustr, cpo::uno::Any(sal_uInt16(0)) } }));

    // Without the fix in place, this test would have crashed here
    dispatchCommand(mxComponent, u".uno:Remove"_ustr, aArgs);

    CPPUNIT_ASSERT_EQUAL(static_cast<SCTAB>(1), pDoc->GetTableCount());
}

CPPUNIT_TEST_FIXTURE(ScUiCalcTest2, testTdf158254)
{
    createScDoc();
    ScDocument* pDoc = getScDoc();

    goToCell(u"A:G"_ustr);
    dispatchCommand(mxComponent,
                    u".uno:StyleApply?Style:string=Accent%201&FamilyName:string=CellStyles"_ustr,
                    {});

    const ScPatternAttr* pPattern = pDoc->GetPattern(5, 0, 0);
    ScStyleSheet* pStyleSheet = const_cast<ScStyleSheet*>(pPattern->GetStyleSheet());

    // Without the fix in place, this test would have failed with
    // - Expected: Accent 1
    // - Actual  : Default
    CPPUNIT_ASSERT_EQUAL(u"Accent 1"_ustr, pStyleSheet->GetName());

    dispatchCommand(mxComponent, u".uno:Undo"_ustr, {});

    pPattern = pDoc->GetPattern(5, 0, 0);
    pStyleSheet = const_cast<ScStyleSheet*>(pPattern->GetStyleSheet());
    CPPUNIT_ASSERT_EQUAL(u"Default"_ustr, pStyleSheet->GetName());
}

CPPUNIT_TEST_FIXTURE(ScUiCalcTest2, testTdf125030)
{
    createScDoc();
    ScDocument* pDoc = getScDoc();

    goToCell(u"A1"_ustr);
    dispatchCommand(mxComponent,
                    u".uno:StyleApply?Style:string=Accent%201&FamilyName:string=CellStyles"_ustr,
                    {});

    const ScPatternAttr* pPatternA1 = pDoc->GetPattern(0, 0, 0);
    ScStyleSheet* pStyleSheetA1 = const_cast<ScStyleSheet*>(pPatternA1->GetStyleSheet());

    CPPUNIT_ASSERT_EQUAL(u"Accent 1"_ustr, pStyleSheetA1->GetName());

    goToCell(u"A2"_ustr);
    dispatchCommand(mxComponent, u".uno:Repeat"_ustr, {});

    const ScPatternAttr* pPatternA2 = pDoc->GetPattern(0, 1, 0);
    ScStyleSheet* pStyleSheetA2 = const_cast<ScStyleSheet*>(pPatternA2->GetStyleSheet());

    CPPUNIT_ASSERT_EQUAL(u"Accent 1"_ustr, pStyleSheetA2->GetName());
}

CPPUNIT_TEST_FIXTURE(ScUiCalcTest2, testTdf133326)
{
    createScDoc("tdf133326.ods");
    ScDocument* pDoc = getScDoc();

    dispatchCommand(mxComponent, u".uno:SelectAll"_ustr, {});

    dispatchCommand(mxComponent, u".uno:Copy"_ustr, {});

    insertNewSheet(*pDoc);

    OUString aFormula = pDoc->GetFormula(0, 0, 1);
    CPPUNIT_ASSERT_EQUAL(u""_ustr, aFormula);

    dispatchCommand(mxComponent, u".uno:Paste"_ustr, {});

    aFormula = pDoc->GetFormula(0, 0, 1);
    CPPUNIT_ASSERT_EQUAL(u"=RAND()*1000000"_ustr, aFormula);
    CPPUNIT_ASSERT_EQUAL(static_cast<SCTAB>(2), pDoc->GetTableCount());

    dispatchCommand(mxComponent, u".uno:Undo"_ustr, {});

    aFormula = pDoc->GetFormula(0, 0, 1);
    CPPUNIT_ASSERT_EQUAL(u""_ustr, aFormula);
    CPPUNIT_ASSERT_EQUAL(static_cast<SCTAB>(2), pDoc->GetTableCount());

    dispatchCommand(mxComponent, u".uno:Undo"_ustr, {});

    CPPUNIT_ASSERT_EQUAL(static_cast<SCTAB>(1), pDoc->GetTableCount());

    dispatchCommand(mxComponent, u".uno:Redo"_ustr, {});

    CPPUNIT_ASSERT_EQUAL(static_cast<SCTAB>(2), pDoc->GetTableCount());
    aFormula = pDoc->GetFormula(0, 0, 1);
    CPPUNIT_ASSERT_EQUAL(u""_ustr, aFormula);

    // Without the fix in place, it would have crashed here
    dispatchCommand(mxComponent, u".uno:Redo"_ustr, {});

    aFormula = pDoc->GetFormula(0, 0, 1);
    CPPUNIT_ASSERT_EQUAL(u"=RAND()*1000000"_ustr, aFormula);
    CPPUNIT_ASSERT_EQUAL(static_cast<SCTAB>(2), pDoc->GetTableCount());
}

CPPUNIT_TEST_FIXTURE(ScUiCalcTest2, testTdf126685)
{
    createScDoc("tdf126685.ods");

    ScDocument* pDoc = getScDoc();

    dispatchCommand(mxComponent, u".uno:SelectAll"_ustr,
                    {}); // test should crash here without the fix

    CPPUNIT_ASSERT_EQUAL(u"Control Height will change from 0.65 to 0.61 cm with 120dpi ..."_ustr,
                         pDoc->GetString(ScAddress(3, 1, 1)));
    dispatchCommand(mxComponent, u".uno:Cut"_ustr, {});

    CPPUNIT_ASSERT_EQUAL(u""_ustr, pDoc->GetString(ScAddress(3, 1, 1)));
}

CPPUNIT_TEST_FIXTURE(ScUiCalcTest2, testTdf119793)
{
    createScDoc("tdf119793.ods");

    ScModelObj* pModelObj = comphelper::getFromUnoTunnel<ScModelObj>(mxComponent);
    uno::Reference<drawing::XDrawPage> xPage(pModelObj->getDrawPages()->getDrawPageByIndex(0),
                                             uno::UNO_SET_THROW);
    uno::Reference<drawing::XShape> xShape(xPage->getShapeByIndex(0), uno::UNO_SET_THROW);

    CPPUNIT_ASSERT_EQUAL(static_cast<sal_Int32>(4984), xShape->getPosition().X);
    CPPUNIT_ASSERT_EQUAL(static_cast<sal_Int32>(1381), xShape->getPosition().Y);

    // Move the shape to the right
    selectObjectByName(u"Shape 1");
    pModelObj->postKeyEvent(COKitKeyEventType::DOWN, 0, KEY_RIGHT);
    Scheduler::ProcessEventsToIdle();

    //position has changed
    CPPUNIT_ASSERT_EQUAL(static_cast<sal_Int32>(5084), xShape->getPosition().X);
    CPPUNIT_ASSERT_EQUAL(static_cast<sal_Int32>(1381), xShape->getPosition().Y);

    // Type into the shape
    typeString(u"x");
    pModelObj->postKeyEvent(COKitKeyEventType::DOWN, 0, KEY_ESCAPE);
    pModelObj->postKeyEvent(COKitKeyEventType::UP, 0, KEY_ESCAPE);
    Scheduler::ProcessEventsToIdle();

    dispatchCommand(mxComponent, u".uno:Undo"_ustr, {});

    CPPUNIT_ASSERT_EQUAL(static_cast<sal_Int32>(5084), xShape->getPosition().X);
    CPPUNIT_ASSERT_EQUAL(static_cast<sal_Int32>(1381), xShape->getPosition().Y);

    dispatchCommand(mxComponent, u".uno:Undo"_ustr, {});

    // Without the fix in place, this test would have failed with
    // - Expected: 4984
    // - Actual  : 5084
    CPPUNIT_ASSERT_EQUAL(static_cast<sal_Int32>(4984), xShape->getPosition().X);
    CPPUNIT_ASSERT_EQUAL(static_cast<sal_Int32>(1381), xShape->getPosition().Y);

    // tdf#141816: Without the fix in place, this test would have failed with
    // - Expected:
    // - Actual  : x
    uno::Reference<text::XText> xText
        = uno::Reference<text::XTextRange>(xShape, uno::UNO_QUERY_THROW)->getText();
    CPPUNIT_ASSERT_EQUAL(u""_ustr, xText->getString());
}

CPPUNIT_TEST_FIXTURE(ScUiCalcTest2, testTdf131455)
{
    // Note that tdf#131455 and tdf#126904 were actually incorrect,
    // but keep the test with a fixed version of the document.
    createScDoc("tdf131455-fixed.ods");
    ScDocShell* pDocSh = getScDocShell();

    checkCurrentCursorPosition(*pDocSh, u"A5");
    dispatchCommand(mxComponent, u".uno:GoRight"_ustr, {});
    checkCurrentCursorPosition(*pDocSh, u"B5");
    dispatchCommand(mxComponent, u".uno:GoRight"_ustr, {});
    checkCurrentCursorPosition(*pDocSh, u"E5");
    dispatchCommand(mxComponent, u".uno:GoRight"_ustr, {});
    checkCurrentCursorPosition(*pDocSh, u"F5");
    dispatchCommand(mxComponent, u".uno:GoRight"_ustr, {});
    checkCurrentCursorPosition(*pDocSh, u"I5");
    dispatchCommand(mxComponent, u".uno:GoRight"_ustr, {});
    checkCurrentCursorPosition(*pDocSh, u"J5");
    dispatchCommand(mxComponent, u".uno:GoRight"_ustr, {});
    checkCurrentCursorPosition(*pDocSh, u"M5");

    //Cursor can't move forward to the right
    for (size_t i = 0; i < 5; ++i)
    {
        dispatchCommand(mxComponent, u".uno:GoRight"_ustr, {});
        checkCurrentCursorPosition(*pDocSh, u"N5");
    }

    CPPUNIT_ASSERT_EQUAL(sal_Int16(0), getViewShell()->GetViewData().CurrentTabForData());

    dispatchCommand(mxComponent, u".uno:JumpToNextTable"_ustr, {});

    CPPUNIT_ASSERT_EQUAL(sal_Int16(1), getViewShell()->GetViewData().CurrentTabForData());
    checkCurrentCursorPosition(*pDocSh, u"A4");

    // Go to row 9
    for (size_t i = 0; i < 6; ++i)
    {
        dispatchCommand(mxComponent, u".uno:GoDown"_ustr, {});
    }

    checkCurrentCursorPosition(*pDocSh, u"A10");

    dispatchCommand(mxComponent, u".uno:SelectRow"_ustr, {});
    dispatchCommand(mxComponent, u".uno:DeleteRows"_ustr, {});

    dispatchCommand(mxComponent, u".uno:JumpToPrevTable"_ustr, {});

    CPPUNIT_ASSERT_EQUAL(sal_Int16(0), getViewShell()->GetViewData().CurrentTabForData());
    checkCurrentCursorPosition(*pDocSh, u"N5");

    //Cursor can't move forward to the right
    for (size_t i = 0; i < 5; ++i)
    {
        dispatchCommand(mxComponent, u".uno:GoRight"_ustr, {});
        checkCurrentCursorPosition(*pDocSh, u"N5");
    }
}

CPPUNIT_TEST_FIXTURE(ScUiCalcTest2, testTdf124818)
{
    createScDoc("tdf124818.xls");
    ScDocument* pDoc = getScDoc();

    CPPUNIT_ASSERT_EQUAL(sal_Int16(2), getViewShell()->GetViewData().CurrentTabForData());

    dispatchCommand(mxComponent, u".uno:JumpToPrevTable"_ustr, {});

    CPPUNIT_ASSERT_EQUAL(sal_Int16(1), getViewShell()->GetViewData().CurrentTabForData());

    ScDrawLayer* pDrawLayer = pDoc->GetDrawLayer();
    SdrPage* pPage = pDrawLayer->GetPage(1);
    CPPUNIT_ASSERT_EQUAL(static_cast<size_t>(1), pPage->GetObjCount());

    dispatchCommand(mxComponent, u".uno:SelectAll"_ustr, {});

    dispatchCommand(mxComponent, u".uno:Cut"_ustr, {});

    CPPUNIT_ASSERT_EQUAL(static_cast<size_t>(0), pPage->GetObjCount());

    dispatchCommand(mxComponent, u".uno:Undo"_ustr, {});

    CPPUNIT_ASSERT_EQUAL(static_cast<size_t>(1), pPage->GetObjCount());
}

CPPUNIT_TEST_FIXTURE(ScUiCalcTest2, testTdf124816)
{
    createScDoc("tdf124816.xlsx");
    ScDocShell* pDocSh = getScDocShell();
    ScDocument* pDoc = getScDoc();

    // The actual result is completely unrelated to this test and behaviour of
    // OFFSET() was changed as of tdf#85551 and here result of that test
    // document is now Err:502 instead of 0.
    static constexpr OUString aExpectedResult(u"Err:502"_ustr);
    checkCurrentCursorPosition(*pDocSh, u"D10");
    CPPUNIT_ASSERT_EQUAL(aExpectedResult, pDoc->GetString(ScAddress(3, 9, 0)));

    //Without the fix, it would crash
    dispatchCommand(mxComponent, u".uno:InsertRowsBefore"_ustr, {});
    CPPUNIT_ASSERT_EQUAL(u""_ustr, pDoc->GetString(ScAddress(3, 9, 0)));
    dispatchCommand(mxComponent, u".uno:Undo"_ustr, {});
    CPPUNIT_ASSERT_EQUAL(aExpectedResult, pDoc->GetString(ScAddress(3, 9, 0)));
}

CPPUNIT_TEST_FIXTURE(ScUiCalcTest2, testTdf124815)
{
    createScDoc("tdf124815.ods");

    ScDocument* pDoc = getScDoc();
    CPPUNIT_ASSERT_EQUAL(u"Rakennukset"_ustr, pDoc->GetString(ScAddress(2, 0, 0)));

    //Without the fix, it would crash
    dispatchCommand(mxComponent, u".uno:InsertColumnsBefore"_ustr, {});
    CPPUNIT_ASSERT_EQUAL(u"Rakennukset"_ustr, pDoc->GetString(ScAddress(3, 0, 0)));
    dispatchCommand(mxComponent, u".uno:Undo"_ustr, {});
    CPPUNIT_ASSERT_EQUAL(u"Rakennukset"_ustr, pDoc->GetString(ScAddress(2, 0, 0)));
}

CPPUNIT_TEST_FIXTURE(ScUiCalcTest2, testTdf142010)
{
    createScDoc("tdf142010.xls");
    ScDocument* pDoc = getScDoc();

    goToCell(u"A1"_ustr);

    OUString aFormula = pDoc->GetFormula(5, 71, 0);
    CPPUNIT_ASSERT_EQUAL(u"=MOD(F$71+$C72,9)"_ustr, aFormula);
    CPPUNIT_ASSERT_EQUAL(5.0, pDoc->GetValue(ScAddress(5, 71, 0)));

    dispatchCommand(mxComponent, u".uno:InsertColumnsBefore"_ustr, {});

    aFormula = pDoc->GetFormula(6, 71, 0);

    // Without the fix in place, this test would have failed with
    // - Expected: =MOD(G$71+$D72,9)
    // - Actual  : =MOD(G$71+$K72,9)
    CPPUNIT_ASSERT_EQUAL(u"=MOD(G$71+$D72,9)"_ustr, aFormula);
    CPPUNIT_ASSERT_EQUAL(5.0, pDoc->GetValue(ScAddress(6, 71, 0)));

    dispatchCommand(mxComponent, u".uno:Undo"_ustr, {});

    aFormula = pDoc->GetFormula(5, 71, 0);
    CPPUNIT_ASSERT_EQUAL(u"=MOD(F$71+$C72,9)"_ustr, aFormula);
    CPPUNIT_ASSERT_EQUAL(5.0, pDoc->GetValue(ScAddress(5, 71, 0)));
}

CPPUNIT_TEST_FIXTURE(ScUiCalcTest2, testTdf154061)
{
    createScDoc("simpleTable.xlsx");
    ScDocument* pDoc = getScDoc();
    CPPUNIT_ASSERT_EQUAL(u"Column2"_ustr, pDoc->GetString(ScAddress(1, 0, 0)));

    goToCell(u"B1"_ustr);

    // Without the fix in place, it would crash here due to an out of bounds array access
    dispatchCommand(mxComponent, u".uno:InsertColumnsBefore"_ustr, {});
    CPPUNIT_ASSERT_EQUAL(u"Column2"_ustr, pDoc->GetString(ScAddress(2, 0, 0)));
    dispatchCommand(mxComponent, u".uno:Undo"_ustr, {});
    CPPUNIT_ASSERT_EQUAL(u"Column2"_ustr, pDoc->GetString(ScAddress(1, 0, 0)));
}

CPPUNIT_TEST_FIXTURE(ScUiCalcTest2, testTdf132431)
{
    createScDoc("tdf132431.ods");
    ScDocument* pDoc = getScDoc();

    OUString aFormula = pDoc->GetFormula(7, 219, 0);
    CPPUNIT_ASSERT_EQUAL(u"=SUMIFS($H$2:$H$198,B$2:B$198,G220)"_ustr, aFormula);
    CPPUNIT_ASSERT_EQUAL(0.0, pDoc->GetValue(ScAddress(7, 219, 0)));

    // Without the fix in place, it would crash here with
    // uncaught exception of type std::exception (or derived).
    // - vector::_M_fill_insert
    insertStringToCell(u"H220"_ustr, u"=SUMIFS($H$2:$DB$198,B$2:B$198,G220)");

    aFormula = pDoc->GetFormula(7, 219, 0);
    CPPUNIT_ASSERT_EQUAL(u"=SUMIFS($H$2:$DB$198,B$2:B$198,G220)"_ustr, aFormula);
    CPPUNIT_ASSERT_EQUAL(0.0, pDoc->GetValue(ScAddress(7, 219, 0)));
    CPPUNIT_ASSERT_EQUAL(u"Err:502"_ustr, pDoc->GetString(ScAddress(7, 219, 0)));
}

CPPUNIT_TEST_FIXTURE(ScUiCalcTest2, testTdf131073)
{
    createScDoc();
    ScDocument* pDoc = getScDoc();

    for (SCCOLROW nColRow = 0; nColRow < 3; nColRow++)
    {
        pDoc->SetString(ScAddress(0, nColRow, 0), u"Hello World"_ustr);
        pDoc->SetRowHeight(0, nColRow, 1000 * (nColRow + 1));
        pDoc->SetString(ScAddress(nColRow, 0, 0), u"Hello World"_ustr);
        pDoc->SetColWidth(nColRow, 0, 1000 * (nColRow + 1));
    }

    // Check rows
    pDoc->SetRowHidden(1, 1, 0, true);
    goToCell(u"A1:A3"_ustr);
    dispatchCommand(mxComponent, u".uno:SetOptimalRowHeight"_ustr,
                    comphelper::InitPropertySequence(
                        { { u"aExtraHeight"_ustr, cpo::uno::Any(sal_uInt16(0)) } }));

    CPPUNIT_ASSERT(!pDoc->RowHidden(0, 0));
    // tdf#131073: Without the fix in place, the second row would not be hidden
    CPPUNIT_ASSERT(pDoc->RowHidden(1, 0));
    CPPUNIT_ASSERT(!pDoc->RowHidden(2, 0));
    const sal_uInt16 nStdRowHeight = pDoc->GetRowHeight(4, 0);
    CPPUNIT_ASSERT_EQUAL(nStdRowHeight, pDoc->GetRowHeight(0, 0));
    CPPUNIT_ASSERT_EQUAL(nStdRowHeight, pDoc->GetRowHeight(1, SCTAB(0), false));
    CPPUNIT_ASSERT_EQUAL(nStdRowHeight, pDoc->GetRowHeight(2, 0));

    // Check columns
    pDoc->SetColHidden(1, 1, 0, true);
    goToCell(u"A1:C1"_ustr);
    dispatchCommand(mxComponent, u".uno:SetOptimalColumnWidth"_ustr,
                    comphelper::InitPropertySequence(
                        { { u"aExtraWidth"_ustr, cpo::uno::Any(sal_uInt16(0)) } }));

    CPPUNIT_ASSERT(!pDoc->ColHidden(0, 0));
    // tdf#131073: Without the fix in place, the second column would not be hidden
    CPPUNIT_ASSERT(pDoc->ColHidden(1, 0));
    CPPUNIT_ASSERT(!pDoc->ColHidden(2, 0));
    const sal_uInt16 nStdColWidth = pDoc->GetColWidth(0, 0);
    CPPUNIT_ASSERT_EQUAL(nStdColWidth, pDoc->GetColWidth(0, 0));
    CPPUNIT_ASSERT_EQUAL(nStdColWidth, pDoc->GetColWidth(1, SCTAB(0), false));
    CPPUNIT_ASSERT_EQUAL(nStdColWidth, pDoc->GetColWidth(2, 0));
}

CPPUNIT_TEST_FIXTURE(ScUiCalcTest2, testTdf159938)
{
    createScDoc("tdf159938.fods");
    ScDocument* pDoc = getScDoc();

    const sal_uInt16 nCol1Width = pDoc->GetColWidth(0, 0);
    const sal_uInt16 nCol2Width = pDoc->GetColWidth(1, 0);
    const sal_uInt16 nRow1Height = pDoc->GetRowHeight(0, 0);
    const sal_uInt16 nRow2Height = pDoc->GetRowHeight(1, 0);
    const sal_uInt16 nRow3Height = pDoc->GetRowHeight(2, 0);

    goToCell(u"A1"_ustr);
    dispatchCommand(mxComponent, u".uno:GoDown"_ustr, {});
    dispatchCommand(mxComponent, u".uno:GoDown"_ustr, {});
    dispatchCommand(mxComponent, u".uno:GoDown"_ustr, {});

    ScDocShell* pDocSh = getScDocShell();
    checkCurrentCursorPosition(*pDocSh, u"A4");
    CPPUNIT_ASSERT_EQUAL(nCol1Width, pDoc->GetColWidth(0, 0));
    CPPUNIT_ASSERT_EQUAL(nCol2Width, pDoc->GetColWidth(1, 0));
    CPPUNIT_ASSERT_EQUAL(nRow1Height, pDoc->GetRowHeight(0, 0));

    // Without the fix in place, this test would have failed with
    // - Expected: 283
    // - Actual  : 1552
    CPPUNIT_ASSERT_EQUAL(nRow2Height, pDoc->GetRowHeight(1, 0));
    CPPUNIT_ASSERT_EQUAL(nRow3Height, pDoc->GetRowHeight(2, 0));
}

CPPUNIT_TEST_FIXTURE(ScUiCalcTest2, testTdf83901)
{
    createScDoc();
    ScDocShell* pDocSh = getScDocShell();

    insertStringToCell(u"A2"_ustr, u"=ROW(A3)");
    ScDocument* pDoc = getScDoc();
    CPPUNIT_ASSERT_EQUAL(3.0, pDoc->GetValue(ScAddress(0, 1, 0)));

    checkCurrentCursorPosition(*pDocSh, u"A3");
    dispatchCommand(mxComponent, u".uno:SelectRow"_ustr, {});
    dispatchCommand(mxComponent, u".uno:InsertRowsBefore"_ustr, {});

    //Without the fix, it would be 3.0
    CPPUNIT_ASSERT_EQUAL(4.0, pDoc->GetValue(ScAddress(0, 1, 0)));

    dispatchCommand(mxComponent, u".uno:Undo"_ustr, {});
    CPPUNIT_ASSERT_EQUAL(3.0, pDoc->GetValue(ScAddress(0, 1, 0)));
}

CPPUNIT_TEST_FIXTURE(ScUiCalcTest2, testTdf124822)
{
    createScDoc("tdf124822.xls");

    ScDocument* pDoc = getScDoc();

    CPPUNIT_ASSERT_EQUAL(u"X"_ustr, pDoc->GetString(ScAddress(0, 0, 2)));

    dispatchCommand(mxComponent, u".uno:SelectAll"_ustr, {});

    dispatchCommand(mxComponent, u".uno:Cut"_ustr, {});

    CPPUNIT_ASSERT_EQUAL(u""_ustr, pDoc->GetString(ScAddress(0, 0, 2)));

    dispatchCommand(mxComponent, u".uno:Undo"_ustr, {});

    CPPUNIT_ASSERT_EQUAL(u"X"_ustr, pDoc->GetString(ScAddress(0, 0, 2)));
}

CPPUNIT_TEST_FIXTURE(ScUiCalcTest2, testTdf118189)
{
    createScDoc("tdf118189.xlsx");

    ScDocument* pDoc = getScDoc();

    // Select column A
    goToCell(u"A:A"_ustr);

    dispatchCommand(mxComponent, u".uno:Copy"_ustr, {});

    // Open a new document
    createScDoc();
    pDoc = getScDoc();

    dispatchCommand(mxComponent, u".uno:Paste"_ustr, {});

    OUString aFormula = pDoc->GetFormula(0, 77, 0);
    CPPUNIT_ASSERT_EQUAL(u"=FALSE()"_ustr, aFormula);

    dispatchCommand(mxComponent, u".uno:Cut"_ustr, {});

    aFormula = pDoc->GetFormula(0, 77, 0);
    CPPUNIT_ASSERT_EQUAL(u""_ustr, aFormula);

    // Without the fix in place, this test would have crashed here
    dispatchCommand(mxComponent, u".uno:Undo"_ustr, {});

    aFormula = pDoc->GetFormula(0, 77, 0);
    CPPUNIT_ASSERT_EQUAL(u"=FALSE()"_ustr, aFormula);
}

CPPUNIT_TEST_FIXTURE(ScUiCalcTest2, testTdf118207)
{
    createScDoc("tdf118189.xlsx");

    ScDocument* pDoc = getScDoc();

    // Disable replace cell warning
    ScModule* pMod = ScModule::get();
    ScInputOptions aInputOption = pMod->GetInputOptions();
    bool bOldStatus = aInputOption.GetReplaceCellsWarn();
    aInputOption.SetReplaceCellsWarn(false);
    pMod->SetInputOptions(aInputOption);

    // Select column A
    goToCell(u"A:A"_ustr);

    OUString aFormula = pDoc->GetFormula(0, 77, 0);
    CPPUNIT_ASSERT_EQUAL(u"=FALSE()"_ustr, aFormula);

    dispatchCommand(mxComponent, u".uno:Cut"_ustr, {});

    aFormula = pDoc->GetFormula(0, 77, 0);
    CPPUNIT_ASSERT_EQUAL(u""_ustr, aFormula);

    // Select column B
    goToCell(u"B:B"_ustr);

    dispatchCommand(mxComponent, u".uno:Paste"_ustr, {});

    aFormula = pDoc->GetFormula(1, 77, 0);
    CPPUNIT_ASSERT_EQUAL(u"=FALSE()"_ustr, aFormula);

    dispatchCommand(mxComponent, u".uno:Paste"_ustr, {});

    aFormula = pDoc->GetFormula(1, 77, 0);
    CPPUNIT_ASSERT_EQUAL(u"=FALSE()"_ustr, aFormula);

    dispatchCommand(mxComponent, u".uno:Undo"_ustr, {});

    aFormula = pDoc->GetFormula(1, 77, 0);
    CPPUNIT_ASSERT_EQUAL(u"=FALSE()"_ustr, aFormula);

    dispatchCommand(mxComponent, u".uno:Undo"_ustr, {});

    aFormula = pDoc->GetFormula(1, 77, 0);
    CPPUNIT_ASSERT_EQUAL(u""_ustr, aFormula);
    aFormula = pDoc->GetFormula(0, 77, 0);
    CPPUNIT_ASSERT_EQUAL(u""_ustr, aFormula);

    dispatchCommand(mxComponent, u".uno:Undo"_ustr, {});

    aFormula = pDoc->GetFormula(0, 77, 0);
    CPPUNIT_ASSERT_EQUAL(u"=FALSE()"_ustr, aFormula);

    // Restore previous status
    aInputOption.SetReplaceCellsWarn(bOldStatus);
    pMod->SetInputOptions(aInputOption);
}

CPPUNIT_TEST_FIXTURE(ScUiCalcTest2, testTdf148669)
{
    // Without the fix in place, this test would have failed with an assert
    createScDoc("tdf148669.xlsx");

    ScDocument* pDoc = getScDoc();

    CPPUNIT_ASSERT_MESSAGE("There should be a note", pDoc->HasNote(ScAddress(701, 0, 0)));
}

CPPUNIT_TEST_FIXTURE(ScUiCalcTest2, testTdf124778)
{
    // .uno:ShowAnnotations is a no-op under the Kit, so there is no caption state to check
    if (comphelper::COKit::isActive())
        return;

    createScDoc();
    ScDocument* pDoc = getScDoc();

    // Add a new comment
    cpo::uno::Sequence<beans::PropertyValue> aArgs
        = comphelper::InitPropertySequence({ { u"Text"_ustr, cpo::uno::Any(u"Comment"_ustr) } });
    dispatchCommand(mxComponent, u".uno:InsertAnnotation"_ustr, aArgs);

    CPPUNIT_ASSERT_MESSAGE("There should be a note on A1", pDoc->HasNote(ScAddress(0, 0, 0)));

    // Without the fix in place, this test would have crashed
    dispatchCommand(mxComponent, u".uno:ShowAnnotations"_ustr, {});

    ScPostIt* pNote = pDoc->GetNote(ScAddress(0, 0, 0));
    CPPUNIT_ASSERT(pNote);
    CPPUNIT_ASSERT_EQUAL(true, pNote->IsCaptionShown());

    dispatchCommand(mxComponent, u".uno:ShowAnnotations"_ustr, {});

    CPPUNIT_ASSERT_EQUAL(false, pNote->IsCaptionShown());
}

CPPUNIT_TEST_FIXTURE(ScUiCalcTest2, testTdf138428)
{
    createScDoc();
    ScDocShell* pDocSh = getScDocShell();

    // Add a new comment
    cpo::uno::Sequence<beans::PropertyValue> aArgs
        = comphelper::InitPropertySequence({ { u"Text"_ustr, cpo::uno::Any(u"Comment"_ustr) } });
    dispatchCommand(mxComponent, u".uno:InsertAnnotation"_ustr, aArgs);

    ScDocument* pDoc = getScDoc();
    CPPUNIT_ASSERT_MESSAGE("There should be a note on A1", pDoc->HasNote(ScAddress(0, 0, 0)));
    CPPUNIT_ASSERT_MESSAGE("There shouldn't be a note on B1", !pDoc->HasNote(ScAddress(1, 0, 0)));

    dispatchCommand(mxComponent, u".uno:Copy"_ustr, {});

    dispatchCommand(mxComponent, u".uno:GoRight"_ustr, {});
    checkCurrentCursorPosition(*pDocSh, u"B1");

    dispatchCommand(mxComponent, u".uno:Paste"_ustr, {});

    CPPUNIT_ASSERT_MESSAGE("There should be a note on A1", pDoc->HasNote(ScAddress(0, 0, 0)));
    CPPUNIT_ASSERT_MESSAGE("There should be a note on B1", pDoc->HasNote(ScAddress(1, 0, 0)));

    // Without the fix in place, this test would have crashed here
    dispatchCommand(mxComponent, u".uno:Undo"_ustr, {});

    CPPUNIT_ASSERT_MESSAGE("There should be a note on A1", pDoc->HasNote(ScAddress(0, 0, 0)));
    CPPUNIT_ASSERT_MESSAGE("There shouldn't be a note on B1", !pDoc->HasNote(ScAddress(1, 0, 0)));

    dispatchCommand(mxComponent, u".uno:Undo"_ustr, {});

    CPPUNIT_ASSERT_MESSAGE("There shouldn't be a note on A1", !pDoc->HasNote(ScAddress(0, 0, 0)));
    CPPUNIT_ASSERT_MESSAGE("There shouldn't be a note on B1", !pDoc->HasNote(ScAddress(1, 0, 0)));

    dispatchCommand(mxComponent, u".uno:Redo"_ustr, {});

    CPPUNIT_ASSERT_MESSAGE("There should be a note on A1", pDoc->HasNote(ScAddress(0, 0, 0)));
    CPPUNIT_ASSERT_MESSAGE("There shouldn't be a note on B1", !pDoc->HasNote(ScAddress(1, 0, 0)));

    dispatchCommand(mxComponent, u".uno:Redo"_ustr, {});

    CPPUNIT_ASSERT_MESSAGE("There should be a note on A1", pDoc->HasNote(ScAddress(0, 0, 0)));
    CPPUNIT_ASSERT_MESSAGE("There should be a note on B1", pDoc->HasNote(ScAddress(1, 0, 0)));
}

CPPUNIT_TEST_FIXTURE(ScUiCalcTest2, testTdf136113)
{
    createScDoc("tdf136113.xlsx");
    ScDocument* pDoc = getScDoc();

    ScDrawLayer* pDrawLayer = pDoc->GetDrawLayer();
    SdrPage* pPage = pDrawLayer->GetPage(0);
    SdrObject* pObj = pPage->GetObj(0);

    CPPUNIT_ASSERT_EQUAL(tools::Long(18142), pObj->GetSnapRect().Left());
    CPPUNIT_ASSERT_EQUAL(tools::Long(1709), pObj->GetSnapRect().Top());

    selectObjectByName(u"Arrow");

    // Move the shape up
    ScModelObj* pModelObj = comphelper::getFromUnoTunnel<ScModelObj>(mxComponent);
    pModelObj->postKeyEvent(COKitKeyEventType::DOWN, 0, awt::Key::UP);
    pModelObj->postKeyEvent(COKitKeyEventType::UP, 0, awt::Key::UP);
    Scheduler::ProcessEventsToIdle();

    CPPUNIT_ASSERT_EQUAL(tools::Long(18142), pObj->GetSnapRect().Left());
    CPPUNIT_ASSERT_EQUAL(tools::Long(1609), pObj->GetSnapRect().Top());

    // Without the fix in place, this test would have failed here
    ScDocShell* pDocSh = getScDocShell();
    CPPUNIT_ASSERT(pDocSh->IsModified());
}

CPPUNIT_TEST_FIXTURE(ScUiCalcTest2, testTdf130614)
{
    createScDoc("tdf130614.ods");
    ScDocument* pDoc = getScDoc();

    selectObjectByName(u"Object 1");

    dispatchCommand(mxComponent, u".uno:Copy"_ustr, {});

    // Open a new document
    createScDoc();
    pDoc = getScDoc();

    // Without the fix in place, this test would have crashed here
    dispatchCommand(mxComponent, u".uno:Paste"_ustr, {});

    ScDrawLayer* pDrawLayer = pDoc->GetDrawLayer();
    SdrPage* pPage = pDrawLayer->GetPage(0);
    CPPUNIT_ASSERT_EQUAL(static_cast<size_t>(1), pPage->GetObjCount());
}

CPPUNIT_TEST_FIXTURE(ScUiCalcTest2, testTdf112735)
{
    createScDoc("tdf112735.ods");
    ScDocument* pDoc = getScDoc();

    CPPUNIT_ASSERT_EQUAL(u"(empty)"_ustr, pDoc->GetString(ScAddress(1, 0, 0)));

    goToCell(u"B3"_ustr);

    dispatchCommand(mxComponent, u".uno:RecalcPivotTable"_ustr, {});

    // Without the fix in place, this test would have failed with
    // - Expected: (empty)
    // - Actual  :
    CPPUNIT_ASSERT_EQUAL(u"(empty)"_ustr, pDoc->GetString(ScAddress(1, 0, 0)));
}

CPPUNIT_TEST_FIXTURE(ScUiCalcTest2, testTdf112884)
{
    createScDoc("tdf112884.ods");
    ScDocument* pDoc = getScDoc();

    CPPUNIT_ASSERT_EQUAL(u"0.5"_ustr, pDoc->GetString(ScAddress(6, 2, 0)));
    CPPUNIT_ASSERT_EQUAL(u"0.666666666666667"_ustr, pDoc->GetString(ScAddress(6, 3, 0)));
    CPPUNIT_ASSERT_EQUAL(u"0.833333333333333"_ustr, pDoc->GetString(ScAddress(6, 4, 0)));
    CPPUNIT_ASSERT_EQUAL(u"#DIV/0!"_ustr, pDoc->GetString(ScAddress(6, 5, 0)));

    goToCell(u"G3"_ustr);

    dispatchCommand(mxComponent, u".uno:RecalcPivotTable"_ustr, {});

    // Without the fix in place, this test would have failed with
    // - Expected: #DIV/0!
    // - Actual  : 0.5
    CPPUNIT_ASSERT_EQUAL(u"#DIV/0!"_ustr, pDoc->GetString(ScAddress(6, 2, 0)));
    CPPUNIT_ASSERT_EQUAL(u"0.5"_ustr, pDoc->GetString(ScAddress(6, 3, 0)));
    CPPUNIT_ASSERT_EQUAL(u"0.666666666666667"_ustr, pDoc->GetString(ScAddress(6, 4, 0)));
    CPPUNIT_ASSERT_EQUAL(u"0.833333333333333"_ustr, pDoc->GetString(ScAddress(6, 5, 0)));
}

CPPUNIT_TEST_FIXTURE(ScUiCalcTest2, testTdf133342)
{
    createScDoc("tdf133342.ods");
    ScDocument* pDoc = getScDoc();

    CPPUNIT_ASSERT_EQUAL(u"12,35 %"_ustr, pDoc->GetString(ScAddress(0, 0, 0)));
    //Add decimals
    dispatchCommand(mxComponent, u".uno:NumberFormatIncDecimals"_ustr, {});
    //Space should preserved before percent sign
    CPPUNIT_ASSERT_EQUAL(u"12,346 %"_ustr, pDoc->GetString(ScAddress(0, 0, 0)));

    //Delete decimals
    dispatchCommand(mxComponent, u".uno:NumberFormatDecDecimals"_ustr, {});
    dispatchCommand(mxComponent, u".uno:NumberFormatDecDecimals"_ustr, {});
    dispatchCommand(mxComponent, u".uno:NumberFormatDecDecimals"_ustr, {});
    //Space should preserved before percent sign
    CPPUNIT_ASSERT_EQUAL(u"12 %"_ustr, pDoc->GetString(ScAddress(0, 0, 0)));

    dispatchCommand(mxComponent, u".uno:NumberFormatDecDecimals"_ustr, {});
    //Space should preserved before percent sign
    CPPUNIT_ASSERT_EQUAL(u"12 %"_ustr, pDoc->GetString(ScAddress(0, 0, 0)));
}

CPPUNIT_TEST_FIXTURE(ScUiCalcTest2, testTdf71339)
{
    createScDoc();
    ScDocument* pDoc = getScDoc();

    insertStringToCell(u"A2"_ustr, u"1");
    insertStringToCell(u"A3"_ustr, u"1");

    goToCell(u"A1:A3"_ustr);

    executeAutoSum();

    CPPUNIT_ASSERT_EQUAL(2.0, pDoc->GetValue(ScAddress(0, 3, 0)));

    OUString aFormula = pDoc->GetFormula(0, 3, 0);

    // Without the fix in place, this test would have failed with
    // - Expected: =SUM(A1:A3)
    // - Actual  : =SUM(A2:A3)
    CPPUNIT_ASSERT_EQUAL(u"=SUM(A1:A3)"_ustr, aFormula);
}

CPPUNIT_TEST_FIXTURE(ScUiCalcTest2, testTdf116421)
{
    createScDoc();
    ScDocument* pDoc = getScDoc();

    insertStringToCell(u"A1"_ustr, u"1");
    insertStringToCell(u"A2"_ustr, u"1");
    insertStringToCell(u"A3"_ustr, u"1");

    goToCell(u"A4"_ustr);

    executeAutoSum();

    // Without the fix in place, this test would have failed with
    // - Expected: 3
    // - Actual  : 0
    CPPUNIT_ASSERT_EQUAL(3.0, pDoc->GetValue(ScAddress(0, 3, 0)));

    OUString aFormula = pDoc->GetFormula(0, 3, 0);

    CPPUNIT_ASSERT_EQUAL(u"=SUM(A1:A3)"_ustr, aFormula);
}

CPPUNIT_TEST_FIXTURE(ScUiCalcTest2, testTdf86305)
{
    createScDoc("tdf86305.ods");
    ScDocument* pDoc = getScDoc();

    OUString aFormula = pDoc->GetFormula(1, 6, 0);
    CPPUNIT_ASSERT_EQUAL(u"{=IF(SUM(B2:B4) > 0, SUM(B2:B4*D2:D4/C2:C4), 0)}"_ustr, aFormula);
    CPPUNIT_ASSERT_EQUAL(0.0, pDoc->GetValue(ScAddress(1, 6, 0)));

    insertStringToCell(u"B3"_ustr, u"50");
    CPPUNIT_ASSERT_EQUAL(50.0, pDoc->GetValue(ScAddress(1, 2, 0)));

    aFormula = pDoc->GetFormula(1, 6, 0);

    // Without the fix in place, this test would have failed with
    // - Expected: {=IF(SUM(B2:B4) > 0, SUM(B2:B4*D2:D4/C2:C4), 0)}
    // - Actual  : {=IF(SUM(B2:B4) > 0, SUM(B2:B4*D2:D4/C2:C4), 0.175)}
    CPPUNIT_ASSERT_EQUAL(u"{=IF(SUM(B2:B4) > 0, SUM(B2:B4*D2:D4/C2:C4), 0)}"_ustr, aFormula);
    CPPUNIT_ASSERT_EQUAL(0.175, pDoc->GetValue(ScAddress(1, 6, 0)));
}

CPPUNIT_TEST_FIXTURE(ScUiCalcTest2, testTdf81351)
{
    createScDoc("tdf81351.ods");
    ScDocument* pDoc = getScDoc();

    CPPUNIT_ASSERT_EQUAL(u".uno:Paste"_ustr, pDoc->GetString(ScAddress(0, 1, 0)));
    CPPUNIT_ASSERT_EQUAL(u".uno:Bold"_ustr, pDoc->GetString(ScAddress(0, 2, 0)));
    CPPUNIT_ASSERT_EQUAL(u".uno:Save"_ustr, pDoc->GetString(ScAddress(0, 3, 0)));
    CPPUNIT_ASSERT_EQUAL(u".uno:Undo"_ustr, pDoc->GetString(ScAddress(0, 4, 0)));

    goToCell(u"A1:F5"_ustr);

    dispatchCommand(mxComponent, u".uno:SortAscending"_ustr, {});
    dispatchCommand(mxComponent, u".uno:GoDown"_ustr, {});

    // Without the fix in place, this test would have crashed
    CPPUNIT_ASSERT_EQUAL(u".uno:Bold"_ustr, pDoc->GetString(ScAddress(0, 1, 0)));
    CPPUNIT_ASSERT_EQUAL(u".uno:Paste"_ustr, pDoc->GetString(ScAddress(0, 2, 0)));
    CPPUNIT_ASSERT_EQUAL(u".uno:Save"_ustr, pDoc->GetString(ScAddress(0, 3, 0)));
    CPPUNIT_ASSERT_EQUAL(u".uno:Undo"_ustr, pDoc->GetString(ScAddress(0, 4, 0)));

    dispatchCommand(mxComponent, u".uno:Undo"_ustr, {});

    CPPUNIT_ASSERT_EQUAL(u".uno:Paste"_ustr, pDoc->GetString(ScAddress(0, 1, 0)));
    CPPUNIT_ASSERT_EQUAL(u".uno:Bold"_ustr, pDoc->GetString(ScAddress(0, 2, 0)));
    CPPUNIT_ASSERT_EQUAL(u".uno:Save"_ustr, pDoc->GetString(ScAddress(0, 3, 0)));
    CPPUNIT_ASSERT_EQUAL(u".uno:Undo"_ustr, pDoc->GetString(ScAddress(0, 4, 0)));

    dispatchCommand(mxComponent, u".uno:Redo"_ustr, {});

    CPPUNIT_ASSERT_EQUAL(u".uno:Bold"_ustr, pDoc->GetString(ScAddress(0, 1, 0)));
    CPPUNIT_ASSERT_EQUAL(u".uno:Paste"_ustr, pDoc->GetString(ScAddress(0, 2, 0)));
    CPPUNIT_ASSERT_EQUAL(u".uno:Save"_ustr, pDoc->GetString(ScAddress(0, 3, 0)));
    CPPUNIT_ASSERT_EQUAL(u".uno:Undo"_ustr, pDoc->GetString(ScAddress(0, 4, 0)));

    dispatchCommand(mxComponent, u".uno:Undo"_ustr, {});

    CPPUNIT_ASSERT_EQUAL(u".uno:Paste"_ustr, pDoc->GetString(ScAddress(0, 1, 0)));
    CPPUNIT_ASSERT_EQUAL(u".uno:Bold"_ustr, pDoc->GetString(ScAddress(0, 2, 0)));
    CPPUNIT_ASSERT_EQUAL(u".uno:Save"_ustr, pDoc->GetString(ScAddress(0, 3, 0)));
    CPPUNIT_ASSERT_EQUAL(u".uno:Undo"_ustr, pDoc->GetString(ScAddress(0, 4, 0)));

    goToCell(u"A1:F5"_ustr);

    dispatchCommand(mxComponent, u".uno:SortDescending"_ustr, {});
    dispatchCommand(mxComponent, u".uno:GoDown"_ustr, {});

    // Without the fix in place, this test would have crashed
    CPPUNIT_ASSERT_EQUAL(u".uno:Undo"_ustr, pDoc->GetString(ScAddress(0, 1, 0)));
    CPPUNIT_ASSERT_EQUAL(u".uno:Save"_ustr, pDoc->GetString(ScAddress(0, 2, 0)));
    CPPUNIT_ASSERT_EQUAL(u".uno:Paste"_ustr, pDoc->GetString(ScAddress(0, 3, 0)));
    CPPUNIT_ASSERT_EQUAL(u".uno:Bold"_ustr, pDoc->GetString(ScAddress(0, 4, 0)));

    dispatchCommand(mxComponent, u".uno:Undo"_ustr, {});

    CPPUNIT_ASSERT_EQUAL(u".uno:Paste"_ustr, pDoc->GetString(ScAddress(0, 1, 0)));
    CPPUNIT_ASSERT_EQUAL(u".uno:Bold"_ustr, pDoc->GetString(ScAddress(0, 2, 0)));
    CPPUNIT_ASSERT_EQUAL(u".uno:Save"_ustr, pDoc->GetString(ScAddress(0, 3, 0)));
    CPPUNIT_ASSERT_EQUAL(u".uno:Undo"_ustr, pDoc->GetString(ScAddress(0, 4, 0)));

    dispatchCommand(mxComponent, u".uno:Redo"_ustr, {});

    CPPUNIT_ASSERT_EQUAL(u".uno:Undo"_ustr, pDoc->GetString(ScAddress(0, 1, 0)));
    CPPUNIT_ASSERT_EQUAL(u".uno:Save"_ustr, pDoc->GetString(ScAddress(0, 2, 0)));
    CPPUNIT_ASSERT_EQUAL(u".uno:Paste"_ustr, pDoc->GetString(ScAddress(0, 3, 0)));
    CPPUNIT_ASSERT_EQUAL(u".uno:Bold"_ustr, pDoc->GetString(ScAddress(0, 4, 0)));
}

CPPUNIT_TEST_FIXTURE(ScUiCalcTest2, testTdf123202)
{
    createScDoc();
    ScDocument* pDoc = getScDoc();

    insertStringToCell(u"A1"_ustr, u"1");
    insertStringToCell(u"A2"_ustr, u"2");
    insertStringToCell(u"A3"_ustr, u"3");
    insertStringToCell(u"A4"_ustr, u"4");

    goToCell(u"A3"_ustr);

    dispatchCommand(mxComponent, u".uno:HideRow"_ustr, {});

    goToCell(u"A1:A4"_ustr);

    dispatchCommand(mxComponent, u".uno:SortDescending"_ustr, {});

    CPPUNIT_ASSERT_EQUAL(u"4"_ustr, pDoc->GetString(ScAddress(0, 0, 0)));
    CPPUNIT_ASSERT_EQUAL(u"3"_ustr, pDoc->GetString(ScAddress(0, 1, 0)));
    CPPUNIT_ASSERT_EQUAL(u"2"_ustr, pDoc->GetString(ScAddress(0, 2, 0)));
    CPPUNIT_ASSERT_EQUAL(u"1"_ustr, pDoc->GetString(ScAddress(0, 3, 0)));

    // This failed, if the "3" is visible.
    CPPUNIT_ASSERT(pDoc->RowHidden(1, 0));
    CPPUNIT_ASSERT(!pDoc->RowHidden(2, 0));

    dispatchCommand(mxComponent, u".uno:Undo"_ustr, {});

    CPPUNIT_ASSERT_EQUAL(u"1"_ustr, pDoc->GetString(ScAddress(0, 0, 0)));
    CPPUNIT_ASSERT_EQUAL(u"2"_ustr, pDoc->GetString(ScAddress(0, 1, 0)));
    CPPUNIT_ASSERT_EQUAL(u"3"_ustr, pDoc->GetString(ScAddress(0, 2, 0)));
    CPPUNIT_ASSERT_EQUAL(u"4"_ustr, pDoc->GetString(ScAddress(0, 3, 0)));

    CPPUNIT_ASSERT(!pDoc->RowHidden(1, 0));
    CPPUNIT_ASSERT(pDoc->RowHidden(2, 0));
}

CPPUNIT_TEST_FIXTURE(ScUiCalcTest2, testTdf134675)
{
    createScDoc();
    ScDocument* pDoc = getScDoc();
    insertStringToCell(u"A1"_ustr, u"A");

    // Select column A
    goToCell(u"A:A"_ustr);

    dispatchCommand(mxComponent, u".uno:Copy"_ustr, {});

    // Select column B to Z
    goToCell(u"B:Z"_ustr);

    dispatchCommand(mxComponent, u".uno:Paste"_ustr, {});

    for (size_t i = 1; i < 24; ++i)
    {
        // Without the fix in place, this test would have failed here with
        // - Expected: A
        // - Actual  :
        CPPUNIT_ASSERT_EQUAL(u"A"_ustr, pDoc->GetString(ScAddress(i, 0, 0)));
    }
}

CPPUNIT_TEST_FIXTURE(ScUiCalcTest2, testTdf116215)
{
    createScDoc();
    ScDocument* pDoc = getScDoc();
    insertStringToCell(u"A1"_ustr, u"1");
    insertStringToCell(u"A2"_ustr, u"1");
    insertStringToCell(u"B1"_ustr, u"1");
    insertStringToCell(u"B2"_ustr, u"1");
    goToCell(u"A1:C3"_ustr);

    executeAutoSum();

    CPPUNIT_ASSERT_EQUAL(2.0, pDoc->GetValue(ScAddress(0, 2, 0)));
    OUString aFormula = pDoc->GetFormula(0, 2, 0);
    CPPUNIT_ASSERT_EQUAL(u"=SUM(A1:A2)"_ustr, aFormula);

    // Without the fix in place, this test would have failed with
    // - Expected: 2
    // - Actual  : 4
    CPPUNIT_ASSERT_EQUAL(2.0, pDoc->GetValue(ScAddress(1, 2, 0)));
    aFormula = pDoc->GetFormula(1, 2, 0);
    CPPUNIT_ASSERT_EQUAL(u"=SUM(B1:B2)"_ustr, aFormula);

    CPPUNIT_ASSERT_EQUAL(2.0, pDoc->GetValue(ScAddress(2, 0, 0)));
    aFormula = pDoc->GetFormula(2, 0, 0);
    CPPUNIT_ASSERT_EQUAL(u"=SUM(A1:B1)"_ustr, aFormula);

    CPPUNIT_ASSERT_EQUAL(2.0, pDoc->GetValue(ScAddress(2, 1, 0)));
    aFormula = pDoc->GetFormula(2, 1, 0);
    CPPUNIT_ASSERT_EQUAL(u"=SUM(A2:B2)"_ustr, aFormula);
}

CPPUNIT_TEST_FIXTURE(ScUiCalcTest2, testTdf99913)
{
    createScDoc("tdf99913.xlsx");
    ScDocument* pDoc = getScDoc();

    CPPUNIT_ASSERT(pDoc->RowFiltered(2, 0));
}

CPPUNIT_TEST_FIXTURE(ScUiCalcTest2, testTdf126540_GridToggleModifiesTheDocument)
{
    createScDoc("tdf99913.xlsx");

    // Toggling the grid of a sheet, must set the document modified state
    ScDocShell* pDocSh = getScDocShell();
    CPPUNIT_ASSERT(!pDocSh->IsModified());
    dispatchCommand(mxComponent, u".uno:ToggleSheetGrid"_ustr, {});
    CPPUNIT_ASSERT(pDocSh->IsModified());
}

CPPUNIT_TEST_FIXTURE(ScUiCalcTest2, testTdf118983)
{
    createScDoc("tdf118983.ods");
    ScDocument* pDoc = getScDoc();

    cpo::uno::Reference<css::sheet::XGlobalSheetSettings> xGlobalSheetSettings
        = css::sheet::GlobalSheetSettings::create(::comphelper::getProcessComponentContext());
    bool bOldValue = xGlobalSheetSettings->getExpandReferences();

    xGlobalSheetSettings->setExpandReferences(true);

    const ScRangeData* pRD = pDoc->GetRangeName().findByUpperName(u"TEST"_ustr);
    CPPUNIT_ASSERT(pRD);
    CPPUNIT_ASSERT_EQUAL(u"$Test.$A$3:$D$7"_ustr, pRD->GetSymbol());

    //Select columns E to G
    goToCell(u"E:G"_ustr);

    dispatchCommand(mxComponent, u".uno:InsertColumnsBefore"_ustr, {});

    // Without the fix in place, this test would have failed with
    // - Expected: $Test.$A$3:$D$7
    // - Actual  : $Test.$A$3:$G$7
    CPPUNIT_ASSERT_EQUAL(u"$Test.$A$3:$D$7"_ustr, pRD->GetSymbol());

    xGlobalSheetSettings->setExpandReferences(bOldValue);
}

CPPUNIT_TEST_FIXTURE(ScUiCalcTest2, testTdf107952)
{
    createScDoc();
    ScDocShell* pDocSh = getScDocShell();

    insertStringToCell(u"B1"_ustr, u"=SUM(A1:A2)");

    goToCell(u"D10"_ustr);

    dispatchCommand(mxComponent, u".uno:Undo"_ustr, {});

    // Without the fix in place, this test would have failed with
    // - Expected: 1
    // - Actual  : 3
    // - Incorrect Column in position B1
    checkCurrentCursorPosition(*pDocSh, u"B1");

    goToCell(u"D10"_ustr);

    dispatchCommand(mxComponent, u".uno:Redo"_ustr, {});

    checkCurrentCursorPosition(*pDocSh, u"B1");
}

CPPUNIT_TEST_FIXTURE(ScUiCalcTest2, testTdf150766)
{
    createScDoc("tdf150766.ods");
    ScDocument* pDoc = getScDoc();

    goToCell(u"A3:C6"_ustr);

    dispatchCommand(mxComponent, u".uno:SortDescending"_ustr, {});

    insertStringToCell(u"B3"_ustr, u"10");

    CPPUNIT_ASSERT_EQUAL(12.0, pDoc->GetValue(ScAddress(2, 2, 0)));
    CPPUNIT_ASSERT_EQUAL(13.0, pDoc->GetValue(ScAddress(2, 3, 0)));
    CPPUNIT_ASSERT_EQUAL(14.0, pDoc->GetValue(ScAddress(2, 4, 0)));
    CPPUNIT_ASSERT_EQUAL(15.0, pDoc->GetValue(ScAddress(2, 5, 0)));

    // Without the fix in place, this test would have failed with
    // - Expected: 16
    // - Actual  : 7
    CPPUNIT_ASSERT_EQUAL(16.0, pDoc->GetValue(ScAddress(2, 6, 0)));
    CPPUNIT_ASSERT_EQUAL(17.0, pDoc->GetValue(ScAddress(2, 7, 0)));
    CPPUNIT_ASSERT_EQUAL(18.0, pDoc->GetValue(ScAddress(2, 8, 0)));
}

CPPUNIT_TEST_FIXTURE(ScUiCalcTest2, testTdf144022)
{
    createScDoc("tdf144022.ods");
    ScDocument* pDoc = getScDoc();

    goToCell(u"A5:B79"_ustr);

    dispatchCommand(mxComponent, u".uno:Copy"_ustr, {});

    goToCell(u"D5"_ustr);

    //Without the fix in place, this test would have crashed
    dispatchCommand(mxComponent, u".uno:PasteTransposed"_ustr, {});

    for (size_t i = 3; i < 76; ++i)
    {
        OUString sExpected = "A" + OUString::number(i + 2);
        CPPUNIT_ASSERT_EQUAL(sExpected, pDoc->GetString(ScAddress(i, 4, 0)));
    }
}

CPPUNIT_TEST_FIXTURE(ScUiCalcTest2, testTdf99386)
{
    createScDoc();
    ScDocument* pDoc = getScDoc();

    insertStringToCell(u"B1"_ustr, u"This");
    insertStringToCell(u"B2"_ustr, u"=B1");

    goToCell(u"A1:B1"_ustr);

    dispatchCommand(mxComponent, u".uno:ToggleMergeCells"_ustr, {});

    CPPUNIT_ASSERT_EQUAL(u"0"_ustr, pDoc->GetString(ScAddress(1, 1, 0)));

    dispatchCommand(mxComponent, u".uno:Undo"_ustr, {});

    CPPUNIT_ASSERT_EQUAL(u"This"_ustr, pDoc->GetString(ScAddress(1, 0, 0)));

    // Without the fix in place, this test would have failed with
    // - Expected: This
    // - Actual  : 0
    CPPUNIT_ASSERT_EQUAL(u"This"_ustr, pDoc->GetString(ScAddress(1, 1, 0)));
}

CPPUNIT_TEST_FIXTURE(ScUiCalcTest2, testTdf149378)
{
    // An array-returning formula lands as a dynamic-array master with no
    // {} wrapping in the formula text.

    createScDoc();
    requestKitRowColumnHeaders();
    ScDocument* pDoc = getScDoc();

    auto checkDynamic = [pDoc](SCCOL nCol, SCROW nRow) {
        ScFormulaCell* pCell = pDoc->GetFormulaCell(ScAddress(nCol, nRow, 0));
        CPPUNIT_ASSERT(pCell);
        CPPUNIT_ASSERT(pCell->IsDynamicArrayMaster());
        CPPUNIT_ASSERT_EQUAL(ScMatrixMode::Formula, pCell->GetMatrixFlag());
    };

    insertStringToCell(u"A1"_ustr, u"=MINVERSE(A1:C3)");
    CPPUNIT_ASSERT_EQUAL(u"=MINVERSE(A1:C3)"_ustr, pDoc->GetFormula(0, 0, 0));
    checkDynamic(0, 0);

    insertStringToCell(u"B1"_ustr, u"={1;2}");
    CPPUNIT_ASSERT_EQUAL(u"={1;2}"_ustr, pDoc->GetFormula(1, 0, 0));
    checkDynamic(1, 0);

    insertStringToCell(u"C1"_ustr, u"={1;2}+3");
    CPPUNIT_ASSERT_EQUAL(u"={1;2}+3"_ustr, pDoc->GetFormula(2, 0, 0));
    checkDynamic(2, 0);

    insertStringToCell(u"D1"_ustr, u"={1;2}+{3;4}");
    CPPUNIT_ASSERT_EQUAL(u"={1;2}+{3;4}"_ustr, pDoc->GetFormula(3, 0, 0));
    checkDynamic(3, 0);

    insertStringToCell(u"E1"_ustr, u"={1;2}+A1");
    CPPUNIT_ASSERT_EQUAL(u"={1;2}+A1"_ustr, pDoc->GetFormula(4, 0, 0));
    checkDynamic(4, 0);

    insertStringToCell(u"F1"_ustr, u"={1;2}+A1:A2");
    CPPUNIT_ASSERT_EQUAL(u"={1;2}+A1:A2"_ustr, pDoc->GetFormula(5, 0, 0));

    insertStringToCell(u"G1"_ustr, u"=SUM(MUNIT(3))");
    CPPUNIT_ASSERT_EQUAL(u"=SUM(MUNIT(3))"_ustr, pDoc->GetFormula(6, 0, 0));

    insertStringToCell(u"H1"_ustr, u"=SUM({1;2})");
    CPPUNIT_ASSERT_EQUAL(u"=SUM({1;2})"_ustr, pDoc->GetFormula(7, 0, 0));

    insertStringToCell(u"I1"_ustr, u"=ABS({-1;-2})");
    CPPUNIT_ASSERT_EQUAL(u"=ABS({-1;-2})"_ustr, pDoc->GetFormula(8, 0, 0));
    checkDynamic(8, 0);

    insertStringToCell(u"J1"_ustr, u"=A1:A2");
    CPPUNIT_ASSERT_EQUAL(u"=A1:A2"_ustr, pDoc->GetFormula(9, 0, 0));
    checkDynamic(9, 0);
}

CPPUNIT_TEST_FIXTURE(ScUiCalcTest2, testBinaryRangeAdditionSpills)
{
    // Typing =A2:A5+B2:B5 without Ctrl+Shift+Enter should make the cell a
    // dynamic-array master and spill the result into C1:C4.

    createScDoc();
    requestKitRowColumnHeaders();
    ScDocument* pDoc = getScDoc();

    insertStringToCell(u"A2"_ustr, u"1");
    insertStringToCell(u"A3"_ustr, u"2");
    insertStringToCell(u"A4"_ustr, u"3");
    insertStringToCell(u"A5"_ustr, u"4");
    insertStringToCell(u"B2"_ustr, u"10");
    insertStringToCell(u"B3"_ustr, u"20");
    insertStringToCell(u"B4"_ustr, u"30");
    insertStringToCell(u"B5"_ustr, u"40");

    insertStringToCell(u"C1"_ustr, u"=A2:A5+B2:B5");

    ScFormulaCell* pCell = pDoc->GetFormulaCell(ScAddress(2, 0, 0));
    CPPUNIT_ASSERT(pCell);
    CPPUNIT_ASSERT(pCell->IsDynamicArrayMaster());
    CPPUNIT_ASSERT_EQUAL(ScMatrixMode::Formula, pCell->GetMatrixFlag());

    SCCOL nCols = 0;
    SCROW nRows = 0;
    pCell->GetMatColsRows(nCols, nRows);
    CPPUNIT_ASSERT_EQUAL(SCCOL(1), nCols);
    CPPUNIT_ASSERT_EQUAL(SCROW(4), nRows);

    CPPUNIT_ASSERT_EQUAL(11.0, pDoc->GetValue(ScAddress(2, 0, 0)));
    CPPUNIT_ASSERT_EQUAL(22.0, pDoc->GetValue(ScAddress(2, 1, 0)));
    CPPUNIT_ASSERT_EQUAL(33.0, pDoc->GetValue(ScAddress(2, 2, 0)));
    CPPUNIT_ASSERT_EQUAL(44.0, pDoc->GetValue(ScAddress(2, 3, 0)));
}

CPPUNIT_TEST_FIXTURE(ScUiCalcTest2, testChainedRangeAdditionSpills)
{
    // A chain of binary additions over the same multi-cell range spills,
    // even when the cell sits inside the source row span.

    createScDoc();
    requestKitRowColumnHeaders();
    ScDocument* pDoc = getScDoc();

    insertStringToCell(u"A1"_ustr, u"1");
    insertStringToCell(u"A2"_ustr, u"2");
    insertStringToCell(u"A3"_ustr, u"3");
    insertStringToCell(u"A4"_ustr, u"4");

    insertStringToCell(u"D2"_ustr, u"=A1:A4 + A1:A4 + A1:A4 + A1:A4 + A1:A4");

    ScFormulaCell* pCell = pDoc->GetFormulaCell(ScAddress(3, 1, 0));
    CPPUNIT_ASSERT(pCell);
    CPPUNIT_ASSERT(pCell->IsDynamicArrayMaster());
    CPPUNIT_ASSERT_EQUAL(ScMatrixMode::Formula, pCell->GetMatrixFlag());

    SCCOL nCols = 0;
    SCROW nRows = 0;
    pCell->GetMatColsRows(nCols, nRows);
    CPPUNIT_ASSERT_EQUAL(SCCOL(1), nCols);
    CPPUNIT_ASSERT_EQUAL(SCROW(4), nRows);

    CPPUNIT_ASSERT_EQUAL(5.0, pDoc->GetValue(ScAddress(3, 1, 0)));
    CPPUNIT_ASSERT_EQUAL(10.0, pDoc->GetValue(ScAddress(3, 2, 0)));
    CPPUNIT_ASSERT_EQUAL(15.0, pDoc->GetValue(ScAddress(3, 3, 0)));
    CPPUNIT_ASSERT_EQUAL(20.0, pDoc->GetValue(ScAddress(3, 4, 0)));
}

CPPUNIT_TEST_FIXTURE(ScUiCalcTest2, testIfWithRangeBranchesSpills)
{
    // An IF whose true and false branches are multi-cell ranges has
    // an array-shaped result. The cell promotes to a dynamic-array
    // master and spills the chosen branch.

    createScDoc();
    requestKitRowColumnHeaders();
    ScDocument* pDoc = getScDoc();

    insertStringToCell(u"A1"_ustr, u"1");
    insertStringToCell(u"B1"_ustr, u"10");
    insertStringToCell(u"B2"_ustr, u"20");
    insertStringToCell(u"B3"_ustr, u"30");
    insertStringToCell(u"B4"_ustr, u"40");
    insertStringToCell(u"C1"_ustr, u"100");
    insertStringToCell(u"C2"_ustr, u"200");
    insertStringToCell(u"C3"_ustr, u"300");
    insertStringToCell(u"C4"_ustr, u"400");

    insertStringToCell(u"D1"_ustr, u"=IF(A1>0,B1:B4,C1:C4)");

    ScFormulaCell* pCell = pDoc->GetFormulaCell(ScAddress(3, 0, 0));
    CPPUNIT_ASSERT(pCell);
    CPPUNIT_ASSERT(pCell->IsDynamicArrayMaster());
    CPPUNIT_ASSERT_EQUAL(ScMatrixMode::Formula, pCell->GetMatrixFlag());

    // A1 is 1 so the true branch wins. The B column spills into D1:D4.
    CPPUNIT_ASSERT_EQUAL(10.0, pDoc->GetValue(ScAddress(3, 0, 0)));
    CPPUNIT_ASSERT_EQUAL(20.0, pDoc->GetValue(ScAddress(3, 1, 0)));
    CPPUNIT_ASSERT_EQUAL(30.0, pDoc->GetValue(ScAddress(3, 2, 0)));
    CPPUNIT_ASSERT_EQUAL(40.0, pDoc->GetValue(ScAddress(3, 3, 0)));
}

CPPUNIT_TEST_FIXTURE(ScUiCalcTest2, testRangeTimesScalarSpills)
{
    // A binary op other than addition still triggers the array-intent
    // walk. The cell sits at B2 inside the row span of A1:A4 so the
    // compile-time implicit-intersection skip is exercised as well.

    createScDoc();
    requestKitRowColumnHeaders();
    ScDocument* pDoc = getScDoc();

    insertStringToCell(u"A1"_ustr, u"1");
    insertStringToCell(u"A2"_ustr, u"2");
    insertStringToCell(u"A3"_ustr, u"3");
    insertStringToCell(u"A4"_ustr, u"4");

    insertStringToCell(u"B2"_ustr, u"=A1:A4*2");

    ScFormulaCell* pCell = pDoc->GetFormulaCell(ScAddress(1, 1, 0));
    CPPUNIT_ASSERT(pCell);
    CPPUNIT_ASSERT(pCell->IsDynamicArrayMaster());
    CPPUNIT_ASSERT_EQUAL(ScMatrixMode::Formula, pCell->GetMatrixFlag());

    CPPUNIT_ASSERT_EQUAL(2.0, pDoc->GetValue(ScAddress(1, 1, 0)));
    CPPUNIT_ASSERT_EQUAL(4.0, pDoc->GetValue(ScAddress(1, 2, 0)));
    CPPUNIT_ASSERT_EQUAL(6.0, pDoc->GetValue(ScAddress(1, 3, 0)));
    CPPUNIT_ASSERT_EQUAL(8.0, pDoc->GetValue(ScAddress(1, 4, 0)));
}

CPPUNIT_TEST_FIXTURE(ScUiCalcTest2, testSumOfRangeStaysScalar)
{
    // A function that reduces an array to a scalar must not promote
    // its cell, even when the argument is a multi-cell range. The walk
    // pops the range push, recognises SUM as a non-array-returning
    // function, and leaves a scalar on the stack.

    createScDoc();
    ScDocument* pDoc = getScDoc();

    insertStringToCell(u"A1"_ustr, u"1");
    insertStringToCell(u"A2"_ustr, u"2");
    insertStringToCell(u"A3"_ustr, u"3");
    insertStringToCell(u"A4"_ustr, u"4");

    insertStringToCell(u"B1"_ustr, u"=SUM(A1:A4)");

    ScFormulaCell* pCell = pDoc->GetFormulaCell(ScAddress(1, 0, 0));
    CPPUNIT_ASSERT(pCell);
    CPPUNIT_ASSERT(!pCell->IsDynamicArrayMaster());
    CPPUNIT_ASSERT_EQUAL(ScMatrixMode::NONE, pCell->GetMatrixFlag());

    CPPUNIT_ASSERT_EQUAL(10.0, pDoc->GetValue(ScAddress(1, 0, 0)));
}

CPPUNIT_TEST_FIXTURE(ScUiCalcTest2, testAtOperatorOnOperandsControlsSpill)
{
    // @ on every operand keeps the cell scalar. @ on only one still
    // lets the other spill.

    createScDoc();
    requestKitRowColumnHeaders();
    ScDocument* pDoc = getScDoc();

    insertStringToCell(u"A1"_ustr, u"1");
    insertStringToCell(u"A2"_ustr, u"2");
    insertStringToCell(u"A3"_ustr, u"3");
    insertStringToCell(u"A4"_ustr, u"4");
    insertStringToCell(u"B1"_ustr, u"10");
    insertStringToCell(u"B2"_ustr, u"20");
    insertStringToCell(u"B3"_ustr, u"30");
    insertStringToCell(u"B4"_ustr, u"40");

    // @ on both operands keeps the result scalar.
    insertStringToCell(u"C1"_ustr, u"=@A1:A4 + @B1:B4");
    ScFormulaCell* pBoth = pDoc->GetFormulaCell(ScAddress(2, 0, 0));
    CPPUNIT_ASSERT(pBoth);
    CPPUNIT_ASSERT(!pBoth->IsDynamicArrayMaster());
    CPPUNIT_ASSERT_EQUAL(ScMatrixMode::NONE, pBoth->GetMatrixFlag());
    CPPUNIT_ASSERT_EQUAL(11.0, pDoc->GetValue(ScAddress(2, 0, 0)));
    CPPUNIT_ASSERT_EQUAL(CELLTYPE_NONE, pDoc->GetCellType(ScAddress(2, 1, 0)));

    // @ on the first operand only. The second operand stays a range,
    // so the binary + still produces an array result.
    insertStringToCell(u"D1"_ustr, u"=@A1:A4 + B1:B4");
    ScFormulaCell* pFirst = pDoc->GetFormulaCell(ScAddress(3, 0, 0));
    CPPUNIT_ASSERT(pFirst);
    CPPUNIT_ASSERT(pFirst->IsDynamicArrayMaster());
    CPPUNIT_ASSERT_EQUAL(ScMatrixMode::Formula, pFirst->GetMatrixFlag());
    CPPUNIT_ASSERT_EQUAL(11.0, pDoc->GetValue(ScAddress(3, 0, 0)));
    CPPUNIT_ASSERT_EQUAL(21.0, pDoc->GetValue(ScAddress(3, 1, 0)));
    CPPUNIT_ASSERT_EQUAL(31.0, pDoc->GetValue(ScAddress(3, 2, 0)));
    CPPUNIT_ASSERT_EQUAL(41.0, pDoc->GetValue(ScAddress(3, 3, 0)));

    // @ on the second operand only. Same outcome.
    insertStringToCell(u"E1"_ustr, u"=A1:A4 + @B1:B4");
    ScFormulaCell* pSecond = pDoc->GetFormulaCell(ScAddress(4, 0, 0));
    CPPUNIT_ASSERT(pSecond);
    CPPUNIT_ASSERT(pSecond->IsDynamicArrayMaster());
    CPPUNIT_ASSERT_EQUAL(ScMatrixMode::Formula, pSecond->GetMatrixFlag());
    CPPUNIT_ASSERT_EQUAL(11.0, pDoc->GetValue(ScAddress(4, 0, 0)));
    CPPUNIT_ASSERT_EQUAL(12.0, pDoc->GetValue(ScAddress(4, 1, 0)));
    CPPUNIT_ASSERT_EQUAL(13.0, pDoc->GetValue(ScAddress(4, 2, 0)));
    CPPUNIT_ASSERT_EQUAL(14.0, pDoc->GetValue(ScAddress(4, 3, 0)));
}

CPPUNIT_TEST_FIXTURE(ScUiCalcTest2, testTdf152014)
{
    createScDoc();

    insertStringToCell(u"A1"_ustr, u"=MATCH(1,A2,0)");
    insertStringToCell(u"A2"_ustr, u"1");

    ScDocument* pDoc = getScDoc();
    CPPUNIT_ASSERT_EQUAL(u"1"_ustr, pDoc->GetString(ScAddress(0, 0, 0)));

    goToCell(u"A1"_ustr);

    dispatchCommand(mxComponent, u".uno:Copy"_ustr, {});

    // Create a second document
    mxComponent2 = loadFromDesktop(u"private:factory/scalc"_ustr);

    uno::Reference<frame::XFrames> xFrames = mxDesktop->getFrames();
    CPPUNIT_ASSERT_EQUAL(static_cast<sal_Int32>(2), xFrames->getCount());

    shareClipboard(mxComponent, mxComponent2); // for Kit case
    dispatchCommand(mxComponent2, u".uno:Paste"_ustr, {});

    ScModelObj* pModelObj2 = comphelper::getFromUnoTunnel<ScModelObj>(mxComponent2);
    CPPUNIT_ASSERT(pModelObj2);
    ScDocument* pDoc2 = pModelObj2->GetDocument();

    // Without the fix in place, this test would have failed with
    // - Expected: #N/A
    // - Actual  : 1
    CPPUNIT_ASSERT_EQUAL(u"#N/A"_ustr, pDoc2->GetString(ScAddress(0, 0, 0)));
}

CPPUNIT_TEST_FIXTURE(ScUiCalcTest2, testTdf156286)
{
    createScDoc("tdf156286.ods");
    ScDocument* pDoc = getScDoc();

    dispatchCommand(mxComponent, u".uno:SelectAll"_ustr, {});

    // Without the fix in place, this test would have crash here
    dispatchCommand(mxComponent, u".uno:DeleteColumns"_ustr, {});

    CPPUNIT_ASSERT_EQUAL(u""_ustr, pDoc->GetString(ScAddress(12, 2, 0)));

    dispatchCommand(mxComponent, u".uno:Undo"_ustr, {});

    CPPUNIT_ASSERT_EQUAL(u"xxxxxxxxxxxx"_ustr, pDoc->GetString(ScAddress(12, 2, 0)));
}

CPPUNIT_TEST_FIXTURE(ScUiCalcTest2, testTdf126926)
{
    createScDoc();
    ScDocument* pDoc = getScDoc();

    insertStringToCell(u"A1"_ustr, u"1");
    insertStringToCell(u"A2"_ustr, u"2");
    insertStringToCell(u"B1"_ustr, u"3");
    insertStringToCell(u"B2"_ustr, u"4");

    ScDBData* pDBData = new ScDBData(u"testDB"_ustr, 0, 0, 0, 1, 1);
    bool bInserted
        = pDoc->GetDBCollection()->getNamedDBs().insert(std::unique_ptr<ScDBData>(pDBData));
    CPPUNIT_ASSERT(bInserted);

    goToCell(u"A1:B1"_ustr);

    dispatchCommand(mxComponent, u".uno:DeleteColumns"_ustr, {});

    ScDBCollection* pDBs = pDoc->GetDBCollection();
    CPPUNIT_ASSERT(pDBs->empty());
}

CPPUNIT_TEST_FIXTURE(ScUiCalcTest2, testCrossDocCutPasteTableUndoable)
{
    // Cutting a named table from one document and pasting it into another that
    // has no database ranges adds a range to the destination. Undoing the paste
    // must drop it again rather than leave it orphaned over the now-empty cells.
    createScDoc();
    ScDocument* pDoc = getScDoc();

    insertStringToCell(u"A1"_ustr, u"a");
    insertStringToCell(u"B1"_ustr, u"b");
    insertStringToCell(u"A2"_ustr, u"c");
    insertStringToCell(u"B2"_ustr, u"d");

    // A named table over A1:B2.
    ScDBData* pDBData = new ScDBData(u"MyTable"_ustr, 0, 0, 0, 1, 1, true, true);
    CPPUNIT_ASSERT(
        pDoc->GetDBCollection()->getNamedDBs().insert(std::unique_ptr<ScDBData>(pDBData)));

    // Cut the whole table.
    goToCell(u"A1:B2"_ustr);
    dispatchCommand(mxComponent, u".uno:Cut"_ustr, {});

    // A second, empty document that owns no database ranges.
    mxComponent2 = loadFromDesktop(u"private:factory/scalc"_ustr);
    ScModelObj* pModelObj2 = comphelper::getFromUnoTunnel<ScModelObj>(mxComponent2);
    CPPUNIT_ASSERT(pModelObj2);
    ScDocument* pDoc2 = pModelObj2->GetDocument();
    CPPUNIT_ASSERT(pDoc2->GetDBCollection()->getNamedDBs().empty());

    // Pasting into the second document recreates MyTable there.
    shareClipboard(mxComponent, mxComponent2); // for Kit case
    dispatchCommand(mxComponent2, u".uno:Paste"_ustr, {});
    CPPUNIT_ASSERT_MESSAGE(
        "paste should have recreated the table in the destination",
        pDoc2->GetDBCollection()->getNamedDBs().findByUpperName(u"MYTABLE"_ustr));

    // Undo must drop the range the paste added.
    dispatchCommand(mxComponent2, u".uno:Undo"_ustr, {});
    CPPUNIT_ASSERT_MESSAGE("undo of a cut-paste must drop the table it added",
                           pDoc2->GetDBCollection()->getNamedDBs().empty());
}

CPPUNIT_TEST_FIXTURE(ScUiCalcTest2, testUnallocatedColumnsAttributes)
{
    createScDoc();
    ScDocument* pDoc = getScDoc();

    CPPUNIT_ASSERT_EQUAL(INITIALCOLCOUNT, pDoc->GetAllocatedColumnsCount(0));

    // Except for first 1 cell make the entire first row bold.
    assert(INITIALCOLCOUNT >= 1);
    goToCell("B1:" + pDoc->MaxColAsString() + "1");
    dispatchCommand(mxComponent, u".uno:Bold"_ustr, {});

    // That shouldn't need allocating more columns, just changing the default attribute.
    CPPUNIT_ASSERT_EQUAL(INITIALCOLCOUNT, pDoc->GetAllocatedColumnsCount(0));
    vcl::Font aFont;
    pDoc->GetPattern(pDoc->MaxCol(), 0, 0)->fillFontOnly(aFont);
    CPPUNIT_ASSERT_EQUAL_MESSAGE("font should be bold", WEIGHT_BOLD,
                                 aFont.GetWeightMaybeAskConfig());

    goToCell(u"A2:CV2"_ustr); // first 100 cells in row 2
    dispatchCommand(mxComponent, u".uno:Bold"_ustr, {});
    // These need to be explicitly allocated.
    CPPUNIT_ASSERT_EQUAL(SCCOL(100), pDoc->GetAllocatedColumnsCount(0));
    pDoc->GetPattern(99, 1, 0)->fillFontOnly(aFont);
    CPPUNIT_ASSERT_EQUAL_MESSAGE("font should be bold", WEIGHT_BOLD,
                                 aFont.GetWeightMaybeAskConfig());
    pDoc->GetPattern(100, 1, 0)->fillFontOnly(aFont);
    CPPUNIT_ASSERT_EQUAL_MESSAGE("font should not be bold", WEIGHT_NORMAL,
                                 aFont.GetWeightMaybeAskConfig());

    goToCell("CW3:" + pDoc->MaxColAsString() + "3"); // All but first 100 cells in row 3.
    dispatchCommand(mxComponent, u".uno:Bold"_ustr, {});
    // First 100 columns need to be allocated to not be bold, the rest should be handled
    // by the default attribute.
    CPPUNIT_ASSERT_EQUAL(SCCOL(100), pDoc->GetAllocatedColumnsCount(0));
    pDoc->GetPattern(99, 2, 0)->fillFontOnly(aFont);
    CPPUNIT_ASSERT_EQUAL_MESSAGE("font should not be bold", WEIGHT_NORMAL,
                                 aFont.GetWeightMaybeAskConfig());
    pDoc->GetPattern(100, 2, 0)->fillFontOnly(aFont);
    CPPUNIT_ASSERT_EQUAL_MESSAGE("font should be bold", WEIGHT_BOLD,
                                 aFont.GetWeightMaybeAskConfig());
}

CPPUNIT_TEST_FIXTURE(ScUiCalcTest2, testAutoSum)
{
    createScDoc("autosum.ods");
    ScDocument* pDoc = getScDoc();

    //Sum on range and Sum on Sum's
    goToCell(u"B10"_ustr);
    executeAutoSum();
    CPPUNIT_ASSERT_EQUAL(2.0, pDoc->GetValue(ScAddress(1, 9, 0)));
    CPPUNIT_ASSERT_EQUAL(u"=SUM(B8:B9)"_ustr, pDoc->GetFormula(1, 9, 0));

    goToCell(u"B13"_ustr);
    executeAutoSum();
    CPPUNIT_ASSERT_EQUAL(2.0, pDoc->GetValue(ScAddress(1, 12, 0)));
    CPPUNIT_ASSERT_EQUAL(u"=SUM(B11:B12)"_ustr, pDoc->GetFormula(1, 12, 0));

    goToCell(u"B14"_ustr);
    executeAutoSum();
    CPPUNIT_ASSERT_EQUAL(4.0, pDoc->GetValue(ScAddress(1, 13, 0)));
    CPPUNIT_ASSERT_EQUAL(u"=SUM(B13:B13,B10:B10)"_ustr, pDoc->GetFormula(1, 13, 0));

    goToCell(u"F8:F14"_ustr);
    executeAutoSum();
    CPPUNIT_ASSERT_EQUAL(4.0, pDoc->GetValue(ScAddress(5, 13, 0)));
    CPPUNIT_ASSERT_EQUAL(u"=SUM(F13:F13,F10:F10)"_ustr, pDoc->GetFormula(5, 13, 0));

    //Sum on Row and Column
    goToCell(u"E25"_ustr);
    executeAutoSum();
    CPPUNIT_ASSERT_EQUAL(3.0, pDoc->GetValue(ScAddress(4, 24, 0)));
    CPPUNIT_ASSERT_EQUAL(u"=SUM(E22:E24)"_ustr, pDoc->GetFormula(4, 24, 0));

    goToCell(u"E26"_ustr);
    executeAutoSum();
    CPPUNIT_ASSERT_EQUAL(3.0, pDoc->GetValue(ScAddress(4, 25, 0)));
    CPPUNIT_ASSERT_EQUAL(u"=SUM(B26:D26)"_ustr, pDoc->GetFormula(4, 25, 0));

    goToCell(u"E27"_ustr);
    executeAutoSum();
    CPPUNIT_ASSERT_EQUAL(3.0, pDoc->GetValue(ScAddress(4, 26, 0)));
    CPPUNIT_ASSERT_EQUAL(u"=SUM(B27:D27)"_ustr, pDoc->GetFormula(4, 26, 0));

    goToCell(u"E28"_ustr);
    executeAutoSum();
    CPPUNIT_ASSERT_EQUAL(3.0, pDoc->GetValue(ScAddress(4, 27, 0)));
    CPPUNIT_ASSERT_EQUAL(u"=SUM(B28:D28)"_ustr, pDoc->GetFormula(4, 27, 0));

    goToCell(u"E29"_ustr);
    executeAutoSum();
    CPPUNIT_ASSERT_EQUAL(9.0, pDoc->GetValue(ScAddress(4, 28, 0)));
    CPPUNIT_ASSERT_EQUAL(u"=SUM(E26:E28)"_ustr, pDoc->GetFormula(4, 28, 0));

    goToCell(u"E30"_ustr);
    executeAutoSum();
    CPPUNIT_ASSERT_EQUAL(12.0, pDoc->GetValue(ScAddress(4, 29, 0)));
    CPPUNIT_ASSERT_EQUAL(u"=SUM(E29:E29,E25:E25)"_ustr, pDoc->GetFormula(4, 29, 0));

    //Subtotals on Autosum
    goToCell(u"C49"_ustr);
    executeAutoSum();
    CPPUNIT_ASSERT_EQUAL(20.0, pDoc->GetValue(ScAddress(2, 48, 0)));
    CPPUNIT_ASSERT_EQUAL(u"=SUBTOTAL(9,C38:C48)"_ustr, pDoc->GetFormula(2, 48, 0));

    //Autosum on column with selected empty cell for result
    goToCell(u"B59:B64"_ustr);
    executeAutoSum();
    CPPUNIT_ASSERT_EQUAL(150.0, pDoc->GetValue(ScAddress(1, 63, 0)));
    CPPUNIT_ASSERT_EQUAL(u"=SUM(B59:B63)"_ustr, pDoc->GetFormula(1, 63, 0));

    //Autosum on rows with selected empty cell for result
    goToCell(u"B76:E80"_ustr);
    executeAutoSum();
    CPPUNIT_ASSERT_EQUAL(30.0, pDoc->GetValue(ScAddress(4, 75, 0)));
    CPPUNIT_ASSERT_EQUAL(u"=SUM(B76:D76)"_ustr, pDoc->GetFormula(4, 75, 0));
    CPPUNIT_ASSERT_EQUAL(60.0, pDoc->GetValue(ScAddress(4, 76, 0)));
    CPPUNIT_ASSERT_EQUAL(u"=SUM(B77:D77)"_ustr, pDoc->GetFormula(4, 76, 0));
    CPPUNIT_ASSERT_EQUAL(90.0, pDoc->GetValue(ScAddress(4, 77, 0)));
    CPPUNIT_ASSERT_EQUAL(u"=SUM(B78:D78)"_ustr, pDoc->GetFormula(4, 77, 0));
    CPPUNIT_ASSERT_EQUAL(120.0, pDoc->GetValue(ScAddress(4, 78, 0)));
    CPPUNIT_ASSERT_EQUAL(u"=SUM(B79:D79)"_ustr, pDoc->GetFormula(4, 78, 0));
    CPPUNIT_ASSERT_EQUAL(150.0, pDoc->GetValue(ScAddress(4, 79, 0)));
    CPPUNIT_ASSERT_EQUAL(u"=SUM(B80:D80)"_ustr, pDoc->GetFormula(4, 79, 0));

    //Subtotal on column with selected empty cell for result
    goToCell(u"C92:C101"_ustr);
    executeAutoSum();
    CPPUNIT_ASSERT_EQUAL(19.0, pDoc->GetValue(ScAddress(2, 100, 0)));
    CPPUNIT_ASSERT_EQUAL(u"=SUBTOTAL(9,C92:C100)"_ustr, pDoc->GetFormula(2, 100, 0));

    //Autosum on column without selected empty cell for result
    goToCell(u"B109:B113"_ustr);
    executeAutoSum();
    CPPUNIT_ASSERT_EQUAL(150.0, pDoc->GetValue(ScAddress(1, 113, 0)));
    CPPUNIT_ASSERT_EQUAL(u"=SUM(B109:B113)"_ustr, pDoc->GetFormula(1, 113, 0));

    //Subtotal on column without selected empty cell for result
    goToCell(u"C142:C149"_ustr);
    executeAutoSum();
    CPPUNIT_ASSERT_EQUAL(19.0, pDoc->GetValue(ScAddress(2, 150, 0)));
    CPPUNIT_ASSERT_EQUAL(u"=SUBTOTAL(9,C142:C149)"_ustr, pDoc->GetFormula(2, 150, 0));

    //Autosum on multiselected columns without selected empty cell for result
    goToCell(u"B160:D164"_ustr);
    executeAutoSum();
    CPPUNIT_ASSERT_EQUAL(150.0, pDoc->GetValue(ScAddress(1, 164, 0)));
    CPPUNIT_ASSERT_EQUAL(u"=SUM(B160:B164)"_ustr, pDoc->GetFormula(1, 164, 0));
    CPPUNIT_ASSERT_EQUAL(150.0, pDoc->GetValue(ScAddress(2, 164, 0)));
    CPPUNIT_ASSERT_EQUAL(u"=SUM(C160:C164)"_ustr, pDoc->GetFormula(2, 164, 0));
    CPPUNIT_ASSERT_EQUAL(150.0, pDoc->GetValue(ScAddress(3, 164, 0)));
    CPPUNIT_ASSERT_EQUAL(u"=SUM(D160:D164)"_ustr, pDoc->GetFormula(3, 164, 0));

    //Autosum on columns with formula results without selected empty cell for result
    goToCell(u"B173:D177"_ustr);
    executeAutoSum();
    CPPUNIT_ASSERT_EQUAL(2.54, std::floor(pDoc->GetValue(ScAddress(1, 177, 0)) * 100.0) / 100.0);
    CPPUNIT_ASSERT_EQUAL(u"=SUM(B173:B177)"_ustr, pDoc->GetFormula(1, 177, 0));
    CPPUNIT_ASSERT_EQUAL(-4.91, std::floor(pDoc->GetValue(ScAddress(2, 177, 0)) * 100.0) / 100.0);
    CPPUNIT_ASSERT_EQUAL(u"=SUM(C173:C177)"_ustr, pDoc->GetFormula(2, 177, 0));
    CPPUNIT_ASSERT_EQUAL(5500.0, pDoc->GetValue(ScAddress(3, 177, 0)));
    CPPUNIT_ASSERT_EQUAL(u"=SUM(D173:D177)"_ustr, pDoc->GetFormula(3, 177, 0));

    //Autosum on column with filled cell under selected area
    goToCell(u"B186:D190"_ustr);
    executeAutoSum();
    CPPUNIT_ASSERT_EQUAL(150.0, pDoc->GetValue(ScAddress(1, 191, 0)));
    CPPUNIT_ASSERT_EQUAL(u"=SUM(B186:B190)"_ustr, pDoc->GetFormula(1, 191, 0));
    CPPUNIT_ASSERT_EQUAL(150.0, pDoc->GetValue(ScAddress(2, 191, 0)));
    CPPUNIT_ASSERT_EQUAL(u"=SUM(C186:C190)"_ustr, pDoc->GetFormula(2, 191, 0));
    CPPUNIT_ASSERT_EQUAL(150.0, pDoc->GetValue(ScAddress(3, 191, 0)));
    CPPUNIT_ASSERT_EQUAL(u"=SUM(D186:D190)"_ustr, pDoc->GetFormula(3, 191, 0));

    //Autosum on column and rows with empty cells selected for row and column
    goToCell(u"B203:E208"_ustr);
    executeAutoSum();
    CPPUNIT_ASSERT_EQUAL(150.0, pDoc->GetValue(ScAddress(1, 207, 0)));
    CPPUNIT_ASSERT_EQUAL(u"=SUM(B203:B207)"_ustr, pDoc->GetFormula(1, 207, 0));
    CPPUNIT_ASSERT_EQUAL(150.0, pDoc->GetValue(ScAddress(2, 207, 0)));
    CPPUNIT_ASSERT_EQUAL(u"=SUM(C203:C207)"_ustr, pDoc->GetFormula(2, 207, 0));
    CPPUNIT_ASSERT_EQUAL(150.0, pDoc->GetValue(ScAddress(3, 207, 0)));
    CPPUNIT_ASSERT_EQUAL(u"=SUM(D203:D207)"_ustr, pDoc->GetFormula(3, 207, 0));
    CPPUNIT_ASSERT_EQUAL(450.0, pDoc->GetValue(ScAddress(4, 207, 0)));
    CPPUNIT_ASSERT_EQUAL(u"=SUM(B208:D208)"_ustr, pDoc->GetFormula(4, 207, 0));
    CPPUNIT_ASSERT_EQUAL(30.0, pDoc->GetValue(ScAddress(4, 202, 0)));
    CPPUNIT_ASSERT_EQUAL(u"=SUM(B203:D203)"_ustr, pDoc->GetFormula(4, 202, 0));
    CPPUNIT_ASSERT_EQUAL(60.0, pDoc->GetValue(ScAddress(4, 203, 0)));
    CPPUNIT_ASSERT_EQUAL(u"=SUM(B204:D204)"_ustr, pDoc->GetFormula(4, 203, 0));
    CPPUNIT_ASSERT_EQUAL(90.0, pDoc->GetValue(ScAddress(4, 204, 0)));
    CPPUNIT_ASSERT_EQUAL(u"=SUM(B205:D205)"_ustr, pDoc->GetFormula(4, 204, 0));
    CPPUNIT_ASSERT_EQUAL(120.0, pDoc->GetValue(ScAddress(4, 205, 0)));
    CPPUNIT_ASSERT_EQUAL(u"=SUM(B206:D206)"_ustr, pDoc->GetFormula(4, 205, 0));
    CPPUNIT_ASSERT_EQUAL(150.0, pDoc->GetValue(ScAddress(4, 206, 0)));
    CPPUNIT_ASSERT_EQUAL(u"=SUM(B207:D207)"_ustr, pDoc->GetFormula(4, 206, 0));
}

CPPUNIT_TEST_FIXTURE(ScUiCalcTest2, testTdf152577)
{
    createScDoc();
    ScDocument* pDoc = getScDoc();

    insertStringToCell(u"A1"_ustr, u"1");
    insertStringToCell(u"A2"_ustr, u"2");
    insertStringToCell(u"B1"_ustr, u"3");
    insertStringToCell(u"B2"_ustr, u"4");

    ScDBData* pDBData = new ScDBData(u"testDB"_ustr, 0, 0, 0, 1, 1);
    bool bInserted
        = pDoc->GetDBCollection()->getNamedDBs().insert(std::unique_ptr<ScDBData>(pDBData));
    CPPUNIT_ASSERT(bInserted);

    insertNewSheet(*pDoc);
    cpo::uno::Sequence<beans::PropertyValue> aArgs(
        comphelper::InitPropertySequence({ { u"Index"_ustr, cpo::uno::Any(sal_uInt16(2)) } }));
    dispatchCommand(mxComponent, u".uno:Remove"_ustr, aArgs);

    ScDBCollection* pDBs = pDoc->GetDBCollection();
    CPPUNIT_ASSERT(!pDBs->empty());
}

CPPUNIT_TEST_FIXTURE(ScUiCalcTest2, testTdf155796)
{
    createScDoc();

    goToCell(u"A1:A3"_ustr);
    dispatchCommand(mxComponent, u".uno:ToggleMergeCells"_ustr, {});
    goToCell(u"A4:A6"_ustr);
    dispatchCommand(mxComponent, u".uno:ToggleMergeCells"_ustr, {});

    goToCell(u"A1:A6"_ustr);

    ScModelObj* pModelObj = comphelper::getFromUnoTunnel<ScModelObj>(mxComponent);
    pModelObj->postKeyEvent(COKitKeyEventType::DOWN, 0, KEY_SHIFT | KEY_UP);
    Scheduler::ProcessEventsToIdle();

    ScRangeList aMarkedArea = getViewShell()->GetViewData().GetMarkData().GetMarkedRanges();
    ScDocument* pDoc = getScDoc();
    OUString aMarkedAreaString;
    ScRangeStringConverter::GetStringFromRangeList(aMarkedAreaString, &aMarkedArea, pDoc,
                                                   formula::FormulaGrammar::CONV_OOO);

    // Without the fix in place, this test would have failed with
    // - Expected: Sheet1.A1:Sheet1.A3
    // - Actual  : Sheet1.A1:Sheet1.A5
    CPPUNIT_ASSERT_EQUAL(u"Sheet1.A1:Sheet1.A3"_ustr, aMarkedAreaString);
}

CPPUNIT_TEST_FIXTURE(ScUiCalcTest2, testTdf156174)
{
    createScDoc();
    ScDocument* pDoc = getScDoc();

    insertNewSheet(*pDoc);

    insertStringToCell(u"A1"_ustr, u"1");
    insertStringToCell(u"A2"_ustr, u"2");
    insertStringToCell(u"B1"_ustr, u"3");
    insertStringToCell(u"B2"_ustr, u"4");

    ScDBData* pDBData = new ScDBData(u"testDB"_ustr, 1, 0, 0, 1, 1);
    bool bInserted
        = pDoc->GetDBCollection()->getNamedDBs().insert(std::unique_ptr<ScDBData>(pDBData));
    CPPUNIT_ASSERT(bInserted);

    insertNewSheet(*pDoc);
    cpo::uno::Sequence<beans::PropertyValue> aArgs(
        comphelper::InitPropertySequence({ { u"Index"_ustr, cpo::uno::Any(sal_uInt16(3)) } }));
    dispatchCommand(mxComponent, u".uno:Remove"_ustr, aArgs);

    ScDBCollection* pDBs = pDoc->GetDBCollection();
    CPPUNIT_ASSERT(!pDBs->empty());
}

CPPUNIT_TEST_FIXTURE(ScUiCalcTest2, testTdf154044)
{
    createScDoc();
    ScDocument* pDoc = getScDoc();

    auto getBackColor = [pDoc](SCCOL c) {
        const ScPatternAttr* pattern = pDoc->GetPattern(c, 0, 0);
        const SvxBrushItem& brush = pattern->GetItemSet().Get(ATTR_BACKGROUND);
        return brush.GetColor();
    };

    CPPUNIT_ASSERT_EQUAL(INITIALCOLCOUNT, pDoc->GetAllocatedColumnsCount(0));
    for (SCCOL i = 0; i <= pDoc->MaxCol(); ++i)
    {
        OString msg = "i=" + OString::number(i);
        CPPUNIT_ASSERT_EQUAL_MESSAGE(msg.getStr(), COL_AUTO, getBackColor(i));
    }

    // Set the background color of A1:CV1
    auto aColorArg(comphelper::InitPropertySequence(
        { { u"BackgroundColor"_ustr, cpo::uno::Any(COL_LIGHTBLUE) } }));
    goToCell(u"A1:CV1"_ustr);
    dispatchCommand(mxComponent, u".uno:BackgroundColor"_ustr, aColorArg);

    // Partial row range allocates necessary columns
    CPPUNIT_ASSERT_EQUAL(SCCOL(100), pDoc->GetAllocatedColumnsCount(0));

    // Check that settings are applied
    for (SCCOL i = 0; i < 100; ++i)
    {
        OString msg = "i=" + OString::number(i);
        CPPUNIT_ASSERT_EQUAL_MESSAGE(msg.getStr(), COL_LIGHTBLUE, getBackColor(i));
    }

    // Undo
    SfxUndoManager* pUndoMgr = pDoc->GetUndoManager();
    CPPUNIT_ASSERT(pUndoMgr);
    pUndoMgr->Undo();

    // Check that all the cells have restored the setting
    for (SCCOL i = 0; i < 100; ++i)
    {
        OString msg = "i=" + OString::number(i);
        // Without the fix in place, this would fail with
        // - Expected: rgba[ffffff00]
        // - Actual  : rgba[0000ffff]
        // - i=1
        CPPUNIT_ASSERT_EQUAL_MESSAGE(msg.getStr(), COL_AUTO, getBackColor(i));
    }

    // Also check the whole row selection case - it is handled specially: columns are not allocated.
    // See commit 3db91487e57277f75d64d95d06d4ddcc29f1c4e0 (set properly attributes for cells in
    // unallocated Calc columns, 2022-03-04).
    goToCell("A1:" + pDoc->MaxColAsString() + "1");
    dispatchCommand(mxComponent, u".uno:BackgroundColor"_ustr, aColorArg);

    // Check that settings are applied
    for (SCCOL i = 0; i <= pDoc->MaxCol(); ++i)
    {
        OString msg = "i=" + OString::number(i);
        CPPUNIT_ASSERT_EQUAL_MESSAGE(msg.getStr(), COL_LIGHTBLUE, getBackColor(i));
    }

    // Undo
    pUndoMgr->Undo();

    // No additional columns have been allocated for whole-row range
    CPPUNIT_ASSERT_EQUAL(SCCOL(100), pDoc->GetAllocatedColumnsCount(0));

    // Check that all the cells have restored the setting
    for (SCCOL i = 0; i <= pDoc->MaxCol(); ++i)
    {
        OString msg = "i=" + OString::number(i);
        CPPUNIT_ASSERT_EQUAL_MESSAGE(msg.getStr(), COL_AUTO, getBackColor(i));
    }
}

CPPUNIT_TEST_FIXTURE(ScUiCalcTest2, testTdf140027)
{
    // testing the correct import of autofilter from XLSB
    createScDoc("tdf140027.ods");

    goToCell(u"A1"_ustr);

    ScDocShell* pDocSh = getScDocShell();
    checkCurrentCursorPosition(*pDocSh, u"A1");

    dispatchCommand(mxComponent, u".uno:SelectRow"_ustr, {});
    dispatchCommand(mxComponent, u".uno:InsertRowsBefore"_ustr, {});

    // check we have no any unnecessary flags
    ScDocument* pDoc = getScDoc();
    auto nFlag = pDoc->GetAttr(0, 0, 1, ATTR_MERGE_FLAG).GetValue();
    CPPUNIT_ASSERT_EQUAL(ScMF::NONE, nFlag);

    const ScPatternAttr* pPattern = pDoc->GetPattern(1, 0, 1);
    const ScPatternAttr aDefPattern = pPattern->getCellAttributeHelper().getDefaultCellAttribute();
    // check that the default pattern is not changed
    CPPUNIT_ASSERT(ScPatternAttr::areSame(pPattern, &aDefPattern));
}

CPPUNIT_TEST_FIXTURE(ScUiCalcTest2, testcommand_SetOptimalColumnWidth)
{
    createScDoc();
    ScDocument* pDoc = getScDoc();

    // Set columns' width to 10 cm:
    for (SCCOL col = 0; col <= 4; ++col)
        pDoc->SetColWidth(col, 0, o3tl::toTwips(10, o3tl::Length::cm));

    // Add strings
    pDoc->SetString(0, 0, 0, u"WWW"_ustr); // A1
    pDoc->SetString(1, 0, 0, u"WWW"_ustr); // B1
    pDoc->SetString(2, 0, 0, u"WWW"_ustr); // C1
    pDoc->SetString(3, 0, 0, u"WWW"_ustr); // D1
    pDoc->SetString(4, 0, 0, u"WWW"_ustr); // E1
    pDoc->SetString(4, 1, 0, u"WWWWW"_ustr); // E2
    pDoc->SetString(4, 2, 0, u"WWWWWWW"_ustr); // E3

    // Store the initial values of the widths:
    auto nWidthA = pDoc->GetColWidth(0, 0);
    auto nWidthB = pDoc->GetColWidth(1, 0);
    auto nWidthC = pDoc->GetColWidth(2, 0);
    auto nWidthD = pDoc->GetColWidth(3, 0);
    auto nWidthE = pDoc->GetColWidth(4, 0);

    auto pViewShell = getScDocShell()->GetBestViewShell();

    // Select C1:E2:
    pViewShell->GetViewData().GetMarkData().SetMarkArea(ScRange(2, 0, 0, 4, 1, 0));

    // .uno:SetOptimalColumnWidth must take selection into account:
    dispatchCommand(mxComponent, u".uno:SetOptimalColumnWidth"_ustr,
                    { comphelper::makePropertyValue(u"aExtraWidth"_ustr, sal_uInt16(0)) });

    // Columns A and B must not change width
    CPPUNIT_ASSERT_EQUAL(nWidthA, pDoc->GetColWidth(0, 0));
    CPPUNIT_ASSERT_EQUAL(nWidthB, pDoc->GetColWidth(1, 0));

    // Columns C to E must become narrower
    CPPUNIT_ASSERT_LESS(nWidthC, pDoc->GetColWidth(2, 0));
    CPPUNIT_ASSERT_LESS(nWidthD, pDoc->GetColWidth(3, 0));
    CPPUNIT_ASSERT_LESS(nWidthE, pDoc->GetColWidth(4, 0));

    // Width of column C must be same as D, and smaller than E (in E, a wider string is selected):
    CPPUNIT_ASSERT_EQUAL(pDoc->GetColWidth(2, 0), pDoc->GetColWidth(3, 0)); // D == C
    CPPUNIT_ASSERT_GREATER(pDoc->GetColWidth(2, 0), pDoc->GetColWidth(4, 0)); // E > C

    // Store updated width:
    nWidthE = pDoc->GetColWidth(4, 0);

    // Select E3:
    pViewShell->GetViewData().GetMarkData().SetMarkArea(ScRange(4, 2, 0));

    // .uno:SetOptimalColumnWidth must take selection into account:
    dispatchCommand(mxComponent, u".uno:SetOptimalColumnWidth"_ustr,
                    { comphelper::makePropertyValue(u"aExtraWidth"_ustr, sal_uInt16(0)) });

    // Width of E must increase (in E, even wider string is selected):
    CPPUNIT_ASSERT_GREATER(nWidthE, pDoc->GetColWidth(4, 0));

    // Select A1:B1:
    pViewShell->GetViewData().GetMarkData().SetMarkArea(ScRange(0, 0, 0, 1, 0, 0));
    // Set width of column E to 10 cm:
    pDoc->SetColWidth(4, 0, o3tl::toTwips(10, o3tl::Length::cm));
    // Store it:
    nWidthE = pDoc->GetColWidth(4, 0);

    // .uno:SetOptimalColumnWidth with Column E must not change widths of columns A:B, only C:
    dispatchCommand(mxComponent, u".uno:SetOptimalColumnWidth"_ustr,
                    { comphelper::makePropertyValue(u"aExtraWidth"_ustr, sal_uInt16(0)),
                      comphelper::makePropertyValue(u"Column"_ustr, sal_uInt16(5)) });

    CPPUNIT_ASSERT_EQUAL(nWidthA, pDoc->GetColWidth(0, 0));
    CPPUNIT_ASSERT_EQUAL(nWidthB, pDoc->GetColWidth(1, 0));
    CPPUNIT_ASSERT_LESS(nWidthE, pDoc->GetColWidth(4, 0));

    // .uno:SetOptimalColumnWidth with Column A must change width of column A:
    dispatchCommand(mxComponent, u".uno:SetOptimalColumnWidth"_ustr,
                    { comphelper::makePropertyValue(u"aExtraWidth"_ustr, sal_uInt16(0)),
                      comphelper::makePropertyValue(u"Column"_ustr, sal_uInt16(1)) });

    CPPUNIT_ASSERT_LESS(nWidthA, pDoc->GetColWidth(0, 0));
    CPPUNIT_ASSERT_EQUAL(nWidthB, pDoc->GetColWidth(1, 0));
}

CPPUNIT_TEST_FIXTURE(ScUiCalcTest2, testTdf170567_paste_Biff12_and_save_ODS)
{
    // A simple XTransferable implementation, that can provide a Biff12 content from file
    class Biff12Transferable : public comphelper::WeakImplHelper<datatransfer::XTransferable>
    {
    public:
        Biff12Transferable(const OUString& url)
            : m_aFileURL(url)
        {
        }

        // XTransferable
        cpo::uno::Any getTransferData(const datatransfer::DataFlavor& aFlavor) override
        {
            if (!isDataFlavorSupported(aFlavor))
                return {};
            SvFileStream aStream(m_aFileURL, StreamMode::READ);
            cpo::uno::Sequence<sal_Int8> bytes(aStream.remainingSize());
            aStream.ReadBytes(bytes.getArray(), aStream.remainingSize());
            return cpo::uno::Any(bytes);
        }
        cpo::uno::Sequence<datatransfer::DataFlavor> getTransferDataFlavors() override
        {
            return { getBiff12Flavor() };
        }
        bool isDataFlavorSupported(const datatransfer::DataFlavor& aFlavor) override
        {
            return aFlavor.MimeType.equalsIgnoreAsciiCase(getBiff12Flavor().MimeType);
        }

    private:
        OUString m_aFileURL;

        static datatransfer::DataFlavor getBiff12Flavor()
        {
            datatransfer::DataFlavor ret;
            CPPUNIT_ASSERT(SotExchange::GetFormatDataFlavor(SotClipboardFormatId::BIFF_12, ret));
            return ret;
        }
    };

    // Put a Biff12 format data into system clipboard:
    auto xContext(comphelper::getProcessComponentContext());
    auto xClipboard = xContext->getServiceManager()
                          ->createInstanceWithContext(
                              u"com.sun.star.datatransfer.clipboard.SystemClipboard"_ustr, xContext)
                          .queryThrow<datatransfer::clipboard::XClipboard>();
    xClipboard->setContents(new Biff12Transferable(createFileURL(u"biff12.clipboard.xlsb")), {});

    // Create document, and paste into C4 (important that first row is empty):
    createScDoc();
    goToCell(u"C4"_ustr);
    dispatchCommand(mxComponent, u".uno:Paste"_ustr, {});

    ScDocument* pDoc = getScDoc();
    CPPUNIT_ASSERT_EQUAL(u"1"_ustr, pDoc->GetString(ScAddress(2, 3, 0)));
    CPPUNIT_ASSERT_EQUAL(u"2"_ustr, pDoc->GetString(ScAddress(2, 4, 0)));
    CPPUNIT_ASSERT_EQUAL(u"3"_ustr, pDoc->GetString(ScAddress(3, 3, 0)));
    CPPUNIT_ASSERT_EQUAL(u"4"_ustr, pDoc->GetString(ScAddress(3, 4, 0)));

    // Save to ODS and realod. Without the fix in place, this test used to hang (and now there is
    // an assertion that would fail):
    saveAndReload(TestFilter::ODS);

    pDoc = getScDoc();
    CPPUNIT_ASSERT_EQUAL(u"1"_ustr, pDoc->GetString(ScAddress(2, 3, 0)));
    CPPUNIT_ASSERT_EQUAL(u"2"_ustr, pDoc->GetString(ScAddress(2, 4, 0)));
    CPPUNIT_ASSERT_EQUAL(u"3"_ustr, pDoc->GetString(ScAddress(3, 3, 0)));
    CPPUNIT_ASSERT_EQUAL(u"4"_ustr, pDoc->GetString(ScAddress(3, 4, 0)));

    // No need to keep clipboard content after the test
    xClipboard->setContents({}, {});
}

// tdf#166791 — copy/paste of ranges that overlap array (matrix) formulas.
CPPUNIT_TEST_FIXTURE(ScUiCalcTest2, testTdf166791_PasteArrayOriginCell)
{
    createScDoc();
    ScDocument* pDoc = getScDoc();

    // Disable replace cell warning
    ScModule* pMod = ScModule::get();
    ScInputOptions aInputOption = pMod->GetInputOptions();
    bool bOldReplaceCellsWarn = aInputOption.GetReplaceCellsWarn();
    aInputOption.SetReplaceCellsWarn(false);
    pMod->SetInputOptions(aInputOption);

    // --- Build the source data (A1:D3) ---
    for (SCROW r = 0; r < 3; ++r)
        for (SCCOL c = 0; c < 4; ++c)
            pDoc->SetValue(c, r, 0, static_cast<double>(r + 1 + c * 3));

    // Verify a few source cells.
    CPPUNIT_ASSERT_EQUAL(1.0, pDoc->GetValue(ScAddress(0, 0, 0))); // A1
    CPPUNIT_ASSERT_EQUAL(4.0, pDoc->GetValue(ScAddress(1, 0, 0))); // B1
    CPPUNIT_ASSERT_EQUAL(12.0, pDoc->GetValue(ScAddress(3, 2, 0))); // D3

    // --- Enter the TRANSPOSE array formula in G1:I4 ---
    // TRANSPOSE($A$1:$D$3) transposes a 4-col x 3-row range into 3-col x 4-row.
    insertArrayToCell(u"G1:I4"_ustr, u"=TRANSPOSE($A$1:$D$3)");

    CPPUNIT_ASSERT_EQUAL(1.0, pDoc->GetValue(ScAddress(6, 0, 0))); // G1
    CPPUNIT_ASSERT_EQUAL(3.0, pDoc->GetValue(ScAddress(8, 0, 0))); // I1
    CPPUNIT_ASSERT_EQUAL(4.0, pDoc->GetValue(ScAddress(6, 1, 0))); // G2
    CPPUNIT_ASSERT_EQUAL(12.0, pDoc->GetValue(ScAddress(8, 3, 0))); // I4

    // --- Surrounding dummy values for mixed-range tests ---
    for (SCROW r = 0; r < 4; ++r)
        pDoc->SetValue(5, r, 0, 100.0 + r); // F1:F4 = 100,101,102,103
    for (SCROW r = 0; r < 4; ++r)
        pDoc->SetValue(9, r, 0, 200.0 + r); // J1:J4 = 200,201,202,203

    // ================================================================
    // Scenario 1: Copy just the origin cell (G1) -> Ctrl+V -> full 3x4
    //             matrix should expand at the destination.
    // ================================================================
    goToCell(u"G1"_ustr);
    dispatchCommand(mxComponent, u".uno:Copy"_ustr, {});

    goToCell(u"A10"_ustr);
    dispatchCommand(mxComponent, u".uno:Paste"_ustr, {});

    // The full transposed matrix should appear at A10:C13.
    CPPUNIT_ASSERT_EQUAL(1.0, pDoc->GetValue(ScAddress(0, 9, 0))); // A10
    CPPUNIT_ASSERT_EQUAL(4.0, pDoc->GetValue(ScAddress(0, 10, 0))); // A11
    CPPUNIT_ASSERT_EQUAL(12.0, pDoc->GetValue(ScAddress(2, 12, 0))); // C13

    // Verify it is an array formula, not just values.
    CPPUNIT_ASSERT_EQUAL(u"{=TRANSPOSE($A$1:$D$3)}"_ustr, pDoc->GetFormula(0, 9, 0));

    // Undo should remove the pasted matrix entirely.
    dispatchCommand(mxComponent, u".uno:Undo"_ustr, {});
    CPPUNIT_ASSERT_EQUAL(u""_ustr, pDoc->GetString(ScAddress(0, 9, 0)));
    CPPUNIT_ASSERT_EQUAL(u""_ustr, pDoc->GetString(ScAddress(2, 12, 0)));

    // Redo should restore it.
    dispatchCommand(mxComponent, u".uno:Redo"_ustr, {});
    CPPUNIT_ASSERT_EQUAL(1.0, pDoc->GetValue(ScAddress(0, 9, 0)));
    CPPUNIT_ASSERT_EQUAL(12.0, pDoc->GetValue(ScAddress(2, 12, 0)));

    // Clean up for next scenario.
    dispatchCommand(mxComponent, u".uno:Undo"_ustr, {});

    // ================================================================
    // Scenario 2: Copy a column through the matrix (G1:G4) -> Ctrl+V
    //             -> full matrix should still expand.
    // ================================================================
    goToCell(u"G1:G4"_ustr);
    dispatchCommand(mxComponent, u".uno:Copy"_ustr, {});

    goToCell(u"A10"_ustr);
    dispatchCommand(mxComponent, u".uno:Paste"_ustr, {});

    // Full matrix at A10:C13.
    CPPUNIT_ASSERT_EQUAL(1.0, pDoc->GetValue(ScAddress(0, 9, 0))); // A10
    CPPUNIT_ASSERT_EQUAL(12.0, pDoc->GetValue(ScAddress(2, 12, 0))); // C13

    dispatchCommand(mxComponent, u".uno:Undo"_ustr, {});

    // ================================================================
    // Scenario 3: Copy a row through the matrix (G1:I1) -> Ctrl+V
    //             -> full matrix should expand.
    // ================================================================
    goToCell(u"G1:I1"_ustr);
    dispatchCommand(mxComponent, u".uno:Copy"_ustr, {});

    goToCell(u"A10"_ustr);
    dispatchCommand(mxComponent, u".uno:Paste"_ustr, {});

    // Full matrix at A10:C13.
    CPPUNIT_ASSERT_EQUAL(1.0, pDoc->GetValue(ScAddress(0, 9, 0)));
    CPPUNIT_ASSERT_EQUAL(12.0, pDoc->GetValue(ScAddress(2, 12, 0)));

    dispatchCommand(mxComponent, u".uno:Undo"_ustr, {});

    // ================================================================
    // Scenario 4: Copy mixed range including non-matrix cells + origin.
    //             F1:G4 = dummy values in F + origin column G.
    //             -> Ctrl+V: F values paste at 1 col, matrix expands.
    // ================================================================
    goToCell(u"F1:G4"_ustr);
    dispatchCommand(mxComponent, u".uno:Copy"_ustr, {});

    goToCell(u"A10"_ustr);
    dispatchCommand(mxComponent, u".uno:Paste"_ustr, {});

    // A10:A13 should have dummy values from F column.
    CPPUNIT_ASSERT_EQUAL(100.0, pDoc->GetValue(ScAddress(0, 9, 0))); // A10
    CPPUNIT_ASSERT_EQUAL(103.0, pDoc->GetValue(ScAddress(0, 12, 0))); // A13

    // B10:D13 should have the full transposed matrix.
    CPPUNIT_ASSERT_EQUAL(1.0, pDoc->GetValue(ScAddress(1, 9, 0))); // B10
    CPPUNIT_ASSERT_EQUAL(12.0, pDoc->GetValue(ScAddress(3, 12, 0))); // D13

    dispatchCommand(mxComponent, u".uno:Undo"_ustr, {});

    // ================================================================
    // Scenario 5: Copy only non-origin reference cells (H1:I1, no
    //             origin G1) -> Ctrl+V -> since all selected cells are
    //             matrix references, nothing should be pasted.
    // ================================================================
    goToCell(u"H1:I1"_ustr);
    dispatchCommand(mxComponent, u".uno:Copy"_ustr, {});

    goToCell(u"A10"_ustr);
    dispatchCommand(mxComponent, u".uno:Paste"_ustr, {});

    // All cells should be empty — reference cells are skipped.
    CPPUNIT_ASSERT_EQUAL(u""_ustr, pDoc->GetString(ScAddress(0, 9, 0)));
    CPPUNIT_ASSERT_EQUAL(u""_ustr, pDoc->GetString(ScAddress(1, 9, 0)));

    // Nothing was pasted, so no undo needed.

    // ================================================================
    // Scenario 6: Copy non-origin cells mixed with non-matrix cells.
    //             H1:J1 = matrix refs H1:I1 + value 200 in J1.
    //             -> Ctrl+V -> only the J1 value should be pasted.
    // ================================================================
    goToCell(u"H1:J1"_ustr);
    dispatchCommand(mxComponent, u".uno:Copy"_ustr, {});

    goToCell(u"A10"_ustr);
    dispatchCommand(mxComponent, u".uno:Paste"_ustr, {});

    // The clip range is narrowed to J1 only (matrix refs removed).
    // J1 maps to the destination start: A10 = 200.
    CPPUNIT_ASSERT_EQUAL(200.0, pDoc->GetValue(ScAddress(0, 9, 0)));
    CPPUNIT_ASSERT_EQUAL(u""_ustr, pDoc->GetString(ScAddress(1, 9, 0)));

    // Restore settings.
    aInputOption.SetReplaceCellsWarn(bOldReplaceCellsWarn);
    pMod->SetInputOptions(aInputOption);
}

// Paste Special (values only) of array formula ranges.
// Uses the same source layout as testTdf166791_PasteArrayOriginCell.
CPPUNIT_TEST_FIXTURE(ScUiCalcTest2, testTdf166791_PasteSpecialArrayOriginCell)
{
    createScDoc();
    ScDocument* pDoc = getScDoc();

    // Disable replace cell warning
    ScModule* pMod = ScModule::get();
    ScInputOptions aInputOption = pMod->GetInputOptions();
    bool bOldReplaceCellsWarn = aInputOption.GetReplaceCellsWarn();
    aInputOption.SetReplaceCellsWarn(false);
    pMod->SetInputOptions(aInputOption);

    // --- Build the source data (A1:D3) ---
    for (SCROW r = 0; r < 3; ++r)
        for (SCCOL c = 0; c < 4; ++c)
            pDoc->SetValue(c, r, 0, static_cast<double>(r + 1 + c * 3));

    // --- Enter the TRANSPOSE array formula in G1:I4 ---
    insertArrayToCell(u"G1:I4"_ustr, u"=TRANSPOSE($A$1:$D$3)");

    // --- Surrounding dummy values ---
    for (SCROW r = 0; r < 4; ++r)
        pDoc->SetValue(5, r, 0, 100.0 + r); // F1:F4 = 100,101,102,103
    for (SCROW r = 0; r < 4; ++r)
        pDoc->SetValue(9, r, 0, 200.0 + r); // J1:J4 = 200,201,202,203

    // Helper lambda for Paste Special (values only).
    auto pasteSpecialValues = [this]() {
        cpo::uno::Sequence<beans::PropertyValue> aArgs = comphelper::InitPropertySequence(
            { { u"Flags"_ustr, cpo::uno::Any(u"V"_ustr) },
              { u"FormulaCommand"_ustr, cpo::uno::Any(sal_uInt16(ScPasteFunc::NONE)) },
              { u"SkipEmptyCells"_ustr, cpo::uno::Any(false) },
              { u"Transpose"_ustr, cpo::uno::Any(false) },
              { u"AsLink"_ustr, cpo::uno::Any(false) },
              { u"MoveMode"_ustr, cpo::uno::Any(sal_uInt16(InsCellCmd::INS_NONE)) } });
        dispatchCommand(mxComponent, u".uno:InsertContents"_ustr, aArgs);
    };

    // ================================================================
    // Scenario 1: Paste Special origin cell G1 -> values only.
    //             No array expansion, just the value.
    // ================================================================
    goToCell(u"G1"_ustr);
    dispatchCommand(mxComponent, u".uno:Copy"_ustr, {});

    goToCell(u"A10"_ustr);
    pasteSpecialValues();

    // Only A10 should have a value (1.0), no expansion.
    CPPUNIT_ASSERT_EQUAL(1.0, pDoc->GetValue(ScAddress(0, 9, 0)));
    CPPUNIT_ASSERT_EQUAL(u""_ustr, pDoc->GetString(ScAddress(1, 9, 0)));
    CPPUNIT_ASSERT_EQUAL(u""_ustr, pDoc->GetString(ScAddress(0, 10, 0)));

    dispatchCommand(mxComponent, u".uno:Undo"_ustr, {});

    // ================================================================
    // Scenario 2: Paste Special mixed range F1:G4 -> values only.
    //             Should paste labels + values, no expansion.
    // ================================================================
    goToCell(u"F1:G4"_ustr);
    dispatchCommand(mxComponent, u".uno:Copy"_ustr, {});

    goToCell(u"A10"_ustr);
    pasteSpecialValues();

    // A10:A13 = F column values, B10:B13 = G column values.
    CPPUNIT_ASSERT_EQUAL(100.0, pDoc->GetValue(ScAddress(0, 9, 0))); // A10 = F1 value
    CPPUNIT_ASSERT_EQUAL(103.0, pDoc->GetValue(ScAddress(0, 12, 0))); // A13 = F4 value
    CPPUNIT_ASSERT_EQUAL(1.0, pDoc->GetValue(ScAddress(1, 9, 0))); // B10 = G1 value
    CPPUNIT_ASSERT_EQUAL(10.0, pDoc->GetValue(ScAddress(1, 12, 0))); // B13 = G4 value
    // C10 should be empty (no expansion beyond original 2-col selection).
    CPPUNIT_ASSERT_EQUAL(u""_ustr, pDoc->GetString(ScAddress(2, 9, 0)));

    dispatchCommand(mxComponent, u".uno:Undo"_ustr, {});

    // ================================================================
    // Scenario 3: Paste Special non-origin cells H1:J1 -> values only.
    //             Should paste values of all cells including matrix refs.
    // ================================================================
    goToCell(u"H1:J1"_ustr);
    dispatchCommand(mxComponent, u".uno:Copy"_ustr, {});

    goToCell(u"A10"_ustr);
    pasteSpecialValues();

    // H1,I1 numeric matrix values + J1 numeric dummy value all paste.
    CPPUNIT_ASSERT_EQUAL(2.0, pDoc->GetValue(ScAddress(0, 9, 0))); // A10 = H1 value
    CPPUNIT_ASSERT_EQUAL(3.0, pDoc->GetValue(ScAddress(1, 9, 0))); // B10 = I1 value
    CPPUNIT_ASSERT_EQUAL(200.0, pDoc->GetValue(ScAddress(2, 9, 0))); // C10 = J1 value

    // Restore settings.
    aInputOption.SetReplaceCellsWarn(bOldReplaceCellsWarn);
    pMod->SetInputOptions(aInputOption);
}

// tdf#166791 — verify that relative references are shifted when copying
// the origin cell of an array formula to a different location.
CPPUNIT_TEST_FIXTURE(ScUiCalcTest2, testTdf166791_PasteArrayOriginCellRefShifting)
{
    createScDoc();
    ScDocument* pDoc = getScDoc();

    // Disable replace cell warning
    ScModule* pMod = ScModule::get();
    ScInputOptions aInputOption = pMod->GetInputOptions();
    bool bOldReplaceCellsWarn = aInputOption.GetReplaceCellsWarn();
    aInputOption.SetReplaceCellsWarn(false);
    pMod->SetInputOptions(aInputOption);

    // --- Build source data (A1:C2) ---
    pDoc->SetValue(0, 0, 0, 1.0); // A1
    pDoc->SetValue(1, 0, 0, 2.0); // B1
    pDoc->SetValue(2, 0, 0, 3.0); // C1
    pDoc->SetValue(0, 1, 0, 4.0); // A2
    pDoc->SetValue(1, 1, 0, 5.0); // B2
    pDoc->SetValue(2, 1, 0, 6.0); // C2

    // --- Enter TRANSPOSE with relative references in E1:F4 (2 col x 3 row) ---
    insertArrayToCell(u"E1:F4"_ustr, u"=TRANSPOSE(A1:C2)");

    CPPUNIT_ASSERT_EQUAL(u"{=TRANSPOSE(A1:C2)}"_ustr, pDoc->GetFormula(4, 0, 0));

    // Copy origin cell E1 to I5 (col+4, row+4).
    // Relative refs should shift: A1:C2 -> E5:G6.
    goToCell(u"E1"_ustr);
    dispatchCommand(mxComponent, u".uno:Copy"_ustr, {});

    goToCell(u"I5"_ustr);
    dispatchCommand(mxComponent, u".uno:Paste"_ustr, {});

    // Matrix should expand to I5:J7 (2 cols x 3 rows).
    CPPUNIT_ASSERT_EQUAL(u"{=TRANSPOSE(E5:G6)}"_ustr, pDoc->GetFormula(8, 4, 0));

    // Undo should remove the pasted matrix.
    dispatchCommand(mxComponent, u".uno:Undo"_ustr, {});
    CPPUNIT_ASSERT_EQUAL(u""_ustr, pDoc->GetString(ScAddress(8, 4, 0)));

    // Redo should restore the shifted formula.
    dispatchCommand(mxComponent, u".uno:Redo"_ustr, {});
    CPPUNIT_ASSERT_EQUAL(u"{=TRANSPOSE(E5:G6)}"_ustr, pDoc->GetFormula(8, 4, 0));

    // Restore settings.
    aInputOption.SetReplaceCellsWarn(bOldReplaceCellsWarn);
    pMod->SetInputOptions(aInputOption);
}

CPPUNIT_TEST_FIXTURE(ScUiCalcTest2, testSpillMatrixContractionOnPaste)
{
    createScDoc();
    ScDocument* pDoc = getScDoc();

    // B2:B15: four distinct values -> UNIQUE() fills the 4-row matrix below.
    const double aB[] = { 1, 1, 1, 1, 1, 2, 2, 2, 2, 3, 4, 4, 4, 4 };
    for (size_t i = 0; i < SAL_N_ELEMENTS(aB); ++i)
        pDoc->SetValue(1, 1 + static_cast<SCROW>(i), 0, aB[i]); // B2..B15

    // D2:D15: only two distinct values - the shifted reference lands here.
    for (SCROW nR = 1; nR <= 14; ++nR)
        pDoc->SetValue(3, nR, 0, nR <= 7 ? 7.0 : 8.0); // D2..D15

    insertArrayToCell(u"E2:E5"_ustr, u"=UNIQUE(B$2:B$15)", /*bDynamicArrayMaster*/ true);
    // Dynamic-array masters read back without the {} wrapping that
    // static Ctrl+Shift+Enter masters use.
    CPPUNIT_ASSERT_EQUAL(u"=UNIQUE(B$2:B$15)"_ustr, pDoc->GetFormula(4, 1, 0)); // E2
    CPPUNIT_ASSERT_EQUAL(1.0, pDoc->GetValue(ScAddress(4, 1, 0))); // E2
    CPPUNIT_ASSERT_EQUAL(4.0, pDoc->GetValue(ScAddress(4, 4, 0))); // E5

    // Paste origin E2 to G2: the reference shifts B -> D, UNIQUE(D$2:D$15) has
    // two results, so the 4-row matrix contracts to 2 rows.
    goToCell(u"E2"_ustr);
    dispatchCommand(mxComponent, u".uno:Copy"_ustr, {});
    goToCell(u"G2"_ustr);
    dispatchCommand(mxComponent, u".uno:Paste"_ustr, {});

    CPPUNIT_ASSERT_EQUAL(u"=UNIQUE(D$2:D$15)"_ustr, pDoc->GetFormula(6, 1, 0)); // G2
    CPPUNIT_ASSERT_EQUAL(7.0, pDoc->GetValue(ScAddress(6, 1, 0))); // G2
    CPPUNIT_ASSERT_EQUAL(8.0, pDoc->GetValue(ScAddress(6, 2, 0))); // G3
    // G4:G5 are outside the now 2-row matrix, so they are empty.
    CPPUNIT_ASSERT_EQUAL(CELLTYPE_NONE, pDoc->GetCellType(ScAddress(6, 3, 0))); // G4
    CPPUNIT_ASSERT_EQUAL(CELLTYPE_NONE, pDoc->GetCellType(ScAddress(6, 4, 0))); // G5
}

CPPUNIT_TEST_FIXTURE(ScUiCalcTest2, testSpillMatrixContractionOnEdit)
{
    createScDoc();
    ScDocument* pDoc = getScDoc();

    // B2:B15: four distinct values {1,2,3,4}; the only '3' sits in B11.
    const double aB[] = { 1, 1, 1, 1, 1, 2, 2, 2, 2, 3, 4, 4, 4, 4 };
    for (size_t i = 0; i < SAL_N_ELEMENTS(aB); ++i)
        pDoc->SetValue(1, 1 + static_cast<SCROW>(i), 0, aB[i]); // B2..B15

    insertArrayToCell(u"D2:D5"_ustr, u"=UNIQUE(B$2:B$15)", /*bDynamicArrayMaster*/ true);
    CPPUNIT_ASSERT_EQUAL(u"=UNIQUE(B$2:B$15)"_ustr, pDoc->GetFormula(3, 1, 0)); // D2
    CPPUNIT_ASSERT_EQUAL(1.0, pDoc->GetValue(ScAddress(3, 1, 0))); // D2
    CPPUNIT_ASSERT_EQUAL(2.0, pDoc->GetValue(ScAddress(3, 2, 0))); // D3
    CPPUNIT_ASSERT_EQUAL(3.0, pDoc->GetValue(ScAddress(3, 3, 0))); // D4
    CPPUNIT_ASSERT_EQUAL(4.0, pDoc->GetValue(ScAddress(3, 4, 0))); // D5

    // Type '2' over B11: UNIQUE now has {1,2,4}, so the matrix shrinks 4 -> 3.
    insertStringToCell(u"B11"_ustr, u"2");

    CPPUNIT_ASSERT_EQUAL(1.0, pDoc->GetValue(ScAddress(3, 1, 0))); // D2
    CPPUNIT_ASSERT_EQUAL(2.0, pDoc->GetValue(ScAddress(3, 2, 0))); // D3
    CPPUNIT_ASSERT_EQUAL(4.0, pDoc->GetValue(ScAddress(3, 3, 0))); // D4
    CPPUNIT_ASSERT_EQUAL(CELLTYPE_NONE, pDoc->GetCellType(ScAddress(3, 4, 0))); // D5 cleared
}

CPPUNIT_TEST_FIXTURE(ScUiCalcTest2, testSetHyperlinkKeepSelection)
{
    // Given a Calc doc with "foo" in cell A1 and the cell cursor on A1:
    createScDoc();
    ScDocument* pDoc = getScDoc();
    pDoc->SetString(ScAddress(0, 0, 0), u"foo"_ustr);
    goToCell(u"A1"_ustr);

    // When dispatching .uno:SetHyperlink with Hyperlink.Text differing from the cell content,
    // but marked as a hint:
    cpo::uno::Sequence<beans::PropertyValue> aArgs = {
        comphelper::makePropertyValue(u"Hyperlink.Text"_ustr, cpo::uno::Any(u"mytext"_ustr)),
        comphelper::makePropertyValue(u"Hyperlink.TextIsHint"_ustr, cpo::uno::Any(true)),
        comphelper::makePropertyValue(u"Hyperlink.URL"_ustr,
                                      cpo::uno::Any(u"http://www.example.com"_ustr)),
    };
    dispatchCommand(mxComponent, u".uno:SetHyperlink"_ustr, aArgs);

    // Commit the input mode that InsertURLField left the cell in.
    ScModule::get()->InputEnterHandler();

    // Then make sure the cell's existing content is preserved as the URL field's
    // displayed text, not replaced by Hyperlink.Text:
    const EditTextObject* pEditText = pDoc->GetEditText(ScAddress(0, 0, 0));
    CPPUNIT_ASSERT(pEditText);
    const SvxFieldData* pField = pEditText->GetFieldData(0, 0, css::text::textfield::Type::URL);
    auto pURLField = dynamic_cast<const SvxURLField*>(pField);
    CPPUNIT_ASSERT(pURLField);
    // Without the accompanying fix in place, this test would have failed with:
    // - Expected: foo
    // - Actual  : mytext
    // i.e. the cell content was lost, the provided text hint was used.
    CPPUNIT_ASSERT_EQUAL(u"foo"_ustr, pURLField->GetRepresentation());
}

CPPUNIT_TEST_FIXTURE(ScUiCalcTest2, testPasteKeepsRefToUncopiedTable)
{
    createScDoc();
    ScDocument* pDoc = getScDoc();

    insertStringToCell(u"A1"_ustr, u"Value");
    insertStringToCell(u"A2"_ustr, u"10");
    insertStringToCell(u"A3"_ustr, u"20");

    auto pTable = std::make_unique<ScDBData>(u"Table1"_ustr, 0, 0, 0, 0, 2, true, true);
    ScTableStyleParam aStyleParam;
    aStyleParam.maStyleID = u"TableStyleMedium2"_ustr;
    pTable->SetTableStyleInfo(aStyleParam);
    CPPUNIT_ASSERT(pDoc->GetDBCollection()->getNamedDBs().insert(std::move(pTable)));

    insertStringToCell(u"C1"_ustr, u"=SUM(Table1[Value])");
    CPPUNIT_ASSERT_EQUAL(30.0, pDoc->GetValue(ScAddress(2, 0, 0)));

    goToCell(u"C1"_ustr);
    dispatchCommand(mxComponent, u".uno:Copy"_ustr, {});
    goToCell(u"C5"_ustr);
    dispatchCommand(mxComponent, u".uno:Paste"_ustr, {});

    // Without the fix in place, this test would have failed with:
    // - Expected: =SUM(Table1[Value])
    // - Actual  : =SUM(#REF!)
    CPPUNIT_ASSERT_EQUAL(u"=SUM(Table1[Value])"_ustr, pDoc->GetFormula(2, 4, 0));
    CPPUNIT_ASSERT_EQUAL(30.0, pDoc->GetValue(ScAddress(2, 4, 0)));
}

CPPUNIT_TEST_FIXTURE(ScUiCalcTest2, testPasteTableWithFormulaRebindsRef)
{
    createScDoc();
    ScDocument* pDoc = getScDoc();

    insertStringToCell(u"A1"_ustr, u"Value");
    insertStringToCell(u"A2"_ustr, u"10");
    insertStringToCell(u"A3"_ustr, u"20");

    auto pTable = std::make_unique<ScDBData>(u"Table1"_ustr, 0, 0, 0, 0, 2, true, true);
    ScTableStyleParam aStyleParam;
    aStyleParam.maStyleID = u"TableStyleMedium2"_ustr;
    pTable->SetTableStyleInfo(aStyleParam);
    CPPUNIT_ASSERT(pDoc->GetDBCollection()->getNamedDBs().insert(std::move(pTable)));

    insertStringToCell(u"C1"_ustr, u"=SUM(Table1[Value])");
    CPPUNIT_ASSERT_EQUAL(30.0, pDoc->GetValue(ScAddress(2, 0, 0)));

    goToCell(u"A1:C3"_ustr);
    dispatchCommand(mxComponent, u".uno:Copy"_ustr, {});
    goToCell(u"A10"_ustr);
    dispatchCommand(mxComponent, u".uno:Paste"_ustr, {});

    CPPUNIT_ASSERT(pDoc->GetDBCollection()->getNamedDBs().findByUpperName(u"TABLE12"_ustr));
    CPPUNIT_ASSERT_EQUAL(u"=SUM(Table12[Value])"_ustr, pDoc->GetFormula(2, 9, 0));
    CPPUNIT_ASSERT_EQUAL(30.0, pDoc->GetValue(ScAddress(2, 9, 0)));
}

CPPUNIT_TEST_FIXTURE(ScUiCalcTest2, testPasteToOtherSheetKeepsRefToUncopiedTable)
{
    createScDoc();
    ScDocument* pDoc = getScDoc();

    insertStringToCell(u"A1"_ustr, u"Value");
    insertStringToCell(u"A2"_ustr, u"10");
    insertStringToCell(u"A3"_ustr, u"20");

    auto pTable = std::make_unique<ScDBData>(u"Table1"_ustr, 0, 0, 0, 0, 2, true, true);
    ScTableStyleParam aStyleParam;
    aStyleParam.maStyleID = u"TableStyleMedium2"_ustr;
    pTable->SetTableStyleInfo(aStyleParam);
    CPPUNIT_ASSERT(pDoc->GetDBCollection()->getNamedDBs().insert(std::move(pTable)));

    insertStringToCell(u"C1"_ustr, u"=SUM(Table1[Value])");
    CPPUNIT_ASSERT_EQUAL(30.0, pDoc->GetValue(ScAddress(2, 0, 0)));

    insertNewSheet(*pDoc);
    goToCell(u"$Sheet1.C1"_ustr);
    dispatchCommand(mxComponent, u".uno:Copy"_ustr, {});
    goToCell(u"$NewTab.C1"_ustr);
    dispatchCommand(mxComponent, u".uno:Paste"_ustr, {});

    CPPUNIT_ASSERT_EQUAL(u"=SUM(Table1[Value])"_ustr, pDoc->GetFormula(2, 0, 1));
    CPPUNIT_ASSERT_EQUAL(30.0, pDoc->GetValue(ScAddress(2, 0, 1)));
}

CPPUNIT_TEST_FIXTURE(ScUiCalcTest2, testAutomaticSpellCheckingDefault)
{
    createScDoc();

    ScTabViewShell* pViewShell = getViewShell();
    CPPUNIT_ASSERT(pViewShell);

    SvtLinguConfig aLinguConfig;
    SvtLinguOptions aLinguOptions;
    aLinguConfig.GetOptions(aLinguOptions);
    const bool bSharedSpellAuto = aLinguOptions.bIsSpellAuto;

    // Each application keeps its own automatic spell checking setting, and Calc's
    // starts off
    CPPUNIT_ASSERT(!ScModule::GetAutoSpellProperty());
    CPPUNIT_ASSERT(!pViewShell->IsAutoSpell());

    // Tools - Automatic Spell Checking turns it on again
    dispatchCommand(mxComponent, u".uno:SpellOnline"_ustr, {});
    CPPUNIT_ASSERT(ScModule::GetAutoSpellProperty());
    CPPUNIT_ASSERT(pViewShell->IsAutoSpell());

    // and the same toggle turns it back off
    dispatchCommand(mxComponent, u".uno:SpellOnline"_ustr, {});
    CPPUNIT_ASSERT(!ScModule::GetAutoSpellProperty());
    CPPUNIT_ASSERT(!pViewShell->IsAutoSpell());

    // none of which touches the shared linguistic option
    aLinguConfig.GetOptions(aLinguOptions);
    CPPUNIT_ASSERT_EQUAL(bSharedSpellAuto, aLinguOptions.bIsSpellAuto);
}

namespace
{
// Prints the document once and collects the cell text of each page, in drawing order. The
// printer records into a metafile, so this is the text that would have reached the paper.
std::vector<std::vector<OUString>>
lcl_getPrintedPages(const uno::Reference<lang::XComponent>& xComponent, Printer* pPrinter)
{
    rtl::Reference<VCLXDevice> pVclDevice = new VCLXDevice();
    pVclDevice->SetOutputDevice(pPrinter);

    uno::Reference<view::XRenderable> xRenderable(xComponent, uno::UNO_QUERY_THROW);
    cpo::uno::Any aSelection(xComponent);

    std::vector<beans::PropertyValue> aOptions{
        comphelper::makePropertyValue(u"RenderDevice"_ustr,
                                      uno::Reference<awt::XDevice>(pVclDevice)),
        comphelper::makePropertyValue(u"IsPrinter"_ustr, true),
        comphelper::makePropertyValue(u"IsLastPage"_ustr, false),
    };

    sal_Int32 nPages
        = xRenderable->getRendererCount(aSelection, comphelper::containerToSequence(aOptions));

    std::vector<std::vector<OUString>> aPages;
    for (sal_Int32 nPage = 0; nPage < nPages; ++nPage)
    {
        aOptions.back().Value <<= (nPage + 1 == nPages);
        cpo::uno::Sequence<beans::PropertyValue> aSequence
            = comphelper::containerToSequence(aOptions);

        GDIMetaFile aMetaFile;
        pPrinter->SetConnectMetaFile(&aMetaFile);
        xRenderable->getRenderer(nPage, aSelection, aSequence);
        xRenderable->render(nPage, aSelection, aSequence);
        pPrinter->SetConnectMetaFile(nullptr);

        std::vector<OUString> aTexts;
        for (size_t nAction = 0; nAction < aMetaFile.GetActionSize(); ++nAction)
        {
            MetaAction* pAction = aMetaFile.GetAction(nAction);
            OUString aText;
            if (pAction->GetType() == MetaActionType::TEXTARRAY)
                aText = static_cast<MetaTextArrayAction*>(pAction)->GetText();
            else if (pAction->GetType() == MetaActionType::TEXT)
                aText = static_cast<MetaTextAction*>(pAction)->GetText();
            else if (pAction->GetType() == MetaActionType::STRETCHTEXT)
                aText = static_cast<MetaStretchTextAction*>(pAction)->GetText();
            if (aText.startsWith(u"row"))
                aTexts.push_back(aText);
        }
        aPages.push_back(std::move(aTexts));
    }
    return aPages;
}

// Names the first and the last cell of every page on one line. A failure then shows which rows
// each page carried.
OUString lcl_describePages(const std::vector<std::vector<OUString>>& rPages)
{
    OUStringBuffer aBuffer;
    for (const auto& rPage : rPages)
    {
        if (!aBuffer.isEmpty())
            aBuffer.append(" ");
        if (rPage.empty())
            aBuffer.append("empty");
        else
            aBuffer.append(rPage.front() + ".." + rPage.back());
    }
    return aBuffer.makeStringAndClear();
}
}

CPPUNIT_TEST_FIXTURE(ScUiCalcTest2, testTdf171366)
{
    // The sheet holds 100 rows on A4 portrait paper. That is few enough per landscape page that
    // the two orientations break the sheet at different rows.
    createScDoc("tdf171366.fods");

    // The view shell hands back the document's own printer, which is the one a print job uses.
    SfxViewShell* pViewShell = getViewShell();
    SfxPrinter* pPrinter = pViewShell->GetPrinter(true);
    CPPUNIT_ASSERT(pPrinter);

    // The Print Dialog turns the paper size itself and hands it on in 1/100 mm.
    const Size aTurnedPaper(29700, 21001);

    // The user chooses Landscape in the Print Dialog. The dialog gives the printer the turned
    // size and marks the printer as carrying a setting of its own.
    pPrinter->SetPrintPageSize(aTurnedPaper);
    pPrinter->SetOrientation(Orientation::Landscape);
    pPrinter->SetUsePrintDialogSetting(true);
    const OUString aFromDialog = lcl_describePages(lcl_getPrintedPages(mxComponent, pPrinter));

    // The user makes the same turn in Format - Page Style instead. That path always worked.
    pPrinter->SetUsePrintDialogSetting(false);
    uno::Reference<style::XStyleFamiliesSupplier> xSupplier(mxComponent, uno::UNO_QUERY_THROW);
    uno::Reference<container::XNameAccess> xPageStyles(
        xSupplier->getStyleFamilies()->getStyleFamilyByName(u"PageStyles"_ustr), uno::UNO_QUERY_THROW);
    uno::Reference<beans::XPropertySet> xPageStyle(xPageStyles->getByName(u"Default"_ustr),
                                                   uno::UNO_QUERY_THROW);
    xPageStyle->setPropertyValue(u"IsLandscape"_ustr, cpo::uno::Any(true));
    xPageStyle->setPropertyValue(
        u"Size"_ustr, cpo::uno::Any(awt::Size(aTurnedPaper.Width(), aTurnedPaper.Height())));
    const OUString aFromPageStyle = lcl_describePages(lcl_getPrintedPages(mxComponent, pPrinter));

    // Turning the paper in the Print Dialog splits the sheet the same way as turning it in the
    // page style. Without the accompanying fix, only the first page was laid out for landscape
    // paper and the rest kept the portrait splits, so this test failed with:
    // - Expected: row1..row37 row38..row74 row75..row100
    // - Actual  : row1..row37 row57..row100 empty
    CPPUNIT_ASSERT_EQUAL(aFromPageStyle, aFromDialog);
}

CPPUNIT_TEST_FIXTURE(ScUiCalcTest2, testPasteWriterTextAndImage)
{
    createScDoc();
    ScDocument* pDoc = getScDoc();

    // Given a Writer document with a paragraph of text and an image anchored to one of its
    // characters, all of it copied:
    mxComponent2 = loadFromDesktop(createFileURL(u"text-and-image.fodt"));
    dispatchCommand(mxComponent2, u".uno:SelectAll"_ustr, {});
    dispatchCommand(mxComponent2, u".uno:Copy"_ustr, {});

    // When pasting it into Calc:
    shareClipboard(mxComponent2, mxComponent); // for Kit case
    dispatchCommand(mxComponent, u".uno:Paste"_ustr, {});

    // Then the image arrives too:
    ScDrawLayer* pDrawLayer = pDoc->GetDrawLayer();
    CPPUNIT_ASSERT(pDrawLayer);
    const SdrPage* pPage = pDrawLayer->GetPage(0);
    CPPUNIT_ASSERT(pPage);
    // Without the accompanying fix in place, this test would have failed with:
    // - Expected: 1
    // - Actual  : 0
    // i.e. the image was lost, only the text was pasted.
    CPPUNIT_ASSERT_EQUAL(static_cast<size_t>(1), pPage->GetObjCount());
}

CPPUNIT_TEST_FIXTURE(ScUiCalcTest2, testTdf173709HyperlinkTitle)
{
    // Given an empty cell:
    createScDoc();
    goToCell(u"A1"_ustr);
    ScTabViewShell* pView = getViewShell();

    // When the Hyperlink dialog sets a link with a title:
    SvxHyperlinkItem aItem(SID_HYPERLINK_SETLINK);
    aItem.SetURL(u"https://example.org/"_ustr);
    aItem.SetName(u"example"_ustr);
    aItem.SetTitle(u"Example site"_ustr);
    aItem.SetInsertMode(HLINK_FIELD);
    pView->GetViewFrame().GetDispatcher()->ExecuteList(SID_HYPERLINK_SETLINK,
                                                       SfxCallMode::SYNCHRON, { &aItem });
    // The link is inserted in edit mode, commit it:
    ScModule::get()->InputEnterHandler();

    // Then the URL field in the cell has the title:
    ScDocument* pDoc = getScDoc();
    const EditTextObject* pEditText = pDoc->GetEditText(ScAddress(0, 0, 0));
    CPPUNIT_ASSERT(pEditText);
    auto pURLField = dynamic_cast<const SvxURLField*>(
        pEditText->GetFieldData(0, 0, text::textfield::Type::URL));
    CPPUNIT_ASSERT(pURLField);
    // Without the accompanying fix in place, this test would have failed, the title was lost.
    CPPUNIT_ASSERT_EQUAL(u"Example site"_ustr, pURLField->GetTitle());

    // And the dialog shows the title when the link is edited again:
    std::unique_ptr<SvxHyperlinkItem> pState;
    pView->GetViewFrame().GetBindings().QueryState(SID_HYPERLINK_GETLINK, pState);
    CPPUNIT_ASSERT(pState);
    CPPUNIT_ASSERT_EQUAL(u"Example site"_ustr, pState->GetTitle());
    CPPUNIT_ASSERT(pState->GetShowTitle());
}

CPPUNIT_TEST_FIXTURE(ScUiCalcTest2, testTdf173709HyperlinkTitleTextBox)
{
    // Given a text box with a selected character:
    createScDoc();
    ScDocument* pDoc = getScDoc();
    ScDrawLayer* pDrawLayer = pDoc->GetDrawLayer();
    CPPUNIT_ASSERT(pDrawLayer);
    rtl::Reference<SdrRectObj> pRect
        = new SdrRectObj(*pDrawLayer, tools::Rectangle(1000, 1000, 5000, 5000));
    pDrawLayer->GetPage(0)->InsertObject(pRect.get());
    ScTabViewShell* pViewShell = getViewShell();
    SdrView* pView = pViewShell->GetScDrawView();
    pView->MarkObj(pRect.get(), pView->GetSdrPageView());
    SfxBoolItem aCreateDirectly(FN_PARAM_1, false);
    pViewShell->GetViewFrame().GetDispatcher()->ExecuteList(SID_DRAW_TEXT, SfxCallMode::SYNCHRON,
                                                            { &aCreateDirectly });
    pView->SdrBeginTextEdit(pRect.get());
    OutlinerView* pOlView = pView->GetTextEditOutlinerView();
    CPPUNIT_ASSERT(pOlView);
    pOlView->InsertText(u"f"_ustr);
    pOlView->SetSelection(ESelection(0, 0, 0, 1));

    // When the Hyperlink dialog sets a link with a title:
    SvxHyperlinkItem aItem(SID_HYPERLINK_SETLINK);
    aItem.SetURL(u"https://example.org/"_ustr);
    aItem.SetName(u"f"_ustr);
    aItem.SetTitle(u"Example site"_ustr);
    aItem.SetInsertMode(HLINK_FIELD);
    pViewShell->GetViewFrame().GetDispatcher()->ExecuteList(SID_HYPERLINK_SETLINK,
                                                            SfxCallMode::SYNCHRON, { &aItem });

    // Then the dialog shows the title when the link is edited again:
    pOlView->SetSelection(ESelection(0, 0, 0, 1));
    std::unique_ptr<SvxHyperlinkItem> pState;
    pViewShell->GetViewFrame().GetBindings().QueryState(SID_HYPERLINK_GETLINK, pState);
    CPPUNIT_ASSERT(pState);
    // Without the accompanying fix in place, this test would have failed, the title was lost.
    CPPUNIT_ASSERT_EQUAL(u"Example site"_ustr, pState->GetTitle());
    CPPUNIT_ASSERT(pState->GetShowTitle());

    // And the URL field has the title:
    pView->SdrEndTextEdit();
    const OutlinerParaObject* pOPO = pRect->GetOutlinerParaObject();
    CPPUNIT_ASSERT(pOPO);
    auto pURLField = dynamic_cast<const SvxURLField*>(
        pOPO->GetTextObject().GetFieldData(0, 0, text::textfield::Type::URL));
    CPPUNIT_ASSERT(pURLField);
    CPPUNIT_ASSERT_EQUAL(u"Example site"_ustr, pURLField->GetTitle());
}

namespace
{
ScChangeActionState lcl_getChangeState(ScDocShell& rDocSh, const ScAddress& rPos)
{
    ScChangeAction* pAction = rDocSh.GetChangeAction(rPos);
    CPPUNIT_ASSERT(pAction);
    return pAction->GetState();
}
}

CPPUNIT_TEST_FIXTURE(ScUiCalcTest2, testAcceptRejectTrackedChange)
{
    createScDoc();
    ScDocument* pDoc = getScDoc();
    ScDocShell* pDocSh = getScDocShell();

    // Given three tracked edits:
    dispatchCommand(mxComponent, u".uno:TraceChangeMode"_ustr, {});
    insertStringToCell(u"A1"_ustr, u"a");
    insertStringToCell(u"A2"_ustr, u"b");
    insertStringToCell(u"A3"_ustr, u"c");

    // When accepting the one at the cursor, only that one is accepted:
    goToCell(u"A2"_ustr);
    dispatchCommand(mxComponent, u".uno:AcceptTrackedChange"_ustr, {});
    CPPUNIT_ASSERT_EQUAL(SC_CAS_ACCEPTED, lcl_getChangeState(*pDocSh, ScAddress(0, 1, 0)));
    CPPUNIT_ASSERT_EQUAL(u"b"_ustr, pDoc->GetString(ScAddress(0, 1, 0)));
    CPPUNIT_ASSERT_EQUAL(SC_CAS_VIRGIN, lcl_getChangeState(*pDocSh, ScAddress(0, 0, 0)));

    // When rejecting the one at the cursor, its edit is undone:
    goToCell(u"A3"_ustr);
    dispatchCommand(mxComponent, u".uno:RejectTrackedChange"_ustr, {});
    CPPUNIT_ASSERT_EQUAL(u""_ustr, pDoc->GetString(ScAddress(0, 2, 0)));
    CPPUNIT_ASSERT_EQUAL(SC_CAS_VIRGIN, lcl_getChangeState(*pDocSh, ScAddress(0, 0, 0)));

    // When going to the previous change from below, the one left pending is selected,
    // the handled ones are skipped:
    goToCell(u"C5"_ustr);
    dispatchCommand(mxComponent, u".uno:PreviousTrackedChange"_ustr, {});
    checkCurrentCursorPosition(*pDocSh, u"A1");

    // and going on wraps around to the same one:
    dispatchCommand(mxComponent, u".uno:NextTrackedChange"_ustr, {});
    checkCurrentCursorPosition(*pDocSh, u"A1");
}

CPPUNIT_TEST_FIXTURE(ScUiCalcTest2, testAcceptRejectAllTrackedChanges)
{
    createScDoc();
    ScDocument* pDoc = getScDoc();
    ScDocShell* pDocSh = getScDocShell();

    dispatchCommand(mxComponent, u".uno:TraceChangeMode"_ustr, {});
    insertStringToCell(u"A1"_ustr, u"a");
    insertStringToCell(u"B2"_ustr, u"b");
    insertStringToCell(u"A3"_ustr, u"c");

    // Accepting and moving on selects the next change in reading order, not in
    // recording order:
    goToCell(u"A1"_ustr);
    dispatchCommand(mxComponent, u".uno:AcceptTrackedChangeToNext"_ustr, {});
    CPPUNIT_ASSERT_EQUAL(SC_CAS_ACCEPTED, lcl_getChangeState(*pDocSh, ScAddress(0, 0, 0)));
    checkCurrentCursorPosition(*pDocSh, u"B2");

    // Rejecting all undoes every edit still pending:
    dispatchCommand(mxComponent, u".uno:RejectAllTrackedChanges"_ustr, {});
    CPPUNIT_ASSERT_EQUAL(u"a"_ustr, pDoc->GetString(ScAddress(0, 0, 0)));
    CPPUNIT_ASSERT_EQUAL(u""_ustr, pDoc->GetString(ScAddress(1, 1, 0)));
    CPPUNIT_ASSERT_EQUAL(u""_ustr, pDoc->GetString(ScAddress(0, 2, 0)));

    // Accepting all leaves nothing to accept:
    insertStringToCell(u"C3"_ustr, u"d");
    dispatchCommand(mxComponent, u".uno:AcceptAllTrackedChanges"_ustr, {});
    CPPUNIT_ASSERT_EQUAL(SC_CAS_ACCEPTED, lcl_getChangeState(*pDocSh, ScAddress(2, 2, 0)));
    CPPUNIT_ASSERT(pDocSh->GetPendingChangeActions().empty());
}

CPPUNIT_TEST_FIXTURE(ScUiCalcTest2, testPasteIntoEmptyCellIsTrackedChange)
{
    createScDoc();
    ScDocument* pDoc = getScDoc();

    // Given a document that records changes, with a typed value in A1:
    dispatchCommand(mxComponent, u".uno:TraceChangeMode"_ustr, {});
    ScChangeTrack* pChangeTrack = pDoc->GetChangeTrack();
    CPPUNIT_ASSERT(pChangeTrack);
    insertStringToCell(u"A1"_ustr, u"hello");
    CPPUNIT_ASSERT_EQUAL(static_cast<sal_uLong>(1), pChangeTrack->GetActionMax());

    // When A1 is copied and pasted into the empty cell C3:
    goToCell(u"A1"_ustr);
    dispatchCommand(mxComponent, u".uno:Copy"_ustr, {});
    goToCell(u"C3"_ustr);
    dispatchCommand(mxComponent, u".uno:Paste"_ustr, {});
    CPPUNIT_ASSERT_EQUAL(u"hello"_ustr, pDoc->GetString(ScAddress(2, 2, 0)));

    // Then the paste is recorded as a change of C3.
    // Without the fix in place, this test would have failed with:
    // - Expected: 2
    // - Actual  : 1
    CPPUNIT_ASSERT_EQUAL(static_cast<sal_uLong>(2), pChangeTrack->GetActionMax());
    const ScChangeAction* pAction = pChangeTrack->GetLast();
    CPPUNIT_ASSERT_EQUAL(ScChangeActionType::Content, pAction->GetType());
    CPPUNIT_ASSERT_EQUAL(ScAddress(2, 2, 0), pAction->GetBigRange().aStart.MakeAddress(*pDoc));
}

CPPUNIT_TEST_FIXTURE(ScUiCalcTest2, testPasteRepeatedBlockKeepsFontHeight)
{
    // A block pasted into a taller range gives every repeat of its 14pt row the height of that
    // font, also on the rows where cells outside the block differ from the rows one block above.
    createScDoc();
    ScDocument* pDoc = getScDoc();

    pDoc->SetString(ScAddress(0, 0, 0), u"14pt"_ustr);
    pDoc->SetString(ScAddress(0, 1, 0), u"default"_ustr);
    pDoc->SetString(ScAddress(0, 2, 0), u"default"_ustr);
    ScPatternAttr aMidFont(pDoc->getCellAttributeHelper());
    aMidFont.ItemSetPut(SvxFontHeightItem(280, 100, ATTR_FONT_HEIGHT));
    pDoc->ApplyPatternAreaTab(0, 0, 0, 0, 0, aMidFont);

    // Column D is the last column of the sheet, and the 40pt row 151 sits right below a row that
    // repeats the 14pt row of the block.
    pDoc->SetString(ScAddress(3, 150, 0), u"default"_ustr);
    pDoc->SetValue(ScAddress(3, 151, 0), 42.0);
    ScPatternAttr aBigFont(pDoc->getCellAttributeHelper());
    aBigFont.ItemSetPut(SvxFontHeightItem(800, 100, ATTR_FONT_HEIGHT));
    pDoc->ApplyPatternAreaTab(3, 151, 3, 151, 0, aBigFont);

    goToCell(u"A1:A3"_ustr);
    dispatchCommand(mxComponent, u".uno:Copy"_ustr, {});
    goToCell(u"A4:A300"_ustr);
    dispatchCommand(mxComponent, u".uno:Paste"_ustr, {});

    const sal_uInt16 nMidFontHeight = pDoc->GetRowHeight(3, 0);
    CPPUNIT_ASSERT_GREATER(pDoc->GetRowHeight(4, 0), nMidFontHeight);
    for (SCROW nRow = 6; nRow < 300; nRow += 3)
    {
        CPPUNIT_ASSERT_EQUAL_MESSAGE(OString("row " + OString::number(nRow)).getStr(),
                                     nMidFontHeight, pDoc->GetRowHeight(nRow, 0));
    }
    CPPUNIT_ASSERT_GREATER(nMidFontHeight, pDoc->GetRowHeight(151, 0));
}

CPPUNIT_TEST_FIXTURE(ScUiCalcTest2, testPasteIntoWholeColumnPastesOnce)
{
    // A block pasted into a selection of whole columns lands once at the top, into the rows that
    // a filter shows. A range of rows taller than the block still takes it repeated.
    createScDoc();
    ScDocument* pDoc = getScDoc();

    pDoc->SetString(ScAddress(0, 0, 0), u"one"_ustr);
    pDoc->SetString(ScAddress(0, 1, 0), u"two"_ustr);
    pDoc->SetString(ScAddress(0, 2, 0), u"three"_ustr);
    goToCell(u"A1:A3"_ustr);
    dispatchCommand(mxComponent, u".uno:Copy"_ustr, {});

    goToCell(u"B:B"_ustr);
    dispatchCommand(mxComponent, u".uno:Paste"_ustr, {});
    CPPUNIT_ASSERT_EQUAL(u"one"_ustr, pDoc->GetString(ScAddress(1, 0, 0)));
    CPPUNIT_ASSERT_EQUAL(u"three"_ustr, pDoc->GetString(ScAddress(1, 2, 0)));
    CPPUNIT_ASSERT(!pDoc->HasData(1, 3, 0));
    CPPUNIT_ASSERT(!pDoc->HasData(1, pDoc->MaxRow(), 0));

    // Row 2 is filtered, so the block goes to rows 1, 3 and 4.
    pDoc->SetRowFiltered(1, 1, 0, true);
    pDoc->SetRowHidden(1, 1, 0, true);
    goToCell(u"C:C"_ustr);
    dispatchCommand(mxComponent, u".uno:Paste"_ustr, {});
    CPPUNIT_ASSERT_EQUAL(u"one"_ustr, pDoc->GetString(ScAddress(2, 0, 0)));
    CPPUNIT_ASSERT(!pDoc->HasData(2, 1, 0));
    CPPUNIT_ASSERT_EQUAL(u"two"_ustr, pDoc->GetString(ScAddress(2, 2, 0)));
    CPPUNIT_ASSERT_EQUAL(u"three"_ustr, pDoc->GetString(ScAddress(2, 3, 0)));
    CPPUNIT_ASSERT(!pDoc->HasData(2, 4, 0));
    pDoc->SetRowFiltered(1, 1, 0, false);
    pDoc->SetRowHidden(1, 1, 0, false);

    goToCell(u"D1:D9"_ustr);
    dispatchCommand(mxComponent, u".uno:Paste"_ustr, {});
    CPPUNIT_ASSERT_EQUAL(u"one"_ustr, pDoc->GetString(ScAddress(3, 3, 0)));
    CPPUNIT_ASSERT_EQUAL(u"three"_ustr, pDoc->GetString(ScAddress(3, 8, 0)));
}

namespace
{
/// The page style of the first sheet.
SfxStyleSheetBase* getFirstPageStyle(ScDocument& rDoc)
{
    return rDoc.GetStyleSheetPool()->Find(rDoc.GetPageStyle(0), SfxStyleFamily::Page);
}

/// A header or footer content item whose left area is rLeft and centre area is rCenter.
ScPageHFItem makeContent(ScDocument& rDoc, TypedWhichId<ScPageHFItem> nWhich,
                         const OUString& rLeft, const OUString& rCenter)
{
    ScFieldEditEngine& rEngine = rDoc.GetEditEngine();
    ScPageHFItem aContent(nWhich);
    rEngine.SetTextCurrentDefaults(rLeft);
    aContent.SetLeftArea(rEngine.CreateTextObject());
    rEngine.SetTextCurrentDefaults(rCenter);
    aContent.SetCenterArea(rEngine.CreateTextObject());
    return aContent;
}

/// Changes that switch the header off, make left, right and first pages differ, and write "Mine"
/// and "Other" into the left and centre areas of the header.
SfxItemSet makeHeaderChanges(ScDocument& rDoc, const SfxItemSet& rStyleSet)
{
    SfxItemSet aChanges(rStyleSet);
    SfxItemSet aHeaderSet(rStyleSet.Get(ATTR_PAGE_HEADERSET).GetItemSet());
    aHeaderSet.Put(SfxBoolItem(ATTR_PAGE_ON, false));
    aHeaderSet.Put(SfxBoolItem(ATTR_PAGE_SHARED, false));
    aHeaderSet.Put(SfxBoolItem(ATTR_PAGE_SHARED_FIRST, false));
    aChanges.Put(SvxSetItem(ATTR_PAGE_HEADERSET, aHeaderSet));
    aChanges.Put(makeContent(rDoc, ATTR_PAGE_HEADERRIGHT, u"Mine"_ustr, u"Other"_ustr));
    return aChanges;
}

/// Stores a security label whose marking is "SECRET//X" in the document xComponent.
void storeLabel(const uno::Reference<lang::XComponent>& xComponent)
{
    svx::seclabel::StanagLabel aLabel;
    aLabel.aPolicyId = u"urn:oid:1.2.826.0.1310.1.2.0"_ustr;
    aLabel.aClassification = u"SECRET"_ustr;
    aLabel.aCreationDateTime = u"2026-06-21T10:00:00Z"_ustr;
    aLabel.aMarking = u"SECRET//X"_ustr;
    svx::seclabel::storeLabelPart(
        uno::Reference<frame::XModel>(xComponent, uno::UNO_QUERY), aLabel.toBindingXml(),
        svx::seclabel::buildItemProps(u"{B6E4D8A1-1A35-4F0E-9B7A-71F4C0F5E0D3}"_ustr,
                                      svx::seclabel::STANAG_BINDING_SCHEMA));
}

/// Gives the header of the first page style the centre text rCenter, switched on and shared.
void setHeader(ScDocument& rDoc, const OUString& rCenter)
{
    SfxItemSet& rStyleSet = getFirstPageStyle(rDoc)->GetItemSet();
    SfxItemSet aHeaderSet(rStyleSet.Get(ATTR_PAGE_HEADERSET).GetItemSet());
    aHeaderSet.Put(SfxBoolItem(ATTR_PAGE_ON, true));
    aHeaderSet.Put(SfxBoolItem(ATTR_PAGE_SHARED, true));
    aHeaderSet.Put(SfxBoolItem(ATTR_PAGE_SHARED_FIRST, true));
    rStyleSet.Put(SvxSetItem(ATTR_PAGE_HEADERSET, aHeaderSet));
    rStyleSet.Put(makeContent(rDoc, ATTR_PAGE_HEADERRIGHT, OUString(), rCenter));
}

/// Checks that the header of rStyleSet is still on, shared, and centred on the marking.
void checkMarkingKept(const SfxItemSet& rStyleSet)
{
    const SfxItemSet& rHeaderSet = rStyleSet.Get(ATTR_PAGE_HEADERSET).GetItemSet();
    CPPUNIT_ASSERT(rHeaderSet.Get(ATTR_PAGE_ON).GetValue());
    CPPUNIT_ASSERT(rHeaderSet.Get(ATTR_PAGE_SHARED).GetValue());
    CPPUNIT_ASSERT(rHeaderSet.Get(ATTR_PAGE_SHARED_FIRST).GetValue());
    CPPUNIT_ASSERT_EQUAL(u"SECRET//X"_ustr,
                         rStyleSet.Get(ATTR_PAGE_HEADERRIGHT).GetCenterArea()->GetText(0));
}
}

CPPUNIT_TEST_FIXTURE(ScUiCalcTest2, testSecurityLabelMarkingKeepsHeader)
{
    // A labelled spreadsheet whose header is centred on the marking:
    createScDoc();
    ScDocument* pDoc = getScDoc();
    storeLabel(mxComponent);
    setHeader(*pDoc, u"SECRET//X"_ustr);
    SfxStyleSheetBase* pStyle = getFirstPageStyle(*pDoc);

    // A header dialog result that switches the header off, makes the pages differ and replaces
    // the marking keeps the header and the marking, and still changes the left area:
    pDoc->ModifyStyleSheet(*pStyle, makeHeaderChanges(*pDoc, pStyle->GetItemSet()));
    checkMarkingKept(pStyle->GetItemSet());
    CPPUNIT_ASSERT_EQUAL(
        u"Mine"_ustr,
        pStyle->GetItemSet().Get(ATTR_PAGE_HEADERRIGHT).GetLeftArea()->GetText(0));

    // So does the same change once it is already written into the style, as the page style
    // dialog and undo do:
    const SfxItemSet aOldSet(pStyle->GetItemSet());
    const SfxItemSet aChanges = makeHeaderChanges(*pDoc, aOldSet);
    pStyle->GetItemSet().Put(aChanges);
    pDoc->ModifyStyleSheet(*pStyle, aChanges, &aOldSet);
    checkMarkingKept(pStyle->GetItemSet());
}

CPPUNIT_TEST_FIXTURE(ScUiCalcTest2, testHeaderWithoutMarkingCanBeChanged)
{
    // Given a spreadsheet without a security label, whose header has the same centre text:
    createScDoc();
    ScDocument* pDoc = getScDoc();
    setHeader(*pDoc, u"SECRET//X"_ustr);

    // When a header dialog switches the header off, makes left and right pages differ, and
    // changes the left and centre areas:
    SfxStyleSheetBase* pStyle = getFirstPageStyle(*pDoc);
    pDoc->ModifyStyleSheet(*pStyle, makeHeaderChanges(*pDoc, pStyle->GetItemSet()));

    // Then every change applies:
    const SfxItemSet& rStyleSet = pStyle->GetItemSet();
    const SfxItemSet& rHeaderSet = rStyleSet.Get(ATTR_PAGE_HEADERSET).GetItemSet();
    CPPUNIT_ASSERT(!rHeaderSet.Get(ATTR_PAGE_ON).GetValue());
    CPPUNIT_ASSERT(!rHeaderSet.Get(ATTR_PAGE_SHARED).GetValue());
    CPPUNIT_ASSERT(!rHeaderSet.Get(ATTR_PAGE_SHARED_FIRST).GetValue());
    CPPUNIT_ASSERT_EQUAL(u"Other"_ustr,
                         rStyleSet.Get(ATTR_PAGE_HEADERRIGHT).GetCenterArea()->GetText(0));
}

CPPUNIT_PLUGIN_IMPLEMENT();

/* vim:set shiftwidth=4 softtabstop=4 expandtab: */
