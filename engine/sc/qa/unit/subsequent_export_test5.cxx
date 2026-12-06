/* -*- Mode: C++; tab-width: 4; indent-tabs-mode: nil; c-basic-offset: 4 -*- */
/*
 * This file is part of the Collabora Office project.
 *
 * This Source Code Form is subject to the terms of the Mozilla Public
 * License, v. 2.0. If a copy of the MPL was not distributed with this
 * file, You can obtain one at http://mozilla.org/MPL/2.0/.
 */

#include <officecfg/Office/Common.hxx>

#include "helper/qahelper.hxx"

#include <docfunc.hxx>
#include <ignorederrors.hxx>
#include <undomanager.hxx>
#include <docsh.hxx>
#include <dbdata.hxx>
#include <scitems.hxx>
#include <attrib.hxx>
#include <stlpool.hxx>
#include <formulacell.hxx>
#include <postit.hxx>
#include <tabprotection.hxx>
#include <dpobject.hxx>
#include <drwlayer.hxx>
#include <rangenam.hxx>

#include <editeng/wghtitem.hxx>
#include <editeng/eeitem.hxx>
#include <editeng/fhgtitem.hxx>
#include <comphelper/kit.hxx>
#include <comphelper/propertyvalue.hxx>
#include <tools/UnitConversion.hxx>
#include <svl/numformat.hxx>
#include <svl/zformat.hxx>
#include <svx/svdocapt.hxx>
#include <svx/svdoedge.hxx>
#include <svx/svdpage.hxx>

#include <com/sun/star/chart2/XChartDocument.hpp>
#include <com/sun/star/chart2/XChartTypeContainer.hpp>
#include <com/sun/star/chart2/XCoordinateSystemContainer.hpp>
#include <com/sun/star/drawing/LineJoint.hpp>
#include <com/sun/star/drawing/XDrawPage.hpp>
#include <com/sun/star/drawing/XDrawPages.hpp>
#include <com/sun/star/drawing/XDrawPagesSupplier.hpp>
#include <com/sun/star/packages/zip/ZipFileAccess.hpp>
#include <com/sun/star/sheet/XScenarios.hpp>
#include <com/sun/star/sheet/XScenariosSupplier.hpp>
#include <com/sun/star/sheet/XSpreadsheet.hpp>
#include <com/sun/star/sheet/XSpreadsheetDocument.hpp>
#include <com/sun/star/style/XStyleFamiliesSupplier.hpp>
#include <com/sun/star/table/CellRangeAddress.hpp>
#include <com/sun/star/text/XText.hpp>
#include <com/sun/star/text/XTextColumns.hpp>
#include <com/sun/star/text/XTextFieldsSupplier.hpp>

using namespace ::com::sun::star;
using namespace ::cpo;
using namespace ::cpo::uno;

class ScExportTest5 : public ScModelTestBase
{
public:
    ScExportTest5();
};

ScExportTest5::ScExportTest5()
    : ScModelTestBase(u"sc/qa/unit/data"_ustr)
{
}

CPPUNIT_TEST_FIXTURE(ScExportTest5, testTdf142929_filterLessThanXLSX)
{
    // Document contains a standard filter with '<' condition.
    createScDoc("xlsx/tdf142929.xlsx");

    save(TestFilter::XLSX);
    xmlDocUniquePtr pDoc = parseExport(u"xl/worksheets/sheet1.xml"_ustr);
    CPPUNIT_ASSERT(pDoc);
    assertXPath(pDoc, "//x:customFilters/x:customFilter", "val", u"2");
    assertXPath(pDoc, "//x:customFilters/x:customFilter", "operator", u"lessThan");
}

CPPUNIT_TEST_FIXTURE(ScExportTest5, testExternalDefinedNameXLSX)
{
    createScDoc("xlsx/tdf144397.xlsx");
    saveAndReload(TestFilter::XLSX);

    ScDocShell* pDocSh = getScDocShell();
    pDocSh->ReloadAllLinks();
    ScDocument* pDoc = getScDoc();
    pDoc->CalcAll();

    // "January"
    {
        const ScFormulaCell* pFC = pDoc->GetFormulaCell(ScAddress(1, 1, 0));
        sc::FormulaResultValue aRes = pFC->GetResult();
        CPPUNIT_ASSERT_EQUAL(sc::FormulaResultValue::String, aRes.meType);
        CPPUNIT_ASSERT_EQUAL(u"January"_ustr, aRes.maString.getString());
    }
    // "March"
    {
        const ScFormulaCell* pFC = pDoc->GetFormulaCell(ScAddress(1, 3, 0));
        sc::FormulaResultValue aRes = pFC->GetResult();
        CPPUNIT_ASSERT_EQUAL(sc::FormulaResultValue::String, aRes.meType);
        CPPUNIT_ASSERT_EQUAL(u"March"_ustr, aRes.maString.getString());
    }
    // "Empty = #N/A"
    {
        const ScFormulaCell* pFC = pDoc->GetFormulaCell(ScAddress(1, 5, 0));
        sc::FormulaResultValue aRes = pFC->GetResult();
        CPPUNIT_ASSERT_EQUAL(sc::FormulaResultValue::Error, aRes.meType);
        CPPUNIT_ASSERT_EQUAL(u""_ustr, aRes.maString.getString());
    }
    // "June"
    {
        const ScFormulaCell* pFC = pDoc->GetFormulaCell(ScAddress(1, 6, 0));
        sc::FormulaResultValue aRes = pFC->GetResult();
        CPPUNIT_ASSERT_EQUAL(sc::FormulaResultValue::String, aRes.meType);
        CPPUNIT_ASSERT_EQUAL(u"June"_ustr, aRes.maString.getString());
    }

    save(TestFilter::XLSX);
    xmlDocUniquePtr pDocXml = parseExport(u"xl/externalLinks/externalLink1.xml"_ustr);

    CPPUNIT_ASSERT(pDocXml);
    assertXPath(pDocXml, "/x:externalLink/x:externalBook/x:sheetNames/x:sheetName", "val",
                u"Munka1");
    assertXPath(pDocXml, "/x:externalLink/x:externalBook/x:definedNames/x:definedName", "name",
                u"MonthNames");
    // TODO: no need for the [1] external document identifier
    assertXPath(pDocXml, "/x:externalLink/x:externalBook/x:definedNames/x:definedName", "refersTo",
                u"[1]Munka1!$A$2:$A$13");
    assertXPath(pDocXml, "/x:externalLink/x:externalBook/x:sheetDataSet/x:sheetData", "sheetId",
                u"0");
    assertXPath(pDocXml, "/x:externalLink/x:externalBook/x:sheetDataSet/x:sheetData/x:row[2]", "r",
                u"3");
    assertXPathContent(
        pDocXml, "/x:externalLink/x:externalBook/x:sheetDataSet/x:sheetData/x:row[2]/x:cell/x:v",
        u"February");
}

CPPUNIT_TEST_FIXTURE(ScExportTest5, testHyperlinkLocationXLSX)
{
    createScDoc("ods/tdf143220.ods");

    save(TestFilter::XLSX);
    xmlDocUniquePtr pDoc = parseExport(u"xl/worksheets/sheet1.xml"_ustr);
    CPPUNIT_ASSERT(pDoc);

    // tdf#143220 link to sheet not valid without cell reference
    assertXPath(pDoc, "/x:worksheet/x:hyperlinks/x:hyperlink[@ref='A1']", "location", u"Sheet2!A1");

    // tdf#145079 link with defined name target didn't work because Calc added "A1" at the end
    assertXPath(pDoc, "/x:worksheet/x:hyperlinks/x:hyperlink[@ref='A2']", "location", u"name");
    assertXPath(pDoc, "/x:worksheet/x:hyperlinks/x:hyperlink[@ref='A3']", "location", u"db");
}

CPPUNIT_TEST_FIXTURE(ScExportTest5, testTdf142264ManyChartsToXLSX)
{
    // The cache size for the test should be small enough, to make sure that some charts get
    // unloaded in the process, and then loaded on demand properly (default is currently 200)
    comphelper::ScopeGuard g([]() {
        std::shared_ptr<comphelper::ConfigurationChanges> pBatch(
            comphelper::ConfigurationChanges::create());
        officecfg::Office::Common::Cache::DrawingEngine::OLE_Objects::set(200, pBatch);
        return pBatch->commit();
    });
    std::shared_ptr<comphelper::ConfigurationChanges> pBatch(
        comphelper::ConfigurationChanges::create());
    officecfg::Office::Common::Cache::DrawingEngine::OLE_Objects::set(20, pBatch);
    pBatch->commit();

    createScDoc("ods/many_charts.ods");
    saveAndReload(TestFilter::XLSX);

    cpo::uno::Reference<css::drawing::XDrawPagesSupplier> xSupplier(mxComponent,
                                                                    cpo::uno::UNO_QUERY_THROW);
    auto xDrawPages = xSupplier->getDrawPages();

    // No charts (or other objects) on the first sheet, and resp. first draw page
    cpo::uno::Reference<css::drawing::XDrawPage> xPage(xDrawPages->getDrawPageByIndex(0),
                                                       cpo::uno::UNO_SET_THROW);
    CPPUNIT_ASSERT_EQUAL(sal_Int32(0), xPage->getCount());

    // 20 charts on the second sheet, and resp. second draw page
    xPage.set(xDrawPages->getDrawPageByIndex(1), cpo::uno::UNO_SET_THROW);
    // Without the fix in place, this test would have failed with
    // - Expected: 20
    // - Actual : 0
    // Because only the last 20 charts would get exported, all on the third sheet
    CPPUNIT_ASSERT_EQUAL(sal_Int32(20), xPage->getCount());
    for (sal_Int32 i = 0; i < xPage->getCount(); ++i)
    {
        cpo::uno::Reference<css::beans::XPropertySet> xProps(xPage->getShapeByIndex(i),
                                                             cpo::uno::UNO_QUERY_THROW);
        cpo::uno::Reference<css::chart2::XChartDocument> xChart(
            xProps->getPropertyValue(u"Model"_ustr), cpo::uno::UNO_QUERY_THROW);
        const auto xDiagram = xChart->getFirstDiagram();
        CPPUNIT_ASSERT(xDiagram);

        cpo::uno::Reference<css::chart2::XCoordinateSystemContainer> xCooSysContainer(
            xDiagram, uno::UNO_QUERY_THROW);

        const auto xCooSysSeq = xCooSysContainer->getCoordinateSystems();
        for (const auto& rCooSys : xCooSysSeq)
        {
            cpo::uno::Reference<css::chart2::XChartTypeContainer> xChartTypeCont(
                rCooSys, uno::UNO_QUERY_THROW);
            cpo::uno::Sequence<uno::Reference<chart2::XChartType>> xChartTypeSeq
                = xChartTypeCont->getChartTypes();
            CPPUNIT_ASSERT(xChartTypeSeq.hasElements());
        }
    }

    // 20 charts on the third sheet, and resp. third draw page
    xPage.set(xDrawPages->getDrawPageByIndex(2), cpo::uno::UNO_SET_THROW);
    CPPUNIT_ASSERT_EQUAL(sal_Int32(20), xPage->getCount());
    for (sal_Int32 i = 0; i < xPage->getCount(); ++i)
    {
        cpo::uno::Reference<css::beans::XPropertySet> xProps(xPage->getShapeByIndex(i),
                                                             cpo::uno::UNO_QUERY_THROW);
        cpo::uno::Reference<css::chart2::XChartDocument> xChart(
            xProps->getPropertyValue(u"Model"_ustr), cpo::uno::UNO_QUERY_THROW);
        const auto xDiagram = xChart->getFirstDiagram();
        CPPUNIT_ASSERT(xDiagram);

        cpo::uno::Reference<css::chart2::XCoordinateSystemContainer> xCooSysContainer(
            xDiagram, uno::UNO_QUERY_THROW);

        const auto xCooSysSeq = xCooSysContainer->getCoordinateSystems();
        for (const auto& rCooSys : xCooSysSeq)
        {
            cpo::uno::Reference<css::chart2::XChartTypeContainer> xChartTypeCont(
                rCooSys, uno::UNO_QUERY_THROW);
            cpo::uno::Sequence<uno::Reference<chart2::XChartType>> xChartTypeSeq
                = xChartTypeCont->getChartTypes();
            CPPUNIT_ASSERT(xChartTypeSeq.hasElements());
        }
    }
}

