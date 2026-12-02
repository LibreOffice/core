/*
 * This file is part of the Collabora Office project.
 *
 * This Source Code Form is subject to the terms of the Mozilla Public
 * License, v. 2.0. If a copy of the MPL was not distributed with this
 * file, You can obtain one at http://mozilla.org/MPL/2.0/.
 */

#include <rtl/ustring.hxx>

#include "helper/qahelper.hxx"
#include <document.hxx>
#include <docsh.hxx>
#include <address.hxx>
#include <dbdata.hxx>
#include <datamapper.hxx>
#include <vcl/scheduler.hxx>
#include <orcusxml.hxx>
#include <comphelper/embeddedobjectcontainer.hxx>
#include <comphelper/propertysequence.hxx>
#include <sfx2/linkmgr.hxx>

#include <memory>

#include <com/sun/star/container/XIndexAccess.hpp>
#include <com/sun/star/sheet/XDataPilotTable.hpp>
#include <com/sun/star/sheet/XDataPilotTablesSupplier.hpp>
#include <com/sun/star/sheet/XSpreadsheetDocument.hpp>

using namespace ::com::sun::star;
using namespace ::cpo;

class ScDataProvidersTest : public ScModelTestBase
{
public:
    ScDataProvidersTest();

    void testCSVImport();
    void testDataLargerThanDB();
    void testHTMLImport();
    void testXMLImport();
    void testBaseImport();
    void testTdf169541_TwoDataMapping();
    void testLinkUpdateGate();
    void testDBImportRefreshDeferred();
    void testLocalDocumentRefreshesDataMapping();
    void testRemoteDocumentRefreshesNoDataMapping();
    void testLocalDocumentImportsDatabaseRange();
    void testRemoteDocumentImportsNoDatabaseRange();
    void testLocalDocumentReadsPivotTableSource();
    void testRemoteDocumentReadsNoPivotTableSource();

    CPPUNIT_TEST_SUITE(ScDataProvidersTest);
    CPPUNIT_TEST(testCSVImport);
    CPPUNIT_TEST(testDataLargerThanDB);
    CPPUNIT_TEST(testHTMLImport);
    CPPUNIT_TEST(testXMLImport);
    CPPUNIT_TEST(testBaseImport);
    CPPUNIT_TEST(testTdf169541_TwoDataMapping);
    CPPUNIT_TEST(testLinkUpdateGate);
    CPPUNIT_TEST(testDBImportRefreshDeferred);
    CPPUNIT_TEST(testLocalDocumentRefreshesDataMapping);
    CPPUNIT_TEST(testRemoteDocumentRefreshesNoDataMapping);
    CPPUNIT_TEST(testLocalDocumentImportsDatabaseRange);
    CPPUNIT_TEST(testRemoteDocumentImportsNoDatabaseRange);
    CPPUNIT_TEST(testLocalDocumentReadsPivotTableSource);
    CPPUNIT_TEST(testRemoteDocumentReadsNoPivotTableSource);
    CPPUNIT_TEST_SUITE_END();
};

void ScDataProvidersTest::testCSVImport()
{
    createScDoc();

    ScDBData* pDBData = new ScDBData(u"testDB"_ustr, 0, 0, 0, 10, 10);
    ScDocument* pDoc = getScDoc();
    bool bInserted
        = pDoc->GetDBCollection()->getNamedDBs().insert(std::unique_ptr<ScDBData>(pDBData));
    CPPUNIT_ASSERT(bInserted);

    OUString aFileURL = createFileURL(u"csv/test1.csv");
    sc::ExternalDataSource aDataSource(aFileURL, u"org.libreoffice.calc.csv"_ustr, pDoc);
    aDataSource.setDBData(pDBData->GetName());

    pDoc->GetExternalDataMapper().insertDataSource(aDataSource);
    auto& rDataSources = pDoc->GetExternalDataMapper().getDataSources();
    CPPUNIT_ASSERT(!rDataSources.empty());

    rDataSources[0].refresh(pDoc, true);
    Scheduler::ProcessEventsToIdle();

    CPPUNIT_ASSERT_EQUAL(1.0, pDoc->GetValue(0, 0, 0));
    CPPUNIT_ASSERT_EQUAL(2.0, pDoc->GetValue(1, 0, 0));
    CPPUNIT_ASSERT_EQUAL(3.0, pDoc->GetValue(2, 0, 0));
    CPPUNIT_ASSERT_EQUAL(4.0, pDoc->GetValue(3, 0, 0));
    CPPUNIT_ASSERT_EQUAL(u"test1"_ustr, pDoc->GetString(0, 1, 0));
    CPPUNIT_ASSERT_EQUAL(u"test2"_ustr, pDoc->GetString(1, 1, 0));
    CPPUNIT_ASSERT_EQUAL(u"test3"_ustr, pDoc->GetString(2, 1, 0));
}

