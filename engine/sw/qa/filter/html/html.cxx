/* -*- Mode: C++; tab-width: 4; indent-tabs-mode: nil; c-basic-offset: 4 -*- */
/*
 * This file is part of the Collabora Office project.
 *
 * This Source Code Form is subject to the terms of the Mozilla Public
 * License, v. 2.0. If a copy of the MPL was not distributed with this
 * file, You can obtain one at http://mozilla.org/MPL/2.0/.
 */

#include <swmodeltestbase.hxx>
#include <test/htmltesttools.hxx>

#include <com/sun/star/awt/FontUnderline.hpp>
#include <com/sun/star/awt/FontWeight.hpp>
#include <com/sun/star/document/UpdateDocMode.hpp>
#include <com/sun/star/text/XDependentTextField.hpp>

#include <comphelper/propertyvalue.hxx>

#include <editeng/brushitem.hxx>
#include <editeng/charhiddenitem.hxx>
#include <fmtautofmt.hxx>
#include <ndhints.hxx>
#include <txatbase.hxx>
#include <vcl/gdimtf.hxx>

#include <docsh.hxx>
#include <fmtfsize.hxx>
#include <frameformats.hxx>
#include <hintids.hxx>
#include <IDocumentUndoRedo.hxx>
#include <ndtxt.hxx>
#include <unotxdoc.hxx>
#include <itabenum.hxx>
#include <wrtsh.hxx>
#include <cellatr.hxx>
#include <swdtflvr.hxx>

using namespace css;
using namespace ::cpo;
using namespace ::cpo::uno;

