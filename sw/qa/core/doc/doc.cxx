/* -*- Mode: C++; tab-width: 4; indent-tabs-mode: nil; c-basic-offset: 4 -*- */
/*
 * This file is part of the LibreOffice project.
 *
 * This Source Code Form is subject to the terms of the Mozilla Public
 * License, v. 2.0. If a copy of the MPL was not distributed with this
 * file, You can obtain one at http://mozilla.org/MPL/2.0/.
 */

#include <swmodeltestbase.hxx>

#include <com/sun/star/awt/ActionEvent.hpp>
#include <com/sun/star/awt/XActionListener.hpp>
#include <com/sun/star/document/XEmbeddedObjectSupplier.hpp>
#include <com/sun/star/document/UpdateDocMode.hpp>
#include <com/sun/star/drawing/XControlShape.hpp>
#include <com/sun/star/drawing/XDrawPagesSupplier.hpp>
#include <com/sun/star/drawing/XDrawPageSupplier.hpp>
#include <com/sun/star/form/FormButtonType.hpp>
#include <com/sun/star/form/submission/XSubmission.hpp>
#include <com/sun/star/form/XFormsSupplier.hpp>
#include <com/sun/star/form/XLoadable.hpp>
#include <com/sun/star/graphic/XGraphic.hpp>
#include <com/sun/star/lang/XInitialization.hpp>
#include <com/sun/star/ucb/UniversalContentBroker.hpp>
#include <com/sun/star/ucb/XContentProvider.hpp>
#include <com/sun/star/view/XControlAccess.hpp>
#include <com/sun/star/view/XSelectionSupplier.hpp>
#include <com/sun/star/sdb/CommandType.hpp>
#include <com/sun/star/text/XTextEmbeddedObjectsSupplier.hpp>
#include <com/sun/star/text/XTextTable.hpp>
#include <com/sun/star/text/XTextTablesSupplier.hpp>
#include <com/sun/star/container/XIndexAccess.hpp>
#include <comphelper/propertysequence.hxx>
#include <com/sun/star/awt/FontSlant.hpp>
#include <com/sun/star/style/ParagraphAdjust.hpp>
#include <com/sun/star/table/XCellRange.hpp>
#include <com/sun/star/xforms/XFormsSupplier.hpp>
#include <com/sun/star/xforms/XModel.hpp>
#include <com/sun/star/xml/dom/XDocument.hpp>
#include <com/sun/star/xml/dom/XNodeList.hpp>
#include <editeng/adjustitem.hxx>
#include <editeng/svxenum.hxx>
#include <editeng/postitem.hxx>
#include <names.hxx>
#include <tblafmt.hxx>
#include <tools/color.hxx>
#include <editeng/colritem.hxx>
#include <editeng/brushitem.hxx>
#include <unotest/mockhttpserver.hxx>

#include <comphelper/classids.hxx>
#include <comphelper/processfactory.hxx>
#include <tools/globname.hxx>
#include <svtools/embedhlp.hxx>
#include <editeng/acorrcfg.hxx>
#include <editeng/frmdiritem.hxx>
#include <editeng/svxacorr.hxx>
#include <vcl/errinf.hxx>
#include <vcl/event.hxx>
#include <editeng/langitem.hxx>
#include <vcl/scheduler.hxx>
#include <vcl/vclevent.hxx>
#include <tools/stream.hxx>
#include <comphelper/propertyvalue.hxx>
#include <comphelper/scopeguard.hxx>
#include <sfx2/dispatch.hxx>
#include <sfx2/viewfrm.hxx>
#include <svl/stritem.hxx>
#include <svx/svdograf.hxx>
#include <svx/svxids.hrc>

#include <wrtsh.hxx>
#include <fmtanchr.hxx>
#include <frameformats.hxx>
#include <docsh.hxx>
#include <edtwin.hxx>
#include <view.hxx>
#include <ndtxt.hxx>
#include <swdtflvr.hxx>
#include <unotxdoc.hxx>
#include <UndoManager.hxx>
#include <IDocumentRedlineAccess.hxx>
#include <frmmgr.hxx>
#include <formatflysplit.hxx>
#include <IDocumentLayoutAccess.hxx>
#include <rootfrm.hxx>
#include <pagefrm.hxx>
#include <sortedobjs.hxx>
#include <itabenum.hxx>
#include <redline.hxx>
#include <UndoRedline.hxx>
#include <editeng/memberids.h>

/// Covers sw/source/core/doc/ fixes.
class SwCoreDocTest : public SwModelTestBase
{
public:
    SwCoreDocTest()
        : SwModelTestBase(u"/sw/qa/core/doc/data/"_ustr)
    {
    }

    /// Writes to maTempFile a document whose XForms instance names xforms-instance.xml and holds
    /// aInlineData, with a binding to its name element. A document in the source tree cannot hold
    /// the file's absolute URL.
    void writeDocumentWithXFormsInstanceURL(std::string_view aInlineData)
    {
        const OString aInstanceURL
            = OUStringToOString(createFileURL(u"xforms-instance.xml"), RTL_TEXTENCODING_UTF8);
        SvFileStream aStream(maTempFile.GetURL(), StreamMode::WRITE | StreamMode::TRUNC);
        aStream.WriteOString(Concat2View(
            "<?xml version=\"1.0\" encoding=\"UTF-8\"?>"
            "<office:document xmlns:office=\"urn:oasis:names:tc:opendocument:xmlns:office:1.0\""
            " xmlns:text=\"urn:oasis:names:tc:opendocument:xmlns:text:1.0\""
            " xmlns:xforms=\"http://www.w3.org/2002/xforms\" office:version=\"1.4\""
            " office:mimetype=\"application/vnd.oasis.opendocument.text\">"
            "<office:body><office:text><office:forms>"
            "<xforms:model id=\"Model\">"
            "<xforms:instance src=\""
            + aInstanceURL + "\">" + aInlineData
            + "</xforms:instance>"
              "<xforms:bind id=\"Name\" nodeset=\"/data/name\"/>"
              "</xforms:model>"
              "</office:forms><text:p/></office:text></office:body></office:document>"));
    }

    /// Loads embedded-drawing-linked-image.fodt: a Writer document holding a Draw object whose page
    /// has a linked image. An embedded document has no base URL of its own, so the link is pointed
    /// at the image's full URL in a temporary copy.
    void loadEmbeddedDrawingWithLinkedImage()
    {
        SvFileStream aTemplate(createFileURL(u"embedded-drawing-linked-image.fodt"),
                               StreamMode::READ);
        OString aContent = read_uInt8s_ToOString(aTemplate, aTemplate.remainingSize());
        aContent = aContent.replaceAll(
            "\"linked-image.png\""_ostr,
            "\"" + OUStringToOString(createFileURL(u"linked-image.png"), RTL_TEXTENCODING_UTF8)
                + "\"");
        utl::TempFileNamed aDocument(u"", true, u".fodt");
        aDocument.EnableKillingFile();
        aDocument.GetStream(StreamMode::WRITE)->WriteOString(aContent);
        aDocument.CloseStream();
        loadFromURL(aDocument.GetURL(),
                    { comphelper::makePropertyValue(u"FilterName"_ustr,
                                                    u"OpenDocument Text Flat XML"_ustr) });
    }

    /// Compares the loaded document with an older version of it and shows the differences as
    /// tracked changes.
    void compareWith(std::u16string_view rOldFile)
    {
        uno::Sequence<beans::PropertyValue> aArgs = {
            comphelper::makePropertyValue(u"URL"_ustr, createFileURL(rOldFile)),
            comphelper::makePropertyValue(u"NoAcceptDialog"_ustr, true),
        };
        dispatchCommand(mxComponent, u".uno:CompareDocuments"_ustr, aArgs);
    }

    /// Counts the tracked changes of the document that have the type eType.
    size_t countRedlines(RedlineType eType)
    {
        const SwRedlineTable& rRedlines = getSwDoc()->getIDocumentRedlineAccess().GetRedlineTable();
        return std::count_if(rRedlines.begin(), rRedlines.end(),
                             [eType](const SwRangeRedline* pRedline)
                             { return pRedline->GetType() == eType; });
    }
};

CPPUNIT_TEST_FIXTURE(SwCoreDocTest, testMathInsertAnchorType)
{
    // Given an empty document.
    createSwDoc();
    SwDoc* pDoc = getSwDoc();

    // When inserting a math object.
    SwWrtShell* pShell = getSwDocShell()->GetWrtShell();
    SvGlobalName aGlobalName(SO3_SM_CLASSID);
    pShell->InsertObject(svt::EmbeddedObjectRef(), &aGlobalName);

    // Then the anchor type should be as-char.
    sw::SpzFrameFormats& rFormats = *pDoc->GetSpzFrameFormats();
    CPPUNIT_ASSERT_EQUAL(static_cast<size_t>(1), rFormats.size());
    const SwFrameFormat& rFormat = *rFormats[0];
    const SwFormatAnchor& rAnchor = rFormat.GetAnchor();
    // Without the accompanying fix in place, this test would have failed with:
    // - Expected: 1
    // - Actual  : 4
    // i.e. the anchor type was at-char, not as-char.
    CPPUNIT_ASSERT_EQUAL(RndStdIds::FLY_AS_CHAR, rAnchor.GetAnchorId());
    ErrorRegistry::Reset();
}

CPPUNIT_TEST_FIXTURE(SwCoreDocTest, testTextboxTextRotateAngle)
{
    // Check the writing direction of the only TextFrame in the document.
    createSwDoc("textbox-textrotateangle.odt");
    SwDoc* pDoc = getSwDoc();
    sw::SpzFrameFormats& rFrameFormats = *pDoc->GetSpzFrameFormats();
    CPPUNIT_ASSERT_EQUAL(static_cast<size_t>(2), rFrameFormats.size());
    CPPUNIT_ASSERT_EQUAL(o3tl::narrowing<sal_uInt16>(RES_DRAWFRMFMT), rFrameFormats[0]->Which());
    CPPUNIT_ASSERT_EQUAL(o3tl::narrowing<sal_uInt16>(RES_FLYFRMFMT), rFrameFormats[1]->Which());
    SvxFrameDirection eActual = rFrameFormats[1]->GetAttrSet().GetItem(RES_FRAMEDIR)->GetValue();

    // Without the accompanying fix in place, this test would have failed with:
    // - Expected: 5 (btlr)
    // - Actual  : 0 (lrtb)
    // i.e. the writing direction was in the ODT file, but it was lost on import in the textbox
    // case.
    CPPUNIT_ASSERT_EQUAL(SvxFrameDirection::Vertical_LR_BT, eActual);
    ErrorRegistry::Reset();
}

CPPUNIT_TEST_FIXTURE(SwCoreDocTest, testNumDownIndent)
{
    createSwDoc("num-down-indent.docx");
    SwDocShell* pDocShell = getSwDocShell();
    SwWrtShell* pWrtShell = pDocShell->GetWrtShell();
    pWrtShell->Down(/*bSelect=*/false);
    SwEditWin& rEditWin = pDocShell->GetView()->GetEditWin();
    KeyEvent aKeyEvent(0, KEY_TAB);
    rEditWin.KeyInput(aKeyEvent);
    SwTextNode* pTextNode = pWrtShell->GetCursor()->GetPointNode().GetTextNode();

    // Without the accompanying fix in place, this test would have failed with:
    // - Expected: \tB
    // - Actual  : B
    // i.e. pressing <tab> at the start of the paragraph did not change the layout.
    CPPUNIT_ASSERT_EQUAL(u"\tB"_ustr, pTextNode->GetText());
    ErrorRegistry::Reset();
}

CPPUNIT_TEST_FIXTURE(SwCoreDocTest, testBulletsOnSpaceOff)
{
    SvxAutoCorrect* pAutoCorrect = SvxAutoCorrCfg::Get().GetAutoCorrect();
    pAutoCorrect->GetSwFlags().bSetNumRule = false;
    pAutoCorrect->GetSwFlags().bSetNumRuleAfterSpace = false;

    createSwDoc();
    SwDocShell* pDocShell = getSwDocShell();
    SwWrtShell* pWrtShell = pDocShell->GetWrtShell();
    pWrtShell->Down(/*bSelect=*/false);
    SwEditWin& rEditWin = pDocShell->GetView()->GetEditWin();
    KeyEvent aKeyEvent('-', 0);
    rEditWin.KeyInput(aKeyEvent);
    KeyEvent aKeyEvent2(' ', KEY_SPACE);
    rEditWin.KeyInput(aKeyEvent2);
    KeyEvent aKeyEvent3('a', 0);
    rEditWin.KeyInput(aKeyEvent3);
    SwTextNode* pTextNode = pWrtShell->GetCursor()->GetPointNode().GetTextNode();

    CPPUNIT_ASSERT_EQUAL(u"- a"_ustr, pTextNode->GetText());
    ErrorRegistry::Reset();
}

CPPUNIT_TEST_FIXTURE(SwCoreDocTest, testBulletsOnSpace)
{
    SvxAutoCorrect* pAutoCorrect = SvxAutoCorrCfg::Get().GetAutoCorrect();
    pAutoCorrect->GetSwFlags().bSetNumRule = true;
    pAutoCorrect->GetSwFlags().bSetNumRuleAfterSpace = true;

    createSwDoc();
    SwDocShell* pDocShell = getSwDocShell();
    SwWrtShell* pWrtShell = pDocShell->GetWrtShell();
    pWrtShell->Down(/*bSelect=*/false);
    SwEditWin& rEditWin = pDocShell->GetView()->GetEditWin();
    KeyEvent aKeyEvent('-', 0);
    rEditWin.KeyInput(aKeyEvent);
    KeyEvent aKeyEvent2(' ', KEY_SPACE);
    rEditWin.KeyInput(aKeyEvent2);
    KeyEvent aKeyEvent3('a', 0);
    rEditWin.KeyInput(aKeyEvent3);
    SwTextNode* pTextNode = pWrtShell->GetCursor()->GetPointNode().GetTextNode();

    // '- ' was converted into bullet
    CPPUNIT_ASSERT_EQUAL(u"a"_ustr, pTextNode->GetText());
    ErrorRegistry::Reset();
}

