/* -*- Mode: C++; tab-width: 4; indent-tabs-mode: nil; c-basic-offset: 4 -*- */
/*
 * This file is part of the Collabora Office project.
 *
 * This Source Code Form is subject to the terms of the Mozilla Public
 * License, v. 2.0. If a copy of the MPL was not distributed with this
 * file, You can obtain one at http://mozilla.org/MPL/2.0/.
 */

#include <swmodeltestbase.hxx>
#include <docsh.hxx>
#include <unotxdoc.hxx>
#include <config_pdfimport.h>

#include <com/sun/star/packages/zip/ZipFileAccess.hpp>
#include <comphelper/processfactory.hxx>
#include <comphelper/propertysequence.hxx>
#include <com/sun/star/lang/XServiceInfo.hpp>
#include <com/sun/star/text/XTextDocument.hpp>

using namespace css;
using namespace ::cpo;
using namespace ::cpo::uno;

namespace
{
class HybridPdfTest : public SwModelTestBase
{
public:
    HybridPdfTest()
        : SwModelTestBase(u"/sw/qa/extras/pdf/data/"_ustr)
    {
    }

    void testNoHybridDataInPDF();
    void testHybridWithAdditionalStreams();
    void testHybridWithAdditionalStreamsAndAttachedFile();
    void testHybridWithAttachedFileAndPass();
    void testHybridWithEmbeddedObject();
    void testHybridWithPasswordSavedAgain();
    void testHybridWithPermissionPassword();

