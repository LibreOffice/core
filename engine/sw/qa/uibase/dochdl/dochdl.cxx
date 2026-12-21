/* -*- Mode: C++; tab-width: 4; indent-tabs-mode: nil; c-basic-offset: 4 -*- */
/*
 * This file is part of the Collabora Office project.
 *
 * This Source Code Form is subject to the terms of the Mozilla Public
 * License, v. 2.0. If a copy of the MPL was not distributed with this
 * file, You can obtain one at http://mozilla.org/MPL/2.0/.
 */

#include <swmodeltestbase.hxx>

#include <vcl/dibtools.hxx>
#include <vcl/transfer.hxx>
#include <svtools/stringtransfer.hxx>
#include <comphelper/classids.hxx>
#include <comphelper/kit.hxx>
#include <editeng/wghtitem.hxx>
#include <editeng/postitem.hxx>
#include <editeng/udlnitem.hxx>
#include <cppuhelper/implbase.hxx>
#include <com/sun/star/datatransfer/UnsupportedFlavorException.hpp>
#include <com/sun/star/drawing/XDrawPageSupplier.hpp>
#include <com/sun/star/lang/XMultiServiceFactory.hpp>
#include <svx/svdpage.hxx>
#include <test/helper/transferable.hxx>

#include <doc.hxx>
#include <drawdoc.hxx>
#include <docsh.hxx>
#include <flyenum.hxx>
#include <swdtflvr.hxx>
#include <wrtsh.hxx>
#include <view.hxx>
#include <fmtanchr.hxx>
#include <fmtfsize.hxx>
#include <fmtinfmt.hxx>
#include <IDocumentDrawModelAccess.hxx>
#include <IDocumentMarkAccess.hxx>
#include <IMark.hxx>
#include <ndtxt.hxx>
#include <txatbase.hxx>
#include <unotxdoc.hxx>

using namespace css;
using namespace ::cpo;
using namespace ::cpo::uno;

/// Covers sw/source/uibase/dochdl/ fixes.
class SwUibaseDochdlTest : public SwModelTestBase
{
};

CPPUNIT_TEST_FIXTURE(SwUibaseDochdlTest, testSelectPasteFormat)
{
    // Create a new document and cut a character.
    createSwDoc();
    SwDocShell* pDocShell = getSwDocShell();
    SwWrtShell* pWrtShell = pDocShell->GetWrtShell();
    pWrtShell->Insert2(u"x"_ustr);
    pWrtShell->Left(SwCursorSkipMode::Chars, /*bSelect=*/true, 1, /*bBasicCall=*/false);
    rtl::Reference<SwTransferable> pTransfer = new SwTransferable(*pWrtShell);
    pTransfer->Cut();

    // Decide what format to use when doing a Writer->Writer paste and both RTF and ODF is an
    // available format.
    TransferableDataHelper aHelper(pTransfer);
    sal_uInt8 nAction = EXCHG_OUT_ACTION_INSERT_STRING;
    SotClipboardFormatId nFormat = SotClipboardFormatId::RICHTEXT;
    SwTransferable::SelectPasteFormat(aHelper, SotExchangeDest::SWDOC_FREE_AREA, nAction, nFormat);

    CPPUNIT_ASSERT_EQUAL(EXCHG_OUT_ACTION_INSERT_OLE, nAction);
    // Without the accompanying fix in place, this test would have failed with:
    // - Expected: 85 (EMBED_SOURCE)
    // - Actual  : 145 (RICHTEXT)
    // i.e. RTF was selected for Writer->Writer out of process copying, which is worse than ODF.
    CPPUNIT_ASSERT_EQUAL(SotClipboardFormatId::EMBED_SOURCE, nFormat);
}

namespace
{
/// Transferable with the formats of a copy of slides: object descriptor, drawing and HTML.
class SlidesTransferable : public TransferableHelper
{
    TransferableObjectDescriptor m_aObjDesc;

public:
    SlidesTransferable(const SvGlobalName& rClassName) { m_aObjDesc.maClassName = rClassName; }

protected:
    void AddSupportedFormats() override
    {
        AddFormat(SotClipboardFormatId::OBJECTDESCRIPTOR);
        AddFormat(SotClipboardFormatId::DRAWING);
        AddFormat(SotClipboardFormatId::HTML);
    }