CPPUNIT_TEST_FIXTURE(SwCoreDocTest, testKeepSpacesWhenNotBullet)
{
    // Tests that typing a one-letter word followed by a space doesn’t end up deleting the space
    // when the bullet point converter is enabled. See tdf#171135.
    SvxAutoCorrect* pAutoCorrect = SvxAutoCorrCfg::Get().GetAutoCorrect();
    pAutoCorrect->GetSwFlags().bSetNumRule = true;
    pAutoCorrect->GetSwFlags().bSetNumRuleAfterSpace = true;

    createSwDoc();
    SwDocShell* pDocShell = getSwDocShell();
    SwWrtShell* pWrtShell = pDocShell->GetWrtShell();
    pWrtShell->Down(/*bSelect=*/false);
    SwEditWin& rEditWin = pDocShell->GetView()->GetEditWin();
    KeyEvent aKeyEvent('I', 0);
    rEditWin.KeyInput(aKeyEvent);
    KeyEvent aKeyEvent2(' ', KEY_SPACE);
    rEditWin.KeyInput(aKeyEvent2);
    SwTextNode* pTextNode = pWrtShell->GetCursor()->GetPointNode().GetTextNode();

    // The space should still be there
    CPPUNIT_ASSERT_EQUAL(u"I "_ustr, pTextNode->GetText());
    ErrorRegistry::Reset();
}

CPPUNIT_TEST_FIXTURE(SwCoreDocTest, testLocaleIndependentTemplate)
{
    createSwDoc("locale-independent-template.odt");
    SwDocShell* pDocShell = getSwDocShell();
    SwWrtShell* pWrtShell = pDocShell->GetWrtShell();
    SfxItemSet aSet(pWrtShell->GetAttrPool(), svl::Items<RES_CHRATR_LANGUAGE, RES_CHRATR_LANGUAGE>);
    pWrtShell->GetCurAttr(aSet);
    const SvxLanguageItem* pItem = aSet.GetItem(RES_CHRATR_LANGUAGE);
    CPPUNIT_ASSERT(pItem);
    LanguageType eLang = pItem->GetValue();

    // Without the accompanying fix in place, this test would have failed with:
    // - Expected: 1033 (LANGUAGE_ENGLISH_US)
    // - Actual  : 1023 (LANGUAGE_DONTKNOW)
    // i.e. the status bar and the format -> character dialog didn't fall back to the UI locale when
    // an explicit language was not set for the document.
    CPPUNIT_ASSERT_EQUAL(LANGUAGE_ENGLISH_US, eLang);
    ErrorRegistry::Reset();
}

CPPUNIT_TEST_FIXTURE(SwCoreDocTest, testTextBoxZOrder)
{
    createSwDoc("textbox-zorder.docx");
    SwDoc* pDoc = getSwDoc();
    sw::SpzFrameFormats& rFormats = *pDoc->GetSpzFrameFormats();
    CPPUNIT_ASSERT_EQUAL(static_cast<size_t>(3), rFormats.size());
    const sw::SpzFrameFormat* pEllipse = rFormats[2];
    const SdrObject* pEllipseShape = pEllipse->FindRealSdrObject();
    // Make sure we test the right shape.
    CPPUNIT_ASSERT_EQUAL(u"Shape3"_ustr, pEllipseShape->GetName());
    // Without the accompanying fix in place, this test would have failed with:
    // - Expected: 2
    // - Actual  : 1
    // i.e. the ellipse was under the frame of the shape-frame pair, not on top of it.
    CPPUNIT_ASSERT_EQUAL(static_cast<sal_uInt32>(2), pEllipseShape->GetOrdNum());
}

CPPUNIT_TEST_FIXTURE(SwCoreDocTest, testShapeZOrderOverTextBox)
{
    // Given a document with a shape that has a text box at the bottom and two plain shapes over
    // it, the three of them asking for that order:
    createSwDoc("textbox-shape-zorder.docx");

    // Then the shapes have to keep the order the document gives them.
    uno::Reference<beans::XPropertySet> xBottom(getShapeByName(u"WithTextBox"), uno::UNO_QUERY);
    uno::Reference<beans::XPropertySet> xMiddle(getShapeByName(u"Middle"), uno::UNO_QUERY);
    uno::Reference<beans::XPropertySet> xTop(getShapeByName(u"Top"), uno::UNO_QUERY);
    CPPUNIT_ASSERT(xBottom.is());
    CPPUNIT_ASSERT(xMiddle.is());
    CPPUNIT_ASSERT(xTop.is());

    sal_Int32 nBottom = 0;
    sal_Int32 nMiddle = 0;
    sal_Int32 nTop = 0;
    xBottom->getPropertyValue(u"ZOrder"_ustr) >>= nBottom;
    xMiddle->getPropertyValue(u"ZOrder"_ustr) >>= nMiddle;
    xTop->getPropertyValue(u"ZOrder"_ustr) >>= nTop;

    // Without the accompanying fix in place, this test would have failed with:
    // - Expected: 1
    // - Actual  : 2
    // The shape over the text box was put one place too high and ended up over the shape that
    // should have covered it: the import added a place for the text frame of the text box,
    // which the z-order it read back does not count.
    CPPUNIT_ASSERT_EQUAL(static_cast<sal_Int32>(0), nBottom);
    CPPUNIT_ASSERT_EQUAL(static_cast<sal_Int32>(1), nMiddle);
    CPPUNIT_ASSERT_EQUAL(static_cast<sal_Int32>(2), nTop);
}

CPPUNIT_TEST_FIXTURE(SwCoreDocTest, testTextBoxMakeFlyFrame)
{
    // Given a document with an as-char textbox (as-char draw format + at-char fly format):
    createSwDoc("textbox-makeflyframe.docx");

    // When cutting the textbox and pasting it to a new document:
    selectShape(1);
    SwDocShell* pDocShell = getSwDocShell();
    SwWrtShell* pWrtShell = pDocShell->GetWrtShell();
    rtl::Reference<SwTransferable> pTransfer = new SwTransferable(*pWrtShell);
    pTransfer->Cut();
    TransferableDataHelper aHelper(pTransfer);
    mxComponent2 = loadFromDesktop(u"private:factory/swriter"_ustr,
                                   u"com.sun.star.text.TextDocument"_ustr, {});
    SwXTextDocument* pTextDoc2 = dynamic_cast<SwXTextDocument*>(mxComponent2.get());
    SwDocShell* pDocShell2 = pTextDoc2->GetDocShell();
    SwWrtShell* pWrtShell2 = pDocShell2->GetWrtShell();
    SwTransferable::Paste(*pWrtShell2, aHelper);

    // Then make sure its fly frame is created.
    xmlDocUniquePtr pLayout = parseLayoutDump(mxComponent2);
    // Without the accompanying fix in place, this test would have failed, because the first text
    // frame in the body frame had an SwAnchoredDrawObject anchored to it, but not a fly frame, so
    // a blank square was painted, not the image.
    assertXPath(pLayout, "/root/page/body/txt/anchored/fly", 1);
}

CPPUNIT_TEST_FIXTURE(SwCoreDocTest, testIMEGrouping)
{
// TODO figure out why the ext text input in this test code reaches the wrong window on
// non-headless.
#if !defined MACOSX && !defined _WIN32
    // Given an empty document:
    createSwDoc();
    SwDoc* pDoc = getSwDoc();
    // Make sure no idle is in action, so the ExtTextInput events go to SwEditWin.
    Scheduler::ProcessEventsToIdle();

    // When pressing two keys via IME:
    SwDocShell* pDocShell = getSwDocShell();
    SwEditWin& rEditWin = pDocShell->GetView()->GetEditWin();
    rEditWin.PostExtTextInputEvent(VclEventId::ExtTextInput, u"a"_ustr);
    rEditWin.PostExtTextInputEvent(VclEventId::EndExtTextInput, u""_ustr);
    rEditWin.PostExtTextInputEvent(VclEventId::ExtTextInput, u"b"_ustr);
    rEditWin.PostExtTextInputEvent(VclEventId::EndExtTextInput, u""_ustr);

    // Then make sure that gets grouped together to a single undo action:
    SwWrtShell* pWrtShell = pDocShell->GetWrtShell();
    SwTextNode* pTextNode = pWrtShell->GetCursor()->GetPointNode().GetTextNode();
    CPPUNIT_ASSERT_EQUAL(u"ab"_ustr, pTextNode->GetText());
    // Without the accompanying fix in place, this test would have failed with:
    // - Expected: 1
    // - Actual  : 2
    // i.e. 2 subsequent IME events got their own undo actions.
    CPPUNIT_ASSERT_EQUAL(static_cast<size_t>(1), pDoc->GetUndoManager().GetUndoActionCount());
#endif
}

// tdf#168832 ensure internal hint characters don't get through text input
CPPUNIT_TEST_FIXTURE(SwCoreDocTest, testExtTextInputInvalidChars)
{
// TODO figure out why the ext text input in this test code reaches the wrong window on
// non-headless.
#if !defined MACOSX && !defined _WIN32
    sal_uInt32 i;

    // Given an empty document:
    createSwDoc();
    // Make sure no idle is in action, so the ExtTextInput events go to SwEditWin.
    Scheduler::ProcessEventsToIdle();

    SwDocShell* pDocShell = getSwDocShell();
    SwEditWin& rEditWin = pDocShell->GetView()->GetEditWin();

    typedef struct
    {
        const char* detail;
        OUString input;
        OUString expected;
    } TestCase;

    static const TestCase tests[] = {
        {
            .detail = "test: mixed",
            // When valid and invalid characters exist in the input data
            .input = u"asdr"_ustr + OUStringChar(CH_TXTATR_BREAKWORD)
                     + OUStringChar(CH_TXT_ATR_FIELDSEP) + OUStringChar(CH_TXT_ATR_INPUTFIELDSTART)
                     + u"zxcv"_ustr + OUStringChar(CH_TXT_ATR_INPUTFIELDEND)
                     + OUStringChar(CH_TXT_ATR_FORMELEMENT) + OUStringChar(CH_TXT_ATR_FIELDSTART)
                     + OUStringChar(CH_TXT_ATR_FIELDEND) + u"qwer"_ustr,
            // The invalid characters are removed
            .expected = u"asdrzxcvqwer"_ustr,
        },
        {
            .detail = "test: only invalid",
            // When only invalid characters existing in the input data
            .input = OUStringChar(CH_TXTATR_BREAKWORD) + OUStringChar(CH_TXT_ATR_FIELDSEP)
                     + OUStringChar(CH_TXT_ATR_INPUTFIELDSTART),
            // The result is an empty string
            .expected = u""_ustr,
        },
        {
            .detail = "test: first invalid",
            // When the first input character is invalid
            .input = OUStringChar(CH_TXTATR_BREAKWORD) + OUStringChar(CH_TXT_ATR_FIELDSEP)
                     + OUStringChar(CH_TXT_ATR_INPUTFIELDSTART) + u"foobar"_ustr,
            // The remaining characters are allowed
            .expected = u"foobar"_ustr,
        },
        {
            .detail = "test: last invalid",
            // When the first input character is invalid
            .input = u"foobar"_ustr + OUStringChar(CH_TXTATR_BREAKWORD)
                     + OUStringChar(CH_TXT_ATR_FIELDSEP) + OUStringChar(CH_TXT_ATR_INPUTFIELDSTART),
            // The remaining characters are allowed
            .expected = u"foobar"_ustr,
        },
    };

    for (i = 0; i < sizeof(tests) / sizeof(TestCase); i++)
    {
        rEditWin.PostExtTextInputEvent(VclEventId::ExtTextInput, tests[i].input);
        rEditWin.PostExtTextInputEvent(VclEventId::EndExtTextInput, u""_ustr);

        SwWrtShell* pWrtShell = pDocShell->GetWrtShell();
        SwTextNode* pTextNode = pWrtShell->GetCursor()->GetPointNode().GetTextNode();
        CPPUNIT_ASSERT_EQUAL_MESSAGE(tests[i].detail, tests[i].expected, pTextNode->GetText());

        // Remove all text to set up for next test
        dispatchCommand(mxComponent, u".uno:SelectAll"_ustr, {});
        dispatchCommand(mxComponent, u".uno:Delete"_ustr, {});
    }
#endif
}

CPPUNIT_TEST_FIXTURE(SwCoreDocTest, testImageHyperlinkStyle)
{
    // Given a document with an image with a hyperlink:
    createSwDoc();
    uno::Reference<lang::XMultiServiceFactory> xFactory(mxComponent, uno::UNO_QUERY);
    uno::Reference<text::XTextDocument> xDocument(mxComponent, uno::UNO_QUERY);
    uno::Reference<text::XText> xText = xDocument->getText();
    uno::Reference<text::XTextCursor> xCursor = xText->createTextCursor();
    uno::Reference<text::XTextContent> xImage(
        xFactory->createInstance(u"com.sun.star.text.TextGraphicObject"_ustr), uno::UNO_QUERY);
    xText->insertTextContent(xCursor, xImage, /*bAbsorb=*/false);
    uno::Reference<beans::XPropertySet> xImageProps(xImage, uno::UNO_QUERY);
    OUString aExpected = u"http://www.example.com"_ustr;
    xImageProps->setPropertyValue(u"HyperLinkURL"_ustr, uno::Any(aExpected));

    // When applying a frame style on it:
    xImageProps->setPropertyValue(u"FrameStyleName"_ustr, uno::Any(u"Frame"_ustr));

    // Then make sure that the hyperlink is not lost:
    auto aActual = getProperty<OUString>(xImageProps, u"HyperLinkURL"_ustr);
    // Without the accompanying fix in place, this test would have failed with:
    // - Expected: http://www.example.com
    // - Actual  :
    // i.e. the link was lost, even if the frame style dialog doesn't allow specifying a link on
    // frames.
    CPPUNIT_ASSERT_EQUAL(aExpected, aActual);
}

CPPUNIT_TEST_FIXTURE(SwCoreDocTest, testContentControlDelete)
{
    // Given a document with a content control:
    createSwDoc();
    uno::Reference<lang::XMultiServiceFactory> xMSF(mxComponent, uno::UNO_QUERY);
    uno::Reference<text::XTextDocument> xTextDocument(mxComponent, uno::UNO_QUERY);
    uno::Reference<text::XText> xText = xTextDocument->getText();
    uno::Reference<text::XTextCursor> xCursor = xText->createTextCursor();
    xText->insertString(xCursor, u"test"_ustr, /*bAbsorb=*/false);
    xCursor->gotoStart(/*bExpand=*/false);
    xCursor->gotoEnd(/*bExpand=*/true);
    uno::Reference<text::XTextContent> xContentControl(
        xMSF->createInstance(u"com.sun.star.text.ContentControl"_ustr), uno::UNO_QUERY);
    xText->insertTextContent(xCursor, xContentControl, /*bAbsorb=*/true);

    // When deleting the dummy character at the end of the content control:
    SwWrtShell* pWrtShell = getSwDocShell()->GetWrtShell();
    pWrtShell->SttEndDoc(/*bStt=*/false);
    pWrtShell->DelLeft();

    // Then make sure that we only enter the content control, to be consistent with the start dummy
    // character:
    SwTextNode* pTextNode = pWrtShell->GetCursor()->GetMark()->GetNode().GetTextNode();
    // Without the accompanying fix in place, this test would have failed with:
    // - Expected: ^Atest^A
    // - Actual  : ^Atest
    // i.e. the end dummy character got deleted, but not the first one, which is inconsistent.
    CPPUNIT_ASSERT_EQUAL(u"\x0001test\x0001"_ustr, pTextNode->GetText());
}