namespace
{
/**
 * Covers sw/source/filter/html/ fixes.
 *
 * Note that these tests are meant to be simple: either load a file and assert some result or build
 * a document model with code, export and assert that result.
 *
 * Keep using the various sw_<format>import/export suites for multiple filter calls inside a single
 * test.
 */
class Test : public SwModelTestBase, public HtmlTestTools
{
public:
    Test()
        : SwModelTestBase(u"/sw/qa/filter/html/data/"_ustr)
    {
    }
};

CPPUNIT_TEST_FIXTURE(Test, testEmptyParagraph)
{
    // Given a document with 2 paragraphs, the second is empty:
    setImportFilterOptions(u"xhtmlns=reqif-xhtml"_ustr);
    setImportFilterName(TestFilter::HTML_WRITER);
    createSwDoc("empty-paragraph.xhtml");

    // Then make sure that the resulting document has a 2nd empty paragraph:
    getParagraph(1, u"a"_ustr);
    // Without the accompanying fix in place, this test would have failed with:
    // An uncaught exception of type com.sun.star.container.NoSuchElementException
    // i.e. the 2nd paragraph was lost.
    getParagraph(2);
}

CPPUNIT_TEST_FIXTURE(Test, testRelativeKeepAspect)
{
    // Given a document with an OLE object, width set to 100%, height is not set:
    setImportFilterOptions(u"xhtmlns=reqif-xhtml"_ustr);
    setImportFilterName(TestFilter::HTML_WRITER);
    createSwDoc("relative-keep-aspect.xhtml");

    // Then make sure that the aspect ratio of the image is kept:
    SwDoc* pDoc = getSwDoc();
    const auto& rFormats = *pDoc->GetSpzFrameFormats();
    const auto pFormat = rFormats[0];
    const SwFormatFrameSize& rSize = pFormat->GetFrameSize();
    // Without the accompanying fix in place, this test would have failed with:
    // - Expected: 255
    // - Actual  : 0
    // i.e. the height had a fixed value, not "keep aspect".
    CPPUNIT_ASSERT_EQUAL(static_cast<int>(SwFormatFrameSize::SYNCED),
                         static_cast<int>(rSize.GetHeightPercent()));
}

CPPUNIT_TEST_FIXTURE(Test, testRelativeKeepAspectImage)
{
    // Given a document with an image, width set to 100%, height is not set:
    setImportFilterOptions(u"xhtmlns=reqif-xhtml"_ustr);
    setImportFilterName(TestFilter::HTML_WRITER);
    createSwDoc("relative-keep-aspect-image.xhtml");

    // Then make sure that the aspect ratio of the image is kept:
    SwDoc* pDoc = getSwDoc();
    const auto& rFormats = *pDoc->GetSpzFrameFormats();
    const auto pFormat = rFormats[0];
    const SwFormatFrameSize& rSize = pFormat->GetFrameSize();
    // Without the accompanying fix in place, this test would have failed with:
    // - Expected: 255
    // - Actual  : 0
    // i.e. the height had a fixed value, not "keep aspect".
    CPPUNIT_ASSERT_EQUAL(static_cast<int>(SwFormatFrameSize::SYNCED),
                         static_cast<int>(rSize.GetHeightPercent()));
}

CPPUNIT_TEST_FIXTURE(Test, testSvmImageExport)
{
    // Given a document with an image, which has an SVM image data:
    createSwDoc();
    uno::Reference<lang::XMultiServiceFactory> xFactory(mxComponent, uno::UNO_QUERY);
    uno::Reference<beans::XPropertySet> xTextGraphic(
        xFactory->createInstance(u"com.sun.star.text.TextGraphicObject"_ustr), uno::UNO_QUERY);
    xTextGraphic->setPropertyValue(u"AnchorType"_ustr,
                                   cpo::uno::Any(text::TextContentAnchorType_AS_CHARACTER));
    GDIMetaFile aMetafile;
    Graphic aGraphic(aMetafile);
    xTextGraphic->setPropertyValue(u"Graphic"_ustr, cpo::uno::Any(aGraphic.GetXGraphic()));
    uno::Reference<text::XTextDocument> xTextDocument(mxComponent, uno::UNO_QUERY);
    uno::Reference<text::XText> xBodyText = xTextDocument->getText();
    uno::Reference<text::XTextCursor> xCursor(xBodyText->createTextCursor());
    uno::Reference<text::XTextContent> xTextContent(xTextGraphic, uno::UNO_QUERY);
    xBodyText->insertTextContent(xCursor, xTextContent, false);

    // When exporting to reqif:
    setFilterOptions(u"xhtmlns=reqif-xhtml"_ustr);
    save(TestFilter::HTML_WRITER);

    // Then make sure we only export PNG:
    xmlDocUniquePtr pXmlDoc = WrapReqifFromTempFile();
    // Without the accompanying fix in place, this test would have failed with:
    // - Expected: 1
    // - Actual  : 2
    // - XPath '//reqif-xhtml:object' number of nodes is incorrect
    // i.e. we wrote both GIF and PNG, not just PNG for SVM images.
    assertXPath(pXmlDoc, "//reqif-xhtml:object", "type", u"image/png");
}

CPPUNIT_TEST_FIXTURE(Test, testTableCellFloatValueType)
{
    // Given a document with a single table cell, its cell value is set to double:
    createSwDoc();
    SwWrtShell* pWrtShell = getSwDocShell()->GetWrtShell();
    SwInsertTableOptions aTableOptions(SwInsertTableFlags::DefaultBorder, 0);
    pWrtShell->InsertTable(aTableOptions, 1, 1);
    pWrtShell->MoveTable(GotoPrevTable, fnTableStart);
    SwTableNode* pTableNode = pWrtShell->GetCursor()->GetPointNode().FindTableNode();
    SwTable& rTable = pTableNode->GetTable();
    auto pBox = const_cast<SwTableBox*>(rTable.GetTableBox(u"A1"_ustr));
    SwFrameFormat* pBoxFormat = pBox->ClaimFrameFormat();
    SwAttrSet aSet(pBoxFormat->GetAttrSet());
    SwTableBoxValue aBoxValue(42.0);
    aSet.Put(aBoxValue);
    pBoxFormat->GetDoc().SetAttr(aSet, *pBoxFormat);

    // When exporting to XHTML:
    setFilterOptions(u"xhtmlns=reqif-xhtml"_ustr);
    save(TestFilter::HTML_WRITER);

    // Then make sure that the sdval attribute is omitted, which is not in the XHTML spec:
    xmlDocUniquePtr pXmlDoc = WrapReqifFromTempFile();
    // Without the accompanying fix in place, this test would have failed with:
    // - XPath '//reqif-xhtml:td' unexpected 'sdval' attribute
    // i.e. sdval was written in XHTML mode.
    assertXPathNoAttribute(pXmlDoc, "//reqif-xhtml:td", "sdval");
    assertXPathNoAttribute(pXmlDoc, "//reqif-xhtml:td", "sdnum");
}

CPPUNIT_TEST_FIXTURE(Test, testTableRowSpanInAllCells)
{
    // Given a document with a 2x2 table, A1:A2 and B1:B2 is merged:
    createSwDoc();
    SwWrtShell* pWrtShell = getSwDocShell()->GetWrtShell();
    SwInsertTableOptions aTableOptions(SwInsertTableFlags::DefaultBorder, 0);
    pWrtShell->InsertTable(aTableOptions, /*nRows=*/2, /*nCols=*/2);
    pWrtShell->MoveTable(GotoPrevTable, fnTableStart);
    SwTableNode* pTableNode = pWrtShell->GetCursor()->GetPointNode().FindTableNode();
    SwTable& rTable = pTableNode->GetTable();
    auto pBox = const_cast<SwTableBox*>(rTable.GetTableBox(u"A1"_ustr));
    pBox->setRowSpan(2);
    pBox = const_cast<SwTableBox*>(rTable.GetTableBox(u"B1"_ustr));
    pBox->setRowSpan(2);
    pBox = const_cast<SwTableBox*>(rTable.GetTableBox(u"A2"_ustr));
    pBox->setRowSpan(-1);
    pBox = const_cast<SwTableBox*>(rTable.GetTableBox(u"B2"_ustr));
    pBox->setRowSpan(-1);

    // When exporting to HTML:
    save(TestFilter::HTML_WRITER);

    // Then make sure that the output is simplified to valid HTML, by omitting the rowspan attribute
    // & the empty <tr> element:
    htmlDocUniquePtr pHtmlDoc = parseHtml(maTempFile);
    // Without the accompanying fix in place, this test would have failed with:
    // - XPath '//tr[1]/td[1]' unexpected 'rowspan' attribute
    // i.e. a combination of rowspan + empty <tr> was emitted.
    assertXPathNoAttribute(pHtmlDoc, "//tr[1]/td[1]", "rowspan");
    assertXPath(pHtmlDoc, "//tr", 1);
}

CPPUNIT_TEST_FIXTURE(Test, testCenteredTableCSSExport)
{
    // Given a document with a centered table:
    createSwDoc();
    SwWrtShell* pWrtShell = getSwDocShell()->GetWrtShell();
    SwInsertTableOptions aTableOptions(SwInsertTableFlags::NONE, 0);
    pWrtShell->InsertTable(aTableOptions, 1, 1);
    pWrtShell->MoveTable(GotoPrevTable, fnTableStart);
    SfxItemSetFixed<RES_FRMATR_BEGIN, RES_FRMATR_END - 1> aSet(pWrtShell->GetAttrPool());
    SwFormatHoriOrient aHoriOrientItem(/*nX=*/0, text::HoriOrientation::CENTER);
    aSet.Put(aHoriOrientItem);
    pWrtShell->SetTableAttr(aSet);

    // When exporting to XHTML:
    setFilterOptions(u"xhtmlns=reqif-xhtml"_ustr);
    save(TestFilter::HTML_WRITER);

    // Then make sure that CSS is used to horizontally position the table:
    xmlDocUniquePtr pXmlDoc = WrapReqifFromTempFile();
    // Without the accompanying fix in place, this test would have failed with:
    // - Expected: 0
    // - Actual  : 1
    // i.e <center> was used to position the table, not CSS.
    assertXPath(pXmlDoc, "//reqif-xhtml:center", 0);
    assertXPath(pXmlDoc, "//reqif-xhtml:table", "style", u"margin-left: auto; margin-right: auto");
}

CPPUNIT_TEST_FIXTURE(Test, testCenteredTableCSSImport)
{
    // Given an XHTML file with a centered (with inline CSS) table, when importing that document:
    setImportFilterOptions(u"xhtmlns=reqif-xhtml"_ustr);
    setImportFilterName(TestFilter::HTML_WRITER);
    createSwDoc("centered-table.xhtml");

    // Then make sure that the table is centered:
    SwDoc* pDoc = getSwDoc();
    const sw::TableFrameFormats& rTableFormats = *pDoc->GetTableFrameFormats();
    const SwFrameFormat* pTableFormat = rTableFormats[0];
    sal_Int16 eHoriOrient = pTableFormat->GetHoriOrient().GetHoriOrient();
    // Without the accompanying fix in place, this test would have failed with:
    // - Expected: 2 (CENTER)
    // - Actual  : 3 (LEFT)
    // i.e. the table alignment was lost on import.
    CPPUNIT_ASSERT_EQUAL(text::HoriOrientation::CENTER, eHoriOrient);
}

CPPUNIT_TEST_FIXTURE(Test, testSpanVendorBackground)
{
    // Given an HTML doc whose <span> style has color, an unknown vendor-prefixed property
    // and background-color, in this order:
    setImportFilterName(TestFilter::HTML_WRITER);
    // When importing that document:
    createSwDoc("span-vendor-background.html");

    // Then make sure the background-color survives the unknown property and ends up
    // as a SvxBrushItem in the last paragraph's direct format item set:
    SwDoc* pDoc = getSwDoc();
    SwNodeIndex aIdx(pDoc->GetNodes().GetEndOfContent(), -1);
    SwTextNode* pTextNode = aIdx.GetNode().GetTextNode();
    CPPUNIT_ASSERT(pTextNode);
    const SfxItemSet* pAttrSet = pTextNode->GetpSwAttrSet();
    CPPUNIT_ASSERT(pAttrSet);
    // Without the accompanying fix in place, this test would have failed with:
    // - Expected: 64 (SfxItemState::SET)
    // - Actual  : 32 (SfxItemState::DEFAULT)
    // i.e. the background color was lost.
    CPPUNIT_ASSERT_EQUAL(SfxItemState::SET, pAttrSet->GetItemState(RES_CHRATR_BACKGROUND, false));
    const SvxBrushItem& rBrush = pAttrSet->Get(RES_CHRATR_BACKGROUND);
    CPPUNIT_ASSERT_EQUAL(Color(41, 41, 41), rBrush.GetColor());
}

CPPUNIT_TEST_FIXTURE(Test, testMailmergeCopy)
{
    // Given a document with a mail merge field:
    createSwDoc();
    uno::Reference<lang::XMultiServiceFactory> xMSF(mxComponent, uno::UNO_QUERY);
    uno::Reference<beans::XPropertySet> xFieldMaster(
        xMSF->createInstance(u"com.sun.star.text.FieldMaster.Database"_ustr), uno::UNO_QUERY);
    xFieldMaster->setPropertyValue(u"DataBaseName"_ustr, cpo::uno::Any(u"Address Book File"_ustr));
    xFieldMaster->setPropertyValue(u"DataTableName"_ustr, cpo::uno::Any(u"address"_ustr));
    xFieldMaster->setPropertyValue(u"DataColumnName"_ustr, cpo::uno::Any(u"FIRSTNAME"_ustr));
    uno::Reference<text::XDependentTextField> xField(
        xMSF->createInstance(u"com.sun.star.text.TextField.Database"_ustr), uno::UNO_QUERY);
    xField->attachTextFieldMaster(xFieldMaster);
    uno::Reference<text::XTextDocument> xTextDocument(mxComponent, uno::UNO_QUERY);
    uno::Reference<text::XText> xText = xTextDocument->getText();
    uno::Reference<text::XTextCursor> xCursor = xText->createTextCursor();
    uno::Reference<beans::XPropertySet> xFieldProps(xField, uno::UNO_QUERY);
    xFieldProps->setPropertyValue(u"Content"_ustr, cpo::uno::Any(u"content"_ustr));
    xText->insertTextContent(xCursor, xField, false);
    SwWrtShell* pWrtShell = getSwDocShell()->GetWrtShell();
    pWrtShell->SelAll();
    rtl::Reference<SwTransferable> xTransferable(new SwTransferable(*pWrtShell));
    xTransferable->Cut();

    // When copying that as HTML:
    datatransfer::DataFlavor aFlavor;
    aFlavor.MimeType = u"text/html"_ustr;
    aFlavor.DataType = cppu::UnoType<cpo::uno::Sequence<sal_Int8>>::get();
    cpo::uno::Any aData = xTransferable->getTransferData(aFlavor);

    // Then make sure the field value is part of the HTML produced from the clipboard document:
    cpo::uno::Sequence<sal_Int8> aBytes;
    aData >>= aBytes;
    SvMemoryStream aMemory;
    aMemory.WriteBytes(aBytes.getConstArray(), aBytes.getLength());
    aMemory.Seek(0);
    htmlDocUniquePtr pHtmlDoc = parseHtmlStream(&aMemory);
    OUString aContent = getXPathContent(pHtmlDoc, "/html/body/p/text()");
    CPPUNIT_ASSERT_EQUAL(u"content"_ustr, aContent.trim());
}
}