void ScDataProvidersTest::testDataLargerThanDB()
{
    createScDoc();

    ScDBData* pDBData = new ScDBData(u"testDB"_ustr, 0, 0, 0, 1, 1);
    ScDocument* pDoc = getScDoc();
    bool bInserted
        = pDoc->GetDBCollection()->getNamedDBs().insert(std::unique_ptr<ScDBData>(pDBData));
    CPPUNIT_ASSERT(bInserted);

    OUString aFileURL = createFileURL(u"csv/test1.csv");
    sc::ExternalDataSource aDataSource(aFileURL, u"org.libreoffice.calc.csv"_ustr, pDoc);
    aDataSource.setDBData(pDBData->GetName());

    pDoc->GetExternalDataMapper().insertDataSource(aDataSource);
    auto& rDataSources = pDoc->GetExternalDataMapper().getDataSources();
    CPPUNIT_ASSERT(!rDataSources.empty());

    rDataSources[0].refresh(pDoc, true);
    Scheduler::ProcessEventsToIdle();

    CPPUNIT_ASSERT_EQUAL(1.0, pDoc->GetValue(0, 0, 0));
    CPPUNIT_ASSERT_EQUAL(2.0, pDoc->GetValue(1, 0, 0));
    CPPUNIT_ASSERT_EQUAL(0.0, pDoc->GetValue(2, 0, 0));
    CPPUNIT_ASSERT_EQUAL(0.0, pDoc->GetValue(3, 0, 0));
    CPPUNIT_ASSERT_EQUAL(u"test1"_ustr, pDoc->GetString(0, 1, 0));
    CPPUNIT_ASSERT_EQUAL(u"test2"_ustr, pDoc->GetString(1, 1, 0));
    CPPUNIT_ASSERT_EQUAL(OUString(), pDoc->GetString(2, 1, 0));
}

void ScDataProvidersTest::testHTMLImport()
{
    createScDoc();

    ScDBData* pDBData = new ScDBData(u"testDB"_ustr, 0, 0, 0, 10, 10);
    ScDocument* pDoc = getScDoc();
    bool bInserted
        = pDoc->GetDBCollection()->getNamedDBs().insert(std::unique_ptr<ScDBData>(pDBData));
    CPPUNIT_ASSERT(bInserted);

    OUString aFileURL = createFileURL(u"html/test1.html");
    sc::ExternalDataSource aDataSource(aFileURL, u"org.libreoffice.calc.html"_ustr, pDoc);
    aDataSource.setID(u"//table"_ustr);
    aDataSource.setDBData(pDBData->GetName());

    pDoc->GetExternalDataMapper().insertDataSource(aDataSource);
    auto& rDataSources = pDoc->GetExternalDataMapper().getDataSources();
    CPPUNIT_ASSERT(!rDataSources.empty());

    rDataSources[0].refresh(pDoc, true);
    Scheduler::ProcessEventsToIdle();

    std::vector<OUString> aCarManufacturers
        = { u"Audi"_ustr, u"GM"_ustr, u"Nissan"_ustr, u"Ferrari"_ustr, u"Peugeot"_ustr };
    std::vector<OUString> aCities
        = { u"Berlin"_ustr, u"San Francisco"_ustr, u"Tokyo"_ustr, u"Rome"_ustr, u"Paris"_ustr };
    std::vector<double> aFirstCol = { 1, 10, -100, -0.11111, 1 };
    std::vector<double> aSecondCol = {
        2, 2.1, 40179, 2, 2,
    }; // 40179 is equal to 2010-1-1

    CPPUNIT_ASSERT_EQUAL(u"Col1"_ustr, pDoc->GetString(0, 0, 0));
    CPPUNIT_ASSERT_EQUAL(u"Col2"_ustr, pDoc->GetString(1, 0, 0));
    CPPUNIT_ASSERT_EQUAL(u"Col3"_ustr, pDoc->GetString(2, 0, 0));
    CPPUNIT_ASSERT_EQUAL(u"Col4"_ustr, pDoc->GetString(3, 0, 0));

    for (SCROW nRow = 0; nRow <= 4; ++nRow)
    {
        ASSERT_DOUBLES_EQUAL(aFirstCol[nRow], pDoc->GetValue(0, nRow + 1, 0));
        ASSERT_DOUBLES_EQUAL(aSecondCol[nRow], pDoc->GetValue(1, nRow + 1, 0));
        CPPUNIT_ASSERT_EQUAL(aCarManufacturers[nRow], pDoc->GetString(2, nRow + 1, 0));
        CPPUNIT_ASSERT_EQUAL(aCities[nRow], pDoc->GetString(3, nRow + 1, 0));
    }
}

