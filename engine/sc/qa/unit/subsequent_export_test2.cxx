/* -*- Mode: C++; tab-width: 4; indent-tabs-mode: nil; c-basic-offset: 4 -*- */
/*
 * This file is part of the Collabora Office project.
 *
 * This Source Code Form is subject to the terms of the Mozilla Public
 * License, v. 2.0. If a copy of the MPL was not distributed with this
 * file, You can obtain one at http://mozilla.org/MPL/2.0/.
 */

#include "helper/qahelper.hxx"
#include <com/sun/star/style/XStyleFamiliesSupplier.hpp>
#include <com/sun/star/beans/XPropertySet.hpp>
#include <com/sun/star/drawing/XDrawPagesSupplier.hpp>
#include <com/sun/star/packages/zip/ZipFileAccess.hpp>
#include <drwlayer.hxx>

#include <docsh.hxx>
#include <global.hxx>
#include <dpcache.hxx>
#include <dpobject.hxx>
#include <clipparam.hxx>
#include <formulacell.hxx>
#include <dbdata.hxx>
#include <queryentry.hxx>
#include <queryparam.hxx>
#include <formula/errorcodes.hxx>

#include <editeng/editobj.hxx>
#include <editeng/flditem.hxx>
#include <comphelper/scopeguard.hxx>
#include <comphelper/processfactory.hxx>
#include <comphelper/propertyvalue.hxx>
#include <unotools/syslocaleoptions.hxx>
#include <formula/grammar.hxx>
#include <sfx2/docfilt.hxx>
#include <sfx2/fcontnr.hxx>
#include <svl/numformat.hxx>
#include <svl/zformat.hxx>
#include <svx/svdograf.hxx>
#include <svx/svdpage.hxx>
#include <tools/XPath.hxx>

#include <com/sun/star/sheet/XHeaderFooterContent.hpp>

using namespace ::com::sun::star;
using namespace ::cpo;
using namespace ::cpo::uno;

class ScExportTest2 : public ScModelTestBase
{
public:
    ScExportTest2();
};

ScExportTest2::ScExportTest2()
    : ScModelTestBase(u"sc/qa/unit/data"_ustr)
{
}

CPPUNIT_TEST_FIXTURE(ScExportTest2, testGroupShape)
{
    createScDoc("xlsx/groupShape.xlsx");

    // tdf#165180: should be recognized as a 2010+ XLSX format when loaded (and resaved...)
    SfxMedium* pMedium = getScDocShell()->GetMedium();
    SfxFilterMatcher aMatcher(u"com.sun.star.sheet.SpreadsheetDocument"_ustr);
    std::shared_ptr<const SfxFilter> pFilter;
    aMatcher.DetectFilter(*pMedium, pFilter);
    CPPUNIT_ASSERT_EQUAL_MESSAGE("import", u"Calc Office Open XML"_ustr, pFilter->GetFilterName());

    save(TestFilter::XLSX);
    xmlDocUniquePtr pDoc = parseExport(u"xl/drawings/drawing1.xml"_ustr);
    CPPUNIT_ASSERT(pDoc);
    assertXPath(pDoc, "/xdr:wsDr/xdr:twoCellAnchor/xdr:grpSp/xdr:grpSpPr");
}

CPPUNIT_TEST_FIXTURE(ScExportTest2, testTdf170285_controlsInGroupShape)
{
    createScDoc("xls/tdf170285_controlsInGroupShape.xls");

    save(TestFilter::XLSM);
    xmlDocUniquePtr pDoc = parseExport(u"xl/worksheets/sheet1.xml"_ustr);
    // without the fix, this was 0
    assertXPath(pDoc, "//x:controls/*[1]/mc:Choice/x:control", "shapeId", u"1001");
    // without the fix, this was also 0
    assertXPath(pDoc, "//x:controls/*[2]/mc:Choice/x:control", "shapeId", u"1002");
}

CPPUNIT_TEST_FIXTURE(ScExportTest2, testTdf166724_cellAnchor)
{
    // given a hand-modified document where the checkbox position was changed to not match anchor
    // and the anchor was changed to some absurd values,
    // and row 2 was given a much larger height than what optimal-height needs
    // (which means that all imported row heights and positions are meaningless)...

    // vmlDrawing1.vml: <x:Anchor> 1, 11, 1, 904, 3, 41, 3, 1</x:Anchor>
    // From: Col B pixel offset 11, Row 2 offset 904
    // To: Col D offset 41, Row 4 offset 1

    createScDoc("xlsx/tdf166724_cellAnchor.xlsx");

    ScDocument& rDoc = *getScDoc();
    ScDrawLayer* pDrawLayer = rDoc.GetDrawLayer();
    const SdrPage* pPage = pDrawLayer->GetPage(0);

    ScAnchorType anchorType = ScDrawLayer::GetAnchorType(*pPage->GetObj(0));
    // VML's x:anchor indicates cell-anchor, and the empty x:SizeWithCells element says that
    // the checkbox keeps its size when the cells it covers are resized
    CPPUNIT_ASSERT_EQUAL(SCA_CELL, anchorType);

    // VML's x:anchor has too large Offsets: limit to cell B2's edges.
    // Without the fixes, this was X[9040] Y[10257] W[2823] H[742]
    tools::Rectangle aRect = pPage->GetObj(0)->GetSnapRect();
    CPPUNIT_ASSERT_EQUAL(tools::Long(1990), aRect.Left());
    CPPUNIT_ASSERT_EQUAL(tools::Long(1058), aRect.Top());
    CPPUNIT_ASSERT_EQUAL(tools::Long(4192), aRect.GetWidth());
    CPPUNIT_ASSERT_EQUAL(tools::Long(560), aRect.GetHeight());

    // I did not focus on (minor) round-trip concerns. Just documenting the current results...
    saveAndReload(TestFilter::XLSX);

    ScDocument& rRTDoc = *getScDoc();
    pDrawLayer = rRTDoc.GetDrawLayer();
    pPage = pDrawLayer->GetPage(0);

    anchorType = ScDrawLayer::GetAnchorType(*pPage->GetObj(0));
    CPPUNIT_ASSERT_EQUAL(SCA_CELL, anchorType);

    aRect = pPage->GetObj(0)->GetSnapRect();
    CPPUNIT_ASSERT_EQUAL(tools::Long(1990), aRect.Left());
    CPPUNIT_ASSERT_EQUAL(tools::Long(1058), aRect.Top());
    CPPUNIT_ASSERT_EQUAL(tools::Long(4192), aRect.GetWidth());
    // the height comes back three hundredths of a millimetre short because the VML style
    // carries it as points with one decimal
    CPPUNIT_ASSERT_EQUAL(tools::Long(557), aRect.GetHeight());
};

CPPUNIT_TEST_FIXTURE(ScExportTest2, testTdf170012_cellAnchor)
{
    // Reuse the test document from the previous test
    // A clean re-load is need (because the first load triggers an adjustment for autoRowHeight)
    createScDoc("xlsx/tdf166724_cellAnchor.xlsx");

    const SdrPage* pPage = getScDoc()->GetDrawLayer()->GetPage(0);
    ScAnchorType anchorType = ScDrawLayer::GetAnchorType(*pPage->GetObj(0));
    CPPUNIT_ASSERT_EQUAL(SCA_CELL, anchorType);

    // round-trip cell-anchored controls in ODS format
    //  - this was looping forever, and creating infinite /tmp files - triggered by autoRowHeight
    saveAndReload(TestFilter::ODS);

    pPage = getScDoc()->GetDrawLayer()->GetPage(0);
    anchorType = ScDrawLayer::GetAnchorType(*pPage->GetObj(0));
    CPPUNIT_ASSERT_EQUAL(SCA_CELL, anchorType);
}

CPPUNIT_TEST_FIXTURE(ScExportTest2, testCheckboxAnchorsXLSX)
{
    // given a document with one checkbox that moves with the cells it covers but keeps its size,
    // and a second one that stays where it is on the page
    createScDoc("xlsx/checkboxAnchors.xlsx");

    const SdrPage* pPage = getScDoc()->GetDrawLayer()->GetPage(0);
    CPPUNIT_ASSERT_EQUAL(SCA_CELL, ScDrawLayer::GetAnchorType(*pPage->GetObj(0)));
    CPPUNIT_ASSERT_EQUAL(SCA_PAGE, ScDrawLayer::GetAnchorType(*pPage->GetObj(1)));

    save(TestFilter::XLSX);

    // the VML says false by writing the element empty, and true by leaving it out
    xmlDocUniquePtr pVmlDrawing1 = parseExport(u"xl/drawings/vmlDrawing1.vml"_ustr);
    assertXPath(pVmlDrawing1, "/xml/v:shape[1]/xx:ClientData/xx:MoveWithCells", 0);
    assertXPath(pVmlDrawing1, "/xml/v:shape[1]/xx:ClientData/xx:SizeWithCells");
    assertXPath(pVmlDrawing1, "/xml/v:shape[2]/xx:ClientData/xx:MoveWithCells");
    assertXPath(pVmlDrawing1, "/xml/v:shape[2]/xx:ClientData/xx:SizeWithCells");

    xmlDocUniquePtr pSheet1 = parseExport(u"xl/worksheets/sheet1.xml"_ustr);
    assertXPath(pSheet1, "(//x:control/x:controlPr/x:anchor)[1]", "moveWithCells", u"true");
    assertXPath(pSheet1, "(//x:control/x:controlPr/x:anchor)[1]", "sizeWithCells", u"false");
    assertXPath(pSheet1, "(//x:control/x:controlPr/x:anchor)[2]", "moveWithCells", u"false");
    assertXPath(pSheet1, "(//x:control/x:controlPr/x:anchor)[2]", "sizeWithCells", u"false");

    xmlDocUniquePtr pDrawing1 = parseExport(u"xl/drawings/drawing1.xml"_ustr);
    assertXPath(pDrawing1, "(//xdr:twoCellAnchor)[1]", "editAs", u"oneCell");
    assertXPath(pDrawing1, "(//xdr:twoCellAnchor)[2]", "editAs", u"absolute");

    // and both checkboxes keep the anchor they had when the document is loaded again
    saveAndReload(TestFilter::XLSX);

    pPage = getScDoc()->GetDrawLayer()->GetPage(0);
    CPPUNIT_ASSERT_EQUAL(SCA_CELL, ScDrawLayer::GetAnchorType(*pPage->GetObj(0)));
    CPPUNIT_ASSERT_EQUAL(SCA_PAGE, ScDrawLayer::GetAnchorType(*pPage->GetObj(1)));
}

CPPUNIT_TEST_FIXTURE(ScExportTest2, testStandardColumnWidthXLSX)
{
    // given a document of standard columns, whose sheet carries no default column width
    createScDoc("xlsx/checkboxAnchors.xlsx");

    const sal_uInt16 nColumnWidth = getScDoc()->GetColWidth(2, 0);

    save(TestFilter::XLSX);

    // the saved sheet gives no width of its own, neither a default one nor one per column,
    // so a standard column stays as wide as it is
    xmlDocUniquePtr pSheet1 = parseExport(u"xl/worksheets/sheet1.xml"_ustr);
    assertXPathNoAttribute(pSheet1, "//x:sheetFormatPr", "defaultColWidth");
    assertXPath(pSheet1, "//x:cols", 0);

    saveAndReload(TestFilter::XLSX);

    CPPUNIT_ASSERT_EQUAL(nColumnWidth, getScDoc()->GetColWidth(2, 0));
}

CPPUNIT_TEST_FIXTURE(ScExportTest2, testFreezePaneStartCellXLSX)
{
    // given a hand-mangled document with a newly-invalid topLeftCell for the active pane
    // where pane xSplit="5" ySplit="10" topLeftCell="A1" state="frozen"

    createScDoc("xlsx/freezePaneStartCell.xlsx");

    save(TestFilter::XLSX);

    xmlDocUniquePtr pDoc = parseExport(u"xl/worksheets/sheet1.xml"_ustr);
    OUString sFirstNonFrozenCell = getXPath(pDoc, "//x:sheetViews//x:pane", "topLeftCell");

    // new versions of Excel complain if the start of the non-frozen section is inside the freeze
    CPPUNIT_ASSERT_EQUAL(u"F11"_ustr, sFirstNonFrozenCell);
}

CPPUNIT_TEST_FIXTURE(ScExportTest2, testMatrixMultiplicationXLSX)
{
    createScDoc("xlsx/matrix-multiplication.xlsx");

    // tdf#165180: should be recognized as a 2007 XLSX format when loaded (and resaved...)
    SfxMedium* pMedium = getScDocShell()->GetMedium();
    SfxFilterMatcher aMatcher(u"com.sun.star.sheet.SpreadsheetDocument"_ustr);
    std::shared_ptr<const SfxFilter> pFilter;
    aMatcher.DetectFilter(*pMedium, pFilter);
    CPPUNIT_ASSERT_EQUAL(u"Calc MS Excel 2007 XML"_ustr, pFilter->GetFilterName());

    save(TestFilter::XLSX);

    xmlDocUniquePtr pDoc = parseExport(u"xl/worksheets/sheet1.xml"_ustr);
    CPPUNIT_ASSERT(pDoc);

    OUString CellFormulaRange = getXPath(pDoc, "/x:worksheet/x:sheetData/x:row[4]/x:c/x:f", "ref");

    // make sure that the CellFormulaRange is G5:G6.
    CPPUNIT_ASSERT_EQUAL(u"G5:G6"_ustr, CellFormulaRange);

    OUString CellFormulaType = getXPath(pDoc, "/x:worksheet/x:sheetData/x:row[4]/x:c/x:f", "t");

    // make sure that the CellFormulaType is array.
    CPPUNIT_ASSERT_EQUAL(u"array"_ustr, CellFormulaType);

    // tdf#165180: should be recognizable as a 2007 XLSX format when saved
    xmlDocUniquePtr pWorkbook = parseExport(u"xl/workbook.xml"_ustr);
    // lowestEdited = 4 needs to be round-tripped in order to detect as a 2007 ECMA_376_1ST_EDITION
    assertXPath(pWorkbook, "/x:workbook/x:fileVersion", "lowestEdited", u"4");
}

CPPUNIT_TEST_FIXTURE(ScExportTest2, testRefStringXLSX)
{
    createScDoc("xlsx/ref_string.xlsx");

    //make sure ref syntax gets saved for MSO-produced docs
    saveAndReload(TestFilter::XLSX);

    ScDocument* pDoc = getScDoc();
    ScCalcConfig aCalcConfig = pDoc->GetCalcConfig();
    CPPUNIT_ASSERT_EQUAL(formula::FormulaGrammar::CONV_XL_A1, aCalcConfig.meStringRefAddressSyntax);
}

CPPUNIT_TEST_FIXTURE(ScExportTest2, testRefStringConfigXLSX)
{
    // this doc is configured with CalcA1 ref syntax
    createScDoc("xlsx/empty.xlsx");

    saveAndReload(TestFilter::XLSX);

    ScDocument* pDoc = getScDoc();
    ScCalcConfig aConfig = pDoc->GetCalcConfig();
    CPPUNIT_ASSERT_EQUAL_MESSAGE("String ref syntax doesn't match",
                                 formula::FormulaGrammar::CONV_OOO,
                                 aConfig.meStringRefAddressSyntax);

    // this doc has no entry for ref syntax
    createScDoc("xlsx/empty-noconf.xlsx");

    pDoc = getScDoc();
    aConfig = pDoc->GetCalcConfig();
    // therefore after import, ref syntax should be set to CalcA1 | ExcelA1
    CPPUNIT_ASSERT_EQUAL_MESSAGE("String ref syntax doesn't match",
                                 formula::FormulaGrammar::CONV_A1_XL_A1,
                                 aConfig.meStringRefAddressSyntax);

    //set ref syntax to something else than ExcelA1 (native to xlsx format) ...
    aConfig.meStringRefAddressSyntax = formula::FormulaGrammar::CONV_XL_R1C1;
    pDoc->SetCalcConfig(aConfig);

    saveAndReload(TestFilter::XLSX);

    // ... and make sure it got saved
    pDoc = getScDoc();
    aConfig = pDoc->GetCalcConfig();
    CPPUNIT_ASSERT_EQUAL_MESSAGE("String ref syntax doesn't match",
                                 formula::FormulaGrammar::CONV_XL_R1C1,
                                 aConfig.meStringRefAddressSyntax);
}

CPPUNIT_TEST_FIXTURE(ScExportTest2, testRefStringUnspecified)
{
    createScDoc();

    ScDocument* pDoc = getScDoc();
    ScCalcConfig aConfig = pDoc->GetCalcConfig();
    CPPUNIT_ASSERT_EQUAL_MESSAGE("Default string ref syntax value doesn't match",
                                 formula::FormulaGrammar::CONV_UNSPECIFIED,
                                 aConfig.meStringRefAddressSyntax);

    // change formula syntax (i.e. not string ref syntax) to ExcelA1
    pDoc->SetGrammar(formula::FormulaGrammar::GRAM_NATIVE_XL_A1);

    saveAndReload(TestFilter::ODS);

    // with string ref syntax at its default value, we should've saved ExcelA1
    pDoc = getScDoc();
    aConfig = pDoc->GetCalcConfig();
    CPPUNIT_ASSERT_EQUAL_MESSAGE("String ref syntax doesn't match",
                                 formula::FormulaGrammar::CONV_XL_A1,
                                 aConfig.meStringRefAddressSyntax);
}