    bool GetData(const datatransfer::DataFlavor& rFlavor, const OUString&) override
    {
        if (SotExchange::GetFormat(rFlavor) == SotClipboardFormatId::OBJECTDESCRIPTOR)
            return SetTransferableObjectDescriptor(m_aObjDesc);
        return false;
    }
};
}

CPPUNIT_TEST_FIXTURE(SwUibaseDochdlTest, testSelectPasteFormatSlides)
{
    // Given a copy of slides from Impress, which offers both the drawing and HTML:
    createSwDoc();
    rtl::Reference<SlidesTransferable> pTransfer
        = new SlidesTransferable(SvGlobalName(SO3_SIMPRESS_CLASSID));
    TransferableDataHelper aHelper(pTransfer);
    sal_uInt8 nAction = EXCHG_OUT_ACTION_INSERT_STRING;
    SotClipboardFormatId nFormat = SotClipboardFormatId::HTML;

    // When deciding what format to paste:
    SwTransferable::SelectPasteFormat(aHelper, SotExchangeDest::SWDOC_FREE_AREA, nAction, nFormat);

    // Then the shapes are pasted, not the picture in the HTML:
    CPPUNIT_ASSERT_EQUAL(EXCHG_OUT_ACTION_INSERT_DRAWOBJ, nAction);
    // Without the accompanying fix in place, this test would have failed with:
    // - Expected: 11 (DRAWING)
    // - Actual  : 51 (HTML)
    CPPUNIT_ASSERT_EQUAL(SotClipboardFormatId::DRAWING, nFormat);

    // HTML from another kind of document stays HTML:
    pTransfer = new SlidesTransferable(SvGlobalName(SO3_SC_CLASSID));
    TransferableDataHelper aCalcHelper(pTransfer);
    nAction = EXCHG_OUT_ACTION_INSERT_STRING;
    nFormat = SotClipboardFormatId::HTML;
    SwTransferable::SelectPasteFormat(aCalcHelper, SotExchangeDest::SWDOC_FREE_AREA, nAction,
                                      nFormat);
    CPPUNIT_ASSERT_EQUAL(SotClipboardFormatId::HTML, nFormat);

    // A Writer/Web document has no drawing format, so HTML stays HTML there:
    nAction = EXCHG_OUT_ACTION_INSERT_STRING;
    nFormat = SotClipboardFormatId::HTML;
    SwTransferable::SelectPasteFormat(aHelper, SotExchangeDest::SWDOC_FREE_AREA_WEB, nAction,
                                      nFormat);
    CPPUNIT_ASSERT_EQUAL(SotClipboardFormatId::HTML, nFormat);
}

CPPUNIT_TEST_FIXTURE(SwUibaseDochdlTest, testComplexSelection)
{
    // Given a document where a text node has hints, but no as-char images.
    createSwDoc();
    SwDocShell* pDocShell = getSwDocShell();
    SwWrtShell* pWrtShell = pDocShell->GetWrtShell();
    pWrtShell->Insert2(u"abc"_ustr);
    pWrtShell->Left(SwCursorSkipMode::Chars, /*bSelect=*/false, 1, /*bBasicCall=*/false);
    pWrtShell->Left(SwCursorSkipMode::Chars, /*bSelect=*/true, 1, /*bBasicCall=*/false);
    SfxItemSet aSet(pWrtShell->GetView().GetPool(),
                    svl::Items<RES_CHRATR_BEGIN, RES_CHRATR_END - 1>);
    // Bold, italic, underline.
    aSet.Put(SvxWeightItem(WEIGHT_BOLD, RES_CHRATR_WEIGHT));
    aSet.Put(SvxPostureItem(ITALIC_NORMAL, RES_CHRATR_POSTURE));
    aSet.Put(SvxUnderlineItem(LINESTYLE_SINGLE, RES_CHRATR_UNDERLINE));
    pWrtShell->SetAttrSet(aSet);
    uno::Reference<datatransfer::XTransferable2> xTransfer = new SwTransferable(*pWrtShell);

    // When checking if the selection is complex, then there should be no crash.
    // Without the accompanying fix in place, this test would have crashed, because we read past the
    // end of the hints array.
    CPPUNIT_ASSERT(!xTransfer->isComplex());
}