CPPUNIT_TEST_FIXTURE(SwCoreDocTest, testCopyBookmarks)
{
    // Given a document with a bookmark in a header that is linked later:
    createSwDoc("copy-bookmarks.docx");
    SwDoc* pDoc = getSwDoc();

    // When checking the # of non-copy bookmarks in the resulting doc model:
    sal_Int32 nActual = 0;
    for (auto it = pDoc->getIDocumentMarkAccess()->getBookmarksBegin();
         it != pDoc->getIDocumentMarkAccess()->getBookmarksEnd(); ++it)
    {
        if ((*it)->GetName().toString().indexOf("Copy") == -1)
        {
            ++nActual;
        }
    }

    // Then make sure we have a single non-copy bookmark, with no duplications:
    // Without the accompanying fix in place, this test would have failed with:
    // - Expected: 1
    // - Actual  : 2
    // i.e. the 2nd header had a duplicated bookmark without "Copy" in its name.
    CPPUNIT_ASSERT_EQUAL(static_cast<sal_Int32>(1), nActual);

    // Also, when checking the # of non-copy images in the resulting doc model:
    nActual = 0;
    for (auto pSpz : *pDoc->GetSpzFrameFormats())
    {
        if (pSpz->GetName().toString().indexOf("Copy") == -1)
        {
            ++nActual;
        }
    }

    // Then make sure we have a single non-copy image, with no duplications:
    // Without the accompanying fix in place, this test would have failed with:
    // - Expected: 1
    // - Actual  : 2
    // i.e. the 2nd header had a duplicated image without "Copy" in its name.
    CPPUNIT_ASSERT_EQUAL(static_cast<sal_Int32>(1), nActual);
}

CPPUNIT_TEST_FIXTURE(SwCoreDocTest, testLinkedStyleDelete)
{
    // Given a document with linked styles: myparastyle is linked to mycharstyle and vica versa:
    createSwDoc();
    uno::Reference<lang::XMultiServiceFactory> xFactory(mxComponent, uno::UNO_QUERY);
    uno::Reference<beans::XPropertySet> xParaStyle(
        xFactory->createInstance(u"com.sun.star.style.ParagraphStyle"_ustr), uno::UNO_QUERY);
    uno::Reference<beans::XPropertySet> xCharStyle(
        xFactory->createInstance(u"com.sun.star.style.CharacterStyle"_ustr), uno::UNO_QUERY);
    uno::Reference<container::XNameContainer> xParaStyles(getStyles(u"ParagraphStyles"_ustr),
                                                          uno::UNO_QUERY);
    xParaStyles->insertByName(u"myparastyle"_ustr, uno::Any(xParaStyle));
    uno::Reference<container::XNameContainer> xCharStyles(getStyles(u"CharacterStyles"_ustr),
                                                          uno::UNO_QUERY);
    xCharStyles->insertByName(u"mycharstyle"_ustr, uno::Any(xCharStyle));
    xParaStyle->setPropertyValue(u"LinkStyle"_ustr, uno::Any(u"mycharstyle"_ustr));
    xCharStyle->setPropertyValue(u"LinkStyle"_ustr, uno::Any(u"myparastyle"_ustr));

    // When deleting the paragraph style (and only that):
    xParaStyles->removeByName(u"myparastyle"_ustr);

    // Then make sure we don't crash on save:
    uno::Reference<frame::XStorable> xStorable(mxComponent, uno::UNO_QUERY);
    uno::Sequence<beans::PropertyValue> aArgs = {
        comphelper::makePropertyValue(u"FilterName"_ustr, u"writer8"_ustr),
    };
    xStorable->storeAsURL(maTempFile.GetURL(), aArgs);
}

namespace
{
/// The text of the name element in the default instance of an XForms model.
OUString getInstanceName(const uno::Reference<xforms::XModel>& xModel)
{
    uno::Reference<xml::dom::XNodeList> xNames
        = xModel->getDefaultInstance()->getElementsByTagName(u"name"_ustr);
    return xNames->item(0)->getFirstChild()->getNodeValue();
}

/// This selection listener calls getAnchor() on selection change, which creates UNO cursors and is
/// invoked in the middle of a bookmark deletion.
struct SelectionChangeListener : public cppu::WeakImplHelper<view::XSelectionChangeListener>
{
    uno::Reference<container::XNameAccess> m_xBookmarks;
    std::vector<uno::Reference<text::XTextRange>> m_aAnchors;

public:
    SelectionChangeListener(const uno::Reference<container::XNameAccess>& xBookmarks);
    // view::XSelectionChangeListener
    void SAL_CALL selectionChanged(const lang::EventObject& rEvent) override;

    // lang::XEventListener
    void SAL_CALL disposing(const lang::EventObject& rSource) override;
};
}

SelectionChangeListener::SelectionChangeListener(
    const uno::Reference<container::XNameAccess>& xBookmarks)
    : m_xBookmarks(xBookmarks)
{
}

void SelectionChangeListener::selectionChanged(const lang::EventObject& /*rEvent*/)
{
    uno::Sequence<OUString> aElementNames = m_xBookmarks->getElementNames();
    for (const auto& rName : aElementNames)
    {
        uno::Reference<text::XTextContent> xTextContent(m_xBookmarks->getByName(rName),
                                                        uno::UNO_QUERY);
        m_aAnchors.push_back(xTextContent->getAnchor());
    }
}

void SelectionChangeListener::disposing(const lang::EventObject& /*rSource*/) {}

CPPUNIT_TEST_FIXTURE(SwCoreDocTest, testBookmarkDeleteListeners)
{
    // Given a document with 2 bookmarks:
    createSwDoc();
    uno::Reference<text::XTextDocument> xTextDocument(mxComponent, uno::UNO_QUERY);
    uno::Reference<text::XText> xText = xTextDocument->getText();
    uno::Reference<text::XTextCursor> xCursor = xText->createTextCursor();
    {
        xText->insertString(xCursor, u"test"_ustr, /*bAbsorb=*/false);
        xCursor->gotoStart(/*bExpand=*/false);
        xCursor->gotoEnd(/*bExpand=*/true);
        uno::Reference<lang::XMultiServiceFactory> xFactory(mxComponent, uno::UNO_QUERY);
        uno::Reference<text::XTextContent> xBookmark(
            xFactory->createInstance(u"com.sun.star.text.Bookmark"_ustr), uno::UNO_QUERY);
        uno::Reference<container::XNamed> xBookmarkNamed(xBookmark, uno::UNO_QUERY);
        xBookmarkNamed->setName(u"mybookmark"_ustr);
        xText->insertTextContent(xCursor, xBookmark, /*bAbsorb=*/true);
    }
    {
        xCursor->gotoEnd(/*bExpand=*/false);
        xText->insertString(xCursor, u"test2"_ustr, /*bAbsorb=*/false);
        xCursor->goLeft(4, /*bExpand=*/true);
        uno::Reference<lang::XMultiServiceFactory> xFactory(mxComponent, uno::UNO_QUERY);
        uno::Reference<text::XTextContent> xBookmark(
            xFactory->createInstance(u"com.sun.star.text.Bookmark"_ustr), uno::UNO_QUERY);
        uno::Reference<container::XNamed> xBookmarkNamed(xBookmark, uno::UNO_QUERY);
        xBookmarkNamed->setName(u"mybookmark2"_ustr);
        xText->insertTextContent(xCursor, xBookmark, /*bAbsorb=*/true);
    }
    uno::Reference<text::XBookmarksSupplier> xBookmarksSupplier(mxComponent, uno::UNO_QUERY);
    uno::Reference<container::XNameAccess> xBookmarks = xBookmarksSupplier->getBookmarks();

    // When registering a selection listener that creates uno marks:
    uno::Reference<frame::XModel> xModel(mxComponent, uno::UNO_QUERY);
    uno::Reference<view::XSelectionSupplier> xController(xModel->getCurrentController(),
                                                         uno::UNO_QUERY);
    xController->addSelectionChangeListener(new SelectionChangeListener(xBookmarks));

    // Then make sure that deleting a bookmark doesn't crash:
    uno::Reference<lang::XComponent> xBookmark(xBookmarks->getByName(u"mybookmark2"_ustr),
                                               uno::UNO_QUERY);
    // Without the accompanying fix in place, this test would have crashed, an invalidated iterator
    // was used with erase().
    xBookmark->dispose();
}

CPPUNIT_TEST_FIXTURE(SwCoreDocTest, testBookmarkDeleteRedline)
{
    // Given a document with redlines, a mark (annotation mark) inside a redline:
    createSwDoc("bookmark-delete-redline.doc");
    SwDoc* pDoc = getSwDoc();

    // When hiding deletions / showing only inserts, make sure we don't crash:
    // Without the accompanying fix in place, this test would have crashed, equal_range() was used
    // on an unsorted container.
    pDoc->getIDocumentRedlineAccess().SetRedlineFlags(RedlineFlags::ShowInsert);
}

CPPUNIT_TEST_FIXTURE(SwCoreDocTest, testHeaderFooterDelete)
{
    // Given a document with bookmarks in header/footers:
    // When importing that document:
    // Then make sure that we don't crash:
    // Without the accompanying fix in place, this test would have crashed, an invalidated iterator
    // was used in sw::mark::MarkManager::deleteMarks().
    createSwDoc("header-footer-delete.docx");
}

CPPUNIT_TEST_FIXTURE(SwCoreDocTest, testSplitFlyChain)
{
    // Given a document with 2 fly frames, first is allowed to split, second is not:
    createSwDoc();
    SwWrtShell* pWrtShell = getSwDocShell()->GetWrtShell();
    SwFlyFrameAttrMgr aMgr(true, pWrtShell, Frmmgr_Type::TEXT, nullptr);
    RndStdIds eAnchor = RndStdIds::FLY_AT_PARA;
    aMgr.InsertFlyFrame(eAnchor, aMgr.GetPos(), aMgr.GetSize());
    SwDoc* pDoc = getSwDoc();
    auto& rFlys = *pDoc->GetSpzFrameFormats();
    {
        pWrtShell->StartAllAction();
        auto pFly = rFlys[0];
        SwAttrSet aSet(pFly->GetAttrSet());
        aSet.Put(SwFormatFlySplit(true));
        pDoc->SetAttr(aSet, *pFly);
        pWrtShell->EndAllAction();
    }
    pWrtShell->UnSelectFrame();
    pWrtShell->SttEndDoc(/*bStart=*/false);
    aMgr.InsertFlyFrame(eAnchor, aMgr.GetPos(), aMgr.GetSize());
    auto pFly = rFlys[0];
    auto pFly2 = rFlys[1];

    // When checking if chaining is allowed:
    SwChainRet eActual = pDoc->Chainable(*pFly, *pFly2);
    // Then make sure the source is rejected if it is a split fly:
    // Without the accompanying fix in place, this test would have failed with:
    // - Expected: 5 (SwChainRet::SOURCE_CHAINED)
    // - Actual  : 0 (SwChainRet::OK)
    // i.e. the UI allowed chaining for floating tables, which doesn't make sense.
    CPPUNIT_ASSERT_EQUAL(SwChainRet::SOURCE_CHAINED, eActual);

    // Also test the other way around, that should not be OK, either.
    eActual = pDoc->Chainable(*pFly2, *pFly);
    CPPUNIT_ASSERT_EQUAL(SwChainRet::IS_IN_CHAIN, eActual);
}

CPPUNIT_TEST_FIXTURE(SwCoreDocTest, testSplitExpandGlossary)
{
    // Given a document with a split fly (2 pages) and a 'dt' at the end:
    createSwDoc("floating-table-dummy-text.docx");
    SwWrtShell* pWrtShell = getSwDocShell()->GetWrtShell();
    pWrtShell->SttEndDoc(/*bStt=*/false);

    // When expanding 'dt' to an actual dummy text:
    dispatchCommand(mxComponent, u".uno:ExpandGlossary"_ustr, {});

    // Then make sure the 2 fly frames stay on the 2 pages:
    SwDoc* pDoc = getSwDoc();
    SwRootFrame* pLayout = pDoc->getIDocumentLayoutAccess().GetCurrentLayout();
    auto pPage1 = dynamic_cast<SwPageFrame*>(pLayout->Lower());
    CPPUNIT_ASSERT(pPage1);
    CPPUNIT_ASSERT(pPage1->GetSortedObjs());
    const SwSortedObjs& rPage1Objs = *pPage1->GetSortedObjs();
    // Without the accompanying fix in place, this test would have failed with:
    // - Expected: 1
    // - Actual  : 2
    // i.e. both parts of the split fly chain were on page 1.
    CPPUNIT_ASSERT_EQUAL(static_cast<size_t>(1), rPage1Objs.size());
    auto pPage2 = dynamic_cast<SwPageFrame*>(pPage1->GetNext());
    CPPUNIT_ASSERT(pPage2);
    CPPUNIT_ASSERT(pPage2->GetSortedObjs());
    const SwSortedObjs& rPage2Objs = *pPage2->GetSortedObjs();
    CPPUNIT_ASSERT_EQUAL(static_cast<size_t>(1), rPage2Objs.size());
}

