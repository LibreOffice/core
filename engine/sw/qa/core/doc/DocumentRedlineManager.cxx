/* -*- Mode: C++; tab-width: 4; indent-tabs-mode: nil; c-basic-offset: 4 -*- */
/*
 * This file is part of the Collabora Office project.
 *
 * This Source Code Form is subject to the terms of the Mozilla Public
 * License, v. 2.0. If a copy of the MPL was not distributed with this
 * file, You can obtain one at http://mozilla.org/MPL/2.0/.
 */

#include <swmodeltestbase.hxx>

#include <editeng/wghtitem.hxx>
#include <editeng/postitem.hxx>
#include <comphelper/scopeguard.hxx>
#include <comphelper/propertyvalue.hxx>

#include <IDocumentRedlineAccess.hxx>
#include <docsh.hxx>
#include <redline.hxx>
#include <view.hxx>
#include <wrtsh.hxx>
#include <swmodule.hxx>
#include <strings.hrc>
#include <fchrfmt.hxx>
#include <ndtxt.hxx>
#include <IDocumentContentOperations.hxx>
#include <frameformats.hxx>
#include <fmtcntnt.hxx>
#include <fmtanchr.hxx>
#include <section.hxx>
#include <itabenum.hxx>

using namespace css;
using namespace ::cpo::uno;

