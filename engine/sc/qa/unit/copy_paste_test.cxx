/* -*- Mode: C++; tab-width: 4; indent-tabs-mode: nil; c-basic-offset: 4 -*- */
/*
 * This file is part of the Collabora Office project.
 *
 * This Source Code Form is subject to the terms of the Mozilla Public
 * License, v. 2.0. If a copy of the MPL was not distributed with this
 * file, You can obtain one at http://mozilla.org/MPL/2.0/.
 */

#include <sal/config.h>

#include "helper/qahelper.hxx"
#include <docuno.hxx>
#include <com/sun/star/frame/Desktop.hpp>
#include <com/sun/star/util/XCloseable.hpp>
#include <comphelper/propertysequence.hxx>
#include <comphelper/servicehelper.hxx>
#include <cppu/unotype.hxx>

#include <docsh.hxx>
#include <docfunc.hxx>
#include <clipparam.hxx>
#include <formulacell.hxx>
#include <markdata.hxx>
#include <tokenstringcontext.hxx>
#include <cellmergeoption.hxx>
#include <tabvwsh.hxx>
#include <impex.hxx>
#include <scitems.hxx>
#include <attrib.hxx>
#include <tabprotection.hxx>
#include <userlist.hxx>
#include <undomanager.hxx>

#include <editeng/editobj.hxx>
#include <tools/json_writer.hxx>
#include <editeng/editdata.hxx>
#include <editeng/eeitem.hxx>
#include <editeng/fhgtitem.hxx>
#include <editeng/wghtitem.hxx>
#include <editeng/postitem.hxx>
#include <sfx2/kit/ParsedCommand.hxx>

using namespace ::com::sun::star;
using namespace ::cpo::uno;

class ScCopyPasteTest : public ScModelTestBase
{
public:
    ScCopyPasteTest();

    void testCopyPasteXLS();
    void testTdf84411();
    void testTdf124565();
    void testTdf126421();
    void testClipboardFormulaUncopiedSheet();
    void testTdf107394();
    void testTdf53431_fillOnAutofilter();
    void testTdf40993_fillMergedCells();
    void testTdf43958_clickSelectOnMergedCells();
    void testTdf88782_autofillLinearNumbersInMergedCells();
    void tdf137621_autofillMergedBool();
    void tdf137205_autofillDatesInMergedCells();
    void tdf137653_137654_autofillUserlist();
    void tdf113500_autofillMixed();
    void tdf137625_autofillMergedUserlist();
    void tdf137624_autofillMergedMixed();
    void tdf122716_rtf_portion_encoding();
    void testMarkdownImportTable();
    void testMarkdownImportPlainText();
    void testMarkdownImportFormattedText();
    void testMarkdownImportMultiParagraph();
    void testMarkdownImportIsSupported();
    void testMarkdownImportHeading();
    void testMarkdownImportList();
    void testMarkdownImportTableWithEmptyCells();
    void testMarkdownImportTableWithSpecialChars();
    void testMarkdownImportEmptyStream();
    void testMarkdownExportMultiRow();
    void testMarkdownExportSingleRow();
    void testMarkdownExportEscaping();
    void testMarkdownExportSingleCell();
    void testMarkdownExportMultiRangeColumns();
    void testMarkdownExportAnnotatedFormulas();
    void testMarkdownExportAnnotatedFormulaOtherSheet();
    void testMarkdownExportAnnotatedFormulaLimit();
    void testExtractDocumentStructureProtectedFormula();
    void testExtractDocumentStructureTruncatedKeepsFormulas();
    void testMarkdownRoundtripFormattedText();
    void testMarkdownRoundtripTable();
    void testRTFFontHeight();
    void testHtmlImportDataUrlIncompleteBase64();
    void testLocalDocumentCopiesExternalValue();
    void testRemoteDocumentCopiesNoExternalValue();
    void testLocalDocumentCopiesSheetWithExternalValue();
    void testRemoteDocumentCopiesSheetWithoutExternalValue();

    CPPUNIT_TEST_SUITE(ScCopyPasteTest);
    CPPUNIT_TEST(testCopyPasteXLS);
    CPPUNIT_TEST(testTdf84411);
    CPPUNIT_TEST(testTdf124565);
    CPPUNIT_TEST(testTdf126421);
    CPPUNIT_TEST(testClipboardFormulaUncopiedSheet);
    CPPUNIT_TEST(testTdf107394);
    CPPUNIT_TEST(testTdf53431_fillOnAutofilter);
    CPPUNIT_TEST(testTdf40993_fillMergedCells);
    CPPUNIT_TEST(testTdf43958_clickSelectOnMergedCells);
    CPPUNIT_TEST(testTdf88782_autofillLinearNumbersInMergedCells);
    CPPUNIT_TEST(tdf137621_autofillMergedBool);
    CPPUNIT_TEST(tdf137205_autofillDatesInMergedCells);
    CPPUNIT_TEST(tdf137653_137654_autofillUserlist);
    CPPUNIT_TEST(tdf113500_autofillMixed);
    CPPUNIT_TEST(tdf137625_autofillMergedUserlist);
    CPPUNIT_TEST(tdf137624_autofillMergedMixed);
    CPPUNIT_TEST(tdf122716_rtf_portion_encoding);
    CPPUNIT_TEST(testMarkdownImportTable);
    CPPUNIT_TEST(testMarkdownImportPlainText);
    CPPUNIT_TEST(testMarkdownImportFormattedText);
    CPPUNIT_TEST(testMarkdownImportMultiParagraph);
    CPPUNIT_TEST(testMarkdownImportIsSupported);
    CPPUNIT_TEST(testMarkdownImportHeading);
    CPPUNIT_TEST(testMarkdownImportList);
    CPPUNIT_TEST(testMarkdownImportTableWithEmptyCells);
    CPPUNIT_TEST(testMarkdownImportTableWithSpecialChars);
    CPPUNIT_TEST(testMarkdownImportEmptyStream);
    CPPUNIT_TEST(testMarkdownExportMultiRow);
    CPPUNIT_TEST(testMarkdownExportSingleRow);
    CPPUNIT_TEST(testMarkdownExportEscaping);
    CPPUNIT_TEST(testMarkdownExportSingleCell);
    CPPUNIT_TEST(testMarkdownExportMultiRangeColumns);
    CPPUNIT_TEST(testMarkdownExportAnnotatedFormulas);
    CPPUNIT_TEST(testMarkdownExportAnnotatedFormulaOtherSheet);
    CPPUNIT_TEST(testMarkdownExportAnnotatedFormulaLimit);
    CPPUNIT_TEST(testExtractDocumentStructureProtectedFormula);
    CPPUNIT_TEST(testExtractDocumentStructureTruncatedKeepsFormulas);
    CPPUNIT_TEST(testMarkdownRoundtripFormattedText);
    CPPUNIT_TEST(testMarkdownRoundtripTable);
    CPPUNIT_TEST(testRTFFontHeight);
    CPPUNIT_TEST(testHtmlImportDataUrlIncompleteBase64);
    CPPUNIT_TEST(testLocalDocumentCopiesExternalValue);
    CPPUNIT_TEST(testRemoteDocumentCopiesNoExternalValue);
    CPPUNIT_TEST(testLocalDocumentCopiesSheetWithExternalValue);
    CPPUNIT_TEST(testRemoteDocumentCopiesSheetWithoutExternalValue);
    CPPUNIT_TEST_SUITE_END();

private:
    void addToUserList(const OUString& rStr);
};

// tdf#83366
void ScCopyPasteTest::testCopyPasteXLS()
{
    createScDoc("xls/chartx2.xls");
    ScDocument* pDoc = getScDoc();
    ScTabViewShell* pViewShell = getViewShell();

    // 2. Highlight B2:C5
    ScRange aSrcRange;
    ScRefFlags nRes = aSrcRange.Parse(u"B2:C5"_ustr, *pDoc, pDoc->GetAddressConvention());
    CPPUNIT_ASSERT_MESSAGE("Failed to parse.", (nRes & ScRefFlags::VALID));

    ScMarkData aMark(pDoc->GetSheetLimits());
    aMark.SetMarkArea(aSrcRange);

    pViewShell->GetViewData().GetMarkData().SetMarkArea(aSrcRange);

    // 3. Copy
    ScDocument aClipDoc(SCDOCMODE_CLIP);
    pViewShell->GetViewData().GetView()->CopyToClip(&aClipDoc, false, false, false, false);

    // Open a new document
    createScDoc();

    pViewShell = getViewShell();

    // 6. Paste
    pViewShell->GetViewData().GetView()->PasteFromClip(InsertDeleteFlags::ALL, &aClipDoc);
}

namespace {

ScMarkData::MarkedTabsType TabsInRange(const ScRange& r)
{
    ScMarkData::MarkedTabsType aResult;
    for (SCTAB i = r.aStart.Tab(); i <= r.aEnd.Tab(); ++i)
        aResult.insert(i);
    return aResult;
}

void lcl_copy( const OUString& rSrcRange, const OUString& rDstRange, const ScDocument& rDoc, ScTabViewShell* pViewShell)
{
    ScDocument aClipDoc(SCDOCMODE_CLIP);

    // 1. Copy
    ScRange aSrcRange;
    ScRefFlags nRes = aSrcRange.Parse(rSrcRange, rDoc, rDoc.GetAddressConvention());
    CPPUNIT_ASSERT_MESSAGE("Failed to parse.", (nRes & ScRefFlags::VALID));
    pViewShell->GetViewData().GetMarkData().SetMarkArea(aSrcRange);
    pViewShell->GetViewData().GetMarkData().SetSelectedTabs(TabsInRange(aSrcRange));
    pViewShell->GetViewData().GetView()->CopyToClip(&aClipDoc, false, false, false, false);

    // 2. Paste
    ScRange aDstRange;
    nRes = aDstRange.Parse(rDstRange, rDoc, rDoc.GetAddressConvention());
    CPPUNIT_ASSERT_MESSAGE("Failed to parse.", (nRes & ScRefFlags::VALID));
    pViewShell->GetViewData().GetMarkData().SetMarkArea(aDstRange);
    pViewShell->GetViewData().GetMarkData().SetSelectedTabs(TabsInRange(aDstRange));
    pViewShell->GetViewData().GetView()->PasteFromClip(InsertDeleteFlags::ALL, &aClipDoc);
}

OString lcl_getMarkdownExport(ScModelObj* pModelObj)
{
    auto xTransferable = pModelObj->getSelection();
    auto aAny = xTransferable->getTransferData(
        { u"text/markdown"_ustr, {}, cppu::UnoType<OUString>::get() });
    OUString aMarkdown;
    CPPUNIT_ASSERT(aAny >>= aMarkdown);
    return OUStringToOString(aMarkdown, RTL_TEXTENCODING_UTF8);
}

OString lcl_getAnnotatedMarkdownExport(ScModelObj* pModelObj)
{
    auto xTransferable = pModelObj->getSelection();
    auto aAny = xTransferable->getTransferData(
        { u"application/x-libreoffice-markdown-annotated"_ustr, {}, cppu::UnoType<OUString>::get() });
    OUString aMarkdown;
    CPPUNIT_ASSERT(aAny >>= aMarkdown);
    return OUStringToOString(aMarkdown, RTL_TEXTENCODING_UTF8);
}

} // anonymous namespace

