/* -*- Mode: C++; tab-width: 4; indent-tabs-mode: nil; c-basic-offset: 4 -*- */
/*
 * This file is part of the Collabora Office project.
 *
 * This Source Code Form is subject to the terms of the Mozilla Public
 * License, v. 2.0. If a copy of the MPL was not distributed with this
 * file, You can obtain one at http://mozilla.org/MPL/2.0/.
 */

#include <test/unoapi_test.hxx>

#include <cpo/view/XSelectionSupplier.hpp>
#include <com/sun/star/drawing/XDrawPagesSupplier.hpp>
#include <com/sun/star/beans/PropertyAttribute.hpp>
#include <com/sun/star/beans/XPropertyAccess.hpp>
#include <com/sun/star/document/UpdateDocMode.hpp>
#include <com/sun/star/document/XDocumentPropertiesSupplier.hpp>
#include <com/sun/star/document/XEmbeddedObjectSupplier.hpp>
#include <com/sun/star/frame/DispatchResultEvent.hpp>
#include <com/sun/star/frame/DispatchResultState.hpp>
#include <com/sun/star/lang/XMultiServiceFactory.hpp>
#include <com/sun/star/text/XTextContent.hpp>
#include <com/sun/star/text/XTextDocument.hpp>
#include <com/sun/star/ucb/UniversalContentBroker.hpp>
#include <com/sun/star/ucb/XContentProvider.hpp>

#include <comphelper/kit.hxx>
#include <comphelper/processfactory.hxx>
#include <comphelper/propertyvalue.hxx>
#include <sfx2/objsh.hxx>
#include <sfx2/sfxbasemodel.hxx>
#include <osl/file.hxx>
#include <comphelper/sequenceashashmap.hxx>
#include <comphelper/propertysequence.hxx>
#include <comphelper/scopeguard.hxx>
#include <comphelper/sequence.hxx>
#include <i18nlangtag/languagetag.hxx>
#include <svl/cryptosign.hxx>
#include <tools/hostfilter.hxx>
#include <unotest/mockhttpserver.hxx>
#include <sfx2/viewsh.hxx>

using namespace com::sun::star;
using namespace ::cpo;

