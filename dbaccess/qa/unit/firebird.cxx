/* -*- Mode: C++; tab-width: 4; indent-tabs-mode: nil; c-basic-offset: 4 -*- */
/*
 * This file is part of the LibreOffice project.
 *
 * This Source Code Form is subject to the terms of the Mozilla Public
 * License, v. 2.0. If a copy of the MPL was not distributed with this
 * file, You can obtain one at http://mozilla.org/MPL/2.0/.
 */

#include "dbtest_base.cxx"

#include <com/sun/star/beans/PropertyValue.hpp>
#include <com/sun/star/beans/XPropertySet.hpp>
#include <com/sun/star/container/XNameAccess.hpp>
#include <com/sun/star/container/XNameContainer.hpp>
#include <com/sun/star/document/XDocumentRecovery.hpp>
#include <com/sun/star/embed/ElementModes.hpp>
#include <com/sun/star/embed/XStorage.hpp>
#include <com/sun/star/form/XLoadable.hpp>
#include <com/sun/star/frame/XStorable.hpp>
#include <com/sun/star/lang/XComponent.hpp>
#include <com/sun/star/lang/XMultiServiceFactory.hpp>
#include <com/sun/star/sdb/CommandType.hpp>
#include <com/sun/star/sdb/ParametersRequest.hpp>
#include <com/sun/star/sdb/SQLFilterOperator.hpp>
#include <com/sun/star/sdb/XCompletedExecution.hpp>
#include <com/sun/star/sdb/XInteractionSupplyParameters.hpp>
#include <com/sun/star/sdb/XOfficeDatabaseDocument.hpp>
#include <com/sun/star/sdb/XParametersSupplier.hpp>
#include <com/sun/star/sdb/XSingleSelectQueryComposer.hpp>
#include <com/sun/star/sdbc/DataType.hpp>
#include <com/sun/star/sdbc/XColumnLocate.hpp>
#include <com/sun/star/sdbc/XConnection.hpp>
#include <com/sun/star/sdbc/XParameters.hpp>
#include <com/sun/star/sdbc/XPreparedStatement.hpp>
#include <com/sun/star/sdbc/SQLException.hpp>
#include <com/sun/star/sdbc/XDatabaseMetaData.hpp>
#include <com/sun/star/sdbc/XResultSet.hpp>
#include <com/sun/star/sdbc/XResultSetUpdate.hpp>
#include <com/sun/star/sdbc/XRowSet.hpp>
#include <com/sun/star/sdbc/XRow.hpp>
#include <com/sun/star/sdbc/XRowUpdate.hpp>
#include <com/sun/star/sdbc/XStatement.hpp>
#include <com/sun/star/sdbcx/XColumnsSupplier.hpp>
#include <com/sun/star/sdbcx/XTablesSupplier.hpp>
#include <com/sun/star/task/XInteractionHandler.hpp>
#include <com/sun/star/util/Date.hpp>
#include <com/sun/star/util/XModifiable.hpp>
#include <com/sun/star/util/XRefreshable.hpp>
#include <comphelper/processfactory.hxx>
#include <comphelper/storagehelper.hxx>
#include <connectivity/predicateinput.hxx>
#include <cppuhelper/implbase.hxx>
#include <rtl/ustrbuf.hxx>
#include <unotools/tempfile.hxx>

#include <map>

using namespace ::com::sun::star;
using namespace ::com::sun::star::sdb;
using namespace ::com::sun::star::sdbc;
using namespace ::com::sun::star::uno;

class FirebirdTest
    : public DBTestBase
{
public:
    void testEmptyDBConnection();
    void testIntegerDatabase();
    void testTdf132924();
    void testTdf153057();
    void testTdf153057_RangeFilter();
    void testTdf153057_FractionalFilter();
    void testTdf173589_TableStandardFilter();
    void testTdf164328_AliasColumn();
    void testTdf164328_SameRealName();
    void testTdf164328_Aggregate();
    void testTdf96372_DerivedTableColumns();
    void testTdf96372_DerivedTableAutoFilter();
    void testTdf58586_JoinWithDerivedTable();
    void testRecoveryFileAfterSave();
    void testRecoveryFileWithUnsavedData();
    void testRecoveryFileKeepsOriginal();
    void testSaveACopyWithUnsavedData();
    void testSaveACopyKeepsOriginal();
    void testUnsavedDataNeedsRecovery();
    void testDataAfterRecoveryFileSavedOnClose();
    void testTdf174314_UnnamedParametersOnOneColumn();
    void testTdf156464_AutoValueWithTableAlias();
    void testTdf168012_GetColumns();
    void testTdf163996_ParameterIsNull();
    void testTdf105220_InsertReturning();
    void testTdf164324_SubformLinkByAlias();

    CPPUNIT_TEST_SUITE(FirebirdTest);
    CPPUNIT_TEST(testEmptyDBConnection);
    CPPUNIT_TEST(testIntegerDatabase);
    CPPUNIT_TEST(testTdf132924);
    CPPUNIT_TEST(testTdf153057);
    CPPUNIT_TEST(testTdf153057_RangeFilter);
    CPPUNIT_TEST(testTdf153057_FractionalFilter);
    CPPUNIT_TEST(testTdf173589_TableStandardFilter);
    CPPUNIT_TEST(testTdf164328_AliasColumn);
    CPPUNIT_TEST(testTdf164328_SameRealName);
    CPPUNIT_TEST(testTdf164328_Aggregate);
    CPPUNIT_TEST(testTdf96372_DerivedTableColumns);
    CPPUNIT_TEST(testTdf96372_DerivedTableAutoFilter);
    CPPUNIT_TEST(testTdf58586_JoinWithDerivedTable);
    CPPUNIT_TEST(testRecoveryFileAfterSave);
    CPPUNIT_TEST(testRecoveryFileWithUnsavedData);
    CPPUNIT_TEST(testRecoveryFileKeepsOriginal);
    CPPUNIT_TEST(testSaveACopyWithUnsavedData);
    CPPUNIT_TEST(testSaveACopyKeepsOriginal);
    CPPUNIT_TEST(testUnsavedDataNeedsRecovery);
    CPPUNIT_TEST(testDataAfterRecoveryFileSavedOnClose);
    CPPUNIT_TEST(testTdf174314_UnnamedParametersOnOneColumn);
    CPPUNIT_TEST(testTdf156464_AutoValueWithTableAlias);
    CPPUNIT_TEST(testTdf168012_GetColumns);
    CPPUNIT_TEST(testTdf163996_ParameterIsNull);
    CPPUNIT_TEST(testTdf105220_InsertReturning);
    CPPUNIT_TEST(testTdf164324_SubformLinkByAlias);
    CPPUNIT_TEST_SUITE_END();

private:
    enum class StoredCopy
    {
        RecoveryFile,
        SaveACopy
    };
    static void storeCopy(const uno::Reference<XOfficeDatabaseDocument>& xDocument,
                          const OUString& rURL, StoredCopy eCopy);
    void checkStoredCopy(bool bSaveBefore, StoredCopy eCopy);
    void checkCopyKeepsOriginal(StoredCopy eCopy);
};

/**
 * Test the loading of an "empty" file, i.e. the embedded database has not yet
 * been initialised (as occurs when a new .odb is created and opened by base).
 */
void FirebirdTest::testEmptyDBConnection()
{
    createTempCopy(u"firebird_empty.odb");
    uno::Reference< XOfficeDatabaseDocument > xDocument =
        getDocumentForUrl(maTempFile.GetURL());

    getConnectionForDocument(xDocument);
}

/**
 * Test reading of integers from a known .odb to verify that the data
 * can still be read on all systems.
 */
void FirebirdTest::testIntegerDatabase()
{
    loadFromFile(u"firebird_integer_ods12.odb");
    uno::Reference< XOfficeDatabaseDocument > xDocument(mxComponent, UNO_QUERY_THROW);

    uno::Reference< XConnection > xConnection =
        getConnectionForDocument(xDocument);

    uno::Reference< XStatement > xStatement = xConnection->createStatement();
    CPPUNIT_ASSERT(xStatement.is());

    uno::Reference< XResultSet > xResultSet = xStatement->executeQuery(
        u"SELECT * FROM TESTTABLE"_ustr);
    CPPUNIT_ASSERT(xResultSet.is());
    CPPUNIT_ASSERT(xResultSet->next());

    uno::Reference< XRow > xRow(xResultSet, UNO_QUERY);
    CPPUNIT_ASSERT(xRow.is());
    uno::Reference< XColumnLocate > xColumnLocate(xRow, UNO_QUERY);
    CPPUNIT_ASSERT(xColumnLocate.is());

    CPPUNIT_ASSERT_EQUAL(sal_Int16(-30000),
        xRow->getShort(xColumnLocate->findColumn(u"_SMALLINT"_ustr)));
    CPPUNIT_ASSERT_EQUAL(sal_Int32(-2100000000),
        xRow->getInt(xColumnLocate->findColumn(u"_INT"_ustr)));
    CPPUNIT_ASSERT_EQUAL(SAL_CONST_INT64(-9000000000000000000),
        xRow->getLong(xColumnLocate->findColumn(u"_BIGINT"_ustr)));
    CPPUNIT_ASSERT_EQUAL(u"5"_ustr,
        xRow->getString(xColumnLocate->findColumn(u"_CHAR"_ustr)));
    CPPUNIT_ASSERT_EQUAL(u"5"_ustr,
        xRow->getString(xColumnLocate->findColumn(u"_VARCHAR"_ustr)));

    CPPUNIT_ASSERT(!xResultSet->next()); // Should only be one row
}