CPPUNIT_TEST_FIXTURE(ScExportTest5, testTdf143929MultiColumnToODS)
{
    createScDoc("ods/two-col-shape.ods");

    {
        cpo::uno::Reference<css::drawing::XDrawPagesSupplier> xSupplier(mxComponent,
                                                                        cpo::uno::UNO_QUERY_THROW);
        cpo::uno::Reference<css::drawing::XDrawPage> xPage(xSupplier->getDrawPages()->getDrawPageByIndex(0),
                                                           cpo::uno::UNO_SET_THROW);
        cpo::uno::Reference<css::container::XIndexAccess> xIndexAccess(xPage,
                                                                       cpo::uno::UNO_QUERY_THROW);
        cpo::uno::Reference<css::drawing::XShape> xShape(xIndexAccess->getByIndex(0),
                                                         cpo::uno::UNO_QUERY_THROW);
        cpo::uno::Reference<css::beans::XPropertySet> xProps(xShape, cpo::uno::UNO_QUERY_THROW);
        cpo::uno::Reference<css::text::XTextColumns> xCols(
            xProps->getPropertyValue(u"TextColumns"_ustr), cpo::uno::UNO_QUERY_THROW);
        CPPUNIT_ASSERT_EQUAL(sal_Int16(2), xCols->getColumnCount());
        cpo::uno::Reference<css::beans::XPropertySet> xColProps(xCols, cpo::uno::UNO_QUERY_THROW);
        CPPUNIT_ASSERT_EQUAL(cpo::uno::Any(sal_Int32(1000)),
                             xColProps->getPropertyValue(u"AutomaticDistance"_ustr));
    }

    saveAndReload(TestFilter::ODS);
    {
        cpo::uno::Reference<css::drawing::XDrawPagesSupplier> xSupplier(mxComponent,
                                                                        cpo::uno::UNO_QUERY_THROW);
        cpo::uno::Reference<css::drawing::XDrawPage> xPage(xSupplier->getDrawPages()->getDrawPageByIndex(0),
                                                           cpo::uno::UNO_SET_THROW);
        cpo::uno::Reference<css::container::XIndexAccess> xIndexAccess(xPage,
                                                                       cpo::uno::UNO_QUERY_THROW);
        cpo::uno::Reference<css::drawing::XShape> xShape(xIndexAccess->getByIndex(0),
                                                         cpo::uno::UNO_QUERY_THROW);
        cpo::uno::Reference<css::beans::XPropertySet> xProps(xShape, cpo::uno::UNO_QUERY_THROW);

        // Without the fix in place, this would have failed with:
        //   An uncaught exception of type cpo.uno.RuntimeException
        //   - unsatisfied query for interface of type com.sun.star.text.XTextColumns!
        cpo::uno::Reference<css::text::XTextColumns> xCols(
            xProps->getPropertyValue(u"TextColumns"_ustr), cpo::uno::UNO_QUERY_THROW);
        CPPUNIT_ASSERT_EQUAL(sal_Int16(2), xCols->getColumnCount());
        cpo::uno::Reference<css::beans::XPropertySet> xColProps(xCols, cpo::uno::UNO_QUERY_THROW);
        CPPUNIT_ASSERT_EQUAL(cpo::uno::Any(sal_Int32(1000)),
                             xColProps->getPropertyValue(u"AutomaticDistance"_ustr));
    }

    xmlDocUniquePtr pXmlDoc = parseExport(u"content.xml"_ustr);
    CPPUNIT_ASSERT(pXmlDoc);
    // Without the fix in place, this would have failed with:
    //   - Expected: 1
    //   - Actual  : 0
    //   - In <>, XPath '/office:document-content/office:automatic-styles/style:style[@style:family='graphic']/
    //     style:graphic-properties/style:columns' number of nodes is incorrect
    assertXPath(
        pXmlDoc,
        "/office:document-content/office:automatic-styles/style:style[@style:family='graphic']/"
        "style:graphic-properties/style:columns",
        "column-count", u"2");
    // Only test that "column-gap" attribute exists, not its value that depends on locale (cm, in)
    getXPath(
        pXmlDoc,
        "/office:document-content/office:automatic-styles/style:style[@style:family='graphic']/"
        "style:graphic-properties/style:columns",
        "column-gap");
}

CPPUNIT_TEST_FIXTURE(ScExportTest5, testTdf142578)
{
    createScDoc("ods/tdf142578.ods");

    save(TestFilter::XLSX);
    xmlDocUniquePtr pSheet = parseExport(u"xl/worksheets/sheet1.xml"_ustr);
    CPPUNIT_ASSERT(pSheet);

    // Get DxfId for color filter
    sal_Int32 nDxfIdColorFilter
        = getXPath(pSheet, "/x:worksheet/x:autoFilter/x:filterColumn/x:colorFilter", "dxfId")
              .toInt32()
          + 1;

    // Get DxfId for conditional formatting
    sal_Int32 nDxfIdCondFormat
        = getXPath(pSheet, "/x:worksheet/x:conditionalFormatting/x:cfRule", "dxfId").toInt32() + 1;

    // Ensure they are using different dxfs
    CPPUNIT_ASSERT_MESSAGE("dxfID's should be different!", nDxfIdColorFilter != nDxfIdCondFormat);

    // Check colors used by these dxfs
    xmlDocUniquePtr pStyles = parseExport(u"xl/styles.xml"_ustr);
    CPPUNIT_ASSERT(pStyles);

    OString sDxfColorFilterXPath("/x:styleSheet/x:dxfs/x:dxf[" + OString::number(nDxfIdColorFilter)
                                 + "]/x:fill/x:patternFill/x:fgColor");
    assertXPath(pStyles, sDxfColorFilterXPath, "rgb", u"FF81D41A");

    OString sDxfCondFormatXPath("/x:styleSheet/x:dxfs/x:dxf[" + OString::number(nDxfIdCondFormat)
                                + "]/x:fill/x:patternFill/x:bgColor");
    assertXPath(pStyles, sDxfCondFormatXPath, "rgb", u"FFFFCCCC");
}

CPPUNIT_TEST_FIXTURE(ScExportTest5, testTdf145059)
{
    createScDoc("ods/tdf145059.ods");

    // Export to xlsx.
    save(TestFilter::XLSX);
    xmlDocUniquePtr pSheet = parseExport(u"xl/worksheets/sheet1.xml"_ustr);
    CPPUNIT_ASSERT(pSheet);
    xmlDocUniquePtr pStyle = parseExport(u"xl/styles.xml"_ustr);
    CPPUNIT_ASSERT(pStyle);

    sal_Int32 nColorFilterDxdId
        = getXPath(pSheet, "/x:worksheet/x:autoFilter/x:filterColumn/x:colorFilter", "dxfId")
              .toInt32();

    // Ensure that dxf id is not -1
    CPPUNIT_ASSERT(nColorFilterDxdId >= 0);

    // Find color by this dxfid
    OString sDxfIdPath = "/x:styleSheet/x:dxfs/x:dxf[" + OString::number(nColorFilterDxdId + 1)
                         + "]/x:fill/x:patternFill/x:fgColor";
    assertXPath(pStyle, sDxfIdPath, "rgb", u"FF4472C4");
}

CPPUNIT_TEST_FIXTURE(ScExportTest5, testTdf130104_XLSXIndent)
{
    createScDoc("xlsx/tdf130104_indent.xlsx");

    // Resave the xlsx file without any modification.
    save(TestFilter::XLSX);
    xmlDocUniquePtr pSheet = parseExport(u"xl/worksheets/sheet1.xml"_ustr);
    CPPUNIT_ASSERT(pSheet);
    xmlDocUniquePtr pStyle = parseExport(u"xl/styles.xml"_ustr);
    CPPUNIT_ASSERT(pStyle);

    // Check to see whether the indents remain the same as the original ones:

    // Get the style index number for cell A1
    sal_Int32 nCellA1StyleIndex
        = getXPath(pSheet, "/x:worksheet/x:sheetData/x:row[1]/x:c[1]", "s").toInt32() + 1;
    // The indent for cell A1 should be 0
    OString sStyleA1XPath
        = "/x:styleSheet/x:cellXfs/x:xf[" + OString::number(nCellA1StyleIndex) + "]/x:alignment";
    // (if this assertion fails, you should first check whether there is no style index set for this cell)
    assertXPath(pStyle, sStyleA1XPath, "indent", u"0");

    sal_Int32 nCellA3StyleIndex
        = getXPath(pSheet, "/x:worksheet/x:sheetData/x:row[3]/x:c[1]", "s").toInt32() + 1;
    // The indent for cell A3 should be 1
    OString sStyleA3XPath
        = "/x:styleSheet/x:cellXfs/x:xf[" + OString::number(nCellA3StyleIndex) + "]/x:alignment";
    assertXPath(pStyle, sStyleA3XPath, "indent", u"1");

    sal_Int32 nCellA6StyleIndex
        = getXPath(pSheet, "/x:worksheet/x:sheetData/x:row[6]/x:c[1]", "s").toInt32() + 1;
    OString sStyleA6XPath
        = "/x:styleSheet/x:cellXfs/x:xf[" + OString::number(nCellA6StyleIndex) + "]/x:alignment";
    assertXPath(pStyle, sStyleA6XPath, "indent", u"2");

    sal_Int32 nCellA9StyleIndex
        = getXPath(pSheet, "/x:worksheet/x:sheetData/x:row[9]/x:c[1]", "s").toInt32() + 1;
    OString sStyleA9XPath
        = "/x:styleSheet/x:cellXfs/x:xf[" + OString::number(nCellA9StyleIndex) + "]/x:alignment";
    assertXPath(pStyle, sStyleA9XPath, "indent", u"3");

    sal_Int32 nCellA12StyleIndex
        = getXPath(pSheet, "/x:worksheet/x:sheetData/x:row[12]/x:c[1]", "s").toInt32() + 1;
    OString sStyleA12XPath
        = "/x:styleSheet/x:cellXfs/x:xf[" + OString::number(nCellA12StyleIndex) + "]/x:alignment";
    assertXPath(pStyle, sStyleA12XPath, "indent", u"4");

    sal_Int32 nCellA15StyleIndex
        = getXPath(pSheet, "/x:worksheet/x:sheetData/x:row[15]/x:c[1]", "s").toInt32() + 1;
    OString sStyleA15XPath
        = "/x:styleSheet/x:cellXfs/x:xf[" + OString::number(nCellA15StyleIndex) + "]/x:alignment";
    assertXPath(pStyle, sStyleA15XPath, "indent", u"5");

    sal_Int32 nCellA18StyleIndex
        = getXPath(pSheet, "/x:worksheet/x:sheetData/x:row[18]/x:c[1]", "s").toInt32() + 1;
    OString sStyleA18XPath
        = "/x:styleSheet/x:cellXfs/x:xf[" + OString::number(nCellA18StyleIndex) + "]/x:alignment";
    assertXPath(pStyle, sStyleA18XPath, "indent", u"6");

    sal_Int32 nCellA21StyleIndex
        = getXPath(pSheet, "/x:worksheet/x:sheetData/x:row[21]/x:c[1]", "s").toInt32() + 1;
    OString sStyleA21XPath
        = "/x:styleSheet/x:cellXfs/x:xf[" + OString::number(nCellA21StyleIndex) + "]/x:alignment";
    assertXPath(pStyle, sStyleA21XPath, "indent", u"7");

    sal_Int32 nCellA24StyleIndex
        = getXPath(pSheet, "/x:worksheet/x:sheetData/x:row[24]/x:c[1]", "s").toInt32() + 1;
    OString sStyleA24XPath
        = "/x:styleSheet/x:cellXfs/x:xf[" + OString::number(nCellA24StyleIndex) + "]/x:alignment";
    assertXPath(pStyle, sStyleA24XPath, "indent", u"8");

    sal_Int32 nCellA27StyleIndex
        = getXPath(pSheet, "/x:worksheet/x:sheetData/x:row[27]/x:c[1]", "s").toInt32() + 1;
    OString sStyleA27XPath
        = "/x:styleSheet/x:cellXfs/x:xf[" + OString::number(nCellA27StyleIndex) + "]/x:alignment";
    assertXPath(pStyle, sStyleA27XPath, "indent", u"9");

    sal_Int32 nCellA30StyleIndex
        = getXPath(pSheet, "/x:worksheet/x:sheetData/x:row[30]/x:c[1]", "s").toInt32() + 1;
    OString sStyleA30XPath
        = "/x:styleSheet/x:cellXfs/x:xf[" + OString::number(nCellA30StyleIndex) + "]/x:alignment";
    assertXPath(pStyle, sStyleA30XPath, "indent", u"10");
}

CPPUNIT_TEST_FIXTURE(ScExportTest5, testWholeRowBold)
{
    createScDoc();

    {
        ScDocument* pDoc = getScDoc();

        // Make entire second row bold.
        ScPatternAttr boldAttr(pDoc->getCellAttributeHelper());
        boldAttr.ItemSetPut(SvxWeightItem(WEIGHT_BOLD, ATTR_FONT_WEIGHT));
        pDoc->ApplyPatternAreaTab(0, 1, pDoc->MaxCol(), 1, 0, boldAttr);
    }

    saveAndReload(TestFilter::ODS);
    ScDocument* pDoc = getScDoc();
    CPPUNIT_ASSERT_EQUAL(SCCOL(INITIALCOLCOUNT), pDoc->GetAllocatedColumnsCount(0));
    vcl::Font aFont;
    pDoc->GetPattern(pDoc->MaxCol(), 1, 0)->fillFontOnly(aFont);
    CPPUNIT_ASSERT_EQUAL_MESSAGE("font should be bold", WEIGHT_BOLD,
                                 aFont.GetWeightMaybeAskConfig());

    saveAndReload(TestFilter::XLSX);
    pDoc = getScDoc();
    CPPUNIT_ASSERT_EQUAL(SCCOL(INITIALCOLCOUNT), pDoc->GetAllocatedColumnsCount(0));
    pDoc->GetPattern(pDoc->MaxCol(), 1, 0)->fillFontOnly(aFont);
    CPPUNIT_ASSERT_EQUAL_MESSAGE("font should be bold", WEIGHT_BOLD,
                                 aFont.GetWeightMaybeAskConfig());
}