CPPUNIT_TEST_FIXTURE(Test, testLinkedStyleSheetAppliesOnlyAfterLinkUpdateAllowed)
{
    // Given an HTML document that links a style sheet, loaded with links updated on request:
    setImportFilterName(TestFilter::HTML_WRITER);
    createSwDoc("linked-style-sheet.html");

    // Then the document is not styled by the sheet yet, but the paragraph of a class keeps its
    // own style:
    uno::Reference<text::XTextRange> xPlain = getParagraph(1, u"plain"_ustr);
    uno::Reference<text::XTextRange> xNote = getParagraph(2, u"note"_ustr);
    CPPUNIT_ASSERT(getProperty<Color>(xPlain, u"CharColor"_ustr) != Color(0xff0000));
    CPPUNIT_ASSERT(getProperty<OUString>(xNote, u"ParaStyleName"_ustr).endsWith(".note"));
    CPPUNIT_ASSERT_EQUAL(awt::FontWeight::NORMAL, getProperty<float>(xNote, u"CharWeight"_ustr));

    // When the user allows link updates, the styles take the properties of the sheet:
    getSwDocShell()->AllowLinkUpdate();
    CPPUNIT_ASSERT_EQUAL(Color(0xff0000), getProperty<Color>(xPlain, u"CharColor"_ustr));
    CPPUNIT_ASSERT_EQUAL(Color(0xff0000), getProperty<Color>(xNote, u"CharColor"_ustr));
    CPPUNIT_ASSERT_EQUAL(awt::FontWeight::BOLD, getProperty<float>(xNote, u"CharWeight"_ustr));
}