void ScDataProvidersTest::testXMLImport()
{
    createScDoc();

    ScDBData* pDBData = new ScDBData(u"testDB"_ustr, 0, 0, 0, 10, 10);
    ScDocument* pDoc = getScDoc();
    bool bInserted
        = pDoc->GetDBCollection()->getNamedDBs().insert(std::unique_ptr<ScDBData>(pDBData));
    CPPUNIT_ASSERT(bInserted);

    ScOrcusImportXMLParam aParam;

    ScOrcusImportXMLParam::RangeLink aRangeLink;
    aRangeLink.maPos = ScAddress(0, 0, 0);
    aRangeLink.maFieldPaths.push_back("/bookstore/book/title"_ostr);
    aRangeLink.maFieldPaths.push_back("/bookstore/book/author"_ostr);
    aRangeLink.maRowGroups.push_back("/bookstore/book"_ostr);
    aParam.maRangeLinks.push_back(aRangeLink);

    OUString aFileURL = createFileURL(u"xml/test1.xml");
    sc::ExternalDataSource aDataSource(aFileURL, u"org.libreoffice.calc.xml"_ustr, pDoc);
    aDataSource.setDBData(u"testDB"_ustr);
    aDataSource.setXMLImportParam(aParam);

    pDoc->GetExternalDataMapper().insertDataSource(aDataSource);
    auto& rDataSources = pDoc->GetExternalDataMapper().getDataSources();
    CPPUNIT_ASSERT(!rDataSources.empty());

    rDataSources[0].refresh(pDoc, true);
    Scheduler::ProcessEventsToIdle();

    CPPUNIT_ASSERT_EQUAL(u"title"_ustr, pDoc->GetString(0, 0, 0));
    CPPUNIT_ASSERT_EQUAL(u"author"_ustr, pDoc->GetString(1, 0, 0));
    CPPUNIT_ASSERT_EQUAL(1.0, pDoc->GetValue(0, 1, 0));
    CPPUNIT_ASSERT_EQUAL(u"test1"_ustr, pDoc->GetString(1, 1, 0));
    CPPUNIT_ASSERT_EQUAL(2.0, pDoc->GetValue(0, 2, 0));
    CPPUNIT_ASSERT_EQUAL(u"test2"_ustr, pDoc->GetString(1, 2, 0));
    CPPUNIT_ASSERT_EQUAL(3.0, pDoc->GetValue(0, 3, 0));
    CPPUNIT_ASSERT_EQUAL(u"test3"_ustr, pDoc->GetString(1, 3, 0));
    CPPUNIT_ASSERT_EQUAL(4.0, pDoc->GetValue(0, 4, 0));
    CPPUNIT_ASSERT_EQUAL(u"test4"_ustr, pDoc->GetString(1, 4, 0));
}

void ScDataProvidersTest::testBaseImport()
{
    createScDoc();

    ScDBData* pDBData = new ScDBData(u"testDB"_ustr, 0, 0, 0, 10, 10);
    ScDocument* pDoc = getScDoc();
    bool bInserted
        = pDoc->GetDBCollection()->getNamedDBs().insert(std::unique_ptr<ScDBData>(pDBData));
    CPPUNIT_ASSERT(bInserted);

    sc::ExternalDataSource aDataSource(u"~/dummy.file"_ustr, u"org.libreoffice.calc.sql"_ustr,
                                       pDoc);
    aDataSource.setDBData(u"testDB"_ustr);
    aDataSource.setID(u"biblio@Bibliography"_ustr);

    pDoc->GetExternalDataMapper().insertDataSource(aDataSource);
    auto& rDataSources = pDoc->GetExternalDataMapper().getDataSources();
    CPPUNIT_ASSERT(!rDataSources.empty());

    rDataSources[0].refresh(pDoc, true);
    Scheduler::ProcessEventsToIdle();

    CPPUNIT_ASSERT_EQUAL(u"ARJ00"_ustr, pDoc->GetString(0, 0, 0));
    CPPUNIT_ASSERT_EQUAL(u"AVV00"_ustr, pDoc->GetString(0, 1, 0));
}