namespace
{
/// Covers sw/source/core/doc/DocumentRedlineManager.cxx fixes.
class Test : public SwModelTestBase
{
public:
    Test()
        : SwModelTestBase(u"/sw/qa/core/doc/data/"_ustr)
    {
    }
};

CPPUNIT_TEST_FIXTURE(Test, testRedlineIns)
{
    // Given a document with an insert redline:
    createSwDoc("ins.docx");

    // When selecting BBB (a subset of the insert) and marking that as bold:
    SwDocShell* pDocShell = getSwDocShell();
    SwWrtShell* pWrtShell = pDocShell->GetWrtShell();
    pWrtShell->SttEndDoc(/*bStt=*/true);
    pWrtShell->Right(SwCursorSkipMode::Chars, /*bSelect=*/false, 3, /*bBasicCall=*/false);
    pWrtShell->Right(SwCursorSkipMode::Chars, /*bSelect=*/true, 3, /*bBasicCall=*/false);
    SwView& rView = pWrtShell->GetView();
    {
        SvxWeightItem aWeightItem(WEIGHT_BOLD, RES_CHRATR_WEIGHT);
        SfxItemSetFixed<RES_CHRATR_BEGIN, RES_CHRATR_END> aSet(rView.GetPool());
        aSet.Put(aWeightItem);
        pWrtShell->SetAttrSet(aSet);
    }

    // Then make sure BBB is covered by an insert-then-format redline:
    SwDoc* pDoc = getSwDocShell()->GetDoc();
    IDocumentRedlineAccess& rIDRA = pDoc->getIDocumentRedlineAccess();
    SwRedlineTable& rRedlines = rIDRA.GetRedlineTable();
    {
        // Without the accompanying fix in place, this test would have failed with:
        // - Expected: 1
        // - Actual  : 3
        // i.e. no redline was created for the format change.
        CPPUNIT_ASSERT_EQUAL(static_cast<size_t>(3), rRedlines.size());
        CPPUNIT_ASSERT_EQUAL(RedlineType::Insert, rRedlines[0]->GetType());
        const SwRedlineData& rRedlineData1 = rRedlines[1]->GetRedlineData(0);
        CPPUNIT_ASSERT_EQUAL(RedlineType::Format, rRedlineData1.GetType());
        CPPUNIT_ASSERT(rRedlineData1.Next());
        const SwRedlineData& rInnerRedlineData = *rRedlineData1.Next();
        CPPUNIT_ASSERT_EQUAL(RedlineType::Insert, rInnerRedlineData.GetType());
        CPPUNIT_ASSERT_EQUAL(RedlineType::Insert, rRedlines[2]->GetType());
    }

    // And when undoing:
    pWrtShell->Undo();

    // Then make sure we again have a single insert that covers all text:
    // Without the accompanying fix in place, this test would have failed with:
    // - Expected: 1
    // - Actual  : 2
    // i.e. the insert redline of BBB was lost on undo.
    CPPUNIT_ASSERT_EQUAL(static_cast<size_t>(1), rRedlines.size());
    CPPUNIT_ASSERT_EQUAL(RedlineType::Insert, rRedlines[0]->GetType());
    CPPUNIT_ASSERT_EQUAL(u"AAABBBCCC"_ustr, rRedlines[0]->GetText());

    // And when redoing:
    pWrtShell->Redo();

    // Then make sure we get <ins>AAA<format>BBB</format>CCC</ins>:
    {
        CPPUNIT_ASSERT_EQUAL(static_cast<size_t>(3), rRedlines.size());
        CPPUNIT_ASSERT_EQUAL(RedlineType::Insert, rRedlines[0]->GetType());
        const SwRedlineData& rRedlineData1 = rRedlines[1]->GetRedlineData(0);
        CPPUNIT_ASSERT_EQUAL(RedlineType::Format, rRedlineData1.GetType());
        // Without the accompanying fix in place, this test would have failed, the "format" redline
        // has no underlying "insert" redline.
        CPPUNIT_ASSERT(rRedlineData1.Next());
        const SwRedlineData& rInnerRedlineData = *rRedlineData1.Next();
        CPPUNIT_ASSERT_EQUAL(RedlineType::Insert, rInnerRedlineData.GetType());
        CPPUNIT_ASSERT_EQUAL(RedlineType::Insert, rRedlines[2]->GetType());
    }
}

CPPUNIT_TEST_FIXTURE(Test, testHighlightOnInsContext)
{
    // Given a document with "AAABBBCCC", where BBB is an insert redline by Alice:
    createSwDoc("ins-with-context.docx");
    SwDocShell* pDocShell = getSwDocShell();
    SwWrtShell* pWrtShell = pDocShell->GetWrtShell();

    // When selecting ABBBC (the last A of "AAA", BBB, the first C of "CCC") and highlighting
    // it as yellow:
    pWrtShell->SttEndDoc(/*bStt=*/true);
    pWrtShell->Right(SwCursorSkipMode::Chars, /*bSelect=*/false, 2, /*bBasicCall=*/false);
    pWrtShell->Right(SwCursorSkipMode::Chars, /*bSelect=*/true, 5, /*bBasicCall=*/false);
    cpo::uno::Sequence<beans::PropertyValue> aArgs = {
        comphelper::makePropertyValue(u"CharBackColor"_ustr,
                                      cpo::uno::Any(static_cast<sal_Int32>(0xffff00))),
    };
    dispatchCommand(mxComponent, u".uno:CharBackColor"_ustr, aArgs);

    // Then make sure we get format(A) + format-on-insert(BBB) + format(C), so the underlying
    // insert is preserved:
    SwDoc* pDoc = pDocShell->GetDoc();
    IDocumentRedlineAccess& rIDRA = pDoc->getIDocumentRedlineAccess();
    SwRedlineTable& rRedlines = rIDRA.GetRedlineTable();
    // Without the accompanying fix in place, this test would have failed with:
    // - Expected: 3
    // - Actual  : 1
    // i.e. we got a format redline, but lost the insert redline.
    CPPUNIT_ASSERT_EQUAL(static_cast<size_t>(3), rRedlines.size());

    // And when rejecting the first redline (the format on the last A of "AAA"):
    pWrtShell->RejectRedline(0, /*bDirect=*/false);

    // Then make sure the highlight is gone from that A:
    pWrtShell->SttEndDoc(/*bStt=*/true);
    pWrtShell->Right(SwCursorSkipMode::Chars, /*bSelect=*/false, 2, /*bBasicCall=*/false);
    pWrtShell->Right(SwCursorSkipMode::Chars, /*bSelect=*/true, 1, /*bBasicCall=*/false);
    SfxItemSetFixed<RES_CHRATR_BEGIN, RES_CHRATR_END - 1> aCharSet(pDoc->GetAttrPool());
    pWrtShell->GetCurAttr(aCharSet);
    // Without the accompanying fix in place, this test would have failed with:
    // - Expected: 32 (SfxItemState::DEFAULT)
    // - Actual  : 64 (SfxItemState::SET)
    // i.e. the brush item survived the reject.
    CPPUNIT_ASSERT_EQUAL(SfxItemState::DEFAULT,
                         aCharSet.GetItemState(RES_CHRATR_BACKGROUND, false));
}

CPPUNIT_TEST_FIXTURE(Test, testHideChangesFormatOnDelete)
{
    // Given a document with a format-on-delete hierarchical redline (the deleted text has a format
    // redline on top of the delete redline):
    createSwDoc("del-then-format.docx");

    // When hiding tracked changes:
    dispatchCommand(mxComponent, u".uno:ShowTrackedChanges"_ustr, {});

    // Then make sure the deleted text is also omitted from the layout, just like a plain delete
    // redline would be:
    xmlDocUniquePtr pXmlDoc = parseLayoutDump();
    OUString aPortion = getXPath(pXmlDoc, "//body/txt/SwParaPortion/SwLineLayout", "portion");
    // Without the accompanying fix in place, this test would have failed with:
    // - Expected:
    // - Actual  : BBB
    // i.e. only delete was hidden, delete-then-format was still visible.
    CPPUNIT_ASSERT_EQUAL(u""_ustr, aPortion);
}

CPPUNIT_TEST_FIXTURE(Test, testInsThenFormatSelf)
{
    // Given a document with <ins>A<format>B</format>C</ins> redlines, created by Alice:
    createSwDoc("ins-then-format-self.docx");
    SwModule* pModule = SwModule::get();
    pModule->SetRedlineAuthor(u"Alice"_ustr);
    comphelper::ScopeGuard g(
        [pModule] { pModule->SetRedlineAuthor(SwResId(STR_REDLINE_UNKNOWN_AUTHOR)); });
    SwDocShell* pDocShell = getSwDocShell();
    SwWrtShell* pWrtShell = pDocShell->GetWrtShell();
    pWrtShell->SttEndDoc(/*bStt=*/false);
    SwDoc* pDoc = pDocShell->GetDoc();
    IDocumentRedlineAccess& rIDRA = pDoc->getIDocumentRedlineAccess();
    SwRedlineTable& rRedlines = rIDRA.GetRedlineTable();
    CPPUNIT_ASSERT_EQUAL(static_cast<size_t>(3), rRedlines.size());
    pWrtShell->DelLeft();
    CPPUNIT_ASSERT_EQUAL(static_cast<size_t>(2), rRedlines.size());

    // When deleting B:
    pWrtShell->DelLeft();

    // Then make sure that B is removed from the document (since this is a self-insert):
    // Without the accompanying fix in place, this test would have failed with:
    // - Expected: 1
    // - Actual  : 2
    // i.e. a delete was created instead of removing the insert.
    CPPUNIT_ASSERT_EQUAL(static_cast<size_t>(1), rRedlines.size());
}

CPPUNIT_TEST_FIXTURE(Test, testFormatRedlineRecordOldCharStyle)
{
    // Given a document with one char style applied + redline record on:
    createSwDoc();
    SwDocShell* pDocShell = getSwDocShell();
    SwWrtShell* pWrtShell = pDocShell->GetWrtShell();
    pWrtShell->Insert(u"x"_ustr);
    pWrtShell->SelAll();
    cpo::uno::Sequence<beans::PropertyValue> aPropertyValues = {
        comphelper::makePropertyValue(u"Style"_ustr, cpo::uno::Any(u"Emphasis"_ustr)),
        comphelper::makePropertyValue(u"FamilyName"_ustr, cpo::uno::Any(u"CharacterStyles"_ustr)),
    };
    dispatchCommand(mxComponent, u".uno:StyleApply"_ustr, aPropertyValues);
    pDocShell->SetChangeRecording(true);

    // When changing to a second char style:
    aPropertyValues = {
        comphelper::makePropertyValue(u"Style"_ustr, cpo::uno::Any(u"Strong Emphasis"_ustr)),
        comphelper::makePropertyValue(u"FamilyName"_ustr, cpo::uno::Any(u"CharacterStyles"_ustr)),
    };
    dispatchCommand(mxComponent, u".uno:StyleApply"_ustr, aPropertyValues);

    // Then make sure the redline refers to the old char style and just to that:
    SwDoc* pDoc = pDocShell->GetDoc();
    IDocumentRedlineAccess& rIDRA = pDoc->getIDocumentRedlineAccess();
    SwRedlineTable& rRedlines = rIDRA.GetRedlineTable();
    CPPUNIT_ASSERT_EQUAL(static_cast<size_t>(1), rRedlines.size());
    const SwRangeRedline& rRedline = *rRedlines[0];
    CPPUNIT_ASSERT_EQUAL(RedlineType::Format, rRedline.GetType());
    auto pExtraData = dynamic_cast<const SwRedlineExtraData_FormatColl*>(rRedline.GetExtraData());
    CPPUNIT_ASSERT(pExtraData);
    std::shared_ptr<SfxItemSet> pRedlineSet = pExtraData->GetItemSet();
    CPPUNIT_ASSERT(pRedlineSet);
    // Without the accompanying fix in place, this test would have failed with:
    // - Expected: 1
    // - Actual  : 5
    // i.e. more than just the char style change was recorded, which was unexpected.
    CPPUNIT_ASSERT_EQUAL(static_cast<sal_uInt16>(1), pRedlineSet->Count());
    const SwFormatCharFormat& rOldCharFormat = pRedlineSet->Get(RES_TXTATR_CHARFMT);
    CPPUNIT_ASSERT_EQUAL(u"Emphasis"_ustr, rOldCharFormat.GetCharFormat()->GetName().toString());
}

CPPUNIT_TEST_FIXTURE(Test, testDelThenFormatDirect)
{
    // Given a document with a delete redline, part of it has a format redline on top:
    createSwDoc("del-then-format.docx");

    // When "directly" accepting the delete-then-format redline:
    SwDocShell* pDocShell = getSwDocShell();
    SwWrtShell* pWrtShell = pDocShell->GetWrtShell();
    pWrtShell->AcceptRedline(1, /*bDirect=*/true);

    // Then make sure that the format gets accepted, and the delete redline is kept:
    SwDoc* pDoc = pDocShell->GetDoc();
    IDocumentRedlineAccess& rIDRA = pDoc->getIDocumentRedlineAccess();
    SwRedlineTable& rRedlines = rIDRA.GetRedlineTable();
    {
        // Without the accompanying fix in place, this test would have failed with:
        // - Expected: 1
        // - Actual  : 0
        // i.e. when ignoring the "direct" parameter, the delete redline was accepted instead of the
        // format one.
        CPPUNIT_ASSERT_EQUAL(static_cast<size_t>(1), rRedlines.size());
        const SwRedlineData& rRedlineData = rRedlines[0]->GetRedlineData(0);
        CPPUNIT_ASSERT_EQUAL(RedlineType::Delete, rRedlineData.GetType());
        CPPUNIT_ASSERT(!rRedlineData.Next());

        // After first char inside the redline: bold.
        pWrtShell->SttEndDoc(/*bStt=*/true);
        pWrtShell->Right(SwCursorSkipMode::Chars, /*bSelect=*/false, 4, /*bBasicCall=*/false);
        SfxItemSetFixed<RES_CHRATR_WEIGHT, RES_CHRATR_WEIGHT> aSet(pDoc->GetAttrPool());
        pWrtShell->GetCurAttr(aSet);
        const SvxWeightItem& rWeightItem = aSet.Get(RES_CHRATR_WEIGHT);
        CPPUNIT_ASSERT_EQUAL(WEIGHT_BOLD, rWeightItem.GetValue());
    }

    // And given an undo, so we can redo:
    pWrtShell->Undo();
    CPPUNIT_ASSERT_EQUAL(static_cast<size_t>(3), rRedlines.size());

    // When doing the same again via redo:
    pWrtShell->Redo();

    // Then make sure we again have a single large delete:
    // Without the accompanying fix in place, this test would have failed with:
    // - Expected: 1
    // - Actual  : 2
    // i.e. instead of a large delete redline, we have 2 small ones for AAA and CCC only.
    CPPUNIT_ASSERT_EQUAL(static_cast<size_t>(1), rRedlines.size());

    // And given a reset state:
    pWrtShell->Undo();
    CPPUNIT_ASSERT_EQUAL(static_cast<size_t>(3), rRedlines.size());

    // When "directly" rejecting the delete-then-format redline:
    pWrtShell->RejectRedline(1, /*bDirect=*/true);

    // Then make sure that the format gets rejected and the delete redline is kept:
    {
        CPPUNIT_ASSERT_EQUAL(static_cast<size_t>(1), rRedlines.size());
        const SwRedlineData& rRedlineData = rRedlines[0]->GetRedlineData(0);
        // Without the accompanying fix in place, this test would have failed with:
        // - Expected: 1 (delete)
        // - Actual  : 2 (format)
        // i.e. the delete redline was rejected and format remained, not the other way around.
        CPPUNIT_ASSERT_EQUAL(RedlineType::Delete, rRedlineData.GetType());
        CPPUNIT_ASSERT(!rRedlineData.Next());

        // After first char inside the redline: not bold anymore.
        pWrtShell->SttEndDoc(/*bStt=*/true);
        pWrtShell->Right(SwCursorSkipMode::Chars, /*bSelect=*/false, 4, /*bBasicCall=*/false);
        SfxItemSetFixed<RES_CHRATR_WEIGHT, RES_CHRATR_WEIGHT> aSet(pDoc->GetAttrPool());
        pWrtShell->GetCurAttr(aSet);
        const SvxWeightItem& rWeightItem = aSet.Get(RES_CHRATR_WEIGHT);
        CPPUNIT_ASSERT_EQUAL(WEIGHT_NORMAL, rWeightItem.GetValue());
    }

    // And given an undo:
    pWrtShell->Undo();

    // When redoing:
    pWrtShell->Redo();

    // Then make sure that we only get a single big delete redline:
    // Without the accompanying fix in place, this test would have failed with:
    // - Expected: 1
    // - Actual  : 3
    // i.e. we got <del>AAA</del><format>BBB</format><del>CCC</del> instead of one big delete
    // redline.
    CPPUNIT_ASSERT_EQUAL(static_cast<size_t>(1), rRedlines.size());
}

CPPUNIT_TEST_FIXTURE(Test, testInsThenFormatDirect)
{
    // Given a document with an insert redline, part of it has a format redline on top:
    createSwDoc("ins-then-format.docx");

    // When "directly" accepting the insert-then-format redline:
    SwDocShell* pDocShell = getSwDocShell();
    SwWrtShell* pWrtShell = pDocShell->GetWrtShell();
    pWrtShell->AcceptRedline(1, /*bDirect=*/true);

    // Then make sure that the format gets accepted, and the insert redline is kept:
    SwDoc* pDoc = pDocShell->GetDoc();
    IDocumentRedlineAccess& rIDRA = pDoc->getIDocumentRedlineAccess();
    SwRedlineTable& rRedlines = rIDRA.GetRedlineTable();
    {
        // Without the accompanying fix in place, this test would have failed with:
        // - Expected: 1
        // - Actual  : 3
        // i.e. the accept didn't do anything in direct mode.
        CPPUNIT_ASSERT_EQUAL(static_cast<size_t>(1), rRedlines.size());
        const SwRedlineData& rRedlineData = rRedlines[0]->GetRedlineData(0);
        CPPUNIT_ASSERT_EQUAL(RedlineType::Insert, rRedlineData.GetType());
        CPPUNIT_ASSERT(!rRedlineData.Next());

        // After first char inside the redline: bold.
        pWrtShell->SttEndDoc(/*bStt=*/true);
        pWrtShell->Right(SwCursorSkipMode::Chars, /*bSelect=*/false, 4, /*bBasicCall=*/false);
        SfxItemSetFixed<RES_CHRATR_WEIGHT, RES_CHRATR_WEIGHT> aSet(pDoc->GetAttrPool());
        pWrtShell->GetCurAttr(aSet);
        const SvxWeightItem& rWeightItem = aSet.Get(RES_CHRATR_WEIGHT);
        CPPUNIT_ASSERT_EQUAL(WEIGHT_BOLD, rWeightItem.GetValue());
    }

    // And given an undo, so we can redo:
    pWrtShell->Undo();
    CPPUNIT_ASSERT_EQUAL(static_cast<size_t>(3), rRedlines.size());

    // When doing the same again via redo:
    pWrtShell->Redo();

    // Then make sure we again have a single large insert:
    // Without the accompanying fix in place, this test would have failed with:
    // - Expected: 1
    // - Actual  : 3
    // i.e. redo was broken, the middle part was a format redline instead of an insert redline.
    CPPUNIT_ASSERT_EQUAL(static_cast<size_t>(1), rRedlines.size());

    // And given a reset state:
    pWrtShell->Undo();
    CPPUNIT_ASSERT_EQUAL(static_cast<size_t>(3), rRedlines.size());

    // When "directly" rejecting the insert-then-format redline:
    pWrtShell->RejectRedline(1, /*bDirect=*/true);

    // Then make sure that the format gets rejected and the insert redline is kept:
    {
        SwTextNode* pTextNode = pWrtShell->GetCursor()->GetPointNode().GetTextNode();
        // Without the accompanying fix in place, this test would have failed with:
        // - Expected: AAABBBCCC
        // - Actual  : AAACCC
        // i.e. the insert was rejected, not the format.
        CPPUNIT_ASSERT_EQUAL(u"AAABBBCCC"_ustr, pTextNode->GetText());
        CPPUNIT_ASSERT_EQUAL(static_cast<size_t>(1), rRedlines.size());
        const SwRedlineData& rRedlineData = rRedlines[0]->GetRedlineData(0);
        CPPUNIT_ASSERT_EQUAL(RedlineType::Insert, rRedlineData.GetType());
        CPPUNIT_ASSERT(!rRedlineData.Next());

        // After first char inside the redline: not bold anymore.
        pWrtShell->SttEndDoc(/*bStt=*/true);
        pWrtShell->Right(SwCursorSkipMode::Chars, /*bSelect=*/false, 4, /*bBasicCall=*/false);
        SfxItemSetFixed<RES_CHRATR_WEIGHT, RES_CHRATR_WEIGHT> aSet(pDoc->GetAttrPool());
        pWrtShell->GetCurAttr(aSet);
        const SvxWeightItem& rWeightItem = aSet.Get(RES_CHRATR_WEIGHT);
        CPPUNIT_ASSERT_EQUAL(WEIGHT_NORMAL, rWeightItem.GetValue());
    }

    // And given an undo:
    pWrtShell->Undo();

    // When redoing:
    pWrtShell->Redo();

    // Then make sure that we only get a single big insert redline:
    // Without the accompanying fix in place, this test would have failed with:
    // - Expected: 1
    // - Actual  : 2
    // i.e. we got <ins>AAA</ins>BBB<ins>CCC</ins> instead of one big insert.
    CPPUNIT_ASSERT_EQUAL(static_cast<size_t>(1), rRedlines.size());
}

CPPUNIT_TEST_FIXTURE(Test, testDelThenFormatOwn)
{
    // Given a document with an overlapping delete and format redline:
    // When importing that document:
    createSwDoc("del-then-format-own.docx");

    // Then make sure that the overlap part is not lost, instead it's represented with an
    // SwRangeRedline with 2 SwRedlineData members:
    SwDocShell* pDocShell = getSwDocShell();
    SwDoc* pDoc = pDocShell->GetDoc();
    IDocumentRedlineAccess& rIDRA = pDoc->getIDocumentRedlineAccess();
    SwRedlineTable& rRedlines = rIDRA.GetRedlineTable();
    // Without the accompanying fix in place, this test would have failed with:
    // - Expected: 3
    // - Actual  : 2
    // i.e. the document had a format and a delete redline, but part of the format was lost.
    CPPUNIT_ASSERT_EQUAL(static_cast<size_t>(3), rRedlines.size());
    {
        const SwRedlineData& rRedlineData = rRedlines[0]->GetRedlineData(0);
        CPPUNIT_ASSERT_EQUAL(RedlineType::Format, rRedlineData.GetType());
        CPPUNIT_ASSERT(!rRedlineData.Next());
    }
    {
        // Overlap: both format and delete is tracked, so reject removes all boldness from the
        // document.
        const SwRedlineData& rRedlineData = rRedlines[1]->GetRedlineData(0);
        CPPUNIT_ASSERT_EQUAL(RedlineType::Format, rRedlineData.GetType());
        CPPUNIT_ASSERT(rRedlineData.Next());
        const SwRedlineData& rRedlineData2 = rRedlines[1]->GetRedlineData(1);
        CPPUNIT_ASSERT_EQUAL(RedlineType::Delete, rRedlineData2.GetType());
        CPPUNIT_ASSERT(!rRedlineData2.Next());
    }
    {
        const SwRedlineData& rRedlineData = rRedlines[2]->GetRedlineData(0);
        CPPUNIT_ASSERT_EQUAL(RedlineType::Delete, rRedlineData.GetType());
        CPPUNIT_ASSERT(!rRedlineData.Next());
    }
}

CPPUNIT_TEST_FIXTURE(Test, testFormatThenDel)
{
    // Given an "AAA <format>BBB CCC DDD</format> EEE" document:
    createSwDoc("fmt.docx");
    SwDocShell* pDocShell = getSwDocShell();
    SwWrtShell* pWrtShell = pDocShell->GetWrtShell();
    pWrtShell->SttEndDoc(/*bStt=*/true);
    // Skip "AAA BBB ".
    pWrtShell->Right(SwCursorSkipMode::Chars, /*bSelect=*/false, 8, /*bBasicCall=*/false);
    // Select "CCC".
    pWrtShell->Right(SwCursorSkipMode::Chars, /*bSelect=*/true, 3, /*bBasicCall=*/false);

    // When deleting CCC:
    pWrtShell->DelLeft();

    // Then make sure the resulting new "delete" redline still tracks formatting:
    SwDoc* pDoc = pDocShell->GetDoc();
    IDocumentRedlineAccess& rIDRA = pDoc->getIDocumentRedlineAccess();
    SwRedlineTable& rRedlines = rIDRA.GetRedlineTable();
    CPPUNIT_ASSERT_EQUAL(static_cast<size_t>(3), rRedlines.size());
    {
        const SwRedlineData& rRedlineData = rRedlines[0]->GetRedlineData(0);
        CPPUNIT_ASSERT_EQUAL(RedlineType::Format, rRedlineData.GetType());
        CPPUNIT_ASSERT(!rRedlineData.Next());
    }
    {
        const SwRedlineData& rRedlineData = rRedlines[1]->GetRedlineData(0);
        // Without the accompanying fix in place, this test would have failed with:
        // - Expected: 2 (Format)
        // - Actual  : 1 (Delete)
        // i.e. the middle redline was just "delete", not "format-on-delete", so formatting remained
        // in the document after reject-all.
        CPPUNIT_ASSERT_EQUAL(RedlineType::Format, rRedlineData.GetType());
        CPPUNIT_ASSERT(rRedlineData.Next());
        const SwRedlineData& rRedlineData2 = rRedlines[1]->GetRedlineData(1);
        CPPUNIT_ASSERT_EQUAL(RedlineType::Delete, rRedlineData2.GetType());
        CPPUNIT_ASSERT(!rRedlineData2.Next());
    }
    {
        const SwRedlineData& rRedlineData = rRedlines[2]->GetRedlineData(0);
        CPPUNIT_ASSERT_EQUAL(RedlineType::Format, rRedlineData.GetType());
        CPPUNIT_ASSERT(!rRedlineData.Next());
    }
}

CPPUNIT_TEST_FIXTURE(Test, testDelThenFormatFormat)
{
    // Given a document with "test" that has a delete redline and a bold
    // format redline applied on top of it:
    createSwDoc();
    SwDocShell* pDocShell = getSwDocShell();
    SwWrtShell* pWrtShell = pDocShell->GetWrtShell();
    pWrtShell->Insert(u"test"_ustr);
    pDocShell->SetChangeRecording(true);
    SwView& rView = pWrtShell->GetView();
    pWrtShell->SelAll();
    pWrtShell->DelLeft();
    pWrtShell->SelAll();
    {
        SvxWeightItem aWeightItem(WEIGHT_BOLD, RES_CHRATR_WEIGHT);
        SfxItemSetFixed<RES_CHRATR_BEGIN, RES_CHRATR_END> aSet(rView.GetPool());
        aSet.Put(aWeightItem);
        pWrtShell->SetAttrSet(aSet);
    }

    // When applying an additional italic format on the same range:
    {
        SvxPostureItem aPostureItem(ITALIC_NORMAL, RES_CHRATR_POSTURE);
        SfxItemSetFixed<RES_CHRATR_BEGIN, RES_CHRATR_END> aSet(rView.GetPool());
        aSet.Put(aPostureItem);
        pWrtShell->SetAttrSet(aSet);
    }

    // Then make sure the delete-then-format stack is kept unchanged, instead
    // of being replaced with a single plain format redline:
    SwDoc* pDoc = pDocShell->GetDoc();
    IDocumentRedlineAccess& rIDRA = pDoc->getIDocumentRedlineAccess();
    SwRedlineTable& rRedlines = rIDRA.GetRedlineTable();
    CPPUNIT_ASSERT_EQUAL(static_cast<size_t>(1), rRedlines.size());
    const SwRedlineData& rRedlineData = rRedlines[0]->GetRedlineData(0);
    CPPUNIT_ASSERT_EQUAL(RedlineType::Format, rRedlineData.GetType());
    // Without the accompanying fix in place, this test would have failed here,
    // i.e. the new italic redline destroyed the existing format-on-delete
    // redline, losing the underlying delete redline.
    CPPUNIT_ASSERT(rRedlineData.Next());
    const SwRedlineData& rRedlineData2 = *rRedlineData.Next();
    CPPUNIT_ASSERT_EQUAL(RedlineType::Delete, rRedlineData2.GetType());
    CPPUNIT_ASSERT(!rRedlineData2.Next());
}

CPPUNIT_TEST_FIXTURE(Test, testDelThenFormatFormatInside)
{
    // Given "AAA BBB CCC" with a delete redline and a bold format redline
    // applied on top of the full range:
    createSwDoc();
    SwDocShell* pDocShell = getSwDocShell();
    SwWrtShell* pWrtShell = pDocShell->GetWrtShell();
    pWrtShell->Insert(u"AAA BBB CCC"_ustr);
    pDocShell->SetChangeRecording(true);
    SwView& rView = pWrtShell->GetView();
    pWrtShell->SelAll();
    pWrtShell->DelLeft();
    pWrtShell->SelAll();
    {
        SvxWeightItem aWeightItem(WEIGHT_BOLD, RES_CHRATR_WEIGHT);
        SfxItemSetFixed<RES_CHRATR_BEGIN, RES_CHRATR_END> aSet(rView.GetPool());
        aSet.Put(aWeightItem);
        pWrtShell->SetAttrSet(aSet);
    }

    // When applying an additional italic format on only the middle word:
    pWrtShell->SttEndDoc(/*bStt=*/true);
    // Skip "AAA ".
    pWrtShell->Right(SwCursorSkipMode::Chars, /*bSelect=*/false, 4, /*bBasicCall=*/false);
    // Select "BBB".
    pWrtShell->Right(SwCursorSkipMode::Chars, /*bSelect=*/true, 3, /*bBasicCall=*/false);
    {
        SvxPostureItem aPostureItem(ITALIC_NORMAL, RES_CHRATR_POSTURE);
        SfxItemSetFixed<RES_CHRATR_BEGIN, RES_CHRATR_END> aSet(rView.GetPool());
        aSet.Put(aPostureItem);
        pWrtShell->SetAttrSet(aSet);
    }

    // Then make sure the delete-then-format redline is kept unchanged, instead
    // of being replaced with a single plain format redline for BBB:
    SwDoc* pDoc = pDocShell->GetDoc();
    IDocumentRedlineAccess& rIDRA = pDoc->getIDocumentRedlineAccess();
    SwRedlineTable& rRedlines = rIDRA.GetRedlineTable();
    // Without the accompanying fix in place, this test would have failed with:
    // - Expected: 1
    // - Actual  : 3
    // i.e. we got a format-then-delete, a format and a format-on-delete redline instead of a single
    // format-on-delete redline.
    CPPUNIT_ASSERT_EQUAL(static_cast<size_t>(1), rRedlines.size());
    CPPUNIT_ASSERT_EQUAL(u"AAA BBB CCC"_ustr, rRedlines[0]->GetText());
    const SwRedlineData& rRedlineData = rRedlines[0]->GetRedlineData(0);
    CPPUNIT_ASSERT_EQUAL(RedlineType::Format, rRedlineData.GetType());
    CPPUNIT_ASSERT(rRedlineData.Next());
    const SwRedlineData& rRedlineData2 = *rRedlineData.Next();
    CPPUNIT_ASSERT_EQUAL(RedlineType::Delete, rRedlineData2.GetType());
    CPPUNIT_ASSERT(!rRedlineData2.Next());
}

CPPUNIT_TEST_FIXTURE(Test, testFormatThenFormatOther)
{
    // Given an "AAA <format>BBB CCC DDD</format> EEE" document with a bold
    // format redline authored by Alice:
    createSwDoc("fmt.docx");
    SwDocShell* pDocShell = getSwDocShell();
    SwWrtShell* pWrtShell = pDocShell->GetWrtShell();
    SwDoc* pDoc = pDocShell->GetDoc();
    IDocumentRedlineAccess& rIDRA = pDoc->getIDocumentRedlineAccess();
    SwRedlineTable& rRedlines = rIDRA.GetRedlineTable();
    CPPUNIT_ASSERT_EQUAL(static_cast<size_t>(1), rRedlines.size());
    CPPUNIT_ASSERT_EQUAL(u"Alice"_ustr, rRedlines[0]->GetAuthorString());

    // When a different author selects the same range and applies italic:
    SwModule* pModule = SwModule::get();
    pModule->SetRedlineAuthor(u"Bob"_ustr);
    comphelper::ScopeGuard g(
        [pModule] { pModule->SetRedlineAuthor(SwResId(STR_REDLINE_UNKNOWN_AUTHOR)); });
    pWrtShell->SttEndDoc(/*bStt=*/true);
    // Skip "AAA ".
    pWrtShell->Right(SwCursorSkipMode::Chars, /*bSelect=*/false, 4, /*bBasicCall=*/false);
    // Select "BBB CCC DDD".
    pWrtShell->Right(SwCursorSkipMode::Chars, /*bSelect=*/true, 11, /*bBasicCall=*/false);
    SwView& rView = pWrtShell->GetView();
    {
        SvxPostureItem aPostureItem(ITALIC_NORMAL, RES_CHRATR_POSTURE);
        SfxItemSetFixed<RES_CHRATR_BEGIN, RES_CHRATR_END> aSet(rView.GetPool());
        aSet.Put(aPostureItem);
        pWrtShell->SetAttrSet(aSet);
    }

    // Then make sure the only surviving redline is now authored by Bob (the
    // current user), not Alice:
    CPPUNIT_ASSERT_EQUAL(static_cast<size_t>(1), rRedlines.size());
    CPPUNIT_ASSERT_EQUAL(u"Bob"_ustr, rRedlines[0]->GetAuthorString());

    // And when rejecting that surviving redline:
    pWrtShell->RejectRedline(0, /*bDirect=*/false);

    // Then make sure both Alice's bold and Bob's italic are gone from
    // "BBB CCC DDD":
    pWrtShell->SttEndDoc(/*bStt=*/true);
    pWrtShell->Right(SwCursorSkipMode::Chars, /*bSelect=*/false, 5, /*bBasicCall=*/false);
    SfxItemSetFixed<RES_CHRATR_POSTURE, RES_CHRATR_WEIGHT> aSet(pDoc->GetAttrPool());
    pWrtShell->GetCurAttr(aSet);
    // Without the accompanying fix in place, this test would have failed with:
    // - Expected: 5 (WEIGHT_NORMAL)
    // - Actual  : 8 (WEIGHT_BOLD)
    // i.e. the bold was in the document after reject, which is not correct.
    CPPUNIT_ASSERT_EQUAL(WEIGHT_NORMAL, aSet.Get(RES_CHRATR_WEIGHT).GetValue());
    CPPUNIT_ASSERT_EQUAL(ITALIC_NONE, aSet.Get(RES_CHRATR_POSTURE).GetValue());
}

CPPUNIT_TEST_FIXTURE(Test, testFormatThenFormatAfterOtherFormat)
{
    // Given a "<format>AAA</format> <format>BBB CCC DDD</format> EEE" document with bold format
    // redlines authored by Alice:
    createSwDoc("fmt-twice.docx");
    SwDocShell* pDocShell = getSwDocShell();
    SwWrtShell* pWrtShell = pDocShell->GetWrtShell();
    SwDoc* pDoc = pDocShell->GetDoc();
    IDocumentRedlineAccess& rIDRA = pDoc->getIDocumentRedlineAccess();
    SwRedlineTable& rRedlines = rIDRA.GetRedlineTable();
    CPPUNIT_ASSERT_EQUAL(static_cast<size_t>(2), rRedlines.size());
    CPPUNIT_ASSERT_EQUAL(u"Alice"_ustr, rRedlines[1]->GetAuthorString());

    // When a different author selects the second range and applies italic:
    SwModule* pModule = SwModule::get();
    pModule->SetRedlineAuthor(u"Bob"_ustr);
    comphelper::ScopeGuard g(
        [pModule] { pModule->SetRedlineAuthor(SwResId(STR_REDLINE_UNKNOWN_AUTHOR)); });
    pWrtShell->SttEndDoc(/*bStt=*/true);
    // Skip "AAA ".
    pWrtShell->Right(SwCursorSkipMode::Chars, /*bSelect=*/false, 4, /*bBasicCall=*/false);
    // Select "BBB CCC DDD".
    pWrtShell->Right(SwCursorSkipMode::Chars, /*bSelect=*/true, 11, /*bBasicCall=*/false);
    SwView& rView = pWrtShell->GetView();
    {
        SvxPostureItem aPostureItem(ITALIC_NORMAL, RES_CHRATR_POSTURE);
        SfxItemSetFixed<RES_CHRATR_BEGIN, RES_CHRATR_END> aSet(rView.GetPool());
        aSet.Put(aPostureItem);
        pWrtShell->SetAttrSet(aSet);
    }

    // Then make sure Bob's redline replaced Alice's on "BBB CCC DDD":
    CPPUNIT_ASSERT_EQUAL(static_cast<size_t>(2), rRedlines.size());
    CPPUNIT_ASSERT_EQUAL(u"Bob"_ustr, rRedlines[1]->GetAuthorString());

    // And when rejecting Bob's redline:
    pWrtShell->RejectRedline(1, /*bDirect=*/false);

    // Then make sure both Alice's bold and Bob's italic are gone from "BBB CCC DDD":
    pWrtShell->SttEndDoc(/*bStt=*/true);
    pWrtShell->Right(SwCursorSkipMode::Chars, /*bSelect=*/false, 5, /*bBasicCall=*/false);
    SfxItemSetFixed<RES_CHRATR_POSTURE, RES_CHRATR_WEIGHT> aSet(pDoc->GetAttrPool());
    pWrtShell->GetCurAttr(aSet);
    // Without the accompanying fix in place, this test would have failed with:
    // - Expected: 5 (WEIGHT_NORMAL)
    // - Actual  : 8 (WEIGHT_BOLD)
    // i.e. Alice's bold survived the reject.
    CPPUNIT_ASSERT_EQUAL(WEIGHT_NORMAL, aSet.Get(RES_CHRATR_WEIGHT).GetValue());
    CPPUNIT_ASSERT_EQUAL(ITALIC_NONE, aSet.Get(RES_CHRATR_POSTURE).GetValue());
}

CPPUNIT_TEST_FIXTURE(Test, testRejectInsertKeepsImageAnchoredAtParagraph)
{
    // Given a document with a text frame whose only paragraph is empty and has an image anchored
    // at it, with change tracking on:
    createSwDoc("reject-insert-keeps-image.fodt");
    SwDoc* pDoc = getSwDoc();
    sw::SpzFrameFormats& rFlys = *pDoc->GetSpzFrameFormats();
    CPPUNIT_ASSERT_EQUAL(static_cast<size_t>(2), rFlys.size());
    sw::SpzFrameFormat* pFrame = rFlys[0]->GetName() == UIName(u"Frame1"_ustr) ? rFlys[0] : rFlys[1];
    SwTextNode* pParagraph
        = pDoc->GetNodes()[pFrame->GetContent().GetContentIdx()->GetIndex() + 1]->GetTextNode();
    CPPUNIT_ASSERT(pParagraph);
    IDocumentRedlineAccess& rIDRA = pDoc->getIDocumentRedlineAccess();
    rIDRA.SetRedlineFlags(RedlineFlags::On | RedlineFlags::ShowInsert | RedlineFlags::ShowDelete);

    // When typing text into that paragraph and rejecting the insertion:
    SwPaM aPaM(*pParagraph, 0);
    pDoc->getIDocumentContentOperations().InsertString(aPaM, u"text"_ustr);
    CPPUNIT_ASSERT_EQUAL(static_cast<SwRedlineTable::size_type>(1), rIDRA.GetRedlineTable().size());
    getSwDocShell()->GetWrtShell()->RejectRedline(0);

    // Then the text is gone, but the image stays:
    CPPUNIT_ASSERT(pParagraph->GetText().isEmpty());
    // Without the fix in place, this test would have failed with:
    // - Expected: 2
    // - Actual  : 1
    // i.e. rejecting the text also deleted the image.
    CPPUNIT_ASSERT_EQUAL(static_cast<size_t>(2), rFlys.size());
}

CPPUNIT_TEST_FIXTURE(Test, testRejectInsertDeletesImageAnchoredInside)
{
    // Given a document with the paragraph "xabcdefy", where "abcdef" is a tracked insertion and an
    // image is anchored to the character between "abc" and "def":
    createSwDoc("reject-insert-deletes-image.fodt");
    SwDoc* pDoc = getSwDoc();
    sw::SpzFrameFormats& rFlys = *pDoc->GetSpzFrameFormats();
    CPPUNIT_ASSERT_EQUAL(static_cast<size_t>(1), rFlys.size());
    CPPUNIT_ASSERT_EQUAL(RndStdIds::FLY_AT_CHAR, rFlys[0]->GetAnchor().GetAnchorId());
    IDocumentRedlineAccess& rIDRA = pDoc->getIDocumentRedlineAccess();
    CPPUNIT_ASSERT_EQUAL(static_cast<SwRedlineTable::size_type>(1), rIDRA.GetRedlineTable().size());

    // When rejecting the insertion:
    getSwDocShell()->GetWrtShell()->RejectRedline(0);

    // Then the image goes together with the inserted text:
    CPPUNIT_ASSERT_EQUAL(u"xy"_ustr, getParagraph(1)->getString());
    CPPUNIT_ASSERT(rFlys.empty());
}

CPPUNIT_TEST_FIXTURE(Test, testRejectInsertedParagraphKeepsEmptyParagraphAfter)
{
    // Given a document with a paragraph in the "Inserted" style that is a tracked insertion,
    // including its paragraph break, and an empty paragraph after it:
    createSwDoc("reject-insert-keeps-end-paragraph.fodt");
    CPPUNIT_ASSERT_EQUAL(2, getParagraphs());
    CPPUNIT_ASSERT_EQUAL(u"Standard"_ustr,
                         getProperty<OUString>(getParagraph(2), u"ParaStyleName"_ustr));
    SwDoc* pDoc = getSwDoc();
    CPPUNIT_ASSERT_EQUAL(static_cast<SwRedlineTable::size_type>(1),
                         pDoc->getIDocumentRedlineAccess().GetRedlineTable().size());

    // When rejecting the insertion:
    getSwDocShell()->GetWrtShell()->RejectRedline(0);

    // Then only the empty paragraph is left, with its own style:
    CPPUNIT_ASSERT_EQUAL(1, getParagraphs());
    CPPUNIT_ASSERT_EQUAL(u""_ustr, getParagraph(1)->getString());
    // Without the fix in place, this test would have failed with:
    // - Expected: Standard
    // - Actual  : Inserted
    // i.e. the empty paragraph took the style of the rejected paragraph.
    CPPUNIT_ASSERT_EQUAL(u"Standard"_ustr,
                         getProperty<OUString>(getParagraph(1), u"ParaStyleName"_ustr));
}

CPPUNIT_TEST_FIXTURE(Test, testFormatOnAdjacentDeletionsJoinsTheFormatChanges)
{
    // Given a document with "abcdefgh", where Bob inserted "XYZ" after "abcde" and Alice deleted
    // "eXYZ", with change tracking on:
    createSwDoc();
    SwDocShell* pDocShell = getSwDocShell();
    SwWrtShell* pWrtShell = pDocShell->GetWrtShell();
    SwDoc* pDoc = pDocShell->GetDoc();
    pWrtShell->Insert(u"abcdefgh"_ustr);
    IDocumentRedlineAccess& rIDRA = pDoc->getIDocumentRedlineAccess();
    rIDRA.SetRedlineFlags(RedlineFlags::On | RedlineFlags::ShowInsert | RedlineFlags::ShowDelete);
    SwModule* pModule = SwModule::get();
    comphelper::ScopeGuard g(
        [pModule] { pModule->SetRedlineAuthor(SwResId(STR_REDLINE_UNKNOWN_AUTHOR)); });
    pModule->SetRedlineAuthor(u"Bob"_ustr);
    pWrtShell->SttEndDoc(/*bStt=*/true);
    pWrtShell->Right(SwCursorSkipMode::Chars, /*bSelect=*/false, 5, /*bBasicCall=*/false);
    pWrtShell->Insert(u"XYZ"_ustr);
    pModule->SetRedlineAuthor(u"Alice"_ustr);
    pWrtShell->SttEndDoc(/*bStt=*/true);
    pWrtShell->Right(SwCursorSkipMode::Chars, /*bSelect=*/false, 4, /*bBasicCall=*/false);
    pWrtShell->Right(SwCursorSkipMode::Chars, /*bSelect=*/true, 4, /*bBasicCall=*/false);
    pWrtShell->Delete();
    // "e" is a plain deletion, and "XYZ" is a deletion on top of Bob's insertion:
    SwRedlineTable& rRedlines = rIDRA.GetRedlineTable();
    CPPUNIT_ASSERT_EQUAL(static_cast<SwRedlineTable::size_type>(2), rRedlines.size());
    CPPUNIT_ASSERT_EQUAL(static_cast<sal_Int32>(5), rRedlines[0]->End()->GetContentIndex());
    CPPUNIT_ASSERT(rRedlines[1]->GetRedlineData(0).Next());

    // When Alice selects "eXY" and makes it bold:
    pWrtShell->SttEndDoc(/*bStt=*/true);
    pWrtShell->Right(SwCursorSkipMode::Chars, /*bSelect=*/false, 4, /*bBasicCall=*/false);
    pWrtShell->Right(SwCursorSkipMode::Chars, /*bSelect=*/true, 3, /*bBasicCall=*/false);
    {
        SvxWeightItem aWeightItem(WEIGHT_BOLD, RES_CHRATR_WEIGHT);
        SfxItemSetFixed<RES_CHRATR_BEGIN, RES_CHRATR_END> aSet(pWrtShell->GetView().GetPool());
        aSet.Put(aWeightItem);
        pWrtShell->SetAttrSet(aSet);
    }

    // Then "eXY" is one format change on top of Alice's deletion, and "Z" stays a deletion on
    // top of Bob's insertion:
    CPPUNIT_ASSERT_EQUAL(static_cast<SwRedlineTable::size_type>(2), rRedlines.size());
    CPPUNIT_ASSERT_EQUAL(RedlineType::Format, rRedlines[0]->GetType());
    CPPUNIT_ASSERT_EQUAL(static_cast<sal_Int32>(4), rRedlines[0]->Start()->GetContentIndex());
    CPPUNIT_ASSERT_EQUAL(static_cast<sal_Int32>(7), rRedlines[0]->End()->GetContentIndex());
    CPPUNIT_ASSERT_EQUAL(RedlineType::Delete, rRedlines[0]->GetType(1));
    CPPUNIT_ASSERT_EQUAL(RedlineType::Delete, rRedlines[1]->GetType());
    CPPUNIT_ASSERT_EQUAL(static_cast<sal_Int32>(7), rRedlines[1]->Start()->GetContentIndex());
}

/// Makes "abcdef" italic, then, with change tracking on, deletes "cd" and makes "cd" bold.
void formatDeletedPartOfItalicTextAsBold(SwWrtShell& rWrtShell, IDocumentRedlineAccess& rIDRA)
{
    rWrtShell.Insert(u"abcdef"_ustr);
    rWrtShell.SelAll();
    {
        SvxPostureItem aPostureItem(ITALIC_NORMAL, RES_CHRATR_POSTURE);
        SfxItemSetFixed<RES_CHRATR_BEGIN, RES_CHRATR_END> aSet(rWrtShell.GetView().GetPool());
        aSet.Put(aPostureItem);
        rWrtShell.SetAttrSet(aSet);
    }
    rIDRA.SetRedlineFlags(RedlineFlags::On | RedlineFlags::ShowInsert | RedlineFlags::ShowDelete);
    rWrtShell.SttEndDoc(/*bStt=*/true);
    rWrtShell.Right(SwCursorSkipMode::Chars, /*bSelect=*/false, 2, /*bBasicCall=*/false);
    rWrtShell.Right(SwCursorSkipMode::Chars, /*bSelect=*/true, 2, /*bBasicCall=*/false);
    rWrtShell.Delete();
    rWrtShell.SttEndDoc(/*bStt=*/true);
    rWrtShell.Right(SwCursorSkipMode::Chars, /*bSelect=*/false, 2, /*bBasicCall=*/false);
    rWrtShell.Right(SwCursorSkipMode::Chars, /*bSelect=*/true, 2, /*bBasicCall=*/false);
    {
        SvxWeightItem aWeightItem(WEIGHT_BOLD, RES_CHRATR_WEIGHT);
        SfxItemSetFixed<RES_CHRATR_BEGIN, RES_CHRATR_END> aSet(rWrtShell.GetView().GetPool());
        aSet.Put(aWeightItem);
        rWrtShell.SetAttrSet(aSet);
    }
}

/// Rejects the format change on the deletion of "cd" and checks that "cd" is still a deletion,
/// italic and not bold, as before the format change.
void rejectFormatOnDeletionAndCheckOriginalFormat(SwWrtShell& rWrtShell,
                                                  IDocumentRedlineAccess& rIDRA)
{
    SwRedlineTable& rRedlines = rIDRA.GetRedlineTable();
    CPPUNIT_ASSERT_EQUAL(static_cast<SwRedlineTable::size_type>(1), rRedlines.size());
    CPPUNIT_ASSERT_EQUAL(RedlineType::Format, rRedlines[0]->GetType());
    CPPUNIT_ASSERT_EQUAL(RedlineType::Delete, rRedlines[0]->GetType(1));
    rWrtShell.RejectRedline(0, /*bDirect=*/true);

    CPPUNIT_ASSERT_EQUAL(static_cast<SwRedlineTable::size_type>(1), rRedlines.size());
    CPPUNIT_ASSERT_EQUAL(RedlineType::Delete, rRedlines[0]->GetType());
    rWrtShell.SttEndDoc(/*bStt=*/true);
    rWrtShell.Right(SwCursorSkipMode::Chars, /*bSelect=*/false, 3, /*bBasicCall=*/false);
    SfxItemSetFixed<RES_CHRATR_POSTURE, RES_CHRATR_WEIGHT> aSet(rWrtShell.GetAttrPool());
    rWrtShell.GetCurAttr(aSet);
    CPPUNIT_ASSERT_EQUAL(WEIGHT_NORMAL, aSet.Get(RES_CHRATR_WEIGHT).GetValue());
    CPPUNIT_ASSERT_EQUAL(ITALIC_NORMAL, aSet.Get(RES_CHRATR_POSTURE).GetValue());
}

CPPUNIT_TEST_FIXTURE(Test, testRejectFormatOnDeletionRestoresTheOriginalFormat)
{
    // Given a document with "abcdef" in italic, where Alice deleted "cd" and made it bold, with
    // change tracking on:
    createSwDoc();
    SwModule* pModule = SwModule::get();
    comphelper::ScopeGuard g(
        [pModule] { pModule->SetRedlineAuthor(SwResId(STR_REDLINE_UNKNOWN_AUTHOR)); });
    pModule->SetRedlineAuthor(u"Alice"_ustr);
    formatDeletedPartOfItalicTextAsBold(*getSwDocShell()->GetWrtShell(),
                                        getSwDoc()->getIDocumentRedlineAccess());

    // When Alice rejects the format change, then "cd" is italic and not bold again:
    rejectFormatOnDeletionAndCheckOriginalFormat(*getSwDocShell()->GetWrtShell(),
                                                 getSwDoc()->getIDocumentRedlineAccess());
}

CPPUNIT_TEST_FIXTURE(Test, testRejectFormatOnDeletionRestoresTheOriginalFormatAfterODTReload)
{
    // Given a document with "abcdef" in italic, where Alice deleted "cd" and made it bold, with
    // change tracking on, saved as ODT and loaded again:
    createSwDoc();
    SwModule* pModule = SwModule::get();
    comphelper::ScopeGuard g(
        [pModule] { pModule->SetRedlineAuthor(SwResId(STR_REDLINE_UNKNOWN_AUTHOR)); });
    pModule->SetRedlineAuthor(u"Alice"_ustr);
    formatDeletedPartOfItalicTextAsBold(*getSwDocShell()->GetWrtShell(),
                                        getSwDoc()->getIDocumentRedlineAccess());
    saveAndReload(TestFilter::ODT);

    // When Alice rejects the format change, then "cd" is italic and not bold again:
    rejectFormatOnDeletionAndCheckOriginalFormat(*getSwDocShell()->GetWrtShell(),
                                                 getSwDoc()->getIDocumentRedlineAccess());
}

CPPUNIT_TEST_FIXTURE(Test, testFormatChangesOfOneAuthorNextToEachOtherJoin)
{
    // Given a document with "abcdef", with change tracking on:
    createSwDoc();
    SwWrtShell* pWrtShell = getSwDocShell()->GetWrtShell();
    pWrtShell->Insert(u"abcdef"_ustr);
    IDocumentRedlineAccess& rIDRA = getSwDoc()->getIDocumentRedlineAccess();
    rIDRA.SetRedlineFlags(RedlineFlags::On | RedlineFlags::ShowInsert | RedlineFlags::ShowDelete);

    // When the same author makes "ab" bold and then "cd" italic:
    pWrtShell->SttEndDoc(/*bStt=*/true);
    pWrtShell->Right(SwCursorSkipMode::Chars, /*bSelect=*/true, 2, /*bBasicCall=*/false);
    {
        SvxWeightItem aWeightItem(WEIGHT_BOLD, RES_CHRATR_WEIGHT);
        SfxItemSetFixed<RES_CHRATR_BEGIN, RES_CHRATR_END> aSet(pWrtShell->GetView().GetPool());
        aSet.Put(aWeightItem);
        pWrtShell->SetAttrSet(aSet);
    }
    pWrtShell->SttEndDoc(/*bStt=*/true);
    pWrtShell->Right(SwCursorSkipMode::Chars, /*bSelect=*/false, 2, /*bBasicCall=*/false);
    pWrtShell->Right(SwCursorSkipMode::Chars, /*bSelect=*/true, 2, /*bBasicCall=*/false);
    {
        SvxPostureItem aPostureItem(ITALIC_NORMAL, RES_CHRATR_POSTURE);
        SfxItemSetFixed<RES_CHRATR_BEGIN, RES_CHRATR_END> aSet(pWrtShell->GetView().GetPool());
        aSet.Put(aPostureItem);
        pWrtShell->SetAttrSet(aSet);
    }

    // Then "abcd" is one format change, as the text had the same format before both changes:
    SwRedlineTable& rRedlines = rIDRA.GetRedlineTable();
    CPPUNIT_ASSERT_EQUAL(static_cast<SwRedlineTable::size_type>(1), rRedlines.size());
    CPPUNIT_ASSERT_EQUAL(RedlineType::Format, rRedlines[0]->GetType());
    CPPUNIT_ASSERT_EQUAL(static_cast<sal_Int32>(0), rRedlines[0]->Start()->GetContentIndex());
    CPPUNIT_ASSERT_EQUAL(static_cast<sal_Int32>(4), rRedlines[0]->End()->GetContentIndex());

    // And rejecting it makes "ab" not bold and "cd" not italic again:
    pWrtShell->RejectRedline(0);
    CPPUNIT_ASSERT(rRedlines.empty());
    SfxItemSetFixed<RES_CHRATR_POSTURE, RES_CHRATR_WEIGHT> aSet(pWrtShell->GetAttrPool());
    pWrtShell->SttEndDoc(/*bStt=*/true);
    pWrtShell->Right(SwCursorSkipMode::Chars, /*bSelect=*/false, 1, /*bBasicCall=*/false);
    pWrtShell->GetCurAttr(aSet);
    CPPUNIT_ASSERT_EQUAL(WEIGHT_NORMAL, aSet.Get(RES_CHRATR_WEIGHT).GetValue());
    aSet.ClearItem();
    pWrtShell->Right(SwCursorSkipMode::Chars, /*bSelect=*/false, 2, /*bBasicCall=*/false);
    pWrtShell->GetCurAttr(aSet);
    CPPUNIT_ASSERT_EQUAL(ITALIC_NONE, aSet.Get(RES_CHRATR_POSTURE).GetValue());
}

CPPUNIT_TEST_FIXTURE(Test, testInsertSectionSplitsInsertionLeavingSection)
{
    // Given a document with the paragraphs "abc" and "def", both typed by Alice while recording
    // changes, so one insertion runs from "abc" to "def":
    createSwDoc();
    SwDoc* pDoc = getSwDoc();
    SwWrtShell* pWrtShell = getSwDocShell()->GetWrtShell();
    IDocumentRedlineAccess& rIDRA = pDoc->getIDocumentRedlineAccess();
    rIDRA.SetRedlineFlags(RedlineFlags::On | RedlineFlags::ShowInsert | RedlineFlags::ShowDelete);
    SwModule* pModule = SwModule::get();
    pModule->SetRedlineAuthor(u"Alice"_ustr);
    comphelper::ScopeGuard g([pModule]
                             { pModule->SetRedlineAuthor(SwResId(STR_REDLINE_UNKNOWN_AUTHOR)); });
    pWrtShell->Insert(u"abc"_ustr);
    pWrtShell->SplitNode();
    pWrtShell->Insert(u"def"_ustr);
    const SwRedlineTable& rRedlines = rIDRA.GetRedlineTable();
    CPPUNIT_ASSERT_EQUAL(static_cast<SwRedlineTable::size_type>(1), rRedlines.size());

    // When Bob puts "abc" into a section:
    pModule->SetRedlineAuthor(u"Bob"_ustr);
    pWrtShell->SttEndDoc(/*bStt=*/true);
    pWrtShell->EndPara(/*bSelect=*/true);
    SwSectionData aSection(SectionType::Content, UIName(u"Section"_ustr));
    pWrtShell->InsertSection(aSection);

    // Then no tracked change crosses the start or the end of the section:
    for (const SwRangeRedline* pRedline : rRedlines)
        CPPUNIT_ASSERT_EQUAL(pRedline->Start()->GetNode().StartOfSectionIndex(),
                             pRedline->End()->GetNode().StartOfSectionIndex());
}

CPPUNIT_TEST_FIXTURE(Test, testInsertSectionSplitsInsertionEndingAtNextParagraph)
{
    // Given the paragraph "ghi", and Alice typing "abc", Enter, "def", Enter at its start while
    // recording changes, so one insertion runs from "abc" to the start of "ghi":
    createSwDoc();
    SwDoc* pDoc = getSwDoc();
    SwWrtShell* pWrtShell = getSwDocShell()->GetWrtShell();
    pWrtShell->Insert(u"ghi"_ustr);
    pWrtShell->SttEndDoc(/*bStt=*/true);
    IDocumentRedlineAccess& rIDRA = pDoc->getIDocumentRedlineAccess();
    rIDRA.SetRedlineFlags(RedlineFlags::On | RedlineFlags::ShowInsert | RedlineFlags::ShowDelete);
    SwModule* pModule = SwModule::get();
    pModule->SetRedlineAuthor(u"Alice"_ustr);
    comphelper::ScopeGuard g([pModule]
                             { pModule->SetRedlineAuthor(SwResId(STR_REDLINE_UNKNOWN_AUTHOR)); });
    pWrtShell->Insert(u"abc"_ustr);
    pWrtShell->SplitNode();
    pWrtShell->Insert(u"def"_ustr);
    pWrtShell->SplitNode();
    const SwRedlineTable& rRedlines = rIDRA.GetRedlineTable();
    CPPUNIT_ASSERT_EQUAL(static_cast<SwRedlineTable::size_type>(1), rRedlines.size());
    CPPUNIT_ASSERT_EQUAL(static_cast<sal_Int32>(0), rRedlines[0]->End()->GetContentIndex());

    // When Bob puts "abc" and "def" into a section:
    pModule->SetRedlineAuthor(u"Bob"_ustr);
    pWrtShell->SttEndDoc(/*bStt=*/true);
    pWrtShell->Down(/*bSelect=*/true);
    pWrtShell->EndPara(/*bSelect=*/true);
    SwSectionData aSection(SectionType::Content, UIName(u"Section"_ustr));
    pWrtShell->InsertSection(aSection);

    // Then no tracked change crosses the start or the end of the section:
    for (const SwRangeRedline* pRedline : rRedlines)
        CPPUNIT_ASSERT_EQUAL(pRedline->Start()->GetNode().StartOfSectionIndex(),
                             pRedline->End()->GetNode().StartOfSectionIndex());

    // And when "abc" and "def" are converted to a table and Bob types in it:
    pWrtShell->SttEndDoc(/*bStt=*/true);
    pWrtShell->Down(/*bSelect=*/true);
    pWrtShell->EndPara(/*bSelect=*/true);
    SwInsertTableOptions aTableOptions(SwInsertTableFlags::DefaultBorder, 0);
    CPPUNIT_ASSERT(pWrtShell->TextToTable(aTableOptions, ' ', nullptr));
    pWrtShell->Insert(u"x"_ustr);

    // Then each tracked change still stays inside one section:
    for (const SwRangeRedline* pRedline : rRedlines)
        CPPUNIT_ASSERT_EQUAL(pRedline->Start()->GetNode().StartOfSectionIndex(),
                             pRedline->End()->GetNode().StartOfSectionIndex());
}

CPPUNIT_TEST_FIXTURE(Test, testInsertionEndingAtNestedSectionKeepsValidRanges)
{
    // Given a document with the paragraphs "before", "outer", "inner" and "after", where "outer"
    // and "inner" are in a section, and "inner" is in a second section inside the first one:
    createSwDoc();
    SwDoc* pDoc = getSwDoc();
    SwWrtShell* pWrtShell = getSwDocShell()->GetWrtShell();
    pWrtShell->Insert(u"before"_ustr);
    pWrtShell->SplitNode();
    pWrtShell->Insert(u"outer"_ustr);
    pWrtShell->SplitNode();
    pWrtShell->Insert(u"inner"_ustr);
    pWrtShell->SplitNode();
    pWrtShell->Insert(u"after"_ustr);
    pWrtShell->SttEndDoc(/*bStt=*/true);
    pWrtShell->Down(/*bSelect=*/false);
    pWrtShell->Down(/*bSelect=*/true);
    pWrtShell->EndPara(/*bSelect=*/true);
    SwSectionData aOuterSection(SectionType::Content, UIName(u"Outer"_ustr));
    pWrtShell->InsertSection(aOuterSection);
    pWrtShell->SttEndDoc(/*bStt=*/true);
    pWrtShell->Down(/*bSelect=*/false, 2);
    pWrtShell->EndPara(/*bSelect=*/true);
    SwSectionData aInnerSection(SectionType::Content, UIName(u"Inner"_ustr));
    pWrtShell->InsertSection(aInnerSection);
    SwTextNode* pInnerNode = pWrtShell->GetCursor()->GetPointNode().GetTextNode();
    CPPUNIT_ASSERT_EQUAL(u"inner"_ustr, pInnerNode->GetText());
    SwSectionNode* pInnerSectionNode = pInnerNode->FindSectionNode();
    SwNodeOffset nOuterNode = pInnerSectionNode->GetIndex() - 1;
    CPPUNIT_ASSERT_EQUAL(u"outer"_ustr, pDoc->GetNodes()[nOuterNode]->GetTextNode()->GetText());
    CPPUNIT_ASSERT(pInnerSectionNode->StartOfSectionNode()->IsSectionNode());

    // When recording an insertion from the start of "before" to the start of the inner section:
    IDocumentRedlineAccess& rIDRA = pDoc->getIDocumentRedlineAccess();
    rIDRA.SetRedlineFlags(RedlineFlags::On | RedlineFlags::ShowInsert | RedlineFlags::ShowDelete);
    pWrtShell->SttEndDoc(/*bStt=*/true);
    SwPaM aPaM(*pWrtShell->GetCursor()->GetPoint());
    aPaM.SetMark();
    aPaM.GetPoint()->Assign(*pInnerSectionNode);
    rIDRA.AppendRedline(new SwRangeRedline(RedlineType::Insert, aPaM), true);

    // Then the insertion is split at the start of the outer section: one part covers "before",
    // the other part covers "outer" and ends at the start of the inner section.
    const SwRedlineTable& rRedlines = rIDRA.GetRedlineTable();
    CPPUNIT_ASSERT_EQUAL(static_cast<SwRedlineTable::size_type>(2), rRedlines.size());
    CPPUNIT_ASSERT_EQUAL(u"before"_ustr, rRedlines[0]->Start()->GetNode().GetTextNode()->GetText());
    CPPUNIT_ASSERT_EQUAL(nOuterNode, rRedlines[1]->Start()->GetNodeIndex());
    CPPUNIT_ASSERT_EQUAL(pInnerSectionNode->GetIndex(), rRedlines[1]->End()->GetNodeIndex());
}
}

/* vim:set shiftwidth=4 softtabstop=4 expandtab: */