CPPUNIT_TEST_FIXTURE(Test, testLinkedStyleSheetAfterEditsBeforeLinkUpdateAllowed)
{
    // Given an HTML document that links a style sheet, loaded with links updated on request:
    setImportFilterName(TestFilter::HTML_WRITER);
    createSwDoc("linked-style-sheet.html");

    // And the user types and deletes the style of a class before allowing link updates:
    SwWrtShell* pWrtShell = getSwDocShell()->GetWrtShell();
    pWrtShell->Insert(u"x"_ustr);
    IDocumentUndoRedo& rUndoRedo = getSwDoc()->GetIDocumentUndoRedo();
    CPPUNIT_ASSERT(rUndoRedo.GetUndoActionCount() > 0);
    uno::Reference<text::XTextRange> xNote = getParagraph(2, u"note"_ustr);
    OUString aNoteStyle = getProperty<OUString>(xNote, u"ParaStyleName"_ustr);
    uno::Reference<container::XNameContainer> xParaStyles(getStyles(u"ParagraphStyles"_ustr),
                                                          uno::UNO_QUERY_THROW);
    xParaStyles->removeByName(aNoteStyle);

    // When the user allows link updates, the remaining styles take the properties of the sheet,
    // and the edits made before can no longer be undone:
    getSwDocShell()->AllowLinkUpdate();
    uno::Reference<text::XTextRange> xPlain = getParagraph(1);
    CPPUNIT_ASSERT_EQUAL(Color(0xff0000), getProperty<Color>(xPlain, u"CharColor"_ustr));
    CPPUNIT_ASSERT_EQUAL(sal_Int32(0), sal_Int32(rUndoRedo.GetUndoActionCount()));
}