CPPUNIT_TEST_FIXTURE(ScExportTest5, testWholeSheetBoldWithColumnWidths)
{
    createScDoc();

    {
        ScDocument* pDoc = getScDoc();

        // Make every column bold, and give two columns their own width, so the XLSX export writes
        // the bold format in several col elements.
        ScPatternAttr boldAttr(pDoc->getCellAttributeHelper());
        boldAttr.ItemSetPut(SvxWeightItem(WEIGHT_BOLD, ATTR_FONT_WEIGHT));
        pDoc->ApplyPatternAreaTab(0, 0, pDoc->MaxCol(), pDoc->MaxRow(), 0, boldAttr);
        pDoc->SetColWidth(1000, 0, 3000);
        pDoc->SetColWidth(2000, 0, 4000);
    }

    saveAndReload(TestFilter::XLSX);
    ScDocument* pDoc = getScDoc();
    CPPUNIT_ASSERT_EQUAL(SCCOL(INITIALCOLCOUNT), pDoc->GetAllocatedColumnsCount(0));
    CPPUNIT_ASSERT(pDoc->GetColWidth(1000, 0) > pDoc->GetColWidth(1500, 0));
    vcl::Font aFont;
    pDoc->GetPattern(1500, 0, 0)->fillFontOnly(aFont);
    CPPUNIT_ASSERT_EQUAL_MESSAGE("font should be bold", WEIGHT_BOLD,
                                 aFont.GetWeightMaybeAskConfig());
    pDoc->GetPattern(pDoc->MaxCol(), 0, 0)->fillFontOnly(aFont);
    CPPUNIT_ASSERT_EQUAL_MESSAGE("font should be bold", WEIGHT_BOLD,
                                 aFont.GetWeightMaybeAskConfig());
}

CPPUNIT_TEST_FIXTURE(ScExportTest5, testXlsxRowsOrder)
{
    createScDoc("xlsx/tdf58243.xlsx");
    // Make sure code in SheetDataBuffer doesn't assert columns/rows sorting.
    save(TestFilter::XLSX);
}

CPPUNIT_TEST_FIXTURE(ScExportTest5, testTdf91286)
{
    createScDoc("ods/tdf91286.ods");
    save(TestFilter::XLSX);

    Reference<packages::zip::XZipFileAccess> xNameAccess
        = packages::zip::ZipFileAccess::createWithURL(comphelper::getComponentContext(m_xSFactory),
                                                      maTempFile.GetURL());
    const Sequence<OUString> aNames(xNameAccess->getElementNames());
    int nImageFiles = 0;
    for (const auto& rElementName : aNames)
        if (rElementName.startsWith("xl/media/image"))
            nImageFiles++;

    // Without the accompanying fix in place, this test would have failed with:
    // - Expected: 1
    // - Actual  : 2
    // i.e. the embedded picture would have been saved twice.
    CPPUNIT_ASSERT_EQUAL(1, nImageFiles);
}

CPPUNIT_TEST_FIXTURE(ScExportTest5, testTdf148820)
{
    createScDoc("xlsx/tdf148820.xlsx");
    save(TestFilter::XLSX);
    xmlDocUniquePtr pSheet = parseExport(u"xl/worksheets/sheet1.xml"_ustr);
    CPPUNIT_ASSERT(pSheet);

    CPPUNIT_ASSERT_EQUAL(u"20"_ustr,
                         getXPathContent(pSheet, "count(/x:worksheet/x:conditionalFormatting)"));
    CPPUNIT_ASSERT_EQUAL(
        u"20"_ustr,
        getXPathContent(pSheet, "count(/x:worksheet/x:conditionalFormatting/x:cfRule)"));
    sal_Int32 nDxfIdCondFormatFirst
        = getXPath(pSheet, "/x:worksheet/x:conditionalFormatting[1]/x:cfRule", "dxfId").toInt32()
          + 1;
    sal_Int32 nDxfIdCondFormatLast
        = getXPath(pSheet, "/x:worksheet/x:conditionalFormatting[5]/x:cfRule", "dxfId").toInt32()
          + 1;

    xmlDocUniquePtr pStyles = parseExport(u"xl/styles.xml"_ustr);
    CPPUNIT_ASSERT(pStyles);

    OString sDxfCondFormatXPath("/x:styleSheet/x:dxfs/x:dxf["
                                + OString::number(nDxfIdCondFormatFirst)
                                + "]/x:fill/x:patternFill/x:bgColor");
    assertXPath(pStyles, sDxfCondFormatXPath, "rgb", u"FF53B5A9");
    sDxfCondFormatXPath
        = OString("/x:styleSheet/x:dxfs/x:dxf[" + OString::number(nDxfIdCondFormatLast)
                  + "]/x:fill/x:patternFill/x:bgColor");
    assertXPath(pStyles, sDxfCondFormatXPath, "rgb", u"FFA30000");
}

namespace
{
void lcl_TestNumberFormat(const ScDocument& rDoc, const OUString& rFormatStrOK)
{
    sal_uInt32 nNumberFormat = rDoc.GetNumberFormat(0, 0, 0);
    const SvNumberformat* pNumberFormat = rDoc.GetFormatTable()->GetEntry(nNumberFormat);
    const OUString& rFormatStr = pNumberFormat->GetFormatstring();

    CPPUNIT_ASSERT_EQUAL(rFormatStrOK, rFormatStr);
}

void lcl_SetNumberFormat(ScDocument& rDoc, const OUString& rFormat)
{
    sal_Int32 nCheckPos;
    SvNumFormatType nType;
    sal_uInt32 nFormat;
    OUString aNewFormat = rFormat;
    SvNumberFormatter* pFormatter = rDoc.GetFormatTable();
    if (pFormatter)
    {
        pFormatter->PutEntry(aNewFormat, nCheckPos, nType, nFormat);
        rDoc.SetNumberFormat(ScAddress(0, 0, 0), nFormat);
    }
}
}

CPPUNIT_TEST_FIXTURE(ScExportTest5, testBlankInExponent)
{
    createScDoc("ods/tdf156449-Blank-In-Exponent.ods");

    // save to ODS and reload
    saveAndReload(TestFilter::ODS);
    lcl_TestNumberFormat(*getScDoc(), u"0.00E+?0"_ustr);
    lcl_SetNumberFormat(*getScDoc(), u"0.00E+??"_ustr);
    // at least one '0' in exponent
    saveAndReload(TestFilter::ODS);
    lcl_TestNumberFormat(*getScDoc(), u"0.00E+?0"_ustr);

    // save to XLSX and reload
    saveAndReload(TestFilter::XLSX);
    lcl_TestNumberFormat(*getScDoc(), u"0.00E+?0"_ustr);
}

CPPUNIT_TEST_FIXTURE(ScExportTest5, testSecondsWithoutTruncateAndDecimals)
{
    createScDoc("xlsx/seconds-without-truncate-and-decimals.xlsx");
    lcl_TestNumberFormat(*getScDoc(), u"[SS].00"_ustr);

    // save to ODS and reload
    saveAndReload(TestFilter::ODS);
    lcl_TestNumberFormat(*getScDoc(), u"[SS].00"_ustr);
}

CPPUNIT_TEST_FIXTURE(ScExportTest5, testBlankWidthCharacter)
{
    createScDoc("ods/tdf152724-Blank-width-char.ods");

    // save to ODS and reload
    saveAndReload(TestFilter::ODS);
    lcl_TestNumberFormat(*getScDoc(), u"[>0]_-?0;[<0]-?0;_-?0;@"_ustr);

    // save to XLSX and reload
    saveAndReload(TestFilter::XLSX);
    lcl_TestNumberFormat(*getScDoc(), u"_-?0;-?0;_-?0;@"_ustr);

    createScDoc("ods/tdf170670-Blank-width-char.ods");

    // save to ODS and reload
    saveAndReload(TestFilter::ODS);
    lcl_TestNumberFormat(*getScDoc(), u"[>0]#,##0_);[<0](#,##0);\"-\"_)"_ustr);

    // save to XLSX and reload
    saveAndReload(TestFilter::XLSX);
    lcl_TestNumberFormat(*getScDoc(), u"#,##0_);\\(#,##0\\);-_)"_ustr);
}

CPPUNIT_TEST_FIXTURE(ScExportTest5, testEmbeddedTextInDecimal)
{
    createScDoc("xlsx/embedded-text-in-decimal.xlsx");
    lcl_TestNumberFormat(*getScDoc(), u"#,##0.000\" \"###\" \"###"_ustr);

    // save to ODS and reload
    saveAndReload(TestFilter::ODS);
    lcl_TestNumberFormat(*getScDoc(), u"#,##0.000\" \"###\" \"###"_ustr);
}

CPPUNIT_TEST_FIXTURE(ScExportTest5, testLowercaseExponent)
{
    createScDoc("ods/tdf153993-Exponent-lower-case.ods");

    // save to ODS and reload
    saveAndReload(TestFilter::ODS);
    lcl_TestNumberFormat(*getScDoc(), u"0.000\" \"000\" \"e+\" \"0"_ustr);

    // save to XLSX and reload
    // lower case not preserve in XLSX
    saveAndReload(TestFilter::XLSX);
    lcl_TestNumberFormat(*getScDoc(), u"0.000 000 E+ 0"_ustr);
}

CPPUNIT_TEST_FIXTURE(ScExportTest5, testTotalsRowFunction)
{
    createScDoc("xlsx/totalsRowFunction.xlsx");
    saveAndReload(TestFilter::XLSX);
    {
        xmlDocUniquePtr pDocXml = parseExport(u"xl/tables/table1.xml"_ustr);
        CPPUNIT_ASSERT(pDocXml);
        assertXPath(pDocXml, "/x:table/x:tableColumns/x:tableColumn[5]", "totalsRowFunction",
                    u"sum");
    }
    ScDocument* pDoc = getScDoc();
    pDoc->InsertCol(ScRange(3, 0, 0, 3, pDoc->MaxRow(), 0)); // Insert col 4
    saveAndReload(TestFilter::XLSX);
    {
        xmlDocUniquePtr pDocXml = parseExport(u"xl/tables/table1.xml"_ustr);
        CPPUNIT_ASSERT(pDocXml);
        assertXPathNoAttribute(pDocXml, "/x:table/x:tableColumns/x:tableColumn[5]",
                               "totalsRowFunction");
        assertXPath(pDocXml, "/x:table/x:tableColumns/x:tableColumn[6]", "totalsRowFunction",
                    u"sum");
    }
}

CPPUNIT_TEST_FIXTURE(ScExportTest5, testTotalsRowShown)
{
    createScDoc("xlsx/totalsRowShown.xlsx");
    saveAndReload(TestFilter::XLSX);
    {
        xmlDocUniquePtr pDocXml = parseExport(u"xl/tables/table1.xml"_ustr);
        CPPUNIT_ASSERT(pDocXml);
        assertXPathNoAttribute(pDocXml, "/x:table", "totalsRowShown");
    }
}

CPPUNIT_TEST_FIXTURE(ScExportTest5, testTdf167689_xmlMaps_and_xmlColumnPr)
{
    createScDoc("xlsx/tdf167689_xmlMaps_and_xmlColumnPr.xlsx");
    save(TestFilter::XLSX);

    // xl/xmlMaps.xml
    xmlDocUniquePtr pDocXml = parseExport(u"xl/xmlMaps.xml"_ustr);
    CPPUNIT_ASSERT(pDocXml);

    assertXPath(pDocXml,
                "/x:MapInfo/Schema/xsd:schema/xsd:element/xsd:complexType/xsd:sequence/xsd:element/"
                "xsd:complexType/xsd:sequence/xsd:element[3]/xsd:complexType/xsd:sequence/"
                "xsd:element[1]",
                "name", u"Code");

    // xl/tables/table1.xml
    xmlDocUniquePtr pDocXmlTables = parseExport(u"xl/tables/table1.xml"_ustr);
    CPPUNIT_ASSERT(pDocXmlTables);

    // test xpath attribute of <xmlColumnPr>
    assertXPath(pDocXmlTables, "/x:table/x:tableColumns/x:tableColumn[1]/x:xmlColumnPr", "xpath",
                u"/DataList/TransactionTypeList/TransactionType/Code");

    // test tableType attribute of <table>
    assertXPath(pDocXmlTables, "/x:table", "tableType", u"xml");

    // test uniqueName attribute of <tableColumn>
    assertXPath(pDocXmlTables, "/x:table/x:tableColumns/x:tableColumn[2]", "uniqueName",
                u"Description");
}

CPPUNIT_TEST_FIXTURE(ScExportTest5, testTdf167689_tableType)
{
    createScDoc("xlsx/tdf167689_tableType.xlsx");
    save(TestFilter::XLSX);

    xmlDocUniquePtr pDocXmlTables = parseExport(u"xl/tables/table1.xml"_ustr);
    CPPUNIT_ASSERT(pDocXmlTables);

    // if the source document does not have tableType attribute in <table> node,
    // it shouldn't exist in the exported document either.
    assertXPathNoAttribute(pDocXmlTables, "/x:table", "tableType");

    // if there is no tableType, there should not be any uniqueName attribute in <tableColumn>
    assertXPathNoAttribute(pDocXmlTables, "/x:table/x:tableColumns/x:tableColumn[1]", "uniqueName");
    assertXPathNoAttribute(pDocXmlTables, "/x:table/x:tableColumns/x:tableColumn[2]", "uniqueName");
}

CPPUNIT_TEST_FIXTURE(ScExportTest5, testAutofilterHiddenButton)
{
    createScDoc("xlsx/hiddenButton.xlsx");
    saveAndReload(TestFilter::XLSX);
    xmlDocUniquePtr pDocXml = parseExport(u"xl/tables/table1.xml"_ustr);
    CPPUNIT_ASSERT(pDocXml);
    for (int i = 1; i <= 5; i++)
    {
        OString sPath
            = OString::Concat("/x:table/x:autoFilter/x:filterColumn[") + OString::number(i) + "]";
        assertXPath(pDocXml, sPath, "hiddenButton", u"1");
    }
}

