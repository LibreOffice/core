/* -*- Mode: C++; tab-width: 4; indent-tabs-mode: nil; c-basic-offset: 4 -*- */
/*
 * This file is part of the Collabora Office project.
 *
 * This Source Code Form is subject to the terms of the Mozilla Public
 * License, v. 2.0. If a copy of the MPL was not distributed with this
 * file, You can obtain one at http://mozilla.org/MPL/2.0/.
 */

#include <com/sun/star/text/XParagraphCursor.hpp>
#include <reffld.hxx>
#include <com/sun/star/beans/PropertyValue.hpp>
#include <com/sun/star/beans/XPropertySet.hpp>
#include <com/sun/star/container/XIndexAccess.hpp>
#include <com/sun/star/text/ControlCharacter.hpp>
#include <com/sun/star/text/ReferenceFieldPart.hpp>
#include <com/sun/star/text/ReferenceFieldSource.hpp>
#include <com/sun/star/text/XFootnote.hpp>
#include <com/sun/star/text/XFootnotesSupplier.hpp>
#include <com/sun/star/text/XSimpleText.hpp>
#include <com/sun/star/text/XTextField.hpp>
#include <com/sun/star/text/XTextRange.hpp>
#include <com/sun/star/text/XPageCursor.hpp>
#include <com/sun/star/beans/XPropertySetInfo.hpp>
#include <com/sun/star/style/XStyleFamiliesSupplier.hpp>
#include <com/sun/star/text/XText.hpp>
#include <com/sun/star/container/XNameContainer.hpp>
#include <com/sun/star/text/XTextCursor.hpp>
#include <cpo/uno/Any.h>
#include <cpo/uno/Reference.h>
#include <cpo/uno/Sequence.h>
#include <cppunit/TestAssert.h>
#include <cppunit/extensions/HelperMacros.h>
#include <rtl/ustring.hxx>
#include <sal/types.h>
#include <swmodeltestbase.hxx>

#include <com/sun/star/lang/XMultiServiceFactory.hpp>
#include <com/sun/star/text/TextContentAnchorType.hpp>
#include <com/sun/star/text/XTextContent.hpp>
#include <com/sun/star/text/XTextDocument.hpp>
#include <com/sun/star/text/XTextFieldsSupplier.hpp>
#include <comphelper/kit.hxx>
#include <comphelper/propertyvalue.hxx>

#include <authfld.hxx>
#include <chpfld.hxx>
#include <docufld.hxx>
#include <expfld.hxx>
#include <hintids.hxx>
#include <ndtxt.hxx>
#include <doc.hxx>
#include <docsh.hxx>
#include <IDocumentFieldsAccess.hxx>
#include <numrule.hxx>
#include <poolfmt.hxx>
#include <rootfrm.hxx>
#include <wrtsh.hxx>

using namespace css;
using namespace ::cpo;
using namespace ::cpo::uno;

namespace
{
/// Covers sw/source/core/fields/ fixes.
class Test : public SwModelTestBase
{
public:
    Test()
        : SwModelTestBase(u"/sw/qa/core/fields/data/"_ustr)
    {
    }

