/* -*- Mode: C++; tab-width: 4; indent-tabs-mode: nil; c-basic-offset: 4 -*- */
/*
 * This file is part of the Collabora Office project.
 *
 * This Source Code Form is subject to the terms of the Mozilla Public
 * License, v. 2.0. If a copy of the MPL was not distributed with this
 * file, You can obtain one at http://mozilla.org/MPL/2.0/.
 */

#include <swmodeltestbase.hxx>

#include <editeng/borderline.hxx>
#include <editeng/boxitem.hxx>

#include <com/sun/star/awt/ActionEvent.hpp>
#include <com/sun/star/awt/FontWeight.hpp>
#include <com/sun/star/awt/XActionListener.hpp>
#include <com/sun/star/container/XIndexAccess.hpp>
#include <com/sun/star/container/XNamed.hpp>
#include <com/sun/star/datatransfer/XTransferableSupplier.hpp>
#include <com/sun/star/document/XEmbeddedObjectSupplier.hpp>
#include <com/sun/star/graphic/XGraphic.hpp>
#include <com/sun/star/lang/XInitialization.hpp>
#include <com/sun/star/text/XParagraphCursor.hpp>
#include <com/sun/star/text/XRedline.hpp>
#include <com/sun/star/text/XTextConvert.hpp>
#include <com/sun/star/text/XTextTable.hpp>
#include <com/sun/star/text/XTextEmbeddedObjectsSupplier.hpp>
#include <com/sun/star/text/XTextTablesSupplier.hpp>
#include <com/sun/star/ucb/UniversalContentBroker.hpp>
#include <com/sun/star/ucb/XContentProvider.hpp>
#include <com/sun/star/view/XControlAccess.hpp>
#include <com/sun/star/view/XSelectionSupplier.hpp>
#include <com/sun/star/document/UpdateDocMode.hpp>
#include <com/sun/star/drawing/XDrawPageSupplier.hpp>
#include <com/sun/star/drawing/XControlShape.hpp>
#include <com/sun/star/drawing/XDrawPagesSupplier.hpp>
#include <com/sun/star/form/FormButtonType.hpp>
#include <com/sun/star/form/XFormsSupplier.hpp>
#include <com/sun/star/form/XLoadable.hpp>
#include <com/sun/star/form/submission/XSubmission.hpp>
#include <com/sun/star/sdb/CommandType.hpp>
#include <com/sun/star/style/DropCapFormat.hpp>
#include <com/sun/star/style/ParagraphAdjust.hpp>
#include <com/sun/star/xforms/XFormsSupplier.hpp>
#include <com/sun/star/xforms/XModel.hpp>
#include <com/sun/star/xml/dom/XDocument.hpp>
#include <com/sun/star/xml/dom/XNodeList.hpp>

#include <comphelper/classids.hxx>
#include <comphelper/configuration.hxx>
#include <officecfg/Office/Common.hxx>
#include <officecfg/Office/Writer.hxx>
#include <tools/globname.hxx>
#include <svtools/embedhlp.hxx>
#include <editeng/acorrcfg.hxx>
#include <editeng/swafopt.hxx>
#include <comphelper/kit.hxx>
#include <unotools/tempfile.hxx>
#include <unotest/mockhttpserver.hxx>
#include <osl/file.hxx>
#include <tools/stream.hxx>
#include <editeng/frmdiritem.hxx>
#include <editeng/svxacorr.hxx>
#include <vcl/bitmap.hxx>
#include <vcl/errinf.hxx>
#include <vcl/event.hxx>
#include <vcl/graph.hxx>
#include <editeng/langitem.hxx>
#include <vcl/scheduler.hxx>
#include <tools/stream.hxx>
#include <comphelper/processfactory.hxx>
#include <comphelper/propertysequence.hxx>
#include <comphelper/propertyvalue.hxx>
#include <comphelper/scopeguard.hxx>
#include <test/commontesttools.hxx>

#include <wrtsh.hxx>
#include <fmtanchr.hxx>
#include <fmtfollowtextflow.hxx>
#include <frameformats.hxx>
#include <docsh.hxx>
#include <IDocumentMarkAccess.hxx>
#include <edtwin.hxx>
#include <view.hxx>
#include <ndgrf.hxx>
#include <ndtxt.hxx>
#include <numrule.hxx>
#include <node.hxx>
#include <swtable.hxx>
#include <swdtflvr.hxx>
#include <unotxdoc.hxx>
#include <UndoManager.hxx>
#include <IDocumentRedlineAccess.hxx>
#include <IDocumentContentOperations.hxx>
#include <frmmgr.hxx>
#include <formatflysplit.hxx>
#include <IDocumentLayoutAccess.hxx>
#include <IDocumentLinksAdministration.hxx>
#include <rootfrm.hxx>
#include <pagefrm.hxx>
#include <sortedobjs.hxx>
#include <textboxhelper.hxx>
#include <itabenum.hxx>
#include <redline.hxx>
#include <UndoRedline.hxx>
#include <tblafmt.hxx>
#include <docmodel/theme/ColorSet.hxx>
#include <tblafmtpreview.hxx>
#include <ThemeColorChanger.hxx>
#include <docmodel/color/ComplexColor.hxx>
#include <editeng/brushitem.hxx>
#include <svx/svdograf.hxx>
#include <com/sun/star/frame/XStorable.hpp>
#include <sfx2/linkmgr.hxx>
#include <sfx2/viewfrm.hxx>
#include <tools/stream.hxx>
#include <unotools/tempfile.hxx>
#include <editeng/memberids.h>
#include <editeng/colritem.hxx>
#include <fmtcntnt.hxx>
#include <fmthdft.hxx>
#include <pagedesc.hxx>
#include <ftnidx.hxx>
#include <txtftn.hxx>
#include <swmodule.hxx>
#include <strings.hrc>

#include <map>
#include <set>

using namespace css;
using namespace ::cpo;
using namespace ::cpo::uno;