CPPUNIT_TEST_FIXTURE(ScExportTest2, testHeaderImageODS)
{
    // Graphic as header background was lost on export.
    createScDoc("ods/header-image.ods");
    saveAndReload(TestFilter::ODS);
    uno::Reference<style::XStyleFamiliesSupplier> xStyleFamiliesSupplier(mxComponent,
                                                                         uno::UNO_QUERY);
    uno::Reference<style::XStyleFamilies> xStyleFamilies
        = xStyleFamiliesSupplier->getStyleFamilies();
    uno::Reference<style::XStyleFamily> xPageStyles(
        xStyleFamilies->getStyleFamilyByName(u"PageStyles"_ustr));
    uno::Reference<style::XStyle> xStyle(xPageStyles->getStyleByName(u"Default"_ustr));

    uno::Reference<graphic::XGraphic> xGraphic;
    xStyle->getPropertyValue(u"HeaderBackGraphic"_ustr) >>= xGraphic;
    CPPUNIT_ASSERT(xGraphic.is());
}

CPPUNIT_TEST_FIXTURE(ScExportTest2, testHeaderFooterContentODS)
{
    createScDoc("ods/header-footer-content.ods");
    saveAndReload(TestFilter::ODS);
    uno::Reference<style::XStyleFamiliesSupplier> xStyleFamiliesSupplier(mxComponent,
                                                                         uno::UNO_QUERY);
    uno::Reference<style::XStyleFamilies> xStyleFamilies
        = xStyleFamiliesSupplier->getStyleFamilies();
    uno::Reference<style::XStyleFamily> xPageStyles(
        xStyleFamilies->getStyleFamilyByName(u"PageStyles"_ustr));
    uno::Reference<style::XStyle> xStyle(xPageStyles->getStyleByName(u"Default"_ustr));

    uno::Reference<css::sheet::XHeaderFooterContent> xContent;
    xStyle->getPropertyValue(u"RightPageHeaderContent"_ustr) >>= xContent;
    CPPUNIT_ASSERT(xContent.is());
    CPPUNIT_ASSERT_EQUAL(u"header"_ustr, xContent->getCenterText()->getString());

    xStyle->getPropertyValue(u"FirstPageHeaderContent"_ustr) >>= xContent;
    CPPUNIT_ASSERT(xContent.is());
    CPPUNIT_ASSERT_EQUAL(u"first page header"_ustr, xContent->getCenterText()->getString());

    xStyle->getPropertyValue(u"RightPageFooterContent"_ustr) >>= xContent;
    CPPUNIT_ASSERT(xContent.is());
    CPPUNIT_ASSERT_EQUAL(u"footer"_ustr, xContent->getCenterText()->getString());

    xStyle->getPropertyValue(u"FirstPageFooterContent"_ustr) >>= xContent;
    // First page footer content used to be lost upon export.
    CPPUNIT_ASSERT(xContent.is());
    CPPUNIT_ASSERT_EQUAL(u"first page footer"_ustr, xContent->getCenterText()->getString());
}

CPPUNIT_TEST_FIXTURE(ScExportTest2, testTextDirectionXLSX)
{
    createScDoc("xlsx/writingMode.xlsx");

    save(TestFilter::XLSX);
    xmlDocUniquePtr pDoc = parseExport(u"xl/styles.xml"_ustr);
    CPPUNIT_ASSERT(pDoc);

    assertXPath(pDoc, "/x:styleSheet/x:cellXfs/x:xf[2]/x:alignment", "readingOrder",
                u"1"); //LTR
    assertXPath(pDoc, "/x:styleSheet/x:cellXfs/x:xf[3]/x:alignment", "readingOrder",
                u"2"); //RTL
}

CPPUNIT_TEST_FIXTURE(ScExportTest2, testTdf121260)
{
    createScDoc("ods/tdf121260.ods");

    ScDocument* pDoc = getScDoc();
    // change formula syntax (i.e. not string ref syntax) to ExcelA1
    FormulaGrammarSwitch aFGSwitch(pDoc, formula::FormulaGrammar::GRAM_NATIVE_XL_A1);

    save(TestFilter::XLSX);
    xmlDocUniquePtr pChart1 = parseExport(u"xl/charts/chart1.xml"_ustr);
    CPPUNIT_ASSERT(pChart1);

    // Without the fix in place, this test would have failed with
    // - Expected: Sheet1!$A$1:$A$2
    // - Actual  : sheet1 $A$1:$A$2
    assertXPathContent(pChart1,
                       "/c:chartSpace/c:chart/c:plotArea/c:barChart/c:ser[1]/c:val/c:numRef/c:f",
                       u"Sheet1!$A$1:$A$2");
    assertXPathContent(pChart1,
                       "/c:chartSpace/c:chart/c:plotArea/c:barChart/c:ser[2]/c:val/c:numRef/c:f",
                       u"Sheet1!$B$1:$B$2");

    // tdf#168892: the default row height is automatic
    xmlDocUniquePtr pSheet = parseExport(u"xl/worksheets/sheet1.xml"_ustr);
    assertXPath(pSheet, "//x:sheetFormatPr", "customHeight", u"false");
}

CPPUNIT_TEST_FIXTURE(ScExportTest2, testTdf120168)
{
    createScDoc("xlsx/tdf120168.xlsx");

    save(TestFilter::XLSX);
    xmlDocUniquePtr pDoc = parseExport(u"xl/styles.xml"_ustr);
    CPPUNIT_ASSERT(pDoc);

    // Without the fix in place, this test would have failed with
    // - Expected: left
    // - Actual  : general
    assertXPath(pDoc, "/x:styleSheet/x:cellXfs/x:xf[2]/x:alignment", "horizontal", u"left");
    assertXPath(pDoc, "/x:styleSheet/x:cellXfs/x:xf[3]/x:alignment", "horizontal", u"right");

    // tdf#124741: without round-tripping customHeight, Excel wasn't applying defaultRowHeight
    xmlDocUniquePtr pSheet = parseExport(u"xl/worksheets/sheet1.xml"_ustr);
    assertXPath(pSheet, "//x:sheetFormatPr", "customHeight", u"true");
}

CPPUNIT_TEST_FIXTURE(ScExportTest2, testTdf117266)
{
    createScDoc("xlsm/tdf117266_macroButton.xlsm");

    save(TestFilter::XLSM);
    xmlDocUniquePtr pVmlDrawing = parseExport(u"xl/drawings/vmlDrawing1.vml"_ustr);

    assertXPath(pVmlDrawing, "/xml/v:shape", "id", u"Button 1001");

    OUString sSpid = getXPath(pVmlDrawing, "/xml/v:shape", "spid");
    CPPUNIT_ASSERT(sSpid.startsWith("_x0000_s"));

    assertXPathContent(pVmlDrawing, "/xml/v:shape/v:textbox/div/font", u"Button 1 \"y\" z");
    // Why the xx:, I have no idea..., but it certainly doesn't work with just x:.
    assertXPathContent(pVmlDrawing, "/xml/v:shape//xx:FmlaMacro", u"Module1.Button1_Click");
}

CPPUNIT_TEST_FIXTURE(ScExportTest2, testTdf66668)
{
    // Would hang on exporting without the fix in place
    createScDoc("xlsx/tdf66668.xlsx");

    save(TestFilter::XLSX);
    xmlDocUniquePtr pDoc = parseExport(u"xl/styles.xml"_ustr);
    CPPUNIT_ASSERT(pDoc);
}

CPPUNIT_TEST_FIXTURE(ScExportTest2, testTdf130108)
{
    createScDoc("ods/tdf130108.ods");

    save(TestFilter::XLSX);
    xmlDocUniquePtr pDoc = parseExport(u"xl/styles.xml"_ustr);
    CPPUNIT_ASSERT(pDoc);

    assertXPath(pDoc, "/x:styleSheet/x:dxfs/x:dxf/x:font/x:b", "val", u"1");
    assertXPath(pDoc, "/x:styleSheet/x:dxfs/x:dxf/x:font/x:i", "val", u"0");
    assertXPath(pDoc, "/x:styleSheet/x:dxfs/x:dxf/x:font/x:color", "rgb", u"FFFFFFFF");
    assertXPath(pDoc, "/x:styleSheet/x:dxfs/x:dxf/x:font/x:sz", "val", u"10");
    assertXPath(pDoc, "/x:styleSheet/x:dxfs/x:dxf/x:fill/x:patternFill/x:bgColor", "rgb",
                u"FFCC0000");
}

CPPUNIT_TEST_FIXTURE(ScExportTest2, testTdf76949)
{
    createScDoc("ods/tdf76949.ods");

    save(TestFilter::XLSX);
    xmlDocUniquePtr pSheet = parseExport(u"xl/worksheets/sheet1.xml"_ustr);
    CPPUNIT_ASSERT(pSheet);

    assertXPathContent(pSheet, "/x:worksheet/x:sheetData/x:row/x:c/x:f",
                       u"_xlfn.CHISQ.DIST(1,1,1)");
}

CPPUNIT_TEST_FIXTURE(ScExportTest2, testTdf173709TextBoxHyperlinkTitleODS)
{
    // Given a text box whose hyperlink has an office:title:
    createScDoc("fods/tdf173709-textbox-hyperlink-title.fods");

    // When saving it to ODS:
    save(TestFilter::ODS);

    // Then the title is kept:
    xmlDocUniquePtr pDocXml = parseExport(u"content.xml"_ustr);
    CPPUNIT_ASSERT(pDocXml);
    // Without the accompanying fix in place, this test would have failed, the Calc URL field had no
    // Title property, so the title was dropped on import.
    assertXPath(pDocXml, "//draw:frame/draw:text-box/text:p/text:a", "title", u"Title tip");
}

CPPUNIT_TEST_FIXTURE(ScExportTest2, testTdf107586)
{
    createScDoc("xlsx/tdf107586.xlsx");

    save(TestFilter::XLSX);
    xmlDocUniquePtr pSheet = parseExport(u"xl/worksheets/sheet1.xml"_ustr);
    CPPUNIT_ASSERT(pSheet);

    // Without the fix in place, this test would have failed with
    // XPath '/x:worksheet/x:sheetPr/x:tabColor' number of nodes is incorrect
    assertXPath(pSheet, "/x:worksheet/x:sheetPr/x:tabColor", "rgb", u"FF9BBB59");
}

CPPUNIT_TEST_FIXTURE(ScExportTest2, testTdf55417)
{
    createScDoc("xlsx/tdf55417.xlsx");

    save(TestFilter::XLSX);
    xmlDocUniquePtr pDoc = parseExport(u"xl/styles.xml"_ustr);
    CPPUNIT_ASSERT(pDoc);
    assertXPath(pDoc, "/x:styleSheet/x:cellXfs/x:xf[1]/x:alignment", 1);
    assertXPath(pDoc, "/x:styleSheet/x:cellXfs/x:xf[2]/x:alignment", 1);
}

CPPUNIT_TEST_FIXTURE(ScExportTest2, testTdf129985)
{
    createScDoc("xlsx/tdf129985.xlsx");

    save(TestFilter::XLSX);
    xmlDocUniquePtr pDoc = parseExport(u"xl/styles.xml"_ustr);
    CPPUNIT_ASSERT(pDoc);

    assertXPath(pDoc, "/x:styleSheet/x:numFmts/x:numFmt[2]", "formatCode", u"m/d/yyyy");
}

CPPUNIT_TEST_FIXTURE(ScExportTest2, testTdf73063)
{
    createScDoc("xlsx/tdf73063.xlsx");

    save(TestFilter::XLSX);
    xmlDocUniquePtr pDoc = parseExport(u"xl/styles.xml"_ustr);
    CPPUNIT_ASSERT(pDoc);

    assertXPath(pDoc, "/x:styleSheet/x:numFmts/x:numFmt[2]", "formatCode",
                u"[$-1C1A]dddd\", \"d\". \"mmmm\\ yyyy;@");
}

CPPUNIT_TEST_FIXTURE(ScExportTest2, testTdf95640_ods_to_xlsx)
{
    // Roundtripping sort options with user defined list to XLSX
    createScDoc("ods/tdf95640.ods");

    save(TestFilter::XLSX);
    xmlDocUniquePtr pDoc = parseExport(u"xl/worksheets/sheet1.xml"_ustr);

    assertXPath(pDoc, "//x:worksheet/x:autoFilter", "ref", u"A1:B4");

    assertXPath(pDoc, "//x:worksheet/x:autoFilter/x:sortState/x:sortCondition", "ref", u"A2:A4");

    assertXPath(pDoc, "//x:worksheet/x:autoFilter/x:sortState/x:sortCondition", "customList",
                u"Jan,Feb,Mar,Apr,May,Jun,Jul,Aug,Sep,Oct,Nov,Dec");
}

CPPUNIT_TEST_FIXTURE(ScExportTest2, testTdf95640_ods_to_xlsx_with_standard_list)
{
    // Roundtripping sort options with user defined list to XLSX
    createScDoc("ods/tdf95640_standard_list.ods");
    save(TestFilter::XLSX);
    xmlDocUniquePtr pDoc = parseExport(u"xl/worksheets/sheet1.xml"_ustr);

    assertXPath(pDoc, "//x:worksheet/x:autoFilter", "ref", u"A1:B4");

    assertXPath(pDoc, "//x:worksheet/x:autoFilter/x:sortState/x:sortCondition", "ref", u"A2:A4");

    assertXPath(pDoc, "//x:worksheet/x:autoFilter/x:sortState/x:sortCondition", "customList",
                u"Sunday,Monday,Tuesday,Wednesday,Thursday,Friday,Saturday");
}

CPPUNIT_TEST_FIXTURE(ScExportTest2, testTdf95640_xlsx_to_xlsx)
{
    // XLSX Roundtripping sort options with custom sort list - note
    // that compared to ODS source documents above, here we _actually_
    // can use custom lists (beyond the global user defines), like
    // low, medium, high
    createScDoc("xlsx/tdf95640.xlsx");

    save(TestFilter::XLSX);
    xmlDocUniquePtr pDoc = parseExport(u"xl/worksheets/sheet1.xml"_ustr);

    assertXPath(pDoc, "//x:worksheet/x:autoFilter", "ref", u"A1:B4");

    assertXPath(pDoc, "//x:worksheet/x:autoFilter/x:sortState/x:sortCondition", "ref", u"A2:A4");

    assertXPath(pDoc, "//x:worksheet/x:autoFilter/x:sortState/x:sortCondition", "customList",
                u"Low,Medium,High");
}

CPPUNIT_TEST_FIXTURE(ScExportTest2, testSortConditionRef)
{
    // Ascending sortCondition reference detected wrong without fix.
    // - Expected: B3:B2
    // - Actual  : A3:A2
    // - In <>, attribute 'ref' of '//x:worksheet/x:autoFilter/x:sortState/x:sortCondition' incorrect value.
    createScDoc("xlsx/sortconditionref.xlsx");

    save(TestFilter::XLSX);
    xmlDocUniquePtr pDoc = parseExport(u"xl/worksheets/sheet1.xml"_ustr);

    assertXPath(pDoc, "//x:worksheet/x:autoFilter", "ref", u"B2");
    assertXPath(pDoc, "//x:worksheet/x:autoFilter/x:sortState/x:sortCondition", "ref", u"B3:B2");
}

CPPUNIT_TEST_FIXTURE(ScExportTest2, testSortConditionRef2)
{
    // Ascending sortCondition reference detected wrong without fix.
    //- Expected: A11:A300
    //- Actual  : J11:J300
    //- In <>, attribute 'ref' of '//x:worksheet/x:autoFilter/x:sortState/x:sortCondition' incorrect value.
    createScDoc("xlsx/sortconditionref2.xlsx");
    save(TestFilter::XLSX);
    xmlDocUniquePtr pDoc = parseExport(u"xl/worksheets/sheet1.xml"_ustr);

    assertXPath(pDoc, "//x:worksheet/x:autoFilter/x:sortState/x:sortCondition", "ref", u"A11:A300");
}

