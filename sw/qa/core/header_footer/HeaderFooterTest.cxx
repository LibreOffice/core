/* -*- Mode: C++; tab-width: 4; indent-tabs-mode: nil; c-basic-offset: 4 -*- */
/*
 * This file is part of the LibreOffice project.
 *
 * This Source Code Form is subject to the terms of the Mozilla Public
 * License, v. 2.0. If a copy of the MPL was not distributed with this
 * file, You can obtain one at http://mozilla.org/MPL/2.0/.
 */

#include <swmodeltestbase.hxx>

#include <editeng/sizeitem.hxx>
#include <svx/pageitem.hxx>
#include <svx/svxids.hrc>

#include <IDocumentUndoRedo.hxx>
#include <doc.hxx>
#include <docsh.hxx>
#include <docstyle.hxx>
#include <fmthdft.hxx>
#include <pagedesc.hxx>

#include <com/sun/star/text/XTextViewCursorSupplier.hpp>
#include <com/sun/star/text/XFootnote.hpp>
#include <com/sun/star/text/XFootnotesSupplier.hpp>
#include <com/sun/star/text/XSimpleText.hpp>
#include <com/sun/star/text/XTextField.hpp>
#include <com/sun/star/text/XTextRange.hpp>
#include <com/sun/star/text/XPageCursor.hpp>
#include <com/sun/star/text/XText.hpp>
#include <com/sun/star/text/XTextCursor.hpp>
#include <com/sun/star/text/XTextDocument.hpp>
#include <com/sun/star/text/XTextFrame.hpp>
#include <com/sun/star/text/XTextFramesSupplier.hpp>
#include <com/sun/star/text/XTextFieldsSupplier.hpp>
#include <com/sun/star/style/PageStyleLayout.hpp>
#include <com/sun/star/style/XStyleFamiliesSupplier.hpp>
#include <com/sun/star/container/XNameContainer.hpp>

#include <cppunit/TestAssert.h>
#include <cppunit/extensions/HelperMacros.h>

namespace
{
class HeaderFooterTest : public SwModelTestBase
{
public:
    void checkParagraph(sal_Int32 nNumber, OUString const& rParagraphString,
                        OUString const& rConnectedPageStyle);
    void checkFirstRestHeaderPageStyles();
    void checkLeftRightHeaderPageStyles();
    void checkFirstLeftRightHeaderPageStyles();
    void checkDoubleFirstLeftRightHeaderPageStyles(OUString const& rCustomPageStyleName);
    void checkShapeInFirstPageHeader();
    void checkOrientationChangeKeepsHeaderFooter(char const*, bool bHeaderNoFirst,
                                                 bool bFooterNoFirst);