void FirebirdTest::testTdf132924()
{
    loadFromFile(u"tdf132924.odb");
    uno::Reference< XOfficeDatabaseDocument > xDocument(mxComponent, UNO_QUERY_THROW);
    uno::Reference<XConnection> xConnection = getConnectionForDocument(xDocument);

    uno::Reference<XStatement> xStatement = xConnection->createStatement();
    CPPUNIT_ASSERT(xStatement.is());

    uno::Reference<XResultSet> xResultSet = xStatement->executeQuery(u"SELECT * FROM AliasTest"_ustr);
    CPPUNIT_ASSERT(xResultSet.is());
    CPPUNIT_ASSERT(xResultSet->next());

    uno::Reference<XRow> xRow(xResultSet, UNO_QUERY);
    CPPUNIT_ASSERT(xRow.is());
    uno::Reference<XColumnLocate> xColumnLocate(xRow, UNO_QUERY);
    CPPUNIT_ASSERT(xColumnLocate.is());

    // Without the fix in place, this test would have failed with:
    // - Expected: 1
    // - Actual  : The column name 'TestId' is not valid
    CPPUNIT_ASSERT_EQUAL(sal_Int16(1), xRow->getShort(xColumnLocate->findColumn(u"TestId"_ustr)));
    CPPUNIT_ASSERT_EQUAL(u"TestName"_ustr, xRow->getString(xColumnLocate->findColumn(u"TestName"_ustr)));
}

/**
 * Test for tdf#153057: filtering on DATE, TIME and TIMESTAMP columns via
 * a string value.  Before the fix, OPreparedStatement::setString() had no
 * cases for DataType::DATE / TIME / TIMESTAMP and would throw
 * "Incorrect type for setString" when a filter string was applied to such
 * a column in Base.
 */
void FirebirdTest::testTdf153057()
{
    // Create a fresh embedded Firebird database in a temp file.
    createTempCopy(u"firebird_empty.odb");
    uno::Reference<XOfficeDatabaseDocument> xDocument = getDocumentForUrl(maTempFile.GetURL());

    uno::Reference<XConnection> xConnection = getConnectionForDocument(xDocument);
    CPPUNIT_ASSERT(xConnection.is());

    // Create a table with DATE, TIME and TIMESTAMP columns and two rows.
    uno::Reference<XStatement> xStmt = xConnection->createStatement();
    xStmt->execute(u"CREATE TABLE \"TEMPORAL\" ("
                   " \"ID\"   INTEGER NOT NULL PRIMARY KEY,"
                   " \"D\"    DATE,"
                   " \"T\"    TIME,"
                   " \"TS\"   TIMESTAMP)"_ustr);

    xStmt->execute(
        u"INSERT INTO \"TEMPORAL\" VALUES(1, '2024-07-15', '14:30:00', '2024-07-15 14:30:00')"_ustr);
    xStmt->execute(
        u"INSERT INTO \"TEMPORAL\" VALUES(2, '2025-01-01', '09:00:00', '2025-01-01 09:00:00')"_ustr);
    xConnection->commit();

    // --- Test DATE filtering via setString ---
    // Before the fix this would throw "Incorrect type for setString".
    {
        uno::Reference<XPreparedStatement> xPS = xConnection->prepareStatement(
            u"SELECT \"ID\" FROM \"TEMPORAL\" WHERE \"D\" = ?"_ustr);
        uno::Reference<XParameters> xParams(xPS, UNO_QUERY_THROW);
        xParams->setString(1, u"2024-07-15"_ustr);

        uno::Reference<XResultSet> xRS = xPS->executeQuery();
        CPPUNIT_ASSERT_MESSAGE("DATE filter: expected at least one row", xRS->next());
        uno::Reference<XRow> xRow(xRS, UNO_QUERY_THROW);
        CPPUNIT_ASSERT_EQUAL_MESSAGE("DATE filter: wrong row returned", sal_Int32(1),
                                     xRow->getInt(1));
        CPPUNIT_ASSERT_MESSAGE("DATE filter: expected exactly one row", !xRS->next());
    }

    // --- Test TIME filtering via setString ---
    {
        uno::Reference<XPreparedStatement> xPS = xConnection->prepareStatement(
            u"SELECT \"ID\" FROM \"TEMPORAL\" WHERE \"T\" = ?"_ustr);
        uno::Reference<XParameters> xParams(xPS, UNO_QUERY_THROW);
        xParams->setString(1, u"09:00:00"_ustr);

        uno::Reference<XResultSet> xRS = xPS->executeQuery();
        CPPUNIT_ASSERT_MESSAGE("TIME filter: expected at least one row", xRS->next());
        uno::Reference<XRow> xRow(xRS, UNO_QUERY_THROW);
        CPPUNIT_ASSERT_EQUAL_MESSAGE("TIME filter: wrong row returned", sal_Int32(2),
                                     xRow->getInt(1));
        CPPUNIT_ASSERT_MESSAGE("TIME filter: expected exactly one row", !xRS->next());
    }

    // --- Test TIMESTAMP filtering via setString ---
    {
        uno::Reference<XPreparedStatement> xPS = xConnection->prepareStatement(
            u"SELECT \"ID\" FROM \"TEMPORAL\" WHERE \"TS\" = ?"_ustr);
        uno::Reference<XParameters> xParams(xPS, UNO_QUERY_THROW);
        xParams->setString(1, u"2025-01-01 09:00:00"_ustr);

        uno::Reference<XResultSet> xRS = xPS->executeQuery();
        CPPUNIT_ASSERT_MESSAGE("TIMESTAMP filter: expected at least one row", xRS->next());
        uno::Reference<XRow> xRow(xRS, UNO_QUERY_THROW);
        CPPUNIT_ASSERT_EQUAL_MESSAGE("TIMESTAMP filter: wrong row returned", sal_Int32(2),
                                     xRow->getInt(1));
        CPPUNIT_ASSERT_MESSAGE("TIMESTAMP filter: expected exactly one row", !xRS->next());
    }
}

/**
 * Test for tdf#153057: a range filter on a TIME column built via
 * XSingleSelectQueryComposer::setStructuredFilter(). This exercises
 * OPredicateInputController -> OSQLParser::buildDate() ->
 * DBTypeConversion::toTimeString(), a different code path from
 * testTdf153057()'s setString() test above. Before the fix,
 * a whole-second TIME value got ".000000000" into
 * the generated SQL, which Firebird rejects.
 */
void FirebirdTest::testTdf153057_RangeFilter()
{
    createTempCopy(u"firebird_empty.odb");
    uno::Reference<XOfficeDatabaseDocument> xDocument = getDocumentForUrl(maTempFile.GetURL());
    uno::Reference<XConnection> xConnection = getConnectionForDocument(xDocument);
    CPPUNIT_ASSERT(xConnection.is());

    uno::Reference<XStatement> xStmt = xConnection->createStatement();
    xStmt->execute(u"CREATE TABLE \"DURATIONS\" ("
                   " \"ID\" INTEGER NOT NULL PRIMARY KEY,"
                   " \"T\"  TIME)"_ustr);
    xStmt->execute(u"INSERT INTO \"DURATIONS\" VALUES(1, '00:01:00')"_ustr);
    xStmt->execute(u"INSERT INTO \"DURATIONS\" VALUES(2, '00:03:00')"_ustr);
    xStmt->execute(u"INSERT INTO \"DURATIONS\" VALUES(3, '00:05:00')"_ustr);
    xConnection->commit();

    // A table created directly via SQL isn't visible to the connection's
    // cached table container until it's explicitly refreshed (matches the
    // "Refresh Tables" UI command). Without this, the composer below can't
    // resolve "T" as a typed select column and silently falls back to an
    // untyped/unquoted filter-value path.
    uno::Reference<sdbcx::XTablesSupplier> xTablesSupplier(xConnection, UNO_QUERY_THROW);
    uno::Reference<util::XRefreshable> xTablesRefresh(xTablesSupplier->getTables(), UNO_QUERY_THROW);
    xTablesRefresh->refresh();

    uno::Reference<lang::XMultiServiceFactory> xFactory(xConnection, UNO_QUERY_THROW);
    uno::Reference<XSingleSelectQueryComposer> xComposer(
        xFactory->createInstance(u"com.sun.star.sdb.SingleSelectQueryComposer"_ustr),
        UNO_QUERY_THROW);
    xComposer->setQuery(u"SELECT \"ID\", \"T\" FROM \"DURATIONS\""_ustr);

    beans::PropertyValue aLower, aUpper;
    aLower.Name = u"\"T\""_ustr;
    aLower.Handle = SQLFilterOperator::GREATER_EQUAL;
    aLower.Value <<= u"00:02:00"_ustr;
    aUpper.Name = u"\"T\""_ustr;
    aUpper.Handle = SQLFilterOperator::LESS_EQUAL;
    aUpper.Value <<= u"00:04:00"_ustr;

    Sequence<Sequence<beans::PropertyValue>> aFilter{ { aLower, aUpper } };

    // Before the fix: SQLException "conversion error from string ..." here,
    // because the generated literal was "... AND \"T\" <= '00:04:00.000000000'".
    xComposer->setStructuredFilter(aFilter);

    uno::Reference<XStatement> xQueryStmt = xConnection->createStatement();
    uno::Reference<XResultSet> xRS = xQueryStmt->executeQuery(xComposer->getQuery());
    uno::Reference<XRow> xRow(xRS, UNO_QUERY_THROW);

    CPPUNIT_ASSERT_MESSAGE("range filter: expected a row", xRS->next());
    CPPUNIT_ASSERT_EQUAL_MESSAGE("range filter: wrong row returned", sal_Int32(2), xRow->getInt(1));
    CPPUNIT_ASSERT_MESSAGE("range filter: expected exactly one row", !xRS->next());
}

/**
 * Regression test for a fractional-seconds TIME filter, distinct from
 * testTdf153057_RangeFilter() above.
 */
