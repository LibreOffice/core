/* -*- Mode: C++; tab-width: 4; indent-tabs-mode: nil; c-basic-offset: 4; fill-column: 100 -*- */
/*
 * Copyright the Collabora Office contributors.
 *
 * SPDX-License-Identifier: MPL-2.0
 *
 * This Source Code Form is subject to the terms of the Mozilla Public
 * License, v. 2.0. If a copy of the MPL was not distributed with this
 * file, You can obtain one at http://mozilla.org/MPL/2.0/.
 */

#include <sal/config.h>

#include <swmodeltestbase.hxx>

#include <string>
#include <string_view>

#include <optional>
#include <vector>

#include <com/sun/star/beans/XPropertySet.hpp>
#include <com/sun/star/container/XEnumeration.hpp>
#include <com/sun/star/container/XEnumerationAccess.hpp>
#include <com/sun/star/container/XIndexAccess.hpp>
#include <com/sun/star/embed/XStorage.hpp>
#include <com/sun/star/lang/XComponent.hpp>
#include <com/sun/star/lang/XServiceInfo.hpp>
#include <com/sun/star/style/ParagraphAdjust.hpp>
#include <com/sun/star/text/TextContentAnchorType.hpp>
#include <com/sun/star/text/XText.hpp>
#include <com/sun/star/text/XTextContent.hpp>
#include <com/sun/star/text/XTextDocument.hpp>
#include <com/sun/star/text/XTextEmbeddedObjectsSupplier.hpp>
#include <com/sun/star/text/XTextFieldsSupplier.hpp>
#include <com/sun/star/text/XTextGraphicObjectsSupplier.hpp>
#include <com/sun/star/text/XTextRange.hpp>
#include <com/sun/star/text/XTextTable.hpp>
#include <com/sun/star/text/XTextTablesSupplier.hpp>

#include <officecfg/Office/Common.hxx>
#include <officecfg/Office/Math.hxx>
#include <rtl/ref.hxx>
#include <rtl/strbuf.hxx>
#include <rtl/ustrbuf.hxx>
#include <sfx2/docfile.hxx>
#include <sot/exchange.hxx>
#include <test/commontesttools.hxx>
#include <tools/stream.hxx>
#include <unotools/tempfile.hxx>
#include <vcl/transfer.hxx>

#include <docsh.hxx>
#include <swdtflvr.hxx>
#include <wrtsh.hxx>

using namespace css;
using namespace ::cpo;

namespace
{
/// Tests for MathML import in the HTML filter.
class HtmlImportMathTest : public SwModelTestBase
{
public:
    HtmlImportMathTest()
        : SwModelTestBase(u"sw/qa/extras/htmlimport/data/"_ustr)
    {
    }

    // Write aHtml to a temporary file with extension aExt and load it like createSwDoc.
    void loadHtmlString(std::string_view aHtml, std::u16string_view aExt = u".html")
    {
        utl::TempFileNamed aTempFile(u"mathml", true, aExt);
        CPPUNIT_ASSERT(aTempFile.IsValid());
        aTempFile.EnableKillingFile();
        SvStream* pStream = aTempFile.GetStream(StreamMode::WRITE);
        CPPUNIT_ASSERT(pStream);
        pStream->WriteOString(aHtml);
        pStream->Flush();
        CPPUNIT_ASSERT_EQUAL(ERRCODE_NONE, pStream->GetError());
        aTempFile.CloseStream();

        loadFromURL(aTempFile.GetURL());
        CPPUNIT_ASSERT(!getSwDocShell()->GetMedium()->GetWarningError());
        calcLayout();

        uno::Reference<lang::XServiceInfo> xServiceInfo(mxComponent, uno::UNO_QUERY_THROW);
        CPPUNIT_ASSERT(xServiceInfo->supportsService(u"com.sun.star.text.TextDocument"_ustr));
    }
};

/// Get the embedded objects of the loaded Writer document.
uno::Reference<container::XIndexAccess>
getEmbeddedObjects(const uno::Reference<lang::XComponent>& xComponent)
{
    uno::Reference<text::XTextEmbeddedObjectsSupplier> xSupplier(xComponent, uno::UNO_QUERY_THROW);
    return uno::Reference<container::XIndexAccess>(xSupplier->getEmbeddedObjects(),
                                                   uno::UNO_QUERY_THROW);
}

/// Get the only text table of the loaded Writer document.
uno::Reference<text::XTextTable> getOnlyTable(const uno::Reference<lang::XComponent>& xComponent)
{
    uno::Reference<text::XTextTablesSupplier> xTablesSupplier(xComponent, uno::UNO_QUERY_THROW);
    uno::Reference<container::XIndexAccess> xTables(xTablesSupplier->getTextTables(),
                                                    uno::UNO_QUERY_THROW);
    CPPUNIT_ASSERT_EQUAL(sal_Int32(1), xTables->getCount());
    return uno::Reference<text::XTextTable>(xTables->getByIndex(0), uno::UNO_QUERY_THROW);
}

/// Get the Math model of an embedded object.
uno::Reference<beans::XPropertySet>
getMathModel(const uno::Reference<container::XIndexAccess>& xObjects, sal_Int32 nIndex)
{
    uno::Reference<beans::XPropertySet> xObject(xObjects->getByIndex(nIndex), uno::UNO_QUERY_THROW);
    uno::Reference<beans::XPropertySet> xModel(xObject->getPropertyValue(u"Model"_ustr),
                                               uno::UNO_QUERY_THROW);
    uno::Reference<lang::XServiceInfo> xServiceInfo(xModel, uno::UNO_QUERY_THROW);
    CPPUNIT_ASSERT(xServiceInfo->supportsService(u"com.sun.star.formula.FormulaProperties"_ustr));
    return xModel;
}

/// Strip braces and ASCII whitespace from a formula string.
OUString normalizeFormula(std::u16string_view aFormula)
{
    OUStringBuffer aResult;
    for (sal_Unicode c : aFormula)
    {
        if (c != u'{' && c != u'}' && c != u' ' && c != u'\t' && c != u'\n' && c != u'\r')
            aResult.append(c);
    }
    return aResult.makeStringAndClear();
}

/// Check that an embedded Math object's formula matches the expected one,
/// ignoring braces and whitespace.
void assertFormula(const uno::Reference<container::XIndexAccess>& xObjects, sal_Int32 nIndex,
                   std::u16string_view aExpected, const char* pMessage = nullptr)
{
    OUString aActual;
    CPPUNIT_ASSERT(getMathModel(xObjects, nIndex)->getPropertyValue(u"Formula"_ustr) >>= aActual);
    if (pMessage)
        CPPUNIT_ASSERT_EQUAL_MESSAGE(pMessage, normalizeFormula(aExpected),
                                     normalizeFormula(aActual));
    else
        CPPUNIT_ASSERT_EQUAL(normalizeFormula(aExpected), normalizeFormula(aActual));
}

/// Count the embedded objects stored in the document's storage.
sal_Int32 getStoredObjects(SwDocShell& rDocShell)
{
    sal_Int32 nObjects = 0;
    for (const OUString& rName : rDocShell.GetStorage()->getElementNames())
    {
        if (rName.startsWith("Object "))
            ++nObjects;
    }
    return nObjects;
}

/// Check that the document has no text fields such as unknown-tag comments.
void assertNoTextFields(const uno::Reference<lang::XComponent>& xComponent,
                        const char* pMessage = nullptr)
{
    uno::Reference<text::XTextFieldsSupplier> xFieldsSupplier(xComponent, uno::UNO_QUERY_THROW);
    uno::Reference<container::XEnumeration> xFields
        = xFieldsSupplier->getTextFields()->createEnumeration();
    if (pMessage)
        CPPUNIT_ASSERT_MESSAGE(pMessage, !xFields->hasMoreElements());
    else
        CPPUNIT_ASSERT(!xFields->hasMoreElements());
}

/// Paste HTML from the clipboard at the cursor.
void pasteHtml(SwWrtShell& rWrtShell, const OString& rHtml)
{
    rtl::Reference<TransferDataContainer> xTransferable(new TransferDataContainer);
    xTransferable->CopyByteString(SotClipboardFormatId::HTML, rHtml);
    TransferableDataHelper aHelper(xTransferable);
    CPPUNIT_ASSERT(SwTransferable::PasteFormat(rWrtShell, aHelper, SotClipboardFormatId::HTML));
}

constexpr std::string_view kInlineMathHtml
    = "<html><body><p>Before <math><semantics><mrow><mi>x</mi><mo>+</mo><mn>1</mn></mrow>"
      "<annotation encoding=\"application/x-tex\">x + 1</annotation></semantics></math>"
      " after</p></body></html>\n";

constexpr std::string_view kBlockThenInlineMathHtml
    = "<html><body><p>A <math display=\"block\"><mi>x</mi></math>"
      "<math><mi>y</mi></math></p></body></html>\n";

constexpr std::string_view kTableListMathHtml
    = "<html><body><table><tr><td>A <math><mi>x</mi></math></td></tr></table>"
      "<ul><li>B <m:math><m:mi>y</m:mi></m:math></li></ul></body></html>\n";

enum class HtmlMathLoad
{
    File, // load the HTML from a temporary file, as createSwDoc does
    Paste, // paste the HTML from the clipboard into an empty document
};

enum class HtmlMathConfig
{
    Default,
    UnknownTagsAsFields, // import unknown HTML tags as comment fields
    TextModeDefault, // new formulas default to text mode
    NoActiveContent, // embedded objects disabled, so formulas fall back to text
};

enum class HtmlMathResource
{
    None,
    PngImage,
    OleObject,
    GifImage,
};

enum class HtmlMathExtra
{
    None,
    DisplayInListItem, // numbered and centered paragraphs of a list holding a display formula
    FormulaInTableCell, // anchor, frame style and formula of the object in the table cell
    FormulaInListItem, // formula and numbering of the list item holding the prefixed formula
    CaptionBeforeTable, // text of the caption paragraph right before the table
    ParagraphStartsWithAx, // some paragraph starts with "Ax"
};

/// A paragraph expectation. nParagraph counts from 1, and -1 is the last body paragraph.
/// pText and pStyle of nullptr and an empty nAdjust leave that property unchecked.
struct HtmlMathParagraph
{
    int nParagraph = 0;
    const char16_t* pText = nullptr;
    std::optional<style::ParagraphAdjust> nAdjust = {};
    const char16_t* pStyle = nullptr;
};

struct HtmlMathCell
{
    const char* pCell = nullptr;
    const char16_t* pText = nullptr;
};

/// One row of the HTML MathML import table: the HTML and how it is loaded, then
/// the expectations. Counts of -1 and null strings leave that property unchecked.
struct HtmlMathCase
{
    const char* pName;
    OString aHtml;
    HtmlMathLoad eLoad = HtmlMathLoad::File;
    HtmlMathConfig eConfig = HtmlMathConfig::Default;
    HtmlMathResource eResource = HtmlMathResource::None;
    bool bXhtml = false;

    sal_Int32 nObjects = -1;
    sal_Int32 nStored = -1;
    int nParagraphs = -1;
    sal_Int32 nGraphics = -1;
    int nShapes = -1;
    sal_Int32 nTables = -1;
    sal_Int32 nCells = -1;
    bool bNoTextFields = false;

    const char16_t* pFormula = nullptr;
    bool bFormulaHasSqrtAndFrac = false;
    int nTextMode = -1; // 0: text mode off, 1: text mode on