void ScCopyPasteTest::testTdf84411()
{
    createScDoc();
    ScDocument* pDoc = getScDoc();
    ScTabViewShell* pViewShell = getViewShell();

    // 2. Setup data and formulas
    for (unsigned int r = 0; r <= 4991; ++r)
        for (unsigned int c = 0; c <= 14; ++c)
            pDoc->SetValue( ScAddress(c,r,0), (r+1)*(c+1) );

    pDoc->SetString(ScAddress(15,10000,0), u"=AVERAGE(A10001:O10001)"_ustr);
    pDoc->SetString(ScAddress(16,10000,0), u"=MIN(A10001:O10001)"_ustr);
    pDoc->SetString(ScAddress(17,10000,0), u"=MAX(A10001:O10001)"_ustr);

    lcl_copy(u"P10001:R10001"_ustr, u"P10002:R12500"_ustr, *pDoc, pViewShell);


    // 3. Disable OpenCL
    ScModelObj* pModelObj = comphelper::getFromUnoTunnel<ScModelObj>(mxComponent);
    CPPUNIT_ASSERT(pModelObj);
    bool bOpenCLState = ScCalcConfig::isOpenCLEnabled();
    pModelObj->enableOpenCL(false);
    CPPUNIT_ASSERT(!ScCalcConfig::isOpenCLEnabled() || ScCalcConfig::getForceCalculationType() == ForceCalculationOpenCL);
    pModelObj->enableAutomaticCalculation(true);


    // 4. Copy and Paste
    lcl_copy(u"A1:O2500"_ustr, u"A10001:O12500"_ustr, *pDoc, pViewShell);

    lcl_copy(u"A2501:O5000"_ustr, u"A12501:O15000"_ustr, *pDoc, pViewShell);

    lcl_copy(u"P10001:R10001"_ustr, u"P12501:R15000"_ustr, *pDoc, pViewShell);


    // 5. Close the document (Ctrl-W)
    pModelObj->enableOpenCL(bOpenCLState);
}

void ScCopyPasteTest::testTdf124565()
{
    createScDoc();
    ScDocument* pDoc = getScDoc();
    ScTabViewShell* pViewShell = getViewShell();

    // Set content and height of first row
    pDoc->SetString(ScAddress(0, 0, 0), u"Test"_ustr);
    pDoc->SetRowHeight(0, 0, 500);
    pDoc->SetManualHeight(0, 0, 0, true);

    // Copy first row
    ScDocument aClipDoc(SCDOCMODE_CLIP);
    ScRange aCopyRange(0, 0, 0, aClipDoc.MaxCol(), 0, 0);
    pViewShell->GetViewData().GetMarkData().SetMarkArea(aCopyRange);
    pViewShell->GetViewData().GetView()->CopyToClip(&aClipDoc, false, false, false, false);

    // Paste to second row
    SCTAB nTab = 0;
    SCCOL nCol = 0;
    SCROW nRow = 1;

    ScRange aPasteRange(nCol, nRow, nTab, aClipDoc.MaxCol(), nRow, nTab);
    pViewShell->GetViewData().GetMarkData().SetMarkArea(aPasteRange);
    pViewShell->GetViewData().GetView()->PasteFromClip(InsertDeleteFlags::ALL, &aClipDoc);

    // Copy-pasted?
    CPPUNIT_ASSERT_EQUAL_MESSAGE("String was not pasted!", u"Test"_ustr, pDoc->GetString(nCol, nRow, nTab));

    // And height same as in source?
    CPPUNIT_ASSERT_EQUAL_MESSAGE("Row#2 height is invalid!", sal_uInt16(500), pDoc->GetRowHeight(nRow, nTab));

    CPPUNIT_ASSERT_MESSAGE("Row#2 must be manual height!", pDoc->IsManualRowHeight(nRow, nTab));
}

void ScCopyPasteTest::testTdf126421()
{
    createScDoc();
    ScDocument* pDoc = getScDoc();
    ScTabViewShell* pViewShell = getViewShell();

    // 2. Setup data
    for (int r = 0; r < 2; ++r)
        for (int c = 0; c < 1024; ++c)
            pDoc->SetValue(c, r, 0, (c + 1) * 100 + (r + 1));

    const SCTAB n2ndTab = pDoc->GetMaxTableNumber() + 1;
    pDoc->MakeTable(n2ndTab);
    const auto aTabNames = pDoc->GetAllTableNames();

    lcl_copy(aTabNames[0] + ".A1:AMJ2", aTabNames[n2ndTab] + ".A1:AMJ2", *pDoc, pViewShell);

    // 3. Check all cells in destination table
    for (int r = 0; r < 2; ++r)
        for (int c = 0; c < 1024; ++c)
            CPPUNIT_ASSERT_EQUAL(double((c + 1) * 100 + (r + 1)), pDoc->GetValue(c, r, n2ndTab));
}

void ScCopyPasteTest::testClipboardFormulaUncopiedSheet()
{
    // Given a formula that reads a cell on another sheet:
    createScDoc();
    ScDocument* pDoc = getScDoc();
    pDoc->InsertTab(1, u"Rates"_ustr);
    pDoc->SetValue(ScAddress(0, 0, 1), 5);
    pDoc->SetString(ScAddress(0, 0, 0), u"=$Rates.A1*2"_ustr);

    // When only the formula cell is copied:
    ScDocument aClipDoc(SCDOCMODE_CLIP);
    ScClipParam aClipParam(ScRange(0, 0, 0), false);
    ScMarkData aMark(pDoc->GetSheetLimits());
    aMark.SetMarkArea(ScRange(0, 0, 0));
    pDoc->CopyToClip(aClipParam, &aClipDoc, &aMark, false, false);

    // Then the formula in the clipboard still names the sheet that was not copied, in the
    // document's grammar and in the English one:
    const ScFormulaCell* pCell = aClipDoc.GetFormulaCell(ScAddress(0, 0, 0));
    CPPUNIT_ASSERT(pCell);
    CPPUNIT_ASSERT_EQUAL(u"=$Rates.A1*2"_ustr, pCell->GetFormula());
    sc::CompileFormulaContext aCxt(aClipDoc, formula::FormulaGrammar::GRAM_ENGLISH_XL_A1);
    CPPUNIT_ASSERT_EQUAL(u"=Rates!A1*2"_ustr, pCell->GetFormula(aCxt));
}

void ScCopyPasteTest::testTdf107394()
{
    createScDoc();
    ScDocument* pDoc = getScDoc();

    sal_uInt16 nFirstRowHeight = pDoc->GetRowHeight(0, 0);
    sal_uInt16 nSecondRowHeight = pDoc->GetRowHeight(1, 0);
    CPPUNIT_ASSERT_EQUAL(nFirstRowHeight, nSecondRowHeight);

    // Import values to A1:A2.
    ScImportExport aObj(*pDoc, ScAddress(0,0,0));
    aObj.SetImportBroadcast(true);

    SvMemoryStream aStream;
    aStream.WriteOString("<pre>First\nVery long sentence.</pre>");
    aStream.Seek(0);
    CPPUNIT_ASSERT(aObj.ImportStream(aStream, OUString(), SotClipboardFormatId::HTML));

    CPPUNIT_ASSERT_EQUAL(u"First"_ustr, pDoc->GetString(ScAddress(0,0,0)));
    CPPUNIT_ASSERT_EQUAL(u"Very long sentence."_ustr, pDoc->GetString(ScAddress(0,1,0)));

    nFirstRowHeight = pDoc->GetRowHeight(0, 0);
    nSecondRowHeight = pDoc->GetRowHeight(1, 0);
    CPPUNIT_ASSERT_GREATER(nFirstRowHeight, nSecondRowHeight);

    // Undo, and check the result.
    SfxUndoManager* pUndoMgr = pDoc->GetUndoManager();
    CPPUNIT_ASSERT_MESSAGE("Failed to get the undo manager.", pUndoMgr);
    pUndoMgr->Undo();

    CPPUNIT_ASSERT(pDoc->GetString(ScAddress(0,0,0)).isEmpty());
    CPPUNIT_ASSERT(pDoc->GetString(ScAddress(0,1,0)).isEmpty());

    nFirstRowHeight = pDoc->GetRowHeight(0, 0);
    nSecondRowHeight = pDoc->GetRowHeight(1, 0);
    // Without the accompanying fix in place, this test would have failed:
    // - Expected: 256
    // - Actual  : 477
    // i.e. the increased height of the second row remained after undo.
    CPPUNIT_ASSERT_EQUAL(nFirstRowHeight, nSecondRowHeight);
}

static ScMF lcl_getMergeFlagOfCell(const ScDocument& rDoc, SCCOL nCol, SCROW nRow, SCTAB nTab)
{
    const ScMergeFlagAttr& rMergeFlag = rDoc.GetPattern(nCol, nRow, nTab)->GetItem(ATTR_MERGE_FLAG);
    return rMergeFlag.GetValue();
}

static ScAddress lcl_getMergeSizeOfCell(const ScDocument& rDoc, SCCOL nCol, SCROW nRow, SCTAB nTab)
{
    const ScMergeAttr& rMerge = rDoc.GetPattern(nCol, nRow, nTab)->GetItem(ATTR_MERGE);
    return ScAddress(rMerge.GetColMerge(), rMerge.GetRowMerge(), nTab);
}

void ScCopyPasteTest::testTdf53431_fillOnAutofilter()
{
    createScDoc("ods/tdf53431_autofilterFilldown.ods");
    ScDocument* pDoc = getScDoc();
    ScTabViewShell* pViewShell = getViewShell();

    //Fill should not clone Autofilter button
    pViewShell->GetViewData().GetMarkData().SetMarkArea(ScRange(1, 1, 0, 2, 4, 0));
    pViewShell->FillSimple(FILL_TO_BOTTOM);
    CPPUNIT_ASSERT((lcl_getMergeFlagOfCell(*pDoc, 1, 1, 0) & ScMF::Auto));
    CPPUNIT_ASSERT((lcl_getMergeFlagOfCell(*pDoc, 2, 1, 0) & ScMF::Auto));
    CPPUNIT_ASSERT(!(lcl_getMergeFlagOfCell(*pDoc, 1, 4, 0) & ScMF::Auto));

    pViewShell->GetViewData().GetMarkData().SetMarkArea(ScRange(1, 1, 0, 4, 4, 0));
    pViewShell->FillSimple(FILL_TO_RIGHT);
    CPPUNIT_ASSERT((lcl_getMergeFlagOfCell(*pDoc, 1, 1, 0) & ScMF::Auto));
    CPPUNIT_ASSERT((lcl_getMergeFlagOfCell(*pDoc, 2, 1, 0) & ScMF::Auto));
    CPPUNIT_ASSERT(!(lcl_getMergeFlagOfCell(*pDoc, 4, 1, 0) & ScMF::Auto));
    CPPUNIT_ASSERT(!(lcl_getMergeFlagOfCell(*pDoc, 1, 4, 0) & ScMF::Auto));
    CPPUNIT_ASSERT(!(lcl_getMergeFlagOfCell(*pDoc, 4, 4, 0) & ScMF::Auto));

    //Fill should not delete Autofilter buttons
    pViewShell->GetViewData().GetMarkData().SetMarkArea(ScRange(0, 0, 0, 2, 4, 0));
    pViewShell->FillSimple(FILL_TO_TOP);
    CPPUNIT_ASSERT((lcl_getMergeFlagOfCell(*pDoc, 1, 1, 0) & ScMF::Auto));
    CPPUNIT_ASSERT((lcl_getMergeFlagOfCell(*pDoc, 2, 1, 0) & ScMF::Auto));
    CPPUNIT_ASSERT(!(lcl_getMergeFlagOfCell(*pDoc, 1, 0, 0) & ScMF::Auto));

    //Fill should not clone Autofilter button
    pViewShell->GetViewData().GetMarkData().SetMarkArea(ScRange(1, 1, 0, 2, 4, 0));
    pViewShell->FillSimple(FILL_TO_BOTTOM);
    CPPUNIT_ASSERT((lcl_getMergeFlagOfCell(*pDoc, 1, 1, 0) & ScMF::Auto));
    CPPUNIT_ASSERT((lcl_getMergeFlagOfCell(*pDoc, 2, 1, 0) & ScMF::Auto));
    CPPUNIT_ASSERT(!(lcl_getMergeFlagOfCell(*pDoc, 1, 4, 0) & ScMF::Auto));

    pViewShell->GetViewData().GetMarkData().SetMarkArea(ScRange(1, 1, 0, 4, 4, 0));
    pViewShell->FillSimple(FILL_TO_RIGHT);
    CPPUNIT_ASSERT((lcl_getMergeFlagOfCell(*pDoc, 1, 1, 0) & ScMF::Auto));
    CPPUNIT_ASSERT((lcl_getMergeFlagOfCell(*pDoc, 2, 1, 0) & ScMF::Auto));
    CPPUNIT_ASSERT(!(lcl_getMergeFlagOfCell(*pDoc, 4, 1, 0) & ScMF::Auto));
    CPPUNIT_ASSERT(!(lcl_getMergeFlagOfCell(*pDoc, 1, 4, 0) & ScMF::Auto));
    CPPUNIT_ASSERT(!(lcl_getMergeFlagOfCell(*pDoc, 4, 4, 0) & ScMF::Auto));

    //Fill should not delete Autofilter buttons
    pViewShell->GetViewData().GetMarkData().SetMarkArea(ScRange(0, 0, 0, 2, 4, 0));
    pViewShell->FillSimple(FILL_TO_TOP);
    CPPUNIT_ASSERT((lcl_getMergeFlagOfCell(*pDoc, 1, 1, 0) & ScMF::Auto));
    CPPUNIT_ASSERT((lcl_getMergeFlagOfCell(*pDoc, 2, 1, 0) & ScMF::Auto));
    CPPUNIT_ASSERT(!(lcl_getMergeFlagOfCell(*pDoc, 1, 0, 0) & ScMF::Auto));

    pViewShell->GetViewData().GetMarkData().SetMarkArea(ScRange(0, 0, 0, 4, 4, 0));
    pViewShell->FillSimple(FILL_TO_LEFT);
    CPPUNIT_ASSERT((lcl_getMergeFlagOfCell(*pDoc, 1, 1, 0) & ScMF::Auto));
    CPPUNIT_ASSERT((lcl_getMergeFlagOfCell(*pDoc, 2, 1, 0) & ScMF::Auto));
    CPPUNIT_ASSERT(!(lcl_getMergeFlagOfCell(*pDoc, 0, 1, 0) & ScMF::Auto));
}

