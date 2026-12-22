/* -*- Mode: C++; tab-width: 4; indent-tabs-mode: nil; c-basic-offset: 4 -*- */
/*
 * This file is part of the Collabora Office project.
 *
 * This Source Code Form is subject to the terms of the Mozilla Public
 * License, v. 2.0. If a copy of the MPL was not distributed with this
 * file, You can obtain one at http://mozilla.org/MPL/2.0/.
 */

#include "helper/qahelper.hxx"
#include <com/sun/star/beans/XPropertySet.hpp>

#include <docsh.hxx>
#include <scitems.hxx>
#include <attrib.hxx>
#include <formulacell.hxx>
#include <externalrefmgr.hxx>
#include <markdata.hxx>
#include <stlpool.hxx>
#include <validat.hxx>
#include <scresid.hxx>
#include <dbdata.hxx>
#include <subtotalparam.hxx>
#include <globstr.hrc>
#include <dpobject.hxx>
#include <formula/errorcodes.hxx>

#include <comphelper/processfactory.hxx>
#include <comphelper/scopeguard.hxx>
#include <editeng/wghtitem.hxx>
#include <editeng/postitem.hxx>
#include <editeng/eeitem.hxx>
#include <editeng/editobj.hxx>
#include <editeng/flditem.hxx>
#include <editeng/justifyitem.hxx>
#include <formula/grammar.hxx>
#include <test/commontesttools.hxx>
#include <tools/fldunit.hxx>
#include <unotools/saveopt.hxx>
#include <svl/numformat.hxx>

#include <com/sun/star/awt/FontSlant.hpp>
#include <com/sun/star/awt/FontStrikeout.hpp>
#include <com/sun/star/awt/FontUnderline.hpp>
#include <com/sun/star/awt/FontWeight.hpp>
#include <com/sun/star/awt/TextAlign.hpp>
#include <com/sun/star/drawing/XControlShape.hpp>
#include <com/sun/star/drawing/XDrawPages.hpp>
#include <com/sun/star/drawing/XDrawPagesSupplier.hpp>
#include <com/sun/star/beans/XPropertySet.hpp>
#include <com/sun/star/lang/XMultiServiceFactory.hpp>
#include <com/sun/star/packages/zip/ZipFileAccess.hpp>
#include <com/sun/star/sheet/GlobalSheetSettings.hpp>
#include <com/sun/star/style/VerticalAlignment.hpp>

using namespace ::com::sun::star;
using namespace ::cpo;
using namespace ::cpo::uno;

class ScExportTest4 : public ScModelTestBase
{
public:
    ScExportTest4();
};

ScExportTest4::ScExportTest4()
    : ScModelTestBase(u"sc/qa/unit/data"_ustr)
{
}

CPPUNIT_TEST_FIXTURE(ScExportTest4, testTdf126177XLSX)
{
    createScDoc("xlsx/hyperlink_export.xlsx");
    save(TestFilter::XLSX);

    xmlDocUniquePtr pDoc = parseExport(u"xl/worksheets/sheet1.xml"_ustr);
    CPPUNIT_ASSERT(pDoc);
    assertXPath(pDoc, "/x:worksheet/x:hyperlinks/x:hyperlink", "location", u"Munka1!A5");

    xmlDocUniquePtr pXmlRels = parseExport(u"xl/worksheets/_rels/sheet1.xml.rels"_ustr);
    CPPUNIT_ASSERT(pXmlRels);
    OUString aTarget = getXPath(pXmlRels, "/rels:Relationships/rels:Relationship", "Target");
    CPPUNIT_ASSERT(aTarget.endsWith("test.xlsx"));
    assertXPath(pXmlRels, "/rels:Relationships/rels:Relationship", "TargetMode", u"External");
}

CPPUNIT_TEST_FIXTURE(ScExportTest4, testCommentTextVAlignment)
{
    // Testing comment text alignments.
    createScDoc("ods/CommentTextVAlign.ods");

    save(TestFilter::XLSX);

    xmlDocUniquePtr pVmlDrawing = parseExport(u"xl/drawings/vmlDrawing1.vml"_ustr);
    CPPUNIT_ASSERT(pVmlDrawing);

    assertXPathContent(pVmlDrawing, "/xml/v:shape/xx:ClientData/xx:TextVAlign", u"Center");
}

CPPUNIT_TEST_FIXTURE(ScExportTest4, testCommentTextHAlignment)
{
    // Testing comment text alignments.
    createScDoc("ods/CommentTextHAlign.ods");

    save(TestFilter::XLSX);

    xmlDocUniquePtr pVmlDrawing = parseExport(u"xl/drawings/vmlDrawing1.vml"_ustr);
    CPPUNIT_ASSERT(pVmlDrawing);

    assertXPathContent(pVmlDrawing, "/xml/v:shape/xx:ClientData/xx:TextHAlign", u"Center");
}

CPPUNIT_TEST_FIXTURE(ScExportTest4, testRotatedImageODS)
{
    // Error was, that the length values in shapes were not
    // written in the given unit into the file.
    cpo::uno::Reference<css::sheet::XGlobalSheetSettings> xGlobalSheetSettings
        = css::sheet::GlobalSheetSettings::create(comphelper::getProcessComponentContext());
    xGlobalSheetSettings->setMetric(static_cast<sal_Int16>(FieldUnit::MM));

    createScDoc("ods/tdf103092_RotatedImage.ods");

    save(TestFilter::ODS);
    xmlDocUniquePtr pXmlDoc = parseExport(u"content.xml"_ustr);
    CPPUNIT_ASSERT(pXmlDoc);

    const OUString sTransform = getXPath(pXmlDoc,
                                         "/office:document-content/office:body/office:spreadsheet/"
                                         "table:table/table:shapes/draw:frame",
                                         "transform");
    // Attribute transform has the structure skew (...) rotate (...) translate (x y)
    // parts are separated by blank
    OUString sTranslate(sTransform.copy(sTransform.lastIndexOf('(')));
    sTranslate = sTranslate.copy(1, sTranslate.getLength() - 2); // remove '(' and ')'
    const OUString sX(sTranslate.getToken(0, ' '));
    const OUString sY(sTranslate.getToken(1, ' '));
    CPPUNIT_ASSERT(sX.endsWith("mm"));
    CPPUNIT_ASSERT(sY.endsWith("mm"));
}

CPPUNIT_TEST_FIXTURE(ScExportTest4, testTdf120177)
{
    createScDoc("xls/tdf120177.xls");

    // Error: unexpected attribute "form:input-required"
    skipValidation();

    save(TestFilter::ODS);
    xmlDocUniquePtr pXmlDoc = parseExport(u"content.xml"_ustr);
    CPPUNIT_ASSERT(pXmlDoc);

    // Without the fix in place, this test would have failed with
    // no attribute 'value' exist
    assertXPath(pXmlDoc,
                "/office:document-content/office:body/office:spreadsheet/table:table/office:forms/"
                "form:form/form:radio[1]",
                "value", u"1");
    assertXPath(pXmlDoc,
                "/office:document-content/office:body/office:spreadsheet/table:table/office:forms/"
                "form:form/form:radio[2]",
                "value", u"2");
    const OUString sGroupName1 = getXPath(pXmlDoc,
                                          "/office:document-content/office:body/office:spreadsheet/"
                                          "table:table/office:forms/form:form/form:radio[1]",
                                          "group-name");
    const OUString sGroupName2 = getXPath(pXmlDoc,
                                          "/office:document-content/office:body/office:spreadsheet/"
                                          "table:table/office:forms/form:form/form:radio[2]",
                                          "group-name");
    CPPUNIT_ASSERT_EQUAL(sGroupName1, sGroupName2);
}

CPPUNIT_TEST_FIXTURE(ScExportTest4, testSingleValueDroppedOnXlsExport)
{
    // The @ implicit-intersection marker survives an XLS round trip
    // even though the BIFF stream has no token for it.

    createScDoc();
    ScDocument* pDoc = getScDoc();

    pDoc->SetValue(ScAddress(1, 0, 0), 10.0);
    pDoc->SetValue(ScAddress(1, 1, 0), 20.0);
    pDoc->SetValue(ScAddress(1, 2, 0), 30.0);
    pDoc->SetValue(ScAddress(1, 3, 0), 40.0);

    pDoc->SetFormula(ScAddress(0, 0, 0), u"=@TRANSPOSE(B1:B4)"_ustr,
                     formula::FormulaGrammar::GRAM_NATIVE);
    CPPUNIT_ASSERT_EQUAL(10.0, pDoc->GetValue(ScAddress(0, 0, 0)));

    saveAndReload(TestFilter::XLS);

    pDoc = getScDoc();
    ScFormulaCell* pCell = pDoc->GetFormulaCell(ScAddress(0, 0, 0));
    CPPUNIT_ASSERT(pCell);
    CPPUNIT_ASSERT_EQUAL(sal_Int32(FormulaError::NONE), sal_Int32(pCell->GetErrCode()));
    CPPUNIT_ASSERT_EQUAL(u"=@TRANSPOSE(B1:B4)"_ustr, pDoc->GetFormula(0, 0, 0));
    CPPUNIT_ASSERT_EQUAL(10.0, pDoc->GetValue(ScAddress(0, 0, 0)));
}

CPPUNIT_TEST_FIXTURE(ScExportTest4, testSingleValueOnArithmeticSurvivesXlsRoundTrip)
{
    // The @ marker survives an XLS round trip even when the array
    // intent comes from a plain arithmetic operator on a range, not
    // from a matrix function.

    createScDoc();
    ScDocument* pDoc = getScDoc();

    pDoc->SetValue(ScAddress(0, 0, 0), 1.0);
    pDoc->SetValue(ScAddress(0, 1, 0), 2.0);
    pDoc->SetValue(ScAddress(0, 2, 0), 3.0);
    pDoc->SetValue(ScAddress(0, 3, 0), 4.0);

    pDoc->SetFormula(ScAddress(1, 0, 0), u"=@A1:A4 + 10"_ustr,
                     formula::FormulaGrammar::GRAM_NATIVE);
    CPPUNIT_ASSERT_EQUAL(11.0, pDoc->GetValue(ScAddress(1, 0, 0)));

    saveAndReload(TestFilter::XLS);

    pDoc = getScDoc();
    ScFormulaCell* pCell = pDoc->GetFormulaCell(ScAddress(1, 0, 0));
    CPPUNIT_ASSERT(pCell);
    CPPUNIT_ASSERT_EQUAL(sal_Int32(FormulaError::NONE), sal_Int32(pCell->GetErrCode()));
    CPPUNIT_ASSERT_EQUAL(u"=@A1:A4+10"_ustr, pDoc->GetFormula(1, 0, 0));
    CPPUNIT_ASSERT_EQUAL(11.0, pDoc->GetValue(ScAddress(1, 0, 0)));
}

CPPUNIT_TEST_FIXTURE(ScExportTest4, testTdf85553)
{
    createScDoc("ods/tdf85553.ods");

    saveAndReload(TestFilter::XLS);

    ScDocument* pDoc = getScDoc();

    // Without the fix in place, this test would have failed with
    // - Expected: 4.5
    // - Actual  : #N/A
    CPPUNIT_ASSERT_EQUAL(u"4.5"_ustr, pDoc->GetString(ScAddress(2, 2, 0)));
}

CPPUNIT_TEST_FIXTURE(ScExportTest4, testTdf151484)
{
    std::vector<TestFilter> aFilterNames{ TestFilter::ODS, TestFilter::XLS, TestFilter::XLSX };

    for (size_t i = 0; i < aFilterNames.size(); ++i)
    {
        createScDoc("ods/tdf151484.ods");

        const OString sFailedMessage
            = OString::Concat("Failed on filter: ") + TestFilterNames.at(aFilterNames[i]).toUtf8();

        saveAndReload(aFilterNames[i]);

        ScDocument* pDoc = getScDoc();

        const ScValidationData* pData = pDoc->GetValidationEntry(1);
        CPPUNIT_ASSERT(pData);

        std::vector<ScTypedStrData> aList;
        pData->FillSelectionList(aList, ScAddress(0, 1, 0));

        // Without the fix in place, this test would have failed with
        // - Expected: 4
        // - Actual  : 1
        // - Failed on filter: MS Excel 97
        CPPUNIT_ASSERT_EQUAL_MESSAGE(sFailedMessage.getStr(), size_t(4), aList.size());
        for (size_t j = 0; j < 4; ++j)
            CPPUNIT_ASSERT_EQUAL_MESSAGE(sFailedMessage.getStr(), double(j + 1),
                                         aList[j].GetValue());
    }
}

CPPUNIT_TEST_FIXTURE(ScExportTest4, testTdf143979)
{
    createScDoc();
    {
        ScDocument* pDoc = getScDoc();
        OUString aCode = u"YYYY-MM\"\"MMM-DDNN"_ustr;
        sal_Int32 nCheckPos;
        SvNumFormatType nType;
        sal_uInt32 nFormat;
        SvNumberFormatter* pFormatter = pDoc->GetFormatTable();
        pFormatter->PutEntry(aCode, nCheckPos, nType, nFormat);
        ScPatternAttr aNewAttrs(pDoc->getCellAttributeHelper());
        aNewAttrs.ItemSetPut(SfxUInt32Item(ATTR_VALUE_FORMAT, nFormat));
        pDoc->ApplyPattern(0, 0, 0, aNewAttrs);
        pDoc->SetString(ScAddress(0, 0, 0), u"08/30/2021"_ustr);
        CPPUNIT_ASSERT_EQUAL(u"2021-08Aug-30Mon"_ustr, pDoc->GetString(ScAddress(0, 0, 0)));
    }

    saveAndReload(TestFilter::ODS);

    ScDocument* pDoc = getScDoc();
    // Without the fix in place, this test would have failed with
    // - Expected: 2021-08Aug-30Mon
    // - Actual  : 2021-A-30Mon
    CPPUNIT_ASSERT_EQUAL(u"2021-08Aug-30Mon"_ustr, pDoc->GetString(ScAddress(0, 0, 0)));
}

CPPUNIT_TEST_FIXTURE(ScExportTest4, testTdf128976)
{
    createScDoc("xls/tdf128976.xls");

    saveAndReload(TestFilter::XLS);

    ScDocument* pDoc = getScDoc();

    // Trying to save very small fractional default column width to XLS (where only integer values
    // between 0 and 255 are allowed as default) resulted in negative (-1) value after correction,
    // and was written as 65535 (invalid default width). As the result, all columns had large width
    // when reopened: 28415 (and Excel warned about invalid format).
    const sal_uInt16 nColumn0Width = pDoc->GetColWidth(SCCOL(0), SCTAB(0), false);
    CPPUNIT_ASSERT_EQUAL(static_cast<sal_uInt16>(45), nColumn0Width);
}

CPPUNIT_TEST_FIXTURE(ScExportTest4, testTdf120502)
{
    // Create an empty worksheet; resize last column on its first sheet; export to XLSX, and check
    // that the last exported column number is correct
    createScDoc();

    ScDocument* pDoc = getScDoc();
    const SCCOL nMaxCol = pDoc->MaxCol(); // 0-based

    const auto nOldWidth = pDoc->GetColWidth(nMaxCol, 0);
    pDoc->SetColWidth(nMaxCol, 0, nOldWidth + 100);

    save(TestFilter::XLSX);
    xmlDocUniquePtr pSheet1 = parseExport(u"xl/worksheets/sheet1.xml"_ustr);
    CPPUNIT_ASSERT(pSheet1);

    // This was 1025 when nMaxCol+1 was 1024
    assertXPath(pSheet1, "/x:worksheet/x:cols/x:col", "max", OUString::number(nMaxCol + 1));
}