CPPUNIT_TEST_FIXTURE(ScExportTest5, testTableFilterButtonsOff)
{
    createScDoc("xlsx/tableFilterButtonsOff.xlsx");
    ScDocument* pDoc = getScDoc();
    ScDBData* pDBData = pDoc->GetDBCollection()->getNamedDBs().findByUpperName(u"TABLE1"_ustr);
    CPPUNIT_ASSERT(pDBData);
    CPPUNIT_ASSERT(!pDBData->HasAutoFilter());

    saveAndReload(TestFilter::XLSX);

    pDoc = getScDoc();
    pDBData = pDoc->GetDBCollection()->getNamedDBs().findByUpperName(u"TABLE1"_ustr);
    CPPUNIT_ASSERT(pDBData);
    CPPUNIT_ASSERT(!pDBData->HasAutoFilter());

    // the hidden buttons have to survive the export, not drop the whole element
    xmlDocUniquePtr pDocXml = parseExport(u"xl/tables/table1.xml"_ustr);
    CPPUNIT_ASSERT(pDocXml);
    assertXPath(pDocXml, "/x:table/x:autoFilter", "ref", u"H6:J10");
    assertXPath(pDocXml, "/x:table/x:autoFilter/x:filterColumn", 3);
    assertXPath(pDocXml, "/x:table/x:autoFilter/x:filterColumn[1]", "colId", u"0");
    assertXPath(pDocXml, "/x:table/x:autoFilter/x:filterColumn[1]", "hiddenButton", u"1");
    assertXPath(pDocXml, "/x:table/x:autoFilter/x:filterColumn[2]", "colId", u"1");
    assertXPath(pDocXml, "/x:table/x:autoFilter/x:filterColumn[2]", "hiddenButton", u"1");
    assertXPath(pDocXml, "/x:table/x:autoFilter/x:filterColumn[3]", "colId", u"2");
    assertXPath(pDocXml, "/x:table/x:autoFilter/x:filterColumn[3]", "hiddenButton", u"1");

    // except when there's no header row
    pDocXml = parseExport(u"xl/tables/table2.xml"_ustr);
    CPPUNIT_ASSERT(pDocXml);
    assertXPath(pDocXml, "/x:table", "headerRowCount", u"0");
    assertXPath(pDocXml, "/x:table/x:autoFilter", 0);
}

CPPUNIT_TEST_FIXTURE(ScExportTest5, testTableFilterButtonsOn)
{
    createScDoc("xlsx/tableFilterButtonsOn.xlsx");
    ScDocument* pDoc = getScDoc();
    ScDBData* pDBData = pDoc->GetDBCollection()->getNamedDBs().findByUpperName(u"TABLE1"_ustr);
    CPPUNIT_ASSERT(pDBData);
    CPPUNIT_ASSERT(pDBData->HasAutoFilter());

    saveAndReload(TestFilter::XLSX);

    pDoc = getScDoc();
    pDBData = pDoc->GetDBCollection()->getNamedDBs().findByUpperName(u"TABLE1"_ustr);
    CPPUNIT_ASSERT(pDBData);
    CPPUNIT_ASSERT(pDBData->HasAutoFilter());

    xmlDocUniquePtr pDocXml = parseExport(u"xl/tables/table1.xml"_ustr);
    CPPUNIT_ASSERT(pDocXml);
    assertXPath(pDocXml, "/x:table/x:autoFilter", "ref", u"H6:J10");
    assertXPath(pDocXml, "/x:table/x:autoFilter/x:filterColumn", 0);
}

CPPUNIT_TEST_FIXTURE(ScExportTest5, testTableHiddenButtonWithCriteria)
{
    createScDoc("xlsx/tableHiddenButtonWithCriteria.xlsx");

    saveAndReload(TestFilter::XLSX);

    xmlDocUniquePtr pDocXml = parseExport(u"xl/tables/table1.xml"_ustr);
    CPPUNIT_ASSERT(pDocXml);
    assertXPath(pDocXml, "/x:table/x:autoFilter/x:filterColumn", 3);
    assertXPath(pDocXml, "/x:table/x:autoFilter/x:filterColumn[@colId='0']", 1);
    assertXPath(pDocXml, "/x:table/x:autoFilter/x:filterColumn[@colId='1']", 1);
    assertXPath(pDocXml, "/x:table/x:autoFilter/x:filterColumn[@colId='2']", 1);
    assertXPath(pDocXml, "/x:table/x:autoFilter/x:filterColumn[@colId='0']", "hiddenButton", u"1");
    assertXPath(pDocXml, "/x:table/x:autoFilter/x:filterColumn[@colId='1']", "hiddenButton", u"1");
    assertXPath(pDocXml, "/x:table/x:autoFilter/x:filterColumn[@colId='2']", "hiddenButton", u"1");

    // the criteria have to stay on that one column
    assertXPath(pDocXml, "/x:table/x:autoFilter/x:filterColumn[@colId='0']/x:filters/x:filter", 2);
    assertXPath(pDocXml, "/x:table/x:autoFilter/x:filterColumn[@colId='0']/x:filters/x:filter[1]",
                "val", u"4");
    assertXPath(pDocXml, "/x:table/x:autoFilter/x:filterColumn[@colId='0']/x:filters/x:filter[2]",
                "val", u"5");
}

CPPUNIT_TEST_FIXTURE(ScExportTest5, testAutofilterShowButton)
{
    createScDoc("xlsx/autofilterShowButton.xlsx");
    saveAndReload(TestFilter::XLSX);
    xmlDocUniquePtr pDocXml = parseExport(u"xl/worksheets/sheet1.xml"_ustr);
    CPPUNIT_ASSERT(pDocXml);

    assertXPath(pDocXml, "/x:worksheet/x:autoFilter/x:filterColumn", 4);

    assertXPath(pDocXml, "/x:worksheet/x:autoFilter/x:filterColumn[1]", "colId", u"3");
    assertXPath(pDocXml, "/x:worksheet/x:autoFilter/x:filterColumn[1]", "hiddenButton", u"1");
    assertXPath(pDocXml, "/x:worksheet/x:autoFilter/x:filterColumn[2]", "colId", u"4");
    assertXPath(pDocXml, "/x:worksheet/x:autoFilter/x:filterColumn[2]", "hiddenButton", u"1");
    assertXPath(pDocXml, "/x:worksheet/x:autoFilter/x:filterColumn[3]", "colId", u"8");
    assertXPath(pDocXml, "/x:worksheet/x:autoFilter/x:filterColumn[3]", "hiddenButton", u"1");
    assertXPath(pDocXml, "/x:worksheet/x:autoFilter/x:filterColumn[4]", "colId", u"9");
    assertXPath(pDocXml, "/x:worksheet/x:autoFilter/x:filterColumn[4]", "hiddenButton", u"1");
}

CPPUNIT_TEST_FIXTURE(ScExportTest5, testShapeStyles)
{
    createScDoc();

    {
        uno::Reference<lang::XMultiServiceFactory> xMSF(mxComponent, uno::UNO_QUERY_THROW);
        uno::Reference<style::XStyleFamiliesSupplier> xStyleFamiliesSupplier(mxComponent,
                                                                             uno::UNO_QUERY_THROW);
        uno::Reference<container::XNameContainer> xGraphicStyles(
            xStyleFamiliesSupplier->getStyleFamilies()->getStyleFamilyByName(u"GraphicStyles"_ustr),
            uno::UNO_QUERY_THROW);

        // create styles
        uno::Reference<style::XStyle> xStyle(
            xMSF->createInstance(u"com.sun.star.style.GraphicStyle"_ustr), uno::UNO_QUERY_THROW);
        xGraphicStyles->insertByName(u"MyStyle1"_ustr, Any(xStyle));
        uno::Reference<beans::XPropertySet> xPropertySet(xStyle, uno::UNO_QUERY_THROW);
        xPropertySet->setPropertyValue(u"FillColor"_ustr, Any(COL_RED));
        xPropertySet->setPropertyValue(u"FillTransparence"_ustr, Any(sal_Int16(40)));

        xStyle.set(xMSF->createInstance(u"com.sun.star.style.GraphicStyle"_ustr),
                   uno::UNO_QUERY_THROW);
        xGraphicStyles->insertByName(u"MyStyle2"_ustr, Any(xStyle));
        xStyle->setParentStyle(u"MyStyle1"_ustr);

        xStyle.set(xMSF->createInstance(u"com.sun.star.style.GraphicStyle"_ustr),
                   uno::UNO_QUERY_THROW);
        xGraphicStyles->insertByName(u"MyStyle3"_ustr, Any(xStyle));
        xStyle->setParentStyle(u"MyStyle2"_ustr);

        // create shape
        uno::Reference<drawing::XShape> xShape(
            xMSF->createInstance(u"com.sun.star.drawing.RectangleShape"_ustr),
            uno::UNO_QUERY_THROW);

        uno::Reference<drawing::XDrawPagesSupplier> xDPS(mxComponent, uno::UNO_QUERY_THROW);
        uno::Reference<drawing::XDrawPage> xShapes(xDPS->getDrawPages()->getDrawPageByIndex(0),
                                                 uno::UNO_SET_THROW);
        xShapes->add(xShape);
        uno::Reference<beans::XPropertySet>(xShape, uno::UNO_QUERY_THROW)
            ->setPropertyValue(u"Style"_ustr, Any(xStyle));
    }

    saveAndReload(TestFilter::ODS);

    {
        uno::Reference<drawing::XDrawPagesSupplier> xDPS(mxComponent, uno::UNO_QUERY_THROW);
        uno::Reference<drawing::XShapes> xShapes(xDPS->getDrawPages()->getDrawPageByIndex(0),
                                                 uno::UNO_SET_THROW);
        uno::Reference<beans::XPropertySet> xShape(xShapes->getShapeByIndex(0), uno::UNO_QUERY_THROW);

        // check style hierarchy
        uno::Reference<style::XStyle> xStyle(xShape->getPropertyValue(u"Style"_ustr),
                                             uno::UNO_QUERY_THROW);
        CPPUNIT_ASSERT_EQUAL(u"MyStyle3"_ustr, xStyle->getName());
        CPPUNIT_ASSERT_EQUAL(u"MyStyle2"_ustr, xStyle->getParentStyle());

        // check that styles have effect on shapes
        Color nColor;
        xShape->getPropertyValue(u"FillColor"_ustr) >>= nColor;
        CPPUNIT_ASSERT_EQUAL(COL_RED, nColor);
        CPPUNIT_ASSERT_EQUAL(sal_Int16(40),
                             xShape->getPropertyValue(u"FillTransparence"_ustr).get<sal_Int16>());
    }
}

CPPUNIT_TEST_FIXTURE(ScExportTest5, testCommentStyles)
{
    createScDoc("ods/comment.ods");

    {
        ScDocument* pDoc = getScDoc();

        ScAddress aPos(0, 0, 0);
        ScPostIt* pNote = pDoc->GetNote(aPos);
        CPPUNIT_ASSERT(pNote);

        auto pCaption = pNote->GetCaption();
        if (comphelper::COKit::isActive())
        {
            // Under the kit, the captions are not created automatically
            CPPUNIT_ASSERT(!pCaption);
            pCaption = pNote->GetOrCreateCaption(aPos);
        }
        CPPUNIT_ASSERT(pCaption);

        // Check that we don't keep the shadow attribute as DF
        // (see ScNoteUtil::CreateNoteFromCaption)
        CPPUNIT_ASSERT_LESSEQUAL(SfxItemState::DEFAULT,
                                 pCaption->GetMergedItemSet().GetItemState(SDRATTR_SHADOW, false));

        auto pStyleSheet
            = &pDoc->GetStyleSheetPool()->Make(u"MyStyle1"_ustr, SfxStyleFamily::Frame);
        auto& rSet = pStyleSheet->GetItemSet();
        rSet.Put(SvxFontHeightItem(1129, 100, EE_CHAR_FONTHEIGHT));

        pCaption->SetStyleSheet(static_cast<SfxStyleSheet*>(pStyleSheet), false);

        // Hidden comments use different code path on import
        pNote->ShowCaption(aPos, false);
    }

    saveAndReload(TestFilter::ODS);

    {
        ScDocument aDoc;
        aDoc.InitDrawLayer();
        aDoc.TransferTab(*getScDoc(), 0, 0);

        ScAddress aPos(0, 0, 0);
        ScPostIt* pNote = aDoc.GetNote(aPos);
        CPPUNIT_ASSERT(pNote);

        auto pCaption = pNote->GetOrCreateCaption(aPos);
        CPPUNIT_ASSERT(pCaption);

        // Check that the style was imported, and survived copying
        CPPUNIT_ASSERT_EQUAL(u"MyStyle1"_ustr, pCaption->GetStyleSheet()->GetName());
    }

    saveAndReload(TestFilter::XLSX);

    {
        ScDocument* pDoc = getScDoc();

        ScAddress aPos(0, 0, 0);
        ScPostIt* pNote = pDoc->GetNote(aPos);
        CPPUNIT_ASSERT(pNote);

        auto pCaption = pNote->GetOrCreateCaption(aPos);
        CPPUNIT_ASSERT(pCaption);

        // Check that the style formatting is preserved
        CPPUNIT_ASSERT_EQUAL(sal_uInt32(1129),
                             pCaption->GetMergedItemSet().Get(EE_CHAR_FONTHEIGHT).GetHeight());
    }
}