void ScCopyPasteTest::testTdf40993_fillMergedCells()
{
    createScDoc("ods/tdf40993_fillMergedCells.ods");
    ScDocument* pDoc = getScDoc();
    ScTabViewShell* pViewShell = getViewShell();

    // check content of the merged cell H11:I11
    CPPUNIT_ASSERT_EQUAL(u"1.5"_ustr, pDoc->GetString(ScAddress(7, 10, 0)));

    // fill operation on the merged cell should clone ATTR_MERGE and ATTR_MERGE_FLAG
    // (as long as ATTR_MERGE_FLAG has only ScMF::Hor or ScMF::Ver)
    //
    // select merged cell
    pViewShell->GetViewData().GetMarkData().SetMarkArea(ScRange(7, 10, 0, 8, 10, 0));
    // copy its content in the next ten rows
    pViewShell->FillAuto(FILL_TO_BOTTOM, 7, 10, 8, 10, 10);
    for (int i = 7; i < 9; i++)
    {
        ScMF nOriginFlag = lcl_getMergeFlagOfCell(*pDoc, i, 10, 0);
        ScAddress aOriginMerge = lcl_getMergeSizeOfCell(*pDoc, i, 10, 0);

        // ATTR_MERGE_FLAG: top left cell is NONE, the other cell shows horizontal overlapping
        CPPUNIT_ASSERT_EQUAL(i == 7 ? ScMF::NONE : ScMF::Hor, nOriginFlag);

        // ATTR_MERGE: top left cell contains the size of the
        // merged area (2:1), the other cell doesn't
        CPPUNIT_ASSERT_EQUAL(i == 7 ? ScAddress(2, 1, 0): ScAddress(0, 0, 0), aOriginMerge);

        for (int j = 11; j < 21; j++)
        {
            // check copying of ATTR_MERGE and ATTR_MERGE_FLAG
            CPPUNIT_ASSERT_EQUAL(lcl_getMergeFlagOfCell(*pDoc, i, j, 0), nOriginFlag);
            CPPUNIT_ASSERT_EQUAL(lcl_getMergeSizeOfCell(*pDoc, i, j, 0), aOriginMerge);
        }
    }

    CPPUNIT_ASSERT_EQUAL(lcl_getMergeFlagOfCell(*pDoc, 7, 21, 0),
                    lcl_getMergeFlagOfCell(*pDoc, 7, 10, 0));
    CPPUNIT_ASSERT(lcl_getMergeSizeOfCell(*pDoc, 7, 21, 0) !=
                    lcl_getMergeSizeOfCell(*pDoc, 7, 10, 0));
    CPPUNIT_ASSERT(lcl_getMergeFlagOfCell(*pDoc, 8, 21, 0) !=
                    lcl_getMergeFlagOfCell(*pDoc, 8, 10, 0));
    CPPUNIT_ASSERT_EQUAL(lcl_getMergeSizeOfCell(*pDoc, 8, 21, 0),
                    lcl_getMergeSizeOfCell(*pDoc, 8, 10, 0));

    // area A6:E9 with various merged cells copied vertically and horizontally
    pViewShell->GetViewData().GetMarkData().SetMarkArea(ScRange(0, 5, 0, 4, 8, 0));
    pViewShell->FillAuto(FILL_TO_BOTTOM, 0, 5, 4, 8, 12);
    pViewShell->GetViewData().GetMarkData().SetMarkArea(ScRange(0, 5, 0, 4, 8, 0));
    pViewShell->FillAuto(FILL_TO_RIGHT, 0, 5, 4, 8, 10);
    for (int i = 0; i < 5; i++)
    {
        for (int j = 5; j < 9; j++)
        {
            ScMF nOriginFlag = lcl_getMergeFlagOfCell(*pDoc, i, j, 0);
            ScAddress aOriginMerge = lcl_getMergeSizeOfCell(*pDoc, i, j, 0);
            // copies contain the same ATTR_MERGE and ATTR_MERGE_FLAG
            for (int k = 0; k < 12; k += 4)
            {
                CPPUNIT_ASSERT_EQUAL(lcl_getMergeFlagOfCell(*pDoc, i, j + k, 0), nOriginFlag);
                CPPUNIT_ASSERT_EQUAL(lcl_getMergeSizeOfCell(*pDoc, i, j + k, 0), aOriginMerge);
            }
            for (int k = 0; k < 10; k += 5)
            {
                CPPUNIT_ASSERT_EQUAL(lcl_getMergeFlagOfCell(*pDoc, i + k, j, 0), nOriginFlag);
                CPPUNIT_ASSERT_EQUAL(lcl_getMergeSizeOfCell(*pDoc, i + k, j, 0), aOriginMerge);
            }
        }
    }
    CPPUNIT_ASSERT_EQUAL(ScAddress(2, 4, 0), lcl_getMergeSizeOfCell(*pDoc, 1, 5, 0));
    CPPUNIT_ASSERT_EQUAL(ScAddress(1, 2, 0), lcl_getMergeSizeOfCell(*pDoc, 0, 5, 0));
    CPPUNIT_ASSERT_EQUAL(ScAddress(1, 2, 0), lcl_getMergeSizeOfCell(*pDoc, 4, 6, 0));
    CPPUNIT_ASSERT_EQUAL(ScAddress(2, 1, 0), lcl_getMergeSizeOfCell(*pDoc, 3, 5, 0));
}

static void lcl_clickAndCheckCurrentArea(SCCOL nCol, SCROW nRow, SCCOL nCol2, SCROW nRow2, ScTabViewShell* pViewShell)
{
    ScRange aRange;
    pViewShell->GetViewData().SetCurX(nCol);
    pViewShell->GetViewData().SetCurY(nRow);
    pViewShell->GetViewData().GetSimpleArea(aRange);
    CPPUNIT_ASSERT_EQUAL(aRange, ScRange(nCol, nRow, 0, nCol2, nRow2, 0));
}

void ScCopyPasteTest::testTdf43958_clickSelectOnMergedCells()
{
    createScDoc("ods/tdf40993_fillMergedCells.ods");
    ScTabViewShell* pViewShell = getViewShell();

    // select cell (e.g. by clicking on it) and check what is selected [but not marked]:
    // if it is the top left cell of a merged area, the selection is enlarged to the area
    lcl_clickAndCheckCurrentArea(1, 5, 2, 8, pViewShell);    // B6 -> B6:C9
    lcl_clickAndCheckCurrentArea(0, 5, 0, 6, pViewShell);    // A6 -> A6:A7
    lcl_clickAndCheckCurrentArea(3, 5, 4, 5, pViewShell);    // D6 -> D6:E6
    lcl_clickAndCheckCurrentArea(4, 6, 4, 7, pViewShell);    // D7 -> D6:D7
    lcl_clickAndCheckCurrentArea(7, 10, 8, 10, pViewShell);  // H11 -> H11:I11
    lcl_clickAndCheckCurrentArea(7, 13, 8, 13, pViewShell);  // H14 -> H14:I14

    // otherwise it remains the same
    lcl_clickAndCheckCurrentArea(0, 7, 0, 7, pViewShell);    // A8
    lcl_clickAndCheckCurrentArea(0, 8, 0, 8, pViewShell);    // A9
    lcl_clickAndCheckCurrentArea(2, 6, 2, 6, pViewShell);    // C7
    lcl_clickAndCheckCurrentArea(2, 7, 2, 7, pViewShell);    // C8
    lcl_clickAndCheckCurrentArea(2, 8, 2, 8, pViewShell);    // C9
}

void ScCopyPasteTest::testTdf88782_autofillLinearNumbersInMergedCells()
{
    createScDoc("ods/tdf88782_AutofillLinearNumbersInMergedCells.ods");
    ScDocument* pDoc = getScDoc();
    ScTabViewShell* pViewShell = getViewShell();

    // merge the yellow cells
    ScCellMergeOption aMergeOptions(9, 11, 10, 13);     //J12:K14
    aMergeOptions.maTabs.insert(0);
    ScDocShell* pDocSh = pViewShell->GetViewData().GetDocShell();
    pDocSh->GetDocFunc().MergeCells(aMergeOptions, false, true, true, false);

    // fillauto numbers, these areas contain mostly merged cells
    pViewShell->FillAuto(FILL_TO_BOTTOM, 1, 8, 3, 14, 7);    // B9:D15 ->  B9:D22
    pViewShell->FillAuto(FILL_TO_BOTTOM, 5, 8, 7, 17, 10);   // F9:H18 ->  F9:H28
    pViewShell->FillAuto(FILL_TO_BOTTOM, 9, 8, 10, 13, 6);   // J9:K14 ->  J9:K20
    pViewShell->FillAuto(FILL_TO_RIGHT, 9, 30, 16, 35, 8);   //J31:Q36 -> J31:Y36
    pViewShell->FillAuto(FILL_TO_LEFT, 9, 30, 16, 35, 8);    //J31:Q36 -> B31:Q36

    // compare the results of fill-down with the reference stored in the test file
    // this compares the whole area blindly, for specific test cases, check the test file
    // the test file have instructions / explanations, so that is easy to understand
    for (int nCol = 1; nCol <= 10; nCol++)
    {
        for (int nRow = 8; nRow <= 27; nRow++)
        {
            CellType nType1 = pDoc->GetCellType(ScAddress(nCol, nRow, 0));
            CellType nType2 = pDoc->GetCellType(ScAddress(nCol + 22, nRow, 0));
            double* pValue1 = pDoc->GetValueCell(ScAddress(nCol, nRow, 0));
            double* pValue2 = pDoc->GetValueCell(ScAddress(nCol + 22, nRow, 0));

            CPPUNIT_ASSERT_EQUAL(nType1, nType2);
            if (pValue2 != nullptr)
                CPPUNIT_ASSERT_EQUAL(*pValue1, *pValue2);   //cells with number value
            else
                CPPUNIT_ASSERT_EQUAL(pValue1, pValue2);     //empty cells
        }
    }

    // compare the results of fill-right and left with the reference stored in the test file
    for (int nCol = 1; nCol <= 24; nCol++)
    {
        for (int nRow = 30; nRow <= 35; nRow++)
        {
            CellType nType1 = pDoc->GetCellType(ScAddress(nCol, nRow, 0));
            CellType nType2 = pDoc->GetCellType(ScAddress(nCol, nRow + 16, 0));
            double* pValue1 = pDoc->GetValueCell(ScAddress(nCol, nRow, 0));
            double* pValue2 = pDoc->GetValueCell(ScAddress(nCol, nRow + 16, 0));

            CPPUNIT_ASSERT_EQUAL(nType1, nType2);
            if (pValue2 != nullptr)
                CPPUNIT_ASSERT_EQUAL(*pValue1, *pValue2);
            else
                CPPUNIT_ASSERT_EQUAL(pValue1, pValue2);
        }
    }
}