CPPUNIT_TEST_FIXTURE(SwUibaseDochdlTest, testComplexSelectionAtChar)
{
    // Given a document with an at-char anchored image:
    createSwDoc();
    SwDoc* pDoc = getSwDoc();
    SwDocShell* pDocShell = getSwDocShell();
    SwWrtShell* pWrtShell = pDocShell->GetWrtShell();
    SfxItemSet aFrameSet(pDoc->GetAttrPool(), svl::Items<RES_FRMATR_BEGIN, RES_FRMATR_END - 1>);
    SwFormatAnchor aAnchor(RndStdIds::FLY_AT_CHAR);
    aFrameSet.Put(aAnchor);
    Graphic aGrf;
    pWrtShell->SwFEShell::Insert(OUString(), OUString(), &aGrf, &aFrameSet);
    pWrtShell->UnSelectFrame();

    // When checking if the selection is simple or complex:
    pWrtShell->SelAll();
    uno::Reference<datatransfer::XTransferable2> xTransfer = new SwTransferable(*pWrtShell);
    bool bComplex = xTransfer->isComplex();

    // Then make sure it's complex:
    // Without the accompanying fix in place, this test would have failed, a selection containing an
    // image was considered simple.
    CPPUNIT_ASSERT(bComplex);
}

CPPUNIT_TEST_FIXTURE(SwUibaseDochdlTest, testCopyPasteHTMLListLevelWithoutNumbers)
{
    // A list level with the None numbering type keeps showing no numbers after a copy and paste
    // through HTML.
    comphelper::COKit::setActive(true);
    createSwDoc();
    getSwTextDoc()->initializeForTiledRendering({});
    SwWrtShell* pWrtShell = getSwDocShell()->GetWrtShell();
    pWrtShell->Insert(u"Agenda"_ustr);
    SwDoc* pDoc = pWrtShell->GetDoc();
    sal_uInt16 nPos = pDoc->MakeNumRule(pDoc->GetUniqueNumRuleName());
    SwNumRule* pNumRule = pDoc->GetNumRuleTable()[nPos];
    SwNumFormat aNumFormat(pNumRule->Get(0));
    aNumFormat.SetNumberingType(SVX_NUM_NUMBER_NONE);
    pNumRule->Set(0, aNumFormat);
    SwTextNode& rTextNode = *pWrtShell->GetCursor()->GetPoint()->GetNode().GetTextNode();
    rTextNode.SetAttr(SwNumRuleItem(pNumRule->GetName()));

    // Copy the selection as text/html.
    pWrtShell->SelAll();
    OString aHtml = apitest::helper::transferable::getTextSelection(getSwTextDoc()->getSelection(),
                                                                    "text/html"_ostr);
    CPPUNIT_ASSERT(aHtml.indexOf("list-style-type: none") != -1);

    createSwDoc();
    getSwTextDoc()->initializeForTiledRendering({});
    rtl::Reference<TransferDataContainer> xTransferable(new TransferDataContainer);
    xTransferable->CopyByteString(SotClipboardFormatId::HTML, aHtml);
    TransferableDataHelper aHelper(xTransferable);
    CPPUNIT_ASSERT(SwTransferable::PasteFormat(*getSwDocShell()->GetWrtShell(), aHelper,
                                               SotClipboardFormatId::HTML));

    // The pasted paragraph is still in a list, and its label is empty.
    uno::Reference<beans::XPropertySet> xParagraph(getParagraph(1, u"Agenda"_ustr), uno::UNO_QUERY);
    CPPUNIT_ASSERT(!getProperty<OUString>(xParagraph, u"NumberingStyleName"_ustr).isEmpty());
    // Without the accompanying fix in place, this test would have failed with:
    // - Expected:
    // - Actual  : 1.
    CPPUNIT_ASSERT_EQUAL(OUString(), getProperty<OUString>(xParagraph, u"ListLabelString"_ustr));

    // The second level, which the HTML does not define, has no label either.
    xParagraph->setPropertyValue(u"NumberingLevel"_ustr, uno::Any(sal_Int16(1)));
    CPPUNIT_ASSERT_EQUAL(OUString(), getProperty<OUString>(xParagraph, u"ListLabelString"_ustr));
}