CPPUNIT_TEST_FIXTURE(Test, testLinkedStyleSheetKeepsDocumentOrder)
{
    // Given an HTML document with a style sheet of its own before and after a linked one, loaded
    // with links updated on request:
    setImportFilterName(TestFilter::HTML_WRITER);
    createSwDoc("linked-style-sheet-order.html");

    // When the user allows link updates:
    getSwDocShell()->AllowLinkUpdate();

    // Then each rule is overridden only by a later sheet, as at load:
    uno::Reference<text::XTextRange> xPlain = getParagraph(1, u"plain"_ustr);
    // Without the accompanying fix in place, this test would have failed with:
    // - Expected: rgba[0000ffff]
    // - Actual  : rgba[ff0000ff]
    // i.e. the linked sheet overrode the sheet that follows it in the document.
    CPPUNIT_ASSERT_EQUAL(Color(0x0000ff), getProperty<Color>(xPlain, u"CharColor"_ustr));
    CPPUNIT_ASSERT_EQUAL(awt::FontWeight::NORMAL, getProperty<float>(xPlain, u"CharWeight"_ustr));
}

CPPUNIT_TEST_FIXTURE(Test, testLinkedStyleSheetAppliesAtLoadWhenLinkUpdatesAllowed)
{
    // Given an HTML document that links a style sheet, loaded with links updated without asking:
    uno::Sequence<beans::PropertyValue> aParams = {
        comphelper::makePropertyValue(u"FilterName"_ustr, u"HTML (StarWriter)"_ustr),
        comphelper::makePropertyValue(u"UpdateDocMode"_ustr,
                                      sal_Int16(document::UpdateDocMode::QUIET_UPDATE)),
    };
    loadWithParams(createFileURL(u"linked-style-sheet.html"), aParams);

    // Then the document is styled by the sheet at once:
    uno::Reference<text::XTextRange> xPlain = getParagraph(1, u"plain"_ustr);
    uno::Reference<text::XTextRange> xNote = getParagraph(2, u"note"_ustr);
    CPPUNIT_ASSERT_EQUAL(Color(0xff0000), getProperty<Color>(xPlain, u"CharColor"_ustr));
    CPPUNIT_ASSERT_EQUAL(awt::FontWeight::BOLD, getProperty<float>(xNote, u"CharWeight"_ustr));
}