void ScCopyPasteTest::tdf137621_autofillMergedBool()
{
    createScDoc("ods/tdf137621_autofillMergedBool.ods");
    ScDocument* pDoc = getScDoc();
    ScTabViewShell* pViewShell = getViewShell();

    // fillauto booleans, these areas contain only merged cells
    pViewShell->FillAuto(FILL_TO_RIGHT, 0, 4, 3, 5, 8);   //A5:D6

    // compare the results of fill-right with the reference stored in the test file
    // this compares the whole area blindly, for specific test cases, check the test file
    for (int nCol = 4; nCol <= 11; nCol++)
    {
        for (int nRow = 4; nRow <= 5; nRow++)
        {
            CellType nType1 = pDoc->GetCellType(ScAddress(nCol, nRow, 0));
            CellType nType2 = pDoc->GetCellType(ScAddress(nCol, nRow + 3, 0));
            double* pValue1 = pDoc->GetValueCell(ScAddress(nCol, nRow, 0));
            double* pValue2 = pDoc->GetValueCell(ScAddress(nCol, nRow + 3, 0));

            CPPUNIT_ASSERT_EQUAL(nType1, nType2);
            if (pValue2 != nullptr)
                CPPUNIT_ASSERT_EQUAL(*pValue1, *pValue2);   //cells with boolean value
            else
                CPPUNIT_ASSERT_EQUAL(pValue1, pValue2);     //empty cells
        }
    }
}

void ScCopyPasteTest::tdf137205_autofillDatesInMergedCells()
{
    createScDoc("ods/tdf137205_AutofillDatesInMergedCells.ods");
    ScDocument* pDoc = getScDoc();
    ScTabViewShell* pViewShell = getViewShell();

    // fillauto dates, this areas contain only merged cells
    pViewShell->FillAuto(FILL_TO_RIGHT, 1, 5, 4, 7, 8);   //B6:E8

    // compare the results of fill-right with the reference stored in the test file
    // this compares the whole area blindly, for specific test cases, check the test file
    for (int nCol = 5; nCol <= 12; nCol++)
    {
        for (int nRow = 5; nRow <= 7; nRow++)
        {
            CellType nType1 = pDoc->GetCellType(ScAddress(nCol, nRow, 0));
            CellType nType2 = pDoc->GetCellType(ScAddress(nCol, nRow + 5, 0));
            double* pValue1 = pDoc->GetValueCell(ScAddress(nCol, nRow, 0));
            double* pValue2 = pDoc->GetValueCell(ScAddress(nCol, nRow + 5, 0));

            CPPUNIT_ASSERT_EQUAL(nType1, nType2);
            if (pValue2 != nullptr)
                CPPUNIT_ASSERT_EQUAL(*pValue1, *pValue2);   //cells with number value
            else
                CPPUNIT_ASSERT_EQUAL(pValue1, pValue2);     //empty cells
        }
    }
}

void ScCopyPasteTest::addToUserList(const OUString& rStr)
{
    ScGlobal::GetUserList().emplace_back(rStr);
}

void ScCopyPasteTest::tdf137653_137654_autofillUserlist()
{
    createScDoc("ods/tdf137653_137654_autofillUserlist.ods");
    ScDocument* pDoc = getScDoc();
    ScTabViewShell* pViewShell = getViewShell();

    // delete every userlist to make sure there won't be any string that is in 2 different userlist
    ScGlobal::GetUserList().clear();
    addToUserList({ u"January,February,March,April,May,June,July,August,September,October,November,December"_ustr });
    const ScUserListData* pListData = ScGlobal::GetUserList().GetData(u"January"_ustr);
    sal_uInt16 nIdx1 = 0, nIdx2 = 0;
    bool bHasIdx1, bHasIdx2;
    bool bMatchCase = false;

    // fillauto userlist, these areas contain only merged cells
    pViewShell->FillAuto(FILL_TO_RIGHT, 4, 5, 6, 7, 3);   //E6:G8
    pViewShell->FillAuto(FILL_TO_LEFT, 4, 5, 6, 7, 3);    //E6:G8
    pViewShell->FillAuto(FILL_TO_BOTTOM, 1, 18, 3, 19, 2); //B19:D20
    pViewShell->FillAuto(FILL_TO_TOP, 1, 18, 3, 19, 2);    //B19:D20

    // compare the results of fill-right / -left with the reference stored in the test file
    // this compares the whole area blindly, for specific test cases, check the test file
    for (int nCol = 1; nCol <= 9; nCol++)
    {
        for (int nRow = 5; nRow <= 7; nRow++)
        {
            CellType nType1 = pDoc->GetCellType(ScAddress(nCol, nRow, 0));
            CellType nType2 = pDoc->GetCellType(ScAddress(nCol, nRow + 4, 0));
            bHasIdx1 = pListData->GetSubIndex(pDoc->GetString(nCol, nRow, 0), nIdx1, bMatchCase);
            bHasIdx2 = pListData->GetSubIndex(pDoc->GetString(nCol, nRow + 4, 0), nIdx2, bMatchCase);

            CPPUNIT_ASSERT_EQUAL(nType1, nType2);
            CPPUNIT_ASSERT(bHasIdx1);
            CPPUNIT_ASSERT(bHasIdx2);
            CPPUNIT_ASSERT_EQUAL(nIdx1, nIdx2);   // userlist index value of cells
        }
    }

    // compare the results of fill-up / -down
    for (int nCol = 1; nCol <= 3; nCol++)
    {
        for (int nRow = 16; nRow <= 21; nRow++)
        {
            CellType nType1 = pDoc->GetCellType(ScAddress(nCol, nRow, 0));
            CellType nType2 = pDoc->GetCellType(ScAddress(nCol + 4, nRow, 0));
            bHasIdx1 = pListData->GetSubIndex(pDoc->GetString(nCol, nRow, 0), nIdx1, bMatchCase);
            bHasIdx2 = pListData->GetSubIndex(pDoc->GetString(nCol + 4, nRow, 0), nIdx2, bMatchCase);

            CPPUNIT_ASSERT_EQUAL(nType1, nType2);
            CPPUNIT_ASSERT(bHasIdx1);
            CPPUNIT_ASSERT(bHasIdx2);
            CPPUNIT_ASSERT_EQUAL(nIdx1, nIdx2);   // userlist index value of cells
        }
    }
}

void ScCopyPasteTest::tdf113500_autofillMixed()
{
    createScDoc("ods/tdf113500_autofillMixed.ods");
    ScDocument* pDoc = getScDoc();
    ScTabViewShell* pViewShell = getViewShell();

    // fillauto userlist, these areas contain only merged cells
    pViewShell->FillAuto(FILL_TO_RIGHT, 4, 5, 6, 7, 3);   //E6:G8
    pViewShell->FillAuto(FILL_TO_LEFT, 4, 5, 6, 7, 3);    //E6:G8
    pViewShell->FillAuto(FILL_TO_BOTTOM, 1, 18, 3, 19, 2); //B19:D20
    pViewShell->FillAuto(FILL_TO_TOP, 1, 18, 3, 19, 2);    //B19:D20

    // compare the results of fill-right / -left with the reference stored in the test file
    // this compares the whole area blindly, for specific test cases, check the test file
    // do not check the 3. row: a1,b2,a3. It is another bug to fix
    for (int nCol = 1; nCol <= 9; nCol++)
    {
        for (int nRow = 5; nRow <= 6; nRow++)
        {
            CellType nType1 = pDoc->GetCellType(ScAddress(nCol, nRow, 0));
            CellType nType2 = pDoc->GetCellType(ScAddress(nCol, nRow + 4, 0));
            OUString aStr1 = pDoc->GetString(nCol, nRow, 0);
            OUString aStr2 = pDoc->GetString(nCol, nRow + 4, 0);

            CPPUNIT_ASSERT_EQUAL(nType1, nType2);
            CPPUNIT_ASSERT_EQUAL(aStr1, aStr2);
        }
    }

    // compare the results of fill-up / -down
    // do not check the 2. column: 1st,3rd. It is another bug to fix
    for (int nCol = 1; nCol <= 3; nCol+=2)
    {
        for (int nRow = 16; nRow <= 21; nRow++)
        {
            CellType nType1 = pDoc->GetCellType(ScAddress(nCol, nRow, 0));
            CellType nType2 = pDoc->GetCellType(ScAddress(nCol + 4, nRow, 0));
            OUString aStr1 = pDoc->GetString(nCol, nRow, 0);
            OUString aStr2 = pDoc->GetString(nCol + 4, nRow, 0);

            CPPUNIT_ASSERT_EQUAL(nType1, nType2);
            CPPUNIT_ASSERT_EQUAL(aStr1, aStr2);
        }
    }
}

void ScCopyPasteTest::tdf137625_autofillMergedUserlist()
{
    createScDoc("ods/tdf137625_autofillMergedUserlist.ods");
    ScDocument* pDoc = getScDoc();
    ScTabViewShell* pViewShell = getViewShell();

    // delete every userlist to make sure there won't be any string that is in 2 different userlist
    ScGlobal::GetUserList().clear();
    addToUserList({ u"January,February,March,April,May,June,July,August,September,October,November,December"_ustr });
    const ScUserListData* pListData = ScGlobal::GetUserList().GetData(u"January"_ustr);
    sal_uInt16 nIdx1 = 0, nIdx2 = 0;
    bool bHasIdx1, bHasIdx2;
    bool bMatchCase = false;

    // fillauto userlist, these areas contain only merged cells
    pViewShell->FillAuto(FILL_TO_RIGHT, 7, 5, 12, 7, 6);   //H6:M8
    pViewShell->FillAuto(FILL_TO_LEFT, 7, 5, 12, 7, 6);    //H6:M8
    pViewShell->FillAuto(FILL_TO_BOTTOM, 1, 20, 3, 23, 4); //B21:D24
    pViewShell->FillAuto(FILL_TO_TOP, 1, 20, 3, 23, 4);    //B21:D24

    // compare the results of fill-right / -left with the reference stored in the test file
    // this compares the whole area blindly, for specific test cases, check the test file
    for (int nCol = 1; nCol <= 18; nCol++)
    {
        for (int nRow = 5; nRow <= 7; nRow++)
        {
            CellType nType1 = pDoc->GetCellType(ScAddress(nCol, nRow, 0));
            CellType nType2 = pDoc->GetCellType(ScAddress(nCol, nRow + 4, 0));
            bHasIdx1 = pListData->GetSubIndex(pDoc->GetString(nCol, nRow, 0), nIdx1, bMatchCase);
            bHasIdx2 = pListData->GetSubIndex(pDoc->GetString(nCol, nRow + 4, 0), nIdx2, bMatchCase);

            CPPUNIT_ASSERT_EQUAL(nType1, nType2);
            CPPUNIT_ASSERT_EQUAL(bHasIdx1, bHasIdx2);
            if (bHasIdx1)
                CPPUNIT_ASSERT_EQUAL(nIdx1, nIdx2);   //cells with userlist value
        }
    }

    // compare the results of fill-up / -down
    for (int nCol = 1; nCol <= 3; nCol++)
    {
        for (int nRow = 16; nRow <= 27; nRow++)
        {
            CellType nType1 = pDoc->GetCellType(ScAddress(nCol, nRow, 0));
            CellType nType2 = pDoc->GetCellType(ScAddress(nCol + 4, nRow, 0));
            bHasIdx1 = pListData->GetSubIndex(pDoc->GetString(nCol, nRow, 0), nIdx1, bMatchCase);
            bHasIdx2 = pListData->GetSubIndex(pDoc->GetString(nCol + 4, nRow, 0), nIdx2, bMatchCase);

            CPPUNIT_ASSERT_EQUAL(nType1, nType2);
            CPPUNIT_ASSERT_EQUAL(bHasIdx1, bHasIdx2);
            if (bHasIdx1)
                CPPUNIT_ASSERT_EQUAL(nIdx1, nIdx2);   //cells with userlist value
        }
    }
}