CPPUNIT_TEST_FIXTURE(SwUibaseDochdlTest, testPasteURLOverSelection)
{
    createSwDoc();
    SwWrtShell* pWrtShell = getSwDocShell()->GetWrtShell();
    pWrtShell->Insert2(u"Click here for details"_ustr);

    pWrtShell->Left(SwCursorSkipMode::Chars, /*bSelect=*/false, 16, /*bBasicCall=*/false);
    pWrtShell->Right(SwCursorSkipMode::Chars, /*bSelect=*/true, 4, /*bBasicCall=*/false);

    OUString aURL(u"https://www.example.com"_ustr);
    rtl::Reference<svt::OStringTransferable> xTransferable(new svt::OStringTransferable(aURL));
    TransferableDataHelper aHelper(xTransferable);
    SwTransferable::Paste(*pWrtShell, aHelper);

    SwTextNode* pTextNode = pWrtShell->GetCursor()->GetPointNode().GetTextNode();
    CPPUNIT_ASSERT(pTextNode);
    CPPUNIT_ASSERT_EQUAL(u"Click here for details"_ustr, pTextNode->GetText());

    SwTextAttr* pAttr = pTextNode->GetTextAttrAt(6, RES_TXTATR_INETFMT);
    CPPUNIT_ASSERT(pAttr);

    auto* pINetFormat = static_cast<const SwFormatINetFormat*>(&pAttr->GetAttr());
    CPPUNIT_ASSERT_EQUAL(aURL, pINetFormat->GetValue());
}

CPPUNIT_TEST_FIXTURE(SwUibaseDochdlTest, testPasteURLOverSelectedURL)
{
    // Pasting an address over a selected address replaces the selected address with the pasted
    // one.
    createSwDoc();
    SwWrtShell* pWrtShell = getSwDocShell()->GetWrtShell();
    pWrtShell->Insert2(u"See https://www.example.com/ now"_ustr);

    pWrtShell->Left(SwCursorSkipMode::Chars, /*bSelect=*/false, 28, /*bBasicCall=*/false);
    pWrtShell->Right(SwCursorSkipMode::Chars, /*bSelect=*/true, 24, /*bBasicCall=*/false);

    rtl::Reference<svt::OStringTransferable> xTransferable(
        new svt::OStringTransferable(u"https://www.collaboraoffice.com/"_ustr));
    TransferableDataHelper aHelper(xTransferable);
    SwTransferable::Paste(*pWrtShell, aHelper);

    SwTextNode* pTextNode = pWrtShell->GetCursor()->GetPointNode().GetTextNode();
    CPPUNIT_ASSERT(pTextNode);
    // Without the fix in place, this test would have failed with:
    // - Expected: See https://www.collaboraoffice.com/ now
    // - Actual  : See https://www.example.com/ now
    CPPUNIT_ASSERT_EQUAL(u"See https://www.collaboraoffice.com/ now"_ustr, pTextNode->GetText());
}

namespace
{
/// Minimal XTransferable that exposes exactly one flavor: SVG.
class SvgTransferable : public cppu::WeakImplHelper<datatransfer::XTransferable>
{
    OString m_aSvg;
    OUString m_aMime{ u"image/svg+xml;windows_formatname=\"image/svg+xml\""_ustr };

public:
    SvgTransferable(OString aSvg)
        : m_aSvg(std::move(aSvg))
    {
    }

    cpo::uno::Any getTransferData(const datatransfer::DataFlavor& rFlavor) override
    {
        if (rFlavor.MimeType != m_aMime)
            throw datatransfer::UnsupportedFlavorException();
        cpo::uno::Sequence<sal_Int8> aData(
            reinterpret_cast<const sal_Int8*>(m_aSvg.getStr()), m_aSvg.getLength());
        return cpo::uno::Any(aData);
    }

    cpo::uno::Sequence<datatransfer::DataFlavor> getTransferDataFlavors() override
    {
        datatransfer::DataFlavor aFlavor;
        aFlavor.MimeType = m_aMime;
        aFlavor.HumanPresentableName = u"SVG"_ustr;
        aFlavor.DataType = cppu::UnoType<cpo::uno::Sequence<sal_Int8>>::get();
        return { aFlavor };
    }