CPPUNIT_TEST_FIXTURE(SwCoreDocTest, testSplitFlyInsertUndo)
{
    // Given a document with an inline table, which is then turned into a floating one:
    createSwDoc();
    SwDoc* pDoc = getSwDocShell()->GetDoc();
    sw::FrameFormats<sw::SpzFrameFormat*>& rFlyFormats = *pDoc->GetSpzFrameFormats();
    CPPUNIT_ASSERT(rFlyFormats.empty());
    // Insert a table:
    SwWrtShell* pWrtShell = getSwDocShell()->GetWrtShell();
    SwInsertTableOptions aTableOptions(SwInsertTableFlags::DefaultBorder, 0);
    pWrtShell->InsertTable(aTableOptions, /*nRows=*/2, /*nCols=*/1);
    pWrtShell->MoveTable(GotoPrevTable, fnTableStart);
    pWrtShell->GoPrevCell();
    pWrtShell->Insert(u"A1"_ustr);
    pWrtShell->GoNextCell();
    pWrtShell->Insert(u"A2"_ustr);
    // Select cell:
    pWrtShell->SelAll();
    // Select table:
    pWrtShell->SelAll();
    // Wrap the table in a text frame:
    SwFlyFrameAttrMgr aMgr(true, pWrtShell, Frmmgr_Type::TEXT, nullptr);
    pWrtShell->StartAllAction();
    aMgr.InsertFlyFrame(RndStdIds::FLY_AT_PARA, aMgr.GetPos(), aMgr.GetSize());
    pWrtShell->EndAllAction();
    CPPUNIT_ASSERT(!rFlyFormats.empty());

    // When undoing the conversion to floating table:
    pDoc->GetUndoManager().Undo();

    // Then make sure we don't have a frame anymore:
    // Without the accompanying fix in place, this test would have failed, there was no undo action
    // to execute.
    CPPUNIT_ASSERT(rFlyFormats.empty());

    // And when redoing the conversion:
    pDoc->GetUndoManager().Redo();

    // Then make sure we again have a frame:
    CPPUNIT_ASSERT(!rFlyFormats.empty());
}

CPPUNIT_TEST_FIXTURE(SwCoreDocTest, testEmptyTableNameUpdatesChart)
{
    createSwDoc("tdf171549.fodt");

    SwFrameFormat* pFrameFormat = getSwDoc()->FindTableFormatByName(UIName("Table1"));
    getSwDocShell()->GetEditShell()->SetTableName(*pFrameFormat, UIName(""));

    saveAndReload(TestFilter::ODT);

    xmlDocUniquePtr pXmlDoc = parseExport(u"content.xml"_ustr);
    assertXPath(pXmlDoc, "//draw:object", "notify-on-update-of-ranges", u"Table3");
}

CPPUNIT_TEST_FIXTURE(SwCoreDocTest, testTableNameCollisionUpdatesChart)
{
    createSwDoc("tdf171549.fodt");

    SwFrameFormat* pFrameFormat = getSwDoc()->FindTableFormatByName(UIName("Table1"));
    getSwDocShell()->GetEditShell()->SetTableName(*pFrameFormat, UIName("Table2"));

    saveAndReload(TestFilter::ODT);

    xmlDocUniquePtr pXmlDoc = parseExport(u"content.xml"_ustr);
    assertXPath(pXmlDoc, "//draw:object", "notify-on-update-of-ranges", u"Table3");
}

CPPUNIT_TEST_FIXTURE(SwCoreDocTest, testTableNameWithSpaceUpdatesChart)
{
    createSwDoc("tdf171549.fodt");

    SwFrameFormat* pFrameFormat = getSwDoc()->FindTableFormatByName(UIName("Table1"));
    getSwDocShell()->GetEditShell()->SetTableName(*pFrameFormat, UIName("Renamed Table"));

    saveAndReload(TestFilter::ODT);

    xmlDocUniquePtr pXmlDoc = parseExport(u"content.xml"_ustr);
    assertXPath(pXmlDoc, "//draw:object", "notify-on-update-of-ranges", u"Renamed Table");
}

CPPUNIT_TEST_FIXTURE(SwCoreDocTest, testTableNameUpdatePropagatedToFormulas)
{
    createSwDoc("tdf83196.fodt");

    SwFrameFormat* pFrameFormat = getSwDoc()->FindTableFormatByName(UIName("Table1"));
    getSwDocShell()->GetEditShell()->SetTableName(*pFrameFormat, UIName("NewTableName"));

    saveAndReload(TestFilter::ODT);

    xmlDocUniquePtr pXmlDoc = parseExport(u"content.xml"_ustr);
    assertXPath(pXmlDoc, "//table:table[@table:name='Table2']//table:table-cell", "formula",
                u"ooow:<NewTableName.A1>");
}

// tdf#171784
CPPUNIT_TEST_FIXTURE(SwCoreDocTest, testTableNameUndo)
{
    createSwDoc("tdf83196.fodt");

    // Table2.A1 contains a reference to Table1.A1.
    // We assert that the formula updates correctly when the target table is renamed.
    auto getFormula = [&]
    {
        uno::Reference<text::XTextTablesSupplier> xSupplier(mxComponent, uno::UNO_QUERY);
        uno::Reference<text::XTextTable> xTable(xSupplier->getTextTables()->getByName("Table2"),
                                                uno::UNO_QUERY);
        return xTable->getCellByName("A1")->getFormula();
    };

    SwWrtShell* pWrtShell = getSwDocShell()->GetWrtShell();
    SwFrameFormat* pFrameFormat = getSwDoc()->FindTableFormatByName(UIName("Table1"));

    pWrtShell->SetTableName(*pFrameFormat, UIName("Table1"));
    bool bCreatedUndoAction = pWrtShell->GetLastUndoInfo(nullptr, nullptr);
    CPPUNIT_ASSERT_MESSAGE("Renaming Table1 to Table1 should have no effect", !bCreatedUndoAction);

    pWrtShell->SetTableName(*pFrameFormat, UIName("Table100"));
    CPPUNIT_ASSERT_MESSAGE("Table1 name should be updated to Table100",
                           pFrameFormat->HasName(u"Table100"));
    CPPUNIT_ASSERT_EQUAL(OUString("<Table100.A1>"), getFormula());

    pWrtShell->Undo();
    CPPUNIT_ASSERT_MESSAGE("Table100 name should revert to Table1 after Undo",
                           pFrameFormat->HasName(u"Table1"));
    CPPUNIT_ASSERT_EQUAL(OUString("<Table1.A1>"), getFormula());

    pWrtShell->Redo();
    CPPUNIT_ASSERT_MESSAGE("Table1 name should change to Table100 after Redo",
                           pFrameFormat->HasName(u"Table100"));
    CPPUNIT_ASSERT_EQUAL(OUString("<Table100.A1>"), getFormula());
}

CPPUNIT_TEST_FIXTURE(SwCoreDocTest, testVirtPageNumReset)
{
    createSwDoc("tdf160843.odt");
    auto pWrtShell = getSwDocShell()->GetWrtShell();
    sal_uInt16 nPhys = 0;
    sal_uInt16 nVirt = 0;

    pWrtShell->GotoPage(1, false);
    pWrtShell->GetPageNum(nPhys, nVirt, true, false);
    CPPUNIT_ASSERT_EQUAL(static_cast<sal_uInt16>(1), nPhys);
    CPPUNIT_ASSERT_EQUAL(static_cast<sal_uInt16>(1), nVirt);

    pWrtShell->GotoPage(3, false);
    pWrtShell->GetPageNum(nPhys, nVirt, true, false);
    CPPUNIT_ASSERT_EQUAL(static_cast<sal_uInt16>(3), nPhys);
    CPPUNIT_ASSERT_EQUAL(static_cast<sal_uInt16>(1), nVirt);

    pWrtShell->GotoPage(5, false);
    pWrtShell->GetPageNum(nPhys, nVirt, true, false);
    CPPUNIT_ASSERT_EQUAL(static_cast<sal_uInt16>(5), nPhys);
    CPPUNIT_ASSERT_EQUAL(static_cast<sal_uInt16>(1), nVirt);
}

CPPUNIT_TEST_FIXTURE(SwCoreDocTest, testDefaultPageDescUsed)
{
    createSwDoc();
    auto pDoc = getSwDocShell()->GetDoc();
    CPPUNIT_ASSERT_EQUAL(static_cast<size_t>(1), pDoc->GetPageDescCnt());
    const SwPageDesc& rPageDesc = pDoc->GetPageDesc(0);
    CPPUNIT_ASSERT(rPageDesc.IsUsed());
}

CPPUNIT_TEST_FIXTURE(SwCoreDocTest, testTextBoxWordWrap)
{
    // Given a document with a shape in the header that extends horizontally when there is enough
    // content:
    createSwDoc("text-box-word-wrap.docx");

    // When checking the layout size of the shape:
    xmlDocUniquePtr pXmlDoc = parseLayoutDump();
    auto nFlyHeight = getXPath(pXmlDoc, "//anchored/fly/infos/bounds", "height").toInt32();

    // Then make sure it has a small height, hosting just one line:
    // Without the accompanying fix in place, this test would have failed with:
    // - Expected: 773
    // - Actual  : 5183
    // i.e. the shape had new lines for each character instead of 1 line.
    CPPUNIT_ASSERT_LESS(static_cast<sal_Int32>(1000), nFlyHeight);
}

CPPUNIT_TEST_FIXTURE(SwCoreDocTest, testAtCharImageCopy)
{
    // Given a document with 2 pages, one draw object on both pages:
    createSwDoc("at-char-image-copy.odt");
    SwWrtShell* pWrtShell1 = getSwDocShell()->GetWrtShell();
    pWrtShell1->SelAll();
    rtl::Reference<SwTransferable> xTransfer = new SwTransferable(*pWrtShell1);
    xTransfer->Copy();
    // Don't use createSwDoc(), UnoApiTest::loadFromURL() would dispose the first document.
    mxComponent2 = loadFromDesktop(u"private:factory/swriter"_ustr);

    // When copying the body text from that document to a new one:
    auto pXTextDocument2 = dynamic_cast<SwXTextDocument*>(mxComponent2.get());
    SwDocShell* pDocShell2 = pXTextDocument2->GetDocShell();
    SwWrtShell* pWrtShell2 = pDocShell2->GetWrtShell();
    TransferableDataHelper aHelper(xTransfer);
    SwTransferable::Paste(*pWrtShell2, aHelper);

    // Then make sure the new document also has the 2 images on the 2 pages:
    SwDoc* pDoc2 = pDocShell2->GetDoc();
    SwRootFrame* pLayout2 = pDoc2->getIDocumentLayoutAccess().GetCurrentLayout();
    auto pPage1 = pLayout2->GetLower()->DynCastPageFrame();
    CPPUNIT_ASSERT(pPage1);
    CPPUNIT_ASSERT(pPage1->GetSortedObjs());
    const SwSortedObjs& rPage1Objs = *pPage1->GetSortedObjs();
    // Without the accompanying fix in place, this test would have failed with:
    // - Expected: 1
    // - Actual  : 2
    // i.e. both images went to page 1.
    CPPUNIT_ASSERT_EQUAL(static_cast<size_t>(1), rPage1Objs.size());
    auto pPage2 = pPage1->GetNext()->DynCastPageFrame();
    CPPUNIT_ASSERT(pPage2);
    CPPUNIT_ASSERT(pPage2->GetSortedObjs());
    const SwSortedObjs& rPage2Objs = *pPage2->GetSortedObjs();
    CPPUNIT_ASSERT_EQUAL(static_cast<size_t>(1), rPage2Objs.size());
}

CPPUNIT_TEST_FIXTURE(SwCoreDocTest, testEditListAutofmt)
{
    // Given a document with a number portion in para 2, para marker is formatted to be red:
    createSwDoc("edit-list-autofmt.docx");
    SwWrtShell* pWrtShell = getSwDocShell()->GetWrtShell();
    pWrtShell->Down(/*bSelect=*/false);
    pWrtShell->EndPara();

    // When changing that red to be black:
    uno::Sequence<beans::PropertyValue> aArgs = {
        comphelper::makePropertyValue("Color.Color", static_cast<sal_Int32>(COL_BLACK)),
    };
    dispatchCommand(mxComponent, ".uno:Color", aArgs);

    // Then make sure the layout turns into red:
    xmlDocUniquePtr pXmlDoc = parseLayoutDump();
    // Without the accompanying fix in place, this test would have failed with:
    // - Expected: 00000000
    // - Actual  : 00ff0000
    // i.e. clicking on the toolbar button didn't result in a layout update because the doc model
    // became inconsistent.
    assertXPath(pXmlDoc, "/root/page/body/txt[2]/SwParaPortion/SwLineLayout/SwFieldPortion/SwFont",
                "color", u"00000000");
}