CPPUNIT_TEST_FIXTURE(ScExportTest4, testTdf158921_exportPivotTable)
{
    createScDoc("ods/tdf158921.ods");

    // Without the fix in place, this test would have failed with
    // - Expected: 0
    // - Actual  : 1
    // - validation error in OOXML export: Errors: 1
    saveAndReload(TestFilter::XLSX);

    ScDocument* pDoc = getScDoc();

    // There should be a pivot table
    CPPUNIT_ASSERT(pDoc->HasPivotTable());

    // DP collection is not lost after export and has one entry
    ScDPCollection* pDPColl = pDoc->GetDPCollection();
    CPPUNIT_ASSERT(pDPColl);
    CPPUNIT_ASSERT_EQUAL(size_t(1), pDPColl->GetCount());
}

CPPUNIT_TEST_FIXTURE(ScExportTest4, testTdf131372)
{
    createScDoc("ods/tdf131372.ods");

    save(TestFilter::XLSX);

    xmlDocUniquePtr pSheet = parseExport(u"xl/worksheets/sheet1.xml"_ustr);
    CPPUNIT_ASSERT(pSheet);

    assertXPathContent(pSheet, "/x:worksheet/x:sheetData/x:row/x:c[1]/x:f", u"NA()");
    assertXPathContent(pSheet, "/x:worksheet/x:sheetData/x:row/x:c[2]/x:f", u"#N/A");
}
CPPUNIT_TEST_FIXTURE(ScExportTest4, testTdf81470)
{
    createScDoc("xls/tdf81470.xls");

    //without the fix in place, it would have crashed at export time
    save(TestFilter::XLSX);

    //also check revisions are exported
    xmlDocUniquePtr pHeaders = parseExport(u"xl/revisions/revisionHeaders.xml"_ustr);
    CPPUNIT_ASSERT(pHeaders);

    assertXPath(pHeaders, "/x:headers/x:header[1]", "dateTime", u"2014-07-11T13:46:00.000000000Z");
    assertXPath(pHeaders, "/x:headers/x:header[1]", "userName", u"Kohei Yoshida");
    assertXPath(pHeaders, "/x:headers/x:header[2]", "dateTime", u"2014-07-11T18:38:00.000000000Z");
    assertXPath(pHeaders, "/x:headers/x:header[2]", "userName", u"Kohei Yoshida");
    assertXPath(pHeaders, "/x:headers/x:header[3]", "dateTime", u"2014-07-11T18:43:00.000000000Z");
    assertXPath(pHeaders, "/x:headers/x:header[3]", "userName", u"Kohei Yoshida");
}

CPPUNIT_TEST_FIXTURE(ScExportTest4, testTdf162262)
{
    createScDoc("xlsx/subtotal-above.xlsx");

    save(TestFilter::XLSX);

    xmlDocUniquePtr pSheet = parseExport(u"xl/worksheets/sheet1.xml"_ustr);
    CPPUNIT_ASSERT(pSheet);

    assertXPath(pSheet, "/x:worksheet/x:sheetPr/x:outlinePr", "summaryBelow", u"0");
}

CPPUNIT_TEST_FIXTURE(ScExportTest4, testTdf162262_summarybelow)
{
    createScDoc("ods/tdf162262_summarybelow.ods");

    ScDocument* pDoc = getScDoc();
    ScDBCollection* pDBCollection = pDoc->GetDBCollection();
    CPPUNIT_ASSERT(pDBCollection);
    {
        const ScDBData* pDBData = pDBCollection->GetDBAtArea(0, 0, 0, 1, 13);
        CPPUNIT_ASSERT(pDBData);
        ScSubTotalParam aParam;
        pDBData->GetSubTotalParam(aParam);
        CPPUNIT_ASSERT(!aParam.bSummaryBelow);
    }

    saveAndReload(TestFilter::ODS);
    pDoc = getScDoc();
    pDBCollection = pDoc->GetDBCollection();
    CPPUNIT_ASSERT(pDBCollection);
    {
        const ScDBData* pDBData = pDBCollection->GetDBAtArea(0, 0, 0, 1, 13);
        CPPUNIT_ASSERT(pDBData);
        ScSubTotalParam aParam;
        pDBData->GetSubTotalParam(aParam);
        CPPUNIT_ASSERT(!aParam.bSummaryBelow);
    }
}

CPPUNIT_TEST_FIXTURE(ScExportTest4, testTdf122331)
{
    createScDoc("ods/tdf122331.ods");

    save(TestFilter::XLSX);

    xmlDocUniquePtr pSheet = parseExport(u"xl/worksheets/sheet1.xml"_ustr);
    CPPUNIT_ASSERT(pSheet);

    assertXPath(pSheet, "/x:worksheet/x:sheetPr", "filterMode", u"true");
    assertXPath(pSheet, "/x:worksheet/x:autoFilter", "ref", u"A1:B761");
    assertXPath(pSheet, "/x:worksheet/x:autoFilter/x:filterColumn", "colId", u"1");
}

CPPUNIT_TEST_FIXTURE(ScExportTest4, testTdf83779)
{
    // Roundtripping TRUE/FALSE constants (not functions) must convert them to functions
    createScDoc("xlsx/tdf83779.xlsx");

    save(TestFilter::XLSX);

    xmlDocUniquePtr pVmlDrawing = parseExport(u"xl/worksheets/sheet1.xml"_ustr);
    CPPUNIT_ASSERT(pVmlDrawing);

    assertXPathContent(pVmlDrawing, "/x:worksheet/x:sheetData/x:row[1]/x:c/x:f", u"FALSE()");
    assertXPathContent(pVmlDrawing, "/x:worksheet/x:sheetData/x:row[2]/x:c/x:f", u"TRUE()");
}

CPPUNIT_TEST_FIXTURE(ScExportTest4, testTdf121715_FirstPageHeaderFooterXLSX)
{
    // Check if first page header and footer are exported properly
    createScDoc("xlsx/tdf121715.xlsx");

    save(TestFilter::XLSX);
    xmlDocUniquePtr pDoc = parseExport(u"xl/worksheets/sheet1.xml"_ustr);
    CPPUNIT_ASSERT(pDoc);

    assertXPath(pDoc, "/x:worksheet/x:headerFooter", "differentFirst", u"true");
    assertXPathContent(pDoc, "/x:worksheet/x:headerFooter/x:firstHeader", u"&CFirst Page Header");
    assertXPathContent(pDoc, "/x:worksheet/x:headerFooter/x:firstFooter", u"&CFirst Page Footer");
}

CPPUNIT_TEST_FIXTURE(ScExportTest4, testTdf121716_ExportEvenHeaderFooterXLSX)
{
    // Header and footer on even pages should be exported properly
    // If there are separate odd/even header, but only 1 footer for all pages (this is possible only in LibreOffice)
    //  then the footer will be duplicated to have the same footer separately for even/odd pages

    createScDoc("ods/tdf121716_EvenHeaderFooter.ods");

    save(TestFilter::XLSX);
    xmlDocUniquePtr pDoc = parseExport(u"xl/worksheets/sheet1.xml"_ustr);
    CPPUNIT_ASSERT(pDoc);

    assertXPath(pDoc, "/x:worksheet/x:headerFooter", "differentOddEven", u"true");
    assertXPathContent(pDoc, "/x:worksheet/x:headerFooter/x:oddHeader",
                       u"&Lodd/right&Cpage&Rheader");
    assertXPathContent(pDoc, "/x:worksheet/x:headerFooter/x:oddFooter", u"&Lboth&C&12page&Rfooter");
    assertXPathContent(pDoc, "/x:worksheet/x:headerFooter/x:evenHeader",
                       u"&Lpage&Cheader&Reven/left");
    assertXPathContent(pDoc, "/x:worksheet/x:headerFooter/x:evenFooter",
                       u"&Lboth&C&12page&Rfooter");

    pDoc = parseExport(u"xl/worksheets/sheet2.xml"_ustr);
    CPPUNIT_ASSERT(pDoc);

    assertXPath(pDoc, "/x:worksheet/x:headerFooter", "differentOddEven", u"true");
    assertXPathContent(pDoc, "/x:worksheet/x:headerFooter/x:oddHeader", u"&Coddh");
    assertXPathContent(pDoc, "/x:worksheet/x:headerFooter/x:oddFooter", u"&Coddf");
    assertXPathContent(pDoc, "/x:worksheet/x:headerFooter/x:evenHeader", u"&Cevenh");
    assertXPathContent(pDoc, "/x:worksheet/x:headerFooter/x:evenFooter", u"&Levenf");
}

CPPUNIT_TEST_FIXTURE(ScExportTest4, testTdf134459_HeaderFooterColorXLSX)
{
    // Colors in header and footer should be exported, and imported properly
    createScDoc("xlsx/tdf134459_HeaderFooterColor.xlsx");

    save(TestFilter::XLSX);
    xmlDocUniquePtr pDoc = parseExport(u"xl/worksheets/sheet1.xml"_ustr);
    CPPUNIT_ASSERT(pDoc);

    assertXPathContent(pDoc, "/x:worksheet/x:headerFooter/x:oddHeader",
                       u"&L&Kc06040l&C&K4c3789c&Rr");
    assertXPathContent(pDoc, "/x:worksheet/x:headerFooter/x:oddFooter",
                       u"&Ll&C&K64cf5fc&R&Kcd15aar");
}

CPPUNIT_TEST_FIXTURE(ScExportTest4, testTdf134817_HeaderFooterTextWith2SectionXLSX)
{
    // Header/footer text with multiple selection should be exported, and imported properly
    createScDoc("xlsx/tdf134817_HeaderFooterTextWith2Section.xlsx");

    save(TestFilter::XLSX);
    xmlDocUniquePtr pDoc = parseExport(u"xl/worksheets/sheet1.xml"_ustr);
    CPPUNIT_ASSERT(pDoc);

    assertXPathContent(pDoc, "/x:worksheet/x:headerFooter/x:oddHeader",
                       u"&L&\"Abadi\"&11aaa&\"Bembo\"&20bbb");
    assertXPathContent(pDoc, "/x:worksheet/x:headerFooter/x:oddFooter",
                       u"&R&\"Cambria\"&14camb&\"Dante\"&18dant");
}

CPPUNIT_TEST_FIXTURE(ScExportTest4, testTdf121718_UseFirstPageNumberXLSX)
{
    // If "First page number" is not checked then useFirstPageNumb, and firstPageNumber should not be exported.
    createScDoc("ods/tdf121718_UseFirstPageNumber.ods");

    save(TestFilter::XLSX);
    xmlDocUniquePtr pDoc = parseExport(u"xl/worksheets/sheet1.xml"_ustr);
    CPPUNIT_ASSERT(pDoc);

    assertXPath(pDoc, "/x:worksheet/x:pageSetup", "useFirstPageNumber", u"true");
    assertXPath(pDoc, "/x:worksheet/x:pageSetup", "firstPageNumber", u"10");

    pDoc = parseExport(u"xl/worksheets/sheet2.xml"_ustr);
    CPPUNIT_ASSERT(pDoc);

    assertXPathNoAttribute(pDoc, "/x:worksheet/x:pageSetup", "useFirstPageNumber");
    assertXPathNoAttribute(pDoc, "/x:worksheet/x:pageSetup", "firstPageNumber");
}

CPPUNIT_TEST_FIXTURE(ScExportTest4, testHeaderFontStyleXLSX)
{
    createScDoc("xlsx/tdf134826.xlsx");

    ScDocument* pDoc = getScDoc();
    SfxStyleSheetBase* pStyleSheet
        = pDoc->GetStyleSheetPool()->Find(pDoc->GetPageStyle(0), SfxStyleFamily::Page);
    const SfxItemSet& rItemSet = pStyleSheet->GetItemSet();
    const ScPageHFItem& rHFItem = rItemSet.Get(ATTR_PAGE_HEADERRIGHT);
    const EditTextObject* pTextObj = rHFItem.GetLeftArea();

    std::vector<EECharAttrib> rLst;

    // first line is bold.
    pTextObj->GetCharAttribs(0, rLst);
    bool bHasBold = std::any_of(rLst.begin(), rLst.end(), [](const EECharAttrib& rAttrib) {
        return rAttrib.pAttr->Which() == EE_CHAR_WEIGHT
               && static_cast<const SvxWeightItem&>(*rAttrib.pAttr).GetWeight() == WEIGHT_BOLD;
    });
    CPPUNIT_ASSERT_MESSAGE("First line should be bold.", bHasBold);

    // second line is italic.
    pTextObj->GetCharAttribs(1, rLst);
    bool bHasItalic = std::any_of(rLst.begin(), rLst.end(), [](const EECharAttrib& rAttrib) {
        return rAttrib.pAttr->Which() == EE_CHAR_ITALIC
               && static_cast<const SvxPostureItem&>(*rAttrib.pAttr).GetPosture() == ITALIC_NORMAL;
    });
    CPPUNIT_ASSERT_MESSAGE("Second line should be italic.", bHasItalic);
}

CPPUNIT_TEST_FIXTURE(ScExportTest4, testTdf154445_unused_pagestyles)
{
    createScDoc("ods/tdf108188_pagestyle.ods");

    // Check if the user defined page style is present
    static constexpr OUString aTestPageStyle = u"TestPageStyle"_ustr;
    ScDocument* pDoc = getScDoc();
    CPPUNIT_ASSERT_EQUAL(aTestPageStyle, pDoc->GetPageStyle(0));

    // Change page style to default so the user defined one is not used anymore
    pDoc->SetPageStyle(0, ScResId(STR_STYLENAME_STANDARD));

    // Save and reload the document to check if the unused page styles are still present
    saveAndReload(TestFilter::ODS);
    pDoc = getScDoc();

    // Without the accompanying fix in place, the unused page styles don't exist anymore
    ScStyleSheetPool* pStylePool = pDoc->GetStyleSheetPool();
    CPPUNIT_ASSERT(pStylePool->Find(aTestPageStyle, SfxStyleFamily::Page));
}

CPPUNIT_TEST_FIXTURE(ScExportTest4, testConsolidationUseLabels)
{
    // Given a consolidation that uses the column labels, spelled the way our older files do:
    createScDoc("fods/consolidation-use-label.fods");
    const ScConsolidateParam* pParam = getScDoc()->GetConsolidateDlgData();
    CPPUNIT_ASSERT(pParam);
    CPPUNIT_ASSERT(pParam->bByCol);

    // Then it is saved with the ODF name, and in extended ODF also with the old one:
    save(TestFilter::ODS);
    xmlDocUniquePtr pContent = parseExport(u"content.xml"_ustr);
    assertXPath(pContent, "//table:consolidation", "use-labels", u"column");
    assertXPath(pContent, "//table:consolidation", "use-label", u"column");

    // But in strict ODF it is only saved with the ODF name, which is read back:
    comphelper::ScopeGuard aGuard([]() { SetODFDefaultVersion(SvtSaveOptions::ODFVER_LATEST); });
    SetODFDefaultVersion(SvtSaveOptions::ODFVER_013);
    saveAndReload(TestFilter::ODS);
    pContent = parseExport(u"content.xml"_ustr);
    assertXPath(pContent, "//table:consolidation", "use-labels", u"column");
    assertXPathNoAttribute(pContent, "//table:consolidation", "use-label");
    pParam = getScDoc()->GetConsolidateDlgData();
    CPPUNIT_ASSERT(pParam);
    CPPUNIT_ASSERT(pParam->bByCol);
}