void FirebirdTest::testTdf153057_FractionalFilter()
{
    createTempCopy(u"firebird_empty.odb");
    uno::Reference<XOfficeDatabaseDocument> xDocument = getDocumentForUrl(maTempFile.GetURL());
    uno::Reference<XConnection> xConnection = getConnectionForDocument(xDocument);
    CPPUNIT_ASSERT(xConnection.is());

    uno::Reference<XStatement> xStmt = xConnection->createStatement();
    xStmt->execute(u"CREATE TABLE \"DURATIONS2\" ("
                   " \"ID\" INTEGER NOT NULL PRIMARY KEY,"
                   " \"T\"  TIME)"_ustr);
    xStmt->execute(u"INSERT INTO \"DURATIONS2\" VALUES(1, '00:01:00')"_ustr);
    xStmt->execute(u"INSERT INTO \"DURATIONS2\" VALUES(2, '00:03:00.1235')"_ustr);
    xStmt->execute(u"INSERT INTO \"DURATIONS2\" VALUES(3, '00:05:00')"_ustr);
    xConnection->commit();

    uno::Reference<sdbcx::XTablesSupplier> xTablesSupplier(xConnection, UNO_QUERY_THROW);
    uno::Reference<util::XRefreshable> xTablesRefresh(xTablesSupplier->getTables(), UNO_QUERY_THROW);
    xTablesRefresh->refresh();

    uno::Reference<lang::XMultiServiceFactory> xFactory(xConnection, UNO_QUERY_THROW);
    uno::Reference<XSingleSelectQueryComposer> xComposer(
        xFactory->createInstance(u"com.sun.star.sdb.SingleSelectQueryComposer"_ustr),
        UNO_QUERY_THROW);
    xComposer->setQuery(u"SELECT \"ID\", \"T\" FROM \"DURATIONS2\""_ustr);

    // A value with genuine sub-decisecond precision (6 significant fractional
    // digits) should be rounded to 4 digits for Firebird
    beans::PropertyValue aEquals;
    aEquals.Name = u"\"T\""_ustr;
    aEquals.Handle = SQLFilterOperator::EQUAL;
    aEquals.Value <<= u"00:03:00.123456"_ustr;

    Sequence<Sequence<beans::PropertyValue>> aFilter{ { aEquals } };

    xComposer->setStructuredFilter(aFilter);

    uno::Reference<XStatement> xQueryStmt = xConnection->createStatement();
    uno::Reference<XResultSet> xRS = xQueryStmt->executeQuery(xComposer->getQuery());
    uno::Reference<XRow> xRow(xRS, UNO_QUERY_THROW);

    CPPUNIT_ASSERT_MESSAGE("fractional filter: expected a row", xRS->next());
    CPPUNIT_ASSERT_EQUAL_MESSAGE("fractional filter: wrong row returned", sal_Int32(2), xRow->getInt(1));
    CPPUNIT_ASSERT_MESSAGE("fractional filter: expected exactly one row", !xRS->next());
}

/**
 * Regression test for tdf#173589: filtering a TIME column via the Standard
 * Filter dialog on a raw table (Table Data View) returned an
 * empty result.
 */
void FirebirdTest::testTdf173589_TableStandardFilter()
{
    createTempCopy(u"firebird_empty.odb");
    uno::Reference<XOfficeDatabaseDocument> xDocument = getDocumentForUrl(maTempFile.GetURL());
    uno::Reference<XConnection> xConnection = getConnectionForDocument(xDocument);
    CPPUNIT_ASSERT(xConnection.is());

    uno::Reference<XStatement> xStmt = xConnection->createStatement();
    xStmt->execute(u"CREATE TABLE \"TITLES\" ("
                   " \"ID\" INTEGER NOT NULL PRIMARY KEY,"
                   " \"Duration\"  TIME)"_ustr);
    xStmt->execute(u"INSERT INTO \"TITLES\" VALUES(1, '00:01:00')"_ustr);
    xStmt->execute(u"INSERT INTO \"TITLES\" VALUES(2, '00:05:00')"_ustr);
    xStmt->execute(u"INSERT INTO \"TITLES\" VALUES(3, '00:09:00')"_ustr);
    xConnection->commit();

    uno::Reference<sdbcx::XTablesSupplier> xTablesSupplier(xConnection, UNO_QUERY_THROW);
    uno::Reference<util::XRefreshable> xTablesRefresh(xTablesSupplier->getTables(), UNO_QUERY_THROW);
    xTablesRefresh->refresh();

    uno::Reference<lang::XMultiServiceFactory> xFactory(xConnection, UNO_QUERY_THROW);
    uno::Reference<XSingleSelectQueryComposer> xComposer(
        xFactory->createInstance(u"com.sun.star.sdb.SingleSelectQueryComposer"_ustr),
        UNO_QUERY_THROW);
    xComposer->setQuery(u"SELECT \"ID\", \"Duration\" FROM \"TITLES\""_ustr);

    uno::Reference<container::XNameAccess> xColumns(
        uno::Reference<sdbcx::XColumnsSupplier>(xComposer, UNO_QUERY_THROW)->getColumns());
    uno::Reference<beans::XPropertySet> xColumn(xColumns->getByName(u"Duration"_ustr), UNO_QUERY_THROW);

    ::dbtools::OPredicateInputController aPredicateInput(getComponentContext(), xConnection);
    OUString sPredicateValue;
    aPredicateInput.getPredicateValue(u"00:05:00"_ustr, xColumn) >>= sPredicateValue;
    CPPUNIT_ASSERT_MESSAGE("tdf173589: predicate value must not be empty", !sPredicateValue.isEmpty());

    beans::PropertyValue aFilter;
    aFilter.Name = u"\"Duration\""_ustr;
    aFilter.Handle = SQLFilterOperator::LESS;
    aFilter.Value <<= sPredicateValue;

    Sequence<Sequence<beans::PropertyValue>> aFilterSeq{ { aFilter } };

    xComposer->setStructuredFilter(aFilterSeq);

    uno::Reference<XStatement> xQueryStmt = xConnection->createStatement();
    uno::Reference<XResultSet> xRS = xQueryStmt->executeQuery(xComposer->getQuery());
    uno::Reference<XRow> xRow(xRS, UNO_QUERY_THROW);

    CPPUNIT_ASSERT_MESSAGE("tdf173589: expected a row", xRS->next());
    CPPUNIT_ASSERT_EQUAL_MESSAGE("tdf173589: wrong row returned", sal_Int32(1), xRow->getInt(1));
    CPPUNIT_ASSERT_MESSAGE("tdf173589: expected exactly one row", !xRS->next());
}

