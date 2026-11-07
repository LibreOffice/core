/* -*- Mode: C++; tab-width: 4; indent-tabs-mode: nil; c-basic-offset: 4 -*- */
/*
 * This file is part of the LibreOffice project.
 *
 * This Source Code Form is subject to the terms of the Mozilla Public
 * License, v. 2.0. If a copy of the MPL was not distributed with this
 * file, You can obtain one at http://mozilla.org/MPL/2.0/.
 */

#include <string_view>
#include <swmodeltestbase.hxx>

#include <com/sun/star/awt/FontWeight.hpp>
#include <com/sun/star/awt/Gradient2.hpp>
#include <com/sun/star/drawing/FillStyle.hpp>
#include <com/sun/star/table/XTableColumns.hpp>
#include <com/sun/star/text/GraphicCrop.hpp>
#include <com/sun/star/text/XFootnote.hpp>
#include <com/sun/star/text/XFootnotesSupplier.hpp>
#include <com/sun/star/text/XEndnotesSupplier.hpp>
#include <com/sun/star/text/XTextFieldsSupplier.hpp>
#include <com/sun/star/text/XTextRange.hpp>
#include <com/sun/star/text/XTextTablesSupplier.hpp>
#include <com/sun/star/text/XTextTable.hpp>
#include <com/sun/star/text/XTextDocument.hpp>
#include <com/sun/star/style/ParagraphAdjust.hpp>
#include <com/sun/star/style/TabStop.hpp>
#include <com/sun/star/table/ShadowFormat.hpp>

#include <basegfx/utils/gradienttools.hxx>
#include <comphelper/sequenceashashmap.hxx>
#include <docmodel/uno/UnoGradientTools.hxx>
#include <tools/UnitConversion.hxx>
#include <comphelper/propertyvalue.hxx>
#include <officecfg/Office/Common.hxx>
#include <test/commontesttools.hxx>

#include <unotxdoc.hxx>
#include <docsh.hxx>
#include <wrtsh.hxx>
#include <fmtpdsc.hxx>
#include <IDocumentContentOperations.hxx>
#include <IDocumentSettingAccess.hxx>
#include <itabenum.hxx>
#include <frameformats.hxx>
#include <frmmgr.hxx>
#include <formatflysplit.hxx>
#include <fmtwrapinfluenceonobjpos.hxx>
#include <fmtftntx.hxx>

using namespace css;