CPPUNIT_TEST_FIXTURE(ScExportTest2, testDateAutofilterXLSX)
{
    // XLSX Roundtripping autofilter with date list
    createScDoc("xlsx/dateAutofilter.xlsx");

    save(TestFilter::XLSX);
    xmlDocUniquePtr pDoc = parseExport(u"xl/worksheets/sheet1.xml"_ustr);
    CPPUNIT_ASSERT(pDoc);

    assertXPath(pDoc, "//x:autoFilter", "ref", u"A1:B4");
    assertXPath(pDoc, "//x:autoFilter/x:filterColumn/x:filters/x:dateGroupItem[1]", "day", u"02");
    assertXPath(pDoc, "//x:autoFilter/x:filterColumn/x:filters/x:dateGroupItem[1]", "month", u"03");
    assertXPath(pDoc, "//x:autoFilter/x:filterColumn/x:filters/x:dateGroupItem[1]", "year",
                u"2017");
    assertXPath(pDoc, "//x:autoFilter/x:filterColumn/x:filters/x:dateGroupItem[1]",
                "dateTimeGrouping", u"day");

    assertXPath(pDoc, "//x:autoFilter/x:filterColumn/x:filters/x:dateGroupItem[2]", "day", u"01");
    assertXPath(pDoc, "//x:autoFilter/x:filterColumn/x:filters/x:dateGroupItem[2]", "month", u"10");
    assertXPath(pDoc, "//x:autoFilter/x:filterColumn/x:filters/x:dateGroupItem[2]", "year",
                u"2014");
    assertXPath(pDoc, "//x:autoFilter/x:filterColumn/x:filters/x:dateGroupItem[2]",
                "dateTimeGrouping", u"day");
}

CPPUNIT_TEST_FIXTURE(ScExportTest2, testDateAutofilterODS)
{
    createScDoc("ods/tdf142231.ods");

    save(TestFilter::ODS);
    xmlDocUniquePtr pDoc = parseExport(u"content.xml"_ustr);
    CPPUNIT_ASSERT(pDoc);

    assertXPath(pDoc, "//table:filter/table:filter-and/table:filter-condition[1]", "value",
                u"Calc");
    assertXPath(pDoc, "//table:filter/table:filter-and/table:filter-condition[2]", "value",
                u"2021-05-04");
}

CPPUNIT_TEST_FIXTURE(ScExportTest2, testAutofilterColorsODF)
{
    createScDoc("ods/autofilter-colors.ods");

    save(TestFilter::ODS);
    xmlDocUniquePtr pDoc = parseExport(u"content.xml"_ustr);
    CPPUNIT_ASSERT(pDoc);

    assertXPath(pDoc,
                "//table:database-ranges/table:database-range[1]/table:filter/table:filter-and/"
                "table:filter-condition[1]",
                "value", u"#e8f2a1");
    assertXPath(pDoc,
                "//table:database-ranges/table:database-range[1]/table:filter/table:filter-and/"
                "table:filter-condition[1][@loext:data-type='background-color']");
    assertXPath(pDoc,
                "//table:database-ranges/table:database-range[1]/table:filter/table:filter-and/"
                "table:filter-condition[2]",
                "value", u"#3465a4");
    assertXPath(pDoc, "//table:database-ranges/table:database-range[1]/table:filter/"
                      "table:filter-and/table:filter-condition[2][@loext:data-type='text-color']");

    // tdf#142965 Check "none" value when automatic text color / no fill was selected
    assertXPath(pDoc, "//table:database-ranges/table:database-range[2]/table:filter/"
                      "table:filter-and/"
                      "table:filter-condition[1][@loext:data-type='background-color']");
    assertXPath(pDoc,
                "//table:database-ranges/table:database-range[2]/table:filter/table:filter-and/"
                "table:filter-condition[1]",
                "value", u"transparent");
    assertXPath(pDoc, "//table:database-ranges/table:database-range[3]/table:filter/"
                      "table:filter-and/table:filter-condition[1][@loext:data-type='text-color']");
    assertXPath(pDoc,
                "//table:database-ranges/table:database-range[3]/table:filter/table:filter-and/"
                "table:filter-condition[1]",
                "value", u"window-font-color");
}

CPPUNIT_TEST_FIXTURE(ScExportTest2, testAutofilterColorsOOXML)
{
    {
        createScDoc("xlsx/autofilter-colors.xlsx");
        save(TestFilter::XLSX);
        xmlDocUniquePtr pTable1 = parseExport(u"xl/tables/table1.xml"_ustr);
        CPPUNIT_ASSERT(pTable1);
        sal_Int32 nDxfId
            = getXPath(pTable1, "/x:table/x:autoFilter/x:filterColumn/x:colorFilter", "dxfId")
                  .toInt32()
              + 1;

        xmlDocUniquePtr pStyles = parseExport(u"xl/styles.xml"_ustr);
        CPPUNIT_ASSERT(pStyles);
        OString sDxfXPath("/x:styleSheet/x:dxfs/x:dxf[" + OString::number(nDxfId)
                          + "]/x:fill/x:patternFill/x:fgColor");
        assertXPath(pStyles, sDxfXPath, "rgb", u"FFFFD7D7");
    }

    {
        createScDoc("xlsx/autofilter-colors-fg.xlsx");
        save(TestFilter::XLSX);
        xmlDocUniquePtr pTable1 = parseExport(u"xl/tables/table1.xml"_ustr);
        CPPUNIT_ASSERT(pTable1);
        sal_Int32 nDxfId
            = getXPath(pTable1, "/x:table/x:autoFilter/x:filterColumn/x:colorFilter", "dxfId")
                  .toInt32()
              + 1;

        xmlDocUniquePtr pStyles = parseExport(u"xl/styles.xml"_ustr);
        CPPUNIT_ASSERT(pStyles);
        OString sDxfXPath("/x:styleSheet/x:dxfs/x:dxf[" + OString::number(nDxfId)
                          + "]/x:fill/x:patternFill/x:fgColor");
        assertXPath(pStyles, sDxfXPath, "rgb", u"FF3465A4");
    }
}

CPPUNIT_TEST_FIXTURE(ScExportTest2, testColorFilterDxfCompleteXLSX)
{
    // Add color filters for attributes no cell in a table has
    createScDoc();
    ScDocument* pDocument = getScDoc();
    pDocument->SetString(ScAddress(0, 0, 0), u"Name"_ustr);
    pDocument->SetString(ScAddress(1, 0, 0), u"Value"_ustr);
    for (SCROW nRow = 1; nRow < 4; ++nRow)
    {
        pDocument->SetString(ScAddress(0, nRow, 0), OUString("Item" + OUString::number(nRow)));
        pDocument->SetValue(ScAddress(1, nRow, 0), nRow);
    }
    auto pTable = std::make_unique<ScDBData>(u"Table1"_ustr, 0, 0, 0, 1, 3);
    ScQueryParam aParam;
    pTable->GetQueryParam(aParam);
    ScQueryEntry& rTextColorEntry = aParam.GetEntry(0);
    rTextColorEntry.bDoQuery = true;
    rTextColorEntry.nField = 0;
    rTextColorEntry.SetQueryByTextColor(Color(0x3465A4));
    ScQueryEntry& rBackgroundColorEntry = aParam.GetEntry(1);
    rBackgroundColorEntry.bDoQuery = true;
    rBackgroundColorEntry.nField = 1;
    rBackgroundColorEntry.SetQueryByBackgroundColor(Color(0xF4B084));
    pTable->SetQueryParam(aParam);
    CPPUNIT_ASSERT(pDocument->GetDBCollection()->getNamedDBs().insert(std::move(pTable)));

    save(TestFilter::XLSX);
    xmlDocUniquePtr pTableXml = parseExport(u"xl/tables/table1.xml"_ustr);
    CPPUNIT_ASSERT(pTableXml);
    xmlDocUniquePtr pStyles = parseExport(u"xl/styles.xml"_ustr);
    CPPUNIT_ASSERT(pStyles);

    const OString sTextColorFilterPath
        = "/x:table/x:autoFilter/x:filterColumn[@colId='0']/x:colorFilter"_ostr;
    const OString sBackgroundColorFilterPath
        = "/x:table/x:autoFilter/x:filterColumn[@colId='1']/x:colorFilter"_ostr;
    const OString aDxfPath = "/x:styleSheet/x:dxfs/x:dxf"_ostr;
    const OString aFillColorPath = "/x:fill/x:patternFill/x:fgColor"_ostr;

    // The DxfId (differential formatting record index) referenced by the
    // filter must exist among the differential formatting records
    assertXPath(pTableXml, sTextColorFilterPath, "cellColor", u"0");
    sal_Int32 nDxfId = getXPath(pTableXml, sTextColorFilterPath, "dxfId").toInt32() + 1;
    assertXPath(pStyles, aDxfPath + "[" + OString::number(nDxfId) + "]" + aFillColorPath, "rgb",
                u"FF3465A4");

    assertXPath(pTableXml, sBackgroundColorFilterPath, "cellColor", u"1");
    nDxfId = getXPath(pTableXml, sBackgroundColorFilterPath, "dxfId").toInt32() + 1;
    assertXPath(pStyles, aDxfPath + "[" + OString::number(nDxfId) + "]" + aFillColorPath, "rgb",
                u"FFF4B084");
}

CPPUNIT_TEST_FIXTURE(ScExportTest2, testColorFilterFromFileDxfCompleteXLSX)
{
    // The table in the file has a font color filter and a background color filter, and no cell
    // of the table has either color. After a roundtrip each filter refers to a dxf that exists
    // in styles.xml, and the entry has the correct color.
    createScDoc("xlsx/color-filters-unused-colors.xlsx");
    save(TestFilter::XLSX);
    xmlDocUniquePtr pTableXml = parseExport(u"xl/tables/table1.xml"_ustr);
    CPPUNIT_ASSERT(pTableXml);
    xmlDocUniquePtr pStyles = parseExport(u"xl/styles.xml"_ustr);
    CPPUNIT_ASSERT(pStyles);

    const OString aTextColorFilterPath
        = "/x:table/x:autoFilter/x:filterColumn[@colId='0']/x:colorFilter"_ostr;
    const OString aBackgroundColorFilterPath
        = "/x:table/x:autoFilter/x:filterColumn[@colId='1']/x:colorFilter"_ostr;
    const OString aDxfPath = "/x:styleSheet/x:dxfs/x:dxf"_ostr;
    const OString aFillColorPath = "/x:fill/x:patternFill/x:fgColor"_ostr;

    assertXPath(pTableXml, aTextColorFilterPath, "cellColor", u"0");
    sal_Int32 nDxfId = getXPath(pTableXml, aTextColorFilterPath, "dxfId").toInt32() + 1;
    assertXPath(pStyles, aDxfPath + "[" + OString::number(nDxfId) + "]" + aFillColorPath, "rgb",
                u"FFFFC000");

    assertXPath(pTableXml, aBackgroundColorFilterPath, "cellColor", u"1");
    nDxfId = getXPath(pTableXml, aBackgroundColorFilterPath, "dxfId").toInt32() + 1;
    assertXPath(pStyles, aDxfPath + "[" + OString::number(nDxfId) + "]" + aFillColorPath, "rgb",
                u"FF00B050");
}

CPPUNIT_TEST_FIXTURE(ScExportTest2, testAutofilterTop10XLSX)
{
    createScDoc("xlsx/tdf143068_top10filter.xlsx");

    save(TestFilter::XLSX);
    xmlDocUniquePtr pDoc = parseExport(u"xl/worksheets/sheet1.xml"_ustr);
    CPPUNIT_ASSERT(pDoc);
    assertXPath(pDoc, "//x:autoFilter/x:filterColumn", "colId", u"0");
    assertXPath(pDoc, "//x:autoFilter/x:filterColumn/x:top10", "val", u"4");
}

CPPUNIT_TEST_FIXTURE(ScExportTest2, testAutofilterColButton)
{
    // Without fix it will fail
    // - Expression: !xmlGetProp(pXmlNode, BAD_CAST(rAttribute.getStr()))
    // - In <>, XPath '//x:autoFilter/x:filterColumn' unexpected 'hiddenButton' attribute
    createScDoc("ods/autofilter-colbutton.ods");

    save(TestFilter::XLSX);
    xmlDocUniquePtr pDoc = parseExport(u"xl/worksheets/sheet1.xml"_ustr);
    CPPUNIT_ASSERT(pDoc);
    assertXPathNoAttribute(pDoc, "//x:autoFilter/x:filterColumn", "hiddenButton");
}

CPPUNIT_TEST_FIXTURE(ScExportTest2, testTdf88657ODS)
{
    createScDoc("ods/tdf88657.ods");

    save(TestFilter::ODS);
    xmlDocUniquePtr pDoc = parseExport(u"styles.xml"_ustr);
    CPPUNIT_ASSERT(pDoc);

    assertXPath(pDoc, "//number:fraction", "min-denominator-digits", u"3");
}

CPPUNIT_TEST_FIXTURE(ScExportTest2, testTdf41722)
{
    createScDoc("xlsx/tdf41722.xlsx");

    save(TestFilter::XLSX);
    xmlDocUniquePtr pDoc = parseExport(u"xl/worksheets/sheet1.xml"_ustr);
    CPPUNIT_ASSERT(pDoc);

    assertXPath(pDoc, "//x:conditionalFormatting/x:cfRule[1]", "operator", u"containsText");
    assertXPath(pDoc, "//x:conditionalFormatting/x:cfRule[2]", "operator", u"containsText");
    assertXPath(pDoc, "//x:conditionalFormatting/x:cfRule[3]", "operator", u"containsText");
}

CPPUNIT_TEST_FIXTURE(ScExportTest2, testTdf113621)
{
    createScDoc("xlsx/tdf113621.xlsx");

    save(TestFilter::XLSX);
    xmlDocUniquePtr pDoc = parseExport(u"xl/worksheets/sheet1.xml"_ustr);
    CPPUNIT_ASSERT(pDoc);

    assertXPath(pDoc, "//x:conditionalFormatting", "sqref", u"A1:A1048576");
}

CPPUNIT_TEST_FIXTURE(ScExportTest2, testEscapeCharInNumberFormatXLSX)
{
    createScDoc("xlsx/tdf81939.xlsx");

    save(TestFilter::XLSX);
    xmlDocUniquePtr pDoc = parseExport(u"xl/styles.xml"_ustr);
    CPPUNIT_ASSERT(pDoc);

    assertXPath(pDoc, "/x:styleSheet/x:numFmts/x:numFmt[2]", "formatCode",
                u"00\\ 00\\ 00\\ 00\\ 00");
    assertXPath(pDoc, "/x:styleSheet/x:numFmts/x:numFmt[3]", "formatCode",
                u"00\\.00\\.00\\.000\\.0"); // tdf#81939
    // "_-* #,##0\ _€_-;\-* #,##0\ _€_-;_-* "- "_€_-;_-@_-" // tdf#81222
    OUString rFormatStrExpected(u"_-* #,##0\\ _€_-;\\-* #,##0\\ _€_-;_-* \"- \"_€_-;_-@_-"_ustr);
    assertXPath(pDoc, "/x:styleSheet/x:numFmts/x:numFmt[4]", "formatCode", rFormatStrExpected);
    // "_-* #,##0" €"_-;\-* #,##0" €"_-;_-* "- €"_-;_-@_-");
    rFormatStrExpected = u"_-* #,##0\" €\"_-;\\-* #,##0\" €\"_-;_-* \"- €\"_-;_-@_-"_ustr;
    assertXPath(pDoc, "/x:styleSheet/x:numFmts/x:numFmt[5]", "formatCode", rFormatStrExpected);
    // remove escape char in fraction
    assertXPath(pDoc, "/x:styleSheet/x:numFmts/x:numFmt[6]", "formatCode",
                u"# ?/?;[RED]\\-# #/#####");
}

CPPUNIT_TEST_FIXTURE(ScExportTest2, testNatNumInNumberFormatXLSX)
{
    createScDoc("ods/tdf79398_NatNum5.ods");

    save(TestFilter::XLSX);
    xmlDocUniquePtr pDoc = parseExport(u"xl/styles.xml"_ustr);
    CPPUNIT_ASSERT(pDoc);

    assertXPath(pDoc, "/x:styleSheet/x:numFmts/x:numFmt[3]", "formatCode",
                u"[DBNum2][$-804]General;[RED][DBNum2][$-804]General");
}

CPPUNIT_TEST_FIXTURE(ScExportTest2, testExponentWithoutSignFormatXLSX)
{
    createScDoc("ods/tdf102370_ExponentWithoutSign.ods");
    saveAndReload(TestFilter::XLSX);

    saveAndReload(TestFilter::ODS);

    ScDocument* pDoc = getScDoc();
    sal_uInt32 nNumberFormat = pDoc->GetNumberFormat(0, 0, 0);
    const SvNumberformat* pNumberFormat = pDoc->GetFormatTable()->GetEntry(nNumberFormat);
    const OUString& rFormatStr = pNumberFormat->GetFormatstring();

    CPPUNIT_ASSERT_EQUAL_MESSAGE("Number format lost exponent without sign during Excel export",
                                 u"0.00E0"_ustr, rFormatStr);
}

