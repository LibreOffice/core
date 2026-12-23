/* -*- Mode: C++; tab-width: 4; indent-tabs-mode: nil; c-basic-offset: 4 -*- */
/*
 * This file is part of the Collabora Office project.
 *
 * This Source Code Form is subject to the terms of the Mozilla Public
 * License, v. 2.0. If a copy of the MPL was not distributed with this
 * file, You can obtain one at http://mozilla.org/MPL/2.0/.
 */

#include <swmodeltestbase.hxx>

#include <com/sun/star/frame/XStorable.hpp>
#include <com/sun/star/text/XTextDocument.hpp>

#include <osl/thread.hxx>
#include <comphelper/propertyvalue.hxx>

#include <formatlinebreak.hxx>

using namespace css;
using namespace ::cpo;
using namespace ::cpo::uno;

namespace
{
class TxtExportTest : public SwModelTestBase
{
public:
    TxtExportTest()
        : SwModelTestBase(u"/sw/qa/extras/txtexport/data/"_ustr)
    {
    }

protected:
    template <class T> std::vector<T> readMemoryStream()
    {
        SvMemoryStream aMemoryStream;
        SvFileStream aStream(maTempFile.GetURL(), StreamMode::READ);
        aStream.ReadStream(aMemoryStream);
        const T* pData = static_cast<const T*>(aMemoryStream.GetData());
        sal_uInt64 size = aMemoryStream.GetSize();
        CPPUNIT_ASSERT_EQUAL(sal_uInt64(0), size % sizeof(T));
        return std::vector<T>(pData, pData + size / sizeof(T));
    }