    bool isDataFlavorSupported(const datatransfer::DataFlavor& rFlavor) override
    {
        return rFlavor.MimeType == m_aMime;
    }
};
}

CPPUNIT_TEST_FIXTURE(SwUibaseDochdlTest, testPasteSvg)
{
    // Given a Writer document and a transferable that exposes only SVG:
    createSwDoc();
    SwWrtShell* pWrtShell = getSwDocShell()->GetWrtShell();
    OString aSvg(
        R"(<svg xmlns="http://www.w3.org/2000/svg" width="10" height="10">)"
        R"(<rect width="10" height="10" fill="red"/></svg>)"_ostr);
    rtl::Reference<SvgTransferable> xTransferable(new SvgTransferable(aSvg));
    TransferableDataHelper aHelper(xTransferable);

    // When pasting:
    SwTransferable::Paste(*pWrtShell, aHelper);

    // Then a graphic must land in the document:
    SwDoc* pDoc = pWrtShell->GetDoc();
    // Without the accompanying fix in place, this test would have failed with:
    // - Expected: 1
    // - Actual  : 0
    // i.e. the SVG was not pasted as an image.
    CPPUNIT_ASSERT_EQUAL(static_cast<size_t>(1), pDoc->GetFlyCount(FLYCNTTYPE_GRF));
}

CPPUNIT_TEST_FIXTURE(SwUibaseDochdlTest, testCopyTextAndImageObjectSize)
{
    // Given a document with a line of text and a 5 cm tall as-char image:
    createSwDoc();
    SwDoc* pDoc = getSwDoc();
    SwWrtShell* pWrtShell = getSwDocShell()->GetWrtShell();
    pWrtShell->Insert2(u"text before the image"_ustr);
    constexpr tools::Long IMAGE_SIZE_MM100 = 5000;
    constexpr SwTwips IMAGE_SIZE_TWIP
        = o3tl::convert(IMAGE_SIZE_MM100, o3tl::Length::mm100, o3tl::Length::twip);
    SfxItemSet aFrameSet(pDoc->GetAttrPool(), svl::Items<RES_FRMATR_BEGIN, RES_FRMATR_END - 1>);
    aFrameSet.Put(SwFormatAnchor(RndStdIds::FLY_AS_CHAR));
    aFrameSet.Put(SwFormatFrameSize(SwFrameSize::Fixed, IMAGE_SIZE_TWIP, IMAGE_SIZE_TWIP));
    Graphic aGraphic;
    pWrtShell->SwFEShell::Insert(OUString(), OUString(), &aGraphic, &aFrameSet);
    pWrtShell->UnSelectFrame();

    // When copying both the text and the image:
    pWrtShell->SelAll();
    rtl::Reference<SwTransferable> pTransfer = new SwTransferable(*pWrtShell);
    pTransfer->Copy();

    // Then the object offered to other applications is tall enough to show the whole image:
    TransferableDataHelper aHelper(pTransfer);
    TransferableObjectDescriptor aObjectDescriptor;
    CPPUNIT_ASSERT(aHelper.GetTransferableObjectDescriptor(SotClipboardFormatId::OBJECTDESCRIPTOR,
                                                           aObjectDescriptor));
    // Without the accompanying fix in place, this test would have failed with:
    // - Expected greater than: 5000
    // - Actual  : 3000
    // i.e. the object was always 3 cm tall, so the lower part of the image was cut off.
    CPPUNIT_ASSERT_GREATER(IMAGE_SIZE_MM100, aObjectDescriptor.maSize.Height());
}