CPPUNIT_TEST_FIXTURE(SwCoreDocTest, testInsThenDelRejectUndo)
{
    // Given a document with an outer insert redline and an inner delete redline:
    createSwDoc("ins-then-del.docx");

    // When rejecting the insert, undo, then re-rejecting:
    SwWrtShell* pWrtShell = getSwDocShell()->GetWrtShell();
    pWrtShell->RejectRedline(0);
    SwDoc* pDoc = getSwDocShell()->GetDoc();
    IDocumentRedlineAccess& rIDRA = pDoc->getIDocumentRedlineAccess();
    SwRedlineTable& rRedlines = rIDRA.GetRedlineTable();
    CPPUNIT_ASSERT_EQUAL(static_cast<size_t>(0), rRedlines.size());
    pWrtShell->Undo();
    pWrtShell->SttEndDoc(/*bStt=*/true);
    pWrtShell->RejectRedline(0);

    // Then make sure that the reject of insert also gets rid of the delete on top of it:
    // Without the accompanying fix in place, this test would have failed with:
    // - Expected: 0
    // - Actual  : 2
    // i.e. initially the doc had no redlines after insert, but undo + doing it again resulted in
    // redlines, which is inconsistent.
    CPPUNIT_ASSERT_EQUAL(static_cast<size_t>(0), rRedlines.size());

    // And given a reset state, matching the one after import:
    pWrtShell->Undo();
    {
        CPPUNIT_ASSERT_EQUAL(static_cast<size_t>(3), rRedlines.size());
        CPPUNIT_ASSERT_EQUAL(RedlineType::Insert, rRedlines[0]->GetType());
        const SwRedlineData& rRedlineData1 = rRedlines[1]->GetRedlineData(0);
        CPPUNIT_ASSERT_EQUAL(RedlineType::Delete, rRedlineData1.GetType());
        CPPUNIT_ASSERT(rRedlineData1.Next());
        const SwRedlineData& rInnerRedlineData = *rRedlineData1.Next();
        CPPUNIT_ASSERT_EQUAL(RedlineType::Insert, rInnerRedlineData.GetType());
        CPPUNIT_ASSERT_EQUAL(RedlineType::Insert, rRedlines[2]->GetType());
    }

    // When rejecting the insert-then-delete + undo:
    SwCursor* pCursor = pWrtShell->GetCursor();
    pCursor->DeleteMark();
    pWrtShell->SttEndDoc(/*bStt=*/true);
    pWrtShell->Right(SwCursorSkipMode::Chars, /*bSelect=*/false, 4, /*bBasicCall=*/false);
    SwRedlineTable::size_type nRedline{};
    rRedlines.FindAtPosition(*pCursor->Start(), nRedline);
    // A redline is found.
    CPPUNIT_ASSERT_LESS(rRedlines.size(), nRedline);
    pWrtShell->RejectRedline(nRedline);
    pWrtShell->Undo();

    // Then make sure that the restored redline has 2 redlines data: delete and insert:
    CPPUNIT_ASSERT_EQUAL(static_cast<size_t>(3), rRedlines.size());
    CPPUNIT_ASSERT_EQUAL(RedlineType::Insert, rRedlines[0]->GetType());
    const SwRedlineData& rRedlineData1 = rRedlines[1]->GetRedlineData(0);
    CPPUNIT_ASSERT_EQUAL(RedlineType::Delete, rRedlineData1.GetType());
    // The insert "under" the delete was lost.
    CPPUNIT_ASSERT(rRedlineData1.Next());
    const SwRedlineData& rInnerRedlineData = *rRedlineData1.Next();
    CPPUNIT_ASSERT_EQUAL(RedlineType::Insert, rInnerRedlineData.GetType());
    CPPUNIT_ASSERT_EQUAL(RedlineType::Insert, rRedlines[2]->GetType());

    // And when rejecting the "ins" part of ins-then-del:
    pWrtShell->RejectRedline(0);

    // Then make sure "reject" (and no accept) was created on the undo stack:
    sw::UndoManager& rUndoManager = pDoc->GetUndoManager();
    int nAccepts = 0;
    auto pListUndoAction = dynamic_cast<SfxListUndoAction*>(rUndoManager.GetUndoAction());
    if (pListUndoAction)
    {
        for (const auto& rMarkedAction : pListUndoAction->maUndoActions)
        {
            auto pUndo = dynamic_cast<SwUndoRedline*>(rMarkedAction.pAction.get());
            if (!pUndo)
            {
                continue;
            }

            if (pUndo->GetUserId() == SwUndoId::ACCEPT_REDLINE)
            {
                ++nAccepts;
            }
        }
    }
    // Without the accompanying fix in place, this test would have failed with:
    // - Expected: 0
    // - Actual  : 1
    // i.e. an "accept" undo action was created by RejectRedline().
    CPPUNIT_ASSERT_EQUAL(0, nAccepts);
}

CPPUNIT_TEST_FIXTURE(SwCoreDocTest, testInsThenFormat)
{
    // Given a document with <ins>A<format>B</format>C</ins> style redlines:
    // When importing that document:
    createSwDoc("ins-then-format.docx");

    // Then make sure that both the insert and the format on top of it is in the model:
    SwDocShell* pDocShell = getSwDocShell();
    SwDoc* pDoc = pDocShell->GetDoc();
    IDocumentRedlineAccess& rIDRA = pDoc->getIDocumentRedlineAccess();
    SwRedlineTable& rRedlines = rIDRA.GetRedlineTable();
    // Without the accompanying fix in place, this test would have failed with:
    // - Expected: 3
    // - Actual  : 1
    // i.e. a single insert redline was created, format redline was lost on import.
    CPPUNIT_ASSERT_EQUAL(static_cast<size_t>(3), rRedlines.size());
    CPPUNIT_ASSERT_EQUAL(RedlineType::Insert, rRedlines[0]->GetType());
    const SwRedlineData& rRedlineData1 = rRedlines[1]->GetRedlineData(0);
    CPPUNIT_ASSERT_EQUAL(RedlineType::Format, rRedlineData1.GetType());
    CPPUNIT_ASSERT(rRedlineData1.Next());
    const SwRedlineData& rInnerRedlineData = *rRedlineData1.Next();
    CPPUNIT_ASSERT_EQUAL(RedlineType::Insert, rInnerRedlineData.GetType());
    CPPUNIT_ASSERT_EQUAL(RedlineType::Insert, rRedlines[2]->GetType());

    // And when accepting the insert:
    SwWrtShell* pWrtShell = pDocShell->GetWrtShell();
    pWrtShell->AcceptRedline(0);

    // Then make sure only the format on top of insert remains:
    CPPUNIT_ASSERT_EQUAL(static_cast<size_t>(1), rRedlines.size());
    CPPUNIT_ASSERT_EQUAL(RedlineType::Format, rRedlines[0]->GetType());
    const SwRedlineData& rRedlineData = rRedlines[0]->GetRedlineData(0);
    // Without the accompanying fix in place, this test would have failed, the insert under format
    // was not accepted.
    CPPUNIT_ASSERT(!rRedlineData.Next());

    // And when rejecting the insert:
    pWrtShell->Undo();
    SwTextNode* pTextNode = pWrtShell->GetCursor()->GetPointNode().GetTextNode();
    CPPUNIT_ASSERT_EQUAL(u"AAABBBCCC"_ustr, pTextNode->GetText());
    pWrtShell->RejectRedline(0);

    // Then make sure no redlines and no content remain:
    // Without the accompanying fix in place, this test would have failed with:
    // - Expected: 0
    // - Actual  : 1
    // i.e. a format-on-insert redline remained.
    CPPUNIT_ASSERT_EQUAL(static_cast<size_t>(0), rRedlines.size());
    // Also make sure the text of the format-on-insert redline is removed.
    CPPUNIT_ASSERT(pTextNode->GetText().isEmpty());

    // And when accepting the format-on-insert:
    pWrtShell->Undo();
    CPPUNIT_ASSERT_EQUAL(u"AAABBBCCC"_ustr, pTextNode->GetText());
    SwPaM* pCursor = pWrtShell->GetCursor();
    pCursor->DeleteMark();
    pWrtShell->SttEndDoc(/*bStt=*/true);
    // Move inside "BBB".
    pWrtShell->Right(SwCursorSkipMode::Chars, /*bSelect=*/false, 4, /*bBasicCall=*/false);
    SwRedlineTable::size_type nRedline{};
    rRedlines.FindAtPosition(*pCursor->Start(), nRedline);
    pWrtShell->AcceptRedline(nRedline);

    // Then make sure the format is kept and the insert is accepted:
    pWrtShell->SttEndDoc(/*bStt=*/true);
    // Move inside "BBB".
    pWrtShell->Right(SwCursorSkipMode::Chars, /*bSelect=*/false, 4, /*bBasicCall=*/false);
    // Search from start in the table again, for a redline that covers the cursor position.
    nRedline = 0;
    const SwRangeRedline* pRedline = rRedlines.FindAtPosition(*pCursor->Start(), nRedline);
    // Without the accompanying fix in place, this test would have failed, there was no redline for
    // "BBB".
    CPPUNIT_ASSERT(pRedline);
    CPPUNIT_ASSERT_EQUAL(RedlineType::Format, pRedline->GetType());
    CPPUNIT_ASSERT(!pRedline->GetRedlineData().Next());

    // Without the accompanying fix in place, this test would have failed with:
    // - Expected: 1
    // - Actual  : 3
    // i.e. the insert redlines before/after BBB were not accepted.
    CPPUNIT_ASSERT_EQUAL(static_cast<size_t>(1), rRedlines.size());

    // And when rejecting the format-on-insert:
    pWrtShell->Undo();
    CPPUNIT_ASSERT_EQUAL(u"AAABBBCCC"_ustr, pTextNode->GetText());
    // Undo() creates a new cursor.
    pCursor = pWrtShell->GetCursor();
    pCursor->DeleteMark();
    pWrtShell->SttEndDoc(/*bStt=*/true);
    // Move inside "BBB".
    pWrtShell->Right(SwCursorSkipMode::Chars, /*bSelect=*/false, 4, /*bBasicCall=*/false);
    nRedline = 0;
    rRedlines.FindAtPosition(*pCursor->Start(), nRedline);
    // A redline is found.
    CPPUNIT_ASSERT_LESS(rRedlines.size(), nRedline);
    pWrtShell->RejectRedline(nRedline);

    // Then make sure the format-on-insert is rejected, i.e. neither the format-on-insert BBB, nor
    // the surrounding AAA and CCC inserts are in the text anymore:
    // Without the accompanying fix in place, this test would have failed, the text was AAABBBCCC,
    // just the format of BBB was dropped.
    CPPUNIT_ASSERT(pTextNode->GetText().isEmpty());

    // And given a state where you're just after the undo for the accept of insert-then-format's
    // format:
    pWrtShell->Undo();
    // Undo() creates a new cursor.
    pCursor = pWrtShell->GetCursor();
    pCursor->DeleteMark();
    pWrtShell->SttEndDoc(/*bStt=*/true);
    // Move inside "BBB".
    pWrtShell->Right(SwCursorSkipMode::Chars, /*bSelect=*/false, 4, /*bBasicCall=*/false);
    nRedline = 0;
    rRedlines.FindAtPosition(*pCursor->Start(), nRedline);
    // A redline is found.
    CPPUNIT_ASSERT_LESS(rRedlines.size(), nRedline);
    pWrtShell->AcceptRedline(nRedline);
    pWrtShell->Undo();

    // When redoing that accept:
    pWrtShell->Redo();

    // Then make sure we have a single format redline as a result:
    pCursor = pWrtShell->GetCursor();
    pCursor->DeleteMark();
    pWrtShell->SttEndDoc(/*bStt=*/true);
    // Move inside "BBB".
    pWrtShell->Right(SwCursorSkipMode::Chars, /*bSelect=*/false, 4, /*bBasicCall=*/false);
    nRedline = 0;
    pRedline = rRedlines.FindAtPosition(*pCursor->Start(), nRedline);
    // Without the accompanying fix in place, this test would have failed with:
    // - Expected: 1
    // - Actual  : 0
    // i.e. everything was accepted, even the format redline was gone from the document, instead of
    // just accepting the underlying insert.
    CPPUNIT_ASSERT_EQUAL(static_cast<size_t>(1), rRedlines.size());
    CPPUNIT_ASSERT(pRedline);
    CPPUNIT_ASSERT_EQUAL(RedlineType::Format, pRedline->GetType());
    CPPUNIT_ASSERT(!pRedline->GetRedlineData().Next());
}

CPPUNIT_TEST_FIXTURE(SwCoreDocTest, testDelThenFormat)
{
    // Given a document with <del>A<format>B</format>C</del> style redlines:
    // When importing that document:
    createSwDoc("del-then-format.docx");

    // When accepting the delete:
    SwDocShell* pDocShell = getSwDocShell();
    SwWrtShell* pWrtShell = pDocShell->GetWrtShell();
    pWrtShell->AcceptRedline(0);

    // Then make sure no redlines and no content remain:
    SwDoc* pDoc = pDocShell->GetDoc();
    IDocumentRedlineAccess& rIDRA = pDoc->getIDocumentRedlineAccess();
    SwRedlineTable& rRedlines = rIDRA.GetRedlineTable();
    // Without the accompanying fix in place, this test would have failed with:
    // - Expected: 0
    // - Actual  : 1
    // i.e. the delete-then-format redline remained in the document.
    CPPUNIT_ASSERT_EQUAL(static_cast<size_t>(0), rRedlines.size());
    SwTextNode* pTextNode = pWrtShell->GetCursor()->GetPointNode().GetTextNode();
    // Also make sure the text of the format-on-delete redline is removed.
    CPPUNIT_ASSERT(pTextNode->GetText().isEmpty());

    // And when rejecting the delete:
    pWrtShell->Undo();
    CPPUNIT_ASSERT_EQUAL(u"AAABBBCCC"_ustr, pTextNode->GetText());
    pWrtShell->RejectRedline(0);

    // Then make sure the delete goes away, but the text node string and the format redline stays:
    // Without the accompanying fix in place, this test would have failed with:
    // - Expected: 1
    // - Actual  : 0
    // i.e. the format redline on top of the delete was lost.
    CPPUNIT_ASSERT_EQUAL(static_cast<size_t>(1), rRedlines.size());
    CPPUNIT_ASSERT_EQUAL(RedlineType::Format, rRedlines[0]->GetType());
    const SwRedlineData& rRedlineData = rRedlines[0]->GetRedlineData();
    CPPUNIT_ASSERT(!rRedlineData.Next());
    // This was AAACCC.
    CPPUNIT_ASSERT_EQUAL(u"AAABBBCCC"_ustr, pTextNode->GetText());

    // And when accepting the delete with the cursor inside BBB:
    pWrtShell->Undo();
    CPPUNIT_ASSERT_EQUAL(u"AAABBBCCC"_ustr, pTextNode->GetText());
    pWrtShell->KillPams();
    SwPaM* pCursor = pWrtShell->GetCursor();
    pCursor->DeleteMark();
    pWrtShell->SttEndDoc(/*bStt=*/true);
    // Move inside "BBB".
    pWrtShell->Right(SwCursorSkipMode::Chars, /*bSelect=*/false, 4, /*bBasicCall=*/false);
    SwRedlineTable::size_type nRedline{};
    rRedlines.FindAtPosition(*pCursor->Start(), nRedline);
    CPPUNIT_ASSERT_LESS(rRedlines.size(), nRedline);
    pWrtShell->AcceptRedline(nRedline);

    // Then make sure the format-on-delete is accepted, i.e. neither the format-on-delete BBB, nor
    // the surrounding AAA and CCC deletes are in the text anymore:
    // Without the accompanying fix in place, this test would have failed, the text was AAABBBCCC,
    // just the format of BBB was dropped.
    CPPUNIT_ASSERT(pTextNode->GetText().isEmpty());

    // And when rejecting the delete with the cursor inside BBB:
    pWrtShell->Undo();
    CPPUNIT_ASSERT_EQUAL(u"AAABBBCCC"_ustr, pTextNode->GetText());
    // Undo() creates a new cursor.
    pCursor = pWrtShell->GetCursor();
    pCursor->DeleteMark();
    pWrtShell->SttEndDoc(/*bStt=*/true);
    // Move inside "BBB".
    pWrtShell->Right(SwCursorSkipMode::Chars, /*bSelect=*/false, 4, /*bBasicCall=*/false);
    nRedline = 0;
    const SwRangeRedline* pRedline = rRedlines.FindAtPosition(*pCursor->Start(), nRedline);
    // A redline is found.
    CPPUNIT_ASSERT_LESS(rRedlines.size(), nRedline);
    pWrtShell->RejectRedline(nRedline);

    // Then make sure the format-on-delete is rejected, i.e. the delete part is gone but the format
    // part is kept:
    nRedline = 0;
    pRedline = rRedlines.FindAtPosition(*pCursor->Start(), nRedline);
    // Without the accompanying fix in place, this test would have failed, the redline over BBB was
    // gone completely.
    CPPUNIT_ASSERT(pRedline);
    CPPUNIT_ASSERT_EQUAL(RedlineType::Format, pRedline->GetType());
    CPPUNIT_ASSERT(!pRedline->GetRedlineData().Next());
    // Without the accompanying fix in place, this test would have failed with:
    // - Expected: 1
    // - Actual  : 3
    // i.e. the surrounding delete redlines were not combined on reject.
    CPPUNIT_ASSERT_EQUAL(static_cast<size_t>(1), rRedlines.size());

    // Reset to the state after file load:
    pWrtShell->Undo();
    // And when we do a reject for the first "delete" part, undo, redo:
    pWrtShell->RejectRedline(0);
    pWrtShell->Undo();
    pWrtShell->Redo();

    // Then make sure get a single format redline, matching the state right after reject:
    {
        // Without the accompanying fix in place, this test would have failed with:
        // - Expected: 1
        // - Actual  : 0
        // i.e. the format redline was lost on redo.
        CPPUNIT_ASSERT_EQUAL(static_cast<size_t>(1), rRedlines.size());
        const SwRedlineData& rRedlineData1 = rRedlines[0]->GetRedlineData(0);
        CPPUNIT_ASSERT_EQUAL(RedlineType::Format, rRedlineData1.GetType());
        CPPUNIT_ASSERT(!rRedlineData1.Next());
    }

    // And given a reset state + reject on BBB + undo:
    pWrtShell->Undo();
    // Undo() creates a new cursor.
    pCursor = pWrtShell->GetCursor();
    pCursor->DeleteMark();
    pWrtShell->SttEndDoc(/*bStt=*/true);
    // Move inside "BBB".
    pWrtShell->Right(SwCursorSkipMode::Chars, /*bSelect=*/false, 4, /*bBasicCall=*/false);
    nRedline = 0;
    rRedlines.FindAtPosition(*pCursor->Start(), nRedline);
    // A redline is found.
    CPPUNIT_ASSERT_LESS(rRedlines.size(), nRedline);
    pWrtShell->RejectRedline(nRedline);
    pWrtShell->Undo();

    // When executing redo:
    pWrtShell->Redo();

    // Then make sure that the delete is gone, but the format is preserved:
    pCursor = pWrtShell->GetCursor();
    pCursor->DeleteMark();
    pWrtShell->SttEndDoc(/*bStt=*/true);
    // Move inside "BBB".
    pWrtShell->Right(SwCursorSkipMode::Chars, /*bSelect=*/false, 4, /*bBasicCall=*/false);
    nRedline = 0;
    pRedline = rRedlines.FindAtPosition(*pCursor->Start(), nRedline);
    // Without the accompanying fix in place, this test would have failed with:
    // - Expected: 1
    // - Actual  : 0
    // i.e. the format redline was lost on redo.
    CPPUNIT_ASSERT_EQUAL(static_cast<size_t>(1), rRedlines.size());
    CPPUNIT_ASSERT(pRedline);
    CPPUNIT_ASSERT_EQUAL(RedlineType::Format, pRedline->GetType());
    CPPUNIT_ASSERT(!pRedline->GetRedlineData().Next());
}