namespace
{
class Test : public SwModelTestBase
{
public:
    Test()
        : SwModelTestBase(u"/sw/qa/extras/rtfexport/data/"_ustr)
    {
    }
    uno::Reference<text::XTextTable> getTableByFirstCellText(std::u16string_view aText)
    {
        uno::Reference<text::XTextTablesSupplier> xSupplier(mxComponent, uno::UNO_QUERY_THROW);
        auto xTables = xSupplier->getTextTables();
        for (const OUString& rName : xTables->getElementNames())
        {
            uno::Reference<text::XTextTable> xTable(xTables->getByName(rName),
                                                    uno::UNO_QUERY_THROW);
            uno::Reference<text::XTextRange> xCell(xTable->getCellByName(u"A1"_ustr),
                                                   uno::UNO_QUERY_THROW);
            if (xCell->getString() == aText)
                return xTable;
        }
        CPPUNIT_FAIL("Table not found by first-cell text");
    }
};

CPPUNIT_TEST_FIXTURE(Test, testTdf155663)
{
    auto verify = [this](bool bIsExport = false)
    {
        auto const xShape(getShape(1));
        if (!bIsExport)
        {
            CPPUNIT_ASSERT_EQUAL(sal_Int32(2004), xShape->getSize().Height);
            CPPUNIT_ASSERT_EQUAL(sal_Int32(2004), xShape->getSize().Width);
        }
        else // bit of rounding loss?
        {
            CPPUNIT_ASSERT_EQUAL(sal_Int32(2013), xShape->getSize().Height);
            CPPUNIT_ASSERT_EQUAL(sal_Int32(2013), xShape->getSize().Width);
        }
        CPPUNIT_ASSERT_EQUAL(sal_Int32(123),
                             getProperty<text::GraphicCrop>(xShape, u"GraphicCrop"_ustr).Top);
        CPPUNIT_ASSERT_EQUAL(sal_Int32(123),
                             getProperty<text::GraphicCrop>(xShape, u"GraphicCrop"_ustr).Bottom);
        CPPUNIT_ASSERT_EQUAL(sal_Int32(123),
                             getProperty<text::GraphicCrop>(xShape, u"GraphicCrop"_ustr).Left);
        CPPUNIT_ASSERT_EQUAL(sal_Int32(123),
                             getProperty<text::GraphicCrop>(xShape, u"GraphicCrop"_ustr).Right);
    };
    createSwDoc("piccrop.rtf");
    verify();
    saveAndReload(TestFilter::RTF);
    verify(/*bIsExport*/ true);
}

CPPUNIT_TEST_FIXTURE(Test, testTdf158586_0)
{
    auto verify = [this]()
    {
        // The specified page break must be lost because it is in a text frame
        CPPUNIT_ASSERT_EQUAL(1, getPages());
        CPPUNIT_ASSERT_EQUAL(1, getParagraphs());

        // There should be no empty paragraph at the start
        xmlDocUniquePtr pLayout = parseLayoutDump();
        assertXPath(pLayout, "//anchored", 1);
        assertXPathContent(pLayout, "/root/page[1]/body//txt", u"First page");
    };
    createSwDoc("tdf158586_pageBreak0.rtf");
    verify();
    saveAndReload(TestFilter::RTF);
    verify();
}

CPPUNIT_TEST_FIXTURE(Test, testTdf158586_0B)
{
    auto verify = [this]()
    {
        // The specified page break must be lost because it is in a text frame
        CPPUNIT_ASSERT_EQUAL(1, getPages());
        CPPUNIT_ASSERT_EQUAL(1, getParagraphs());

        // There should be no empty paragraph at the start
        xmlDocUniquePtr pLayout = parseLayoutDump();
        assertXPath(pLayout, "//anchored", 1);
        assertXPathContent(pLayout, "/root/page[1]/body//txt", u"First page");
    };
    createSwDoc("tdf158586_pageBreak0B.rtf");
    verify();
    saveAndReload(TestFilter::RTF);
    verify();
}

CPPUNIT_TEST_FIXTURE(Test, testTdf158586_1)
{
    auto verify = [this]()
    {
        // None of the specified text frame settings initiates a real text frame - page break not lost
        CPPUNIT_ASSERT_EQUAL(2, getPages());
        CPPUNIT_ASSERT_EQUAL(2, getParagraphs());

        // There should be no empty carriage return at the start of the second page
        xmlDocUniquePtr pLayout = parseLayoutDump();
        // on import there is a section on page 2; on reimport there is no section
        // (probably not an important difference?)
        assertXPathContent(pLayout, "/root/page[2]/body//txt", u"Second page");
    };
    createSwDoc("tdf158586_pageBreak1.rtf");
    verify();
    saveAndReload(TestFilter::RTF);
    verify();
}

CPPUNIT_TEST_FIXTURE(Test, testTdf158586_1header)
{
    auto verify = [this]()
    {
        // None of the specified text frame settings initiates a real text frame - page break not lost
        CPPUNIT_ASSERT_EQUAL(2, getPages());
        CPPUNIT_ASSERT_EQUAL(2, getParagraphs());

        // There should be no empty carriage return at the start of the second page
        xmlDocUniquePtr pLayout = parseLayoutDump();
        // on import there is a section on page 2; on reimport there is no section
        // (probably not an important difference?)
        assertXPathContent(pLayout, "/root/page[2]/body//txt", u"Second page");
    };
    createSwDoc("tdf158586_pageBreak1_header.rtf");
    verify();
    saveAndReload(TestFilter::RTF);
    verify();
}

CPPUNIT_TEST_FIXTURE(Test, testTdf158586_lostFrame)
{
    auto verify = [this]()
    {
        // The anchor and align properties are sufficient to define a frame
        xmlDocUniquePtr pLayout = parseLayoutDump();
        assertXPath(pLayout, "//anchored", 1);
        assertXPathContent(pLayout, "//page[1]/body//txt", u"First page textbox 1st page");
        assertXPathContent(pLayout, "//page[2]/body//txt", u"2nd page");

        CPPUNIT_ASSERT_EQUAL(2, getPages());
    };
    createSwDoc("tdf158586_lostFrame.rtf");
    verify();
    saveAndReload(TestFilter::RTF);
    verify();
}

CPPUNIT_TEST_FIXTURE(Test, testTdf166953)
{
    auto verify = [this]()
    {
        xmlDocUniquePtr pLayout = parseLayoutDump();
        assertXPath(pLayout, "/root/page[1]/body/tab/row[1]/infos/bounds", "width", u"14149");
        // the problem was that this width was 544
        assertXPath(pLayout, "/root/page[1]/body/tab/row[1]/cell[1]/infos/bounds", "width",
                    u"14146");
        // there is another cell in this row that was added by writerfilter
        assertXPath(pLayout, "/root/page[1]/body/tab/row[2]/infos/bounds", "width", u"14149");
        // the problem was that this width was 544
        assertXPath(pLayout, "/root/page[1]/body/tab/row[2]/cell[1]/infos/bounds", "width",
                    u"2408");
        assertXPath(pLayout, "/root/page[1]/body/tab/row[2]/cell[2]/infos/bounds", "width",
                    u"11738");
        // there is another cell in this row that was added by writerfilter
        assertXPath(pLayout, "/root/page[1]/body/tab/row[3]/infos/bounds", "width", u"14149");
        assertXPath(pLayout, "/root/page[1]/body/tab/row[3]/cell[1]/infos/bounds", "width",
                    u"3309");
        assertXPath(pLayout, "/root/page[1]/body/tab/row[3]/cell[2]/infos/bounds", "width",
                    u"1759");
        assertXPath(pLayout, "/root/page[1]/body/tab/row[3]/cell[3]/infos/bounds", "width",
                    u"1729");
        assertXPath(pLayout, "/root/page[1]/body/tab/row[3]/cell[4]/infos/bounds", "width",
                    u"1831");
        assertXPath(pLayout, "/root/page[1]/body/tab/row[3]/cell[5]/infos/bounds", "width",
                    u"1863");
        assertXPath(pLayout, "/root/page[1]/body/tab/row[3]/cell[6]/infos/bounds", "width",
                    u"1865");
        assertXPath(pLayout, "/root/page[1]/body/tab/row[3]/cell[7]/infos/bounds", "width",
                    u"1791");
        // there is another cell in this row that was already in the RTF
    };
    createSwDoc("Tpl-2min3_s1.rtf");
    verify();
    saveAndReload(TestFilter::RTF);
    verify();
}

CPPUNIT_TEST_FIXTURE(Test, testEndnotesAtSectEndRTF)
{
    // Given a document, endnotes at collected at section end:
    createSwDoc();
    {
        SwWrtShell* pWrtShell = getSwDocShell()->GetWrtShell();
        pWrtShell->SplitNode();
        pWrtShell->Up(/*bSelect=*/false);
        pWrtShell->Insert(u"x"_ustr);
        pWrtShell->Left(SwCursorSkipMode::Chars, /*bSelect=*/true, 1, /*bBasicCall=*/false);
        SwSectionData aSection(SectionType::Content, UIName(pWrtShell->GetUniqueSectionName()));
        pWrtShell->StartAction();
        SfxItemSet aSet(SfxItemSet::makeFixedSfxItemSet<RES_FTN_AT_TXTEND, RES_FRAMEDIR>(
            pWrtShell->GetAttrPool()));
        aSet.Put(SwFormatEndAtTextEnd(FTNEND_ATTXTEND));
        pWrtShell->InsertSection(aSection, &aSet);
        pWrtShell->EndAction();
        pWrtShell->InsertFootnote(OUString(), /*bEndNote=*/true);
    }

    // When saving to DOC:
    saveAndReload(TestFilter::RTF);

    // Then make sure the endnote position is section end:
    SwDoc* pDoc = getSwDoc();
    SwSectionFormats& rSections = pDoc->GetSections();
    SwSectionFormat* pFormat = rSections[0];
    // Without the accompanying fix in place, this test would have failed, endnotes were at doc end.
    CPPUNIT_ASSERT(pFormat->GetEndAtTextEnd().IsAtEnd());
}

CPPUNIT_TEST_FIXTURE(Test, testTdf158983)
{
    auto verify = [this]()
    {
        // the problem was that the page break was missing and the shapes were
        // all anchored to the same node

        xmlDocUniquePtr pLayout = parseLayoutDump();
        assertXPath(pLayout, "/root/page[1]/body/section/txt", 1);
        assertXPath(pLayout, "/root/page[1]/body/section/txt/anchored/fly", 1);
        // Word shows these shapes anchored in the fly, not body, but at least they are not lost
        assertXPath(pLayout, "/root/page[1]/body/section/txt/anchored/SwAnchoredDrawObject", 2);
        // page break, paragraph break, section break.
        assertXPath(pLayout, "/root/page[2]/body/section[1]/txt", 1);
        assertXPath(pLayout, "/root/page[2]/body/section[1]/txt/anchored", 0);
        assertXPath(pLayout, "/root/page[2]/body/section[2]/txt", 1);
        assertXPath(pLayout, "/root/page[2]/body/section[2]/txt/anchored/fly", 1);
        // Word shows these shapes anchored in the fly, not body, but at least they are not lost
        assertXPath(pLayout, "/root/page[2]/body/section[2]/txt/anchored/SwAnchoredDrawObject", 2);

        CPPUNIT_ASSERT_EQUAL(2, getPages());
    };
    createSwDoc("fdo55504-1-min.rtf");
    verify();
    saveAndReload(TestFilter::RTF);
    verify();
}

CPPUNIT_TEST_FIXTURE(Test, testAnnotationPar)
{
    auto verify = [this]()
    {
        // the problem was that the paragraph break following annotation was missing
        CPPUNIT_ASSERT_EQUAL(2, getParagraphs());
        CPPUNIT_ASSERT_EQUAL(
            u"Annotation"_ustr,
            getProperty<OUString>(
                getRun(getParagraph(
                           1, u"I ax xoixx xuxixx xxe xixxx. (Xaxxexx 1989 x.x. xaxax a)"_ustr),
                       2),
                u"TextPortionType"_ustr));
        CPPUNIT_ASSERT(
            !getProperty<OUString>(getParagraph(2, u"Xix\txaxa\tx-a\t\t\txix\tx xi = xa."_ustr),
                                   u"ListId"_ustr)
                 .isEmpty());
    };
    createSwDoc("tdf136445-1-min.rtf");
    verify();
    saveAndReload(TestFilter::RTF);
    verify();
}

CPPUNIT_TEST_FIXTURE(Test, testTdf158826_extraCR)
{
    auto verify = [this]()
    {
        // Note: this is a hand-minimized sample, and very likely doesn't follow RTF { } rules...

        // The page break defined before the document content should not cause a page break
        CPPUNIT_ASSERT_EQUAL(1, getPages());

        // There is a two-column floating table
        uno::Reference<text::XTextTable> xTable(getParagraphOrTable(1), uno::UNO_QUERY_THROW);
    };
    createSwDoc("tdf158826_extraCR.rtf");
    verify();
    saveAndReload(TestFilter::RTF);
    verify();
}

CPPUNIT_TEST_FIXTURE(Test, testTdf159824_axialGradient)
{
    // given a frame with an axial gradient (white - green - white)
    createSwDoc("tdf159824_axialGradient.odt");
    saveAndReload(TestFilter::RTF);

    uno::Reference<text::XTextFramesSupplier> xTextFramesSupplier(mxComponent, uno::UNO_QUERY);
    uno::Reference<container::XIndexAccess> xIndexAccess(xTextFramesSupplier->getTextFrames(),
                                                         uno::UNO_QUERY);
    uno::Reference<beans::XPropertySet> xFrame(xIndexAccess->getByIndex(0), uno::UNO_QUERY);
    CPPUNIT_ASSERT_EQUAL(drawing::FillStyle_GRADIENT,
                         getProperty<drawing::FillStyle>(xFrame, u"FillStyle"_ustr));
    awt::Gradient2 aGradient = getProperty<awt::Gradient2>(xFrame, u"FillGradient"_ustr);

    const Color aColA(0x127622); // green
    const Color aColB(0xffffff); // white

    CPPUNIT_ASSERT_EQUAL(awt::GradientStyle_AXIAL, aGradient.Style);
    CPPUNIT_ASSERT_EQUAL(aColA, Color(ColorTransparency, aGradient.StartColor));
    CPPUNIT_ASSERT_EQUAL(aColB, Color(ColorTransparency, aGradient.EndColor));
}

CPPUNIT_TEST_FIXTURE(Test, testTdf159824_gradientAngle1)
{
    auto verify = [this]()
    {
        // given a frame with a white (top) to lime (bottom) linear gradient at an RTF 1° angle
        uno::Reference<text::XTextFramesSupplier> xTextFramesSupplier(mxComponent, uno::UNO_QUERY);
        uno::Reference<container::XIndexAccess> xIndexAccess(xTextFramesSupplier->getTextFrames(),
                                                             uno::UNO_QUERY);
        uno::Reference<beans::XPropertySet> xFrame(xIndexAccess->getByIndex(0), uno::UNO_QUERY);
        CPPUNIT_ASSERT_EQUAL(drawing::FillStyle_GRADIENT,
                             getProperty<drawing::FillStyle>(xFrame, u"FillStyle"_ustr));
        awt::Gradient2 aGradient = getProperty<awt::Gradient2>(xFrame, u"FillGradient"_ustr);

        // MCGR: Use the completely imported transparency gradient to check for correctness
        basegfx::BColorStops aColorStops
            = model::gradient::getColorStopsFromUno(aGradient.ColorStops);

        CPPUNIT_ASSERT_EQUAL(size_t(2), aColorStops.size());
        CPPUNIT_ASSERT_EQUAL(awt::GradientStyle_LINEAR, aGradient.Style);
        CPPUNIT_ASSERT_EQUAL(sal_Int32(COL_WHITE), aGradient.StartColor);
        CPPUNIT_ASSERT_EQUAL(sal_Int32(8508442), aGradient.EndColor);
        // RTF 1° angle (in 1/60,000 degree units = 60,000) == LO 1° (in 1/10 degree units)
        CPPUNIT_ASSERT_EQUAL(sal_Int16(10), aGradient.Angle);
    };
    createSwDoc("tdf159824_gradientAngle1.rtf");
    verify();
    saveAndReload(TestFilter::RTF);
    verify();
}

CPPUNIT_TEST_FIXTURE(Test, testTdf159824_gradientAngle2)
{
    auto verify = [this]()
    {
        // This file is identical to gradientAngle1 except that the fillAngle is -2° instead of 1°.

        // given a frame with a lime (top) to white (bottom) linear gradient at an RTF -2° angle.
        uno::Reference<text::XTextFramesSupplier> xTextFramesSupplier(mxComponent, uno::UNO_QUERY);
        uno::Reference<container::XIndexAccess> xIndexAccess(xTextFramesSupplier->getTextFrames(),
                                                             uno::UNO_QUERY);
        uno::Reference<beans::XPropertySet> xFrame(xIndexAccess->getByIndex(0), uno::UNO_QUERY);
        CPPUNIT_ASSERT_EQUAL(drawing::FillStyle_GRADIENT,
                             getProperty<drawing::FillStyle>(xFrame, u"FillStyle"_ustr));
        awt::Gradient2 aGradient = getProperty<awt::Gradient2>(xFrame, u"FillGradient"_ustr);

        // MCGR: Use the completely imported transparency gradient to check for correctness
        basegfx::BColorStops aColorStops
            = model::gradient::getColorStopsFromUno(aGradient.ColorStops);
        CPPUNIT_ASSERT_EQUAL(size_t(2), aColorStops.size());
        // because of the negative angle, the colors were swapped compared to gradientAngle1.rtf
        CPPUNIT_ASSERT_EQUAL(awt::GradientStyle_LINEAR, aGradient.Style);
        CPPUNIT_ASSERT_EQUAL(sal_Int32(8508442), aGradient.StartColor);
        CPPUNIT_ASSERT_EQUAL(sal_Int32(COL_WHITE), aGradient.EndColor);
        // RTF -2° angle (in 1/60,000 degree units = -120,000) == LO 358° (in 1/10 degree units)
        CPPUNIT_ASSERT_EQUAL(sal_Int16(3580), aGradient.Angle);
    };
    createSwDoc("tdf159824_gradientAngle2.rtf");
    verify();
    saveAndReload(TestFilter::RTF);
    verify();
}

CPPUNIT_TEST_FIXTURE(Test, testTdf159824_gradientAngle3)
{
    auto verify = [this]()
    {
        // This file is identical to gradientAngle1 except that the fillAngle is 181° instead of 1°.

        // given a frame with a lime (top) to white (bottom) linear gradient at an RTF 181° angle.
        uno::Reference<text::XTextFramesSupplier> xTextFramesSupplier(mxComponent, uno::UNO_QUERY);
        uno::Reference<container::XIndexAccess> xIndexAccess(xTextFramesSupplier->getTextFrames(),
                                                             uno::UNO_QUERY);
        uno::Reference<beans::XPropertySet> xFrame(xIndexAccess->getByIndex(0), uno::UNO_QUERY);
        CPPUNIT_ASSERT_EQUAL(drawing::FillStyle_GRADIENT,
                             getProperty<drawing::FillStyle>(xFrame, u"FillStyle"_ustr));
        awt::Gradient2 aGradient = getProperty<awt::Gradient2>(xFrame, u"FillGradient"_ustr);

        // MCGR: Use the completely imported transparency gradient to check for correctness
        basegfx::BColorStops aColorStops
            = model::gradient::getColorStopsFromUno(aGradient.ColorStops);
        CPPUNIT_ASSERT_EQUAL(size_t(2), aColorStops.size());
        CPPUNIT_ASSERT_EQUAL(awt::GradientStyle_LINEAR, aGradient.Style);
        CPPUNIT_ASSERT_EQUAL(sal_Int32(COL_WHITE), aGradient.StartColor);
        CPPUNIT_ASSERT_EQUAL(sal_Int32(8508442), aGradient.EndColor);
        // RTF 181° angle (in 1/60,000 degree units) == LO 181° (in 1/10 degree units)
        CPPUNIT_ASSERT_EQUAL(sal_Int16(1810), aGradient.Angle);
    };
    createSwDoc("tdf159824_gradientAngle3.rtf");
    verify();
    saveAndReload(TestFilter::RTF);
    verify();
}

CPPUNIT_TEST_FIXTURE(Test, testTdf159824_gradientAngle4)
{
    auto verify = [this]()
    {
        // This file is identical to gradientAngle1 except that the fillAngle is -90° instead of 1°.

        // given a frame with a white (left) to lime (right) linear gradient at an RTF -90° angle
        uno::Reference<text::XTextFramesSupplier> xTextFramesSupplier(mxComponent, uno::UNO_QUERY);
        uno::Reference<container::XIndexAccess> xIndexAccess(xTextFramesSupplier->getTextFrames(),
                                                             uno::UNO_QUERY);
        uno::Reference<beans::XPropertySet> xFrame(xIndexAccess->getByIndex(0), uno::UNO_QUERY);
        CPPUNIT_ASSERT_EQUAL(drawing::FillStyle_GRADIENT,
                             getProperty<drawing::FillStyle>(xFrame, u"FillStyle"_ustr));
        awt::Gradient2 aGradient = getProperty<awt::Gradient2>(xFrame, u"FillGradient"_ustr);

        // MCGR: Use the completely imported transparency gradient to check for correctness
        basegfx::BColorStops aColorStops
            = model::gradient::getColorStopsFromUno(aGradient.ColorStops);
        CPPUNIT_ASSERT_EQUAL(size_t(2), aColorStops.size());
        // because of the negative angle, the colors were swapped compared to gradientAngle1.rtf
        CPPUNIT_ASSERT_EQUAL(awt::GradientStyle_LINEAR, aGradient.Style);
        CPPUNIT_ASSERT_EQUAL(sal_Int32(8508442), aGradient.StartColor);
        CPPUNIT_ASSERT_EQUAL(sal_Int32(COL_WHITE), aGradient.EndColor);
        // RTF -90° angle (in 1/60,000 degree units) == LO 270° (in 1/10 degree units)
        CPPUNIT_ASSERT_EQUAL(sal_Int16(2700), aGradient.Angle);
    };
    createSwDoc("tdf159824_gradientAngle4.rtf");
    verify();
    saveAndReload(TestFilter::RTF);
    verify();
}

CPPUNIT_TEST_FIXTURE(Test, testTdf160976_headerFooter)
{
    // given a nasty ODT with first-even-odd page styles, emulate using RTF's abilities
    auto verify = [this](bool bIsExported = false)
    {
        // Sanity check - always good to test when dealing with page styles and breaks.
        CPPUNIT_ASSERT_EQUAL(3, getPages());

        xmlDocUniquePtr pXmlDoc = parseLayoutDump();
        assertXPathContent(pXmlDoc, "/root/page[1]/footer/txt", u"First page first footer");
        assertXPathContent(pXmlDoc, "/root/page[2]/footer/txt", u"First Left");
        if (!bIsExported)
            assertXPathContent(pXmlDoc, "/root/page[3]/footer/txt", u"First Right");
    };
    createSwDoc("tdf160976_headerFooter.odt");
    verify();
    saveAndReload(TestFilter::RTF);
    verify(/*IsExported*/ true);

    //tdf#164748: export must have the all same footer settings as the first page
    auto xStyles = getStyles(u"PageStyles"_ustr);
    auto xPara = getParagraph(2, "2");
    OUString page2StyleName = getProperty<OUString>(xPara, u"PageDescName"_ustr);
    uno::Reference<beans::XPropertySet> page2Style;
    page2Style.set(xStyles->getByName(page2StyleName), uno::UNO_QUERY);
    CPPUNIT_ASSERT(getProperty<bool>(page2Style, u"FooterDynamicSpacing"_ustr));
    CPPUNIT_ASSERT_EQUAL(sal_Int32(915),
                         getProperty<sal_Int32>(page2Style, u"FooterBodyDistance"_ustr));
    CPPUNIT_ASSERT_EQUAL(sal_Int32(1016), getProperty<sal_Int32>(page2Style, u"FooterHeight"_ustr));

    // note: an unexpected header surfaces on page 3.
}

CPPUNIT_TEST_FIXTURE(Test, testTdf160976_headerFooter2)
{
    // given a typical ODT with first-follow page styles, emulate using RTF's abilities
    auto verify = [this]()
    {
        // Sanity check - always good to test when dealing with page styles and breaks.
        CPPUNIT_ASSERT_EQUAL(3, getPages());

        xmlDocUniquePtr pXmlDoc = parseLayoutDump();
        assertXPathContent(pXmlDoc, "/root/page[1]/footer/txt", u"First page first footer");
        assertXPathContent(pXmlDoc, "/root/page[2]/footer/txt", u"First page footer");
        assertXPathContent(pXmlDoc, "/root/page[3]/footer/txt", u"Default footer");
    };
    createSwDoc("tdf160976_headerFooter2.odt");
    verify();
    saveAndReload(TestFilter::RTF);
    verify();
}

CPPUNIT_TEST_FIXTURE(Test, testTdf160976_headerFooter3)
{
    // given a simple ODT with typical "different first" on the default page style
    auto verify = [this]()
    {
        // Sanity check - always good to test when dealing with page styles and breaks.
        CPPUNIT_ASSERT_EQUAL(3, getPages());

        xmlDocUniquePtr pXmlDoc = parseLayoutDump();
        assertXPathContent(pXmlDoc, "/root/page[1]/footer/txt", u"First page footer");
        assertXPathContent(pXmlDoc, "/root/page[2]/footer/txt", u"Default footer");
        assertXPathContent(pXmlDoc, "/root/page[3]/footer/txt", u"Default footer");
    };
    createSwDoc("tdf160976_headerFooter3.odt");
    verify();
    saveAndReload(TestFilter::RTF);
    verify();
}

CPPUNIT_TEST_FIXTURE(Test, testSectionBreakAfterSection)
{
    // Given a document that is modeled with a Writer section, followed by a paragraph with a new
    // page style ("section break"):
    createSwDoc("section-break-after-section.rtf");

    // When saving that document to RTF:
    saveAndReload(TestFilter::RTF);

    // Then make sure the 2nd paragraph starts on a new page after export, too:
    uno::Reference<text::XTextRange> xParagraph = getParagraph(2);
    // Without the accompanying fix in place, this test would have failed with:
    // - the property is of unexpected type or void: PageDescName
    // i.e. the 2nd paragraph was on the same page as the 1st one.
    auto aPageDescName = getProperty<OUString>(xParagraph, "PageDescName");
    CPPUNIT_ASSERT(!aPageDescName.isEmpty());
}

CPPUNIT_TEST_FIXTURE(Test, testTdf158830)
{
    auto verify = [this]()
    {
        //check centered text in table
        uno::Reference<text::XTextTablesSupplier> xTextTablesSupplier(mxComponent, uno::UNO_QUERY);
        uno::Reference<container::XIndexAccess> xTables(xTextTablesSupplier->getTextTables(),
                                                        uno::UNO_QUERY);
        uno::Reference<text::XTextTable> xTable(xTables->getByIndex(0), uno::UNO_QUERY);
        uno::Reference<text::XTextRange> xCell(xTable->getCellByName(u"A1"_ustr), uno::UNO_QUERY);
        uno::Reference<text::XTextRange> xPara = getParagraphOfText(1, xCell->getText());
        CPPUNIT_ASSERT_EQUAL(
            style::ParagraphAdjust_CENTER,
            static_cast<style::ParagraphAdjust>(getProperty<sal_Int16>(xPara, u"ParaAdjust"_ustr)));
    };
    createSwDoc("tdf158830.rtf");
    verify();
    saveAndReload(TestFilter::RTF);
    verify();
}

CPPUNIT_TEST_FIXTURE(Test, testTdf158978)
{
    auto verify = [this]()
    {
        //check right alignment in table1 or table3
        uno::Reference<text::XTextTablesSupplier> xTextTablesSupplier(mxComponent, uno::UNO_QUERY);
        uno::Reference<container::XIndexAccess> xTables(xTextTablesSupplier->getTextTables(),
                                                        uno::UNO_QUERY);
        uno::Reference<text::XTextTable> xTable(xTables->getByIndex(0), uno::UNO_QUERY);
        uno::Reference<text::XTextRange> xCell(xTable->getCellByName(u"A1"_ustr), uno::UNO_QUERY);
        uno::Reference<text::XTextRange> xPara = getParagraphOfText(1, xCell->getText());
        CPPUNIT_ASSERT_EQUAL(
            style::ParagraphAdjust_RIGHT,
            static_cast<style::ParagraphAdjust>(getProperty<sal_Int16>(xPara, u"ParaAdjust"_ustr)));
    };
    createSwDoc("tdf158978.rtf");
    verify();
    saveAndReload(TestFilter::RTF);
    verify();
}

CPPUNIT_TEST_FIXTURE(Test, testNotesAuthorDate)
{
    createSwDoc("text-with-comment.rtf");

    // Remove all personal info
    ScopedConfigValue<officecfg::Office::Common::Security::Scripting::RemovePersonalInfoOnSaving>
        aCfg(true);
    saveAndReload(TestFilter::RTF);

    SvStream* pStream = maTempFile.GetStream(StreamMode::READ);
    CPPUNIT_ASSERT(pStream);
    OString aRtfContent(read_uInt8s_ToOString(*pStream, pStream->TellEnd()));

    // Make sure user name was anonymized
    CPPUNIT_ASSERT_EQUAL(sal_Int32(-1), aRtfContent.indexOf("\\atnauthor Max Mustermann", 0));
    CPPUNIT_ASSERT(aRtfContent.indexOf("\\atnauthor Author1", 0) >= 0);

    // Make sure user initials were anonymized
    CPPUNIT_ASSERT_EQUAL(sal_Int32(-1), aRtfContent.indexOf("\\atnid MM", 0));
    CPPUNIT_ASSERT(aRtfContent.indexOf("\\atnid A1", 0) >= 0);

    // Make sure no date is set
    CPPUNIT_ASSERT_EQUAL(sal_Int32(-1), aRtfContent.indexOf("\\atndate", 0));
}

CPPUNIT_TEST_FIXTURE(Test, testChangesAuthor)
{
    createSwDoc("text-change-tracking.rtf");

    // Remove all personal info
    ScopedConfigValue<officecfg::Office::Common::Security::Scripting::RemovePersonalInfoOnSaving>
        aCfg(true);
    saveAndReload(TestFilter::RTF);

    SvStream* pStream = maTempFile.GetStream(StreamMode::READ);
    CPPUNIT_ASSERT(pStream);
    OString aRtfContent(read_uInt8s_ToOString(*pStream, pStream->TellEnd()));

    // Make sure user name was anonymized
    CPPUNIT_ASSERT_EQUAL(sal_Int32(-1),
                         aRtfContent.indexOf("\\revtbl {Unknown;}{Max Mustermann;}", 0));
    CPPUNIT_ASSERT(aRtfContent.indexOf("\\revtbl {Author1;}{Author2;}", 0) >= 0);

    // Make sure no date is set
    CPPUNIT_ASSERT_EQUAL(sal_Int32(-1), aRtfContent.indexOf("\\revdttmdel", 0));
}

CPPUNIT_TEST_FIXTURE(Test, testTdf158982)
{
    auto verify = [this]()
    {
        //check table count == 6
        // check left margin in a cell of the last table
        //
        uno::Reference<text::XTextTablesSupplier> xTextTablesSupplier(mxComponent, uno::UNO_QUERY);
        uno::Reference<container::XIndexAccess> xTables(xTextTablesSupplier->getTextTables(),
                                                        uno::UNO_QUERY);
        CPPUNIT_ASSERT_EQUAL(sal_Int32(6), xTables->getCount());
        uno::Reference<text::XTextTable> xTable(xTables->getByIndex(5), uno::UNO_QUERY);
        uno::Reference<text::XTextRange> xCell(xTable->getCellByName(u"A2"_ustr), uno::UNO_QUERY);
        uno::Reference<text::XTextRange> xPara = getParagraphOfText(1, xCell->getText());
        CPPUNIT_ASSERT_EQUAL(static_cast<sal_Int32>(508),
                             getProperty<sal_Int32>(xPara, u"ParaLeftMargin"_ustr));
    };
    createSwDoc("tdf158982.rtf");
    verify();
    saveAndReload(TestFilter::RTF);
    verify();
}

CPPUNIT_TEST_FIXTURE(Test, testTdf161864)
{
    auto verify = [this]()
    {
        //check bullet size at position 0, 22, 45 with 4/11/16 pt
        uno::Reference<text::XTextDocument> xTextDocument(mxComponent, uno::UNO_QUERY);
        uno::Reference<text::XText> xText = xTextDocument->getText();
        uno::Reference<text::XTextCursor> xCursor = xText->createTextCursor();
        uno::Reference<beans::XPropertySet> xPropSet(xCursor, uno::UNO_QUERY);
        xCursor->goRight(1, true);
        CPPUNIT_ASSERT_EQUAL(uno::Any(float(4)), xPropSet->getPropertyValue(u"CharHeight"_ustr));
        xCursor->goRight(21, false);
        xCursor->goRight(1, true);
        CPPUNIT_ASSERT_EQUAL(uno::Any(float(11)), xPropSet->getPropertyValue(u"CharHeight"_ustr));
        xCursor->goRight(22, false);
        xCursor->goRight(1, true);
        CPPUNIT_ASSERT_EQUAL(uno::Any(float(16)), xPropSet->getPropertyValue(u"CharHeight"_ustr));
    };
    createSwDoc("tdf161864.rtf");
    verify();
    saveAndReload(TestFilter::RTF);
    verify();
}

CPPUNIT_TEST_FIXTURE(Test, testTdf161878)
{
    auto verify = [this]()
    {
        //check that the IF field is a pos 2
        uno::Reference<text::XTextDocument> xTextDocument(mxComponent, uno::UNO_QUERY);
        uno::Reference<text::XText> xText = xTextDocument->getText();
        uno::Reference<text::XTextCursor> xCursor = xText->createTextCursor();
        uno::Reference<beans::XPropertySet> xPropSet(xCursor, uno::UNO_QUERY);
        xCursor->goRight(2, false);
        uno::Any xField = xPropSet->getPropertyValue("TextField");
        CPPUNIT_ASSERT(xField.hasValue());
    };
    createSwDoc("tdf161878.rtf");
    verify();
    saveAndReload(TestFilter::RTF);
    verify();
}

CPPUNIT_TEST_FIXTURE(Test, testTdf165564)
{
    auto verify = [this]()
    {
        auto para1 = getParagraph(1);
        CPPUNIT_ASSERT_EQUAL(u"iXEndnote testiiY"_ustr, para1->getString());
        auto para2 = getParagraph(2);
        CPPUNIT_ASSERT_EQUAL(u"*1Footnote test2+"_ustr, para2->getString());
    };
    createSwDoc("tdf165564.odt");
    verify();
    saveAndReload(TestFilter::RTF);
    verify();
}

CPPUNIT_TEST_FIXTURE(Test, testTdf166620)
{
    createSwDoc();
    {
        SwWrtShell* pWrtShell = getSwDocShell()->GetWrtShell();
        pWrtShell->Insert(u"Body text"_ustr);
        pWrtShell->InsertFootnote({}, /*bEndNote=*/true, /*bEdit=*/true);
        pWrtShell->Insert(u"Endnote text"_ustr);
    }

    // Exporting to a Word format, a tab is prepended to the endnote text. When imported, the
    // NoGapAfterNoteNumber compatibility flag is enabled; and the exported tab is the only thing
    // that separates the number and the text. The tab must not be stripped away on import.
    saveAndReload(TestFilter::RTF);
    {
        auto xFactory = mxComponent.queryThrow<lang::XMultiServiceFactory>();
        auto xSettings = xFactory->createInstance(u"com.sun.star.document.Settings"_ustr);
        CPPUNIT_ASSERT(getProperty<bool>(xSettings, u"NoGapAfterNoteNumber"_ustr));

        auto xSupplier = mxComponent.queryThrow<text::XEndnotesSupplier>();
        auto xEndnotes = xSupplier->getEndnotes();
        CPPUNIT_ASSERT_EQUAL(sal_Int32(1), xEndnotes->getCount());
        auto xEndnoteText = xEndnotes->getByIndex(0).queryThrow<text::XText>();
        CPPUNIT_ASSERT_EQUAL(u"\tEndnote text"_ustr, xEndnoteText->getString());
    }
    // Do a second round-trip. It must not duplicate the tab.
    saveAndReload(TestFilter::RTF);
    {
        auto xFactory = mxComponent.queryThrow<lang::XMultiServiceFactory>();
        auto xSettings = xFactory->createInstance(u"com.sun.star.document.Settings"_ustr);
        CPPUNIT_ASSERT(getProperty<bool>(xSettings, u"NoGapAfterNoteNumber"_ustr));

        auto xSupplier = mxComponent.queryThrow<text::XEndnotesSupplier>();
        auto xEndnotes = xSupplier->getEndnotes();
        CPPUNIT_ASSERT_EQUAL(sal_Int32(1), xEndnotes->getCount());
        auto xEndnoteText = xEndnotes->getByIndex(0).queryThrow<text::XText>();
        CPPUNIT_ASSERT_EQUAL(u"\tEndnote text"_ustr, xEndnoteText->getString());

        // Remove the tab
        xEndnoteText->setString(u"Endnote text"_ustr);
    }
    // Do a third round-trip. It must not introduce the tab, because of the compatibility flag.
    saveAndReload(TestFilter::RTF);
    {
        auto xFactory = mxComponent.queryThrow<lang::XMultiServiceFactory>();
        auto xSettings = xFactory->createInstance(u"com.sun.star.document.Settings"_ustr);
        CPPUNIT_ASSERT(getProperty<bool>(xSettings, u"NoGapAfterNoteNumber"_ustr));

        auto xSupplier = mxComponent.queryThrow<text::XEndnotesSupplier>();
        auto xEndnotes = xSupplier->getEndnotes();
        CPPUNIT_ASSERT_EQUAL(sal_Int32(1), xEndnotes->getCount());
        auto xEndnoteText = xEndnotes->getByIndex(0).queryThrow<text::XText>();
        CPPUNIT_ASSERT_EQUAL(u"Endnote text"_ustr, xEndnoteText->getString());
    }
}

CPPUNIT_TEST_FIXTURE(Test, testTdf155835)
{
    // Given a document with an encoding defined for a specific font that is defined for a main
    // text run, which has a footnote substream; but the substream doesn't specify own font, and
    // therefore depends on the parent current state:
    createSwDoc("substream-reusing-parent-encoding.rtf");
    {
        auto xSupplier = mxComponent.queryThrow<text::XFootnotesSupplier>();
        auto xFootnotes = xSupplier->getFootnotes();
        CPPUNIT_ASSERT_EQUAL(sal_Int32(1), xFootnotes->getCount());
        auto xEndnoteText = xFootnotes->getByIndex(0).queryThrow<text::XText>();
        // Check that the footnote encoding was correct; without the fix, this would fail with
        // - Expected: Текст сноски
        // - Actual  : Òåêñò ñíîñêè
        CPPUNIT_ASSERT_EQUAL(u"Текст сноски"_ustr, xEndnoteText->getString());
    }
    // Check export, too
    saveAndReload(TestFilter::RTF);
    {
        auto xSupplier = mxComponent.queryThrow<text::XFootnotesSupplier>();
        auto xFootnotes = xSupplier->getFootnotes();
        CPPUNIT_ASSERT_EQUAL(sal_Int32(1), xFootnotes->getCount());
        auto xEndnoteText = xFootnotes->getByIndex(0).queryThrow<text::XText>();
        CPPUNIT_ASSERT_EQUAL(u"Текст сноски"_ustr, xEndnoteText->getString());
    }
}

CPPUNIT_TEST_FIXTURE(Test, testTdf121493)
{
    // Given a document with three tables, having different order of a row's cellxN and trleftN:
    createSwDoc("tdf121493.rtf");
    {
        xmlDocUniquePtr pLayout = parseLayoutDump();
        // 1st table, having \cellx8000\cellx9000\trleft1000
        assertXPath(pLayout, "//tab[1]['pass 1']/infos/prtBounds", "left", u"1000");
        assertXPath(pLayout, "//tab[1]['pass 1']/row/cell[1]/infos/bounds", "width", u"7000");
        assertXPath(pLayout, "//tab[1]['pass 1']/row/cell[2]/infos/bounds", "width", u"1000");
        // 2nd table, having \trleft1000\cellx8000\cellx9000
        assertXPath(pLayout, "//tab[2]['pass 1']/infos/prtBounds", "left", u"1000");
        assertXPath(pLayout, "//tab[2]['pass 1']/row/cell[1]/infos/bounds", "width", u"7000");
        assertXPath(pLayout, "//tab[2]['pass 1']/row/cell[2]/infos/bounds", "width", u"1000");
        // 3rd table, having \trleft0\cellx8000\cellx9000
        assertXPath(pLayout, "//tab[3]['pass 1']/infos/prtBounds", "left", u"0");
        assertXPath(pLayout, "//tab[3]['pass 1']/row/cell[1]/infos/bounds", "width", u"8000");
        assertXPath(pLayout, "//tab[3]['pass 1']/row/cell[2]/infos/bounds", "width", u"1000");
    }
    // Check export, too
    saveAndReload(TestFilter::RTF);
    {
        xmlDocUniquePtr pLayout = parseLayoutDump();
        // Rounding (or maybe off-by-one?) errors sadly hit the test
        // 1st table
        assertXPath(pLayout, "//tab[1]['pass 2']/infos/prtBounds", "left", u"1000");
        OUString width = getXPath(pLayout, "//tab[1]['pass 2']/row/cell[1]/infos/bounds", "width");
        CPPUNIT_ASSERT_DOUBLES_EQUAL(7000, width.toInt32(), 1);
        width = getXPath(pLayout, "//tab[1]['pass 2']/row/cell[2]/infos/bounds", "width");
        CPPUNIT_ASSERT_DOUBLES_EQUAL(1000, width.toInt32(), 1);
        // 2nd table
        assertXPath(pLayout, "//tab[2]['pass 2']/infos/prtBounds", "left", u"1000");
        width = getXPath(pLayout, "//tab[2]['pass 2']/row/cell[1]/infos/bounds", "width");
        CPPUNIT_ASSERT_DOUBLES_EQUAL(7000, width.toInt32(), 1);
        width = getXPath(pLayout, "//tab[2]['pass 2']/row/cell[2]/infos/bounds", "width");
        CPPUNIT_ASSERT_DOUBLES_EQUAL(1000, width.toInt32(), 1);
        // 3rd table
        assertXPath(pLayout, "//tab[3]['pass 2']/infos/prtBounds", "left", u"0");
        width = getXPath(pLayout, "//tab[3]['pass 2']/row/cell[1]/infos/bounds", "width");
        CPPUNIT_ASSERT_DOUBLES_EQUAL(8000, width.toInt32(), 1);
        width = getXPath(pLayout, "//tab[3]['pass 2']/row/cell[2]/infos/bounds", "width");
        CPPUNIT_ASSERT_DOUBLES_EQUAL(1000, width.toInt32(), 1);
    }
}

CPPUNIT_TEST_FIXTURE(Test, testTdf167169)
{
    // Given a document with four tables, having different values for tblindN and trleftN:
    createSwDoc("tdf167169.rtf");
    {
        xmlDocUniquePtr pLayout = parseLayoutDump();
        assertXPath(pLayout, "//tab", 4);
        // 1st table, having \tblind1000\tblindtype3\cellx8000\cellx9000
        assertXPath(pLayout, "//tab[1]['pass 1']/infos/prtBounds", "left", u"1000");
        assertXPath(pLayout, "//tab[1]['pass 1']/row/cell[1]/infos/bounds", "width", u"8000");
        assertXPath(pLayout, "//tab[1]['pass 1']/row/cell[2]/infos/bounds", "width", u"1000");
        // 2nd table, having \trleft500\tblind1000\tblindtype3\cellx8000\cellx9000
        assertXPath(pLayout, "//tab[2]['pass 1']/infos/prtBounds", "left", u"1000");
        assertXPath(pLayout, "//tab[2]['pass 1']/row/cell[1]/infos/bounds", "width", u"7500");
        assertXPath(pLayout, "//tab[2]['pass 1']/row/cell[2]/infos/bounds", "width", u"1000");
        // 3rd table, having \trleft1000\tblind1000\tblindtype3\cellx8000\cellx9000
        assertXPath(pLayout, "//tab[3]['pass 1']/infos/prtBounds", "left", u"1000");
        assertXPath(pLayout, "//tab[3]['pass 1']/row/cell[1]/infos/bounds", "width", u"7000");
        assertXPath(pLayout, "//tab[3]['pass 1']/row/cell[2]/infos/bounds", "width", u"1000");
        // 4th table, having \trleft1500\tblind1000\tblindtype3\cellx8000\cellx9000
        assertXPath(pLayout, "//tab[4]['pass 1']/infos/prtBounds", "left", u"1000");
        assertXPath(pLayout, "//tab[4]['pass 1']/row/cell[1]/infos/bounds", "width", u"6500");
        assertXPath(pLayout, "//tab[4]['pass 1']/row/cell[2]/infos/bounds", "width", u"1000");
    }
    // Check export, too
    saveAndReload(TestFilter::RTF);
    {
        xmlDocUniquePtr pLayout = parseLayoutDump();
        assertXPath(pLayout, "//tab", 4);
        // Rounding (or maybe off-by-one?) errors sadly hit the test
        // 1st table
        assertXPath(pLayout, "//tab[1]['pass 2']/infos/prtBounds", "left", u"1000");
        OUString width = getXPath(pLayout, "//tab[1]['pass 2']/row/cell[1]/infos/bounds", "width");
        CPPUNIT_ASSERT_DOUBLES_EQUAL(8000, width.toInt32(), 1);
        width = getXPath(pLayout, "//tab[1]['pass 2']/row/cell[2]/infos/bounds", "width");
        CPPUNIT_ASSERT_DOUBLES_EQUAL(1000, width.toInt32(), 1);
        // 2nd table
        assertXPath(pLayout, "//tab[2]['pass 2']/infos/prtBounds", "left", u"1000");
        width = getXPath(pLayout, "//tab[2]['pass 2']/row/cell[1]/infos/bounds", "width");
        CPPUNIT_ASSERT_DOUBLES_EQUAL(7500, width.toInt32(), 1);
        width = getXPath(pLayout, "//tab[2]['pass 2']/row/cell[2]/infos/bounds", "width");
        CPPUNIT_ASSERT_DOUBLES_EQUAL(1000, width.toInt32(), 1);
        // 3rd table
        assertXPath(pLayout, "//tab[3]['pass 2']/infos/prtBounds", "left", u"1000");
        width = getXPath(pLayout, "//tab[3]['pass 2']/row/cell[1]/infos/bounds", "width");
        CPPUNIT_ASSERT_DOUBLES_EQUAL(7000, width.toInt32(), 1);
        width = getXPath(pLayout, "//tab[3]['pass 2']/row/cell[2]/infos/bounds", "width");
        CPPUNIT_ASSERT_DOUBLES_EQUAL(1000, width.toInt32(), 1);
        // 4th table
        assertXPath(pLayout, "//tab[4]['pass 2']/infos/prtBounds", "left", u"1000");
        width = getXPath(pLayout, "//tab[4]['pass 2']/row/cell[1]/infos/bounds", "width");
        CPPUNIT_ASSERT_DOUBLES_EQUAL(6500, width.toInt32(), 1);
        width = getXPath(pLayout, "//tab[4]['pass 2']/row/cell[2]/infos/bounds", "width");
        CPPUNIT_ASSERT_DOUBLES_EQUAL(1000, width.toInt32(), 1);
    }
}

CPPUNIT_TEST_FIXTURE(Test, testTdf167185)
{
    // Given a document with a table with a single \trleft1260\cellx4379\cellx5896
    // and five rows, all sharing the same row data:
    createSwDoc("tdf167185.rtf");
    {
        xmlDocUniquePtr pLayout = parseLayoutDump();
        assertXPath(pLayout, "//tab['pass 1']", 1);
        assertXPath(pLayout, "//tab['pass 1']/row", 5);
        assertXPath(pLayout, "//tab['pass 1']/row[1]/cell", 2);
        assertXPath(pLayout, "//tab['pass 1']/row[1]/cell[1]/infos/bounds", "width", u"3119");
        assertXPath(pLayout, "//tab['pass 1']/row[1]/cell[2]/infos/bounds", "width", u"1517");
        assertXPath(pLayout, "//tab['pass 1']/row[2]/cell", 2);
        assertXPath(pLayout, "//tab['pass 1']/row[2]/cell[1]/infos/bounds", "width", u"3119");
        assertXPath(pLayout, "//tab['pass 1']/row[2]/cell[2]/infos/bounds", "width", u"1517");
        assertXPath(pLayout, "//tab['pass 1']/row[3]/cell", 2);
        assertXPath(pLayout, "//tab['pass 1']/row[3]/cell[1]/infos/bounds", "width", u"3119");
        assertXPath(pLayout, "//tab['pass 1']/row[3]/cell[2]/infos/bounds", "width", u"1517");
        assertXPath(pLayout, "//tab['pass 1']/row[4]/cell", 2);
        assertXPath(pLayout, "//tab['pass 1']/row[4]/cell[1]/infos/bounds", "width", u"3119");
        assertXPath(pLayout, "//tab['pass 1']/row[4]/cell[2]/infos/bounds", "width", u"1517");
        assertXPath(pLayout, "//tab['pass 1']/row[5]/cell", 2);
        assertXPath(pLayout, "//tab['pass 1']/row[5]/cell[1]/infos/bounds", "width", u"3119");
        assertXPath(pLayout, "//tab['pass 1']/row[5]/cell[2]/infos/bounds", "width", u"1517");
    }
    // Check export, too
    saveAndReload(TestFilter::RTF);
    {
        xmlDocUniquePtr pLayout = parseLayoutDump();
        assertXPath(pLayout, "//tab['pass 2']", 1);
        assertXPath(pLayout, "//tab['pass 2']/row", 5);
        assertXPath(pLayout, "//tab['pass 2']/row[1]/cell", 2);
        // Rounding (or maybe off-by-one?) errors sadly hit the test
        OUString width1 = getXPath(pLayout, "//tab['pass 2']/row[1]/cell[1]/infos/bounds", "width");
        CPPUNIT_ASSERT_DOUBLES_EQUAL(3119, width1.toInt32(), 1);
        OUString width2 = getXPath(pLayout, "//tab['pass 2']/row[1]/cell[2]/infos/bounds", "width");
        CPPUNIT_ASSERT_DOUBLES_EQUAL(1517, width2.toInt32(), 1);
        assertXPath(pLayout, "//tab['pass 2']/row[2]/cell", 2);
        assertXPath(pLayout, "//tab['pass 2']/row[2]/cell[1]/infos/bounds", "width", width1);
        assertXPath(pLayout, "//tab['pass 2']/row[2]/cell[2]/infos/bounds", "width", width2);
        assertXPath(pLayout, "//tab['pass 2']/row[3]/cell", 2);
        assertXPath(pLayout, "//tab['pass 2']/row[3]/cell[1]/infos/bounds", "width", width1);
        assertXPath(pLayout, "//tab['pass 2']/row[3]/cell[2]/infos/bounds", "width", width2);
        assertXPath(pLayout, "//tab['pass 2']/row[4]/cell", 2);
        assertXPath(pLayout, "//tab['pass 2']/row[4]/cell[1]/infos/bounds", "width", width1);
        assertXPath(pLayout, "//tab['pass 2']/row[4]/cell[2]/infos/bounds", "width", width2);
        assertXPath(pLayout, "//tab['pass 2']/row[5]/cell", 2);
        assertXPath(pLayout, "//tab['pass 2']/row[5]/cell[1]/infos/bounds", "width", width1);
        assertXPath(pLayout, "//tab['pass 2']/row[5]/cell[2]/infos/bounds", "width", width2);
    }
}

CPPUNIT_TEST_FIXTURE(Test, testTdf167512)
{
    // Given a document with a text box with a paragraph in a list, followed by a paragraph not
    // in a list:
    createSwDoc("tdf167512.rtf");
    {
        CPPUNIT_ASSERT_EQUAL(1, getShapes());
        auto xTextBox = getShape(1).queryThrow<text::XText>();
        // First paragraph is not in list
        auto xParagraph = getParagraphOfText(1, xTextBox, u"AAA"_ustr);
        CPPUNIT_ASSERT(getProperty<OUString>(xParagraph, u"ListId"_ustr).isEmpty());
        // Second paragraph is in list (its ListId is not empty)
        xParagraph = getParagraphOfText(2, xTextBox, u"BBB"_ustr);
        CPPUNIT_ASSERT(!getProperty<OUString>(xParagraph, u"ListId"_ustr).isEmpty());
        // Third paragraph is not in list
        xParagraph = getParagraphOfText(3, xTextBox, u"CCC"_ustr);
        CPPUNIT_ASSERT(getProperty<OUString>(xParagraph, u"ListId"_ustr).isEmpty());
    }
    // Check export
    saveAndReload(TestFilter::RTF);
    {
        CPPUNIT_ASSERT_EQUAL(1, getShapes());
        auto xTextBox = getShape(1).queryThrow<text::XText>();
        // First paragraph is not in list
        auto xParagraph = getParagraphOfText(1, xTextBox, u"AAA"_ustr);
        CPPUNIT_ASSERT(getProperty<OUString>(xParagraph, u"ListId"_ustr).isEmpty());
        // Second paragraph is in list (its ListId is not empty)
        xParagraph = getParagraphOfText(2, xTextBox, u"BBB"_ustr);
        CPPUNIT_ASSERT(!getProperty<OUString>(xParagraph, u"ListId"_ustr).isEmpty());
        // Third paragraph is not in list
        xParagraph = getParagraphOfText(3, xTextBox, u"CCC"_ustr);
        // Without the fix, this failed, because on export, the paragraph's properties weren't
        // reset to defaults using \pard when starting next paragraph; so the list continued:
        CPPUNIT_ASSERT(getProperty<OUString>(xParagraph, u"ListId"_ustr).isEmpty());
    }
}

CPPUNIT_TEST_FIXTURE(Test, testTdf167569)
{
    // Given an RTF having default text size of 12 pt, with a list, which elements' markers get
    // their size of 6 pt from paragraph marker formatting:
    createSwDoc("tdf167569.rtf");

    {
        comphelper::SequenceAsHashMap markerProperties;
        markerProperties << getProperty<uno::Sequence<beans::NamedValue>>(getParagraph(1),
                                                                          u"ListAutoFormat"_ustr);
        CPPUNIT_ASSERT_EQUAL(6.0f, markerProperties[u"CharHeight"_ustr].get<float>());

        markerProperties.clear();
        markerProperties << getProperty<uno::Sequence<beans::NamedValue>>(getParagraph(2),
                                                                          u"ListAutoFormat"_ustr);
        CPPUNIT_ASSERT_EQUAL(6.0f, markerProperties[u"CharHeight"_ustr].get<float>());

        xmlDocUniquePtr pLayout = parseLayoutDump();
        auto lineHeight = getXPath(pLayout, "//txt[1]['pass 1']/infos/prtBounds", "height");
        CPPUNIT_ASSERT_LESS(sal_Int32(150), lineHeight.toInt32()); // expected value is around 140
        lineHeight = getXPath(pLayout, "//txt[2]['pass 1']/infos/prtBounds", "height");
        CPPUNIT_ASSERT_LESS(sal_Int32(150), lineHeight.toInt32());
    }

    // After round-tripping the RTF, the marker properties must not get lost; previously, the
    // bullets became large, which additionally increased overall line height.
    saveAndReload(TestFilter::RTF);

    {
        comphelper::SequenceAsHashMap markerProperties;
        // Before the export was implemented, this failed with
        // - the property is of unexpected type or void: ListAutoFormat
        // meaning that the paragraph marker property was lost
        markerProperties << getProperty<uno::Sequence<beans::NamedValue>>(getParagraph(1),
                                                                          u"ListAutoFormat"_ustr);
        CPPUNIT_ASSERT_EQUAL(6.0f, markerProperties[u"CharHeight"_ustr].get<float>());

        markerProperties.clear();
        markerProperties << getProperty<uno::Sequence<beans::NamedValue>>(getParagraph(2),
                                                                          u"ListAutoFormat"_ustr);
        CPPUNIT_ASSERT_EQUAL(6.0f, markerProperties[u"CharHeight"_ustr].get<float>());

        xmlDocUniquePtr pLayout = parseLayoutDump();
        auto lineHeight = getXPath(pLayout, "//txt[1]['pass 2']/infos/prtBounds", "height");
        // Before the export was implemented, these were 280
        CPPUNIT_ASSERT_LESS(sal_Int32(150), lineHeight.toInt32()); // expected value is around 140
        lineHeight = getXPath(pLayout, "//txt[2]['pass 2']/infos/prtBounds", "height");
        CPPUNIT_ASSERT_LESS(sal_Int32(150), lineHeight.toInt32());
    }
}

CPPUNIT_TEST_FIXTURE(Test, testTdf167660)
{
    // Create a document, add there a character in a range U+8000-U+FFFF, export to RTF
    createSwDoc();
    CPPUNIT_ASSERT(getSwDocShell());
    CPPUNIT_ASSERT(getSwDocShell()->GetWrtShell());
    getSwDocShell()->GetWrtShell()->Insert(u"\uFB02"_ustr);

    save(TestFilter::RTF);

    // Test that the character is exported as a negative integer
    OString rtf = read_uInt8s_ToOString(*maTempFile.GetStream(StreamMode::READ), SAL_MAX_INT32);
    CPPUNIT_ASSERT(rtf.indexOf("\\u64258") < 0);
    CPPUNIT_ASSERT(rtf.indexOf("\\u-1278") >= 0);
}

CPPUNIT_TEST_FIXTURE(Test, testTdf167661)
{
    // Given a document with a bulleted list using Wingdings
    createSwDoc("tdf167661.rtf");

    {
        // Check font of the bullet
        auto xNumberingRules = getProperty<uno::Reference<container::XIndexAccess>>(
            getParagraph(1), u"NumberingRules"_ustr);

        comphelper::SequenceAsHashMap level1(
            xNumberingRules->getByIndex(0).get<uno::Sequence<beans::PropertyValue>>());

        CPPUNIT_ASSERT_EQUAL(u"Wingdings"_ustr, level1[u"BulletFontName"_ustr].get<OUString>());
    }

    saveAndReload(TestFilter::RTF);

    {
        // Check that the font of the bullet is not lost
        auto xNumberingRules = getProperty<uno::Reference<container::XIndexAccess>>(
            getParagraph(1), u"NumberingRules"_ustr);

        comphelper::SequenceAsHashMap level1(
            xNumberingRules->getByIndex(0).get<uno::Sequence<beans::PropertyValue>>());

        // Without a fix, this failed with
        // - Expected: Wingdings
        // - Actual  : 0
        CPPUNIT_ASSERT_EQUAL(u"Wingdings"_ustr, level1[u"BulletFontName"_ustr].get<OUString>());
    }
}

CPPUNIT_TEST_FIXTURE(Test, testTdf167679)
{
    // Given a document with a char style with a border with a shadow, and a direct formatting
    // applied over it, which turns off the border and the shadow:
    createSwDoc("tdf167679.fodt");

    {
        auto xRun = getRun(getParagraph(1), 1, u"s"_ustr);
        auto aBorder = getProperty<table::BorderLine2>(xRun, u"CharTopBorder"_ustr);
        CPPUNIT_ASSERT_BORDER_EQUAL(table::BorderLine2(0x000000, 0, 0, 0, 32767, 0), aBorder);

        auto aShadow = getProperty<table::ShadowFormat>(xRun, u"CharShadowFormat"_ustr);
        CPPUNIT_ASSERT_EQUAL(table::ShadowLocation_NONE, aShadow.Location);
    }
    {
        auto xRun = getRun(getParagraph(1), 2, u"om"_ustr);
        auto aBorder = getProperty<table::BorderLine2>(xRun, u"CharTopBorder"_ustr);
        CPPUNIT_ASSERT_BORDER_EQUAL(table::BorderLine2(0xFF0000, 0, 4, 0, 0, 4), aBorder);

        auto aShadow = getProperty<table::ShadowFormat>(xRun, u"CharShadowFormat"_ustr);
        CPPUNIT_ASSERT_EQUAL(table::ShadowLocation_BOTTOM_RIGHT, aShadow.Location);
    }
    {
        auto xRun = getRun(getParagraph(1), 3, u"eth"_ustr);
        auto aBorder = getProperty<table::BorderLine2>(xRun, u"CharTopBorder"_ustr);
        CPPUNIT_ASSERT_BORDER_EQUAL(table::BorderLine2(0x000000, 0, 0, 0, 32767, 0), aBorder);

        auto aShadow = getProperty<table::ShadowFormat>(xRun, u"CharShadowFormat"_ustr);
        CPPUNIT_ASSERT_EQUAL(table::ShadowLocation_NONE, aShadow.Location);
    }
    {
        auto xRun = getRun(getParagraph(1), 4, u"in"_ustr);
        auto aBorder = getProperty<table::BorderLine2>(xRun, u"CharTopBorder"_ustr);
        CPPUNIT_ASSERT_BORDER_EQUAL(table::BorderLine2(0xFF0000, 0, 4, 0, 0, 4), aBorder);

        auto aShadow = getProperty<table::ShadowFormat>(xRun, u"CharShadowFormat"_ustr);
        CPPUNIT_ASSERT_EQUAL(table::ShadowLocation_BOTTOM_RIGHT, aShadow.Location);
    }
    {
        auto xRun = getRun(getParagraph(1), 5, u"g"_ustr);
        auto aBorder = getProperty<table::BorderLine2>(xRun, u"CharTopBorder"_ustr);
        CPPUNIT_ASSERT_BORDER_EQUAL(table::BorderLine2(0x000000, 0, 0, 0, 32767, 0), aBorder);

        auto aShadow = getProperty<table::ShadowFormat>(xRun, u"CharShadowFormat"_ustr);
        CPPUNIT_ASSERT_EQUAL(table::ShadowLocation_NONE, aShadow.Location);
    }

    // Check that after export to RTF, the area in the middle still has no border
    saveAndReload(TestFilter::RTF);

    {
        auto xRun = getRun(getParagraph(1), 1, u"s"_ustr);
        auto aBorder = getProperty<table::BorderLine2>(xRun, u"CharTopBorder"_ustr);
        CPPUNIT_ASSERT_BORDER_EQUAL(table::BorderLine2(0x000000, 0, 0, 0, 32767, 0), aBorder);

        auto aShadow = getProperty<table::ShadowFormat>(xRun, u"CharShadowFormat"_ustr);
        CPPUNIT_ASSERT_EQUAL(table::ShadowLocation_NONE, aShadow.Location);
    }
    {
        // Without a fix, this failed, because the second run was "omethin": the middle
        // direct formatting that cancelled the border didn't round-trip.
        auto xRun = getRun(getParagraph(1), 2, u"om"_ustr);
        auto aBorder = getProperty<table::BorderLine2>(xRun, u"CharTopBorder"_ustr);
        CPPUNIT_ASSERT_BORDER_EQUAL(table::BorderLine2(0xFF0000, 0, 4, 0, 0, 4), aBorder);

        auto aShadow = getProperty<table::ShadowFormat>(xRun, u"CharShadowFormat"_ustr);
        CPPUNIT_ASSERT_EQUAL(table::ShadowLocation_BOTTOM_RIGHT, aShadow.Location);
    }
    {
        auto xRun = getRun(getParagraph(1), 3, u"eth"_ustr);
        auto aBorder = getProperty<table::BorderLine2>(xRun, u"CharTopBorder"_ustr);
        CPPUNIT_ASSERT_BORDER_EQUAL(table::BorderLine2(0x000000, 0, 0, 0, 32767, 0), aBorder);

        auto aShadow = getProperty<table::ShadowFormat>(xRun, u"CharShadowFormat"_ustr);
        CPPUNIT_ASSERT_EQUAL(table::ShadowLocation_NONE, aShadow.Location);
    }
    {
        auto xRun = getRun(getParagraph(1), 4, u"in"_ustr);
        auto aBorder = getProperty<table::BorderLine2>(xRun, u"CharTopBorder"_ustr);
        CPPUNIT_ASSERT_BORDER_EQUAL(table::BorderLine2(0xFF0000, 0, 4, 0, 0, 4), aBorder);

        auto aShadow = getProperty<table::ShadowFormat>(xRun, u"CharShadowFormat"_ustr);
        CPPUNIT_ASSERT_EQUAL(table::ShadowLocation_BOTTOM_RIGHT, aShadow.Location);
    }
    {
        auto xRun = getRun(getParagraph(1), 5, u"g"_ustr);
        auto aBorder = getProperty<table::BorderLine2>(xRun, u"CharTopBorder"_ustr);
        CPPUNIT_ASSERT_BORDER_EQUAL(table::BorderLine2(0x000000, 0, 0, 0, 32767, 0), aBorder);

        auto aShadow = getProperty<table::ShadowFormat>(xRun, u"CharShadowFormat"_ustr);
        CPPUNIT_ASSERT_EQUAL(table::ShadowLocation_NONE, aShadow.Location);
    }
}

CPPUNIT_TEST_FIXTURE(Test, testTdf167569_2)
{
    // Given an RTF with some complex formatting, with text runs having attributes for RTL and CJK:
    createSwDoc("tdf167569-2.rtf");

    // 1. Get the height of lines in the list starting with "FFF":

    OUString lineHeight;
    {
        xmlDocUniquePtr pLayout = parseLayoutDump();
        assertXPathContent(pLayout, "//anchored/fly/txt[9]", u"FFF");
        lineHeight = getXPath(pLayout, "//anchored/fly/txt[9]/infos/bounds", "height");
        assertXPath(pLayout, "//anchored/fly/txt[10]/infos/bounds", "height", lineHeight);
        assertXPath(pLayout, "//anchored/fly/txt[11]/infos/bounds", "height", lineHeight);
        assertXPath(pLayout, "//anchored/fly/txt[12]/infos/bounds", "height", lineHeight);
        assertXPath(pLayout, "//anchored/fly/txt[13]/infos/bounds", "height", lineHeight);
    }

    saveAndReload(TestFilter::RTF);

    // 2. After round-tripping the RTF, the lines must keep the same height.

    {
        xmlDocUniquePtr pLayout = parseLayoutDump();
        assertXPathContent(pLayout, "//anchored/fly/txt[9]", u"FFF");
        // Before the fix, this failed at least on Linux:
        // - Expected: 305
        // - Actual  : 364
        assertXPath(pLayout, "//anchored/fly/txt[9]/infos/bounds", "height", lineHeight);
        assertXPath(pLayout, "//anchored/fly/txt[10]/infos/bounds", "height", lineHeight);
        assertXPath(pLayout, "//anchored/fly/txt[11]/infos/bounds", "height", lineHeight);
        assertXPath(pLayout, "//anchored/fly/txt[12]/infos/bounds", "height", lineHeight);
        assertXPath(pLayout, "//anchored/fly/txt[13]/infos/bounds", "height", lineHeight);
    }
}

CPPUNIT_TEST_FIXTURE(Test, testTdf162342)
{
    // Given an RTF with some page settings, and two page breaks:
    createSwDoc("tdf162342.rtf");

    {
        xmlDocUniquePtr pLayout = parseLayoutDump();
        assertXPath(pLayout, "//page['pass 1']", 3);

        // Without the fix, this failed with
        // - Expected: 6120
        // - Actual  : 12240
        // i.e., the page geometry was ignored.
        assertXPath(pLayout, "//page[1]['pass 1']/infos/bounds", "width", u"6120");
        assertXPath(pLayout, "//page[1]['pass 1']/infos/bounds", "height", u"7937"); // Not 7920?
        assertXPath(pLayout, "//page[1]['pass 1']/infos/prtBounds", "left", u"720");
        assertXPath(pLayout, "//page[1]['pass 1']/infos/prtBounds", "top", u"720");
        assertXPath(pLayout, "//page[1]['pass 1']/infos/prtBounds", "width", u"5040");
        assertXPath(pLayout, "//page[1]['pass 1']/infos/prtBounds", "height", u"6497");

        assertXPath(pLayout, "//page[2]['pass 1']/infos/bounds", "width", u"6120");
        assertXPath(pLayout, "//page[2]['pass 1']/infos/bounds", "height", u"7937");
        assertXPath(pLayout, "//page[2]['pass 1']/infos/prtBounds", "left", u"720");
        assertXPath(pLayout, "//page[2]['pass 1']/infos/prtBounds", "top", u"720");
        assertXPath(pLayout, "//page[2]['pass 1']/infos/prtBounds", "width", u"5040");
        assertXPath(pLayout, "//page[2]['pass 1']/infos/prtBounds", "height", u"6497");

        assertXPath(pLayout, "//page[3]['pass 1']/infos/bounds", "width", u"6120");
        assertXPath(pLayout, "//page[3]['pass 1']/infos/bounds", "height", u"7937");
        assertXPath(pLayout, "//page[3]['pass 1']/infos/prtBounds", "left", u"720");
        assertXPath(pLayout, "//page[3]['pass 1']/infos/prtBounds", "top", u"720");
        assertXPath(pLayout, "//page[3]['pass 1']/infos/prtBounds", "width", u"5040");
        assertXPath(pLayout, "//page[3]['pass 1']/infos/prtBounds", "height", u"6497");
    }

    saveAndReload(TestFilter::RTF);

    {
        xmlDocUniquePtr pLayout = parseLayoutDump();
        assertXPath(pLayout, "//page['pass 2']", 3);

        assertXPath(pLayout, "//page[1]['pass 2']/infos/bounds", "width", u"6120");
        assertXPath(pLayout, "//page[1]['pass 2']/infos/bounds", "height", u"7937");
        assertXPath(pLayout, "//page[1]['pass 2']/infos/prtBounds", "left", u"720");
        assertXPath(pLayout, "//page[1]['pass 2']/infos/prtBounds", "top", u"720");
        assertXPath(pLayout, "//page[1]['pass 2']/infos/prtBounds", "width", u"5040");
        assertXPath(pLayout, "//page[1]['pass 2']/infos/prtBounds", "height", u"6497");

        assertXPath(pLayout, "//page[2]['pass 2']/infos/bounds", "width", u"6120");
        assertXPath(pLayout, "//page[2]['pass 2']/infos/bounds", "height", u"7937");
        assertXPath(pLayout, "//page[2]['pass 2']/infos/prtBounds", "left", u"720");
        assertXPath(pLayout, "//page[2]['pass 2']/infos/prtBounds", "top", u"720");
        assertXPath(pLayout, "//page[2]['pass 2']/infos/prtBounds", "width", u"5040");
        assertXPath(pLayout, "//page[2]['pass 2']/infos/prtBounds", "height", u"6497");

        assertXPath(pLayout, "//page[3]['pass 2']/infos/bounds", "width", u"6120");
        assertXPath(pLayout, "//page[3]['pass 2']/infos/bounds", "height", u"7937");
        assertXPath(pLayout, "//page[3]['pass 2']/infos/prtBounds", "left", u"720");
        assertXPath(pLayout, "//page[3]['pass 2']/infos/prtBounds", "top", u"720");
        assertXPath(pLayout, "//page[3]['pass 2']/infos/prtBounds", "width", u"5040");
        assertXPath(pLayout, "//page[3]['pass 2']/infos/prtBounds", "height", u"6497");
    }
}

CPPUNIT_TEST_FIXTURE(Test, testTdf168181)
{
    // Given an RTF with a hyperlink pointing to "c:\temp\doc1.doc",
    // RTF- and field-encoded as "c:\\\\temp\\\\doc1.doc":
    createSwDoc("hyperlink-with-backslashes.rtf");

    // Test that the imported target string has single backslashes between hierarchical parts.
    // Without the fix, the backslashes were doubled.
    CPPUNIT_ASSERT_EQUAL(u"c:\\temp\\doc1.doc"_ustr,
                         getProperty<OUString>(getRun(getParagraph(1), 1), u"HyperLinkURL"_ustr));

    // to test round-trip, deliberately duplicate one backslash:
    getRun(getParagraph(1), 1)
        .queryThrow<beans::XPropertySet>()
        ->setPropertyValue(u"HyperLinkURL"_ustr, uno::Any(u"c:\\\\temp\\doc1.doc"_ustr));

    saveAndReload(TestFilter::RTF);

    // Test that the imported target string has correct expected number of backslashes.
    // Without the fix, this returned with single backslashes, because there was no proper
    // field-escaping on export: it was "c:\\temp\\doc1.doc" in RTF, with pairs of backslashes
    CPPUNIT_ASSERT_EQUAL(u"c:\\\\temp\\doc1.doc"_ustr,
                         getProperty<OUString>(getRun(getParagraph(1), 1), u"HyperLinkURL"_ustr));
}

CPPUNIT_TEST_FIXTURE(Test, testTdf168533)
{
    // Given an RTF with frame definitions, followed by braces with \pard inside, and then \par
    // inside and outside the braces:
    createSwDoc("tdf168533-pard-in-frame.rtf");
    CPPUNIT_ASSERT_EQUAL(2, getShapes());

    // 1. {\pard Outside frame 1\par}
    // \par sees the \pard, which reset frame properties, and so the paragraph is outside any frame
    CPPUNIT_ASSERT_EQUAL(u"Frame 1"_ustr, getShape(1).queryThrow<text::XText>()->getString());
    CPPUNIT_ASSERT_EQUAL(u"Outside frame 1"_ustr, getParagraph(1)->getString());

    // 2. {\pard Still frame 2}\par
    // \pard has reset the frame properties; but it goes out of scope with the closing brace, and
    // \par sees the parent-in-stack state's frame properties, so the text is kept in frame
    // Without the fix, it failed with
    // - Expected: Frame 2
    // Still frame 2
    // - Actual  : Frame 2
    CPPUNIT_ASSERT_EQUAL(u"Frame 2" SAL_NEWLINE_STRING "Still frame 2"_ustr,
                         getShape(2).queryThrow<text::XText>()->getString());
}

CPPUNIT_TEST_FIXTURE(Test, testTdf134614_TOC_indent)
{
    // Given an RTF document with a TOC field containing indented entries:
    createSwDoc("tdf134614_toc_indent.rtf");
    save(TestFilter::RTF);

    SvStream* pStream = maTempFile.GetStream(StreamMode::READ);
    CPPUNIT_ASSERT(pStream);
    OString aRtfContent(read_uInt8s_ToOString(*pStream, pStream->TellEnd()));

    // Check that a position is inside a given RTF group scope. Returns true if nPos is reached
    // before the scope closes.
    auto isInsideScope = [&aRtfContent](sal_Int32 nScopeStart, sal_Int32 nPos)
    {
        int nDepth = 1; // the opening { is before nScopeStart
        for (sal_Int32 i = nScopeStart; i < aRtfContent.getLength(); ++i)
        {
            if (i == nPos)
                return true;

            if (char ch = aRtfContent[i]; ch == '{')
                ++nDepth;
            else if (ch == '}' && --nDepth == 0)
                return false;
        }
        return false;
    };

    // Find the TOC field result and the last TOC entry
    sal_Int32 nFldrslt = aRtfContent.indexOf("\\fldrslt");
    CPPUNIT_ASSERT_GREATER(sal_Int32(0), nFldrslt);
    sal_Int32 nLastEntry = aRtfContent.indexOf("Sub Heading", nFldrslt);
    CPPUNIT_ASSERT_GREATER(sal_Int32(0), nLastEntry);
    sal_Int32 nParAfterLastEntry = aRtfContent.indexOf("\\par", nLastEntry);
    CPPUNIT_ASSERT_GREATER(sal_Int32(0), nParAfterLastEntry);

    // \par for the last TOC entry must be inside the {\fldrslt ...} scope. Without the fix, the
    // field-close braces were appended during the last paragraph's run, before \par, placing \par
    // outside the field result. Word then ignored paragraph properties (like \li indent) for that
    // last entry.
    CPPUNIT_ASSERT(isInsideScope(nFldrslt, nParAfterLastEntry));

    // The TOC entries may contain inner HYPERLINK fields. Their field-close must NOT be deferred -
    // only the outermost TOC field close should be. Verify that the inner HYPERLINK field around
    // "Sub Heading" is fully closed before \par.
    sal_Int32 nInnerFldrslt = aRtfContent.lastIndexOf("\\fldrslt", nLastEntry);
    CPPUNIT_ASSERT_GREATER(nFldrslt, nInnerFldrslt); // must be a different, inner \fldrslt
    CPPUNIT_ASSERT_MESSAGE("inner HYPERLINK field must close before \\par",
                           !isInsideScope(nInnerFldrslt, nParAfterLastEntry));
}

CPPUNIT_TEST_FIXTURE(Test, testShapeTableInNestedCellRTFExport)
{
    // Given a text box in a nested table cell, the text box holding a table and a paragraph:
    createSwDoc("shape-table-in-nested-cell.rtf");

    // When saving to RTF and loading it back:
    saveAndReload(TestFilter::RTF);

    // Then the outer table, the nested table and the text box's table are all still there:
    uno::Reference<text::XTextTablesSupplier> xSupplier(mxComponent, uno::UNO_QUERY_THROW);
    uno::Reference<container::XIndexAccess> xTables(xSupplier->getTextTables(),
                                                    uno::UNO_QUERY_THROW);
    // Without the accompanying fix in place, this test would have failed with:
    // - Expected: 3
    // - Actual  : 1
    // i.e. the text box's table took over the row of the nested table around it.
    CPPUNIT_ASSERT_EQUAL(sal_Int32(3), xTables->getCount());
    uno::Reference<text::XText> xShapeText(getShape(1), uno::UNO_QUERY_THROW);
    uno::Reference<text::XTextTable> xShapeTable(getParagraphOrTable(1, xShapeText),
                                                 uno::UNO_QUERY_THROW);
    uno::Reference<text::XTextRange> xCell(xShapeTable->getCellByName(u"A1"_ustr),
                                           uno::UNO_QUERY_THROW);
    CPPUNIT_ASSERT_EQUAL(u"inner"_ustr, xCell->getString());
    CPPUNIT_ASSERT_EQUAL(u"after"_ustr, getParagraphOfText(2, xShapeText)->getString());
}

CPPUNIT_TEST_FIXTURE(Test, testFloattableInCellRTFExport)
{
    // Given a table cell holding a floating table and a paragraph:
    createSwDoc("floattable-in-cell.docx");

    // When saving to RTF and loading it back:
    saveAndReload(TestFilter::RTF);

    // Then the cell still holds a frame with the inner table in it, and its own paragraph:
    uno::Reference<text::XTextTablesSupplier> xSupplier(mxComponent, uno::UNO_QUERY_THROW);
    uno::Reference<container::XIndexAccess> xTables(xSupplier->getTextTables(),
                                                    uno::UNO_QUERY_THROW);
    // Without the accompanying fix in place, this test would have failed with:
    // - Expected: 2
    // - Actual  : 1
    // i.e. the floating table was written at the cell's table depth and merged into the outer
    // table.
    CPPUNIT_ASSERT_EQUAL(sal_Int32(2), xTables->getCount());
    CPPUNIT_ASSERT_EQUAL(static_cast<size_t>(1), getSwDoc()->GetSpzFrameFormats()->size());
    uno::Reference<text::XTextTable> xOuterTable(getParagraphOrTable(1), uno::UNO_QUERY_THROW);
    uno::Reference<text::XText> xOuterCell(xOuterTable->getCellByName(u"A1"_ustr),
                                           uno::UNO_QUERY_THROW);
    CPPUNIT_ASSERT(xOuterCell->getString().endsWith("cell"));
    uno::Reference<text::XText> xFrameText(getShape(1), uno::UNO_QUERY_THROW);
    uno::Reference<text::XTextTable> xInnerTable(getParagraphOrTable(1, xFrameText),
                                                 uno::UNO_QUERY_THROW);
    uno::Reference<text::XTextRange> xInnerCell(xInnerTable->getCellByName(u"A1"_ustr),
                                                uno::UNO_QUERY_THROW);
    CPPUNIT_ASSERT_EQUAL(u"inner"_ustr, xInnerCell->getString());
}

CPPUNIT_TEST_FIXTURE(Test, testFloattableInCellFootnoteRTFExport)
{
    // Given a table cell holding a floating table with a footnote in it:
    createSwDoc("floattable-in-cell-footnote.rtf");

    // When saving to RTF and loading it back:
    saveAndReload(TestFilter::RTF);

    // Then the floating table is still in the cell, and its footnote is kept:
    uno::Reference<text::XTextTablesSupplier> xTablesSupplier(mxComponent, uno::UNO_QUERY_THROW);
    uno::Reference<container::XIndexAccess> xTables(xTablesSupplier->getTextTables(),
                                                    uno::UNO_QUERY_THROW);
    CPPUNIT_ASSERT_EQUAL(sal_Int32(2), xTables->getCount());
    CPPUNIT_ASSERT_EQUAL(static_cast<size_t>(1), getSwDoc()->GetSpzFrameFormats()->size());
    auto xFootnotesSupplier = mxComponent.queryThrow<text::XFootnotesSupplier>();
    // Without the accompanying fix in place, this test would have failed with:
    // - Expected: 1
    // - Actual  : 0
    CPPUNIT_ASSERT_EQUAL(sal_Int32(1), xFootnotesSupplier->getFootnotes()->getCount());
}

CPPUNIT_TEST_FIXTURE(Test, testTdf173698ShapeParagraphsInExplicitRow)
{
    auto verify = [this]()
    {
        CPPUNIT_ASSERT_EQUAL(1, getShapes());
        uno::Reference<text::XTextRange> xShapeRange(getShape(1), uno::UNO_QUERY_THROW);
        uno::Reference<text::XText> xShapeText = xShapeRange->getText();
        CPPUNIT_ASSERT_EQUAL(u"Shape paragraph one"_ustr,
                             getParagraphOfText(1, xShapeText)->getString());
        CPPUNIT_ASSERT_EQUAL(u"Shape paragraph two"_ustr,
                             getParagraphOfText(2, xShapeText)->getString());
    };
    createSwDoc("tdf173698-shape-in-explicit-row.rtf");
    verify();
    saveAndReload(TestFilter::RTF);
    verify();
}

CPPUNIT_TEST_FIXTURE(Test, testTdf173698ShapeCellDefaultsAreStoryLocal)
{
    auto verify = [this]()
    {
        auto xOuterTable = getTableByFirstCellText(u"Outer A");
        auto xChildTable = getTableByFirstCellText(u"Child A");
        auto xChildTableWithOwnDefaults = getTableByFirstCellText(u"Child C");

        auto getLeftCellMargin
            = [this](const uno::Reference<text::XTextTable>& xTable, const OUString& rCellName)
        {
            uno::Reference<table::XCell> xCell = xTable->getCellByName(rCellName);
            return getProperty<sal_Int32>(xCell, u"LeftBorderDistance"_ustr);
        };
        // \\trpaddl200 is a 200-twip row default (353 hundredths of a millimeter).
        // The first child story has no padding; the second has 100 twips (176).
        // After both shape stories end, the parent keeps its original default.
        CPPUNIT_ASSERT_EQUAL(sal_Int32(0), getLeftCellMargin(xChildTable, u"A1"_ustr));
        CPPUNIT_ASSERT_EQUAL(sal_Int32(0), getLeftCellMargin(xChildTable, u"B1"_ustr));
        CPPUNIT_ASSERT_EQUAL(sal_Int32(176),
                             getLeftCellMargin(xChildTableWithOwnDefaults, u"A1"_ustr));
        CPPUNIT_ASSERT_EQUAL(sal_Int32(176),
                             getLeftCellMargin(xChildTableWithOwnDefaults, u"B1"_ustr));
        CPPUNIT_ASSERT_EQUAL(sal_Int32(353), getLeftCellMargin(xOuterTable, u"A1"_ustr));
        CPPUNIT_ASSERT_EQUAL(sal_Int32(353), getLeftCellMargin(xOuterTable, u"B1"_ustr));
    };
    createSwDoc("tdf173698-shape-cell-defaults.rtf");
    verify();
    saveAndReload(TestFilter::RTF);
    verify();
}

CPPUNIT_TEST_FIXTURE(Test, testTdf173698ShapeTablesPreserveOuterRow)
{
    auto verify = [this]()
    {
        auto xOuterTable = getTableByFirstCellText(u"A1");
        auto xTwoCellShapeTable = getTableByFirstCellText(u"A");
        auto xOneCellShapeTable = getTableByFirstCellText(u"X");

        auto getCellString
            = [](const uno::Reference<text::XTextTable>& xTable, const OUString& rName)
        {
            uno::Reference<text::XTextRange> xCell(xTable->getCellByName(rName),
                                                   uno::UNO_QUERY_THROW);
            return xCell->getString();
        };
        CPPUNIT_ASSERT_EQUAL(sal_Int32(2), xOuterTable->getRows()->getCount());
        CPPUNIT_ASSERT_EQUAL(sal_Int32(3), xOuterTable->getColumns()->getCount());
        CPPUNIT_ASSERT_EQUAL(sal_Int32(6), xOuterTable->getCellNames().getLength());
        CPPUNIT_ASSERT_EQUAL(u"A1"_ustr, getCellString(xOuterTable, u"A1"_ustr));
        CPPUNIT_ASSERT_EQUAL(u"B1"_ustr, getCellString(xOuterTable, u"B1"_ustr));
        CPPUNIT_ASSERT_EQUAL(u"C1"_ustr, getCellString(xOuterTable, u"C1"_ustr));
        CPPUNIT_ASSERT_EQUAL(u"PrefixMiddleSuffix"_ustr, getCellString(xOuterTable, u"A2"_ustr));
        CPPUNIT_ASSERT_EQUAL(u"B2"_ustr, getCellString(xOuterTable, u"B2"_ustr));
        CPPUNIT_ASSERT_EQUAL(u"C2"_ustr, getCellString(xOuterTable, u"C2"_ustr));

        CPPUNIT_ASSERT_EQUAL(sal_Int32(1), xTwoCellShapeTable->getRows()->getCount());
        CPPUNIT_ASSERT_EQUAL(sal_Int32(2), xTwoCellShapeTable->getColumns()->getCount());
        CPPUNIT_ASSERT_EQUAL(u"A"_ustr, getCellString(xTwoCellShapeTable, u"A1"_ustr));
        CPPUNIT_ASSERT_EQUAL(u"B"_ustr, getCellString(xTwoCellShapeTable, u"B1"_ustr));
        CPPUNIT_ASSERT_EQUAL(sal_Int32(1), xOneCellShapeTable->getRows()->getCount());
        CPPUNIT_ASSERT_EQUAL(sal_Int32(1), xOneCellShapeTable->getColumns()->getCount());
        CPPUNIT_ASSERT_EQUAL(u"X"_ustr, getCellString(xOneCellShapeTable, u"A1"_ustr));

        CPPUNIT_ASSERT_EQUAL(2, getShapes());
        int nTwoCellTablesInShapes = 0;
        int nOneCellTablesInShapes = 0;
        for (sal_Int32 i = 1; i <= 2; ++i)
        {
            uno::Reference<text::XTextContent> xShape(getShape(i), uno::UNO_QUERY_THROW);
            CPPUNIT_ASSERT_EQUAL(u"A2"_ustr, getProperty<OUString>(xShape->getAnchor()->getText(),
                                                                   u"CellName"_ustr));
            uno::Reference<text::XTextRange> xShapeRange(xShape, uno::UNO_QUERY_THROW);
            auto xShapeText = xShapeRange->getText();
            int nTablesInShape = 0;
            const int nElements = getParagraphs(xShapeText);
            for (int nElement = 1; nElement <= nElements; ++nElement)
            {
                uno::Reference<text::XTextTable> xTable(getParagraphOrTable(nElement, xShapeText),
                                                        uno::UNO_QUERY);
                if (xTable.is())
                    ++nTablesInShape;
                if (xTable == xTwoCellShapeTable)
                    ++nTwoCellTablesInShapes;
                if (xTable == xOneCellShapeTable)
                    ++nOneCellTablesInShapes;
            }
            CPPUNIT_ASSERT_EQUAL(1, nTablesInShape);
        }
        CPPUNIT_ASSERT_EQUAL(1, nTwoCellTablesInShapes);
        CPPUNIT_ASSERT_EQUAL(1, nOneCellTablesInShapes);
    };
    createSwDoc("tdf173698-shape-table-explicit-row.rtf");
    verify();
    saveAndReload(TestFilter::RTF);
    verify();
}

CPPUNIT_TEST_FIXTURE(Test, testTdf173698ShapeInNestedParentTable)
{
    auto verify = [this]()
    {
        auto xOuterTable = getTableByFirstCellText(u"Header A");
        auto xChildTable = getTableByFirstCellText(u"Child A");
        CPPUNIT_ASSERT_EQUAL(sal_Int32(2), xOuterTable->getRows()->getCount());
        CPPUNIT_ASSERT_EQUAL(sal_Int32(2), xOuterTable->getColumns()->getCount());
        CPPUNIT_ASSERT_EQUAL(u"Outer B2 sentinel"_ustr,
                             uno::Reference<text::XTextRange>(
                                 xOuterTable->getCellByName(u"B2"_ustr), uno::UNO_QUERY_THROW)
                                 ->getString());
        CPPUNIT_ASSERT_EQUAL(sal_Int32(2), xChildTable->getRows()->getCount());
        CPPUNIT_ASSERT_EQUAL(sal_Int32(2), xChildTable->getColumns()->getCount());
        CPPUNIT_ASSERT_EQUAL(u"Child A2"_ustr,
                             uno::Reference<text::XTextRange>(
                                 xChildTable->getCellByName(u"A2"_ustr), uno::UNO_QUERY_THROW)
                                 ->getString());
        CPPUNIT_ASSERT_EQUAL(u"Child B2"_ustr,
                             uno::Reference<text::XTextRange>(
                                 xChildTable->getCellByName(u"B2"_ustr), uno::UNO_QUERY_THROW)
                                 ->getString());

        uno::Reference<text::XTextRange> xA2(xOuterTable->getCellByName(u"A2"_ustr),
                                             uno::UNO_QUERY_THROW);
        uno::Reference<text::XText> xA2Text = xA2->getText();
        CPPUNIT_ASSERT_EQUAL(u"Nested parent prefix"_ustr,
                             getParagraphOfText(1, xA2Text)->getString());
        uno::Reference<text::XTextTable> xNestedTable(getParagraphOrTable(2, xA2Text),
                                                      uno::UNO_QUERY_THROW);
        CPPUNIT_ASSERT_EQUAL(sal_Int32(1), xNestedTable->getRows()->getCount());
        CPPUNIT_ASSERT_EQUAL(sal_Int32(1), xNestedTable->getColumns()->getCount());
        CPPUNIT_ASSERT_EQUAL(u"Nested cell prefixNested cell suffix"_ustr,
                             uno::Reference<text::XTextRange>(
                                 xNestedTable->getCellByName(u"A1"_ustr), uno::UNO_QUERY_THROW)
                                 ->getString());
        CPPUNIT_ASSERT_EQUAL(u"Nested parent suffix"_ustr,
                             getParagraphOfText(3, xA2Text)->getString());
        CPPUNIT_ASSERT_EQUAL(1, getShapes());
        uno::Reference<text::XTextRange> xShapeRange(getShape(1), uno::UNO_QUERY_THROW);
        auto xShapeText = xShapeRange->getText();
        bool bChildInShape = false;
        const int nElements = getParagraphs(xShapeText);
        for (int nElement = 1; nElement <= nElements; ++nElement)
        {
            uno::Reference<text::XTextTable> xTable(getParagraphOrTable(nElement, xShapeText),
                                                    uno::UNO_QUERY);
            if (xTable == xChildTable)
                bChildInShape = true;
        }
        CPPUNIT_ASSERT(bChildInShape);
    };
    createSwDoc("tdf173698-shape-in-explicit-nested-parent-table.rtf");
    verify();
    saveAndReload(TestFilter::RTF);
    verify();
}

} // end of anonymous namespace
CPPUNIT_PLUGIN_IMPLEMENT();

/* vim:set shiftwidth=4 softtabstop=4 expandtab: */