CPPUNIT_TEST_FIXTURE(SwUibaseDochdlTest, testCopyShapeBitmapBackground)
{
    // Create a document with an ellipse (leaves the corners of its bounding box empty)
    createSwDoc();
    uno::Reference<lang::XMultiServiceFactory> xFactory(mxComponent, uno::UNO_QUERY);
    uno::Reference<drawing::XShape> xShape(
        xFactory->createInstance(u"com.sun.star.drawing.EllipseShape"_ustr), uno::UNO_QUERY);
    xShape->setSize(awt::Size(2000, 2000));
    uno::Reference<drawing::XDrawPageSupplier> xDrawPageSupplier(mxComponent, uno::UNO_QUERY);
    xDrawPageSupplier->getDrawPage()->add(xShape);

    // Select and copy ellipse
    SwWrtShell* pWrtShell = getSwDocShell()->GetWrtShell();
    SdrPage* pPage = getSwDoc()->getIDocumentDrawModelAccess().GetDrawModel()->GetPage(0);
    pWrtShell->SelectObj(Point(), 0, pPage->GetObj(0));
    rtl::Reference<SwTransferable> pTransfer = new SwTransferable(*pWrtShell);
    pTransfer->Copy();

    // The BMP image on the clipboard must show the empty corners as white
    TransferableDataHelper aHelper(pTransfer);
    uno::Sequence<sal_Int8> aBmpData
        = aHelper.GetSequence(SotClipboardFormatId::BITMAP, OUString());
    SvMemoryStream aBmpStream(const_cast<sal_Int8*>(aBmpData.getConstArray()),
                              aBmpData.getLength(), StreamMode::READ);
    Bitmap aBitmap;
    CPPUNIT_ASSERT(ReadDIB(aBitmap, aBmpStream, /*bFileHeader=*/true));
    // Without the accompanying fix in place, this test would have failed with:
    // - Expected: rgba[ffffffff]
    // - Actual  : rgba[000000ff]
    // i.e. the "transparent" area of the shape turned black (BMP has no alpha channel)
    CPPUNIT_ASSERT_EQUAL(COL_WHITE, aBitmap.GetPixelColor(0, 0));
}

CPPUNIT_TEST_FIXTURE(SwUibaseDochdlTest, testUndoDeleteAfterDdeBookmarkIsGone)
{
    // Given a document where "ab" of "abcdef" is deleted and the deletion is undone:
    createSwDoc();
    SwDoc* pDoc = getSwDoc();
    SwWrtShell* pWrtShell = getSwDocShell()->GetWrtShell();
    pWrtShell->Insert2(u"abcdef"_ustr);
    pWrtShell->Left(SwCursorSkipMode::Chars, /*bSelect=*/false, 6, /*bBasicCall=*/false);
    pWrtShell->Right(SwCursorSkipMode::Chars, /*bSelect=*/true, 2, /*bBasicCall=*/false);
    pWrtShell->DelRight();
    pWrtShell->Undo();

    // When "bcd" is copied, which puts a DDE bookmark on it, the deletion of "ab" is redone,
    // which changes the text of the bookmark, so its link removes it without undo, and the
    // deletion is undone again:
    pWrtShell->Left(SwCursorSkipMode::Chars, /*bSelect=*/false, 6, /*bBasicCall=*/false);
    pWrtShell->Right(SwCursorSkipMode::Chars, /*bSelect=*/false, 1, /*bBasicCall=*/false);
    pWrtShell->Right(SwCursorSkipMode::Chars, /*bSelect=*/true, 3, /*bBasicCall=*/false);
    rtl::Reference<SwTransferable> xTransfer = new SwTransferable(*pWrtShell);
    xTransfer->Copy();
    IDocumentMarkAccess* pMarkAccess = pDoc->getIDocumentMarkAccess();
    CPPUNIT_ASSERT_EQUAL(sal_Int32(1), pMarkAccess->getAllMarksCount());
    CPPUNIT_ASSERT_EQUAL(IDocumentMarkAccess::MarkType::DDE_BOOKMARK,
                         IDocumentMarkAccess::GetType(**pMarkAccess->getAllMarksBegin()));
    pWrtShell->Redo();
    CPPUNIT_ASSERT_EQUAL(sal_Int32(0), pMarkAccess->getAllMarksCount());
    pWrtShell->Undo();

    // Then the text is back. Without the fix in place, the undo of the deletion looked for the
    // bookmark to restore its other end, and crashed, as the bookmark was gone.
    CPPUNIT_ASSERT_EQUAL(u"abcdef"_ustr,
                         pWrtShell->GetCursor()->GetPointNode().GetTextNode()->GetText());
}

CPPUNIT_PLUGIN_IMPLEMENT();

/* vim:set shiftwidth=4 softtabstop=4 expandtab: */
