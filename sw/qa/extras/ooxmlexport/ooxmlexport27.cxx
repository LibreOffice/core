/* -*- Mode: C++; tab-width: 4; indent-tabs-mode: nil; c-basic-offset: 4 -*- */
/*
 * This file is part of the LibreOffice project.
 *
 * This Source Code Form is subject to the terms of the Mozilla Public
 * License, v. 2.0. If a copy of the MPL was not distributed with this
 * file, You can obtain one at http://mozilla.org/MPL/2.0/.
 */

#include <swmodeltestbase.hxx>

#include <com/sun/star/beans/XPropertyState.hpp>
#include <com/sun/star/beans/XPropertySet.hpp>
#include <com/sun/star/container/XEnumerationAccess.hpp>
#include <com/sun/star/document/XEmbeddedObjectSupplier2.hpp>
#include <com/sun/star/lang/XMultiServiceFactory.hpp>
#include <com/sun/star/style/DropCapFormat.hpp>
#include <com/sun/star/text/HoriOrientation.hpp>
#include <com/sun/star/text/XTextContent.hpp>
#include <com/sun/star/text/XTextDocument.hpp>
#include <com/sun/star/text/XTextFieldsSupplier.hpp>
#include <com/sun/star/text/XTextTablesSupplier.hpp>
#include <com/sun/star/util/XNumberFormatsSupplier.hpp>

#include <IDocumentFieldsAccess.hxx>
#include <doc.hxx>
#include <pam.hxx>
#include <reffld.hxx>
#include <unotxdoc.hxx>
#include <docsh.hxx>
#include <IDocumentSettingAccess.hxx>
#include <wrtsh.hxx>