void ScCopyPasteTest::tdf137624_autofillMergedMixed()
{
    createScDoc("ods/tdf137624_autofillMergedMixed.ods");
    ScDocument* pDoc = getScDoc();
    ScTabViewShell* pViewShell = getViewShell();

    // add 1aa,2bb,3cc,4dd,5ee,6ff to userlist, to test that autofill won't confuse it with 1aa,3aa
    // delete every userlist to make sure there won't be any string that is in 2 different userlist
    ScGlobal::GetUserList().clear();
    addToUserList({ u"1aa,2bb,3cc,4dd,5ee,6ff"_ustr });

    // fillauto mixed (string + number), these areas contain only merged cells
    pViewShell->FillAuto(FILL_TO_RIGHT, 7, 5, 12, 7, 6);   //H6:M8
    pViewShell->FillAuto(FILL_TO_LEFT, 7, 5, 12, 7, 6);    //H6:M8
    pViewShell->FillAuto(FILL_TO_BOTTOM, 1, 20, 3, 23, 4); //B21:D24
    pViewShell->FillAuto(FILL_TO_TOP, 1, 20, 3, 23, 4);    //B21:D24

    // compare the results of fill-right / -left with the reference stored in the test file
    // this compares the whole area blindly, for specific test cases, check the test file
    for (int nCol = 1; nCol <= 18; nCol++)
    {
        for (int nRow = 5; nRow <= 7; nRow++)
        {
            CellType nType1 = pDoc->GetCellType(ScAddress(nCol, nRow, 0));
            CellType nType2 = pDoc->GetCellType(ScAddress(nCol, nRow + 4, 0));
            OUString aStr1 = pDoc->GetString(nCol, nRow, 0);
            OUString aStr2 = pDoc->GetString(nCol, nRow + 4, 0);

            CPPUNIT_ASSERT_EQUAL(nType1, nType2);
            CPPUNIT_ASSERT_EQUAL(aStr1, aStr2);
        }
    }

    // compare the results of fill-up / -down
    for (int nCol = 1; nCol <= 3; nCol++)
    {
        for (int nRow = 16; nRow <= 27; nRow++)
        {
            CellType nType1 = pDoc->GetCellType(ScAddress(nCol, nRow, 0));
            CellType nType2 = pDoc->GetCellType(ScAddress(nCol + 4, nRow, 0));
            OUString aStr1 = pDoc->GetString(nCol, nRow, 0);
            OUString aStr2 = pDoc->GetString(nCol + 4, nRow, 0);

            CPPUNIT_ASSERT_EQUAL(nType1, nType2);
            CPPUNIT_ASSERT_EQUAL(aStr1, aStr2);
        }
    }
}

void ScCopyPasteTest::tdf122716_rtf_portion_encoding()
{
    // Given a document with an explicitly defined "204" (Russian) charset for a font,
    // and a cell having contents of "Šampūnas", which has character "Š" representable
    // in Windows-1252 (RTF default), but not in Windows-1251 (i.e. charset 204):
    createScDoc("xlsx/tdf122716_font_with_charset.xlsx");
    ScModelObj* pModelObj = comphelper::getFromUnoTunnel<ScModelObj>(mxComponent);
    // Obtain a transferable, similar to what happens on copy to clipboard:
    auto xTransferable = pModelObj->getSelection();
    // Get the RTF data:
    auto rtf_any = xTransferable->getTransferData({ u"text/rtf"_ustr, {}, {} });
    cpo::uno::Sequence<sal_Int8> rtf_bytes;
    CPPUNIT_ASSERT(rtf_any >>= rtf_bytes);
    OString rtf_string(reinterpret_cast<const char*>(rtf_bytes.getConstArray()),
                       rtf_bytes.getLength());
    // Check that the font with charset was actually emitted
    CPPUNIT_ASSERT(rtf_string.indexOf("\\fcharset204 Liberation Sans;") >= 0);
    // Make sure that Unicode markup is emitted for the non-Ascii characters.
    // Without the fix, "\u352" wasn't there, because the export was using Windows-1252
    // encoding unconditionally, even though the exported font defined a different one;
    // so the exported characters only had Unicode markup, when not representable in the
    // Windows-1252 encoding, and "Š" got exported as "\'8a". On import to Writer, font
    // encoding was used, and "\'8a" was interpreted as a Cyrillic alphabet character.
    CPPUNIT_ASSERT(rtf_string.indexOf("\\u352\\'3famp\\u363\\'3fnas") >= 0);
}

void ScCopyPasteTest::testMarkdownImportTable()
{
    // Given a markdown table:
    createScDoc();
    ScDocument* pDoc = getScDoc();

    ScImportExport aObj(*pDoc, ScAddress(0, 0, 0));
    aObj.SetImportBroadcast(true);

    SvMemoryStream aStream;
    aStream.WriteOString(
        "| Name | Age |\n"
        "| --- | --- |\n"
        "| Alice | 30 |\n"
        "| Bob | 25 |\n");
    aStream.Seek(0);

    // When importing as markdown:
    CPPUNIT_ASSERT(aObj.ImportStream(aStream, OUString(), SotClipboardFormatId::MARKDOWN));

    // Then the table should be populated into cells:
    CPPUNIT_ASSERT_EQUAL(u"Name"_ustr, pDoc->GetString(ScAddress(0, 0, 0)));
    CPPUNIT_ASSERT_EQUAL(u"Age"_ustr, pDoc->GetString(ScAddress(1, 0, 0)));
    CPPUNIT_ASSERT_EQUAL(u"Alice"_ustr, pDoc->GetString(ScAddress(0, 1, 0)));
    CPPUNIT_ASSERT_EQUAL(u"30"_ustr, pDoc->GetString(ScAddress(1, 1, 0)));
    CPPUNIT_ASSERT_EQUAL(u"Bob"_ustr, pDoc->GetString(ScAddress(0, 2, 0)));
    CPPUNIT_ASSERT_EQUAL(u"25"_ustr, pDoc->GetString(ScAddress(1, 2, 0)));
}

void ScCopyPasteTest::testMarkdownImportPlainText()
{
    // Given plain markdown text (no formatting):
    createScDoc();
    ScDocument* pDoc = getScDoc();

    ScImportExport aObj(*pDoc, ScAddress(0, 0, 0));
    aObj.SetImportBroadcast(true);

    SvMemoryStream aStream;
    aStream.WriteOString("Hello world");
    aStream.Seek(0);

    // When importing as markdown:
    CPPUNIT_ASSERT(aObj.ImportStream(aStream, OUString(), SotClipboardFormatId::MARKDOWN));

    // Then the text should appear in A1:
    CPPUNIT_ASSERT_EQUAL(u"Hello world"_ustr, pDoc->GetString(ScAddress(0, 0, 0)));
}

void ScCopyPasteTest::testMarkdownImportFormattedText()
{
    // Given markdown with bold and italic formatting:
    createScDoc();
    ScDocument* pDoc = getScDoc();

    ScImportExport aObj(*pDoc, ScAddress(0, 0, 0));
    aObj.SetImportBroadcast(true);

    SvMemoryStream aStream;
    aStream.WriteOString("**bold** and *italic*");
    aStream.Seek(0);

    // When importing as markdown:
    CPPUNIT_ASSERT(aObj.ImportStream(aStream, OUString(), SotClipboardFormatId::MARKDOWN));

    // Then the cell should contain the text (formatting is applied via HTML):
    CPPUNIT_ASSERT_EQUAL(u"bold and italic"_ustr, pDoc->GetString(ScAddress(0, 0, 0)));

    // Then bold and italic formatting should be preserved:
    const EditTextObject* pEditObj = pDoc->GetEditText(ScAddress(0, 0, 0));
    CPPUNIT_ASSERT_MESSAGE("Expected EditTextObject for formatted cell.", pEditObj);

    std::vector<EECharAttrib> aAttribs;
    pEditObj->GetCharAttribs(0, aAttribs);

    bool bHasBold = std::any_of(aAttribs.begin(), aAttribs.end(),
        [](const EECharAttrib& rAttrib) {
            return rAttrib.pAttr->Which() == EE_CHAR_WEIGHT
                   && static_cast<const SvxWeightItem&>(*rAttrib.pAttr).GetWeight() == WEIGHT_BOLD;
        });
    CPPUNIT_ASSERT_MESSAGE("Expected bold formatting.", bHasBold);

    bool bHasItalic = std::any_of(aAttribs.begin(), aAttribs.end(),
        [](const EECharAttrib& rAttrib) {
            return rAttrib.pAttr->Which() == EE_CHAR_ITALIC
                   && static_cast<const SvxPostureItem&>(*rAttrib.pAttr).GetPosture() == ITALIC_NORMAL;
        });
    CPPUNIT_ASSERT_MESSAGE("Expected italic formatting.", bHasItalic);
}

void ScCopyPasteTest::testMarkdownImportMultiParagraph()
{
    // Given markdown with multiple paragraphs:
    createScDoc();
    ScDocument* pDoc = getScDoc();

    ScImportExport aObj(*pDoc, ScAddress(0, 0, 0));
    aObj.SetImportBroadcast(true);

    SvMemoryStream aStream;
    aStream.WriteOString("First\n\nSecond\n\nThird");
    aStream.Seek(0);

    // When importing as markdown:
    CPPUNIT_ASSERT(aObj.ImportStream(aStream, OUString(), SotClipboardFormatId::MARKDOWN));

    // Then paragraphs should be in a single cell:
    const EditTextObject* pEditObj = pDoc->GetEditText(ScAddress(0, 0, 0));
    CPPUNIT_ASSERT(pEditObj);
    CPPUNIT_ASSERT_EQUAL(sal_Int32(3), pEditObj->GetParagraphCount());
    CPPUNIT_ASSERT_EQUAL(u"First"_ustr, pEditObj->GetText(0));
    CPPUNIT_ASSERT_EQUAL(u"Second"_ustr, pEditObj->GetText(1));
    CPPUNIT_ASSERT_EQUAL(u"Third"_ustr, pEditObj->GetText(2));
}

void ScCopyPasteTest::testMarkdownImportIsSupported()
{
    // Verify that MARKDOWN is a supported import format:
    CPPUNIT_ASSERT(ScImportExport::IsFormatSupported(SotClipboardFormatId::MARKDOWN));
}

