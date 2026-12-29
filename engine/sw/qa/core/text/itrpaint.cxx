/* -*- Mode: C++; tab-width: 4; indent-tabs-mode: nil; c-basic-offset: 4 -*- */
/*
 * This file is part of the Collabora Office project.
 *
 * This Source Code Form is subject to the terms of the Mozilla Public
 * License, v. 2.0. If a copy of the MPL was not distributed with this
 * file, You can obtain one at http://mozilla.org/MPL/2.0/.
 */

#include <swmodeltestbase.hxx>

#include <memory>

#include <com/sun/star/awt/FontUnderline.hpp>
#include <com/sun/star/beans/XPropertySet.hpp>
#include <com/sun/star/style/CaseMap.hpp>
#include <com/sun/star/text/XTextDocument.hpp>
#include <comphelper/configuration.hxx>
#include <comphelper/scopeguard.hxx>
#include <editeng/brushitem.hxx>
#include <editeng/colritem.hxx>
#include <o3tl/string_view.hxx>
#include <svtools/colorcfg.hxx>
#include <vcl/gdimtf.hxx>
#include <vcl/metaact.hxx>
#include <vcl/BitmapReadAccess.hxx>
#include <vcl/vclevent.hxx>
#include <officecfg/Office/Writer.hxx>

#include <docsh.hxx>
#include <edtwin.hxx>
#include <view.hxx>
#include <wrtsh.hxx>
#include <ndtxt.hxx>
#include <swmodule.hxx>
#include <swdll.hxx>

using namespace css;
using namespace ::cpo;