CPPUNIT_TEST_FIXTURE(ScExportTest4, testTdf135828_Shape_Rect)
{
    if (!IsDefaultDPI())
        return;
    // tdf#135828 Check that the width and the height of rectangle of the shape is correct.
    // tdf#123613 Check the positioning, and allow massive rounding errors because of the back and
    // forth conversion between emu and hmm.
    createScDoc("xlsx/tdf135828_Shape_Rect.xlsx");

    save(TestFilter::XLSX);

    xmlDocUniquePtr pDrawing = parseExport(u"xl/drawings/drawing1.xml"_ustr);
    CPPUNIT_ASSERT(pDrawing);

    double nXPosOfTopleft
        = getXPath(pDrawing, "/xdr:wsDr/xdr:twoCellAnchor/xdr:sp/xdr:spPr/a:xfrm/a:off", "x")
              .toDouble();
    double nYPosOfTopleft
        = getXPath(pDrawing, "/xdr:wsDr/xdr:twoCellAnchor/xdr:sp/xdr:spPr/a:xfrm/a:off", "y")
              .toDouble();
    double nWidth
        = getXPath(pDrawing, "/xdr:wsDr/xdr:twoCellAnchor/xdr:sp/xdr:spPr/a:xfrm/a:ext", "cx")
              .toDouble();
    double nHeight
        = getXPath(pDrawing, "/xdr:wsDr/xdr:twoCellAnchor/xdr:sp/xdr:spPr/a:xfrm/a:ext", "cy")
              .toDouble();

    CPPUNIT_ASSERT_DOUBLES_EQUAL(854640, nXPosOfTopleft, 10000);
    CPPUNIT_ASSERT_DOUBLES_EQUAL(-570600, nYPosOfTopleft, 10000);
    CPPUNIT_ASSERT_DOUBLES_EQUAL(294840, nWidth, 10000);
    CPPUNIT_ASSERT_DOUBLES_EQUAL(1988280, nHeight, 10000);
}

CPPUNIT_TEST_FIXTURE(ScExportTest4, testTdf123139XLSX)
{
    createScDoc("xlsx/tdf123139_applyAlignment.xlsx");

    ScDocument* pDoc = getScDoc();
    const ScPatternAttr* pAttr = pDoc->GetPattern(0, 0, 0); //A1

    {
        const SvxHorJustifyItem& rJustify = pAttr->GetItem(ATTR_HOR_JUSTIFY);
        CPPUNIT_ASSERT_EQUAL(SvxCellHorJustify::Repeat, rJustify.GetValue());
    }

    pAttr = pDoc->GetPattern(0, 1, 0); //A2

    {
        const SvxHorJustifyItem& rJustify = pAttr->GetItem(ATTR_HOR_JUSTIFY);
        CPPUNIT_ASSERT_EQUAL(SvxCellHorJustify::Center, rJustify.GetValue());
    }

    {
        const ScProtectionAttr& rItem = pAttr->GetItem(ATTR_PROTECTION);
        CPPUNIT_ASSERT(rItem.GetProtection());
        CPPUNIT_ASSERT(!rItem.GetHideFormula());
    }

    pAttr = pDoc->GetPattern(2, 0, 0); //C1

    {
        const SvxHorJustifyItem& rJustify = pAttr->GetItem(ATTR_HOR_JUSTIFY);
        CPPUNIT_ASSERT_EQUAL(SvxCellHorJustify::Standard, rJustify.GetValue());
    }

    {
        const ScProtectionAttr& rItem = pAttr->GetItem(ATTR_PROTECTION);
        CPPUNIT_ASSERT(rItem.GetProtection());
        CPPUNIT_ASSERT(rItem.GetHideFormula());
    }

    pAttr = pDoc->GetPattern(2, 1, 0); //C2

    {
        const SvxHorJustifyItem& rJustify = pAttr->GetItem(ATTR_HOR_JUSTIFY);
        CPPUNIT_ASSERT_EQUAL(SvxCellHorJustify::Block, rJustify.GetValue());
    }

    {
        const ScProtectionAttr& rItem = pAttr->GetItem(ATTR_PROTECTION);
        CPPUNIT_ASSERT(!rItem.GetProtection());
        CPPUNIT_ASSERT(!rItem.GetHideFormula());
    }
}

CPPUNIT_TEST_FIXTURE(ScExportTest4, testTdf123353)
{
    createScDoc("xlsx/tdf123353.xlsx");

    save(TestFilter::XLSX);

    xmlDocUniquePtr pDoc = parseExport(u"xl/worksheets/sheet1.xml"_ustr);
    CPPUNIT_ASSERT(pDoc);

    assertXPath(pDoc, "/x:worksheet/x:autoFilter/x:filterColumn/x:filters", "blank", u"1");
}

CPPUNIT_TEST_FIXTURE(ScExportTest4, testTdf140098)
{
    createScDoc("ods/tdf140098.ods");

    save(TestFilter::XLSX);

    xmlDocUniquePtr pDoc = parseExport(u"xl/worksheets/sheet1.xml"_ustr);
    CPPUNIT_ASSERT(pDoc);

    assertXPath(pDoc, "/x:worksheet/x:autoFilter/x:filterColumn/x:filters", "blank", u"1");
}

CPPUNIT_TEST_FIXTURE(ScExportTest4, testTdf133688_precedents)
{
    // tdf#133688 Check that we do not export detective shapes.
    createScDoc("ods/tdf133688_dont_save_precedents_to_xlsx.ods");

    save(TestFilter::XLSX);
    xmlDocUniquePtr pDrawing = parseExport(u"xl/drawings/drawing1.xml"_ustr);
    CPPUNIT_ASSERT(pDrawing);

    // We do not export any shapes.
    assertXPath(pDrawing, "/xdr:wsDr/xdr:twoCellAnchor[1]", 0);
}

CPPUNIT_TEST_FIXTURE(ScExportTest4, testTdf91251_missingOverflowRoundtrip)
{
    // tdf#91251 check whether textBox overflow property (horzOverflow and vertOverflow) is
    // getting preserved after roundtrip
    createScDoc("xlsx/tdf91251_missingOverflowRoundtrip.xlsx");

    save(TestFilter::XLSX);

    xmlDocUniquePtr pDrawing = parseExport(u"xl/drawings/drawing1.xml"_ustr);
    CPPUNIT_ASSERT(pDrawing);

    assertXPath(pDrawing, "/xdr:wsDr/xdr:twoCellAnchor/xdr:sp/xdr:txBody/a:bodyPr", "horzOverflow",
                u"clip");
    assertXPath(pDrawing, "/xdr:wsDr/xdr:twoCellAnchor/xdr:sp/xdr:txBody/a:bodyPr", "horzOverflow",
                u"clip");
}

CPPUNIT_TEST_FIXTURE(ScExportTest4, testTdf137000_handle_upright)
{
    // Upright is an xml attribute of xdr:txBody/a:bodyPr. It is set when in a textbox menu we
    // choose, 'do not rotate this element'. Implementations are in tdf#106197 with followup
    // tdf#137000. tdf#149538, tdf#149551 improve the implementation to export 'upright' instead
    // of workaround 'rot'.
    createScDoc("xlsx/tdf137000_export_upright.xlsx");

    save(TestFilter::XLSX);
    xmlDocUniquePtr pDrawing = parseExport(u"xl/drawings/drawing1.xml"_ustr);
    CPPUNIT_ASSERT(pDrawing);

    assertXPath(pDrawing, "/xdr:wsDr/xdr:twoCellAnchor/xdr:sp/xdr:txBody/a:bodyPr", "upright",
                u"1");
}

CPPUNIT_TEST_FIXTURE(ScExportTest4, testTdf126305_DataValidatyErrorAlert)
{
    createScDoc("ods/tdf126305.ods");

    save(TestFilter::XLSX);
    xmlDocUniquePtr pDoc = parseExport(u"xl/worksheets/sheet1.xml"_ustr);
    CPPUNIT_ASSERT(pDoc);

    assertXPath(pDoc, "/x:worksheet/x:dataValidations/x:dataValidation[1]", "errorStyle", u"stop");
    assertXPath(pDoc, "/x:worksheet/x:dataValidations/x:dataValidation[2]", "errorStyle",
                u"warning");
    assertXPath(pDoc, "/x:worksheet/x:dataValidations/x:dataValidation[3]", "errorStyle",
                u"information");
}

CPPUNIT_TEST_FIXTURE(ScExportTest4, testDataValidationExport)
{
    createScDoc("xlsx/data_validation_test.xlsx");
    save(TestFilter::XLSX);

    xmlDocUniquePtr pSheet = parseExport(u"xl/worksheets/sheet1.xml"_ustr);
    CPPUNIT_ASSERT(pSheet);

    // Sheet1 has 4 data validation checks
    // Without this change, some data validations didn't get exported
    assertXPath(pSheet, "/x:worksheet/x:dataValidations", "count", u"4");
    CPPUNIT_ASSERT_EQUAL(
        4, countXPathNodes(pSheet, "/x:worksheet/x:dataValidations/x:dataValidation"));

    std::map<OUString, OUString> aExpected{
        { u"A1"_ustr, u"Sheet2!$A$2:$A$4"_ustr },
        { u"A2"_ustr, u"Sheet2!$B$2:$B$4"_ustr },
        { u"B1"_ustr, u"INDIRECT(Sheet2!$A$1)"_ustr },
        { u"B2"_ustr, u"INDIRECT(OFFSET(Sheet2!$A$1,0,1))"_ustr },
    };

    // Calc's export of data validity checks can differ from Excel's
    // if that changes, this test needs to be updated
    for (int i = 1; i <= 4; i++)
    {
        const OString aEntry
            = "/x:worksheet/x:dataValidations/x:dataValidation[" + OString::number(i) + "]";

        const OUString aSqref = getXPath(pSheet, aEntry, "sqref");
        const auto it = aExpected.find(aSqref);

        CPPUNIT_ASSERT_MESSAGE(OString("Unexpected or duplicated sqref: " + aSqref.toUtf8()).getStr(),
                               it != aExpected.end());

        assertXPathContent(pSheet, aEntry + "/x:formula1", it->second);

        aExpected.erase(it);
    }

    CPPUNIT_ASSERT_MESSAGE("Not every data validation was exported", aExpected.empty());
}

CPPUNIT_TEST_FIXTURE(ScExportTest4, testTdf76047_externalLink)
{
    createScDoc("xlsx/tdf76047_externalLink.xlsx");

    // load data from external links. (tdf76047_externalLinkSource.ods)
    // that file has to be in the same directory as tdf76047_externalLink.xlsx
    ScDocShell* pDocSh = getScDocShell();
    pDocSh->ReloadAllLinks();
    ScDocument* pDoc = getScDoc();

    // compare the data loaded from external links with the expected result stored in the test file
    for (int nCol = 1; nCol <= 5; nCol++)
    {
        for (int nRow = 3; nRow <= 5; nRow++)
        {
            OUString aStr1 = pDoc->GetString(ScAddress(nCol, nRow, 0));
            OUString aStr2 = pDoc->GetString(ScAddress(nCol, nRow + 5, 0));
            OUString aStr3 = pDoc->GetString(ScAddress(nCol, nRow + 11, 0));

            CPPUNIT_ASSERT_EQUAL(aStr1, aStr3);
            CPPUNIT_ASSERT_EQUAL(aStr2, aStr3);
        }
    }
}

CPPUNIT_TEST_FIXTURE(ScExportTest4, testTdf87973_externalLinkSkipUnuseds)
{
    createScDoc("ods/tdf87973_externalLinkSkipUnuseds.ods");

    // try to load data from external link: tdf132105_external.ods
    // that file has to be in the same directory as tdf87973_externalLinkSkipUnuseds.ods
    ScDocShell* pDocSh = getScDocShell();
    pDocSh->ReloadAllLinks();
    ScDocument* pDoc = getScDoc();

    // change external link to: 87973_externalSource.ods
    OUString aFormula = pDoc->GetFormula(3, 1, 0);
    auto nIdxOfFilename = aFormula.indexOf("tdf132105_external.ods");
    aFormula = aFormula.replaceAt(nIdxOfFilename, 22, u"87973_externalSource.ods");
    auto nIdxOfFile = aFormula.indexOf("file");

    // saveAndReload save the file to a temporary directory
    // the link must be changed to point to that directory
    OUString aTempFilename = utl::CreateTempURL();
    auto nIdxOfTmpFile = aTempFilename.lastIndexOf('/');
    aTempFilename = aTempFilename.copy(0, nIdxOfTmpFile + 1);

    aFormula = aFormula.replaceAt(nIdxOfFile, nIdxOfFilename - nIdxOfFile, aTempFilename);
    pDoc->SetFormula(ScAddress(3, 1, 0), aFormula, formula::FormulaGrammar::GRAM_NATIVE_UI);

    // tdf#138832: test the same thing with singleref link
    aFormula = pDoc->GetFormula(3, 2, 0);
    nIdxOfFilename = aFormula.indexOf("tdf132105_external.ods");
    aFormula = aFormula.replaceAt(nIdxOfFilename, 22, u"87973_externalSource.ods");
    nIdxOfFile = aFormula.indexOf("file");

    aFormula = aFormula.replaceAt(nIdxOfFile, nIdxOfFilename - nIdxOfFile, aTempFilename);
    pDoc->SetFormula(ScAddress(3, 2, 0), aFormula, formula::FormulaGrammar::GRAM_NATIVE_UI);

    // save and load back
    saveAndReload(TestFilter::XLSX);

    // check if the new filename is present in the link (and not replaced by '[2]')
    pDoc = getScDoc();
    OUString aFormula2 = pDoc->GetFormula(3, 1, 0);
    CPPUNIT_ASSERT(aFormula2.indexOf("tdf132105_external.ods") < 0);
    CPPUNIT_ASSERT(aFormula2.indexOf("87973_externalSource.ods") >= 0);
    aFormula2 = pDoc->GetFormula(3, 2, 0);
    CPPUNIT_ASSERT(aFormula2.indexOf("tdf132105_external.ods") < 0);
    CPPUNIT_ASSERT(aFormula2.indexOf("87973_externalSource.ods") >= 0);
}

CPPUNIT_TEST_FIXTURE(ScExportTest4, testCool14390_ChartExternalRef)
{
    createScDoc("xlsx/cool14390_chart_external_ref.xlsx");
    save(TestFilter::XLSX);

    // The only reference to rows 38-43 of the external workbook's sheet is
    // the chart's own series formula, not a cell formula. Without the fix,
    // ProcessExternalRangeRef never caches those cells for export, and the
    // exported file's external link keeps them out of its cache.
    xmlDocUniquePtr pExtLink = parseExport(u"xl/externalLinks/externalLink1.xml"_ustr);
    CPPUNIT_ASSERT(pExtLink);
    assertXPath(pExtLink, "/x:externalLink/x:externalBook/x:sheetDataSet/x:sheetData[@sheetId='2']/x:row", 6);
}