CPPUNIT_TEST_FIXTURE(ScExportTest5, testTdf119565)
{
    createScDoc("xlsx/tdf119565.xlsx");
    saveAndReload(TestFilter::XLSX);

    uno::Reference<drawing::XDrawPagesSupplier> xDoc(mxComponent, uno::UNO_QUERY_THROW);
    uno::Reference<drawing::XDrawPage> xPage(xDoc->getDrawPages()->getDrawPageByIndex(0),
                                             uno::UNO_SET_THROW);
    uno::Reference<beans::XPropertySet> xShapeProps(xPage->getShapeByIndex(0), uno::UNO_QUERY_THROW);

    // Without the accompanying fix in place, this test would have failed with:
    // - Expected: 35
    // - Actual  : 0
    // i.e. line width inherited from theme lost after export.
    CPPUNIT_ASSERT_EQUAL(sal_Int32(35),
                         xShapeProps->getPropertyValue(u"LineWidth"_ustr).get<sal_Int32>());

    // Without the accompanying fix in place, this test would have failed with:
    // - Expected: 3
    // - Actual  : 4
    // i.e. line joint inherited from theme lost after export.
    CPPUNIT_ASSERT_EQUAL(
        drawing::LineJoint_MITER,
        xShapeProps->getPropertyValue(u"LineJoint"_ustr).get<drawing::LineJoint>());
}

CPPUNIT_TEST_FIXTURE(ScExportTest5, testTdf152980)
{
    createScDoc("csv/tdf152980.csv");
    ScDocShell* pDocSh = getScDocShell();
    pDocSh->DoHardRecalc();
    saveAndReload(TestFilter::XLSX);
    pDocSh = getScDocShell();
    pDocSh->DoHardRecalc();

    ScDocument* pDoc = getScDoc();

    // - Expected: The part between a and b does not change
    // - Actual  : Only the characters a and b remain
    CPPUNIT_ASSERT_EQUAL(u"a_x1_b"_ustr, pDoc->GetString(0, 0, 0));
    CPPUNIT_ASSERT_EQUAL(u"a_x01_b"_ustr, pDoc->GetString(0, 1, 0));
    CPPUNIT_ASSERT_EQUAL(u"a_x001_b"_ustr, pDoc->GetString(0, 2, 0));

    // The character code does not change in both cases
    CPPUNIT_ASSERT_EQUAL(u"a_x0001_b"_ustr, pDoc->GetString(0, 3, 0));

    // The escape characters are handled correctly in both cases
    CPPUNIT_ASSERT_EQUAL(u"a_xfoo\nb"_ustr, pDoc->GetString(0, 4, 0));
    CPPUNIT_ASSERT_EQUAL(u"a\tb"_ustr, pDoc->GetString(0, 5, 0));
    CPPUNIT_ASSERT_EQUAL(u"a\nb"_ustr, pDoc->GetString(0, 6, 0));
    CPPUNIT_ASSERT_EQUAL(u"a\n\nb"_ustr, pDoc->GetString(0, 7, 0));

    // LO doesn't require "wrap text" to display multiline content. Excel does.
    // tdf#161453: ensure A8 was set to wrap text, so Excel doesn't display as single line
    SCTAB nTab = 0;
    SCROW nRow = 7;
    CPPUNIT_ASSERT(pDoc->GetAttr(0, nRow, nTab, ATTR_LINEBREAK).GetValue());
    // Without the fix, this was a single line high (446). It should be 3 lines high (1236).
    int nHeight = convertTwipToMm100(pDoc->GetRowHeight(nRow, nTab, false));
    CPPUNIT_ASSERT_GREATER(1000, nHeight);
}

CPPUNIT_TEST_FIXTURE(ScExportTest5, testTdf100034)
{
    createScDoc("xlsx/tdf100034.xlsx");
    ScDocument* pDoc = getScDoc();

    // Clear print ranges (Format - Print Ranges - Clear)
    dispatchCommand(mxComponent, u".uno:DeletePrintArea"_ustr, {});

    // Save and load back
    saveAndReload(TestFilter::XLSX);

    // Check if the same print ranges are present
    pDoc = getScDoc();
    CPPUNIT_ASSERT_EQUAL(static_cast<sal_uInt16>(0), pDoc->GetPrintRangeCount(0));
}

CPPUNIT_TEST_FIXTURE(ScExportTest5, testTdf157318)
{
    // This document has 2 named ranges; Test1 is global; Test2 is linked to Sheet1)
    createScDoc("ods/tdf157318.ods");
    ScDocument* pDoc = getScDoc();

    // Save as XLSX and load back
    saveAndReload(TestFilter::XLSX);
    pDoc = getScDoc();

    // Check if there is one global named range
    CPPUNIT_ASSERT_EQUAL(static_cast<sal_uInt16>(1),
                         static_cast<sal_uInt16>(pDoc->GetRangeName().size()));

    // Check if there is one named range in the first sheet
    CPPUNIT_ASSERT_EQUAL(static_cast<sal_uInt16>(1),
                         static_cast<sal_uInt16>(pDoc->GetRangeName(0)->size()));
}

CPPUNIT_TEST_FIXTURE(ScExportTest5, testChangesAuthorDate)
{
    createScDoc("ods/change-tracking.ods");

    auto pBatch(comphelper::ConfigurationChanges::create());
    // Remove all personal info
    officecfg::Office::Common::Security::Scripting::RemovePersonalInfoOnSaving::set(true, pBatch);
    pBatch->commit();

    save(TestFilter::ODS);
    xmlDocUniquePtr pXmlDoc = parseExport(u"content.xml"_ustr);
    CPPUNIT_ASSERT(pXmlDoc);

    assertXPathContent(pXmlDoc,
                       "/office:document-content/office:body/office:spreadsheet/"
                       "table:tracked-changes/table:cell-content-change[1]/office:change-info/"
                       "dc:creator",
                       u"Author1");
    assertXPathContent(pXmlDoc,
                       "/office:document-content/office:body/office:spreadsheet/"
                       "table:tracked-changes/table:cell-content-change[1]/office:change-info/"
                       "dc:date",
                       u"1970-01-01T12:00:00");

    // Reset config change
    officecfg::Office::Common::Security::Scripting::RemovePersonalInfoOnSaving::set(false, pBatch);
    pBatch->commit();
}

CPPUNIT_TEST_FIXTURE(ScExportTest5, testChangesAuthorDateXLSX)
{
    createScDoc("xlsx/change-tracking.xlsx");

    auto pBatch(comphelper::ConfigurationChanges::create());
    // Remove all personal info
    officecfg::Office::Common::Security::Scripting::RemovePersonalInfoOnSaving::set(true, pBatch);
    pBatch->commit();

    save(TestFilter::XLSX);
    xmlDocUniquePtr pXmlDoc = parseExport(u"xl/revisions/revisionHeaders.xml"_ustr);
    CPPUNIT_ASSERT(pXmlDoc);

    assertXPath(pXmlDoc, "/x:headers/x:header[1]", "userName", u"Author1");
    assertXPath(pXmlDoc, "/x:headers/x:header[1]", "dateTime", u"1970-01-01T12:00:00.000000000Z");

    // Reset config change
    officecfg::Office::Common::Security::Scripting::RemovePersonalInfoOnSaving::set(false, pBatch);
    pBatch->commit();
}

CPPUNIT_TEST_FIXTURE(ScExportTest5, testTdf163554)
{
    createScDoc("xlsx/tdf163554.xlsx");
    ScDocument* pDoc = getScDoc();

    // Without the fix in place, this test would have failed with
    // - Expected: =SUM($'time (misc) - last'.B1:$'time (pnrst)'.B1)
    // - Actual  : =SUM('time (pnrst)':$'time (misc) - last'.B1:B1)
    CPPUNIT_ASSERT_EQUAL(u"=SUM($'time (misc) - last'.B1:$'time (pnrst)'.B1)"_ustr,
                         pDoc->GetFormula(0, 0, 0));
    CPPUNIT_ASSERT_EQUAL(u"7"_ustr, pDoc->GetString(ScAddress(0, 0, 0)));

    saveAndReload(TestFilter::XLSX);
    pDoc = getScDoc();

    CPPUNIT_ASSERT_EQUAL(u"=SUM($'time (misc) - last'.B1:$'time (pnrst)'.B1)"_ustr,
                         pDoc->GetFormula(0, 0, 0));
    CPPUNIT_ASSERT_EQUAL(u"7"_ustr, pDoc->GetString(ScAddress(0, 0, 0)));
}

CPPUNIT_TEST_FIXTURE(ScExportTest5, testNotesAuthor)
{
    createScDoc("xlsx/cell-note.xlsx");

    auto pBatch(comphelper::ConfigurationChanges::create());
    // Remove all personal info
    officecfg::Office::Common::Security::Scripting::RemovePersonalInfoOnSaving::set(true, pBatch);
    pBatch->commit();

    save(TestFilter::XLSX);
    xmlDocUniquePtr pXmlDoc = parseExport(u"xl/comments1.xml"_ustr);
    CPPUNIT_ASSERT(pXmlDoc);

    assertXPathContent(pXmlDoc, "/x:comments/x:authors/x:author", u"Author1");

    // Reset config change
    officecfg::Office::Common::Security::Scripting::RemovePersonalInfoOnSaving::set(false, pBatch);
    pBatch->commit();
}

CPPUNIT_TEST_FIXTURE(ScExportTest5, testNoteFirstParagraphFormatting)
{
    // The note has a bold blue first paragraph in Tahoma 9pt and a plain black second paragraph.
    createScDoc("xlsx/cell-note-formatted.xlsx");

    save(TestFilter::XLSX);
    xmlDocUniquePtr pXmlDoc = parseExport(u"xl/comments1.xml"_ustr);
    CPPUNIT_ASSERT(pXmlDoc);

    // Without the fix in place, this test would have failed with:
    // - Expected: 1
    // - Actual  : 0
    // i.e. the first paragraph was written in the default font, not bold.
    static constexpr OString aFirst
        = "/x:comments/x:commentList/x:comment/x:text/x:r[starts-with(x:t, 'First')]/x:rPr"_ostr;
    assertXPath(pXmlDoc, aFirst + "/x:b", 1);
    assertXPath(pXmlDoc, aFirst + "/x:rFont", "val", u"Tahoma");
    assertXPath(pXmlDoc, aFirst + "/x:sz", "val", u"9");
    assertXPath(pXmlDoc, aFirst + "/x:color", "rgb", u"FF0000FF");

    static constexpr OString aSecond
        = "/x:comments/x:commentList/x:comment/x:text/x:r[starts-with(x:t, 'Second')]/x:rPr"_ostr;
    assertXPath(pXmlDoc, aSecond + "/x:b", 0);
    assertXPath(pXmlDoc, aSecond + "/x:rFont", "val", u"Tahoma");
}

CPPUNIT_TEST_FIXTURE(ScExportTest5, testConnectorStartShape)
{
    // The sheet has an arrow connector whose start is connected to a box. The connector comes
    // first in the drawing, before the box.
    createScDoc("xlsx/connector-start-shape.xlsx");

    SdrPage* pPage = getScDoc()->GetDrawLayer()->GetPage(0);
    auto pConnector = dynamic_cast<SdrEdgeObj*>(pPage->GetObj(0));
    CPPUNIT_ASSERT(pConnector);
    // Without the fix in place, the connector was not connected to anything after import.
    CPPUNIT_ASSERT_EQUAL(pPage->GetObj(1), pConnector->GetConnectedNode(true));

    save(TestFilter::XLSX);
    xmlDocUniquePtr pDrawing = parseExport(u"xl/drawings/drawing1.xml"_ustr);
    CPPUNIT_ASSERT(pDrawing);

    // The connection names the id that the box is written with.
    const OUString sBoxId = getXPath(pDrawing, "//xdr:sp/xdr:nvSpPr/xdr:cNvPr", "id");
    assertXPath(pDrawing, "//xdr:cxnSp/xdr:nvCxnSpPr/xdr:cNvCxnSpPr/a:stCxn", "id", sBoxId);
    assertXPath(pDrawing, "//xdr:cxnSp/xdr:nvCxnSpPr/xdr:cNvCxnSpPr/a:stCxn", "idx", u"3");
}

CPPUNIT_TEST_FIXTURE(ScExportTest5, testPictureAspectLock)
{
    // The sheet has two pictures. Only the first one keeps its aspect ratio when it is resized.
    createScDoc("xlsx/picture-aspect-lock.xlsx");

    save(TestFilter::XLSX);
    xmlDocUniquePtr pDrawing = parseExport(u"xl/drawings/drawing1.xml"_ustr);
    CPPUNIT_ASSERT(pDrawing);

    // Without the fix in place, this test would have failed with:
    // - Expected: 1
    // - Actual  : 0
    // i.e. the aspect ratio lock of the picture was lost.
    assertXPath(pDrawing,
                "//xdr:pic[xdr:nvPicPr/xdr:cNvPr/@name='Locked']/xdr:nvPicPr/xdr:cNvPicPr/"
                "a:picLocks",
                "noChangeAspect", u"1");
    assertXPath(pDrawing,
                "//xdr:pic[xdr:nvPicPr/xdr:cNvPr/@name='Free']/xdr:nvPicPr/xdr:cNvPicPr/a:picLocks",
                0);
}

