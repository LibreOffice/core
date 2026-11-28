/* -*- Mode: C++; tab-width: 4; indent-tabs-mode: nil; c-basic-offset: 4; fill-column: 100 -*- */
/*
 * This file is part of the LibreOffice project.
 *
 * This Source Code Form is subject to the terms of the Mozilla Public
 * License, v. 2.0. If a copy of the MPL was not distributed with this
 * file, You can obtain one at http://mozilla.org/MPL/2.0/.
 */

#include <test/unoapi_test.hxx>

#include <com/sun/star/beans/PropertyValue.hpp>
#include <com/sun/star/beans/XPropertySet.hpp>
#include <com/sun/star/container/XNameContainer.hpp>
#include <com/sun/star/document/MacroExecMode.hpp>
#include <com/sun/star/document/XEmbeddedScripts.hpp>
#include <com/sun/star/frame/XLoadable.hpp>
#include <com/sun/star/frame/XModel.hpp>
#include <com/sun/star/frame/XStorable.hpp>
#include <com/sun/star/sdb/DatabaseContext.hpp>
#include <com/sun/star/sdb/XDocumentDataSource.hpp>
#include <com/sun/star/sdb/XOfficeDatabaseDocument.hpp>
#include <com/sun/star/sdbc/DriverManager.hpp>
#include <com/sun/star/sdbc/SQLException.hpp>
#include <com/sun/star/sdbc/XDataSource.hpp>
#include <com/sun/star/sdbc/XDriver.hpp>
#include <com/sun/star/script/XLibraryContainer.hpp>
#include <com/sun/star/uno/XNamingService.hpp>
#include <com/sun/star/util/XCloseable.hpp>
#include <comphelper/namedvaluecollection.hxx>
#include <comphelper/processfactory.hxx>
#include <comphelper/propertyvalue.hxx>
#include <comphelper/scopeguard.hxx>
#include <cppuhelper/implbase.hxx>
#include <rtl/ref.hxx>
#include <unotools/securityoptions.hxx>
#include <unotools/tempfile.hxx>

using namespace ::com::sun::star;

namespace
{
class DBXMLImportTest : public UnoApiTest
{
public:
    DBXMLImportTest()
        : UnoApiTest(u"dbaccess/qa/unit/data"_ustr)
    {
    }
};

CPPUNIT_TEST_FIXTURE(DBXMLImportTest, testDocumentJavaClassPathKept)
{
    // The database names a Java class path both as a db:java-classpath attribute and as a data
    // source setting. The data source, opened by URL as a database range does, keeps it.
    uno::Reference<sdb::XDatabaseContext> xContext
        = sdb::DatabaseContext::create(comphelper::getProcessComponentContext());
    uno::Reference<beans::XPropertySet> xDataSource(
        xContext->getByName(createFileURL(u"document_java_classpath.odb")), uno::UNO_QUERY_THROW);
    uno::Sequence<beans::PropertyValue> aInfo;
    xDataSource->getPropertyValue(u"Info"_ustr) >>= aInfo;
    comphelper::NamedValueCollection aSettings(aInfo);
    CPPUNIT_ASSERT_EQUAL(u"file:///opt/driver.jar"_ustr,
                         aSettings.getOrDefault(u"JavaDriverClassPath"_ustr, OUString()));
}

// A driver for tdf174296
class SettingsRecordingDriver : public cppu::WeakImplHelper<sdbc::XDriver>
{
public:
    comphelper::NamedValueCollection maInfo;