CPPUNIT_TEST_FIXTURE(ScExportTest4, testCool14390_ChartExternalRefPath)
{
    createScDoc("xlsx/cool14390_chart_external_ref.xlsx");
    save(TestFilter::XLSX);

    // The linked workbook is named from the root of the drive, which Excel resolves itself.
    // Our URL for it would lose the drive, so the saved link keeps the form it was read in.
    xmlDocUniquePtr pExtRel
        = parseExport(u"xl/externalLinks/_rels/externalLink1.xml.rels"_ustr);
    CPPUNIT_ASSERT(pExtRel);
    OUString aTarget = getXPath(pExtRel, "/rels:Relationships/rels:Relationship", "Target");
    CPPUNIT_ASSERT_MESSAGE(OUStringToOString(aTarget, RTL_TEXTENCODING_UTF8).getStr(),
                           aTarget.startsWith(u"\\Users\\QYW00200\\Desktop\\"));
}

CPPUNIT_TEST_FIXTURE(ScExportTest4, testExternalLinkKeepsTarget)
{
    createScDoc("xlsx/external-link-targets.xlsx");
    save(TestFilter::XLSX);

    // Another drive and a server come back as Excel wrote them.
    xmlDocUniquePtr pRels = parseExport(u"xl/externalLinks/_rels/externalLink1.xml.rels"_ustr);
    assertXPath(pRels, "/rels:Relationships/rels:Relationship", "Target",
                u"file:///G:\\Finances\\source.xlsx");
    pRels = parseExport(u"xl/externalLinks/_rels/externalLink2.xml.rels"_ustr);
    assertXPath(pRels, "/rels:Relationships/rels:Relationship", "Target",
                u"file:///\\\\srv\\partage\\source.xlsx");

    // So does a path from the root of the drive.
    pRels = parseExport(u"xl/externalLinks/_rels/externalLink4.xml.rels"_ustr);
    assertXPath(pRels, "/rels:Relationships/rels:Relationship", "Target",
                u"/Finances/Budget/source.xlsx");

    // Saved elsewhere, a relative Target is worked out again from where the file is saved.
    pRels = parseExport(u"xl/externalLinks/_rels/externalLink3.xml.rels"_ustr);
    OUString aTarget = getXPath(pRels, "/rels:Relationships/rels:Relationship", "Target");
    CPPUNIT_ASSERT_MESSAGE(aTarget.toUtf8().getStr(),
                           aTarget.endsWith("/xlsx/services/source.xlsx"));
}

CPPUNIT_TEST_FIXTURE(ScExportTest4, testExternalLinkChangedSourceDropsTarget)
{
    createScDoc("xlsx/external-link-targets.xlsx");
    getScDoc()->GetExternalRefManager()->switchSrcFile(
        0, createFileURL(u"xlsx/elsewhere/source.xlsx"), u"Calc Office Open XML"_ustr);
    save(TestFilter::XLSX);

    // The link names another workbook now, which the Target read from the file is not.
    xmlDocUniquePtr pRels = parseExport(u"xl/externalLinks/_rels/externalLink1.xml.rels"_ustr);
    OUString aTarget = getXPath(pRels, "/rels:Relationships/rels:Relationship", "Target");
    CPPUNIT_ASSERT_MESSAGE(aTarget.toUtf8().getStr(), aTarget.endsWith("/xlsx/elsewhere/source.xlsx"));
}

CPPUNIT_TEST_FIXTURE(ScExportTest4, testCool16489_XLSExternalLinkFromDriveRoot)
{
    // The XLS file links to \Test One\test_one_source.xls, a path from the drive root
    createScDoc("xls/external-link-drive-root.xls");
    save(TestFilter::XLSX);

    xmlDocUniquePtr pRels = parseExport(u"xl/externalLinks/_rels/externalLink1.xml.rels"_ustr);
    // For now the location is exported with slashes, if that changes, this test needs
    // to be adapted
    assertXPath(pRels, "/rels:Relationships/rels:Relationship", "Target",
                u"/Test%20One/test_one_source.xls");
}

CPPUNIT_TEST_FIXTURE(ScExportTest4, testTdf51022_lostPrintRange)
{
    createScDoc("ods/tdf87973_externalLinkSkipUnuseds.ods");

    ScDocShell* pDocSh = getScDocShell();
    pDocSh->ReloadAllLinks();
    ScDocument* pDoc = getScDoc();

    //Add print ranges
    ScRange aRange1(1, 2, 0, 3, 4, 0);
    ScRange aRange2(1, 6, 0, 3, 7, 0);
    pDoc->AddPrintRange(0, aRange1);
    pDoc->AddPrintRange(0, aRange2);

    // save and load back
    saveAndReload(TestFilter::ODS);

    // check if the same print ranges are present
    pDoc = getScDoc();
    CPPUNIT_ASSERT_EQUAL(static_cast<sal_uInt16>(2), pDoc->GetPrintRangeCount(0));
    CPPUNIT_ASSERT_EQUAL(aRange1, *pDoc->GetPrintRange(0, 0));
    CPPUNIT_ASSERT_EQUAL(aRange2, *pDoc->GetPrintRange(0, 1));
}

CPPUNIT_TEST_FIXTURE(ScExportTest4, testTdf148170_ExceedXlsPrintRange)
{
    createScDoc();

    // Create print range that exceeds the xls limitations
    const auto aScSheeLimits = ScSheetLimits::CreateDefault();
    ScRange aCalcPrintRange(0, 0, 0, aScSheeLimits.MaxCol(), aScSheeLimits.MaxRow(), 0);
    ScDocument* pDoc = getScDoc();
    pDoc->AddPrintRange(0, aCalcPrintRange);

    saveAndReload(TestFilter::XLS);

    // Check if print range was shrunk to xls limitations
    pDoc = getScDoc();
    CPPUNIT_ASSERT_EQUAL(static_cast<sal_uInt16>(1), pDoc->GetPrintRangeCount(0));
    // Check sc/source/filter/inc/xlconst.hxx for xls limitations
    ScRange aXlsPrintRange(0, 0, 0, 16383, 65535, 0);
    CPPUNIT_ASSERT_EQUAL(aXlsPrintRange, *pDoc->GetPrintRange(0, 0));
}

CPPUNIT_TEST_FIXTURE(ScExportTest4, testTdf138741_externalLinkSkipUnusedsCrash)
{
    createScDoc("xlsx/tdf138741_externalLinkSkipUnusedsCrash.xlsx");

    //without the fix in place, it would have crashed at export time
    save(TestFilter::XLSX);
}

CPPUNIT_TEST_FIXTURE(ScExportTest4, testTdf138824_linkToParentDirectory)
{
    createScDoc("ods/childDir/tdf138824_linkToParentDirectory.ods");

    ScDocument* pDoc = getScDoc();

    // saveAndReload save the file to a temporary directory
    // the link must be changed to point to that parent directory
    OUString aTempFilename = utl::CreateTempURL();
    auto nIdxOfTmpFile = aTempFilename.lastIndexOf('/');
    nIdxOfTmpFile = aTempFilename.lastIndexOf('/', nIdxOfTmpFile);
    aTempFilename = aTempFilename.copy(0, nIdxOfTmpFile + 1);

    // change external link to tmp directory
    OUString aFormula = pDoc->GetFormula(3, 1, 0);
    auto nIdxOfFilename = aFormula.indexOf("tdf138824_externalSource.ods");
    auto nIdxOfFile = aFormula.indexOf("file");

    aFormula = aFormula.replaceAt(nIdxOfFile, nIdxOfFilename - nIdxOfFile, aTempFilename);
    pDoc->SetFormula(ScAddress(3, 1, 0), aFormula, formula::FormulaGrammar::GRAM_NATIVE_UI);

    save(TestFilter::XLSX);
    xmlDocUniquePtr pDocXml = parseExport(u"xl/externalLinks/_rels/externalLink1.xml.rels"_ustr);
    CPPUNIT_ASSERT(pDocXml);

    // test also the Linux specific bug tdf#121472
    assertXPath(pDocXml, "/rels:Relationships/rels:Relationship", "Target",
                u"../tdf138824_externalSource.ods");
}

CPPUNIT_TEST_FIXTURE(ScExportTest4, testTdf129969)
{
    createScDoc("ods/external_hyperlink.ods");

    saveAndReload(TestFilter::XLSX);
    ScDocument* pDoc = getScDoc();
    ScAddress aPos(0, 0, 0);
    const EditTextObject* pEditText = pDoc->GetEditText(aPos);
    const SvxFieldData* pData = pEditText->GetFieldData(0, 0, text::textfield::Type::URL);
    const SvxURLField* pURLData = static_cast<const SvxURLField*>(pData);
    CPPUNIT_ASSERT(pURLData->GetURL().endsWith("/%23folder/test.ods#Sheet2.B10"));
}

CPPUNIT_TEST_FIXTURE(ScExportTest4, testTdf147088)
{
    createScDoc("fods/tdf147088.fods");

    saveAndReload(TestFilter::XLSX);

    ScDocument* pDoc = getScDoc();

    // Without the fix in place, this test would have failed with
    // - Expected: _xffff_
    // - Actual  :
    CPPUNIT_ASSERT_EQUAL(u"_xffff_"_ustr, pDoc->GetString(0, 0, 0));
}

CPPUNIT_TEST_FIXTURE(ScExportTest4, testTdf84874)
{
    createScDoc("ods/tdf84874.ods");

    saveAndReload(TestFilter::XLSX);

    ScDocument* pDoc = getScDoc();

    const ScValidationData* pData = pDoc->GetValidationEntry(1);
    OUString aTitle, aText;
    pData->GetInput(aTitle, aText);
    sal_uInt32 nPromptTitleLen = aTitle.getLength();
    sal_uInt32 nPromptTextLen = aText.getLength();

    CPPUNIT_ASSERT_EQUAL(static_cast<sal_uInt32>(255), nPromptTitleLen);
    CPPUNIT_ASSERT_EQUAL(static_cast<sal_uInt32>(255), nPromptTextLen);

    ScValidErrorStyle eErrStyle = SC_VALERR_STOP;
    pData->GetErrMsg(aTitle, aText, eErrStyle);
    sal_uInt32 nErrorTitleLen = aTitle.getLength();
    sal_uInt32 nErrorTextLen = aText.getLength();

    CPPUNIT_ASSERT_EQUAL(static_cast<sal_uInt32>(255), nErrorTitleLen);
    CPPUNIT_ASSERT_EQUAL(static_cast<sal_uInt32>(255), nErrorTextLen);
}

CPPUNIT_TEST_FIXTURE(ScExportTest4, testTdf136721_paper_size)
{
    createScDoc("xlsx/tdf136721_letter_sized_paper.xlsx");

    save(TestFilter::XLSX);
    xmlDocUniquePtr pDoc = parseExport(u"xl/worksheets/sheet1.xml"_ustr);
    CPPUNIT_ASSERT(pDoc);

    assertXPath(pDoc, "/x:worksheet/x:pageSetup", "paperSize", u"70");
}

CPPUNIT_TEST_FIXTURE(ScExportTest4, testTdf139258_rotated_image)
{
    // Check that the topleft position of the image is correct.
    createScDoc("ods/tdf139258_rotated_image.ods");

    save(TestFilter::XLSX);

    xmlDocUniquePtr pDrawing = parseExport(u"xl/drawings/drawing1.xml"_ustr);
    CPPUNIT_ASSERT(pDrawing);

    assertXPathContent(pDrawing, "/xdr:wsDr/xdr:twoCellAnchor/xdr:from/xdr:col", u"1");
    assertXPathContent(pDrawing, "/xdr:wsDr/xdr:twoCellAnchor/xdr:from/xdr:row", u"12");
    assertXPathContent(pDrawing, "/xdr:wsDr/xdr:twoCellAnchor/xdr:to/xdr:col", u"6");
    assertXPathContent(pDrawing, "/xdr:wsDr/xdr:twoCellAnchor/xdr:to/xdr:row", u"25");
}

CPPUNIT_TEST_FIXTURE(ScExportTest4, testtdf169496_hidden_graphic)
{
    createScDoc("xlsx/tdf169496_hidden_graphic.xlsx");

    save(TestFilter::XLSX);

    xmlDocUniquePtr pDrawing = parseExport(u"xl/drawings/drawing1.xml"_ustr);
    CPPUNIT_ASSERT(pDrawing);

    // Graphic 4 is hidden and Graphic 3 is visible, but their order might change in the XML
    // Without the fix the hidden attribute wasn't exported
    OUString sName1 = getXPath(
        pDrawing, "/xdr:wsDr/xdr:twoCellAnchor[1]/xdr:pic/xdr:nvPicPr/xdr:cNvPr", "name");
    OUString sName2 = getXPath(
        pDrawing, "/xdr:wsDr/xdr:twoCellAnchor[2]/xdr:pic/xdr:nvPicPr/xdr:cNvPr", "name");
    if (sName1 == "Graphic 4" && sName2 == "Graphic 3")
    {
        OUString aHidden = getXPath(
            pDrawing, "/xdr:wsDr/xdr:twoCellAnchor[1]/xdr:pic/xdr:nvPicPr/xdr:cNvPr", "hidden");
        bool bHidden = aHidden == u"true"_ustr || aHidden == u"1";
        CPPUNIT_ASSERT_EQUAL_MESSAGE("Graphic 3 is supposed to be hidden", true, bHidden);

        assertXPathNoAttribute(
            pDrawing, "/xdr:wsDr/xdr:twoCellAnchor[2]/xdr:pic/xdr:nvPicPr/xdr:cNvPr", "hidden");
    }
    else if (sName1 == "Graphic 3" && sName2 == "Graphic 4")
    {
        assertXPathNoAttribute(
            pDrawing, "/xdr:wsDr/xdr:twoCellAnchor[1]/xdr:pic/xdr:nvPicPr/xdr:cNvPr", "hidden");

        OUString aHidden = getXPath(
            pDrawing, "/xdr:wsDr/xdr:twoCellAnchor[2]/xdr:pic/xdr:nvPicPr/xdr:cNvPr", "hidden");
        bool bHidden = aHidden == u"true"_ustr || aHidden == u"1";
        CPPUNIT_ASSERT_EQUAL_MESSAGE("Graphic 4 is supposed to be hidden", true, bHidden);
    }
    else
        CPPUNIT_FAIL("Names of graphics is incorrect");
}

CPPUNIT_TEST_FIXTURE(ScExportTest4, testTdf144642_RowHeightRounding)
{
    // MS Excel round down row heights to 0.75pt
    // MS Excel can save a row height of 28.35pt, but will display it as a row height of 27.75pt.
    // Calc simulates this roundings but only if the xlsx file was saved in MS Excel.

    createScDoc("xlsx/tdf144642_RowHeight_10mm_SavedByCalc.xlsx");
    ScDocument* pDoc = getScDoc();
    // 10mm == 567 twips == 28.35pt
    CPPUNIT_ASSERT_EQUAL(sal_uInt16(567), pDoc->GetRowHeight(0, 0));
    CPPUNIT_ASSERT_EQUAL(tools::Long(567 * 26), pDoc->GetRowHeight(0, 25, 0, true));

    createScDoc("xlsx/tdf144642_RowHeight_28.35pt_SavedByExcel.xlsx");
    pDoc = getScDoc();
    // 555twips == 27.75pt == 9.79mm
    CPPUNIT_ASSERT_EQUAL(sal_uInt16(555), pDoc->GetRowHeight(0, 0));
    CPPUNIT_ASSERT_EQUAL(tools::Long(555 * 26), pDoc->GetRowHeight(0, 25, 0, true));
}