CPPUNIT_TEST_FIXTURE(ScExportTest2, testExtendedLCIDXLSX)
{
    createScDoc("ods/tdf36038_ExtendedLCID.ods");

    saveAndReload(TestFilter::XLSX);
    xmlDocUniquePtr pDocXml = parseExport(u"xl/styles.xml"_ustr);
    CPPUNIT_ASSERT(pDocXml);
    // Check export
    assertXPath(pDocXml, "/x:styleSheet/x:numFmts/x:numFmt[2]", "formatCode",
                u"[$-107041E]dd\\-mm\\-yyyy");
    assertXPath(pDocXml, "/x:styleSheet/x:numFmts/x:numFmt[3]", "formatCode",
                u"[$-D07041E]dd\\-mm\\-yyyy");
    assertXPath(pDocXml, "/x:styleSheet/x:numFmts/x:numFmt[4]", "formatCode",
                u"[$-1030411]dd\\-mm\\-ee");
    assertXPath(pDocXml, "/x:styleSheet/x:numFmts/x:numFmt[5]", "formatCode",
                u"[$-1B030411]dd\\-mm\\-ee");
    assertXPath(pDocXml, "/x:styleSheet/x:numFmts/x:numFmt[6]", "formatCode",
                u"[$-108040D]dd\\-mm\\-yyyy");
    assertXPath(pDocXml, "/x:styleSheet/x:numFmts/x:numFmt[7]", "formatCode",
                u"[$-108040D]dd\\-mm\\-yyyy");
    assertXPath(pDocXml, "/x:styleSheet/x:numFmts/x:numFmt[8]", "formatCode",
                u"[$-1060401]dd\\-mm\\-yyyy");

    // Check import
    ScDocument* pDoc = getScDoc();
    SvNumberFormatter* pNumFormatter = pDoc->GetFormatTable();
    const OUString aLang[5]
        = { u"[$-41E]"_ustr, u"[$-411]"_ustr, u"[$-40D]"_ustr, u"[$-401]"_ustr, u"[$-500]"_ustr };
    const OUString aCalendar[5]
        = { u"[~buddhist]DD-MM-YYYY"_ustr, u"DD-MM-EE"_ustr, u"[~jewish]DD-MM-YYYY"_ustr,
            u"[~hijri]DD-MM-YYYY"_ustr, u"[~dangi]YYYY/MM/DD"_ustr };
    // Note: ja-JP Gengou calendar is an implicit secondary (non-gregorian)
    // calendar, the explicit [~gengou] calendar modifier does not need to be
    // present, the E and EE keywords are used instead of YY and YYYY.
    for (sal_Int16 nCol = 1; nCol <= 2; nCol++)
    {
        for (sal_Int16 nRow = 1; nRow <= 4; nRow++)
        {
            sal_uInt32 nNumberFormat = pDoc->GetNumberFormat(nCol, nRow, 0);
            const SvNumberformat* pNumberFormat = pNumFormatter->GetEntry(nNumberFormat);
            const OUString& rFormatStr = pNumberFormat->GetFormatstring();
            const OUString aExpectedFormatStr
                = aLang[nRow - 1] + ((nCol == 2 && nRow != 3) ? u"[NatNum1]"_ustr : OUString())
                  + aCalendar[nRow - 1];

            CPPUNIT_ASSERT_EQUAL_MESSAGE("Number format lost extended LCID during Excel export",
                                         aExpectedFormatStr, rFormatStr);
        }
    }
}

CPPUNIT_TEST_FIXTURE(ScExportTest2, testHiddenRepeatedRowsODS)
{
    createScDoc();

    {
        ScDocument* pDoc = getScDoc();
        pDoc->SetRowHidden(0, 20, 0, true);
    }

    saveAndReload(TestFilter::ODS);
    ScDocument* pDoc = getScDoc();
    SCROW nFirstRow = 0;
    SCROW nLastRow = 0;
    bool bHidden = pDoc->RowHidden(0, 0, &nFirstRow, &nLastRow);
    CPPUNIT_ASSERT(bHidden);
    CPPUNIT_ASSERT_EQUAL(SCROW(0), nFirstRow);
    CPPUNIT_ASSERT_EQUAL(SCROW(20), nLastRow);
}

CPPUNIT_TEST_FIXTURE(ScExportTest2, testHyperlinkTargetFrameODS)
{
    createScDoc("ods/hyperlink_frame.ods");

    ScDocument* pDoc = getScDoc();
    const EditTextObject* pEditText = pDoc->GetEditText(ScAddress(2, 5, 0));
    CPPUNIT_ASSERT(pEditText);

    const SvxFieldData* pData = pEditText->GetFieldData(0, 0, text::textfield::Type::URL);
    CPPUNIT_ASSERT_MESSAGE("Failed to get the URL data.", pData);
    CPPUNIT_ASSERT_EQUAL_MESSAGE("Failed to get the URL data.", text::textfield::Type::URL,
                                 pData->GetClassId());

    const SvxURLField* pURLData = static_cast<const SvxURLField*>(pData);
    OUString aTargetFrame = pURLData->GetTargetFrame();
    CPPUNIT_ASSERT_EQUAL(u"_blank"_ustr, aTargetFrame);

    save(TestFilter::ODS);
    xmlDocUniquePtr pDocXml = parseExport(u"content.xml"_ustr);
    CPPUNIT_ASSERT(pDocXml);
    OUString aTargetFrameExport
        = getXPath(pDocXml,
                   "/office:document-content/office:body/office:spreadsheet/table:table/"
                   "table:table-row[2]/table:table-cell[2]/text:p/text:a",
                   "target-frame-name");
    CPPUNIT_ASSERT_EQUAL(u"_blank"_ustr, aTargetFrameExport);
}

CPPUNIT_TEST_FIXTURE(ScExportTest2, testTdf173709HyperlinkTitleODS)
{
    // Given a cell with a hyperlink that has an office:title:
    createScDoc("fods/tdf173709-hyperlink-title.fods");

    // Then the URL field has the title after import:
    ScDocument* pDoc = getScDoc();
    const EditTextObject* pEditText = pDoc->GetEditText(ScAddress(0, 0, 0));
    CPPUNIT_ASSERT(pEditText);
    auto pURLData = dynamic_cast<const SvxURLField*>(
        pEditText->GetFieldData(0, 0, text::textfield::Type::URL));
    CPPUNIT_ASSERT(pURLData);
    // Without the accompanying fix in place, this test would have failed, the title was not
    // imported.
    CPPUNIT_ASSERT_EQUAL(u"Example site"_ustr, pURLData->GetTitle());

    // And the title is written back on export:
    save(TestFilter::ODS);
    xmlDocUniquePtr pDocXml = parseExport(u"content.xml"_ustr);
    CPPUNIT_ASSERT(pDocXml);
    assertXPath(pDocXml,
                "/office:document-content/office:body/office:spreadsheet/table:table/"
                "table:table-row[1]/table:table-cell[1]/text:p/text:a",
                "title", u"Example site");
}

CPPUNIT_TEST_FIXTURE(ScExportTest2, testOpenDocumentAsReadOnly)
{
    cpo::uno::Sequence<beans::PropertyValue> aParams
        = { comphelper::makePropertyValue(u"Silent"_ustr, true) };

    loadWithParams(createFileURL(u"xlsx/open-as-read-only.xlsx"), aParams);
    ScDocShell* pDocSh = getScDocShell();
    CPPUNIT_ASSERT(pDocSh->IsSecurityOptOpenReadOnly());

    save(TestFilter::XLSX);
    loadWithParams(maTempFile.GetURL(), aParams);

    pDocSh = getScDocShell();
    CPPUNIT_ASSERT(pDocSh->IsSecurityOptOpenReadOnly());
}

CPPUNIT_TEST_FIXTURE(ScExportTest2, testKeepSettingsOfBlankRows)
{
    createScDoc("xlsx/tdf41425.xlsx");

    save(TestFilter::XLSX);
    xmlDocUniquePtr pSheet = parseExport(u"xl/worksheets/sheet1.xml"_ustr);
    CPPUNIT_ASSERT(pSheet);

    // saved blank row with not default setting in A2
    assertXPath(pSheet, "/x:worksheet/x:sheetData/x:row", 2);
}

CPPUNIT_TEST_FIXTURE(ScExportTest2, testTdf133595)
{
    createScDoc("xlsx/tdf133595.xlsx");

    save(TestFilter::XLSX);
    xmlDocUniquePtr pSheet = parseExport(u"xl/worksheets/sheet1.xml"_ustr);
    CPPUNIT_ASSERT(pSheet);

    // without the fix in place, mc:AlternateContent would have been added to sheet1
    assertXPath(pSheet, "/x:worksheet/mc:AlternateContent", 0);
}

CPPUNIT_TEST_FIXTURE(ScExportTest2, testTdf134769)
{
    createScDoc("xlsx/tdf134769.xlsx");

    save(TestFilter::XLSX);
    xmlDocUniquePtr pSheet = parseExport(u"xl/worksheets/sheet1.xml"_ustr);
    CPPUNIT_ASSERT(pSheet);

    // without the fix in place, the legacyDrawing would have been exported after the checkbox
    // and Excel would have claimed the document is corrupted
    // Use their ids to check the order
    assertXPath(pSheet, "/x:worksheet/x:drawing", "id", u"rId2");
    assertXPath(pSheet, "/x:worksheet/x:legacyDrawing", "id", u"rId3");
    assertXPath(pSheet,
                "/x:worksheet/mc:AlternateContent/mc:Choice/x:controls/"
                "mc:AlternateContent/mc:Choice/x:control",
                "id", u"rId4");
}

CPPUNIT_TEST_FIXTURE(ScExportTest2, testTdf106181)
{
    createScDoc("ods/tdf106181.ods");

    save(TestFilter::XLSX);
    xmlDocUniquePtr pSheet = parseExport(u"xl/worksheets/sheet1.xml"_ustr);
    CPPUNIT_ASSERT(pSheet);

    assertXPath(pSheet,
                "/x:worksheet/mc:AlternateContent/mc:Choice/x:controls/"
                "mc:AlternateContent/mc:Choice/x:control",
                "name", u"Check Box");
    assertXPath(pSheet,
                "/x:worksheet/mc:AlternateContent/mc:Choice/x:controls/"
                "mc:AlternateContent/mc:Choice/x:control/x:controlPr",
                "altText", u"Check Box 1");

    xmlDocUniquePtr pDrawing = parseExport(u"xl/drawings/drawing1.xml"_ustr);
    CPPUNIT_ASSERT(pDrawing);

    assertXPath(
        pDrawing,
        "/xdr:wsDr/mc:AlternateContent/mc:Choice/xdr:twoCellAnchor/xdr:sp/xdr:nvSpPr/xdr:cNvPr",
        "name", u"Check Box 1");
    assertXPath(
        pDrawing,
        "/xdr:wsDr/mc:AlternateContent/mc:Choice/xdr:twoCellAnchor/xdr:sp/xdr:nvSpPr/xdr:cNvPr",
        "descr", u"Check Box");
    assertXPath(
        pDrawing,
        "/xdr:wsDr/mc:AlternateContent/mc:Choice/xdr:twoCellAnchor/xdr:sp/xdr:nvSpPr/xdr:cNvPr",
        "hidden", u"1");

    xmlDocUniquePtr pVmlDrawing = parseExport(u"xl/drawings/vmlDrawing1.vml"_ustr);
    CPPUNIT_ASSERT(pVmlDrawing);
    assertXPathContent(pVmlDrawing, "//xx:ClientData/xx:FmlaLink", u"$D$9");
}

CPPUNIT_TEST_FIXTURE(ScExportTest2, testDoubleCheckbox)
{
    createScDoc("ods/tdf106181.ods");
    save(TestFilter::XLSX);

    xmlDocUniquePtr pDrawing = parseExport(u"xl/drawings/drawing1.xml"_ustr);
    CPPUNIT_ASSERT(pDrawing);

    assertXPath(
        pDrawing,
        "/xdr:wsDr/mc:AlternateContent/mc:Choice/xdr:twoCellAnchor/xdr:sp/xdr:nvSpPr/xdr:cNvPr",
        "hidden", u"1");
    OUString aDrawSpid
        = getXPath(pDrawing,
                   "/xdr:wsDr/mc:AlternateContent/mc:Choice/xdr:twoCellAnchor/xdr:sp/xdr:nvSpPr/"
                   "xdr:cNvPr/a:extLst/a:ext/a14:compatExt",
                   "spid");

    CPPUNIT_ASSERT(!aDrawSpid.isEmpty());

    xmlDocUniquePtr pVmlDrawing = parseExport(u"xl/drawings/vmlDrawing1.vml"_ustr);
    CPPUNIT_ASSERT(pVmlDrawing);

    const OUString aVmlSpid = getXPath(pVmlDrawing, "//v:shape", "spid");
    CPPUNIT_ASSERT_EQUAL(aDrawSpid, aVmlSpid);
}

CPPUNIT_TEST_FIXTURE(ScExportTest2, testTdf145057)
{
    createScDoc("xlsx/tdf145057.xlsx");

    save(TestFilter::XLSX);
    xmlDocUniquePtr pDoc = parseExport(u"xl/tables/table1.xml"_ustr);
    CPPUNIT_ASSERT(pDoc);

    assertXPath(pDoc, "//x:colorFilter", "dxfId", u"1");
}

CPPUNIT_TEST_FIXTURE(ScExportTest2, testTdf105272)
{
    createScDoc("xlsx/tdf105272.xlsx");
    saveAndReload(TestFilter::XLSX);
    ScDocument* pDoc = getScDoc();
    //without the fix in place,it would fail
    //Expected: Table1[@Total]/Table1[@['# Athletes]]
    //Actual  : table1[@total]/table1[@['# athletes]]
    // The UI shows MSO's [@Col] shorthand for [[#This Row],[Col]], bracketing the column
    // only where its name carries an escape.

    CPPUNIT_ASSERT_EQUAL_MESSAGE(
        "Wrong formula", u"=Table1[@Total]/Table1[@['# Athletes]]"_ustr,
        pDoc->GetFormula(7, 3, 0));
}

CPPUNIT_TEST_FIXTURE(ScExportTest2, testTdf118990)
{
    createScDoc("xlsx/tdf118990.xlsx");
    saveAndReload(TestFilter::XLSX);
    ScDocument* pDoc = getScDoc();

    // TODO: also test A1, which contains a UNC reference to \\localhost\share\lookupsource.xlsx,
    // but currently looses "localhost" part when normalized in INetURLObject, becoming
    // file:///share/lookupsource.xlsx - which is incorrect, since it points to local filesystem
    // and not to Windows network share.

    CPPUNIT_ASSERT_EQUAL_MESSAGE(
        "Wrong Windows share (using host IP) URL in A2",
        u"=VLOOKUP(B1,'file://192.168.1.1/share/lookupsource.xlsx'#$Sheet1.A1:B5,2)"_ustr,
        pDoc->GetFormula(0, 1, 0));

    CPPUNIT_ASSERT_EQUAL_MESSAGE(
        "Wrong Windows share (using hostname) URL in A3",
        u"=VLOOKUP(B1,'file://NETWORKHOST/share/lookupsource.xlsx'#$Sheet1.A1:B5,2)"_ustr,
        pDoc->GetFormula(0, 2, 0));
}

CPPUNIT_TEST_FIXTURE(ScExportTest2, testTdf121612)
{
    createScDoc("ods/tdf121612.ods");
    saveAndReload(TestFilter::XLSX);

    ScDocument* pDoc = getScDoc();

    // There should be a pivot table
    CPPUNIT_ASSERT(pDoc->HasPivotTable());

    // DP collection is not lost after export and has one entry
    ScDPCollection* pDPColl = pDoc->GetDPCollection();
    CPPUNIT_ASSERT(pDPColl);
    CPPUNIT_ASSERT_EQUAL(size_t(1), pDPColl->GetCount());
}

CPPUNIT_TEST_FIXTURE(ScExportTest2, testTdf112936)
{
    createScDoc("xlsx/tdf112936.xlsx");

    save(TestFilter::XLSX);
    xmlDocUniquePtr pDoc = parseExport(u"xl/pivotCache/pivotCacheDefinition1.xml"_ustr);
    CPPUNIT_ASSERT(pDoc);

    assertXPath(pDoc, "//x:pivotCacheDefinition", "recordCount", u"4");
    assertXPath(pDoc, "//x:pivotCacheDefinition", "createdVersion", u"3");
}

CPPUNIT_TEST_FIXTURE(ScExportTest2, testXltxExport)
{
    // Create new document
    createScDoc();

    // Export as template and check content type
    save(TestFilter::XLST);
    xmlDocUniquePtr pDoc = parseExport(u"[Content_Types].xml"_ustr);
    CPPUNIT_ASSERT(pDoc);
    assertXPath(pDoc, "/ContentType:Types/ContentType:Override[@PartName='/xl/workbook.xml']",
                "ContentType",
                u"application/vnd.openxmlformats-officedocument.spreadsheetml.template.main+xml");
}

CPPUNIT_TEST_FIXTURE(ScExportTest2, testTdf169072_illegalDates)
{
    // Given a document that MS Word reports as corrupt
    createScDoc("xlsx/tdf169072_illegalDates.xlsx");
    save(TestFilter::XLSX);

    // Date Years MUST be greater than 1600 and less than 10,000
    // so by dropping invalid entries, we have a document that MS Excel can now cleanly open
    xmlDocUniquePtr pXmlCore = parseExport(u"docProps/core.xml"_ustr);
    assertXPathContent(pXmlCore, "/cp:coreProperties/dcterms:created", u"9999-10-10T13:07:54Z");
    assertXPathContent(pXmlCore, "/cp:coreProperties/dcterms:modified", u"1601-01-01T13:09:08Z");
    assertXPath(pXmlCore, "/cp:coreProperties/cp:lastPrinted", 0); // was 1600-12-31T00:00:52Z
}