namespace
{
/// Covers sfx2/source/doc/ fixes.
class Test : public UnoApiTest
{
public:
    Test()
        : UnoApiTest(u"/sfx2/qa/cppunit/data/"_ustr)
    {
    }
};

CPPUNIT_TEST_FIXTURE(Test, testNoGrabBagShape)
{
    // Load a document and select the first shape.
    cpo::uno::Sequence<css::beans::PropertyValue> aArgs{ comphelper::makePropertyValue(
        u"ReadOnly"_ustr, true) };
    loadWithParams(u"private:factory/simpress"_ustr, aArgs);
    uno::Reference<frame::XModel> xModel(mxComponent, uno::UNO_QUERY);
    uno::Reference<drawing::XDrawPagesSupplier> xDrawPagesSupplier(xModel, uno::UNO_QUERY);
    uno::Reference<drawing::XDrawPage> xDrawPage(
        xDrawPagesSupplier->getDrawPages()->getDrawPageByIndex(0));
    uno::Reference<drawing::XShape> aShape = xDrawPage->getShapeByIndex(0);
    uno::Reference<view::XSelectionSupplier> xController(xModel->getCurrentController(),
                                                         uno::UNO_QUERY);
    xController->select(uno::Any(aShape));

    // See if it has a signing certificate associated.
    SfxViewShell* pViewShell
        = SfxViewShell::Get(uno::Reference<frame::XController>(xController, uno::UNO_QUERY));
    CPPUNIT_ASSERT(pViewShell);

    // Without the accompanying fix in place, this test would have failed with:
    // An uncaught exception of type com.sun.star.beans.UnknownPropertyException
    // which was not caught later, resulting in a crash.
    pViewShell->GetSignPDFCertificate();
}

CPPUNIT_TEST_FIXTURE(Test, testTempFilePath)
{
    // Create a test file in a directory that contains the URL-encoded "testÿ" string.
    loadFromURL(u"private:factory/swriter"_ustr);
    auto pBaseModel = dynamic_cast<SfxBaseModel*>(mxComponent.get());
    CPPUNIT_ASSERT(pBaseModel);
    OUString aTargetDir
        = m_directories.getURLFromWorkdir(u"CppunitTest/sfx2_doc.test.user/test%25C3%25Bf");
    osl::Directory::create(aTargetDir);
    OUString aTargetFile = aTargetDir + "/test.odt";
    cpo::uno::Sequence<css::beans::PropertyValue> aArgs{ comphelper::makePropertyValue(
        u"FilterName"_ustr, u"writer8"_ustr) };
    pBaseModel->storeAsURL(aTargetFile, aArgs);

    // Load it and export to PDF.
    loadFromURL(aTargetFile);
    pBaseModel = dynamic_cast<SfxBaseModel*>(mxComponent.get());
    OUString aPdfTarget = aTargetDir + "/test.pdf";
    cpo::uno::Sequence<css::beans::PropertyValue> aPdfArgs{ comphelper::makePropertyValue(
        u"FilterName"_ustr, u"writer_pdf_Export"_ustr) };
    // Without the accompanying fix in place, this test would have failed on Windows with:
    // An uncaught exception of type com.sun.star.io.IOException
    // because we first tried to create a temp file next to test.odt in a directory named
    // "test%25C3%25Bf" instead of a directory named "test%C3%Bf".
    pBaseModel->storeToURL(aPdfTarget, aPdfArgs);
}

CPPUNIT_TEST_FIXTURE(Test, testSetDocumentPropertiesUpdate)
{
    // Given a document with 3 custom props, 2 Zotero ones and one other:
    loadFromURL(u"private:factory/swriter"_ustr);
    auto pBaseModel = dynamic_cast<SfxBaseModel*>(mxComponent.get());
    CPPUNIT_ASSERT(pBaseModel);
    uno::Reference<document::XDocumentProperties> xDP = pBaseModel->getDocumentProperties();
    uno::Reference<beans::XPropertyContainer> xUDP = xDP->getUserDefinedProperties();
    xUDP->addProperty(u"ZOTERO_PREF_1"_ustr, beans::PropertyAttribute::REMOVABLE,
                      cpo::uno::Any(u"foo"_ustr));
    xUDP->addProperty(u"ZOTERO_PREF_2"_ustr, beans::PropertyAttribute::REMOVABLE,
                      cpo::uno::Any(u"bar"_ustr));
    xUDP->addProperty(u"OTHER"_ustr, beans::PropertyAttribute::REMOVABLE,
                      cpo::uno::Any(u"baz"_ustr));

    // When updating the Zotero ones (1 update, 1 removal):
    std::vector<beans::PropertyValue> aArgsVec = comphelper::JsonToPropertyValues(R"json(
{
    "UpdatedProperties": {
        "type": "[]com.sun.star.beans.PropertyValue",
        "value": {
            "NamePrefix": {
                "type": "string",
                "value": "ZOTERO_PREF_"
            },
            "UserDefinedProperties": {
                "type": "[]com.sun.star.beans.PropertyValue",
                "value": {
                    "ZOTERO_PREF_1": {
                        "type": "string",
                        "value": "test"
                    }
                }
            }
        }
    }
}
)json");
    cpo::uno::Sequence<beans::PropertyValue> aArgs = comphelper::containerToSequence(aArgsVec);
    dispatchCommand(mxComponent, u".uno:SetDocumentProperties"_ustr, aArgs);

    // Then make sure that OTHER is still there and that ZOTERO_PREF_1 + ZOTERO_PREF_2 gets updated
    // to the new value of a single ZOTERO_PREF_1:
    uno::Reference<beans::XPropertyAccess> xUDPAccess(xUDP, uno::UNO_QUERY);
    comphelper::SequenceAsHashMap aMap(xUDPAccess->getPropertyValues());
    auto it = aMap.find(u"ZOTERO_PREF_1"_ustr);
    CPPUNIT_ASSERT(it != aMap.end());
    // Without the accompanying fix in place, this test would have failed with:
    // - Expected: test
    // - Actual  : foo
    // i.e. ZOTERO_PREF_1 was not updated.
    CPPUNIT_ASSERT_EQUAL(u"test"_ustr, it->second.get<OUString>());
    CPPUNIT_ASSERT(!aMap.contains(u"ZOTERO_PREF_2"_ustr));
    CPPUNIT_ASSERT(aMap.contains(u"OTHER"_ustr));
}

CPPUNIT_TEST_FIXTURE(Test, testSaveAsSwitchesToEditMode)
{
    // Given a document opened in read-only mode:
    loadWithParams(createFileURL(u"hello.odt"),
                   { comphelper::makePropertyValue(u"ReadOnly"_ustr, true) });
    auto pBaseModel = dynamic_cast<SfxBaseModel*>(mxComponent.get());
    CPPUNIT_ASSERT(pBaseModel);
    SfxObjectShell* pObjectShell = pBaseModel->GetObjectShell();
    CPPUNIT_ASSERT(pObjectShell);
    CPPUNIT_ASSERT(pObjectShell->IsReadOnly());

    // When saving it under a different name:
    cpo::uno::Sequence<beans::PropertyValue> aArgs{
        comphelper::makePropertyValue(u"URL"_ustr, maTempFile.GetURL()),
        comphelper::makePropertyValue(u"FilterName"_ustr, u"writer8"_ustr)
    };
    frame::DispatchResultEvent aResult;
    CPPUNIT_ASSERT(dispatchCommand(mxComponent, u".uno:SaveAs"_ustr, aArgs) >>= aResult);
    CPPUNIT_ASSERT_EQUAL(sal_Int16(frame::DispatchResultState::SUCCESS), aResult.State);

    // Then make sure that the document can be edited:
    // Without the accompanying fix in place, this test would have failed, as the document
    // was left in read-only mode after the successful save.
    CPPUNIT_ASSERT(!pObjectShell->IsReadOnly());
}

CPPUNIT_TEST_FIXTURE(Test, testRemoteDocumentReachesOnlyItsOrigin) {
    // Given a document loaded as a document from a remote server with a known origin:
    loadWithParams(
        createFileURL(u"hello.odt"),
        comphelper::InitPropertySequence(
            { { u"RemoteDocument"_ustr, uno::Any(true) },
              { u"RemoteOrigin"_ustr, uno::Any(u"https://cool.example:9980"_ustr) } }));
    SfxObjectShell const * const shell = SfxObjectShell::GetShellFromComponent(mxComponent);
    CPPUNIT_ASSERT(shell);

    // When working in its scope:
    auto const scope = shell->CreateRemoteDocumentScope();

    // Then only its origin is reached:
    CPPUNIT_ASSERT(scope);
    CPPUNIT_ASSERT(!HostFilter::isUrlForbidden(u"https://cool.example:9980/image.png"_ustr));
    CPPUNIT_ASSERT(HostFilter::isUrlForbidden(u"https://other.example/image.png"_ustr));
    CPPUNIT_ASSERT(HostFilter::isFileUrlForbidden(u"file:///tmp/doc.ods"_ustr));
}

CPPUNIT_TEST_FIXTURE(Test, testLocalDocumentHasNoRemoteScope) {
    // Given a document loaded from a local file:
    loadFromFile(u"hello.odt");
    SfxObjectShell const * const shell = SfxObjectShell::GetShellFromComponent(mxComponent);
    CPPUNIT_ASSERT(shell);

    // Then it has no remote document scope, and its link updates are not refused:
    CPPUNIT_ASSERT(!shell->CreateRemoteDocumentScope());
    CPPUNIT_ASSERT(!shell->LinkUpdatesRefused());
}

CPPUNIT_TEST_FIXTURE(Test, testRemoteDocumentIsNotSigned) {
    // Given a document loaded as a document from a remote server:
    loadWithParams(
        createFileURL(u"hello.odt"),
        comphelper::InitPropertySequence({ { u"RemoteDocument"_ustr, uno::Any(true) } }));
    SfxObjectShell * const shell = SfxObjectShell::GetShellFromComponent(mxComponent);
    CPPUNIT_ASSERT(shell);

    // When starting to sign it:
    bool const prepared = shell->PrepareForSigning(nullptr);

    // Then signing does not start. Without the fix, it did:
    CPPUNIT_ASSERT(!prepared);
}

CPPUNIT_TEST_FIXTURE(Test, testEmbeddedObjectReachesOnlyItsParentsOrigin) {
    // Given a formula embedded in a document from a remote server:
    loadWithParams(
        createFileURL(u"hello.odt"),
        comphelper::InitPropertySequence(
            { { u"RemoteDocument"_ustr, uno::Any(true) },
              { u"RemoteOrigin"_ustr, uno::Any(u"https://cool.example:9980"_ustr) } }));
    uno::Reference<lang::XMultiServiceFactory> const factory(mxComponent, uno::UNO_QUERY_THROW);
    uno::Reference<text::XText> const text
        = uno::Reference<text::XTextDocument>(mxComponent, uno::UNO_QUERY_THROW)->getText();
    uno::Reference<text::XTextContent> const formula(
        factory->createInstance(u"com.sun.star.text.TextEmbeddedObject"_ustr),
        uno::UNO_QUERY_THROW);
    uno::Reference<beans::XPropertySet>(formula, uno::UNO_QUERY_THROW)
        ->setPropertyValue(
            u"CLSID"_ustr, uno::Any(u"078B7ABA-54FC-457F-8551-6147e776a997"_ustr));
    text->insertTextContent(text->getStart(), formula, false);
    SfxObjectShell const * const shell = SfxObjectShell::GetShellFromComponent(
        uno::Reference<document::XEmbeddedObjectSupplier>(formula, uno::UNO_QUERY_THROW)
            ->getEmbeddedObject());
    CPPUNIT_ASSERT(shell);

    // When working in the scope of the formula:
    auto const scope = shell->CreateRemoteDocumentScope();

    // Then its link updates are refused, and only the origin of the document is reached:
    CPPUNIT_ASSERT(shell->LinkUpdatesRefused());
    CPPUNIT_ASSERT(scope);
    CPPUNIT_ASSERT(!HostFilter::isUrlForbidden(u"https://cool.example:9980/image.png"_ustr));
    CPPUNIT_ASSERT(HostFilter::isUrlForbidden(u"https://other.example/image.png"_ustr));
}
CPPUNIT_TEST_FIXTURE(Test, testLocalDocumentReadsItsTemplate) {
    test::MockHttpServer server(2151, [](test::MockHttpServer::Request const &) {
        return test::MockHttpServer::Response{ 404, "Not Found", "text/plain", "" };
    });
    CPPUNIT_ASSERT(server.start());
    // The request goes through the HTTP content provider, which the test's UCB does not have on its
    // own:
    auto const context = comphelper::getProcessComponentContext();
    uno::Reference<ucb::XContentProvider> const provider(
        context->getServiceManager()->createInstanceWithContext(
            u"com.sun.star.ucb.WebDAVContentProvider"_ustr, context),
        uno::UNO_QUERY_THROW);
    ucb::UniversalContentBroker::create(context)->registerContentProvider(
        provider, u"http"_ustr, true);
    comphelper::ScopeGuard const restore([&context, &provider] {
        ucb::UniversalContentBroker::create(context)->deregisterContentProvider(
            provider, u"http"_ustr);
    });
    // Given a document from a local file, which names a template on a server:
    loadFromURL(u"private:factory/swriter"_ustr);
    uno::Reference<document::XDocumentPropertiesSupplier> const properties(
        mxComponent, uno::UNO_QUERY_THROW);
    properties->getDocumentProperties()->setTemplateURL(server.getUrl(u"/template.ott"));
    save(TestFilter::ODT);
    // When loading it, asking for an update from its template (as a reload does):
    loadWithParams(
        maTempFile.GetURL(),
        comphelper::InitPropertySequence(
            { { u"UpdateDocMode"_ustr, uno::Any(document::UpdateDocMode::ACCORDING_TO_CONFIG) } }));
    // Then the template is read:
    CPPUNIT_ASSERT(!server.getRequests().empty());
}

CPPUNIT_TEST_FIXTURE(Test, testRemoteDocumentReadsNoTemplate) {
    test::MockHttpServer server(2152, [](test::MockHttpServer::Request const &) {
        return test::MockHttpServer::Response{ 404, "Not Found", "text/plain", "" };
    });
    CPPUNIT_ASSERT(server.start());
    // The request goes through the HTTP content provider, which the test's UCB does not have on its
    // own:
    auto const context = comphelper::getProcessComponentContext();
    uno::Reference<ucb::XContentProvider> const provider(
        context->getServiceManager()->createInstanceWithContext(
            u"com.sun.star.ucb.WebDAVContentProvider"_ustr, context),
        uno::UNO_QUERY_THROW);
    ucb::UniversalContentBroker::create(context)->registerContentProvider(
        provider, u"http"_ustr, true);
    comphelper::ScopeGuard const restore([&context, &provider] {
        ucb::UniversalContentBroker::create(context)->deregisterContentProvider(
            provider, u"http"_ustr);
    });
    // Given a document from a remote server, which names a template on another server:
    loadFromURL(u"private:factory/swriter"_ustr);
    uno::Reference<document::XDocumentPropertiesSupplier> const properties(
        mxComponent, uno::UNO_QUERY_THROW);
    properties->getDocumentProperties()->setTemplateURL(server.getUrl(u"/template.ott"));
    save(TestFilter::ODT);
    // When loading it, asking for an update from its template (as a reload does):
    loadWithParams(
        maTempFile.GetURL(),
        comphelper::InitPropertySequence(
            { { u"UpdateDocMode"_ustr, uno::Any(document::UpdateDocMode::ACCORDING_TO_CONFIG) },
              { u"RemoteDocument"_ustr, uno::Any(true) } }));
    // Then the template is not read:
    CPPUNIT_ASSERT_EQUAL(std::size_t(0), server.getRequests().size());
}

CPPUNIT_TEST_FIXTURE(Test, testSaveKeepsKitLanguage)
{
    // Create a document, and set a German UI; the load language is the default, en-US:
    loadFromURL(u"private:factory/swriter"_ustr);
    const LanguageTag aSavedKitLanguage = comphelper::COKit::getLanguageTag();
    comphelper::COKit::setActive(true);
    comphelper::COKit::setLanguageTag(LanguageTag(u"de"_ustr));
    comphelper::ScopeGuard aGuard([&aSavedKitLanguage] {
        comphelper::COKit::setLanguageTag(aSavedKitLanguage);
        comphelper::COKit::setActive(false);
    });

    // When saving it to ODF, which uses the load language:
    save(TestFilter::ODT);

    // Then the UI is still German:
    CPPUNIT_ASSERT_EQUAL(u"de"_ustr, comphelper::COKit::getLanguageTag().getBcp47());
}
}

CPPUNIT_PLUGIN_IMPLEMENT();

/* vim:set shiftwidth=4 softtabstop=4 expandtab: */