void ScCopyPasteTest::testMarkdownImportHeading()
{
    // Given markdown with headings:
    createScDoc();
    ScDocument* pDoc = getScDoc();

    ScImportExport aObj(*pDoc, ScAddress(0, 0, 0));
    aObj.SetImportBroadcast(true);

    SvMemoryStream aStream;
    aStream.WriteOString("# Title\n## Subtitle\nSome text\n");
    aStream.Seek(0);

    // When importing as markdown:
    CPPUNIT_ASSERT(aObj.ImportStream(aStream, OUString(), SotClipboardFormatId::MARKDOWN));

    // Then headings and text should be in a single cell with formatting:
    const EditTextObject* pEditObj = pDoc->GetEditText(ScAddress(0, 0, 0));
    CPPUNIT_ASSERT(pEditObj);
    CPPUNIT_ASSERT_EQUAL(sal_Int32(3), pEditObj->GetParagraphCount());
    CPPUNIT_ASSERT_EQUAL(u"Title"_ustr, pEditObj->GetText(0));
    CPPUNIT_ASSERT_EQUAL(u"Subtitle"_ustr, pEditObj->GetText(1));
    CPPUNIT_ASSERT_EQUAL(u"Some text"_ustr, pEditObj->GetText(2));

    // H1 paragraph should be bold:
    std::vector<EECharAttrib> aAttribs;
    pEditObj->GetCharAttribs(0, aAttribs);
    bool bH1Bold = std::any_of(aAttribs.begin(), aAttribs.end(),
        [](const EECharAttrib& rAttrib) {
            return rAttrib.pAttr->Which() == EE_CHAR_WEIGHT
                   && static_cast<const SvxWeightItem&>(*rAttrib.pAttr).GetWeight() == WEIGHT_BOLD;
        });
    CPPUNIT_ASSERT_MESSAGE("H1 should be bold.", bH1Bold);

    // H2 paragraph should be bold:
    pEditObj->GetCharAttribs(1, aAttribs);
    bool bH2Bold = std::any_of(aAttribs.begin(), aAttribs.end(),
        [](const EECharAttrib& rAttrib) {
            return rAttrib.pAttr->Which() == EE_CHAR_WEIGHT
                   && static_cast<const SvxWeightItem&>(*rAttrib.pAttr).GetWeight() == WEIGHT_BOLD;
        });
    CPPUNIT_ASSERT_MESSAGE("H2 should be bold.", bH2Bold);
}

void ScCopyPasteTest::testMarkdownImportList()
{
    // Given a markdown unordered list:
    createScDoc();
    ScDocument* pDoc = getScDoc();

    ScImportExport aObj(*pDoc, ScAddress(0, 0, 0));
    aObj.SetImportBroadcast(true);

    SvMemoryStream aStream;
    aStream.WriteOString("- Apple\n- Banana\n- Cherry\n");
    aStream.Seek(0);

    // When importing as markdown:
    CPPUNIT_ASSERT(aObj.ImportStream(aStream, OUString(), SotClipboardFormatId::MARKDOWN));

    // Then list items should be in a single cell:
    const EditTextObject* pEditObj = pDoc->GetEditText(ScAddress(0, 0, 0));
    CPPUNIT_ASSERT(pEditObj);
    CPPUNIT_ASSERT_EQUAL(sal_Int32(3), pEditObj->GetParagraphCount());
    CPPUNIT_ASSERT_EQUAL(u"Apple"_ustr, pEditObj->GetText(0));
    CPPUNIT_ASSERT_EQUAL(u"Banana"_ustr, pEditObj->GetText(1));
    CPPUNIT_ASSERT_EQUAL(u"Cherry"_ustr, pEditObj->GetText(2));
}

void ScCopyPasteTest::testMarkdownImportTableWithEmptyCells()
{
    // Given a markdown table with empty cells:
    createScDoc();
    ScDocument* pDoc = getScDoc();

    ScImportExport aObj(*pDoc, ScAddress(0, 0, 0));
    aObj.SetImportBroadcast(true);

    SvMemoryStream aStream;
    aStream.WriteOString(
        "| A | B | C |\n"
        "| --- | --- | --- |\n"
        "| 1 |  | 3 |\n"
        "|  | 5 |  |\n");
    aStream.Seek(0);

    // When importing as markdown:
    CPPUNIT_ASSERT(aObj.ImportStream(aStream, OUString(), SotClipboardFormatId::MARKDOWN));

    // Then headers and data should be correct, including empty cells:
    CPPUNIT_ASSERT_EQUAL(u"A"_ustr, pDoc->GetString(ScAddress(0, 0, 0)));
    CPPUNIT_ASSERT_EQUAL(u"B"_ustr, pDoc->GetString(ScAddress(1, 0, 0)));
    CPPUNIT_ASSERT_EQUAL(u"C"_ustr, pDoc->GetString(ScAddress(2, 0, 0)));
    CPPUNIT_ASSERT_EQUAL(u"1"_ustr, pDoc->GetString(ScAddress(0, 1, 0)));
    CPPUNIT_ASSERT_EQUAL(u""_ustr, pDoc->GetString(ScAddress(1, 1, 0)));
    CPPUNIT_ASSERT_EQUAL(u"3"_ustr, pDoc->GetString(ScAddress(2, 1, 0)));
    CPPUNIT_ASSERT_EQUAL(u""_ustr, pDoc->GetString(ScAddress(0, 2, 0)));
    CPPUNIT_ASSERT_EQUAL(u"5"_ustr, pDoc->GetString(ScAddress(1, 2, 0)));
    CPPUNIT_ASSERT_EQUAL(u""_ustr, pDoc->GetString(ScAddress(2, 2, 0)));
}

void ScCopyPasteTest::testMarkdownImportTableWithSpecialChars()
{
    // Given a markdown table with escaped pipes and backslashes:
    createScDoc();
    ScDocument* pDoc = getScDoc();

    ScImportExport aObj(*pDoc, ScAddress(0, 0, 0));
    aObj.SetImportBroadcast(true);

    SvMemoryStream aStream;
    aStream.WriteOString(
        "| H |\n"
        "| --- |\n"
        "| a\\|b |\n"
        "| c\\\\d |\n");
    aStream.Seek(0);

    // When importing as markdown:
    CPPUNIT_ASSERT(aObj.ImportStream(aStream, OUString(), SotClipboardFormatId::MARKDOWN));

    // Then the escaped characters should be properly unescaped:
    CPPUNIT_ASSERT_EQUAL(u"H"_ustr, pDoc->GetString(ScAddress(0, 0, 0)));
    CPPUNIT_ASSERT_EQUAL(u"a|b"_ustr, pDoc->GetString(ScAddress(0, 1, 0)));
    CPPUNIT_ASSERT_EQUAL(u"c\\d"_ustr, pDoc->GetString(ScAddress(0, 2, 0)));
}

void ScCopyPasteTest::testMarkdownImportEmptyStream()
{
    // Given an empty markdown stream:
    createScDoc();
    ScDocument* pDoc = getScDoc();

    ScImportExport aObj(*pDoc, ScAddress(0, 0, 0));
    aObj.SetImportBroadcast(true);

    SvMemoryStream aStream;
    // Don't write anything - empty stream
    aStream.Seek(0);

    // When importing an empty stream as markdown:
    // Then it should return false (no data) without crashing:
    CPPUNIT_ASSERT(!aObj.ImportStream(aStream, OUString(), SotClipboardFormatId::MARKDOWN));
}

void ScCopyPasteTest::testMarkdownExportMultiRow()
{
    // Given a 2-column, 3-row table:
    createScDoc();
    ScDocument* pDoc = getScDoc();
    ScTabViewShell* pViewShell = getViewShell();

    pDoc->SetString(ScAddress(0, 0, 0), u"Name"_ustr);
    pDoc->SetString(ScAddress(1, 0, 0), u"Age"_ustr);
    pDoc->SetString(ScAddress(0, 1, 0), u"Alice"_ustr);
    pDoc->SetString(ScAddress(1, 1, 0), u"30"_ustr);
    pDoc->SetString(ScAddress(0, 2, 0), u"Bob"_ustr);
    pDoc->SetString(ScAddress(1, 2, 0), u"25"_ustr);

    // Select A1:B3:
    ScRange aRange(0, 0, 0, 1, 2, 0);
    pViewShell->GetViewData().GetMarkData().SetMarkArea(aRange);

    ScModelObj* pModelObj = comphelper::getFromUnoTunnel<ScModelObj>(mxComponent);
    CPPUNIT_ASSERT(pModelObj);

    // When exporting as clean markdown:
    OString aResult = lcl_getMarkdownExport(pModelObj);

    // Then first data row becomes the header, remaining rows become data:
    CPPUNIT_ASSERT_EQUAL("| Name | Age |\n"
        "| --- | --- |\n"
        "| Alice | 30 |\n"
        "| Bob | 25 |\n"_ostr, aResult);

    // When exporting as annotated markdown:
    OString aAnnotated = lcl_getAnnotatedMarkdownExport(pModelObj);

    // Then column letters become headers and row numbers appear in the first column:
    CPPUNIT_ASSERT_EQUAL("| Row | A | B |\n"
        "| --- | --- | --- |\n"
        "| 1 | Name | Age |\n"
        "| 2 | Alice | 30 |\n"
        "| 3 | Bob | 25 |\n"_ostr, aAnnotated);
}

void ScCopyPasteTest::testMarkdownExportSingleRow()
{
    // Given a single row with 3 cells:
    createScDoc();
    ScDocument* pDoc = getScDoc();
    ScTabViewShell* pViewShell = getViewShell();

    pDoc->SetString(ScAddress(0, 0, 0), u"X"_ustr);
    pDoc->SetString(ScAddress(1, 0, 0), u"Y"_ustr);
    pDoc->SetString(ScAddress(2, 0, 0), u"Z"_ustr);

    // Select A1:C1:
    ScRange aRange(0, 0, 0, 2, 0, 0);
    pViewShell->GetViewData().GetMarkData().SetMarkArea(aRange);

    ScModelObj* pModelObj = comphelper::getFromUnoTunnel<ScModelObj>(mxComponent);
    CPPUNIT_ASSERT(pModelObj);

    // When exporting as markdown:
    OString aResult = lcl_getMarkdownExport(pModelObj);

    // Then the cell values become the header row:
    CPPUNIT_ASSERT_EQUAL("| X | Y | Z |\n"
        "| --- | --- | --- |\n"_ostr, aResult);
}

void ScCopyPasteTest::testMarkdownExportEscaping()
{
    // Given cells containing pipe and backslash characters:
    createScDoc();
    ScDocument* pDoc = getScDoc();
    ScTabViewShell* pViewShell = getViewShell();

    pDoc->SetString(ScAddress(0, 0, 0), u"Header"_ustr);
    pDoc->SetString(ScAddress(0, 1, 0), u"a|b"_ustr);
    pDoc->SetString(ScAddress(0, 2, 0), u"c\\d"_ustr);

    // Select A1:A3:
    ScRange aRange(0, 0, 0, 0, 2, 0);
    pViewShell->GetViewData().GetMarkData().SetMarkArea(aRange);

    ScModelObj* pModelObj = comphelper::getFromUnoTunnel<ScModelObj>(mxComponent);
    CPPUNIT_ASSERT(pModelObj);

    // When exporting as markdown:
    OString aResult = lcl_getMarkdownExport(pModelObj);

    // Then pipes and backslashes should be escaped:
    CPPUNIT_ASSERT_EQUAL("| Header |\n"
        "| --- |\n"
        "| a\\|b |\n"
        "| c\\\\d |\n"_ostr, aResult);
}

void ScCopyPasteTest::testMarkdownExportSingleCell()
{
    // Given a single cell with text:
    createScDoc();
    ScDocument* pDoc = getScDoc();

    pDoc->SetString(ScAddress(0, 0, 0), u"Hello world"_ustr);

    // Cursor is on A1 by default (no range mark):
    ScModelObj* pModelObj = comphelper::getFromUnoTunnel<ScModelObj>(mxComponent);
    CPPUNIT_ASSERT(pModelObj);

    // When exporting as markdown:
    OString aResult = lcl_getMarkdownExport(pModelObj);

    // Then output should contain the text without table markup:
    CPPUNIT_ASSERT(aResult.indexOf("Hello world") >= 0);
    CPPUNIT_ASSERT(aResult.indexOf("|") < 0);
}