    OString readExportedFile()
    {
        std::vector<char> aMemStream = readMemoryStream<char>();

        int offset = 0;
        if (aMemStream.size() > 2 && aMemStream[0] == '\xEF' && aMemStream[1] == '\xBB'
            && aMemStream[2] == '\xBF')
            offset = 3;

        return OString(aMemStream.data() + offset, aMemStream.size() - offset);
    }
};

CPPUNIT_TEST_FIXTURE(TxtExportTest, testBullets)
{
    createSwDoc("bullets.odt");
    save(TestFilter::TEXT);
    OString aData = readExportedFile();

    OUString aString = OStringToOUString(
        "1 Heading 1" SAL_NEWLINE_STRING "1.A Heading 2" SAL_NEWLINE_STRING
        "Paragraph" SAL_NEWLINE_STRING "" SAL_NEWLINE_STRING
        "    \xe2\x80\xa2 First bullet" SAL_NEWLINE_STRING
        "    \xe2\x80\xa2 Second bullet" SAL_NEWLINE_STRING
        "        \xe2\x97\xa6 Sub-second bullet" SAL_NEWLINE_STRING
        "      Third bullet, but deleted" SAL_NEWLINE_STRING
        "    \xe2\x80\xa2 Fourth bullet" SAL_NEWLINE_STRING "" SAL_NEWLINE_STRING
        "Numbering" SAL_NEWLINE_STRING "" SAL_NEWLINE_STRING "    1. First" SAL_NEWLINE_STRING
        "    2. Second" SAL_NEWLINE_STRING "        1. Second-first" SAL_NEWLINE_STRING
        "       Third, but deleted" SAL_NEWLINE_STRING "    3. Actual third" SAL_NEWLINE_STRING
        "" SAL_NEWLINE_STRING "Paragraph after numbering" SAL_NEWLINE_STRING
        "Next paragraph" SAL_NEWLINE_STRING "Final paragraph" SAL_NEWLINE_STRING
        "Some Heading Outline Tests" SAL_NEWLINE_STRING " 1  Heading Level 1" SAL_NEWLINE_STRING
        " 1.1  Heading Level 2" SAL_NEWLINE_STRING " 1.1.1  Heading Level 3" SAL_NEWLINE_STRING
        " 1.1.1.1  Heading Level 4" SAL_NEWLINE_STRING
        "                     1.1.1.1.1  Heading Level 5" SAL_NEWLINE_STRING
        " 1.1.1.1.1.1  Heading Level 6" SAL_NEWLINE_STRING,
        RTL_TEXTENCODING_UTF8);

    // To get the stuff back in the system's encoding
    OString aExpected(OUStringToOString(aString, osl_getThreadTextEncoding()));

    CPPUNIT_ASSERT_EQUAL(aExpected, aData);
}

CPPUNIT_TEST_FIXTURE(TxtExportTest, testTdf174464_tableAtEnd)
{
    // Bugzilla attachment 209703 ends after a 3x2 table.
    createSwDoc("table_at_end.docx");
    save(TestFilter::TEXT);

    CPPUNIT_ASSERT_EQUAL("H0\tH1" SAL_NEWLINE_STRING "L1\tR1" SAL_NEWLINE_STRING
                         "L2\tR2" SAL_NEWLINE_STRING ""_ostr,
                         readExportedFile());
}

CPPUNIT_TEST_FIXTURE(TxtExportTest, testTdf174464_tableThenParagraph)
{
    // Attachment 209704 has a paragraph after the table and is the control case.
    createSwDoc("table_then_paragraph.docx");
    save(TestFilter::TEXT);

    CPPUNIT_ASSERT_EQUAL("H0\tH1" SAL_NEWLINE_STRING "L1\tR1" SAL_NEWLINE_STRING
                         "L2\tR2" SAL_NEWLINE_STRING "end" SAL_NEWLINE_STRING ""_ostr,
                         readExportedFile());
}

CPPUNIT_TEST_FIXTURE(TxtExportTest, testTdf174464_multilineLastCellAtEnd)
{
    // The terminal table cell contains two distinct paragraphs.
    createSwDoc("table_at_end_multiline.docx");
    save(TestFilter::TEXT);

    const OString aActual = readExportedFile();
    const OString aExpected
        = "H0\tH1" SAL_NEWLINE_STRING "L1\tR1" SAL_NEWLINE_STRING "L2\tR2 first" SAL_NEWLINE_STRING
          "R2 last" SAL_NEWLINE_STRING ""_ostr;
    // Exact bytes require one final newline and one occurrence of the last paragraph.
    CPPUNIT_ASSERT_EQUAL(aExpected, aActual);
    CPPUNIT_ASSERT_EQUAL(aActual.indexOf("R2 last"), aActual.lastIndexOf("R2 last"));
}

CPPUNIT_TEST_FIXTURE(TxtExportTest, testTdf120574_utf8bom)
{
    createSwDoc("UTF8BOMCRLF.txt");
    save(TestFilter::TEXT);
    std::vector<char> aMemStream = readMemoryStream<char>();
    OString aData(std::string_view(aMemStream.data(), aMemStream.size()));
    CPPUNIT_ASSERT_EQUAL(u8"\uFEFFAB\r\nCD\r\n"_ostr, aData);
}

CPPUNIT_TEST_FIXTURE(TxtExportTest, testTdf120574_utf16lebom)
{
    createSwDoc("UTF16LEBOMCRLF.txt");
    save(TestFilter::TEXT);
    std::vector<sal_Unicode> aMemStream = readMemoryStream<sal_Unicode>();
    OUString aData(aMemStream.data(), aMemStream.size());
    CPPUNIT_ASSERT_EQUAL(u"\uFEFFAB\r\nCD\r\n"_ustr, aData);
}

CPPUNIT_TEST_FIXTURE(TxtExportTest, testTdf142669_utf8)
{
    createSwDoc("UTF8CRLF.txt");
    save(TestFilter::TEXT);
    std::vector<char> aMemStream = readMemoryStream<char>();
    OString aData(std::string_view(aMemStream.data(), aMemStream.size()));
    CPPUNIT_ASSERT_EQUAL(u8"AB\r\nCD\r\n"_ostr, aData);
}

CPPUNIT_TEST_FIXTURE(TxtExportTest, testTdf142669_utf16le)
{
    createSwDoc("UTF16LECRLF.txt");
    save(TestFilter::TEXT);
    std::vector<sal_Unicode> aMemStream = readMemoryStream<sal_Unicode>();
    OUString aData(aMemStream.data(), aMemStream.size());
    CPPUNIT_ASSERT_EQUAL(u"AB\r\nCD\r\n"_ustr, aData);
}

CPPUNIT_TEST_FIXTURE(TxtExportTest, testClearingBreakExport)
{
    // Given a document with a clearing break:
    createSwDoc();
    uno::Reference<lang::XMultiServiceFactory> xMSF(mxComponent, uno::UNO_QUERY);
    uno::Reference<text::XTextDocument> xTextDocument(mxComponent, uno::UNO_QUERY);
    uno::Reference<text::XTextContent> xLineBreak(
        xMSF->createInstance(u"com.sun.star.text.LineBreak"_ustr), uno::UNO_QUERY);
    uno::Reference<beans::XPropertySet> xLineBreakProps(xLineBreak, uno::UNO_QUERY);
    auto eClear = static_cast<sal_Int16>(SwLineBreakClear::ALL);
    xLineBreakProps->setPropertyValue(u"Clear"_ustr, cpo::uno::Any(eClear));
    uno::Reference<text::XText> xText = xTextDocument->getText();
    uno::Reference<text::XTextCursor> xCursor = xText->createTextCursor();
    xText->insertString(xCursor, u"foo"_ustr, /*bAbsorb=*/false);
    xText->insertTextContent(xCursor, xLineBreak, /*bAbsorb=*/false);
    xText->insertString(xCursor, u"bar"_ustr, /*bAbsorb=*/false);

    // When exporting to plain text:
    save(TestFilter::TEXT);

    // Then make sure that the newline is not lost:
    OString aActual = readExportedFile();
    // Without the accompanying fix in place, this test would have failed with:
    // - Expected: foo\nbar
    // - Actual  : foobar
    // i.e. the clearing break was not downgraded to a plain line break.
    CPPUNIT_ASSERT_EQUAL("foo\nbar" SAL_NEWLINE_STRING ""_ostr, aActual);
}

} // end of anonymous namespace
CPPUNIT_PLUGIN_IMPLEMENT();

/* vim:set shiftwidth=4 softtabstop=4 expandtab: */