CPPUNIT_TEST_FIXTURE(ScExportTest4, testTdf145129_DefaultRowHeightRounding)
{
    // MS Excel round down row heights to 0.75pt
    // Same as Tdf144642 but with default row height.

    createScDoc("xlsx/tdf145129_DefaultRowHeight_28.35pt_SavedByExcel.xlsx");
    ScDocument* pDoc = getScDoc();
    // 555twips == 27.75pt == 9.79mm
    CPPUNIT_ASSERT_EQUAL(sal_uInt16(555), pDoc->GetRowHeight(0, 0));
    CPPUNIT_ASSERT_EQUAL(tools::Long(555 * 52), pDoc->GetRowHeight(0, 51, 0, true));
}

CPPUNIT_TEST_FIXTURE(ScExportTest4, testTdf151755_stylesLostOnXLSXExport)
{
    // Check if empty cells with custom style are exported, even if
    // there is other empty cells with default style, left of it.
    createScDoc("xlsx/tdf151755_stylesLostOnXLSXExport.xlsx");

    // Resave the xlsx file without any modification.
    save(TestFilter::XLSX);
    xmlDocUniquePtr pSheet = parseExport(u"xl/worksheets/sheet1.xml"_ustr);
    CPPUNIT_ASSERT(pSheet);

    // Check if all the 3 empty cells with styles are saved, and have the same style id.
    assertXPath(pSheet, "/x:worksheet/x:sheetData/x:row[4]/x:c", 4);
    OUString aCellStyleId = getXPath(pSheet, "/x:worksheet/x:sheetData/x:row[4]/x:c[2]", "s");
    assertXPath(pSheet, "/x:worksheet/x:sheetData/x:row[4]/x:c[2]", "s", aCellStyleId);
    assertXPath(pSheet, "/x:worksheet/x:sheetData/x:row[4]/x:c[3]", "s", aCellStyleId);
    assertXPath(pSheet, "/x:worksheet/x:sheetData/x:row[4]/x:c[4]", "s", aCellStyleId);
}

CPPUNIT_TEST_FIXTURE(ScExportTest4, testTdf152581_bordercolorNotExportedToXLSX)
{
    createScDoc("xlsx/tdf152581_bordercolorNotExportedToXLSX.xlsx");

    // Resave the xlsx file without any modification.
    save(TestFilter::XLSX);
    xmlDocUniquePtr pStyles = parseExport(u"xl/styles.xml"_ustr);
    CPPUNIT_ASSERT(pStyles);

    // Check if conditional format border color is exported
    assertXPath(pStyles, "/x:styleSheet/x:dxfs/x:dxf/x:border/x:left/x:color", "theme", u"5");
}

CPPUNIT_TEST_FIXTURE(ScExportTest4, testTdf140431)
{
    createScDoc("xlsx/129969-min.xlsx");

    saveAndReload(TestFilter::XLSX);
    ScDocument* pDoc = getScDoc();
    ScAddress aPos(0, 2, 0);
    const EditTextObject* pEditText = pDoc->GetEditText(aPos);
    const SvxFieldData* pData = pEditText->GetFieldData(0, 0, text::textfield::Type::URL);
    const SvxURLField* pURLData = static_cast<const SvxURLField*>(pData);
    CPPUNIT_ASSERT(pURLData->GetURL().startsWith("file://ndhlis"));
}

CPPUNIT_TEST_FIXTURE(ScExportTest4, testCheckboxFormControlXlsxExport)
{
    if (!IsDefaultDPI())
        return;
    // Given a document that has a checkbox form control:
    createScDoc("xlsx/checkbox-form-control.xlsx");

    // When exporting to XLSX:
    saveAndReload(TestFilter::XLSX);

    // Then make sure its VML markup is written and it has a correct position + size:
    xmlDocUniquePtr pDoc = parseExport(u"xl/drawings/vmlDrawing1.vml"_ustr);
    // Without the fix in place, this test would have failed as there was no such stream.
    CPPUNIT_ASSERT(pDoc);
    assertXPathContent(pDoc, "/xml/v:shape/xx:ClientData/xx:Anchor", u"1, 22, 3, 3, 3, 30, 6, 1");

    // Without the fix, the label's font was written as a bare <font> element
    assertXPath(pDoc, "/xml/v:shape/v:textbox/div/font", "face", u"Segoe UI");
    assertXPath(pDoc, "/xml/v:shape/v:textbox/div/font", "size", u"160");

    // Without the fix, the attribute was missing, so the label started a tenth of an inch from
    // the shape edge and a gap showed between the check box glyph and the label
    assertXPath(pDoc, "/xml/v:shape", "insetmode", u"auto");

    // Excel builds its model from the DrawingML, so the font has to reach it as well
    xmlDocUniquePtr pDrawing = parseExport(u"xl/drawings/drawing1.xml"_ustr);
    CPPUNIT_ASSERT(pDrawing);
    assertXPath(pDrawing,
                "/xdr:wsDr/mc:AlternateContent/mc:Choice/xdr:twoCellAnchor/xdr:sp/xdr:txBody/a:p/"
                "a:r/a:rPr",
                "sz", u"800");
    assertXPath(pDrawing,
                "/xdr:wsDr/mc:AlternateContent/mc:Choice/xdr:twoCellAnchor/xdr:sp/xdr:txBody/a:p/"
                "a:r/a:rPr/a:latin",
                "typeface", u"Segoe UI");

    // reloaded document: make sure it still has a flat (non-3d) look
    uno::Reference<drawing::XDrawPagesSupplier> xDrawPagesSupplier(mxComponent, UNO_QUERY_THROW);
    uno::Reference<drawing::XDrawPage> xIA_DrawPage(
        xDrawPagesSupplier->getDrawPages()->getDrawPageByIndex(0), UNO_SET_THROW);
    uno::Reference<drawing::XControlShape> xControlShape(xIA_DrawPage->getShapeByIndex(0),
                                                         UNO_QUERY_THROW);
    uno::Reference<beans::XPropertySet> xPropertySet(xControlShape->getControl(), uno::UNO_QUERY);

    OUString sLabel;
    xPropertySet->getPropertyValue(u"Label"_ustr) >>= sLabel;
    CPPUNIT_ASSERT_EQUAL(u"Check Box 1"_ustr, sLabel);

    sal_Int16 nStyle;
    xPropertySet->getPropertyValue(u"VisualEffect"_ustr) >>= nStyle;
    // without the fix, this was 1 (3d)
    CPPUNIT_ASSERT_EQUAL(sal_Int16(2), nStyle); // flat

    Color aColor(COL_TRANSPARENT);
    xPropertySet->getPropertyValue(u"BackgroundColor"_ustr) >>= aColor;
    // without the fix, this was COL_WHITE
    CPPUNIT_ASSERT_EQUAL(COL_TRANSPARENT, aColor);

    OUString sFontName;
    xPropertySet->getPropertyValue(u"FontName"_ustr) >>= sFontName;
    // without the fix, this was the control's default font
    CPPUNIT_ASSERT_EQUAL(u"Segoe UI"_ustr, sFontName);

    float fFontHeight = 0;
    xPropertySet->getPropertyValue(u"FontHeight"_ustr) >>= fFontHeight;
    // without the fix, this was 10 - so adjacent labels overlapped
    CPPUNIT_ASSERT_EQUAL(8.0f, fFontHeight);
}

CPPUNIT_TEST_FIXTURE(ScExportTest4, testCheckboxFormControlFontXlsxExport)
{
    // Given two checkbox form controls, the first with a bold, italic, doubly underlined and
    // struck out label, the second with a singly underlined one:
    createScDoc("xlsx/checkbox-form-control-font.xlsx");

    // When exporting to XLSX:
    saveAndReload(TestFilter::XLSX);

    // Then make sure the effects are written into the label's VML markup. Without the fix, the
    // <font> element carried neither the effects nor the font name, size and colour.
    xmlDocUniquePtr pDoc = parseExport(u"xl/drawings/vmlDrawing1.vml"_ustr);
    CPPUNIT_ASSERT(pDoc);
    assertXPath(pDoc, "/xml/v:shape[1]/v:textbox/div/font", "face", u"DejaVu Sans");
    assertXPath(pDoc, "/xml/v:shape[1]/v:textbox/div/font", "size", u"160");
    assertXPath(pDoc, "/xml/v:shape[1]/v:textbox/div/font", "color", u"#c9211e");
    // which record the class names depends on the fonts the document holds
    OUString aFontId;
    CPPUNIT_ASSERT(getXPath(pDoc, "/xml/v:shape[1]/v:textbox/div/font/b/i/u", "class")
                       .startsWith(u"font", &aFontId));
    xmlDocUniquePtr pStyles = parseExport(u"xl/styles.xml"_ustr);
    CPPUNIT_ASSERT(pStyles);
    const OString aRecord
        = "/x:styleSheet/x:fonts/x:font[" + OString::number(aFontId.toInt32() + 1) + "]";
    assertXPath(pStyles, aRecord + "/x:u", "val", u"double");
    assertXPath(pStyles, aRecord + "/x:name", "val", u"DejaVu Sans");
    assertXPath(pStyles, aRecord + "/x:sz", "val", u"8");
    assertXPathContent(pDoc, "/xml/v:shape[1]/v:textbox/div/font/b/i/u/s", u"All effects");
    assertXPathContent(pDoc, "/xml/v:shape[2]/v:textbox/div/font/u", u"Underlined");
    assertXPathNoAttribute(pDoc, "/xml/v:shape[2]/v:textbox/div/font/u", "class");

    // Excel builds its model from the DrawingML, so the effects have to reach it as well
    xmlDocUniquePtr pDrawing = parseExport(u"xl/drawings/drawing1.xml"_ustr);
    CPPUNIT_ASSERT(pDrawing);
    assertXPath(pDrawing,
                "/xdr:wsDr/mc:AlternateContent[1]/mc:Choice/xdr:twoCellAnchor/xdr:sp/xdr:txBody/"
                "a:p/a:r/a:rPr",
                "b", u"1");
    assertXPath(pDrawing,
                "/xdr:wsDr/mc:AlternateContent[1]/mc:Choice/xdr:twoCellAnchor/xdr:sp/xdr:txBody/"
                "a:p/a:r/a:rPr",
                "i", u"1");
    assertXPath(pDrawing,
                "/xdr:wsDr/mc:AlternateContent[1]/mc:Choice/xdr:twoCellAnchor/xdr:sp/xdr:txBody/"
                "a:p/a:r/a:rPr",
                "u", u"dbl");
    assertXPath(pDrawing,
                "/xdr:wsDr/mc:AlternateContent[1]/mc:Choice/xdr:twoCellAnchor/xdr:sp/xdr:txBody/"
                "a:p/a:r/a:rPr",
                "strike", u"sngStrike");
    assertXPath(pDrawing,
                "/xdr:wsDr/mc:AlternateContent[1]/mc:Choice/xdr:twoCellAnchor/xdr:sp/xdr:txBody/"
                "a:p/a:r/a:rPr/a:solidFill/a:srgbClr",
                "val", u"C9211E");
    assertXPath(pDrawing,
                "/xdr:wsDr/mc:AlternateContent[2]/mc:Choice/xdr:twoCellAnchor/xdr:sp/xdr:txBody/"
                "a:p/a:r/a:rPr",
                "u", u"sng");

    // reloaded document: the controls still carry the effects
    auto xDrawPagesSupplier = mxComponent.queryThrow<drawing::XDrawPagesSupplier>();
    auto xIA_DrawPage = xDrawPagesSupplier->getDrawPages()->getDrawPageByIndex(0);
    auto xControlShape = xIA_DrawPage->getShapeByIndex(0).queryThrow<drawing::XControlShape>();
    auto xPropertySet = xControlShape->getControl().queryThrow<beans::XPropertySet>();

    float fFontWeight = 0;
    xPropertySet->getPropertyValue(u"FontWeight"_ustr) >>= fFontWeight;
    CPPUNIT_ASSERT_EQUAL(awt::FontWeight::BOLD, fFontWeight);

    // the control model exposes the slant as a short, not as an awt::FontSlant
    sal_Int16 nFontSlant = 0;
    xPropertySet->getPropertyValue(u"FontSlant"_ustr) >>= nFontSlant;
    CPPUNIT_ASSERT_EQUAL(sal_Int16(awt::FontSlant_ITALIC), nFontSlant);

    sal_Int16 nFontUnderline = 0;
    xPropertySet->getPropertyValue(u"FontUnderline"_ustr) >>= nFontUnderline;
    CPPUNIT_ASSERT_EQUAL(sal_Int16(awt::FontUnderline::DOUBLE), nFontUnderline);

    sal_Int16 nFontStrikeout = 0;
    xPropertySet->getPropertyValue(u"FontStrikeout"_ustr) >>= nFontStrikeout;
    CPPUNIT_ASSERT_EQUAL(sal_Int16(awt::FontStrikeout::SINGLE), nFontStrikeout);
}

CPPUNIT_TEST_FIXTURE(ScExportTest4, testCheckboxFormControlAlignXlsxExport)
{
    // Given two checkbox form controls, the first with a right and bottom aligned label, the
    // second with a centered and top aligned one:
    createScDoc("xlsx/checkbox-form-control-align.xlsx");

    // When exporting to XLSX:
    saveAndReload(TestFilter::XLSX);

    // Then make sure the alignment reaches the VML markup. Without the fix, TextHAlign was a
    // fixed Center on a button and absent elsewhere, TextVAlign a fixed Center on every control,
    // and the <div> carried no style.
    xmlDocUniquePtr pDoc = parseExport(u"xl/drawings/vmlDrawing1.vml"_ustr);
    CPPUNIT_ASSERT(pDoc);
    assertXPath(pDoc, "/xml/v:shape[1]/v:textbox/div", "style", u"text-align:right");
    assertXPathContent(pDoc, "/xml/v:shape[1]/xx:ClientData/xx:TextHAlign", u"Right");
    assertXPathContent(pDoc, "/xml/v:shape[1]/xx:ClientData/xx:TextVAlign", u"Bottom");
    assertXPath(pDoc, "/xml/v:shape[2]/v:textbox/div", "style", u"text-align:center");
    assertXPathContent(pDoc, "/xml/v:shape[2]/xx:ClientData/xx:TextHAlign", u"Center");
    // Top is Excel's default, which it writes by leaving the element out
    assertXPath(pDoc, "/xml/v:shape[2]/xx:ClientData/xx:TextVAlign", 0);

    // Excel only honours the alignment when the DrawingML side agrees with the VML
    xmlDocUniquePtr pDrawing = parseExport(u"xl/drawings/drawing1.xml"_ustr);
    CPPUNIT_ASSERT(pDrawing);
    assertXPath(pDrawing,
                "/xdr:wsDr/mc:AlternateContent[1]/mc:Choice/xdr:twoCellAnchor/xdr:sp/xdr:txBody/"
                "a:bodyPr",
                "anchor", u"b");
    assertXPath(pDrawing,
                "/xdr:wsDr/mc:AlternateContent[1]/mc:Choice/xdr:twoCellAnchor/xdr:sp/xdr:txBody/"
                "a:p/a:pPr",
                "algn", u"r");
    assertXPath(pDrawing,
                "/xdr:wsDr/mc:AlternateContent[2]/mc:Choice/xdr:twoCellAnchor/xdr:sp/xdr:txBody/"
                "a:bodyPr",
                "anchor", u"t");
    assertXPath(pDrawing,
                "/xdr:wsDr/mc:AlternateContent[2]/mc:Choice/xdr:twoCellAnchor/xdr:sp/xdr:txBody/"
                "a:p/a:pPr",
                "algn", u"ctr");

    // reloaded document: the controls still carry the alignment
    auto xDrawPagesSupplier = mxComponent.queryThrow<drawing::XDrawPagesSupplier>();
    auto xIA_DrawPage = xDrawPagesSupplier->getDrawPages()->getDrawPageByIndex(0);

    auto xFirstShape = xIA_DrawPage->getShapeByIndex(0).queryThrow<drawing::XControlShape>();
    auto xFirst = xFirstShape->getControl().queryThrow<beans::XPropertySet>();
    sal_Int16 nAlign = 0;
    xFirst->getPropertyValue(u"Align"_ustr) >>= nAlign;
    CPPUNIT_ASSERT_EQUAL(sal_Int16(awt::TextAlign::RIGHT), nAlign);
    style::VerticalAlignment eVerAlign{};
    xFirst->getPropertyValue(u"VerticalAlign"_ustr) >>= eVerAlign;
    CPPUNIT_ASSERT_EQUAL(style::VerticalAlignment_BOTTOM, eVerAlign);

    auto xSecondShape = xIA_DrawPage->getShapeByIndex(1).queryThrow<drawing::XControlShape>();
    auto xSecond = xSecondShape->getControl().queryThrow<beans::XPropertySet>();
    xSecond->getPropertyValue(u"Align"_ustr) >>= nAlign;
    CPPUNIT_ASSERT_EQUAL(sal_Int16(awt::TextAlign::CENTER), nAlign);
    xSecond->getPropertyValue(u"VerticalAlign"_ustr) >>= eVerAlign;
    CPPUNIT_ASSERT_EQUAL(style::VerticalAlignment_TOP, eVerAlign);
}