CPPUNIT_TEST_FIXTURE(Test, testDisplayNoneImport)
{
    // Given an HTML document with a "display: none" span:
    setImportFilterName(TestFilter::HTML_WRITER);
    // When importing that document:
    createSwDoc("hidden-text.html");

    // Then make sure the pasted run is imported as hidden text
    // (SvxCharHiddenItem, i.e. RES_CHRATR_HIDDEN):
    SwDoc* pDoc = getSwDocShell()->GetDoc();
    SwNodeIndex aIdx(pDoc->GetNodes().GetEndOfContent(), -1);
    SwTextNode* pTextNode = aIdx.GetNode().GetTextNode();
    CPPUNIT_ASSERT(pTextNode);
    // Without the accompanying fix in place, this test would have failed, the paragraph had no
    // spans with direct char formats.
    CPPUNIT_ASSERT(pTextNode->HasHints());
    const SwpHints& rHints = pTextNode->GetSwpHints();
    const SwFormatAutoFormat* pAutoFmt = nullptr;
    for (size_t i = 0; i < rHints.Count(); ++i)
    {
        const SwTextAttr* pHint = rHints.Get(i);
        if (pHint->Which() == RES_TXTATR_AUTOFMT)
        {
            pAutoFmt = &pHint->GetAutoFormat();
            break;
        }
    }
    CPPUNIT_ASSERT(pAutoFmt);
    const SfxItemSet& rSet = *pAutoFmt->GetStyleHandle();
    const SvxCharHiddenItem* pHidden = rSet.GetItemIfSet(RES_CHRATR_HIDDEN);
    CPPUNIT_ASSERT(pHidden);
    CPPUNIT_ASSERT(pHidden->GetValue());
}