namespace
{
void lcl_createAliasTestTables(const uno::Reference<XConnection>& xConnection)
{
    uno::Reference<XStatement> xStmt = xConnection->createStatement();
    xStmt->execute(u"CREATE TABLE \"T1\" (\"ID\" INTEGER NOT NULL PRIMARY KEY,"
                   " \"NAME\" VARCHAR(20))"_ustr);
    xStmt->execute(u"INSERT INTO \"T1\" VALUES(1, 'Annemone')"_ustr);
    xStmt->execute(u"INSERT INTO \"T1\" VALUES(2, 'Bert')"_ustr);
    xStmt->execute(u"INSERT INTO \"T1\" VALUES(3, 'Clara')"_ustr);
    // same column name as in "T1", but a different type
    xStmt->execute(u"CREATE TABLE \"T2\" (\"ID\" INTEGER NOT NULL PRIMARY KEY,"
                   " \"NAME\" INTEGER)"_ustr);
    xStmt->execute(u"INSERT INTO \"T2\" VALUES(1, 10)"_ustr);
    xStmt->execute(u"INSERT INTO \"T2\" VALUES(2, 20)"_ustr);
    xStmt->execute(u"INSERT INTO \"T2\" VALUES(3, 30)"_ustr);
    xConnection->commit();

    uno::Reference<sdbcx::XTablesSupplier> xTablesSupplier(xConnection, UNO_QUERY_THROW);
    uno::Reference<util::XRefreshable> xTablesRefresh(xTablesSupplier->getTables(),
                                                      UNO_QUERY_THROW);
    xTablesRefresh->refresh();
}

uno::Reference<XSingleSelectQueryComposer>
lcl_createComposer(const uno::Reference<XConnection>& xConnection, const OUString& rQuery)
{
    uno::Reference<lang::XMultiServiceFactory> xFactory(xConnection, UNO_QUERY_THROW);
    uno::Reference<XSingleSelectQueryComposer> xComposer(
        xFactory->createInstance(u"com.sun.star.sdb.SingleSelectQueryComposer"_ustr),
        UNO_QUERY_THROW);
    xComposer->setElementaryQuery(rQuery);
    return xComposer;
}

sal_Int32 lcl_countRows(const uno::Reference<XConnection>& xConnection, const OUString& rQuery)
{
    uno::Reference<XResultSet> xRS = xConnection->createStatement()->executeQuery(rQuery);
    sal_Int32 nRows = 0;
    while (xRS->next())
        ++nRows;
    return nRows;
}

Sequence<Sequence<beans::PropertyValue>> lcl_makeFilter(const OUString& rName, sal_Int32 nOperator,
                                                        const OUString& rValue)
{
    beans::PropertyValue aCondition;
    aCondition.Name = rName;
    aCondition.Handle = nOperator;
    aCondition.Value <<= rValue;
    return { { aCondition } };
}

// "MASTER" has the rows 1, 2, 3; "DETAIL" has 2, 3 and 1 rows pointing to them via "Number"
void lcl_createDerivedTableTestTables(const uno::Reference<XConnection>& xConnection)
{
    uno::Reference<XStatement> xStmt = xConnection->createStatement();
    xStmt->execute(u"CREATE TABLE \"MASTER\" ("
                   " \"ID\" INTEGER NOT NULL PRIMARY KEY,"
                   " \"Title\" VARCHAR(20))"_ustr);
    xStmt->execute(u"CREATE TABLE \"DETAIL\" ("
                   " \"ID\" INTEGER NOT NULL PRIMARY KEY,"
                   " \"Name\" VARCHAR(20),"
                   " \"Number\" INTEGER)"_ustr);
    xStmt->execute(u"INSERT INTO \"MASTER\" VALUES(1, 'One')"_ustr);
    xStmt->execute(u"INSERT INTO \"MASTER\" VALUES(2, 'Two')"_ustr);
    xStmt->execute(u"INSERT INTO \"MASTER\" VALUES(3, 'Three')"_ustr);
    xStmt->execute(u"INSERT INTO \"DETAIL\" VALUES(1, 'a1', 1)"_ustr);
    xStmt->execute(u"INSERT INTO \"DETAIL\" VALUES(2, 'a2', 1)"_ustr);
    xStmt->execute(u"INSERT INTO \"DETAIL\" VALUES(3, 'b1', 2)"_ustr);
    xStmt->execute(u"INSERT INTO \"DETAIL\" VALUES(4, 'b2', 2)"_ustr);
    xStmt->execute(u"INSERT INTO \"DETAIL\" VALUES(5, 'b3', 2)"_ustr);
    xStmt->execute(u"INSERT INTO \"DETAIL\" VALUES(6, 'c1', 3)"_ustr);
    xConnection->commit();

    uno::Reference<sdbcx::XTablesSupplier> xTablesSupplier(xConnection, UNO_QUERY_THROW);
    uno::Reference<util::XRefreshable> xTablesRefresh(xTablesSupplier->getTables(), UNO_QUERY_THROW);
    xTablesRefresh->refresh();
}

uno::Reference<beans::XPropertySet>
lcl_getComposerColumn(const uno::Reference<XSingleSelectQueryComposer>& xComposer,
                      const OUString& rColumnName)
{
    uno::Reference<container::XNameAccess> xColumns(
        uno::Reference<sdbcx::XColumnsSupplier>(xComposer, UNO_QUERY_THROW)->getColumns());
    return uno::Reference<beans::XPropertySet>(xColumns->getByName(rColumnName), UNO_QUERY_THROW);
}

// like the AutoFilter does: filter by the value of a column in the current row of a row set
OUString lcl_autoFilter(const uno::Reference<XConnection>& xConnection, const OUString& rQuery,
                        const OUString& rColumnName, sal_Int32 nValue)
{
    uno::Reference<XRowSet> xRowSet(
        comphelper::getProcessServiceFactory()->createInstance(u"com.sun.star.sdb.RowSet"_ustr),
        UNO_QUERY_THROW);
    uno::Reference<beans::XPropertySet> xRowSetProps(xRowSet, UNO_QUERY_THROW);
    xRowSetProps->setPropertyValue(u"ActiveConnection"_ustr, Any(xConnection));
    xRowSetProps->setPropertyValue(u"CommandType"_ustr, Any(CommandType::COMMAND));
    xRowSetProps->setPropertyValue(u"Command"_ustr, Any(rQuery));
    xRowSet->execute();

    uno::Reference<container::XNameAccess> xRowSetColumns(
        uno::Reference<sdbcx::XColumnsSupplier>(xRowSet, UNO_QUERY_THROW)->getColumns());
    uno::Reference<beans::XPropertySet> xRowSetColumn(xRowSetColumns->getByName(rColumnName),
                                                      UNO_QUERY_THROW);
    bool bFound = false;
    while (!bFound && xRowSet->next())
        bFound = xRowSetColumn->getPropertyValue(u"Value"_ustr) == Any(nValue);
    CPPUNIT_ASSERT_MESSAGE("no row with the value to filter by", bFound);

    uno::Reference<XSingleSelectQueryComposer> xComposer = lcl_createComposer(xConnection, rQuery);
    xComposer->appendFilterByColumn(xRowSetColumn, true, SQLFilterOperator::EQUAL);
    return xComposer->getQuery();
}
}

/**
 * tdf#164328: the Standard Filter on a query column with an alias passes the
 * real column name, while the composer's select columns are named by alias.
 */
void FirebirdTest::testTdf164328_AliasColumn()
{
    createTempCopy(u"firebird_empty.odb");
    uno::Reference<XOfficeDatabaseDocument> xDocument = getDocumentForUrl(maTempFile.GetURL());
    uno::Reference<XConnection> xConnection = getConnectionForDocument(xDocument);
    lcl_createAliasTestTables(xConnection);

    uno::Reference<XSingleSelectQueryComposer> xComposer
        = lcl_createComposer(xConnection, u"SELECT \"ID\", \"NAME\" AS \"ALIAS\" FROM \"T1\""_ustr);
    xComposer->setStructuredFilter(
        lcl_makeFilter(u"\"T1\".\"NAME\""_ustr, SQLFilterOperator::EQUAL, u"Annemone"_ustr));

    // Without the fix in place, the value was quoted as an identifier ("Annemone")
    CPPUNIT_ASSERT_EQUAL(u"( \"T1\".\"NAME\" = 'Annemone' )"_ustr, xComposer->getFilter());
    CPPUNIT_ASSERT_EQUAL(sal_Int32(1), lcl_countRows(xConnection, xComposer->getQuery()));
}

/**
 * tdf#164328: two select columns with the same real name from different
 * tables; the value must be converted using the column of the filtered table.
 */
void FirebirdTest::testTdf164328_SameRealName()
{
    createTempCopy(u"firebird_empty.odb");
    uno::Reference<XOfficeDatabaseDocument> xDocument = getDocumentForUrl(maTempFile.GetURL());
    uno::Reference<XConnection> xConnection = getConnectionForDocument(xDocument);
    lcl_createAliasTestTables(xConnection);

    // the INTEGER column comes first
    uno::Reference<XSingleSelectQueryComposer> xComposer = lcl_createComposer(
        xConnection, u"SELECT \"T2\".\"NAME\" AS \"B\", \"T1\".\"NAME\" AS \"A\" FROM \"T1\", "
                     "\"T2\" WHERE \"T1\".\"ID\" = \"T2\".\"ID\""_ustr);
    xComposer->setStructuredFilter(
        lcl_makeFilter(u"\"T1\".\"NAME\""_ustr, SQLFilterOperator::EQUAL, u"Annemone"_ustr));

    CPPUNIT_ASSERT_EQUAL(u"( \"T1\".\"NAME\" = 'Annemone' )"_ustr, xComposer->getFilter());
    CPPUNIT_ASSERT_EQUAL(sal_Int32(1), lcl_countRows(xConnection, xComposer->getQuery()));
}

/**
 * tdf#164328: filtering on an aggregate function with an alias (COUNT AS "CNT"),
 * which the Standard Filter adds as a HAVING condition; the function must still be
 * handled as a function and not be matched by its real name.
 */
void FirebirdTest::testTdf164328_Aggregate()
{
    createTempCopy(u"firebird_empty.odb");
    uno::Reference<XOfficeDatabaseDocument> xDocument = getDocumentForUrl(maTempFile.GetURL());
    uno::Reference<XConnection> xConnection = getConnectionForDocument(xDocument);
    lcl_createAliasTestTables(xConnection);

    uno::Reference<XSingleSelectQueryComposer> xComposer = lcl_createComposer(
        xConnection,
        u"SELECT \"NAME\", COUNT( \"ID\" ) AS \"CNT\" FROM \"T1\" GROUP BY \"NAME\""_ustr);
    xComposer->setStructuredHavingClause(
        lcl_makeFilter(u"COUNT( \"ID\" )"_ustr, SQLFilterOperator::GREATER, u"0"_ustr));

    CPPUNIT_ASSERT_EQUAL(u"( COUNT( \"ID\" ) > 0 )"_ustr, xComposer->getHavingClause());
    CPPUNIT_ASSERT_EQUAL(sal_Int32(3), lcl_countRows(xConnection, xComposer->getQuery()));
}

/**
 * tdf#96372, tdf#158453: the columns of a sub query in the FROM clause belong to that sub query,
 * known by its range variable. Before the fix, the table name came from the driver's result set
 * metadata (the inner table for Firebird, SYSTEM_SUBQUERY for HSQLDB), so filters and subform
 * links built from it referred to a table which does not exist in the outer query.
 */