CPPUNIT_TEST_FIXTURE(ScExportTest4, testVMLShapeStroke)
{
    createScDoc("xlsx/checkbox-form-control.xlsx");
    saveAndReload(TestFilter::XLSX);

    xmlDocUniquePtr pDoc = parseExport(u"xl/drawings/vmlDrawing1.vml"_ustr);
    CPPUNIT_ASSERT(pDoc);
    assertXPath(pDoc, "/xml/v:shape", "stroked", u"f");
}

CPPUNIT_TEST_FIXTURE(ScExportTest4, testButtonFormControlXlsxExport)
{
    // Given a document that has a checkbox form control:
    createScDoc("xlsx/button-form-control.xlsx");

    // When exporting to XLSX:
    save(TestFilter::XLSX);

    // Then make sure its control markup is written and it has a correct position + size:
    xmlDocUniquePtr pDoc = parseExport(u"xl/worksheets/sheet1.xml"_ustr);
    CPPUNIT_ASSERT(pDoc);
    // Without the fix in place, this test would have failed with:
    // - XPath '//x:anchor/x:from/xdr:col' not found
    // i.e. the control markup was missing, the button was lost on export.
    assertXPathContent(pDoc, "//x:anchor/x:from/xdr:col", u"1");
    assertXPathContent(pDoc, "//x:anchor/x:from/xdr:row", u"3");
    assertXPathContent(pDoc, "//x:anchor/x:to/xdr:col", u"3");
    assertXPathContent(pDoc, "//x:anchor/x:to/xdr:row", u"7");

    // Also make sure that an empty macro attribute is not written.
    // Without the fix in place, this test would have failed with:
    // - XPath '//x:controlPr' unexpected 'macro' attribute
    // i.e. macro in an xlsx file was not omitted, which is considered invalid by Excel.
    assertXPathNoAttribute(pDoc, "//x:controlPr", "macro");
}

CPPUNIT_TEST_FIXTURE(ScExportTest4, testMacrosInXLSX)
{
    // Array formula
    createScDoc("xls/formula_with_macros.xls");
    save(TestFilter::XLSX);
    xmlDocUniquePtr pSheet = parseExport(u"xl/worksheets/sheet1.xml"_ustr);
    CPPUNIT_ASSERT(pSheet);
    assertXPath(pSheet, "/x:worksheet/x:sheetData/x:row[2]/x:c[1]/x:f", 0);

    // Regular formula
    createScDoc("xls/array_formula_with_macros.xls");
    save(TestFilter::XLSX);
    pSheet = parseExport(u"xl/worksheets/sheet1.xml"_ustr);
    CPPUNIT_ASSERT(pSheet);
    assertXPathContent(pSheet, "/x:worksheet/x:sheetData/x:row[2]/x:c[2]/x:f", u"");
}

CPPUNIT_TEST_FIXTURE(ScExportTest4, testUserDefinedFunctions)
{
    createScDoc("xls/user_defined_function.xls");
    save(TestFilter::XLSX);
    xmlDocUniquePtr pSheet = parseExport(u"xl/worksheets/sheet1.xml"_ustr);
    CPPUNIT_ASSERT(pSheet);
    assertXPathContent(pSheet, "/x:worksheet/x:sheetData/x:row[44]/x:c[1]/x:f",
                       u"_xludf.Sum(B9:C42)");

    createScDoc("xlsx/user_defined_function.xlsx");
    save(TestFilter::XLSX);
    pSheet = parseExport(u"xl/worksheets/sheet1.xml"_ustr);
    CPPUNIT_ASSERT(pSheet);
    assertXPathContent(pSheet, "/x:worksheet/x:sheetData/x:row[42]/x:c[1]/x:f",
                       u"_xludf.SUM(B9:C42)");

    createScDoc("xls/external_named_function.xls");
    save(TestFilter::XLSX);
    pSheet = parseExport(u"xl/worksheets/sheet1.xml"_ustr);
    CPPUNIT_ASSERT(pSheet);
    assertXPathContent(pSheet, "/x:worksheet/x:sheetData/x:row[1]/x:c[2]/x:f",
                       u"[1]!_xludf.WEEKNUM(B2,2)-1");
}

CPPUNIT_TEST_FIXTURE(ScExportTest4, testEmptyExternalDefinedNames)
{
    createScDoc("xlsx/empty_ext_defined_name.xlsx");
    save(TestFilter::XLSX);
    xmlDocUniquePtr pExt1 = parseExport(u"xl/externalLinks/externalLink1.xml"_ustr);
    CPPUNIT_ASSERT(pExt1);
    xmlDocUniquePtr pExt2 = parseExport(u"xl/externalLinks/externalLink2.xml"_ustr);
    CPPUNIT_ASSERT(pExt2);

    xmlDocUniquePtr pSheet = parseExport(u"xl/worksheets/sheet1.xml"_ustr);
    CPPUNIT_ASSERT(pSheet);
    assertXPathContent(pSheet, "/x:worksheet/x:sheetData/x:row[3]/x:c[2]/x:f", u"[1]!HelloWorld");
    assertXPathContent(pSheet, "/x:worksheet/x:sheetData/x:row[4]/x:c[2]/x:f",
                       u"TRIM([2]!_xludf.SplitsItems($A1,\",\",COLUMN()-1))");
}

CPPUNIT_TEST_FIXTURE(ScExportTest4, testCool16026_InvalidUserDefinedFun)
{
    createScDoc("xls/forum-mso-de-49320.xls");
    save(TestFilter::XLSX);
    xmlDocUniquePtr pSheet = parseExport(u"xl/worksheets/sheet1.xml"_ustr);
    CPPUNIT_ASSERT(pSheet);

    // without the fix this would fail with the following result, which produces invalid XLSX:
    // - Expected: #REF!(SUM(A1:A2))
    // - Actual  : _xludf.(SUM(A1:A2))
    assertXPathContent(pSheet, "/x:worksheet/x:sheetData/x:row[3]/x:c[1]/x:f",
                       u"#REF!(SUM(A1:A2))");
}

CPPUNIT_TEST_FIXTURE(ScExportTest4, testLocalePrefix)
{
    createScDoc("ods/fdo67682-2.ods");
    save(TestFilter::XLSX);

    xmlDocUniquePtr pStyle = parseExport(u"xl/styles.xml"_ustr);
    CPPUNIT_ASSERT(pStyle);

    // earlier "[$-407]#,##0.00\ [$€];[RED]\-#,##0.00\ [$€]"
    assertXPath(pStyle, "/x:styleSheet/x:numFmts/x:numFmt[6]", "formatCode",
                u"#,##0.00\\ [$€-407];[RED]\\-#,##0.00\\ [$€]");
}

CPPUNIT_TEST_FIXTURE(ScExportTest4, testCool15769MinimalDBRanges)
{
    createScDoc("ods/cool15769_minimal_DB_ranges.ods");
    save(TestFilter::XLSX);

    uno::Reference<packages::zip::XZipFileAccess> xNameAccess
        = packages::zip::ZipFileAccess::createWithURL(comphelper::getComponentContext(m_xSFactory),
                                                      maTempFile.GetURL());
    // without the fix degenerate tables would have been exported to XLSX
    // with only headers/totals and no content, which Excel doesn't accept
    CPPUNIT_ASSERT(!xNameAccess->hasByName(u"xl/tables/table1.xml"_ustr));
    CPPUNIT_ASSERT(!xNameAccess->hasByName(u"xl/tables/table4.xml"_ustr));
    // these tables should exist regardless of the change
    CPPUNIT_ASSERT(xNameAccess->hasByName(u"xl/tables/table2.xml"_ustr));
    CPPUNIT_ASSERT(xNameAccess->hasByName(u"xl/tables/table3.xml"_ustr));
}

CPPUNIT_TEST_FIXTURE(ScExportTest4, testCool15780TotalsRowNeedsContent)
{
    createScDoc("ods/cool15780_totals_row_content.ods");
    save(TestFilter::XLSX);

    // threewheadertotals has a header row, but its only column's totals row cell
    // holds a plain value with no aggregate function or label, so without the fix
    // it exported as a totals row Excel refused to open.
    xmlDocUniquePtr pTable3 = parseExport(u"xl/tables/table3.xml"_ustr);
    CPPUNIT_ASSERT(pTable3);
    assertXPath(pTable3, "/x:table", "totalsRowCount", u"0");

    // twowtotals has a totals row but no header row at all.
    xmlDocUniquePtr pTable6 = parseExport(u"xl/tables/table6.xml"_ustr);
    CPPUNIT_ASSERT(pTable6);
    assertXPath(pTable6, "/x:table", "headerRowCount", u"0");
    assertXPath(pTable6, "/x:table", "totalsRowCount", u"0");
}

CPPUNIT_TEST_FIXTURE(ScExportTest4, testSingleOperatorXlsxRoundTrip)
{
    // The @ operator round-trips through XLSX as _xlfn.SINGLE.

    createScDoc();
    ScDocument* pDoc = getScDoc();

    // Fill A1:A3 so the @ has a real range to collapse.
    pDoc->SetValue(ScAddress(0, 0, 0), 1.0);
    pDoc->SetValue(ScAddress(0, 1, 0), 2.0);
    pDoc->SetValue(ScAddress(0, 2, 0), 3.0);

    // Author =@(A1:A3+0) at B1. The @ collapses the array result of
    // (A1:A3+0) to its first element, so B1 reads 1.
    pDoc->SetFormula(ScAddress(1, 0, 0), u"=@(A1:A3+0)"_ustr, formula::FormulaGrammar::GRAM_NATIVE);
    CPPUNIT_ASSERT_EQUAL(1.0, pDoc->GetValue(ScAddress(1, 0, 0)));

    save(TestFilter::XLSX);

    // The saved file carries the _xlfn.SINGLE wrapper, not the bare @.
    // The operand brings its own parentheses, so the result has no
    // redundant outer pair.
    xmlDocUniquePtr pSheet = parseExport(u"xl/worksheets/sheet1.xml"_ustr);
    CPPUNIT_ASSERT(pSheet);
    assertXPathContent(pSheet, "/x:worksheet/x:sheetData/x:row[1]/x:c[2]/x:f",
                       u"_xlfn.SINGLE(A1:A3+0)");

    // Reload the saved file. The importer maps _xlfn.SINGLE to the @
    // operator through the OOXML symbol table, so the formula reads
    // back exactly as authored.
    saveAndReload(TestFilter::XLSX);
    pDoc = getScDoc();
    CPPUNIT_ASSERT_EQUAL(u"=@(A1:A3+0)"_ustr, pDoc->GetFormula(1, 0, 0));
    CPPUNIT_ASSERT_EQUAL(1.0, pDoc->GetValue(ScAddress(1, 0, 0)));
}

CPPUNIT_TEST_FIXTURE(ScExportTest4, testSpilledRangeOperatorXlsxExport)
{
    // The # spilled-range operator exports as the _xlfn.ANCHORARRAY
    // wrapper the format uses, not a bare A1# that older readers
    // reject.
    createScDoc();
    ScDocument* pDoc = getScDoc();

    // A1 spills with SEQUENCE(3) into A1:A3. B1 references the spill
    // range with the # postfix.
    pDoc->SetFormula(ScAddress(0, 0, 0), u"=SEQUENCE(3)"_ustr,
                     formula::FormulaGrammar::GRAM_NATIVE);
    pDoc->SetFormula(ScAddress(1, 0, 0), u"=A1#"_ustr, formula::FormulaGrammar::GRAM_NATIVE);

    save(TestFilter::XLSX);

    xmlDocUniquePtr pSheet = parseExport(u"xl/worksheets/sheet1.xml"_ustr);
    CPPUNIT_ASSERT(pSheet);

    assertXPathContent(pSheet, "/x:worksheet/x:sheetData/x:row[1]/x:c[2]/x:f",
                       u"_xlfn.ANCHORARRAY(A1)");
}

CPPUNIT_TEST_FIXTURE(ScExportTest4, testSingleOnSpilledRangeXlsxExport)
{
    // OOXML leaves the @ of a plain =@A1# cell out of the text and expresses it by keeping the
    // cell a non-array formula, so that cell is written as a bare _xlfn.ANCHORARRAY(A1) and the
    // import puts the @ back. An @ over a wider operand keeps the _xlfn.SINGLE call, which is
    // what carries the meaning there.
    createScDoc();
    ScDocument* pDoc = getScDoc();

    pDoc->SetFormula(ScAddress(0, 0, 0), u"=SEQUENCE(3)"_ustr,
                     formula::FormulaGrammar::GRAM_NATIVE);
    pDoc->SetFormula(ScAddress(1, 0, 0), u"=@A1#"_ustr, formula::FormulaGrammar::GRAM_NATIVE);
    pDoc->SetFormula(ScAddress(2, 0, 0), u"=@(A1#*2)"_ustr, formula::FormulaGrammar::GRAM_NATIVE);

    save(TestFilter::XLSX);

    xmlDocUniquePtr pSheet = parseExport(u"xl/worksheets/sheet1.xml"_ustr);
    CPPUNIT_ASSERT(pSheet);

    assertXPathContent(pSheet, "/x:worksheet/x:sheetData/x:row[1]/x:c[2]/x:f",
                       u"_xlfn.ANCHORARRAY(A1)");
    assertXPathContent(pSheet, "/x:worksheet/x:sheetData/x:row[1]/x:c[3]/x:f",
                       u"_xlfn.SINGLE(_xlfn.ANCHORARRAY(A1)*2)");

    saveAndReload(TestFilter::XLSX);
    pDoc = getScDoc();
    CPPUNIT_ASSERT_EQUAL(u"=@A1#"_ustr, pDoc->GetFormula(1, 0, 0));
    CPPUNIT_ASSERT_EQUAL(u"=@(A1#*2)"_ustr, pDoc->GetFormula(2, 0, 0));
}

