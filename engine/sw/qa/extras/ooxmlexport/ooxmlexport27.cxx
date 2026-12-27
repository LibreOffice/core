/* -*- Mode: C++; tab-width: 4; indent-tabs-mode: nil; c-basic-offset: 4 -*- */
/*
 * This file is part of the Collabora Office project.
 *
 * This Source Code Form is subject to the terms of the Mozilla Public
 * License, v. 2.0. If a copy of the MPL was not distributed with this
 * file, You can obtain one at http://mozilla.org/MPL/2.0/.
 */

#include <swmodeltestbase.hxx>

#include <com/sun/star/beans/XPropertySet.hpp>
#include <com/sun/star/beans/XPropertyState.hpp>
#include <com/sun/star/container/XEnumerationAccess.hpp>
#include <com/sun/star/document/XEmbeddedObjectSupplier2.hpp>
#include <com/sun/star/lang/XMultiServiceFactory.hpp>
#include <com/sun/star/text/WritingMode2.hpp>
#include <com/sun/star/text/XTextContent.hpp>
#include <com/sun/star/text/XTextFieldsSupplier.hpp>
#include <com/sun/star/text/XTextSectionsSupplier.hpp>
#include <com/sun/star/util/XNumberFormatsSupplier.hpp>
#include <com/sun/star/drawing/ShadingPattern.hpp>
#include <com/sun/star/frame/XStorable.hpp>
#include <com/sun/star/lang/XMultiServiceFactory.hpp>
#include <com/sun/star/style/DropCapFormat.hpp>
#include <cpo/task/XStatusIndicator.hpp>
#include <com/sun/star/text/HoriOrientation.hpp>
#include <com/sun/star/text/XTextTablesSupplier.hpp>
#include <com/sun/star/text/XTextDocument.hpp>

#include <comphelper/propertyvalue.hxx>
#include <docmodel/color/ComplexColor.hxx>
#include <docmodel/uno/UnoComplexColor.hxx>
#include <cppuhelper/implbase.hxx>

#include <IDocumentFieldsAccess.hxx>
#include <doc.hxx>
#include <pam.hxx>
#include <reffld.hxx>
#include <unotxdoc.hxx>
#include <docsh.hxx>
#include <IDocumentSettingAccess.hxx>
#include <wrtsh.hxx>

using namespace css;
using namespace ::cpo;
using namespace ::cpo::uno;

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

class ProgressRecorder : public cppu::WeakImplHelper<cpo::task::XStatusIndicator>
{
public:
    sal_Int32 mnStartCount = 0;
    sal_Int32 mnEndCount = 0;
    sal_Int32 mnLastValue = -1;
    OUString maText;

    void start(const OUString& rText, sal_Int32 /*nRange*/) override
    {
        ++mnStartCount;
        maText = rText;
    }
    void end() override { ++mnEndCount; }
    void setText(const OUString& rText) override { maText = rText; }
    void setValue(sal_Int32 nValue) override { mnLastValue = nValue; }
    void reset() override {}
};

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
    uno::Reference<style::XStyleFamilies> xStyleFamilies = xStylesSupplier->getStyleFamilies();
    uno::Reference<style::XStyleFamily> xStyles
        = xStyleFamilies->getStyleFamilyByName(u"ParagraphStyles"_ustr);
    uno::Reference<style::XStyle> xHeader(xStyles->getStyleByName(u"Header"_ustr));
    CPPUNIT_ASSERT_EQUAL(false, xHeader->getPropertyValue(u"ParaLineNumberCount"_ustr).get<bool>());
    uno::Reference<style::XStyle> xFooter(xStyles->getStyleByName(u"Footer"_ustr));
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
}

CPPUNIT_TEST_FIXTURE(Test, testTdf171527_flyInFramePr)
{
    // given a with a framePr'd image anchoring a drawing shape
    createSwDoc("tdf171527_flyInFramePr.doc");

    save(TestFilter::DOCX);

    xmlDocUniquePtr pXmlDoc = parseExport(u"word/document.xml"_ustr);
    // Without the fix, MS Word complained the file was corrupt.
    // Round-trip the framePr'd image as a framePr instead of as a drawingML
    assertXPath(pXmlDoc, "//w:body/w:p/w:pPr/w:framePr", 1);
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
    getParagraph(1, u"Inline: Wert 1"_ustr);
    // The text after 'Inline2: ' should be the stored value, not the empty display value
    getParagraph(2, u"Inline2: 1"_ustr);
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
    CPPUNIT_ASSERT_EQUAL(0, countXPathNodes(pXmlDoc, "/w:document/w:body/w:p/w:sdt/w:sdtContent/w:r[2]/w:sym"));
    // simply a <w:t> element with the symbol must exist instead
    assertXPathContent(pXmlDoc, "/w:document/w:body/w:p/w:sdt/w:sdtContent/w:r[2]/w:t", u"\xf04b");
}