void FirebirdTest::testTdf96372_DerivedTableColumns()
{
    createTempCopy(u"firebird_empty.odb");
    uno::Reference<XOfficeDatabaseDocument> xDocument = getDocumentForUrl(maTempFile.GetURL());
    uno::Reference<XConnection> xConnection = getConnectionForDocument(xDocument);
    lcl_createDerivedTableTestTables(xConnection);

    const std::pair<OUString, OUString> aQueries[] = {
        { u"SELECT * FROM ( SELECT \"ID\", \"Name\", \"Number\" FROM \"DETAIL\" ) AS \"a\""_ustr,
          u"a"_ustr },
        { u"SELECT \"a\".* FROM ( SELECT \"ID\", \"Name\", \"Number\" FROM \"DETAIL\" ) AS \"a\""_ustr,
          u"a"_ustr },
        { u"SELECT \"a\".\"Number\" FROM ( SELECT \"ID\", \"Number\" FROM \"DETAIL\" ) AS \"a\""_ustr,
          u"a"_ustr },
        // nested sub queries, like in tdf#158453
        { u"SELECT \"b\".* FROM ( SELECT \"a\".* FROM ( SELECT \"ID\", \"Number\" FROM \"DETAIL\" ) AS \"a\" ) AS \"b\""_ustr,
          u"b"_ustr },
        // the column list after the range variable renames the columns
        { u"SELECT * FROM ( SELECT \"ID\", \"Name\" FROM \"DETAIL\" ) AS \"a\" ( \"Number\", \"Label\" )"_ustr,
          u"a"_ustr },
        // no range variable, so no table name
        { u"SELECT * FROM ( SELECT \"ID\", \"Name\", \"Number\" FROM \"DETAIL\" )"_ustr,
          u""_ustr },
    };
    for (auto const & [ rQuery, rTableName ] : aQueries)
    {
        uno::Reference<XSingleSelectQueryComposer> xComposer = lcl_createComposer(xConnection, rQuery);
        uno::Reference<beans::XPropertySet> xColumn = lcl_getComposerColumn(xComposer, u"Number"_ustr);

        CPPUNIT_ASSERT_EQUAL_MESSAGE(rQuery.toUtf8().getStr(), rTableName,
                                     xColumn->getPropertyValue(u"TableName"_ustr).get<OUString>());
        CPPUNIT_ASSERT_EQUAL_MESSAGE(rQuery.toUtf8().getStr(), u"Number"_ustr,
                                     xColumn->getPropertyValue(u"RealName"_ustr).get<OUString>());
        CPPUNIT_ASSERT_MESSAGE(rQuery.toUtf8().getStr(),
                               !xColumn->getPropertyValue(u"Function"_ustr).get<bool>());
        CPPUNIT_ASSERT_EQUAL_MESSAGE(rQuery.toUtf8().getStr(), DataType::INTEGER,
                                     xColumn->getPropertyValue(u"Type"_ustr).get<sal_Int32>());

        // a sub query is no table which could be updated
        uno::Reference<container::XNameAccess> xTables(
            uno::Reference<sdbcx::XTablesSupplier>(xComposer, UNO_QUERY_THROW)->getTables());
        CPPUNIT_ASSERT_MESSAGE(rQuery.toUtf8().getStr(), !xTables->getElementNames().hasElements());
    }
}

/**
 * tdf#96372: AutoFilter on a query selecting from a sub query. Before the fix, Firebird rejected
 * the generated condition on "DETAIL"."Number", or on ""."Number" without range variable.
 */
void FirebirdTest::testTdf96372_DerivedTableAutoFilter()
{
    createTempCopy(u"firebird_empty.odb");
    uno::Reference<XOfficeDatabaseDocument> xDocument = getDocumentForUrl(maTempFile.GetURL());
    uno::Reference<XConnection> xConnection = getConnectionForDocument(xDocument);
    lcl_createDerivedTableTestTables(xConnection);

    const OUString aQueries[] = {
        u"SELECT * FROM ( SELECT \"ID\", \"Name\", \"Number\" FROM \"DETAIL\" ) AS \"a\""_ustr,
        u"SELECT \"a\".* FROM ( SELECT \"ID\", \"Name\", \"Number\" FROM \"DETAIL\" ) AS \"a\""_ustr,
        u"SELECT * FROM ( SELECT \"ID\", \"Name\", \"Number\" FROM \"DETAIL\" )"_ustr,
    };
    for (auto const& rQuery : aQueries)
    {
        const OUString sFiltered = lcl_autoFilter(xConnection, rQuery, u"Number"_ustr, 2);
        CPPUNIT_ASSERT_EQUAL_MESSAGE(sFiltered.toUtf8().getStr(), sal_Int32(3),
                                     lcl_countRows(xConnection, sFiltered));
    }
}

/**
 * tdf#58586: a table joined with a sub query. Before the fix, "*" was only expanded for the
 * table, and the AutoFilter on the aggregate of the sub query generated an empty table name.
 */
void FirebirdTest::testTdf58586_JoinWithDerivedTable()
{
    createTempCopy(u"firebird_empty.odb");
    uno::Reference<XOfficeDatabaseDocument> xDocument = getDocumentForUrl(maTempFile.GetURL());
    uno::Reference<XConnection> xConnection = getConnectionForDocument(xDocument);
    lcl_createDerivedTableTestTables(xConnection);

    const OUString sQuery = u"SELECT * FROM \"MASTER\" LEFT OUTER JOIN"
                            " ( SELECT \"Number\", MAX( \"ID\" ) AS \"LastID\" FROM \"DETAIL\""
                            " GROUP BY \"Number\" ) AS \"d\" ON \"MASTER\".\"ID\" = \"d\".\"Number\""_ustr;
    uno::Reference<XSingleSelectQueryComposer> xComposer = lcl_createComposer(xConnection, sQuery);

    uno::Reference<beans::XPropertySet> xColumn = lcl_getComposerColumn(xComposer, u"LastID"_ustr);
    CPPUNIT_ASSERT_EQUAL(u"d"_ustr, xColumn->getPropertyValue(u"TableName"_ustr).get<OUString>());
    CPPUNIT_ASSERT_EQUAL(u"LastID"_ustr, xColumn->getPropertyValue(u"RealName"_ustr).get<OUString>());
    CPPUNIT_ASSERT(!xColumn->getPropertyValue(u"Function"_ustr).get<bool>());

    // the columns of the table still belong to it, and it is the only table
    xColumn = lcl_getComposerColumn(xComposer, u"Title"_ustr);
    CPPUNIT_ASSERT_EQUAL(u"MASTER"_ustr, xColumn->getPropertyValue(u"TableName"_ustr).get<OUString>());
    uno::Reference<container::XNameAccess> xTables(
        uno::Reference<sdbcx::XTablesSupplier>(xComposer, UNO_QUERY_THROW)->getTables());
    CPPUNIT_ASSERT_EQUAL(sal_Int32(1), xTables->getElementNames().getLength());

    const OUString sFiltered = lcl_autoFilter(xConnection, sQuery, u"LastID"_ustr, 5);
    CPPUNIT_ASSERT_EQUAL_MESSAGE(sFiltered.toUtf8().getStr(), sal_Int32(1),
                                 lcl_countRows(xConnection, sFiltered));
}

void FirebirdTest::storeCopy(const uno::Reference<XOfficeDatabaseDocument>& xDocument,
                            const OUString& rURL, StoredCopy eCopy)
{
    if (eCopy == StoredCopy::RecoveryFile)
    {
        uno::Reference<document::XDocumentRecovery> xRecovery(xDocument, UNO_QUERY_THROW);
        xRecovery->storeToRecoveryFile(rURL, {});
    }
    else
    {
        uno::Reference<frame::XStorable> xStorable(xDocument, UNO_QUERY_THROW);
        xStorable->storeToURL(rURL, {});
    }
}

namespace
{
/// Create the table RECOVERED with the rows 1 to nRows, and commit.
void lcl_createRecoveredTable(const uno::Reference<XConnection>& xConnection, sal_Int32 nRows)
{
    uno::Reference<XStatement> xStmt = xConnection->createStatement();
    xStmt->execute(u"CREATE TABLE \"RECOVERED\" (\"ID\" INTEGER NOT NULL PRIMARY KEY)"_ustr);
    for (sal_Int32 i = 1; i <= nRows; ++i)
        xStmt->execute("INSERT INTO \"RECOVERED\" VALUES(" + OUString::number(i) + ")");
    xConnection->commit();
}

/// The number of rows in the table RECOVERED, or -1 if there is no such table.
sal_Int32 lcl_countRecoveredRows(const uno::Reference<XConnection>& xConnection)
{
    try
    {
        uno::Reference<XStatement> xStmt = xConnection->createStatement();
        uno::Reference<XResultSet> xRS
            = xStmt->executeQuery(u"SELECT COUNT(*) FROM \"RECOVERED\""_ustr);
        uno::Reference<XRow> xRow(xRS, UNO_QUERY_THROW);
        CPPUNIT_ASSERT(xRS->next());
        return xRow->getInt(1);
    }
    catch (const SQLException&)
    {
        return -1;
    }
}
}

/**
 * Write rows into an embedded Firebird database, store a copy of the document
 * (a recovery file, or Save a Copy), then load that copy and check that the
 * rows are in it.
 */
void FirebirdTest::checkStoredCopy(bool bSaveBefore, StoredCopy eCopy)
{
    createTempCopy(u"firebird_empty.odb");
    uno::Reference<XOfficeDatabaseDocument> xDocument = getDocumentForUrl(maTempFile.GetURL());
    uno::Reference<XConnection> xConnection = getConnectionForDocument(xDocument);
    lcl_createRecoveredTable(xConnection, 2);

    if (bSaveBefore)
    {
        uno::Reference<frame::XStorable> xStorable(xDocument, UNO_QUERY_THROW);
        xStorable->store();
    }

    utl::TempFileNamed aCopyFile;
    aCopyFile.EnableKillingFile();
    storeCopy(xDocument, aCopyFile.GetURL(), eCopy);

    // Close the original document, so that only the copy is left to read from
    xConnection.clear();
    xDocument.clear();
    uno::Reference<util::XCloseable> xCloseable(mxComponent, UNO_QUERY_THROW);
    xCloseable->close(false);
    mxComponent.clear();

    uno::Reference<XOfficeDatabaseDocument> xCopy = getDocumentForUrl(aCopyFile.GetURL());
    uno::Reference<XConnection> xCopyConnection = getConnectionForDocument(xCopy);
    CPPUNIT_ASSERT_EQUAL_MESSAGE("rows found in the stored copy", sal_Int32(2),
                                 lcl_countRecoveredRows(xCopyConnection));
}

/**
 * Control case: the data was saved before autorecovery ran, so the recovery
 * file must contain it.
 */
void FirebirdTest::testRecoveryFileAfterSave() { checkStoredCopy(true, StoredCopy::RecoveryFile); }

/**
 * The data was not saved before autorecovery ran. The recovery file should
 * still contain it, since recovering from a crash is what it is for.
 */
void FirebirdTest::testRecoveryFileWithUnsavedData()
{
    checkStoredCopy(false, StoredCopy::RecoveryFile);
}