CPPUNIT_TEST_FIXTURE(ScExportTest2, testTdf165180_date1904)
{
    // given a hand-modified document (which added dateCompatibility="0")
    // with an earliest date of 1904 (Excel-for-mac null-date)

    // ensure en-US locale for expected date formatting
    SvtSysLocaleOptions aOptions;
    OUString sLocaleConfigString = aOptions.GetLanguageTag().getBcp47();
    aOptions.SetLocaleConfigString(u"en-US"_ustr);
    aOptions.Commit();
    comphelper::ScopeGuard g([&aOptions, &sLocaleConfigString] {
        aOptions.SetLocaleConfigString(sLocaleConfigString);
        aOptions.Commit();
    });

    createScDoc("xlsx/tdf165180_date1904.xlsx");
    saveAndReload(TestFilter::XLSX_2007);

    ScDocument* pDoc = getScDoc();
    CPPUNIT_ASSERT_EQUAL(u"Tuesday, March 1, 1904"_ustr, pDoc->GetString(0, 0, 0));

    xmlDocUniquePtr pWorkbook = parseExport(u"xl/workbook.xml"_ustr);
    // dateCompatibility is ignored: make sure that date1904=true is round-tripped
    assertXPath(pWorkbook, "/x:workbook/x:workbookPr", "date1904", u"true");

    createScDoc("xlsx/tdf165180_date1904.xlsx");
    saveAndReload(TestFilter::XLSX);

    pDoc = getScDoc();
    CPPUNIT_ASSERT_EQUAL(u"Tuesday, March 1, 1904"_ustr, pDoc->GetString(0, 0, 0));

    pWorkbook = parseExport(u"xl/workbook.xml"_ustr);
    // dateCompatibility is ignored: make sure that date1904=true is round-tripped
    assertXPath(pWorkbook, "/x:workbook/x:workbookPr", "date1904", u"true");
}

CPPUNIT_TEST_FIXTURE(ScExportTest2, testPivotCacheAfterExportXLSX)
{
    createScDoc("ods/numgroup_example.ods");

    // export only
    save(TestFilter::XLSX);

    ScDocument* pDoc = getScDoc();
    CPPUNIT_ASSERT(pDoc->HasPivotTable());

    // Two pivot tables
    ScDPCollection* pDPColl = pDoc->GetDPCollection();
    CPPUNIT_ASSERT(pDPColl);
    CPPUNIT_ASSERT_EQUAL(size_t(2), pDPColl->GetCount());

    // One cache
    ScDPCollection::SheetCaches& rSheetCaches = pDPColl->GetSheetCaches();
    CPPUNIT_ASSERT_EQUAL(static_cast<size_t>(1), rSheetCaches.size());
    const ScDPCache* pCache = rSheetCaches.getExistingCache(ScRange(0, 0, 0, 3, 30, 0));
    CPPUNIT_ASSERT_MESSAGE("Pivot cache is expected for A1:D31 on the first sheet.", pCache);

    // See if XLSX export didn't damage group info of the 1st pivot table
    const ScDPNumGroupInfo* pInfo = pCache->GetNumGroupInfo(1);
    CPPUNIT_ASSERT_MESSAGE("No number group info :(", pInfo);
}

CPPUNIT_TEST_FIXTURE(ScExportTest2, testTdf114969XLSX)
{
    createScDoc("ods/sheet_name_with_dots.ods");

    save(TestFilter::XLSX);
    xmlDocUniquePtr pDoc = parseExport(u"xl/worksheets/sheet1.xml"_ustr);
    CPPUNIT_ASSERT(pDoc);
    assertXPath(pDoc, "/x:worksheet/x:hyperlinks/x:hyperlink[1]", "location", u"'1.1.1.1'!C1");
    assertXPath(pDoc, "/x:worksheet/x:hyperlinks/x:hyperlink[2]", "location", u"'1.1.1.1'!C2");

    // tdf#165180: should be recognizable as a 2007 XLSX format when saved
    save(TestFilter::XLSX_2007);
    xmlDocUniquePtr pWorkbook = parseExport(u"xl/workbook.xml"_ustr);
    // lowestEdited = 4 needs to be output in order to be detected as a 2007 ECMA_376_1ST_EDITION
    assertXPath(pWorkbook, "/x:workbook/x:fileVersion", "lowestEdited", u"4");
}

CPPUNIT_TEST_FIXTURE(ScExportTest2, testTdf115192XLSX)
{
    createScDoc("xlsx/test_115192.xlsx");

    save(TestFilter::XLSX);
    xmlDocUniquePtr pDoc = parseExport(u"xl/drawings/_rels/drawing1.xml.rels"_ustr);
    CPPUNIT_ASSERT(pDoc);
    assertXPath(pDoc, "/rels:Relationships/rels:Relationship[@Id='rId1']", "TargetMode",
                u"External");
    assertXPathNoAttribute(pDoc, "/rels:Relationships/rels:Relationship[@Id='rId2']", "TargetMode");
    assertXPath(pDoc, "/rels:Relationships/rels:Relationship[@Id='rId3']", "TargetMode",
                u"External");
}

CPPUNIT_TEST_FIXTURE(ScExportTest2, testTdf142764)
{
    createScDoc("ods/tdf142764.ods");

    save(TestFilter::XLSX);
    xmlDocUniquePtr pSheet = parseExport(u"xl/worksheets/sheet1.xml"_ustr);
    CPPUNIT_ASSERT(pSheet);

    assertXPath(pSheet, "/x:worksheet/x:headerFooter", "differentOddEven", u"true");
    assertXPath(pSheet, "/x:worksheet/x:headerFooter", "differentFirst", u"true");
}

CPPUNIT_TEST_FIXTURE(ScExportTest2, testTdf91634XLSX)
{
    createScDoc("xlsx/image_hyperlink.xlsx");
    save(TestFilter::XLSX);

    xmlDocUniquePtr pDoc = parseExport(u"xl/drawings/drawing1.xml"_ustr);
    CPPUNIT_ASSERT(pDoc);
    assertXPath(pDoc, "/xdr:wsDr/xdr:twoCellAnchor/xdr:pic/xdr:nvPicPr/xdr:cNvPr/a:hlinkClick", 1);

    xmlDocUniquePtr pXmlRels = parseExport(u"xl/drawings/_rels/drawing1.xml.rels"_ustr);
    CPPUNIT_ASSERT(pXmlRels);
    assertXPath(pXmlRels, "/rels:Relationships/rels:Relationship[@Id='rId1']", "Target",
                u"https://www.google.com/");
    assertXPath(pXmlRels, "/rels:Relationships/rels:Relationship[@Id='rId1']", "TargetMode",
                u"External");
}

CPPUNIT_TEST_FIXTURE(ScExportTest2, testValidationCopyPaste)
{
    createScDoc("ods/validation-copypaste.ods");
    ScDocument* pDoc = getScDoc();

    // Copy B1 from src doc to clip
    ScDocument aClipDoc(SCDOCMODE_CLIP);
    ScRange aSrcRange(1, 0, 1);
    ScClipParam aClipParam(aSrcRange, false);
    ScMarkData aMark(pDoc->GetSheetLimits());
    aMark.SetMarkArea(aSrcRange);
    pDoc->CopyToClip(aClipParam, &aClipDoc, &aMark, false, false);

    // Create second document, paste B1 from clip
    createScDoc();
    pDoc = getScDoc();
    ScRange aDstRange(1, 0, 0);
    ScMarkData aMark2(pDoc->GetSheetLimits());
    aMark2.SetMarkArea(aDstRange);
    pDoc->CopyFromClip(aDstRange, aMark2, InsertDeleteFlags::ALL, nullptr, &aClipDoc);

    // save as XLSX
    save(TestFilter::XLSX);

    // check validation
    xmlDocUniquePtr pDocXml = parseExport(u"xl/worksheets/sheet1.xml"_ustr);
    CPPUNIT_ASSERT(pDocXml);
    assertXPathContent(pDocXml, "/x:worksheet/x:dataValidations/x:dataValidation/x:formula1",
                       u"#REF!");
}

CPPUNIT_TEST_FIXTURE(ScExportTest2, testTdf115159)
{
    createScDoc("xlsx/tdf115159.xlsx");

    save(TestFilter::XLSX);
    xmlDocUniquePtr pDoc = parseExport(u"xl/workbook.xml"_ustr);
    CPPUNIT_ASSERT(pDoc);

    //assert the existing OOXML built-in name is not duplicated
    assertXPath(pDoc, "/x:workbook/x:definedNames/x:definedName", 1);
}

CPPUNIT_TEST_FIXTURE(ScExportTest2, testTdf112567)
{
    // Set the system locale to Hungarian (a language with different range separator)
    SvtSysLocaleOptions aOptions;
    OUString sLocaleConfigString = aOptions.GetLanguageTag().getBcp47();
    aOptions.SetLocaleConfigString(u"hu-HU"_ustr);
    aOptions.Commit();
    comphelper::ScopeGuard g([&aOptions, &sLocaleConfigString] {
        aOptions.SetLocaleConfigString(sLocaleConfigString);
        aOptions.Commit();
    });

    createScDoc("xlsx/tdf112567.xlsx");

    save(TestFilter::XLSX);
    xmlDocUniquePtr pDoc = parseExport(u"xl/workbook.xml"_ustr);
    CPPUNIT_ASSERT(pDoc);

    //assert the existing OOXML built-in name is not duplicated
    assertXPath(pDoc, "/x:workbook/x:definedNames/x:definedName", 1);
}

CPPUNIT_TEST_FIXTURE(ScExportTest2, testTdf75702)
{
    // The problem was that line breaks were not imported.
    static constexpr OUString sA1(u"line1\nline2"_ustr);

    createScDoc("ods/tdf75702_textLineBreak.ods");
    ScDocument* pDoc = getScDoc();
    CPPUNIT_ASSERT_EQUAL_MESSAGE("load a1", sA1, pDoc->GetString(0, 0, 0));

    saveAndReload(TestFilter::ODS);
    pDoc = getScDoc();
    CPPUNIT_ASSERT_EQUAL_MESSAGE("reload a1", sA1, pDoc->GetString(0, 0, 0));

    save(TestFilter::ODS);
    xmlDocUniquePtr pContent = parseExport(u"content.xml"_ustr);
    assertXPath(pContent, "//table:table-row[1]/table:table-cell/text:p", 2);
}

CPPUNIT_TEST_FIXTURE(ScExportTest2, testTdf103829)
{
    // The problem was that tabspaces were not imported or exported at all.
    // These strings match the current implementations of CELLTYPE_EDIT and CELLTYPE_STRING.
    static constexpr OUString sA1(u"\x001Leading tab\nTHREE tabs inside: [\x001\x001\x001]"_ustr);
    static constexpr OUString sA2(u"\tLeading tab. THREE tabs inside: [\t\t\t]"_ustr);

    createScDoc("ods/tdf103829_textTab.ods");
    ScDocument* pDoc = getScDoc();
    CPPUNIT_ASSERT_EQUAL_MESSAGE("load a1", sA1, pDoc->GetString(0, 0, 0));
    CPPUNIT_ASSERT_EQUAL_MESSAGE("load a2", sA2, pDoc->GetString(0, 1, 0));

    saveAndReload(TestFilter::ODS);
    pDoc = getScDoc();
    CPPUNIT_ASSERT_EQUAL_MESSAGE("reload a1", sA1, pDoc->GetString(0, 0, 0));
    CPPUNIT_ASSERT_EQUAL_MESSAGE("reload a2", sA2, pDoc->GetString(0, 1, 0));
}

CPPUNIT_TEST_FIXTURE(ScExportTest2, testTdf122191)
{
    // Set the system locale to Hungarian
    SvtSysLocaleOptions aOptions;
    OUString sLocaleConfigString = aOptions.GetLanguageTag().getBcp47();
    aOptions.SetLocaleConfigString(u"hu-HU"_ustr);
    aOptions.Commit();
    comphelper::ScopeGuard g([&aOptions, &sLocaleConfigString] {
        aOptions.SetLocaleConfigString(sLocaleConfigString);
        aOptions.Commit();
    });

    createScDoc("xlsx/tdf122191.xlsx");

    ScDocument* pDoc = getScDoc();
    CPPUNIT_ASSERT_EQUAL(u"IGAZ"_ustr, pDoc->GetString(0, 0, 0));

    saveAndReload(TestFilter::XLSX);

    pDoc = getScDoc();
    // Without the fix in place, this test would have failed with
    // - Expected: IGAZ
    // - Actual  : BOOL00AN
    CPPUNIT_ASSERT_EQUAL(u"IGAZ"_ustr, pDoc->GetString(0, 0, 0));
}

CPPUNIT_TEST_FIXTURE(ScExportTest2, testTdf142881)
{
    createScDoc("xlsx/tdf142881.xlsx");

    save(TestFilter::XLSX);
    xmlDocUniquePtr pDrawing1 = parseExport(u"xl/drawings/drawing1.xml"_ustr);
    CPPUNIT_ASSERT(pDrawing1);

    // Verify that the shapes are rotated and positioned in the expected way
    assertXPathContent(pDrawing1, "/xdr:wsDr/xdr:twoCellAnchor[1]/xdr:from/xdr:col", u"11");
    assertXPathContent(pDrawing1, "/xdr:wsDr/xdr:twoCellAnchor[1]/xdr:from/xdr:row", u"0");
    assertXPathContent(pDrawing1, "/xdr:wsDr/xdr:twoCellAnchor[1]/xdr:to/xdr:col", u"12");
    assertXPathContent(pDrawing1, "/xdr:wsDr/xdr:twoCellAnchor[1]/xdr:to/xdr:row", u"19");

    assertXPathContent(pDrawing1, "/xdr:wsDr/xdr:twoCellAnchor[2]/xdr:from/xdr:col", u"2");
    assertXPathContent(pDrawing1, "/xdr:wsDr/xdr:twoCellAnchor[2]/xdr:from/xdr:row", u"8");
    assertXPathContent(pDrawing1, "/xdr:wsDr/xdr:twoCellAnchor[2]/xdr:to/xdr:col", u"7");
    assertXPathContent(pDrawing1, "/xdr:wsDr/xdr:twoCellAnchor[2]/xdr:to/xdr:row", u"10");

    assertXPathContent(pDrawing1, "/xdr:wsDr/xdr:twoCellAnchor[3]/xdr:from/xdr:col", u"10");
    assertXPathContent(pDrawing1, "/xdr:wsDr/xdr:twoCellAnchor[3]/xdr:from/xdr:row", u"9");
    assertXPathContent(pDrawing1, "/xdr:wsDr/xdr:twoCellAnchor[3]/xdr:to/xdr:col", u"11");
    assertXPathContent(pDrawing1, "/xdr:wsDr/xdr:twoCellAnchor[3]/xdr:to/xdr:row", u"26");

    assertXPathContent(pDrawing1, "/xdr:wsDr/xdr:twoCellAnchor[4]/xdr:from/xdr:col", u"2");
    assertXPathContent(pDrawing1, "/xdr:wsDr/xdr:twoCellAnchor[4]/xdr:from/xdr:row", u"17");
    assertXPathContent(pDrawing1, "/xdr:wsDr/xdr:twoCellAnchor[4]/xdr:to/xdr:col", u"8");
    assertXPathContent(pDrawing1, "/xdr:wsDr/xdr:twoCellAnchor[4]/xdr:to/xdr:row", u"19");
}