    uno::Reference<sdbc::XConnection>
        SAL_CALL connect(const OUString&, const uno::Sequence<beans::PropertyValue>& rInfo) override
    {
        maInfo = comphelper::NamedValueCollection(rInfo);
        throw sdbc::SQLException(u"no database behind this driver"_ustr, {}, {}, 0, {});
    }
    sal_Bool SAL_CALL acceptsURL(const OUString& rURL) override
    {
        return rURL.startsWith("sdbc:tdf174296:");
    }
    uno::Sequence<sdbc::DriverPropertyInfo> SAL_CALL
    getPropertyInfo(const OUString&, const uno::Sequence<beans::PropertyValue>&) override
    {
        return { sdbc::DriverPropertyInfo(u"JavaDriverClassPath"_ustr, {}, false, {}, {}) };
    }
    sal_Int32 SAL_CALL getMajorVersion() override { return 1; }
    sal_Int32 SAL_CALL getMinorVersion() override { return 0; }
};

void closeDocument(const uno::Reference<beans::XPropertySet>& xDataSource)
{
    uno::Reference<sdb::XDocumentDataSource> xDocumentDataSource(xDataSource, uno::UNO_QUERY_THROW);
    uno::Reference<util::XCloseable> xCloseable(xDocumentDataSource->getDatabaseDocument(),
                                                uno::UNO_QUERY_THROW);
    xCloseable->close(true);
}

// Creates a database document for the sdbc:tdf174296: driver, which names a Java class path, and
// optionally has a Basic macro
uno::Reference<sdb::XOfficeDatabaseDocument> createDocument(bool bWithMacro)
{
    const uno::Reference<uno::XComponentContext>& xComponentContext
        = comphelper::getProcessComponentContext();
    uno::Reference<frame::XLoadable> xLoadable(
        xComponentContext->getServiceManager()->createInstanceWithContext(
            u"com.sun.star.sdb.OfficeDatabaseDocument"_ustr, xComponentContext),
        uno::UNO_QUERY_THROW);
    xLoadable->initNew();
    uno::Reference<sdb::XOfficeDatabaseDocument> xDocument(xLoadable, uno::UNO_QUERY_THROW);
    uno::Reference<beans::XPropertySet> xDataSource(xDocument->getDataSource(),
                                                    uno::UNO_QUERY_THROW);
    xDataSource->setPropertyValue(u"URL"_ustr, uno::Any(u"sdbc:tdf174296:test"_ustr));
    xDataSource->setPropertyValue(
        u"Info"_ustr, uno::Any(uno::Sequence<beans::PropertyValue>{ comphelper::makePropertyValue(
                          u"JavaDriverClassPath"_ustr, u"file:///opt/driver.jar"_ustr) }));
    if (bWithMacro)
    {
        uno::Reference<document::XEmbeddedScripts> xScripts(xDocument, uno::UNO_QUERY_THROW);
        uno::Reference<script::XLibraryContainer> xLibraries(xScripts->getBasicLibraries(),
                                                             uno::UNO_QUERY_THROW);
        uno::Reference<container::XNameContainer> xLibrary
            = xLibraries->hasByName(u"Standard"_ustr)
                  ? uno::Reference<container::XNameContainer>(
                        xLibraries->getByName(u"Standard"_ustr), uno::UNO_QUERY_THROW)
                  : xLibraries->createLibrary(u"Standard"_ustr);
        xLibrary->insertByName(u"Module1"_ustr, uno::Any(u"Sub Main\nEnd Sub\n"_ustr));
    }
    return xDocument;
}

void storeDocument(const OUString& rURL, bool bWithMacro)
{
    uno::Reference<sdb::XOfficeDatabaseDocument> xDocument = createDocument(bWithMacro);
    uno::Reference<frame::XStorable>(xDocument, uno::UNO_QUERY_THROW)->storeAsURL(rURL, {});
    uno::Reference<util::XCloseable>(xDocument, uno::UNO_QUERY_THROW)->close(true);
}

CPPUNIT_TEST_FIXTURE(DBXMLImportTest, testDocumentJavaClassPathTrustedLocation)
{
    // The Java class path of the document reaches the driver only when the document is in a
    // trusted location. A document that was never stored has no location to trust.
    const uno::Reference<uno::XComponentContext>& xComponentContext
        = comphelper::getProcessComponentContext();
    rtl::Reference<SettingsRecordingDriver> pDriver(new SettingsRecordingDriver);
    uno::Reference<uno::XNamingService> xDriverRegistry(
        sdbc::DriverManager::create(xComponentContext), uno::UNO_QUERY_THROW);
    xDriverRegistry->registerObject(u"tdf174296"_ustr, cppu::getXWeak(pDriver.get()));
    comphelper::ScopeGuard aRevokeDriver(
        [&xDriverRegistry] { xDriverRegistry->revokeObject(u"tdf174296"_ustr); });

    utl::TempFileNamed aDir(nullptr, true);
    aDir.EnableKillingFile();
    const OUString aURL = aDir.GetURL() + "/classpath.odb";
    uno::Reference<sdb::XDatabaseContext> xContext
        = sdb::DatabaseContext::create(xComponentContext);
    storeDocument(aURL, false);

    auto connect = [&]() {
        uno::Reference<beans::XPropertySet> xDataSource(xContext->getByName(aURL),
                                                        uno::UNO_QUERY_THROW);
        comphelper::ScopeGuard aClose([&xDataSource] { closeDocument(xDataSource); });
        pDriver->maInfo = comphelper::NamedValueCollection();
        uno::Reference<sdbc::XDataSource> xSdbcDataSource(xDataSource, uno::UNO_QUERY_THROW);
        CPPUNIT_ASSERT_THROW(xSdbcDataSource->getConnection(OUString(), OUString()),
                             sdbc::SQLException);
        CPPUNIT_ASSERT(pDriver->maInfo.has(u"DocumentInTrustedLocation"_ustr));
        return pDriver->maInfo.getOrDefault(u"JavaDriverClassPath"_ustr, OUString());
    };

    CPPUNIT_ASSERT_EQUAL(OUString(), connect());

    const std::vector<OUString> aSecureURLs = SvtSecurityOptions::GetSecureURLs();
    comphelper::ScopeGuard aRestoreSecureURLs(
        [&aSecureURLs] { SvtSecurityOptions::SetSecureURLs(std::vector(aSecureURLs)); });
    SvtSecurityOptions::SetSecureURLs({ aDir.GetURL() });
    CPPUNIT_ASSERT_EQUAL(u"file:///opt/driver.jar"_ustr, connect());

    uno::Reference<sdb::XOfficeDatabaseDocument> xNewDocument = createDocument(false);
    comphelper::ScopeGuard aCloseNew([&xNewDocument] {
        uno::Reference<util::XCloseable>(xNewDocument, uno::UNO_QUERY_THROW)->close(true);
    });
    pDriver->maInfo = comphelper::NamedValueCollection();
    CPPUNIT_ASSERT_THROW(xNewDocument->getDataSource()->getConnection(OUString(), OUString()),
                         sdbc::SQLException);
    CPPUNIT_ASSERT(pDriver->maInfo.has(u"DocumentInTrustedLocation"_ustr));
    CPPUNIT_ASSERT_EQUAL(OUString(),
                         pDriver->maInfo.getOrDefault(u"JavaDriverClassPath"_ustr, OUString()));
}

CPPUNIT_TEST_FIXTURE(DBXMLImportTest, testDocumentJavaClassPathMacrosAllowed)
{
    const uno::Reference<uno::XComponentContext>& xComponentContext
        = comphelper::getProcessComponentContext();
    rtl::Reference<SettingsRecordingDriver> pDriver(new SettingsRecordingDriver);
    uno::Reference<uno::XNamingService> xDriverRegistry(
        sdbc::DriverManager::create(xComponentContext), uno::UNO_QUERY_THROW);
    xDriverRegistry->registerObject(u"tdf174296"_ustr, cppu::getXWeak(pDriver.get()));
    comphelper::ScopeGuard aRevokeDriver(
        [&xDriverRegistry] { xDriverRegistry->revokeObject(u"tdf174296"_ustr); });

    utl::TempFileNamed aDir(nullptr, true);
    aDir.EnableKillingFile();
    const OUString aMacroURL = aDir.GetURL() + "/macro.odb";
    const OUString aNoMacroURL = aDir.GetURL() + "/nomacro.odb";
    storeDocument(aMacroURL, true);
    storeDocument(aNoMacroURL, false);

    // Loads the document as the desktop does, with its macros allowed, and connects
    auto connect = [&](const OUString& rURL) {
        uno::Reference<frame::XLoadable> xLoadable(
            xComponentContext->getServiceManager()->createInstanceWithContext(
                u"com.sun.star.sdb.OfficeDatabaseDocument"_ustr, xComponentContext),
            uno::UNO_QUERY_THROW);
        const uno::Sequence<beans::PropertyValue> aArgs{
            comphelper::makePropertyValue(u"URL"_ustr, rURL),
            comphelper::makePropertyValue(u"MacroExecutionMode"_ustr,
                                          document::MacroExecMode::ALWAYS_EXECUTE_NO_WARN)
        };
        xLoadable->load(aArgs);
        uno::Reference<frame::XModel> xModel(xLoadable, uno::UNO_QUERY_THROW);
        xModel->attachResource(rURL, aArgs);
        comphelper::ScopeGuard aClose([&xModel] {
            uno::Reference<util::XCloseable>(xModel, uno::UNO_QUERY_THROW)->close(true);
        });
        uno::Reference<sdb::XOfficeDatabaseDocument> xDocument(xModel, uno::UNO_QUERY_THROW);
        pDriver->maInfo = comphelper::NamedValueCollection();
        CPPUNIT_ASSERT_THROW(xDocument->getDataSource()->getConnection(OUString(), OUString()),
                             sdbc::SQLException);
        CPPUNIT_ASSERT(pDriver->maInfo.has(u"DocumentInTrustedLocation"_ustr));
        return pDriver->maInfo.getOrDefault(u"JavaDriverClassPath"_ustr, OUString());
    };

    const OUString aMacroClassPath = connect(aMacroURL);
    const OUString aNoMacroClassPath = connect(aNoMacroURL);
    CPPUNIT_ASSERT_EQUAL(u"file:///opt/driver.jar"_ustr, aMacroClassPath);
    CPPUNIT_ASSERT_EQUAL(OUString(), aNoMacroClassPath);
}
}

CPPUNIT_PLUGIN_IMPLEMENT();

/* vim:set shiftwidth=4 softtabstop=4 expandtab cinoptions=b1,g0,N-s cinkeys+=0=break: */