/**
 * Storing a copy (a recovery file, or Save a Copy) must not write the unsaved
 * data into the document file itself: the user did not save.
 */
void FirebirdTest::checkCopyKeepsOriginal(StoredCopy eCopy)
{
    createTempCopy(u"firebird_empty.odb");
    uno::Reference<XOfficeDatabaseDocument> xDocument = getDocumentForUrl(maTempFile.GetURL());
    uno::Reference<XConnection> xConnection = getConnectionForDocument(xDocument);
    lcl_createRecoveredTable(xConnection, 1);

    utl::TempFileNamed aCopyFile;
    aCopyFile.EnableKillingFile();
    storeCopy(xDocument, aCopyFile.GetURL(), eCopy);

    // firebird_empty.odb has no database/firebird.fbk; it appears only if the data was written
    uno::Reference<embed::XStorage> xOriginal = comphelper::OStorageHelper::GetStorageFromURL(
        maTempFile.GetURL(), embed::ElementModes::READ);
    bool bWritten = xOriginal->hasByName(u"database"_ustr)
                    && xOriginal->openStorageElement(u"database"_ustr, embed::ElementModes::READ)
                           ->hasByName(u"firebird.fbk"_ustr);
    CPPUNIT_ASSERT_MESSAGE("unsaved data written into the document file", !bWritten);
}

void FirebirdTest::testRecoveryFileKeepsOriginal()
{
    checkCopyKeepsOriginal(StoredCopy::RecoveryFile);
}

/**
 * File - Save a Copy writes the document as it is now to another file, so the
 * copy should contain the data entered since the last save.
 */
void FirebirdTest::testSaveACopyWithUnsavedData() { checkStoredCopy(false, StoredCopy::SaveACopy); }

void FirebirdTest::testSaveACopyKeepsOriginal() { checkCopyKeepsOriginal(StoredCopy::SaveACopy); }

/**
 * Autorecovery only saves documents which report changes. Entering data into
 * an embedded Firebird database does not mark the document as modified (no
 * Save prompt for data, which is written on close), but autorecovery must
 * still save it.
 */
void FirebirdTest::testUnsavedDataNeedsRecovery()
{
    createTempCopy(u"firebird_empty.odb");
    uno::Reference<XOfficeDatabaseDocument> xDocument = getDocumentForUrl(maTempFile.GetURL());
    uno::Reference<XConnection> xConnection = getConnectionForDocument(xDocument);
    lcl_createRecoveredTable(xConnection, 1);

    uno::Reference<util::XModifiable> xModifiable(xDocument, UNO_QUERY_THROW);
    CPPUNIT_ASSERT_MESSAGE("document marked as modified by data changes",
                           !xModifiable->isModified());
    uno::Reference<document::XDocumentRecovery> xRecovery(xDocument, UNO_QUERY_THROW);
    CPPUNIT_ASSERT_MESSAGE("autorecovery would skip the unsaved data",
                           xRecovery->wasModifiedSinceLastSave());
}

/**
 * A recovery save leaves the document file as it is (see
 * testRecoveryFileKeepsOriginal). The data, including what was entered after
 * the recovery save, must still be written when the document is closed.
 */
void FirebirdTest::testDataAfterRecoveryFileSavedOnClose()
{
    createTempCopy(u"firebird_empty.odb");
    uno::Reference<XOfficeDatabaseDocument> xDocument = getDocumentForUrl(maTempFile.GetURL());
    uno::Reference<XConnection> xConnection = getConnectionForDocument(xDocument);
    lcl_createRecoveredTable(xConnection, 1);

    utl::TempFileNamed aRecoveryFile;
    aRecoveryFile.EnableKillingFile();
    storeCopy(xDocument, aRecoveryFile.GetURL(), StoredCopy::RecoveryFile);

    uno::Reference<XStatement> xStmt = xConnection->createStatement();
    xStmt->execute(u"INSERT INTO \"RECOVERED\" VALUES(2)"_ustr);
    xConnection->commit();

    // Close without saving, as the user does (tdf#117118 writes the data on close)
    xStmt.clear();
    xConnection.clear();
    xDocument.clear();
    uno::Reference<util::XCloseable> xCloseable(mxComponent, UNO_QUERY_THROW);
    xCloseable->close(false);
    mxComponent.clear();

    uno::Reference<XOfficeDatabaseDocument> xReopened = getDocumentForUrl(maTempFile.GetURL());
    CPPUNIT_ASSERT_EQUAL_MESSAGE("rows found in the document file after close", sal_Int32(2),
                                 lcl_countRecoveredRows(getConnectionForDocument(xReopened)));
}

namespace
{
// Answers the parameter dialog's request with the value given for each parameter name, and
// records the names it was asked for, separated by commas
class ParameterHandler : public cppu::WeakImplHelper<task::XInteractionHandler>
{
    std::map<OUString, util::Date> maValues;

public:
    OUStringBuffer maAsked;

    explicit ParameterHandler(std::map<OUString, util::Date> aValues)
        : maValues(std::move(aValues))
    {
    }

    void SAL_CALL handle(const uno::Reference<task::XInteractionRequest>& xRequest) override
    {
        ParametersRequest aRequest;
        if (!(xRequest->getRequest() >>= aRequest))
            return;
        const sal_Int32 nCount = aRequest.Parameters->getCount();
        Sequence<beans::PropertyValue> aValues(nCount);
        auto pValues = aValues.getArray();
        for (sal_Int32 i = 0; i < nCount; ++i)
        {
            uno::Reference<beans::XPropertySet> xParameter(aRequest.Parameters->getByIndex(i),
                                                           UNO_QUERY_THROW);
            pValues[i].Name = xParameter->getPropertyValue(u"Name"_ustr).get<OUString>();
            maAsked.append((maAsked.isEmpty() ? u""_ustr : u","_ustr) + pValues[i].Name);
            if (auto it = maValues.find(pValues[i].Name); it != maValues.end())
                pValues[i].Value <<= it->second;
        }
        for (const auto& xContinuation : xRequest->getContinuations())
        {
            uno::Reference<XInteractionSupplyParameters> xSupply(xContinuation, UNO_QUERY);
            if (xSupply.is())
            {
                xSupply->setParameters(aValues);
                xSupply->select();
                break;
            }
        }
    }
};

// Returns the names of the query's parameters, separated by commas
OUString lcl_getParameterNames(const uno::Reference<XConnection>& xConnection,
                               const OUString& rQuery)
{
    uno::Reference<XParametersSupplier> xSupplier(lcl_createComposer(xConnection, rQuery),
                                                  UNO_QUERY_THROW);
    uno::Reference<container::XIndexAccess> xParameters = xSupplier->getParameters();
    OUStringBuffer aNames;
    for (sal_Int32 i = 0; i < xParameters->getCount(); ++i)
    {
        if (i > 0)
            aNames.append(",");
        aNames.append(
            uno::Reference<beans::XPropertySet>(xParameters->getByIndex(i), UNO_QUERY_THROW)
                ->getPropertyValue(u"Name"_ustr)
                .get<OUString>());
    }
    return aNames.makeStringAndClear();
}

// Runs the query in a row set, as Base does when a query is opened, and returns the IDs of the
// rows, separated by commas
OUString lcl_executeWithParameters(const uno::Reference<XConnection>& xConnection,
                                   const OUString& rQuery, ParameterHandler& rHandler)
{
    uno::Reference<beans::XPropertySet> xRowSet(
        comphelper::getProcessServiceFactory()->createInstance(u"com.sun.star.sdb.RowSet"_ustr),
        UNO_QUERY_THROW);
    xRowSet->setPropertyValue(u"ActiveConnection"_ustr, Any(xConnection));
    xRowSet->setPropertyValue(u"CommandType"_ustr, Any(CommandType::COMMAND));
    xRowSet->setPropertyValue(u"Command"_ustr, Any(rQuery));
    uno::Reference<XCompletedExecution>(xRowSet, UNO_QUERY_THROW)->executeWithCompletion(&rHandler);

    OUStringBuffer aIDs;
    uno::Reference<XResultSet> xResultSet(xRowSet, UNO_QUERY_THROW);
    uno::Reference<XRow> xRow(xRowSet, UNO_QUERY_THROW);
    while (xResultSet->next())
    {
        if (!aIDs.isEmpty())
            aIDs.append(",");
        aIDs.append(xRow->getInt(1));
    }
    uno::Reference<lang::XComponent>(xRowSet, UNO_QUERY_THROW)->dispose();
    return aIDs.makeStringAndClear();
}
}

/**
 * tdf#174314: each "?" is a parameter of its own. Before the fix, both "?" on the same column
 * were named after the column, the parameter dialog asked for one value, and
 * "BETWEEN ? AND ?" ran as "BETWEEN x AND x".
 */