CPPUNIT_TEST_FIXTURE(ScExportTest2, testTdf161365)
{
    createScDoc("xlsx/tdf161365.xlsx");

    save(TestFilter::XLSX);

    xmlDocUniquePtr pSheet1 = parseExport(u"xl/worksheets/sheet1.xml"_ustr);
    CPPUNIT_ASSERT(pSheet1);

    assertXPathContent(pSheet1,
                       "/x:worksheet/mc:AlternateContent/mc:Choice/x:controls/"
                       "mc:AlternateContent/mc:Choice/x:control/"
                       "x:controlPr/x:anchor/x:from/xdr:col",
                       u"1");
    assertXPathContent(pSheet1,
                       "/x:worksheet/mc:AlternateContent/mc:Choice/x:controls/"
                       "mc:AlternateContent/mc:Choice/x:control/"
                       "x:controlPr/x:anchor/x:from/xdr:row",
                       u"2");

    assertXPathContent(pSheet1,
                       "/x:worksheet/mc:AlternateContent/mc:Choice/x:controls/"
                       "mc:AlternateContent/mc:Choice/x:control/"
                       "x:controlPr/x:anchor/x:to/xdr:col",
                       u"2");
    assertXPathContent(pSheet1,
                       "/x:worksheet/mc:AlternateContent/mc:Choice/x:controls/"
                       "mc:AlternateContent/mc:Choice/x:control/"
                       "x:controlPr/x:anchor/x:to/xdr:row",
                       u"3");

    xmlDocUniquePtr pDrawing1 = parseExport(u"xl/drawings/drawing1.xml"_ustr);
    CPPUNIT_ASSERT(pDrawing1);

    assertXPathContent(pDrawing1,
                       "/xdr:wsDr/mc:AlternateContent/mc:Choice/xdr:twoCellAnchor/xdr:from/xdr:col",
                       u"1");
    assertXPathContent(pDrawing1,
                       "/xdr:wsDr/mc:AlternateContent/mc:Choice/xdr:twoCellAnchor/xdr:from/xdr:row",
                       u"2");
    assertXPathContent(pDrawing1,
                       "/xdr:wsDr/mc:AlternateContent/mc:Choice/xdr:twoCellAnchor/xdr:to/xdr:col",
                       u"2");
    assertXPathContent(pDrawing1,
                       "/xdr:wsDr/mc:AlternateContent/mc:Choice/xdr:twoCellAnchor/xdr:to/xdr:row",
                       u"3");

    // Checked state - first off, second on

    xmlDocUniquePtr pVmlDrawing1 = parseExport(u"xl/drawings/vmlDrawing1.vml"_ustr);
    CPPUNIT_ASSERT(pVmlDrawing1);

    assertXPath(pVmlDrawing1, "/xml/v:shape[1]/xx:ClientData/xx:Checked", 0);
    assertXPathContent(pVmlDrawing1, "/xml/v:shape[2]/xx:ClientData/xx:Checked", u"1");
}

CPPUNIT_TEST_FIXTURE(ScExportTest2, testTdf112567b)
{
    // Set the system locale to Hungarian (a language with different range separator)
    SvtSysLocaleOptions aOptions;
    OUString sLocaleConfigString = aOptions.GetLanguageTag().getBcp47();
    aOptions.SetLocaleConfigString(u"hu-HU"_ustr);
    aOptions.Commit();
    comphelper::ScopeGuard g([&aOptions, &sLocaleConfigString] {
        aOptions.SetLocaleConfigString(sLocaleConfigString);
        aOptions.Commit();
    });

    createScDoc("ods/tdf112567.ods");

    save(TestFilter::XLSX);
    xmlDocUniquePtr pDoc = parseExport(u"xl/workbook.xml"_ustr);
    CPPUNIT_ASSERT(pDoc);

    //assert the existing OOXML built-in name is not duplicated
    assertXPath(pDoc, "/x:workbook/x:definedNames/x:definedName", 1);

    //and it contains "," instead of ";"
    assertXPathContent(pDoc, "/x:workbook/x:definedNames/x:definedName[1]",
                       u"Sheet1!$A:$A,Sheet1!$1:$1");
}

CPPUNIT_TEST_FIXTURE(ScExportTest2, testTdf123645XLSX)
{
    createScDoc("xlsx/chart_hyperlink.xlsx");
    save(TestFilter::XLSX);

    xmlDocUniquePtr pDoc = parseExport(u"xl/drawings/drawing1.xml"_ustr);
    CPPUNIT_ASSERT(pDoc);
    assertXPath(pDoc,
                "/xdr:wsDr/xdr:twoCellAnchor[1]/xdr:graphicFrame/xdr:nvGraphicFramePr/xdr:cNvPr/"
                "a:hlinkClick",
                1);
    assertXPath(pDoc,
                "/xdr:wsDr/xdr:twoCellAnchor[2]/xdr:graphicFrame/xdr:nvGraphicFramePr/xdr:cNvPr/"
                "a:hlinkClick",
                1);
    assertXPath(pDoc,
                "/xdr:wsDr/xdr:twoCellAnchor[3]/xdr:graphicFrame/xdr:nvGraphicFramePr/xdr:cNvPr/"
                "a:hlinkClick",
                1);

    xmlDocUniquePtr pXmlRels = parseExport(u"xl/drawings/_rels/drawing1.xml.rels"_ustr);
    CPPUNIT_ASSERT(pXmlRels);
    assertXPath(pXmlRels, "/rels:Relationships/rels:Relationship[@Id='rId1']", "TargetMode",
                u"External");
    assertXPathNoAttribute(pXmlRels, "/rels:Relationships/rels:Relationship[@Id='rId3']",
                           "TargetMode");
    assertXPath(pXmlRels, "/rels:Relationships/rels:Relationship[@Id='rId5']", "TargetMode",
                u"External");
    assertXPath(pXmlRels, "/rels:Relationships/rels:Relationship[@Id='rId1']", "Target",
                u"file:///C:/TEMP/test.xlsx");
    assertXPath(pXmlRels, "/rels:Relationships/rels:Relationship[@Id='rId3']", "Target",
                u"#Sheet2!A1");
    assertXPath(pXmlRels, "/rels:Relationships/rels:Relationship[@Id='rId5']", "Target",
                u"https://bugs.documentfoundation.org/show_bug.cgi?id=123645");
}

CPPUNIT_TEST_FIXTURE(ScExportTest2, testTdf125173XLSX)
{
    createScDoc("ods/text_box_hyperlink.ods");
    saveAndReload(TestFilter::XLSX);

    xmlDocUniquePtr pDoc = parseExport(u"xl/drawings/drawing1.xml"_ustr);
    CPPUNIT_ASSERT(pDoc);
    assertXPath(pDoc, "/xdr:wsDr/xdr:twoCellAnchor/xdr:sp/xdr:nvSpPr/xdr:cNvPr/a:hlinkClick", 1);

    xmlDocUniquePtr pXmlRels = parseExport(u"xl/drawings/_rels/drawing1.xml.rels"_ustr);
    CPPUNIT_ASSERT(pXmlRels);
    assertXPath(pXmlRels, "/rels:Relationships/rels:Relationship[@Id='rId1']", "Target",
                u"http://www.google.com/");
    assertXPath(pXmlRels, "/rels:Relationships/rels:Relationship[@Id='rId1']", "TargetMode",
                u"External");

    // tdf#137883: should be recognized as a 2010+ XLSX format when reloaded (and resaved...)
    SfxMedium* pMedium = getScDocShell()->GetMedium();
    SfxFilterMatcher aMatcher(u"com.sun.star.sheet.SpreadsheetDocument"_ustr);
    std::shared_ptr<const SfxFilter> pFilter;
    aMatcher.DetectFilter(*pMedium, pFilter);
    CPPUNIT_ASSERT_EQUAL(u"Calc Office Open XML"_ustr, pFilter->GetFilterName());
}

CPPUNIT_TEST_FIXTURE(ScExportTest2, testTdf79972XLSX)
{
    createScDoc("xlsx/tdf79972.xlsx");
    save(TestFilter::XLSX);

    xmlDocUniquePtr pDoc = parseExport(u"xl/worksheets/sheet1.xml"_ustr);
    CPPUNIT_ASSERT(pDoc);
    assertXPath(pDoc, "/x:worksheet/x:hyperlinks/x:hyperlink", "ref", u"A1");

    xmlDocUniquePtr pXmlRels = parseExport(u"xl/worksheets/_rels/sheet1.xml.rels"_ustr);
    CPPUNIT_ASSERT(pXmlRels);
    assertXPath(pXmlRels, "/rels:Relationships/rels:Relationship", "Target",
                u"https://bugs.documentfoundation.org/show_bug.cgi?id=79972");
    assertXPath(pXmlRels, "/rels:Relationships/rels:Relationship", "TargetMode", u"External");
}

CPPUNIT_TEST_FIXTURE(ScExportTest2, testTdf126024XLSX)
{
    createScDoc("xlsx/hyperlink_formula.xlsx");
    save(TestFilter::XLSX);

    xmlDocUniquePtr pDoc = parseExport(u"xl/worksheets/sheet1.xml"_ustr);
    CPPUNIT_ASSERT(pDoc);
    assertXPath(pDoc, "/x:worksheet/x:hyperlinks/x:hyperlink", "ref", u"A2");

    xmlDocUniquePtr pXmlRels = parseExport(u"xl/worksheets/_rels/sheet1.xml.rels"_ustr);
    CPPUNIT_ASSERT(pXmlRels);
    assertXPath(pXmlRels, "/rels:Relationships/rels:Relationship", "Target",
                u"https://bugs.documentfoundation.org/");
    assertXPath(pXmlRels, "/rels:Relationships/rels:Relationship", "TargetMode", u"External");
}

CPPUNIT_TEST_FIXTURE(ScExportTest2, testEnhancedProtectionRangeShorthand)
{
    createScDoc("xlsx/enhancedProtectionRangeShorthand.xlsx");
    save(TestFilter::XLSX);
    xmlDocUniquePtr pDoc = parseExport(u"xl/worksheets/sheet1.xml"_ustr);
    CPPUNIT_ASSERT(pDoc);
    // the shorthand version was not recognized as a valid range on import
    assertXPath(pDoc, "//x:protectedRanges/x:protectedRange[1]", "sqref", u"C:C");
}

CPPUNIT_TEST_FIXTURE(ScExportTest2, testTdf91332)
{
    createScDoc("xlsx/tdf91332.xlsx");
    saveAndReload(TestFilter::XLSX);

    uno::Reference<drawing::XDrawPagesSupplier> xDoc(mxComponent, uno::UNO_QUERY_THROW);
    uno::Reference<drawing::XDrawPage> xPage(xDoc->getDrawPages()->getDrawPageByIndex(0),
                                             uno::UNO_SET_THROW);
    uno::Reference<beans::XPropertySet> xShapeProps(xPage->getShapeByIndex(0), uno::UNO_QUERY_THROW);

    // Without the accompanying fix in place, this test would have failed with:
    // - Expected: rgba[90cf47ff]
    // - Actual  : rgba[ffffffff]
    // i.e. fill color inherited from theme lost after export.
    Color nColor;
    xShapeProps->getPropertyValue(u"FillColor"_ustr) >>= nColor;
    CPPUNIT_ASSERT_EQUAL(Color(0x90cf47), nColor);
}

CPPUNIT_TEST_FIXTURE(ScExportTest2, testTdf137543XLSX)
{
    // LET function test
    createScDoc("xlsx/tdf137543.xlsx");

    save(TestFilter::XLSX);
    xmlDocUniquePtr pSheet = parseExport(u"xl/worksheets/sheet1.xml"_ustr);
    CPPUNIT_ASSERT(pSheet);

    assertXPathContent(pSheet, "/x:worksheet/x:sheetData/x:row/x:c/x:f",
                       u"_xlfn.LET(_xlpm.first,15,_xlpm.second,10,SUM(_xlpm.first,_xlpm.second))");

    assertXPathContent(
        pSheet, "/x:worksheet/x:sheetData/x:row[3]/x:c[5]/x:f",
        u"_xlfn.LET(_xlpm.first,B5:E15,_xlfn.CHOOSEROWS(_xlpm.first, 1, 3, 5, 7, 9, 11))");
}

CPPUNIT_TEST_FIXTURE(ScExportTest2, testEmptyPivotFieldsTable)
{
    createScDoc("xls/forum-mso-en4-147004.xls");
    save(TestFilter::XLSX);

    xmlDocUniquePtr pDoc = parseExport(u"xl/workbook.xml"_ustr);
    CPPUNIT_ASSERT(pDoc);

    assertXPath(pDoc, "/x:workbook/x:pivotCaches", 0);

    CPPUNIT_ASSERT_THROW(parseExport(u"xl/pivotTables/pivotTable1.xml"_ustr),
                         css::container::NoSuchElementException);
    CPPUNIT_ASSERT_THROW(parseExport(u"xl/pivotCache/pivotCacheDefinition1.xml"_ustr),
                         css::container::NoSuchElementException);
    CPPUNIT_ASSERT_THROW(parseExport(u"xl/pivotCache/pivotCacheRecords1.xml"_ustr),
                         css::container::NoSuchElementException);
}

CPPUNIT_TEST_FIXTURE(ScExportTest2, testForumEn29552)
{
    createScDoc("xls/forum-en-29552.xls");
    save(TestFilter::XLSX);

    CPPUNIT_ASSERT_THROW(parseExport(u"xl/revisions/revisionHeaders.xml"_ustr),
                         css::container::NoSuchElementException);
    CPPUNIT_ASSERT_THROW(parseExport(u"xl/revisions/userNames.xml"_ustr),
                         css::container::NoSuchElementException);
}

CPPUNIT_TEST_FIXTURE(ScExportTest2, testFdo30900)
{
    createScDoc("ods/fdo30900-1.ods");
    save(TestFilter::XLSX);

    xmlDocUniquePtr pWorkbook = parseExport(u"xl/workbook.xml"_ustr);
    CPPUNIT_ASSERT(pWorkbook);

    // earlier OFFSET($A$1,1,0,COUNTA($A$2:$A$100))
    assertXPathContent(pWorkbook, "/x:workbook/x:definedNames/x:definedName[1]",
                       u"OFFSET(Feuille1!$A$1,1,0,COUNTA(Feuille1!$A$2:$A$100))");
}

CPPUNIT_TEST_FIXTURE(ScExportTest2, testTrueFalseAsDefinedName)
{
    createScDoc("xls/forum-mso-en4-102737.xls");
    save(TestFilter::XLSX);

    xmlDocUniquePtr pWorkbook = parseExport(u"xl/workbook.xml"_ustr);
    CPPUNIT_ASSERT(pWorkbook);

    // earlier the name was TRUE
    assertXPath(pWorkbook, "/x:workbook/x:definedNames/x:definedName[2]", "name", u"_TRUE");
}

CPPUNIT_TEST_FIXTURE(ScExportTest2, testConditionalFormattingAttributes)
{
    createScDoc("ods/fdo54464-4.ods");
    save(TestFilter::XLSX);

    xmlDocUniquePtr pSheet = parseExport(u"xl/worksheets/sheet1.xml"_ustr);
    CPPUNIT_ASSERT(pSheet);

    // earlier
    /*
         <conditionalFormatting sqref="A1">
            <cfRule type="cellIs" priority="2" operator="greaterThanOrEqual" aboveAverage="0"
                equalAverage="0" bottom="0" percent="0" rank="0" text="" dxfId="0">
                <formula>5</formula>
            </cfRule>
        </conditionalFormatting>
    */

    // now
    /*
        <conditionalFormatting sqref="A1">
            <cfRule type="cellIs" priority="2" operator="greaterThanOrEqual">
                <formula>5</formula>
            </cfRule>
        </conditionalFormatting>
    */

    const OString sPath = "/x:worksheet/x:conditionalFormatting/x:cfRule"_ostr;
    assertXPath(pSheet, sPath.getStr(), "type", u"cellIs");
    assertXPath(pSheet, sPath.getStr(), "priority", u"2");
    assertXPath(pSheet, sPath.getStr(), "operator", u"greaterThanOrEqual");

    assertXPathNoAttribute(pSheet, sPath.getStr(), "aboveAverage");
    assertXPathNoAttribute(pSheet, sPath.getStr(), "equalAverage");
    assertXPathNoAttribute(pSheet, sPath.getStr(), "bottom");
    assertXPathNoAttribute(pSheet, sPath.getStr(), "percent");
    assertXPathNoAttribute(pSheet, sPath.getStr(), "rank");
    assertXPathNoAttribute(pSheet, sPath.getStr(), "text");

    // this does not exist because we make sure to remove the style name when the style
    // is not found in the pool
    assertXPathNoAttribute(pSheet, sPath.getStr(), "dxfId");
}

CPPUNIT_TEST_FIXTURE(ScExportTest2, testPivotTableDate)
{
    createScDoc("xls/forum-mso-en4-243595.xls");
    save(TestFilter::XLSX);

    xmlDocUniquePtr pCache = parseExport(u"xl/pivotCache/pivotCacheDefinition1.xml"_ustr);
    CPPUNIT_ASSERT(pCache);

    assertXPath(pCache,
                "/x:pivotCacheDefinition/x:cacheFields/x:cacheField[@name='Project Create "
                "Date']/x:sharedItems",
                "minDate", u"2013-05-01T11:52:24");

    assertXPathNoAttribute(
        pCache,
        "/x:pivotCacheDefinition/x:cacheFields/x:cacheField[@name='Sales Response "
        "(Days)']/x:sharedItems",
        "minDate");

    assertXPath(pCache,
                "/x:pivotCacheDefinition/x:cacheFields/x:cacheField[@name='Sales Response "
                "(Days)']/x:sharedItems",
                "minValue", u"-0.834560185185181");
}

CPPUNIT_TEST_FIXTURE(ScExportTest2, testOffsetIllegalParam)
{
    createScDoc("ods/offsetIllegalParam.ods");
    save(TestFilter::XLSX);

    xmlDocUniquePtr pWorkbook = parseExport(u"xl/workbook.xml"_ustr);
    CPPUNIT_ASSERT(pWorkbook);

    assertXPathContent(pWorkbook, "/x:workbook/x:definedNames/x:definedName[2]",
                       u"OFFSET(#REF!,0,2)");
    assertXPathContent(pWorkbook, "/x:workbook/x:definedNames/x:definedName[3]",
                       u"OFFSET(#REF!,0,1)");
}