    HeaderFooterTest()
        : SwModelTestBase(u"/sw/qa/core/header_footer/data/"_ustr)
    {
    }
};

CPPUNIT_TEST_FIXTURE(HeaderFooterTest, testStashedHeaderFooter)
{
    createSwDoc();
    SwDoc* pSourceDocument = getSwDoc();
    uno::Reference<lang::XComponent> xSourceDocument = mxComponent;
    mxComponent.clear();

    createSwDoc();
    SwDoc* pTargetDocument = getSwDoc();
    uno::Reference<lang::XComponent> xTargetDocument = mxComponent;
    mxComponent.clear();

    // Source
    SwPageDesc* pSourcePageDesc = pSourceDocument->MakePageDesc(UIName(u"SourceStyle"_ustr));
    pSourcePageDesc->ChgFirstShare(false);
    CPPUNIT_ASSERT(!pSourcePageDesc->IsFirstShared());
    pSourcePageDesc->StashFrameFormat(pSourcePageDesc->GetFirstMaster(), true, false, true);
    pSourceDocument->ChgPageDesc(UIName(u"SourceStyle"_ustr), *pSourcePageDesc);
    CPPUNIT_ASSERT(pSourcePageDesc->HasStashedFormat(true, false, true));

    // Target
    SwPageDesc* pTargetPageDesc = pTargetDocument->MakePageDesc(UIName(u"TargetStyle"_ustr));

    // Copy source to target
    pTargetDocument->CopyPageDesc(*pSourcePageDesc, *pTargetPageDesc);

    // Check the stashed frame format is copied
    CPPUNIT_ASSERT(pTargetPageDesc->HasStashedFormat(true, false, true));

    // Check document instance
    auto pSourceStashedFormat = pSourcePageDesc->GetStashedFrameFormat(true, false, true);
    CPPUNIT_ASSERT_EQUAL(true, &pSourceStashedFormat->GetDoc() == pSourceDocument);

    auto pTargetStashedFormat = pTargetPageDesc->GetStashedFrameFormat(true, false, true);
    CPPUNIT_ASSERT_EQUAL(true, &pTargetStashedFormat->GetDoc() == pTargetDocument);

    xSourceDocument->dispose();
    xTargetDocument->dispose();
}

CPPUNIT_TEST_FIXTURE(HeaderFooterTest, testNonFirstHeaderIsDisabled)
{
    // related to tdf#127778
    // Header for the first page is enabled, but for the second page it should be disabled or act like it is disabled
    // so the header vertical size is consistent.

    createSwDoc("tdf127778.docx");

    // TODO

    // Header can only be enabled or disabled, but can't be disabled just for first, left or right page.
    // If a header is enabled but empty, the header still takes space in LO, but not in MSO, where it acts the same as
    // if it is disabled.
}

// Check for correct header/footer with special first page with TOC inside
// Related to tdf#118393
CPPUNIT_TEST_FIXTURE(HeaderFooterTest, testHeaderFooterWithSpecialFirstPage_OOXML)
{
    // Load, save in OOXML format and reload
    createSwDoc("tdf118393.odt");
    saveAndReload(TestFilter::DOCX);

    CPPUNIT_ASSERT_EQUAL(7, getPages());

    {
        xmlDocUniquePtr pXmlDoc = parseLayoutDump();
        // check first page -> no header and footer
        assertXPath(pXmlDoc, "/root/page[1]/header", 0);
        assertXPath(pXmlDoc, "/root/page[1]/footer", 0);
        // check second page in the same way
        assertXPath(pXmlDoc, "/root/page[2]/header");
        assertXPath(pXmlDoc, "/root/page[2]/footer");
    }
    // All other pages should have header/footer
    OUString sExpected(u"Seite * von *"_ustr);
    xmlDocUniquePtr pXmlDoc = parseLayoutDump();
    CPPUNIT_ASSERT_EQUAL(sExpected, getXPathContent(pXmlDoc, "/root/page[2]/header/txt/text()"));
    CPPUNIT_ASSERT_EQUAL(sExpected, getXPathContent(pXmlDoc, "/root/page[2]/footer/txt/text()"));
    CPPUNIT_ASSERT_EQUAL(sExpected, getXPathContent(pXmlDoc, "/root/page[3]/header/txt/text()"));
    CPPUNIT_ASSERT_EQUAL(sExpected, getXPathContent(pXmlDoc, "/root/page[3]/footer/txt/text()"));
    CPPUNIT_ASSERT_EQUAL(sExpected, getXPathContent(pXmlDoc, "/root/page[4]/header/txt/text()"));
    CPPUNIT_ASSERT_EQUAL(sExpected, getXPathContent(pXmlDoc, "/root/page[4]/footer/txt/text()"));
    CPPUNIT_ASSERT_EQUAL(sExpected, getXPathContent(pXmlDoc, "/root/page[5]/header/txt/text()"));
    CPPUNIT_ASSERT_EQUAL(sExpected, getXPathContent(pXmlDoc, "/root/page[5]/footer/txt/text()"));
    CPPUNIT_ASSERT_EQUAL(sExpected, getXPathContent(pXmlDoc, "/root/page[6]/header/txt/text()"));
    CPPUNIT_ASSERT_EQUAL(sExpected, getXPathContent(pXmlDoc, "/root/page[6]/footer/txt/text()"));
    CPPUNIT_ASSERT_EQUAL(sExpected, getXPathContent(pXmlDoc, "/root/page[7]/header/txt/text()"));
    CPPUNIT_ASSERT_EQUAL(sExpected, getXPathContent(pXmlDoc, "/root/page[7]/footer/txt/text()"));
}

// Check for correct header/footer with special first page with TOC inside
// Related to tdf#118393
CPPUNIT_TEST_FIXTURE(HeaderFooterTest, testHeaderFooterWithSpecialFirstPage_ODF)
{
    // Load, save in ODF format and reload
    createSwDoc("tdf118393.odt");
    saveAndReload(TestFilter::ODT);

    CPPUNIT_ASSERT_EQUAL(7, getPages());

    // First page has no header/footer
    {
        xmlDocUniquePtr pXmlDoc = parseLayoutDump();
        // check first page
        assertXPath(pXmlDoc, "/root/page[1]/header", 0);
        assertXPath(pXmlDoc, "/root/page[1]/footer", 0);
        // check second page in the same way
        assertXPath(pXmlDoc, "/root/page[2]/header");
        assertXPath(pXmlDoc, "/root/page[2]/footer");
    }

    // All other pages should have header/footer
    OUString sExpected(u"Seite * von *"_ustr);
    xmlDocUniquePtr pXmlDoc = parseLayoutDump();
    CPPUNIT_ASSERT_EQUAL(sExpected, getXPathContent(pXmlDoc, "/root/page[2]/header/txt/text()"));
    CPPUNIT_ASSERT_EQUAL(sExpected, getXPathContent(pXmlDoc, "/root/page[2]/footer/txt/text()"));
    CPPUNIT_ASSERT_EQUAL(sExpected, getXPathContent(pXmlDoc, "/root/page[3]/header/txt/text()"));
    CPPUNIT_ASSERT_EQUAL(sExpected, getXPathContent(pXmlDoc, "/root/page[3]/footer/txt/text()"));
    CPPUNIT_ASSERT_EQUAL(sExpected, getXPathContent(pXmlDoc, "/root/page[4]/header/txt/text()"));
    CPPUNIT_ASSERT_EQUAL(sExpected, getXPathContent(pXmlDoc, "/root/page[4]/footer/txt/text()"));
    CPPUNIT_ASSERT_EQUAL(sExpected, getXPathContent(pXmlDoc, "/root/page[5]/header/txt/text()"));
    CPPUNIT_ASSERT_EQUAL(sExpected, getXPathContent(pXmlDoc, "/root/page[5]/footer/txt/text()"));
    CPPUNIT_ASSERT_EQUAL(sExpected, getXPathContent(pXmlDoc, "/root/page[6]/header/txt/text()"));
    CPPUNIT_ASSERT_EQUAL(sExpected, getXPathContent(pXmlDoc, "/root/page[6]/footer/txt/text()"));
    CPPUNIT_ASSERT_EQUAL(sExpected, getXPathContent(pXmlDoc, "/root/page[7]/header/txt/text()"));
    CPPUNIT_ASSERT_EQUAL(sExpected, getXPathContent(pXmlDoc, "/root/page[7]/footer/txt/text()"));
}

CPPUNIT_TEST_FIXTURE(HeaderFooterTest, testFloatingTableInHeader)
{
    // Related to tdf#79639
    createSwDoc("tdf79639.docx");

    // This was 0, floating table in header wasn't converted to a TextFrame.
    CPPUNIT_ASSERT_EQUAL(1, getShapes());

    saveAndReload(TestFilter::DOCX);

    // This was 0, floating table in header wasn't converted to a TextFrame.
    CPPUNIT_ASSERT_EQUAL(1, getShapes());
}

CPPUNIT_TEST_FIXTURE(HeaderFooterTest, testFdo64238_a)
{
    createSwDoc("fdo64238_a.docx");

    // The problem was that when 'Show Only Odd Footer' was marked in Word and the Even footer *was filled*
    // then LO would still import the Even footer and concatenate it to the odd footer.
    // This case specifically is for :
    // 'Blank Odd Footer' with 'Non-Blank Even Footer' when 'Show Only Odd Footer' is marked in Word
    // In this case the imported footer in LO was supposed to be blank, but instead was the 'even' footer
    uno::Reference<text::XText> xFooterText = getProperty<uno::Reference<text::XText>>(
        getStyles(u"PageStyles"_ustr)->getByName(u"Standard"_ustr), u"FooterText"_ustr);
    uno::Reference<text::XTextRange> xFooterParagraph = getParagraphOfText(1, xFooterText);
    uno::Reference<container::XEnumerationAccess> xRunEnumAccess(xFooterParagraph, uno::UNO_QUERY);
    uno::Reference<container::XEnumeration> xRunEnum = xRunEnumAccess->createEnumeration();
    sal_Int32 numOfRuns = 0;
    while (xRunEnum->hasMoreElements())
    {
        xRunEnum->nextElement();
        numOfRuns++;
    }
    CPPUNIT_ASSERT_EQUAL(sal_Int32(2), numOfRuns);
}

CPPUNIT_TEST_FIXTURE(HeaderFooterTest, testFdo64238_b)
{
    createSwDoc("fdo64238_b.docx");

    // The problem was that when 'Show Only Odd Footer' was marked in Word and the Even footer *was filled*
    // then LO would still import the Even footer and concatenate it to the odd footer.
    // This case specifically is for :
    // 'Non-Blank Odd Footer' with 'Non-Blank Even Footer' when 'Show Only Odd Footer' is marked in Word
    // In this case the imported footer in LO was supposed to be just the odd footer, but instead was the 'odd' and 'even' footers concatenated
    uno::Reference<text::XText> xFooterText = getProperty<uno::Reference<text::XText>>(
        getStyles(u"PageStyles"_ustr)->getByName(u"Standard"_ustr), u"FooterText"_ustr);
    uno::Reference<text::XTextRange> xFooterParagraph = getParagraphOfText(1, xFooterText);
    uno::Reference<container::XEnumerationAccess> xRunEnumAccess(xFooterParagraph, uno::UNO_QUERY);
    uno::Reference<container::XEnumeration> xRunEnum = xRunEnumAccess->createEnumeration();
    sal_Int32 numOfRuns = 0;
    while (xRunEnum->hasMoreElements())
    {
        xRunEnum->nextElement();
        numOfRuns++;
    }
    CPPUNIT_ASSERT_EQUAL(sal_Int32(5), numOfRuns);
}

CPPUNIT_TEST_FIXTURE(HeaderFooterTest, testFirstPageHeadersAndEmptyFooters)
{
    // Test for fdo#66145

    // Test case where headers and footers for first page are set, but footers are empty
    auto verify = [this]()
    {
        xmlDocUniquePtr pXmlDoc = parseLayoutDump();
        assertXPathContent(pXmlDoc, "/root/page[1]/header/txt/text()",
                           u"This is the FIRST page header.");

        assertXPathContent(pXmlDoc, "/root/page[2]/header/txt/text()",
                           u"This is the header for the REST OF THE FILE.");

        assertXPathContent(pXmlDoc, "/root/page[3]/header/txt/text()",
                           u"This is the header for the REST OF THE FILE.");
    };

    createSwDoc("fdo66145.docx");
    verify();
    saveAndReload(TestFilter::DOCX);
    verify();
}

CPPUNIT_TEST_FIXTURE(HeaderFooterTest, testFirstHeaderFooterImport)
{
    // Test import and export of a section's headerf/footerf properties.
    // (copied from a ww8export test, with doc converted to docx using Word)
    auto verify = [this]()
    {
        CPPUNIT_ASSERT_EQUAL(6, getPages());

        // The document has 6 pages. Note that we don't test if 4 or just 2 page
        // styles are created, the point is that layout should be correct.
        xmlDocUniquePtr pXmlDoc = parseLayoutDump();
        assertXPathContent(pXmlDoc, "/root/page[1]/header/txt/text()", u"First page header");
        assertXPathContent(pXmlDoc, "/root/page[1]/footer/txt/text()", u"First page footer");
        assertXPathContent(pXmlDoc, "/root/page[2]/header/txt/text()", u"Even page header");
        assertXPathContent(pXmlDoc, "/root/page[2]/footer/txt/text()", u"Even page footer");
        assertXPathContent(pXmlDoc, "/root/page[3]/header/txt/text()", u"Odd page header");
        assertXPathContent(pXmlDoc, "/root/page[3]/footer/txt/text()", u"Odd page footer");
        assertXPathContent(pXmlDoc, "/root/page[4]/header/txt/text()", u"First page header2");
        assertXPathContent(pXmlDoc, "/root/page[4]/footer/txt/text()", u"First page footer 2");
        assertXPathContent(pXmlDoc, "/root/page[5]/header/txt/text()", u"Odd page header 2");
        assertXPathContent(pXmlDoc, "/root/page[5]/footer/txt/text()", u"Odd page footer 2");
        assertXPathContent(pXmlDoc, "/root/page[6]/header/txt/text()", u"Even page header 2");
        assertXPathContent(pXmlDoc, "/root/page[6]/footer/txt/text()", u"Even page footer 2");
    };

    createSwDoc("first-header-footer.docx");
    verify();
    saveAndReload(TestFilter::DOCX);
    verify();
}

CPPUNIT_TEST_FIXTURE(HeaderFooterTest, testFirstHeaderFooterRoundTrip)
{
    createSwDoc("first-header-footerB.odt");
    saveAndReload(TestFilter::DOCX);

    CPPUNIT_ASSERT_EQUAL(6, getPages());

    xmlDocUniquePtr pXmlDoc = parseLayoutDump();
    assertXPathContent(pXmlDoc, "/root/page[1]/header/txt/text()", u"First page header");
    assertXPathContent(pXmlDoc, "/root/page[1]/footer/txt/text()", u"First page footer");
    assertXPathContent(pXmlDoc, "/root/page[2]/header/txt/text()", u"Even page header");
    assertXPathContent(pXmlDoc, "/root/page[2]/footer/txt/text()", u"Even page footer");
    assertXPathContent(pXmlDoc, "/root/page[3]/header/txt/text()", u"Odd page header");
    assertXPathContent(pXmlDoc, "/root/page[3]/footer/txt/text()", u"Odd page footer");
    assertXPathContent(pXmlDoc, "/root/page[4]/header/txt/text()", u"First page header2");
    assertXPathContent(pXmlDoc, "/root/page[4]/footer/txt/text()", u"First page footer 2");
    assertXPathContent(pXmlDoc, "/root/page[5]/header/txt/text()", u"Odd page header 2");
    assertXPathContent(pXmlDoc, "/root/page[5]/footer/txt/text()", u"Odd page footer 2");
    assertXPathContent(pXmlDoc, "/root/page[6]/header/txt/text()", u"Even page header 2");
    assertXPathContent(pXmlDoc, "/root/page[6]/footer/txt/text()", u"Even page footer 2");
}

CPPUNIT_TEST_FIXTURE(HeaderFooterTest, testFirstHeaderFooter_ODF)
{
    createSwDoc("first-header-footer.odt");
    saveAndReload(TestFilter::ODT);

    CPPUNIT_ASSERT_EQUAL(6, getPages());
    // Test import and export of the header-first token.

    // The document has 6 pages, two page styles for the first and second half of pages.
    xmlDocUniquePtr pXmlDoc = parseLayoutDump();
    assertXPathContent(pXmlDoc, "/root/page[1]/header/txt/text()", u"First header");
    assertXPathContent(pXmlDoc, "/root/page[1]/footer/txt/text()", u"First footer");
    assertXPathContent(pXmlDoc, "/root/page[2]/header/txt/text()", u"Left header");
    assertXPathContent(pXmlDoc, "/root/page[2]/footer/txt/text()", u"Left footer");
    assertXPathContent(pXmlDoc, "/root/page[3]/header/txt/text()", u"Right header");
    assertXPathContent(pXmlDoc, "/root/page[3]/footer/txt/text()", u"Right footer");
    assertXPathContent(pXmlDoc, "/root/page[4]/header/txt/text()", u"First header2");
    assertXPathContent(pXmlDoc, "/root/page[4]/footer/txt/text()", u"First footer2");
    assertXPathContent(pXmlDoc, "/root/page[5]/header/txt/text()", u"Right header2");
    assertXPathContent(pXmlDoc, "/root/page[5]/footer/txt/text()", u"Right footer2");
    assertXPathContent(pXmlDoc, "/root/page[6]/header/txt/text()", u"Left header2");
    assertXPathContent(pXmlDoc, "/root/page[6]/footer/txt/text()", u"Left footer2");
}

CPPUNIT_TEST_FIXTURE(HeaderFooterTest, testFirstHeaderFooter_DOC)
{
    createSwDoc("first-header-footer.doc");
    saveAndReload(TestFilter::DOC);

    // Test import and export of a section's headerf/footerf properties.

    // The document has 6 pages. Note that we don't test if 4 or just 2 page
    // styles are created, the point is that layout should be correct.
    xmlDocUniquePtr pXmlDoc = parseLayoutDump();
    assertXPathContent(pXmlDoc, "/root/page[1]/header/txt/text()", u"First page header");
    assertXPathContent(pXmlDoc, "/root/page[1]/footer/txt/text()", u"First page footer");
    assertXPathContent(pXmlDoc, "/root/page[2]/header/txt/text()", u"Even page header");
    assertXPathContent(pXmlDoc, "/root/page[2]/footer/txt/text()", u"Even page footer");
    assertXPathContent(pXmlDoc, "/root/page[3]/header/txt/text()", u"Odd page header");
    assertXPathContent(pXmlDoc, "/root/page[3]/footer/txt/text()", u"Odd page footer");
    assertXPathContent(pXmlDoc, "/root/page[4]/header/txt/text()", u"First page header2");
    assertXPathContent(pXmlDoc, "/root/page[4]/footer/txt/text()", u"First page footer 2");
    assertXPathContent(pXmlDoc, "/root/page[5]/header/txt/text()", u"Odd page header 2");
    assertXPathContent(pXmlDoc, "/root/page[5]/footer/txt/text()", u"Odd page footer 2");
    assertXPathContent(pXmlDoc, "/root/page[6]/header/txt/text()", u"Even page header 2");
    assertXPathContent(pXmlDoc, "/root/page[6]/footer/txt/text()", u"Even page footer 2");
}

CPPUNIT_TEST_FIXTURE(HeaderFooterTest, testFdo65655)
{
    // related - fdo#65655

    // The problem was that the DOCX had a non-blank odd footer and a blank even footer
    // The 'Different Odd & Even Pages' was turned on
    // However - LO assumed that because the 'even' footer is blank - it should ignore the 'Different Odd & Even Pages' flag
    // So it did not import it and did not export it

    auto verify = [this]()
    {
        uno::Reference<beans::XPropertySet> xPropertySet(
            getStyles(u"PageStyles"_ustr)->getByName(u"Standard"_ustr), uno::UNO_QUERY);
        {
            bool bValue = false;
            xPropertySet->getPropertyValue(u"HeaderIsShared"_ustr) >>= bValue;
            CPPUNIT_ASSERT_EQUAL(false, bValue);
        }
        {
            bool bValue = false;
            xPropertySet->getPropertyValue(u"FooterIsShared"_ustr) >>= bValue;
            CPPUNIT_ASSERT_EQUAL(false, bValue);
        }
    };
    createSwDoc("fdo65655.docx");
    verify();
    saveAndReload(TestFilter::DOCX);
    verify();
}

CPPUNIT_TEST_FIXTURE(HeaderFooterTest, testImageInHeader)
{
    // Related bug tdf#57155
    createSwDoc("tdf57155.docx");

    // Without the fix in place, the image in the header of page 2 wouldn't exist
    CPPUNIT_ASSERT_EQUAL(2, getPages());
    CPPUNIT_ASSERT_EQUAL(4, getShapes());

    saveAndReload(TestFilter::DOCX);

    CPPUNIT_ASSERT_EQUAL(2, getPages());
    CPPUNIT_ASSERT_EQUAL(4, getShapes());
}

CPPUNIT_TEST_FIXTURE(HeaderFooterTest, testImageInFooter)
{
    // Related bug tdf#129582
    createSwDoc("tdf129582.docx");

    // Without the fix in place, the image in the footer of page 2 wouldn't exist
    CPPUNIT_ASSERT_EQUAL(2, getPages());
    CPPUNIT_ASSERT_EQUAL(2, getShapes());

    saveAndReload(TestFilter::DOCX);

    CPPUNIT_ASSERT_EQUAL(2, getPages());
    CPPUNIT_ASSERT_EQUAL(2, getShapes());
}

CPPUNIT_TEST_FIXTURE(HeaderFooterTest, testTdf112694)
{
    auto verify = [this]()
    {
        uno::Any aPageStyle = getStyles(u"PageStyles"_ustr)->getByName(u"Standard"_ustr);
        // Header was on when header for file was for explicit first pages only
        // but <w:titlePg> was missing.
        CPPUNIT_ASSERT(!getProperty<bool>(aPageStyle, u"HeaderIsOn"_ustr));
    };

    createSwDoc("tdf112694.docx");
    verify();
    saveAndReload(TestFilter::DOCX);
    verify();
}

CPPUNIT_TEST_FIXTURE(HeaderFooterTest, testContSectBreakHeaderFooter)
{
    auto verify = [this]()
    {
        // Load a document with a continuous section break on page 2.
        xmlDocUniquePtr pXmlDoc = parseLayoutDump();
        assertXPathContent(pXmlDoc, "/root/page[1]/header/txt/text()",
                           u"First page header, section 1");
        assertXPathContent(pXmlDoc, "/root/page[1]/footer/txt/text()",
                           u"First page footer, section 1");

        // Make sure the header stays like this; if we naively just update the page style name of the
        // first para on page 2, then this would be 'Header, section 2', which is incorrect.
        assertXPathContent(pXmlDoc, "/root/page[2]/header/txt/text()",
                           u"First page header, section 2");
        assertXPathContent(pXmlDoc, "/root/page[2]/footer/txt/text()",
                           u"First page footer, section 2");

        // This is inherited from page 2.
        assertXPathContent(pXmlDoc, "/root/page[3]/header/txt/text()", u"Header, section 2");
        assertXPathContent(pXmlDoc, "/root/page[3]/footer/txt/text()", u"Footer, section 3");

        // Without the export fix in place, the import-export-import test would have failed with:
        // - Expected: Header, section 2
        // - Actual  : First page header, section 2
        // i.e. both the header and the footer on page 3 was wrong.
    };

    createSwDoc("cont-sect-break-header-footer.docx");
    verify();
    saveAndReload(TestFilter::DOCX);
    verify();

    // Additional problem: top margin on page 3 was wrong.
    xmlDocUniquePtr pXml = parseExport(u"word/document.xml"_ustr);
    // Without the accompanying fix in place, this test would have failed with:
    // - Expected: 2200
    // - Actual  : 2574
    // i.e. the top margin on page 3 was too large and now matches the value from the input
    // document.
    assertXPath(pXml, "/w:document/w:body/w:sectPr/w:pgMar", "top", u"2200");
}

CPPUNIT_TEST_FIXTURE(HeaderFooterTest, testTdf145998_firstHeader)
{
    createSwDoc("tdf145998_firstHeader.odt");
    saveAndReload(TestFilter::DOCX);

    // Sanity check - always good to test when dealing with page styles and breaks.
    CPPUNIT_ASSERT_EQUAL(2, getPages());

    xmlDocUniquePtr pXmlDoc = parseLayoutDump();
    assertXPathContent(pXmlDoc, "/root/page[1]/header/txt", u"Very first header");

    // Page Style is already used in prior section - this can't be the first-header
    assertXPathContent(pXmlDoc, "/root/page[2]/header/txt", u"Normal Header");
}

CPPUNIT_TEST_FIXTURE(HeaderFooterTest, tdf166205_first_page_header_footer_visible)
{
    createSwDoc("tdf166205_first_page_header_footer_visible.docx");

    // Sanity check - always good to test when dealing with page styles and breaks.
    CPPUNIT_ASSERT_EQUAL(2, getPages());

    xmlDocUniquePtr pXmlDoc = parseLayoutDump();
    assertXPathContent(pXmlDoc, "/root/page[1]/header/txt[1]", u"HEADER TOP #1");
    assertXPathContent(pXmlDoc, "/root/page[1]/header/txt[5]", u"HEADER BOTTOM #1");
    assertXPathContent(pXmlDoc, "/root/page[1]/footer/txt", u"THIS IS FOOTER #1");

    // make sure the first-page-header is visible
    OUString headerHeight1 = getXPath(pXmlDoc, "/root/page[1]/header/infos/bounds", "height");
    CPPUNIT_ASSERT((headerHeight1.toInt32()) >= 14162);
    OUString headerHeight2
        = getXPath(pXmlDoc, "/root/page[1]/header/txt[5]/infos/prtBounds", "height");
    CPPUNIT_ASSERT((headerHeight2.toInt32()) >= 280);

    // make sure the first-page-footer is visible
    OUString footerHeight = getXPath(pXmlDoc, "/root/page[1]/footer/txt/infos/bounds", "height");
    CPPUNIT_ASSERT((footerHeight.toInt32()) >= 517);
}

CPPUNIT_TEST_FIXTURE(HeaderFooterTest, testEvenPageOddPageFooter_Import)
{
    // Related tdf#135216

    createSwDoc("tdf135216_evenOddFooter.docx");

    uno::Reference<frame::XModel> xModel(mxComponent, uno::UNO_QUERY);
    uno::Reference<text::XTextViewCursorSupplier> xTextViewCursorSupplier(
        xModel->getCurrentController(), uno::UNO_QUERY);
    uno::Reference<text::XPageCursor> xCursor(xTextViewCursorSupplier->getViewCursor(),
                                              uno::UNO_QUERY);

    // get LO page style for the first page (even page #2)
    OUString pageStyleName = getProperty<OUString>(xCursor, u"PageStyleName"_ustr);
    uno::Reference<container::XNameAccess> xPageStyles = getStyles(u"PageStyles"_ustr);
    uno::Reference<style::XStyle> xPageStyle(xPageStyles->getByName(pageStyleName), uno::UNO_QUERY);

    xCursor->jumpToFirstPage(); // Even/Left page #2
    uno::Reference<text::XText> xFooter
        = getProperty<uno::Reference<text::XText>>(xPageStyle, u"FooterTextLeft"_ustr);
    CPPUNIT_ASSERT_EQUAL(u"even page"_ustr, xFooter->getString());

    xCursor->jumpToNextPage();
    pageStyleName = getProperty<OUString>(xCursor, u"PageStyleName"_ustr);
    xPageStyle.set(xPageStyles->getByName(pageStyleName), uno::UNO_QUERY);
    xFooter.set(getProperty<uno::Reference<text::XText>>(xPageStyle, u"FooterTextFirst"_ustr));
    CPPUNIT_ASSERT_EQUAL(u"odd page - first footer"_ustr, xFooter->getString());

    xCursor->jumpToNextPage();
    pageStyleName = getProperty<OUString>(xCursor, u"PageStyleName"_ustr);
    xPageStyle.set(xPageStyles->getByName(pageStyleName), uno::UNO_QUERY);
    xFooter.set(getProperty<uno::Reference<text::XText>>(xPageStyle, u"FooterTextLeft"_ustr));
    CPPUNIT_ASSERT_EQUAL(u"even page"_ustr, xFooter->getString());

    // The contents of paragraph 2 should be the page number (2) located on page 1.
    getParagraph(2, u"2"_ustr);
}

CPPUNIT_TEST_FIXTURE(HeaderFooterTest, testEvenPageOddPageFooter_Roundtrip)
{
    // Related tdf#135216

    // Load, save as OOXML and reload
    createSwDoc("tdf135216_evenOddFooter.odt");
    saveAndReload(TestFilter::DOCX);

    uno::Reference<frame::XModel> xModel(mxComponent, uno::UNO_QUERY);
    uno::Reference<text::XTextViewCursorSupplier> xTextViewCursorSupplier(
        xModel->getCurrentController(), uno::UNO_QUERY);
    uno::Reference<text::XPageCursor> xCursor(xTextViewCursorSupplier->getViewCursor(),
                                              uno::UNO_QUERY);

    // get LO page style for the first page (even page #2)
    OUString pageStyleName = getProperty<OUString>(xCursor, u"PageStyleName"_ustr);
    uno::Reference<container::XNameAccess> xPageStyles = getStyles(u"PageStyles"_ustr);
    uno::Reference<style::XStyle> xPageStyle(xPageStyles->getByName(pageStyleName), uno::UNO_QUERY);

    xCursor->jumpToFirstPage(); // Even/Left page #2
    uno::Reference<text::XText> xFooter
        = getProperty<uno::Reference<text::XText>>(xPageStyle, u"FooterTextLeft"_ustr);
    CPPUNIT_ASSERT_EQUAL(u"even page"_ustr, xFooter->getString());

    xCursor->jumpToNextPage();
    pageStyleName = getProperty<OUString>(xCursor, u"PageStyleName"_ustr);
    xPageStyle.set(xPageStyles->getByName(pageStyleName), uno::UNO_QUERY);
    xFooter.set(getProperty<uno::Reference<text::XText>>(xPageStyle, u"FooterTextFirst"_ustr));
    CPPUNIT_ASSERT_EQUAL(u"odd page - first footer"_ustr, xFooter->getString());

    xCursor->jumpToNextPage();
    pageStyleName = getProperty<OUString>(xCursor, u"PageStyleName"_ustr);
    xPageStyle.set(xPageStyles->getByName(pageStyleName), uno::UNO_QUERY);
    xFooter.set(getProperty<uno::Reference<text::XText>>(xPageStyle, u"FooterTextLeft"_ustr));
    CPPUNIT_ASSERT_EQUAL(u"even page"_ustr, xFooter->getString());

    // The contents of paragraph 2 should be the page number (2) located on page 1.
    getParagraph(2, u"2"_ustr);
}

CPPUNIT_TEST_FIXTURE(HeaderFooterTest, testTdf69635)
{
    createSwDoc("tdf69635.docx");
    saveAndReload(TestFilter::DOCX);

    xmlDocUniquePtr pXmlHeader1 = parseExport(u"word/header1.xml"_ustr);
    CPPUNIT_ASSERT(pXmlHeader1);

    xmlDocUniquePtr pXmlSettings = parseExport(u"word/settings.xml"_ustr);
    CPPUNIT_ASSERT(pXmlSettings);

    // Without the accompanying fix in place, this test would have failed with:
    // - Expected: "left"
    // - Actual  : "right"
    assertXPathContent(pXmlHeader1, "/w:hdr/w:p/w:r/w:t", u"left");

    // Make sure "left" appears as a hidden header
    assertXPath(pXmlSettings, "/w:settings/w:evenAndOddHeaders", 0);
}

CPPUNIT_TEST_FIXTURE(HeaderFooterTest, testTdf113849_evenAndOddHeaders)
{
    createSwDoc("tdf113849_evenAndOddHeaders.odt");
    saveAndReload(TestFilter::DOCX);

    xmlDocUniquePtr pXmlDoc = parseLayoutDump();
    CPPUNIT_ASSERT_EQUAL_MESSAGE("Header2 text", u"L. J. Kendall"_ustr,
                                 getXPathContent(pXmlDoc, "/root/page[2]/header/txt"));
    CPPUNIT_ASSERT_EQUAL_MESSAGE("Footer2 text", u"*"_ustr,
                                 getXPathContent(pXmlDoc, "/root/page[2]/footer/txt"));

    CPPUNIT_ASSERT_EQUAL_MESSAGE("Header3 text", u"Shadow Hunt"_ustr,
                                 getXPathContent(pXmlDoc, "/root/page[3]/header/txt"));
    CPPUNIT_ASSERT_EQUAL_MESSAGE("Footer3 text", u"*"_ustr,
                                 getXPathContent(pXmlDoc, "/root/page[3]/footer/txt"));

    CPPUNIT_ASSERT_EQUAL_MESSAGE("Header4 text", u"L. J. Kendall"_ustr,
                                 getXPathContent(pXmlDoc, "/root/page[4]/header/txt"));
    CPPUNIT_ASSERT_EQUAL_MESSAGE("Footer4 text", u"*"_ustr,
                                 getXPathContent(pXmlDoc, "/root/page[4]/footer/txt"));
    CPPUNIT_ASSERT_EQUAL_MESSAGE("Footer5 text", u""_ustr,
                                 getXPathContent(pXmlDoc, "/root/page[5]/footer/txt"));
    CPPUNIT_ASSERT_EQUAL_MESSAGE("Footer6 text", u""_ustr,
                                 getXPathContent(pXmlDoc, "/root/page[6]/footer/txt"));

    CPPUNIT_ASSERT_EQUAL_MESSAGE("Number of pages", 6, getPages());
}

CPPUNIT_TEST_FIXTURE(HeaderFooterTest, testFirstPageFooterEnabled)
{
    // tdf#106572
    // Page style with first page and other pages.
    // Footer shouldn't be enabled on first page, but then on the other pages
    auto verify = [this]()
    {
        xmlDocUniquePtr pXmlDoc = parseLayoutDump();
        assertXPath(pXmlDoc, "/root/page[1]/footer/txt", 0);
    };
    createSwDoc("TestFirstFooterDisabled.docx");
    verify();

    saveAndReload(TestFilter::DOCX);
    verify();
}

#if defined _WIN32 && defined _ARM64_
// skip for windows arm64 build
#else
CPPUNIT_TEST_FIXTURE(HeaderFooterTest, testBnc519228OddBreaks)
{
    auto verify = [this]()
    {
        CPPUNIT_ASSERT_EQUAL(5, getPages()); // logical pages - "blank page" 4 usually not displayed

        // Check that all the normal styles are not set as right-only, those should be only those used after odd page breaks.
        auto xStyles = getStyles(u"PageStyles"_ustr);
        uno::Reference<beans::XPropertySet> xStyle;
        {
            xStyle.set(xStyles->getByName(u"Standard"_ustr), uno::UNO_QUERY);
            auto aPageLayout = xStyle->getPropertyValue(u"PageStyleLayout"_ustr);
            CPPUNIT_ASSERT_EQUAL(uno::Any(style::PageStyleLayout_ALL), aPageLayout);
        }
        {
            xStyle.set(xStyles->getByName(u"First Page"_ustr), uno::UNO_QUERY);
            auto aPageLayout = xStyle->getPropertyValue(u"PageStyleLayout"_ustr);
            CPPUNIT_ASSERT_EQUAL(uno::Any(style::PageStyleLayout_ALL), aPageLayout);
        }

        uno::Reference<beans::XPropertySet> page1Style;
        {
            auto xPara = getParagraph(1);
            CPPUNIT_ASSERT_EQUAL(u"This is the first page."_ustr, xPara->getString());
            OUString page1StyleName = getProperty<OUString>(xPara, u"PageDescName"_ustr);
            page1Style.set(xStyles->getByName(page1StyleName), uno::UNO_QUERY);
            auto aPageLayout = page1Style->getPropertyValue(u"PageStyleLayout"_ustr);
            CPPUNIT_ASSERT_EQUAL(uno::Any(style::PageStyleLayout_RIGHT), aPageLayout);

            auto xHeaderText
                = getProperty<uno::Reference<text::XText>>(page1Style, u"HeaderText"_ustr);
            auto xHeaderPara = getParagraphOfText(1, xHeaderText);
            CPPUNIT_ASSERT_EQUAL(u"This is the header for odd pages"_ustr,
                                 xHeaderPara->getString());
        }

        // Page2 comes from follow of style for page 1 and should be a normal page. Also check the two page style have the same properties,
        // since page style for page1 was created from page style for page 2.
        {
            auto aFollowStyleName = getProperty<OUString>(page1Style, u"FollowStyle"_ustr);

            uno::Reference<beans::XPropertySet> page2Style;
            page2Style.set(xStyles->getByName(aFollowStyleName), uno::UNO_QUERY);
            auto aPage2Layout = page2Style->getPropertyValue(u"PageStyleLayout"_ustr);
            CPPUNIT_ASSERT_EQUAL(uno::Any(style::PageStyleLayout_ALL), aPage2Layout);

            auto xHeaderTextLeft
                = getProperty<uno::Reference<text::XText>>(page2Style, u"HeaderTextLeft"_ustr);
            auto xHeaderLeftPara = getParagraphOfText(1, xHeaderTextLeft);
            CPPUNIT_ASSERT_EQUAL(u"This is the even header"_ustr, xHeaderLeftPara->getString());

            auto xHeaderTextRight
                = getProperty<uno::Reference<text::XText>>(page2Style, u"HeaderTextRight"_ustr);
            auto xHeaderRightPara = getParagraphOfText(1, xHeaderTextRight);
            CPPUNIT_ASSERT_EQUAL(u"This is the header for odd pages"_ustr,
                                 xHeaderRightPara->getString());

            CPPUNIT_ASSERT_EQUAL(getProperty<sal_Int32>(page1Style, u"TopMargin"_ustr),
                                 getProperty<sal_Int32>(page2Style, u"TopMargin"_ustr));
            //tdf164748
            CPPUNIT_ASSERT_EQUAL(getProperty<bool>(page1Style, u"HeaderDynamicSpacing"_ustr),
                                 getProperty<bool>(page2Style, u"HeaderDynamicSpacing"_ustr));
        }

        // Page 5
        {
            auto xPara = getParagraph(4);
            CPPUNIT_ASSERT_EQUAL(
                u"Then an odd break after an odd page, should lead us to page #5."_ustr,
                xPara->getString());

            OUString page5StyleName = getProperty<OUString>(xPara, u"PageDescName"_ustr);
            uno::Reference<beans::XPropertySet> page5Style(xStyles->getByName(page5StyleName),
                                                           uno::UNO_QUERY);
            auto aPageLayout = page5Style->getPropertyValue(u"PageStyleLayout"_ustr);
            CPPUNIT_ASSERT_EQUAL(uno::Any(style::PageStyleLayout_RIGHT), aPageLayout);

            auto xHeaderText
                = getProperty<uno::Reference<text::XText>>(page5Style, u"HeaderText"_ustr);
            auto xHeaderTextPara = getParagraphOfText(1, xHeaderText);
            CPPUNIT_ASSERT_EQUAL(u"This is the header for odd pages"_ustr,
                                 xHeaderTextPara->getString());
        }
    };

    createSwDoc("bnc519228_odd-breaksB.docx");
    verify();
    saveAndReload(TestFilter::DOCX);
    verify();
}
#endif

CPPUNIT_TEST_FIXTURE(HeaderFooterTest, testBnc875718)
{
    createSwDoc("bnc875718.docx");
    //saveAndReload("Office Open XML Text");

    // The frame in the footer must not accidentally end up in the document body.
    // The easiest way for this to test I've found is checking that
    // xray ThisComponent.TextFrames.GetByIndex( index ).Anchor.Text.ImplementationName
    // is not SwXBodyText but rather SwXHeadFootText
    uno::Reference<text::XTextFramesSupplier> xTextFramesSupplier(mxComponent, uno::UNO_QUERY);
    uno::Reference<container::XIndexAccess> xIndexAccess(xTextFramesSupplier->getTextFrames(),
                                                         uno::UNO_QUERY);

    // The sample bugdoc has 3 footer.xml and has a textframe in each. The first one is hidden
    // and it has no text in its anchored text range: it is anchored to body text.
    // At least one text frame should be connected to the header/footer

    sal_Int32 nCheck = 0;
    for (sal_Int32 i = 0; i < xIndexAccess->getCount(); ++i)
    {
        uno::Reference<text::XTextFrame> frame(xIndexAccess->getByIndex(i), uno::UNO_QUERY);
        uno::Reference<text::XTextRange> range = frame->getAnchor();
        uno::Reference<lang::XServiceInfo> aText(range->getText(), uno::UNO_QUERY);
        OString aMessage("TextFrame " + OString::number(i) + "XText content is empty");
        if (aText.is())
        {
            CPPUNIT_ASSERT_EQUAL_MESSAGE(aMessage.getStr(), u"SwXHeadFootText"_ustr,
                                         aText->getImplementationName());
            nCheck++;
        }
    }
    CPPUNIT_ASSERT(nCheck > 0);

    // Also check that the footer contents are not in the body text.
    uno::Reference<text::XTextDocument> textDocument(mxComponent, uno::UNO_QUERY);
    uno::Reference<text::XText> aText = textDocument->getText();
    CPPUNIT_ASSERT(aText.is());
    CPPUNIT_ASSERT_EQUAL(u"Text"_ustr, aText->getString());
}

// base class to supply a helper method for testHFLinkToPrev
class TestHFBase : public HeaderFooterTest
{
protected:
    OUString getHFText(const uno::Reference<style::XStyle>& xPageStyle, const OUString& sPropName)
    {
        auto xTextRange = getProperty<uno::Reference<text::XTextRange>>(xPageStyle, sPropName);
        return xTextRange->getString();
    }
};

CPPUNIT_TEST_FIXTURE(TestHFBase, testHFLinkToPrev)
{
    auto verify = [this]()
    {
        uno::Reference<container::XNameAccess> xPageStyles = getStyles(u"PageStyles"_ustr);

        // get a page cursor
        uno::Reference<frame::XModel> xModel(mxComponent, uno::UNO_QUERY);
        uno::Reference<text::XTextViewCursorSupplier> xTextViewCursorSupplier(
            xModel->getCurrentController(), uno::UNO_QUERY);
        uno::Reference<text::XPageCursor> xCursor(xTextViewCursorSupplier->getViewCursor(),
                                                  uno::UNO_QUERY);

        // get LO page style for page 1, corresponding to docx section 1 first page
        xCursor->jumpToFirstPage();
        OUString pageStyleName = getProperty<OUString>(xCursor, u"PageStyleName"_ustr);
        uno::Reference<style::XStyle> xPageStyle(xPageStyles->getByName(pageStyleName),
                                                 uno::UNO_QUERY);
        // check page 1 header & footer text
        CPPUNIT_ASSERT_EQUAL(u"First page header for all sections"_ustr,
                             getHFText(xPageStyle, u"HeaderTextFirst"_ustr));
        CPPUNIT_ASSERT_EQUAL(u"First page footer for section 1 only"_ustr,
                             getHFText(xPageStyle, u"FooterTextFirst"_ustr));

        // get LO page style for page 2, corresponding to docx section 1
        xCursor->jumpToPage(2);
        pageStyleName = getProperty<OUString>(xCursor, u"PageStyleName"_ustr);
        xPageStyle.set(xPageStyles->getByName(pageStyleName), uno::UNO_QUERY);
        // check header & footer text
        CPPUNIT_ASSERT_EQUAL(u"Even page header for section 1 only"_ustr,
                             getHFText(xPageStyle, u"HeaderTextLeft"_ustr));
        CPPUNIT_ASSERT_EQUAL(u"Even page footer for all sections"_ustr,
                             getHFText(xPageStyle, u"FooterTextLeft"_ustr));
        CPPUNIT_ASSERT_EQUAL(u"Odd page header for all sections"_ustr,
                             getHFText(xPageStyle, u"HeaderText"_ustr));
        CPPUNIT_ASSERT_EQUAL(u"Odd page footer for section 1 only"_ustr,
                             getHFText(xPageStyle, u"FooterText"_ustr));

        // get LO page style for page 4, corresponding to docx section 2 first page
        xCursor->jumpToPage(4);
        pageStyleName = getProperty<OUString>(xCursor, u"PageStyleName"_ustr);
        xPageStyle.set(xPageStyles->getByName(pageStyleName), uno::UNO_QUERY);
        // check header & footer text
        CPPUNIT_ASSERT_EQUAL(u"First page header for all sections"_ustr,
                             getHFText(xPageStyle, u"HeaderTextFirst"_ustr));
        CPPUNIT_ASSERT_EQUAL(u"First page footer for sections 2 and 3 only"_ustr,
                             getHFText(xPageStyle, u"FooterTextFirst"_ustr));

        // get LO page style for page 5, corresponding to docx section 2
        xCursor->jumpToPage(5);
        pageStyleName = getProperty<OUString>(xCursor, u"PageStyleName"_ustr);
        xPageStyle.set(xPageStyles->getByName(pageStyleName), uno::UNO_QUERY);
        // check header & footer text
        CPPUNIT_ASSERT_EQUAL(u"Even page header for sections 2 and 3 only"_ustr,
                             getHFText(xPageStyle, u"HeaderTextLeft"_ustr));
        CPPUNIT_ASSERT_EQUAL(u"Even page footer for all sections"_ustr,
                             getHFText(xPageStyle, u"FooterTextLeft"_ustr));
        CPPUNIT_ASSERT_EQUAL(u"Odd page header for all sections"_ustr,
                             getHFText(xPageStyle, u"HeaderText"_ustr));
        CPPUNIT_ASSERT_EQUAL(u"Odd page footer for sections 2 and 3 only"_ustr,
                             getHFText(xPageStyle, u"FooterText"_ustr));

        // get LO page style for page 7, corresponding to docx section 3 first page
        xCursor->jumpToPage(7);
        pageStyleName = getProperty<OUString>(xCursor, u"PageStyleName"_ustr);
        xPageStyle.set(xPageStyles->getByName(pageStyleName), uno::UNO_QUERY);
        // check header & footer text
        CPPUNIT_ASSERT_EQUAL(u"First page header for all sections"_ustr,
                             getHFText(xPageStyle, u"HeaderTextFirst"_ustr));
        CPPUNIT_ASSERT_EQUAL(u"First page footer for sections 2 and 3 only"_ustr,
                             getHFText(xPageStyle, u"FooterTextFirst"_ustr));

        // get LO page style for page 8, corresponding to docx section 3
        xCursor->jumpToPage(8);
        pageStyleName = getProperty<OUString>(xCursor, u"PageStyleName"_ustr);
        xPageStyle.set(xPageStyles->getByName(pageStyleName), uno::UNO_QUERY);
        // check header & footer text
        CPPUNIT_ASSERT_EQUAL(u"Even page header for sections 2 and 3 only"_ustr,
                             getHFText(xPageStyle, u"HeaderTextLeft"_ustr));
        CPPUNIT_ASSERT_EQUAL(u"Even page footer for all sections"_ustr,
                             getHFText(xPageStyle, u"FooterTextLeft"_ustr));
        CPPUNIT_ASSERT_EQUAL(u"Odd page header for all sections"_ustr,
                             getHFText(xPageStyle, u"HeaderText"_ustr));
        CPPUNIT_ASSERT_EQUAL(u"Odd page footer for sections 2 and 3 only"_ustr,
                             getHFText(xPageStyle, u"FooterText"_ustr));
    };
    createSwDoc("headerfooter-link-to-prev.docx");
    verify();
    saveAndReload(TestFilter::DOCX);
    verify();
}

CPPUNIT_TEST_FIXTURE(HeaderFooterTest, testN750935)
{
    auto verify = [this]()
    {
        // Some page break types were ignores, resulting in less pages.
        CPPUNIT_ASSERT_EQUAL(5, getPages());

        // The problem was that the header and footer was not shared.
        // xray ThisComponent.StyleFamilies.PageStyles.Default.FooterIsShared
        uno::Reference<beans::XPropertySet> xPropertySet(
            getStyles(u"PageStyles"_ustr)->getByName(u"Standard"_ustr), uno::UNO_QUERY);
        bool bValue = false;
        xPropertySet->getPropertyValue(u"HeaderIsShared"_ustr) >>= bValue;
        CPPUNIT_ASSERT_EQUAL(true, bValue);
        xPropertySet->getPropertyValue(u"FooterIsShared"_ustr) >>= bValue;
        CPPUNIT_ASSERT_EQUAL(true, bValue);
    };
    createSwDoc("n750935.docx");
    verify();
    saveAndReload(TestFilter::DOCX);
    verify();
}

CPPUNIT_TEST_FIXTURE(HeaderFooterTest, testOnlyLeftPageStyle)
{
    createSwDoc("TestPageStyleOnlyLeft.docx");
    saveAndReload(TestFilter::DOCX);
    // There should be 2 pages - first page should be blank
    CPPUNIT_ASSERT_EQUAL(2, getPages());
}

CPPUNIT_TEST_FIXTURE(HeaderFooterTest, testMsoPosition)
{
    auto verifyFooter = [this]()
    {
        xmlDocUniquePtr doc = parseExport(u"word/footer2.xml"_ustr);
        // We write the frames out in different order than they were read, so check it's the correct
        // textbox first by checking width. These tests may need reordering if that gets fixed.
        OUString style1 = getXPath(
            doc, "/w:ftr/w:p/w:r[3]/mc:AlternateContent/mc:Fallback/w:pict/v:rect", "style");
        CPPUNIT_ASSERT(style1.indexOf(";width:531pt;") >= 0);
        CPPUNIT_ASSERT(style1.indexOf(";mso-position-vertical-relative:page") >= 0);
        CPPUNIT_ASSERT(style1.indexOf(";mso-position-horizontal-relative:page") >= 0);
        OUString style2 = getXPath(
            doc, "/w:ftr/w:p/w:r[4]/mc:AlternateContent/mc:Fallback/w:pict/v:rect", "style");
        CPPUNIT_ASSERT(style2.indexOf(";width:549pt;") >= 0);
        CPPUNIT_ASSERT(style2.indexOf(";mso-position-vertical-relative:text") >= 0);
        CPPUNIT_ASSERT(style2.indexOf(";mso-position-horizontal:center") >= 0);
        CPPUNIT_ASSERT(style2.indexOf(";mso-position-horizontal-relative:text") >= 0);
        OUString style3 = getXPath(
            doc, "/w:ftr/w:p/w:r[5]/mc:AlternateContent/mc:Fallback/w:pict/v:rect", "style");
        CPPUNIT_ASSERT(style3.indexOf(";width:36pt;") >= 0);
        CPPUNIT_ASSERT(style3.indexOf(";mso-position-horizontal-relative:text") >= 0);
        CPPUNIT_ASSERT(style3.indexOf(";mso-position-vertical-relative:text") >= 0);
    };

    auto verifyHeader = [this]()
    {
        xmlDocUniquePtr doc = parseExport(u"word/header2.xml"_ustr);
        OUString style1 = getXPath(
            doc, "/w:hdr/w:p/w:r[2]/mc:AlternateContent/mc:Fallback/w:pict/v:rect", "style");
        CPPUNIT_ASSERT(style1.indexOf(";width:335.75pt;") >= 0);
        CPPUNIT_ASSERT(style1.indexOf(";mso-position-horizontal-relative:page") >= 0);
        CPPUNIT_ASSERT(style1.indexOf(";mso-position-vertical-relative:page") >= 0);
        OUString style2 = getXPath(
            doc, "/w:hdr/w:p/w:r[3]/mc:AlternateContent/mc:Fallback/w:pict/v:rect", "style");
        CPPUNIT_ASSERT(style2.indexOf(";width:138.15pt;") >= 0);
        CPPUNIT_ASSERT(style2.indexOf(";mso-position-horizontal-relative:page") >= 0);
        CPPUNIT_ASSERT(style2.indexOf(";mso-position-vertical-relative:page") >= 0);
        OUString style3 = getXPath(
            doc, "/w:hdr/w:p/w:r[4]/mc:AlternateContent/mc:Fallback/w:pict/v:rect", "style");
        CPPUNIT_ASSERT(style3.indexOf(";width:163.8pt;") >= 0);
        CPPUNIT_ASSERT(style3.indexOf(";mso-position-horizontal-relative:page") >= 0);
        CPPUNIT_ASSERT(style3.indexOf(";mso-position-vertical-relative:page") >= 0);
    };

    createSwDoc("bnc884615-mso-position.docx");
    saveAndReload(TestFilter::DOCX);
    verifyHeader();
    verifyFooter();
}

void HeaderFooterTest::checkParagraph(sal_Int32 nNumber, OUString const& rParagraphString,
                                      OUString const& rConnectedPageStyle)
{
    uno::Reference<beans::XPropertySet> xPropertySet(getParagraphOrTable(nNumber), uno::UNO_QUERY);

    uno::Reference<text::XTextRange> xTextRange(xPropertySet, uno::UNO_QUERY);
    CPPUNIT_ASSERT_EQUAL(rParagraphString, xTextRange->getString());

    OUString pageStyle;
    xPropertySet->getPropertyValue(u"PageStyleName"_ustr) >>= pageStyle;
    CPPUNIT_ASSERT_EQUAL(rConnectedPageStyle, pageStyle);
}

void HeaderFooterTest::checkFirstRestHeaderPageStyles()
{
    // Page 1
    checkParagraph(1, u"P1"_ustr, u"Standard"_ustr);

    // Page 2
    checkParagraph(2, u"P2"_ustr, u"Standard"_ustr);

    // Page 3
    checkParagraph(3, u"P3"_ustr, u"Standard"_ustr);

    // Check Default Style
    {
        uno::Reference<beans::XPropertySet> xPageStyle(
            getStyles(u"PageStyles"_ustr)->getByName(u"Standard"_ustr), uno::UNO_QUERY);

        bool bHeader = getProperty<bool>(xPageStyle, u"HeaderIsOn"_ustr);
        CPPUNIT_ASSERT_EQUAL(true, bHeader);

        bool bHeaderIsShared = getProperty<bool>(xPageStyle, u"HeaderIsShared"_ustr);
        CPPUNIT_ASSERT_EQUAL(true, bHeaderIsShared);

        bool bFirstIsShared = getProperty<bool>(xPageStyle, u"FirstIsShared"_ustr);
        CPPUNIT_ASSERT_EQUAL(false, bFirstIsShared);

        auto xHeaderTextFirst
            = getProperty<uno::Reference<text::XText>>(xPageStyle, u"HeaderTextFirst"_ustr);
        CPPUNIT_ASSERT_EQUAL(u"FIRST"_ustr, xHeaderTextFirst->getString());

        auto xHeaderText = getProperty<uno::Reference<text::XText>>(xPageStyle, u"HeaderText"_ustr);
        CPPUNIT_ASSERT_EQUAL(u"NON-FIRST"_ustr, xHeaderText->getString());
    }
}

CPPUNIT_TEST_FIXTURE(HeaderFooterTest, testFirstRestHeaderPageStyles_ODF)
{
    createSwDoc("SimpleFirst.odt");
    checkFirstRestHeaderPageStyles();
}

CPPUNIT_TEST_FIXTURE(HeaderFooterTest, testFirstRestHeaderPageStyles_OOXML)
{
    createSwDoc("SimpleFirst.docx");
    checkFirstRestHeaderPageStyles();
}

void HeaderFooterTest::checkLeftRightHeaderPageStyles()
{
    // Page 1
    checkParagraph(1, u"P1"_ustr, u"Standard"_ustr);

    // Page 2
    checkParagraph(2, u"P2"_ustr, u"Standard"_ustr);

    // Page 3
    checkParagraph(3, u"P3"_ustr, u"Standard"_ustr);

    // Page 4
    checkParagraph(4, u"P4"_ustr, u"Standard"_ustr);

    // Check Default Style
    {
        uno::Reference<beans::XPropertySet> xPageStyle(
            getStyles(u"PageStyles"_ustr)->getByName(u"Standard"_ustr), uno::UNO_QUERY);

        bool bHeader = getProperty<bool>(xPageStyle, u"HeaderIsOn"_ustr);
        CPPUNIT_ASSERT_EQUAL(true, bHeader);

        bool bHeaderIsShared = getProperty<bool>(xPageStyle, u"HeaderIsShared"_ustr);
        CPPUNIT_ASSERT_EQUAL(false, bHeaderIsShared);

        bool bFirstIsShared = getProperty<bool>(xPageStyle, u"FirstIsShared"_ustr);
        CPPUNIT_ASSERT_EQUAL(true, bFirstIsShared);

        auto xHeaderTextLeft
            = getProperty<uno::Reference<text::XText>>(xPageStyle, u"HeaderTextLeft"_ustr);
        CPPUNIT_ASSERT_EQUAL(u"LEFT"_ustr, xHeaderTextLeft->getString());

        auto xHeaderTextRight
            = getProperty<uno::Reference<text::XText>>(xPageStyle, u"HeaderTextRight"_ustr);
        CPPUNIT_ASSERT_EQUAL(u"RIGHT"_ustr, xHeaderTextRight->getString());
    }
}

CPPUNIT_TEST_FIXTURE(HeaderFooterTest, testLeftRightHeaderPageStyles_ODF)
{
    createSwDoc("SimpleLeftRight.odt");
    checkLeftRightHeaderPageStyles();
}

CPPUNIT_TEST_FIXTURE(HeaderFooterTest, testLeftRightHeaderPageStyles_OOXML)
{
    createSwDoc("SimpleLeftRight.docx");
    checkLeftRightHeaderPageStyles();
}

void HeaderFooterTest::checkFirstLeftRightHeaderPageStyles()
{
    // Page 1
    checkParagraph(1, u"Para 1"_ustr, u"Standard"_ustr);

    // Page 2
    checkParagraph(2, u"Para 2"_ustr, u"Standard"_ustr);

    // Page 3
    checkParagraph(3, u"Para 3"_ustr, u"Standard"_ustr);

    // Page 4
    checkParagraph(4, u"Para 4"_ustr, u"Standard"_ustr);

    // Page 5
    checkParagraph(5, u"Para 5"_ustr, u"Standard"_ustr);

    // Check Default Style
    uno::Reference<beans::XPropertySet> xPageStyle(
        getStyles(u"PageStyles"_ustr)->getByName(u"Standard"_ustr), uno::UNO_QUERY);

    bool bHeader = getProperty<bool>(xPageStyle, u"HeaderIsOn"_ustr);
    CPPUNIT_ASSERT_EQUAL(true, bHeader);

    bool bFooter = getProperty<bool>(xPageStyle, u"FooterIsOn"_ustr);
    CPPUNIT_ASSERT_EQUAL(true, bFooter);

    bool bHeaderIsShared = getProperty<bool>(xPageStyle, u"HeaderIsShared"_ustr);
    CPPUNIT_ASSERT_EQUAL(false, bHeaderIsShared);

    bool bFooterIsShared = getProperty<bool>(xPageStyle, u"FooterIsShared"_ustr);
    CPPUNIT_ASSERT_EQUAL(false, bFooterIsShared);

    bool bFirstIsShared = getProperty<bool>(xPageStyle, u"FirstIsShared"_ustr);
    CPPUNIT_ASSERT_EQUAL(false, bFirstIsShared);

    auto xHeaderTextFirst
        = getProperty<uno::Reference<text::XText>>(xPageStyle, u"HeaderTextFirst"_ustr);
    CPPUNIT_ASSERT_EQUAL(u"FIRST HEADER"_ustr, xHeaderTextFirst->getString());

    auto xHeaderTextLeft
        = getProperty<uno::Reference<text::XText>>(xPageStyle, u"HeaderTextLeft"_ustr);
    CPPUNIT_ASSERT_EQUAL(u"LEFT HEADER"_ustr, xHeaderTextLeft->getString());

    auto xHeaderTextRight
        = getProperty<uno::Reference<text::XText>>(xPageStyle, u"HeaderText"_ustr);
    CPPUNIT_ASSERT_EQUAL(u"RIGHT HEADER"_ustr, xHeaderTextRight->getString());

    auto xFooterTextFirst
        = getProperty<uno::Reference<text::XText>>(xPageStyle, u"FooterTextFirst"_ustr);
    CPPUNIT_ASSERT_EQUAL(u"FIRST FOOTER"_ustr, xFooterTextFirst->getString());

    auto xFooterTextLeft
        = getProperty<uno::Reference<text::XText>>(xPageStyle, u"FooterTextLeft"_ustr);
    CPPUNIT_ASSERT_EQUAL(u"LEFT FOOTER"_ustr, xFooterTextLeft->getString());

    auto xFooterTextRight
        = getProperty<uno::Reference<text::XText>>(xPageStyle, u"FooterText"_ustr);
    CPPUNIT_ASSERT_EQUAL(u"RIGHT FOOTER"_ustr, xFooterTextRight->getString());
}

CPPUNIT_TEST_FIXTURE(HeaderFooterTest, testFirstLeftRightHeaderPageStyles_ODF)
{
    createSwDoc("SimpleFirstLeftRight.odt");
    checkFirstLeftRightHeaderPageStyles();
}

CPPUNIT_TEST_FIXTURE(HeaderFooterTest, testFirstLeftRightHeaderPageStyles_OOXML)
{
    createSwDoc("SimpleFirstLeftRight.docx");
    checkFirstLeftRightHeaderPageStyles();
}

void HeaderFooterTest::checkDoubleFirstLeftRightHeaderPageStyles(
    OUString const& rCustomPageStyleName)
{
    // Page 1
    checkParagraph(1, u"Para 1 - Default"_ustr, u"Standard"_ustr);

    // Page 2
    checkParagraph(2, u"Para 2 - Default"_ustr, u"Standard"_ustr);

    // Page 3
    checkParagraph(3, u"Para 3 - Default"_ustr, u"Standard"_ustr);

    // Page 4
    checkParagraph(4, u"Para 4 - Custom"_ustr, rCustomPageStyleName);

    // Page 5
    checkParagraph(5, u"Para 5 - Custom"_ustr, rCustomPageStyleName);

    // Page 6
    checkParagraph(6, u"Para 6 - Custom"_ustr, rCustomPageStyleName);

    // Check Default Style
    {
        uno::Reference<beans::XPropertySet> xPageStyle(
            getStyles(u"PageStyles"_ustr)->getByName(u"Standard"_ustr), uno::UNO_QUERY);

        bool bHeader = getProperty<bool>(xPageStyle, u"HeaderIsOn"_ustr);
        CPPUNIT_ASSERT_EQUAL(true, bHeader);

        bool bFooter = getProperty<bool>(xPageStyle, u"FooterIsOn"_ustr);
        CPPUNIT_ASSERT_EQUAL(true, bFooter);

        bool bHeaderIsShared = getProperty<bool>(xPageStyle, u"HeaderIsShared"_ustr);
        CPPUNIT_ASSERT_EQUAL(false, bHeaderIsShared);

        bool bFooterIsShared = getProperty<bool>(xPageStyle, u"FooterIsShared"_ustr);
        CPPUNIT_ASSERT_EQUAL(false, bFooterIsShared);

        bool bFirstIsShared = getProperty<bool>(xPageStyle, u"FirstIsShared"_ustr);
        CPPUNIT_ASSERT_EQUAL(false, bFirstIsShared);

        auto xHeaderTextFirst
            = getProperty<uno::Reference<text::XText>>(xPageStyle, u"HeaderTextFirst"_ustr);
        CPPUNIT_ASSERT_EQUAL(u"FIRST HEADER"_ustr, xHeaderTextFirst->getString());

        auto xHeaderTextLeft
            = getProperty<uno::Reference<text::XText>>(xPageStyle, u"HeaderTextLeft"_ustr);
        CPPUNIT_ASSERT_EQUAL(u"LEFT HEADER"_ustr, xHeaderTextLeft->getString());

        auto xHeaderTextRight
            = getProperty<uno::Reference<text::XText>>(xPageStyle, u"HeaderText"_ustr);
        CPPUNIT_ASSERT_EQUAL(u"RIGHT HEADER"_ustr, xHeaderTextRight->getString());

        auto xFooterTextFirst
            = getProperty<uno::Reference<text::XText>>(xPageStyle, u"FooterTextFirst"_ustr);
        CPPUNIT_ASSERT_EQUAL(u"FIRST FOOTER"_ustr, xFooterTextFirst->getString());

        auto xFooterTextLeft
            = getProperty<uno::Reference<text::XText>>(xPageStyle, u"FooterTextLeft"_ustr);
        CPPUNIT_ASSERT_EQUAL(u"LEFT FOOTER"_ustr, xFooterTextLeft->getString());

        auto xFooterTextRight
            = getProperty<uno::Reference<text::XText>>(xPageStyle, u"FooterText"_ustr);
        CPPUNIT_ASSERT_EQUAL(u"RIGHT FOOTER"_ustr, xFooterTextRight->getString());
    }

    {
        uno::Reference<beans::XPropertySet> xPageStyle(
            getStyles(u"PageStyles"_ustr)->getByName(rCustomPageStyleName), uno::UNO_QUERY);

        bool bHeader = getProperty<bool>(xPageStyle, u"HeaderIsOn"_ustr);
        CPPUNIT_ASSERT_EQUAL(true, bHeader);

        bool bFooter = getProperty<bool>(xPageStyle, u"FooterIsOn"_ustr);
        CPPUNIT_ASSERT_EQUAL(true, bFooter);

        bool bHeaderIsShared = getProperty<bool>(xPageStyle, u"HeaderIsShared"_ustr);
        CPPUNIT_ASSERT_EQUAL(false, bHeaderIsShared);

        bool bFooterIsShared = getProperty<bool>(xPageStyle, u"FooterIsShared"_ustr);
        CPPUNIT_ASSERT_EQUAL(false, bFooterIsShared);

        bool bFirstIsShared = getProperty<bool>(xPageStyle, u"FirstIsShared"_ustr);
        CPPUNIT_ASSERT_EQUAL(false, bFirstIsShared);

        auto xHeaderTextFirst
            = getProperty<uno::Reference<text::XText>>(xPageStyle, u"HeaderTextFirst"_ustr);
        CPPUNIT_ASSERT_EQUAL(u"FIRST HEADER - CUSTOM"_ustr, xHeaderTextFirst->getString());

        auto xHeaderTextLeft
            = getProperty<uno::Reference<text::XText>>(xPageStyle, u"HeaderTextLeft"_ustr);
        CPPUNIT_ASSERT_EQUAL(u"LEFT HEADER - CUSTOM"_ustr, xHeaderTextLeft->getString());

        auto xHeaderTextRight
            = getProperty<uno::Reference<text::XText>>(xPageStyle, u"HeaderText"_ustr);
        CPPUNIT_ASSERT_EQUAL(u"RIGHT HEADER - CUSTOM"_ustr, xHeaderTextRight->getString());

        auto xFooterTextFirst
            = getProperty<uno::Reference<text::XText>>(xPageStyle, u"FooterTextFirst"_ustr);
        CPPUNIT_ASSERT_EQUAL(u"FIRST FOOTER - CUSTOM"_ustr, xFooterTextFirst->getString());

        auto xFooterTextLeft
            = getProperty<uno::Reference<text::XText>>(xPageStyle, u"FooterTextLeft"_ustr);
        CPPUNIT_ASSERT_EQUAL(u"LEFT FOOTER - CUSTOM"_ustr, xFooterTextLeft->getString());

        auto xFooterTextRight
            = getProperty<uno::Reference<text::XText>>(xPageStyle, u"FooterText"_ustr);
        CPPUNIT_ASSERT_EQUAL(u"RIGHT FOOTER - CUSTOM"_ustr, xFooterTextRight->getString());
    }
}

CPPUNIT_TEST_FIXTURE(HeaderFooterTest, testDoubleFirstLeftRightHeaderPageStyles_ODF)
{
    createSwDoc("DoubleFirstLeftRight.odt");
    checkDoubleFirstLeftRightHeaderPageStyles(u"Custom Page Style"_ustr);
}

CPPUNIT_TEST_FIXTURE(HeaderFooterTest, testDoubleFirstLeftRightHeaderPageStyles_OOXML)
{
    createSwDoc("DoubleFirstLeftRight.docx");
    checkDoubleFirstLeftRightHeaderPageStyles(u"Converted1"_ustr);
}

void HeaderFooterTest::checkShapeInFirstPageHeader()
{
    // Check Default Style
    uno::Reference<beans::XPropertySet> xPageStyle(
        getStyles(u"PageStyles"_ustr)->getByName(u"Standard"_ustr), uno::UNO_QUERY);

    bool bHeader = getProperty<bool>(xPageStyle, u"HeaderIsOn"_ustr);
    CPPUNIT_ASSERT_EQUAL(true, bHeader);

    bool bFooter = getProperty<bool>(xPageStyle, u"FooterIsOn"_ustr);
    CPPUNIT_ASSERT_EQUAL(false, bFooter);

    bool bHeaderIsShared = getProperty<bool>(xPageStyle, u"HeaderIsShared"_ustr);
    CPPUNIT_ASSERT_EQUAL(true, bHeaderIsShared);

    bool bFirstIsShared = getProperty<bool>(xPageStyle, u"FirstIsShared"_ustr);
    CPPUNIT_ASSERT_EQUAL(false, bFirstIsShared);

    // Check shape is anchored to paragraph belonging to XText from "HeaderTextFirst" property
    auto xHeaderTextFirst
        = getProperty<uno::Reference<text::XText>>(xPageStyle, u"HeaderTextFirst"_ustr);
    CPPUNIT_ASSERT(xHeaderTextFirst.is());

    uno::Reference<text::XTextContent> xShapeText(getShape(1), uno::UNO_QUERY);
    CPPUNIT_ASSERT(xShapeText.is());
    uno::Reference<text::XTextRange> xAnchor = xShapeText->getAnchor();
    CPPUNIT_ASSERT(xAnchor.is());

    CPPUNIT_ASSERT_EQUAL(xHeaderTextFirst, xAnchor->getText());
}

CPPUNIT_TEST_FIXTURE(HeaderFooterTest, testFirstPageHeaderShape_ODF)
{
    createSwDoc("FirstPageHeaderShape.odt");
    checkShapeInFirstPageHeader();
}

CPPUNIT_TEST_FIXTURE(HeaderFooterTest, testFirstPageHeaderShape_OOXML)
{
    createSwDoc("FirstPageHeaderShape.docx");
    checkShapeInFirstPageHeader();
}

void HeaderFooterTest::checkOrientationChangeKeepsHeaderFooter(char const* const test,
                                                               bool const bHeaderNoFirst,
                                                               bool const bFooterNoFirst)
{
    createSwDoc();
    uno::Reference<beans::XPropertySet> xPageStyle(
        getStyles(u"PageStyles"_ustr)->getByName(u"Standard"_ustr), uno::UNO_QUERY);
    xPageStyle->setPropertyValue(u"HeaderIsOn"_ustr, uno::Any(true));
    xPageStyle->setPropertyValue(u"FooterIsOn"_ustr, uno::Any(true));
    xPageStyle->setPropertyValue(u"FirstIsShared"_ustr, uno::Any(false));
    xPageStyle->setPropertyValue(u"HeaderNoFirst"_ustr, uno::Any(bHeaderNoFirst));
    xPageStyle->setPropertyValue(u"FooterNoFirst"_ustr, uno::Any(bFooterNoFirst));
    getProperty<uno::Reference<text::XText>>(xPageStyle, u"HeaderText"_ustr)
        ->setString(u"header"_ustr);
    getProperty<uno::Reference<text::XText>>(xPageStyle, u"FooterText"_ustr)
        ->setString(u"footer"_ustr);
    if (!bHeaderNoFirst)
    {
        getProperty<uno::Reference<text::XText>>(xPageStyle, u"HeaderTextFirst"_ustr)
            ->setString(u"first page header"_ustr);
    }
    if (!bFooterNoFirst)
    {
        getProperty<uno::Reference<text::XText>>(xPageStyle, u"FooterTextFirst"_ustr)
            ->setString(u"first page footer"_ustr);
    }

    auto checkHeaderFooter = [this, test, bHeaderNoFirst, bFooterNoFirst]()
    {
        uno::Reference<beans::XPropertySet> xStyle(
            getStyles(u"PageStyles"_ustr)->getByName(u"Standard"_ustr), uno::UNO_QUERY);
        CPPUNIT_ASSERT_EQUAL_MESSAGE(
            test, u"header"_ustr,
            getProperty<uno::Reference<text::XText>>(xStyle, u"HeaderText"_ustr)->getString());
        CPPUNIT_ASSERT_EQUAL_MESSAGE(
            test, u"footer"_ustr,
            getProperty<uno::Reference<text::XText>>(xStyle, u"FooterText"_ustr)->getString());
        CPPUNIT_ASSERT_EQUAL_MESSAGE(test, bHeaderNoFirst,
                                     getProperty<bool>(xStyle, u"HeaderNoFirst"_ustr));
        CPPUNIT_ASSERT_EQUAL_MESSAGE(test, bFooterNoFirst,
                                     getProperty<bool>(xStyle, u"FooterNoFirst"_ustr));

        // The first page has own header or footer with its own text (or none)
        const SwPageDesc& rPageDesc = getSwDoc()->GetPageDesc(0);
        CPPUNIT_ASSERT_EQUAL_MESSAGE(test, !bHeaderNoFirst,
                                     rPageDesc.GetFirstMaster().GetHeader().IsActive());
        CPPUNIT_ASSERT_EQUAL_MESSAGE(test, !bFooterNoFirst,
                                     rPageDesc.GetFirstMaster().GetFooter().IsActive());
        if (!bHeaderNoFirst)
        {
            CPPUNIT_ASSERT_EQUAL_MESSAGE(
                test, u"first page header"_ustr,
                getProperty<uno::Reference<text::XText>>(xStyle, u"HeaderTextFirst"_ustr)
                    ->getString());
        }
        if (!bFooterNoFirst)
        {
            CPPUNIT_ASSERT_EQUAL_MESSAGE(
                test, u"first page footer"_ustr,
                getProperty<uno::Reference<text::XText>>(xStyle, u"FooterTextFirst"_ustr)
                    ->getString());
        }
    };
    checkHeaderFooter();

    // Switch the page to landscape the way the Page Style dialog does
    SwDoc* pDoc{ getSwDoc() };
    {
        // block to drop items before doc is disposed
        SfxStyleSheetBasePool* pPool{ getSwDocShell()->GetStyleSheetPool() };
        auto pStyle = static_cast<SwDocStyleSheet*>(
            pPool->Find(pDoc->GetPageDesc(0).GetName().toString(), SfxStyleFamily::Page));
        CPPUNIT_ASSERT_MESSAGE(test, pStyle);
        SfxItemSet const& rStyleSet{ pStyle->GetItemSet() };
        SfxItemSet aSet(*rStyleSet.GetPool(), rStyleSet.GetRanges());
        SvxPageItem aPageItem(rStyleSet.Get(SID_ATTR_PAGE));
        aPageItem.SetLandscape(true);
        aSet.Put(aPageItem);
        Size aSize(rStyleSet.Get(SID_ATTR_PAGE_SIZE).GetSize());
        aSet.Put(SvxSizeItem(SID_ATTR_PAGE_SIZE, Size(aSize.Height(), aSize.Width())));
        aSet.Put(rStyleSet.Get(SID_ATTR_PAGE_HEADERSET));
        aSet.Put(rStyleSet.Get(SID_ATTR_PAGE_FOOTERSET));
        pStyle->SetItemSet(aSet, /*bBroadcast=*/false, /*bResetIndentAttrsAtParagraphStyle=*/true);
    }

    // This used to lose the text of the first page header/footer
    CPPUNIT_ASSERT_MESSAGE(test, pDoc->GetPageDesc(0).GetLandscape());
    checkHeaderFooter();

    // Check Undo and redo of the orientation change keep the texts too
    pDoc->GetIDocumentUndoRedo().Undo();
    CPPUNIT_ASSERT_MESSAGE(test, !pDoc->GetPageDesc(0).GetLandscape());
    checkHeaderFooter();
    pDoc->GetIDocumentUndoRedo().Redo();
    CPPUNIT_ASSERT_MESSAGE(test, pDoc->GetPageDesc(0).GetLandscape());
    checkHeaderFooter();

    // This used to crash on a disposed SwXParagraph
    saveAndReload(TestFilter::ODT);
    checkHeaderFooter();
}

CPPUNIT_TEST_FIXTURE(HeaderFooterTest, testFirstPageHeaderFooterLoss)
{
    checkOrientationChangeKeepsHeaderFooter("testFirstPageHeaderFooterLossBoth",
                                            /*bHeaderNoFirst=*/false, /*bFooterNoFirst=*/false);
}

CPPUNIT_TEST_FIXTURE(HeaderFooterTest, testFirstPageNoHeaderFooterLoss)
{
    checkOrientationChangeKeepsHeaderFooter("testFirstPageNoHeaderFooterLoss",
                                            /*bHeaderNoFirst=*/true, /*bFooterNoFirst=*/false);
}

CPPUNIT_TEST_FIXTURE(HeaderFooterTest, testFirstPageHeaderNoFooterLoss)
{
    checkOrientationChangeKeepsHeaderFooter("testFirstPageHeaderNoFooterLoss",
                                            /*bHeaderNoFirst=*/false, /*bFooterNoFirst=*/true);
}

CPPUNIT_TEST_FIXTURE(HeaderFooterTest, testFirstPageNoHeaderNoFooterLoss)
{
    checkOrientationChangeKeepsHeaderFooter("testFirstPageNoHeaderNoFooterLoss",
                                            /*bHeaderNoFirst=*/true, /*bFooterNoFirst=*/true);
}

} // end anonymous namespace

CPPUNIT_PLUGIN_IMPLEMENT();

/* vim:set shiftwidth=4 softtabstop=4 expandtab: */