void FirebirdTest::testTdf174314_UnnamedParametersOnOneColumn()
{
    createTempCopy(u"firebird_empty.odb");
    uno::Reference<XOfficeDatabaseDocument> xDocument = getDocumentForUrl(maTempFile.GetURL());
    // this old test document doesn't replace named parameters, as new documents do
    uno::Reference<beans::XPropertySet> xSettings(
        uno::Reference<beans::XPropertySet>(xDocument->getDataSource(), UNO_QUERY_THROW)
            ->getPropertyValue(u"Settings"_ustr),
        UNO_QUERY_THROW);
    xSettings->setPropertyValue(u"ParameterNameSubstitution"_ustr, Any(true));
    uno::Reference<XConnection> xConnection = getConnectionForDocument(xDocument);

    uno::Reference<XStatement> xStmt = xConnection->createStatement();
    xStmt->execute(u"CREATE TABLE \"T\" (\"ID\" INTEGER NOT NULL PRIMARY KEY, \"D\" DATE)"_ustr);
    for (sal_Int32 i = 1; i <= 5; ++i)
        xStmt->execute("INSERT INTO \"T\" VALUES(" + OUString::number(i) + ", '2026-01-0"
                       + OUString::number(i) + "')");
    xConnection->commit();
    uno::Reference<util::XRefreshable>(
        uno::Reference<sdbcx::XTablesSupplier>(xConnection, UNO_QUERY_THROW)->getTables(),
        UNO_QUERY_THROW)
        ->refresh();

    const OUString aQueries[] = {
        u"SELECT \"ID\" FROM \"T\" WHERE \"D\" BETWEEN ? AND ? ORDER BY \"ID\""_ustr,
        u"SELECT \"ID\" FROM \"T\" WHERE \"D\" >= ? AND \"D\" <= ? ORDER BY \"ID\""_ustr,
    };
    for (auto const& rQuery : aQueries)
    {
        CPPUNIT_ASSERT_EQUAL(u"D,D2"_ustr, lcl_getParameterNames(xConnection, rQuery));

        rtl::Reference<ParameterHandler> xHandler(new ParameterHandler(
            { { u"D"_ustr, util::Date(2, 1, 2026) }, { u"D2"_ustr, util::Date(4, 1, 2026) } }));
        const OUString sIDs = lcl_executeWithParameters(xConnection, rQuery, *xHandler);
        CPPUNIT_ASSERT_EQUAL(u"D,D2"_ustr, xHandler->maAsked.toString());
        CPPUNIT_ASSERT_EQUAL(u"2,3,4"_ustr, sIDs);
    }

    // a named parameter later in the statement keeps its name for itself
    CPPUNIT_ASSERT_EQUAL(
        u"D,D3,D2"_ustr,
        lcl_getParameterNames(
            xConnection,
            u"SELECT \"ID\" FROM \"T\" WHERE \"D\" >= ? AND \"D\" <= ? AND \"ID\" <> :D2"_ustr));

    // a named parameter used twice is still one parameter, asked once
    const OUString sNamed
        = u"SELECT \"ID\" FROM \"T\" WHERE \"D\" >= :X AND \"D\" <= :X ORDER BY \"ID\""_ustr;
    CPPUNIT_ASSERT_EQUAL(u"X,X"_ustr, lcl_getParameterNames(xConnection, sNamed));
    rtl::Reference<ParameterHandler> xHandler(
        new ParameterHandler({ { u"X"_ustr, util::Date(2, 1, 2026) } }));
    const OUString sIDs = lcl_executeWithParameters(xConnection, sNamed, *xHandler);
    CPPUNIT_ASSERT_EQUAL(u"X"_ustr, xHandler->maAsked.toString());
    CPPUNIT_ASSERT_EQUAL(u"2"_ustr, sIDs);
}

namespace
{
// Insert a row with the given name through a row set on rQuery, and return the "ID" the row set
// has for the new row
sal_Int32 lcl_insertAndGetID(const uno::Reference<XConnection>& xConnection, const OUString& rQuery,
                             const OUString& rName)
{
    uno::Reference<XRowSet> xRowSet(
        comphelper::getProcessServiceFactory()->createInstance(u"com.sun.star.sdb.RowSet"_ustr),
        UNO_QUERY_THROW);
    uno::Reference<beans::XPropertySet> xRowSetProps(xRowSet, UNO_QUERY_THROW);
    xRowSetProps->setPropertyValue(u"ActiveConnection"_ustr, Any(xConnection));
    xRowSetProps->setPropertyValue(u"CommandType"_ustr, Any(CommandType::COMMAND));
    xRowSetProps->setPropertyValue(u"Command"_ustr, Any(rQuery));
    xRowSet->execute();

    uno::Reference<XResultSetUpdate> xUpdate(xRowSet, UNO_QUERY_THROW);
    xUpdate->moveToInsertRow();
    uno::Reference<XRowUpdate>(xRowSet, UNO_QUERY_THROW)->updateString(2, rName);
    xUpdate->insertRow();
    const sal_Int32 nID = uno::Reference<XRow>(xRowSet, UNO_QUERY_THROW)->getInt(1);
    uno::Reference<lang::XComponent>(xRowSet, UNO_QUERY_THROW)->dispose();
    return nID;
}
}

/**
 * tdf#156464: after inserting a row through a query that gives its table an alias, the
 * auto-increment key of the new row was 0, as the new value was looked up in a table named
 * like the alias.
 */
void FirebirdTest::testTdf156464_AutoValueWithTableAlias()
{
    createTempCopy(u"firebird_empty.odb");
    uno::Reference<XOfficeDatabaseDocument> xDocument = getDocumentForUrl(maTempFile.GetURL());
    uno::Reference<XConnection> xConnection = getConnectionForDocument(xDocument);

    uno::Reference<XStatement> xStmt = xConnection->createStatement();
    xStmt->execute(u"CREATE TABLE \"T\" (\"ID\" INTEGER GENERATED BY DEFAULT AS IDENTITY"
                   " PRIMARY KEY, \"NAME\" VARCHAR(20))"_ustr);
    xStmt->execute(u"INSERT INTO \"T\" (\"NAME\") VALUES('Angela')"_ustr);
    xConnection->commit();
    uno::Reference<util::XRefreshable>(
        uno::Reference<sdbcx::XTablesSupplier>(xConnection, UNO_QUERY_THROW)->getTables(),
        UNO_QUERY_THROW)
        ->refresh();

    CPPUNIT_ASSERT_EQUAL(
        sal_Int32(2), lcl_insertAndGetID(xConnection, u"SELECT * FROM \"T\""_ustr, u"Bert"_ustr));
    // Without the fix in place, this was 0
    CPPUNIT_ASSERT_EQUAL(
        sal_Int32(3),
        lcl_insertAndGetID(xConnection, u"SELECT * FROM \"T\" AS \"A\""_ustr, u"Clara"_ustr));
    CPPUNIT_ASSERT_EQUAL(sal_Int32(3), lcl_countRows(xConnection, u"SELECT * FROM \"T\""_ustr));
}

/**
 * tdf#168012: Firebird field positions may contain gaps after
 * dropping columns. getColumns() must return columns in their
 * actual order with continuous ORDINAL_POSITION values.
 */
void FirebirdTest::testTdf168012_GetColumns()
{
    createTempCopy(u"firebird_empty.odb");

    uno::Reference<XOfficeDatabaseDocument> xDocument = getDocumentForUrl(maTempFile.GetURL());

    uno::Reference<XConnection> xConnection = getConnectionForDocument(xDocument);
    uno::Reference<XStatement> xStatement = xConnection->createStatement();
    xStatement->execute(
        u"CREATE TABLE \"TDF168012\" ("
        "\"ID\" INTEGER, "
        "\"FIELD_A\" INTEGER, "
        "\"FIELD_B\" INTEGER, "
        "\"FIELD_C\" INTEGER)"_ustr);

    // Move FIELD_C before FIELD_A and FIELD_B
    xStatement->execute(u"ALTER TABLE \"TDF168012\" ALTER \"FIELD_C\" POSITION 1"_ustr);

    // Leave a gap in RDB$FIELD_POSITION by dropping ID
    xStatement->execute(u"ALTER TABLE \"TDF168012\" DROP \"ID\""_ustr);

    uno::Reference<XDatabaseMetaData> xMetaData = xConnection->getMetaData();

    // Check all columns.
    uno::Reference<XResultSet> xColumns = xMetaData->getColumns(
            Any(), OUString(), u"TDF168012"_ustr, u"%"_ustr);

    uno::Reference<XRow> xRow(xColumns, UNO_QUERY_THROW);

    const OUString aExpectedNames[] = {
        u"FIELD_C"_ustr,
        u"FIELD_A"_ustr,
        u"FIELD_B"_ustr
    };

    for (sal_Int32 i = 0; i < 3; ++i)
    {
        CPPUNIT_ASSERT(xColumns->next());

        CPPUNIT_ASSERT_EQUAL(aExpectedNames[i], xRow->getString(4));

        CPPUNIT_ASSERT_EQUAL(i + 1, xRow->getInt(17));
    }

    CPPUNIT_ASSERT(!xColumns->next());

    // A filtered getColumns() must preserve the original ordinal.
    uno::Reference<XResultSet> xFilteredColumns =
        xMetaData->getColumns(Any(), OUString(), u"TDF168012"_ustr, u"FIELD_B"_ustr);

    uno::Reference<XRow> xFilteredRow(xFilteredColumns, UNO_QUERY_THROW);

    CPPUNIT_ASSERT(xFilteredColumns->next());

    CPPUNIT_ASSERT_EQUAL(u"FIELD_B"_ustr, xFilteredRow->getString(4));

    CPPUNIT_ASSERT_EQUAL(sal_Int32(3), xFilteredRow->getInt(17));

    CPPUNIT_ASSERT(!xFilteredColumns->next());
}