void ScDataProvidersTest::testTdf169541_TwoDataMapping()
{
    // tdf#169541 Crash in: Data Provider: import 2x + save = crash on open file
    // Without fix, loading had crashed after initial creating and saving
    createScDoc("tdf169541_two_data_mapping.ods");
    ScDocument* pDoc = getScDoc();
    CPPUNIT_ASSERT(pDoc);
    // Because this test is only about the crash, the paths in the test document are
    // not adapted to the test environment and thus no further tests about the content here.
}

void ScDataProvidersTest::testLinkUpdateGate()
{
    // A data mapping loaded from a document is an external link. Its data must
    // not refresh from the source file until the user allows link updating,
    // the same gate that governs sheet links and area links.
    createScDoc("mappinggate.fods");
    ScDocument* pDoc = getScDoc();
    CPPUNIT_ASSERT(pDoc);
    ScDocShell* pDocShell = getScDocShell();
    CPPUNIT_ASSERT(pDocShell);

    // Loading the mapping registered it as a link in the LinkManager.
    auto& rDataSources = pDoc->GetExternalDataMapper().getDataSources();
    CPPUNIT_ASSERT_EQUAL(size_t(1), rDataSources.size());
    sfx2::LinkManager* pLinkManager = pDoc->GetLinkManager();
    CPPUNIT_ASSERT(pLinkManager);
    CPPUNIT_ASSERT_EQUAL(size_t(1), pLinkManager->GetLinks().size());

    // The saved document holds "unchanged" in A1; the source file holds
    // "changed". The href stored in the document is not portable, so point the
    // source at the real test file before asking for an update.
    rDataSources[0].setURL(createFileURL(u"csv/mappinggate.csv"));
    CPPUNIT_ASSERT_EQUAL(u"unchanged"_ustr, pDoc->GetString(0, 0, 0));

    // With updating not allowed, updating the links leaves the saved value.
    pDocShell->GetEmbeddedObjectContainer().setUserAllowsLinkUpdate(false);
    pLinkManager->UpdateAllLinks(false, OUString());
    CPPUNIT_ASSERT_EQUAL(u"unchanged"_ustr, pDoc->GetString(0, 0, 0));

    // Once the user allows updating, the same update brings in the live value.
    pDocShell->GetEmbeddedObjectContainer().setUserAllowsLinkUpdate(true);
    pLinkManager->UpdateAllLinks(false, OUString());
    CPPUNIT_ASSERT_EQUAL(u"changed"_ustr, pDoc->GetString(0, 0, 0));
}

void ScDataProvidersTest::testDBImportRefreshDeferred()
{
    // A database range that imports from a data source on a refresh delay is an external link.
    // Its refresh must not fetch the data until the user allows link updating.
    createScDoc("dbimportrefresh.fods");
    ScDocument* pDoc = getScDoc();
    CPPUNIT_ASSERT(pDoc);
    ScDocShell* pDocShell = getScDocShell();
    CPPUNIT_ASSERT(pDocShell);

    // The document counts as having external links, so the user is asked about updating.
    CPPUNIT_ASSERT(pDoc->HasExternalLinks());

    ScDBData* pDBData = pDoc->GetDBCollection()->getNamedDBs().findByUpperName(u"MYIMPORT"_ustr);
    CPPUNIT_ASSERT(pDBData);

    // With updating not allowed, the refresh leaves the saved value.
    pDocShell->GetEmbeddedObjectContainer().setUserAllowsLinkUpdate(false);
    pDBData->Timer::Invoke();
    CPPUNIT_ASSERT_EQUAL(u"unchanged"_ustr, pDoc->GetString(0, 0, 0));

    // Once the user allows updating, the next refresh imports the data source.
    pDocShell->GetEmbeddedObjectContainer().setUserAllowsLinkUpdate(true);
    pDBData->Timer::Invoke();
    CPPUNIT_ASSERT_EQUAL(u"Identifier"_ustr, pDoc->GetString(0, 0, 0));
}

void ScDataProvidersTest::testLocalDocumentRefreshesDataMapping() {
    // Given a document from a local file, with a data mapping:
    createScDoc("mappinggate.fods");
    ScDocument * doc = getScDoc();
    auto & sources = doc->GetExternalDataMapper().getDataSources();
    CPPUNIT_ASSERT_EQUAL(size_t(1), sources.size());
    sources[0].setURL(createFileURL(u"csv/mappinggate.csv"));

    // When refreshing the data mapping:
    sources[0].refresh(doc, true);
    Scheduler::ProcessEventsToIdle();

    // Then it reads the data:
    CPPUNIT_ASSERT_EQUAL(u"changed"_ustr, doc->GetString(0, 0, 0));
}