CPPUNIT_TEST_FIXTURE(ScExportTest5, testSheetProtections)
{
    auto verify = [this]() {
        ScDocument* pDoc = getScDoc();

        // 1. tab autofilter allowed, pivot tables not allowed
        const ScTableProtection* pTab1Protect = pDoc->GetTabProtection(0);
        CPPUNIT_ASSERT(pTab1Protect);
        CPPUNIT_ASSERT(pTab1Protect->isOptionEnabled(ScTableProtection::AUTOFILTER));
        CPPUNIT_ASSERT(!pTab1Protect->isOptionEnabled(ScTableProtection::PIVOT_TABLES));

        // 2. tab autofilter NOT allowed, pivot tables allowed
        const ScTableProtection* pTab2Protect = pDoc->GetTabProtection(1);
        CPPUNIT_ASSERT(pTab2Protect);
        CPPUNIT_ASSERT(!pTab2Protect->isOptionEnabled(ScTableProtection::AUTOFILTER));
        CPPUNIT_ASSERT(pTab2Protect->isOptionEnabled(ScTableProtection::PIVOT_TABLES));

        // check we have pivot table
        ScDPObject* pDPObj1 = pDoc->GetDPAtCursor(0, 0, 1);
        CPPUNIT_ASSERT(pDPObj1);
        CPPUNIT_ASSERT(!pDPObj1->GetName().isEmpty());

        // 3. tab autofilter NOT allowed, pivot tables not allowed
        const ScTableProtection* pTab3Protect = pDoc->GetTabProtection(2);
        CPPUNIT_ASSERT(pTab3Protect);
        CPPUNIT_ASSERT(!pTab3Protect->isOptionEnabled(ScTableProtection::AUTOFILTER));
        CPPUNIT_ASSERT(!pTab3Protect->isOptionEnabled(ScTableProtection::PIVOT_TABLES));

        // 4. tab autofilter allowed, pivot tables not allowed
        const ScTableProtection* pTab4Protect = pDoc->GetTabProtection(3);
        CPPUNIT_ASSERT(pTab4Protect);
        CPPUNIT_ASSERT(pTab4Protect->isOptionEnabled(ScTableProtection::AUTOFILTER));
        CPPUNIT_ASSERT(!pTab4Protect->isOptionEnabled(ScTableProtection::PIVOT_TABLES));

        // check we have pivot table
        ScDPObject* pDPObj2 = pDoc->GetDPAtCursor(0, 0, 3);
        CPPUNIT_ASSERT(pDPObj2);
        CPPUNIT_ASSERT(!pDPObj2->GetName().isEmpty());
    };

    createScDoc("xlsx/tdfSheetProts.xlsx");
    verify();

    saveAndReload(TestFilter::XLSX);
    verify();

    saveAndReload(TestFilter::ODS);
    verify();
}

CPPUNIT_TEST_FIXTURE(ScExportTest5, testTdf164417)
{
    createScDoc("xlsx/tdf164417.xlsx");

    save(TestFilter::XLSX);

    xmlDocUniquePtr pSheet1 = parseExport(u"xl/worksheets/sheet1.xml"_ustr);
    CPPUNIT_ASSERT(pSheet1);

    CPPUNIT_ASSERT_EQUAL(
        0, getXPathPosition(pSheet1, "//x:autoFilter/x:filterColumn/x:filters", "filter"));
    CPPUNIT_ASSERT_EQUAL(
        1, getXPathPosition(pSheet1, "//x:autoFilter/x:filterColumn/x:filters", "dateGroupItem"));
}

CPPUNIT_TEST_FIXTURE(ScExportTest5, testOrderOfCNumFmtElements)
{
    createScDoc("xlsx/orderOfCNumFmtElements.xlsx");

    // Without the fix in place, this test would have failed with
    // - Expected: 0
    // - Actual  : 10
    // - validation error in OOXML export: Errors: 10
    saveAndReload(TestFilter::XLSX);
}

CPPUNIT_TEST_FIXTURE(ScExportTest5, testTdf165503)
{
    createScDoc("xlsx/tdf165503.xlsx");

    save(TestFilter::XLSX);

    xmlDocUniquePtr pChart1 = parseExport(u"xl/charts/chart1.xml"_ustr);
    CPPUNIT_ASSERT(pChart1);

    // Without the fix in place, this test would have failed with
    // - Expected: 44199
    // - Actual  : 1/3/2021
    // The textual date output can depend on locale, but it'll differ from expected value either way
    assertXPathContent(pChart1,
                       "/c:chartSpace/c:chart/c:plotArea/c:lineChart/c:ser/c:cat/c:numRef/"
                       "c:numCache/c:pt[@idx=\"0\"]/c:v",
                       u"44199");
    // And similarly
    assertXPathContent(pChart1,
                       "/c:chartSpace/c:chart/c:plotArea/c:lineChart/c:ser/c:cat/c:numRef/"
                       "c:numCache/c:pt[@idx=\"4\"]/c:v",
                       u"44844");

    // There should be no node with idx 5 (cell is empty)
    const int aNodes = countXPathNodes(
        pChart1, "/c:chartSpace/c:chart/c:plotArea/c:lineChart/c:ser/c:cat/c:numRef/"
                 "c:numCache/c:pt[@idx=\"5\"]");
    CPPUNIT_ASSERT_EQUAL(0, aNodes);
}

CPPUNIT_TEST_FIXTURE(ScExportTest5, testTdf165655)
{
    createScDoc("xlsx/tdf165655.xlsx");

    save(TestFilter::XLSX);

    xmlDocUniquePtr pDrawing = parseExport(u"xl/drawings/drawing1.xml"_ustr);
    CPPUNIT_ASSERT(pDrawing);

    // three shapes of the drawing; the drop down is not one of them, because the legacy drawing
    // is what paints it and the drawing holds only a hidden record that stands for it
    const int aNodes = countXPathNodes(pDrawing, "/xdr:wsDr/xdr:twoCellAnchor");
    CPPUNIT_ASSERT_EQUAL(3, aNodes);

    xmlDocUniquePtr pVml = parseExport(u"xl/drawings/vmlDrawing1.vml"_ustr);
    CPPUNIT_ASSERT(pVml);
    assertXPath(pVml, "/xml/v:shape/xx:ClientData", "ObjectType", u"Drop");
    assertXPathContent(pVml, "/xml/v:shape/xx:ClientData/xx:PrintObject", u"False");

    xmlDocUniquePtr pSheet = parseExport(u"xl/worksheets/sheet1.xml"_ustr);
    CPPUNIT_ASSERT(pSheet);
    assertXPath(pSheet, "//x:controls//x:control", 1);
}

CPPUNIT_TEST_FIXTURE(ScExportTest5, testConnectorToFirstShape)
{
    // The sheet has an oval and a connector whose two ends are both attached to it. The oval is
    // the first shape of the drawing.
    createScDoc("xlsx/connector-first-shape.xlsx");

    save(TestFilter::XLSX);
    xmlDocUniquePtr pDrawing = parseExport(u"xl/drawings/drawing1.xml"_ustr);
    CPPUNIT_ASSERT(pDrawing);

    // Without the fix in place, this test would have failed with:
    // - Expected: 2
    // - Actual  : 1
    // i.e. the oval was numbered one, and a connection to a shape numbered one is dropped when
    // the file is read again.
    const OUString sOvalId = getXPath(pDrawing, "//xdr:sp/xdr:nvSpPr/xdr:cNvPr", "id");
    CPPUNIT_ASSERT_EQUAL(u"2"_ustr, sOvalId);

    // Both ends of the connector name the oval.
    assertXPath(pDrawing, "//xdr:cxnSp/xdr:nvCxnSpPr/xdr:cNvCxnSpPr/a:stCxn", "id", sOvalId);
    assertXPath(pDrawing, "//xdr:cxnSp/xdr:nvCxnSpPr/xdr:cNvCxnSpPr/a:endCxn", "id", sOvalId);
}

CPPUNIT_TEST_FIXTURE(ScExportTest5, testTdf165886)
{
    createScDoc("xlsx/tdf165886.xlsx");

    save(TestFilter::XLSX);

    xmlDocUniquePtr pSheet = parseExport(u"xl/worksheets/sheet1.xml"_ustr);
    CPPUNIT_ASSERT(pSheet);

    assertXPathContent(pSheet, "/x:worksheet/x:sheetData/x:row[1]/x:c[1]/x:f", u"“");
    // Without the accompanying fix in place, this test would have failed with
    // - Expected: OR(D1=0,D1<>““)
    // - Actual  : OR(D1=0,D1<>““))
    assertXPathContent(pSheet, "/x:worksheet/x:sheetData/x:row[1]/x:c[2]/x:f", u"OR(D1=0,D1<>““)");
    // Similarly
    // - Expected: OR(E1=0,E1<>“)
    // - Actual  : OR(E1=0,E1<>“))
    assertXPathContent(pSheet, "/x:worksheet/x:sheetData/x:row[1]/x:c[3]/x:f", u"OR(E1=0,E1<>“)");
    // Similarly
    // - Expected: OR(D2=0,D2<>””)
    // - Actual  : OR(D2=0,D2<>””))
    assertXPathContent(pSheet, "/x:worksheet/x:sheetData/x:row[2]/x:c[2]/x:f", u"OR(D2=0,D2<>””)");
    // Similarly
    // - Expected: OR(D3=0,D3<>‘‘)
    // - Actual  : OR(D3=0,D3<>‘‘))
    assertXPathContent(pSheet, "/x:worksheet/x:sheetData/x:row[3]/x:c[2]/x:f", u"OR(D3=0,D3<>‘‘)");
    // Similarly
    // - Expected: OR(D4=0,D4<>’’)
    // - Actual  : OR(D4=0,D4<>’’))
    assertXPathContent(pSheet, "/x:worksheet/x:sheetData/x:row[4]/x:c[2]/x:f", u"OR(D4=0,D4<>’’)");
}

CPPUNIT_TEST_FIXTURE(ScExportTest5, testTdf166413)
{
    createScDoc("xlsx/tdf166413.xlsx");

    save(TestFilter::XLSX);

    xmlDocUniquePtr pSheet = parseExport(u"xl/worksheets/sheet1.xml"_ustr);
    CPPUNIT_ASSERT(pSheet);

    // Without the accompanying fix in place, this test would have failed with
    // - Expected: NOT(ISERROR(SEARCH("""ABC""",A1)))
    // - Actual  : NOT(ISERROR(SEARCH(""ABC"",A1)))
    assertXPathContent(pSheet,
                       "/x:worksheet/x:conditionalFormatting[@sqref=\"A1:C1\"]/x:cfRule/x:formula",
                       u"NOT(ISERROR(SEARCH(\"\"\"ABC\"\"\",A1)))");
    // Similarly
    // - Expected: ISERROR(SEARCH("""ABC""",A2))
    // - Actual  : ISERROR(SEARCH(""ABC"",A2))
    assertXPathContent(pSheet,
                       "/x:worksheet/x:conditionalFormatting[@sqref=\"A2:C2\"]/x:cfRule/x:formula",
                       u"ISERROR(SEARCH(\"\"\"ABC\"\"\",A2))");
    // Similarly
    // - Expected: LEFT(A3,LEN("""ABC"""))="""ABC"""
    // - Actual  : LEFT(A3,LEN(""ABC""))=""ABC""
    assertXPathContent(pSheet,
                       "/x:worksheet/x:conditionalFormatting[@sqref=\"A3:C3\"]/x:cfRule/x:formula",
                       u"LEFT(A3,LEN(\"\"\"ABC\"\"\"))=\"\"\"ABC\"\"\"");
    // Similarly
    // - Expected: RIGHT(A4,LEN("""ABC"""))="""ABC"""
    // - Actual  : RIGHT(A4,LEN(""ABC""))=""ABC""
    assertXPathContent(pSheet,
                       "/x:worksheet/x:conditionalFormatting[@sqref=\"A4:C4\"]/x:cfRule/x:formula",
                       u"RIGHT(A4,LEN(\"\"\"ABC\"\"\"))=\"\"\"ABC\"\"\"");
}

CPPUNIT_TEST_FIXTURE(ScExportTest5, testTdf166712)
{
    createScDoc("xlsx/tdf166712.xlsx");

    save(TestFilter::XLSX);

    xmlDocUniquePtr pConn = parseExport(u"xl/connections.xml"_ustr);
    CPPUNIT_ASSERT(pConn);

    // empty dbPr/olapPr mustn't exist in the result's xl/connections.xml
    assertXPath(pConn, "/x:connections/x:connection/x:dbPr", 0);

    assertXPath(pConn, "/x:connections/x:connection/x:olapPr", 0);
}

CPPUNIT_TEST_FIXTURE(ScExportTest5, testTdf167689_x15_namespace)
{
    createScDoc("xlsx/tdf167689_x15_namespace.xlsx");

    save(TestFilter::XLSX);

    xmlDocUniquePtr pConn = parseExport(u"xl/connections.xml"_ustr);
    CPPUNIT_ASSERT(pConn);

    // test if <ext> has xmlns:x15 namespace.
    assertXPathNSDef(pConn, "/x:connections/x:connection[3]/x:extLst/x:ext", "x15",
                     "http://schemas.microsoft.com/office/spreadsheetml/2010/11/main");

    // test id attribute of <x15:connection>
    assertXPath(pConn, "/x:connections/x:connection[3]/x:extLst/x:ext/x15:connection", "id",
                u"Tabelle1");

    // test sourceName attribute of <x15:rangePr>
    assertXPath(pConn, "/x:connections/x:connection[3]/x:extLst/x:ext/x15:connection/x15:rangePr",
                "sourceName", u"_xlcn.LinkedTable_Tabelle1");
}