void FirebirdTest::testTdf163996_ParameterIsNull()
{
    createTempCopy(u"firebird_empty.odb");
    uno::Reference< XOfficeDatabaseDocument > xDocument =
        getDocumentForUrl(maTempFile.GetURL());

    uno::Reference< XConnection > xConnection =
        getConnectionForDocument(xDocument);

    uno::Reference< XStatement > xStatement =
        xConnection->createStatement();

    xStatement->execute(
        u"CREATE TABLE \"TDF163996\" ("
        "\"INTEGER_VALUE\" INTEGER, "
        "\"DATE_VALUE\" DATE, "
        "\"STRING_VALUE\" VARCHAR(20))"_ustr);

    xStatement->execute(
        u"INSERT INTO \"TDF163996\" VALUES "
        "(1, DATE '2024-01-01', 'test')"_ustr);

    xConnection->commit();

    // INTEGER parameter
    {
        uno::Reference< XPreparedStatement > xPrepared =
            xConnection->prepareStatement(
                u"SELECT * FROM \"TDF163996\" "
                "WHERE \"INTEGER_VALUE\" <= ? OR ? IS NULL"_ustr);

        uno::Reference< XParameters > xParameters(
            xPrepared, uno::UNO_QUERY_THROW);

        xParameters->setInt(1, 10);
        xParameters->setInt(2, 10);

        uno::Reference< XResultSet > xResultSet =
            xPrepared->executeQuery();

        CPPUNIT_ASSERT(xResultSet.is());
        CPPUNIT_ASSERT(xResultSet->next());
    }

    // DATE parameter
    {
        uno::Reference< XPreparedStatement > xPrepared =
            xConnection->prepareStatement(
                u"SELECT * FROM \"TDF163996\" "
                "WHERE \"DATE_VALUE\" <= ? OR ? IS NULL"_ustr);

        uno::Reference< XParameters > xParameters(
            xPrepared, uno::UNO_QUERY_THROW);

        const util::Date aDate(1, 1, 2024);

        xParameters->setDate(1, aDate);
        xParameters->setDate(2, aDate);

        uno::Reference< XResultSet > xResultSet =
            xPrepared->executeQuery();

        CPPUNIT_ASSERT(xResultSet.is());
        CPPUNIT_ASSERT(xResultSet->next());
    }

    // VARCHAR parameter (control case)
    {
        uno::Reference< XPreparedStatement > xPrepared =
            xConnection->prepareStatement(
                u"SELECT * FROM \"TDF163996\" "
                "WHERE \"STRING_VALUE\" <= ? OR ? IS NULL"_ustr);

        uno::Reference< XParameters > xParameters(
            xPrepared, uno::UNO_QUERY_THROW);

        xParameters->setString(1, u"zzz"_ustr);
        xParameters->setString(2, u"zzz"_ustr);

        uno::Reference< XResultSet > xResultSet =
            xPrepared->executeQuery();

        CPPUNIT_ASSERT(xResultSet.is());
        CPPUNIT_ASSERT(xResultSet->next());
    }
}

/**
 * Regression test for tdf#105220: Firebird INSERT ... RETURNING statements
 * must expose the returned row through the SDBC result set.
 */
void FirebirdTest::testTdf105220_InsertReturning()
{
    createTempCopy(u"firebird_empty.odb");
    uno::Reference<XOfficeDatabaseDocument> xDocument =
        getDocumentForUrl(maTempFile.GetURL());
    uno::Reference<XConnection> xConnection = getConnectionForDocument(xDocument);
    CPPUNIT_ASSERT(xConnection.is());

    uno::Reference<XStatement> xStatement = xConnection->createStatement();
    CPPUNIT_ASSERT(xStatement.is());

    xStatement->execute(
        u"CREATE TABLE \"TDF105220\" ("
        " \"ID\" INTEGER NOT NULL PRIMARY KEY,"
        " \"Name\" VARCHAR(50),"
        " \"Town\" VARCHAR(50))"_ustr);

    uno::Reference<XResultSet> xResultSet = xStatement->executeQuery(
        u"INSERT INTO \"TDF105220\" (\"ID\", \"Name\", \"Town\") "
        "VALUES (12, 'Mike', 'Alexandria') "
        "RETURNING \"ID\", \"Name\", \"Town\""_ustr);
    CPPUNIT_ASSERT(xResultSet.is());

    uno::Reference<XRow> xRow(xResultSet, UNO_QUERY_THROW);

    CPPUNIT_ASSERT_MESSAGE("INSERT RETURNING should return a row", xResultSet->next());
    CPPUNIT_ASSERT_EQUAL(sal_Int32(12), xRow->getInt(1));
    CPPUNIT_ASSERT_EQUAL(u"Mike"_ustr, xRow->getString(2));
    CPPUNIT_ASSERT_EQUAL(u"Alexandria"_ustr, xRow->getString(3));

    CPPUNIT_ASSERT_MESSAGE("INSERT RETURNING should return exactly one row",
                           !xResultSet->next());

    xConnection->commit();
}

void FirebirdTest::testTdf164324_SubformLinkByAlias()
{
    createTempCopy(u"firebird_empty.odb");
    uno::Reference<XOfficeDatabaseDocument> xDocument = getDocumentForUrl(maTempFile.GetURL());
    // as in a database created by the wizard, else the subform can't be loaded (tdf#174900)
    uno::Reference<beans::XPropertySet> xSettings(
        uno::Reference<beans::XPropertySet>(xDocument->getDataSource(), UNO_QUERY_THROW)
            ->getPropertyValue(u"Settings"_ustr),
        UNO_QUERY_THROW);
    xSettings->setPropertyValue(u"ParameterNameSubstitution"_ustr, Any(true));
    uno::Reference<XConnection> xConnection = getConnectionForDocument(xDocument);

    // the tables and the query of the bug document
    uno::Reference<XStatement> xStmt = xConnection->createStatement();
    xStmt->execute(u"CREATE TABLE \"tbl_Town\" (\"ID\" INTEGER GENERATED BY DEFAULT AS IDENTITY"
                   " PRIMARY KEY, \"Town\" VARCHAR(100))"_ustr);
    xStmt->execute(u"CREATE TABLE \"tbl_Person\" (\"ID\" INTEGER GENERATED BY DEFAULT AS IDENTITY"
                   " PRIMARY KEY, \"TownID\" INTEGER NOT NULL, \"Name\" VARCHAR(100))"_ustr);
    xStmt->execute(u"INSERT INTO \"tbl_Town\" (\"Town\") VALUES ('Berlin')"_ustr);
    xStmt->execute(u"INSERT INTO \"tbl_Town\" (\"Town\") VALUES ('Hamburg')"_ustr);
    xStmt->execute(u"INSERT INTO \"tbl_Town\" (\"Town\") VALUES ('Prag')"_ustr);
    xConnection->commit();
    uno::Reference<util::XRefreshable>(
        uno::Reference<sdbcx::XTablesSupplier>(xConnection, UNO_QUERY_THROW)->getTables(),
        UNO_QUERY_THROW)
        ->refresh();
    createQuery(u"SELECT \"ID\", \"Name\", \"TownID\" \"TID\" FROM \"tbl_Person\""_ustr, true,
                u"qry_Person_Alias"_ustr, xDocument->getDataSource());

    // a form on the towns, with a subform on the query, linked by the alias
    uno::Reference<beans::XPropertySet> xMainForm(
        m_xSFactory->createInstance(u"com.sun.star.form.component.DataForm"_ustr),
        UNO_QUERY_THROW);
    xMainForm->setPropertyValue(u"ActiveConnection"_ustr, Any(xConnection));
    xMainForm->setPropertyValue(u"CommandType"_ustr, Any(CommandType::TABLE));
    xMainForm->setPropertyValue(u"Command"_ustr, Any(u"tbl_Town"_ustr));

    uno::Reference<beans::XPropertySet> xSubForm(
        m_xSFactory->createInstance(u"com.sun.star.form.component.DataForm"_ustr),
        UNO_QUERY_THROW);
    xSubForm->setPropertyValue(u"CommandType"_ustr, Any(CommandType::QUERY));
    xSubForm->setPropertyValue(u"Command"_ustr, Any(u"qry_Person_Alias"_ustr));
    xSubForm->setPropertyValue(u"MasterFields"_ustr, Any(uno::Sequence<OUString>{ u"ID"_ustr }));
    xSubForm->setPropertyValue(u"DetailFields"_ustr, Any(uno::Sequence<OUString>{ u"TID"_ustr }));
    uno::Reference<container::XNameContainer>(xMainForm, UNO_QUERY_THROW)
        ->insertByName(u"SubForm"_ustr, Any(xSubForm));

    uno::Reference<form::XLoadable>(xMainForm, UNO_QUERY_THROW)->load();
    CPPUNIT_ASSERT(uno::Reference<form::XLoadable>(xSubForm, UNO_QUERY_THROW)->isLoaded());
    // go to Hamburg
    CPPUNIT_ASSERT(uno::Reference<XResultSet>(xMainForm, UNO_QUERY_THROW)->next());

    // a new person in the subform gets the town's ID in the aliased link column
    uno::Reference<XResultSetUpdate> xSubUpdate(xSubForm, UNO_QUERY_THROW);
    xSubUpdate->moveToInsertRow();
    uno::Reference<beans::XPropertySet> xTID(
        uno::Reference<sdbcx::XColumnsSupplier>(xSubForm, UNO_QUERY_THROW)
            ->getColumns()
            ->getByName(u"TID"_ustr),
        UNO_QUERY_THROW);
    sal_Int32 nTID = 0;
    xTID->getPropertyValue(u"Value"_ustr) >>= nTID;
    // Without the fix in place, this was 0: the column was looked up as TownID
    CPPUNIT_ASSERT_EQUAL(sal_Int32(2), nTID);

    // and only the name has to be typed for the person to be saved, although TownID is NOT NULL
    uno::Reference<sdbc::XRowUpdate>(xSubForm, UNO_QUERY_THROW)->updateString(2, u"Anna"_ustr);
    xSubUpdate->insertRow();
    CPPUNIT_ASSERT_EQUAL(sal_Int32(1),
                         lcl_countRows(xConnection, u"SELECT * FROM \"tbl_Person\" WHERE \"TownID\""
                                                    " = 2 AND \"Name\" = 'Anna'"_ustr));

    uno::Reference<lang::XComponent>(xMainForm, UNO_QUERY_THROW)->dispose();
}

CPPUNIT_TEST_SUITE_REGISTRATION(FirebirdTest);

CPPUNIT_PLUGIN_IMPLEMENT();

/* vim:set shiftwidth=4 softtabstop=4 expandtab: */