namespace
{
sal_Int32 countUnoBookmarks(const SwDoc& rDoc)
{
    const IDocumentMarkAccess* pMarkAccess = rDoc.getIDocumentMarkAccess();
    sal_Int32 nRet = 0;
    for (auto it = pMarkAccess->getAllMarksBegin(); it != pMarkAccess->getAllMarksEnd(); ++it)
    {
        if (IDocumentMarkAccess::GetType(**it) == IDocumentMarkAccess::MarkType::UNO_BOOKMARK)
            ++nRet;
    }
    return nRet;
}
}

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
            + aInstanceURL
            + "\">" + aInlineData
            + "</xforms:instance>"
              "<xforms:bind id=\"Name\" nodeset=\"/data/name\"/>"
              "</xforms:model>"
              "</office:forms><text:p/></office:text></office:body></office:document>"));
    }

    void checkImportShapeNames()
    {
        std::map<OUString, OUString> aNames;
        std::set<OUString> aGeneratedNames;
        size_t nHeaderFooterShapes = 0;
        for (sw::SpzFrameFormat* pFormat : *getSwDoc()->GetSpzFrameFormats())
        {
            if (pFormat->Which() != RES_DRAWFRMFMT)
                continue;
            const SdrObject* pObject = pFormat->FindSdrObject();
            CPPUNIT_ASSERT(pObject);
            CPPUNIT_ASSERT_EQUAL(pObject->GetName(), pFormat->GetName().toString());
            aNames.emplace(pObject->GetTitle(), pObject->GetName());
            if (pObject->GetTitle().startsWith("Unnamed"))
                CPPUNIT_ASSERT(aGeneratedNames.insert(pObject->GetName()).second);
            const SwNode* pAnchorNode = pFormat->GetAnchor().GetAnchorNode();
            if (pAnchorNode
                && (pAnchorNode->FindHeaderStartNode() || pAnchorNode->FindFooterStartNode()))
                ++nHeaderFooterShapes;
        }

        // Explicit names that arrive after unnamed shapes, and names in a shared header/footer,
        // must survive. Reserve the recursively nested group children before filling gaps.
        CPPUNIT_ASSERT_EQUAL(u"Shape1"_ustr, aNames.at(u"Explicit"_ustr));
        CPPUNIT_ASSERT_EQUAL(u"Keep exactly"_ustr, aNames.at(u"Custom"_ustr));
        CPPUNIT_ASSERT_EQUAL(u"Shape8"_ustr, aNames.at(u"Header"_ustr));
        CPPUNIT_ASSERT_EQUAL(u"Footer stays"_ustr, aNames.at(u"Footer"_ustr));
        CPPUNIT_ASSERT_EQUAL(size_t(2), nHeaderFooterShapes);
        CPPUNIT_ASSERT_EQUAL(u"Shape2"_ustr, aNames.at(u"Unnamed before"_ustr));
        const std::set<OUString> aExpectedNames
            = { u"Shape2"_ustr, u"Shape3"_ustr, u"Shape5"_ustr, u"Shape7"_ustr, u"Shape9"_ustr };
        CPPUNIT_ASSERT(std::ranges::equal(aExpectedNames, aGeneratedNames));

        const auto xGroup = getShapeByName(u"Group"_ustr);
        uno::Reference<container::XIndexAccess> xChildren(xGroup, uno::UNO_QUERY_THROW);
        uno::Reference<container::XNamed> xChild(xChildren->getByIndex(0), uno::UNO_QUERY_THROW);
        CPPUNIT_ASSERT_EQUAL(u"Shape4"_ustr, xChild->getName());
        uno::Reference<container::XIndexAccess> xNested(xChildren->getByIndex(1),
                                                      uno::UNO_QUERY_THROW);
        uno::Reference<container::XNamed> xNestedChild(xNested->getByIndex(0),
                                                      uno::UNO_QUERY_THROW);
        CPPUNIT_ASSERT_EQUAL(u"Shape6"_ustr, xNestedChild->getName());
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
        loadWithParams(aDocument.GetURL(),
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

    /// The first text node of the header (bHeader true) or the footer of rPageFormat.
    SwTextNode* getHeaderFooterTextNode(const SwFrameFormat& rPageFormat, bool bHeader)
    {
        const SwFrameFormat* pFormat = bHeader ? rPageFormat.GetHeader().GetHeaderFormat()
                                               : rPageFormat.GetFooter().GetFooterFormat();
        const SwNodeIndex* pIndex = pFormat->GetContent().GetContentIdx();
        return getSwDoc()->GetNodes()[pIndex->GetIndex() + 1]->GetTextNode();
    }

    /// Deletes all the text of the header (bHeader true) or the footer of the first page style
    /// with change tracking on.
    void deleteHeaderFooterTextWithTracking(bool bHeader)
    {
        SwDoc* pDoc = getSwDoc();
        pDoc->getIDocumentRedlineAccess().SetRedlineFlags(
            RedlineFlags::On | RedlineFlags::ShowInsert | RedlineFlags::ShowDelete);
        SwTextNode* pTextNode = getHeaderFooterTextNode(pDoc->GetPageDesc(0).GetMaster(), bHeader);
        SwPaM aPaM(*pTextNode, 0, *pTextNode, pTextNode->Len());
        pDoc->getIDocumentContentOperations().DeleteAndJoin(aPaM);
    }

    /// Counts the tracked changes of the document that have the type eType.
    size_t countRedlines(RedlineType eType)
    {
        const SwRedlineTable& rRedlines
            = getSwDoc()->getIDocumentRedlineAccess().GetRedlineTable();
        return std::count_if(rRedlines.begin(), rRedlines.end(),
                             [eType](const SwRangeRedline* pRedline) {
                                 return pRedline->GetType() == eType;
                             });
    }

    /// Makes Alice the author of tracked changes until the returned guard goes out of scope.
    [[nodiscard]] static auto setRedlineAuthorAlice()
    {
        SwModule* pModule = SwModule::get();
        pModule->SetRedlineAuthor(u"Alice"_ustr);
        return comphelper::ScopeGuard(
            [pModule] { pModule->SetRedlineAuthor(SwResId(STR_REDLINE_UNKNOWN_AUTHOR)); });
    }

    /// Moves the text of the first paragraph to the end of the last one with change tracking on,
    /// as the author Alice. The document has three paragraphs.
    void moveFirstParagraphToEndAsAlice()
    {
        SwDoc* pDoc = getSwDoc();
        auto aAuthorGuard = setRedlineAuthorAlice();
        pDoc->getIDocumentRedlineAccess().SetRedlineFlags(
            RedlineFlags::On | RedlineFlags::ShowInsert | RedlineFlags::ShowDelete);
        SwNodeIndex aFirst(pDoc->GetNodes().GetEndOfContent(), -3);
        SwTextNode* pFirst = aFirst.GetNode().GetTextNode();
        SwTextNode* pLast = pDoc->GetNodes()[aFirst.GetIndex() + 2]->GetTextNode();
        SwPaM aEnd(*pLast, pLast->Len());
        pDoc->getIDocumentContentOperations().InsertString(aEnd, u" "_ustr + pFirst->GetText());
        SwPaM aMovedFrom(*pFirst, 0, *pFirst, pFirst->Len());
        pDoc->getIDocumentContentOperations().DeleteAndJoin(aMovedFrom);
    }

    /// Whether the text of the footnote or endnote rNote has a tracked change.
    bool noteHasRedline(const SwTextFootnote& rNote)
    {
        const SwNode& rNoteStart = rNote.GetStartNode()->GetNode();
        const SwRedlineTable& rRedlines
            = getSwDoc()->getIDocumentRedlineAccess().GetRedlineTable();
        return std::any_of(rRedlines.begin(), rRedlines.end(),
                           [&rNoteStart](const SwRangeRedline* pRedline) {
                               return pRedline->Start()->GetNode().FindFootnoteStartNode()
                                      == &rNoteStart;
                           });
    }
};

CPPUNIT_TEST_FIXTURE(SwCoreDocTest, testTdf79721ImportShapeNamesFlat)
{
    createSwDoc("tdf79721-import-shape-names.fodt");
    checkImportShapeNames();
    CPPUNIT_ASSERT_EQUAL(2, getPages());
}

CPPUNIT_TEST_FIXTURE(SwCoreDocTest, testTdf79721ImportShapeNamesPackage)
{
    createSwDoc("tdf79721-import-shape-names.fodt");
    // Save unnamed objects so the package importer must run the same end-of-import pass.
    for (sw::SpzFrameFormat* pFormat : *getSwDoc()->GetSpzFrameFormats())
    {
        if (pFormat->Which() != RES_DRAWFRMFMT)
            continue;
        SdrObject* pObject = pFormat->FindSdrObject();
        if (pObject && pObject->GetTitle().startsWith("Unnamed"))
        {
            pObject->SetName(OUString());
            pFormat->SetFormatName(UIName());
        }
    }
    saveAndReload(TestFilter::ODT);
    xmlDocUniquePtr pXmlDoc = parseExport(u"content.xml"_ustr);
    assertXPathNoAttribute(pXmlDoc, "//draw:rect[svg:title='Unnamed before']", "name");
    checkImportShapeNames();
}

CPPUNIT_TEST_FIXTURE(SwCoreDocTest, testMathInsertAnchorType)
{
    // Given an empty document.
    createSwDoc();
    SwDoc* pDoc = getSwDoc();

    // When inserting an a math object.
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

namespace
{
/// The text of the name element in the default instance of an XForms model.
OUString getInstanceName(const uno::Reference<xforms::XModel>& xModel)
{
    uno::Reference<xml::dom::XNodeList> xNames
        = xModel->getDefaultInstance()->getElementsByTagName(u"name"_ustr);
    return xNames->item(0)->getFirstChild()->getNodeValue();
}

/// Types the text and then Enter into the edit window of the document.
void TypeLineWithEnter(SwDocShell& rDocShell, std::u16string_view aText)
{
    SwEditWin& rEditWin = rDocShell.GetView()->GetEditWin();
    for (sal_Unicode cChar : aText)
    {
        KeyEvent aKeyEvent(cChar, cChar == ' ' ? KEY_SPACE : 0);
        rEditWin.KeyInput(aKeyEvent);
    }
    KeyEvent aEnterEvent(0, KEY_RETURN);
    rEditWin.KeyInput(aEnterEvent);
}

/// Sets the default bullet characters and fonts of unordered lists.
void SetDefaultListBullets(const cpo::uno::Sequence<OUString>& rBullets,
                           const cpo::uno::Sequence<OUString>& rFonts)
{
    std::shared_ptr<comphelper::ConfigurationChanges> pBatch(
        comphelper::ConfigurationChanges::create());
    officecfg::Office::Common::BulletsNumbering::DefaultListBullets::set(rBullets, pBatch);
    officecfg::Office::Common::BulletsNumbering::DefaultListBulletsFonts::set(rFonts, pBatch);
    pBatch->commit();
}
}

CPPUNIT_TEST_FIXTURE(SwCoreDocTest, testAutoFormatBulletIsDefaultBullet)
{
    SvxAutoCorrect* pAutoCorrect = SvxAutoCorrCfg::Get().GetAutoCorrect();
    pAutoCorrect->GetSwFlags().bSetNumRule = true;

    // "-", "*" and "+" each start a list with the default bullet of each level, the same as the
    // Unordered List button:
    for (std::u16string_view aStart : { u"-", u"*", u"+" })
    {
        createSwDoc();
        SwDocShell* pDocShell = getSwDocShell();
        TypeLineWithEnter(*pDocShell, Concat2View(OUString::Concat(aStart) + " A"));

        SwWrtShell* pWrtShell = pDocShell->GetWrtShell();
        pWrtShell->Up(/*bSelect=*/false);
        SwTextNode* pTextNode = pWrtShell->GetCursor()->GetPointNode().GetTextNode();
        CPPUNIT_ASSERT_EQUAL(u"A"_ustr, pTextNode->GetText());
        const SwNumRule* pRule = pTextNode->GetNumRule();
        CPPUNIT_ASSERT(pRule);
        OString aMessage = "list started by " + OUString(aStart).toUtf8();
        // Without the accompanying fix in place, this test would have failed with:
        // - Expected: 8226
        // - Actual  : 8211
        // i.e. "-" gave an en dash bullet.
        CPPUNIT_ASSERT_EQUAL_MESSAGE(aMessage.getStr(), sal_UCS4(0x2022),
                                     pRule->Get(0).GetBulletChar());
        CPPUNIT_ASSERT_EQUAL_MESSAGE(aMessage.getStr(), sal_UCS4(0x25e6),
                                     pRule->Get(1).GetBulletChar());
        const std::optional<vcl::Font>& oFont = pRule->Get(0).GetBulletFont();
        CPPUNIT_ASSERT(oFont);
        CPPUNIT_ASSERT_EQUAL_MESSAGE(aMessage.getStr(), u"OpenSymbol"_ustr, oFont->GetFamilyName());
    }
    ErrorRegistry::Reset();
}

CPPUNIT_TEST_FIXTURE(SwCoreDocTest, testAutoFormatBulletFollowsDefaultBulletSetting)
{
    // Given a custom default bullet:
    const cpo::uno::Sequence<OUString> aOldBullets
        = officecfg::Office::Common::BulletsNumbering::DefaultListBullets::get();
    const cpo::uno::Sequence<OUString> aOldFonts
        = officecfg::Office::Common::BulletsNumbering::DefaultListBulletsFonts::get();
    SetDefaultListBullets({ u"■"_ustr }, { u"DejaVu Sans"_ustr });
    comphelper::ScopeGuard aConfigGuard([&] { SetDefaultListBullets(aOldBullets, aOldFonts); });
    SvxAutoCorrect* pAutoCorrect = SvxAutoCorrCfg::Get().GetAutoCorrect();
    pAutoCorrect->GetSwFlags().bSetNumRule = true;

    // When typing "- a" and Enter:
    createSwDoc();
    SwDocShell* pDocShell = getSwDocShell();
    TypeLineWithEnter(*pDocShell, u"- a");

    // Then the list uses the custom bullet:
    SwWrtShell* pWrtShell = pDocShell->GetWrtShell();
    pWrtShell->Up(/*bSelect=*/false);
    SwTextNode* pTextNode = pWrtShell->GetCursor()->GetPointNode().GetTextNode();
    const SwNumRule* pRule = pTextNode->GetNumRule();
    CPPUNIT_ASSERT(pRule);
    CPPUNIT_ASSERT_EQUAL(sal_UCS4(0x25a0), pRule->Get(0).GetBulletChar());
    const std::optional<vcl::Font>& oFont = pRule->Get(0).GetBulletFont();
    CPPUNIT_ASSERT(oFont);
    CPPUNIT_ASSERT_EQUAL(u"DejaVu Sans"_ustr, oFont->GetFamilyName());
    ErrorRegistry::Reset();
}

CPPUNIT_TEST_FIXTURE(SwCoreDocTest, testAutoFormatBulletTypedDashStaysDash)
{
    SvxAutoCorrect* pAutoCorrect = SvxAutoCorrCfg::Get().GetAutoCorrect();
    pAutoCorrect->GetSwFlags().bSetNumRule = true;

    // A typed en dash or em dash starts a list with that dash as the bullet:
    for (sal_Unicode cDash : { u'\u2013', u'\u2014' })
    {
        createSwDoc();
        SwDocShell* pDocShell = getSwDocShell();
        TypeLineWithEnter(*pDocShell, Concat2View(OUStringChar(cDash) + " a"));

        SwWrtShell* pWrtShell = pDocShell->GetWrtShell();
        pWrtShell->Up(/*bSelect=*/false);
        SwTextNode* pTextNode = pWrtShell->GetCursor()->GetPointNode().GetTextNode();
        const SwNumRule* pRule = pTextNode->GetNumRule();
        CPPUNIT_ASSERT(pRule);
        CPPUNIT_ASSERT_EQUAL(sal_UCS4(cDash), pRule->Get(0).GetBulletChar());
    }
    ErrorRegistry::Reset();
}

CPPUNIT_TEST_FIXTURE(SwCoreDocTest, testAutoFormatBulletContinuesPreviousBulletList)
{
    SvxAutoCorrect* pAutoCorrect = SvxAutoCorrCfg::Get().GetAutoCorrect();
    pAutoCorrect->GetSwFlags().bSetNumRule = true;

    // Given a paragraph in a list with a check mark bullet, followed by an empty paragraph:
    createSwDoc();
    SwDocShell* pDocShell = getSwDocShell();
    SwWrtShell* pWrtShell = pDocShell->GetWrtShell();
    pWrtShell->Insert(u"A"_ustr);
    pWrtShell->SplitNode();
    pWrtShell->SplitNode();
    pWrtShell->SttEndDoc(/*bStt=*/true);
    pWrtShell->BulletOn();
    SwTextNode* pFirstNode = pWrtShell->GetCursor()->GetPointNode().GetTextNode();
    SwNumRule* pCheckRule = pFirstNode->GetNumRule();
    CPPUNIT_ASSERT(pCheckRule);
    SwNumFormat aFormat(pCheckRule->Get(0));
    aFormat.SetBulletChar(0x2714);
    pCheckRule->Set(0, aFormat);
    pWrtShell->SttEndDoc(/*bStt=*/false);

    // When typing "- B" and Enter in the last paragraph:
    TypeLineWithEnter(*pDocShell, u"- B");

    // Then the new paragraph continues the list with the check mark bullet, the same as the
    // Unordered List button:
    pWrtShell->Up(/*bSelect=*/false);
    SwTextNode* pTextNode = pWrtShell->GetCursor()->GetPointNode().GetTextNode();
    CPPUNIT_ASSERT_EQUAL(u"B"_ustr, pTextNode->GetText());
    const SwNumRule* pRule = pTextNode->GetNumRule();
    CPPUNIT_ASSERT(pRule);
    // Without the accompanying fix in place, this test would have failed with:
    // - Expected: 10004
    // - Actual  : 8226
    // i.e. the typed bullet started a new list with the default bullet.
    CPPUNIT_ASSERT_EQUAL(sal_UCS4(0x2714), pRule->Get(0).GetBulletChar());
    CPPUNIT_ASSERT_EQUAL(pFirstNode->GetListId(), pTextNode->GetListId());
    ErrorRegistry::Reset();
}

CPPUNIT_TEST_FIXTURE(SwCoreDocTest, testBulletsOnSpacePlus)
{
    SvxAutoCorrect* pAutoCorrect = SvxAutoCorrCfg::Get().GetAutoCorrect();
    pAutoCorrect->GetSwFlags().bSetNumRule = true;
    pAutoCorrect->GetSwFlags().bSetNumRuleAfterSpace = true;

    createSwDoc();
    SwDocShell* pDocShell = getSwDocShell();
    SwWrtShell* pWrtShell = pDocShell->GetWrtShell();
    SwEditWin& rEditWin = pDocShell->GetView()->GetEditWin();
    KeyEvent aKeyEvent('+', 0);
    rEditWin.KeyInput(aKeyEvent);
    KeyEvent aKeyEvent2(' ', KEY_SPACE);
    rEditWin.KeyInput(aKeyEvent2);
    KeyEvent aKeyEvent3('a', 0);
    rEditWin.KeyInput(aKeyEvent3);
    SwTextNode* pTextNode = pWrtShell->GetCursor()->GetPointNode().GetTextNode();

    // Without the accompanying fix in place, this test would have failed with:
    // - Expected: a
    // - Actual  : + a
    // i.e. '+ ' was not converted into a bullet, unlike '- ' and '* '.
    CPPUNIT_ASSERT_EQUAL(u"a"_ustr, pTextNode->GetText());
    CPPUNIT_ASSERT(pTextNode->GetNumRule());
    ErrorRegistry::Reset();
}

CPPUNIT_TEST_FIXTURE(SwCoreDocTest, testAutoCorrectSettingsPersist)
{
    // Given a kit that has somewhere to persist user settings:
    utl::TempFileNamed aTempDir(nullptr, /*bDirectory=*/true);
    aTempDir.EnableKillingFile();
    OUString aDirUrl = aTempDir.GetURL();
    osl::Directory::create(aDirUrl + "/xcu");

    comphelper::COKit::setActive(true);
    comphelper::COKit::setUserSettingsRole(comphelper::COKit::getView(),
                                           comphelper::COKit::UserSettingsRole::Owner);
    comphelper::COKit::setUserConfigDir(aDirUrl);

    // When changing an AutoCorrect setting the way the dialog does:
    SvxAutoCorrCfg& rCfg = SvxAutoCorrCfg::Get();
    SvxSwAutoFormatFlags& rFlags = rCfg.GetAutoCorrect()->GetSwFlags();
    const bool bOrig = rFlags.bAutoCmpltCollectWords;
    comphelper::ScopeGuard aRestore([&rCfg, &rFlags, bOrig] {
        rFlags.bAutoCmpltCollectWords = bOrig;
        rCfg.SetModified();
        rCfg.Commit();
        comphelper::COKit::setUserConfigDir(OUString());
        comphelper::COKit::setUserSettingsRole(comphelper::COKit::getView(),
                                               comphelper::COKit::UserSettingsRole::Guest);
        comphelper::COKit::setActive(false);
    });
    rFlags.bAutoCmpltCollectWords = !bOrig;
    rCfg.SetModified();
    rCfg.Commit();

    // Then persisting has to capture it:
    CPPUNIT_ASSERT(comphelper::COKit::persistUserSettings());

    SvFileStream aStream(aDirUrl + "/xcu/registrymodifications.xcu", StreamMode::READ);
    OStringBuffer aBuf;
    while (!aStream.eof())
    {
        OString aLine;
        aStream.ReadLine(aLine);
        aBuf.append(aLine);
    }
    OString aContent = aBuf.makeStringAndClear();

    // Without this, the AutoCorrect settings were committed into the kit's
    // in-memory configuration only and were lost when the session ended.
    CPPUNIT_ASSERT(aContent.indexOf("/org.openoffice.Office.Writer/AutoFunction") != -1);
}

CPPUNIT_TEST_FIXTURE(SwCoreDocTest, testEmojiShortcodeIsLanguageIndependent)
{
    // Given a document whose text language is not English:
    createSwDoc();
    SwDocShell* pDocShell = getSwDocShell();
    SwWrtShell* pWrtShell = pDocShell->GetWrtShell();
    pWrtShell->SetAttrItem(SvxLanguageItem(LANGUAGE_GERMAN, RES_CHRATR_LANGUAGE));

    // When typing the international shortcode of an emoji:
    SwEditWin& rEditWin = pDocShell->GetView()->GetEditWin();
    for (sal_Unicode ch : std::u16string_view(u":rocket:"))
        rEditWin.KeyInput(KeyEvent(ch, 0));

    // Then it is replaced, the shortcodes living in the "und" replacement list
    // that AutoCorrect consults whatever the document language is.
    // Without that, this was ":rocket:", the German list only knowing :Rakete:.
    SwTextNode* pTextNode = pWrtShell->GetCursor()->GetPointNode().GetTextNode();
    CPPUNIT_ASSERT_EQUAL(u"\U0001F680"_ustr, pTextNode->GetText());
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
    uno::Reference<beans::XPropertySet> xBottom(getShapeByName(u"WithTextBox"));
    uno::Reference<beans::XPropertySet> xMiddle(getShapeByName(u"Middle"));
    uno::Reference<beans::XPropertySet> xTop(getShapeByName(u"Top"));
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
    // The shape over the text box was put one place too high and ended up over the shape that5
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

CPPUNIT_TEST_FIXTURE(SwCoreDocTest, testTextBoxInCellFollowTextFlow)
{
    // Given a table cell holding an absolutely positioned shape that has a text box:
    createSwDoc("textbox-in-cell-follow-text-flow.docx");
    SwDoc* pDoc = getSwDoc();
    sw::SpzFrameFormats& rFormats = *pDoc->GetSpzFrameFormats();
    CPPUNIT_ASSERT_EQUAL(static_cast<size_t>(2), rFormats.size());
    SwFrameFormat* pShapeFormat = nullptr;
    for (const auto& pFormat : rFormats)
    {
        if (pFormat->Which() == RES_DRAWFRMFMT)
            pShapeFormat = pFormat;
    }
    CPPUNIT_ASSERT(pShapeFormat);
    // The text box is the fly format linked to the shape format.
    const SwFrameFormat* pFlyFormat
        = SwTextBoxHelper::getOtherTextBoxFormat(pShapeFormat, RES_DRAWFRMFMT);
    CPPUNIT_ASSERT(pFlyFormat);
    CPPUNIT_ASSERT(pShapeFormat->GetFollowTextFlow().GetValue());
    // Without the accompanying fix in place, this test would have failed: the fly format kept the
    // pool default (false) while the shape format had true, so the text box was positioned
    // against the page instead of staying inside the cell that holds its shape.
    CPPUNIT_ASSERT(pFlyFormat->GetFollowTextFlow().GetValue());

    // When the flag is changed on the shape format later, the text box follows it:
    pDoc->SetAttr(SwFormatFollowTextFlow(false), *pShapeFormat);
    CPPUNIT_ASSERT(!pShapeFormat->GetFollowTextFlow().GetValue());
    CPPUNIT_ASSERT(!pFlyFormat->GetFollowTextFlow().GetValue());
    pDoc->SetAttr(SwFormatFollowTextFlow(true), *pShapeFormat);
    CPPUNIT_ASSERT(pShapeFormat->GetFollowTextFlow().GetValue());
    CPPUNIT_ASSERT(pFlyFormat->GetFollowTextFlow().GetValue());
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
    xImageProps->setPropertyValue(u"HyperLinkURL"_ustr, cpo::uno::Any(aExpected));

    // When applying a frame style on it:
    xImageProps->setPropertyValue(u"FrameStyleName"_ustr, cpo::uno::Any(u"Frame"_ustr));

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

CPPUNIT_TEST_FIXTURE(SwCoreDocTest, testConvertToTextFrameDoesNotLeaveUnoBookmarks)
{
    // Given text that will be converted to a frame:
    createSwDoc();
    SwDoc* pDoc = getSwDoc();
    // convertToTextFrame() is an import helper; import disables undo while converting text.
    sw::UndoGuard aUndoGuard(pDoc->GetIDocumentUndoRedo());
    uno::Reference<text::XTextDocument> xTextDocument(mxComponent, uno::UNO_QUERY);
    uno::Reference<text::XText> xText = xTextDocument->getText();
    uno::Reference<text::XTextCursor> xInsertCursor = xText->createTextCursor();
    xText->insertString(xInsertCursor, u"frame contents"_ustr, /*bAbsorb=*/false);
    xInsertCursor.clear();

    uno::Reference<text::XTextCursor> xStart = xText->createTextCursor();
    xStart->gotoStart(/*bExpand=*/false);
    uno::Reference<text::XTextCursor> xEnd = xText->createTextCursor();
    xEnd->gotoEnd(/*bExpand=*/false);
    uno::Reference<text::XTextConvert> xTextConvert(xText, uno::UNO_QUERY);
    CPPUNIT_ASSERT(xTextConvert.is());
    CPPUNIT_ASSERT_EQUAL(sal_Int32(0), countUnoBookmarks(*pDoc));

    // When converting the range to a frame, as DOCX frame conversion does:
    uno::Reference<text::XTextContent> xFrame = xTextConvert->convertToTextFrame(
        xStart, xEnd, uno::Sequence<beans::PropertyValue>());
    CPPUNIT_ASSERT(xFrame.is());

    // Then the temporary range owner leaves no copied UNO mark in the document:
    CPPUNIT_ASSERT_EQUAL(sal_Int32(0), countUnoBookmarks(*pDoc));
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
    uno::Reference<style::XStyleFamily> xParaStyles(getStyles(u"ParagraphStyles"_ustr));
    xParaStyles->insertByName(u"myparastyle"_ustr, cpo::uno::Any(xParaStyle));
    uno::Reference<style::XStyleFamily> xCharStyles(getStyles(u"CharacterStyles"_ustr));
    xCharStyles->insertByName(u"mycharstyle"_ustr, cpo::uno::Any(xCharStyle));
    xParaStyle->setPropertyValue(u"LinkStyle"_ustr, cpo::uno::Any(u"mycharstyle"_ustr));
    xCharStyle->setPropertyValue(u"LinkStyle"_ustr, cpo::uno::Any(u"myparastyle"_ustr));

    // When deleting the paragraph style (and only that):
    xParaStyles->removeByName(u"myparastyle"_ustr);

    // Then make sure we don't crash on save:
    uno::Reference<frame::XStorable> xStorable(mxComponent, uno::UNO_QUERY);
    cpo::uno::Sequence<beans::PropertyValue> aArgs = {
        comphelper::makePropertyValue(u"FilterName"_ustr, u"writer8"_ustr),
    };
    xStorable->storeAsURL(maTempFile.GetURL(), aArgs);
}

namespace
{
/// This selection listener calls getAnchor() on selection change, which creates UNO cursors and is
/// invoked in the middle of a bookmark deletion.
struct SelectionChangeListener : public cppu::WeakImplHelper<view::XSelectionChangeListener>
{
    uno::Reference<container::XNameAccess> m_xBookmarks;
    std::vector<uno::Reference<text::XTextRange>> m_aAnchors;

public:
    SelectionChangeListener(const uno::Reference<container::XNameAccess>& xBookmarks);
    // view::XSelectionChangeListener
    void selectionChanged(const lang::EventObject& rEvent) override;

    // lang::XEventListener
    void disposing(const lang::EventObject& rSource) override;
};
}

SelectionChangeListener::SelectionChangeListener(
    const uno::Reference<container::XNameAccess>& xBookmarks)
    : m_xBookmarks(xBookmarks)
{
}

void SelectionChangeListener::selectionChanged(const lang::EventObject& /*rEvent*/)
{
    cpo::uno::Sequence<OUString> aElementNames = m_xBookmarks->getElementNames();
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

    SwFrameFormat* pFrameFormat = getSwDoc()->FindTableFormatByName(UIName(u"Table1"_ustr));
    getSwDocShell()->GetEditShell()->SetTableName(*pFrameFormat, UIName(u""_ustr));

    saveAndReload(TestFilter::ODT);

    xmlDocUniquePtr pXmlDoc = parseExport(u"content.xml"_ustr);
    assertXPath(pXmlDoc, "//draw:object", "notify-on-update-of-ranges", u"Table3");
}

CPPUNIT_TEST_FIXTURE(SwCoreDocTest, testTableNameCollisionUpdatesChart)
{
    createSwDoc("tdf171549.fodt");

    SwFrameFormat* pFrameFormat = getSwDoc()->FindTableFormatByName(UIName(u"Table1"_ustr));
    getSwDocShell()->GetEditShell()->SetTableName(*pFrameFormat, UIName(u"Table2"_ustr));

    saveAndReload(TestFilter::ODT);

    xmlDocUniquePtr pXmlDoc = parseExport(u"content.xml"_ustr);
    assertXPath(pXmlDoc, "//draw:object", "notify-on-update-of-ranges", u"Table3");
}

CPPUNIT_TEST_FIXTURE(SwCoreDocTest, testTableNameUpdatePropagatedToFormulas)
{
    createSwDoc("tdf83196.fodt");

    SwFrameFormat* pFrameFormat = getSwDoc()->FindTableFormatByName(UIName(u"Table1"_ustr));
    getSwDocShell()->GetEditShell()->SetTableName(*pFrameFormat, UIName(u"NewTableName"_ustr));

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
    auto getFormula = [&] {
        uno::Reference<text::XTextTablesSupplier> xSupplier(mxComponent, uno::UNO_QUERY);
        uno::Reference<text::XTextTable> xTable(
            xSupplier->getTextTables()->getByName(u"Table2"_ustr), uno::UNO_QUERY);
        return xTable->getCellByName(u"A1"_ustr)->getFormula();
    };

    SwWrtShell* pWrtShell = getSwDocShell()->GetWrtShell();
    SwFrameFormat* pFrameFormat = getSwDoc()->FindTableFormatByName(UIName(u"Table1"_ustr));

    pWrtShell->SetTableName(*pFrameFormat, UIName(u"Table1"_ustr));
    bool bCreatedUndoAction = pWrtShell->GetLastUndoInfo(nullptr, nullptr);
    CPPUNIT_ASSERT_MESSAGE("Renaming Table1 to Table1 should have no effect", !bCreatedUndoAction);

    pWrtShell->SetTableName(*pFrameFormat, UIName(u"Table100"_ustr));
    CPPUNIT_ASSERT_MESSAGE("Table1 name should be updated to Table100",
                           pFrameFormat->HasName(u"Table100"));
    CPPUNIT_ASSERT_EQUAL(u"<Table100.A1>"_ustr, getFormula());

    pWrtShell->Undo();
    CPPUNIT_ASSERT_MESSAGE("Table100 name should revert to Table1 after Undo",
                           pFrameFormat->HasName(u"Table1"));
    CPPUNIT_ASSERT_EQUAL(u"<Table1.A1>"_ustr, getFormula());

    pWrtShell->Redo();
    CPPUNIT_ASSERT_MESSAGE("Table1 name should change to Table100 after Redo",
                           pFrameFormat->HasName(u"Table100"));
    CPPUNIT_ASSERT_EQUAL(u"<Table100.A1>"_ustr, getFormula());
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
    // Don't use createSwDoc(), UnoApiTest::loadWithParams() would dispose the first document.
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
    cpo::uno::Sequence<beans::PropertyValue> aArgs = {
        comphelper::makePropertyValue(u"Color.Color"_ustr, static_cast<sal_Int32>(COL_BLACK)),
    };
    dispatchCommand(mxComponent, u".uno:Color"_ustr, aArgs);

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

CPPUNIT_TEST_FIXTURE(SwCoreDocTest, testTableStyleFollowsDocumentTheme)
{
    // A table with the built-in "Grid Table 4 Accent 1", whose colors are theme colors, in a
    // new document.
    createSwDoc();
    SwDoc* pDoc = getSwDoc();
    SwWrtShell* pWrtShell = getSwDocShell()->GetWrtShell();
    const TableStyleName aStyleName(u"Grid Table 4 Accent 1"_ustr);
    SwInsertTableOptions aOptions(SwInsertTableFlags::DefaultBorder, 0);
    const SwTable& rTable = pWrtShell->InsertTable(aOptions, /*nRows=*/2, /*nCols=*/2);
    SwTable& rMutableTable = rTable.GetTableNode()->GetTable();
    SwTableStyleSettings aSettings;
    aSettings.m_bUseFirstRowStyle = true;
    rMutableTable.SetTableStyleName(aStyleName);
    rMutableTable.SetTableStyleSettings(aSettings);
    pDoc->ApplyTableStyleLive(*rTable.GetTableNode(), /*bResetCellFormatting=*/true);

    // The header takes the fill and text color the document's own theme has for accent 1 and
    // the first light color, not the values the catalog was made with.
    const model::ColorSet& rTheme = sw::GetDocumentThemeColors(*pDoc);
    const Color aAccent1 = rTheme.getColor(model::ThemeColorType::Accent1);
    CPPUNIT_ASSERT(aAccent1 != Color(0x4472C4));
    const SwTableBox* pHeaderBox = rMutableTable.GetTabLines()[0]->GetTabBoxes()[0];
    CPPUNIT_ASSERT_EQUAL(aAccent1,
                         pHeaderBox->GetFrameFormat()->GetAttrSet().Get(RES_BACKGROUND).GetColor());
    const SwTextNode* pHeaderNode = pDoc->GetNodes()[pHeaderBox->GetSttIdx() + 1]->GetTextNode();
    CPPUNIT_ASSERT(pHeaderNode);
    CPPUNIT_ASSERT_EQUAL(rTheme.getColor(model::ThemeColorType::Light1),
                         pHeaderNode->GetSwAttrSet().Get(RES_CHRATR_COLOR).GetValue());

    // A body cell shaded by hand keeps its own color through everything that follows.
    SwTableBox* pBodyBox = rMutableTable.GetTabLines()[1]->GetTabBoxes()[0];
    pBodyBox->ClaimFrameFormat()->SetFormatAttr(SvxBrushItem(COL_LIGHTGREEN, RES_BACKGROUND));

    // Changing the theme's accent 1 recolors the header at once.
    auto pNewTheme = std::make_shared<model::ColorSet>(rTheme);
    pNewTheme->add(model::ThemeColorType::Accent1, Color(0x123456));
    sw::ThemeColorChanger aChanger(getSwDocShell());
    aChanger.apply(pNewTheme);
    CPPUNIT_ASSERT_EQUAL(Color(0x123456),
                         pHeaderBox->GetFrameFormat()->GetAttrSet().Get(RES_BACKGROUND).GetColor());
    CPPUNIT_ASSERT_EQUAL(COL_LIGHTGREEN,
                         pBodyBox->GetFrameFormat()->GetAttrSet().Get(RES_BACKGROUND).GetColor());

    // Undo of the theme change gives the header the old accent 1 back, and redo the new one.
    pWrtShell->Undo();
    CPPUNIT_ASSERT_EQUAL(aAccent1,
                         pHeaderBox->GetFrameFormat()->GetAttrSet().Get(RES_BACKGROUND).GetColor());
    pWrtShell->Redo();
    CPPUNIT_ASSERT_EQUAL(Color(0x123456),
                         pHeaderBox->GetFrameFormat()->GetAttrSet().Get(RES_BACKGROUND).GetColor());
    CPPUNIT_ASSERT_EQUAL(COL_LIGHTGREEN,
                         pBodyBox->GetFrameFormat()->GetAttrSet().Get(RES_BACKGROUND).GetColor());

    // The gallery preview of the style is rendered with the same theme.
    const OString aPreview = sw::CreateTableStylePreviewDataUri(
        *pDoc->GetTableStyles().FindAutoFormat(aStyleName), aSettings, /*bIsPageDark=*/false,
        &sw::GetDocumentThemeColors(*pDoc));
    CPPUNIT_ASSERT(aPreview.startsWith("data:image/png;base64,"));
}

CPPUNIT_TEST_FIXTURE(SwCoreDocTest, testBuiltInWordTableStyleCatalog)
{
    // Given a new document in a profile with no autotbl.fmt of its own, which is the
    // situation inside a coolwsd kit's jail:
    createSwDoc();
    SwDoc* pDoc = getSwDoc();

    // Then the table style catalog offers Word's built-in styles next to the default one.
    const SwTableAutoFormatTable& rStyles = pDoc->GetTableStyles();
    // 246 named styles from the embedded catalog plus the default style built in code.
    CPPUNIT_ASSERT_EQUAL(static_cast<size_t>(247), rStyles.size());

    CPPUNIT_ASSERT(rStyles.FindAutoFormat(TableStyleName(u"Plain Table 1"_ustr)));
    CPPUNIT_ASSERT(rStyles.FindAutoFormat(TableStyleName(u"Light Shading Accent 1"_ustr)));
    CPPUNIT_ASSERT(rStyles.FindAutoFormat(TableStyleName(u"List Table 7 Colorful Accent 6"_ustr)));

    // A catalog name is shown composed from its translated parts, which in the English UI
    // gives the name itself back, and the shown name finds the style again. A name that is
    // not from the catalog is shown as it is.
    for (const OUString& rName : { u"Grid Table 4 Accent 1"_ustr, u"Grid Table Light"_ustr,
                                   u"List Table 7 Colorful Accent 6"_ustr, u"Table 3D effects 1"_ustr,
                                   u"Plain Table 1"_ustr })
    {
        CPPUNIT_ASSERT_EQUAL(rName, SwTableAutoFormat::GetUIName(TableStyleName(rName)).toString());
        const SwTableAutoFormat* pByUIName = rStyles.FindAutoFormatByUIName(UIName(rName));
        CPPUNIT_ASSERT(pByUIName);
        CPPUNIT_ASSERT_EQUAL(rName, pByUIName->GetName().toString());
    }
    // The gallery shows the current generation of the catalog in three sections, and the
    // older generations only on demand: they stay in the catalog for files that use them
    // but are hidden. The catalog's bare base style is not imported at all.
    using CatalogGroup = SwTableAutoFormat::CatalogGroup;
    const struct { OUString aName; CatalogGroup eGroup; bool bHidden; } aExpected[] = {
        { u"Plain Table 1"_ustr, CatalogGroup::Plain, false },
        { u"Table Grid"_ustr, CatalogGroup::Plain, false },
        { u"Grid Table Light"_ustr, CatalogGroup::Plain, false },
        { u"Grid Table 4 Accent 1"_ustr, CatalogGroup::Grid, false },
        { u"List Table 7 Colorful Accent 6"_ustr, CatalogGroup::List, false },
        { u"Light Shading Accent 1"_ustr, CatalogGroup::None, true },
        { u"Table Classic 1"_ustr, CatalogGroup::None, true },
    };
    for (const auto& rExpected : aExpected)
    {
        const SwTableAutoFormat* pStyle = rStyles.FindAutoFormat(TableStyleName(rExpected.aName));
        CPPUNIT_ASSERT_MESSAGE(OUStringToOString(rExpected.aName, RTL_TEXTENCODING_UTF8).getStr(),
                               pStyle);
        CPPUNIT_ASSERT_EQUAL(static_cast<int>(rExpected.eGroup),
                             static_cast<int>(pStyle->GetCatalogGroup()));
        CPPUNIT_ASSERT_EQUAL(rExpected.bHidden, pStyle->IsHidden());
    }
    const TableStyleName aUserName(u"My Table"_ustr);
    CPPUNIT_ASSERT_EQUAL(static_cast<int>(CatalogGroup::None),
                         static_cast<int>(SwTableAutoFormat::GetCatalogGroup(aUserName)));

    CPPUNIT_ASSERT_EQUAL(u"My Table"_ustr,
                         SwTableAutoFormat::GetUIName(TableStyleName(u"My Table"_ustr)).toString());
    CPPUNIT_ASSERT_EQUAL(u"Grid Table 4 Accent 1 Wide"_ustr,
                         SwTableAutoFormat::GetUIName(TableStyleName(u"Grid Table 4 Accent 1 Wide"_ustr))
                             .toString());
    CPPUNIT_ASSERT_EQUAL(u"Grid Table Accent 1"_ustr,
                         SwTableAutoFormat::GetUIName(TableStyleName(u"Grid Table Accent 1"_ustr))
                             .toString());

    // And the colors resolve against the stock Office theme, so a first-row header cell of
    // "Grid Table 4 Accent 1" is filled with the theme's accent1 blue, not with whatever
    // theme the document the catalog was extracted from happened to use.
    const SwTableAutoFormat* pGridTable4
        = rStyles.FindAutoFormat(TableStyleName(u"Grid Table 4 Accent 1"_ustr));
    CPPUNIT_ASSERT(pGridTable4);
    const sal_uInt8 nHeaderCorner
        = static_cast<sal_uInt8>(SwTableAutoFormat::RowColRole::First) * SwTableAutoFormat::nRoleCount
          + static_cast<sal_uInt8>(SwTableAutoFormat::RowColRole::First);
    const Color aHeaderFill = pGridTable4->GetBoxFormat(nHeaderCorner).GetProps().GetBackground().GetColor();
    CPPUNIT_ASSERT_EQUAL(Color(0x4472C4), aHeaderFill);

    // A banded body cell of the same style is a light tint of that blue: the tinted literal
    // was recomputed from the stock theme as well, not left at the source document's pink.
    const sal_uInt8 nBandCell
        = static_cast<sal_uInt8>(SwTableAutoFormat::RowColRole::BandA) * SwTableAutoFormat::nRoleCount
          + static_cast<sal_uInt8>(SwTableAutoFormat::RowColRole::BandA);
    const Color aBandFill = pGridTable4->GetBoxFormat(nBandCell).GetProps().GetBackground().GetColor();
    CPPUNIT_ASSERT(aBandFill != COL_TRANSPARENT);
    CPPUNIT_ASSERT(aBandFill != Color(0xFADBDB));
    CPPUNIT_ASSERT(aBandFill.GetBlue() > aBandFill.GetRed());
    CPPUNIT_ASSERT(aBandFill.GetLuminance() > aHeaderFill.GetLuminance());

    // The catalog's colors are theme colors: the header fill is the theme's accent 1, the
    // band a tint of it and the header text the theme's first light color. The style keeps
    // those references next to the resolved values, so it can follow a document theme.
    const model::ComplexColor& rHeaderFill
        = pGridTable4->GetBoxFormat(nHeaderCorner).GetProps().GetBackground().getComplexColor();
    CPPUNIT_ASSERT_EQUAL(int(model::ThemeColorType::Accent1), int(rHeaderFill.getThemeColorType()));
    CPPUNIT_ASSERT(rHeaderFill.getTransformations().empty());
    const model::ComplexColor& rBandFill
        = pGridTable4->GetBoxFormat(nBandCell).GetProps().GetBackground().getComplexColor();
    CPPUNIT_ASSERT_EQUAL(int(model::ThemeColorType::Accent1), int(rBandFill.getThemeColorType()));
    CPPUNIT_ASSERT(!rBandFill.getTransformations().empty());
    CPPUNIT_ASSERT_EQUAL(int(model::TransformationType::Tint),
                         int(rBandFill.getTransformations()[0].meType));
    CPPUNIT_ASSERT_EQUAL(int(model::ThemeColorType::Light1),
                         int(pGridTable4->GetBoxFormat(nHeaderCorner).GetProps().GetColor()
                                 .getComplexColor().getThemeColorType()));

    // A converted style defines only what the document's style did: the header text color,
    // not a font. Asking for the defined text attributes must give exactly that, while the
    // full set still carries the constructed default font for the old bake.
    const SwAutoFormatProps& rHeaderProps = pGridTable4->GetBoxFormat(nHeaderCorner).GetProps();
    CPPUNIT_ASSERT(rHeaderProps.IsDefined(AutoFormatItem::Color));
    CPPUNIT_ASSERT(!rHeaderProps.IsDefined(AutoFormatItem::Font));
    CPPUNIT_ASSERT(!rHeaderProps.IsDefined(AutoFormatItem::Height));

    SfxItemSet aDefinedSet(SfxItemSet::makeFixedSfxItemSet<RES_CHRATR_BEGIN, RES_PARATR_LIST_END - 1>(pDoc->GetAttrPool()));
    pGridTable4->UpdateToSet(nHeaderCorner, false, false, aDefinedSet,
                             SwTableAutoFormatUpdateFlags::Char | SwTableAutoFormatUpdateFlags::DefinedOnly, nullptr);
    CPPUNIT_ASSERT_EQUAL(SfxItemState::SET, aDefinedSet.GetItemState(RES_CHRATR_COLOR, false));
    CPPUNIT_ASSERT_EQUAL(SfxItemState::DEFAULT, aDefinedSet.GetItemState(RES_CHRATR_FONT, false));
    CPPUNIT_ASSERT_EQUAL(SfxItemState::DEFAULT, aDefinedSet.GetItemState(RES_CHRATR_FONTSIZE, false));

    SfxItemSet aFullSet(SfxItemSet::makeFixedSfxItemSet<RES_CHRATR_BEGIN, RES_PARATR_LIST_END - 1>(pDoc->GetAttrPool()));
    pGridTable4->UpdateToSet(nHeaderCorner, false, false, aFullSet, SwTableAutoFormatUpdateFlags::Char, nullptr);
    CPPUNIT_ASSERT_EQUAL(SfxItemState::SET, aFullSet.GetItemState(RES_CHRATR_FONT, false));
}

CPPUNIT_TEST_FIXTURE(SwCoreDocTest, testExternalDatabaseFormLoadsOnlyAfterLinkUpdateAllowed)
{
    // Given a document whose form names its database by connection URL, loaded without link
    // updates:
    uno::Sequence<beans::PropertyValue> aParams = {
        comphelper::makePropertyValue(u"UpdateDocMode"_ustr,
                                      sal_Int16(document::UpdateDocMode::NO_UPDATE)),
    };
    loadWithParams(createFileURL(u"external-database-form.fodt"), aParams);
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
    CPPUNIT_ASSERT_EQUAL(sal_Int32(0),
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
    utl::TempFileNamed aDocument(u"", true, u".odt");
    aDocument.EnableKillingFile();
    uno::Reference<frame::XStorable> xStorable(mxComponent, uno::UNO_QUERY);
    xStorable->storeToURL(aDocument.GetURL(),
                          { comphelper::makePropertyValue(u"FilterName"_ustr, u"writer8"_ustr) });

    // When the document is loaded with links updated without asking:
    uno::Sequence<beans::PropertyValue> aParams = {
        comphelper::makePropertyValue(u"UpdateDocMode"_ustr,
                                      sal_Int16(document::UpdateDocMode::QUIET_UPDATE)),
    };
    loadWithParams(aDocument.GetURL(), aParams);

    // Then the instance holds the data of the file it names, and nothing waits for the user:
    uno::Reference<xforms::XFormsSupplier> xFormsSupplier(mxComponent, uno::UNO_QUERY);
    uno::Reference<xforms::XModel> xModel(xFormsSupplier->getXForms()->getByName(u"Model"_ustr),
                                          uno::UNO_QUERY);
    CPPUNIT_ASSERT_EQUAL(u"loaded"_ustr, getInstanceName(xModel));
    CPPUNIT_ASSERT(!getSwDocShell()->HasDeferredLinkLoads());
}

CPPUNIT_TEST_FIXTURE(SwCoreDocTest, testLocalDocumentSendsXFormsSubmission) {
    // Given a document from a local file, with a button that sends an XForms submission (to an ftp
    // URL, which the submission does not support, so that an attempt fails):
    createSwDoc("xforms-submission.fodt");
    uno::Reference<drawing::XDrawPageSupplier> const pages(mxComponent, uno::UNO_QUERY_THROW);
    uno::Reference<drawing::XControlShape> const shape(
        pages->getDrawPage()->getByIndex(0), uno::UNO_QUERY_THROW);
    uno::Reference<frame::XModel> const model(mxComponent, uno::UNO_QUERY_THROW);
    uno::Reference<view::XControlAccess> const access(
        model->getCurrentController(), uno::UNO_QUERY_THROW);
    uno::Reference<form::submission::XSubmission> const button(
        access->getControl(shape->getControl()), uno::UNO_QUERY_THROW);

    // When pressing the button, then it attempts the submission:
    CPPUNIT_ASSERT_THROW(button->submit(), lang::WrappedTargetException);
}

CPPUNIT_TEST_FIXTURE(SwCoreDocTest, testRemoteDocumentSendsNoXFormsSubmission) {
    // Given a document from a remote server, with a button that sends an XForms submission (to an
    // ftp URL, which the submission does not support, so that an attempt fails):
    loadWithParams(
        createFileURL(u"xforms-submission.fodt"),
        comphelper::InitPropertySequence({ { u"RemoteDocument"_ustr, uno::Any(true) } }));
    uno::Reference<drawing::XDrawPageSupplier> const pages(mxComponent, uno::UNO_QUERY_THROW);
    uno::Reference<drawing::XControlShape> const shape(
        pages->getDrawPage()->getByIndex(0), uno::UNO_QUERY_THROW);
    uno::Reference<frame::XModel> const model(mxComponent, uno::UNO_QUERY_THROW);
    uno::Reference<view::XControlAccess> const access(
        model->getCurrentController(), uno::UNO_QUERY_THROW);
    uno::Reference<form::submission::XSubmission> const button(
        access->getControl(shape->getControl()), uno::UNO_QUERY_THROW);

    // When pressing the button, then it does not attempt the submission:
    button->submit();
}

CPPUNIT_TEST_FIXTURE(SwCoreDocTest, testLocalDocumentSendsFormSubmission) {
    test::MockHttpServer server(2141, [](test::MockHttpServer::Request const &) {
        return test::MockHttpServer::Response{ 404, "Not Found", "text/plain", "" };
    });
    CPPUNIT_ASSERT(server.start());
    // The request goes through the HTTP content provider, which the test's UCB does not have on its
    // own:
    auto const context = comphelper::getProcessComponentContext();
    uno::Reference<ucb::XContentProvider> const provider(
        context->getServiceManager()->createInstanceWithContext(
            u"com.sun.star.ucb.WebDAVContentProvider"_ustr, context),
        uno::UNO_QUERY_THROW);
    ucb::UniversalContentBroker::create(context)->registerContentProvider(
        provider, u"http"_ustr, true);
    comphelper::ScopeGuard const restore([&context, &provider] {
        ucb::UniversalContentBroker::create(context)->deregisterContentProvider(
            provider, u"http"_ustr);
    });
    // Given a document from a local file, with a button that submits its form to a server:
    createSwDoc("form-submission.fodt");
    uno::Reference<drawing::XDrawPageSupplier> const pages(mxComponent, uno::UNO_QUERY_THROW);
    uno::Reference<drawing::XControlShape> const shape(
        pages->getDrawPage()->getByIndex(0), uno::UNO_QUERY_THROW);
    uno::Reference<form::XFormsSupplier> const forms(pages->getDrawPage(), uno::UNO_QUERY_THROW);
    uno::Reference<beans::XPropertySet> const form(
        forms->getForms()->getByName(u"Form"_ustr), uno::UNO_QUERY_THROW);
    form->setPropertyValue(u"TargetURL"_ustr, uno::Any(server.getUrl(u"/submit")));
    uno::Reference<frame::XModel> const model(mxComponent, uno::UNO_QUERY_THROW);
    uno::Reference<view::XControlAccess> const access(
        model->getCurrentController(), uno::UNO_QUERY_THROW);
    // When pressing the button:
    uno::Reference<form::submission::XSubmission> const button(
        access->getControl(shape->getControl()), uno::UNO_QUERY_THROW);
    button->submit();
    Scheduler::ProcessEventsToIdle();
    // Then the form is sent to the server:
    CPPUNIT_ASSERT(!server.getRequests().empty());
}

CPPUNIT_TEST_FIXTURE(SwCoreDocTest, testRemoteDocumentSendsNoFormSubmission) {
    test::MockHttpServer server(2142, [](test::MockHttpServer::Request const &) {
        return test::MockHttpServer::Response{ 404, "Not Found", "text/plain", "" };
    });
    CPPUNIT_ASSERT(server.start());
    // The request goes through the HTTP content provider, which the test's UCB does not have on its
    // own:
    auto const context = comphelper::getProcessComponentContext();
    uno::Reference<ucb::XContentProvider> const provider(
        context->getServiceManager()->createInstanceWithContext(
            u"com.sun.star.ucb.WebDAVContentProvider"_ustr, context),
        uno::UNO_QUERY_THROW);
    ucb::UniversalContentBroker::create(context)->registerContentProvider(
        provider, u"http"_ustr, true);
    comphelper::ScopeGuard const restore([&context, &provider] {
        ucb::UniversalContentBroker::create(context)->deregisterContentProvider(
            provider, u"http"_ustr);
    });
    // Given a document from a remote server, with a button that submits its form to a server:
    loadWithParams(
        createFileURL(u"form-submission.fodt"),
        comphelper::InitPropertySequence({ { u"RemoteDocument"_ustr, uno::Any(true) } }));
    uno::Reference<drawing::XDrawPageSupplier> const pages(mxComponent, uno::UNO_QUERY_THROW);
    uno::Reference<drawing::XControlShape> const shape(
        pages->getDrawPage()->getByIndex(0), uno::UNO_QUERY_THROW);
    uno::Reference<form::XFormsSupplier> const forms(pages->getDrawPage(), uno::UNO_QUERY_THROW);
    uno::Reference<beans::XPropertySet> const form(
        forms->getForms()->getByName(u"Form"_ustr), uno::UNO_QUERY_THROW);
    form->setPropertyValue(u"TargetURL"_ustr, uno::Any(server.getUrl(u"/submit")));
    uno::Reference<frame::XModel> const model(mxComponent, uno::UNO_QUERY_THROW);
    uno::Reference<view::XControlAccess> const access(
        model->getCurrentController(), uno::UNO_QUERY_THROW);
    // When pressing the button:
    uno::Reference<form::submission::XSubmission> const button(
        access->getControl(shape->getControl()), uno::UNO_QUERY_THROW);
    button->submit();
    Scheduler::ProcessEventsToIdle();
    // Then nothing is sent to the server:
    CPPUNIT_ASSERT_EQUAL(std::size_t(0), server.getRequests().size());
}

CPPUNIT_TEST_FIXTURE(SwCoreDocTest, testLocalDocumentOpensButtonURLInItsFrame) {
    test::MockHttpServer server(2143, [](test::MockHttpServer::Request const &) {
        return test::MockHttpServer::Response{ 404, "Not Found", "text/plain", "" };
    });
    CPPUNIT_ASSERT(server.start());
    // The request goes through the HTTP content provider, which the test's UCB does not have on its
    // own:
    auto const context = comphelper::getProcessComponentContext();
    uno::Reference<ucb::XContentProvider> const provider(
        context->getServiceManager()->createInstanceWithContext(
            u"com.sun.star.ucb.WebDAVContentProvider"_ustr, context),
        uno::UNO_QUERY_THROW);
    ucb::UniversalContentBroker::create(context)->registerContentProvider(
        provider, u"http"_ustr, true);
    comphelper::ScopeGuard const restore([&context, &provider] {
        ucb::UniversalContentBroker::create(context)->deregisterContentProvider(
            provider, u"http"_ustr);
    });
    // Given a document from a local file, with a button that opens a URL in the document's own
    // frame:
    createSwDoc("form-submission.fodt");
    uno::Reference<drawing::XDrawPageSupplier> const pages(mxComponent, uno::UNO_QUERY_THROW);
    uno::Reference<drawing::XControlShape> const shape(
        pages->getDrawPage()->getByIndex(0), uno::UNO_QUERY_THROW);
    uno::Reference<beans::XPropertySet> const buttonModel(
        shape->getControl(), uno::UNO_QUERY_THROW);
    buttonModel->setPropertyValue(u"ButtonType"_ustr, uno::Any(form::FormButtonType_URL));
    buttonModel->setPropertyValue(u"TargetURL"_ustr, uno::Any(server.getUrl(u"/page")));
    buttonModel->setPropertyValue(u"DispatchURLInternal"_ustr, uno::Any(true));
    uno::Reference<frame::XModel> const model(mxComponent, uno::UNO_QUERY_THROW);
    uno::Reference<view::XControlAccess> const access(
        model->getCurrentController(), uno::UNO_QUERY_THROW);
    // When pressing the button:
    uno::Reference<awt::XActionListener> const button(
        access->getControl(shape->getControl()), uno::UNO_QUERY_THROW);
    button->actionPerformed(awt::ActionEvent());
    Scheduler::ProcessEventsToIdle();
    // Then the URL is requested:
    CPPUNIT_ASSERT(!server.getRequests().empty());
}

CPPUNIT_TEST_FIXTURE(SwCoreDocTest, testRemoteDocumentOpensNoButtonURLInItsFrame) {
    test::MockHttpServer server(2144, [](test::MockHttpServer::Request const &) {
        return test::MockHttpServer::Response{ 404, "Not Found", "text/plain", "" };
    });
    CPPUNIT_ASSERT(server.start());
    // The request goes through the HTTP content provider, which the test's UCB does not have on its
    // own:
    auto const context = comphelper::getProcessComponentContext();
    uno::Reference<ucb::XContentProvider> const provider(
        context->getServiceManager()->createInstanceWithContext(
            u"com.sun.star.ucb.WebDAVContentProvider"_ustr, context),
        uno::UNO_QUERY_THROW);
    ucb::UniversalContentBroker::create(context)->registerContentProvider(
        provider, u"http"_ustr, true);
    comphelper::ScopeGuard const restore([&context, &provider] {
        ucb::UniversalContentBroker::create(context)->deregisterContentProvider(
            provider, u"http"_ustr);
    });
    // Given a document from a remote server, with a button that opens a URL in the document's own
    // frame:
    loadWithParams(
        createFileURL(u"form-submission.fodt"),
        comphelper::InitPropertySequence({ { u"RemoteDocument"_ustr, uno::Any(true) } }));
    uno::Reference<drawing::XDrawPageSupplier> const pages(mxComponent, uno::UNO_QUERY_THROW);
    uno::Reference<drawing::XControlShape> const shape(
        pages->getDrawPage()->getByIndex(0), uno::UNO_QUERY_THROW);
    uno::Reference<beans::XPropertySet> const buttonModel(
        shape->getControl(), uno::UNO_QUERY_THROW);
    buttonModel->setPropertyValue(u"ButtonType"_ustr, uno::Any(form::FormButtonType_URL));
    buttonModel->setPropertyValue(u"TargetURL"_ustr, uno::Any(server.getUrl(u"/page")));
    buttonModel->setPropertyValue(u"DispatchURLInternal"_ustr, uno::Any(true));
    uno::Reference<frame::XModel> const model(mxComponent, uno::UNO_QUERY_THROW);
    uno::Reference<view::XControlAccess> const access(
        model->getCurrentController(), uno::UNO_QUERY_THROW);
    // When pressing the button:
    uno::Reference<awt::XActionListener> const button(
        access->getControl(shape->getControl()), uno::UNO_QUERY_THROW);
    button->actionPerformed(awt::ActionEvent());
    Scheduler::ProcessEventsToIdle();
    // Then the URL is not requested:
    CPPUNIT_ASSERT_EQUAL(std::size_t(0), server.getRequests().size());
}

CPPUNIT_TEST_FIXTURE(SwCoreDocTest, testLocalDocumentOpensButtonURLAsHyperlink) {
    test::MockHttpServer server(2145, [](test::MockHttpServer::Request const &) {
        return test::MockHttpServer::Response{ 404, "Not Found", "text/plain", "" };
    });
    CPPUNIT_ASSERT(server.start());
    // The request goes through the HTTP content provider, which the test's UCB does not have on its
    // own:
    auto const context = comphelper::getProcessComponentContext();
    uno::Reference<ucb::XContentProvider> const provider(
        context->getServiceManager()->createInstanceWithContext(
            u"com.sun.star.ucb.WebDAVContentProvider"_ustr, context),
        uno::UNO_QUERY_THROW);
    ucb::UniversalContentBroker::create(context)->registerContentProvider(
        provider, u"http"_ustr, true);
    comphelper::ScopeGuard const restore([&context, &provider] {
        ucb::UniversalContentBroker::create(context)->deregisterContentProvider(
            provider, u"http"_ustr);
    });
    // Given a document from a local file, with a button that opens a document URL as a hyperlink:
    createSwDoc("form-submission.fodt");
    uno::Reference<drawing::XDrawPageSupplier> const pages(mxComponent, uno::UNO_QUERY_THROW);
    uno::Reference<drawing::XControlShape> const shape(
        pages->getDrawPage()->getByIndex(0), uno::UNO_QUERY_THROW);
    uno::Reference<beans::XPropertySet> const buttonModel(
        shape->getControl(), uno::UNO_QUERY_THROW);
    buttonModel->setPropertyValue(u"ButtonType"_ustr, uno::Any(form::FormButtonType_URL));
    buttonModel->setPropertyValue(u"TargetURL"_ustr, uno::Any(server.getUrl(u"/page.odt")));
    uno::Reference<frame::XModel> const model(mxComponent, uno::UNO_QUERY_THROW);
    uno::Reference<view::XControlAccess> const access(
        model->getCurrentController(), uno::UNO_QUERY_THROW);
    // When pressing the button:
    uno::Reference<awt::XActionListener> const button(
        access->getControl(shape->getControl()), uno::UNO_QUERY_THROW);
    button->actionPerformed(awt::ActionEvent());
    Scheduler::ProcessEventsToIdle();
    // Then the URL is requested:
    CPPUNIT_ASSERT(!server.getRequests().empty());
}

CPPUNIT_TEST_FIXTURE(SwCoreDocTest, testRemoteDocumentOpensNoButtonURLAsHyperlink) {
    test::MockHttpServer server(2146, [](test::MockHttpServer::Request const &) {
        return test::MockHttpServer::Response{ 404, "Not Found", "text/plain", "" };
    });
    CPPUNIT_ASSERT(server.start());
    // The request goes through the HTTP content provider, which the test's UCB does not have on its
    // own:
    auto const context = comphelper::getProcessComponentContext();
    uno::Reference<ucb::XContentProvider> const provider(
        context->getServiceManager()->createInstanceWithContext(
            u"com.sun.star.ucb.WebDAVContentProvider"_ustr, context),
        uno::UNO_QUERY_THROW);
    ucb::UniversalContentBroker::create(context)->registerContentProvider(
        provider, u"http"_ustr, true);
    comphelper::ScopeGuard const restore([&context, &provider] {
        ucb::UniversalContentBroker::create(context)->deregisterContentProvider(
            provider, u"http"_ustr);
    });
    // Given a document from a remote server, with a button that opens a document URL of the server
    // as a hyperlink:
    loadWithParams(
        createFileURL(u"form-submission.fodt"),
        comphelper::InitPropertySequence(
            { { u"RemoteDocument"_ustr, uno::Any(true) },
              { u"RemoteOrigin"_ustr, uno::Any(u"http://127.0.0.1:2146"_ustr) } }));
    uno::Reference<drawing::XDrawPageSupplier> const pages(mxComponent, uno::UNO_QUERY_THROW);
    uno::Reference<drawing::XControlShape> const shape(
        pages->getDrawPage()->getByIndex(0), uno::UNO_QUERY_THROW);
    uno::Reference<beans::XPropertySet> const buttonModel(
        shape->getControl(), uno::UNO_QUERY_THROW);
    buttonModel->setPropertyValue(u"ButtonType"_ustr, uno::Any(form::FormButtonType_URL));
    buttonModel->setPropertyValue(u"TargetURL"_ustr, uno::Any(server.getUrl(u"/page.odt")));
    uno::Reference<frame::XModel> const model(mxComponent, uno::UNO_QUERY_THROW);
    uno::Reference<view::XControlAccess> const access(
        model->getCurrentController(), uno::UNO_QUERY_THROW);
    // When pressing the button:
    uno::Reference<awt::XActionListener> const button(
        access->getControl(shape->getControl()), uno::UNO_QUERY_THROW);
    button->actionPerformed(awt::ActionEvent());
    Scheduler::ProcessEventsToIdle();
    // Then the URL is not requested:
    CPPUNIT_ASSERT_EQUAL(std::size_t(0), server.getRequests().size());
}

CPPUNIT_TEST_FIXTURE(SwCoreDocTest, testLocalDocumentCopiesLinkedImage) {
    // Given a local document with an image linked from a file:
    createSwDoc("linked-image.fodt");

    // When copying the selected image as HTML:
    dispatchCommand(mxComponent, u".uno:SelectAll"_ustr, {});
    uno::Reference<frame::XModel> const model(mxComponent, uno::UNO_QUERY_THROW);
    uno::Reference<datatransfer::XTransferableSupplier> const supplier(
        model->getCurrentController(), uno::UNO_QUERY_THROW);
    uno::Sequence<sal_Int8> html;
    CPPUNIT_ASSERT(
        supplier->getTransferable()->getTransferData(
            { u"text/html"_ustr, u"HTML"_ustr, cppu::UnoType<uno::Sequence<sal_Int8>>::get() })
        >>= html);

    // Then the HTML holds the image data (the PNG signature in base64):
    CPPUNIT_ASSERT(
        std::string_view(reinterpret_cast<char const *>(html.getConstArray()), html.getLength())
            .find("data:image/png;base64,iVBORw0KGgo")
        != std::string_view::npos);
}

CPPUNIT_TEST_FIXTURE(SwCoreDocTest, testRemoteDocumentCopiesNoLinkedImage) {
    // Given a document from a remote server, with an image linked from a file:
    loadWithParams(
        createFileURL(u"linked-image.fodt"),
        comphelper::InitPropertySequence({ { u"RemoteDocument"_ustr, uno::Any(true) } }));

    // When copying the selected image as HTML:
    dispatchCommand(mxComponent, u".uno:SelectAll"_ustr, {});
    uno::Reference<frame::XModel> const model(mxComponent, uno::UNO_QUERY_THROW);
    uno::Reference<datatransfer::XTransferableSupplier> const supplier(
        model->getCurrentController(), uno::UNO_QUERY_THROW);
    uno::Sequence<sal_Int8> html;
    CPPUNIT_ASSERT(
        supplier->getTransferable()->getTransferData(
            { u"text/html"_ustr, u"HTML"_ustr, cppu::UnoType<uno::Sequence<sal_Int8>>::get() })
        >>= html);

    // Then the HTML holds no image data (no PNG signature in base64, as the copy does not read the
    // file):
    CPPUNIT_ASSERT_EQUAL(
        std::string_view::npos,
        std::string_view(reinterpret_cast<char const *>(html.getConstArray()), html.getLength())
            .find("iVBORw0KGgo"));
}

CPPUNIT_TEST_FIXTURE(SwCoreDocTest, testRemoteDocumentCopiesNoSelectedLinkedImage) {
    // Given a document from a remote server, with an image linked from a file:
    loadWithParams(
        createFileURL(u"linked-image.fodt"),
        comphelper::InitPropertySequence({ { u"RemoteDocument"_ustr, uno::Any(true) } }));

    // When copying the selected image object, pasting that copy, and copying everything as HTML:
    SwWrtShell * const wrtShell = getSwDocShell()->GetWrtShell();
    CPPUNIT_ASSERT(wrtShell->GotoFly(UIName(u"Image"_ustr), FLYCNTTYPE_GRF));
    uno::Reference<frame::XModel> const model(mxComponent, uno::UNO_QUERY_THROW);
    uno::Reference<datatransfer::XTransferableSupplier> const supplier(
        model->getCurrentController(), uno::UNO_QUERY_THROW);
    uno::Reference<datatransfer::XTransferable> const copy = supplier->getTransferable();
    wrtShell->EnterStdMode();
    wrtShell->EndOfSection();
    supplier->insertTransferable(copy);
    CPPUNIT_ASSERT_EQUAL(size_t(2), getSwDoc()->GetSpzFrameFormats()->size());
    dispatchCommand(mxComponent, u".uno:SelectAll"_ustr, {});
    uno::Sequence<sal_Int8> html;
    CPPUNIT_ASSERT(
        supplier->getTransferable()->getTransferData(
            { u"text/html"_ustr, u"HTML"_ustr, cppu::UnoType<uno::Sequence<sal_Int8>>::get() })
        >>= html);

    // Then the HTML holds no image data (no PNG signature in base64, as the copy does not read the
    // file):
    CPPUNIT_ASSERT_EQUAL(
        std::string_view::npos,
        std::string_view(reinterpret_cast<char const *>(html.getConstArray()), html.getLength())
            .find("iVBORw0KGgo"));
}

CPPUNIT_TEST_FIXTURE(SwCoreDocTest, testLocalDocumentPastesImageFromAddress) {
    // Given a local document:
    createSwDoc("linked-image.fodt");

    // When pasting HTML with an image from a file address:
    SwWrtShell * const wrtShell = getSwDocShell()->GetWrtShell();
    wrtShell->EndOfSection();
    rtl::Reference<TransferDataContainer> const transferable(new TransferDataContainer);
    transferable->CopyByteString(
        SotClipboardFormatId::HTML,
        "<html><body><img src=\"" + createFileURL(u"linked-image.png").toUtf8()
            + "\"></body></html>");
    TransferableDataHelper const helper(transferable);
    SwTransferable::PasteFormat(*wrtShell, helper, SotClipboardFormatId::HTML);

    // Then the pasted image is read into the document:
    SwDoc * const doc = getSwDoc();
    CPPUNIT_ASSERT_EQUAL(size_t(2), doc->GetSpzFrameFormats()->size());
    auto const format = (*doc->GetSpzFrameFormats())[1];
    SwGrfNode const * const node
        = doc->GetNodes()[format->GetContent().GetContentIdx()->GetIndex() + 1]->GetGrfNode();
    CPPUNIT_ASSERT(node != nullptr);
    CPPUNIT_ASSERT(!node->IsLinkedFile());
}

CPPUNIT_TEST_FIXTURE(SwCoreDocTest, testRemoteDocumentPastesNoImageFromAddress) {
    // Given a document from a remote server:
    loadWithParams(
        createFileURL(u"linked-image.fodt"),
        comphelper::InitPropertySequence({ { u"RemoteDocument"_ustr, uno::Any(true) } }));

    // When pasting HTML with an image from a file address:
    SwWrtShell * const wrtShell = getSwDocShell()->GetWrtShell();
    wrtShell->EndOfSection();
    rtl::Reference<TransferDataContainer> const transferable(new TransferDataContainer);
    transferable->CopyByteString(
        SotClipboardFormatId::HTML,
        "<html><body><img src=\"" + createFileURL(u"linked-image.png").toUtf8()
            + "\"></body></html>");
    TransferableDataHelper const helper(transferable);
    SwTransferable::PasteFormat(*wrtShell, helper, SotClipboardFormatId::HTML);

    // Then the pasted image stays a link, which the document does not update:
    SwDoc * const doc = getSwDoc();
    CPPUNIT_ASSERT_EQUAL(size_t(2), doc->GetSpzFrameFormats()->size());
    auto const format = (*doc->GetSpzFrameFormats())[1];
    SwGrfNode const * const node
        = doc->GetNodes()[format->GetContent().GetContentIdx()->GetIndex() + 1]->GetGrfNode();
    CPPUNIT_ASSERT(node != nullptr);
    CPPUNIT_ASSERT(node->IsLinkedFile());
}

CPPUNIT_TEST_FIXTURE(SwCoreDocTest, testLocalDocumentPastesImageButtonFromAddress) {
    // Given a local document:
    createSwDoc("linked-image.fodt");

    // When pasting HTML with an image button from a file address:
    SwWrtShell * const wrtShell = getSwDocShell()->GetWrtShell();
    wrtShell->EndOfSection();
    rtl::Reference<TransferDataContainer> const transferable(new TransferDataContainer);
    transferable->CopyByteString(
        SotClipboardFormatId::HTML,
        "<html><body><form><input type=\"image\" src=\""
            + createFileURL(u"linked-image.png").toUtf8() + "\"></form></body></html>");
    TransferableDataHelper const helper(transferable);
    SwTransferable::PasteFormat(*wrtShell, helper, SotClipboardFormatId::HTML);

    // Then the pasted button shows the image:
    uno::Reference<drawing::XDrawPageSupplier> const pages(mxComponent, uno::UNO_QUERY_THROW);
    uno::Reference<drawing::XControlShape> const shape(
        pages->getDrawPage()->getByIndex(pages->getDrawPage()->getCount() - 1),
        uno::UNO_QUERY_THROW);
    uno::Reference<beans::XPropertySet> const button(shape->getControl(), uno::UNO_QUERY_THROW);
    CPPUNIT_ASSERT(
        button->getPropertyValue(u"Graphic"_ustr).get<uno::Reference<graphic::XGraphic>>().is());
}

CPPUNIT_TEST_FIXTURE(SwCoreDocTest, testRemoteDocumentPastesNoImageButtonFromAddress) {
    // Given a document from a remote server:
    loadWithParams(
        createFileURL(u"linked-image.fodt"),
        comphelper::InitPropertySequence({ { u"RemoteDocument"_ustr, uno::Any(true) } }));

    // When pasting HTML with an image button from a file address:
    SwWrtShell * const wrtShell = getSwDocShell()->GetWrtShell();
    wrtShell->EndOfSection();
    rtl::Reference<TransferDataContainer> const transferable(new TransferDataContainer);
    transferable->CopyByteString(
        SotClipboardFormatId::HTML,
        "<html><body><form><input type=\"image\" src=\""
            + createFileURL(u"linked-image.png").toUtf8() + "\"></form></body></html>");
    TransferableDataHelper const helper(transferable);
    SwTransferable::PasteFormat(*wrtShell, helper, SotClipboardFormatId::HTML);

    // Then the pasted button shows no image:
    uno::Reference<drawing::XDrawPageSupplier> const pages(mxComponent, uno::UNO_QUERY_THROW);
    uno::Reference<drawing::XControlShape> const shape(
        pages->getDrawPage()->getByIndex(pages->getDrawPage()->getCount() - 1),
        uno::UNO_QUERY_THROW);
    uno::Reference<beans::XPropertySet> const button(shape->getControl(), uno::UNO_QUERY_THROW);
    CPPUNIT_ASSERT(
        !button->getPropertyValue(u"Graphic"_ustr).get<uno::Reference<graphic::XGraphic>>().is());
}

CPPUNIT_TEST_FIXTURE(SwCoreDocTest, testLocalDocumentCopiesPastedCharacterBackground) {
    // Given a local document:
    createSwDoc("linked-image.fodt");

    // When pasting HTML with a character background from a file address, and copying everything as
    // HTML:
    SwWrtShell * const wrtShell = getSwDocShell()->GetWrtShell();
    wrtShell->EndOfSection();
    rtl::Reference<TransferDataContainer> const transferable(new TransferDataContainer);
    transferable->CopyByteString(
        SotClipboardFormatId::HTML,
        "<html><body><p>a<span style=\"background:url("
            + createFileURL(u"linked-image.png").toUtf8() + ")\">b</span>c</p></body></html>");
    TransferableDataHelper const helper(transferable);
    SwTransferable::PasteFormat(*wrtShell, helper, SotClipboardFormatId::HTML);
    dispatchCommand(mxComponent, u".uno:SelectAll"_ustr, {});
    uno::Reference<frame::XModel> const model(mxComponent, uno::UNO_QUERY_THROW);
    uno::Reference<datatransfer::XTransferableSupplier> const supplier(
        model->getCurrentController(), uno::UNO_QUERY_THROW);
    uno::Sequence<sal_Int8> html;
    CPPUNIT_ASSERT(
        supplier->getTransferable()->getTransferData(
            { u"text/html"_ustr, u"HTML"_ustr, cppu::UnoType<uno::Sequence<sal_Int8>>::get() })
        >>= html);

    // Then the HTML holds the image data (the PNG signature in base64):
    CPPUNIT_ASSERT(
        std::string_view(reinterpret_cast<char const *>(html.getConstArray()), html.getLength())
            .find("iVBORw0KGgo")
        != std::string_view::npos);
}

CPPUNIT_TEST_FIXTURE(SwCoreDocTest, testRemoteDocumentCopiesNoPastedCharacterBackground) {
    // Given a document from a remote server:
    loadWithParams(
        createFileURL(u"linked-image.fodt"),
        comphelper::InitPropertySequence({ { u"RemoteDocument"_ustr, uno::Any(true) } }));

    // When pasting HTML with a character background from a file address, and copying everything as
    // HTML:
    SwWrtShell * const wrtShell = getSwDocShell()->GetWrtShell();
    wrtShell->EndOfSection();
    rtl::Reference<TransferDataContainer> const transferable(new TransferDataContainer);
    transferable->CopyByteString(
        SotClipboardFormatId::HTML,
        "<html><body><p>a<span style=\"background:url("
            + createFileURL(u"linked-image.png").toUtf8() + ")\">b</span>c</p></body></html>");
    TransferableDataHelper const helper(transferable);
    SwTransferable::PasteFormat(*wrtShell, helper, SotClipboardFormatId::HTML);
    dispatchCommand(mxComponent, u".uno:SelectAll"_ustr, {});
    uno::Reference<frame::XModel> const model(mxComponent, uno::UNO_QUERY_THROW);
    uno::Reference<datatransfer::XTransferableSupplier> const supplier(
        model->getCurrentController(), uno::UNO_QUERY_THROW);
    uno::Sequence<sal_Int8> html;
    CPPUNIT_ASSERT(
        supplier->getTransferable()->getTransferData(
            { u"text/html"_ustr, u"HTML"_ustr, cppu::UnoType<uno::Sequence<sal_Int8>>::get() })
        >>= html);

    // Then the HTML holds no image data (no PNG signature in base64, as the document does not read
    // the file):
    CPPUNIT_ASSERT_EQUAL(
        std::string_view::npos,
        std::string_view(reinterpret_cast<char const *>(html.getConstArray()), html.getLength())
            .find("iVBORw0KGgo"));
}

CPPUNIT_TEST_FIXTURE(SwCoreDocTest, testLocalDocumentShowsPastedBulletImage) {
    // Given a local document:
    createSwDoc("linked-image.fodt");

    // When pasting HTML with a list whose bullet is an image from a file address:
    SwWrtShell * const wrtShell = getSwDocShell()->GetWrtShell();
    wrtShell->EndOfSection();
    rtl::Reference<TransferDataContainer> const transferable(new TransferDataContainer);
    transferable->CopyByteString(
        SotClipboardFormatId::HTML,
        "<html><body><p>a</p><ul src=\"" + createFileURL(u"linked-image.png").toUtf8()
            + "\"><li>b</li></ul><p>c</p></body></html>");
    TransferableDataHelper const helper(transferable);
    SwTransferable::PasteFormat(*wrtShell, helper, SotClipboardFormatId::HTML);
    calcLayout();
    SwNumRuleTable const & rules = getSwDoc()->GetNumRuleTable();
    SwNumRule const * const rule = rules[rules.size() - 1];
    CPPUNIT_ASSERT_EQUAL(SVX_NUM_BITMAP, rule->Get(0).GetNumberingType());
    SvxBrushItem const * const brush = rule->Get(0).GetBrush();
    CPPUNIT_ASSERT(brush != nullptr);

    // Then the bullet shows the image:
    CPPUNIT_ASSERT_EQUAL(GraphicType::Bitmap, brush->GetGraphicObject()->GetType());
}

CPPUNIT_TEST_FIXTURE(SwCoreDocTest, testRemoteDocumentShowsNoPastedBulletImage) {
    // Given a document from a remote server:
    loadWithParams(
        createFileURL(u"linked-image.fodt"),
        comphelper::InitPropertySequence({ { u"RemoteDocument"_ustr, uno::Any(true) } }));

    // When pasting HTML with a list whose bullet is an image from a file address:
    SwWrtShell * const wrtShell = getSwDocShell()->GetWrtShell();
    wrtShell->EndOfSection();
    rtl::Reference<TransferDataContainer> const transferable(new TransferDataContainer);
    transferable->CopyByteString(
        SotClipboardFormatId::HTML,
        "<html><body><p>a</p><ul src=\"" + createFileURL(u"linked-image.png").toUtf8()
            + "\"><li>b</li></ul><p>c</p></body></html>");
    TransferableDataHelper const helper(transferable);
    SwTransferable::PasteFormat(*wrtShell, helper, SotClipboardFormatId::HTML);
    calcLayout();
    SwNumRuleTable const & rules = getSwDoc()->GetNumRuleTable();
    SwNumRule const * const rule = rules[rules.size() - 1];
    CPPUNIT_ASSERT_EQUAL(SVX_NUM_BITMAP, rule->Get(0).GetNumberingType());
    SvxBrushItem const * const brush = rule->Get(0).GetBrush();
    CPPUNIT_ASSERT(brush != nullptr);

    // Then the bullet shows no image:
    CPPUNIT_ASSERT(brush->GetGraphicObject() != nullptr);
    CPPUNIT_ASSERT_EQUAL(GraphicType::Default, brush->GetGraphicObject()->GetType());
}

CPPUNIT_TEST_FIXTURE(SwCoreDocTest, testListLevelWithChangedImageAddressShowsNoOldImage) {
    // Given a document with a list level whose bullet image waits for the document's link update:
    createSwDoc("linked-bullet-image.fodt");
    SwDoc * const doc = getSwDoc();
    SwNumRule * const rule = doc->FindNumRulePtr(UIName(u"L1"_ustr));
    CPPUNIT_ASSERT(rule != nullptr);
    CPPUNIT_ASSERT_EQUAL(
        createFileURL(u"linked-image.png"),
        rule->Get(0).GetBrush()->GetGraphicObject()->GetGraphic().getOriginURL());

    // When the level's image changes in place to one from another address, and the links update:
    OUString const url = createFileURL(u"missing-image.png");
    SwNumFormat format(rule->Get(0));
    SvxBrushItem const brush(Graphic(GraphicExternalLink(url)), GPOS_AREA, RES_BACKGROUND);
    format.SetGraphicBrush(&brush);
    rule->Set(0, format);
    getSwDocShell()->getEmbeddedObjectContainer().setUserAllowsLinkUpdate(true);
    doc->getIDocumentLinksAdministration().GetLinkManager().UpdateAllLinks(false, u""_ustr);

    // Then the level still waits for the image from the new address:
    SvxBrushItem const * const result = rule->Get(0).GetBrush();
    CPPUNIT_ASSERT(result != nullptr);
    CPPUNIT_ASSERT_EQUAL(GraphicType::Default, result->GetGraphicObject()->GetType());
    CPPUNIT_ASSERT_EQUAL(url, result->GetGraphicObject()->GetGraphic().getOriginURL());
}

CPPUNIT_TEST_FIXTURE(SwCoreDocTest, testListLevelWithChangedImageAddressLinksToNewAddress) {
    // Given a document with a list level whose bullet image waits for the document's link update:
    createSwDoc("linked-bullet-image.fodt");
    SwDoc * const doc = getSwDoc();
    SwNumRule * const rule = doc->FindNumRulePtr(UIName(u"L1"_ustr));
    CPPUNIT_ASSERT(rule != nullptr);

    // When the level's image changes in place to one from another address, and the document's
    // links are registered again:
    OUString const url = createFileURL(u"missing-image.png");
    SwNumFormat format(rule->Get(0));
    SvxBrushItem const brush(Graphic(GraphicExternalLink(url)), GPOS_AREA, RES_BACKGROUND);
    format.SetGraphicBrush(&brush);
    rule->Set(0, format);
    doc->getIDocumentLinksAdministration().UpdateLinks();

    // Then the document's only link is to the new address:
    sfx2::SvBaseLinks const & links
        = doc->getIDocumentLinksAdministration().GetLinkManager().GetLinks();
    CPPUNIT_ASSERT_EQUAL(size_t(1), links.size());
    OUString file;
    sfx2::LinkManager::GetDisplayNames(links[0].get(), nullptr, &file);
    CPPUNIT_ASSERT_EQUAL(url, file);
}

CPPUNIT_TEST_FIXTURE(SwCoreDocTest, testListLevelShowsImageFromChangedAddressWhenLinksAllowed) {
    // Given a document with a list level whose bullet image waits for the document's link update:
    createSwDoc("linked-bullet-missing-image.fodt");
    SwNumRule * const rule = getSwDoc()->FindNumRulePtr(UIName(u"L1"_ustr));
    CPPUNIT_ASSERT(rule != nullptr);

    // When the level's image changes in place to one from another address, and the user allows
    // the document's link updates:
    OUString const url = createFileURL(u"linked-image.png");
    SwNumFormat format(rule->Get(0));
    SvxBrushItem const brush(Graphic(GraphicExternalLink(url)), GPOS_AREA, RES_BACKGROUND);
    format.SetGraphicBrush(&brush);
    rule->Set(0, format);
    getSwDocShell()->AllowLinkUpdate();

    // Then the level shows the image from the new address:
    SvxBrushItem const * const result = rule->Get(0).GetBrush();
    CPPUNIT_ASSERT(result != nullptr);
    CPPUNIT_ASSERT_EQUAL(GraphicType::Bitmap, result->GetGraphicObject()->GetType());
    CPPUNIT_ASSERT_EQUAL(url, result->GetGraphicObject()->GetGraphic().getOriginURL());
}

CPPUNIT_TEST_FIXTURE(SwCoreDocTest, testListLevelWithEmbeddedImageKeepsNoLinkWhenLinksAllowed) {
    // Given a document with a list level whose bullet image waits for the document's link update:
    createSwDoc("linked-bullet-image.fodt");
    SwNumRule * const rule = getSwDoc()->FindNumRulePtr(UIName(u"L1"_ustr));
    CPPUNIT_ASSERT(rule != nullptr);

    // When the level's image changes in place to one that is part of the document, and the user
    // allows the document's link updates:
    SwNumFormat format(rule->Get(0));
    SvxBrushItem const brush(
        Graphic(Bitmap(Size(8, 8), vcl::PixelFormat::N24_BPP)), GPOS_AREA, RES_BACKGROUND);
    format.SetGraphicBrush(&brush);
    rule->Set(0, format);
    getSwDocShell()->AllowLinkUpdate();

    // Then the document keeps no link to the level's earlier address:
    CPPUNIT_ASSERT(
        getSwDoc()->getIDocumentLinksAdministration().GetLinkManager().GetLinks().empty());
}

CPPUNIT_TEST_FIXTURE(SwCoreDocTest, testListLevelShowsImageFromAddressChangedInLinksDialog) {
    // Given a document with a list level whose bullet image waits for the document's link update:
    createSwDoc("linked-bullet-missing-image.fodt");
    SwNumRule const * const rule = getSwDoc()->FindNumRulePtr(UIName(u"L1"_ustr));
    CPPUNIT_ASSERT(rule != nullptr);

    // When the user changes the address of the image's link (as with Modify in Edit > Links), and
    // allows the document's link updates:
    sfx2::SvBaseLinks const & links
        = getSwDoc()->getIDocumentLinksAdministration().GetLinkManager().GetLinks();
    CPPUNIT_ASSERT_EQUAL(size_t(1), links.size());
    OUString const url = createFileURL(u"linked-image.png");
    links[0]->SetLinkSourceName(url);
    getSwDocShell()->AllowLinkUpdate();

    // Then the level shows the image from the new address:
    SvxBrushItem const * const result = rule->Get(0).GetBrush();
    CPPUNIT_ASSERT(result != nullptr);
    CPPUNIT_ASSERT_EQUAL(GraphicType::Bitmap, result->GetGraphicObject()->GetType());
    CPPUNIT_ASSERT_EQUAL(url, result->GetGraphicObject()->GetGraphic().getOriginURL());
}

CPPUNIT_TEST_FIXTURE(SwCoreDocTest, testRegisteredDatabaseFormLoadsOnlyAfterLinkUpdateAllowed)
{
    // Given a document whose form names a data source registered in the user's configuration,
    // loaded without link updates:
    uno::Sequence<beans::PropertyValue> aParams = {
        comphelper::makePropertyValue(u"UpdateDocMode"_ustr,
                                      sal_Int16(document::UpdateDocMode::NO_UPDATE)),
    };
    loadWithParams(createFileURL(u"registered-database-form.fodt"), aParams);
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

CPPUNIT_TEST_FIXTURE(SwCoreDocTest, testEmbeddedDocumentsFollowOuterLinkUpdateDecision)
{
    // Given a Writer document holding a Draw object that itself holds a Writer object. Type
    // detection of a flat file finds the inner Draw media type too, so name the filter.
    uno::Sequence<beans::PropertyValue> aParams = {
        comphelper::makePropertyValue(u"FilterName"_ustr, u"OpenDocument Text Flat XML"_ustr),
    };
    loadWithParams(createFileURL(u"nested-embedded-documents.fodt"), aParams);
    uno::Reference<text::XTextEmbeddedObjectsSupplier> xObjectsSupplier(mxComponent,
                                                                        uno::UNO_QUERY);
    uno::Reference<container::XIndexAccess> xObjects(xObjectsSupplier->getEmbeddedObjects(),
                                                     uno::UNO_QUERY);
    uno::Reference<document::XEmbeddedObjectSupplier> xChildSupplier(xObjects->getByIndex(0),
                                                                     uno::UNO_QUERY);
    uno::Reference<beans::XPropertySet> xChild(xChildSupplier->getEmbeddedObject(),
                                               uno::UNO_QUERY_THROW);
    uno::Reference<drawing::XDrawPagesSupplier> xPagesSupplier(xChild, uno::UNO_QUERY);
    uno::Reference<drawing::XDrawPage> xPage(xPagesSupplier->getDrawPages()->getDrawPageByIndex(0));
    uno::Reference<beans::XPropertySet> xShape(xPage->getShapeByIndex(0));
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
    uno::Reference<drawing::XDrawPagesSupplier> xPagesSupplier(
        xChildSupplier->getEmbeddedObject(), uno::UNO_QUERY_THROW);
    uno::Reference<drawing::XDrawPage> xPage(xPagesSupplier->getDrawPages()->getDrawPageByIndex(0));
    uno::Reference<drawing::XShape> xShape(xPage->getShapeByIndex(0));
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
    utl::TempFileNamed aDocument(u"", true, u".odt");
    aDocument.EnableKillingFile();
    uno::Reference<frame::XStorable> xStorable(mxComponent, uno::UNO_QUERY);
    xStorable->storeToURL(aDocument.GetURL(),
                          { comphelper::makePropertyValue(u"FilterName"_ustr, u"writer8"_ustr) });
    loadFromURL(aDocument.GetURL());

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

CPPUNIT_TEST_FIXTURE(SwCoreDocTest, testStripBakedTableStyleComparesThemeAndLineSplit)
{
    // Given a document with two one-cell tables:
    createSwDoc();
    SwDoc* pDoc = getSwDoc();
    SwWrtShell* pWrtShell = getSwDocShell()->GetWrtShell();
    // The style's theme colors resolve against the document theme, so a fill that repeats the
    // style's has the theme's value for accent 1.
    const Color aFill = sw::GetDocumentThemeColors(*pDoc).getColor(model::ThemeColorType::Accent1);
    model::ComplexColor aAccent1Theme;
    aAccent1Theme.setThemeColor(model::ThemeColorType::Accent1);
    SvxBrushItem aPlainBrush(aFill, RES_BACKGROUND);
    SvxBrushItem aThemeBrush(aFill, RES_BACKGROUND);
    aThemeBrush.setComplexColor(aAccent1Theme);
    editeng::SvxBorderLine aEvenLine(nullptr, 0, SvxBorderLineStyle::DOUBLE);
    aEvenLine.GuessLinesWidths(SvxBorderLineStyle::DOUBLE, 20, 20, 20);
    editeng::SvxBorderLine aUnevenLine(nullptr, 0, SvxBorderLineStyle::DOUBLE);
    aUnevenLine.GuessLinesWidths(SvxBorderLineStyle::DOUBLE, 10, 30, 20);
    CPPUNIT_ASSERT_EQUAL(aEvenLine.GetWidth(), aUnevenLine.GetWidth());

    // Each table has a style whose cells all have the given fill and a double top border split
    // 20, 20, 20, and its cell has the given own fill and own top border.
    auto aInsertTable = [&](const OUString& rStyleName, const SvxBrushItem& rStyleBrush,
                            const SvxBrushItem& rOwnBrush, const editeng::SvxBorderLine& rOwnLine)
    {
        SwInsertTableOptions aOptions(SwInsertTableFlags::NONE, 0);
        const SwTable& rTable = pWrtShell->InsertTable(aOptions, /*nRows=*/1, /*nCols=*/1);
        SwTable& rMutableTable = rTable.GetTableNode()->GetTable();
        SwTableBox* pBox = rMutableTable.GetTabLines()[0]->GetTabBoxes()[0];
        SfxItemSet aStyleSet(pBox->GetFrameFormat()->GetAttrSet());
        aStyleSet.Put(rStyleBrush);
        SvxBoxItem aStyleBox(RES_BOX);
        aStyleBox.SetLine(&aEvenLine, SvxBoxItemLine::TOP);
        aStyleSet.Put(aStyleBox);
        SwTableAutoFormat aStyle((TableStyleName(rStyleName)));
        for (sal_uInt8 nPos = 0; nPos < 16; ++nPos)
            aStyle.UpdateFromSet(nPos, aStyleSet, SwTableAutoFormatUpdateFlags::Box, nullptr);
        pDoc->GetTableStyles().AddAutoFormat(aStyle);
        rMutableTable.SetTableStyleName(TableStyleName(rStyleName));

        SvxBoxItem aOwnBox(RES_BOX);
        aOwnBox.SetLine(&rOwnLine, SvxBoxItemLine::TOP);
        SwFrameFormat* pBoxFormat = pBox->ClaimFrameFormat();
        pBoxFormat->SetFormatAttr(rOwnBrush);
        pBoxFormat->SetFormatAttr(aOwnBox);
        pWrtShell->SttEndDoc(/*bStt=*/false);
        return std::pair<SwTableNode*, SwTableBox*>(rTable.GetTableNode(), pBox);
    };
    // In the first, the style's fill is a plain value, and the cell's own fill has the same
    // value but links to the theme's accent 1; the cell's border splits the same total width
    // 10, 30, 20.
    auto [pFirstNode, pFirstBox]
        = aInsertTable(u"Plain Fill"_ustr, aPlainBrush, aThemeBrush, aUnevenLine);
    // In the second, the style's fill and the cell's own fill both link to accent 1, and the
    // borders are the same.
    auto [pSecondNode, pSecondBox]
        = aInsertTable(u"Theme Fill"_ustr, aThemeBrush, aThemeBrush, aEvenLine);

    // When the formatting that only repeats the style is dropped, as on load:
    pDoc->StripBakedTableStyleFormatting(*pFirstNode, /*bCompleteStyleBoxes=*/true);
    pDoc->StripBakedTableStyleFormatting(*pSecondNode, /*bCompleteStyleBoxes=*/true);

    // Then the first cell keeps both: the fill's theme link and the border's split are things
    // its style does not give.
    const SwAttrSet& rFirstSet = pFirstBox->GetFrameFormat()->GetAttrSet();
    CPPUNIT_ASSERT_EQUAL(SfxItemState::SET, rFirstSet.GetItemState(RES_BACKGROUND, false));
    CPPUNIT_ASSERT_EQUAL(
        int(model::ThemeColorType::Accent1),
        int(rFirstSet.Get(RES_BACKGROUND).getComplexColor().getThemeColorType()));
    CPPUNIT_ASSERT_EQUAL(SfxItemState::SET, rFirstSet.GetItemState(RES_BOX, false));
    const editeng::SvxBorderLine* pTop = rFirstSet.Get(RES_BOX).GetTop();
    CPPUNIT_ASSERT(pTop);
    CPPUNIT_ASSERT_EQUAL(aUnevenLine.GetOutWidth(), pTop->GetOutWidth());

    // And the second cell loses both, since they only repeat what its style gives.
    const SwAttrSet& rSecondSet = pSecondBox->GetFrameFormat()->GetAttrSet();
    CPPUNIT_ASSERT(SfxItemState::SET != rSecondSet.GetItemState(RES_BACKGROUND, false));
    CPPUNIT_ASSERT(SfxItemState::SET != rSecondSet.GetItemState(RES_BOX, false));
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

CPPUNIT_TEST_FIXTURE(SwCoreDocTest, testCompareTableCellChange)
{
    // Given a document with a 2x2 table where one cell gained text compared to the old version:
    createSwDoc("compare-table-new.fodt");

    // When comparing with the old version:
    cpo::uno::Sequence<beans::PropertyValue> aArgs = {
        comphelper::makePropertyValue(u"URL"_ustr, createFileURL(u"compare-table-old.fodt")),
        comphelper::makePropertyValue(u"NoAcceptDialog"_ustr, true),
    };
    dispatchCommand(mxComponent, u".uno:CompareDocuments"_ustr, aArgs);

    // Then only the added text in that cell is tracked:
    SwDoc* pDoc = getSwDoc();
    const SwRedlineTable& rRedlines = pDoc->getIDocumentRedlineAccess().GetRedlineTable();
    // Without the fix in place, this test would have failed with:
    // - Expected: 1
    // - Actual  : 2
    // i.e. the whole old table was tracked as deleted and the whole new table as inserted.
    CPPUNIT_ASSERT_EQUAL(static_cast<SwRedlineTable::size_type>(1), rRedlines.size());
    const SwRangeRedline* pRedline = rRedlines[0];
    CPPUNIT_ASSERT_EQUAL(RedlineType::Insert, pRedline->GetType());
    CPPUNIT_ASSERT(pRedline->Start()->GetNode().FindTableNode());
    CPPUNIT_ASSERT_EQUAL(u", edited"_ustr, pRedline->GetText());
}

namespace
{
// Describes each row of the tables in the document: "I" for a row tracked as inserted, "D" for a
// row tracked as deleted and "-" for any other row. The tables are separated by "|".
OUString GetTrackedRows(const SwDoc& rDoc)
{
    OUStringBuffer aRows;
    const SwNodes& rNodes = rDoc.GetNodes();
    for (SwNodeOffset n(0); n < rNodes.Count(); ++n)
    {
        const SwTableNode* pTableNode = rNodes[n]->GetTableNode();
        if (!pTableNode)
            continue;
        if (!aRows.isEmpty())
            aRows.append('|');
        for (const SwTableLine* pLine : pTableNode->GetTable().GetTabLines())
        {
            switch (pLine->GetRedlineType())
            {
                case RedlineType::Insert:
                    aRows.append('I');
                    break;
                case RedlineType::Delete:
                    aRows.append('D');
                    break;
                default:
                    aRows.append('-');
                    break;
            }
        }
        n = pTableNode->EndOfSectionIndex();
    }
    return aRows.makeStringAndClear();
}
}

CPPUNIT_TEST_FIXTURE(SwCoreDocTest, testCompareTableRowAdded)
{
    // Given a document whose table has one more row at the end than in the old version:
    createSwDoc("compare-table-new-row.fodt");

    // When comparing with the old version:
    cpo::uno::Sequence<beans::PropertyValue> aArgs = {
        comphelper::makePropertyValue(u"URL"_ustr, createFileURL(u"compare-table-old.fodt")),
        comphelper::makePropertyValue(u"NoAcceptDialog"_ustr, true),
    };
    dispatchCommand(mxComponent, u".uno:CompareDocuments"_ustr, aArgs);

    // Then only the added row is tracked, as an inserted row:
    // Without the fix in place, this test would have failed with:
    // - Expected: --I
    // - Actual  : III|DD
    // i.e. the whole new table was tracked as inserted and a copy of the old one as deleted.
    CPPUNIT_ASSERT_EQUAL(u"--I"_ustr, GetTrackedRows(*getSwDoc()));
}

CPPUNIT_TEST_FIXTURE(SwCoreDocTest, testCompareTableCellReplacedText)
{
    // Given a document where the only paragraph of a cell has unrelated text compared to the old
    // version:
    auto aCompareWithOld = [this]() {
        createSwDoc("compare-table-replaced-new.fodt");
        cpo::uno::Sequence<beans::PropertyValue> aArgs = {
            comphelper::makePropertyValue(u"URL"_ustr,
                                          createFileURL(u"compare-table-replaced-old.fodt")),
            comphelper::makePropertyValue(u"NoAcceptDialog"_ustr, true),
        };
        dispatchCommand(mxComponent, u".uno:CompareDocuments"_ustr, aArgs);
    };
    auto aGetCellText = [this](const OUString& rCellName) {
        uno::Reference<text::XTextTablesSupplier> xTablesSupplier(mxComponent, uno::UNO_QUERY);
        uno::Reference<text::XTextTable> xTable(
            xTablesSupplier->getTextTables()->getByName(u"Table1"_ustr), uno::UNO_QUERY);
        uno::Reference<text::XText> xCell(xTable->getCellByName(rCellName), uno::UNO_QUERY);
        return xCell->getString();
    };

    // When comparing with the old version:
    aCompareWithOld();

    // Then the old and the new text are tracked inside the cell's one paragraph:
    // Without the fix in place, this test would have failed with:
    // - Expected: Cmdx+T
    // - Actual  : Cmd+T
    // i.e. the whole old table was tracked as deleted and the whole new table as inserted.
    CPPUNIT_ASSERT_EQUAL(u"Cmdx+T"_ustr, aGetCellText(u"B1"_ustr));

    // And rejecting all changes gives the old text:
    getSwDoc()->getIDocumentRedlineAccess().AcceptAllRedline(/*bAcceptReject=*/false);
    CPPUNIT_ASSERT_EQUAL(u"x+T"_ustr, aGetCellText(u"B1"_ustr));

    // And accepting all changes instead gives the new text:
    aCompareWithOld();
    getSwDoc()->getIDocumentRedlineAccess().AcceptAllRedline(/*bAcceptReject=*/true);
    CPPUNIT_ASSERT_EQUAL(u"Cmd+T"_ustr, aGetCellText(u"B1"_ustr));
}

CPPUNIT_TEST_FIXTURE(SwCoreDocTest, testCompareTableCellFirstParagraphDeleted)
{
    // Given a document where the first of two paragraphs in a cell was deleted compared to the old
    // version:
    createSwDoc("compare-table-paragraph-deleted-new.fodt");

    // When comparing with the old version:
    cpo::uno::Sequence<beans::PropertyValue> aArgs = {
        comphelper::makePropertyValue(u"URL"_ustr,
                                      createFileURL(u"compare-table-paragraph-deleted-old.fodt")),
        comphelper::makePropertyValue(u"NoAcceptDialog"_ustr, true),
    };
    dispatchCommand(mxComponent, u".uno:CompareDocuments"_ustr, aArgs);

    // Then the deleted paragraph is shown where it was, before the kept one:
    uno::Reference<text::XTextTablesSupplier> xTablesSupplier(mxComponent, uno::UNO_QUERY);
    uno::Reference<text::XTextTable> xTable(
        xTablesSupplier->getTextTables()->getByName(u"Table1"_ustr), uno::UNO_QUERY);
    uno::Reference<text::XText> xCell(xTable->getCellByName(u"B1"_ustr), uno::UNO_QUERY);
    // Without the fix in place, this test would have failed with:
    // - Expected: First paragraph of the cell\nSecond paragraph of the cell
    // - Actual  : Second paragraph of the cell
    // i.e. the whole old table was tracked as deleted and the whole new table as inserted.
    CPPUNIT_ASSERT_EQUAL(u"First paragraph of the cell" SAL_NEWLINE_STRING
                         "Second paragraph of the cell"_ustr,
                         xCell->getString());
}

CPPUNIT_TEST_FIXTURE(SwCoreDocTest, testCompareTableCellUndo)
{
    // Given a document where a paragraph before a table was removed and a cell was edited compared
    // to the old version:
    createSwDoc("compare-table-undo-new.fodt");
    cpo::uno::Sequence<beans::PropertyValue> aArgs = {
        comphelper::makePropertyValue(u"URL"_ustr, createFileURL(u"compare-table-undo-old.fodt")),
        comphelper::makePropertyValue(u"NoAcceptDialog"_ustr, true),
    };
    dispatchCommand(mxComponent, u".uno:CompareDocuments"_ustr, aArgs);
    SwDoc* pDoc = getSwDoc();
    CPPUNIT_ASSERT_EQUAL(static_cast<SwRedlineTable::size_type>(2),
                         pDoc->getIDocumentRedlineAccess().GetRedlineTable().size());

    // When undoing the compare:
    dispatchCommand(mxComponent, u".uno:Undo"_ustr, {});

    // Then the document is as before the compare:
    CPPUNIT_ASSERT_EQUAL(static_cast<SwRedlineTable::size_type>(0),
                         pDoc->getIDocumentRedlineAccess().GetRedlineTable().size());
    uno::Reference<text::XTextTablesSupplier> xTablesSupplier(mxComponent, uno::UNO_QUERY);
    uno::Reference<text::XTextTable> xTable(
        xTablesSupplier->getTextTables()->getByName(u"Table1"_ustr), uno::UNO_QUERY);
    uno::Reference<text::XText> xCell(xTable->getCellByName(u"A1"_ustr), uno::UNO_QUERY);
    CPPUNIT_ASSERT_EQUAL(u"Text in the cell, edited"_ustr, xCell->getString());
}

CPPUNIT_TEST_FIXTURE(SwCoreDocTest, testCompareRemovedTableUndo)
{
    // Given a document where a table between two paragraphs was removed compared to the old
    // version:
    createSwDoc("compare-table-removed-new.fodt");
    cpo::uno::Sequence<beans::PropertyValue> aArgs = {
        comphelper::makePropertyValue(u"URL"_ustr, createFileURL(u"compare-table-removed-old.fodt")),
        comphelper::makePropertyValue(u"NoAcceptDialog"_ustr, true),
    };
    dispatchCommand(mxComponent, u".uno:CompareDocuments"_ustr, aArgs);

    // When undoing the compare:
    // Without the fix in place, this test would have failed here, because the undo aborted on an
    // assertion in BigPtrArray::operator[].
    dispatchCommand(mxComponent, u".uno:Undo"_ustr, {});

    // Then the document is as before the compare, with no table and no tracked changes:
    uno::Reference<text::XTextTablesSupplier> xTablesSupplier(mxComponent, uno::UNO_QUERY);
    uno::Reference<container::XIndexAccess> xTables(xTablesSupplier->getTextTables(),
                                                    uno::UNO_QUERY);
    CPPUNIT_ASSERT_EQUAL(sal_Int32(0), xTables->getCount());
    CPPUNIT_ASSERT_EQUAL(static_cast<SwRedlineTable::size_type>(0),
                         getSwDoc()->getIDocumentRedlineAccess().GetRedlineTable().size());
}

CPPUNIT_TEST_FIXTURE(SwCoreDocTest, testCompareTableNestedTableAtCellEndUndo)
{
    // Given a document where a nested table at the end of a cell was removed compared to the old
    // version:
    createSwDoc("compare-table-nested-at-cell-end-new.fodt");
    cpo::uno::Sequence<beans::PropertyValue> aArgs = {
        comphelper::makePropertyValue(u"URL"_ustr,
                                      createFileURL(u"compare-table-nested-at-cell-end-old.fodt")),
        comphelper::makePropertyValue(u"NoAcceptDialog"_ustr, true),
    };
    dispatchCommand(mxComponent, u".uno:CompareDocuments"_ustr, aArgs);

    // When undoing the compare:
    dispatchCommand(mxComponent, u".uno:Undo"_ustr, {});

    // Then the document is as before the compare, with one table and no tracked changes:
    uno::Reference<text::XTextTablesSupplier> xTablesSupplier(mxComponent, uno::UNO_QUERY);
    uno::Reference<container::XIndexAccess> xTables(xTablesSupplier->getTextTables(),
                                                    uno::UNO_QUERY);
    CPPUNIT_ASSERT_EQUAL(sal_Int32(1), xTables->getCount());
    CPPUNIT_ASSERT_EQUAL(static_cast<SwRedlineTable::size_type>(0),
                         getSwDoc()->getIDocumentRedlineAccess().GetRedlineTable().size());
}

CPPUNIT_TEST_FIXTURE(SwCoreDocTest, testCompareTableSplitCellMoved)
{
    // Given a document with a 2x2 table where the first cell is split in two rows, while the old
    // version has the second cell split instead:
    createSwDoc("compare-table-split-cell-new.fodt");
    uno::Reference<text::XTextTablesSupplier> xTablesSupplier(mxComponent, uno::UNO_QUERY);
    uno::Reference<text::XTextTable> xTable(
        xTablesSupplier->getTextTables()->getByName(u"Table1"_ustr), uno::UNO_QUERY);
    CPPUNIT_ASSERT_EQUAL(sal_Int32(5), xTable->getCellNames().getLength());

    // When comparing with the old version:
    cpo::uno::Sequence<beans::PropertyValue> aArgs = {
        comphelper::makePropertyValue(u"URL"_ustr,
                                      createFileURL(u"compare-table-split-cell-old.fodt")),
        comphelper::makePropertyValue(u"NoAcceptDialog"_ustr, true),
    };
    dispatchCommand(mxComponent, u".uno:CompareDocuments"_ustr, aArgs);

    // Then the cells are not paired, and the change is tracked as a whole-table delete and insert:
    const SwRedlineTable& rRedlines = getSwDoc()->getIDocumentRedlineAccess().GetRedlineTable();
    CPPUNIT_ASSERT_EQUAL(static_cast<SwRedlineTable::size_type>(2), rRedlines.size());
}

CPPUNIT_TEST_FIXTURE(SwCoreDocTest, testCompareDocumentsBoldWord)
{
    // Given a document where "world" in "Hello world" is bold, and an old version where it is
    // not:
    createSwDoc("compare-bold-new.fodt");

    // When comparing it with the old version:
    compareWith(u"compare-bold-old.fodt");

    // Then the bold word is shown as a formatting change:
    const SwRedlineTable& rRedlines = getSwDoc()->getIDocumentRedlineAccess().GetRedlineTable();
    // Without the fix in place, this test would have failed with:
    // - Expected: 1
    // - Actual  : 0
    // i.e. a document that differs only in formatting showed no changes.
    CPPUNIT_ASSERT_EQUAL(static_cast<SwRedlineTable::size_type>(1), rRedlines.size());
    const SwRangeRedline* pRedline = rRedlines[0];
    CPPUNIT_ASSERT_EQUAL(RedlineType::Format, pRedline->GetType());
    CPPUNIT_ASSERT_EQUAL(u"world"_ustr, pRedline->GetText());

    // And rejecting the change makes the word normal again:
    getSwDocShell()->GetWrtShell()->RejectRedline(0);
    uno::Reference<beans::XPropertySet> xRun(getRun(getParagraph(1), 1), uno::UNO_QUERY);
    CPPUNIT_ASSERT_EQUAL(u"Hello world"_ustr, getParagraph(1)->getString());
    CPPUNIT_ASSERT_EQUAL(awt::FontWeight::NORMAL, getProperty<float>(xRun, u"CharWeight"_ustr));
}

CPPUNIT_TEST_FIXTURE(SwCoreDocTest, testCompareDocumentsCharStyle)
{
    // Given a document where "world" has a character style with a larger font, and an old
    // version without the style:
    createSwDoc("compare-char-style-new.fodt");

    compareWith(u"compare-bold-old.fodt");

    // Then the word with the character style is shown as a formatting change:
    const SwRedlineTable& rRedlines = getSwDoc()->getIDocumentRedlineAccess().GetRedlineTable();
    CPPUNIT_ASSERT_EQUAL(static_cast<SwRedlineTable::size_type>(1), rRedlines.size());
    CPPUNIT_ASSERT_EQUAL(RedlineType::Format, rRedlines[0]->GetType());
    CPPUNIT_ASSERT_EQUAL(u"world"_ustr, rRedlines[0]->GetText());
}

CPPUNIT_TEST_FIXTURE(SwCoreDocTest, testCompareDocumentsSameFormatting)
{
    // Given two versions with the same text and the same formatting:
    createSwDoc("compare-bold-new.fodt");

    compareWith(u"compare-bold-new.fodt");

    // Then nothing is shown as changed:
    CPPUNIT_ASSERT(getSwDoc()->getIDocumentRedlineAccess().GetRedlineTable().empty());
}

CPPUNIT_TEST_FIXTURE(SwCoreDocTest, testCompareDocumentsOnlyRsid)
{
    // Given two versions where only the editing session identifiers of the text differ:
    createSwDoc("compare-rsid-new.fodt");

    compareWith(u"compare-rsid-old.fodt");

    // Then nothing is shown as changed:
    CPPUNIT_ASSERT(getSwDoc()->getIDocumentRedlineAccess().GetRedlineTable().empty());
}

CPPUNIT_TEST_FIXTURE(SwCoreDocTest, testCompareDocumentsFormattingOff)
{
    // Given the setting to compare formatting turned off:
    {
        auto pChanges = comphelper::ConfigurationChanges::create();
        officecfg::Office::Writer::Comparison::CompareFormatting::set(false, pChanges);
        pChanges->commit();
    }
    comphelper::ScopeGuard aGuard([] {
        auto pChanges = comphelper::ConfigurationChanges::create();
        officecfg::Office::Writer::Comparison::CompareFormatting::set(true, pChanges);
        pChanges->commit();
    });
    createSwDoc("compare-bold-new.fodt");

    compareWith(u"compare-bold-old.fodt");

    // Then a difference only in formatting is not shown:
    CPPUNIT_ASSERT(getSwDoc()->getIDocumentRedlineAccess().GetRedlineTable().empty());
}

CPPUNIT_TEST_FIXTURE(SwCoreDocTest, testCompareDocumentsTextAndFormatting)
{
    // Given a document with a word inserted in the first paragraph and a word made bold in the
    // third one:
    createSwDoc("compare-text-and-bold-new.fodt");

    compareWith(u"compare-text-and-bold-old.fodt");

    // Then both the text change and the formatting change are shown:
    CPPUNIT_ASSERT(countRedlines(RedlineType::Insert) > 0);
    CPPUNIT_ASSERT_EQUAL(static_cast<size_t>(1), countRedlines(RedlineType::Format));
    const SwRedlineTable& rRedlines = getSwDoc()->getIDocumentRedlineAccess().GetRedlineTable();
    auto it = std::find_if(rRedlines.begin(), rRedlines.end(), [](const SwRangeRedline* p) {
        return p->GetType() == RedlineType::Format;
    });
    CPPUNIT_ASSERT_EQUAL(u"world"_ustr, (*it)->GetText());
}

CPPUNIT_TEST_FIXTURE(SwCoreDocTest, testCompareDocumentsTableCellFormatting)
{
    // Given a document where a word in a table cell is bold, and an old version where it is
    // not:
    createSwDoc("compare-table-bold-new.fodt");

    compareWith(u"compare-table-bold-old.fodt");

    // Then only that word is shown as changed, not the whole table:
    const SwRedlineTable& rRedlines = getSwDoc()->getIDocumentRedlineAccess().GetRedlineTable();
    CPPUNIT_ASSERT_EQUAL(static_cast<SwRedlineTable::size_type>(1), rRedlines.size());
    CPPUNIT_ASSERT_EQUAL(RedlineType::Format, rRedlines[0]->GetType());
    CPPUNIT_ASSERT_EQUAL(u"world"_ustr, rRedlines[0]->GetText());
}

CPPUNIT_TEST_FIXTURE(SwCoreDocTest, testCompareDocumentsExplicitDefault)
{
    // Given a document that sets normal weight and normal posture explicitly, and an old version
    // that leaves them unset:
    createSwDoc("compare-explicit-default-new.fodt");

    compareWith(u"compare-bold-old.fodt");

    // Then nothing is shown as changed, because the text looks the same:
    CPPUNIT_ASSERT(getSwDoc()->getIDocumentRedlineAccess().GetRedlineTable().empty());
}

CPPUNIT_TEST_FIXTURE(SwCoreDocTest, testCompareDocumentsParagraphStyle)
{
    // Given a document where the paragraph has the Quote style, and an old version where it has
    // the default style:
    createSwDoc("compare-para-style-new.fodt");

    compareWith(u"compare-para-style-old.fodt");

    // Then the style change is shown as a paragraph formatting change:
    const SwRedlineTable& rRedlines = getSwDoc()->getIDocumentRedlineAccess().GetRedlineTable();
    // Without the fix in place, this test would have failed with:
    // - Expected: 1
    // - Actual  : 0
    // i.e. a paragraph style change was not shown.
    CPPUNIT_ASSERT_EQUAL(static_cast<SwRedlineTable::size_type>(1), rRedlines.size());
    CPPUNIT_ASSERT_EQUAL(RedlineType::ParagraphFormat, rRedlines[0]->GetType());

    // And rejecting the change sets the old style again:
    getSwDocShell()->GetWrtShell()->RejectRedline(0);
    CPPUNIT_ASSERT_EQUAL(u"Standard"_ustr,
                         getProperty<OUString>(getParagraph(1), u"ParaStyleName"_ustr));
}

CPPUNIT_TEST_FIXTURE(SwCoreDocTest, testCompareDocumentsParagraphAlignment)
{
    // Given a document where the paragraph is centered by direct formatting, and an old version
    // where it is not:
    createSwDoc("compare-para-align-new.fodt");

    compareWith(u"compare-para-style-old.fodt");

    // Then the alignment change is shown as a paragraph formatting change:
    const SwRedlineTable& rRedlines = getSwDoc()->getIDocumentRedlineAccess().GetRedlineTable();
    CPPUNIT_ASSERT_EQUAL(static_cast<SwRedlineTable::size_type>(1), rRedlines.size());
    CPPUNIT_ASSERT_EQUAL(RedlineType::ParagraphFormat, rRedlines[0]->GetType());

    // And rejecting the change aligns the paragraph to the left again:
    getSwDocShell()->GetWrtShell()->RejectRedline(0);
    CPPUNIT_ASSERT_EQUAL(static_cast<sal_Int16>(style::ParagraphAdjust_LEFT),
                         getProperty<sal_Int16>(getParagraph(1), u"ParaAdjust"_ustr));
}

CPPUNIT_TEST_FIXTURE(SwCoreDocTest, testCompareDocumentsParagraphAlignmentInList)
{
    // Given a numbered paragraph that is centered, and an old version where it is not:
    createSwDoc("compare-para-list-new.fodt");

    compareWith(u"compare-para-list-old.fodt");

    // Then rejecting the alignment change keeps the numbering:
    const SwRedlineTable& rRedlines = getSwDoc()->getIDocumentRedlineAccess().GetRedlineTable();
    CPPUNIT_ASSERT_EQUAL(static_cast<SwRedlineTable::size_type>(1), rRedlines.size());
    getSwDocShell()->GetWrtShell()->RejectRedline(0);
    CPPUNIT_ASSERT_EQUAL(static_cast<sal_Int16>(style::ParagraphAdjust_LEFT),
                         getProperty<sal_Int16>(getParagraph(1), u"ParaAdjust"_ustr));
    CPPUNIT_ASSERT_EQUAL(u"1"_ustr, getProperty<OUString>(getParagraph(1), u"ListLabelString"_ustr));
}

CPPUNIT_TEST_FIXTURE(SwCoreDocTest, testCompareDocumentsParagraphExplicitDefault)
{
    // Given a document that sets no spacing above and below the paragraph explicitly, and an old
    // version that leaves the spacing unset:
    createSwDoc("compare-para-explicit-default-new.fodt");

    compareWith(u"compare-para-style-old.fodt");

    // Then nothing is shown as changed, because the paragraph looks the same:
    CPPUNIT_ASSERT(getSwDoc()->getIDocumentRedlineAccess().GetRedlineTable().empty());
}

CPPUNIT_TEST_FIXTURE(SwCoreDocTest, testCompareDocumentsWholeParagraphCharFormatting)
{
    // Given a centered paragraph whose whole text is red, and an old version where the paragraph
    // is centered and the text has the default color:
    createSwDoc("compare-whole-para-color-new.fodt");

    compareWith(u"compare-whole-para-color-old.fodt");

    // When rejecting the color change:
    const SwRedlineTable& rRedlines = getSwDoc()->getIDocumentRedlineAccess().GetRedlineTable();
    CPPUNIT_ASSERT_EQUAL(static_cast<SwRedlineTable::size_type>(1), rRedlines.size());
    getSwDocShell()->GetWrtShell()->RejectRedline(0);

    // Then the paragraph stays centered:
    // Without the fix in place, this test would have failed with:
    // - Expected: 3 (CENTER)
    // - Actual  : 0 (LEFT)
    // i.e. rejecting a character change over the whole paragraph removed the paragraph
    // attributes too.
    CPPUNIT_ASSERT_EQUAL(static_cast<sal_Int16>(style::ParagraphAdjust_CENTER),
                         getProperty<sal_Int16>(getParagraph(1), u"ParaAdjust"_ustr));
}

CPPUNIT_TEST_FIXTURE(SwCoreDocTest, testCompareDocumentsParagraphChangeKeepsDropCap)
{
    // Given a centered paragraph with a drop cap, and an old version with the same drop cap that
    // is not centered:
    createSwDoc("compare-para-drop-cap-new.fodt");

    compareWith(u"compare-para-drop-cap-old.fodt");

    // When rejecting the alignment change:
    const SwRedlineTable& rRedlines = getSwDoc()->getIDocumentRedlineAccess().GetRedlineTable();
    CPPUNIT_ASSERT_EQUAL(static_cast<SwRedlineTable::size_type>(1), rRedlines.size());
    getSwDocShell()->GetWrtShell()->RejectRedline(0);

    // Then the paragraph is aligned to the left again and keeps its drop cap:
    uno::Reference<text::XTextRange> xParagraph = getParagraph(1);
    CPPUNIT_ASSERT_EQUAL(static_cast<sal_Int16>(style::ParagraphAdjust_LEFT),
                         getProperty<sal_Int16>(xParagraph, u"ParaAdjust"_ustr));
    // Without the fix in place, this test would have failed with:
    // - Expected: 2
    // - Actual  : 0
    // i.e. rejecting the alignment change removed the drop cap.
    CPPUNIT_ASSERT_EQUAL(
        static_cast<sal_Int8>(2),
        getProperty<style::DropCapFormat>(xParagraph, u"DropCapFormat"_ustr).Lines);
}

CPPUNIT_TEST_FIXTURE(SwCoreDocTest, testCompareDocumentsCharChangeKeepsHyperlink)
{
    // Given a document where the hyperlink "world" is bold, and an old version where the same
    // hyperlink is not bold:
    createSwDoc("compare-link-bold-new.fodt");

    compareWith(u"compare-link-bold-old.fodt");

    // When rejecting the bold change:
    const SwRedlineTable& rRedlines = getSwDoc()->getIDocumentRedlineAccess().GetRedlineTable();
    CPPUNIT_ASSERT_EQUAL(static_cast<SwRedlineTable::size_type>(1), rRedlines.size());
    getSwDocShell()->GetWrtShell()->RejectRedline(0);

    // Then the word is not bold and is still a hyperlink:
    uno::Reference<text::XTextRange> xParagraph = getParagraph(1);
    uno::Reference<text::XTextCursor> xCursor
        = xParagraph->getText()->createTextCursorByRange(xParagraph->getStart());
    xCursor->goRight(6, /*bExpand=*/false);
    xCursor->goRight(5, /*bExpand=*/true);
    uno::Reference<beans::XPropertySet> xWord(xCursor, uno::UNO_QUERY);
    CPPUNIT_ASSERT_EQUAL(awt::FontWeight::NORMAL, getProperty<float>(xWord, u"CharWeight"_ustr));
    // Without the fix in place, this test would have failed with:
    // - Expected: https://example.com/
    // - Actual  :
    // i.e. rejecting the formatting change removed the hyperlink.
    CPPUNIT_ASSERT_EQUAL(u"https://example.com/"_ustr,
                         getProperty<OUString>(xWord, u"HyperLinkURL"_ustr));
}

CPPUNIT_TEST_FIXTURE(SwCoreDocTest, testCompareDocumentsFormattingInChangedTable)
{
    // Given a table where text was added to one cell and a word was made bold in another cell,
    // compared to the old version:
    createSwDoc("compare-table-cell-bold-new.fodt");

    compareWith(u"compare-table-cell-bold-old.fodt");

    // Then the cells are compared one by one, and the bold word is shown as a formatting change
    // next to the added text:
    CPPUNIT_ASSERT_EQUAL(static_cast<size_t>(1), countRedlines(RedlineType::Insert));
    // Without the fix in place, this test would have failed with:
    // - Expected: 1
    // - Actual  : 0
    // i.e. the formatting inside the cells of a changed table was not compared.
    CPPUNIT_ASSERT_EQUAL(static_cast<size_t>(1), countRedlines(RedlineType::Format));
}

CPPUNIT_TEST_FIXTURE(SwCoreDocTest, testCompareTableFieldValueChanged)
{
    // Given a document with a 2x2 table where the last cell holds a user field, and the field
    // shows "new value" instead of "old value" in the old version:
    createSwDoc("compare-table-field-new.fodt");

    // When comparing with the old version:
    cpo::uno::Sequence<beans::PropertyValue> aArgs = {
        comphelper::makePropertyValue(u"URL"_ustr, createFileURL(u"compare-table-field-old.fodt")),
        comphelper::makePropertyValue(u"NoAcceptDialog"_ustr, true),
    };
    dispatchCommand(mxComponent, u".uno:CompareDocuments"_ustr, aArgs);

    // Then the change is tracked as a whole-table delete and insert:
    const SwRedlineTable& rRedlines = getSwDoc()->getIDocumentRedlineAccess().GetRedlineTable();
    // Without the fix in place, this test would have failed with:
    // - Expected: 2
    // - Actual  : 0
    // i.e. the changed table had no tracked change at all.
    CPPUNIT_ASSERT_EQUAL(static_cast<SwRedlineTable::size_type>(2), rRedlines.size());
}

CPPUNIT_TEST_FIXTURE(SwCoreDocTest, testCompareTableRowDeleted)
{
    // Given a document whose 3-row table lost its middle row compared to the old version:
    createSwDoc("compare-table-row-deleted-new.fodt");
    SwDoc* pDoc = getSwDoc();
    const cpo::uno::Sequence<beans::PropertyValue> aArgs = {
        comphelper::makePropertyValue(u"URL"_ustr,
                                      createFileURL(u"compare-table-row-deleted-old.fodt")),
        comphelper::makePropertyValue(u"NoAcceptDialog"_ustr, true),
    };

    // When comparing with the old version:
    dispatchCommand(mxComponent, u".uno:CompareDocuments"_ustr, aArgs);

    // Then the old middle row is back in the table, tracked as a deleted row:
    // Without the fix in place, this test would have failed with:
    // - Expected: -D-
    // - Actual  : II|DDD
    // i.e. the whole new table was tracked as inserted and a copy of the old one as deleted.
    CPPUNIT_ASSERT_EQUAL(u"-D-"_ustr, GetTrackedRows(*pDoc));
    uno::Reference<text::XTextTablesSupplier> xTablesSupplier(mxComponent, uno::UNO_QUERY);
    uno::Reference<text::XTextTable> xTable(
        xTablesSupplier->getTextTables()->getByName(u"Table1"_ustr), uno::UNO_QUERY);
    uno::Reference<text::XText> xCell(xTable->getCellByName(u"B2"_ustr), uno::UNO_QUERY);
    CPPUNIT_ASSERT_EQUAL(u"B2"_ustr, xCell->getString());

    // And accepting the change removes the row:
    dispatchCommand(mxComponent, u".uno:AcceptAllTrackedChanges"_ustr, {});
    CPPUNIT_ASSERT_EQUAL(u"--"_ustr, GetTrackedRows(*pDoc));

    // And rejecting the change keeps the row as an ordinary row:
    dispatchCommand(mxComponent, u".uno:Undo"_ustr, {});
    dispatchCommand(mxComponent, u".uno:RejectAllTrackedChanges"_ustr, {});
    CPPUNIT_ASSERT_EQUAL(u"---"_ustr, GetTrackedRows(*pDoc));
    CPPUNIT_ASSERT_EQUAL(static_cast<SwRedlineTable::size_type>(0),
                         pDoc->getIDocumentRedlineAccess().GetRedlineTable().size());

    // And undoing the compare gives back the table of the document as loaded:
    dispatchCommand(mxComponent, u".uno:Undo"_ustr, {});
    dispatchCommand(mxComponent, u".uno:Undo"_ustr, {});
    CPPUNIT_ASSERT_EQUAL(u"--"_ustr, GetTrackedRows(*pDoc));
    CPPUNIT_ASSERT_EQUAL(static_cast<SwRedlineTable::size_type>(0),
                         pDoc->getIDocumentRedlineAccess().GetRedlineTable().size());
}

CPPUNIT_TEST_FIXTURE(SwCoreDocTest, testCompareTableEmptyRowAdded)
{
    // Given a document whose table has an extra empty row in the middle compared to the old
    // version:
    createSwDoc("compare-table-empty-row-new.fodt");
    SwDoc* pDoc = getSwDoc();

    // When comparing with the old version:
    cpo::uno::Sequence<beans::PropertyValue> aArgs = {
        comphelper::makePropertyValue(u"URL"_ustr, createFileURL(u"compare-table-old.fodt")),
        comphelper::makePropertyValue(u"NoAcceptDialog"_ustr, true),
    };
    dispatchCommand(mxComponent, u".uno:CompareDocuments"_ustr, aArgs);

    // Then the empty row is tracked as an inserted row:
    // Without the fix in place, this test would have failed with:
    // - Expected: -I-
    // - Actual  : III|DD
    CPPUNIT_ASSERT_EQUAL(u"-I-"_ustr, GetTrackedRows(*pDoc));

    // And undoing the compare leaves the cells of that row empty:
    dispatchCommand(mxComponent, u".uno:Undo"_ustr, {});
    uno::Reference<text::XTextTablesSupplier> xTablesSupplier(mxComponent, uno::UNO_QUERY);
    uno::Reference<text::XTextTable> xTable(
        xTablesSupplier->getTextTables()->getByName(u"Table1"_ustr), uno::UNO_QUERY);
    uno::Reference<text::XText> xCell(xTable->getCellByName(u"A2"_ustr), uno::UNO_QUERY);
    CPPUNIT_ASSERT_EQUAL(OUString(), xCell->getString());
    CPPUNIT_ASSERT_EQUAL(u"---"_ustr, GetTrackedRows(*pDoc));
}

CPPUNIT_TEST_FIXTURE(SwCoreDocTest, testCompareTableColumnAdded)
{
    // Given a document whose table has one more column than in the old version:
    createSwDoc("compare-table-column-new.fodt");

    // When comparing with the old version:
    cpo::uno::Sequence<beans::PropertyValue> aArgs = {
        comphelper::makePropertyValue(u"URL"_ustr, createFileURL(u"compare-table-old.fodt")),
        comphelper::makePropertyValue(u"NoAcceptDialog"_ustr, true),
    };
    dispatchCommand(mxComponent, u".uno:CompareDocuments"_ustr, aArgs);

    // Then the change is tracked as a whole-table delete and insert:
    CPPUNIT_ASSERT_EQUAL(u"II|DD"_ustr, GetTrackedRows(*getSwDoc()));
}

CPPUNIT_TEST_FIXTURE(SwCoreDocTest, testCompareTableRowNestedTableAtCellStart)
{
    // Given a document whose table lost a row compared to the old version, where a cell of that
    // row starts with a nested table:
    createSwDoc("compare-table-row-deleted-new.fodt");
    cpo::uno::Sequence<beans::PropertyValue> aArgs = {
        comphelper::makePropertyValue(u"URL"_ustr,
                                      createFileURL(u"compare-table-nested-at-cell-start-old.fodt")),
        comphelper::makePropertyValue(u"NoAcceptDialog"_ustr, true),
    };
    dispatchCommand(mxComponent, u".uno:CompareDocuments"_ustr, aArgs);

    // When accepting the changes:
    dispatchCommand(mxComponent, u".uno:AcceptAllTrackedChanges"_ustr, {});

    // Then the table has the rows of the new version only:
    CPPUNIT_ASSERT_EQUAL(u"--"_ustr, GetTrackedRows(*getSwDoc()));
}

CPPUNIT_TEST_FIXTURE(SwCoreDocTest, testCompareTwoTablesRowAdded)
{
    // Given a document where the first of two tables was removed and the second one gained a row,
    // compared to the old version:
    createSwDoc("compare-table-two-tables-new.fodt");

    // When comparing with the old version:
    cpo::uno::Sequence<beans::PropertyValue> aArgs = {
        comphelper::makePropertyValue(u"URL"_ustr,
                                      createFileURL(u"compare-table-two-tables-old.fodt")),
        comphelper::makePropertyValue(u"NoAcceptDialog"_ustr, true),
    };
    dispatchCommand(mxComponent, u".uno:CompareDocuments"_ustr, aArgs);

    // Then the first table is tracked as deleted, and the second one only gained a row:
    // Without the fix in place, this test would have failed with:
    // - Expected: DD|---I
    // - Actual  : IIII|DD|DDD
    // i.e. the whole new table was tracked as inserted and a copy of each old table as deleted.
    CPPUNIT_ASSERT_EQUAL(u"DD|---I"_ustr, GetTrackedRows(*getSwDoc()));
}

CPPUNIT_TEST_FIXTURE(SwCoreDocTest, testCompareTableAllCellsReworded)
{
    // Given a document with a 2x2 table where the text of every cell was reworded a little compared
    // to the old version:
    createSwDoc("compare-table-reworded-new.fodt");

    // When comparing with the old version:
    cpo::uno::Sequence<beans::PropertyValue> aArgs = {
        comphelper::makePropertyValue(u"URL"_ustr,
                                      createFileURL(u"compare-table-reworded-old.fodt")),
        comphelper::makePropertyValue(u"NoAcceptDialog"_ustr, true),
    };
    dispatchCommand(mxComponent, u".uno:CompareDocuments"_ustr, aArgs);

    // Then the changes are tracked inside the cells of one table:
    CPPUNIT_ASSERT_EQUAL(u"--"_ustr, GetTrackedRows(*getSwDoc()));
}

CPPUNIT_TEST_FIXTURE(SwCoreDocTest, testCompareTableRowReplacedAmongEditedRows)
{
    // Given a document with a 4x3 table where the second row was removed, a new row was added at
    // the end, and one cell of every other row was edited, compared to the old version:
    createSwDoc("compare-table-row-replaced-new.fodt");

    // When comparing with the old version:
    cpo::uno::Sequence<beans::PropertyValue> aArgs = {
        comphelper::makePropertyValue(u"URL"_ustr,
                                      createFileURL(u"compare-table-row-replaced-old.fodt")),
        comphelper::makePropertyValue(u"NoAcceptDialog"_ustr, true),
    };
    dispatchCommand(mxComponent, u".uno:CompareDocuments"_ustr, aArgs);

    // Then the removed row is tracked as deleted and the new row as inserted:
    // Without the fix in place, this test would have failed with:
    // - Expected: -D--I
    // - Actual  : ----
    // i.e. the rows were paired by position, and the cells of the last three rows were compared
    // with the wrong rows.
    CPPUNIT_ASSERT_EQUAL(u"-D--I"_ustr, GetTrackedRows(*getSwDoc()));
}

CPPUNIT_TEST_FIXTURE(SwCoreDocTest, testCompareTableRowsWithEmptyColumn)
{
    // Given a document with a 2-column table where the second column is empty, and where the
    // first two rows of the old version were replaced by one unrelated row:
    createSwDoc("compare-table-empty-column-new.fodt");

    // When comparing with the old version:
    cpo::uno::Sequence<beans::PropertyValue> aArgs = {
        comphelper::makePropertyValue(u"URL"_ustr,
                                      createFileURL(u"compare-table-empty-column-old.fodt")),
        comphelper::makePropertyValue(u"NoAcceptDialog"_ustr, true),
    };
    dispatchCommand(mxComponent, u".uno:CompareDocuments"_ustr, aArgs);

    // Then the new row is tracked as inserted and both old rows as deleted:
    // Without the fix in place, this test would have failed with:
    // - Expected: IDD-
    // - Actual  : -D-
    // i.e. the new row was paired with an old row only because both have an empty cell.
    CPPUNIT_ASSERT_EQUAL(u"IDD-"_ustr, GetTrackedRows(*getSwDoc()));
}

CPPUNIT_TEST_FIXTURE(SwCoreDocTest, testCompareTableLastRowsDeleted)
{
    // Given a document whose 4-row table lost its last two rows compared to the old version:
    createSwDoc("compare-table-last-rows-deleted-new.fodt");
    SwDoc* pDoc = getSwDoc();

    // When comparing with the old version:
    cpo::uno::Sequence<beans::PropertyValue> aArgs = {
        comphelper::makePropertyValue(u"URL"_ustr,
                                      createFileURL(u"compare-table-last-rows-deleted-old.fodt")),
        comphelper::makePropertyValue(u"NoAcceptDialog"_ustr, true),
    };
    dispatchCommand(mxComponent, u".uno:CompareDocuments"_ustr, aArgs);

    // Then both old rows are back at the end of the table, in their old order, tracked as deleted
    // rows:
    CPPUNIT_ASSERT_EQUAL(u"--DD"_ustr, GetTrackedRows(*pDoc));
    uno::Reference<text::XTextTablesSupplier> xTablesSupplier(mxComponent, uno::UNO_QUERY);
    uno::Reference<text::XTextTable> xTable(
        xTablesSupplier->getTextTables()->getByName(u"Table1"_ustr), uno::UNO_QUERY);
    uno::Reference<text::XText> xCell(xTable->getCellByName(u"A3"_ustr), uno::UNO_QUERY);
    CPPUNIT_ASSERT_EQUAL(u"A3"_ustr, xCell->getString());
    xCell.set(xTable->getCellByName(u"B4"_ustr), uno::UNO_QUERY);
    CPPUNIT_ASSERT_EQUAL(u"B4"_ustr, xCell->getString());

    // And accepting the changes removes the rows:
    dispatchCommand(mxComponent, u".uno:AcceptAllTrackedChanges"_ustr, {});
    CPPUNIT_ASSERT_EQUAL(u"--"_ustr, GetTrackedRows(*pDoc));

    // And undoing the compare gives back the table of the document as loaded:
    dispatchCommand(mxComponent, u".uno:Undo"_ustr, {});
    dispatchCommand(mxComponent, u".uno:Undo"_ustr, {});
    CPPUNIT_ASSERT_EQUAL(u"--"_ustr, GetTrackedRows(*pDoc));
    CPPUNIT_ASSERT_EQUAL(static_cast<SwRedlineTable::size_type>(0),
                         pDoc->getIDocumentRedlineAccess().GetRedlineTable().size());
}

CPPUNIT_TEST_FIXTURE(SwCoreDocTest, testCompareTableLastRowsReplaced)
{
    // Given a document whose 4-row table has its last three rows replaced by one unrelated row
    // compared to the old version:
    createSwDoc("compare-table-last-rows-replaced-new.fodt");

    // When comparing with the old version:
    cpo::uno::Sequence<beans::PropertyValue> aArgs = {
        comphelper::makePropertyValue(u"URL"_ustr,
                                      createFileURL(u"compare-table-last-rows-deleted-old.fodt")),
        comphelper::makePropertyValue(u"NoAcceptDialog"_ustr, true),
    };
    dispatchCommand(mxComponent, u".uno:CompareDocuments"_ustr, aArgs);

    // Then the new row is tracked as inserted, and the old rows follow it, in their old order,
    // tracked as deleted rows:
    CPPUNIT_ASSERT_EQUAL(u"-IDDD"_ustr, GetTrackedRows(*getSwDoc()));
    uno::Reference<text::XTextTablesSupplier> xTablesSupplier(mxComponent, uno::UNO_QUERY);
    uno::Reference<text::XTextTable> xTable(
        xTablesSupplier->getTextTables()->getByName(u"Table1"_ustr), uno::UNO_QUERY);
    uno::Reference<text::XText> xCell(xTable->getCellByName(u"A3"_ustr), uno::UNO_QUERY);
    CPPUNIT_ASSERT_EQUAL(u"A2"_ustr, xCell->getString());
    xCell.set(xTable->getCellByName(u"A5"_ustr), uno::UNO_QUERY);
    CPPUNIT_ASSERT_EQUAL(u"A4"_ustr, xCell->getString());
}

CPPUNIT_TEST_FIXTURE(SwCoreDocTest, testCompareTwoTablesLastRowsDeleted)
{
    // Given a document with two tables where the first one lost its last two rows and the second
    // one lost its last row, compared to the old version:
    createSwDoc("compare-table-two-tables-rows-deleted-new.fodt");

    // When comparing with the old version:
    cpo::uno::Sequence<beans::PropertyValue> aArgs = {
        comphelper::makePropertyValue(
            u"URL"_ustr, createFileURL(u"compare-table-two-tables-rows-deleted-old.fodt")),
        comphelper::makePropertyValue(u"NoAcceptDialog"_ustr, true),
    };
    dispatchCommand(mxComponent, u".uno:CompareDocuments"_ustr, aArgs);

    // Then each table gets its own old rows back at its end, in their old order, tracked as deleted
    // rows:
    CPPUNIT_ASSERT_EQUAL(u"--DD|--D"_ustr, GetTrackedRows(*getSwDoc()));
    uno::Reference<text::XTextTablesSupplier> xTablesSupplier(mxComponent, uno::UNO_QUERY);
    uno::Reference<text::XTextTable> xTable(
        xTablesSupplier->getTextTables()->getByName(u"Table1"_ustr), uno::UNO_QUERY);
    uno::Reference<text::XText> xCell(xTable->getCellByName(u"A3"_ustr), uno::UNO_QUERY);
    CPPUNIT_ASSERT_EQUAL(u"Pears"_ustr, xCell->getString());
    xCell.set(xTable->getCellByName(u"A4"_ustr), uno::UNO_QUERY);
    CPPUNIT_ASSERT_EQUAL(u"Plums"_ustr, xCell->getString());
    xTable.set(xTablesSupplier->getTextTables()->getByName(u"Table2"_ustr), uno::UNO_QUERY);
    xCell.set(xTable->getCellByName(u"A3"_ustr), uno::UNO_QUERY);
    CPPUNIT_ASSERT_EQUAL(u"Rome"_ustr, xCell->getString());
}

CPPUNIT_TEST_FIXTURE(SwCoreDocTest, testCompareTrackedInsertion)
{
    // Given a document where text that the old version lacks is already a tracked insertion by
    // another author:
    createSwDoc("compare-tracked-insertion-new.fodt");
    SwDoc* pDoc = getSwDoc();
    const SwRedlineTable& rRedlines = pDoc->getIDocumentRedlineAccess().GetRedlineTable();
    CPPUNIT_ASSERT_EQUAL(static_cast<SwRedlineTable::size_type>(1), rRedlines.size());

    // When comparing with the old version:
    cpo::uno::Sequence<beans::PropertyValue> aArgs = {
        comphelper::makePropertyValue(u"URL"_ustr,
                                      createFileURL(u"compare-tracked-insertion-old.fodt")),
        comphelper::makePropertyValue(u"NoAcceptDialog"_ustr, true),
    };
    dispatchCommand(mxComponent, u".uno:CompareDocuments"_ustr, aArgs);

    // Then that text is still one tracked insertion, by the earlier author:
    // Without the fix in place, this test would have failed with:
    // - Expected: 1
    // - Actual  : 2
    // i.e. a second insertion covered the same text.
    CPPUNIT_ASSERT_EQUAL(static_cast<SwRedlineTable::size_type>(1), rRedlines.size());
    CPPUNIT_ASSERT_EQUAL(u"Earlier Author"_ustr, rRedlines[0]->GetAuthorString());
    CPPUNIT_ASSERT_EQUAL(u" later"_ustr, rRedlines[0]->GetText());
}

CPPUNIT_TEST_FIXTURE(SwCoreDocTest, testMakeRedlineOverSameInsertion)
{
    // Given a document where " later" is a tracked insertion by one author:
    createSwDoc("compare-tracked-insertion-new.fodt");
    uno::Reference<text::XTextDocument> xTextDocument(mxComponent, uno::UNO_QUERY);
    uno::Reference<text::XText> xText = xTextDocument->getText();
    uno::Reference<text::XTextCursor> xCursor = xText->createTextCursor();
    uno::Reference<text::XParagraphCursor> xParaCursor(xCursor, uno::UNO_QUERY);
    xParaCursor->gotoNextParagraph(/*bExpand=*/false);
    xCursor->goRight(15, /*bExpand=*/false);
    xCursor->goRight(6, /*bExpand=*/true);
    CPPUNIT_ASSERT_EQUAL(u" later"_ustr, xCursor->getString());

    // When another author tracks the same text as inserted through the API:
    uno::Reference<text::XRedline> xRedline(xCursor, uno::UNO_QUERY);
    cpo::uno::Sequence<beans::PropertyValue> aProps = {
        comphelper::makePropertyValue(u"RedlineAuthor"_ustr, u"Other Author"_ustr),
    };
    // Without the fix in place, this test would have failed with an IllegalArgumentException,
    // because the redline was reported as not inserted.
    xRedline->makeRedline(u"Insert"_ustr, aProps);

    // Then the text is still one tracked insertion, by the first author:
    const SwRedlineTable& rRedlines
        = getSwDoc()->getIDocumentRedlineAccess().GetRedlineTable();
    CPPUNIT_ASSERT_EQUAL(static_cast<SwRedlineTable::size_type>(1), rRedlines.size());
    CPPUNIT_ASSERT_EQUAL(u"Earlier Author"_ustr, rRedlines[0]->GetAuthorString());
}

CPPUNIT_TEST_FIXTURE(SwCoreDocTest, testMakeRedlineOverOwnInsertion)
{
    // Given a document where " later" is a tracked insertion by one author:
    createSwDoc("compare-tracked-insertion-new.fodt");
    uno::Reference<text::XTextDocument> xTextDocument(mxComponent, uno::UNO_QUERY);
    uno::Reference<text::XText> xText = xTextDocument->getText();
    uno::Reference<text::XTextCursor> xCursor = xText->createTextCursor();
    uno::Reference<text::XParagraphCursor> xParaCursor(xCursor, uno::UNO_QUERY);
    xParaCursor->gotoNextParagraph(/*bExpand=*/false);
    xCursor->goRight(15, /*bExpand=*/false);
    xCursor->goRight(6, /*bExpand=*/true);
    CPPUNIT_ASSERT_EQUAL(u" later"_ustr, xCursor->getString());

    // When the same author tracks the same text as inserted again through the API:
    uno::Reference<text::XRedline> xRedline(xCursor, uno::UNO_QUERY);
    cpo::uno::Sequence<beans::PropertyValue> aProps = {
        comphelper::makePropertyValue(u"RedlineAuthor"_ustr, u"Earlier Author"_ustr),
    };
    // Without the fix in place, this test would have failed with an IllegalArgumentException,
    // because the redline was reported as not inserted.
    xRedline->makeRedline(u"Insert"_ustr, aProps);

    // Then the text is still one tracked insertion:
    const SwRedlineTable& rRedlines
        = getSwDoc()->getIDocumentRedlineAccess().GetRedlineTable();
    CPPUNIT_ASSERT_EQUAL(static_cast<SwRedlineTable::size_type>(1), rRedlines.size());
}

CPPUNIT_TEST_FIXTURE(SwCoreDocTest, testCompareDocumentsHeaderFooter)
{
    // Given a document with a header and a footer whose text differs from an older version, and
    // an unused page style whose header text differs too:
    createSwDoc("compare-header-new.fodt");
    SwDoc* pDoc = getSwDoc();

    // When comparing it with the older version:
    compareWith(u"compare-header-old.fodt");

    // Then make sure the header and the footer both have tracked changes, but the header of the
    // unused page style has none:
    const SwPageDesc* pUnusedDesc = pDoc->FindPageDesc(UIName(u"Unused"_ustr));
    CPPUNIT_ASSERT(pUnusedDesc);
    const SwFrameFormat* pUnusedHeaderFormat
        = pUnusedDesc->GetMaster().GetHeader().GetHeaderFormat();
    const SwNode* pUnusedHeader = &pUnusedHeaderFormat->GetContent().GetContentIdx()->GetNode();
    const SwRedlineTable& rRedlines = pDoc->getIDocumentRedlineAccess().GetRedlineTable();
    bool bHeaderRedline = false;
    bool bFooterRedline = false;
    bool bUnusedHeaderRedline = false;
    for (const SwRangeRedline* pRedline : rRedlines)
    {
        const SwNode& rNode = pRedline->Start()->GetNode();
        const SwStartNode* pHeaderStart = rNode.FindHeaderStartNode();
        bUnusedHeaderRedline |= pHeaderStart == pUnusedHeader;
        bHeaderRedline |= pHeaderStart && pHeaderStart != pUnusedHeader;
        bFooterRedline |= rNode.FindFooterStartNode() != nullptr;
    }
    // Without the fix in place, this test would have failed with:
    // - Expression: bHeaderRedline
    // i.e. only the body text was compared, so the header and the footer had no tracked changes.
    CPPUNIT_ASSERT(bHeaderRedline);
    CPPUNIT_ASSERT(bFooterRedline);
    CPPUNIT_ASSERT(!bUnusedHeaderRedline);
}

CPPUNIT_TEST_FIXTURE(SwCoreDocTest, testCompareDocumentsFootnotes)
{
    // Given a document whose footnote and endnote texts differ from an older version. The first
    // footnote is in a paragraph that is the same in both versions. The second footnote is in a
    // paragraph whose text is all new, so its anchor is deleted and inserted:
    createSwDoc("compare-footnote-new.fodt");
    SwDoc* pDoc = getSwDoc();

    // When comparing it with the older version:
    compareWith(u"compare-footnote-old.fodt");

    // Then make sure the text of each note of the new version has a tracked change:
    IDocumentRedlineAccess& rIDRA = pDoc->getIDocumentRedlineAccess();
    std::map<OUString, bool> aNoteHasRedline;
    for (const SwTextFootnote* pNote : pDoc->GetFootnoteIdxs())
    {
        SwPosition aAnchor(pNote->GetTextNode(), pNote->GetStart());
        const SwRangeRedline* pAnchorRedline = rIDRA.GetRedline(aAnchor, nullptr);
        if (pAnchorRedline && pAnchorRedline->GetType() == RedlineType::Delete)
            continue;
        const SwNodeIndex& rNoteStart = *pNote->GetStartNode();
        OUString aText = rNoteStart.GetNodes()[rNoteStart.GetIndex() + 1]->GetTextNode()->GetText();
        aNoteHasRedline[aText.getToken(0, ' ')] = noteHasRedline(*pNote);
    }
    // Without the fix in place, this test would have failed with:
    // - Expression: aNoteHasRedline[u"First"_ustr]
    // i.e. only the anchors of the notes were compared, not their text.
    CPPUNIT_ASSERT(aNoteHasRedline[u"First"_ustr]);
    CPPUNIT_ASSERT(aNoteHasRedline[u"Second"_ustr]);
    CPPUNIT_ASSERT(aNoteHasRedline[u"Endnote"_ustr]);
}

CPPUNIT_TEST_FIXTURE(SwCoreDocTest, testCompareDocumentsFootnotesTrackedBefore)
{
    // Given a document with two footnotes. The text of the first footnote differs from an older
    // version. The second footnote is the same in both versions, but its paragraph is in a tracked
    // insertion that was made before the comparison:
    createSwDoc("compare-footnote-tracked-new.fodt");
    SwDoc* pDoc = getSwDoc();

    // When comparing it with the older version:
    compareWith(u"compare-footnote-tracked-old.fodt");

    // Then make sure the text of the first footnote has a tracked change:
    const SwTextFootnote* pFirstNote = pDoc->GetFootnoteIdxs()[0];
    // Without the fix in place, this test would have failed with:
    // - Expression: noteHasRedline(*pFirstNote)
    // i.e. the tracked insertion from before the comparison was taken as one the comparison made,
    // so the notes did not add up and none of them was compared.
    CPPUNIT_ASSERT(noteHasRedline(*pFirstNote));
}

CPPUNIT_TEST_FIXTURE(SwCoreDocTest, testCompareDocumentsFootnotesTrackedDeleteBefore)
{
    // Given a document with two footnotes. The text of the first footnote differs from an older
    // version. The second footnote is the same in both versions, but its paragraph is in a tracked
    // deletion that was made before the comparison:
    createSwDoc("compare-footnote-tracked-del-new.fodt");
    SwDoc* pDoc = getSwDoc();

    // When comparing it with the older version:
    compareWith(u"compare-footnote-tracked-old.fodt");

    // Then make sure the text of the first footnote has a tracked change:
    const SwTextFootnote* pFirstNote = pDoc->GetFootnoteIdxs()[0];
    // Without the fix in place, this test would have failed with:
    // - Expression: noteHasRedline(*pFirstNote)
    // i.e. the footnote in the text deleted before the comparison was taken as a copy of an old
    // footnote, so the notes did not add up and none of them was compared.
    CPPUNIT_ASSERT(noteHasRedline(*pFirstNote));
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

CPPUNIT_TEST_FIXTURE(SwCoreDocTest, testCompareTrackedDeletion)
{
    // Given a document where text that the old version still has is already a tracked deletion by
    // another author:
    createSwDoc("compare-tracked-deletion-new.fodt");
    SwDoc* pDoc = getSwDoc();
    const SwRedlineTable& rRedlines = pDoc->getIDocumentRedlineAccess().GetRedlineTable();
    CPPUNIT_ASSERT_EQUAL(static_cast<SwRedlineTable::size_type>(1), rRedlines.size());

    // When comparing with the old version:
    cpo::uno::Sequence<beans::PropertyValue> aArgs = {
        comphelper::makePropertyValue(u"URL"_ustr,
                                      createFileURL(u"compare-tracked-deletion-old.fodt")),
        comphelper::makePropertyValue(u"NoAcceptDialog"_ustr, true),
    };
    dispatchCommand(mxComponent, u".uno:CompareDocuments"_ustr, aArgs);

    // Then that text is still there once, as one tracked deletion by the earlier author:
    CPPUNIT_ASSERT_EQUAL(u"Some words here later"_ustr, getParagraph(2)->getString());
    CPPUNIT_ASSERT_EQUAL(static_cast<SwRedlineTable::size_type>(1), rRedlines.size());
    CPPUNIT_ASSERT_EQUAL(u"Earlier Author"_ustr, rRedlines[0]->GetAuthorString());
    CPPUNIT_ASSERT_EQUAL(u" later"_ustr, rRedlines[0]->GetText());
}

CPPUNIT_TEST_FIXTURE(SwCoreDocTest, testCompareTrackedParagraphDeletion)
{
    // Given a document where a paragraph that the old version still has is already a tracked
    // deletion by another author:
    createSwDoc("compare-tracked-paragraph-deletion-new.fodt");
    SwDoc* pDoc = getSwDoc();
    const SwRedlineTable& rRedlines = pDoc->getIDocumentRedlineAccess().GetRedlineTable();
    CPPUNIT_ASSERT_EQUAL(static_cast<SwRedlineTable::size_type>(1), rRedlines.size());

    // When comparing with the old version:
    cpo::uno::Sequence<beans::PropertyValue> aArgs = {
        comphelper::makePropertyValue(
            u"URL"_ustr, createFileURL(u"compare-tracked-paragraph-deletion-old.fodt")),
        comphelper::makePropertyValue(u"NoAcceptDialog"_ustr, true),
    };
    dispatchCommand(mxComponent, u".uno:CompareDocuments"_ustr, aArgs);

    // Then that paragraph is still there once, as one tracked deletion by the earlier author:
    CPPUNIT_ASSERT_EQUAL(3, getParagraphs());
    CPPUNIT_ASSERT_EQUAL(u"Middle"_ustr, getParagraph(2)->getString());
    CPPUNIT_ASSERT_EQUAL(static_cast<SwRedlineTable::size_type>(1), rRedlines.size());
    CPPUNIT_ASSERT_EQUAL(u"Earlier Author"_ustr, rRedlines[0]->GetAuthorString());
}

CPPUNIT_TEST_FIXTURE(SwCoreDocTest, testCompareTrackedRowDeletion)
{
    // Given a document where the middle row of a table is a tracked deletion, and an old version
    // that still has that row:
    createSwDoc("compare-table-row-deleted-old.fodt");
    SwDoc* pDoc = getSwDoc();
    SwWrtShell* pWrtShell = getSwDocShell()->GetWrtShell();
    dispatchCommand(mxComponent, u".uno:TrackChanges"_ustr, {});
    pWrtShell->GotoTable(UIName(u"Table1"_ustr));
    pWrtShell->Down(/*bSelect=*/false);
    pWrtShell->DeleteRow();
    CPPUNIT_ASSERT_EQUAL(u"-D-"_ustr, GetTrackedRows(*pDoc));

    // When comparing with the old version:
    compareWith(u"compare-table-row-deleted-old.fodt");

    // Then the table still has that row once, tracked as deleted:
    CPPUNIT_ASSERT_EQUAL(u"-D-"_ustr, GetTrackedRows(*pDoc));
}

CPPUNIT_TEST_FIXTURE(SwCoreDocTest, testMakeRedlineOverSameDeletion)
{
    // Given a document where " later" is a tracked deletion by one author:
    createSwDoc("compare-tracked-deletion-new.fodt");
    uno::Reference<text::XTextDocument> xTextDocument(mxComponent, uno::UNO_QUERY);
    uno::Reference<text::XText> xText = xTextDocument->getText();
    uno::Reference<text::XTextCursor> xCursor = xText->createTextCursor();
    uno::Reference<text::XParagraphCursor> xParaCursor(xCursor, uno::UNO_QUERY);
    xParaCursor->gotoNextParagraph(/*bExpand=*/false);
    xCursor->goRight(15, /*bExpand=*/false);
    xCursor->goRight(6, /*bExpand=*/true);
    CPPUNIT_ASSERT_EQUAL(u" later"_ustr, xCursor->getString());

    // When another author tracks the same text as deleted through the API:
    uno::Reference<text::XRedline> xRedline(xCursor, uno::UNO_QUERY);
    cpo::uno::Sequence<beans::PropertyValue> aProps = {
        comphelper::makePropertyValue(u"RedlineAuthor"_ustr, u"Other Author"_ustr),
    };
    // Without the fix in place, this test would have failed with an IllegalArgumentException,
    // because the redline was reported as not inserted.
    xRedline->makeRedline(u"Delete"_ustr, aProps);

    // Then the text is still one tracked deletion, by the first author:
    const SwRedlineTable& rRedlines
        = getSwDoc()->getIDocumentRedlineAccess().GetRedlineTable();
    CPPUNIT_ASSERT_EQUAL(static_cast<SwRedlineTable::size_type>(1), rRedlines.size());
    CPPUNIT_ASSERT_EQUAL(u"Earlier Author"_ustr, rRedlines[0]->GetAuthorString());
}

CPPUNIT_TEST_FIXTURE(SwCoreDocTest, testCompareDocumentsParagraphStyleTwice)
{
    // Given a document where the paragraph has the Quote style, and an old version where it has
    // the default style:
    createSwDoc("compare-para-style-new.fodt");

    // When comparing with the old version twice:
    compareWith(u"compare-para-style-old.fodt");
    compareWith(u"compare-para-style-old.fodt");

    // Then the style change is shown once:
    const SwRedlineTable& rRedlines = getSwDoc()->getIDocumentRedlineAccess().GetRedlineTable();
    CPPUNIT_ASSERT_EQUAL(static_cast<SwRedlineTable::size_type>(1), rRedlines.size());
    CPPUNIT_ASSERT_EQUAL(RedlineType::ParagraphFormat, rRedlines[0]->GetType());
}

CPPUNIT_TEST_FIXTURE(SwCoreDocTest, testCompareDocumentsBoldTwice)
{
    // Given a document where "world" is bold, and an old version where it is not:
    createSwDoc("compare-bold-new.fodt");

    // When comparing with the old version twice:
    compareWith(u"compare-bold-old.fodt");
    compareWith(u"compare-bold-old.fodt");

    // Then the bold word is shown once as a formatting change:
    const SwRedlineTable& rRedlines = getSwDoc()->getIDocumentRedlineAccess().GetRedlineTable();
    CPPUNIT_ASSERT_EQUAL(static_cast<SwRedlineTable::size_type>(1), rRedlines.size());
    CPPUNIT_ASSERT_EQUAL(RedlineType::Format, rRedlines[0]->GetType());
}

CPPUNIT_TEST_FIXTURE(SwCoreDocTest, testMakeRedlineParagraphFormatTwice)
{
    // Given a document with a single paragraph, which is selected:
    createSwDoc();
    uno::Reference<text::XTextDocument> xTextDocument(mxComponent, uno::UNO_QUERY);
    uno::Reference<text::XText> xText = xTextDocument->getText();
    xText->setString(u"test"_ustr);
    uno::Reference<text::XTextCursor> xCursor = xText->createTextCursor();
    xCursor->gotoStart(/*bExpand=*/false);
    xCursor->gotoEnd(/*bExpand=*/true);

    // When tracking a paragraph format change on it twice through the API:
    uno::Reference<text::XRedline> xRedline(xCursor, uno::UNO_QUERY);
    cpo::uno::Sequence<beans::PropertyValue> aProps;
    xRedline->makeRedline(u"ParagraphFormat"_ustr, aProps);
    // Without the fix in place, this test would have failed with an IllegalArgumentException,
    // because the second redline was reported as not inserted.
    xRedline->makeRedline(u"ParagraphFormat"_ustr, aProps);

    // Then the paragraph has one paragraph format change:
    const SwRedlineTable& rRedlines = getSwDoc()->getIDocumentRedlineAccess().GetRedlineTable();
    CPPUNIT_ASSERT_EQUAL(static_cast<SwRedlineTable::size_type>(1), rRedlines.size());
    CPPUNIT_ASSERT_EQUAL(RedlineType::ParagraphFormat, rRedlines[0]->GetType());
}

CPPUNIT_TEST_FIXTURE(SwCoreDocTest, testCompareDocumentsTablesOff)
{
    // Given the setting to compare tables turned off:
    {
        auto pChanges = comphelper::ConfigurationChanges::create();
        officecfg::Office::Writer::Comparison::CompareTables::set(false, pChanges);
        pChanges->commit();
    }
    comphelper::ScopeGuard aGuard([] {
        auto pChanges = comphelper::ConfigurationChanges::create();
        officecfg::Office::Writer::Comparison::CompareTables::set(true, pChanges);
        pChanges->commit();
    });
    // And a document where only the text in the cells of a table was reworded:
    createSwDoc("compare-table-reworded-new.fodt");

    // When comparing with the old version:
    compareWith(u"compare-table-reworded-old.fodt");

    // Then nothing is shown as changed:
    CPPUNIT_ASSERT(getSwDoc()->getIDocumentRedlineAccess().GetRedlineTable().empty());
}

CPPUNIT_TEST_FIXTURE(SwCoreDocTest, testCompareDocumentsHeadersFootersOff)
{
    // Given the setting to compare headers and footers turned off:
    {
        auto pChanges = comphelper::ConfigurationChanges::create();
        officecfg::Office::Writer::Comparison::CompareHeadersFooters::set(false, pChanges);
        pChanges->commit();
    }
    comphelper::ScopeGuard aGuard([] {
        auto pChanges = comphelper::ConfigurationChanges::create();
        officecfg::Office::Writer::Comparison::CompareHeadersFooters::set(true, pChanges);
        pChanges->commit();
    });
    // And a document where only the text of the header and the footer differs:
    createSwDoc("compare-header-new.fodt");

    // When comparing with the old version:
    compareWith(u"compare-header-old.fodt");

    // Then nothing is shown as changed:
    CPPUNIT_ASSERT(getSwDoc()->getIDocumentRedlineAccess().GetRedlineTable().empty());
}

CPPUNIT_TEST_FIXTURE(SwCoreDocTest, testCompareDocumentsTextFramesOff)
{
    // Given the setting to compare text frames turned off:
    {
        auto pChanges = comphelper::ConfigurationChanges::create();
        officecfg::Office::Writer::Comparison::CompareTextFrames::set(false, pChanges);
        pChanges->commit();
    }
    comphelper::ScopeGuard aGuard([] {
        auto pChanges = comphelper::ConfigurationChanges::create();
        officecfg::Office::Writer::Comparison::CompareTextFrames::set(true, pChanges);
        pChanges->commit();
    });
    // And a document where only the text inside a text frame differs:
    createSwDoc("compare-frame-new.fodt");

    // When comparing with the old version:
    compareWith(u"compare-frame-old.fodt");

    // Then nothing is shown as changed:
    CPPUNIT_ASSERT(getSwDoc()->getIDocumentRedlineAccess().GetRedlineTable().empty());
}

CPPUNIT_TEST_FIXTURE(SwCoreDocTest, testCompareDocumentsCustomAuthor)
{
    // Given a custom author for the changes of a comparison:
    {
        auto pChanges = comphelper::ConfigurationChanges::create();
        officecfg::Office::Writer::Comparison::Author::set(u"Comparison Author"_ustr, pChanges);
        pChanges->commit();
    }
    comphelper::ScopeGuard aGuard([] {
        auto pChanges = comphelper::ConfigurationChanges::create();
        officecfg::Office::Writer::Comparison::Author::set(OUString(), pChanges);
        pChanges->commit();
    });
    // And a document where the text inside a text frame differs from an older version:
    createSwDoc("compare-frame-new.fodt");

    // When comparing with the old version:
    compareWith(u"compare-frame-old.fodt");

    // Then the changes have the custom author:
    const SwRedlineTable& rRedlines = getSwDoc()->getIDocumentRedlineAccess().GetRedlineTable();
    CPPUNIT_ASSERT(!rRedlines.empty());
    for (const SwRangeRedline* pRedline : rRedlines)
        CPPUNIT_ASSERT_EQUAL(u"Comparison Author"_ustr, pRedline->GetAuthorString());
}

CPPUNIT_TEST_FIXTURE(SwCoreDocTest, testCompareDocumentsCaptions)
{
    // Given a document where an image got a caption and the caption text of another image
    // changed, compared to an older version. So the new version has one text frame more:
    createSwDoc("compare-caption-new.fodt");
    SwDoc* pDoc = getSwDoc();

    // When comparing it with the older version:
    compareWith(u"compare-caption-old.fodt");

    // Then the new caption is one tracked insertion, and the changed caption has tracked changes:
    auto aFrameStart = [pDoc](const OUString& rName) -> const SwNode* {
        for (const sw::SpzFrameFormat* pFormat : *pDoc->GetSpzFrameFormats())
        {
            if (pFormat->GetName() == UIName(rName))
                return &pFormat->GetContent().GetContentIdx()->GetNode();
        }
        return nullptr;
    };
    const SwNode* pNewCaption = aFrameStart(u"Frame2"_ustr);
    const SwNode* pChangedCaption = aFrameStart(u"Frame1"_ustr);
    CPPUNIT_ASSERT(pNewCaption);
    CPPUNIT_ASSERT(pChangedCaption);
    std::vector<const SwRangeRedline*> aNewCaptionRedlines;
    bool bChangedCaptionRedline = false;
    for (const SwRangeRedline* pRedline : pDoc->getIDocumentRedlineAccess().GetRedlineTable())
    {
        const SwNode* pFly = pRedline->Start()->GetNode().FindFlyStartNode();
        if (pFly == pNewCaption)
            aNewCaptionRedlines.push_back(pRedline);
        bChangedCaptionRedline |= pFly == pChangedCaption;
    }
    // Without the fix in place, this test would have failed with:
    // - Expected: 1
    // - Actual  : 0
    // i.e. the new version had more frames, so no frame was compared.
    CPPUNIT_ASSERT_EQUAL(static_cast<size_t>(1), aNewCaptionRedlines.size());
    const SwRangeRedline* pRedline = aNewCaptionRedlines[0];
    CPPUNIT_ASSERT_EQUAL(RedlineType::Insert, pRedline->GetType());
    CPPUNIT_ASSERT_EQUAL(sal_Int32(0), pRedline->Start()->GetContentIndex());
    CPPUNIT_ASSERT_EQUAL(pRedline->End()->GetNode().GetTextNode()->Len(),
                         pRedline->End()->GetContentIndex());
    CPPUNIT_ASSERT(bChangedCaptionRedline);
}

CPPUNIT_TEST_FIXTURE(SwCoreDocTest, testCompareDocumentsNestedFrame)
{
    // Given a document with the text frames A and B, compared to an older version where B was
    // inside A. The text of both frames is the same in both versions:
    createSwDoc("compare-nested-frame-new.fodt");
    SwDoc* pDoc = getSwDoc();

    // When comparing it with the older version:
    compareWith(u"compare-nested-frame-old.fodt");

    // Then the text of the frames has no tracked changes:
    int nFrameRedlines = 0;
    for (const SwRangeRedline* pRedline : pDoc->getIDocumentRedlineAccess().GetRedlineTable())
    {
        if (pRedline->Start()->GetNode().FindFlyStartNode())
            ++nFrameRedlines;
    }
    // Without the fix in place, this test would have failed, because frame B of the new version
    // was paired with frame A of the old version, and A with B.
    CPPUNIT_ASSERT_EQUAL(0, nFrameRedlines);
}

CPPUNIT_TEST_FIXTURE(SwCoreDocTest, testCompareDocumentsNewFrameEndingWithTable)
{
    // Given a document with a new text frame, which has a paragraph and then a table as its last
    // content, compared to an older version without the frame:
    createSwDoc("compare-frame-table-new.fodt");
    SwDoc* pDoc = getSwDoc();
    const SwNode& rFrameStart
        = (*pDoc->GetSpzFrameFormats())[0]->GetContent().GetContentIdx()->GetNode();
    CPPUNIT_ASSERT(pDoc->GetNodes()[rFrameStart.EndOfSectionIndex() - 1]->IsEndNode());

    // When comparing it with the older version:
    compareWith(u"compare-frame-table-old.fodt");

    // Then all the text of the frame is tracked as inserted, and each tracked change starts and
    // ends in a paragraph:
    OUString aInserted;
    for (const SwRangeRedline* pRedline : pDoc->getIDocumentRedlineAccess().GetRedlineTable())
    {
        CPPUNIT_ASSERT(pRedline->Start()->GetNode().IsTextNode());
        CPPUNIT_ASSERT(pRedline->End()->GetNode().IsTextNode());
        if (pRedline->Start()->GetNode().FindFlyStartNode() == &rFrameStart)
        {
            CPPUNIT_ASSERT_EQUAL(RedlineType::Insert, pRedline->GetType());
            aInserted += pRedline->GetText();
        }
    }
    CPPUNIT_ASSERT(aInserted.indexOf("Before") >= 0);
    CPPUNIT_ASSERT(aInserted.indexOf("Cell") >= 0);
}

CPPUNIT_TEST_FIXTURE(SwCoreDocTest, testCompareDocumentsRenamedFrame)
{
    // Given a document with the text frames Frame8 and Frame7, compared to an older version with
    // only Frame11. Frame11 and Frame7 have the same caption, with a figure number field, and
    // Frame8 is new:
    createSwDoc("compare-renamed-frame-new.fodt");
    SwDoc* pDoc = getSwDoc();

    // When comparing it with the older version:
    compareWith(u"compare-renamed-frame-old.fodt");

    // Then only the text of the new frame is tracked as inserted:
    std::vector<OUString> aFrameRedlines;
    for (const SwRangeRedline* pRedline : pDoc->getIDocumentRedlineAccess().GetRedlineTable())
    {
        if (pRedline->Start()->GetNode().FindFlyStartNode())
            aFrameRedlines.push_back(pRedline->GetText());
    }
    // Without the fix in place, this test would have failed with:
    // - Expected: 1
    // - Actual  : 2
    // i.e. the caption of Frame7 was tracked as inserted too.
    CPPUNIT_ASSERT_EQUAL(static_cast<size_t>(1), aFrameRedlines.size());
    CPPUNIT_ASSERT(aFrameRedlines[0].indexOf("Sidebar") >= 0);
}

CPPUNIT_TEST_FIXTURE(SwCoreDocTest, testCompareTableFootnoteRenumbered)
{
    // Given a document where a footnote before a table was removed compared to the old version, so
    // the unchanged footnote in the table has a different number:
    createSwDoc("compare-table-footnote-new.fodt");

    // When comparing with the old version:
    compareWith(u"compare-table-footnote-old.fodt");

    // Then the table is not tracked, so no deleted copy of it is added:
    uno::Reference<text::XTextTablesSupplier> xTablesSupplier(mxComponent, uno::UNO_QUERY);
    uno::Reference<container::XIndexAccess> xTables(xTablesSupplier->getTextTables(),
                                                    uno::UNO_QUERY);
    // Without the fix in place, this test would have failed with:
    // - Expected: 1
    // - Actual  : 2
    // i.e. the whole table was tracked as inserted and a copy of the old one as deleted.
    CPPUNIT_ASSERT_EQUAL(sal_Int32(1), xTables->getCount());
}

CPPUNIT_TEST_FIXTURE(SwCoreDocTest, testCompareTableFootnoteAdded)
{
    // Given a document where a footnote was added to a table cell, and the text of the cell is
    // otherwise the same as in the old version:
    createSwDoc("compare-table-footnote-new.fodt");

    // When comparing with the old version:
    compareWith(u"compare-table-no-footnote.fodt");

    // Then the added footnote shows as a change, as the footnote anchor is part of the text that
    // is compared:
    CPPUNIT_ASSERT(countRedlines(RedlineType::Insert) > 0);
}

CPPUNIT_TEST_FIXTURE(SwCoreDocTest, testCompareDocumentsHeaderFooterInOneVersion)
{
    // Given a document with a header that an older version lacks, and without the footer that
    // the older version has:
    createSwDoc("compare-header-added-new.fodt");
    SwDoc* pDoc = getSwDoc();

    // When comparing it with the older version:
    compareWith(u"compare-header-added-old.fodt");

    // Then the header text is tracked as inserted, and the old footer is back with its text
    // tracked as deleted:
    const SwPageDesc& rDesc = pDoc->GetPageDesc(0);
    // Without the fix in place, this test would have failed, because the page style still had no
    // footer.
    CPPUNIT_ASSERT(rDesc.GetMaster().GetFooter().IsActive());
    const SwRedlineTable& rRedlines = pDoc->getIDocumentRedlineAccess().GetRedlineTable();
    OUString aInsertedHeaderText;
    OUString aDeletedFooterText;
    for (const SwRangeRedline* pRedline : rRedlines)
    {
        const SwNode& rNode = pRedline->Start()->GetNode();
        if (rNode.FindHeaderStartNode() && pRedline->GetType() == RedlineType::Insert)
            aInsertedHeaderText += pRedline->GetText();
        if (rNode.FindFooterStartNode() && pRedline->GetType() == RedlineType::Delete)
            aDeletedFooterText += pRedline->GetText();
    }
    CPPUNIT_ASSERT_EQUAL(u"Header text"_ustr, aInsertedHeaderText);
    CPPUNIT_ASSERT_EQUAL(u"Footer text"_ustr, aDeletedFooterText);
    // The old footer has its red background too:
    CPPUNIT_ASSERT_EQUAL(
        COL_LIGHTRED,
        rDesc.GetMaster().GetFooter().GetFooterFormat()->makeBackgroundBrushItem()->GetColor());

    // And when undoing the comparison, the page style has no footer again:
    pDoc->GetUndoManager().Undo();
    CPPUNIT_ASSERT(!pDoc->GetPageDesc(0).GetMaster().GetFooter().IsActive());
}

CPPUNIT_TEST_FIXTURE(SwCoreDocTest, testCompareDocumentsEmptyFooterInOldVersion)
{
    // Given a document without a footer, and an older version with a footer that holds no text:
    createSwDoc("compare-header-added-new.fodt");
    SwDoc* pDoc = getSwDoc();

    // When comparing it with the older version:
    compareWith(u"compare-footer-empty-old.fodt");

    // Then the page style still has no footer, because the footer has no text to track:
    CPPUNIT_ASSERT(!pDoc->GetPageDesc(0).GetMaster().GetFooter().IsActive());
}

CPPUNIT_TEST_FIXTURE(SwCoreDocTest, testCompareDocumentsSeparateHeaderInOldVersion)
{
    // Given a document whose first page and whose left pages show the right-page header, while
    // an older version has a separate first-page header "First" and a separate left-page header
    // "Left":
    createSwDoc("compare-header-shared-new.fodt");
    SwDoc* pDoc = getSwDoc();

    // When comparing it with the older version:
    compareWith(u"compare-header-shared-old.fodt");

    // Then the first-page header and the left-page header are separate again, each with the old
    // text tracked as deleted and the right-page text tracked as inserted:
    const SwPageDesc& rStandard = pDoc->GetPageDesc(0);
    const SwPageDesc* pMirrored = pDoc->FindPageDesc(UIName(u"Mirrored"_ustr));
    CPPUNIT_ASSERT(pMirrored);
    // Without the fix in place, this test would have failed, because the first-page header was
    // still shared, and the old "First" text was not compared at all.
    CPPUNIT_ASSERT(!rStandard.IsFirstShared());
    CPPUNIT_ASSERT(!pMirrored->IsHeaderShared());

    const SwRedlineTable& rRedlines = pDoc->getIDocumentRedlineAccess().GetRedlineTable();
    auto getTrackedText = [&rRedlines](const SwFrameFormat& rPageFormat, RedlineType eType)
    {
        const SwNode& rHeader
            = rPageFormat.GetHeader().GetHeaderFormat()->GetContent().GetContentIdx()->GetNode();
        OUString aText;
        for (const SwRangeRedline* pRedline : rRedlines)
        {
            if (pRedline->Start()->GetNode().FindHeaderStartNode() == &rHeader
                && pRedline->GetType() == eType)
                aText += pRedline->GetText();
        }
        return aText;
    };
    CPPUNIT_ASSERT_EQUAL(u"First"_ustr,
                         getTrackedText(rStandard.GetFirstMaster(), RedlineType::Delete));
    CPPUNIT_ASSERT_EQUAL(u"Right"_ustr,
                         getTrackedText(rStandard.GetFirstMaster(), RedlineType::Insert));
    CPPUNIT_ASSERT_EQUAL(u"Left"_ustr, getTrackedText(pMirrored->GetLeft(), RedlineType::Delete));
    CPPUNIT_ASSERT_EQUAL(u"Right"_ustr, getTrackedText(pMirrored->GetLeft(), RedlineType::Insert));
}

CPPUNIT_TEST_FIXTURE(SwCoreDocTest, testCompareDocumentsSameTextSeparateHeaderInOldVersion)
{
    // Given a document whose first page and whose left pages show the right-page header, while
    // an older version has a separate first-page header and a separate left-page header with the
    // same text as the right-page one:
    createSwDoc("compare-header-shared-new.fodt");
    SwDoc* pDoc = getSwDoc();

    // When comparing it with the older version:
    compareWith(u"compare-header-shared-same-text-old.fodt");

    // Then the first page and the left pages still show the right-page header, because there is
    // no text difference to track:
    const SwPageDesc* pMirrored = pDoc->FindPageDesc(UIName(u"Mirrored"_ustr));
    CPPUNIT_ASSERT(pMirrored);
    CPPUNIT_ASSERT(pDoc->GetPageDesc(0).IsFirstShared());
    CPPUNIT_ASSERT(pMirrored->IsHeaderShared());
}

CPPUNIT_TEST_FIXTURE(SwCoreDocTest, testCompareDocumentsKeepsStashedFirstHeader)
{
    // Given a document whose first page shows the right-page header, and whose page style keeps
    // the text "Stashed" of an earlier separate first-page header:
    createSwDoc("compare-header-shared-new.fodt");
    SwDoc* pDoc = getSwDoc();
    SwPageDesc aDesc(pDoc->GetPageDesc(0));
    aDesc.ChgFirstShare(false);
    pDoc->ChgPageDesc(0, aDesc);
    SwTextNode* pFirstHeader = getHeaderFooterTextNode(pDoc->GetPageDesc(0).GetFirstMaster(), true);
    SwPaM aFirstHeaderPaM(*pFirstHeader, 0, *pFirstHeader, pFirstHeader->Len());
    pDoc->getIDocumentContentOperations().ReplaceRange(aFirstHeaderPaM, u"Stashed"_ustr, false);
    aDesc = pDoc->GetPageDesc(0);
    aDesc.ChgFirstShare(true);
    pDoc->ChgPageDesc(0, aDesc);
    CPPUNIT_ASSERT(pDoc->GetPageDesc(0).HasStashedFormat(true, false, true));

    // When comparing it with an older version whose separate first-page header has the same text
    // as the right-page one:
    compareWith(u"compare-header-shared-same-text-old.fodt");

    // Then the page style still keeps the text of the earlier first-page header:
    const SwPageDesc& rDesc = pDoc->GetPageDesc(0);
    CPPUNIT_ASSERT(rDesc.IsFirstShared());
    const SwFrameFormat* pStashed = rDesc.GetStashedFrameFormat(true, false, true);
    CPPUNIT_ASSERT(pStashed);
    CPPUNIT_ASSERT_EQUAL(u"Stashed"_ustr, getHeaderFooterTextNode(*pStashed, true)->GetText());
}

CPPUNIT_TEST_FIXTURE(SwCoreDocTest, testCompareDocumentsHiddenFirstHeaderInOldVersion)
{
    // Given a document whose first page shows the right-page header, while an older version
    // shows no header on its first page:
    createSwDoc("compare-header-shared-new.fodt");
    SwDoc* pDoc = getSwDoc();

    // When comparing it with the older version:
    compareWith(u"compare-header-first-hidden-old.fodt");

    // Then the first-page header is separate, and all its text is tracked as inserted:
    const SwPageDesc& rDesc = pDoc->GetPageDesc(0);
    CPPUNIT_ASSERT(!rDesc.IsFirstShared());
    const SwFrameFormat* pFirstHeaderFormat = rDesc.GetFirstMaster().GetHeader().GetHeaderFormat();
    const SwNode* pFirstHeader = &pFirstHeaderFormat->GetContent().GetContentIdx()->GetNode();
    OUString aInserted;
    OUString aDeleted;
    for (const SwRangeRedline* pRedline : pDoc->getIDocumentRedlineAccess().GetRedlineTable())
    {
        if (pRedline->Start()->GetNode().FindHeaderStartNode() != pFirstHeader)
            continue;
        if (pRedline->GetType() == RedlineType::Insert)
            aInserted += pRedline->GetText();
        else
            aDeleted += pRedline->GetText();
    }
    CPPUNIT_ASSERT_EQUAL(u"Right"_ustr, aInserted);
    CPPUNIT_ASSERT(aDeleted.isEmpty());
}

CPPUNIT_TEST_FIXTURE(SwCoreDocTest, testCompareDocumentsHeaderFooterInOneVersionAccept)
{
    // Given a document with a header that an older version lacks, and without the footer that
    // the older version has, compared with the older version:
    createSwDoc("compare-header-added-new.fodt");
    SwDoc* pDoc = getSwDoc();
    compareWith(u"compare-header-added-old.fodt");

    // When accepting all changes:
    pDoc->getIDocumentRedlineAccess().AcceptAllRedline(/*bAccept=*/true);

    // Then the page style has the header of the new version and no footer:
    const SwPageDesc& rDesc = pDoc->GetPageDesc(0);
    CPPUNIT_ASSERT(rDesc.GetMaster().GetHeader().IsActive());
    // Without the fix in place, this test would have failed, because an empty footer stayed.
    CPPUNIT_ASSERT(!rDesc.GetMaster().GetFooter().IsActive());

    // And when undoing that, the footer is back with its text tracked as deleted:
    pDoc->GetUndoManager().Undo();
    CPPUNIT_ASSERT(pDoc->GetPageDesc(0).GetMaster().GetFooter().IsActive());
    bool bFooterRedline = false;
    for (const SwRangeRedline* pRedline : pDoc->getIDocumentRedlineAccess().GetRedlineTable())
        bFooterRedline |= pRedline->Start()->GetNode().FindFooterStartNode() != nullptr;
    CPPUNIT_ASSERT(bFooterRedline);

    // And when redoing it, the footer is off again:
    pDoc->GetUndoManager().Redo();
    CPPUNIT_ASSERT(!pDoc->GetPageDesc(0).GetMaster().GetFooter().IsActive());
}

CPPUNIT_TEST_FIXTURE(SwCoreDocTest, testCompareDocumentsHeaderFooterInOneVersionReject)
{
    // Given a document with a header that an older version lacks, and without the footer that
    // the older version has, compared with the older version:
    createSwDoc("compare-header-added-new.fodt");
    SwDoc* pDoc = getSwDoc();
    compareWith(u"compare-header-added-old.fodt");

    // When rejecting all changes:
    pDoc->getIDocumentRedlineAccess().AcceptAllRedline(/*bAccept=*/false);

    // Then the page style has no header, and the footer of the older version:
    const SwPageDesc& rDesc = pDoc->GetPageDesc(0);
    // Without the fix in place, this test would have failed, because an empty header stayed.
    CPPUNIT_ASSERT(!rDesc.GetMaster().GetHeader().IsActive());
    CPPUNIT_ASSERT(rDesc.GetMaster().GetFooter().IsActive());
}

CPPUNIT_TEST_FIXTURE(SwCoreDocTest, testTrackedDeletionOfAllFooterTextKeepsFooter)
{
    // Given a document with a footer whose whole text is deleted with change tracking on:
    createSwDoc("compare-header-added-old.fodt");
    SwDoc* pDoc = getSwDoc();
    deleteHeaderFooterTextWithTracking(/*bHeader=*/false);
    IDocumentRedlineAccess& rRedlineAccess = pDoc->getIDocumentRedlineAccess();
    CPPUNIT_ASSERT_EQUAL(static_cast<SwRedlineTable::size_type>(1),
                         rRedlineAccess.GetRedlineTable().size());

    // When accepting all changes:
    rRedlineAccess.AcceptAllRedline(/*bAccept=*/true);

    // Then the empty footer stays, because only a comparison switches a footer off:
    CPPUNIT_ASSERT(pDoc->GetPageDesc(0).GetMaster().GetFooter().IsActive());
}

CPPUNIT_TEST_FIXTURE(SwCoreDocTest, testCompareDocumentsUntrackedFooterInOneVersionKeepsFooter)
{
    // Given a document compared with an older version whose footer holds no text, so the
    // comparison tracks nothing in the footer:
    createSwDoc("compare-header-added-new.fodt");
    SwDoc* pDoc = getSwDoc();
    compareWith(u"compare-footer-empty-old.fodt");
    pDoc->getIDocumentRedlineAccess().AcceptAllRedline(/*bAccept=*/true);

    // And a footer that is switched on later, whose text is then deleted with change tracking on:
    SwPageDesc aDesc(pDoc->GetPageDesc(0));
    aDesc.GetMaster().SetFormatAttr(SwFormatFooter(true));
    pDoc->ChgPageDesc(0, aDesc);
    SwTextNode* pFooter = getHeaderFooterTextNode(pDoc->GetPageDesc(0).GetMaster(), false);
    SwPaM aFooterPaM(*pFooter, 0);
    pDoc->getIDocumentContentOperations().InsertString(aFooterPaM, u"Footer text"_ustr);
    deleteHeaderFooterTextWithTracking(/*bHeader=*/false);

    // When accepting all changes:
    pDoc->getIDocumentRedlineAccess().AcceptAllRedline(/*bAccept=*/true);

    // Then the empty footer stays, because the comparison tracked nothing in it:
    CPPUNIT_ASSERT(pDoc->GetPageDesc(0).GetMaster().GetFooter().IsActive());
}

CPPUNIT_TEST_FIXTURE(SwCoreDocTest, testCompareDocumentsAcceptedHeaderKeepsTrackedEmptying)
{
    // Given a document with a header that an older version lacks, compared with the older version,
    // with all changes accepted:
    createSwDoc("compare-header-added-new.fodt");
    SwDoc* pDoc = getSwDoc();
    compareWith(u"compare-header-added-old.fodt");
    IDocumentRedlineAccess& rRedlineAccess = pDoc->getIDocumentRedlineAccess();
    rRedlineAccess.AcceptAllRedline(/*bAccept=*/true);

    // When deleting all the header text with change tracking on, and accepting that:
    deleteHeaderFooterTextWithTracking(/*bHeader=*/true);
    rRedlineAccess.AcceptAllRedline(/*bAccept=*/true);

    // Then the empty header stays, because the comparison has no tracked change left in it:
    CPPUNIT_ASSERT(pDoc->GetPageDesc(0).GetMaster().GetHeader().IsActive());
}

CPPUNIT_TEST_FIXTURE(SwCoreDocTest, testCompareDocumentsHeaderFooterInOneVersionAcceptAfterUndo)
{
    // Given a document without the footer that an older version has, compared with the older
    // version, with all changes accepted and that accept undone:
    createSwDoc("compare-header-added-new.fodt");
    SwDoc* pDoc = getSwDoc();
    compareWith(u"compare-header-added-old.fodt");
    IDocumentRedlineAccess& rRedlineAccess = pDoc->getIDocumentRedlineAccess();
    rRedlineAccess.AcceptAllRedline(/*bAccept=*/true);
    pDoc->GetUndoManager().Undo();

    // When accepting all changes again:
    rRedlineAccess.AcceptAllRedline(/*bAccept=*/true);

    // Then the footer is switched off again:
    CPPUNIT_ASSERT(!pDoc->GetPageDesc(0).GetMaster().GetFooter().IsActive());
}

CPPUNIT_TEST_FIXTURE(SwCoreDocTest, testUndoneCompareKeepsTrackedEmptyingOfHeader)
{
    // Given a document with a header that an older version lacks, compared with the older version,
    // and that comparison undone:
    createSwDoc("compare-header-added-new.fodt");
    SwDoc* pDoc = getSwDoc();
    compareWith(u"compare-header-added-old.fodt");
    pDoc->GetUndoManager().Undo();

    // When deleting all the header text with change tracking on, and accepting that:
    deleteHeaderFooterTextWithTracking(/*bHeader=*/true);
    pDoc->getIDocumentRedlineAccess().AcceptAllRedline(/*bAccept=*/true);

    // Then the empty header stays, because no comparison is left in the document:
    CPPUNIT_ASSERT(pDoc->GetPageDesc(0).GetMaster().GetHeader().IsActive());
}

CPPUNIT_TEST_FIXTURE(SwCoreDocTest, testCompareDocumentsNotesInOneVersion)
{
    // Given a document with a footnote and an endnote that an older version lacks, and without a
    // footnote that the older version has. A footnote that both versions have is between the added
    // and the removed footnote, so neither of them is paired with the other:
    createSwDoc("compare-note-in-one-version-new.fodt");
    SwDoc* pDoc = getSwDoc();

    // When comparing it with the older version:
    compareWith(u"compare-note-in-one-version-old.fodt");

    // Then the text of each added note is tracked as inserted, and the text of the removed note
    // as deleted:
    std::map<OUString, OUString> aNoteRedlines;
    for (const SwRangeRedline* pRedline : pDoc->getIDocumentRedlineAccess().GetRedlineTable())
    {
        if (pRedline->Start()->GetNode().FindFootnoteStartNode())
            aNoteRedlines[pRedline->GetText()] = SwRedlineTypeToOUString(pRedline->GetType());
    }
    // Without the fix in place, this test would have failed with:
    // - Expected: Insert
    // - Actual  :
    // i.e. only the anchor of the added footnote was tracked, not its text.
    CPPUNIT_ASSERT_EQUAL(u"Insert"_ustr, aNoteRedlines[u"Added footnote"_ustr]);
    CPPUNIT_ASSERT_EQUAL(u"Insert"_ustr, aNoteRedlines[u"Added endnote"_ustr]);
    CPPUNIT_ASSERT_EQUAL(u"Delete"_ustr, aNoteRedlines[u"Removed footnote"_ustr]);
    CPPUNIT_ASSERT(!aNoteRedlines.contains(u"Kept footnote"_ustr));
}

CPPUNIT_TEST_FIXTURE(SwCoreDocTest, testCompareDocumentsNotesInOneVersionAcceptReject)
{
    // Given a document with a footnote and an endnote that an older version lacks, and without a
    // footnote that the older version has, compared with the older version:
    createSwDoc("compare-note-in-one-version-new.fodt");
    SwDoc* pDoc = getSwDoc();
    compareWith(u"compare-note-in-one-version-old.fodt");
    IDocumentRedlineAccess& rRedlineAccess = pDoc->getIDocumentRedlineAccess();
    const SwRedlineTable::size_type nRedlines = rRedlineAccess.GetRedlineTable().size();
    auto getNoteTexts = [pDoc]()
    {
        OUString aTexts;
        for (const SwTextFootnote* pNote : pDoc->GetFootnoteIdxs())
        {
            const SwNodeIndex& rStart = *pNote->GetStartNode();
            aTexts += rStart.GetNodes()[rStart.GetIndex() + 1]->GetTextNode()->GetText() + ";";
        }
        return aTexts;
    };

    // When accepting all changes:
    rRedlineAccess.AcceptAllRedline(/*bAccept=*/true);

    // Then the notes of the new version are left, with no tracked change:
    CPPUNIT_ASSERT_EQUAL(u"Added footnote;Kept footnote;Added endnote;"_ustr, getNoteTexts());
    CPPUNIT_ASSERT(rRedlineAccess.GetRedlineTable().empty());

    // And when undoing that, the tracked changes are back:
    pDoc->GetUndoManager().Undo();
    CPPUNIT_ASSERT_EQUAL(nRedlines, rRedlineAccess.GetRedlineTable().size());

    // And when rejecting all changes, the notes of the older version are left:
    rRedlineAccess.AcceptAllRedline(/*bAccept=*/false);
    CPPUNIT_ASSERT_EQUAL(u"Kept footnote;Removed footnote;"_ustr, getNoteTexts());
    CPPUNIT_ASSERT(rRedlineAccess.GetRedlineTable().empty());
}

CPPUNIT_TEST_FIXTURE(SwCoreDocTest, testCompareDocumentsDeletionsAroundParagraphEnd)
{
    // Given a document where text was deleted at the end of a paragraph and at the start of the
    // next one, and the paragraph break between them is in both versions:
    createSwDoc("compare-paragraph-ends-new.fodt");

    // When comparing with the old version:
    compareWith(u"compare-paragraph-ends-old.fodt");

    // Then only the two deletions are tracked, and the paragraph break is not:
    const SwRedlineTable& rRedlines = getSwDoc()->getIDocumentRedlineAccess().GetRedlineTable();
    // Without the fix in place, this test would have failed with:
    // - Expected: 2
    // - Actual  : 3
    // i.e. the paragraph break between the deletions was tracked as inserted.
    CPPUNIT_ASSERT_EQUAL(static_cast<SwRedlineTable::size_type>(2), rRedlines.size());
    for (const SwRangeRedline* pRedline : rRedlines)
        CPPUNIT_ASSERT_EQUAL(RedlineType::Delete, pRedline->GetType());
}

CPPUNIT_TEST_FIXTURE(SwCoreDocTest, testCompareChangedWordWithOtherRsids)
{
    // Given a document where one word of a paragraph changed, and the paragraph and all its
    // characters have other RSIDs than in the old version, which has the same RsidRoot:
    createSwDoc("compare-word-rsid-new.fodt");

    // When comparing it with the older version:
    compareWith(u"compare-word-rsid-old.fodt");

    // Then only the changed word is shown as deleted and inserted:
    // Without the fix in place, this test would have failed with:
    // - Expected: sleepy
    // - Actual  : The quick brown fox jumps over the sleepy dog near the bank of the river.
    // i.e. the whole paragraph was shown as deleted and inserted again.
    CPPUNIT_ASSERT_EQUAL(size_t(1), countRedlines(RedlineType::Delete));
    CPPUNIT_ASSERT_EQUAL(size_t(1), countRedlines(RedlineType::Insert));
    const SwRedlineTable& rRedlines = getSwDoc()->getIDocumentRedlineAccess().GetRedlineTable();
    for (const SwRangeRedline* pRedline : rRedlines)
    {
        CPPUNIT_ASSERT_EQUAL(pRedline->GetType() == RedlineType::Delete ? u"lazy"_ustr
                                                                         : u"sleepy"_ustr,
                             pRedline->GetText());
    }
}

CPPUNIT_TEST_FIXTURE(SwCoreDocTest, testCompareSplitParagraph)
{
    // Given a document where a paragraph of the old version was split in two, which gives both
    // parts a new paragraph RSID:
    createSwDoc("compare-split-paragraph-new.fodt");

    // When comparing it with the older version:
    compareWith(u"compare-split-paragraph-old.fodt");

    // Then only the paragraph break is shown as inserted:
    // Without the fix in place, this test would have failed with:
    // - Expected: 1
    // - Actual  : 2
    // i.e. the paragraph was shown as deleted and both parts as inserted.
    const SwRedlineTable& rRedlines = getSwDoc()->getIDocumentRedlineAccess().GetRedlineTable();
    CPPUNIT_ASSERT_EQUAL(static_cast<SwRedlineTable::size_type>(1), rRedlines.size());
    CPPUNIT_ASSERT_EQUAL(RedlineType::Insert, rRedlines[0]->GetType());

    // And rejecting it joins the two parts again:
    getSwDoc()->getIDocumentRedlineAccess().AcceptAllRedline(/*bAccept=*/false);
    CPPUNIT_ASSERT_EQUAL(u"Integer sodales tincidunt tristique. Sed a metus posuere, adipiscing "
                         "nunc et, viverra odio. Cras sodales nisl sed orci mattis iaculis. Nunc "
                         "eget dolor accumsan, pharetra risus a, vestibulum mauris."_ustr,
                         getParagraph(1)->getString());
}

CPPUNIT_TEST_FIXTURE(SwCoreDocTest, testCompareSplitParagraphFormatting)
{
    // Given a document where a paragraph of the old version was split in two, and the second
    // part was made bold:
    createSwDoc("compare-split-paragraph-bold-new.fodt");

    // When comparing it with the older version and rejecting all the changes:
    compareWith(u"compare-split-paragraph-old.fodt");
    getSwDoc()->getIDocumentRedlineAccess().AcceptAllRedline(/*bAccept=*/false);

    // Then the text of the second part is not bold anymore:
    uno::Reference<text::XTextRange> xParagraph = getParagraph(1);
    uno::Reference<text::XTextCursor> xCursor
        = xParagraph->getText()->createTextCursorByRange(xParagraph->getEnd());
    xCursor->goLeft(1, /*bExpand=*/true);
    uno::Reference<beans::XPropertySet> xEnd(xCursor, uno::UNO_QUERY);
    // Without the fix in place, this test would have failed with:
    // - Expected: 100
    // - Actual  : 150
    // i.e. the second part stayed bold.
    CPPUNIT_ASSERT_EQUAL(awt::FontWeight::NORMAL, getProperty<float>(xEnd, u"CharWeight"_ustr));
}

CPPUNIT_TEST_FIXTURE(SwCoreDocTest, testCompareSplitParagraphPageBreak)
{
    // Given a document where a paragraph with a page break before it, keep with next paragraph and
    // do not split paragraph was split in two, so that only the first part has them, which is what
    // splitting a paragraph does:
    createSwDoc("compare-split-paragraph-page-break-new.fodt");

    // When comparing it with the older version:
    compareWith(u"compare-split-paragraph-page-break-old.fodt");

    // Then only the paragraph break is shown as inserted, and no formatting change:
    // Without the fix in place, this test would have failed with:
    // - Expected: 1
    // - Actual  : 2
    // i.e. the break settings were compared on the second part, which got a paragraph formatting
    // change too.
    const SwRedlineTable& rRedlines = getSwDoc()->getIDocumentRedlineAccess().GetRedlineTable();
    CPPUNIT_ASSERT_EQUAL(static_cast<SwRedlineTable::size_type>(1), rRedlines.size());
    CPPUNIT_ASSERT_EQUAL(RedlineType::Insert, rRedlines[0]->GetType());
}

CPPUNIT_TEST_FIXTURE(SwCoreDocTest, testCompareDocumentsFootnotesEndnotesOff)
{
    // Given the setting to compare footnotes and endnotes turned off:
    ScopedConfigValue<officecfg::Office::Writer::Comparison::CompareFootnotesEndnotes>
        aCompareFootnotesEndnotes(false);
    // And a document where only the text of a footnote and of an endnote differs:
    createSwDoc("compare-notes-only-new.fodt");

    // When comparing with the old version:
    compareWith(u"compare-notes-only-old.fodt");

    // Then nothing is shown as changed:
    // Without the fix in place, this test would have failed, because the changed text of both
    // notes was tracked.
    CPPUNIT_ASSERT(getSwDoc()->getIDocumentRedlineAccess().GetRedlineTable().empty());
}

CPPUNIT_TEST_FIXTURE(SwCoreDocTest, testCompareDocumentsMovedTextFar)
{
    // Given a document where a paragraph moved from the start to the end, past 15 other
    // paragraphs that each have a changed word, so 30 tracked changes are between its old and its
    // new place:
    createSwDoc("compare-moved-far-new.fodt");

    // When comparing with the old version:
    compareWith(u"compare-moved-far-old.fodt");

    // Then the deletion and the insertion of the paragraph are one move:
    std::vector<const SwRangeRedline*> aMoved;
    for (const SwRangeRedline* pRedline : getSwDoc()->getIDocumentRedlineAccess().GetRedlineTable())
    {
        if (pRedline->GetText().indexOf("The quick brown fox jumps.") >= 0)
            aMoved.push_back(pRedline);
    }
    CPPUNIT_ASSERT_EQUAL(size_t(2), aMoved.size());
    // Without the fix in place, this test would have failed, because a deletion pairs as moved
    // only with an insertion close to it among the tracked changes.
    CPPUNIT_ASSERT(aMoved[0]->IsMoved());
    CPPUNIT_ASSERT_EQUAL(aMoved[0]->GetMoved(), aMoved[1]->GetMoved());
}

CPPUNIT_TEST_FIXTURE(SwCoreDocTest, testCompareDocumentsMovedTextFarOldChange)
{
    // Given Alice as the author of the comparison:
    ScopedConfigValue<officecfg::Office::Writer::Comparison::Author> aAuthor(u"Alice"_ustr);
    // And a document where Alice deleted the first paragraph with change tracking a long time ago,
    // and the same text is at the end, 25 changed paragraphs away, where the old version has no
    // such paragraph:
    createSwDoc("compare-moved-far-tracked-new.fodt");

    // When comparing with the old version:
    compareWith(u"compare-moved-far-tracked-old.fodt");

    // Then the deletion of Alice and the insertion of the comparison at the end are one move:
    const SwRangeRedline* pDeletion = nullptr;
    const SwRangeRedline* pInsertion = nullptr;
    for (const SwRangeRedline* pRedline : getSwDoc()->getIDocumentRedlineAccess().GetRedlineTable())
    {
        if (pRedline->GetText().indexOf("The quick brown fox jumps.") < 0)
            continue;
        if (pRedline->GetType() == RedlineType::Delete)
            pDeletion = pRedline;
        else if (pRedline->GetType() == RedlineType::Insert)
            pInsertion = pRedline;
    }
    CPPUNIT_ASSERT(pDeletion);
    CPPUNIT_ASSERT(pInsertion);
    // Without the fix in place, this test would have failed, because a change that the document
    // had before paired only with a change of the comparison close to it among the tracked changes.
    CPPUNIT_ASSERT(pDeletion->IsMoved());
    CPPUNIT_ASSERT_EQUAL(pDeletion->GetMoved(), pInsertion->GetMoved());
}

CPPUNIT_TEST_FIXTURE(SwCoreDocTest, testCompareDocumentsMovedTextSplitOldChange)
{
    // Given Alice as the author of the comparison:
    ScopedConfigValue<officecfg::Office::Writer::Comparison::Author> aAuthor(u"Alice"_ustr);
    // And a document where Alice deleted the paragraph at the start with change tracking, and
    // inserted two paragraphs at the end, the second one with the same text as the deleted one,
    // 25 changed paragraphs away:
    createSwDoc("compare-moved-split-new.fodt");

    // When comparing with an old version that has one more paragraph between the two inserted
    // ones, so the comparison splits the insertion of Alice in two:
    compareWith(u"compare-moved-split-old.fodt");

    // Then the deletion of Alice is still not a move, because both sides are changes that the
    // document had before:
    const SwRangeRedline* pDeletion = nullptr;
    for (const SwRangeRedline* pRedline : getSwDoc()->getIDocumentRedlineAccess().GetRedlineTable())
    {
        if (pRedline->GetType() == RedlineType::Delete
            && pRedline->GetText().indexOf("The quick brown fox jumps.") >= 0)
            pDeletion = pRedline;
    }
    CPPUNIT_ASSERT(pDeletion);
    // Without the fix in place, this test would have failed, because the second part of the
    // insertion of Alice counted as a change of the comparison and paired with the deletion.
    CPPUNIT_ASSERT(!pDeletion->IsMoved());
}

CPPUNIT_TEST_FIXTURE(SwCoreDocTest, testTrackedMoveKeepsItsPartner)
{
    // Given a document where Alice moved the first paragraph to the end of the last one with change
    // tracking on, and the last paragraph has the same text once more:
    createSwDoc("tracked-move-text-twice.fodt");
    moveFirstParagraphToEndAsAlice();
    SwDoc* pDoc = getSwDoc();
    const SwRedlineTable& rRedlines = pDoc->getIDocumentRedlineAccess().GetRedlineTable();
    CPPUNIT_ASSERT_EQUAL(static_cast<SwRedlineTable::size_type>(2), rRedlines.size());
    CPPUNIT_ASSERT(rRedlines[0]->IsMoved());

    // When Alice deletes the other copy of the text, next to the moved text:
    auto aAuthorGuard = setRedlineAuthorAlice();
    SwTextNode* pLast = pDoc->GetNodes()[pDoc->GetNodes().GetEndOfContent().GetIndex() - 1]
                            ->GetTextNode();
    const OUString aCopy = u"The quick brown fox jumps."_ustr;
    const sal_Int32 nCopyStart = pLast->GetText().indexOf(aCopy);
    SwPaM aCopyPaM(*pLast, nCopyStart, *pLast, nCopyStart + aCopy.getLength());
    pDoc->getIDocumentContentOperations().DeleteAndJoin(aCopyPaM);

    // Then the move of Alice keeps both of its sides, and the new deletion is not a move:
    CPPUNIT_ASSERT_EQUAL(static_cast<SwRedlineTable::size_type>(3), rRedlines.size());
    // Without the fix in place, this test would have failed, because the new deletion took the
    // moved insertion away from the moved deletion.
    CPPUNIT_ASSERT(!rRedlines[1]->IsMoved());
    CPPUNIT_ASSERT_EQUAL(rRedlines[0]->GetMoved(), rRedlines[2]->GetMoved());
}

CPPUNIT_TEST_FIXTURE(SwCoreDocTest, testCompareDocumentsMovedTextOff)
{
    // Given the setting to detect moved text turned off:
    ScopedConfigValue<officecfg::Office::Writer::Comparison::DetectMovedText> aDetectMovedText(
        false);
    // And a document where a paragraph moved two paragraphs down:
    createSwDoc("compare-moved-near-new.fodt");

    // When comparing with the old version:
    compareWith(u"compare-moved-near-old.fodt");

    // Then the paragraph is a deletion and an insertion, not a move:
    const SwRedlineTable& rRedlines = getSwDoc()->getIDocumentRedlineAccess().GetRedlineTable();
    CPPUNIT_ASSERT_EQUAL(static_cast<SwRedlineTable::size_type>(2), rRedlines.size());
    // Without the fix in place, this test would have failed, because the comparison marked the
    // paragraph as moved whatever the setting.
    CPPUNIT_ASSERT(!rRedlines[0]->IsMoved());
    CPPUNIT_ASSERT(!rRedlines[1]->IsMoved());
}

CPPUNIT_TEST_FIXTURE(SwCoreDocTest, testCompareDocumentsMovedTextOffKeepsExistingMove)
{
    // Given the setting to detect moved text turned off:
    ScopedConfigValue<officecfg::Office::Writer::Comparison::DetectMovedText> aDetectMovedText(
        false);
    // And a document where Alice moved the first paragraph to the end of the last one with change
    // tracking on:
    createSwDoc("compare-moved-near-new.fodt");
    moveFirstParagraphToEndAsAlice();
    const SwRedlineTable& rRedlines = getSwDoc()->getIDocumentRedlineAccess().GetRedlineTable();
    CPPUNIT_ASSERT_EQUAL(static_cast<SwRedlineTable::size_type>(2), rRedlines.size());
    CPPUNIT_ASSERT(rRedlines[0]->IsMoved());

    // When comparing with an old version whose last paragraph has only part of Alice's moved text,
    // so the comparison splits Alice's insertion:
    compareWith(u"compare-moved-existing-old.fodt");

    // Then all the changes of Alice are still a move:
    size_t nAliceChanges = 0;
    for (const SwRangeRedline* pRedline : rRedlines)
    {
        if (pRedline->GetAuthorString() != "Alice")
            continue;
        ++nAliceChanges;
        // Without the fix in place, this test would have failed, because taking away the moves of
        // the comparison also took away the move of Alice.
        CPPUNIT_ASSERT(pRedline->IsMoved());
    }
    CPPUNIT_ASSERT_EQUAL(size_t(3), nAliceChanges);
}

CPPUNIT_TEST_FIXTURE(SwCoreDocTest, testCompareDocumentsMovedTextOffKeepsMoveOfSameAuthor)
{
    // Given the setting to detect moved text turned off, and Alice as the author of the
    // comparison:
    ScopedConfigValue<officecfg::Office::Writer::Comparison::DetectMovedText> aDetectMovedText(
        false);
    ScopedConfigValue<officecfg::Office::Writer::Comparison::Author> aAuthor(u"Alice"_ustr);
    // And a document where Alice moved the first paragraph to the end of the last one with change
    // tracking on:
    createSwDoc("compare-moved-near-new.fodt");
    moveFirstParagraphToEndAsAlice();
    const SwRedlineTable& rRedlines = getSwDoc()->getIDocumentRedlineAccess().GetRedlineTable();
    CPPUNIT_ASSERT_EQUAL(static_cast<SwRedlineTable::size_type>(2), rRedlines.size());
    const SwRangeRedline* pMovedFrom = rRedlines[0];
    const SwRangeRedline* pMovedTo = rRedlines[1];

    // When comparing with an old version that has one more paragraph with the moved text, so the
    // comparison deletes the same text next to Alice's move:
    compareWith(u"compare-moved-existing-twice-old.fodt");

    // Then the move of Alice still has both of its sides:
    CPPUNIT_ASSERT(std::find(rRedlines.begin(), rRedlines.end(), pMovedFrom) != rRedlines.end());
    CPPUNIT_ASSERT(std::find(rRedlines.begin(), rRedlines.end(), pMovedTo) != rRedlines.end());
    // Without the fix in place, this test would have failed, because the deletion of the
    // comparison took the moved insertion away from Alice's deletion.
    CPPUNIT_ASSERT(pMovedTo->IsMoved());
    CPPUNIT_ASSERT_EQUAL(pMovedFrom->GetMoved(), pMovedTo->GetMoved());
}

CPPUNIT_TEST_FIXTURE(SwCoreDocTest, testCompareDocumentsMovedTextRedo)
{
    // Given a document where a paragraph moved two paragraphs down:
    createSwDoc("compare-moved-near-new.fodt");
    SwDoc* pDoc = getSwDoc();
    compareWith(u"compare-moved-near-old.fodt");
    const SwRedlineTable& rRedlines = pDoc->getIDocumentRedlineAccess().GetRedlineTable();
    CPPUNIT_ASSERT_EQUAL(static_cast<SwRedlineTable::size_type>(2), rRedlines.size());
    CPPUNIT_ASSERT(rRedlines[0]->IsMoved());

    // When undoing the comparison and doing it again:
    pDoc->GetUndoManager().Undo();
    CPPUNIT_ASSERT(rRedlines.empty());
    pDoc->GetUndoManager().Redo();

    // Then the paragraph is a move again:
    CPPUNIT_ASSERT_EQUAL(static_cast<SwRedlineTable::size_type>(2), rRedlines.size());
    // Without the fix in place, this test would have failed, because the comparison came back
    // as a plain deletion and insertion.
    CPPUNIT_ASSERT(rRedlines[0]->IsMoved());
    CPPUNIT_ASSERT_EQUAL(rRedlines[0]->GetMoved(), rRedlines[1]->GetMoved());
}

CPPUNIT_TEST_FIXTURE(SwCoreDocTest, testCompareDocumentsMovedTextUndoOldChange)
{
    // Given Alice as the author of the comparison:
    ScopedConfigValue<officecfg::Office::Writer::Comparison::Author> aAuthor(u"Alice"_ustr);
    // And a document whose last paragraph Alice inserted with change tracking:
    createSwDoc("compare-moved-near-new.fodt");
    SwDoc* pDoc = getSwDoc();
    {
        SwNodeIndex aLastIndex(pDoc->GetNodes().GetEndOfContent(), -1);
        SwTextNode* pLast = aLastIndex.GetNode().GetTextNode();
        const OUString aText = pLast->GetText();
        SwPaM aAll(*pLast, 0, *pLast, pLast->Len());
        pDoc->getIDocumentContentOperations().DeleteAndJoin(aAll);
        auto aAuthorGuard = setRedlineAuthorAlice();
        pDoc->getIDocumentRedlineAccess().SetRedlineFlags(
            RedlineFlags::On | RedlineFlags::ShowInsert | RedlineFlags::ShowDelete);
        SwPaM aEnd(*pLast, 0);
        pDoc->getIDocumentContentOperations().InsertString(aEnd, aText);
    }
    const SwRedlineTable& rRedlines = pDoc->getIDocumentRedlineAccess().GetRedlineTable();
    CPPUNIT_ASSERT_EQUAL(static_cast<SwRedlineTable::size_type>(1), rRedlines.size());
    const SwRangeRedline* pInsertion = rRedlines[0];

    // When comparing with an old version that has the inserted text at the start, so the comparison
    // pairs its deletion there with the insertion of Alice, and undoing the comparison:
    compareWith(u"compare-moved-near-old.fodt");
    CPPUNIT_ASSERT(pInsertion->IsMoved());
    pDoc->GetUndoManager().Undo();

    // Then the insertion of Alice is not a move any more:
    const SwRangeRedline* pAliceInsertion = nullptr;
    for (const SwRangeRedline* pRedline : rRedlines)
    {
        if (pRedline->GetType() == RedlineType::Insert
            && pRedline->GetText() == "The quick brown fox jumps.")
            pAliceInsertion = pRedline;
    }
    CPPUNIT_ASSERT(pAliceInsertion);
    // Without the fix in place, this test would have failed, because undo kept the move id that
    // the comparison gave to the insertion of Alice.
    CPPUNIT_ASSERT(!pAliceInsertion->IsMoved());
}

CPPUNIT_TEST_FIXTURE(SwCoreDocTest, testCompareDocumentsTablesOffMovedTable)
{
    // Given the setting to compare tables turned off:
    ScopedConfigValue<officecfg::Office::Writer::Comparison::CompareTables> aCompareTables(false);
    // And a document where the table after the first paragraph was deleted, and another table was
    // inserted two paragraphs further down:
    createSwDoc("compare-table-moved-new.fodt");

    // When comparing with the old version:
    compareWith(u"compare-table-moved-old.fodt");

    // Then nothing is shown as changed:
    // Without the fix in place, this test would have failed, because the old table was shown as
    // deleted and the new table as inserted.
    CPPUNIT_ASSERT(getSwDoc()->getIDocumentRedlineAccess().GetRedlineTable().empty());
}

CPPUNIT_TEST_FIXTURE(SwCoreDocTest, testCompareDocumentsTablesOffDeletedAroundTable)
{
    // Given the setting to compare tables turned off:
    ScopedConfigValue<officecfg::Office::Writer::Comparison::CompareTables> aCompareTables(false);
    // And a document where a table and a paragraph above and below it were deleted:
    createSwDoc("compare-table-deleted-between-new.fodt");

    // When comparing with the old version:
    compareWith(u"compare-table-deleted-between-old.fodt");

    // Then the two paragraphs are shown in their order, and the table is not:
    SwDoc* pDoc = getSwDoc();
    // Without the fix in place, this test would have failed with:
    // - Expected: 0
    // - Actual  : 1
    // i.e. the old table was copied into the document and shown as deleted.
    CPPUNIT_ASSERT_EQUAL(static_cast<size_t>(0), pDoc->GetTableFrameFormatCount(/*bUsed=*/true));
    CPPUNIT_ASSERT_EQUAL(u"Before"_ustr, getParagraph(1)->getString());
    CPPUNIT_ASSERT_EQUAL(u"Deleted above the table"_ustr, getParagraph(2)->getString());
    CPPUNIT_ASSERT_EQUAL(u"Deleted below the table"_ustr, getParagraph(3)->getString());
    CPPUNIT_ASSERT_EQUAL(u"After"_ustr, getParagraph(4)->getString());

    // And accepting all changes removes both of them, because they are tracked as deleted:
    pDoc->getIDocumentRedlineAccess().AcceptAllRedline(/*bAccept=*/true);
    CPPUNIT_ASSERT_EQUAL(2, getParagraphs());
}

CPPUNIT_TEST_FIXTURE(SwCoreDocTest, testCellStyleChangeStaysInItsDocument)
{
    // Given a new document, which shares its table styles with the other documents:
    createSwDoc();
    const uno::Reference<style::XStyle> xStyle
        = getStyles(u"CellStyles"_ustr)->getStyleByName(u"Default Style.1"_ustr);

    // When changing one of its cell styles:
    const Color aOriginal = getProperty<Color>(xStyle, u"BackColor"_ustr);
    CPPUNIT_ASSERT(aOriginal != COL_LIGHTRED);
    xStyle->setPropertyValue(u"BackColor"_ustr, uno::Any(COL_LIGHTRED));
    CPPUNIT_ASSERT_EQUAL(COL_LIGHTRED, getProperty<Color>(xStyle, u"BackColor"_ustr));

    // Then the same style of another new document does not change:
    mxComponent2 = loadFromDesktop(u"private:factory/swriter"_ustr);
    const uno::Reference<style::XStyle> xOther
        = mxComponent2.queryThrow<style::XStyleFamiliesSupplier>()
              ->getStyleFamilies()
              ->getStyleFamilyByName(u"CellStyles"_ustr)
              ->getStyleByName(u"Default Style.1"_ustr);
    // Without the fix in place, this was the red of the first document
    CPPUNIT_ASSERT_EQUAL(aOriginal, getProperty<Color>(xOther, u"BackColor"_ustr));
    CPPUNIT_ASSERT(!xOther->isUserDefined());
}

CPPUNIT_TEST_FIXTURE(SwCoreDocTest, testTableStyleUpdateStaysInItsDocument)
{
    // Given a new document, which shares its table styles with the other documents:
    createSwDoc();
    const TableStyleName aName(u"Plain Table 1"_ustr);

    // When updating one of its table styles:
    SwTableAutoFormat aChanged(aName);
    const SvxBrushItem aRed(COL_LIGHTRED, RES_BACKGROUND);
    aChanged.GetBoxFormat(0).GetProps().SetBackground(aRed);
    getSwDoc()->ChgTableStyle(aName, aChanged);
    auto getBackground = [&aName](SwDoc& rDoc) {
        const SwTableAutoFormat* pStyle = rDoc.GetTableStyles().FindAutoFormat(aName);
        CPPUNIT_ASSERT(pStyle);
        return pStyle->GetBoxFormat(0).GetProps().GetBackground().GetColor();
    };
    CPPUNIT_ASSERT_EQUAL(COL_LIGHTRED, getBackground(*getSwDoc()));

    // Then the same style of another new document does not change:
    mxComponent2 = loadFromDesktop(u"private:factory/swriter"_ustr);
    SwDoc* pOther = dynamic_cast<SwXTextDocument&>(*mxComponent2).GetDocShell()->GetDoc();
    CPPUNIT_ASSERT(getBackground(*pOther) != COL_LIGHTRED);
}

CPPUNIT_TEST_FIXTURE(SwCoreDocTest, testCompareDocumentsTablesOffDeletedAroundTableAtEnd)
{
    // Given the setting to compare tables turned off:
    ScopedConfigValue<officecfg::Office::Writer::Comparison::CompareTables> aCompareTables(false);
    // And a document where a table and a paragraph above and below it were deleted at the end of
    // the text:
    createSwDoc("compare-table-deleted-at-end-new.fodt");

    // When comparing with the old version:
    compareWith(u"compare-table-deleted-at-end-old.fodt");

    // Then the two deleted paragraphs are shown in their order:
    CPPUNIT_ASSERT_EQUAL(u"Before"_ustr, getParagraph(1)->getString());
    CPPUNIT_ASSERT_EQUAL(u"Deleted above the table"_ustr, getParagraph(2)->getString());
    CPPUNIT_ASSERT_EQUAL(u"Deleted below the table"_ustr, getParagraph(3)->getString());

    // And accepting all changes removes both of them, because they are tracked as deleted:
    getSwDoc()->getIDocumentRedlineAccess().AcceptAllRedline(/*bAccept=*/true);
    // Without the fix in place, this test would have failed with:
    // - Expected: 1
    // - Actual  : 2
    // i.e. an empty paragraph was left at the end of the document.
    CPPUNIT_ASSERT_EQUAL(1, getParagraphs());
}

CPPUNIT_PLUGIN_IMPLEMENT();

/* vim:set shiftwidth=4 softtabstop=4 expandtab: */