    void setParagraphStyle(sal_Int32 nParagraph, const OUString& rStyle)
    {
        uno::Reference<beans::XPropertySet> xParagraph(getParagraph(nParagraph),
                                                       uno::UNO_QUERY_THROW);
        xParagraph->setPropertyValue(u"ParaStyleName"_ustr, uno::Any(rStyle));
    }
};

bool InsertSequenceField(SwWrtShell& rWrtShell, const OUString& rCategory)
{
    auto* pSeqType
        = static_cast<SwSetExpFieldType*>(rWrtShell.GetFieldType(SwFieldIds::SetExp, rCategory));
    if (!pSeqType)
        return false;

    SwSetExpField aSeqField(pSeqType, u""_ustr, SVX_NUM_ARABIC);
    return rWrtShell.InsertField2(aSeqField);
}

bool InsertCategoryAndNumberReference(SwWrtShell& rWrtShell, const OUString& rCategory,
                                      sal_uInt16 nSequence = 0,
                                      RefFieldFormat eFormat = RefFieldFormat::CategoryAndNumber)
{
    auto* pRefType = static_cast<SwGetRefFieldType*>(rWrtShell.GetFieldType(0, SwFieldIds::GetRef));
    if (!pRefType)
        return false;

    SwGetRefField aRefField(pRefType, SwMarkName(rCategory), u""_ustr,
                            ReferencesSubtype::SequenceField, nSequence, sal_uInt16(0), eFormat);
    return rWrtShell.InsertField2(aRefField);
}

void UpdateFields(SwDoc& rDoc)
{
    rDoc.getIDocumentFieldsAccess().UpdateExpFields(nullptr, true);
    rDoc.getIDocumentFieldsAccess().UpdateRefFields();
}

SwGetRefField* GetCurrentReference(SwWrtShell& rWrtShell)
{
    rWrtShell.Left(SwCursorSkipMode::Chars, /*bSelect=*/false, 1, /*bBasicCall=*/false);
    auto* pReference = dynamic_cast<SwGetRefField*>(
        SwCursorShell::GetFieldAtCursor(rWrtShell.GetCursor(), /*bIncludeInputFieldAtStart=*/true));
    rWrtShell.Right(SwCursorSkipMode::Chars, /*bSelect=*/false, 1, /*bBasicCall=*/false);
    return pReference;
}

void InsertAndAssertCategoryAndNumberReference(SwWrtShell& rWrtShell, SwDoc& rDoc,
                                               const OUString& rCategory, const OUString& rExpected,
                                               sal_uInt16 nSequence = 0,
                                               RefFieldFormat eFormat
                                               = RefFieldFormat::CategoryAndNumber)
{
    rWrtShell.SplitNode();
    CPPUNIT_ASSERT(InsertCategoryAndNumberReference(rWrtShell, rCategory, nSequence, eFormat));
    UpdateFields(rDoc);

    auto* pReference = GetCurrentReference(rWrtShell);
    CPPUNIT_ASSERT(pReference);
    CPPUNIT_ASSERT_EQUAL(rExpected, pReference->GetPar2());
}

void SetFirstOutlineLevelToArabic(SwDoc& rDoc)
{
    SwNumRule* pOutlineRule = rDoc.GetOutlineNumRule();
    CPPUNIT_ASSERT(pOutlineRule);

    SwNumFormat aFormat(pOutlineRule->Get(0));
    aFormat.SetNumberingType(SVX_NUM_ARABIC);
    aFormat.SetStart(1);
    pOutlineRule->Set(0, aFormat);
}

CPPUNIT_TEST_FIXTURE(Test, testAuthorityTooltip)
{
    // Create a document with a bibliography reference in it.
    createSwDoc();
    uno::Reference<lang::XMultiServiceFactory> xFactory(mxComponent, uno::UNO_QUERY);
    uno::Reference<beans::XPropertySet> xField(
        xFactory->createInstance(u"com.sun.star.text.TextField.Bibliography"_ustr), uno::UNO_QUERY);
    cpo::uno::Sequence<beans::PropertyValue> aFields = {
        comphelper::makePropertyValue(u"Identifier"_ustr, u"ARJ00"_ustr),
        comphelper::makePropertyValue(u"Author"_ustr, u"Ar, J"_ustr),
        comphelper::makePropertyValue(u"Title"_ustr, u"mytitle"_ustr),
        comphelper::makePropertyValue(u"Year"_ustr, u"2020"_ustr),
    };
    xField->setPropertyValue(u"Fields"_ustr, cpo::uno::Any(aFields));
    uno::Reference<text::XTextDocument> xTextDocument(mxComponent, uno::UNO_QUERY);
    uno::Reference<text::XText> xText = xTextDocument->getText();
    uno::Reference<text::XTextCursor> xCursor = xText->createTextCursor();
    uno::Reference<text::XTextContent> xContent(xField, uno::UNO_QUERY);
    xText->insertTextContent(xCursor, xContent, /*bAbsorb=*/false);

    // Get the tooltip of the field.
    SwWrtShell* pWrtShell = getSwDocShell()->GetWrtShell();
    pWrtShell->Left(SwCursorSkipMode::Chars, /*bSelect=*/false, 1, /*bBasicCall=*/false);
    SwPaM* pCursor = pWrtShell->GetCursor();
    auto pField = dynamic_cast<SwAuthorityField*>(
        SwCursorShell::GetFieldAtCursor(pCursor, /*bIncludeInputFieldAtStart=*/true));
    CPPUNIT_ASSERT(pField);
    const SwRootFrame* pLayout = pWrtShell->GetLayout();
    OUString aTooltip = pField->GetAuthority(pLayout);

    // Without the accompanying fix in place, generating this tooltip text was not possible without
    // first inserting an empty bibliography table into the document.
    CPPUNIT_ASSERT_EQUAL(u"ARJ00: Ar, J, mytitle, 2020"_ustr, aTooltip);
}

CPPUNIT_TEST_FIXTURE(Test, testTdf44451LocalizedCategoryAndNumber)
{
    // The loaded model field type has the English UI name; only the file keeps the
    // programmatic name, while the caption retains its Spanish UI label.
    createSwDoc("tdf44451-comment-40.odt");
    SwWrtShell* pWrtShell = getSwDocShell()->GetWrtShell();
    CPPUNIT_ASSERT(pWrtShell);
    pWrtShell->SttEndDoc(false);
    pWrtShell->SplitNode();
    CPPUNIT_ASSERT(InsertCategoryAndNumberReference(*pWrtShell, u"Illustration"_ustr));
    UpdateFields(*getSwDoc());

    auto* pReference = GetCurrentReference(*pWrtShell);
    CPPUNIT_ASSERT(pReference);
    CPPUNIT_ASSERT_EQUAL(u"Ilustración 1"_ustr, pReference->GetPar2());

    saveAndReload(TestFilter::ODT);
    pWrtShell = getSwDocShell()->GetWrtShell();
    CPPUNIT_ASSERT(pWrtShell);
    pWrtShell->SttEndDoc(false);
    pReference = GetCurrentReference(*pWrtShell);
    CPPUNIT_ASSERT(pReference);
    CPPUNIT_ASSERT_EQUAL(u"Ilustración 1"_ustr, pReference->GetPar2());
}

CPPUNIT_TEST_FIXTURE(Test, testTdf44451LocalizedCategoryAndNumberEdges)
{
    createSwDoc();
    SwDoc* pDoc = getSwDoc();
    SwWrtShell* pWrtShell = getSwDocShell()->GetWrtShell();
    CPPUNIT_ASSERT(pDoc);
    CPPUNIT_ASSERT(pWrtShell);

    // Number first after an inline image and a line break: the scan must stop at the break.
    uno::Reference<lang::XMultiServiceFactory> xFactory(mxComponent, uno::UNO_QUERY_THROW);
    uno::Reference<text::XTextDocument> xTextDocument(mxComponent, uno::UNO_QUERY_THROW);
    uno::Reference<text::XText> xText = xTextDocument->getText();
    uno::Reference<text::XTextCursor> xTextCursor = xText->createTextCursor();
    uno::Reference<text::XTextContent> xImage(
        xFactory->createInstance(u"com.sun.star.text.TextGraphicObject"_ustr),
        uno::UNO_QUERY_THROW);
    uno::Reference<beans::XPropertySet> xImageProperties(xImage, uno::UNO_QUERY_THROW);
    xImageProperties->setPropertyValue(u"AnchorType"_ustr,
                                       uno::Any(text::TextContentAnchorType_AS_CHARACTER));
    xText->insertTextContent(xTextCursor, xImage, false);
    xTextCursor->gotoEnd(false);
    xText->insertControlCharacter(xTextCursor, text::ControlCharacter::LINE_BREAK, false);
    pWrtShell->SttEndDoc(false);
    CPPUNIT_ASSERT(InsertSequenceField(*pWrtShell, u"Illustration"_ustr));
    pWrtShell->Insert(u": test"_ustr);
    SwTextNode* pCaption = pWrtShell->GetCursor()->GetPointNode().GetTextNode();
    CPPUNIT_ASSERT(pCaption);
    CPPUNIT_ASSERT(pCaption->GetTextAttrForCharAt(0, RES_TXTATR_FLYCNT));
    CPPUNIT_ASSERT(pCaption->GetText().indexOf(CH_TXTATR_NEWLINE) >= 0);
    setParagraphStyle(1, u"Illustration"_ustr);
    CPPUNIT_ASSERT_EQUAL(u"Illustration"_ustr, pCaption->GetTextColl()->GetName().toString());
    InsertAndAssertCategoryAndNumberReference(*pWrtShell, *pDoc, u"Illustration"_ustr, u"1"_ustr);

    // The formula AutoText case "(<seq Text>)" outside a caption stays number only.
    pWrtShell->SplitNode();
    pWrtShell->Insert(u"("_ustr);
    CPPUNIT_ASSERT(InsertSequenceField(*pWrtShell, u"Text"_ustr));
    pWrtShell->Insert(u")"_ustr);
    SwTextNode* pFormula = pWrtShell->GetCursor()->GetPointNode().GetTextNode();
    CPPUNIT_ASSERT(pFormula);
    CPPUNIT_ASSERT(pFormula->GetTextColl()->GetName().toString() != u"Text"_ustr);
    InsertAndAssertCategoryAndNumberReference(*pWrtShell, *pDoc, u"Text"_ustr, u"1"_ustr);

    // A field in the label is part of the translated caption: “Tabla 1-1”.
    SetFirstOutlineLevelToArabic(*pDoc);
    pWrtShell->SplitNode();
    setParagraphStyle(5, u"Heading 1"_ustr);
    pWrtShell->Insert(u"Chapter"_ustr);
    pWrtShell->SplitNode();
    pWrtShell->Insert(u"Tabla "_ustr);
    auto* pChapterType = static_cast<SwChapterFieldType*>(
        pDoc->getIDocumentFieldsAccess().GetSysFieldType(SwFieldIds::Chapter));
    CPPUNIT_ASSERT(pChapterType);
    SwChapterField aChapterField(pChapterType);
    CPPUNIT_ASSERT(pWrtShell->InsertField2(aChapterField));
    pWrtShell->Insert(u"-"_ustr);
    CPPUNIT_ASSERT(InsertSequenceField(*pWrtShell, u"Table"_ustr));
    pWrtShell->Insert(u" details"_ustr);
    setParagraphStyle(6, u"Table"_ustr);
    SwTextNode* pTableCaption = pWrtShell->GetCursor()->GetPointNode().GetTextNode();
    CPPUNIT_ASSERT(pTableCaption);
    CPPUNIT_ASSERT_EQUAL(u"Table"_ustr, pTableCaption->GetTextColl()->GetName().toString());
    InsertAndAssertCategoryAndNumberReference(*pWrtShell, *pDoc, u"Table"_ustr, u"Tabla 1-1"_ustr);
    // Other reference formats still return their own portion of that caption.
    InsertAndAssertCategoryAndNumberReference(*pWrtShell, *pDoc, u"Table"_ustr, u"details"_ustr, 0,
                                              RefFieldFormat::CaptionText);

    // Comment anchors inside the label are removed when the range is expanded.
    pWrtShell->SplitNode();
    pWrtShell->Insert(u"Dib"_ustr);
    auto* pPostItType = static_cast<SwPostItFieldType*>(
        pDoc->getIDocumentFieldsAccess().GetSysFieldType(SwFieldIds::Postit));
    CPPUNIT_ASSERT(pPostItType);
    DateTime aDate(DateTime::SYSTEM);
    SwPostItField aComment(pPostItType, u"Author"_ustr, u"Comment"_ustr, u"AB"_ustr,
                           SwMarkName(u"Comment"_ustr), aDate);
    CPPUNIT_ASSERT(pWrtShell->InsertField2(aComment));
    pWrtShell->Insert(u"ujo "_ustr);
    CPPUNIT_ASSERT(InsertSequenceField(*pWrtShell, u"Drawing"_ustr));
    setParagraphStyle(9, u"Drawing"_ustr);
    InsertAndAssertCategoryAndNumberReference(*pWrtShell, *pDoc, u"Drawing"_ustr, u"Dibujo 1"_ustr);

    // Existing category text is taken from its actual position, not paragraph start.
    pWrtShell->SplitNode();
    pWrtShell->Insert(u"prefix Figure "_ustr);
    CPPUNIT_ASSERT(InsertSequenceField(*pWrtShell, u"Figure"_ustr));
    setParagraphStyle(11, u"Figure"_ustr);
    InsertAndAssertCategoryAndNumberReference(*pWrtShell, *pDoc, u"Figure"_ustr, u"Figure 1"_ustr);

    // Text on the previous line must not become a label for a number-first caption.
    pWrtShell->SplitNode();
    uno::Reference<text::XTextCursor> xBoundaryCursor = xText->createTextCursor();
    xBoundaryCursor->gotoEnd(false);
    xText->insertString(xBoundaryCursor, u"Earlier line "_ustr, false);
    uno::Reference<text::XTextContent> xSecondImage(
        xFactory->createInstance(u"com.sun.star.text.TextGraphicObject"_ustr),
        uno::UNO_QUERY_THROW);
    uno::Reference<beans::XPropertySet> xSecondImageProperties(xSecondImage, uno::UNO_QUERY_THROW);
    xSecondImageProperties->setPropertyValue(u"AnchorType"_ustr,
                                             uno::Any(text::TextContentAnchorType_AS_CHARACTER));
    xText->insertTextContent(xBoundaryCursor, xSecondImage, false);
    xBoundaryCursor->gotoEnd(false);
    xText->insertControlCharacter(xBoundaryCursor, text::ControlCharacter::LINE_BREAK, false);
    pWrtShell->SttEndDoc(false);
    CPPUNIT_ASSERT(InsertSequenceField(*pWrtShell, u"Illustration"_ustr));
    pWrtShell->Insert(u": test"_ustr);
    setParagraphStyle(13, u"Illustration"_ustr);
    InsertAndAssertCategoryAndNumberReference(*pWrtShell, *pDoc, u"Illustration"_ustr, u"2"_ustr,
                                              1);

    // A comment anchor and spaces alone do not form a visible caption label.
    pWrtShell->SplitNode();
    SwPostItField aCommentOnly(pPostItType, u"Author"_ustr, u"Comment"_ustr, u"AB"_ustr,
                               SwMarkName(u"CommentOnly"_ustr), aDate);
    CPPUNIT_ASSERT(pWrtShell->InsertField2(aCommentOnly));
    pWrtShell->Insert(u" "_ustr);
    CPPUNIT_ASSERT(InsertSequenceField(*pWrtShell, u"Drawing"_ustr));
    setParagraphStyle(15, u"Drawing"_ustr);
    InsertAndAssertCategoryAndNumberReference(*pWrtShell, *pDoc, u"Drawing"_ustr, u"2"_ustr, 1);

    // A number at position zero stays number-only in a caption-style paragraph.
    pWrtShell->SplitNode();
    CPPUNIT_ASSERT(InsertSequenceField(*pWrtShell, u"Illustration"_ustr));
    pWrtShell->Insert(u": test"_ustr);
    SwTextNode* pZeroStartCaption = pWrtShell->GetCursor()->GetPointNode().GetTextNode();
    CPPUNIT_ASSERT(pZeroStartCaption);
    CPPUNIT_ASSERT(pZeroStartCaption->GetTextAttrForCharAt(0, RES_TXTATR_FIELD));
    setParagraphStyle(17, u"Illustration"_ustr);
    InsertAndAssertCategoryAndNumberReference(*pWrtShell, *pDoc, u"Illustration"_ustr, u"3"_ustr,
                                              2);
}

CPPUNIT_TEST_FIXTURE(Test, testTdf44451PunctuationOnlyLabel)
{
    createSwDoc();
    SwDoc* pDoc = getSwDoc();
    SwWrtShell* pWrtShell = getSwDocShell()->GetWrtShell();
    CPPUNIT_ASSERT(pDoc);
    CPPUNIT_ASSERT(pWrtShell);

    pWrtShell->Insert(u"("_ustr);
    CPPUNIT_ASSERT(InsertSequenceField(*pWrtShell, u"Text"_ustr));
    pWrtShell->Insert(u")"_ustr);

    SwTextNode* pCaption = pWrtShell->GetCursor()->GetPointNode().GetTextNode();
    CPPUNIT_ASSERT(pCaption);
    setParagraphStyle(1, u"Text"_ustr);
    CPPUNIT_ASSERT_EQUAL(u"Text"_ustr, pCaption->GetTextColl()->GetName().toString());

    // A matching caption style does not make punctuation-only text a label.
    InsertAndAssertCategoryAndNumberReference(*pWrtShell, *pDoc, u"Text"_ustr, u"1"_ustr);
}

CPPUNIT_TEST_FIXTURE(Test, testTdf44451LeadingBlankBeforeTranslatedLabel)
{
    createSwDoc();
    SwDoc* pDoc = getSwDoc();
    SwWrtShell* pWrtShell = getSwDocShell()->GetWrtShell();
    CPPUNIT_ASSERT(pDoc);
    CPPUNIT_ASSERT(pWrtShell);

    uno::Reference<lang::XMultiServiceFactory> xFactory(mxComponent, uno::UNO_QUERY_THROW);
    uno::Reference<text::XTextDocument> xTextDocument(mxComponent, uno::UNO_QUERY_THROW);
    uno::Reference<text::XText> xText = xTextDocument->getText();
    uno::Reference<text::XTextCursor> xTextCursor = xText->createTextCursor();
    uno::Reference<text::XTextContent> xImage(
        xFactory->createInstance(u"com.sun.star.text.TextGraphicObject"_ustr),
        uno::UNO_QUERY_THROW);
    uno::Reference<beans::XPropertySet> xImageProperties(xImage, uno::UNO_QUERY_THROW);
    xImageProperties->setPropertyValue(u"AnchorType"_ustr,
                                       uno::Any(text::TextContentAnchorType_AS_CHARACTER));
    xText->insertTextContent(xTextCursor, xImage, false);
    xTextCursor->gotoEnd(false);
    xText->insertString(xTextCursor, u" Ilustración "_ustr, false);

    pWrtShell->SttEndDoc(false);
    CPPUNIT_ASSERT(InsertSequenceField(*pWrtShell, u"Illustration"_ustr));
    pWrtShell->Insert(u": test"_ustr);

    SwTextNode* pCaption = pWrtShell->GetCursor()->GetPointNode().GetTextNode();
    CPPUNIT_ASSERT(pCaption);
    CPPUNIT_ASSERT(pCaption->GetTextAttrForCharAt(0, RES_TXTATR_FLYCNT));
    setParagraphStyle(1, u"Illustration"_ustr);
    CPPUNIT_ASSERT_EQUAL(u"Illustration"_ustr, pCaption->GetTextColl()->GetName().toString());

    InsertAndAssertCategoryAndNumberReference(*pWrtShell, *pDoc, u"Illustration"_ustr,
                                              u"Ilustración 1"_ustr);
}

CPPUNIT_TEST_FIXTURE(Test, testTdf143424)
{
    createSwDoc("tdf143424.odt");

    uno::Reference<text::XTextFieldsSupplier> xTextFieldsSupplier(mxComponent, uno::UNO_QUERY);
    uno::Reference<container::XEnumerationAccess> xFieldsAccess(
        xTextFieldsSupplier->getTextFields());
    uno::Reference<container::XEnumeration> xFields(xFieldsAccess->createEnumeration());

    // SwModify::Add() enumerates in invalid (mostly reverse) order, not like in document

    // Field: Chapter Format: Chapter name
    uno::Reference<text::XTextField> xField(xFields->nextElement(), uno::UNO_QUERY);
    CPPUNIT_ASSERT_EQUAL(u"Another title"_ustr, xField->getPresentation(false));

    // Field: Chapter Format: Chapter number and name
    xField.set(xFields->nextElement(), uno::UNO_QUERY);
    CPPUNIT_ASSERT_EQUAL(u"Chapter 2 - Another title"_ustr, xField->getPresentation(false));

    // Field: Chapter Format: Chapter number
    xField.set(xFields->nextElement(), uno::UNO_QUERY);
    CPPUNIT_ASSERT_EQUAL(u"Chapter 2 -"_ustr, xField->getPresentation(false));

    // Field: Chapter Format: Chapter number without separator
    xField.set(xFields->nextElement(), uno::UNO_QUERY);
    CPPUNIT_ASSERT_EQUAL(u"2"_ustr, xField->getPresentation(false));
}

CPPUNIT_TEST_FIXTURE(Test, testChapterFieldsFollowedBy)
{
    createSwDoc("chapter_field_followedby.odt");

    uno::Reference<text::XTextFieldsSupplier> xTextFieldsSupplier(mxComponent, uno::UNO_QUERY);
    uno::Reference<container::XEnumerationAccess> xFieldsAccess(
        xTextFieldsSupplier->getTextFields());
    uno::Reference<container::XEnumeration> xFields(xFieldsAccess->createEnumeration());

    // SwModify::Add() enumerates in invalid (mostly reverse) order, not like in document
    std::vector<OUString> aFieldValues = {
        u"Followed by tab"_ustr, // #1
        u"I.I.I.I"_ustr, // #16
        u">I.I.I.I< Followed by newline"_ustr, // #15 Linefeed is replaced by space
        u">I.I.I.I<"_ustr, // #14
        u"Followed by newline"_ustr, // #13
        u"I.I.I"_ustr, // #12
        u">I.I.I<Followed by nothing"_ustr, // #11 Nothing between text & outline
        u">I.I.I<"_ustr, // #10
        u"Followed by nothing"_ustr, // #9
        u"I.I"_ustr, // #8
        u">I.I< Followed by space"_ustr, // #7 Space as is
        u">I.I<"_ustr, // #6
        u"Followed by space"_ustr, // #5
        u"I"_ustr, // #4
        u">I< Followed by tab"_ustr, // #3 Here is a tab, but replaced by space in field
        u">I<"_ustr, // #2
    };

    for (const auto& sValue : aFieldValues)
    {
        CPPUNIT_ASSERT(xFields->hasMoreElements());
        uno::Reference<text::XTextField> xField(xFields->nextElement(), uno::UNO_QUERY);
        CPPUNIT_ASSERT_EQUAL(sValue, xField->getPresentation(false));
    }
}

CPPUNIT_TEST_FIXTURE(Test, testTdf86790)
{
    createSwDoc("tdf86790.docx");

    uno::Reference<text::XTextFieldsSupplier> xTextFieldsSupplier(mxComponent, uno::UNO_QUERY);
    uno::Reference<container::XEnumerationAccess> xFieldsAccess(
        xTextFieldsSupplier->getTextFields());
    uno::Reference<container::XEnumeration> xFields(xFieldsAccess->createEnumeration());

    // Similarly to testChapterFieldsFollowedBy, the fields are enumerated with #1 first and everything else in reverse order
    std::vector<std::pair<OUString, OUString>> aFieldValues = {
        { u" Heading 1"_ustr, u"1"_ustr }, // #1
        { u" foobar"_ustr, u"22.2"_ustr }, // #5
        { u" foobar"_ustr, u"4"_ustr }, // #4
        { u" Heading 2"_ustr, u"1.1"_ustr }, // #3
        { u" Heading 2"_ustr, u"1.1"_ustr }, // #2
    };

    for (const auto& sValue : aFieldValues)
    {
        CPPUNIT_ASSERT(xFields->hasMoreElements());
        uno::Reference<text::XTextField> xField(xFields->nextElement(), uno::UNO_QUERY);
        CPPUNIT_ASSERT_EQUAL(sValue.first, xField->getPresentation(true));
        CPPUNIT_ASSERT_EQUAL(sValue.second, xField->getPresentation(false));
    }
    CPPUNIT_ASSERT(!xFields->hasMoreElements());
}

void InsertParagraphBreak(const uno::Reference<text::XTextCursor>& xCursor)
{
    uno::Reference<text::XText> xText = xCursor->getText();
    xText->insertControlCharacter(xCursor, text::ControlCharacter::PARAGRAPH_BREAK, false);
}
void InsertHeading(const uno::Reference<text::XTextCursor>& xCursor, const OUString& content)
{
    uno::Reference<beans::XPropertySet> xCursorPropertySet(xCursor, uno::UNO_QUERY);
    uno::Reference<text::XText> xText = xCursor->getText();

    xCursorPropertySet->setPropertyValue(u"ParaStyleName"_ustr, cpo::uno::Any(u"Heading 1"_ustr));
    xText->insertString(xCursor, content, false);
    InsertParagraphBreak(xCursor);
}

/// If there is referenced text both above and below, STYLEREF searches up
CPPUNIT_TEST_FIXTURE(Test, testStyleRefSearchUp)
{
    // Arrange
    // Create a document with headings both above and below a cursor
    createSwDoc();

    uno::Reference<text::XTextDocument> xTextDocument(mxComponent, uno::UNO_QUERY);
    uno::Reference<text::XText> xText = xTextDocument->getText();

    uno::Reference<text::XTextCursor> xCursor = xText->createTextCursor();

    InsertHeading(xCursor, u"Heading far above field"_ustr);
    InsertHeading(xCursor, u"Heading above field"_ustr);
    InsertParagraphBreak(xCursor);
    InsertHeading(xCursor, u"Heading below field"_ustr);
    InsertHeading(xCursor, u"Heading far below field"_ustr);

    uno::Reference<text::XParagraphCursor> xParagraphCursor(xCursor, uno::UNO_QUERY);
    xParagraphCursor->gotoPreviousParagraph(false); // Heading far below...
    xParagraphCursor->gotoPreviousParagraph(false); // Heading below...
    xParagraphCursor->gotoPreviousParagraph(false); // Blank space

    // Act
    // Insert a STYLEREF field which looks for "Heading 1"s
    uno::Reference<lang::XMultiServiceFactory> xFactory(mxComponent, uno::UNO_QUERY);
    uno::Reference<text::XTextField> xField(
        xFactory->createInstance(u"com.sun.star.text.TextField.GetReference"_ustr), uno::UNO_QUERY);

    uno::Reference<beans::XPropertySet> xFieldPropertySet(xField, uno::UNO_QUERY);
    xFieldPropertySet->setPropertyValue(
        u"ReferenceFieldSource"_ustr, cpo::uno::Any(sal_Int16(text::ReferenceFieldSource::STYLE)));
    xFieldPropertySet->setPropertyValue(u"ReferenceFieldPart"_ustr,
                                        cpo::uno::Any(sal_Int16(text::ReferenceFieldPart::TEXT)));
    xFieldPropertySet->setPropertyValue(u"SourceName"_ustr, cpo::uno::Any(u"Heading 1"_ustr));

    xField->attach(xCursor);

    // Assert
    // Make sure the field has the right text
    CPPUNIT_ASSERT_EQUAL(u"Heading above field"_ustr, xField->getPresentation(false));
}

/// If there is referenced text only below, STYLEREF searches down
CPPUNIT_TEST_FIXTURE(Test, testStyleRefSearchDown)
{
    // Arrange
    // Create a document with headings below a cursor
    createSwDoc();

    uno::Reference<text::XTextDocument> xTextDocument(mxComponent, uno::UNO_QUERY);
    uno::Reference<text::XText> xText = xTextDocument->getText();

    uno::Reference<text::XTextCursor> xCursor = xText->createTextCursor();

    InsertParagraphBreak(xCursor);
    InsertHeading(xCursor, u"Heading below field"_ustr);
    InsertHeading(xCursor, u"Heading far below field"_ustr);

    uno::Reference<text::XParagraphCursor> xParagraphCursor(xCursor, uno::UNO_QUERY);
    xParagraphCursor->gotoPreviousParagraph(false); // Heading far below...
    xParagraphCursor->gotoPreviousParagraph(false); // Heading below...
    xParagraphCursor->gotoPreviousParagraph(false); // Blank space

    // Act
    // Insert a STYLEREF field which looks for "Heading 1"s
    uno::Reference<lang::XMultiServiceFactory> xFactory(mxComponent, uno::UNO_QUERY);
    uno::Reference<text::XTextField> xField(
        xFactory->createInstance(u"com.sun.star.text.TextField.GetReference"_ustr), uno::UNO_QUERY);

    uno::Reference<beans::XPropertySet> xFieldPropertySet(xField, uno::UNO_QUERY);
    xFieldPropertySet->setPropertyValue(
        u"ReferenceFieldSource"_ustr, cpo::uno::Any(sal_Int16(text::ReferenceFieldSource::STYLE)));
    xFieldPropertySet->setPropertyValue(u"ReferenceFieldPart"_ustr,
                                        cpo::uno::Any(sal_Int16(text::ReferenceFieldPart::TEXT)));
    xFieldPropertySet->setPropertyValue(u"SourceName"_ustr, cpo::uno::Any(u"Heading 1"_ustr));

    xField->attach(xCursor);

    // Assert
    // Make sure the field has the right text
    CPPUNIT_ASSERT_EQUAL(u"Heading below field"_ustr, xField->getPresentation(false));
}

/// STYLEREFs in marginals (headers or footers) should search in the page they are on first, regardless if there is anything above them
CPPUNIT_TEST_FIXTURE(Test, testMarginalStyleRef)
{
    // Arrange
    // Create a document with 2 headings
    createSwDoc();

    uno::Reference<text::XTextDocument> xTextDocument(mxComponent, uno::UNO_QUERY);
    uno::Reference<text::XText> xText = xTextDocument->getText();

    uno::Reference<text::XTextCursor> xCursor = xText->createTextCursor();

    InsertHeading(xCursor, u"Top heading on page"_ustr);
    InsertHeading(xCursor, u"Bottom heading on page"_ustr);

    // Act
    // Insert a STYLEREF field which looks for "Heading 1"s into the footer
    uno::Reference<lang::XMultiServiceFactory> xFactory(mxComponent, uno::UNO_QUERY);
    uno::Reference<text::XTextField> xField(
        xFactory->createInstance(u"com.sun.star.text.TextField.GetReference"_ustr), uno::UNO_QUERY);

    uno::Reference<style::XStyleFamiliesSupplier> xStyleFamiliesSupplier(mxComponent,
                                                                         uno::UNO_QUERY);
    uno::Reference<style::XStyleFamily> xParagraphStylesContainer(
        xStyleFamiliesSupplier->getStyleFamilies()->getStyleFamilyByName(u"PageStyles"_ustr));

    uno::Reference<style::XStyle> xPagePropertySet(
        xParagraphStylesContainer->getStyleByName(u"Standard"_ustr));

    xPagePropertySet->setPropertyValue(u"FooterIsOn"_ustr, cpo::uno::Any(true));
    uno::Reference<text::XText> xFooterText(xPagePropertySet->getPropertyValue(u"FooterText"_ustr),
                                            uno::UNO_QUERY);

    uno::Reference<beans::XPropertySet> xFieldPropertySet(xField, uno::UNO_QUERY);
    xFieldPropertySet->setPropertyValue(
        u"ReferenceFieldSource"_ustr, cpo::uno::Any(sal_Int16(text::ReferenceFieldSource::STYLE)));
    xFieldPropertySet->setPropertyValue(u"ReferenceFieldPart"_ustr,
                                        cpo::uno::Any(sal_Int16(text::ReferenceFieldPart::TEXT)));
    xFieldPropertySet->setPropertyValue(u"SourceName"_ustr, cpo::uno::Any(u"Heading 1"_ustr));

    uno::Reference<text::XTextRange> xFooterCursor = xFooterText->createTextCursor();
    xField->attach(xFooterCursor);

    // Assert
    // Make sure the field has the right text
    CPPUNIT_ASSERT_EQUAL(u"Top heading on page"_ustr, xField->getPresentation(false));
}

/// STYLEREFs in footnotes should search from the point of the reference mark
CPPUNIT_TEST_FIXTURE(Test, testFootnoteStyleRef)
{
    // Arrange
    // Create a document with headings both above and below a cursor
    createSwDoc();

    uno::Reference<text::XTextDocument> xTextDocument(mxComponent, uno::UNO_QUERY);
    uno::Reference<text::XText> xText = xTextDocument->getText();

    uno::Reference<text::XTextCursor> xCursor = xText->createTextCursor();

    InsertHeading(xCursor, u"Heading far above reference mark"_ustr);
    InsertHeading(xCursor, u"Heading above reference mark"_ustr);
    InsertParagraphBreak(xCursor);
    InsertHeading(xCursor, u"Heading below reference mark"_ustr);
    InsertHeading(xCursor, u"Heading far below reference mark"_ustr);

    uno::Reference<text::XParagraphCursor> xParagraphCursor(xCursor, uno::UNO_QUERY);
    xParagraphCursor->gotoPreviousParagraph(false); // Heading far below...
    xParagraphCursor->gotoPreviousParagraph(false); // Heading below...
    xParagraphCursor->gotoPreviousParagraph(false); // Blank space

    // Act
    // Insert a STYLEREF field which looks for "Heading 1"s into a footnote
    uno::Reference<lang::XMultiServiceFactory> xFactory(mxComponent, uno::UNO_QUERY);

    uno::Reference<text::XFootnote> xFootnote(
        xFactory->createInstance(u"com.sun.star.text.Footnote"_ustr), uno::UNO_QUERY);
    xFootnote->setLabel(u"Style reference mark"_ustr);
    xText->insertTextContent(xCursor, xFootnote, false);

    uno::Reference<text::XTextField> xField(
        xFactory->createInstance(u"com.sun.star.text.TextField.GetReference"_ustr), uno::UNO_QUERY);

    uno::Reference<beans::XPropertySet> xFieldPropertySet(xField, uno::UNO_QUERY);
    xFieldPropertySet->setPropertyValue(
        u"ReferenceFieldSource"_ustr, cpo::uno::Any(sal_Int16(text::ReferenceFieldSource::STYLE)));
    xFieldPropertySet->setPropertyValue(u"ReferenceFieldPart"_ustr,
                                        cpo::uno::Any(sal_Int16(text::ReferenceFieldPart::TEXT)));
    xFieldPropertySet->setPropertyValue(u"SourceName"_ustr, cpo::uno::Any(u"Heading 1"_ustr));

    uno::Reference<text::XSimpleText> xFootnoteText(xFootnote, uno::UNO_QUERY);
    uno::Reference<text::XTextRange> xFootnoteCursor = xFootnoteText->createTextCursor();
    xField->attach(xFootnoteCursor);

    // Assert
    // Make sure the field has the right text
    CPPUNIT_ASSERT_EQUAL(u"Heading above reference mark"_ustr, xField->getPresentation(false));
}

/// STYLEREFs with the REFFLDFLAG_HIDE_NON_NUMERICAL flag should hide all characters that are not numerical or delimiters
CPPUNIT_TEST_FIXTURE(Test, testNumericalStyleRef)
{
    createSwDoc("suppress-non-numerical.docx");

    uno::Reference<text::XTextFieldsSupplier> xTextFieldsSupplier(mxComponent, uno::UNO_QUERY);
    uno::Reference<container::XEnumerationAccess> xFieldsAccess(
        xTextFieldsSupplier->getTextFields());
    uno::Reference<container::XEnumeration> xFields(xFieldsAccess->createEnumeration());

    // Similarly to testChapterFieldsFollowedBy, the fields are enumerated with #1 first and everything else in reverse order
    std::vector<std::pair<OUString, OUString>> aFieldValues = {
        { u" Heading 1"_ustr, u"3"_ustr }, // #1
        { u" Heading 2"_ustr, u".2\\@123^&~|a....."_ustr }, // #4
        { u" Heading 2"_ustr, u".2\\|a....."_ustr }, // #3
        { u" Heading 1"_ustr, u"Chapter 3.!"_ustr }, // #2
    };

    for (const auto& sValue : aFieldValues)
    {
        CPPUNIT_ASSERT(xFields->hasMoreElements());
        uno::Reference<text::XTextField> xField(xFields->nextElement(), uno::UNO_QUERY);
        CPPUNIT_ASSERT_EQUAL(sValue.first, xField->getPresentation(true));
        CPPUNIT_ASSERT_EQUAL(sValue.second, xField->getPresentation(false));
    }
    CPPUNIT_ASSERT(!xFields->hasMoreElements());
}

/// We should be able to import these flags from OOXML documents
/// (Note: in Word, STYLEREF 'search bottom up' flag does nothing unless it's in a marginal, we place no such limitation but
///        this docx only has such stylerefs to avoid confusion)
CPPUNIT_TEST_FIXTURE(Test, testOOXMLStyleRefFlags)
{
    createSwDoc("styleref-flags.docx");

    uno::Reference<text::XTextFieldsSupplier> xTextFieldsSupplier(mxComponent, uno::UNO_QUERY);
    uno::Reference<container::XEnumerationAccess> xFieldsAccess(
        xTextFieldsSupplier->getTextFields());
    uno::Reference<container::XEnumeration> xFields(xFieldsAccess->createEnumeration());

    // Similarly to testChapterFieldsFollowedBy, the fields are enumerated with #1 first and everything else in reverse order
    std::vector<std::pair<OUString, OUString>> aFieldValues = {
        { u" Heading 2"_ustr, u"2.1"_ustr }, // #1
        { u" Heading 1"_ustr, u"3"_ustr }, // #5
        { u" Heading 1"_ustr, u"A top level heading at the top of the page"_ustr }, // #4
        { u" Heading 1"_ustr, u"The last top level heading"_ustr }, // #3
        { u" Heading 2"_ustr, u"Heading 2.1"_ustr }, // #2
    };

    for (const auto& sValue : aFieldValues)
    {
        CPPUNIT_ASSERT(xFields->hasMoreElements());
        uno::Reference<text::XTextField> xField(xFields->nextElement(), uno::UNO_QUERY);
        CPPUNIT_ASSERT_EQUAL(sValue.first, xField->getPresentation(true));
        CPPUNIT_ASSERT_EQUAL(sValue.second, xField->getPresentation(false));
    }
    CPPUNIT_ASSERT(!xFields->hasMoreElements());
}

/// We should be able to import these flags from OOXML documents
/// (Note: in Word, STYLEREF 'search bottom up' flag does nothing unless it's in a marginal, we place no such limitation but
///        this docx only has such stylerefs to avoid confusion)
CPPUNIT_TEST_FIXTURE(Test, testODFStyleRef)
{
    // These are the values of a document with no layout, where a marginal STYLEREF has no page to
    // resolve against; a Kit build lays out on load, so it never sees them
    if (comphelper::COKit::isActive())
        return;

    // if createSwDoc is used then calcLayout is called and the field values are different
    loadFromFile(u"styleref.odt");

    uno::Reference<text::XTextFieldsSupplier> xTextFieldsSupplier(mxComponent, uno::UNO_QUERY);
    uno::Reference<container::XEnumerationAccess> xFieldsAccess(
        xTextFieldsSupplier->getTextFields());
    uno::Reference<container::XEnumeration> xFields(xFieldsAccess->createEnumeration());

    // Similarly to testChapterFieldsFollowedBy, the fields are enumerated with #1 first and everything else in reverse order
    std::vector<std::pair<OUString, OUString>> aFieldValues = {
        { u" Heading 1"_ustr, u"1:"_ustr }, // #1
        { u" Heading 2"_ustr, u"In footnotes"_ustr }, // #10
        { u" Heading 2"_ustr, u"In document text"_ustr }, // #9
        { u" Heading 1"_ustr, u"STYLEREF in different locations"_ustr }, // #8
        { u" Heading 1"_ustr, u"2:"_ustr }, // #7
        { u" Heading 1"_ustr, u"With STYLEREF, many things are possible"_ustr }, // #6
        { u" Heading 1"_ustr, u"1:"_ustr }, // #5
        { u" Heading 1"_ustr, u"STYLEREF in different locations"_ustr }, // #4
        { u" Heading 1"_ustr, u"2:"_ustr }, // #3
        { u" Heading 1"_ustr, u"With STYLEREF, many things are possible"_ustr }, // #2
    };

    for (const auto& sValue : aFieldValues)
    {
        CPPUNIT_ASSERT(xFields->hasMoreElements());
        uno::Reference<text::XTextField> xField(xFields->nextElement(), uno::UNO_QUERY);
        CPPUNIT_ASSERT_EQUAL(sValue.first, xField->getPresentation(true));
        CPPUNIT_ASSERT_EQUAL(sValue.second, xField->getPresentation(false));
    }
    CPPUNIT_ASSERT(!xFields->hasMoreElements());
}

CPPUNIT_TEST_FIXTURE(Test, testPredefinedSequenceFieldTypes)
{
    createSwDoc();
    const IDocumentFieldsAccess& rFields = getSwDoc()->getIDocumentFieldsAccess();

    // The caption categories are addressed by their position among the field
    // types, so a reordering of DocumentFieldsManager::InitFieldTypes() has to
    // be caught here.
    static const std::pair<SwPoolFormatId, OUString> aCategories[] = {
        { SwPoolFormatId::COLL_LABEL_ABB, u"Illustration"_ustr },
        { SwPoolFormatId::COLL_LABEL_TABLE, u"Table"_ustr },
        { SwPoolFormatId::COLL_LABEL_FRAME, u"Text"_ustr },
        { SwPoolFormatId::COLL_LABEL_DRAWING, u"Drawing"_ustr },
        { SwPoolFormatId::COLL_LABEL_FIGURE, u"Figure"_ustr },
    };

    for (const auto& rCategory : aCategories)
    {
        const SwFieldType* pType = rFields.GetPredefinedSequenceFieldType(rCategory.first);
        CPPUNIT_ASSERT(pType);
        CPPUNIT_ASSERT_EQUAL(rCategory.second, pType->GetName().toString());
    }

    // Anything that is not a caption category has no predefined type.
    CPPUNIT_ASSERT(!rFields.GetPredefinedSequenceFieldType(SwPoolFormatId::COLL_TEXT));
}
}

CPPUNIT_PLUGIN_IMPLEMENT();

/* vim:set shiftwidth=4 softtabstop=4 expandtab: */