CPPUNIT_TEST_FIXTURE(ScExportTest5, testTdf166939)
{
    // Given a document with a column autostyle name equal to "a" (it could be any single-character
    // name). Load it as template, to keep streams valid (see ScDocShell::SaveAs) to reuse existing
    // autostyle names (see ScXMLExport::collectAutoStyles).
    loadWithParams(createFileURL(u"ods/autostyle-name-is-single-char.ods"),
                   { comphelper::makePropertyValue(u"AsTemplate"_ustr, true) });
    // Saving it must not crash / fail an assertion!
    save(TestFilter::ODS);
    // Check that we tested the codepath preserving existing names - otherwise test makes no sense
    xmlDocUniquePtr pXmlDoc = parseExport(u"content.xml"_ustr);
    CPPUNIT_ASSERT(pXmlDoc);
    assertXPath(pXmlDoc, "//office:automatic-styles/style:style[@style:name='a']", 1);
}

CPPUNIT_TEST_FIXTURE(ScExportTest5, testTdf166939_1)
{
    // Check that the autostyles are stored correctly, when autostyle names are not standard (are
    // not like "ro1"; the chosen names are "r_1", "r_2"). A mistake had made a function return
    // existing style's index negative, and that wasn't caught in tests...
    loadWithParams(createFileURL(u"fods/lostRowStyle.fods"),
                   { comphelper::makePropertyValue(u"AsTemplate"_ustr, true) });
    // Saving it must keep the autostyles
    save(TestFilter::ODS);
    xmlDocUniquePtr pXmlDoc = parseExport(u"content.xml"_ustr);
    CPPUNIT_ASSERT(pXmlDoc);
    assertXPath(
        pXmlDoc,
        "//office:automatic-styles/style:style[@style:family='table-row'][@style:name='r_1']", 1);
    assertXPath(
        pXmlDoc,
        "//office:automatic-styles/style:style[@style:family='table-row'][@style:name='r_2']", 1);
    assertXPath(pXmlDoc, "//table:table/table:table-row[1]", "style-name", u"r_1");
    // When the bug was introduced, this failed with
    // - In <>, XPath '//table:table/table:table-row[2]' no attribute 'style-name' exist
    assertXPath(pXmlDoc, "//table:table/table:table-row[2]", "style-name", u"r_2");
}

CPPUNIT_TEST_FIXTURE(ScExportTest5, testTdf108244)
{
    createScDoc("ods/tdf108244.ods");
    save(TestFilter::FODS);
    xmlDocUniquePtr pXmlDoc = parseExportedFile();
    CPPUNIT_ASSERT(pXmlDoc);

    CPPUNIT_ASSERT_EQUAL(u"1"_ustr, getXPathContent(pXmlDoc, "count(//office:annotation)"));
}

CPPUNIT_TEST_FIXTURE(ScExportTest5, testTdf150229)
{
    // Create a long URL: longer than Excel allows
    OUString longUrl = []() {
        OUStringBuffer buf("https://www.example.org/query?foo&bar&baz=");
        while (buf.getLength() < 8200)
            buf.append("0123456789");
        return buf.makeStringAndClear();
    }();

    // Create a document, and put that URL as hyperlink into a cell

    createScDoc();

    {
        auto xDoc = mxComponent.queryThrow<sheet::XSpreadsheetDocument>();
        auto xSheets = xDoc->getSheets().queryThrow<container::XIndexAccess>();
        auto xSheet = xSheets->getByIndex(0).queryThrow<sheet::XSpreadsheet>();
        auto xCell = xSheet->getCellByPosition(0, 0).queryThrow<text::XText>();

        auto xFactory = mxComponent.queryThrow<lang::XMultiServiceFactory>();
        auto xField = xFactory->createInstance(u"com.sun.star.text.TextField.URL"_ustr)
                          .queryThrow<beans::XPropertySet>();
        xField->setPropertyValue(u"URL"_ustr, cpo::uno::Any(longUrl));
        xField->setPropertyValue(u"Representation"_ustr, cpo::uno::Any(u"hyperlink"_ustr));

        xCell->insertTextContent(xCell->getEnd(), xField.queryThrow<text::XTextContent>(), false);
    }

    // Test XLSX export: the hyperlink must truncate at 8192 character boundary

    saveAndReload(TestFilter::XLSX);

    {
        auto xDoc = mxComponent.queryThrow<sheet::XSpreadsheetDocument>();
        auto xSheets = xDoc->getSheets().queryThrow<container::XIndexAccess>();
        auto xSheet = xSheets->getByIndex(0).queryThrow<sheet::XSpreadsheet>();
        auto xCell = xSheet->getCellByPosition(0, 0).queryThrow<text::XText>();
        CPPUNIT_ASSERT_EQUAL(u"hyperlink"_ustr, xCell->getString());
        auto xCellFieldsSupplier = xCell.queryThrow<text::XTextFieldsSupplier>();
        auto xFields = xCellFieldsSupplier->getTextFields()->createEnumeration();
        auto xField = xFields->nextElement().queryThrow<beans::XPropertySet>();
        CPPUNIT_ASSERT_EQUAL(longUrl.copy(0, 8192),
                             xField->getPropertyValue(u"URL"_ustr).get<OUString>());
    }

    // Test the respective OOXML markup

    xmlDocUniquePtr pXml = parseExport(u"xl/worksheets/_rels/sheet1.xml.rels"_ustr);
    CPPUNIT_ASSERT(pXml);
    assertXPath(pXml, "//rels:Relationship", "Target", longUrl.subView(0, 8192));

    // Test XLS export: the hyperlink must truncate at 2083 character boundary (that's the limit
    // I found experimentally)

    saveAndReload(TestFilter::XLS);

    {
        auto xDoc = mxComponent.queryThrow<sheet::XSpreadsheetDocument>();
        auto xSheets = xDoc->getSheets().queryThrow<container::XIndexAccess>();
        auto xSheet = xSheets->getByIndex(0).queryThrow<sheet::XSpreadsheet>();
        auto xCell = xSheet->getCellByPosition(0, 0).queryThrow<text::XText>();
        CPPUNIT_ASSERT_EQUAL(u"hyperlink"_ustr, xCell->getString());
        auto xCellFieldsSupplier = xCell.queryThrow<text::XTextFieldsSupplier>();
        auto xFields = xCellFieldsSupplier->getTextFields()->createEnumeration();
        auto xField = xFields->nextElement().queryThrow<beans::XPropertySet>();
        CPPUNIT_ASSERT_EQUAL(longUrl.copy(0, 2083),
                             xField->getPropertyValue(u"URL"_ustr).get<OUString>());
    }
}

CPPUNIT_TEST_FIXTURE(ScExportTest5, testTdf165733_leap_day_BCE)
{
    createScDoc();

    {
        ScDocument* pDoc = getScDoc();
        // Set -0001-02-29 (proleptic Gregorian leap day), which is -0001-03-02 in proleptic Julian.
        // If we ever change UI to use proleptic Gregorian, this will change:
        pDoc->SetString(0, 0, 0, u"-0001-03-02"_ustr);
        CPPUNIT_ASSERT_EQUAL(-693900.0, pDoc->GetValue(0, 0, 0));
        CPPUNIT_ASSERT_EQUAL(SvNumFormatType::DATE,
                             pDoc->GetFormatTable()->GetType(pDoc->GetNumberFormat(0, 0, 0)));
    }

    saveAndReload(TestFilter::ODS);

    {
        xmlDocUniquePtr pXmlDoc = parseExport(u"content.xml"_ustr);
        CPPUNIT_ASSERT(pXmlDoc);
        assertXPath(pXmlDoc, "//table:table-cell", "date-value", u"-0001-02-29");

        ScDocument* pDoc = getScDoc();
        // without the fix, this failed with:
        // - Expected: -693900
        // - Actual  : 0
        // because import didn't recognize 1 BCE as a leap year, and considered 29th invalid in Feb:
        CPPUNIT_ASSERT_EQUAL(-693900.0, pDoc->GetValue(0, 0, 0));
        CPPUNIT_ASSERT_EQUAL(SvNumFormatType::DATE,
                             pDoc->GetFormatTable()->GetType(pDoc->GetNumberFormat(0, 0, 0)));
    }
}

CPPUNIT_TEST_FIXTURE(ScExportTest5, testTdf170565_empty_functions)
{
    createScDoc("ods/tdf170565_empty_functions.ods");

    save(TestFilter::XLSX);
    xmlDocUniquePtr pSheet = parseExport(u"xl/worksheets/sheet1.xml"_ustr);
    CPPUNIT_ASSERT(pSheet);

    // Without the fix these would've been exported as SUM(), MIN(), MAX(), which aren't valid in Excel
    assertXPathContent(pSheet, "/x:worksheet/x:sheetData/x:row[1]/x:c[1]/x:f", u"SUM(0)");
    assertXPathContent(pSheet, "/x:worksheet/x:sheetData/x:row[2]/x:c[1]/x:f", u"MIN(#VALUE!)");
    assertXPathContent(pSheet, "/x:worksheet/x:sheetData/x:row[3]/x:c[1]/x:f", u"MAX(#VALUE!)");
    assertXPathContent(pSheet, "/x:worksheet/x:sheetData/x:row[4]/x:c[1]/x:f", u"AVERAGE(#DIV/0!)");
    assertXPathContent(pSheet, "/x:worksheet/x:sheetData/x:row[5]/x:c[1]/x:f", u"COUNT(\"\")");
    assertXPathContent(pSheet, "/x:worksheet/x:sheetData/x:row[6]/x:c[1]/x:f", u"PRODUCT(0)");
    // Further checks to ensure there are no regressions
    assertXPathContent(pSheet, "/x:worksheet/x:sheetData/x:row[1]/x:c[2]/x:f", u"SUM(,)");
    assertXPathContent(pSheet, "/x:worksheet/x:sheetData/x:row[1]/x:c[3]/x:f", u"SUM(100)");
    assertXPathContent(pSheet, "/x:worksheet/x:sheetData/x:row[1]/x:c[4]/x:f", u"SUM(C1:C3)");
    assertXPathContent(pSheet, "/x:worksheet/x:sheetData/x:row[2]/x:c[2]/x:f", u"MIN(,)");
    assertXPathContent(pSheet, "/x:worksheet/x:sheetData/x:row[2]/x:c[3]/x:f", u"MIN(200)");
    assertXPathContent(pSheet, "/x:worksheet/x:sheetData/x:row[2]/x:c[4]/x:f", u"MIN(C1:C3)");
    assertXPathContent(pSheet, "/x:worksheet/x:sheetData/x:row[3]/x:c[2]/x:f", u"MAX(,)");
    assertXPathContent(pSheet, "/x:worksheet/x:sheetData/x:row[3]/x:c[3]/x:f", u"MAX(-100)");
    assertXPathContent(pSheet, "/x:worksheet/x:sheetData/x:row[3]/x:c[4]/x:f", u"MAX(C1:C3)");
    assertXPathContent(pSheet, "/x:worksheet/x:sheetData/x:row[4]/x:c[2]/x:f", u"AVERAGE(,)");
    assertXPathContent(pSheet, "/x:worksheet/x:sheetData/x:row[5]/x:c[2]/x:f", u"COUNT(,)");
    assertXPathContent(pSheet, "/x:worksheet/x:sheetData/x:row[6]/x:c[2]/x:f", u"PRODUCT(,)");
}

CPPUNIT_TEST_FIXTURE(ScExportTest5, testNamedExpressionRelativeReferenceXLSX)
{
    // Names defined at B1. OOXML stores relative references relative to A1, so B becomes A, also
    // in formulas that are rewritten for OOXML: SUM and a union of references.
    createScDoc();
    ScDocument* pDoc = getScDoc();
    ScRangeName* pNames = &pDoc->GetRangeName();
    const ScAddress aPos(1, 0, 0);
    pNames->insert(
        std::make_unique<ScRangeData>(*pDoc, u"withSum"_ustr, u"SUM($Sheet1.B$1)"_ustr, aPos));
    pNames->insert(std::make_unique<ScRangeData>(*pDoc, u"withUnion"_ustr,
                                                 u"AREAS($Sheet1.B$1~$Sheet1.B$2)"_ustr, aPos));

    save(TestFilter::XLSX);
    xmlDocUniquePtr pBook = parseExport(u"xl/workbook.xml"_ustr);
    CPPUNIT_ASSERT(pBook);
    assertXPathContent(pBook, "/x:workbook/x:definedNames/x:definedName[@name='withSum']",
                       u"SUM(Sheet1!A$1)");
    assertXPathContent(pBook, "/x:workbook/x:definedNames/x:definedName[@name='withUnion']",
                       u"AREAS((Sheet1!A$1,Sheet1!A$2))");

    // After reload, seen from B1, the name refers to column B again.
    saveAndReload(TestFilter::XLSX);
    pNames = &getScDoc()->GetRangeName();
    CPPUNIT_ASSERT_EQUAL(u"SUM($Sheet1.B$1)"_ustr,
                         pNames->findByUpperName(u"WITHSUM"_ustr)->GetSymbol(aPos));
}