namespace
{
class Test : public SwModelTestBase
{
public:
    Test()
        : SwModelTestBase(u"/sw/qa/extras/ooxmlexport/data/"_ustr)
    {
    }
};

void UpdateFields(SwDoc& rDoc)
{
    rDoc.getIDocumentFieldsAccess().UpdateExpFields(nullptr, true);
    rDoc.getIDocumentFieldsAccess().UpdateRefFields();
}

bool InsertReference(SwWrtShell& rWrtShell, const OUString& rCategory, RefFieldFormat eFormat)
{
    auto* pRefType = static_cast<SwGetRefFieldType*>(rWrtShell.GetFieldType(0, SwFieldIds::GetRef));
    if (!pRefType)
        return false;

    SwGetRefField aRefField(pRefType, SwMarkName(rCategory), u""_ustr,
                            ReferencesSubtype::SequenceField, 0, sal_uInt16(0), eFormat);
    return rWrtShell.InsertField2(aRefField);
}

SwGetRefField* GetCurrentReference(SwWrtShell& rWrtShell)
{
    rWrtShell.Left(SwCursorSkipMode::Chars, /*bSelect=*/false, 1, /*bBasicCall=*/false);
    auto* pReference = dynamic_cast<SwGetRefField*>(
        SwCursorShell::GetFieldAtCursor(rWrtShell.GetCursor(), /*bIncludeInputFieldAtStart=*/true));
    rWrtShell.Right(SwCursorSkipMode::Chars, /*bSelect=*/false, 1, /*bBasicCall=*/false);
    return pReference;
}

DECLARE_OOXMLEXPORT_TEST(testTdf38575_fullWidthLine, "tdf38575_fullWidthLine.docx")
{
    // given a document where the header contains a graphic that spans the entire left side,
    // reducing the available body text area for every page in the document,
    // and an AS_CHAR horizontal line that wants the entire width (and thus could never fit)

    // for compatibilityMode 15, in MS Word 2024, this is 4 pages long (not infinitely long)
    CPPUNIT_ASSERT_EQUAL(4, getPages());
}

DECLARE_OOXMLEXPORT_TEST(testTdf79738_footerLineNumbering, "tdf79738_footerLineNumbering.docx")
{
    uno::Reference<style::XStyleFamiliesSupplier> xStylesSupplier(mxComponent, uno::UNO_QUERY);
    uno::Reference<container::XNameAccess> xStyleFamilies = xStylesSupplier->getStyleFamilies();
    uno::Reference<container::XNameContainer> xStyles;
    xStyleFamilies->getByName(u"ParagraphStyles"_ustr) >>= xStyles;
    uno::Reference<beans::XPropertySet> xHeader(xStyles->getByName(u"Header"_ustr), uno::UNO_QUERY);
    CPPUNIT_ASSERT_EQUAL(false, xHeader->getPropertyValue(u"ParaLineNumberCount"_ustr).get<bool>());
    uno::Reference<beans::XPropertySet> xFooter(xStyles->getByName(u"Footer"_ustr), uno::UNO_QUERY);
    CPPUNIT_ASSERT_EQUAL(false, xFooter->getPropertyValue(u"ParaLineNumberCount"_ustr).get<bool>());
}

CPPUNIT_TEST_FIXTURE(Test, testTdf124398_groupshapeChart)
{
    // given a document with grouped chart and textbox
    // TODO: seeing the chart is broken since 24.8.4

    createSwDoc("tdf124398_groupshapeChart.docx");

    // MS Word considered this document to be corrupt for several reasons.
    save(TestFilter::DOCX);

    xmlDocUniquePtr pXmlDoc = parseExport(u"word/document.xml"_ustr);
    // DOCX/wps: doesn't use nvGraphicFramePr - only PPTX/p: and XLSX/xdr: do.
    assertXPath(pXmlDoc, "//wpg:graphicFrame/wpg:cNvPr", 1);
    assertXPath(pXmlDoc, "//wpg:graphicFrame/wpg:xfrm", 1);
}

DECLARE_OOXMLEXPORT_TEST(testTdf138027_pageBreakAfterShape, "tdf138027_pageBreakAfterShape.docx")
{
    xmlDocUniquePtr pDump = parseLayoutDump();
    // The image and the textbox are on page 1, not after the page break on page 2
    assertXPath(pDump, "/root/page[1]/sorted_objs/fly", 2);
}

DECLARE_OOXMLEXPORT_TEST(testTdf158349_SDTstreamStateStack, "tdf158349_SDTstreamStateStack.docx")
{
    // should load and reload without reporting a corrupt document
}

CPPUNIT_TEST_FIXTURE(Test, testTdf168607_tabstopZero)
{
    // Given a 1 page document, where the default tab-stop length is zero

    createSwDoc("tdf168607_tabstopZero.docx");
    CPPUNIT_ASSERT_EQUAL(1, getPages());

    saveAndReload(TestFilter::DOC);

    CPPUNIT_ASSERT_EQUAL(1, getPages());
}

CPPUNIT_TEST_FIXTURE(Test, testTdf163178_columnbreakInTable)
{
    // Given a 1 page document, where a page break is defined inside of a table run

    createSwDoc("tdf163178_columnbreakInTable.docx");
    // CPPUNIT_ASSERT_EQUAL(1, getPages());

    saveAndReload(TestFilter::DOCX);

    xmlDocUniquePtr pXmlDoc = parseExport(u"word/document.xml"_ustr);
    assertXPath(pXmlDoc, "//w:br", 0);
}

CPPUNIT_TEST_FIXTURE(Test, testTdf163868_headerAsFramePr)
{
    // given a plain text document with a framePr'd paragraph in the header
    createSwDoc("tdf163868_headerAsFramePr.docx");

    saveAndReload(TestFilter::DOCX);

    CPPUNIT_ASSERT(getShapes()); // at least one text frame is seen
}

CPPUNIT_TEST_FIXTURE(Test, testTdf171527_flyInFramePr)
{
    // given a document with a framePr'd image anchoring a drawing shape
    createSwDoc("tdf171527_flyInFramePr.doc");

    save(TestFilter::DOCX);

    xmlDocUniquePtr pXmlDoc = parseExport(u"word/document.xml"_ustr);
    // Without the fix, MS Word complained the file was corrupt.
    // Round-trip the framePr'd image as a framePr instead of as a drawingML
    assertXPath(pXmlDoc, "//w:body/w:p/w:pPr/w:framePr", 1);
}

CPPUNIT_TEST_FIXTURE(Test, testStarBatsBulletKeepsAVisibleGlyph)
{
    createSwDoc("starbats-bullet.docx");

    save(TestFilter::DOCX);

    xmlDocUniquePtr pXmlDoc = parseExport(u"word/numbering.xml"_ustr);
    // The bullet comes out in a font that is widely available, at the character that font holds
    // the bullet at. A reader without the old StarBats font still gets a bullet rather than an
    // empty rectangle.
    assertXPath(pXmlDoc, "/w:numbering/w:abstractNum[1]/w:lvl[1]/w:rPr/w:rFonts", "ascii",
                u"Symbol");
    assertXPath(pXmlDoc, "/w:numbering/w:abstractNum[1]/w:lvl[1]/w:lvlText", "val", u"\xF0B7");
}

CPPUNIT_TEST_FIXTURE(Test, testTdf171433_equation)
{
    // given a document with formula
    createSwDoc("tdf171433_equation.docx");

    save(TestFilter::DOCX);

    xmlDocUniquePtr pXmlDoc = parseExport(u"word/document.xml"_ustr);
    // Without the fix, the formula was completely broken - missing SubSup entirely
    assertXPath(pXmlDoc, "//m:sSubSup/m:sup", 1);
}

CPPUNIT_TEST_FIXTURE(Test, testTdf172878_dropDownDataBinding)
{
    // Given a file where the dropdown value is provided by /customXml/item2.xml data binding
    createSwDoc("tdf172878_dropDownDataBinding.docx");

    // The text after 'Inline: ' should be the display value, not the actual stored value ("1").
    getParagraph(1, "Inline: Wert 1");
}

CPPUNIT_TEST_FIXTURE(Test, testSdtPictureDataBinding)
{
    // Given a DOCX with a picture content control (w:picture + w:dataBinding)
    // where the data binding resolves to base64 image data from custom XML.
    // The sdtContent has a w:drawing with the actual rendered image.
    // Without the fix, the drawing was replaced by the raw base64 text.
    createSwDoc("sdt-picture-databinding.docx");

    // The first paragraph should contain a graphic, not text
    CPPUNIT_ASSERT_EQUAL(1, getShapes());
}

CPPUNIT_TEST_FIXTURE(Test, testCool15788_symbolContentControl)
{
    createSwDoc("Cool15788_symbolContentControl.docx");

    save(TestFilter::DOCX);

    xmlDocUniquePtr pXmlDoc = parseExport(u"word/document.xml"_ustr);
    // this must not exist, otherwise Word complains about the file
    // <w:sym w:font="Wingdings" w:char="f04b"/>
    CPPUNIT_ASSERT_EQUAL(
        0, countXPathNodes(pXmlDoc, "/w:document/w:body/w:p/w:sdt/w:sdtContent/w:r[2]/w:sym"));
    // simply a <w:t> element with the symbol must exist instead
    assertXPathContent(pXmlDoc, "/w:document/w:body/w:p/w:sdt/w:sdtContent/w:r[2]/w:t", u"\xf04b");
}

CPPUNIT_TEST_FIXTURE(Test, testTdf146973_dateFieldNumberFormatLocale)
{
    // Given an en-US document with a fixed DATE field whose number format is pt-BR:
    createSwDoc();

    uno::Reference<util::XNumberFormatsSupplier> xNumberSupplier(mxComponent, uno::UNO_QUERY_THROW);
    lang::Locale aUSLocale;
    aUSLocale.Language = "en";
    aUSLocale.Country = "US";
    lang::Locale aBRLocale;
    aBRLocale.Language = "pt";
    aBRLocale.Country = "BR";
    sal_Int32 nFormat = xNumberSupplier->getNumberFormats()->addNewConverted(
        u"d\" de \"MMMM\" de \"yyyy"_ustr, aUSLocale, aBRLocale);

    uno::Reference<lang::XMultiServiceFactory> xFactory(mxComponent, uno::UNO_QUERY);
    uno::Reference<beans::XPropertySet> xField(
        xFactory->createInstance(u"com.sun.star.text.TextField.DateTime"_ustr), uno::UNO_QUERY);
    xField->setPropertyValue(u"IsDate"_ustr, uno::Any(true));
    xField->setPropertyValue(u"IsFixed"_ustr, uno::Any(true));
    xField->setPropertyValue(u"NumberFormat"_ustr, uno::Any(nFormat));

    uno::Reference<text::XTextDocument> xDocument(mxComponent, uno::UNO_QUERY);
    uno::Reference<text::XText> xText = xDocument->getText();
    uno::Reference<text::XTextCursor> xCursor = xText->createTextCursor();
    uno::Reference<text::XTextContent> xContent(xField, uno::UNO_QUERY);
    xText->insertTextContent(xCursor, xContent, /*bAbsorb=*/false);

    // When exporting to DOCX:
    saveAndReload(TestFilter::DOCX);

    // Then the field run must carry the number-format locale (pt-BR), not the ambient en-US.
    // Without the fix the run kept en-US, so the month name reverted to English on reopen.
    assertXPath(parseExport(u"word/document.xml"_ustr), "//w:r[w:instrText]/w:rPr/w:lang", "val",
                u"pt-BR");

    // ... and reopening the file must give the field its pt-BR format back.
    uno::Reference<text::XTextFieldsSupplier> xTextFields(mxComponent, uno::UNO_QUERY_THROW);
    uno::Reference<container::XEnumeration> xFields(
        xTextFields->getTextFields()->createEnumeration());
    uno::Reference<beans::XPropertySet> xReloaded(xFields->nextElement(), uno::UNO_QUERY_THROW);
    uno::Reference<util::XNumberFormatsSupplier> xReloadedNumbers(mxComponent,
                                                                  uno::UNO_QUERY_THROW);
    lang::Locale aLocale;
    xReloadedNumbers->getNumberFormats()
        ->getByKey(xReloaded->getPropertyValue(u"NumberFormat"_ustr).get<sal_Int32>())
        ->getPropertyValue(u"Locale"_ustr) >>= aLocale;
    CPPUNIT_ASSERT_EQUAL(u"pt"_ustr, aLocale.Language);
    CPPUNIT_ASSERT_EQUAL(u"BR"_ustr, aLocale.Country);
}

CPPUNIT_TEST_FIXTURE(Test, testTdf146973_perFieldDateLocale)
{
    // Word file: two date fields in one paragraph - English (explicit en-US) and
    // Ukrainian (inherited from the uk-UA document default). Each field's language
    // must survive a roundtrip instead of both collapsing to the document default.
    createSwDoc("tdf146973_signatureBlock.docx");
    save(TestFilter::DOCX);
    xmlDocUniquePtr pXmlDoc = parseExport(u"word/document.xml"_ustr);

    // Without the import fix both fields imported with the document locale, so the
    // English field's date reverted to Ukrainian (a single locale for both).
    assertXPath(pXmlDoc, "(//w:r[w:instrText])[1]/w:rPr/w:lang", "val", u"en-US");
    assertXPath(pXmlDoc, "(//w:r[w:instrText])[2]/w:rPr/w:lang", "val", u"uk-UA");
}

CPPUNIT_TEST_FIXTURE(Test, testTdf109308_dropCap)
{
    // Given a paragraph starting with a drop cap three lines tall
    createSwDoc("tdf109308_dropCap.fodt");
    save(TestFilter::DOCX);

    // Word wants the initial in a framed paragraph of its own, followed by a paragraph
    // with the rest of the text. Without the fix the drop cap was not written at all.
    xmlDocUniquePtr pXmlDoc = parseExport(u"word/document.xml"_ustr);
    assertXPath(pXmlDoc, "/w:document/w:body/w:p[1]/w:pPr/w:framePr", "dropCap", u"drop");
    assertXPath(pXmlDoc, "/w:document/w:body/w:p[1]/w:pPr/w:framePr", "lines", u"3");
    assertXPath(pXmlDoc, "/w:document/w:body/w:p[1]/w:pPr/w:framePr", "hSpace", u"283");
    assertXPathContent(pXmlDoc, "/w:document/w:body/w:p[1]/w:r/w:t", u"L");

    // Word does not enlarge the initial itself, so the size of it has to be written out:
    // in half-points, well above the 24 of the 12pt body text
    assertXPath(pXmlDoc, "/w:document/w:body/w:p[1]/w:pPr/w:spacing", "lineRule", u"exact");
    CPPUNIT_ASSERT_GREATER(
        sal_Int32(24),
        getXPath(pXmlDoc, "/w:document/w:body/w:p[1]/w:r/w:rPr/w:sz", "val").toInt32());

    // and the text the initial was taken from stays in the paragraph that follows
    CPPUNIT_ASSERT(
        getXPathContent(pXmlDoc, "/w:document/w:body/w:p[2]/w:r/w:t").startsWith("orem ipsum"));
}

CPPUNIT_TEST_FIXTURE(Test, testTdf109308_dropCapRoundtrip)
{
    createSwDoc("tdf109308_dropCap.fodt");
    saveAndReload(TestFilter::DOCX);

    // The two paragraphs Word needs have to come back as the single one they were
    CPPUNIT_ASSERT_EQUAL(1, getParagraphs());

    uno::Reference<beans::XPropertySet> xParagraph(getParagraph(1), uno::UNO_QUERY);
    auto aDropCap = getProperty<css::style::DropCapFormat>(xParagraph, u"DropCapFormat"_ustr);
    CPPUNIT_ASSERT_EQUAL(sal_Int8(3), aDropCap.Lines);
    CPPUNIT_ASSERT_EQUAL(sal_Int8(1), aDropCap.Count);
    CPPUNIT_ASSERT_EQUAL(sal_Int16(499), aDropCap.Distance);
}

CPPUNIT_TEST_FIXTURE(Test, testTdf109308_dropCapHyperlink)
{
    // Given a paragraph with a drop cap whose whole text is one hyperlink
    createSwDoc("tdf109308_dropCapHyperlink.fodt");
    save(TestFilter::DOCX);

    // The initial cannot be given a paragraph of its own here, because the hyperlink
    // wraps the runs of both paragraphs and the first paragraph would have to end inside
    // it. Without the fix the file was written that way and could not be opened again.
    xmlDocUniquePtr pXmlDoc = parseExport(u"word/document.xml"_ustr);
    assertXPath(pXmlDoc, "/w:document/w:body/w:p", 1);
    assertXPath(pXmlDoc, "//w:framePr", 0);
    assertXPath(pXmlDoc, "/w:document/w:body/w:p[1]/w:hyperlink", 1);
}

CPPUNIT_TEST_FIXTURE(Test, testTdf109308_dropCapRuby)
{
    // Given a paragraph with a drop cap whose whole text carries a ruby
    createSwDoc("tdf109308_dropCapRuby.fodt");
    save(TestFilter::DOCX);

    // The initial cannot be given a paragraph of its own here either, because the ruby
    // wraps the runs of both paragraphs and the first paragraph would have to end between
    // the ruby base and the end of the ruby, which is a file that does not open.
    xmlDocUniquePtr pXmlDoc = parseExport(u"word/document.xml"_ustr);
    assertXPath(pXmlDoc, "/w:document/w:body/w:p", 1);
    assertXPath(pXmlDoc, "//w:framePr", 0);
    assertXPath(pXmlDoc, "/w:document/w:body/w:p[1]/w:r/w:ruby", 1);
}

CPPUNIT_TEST_FIXTURE(Test, testTdf109308_dropCapSdt)
{
    // Given a paragraph with a drop cap whose initial sits in a structured document tag
    // that the document model cannot show, so it is only known from a grab bag
    createSwDoc("tdf109308_dropCapSdt.docx");
    save(TestFilter::DOCX);

    // The tag wraps the runs, so the paragraph cannot be split for the initial. The size
    // of a drop cap has to be given up with the frame, or the file would open with a large
    // letter in the middle of a sentence.
    xmlDocUniquePtr pXmlDoc = parseExport(u"word/document.xml"_ustr);
    assertXPath(pXmlDoc, "//w:framePr", 0);
    assertXPath(pXmlDoc, "/w:document/w:body/w:p[1]//w:sdt", 1);
    assertXPath(pXmlDoc, "/w:document/w:body/w:p[1]//w:r[1]/w:rPr/w:sz", 0);
}

CPPUNIT_TEST_FIXTURE(Test, testTdf109308_dropCapNumbered)
{
    // Given a numbered paragraph that starts with a drop cap, where the list comes from
    // the paragraph style
    createSwDoc("tdf109308_dropCapNumbered.docx");
    save(TestFilter::DOCX);

    xmlDocUniquePtr pXmlDoc = parseExport(u"word/document.xml"_ustr);
    assertXPath(pXmlDoc, "/w:document/w:body/w:p[1]/w:pPr/w:framePr", "dropCap", u"drop");

    // The paragraph that frames the initial carries the paragraph style, so it has to be
    // taken out of the list again, or the number would be shown twice. Without the fix
    // nothing did that and the initial got a number of its own.
    assertXPath(pXmlDoc, "/w:document/w:body/w:p[1]/w:pPr/w:numPr/w:numId", "val", u"0");

    // The number belongs in front of the text, which is in the paragraph that follows
    assertXPath(pXmlDoc, "/w:document/w:body/w:p[2]/w:pPr/w:numPr/w:numId", "val", u"1");
}

CPPUNIT_TEST_FIXTURE(Test, testTdf146973_rtlDateLocale)
{
    // The runs of this Arabic date field only set a complex script language (w:lang w:bidi),
    // while the western language of the document defaults to en-GB.
    createSwDoc("tdf146973_arabicDateField.docx");
    saveAndReload(TestFilter::DOCX);

    uno::Reference<text::XTextFieldsSupplier> xTextFields(mxComponent, uno::UNO_QUERY_THROW);
    uno::Reference<container::XEnumeration> xFields(
        xTextFields->getTextFields()->createEnumeration());
    uno::Reference<beans::XPropertySet> xField(xFields->nextElement(), uno::UNO_QUERY_THROW);
    sal_Int32 nFormat = 0;
    xField->getPropertyValue(u"NumberFormat"_ustr) >>= nFormat;

    uno::Reference<util::XNumberFormatsSupplier> xNumberSupplier(mxComponent, uno::UNO_QUERY_THROW);
    lang::Locale aLocale;
    xNumberSupplier->getNumberFormats()->getByKey(nFormat)->getPropertyValue(u"Locale"_ustr)
        >>= aLocale;

    // Without the fix this was en-GB, so the date got English month names.
    CPPUNIT_ASSERT_EQUAL(u"ar"_ustr, aLocale.Language);
    CPPUNIT_ASSERT_EQUAL(u"AE"_ustr, aLocale.Country);

    // Arabic is a complex script language, so it must be exported as w:bidi.
    // Without the fix the run's western language was set to Arabic instead.
    xmlDocUniquePtr pXmlDoc = parseExport(u"word/document.xml"_ustr);
    assertXPath(pXmlDoc, "(//w:r[w:instrText])[1]/w:rPr/w:lang", "bidi", u"ar-AE");
    assertXPathNoAttribute(pXmlDoc, "(//w:r[w:instrText])[1]/w:rPr/w:lang", "val");
}

CPPUNIT_TEST_FIXTURE(Test, testTableAlignmentFromTableStyle)
{
    // The first table takes its alignment from the w:jc of its table style, the second one
    // overrides the w:jc of its style with a direct one.
    auto verify = [this]()
    {
        uno::Reference<text::XTextTablesSupplier> xSupplier(mxComponent, uno::UNO_QUERY_THROW);
        uno::Reference<container::XNameAccess> xTables = xSupplier->getTextTables();

        // Without the accompanying fix in place, this test would have failed with:
        // - Expected: 2
        // - Actual  : 7
        // i.e. the table was left aligned, the w:jc of the table style having been dropped.
        CPPUNIT_ASSERT_EQUAL(
            text::HoriOrientation::CENTER,
            getProperty<sal_Int16>(xTables->getByName(u"Table1"_ustr), u"HoriOrient"_ustr));
        CPPUNIT_ASSERT_EQUAL(
            text::HoriOrientation::LEFT_AND_WIDTH,
            getProperty<sal_Int16>(xTables->getByName(u"Table2"_ustr), u"HoriOrient"_ustr));
    };

    createSwDoc("table-style-jc.docx");
    verify();
    saveAndReload(TestFilter::DOCX);
    verify();
}

CPPUNIT_TEST_FIXTURE(Test, testEquationFontSizeFromRunsOnly)
{
    // Runs of different sizes give the formula the largest of them. A size elsewhere in the
    // formula, such as in the control properties of a fraction, is not a run size.
    createSwDoc("math-font-size-mixed.docx");

    const sal_Int16 aExpectedSizes[] = { 12, 12 };
    for (size_t i = 0; i < std::size(aExpectedSizes); ++i)
    {
        uno::Reference<document::XEmbeddedObjectSupplier2> xFormula(getShape(i + 1),
                                                                    uno::UNO_QUERY);
        CPPUNIT_ASSERT(xFormula.is());
        CPPUNIT_ASSERT_EQUAL(
            aExpectedSizes[i],
            getProperty<sal_Int16>(xFormula->getEmbeddedObject(), u"BaseFontHeight"_ustr));
    }
}

CPPUNIT_TEST_FIXTURE(Test, testEquationFontSizeOnEveryConstruct)
{
    createSwDoc("math-construct-sizes.docx");
    save(TestFilter::DOCX);
    xmlDocUniquePtr pXmlDoc = parseExport(u"word/document.xml"_ustr);

    // Every construct carries the size of the formula in its control properties, so the
    // parts it draws itself come out at that size
    assertXPath(pXmlDoc, "//w:p[1]//m:sSub/m:sSubPr/m:ctrlPr/w:rPr/w:sz", "val", u"28");
    assertXPath(pXmlDoc, "//w:p[2]//m:sSup/m:sSupPr/m:ctrlPr/w:rPr/w:sz", "val", u"28");
    assertXPath(pXmlDoc, "//w:p[3]//m:sSubSup/m:sSubSupPr/m:ctrlPr/w:rPr/w:sz", "val", u"28");
    assertXPath(pXmlDoc, "//w:p[4]//m:sPre/m:sPrePr/m:ctrlPr/w:rPr/w:sz", "val", u"28");
    assertXPath(pXmlDoc, "//w:p[5]//m:limLow/m:limLowPr/m:ctrlPr/w:rPr/w:sz", "val", u"28");
    assertXPath(pXmlDoc, "//w:p[6]//m:limUpp/m:limUppPr/m:ctrlPr/w:rPr/w:sz", "val", u"28");
    assertXPath(pXmlDoc, "//w:p[7]//m:func/m:funcPr/m:ctrlPr/w:rPr/w:sz", "val", u"28");
    assertXPath(pXmlDoc, "//w:p[7]//m:limLow/m:limLowPr/m:ctrlPr/w:rPr/w:sz", "val", u"28");
    assertXPath(pXmlDoc, "//w:p[8]//m:m/m:mPr/m:ctrlPr/w:rPr/w:sz", "val", u"28");
    assertXPath(pXmlDoc, "//w:p[9]//m:eqArr/m:eqArrPr/m:ctrlPr/w:rPr/w:sz", "val", u"28");
    assertXPath(pXmlDoc, "//w:p[10]//m:limUpp/m:limUppPr/m:ctrlPr/w:rPr/w:sz", "val", u"28");
    assertXPath(pXmlDoc, "//w:p[11]//m:rad/m:radPr/m:ctrlPr/w:rPr/w:sz", "val", u"28");
}

CPPUNIT_TEST_FIXTURE(Test, testEquationBlankAndFirstEdition)
{
    createSwDoc("math-construct-sizes.docx");
    uno::Reference<document::XEmbeddedObjectSupplier2> xFormula(getShape(1), uno::UNO_QUERY);
    CPPUNIT_ASSERT(xFormula.is());
    uno::Reference<beans::XPropertySet> xModel(xFormula->getEmbeddedObject(), uno::UNO_QUERY);
    xModel->setPropertyValue(u"Formula"_ustr, uno::Any(u"a ~ b"_ustr));
    save(TestFilter::DOCX_2007);
    xmlDocUniquePtr pXmlDoc = parseExport(u"word/document.xml"_ustr);

    // A blank draws no glyph, but it still takes up space at the size of the formula
    assertXPath(pXmlDoc, "//w:p[1]//m:r[m:t=' ']/w:rPr/w:sz", "val", u"28");
    // The first edition of OOXML names the math font on every run
    assertXPath(pXmlDoc, "//w:p[1]//m:r[m:t='a']/w:rPr/w:rFonts", "ascii", u"Cambria Math");
}

CPPUNIT_TEST_FIXTURE(Test, testEquationFontSize)
{
    // Each equation is drawn at the size its run properties give it, and an equation whose runs
    // give none takes the 11pt of the text around it. Without the fix all three came out at the
    // 12pt default of the formula editor.
    createSwDoc("math-font-size.docx");

    const sal_Int16 aExpectedSizes[] = { 8, 11, 20 };
    for (size_t i = 0; i < std::size(aExpectedSizes); ++i)
    {
        uno::Reference<document::XEmbeddedObjectSupplier2> xFormula(getShape(i + 1),
                                                                    uno::UNO_QUERY);
        CPPUNIT_ASSERT(xFormula.is());
        CPPUNIT_ASSERT_EQUAL(
            aExpectedSizes[i],
            getProperty<sal_Int16>(xFormula->getEmbeddedObject(), u"BaseFontHeight"_ustr));
    }

    save(TestFilter::DOCX);

    xmlDocUniquePtr pXmlDoc = parseExport(u"word/document.xml"_ustr);
    // The size goes back out on the equation's runs, in half points, so the sizes survive a
    // round trip. Without the fix the export wrote no size at all.
    assertXPath(pXmlDoc, "//w:p[1]/m:oMath/m:r/w:rPr/w:sz", "val", u"16");
    assertXPath(pXmlDoc, "//w:p[2]/m:oMath/m:r/w:rPr/w:sz", "val", u"22");
    assertXPath(pXmlDoc, "//w:p[3]/m:oMath/m:f/m:num/m:r/w:rPr/w:sz", "val", u"40");
    // The fraction bar is drawn by the fraction itself, and takes its size from the control
    // properties rather than from the runs above and below it.
    assertXPath(pXmlDoc, "//w:p[3]/m:oMath/m:f/m:fPr/m:ctrlPr/w:rPr/w:sz", "val", u"40");
}

// A diagram that refers to its parts with a:relIds, in the main DrawingML namespace, is read, and
// it is saved to DOCX with dgm:relIds and the text of its nodes.
CPPUNIT_TEST_FIXTURE(Test, testDiagramReferenceInMainNamespace)
{
    createSwDoc("smartart-relids-main-namespace.docx");

    // Without the fix in place, this test would have failed,
    // because the diagram was omitted
    CPPUNIT_ASSERT_EQUAL(1, getShapes());

    save(TestFilter::DOCX);
    xmlDocUniquePtr pDocument = parseExport(u"word/document.xml"_ustr);
    assertXPath(pDocument, "//a:graphicData/dgm:relIds", 1);
    xmlDocUniquePtr pData = parseExport(u"word/diagrams/data1.xml"_ustr);
    assertXPath(pData, "//a:t[.='One']", 1);
}

CPPUNIT_TEST_FIXTURE(Test, testTextBoxInTextFrame)
{
    // A text frame with a padding of 0.2 inches holds a picture, then a shape that has a text box.
    createSwDoc("text-box-in-text-frame.fodt");
    save(TestFilter::DOCX);

    // The shape is written beside the frame, because a text box cannot hold another one.
    xmlDocUniquePtr pXmlDoc = parseExport(u"word/document.xml"_ustr);
    assertXPath(pXmlDoc, "//wps:wsp", 2);
    assertXPath(pXmlDoc, "//wps:wsp//wps:wsp", 0);
    assertXPath(pXmlDoc, "//wps:wsp[wps:txbx//pic:pic]/wps:bodyPr", "lIns", u"182880");
}

CPPUNIT_TEST_FIXTURE(Test, testOleObjectShapeTypeId)
{
    // An OLE object is saved to DOCX with the picture frame shape type, and its id has the
    // "_x0000_t<number>" form. A file with a different kind of id becomes invalid when the
    // object is in a text box in a table cell.
    createSwDoc("ole-in-text-box-in-table.doc");

    save(TestFilter::DOCX);
    xmlDocUniquePtr pXmlDoc = parseExport(u"word/document.xml"_ustr);
    // Without the fix in place, this test would have failed with
    // - Expected: _x0000_t75
    // - Actual  : _x0000_tole_rId2
    assertXPath(pXmlDoc, "//w:tbl//mc:Choice//w:object/v:shapetype", "id", u"_x0000_t75");
    assertXPath(pXmlDoc, "//w:tbl//mc:Choice//w:object/v:shapetype", "spt", u"75");
    assertXPath(pXmlDoc, "//w:tbl//mc:Choice//w:object/v:shape", "type", u"_x0000_t75");
}

CPPUNIT_TEST_FIXTURE(Test, testOleObjectShapeIdUniqueInDocument)
{
    // Each OLE object saved to DOCX has its own shape id in the whole document, even when the objects
    // are in different parts.
    createSwDoc("2129393649.docx");

    save(TestFilter::DOCX);
    xmlDocUniquePtr pHeader2 = parseExport(u"word/header2.xml"_ustr);
    xmlDocUniquePtr pHeader3 = parseExport(u"word/header3.xml"_ustr);
    const OUString sShapeId2 = getXPath(pHeader2, "//o:OLEObject", "ShapeID");
    const OUString sShapeId3 = getXPath(pHeader3, "//o:OLEObject", "ShapeID");
    assertXPath(pHeader2, "//w:object/v:shape", "id", sShapeId2);
    assertXPath(pHeader3, "//w:object/v:shape", "id", sShapeId3);
    // Without the fix in place, both objects had the same shape id.
    CPPUNIT_ASSERT(sShapeId2 != sShapeId3);
}

CPPUNIT_TEST_FIXTURE(Test, testTdf44451DocxTranslatedCaption)
{
    createSwDoc("../../../core/fields/data/tdf44451-comment-40.odt");
    SwDoc* pDoc = getSwDoc();
    SwWrtShell* pWrtShell = getSwDocShell()->GetWrtShell();
    CPPUNIT_ASSERT(pDoc);
    CPPUNIT_ASSERT(pWrtShell);

    pWrtShell->SttEndDoc(false);
    pWrtShell->SplitNode();
    // Content-format references use the full bookmark, as do Page and Above/Below references.
    CPPUNIT_ASSERT(InsertReference(*pWrtShell, u"Illustration"_ustr, RefFieldFormat::Content));
    UpdateFields(*pDoc);

    auto* pReference = GetCurrentReference(*pWrtShell);
    CPPUNIT_ASSERT(pReference);

    pWrtShell->SplitNode();
    CPPUNIT_ASSERT(
        InsertReference(*pWrtShell, u"Illustration"_ustr, RefFieldFormat::CategoryAndNumber));
    UpdateFields(*pDoc);

    pReference = GetCurrentReference(*pWrtShell);
    CPPUNIT_ASSERT(pReference);
    CPPUNIT_ASSERT_EQUAL(u"Ilustración 1"_ustr, pReference->GetPar2());

    saveAndReload(TestFilter::DOCX);

    pDoc = getSwDoc();
    pWrtShell = getSwDocShell()->GetWrtShell();
    CPPUNIT_ASSERT(pDoc);
    CPPUNIT_ASSERT(pWrtShell);
    pWrtShell->SttEndDoc(false);
    UpdateFields(*pDoc);

    pReference = GetCurrentReference(*pWrtShell);
    CPPUNIT_ASSERT(pReference);
    CPPUNIT_ASSERT_EQUAL(u"Ilustración 1"_ustr, pReference->GetPar2());

    pWrtShell->Left(SwCursorSkipMode::Chars, /*bSelect=*/false, 2, /*bBasicCall=*/false);
    pReference = GetCurrentReference(*pWrtShell);
    CPPUNIT_ASSERT(pReference);
    CPPUNIT_ASSERT_EQUAL(RefFieldFormat::Content, pReference->GetFormat());
    // Before export, Content includes the hard line break before the label as a space.
    // The _full bookmark starts at the label, so the reloaded reference omits it.
    CPPUNIT_ASSERT_EQUAL(u"Ilustración 1: test"_ustr, pReference->GetPar2());

    xmlDocUniquePtr pXmlDoc = parseExport(u"word/document.xml"_ustr);
    static constexpr char sLabelAndNumberStartChoice[]
        = "//mc:Choice//w:bookmarkStart[@w:name='Ref_Illustration0_label_and_number']";
    static constexpr char sLabelAndNumberEndChoice[]
        = "//mc:Choice//w:bookmarkEnd[@w:id=//mc:Choice//w:bookmarkStart["
          "@w:name='Ref_Illustration0_label_and_number']/@w:id]";
    static constexpr char sLabelAndNumberStartFallback[]
        = "//mc:Fallback//w:bookmarkStart[@w:name='Ref_Illustration0_label_and_number']";
    static constexpr char sLabelAndNumberEndFallback[]
        = "//mc:Fallback//w:bookmarkEnd[@w:id=//mc:Fallback//w:bookmarkStart["
          "@w:name='Ref_Illustration0_label_and_number']/@w:id]";
    CPPUNIT_ASSERT_EQUAL(1, countXPathNodes(pXmlDoc, sLabelAndNumberStartChoice));
    CPPUNIT_ASSERT_EQUAL(1, countXPathNodes(pXmlDoc, sLabelAndNumberEndChoice));
    CPPUNIT_ASSERT_EQUAL(1, countXPathNodes(pXmlDoc, sLabelAndNumberStartFallback));
    CPPUNIT_ASSERT_EQUAL(1, countXPathNodes(pXmlDoc, sLabelAndNumberEndFallback));
    static constexpr char sFullStartChoice[]
        = "//mc:Choice//w:bookmarkStart[@w:name='Ref_Illustration0_full']";
    static constexpr char sFullEndChoice[]
        = "//mc:Choice//w:bookmarkEnd[@w:id=//mc:Choice//w:bookmarkStart["
          "@w:name='Ref_Illustration0_full']/@w:id]";
    static constexpr char sFullStartFallback[]
        = "//mc:Fallback//w:bookmarkStart[@w:name='Ref_Illustration0_full']";
    static constexpr char sFullEndFallback[]
        = "//mc:Fallback//w:bookmarkEnd[@w:id=//mc:Fallback//w:bookmarkStart["
          "@w:name='Ref_Illustration0_full']/@w:id]";
    CPPUNIT_ASSERT_EQUAL(1, countXPathNodes(pXmlDoc, sFullStartChoice));
    CPPUNIT_ASSERT_EQUAL(1, countXPathNodes(pXmlDoc, sFullEndChoice));
    CPPUNIT_ASSERT_EQUAL(1, countXPathNodes(pXmlDoc, sFullStartFallback));
    CPPUNIT_ASSERT_EQUAL(1, countXPathNodes(pXmlDoc, sFullEndFallback));
}

CPPUNIT_TEST_FIXTURE(Test, testContentControlAroundNote)
{
    // Each footnote and endnote has its whole text in a content control.
    createSwDoc("content-control-around-note.docx");
    saveAndReload(TestFilter::DOCX);

    // The first two notes are the separators.
    xmlDocUniquePtr pFootnotes = parseExport(u"word/footnotes.xml"_ustr);
    assertXPath(pFootnotes, "/w:footnotes/w:footnote[3]/w:sdt/w:sdtContent/w:p", 1);
    assertXPath(pFootnotes, "/w:footnotes/w:footnote[4]/w:sdt/w:sdtContent/w:p", 1);

    xmlDocUniquePtr pEndnotes = parseExport(u"word/endnotes.xml"_ustr);
    assertXPath(pEndnotes, "/w:endnotes/w:endnote[3]/w:sdt/w:sdtContent/w:p", 1);
    assertXPath(pEndnotes, "/w:endnotes/w:endnote[4]/w:sdt/w:sdtContent/w:p", 1);
}

} // end of anonymous namespace
CPPUNIT_PLUGIN_IMPLEMENT();

/* vim:set shiftwidth=4 softtabstop=4 expandtab: */