CPPUNIT_TEST_FIXTURE(ScExportTest2, testSpillErrorRoundtripXLSX)
{
    // Place a #SPILL! error in A1 via formula and verify it round-trips through XLSX.
    createScDoc();
    ScDocument* pDocument = getScDoc();
    pDocument->SetString(ScAddress(0, 0, 0), u"=#SPILL!"_ustr);
    CPPUNIT_ASSERT_EQUAL(u"#SPILL!"_ustr, pDocument->GetString(ScAddress(0, 0, 0)));

    saveAndReload(TestFilter::XLSX);

    xmlDocUniquePtr pSheet = parseExport(u"xl/worksheets/sheet1.xml"_ustr);
    CPPUNIT_ASSERT(pSheet);
    assertXPath(pSheet, "/x:worksheet/x:sheetData/x:row/x:c", "t", u"e");
    // The OOXML cell error vocabulary has no #SPILL! literal, so the cached
    // result is written as #VALUE!.
    assertXPathContent(pSheet, "/x:worksheet/x:sheetData/x:row/x:c/x:v", u"#VALUE!");
    // The value metadata of the cell leads to a rich value that says the error is #SPILL!.
    assertXPath(pSheet, "/x:worksheet/x:sheetData/x:row/x:c", "vm", u"1");

    xmlDocUniquePtr pMetadata = parseExport(u"xl/metadata.xml"_ustr);
    CPPUNIT_ASSERT(pMetadata);
    assertXPath(pMetadata, "/x:metadata/x:metadataTypes/x:metadataType", "name", u"XLRICHVALUE");
    assertXPath(pMetadata, "/x:metadata/x:valueMetadata/x:bk/x:rc", "t", u"1");
    assertXPath(pMetadata, "/x:metadata/x:valueMetadata/x:bk/x:rc", "v", u"0");
    assertXPath(pMetadata,
                "/x:metadata/x:futureMetadata[@name='XLRICHVALUE']/x:bk/x:extLst/x:ext/xlrd:rvb",
                "i", u"0");

    xmlDocUniquePtr pStructure = parseExport(u"xl/richData/rdrichvaluestructure.xml"_ustr);
    CPPUNIT_ASSERT(pStructure);
    assertXPath(pStructure, "/xlrd:rvStructures/xlrd:s", "t", u"_error");
    assertXPath(pStructure, "/xlrd:rvStructures/xlrd:s/xlrd:k", 4);
    assertXPath(pStructure, "/xlrd:rvStructures/xlrd:s/xlrd:k[1]", "n", u"colOffset");
    assertXPath(pStructure, "/xlrd:rvStructures/xlrd:s/xlrd:k[2]", "n", u"errorType");
    assertXPath(pStructure, "/xlrd:rvStructures/xlrd:s/xlrd:k[3]", "n", u"rwOffset");
    assertXPath(pStructure, "/xlrd:rvStructures/xlrd:s/xlrd:k[4]", "n", u"subType");

    xmlDocUniquePtr pValues = parseExport(u"xl/richData/rdrichvalue.xml"_ustr);
    CPPUNIT_ASSERT(pValues);
    assertXPath(pValues, "/xlrd:rvData/xlrd:rv", "s", u"0");
    assertXPathContent(pValues, "/xlrd:rvData/xlrd:rv/xlrd:v[1]", u"0");
    assertXPathContent(pValues, "/xlrd:rvData/xlrd:rv/xlrd:v[2]", u"8");
    assertXPathContent(pValues, "/xlrd:rvData/xlrd:rv/xlrd:v[3]", u"0");
    assertXPathContent(pValues, "/xlrd:rvData/xlrd:rv/xlrd:v[4]", u"0");

    // A workbook without pictures has no rich value relationship part.
    uno::Reference<packages::zip::XZipFileAccess> xNameAccess
        = packages::zip::ZipFileAccess::createWithURL(comphelper::getComponentContext(m_xSFactory),
                                                      maTempFile.GetURL());
    CPPUNIT_ASSERT(!xNameAccess->hasByName(u"xl/richData/richValueRel.xml"_ustr));

    pDocument = getScDoc();
    CPPUNIT_ASSERT_EQUAL(u"#SPILL!"_ustr, pDocument->GetString(ScAddress(0, 0, 0)));
    ScFormulaCell* pFormulaCell = pDocument->GetFormulaCell(ScAddress(0, 0, 0));
    CPPUNIT_ASSERT_MESSAGE("Expected a formula cell after reload.", pFormulaCell != nullptr);
    CPPUNIT_ASSERT_EQUAL(sal_Int32(FormulaError::Spill), sal_Int32(pFormulaCell->GetErrCode()));
}

CPPUNIT_TEST_FIXTURE(ScExportTest2, testCalculationErrorRoundtripXLSX)
{
    // A #CALC! result is written as #VALUE! with an error rich value of error type 13, and it is
    // #CALC! again after reload.
    createScDoc();
    ScDocument* pDocument = getScDoc();
    pDocument->SetString(ScAddress(0, 0, 0), u"=#CALC!"_ustr);
    CPPUNIT_ASSERT_EQUAL(u"#CALC!"_ustr, pDocument->GetString(ScAddress(0, 0, 0)));

    saveAndReload(TestFilter::XLSX);

    xmlDocUniquePtr pSheet = parseExport(u"xl/worksheets/sheet1.xml"_ustr);
    CPPUNIT_ASSERT(pSheet);
    assertXPath(pSheet, "/x:worksheet/x:sheetData/x:row/x:c", "t", u"e");
    assertXPath(pSheet, "/x:worksheet/x:sheetData/x:row/x:c", "vm", u"1");
    assertXPathContent(pSheet, "/x:worksheet/x:sheetData/x:row/x:c/x:f", u"#CALC!");
    assertXPathContent(pSheet, "/x:worksheet/x:sheetData/x:row/x:c/x:v", u"#VALUE!");

    xmlDocUniquePtr pStructure = parseExport(u"xl/richData/rdrichvaluestructure.xml"_ustr);
    CPPUNIT_ASSERT(pStructure);
    assertXPath(pStructure, "/xlrd:rvStructures/xlrd:s", "t", u"_error");
    assertXPath(pStructure, "/xlrd:rvStructures/xlrd:s/xlrd:k", 2);
    assertXPath(pStructure, "/xlrd:rvStructures/xlrd:s/xlrd:k[1]", "n", u"errorType");
    assertXPath(pStructure, "/xlrd:rvStructures/xlrd:s/xlrd:k[2]", "n", u"subType");

    xmlDocUniquePtr pValues = parseExport(u"xl/richData/rdrichvalue.xml"_ustr);
    CPPUNIT_ASSERT(pValues);
    assertXPathContent(pValues, "/xlrd:rvData/xlrd:rv/xlrd:v[1]", u"13");
    assertXPathContent(pValues, "/xlrd:rvData/xlrd:rv/xlrd:v[2]", u"0");

    pDocument = getScDoc();
    CPPUNIT_ASSERT_EQUAL(u"#CALC!"_ustr, pDocument->GetString(ScAddress(0, 0, 0)));
    ScFormulaCell* pFormulaCell = pDocument->GetFormulaCell(ScAddress(0, 0, 0));
    CPPUNIT_ASSERT_MESSAGE("Expected a formula cell after reload.", pFormulaCell != nullptr);
    CPPUNIT_ASSERT_EQUAL(sal_Int32(FormulaError::Calculation),
                         sal_Int32(pFormulaCell->GetErrCode()));
}

CPPUNIT_TEST_FIXTURE(ScExportTest2, testBusyFormulaXLSX)
{
    // A formula whose result is pending (Busy) is written with its formula and no cached result.
    // A2 holds a finished error, which keeps its cached #N/A.
    createScDoc();
    ScDocument* pDocument = getScDoc();

    // A1 has a formula with a value; give it a Busy result. A2 is #N/A.
    const ScAddress aA1(0, 0, 0);
    const ScAddress aA2(0, 1, 0);
    pDocument->SetString(aA1, u"=1+1"_ustr);
    pDocument->SetString(aA2, u"=NA()"_ustr);
    CPPUNIT_ASSERT_EQUAL(2.0, pDocument->GetValue(aA1));
    ScFormulaCell* pFormulaCell = pDocument->GetFormulaCell(aA1);
    CPPUNIT_ASSERT(pFormulaCell);
    const formula::FormulaConstTokenRef xBusy(new formula::FormulaErrorToken(FormulaError::Busy));
    pFormulaCell->SetResultToken(xBusy.get());
    CPPUNIT_ASSERT_EQUAL(u"#BUSY!"_ustr, pDocument->GetString(aA1));

    save(TestFilter::XLSX);

    // A1 is written with its formula, no <v> and no t attribute, so a reader calculates it.
    xmlDocUniquePtr pSheet = parseExport(u"xl/worksheets/sheet1.xml"_ustr);
    CPPUNIT_ASSERT(pSheet);
    assertXPathContent(pSheet, "/x:worksheet/x:sheetData/x:row[1]/x:c/x:f", u"1+1");
    assertXPath(pSheet, "/x:worksheet/x:sheetData/x:row[1]/x:c/x:v", 0);
    assertXPathNoAttribute(pSheet, "/x:worksheet/x:sheetData/x:row[1]/x:c", "t");
    // Control: A2's finished error keeps its cached value.
    assertXPath(pSheet, "/x:worksheet/x:sheetData/x:row[2]/x:c", "t", u"e");
    assertXPathContent(pSheet, "/x:worksheet/x:sheetData/x:row[2]/x:c/x:v", u"#N/A");
}

CPPUNIT_TEST_FIXTURE(ScExportTest2, testErrorRichValuesRoundtripXLSX)
{
    // The cells hold #VALUE! without a formula, and the error rich values say which error each
    // one is: #CALC! in A1, #SPILL! in A2, and #BLOCKED! in A3, which reads as #VALUE!. A4 holds a
    // plain #DIV/0!.
    createScDoc("xlsx/error-rich-values.xlsx");
    ScDocument* pDocument = getScDoc();
    CPPUNIT_ASSERT_EQUAL(u"#CALC!"_ustr, pDocument->GetString(ScAddress(0, 0, 0)));
    CPPUNIT_ASSERT_EQUAL(u"#SPILL!"_ustr, pDocument->GetString(ScAddress(0, 1, 0)));
    CPPUNIT_ASSERT_EQUAL(u"#VALUE!"_ustr, pDocument->GetString(ScAddress(0, 2, 0)));
    CPPUNIT_ASSERT_EQUAL(u"#DIV/0!"_ustr, pDocument->GetString(ScAddress(0, 3, 0)));

    saveAndReload(TestFilter::XLSX);

    // The cells are numbered by the order in which their errors first appear, and the
    // structures are listed with the spill error first.
    xmlDocUniquePtr pSheet = parseExport(u"xl/worksheets/sheet1.xml"_ustr);
    CPPUNIT_ASSERT(pSheet);
    assertXPath(pSheet, "/x:worksheet/x:sheetData/x:row/x:c[@r='A1']", "vm", u"1");
    assertXPath(pSheet, "/x:worksheet/x:sheetData/x:row/x:c[@r='A2']", "vm", u"2");
    assertXPathNoAttribute(pSheet, "/x:worksheet/x:sheetData/x:row/x:c[@r='A3']", "vm");
    assertXPathNoAttribute(pSheet, "/x:worksheet/x:sheetData/x:row/x:c[@r='A4']", "vm");

    xmlDocUniquePtr pStructure = parseExport(u"xl/richData/rdrichvaluestructure.xml"_ustr);
    CPPUNIT_ASSERT(pStructure);
    assertXPath(pStructure, "/xlrd:rvStructures", "count", u"2");
    assertXPath(pStructure, "/xlrd:rvStructures/xlrd:s[1]/xlrd:k", 4);
    assertXPath(pStructure, "/xlrd:rvStructures/xlrd:s[2]/xlrd:k", 2);

    xmlDocUniquePtr pValues = parseExport(u"xl/richData/rdrichvalue.xml"_ustr);
    CPPUNIT_ASSERT(pValues);
    assertXPath(pValues, "/xlrd:rvData/xlrd:rv", 2);
    assertXPath(pValues, "/xlrd:rvData/xlrd:rv[1]", "s", u"1");
    assertXPathContent(pValues, "/xlrd:rvData/xlrd:rv[1]/xlrd:v[1]", u"13");
    assertXPath(pValues, "/xlrd:rvData/xlrd:rv[2]", "s", u"0");
    assertXPathContent(pValues, "/xlrd:rvData/xlrd:rv[2]/xlrd:v[2]", u"8");

    pDocument = getScDoc();
    CPPUNIT_ASSERT_EQUAL(u"#CALC!"_ustr, pDocument->GetString(ScAddress(0, 0, 0)));
    CPPUNIT_ASSERT_EQUAL(u"#SPILL!"_ustr, pDocument->GetString(ScAddress(0, 1, 0)));
    CPPUNIT_ASSERT_EQUAL(u"#VALUE!"_ustr, pDocument->GetString(ScAddress(0, 2, 0)));
    CPPUNIT_ASSERT_EQUAL(u"#DIV/0!"_ustr, pDocument->GetString(ScAddress(0, 3, 0)));
}

CPPUNIT_TEST_FIXTURE(ScExportTest2, testSpillErrorRoundtripODS)
{
    // Place a #SPILL! error in A1 via formula and verify it round-trips through ODS.
    createScDoc();
    ScDocument* pDocument = getScDoc();
    pDocument->SetString(ScAddress(0, 0, 0), u"=#SPILL!"_ustr);
    CPPUNIT_ASSERT_EQUAL(u"#SPILL!"_ustr, pDocument->GetString(ScAddress(0, 0, 0)));

    saveAndReload(TestFilter::ODS);

    // Verify the ODS export wrote the error correctly.
    xmlDocUniquePtr pContent = parseExport(u"content.xml"_ustr);
    CPPUNIT_ASSERT(pContent);
    OString aCellPath = "//table:table[1]/table:table-row[1]/table:table-cell[1]"_ostr;
    assertXPath(pContent, aCellPath, "value-type", u"string");
    assertXPath(pContent, aCellPath, "formula", u"of:=#SPILL!");
    assertXPath(pContent, aCellPath + "[@calcext:value-type='error']");

    pDocument = getScDoc();
    CPPUNIT_ASSERT_EQUAL(u"#SPILL!"_ustr, pDocument->GetString(ScAddress(0, 0, 0)));
    ScFormulaCell* pFormulaCell = pDocument->GetFormulaCell(ScAddress(0, 0, 0));
    CPPUNIT_ASSERT_MESSAGE("Expected a formula cell after reload.", pFormulaCell != nullptr);
    CPPUNIT_ASSERT_EQUAL(sal_Int32(FormulaError::Spill), sal_Int32(pFormulaCell->GetErrCode()));
}