CPPUNIT_TEST_FIXTURE(SwCoreDocTest, testTdf173626)
{
    createSwDoc("tdf173626.odt");
    SwDoc* pDoc = getSwDoc();
    SwTableAutoFormatTable& rStyles = pDoc->GetTableStyles();
    SwTableAutoFormat* pAcademic = rStyles.FindAutoFormat(u"Academic"_ustr);
    SwTableAutoFormat* pElegant = rStyles.FindAutoFormat(u"Elegant"_ustr);
    CPPUNIT_ASSERT(pAcademic);
    CPPUNIT_ASSERT(pElegant);

    uno::Sequence<beans::PropertyValue> aArgs(comphelper::InitPropertySequence(
        { { "Rows", uno::Any(sal_Int32(2)) }, { "Columns", uno::Any(sal_Int32(2)) } }));
    dispatchCommand(mxComponent, u".uno:InsertTable"_ustr, aArgs);
    uno::Reference<text::XTextTablesSupplier> xTablesSupplier(mxComponent, uno::UNO_QUERY);
    CPPUNIT_ASSERT(xTablesSupplier.is());
    uno::Reference<container::XIndexAccess> xTables(xTablesSupplier->getTextTables(),
                                                    uno::UNO_QUERY);
    CPPUNIT_ASSERT(xTables.is());
    CPPUNIT_ASSERT_EQUAL(sal_Int32(1), xTables->getCount());

    SwView* pView = getSwDocShell()->GetView();
    SfxStringItem aFormatName(SID_AUTOFORMAT, u"Default Style"_ustr);
    SfxStringItem aOldName(SID_RESET_AUTOFORMATS, u"Default Style"_ustr);
    auto resetDefaultStyle = [&]()
    {
        pView->GetViewFrame().GetDispatcher()->ExecuteList(
            SID_RESET_AUTOFORMATS, SfxCallMode::SYNCHRON, { &aFormatName, &aOldName });
    };

    // The document imports Academic with itself as parent. Editing Default Style
    // must not loop forever while checking which table styles depend on it.
    CPPUNIT_ASSERT_EQUAL(u"Academic"_ustr, pAcademic->GetParent());
    resetDefaultStyle();

    // A cycle spanning two styles must terminate as well.
    pAcademic->SetParent(u"Elegant"_ustr);
    pElegant->SetParent(u"Academic"_ustr);
    resetDefaultStyle();
}

CPPUNIT_TEST_FIXTURE(SwCoreDocTest, testTableAutoFormats)
{
    // Create an empty document.
    createSwDoc();
    SwDoc* pDoc = getSwDoc();

    // Check table styles size, by default we have 11 styles (plus a None style)
    CPPUNIT_ASSERT_EQUAL(size_t(12), pDoc->GetTableStyles().size());

    // Create new style
    SwTableAutoFormat aNewStyle(TableStyleName(u"TestStyle"_ustr));

    // Change first-row styling
    SwBoxAutoFormat* pField = aNewStyle.GetField(0);

    // Change font posture
    SvxPostureItem aPosture(FontItalic::ITALIC_NORMAL, RES_CHRATR_POSTURE);
    pField->SetPosture(aPosture);

    // Change font horizontal alignment
    SvxAdjustItem aAdjust(SvxAdjust::Center, RES_PARATR_ADJUST);
    pField->SetAdjust(aAdjust);

    // Change font color
    SvxColorItem aColor(COL_RED, RES_CHRATR_COLOR);
    pField->SetColor(aColor);

    // Change font background color
    SvxBrushItem aBackground(COL_YELLOW, RES_BACKGROUND);
    pField->SetBackground(aBackground);

    // Add the new style to the doc
    pDoc->GetTableStyles().AddAutoFormat(aNewStyle);

    // Test the number of styles after adding the new style
    CPPUNIT_ASSERT_EQUAL(size_t(13), pDoc->GetTableStyles().size());

    // Save and reload the document
    saveAndReload(TestFilter::ODT);

    pDoc = getSwDoc();

    // Test whether the new style is added
    CPPUNIT_ASSERT_EQUAL(size_t(13), pDoc->GetTableStyles().size());

    // Test that the new styles has all the new properties
    uno::Sequence<beans::PropertyValue> aArgs(
        comphelper::InitPropertySequence({ { "Rows", uno::Any(sal_Int32(2)) },
                                           { "Columns", uno::Any(sal_Int32(2)) },
                                           { "AutoFormat", uno::Any(u"TestStyle"_ustr) } }));

    dispatchCommand(mxComponent, u".uno:InsertTable"_ustr, aArgs);

    uno::Reference<text::XTextTablesSupplier> xTextTablesSupplier(mxComponent, uno::UNO_QUERY);
    uno::Reference<container::XIndexAccess> xTables(xTextTablesSupplier->getTextTables(),
                                                    uno::UNO_QUERY);
    CPPUNIT_ASSERT_EQUAL(sal_Int32(1), xTables->getCount());

    uno::Reference<text::XTextTable> xTextTable(xTables->getByIndex(0), uno::UNO_QUERY);
    CPPUNIT_ASSERT_EQUAL(u"TestStyle"_ustr,
                         getProperty<OUString>(xTextTable, u"TableTemplateName"_ustr));

    uno::Reference<text::XTextRange> xCell(xTextTable->getCellByName(u"A1"_ustr), uno::UNO_QUERY);
    CPPUNIT_ASSERT_EQUAL(COL_YELLOW, getProperty<Color>(xCell, u"BackColor"_ustr));
    CPPUNIT_ASSERT_EQUAL(
        COL_RED, getProperty<Color>(getParagraphOfText(1, xCell->getText()), u"CharColor"_ustr));
    CPPUNIT_ASSERT_EQUAL(style::ParagraphAdjust_CENTER,
                         static_cast<style::ParagraphAdjust>(getProperty<sal_Int16>(
                             getParagraphOfText(1, xCell->getText()), u"ParaAdjust"_ustr)));
    CPPUNIT_ASSERT_EQUAL(
        awt::FontSlant_ITALIC,
        getProperty<awt::FontSlant>(getParagraphOfText(1, xCell->getText()), u"CharPosture"_ustr));
}

CPPUNIT_TEST_FIXTURE(SwCoreDocTest, testXFormsInstanceURLLoadsOnlyAfterLinkUpdateAllowed)
{
    // Given a document whose XForms instance has inline data and also names a file:
    writeDocumentWithXFormsInstanceURL("<data xmlns=\"\"><name>inline</name></data>");

    // When the document is loaded, the instance keeps its inline data:
    loadFromURL(maTempFile.GetURL());
    uno::Reference<xforms::XFormsSupplier> xFormsSupplier(mxComponent, uno::UNO_QUERY);
    uno::Reference<xforms::XModel> xModel(xFormsSupplier->getXForms()->getByName(u"Model"_ustr),
                                          uno::UNO_QUERY);
    CPPUNIT_ASSERT_EQUAL(u"inline"_ustr, getInstanceName(xModel));

    // When the user then allows link updates, the instance holds the data of the file it names.
    getSwDocShell()->AllowLinkUpdate();
    CPPUNIT_ASSERT_EQUAL(u"loaded"_ustr, getInstanceName(xModel));
}

CPPUNIT_TEST_FIXTURE(SwCoreDocTest, testXFormsInstanceURLWithoutInlineDataLoads)
{
    // Given a document whose XForms instance names a file and has no inline data:
    writeDocumentWithXFormsInstanceURL("");

    // When the document is loaded, it opens without the data of the file:
    loadFromURL(maTempFile.GetURL());
    uno::Reference<xforms::XFormsSupplier> xFormsSupplier(mxComponent, uno::UNO_QUERY);
    uno::Reference<xforms::XModel> xModel(xFormsSupplier->getXForms()->getByName(u"Model"_ustr),
                                          uno::UNO_QUERY);
    CPPUNIT_ASSERT_EQUAL(
        sal_Int32(0),
        xModel->getDefaultInstance()->getElementsByTagName(u"name"_ustr)->getLength());

    // When the user then allows link updates, the instance holds the data of the file it names.
    getSwDocShell()->AllowLinkUpdate();
    CPPUNIT_ASSERT_EQUAL(u"loaded"_ustr, getInstanceName(xModel));
}

CPPUNIT_TEST_FIXTURE(SwCoreDocTest, testXFormsInstanceURLLoadsAtOnceWhenLinkUpdatesAllowed)
{
    // Given a document whose XForms instance has inline data and also names a file. A flat file
    // is loaded by a filter that ignores the update mode asked for, so the test opens the zipped
    // form:
    writeDocumentWithXFormsInstanceURL("<data xmlns=\"\"><name>inline</name></data>");
    loadFromURL(maTempFile.GetURL());

    // When the document is loaded with links updated without asking:
    uno::Sequence<beans::PropertyValue> aParams = {
        comphelper::makePropertyValue(u"UpdateDocMode"_ustr,
                                      sal_Int16(document::UpdateDocMode::QUIET_UPDATE)),
    };
    saveAndReload(TestFilter::ODT, aParams);

    // Then the instance holds the data of the file it names, and nothing waits for the user:
    uno::Reference<xforms::XFormsSupplier> xFormsSupplier(mxComponent, uno::UNO_QUERY);
    uno::Reference<xforms::XModel> xModel(xFormsSupplier->getXForms()->getByName(u"Model"_ustr),
                                          uno::UNO_QUERY);
    CPPUNIT_ASSERT_EQUAL(u"loaded"_ustr, getInstanceName(xModel));
    CPPUNIT_ASSERT(!getSwDocShell()->HasDeferredLinkLoads());
}

CPPUNIT_TEST_FIXTURE(SwCoreDocTest, testCloseDocWithFillBitmapLinkTracker)
{
    // Closing a freshly created document must not crash while its fill-bitmap
    // link tracker is torn down.
    createSwDoc();
    CPPUNIT_ASSERT(mxComponent.is());

    // Without the accompanying fix in place, this crashed in
    // ~FillBitmapLinkTracker as the document was destroyed.
    mxComponent->dispose();
    mxComponent.clear();
}

CPPUNIT_TEST_FIXTURE(SwCoreDocTest, testBrushGraphicLinkProtocols)
{
    // Register every configured content provider, as a running office does.
    uno::Reference<lang::XInitialization> xBroker(
        m_xSFactory->createInstance(u"com.sun.star.ucb.UniversalContentBroker"_ustr),
        uno::UNO_QUERY_THROW);
    xBroker->initialize({});

    const OUString aFileURL
        = m_directories.getURLFromSrc(u"/vcl/qa/cppunit/data/TypeDetectionExample.png");
    SvxBrushItem aFileBrush(aFileURL, OUString(), GPOS_TILED, RES_BACKGROUND);
    uno::Any aValue;
    CPPUNIT_ASSERT(aFileBrush.QueryValue(aValue, MID_GRAPHIC));
    CPPUNIT_ASSERT(aValue.get<uno::Reference<graphic::XGraphic>>().is());

    // A picture named through a protocol that does not name a picture file gives none.
    SvxBrushItem aExpandBrush(u"vnd.sun.star.expand:$BRAND_BASE_DIR/program/intro.png"_ustr,
                              OUString(), GPOS_TILED, RES_BACKGROUND);
    CPPUNIT_ASSERT(aExpandBrush.QueryValue(aValue, MID_GRAPHIC));
    CPPUNIT_ASSERT(!aValue.get<uno::Reference<graphic::XGraphic>>().is());
}