namespace
{
/// Covers sw/source/core/text/itrpaint.cxx fixes.
class Test : public SwModelTestBase
{
public:
    Test()
        : SwModelTestBase(u"/sw/qa/core/text/data/"_ustr)
    {
    }
};

/// #RRGGBB -> HSL lightness.
sal_Int16 GetColorLightness(std::u16string_view rRGB)
{
    Color aColor(o3tl::toInt32(rRGB.substr(1, 2), 16), o3tl::toInt32(rRGB.substr(3, 2), 16),
                 o3tl::toInt32(rRGB.substr(5, 2), 16));
    sal_uInt16 nHue;
    sal_uInt16 nSaturation;
    sal_uInt16 nBrightness;
    aColor.RGBtoHSB(nHue, nSaturation, nBrightness);
    return nBrightness;
}

int GetColorHue(std::u16string_view rRGB)
{
    Color aColor(o3tl::toInt32(rRGB.substr(1, 2), 16), o3tl::toInt32(rRGB.substr(3, 2), 16),
                 o3tl::toInt32(rRGB.substr(5, 2), 16));
    sal_uInt16 nHue;
    sal_uInt16 nSaturation;
    sal_uInt16 nBrightness;
    aColor.RGBtoHSB(nHue, nSaturation, nBrightness);
    return nHue;
}

CPPUNIT_TEST_FIXTURE(Test, testRedlineRenderModeOmitInsertDelete)
{
    // Reset redline author IDs to a predictable default.
    SwGlobals::ensure();
    SwModule::get()->ClearRedlineAuthors();

    // Default rendering: default, delete, insert.
    createSwDoc("redline.docx");

    SwDocShell* pDocShell = getSwDocShell();
    std::shared_ptr<GDIMetaFile> xMetaFile = pDocShell->GetPreviewMetaFile();

    MetafileXmlDump dumper;
    xmlDocUniquePtr pXmlDoc = dumpAndParse(dumper, *xMetaFile);
    OUString aContent = getXPathContent(pXmlDoc, "(//textarray)[1]/text");
    assertXPath(pXmlDoc, "//textarray", 3);
    sal_Int32 nIndex1 = getXPath(pXmlDoc, "(//textarray)[1]", "index").toInt32();
    sal_Int32 nLength1 = getXPath(pXmlDoc, "(//textarray)[1]", "length").toInt32();
    CPPUNIT_ASSERT_EQUAL(u"baseline "_ustr, aContent.copy(nIndex1, nLength1));
    OUString aColor1
        = getXPath(pXmlDoc, "(//textarray)[1]/preceding-sibling::textcolor[1]", "color");
    CPPUNIT_ASSERT_EQUAL(u"#000000"_ustr, aColor1);
    sal_Int32 nIndex2 = getXPath(pXmlDoc, "(//textarray)[2]", "index").toInt32();
    sal_Int32 nLength2 = getXPath(pXmlDoc, "(//textarray)[2]", "length").toInt32();
    CPPUNIT_ASSERT_EQUAL(u"oldcontent"_ustr, aContent.copy(nIndex2, nLength2));
    OUString aColor2
        = getXPath(pXmlDoc, "(//textarray)[2]/preceding-sibling::textcolor[1]", "color");
    Color aRedlineColor = SwModule::get()->GetColorConfig().GetColorValue(svtools::AUTHOR1).nColor;
    OUString aRedlineColorString = u"#"_ustr + aRedlineColor.AsRGBHexString();
    CPPUNIT_ASSERT_EQUAL(aRedlineColorString, aColor2);
    sal_Int32 nIndex3 = getXPath(pXmlDoc, "(//textarray)[3]", "index").toInt32();
    sal_Int32 nLength3 = getXPath(pXmlDoc, "(//textarray)[3]", "length").toInt32();
    CPPUNIT_ASSERT_EQUAL(u"newcontent"_ustr, aContent.copy(nIndex3, nLength3));
    OUString aColor3
        = getXPath(pXmlDoc, "(//textarray)[3]/preceding-sibling::textcolor[1]", "color");
    CPPUNIT_ASSERT_EQUAL(aRedlineColorString, aColor3);

    // Omit inserts, color deletes: default, red-like, increased lightness.
    SwWrtShell* pWrtShell = pDocShell->GetWrtShell();
    SwViewOption aOpt(*pWrtShell->GetViewOptions());
    aOpt.SetRedlineRenderMode(SwRedlineRenderMode::OmitInserts);
    pWrtShell->ApplyViewOptions(aOpt);

    xMetaFile = pDocShell->GetPreviewMetaFile();

    pXmlDoc = dumpAndParse(dumper, *xMetaFile);
    assertXPath(pXmlDoc, "//textarray", 3);
    nIndex1 = getXPath(pXmlDoc, "(//textarray)[1]", "index").toInt32();
    nLength1 = getXPath(pXmlDoc, "(//textarray)[1]", "length").toInt32();
    CPPUNIT_ASSERT_EQUAL(u"baseline "_ustr, aContent.copy(nIndex1, nLength1));
    aColor1 = getXPath(pXmlDoc, "(//textarray)[1]/preceding-sibling::textcolor[1]", "color");
    CPPUNIT_ASSERT_EQUAL(u"#000000"_ustr, aColor1);
    nIndex2 = getXPath(pXmlDoc, "(//textarray)[2]", "index").toInt32();
    nLength2 = getXPath(pXmlDoc, "(//textarray)[2]", "length").toInt32();
    CPPUNIT_ASSERT_EQUAL(u"oldcontent"_ustr, aContent.copy(nIndex2, nLength2));
    aColor2 = getXPath(pXmlDoc, "(//textarray)[2]/preceding-sibling::textcolor[1]", "color");
    CPPUNIT_ASSERT_EQUAL(0, GetColorHue(aColor2));
    nIndex3 = getXPath(pXmlDoc, "(//textarray)[3]", "index").toInt32();
    nLength3 = getXPath(pXmlDoc, "(//textarray)[3]", "length").toInt32();
    CPPUNIT_ASSERT_EQUAL(u"newcontent"_ustr, aContent.copy(nIndex3, nLength3));
    aColor3 = getXPath(pXmlDoc, "(//textarray)[3]/preceding-sibling::textcolor[1]", "color");
    // Without the accompanying fix in place, this test would have failed with:
    // - Expected greater or equal than: 49
    // - Actual  : 0
    // i.e. the 3rd text portion had no increased lightness from black.
    CPPUNIT_ASSERT_GREATEREQUAL(static_cast<sal_Int16>(49), GetColorLightness(aColor3));

    // Omit deletes, color inserts: default, increased lightness, green-like.
    aOpt.SetRedlineRenderMode(SwRedlineRenderMode::OmitDeletes);
    pWrtShell->ApplyViewOptions(aOpt);

    xMetaFile = pDocShell->GetPreviewMetaFile();

    pXmlDoc = dumpAndParse(dumper, *xMetaFile);
    assertXPath(pXmlDoc, "//textarray", 3);
    nIndex1 = getXPath(pXmlDoc, "(//textarray)[1]", "index").toInt32();
    nLength1 = getXPath(pXmlDoc, "(//textarray)[1]", "length").toInt32();
    CPPUNIT_ASSERT_EQUAL(u"baseline "_ustr, aContent.copy(nIndex1, nLength1));
    aColor1 = getXPath(pXmlDoc, "(//textarray)[1]/preceding-sibling::textcolor[1]", "color");
    CPPUNIT_ASSERT_EQUAL(u"#000000"_ustr, aColor1);
    nIndex2 = getXPath(pXmlDoc, "(//textarray)[2]", "index").toInt32();
    nLength2 = getXPath(pXmlDoc, "(//textarray)[2]", "length").toInt32();
    CPPUNIT_ASSERT_EQUAL(u"oldcontent"_ustr, aContent.copy(nIndex2, nLength2));
    aColor2 = getXPath(pXmlDoc, "(//textarray)[2]/preceding-sibling::textcolor[1]", "color");
    CPPUNIT_ASSERT_GREATEREQUAL(static_cast<sal_Int16>(49), GetColorLightness(aColor2));
    nIndex3 = getXPath(pXmlDoc, "(//textarray)[3]", "index").toInt32();
    nLength3 = getXPath(pXmlDoc, "(//textarray)[3]", "length").toInt32();
    CPPUNIT_ASSERT_EQUAL(u"newcontent"_ustr, aContent.copy(nIndex3, nLength3));
    aColor3 = getXPath(pXmlDoc, "(//textarray)[3]/preceding-sibling::textcolor[1]", "color");
    CPPUNIT_ASSERT_EQUAL(120, GetColorHue(aColor3));
}

CPPUNIT_TEST_FIXTURE(Test, testMoveRedlineRenderModeOmitDelete)
{
    // Given a <from>move it</from>baseline<to>move it</to> bugdoc:
    createSwDoc("redline-move.docx");
    SwDocShell* pDocShell = getSwDocShell();
    SwWrtShell* pWrtShell = pDocShell->GetWrtShell();
    SwViewOption aOpt(*pWrtShell->GetViewOptions());
    aOpt.SetRedlineRenderMode(SwRedlineRenderMode::OmitDeletes);
    pWrtShell->ApplyViewOptions(aOpt);

    // When rendering that while omitting deletes:
    std::shared_ptr<GDIMetaFile> xMetaFile = pDocShell->GetPreviewMetaFile();

    // Then make sure "from" has no strikethrough and "to" has no underline:
    MetafileXmlDump dumper;
    xmlDocUniquePtr pXmlDoc = dumpAndParse(dumper, *xMetaFile);
    assertXPath(pXmlDoc, "//textarray", 3);
    OUString aContent = getXPathContent(pXmlDoc, "(//textarray)[1]/text");
    sal_Int32 nIndex1 = getXPath(pXmlDoc, "(//textarray)[1]", "index").toInt32();
    sal_Int32 nLength1 = getXPath(pXmlDoc, "(//textarray)[1]", "length").toInt32();
    CPPUNIT_ASSERT_EQUAL(u"move it"_ustr, aContent.copy(nIndex1, nLength1));
    OUString aFontStrikeout
        = getXPath(pXmlDoc, "(//textarray)[1]/preceding-sibling::font[1]", "strikeout");
    CPPUNIT_ASSERT_EQUAL(u"0"_ustr, aFontStrikeout);
    OUString aFontUnderline
        = getXPath(pXmlDoc, "(//textarray)[1]/preceding-sibling::font[1]", "underline");
    // Without the accompanying fix in place, this test would have failed with:
    // - Expected: 0
    // - Actual  : 2
    // i.e. there was an unexpected underline, while only coloring is expected for moves when
    // non-standard redline render mode is used.
    CPPUNIT_ASSERT_EQUAL(u"0"_ustr, aFontUnderline);
    sal_Int32 nIndex2 = getXPath(pXmlDoc, "(//textarray)[2]", "index").toInt32();
    sal_Int32 nLength2 = getXPath(pXmlDoc, "(//textarray)[2]", "length").toInt32();
    CPPUNIT_ASSERT_EQUAL(u"baseline"_ustr, aContent.copy(nIndex2, nLength2));
    sal_Int32 nIndex3 = getXPath(pXmlDoc, "(//textarray)[3]", "index").toInt32();
    sal_Int32 nLength3 = getXPath(pXmlDoc, "(//textarray)[3]", "length").toInt32();
    CPPUNIT_ASSERT_EQUAL(u"move it"_ustr, aContent.copy(nIndex3, nLength3));
    aFontStrikeout = getXPath(pXmlDoc, "(//textarray)[3]/preceding-sibling::font[1]", "strikeout");
    CPPUNIT_ASSERT_EQUAL(u"0"_ustr, aFontStrikeout);
    aFontUnderline = getXPath(pXmlDoc, "(//textarray)[3]/preceding-sibling::font[1]", "underline");
    CPPUNIT_ASSERT_EQUAL(u"0"_ustr, aFontUnderline);
}

struct ImageInfo
{
    Bitmap m_aBitmap;
    tools::Rectangle m_aRectangle;
};

bool IsGrayScale(const ImageInfo& rInfo)
{
    Bitmap aBitmap = rInfo.m_aBitmap;
    BitmapScopedReadAccess pReadAccess(aBitmap);
    Size aSize = rInfo.m_aBitmap.GetSizePixel();
    Color aColor = pReadAccess->GetColor(aSize.getHeight() / 2, aSize.getWidth() / 2);
    return aColor.GetRed() == aColor.GetGreen() && aColor.GetRed() == aColor.GetBlue();
}

bool RectangleContainsPolygons(const tools::Rectangle& rRectangle,
                               const std::vector<tools::Polygon>& rPolygons)
{
    static constexpr SwTwips nPixel = 15;
    tools::Rectangle aRectangle(rRectangle.Left() - nPixel, rRectangle.Top() - nPixel,
                                rRectangle.Right() + nPixel, rRectangle.Bottom() + nPixel);
    for (const auto& rPolygon : rPolygons)
    {
        if (!aRectangle.Contains(rPolygon.GetBoundRect()))
        {
            return false;
        }
    }

    return true;
}

std::vector<ImageInfo> GetMetaFileImages(const GDIMetaFile& rMetaFile)
{
    std::vector<ImageInfo> aImages;
    for (size_t nAction = 0; nAction < rMetaFile.GetActionSize(); ++nAction)
    {
        MetaAction* pAction = rMetaFile.GetAction(nAction);
        if (pAction->GetType() != MetaActionType::BMPEXSCALE)
        {
            continue;
        }

        auto pAct = static_cast<MetaBmpExScaleAction*>(pAction);
        ImageInfo aInfo;
        aInfo.m_aBitmap = pAct->GetBitmap();
        aInfo.m_aRectangle = { pAct->GetPoint(), pAct->GetSize() };
        aImages.push_back(aInfo);
    }
    return aImages;
}

std::vector<tools::Polygon> GetMetaFilePolylines(const GDIMetaFile& rMetaFile)
{
    std::vector<tools::Polygon> aPolygons;
    for (size_t nAction = 0; nAction < rMetaFile.GetActionSize(); ++nAction)
    {
        MetaAction* pAction = rMetaFile.GetAction(nAction);
        if (pAction->GetType() != MetaActionType::POLYLINE)
        {
            continue;
        }

        auto pAct = static_cast<MetaPolyLineAction*>(pAction);
        aPolygons.push_back(pAct->GetPolygon());
    }
    return aPolygons;
}

CPPUNIT_TEST_FIXTURE(Test, testAnchoredImageRedlineRenderModeOmitInsertDelete)
{
    // Given a document with a normal, a deleted and an inserted image:
    createSwDoc("redline-image-anchored.docx");

    // When using the standard redline render mode:
    SwDocShell* pDocShell = getSwDocShell();
    std::shared_ptr<GDIMetaFile> xMetaFile = pDocShell->GetPreviewMetaFile();

    // Then make sure none of the images are grayscale:
    std::vector<ImageInfo> aImages = GetMetaFileImages(*xMetaFile);
    CPPUNIT_ASSERT_EQUAL(static_cast<size_t>(3), aImages.size());
    CPPUNIT_ASSERT(!IsGrayScale(aImages[0]));
    CPPUNIT_ASSERT(!IsGrayScale(aImages[1]));
    CPPUNIT_ASSERT(!IsGrayScale(aImages[2]));
    std::vector<tools::Polygon> aPolygons = GetMetaFilePolylines(*xMetaFile);
    // No frames around images.
    CPPUNIT_ASSERT(aPolygons.empty());

    // Omit insert: default, default, grayscale.
    SwWrtShell* pWrtShell = pDocShell->GetWrtShell();
    SwViewOption aOpt(*pWrtShell->GetViewOptions());
    aOpt.SetRedlineRenderMode(SwRedlineRenderMode::OmitInserts);
    pWrtShell->ApplyViewOptions(aOpt);

    xMetaFile = pDocShell->GetPreviewMetaFile();

    aImages = GetMetaFileImages(*xMetaFile);
    CPPUNIT_ASSERT_EQUAL(static_cast<size_t>(3), aImages.size());
    CPPUNIT_ASSERT(!IsGrayScale(aImages[0]));
    CPPUNIT_ASSERT(!IsGrayScale(aImages[1]));
    // Without the accompanying fix in place, this test would have failed, the image's center pixel
    // wasn't gray.
    CPPUNIT_ASSERT(IsGrayScale(aImages[2]));
    aPolygons = GetMetaFilePolylines(*xMetaFile);
    // Frame around the deleted image. This failed, there was no frame around the deleted image.
    CPPUNIT_ASSERT(!aPolygons.empty());
    CPPUNIT_ASSERT(RectangleContainsPolygons(aImages[1].m_aRectangle, aPolygons));

    // Omit deletes: default, grayscale, default.
    aOpt.SetRedlineRenderMode(SwRedlineRenderMode::OmitDeletes);
    pWrtShell->ApplyViewOptions(aOpt);

    xMetaFile = pDocShell->GetPreviewMetaFile();

    aImages = GetMetaFileImages(*xMetaFile);
    CPPUNIT_ASSERT_EQUAL(static_cast<size_t>(3), aImages.size());
    CPPUNIT_ASSERT(!IsGrayScale(aImages[0]));
    CPPUNIT_ASSERT(IsGrayScale(aImages[1]));
    CPPUNIT_ASSERT(!IsGrayScale(aImages[2]));
    aPolygons = GetMetaFilePolylines(*xMetaFile);
    // Frame around the inserted image.
    CPPUNIT_ASSERT(!aPolygons.empty());
    CPPUNIT_ASSERT(RectangleContainsPolygons(aImages[2].m_aRectangle, aPolygons));
}

CPPUNIT_TEST_FIXTURE(Test, testInlineImageRedlineRenderModeOmitInsertDelete)
{
    // Given a document with a normal, a deleted and an inserted image:
    createSwDoc("redline-image-inline.docx");

    // When using the standard redline render mode:
    SwDocShell* pDocShell = getSwDocShell();
    std::shared_ptr<GDIMetaFile> xMetaFile = pDocShell->GetPreviewMetaFile();

    // Then make sure none of the images are grayscale:
    std::vector<ImageInfo> aImages = GetMetaFileImages(*xMetaFile);
    CPPUNIT_ASSERT_EQUAL(static_cast<size_t>(3), aImages.size());
    CPPUNIT_ASSERT(!IsGrayScale(aImages[0]));
    CPPUNIT_ASSERT(!IsGrayScale(aImages[1]));
    CPPUNIT_ASSERT(!IsGrayScale(aImages[2]));
    std::vector<tools::Polygon> aPolygons = GetMetaFilePolylines(*xMetaFile);
    // No frames around images.
    CPPUNIT_ASSERT(aPolygons.empty());

    // Omit insert: default, default, grayscale.
    SwWrtShell* pWrtShell = pDocShell->GetWrtShell();
    SwViewOption aOpt(*pWrtShell->GetViewOptions());
    aOpt.SetRedlineRenderMode(SwRedlineRenderMode::OmitInserts);
    pWrtShell->ApplyViewOptions(aOpt);

    xMetaFile = pDocShell->GetPreviewMetaFile();

    aImages = GetMetaFileImages(*xMetaFile);
    CPPUNIT_ASSERT_EQUAL(static_cast<size_t>(3), aImages.size());
    CPPUNIT_ASSERT(!IsGrayScale(aImages[0]));
    CPPUNIT_ASSERT(!IsGrayScale(aImages[1]));
    // Without the accompanying fix in place, this test would have failed, the image's center pixel
    // wasn't gray.
    CPPUNIT_ASSERT(IsGrayScale(aImages[2]));
    aPolygons = GetMetaFilePolylines(*xMetaFile);
    // Frame around the deleted image: no polygons -> no frame.
    CPPUNIT_ASSERT(!aPolygons.empty());
    CPPUNIT_ASSERT(RectangleContainsPolygons(aImages[1].m_aRectangle, aPolygons));

    // Omit deletes: default, grayscale, default.
    aOpt.SetRedlineRenderMode(SwRedlineRenderMode::OmitDeletes);
    pWrtShell->ApplyViewOptions(aOpt);

    xMetaFile = pDocShell->GetPreviewMetaFile();

    aImages = GetMetaFileImages(*xMetaFile);
    CPPUNIT_ASSERT_EQUAL(static_cast<size_t>(3), aImages.size());
    CPPUNIT_ASSERT(!IsGrayScale(aImages[0]));
    CPPUNIT_ASSERT(IsGrayScale(aImages[1]));
    CPPUNIT_ASSERT(!IsGrayScale(aImages[2]));
    aPolygons = GetMetaFilePolylines(*xMetaFile);
    // Frame around the inserted image.
    CPPUNIT_ASSERT(!aPolygons.empty());
    CPPUNIT_ASSERT(RectangleContainsPolygons(aImages[2].m_aRectangle, aPolygons));
}

CPPUNIT_TEST_FIXTURE(Test, testRedlineRenderModeIME)
{
    // Given an empty document with track changes enabled:
    createSwDoc();
    dispatchCommand(mxComponent, u".uno:TrackChanges"_ustr, {});

    // When typing via IME:
    // Then we should not crash on rendering:
    SwDocShell* pDocShell = getSwDocShell();
    SwEditWin& rEditWin = pDocShell->GetView()->GetEditWin();
    rEditWin.PostExtTextInputEvent(VclEventId::ExtTextInput, u"a"_ustr);
    rEditWin.PostExtTextInputEvent(VclEventId::EndExtTextInput, u""_ustr);
    // Without the accompanying fix in place, this test would have crashed.
    rEditWin.PostExtTextInputEvent(VclEventId::ExtTextInput, u"a"_ustr);
    rEditWin.PostExtTextInputEvent(VclEventId::EndExtTextInput, u""_ustr);
}

CPPUNIT_TEST_FIXTURE(Test, testFormatRedlineRenderModeOmitInsertDelete)
{
    // Given a document where "world" was underlined, and then the underline was removed with
    // change tracking on:
    createSwDoc();
    SwDocShell* pDocShell = getSwDocShell();
    SwWrtShell* pWrtShell = pDocShell->GetWrtShell();
    pWrtShell->Insert(u"Hello world"_ustr);
    pWrtShell->Left(SwCursorSkipMode::Chars, /*bSelect=*/true, 5, /*bBasicCall=*/false);
    dispatchCommand(mxComponent, u".uno:Underline"_ustr, {});
    pDocShell->SetChangeRecording(/*bActivate=*/true);
    dispatchCommand(mxComponent, u".uno:Underline"_ustr, {});

    // When painting the old side of a side by side comparison:
    SwViewOption aOpt(*pWrtShell->GetViewOptions());
    aOpt.SetRedlineRenderMode(SwRedlineRenderMode::OmitInserts);
    pWrtShell->ApplyViewOptions(aOpt);
    std::shared_ptr<GDIMetaFile> xMetaFile = pDocShell->GetPreviewMetaFile();

    // Then the word is painted as it was before the change:
    MetafileXmlDump dumper;
    xmlDocUniquePtr pXmlDoc = dumpAndParse(dumper, *xMetaFile);
    OString aWorldFont = "//textarray[substring(text, @index + 1, @length) = 'world']"
                         "/preceding-sibling::font[1]"_ostr;
    // Without the fix in place, this test would have failed with:
    // - Expected: 1
    // - Actual  : 0
    // i.e. the old side showed the new formatting.
    assertXPath(pXmlDoc, aWorldFont, "underline", u"1");

    // And the new side paints the new formatting:
    aOpt.SetRedlineRenderMode(SwRedlineRenderMode::OmitDeletes);
    pWrtShell->ApplyViewOptions(aOpt);
    xMetaFile = pDocShell->GetPreviewMetaFile();
    pXmlDoc = dumpAndParse(dumper, *xMetaFile);
    assertXPath(pXmlDoc, aWorldFont, "underline", u"0");
}

CPPUNIT_TEST_FIXTURE(Test, testFormatRedlineRenderModeOmitInsertsAddedBackground)
{
    // Given a saved document where "world" got a yellow background with change tracking on,
    // and had no character formatting before:
    createSwDoc();
    SwDocShell* pDocShell = getSwDocShell();
    SwWrtShell* pWrtShell = pDocShell->GetWrtShell();
    pWrtShell->Insert(u"Hello world"_ustr);
    pDocShell->SetChangeRecording(/*bActivate=*/true);
    pWrtShell->Left(SwCursorSkipMode::Chars, /*bSelect=*/true, 5, /*bBasicCall=*/false);
    pWrtShell->SetAttrItem(SvxBrushItem(COL_YELLOW, RES_CHRATR_BACKGROUND));
    saveAndReload(TestFilter::ODT);
    pDocShell = getSwDocShell();
    pWrtShell = pDocShell->GetWrtShell();

    // When painting the old side of a side by side comparison:
    SwViewOption aOpt(*pWrtShell->GetViewOptions());
    aOpt.SetRedlineRenderMode(SwRedlineRenderMode::OmitInserts);
    pWrtShell->ApplyViewOptions(aOpt);
    std::shared_ptr<GDIMetaFile> xMetaFile = pDocShell->GetPreviewMetaFile();

    // Then the word has no background, as before the change:
    MetafileXmlDump dumper;
    xmlDocUniquePtr pXmlDoc = dumpAndParse(dumper, *xMetaFile);
    // Without the fix in place, this test would have failed with:
    // - Expected: 0
    // - Actual  : 1
    // i.e. the old side showed the background that the change added.
    assertXPath(pXmlDoc, "//fillcolor[@color='#ffff00']", 0);

    // And the new side paints the new background:
    aOpt.SetRedlineRenderMode(SwRedlineRenderMode::OmitDeletes);
    pWrtShell->ApplyViewOptions(aOpt);
    xMetaFile = pDocShell->GetPreviewMetaFile();
    pXmlDoc = dumpAndParse(dumper, *xMetaFile);
    assertXPath(pXmlDoc, "//fillcolor[@color='#ffff00']", 1);
}

CPPUNIT_TEST_FIXTURE(Test, testFormatRedlineRenderModeOmitInsertsKeepsAuthorMark)
{
    // Given the setting to mark changed attributes with an underline:
    {
        auto pChanges = comphelper::ConfigurationChanges::create();
        officecfg::Office::Writer::Revision::TextDisplay::ChangedAttribute::Attribute::set(
            3, pChanges);
        pChanges->commit();
    }
    comphelper::ScopeGuard aGuard([] {
        auto pChanges = comphelper::ConfigurationChanges::create();
        officecfg::Office::Writer::Revision::TextDisplay::ChangedAttribute::Attribute::set(
            1, pChanges);
        pChanges->commit();
    });
    // And a document where the red, not underlined "world" was made bold with change tracking on:
    createSwDoc();
    SwDocShell* pDocShell = getSwDocShell();
    SwWrtShell* pWrtShell = pDocShell->GetWrtShell();
    pWrtShell->Insert(u"Hello world"_ustr);
    pWrtShell->Left(SwCursorSkipMode::Chars, /*bSelect=*/true, 5, /*bBasicCall=*/false);
    pWrtShell->SetAttrItem(SvxColorItem(COL_LIGHTRED, RES_CHRATR_COLOR));
    pDocShell->SetChangeRecording(/*bActivate=*/true);
    dispatchCommand(mxComponent, u".uno:Bold"_ustr, {});

    // When painting the old side of a side by side comparison:
    SwViewOption aOpt(*pWrtShell->GetViewOptions());
    aOpt.SetRedlineRenderMode(SwRedlineRenderMode::OmitInserts);
    pWrtShell->ApplyViewOptions(aOpt);
    std::shared_ptr<GDIMetaFile> xMetaFile = pDocShell->GetPreviewMetaFile();

    // Then the word is underlined to mark the change, and keeps its old color:
    MetafileXmlDump dumper;
    xmlDocUniquePtr pXmlDoc = dumpAndParse(dumper, *xMetaFile);
    OString aWorldFont = "//textarray[substring(text, @index + 1, @length) = 'world']"
                         "/preceding-sibling::font[1]"_ostr;
    // Without the fix in place, this test would have failed with:
    // - Expected: 1
    // - Actual  : 0
    // i.e. the old formatting replaced the mark of the change.
    assertXPath(pXmlDoc, aWorldFont, "underline", u"1");
    assertXPath(pXmlDoc, aWorldFont, "color", u"#ff0000");
}

CPPUNIT_TEST_FIXTURE(Test, testSmallCapsWordUnderline)
{
    // The first word is longer than all the text that follows it.
    createSwDoc();
    uno::Reference<text::XTextDocument> xDocument(mxComponent, uno::UNO_QUERY_THROW);
    uno::Reference<text::XText> xText = xDocument->getText();
    uno::Reference<text::XTextCursor> xCursor = xText->createTextCursor();
    uno::Reference<beans::XPropertySet> xCursorProps(xCursor, uno::UNO_QUERY_THROW);
    xCursorProps->setPropertyValue(u"CharCaseMap"_ustr, uno::Any(style::CaseMap::SMALLCAPS));
    xCursorProps->setPropertyValue(u"CharUnderline"_ustr, uno::Any(awt::FontUnderline::SINGLE));
    xCursorProps->setPropertyValue(u"CharWordMode"_ustr, uno::Any(true));
    xText->insertString(xCursor, u"UNDERLINED TEXT"_ustr, false);

    std::shared_ptr<GDIMetaFile> xMetaFile = getSwDocShell()->GetPreviewMetaFile();

    MetafileXmlDump aDumper;
    xmlDocUniquePtr pXmlDoc = dumpAndParse(aDumper, *xMetaFile);
    assertXPath(pXmlDoc, "//textarray[@index='0' and @length='10']", 1);
    assertXPath(pXmlDoc, "//textarray[@index='11' and @length='4']", 1);
}

CPPUNIT_TEST_FIXTURE(Test, testSmallCapsLongerThanText)
{
    // The ligature U+FB01 is the whole text, and becomes "FI" in small capitals.
    createSwDoc();
    uno::Reference<text::XTextDocument> xDocument(mxComponent, uno::UNO_QUERY_THROW);
    uno::Reference<text::XText> xText = xDocument->getText();
    uno::Reference<text::XTextCursor> xCursor = xText->createTextCursor();
    uno::Reference<beans::XPropertySet> xCursorProps(xCursor, uno::UNO_QUERY_THROW);
    xCursorProps->setPropertyValue(u"CharCaseMap"_ustr, uno::Any(style::CaseMap::SMALLCAPS));
    xText->insertString(xCursor, u"\uFB01"_ustr, false);

    std::shared_ptr<GDIMetaFile> xMetaFile = getSwDocShell()->GetPreviewMetaFile();

    MetafileXmlDump aDumper;
    xmlDocUniquePtr pXmlDoc = dumpAndParse(aDumper, *xMetaFile);
    assertXPathContent(pXmlDoc, "(//textarray/text)[1]", u"FI");
}
}

/* vim:set shiftwidth=4 softtabstop=4 expandtab: */