CPPUNIT_TEST_FIXTURE(Test, testTdf146973_dateFieldNumberFormatLocale)
{
    // Given an en-US document with a fixed DATE field whose number format is pt-BR:
    createSwDoc();
    uno::Reference<util::XNumberFormatsSupplier> xNumberSupplier(mxComponent, uno::UNO_QUERY_THROW);
    lang::Locale aUSLocale;
    aUSLocale.Language = u"en"_ustr;
    aUSLocale.Country = u"US"_ustr;
    lang::Locale aBRLocale;
    aBRLocale.Language = u"pt"_ustr;
    aBRLocale.Country = u"BR"_ustr;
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
        ->getPropertyValue(u"Locale"_ustr)
        >>= aLocale;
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

CPPUNIT_TEST_FIXTURE(Test, testDocxSaveReportsProgress)
{
    createSwDoc();

    rtl::Reference<ProgressRecorder> xRecorder(new ProgressRecorder);
    cpo::uno::Sequence<beans::PropertyValue> aStoreArguments{
        comphelper::makePropertyValue(u"FilterName"_ustr, u"MS Word 2007 XML"_ustr),
        comphelper::makePropertyValue(
            u"StatusIndicator"_ustr, uno::Reference<task::XStatusIndicator>(xRecorder))
    };

    uno::Reference<frame::XStorable> xStorable(mxComponent, uno::UNO_QUERY_THROW);
    xStorable->storeToURL(maTempFile.GetURL(), aStoreArguments);

    CPPUNIT_ASSERT_EQUAL(static_cast<sal_Int32>(1), xRecorder->mnStartCount);
    CPPUNIT_ASSERT(xRecorder->mnLastValue >= 0);
    CPPUNIT_ASSERT_EQUAL(static_cast<sal_Int32>(1), xRecorder->mnEndCount);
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
    CPPUNIT_ASSERT(getXPathContent(pXmlDoc, "/w:document/w:body/w:p[2]/w:r/w:t")
                       .startsWith("orem ipsum"));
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

CPPUNIT_TEST_FIXTURE(Test, testCharStyleShadingPattern)
{
    // A character style whose shading is a 20 percent pattern.
    createSwDoc("special_styles.docx");

    // Without the fix a named character style had nowhere to keep the pattern, so the style
    // held only the color that the pattern and the fill blend into.
    uno::Reference<beans::XPropertySet> xStyle(
        getStyles(u"CharacterStyles"_ustr)->getStyleByName(u"Message Header Char"_ustr),
        uno::UNO_QUERY_THROW);
    CPPUNIT_ASSERT_EQUAL(sal_Int32(drawing::ShadingPattern::PCT20),
                         getProperty<sal_Int32>(xStyle, u"CharShadingValue"_ustr));
}

CPPUNIT_TEST_FIXTURE(Test, testShadingPatternKeepsFillColor)
{
    createSwDoc("char-style-shading-pattern.docx");

    save(TestFilter::DOCX);

    xmlDocUniquePtr pXmlDoc = parseExport(u"word/styles.xml"_ustr);
    // Without the fix a 15 percent shading was always written over white, so the yellow of this
    // style turned grey.
    assertXPath(pXmlDoc, "/w:styles/w:style[@w:styleId='Shaded']/w:rPr/w:shd", "fill",
                u"FFFF00");

    // This one blends red over white, which no 15 percent shading over black reaches, so it
    // keeps the color it shows rather than a shading that would paint something else.
    assertXPath(pXmlDoc, "/w:styles/w:style[@w:styleId='ShadedRed']/w:rPr/w:shd", "val",
                u"clear");
    assertXPath(pXmlDoc, "/w:styles/w:style[@w:styleId='ShadedRed']/w:rPr/w:shd", "fill",
                u"FFD8D8");
}

CPPUNIT_TEST_FIXTURE(Test, testShadingPatternsOtherThanPct15)
{
    createSwDoc("char-shading-patterns.docx");

    save(TestFilter::DOCX);

    xmlDocUniquePtr pXmlDoc = parseExport(u"word/styles.xml"_ustr);
    // Without the fix only a 15 percent shading was written back as a shading, and every other
    // one came out as a plain fill of the color it blends into.
    assertXPath(pXmlDoc, "/w:styles/w:style[@w:styleId='Pct35Yellow']/w:rPr/w:shd", "val",
                u"pct35");
    assertXPath(pXmlDoc, "/w:styles/w:style[@w:styleId='Pct35Yellow']/w:rPr/w:shd", "fill",
                u"FFFF00");

    assertXPath(pXmlDoc, "/w:styles/w:style[@w:styleId='DiagStripe']/w:rPr/w:shd", "val",
                u"diagStripe");
    assertXPath(pXmlDoc, "/w:styles/w:style[@w:styleId='DiagStripe']/w:rPr/w:shd", "fill",
                u"00FF00");

    // A solid shading paints its own color over the whole fill, so that color is the one the
    // style shows.
    assertXPath(pXmlDoc, "/w:styles/w:style[@w:styleId='SolidRed']/w:rPr/w:shd", "val", u"solid");
    assertXPath(pXmlDoc, "/w:styles/w:style[@w:styleId='SolidRed']/w:rPr/w:shd", "color",
                u"FF0000");
}

CPPUNIT_TEST_FIXTURE(Test, testCharShadingRoundTripOnSavedFile)
{
    // A run shaded with a 15 percent pattern, in a file that was saved out in this format
    // rather than built by hand for the test.
    createSwDoc("fdo65400.docx");

    save(TestFilter::DOCX);

    xmlDocUniquePtr pXmlDoc = parseExport(u"word/document.xml"_ustr);
    // A 15 percent pattern over white blends to the grey the brush item holds, and the fill
    // worked back out of that grey is white again, so the run goes out as it came in.
    assertXPath(pXmlDoc, "//w:r/w:rPr/w:shd[@w:val='pct15']", 1);
    assertXPath(pXmlDoc, "//w:r/w:rPr/w:shd[@w:val='pct15']", "color", u"auto");
    assertXPath(pXmlDoc, "//w:r/w:rPr/w:shd[@w:val='pct15']", "fill", u"FFFFFF");
}

CPPUNIT_TEST_FIXTURE(Test, testCharShadingThemeFill)
{
    createSwDoc("char-shading-theme-fill.docx");

    save(TestFilter::DOCX);

    xmlDocUniquePtr pXmlDoc = parseExport(u"word/document.xml"_ustr);
    // Without the fix the theme color of a character shading was dropped and only the color it
    // resolves to came back, so the shading no longer followed the document theme.
    assertXPath(pXmlDoc, "/w:document/w:body/w:p[1]/w:r/w:rPr/w:shd", "themeFill", u"accent1");
    assertXPath(pXmlDoc, "/w:document/w:body/w:p[2]/w:r/w:rPr/w:shd", "themeFill", u"accent1");
    assertXPath(pXmlDoc, "/w:document/w:body/w:p[2]/w:r/w:rPr/w:shd", "themeFillTint", u"33");
}

CPPUNIT_TEST_FIXTURE(Test, testCharShadingThemeFillOnlyWithItsOwnFill)
{
    createSwDoc();

    // A run shaded with a 15 percent pattern over a color that no fill blends into, and a
    // theme color on top of that. The document is built here because no file in the corpus
    // carries a character shading of that shape.
    uno::Reference<text::XTextDocument> xTextDocument(mxComponent, uno::UNO_QUERY_THROW);
    xTextDocument->getText()->setString(u"shaded"_ustr);
    uno::Reference<beans::XPropertySet> xRun(getRun(getParagraph(1), 1), uno::UNO_QUERY_THROW);
    xRun->setPropertyValue(u"CharBackColor"_ustr, cpo::uno::Any(sal_Int32(0xffd8d8)));
    xRun->setPropertyValue(u"CharShadingValue"_ustr,
                           cpo::uno::Any(sal_Int32(drawing::ShadingPattern::PCT15)));
    model::ComplexColor aComplexColor;
    aComplexColor.setThemeColor(model::ThemeColorType::Accent1);
    xRun->setPropertyValue(u"CharBackgroundComplexColor"_ustr,
                           cpo::uno::Any(model::color::createXComplexColor(aComplexColor)));

    save(TestFilter::DOCX);

    xmlDocUniquePtr pXmlDoc = parseExport(u"word/document.xml"_ustr);
    // The color written is the one the pattern and the fill blend into, which the theme color
    // does not name, so the run goes out with that color alone.
    assertXPath(pXmlDoc, "//w:r/w:rPr/w:shd", "val", u"clear");
    assertXPath(pXmlDoc, "//w:r/w:rPr/w:shd", "fill", u"FFD8D8");
    assertXPathNoAttribute(pXmlDoc, "//w:r/w:rPr/w:shd", "themeFill");
}

CPPUNIT_TEST_FIXTURE(Test, testCellBorderThemeColor)
{
    // A cell whose borders name a theme color, one of them with a tint, one with a shade, and
    // one border with a plain color.
    createSwDoc("cell-border-theme-color.docx");

    save(TestFilter::DOCX);

    xmlDocUniquePtr pXmlDoc = parseExport(u"word/document.xml"_ustr);
    // Without the fix the theme color was read but never reached the cell, so only the color it
    // resolves to came back and the borders stopped following the document theme.
    assertXPath(pXmlDoc, "//w:tcBorders/w:top", "themeColor", u"accent1");
    assertXPath(pXmlDoc, "//w:tcBorders/w:top", "themeTint", u"33");
    assertXPath(pXmlDoc, "//w:tcBorders/w:start", "themeColor", u"accent2");
    assertXPath(pXmlDoc, "//w:tcBorders/w:start", "themeShade", u"80");
    assertXPath(pXmlDoc, "//w:tcBorders/w:end", "themeColor", u"accent3");

    // The border that names no theme color keeps only its own color.
    assertXPathNoAttribute(pXmlDoc, "//w:tcBorders/w:bottom", "themeColor");
}

CPPUNIT_TEST_FIXTURE(Test, testHyperlinkKeepsNoEmptyStyledSpan)
{
    // Hyperlink fields whose text already carries the hyperlink character style.
    createSwDoc("fdo76597.docx");

    save(TestFilter::ODT);

    xmlDocUniquePtr pXmlDoc = parseExport(u"content.xml"_ustr);
    // Resetting the character style of such a run was refused, because it was asked for by
    // the name an English user interface shows rather than the one the API knows, so every
    // hyperlink left an empty styled span behind.
    // Without the fix there were 42 of them, one per hyperlink.
    assertXPath(pXmlDoc, "//text:span[@text:style-name='Internet_20_link']", 0);
}

CPPUNIT_TEST_FIXTURE(Test, testTableAlignmentFromTableStyle)
{
    // The first table takes its alignment from the w:jc of its table style, the second one
    // overrides the w:jc of its style with a direct one, and the third one takes it from a
    // style that spells the very same thing as w:trPr/w:jc instead of w:tblPr/w:jc.
    auto verify = [this]() {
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
        // Without the accompanying fix in place, this test would have failed with:
        // - Expected: 2
        // - Actual  : 7
        // i.e. a w:trPr directly under a w:style was dropped whole, so the row spelling of
        // the table's alignment never reached the style.
        CPPUNIT_ASSERT_EQUAL(
            text::HoriOrientation::CENTER,
            getProperty<sal_Int16>(xTables->getByName(u"Table3"_ustr), u"HoriOrient"_ustr));
    };

    createSwDoc("table-style-jc.docx");
    verify();
    saveAndReload(TestFilter::DOCX);
    verify();
}

CPPUNIT_TEST_FIXTURE(Test, testTableStyleJcStaysInStyle)
{
    createSwDoc("table-style-jc.docx");
    save(TestFilter::DOCX);

    xmlDocUniquePtr pXmlStyles = parseExport(u"word/styles.xml"_ustr);
    // Without the accompanying fix in place, this test would have failed, as the table style
    // was written back without its w:jc, the alignment having been dropped from the style.
    assertXPath(pXmlStyles, "/w:styles/w:style[@w:styleId='CenteredTable']/w:tblPr/w:jc", "val",
                u"center");
    assertXPath(pXmlStyles, "/w:styles/w:style[@w:styleId='RightTable']/w:tblPr/w:jc", "val",
                u"right");
    // Word spells a table's alignment either in w:tblPr or in w:trPr; a style is written back
    // with the one it was written with, rather than having it moved to the other.
    assertXPath(pXmlStyles, "/w:styles/w:style[@w:styleId='RowCenteredTable']/w:trPr/w:jc", "val",
                u"center");
    assertXPath(pXmlStyles, "/w:styles/w:style[@w:styleId='RowCenteredTable']/w:tblPr/w:jc", 0);

    xmlDocUniquePtr pXmlDoc = parseExport(u"word/document.xml"_ustr);
    // The first table's alignment comes from its style, so the table itself must not claim it:
    // that would leave the style no longer in charge of the alignment it defines. Without the
    // fix there was a <w:jc w:val="center"/> here.
    assertXPath(pXmlDoc, "//w:tbl[1]/w:tblPr/w:jc", 0);
    // The second table really does override its style, so this one stays direct formatting.
    assertXPath(pXmlDoc, "//w:tbl[2]/w:tblPr/w:jc", "val", u"start");
    // The third table's alignment comes from its style too, whichever way the style spells it.
    assertXPath(pXmlDoc, "//w:tbl[3]/w:tblPr/w:jc", 0);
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

DECLARE_OOXMLEXPORT_TEST(testTdf138027_pageBreakAfterShape, "tdf138027_pageBreakAfterShape.docx")
{
    xmlDocUniquePtr pDump = parseLayoutDump();
    // The image and the textbox are on page 1, not after the page break on page 2
    assertXPath(pDump, "/root/page[1]/sorted_objs/fly", 2);
}

CPPUNIT_TEST_FIXTURE(Test, testTdf173709HyperlinkTitle)
{
    // The title of a hyperlink is its ScreenTip in DOCX (w:tooltip)
    createSwDoc("tdf173709-hyperlink-title.fodt");
    save(TestFilter::DOCX);

    xmlDocUniquePtr pXmlDoc = parseExport(u"word/document.xml"_ustr);
    assertXPath(pXmlDoc, "//w:p[1]/w:hyperlink", "tooltip", u"Example site");
    // Without the fix the tooltip was the Name, and it was dropped when the link has a target
    // frame
    assertXPath(pXmlDoc, "//w:p[2]/w:hyperlink", "tooltip", u"Another example site");
    assertXPath(pXmlDoc, "//w:p[2]/w:hyperlink", "tgtFrame", u"_blank");
    // Older documents have the ScreenTip in the Name
    assertXPath(pXmlDoc, "//w:p[3]/w:hyperlink", "tooltip", u"Old screen tip");

    // The ScreenTip is imported as the title
    saveAndReload(TestFilter::DOCX);
    CPPUNIT_ASSERT_EQUAL(
        u"Example site"_ustr,
        getProperty<OUString>(getRun(getParagraph(1), 2, u"example"_ustr), u"HyperLinkTitle"_ustr));
    CPPUNIT_ASSERT_EQUAL(
        u"Another example site"_ustr,
        getProperty<OUString>(getRun(getParagraph(2), 2, u"another"_ustr), u"HyperLinkTitle"_ustr));
    CPPUNIT_ASSERT_EQUAL(OUString(),
                         getProperty<OUString>(getRun(getParagraph(2), 2), u"HyperLinkName"_ustr));
}

DECLARE_OOXMLEXPORT_TEST(testTdf158349_SDTstreamStateStack, "tdf158349_SDTstreamStateStack.docx")
{
    // should load and reload without reporting a corrupt document
}

CPPUNIT_TEST_FIXTURE(Test, testStyleNamedAfterABuiltInStaysItsOwn)
{
    // The document has a paragraph style of its own called Default Paragraph Style, which is the
    // name a reader sees for the style every paragraph starts from.
    createSwDoc("style-named-after-a-builtin.docx");

    // Without the fix in place, this test would have failed with:
    // - Expected: Default Paragraph Style
    // - Actual  : Standard
    // i.e. the style of the document took the name Writer knows its own by, and the two became
    // one style.
    CPPUNIT_ASSERT_EQUAL(u"Default Paragraph Style"_ustr,
                         getProperty<OUString>(getParagraph(1), u"ParaStyleName"_ustr));
}

CPPUNIT_TEST_FIXTURE(Test, testParagraphStyleKeepsItsOwnName)
{
    // The document has a paragraph style called Quotation. A character style of that name is one
    // Writer supplies, and the paragraph style is a style of its own.
    createSwDoc("paragraph-style-named-after-character-style.docx");

    // Without the fix in place, this test would have failed with:
    // - Expected: Quotation
    // - Actual  : Citation
    // i.e. the paragraph took the name the character style of Writer is known by.
    CPPUNIT_ASSERT_EQUAL(u"Quotation"_ustr,
                         getProperty<OUString>(getParagraph(1), u"ParaStyleName"_ustr));
}

CPPUNIT_TEST_FIXTURE(Test, testFrameContentsStyleStaysOneStyle)
{
    // The text of a frame uses a style that Writer supplies. Saving names that style in the
    // document, so reading the document back has to find the same style again.
    createSwDoc("AnchorId.docx");
    saveAndReload(TestFilter::DOCX);
    save(TestFilter::DOCX);

    xmlDocUniquePtr pXmlDoc = parseExport(u"word/styles.xml"_ustr);
    // The name a reader sees for the style is translated, and the one the document is read by
    // is not, so the second reading did not recognise the style and made a copy of it under a
    // name that the application had to keep apart from the original.
    assertXPath(pXmlDoc, "/w:styles/w:style/w:name[@w:val='Frame Contents']", 1);
    assertXPath(pXmlDoc, "/w:styles/w:style/w:name[@w:val='Frame Contents (user)']", 0);
}

CPPUNIT_TEST_FIXTURE(Test, testHyphenationSettingsWithoutHyphenatedText)
{
    // The document states how wide the hyphenation zone is and where a hyphenated word may sit,
    // and it hyphenates nowhere. Those settings say how to hyphenate rather than whether to, so
    // they are read and written whatever the text does.
    createSwDoc("effect-extent-line-width.docx");

    uno::Reference<beans::XPropertySet> xStyle(
        getStyles(u"ParagraphStyles"_ustr)->getStyleByName(u"Standard"_ustr), uno::UNO_QUERY_THROW);
    CPPUNIT_ASSERT_EQUAL(sal_Int16(425), getProperty<sal_Int16>(xStyle, u"ParaHyphenationZone"_ustr));
    CPPUNIT_ASSERT(getProperty<bool>(xStyle, u"ParaHyphenationKeep"_ustr));
    CPPUNIT_ASSERT(getProperty<bool>(xStyle, u"ParaHyphenationKeepLine"_ustr));

    saveAndReload(TestFilter::DOCX);

    uno::Reference<beans::XPropertySet> xReloaded(
        getStyles(u"ParagraphStyles"_ustr)->getStyleByName(u"Standard"_ustr), uno::UNO_QUERY_THROW);
    CPPUNIT_ASSERT_EQUAL(sal_Int16(425),
                         getProperty<sal_Int16>(xReloaded, u"ParaHyphenationZone"_ustr));
    CPPUNIT_ASSERT(getProperty<bool>(xReloaded, u"ParaHyphenationKeep"_ustr));
    CPPUNIT_ASSERT(getProperty<bool>(xReloaded, u"ParaHyphenationKeepLine"_ustr));
}

CPPUNIT_TEST_FIXTURE(Test, testHyphenationZoneLeavesTheDefaultStyleAlone)
{
    // The document states how wide the hyphenation zone is and hyphenates nowhere. The default
    // style says nothing about whether to hyphenate, so a reader that turns hyphenation on
    // afterwards hyphenates the text.
    createSwDoc("a4andborders.docx");
    saveAndReload(TestFilter::DOCX);

    xmlDocUniquePtr pXmlDoc = parseExport(u"word/styles.xml"_ustr);
    assertXPath(pXmlDoc, "//w:style[@w:styleId='Normal']/w:pPr/w:suppressAutoHyphens", 0);
}

CPPUNIT_TEST_FIXTURE(Test, testParagraphKeepsUnstatedDirection)
{
    // The document names no direction for its paragraphs, so they read the way whatever holds
    // them reads.
    createSwDoc("cloud.docx");
    save(TestFilter::DOCX);

    xmlDocUniquePtr pXmlDoc = parseExport(u"word/document.xml"_ustr);
    // Naming left to right pinned the text to it, so a paragraph in a style that reads right to
    // left came back reading left to right. It also wrote the whole formatting of the style onto
    // the first paragraph, which the document had left to the style.
    assertXPath(pXmlDoc, "//w:pPr/w:bidi", 0);
    assertXPath(pXmlDoc, "/w:document/w:body/w:p[1]/w:pPr/w:jc", 0);
    assertXPath(pXmlDoc, "/w:document/w:body/w:p[1]/w:pPr/w:widowControl", 0);

    xmlDocUniquePtr pXmlStyles = parseExport(u"word/styles.xml"_ustr);
    assertXPath(pXmlStyles, "//w:pPr/w:bidi", 0);
}

CPPUNIT_TEST_FIXTURE(Test, testParagraphFollowingThePageInARightToLeftStyle)
{
    // The second paragraph is written in a style that reads right to left and follows the page
    // instead, and the page reads left to right. It keeps reading left to right.
    createSwDoc("paragraph-direction-follows-the-page.fodt");
    save(TestFilter::DOCX);

    xmlDocUniquePtr pXmlStyles = parseExport(u"word/styles.xml"_ustr);
    assertXPath(pXmlStyles, "//w:style[@w:styleId='Righttoleft']/w:pPr/w:bidi", "val", u"1");

    xmlDocUniquePtr pXmlDoc = parseExport(u"word/document.xml"_ustr);
    assertXPath(pXmlDoc, "/w:document/w:body/w:p[2]/w:pPr/w:bidi", "val", u"0");
}

CPPUNIT_TEST_FIXTURE(Test, testSectionKeepsUnstatedDirection)
{
    // The document names no direction for its sections, so they read the way the page reads.
    createSwDoc("default-sect-break-cols.docx");
    saveAndReload(TestFilter::DOCX);

    uno::Reference<text::XTextSectionsSupplier> xSupplier(mxComponent, uno::UNO_QUERY_THROW);
    uno::Reference<container::XIndexAccess> xSections(xSupplier->getTextSections(),
                                                      uno::UNO_QUERY_THROW);
    CPPUNIT_ASSERT(xSections->getCount() > 0);
    for (sal_Int32 i = 0; i < xSections->getCount(); ++i)
    {
        uno::Reference<beans::XPropertySet> xSection(xSections->getByIndex(i), uno::UNO_QUERY_THROW);
        // Saving states the direction of the page, and reading that back used to pin every
        // section to it, where the sections had said nothing of their own.
        CPPUNIT_ASSERT_EQUAL(sal_Int16(text::WritingMode2::CONTEXT),
                             getProperty<sal_Int16>(xSection, u"WritingMode"_ustr));
    }
}

CPPUNIT_TEST_FIXTURE(Test, testSectionKeepsUnstatedDirectionOnARightToLeftPage)
{
    // The same document on a page that reads right to left. The sections still name no direction
    // of their own, so they read the way the page reads.
    createSwDoc("default-sect-break-cols.docx");

    uno::Reference<beans::XPropertySet> xPageStyle(
        getStyles(u"PageStyles"_ustr)->getStyleByName(u"Standard"_ustr), uno::UNO_QUERY_THROW);
    xPageStyle->setPropertyValue(u"WritingMode"_ustr,
                                 uno::Any(sal_Int16(text::WritingMode2::RL_TB)));

    saveAndReload(TestFilter::DOCX);

    uno::Reference<beans::XPropertySet> xSavedPageStyle(
        getStyles(u"PageStyles"_ustr)->getStyleByName(u"Standard"_ustr), uno::UNO_QUERY_THROW);
    CPPUNIT_ASSERT_EQUAL(sal_Int16(text::WritingMode2::RL_TB),
                         getProperty<sal_Int16>(xSavedPageStyle, u"WritingMode"_ustr));

    uno::Reference<text::XTextSectionsSupplier> xSupplier(mxComponent, uno::UNO_QUERY_THROW);
    uno::Reference<container::XIndexAccess> xSections(xSupplier->getTextSections(),
                                                      uno::UNO_QUERY_THROW);
    CPPUNIT_ASSERT(xSections->getCount() > 0);
    for (sal_Int32 i = 0; i < xSections->getCount(); ++i)
    {
        uno::Reference<beans::XPropertySet> xSection(xSections->getByIndex(i), uno::UNO_QUERY_THROW);
        // Saving a right to left page states that direction in every section, and reading it
        // back used to pin each section to it.
        CPPUNIT_ASSERT_EQUAL(sal_Int16(text::WritingMode2::CONTEXT),
                             getProperty<sal_Int16>(xSection, u"WritingMode"_ustr));
    }
}

CPPUNIT_TEST_FIXTURE(Test, testFirstParagraphStatesOnlyItsOwn)
{
    // The first paragraph of this document states no formatting of its own and takes all of it
    // from its style.
    createSwDoc("AnchorId.docx");
    save(TestFilter::DOCX);

    xmlDocUniquePtr pXmlDoc = parseExport(u"word/document.xml"_ustr);
    // Setting the space that the first paragraph of a document keeps above it used to write out
    // everything its style states as well, as formatting of the paragraph itself.
    assertXPath(pXmlDoc, "/w:document/w:body/w:p[1]/w:pPr/w:suppressAutoHyphens", 0);
    assertXPath(pXmlDoc, "/w:document/w:body/w:p[1]/w:pPr/w:widowControl", 0);
    assertXPath(pXmlDoc, "/w:document/w:body/w:p[1]/w:pPr/w:jc", 0);
    // The space itself is still stated.
    assertXPath(pXmlDoc, "/w:document/w:body/w:p[1]/w:pPr/w:spacing", 1);
}

CPPUNIT_TEST_FIXTURE(Test, testDocGridCharSpaceStaysANumber)
{
    createSwDoc("cell-border-theme-color.docx");
    save(TestFilter::DOCX);

    xmlDocUniquePtr pXmlDoc = parseExport(u"word/document.xml"_ustr);
    // The width of a character cell is a whole number that may be below zero, and it was written
    // as the very large number the same pattern of bits stands for without a sign, which is out
    // of the range the format allows. Reading it back gave a grid of a different width.
    CPPUNIT_ASSERT_EQUAL(u"-4097"_ustr, getXPath(pXmlDoc, "//w:docGrid", "charSpace"));
}

CPPUNIT_TEST_FIXTURE(Test, testListIndentComesFromTheListLevel)
{
    // The paragraph is numbered through its style, and neither the paragraph nor any style
    // behind it states an indent of its own, so the indent it is shown with is the one the
    // level of the list states.
    createSwDoc("list-indent-from-the-paragraph-style.fodt");
    save(TestFilter::DOCX);

    xmlDocUniquePtr pXmlDoc = parseExport(u"word/document.xml"_ustr);
    // The indent used to be taken from the styles behind the paragraph, which state none, so
    // the item was written out standing at the edge of the text.
    assertXPath(pXmlDoc, "//w:p[w:pPr/w:pStyle[@w:val='ListAndIndents']][1]/w:pPr/w:ind",
                "start", u"754");
    assertXPath(pXmlDoc, "//w:p[w:pPr/w:pStyle[@w:val='ListAndIndents']][1]/w:pPr/w:ind",
                "hanging", u"397");
}

// A drawing shape keeps the distances its text holds from its edges over a save to DOCX.
CPPUNIT_TEST_FIXTURE(Test, testShapeTextDistancesSurviveASave)
{
    createSwDoc();
    uno::Reference<lang::XMultiServiceFactory> xFactory(mxComponent, uno::UNO_QUERY_THROW);
    uno::Reference<drawing::XShape> xShape(
        xFactory->createInstance(u"com.sun.star.drawing.RectangleShape"_ustr),
        uno::UNO_QUERY_THROW);
    xShape->setSize(awt::Size(5000, 3000));
    uno::Reference<text::XTextDocument> xTextDoc(mxComponent, uno::UNO_QUERY_THROW);
    uno::Reference<text::XText> xBodyText = xTextDoc->getText();
    uno::Reference<text::XTextContent> xContent(xShape, uno::UNO_QUERY_THROW);
    xBodyText->insertTextContent(xBodyText->getStart(), xContent, false);
    uno::Reference<text::XTextRange>(xShape, uno::UNO_QUERY_THROW)->setString(u"Text"_ustr);
    uno::Reference<beans::XPropertySet> xProps(xShape, uno::UNO_QUERY_THROW);
    xProps->setPropertyValue(u"TextLeftDistance"_ustr, uno::Any(sal_Int32(250)));
    xProps->setPropertyValue(u"TextRightDistance"_ustr, uno::Any(sal_Int32(250)));
    xProps->setPropertyValue(u"TextUpperDistance"_ustr, uno::Any(sal_Int32(125)));
    xProps->setPropertyValue(u"TextLowerDistance"_ustr, uno::Any(sal_Int32(125)));

    saveAndReload(TestFilter::DOCX);

    uno::Reference<beans::XPropertySet> xReloaded(getShape(1), uno::UNO_QUERY_THROW);
    CPPUNIT_ASSERT_EQUAL(sal_Int32(250),
                         xReloaded->getPropertyValue(u"TextLeftDistance"_ustr).get<sal_Int32>());
    CPPUNIT_ASSERT_EQUAL(sal_Int32(125),
                         xReloaded->getPropertyValue(u"TextUpperDistance"_ustr).get<sal_Int32>());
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
