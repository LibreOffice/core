/* -*- Mode: C++; tab-width: 4; indent-tabs-mode: nil; c-basic-offset: 4 -*- */
/*
 * This file is part of the LibreOffice project.
 *
 * This Source Code Form is subject to the terms of the Mozilla Public
 * License, v. 2.0. If a copy of the MPL was not distributed with this
 * file, You can obtain one at http://mozilla.org/MPL/2.0/.
 *
 */

#include <iterator>
#include <string>
#include <string_view>

#include <cppunit/TestFixture.h>
#include <unotest/bootstrapfixturebase.hxx>
#include <svtools/htmltokn.h>
#include <svtools/parhtml.hxx>
#include <tools/ref.hxx>
#include <tools/stream.hxx>

namespace
{
/// Subclass of HTMLParser that can sense the import result.
class TestHTMLParser : public HTMLParser
{
public:
    TestHTMLParser(SvStream& rStream);
    virtual void NextToken(HtmlTokenId nToken) override;
    /// Make this public for test purposes.
    using HTMLParser::SetNamespace;

    OUString m_aDocument;
    int m_nLineBreakCount = 0;
    int m_nNonBreakSpaceCount = 0;
    int m_nSoftHyphCount = 0;
    OUString m_aCdata;
    OUString m_aTitle;
    OUString m_aHref;
};

TestHTMLParser::TestHTMLParser(SvStream& rStream)
    : HTMLParser(rStream)
{
}

void TestHTMLParser::NextToken(HtmlTokenId nToken)
{
    if (nToken == HtmlTokenId::TEXTTOKEN)
        m_aDocument += aToken;
    else if (nToken == HtmlTokenId::LINEBREAK)
        ++m_nLineBreakCount;
    else if (nToken == HtmlTokenId::NONBREAKSPACE)
        ++m_nNonBreakSpaceCount;
    else if (nToken == HtmlTokenId::SOFTHYPH)
        ++m_nSoftHyphCount;
    else if (nToken == HtmlTokenId::CDATA)
        m_aCdata = aToken;
    else if (nToken == HtmlTokenId::ANCHOR_ON)
    {
        for (const auto& rOpt : GetOptions())
        {
            if (rOpt.GetToken() == HtmlOptionId::TITLE)
                m_aTitle = rOpt.GetString();
            else if (rOpt.GetToken() == HtmlOptionId::HREF)
                m_aHref = rOpt.GetString();
        }
    }
}

// The document text, non-breaking space and soft hyphen counts, title, href, and final line number from one parse.
struct ParsedHtml
{
    OUString aDocument;
    int nNonBreakSpaceCount = 0;
    int nSoftHyphCount = 0;
    OUString aTitle;
    OUString aHref;
    sal_uInt32 nLineNr = 0;
};

// Parses the given HTML and returns its document text, token counts, title, href, and final line number.
ParsedHtml parseHtml(std::string_view rHtml)
{
    SvMemoryStream aStream;
    aStream.WriteBytes(rHtml.data(), rHtml.size());
    aStream.Seek(0);

    tools::SvRef<TestHTMLParser> xParser = new TestHTMLParser(aStream);
    xParser->CallParser();
    return { xParser->m_aDocument,      xParser->m_nNonBreakSpaceCount,
             xParser->m_nSoftHyphCount, xParser->m_aTitle,
             xParser->m_aHref,          xParser->GetLineNr() };
}

/// Tests HTMLParser.
class Test : public CppUnit::TestFixture
{
};

CPPUNIT_TEST_FIXTURE(Test, testTdf114428_ignore_xml_declaration)
{
    SvMemoryStream aStream;
    OString aDocument("<?xml version=\"1.0\" encoding=\"utf-8\"?>\n<html>hello</html>"_ostr);
    aStream.WriteBytes(aDocument.getStr(), aDocument.getLength());
    aStream.Seek(0);

    tools::SvRef<TestHTMLParser> xParser = new TestHTMLParser(aStream);
    xParser->CallParser();

    // This was '<?xml version="1.0" encoding="utf-8"?> hello', XML declaration
    // was not ignored.
    CPPUNIT_ASSERT_EQUAL(u"hello"_ustr, xParser->m_aDocument.trim());
}

CPPUNIT_TEST_FIXTURE(Test, testLineBreak)
{
    SvMemoryStream aStream;
    OString aDocument("aaa<br></br>bbb"_ostr);
    aStream.WriteBytes(aDocument.getStr(), aDocument.getLength());
    aStream.Seek(0);

    tools::SvRef<TestHTMLParser> xParser = new TestHTMLParser(aStream);
    xParser->SetNamespace(u"reqif-xhtml");
    xParser->CallParser();

    // This was 2, <br></br> was interpreted as 2 line breaks in XHTML mode.
    CPPUNIT_ASSERT_EQUAL(1, xParser->m_nLineBreakCount);
}

CPPUNIT_TEST_FIXTURE(Test, testCdata)
{
    // Given a document with CDATA:
    SvMemoryStream aStream;
    OString aDocument("A<![CDATA[B &uuml; &lt;]]>C"_ostr);
    aStream.WriteBytes(aDocument.getStr(), aDocument.getLength());
    aStream.Seek(0);

    // When parsing that HTML:
    tools::SvRef<TestHTMLParser> xParser = new TestHTMLParser(aStream);
    xParser->CallParser();

    // Then make sure that we get a cdata token with the correct content:
    // Without the accompanying fix in place, this test would have failed with:
    // - Expected: B &uuml; &lt;
    // - Actual  :
    // i.e. the content inside CDATA was lost.
    CPPUNIT_ASSERT_EQUAL(u"B &uuml; &lt;"_ustr, xParser->m_aCdata);
}

// HTML5 named character references

// Long HTML5 named character references up to 31 characters should decode to their Unicode points.
CPPUNIT_TEST_FIXTURE(Test, testHtml5NamedEntities)
{
    CPPUNIT_ASSERT_EQUAL(u"\u2190"_ustr, parseHtml("<p>&leftarrow;</p>").aDocument);
    CPPUNIT_ASSERT_EQUAL(u"\u228A"_ustr, parseHtml("<p>&subsetneq;</p>").aDocument);
    CPPUNIT_ASSERT_EQUAL(u"\u2062"_ustr, parseHtml("<p>&InvisibleTimes;</p>").aDocument);
    CPPUNIT_ASSERT_EQUAL(u"\u2233"_ustr,
                         parseHtml("<p>&CounterClockwiseContourIntegral;</p>").aDocument);
}

// Named character references expanding to two code points or supplementary planes should decode
// in both text and tag attributes.
CPPUNIT_TEST_FIXTURE(Test, testHtml5MultiCodePointAndSupplementaryEntities)
{
    CPPUNIT_ASSERT_EQUAL(u"\u2242\u0338"_ustr, parseHtml("<p>&NotEqualTilde;</p>").aDocument);
    CPPUNIT_ASSERT_EQUAL(u"\U0001D504"_ustr, parseHtml("<p>&Afr;</p>").aDocument);
    CPPUNIT_ASSERT_EQUAL(u"a\u2242\u0338b\U0001D504c"_ustr,
                         parseHtml("<a title=\"a&NotEqualTilde;b&Afr;c\"></a>").aTitle);
}

// Punctuation, backslash, and whitespace references should keep their characters in attribute
// values.
CPPUNIT_TEST_FIXTURE(Test, testHtml5EntityInAttribute)
{
    CPPUNIT_ASSERT_EQUAL(u"a\\b\u2190c"_ustr,
                         parseHtml("<a title=\"a&bsol;b&leftarrow;c\"></a>").aTitle);
    CPPUNIT_ASSERT_EQUAL(u"a'b=c/d"_ustr,
                         parseHtml("<a title=\"a&apos;b&equals;c&sol;d\"></a>").aTitle);
    CPPUNIT_ASSERT_EQUAL(u"a'b"_ustr, parseHtml("<a title='a&apos;b'></a>").aTitle);

    // A quoted value keeps the tab, and a newline in a quoted title is dropped.
    CPPUNIT_ASSERT_EQUAL(u"a\tbc"_ustr, parseHtml("<a title=\"a&Tab;b&NewLine;c\"></a>").aTitle);
    // Unquoted values treat the named forms like their numeric forms.
    CPPUNIT_ASSERT_EQUAL(parseHtml("<a title=a&#9;b></a>").aTitle,
                         parseHtml("<a title=a&Tab;b></a>").aTitle);
    CPPUNIT_ASSERT_EQUAL(parseHtml("<a title=a&#10;b></a>").aTitle,
                         parseHtml("<a title=a&NewLine;b></a>").aTitle);
}

// Case-variant HTML5 names should match case-sensitively.
CPPUNIT_TEST_FIXTURE(Test, testHtml5CaseVariantEntities)
{
    CPPUNIT_ASSERT_EQUAL(u"\u226A"_ustr, parseHtml("<p>&Lt;</p>").aDocument);
    CPPUNIT_ASSERT_EQUAL(u"<"_ustr, parseHtml("<p>&LT;</p>").aDocument);
    CPPUNIT_ASSERT_EQUAL(u"&Amp;"_ustr, parseHtml("<p>&Amp;</p>").aDocument);
}

// HTML4 and legacy compatibility

// A sample of the HTML4 named character references with a trailing semicolon should decode to
// their expected characters, with HTML5 angle brackets for lang/rang and dedicated tokens for
// nbsp/shy.
CPPUNIT_TEST_FIXTURE(Test, testHtml4NamedEntities)
{
    struct Html4Entity
    {
        const char* pName;
        sal_Unicode cExpected;
    };
    static constexpr Html4Entity aHtml4Entities[] = {
        // clang-format off
        { "AElig", 0x00C6 }, { "alpha", 0x03B1 }, { "amp", 0x0026 }, { "eacute", 0x00E9 },
        { "lang", 0x27E8 }, { "nbsp", 0x00A0 }, { "rang", 0x27E9 }, { "shy", 0x00AD },
        { "sum", 0x2211 } // clang-format on
    };
    static_assert(std::size(aHtml4Entities) == 9);

    for (const auto& rEntity : aHtml4Entities)
    {
        std::string aHtml = "<p>&";
        aHtml += rEntity.pName;
        aHtml += ";</p>";
        ParsedHtml aParsed = parseHtml(aHtml);
        if (rEntity.cExpected == 0x00A0)
        {
            CPPUNIT_ASSERT_EQUAL_MESSAGE(rEntity.pName, u""_ustr, aParsed.aDocument);
            CPPUNIT_ASSERT_EQUAL_MESSAGE(rEntity.pName, 1, aParsed.nNonBreakSpaceCount);
            CPPUNIT_ASSERT_EQUAL_MESSAGE(rEntity.pName, 0, aParsed.nSoftHyphCount);
        }
        else if (rEntity.cExpected == 0x00AD)
        {
            CPPUNIT_ASSERT_EQUAL_MESSAGE(rEntity.pName, u""_ustr, aParsed.aDocument);
            CPPUNIT_ASSERT_EQUAL_MESSAGE(rEntity.pName, 0, aParsed.nNonBreakSpaceCount);
            CPPUNIT_ASSERT_EQUAL_MESSAGE(rEntity.pName, 1, aParsed.nSoftHyphCount);
        }
        else
        {
            CPPUNIT_ASSERT_EQUAL_MESSAGE(rEntity.pName, OUString(rEntity.cExpected),
                                         aParsed.aDocument);
            CPPUNIT_ASSERT_EQUAL_MESSAGE(rEntity.pName, 0, aParsed.nNonBreakSpaceCount);
            CPPUNIT_ASSERT_EQUAL_MESSAGE(rEntity.pName, 0, aParsed.nSoftHyphCount);
        }
    }
}

// Non-breaking space and soft hyphen entities should keep their dedicated tokens in text and
// convert to space and hyphen inside tag attributes.
CPPUNIT_TEST_FIXTURE(Test, testNbspAndShyTokens)
{
    ParsedHtml aText = parseHtml("<p>a&nbsp;b&shy;c</p>");
    CPPUNIT_ASSERT_EQUAL(u"abc"_ustr, aText.aDocument);
    CPPUNIT_ASSERT_EQUAL(1, aText.nNonBreakSpaceCount);
    CPPUNIT_ASSERT_EQUAL(1, aText.nSoftHyphCount);

    ParsedHtml aAttr = parseHtml("<a title=\"a&nbsp;b&shy;c&quot;d\"></a>");
    CPPUNIT_ASSERT_EQUAL(u"a b-c\"d"_ustr, aAttr.aTitle);
    CPPUNIT_ASSERT_EQUAL(0, aAttr.nNonBreakSpaceCount);
    CPPUNIT_ASSERT_EQUAL(0, aAttr.nSoftHyphCount);

    ParsedHtml aNamedNbspText = parseHtml("<p>a&NonBreakingSpace;b</p>");
    CPPUNIT_ASSERT_EQUAL(u"ab"_ustr, aNamedNbspText.aDocument);
    CPPUNIT_ASSERT_EQUAL(1, aNamedNbspText.nNonBreakSpaceCount);
    CPPUNIT_ASSERT_EQUAL(0, aNamedNbspText.nSoftHyphCount);

    ParsedHtml aNamedNbspAttr = parseHtml("<a title=\"a&NonBreakingSpace;b\"></a>");
    CPPUNIT_ASSERT_EQUAL(u"a b"_ustr, aNamedNbspAttr.aTitle);
    CPPUNIT_ASSERT_EQUAL(0, aNamedNbspAttr.nNonBreakSpaceCount);
}

// Legacy named character references should decode without a trailing semicolon and as prefixes
// in text, including when a semicolon follows an unknown longer name.
CPPUNIT_TEST_FIXTURE(Test, testLegacyNoSemicolonEntities)
{
    CPPUNIT_ASSERT_EQUAL(u"& < \u00A9 2020 &x"_ustr,
                         parseHtml("<p>&amp &lt; &copy 2020 &ampx</p>").aDocument);
    CPPUNIT_ASSERT_EQUAL(u"\u00ACit; &x; \u00A9cat;"_ustr,
                         parseHtml("<p>&notit; &ampx; &copycat;</p>").aDocument);

    ParsedHtml aNbsp = parseHtml("<p>x&nbsp y</p>");
    CPPUNIT_ASSERT_EQUAL(u"x y"_ustr, aNbsp.aDocument);
    CPPUNIT_ASSERT_EQUAL(1, aNbsp.nNonBreakSpaceCount);

    ParsedHtml aNbspEof = parseHtml("&nbsp");
    CPPUNIT_ASSERT_EQUAL(u""_ustr, aNbspEof.aDocument);
    CPPUNIT_ASSERT_EQUAL(1, aNbspEof.nNonBreakSpaceCount);
}

// HTML4 names outside the legacy list should stay as text without a trailing semicolon, and the
// angle brackets should decode to their HTML5 characters.
CPPUNIT_TEST_FIXTURE(Test, testNonLegacyNamesWithoutSemicolon)
{
    CPPUNIT_ASSERT_EQUAL(u"&mdash x \u00ACin y"_ustr,
                         parseHtml("<p>&mdash x &notin y</p>").aDocument);
    CPPUNIT_ASSERT_EQUAL(u"\u27E8\u27E9"_ustr, parseHtml("<p>&lang;&rang;</p>").aDocument);
}

// Semicolon-less legacy names followed by '=' or an alphanumeric inside tag attributes should
// remain literal, while standalone and semicolon-terminated references should still decode.
CPPUNIT_TEST_FIXTURE(Test, testAttributeAmbiguousAmpersand)
{
    CPPUNIT_ASSERT_EQUAL(
        u"?a=1&copy=2&notify=3&sect=4&region=us&COPY=1&AMP=2&lang=en"_ustr,
        parseHtml("<a href=\"?a=1&copy=2&notify=3&sect=4&region=us&COPY=1&AMP=2&lang=en\"></a>")
            .aHref);
    CPPUNIT_ASSERT_EQUAL(u"?a&copy=2"_ustr, parseHtml("<a href=?a&copy=2></a>").aHref);
    CPPUNIT_ASSERT_EQUAL(u"&ampx"_ustr, parseHtml("<a title=\"&ampx\"></a>").aTitle);
    CPPUNIT_ASSERT_EQUAL(u"&notit;"_ustr, parseHtml("<a title=\"&notit;\"></a>").aTitle);

    CPPUNIT_ASSERT_EQUAL(u"\u00A9 2020"_ustr, parseHtml("<a title=\"&copy 2020\"></a>").aTitle);
    CPPUNIT_ASSERT_EQUAL(u"\u00A9=2"_ustr, parseHtml("<a title=\"&copy;=2\"></a>").aTitle);
}

// Error cases: unterminated, unknown, EOF, rewind, and length boundaries

// Long non-legacy names without a trailing semicolon should remain literal text instead of
// decoding a shorter prefix.
CPPUNIT_TEST_FIXTURE(Test, testLongNamesWithoutSemicolonNotTruncated)
{
    CPPUNIT_ASSERT_EQUAL(u"&leftarrow &subsetneq"_ustr,
                         parseHtml("<p>&leftarrow &subsetneq</p>").aDocument);
    CPPUNIT_ASSERT_EQUAL(u"&leftarrow"_ustr, parseHtml("&leftarrow").aDocument);
}

// Unknown entity names, escaped ampersands, and names exceeding the 31-character limit should
// remain literal text.
CPPUNIT_TEST_FIXTURE(Test, testUnknownAndEscapedEntities)
{
    CPPUNIT_ASSERT_EQUAL(u"&nosuchentity;"_ustr, parseHtml("<p>&nosuchentity;</p>").aDocument);
    CPPUNIT_ASSERT_EQUAL(u"&leftarrow;"_ustr, parseHtml("<p>&amp;leftarrow;</p>").aDocument);
    CPPUNIT_ASSERT_EQUAL(u"&aaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaa;"_ustr,
                         parseHtml("<p>&aaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaa;</p>").aDocument);
    CPPUNIT_ASSERT_EQUAL(u"&CounterClockwiseContourIntegralx;"_ustr,
                         parseHtml("<p>&CounterClockwiseContourIntegralx;</p>").aDocument);
}

// Named references reaching end of input should decode legacy names and preserve unknown text
// without dropping trailing characters.
CPPUNIT_TEST_FIXTURE(Test, testEntitiesAtEndOfFile)
{
    ParsedHtml aNbsp = parseHtml("x&nbsp");
    CPPUNIT_ASSERT_EQUAL(u"x"_ustr, aNbsp.aDocument);
    CPPUNIT_ASSERT_EQUAL(1, aNbsp.nNonBreakSpaceCount);

    CPPUNIT_ASSERT_EQUAL(u"AT&T"_ustr, parseHtml("AT&T").aDocument);
    CPPUNIT_ASSERT_EQUAL(u"x &"_ustr, parseHtml("x &amp").aDocument);

    // An unterminated tag is read again as text.
    ParsedHtml aUnterminatedTag = parseHtml("<a title=\"&amp");
    CPPUNIT_ASSERT_EQUAL(u"<a title=\"&"_ustr, aUnterminatedTag.aDocument);
    CPPUNIT_ASSERT_EQUAL(u""_ustr, aUnterminatedTag.aTitle);
}

// Rewinding after an unknown entity across a newline or after a legacy prefix before a multi-byte
// UTF-8 character should preserve line numbers and following text.
CPPUNIT_TEST_FIXTURE(Test, testEntityRewindLineNumberAndUtf8)
{
    ParsedHtml aNewline = parseHtml("<p>&unknown\nfoo</p>");
    CPPUNIT_ASSERT_EQUAL(u"&unknown foo"_ustr, aNewline.aDocument);
    CPPUNIT_ASSERT_EQUAL(sal_uInt32(2), aNewline.nLineNr);

    CPPUNIT_ASSERT_EQUAL(u"&x\u00E9"_ustr, parseHtml("<p>&ampx\xC3\xA9</p>").aDocument);
}

// Rewinding after a legacy prefix whose name ends at a newline should count the line once.
CPPUNIT_TEST_FIXTURE(Test, testEntityPrefixRewindLineNumber)
{
    CPPUNIT_ASSERT_EQUAL(sal_uInt32(2), parseHtml("<p>&ampx\nfoo</p>").nLineNr);
}

// Splitting text before a non-breaking space that ends at a newline should count the line once.
CPPUNIT_TEST_FIXTURE(Test, testNbspSplitLineNumber)
{
    ParsedHtml aParsed = parseHtml("<p>a&nbsp\nb</p>");
    CPPUNIT_ASSERT_EQUAL(1, aParsed.nNonBreakSpaceCount);
    CPPUNIT_ASSERT_EQUAL(sal_uInt32(2), aParsed.nLineNr);
}
}

/* vim:set shiftwidth=4 softtabstop=4 expandtab: */