void ScDataProvidersTest::testRemoteDocumentRefreshesNoDataMapping() {
    // Given a document from a remote server, with a data mapping:
    loadWithParams(
        createFileURL(u"mappinggate.fods"),
        comphelper::InitPropertySequence({ { u"RemoteDocument"_ustr, uno::Any(true) } }));
    ScDocument * doc = getScDoc();
    auto & sources = doc->GetExternalDataMapper().getDataSources();
    CPPUNIT_ASSERT_EQUAL(size_t(1), sources.size());
    sources[0].setURL(createFileURL(u"csv/mappinggate.csv"));

    // When refreshing the data mapping:
    sources[0].refresh(doc, true);
    Scheduler::ProcessEventsToIdle();

    // Then it reads no data:
    CPPUNIT_ASSERT_EQUAL(u"unchanged"_ustr, doc->GetString(0, 0, 0));
}

void ScDataProvidersTest::testLocalDocumentImportsDatabaseRange() {
    // Given a document from a local file, with a database range that imports a registered data
    // source:
    createScDoc("dbimportrefresh.fods");

    // When refreshing the database range:
    dispatchCommand(mxComponent, u".uno:DataAreaRefresh"_ustr, {});

    // Then it imports the data:
    CPPUNIT_ASSERT_EQUAL(u"Identifier"_ustr, getScDoc()->GetString(0, 0, 0));
}

void ScDataProvidersTest::testRemoteDocumentImportsNoDatabaseRange() {
    // Given a document from a remote server, with a database range that imports a registered data
    // source:
    loadWithParams(
        createFileURL(u"dbimportrefresh.fods"),
        comphelper::InitPropertySequence({ { u"RemoteDocument"_ustr, uno::Any(true) } }));

    // When refreshing the database range:
    dispatchCommand(mxComponent, u".uno:DataAreaRefresh"_ustr, {});

    // Then it imports no data:
    CPPUNIT_ASSERT_EQUAL(u"unchanged"_ustr, getScDoc()->GetString(0, 0, 0));
}

void ScDataProvidersTest::testLocalDocumentReadsPivotTableSource() {
    // Given a document from a local file, with a pivot table whose source is a registered data
    // source:
    createScDoc("pivotdatabase.fods");
    uno::Reference<sheet::XSpreadsheetDocument> const document(mxComponent, uno::UNO_QUERY_THROW);
    uno::Reference<container::XIndexAccess> const sheets(
        document->getSheets(), uno::UNO_QUERY_THROW);
    uno::Reference<sheet::XDataPilotTablesSupplier> const supplier(
        sheets->getByIndex(0), uno::UNO_QUERY_THROW);
    uno::Reference<sheet::XDataPilotTable> const table(
        supplier->getDataPilotTables()->getByName(u"DataPilot1"_ustr), uno::UNO_QUERY_THROW);

    // When refreshing the pivot table:
    table->refresh();

    // Then it reads the data source:
    CPPUNIT_ASSERT_EQUAL(u"Identifier"_ustr, getScDoc()->GetString(0, 0, 0));
}

void ScDataProvidersTest::testRemoteDocumentReadsNoPivotTableSource() {
    // Given a document from a remote server, with a pivot table whose source is a registered data
    // source:
    loadWithParams(
        createFileURL(u"pivotdatabase.fods"),
        comphelper::InitPropertySequence({ { u"RemoteDocument"_ustr, uno::Any(true) } }));
    uno::Reference<sheet::XSpreadsheetDocument> const document(mxComponent, uno::UNO_QUERY_THROW);
    uno::Reference<container::XIndexAccess> const sheets(
        document->getSheets(), uno::UNO_QUERY_THROW);
    uno::Reference<sheet::XDataPilotTablesSupplier> const supplier(
        sheets->getByIndex(0), uno::UNO_QUERY_THROW);
    uno::Reference<sheet::XDataPilotTable> const table(
        supplier->getDataPilotTables()->getByName(u"DataPilot1"_ustr), uno::UNO_QUERY_THROW);

    // When refreshing the pivot table:
    table->refresh();

    // Then it reads no data source:
    CPPUNIT_ASSERT_EQUAL(u"unchanged"_ustr, getScDoc()->GetString(0, 0, 0));
}

ScDataProvidersTest::ScDataProvidersTest()
    : ScModelTestBase(u"sc/qa/unit/data/dataprovider"_ustr)
{
}

CPPUNIT_TEST_SUITE_REGISTRATION(ScDataProvidersTest);

CPPUNIT_PLUGIN_IMPLEMENT();

/* vim:set shiftwidth=4 softtabstop=4 expandtab: */