CPPUNIT_TEST_FIXTURE(ScExportTest2, testArrayFormulaSpillRoundtripXLSX)
{
    // UNIQUE formula blocked by another cell.
    // The formula text, the #SPILL! error, and the blocker all need to be present
    // after round-trip. Clearing the blocker must expand the matrix result.

    createScDoc();

    // Source data
    insertStringToCell(u"B1"_ustr, u"10");
    insertStringToCell(u"B2"_ustr, u"20");
    insertStringToCell(u"B3"_ustr, u"30");
    insertStringToCell(u"B4"_ustr, u"40");

    // Blocker at A2
    insertStringToCell(u"A2"_ustr, u"blocker");

    // UNIQUE formula entered. Plain Enter (not Ctrl+Shift+Enter) so the
    // cell becomes a dynamic-array master, not a classic Ctrl+Shift+Enter
    // static array.
    insertStringToCell(u"A1"_ustr, u"=UNIQUE(B1:B4)");

    {
        ScDocument* pDocument = getScDoc();
        ScFormulaCell* pFormulaCell = pDocument->GetFormulaCell(ScAddress(0, 0, 0));
        CPPUNIT_ASSERT_MESSAGE("UNIQUE result should be #SPILL!", pFormulaCell != nullptr);
        CPPUNIT_ASSERT_EQUAL(sal_Int32(FormulaError::Spill), sal_Int32(pFormulaCell->GetErrCode()));
    }

    saveAndReload(TestFilter::XLSX);

    // Verify the dynamic array metadata is written according to the specs:
    //  - the master cell carries cm="1" pointing at the cell metadata block.
    //  - xl/metadata.xml declares the XLDAPR type with fDynamic="1".
    //  - [Content_Types].xml registers metadata.xml.
    //  - the workbook relationship file references metadata.xml.
    xmlDocUniquePtr pSheet = parseExport(u"xl/worksheets/sheet1.xml"_ustr);
    CPPUNIT_ASSERT(pSheet);

    // Master cell carries cm="1". The formula has the dynamic array
    // attribute combination t="array", aca="1", ca="1".
    assertXPath(pSheet, "/x:worksheet/x:sheetData/x:row[1]/x:c[@r='A1']", "cm", u"1");
    assertXPath(pSheet, "/x:worksheet/x:sheetData/x:row[1]/x:c[@r='A1']/x:f", "t", u"array");
    assertXPath(pSheet, "/x:worksheet/x:sheetData/x:row[1]/x:c[@r='A1']/x:f", "aca", u"true");
    assertXPath(pSheet, "/x:worksheet/x:sheetData/x:row[1]/x:c[@r='A1']/x:f", "ca", u"1");

    xmlDocUniquePtr pMetadata = parseExport(u"xl/metadata.xml"_ustr);
    CPPUNIT_ASSERT_MESSAGE("xl/metadata.xml must be written", pMetadata);

    assertXPath(pMetadata, "/x:metadata/x:metadataTypes/x:metadataType[1]", "name", u"XLDAPR");
    assertXPath(pMetadata,
                "/x:metadata/x:futureMetadata[@name='XLDAPR']/x:bk/x:extLst/x:ext"
                "/xda:dynamicArrayProperties",
                "fDynamic", u"1");
    assertXPath(pMetadata, "/x:metadata/x:cellMetadata/x:bk/x:rc", "t", u"1");
    assertXPath(pMetadata, "/x:metadata/x:cellMetadata/x:bk/x:rc", "v", u"0");

    // The blocked master also carries value metadata, which leads to the rich value that says the
    // error is #SPILL!.
    assertXPath(pSheet, "/x:worksheet/x:sheetData/x:row[1]/x:c[@r='A1']", "vm", u"1");
    assertXPath(pMetadata, "/x:metadata/x:metadataTypes/x:metadataType[2]", "name",
                u"XLRICHVALUE");
    assertXPath(pMetadata, "/x:metadata/x:valueMetadata/x:bk/x:rc", "t", u"2");

    xmlDocUniquePtr pContentTypes = parseExport(u"[Content_Types].xml"_ustr);
    CPPUNIT_ASSERT(pContentTypes);

    assertXPath(pContentTypes,
                "/ContentType:Types/ContentType:Override[@PartName='/xl/metadata.xml']",
                "ContentType",
                u"application/vnd.openxmlformats-officedocument.spreadsheetml.sheetMetadata+xml");

    xmlDocUniquePtr pWorkbookRels = parseExport(u"xl/_rels/workbook.xml.rels"_ustr);
    CPPUNIT_ASSERT(pWorkbookRels);
    assertXPath(
        pWorkbookRels, "/rels:Relationships/rels:Relationship[@Target='metadata.xml']", "Type",
        u"http://schemas.openxmlformats.org/officeDocument/2006/relationships/sheetMetadata");

    ScDocument* pDocument = getScDoc();

    // Blocker text must survive.
    CPPUNIT_ASSERT_EQUAL(u"blocker"_ustr, pDocument->GetString(ScAddress(0, 1, 0)));

    // The formula cell must still be a matrix formula carrying #SPILL!
    ScFormulaCell* pFormulaCell = pDocument->GetFormulaCell(ScAddress(0, 0, 0));
    CPPUNIT_ASSERT_MESSAGE("Expected a formula cell at A1", pFormulaCell != nullptr);
    CPPUNIT_ASSERT_EQUAL(ScMatrixMode::Formula, pFormulaCell->GetMatrixFlag());
    CPPUNIT_ASSERT_EQUAL(sal_Int32(FormulaError::Spill), sal_Int32(pFormulaCell->GetErrCode()));
    CPPUNIT_ASSERT_MESSAGE("UNIQUE token array must keep its dynamic array flag",
                           pFormulaCell->GetCode()->HasDynamicArrayFunction());

    // Clear the blocker - dynamic array must expand.
    clearCell(u"A2"_ustr);

    CPPUNIT_ASSERT_EQUAL(sal_Int32(FormulaError::NONE), sal_Int32(pFormulaCell->GetErrCode()));
    SCCOL nCols = 0;
    SCROW nRows = 0;
    pFormulaCell->GetMatColsRows(nCols, nRows);
    CPPUNIT_ASSERT_EQUAL(SCCOL(1), nCols);
    CPPUNIT_ASSERT_EQUAL(SCROW(4), nRows);
    CPPUNIT_ASSERT_EQUAL(10.0, pDocument->GetValue(ScAddress(0, 0, 0)));
    CPPUNIT_ASSERT_EQUAL(20.0, pDocument->GetValue(ScAddress(0, 1, 0)));
    CPPUNIT_ASSERT_EQUAL(30.0, pDocument->GetValue(ScAddress(0, 2, 0)));
    CPPUNIT_ASSERT_EQUAL(40.0, pDocument->GetValue(ScAddress(0, 3, 0)));
}

CPPUNIT_TEST_FIXTURE(ScExportTest2, testDynamicArraySpilledExportXLSX)
{
    // Spill.xlsx has C2 = UNIQUE(A2:A5) imported as a dynamic-array
    // master that already spilled into C2:C5. Saving back to XLSX must
    // write cm="1" on the master cell, t="array" with ref="C2:C5" on
    // the formula, and the matching dynamic-array metadata block.
    // Slave cells in the spilled range must not carry cm.

    createScDoc("xlsx/Spill.xlsx");

    save(TestFilter::XLSX);

    xmlDocUniquePtr pSheet = parseExport(u"xl/worksheets/sheet1.xml"_ustr);
    CPPUNIT_ASSERT(pSheet);

    assertXPath(pSheet, "/x:worksheet/x:sheetData/x:row[2]/x:c[@r='C2']", "cm", u"1");
    assertXPath(pSheet, "/x:worksheet/x:sheetData/x:row[2]/x:c[@r='C2']/x:f", "t", u"array");
    assertXPath(pSheet, "/x:worksheet/x:sheetData/x:row[2]/x:c[@r='C2']/x:f", "ref", u"C2:C5");
    assertXPathNoAttribute(pSheet, "/x:worksheet/x:sheetData/x:row[3]/x:c[@r='C3']", "cm");
    assertXPathNoAttribute(pSheet, "/x:worksheet/x:sheetData/x:row[4]/x:c[@r='C4']", "cm");
    assertXPathNoAttribute(pSheet, "/x:worksheet/x:sheetData/x:row[5]/x:c[@r='C5']", "cm");

    xmlDocUniquePtr pMetadata = parseExport(u"xl/metadata.xml"_ustr);
    CPPUNIT_ASSERT_MESSAGE("xl/metadata.xml must be written", pMetadata);
    assertXPath(pMetadata,
                "/x:metadata/x:futureMetadata[@name='XLDAPR']/x:bk/x:extLst/x:ext"
                "/xda:dynamicArrayProperties",
                "fDynamic", u"1");
}

CPPUNIT_TEST_FIXTURE(ScExportTest2, testArrayFormulaSpillRoundtripODS)
{
    // Same scenario as testArrayFormulaSpillRoundtripXLSX but for ODS.
    createScDoc();

    insertStringToCell(u"B1"_ustr, u"10");
    insertStringToCell(u"B2"_ustr, u"20");
    insertStringToCell(u"B3"_ustr, u"30");
    insertStringToCell(u"B4"_ustr, u"40");

    insertStringToCell(u"A2"_ustr, u"blocker");

    // Plain Enter so the cell becomes a dynamic-array master.
    insertStringToCell(u"A1"_ustr, u"=UNIQUE(B1:B4)");

    {
        ScDocument* pDocument = getScDoc();
        ScFormulaCell* pFormulaCell = pDocument->GetFormulaCell(ScAddress(0, 0, 0));
        CPPUNIT_ASSERT_MESSAGE("UNIQUE result should be #SPILL!", pFormulaCell != nullptr);
        CPPUNIT_ASSERT_EQUAL(sal_Int32(FormulaError::Spill), sal_Int32(pFormulaCell->GetErrCode()));
    }

    saveAndReload(TestFilter::ODS);

    ScDocument* pDocument = getScDoc();

    CPPUNIT_ASSERT_EQUAL(u"blocker"_ustr, pDocument->GetString(ScAddress(0, 1, 0)));

    ScFormulaCell* pFormulaCell = pDocument->GetFormulaCell(ScAddress(0, 0, 0));
    CPPUNIT_ASSERT_MESSAGE("Expected a formula cell at A1", pFormulaCell != nullptr);
    CPPUNIT_ASSERT_EQUAL(ScMatrixMode::Formula, pFormulaCell->GetMatrixFlag());
    CPPUNIT_ASSERT_EQUAL(sal_Int32(FormulaError::Spill), sal_Int32(pFormulaCell->GetErrCode()));
    CPPUNIT_ASSERT_MESSAGE("UNIQUE token array must keep its dynamic array flag",
                           pFormulaCell->GetCode()->HasDynamicArrayFunction());

    clearCell(u"A2"_ustr);

    CPPUNIT_ASSERT_EQUAL(sal_Int32(FormulaError::NONE), sal_Int32(pFormulaCell->GetErrCode()));
    SCCOL nCols = 0;
    SCROW nRows = 0;
    pFormulaCell->GetMatColsRows(nCols, nRows);
    CPPUNIT_ASSERT_EQUAL(SCCOL(1), nCols);
    CPPUNIT_ASSERT_EQUAL(SCROW(4), nRows);
    CPPUNIT_ASSERT_EQUAL(10.0, pDocument->GetValue(ScAddress(0, 0, 0)));
    CPPUNIT_ASSERT_EQUAL(20.0, pDocument->GetValue(ScAddress(0, 1, 0)));
    CPPUNIT_ASSERT_EQUAL(30.0, pDocument->GetValue(ScAddress(0, 2, 0)));
    CPPUNIT_ASSERT_EQUAL(40.0, pDocument->GetValue(ScAddress(0, 3, 0)));
}

CPPUNIT_TEST_FIXTURE(ScExportTest2, testFormulaGroupsAsSharedFormulasXLSX)
{
    // A formula group is written as a shared formula. The first cell holds the formula text and
    // the range, and the other cells only name the shared formula. A formula on its own stays a
    // plain formula. A group that starts below row 65536 gets its first cell too.
    createScDoc();
    ScDocument* pDocument = getScDoc();
    for (SCROW nRow = 0; nRow < 3; ++nRow)
    {
        const OUString aRow = OUString::number(nRow + 1);
        pDocument->SetValue(ScAddress(0, nRow, 0), nRow + 1);
        pDocument->SetString(ScAddress(1, nRow, 0), OUString("=A" + aRow + "*2"));
        pDocument->SetString(ScAddress(2, nRow, 0), OUString("=B" + aRow + "+A" + aRow));
    }
    pDocument->SetString(ScAddress(3, 0, 0), u"=SUM(A1:A3)"_ustr);
    for (SCROW nRow = 69999; nRow < 70002; ++nRow)
    {
        const OUString aRow = OUString::number(nRow + 1);
        pDocument->SetValue(ScAddress(0, nRow, 0), nRow - 69998);
        pDocument->SetString(ScAddress(1, nRow, 0), OUString("=A" + aRow + "*2"));
    }
    CPPUNIT_ASSERT_EQUAL(SCROW(3),
                         pDocument->GetFormulaCell(ScAddress(1, 0, 0))->GetSharedLength());
    CPPUNIT_ASSERT_EQUAL(SCROW(3),
                         pDocument->GetFormulaCell(ScAddress(2, 0, 0))->GetSharedLength());
    CPPUNIT_ASSERT_EQUAL(SCROW(3),
                         pDocument->GetFormulaCell(ScAddress(1, 69999, 0))->GetSharedLength());
    // The cells were set on the document directly, so the used area of the sheet is still the
    // one of the empty document. Marking the document modified recomputes it before the export.
    getScDocShell()->SetDocumentModified();

    saveAndReload(TestFilter::XLSX);

    xmlDocUniquePtr pSheet = parseExport(u"xl/worksheets/sheet1.xml"_ustr);
    CPPUNIT_ASSERT(pSheet);
    tools::XPath aXPath(pSheet.get(),
                        [this](xmlXPathContextPtr pContext) { registerNamespaces(pContext); });

    // The t, ref and si attributes of the formula of each cell, its formula text and its cached
    // value. An empty string stands for an attribute that is not there.
    static constexpr struct
    {
        std::string_view aCell;
        std::u16string_view aType;
        std::u16string_view aRange;
        std::u16string_view aIndex;
        std::u16string_view aFormula;
        std::u16string_view aValue;
    } aExpectedCells[] = {
        { "//x:c[@r='B1']", u"shared", u"B1:B3", u"0", u"A1*2", u"2" },
        { "//x:c[@r='B2']", u"shared", u"", u"0", u"", u"4" },
        { "//x:c[@r='B3']", u"shared", u"", u"0", u"", u"6" },
        { "//x:c[@r='C1']", u"shared", u"C1:C3", u"1", u"B1+A1", u"3" },
        { "//x:c[@r='C2']", u"shared", u"", u"1", u"", u"6" },
        { "//x:c[@r='C3']", u"shared", u"", u"1", u"", u"9" },
        { "//x:c[@r='D1']", u"", u"", u"", u"SUM(A1:A3)", u"6" },
        { "//x:c[@r='B70000']", u"shared", u"B70000:B70002", u"2", u"A70000*2", u"2" },
        { "//x:c[@r='B70001']", u"shared", u"", u"2", u"", u"4" },
        { "//x:c[@r='B70002']", u"shared", u"", u"2", u"", u"6" },
    };
    for (const auto& rExpected : aExpectedCells)
    {
        const std::string aMessage(rExpected.aCell);
        std::unique_ptr<tools::XPathObject> pCell = aXPath.create(rExpected.aCell);
        std::unique_ptr<tools::XPathObject> pFormula = aXPath.create(pCell, "/x:f");
        CPPUNIT_ASSERT_EQUAL_MESSAGE(aMessage, 1, pFormula->count());
        CPPUNIT_ASSERT_EQUAL_MESSAGE(aMessage, OUString(rExpected.aType),
                                     pFormula->attribute("t"));
        CPPUNIT_ASSERT_EQUAL_MESSAGE(aMessage, OUString(rExpected.aRange),
                                     pFormula->attribute("ref"));
        CPPUNIT_ASSERT_EQUAL_MESSAGE(aMessage, OUString(rExpected.aIndex),
                                     pFormula->attribute("si"));
        CPPUNIT_ASSERT_EQUAL_MESSAGE(aMessage, OUString(rExpected.aFormula),
                                     pFormula->content());
        CPPUNIT_ASSERT_EQUAL_MESSAGE(aMessage, OUString(rExpected.aValue),
                                     aXPath.create(pCell, "/x:v")->content());
    }

    pDocument = getScDoc();
    CPPUNIT_ASSERT_EQUAL(u"=A3*2"_ustr, pDocument->GetFormula(1, 2, 0));
    CPPUNIT_ASSERT_EQUAL(u"=B3+A3"_ustr, pDocument->GetFormula(2, 2, 0));
    CPPUNIT_ASSERT_EQUAL(6.0, pDocument->GetValue(ScAddress(1, 2, 0)));
    CPPUNIT_ASSERT_EQUAL(9.0, pDocument->GetValue(ScAddress(2, 2, 0)));
    CPPUNIT_ASSERT_EQUAL(SCROW(3),
                         pDocument->GetFormulaCell(ScAddress(1, 0, 0))->GetSharedLength());
    CPPUNIT_ASSERT_EQUAL(u"=SUM(A1:A3)"_ustr, pDocument->GetFormula(3, 0, 0));
    CPPUNIT_ASSERT_EQUAL(6.0, pDocument->GetValue(ScAddress(3, 0, 0)));
    CPPUNIT_ASSERT_EQUAL(u"=A70002*2"_ustr, pDocument->GetFormula(1, 70001, 0));
    CPPUNIT_ASSERT_EQUAL(6.0, pDocument->GetValue(ScAddress(1, 70001, 0)));
    CPPUNIT_ASSERT_EQUAL(SCROW(3),
                         pDocument->GetFormulaCell(ScAddress(1, 69999, 0))->GetSharedLength());
}

CPPUNIT_TEST_FIXTURE(ScExportTest2, testXLSXTableReferenceFormulasStayPlain)
{
    // The table in the file has a calculated column in B2:B4 with the formula
    // Table1[[#This Row],[Price]]*2. After a round trip each of these cells must have
    // its own plain formula.
    createScDoc("xlsx/table-reference-shared-formula.xlsx");
    CPPUNIT_ASSERT_EQUAL(SCROW(3),
                         getScDoc()->GetFormulaCell(ScAddress(1, 1, 0))->GetSharedLength());
    save(TestFilter::XLSX);
    xmlDocUniquePtr pSheet = parseExport(u"xl/worksheets/sheet1.xml"_ustr);
    CPPUNIT_ASSERT(pSheet);

    for (SCROW nRow = 2; nRow <= 4; ++nRow)
    {
        const OString aFormulaPath = "//x:c[@r='B" + OString::number(nRow) + "']/x:f";
        assertXPathNoAttribute(pSheet, aFormulaPath, "t");
        assertXPathContent(pSheet, aFormulaPath, u"Table1[[#This Row],[Price]]*2");
    }
}

CPPUNIT_PLUGIN_IMPLEMENT();

/* vim:set shiftwidth=4 softtabstop=4 expandtab: */