CPPUNIT_TEST_FIXTURE(SwCoreDocTest, testExternalDatabaseFormLoadsOnlyAfterLinkUpdateAllowed)
{
    // Given a document whose form names its database by connection URL, loaded without link
    // updates:
    uno::Sequence<beans::PropertyValue> aParams = {
        comphelper::makePropertyValue(u"UpdateDocMode"_ustr,
                                      sal_Int16(document::UpdateDocMode::NO_UPDATE)),
    };
    loadFromFile(u"external-database-form.fodt", aParams);
    SwDocShell* pDocShell = getSwDocShell();
    CPPUNIT_ASSERT(pDocShell->HasExternalDatabaseForms());

    uno::Reference<drawing::XDrawPageSupplier> xDrawPageSupplier(mxComponent, uno::UNO_QUERY);
    uno::Reference<form::XFormsSupplier> xFormsSupplier(xDrawPageSupplier->getDrawPage(),
                                                        uno::UNO_QUERY);
    uno::Reference<beans::XPropertySet> xForm(xFormsSupplier->getForms()->getByName(u"Form"_ustr),
                                              uno::UNO_QUERY);
    uno::Reference<form::XLoadable> xLoadable(xForm, uno::UNO_QUERY);

    // The .fodt cannot hold an absolute path, so point the form at the table directory next to
    // it. A flat-file connection made from a bare URL looks for tables with no file extension.
    const OUString sTableURL = createFileURL(u"database-form-table/names");
    const OUString sTableDirectoryURL = sTableURL.copy(0, sTableURL.lastIndexOf('/') + 1);
    xForm->setPropertyValue(u"URL"_ustr, uno::Any("sdbc:flat:" + sTableDirectoryURL));
    xForm->setPropertyValue(u"Command"_ustr, uno::Any(u"names"_ustr));
    xForm->setPropertyValue(u"CommandType"_ustr, uno::Any(sdb::CommandType::TABLE));

    // When the form is loaded while link updates are not allowed, it stays unloaded.
    xLoadable->load();
    CPPUNIT_ASSERT(!xLoadable->isLoaded());

    // When the user then allows link updates, the form connects and loads.
    pDocShell->AllowLinkUpdate();
    CPPUNIT_ASSERT(xLoadable->isLoaded());
}

CPPUNIT_TEST_FIXTURE(SwCoreDocTest, testEmbeddedDocumentsFollowOuterLinkUpdateDecision)
{
    // Given a Writer document holding a Draw object that itself holds a Writer object. Type
    // detection of a flat file finds the inner Draw media type too, so name the filter.
    uno::Sequence<beans::PropertyValue> aParams = {
        comphelper::makePropertyValue(u"FilterName"_ustr, u"OpenDocument Text Flat XML"_ustr),
    };
    loadFromFile(u"nested-embedded-documents.fodt", aParams);
    uno::Reference<text::XTextEmbeddedObjectsSupplier> xObjectsSupplier(mxComponent,
                                                                        uno::UNO_QUERY);
    uno::Reference<container::XIndexAccess> xObjects(xObjectsSupplier->getEmbeddedObjects(),
                                                     uno::UNO_QUERY);
    uno::Reference<document::XEmbeddedObjectSupplier> xChildSupplier(xObjects->getByIndex(0),
                                                                     uno::UNO_QUERY);
    uno::Reference<beans::XPropertySet> xChild(xChildSupplier->getEmbeddedObject(),
                                               uno::UNO_QUERY_THROW);
    uno::Reference<drawing::XDrawPagesSupplier> xPagesSupplier(xChild, uno::UNO_QUERY);
    uno::Reference<drawing::XDrawPage> xPage(xPagesSupplier->getDrawPages()->getByIndex(0),
                                             uno::UNO_QUERY);
    uno::Reference<beans::XPropertySet> xShape(xPage->getByIndex(0), uno::UNO_QUERY);
    uno::Reference<beans::XPropertySet> xGrandchild(xShape->getPropertyValue(u"Model"_ustr),
                                                    uno::UNO_QUERY_THROW);

    // After load, link updates are off in every level.
    CPPUNIT_ASSERT(!xChild->getPropertyValue(u"AllowLinkUpdate"_ustr).get<bool>());
    CPPUNIT_ASSERT(!xGrandchild->getPropertyValue(u"AllowLinkUpdate"_ustr).get<bool>());

    // When the user allows link updates in the outer document, the embedded documents allow
    // them too.
    getSwDocShell()->AllowLinkUpdate();
    CPPUNIT_ASSERT(xChild->getPropertyValue(u"AllowLinkUpdate"_ustr).get<bool>());
    CPPUNIT_ASSERT(xGrandchild->getPropertyValue(u"AllowLinkUpdate"_ustr).get<bool>());
}

CPPUNIT_TEST_FIXTURE(SwCoreDocTest, testEmbeddedDrawingLoadsLinkedImageOnceOuterAllowsLinks)
{
    // Given a Writer document holding a Draw object whose page has a linked image:
    loadEmbeddedDrawingWithLinkedImage();
    uno::Reference<text::XTextEmbeddedObjectsSupplier> xObjectsSupplier(mxComponent,
                                                                        uno::UNO_QUERY);
    uno::Reference<container::XIndexAccess> xObjects(xObjectsSupplier->getEmbeddedObjects(),
                                                     uno::UNO_QUERY);
    uno::Reference<document::XEmbeddedObjectSupplier> xChildSupplier(xObjects->getByIndex(0),
                                                                     uno::UNO_QUERY);
    uno::Reference<drawing::XDrawPagesSupplier> xPagesSupplier(xChildSupplier->getEmbeddedObject(),
                                                               uno::UNO_QUERY_THROW);
    uno::Reference<drawing::XDrawPage> xPage(xPagesSupplier->getDrawPages()->getByIndex(0),
                                             uno::UNO_QUERY);
    uno::Reference<drawing::XShape> xShape(xPage->getByIndex(0), uno::UNO_QUERY);
    auto pImage = dynamic_cast<SdrGrafObj*>(SdrObject::getSdrObjectFromXShape(xShape));
    CPPUNIT_ASSERT(pImage);
    CPPUNIT_ASSERT(pImage->IsLinkedGraphic());

    // After load, the image is not loaded.
    CPPUNIT_ASSERT(pImage->GetGraphicType() != GraphicType::Bitmap);

    // When the user allows link updates in the outer document, the embedded drawing loads it.
    getSwDocShell()->AllowLinkUpdate();
    CPPUNIT_ASSERT_EQUAL(GraphicType::Bitmap, pImage->GetGraphicType());
}

CPPUNIT_TEST_FIXTURE(SwCoreDocTest, testDocumentOffersLinksOnlyItsEmbeddedDrawingHas)
{
    // Given a Writer document with no links of its own, holding a Draw object whose page has a
    // linked image:
    loadEmbeddedDrawingWithLinkedImage();
    // An object inline in a flat file is imported along with its container, so the test opens
    // the zipped form, where the drawing loads as a document of its own.
    saveAndReload(TestFilter::ODT);

    // When the embedded drawing loads:
    uno::Reference<text::XTextEmbeddedObjectsSupplier> xObjectsSupplier(mxComponent,
                                                                        uno::UNO_QUERY);
    uno::Reference<container::XIndexAccess> xObjects(xObjectsSupplier->getEmbeddedObjects(),
                                                     uno::UNO_QUERY);
    uno::Reference<document::XEmbeddedObjectSupplier> xChildSupplier(xObjects->getByIndex(0),
                                                                     uno::UNO_QUERY);
    CPPUNIT_ASSERT(xChildSupplier->getEmbeddedObject());

    // Then the outer document offers to allow updating links.
    SfxViewFrame& rViewFrame = getSwDocShell()->GetView()->GetViewFrame();
    CPPUNIT_ASSERT(rViewFrame.HasInfoBarWithID(u"enablecontent"));
}

CPPUNIT_TEST_FIXTURE(SwCoreDocTest, testLocalDocumentSendsXFormsSubmission)
{
    // Given a document from a local file, with a button that sends an XForms submission (to an ftp
    // URL, which the submission does not support, so that an attempt fails):
    createSwDoc("xforms-submission.fodt");
    uno::Reference<drawing::XDrawPageSupplier> const pages(mxComponent, uno::UNO_QUERY_THROW);
    uno::Reference<drawing::XControlShape> const shape(pages->getDrawPage()->getByIndex(0),
                                                       uno::UNO_QUERY_THROW);
    uno::Reference<frame::XModel> const model(mxComponent, uno::UNO_QUERY_THROW);
    uno::Reference<view::XControlAccess> const access(model->getCurrentController(),
                                                      uno::UNO_QUERY_THROW);
    uno::Reference<form::submission::XSubmission> const button(
        access->getControl(shape->getControl()), uno::UNO_QUERY_THROW);

    // When pressing the button, then it attempts the submission:
    CPPUNIT_ASSERT_THROW(button->submit(), lang::WrappedTargetException);
}

CPPUNIT_TEST_FIXTURE(SwCoreDocTest, testRemoteDocumentSendsNoXFormsSubmission)
{
    // Given a document from a remote server, with a button that sends an XForms submission (to an
    // ftp URL, which the submission does not support, so that an attempt fails):
    loadFromFile(u"xforms-submission.fodt",
                 comphelper::InitPropertySequence({ { u"RemoteDocument"_ustr, uno::Any(true) } }));
    uno::Reference<drawing::XDrawPageSupplier> const pages(mxComponent, uno::UNO_QUERY_THROW);
    uno::Reference<drawing::XControlShape> const shape(pages->getDrawPage()->getByIndex(0),
                                                       uno::UNO_QUERY_THROW);
    uno::Reference<frame::XModel> const model(mxComponent, uno::UNO_QUERY_THROW);
    uno::Reference<view::XControlAccess> const access(model->getCurrentController(),
                                                      uno::UNO_QUERY_THROW);
    uno::Reference<form::submission::XSubmission> const button(
        access->getControl(shape->getControl()), uno::UNO_QUERY_THROW);

    // When pressing the button, then it does not attempt the submission:
    button->submit();
}

CPPUNIT_TEST_FIXTURE(SwCoreDocTest, testLocalDocumentSendsFormSubmission)
{
    test::MockHttpServer server(
        2141, [](test::MockHttpServer::Request const&)
        { return test::MockHttpServer::Response{ 404, "Not Found", "text/plain", "" }; });
    CPPUNIT_ASSERT(server.start());
    // The request goes through the HTTP content provider, which the test's UCB does not have on its
    // own:
    auto const context = comphelper::getProcessComponentContext();
    uno::Reference<ucb::XContentProvider> const provider(
        context->getServiceManager()->createInstanceWithContext(
            u"com.sun.star.ucb.WebDAVContentProvider"_ustr, context),
        uno::UNO_QUERY_THROW);
    ucb::UniversalContentBroker::create(context)->registerContentProvider(provider, u"http"_ustr,
                                                                          true);
    comphelper::ScopeGuard const restore(
        [&context, &provider]
        {
            ucb::UniversalContentBroker::create(context)->deregisterContentProvider(provider,
                                                                                    u"http"_ustr);
        });
    // Given a document from a local file, with a button that submits its form to a server:
    createSwDoc("form-submission.fodt");
    uno::Reference<drawing::XDrawPageSupplier> const pages(mxComponent, uno::UNO_QUERY_THROW);
    uno::Reference<drawing::XControlShape> const shape(pages->getDrawPage()->getByIndex(0),
                                                       uno::UNO_QUERY_THROW);
    uno::Reference<form::XFormsSupplier> const forms(pages->getDrawPage(), uno::UNO_QUERY_THROW);
    uno::Reference<beans::XPropertySet> const form(forms->getForms()->getByName(u"Form"_ustr),
                                                   uno::UNO_QUERY_THROW);
    form->setPropertyValue(u"TargetURL"_ustr, uno::Any(server.getUrl(u"/submit")));
    uno::Reference<frame::XModel> const model(mxComponent, uno::UNO_QUERY_THROW);
    uno::Reference<view::XControlAccess> const access(model->getCurrentController(),
                                                      uno::UNO_QUERY_THROW);
    // When pressing the button:
    uno::Reference<form::submission::XSubmission> const button(
        access->getControl(shape->getControl()), uno::UNO_QUERY_THROW);
    button->submit();
    Scheduler::ProcessEventsToIdle();
    // Then the form is sent to the server:
    CPPUNIT_ASSERT(!server.getRequests().empty());
}

CPPUNIT_TEST_FIXTURE(SwCoreDocTest, testRemoteDocumentSendsNoFormSubmission)
{
    test::MockHttpServer server(
        2142, [](test::MockHttpServer::Request const&)
        { return test::MockHttpServer::Response{ 404, "Not Found", "text/plain", "" }; });
    CPPUNIT_ASSERT(server.start());
    // The request goes through the HTTP content provider, which the test's UCB does not have on its
    // own:
    auto const context = comphelper::getProcessComponentContext();
    uno::Reference<ucb::XContentProvider> const provider(
        context->getServiceManager()->createInstanceWithContext(
            u"com.sun.star.ucb.WebDAVContentProvider"_ustr, context),
        uno::UNO_QUERY_THROW);
    ucb::UniversalContentBroker::create(context)->registerContentProvider(provider, u"http"_ustr,
                                                                          true);
    comphelper::ScopeGuard const restore(
        [&context, &provider]
        {
            ucb::UniversalContentBroker::create(context)->deregisterContentProvider(provider,
                                                                                    u"http"_ustr);
        });
    // Given a document from a remote server, with a button that submits its form to a server:
    loadFromFile(u"form-submission.fodt",
                 comphelper::InitPropertySequence({ { u"RemoteDocument"_ustr, uno::Any(true) } }));
    uno::Reference<drawing::XDrawPageSupplier> const pages(mxComponent, uno::UNO_QUERY_THROW);
    uno::Reference<drawing::XControlShape> const shape(pages->getDrawPage()->getByIndex(0),
                                                       uno::UNO_QUERY_THROW);
    uno::Reference<form::XFormsSupplier> const forms(pages->getDrawPage(), uno::UNO_QUERY_THROW);
    uno::Reference<beans::XPropertySet> const form(forms->getForms()->getByName(u"Form"_ustr),
                                                   uno::UNO_QUERY_THROW);
    form->setPropertyValue(u"TargetURL"_ustr, uno::Any(server.getUrl(u"/submit")));
    uno::Reference<frame::XModel> const model(mxComponent, uno::UNO_QUERY_THROW);
    uno::Reference<view::XControlAccess> const access(model->getCurrentController(),
                                                      uno::UNO_QUERY_THROW);
    // When pressing the button:
    uno::Reference<form::submission::XSubmission> const button(
        access->getControl(shape->getControl()), uno::UNO_QUERY_THROW);
    button->submit();
    Scheduler::ProcessEventsToIdle();
    // Then nothing is sent to the server:
    CPPUNIT_ASSERT_EQUAL(std::size_t(0), server.getRequests().size());
}