CPPUNIT_TEST_FIXTURE(ScExportTest5, testTdf170963_row_breaks)
{
    createScDoc("ods/tdf170963_row_breaks.ods");
    save(TestFilter::XLSX);

    xmlDocUniquePtr pSheet = parseExport(u"xl/worksheets/sheet1.xml"_ustr);
    CPPUNIT_ASSERT(pSheet);
    const int nMaxRowBreaks = 1023;
    // Original had 1026 row breaks, but the max Excel handles is 1023
    // Without the fix all 1026 got exported
    assertXPath(pSheet, "/x:worksheet/x:rowBreaks", "count", OUString::number(nMaxRowBreaks));
    CPPUNIT_ASSERT_EQUAL(nMaxRowBreaks, countXPathNodes(pSheet, "/x:worksheet/x:rowBreaks/x:brk"));
}

CPPUNIT_TEST_FIXTURE(ScExportTest5, testPageBreaksBelowRow64KXLSX)
{
    // A manual row break below row 65536 is kept in XLSX, and a column break spans all the rows
    // of the sheet
    createScDoc();
    ScDocument* pDocument = getScDoc();
    pDocument->SetRowBreak(100, 0, false, true);
    pDocument->SetRowBreak(69999, 0, false, true);
    pDocument->SetColBreak(3, 0, false, true);

    saveAndReload(TestFilter::XLSX);

    xmlDocUniquePtr pSheet = parseExport(u"xl/worksheets/sheet1.xml"_ustr);
    CPPUNIT_ASSERT(pSheet);
    assertXPath(pSheet, "/x:worksheet/x:rowBreaks", "count", u"2");
    assertXPath(pSheet, "/x:worksheet/x:rowBreaks/x:brk[1]", "id", u"100");
    assertXPath(pSheet, "/x:worksheet/x:rowBreaks/x:brk[2]", "id", u"69999");
    assertXPath(pSheet, "/x:worksheet/x:colBreaks/x:brk", "max", u"1048575");

    pDocument = getScDoc();
    CPPUNIT_ASSERT(pDocument->HasRowBreak(100, 0) & ScBreakType::Manual);
    CPPUNIT_ASSERT(pDocument->HasRowBreak(69999, 0) & ScBreakType::Manual);
    CPPUNIT_ASSERT(pDocument->HasColBreak(3, 0) & ScBreakType::Manual);
}

CPPUNIT_TEST_FIXTURE(ScExportTest5, testScenarioBelowRow64KXLSX)
{
    // The input cells of a scenario below row 65536 keep their address in XLSX
    createScDoc();
    ScDocument* pDocument = getScDoc();
    pDocument->SetValue(ScAddress(0, 69999, 0), 5.0);
    pDocument->SetValue(ScAddress(0, 70000, 0), 6.0);

    auto xDoc = mxComponent.queryThrow<sheet::XSpreadsheetDocument>();
    auto xSheets = xDoc->getSheets().queryThrow<container::XIndexAccess>();
    auto xSupplier = xSheets->getByIndex(0).queryThrow<sheet::XScenariosSupplier>();
    xSupplier->getScenarios()->addNewByName(
        u"Scenario1"_ustr, { table::CellRangeAddress(0, 0, 69999, 0, 70000) }, u""_ustr);

    save(TestFilter::XLSX);

    xmlDocUniquePtr pSheet = parseExport(u"xl/worksheets/sheet1.xml"_ustr);
    CPPUNIT_ASSERT(pSheet);
    assertXPath(pSheet, "/x:worksheet/x:scenarios/x:scenario/x:inputCells", 2);
    assertXPath(pSheet, "/x:worksheet/x:scenarios/x:scenario/x:inputCells[1]", "r", u"A70000");
    assertXPath(pSheet, "/x:worksheet/x:scenarios/x:scenario/x:inputCells[1]", "val", u"5");
    assertXPath(pSheet, "/x:worksheet/x:scenarios/x:scenario/x:inputCells[2]", "r", u"A70001");
    assertXPath(pSheet, "/x:worksheet/x:scenarios/x:scenario/x:inputCells[2]", "val", u"6");
}

CPPUNIT_TEST_FIXTURE(ScExportTest5, testQueryTableExport)
{
    createScDoc("xlsx/queryTableExport.xlsx");
    save(TestFilter::XLSX);

    // The file has 32 queryTables; verify the first one has correct attributes
    xmlDocUniquePtr pQT = parseExport(u"xl/queryTables/queryTable1.xml"_ustr);
    CPPUNIT_ASSERT_MESSAGE("queryTable1.xml was not exported", pQT);
    assertXPath(pQT, "/x:queryTable", "name", u"conn_with_delim");
    assertXPath(pQT, "/x:queryTable", "connectionId", u"1");
    assertXPath(pQT, "/x:queryTable", "autoFormatId", u"16");
    assertXPath(pQT, "/x:queryTable", "applyNumberFormats", u"0");
    assertXPath(pQT, "/x:queryTable", "applyFontFormats", u"1");
    assertXPath(pQT, "/x:queryTable", "applyPatternFormats", u"1");

    // Verify connections.xml delimiter is not double-escaped
    xmlDocUniquePtr pConn = parseExport(u"xl/connections.xml"_ustr);
    CPPUNIT_ASSERT(pConn);
    assertXPath(pConn, "/x:connections/x:connection[1]/x:textPr", "delimiter", u"_x0000_");
}

CPPUNIT_TEST_FIXTURE(ScExportTest5, testIgnoredErrors)
{
    // Numbers stored as text are not flagged in B2:B3 and D5, and the formula in C4 is not
    // flagged as inconsistent or as an error.
    createScDoc("xlsx/ignored-errors.xlsx");

    save(TestFilter::XLSX);
    xmlDocUniquePtr pSheet = parseExport(u"xl/worksheets/sheet1.xml"_ustr);
    CPPUNIT_ASSERT(pSheet);

    // Without the fix in place, this test would have failed with:
    // - Expected: 2
    // - Actual  : 0
    // i.e. the ignoredErrors element was not written.
    assertXPath(pSheet, "/x:worksheet/x:ignoredErrors/x:ignoredError", 2);
    assertXPath(pSheet, "/x:worksheet/x:ignoredErrors/x:ignoredError[1]", "sqref", u"B2:B3 D5");
    assertXPath(pSheet, "/x:worksheet/x:ignoredErrors/x:ignoredError[1]", "numberStoredAsText",
                u"1");
    assertXPathNoAttribute(pSheet, "/x:worksheet/x:ignoredErrors/x:ignoredError[1]", "formula");
    assertXPath(pSheet, "/x:worksheet/x:ignoredErrors/x:ignoredError[2]", "sqref", u"C4");
    assertXPath(pSheet, "/x:worksheet/x:ignoredErrors/x:ignoredError[2]", "formula", u"1");
    assertXPath(pSheet, "/x:worksheet/x:ignoredErrors/x:ignoredError[2]", "evalError", u"1");

    // The ranges follow the cells when rows are inserted and deleted, and an entry whose cells are
    // all deleted is dropped.
    createScDoc("xlsx/ignored-errors.xlsx");
    ScDocument* pDoc = getScDoc();
    ScDocFunc& rDocFunc = getScDocShell()->GetDocFunc();
    CPPUNIT_ASSERT(rDocFunc.InsertCells(ScRange(0, 0, 0, pDoc->MaxCol(), 0, 0), nullptr,
                                        INS_INSROWS_BEFORE, true, true));
    CPPUNIT_ASSERT(rDocFunc.DeleteCells(ScRange(0, 4, 0, pDoc->MaxCol(), 4, 0), nullptr,
                                        DelCellCmd::Rows, true));

    save(TestFilter::XLSX);
    pSheet = parseExport(u"xl/worksheets/sheet1.xml"_ustr);
    CPPUNIT_ASSERT(pSheet);
    assertXPath(pSheet, "/x:worksheet/x:ignoredErrors/x:ignoredError", 1);
    assertXPath(pSheet, "/x:worksheet/x:ignoredErrors/x:ignoredError", "sqref", u"B3:B4 D5");
}

CPPUNIT_TEST_FIXTURE(ScExportTest5, testIgnoredErrorsUndoAndSheetCopy)
{
    // Numbers stored as text are not flagged in B2:B3 and D5, and the formula in C4 is not
    // flagged as inconsistent or as an error.
    createScDoc("xlsx/ignored-errors.xlsx");
    ScDocument* pDoc = getScDoc();

    // The ranges of each entry, with the entries separated by a semicolon.
    auto aFormatRanges = [pDoc](SCTAB nTab) {
        OUStringBuffer aResult;
        for (const ScIgnoredErrors& rIgnoredErrors : *pDoc->GetIgnoredErrors(nTab))
        {
            OUString aRanges;
            rIgnoredErrors.maRanges.Format(aRanges, ScRefFlags::VALID, *pDoc,
                                           formula::FormulaGrammar::CONV_XL_A1, ' ');
            if (!aResult.isEmpty())
                aResult.append(";");
            aResult.append(aRanges);
        }
        return aResult.makeStringAndClear();
    };
    const OUString aOriginal(u"B2:B3 D5;C4"_ustr);
    CPPUNIT_ASSERT_EQUAL(aOriginal, aFormatRanges(0));

    // Deleting row 4 drops the entry for C4 and moves D5 up.
    ScDocFunc& rDocFunc = getScDocShell()->GetDocFunc();
    CPPUNIT_ASSERT(rDocFunc.DeleteCells(ScRange(0, 3, 0, pDoc->MaxCol(), 3, 0), nullptr,
                                        DelCellCmd::Rows, true));
    CPPUNIT_ASSERT_EQUAL(u"B2:B3 D4"_ustr, aFormatRanges(0));

    // Without the fix in place, this test would have failed with:
    // - Expected: B2:B3 D5;C4
    // - Actual  : B2:B3 D5
    // i.e. undo did not bring back the entry that the deletion dropped.
    pDoc->GetUndoManager()->Undo();
    CPPUNIT_ASSERT_EQUAL(aOriginal, aFormatRanges(0));

    // A copy of the sheet has the same entries.
    CPPUNIT_ASSERT(pDoc->CopyTab(0, 1));
    CPPUNIT_ASSERT_EQUAL(aOriginal, aFormatRanges(1));
}

CPPUNIT_TEST_FIXTURE(ScExportTest5, testDecorativeODF14)
{
    // a shape whose graphic style has the ODF 1.4 draw:decorative="true"
    createScDoc("fods/decorative-odf14.fods");
    auto isDecorative = [this]() {
        uno::Reference<drawing::XDrawPagesSupplier> xDoc(mxComponent, uno::UNO_QUERY_THROW);
        uno::Reference<drawing::XDrawPage> xPage(xDoc->getDrawPages()->getDrawPageByIndex(0),
                                                 uno::UNO_SET_THROW);
        uno::Reference<beans::XPropertySet> xShape(xPage->getShapeByIndex(0), uno::UNO_QUERY_THROW);
        return xShape->getPropertyValue(u"Decorative"_ustr).get<bool>();
    };
    // Without the fix draw:decorative was ignored
    CPPUNIT_ASSERT(isDecorative());

    save(TestFilter::ODS);
    xmlDocUniquePtr pDoc = parseExport(u"content.xml"_ustr);
    CPPUNIT_ASSERT(pDoc);
    assertXPath(pDoc, "//style:graphic-properties[@draw:decorative='true']", 1);
    assertXPath(pDoc, "//style:graphic-properties[@loext:decorative='true']", 1);
}

CPPUNIT_TEST_FIXTURE(ScExportTest5, testTdf43547PictureTitleXLSX)
{
    // A picture with a title and a description
    createScDoc("ods/picture-with-title.ods");

    save(TestFilter::XLSX);
    xmlDocUniquePtr pDoc = parseExport(u"xl/drawings/drawing1.xml"_ustr);
    CPPUNIT_ASSERT(pDoc);
    assertXPath(pDoc, "//xdr:pic/xdr:nvPicPr/xdr:cNvPr", "descr", u"Paid stamp alt text");
    // Without the fix in place, the title was not written
    assertXPath(pDoc, "//xdr:pic/xdr:nvPicPr/xdr:cNvPr", "title", u"Paid stamp title");
}

CPPUNIT_TEST_FIXTURE(ScExportTest5, testSkipCustomPartWithOwnRelationships)
{
    // A custom part that refers to other parts is left out of the saved XLSX.

    // The root relationships link a task pane part, which links a web extension part
    createScDoc("xlsx/custom-part-with-relationships.xlsx");

    save(TestFilter::XLSX);

    // The task pane part and the part it refers to are not in the exported package
    uno::Reference<packages::zip::XZipFileAccess> xNameAccess
        = packages::zip::ZipFileAccess::createWithURL(comphelper::getComponentContext(m_xSFactory),
                                                      maTempFile.GetURL());
    CPPUNIT_ASSERT(!xNameAccess->hasByName(u"xl/webextensions/taskpanes.xml"_ustr));
    CPPUNIT_ASSERT(!xNameAccess->hasByName(u"xl/webextensions/webextension1.xml"_ustr));

    // The root relationships do not link the task pane part
    xmlDocUniquePtr pRelsDoc = parseExport(u"_rels/.rels"_ustr);
    CPPUNIT_ASSERT(pRelsDoc);
    assertXPath(pRelsDoc, "/rels:Relationships/rels:Relationship[contains(@Target,'taskpanes')]",
                0);

    // The content types have no entry for the task pane part
    xmlDocUniquePtr pTypesDoc = parseExport(u"[Content_Types].xml"_ustr);
    CPPUNIT_ASSERT(pTypesDoc);
    assertXPath(pTypesDoc,
                "/ContentType:Types/ContentType:Override[contains(@PartName,'webextensions')]", 0);
}

CPPUNIT_PLUGIN_IMPLEMENT();

/* vim:set shiftwidth=4 softtabstop=4 expandtab: */