void ScCopyPasteTest::testMarkdownExportMultiRangeColumns()
{
    // Given data in two non-adjacent columns (A and C), with column B
    // left in place as the "gap" column:
    createScDoc();
    ScDocument* pDoc = getScDoc();
    ScTabViewShell* pViewShell = getViewShell();

    pDoc->SetString(ScAddress(0, 0, 0), u"Name"_ustr);
    pDoc->SetString(ScAddress(0, 1, 0), u"Alice"_ustr);
    pDoc->SetString(ScAddress(0, 2, 0), u"Bob"_ustr);
    pDoc->SetString(ScAddress(2, 0, 0), u"Age"_ustr);
    pDoc->SetString(ScAddress(2, 1, 0), u"30"_ustr);
    pDoc->SetString(ScAddress(2, 2, 0), u"25"_ustr);

    // Select columns A and C non-contiguously (simulates ctrl-clicking
    // both column headers). MarkToSimple cannot merge the disjoint
    // ranges, so this stays SC_MARK_MULTI through GetSimpleArea.
    ScMarkData& rMark = pViewShell->GetViewData().GetMarkData();
    rMark.SetMultiMarkArea(ScRange(0, 0, 0, 0, pDoc->MaxRow(), 0));
    rMark.SetMultiMarkArea(ScRange(2, 0, 0, 2, pDoc->MaxRow(), 0));
    CPPUNIT_ASSERT(rMark.IsMultiMarked());

    ScModelObj* pModelObj = comphelper::getFromUnoTunnel<ScModelObj>(mxComponent);
    CPPUNIT_ASSERT(pModelObj);

    // When exporting as annotated markdown:
    OString aAnnotated = lcl_getAnnotatedMarkdownExport(pModelObj);

    // Then both selected columns' data must appear. Without the
    // multi-range fix in ScViewFunc::CopyToTransferable the export
    // collapsed to an empty string because the cursor-cell aRange was
    // routed through the single-range copy path and the single-cell
    // markdown branch ran on an empty clip cell.
    CPPUNIT_ASSERT(!aAnnotated.isEmpty());
    CPPUNIT_ASSERT(aAnnotated.indexOf("Name") >= 0);
    CPPUNIT_ASSERT(aAnnotated.indexOf("Age") >= 0);
    CPPUNIT_ASSERT(aAnnotated.indexOf("Alice") >= 0);
    CPPUNIT_ASSERT(aAnnotated.indexOf("Bob") >= 0);
    CPPUNIT_ASSERT(aAnnotated.indexOf("30") >= 0);
    CPPUNIT_ASSERT(aAnnotated.indexOf("25") >= 0);

    // And the gap column (B) must not leak into the table - it would
    // appear as a header letter "B" with empty cells underneath, which
    // confuses LLM consumers about which columns the user selected.
    CPPUNIT_ASSERT_EQUAL_MESSAGE("annotated markdown leaked gap column B", sal_Int32(-1),
                                 aAnnotated.indexOf("| B |"));
}

void ScCopyPasteTest::testMarkdownExportAnnotatedFormulas()
{
    // Given a range where the last row holds formulas:
    createScDoc();
    ScDocument* pDoc = getScDoc();
    ScTabViewShell* pViewShell = getViewShell();

    pDoc->SetValue(ScAddress(0, 0, 0), 10);
    pDoc->SetValue(ScAddress(1, 0, 0), 2);
    pDoc->SetValue(ScAddress(0, 1, 0), 20);
    pDoc->SetValue(ScAddress(1, 1, 0), 3);
    pDoc->SetString(ScAddress(0, 2, 0), u"=SUM(A1:A2)"_ustr);
    pDoc->SetString(ScAddress(1, 2, 0), u"=A3*B1"_ustr);

    // Select A1:B3:
    ScRange aRange(0, 0, 0, 1, 2, 0);
    pViewShell->GetViewData().GetMarkData().SetMarkArea(aRange);

    ScModelObj* pModelObj = comphelper::getFromUnoTunnel<ScModelObj>(mxComponent);
    CPPUNIT_ASSERT(pModelObj);

    // When exporting as annotated markdown:
    OString aAnnotated = lcl_getAnnotatedMarkdownExport(pModelObj);

    // Then the table shows the results and the formulas are listed below it:
    CPPUNIT_ASSERT_EQUAL("| Row | A | B |\n"
        "| --- | --- | --- |\n"
        "| 1 | 10 | 2 |\n"
        "| 2 | 20 | 3 |\n"
        "| 3 | 30 | 60 |\n"
        "\n"
        "Formulas:\n"
        "- A3: =SUM(A1:A2)\n"
        "- B3: =A3*B1\n"_ostr, aAnnotated);

    // And the plain markdown, which is pasted into other documents, has only the table:
    OString aPlain = lcl_getMarkdownExport(pModelObj);
    CPPUNIT_ASSERT_EQUAL(sal_Int32(-1), aPlain.indexOf("Formulas"));
}

void ScCopyPasteTest::testMarkdownExportAnnotatedFormulaOtherSheet()
{
    // Given a single cell whose formula reads a cell on another sheet:
    createScDoc();
    ScDocument* pDoc = getScDoc();
    pDoc->InsertTab(1, u"Rates"_ustr);
    pDoc->SetValue(ScAddress(0, 0, 1), 5);
    pDoc->SetString(ScAddress(0, 0, 0), u"=$Rates.A1*2"_ustr);

    // Cursor is on A1 of the first sheet by default (no range mark):
    ScModelObj* pModelObj = comphelper::getFromUnoTunnel<ScModelObj>(mxComponent);
    CPPUNIT_ASSERT(pModelObj);

    // When exporting as annotated markdown:
    OString aAnnotated = lcl_getAnnotatedMarkdownExport(pModelObj);

    // Then the result is followed by the formula, with the sheet name in the English grammar:
    CPPUNIT_ASSERT_MESSAGE(aAnnotated.getStr(), aAnnotated.startsWith("10"));
    CPPUNIT_ASSERT_MESSAGE(aAnnotated.getStr(),
                           aAnnotated.endsWith("\n\nFormulas:\n- A1: =Rates!A1*2\n"));
}

void ScCopyPasteTest::testMarkdownExportAnnotatedFormulaLimit()
{
    // Given a column of 150 formulas:
    createScDoc();
    ScDocument* pDoc = getScDoc();
    ScTabViewShell* pViewShell = getViewShell();

    for (SCROW nRow = 0; nRow < 150; ++nRow)
        pDoc->SetString(ScAddress(0, nRow, 0), u"=ROW()"_ustr);

    // Select A1:A150:
    ScRange aRange(0, 0, 0, 0, 149, 0);
    pViewShell->GetViewData().GetMarkData().SetMarkArea(aRange);

    ScModelObj* pModelObj = comphelper::getFromUnoTunnel<ScModelObj>(mxComponent);
    CPPUNIT_ASSERT(pModelObj);

    // When exporting as annotated markdown:
    OString aAnnotated = lcl_getAnnotatedMarkdownExport(pModelObj);

    // Then the first 100 formulas are listed and the rest are counted:
    CPPUNIT_ASSERT(aAnnotated.indexOf("- A100: =ROW()\n") >= 0);
    CPPUNIT_ASSERT_EQUAL(sal_Int32(-1), aAnnotated.indexOf("- A101:"));
    CPPUNIT_ASSERT(aAnnotated.endsWith("- 50 more formula cells\n"));
}

void ScCopyPasteTest::testExtractDocumentStructureProtectedFormula()
{
    // Given a protected sheet where A2 hides its formula and A3 shows it:
    createScDoc();
    ScDocument* pDoc = getScDoc();

    pDoc->SetValue(ScAddress(0, 0, 0), 10);
    pDoc->SetString(ScAddress(0, 1, 0), u"=A1*2"_ustr);
    pDoc->SetString(ScAddress(0, 2, 0), u"=A1+1"_ustr);
    pDoc->ApplyAttr(0, 1, 0, ScProtectionAttr(/*bProtect*/ true, /*bHFormula*/ true));
    ScTableProtection aProtection;
    aProtection.setProtected(true);
    pDoc->SetTabProtection(0, &aProtection);

    ScModelObj* pModelObj = comphelper::getFromUnoTunnel<ScModelObj>(mxComponent);
    CPPUNIT_ASSERT(pModelObj);

    // When reading the sheet as text:
    tools::JsonWriter aJsonWriter;
    pModelObj->getCommandValues(
        aJsonWriter,
        KitParsedCommand::parse(".uno:ExtractDocumentStructure?filter=text,range:A1:A3"_ostr));
    OString aJson = aJsonWriter.finishAndGetAsOString();

    // Then the table has every value, and only the formula that the user can see is listed:
    CPPUNIT_ASSERT_MESSAGE(aJson.getStr(), aJson.indexOf("| 2 | 20 |") >= 0);
    CPPUNIT_ASSERT_MESSAGE(aJson.getStr(), aJson.indexOf("- A3: =A1+1") >= 0);
    CPPUNIT_ASSERT_EQUAL_MESSAGE(aJson.getStr(), sal_Int32(-1), aJson.indexOf("- A2:"));
}

void ScCopyPasteTest::testExtractDocumentStructureTruncatedKeepsFormulas()
{
    // Given a sheet whose text is longer than the limit, with a formula in its first row:
    createScDoc();
    ScDocument* pDoc = getScDoc();

    OUStringBuffer aLongText;
    for (int i = 0; i < 1000; ++i)
        aLongText.append('x');
    for (SCROW nRow = 0; nRow < 100; ++nRow)
        pDoc->SetString(ScAddress(0, nRow, 0), aLongText.toString());
    pDoc->SetString(ScAddress(1, 0, 0), u"=LEN(A1)"_ustr);

    ScModelObj* pModelObj = comphelper::getFromUnoTunnel<ScModelObj>(mxComponent);
    CPPUNIT_ASSERT(pModelObj);

    // When reading the whole sheet as text:
    tools::JsonWriter aJsonWriter;
    pModelObj->getCommandValues(
        aJsonWriter, KitParsedCommand::parse(".uno:ExtractDocumentStructure?filter=text"_ostr));
    OString aJson = aJsonWriter.finishAndGetAsOString();

    // Then the table is cut, and the formula list after it is still there:
    CPPUNIT_ASSERT_MESSAGE(aJson.getStr(), aJson.indexOf("\"truncated\": true") >= 0);
    CPPUNIT_ASSERT_MESSAGE(aJson.getStr(), aJson.indexOf("- B1: =LEN(A1)") >= 0);
    CPPUNIT_ASSERT_MESSAGE(aJson.getStr(), aJson.indexOf("| 100 |") < 0);
}