CPPUNIT_TEST_FIXTURE(Test, testHTMLPasteHyperlinkLeak)
{
    // Given a document whose middle paragraph is an empty bullet wrapped in an empty
    // <text:a> hyperlink (so the paragraph carries a zero-length Internet_link hint and
    // a zero-length autofmt holding Blue + Underline):
    createSwDoc("html-paste-link-leak.odt");
    SwWrtShell* pWrtShell = getSwDocShell()->GetWrtShell();
    pWrtShell->SttEndDoc(/*bStt=*/true);
    pWrtShell->Down(/*bSelect=*/false);

    // When pasting an HTML list whose first and third items are links, with a plain-text
    // item in the middle:
    OString const aHtml
        = "<!DOCTYPE html><html><head>"
          "<style>a:link { color: #000080; text-decoration: underline }</style>"
          "</head><body link=\"#000080\">"
          "<ul><li><p><a href=\"https://example.com/a\">first</a></p>"
          "<ul><li><p>middle</p></li></ul>"
          "<li><p><a href=\"https://example.com/b\">third</a></p></li></ul>"
          "</body></html>"_ostr;
    rtl::Reference<TransferDataContainer> xTransferable(new TransferDataContainer);
    xTransferable->CopyByteString(SotClipboardFormatId::HTML, aHtml);
    TransferableDataHelper aHelper(xTransferable);
    SwTransferable::PasteFormat(*pWrtShell, aHelper, SotClipboardFormatId::HTML);

    // Then make sure the middle pasted paragraph does not inherit the hyperlink color and underline
    // from the destination's hidden autofmt:
    uno::Reference<text::XTextRange> xMiddle = getParagraph(3);
    CPPUNIT_ASSERT_EQUAL(u"middle"_ustr, xMiddle->getString());
    // Without the accompanying fix in place, this test would have failed with:
    // - Expected: -1
    // - Actual  : 128
    // i.e. the text was blue + underline, which is unexpected.
    CPPUNIT_ASSERT_EQUAL(sal_Int32(-1),
                         getProperty<sal_Int32>(xMiddle, u"CharColor"_ustr));
    CPPUNIT_ASSERT_EQUAL(awt::FontUnderline::NONE,
                         getProperty<sal_Int16>(xMiddle, u"CharUnderline"_ustr));

    // And make sure all pasted paragraphs share the font inherited from the paste target, so a
    // link item mid-list does not look sans among serif siblings:
    OUString aFirstFont
        = getProperty<OUString>(getRun(getParagraph(2), 1, u"first"_ustr), u"CharFontName"_ustr);
    OUString aMiddleFont = getProperty<OUString>(xMiddle, u"CharFontName"_ustr);
    CPPUNIT_ASSERT_EQUAL(aFirstFont, aMiddleFont);
}

CPPUNIT_TEST_FIXTURE(Test, testHTMLPasteHyperlinkLeakKeepParaColor)
{
    // Given a document whose middle paragraph is an empty bullet wrapped in an empty
    // <text:a> hyperlink, and whose paragraph format sets the font color to red:
    createSwDoc("html-paste-link-leak-red.odt");
    SwWrtShell* pWrtShell = getSwDocShell()->GetWrtShell();
    pWrtShell->SttEndDoc(/*bStt=*/true);
    pWrtShell->Down(/*bSelect=*/false);

    // When pasting an HTML list whose first and third items are links, with a plain-text
    // item in the middle:
    OString const aHtml
        = "<!DOCTYPE html><html><head>"
          "<style>a:link { color: #000080; text-decoration: underline }</style>"
          "</head><body link=\"#000080\">"
          "<ul><li><p><a href=\"https://example.com/a\">first</a></p>"
          "<ul><li><p>middle</p></li></ul>"
          "<li><p><a href=\"https://example.com/b\">third</a></p></li></ul>"
          "</body></html>"_ostr;
    rtl::Reference<TransferDataContainer> xTransferable(new TransferDataContainer);
    xTransferable->CopyByteString(SotClipboardFormatId::HTML, aHtml);
    TransferableDataHelper aHelper(xTransferable);
    SwTransferable::PasteFormat(*pWrtShell, aHelper, SotClipboardFormatId::HTML);

    // Then make sure the middle pasted paragraph keeps the destination paragraph's own red
    // color instead of falling back to auto because the hyperlink leak was cleared:
    uno::Reference<text::XTextRange> xMiddle = getParagraph(3);
    CPPUNIT_ASSERT_EQUAL(u"middle"_ustr, xMiddle->getString());
    // Without the accompanying fix in place, this test would have failed with:
    // - Expected: 16711680 (COL_RED)
    // - Actual  : -1 (COL_AUTO)
    // i.e. the color was cleared to auto, dropping the paragraph's own red.
    CPPUNIT_ASSERT_EQUAL(sal_Int32(0xff0000),
                         getProperty<sal_Int32>(xMiddle, u"CharColor"_ustr));
    CPPUNIT_ASSERT_EQUAL(awt::FontUnderline::NONE,
                         getProperty<sal_Int16>(xMiddle, u"CharUnderline"_ustr));
}

CPPUNIT_PLUGIN_IMPLEMENT();

/* vim:set shiftwidth=4 softtabstop=4 expandtab: */