CPPUNIT_TEST_FIXTURE(ScExportTest4, testParenthesizedSpilledRangeXlsxRoundTrip)
{
    // A # on an operand that is already parenthesised keeps those parentheses inside the
    // wrapper, so _xlfn.ANCHORARRAY((A1)), which is what OOXML uses. The import reads that
    // back as the postfix (A1)# it came from.
    createScDoc();
    ScDocument* pDoc = getScDoc();

    pDoc->SetFormula(ScAddress(0, 0, 0), u"=SEQUENCE(3)"_ustr,
                     formula::FormulaGrammar::GRAM_NATIVE);
    pDoc->SetFormula(ScAddress(1, 0, 0), u"=(A1)#"_ustr, formula::FormulaGrammar::GRAM_NATIVE);

    save(TestFilter::XLSX);

    xmlDocUniquePtr pSheet = parseExport(u"xl/worksheets/sheet1.xml"_ustr);
    CPPUNIT_ASSERT(pSheet);

    assertXPathContent(pSheet, "/x:worksheet/x:sheetData/x:row[1]/x:c[2]/x:f",
                       u"_xlfn.ANCHORARRAY((A1))");

    saveAndReload(TestFilter::XLSX);
    pDoc = getScDoc();
    CPPUNIT_ASSERT_EQUAL(u"=(A1)#"_ustr, pDoc->GetFormula(1, 0, 0));
}

CPPUNIT_TEST_FIXTURE(ScExportTest4, testIntersectedSpilledRangeXlsxRoundTrip)
{
    // OOXML writes the intersection operator as a blank and the # before its operand, so the
    // two end up next to each other as "A1:A5 _xlfn.ANCHORARRAY(C1)". To read the blank back
    // as the operator the import has to know that what follows yields a reference.
    createScDoc();
    ScDocument* pDocument = getScDoc();

    pDocument->SetFormula(ScAddress(1, 0, 0), u"=A1:A5!C1#"_ustr, formula::FormulaGrammar::GRAM_NATIVE);

    save(TestFilter::XLSX);

    xmlDocUniquePtr pSheet = parseExport(u"xl/worksheets/sheet1.xml"_ustr);
    CPPUNIT_ASSERT(pSheet);

    assertXPathContent(pSheet, "/x:worksheet/x:sheetData/x:row[1]/x:c[1]/x:f",
                       u"A1:A5 _xlfn.ANCHORARRAY(C1)");

    saveAndReload(TestFilter::XLSX);
    pDocument = getScDoc();
    CPPUNIT_ASSERT_EQUAL(u"=A1:A5!C1#"_ustr, pDocument->GetFormula(1, 0, 0));
}

CPPUNIT_TEST_FIXTURE(ScExportTest4, testReferenceUnionXlsxRoundTrip)
{
    // OOXML spells the union operator with the same comma that separates
    // arguments, so a union saves as a parenthesized list that stays one
    // argument and survives the round trip.

    // F1:F3 hold =SUM(A1~B2), =AREAS(A1:A2~B1:B2) and
    // =INDEX(A1:B3~D1:E3;1;1;2).
    createScDoc("fods/reference-union.fods");
    ScDocument* pDoc = getScDoc();
    CPPUNIT_ASSERT_EQUAL(5.0, pDoc->GetValue(ScAddress(5, 0, 0)));
    CPPUNIT_ASSERT_EQUAL(2.0, pDoc->GetValue(ScAddress(5, 1, 0)));
    CPPUNIT_ASSERT_EQUAL(10.0, pDoc->GetValue(ScAddress(5, 2, 0)));

    save(TestFilter::XLSX);

    xmlDocUniquePtr pSheet = parseExport(u"xl/worksheets/sheet1.xml"_ustr);
    CPPUNIT_ASSERT(pSheet);
    assertXPathContent(pSheet, "/x:worksheet/x:sheetData/x:row[1]/x:c[@r='F1']/x:f",
                       u"SUM((A1,B2))");
    assertXPathContent(pSheet, "/x:worksheet/x:sheetData/x:row[2]/x:c[@r='F2']/x:f",
                       u"AREAS((A1:A2,B1:B2))");
    assertXPathContent(pSheet, "/x:worksheet/x:sheetData/x:row[3]/x:c[@r='F3']/x:f",
                       u"INDEX((A1:B3,D1:E3),1,1,2)");

    // On reload each union is still one argument, now inside the parentheses
    // the save gave it, and the values are unchanged.
    saveAndReload(TestFilter::XLSX);
    pDoc = getScDoc();
    CPPUNIT_ASSERT_EQUAL(u"=SUM((A1~B2))"_ustr, pDoc->GetFormula(5, 0, 0));
    CPPUNIT_ASSERT_EQUAL(u"=AREAS((A1:A2~B1:B2))"_ustr, pDoc->GetFormula(5, 1, 0));
    CPPUNIT_ASSERT_EQUAL(u"=INDEX((A1:B3~D1:E3),1,1,2)"_ustr, pDoc->GetFormula(5, 2, 0));
    CPPUNIT_ASSERT_EQUAL(5.0, pDoc->GetValue(ScAddress(5, 0, 0)));
    CPPUNIT_ASSERT_EQUAL(2.0, pDoc->GetValue(ScAddress(5, 1, 0)));
    CPPUNIT_ASSERT_EQUAL(10.0, pDoc->GetValue(ScAddress(5, 2, 0)));
}

CPPUNIT_TEST_FIXTURE(ScExportTest4, testCompatibilityFlagIsDocumentSetting)
{
    // A compatibility flag of the drawing layer is a document setting, so it is saved in the
    // document part of the settings, which a document without a view writes too.
    createScDoc();
    uno::Reference<lang::XMultiServiceFactory> xFactory(mxComponent, uno::UNO_QUERY_THROW);
    uno::Reference<beans::XPropertySet> xSettings(
        xFactory->createInstance(u"com.sun.star.document.Settings"_ustr), uno::UNO_QUERY_THROW);
    CPPUNIT_ASSERT(!xSettings->getPropertyValue(u"AnchoredTextOverflowLegacy"_ustr).get<bool>());

    xSettings->setPropertyValue(u"AnchoredTextOverflowLegacy"_ustr, uno::Any(true));
    CPPUNIT_ASSERT(xSettings->getPropertyValue(u"AnchoredTextOverflowLegacy"_ustr).get<bool>());

    save(TestFilter::ODS);
    xmlDocUniquePtr pXmlDoc = parseExport(u"settings.xml"_ustr);
    assertXPathContent(pXmlDoc,
                       "/office:document-settings/office:settings/"
                       "config:config-item-set[@config:name='ooo:configuration-settings']/"
                       "config:config-item[@config:name='AnchoredTextOverflowLegacy']",
                       u"true");
}

CPPUNIT_TEST_FIXTURE(ScExportTest4, testCompatibilityFlagsForOldSpreadsheet)
{
    // A spreadsheet in our own format saved before the drawing layer compatibility flags existed
    // keeps the older behaviours, with or without drawings, also after it is saved again.
    for (const char* pFile : { "ods/document_with_linked_graphic.ods", "ods/print-range.ods" })
    {
        createScDoc(pFile);
        for (int i = 0; i < 2; ++i)
        {
            uno::Reference<lang::XMultiServiceFactory> xFactory(mxComponent, uno::UNO_QUERY_THROW);
            uno::Reference<beans::XPropertySet> xSettings(
                xFactory->createInstance(u"com.sun.star.document.Settings"_ustr),
                uno::UNO_QUERY_THROW);
            CPPUNIT_ASSERT_MESSAGE(
                pFile, xSettings->getPropertyValue(u"AnchoredTextOverflowLegacy"_ustr).get<bool>());
            CPPUNIT_ASSERT_MESSAGE(
                pFile, xSettings->getPropertyValue(u"LegacySingleLineFontwork"_ustr).get<bool>());
            saveAndReload(TestFilter::ODS);
        }
    }
}

CPPUNIT_TEST_FIXTURE(ScExportTest4, testCompatibilityFlagsForNewSpreadsheet)
{
    // A new spreadsheet saved in our own format keeps the newer behaviours when loaded again.
    createScDoc();
    saveAndReload(TestFilter::ODS);
    uno::Reference<lang::XMultiServiceFactory> xFactory(mxComponent, uno::UNO_QUERY_THROW);
    uno::Reference<beans::XPropertySet> xSettings(
        xFactory->createInstance(u"com.sun.star.document.Settings"_ustr), uno::UNO_QUERY_THROW);
    CPPUNIT_ASSERT(!xSettings->getPropertyValue(u"AnchoredTextOverflowLegacy"_ustr).get<bool>());
    CPPUNIT_ASSERT(!xSettings->getPropertyValue(u"LegacySingleLineFontwork"_ustr).get<bool>());
}

CPPUNIT_TEST_FIXTURE(ScExportTest4, testChartAltTextXLSX)
{
    // a chart with a title and a description
    createScDoc("ods/chart-alt-text.ods");

    save(TestFilter::XLSX);
    xmlDocUniquePtr pDoc = parseExport(u"xl/drawings/drawing1.xml"_ustr);
    CPPUNIT_ASSERT(pDoc);
    // Without the fix the chart frame had neither
    assertXPath(pDoc, "//xdr:graphicFrame/xdr:nvGraphicFramePr/xdr:cNvPr", "descr",
                u"Sales rise in L2");
    assertXPath(pDoc, "//xdr:graphicFrame/xdr:nvGraphicFramePr/xdr:cNvPr", "title", u"Sales chart");
}

namespace
{
void fillPercentOfDocument(ScDocument& rDoc)
{
    rDoc.SetValue(ScAddress(0, 0, 0), 10.0);
    rDoc.SetValue(ScAddress(0, 1, 0), 20.0);
    rDoc.SetValue(ScAddress(0, 2, 0), 30.0);
    rDoc.SetValue(ScAddress(0, 3, 0), 40.0);
    rDoc.SetString(ScAddress(1, 0, 0), u"=PERCENTOF(A1:A2;A1:A4)"_ustr);
}
}

CPPUNIT_TEST_FIXTURE(ScExportTest4, testPercentOfXlsxRoundTrip)
{
    // PERCENTOF is saved to XLSX under the prefix that marks a newer function and loads back
    // as the same function.
    createScDoc();
    fillPercentOfDocument(*getScDoc());

    save(TestFilter::XLSX);
    xmlDocUniquePtr pSheet = parseExport(u"xl/worksheets/sheet1.xml"_ustr);
    CPPUNIT_ASSERT(pSheet);
    assertXPathContent(pSheet, "/x:worksheet/x:sheetData/x:row[1]/x:c[2]/x:f",
                       u"_xlfn.PERCENTOF(A1:A2,A1:A4)");

    saveAndReload(TestFilter::XLSX);
    ScDocument* pDoc = getScDoc();
    CPPUNIT_ASSERT(pDoc->GetFormula(1, 0, 0).startsWith("=PERCENTOF("));
    pDoc->CalcAll();
    CPPUNIT_ASSERT_DOUBLES_EQUAL(0.3, pDoc->GetValue(ScAddress(1, 0, 0)), 1e-12);
}

CPPUNIT_TEST_FIXTURE(ScExportTest4, testPercentOfOdsRoundTrip)
{
    // ODF has no PERCENTOF of its own, so the function is saved in the namespace for
    // functions from OOXML and loads back as the same function.
    createScDoc();
    fillPercentOfDocument(*getScDoc());

    save(TestFilter::ODS);
    xmlDocUniquePtr pContent = parseExport(u"content.xml"_ustr);
    CPPUNIT_ASSERT(pContent);
    assertXPath(pContent, "(//table:table-cell[contains(@table:formula, 'PERCENTOF')])[1]",
                "formula", u"of:=COM.MICROSOFT.PERCENTOF([.A1:.A2];[.A1:.A4])");

    saveAndReload(TestFilter::ODS);
    ScDocument* pDoc = getScDoc();
    CPPUNIT_ASSERT(pDoc->GetFormula(1, 0, 0).startsWith("=PERCENTOF("));
    pDoc->CalcAll();
    CPPUNIT_ASSERT_DOUBLES_EQUAL(0.3, pDoc->GetValue(ScAddress(1, 0, 0)), 1e-12);
}

namespace
{
// Keys in A1:A4 and amounts in B1:B4, grouped by GROUPBY at D1.
void fillGroupByDocument(ScDocument& rDocument)
{
    rDocument.SetString(ScAddress(0, 0, 0), u"b"_ustr);
    rDocument.SetString(ScAddress(0, 1, 0), u"a"_ustr);
    rDocument.SetString(ScAddress(0, 2, 0), u"b"_ustr);
    rDocument.SetString(ScAddress(0, 3, 0), u"a"_ustr);
    rDocument.SetValue(ScAddress(1, 0, 0), 30.0);
    rDocument.SetValue(ScAddress(1, 1, 0), 20.0);
    rDocument.SetValue(ScAddress(1, 2, 0), 50.0);
    rDocument.SetValue(ScAddress(1, 3, 0), 10.0);
    ScMarkData aMark(rDocument.GetSheetLimits());
    aMark.SelectOneTable(0);
    rDocument.InsertMatrixFormula(3, 0, 3, 0, aMark, u"=GROUPBY(A1:A4;B1:B4;SUM)"_ustr, nullptr,
                                  formula::FormulaGrammar::GRAM_DEFAULT,
                                  /*bDynamicArrayMaster=*/true);
}

void assertGroupByResult(ScDocument& rDocument)
{
    rDocument.CalcAll();
    CPPUNIT_ASSERT_EQUAL(u"a"_ustr, rDocument.GetString(ScAddress(3, 0, 0)));
    CPPUNIT_ASSERT_EQUAL(30.0, rDocument.GetValue(ScAddress(4, 0, 0)));
    CPPUNIT_ASSERT_EQUAL(u"b"_ustr, rDocument.GetString(ScAddress(3, 1, 0)));
    CPPUNIT_ASSERT_EQUAL(80.0, rDocument.GetValue(ScAddress(4, 1, 0)));
    CPPUNIT_ASSERT_EQUAL(u"Total"_ustr, rDocument.GetString(ScAddress(3, 2, 0)));
    CPPUNIT_ASSERT_EQUAL(110.0, rDocument.GetValue(ScAddress(4, 2, 0)));
}
}

CPPUNIT_TEST_FIXTURE(ScExportTest4, testGroupByXlsxRoundTrip)
{
    // GROUPBY is saved to XLSX under the prefix that marks a newer function and loads back as
    // the same function with the same result.
    createScDoc();
    fillGroupByDocument(*getScDoc());
    assertGroupByResult(*getScDoc());

    save(TestFilter::XLSX);
    xmlDocUniquePtr pSheet = parseExport(u"xl/worksheets/sheet1.xml"_ustr);
    CPPUNIT_ASSERT(pSheet);
    const OUString aFormula
        = getXPathContent(pSheet, "/x:worksheet/x:sheetData/x:row[1]/x:c[@r='D1']/x:f");
    CPPUNIT_ASSERT_MESSAGE(aFormula.toUtf8().getStr(),
                           aFormula.startsWith("_xlfn.GROUPBY(A1:A4,B1:B4,"));

    saveAndReload(TestFilter::XLSX);
    ScDocument* pDocument = getScDoc();
    CPPUNIT_ASSERT(pDocument->GetFormula(3, 0, 0).startsWith("=GROUPBY("));
    assertGroupByResult(*pDocument);
}