void ScCopyPasteTest::testMarkdownRoundtripFormattedText()
{
    // Given a cell with formatted text:
    createScDoc();
    ScDocument* pDoc = getScDoc();

    // Import "**bold** and *italic*" as markdown into A1:
    OString aInput("**bold** and *italic*"_ostr);
    SvMemoryStream aStream;
    aStream.WriteBytes(aInput.getStr(), aInput.getLength());
    aStream.Seek(0);
    ScImportExport aImporter(*pDoc, ScAddress(0, 0, 0));
    aImporter.SetImportBroadcast(true);
    CPPUNIT_ASSERT(aImporter.ImportStream(aStream, OUString(), SotClipboardFormatId::MARKDOWN));

    // Export via single-cell EditEngine path:
    ScModelObj* pModelObj = comphelper::getFromUnoTunnel<ScModelObj>(mxComponent);
    CPPUNIT_ASSERT(pModelObj);
    OString aExported = lcl_getMarkdownExport(pModelObj);

    // The exported markdown should preserve formatting markers:
    CPPUNIT_ASSERT(aExported.indexOf("**bold**") >= 0);
    CPPUNIT_ASSERT(aExported.indexOf("*italic*") >= 0);

    // Reimport into a new document and verify character attributes:
    createScDoc();
    pDoc = getScDoc();
    SvMemoryStream aStream2;
    aStream2.WriteBytes(aExported.getStr(), aExported.getLength());
    aStream2.Seek(0);
    ScImportExport aImporter2(*pDoc, ScAddress(0, 0, 0));
    aImporter2.SetImportBroadcast(true);
    CPPUNIT_ASSERT(aImporter2.ImportStream(aStream2, OUString(), SotClipboardFormatId::MARKDOWN));

    // Check for bold attribute:
    const EditTextObject* pObj = pDoc->GetEditText(ScAddress(0, 0, 0));
    CPPUNIT_ASSERT(pObj);
    std::vector<EECharAttrib> aAttribs;
    pObj->GetCharAttribs(0, aAttribs);
    bool bFoundBold = false;
    bool bFoundItalic = false;
    for (const auto& rAttrib : aAttribs)
    {
        if (rAttrib.pAttr->Which() == EE_CHAR_WEIGHT)
        {
            const SvxWeightItem& rWeight = static_cast<const SvxWeightItem&>(*rAttrib.pAttr);
            if (rWeight.GetWeight() == WEIGHT_BOLD)
                bFoundBold = true;
        }
        if (rAttrib.pAttr->Which() == EE_CHAR_ITALIC)
        {
            const SvxPostureItem& rPosture = static_cast<const SvxPostureItem&>(*rAttrib.pAttr);
            if (rPosture.GetPosture() == ITALIC_NORMAL)
                bFoundItalic = true;
        }
    }
    CPPUNIT_ASSERT(bFoundBold);
    CPPUNIT_ASSERT(bFoundItalic);
}

void ScCopyPasteTest::testMarkdownRoundtripTable()
{
    // Given a 2-column, 2-row table:
    createScDoc();
    ScDocument* pDoc = getScDoc();
    ScTabViewShell* pViewShell = getViewShell();

    pDoc->SetString(ScAddress(0, 0, 0), u"Name"_ustr);
    pDoc->SetString(ScAddress(1, 0, 0), u"Age"_ustr);
    pDoc->SetString(ScAddress(0, 1, 0), u"Alice"_ustr);
    pDoc->SetString(ScAddress(1, 1, 0), u"30"_ustr);

    // Select A1:B2:
    ScRange aRange(0, 0, 0, 1, 1, 0);
    pViewShell->GetViewData().GetMarkData().SetMarkArea(aRange);

    ScModelObj* pModelObj = comphelper::getFromUnoTunnel<ScModelObj>(mxComponent);
    CPPUNIT_ASSERT(pModelObj);

    // Export as clean markdown:
    OString aExported = lcl_getMarkdownExport(pModelObj);

    // Reimport into a new document:
    createScDoc();
    pDoc = getScDoc();
    SvMemoryStream aStream;
    aStream.WriteBytes(aExported.getStr(), aExported.getLength());
    aStream.Seek(0);
    ScImportExport aImporter(*pDoc, ScAddress(0, 0, 0));
    aImporter.SetImportBroadcast(true);
    CPPUNIT_ASSERT(aImporter.ImportStream(aStream, OUString(), SotClipboardFormatId::MARKDOWN));

    // Verify cells match the original data:
    CPPUNIT_ASSERT_EQUAL(u"Name"_ustr, pDoc->GetString(ScAddress(0, 0, 0)));
    CPPUNIT_ASSERT_EQUAL(u"Age"_ustr, pDoc->GetString(ScAddress(1, 0, 0)));
    CPPUNIT_ASSERT_EQUAL(u"Alice"_ustr, pDoc->GetString(ScAddress(0, 1, 0)));
    CPPUNIT_ASSERT_EQUAL(u"30"_ustr, pDoc->GetString(ScAddress(1, 1, 0)));
}

void ScCopyPasteTest::testRTFFontHeight()
{
    createScDoc();
    ScDocument* pDoc = getScDoc();
    ScTabViewShell* pViewShell = getViewShell();
    pDoc->SetString(ScAddress(0, 0, 0), u"Text"_ustr);
    sal_uInt32 nHeightPt = 8;
    pDoc->ApplyAttr(0, 0, 0, SvxFontHeightItem(nHeightPt * 20, 100, ATTR_FONT_HEIGHT));

    // Select a range containing A1:
    ScRange aRange(0, 0, 0, 1, 0, 0);
    pViewShell->GetViewData().GetMarkData().SetMarkArea(aRange);

    // Obtain a transferable, similar to what happens on copy to clipboard:
    ScModelObj* pModelObj = comphelper::getFromUnoTunnel<ScModelObj>(mxComponent);
    auto xTransferable = pModelObj->getSelection();
    // Get the RTF data:
    auto aRTF
        = xTransferable->getTransferData({ u"text/rtf"_ustr, {}, cppu::UnoType<OUString>::get() });
    OUString sRTF;
    CPPUNIT_ASSERT(aRTF >>= sRTF);

    // Check that the font height was exported (in Half-point units)
    OUString sText = "\\fs" + OUString::number(nHeightPt * 2);
    CPPUNIT_ASSERT(sRTF.indexOf(sText) >= 0);
}

void ScCopyPasteTest::testHtmlImportDataUrlIncompleteBase64()
{
    createScDoc();
    ScDocument* pDoc = getScDoc();

    // The image carries a "data:" URL whose base64 payload ends with an
    // incomplete group: "AAAAA" is one full quartet plus a dangling fifth
    // character. Decoding consumes only the first four, so getData() treats
    // the payload as malformed and hands back a null pointer.
    ScImportExport aObj(*pDoc, ScAddress(0, 0, 0));
    char buf[] = "<img src=\"data:image/png;base64,AAAAA\">";
    SvMemoryStream aStream(buf, strlen(buf), StreamMode::READ);

    // Without the accompanying fix, ScHTMLLayoutParser::Image() dereferenced
    // that null pointer and the import crashed.
    CPPUNIT_ASSERT(aObj.ImportStream(aStream, OUString(), SotClipboardFormatId::HTML));
}

void ScCopyPasteTest::testLocalDocumentCopiesExternalValue() {
    // Given a local document, with a cell that reads a cell of another file:
    loadFromFile(u"fods/text-cell.fods");
    getScDoc()->SetString(
        ScAddress(0, 1, 0),
        "=INDIRECT(\"'" + createFileURL(u"fods/external-value.fods") + "'#$Sheet1.A1\")");

    // When copying the cells as SVG:
    dispatchCommand(mxComponent, u".uno:SelectAll"_ustr, {});
    ScModelObj * const model = comphelper::getFromUnoTunnel<ScModelObj>(mxComponent);
    CPPUNIT_ASSERT(model);
    Sequence<sal_Int8> svg;
    CPPUNIT_ASSERT(
        model->getSelection()->getTransferData(
            { u"image/svg+xml"_ustr, u"SVG"_ustr, cppu::UnoType<Sequence<sal_Int8>>::get() })
        >>= svg);

    // Then the copy shows the value of the other file:
    CPPUNIT_ASSERT(
        std::string_view(reinterpret_cast<char const *>(svg.getConstArray()), svg.getLength())
            .find("external")
        != std::string_view::npos);
}

void ScCopyPasteTest::testRemoteDocumentCopiesNoExternalValue() {
    // Given a document from a remote server, with a cell that reads a cell of another file:
    loadWithParams(
        createFileURL(u"fods/text-cell.fods"),
        comphelper::InitPropertySequence({ { u"RemoteDocument"_ustr, Any(true) } }));
    getScDoc()->SetString(
        ScAddress(0, 1, 0),
        "=INDIRECT(\"'" + createFileURL(u"fods/external-value.fods") + "'#$Sheet1.A1\")");

    // When copying the cells as SVG:
    dispatchCommand(mxComponent, u".uno:SelectAll"_ustr, {});
    ScModelObj * const model = comphelper::getFromUnoTunnel<ScModelObj>(mxComponent);
    CPPUNIT_ASSERT(model);
    Sequence<sal_Int8> svg;
    CPPUNIT_ASSERT(
        model->getSelection()->getTransferData(
            { u"image/svg+xml"_ustr, u"SVG"_ustr, cppu::UnoType<Sequence<sal_Int8>>::get() })
        >>= svg);

    // Then the copy does not show the value of the other file (as the copy does not read it):
    CPPUNIT_ASSERT_EQUAL(
        std::string_view::npos,
        std::string_view(reinterpret_cast<char const *>(svg.getConstArray()), svg.getLength())
            .find("external"));
}

void ScCopyPasteTest::testLocalDocumentCopiesSheetWithExternalValue() {
    // Given a local document, with a cell that reads a cell of another file:
    loadFromFile(u"fods/text-cell.fods");
    getScDoc()->SetString(
        ScAddress(0, 1, 0),
        "=INDIRECT(\"'" + createFileURL(u"fods/external-value.fods") + "'#$Sheet1.A1\")");

    // When copying the sheet to a new document:
    dispatchCommand(
        mxComponent, u".uno:Move"_ustr,
        comphelper::InitPropertySequence(
            { { u"DocName"_ustr, Any(u""_ustr) }, { u"Index"_ustr, Any(sal_uInt16(1)) },
              { u"Copy"_ustr, Any(true) } }));

    // Then the new document shows the value of the other file:
    Reference<lang::XComponent> const copy
        = frame::Desktop::create(m_xContext)->getCurrentComponent();
    CPPUNIT_ASSERT(copy != mxComponent);
    ScModelObj * const model = comphelper::getFromUnoTunnel<ScModelObj>(copy);
    CPPUNIT_ASSERT(model);
    CPPUNIT_ASSERT_EQUAL(u"external"_ustr, model->GetDocument()->GetString(ScAddress(0, 1, 0)));
    Reference<util::XCloseable>(copy, UNO_QUERY_THROW)->close(true);
}

void ScCopyPasteTest::testRemoteDocumentCopiesSheetWithoutExternalValue() {
    // Given a document from a remote server, with a cell that reads a cell of another file:
    loadWithParams(
        createFileURL(u"fods/text-cell.fods"),
        comphelper::InitPropertySequence({ { u"RemoteDocument"_ustr, Any(true) } }));
    getScDoc()->SetString(
        ScAddress(0, 1, 0),
        "=INDIRECT(\"'" + createFileURL(u"fods/external-value.fods") + "'#$Sheet1.A1\")");

    // When copying the sheet to a new document:
    dispatchCommand(
        mxComponent, u".uno:Move"_ustr,
        comphelper::InitPropertySequence(
            { { u"DocName"_ustr, Any(u""_ustr) }, { u"Index"_ustr, Any(sal_uInt16(1)) },
              { u"Copy"_ustr, Any(true) } }));

    // Then the new document does not show the value of the other file (as it does not read it):
    Reference<lang::XComponent> const copy
        = frame::Desktop::create(m_xContext)->getCurrentComponent();
    CPPUNIT_ASSERT(copy != mxComponent);
    ScModelObj * const model = comphelper::getFromUnoTunnel<ScModelObj>(copy);
    CPPUNIT_ASSERT(model);
    CPPUNIT_ASSERT(model->GetDocument()->GetString(ScAddress(0, 1, 0)) != "external");
    Reference<util::XCloseable>(copy, UNO_QUERY_THROW)->close(true);
}

ScCopyPasteTest::ScCopyPasteTest()
      : ScModelTestBase(u"/sc/qa/unit/data/"_ustr)
{
}

CPPUNIT_TEST_SUITE_REGISTRATION(ScCopyPasteTest);

CPPUNIT_PLUGIN_IMPLEMENT();

/* vim:set shiftwidth=4 softtabstop=4 expandtab: */