CPPUNIT_TEST_FIXTURE(SwCoreDocTest, testLocalDocumentOpensButtonURLInItsFrame)
{
    test::MockHttpServer server(
        2143, [](test::MockHttpServer::Request const&)
        { return test::MockHttpServer::Response{ 404, "Not Found", "text/plain", "" }; });
    CPPUNIT_ASSERT(server.start());
    // The request goes through the HTTP content provider, which the test's UCB does not have on its
    // own:
    auto const context = comphelper::getProcessComponentContext();
    uno::Reference<ucb::XContentProvider> const provider(
        context->getServiceManager()->createInstanceWithContext(
            u"com.sun.star.ucb.WebDAVContentProvider"_ustr, context),
        uno::UNO_QUERY_THROW);
    ucb::UniversalContentBroker::create(context)->registerContentProvider(provider, u"http"_ustr,
                                                                          true);
    comphelper::ScopeGuard const restore(
        [&context, &provider]
        {
            ucb::UniversalContentBroker::create(context)->deregisterContentProvider(provider,
                                                                                    u"http"_ustr);
        });
    // Given a document from a local file, with a button that opens a URL in the document's own
    // frame:
    createSwDoc("form-submission.fodt");
    uno::Reference<drawing::XDrawPageSupplier> const pages(mxComponent, uno::UNO_QUERY_THROW);
    uno::Reference<drawing::XControlShape> const shape(pages->getDrawPage()->getByIndex(0),
                                                       uno::UNO_QUERY_THROW);
    uno::Reference<beans::XPropertySet> const buttonModel(shape->getControl(),
                                                          uno::UNO_QUERY_THROW);
    buttonModel->setPropertyValue(u"ButtonType"_ustr, uno::Any(form::FormButtonType_URL));
    buttonModel->setPropertyValue(u"TargetURL"_ustr, uno::Any(server.getUrl(u"/page")));
    buttonModel->setPropertyValue(u"DispatchURLInternal"_ustr, uno::Any(true));
    uno::Reference<frame::XModel> const model(mxComponent, uno::UNO_QUERY_THROW);
    uno::Reference<view::XControlAccess> const access(model->getCurrentController(),
                                                      uno::UNO_QUERY_THROW);
    // When pressing the button:
    uno::Reference<awt::XActionListener> const button(access->getControl(shape->getControl()),
                                                      uno::UNO_QUERY_THROW);
    button->actionPerformed(awt::ActionEvent());
    Scheduler::ProcessEventsToIdle();
    // Then the URL is requested:
    CPPUNIT_ASSERT(!server.getRequests().empty());
}

CPPUNIT_TEST_FIXTURE(SwCoreDocTest, testRemoteDocumentOpensNoButtonURLInItsFrame)
{
    test::MockHttpServer server(
        2144, [](test::MockHttpServer::Request const&)
        { return test::MockHttpServer::Response{ 404, "Not Found", "text/plain", "" }; });
    CPPUNIT_ASSERT(server.start());
    // The request goes through the HTTP content provider, which the test's UCB does not have on its
    // own:
    auto const context = comphelper::getProcessComponentContext();
    uno::Reference<ucb::XContentProvider> const provider(
        context->getServiceManager()->createInstanceWithContext(
            u"com.sun.star.ucb.WebDAVContentProvider"_ustr, context),
        uno::UNO_QUERY_THROW);
    ucb::UniversalContentBroker::create(context)->registerContentProvider(provider, u"http"_ustr,
                                                                          true);
    comphelper::ScopeGuard const restore(
        [&context, &provider]
        {
            ucb::UniversalContentBroker::create(context)->deregisterContentProvider(provider,
                                                                                    u"http"_ustr);
        });
    // Given a document from a remote server, with a button that opens a URL in the document's own
    // frame:
    loadFromFile(u"form-submission.fodt",
                 comphelper::InitPropertySequence({ { u"RemoteDocument"_ustr, uno::Any(true) } }));
    uno::Reference<drawing::XDrawPageSupplier> const pages(mxComponent, uno::UNO_QUERY_THROW);
    uno::Reference<drawing::XControlShape> const shape(pages->getDrawPage()->getByIndex(0),
                                                       uno::UNO_QUERY_THROW);
    uno::Reference<beans::XPropertySet> const buttonModel(shape->getControl(),
                                                          uno::UNO_QUERY_THROW);
    buttonModel->setPropertyValue(u"ButtonType"_ustr, uno::Any(form::FormButtonType_URL));
    buttonModel->setPropertyValue(u"TargetURL"_ustr, uno::Any(server.getUrl(u"/page")));
    buttonModel->setPropertyValue(u"DispatchURLInternal"_ustr, uno::Any(true));
    uno::Reference<frame::XModel> const model(mxComponent, uno::UNO_QUERY_THROW);
    uno::Reference<view::XControlAccess> const access(model->getCurrentController(),
                                                      uno::UNO_QUERY_THROW);
    // When pressing the button:
    uno::Reference<awt::XActionListener> const button(access->getControl(shape->getControl()),
                                                      uno::UNO_QUERY_THROW);
    button->actionPerformed(awt::ActionEvent());
    Scheduler::ProcessEventsToIdle();
    // Then the URL is not requested:
    CPPUNIT_ASSERT_EQUAL(std::size_t(0), server.getRequests().size());
}

CPPUNIT_TEST_FIXTURE(SwCoreDocTest, testLocalDocumentOpensButtonURLAsHyperlink)
{
    test::MockHttpServer server(
        2145, [](test::MockHttpServer::Request const&)
        { return test::MockHttpServer::Response{ 404, "Not Found", "text/plain", "" }; });
    CPPUNIT_ASSERT(server.start());
    // The request goes through the HTTP content provider, which the test's UCB does not have on its
    // own:
    auto const context = comphelper::getProcessComponentContext();
    uno::Reference<ucb::XContentProvider> const provider(
        context->getServiceManager()->createInstanceWithContext(
            u"com.sun.star.ucb.WebDAVContentProvider"_ustr, context),
        uno::UNO_QUERY_THROW);
    ucb::UniversalContentBroker::create(context)->registerContentProvider(provider, u"http"_ustr,
                                                                          true);
    comphelper::ScopeGuard const restore(
        [&context, &provider]
        {
            ucb::UniversalContentBroker::create(context)->deregisterContentProvider(provider,
                                                                                    u"http"_ustr);
        });
    // Given a document from a local file, with a button that opens a document URL as a hyperlink:
    createSwDoc("form-submission.fodt");
    uno::Reference<drawing::XDrawPageSupplier> const pages(mxComponent, uno::UNO_QUERY_THROW);
    uno::Reference<drawing::XControlShape> const shape(pages->getDrawPage()->getByIndex(0),
                                                       uno::UNO_QUERY_THROW);
    uno::Reference<beans::XPropertySet> const buttonModel(shape->getControl(),
                                                          uno::UNO_QUERY_THROW);
    buttonModel->setPropertyValue(u"ButtonType"_ustr, uno::Any(form::FormButtonType_URL));
    buttonModel->setPropertyValue(u"TargetURL"_ustr, uno::Any(server.getUrl(u"/page.odt")));
    uno::Reference<frame::XModel> const model(mxComponent, uno::UNO_QUERY_THROW);
    uno::Reference<view::XControlAccess> const access(model->getCurrentController(),
                                                      uno::UNO_QUERY_THROW);
    // When pressing the button:
    uno::Reference<awt::XActionListener> const button(access->getControl(shape->getControl()),
                                                      uno::UNO_QUERY_THROW);
    button->actionPerformed(awt::ActionEvent());
    Scheduler::ProcessEventsToIdle();
    // Then the URL is requested:
    CPPUNIT_ASSERT(!server.getRequests().empty());
}

CPPUNIT_TEST_FIXTURE(SwCoreDocTest, testRemoteDocumentOpensNoButtonURLAsHyperlink)
{
    test::MockHttpServer server(
        2146, [](test::MockHttpServer::Request const&)
        { return test::MockHttpServer::Response{ 404, "Not Found", "text/plain", "" }; });
    CPPUNIT_ASSERT(server.start());
    // The request goes through the HTTP content provider, which the test's UCB does not have on its
    // own:
    auto const context = comphelper::getProcessComponentContext();
    uno::Reference<ucb::XContentProvider> const provider(
        context->getServiceManager()->createInstanceWithContext(
            u"com.sun.star.ucb.WebDAVContentProvider"_ustr, context),
        uno::UNO_QUERY_THROW);
    ucb::UniversalContentBroker::create(context)->registerContentProvider(provider, u"http"_ustr,
                                                                          true);
    comphelper::ScopeGuard const restore(
        [&context, &provider]
        {
            ucb::UniversalContentBroker::create(context)->deregisterContentProvider(provider,
                                                                                    u"http"_ustr);
        });
    // Given a document from a remote server, with a button that opens a document URL of the server
    // as a hyperlink:
    loadFromFile(u"form-submission.fodt",
                 comphelper::InitPropertySequence(
                     { { u"RemoteDocument"_ustr, uno::Any(true) },
                       { u"RemoteOrigin"_ustr, uno::Any(u"http://127.0.0.1:2146"_ustr) } }));
    uno::Reference<drawing::XDrawPageSupplier> const pages(mxComponent, uno::UNO_QUERY_THROW);
    uno::Reference<drawing::XControlShape> const shape(pages->getDrawPage()->getByIndex(0),
                                                       uno::UNO_QUERY_THROW);
    uno::Reference<beans::XPropertySet> const buttonModel(shape->getControl(),
                                                          uno::UNO_QUERY_THROW);
    buttonModel->setPropertyValue(u"ButtonType"_ustr, uno::Any(form::FormButtonType_URL));
    buttonModel->setPropertyValue(u"TargetURL"_ustr, uno::Any(server.getUrl(u"/page.odt")));
    uno::Reference<frame::XModel> const model(mxComponent, uno::UNO_QUERY_THROW);
    uno::Reference<view::XControlAccess> const access(model->getCurrentController(),
                                                      uno::UNO_QUERY_THROW);
    // When pressing the button:
    uno::Reference<awt::XActionListener> const button(access->getControl(shape->getControl()),
                                                      uno::UNO_QUERY_THROW);
    button->actionPerformed(awt::ActionEvent());
    Scheduler::ProcessEventsToIdle();
    // Then the URL is not requested:
    CPPUNIT_ASSERT_EQUAL(std::size_t(0), server.getRequests().size());
}

CPPUNIT_TEST_FIXTURE(SwCoreDocTest, testRegisteredDatabaseFormLoadsOnlyAfterLinkUpdateAllowed)
{
    // Given a document whose form names a data source registered in the user's configuration,
    // loaded without link updates:
    uno::Sequence<beans::PropertyValue> aParams = {
        comphelper::makePropertyValue(u"UpdateDocMode"_ustr,
                                      sal_Int16(document::UpdateDocMode::NO_UPDATE)),
    };
    loadFromFile(u"registered-database-form.fodt", aParams);
    SwDocShell* pDocShell = getSwDocShell();

    // Then the form is an external link of the document, as one naming a connection URL is:
    CPPUNIT_ASSERT(pDocShell->HasExternalDatabaseForms());

    uno::Reference<drawing::XDrawPageSupplier> xDrawPageSupplier(mxComponent, uno::UNO_QUERY);
    uno::Reference<form::XFormsSupplier> xFormsSupplier(xDrawPageSupplier->getDrawPage(),
                                                        uno::UNO_QUERY);
    uno::Reference<form::XLoadable> xLoadable(xFormsSupplier->getForms()->getByName(u"Form"_ustr),
                                              uno::UNO_QUERY);

    // When the form is loaded while link updates are not allowed, it stays unloaded.
    xLoadable->load();
    CPPUNIT_ASSERT(!xLoadable->isLoaded());

    // When the user then allows link updates, the form connects to the registered data source
    // and loads.
    pDocShell->AllowLinkUpdate();
    CPPUNIT_ASSERT(xLoadable->isLoaded());
}

CPPUNIT_TEST_FIXTURE(SwCoreDocTest, testCompareDocumentsMovedParagraph)
{
    // Given a document with the paragraphs "A", "A", "A" and "B", where an older version has the
    // paragraphs "B" and "A":
    createSwDoc("compare-moved-para-new.fodt");

    // When comparing it with the older version:
    // Without the fix in place, this test would have failed with:
    // - Assertion `value >= 0' failed
    // i.e. the search for the shortest edit went one paragraph before the start of the document.
    compareWith(u"compare-moved-para-old.fodt");

    // Then the paragraphs that differ are shown as one insertion and one deletion:
    CPPUNIT_ASSERT_EQUAL(static_cast<size_t>(1), countRedlines(RedlineType::Insert));
    CPPUNIT_ASSERT_EQUAL(static_cast<size_t>(1), countRedlines(RedlineType::Delete));
}

CPPUNIT_TEST_FIXTURE(SwCoreDocTest, testCompareDocumentsOnlyParagraphRsid)
{
    // Given two versions of a document with the same RSID root and the same paragraph text, where
    // the paragraph and its characters have different editing session identifiers:
    createSwDoc("compare-para-rsid-new.fodt");

    // When comparing it with the older version:
    compareWith(u"compare-para-rsid-old.fodt");

    // Then nothing is shown as changed:
    // Without the fix in place, this test would have failed with:
    // - Expression: getSwDoc()->getIDocumentRedlineAccess().GetRedlineTable().empty()
    // i.e. the paragraph was shown as deleted and inserted again.
    CPPUNIT_ASSERT(getSwDoc()->getIDocumentRedlineAccess().GetRedlineTable().empty());
}

CPPUNIT_PLUGIN_IMPLEMENT();

/* vim:set shiftwidth=4 softtabstop=4 expandtab: */