    std::vector<HtmlMathParagraph> aParagraphs = {};
    std::vector<HtmlMathCell> aCells = {};
    bool bLinkAfterFormula = false; // the second run of paragraph 1 links to "#t"
    HtmlMathExtra eExtra = HtmlMathExtra::None;
    const char16_t* pCaptionText = nullptr;
};

/// Build HTML with nOpen copies of pOpen, pMiddle, nOpen copies of pClose and pEnd.
OString repeatHtml(std::string_view aBegin, int nOpen, std::string_view aOpen,
                   std::string_view aMiddle, std::string_view aClose, std::string_view aEnd)
{
    OStringBuffer aHtml(aBegin);
    for (int i = 0; i < nOpen; ++i)
        aHtml.append(aOpen);
    aHtml.append(aMiddle);
    for (int i = 0; i < nOpen; ++i)
        aHtml.append(aClose);
    aHtml.append(aEnd);
    return aHtml.makeStringAndClear();
}

/// Count the graphic objects of the loaded Writer document.
sal_Int32 getGraphicObjects(const uno::Reference<lang::XComponent>& xComponent)
{
    uno::Reference<text::XTextGraphicObjectsSupplier> xSupplier(xComponent, uno::UNO_QUERY_THROW);
    uno::Reference<container::XIndexAccess> xGraphics(xSupplier->getGraphicObjects(),
                                                      uno::UNO_QUERY_THROW);
    return xGraphics->getCount();
}

// HTML MathML import cases, grouped by topic with the basic case of each group
// first. Each row loads its HTML and checks the expectations it sets.
CPPUNIT_TEST_FIXTURE(HtmlImportMathTest, testHtmlMathImport)
{
    const std::vector<HtmlMathCase> aCases = {
        // Inline and display formulas

        // A display formula becomes a Math object in a centered paragraph of its own,
        // not in text mode.
        { .pName = "display formula",
          .aHtml = "<html><body><p>Before</p><div>"
                   "<math display=\"block\" xmlns=\"http://www.w3.org/1998/Math/MathML\">"
                   "<semantics><mrow>"
                   "<mi>x</mi><mo>=</mo><mfrac><mrow><mo>&#x2212;</mo><mi>b</mi><mo>&#xB1;</mo>"
                   "<msqrt>"
                   "<mrow><msup><mi>b</mi><mn>2</mn></msup><mo>&#x2212;</mo><mn>4</mn><mi>a</mi>"
                   "<mspace width=\"0.167em\"/><mi>c</mi></mrow></msqrt></mrow><mrow><mn>2</mn>"
                   "<mi>a</mi>"
                   "</mrow></mfrac></mrow><annotation encoding=\"TeX\">"
                   "x = \\frac{-b \\pm \\sqrt{b^2 - 4a\\,c}}{2a}</annotation></semantics></math>"
                   "</div>"
                   "<p>After</p></body></html>\n"_ostr,
          .nObjects = 1,
          .nParagraphs = 3,
          .bFormulaHasSqrtAndFrac = true,
          .nTextMode = 0,
          .aParagraphs
          = { { .nParagraph = 1, .pText = u"Before" },
              { .nParagraph = 2, .pText = u"", .nAdjust = style::ParagraphAdjust_CENTER },
              { .nParagraph = 3, .pText = u"After", .nAdjust = style::ParagraphAdjust_LEFT } } },

        // An inline formula without an explicit MathML namespace becomes a Math object
        // in text mode, inside the surrounding paragraph.
        // The paragraph text omits the embedded object's anchor character, so the
        // formula and its annotation leave only the two spaces around it.
        { .pName = "inline formula",
          .aHtml = OString(kInlineMathHtml),
          .nObjects = 1,
          .nStored = 1,
          .nParagraphs = 1,
          .pFormula = u"x+1",
          .nTextMode = 1,
          .aParagraphs = { { .nParagraph = 1, .pText = u"Before  after" } } },

        // Multiple direct children of <math>, as MathJax emits for x+y, should become
        // one horizontal row rather than separate lines.
        { .pName = "several children of math",
          .aHtml = "<html><body><p>so <math><mi>x</mi><mo>+</mo><mi>y</mi></math> holds</p></body>"
                   "</html>"_ostr,
          .eLoad = HtmlMathLoad::Paste,
          .nObjects = 1,
          .pFormula = u"x+y" },

        // A display formula should not use text mode even when new formulas default to
        // text mode.
        { .pName = "display formula with text mode default",
          .aHtml
          = "<html><body><p><math display=\"block\"><mi>x</mi></math></p></body></html>"_ostr,
          .eLoad = HtmlMathLoad::Paste,
          .eConfig = HtmlMathConfig::TextModeDefault,
          .nObjects = 1,
          .nTextMode = 0 },

        // Uppercase MathML attribute names should be matched case-insensitively.
        // mathvariant="normal" makes the single-letter identifier upright.
        { .pName = "uppercase attribute names",
          .aHtml = "<html><body><p><math><MI MATHVARIANT=\"normal\">x</MI></math></p>"
                   "</body></html>"_ostr,
          .eLoad = HtmlMathLoad::Paste,
          .nObjects = 1,
          .pFormula = u"nitalic x" },

        // Indentation and line breaks between MathML elements are ignored outside
        // preformatted text.
        { .pName = "pretty-printed formula",
          .aHtml = "<html><body><p><math>\n  <mrow>\n    <mi>x</mi>\n    <mo>+</mo>\n"
                   "    <mn>1</mn>\n  </mrow>\n</math></p></body></html>"_ostr,
          .eLoad = HtmlMathLoad::Paste,
          .nObjects = 1,
          .pFormula = u"x+1" },

        // A CDATA section inside a MathML identifier in <pre> becomes the identifier
        // text.
        { .pName = "CDATA in pre",
          .aHtml = "<html><body><pre><math><mi><![CDATA[x]]></mi></math></pre></body></html>"_ostr,
          .eLoad = HtmlMathLoad::Paste,
          .nObjects = 1,
          .pFormula = u"x" },

        // An HTML comment inside <math> in <pre> should be ignored rather than
        // breaking the formula.
        { .pName = "comment in pre",
          .aHtml = "<html><body><pre><math><!-- c --><mi>x</mi></math></pre></body></html>"_ostr,
          .eLoad = HtmlMathLoad::Paste,
          .nObjects = 1,
          .pFormula = u"x" },

        // An HTML comment in <pre> whose text looks like a <math> tag should not start
        // a formula.
        { .pName = "comment named math in pre",
          .aHtml = "<html><body><pre><!--m:math --></pre><p><math><mi>x</mi></math></p>"
                   "</body></html>"_ostr,
          .eLoad = HtmlMathLoad::Paste,
          .nObjects = 1,
          .pFormula = u"x" },

        // A self-closing processing instruction or declaration inside <math> should be
        // ignored and not close the formula early.
        { .pName = "processing instruction in math",
          .aHtml = "<html><body><p>A<math><mi>a</mi><?x/><mi>b</mi></math>B</p></body></html>"_ostr,
          .eLoad = HtmlMathLoad::Paste,
          .nObjects = 1,
          .pFormula = u"ab",
          .aParagraphs = { { .nParagraph = 1, .pText = u"AB" } } },
        { .pName = "declaration in math",
          .aHtml = "<html><body><p>A<math><mi>a</mi><!x/><mi>b</mi></math>B</p></body></html>"_ostr,
          .eLoad = HtmlMathLoad::Paste,
          .nObjects = 1,
          .pFormula = u"ab",
          .aParagraphs = { { .nParagraph = 1, .pText = u"AB" } } },

        // With unknown HTML tags imported as comments, <math> and its children should
        // still become a Math object with no comment fields.
        { .pName = "unknown tags imported as comments",
          .aHtml = OString(kInlineMathHtml),
          .eConfig = HtmlMathConfig::UnknownTagsAsFields,
          .nObjects = 1,
          .bNoTextFields = true },

        // A non-MathML or empty namespace declared on <math> is ignored in HTML, so
        // the formula should still load as a Math object.
        { .pName = "XHTML namespace",
          .aHtml = "<html><body><p>A<math xmlns=\"http://www.w3.org/1999/xhtml\"><mi>x</mi>"
                   "<mo>+</mo><mi>y</mi></math>B</p></body></html>"_ostr,
          .eLoad = HtmlMathLoad::Paste,
          .nObjects = 1,
          .pFormula = u"{ x + y }" },
        { .pName = "empty namespace",
          .aHtml = "<html><body><p>A<math xmlns=\"\"><mi>x</mi><mo>+</mo><mi>y</mi></math>"
                   "B</p></body></html>"_ostr,
          .eLoad = HtmlMathLoad::Paste,
          .nObjects = 1,
          .pFormula = u"{ x + y }" },
        { .pName = "mistyped namespace",
          .aHtml = "<html><body><p>A<math xmlns=\"http://www.w3.org/1998/Math/MathMl\"><mi>x</mi>"
                   "<mo>+</mo><mi>y</mi></math>B</p></body></html>"_ostr,
          .eLoad = HtmlMathLoad::Paste,
          .nObjects = 1,
          .pFormula = u"{ x + y }" },
        { .pName = "prefixed root",
          .aHtml = "<html><body><p>A<m:math xmlns:m=\"http://www.w3.org/1999/xhtml\"><m:mi>x"
                   "</m:mi></m:math>B</p></body></html>"_ostr,
          .eLoad = HtmlMathLoad::Paste,
          .nObjects = 1,
          .pFormula = u"x" },

        // Placement in the text

        // A display formula after text in the same paragraph should move into a
        // centered paragraph of its own.
        { .pName = "display formula after text",
          .aHtml = "<html><body><p>Before <math display=\"block\"><mi>x</mi></math></p>"
                   "<p>After</p></body></html>\n"_ostr,
          .nObjects = 1,
          .nParagraphs = 3,
          .aParagraphs
          = { { .nParagraph = 1, .pText = u"Before ", .nAdjust = style::ParagraphAdjust_LEFT },
              { .nParagraph = 2, .nAdjust = style::ParagraphAdjust_CENTER },
              { .nParagraph = 3, .pText = u"After", .nAdjust = style::ParagraphAdjust_LEFT } } },

        // A display formula between text in one paragraph should split it into three
        // paragraphs, with only the formula centered.
        { .pName = "display formula between text",
          .aHtml = "<html><body><p>A <math display=\"block\"><mi>x</mi></math> B</p></body>"
                   "</html>\n"_ostr,
          .nObjects = 1,
          .nParagraphs = 3,
          .aParagraphs
          = { { .nParagraph = 1, .pText = u"A ", .nAdjust = style::ParagraphAdjust_LEFT },
              { .nParagraph = 2, .pText = u"", .nAdjust = style::ParagraphAdjust_CENTER },
              { .nParagraph = 3, .pText = u"B", .nAdjust = style::ParagraphAdjust_LEFT } } },

        // An inline formula right after a display formula should start a new
        // left-aligned paragraph.
        { .pName = "inline formula after display formula",
          .aHtml = OString(kBlockThenInlineMathHtml),
          .nObjects = 2,
          .nParagraphs = 3,
          .aParagraphs = { { .nParagraph = 1, .nAdjust = style::ParagraphAdjust_LEFT },
                           { .nParagraph = 2, .nAdjust = style::ParagraphAdjust_CENTER },
                           { .nParagraph = 3, .nAdjust = style::ParagraphAdjust_LEFT } } },

        // Trailing whitespace after a display formula in a whitespace-preserving
        // paragraph should not create an extra blank paragraph.
        // Pasting into an empty document leaves an empty trailing 4th paragraph.
        { .pName = "trailing space after display formula",
          .aHtml = "<html><body><p xml:space=\"preserve\">A "
                   "<math display=\"block\"><mi>x</mi></math> </p><p>After</p></body></html>"_ostr,
          .eLoad = HtmlMathLoad::Paste,
          .nObjects = 1,
          .nParagraphs = 4,
          .aParagraphs = { { .nParagraph = 3, .pText = u"After" } } },
        { .pName = "trailing line feed after display formula",
          .aHtml = "<html><body><p xml:space=\"preserve\">A "
                   "<math display=\"block\"><mi>x</mi></math>\n</p><p>After</p></body></html>"_ostr,
          .eLoad = HtmlMathLoad::Paste,
          .nObjects = 1,
          .nParagraphs = 4,
          .aParagraphs = { { .nParagraph = 3, .pText = u"After" } } },

        // A display formula inside a right-aligned <div> should inherit the right
        // alignment rather than forcing centering.
        { .pName = "display formula in right-aligned div",
          .aHtml = "<html><body><div align=\"right\"><math display=\"block\"><mi>x</mi></math>"
                   "</div></body></html>"_ostr,
          .eLoad = HtmlMathLoad::Paste,
          .nObjects = 1,
          .aParagraphs = { { .nParagraph = 1, .nAdjust = style::ParagraphAdjust_RIGHT } } },

        // A display formula inside a floating <span> should stay in the frame without
        // splitting the surrounding paragraph.
        { .pName = "display formula in floating span",
          .aHtml = "<html><body><p>Main <span style=\"float:left;width:3cm\">"
                   "<math display=\"block\"><mi>x</mi></math></span>rest</p></body></html>\n"_ostr,
          .nObjects = 1,
          .nParagraphs = 1,
          .aParagraphs = { { .nParagraph = 1, .pText = u"Main rest" } } },

        // Text after a floating <span> following a display formula should start a new
        // left-aligned paragraph rather than joining the centered formula paragraph.
        { .pName = "floating span after display formula",
          .aHtml = "<html><body><p><math display=\"block\"><mi>x</mi></math>"
                   "<span style=\"float:left;width:3cm\">F</span>After</p></body></html>"_ostr,
          .eLoad = HtmlMathLoad::Paste,
          .nObjects = 1,
          .nParagraphs = 3,
          .aParagraphs
          = { { .nParagraph = 1, .nAdjust = style::ParagraphAdjust_CENTER },
              { .nParagraph = 2, .pText = u"After", .nAdjust = style::ParagraphAdjust_LEFT } } },

        // A floated or regular table with a comment-first cell after a display formula
        // should keep the cell intact and put text after a floated table on its own paragraph.
        { .pName = "floated table after display formula",
          .aHtml = "<html><body><p><math display=\"block\"><mi>x</mi></math>"
                   "<table align=\"left\"><tr><td><!-- c -->A</td></tr></table>After</p>"
                   "</body></html>"_ostr,
          .eLoad = HtmlMathLoad::Paste,
          .nObjects = 1,
          .nParagraphs = 3,
          .aParagraphs
          = { { .nParagraph = 1, .nAdjust = style::ParagraphAdjust_CENTER },
              { .nParagraph = 2, .pText = u"After", .nAdjust = style::ParagraphAdjust_LEFT } },
          .aCells = { { .pCell = "A1", .pText = u"A" } } },
        { .pName = "table with comment-first cell after display formula",
          .aHtml = "<html><body><p><math display=\"block\"><mi>x</mi></math>"
                   "<table><tr><td><!-- c -->A</td></tr></table></p></body></html>"_ostr,
          .eLoad = HtmlMathLoad::Paste,
          .nObjects = 1,
          .aCells = { { .pCell = "A1", .pText = u"A" } } },

        // Non-text inline content after a display formula should start a new
        // left-aligned paragraph instead of joining the centered formula paragraph.
        // The content is wrapped in <form> so form controls insert real controls.
        // Pasting into an empty document leaves an empty trailing 4th paragraph.
        // A floating frame is an embedded object of its own.
        // Form controls and a marquee are drawing objects and a field is text.
        { .pName = "nbsp after display formula",
          .aHtml = "<html><body><form><p><math display=\"block\"><mi>x</mi></math>&nbsp;</p>"
                   "<p>After</p></form></body></html>"_ostr,
          .eLoad = HtmlMathLoad::Paste,
          .nObjects = 1,
          .nParagraphs = 4,
          .aParagraphs = { { .nParagraph = 1, .nAdjust = style::ParagraphAdjust_CENTER },
                           { .nParagraph = 2, .nAdjust = style::ParagraphAdjust_LEFT },
                           { .nParagraph = 3, .pText = u"After" } } },
        { .pName = "shy after display formula",
          .aHtml = "<html><body><form><p><math display=\"block\"><mi>x</mi></math>&shy;</p>"
                   "<p>After</p></form></body></html>"_ostr,
          .eLoad = HtmlMathLoad::Paste,
          .nObjects = 1,
          .nParagraphs = 4,
          .aParagraphs = { { .nParagraph = 1, .nAdjust = style::ParagraphAdjust_CENTER },
                           { .nParagraph = 2, .nAdjust = style::ParagraphAdjust_LEFT },
                           { .nParagraph = 3, .pText = u"After" } } },
        { .pName = "cdata after display formula",
          .aHtml = "<html><body><form><p><math display=\"block\"><mi>x</mi></math><![CDATA[y]]></p>"
                   "<p>After</p></form></body></html>"_ostr,
          .eLoad = HtmlMathLoad::Paste,
          .nObjects = 1,
          .nParagraphs = 4,
          .aParagraphs = { { .nParagraph = 1, .nAdjust = style::ParagraphAdjust_CENTER },
                           { .nParagraph = 2, .nAdjust = style::ParagraphAdjust_LEFT },
                           { .nParagraph = 3, .pText = u"After" } } },
        { .pName = "iframe after display formula",
          .aHtml = "<html><body><form><p><math display=\"block\"><mi>x</mi></math><iframe "
                   "src=\"about:blank\"></iframe></p>"
                   "<p>After</p></form></body></html>"_ostr,
          .eLoad = HtmlMathLoad::Paste,
          .nObjects = 2,
          .nParagraphs = 4,
          .aParagraphs = { { .nParagraph = 1, .nAdjust = style::ParagraphAdjust_CENTER },
                           { .nParagraph = 2, .nAdjust = style::ParagraphAdjust_LEFT },
                           { .nParagraph = 3, .pText = u"After" } } },
        { .pName = "input after display formula",
          .aHtml = "<html><body><form><p><math display=\"block\"><mi>x</mi></math><input "
                   "type=\"text\"></p>"
                   "<p>After</p></form></body></html>"_ostr,
          .eLoad = HtmlMathLoad::Paste,
          .nObjects = 1,
          .nParagraphs = 4,
          .aParagraphs = { { .nParagraph = 1, .nAdjust = style::ParagraphAdjust_CENTER },
                           { .nParagraph = 2, .nAdjust = style::ParagraphAdjust_LEFT },
                           { .nParagraph = 3, .pText = u"After" } } },
        { .pName = "textarea after display formula",
          .aHtml = "<html><body><form><p><math "
                   "display=\"block\"><mi>x</mi></math><textarea>t</textarea></p>"
                   "<p>After</p></form></body></html>"_ostr,
          .eLoad = HtmlMathLoad::Paste,
          .nObjects = 1,
          .nParagraphs = 4,
          .aParagraphs = { { .nParagraph = 1, .nAdjust = style::ParagraphAdjust_CENTER },
                           { .nParagraph = 2, .nAdjust = style::ParagraphAdjust_LEFT },
                           { .nParagraph = 3, .pText = u"After" } } },
        { .pName = "select after display formula",
          .aHtml = "<html><body><form><p><math "
                   "display=\"block\"><mi>x</mi></math><select><option>a</option></select></p>"
                   "<p>After</p></form></body></html>"_ostr,
          .eLoad = HtmlMathLoad::Paste,
          .nObjects = 1,
          .nParagraphs = 4,
          .aParagraphs = { { .nParagraph = 1, .nAdjust = style::ParagraphAdjust_CENTER },
                           { .nParagraph = 2, .nAdjust = style::ParagraphAdjust_LEFT },
                           { .nParagraph = 3, .pText = u"After" } } },
        { .pName = "marquee after display formula",
          .aHtml
          = "<html><body><form><p><math display=\"block\"><mi>x</mi></math><marquee>m</marquee></p>"
            "<p>After</p></form></body></html>"_ostr,
          .eLoad = HtmlMathLoad::Paste,
          .nObjects = 1,
          .nParagraphs = 4,
          .aParagraphs = { { .nParagraph = 1, .nAdjust = style::ParagraphAdjust_CENTER },
                           { .nParagraph = 2, .nAdjust = style::ParagraphAdjust_LEFT },
                           { .nParagraph = 3, .pText = u"After" } } },
        { .pName = "sdfield after display formula",
          .aHtml = "<html><body><form><p><math display=\"block\"><mi>x</mi></math><sdfield "
                   "type=\"DATE\"></sdfield></p>"
                   "<p>After</p></form></body></html>"_ostr,
          .eLoad = HtmlMathLoad::Paste,
          .nObjects = 1,
          .nParagraphs = 4,
          .aParagraphs = { { .nParagraph = 1, .nAdjust = style::ParagraphAdjust_CENTER },
                           { .nParagraph = 2, .nAdjust = style::ParagraphAdjust_LEFT },
                           { .nParagraph = 3, .pText = u"After" } } },

        // Lists, tables and captions

        // A display formula inside a list item should keep the formula and trailing
        // text unnumbered so the list count stays unchanged.
        { .pName = "display formula in list item",
          .aHtml = "<html><body><ul><li>T <math display=\"block\"><mi>x</mi></math> U</li>"
                   "<li>V</li></ul></body></html>\n"_ostr,
          .nObjects = 1,
          .eExtra = HtmlMathExtra::DisplayInListItem },

        // A formula inside a table cell should become a Math object anchored as a
        // character with the Formula frame style.
        { .pName = "formula in table cell",
          .aHtml = OString(kTableListMathHtml),
          .nObjects = 2,
          .nStored = 2,
          .eExtra = HtmlMathExtra::FormulaInTableCell },

        // A formula with an undeclared namespace prefix in a list item should become a
        // Math object and keep the item numbered.
        { .pName = "formula in list item",
          .aHtml = OString(kTableListMathHtml),
          .nObjects = 2,
          .eExtra = HtmlMathExtra::FormulaInListItem },

        // A formula inside a table caption should become a Math object.
        { .pName = "formula in table caption",
          .aHtml = "<html><body><table><tr><td>c</td></tr>"
                   "<caption><math><mi>x</mi></math></caption></table></body></html>\n"_ostr,
          .nObjects = 1,
          .pFormula = u"x" },

        // A table caption that ends while a <select> is open should create no table.
        { .pName = "caption ending with open select",
          .aHtml = "<html><body><form><table><caption><select><option>a</caption>"
                   "<tr><td>c</td></tr></table></form></body></html>\n"_ostr,
          .nTables = 0 },

        // Elements and attributes

        // A formula containing every supported MathML element plus an ignored
        // <annotation-xml> should load as a Math object.
        { .pName = "all supported elements",
          .aHtml = "<html><body><p><math><semantics><mrow>"
                   "<maction selection=\"1\"><mi>a</mi></maction><maligngroup/>"
                   "<mfenced><mi>d</mi></mfenced><mfrac><mi>e</mi><mi>f</mi></mfrac>"
                   "<mmultiscripts><mi>g</mi><mi>h</mi><none/><mprescripts/><mi>i</mi><none/>"
                   "</mmultiscripts><mn>1</mn><mo>+</mo><mover><mi>j</mi><mi>x</mi></mover>"
                   "<mpadded><mi>k</mi></mpadded><mphantom><mi>l</mi></mphantom>"
                   "<mroot><mi>m</mi><mn>3</mn></mroot><mspace width=\"1em\"/>"
                   "<msqrt><mi>n</mi></msqrt><mstyle><mi>o</mi></mstyle>"
                   "<msub><mi>p</mi><mn>1</mn></msub><msubsup><mi>q</mi><mn>1</mn><mn>2</mn>"
                   "</msubsup>"
                   "<msup><mi>r</mi><mn>2</mn></msup>"
                   "<mtable><mtr><mtd><mi>t</mi></mtd></mtr><mtr><mtd><mi>u</mi></mtd></mtr>"
                   "</mtable>"
                   "<mtext>v</mtext><munder><mi>w</mi><mn>0</mn></munder>"
                   "<munderover><mi>y</mi><mn>0</mn><mn>1</mn></munderover></mrow>"
                   "<annotation encoding=\"TeX\">T</annotation>"
                   "<annotation-xml encoding=\"MathML-Content\"><ci>z</ci></annotation-xml>"
                   "</semantics></math></p></body></html>"_ostr,
          .eLoad = HtmlMathLoad::Paste,
          .nObjects = 1 },

        // Empty <math> elements and those with only empty rows or non-TeX annotations
        // should create no Math object, while <mspace> loads and TeX-only falls back to TeX.
        { .pName = "empty math with end tag",
          .aHtml = "<html><body><p>A<math></math>B</p></body></html>"_ostr,
          .eLoad = HtmlMathLoad::Paste,
          .nObjects = 0,
          .aParagraphs = { { .nParagraph = 1, .pText = u"AB" } } },
        { .pName = "self-closing math",
          .aHtml = "<html><body><p>A<math/>B</p></body></html>"_ostr,
          .eLoad = HtmlMathLoad::Paste,
          .nObjects = 0,
          .aParagraphs = { { .nParagraph = 1, .pText = u"AB" } } },
        { .pName = "math with white space",
          .aHtml = "<html><body><p>A<math> </math>B</p></body></html>"_ostr,
          .eLoad = HtmlMathLoad::Paste,
          .nObjects = 0,
          .aParagraphs = { { .nParagraph = 1, .pText = u"AB" } } },
        { .pName = "math with mspace",
          .aHtml = "<html><body><p>A<math><mspace width=\"1em\"/></math>B</p></body></html>"_ostr,
          .eLoad = HtmlMathLoad::Paste,
          .nObjects = 1,
          .aParagraphs = { { .nParagraph = 1, .pText = u"AB" } } },
        { .pName = "TeX annotation only",
          .aHtml = "<html><body><p><math><semantics><annotation encoding=\"application/x-tex\">"
                   "x^2</annotation></semantics></math></p></body></html>"_ostr,
          .eLoad = HtmlMathLoad::Paste,
          .nObjects = 0,
          .aParagraphs = { { .nParagraph = 1, .pText = u"x^2" } } },
        { .pName = "math with empty rows",
          .aHtml
          = "<html><body><p>A<math><mrow><mrow></mrow></mrow></math>B</p></body></html>"_ostr,
          .eLoad = HtmlMathLoad::Paste,
          .nObjects = 0,
          .aParagraphs = { { .nParagraph = 1, .pText = u"AB" } } },
        { .pName = "StarMath annotation only",
          .aHtml = "<html><body><p>A<math><semantics><annotation encoding=\"StarMath 5.0\">a"
                   "</annotation></semantics></math>B</p></body></html>"_ostr,
          .eLoad = HtmlMathLoad::Paste,
          .nObjects = 0,
          .aParagraphs = { { .nParagraph = 1, .pText = u"AB" } } },

        // Annotation fallbacks

        // Annotations with their own namespace, undeclared prefixes, malformed content or
        // deep nesting should not prevent the formula from loading as a Math object.
        { .pName = "annotation without the root's prefix",
          .aHtml = "<html><body><p><m:math><m:semantics><m:mi>x</m:mi><annotation encoding=\"TeX\">"
                   "x</annotation></m:semantics></m:math></p></body></html>"_ostr,
          .eLoad = HtmlMathLoad::Paste,
          .nObjects = 1,
          .pFormula = u"x" },
        { .pName = "xmlns on annotation-xml",
          .aHtml = "<html><body><p><math><semantics><mi>x</mi><annotation-xml "
                   "encoding=\"MathML-Content\" "
                   "xmlns=\"http://www.w3.org/1998/Math/MathML\"><ci>x</ci></annotation-xml>"
                   "</semantics></math></p></body></html>"_ostr,
          .eLoad = HtmlMathLoad::Paste,
          .nObjects = 1,
          .pFormula = u"x" },
        { .pName = "undeclared element prefix in annotation-xml",
          .aHtml = "<html><body><p><math><semantics><mi>x</mi><annotation-xml "
                   "encoding=\"image/svg+xml\"><svg:rect/></annotation-xml></semantics></math>"
                   "</p></body></html>"_ostr,
          .eLoad = HtmlMathLoad::Paste,
          .nObjects = 1,
          .pFormula = u"x" },
        { .pName = "undeclared attribute prefix in annotation-xml",
          .aHtml = "<html><body><p><math><semantics><mi>x</mi><annotation-xml "
                   "encoding=\"text/html\"><a xlink:href=\"#\">y</a></annotation-xml></semantics>"
                   "</math></p></body></html>"_ostr,
          .eLoad = HtmlMathLoad::Paste,
          .nObjects = 1,
          .pFormula = u"x" },
        { .pName = "duplicate attribute in annotation-xml",
          .aHtml = "<html><body><p><math><semantics><mi>x</mi><annotation-xml "
                   "encoding=\"text/html\"><span class=\"a\" class=\"b\">y</span></annotation-xml>"
                   "</semantics></math></p></body></html>"_ostr,
          .eLoad = HtmlMathLoad::Paste,
          .nObjects = 1,
          .pFormula = u"x" },
        { .pName = "misnested html in annotation-xml",
          .aHtml = "<html><body><p><math><semantics><mi>x</mi><annotation-xml "
                   "encoding=\"text/html\"><p><b>y</p></annotation-xml></semantics></math></p>"
                   "</body></html>"_ostr,
          .eLoad = HtmlMathLoad::Paste,
          .nObjects = 1,
          .pFormula = u"x" },
        { .pName = "unclosed annotation closed by semantics",
          .aHtml = "<html><body><p><math><semantics><mi>x</mi><annotation-xml "
                   "encoding=\"text/html\"><p>y</semantics></math></p></body></html>"_ostr,
          .eLoad = HtmlMathLoad::Paste,
          .nObjects = 1,
          .pFormula = u"x" },
        { .pName = "self-closing annotation",
          .aHtml = "<html><body><p><math><semantics><mi>x</mi><annotation encoding=\"TeX\" "
                   "a<b=\"1\"/></semantics></math></p></body></html>"_ostr,
          .eLoad = HtmlMathLoad::Paste,
          .nObjects = 1,
          .pFormula = u"x" },
        { .pName = "untracked depth in annotation-xml",
          .aHtml = repeatHtml("<html><body><p><math><semantics><mi>x</mi>"
                              "<annotation-xml encoding=\"MathML-Content\">",
                              260, "<svg:apply>", "<svg:ci/>", "</svg:apply>",
                              "</annotation-xml></semantics></math></p></body></html>"),
          .eLoad = HtmlMathLoad::Paste,
          .nObjects = 1,
          .pFormula = u"x" },

        // HTML tags such as <span> inside an HTML or XHTML <annotation-xml> should not
        // end the formula early.
        { .pName = "span in HTML annotation-xml",
          .aHtml = "<html><body><p>A<math><semantics><mrow><mi>x</mi><mo>+</mo><mn>1</mn></mrow>"
                   "<annotation-xml encoding=\"text/html\"><span>y</span></annotation-xml>"
                   "</semantics></math>B</p></body></html>"_ostr,
          .eLoad = HtmlMathLoad::Paste,
          .nObjects = 1,
          .pFormula = u"x+1",
          .aParagraphs = { { .nParagraph = 1, .pText = u"AB" } } },
        { .pName = "span in XHTML annotation-xml",
          .aHtml = "<html><body><p>A<math><semantics><mrow><mi>x</mi><mo>+</mo><mn>1</mn></mrow>"
                   "<annotation-xml encoding=\"application/xhtml+xml\"><span>y</span>"
                   "</annotation-xml></semantics></math>B</p></body></html>"_ostr,
          .eLoad = HtmlMathLoad::Paste,
          .nObjects = 1,
          .pFormula = u"x+1",
          .aParagraphs = { { .nParagraph = 1, .pText = u"AB" } } },

        // A StarMath annotation should not override the MathML presentation content.
        { .pName = "StarMath 5.0 annotation",
          .aHtml = "<html><body><p><math><semantics><mrow><mn>2</mn><mo>+</mo><mn>2</mn><mo>=</mo>"
                   "<mn>4</mn></mrow><annotation encoding=\"StarMath 5.0\">2+2=5</annotation>"
                   "</semantics></math></p></body></html>"_ostr,
          .eLoad = HtmlMathLoad::Paste,
          .nObjects = 1,
          .pFormula = u"2+2=4" },
        { .pName = "StarMath 6 annotation",
          .aHtml = "<html><body><p><math><semantics><mrow><mn>2</mn><mo>+</mo><mn>2</mn><mo>=</mo>"
                   "<mn>4</mn></mrow><annotation encoding=\"StarMath 6\">2+2=5</annotation>"
                   "</semantics></math></p></body></html>"_ostr,
          .eLoad = HtmlMathLoad::Paste,
          .nObjects = 1,
          .pFormula = u"2+2=4" },

        // A <% %> server tag inside a TeX annotation should be ignored so the formula
        // still loads as a Math object.
        { .pName = "server tag in TeX annotation",
          .aHtml = "<html><body><p><math><mi>x</mi><annotation encoding=\"TeX\">x<% y %>"
                   "</annotation></math></p></body></html>"_ostr,
          .eLoad = HtmlMathLoad::Paste,
          .nObjects = 1,
          .pFormula = u"x" },

        // A closing </math> of a nested <math> element should not end the outer
        // formula before its TeX annotation.
        // Embedded objects are disabled so the TeX fallback is used.
        { .pName = "nested math before TeX annotation",
          .aHtml = "<html><body><p><math><semantics><mi>a</mi><math><mi>b</mi></math>"
                   "<mi>c</mi><annotation encoding=\"TeX\">t</annotation></semantics>"
                   "</math></p></body></html>"_ostr,
          .eLoad = HtmlMathLoad::Paste,
          .eConfig = HtmlMathConfig::NoActiveContent,
          .aParagraphs = { { .nParagraph = 1, .pText = u"t" } } },

        // A malformed formula with a TeX annotation should fall back to the TeX text
        // and leave nothing in document storage.
        { .pName = "malformed formula with TeX annotation",
          .aHtml = "<html><body><p><math><mfrac a<b=\"1\"><mi>a</mi><mi>b</mi></mfrac>"
                   "<annotation encoding=\"TeX\">\\frac{a}{b}</annotation></math></p>"
                   "</body></html>\n"_ostr,
          .nObjects = 0,
          .nStored = 0,
          .aParagraphs = { { .nParagraph = 1, .pText = u"\\frac{a}{b}" } } },

        // A malformed formula with a LaTeX or application/x-latex annotation should
        // fall back to that annotation text.
        { .pName = "malformed formula with LaTeX annotation",
          .aHtml = "<html><body><p><math><mfrac><mi>a</mi><annotation encoding=\"LaTeX\">"
                   "\\frac{a}{b}</annotation></math></p></body></html>"_ostr,
          .eLoad = HtmlMathLoad::Paste,
          .nObjects = 0,
          .aParagraphs = { { .nParagraph = 1, .pText = u"\\frac{a}{b}" } } },
        { .pName = "malformed formula with application/x-latex annotation",
          .aHtml = "<html><body><p><math><mfrac><mi>a</mi>"
                   "<annotation encoding=\"application/x-latex\">\\frac{a}{b}</annotation></math>"
                   "</p></body></html>"_ostr,
          .eLoad = HtmlMathLoad::Paste,
          .nObjects = 0,
          .aParagraphs = { { .nParagraph = 1, .pText = u"\\frac{a}{b}" } } },

        // A malformed formula without a TeX annotation should fall back to its own
        // text and drop non-TeX annotations.
        { .pName = "malformed formula without TeX annotation",
          .aHtml = "<html><body><p><math><mfrac a<b=\"1\"><mi>a</mi><mi>b</mi></mfrac>"
                   "<annotation encoding=\"StarMath 5.0\">a over b</annotation></math></p>"
                   "</body></html>\n"_ostr,
          .nObjects = 0,
          .aParagraphs = { { .nParagraph = 1, .pText = u"ab" } } },

        // Multiple TeX annotations on one formula should be joined with a space on
        // fallback.
        { .pName = "two TeX annotations",
          .aHtml = "<html><body><p>A<math><semantics><mi>x</mi><annotation encoding=\"TeX\">x"
                   "</annotation><annotation encoding=\"application/x-tex\">y</annotation>"
                   "</semantics></math>B</p></body></html>"_ostr,
          .eLoad = HtmlMathLoad::Paste,
          .eConfig = HtmlMathConfig::NoActiveContent,
          .aParagraphs = { { .nParagraph = 1, .pText = u"Ax yB" } } },

        // Fallback text from a formula should resolve entities, keep CDATA, drop
        // comments and turn a form feed into a space.
        { .pName = "fallback text tokens",
          .aHtml = "<html><body><p><math><mi>a&nbsp;b&shy;c<!-- x --></mi>"
                   "<mtext><![CDATA[d]]></mtext><mi>e\f"
                   "f</mi></math></p></body></html>"_ostr,
          .eLoad = HtmlMathLoad::Paste,
          .eConfig = HtmlMathConfig::NoActiveContent,
          .aParagraphs = { { .nParagraph = 1, .pText = u"a\u00A0b\u00ADcde f" } } },

        // A formula without a TeX annotation should fall back to its alttext, which keeps
        // the fraction that the joined element text loses.
        { .pName = "alttext on fallback",
          .aHtml = "<html><body><p>A<math alttext=\"a/b\"><mfrac><mi>a</mi><mi>b</mi></mfrac>"
                   "</math>B</p></body></html>"_ostr,
          .eLoad = HtmlMathLoad::Paste,
          .eConfig = HtmlMathConfig::NoActiveContent,
          .aParagraphs = { { .nParagraph = 1, .pText = u"Aa/bB" } } },

        // Line breaks inside alttext should become spaces and not join the words around them.
        { .pName = "line breaks in alttext",
          .aHtml = "<html><body><p>A<math alttext=\"\\alpha\nx\r\ny\"><mi>z</mi></math>B</p>"
                   "</body></html>"_ostr,
          .eLoad = HtmlMathLoad::Paste,
          .eConfig = HtmlMathConfig::NoActiveContent,
          .aParagraphs = { { .nParagraph = 1, .pText = u"A\\alpha x yB" } } },

        // A <script> element inside a TeX annotation should not leak its script source
        // into the fallback text.
        { .pName = "script in TeX annotation",
          .aHtml = "<html><body><p>A<math><mi>x</mi><annotation encoding=\"TeX\">T<script>var z;"
                   "</script></annotation></math>B</p></body></html>"_ostr,
          .eLoad = HtmlMathLoad::Paste,
          .eConfig = HtmlMathConfig::NoActiveContent,
          .aParagraphs = { { .nParagraph = 1, .pText = u"ATB" } } },

        // Character references

        // HTML5 named character references inside <math> should decode to their
        // characters and import as Math objects.
        { .pName = "InvisibleTimes",
          .aHtml = "<html><body><p><math><mrow><mi>a</mi><mo>&InvisibleTimes;</mo><mi>b</mi>"
                   "</mrow></math></p></body></html>"_ostr,
          .eLoad = HtmlMathLoad::Paste,
          .nObjects = 1,
          .pFormula = u"a\u2062b" },
        { .pName = "leftarrow operator",
          .aHtml = "<html><body><p><math><mrow><mi>a</mi><mo>&leftarrow;</mo><mi>b</mi></mrow>"
                   "</math></p></body></html>"_ostr,
          .eLoad = HtmlMathLoad::Paste,
          .nObjects = 1,
          .pFormula = u"aleftarrowb" },
        { .pName = "leftarrow text",
          .aHtml = "<html><body><p><math><mtext>&leftarrow;</mtext></math></p></body></html>"_ostr,
          .eLoad = HtmlMathLoad::Paste,
          .nObjects = 1,
          .pFormula = u"\"\u2190\"" },
        { .pName = "subsetneq",
          .aHtml = "<html><body><p><math><mrow><mi>A</mi><mo>&subsetneq;</mo><mi>B</mi></mrow>"
                   "</math></p></body></html>"_ostr,
          .eLoad = HtmlMathLoad::Paste,
          .nObjects = 1,
          .pFormula = u"A\u228AB" },
        { .pName = "supplementary and combining",
          .aHtml = "<html><body><p><math><mtext>&Afr;&NotEqualTilde;</mtext></math></p></body>"
                   "</html>"_ostr,
          .eLoad = HtmlMathLoad::Paste,
          .nObjects = 1,
          .pFormula = u"\"\U0001D504\u2242\u0338\"" },

        // Escaped entity names inside <mtext> should stay literal text rather than
        // decoding to characters.
        { .pName = "escaped lt",
          .aHtml = "<html><body><p><math><mtext>&amp;lt;</mtext></math></p></body></html>"_ostr,
          .eLoad = HtmlMathLoad::Paste,
          .nObjects = 1,
          .pFormula = u"\"&lt;\"" },
        { .pName = "escaped leftarrow",
          .aHtml = "<html><body><p><math><mtext>&amp;leftarrow;</mtext></math></p></body>"
                   "</html>"_ostr,
          .eLoad = HtmlMathLoad::Paste,
          .nObjects = 1,
          .pFormula = u"\"&leftarrow;\"" },
        { .pName = "escaped unknown name",
          .aHtml = "<html><body><p><math><mtext>&amp;foo;</mtext></math></p></body></html>"_ostr,
          .eLoad = HtmlMathLoad::Paste,
          .nObjects = 1,
          .pFormula = u"\"&foo;\"" },

        // An HTML5 named character reference in ordinary HTML text outside <math>
        // should decode to its Unicode character.
        { .pName = "named character reference outside math",
          .aHtml = "<html><body><p>A&leftarrow;B</p></body></html>"_ostr,
          .eLoad = HtmlMathLoad::Paste,
          .nObjects = 0,
          .aParagraphs = { { .nParagraph = 1, .pText = u"A\u2190B" } } },

        // Error cases: duplicate attributes

        // Duplicate attributes should keep the first value, as in HTML, and the formula
        // should still load as a Math object.
        { .pName = "duplicate attribute, same case",
          .aHtml = "<html><body><p>A<math><mi mathvariant=\"normal\" mathvariant=\"bold\">x</mi>"
                   "</math>B</p></body></html>"_ostr,
          .eLoad = HtmlMathLoad::Paste,
          .nObjects = 1,
          .pFormula = u"nitalic x" },
        { .pName = "duplicate attribute, other case",
          .aHtml = "<html><body><p>A<math><mi MATHVARIANT=\"normal\" mathvariant=\"bold\">x</mi>"
                   "</math>B</p></body></html>"_ostr,
          .eLoad = HtmlMathLoad::Paste,
          .nObjects = 1,
          .pFormula = u"nitalic x" },

        // Error cases: unclosed elements and stray end tags

        // An end tag that closes an ancestor element should close any open child
        // elements so the formula still loads as a Math object.
        { .pName = "unclosed mi at math end",
          .aHtml = "<html><body><p>A<math><mi>x</math>B</p></body></html>"_ostr,
          .eLoad = HtmlMathLoad::Paste,
          .nObjects = 1,
          .pFormula = u"x" },
        { .pName = "unclosed mi at mrow end",
          .aHtml = "<html><body><p>A<math><mrow><mi>a</mi><mo>+</mo><mi>b</mrow><mo>=</mo>"
                   "<mi>c</mi></math>B</p></body></html>"_ostr,
          .eLoad = HtmlMathLoad::Paste,
          .nObjects = 1,
          .pFormula = u"a+b=c" },
        { .pName = "several levels closed at once",
          .aHtml = "<html><body><p>A<math><mrow><mfrac><mi>a</mi><mi>b</mrow></math>B</p></body>"
                   "</html>"_ostr,
          .eLoad = HtmlMathLoad::Paste,
          .nObjects = 1,
          .pFormula = u"frac a b" },
        { .pName = "prefixed ancestor end tag",
          .aHtml = "<html><body><p>A<m:math><m:mrow><m:mi>x</m:math>B</p></body></html>"_ostr,
          .eLoad = HtmlMathLoad::Paste,
          .nObjects = 1,
          .pFormula = u"x" },

        // A </math> end tag with another prefix than its <math> should end the formula as
        // text without leaving an unknown-tag field.
        { .pName = "mismatched root end tag",
          .aHtml = "<html><body><p>A<math><mi>x</mi></m:math>B</p></body></html>"_ostr,
          .eLoad = HtmlMathLoad::Paste,
          .eConfig = HtmlMathConfig::UnknownTagsAsFields,
          .nObjects = 0,
          .bNoTextFields = true,
          .aParagraphs = { { .nParagraph = 1, .pText = u"AxB" } } },

        // An unclosed <math> element at the end of the document should fall back to
        // its text, with no Math object created.
        { .pName = "unclosed math at end",
          .aHtml = "<html><body><p>Before <math><mi>a</mi><mo>+</mo><mi>b</mi>"_ostr,
          .nObjects = 0,
          .aParagraphs = { { .nParagraph = 1, .pText = u"Before a+b" } } },

        // An unclosed <math> inside a paragraph should end at </p> and fall back to
        // text, leaving the following paragraphs and heading intact.
        { .pName = "unclosed math in paragraph",
          .aHtml
          = "<html><body><p>a <math><mi>x</mi></p>b<h1>T</h1><p>rest</p></body></html>\n"_ostr,
          .nObjects = 0,
          .nParagraphs = 4,
          .aParagraphs = { { .nParagraph = 1, .pText = u"a x" },
                           { .nParagraph = 2, .pText = u"b" },
                           { .nParagraph = 3, .pText = u"T", .pStyle = u"Heading 1" },
                           { .nParagraph = 4, .pText = u"rest" } } },

        // An unclosed <math> with alttext should keep its collected text, which can hold
        // content that follows the formula.
        { .pName = "unclosed math with alttext",
          .aHtml = "<html><body><p>A<math alttext=\"x\"><mi>y</mi></p><p>rest</p></body>"
                   "</html>"_ostr,
          .eLoad = HtmlMathLoad::Paste,
          .nObjects = 0,
          .aParagraphs
          = { { .nParagraph = 1, .pText = u"Ay" }, { .nParagraph = 2, .pText = u"rest" } } },

        // Text after a closed TeX annotation in an unclosed <math> should not be lost.
        { .pName = "text after TeX annotation in unclosed math",
          .aHtml = "<html><body><p>Let <math><semantics><mi>x</mi>"
                   "<annotation encoding=\"application/x-tex\">x</annotation></semantics>"
                   " be a real number.</p><p>Next</p></body></html>"_ostr,
          .eLoad = HtmlMathLoad::Paste,
          .nObjects = 0,
          .aParagraphs = { { .nParagraph = 1, .pText = u"Let x be a real number." },
                           { .nParagraph = 2, .pText = u"Next" } } },

        // A <p> start tag inside an unclosed <math> should end the formula as text and
        // start a new paragraph.
        { .pName = "unclosed math before p start tag",
          .aHtml = "<html><body><div>a <math><mi>x</mi><p>rest</p></div></body></html>\n"_ostr,
          .nObjects = 0,
          .aParagraphs
          = { { .nParagraph = 1, .pText = u"a x" }, { .nParagraph = 2, .pText = u"rest" } } },

        // An unclosed <math> in a table cell should end at the closing </td>, leaving
        // its text in the cell while the other cells and trailing text import normally.
        { .pName = "unclosed math in table cell",
          .aHtml = "<html><body><table><tr><td><math><mi>x</mi></math></td>"
                   "<td><math><mi>a</mi></td><td>b</td></tr></table>"
                   "<p>After</p></body></html>\n"_ostr,
          .nObjects = 1,
          .aParagraphs = { { .nParagraph = -1, .pText = u"After" } },
          .aCells = { { .pCell = "B1", .pText = u"a" }, { .pCell = "C1", .pText = u"b" } } },

        // A closing </td> while an <mi> is still open should end the formula and leave
        // its text in the cell without consuming later cells or text.
        { .pName = "unclosed mi in table cell",
          .aHtml = "<html><body><table><tr><td><math><mi>a</td><td>b</td></tr></table>"
                   "<p>After</p></body></html>\n"_ostr,
          .nObjects = 0,
          .nCells = 2,
          .aParagraphs = { { .nParagraph = -1, .pText = u"After" } },
          .aCells = { { .pCell = "A1", .pText = u"a" }, { .pCell = "B1", .pText = u"b" } } },

        // A closing </td> while a TeX annotation is still open should end the formula
        // and leave the annotation text in the cell.
        { .pName = "unclosed annotation in table cell",
          .aHtml = "<html><body><table><tr><td><math><mi>x</mi>"
                   "<annotation encoding=\"TeX\">T</td><td>b</td></tr></table>"
                   "<p>After</p></body></html>\n"_ostr,
          .nObjects = 0,
          .nCells = 2,
          .aParagraphs = { { .nParagraph = -1, .pText = u"After" } },
          .aCells = { { .pCell = "A1", .pText = u"T" }, { .pCell = "B1", .pText = u"b" } } },

        // Closing table tags while an <mi> is open should end the formula as text in
        // the first cell, with no unknown-tag fields created.
        { .pName = "th end tag in unclosed mi",
          .aHtml = "<html><body><table><tr><th><math><mi>a</th><th>b</th></tr></table></body>"
                   "</html>"_ostr,
          .eLoad = HtmlMathLoad::Paste,
          .eConfig = HtmlMathConfig::UnknownTagsAsFields,
          .nObjects = 0,
          .nTables = 1,
          .bNoTextFields = true,
          .aCells = { { .pCell = "A1", .pText = u"a" } } },
        { .pName = "tr end tag in unclosed mi",
          .aHtml = "<html><body><table><tr><td><math><mi>a</tr><tr><td>b</td></tr></table></body>"
                   "</html>"_ostr,
          .eLoad = HtmlMathLoad::Paste,
          .eConfig = HtmlMathConfig::UnknownTagsAsFields,
          .nObjects = 0,
          .nTables = 1,
          .bNoTextFields = true,
          .aCells = { { .pCell = "A1", .pText = u"a" } } },
        { .pName = "table end tag in unclosed mi",
          .aHtml = "<html><body><table><tr><td><math><mi>a</table><p>b</p></body></html>"_ostr,
          .eLoad = HtmlMathLoad::Paste,
          .eConfig = HtmlMathConfig::UnknownTagsAsFields,
          .nObjects = 0,
          .nTables = 1,
          .bNoTextFields = true,
          .aCells = { { .pCell = "A1", .pText = u"a" } } },

        // An unclosed <math> in a table cell should end before a later cell or row
        // start tag when end tags are omitted.
        { .pName = "unclosed math before cell start tag",
          .aHtml = "<html><body><table><tr><td><math><mi>x</mi><td>b<tr><td>c</table></body>"
                   "</html>"_ostr,
          .eLoad = HtmlMathLoad::Paste,
          .nObjects = 0,
          .aCells = { { .pCell = "A1", .pText = u"x" },
                      { .pCell = "B1", .pText = u"b" },
                      { .pCell = "A2", .pText = u"c" } } },

        // A truncated <math> inside a table cell or caption at end of input should
        // flush its fallback text into that cell or caption rather than after the table.
        { .pName = "truncated math in table cell",
          .aHtml = "<html><body><table><tr><td><math><mi>x</mi>"_ostr,
          .eLoad = HtmlMathLoad::Paste,
          .nObjects = 0,
          .aCells = { { .pCell = "A1", .pText = u"x" } } },
        { .pName = "truncated math in caption",
          .aHtml = "<html><body><table><tr><td>a</td></tr><caption><math><mi>x</mi>"_ostr,
          .eLoad = HtmlMathLoad::Paste,
          .nObjects = 0,
          .eExtra = HtmlMathExtra::CaptionBeforeTable,
          .pCaptionText = u"x" },

        // A closing </caption> inside an unclosed <math> should end the formula and
        // leave its text in the caption paragraph before the table.
        { .pName = "caption end tag in formula",
          .aHtml = "<html><body><table><tr><td>c</td></tr>"
                   "<caption><math><mi>a</mi></caption></math></table></body></html>\n"_ostr,
          .nObjects = 0,
          .eExtra = HtmlMathExtra::CaptionBeforeTable,
          .pCaptionText = u"a" },

        // A <p> start tag inside an unclosed <annotation> or non-HTML <annotation-xml>
        // should end the formula as text so following paragraphs stay separate.
        { .pName = "p start tag in unclosed annotation",
          .aHtml = "<html><body><p>a <math><semantics><mi>x</mi>"
                   "<annotation encoding=\"application/x-maple\">x\n"
                   "<p>Second paragraph</p><p>Third paragraph</p></body></html>"_ostr,
          .eLoad = HtmlMathLoad::Paste,
          .nObjects = 0,
          .nParagraphs = 4,
          .aParagraphs = { { .nParagraph = 1, .pText = u"a x x" },
                           { .nParagraph = 2, .pText = u"Second paragraph" },
                           { .nParagraph = 3, .pText = u"Third paragraph" } } },
        { .pName = "p start tag in unclosed non-HTML annotation-xml",
          .aHtml = "<html><body><p>a <math><semantics><mi>x</mi>"
                   "<annotation-xml encoding=\"MathML-Content\">x\n"
                   "<p>Second paragraph</p><p>Third paragraph</p></body></html>"_ostr,
          .eLoad = HtmlMathLoad::Paste,
          .nObjects = 0,
          .nParagraphs = 4,
          .aParagraphs = { { .nParagraph = 1, .pText = u"a x x" },
                           { .nParagraph = 2, .pText = u"Second paragraph" },
                           { .nParagraph = 3, .pText = u"Third paragraph" } } },

        // An unmatched block end tag inside an unclosed MathML text element should end
        // the formula as text so following paragraphs and headings import normally.
        { .pName = "unmatched p end tag in mtext",
          .aHtml = "<html><body><p>a <math><mtext>b</p><p>c</p><h1>T</h1><p>rest</p></body>"
                   "</html>"_ostr,
          .eLoad = HtmlMathLoad::Paste,
          .nObjects = 0,
          .nParagraphs = 5,
          .aParagraphs = { { .nParagraph = 1, .pText = u"a b" },
                           { .nParagraph = 2, .pText = u"c" },
                           { .nParagraph = 3, .pText = u"T", .pStyle = u"Heading 1" },
                           { .nParagraph = 4, .pText = u"rest" } } },
        { .pName = "p in unclosed mi closed by div",
          .aHtml = "<html><body><div><p>a <math><mi>x<p>y</p></div><p>After</p></body></html>"_ostr,
          .eLoad = HtmlMathLoad::Paste,
          .nObjects = 0,
          .nParagraphs = 3,
          .aParagraphs
          = { { .nParagraph = 1, .pText = u"a xy" }, { .nParagraph = 2, .pText = u"After" } } },
        { .pName = "unmatched pre end tag in mi",
          .aHtml = "<html><body><pre>a <math><mi>x</pre><p>After</p></body></html>"_ostr,
          .eLoad = HtmlMathLoad::Paste,
          .nObjects = 0,
          .aParagraphs
          = { { .nParagraph = 1, .pText = u"a x" }, { .nParagraph = 2, .pText = u"After" } } },

        // A stray end tag inside <mtext> should be ignored and not end the formula
        // before its TeX annotation.
        { .pName = "stray end tag in mtext",
          .aHtml = "<html><body><p><math><mtext>a</b>b</mtext>"
                   "<annotation encoding=\"TeX\">T</annotation></math></p></body></html>"_ostr,
          .eLoad = HtmlMathLoad::Paste,
          .eConfig = HtmlMathConfig::NoActiveContent,
          .aParagraphs = { { .nParagraph = 1, .pText = u"T" } } },

        // A stray end tag inside a TeX annotation should be ignored so the formula
        // still loads as a Math object.
        { .pName = "stray end tag in annotation",
          .aHtml = "<html><body><p>A<math><semantics><mrow><mi>x</mi><mo>+</mo><mn>1</mn>"
                   "</mrow><annotation encoding=\"application/x-tex\">x + 1</b></annotation>"
                   "</semantics></math>B</p></body></html>"_ostr,
          .eLoad = HtmlMathLoad::Paste,
          .nObjects = 1,
          .pFormula = u"x+1",
          .aParagraphs = { { .nParagraph = 1, .pText = u"AB" } } },

        // A <math> element inside <head> should be ignored, leaving only the body text.
        { .pName = "math in head",
          .aHtml = "<html><head><math><mi>x</mi></math></head><body><p>After</p></body>"
                   "</html>\n"_ostr,
          .nObjects = 0,
          .nParagraphs = 1,
          .aParagraphs = { { .nParagraph = 1, .pText = u"After" } } },

        // Error cases: breakout tags, scripts and style sheets

        // A <font> with color, face or size should end MathML as text, while a plain
        // <font> stays inside the formula so the TeX annotation is used on fallback.
        { .pName = "font attributes break out",
          .aHtml = "<html><body>"
                   "<p>A<math><mi>x</mi><font color=\"red\">y</font>"
                   "<annotation encoding=\"TeX\">T</annotation></math>B</p>"
                   "<p>C<math><mi>x</mi><font>y</font>"
                   "<annotation encoding=\"TeX\">T</annotation></math>D</p>"
                   "<p>E<math><mi>x</mi><font face=\"Arial\">y</font>"
                   "<annotation encoding=\"TeX\">T</annotation></math>F</p>"
                   "<p>G<math><mi>x</mi><font size=\"2\">y</font>"
                   "<annotation encoding=\"TeX\">T</annotation></math>H</p>"
                   "</body></html>\n"_ostr,
          .nObjects = 0,
          .nParagraphs = 4,
          .aParagraphs = { { .nParagraph = 1, .pText = u"AxyTB" },
                           { .nParagraph = 2, .pText = u"CTD" },
                           { .nParagraph = 3, .pText = u"ExyTF" },
                           { .nParagraph = 4, .pText = u"GxyTH" } } },

        // A <ruby> tag inside <math> outside text elements should end the formula as
        // text before its TeX annotation.
        { .pName = "ruby breaks out",
          .aHtml = "<html><body><p>A<math><mi>x</mi><ruby>y</ruby>"
                   "<annotation encoding=\"TeX\">T</annotation></math>B</p></body></html>"_ostr,
          .eLoad = HtmlMathLoad::Paste,
          .nObjects = 0,
          .aParagraphs = { { .nParagraph = 1, .pText = u"AxyTB" } } },

        // A tag that ends MathML in HTML, after an identifier inside <math>, should end
        // the formula as text before its TeX annotation.
        { .pName = "breakout tag b",
          .aHtml = "<html><body><p>A<math><mi>x</mi><b>"
                   "<annotation encoding=\"TeX\">T</annotation></math>B</p></body></html>"_ostr,
          .eLoad = HtmlMathLoad::Paste,
          .nObjects = 0,
          .eExtra = HtmlMathExtra::ParagraphStartsWithAx },
        { .pName = "breakout tag div",
          .aHtml = "<html><body><p>A<math><mi>x</mi><div>"
                   "<annotation encoding=\"TeX\">T</annotation></math>B</p></body></html>"_ostr,
          .eLoad = HtmlMathLoad::Paste,
          .nObjects = 0,
          .eExtra = HtmlMathExtra::ParagraphStartsWithAx },
        { .pName = "breakout tag h1",
          .aHtml = "<html><body><p>A<math><mi>x</mi><h1>"
                   "<annotation encoding=\"TeX\">T</annotation></math>B</p></body></html>"_ostr,
          .eLoad = HtmlMathLoad::Paste,
          .nObjects = 0,
          .eExtra = HtmlMathExtra::ParagraphStartsWithAx },
        { .pName = "breakout tag table",
          .aHtml = "<html><body><p>A<math><mi>x</mi><table>"
                   "<annotation encoding=\"TeX\">T</annotation></math>B</p></body></html>"_ostr,
          .eLoad = HtmlMathLoad::Paste,
          .nObjects = 0,
          .eExtra = HtmlMathExtra::ParagraphStartsWithAx },

        // A <br> tag between identifiers inside <math> should end the formula as text
        // and insert a line break.
        { .pName = "br in math",
          .aHtml = "<html><body><p><math><mi>a</mi><br><mi>b</mi></math></p></body></html>"_ostr,
          .eLoad = HtmlMathLoad::Paste,
          .nObjects = 0,
          .aParagraphs = { { .nParagraph = 1, .pText = u"a\nb" } } },

        // An <a> tag inside <math> should not break out of MathML, so the formula
        // falls back to its TeX annotation instead of breaking early.
        { .pName = "anchor does not break out",
          .aHtml = "<html><body><p>A<math><mi>x</mi><a href=\"#\">y</a>"
                   "<annotation encoding=\"TeX\">T</annotation></math>B</p></body></html>"_ostr,
          .eLoad = HtmlMathLoad::Paste,
          .nObjects = 0,
          .aParagraphs = { { .nParagraph = 1, .pText = u"ATB" } } },

        // An HTML breakout tag such as <span> inside <mtext> should not end MathML,
        // so the formula falls back to its TeX annotation.
        { .pName = "span in mtext does not break out",
          .aHtml = "<html><body><p>A<math><mtext>x<span>y</span>z</mtext>"
                   "<annotation encoding=\"TeX\">T</annotation></math>B</p></body></html>"_ostr,
          .eLoad = HtmlMathLoad::Paste,
          .nObjects = 0,
          .aParagraphs = { { .nParagraph = 1, .pText = u"ATB" } } },

        // A <script> or <style> element outside an annotation should end the formula
        // as text without leaking the script source or style body.
        { .pName = "script in math",
          .aHtml = "<html><body><p>A<math><mi>x</mi><script>var z;</script>"
                   "<annotation encoding=\"TeX\">T</annotation></math>B</p></body></html>"_ostr,
          .eLoad = HtmlMathLoad::Paste,
          .nObjects = 0,
          .aParagraphs = { { .nParagraph = 1, .pText = u"AxTB" } } },
        { .pName = "style in math",
          .aHtml = "<html><body><p>A<math><mi>x</mi><style>p{color:red}</style>"
                   "<annotation encoding=\"TeX\">T</annotation></math>B</p></body></html>"_ostr,
          .eLoad = HtmlMathLoad::Paste,
          .nObjects = 0,
          .aParagraphs = { { .nParagraph = 1, .pText = u"AxTB" } } },
        { .pName = "script in mtext",
          .aHtml = "<html><body><p>A<math><mtext>x<script>var z;</script></mtext>"
                   "<annotation encoding=\"TeX\">T</annotation></math>B</p></body></html>"_ostr,
          .eLoad = HtmlMathLoad::Paste,
          .nObjects = 0,
          .aParagraphs = { { .nParagraph = 1, .pText = u"AxTB" } } },
        { .pName = "style in mtext",
          .aHtml = "<html><body><p>A<math><mtext>x<style>p{color:red}</style></mtext>"
                   "<annotation encoding=\"TeX\">T</annotation></math>B</p></body></html>"_ostr,
          .eLoad = HtmlMathLoad::Paste,
          .nObjects = 0,
          .aParagraphs = { { .nParagraph = 1, .pText = u"AxTB" } } },

        // A <style> element inside <math> in <pre> should fall back to formula text
        // without leaking the style body.
        { .pName = "style in math in pre",
          .aHtml = "<html><body><pre>A<math><mi>x</mi><style>p{color:red}</style></math>B"
                   "</pre></body></html>"_ostr,
          .eLoad = HtmlMathLoad::Paste,
          .nObjects = 0,
          .aParagraphs = { { .nParagraph = 1, .pText = u"AxB" } } },

        // Preformatting tags inside <math> should not leak past it, while a breakout
        // <pre> and an enclosing <pre> should keep their preformatted line breaks.
        // Unclosed <xmp> directly inside <math> should not swallow </math> or later paragraphs.
        { .pName = "unclosed xmp in math",
          .aHtml = "<html><body><p><math><xmp><mi>x</mi></math></p><p>After</p></body></html>"_ostr,
          .eLoad = HtmlMathLoad::Paste,
          .nObjects = 0,
          .nParagraphs = 3,
          .aParagraphs
          = { { .nParagraph = 1, .pText = u"x" }, { .nParagraph = 2, .pText = u"After" } } },
        // Unclosed <listing> inside <mtext> should not swallow later paragraph tags.
        { .pName = "unclosed listing in mtext",
          .aHtml = "<html><body><p><math><mtext>a<listing>b</mtext></math></p><p>After</p></body>"
                   "</html>"_ostr,
          .eLoad = HtmlMathLoad::Paste,
          .nObjects = 0,
          .nParagraphs = 3,
          .aParagraphs
          = { { .nParagraph = 1, .pText = u"ab" }, { .nParagraph = 2, .pText = u"After" } } },
        // Breakout <pre> should keep line breaks as separate paragraphs when replayed.
        { .pName = "breakout pre",
          .aHtml = "<html><body><p>A<math><mi>x</mi><pre>line1\nline2</pre></math></p></body>"
                   "</html>"_ostr,
          .eLoad = HtmlMathLoad::Paste,
          .nObjects = 0,
          .nParagraphs = 4,
          .aParagraphs = { { .nParagraph = 1, .pText = u"Ax" },
                           { .nParagraph = 2, .pText = u"line1" },
                           { .nParagraph = 3, .pText = u"line2" } } },
        // A line break right after an inline formula in <pre> should still end the line.
        { .pName = "line break after inline formula in pre",
          .aHtml = "<html><body><pre>a <math><mi>x</mi></math>\nb</pre></body></html>"_ostr,
          .eLoad = HtmlMathLoad::Paste,
          .nObjects = 1,
          .aParagraphs
          = { { .nParagraph = 1, .pText = u"a " }, { .nParagraph = 2, .pText = u"b" } } },

        // A <head> tag inside <mtext> in a new document should not leave header mode
        // active and suppress a following <math> formula.
        { .pName = "head in mtext in new document",
          .aHtml = "<html><body><p><math><mtext>a<head>b</mtext></math></p>"
                   "<p><math><mi>y</mi></math></p></body></html>\n"_ostr,
          .nObjects = 1,
          .nParagraphs = 2,
          .pFormula = u"y",
          .aParagraphs = { { .nParagraph = 1, .pText = u"ab" } } },

        // Error cases: depth limits

        // A formula nested to the 256-element depth limit should become a Math object,
        // while depth 257 should fall back to its TeX annotation.
        // 253 + <math> + <semantics> + <mi> = 256
        { .pName = "depth limit",
          .aHtml
          = repeatHtml("<html><body><p><math><semantics>", 253, "<mrow>", "<mi>x</mi>", "</mrow>",
                       "<annotation encoding=\"TeX\">t</annotation></semantics></math></p>"
                       "</body></html>"),
          .eLoad = HtmlMathLoad::Paste,
          .nObjects = 1,
          .aParagraphs = { { .nParagraph = 1, .pText = u"" } } },
        // 254 + <math> + <semantics> + <mi> = 257
        { .pName = "depth limit + 1",
          .aHtml
          = repeatHtml("<html><body><p><math><semantics>", 254, "<mrow>", "<mi>x</mi>", "</mrow>",
                       "<annotation encoding=\"TeX\">t</annotation></semantics></math></p>"
                       "</body></html>"),
          .eLoad = HtmlMathLoad::Paste,
          .nObjects = 0,
          .aParagraphs = { { .nParagraph = 1, .pText = u"t" } } },

        // A formula whose nested <mstyle> elements exceed the layout depth limit
        // should fall back to text instead of failing the import.
        // 250 * 5 = 1250 font nodes
        { .pName = "deep mstyle font nodes",
          .aHtml = repeatHtml("<html><body><p>A<math>", 250,
                              "<mstyle fontweight=\"bold\" fontstyle=\"italic\" mathsize=\"100%\" "
                              "mathcolor=\"red\" fontfamily=\"serif\">",
                              "<mi>x</mi>", "</mstyle>", "</math>B</p></body></html>"),
          .eLoad = HtmlMathLoad::Paste,
          .nObjects = 0,
          .aParagraphs = { { .nParagraph = 1, .pText = u"AxB" } } },

        // Deep nesting past the tracked depth inside an <annotation-xml> should still
        // end at its closing tag so only the formula text outside it remains.
        { .pName = "untracked depth in annotation-xml with text after",
          .aHtml = repeatHtml("<html><body><p><math><semantics>"
                              "<annotation-xml encoding=\"MathML-Content\">",
                              2049, "<apply>", "<ci>x</ci>", "</apply>",
                              "z</annotation-xml><mi>y</mi></semantics></math></p></body></html>"),
          .eLoad = HtmlMathLoad::Paste,
          .eConfig = HtmlMathConfig::NoActiveContent,
          .nObjects = 0,
          .aParagraphs = { { .nParagraph = 1, .pText = u"y" } } },

        // An unclosed element past the tracked depth inside <annotation-xml> should not
        // keep the annotation open past </annotation-xml> and truncate the formula.
        // The formula must include both x and y, never a truncated Math object with only x.
        { .pName = "unclosed untracked element in annotation-xml",
          .aHtml = repeatHtml("<html><body><p><math><mi>x</mi>"
                              "<annotation-xml encoding=\"MathML-Content\">",
                              255, "<apply>", "", "",
                              "</annotation-xml><mi>y</mi></math></p></body></html>"),
          .eLoad = HtmlMathLoad::Paste,
          .nObjects = 1,
          .pFormula = u"xy" },

        // A closing </td> after more than 256 unclosed MathML levels should end the
        // formula so the content after the table stays outside the cell.
        { .pName = "td end tag after untracked depth",
          .aHtml = repeatHtml("<html><body><table><tr><td><math>", 260, "<mrow>", "<mi>a</mi>", "",
                              "</td></tr></table><p>After</p></body></html>"),
          .eLoad = HtmlMathLoad::Paste,
          .nObjects = 0,
          .aCells = { { .pCell = "A1", .pText = u"a" } } },

        // A self-closing <math/> nested past the tracked element depth should not keep
        // the outer formula open past its closing </math>.
        { .pName = "self-closing math past tracked depth",
          .aHtml = repeatHtml("<html><body><p>A<math>", 2048, "<mrow>", "<math/>", "</mrow>",
                              "</math><a href=\"#t\">B</a></p></body></html>"),
          .eLoad = HtmlMathLoad::Paste,
          .nObjects = 0,
          .bLinkAfterFormula = true },

        // An unclosed element nested past the tracked depth should not prevent the
        // outer </math> from ending the formula.
        { .pName = "unclosed element past tracked depth",
          .aHtml = repeatHtml("<html><body><p>A<math>", 2048, "<mrow>", "<mi>x</math>", "",
                              "<a href=\"#t\">B</a></p></body></html>"),
          .eLoad = HtmlMathLoad::Paste,
          .nObjects = 0,
          .aParagraphs = { { .nParagraph = 1, .pText = u"AxB" } },
          .bLinkAfterFormula = true },

        // A nested <math> element past the tracked depth should close only itself so
        // outer closing tags do not leak as unknown-tag fields.
        // Paired nested <math> past the tracked depth.
        { .pName = "paired nested math past tracked depth",
          .aHtml
          = repeatHtml("<html><body><p>A<math>", 255, "<mrow>", "<math><mi>a</mi></math><mi>b</mi>",
                       "</mrow>", "</math>B</p></body></html>"),
          .eLoad = HtmlMathLoad::Paste,
          .eConfig = HtmlMathConfig::UnknownTagsAsFields,
          .nObjects = 0,
          .bNoTextFields = true,
          .aParagraphs = { { .nParagraph = 1, .pText = u"AabB" } } },
        // Self-closing <math/> with an unclosed untracked element before the outer </math>.
        { .pName = "self-closing nested math past tracked depth",
          .aHtml
          = repeatHtml("<html><body><p>A<math>", 256, "<mrow>",
                       "<math/><mi>x</mi></math><a href=\"#t\">B</a></p></body></html>", "", ""),
          .eLoad = HtmlMathLoad::Paste,
          .eConfig = HtmlMathConfig::UnknownTagsAsFields,
          .nObjects = 0,
          .aParagraphs = { { .nParagraph = 1, .pText = u"AxB" } },
          .bLinkAfterFormula = true },

        // Error cases: lone surrogate

        // A formula containing a numeric reference to a lone surrogate should fall
        // back to text without failing or asserting during UTF-8 conversion.
        { .pName = "lone surrogate",
          .aHtml = "<html><body><p><math><mi>&#xD800;</mi></math></p></body></html>"_ostr,
          .eLoad = HtmlMathLoad::Paste,
          .nObjects = 0,
          .aParagraphs = { { .nParagraph = 1, .pText = u"\xD800" } } },

        // Error cases: embedded objects disabled and failed loads

        // With active content disabled, a valid inline formula should fall back to
        // its TeX annotation instead of creating a Math object.
        { .pName = "active content disabled",
          .aHtml = OString(kInlineMathHtml),
          .eConfig = HtmlMathConfig::NoActiveContent,
          .nObjects = 0,
          .aParagraphs = { { .nParagraph = 1, .pText = u"Before x + 1 after" } } },

        // Error cases: formulas the MathML importer refuses

        // A formula accepted by the MathML importer should become a Math object stored
        // once, while a rejected formula should leave no object or storage entry and
        // fall back to its TeX annotation or plain text.
        { .pName = "accepted formula",
          .aHtml = "<html><body><p>A<math><mfrac><mi>a</mi><mi>b</mi></mfrac></math>B</p></body>"
                   "</html>"_ostr,
          .eLoad = HtmlMathLoad::Paste,
          .eConfig = HtmlMathConfig::UnknownTagsAsFields,
          .nObjects = 1,
          .nStored = 1,
          .bNoTextFields = true,
          .pFormula = u"frac a b",
          .aParagraphs = { { .nParagraph = 1, .pText = u"AB" } } },
        { .pName = "rejected formula with TeX",
          .aHtml
          = "<html><body><p>A<math><semantics><mfrac linethickness=\"0\"><mi>n</mi><mi>k</mi>"
            "</mfrac><annotation encoding=\"application/x-tex\">\\binom{n}{k}</annotation>"
            "</semantics></math>B</p></body></html>"_ostr,
          .eLoad = HtmlMathLoad::Paste,
          .eConfig = HtmlMathConfig::UnknownTagsAsFields,
          .nObjects = 0,
          .nStored = 0,
          .bNoTextFields = true,
          .aParagraphs = { { .nParagraph = 1, .pText = u"A\\binom{n}{k}B" } } },
        { .pName = "rejected formula without TeX",
          .aHtml = "<html><body><p>A<math><menclose notation=\"box\"><mi>x</mi></menclose></math>B"
                   "</p></body></html>"_ostr,
          .eLoad = HtmlMathLoad::Paste,
          .eConfig = HtmlMathConfig::UnknownTagsAsFields,
          .nObjects = 0,
          .nStored = 0,
          .bNoTextFields = true,
          .aParagraphs = { { .nParagraph = 1, .pText = u"AxB" } } },

        // Namespaces and content inside text elements

        // A child in another namespace, an unprefixed child under a prefixed root, or a nested
        // <math> should fall back to text, while re-declaring the MathML namespace should load.
        { .pName = "xmlns on a child",
          .aHtml = "<html><body><p>A<math><mrow xmlns=\"http://www.w3.org/1999/xhtml\"><mi>x</mi>"
                   "</mrow></math>B</p></body></html>"_ostr,
          .eLoad = HtmlMathLoad::Paste,
          .eConfig = HtmlMathConfig::UnknownTagsAsFields,
          .nObjects = 0,
          .nStored = 0,
          .bNoTextFields = true,
          .aParagraphs = { { .nParagraph = 1, .pText = u"AxB" } } },
        { .pName = "xmlns: on a child",
          .aHtml = "<html><body><p>A<m:math><m:mrow xmlns:m=\"http://www.w3.org/1999/xhtml\">"
                   "<m:mi>x</m:mi></m:mrow></m:math>B</p></body></html>"_ostr,
          .eLoad = HtmlMathLoad::Paste,
          .eConfig = HtmlMathConfig::UnknownTagsAsFields,
          .nObjects = 0,
          .nStored = 0,
          .bNoTextFields = true,
          .aParagraphs = { { .nParagraph = 1, .pText = u"AxB" } } },
        { .pName = "child without the root's prefix",
          .aHtml = "<html><body><p>A<m:math><mi>x</mi></m:math>B</p></body></html>"_ostr,
          .eLoad = HtmlMathLoad::Paste,
          .eConfig = HtmlMathConfig::UnknownTagsAsFields,
          .nObjects = 0,
          .nStored = 0,
          .bNoTextFields = true,
          .aParagraphs = { { .nParagraph = 1, .pText = u"AxB" } } },
        { .pName = "nested math",
          .aHtml = "<html><body><p>A<math><mi>a</mi><math><mi>b</mi></math></math>B</p></body>"
                   "</html>"_ostr,
          .eLoad = HtmlMathLoad::Paste,
          .eConfig = HtmlMathConfig::UnknownTagsAsFields,
          .nObjects = 0,
          .nStored = 0,
          .bNoTextFields = true,
          .aParagraphs = { { .nParagraph = 1, .pText = u"AabB" } } },
        { .pName = "redeclared MathML namespace",
          .aHtml = "<html><body><p>A<math><mrow xmlns=\"http://www.w3.org/1998/Math/MathML\">"
                   "<mi>x</mi></mrow></math>B</p></body></html>"_ostr,
          .eLoad = HtmlMathLoad::Paste,
          .eConfig = HtmlMathConfig::UnknownTagsAsFields,
          .nObjects = 1,
          .nStored = 1,
          .bNoTextFields = true,
          .pFormula = u"x",
          .aParagraphs = { { .nParagraph = 1, .pText = u"AB" } } },
        { .pName = "redeclared prefixed MathML namespace",
          .aHtml = "<html><body><p>A<m:math><m:mrow xmlns:m=\"http://www.w3.org/1998/Math/MathML\">"
                   "<m:mi>x</m:mi></m:mrow></m:math>B</p></body></html>"_ostr,
          .eLoad = HtmlMathLoad::Paste,
          .eConfig = HtmlMathConfig::UnknownTagsAsFields,
          .nObjects = 1,
          .nStored = 1,
          .bNoTextFields = true,
          .pFormula = u"x",
          .aParagraphs = { { .nParagraph = 1, .pText = u"AB" } } },

        // An <mtext> split by <br> should fall back to its full text instead of
        // creating a Math object that drops the first part.
        { .pName = "mtext split by br",
          .aHtml = "<html><body><p><math><mtext>a<br>b</mtext></math></p></body></html>"_ostr,
          .eLoad = HtmlMathLoad::Paste,
          .nObjects = 0,
          .aParagraphs = { { .nParagraph = 1, .pText = u"ab" } } },

        // An image inside <mtext> should end the formula as text and keep the image in
        // the document.
        { .pName = "image in mtext",
          .aHtml = "<html><body><p>A<math><mtext>x<img src=\"$URL\">y</mtext></math>B</p></body>"
                   "</html>\n"_ostr,
          .eResource = HtmlMathResource::PngImage,
          .nObjects = 0,
          .nGraphics = 1,
          .aParagraphs = { { .nParagraph = 1, .pText = u"AxyB" } } },

        // An <embed> OLE object inside <mtext> should end the formula as text and keep
        // the embedded OLE object.
        { .pName = "embed in mtext",
          .aHtml = "<html><body><p>A<math><mtext>x<embed src=\"$URL\" type=\"text/rtf\">y</mtext>"
                   "</math>B</p></body></html>\n"_ostr,
          .eResource = HtmlMathResource::OleObject,
          .nObjects = 1,
          .aParagraphs = { { .nParagraph = 1, .pText = u"AxyB" } } },

        // Embedded frames, form controls and marquees inside <mtext> should end the
        // formula as text and stay as shapes in the document.
        // A floating frame is an embedded object. Form controls and a marquee
        // are drawing objects, and marquee text is not in the paragraph.
        { .pName = "iframe in mtext",
          .aHtml = "<html><body><form><p>A<math><mtext>x<iframe src=\"about:blank\"></iframe>y"
                   "</mtext></math>B</p></form></body></html>"_ostr,
          .eLoad = HtmlMathLoad::Paste,
          .nObjects = 1,
          .nShapes = 1,
          .aParagraphs = { { .nParagraph = 1, .pText = u"AxyB" } } },
        { .pName = "input in mtext",
          .aHtml = "<html><body><form><p>A<math><mtext>x<input type=\"text\">y</mtext></math>B"
                   "</p></form></body></html>"_ostr,
          .eLoad = HtmlMathLoad::Paste,
          .nObjects = 0,
          .nShapes = 1,
          .aParagraphs = { { .nParagraph = 1, .pText = u"AxyB" } } },
        { .pName = "textarea in mtext",
          .aHtml = "<html><body><form><p>A<math><mtext>x<textarea>t</textarea>y</mtext></math>B"
                   "</p></form></body></html>"_ostr,
          .eLoad = HtmlMathLoad::Paste,
          .nObjects = 0,
          .nShapes = 1,
          .aParagraphs = { { .nParagraph = 1, .pText = u"AxyB" } } },
        { .pName = "select in mtext",
          .aHtml = "<html><body><form><p>A<math><mtext>x<select><option>a</option></select>y"
                   "</mtext></math>B</p></form></body></html>"_ostr,
          .eLoad = HtmlMathLoad::Paste,
          .nObjects = 0,
          .nShapes = 1,
          .aParagraphs = { { .nParagraph = 1, .pText = u"AxyB" } } },
        { .pName = "marquee in mtext",
          .aHtml = "<html><body><form><p>A<math><mtext>x<marquee>m</marquee>y</mtext></math>B"
                   "</p></form></body></html>"_ostr,
          .eLoad = HtmlMathLoad::Paste,
          .nObjects = 0,
          .nShapes = 1,
          .aParagraphs = { { .nParagraph = 1, .pText = u"AxyB" } } },

        // A floating frame inside an annotation within <mtext> should still end the
        // formula as text and keep the frame as an embedded object.
        // The text of the still-open annotation follows the formula text after a space.
        { .pName = "iframe in annotation in mtext",
          .aHtml = "<html><body><form><p>A<math><mtext>x<annotation>y<iframe src=\"about:blank\">"
                   "</iframe>z</annotation></mtext></math>B</p></form></body></html>"_ostr,
          .eLoad = HtmlMathLoad::Paste,
          .nObjects = 1,
          .nShapes = 1,
          .aParagraphs = { { .nParagraph = 1, .pText = u"Ax yzB" } } },

        // An image inside an <mtext> within an annotation should be dropped with the
        // annotation so the formula still loads as a Math object.
        { .pName = "image in mtext in annotation",
          .aHtml = "<html><body><p>A<math><semantics><mi>x</mi>"
                   "<annotation-xml encoding=\"text/html\"><mtext>t<img src=\"$URL\"></mtext>"
                   "</annotation-xml></semantics></math>B</p></body></html>\n"_ostr,
          .eResource = HtmlMathResource::PngImage,
          .nObjects = 1,
          .nGraphics = 0,
          .aParagraphs = { { .nParagraph = 1, .pText = u"AB" } } },

        // A <math> element inside an XHTML <object> image fallback should be ignored
        // when the image loads.
        { .pName = "math in XHTML object",
          .aHtml = "<reqif-xhtml:div><reqif-xhtml:p><reqif-xhtml:object data=\"$URL\""
                   " type=\"image/gif\"><math><mi>x</mi></math>"
                   "</reqif-xhtml:object></reqif-xhtml:p></reqif-xhtml:div>\n"_ostr,
          .eResource = HtmlMathResource::GifImage,
          .bXhtml = true,
          .nObjects = 0,
          .nGraphics = 1 },

        // An XHTML <object> image inside <mtext> should end the formula as text and
        // import the image.
        { .pName = "XHTML object in mtext",
          .aHtml = "<reqif-xhtml:div><reqif-xhtml:p>A<math><mtext>x<reqif-xhtml:object data="
                   "\"$URL\" type=\"image/gif\"></reqif-xhtml:object>y</mtext></math>"
                   "B</reqif-xhtml:p></reqif-xhtml:div>\n"_ostr,
          .eResource = HtmlMathResource::GifImage,
          .bXhtml = true,
          .nObjects = 0,
          .nGraphics = 1 },
    };

    for (const HtmlMathCase& rCase : aCases)
    {
        std::optional<
            ScopedConfigValue<officecfg::Office::Common::Filter::HTML::Import::UnknownTag>>
            oUnknownTags;
        std::optional<ScopedConfigValue<officecfg::Office::Math::StandardFormat::Textmode>>
            oTextMode;
        std::optional<
            ScopedConfigValue<officecfg::Office::Common::Security::Scripting::DisableActiveContent>>
            oNoActiveContent;
        if (rCase.eConfig == HtmlMathConfig::UnknownTagsAsFields)
            oUnknownTags.emplace(true);
        else if (rCase.eConfig == HtmlMathConfig::TextModeDefault)
            oTextMode.emplace(true);
        else if (rCase.eConfig == HtmlMathConfig::NoActiveContent)
            oNoActiveContent.emplace(true);

        setImportFilterOptions(rCase.bXhtml ? u"xhtmlns=reqif-xhtml"_ustr : OUString());

        OString aHtml = rCase.aHtml;
        if (rCase.eResource != HtmlMathResource::None)
        {
            const char16_t* pFile = u"ole2.png";
            if (rCase.eResource == HtmlMathResource::OleObject)
                pFile = u"ole2.ole";
            else if (rCase.eResource == HtmlMathResource::GifImage)
                pFile = u"ole2.gif";
            aHtml = aHtml.replaceAll("$URL"_ostr, createFileURL(pFile).toUtf8());
        }

        if (rCase.eLoad == HtmlMathLoad::File)
        {
            setImportFilterName(TestFilter::HTML_WRITER);
            loadHtmlString(aHtml, rCase.bXhtml ? u".xhtml" : u".html");
        }
        else
        {
            setImportFilterName(TestFilter::NONE);
            createSwDoc();
            pasteHtml(*getSwDocShell()->GetWrtShell(), aHtml);
            if (rCase.nShapes >= 0)
                calcLayout();
        }

        uno::Reference<container::XIndexAccess> xObjects = getEmbeddedObjects(mxComponent);
        if (rCase.nObjects >= 0)
            CPPUNIT_ASSERT_EQUAL_MESSAGE(rCase.pName, rCase.nObjects, xObjects->getCount());
        if (rCase.nStored >= 0)
            CPPUNIT_ASSERT_EQUAL_MESSAGE(rCase.pName, rCase.nStored,
                                         getStoredObjects(*getSwDocShell()));
        if (rCase.nParagraphs >= 0)
            CPPUNIT_ASSERT_EQUAL_MESSAGE(rCase.pName, rCase.nParagraphs, getParagraphs());
        if (rCase.nGraphics >= 0)
            CPPUNIT_ASSERT_EQUAL_MESSAGE(rCase.pName, rCase.nGraphics,
                                         getGraphicObjects(mxComponent));
        if (rCase.nShapes >= 0)
            CPPUNIT_ASSERT_EQUAL_MESSAGE(rCase.pName, rCase.nShapes, getShapes());
        if (rCase.nTables >= 0)
        {
            uno::Reference<text::XTextTablesSupplier> xTablesSupplier(mxComponent,
                                                                      uno::UNO_QUERY_THROW);
            uno::Reference<container::XIndexAccess> xTables(xTablesSupplier->getTextTables(),
                                                            uno::UNO_QUERY_THROW);
            CPPUNIT_ASSERT_EQUAL_MESSAGE(rCase.pName, rCase.nTables, xTables->getCount());
        }
        if (rCase.bNoTextFields)
            assertNoTextFields(mxComponent, rCase.pName);

        if (rCase.pFormula)
            assertFormula(xObjects, 0, rCase.pFormula, rCase.pName);
        if (rCase.bFormulaHasSqrtAndFrac || rCase.nTextMode >= 0)
        {
            uno::Reference<beans::XPropertySet> xModel = getMathModel(xObjects, 0);
            if (rCase.bFormulaHasSqrtAndFrac)
            {
                const OUString aFormula = getProperty<OUString>(xModel, u"Formula"_ustr);
                CPPUNIT_ASSERT_MESSAGE(rCase.pName, aFormula.indexOf("sqrt") >= 0);
                CPPUNIT_ASSERT_MESSAGE(rCase.pName, aFormula.indexOf("frac") >= 0);
            }
            if (rCase.nTextMode >= 0)
                CPPUNIT_ASSERT_EQUAL_MESSAGE(rCase.pName, rCase.nTextMode == 1,
                                             getProperty<bool>(xModel, u"IsTextMode"_ustr));
        }

        for (const HtmlMathParagraph& rParagraph : rCase.aParagraphs)
        {
            if (rParagraph.nParagraph == 0)
                continue;
            const int nParagraph
                = rParagraph.nParagraph < 0 ? getParagraphs() : rParagraph.nParagraph;
            if (rParagraph.pText)
                CPPUNIT_ASSERT_EQUAL_MESSAGE(rCase.pName, OUString(rParagraph.pText),
                                             getParagraph(nParagraph)->getString());
            if (rParagraph.nAdjust)
                CPPUNIT_ASSERT_EQUAL_MESSAGE(
                    rCase.pName, sal_Int16(*rParagraph.nAdjust),
                    getProperty<sal_Int16>(getParagraph(nParagraph), u"ParaAdjust"_ustr));
            if (rParagraph.pStyle)
                CPPUNIT_ASSERT_EQUAL_MESSAGE(
                    rCase.pName, OUString(rParagraph.pStyle),
                    getProperty<OUString>(getParagraph(nParagraph), u"ParaStyleName"_ustr));
        }

        if (rCase.nCells >= 0 || (!rCase.aCells.empty() && rCase.aCells[0].pCell))
        {
            uno::Reference<text::XTextTable> xTable = getOnlyTable(mxComponent);
            if (rCase.nCells >= 0)
                CPPUNIT_ASSERT_EQUAL_MESSAGE(rCase.pName, rCase.nCells,
                                             xTable->getCellNames().getLength());
            for (const HtmlMathCell& rCell : rCase.aCells)
            {
                if (!rCell.pCell)
                    continue;
                uno::Reference<text::XText> xCell(
                    xTable->getCellByName(OUString::createFromAscii(rCell.pCell)),
                    uno::UNO_QUERY_THROW);
                CPPUNIT_ASSERT_EQUAL_MESSAGE(rCase.pName, OUString(rCell.pText),
                                             xCell->getString());
            }
        }

        if (rCase.bLinkAfterFormula)
            CPPUNIT_ASSERT_EQUAL_MESSAGE(
                rCase.pName, u"#t"_ustr,
                getProperty<OUString>(getRun(getParagraph(1), 2), u"HyperLinkURL"_ustr));

        switch (rCase.eExtra)
        {
            case HtmlMathExtra::None:
                break;
            case HtmlMathExtra::DisplayInListItem:
            {
                sal_Int32 nNumbered = 0;
                sal_Int32 nCentered = 0;
                bool bFoundTextAfter = false;
                uno::Reference<text::XTextDocument> xTextDocument(mxComponent,
                                                                  uno::UNO_QUERY_THROW);
                uno::Reference<container::XEnumerationAccess> xParaAccess(xTextDocument->getText(),
                                                                          uno::UNO_QUERY_THROW);
                uno::Reference<container::XEnumeration> xParaEnum
                    = xParaAccess->createEnumeration();
                while (xParaEnum->hasMoreElements())
                {
                    uno::Reference<beans::XPropertySet> xPara(xParaEnum->nextElement(),
                                                              uno::UNO_QUERY_THROW);
                    // A paragraph outside a list has no value here.
                    bool bNumber = false;
                    xPara->getPropertyValue(u"NumberingIsNumber"_ustr) >>= bNumber;
                    if (bNumber)
                        ++nNumbered;
                    if (getProperty<sal_Int16>(xPara, u"ParaAdjust"_ustr)
                        == sal_Int16(style::ParagraphAdjust_CENTER))
                        ++nCentered;
                    uno::Reference<text::XTextRange> xRange(xPara, uno::UNO_QUERY_THROW);
                    if (xRange->getString() == "U")
                        bFoundTextAfter = true;
                }

                // Check that the list still has two numbered items, one centered formula and "U".
                CPPUNIT_ASSERT_EQUAL_MESSAGE(rCase.pName, sal_Int32(2), nNumbered);
                CPPUNIT_ASSERT_EQUAL_MESSAGE(rCase.pName, sal_Int32(1), nCentered);
                CPPUNIT_ASSERT_MESSAGE(rCase.pName, bFoundTextAfter);
                break;
            }
            case HtmlMathExtra::FormulaInTableCell:
            {
                // Find the formula anchored inside the table cell and check its anchor type,
                // frame style and formula text.
                sal_Int32 nInCell = 0;
                for (sal_Int32 i = 0; i < xObjects->getCount(); ++i)
                {
                    uno::Reference<text::XTextContent> xObject(xObjects->getByIndex(i),
                                                               uno::UNO_QUERY_THROW);
                    uno::Reference<lang::XServiceInfo> xText(xObject->getAnchor()->getText(),
                                                             uno::UNO_QUERY_THROW);
                    if (!xText->supportsService(u"com.sun.star.text.CellProperties"_ustr))
                        continue;
                    ++nInCell;
                    CPPUNIT_ASSERT_EQUAL_MESSAGE(
                        rCase.pName, text::TextContentAnchorType_AS_CHARACTER,
                        getProperty<text::TextContentAnchorType>(xObject, u"AnchorType"_ustr));
                    CPPUNIT_ASSERT_EQUAL_MESSAGE(
                        rCase.pName, u"Formula"_ustr,
                        getProperty<OUString>(xObject, u"FrameStyleName"_ustr));
                    assertFormula(xObjects, i, u"x", rCase.pName);
                }
                // Check that exactly one of the two formulas is in a table cell.
                CPPUNIT_ASSERT_EQUAL_MESSAGE(rCase.pName, sal_Int32(1), nInCell);
                break;
            }
            case HtmlMathExtra::FormulaInListItem:
            {
                // Find the formula outside the table cell and check its content.
                sal_Int32 nOutsideCell = 0;
                for (sal_Int32 i = 0; i < xObjects->getCount(); ++i)
                {
                    uno::Reference<text::XTextContent> xObject(xObjects->getByIndex(i),
                                                               uno::UNO_QUERY_THROW);
                    uno::Reference<lang::XServiceInfo> xText(xObject->getAnchor()->getText(),
                                                             uno::UNO_QUERY_THROW);
                    if (xText->supportsService(u"com.sun.star.text.CellProperties"_ustr))
                        continue;
                    ++nOutsideCell;
                    assertFormula(xObjects, i, u"y", rCase.pName);
                }
                CPPUNIT_ASSERT_EQUAL_MESSAGE(rCase.pName, sal_Int32(1), nOutsideCell);

                // Check that the list item holding the formula is still numbered.
                bool bFoundListItem = false;
                uno::Reference<text::XTextDocument> xTextDocument(mxComponent,
                                                                  uno::UNO_QUERY_THROW);
                uno::Reference<container::XEnumerationAccess> xParaAccess(xTextDocument->getText(),
                                                                          uno::UNO_QUERY_THROW);
                uno::Reference<container::XEnumeration> xParaEnum
                    = xParaAccess->createEnumeration();
                while (xParaEnum->hasMoreElements())
                {
                    uno::Reference<text::XTextRange> xPara(xParaEnum->nextElement(),
                                                           uno::UNO_QUERY);
                    if (!xPara.is() || !xPara->getString().startsWith("B "))
                        continue;
                    CPPUNIT_ASSERT_MESSAGE(rCase.pName,
                                           getProperty<bool>(xPara, u"NumberingIsNumber"_ustr));
                    bFoundListItem = true;
                }
                CPPUNIT_ASSERT_MESSAGE(rCase.pName, bFoundListItem);
                break;
            }
            case HtmlMathExtra::CaptionBeforeTable:
            {
                // Find the table and check that the formula text stays in the caption before it.
                uno::Reference<text::XTextTable> xTable = getOnlyTable(mxComponent);
                int nTable = 0;
                for (int i = 1; i <= getParagraphs(); ++i)
                {
                    if (getParagraphOrTable(i) == xTable)
                        nTable = i;
                }
                CPPUNIT_ASSERT_MESSAGE(rCase.pName, nTable > 1);
                CPPUNIT_ASSERT_EQUAL_MESSAGE(rCase.pName, OUString(rCase.pCaptionText),
                                             getParagraph(nTable - 1)->getString());
                break;
            }
            case HtmlMathExtra::ParagraphStartsWithAx:
            {
                bool bFoundX = false;
                const int nParagraphs = getParagraphs();
                for (int i = 1; i <= nParagraphs; ++i)
                {
                    const uno::Reference<text::XTextRange> xPara(getParagraphOrTable(i),
                                                                 uno::UNO_QUERY);
                    if (xPara.is() && xPara->getString().startsWith("Ax"))
                    {
                        bFoundX = true;
                        break;
                    }
                }
                CPPUNIT_ASSERT_MESSAGE(rCase.pName, bFoundX);
                break;
            }
        }
    }
}

// Paste and undo

// Pasting a display formula with surrounding text into the middle of a
// paragraph should center only the formula paragraph.
CPPUNIT_TEST_FIXTURE(HtmlImportMathTest, testHtmlMathBlockPasteInText)
{
    // Insert "XY" and place the cursor between X and Y.
    createSwDoc();
    SwWrtShell* pWrtShell = getSwDocShell()->GetWrtShell();
    pWrtShell->Insert(u"XY"_ustr);
    pWrtShell->Left(SwCursorSkipMode::Chars, /*bSelect=*/false, 1, /*bBasicCall=*/false);

    // Paste a paragraph with text around a display formula.
    pasteHtml(*pWrtShell, "<html><body><p>A <math display=\"block\"><mi>x</mi></math> B</p>"
                          "</body></html>"_ostr);

    // Check that only the formula paragraph is centered.
    CPPUNIT_ASSERT_EQUAL(sal_Int32(1), getEmbeddedObjects(mxComponent)->getCount());
    CPPUNIT_ASSERT_EQUAL(4, getParagraphs());
    CPPUNIT_ASSERT_EQUAL(u"XA "_ustr, getParagraph(1)->getString());
    CPPUNIT_ASSERT_EQUAL(sal_Int16(style::ParagraphAdjust_CENTER),
                         getProperty<sal_Int16>(getParagraph(2), u"ParaAdjust"_ustr));

    // Check that the pasted trailing text and the original "Y" stay left-aligned.
    CPPUNIT_ASSERT_EQUAL(u"B"_ustr, getParagraph(3)->getString());
    CPPUNIT_ASSERT_EQUAL(sal_Int16(style::ParagraphAdjust_LEFT),
                         getProperty<sal_Int16>(getParagraph(3), u"ParaAdjust"_ustr));
    CPPUNIT_ASSERT_EQUAL(u"Y"_ustr, getParagraph(4)->getString());
    CPPUNIT_ASSERT_EQUAL(sal_Int16(style::ParagraphAdjust_LEFT),
                         getProperty<sal_Int16>(getParagraph(4), u"ParaAdjust"_ustr));
}

// Pasting HTML ending with a display formula into the middle of a paragraph
// should keep the text after the cursor in its own left-aligned paragraph.
CPPUNIT_TEST_FIXTURE(HtmlImportMathTest, testHtmlMathBlockPasteAtEnd)
{
    // Insert "XY" and place the cursor between X and Y.
    createSwDoc();
    SwWrtShell* pWrtShell = getSwDocShell()->GetWrtShell();
    pWrtShell->Insert(u"XY"_ustr);
    pWrtShell->Left(SwCursorSkipMode::Chars, /*bSelect=*/false, 1, /*bBasicCall=*/false);

    // Paste HTML ending with a display formula and no closing </p>.
    pasteHtml(*pWrtShell,
              "<html><body><p>A <math display=\"block\"><mi>x</mi></math></body></html>"_ostr);

    // Check that "Y" is not merged into the centered formula paragraph.
    CPPUNIT_ASSERT_EQUAL(sal_Int32(1), getEmbeddedObjects(mxComponent)->getCount());
    CPPUNIT_ASSERT_EQUAL(3, getParagraphs());
    CPPUNIT_ASSERT_EQUAL(u"XA "_ustr, getParagraph(1)->getString());
    CPPUNIT_ASSERT_EQUAL(OUString(), getParagraph(2)->getString());
    CPPUNIT_ASSERT_EQUAL(sal_Int16(style::ParagraphAdjust_CENTER),
                         getProperty<sal_Int16>(getParagraph(2), u"ParaAdjust"_ustr));
    CPPUNIT_ASSERT_EQUAL(u"Y"_ustr, getParagraph(3)->getString());
    CPPUNIT_ASSERT_EQUAL(sal_Int16(style::ParagraphAdjust_LEFT),
                         getProperty<sal_Int16>(getParagraph(3), u"ParaAdjust"_ustr));
}

// Undoing a pasted inline formula removes both the Math object and its storage
// entry, and redoing brings both back.
CPPUNIT_TEST_FIXTURE(HtmlImportMathTest, testHtmlMathPasteUndo)
{
    createSwDoc();
    SwWrtShell* pWrtShell = getSwDocShell()->GetWrtShell();

    // Paste HTML with an inline formula. One Math object and one storage entry
    // should be created.
    pasteHtml(*pWrtShell, "<html><body><p>E <math><mrow><mi>a</mi><mo>+</mo><mi>b</mi></mrow>"
                          "</math></p></body></html>"_ostr);
    uno::Reference<container::XIndexAccess> xObjects = getEmbeddedObjects(mxComponent);
    CPPUNIT_ASSERT_EQUAL(sal_Int32(1), xObjects->getCount());
    CPPUNIT_ASSERT_EQUAL(sal_Int32(1), getStoredObjects(*getSwDocShell()));

    // Undo before layout. The object, its storage entry and the pasted text
    // should all be removed.
    pWrtShell->Undo();
    CPPUNIT_ASSERT_EQUAL(sal_Int32(0), getEmbeddedObjects(mxComponent)->getCount());
    CPPUNIT_ASSERT_EQUAL(sal_Int32(0), getStoredObjects(*getSwDocShell()));
    CPPUNIT_ASSERT_EQUAL(1, getParagraphs());
    CPPUNIT_ASSERT_EQUAL(OUString(), getParagraph(1)->getString());

    // Redo should restore the object, its storage entry, its formula and its shape.
    pWrtShell->Redo();
    xObjects = getEmbeddedObjects(mxComponent);
    CPPUNIT_ASSERT_EQUAL(sal_Int32(1), xObjects->getCount());
    CPPUNIT_ASSERT_EQUAL(sal_Int32(1), getStoredObjects(*getSwDocShell()));
    assertFormula(xObjects, 0, u"a+b");
    calcLayout();
    CPPUNIT_ASSERT_EQUAL(1, getShapes());
}

// Pasting an HTML clipboard fragment without <html> or <body> should turn its
// <math> element into a Math object.
CPPUNIT_TEST_FIXTURE(HtmlImportMathTest, testHtmlMathPasteWithoutBody)
{
    createSwDoc();
    SwWrtShell* pWrtShell = getSwDocShell()->GetWrtShell();

    // Paste a browser-style clipboard fragment without <html> or <body>.
    pasteHtml(*pWrtShell, "<meta charset=\"utf-8\"><p>E <math><mrow><mi>a</mi><mo>+</mo>"
                          "<mi>b</mi></mrow></math></p>"_ostr);

    // Check that the formula loads as a Math object.
    uno::Reference<container::XIndexAccess> xObjects = getEmbeddedObjects(mxComponent);
    CPPUNIT_ASSERT_EQUAL(sal_Int32(1), xObjects->getCount());
    assertFormula(xObjects, 0, u"a+b");
}

// ODF round trip

// Imported display and inline formulas should survive an ODF save and reload
// with their formulas and text-mode flags intact.
CPPUNIT_TEST_FIXTURE(HtmlImportMathTest, testHtmlMathOdfRoundTrip)
{
    setImportFilterName(TestFilter::HTML_WRITER);
    loadHtmlString(kBlockThenInlineMathHtml);

    // Save as ODF and reload.
    setImportFilterName(TestFilter::NONE);
    saveAndReload(TestFilter::ODT);

    // Check that both formulas and the inline text-mode flag are preserved.
    uno::Reference<container::XIndexAccess> xObjects = getEmbeddedObjects(mxComponent);
    CPPUNIT_ASSERT_EQUAL(sal_Int32(2), xObjects->getCount());
    assertFormula(xObjects, 0, u"x");
    assertFormula(xObjects, 1, u"y");
    CPPUNIT_ASSERT(getProperty<bool>(getMathModel(xObjects, 1), u"IsTextMode"_ustr));
}

} // end of anonymous namespace
CPPUNIT_PLUGIN_IMPLEMENT();

/* vim:set shiftwidth=4 softtabstop=4 expandtab cinoptions=b1,g0,N-s cinkeys+=0=break: */