    CPPUNIT_TEST_SUITE(HybridPdfTest);
    CPPUNIT_TEST(testNoHybridDataInPDF);
    CPPUNIT_TEST(testHybridWithAdditionalStreams);
    CPPUNIT_TEST(testHybridWithAdditionalStreamsAndAttachedFile);
    CPPUNIT_TEST(testHybridWithAttachedFileAndPass);
    CPPUNIT_TEST(testHybridWithEmbeddedObject);
    CPPUNIT_TEST(testHybridWithPasswordSavedAgain);
    CPPUNIT_TEST(testHybridWithPermissionPassword);
    CPPUNIT_TEST_SUITE_END();
};

void HybridPdfTest::testNoHybridDataInPDF()
{
#if ENABLE_PDFIMPORT
    // Load PDF document without attached ODT document
    loadFromFile(u"PDFOnly.pdf");
    uno::Reference<lang::XServiceInfo> xServiceInfo(mxComponent, uno::UNO_QUERY_THROW);
    // Draw document is expected in this case - default when importing PDF
    CPPUNIT_ASSERT(xServiceInfo->supportsService(u"com.sun.star.drawing.DrawingDocument"_ustr));
#endif
}

void HybridPdfTest::testHybridWithAdditionalStreams()
{
#if ENABLE_PDFIMPORT
    // Load PDF document with an embedded ODT document
    // The ODT document is embedded in "/AdditionalStreams" structure that is in the PDF trailer
    createSwDoc("Hybrid_AdditionalStreamsOnly.pdf");

    // We can access the document text in a single paragraph that spans multiple rows
    // This wouldn't be possible with a PDF, so the opened document has to be ODT
    CPPUNIT_ASSERT_EQUAL(u"He heard quiet steps behind him. \nThat didn't bode well."_ustr,
                         getParagraph(1)->getString());
#endif
}

void HybridPdfTest::testHybridWithAdditionalStreamsAndAttachedFile()
{
#if ENABLE_PDFIMPORT
    // Load PDF document with an embedded ODT document
    // The ODT document is embedded in "/AdditionalStreams" structure that is in the PDF trailer
    // and is included as an attached file conforming to the PDF specs
    createSwDoc("Hybrid_AdditionalStreamsAndPDFAttachedFile.pdf");

    // We can access the document text in a single paragraph that spans multiple rows
    // This wouldn't be possible with a PDF, so the opened document has to be ODT
    CPPUNIT_ASSERT_EQUAL(u"He heard quiet steps behind him. \nThat didn't bode well."_ustr,
                         getParagraph(1)->getString());
#endif
}

void HybridPdfTest::testHybridWithAttachedFileAndPass()
{
#if ENABLE_PDFIMPORT
    // Load PDF document with an embedded ODT document
    // The ODT document is embedded using an attached file conforming to the PDF specs
    // it doesn't have the "/AdditionalStreams"
    // The file is encrypted
    createSwDoc("Hybrid_EmbeddedFileOnlyPDF20UAPasswordpop.pdf", "pop");

    // We can access the document text in a single paragraph that spans multiple rows
    // This wouldn't be possible with a PDF, so the opened document has to be ODT
    CPPUNIT_ASSERT_EQUAL(u"He heard quiet steps behind him. \nThat didn't bode well."_ustr,
                         getParagraph(1)->getString());
#endif
}

void HybridPdfTest::testHybridWithEmbeddedObject()
{
#if ENABLE_PDFIMPORT
    // Load PDF document with an embedded ODT document that has a chart, an embedded object
    createSwDoc("Hybrid_EmbeddedObject.pdf");

    // The chart is read from the storage of the embedded ODT document, so saving keeps it
    save(TestFilter::ODT);
    uno::Reference<packages::zip::XZipFileAccess> xNameAccess
        = packages::zip::ZipFileAccess::createWithURL(comphelper::getComponentContext(m_xSFactory),
                                                      maTempFile.GetURL());
    CPPUNIT_ASSERT(xNameAccess->hasByName(u"Object 1/content.xml"_ustr));
#endif
}

void HybridPdfTest::testHybridWithPasswordSavedAgain()
{
#if ENABLE_PDFIMPORT
    // Load a hybrid PDF with its open password and save it as a hybrid PDF again. The new PDF
    // and the document embedded in it both keep the password.
    createSwDoc("Hybrid_EmbeddedFileOnlyPDF20UAPasswordpop.pdf", "pop");
    uno::Sequence<beans::PropertyValue> aFilterData(
        comphelper::InitPropertySequence({ { "IsAddStream", uno::Any(true) } }));
    save(TestFilter::PDF_WRITER,
         comphelper::InitPropertySequence({ { "FilterData", uno::Any(aFilterData) } }));

    // The password opens the saved PDF as the embedded document, with its text
    loadFromURL(maTempFile.GetURL(), "pop");
    CPPUNIT_ASSERT_EQUAL(u"He heard quiet steps behind him. \nThat didn't bode well."_ustr,
                         getParagraph(1)->getString());
#endif
}

void HybridPdfTest::testHybridWithPermissionPassword()
{
#if ENABLE_PDFIMPORT
    // A hybrid PDF with an open password and a permission password. The permission password
    // encrypts the embedded document.
    createSwDoc();
    uno::Reference<text::XTextDocument> xTextDocument(mxComponent, uno::UNO_QUERY_THROW);
    xTextDocument->getText()->setString(u"Hello"_ustr);
    uno::Sequence<beans::PropertyValue> aFilterData(comphelper::InitPropertySequence(
        { { "IsAddStream", uno::Any(true) },
          { "EncryptFile", uno::Any(true) },
          { "DocumentOpenPassword", uno::Any(u"open"_ustr) },
          { "RestrictPermissions", uno::Any(true) },
          { "PermissionPassword", uno::Any(u"permission"_ustr) } }));
    save(TestFilter::PDF_WRITER,
         comphelper::InitPropertySequence({ { "FilterData", uno::Any(aFilterData) } }));

    // The open password opens it as a PDF
    loadFromURL(maTempFile.GetURL(), "open");
    uno::Reference<lang::XServiceInfo> xServiceInfo(mxComponent, uno::UNO_QUERY_THROW);
    CPPUNIT_ASSERT(xServiceInfo->supportsService(u"com.sun.star.drawing.DrawingDocument"_ustr));

    // The permission password opens it as the embedded document, with its text
    loadFromURL(maTempFile.GetURL(), "permission");
    CPPUNIT_ASSERT_EQUAL(u"Hello"_ustr, getParagraph(1)->getString());
#endif
}

} // end of anonymous namespace
CPPUNIT_TEST_SUITE_REGISTRATION(HybridPdfTest);
CPPUNIT_PLUGIN_IMPLEMENT();

/* vim:set shiftwidth=4 softtabstop=4 expandtab: */