CPPUNIT_TEST_FIXTURE(ScExportTest4, testGroupByOdsRoundTrip)
{
    // ODF saves GROUPBY in the namespace for functions from OOXML and loads it back as the same
    // function with the same result.
    createScDoc();
    fillGroupByDocument(*getScDoc());
    assertGroupByResult(*getScDoc());

    save(TestFilter::ODS);
    xmlDocUniquePtr pContent = parseExport(u"content.xml"_ustr);
    CPPUNIT_ASSERT(pContent);
    const OUString aFormula = getXPath(
        pContent, "(//table:table-cell[contains(@table:formula, 'GROUPBY')])[1]", "formula");
    CPPUNIT_ASSERT_MESSAGE(aFormula.toUtf8().getStr(),
                           aFormula.startsWith("of:=COM.MICROSOFT.GROUPBY([.A1:.A4];[.B1:.B4];"));

    saveAndReload(TestFilter::ODS);
    ScDocument* pDocument = getScDoc();
    CPPUNIT_ASSERT(pDocument->GetFormula(3, 0, 0).startsWith("=GROUPBY("));
    assertGroupByResult(*pDocument);
}

namespace
{
// Row keys in A1:A4, column keys in B1:B4 and amounts in C1:C4, cross tabulated by PIVOTBY at E1.
void fillPivotByDocument(ScDocument& rDocument)
{
    rDocument.SetString(ScAddress(0, 0, 0), u"a"_ustr);
    rDocument.SetString(ScAddress(0, 1, 0), u"a"_ustr);
    rDocument.SetString(ScAddress(0, 2, 0), u"b"_ustr);
    rDocument.SetString(ScAddress(0, 3, 0), u"b"_ustr);
    rDocument.SetString(ScAddress(1, 0, 0), u"x"_ustr);
    rDocument.SetString(ScAddress(1, 1, 0), u"y"_ustr);
    rDocument.SetString(ScAddress(1, 2, 0), u"x"_ustr);
    rDocument.SetString(ScAddress(1, 3, 0), u"y"_ustr);
    rDocument.SetValue(ScAddress(2, 0, 0), 1.0);
    rDocument.SetValue(ScAddress(2, 1, 0), 2.0);
    rDocument.SetValue(ScAddress(2, 2, 0), 3.0);
    rDocument.SetValue(ScAddress(2, 3, 0), 4.0);
    ScMarkData aMark(rDocument.GetSheetLimits());
    aMark.SelectOneTable(0);
    rDocument.InsertMatrixFormula(4, 0, 4, 0, aMark, u"=PIVOTBY(A1:A4;B1:B4;C1:C4;SUM)"_ustr,
                                  nullptr, formula::FormulaGrammar::GRAM_DEFAULT,
                                  /*bDynamicArrayMaster=*/true);
}

void assertPivotByResult(ScDocument& rDocument)
{
    rDocument.CalcAll();
    CPPUNIT_ASSERT_EQUAL(u""_ustr, rDocument.GetString(ScAddress(4, 0, 0)));
    CPPUNIT_ASSERT_EQUAL(u"x"_ustr, rDocument.GetString(ScAddress(5, 0, 0)));
    CPPUNIT_ASSERT_EQUAL(u"y"_ustr, rDocument.GetString(ScAddress(6, 0, 0)));
    CPPUNIT_ASSERT_EQUAL(u"Total"_ustr, rDocument.GetString(ScAddress(7, 0, 0)));
    CPPUNIT_ASSERT_EQUAL(u"b"_ustr, rDocument.GetString(ScAddress(4, 2, 0)));
    CPPUNIT_ASSERT_EQUAL(3.0, rDocument.GetValue(ScAddress(5, 2, 0)));
    CPPUNIT_ASSERT_EQUAL(4.0, rDocument.GetValue(ScAddress(6, 2, 0)));
    CPPUNIT_ASSERT_EQUAL(u"Total"_ustr, rDocument.GetString(ScAddress(4, 3, 0)));
    CPPUNIT_ASSERT_EQUAL(10.0, rDocument.GetValue(ScAddress(7, 3, 0)));
}
}

CPPUNIT_TEST_FIXTURE(ScExportTest4, testPivotByXlsxRoundTrip)
{
    // PIVOTBY is saved to XLSX under the prefix that marks a newer function and loads back as
    // the same function with the same result.
    createScDoc();
    fillPivotByDocument(*getScDoc());
    assertPivotByResult(*getScDoc());

    save(TestFilter::XLSX);
    xmlDocUniquePtr pSheet = parseExport(u"xl/worksheets/sheet1.xml"_ustr);
    CPPUNIT_ASSERT(pSheet);
    const OUString aFormula
        = getXPathContent(pSheet, "/x:worksheet/x:sheetData/x:row[1]/x:c[@r='E1']/x:f");
    CPPUNIT_ASSERT_MESSAGE(aFormula.toUtf8().getStr(),
                           aFormula.startsWith("_xlfn.PIVOTBY(A1:A4,B1:B4,C1:C4,"));

    saveAndReload(TestFilter::XLSX);
    ScDocument* pDocument = getScDoc();
    CPPUNIT_ASSERT(pDocument->GetFormula(4, 0, 0).startsWith("=PIVOTBY("));
    assertPivotByResult(*pDocument);
}

CPPUNIT_TEST_FIXTURE(ScExportTest4, testPivotByOdsRoundTrip)
{
    // ODF saves PIVOTBY in the namespace for functions from OOXML and loads it back as the same
    // function with the same result.
    createScDoc();
    fillPivotByDocument(*getScDoc());
    assertPivotByResult(*getScDoc());

    save(TestFilter::ODS);
    xmlDocUniquePtr pContent = parseExport(u"content.xml"_ustr);
    CPPUNIT_ASSERT(pContent);
    const OUString aFormula = getXPath(
        pContent, "(//table:table-cell[contains(@table:formula, 'PIVOTBY')])[1]", "formula");
    CPPUNIT_ASSERT_MESSAGE(
        aFormula.toUtf8().getStr(),
        aFormula.startsWith("of:=COM.MICROSOFT.PIVOTBY([.A1:.A4];[.B1:.B4];[.C1:.C4];"));

    saveAndReload(TestFilter::ODS);
    ScDocument* pDocument = getScDoc();
    CPPUNIT_ASSERT(pDocument->GetFormula(4, 0, 0).startsWith("=PIVOTBY("));
    assertPivotByResult(*pDocument);
}

namespace
{
void fillValueToTextDocument(ScDocument& rDocument)
{
    rDocument.SetString(ScAddress(0, 0, 0), u"apple"_ustr);
    rDocument.SetString(ScAddress(1, 0, 0), u"=VALUETOTEXT(A1;1)"_ustr);
}
}

CPPUNIT_TEST_FIXTURE(ScExportTest4, testValueToTextXlsxRoundTrip)
{
    // VALUETOTEXT is saved to XLSX under the prefix that marks a newer function and loads back
    // as the same function.
    createScDoc();
    fillValueToTextDocument(*getScDoc());

    save(TestFilter::XLSX);
    xmlDocUniquePtr pSheet = parseExport(u"xl/worksheets/sheet1.xml"_ustr);
    CPPUNIT_ASSERT(pSheet);
    assertXPathContent(pSheet, "/x:worksheet/x:sheetData/x:row[1]/x:c[2]/x:f",
                       u"_xlfn.VALUETOTEXT(A1,1)");

    saveAndReload(TestFilter::XLSX);
    ScDocument* pDocument = getScDoc();
    CPPUNIT_ASSERT(pDocument->GetFormula(1, 0, 0).startsWith("=VALUETOTEXT("));
    pDocument->CalcAll();
    CPPUNIT_ASSERT_EQUAL(u"\"apple\""_ustr, pDocument->GetString(ScAddress(1, 0, 0)));
}

CPPUNIT_TEST_FIXTURE(ScExportTest4, testValueToTextOdsRoundTrip)
{
    // ODF has no VALUETOTEXT of its own, so the function is saved in the namespace for
    // functions from OOXML and loads back as the same function.
    createScDoc();
    fillValueToTextDocument(*getScDoc());

    save(TestFilter::ODS);
    xmlDocUniquePtr pContent = parseExport(u"content.xml"_ustr);
    CPPUNIT_ASSERT(pContent);
    assertXPath(pContent, "(//table:table-cell[contains(@table:formula, 'VALUETOTEXT')])[1]",
                "formula", u"of:=COM.MICROSOFT.VALUETOTEXT([.A1];1)");

    saveAndReload(TestFilter::ODS);
    ScDocument* pDocument = getScDoc();
    CPPUNIT_ASSERT(pDocument->GetFormula(1, 0, 0).startsWith("=VALUETOTEXT("));
    pDocument->CalcAll();
    CPPUNIT_ASSERT_EQUAL(u"\"apple\""_ustr, pDocument->GetString(ScAddress(1, 0, 0)));
}

namespace
{
void fillTrimRangeDocument(ScDocument& rDocument)
{
    rDocument.SetValue(ScAddress(0, 1, 0), 10.0);
    rDocument.SetValue(ScAddress(0, 2, 0), 20.0);
    rDocument.SetString(ScAddress(2, 0, 0), u"=SUM(TRIMRANGE(A1:A5;3;3))"_ustr);
}
}

CPPUNIT_TEST_FIXTURE(ScExportTest4, testTrimRangeXlsxRoundTrip)
{
    // TRIMRANGE is saved to XLSX under the prefix that marks a newer function and loads back
    // as the same function.
    createScDoc();
    fillTrimRangeDocument(*getScDoc());

    save(TestFilter::XLSX);
    xmlDocUniquePtr pSheet = parseExport(u"xl/worksheets/sheet1.xml"_ustr);
    CPPUNIT_ASSERT(pSheet);
    assertXPathContent(pSheet, "/x:worksheet/x:sheetData/x:row[1]/x:c[@r='C1']/x:f",
                       u"SUM(_xlfn.TRIMRANGE(A1:A5,3,3))");

    saveAndReload(TestFilter::XLSX);
    ScDocument* pDocument = getScDoc();
    CPPUNIT_ASSERT(pDocument->GetFormula(2, 0, 0).startsWith("=SUM(TRIMRANGE("));
    pDocument->CalcAll();
    CPPUNIT_ASSERT_EQUAL(30.0, pDocument->GetValue(ScAddress(2, 0, 0)));
}

CPPUNIT_TEST_FIXTURE(ScExportTest4, testTrimRangeOdsRoundTrip)
{
    // ODF has no TRIMRANGE of its own, so the function is saved in the namespace for functions
    // from OOXML and loads back as the same function.
    createScDoc();
    fillTrimRangeDocument(*getScDoc());

    save(TestFilter::ODS);
    xmlDocUniquePtr pContent = parseExport(u"content.xml"_ustr);
    CPPUNIT_ASSERT(pContent);
    assertXPath(pContent, "(//table:table-cell[contains(@table:formula, 'TRIMRANGE')])[1]",
                "formula", u"of:=SUM(COM.MICROSOFT.TRIMRANGE([.A1:.A5];3;3))");

    saveAndReload(TestFilter::ODS);
    ScDocument* pDocument = getScDoc();
    CPPUNIT_ASSERT(pDocument->GetFormula(2, 0, 0).startsWith("=SUM(TRIMRANGE("));
    pDocument->CalcAll();
    CPPUNIT_ASSERT_EQUAL(30.0, pDocument->GetValue(ScAddress(2, 0, 0)));
}

namespace
{
void fillTrimReferenceDocument(ScDocument& rDocument)
{
    rDocument.SetValue(ScAddress(0, 1, 0), 10.0);
    rDocument.SetValue(ScAddress(0, 2, 0), 20.0);
    rDocument.SetString(ScAddress(2, 0, 0), u"=SUM(A1.:.A5)"_ustr);
    rDocument.SetString(ScAddress(2, 1, 0), u"=ROWS(A:.A)"_ustr);
    rDocument.SetString(ScAddress(2, 2, 0), u"=ROWS(A1.:A5)"_ustr);
}

void checkTrimReferenceDocument(ScDocument& rDocument)
{
    CPPUNIT_ASSERT_EQUAL(u"=SUM(A1.:.A5)"_ustr, rDocument.GetFormula(2, 0, 0));
    CPPUNIT_ASSERT_EQUAL(u"=ROWS(A:.A)"_ustr, rDocument.GetFormula(2, 1, 0));
    CPPUNIT_ASSERT_EQUAL(u"=ROWS(A1.:A5)"_ustr, rDocument.GetFormula(2, 2, 0));
    rDocument.CalcAll();
    CPPUNIT_ASSERT_EQUAL(30.0, rDocument.GetValue(ScAddress(2, 0, 0)));
    CPPUNIT_ASSERT_EQUAL(3.0, rDocument.GetValue(ScAddress(2, 1, 0)));
    CPPUNIT_ASSERT_EQUAL(4.0, rDocument.GetValue(ScAddress(2, 2, 0)));
}
}

CPPUNIT_TEST_FIXTURE(ScExportTest4, testTrimReferenceXlsxRoundTrip)
{
    // XLSX spells the trim reference operators as calls with the range as the argument, and the
    // calls load back as the operators.
    createScDoc();
    fillTrimReferenceDocument(*getScDoc());

    save(TestFilter::XLSX);
    xmlDocUniquePtr pSheet = parseExport(u"xl/worksheets/sheet1.xml"_ustr);
    CPPUNIT_ASSERT(pSheet);
    assertXPathContent(pSheet, "/x:worksheet/x:sheetData/x:row[1]/x:c[@r='C1']/x:f",
                       u"SUM(_xlfn._TRO_ALL(A1:A5))");
    assertXPathContent(pSheet, "/x:worksheet/x:sheetData/x:row[2]/x:c[@r='C2']/x:f",
                       u"ROWS(_xlfn._TRO_TRAILING(A:A))");
    assertXPathContent(pSheet, "/x:worksheet/x:sheetData/x:row[3]/x:c[@r='C3']/x:f",
                       u"ROWS(_xlfn._TRO_LEADING(A1:A5))");

    saveAndReload(TestFilter::XLSX);
    checkTrimReferenceDocument(*getScDoc());
}

CPPUNIT_TEST_FIXTURE(ScExportTest4, testTrimReferenceOdsRoundTrip)
{
    // ODF has no trim reference operators, so they are saved as calls in the namespace for
    // functions from OOXML and load back as the operators.
    createScDoc();
    fillTrimReferenceDocument(*getScDoc());

    save(TestFilter::ODS);
    xmlDocUniquePtr pContent = parseExport(u"content.xml"_ustr);
    CPPUNIT_ASSERT(pContent);
    assertXPath(pContent, "(//table:table-cell[contains(@table:formula, '_TRO_ALL')])[1]",
                "formula", u"of:=SUM(COM.MICROSOFT._TRO_ALL([.A1:.A5]))");
    assertXPath(pContent, "(//table:table-cell[contains(@table:formula, '_TRO_TRAILING')])[1]",
                "formula", u"of:=ROWS(COM.MICROSOFT._TRO_TRAILING([.A:.A]))");

    saveAndReload(TestFilter::ODS);
    checkTrimReferenceDocument(*getScDoc());
}

CPPUNIT_PLUGIN_IMPLEMENT();

/* vim:set shiftwidth=4 softtabstop=4 expandtab: */
