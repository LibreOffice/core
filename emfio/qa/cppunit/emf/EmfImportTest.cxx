/* -*- Mode: C++; tab-width: 4; indent-tabs-mode: nil; c-basic-offset: 4 -*- */
/*
 * This file is part of the LibreOffice project.
 *
 * This Source Code Form is subject to the terms of the Mozilla Public
 * License, v. 2.0. If a copy of the MPL was not distributed with this
 * file, You can obtain one at http://mozilla.org/MPL/2.0/.
 */

#include <sal/config.h>
#include <config_fonts.h>

#include <test/unoapi_test.hxx>

#include <com/sun/star/drawing/XDrawPagesSupplier.hpp>
#include <com/sun/star/beans/XPropertySet.hpp>
#include <com/sun/star/graphic/XGraphic.hpp>

#include <comphelper/seqstream.hxx>

#include <com/sun/star/graphic/EmfTools.hpp>

#include <drawinglayer/primitive2d/Primitive2DContainer.hxx>
#include <drawinglayer/tools/primitive2dxmldump.hxx>
#include <tools/color.hxx>
#include <vcl/filter/PDFiumLibrary.hxx>
#include <vcl/gdimtf.hxx>
#include <vcl/vectorgraphicdata.hxx>
#include <vcl/wmf.hxx>

#include <memory>
#include <string_view>

using namespace css;
using namespace css::uno;
using namespace css::io;
using namespace css::graphic;
using drawinglayer::primitive2d::Primitive2DSequence;
using drawinglayer::primitive2d::Primitive2DContainer;

class Test : public UnoApiTest
{
public:
    Test()
        : UnoApiTest(u"/emfio/qa/cppunit/emf/data/"_ustr)
    {
    }

    const OString aXPathPrefix = "/primitive2D/metafile/transform/"_ostr;

    Primitive2DSequence parseEmf(std::u16string_view aSource);
};

Primitive2DSequence Test::parseEmf(std::u16string_view aSource)
{
    const Reference<XEmfParser> xEmfParser = EmfTools::create(m_xContext);

    OUString aUrl = m_directories.getURLFromSrc(aSource);
    OUString aPath = m_directories.getPathFromSrc(aSource);

    SvFileStream aFileStream(aUrl, StreamMode::READ);
    std::size_t nSize = aFileStream.remainingSize();
    CPPUNIT_ASSERT_MESSAGE("Unable to open file", nSize);
    std::unique_ptr<sal_Int8[]> pBuffer(new sal_Int8[nSize + 1]);
    aFileStream.ReadBytes(pBuffer.get(), nSize);
    pBuffer[nSize] = 0;

    Sequence<sal_Int8> aData(pBuffer.get(), nSize + 1);
    Reference<XInputStream> aInputStream(new comphelper::SequenceInputStream(aData));
    css::uno::Sequence<css::beans::PropertyValue> aEmptyValues;

    return xEmfParser->getDecomposition(aInputStream, aPath, aEmptyValues);
}

CPPUNIT_TEST_FIXTURE(Test, testPolyPolygon)
{
    Primitive2DSequence aSequence = parseEmf(u"/emfio/qa/cppunit/emf/data/fdo79679-2.emf");
    CPPUNIT_ASSERT_EQUAL(1, static_cast<int>(aSequence.getLength()));
    drawinglayer::Primitive2dXmlDump dumper;
    xmlDocUniquePtr pDocument = dumper.dumpAndParse(Primitive2DContainer(aSequence));

    CPPUNIT_ASSERT(pDocument);

    // Chart axis
    assertXPath(pDocument, aXPathPrefix + "mask/polypolygon", "path", u"m0 0h19746v14817h-19746z");
    const OString aClipped = aXPathPrefix + "mask/group[1]/mask/";
    assertXPath(pDocument, aClipped + "polypolygoncolor", 2);
    assertXPath(pDocument, aClipped + "polypolygoncolor[1]", "color", u"#ffffff");
    assertXPath(pDocument, aClipped + "polypolygoncolor[1]/polypolygon", "path",
                u"m0 0h19781v14852h-19781z");
    assertXPath(pDocument, aClipped + "polypolygoncolor[2]/polypolygon", "path",
                u"m2574 13194v-12065h15303v12065z");

    assertXPath(pDocument, aXPathPrefix + "mask//polygonstroke", 116);
    assertXPathContent(pDocument, aClipped + "polygonstroke[1]/polygon",
                       u"2574,13194 2574,1129 17877,1129 17877,13194");
    assertXPath(pDocument, aClipped + "polygonstroke[1]/line", "color", u"#ffffff");
    assertXPath(pDocument, aClipped + "polygonstroke[1]/line", "width", u"35");
    assertXPathContent(pDocument, aClipped + "polygonstroke[2]/polygon", u"2574,13194 2574,1129");
    assertXPath(pDocument, aClipped + "polygonstroke[2]/line", "color", u"#000000");
    assertXPath(pDocument, aClipped + "polygonstroke[2]/line", "width", u"35");
    assertXPathContent(pDocument, aClipped + "polygonstroke[10]/polygon", u"8674,13194 8674,1129");
    assertXPath(pDocument, aClipped + "polygonstroke[10]/line", "color", u"#000000");
    assertXPath(pDocument, aClipped + "polygonstroke[10]/line", "width", u"35");

    assertXPath(pDocument, aXPathPrefix + "mask//textsimpleportion", 28);
    assertXPath(pDocument, aClipped + "textsimpleportion[6]", "width", u"459");
    assertXPath(pDocument, aClipped + "textsimpleportion[6]", "x", u"9908");
    assertXPath(pDocument, aClipped + "textsimpleportion[6]", "text", u"0.5");
    assertXPath(pDocument, aClipped + "textsimpleportion[6]", "fontcolor", u"#000000");
    assertXPath(pDocument, aXPathPrefix + "mask//pointarray", 98);
    assertXPath(pDocument, aClipped + "pointarray[1]", "color", u"#000000");
    assertXPath(pDocument, aClipped + "pointarray[1]/point", "x", u"2574");
    assertXPath(pDocument, aClipped + "pointarray[1]/point", "y", u"1129");
}

CPPUNIT_TEST_FIXTURE(Test, testDrawImagePointsTypeBitmap)
{
    // tdf#142941 EMF+ file with ObjectTypeImage, FillRects, DrawImagePoints
    // The test is checking the position of displaying bitmap with too large SrcRect

    Primitive2DSequence aSequence
        = parseEmf(u"/emfio/qa/cppunit/emf/data/TestDrawImagePointsTypeBitmap.emf");
    CPPUNIT_ASSERT_EQUAL(1, static_cast<int>(aSequence.getLength()));
    drawinglayer::Primitive2dXmlDump dumper;
    xmlDocUniquePtr pDocument = dumper.dumpAndParse(Primitive2DContainer(aSequence));
    CPPUNIT_ASSERT(pDocument);

    assertXPath(pDocument, aXPathPrefix + "polypolygoncolor", "color", u"#0080ff");
    assertXPathDoubleValue(pDocument, aXPathPrefix + "bitmap", "xy11", 5346.738, 0.001);
    assertXPathDoubleValue(pDocument, aXPathPrefix + "bitmap", "xy12", 0.0, 0.001);
    assertXPathDoubleValue(pDocument, aXPathPrefix + "bitmap", "xy13", 5558.490, 0.001);
    assertXPathDoubleValue(pDocument, aXPathPrefix + "bitmap", "xy21", 0.0, 0.001);
    assertXPathDoubleValue(pDocument, aXPathPrefix + "bitmap", "xy22", 4716.827, 0.001);
    assertXPathDoubleValue(pDocument, aXPathPrefix + "bitmap", "xy23", 5564.796, 0.001);
    assertXPath(
        pDocument, aXPathPrefix + "bitmap/data[2]", "row",
        u"020202,ffffff,ffffff,ffffff,fefefe,ffffff,ffffff,fefefe,ffffff,ffffff,f8f8f8,ffffff,"
        "fdfdfd,ffffff,ffffff,fdfdfd,ffffff,ffffff,ffffff,fbfbfb,010101,ffffff,fefefe,ffffff,"
        "ffffff,fbfbfb,ffffff,fdfdfd,fcfcfc,fdfdfd,ffffff,ffffff,ffffff,ffffff,ffffff,ffffff,"
        "ffffff,ffffff,ffffff,ffffff,020202,fdfdfd,ffffff,ffffff,fefefe,ffffff,ffffff,ffffff,"
        "ffffff,fbfbfb,fefefe,ffffff,fcfcfc,ffffff,fdfdfd,ffffff,ffffff,ffffff,ffffff,fbfbfb,"
        "010101,ffffff,fefefe,ffffff,ffffff,ffffff,fcfcfc,ffffff,fafafa,ffffff,ffffff,fefefe,"
        "ffffff,fdfdfd,fefefe,fefefe,ffffff,ffffff,fdfdfd,fffbfb,1e0000,8f4347,b13a3e,b82d32,"
        "bb3438,b73237,b63338,b33035,b63338,b83338,b9313b,b9313b,b83239,b83338,b63338,b53438,"
        "b63539,b53335,ba3236,a2393e,1c0000");
}

CPPUNIT_TEST_FIXTURE(Test, testDrawImagePointsWithMetafile)
{
    // tdf166084 tdf138087 tdf59814 EMF+ file with ObjectTypeImage, DrawImagePoints
    // The test is checking the position and scale of embedded metafile drawn by DrawImagePoints

    Primitive2DSequence aSequence
        = parseEmf(u"/emfio/qa/cppunit/emf/data/TestEmfPlusDrawImagePointsWithMetafile.emf");
    CPPUNIT_ASSERT_EQUAL(1, static_cast<int>(aSequence.getLength()));
    drawinglayer::Primitive2dXmlDump dumper;
    xmlDocUniquePtr pDocument = dumper.dumpAndParse(Primitive2DContainer(aSequence));
    CPPUNIT_ASSERT(pDocument);

    assertXPath(pDocument, aXPathPrefix + "mask/polypolygon", 1);
    assertXPath(pDocument, aXPathPrefix + "mask/polypolygon", "minx", u"0");
    assertXPath(pDocument, aXPathPrefix + "mask/polypolygon", "miny", u"0");
    assertXPath(pDocument, aXPathPrefix + "mask/polypolygon", "maxx", u"6921");
    assertXPath(pDocument, aXPathPrefix + "mask/polypolygon", "maxy", u"20306");
    assertXPathDoubleValue(pDocument, aXPathPrefix + "mask/mask/metafile/transform", "xy11", 1.361,
                           0.001);
    assertXPath(pDocument, aXPathPrefix + "mask/mask/metafile/transform", "xy12", u"0");
    assertXPathDoubleValue(pDocument, aXPathPrefix + "mask/mask/metafile/transform", "xy13",
                           -3284.325, 0.001);
    assertXPath(pDocument, aXPathPrefix + "mask/mask/metafile/transform", "xy21", u"0");
    assertXPathDoubleValue(pDocument, aXPathPrefix + "mask/mask/metafile/transform", "xy22", 1.341,
                           0.001);
    assertXPathDoubleValue(pDocument, aXPathPrefix + "mask/mask/metafile/transform", "xy23",
                           -176.139, 0.001);

    assertXPath(pDocument, aXPathPrefix + "mask/mask/metafile/transform/mask/polypolygon", "height",
                u"15747");
    assertXPath(pDocument, aXPathPrefix + "mask/mask/metafile/transform/mask/polypolygon", "width",
                u"10088");

    assertXPath(
        pDocument,
        aXPathPrefix + "mask/mask/metafile/transform/mask/mask/metafile/transform/mask/group", 22);

    assertXPathDoubleValue(
        pDocument, aXPathPrefix + "mask/mask/metafile/transform/mask/mask/metafile/transform",
        "xy11", 0.793, 0.001);
    assertXPath(pDocument,
                aXPathPrefix + "mask/mask/metafile/transform/mask/mask/metafile/transform", "xy12",
                u"0");
    assertXPathDoubleValue(
        pDocument, aXPathPrefix + "mask/mask/metafile/transform/mask/mask/metafile/transform",
        "xy13", 3.448, 0.001);
    assertXPath(pDocument,
                aXPathPrefix + "mask/mask/metafile/transform/mask/mask/metafile/transform", "xy21",
                u"0");
    assertXPathDoubleValue(
        pDocument, aXPathPrefix + "mask/mask/metafile/transform/mask/mask/metafile/transform",
        "xy22", 0.793, 0.001);
    assertXPathDoubleValue(
        pDocument, aXPathPrefix + "mask/mask/metafile/transform/mask/mask/metafile/transform",
        "xy23", 0.235, 0.001);
}

CPPUNIT_TEST_FIXTURE(Test, testFillRectsWithTextureBrush)
{
    // tdf#129342 tdf#170985 EMF+ file with ObjectTypeBrush, ObjectTypepen, FillRects
    // The test is checking the position of displaying bitmap with too large SrcRect

    Primitive2DSequence aSequence
        = parseEmf(u"/emfio/qa/cppunit/emf/data/TestEmfPlusFillRectsWithTextureBrush.emf");
    CPPUNIT_ASSERT_EQUAL(1, static_cast<int>(aSequence.getLength()));
    drawinglayer::Primitive2dXmlDump dumper;
    xmlDocUniquePtr pDocument = dumper.dumpAndParse(Primitive2DContainer(aSequence));
    CPPUNIT_ASSERT(pDocument);

    assertXPath(pDocument, aXPathPrefix + "transform/polypolygongraphic", "transparency", u"0");
    assertXPath(pDocument, aXPathPrefix + "transform/polypolygongraphic/mask/polypolygon", 1);

    assertXPath(pDocument,
                aXPathPrefix + "transform/polypolygongraphic/mask/fillgraphic/group/transform", 17);
    assertXPath(pDocument,
                aXPathPrefix
                    + "transform/polypolygongraphic/mask/fillgraphic/group/transform/bitmap/data",
                697);

    assertXPath(
        pDocument,
        aXPathPrefix
            + "transform/polypolygongraphic/mask/fillgraphic/group/transform[1]/bitmap/data",
        41);
    assertXPath(
        pDocument,
        aXPathPrefix
            + "transform/polypolygongraphic/mask/fillgraphic/group/transform[1]/bitmap/data[30]",
        "row",
        u"fefefe,fefefe,fefefe,fefefe,fefefe,fefefe,fefefe,fefefe,fefefe,fefefe,fefefe,fefefe,"
        u"fefefe,fefefe,fefefe,fefefe,ffedfe,edf6f5,e6fffd,edfff8,e8f3e3,ffffef,fffbed,ffe8e1,"
        u"f5f6e6,fff7f3,fff0f6,ffeff4,f6ffff,e9ffff,f2ffff,f4ebfe,fefefe,fcfcfc,fefefe,ffffff,"
        u"ffffff,fdfdfd,fbfbfb,fdfdfd,fff6fd,fff9fc,fdfcfa,f6fdf6,f7fffb,f7fffa,f9fffa,f2f9f1,"
        u"fefefe,fefefe,fefefe,fefefe,fefefe,fefefe,fefefe,fefefe,fefefe,fefefe,fefefe,fefefe,"
        u"fefefe,fefefe,fefefe,fefefe,fefefe,fefefe,fefefe,fefefe,fefefe,fefefe,fefefe,fefefe");

    assertXPathDoubleValue(pDocument, aXPathPrefix + "polypolygonstroke/line", "width", 26.439,
                           0.001);
    assertXPath(pDocument, aXPathPrefix + "polypolygonstroke/polypolygon", "minx", u"397");
    assertXPath(pDocument, aXPathPrefix + "polypolygonstroke/polypolygon", "miny", u"397");
}

CPPUNIT_TEST_FIXTURE(Test, testEmfPlusFillRectsOverlap)
{
    // Three south-east-shifted overlapping squares in a single
    // EmfPlusFillRects record must each fill independently. Combining
    // them into one polypolygon would cancel pairwise overlaps under
    // drawinglayer's even-odd fill rule, producing hollow stripes
    // where two of the three squares meet.
    Primitive2DSequence aSequence
        = parseEmf(u"/emfio/qa/cppunit/emf/data/TestEmfPlusFillRectsOverlap.emf");
    CPPUNIT_ASSERT_EQUAL(1, static_cast<int>(aSequence.getLength()));
    drawinglayer::Primitive2dXmlDump dumper;
    xmlDocUniquePtr pDocument = dumper.dumpAndParse(Primitive2DContainer(aSequence));
    CPPUNIT_ASSERT(pDocument);

    // Three independent gray fills, one per rect (not one
    // polypolygoncolor wrapping all three, which is the buggy form).
    assertXPath(pDocument, "//polypolygoncolor", 3);
    assertXPath(pDocument, "(//polypolygoncolor)[1]", "color", u"#808080");
    assertXPath(pDocument, "(//polypolygoncolor)[2]", "color", u"#808080");
    assertXPath(pDocument, "(//polypolygoncolor)[3]", "color", u"#808080");
}

CPPUNIT_TEST_FIXTURE(Test, testDrawString)
{
#if HAVE_MORE_FONTS
    // EMF+ file with only one DrawString Record
    // Since the text is undecorated the optimal choice is a simpletextportion primitive

    Primitive2DSequence aSequence = parseEmf(u"/emfio/qa/cppunit/emf/data/TestDrawString.emf");
    CPPUNIT_ASSERT_EQUAL(1, static_cast<int>(aSequence.getLength()));
    drawinglayer::Primitive2dXmlDump dumper;
    xmlDocUniquePtr pDocument = dumper.dumpAndParse(Primitive2DContainer(aSequence));
    CPPUNIT_ASSERT(pDocument);

    // check correct import of the DrawString: height, position, text, color and font
    assertXPath(pDocument, aXPathPrefix + "transform/textsimpleportion", "height", u"120");
    assertXPathDoubleValue(pDocument, aXPathPrefix + "transform/textsimpleportion", "x", 817.219,
                           0.001);
    assertXPathDoubleValue(pDocument, aXPathPrefix + "transform/textsimpleportion", "y", 1137.569,
                           0.001);
    assertXPath(pDocument, aXPathPrefix + "transform/textsimpleportion", "text", u"TEST");
    assertXPath(pDocument, aXPathPrefix + "transform/textsimpleportion", "fontcolor", u"#000000");
    assertXPath(pDocument, aXPathPrefix + "transform/textsimpleportion", "familyname", u"CALIBRI");
#endif
}

CPPUNIT_TEST_FIXTURE(Test, testDrawStringAlign)
{
#if HAVE_MORE_FONTS
    // EMF+ DrawString with alignment (StringAlignmentNear, StringAlignmentFar, StringAlignmentCenter)
    // It seems Arial font is replaced with Liberation Sans. These numbers are valid for Liberation Sans.
    Primitive2DSequence aSequence = parseEmf(u"/emfio/qa/cppunit/emf/data/TestDrawStringAlign.emf");
    CPPUNIT_ASSERT_EQUAL(1, static_cast<int>(aSequence.getLength()));
    drawinglayer::Primitive2dXmlDump dumper;
    xmlDocUniquePtr pDocument = dumper.dumpAndParse(Primitive2DContainer(aSequence));
    CPPUNIT_ASSERT(pDocument);

    assertXPath(pDocument, aXPathPrefix + "mask/transform", 9);
    assertXPath(pDocument, aXPathPrefix + "mask/transform[1]/textsimpleportion", "width", u"12");
    assertXPath(pDocument, aXPathPrefix + "mask/transform[1]/textsimpleportion", "height", u"12");
    assertXPath(pDocument, aXPathPrefix + "mask/transform[1]/textsimpleportion", "x", u"12");
    assertXPath(pDocument, aXPathPrefix + "mask/transform[1]/textsimpleportion", "y", u"22");
    assertXPath(pDocument, aXPathPrefix + "mask/transform[1]/textsimpleportion", "text", u"HLVT");
    assertXPath(pDocument, aXPathPrefix + "mask/transform[1]/textsimpleportion", "fontcolor",
                u"#000000");
    assertXPath(pDocument, aXPathPrefix + "mask/transform[1]/textsimpleportion", "familyname",
                u"ARIAL");

    assertXPath(pDocument, aXPathPrefix + "mask/transform[2]/textsimpleportion", "width", u"12");
    assertXPath(pDocument, aXPathPrefix + "mask/transform[2]/textsimpleportion", "height", u"12");
    // The file uses tracking == 1.03, so the centered text width includes the
    // 3% character-spacing stretch and the centered position shifts left.
    assertXPathDoubleValue(pDocument, aXPathPrefix + "mask/transform[2]/textsimpleportion", "x",
                           143.177, 0.001);
    assertXPath(pDocument, aXPathPrefix + "mask/transform[2]/textsimpleportion", "y", u"22");
    assertXPath(pDocument, aXPathPrefix + "mask/transform[2]/textsimpleportion", "text", u"HCVT");

    // TODO Make the position of the text the same across the platforms (Arial vs Liberation Sans).
    sal_Int32 nX
        = getXPath(pDocument, aXPathPrefix + "mask/transform[3]/textsimpleportion", "x").toInt32();
    CPPUNIT_ASSERT(nX >= 274);
    CPPUNIT_ASSERT(nX <= 275);
    assertXPath(pDocument, aXPathPrefix + "mask/transform[3]/textsimpleportion", "y", u"22");
    assertXPath(pDocument, aXPathPrefix + "mask/transform[3]/textsimpleportion", "text", u"HRVT");

    assertXPath(pDocument, aXPathPrefix + "mask/transform[4]/textsimpleportion", "x", u"12");
    assertXPath(pDocument, aXPathPrefix + "mask/transform[4]/textsimpleportion", "y", u"66");
    assertXPath(pDocument, aXPathPrefix + "mask/transform[4]/textsimpleportion", "text", u"HLVC");

    assertXPathDoubleValue(pDocument, aXPathPrefix + "mask/transform[5]/textsimpleportion", "x",
                           142.489, 0.001);
    assertXPath(pDocument, aXPathPrefix + "mask/transform[5]/textsimpleportion", "y", u"66");
    assertXPath(pDocument, aXPathPrefix + "mask/transform[5]/textsimpleportion", "text", u"HCVC");

    nX = getXPath(pDocument, aXPathPrefix + "mask/transform[6]/textsimpleportion", "x").toInt32();
    CPPUNIT_ASSERT(nX >= 272);
    CPPUNIT_ASSERT(nX <= 274);
    assertXPath(pDocument, aXPathPrefix + "mask/transform[6]/textsimpleportion", "y", u"66");
    assertXPath(pDocument, aXPathPrefix + "mask/transform[6]/textsimpleportion", "text", u"HRVC");

    assertXPath(pDocument, aXPathPrefix + "mask/transform[7]/textsimpleportion", "x", u"12");
    assertXPath(pDocument, aXPathPrefix + "mask/transform[7]/textsimpleportion", "y", u"110");
    assertXPath(pDocument, aXPathPrefix + "mask/transform[7]/textsimpleportion", "text", u"HLVB");

    assertXPathDoubleValue(pDocument, aXPathPrefix + "mask/transform[8]/textsimpleportion", "x",
                           142.830, 0.001);
    assertXPath(pDocument, aXPathPrefix + "mask/transform[8]/textsimpleportion", "y", u"110");
    assertXPath(pDocument, aXPathPrefix + "mask/transform[8]/textsimpleportion", "text", u"HCVB");

    nX = getXPath(pDocument, aXPathPrefix + "mask/transform[9]/textsimpleportion", "x").toInt32();
    CPPUNIT_ASSERT(nX >= 273);
    CPPUNIT_ASSERT(nX <= 274);
    assertXPath(pDocument, aXPathPrefix + "mask/transform[9]/textsimpleportion", "y", u"110");
    assertXPath(pDocument, aXPathPrefix + "mask/transform[9]/textsimpleportion", "text", u"HRVB");
#endif
}

CPPUNIT_TEST_FIXTURE(Test, testDrawStringTransparent)
{
#if HAVE_MORE_FONTS
    // EMF+ file with one DrawString Record with transparency

    Primitive2DSequence aSequence
        = parseEmf(u"/emfio/qa/cppunit/emf/data/TestDrawStringTransparent.emf");
    CPPUNIT_ASSERT_EQUAL(1, static_cast<int>(aSequence.getLength()));
    drawinglayer::Primitive2dXmlDump dumper;
    xmlDocUniquePtr pDocument = dumper.dumpAndParse(Primitive2DContainer(aSequence));
    CPPUNIT_ASSERT(pDocument);

    assertXPath(pDocument, aXPathPrefix + "mask/transform/unifiedtransparence", "transparence",
                u"50");
    assertXPath(pDocument, aXPathPrefix + "mask/transform/unifiedtransparence/textsimpleportion",
                "height", u"24");
    assertXPath(pDocument, aXPathPrefix + "mask/transform/unifiedtransparence/textsimpleportion",
                "x", u"66");
    assertXPath(pDocument, aXPathPrefix + "mask/transform/unifiedtransparence/textsimpleportion",
                "y", u"74");
    assertXPath(pDocument, aXPathPrefix + "mask/transform/unifiedtransparence/textsimpleportion",
                "text", u"Transparent Text");
    assertXPath(pDocument, aXPathPrefix + "mask/transform/unifiedtransparence/textsimpleportion",
                "fontcolor", u"#0000ff");
    assertXPath(pDocument, aXPathPrefix + "mask/transform/unifiedtransparence/textsimpleportion",
                "familyname", u"ARIAL");
#endif
}

CPPUNIT_TEST_FIXTURE(Test, testDrawStringWithBrush)
{
    // tdf#142975 EMF+ with records: DrawString, Brush and Font
    Primitive2DSequence aSequence
        = parseEmf(u"/emfio/qa/cppunit/emf/data/TestDrawStringWithBrush.emf");
    CPPUNIT_ASSERT_EQUAL(1, static_cast<int>(aSequence.getLength()));
    drawinglayer::Primitive2dXmlDump dumper;
    xmlDocUniquePtr pDocument = dumper.dumpAndParse(Primitive2DContainer(aSequence));
    CPPUNIT_ASSERT(pDocument);
    assertXPath(pDocument, aXPathPrefix + "transform/textdecoratedportion", "xy11", u"20");
    assertXPath(pDocument, aXPathPrefix + "transform/textdecoratedportion", "xy13", u"16");
    assertXPath(pDocument, aXPathPrefix + "transform/textdecoratedportion", "xy22", u"20");
    assertXPath(pDocument, aXPathPrefix + "transform/textdecoratedportion", "xy33", u"1");
    assertXPath(pDocument, aXPathPrefix + "transform/textdecoratedportion", "text",
                u"0123456789ABCDEF");
    assertXPath(pDocument, aXPathPrefix + "transform/textdecoratedportion", "fontcolor",
                u"#a50021");
    assertXPath(pDocument, aXPathPrefix + "transform/textdecoratedportion", "familyname",
                u"TIMES NEW ROMAN");
}

CPPUNIT_TEST_FIXTURE(Test, testDrawStringTracking)
{
#if HAVE_MORE_FONTS
    // tdf#143056 EMF+ DrawString with StringFormat tracking != 1.0
    // (here tracking == 1.5 applied to "HLVT" rendered at em size 24 in
    // Courier New).  The fix populates the text primitive's DX-array with
    // tracking-stretched cumulative advances so the characters spread out.
    Primitive2DSequence aSequence
        = parseEmf(u"/emfio/qa/cppunit/emf/data/TestDrawStringTracking.emf");
    CPPUNIT_ASSERT_EQUAL(1, static_cast<int>(aSequence.getLength()));
    drawinglayer::Primitive2dXmlDump dumper;
    xmlDocUniquePtr pDocument = dumper.dumpAndParse(Primitive2DContainer(aSequence));
    CPPUNIT_ASSERT(pDocument);

    // Three text portions ("HLVT", "HCVT", "HRVT"), each must carry a
    // populated DX-array with strictly-increasing positions.
    for (int i = 1; i <= 3; ++i)
    {
        const OString aTextPath
            = aXPathPrefix + "mask/transform[" + OString::number(i) + "]/textsimpleportion";
        // dx0..dx3 must exist (4-char string, tracking != 1.0 -> non-empty DX-array)
        assertXPath(pDocument, aTextPath + "[@dx0 and @dx1 and @dx2 and @dx3]");
        // For Courier New at em 24, natural advance is ~14.4; tracking 1.5
        // stretches each cumulative position by the same factor.  Allow a
        // generous tolerance to absorb font-substitution variance.
        assertXPathDoubleValue(pDocument, aTextPath, "dx0", 21.6, 1.5);
        assertXPathDoubleValue(pDocument, aTextPath, "dx3", 86.4, 6.0);
    }
#endif
}

CPPUNIT_TEST_FIXTURE(Test, testEmfPlusDrawBeziers)
{
    // tdf#107019 tdf#154789 EMF+ records: DrawBeziers
    // Check if DrawBeziers is displayed correctly and text is rotated
    Primitive2DSequence aSequence
        = parseEmf(u"emfio/qa/cppunit/emf/data/TestEmfPlusDrawBeziers.emf");
    CPPUNIT_ASSERT_EQUAL(1, static_cast<int>(aSequence.getLength()));
    drawinglayer::Primitive2dXmlDump dumper;
    xmlDocUniquePtr pDocument = dumper.dumpAndParse(Primitive2DContainer(aSequence));
    CPPUNIT_ASSERT(pDocument);

    assertXPath(pDocument, aXPathPrefix + "polypolygoncolor", 4);
    assertXPath(pDocument, aXPathPrefix + "polypolygoncolor[1]", "color", u"#000000");

    assertXPath(pDocument, aXPathPrefix + "polygonstrokearrow", 9);
    assertXPath(pDocument, aXPathPrefix + "polygonstrokearrow[9]/line", "color", u"#00ff00");

    assertXPath(pDocument, aXPathPrefix + "transform", 5);
    assertXPath(pDocument, aXPathPrefix + "transform[1]/textsimpleportion", "fontcolor",
                u"#000000");
    assertXPath(pDocument, aXPathPrefix + "transform[1]/textsimpleportion", "text",
                u"% Efficiency");
    assertXPathDoubleValue(pDocument, aXPathPrefix + "transform[1]", "xy11", 0.0, 0.001);
    assertXPathDoubleValue(pDocument, aXPathPrefix + "transform[1]", "xy12", 4.235, 0.001);
    assertXPathDoubleValue(pDocument, aXPathPrefix + "transform[1]", "xy13", 800.471, 0.001);
    assertXPathDoubleValue(pDocument, aXPathPrefix + "transform[1]", "xy21", -4.227, 0.001);
    assertXPathDoubleValue(pDocument, aXPathPrefix + "transform[1]", "xy22", 0.0, 0.001);
    assertXPathDoubleValue(pDocument, aXPathPrefix + "transform[1]", "xy23", 3195.818, 0.001);
}

CPPUNIT_TEST_FIXTURE(Test, testDrawLine)
{
    // EMF+ with records: DrawLine
    // The line is colored and has a specified width, therefore a polypolygonstroke primitive is the optimal choice
    Primitive2DSequence aSequence = parseEmf(u"emfio/qa/cppunit/emf/data/TestDrawLine.emf");
    CPPUNIT_ASSERT_EQUAL(1, static_cast<int>(aSequence.getLength()));
    drawinglayer::Primitive2dXmlDump dumper;
    xmlDocUniquePtr pDocument = dumper.dumpAndParse(Primitive2DContainer(aSequence));
    CPPUNIT_ASSERT(pDocument);

    // check correct import of the DrawLine: color and width of the line
    assertXPath(pDocument, aXPathPrefix + "mask/unifiedtransparence", "transparence", u"14");
    assertXPath(pDocument, aXPathPrefix + "mask/unifiedtransparence/polypolygonstroke/line",
                "color", u"#c01002");
    assertXPathDoubleValue(pDocument,
                           aXPathPrefix + "mask/unifiedtransparence/polypolygonstroke/line",
                           "width", 115.273, 0.001);
    assertXPath(pDocument, aXPathPrefix + "mask/unifiedtransparence/polypolygonstroke/line",
                "linecap", u"BUTT");
    assertXPath(pDocument, aXPathPrefix + "mask/unifiedtransparence/polypolygonstroke/polypolygon",
                "path", u"m77.940249951477 403.573552502852 888.231320530266-345.821343684403");
}

CPPUNIT_TEST_FIXTURE(Test, testDrawLineWithCaps)
{
    // EMF+ with records: DrawLine
    // Test lines with different caps styles and arrows
    Primitive2DSequence aSequence
        = parseEmf(u"emfio/qa/cppunit/emf/data/TestEmfPlusDrawLineWithCaps.emf");
    CPPUNIT_ASSERT_EQUAL(1, static_cast<int>(aSequence.getLength()));
    drawinglayer::Primitive2dXmlDump dumper;
    xmlDocUniquePtr pDocument = dumper.dumpAndParse(Primitive2DContainer(aSequence));
    CPPUNIT_ASSERT(pDocument);
    assertXPath(pDocument, aXPathPrefix + "polygonstrokearrow", 3);

    assertXPathDoubleValue(pDocument, aXPathPrefix + "polygonstrokearrow[1]/line", "width", 211.597,
                           0.001);
    assertXPath(pDocument, aXPathPrefix + "polygonstrokearrow[1]/stroke", 0);
    assertXPath(pDocument, aXPathPrefix + "polygonstrokearrow[1]/linestartattribute/polypolygon",
                "path", u"m0-1 1 2h-2z");
    assertXPath(pDocument, aXPathPrefix + "polygonstrokearrow[1]/lineendattribute", 0);

    assertXPathDoubleValue(pDocument, aXPathPrefix + "polygonstrokearrow[2]/line", "width", 211.597,
                           0.001);
    assertXPath(pDocument, aXPathPrefix + "polygonstrokearrow[2]/stroke", 0);
    assertXPath(pDocument, aXPathPrefix + "polygonstrokearrow[2]/linestartattribute/polypolygon",
                "path", u"m0-1 1 2h-2z");
    assertXPath(pDocument, aXPathPrefix + "polygonstrokearrow[2]/lineendattribute", 0);

    assertXPathDoubleValue(pDocument, aXPathPrefix + "polygonstrokearrow[3]/line", "width", 423.194,
                           0.001);
    assertXPath(pDocument, aXPathPrefix + "polygonstrokearrow[3]/stroke", 0);
    assertXPath(pDocument, aXPathPrefix + "polygonstrokearrow[3]/linestartattribute", 0);
    assertXPath(pDocument, aXPathPrefix + "polygonstrokearrow[3]/lineendattribute/polypolygon",
                "path", u"m-1-1h2v2h-2z");

    assertXPath(pDocument, aXPathPrefix + "unifiedtransparence", 3);
    assertXPath(pDocument, aXPathPrefix + "unifiedtransparence[1]", "transparence", u"39");
    assertXPath(pDocument,
                aXPathPrefix
                    + "unifiedtransparence[1]/polygonstrokearrow/linestartattribute/polypolygon",
                "path",
                u"m-1 1h2v-1l-0.0764-0.3827-0.2165-0.3244-0.3244-0.2165-0.3827-0.0764-0.3827 "
                "0.0764-0.3244 0.2165-0.2165 0.3244-0.0764 0.3827z");
    assertXPath(pDocument,
                aXPathPrefix
                    + "unifiedtransparence[1]/polygonstrokearrow/lineendattribute/polypolygon",
                "path", u"m-1 1h2v-1l-1-1-1 1z");
    assertXPath(pDocument,
                aXPathPrefix + "unifiedtransparence[2]/polygonstrokearrow/linestartattribute", 0);
    assertXPath(pDocument,
                aXPathPrefix
                    + "unifiedtransparence[2]/polygonstrokearrow/lineendattribute/polypolygon",
                "path", u"m-1-1h2v2h-2z");
    assertXPath(pDocument,
                aXPathPrefix
                    + "unifiedtransparence[3]/polygonstrokearrow/lineendattribute/polypolygon",
                "path", u"m0-1 1 1-0.5 0.5v0.5h-1v-0.5l-0.5-0.5z");
}

CPPUNIT_TEST_FIXTURE(Test, testDrawLineWithDash)
{
    // EMF+ with records: DrawLine, ScaleWorldTransform, RotateWorldTransform
    // Test lines with different dash styles, different line arrows and different World Rotation
    Primitive2DSequence aSequence
        = parseEmf(u"emfio/qa/cppunit/emf/data/TestEmfPlusDrawLineWithDash.emf");
    CPPUNIT_ASSERT_EQUAL(1, static_cast<int>(aSequence.getLength()));
    drawinglayer::Primitive2dXmlDump dumper;
    xmlDocUniquePtr pDocument = dumper.dumpAndParse(Primitive2DContainer(aSequence));
    CPPUNIT_ASSERT(pDocument);

    // check correct import of the DrawLine: color and width of the line
    assertXPath(pDocument, aXPathPrefix + "mask/polypolygonstroke", 10);
    assertXPath(pDocument, aXPathPrefix + "mask/polypolygonstroke[1]/line", "color", u"#000000");
    assertXPathDoubleValue(pDocument, aXPathPrefix + "mask/polypolygonstroke[1]/line", "width",
                           185.147, 0.001);
    assertXPath(pDocument, aXPathPrefix + "mask/polypolygonstroke[1]/stroke", 0);

    assertXPathDoubleValue(pDocument, aXPathPrefix + "mask/polypolygonstroke[2]/line", "width",
                           185.149, 0.001);
    assertXPath(pDocument, aXPathPrefix + "mask/polypolygonstroke[2]/stroke", "dotDashArray",
                u"185 185 ");
    assertXPathDoubleValue(pDocument, aXPathPrefix + "mask/polypolygonstroke[3]/line", "width",
                           185.156, 0.001);
    assertXPath(pDocument, aXPathPrefix + "mask/polypolygonstroke[3]/stroke", "dotDashArray",
                u"556 185 ");
    assertXPathDoubleValue(pDocument, aXPathPrefix + "mask/polypolygonstroke[4]/line", "width",
                           185.167, 0.001);
    assertXPath(pDocument, aXPathPrefix + "mask/polypolygonstroke[4]/stroke", "dotDashArray",
                u"556 185 185 185 ");
    assertXPathDoubleValue(pDocument, aXPathPrefix + "mask/polypolygonstroke[5]/line", "width",
                           370.360, 0.001);
    assertXPath(pDocument, aXPathPrefix + "mask/polypolygonstroke[5]/stroke", "dotDashArray",
                u"556 185 185 185 185 185 ");

    assertXPath(pDocument, aXPathPrefix + "mask/polygonstrokearrow", 2);
    //TODO polypolygonstroke[6-9]/stroke add support for PenDataDashedLineOffset
    assertXPathDoubleValue(pDocument, aXPathPrefix + "mask/polygonstrokearrow[1]/line", "width",
                           370.453, 0.001);
    assertXPath(pDocument, aXPathPrefix + "mask/polygonstrokearrow[1]/stroke", "dotDashArray",
                u"1851 741 5554 1481 ");
    // Arrows on both ends
    assertXPath(pDocument,
                aXPathPrefix + "mask/polygonstrokearrow[1]/linestartattribute/polypolygon", "path",
                u"m0-1 1 2h-2z");
    assertXPath(pDocument, aXPathPrefix + "mask/polygonstrokearrow[1]/lineendattribute/polypolygon",
                "path", u"m0-1 1 2h-2z");

    assertXPathDoubleValue(pDocument, aXPathPrefix + "mask/polygonstrokearrow[2]/line", "width",
                           370.443, 0.001);
    assertXPath(pDocument, aXPathPrefix + "mask/polygonstrokearrow[2]/stroke", "dotDashArray",
                u"1852 741 5555 1481 ");
    assertXPath(pDocument,
                aXPathPrefix + "mask/polygonstrokearrow[2]/linestartattribute/polypolygon", "path",
                u"m-1 1h2v-1l-0.0764-0.3827-0.2165-0.3244-0.3244-0.2165-0.3827-0.0764-0.3827 "
                "0.0764-0.3244 0.2165-0.2165 0.3244-0.0764 0.3827z");
    assertXPath(pDocument, aXPathPrefix + "mask/polygonstrokearrow[2]/lineendattribute/polypolygon",
                "path",
                u"m-1 1h2v-1l-0.0764-0.3827-0.2165-0.3244-0.3244-0.2165-0.3827-0.0764-0.3827 "
                "0.0764-0.3244 0.2165-0.2165 0.3244-0.0764 0.3827z");
}

CPPUNIT_TEST_FIXTURE(Test, testLinearGradient)
{
    // EMF+ file with LinearGradient brush
    Primitive2DSequence aSequence = parseEmf(u"/emfio/qa/cppunit/emf/data/TestLinearGradient.emf");
    CPPUNIT_ASSERT_EQUAL(1, static_cast<int>(aSequence.getLength()));
    drawinglayer::Primitive2dXmlDump dumper;
    xmlDocUniquePtr pDocument = dumper.dumpAndParse(Primitive2DContainer(aSequence));
    CPPUNIT_ASSERT(pDocument);

    assertXPathDoubleValue(pDocument, "/primitive2D/metafile/transform", "xy11", 1.0, 0.001);
    assertXPathDoubleValue(pDocument, "/primitive2D/metafile/transform", "xy12", 0, 0.001);
    assertXPathDoubleValue(pDocument, "/primitive2D/metafile/transform", "xy13", 0, 0.001);
    assertXPathDoubleValue(pDocument, "/primitive2D/metafile/transform", "xy21", 0, 0.001);
    assertXPathDoubleValue(pDocument, "/primitive2D/metafile/transform", "xy22", 1.0, 0.001);
    assertXPathDoubleValue(pDocument, "/primitive2D/metafile/transform", "xy23", 0, 0.001);
    assertXPath(pDocument, aXPathPrefix + "mask/polypolygon", "height", u"7610");
    assertXPath(pDocument, aXPathPrefix + "mask/polypolygon", "width", u"15232");
    assertXPath(pDocument, aXPathPrefix + "mask/polypolygon", "path", u"m0 0h15232v7610h-15232z");

    assertXPath(pDocument, aXPathPrefix + "mask/svglineargradient[1]", "spreadmethod", u"repeat");
    assertXPath(pDocument, aXPathPrefix + "mask/svglineargradient[1]", "startx", u"0");
    assertXPath(pDocument, aXPathPrefix + "mask/svglineargradient[1]", "starty", u"-1");
    assertXPathDoubleValue(pDocument, aXPathPrefix + "mask/svglineargradient[1]", "endx", 0.333,
                           0.001);
    assertXPathDoubleValue(pDocument, aXPathPrefix + "mask/svglineargradient[1]", "endy", -1.0,
                           0.001);
    assertXPath(pDocument, aXPathPrefix + "mask/svglineargradient[1]", "opacity",
                u"0.392156862745098");
    assertXPath(pDocument, aXPathPrefix + "mask/svglineargradient[1]/polypolygon", "path",
                u"m0 0.216110019646294h7615.75822989747v7610.21611001965h-7615.75822989747z");

    assertXPath(pDocument, aXPathPrefix + "mask/svglineargradient[2]", "spreadmethod", u"repeat");
    assertXPathDoubleValue(pDocument, aXPathPrefix + "mask/svglineargradient[2]", "startx", -1.083,
                           0.001);
    assertXPathDoubleValue(pDocument, aXPathPrefix + "mask/svglineargradient[2]", "starty", -1.0,
                           0.001);
    assertXPathDoubleValue(pDocument, aXPathPrefix + "mask/svglineargradient[2]", "endx", -0.916,
                           0.001);
    assertXPathDoubleValue(pDocument, aXPathPrefix + "mask/svglineargradient[2]", "endy", -1.0,
                           0.001);
    assertXPath(pDocument, aXPathPrefix + "mask/svglineargradient[2]", "opacity", u"1");
    assertXPath(pDocument, aXPathPrefix + "mask/svglineargradient[2]/polypolygon", "path",
                u"m7615.75822989747 "
                u"0.216110019646294h7615.75822989747v7610.21611001965h-7615.75822989747z");
}

CPPUNIT_TEST_FIXTURE(Test, testTextMapMode)
{
    // EMF with records: SETMAPMODE with MM_TEXT MapMode, POLYLINE16, EXTCREATEPEN, EXTTEXTOUTW
    // MM_TEXT is mapped to one device pixel. Positive x is to the right; positive y is down.
    Primitive2DSequence aSequence = parseEmf(u"/emfio/qa/cppunit/emf/data/TextMapMode.emf");
    CPPUNIT_ASSERT_EQUAL(1, static_cast<int>(aSequence.getLength()));
    drawinglayer::Primitive2dXmlDump dumper;
    xmlDocUniquePtr pDocument = dumper.dumpAndParse(Primitive2DContainer(aSequence));
    CPPUNIT_ASSERT(pDocument);

    assertXPath(pDocument, aXPathPrefix + "polypolygoncolor", 1);
    assertXPath(pDocument, aXPathPrefix + "polypolygoncolor", "color", u"#ffffff");
    assertXPath(pDocument, aXPathPrefix + "polypolygoncolor/polypolygon", "path",
                u"m0 0h3542v4647h-3542z");
    assertXPath(pDocument, aXPathPrefix + "group[1]/mask/polypolygoncolor", 1);

    assertXPath(pDocument, aXPathPrefix + "group/mask/textsimpleportion", 20);
    assertXPath(pDocument, aXPathPrefix + "group[2]/mask/textsimpleportion", "text", u"N");
    assertXPath(pDocument, aXPathPrefix + "group[2]/mask/textsimpleportion", "fontcolor",
                u"#4a70e3");
    assertXPath(pDocument, aXPathPrefix + "group[2]/mask/textsimpleportion", "x", u"2099");
    assertXPath(pDocument, aXPathPrefix + "group[2]/mask/textsimpleportion", "y", u"1859");

    assertXPath(pDocument, aXPathPrefix + "polygonstroke", 138);
    assertXPathContent(pDocument, aXPathPrefix + "polygonstroke[1]/polygon",
                       u"2142,1638 2142,1489");
    assertXPath(pDocument, aXPathPrefix + "polygonstroke[1]/line", "color", u"#4a70e3");
    assertXPath(pDocument, aXPathPrefix + "polygonstroke[1]/line", "width", u"11");

    assertXPathContent(pDocument, aXPathPrefix + "polygonstroke[10]/polygon",
                       u"1967,1029 1869,952");
    assertXPath(pDocument, aXPathPrefix + "polygonstroke[10]/line", "color", u"#4a70e3");
    assertXPath(pDocument, aXPathPrefix + "polygonstroke[10]/line", "width", u"11");

    assertXPathContent(pDocument, aXPathPrefix + "polygonstroke[20]/polygon",
                       u"2710,1113 2873,1330");
    assertXPath(pDocument, aXPathPrefix + "polygonstroke[20]/line", "color", u"#666666");
    assertXPath(pDocument, aXPathPrefix + "polygonstroke[20]/line", "width", u"11");
}

CPPUNIT_TEST_FIXTURE(Test, testEnglishMapMode)
{
    // EMF image with records: SETMAPMODE with MM_ENGLISH MapMode, STROKEANDFILLPATH, EXTTEXTOUTW, SETTEXTALIGN, STRETCHDIBITS
    // MM_LOENGLISH is mapped to 0.01 inch. Positive x is to the right; positive y is up.M
    Primitive2DSequence aSequence
        = parseEmf(u"/emfio/qa/cppunit/emf/data/test_mm_hienglish_ref.emf");
    CPPUNIT_ASSERT_EQUAL(1, static_cast<int>(aSequence.getLength()));
    drawinglayer::Primitive2dXmlDump dumper;
    xmlDocUniquePtr pDocument = dumper.dumpAndParse(Primitive2DContainer(aSequence));
    CPPUNIT_ASSERT(pDocument);

    assertXPath(pDocument, aXPathPrefix + "mask/polypolygon", 1);
    assertXPath(pDocument, aXPathPrefix + "mask/polypolygon[1]", "path",
                u"m0 0h29699v20999h-29699z");

    assertXPath(pDocument, aXPathPrefix + "mask/polypolygoncolor", 3);
    assertXPath(pDocument, aXPathPrefix + "mask/polypolygoncolor[1]", "color", u"#ffffad");
    assertXPath(pDocument, aXPathPrefix + "mask/polypolygoncolor[1]/polypolygon", "path",
                u"m-1-1h29700v21001h-29700z");
    assertXPath(pDocument, aXPathPrefix + "mask/polypolygoncolor[2]/polypolygon", "path",
                u"m1058 7937v5293h3175v-1059h-2118v-4234z");
    assertXPath(pDocument, aXPathPrefix + "mask/polypolygoncolor[3]/polypolygon", "path",
                u"m12699 1058h4234v1060h-1587v4231h-1059v-4231h-1588z");

    assertXPath(pDocument, aXPathPrefix + "mask/textsimpleportion", 4);
    assertXPath(pDocument, aXPathPrefix + "mask/textsimpleportion[1]", "text", u"UL");
    assertXPath(pDocument, aXPathPrefix + "mask/textsimpleportion[1]", "fontcolor", u"#000000");
    assertXPath(pDocument, aXPathPrefix + "mask/textsimpleportion[1]", "x", u"106");
    assertXPath(pDocument, aXPathPrefix + "mask/textsimpleportion[1]", "y", u"459");
    assertXPath(pDocument, aXPathPrefix + "mask/textsimpleportion[1]", "width", u"424");
    assertXPath(pDocument, aXPathPrefix + "mask/textsimpleportion[1]", "height", u"424");

    // WINDING fill mode: fill and stroke are separated; strokes come from
    // MetaPolyLineAction instead of MetaPolygonAction, one per shape.
    assertXPath(pDocument, aXPathPrefix + "mask/polygonhairline", 3);
    assertXPathContent(pDocument, aXPathPrefix + "mask/polygonhairline[1]/polygon",
                       u"-1,-1 29699,-1 29699,21000 -1,21000");
    assertXPathContent(pDocument, aXPathPrefix + "mask/polygonhairline[2]/polygon",
                       u"1058,7937 1058,13230 4233,13230 4233,12171 2115,12171 2115,7937");
    assertXPathContent(
        pDocument, aXPathPrefix + "mask/polygonhairline[3]/polygon",
        u"12699,1058 16933,1058 16933,2118 15346,2118 15346,6349 14287,6349 14287,2118 12699,2118");
}

CPPUNIT_TEST_FIXTURE(Test, testRectangleWithModifyWorldTransform)
{
    // EMF image with records: EXTCREATEPEN, SELECTOBJECT, MODIFYWORLDTRANSFORM, RECTANGLE

    Primitive2DSequence aSequence
        = parseEmf(u"/emfio/qa/cppunit/emf/data/TestRectangleWithModifyWorldTransform.emf");
    CPPUNIT_ASSERT_EQUAL(1, static_cast<int>(aSequence.getLength()));
    drawinglayer::Primitive2dXmlDump dumper;
    xmlDocUniquePtr pDocument = dumper.dumpAndParse(Primitive2DContainer(aSequence));
    CPPUNIT_ASSERT(pDocument);

    assertXPath(pDocument, aXPathPrefix + "polypolygoncolor", 1);
    assertXPath(pDocument, aXPathPrefix + "polypolygoncolor[1]", "color", u"#ffffff");
    assertXPath(pDocument, aXPathPrefix + "polypolygoncolor[1]/polypolygon", "path",
                u"m1042 417 918 529 353 610-918-528z");

    assertXPath(pDocument, aXPathPrefix + "polygonstroke", 1);
    assertXPathContent(pDocument, aXPathPrefix + "polygonstroke[1]/polygon",
                       u"1042,417 1960,946 2313,1556 1395,1028");
}

CPPUNIT_TEST_FIXTURE(Test, testChordWithModifyWorldTransform)
{
    // EMF import test with records: CHORD, MODIFYWORLDTRANSFORM, EXTCREATEPEN, SELECTOBJECT
    Primitive2DSequence aSequence
        = parseEmf(u"/emfio/qa/cppunit/emf/data/TestChordWithModifyWorldTransform.emf");
    CPPUNIT_ASSERT_EQUAL(1, static_cast<int>(aSequence.getLength()));
    drawinglayer::Primitive2dXmlDump dumper;
    xmlDocUniquePtr pDocument = dumper.dumpAndParse(Primitive2DContainer(aSequence));
    CPPUNIT_ASSERT(pDocument);

    assertXPath(pDocument, aXPathPrefix + "polypolygoncolor", "color", u"#ffffff");
    assertXPath(pDocument, aXPathPrefix + "polypolygoncolor/polypolygon", "path",
                u"m590 448-21 45-66 24-34 12-33 12-21 45-33 12 12 33-33 12 12 33 12 34 33-12 12 33 "
                "34-12 33-12 45 21 33-12 33-12 46 21 66-25 33-12 66-24 34-12 66-24z");
    assertXPathContent(pDocument, aXPathPrefix + "polygonstroke/polygon",
                       u"590,448 569,493 503,517 469,529 436,541 415,586 382,598 394,631 361,643 "
                       "361,643 373,676 373,676 385,710 418,698 430,731 464,719 497,707 542,728 "
                       "575,716 608,704 654,725 720,700 753,688 819,664 853,652 919,628");
}

CPPUNIT_TEST_FIXTURE(Test, testAngleArc)
{
    // tdf167616 EMF import test of displaying AngleArc which draw a line segment and an arc in a single operation
    // Records: EMR_ANGLEARC, EMR_SETARCDIRECTION
    Primitive2DSequence aSequence = parseEmf(u"/emfio/qa/cppunit/emf/data/TestAngleArc.emf");
    CPPUNIT_ASSERT_EQUAL(1, static_cast<int>(aSequence.getLength()));
    drawinglayer::Primitive2dXmlDump dumper;
    xmlDocUniquePtr pDocument = dumper.dumpAndParse(Primitive2DContainer(aSequence));
    CPPUNIT_ASSERT(pDocument);
    assertXPath(pDocument, aXPathPrefix + "mask/polygonhairline", 20);
    assertXPath(pDocument, aXPathPrefix + "mask/polygonhairline[1]", "color", u"#000000");

    assertXPathContent(pDocument, aXPathPrefix + "mask/polygonhairline[5]/polygon",
                       u"2350,990 4000,640");
    assertXPathContent(pDocument, aXPathPrefix + "mask/polygonhairline[7]/polygon",
                       u"4000,640 1140,2000");
    assertXPathContent(pDocument, aXPathPrefix + "mask/polygonhairline[9]/polygon",
                       u"640,2500 2350,2350");
    assertXPathContent(pDocument, aXPathPrefix + "mask/polygonhairline[11]/polygon",
                       u"2350,1650 4000,2000");
    assertXPathContent(pDocument, aXPathPrefix + "mask/polygonhairline[13]/polygon",
                       u"4000,2000 640,3000");
    assertXPathContent(pDocument, aXPathPrefix + "mask/polygonhairline[15]/polygon",
                       u"1140,3500 2350,3850");
    assertXPathContent(pDocument, aXPathPrefix + "mask/polygonhairline[17]/polygon",
                       u"1650,3850 3500,3000");
    assertXPathContent(pDocument, aXPathPrefix + "mask/polygonhairline[19]/polygon",
                       u"3500,4000 1280,4250");
}

CPPUNIT_TEST_FIXTURE(Test, testArcStartPointEqualEndPoint)
{
    // i73608 EMF import test where StartPoint == EndPoint. It should draw full circle
    // Records: SETMAPMODE, SETWINDOWEXTEX, SETWINDOWORGEX, EXTSELECTCLIPRGN, INTERSECTCLIPRECT, MOVETOEX, ARC
    Primitive2DSequence aSequence
        = parseEmf(u"/emfio/qa/cppunit/emf/data/TestArcStartPointEqualEndPoint.emf");
    CPPUNIT_ASSERT_EQUAL(1, static_cast<int>(aSequence.getLength()));
    drawinglayer::Primitive2dXmlDump dumper;
    xmlDocUniquePtr pDocument = dumper.dumpAndParse(Primitive2DContainer(aSequence));
    CPPUNIT_ASSERT(pDocument);

    assertXPath(pDocument, aXPathPrefix + "mask/group/mask/polygonhairline", "color", u"#000000");
    assertXPathContent(
        pDocument, aXPathPrefix + "mask/group/mask/polygonhairline/polygon",
        u"11886,23133 11970,23223 12051,23316 12131,23410 12208,23506 12282,23604 12354,23704 "
        "12424,23805 12491,23909 12556,24014 12618,24120 12677,24228 12734,24337 12788,24448 "
        "12839,24560 12888,24673 12933,24788 12976,24903 13016,25020 13053,25137 13087,25256 "
        "13119,25375 13147,25495 13172,25615 13195,25736 13214,25858 13230,25980 13244,26103 "
        "13254,26225 13261,26348 13266,26472 13267,26595 13265,26718 13260,26841 13253,26964 "
        "13242,27087 13228,27209 13211,27331 13191,27453 13168,27574 13142,27694 13113,27814 "
        "13082,27933 13047,28051 13009,28169 12969,28285 12926,28400 12879,28514 12830,28628 "
        "12779,28739 12724,28850 12667,28959 12607,29067 12545,29173 12480,29277 12412,29380 "
        "12342,29482 12269,29581 12194,29679 12117,29775 12037,29869 11955,29960 11871,30050 "
        "11784,30138 11696,30224 11605,30307 11512,30388 11418,30467 11321,30543 11223,30617 "
        "11122,30689 11020,30758 10917,30825 10811,30888 10705,30950 10596,31009 10487,31065 "
        "10376,31118 10263,31168 10150,31216 10035,31261 9919,31303 9803,31343 9685,31379 "
        "9566,31412 9447,31443 9327,31471 9206,31495 9085,31517 8963,31535 8841,31551 8719,31564 "
        "8596,31573 8473,31580 8350,31583 8226,31584 8103,31581 7980,31576 7857,31567 7735,31555 "
        "7612,31541 7491,31523 7369,31503 7248,31479 7128,31452 7008,31423 6890,31390 6772,31355 "
        "6655,31316 6538,31275 6423,31231 6310,31184 6197,31135 6085,31082 5975,31027 5866,30969 "
        "5759,30909 5653,30846 5549,30780 5447,30712 5346,30641 5247,30568 5150,30492 5054,30414 "
        "4961,30334 4870,30251 4780,30166 4693,30079 4608,29990 4525,29899 4445,29805 4367,29710 "
        "4291,29613 4217,29514 4146,29414 4078,29311 4012,29207 3949,29101 3888,28994 3830,28885 "
        "3775,28775 3722,28664 3672,28551 3625,28438 3581,28323 3540,28207 3501,28090 3465,27972 "
        "3433,27853 3403,27733 3376,27613 3352,27492 3331,27371 3313,27249 3299,27127 3287,27004 "
        "3278,26881 3272,26758 3269,26635 3270,26512 3273,26388 3279,26265 3289,26143 3301,26020 "
        "3316,25898 3335,25776 3356,25655 3380,25534 3408,25414 3438,25294 3471,25176 3508,25058 "
        "3547,24941 3588,24825 3633,24711 3681,24597 3731,24484 3784,24373 3840,24263 3899,24155 "
        "3960,24048 4023,23943 4090,23839 4159,23737 4230,23636 4304,23538 4380,23441 4459,23346 "
        "4540,23253 4623,23162 4708,23074 4796,22987 4885,22902 4977,22820 5071,22740 5166,22663 "
        "5264,22587 5363,22515 5465,22444 5567,22376 5672,22311 5778,22249 5885,22188 5994,22131 "
        "6105,22076 6216,22024 6329,21975 6443,21929 6559,21885 6675,21845 6792,21807 6910,21772 "
        "7029,21740 7149,21711 7269,21685 7390,21662 7512,21642 7634,21624 7756,21610 7879,21599 "
        "8002,21591 8125,21586 8248,21584 8371,21585 8494,21589 8617,21596 8740,21606 8862,21619 "
        "8985,21636 9106,21655 9227,21677 9348,21702 9468,21730 9587,21761 9705,21795 9823,21832 "
        "9940,21872 10055,21914 10170,21960 10283,22008 10395,22059 10506,22113 10615,22169 "
        "10723,22229 10830,22291 10935,22355 11038,22422 11140,22491 11240,22563 11338,22638 "
        "11434,22715 11529,22794 11621,22875 11711,22959 11800,23045");
}

CPPUNIT_TEST_FIXTURE(Test, testArcInsideWronglyDefinedRectangle)
{
    // tdf#142268 EMF import test with records: ARC
    Primitive2DSequence aSequence
        = parseEmf(u"/emfio/qa/cppunit/emf/data/TestArcInsideWronglyDefinedRectangle.emf");
    CPPUNIT_ASSERT_EQUAL(1, static_cast<int>(aSequence.getLength()));
    drawinglayer::Primitive2dXmlDump dumper;
    xmlDocUniquePtr pDocument = dumper.dumpAndParse(Primitive2DContainer(aSequence));
    CPPUNIT_ASSERT(pDocument);

    assertXPath(pDocument, aXPathPrefix + "polygonhairline", "color", u"#000000");
    assertXPathContent(
        pDocument, aXPathPrefix + "polygonhairline/polygon",
        u"1630,1460 1650,1470 1670,1480 1700,1490 1720,1500 1750,1510 1770,1520 1800,1530 "
        u"1820,1530 "
        "1850,1540 1870,1540 1900,1540 1930,1540 1950,1540 1980,1540 2000,1530 2030,1530 2050,1520 "
        "2080,1510 2100,1500 2130,1490 2150,1480 2170,1470 2200,1450 2220,1440 2240,1420 2260,1400 "
        "2280,1390 2290,1370 2310,1350 2330,1330 2340,1300 2360,1280 2370,1260 2380,1240 2390,1210 "
        "2400,1190 2410,1160 2420,1140 2420,1110 2420,1080 2430,1060 2430,1030 2430,1000 2430,980 "
        "2430,950 2420,930 2420,900 2410,870 2410,850 2400,820 2390,800 2380,770 2360,750 2350,730 "
        "2340,710 2320,680 2300,660 2290,640 2270,630 2250,610 2230,590 2210,580 2190,560 2160,550 "
        "2140,540 2120,520 2090,510 2070,510 2040,500 2020,490 1990,490 1970,480 1940,480 1920,480 "
        "1890,480 1860,480 1840,490 1810,490 1790,500 1760,500 1740,510 1710,520 1690,530 1670,540 "
        "1640,560 1620,570 1600,580 1580,600 1560,620 1540,640 1520,660 1510,680 1490,700 1480,720 "
        "1460,740 1450,760");
}

CPPUNIT_TEST_FIXTURE(Test, testEllipseWithSelectClipPath)
{
    // EMF import test with records: RECTANGLE, BEGINPATH, ENDPATH, ELLIPSE
    Primitive2DSequence aSequence
        = parseEmf(u"/emfio/qa/cppunit/emf/data/TestEllipseWithSelectClipPath.emf");
    CPPUNIT_ASSERT_EQUAL(1, static_cast<int>(aSequence.getLength()));
    drawinglayer::Primitive2dXmlDump dumper;
    xmlDocUniquePtr pDocument = dumper.dumpAndParse(Primitive2DContainer(aSequence));
    CPPUNIT_ASSERT(pDocument);

    assertXPath(pDocument, aXPathPrefix + "group/mask/polypolygon", 1);
    assertXPath(pDocument, aXPathPrefix + "group/mask/polypolygon[1]", "path",
                u"m177 776c0 211 565 423 1306 423 706 0 1307-212 1307-423 "
                u"0-247-601-423-1307-423-741 0-1306 176-1306 423z");

    assertXPath(pDocument, aXPathPrefix + "group/mask/polypolygoncolor", 1);
    assertXPath(pDocument, aXPathPrefix + "group/mask/polypolygoncolor[1]", "color", u"#ff1100");
    assertXPath(pDocument, aXPathPrefix + "group/mask/polypolygoncolor[1]/polypolygon[1]", "path",
                u"m353 353h2472v1057h-2472z");

    assertXPath(pDocument, aXPathPrefix + "group/mask/polygonstroke", 1);
    assertXPathContent(pDocument, aXPathPrefix + "group/mask/polygonstroke[1]/polygon",
                       u"353,353 2825,353 2825,1410 353,1410");
}

CPPUNIT_TEST_FIXTURE(Test, testEllipseXformIntersectClipRect)
{
    // EMF import test with records: EXTCREATEPEN, CREATEBRUSHINDIRECT, MODIFYWORLDTRANSFORM, INTERSECTCLIPRECT, ELLIPSE
    Primitive2DSequence aSequence
        = parseEmf(u"/emfio/qa/cppunit/emf/data/TestEllipseXformIntersectClipRect.emf");
    CPPUNIT_ASSERT_EQUAL(1, static_cast<int>(aSequence.getLength()));
    drawinglayer::Primitive2dXmlDump dumper;
    xmlDocUniquePtr pDocument = dumper.dumpAndParse(Primitive2DContainer(aSequence));
    CPPUNIT_ASSERT(pDocument);

    assertXPath(pDocument, aXPathPrefix + "mask/polypolygon", "path", u"m0 0h3000v2000h-3000z");
    assertXPath(pDocument, aXPathPrefix + "mask/group/mask/polypolygon", "path",
                u"m370 152 1128-409 592 1623-1128 410z");
    assertXPath(pDocument, aXPathPrefix + "mask/group/mask/polypolygoncolor", "color", u"#bbaa00");
    assertXPath(pDocument, aXPathPrefix + "mask/group/mask/polypolygoncolor/polypolygon", "path",
                u"m627 1372c157 431 965 587 1795 286 796-290 1348-940 "
                u"1191-1371-169-464-999-575-1795-286-830 302-1360 907-1191 1371z");
    assertXPathContent(pDocument, aXPathPrefix + "mask/group/mask/polygonstroke/polygon",
                       u"627,1372 2422,1658 3613,287 1818,1");
}

CPPUNIT_TEST_FIXTURE(Test, testSetArcDirection)
{
    // EMF import test with records: SETARCDIRECTION, ARC, PIE
    Primitive2DSequence aSequence = parseEmf(u"/emfio/qa/cppunit/emf/data/TestSetArcDirection.emf");
    CPPUNIT_ASSERT_EQUAL(1, static_cast<int>(aSequence.getLength()));
    drawinglayer::Primitive2dXmlDump dumper;
    xmlDocUniquePtr pDocument = dumper.dumpAndParse(Primitive2DContainer(aSequence));
    CPPUNIT_ASSERT(pDocument);

    assertXPath(pDocument, aXPathPrefix + "polypolygoncolor", "color", u"#ffffff");
    assertXPath(
        pDocument, aXPathPrefix + "polypolygoncolor/polypolygon", "path",
        u"m1640 1570-1000-950 50-50 50-50 50-50 50-40 60-40 50-40 60-30 60-40 60-20 60-30 70-20 "
        "60-20 70-10 60-20h70l70-10h60 70l70 10 60 10 70 10 70 20 60 20 60 20 70 30 60 30 60 30 50 "
        "40 60 40 50 40 50 40 50 50 50 50 50 50 40 60 40 60 40 60 30 60 30 60 30 60 20 70 30 70 10 "
        "60 20 70 10 70 10 70 10 70v80 70l-10 70v70l-10 70-20 70-20 70z");
    assertXPath(pDocument, aXPathPrefix + "polygonhairline", 2);
    assertXPath(pDocument, aXPathPrefix + "polygonhairline[1]", "color", u"#000000");
    assertXPath(pDocument, aXPathPrefix + "polygonhairline[2]", "color", u"#000000");
    assertXPath(pDocument, aXPathPrefix + "polygonhairline", 2);
    assertXPathContent(
        pDocument, aXPathPrefix + "polygonhairline[1]/polygon",
        u"1070,1570 1110,1560 1160,1540 1200,1530 1250,1520 1300,1510 1350,1510 1400,1500 "
        u"1440,1500 "
        "1490,1500 1540,1500 1590,1500 1640,1510 1690,1510 1740,1520 1780,1530 1830,1540 1880,1560 "
        "1920,1570 1960,1590 2010,1610 2050,1630 2090,1650 2130,1670 2160,1700 2200,1720 2230,1750 "
        "2260,1780 2290,1810 2320,1840 2350,1870 2370,1900 2390,1930 2410,1970 2430,2000 2440,2030 "
        "2450,2070 2460,2110 2470,2140 2480,2180 2480,2220 2480,2250 2480,2290 2470,2320 2470,2360 "
        "2460,2400 2450,2430 2430,2470 2420,2500 2400,2540 2380,2570 2350,2600 2330,2630 2300,2660 "
        "2270,2690 2240,2720 2210,2750 2170,2770 2140,2800 2100,2820 2060,2840 2020,2860 1980,2880 "
        "1940,2900 1890,2920 1850,2930 1800,2940 1750,2950 1700,2960 1660,2970 1610,2970 1560,2980 "
        "1510,2980 1460,2980 1410,2980 1360,2970 1320,2970 1270,2960 1220,2950 1170,2940 1130,2930 "
        "1080,2910 1040,2900 1000,2880 950,2860 910,2840 870,2820 840,2800 800,2770 770,2740 "
        "730,2720 700,2690 670,2660 650,2630 620,2600 600,2560 580,2530 560,2500 550,2460 530,2430 "
        "520,2390 510,2360 510,2320 500,2280 500,2250 500,2210 500,2170 510,2140 520,2100 530,2070 "
        "540,2030 560,1990 570,1960 590,1930 610,1890 640,1860 660,1830 690,1800 720,1770 750,1740 "
        "790,1720 820,1690 860,1670 900,1650 940,1630 980,1610 1020,1590");
    assertXPathContent(
        pDocument, aXPathPrefix + "polygonhairline[2]/polygon",
        u"1640,1570 640,620 690,570 740,520 790,470 840,430 900,390 950,350 1010,320 1070,280 "
        "1130,260 1190,230 1260,210 1320,190 1390,180 1450,160 1520,160 1590,150 1650,150 1720,150 "
        "1790,160 1850,170 1920,180 1990,200 2050,220 2110,240 2180,270 2240,300 2300,330 2350,370 "
        "2410,410 2460,450 2510,490 2560,540 2610,590 2660,640 2700,700 2740,760 2780,820 2810,880 "
        "2840,940 2870,1000 2890,1070 2920,1140 2930,1200 2950,1270 2960,1340 2970,1410 2980,1480 "
        "2980,1560 2980,1630 2970,1700 2970,1770 2960,1840 2940,1910 2920,1980");
}

CPPUNIT_TEST_FIXTURE(Test, testDrawPolyLine16WithClip)
{
    // EMF image with records:
    // CREATEBRUSHINDIRECT, FILLRGN, BEGINPATH, POLYGON16, SELECTCLIPPATH, MODIFYWORLDTRANSFORM, SELECTOBJECT
    Primitive2DSequence aSequence
        = parseEmf(u"/emfio/qa/cppunit/emf/data/TestDrawPolyLine16WithClip.emf");
    CPPUNIT_ASSERT_EQUAL(1, static_cast<int>(aSequence.getLength()));
    drawinglayer::Primitive2dXmlDump dumper;
    xmlDocUniquePtr pDocument = dumper.dumpAndParse(Primitive2DContainer(aSequence));
    CPPUNIT_ASSERT(pDocument);

    assertXPath(pDocument, aXPathPrefix + "mask/polypolygon", "path", u"m0 0h3943v3939h-3943z");

    assertXPath(pDocument, aXPathPrefix + "mask/polypolygoncolor", 1);
    assertXPath(pDocument, aXPathPrefix + "mask/polypolygoncolor[1]/polypolygon", "path",
                u"m1323 0h1323v1322h1323v1322h-1323v1322h-1323v-1322h-1323v-1322h1323z");
    assertXPath(pDocument, aXPathPrefix + "mask/polypolygoncolor[1]", "color", u"#b4ffff");

    assertXPath(pDocument, aXPathPrefix + "mask/polygonhairline", 1);
    assertXPathContent(pDocument, aXPathPrefix + "mask/polygonhairline[1]/polygon",
                       u"1323,0 2646,0 2646,1322 3969,1322 3969,2644 2646,2644 2646,3966 1323,3966 "
                       "1323,2644 0,2644 0,1322 1323,1322");
    assertXPath(pDocument, aXPathPrefix + "mask/polygonhairline[1]", "color", u"#000000");

    assertXPath(pDocument, aXPathPrefix + "mask/group[1]/mask/polypolygon", "path",
                u"m2646 0v1322h1323v1322h-1323v1322h-1323v-1322h-1323v-1322h1323v-1322");
    assertXPathContent(pDocument, aXPathPrefix + "mask/group[1]/mask/polygonstroke/polygon",
                       u"0,793 3969,4230");
}

CPPUNIT_TEST_FIXTURE(Test, testFillRegion)
{
    // EMF import with records: CREATEBRUSHINDIRECT, FILLRGN. The SETICMMODE is also used.
    Primitive2DSequence aSequence = parseEmf(u"/emfio/qa/cppunit/emf/data/TestFillRegion.emf");
    CPPUNIT_ASSERT_EQUAL(1, static_cast<int>(aSequence.getLength()));
    drawinglayer::Primitive2dXmlDump dumper;
    xmlDocUniquePtr pDocument = dumper.dumpAndParse(Primitive2DContainer(aSequence));
    CPPUNIT_ASSERT(pDocument);

    assertXPath(pDocument, aXPathPrefix + "mask/polypolygon", "path", u"m0 0h3943v3939h-3943z");

    assertXPath(pDocument, aXPathPrefix + "mask/polypolygoncolor", 1);
    assertXPath(pDocument, aXPathPrefix + "mask/polypolygoncolor[1]/polypolygon", "path",
                u"m1323 0h1323v1322h1323v1322h-1323v1322h-1323v-1322h-1323v-1322h1323z");
    assertXPath(pDocument, aXPathPrefix + "mask/polypolygoncolor[1]", "color", u"#ff0000");

    assertXPath(pDocument, aXPathPrefix + "mask/polygonhairline", 1);
    assertXPathContent(pDocument, aXPathPrefix + "mask/polygonhairline[1]/polygon",
                       u"1323,0 2646,0 2646,1322 3969,1322 3969,2644 2646,2644 2646,3966 1323,3966 "
                       "1323,2644 0,2644 0,1322 1323,1322");
    assertXPath(pDocument, aXPathPrefix + "mask/polygonhairline[1]", "color", u"#000000");
}

CPPUNIT_TEST_FIXTURE(Test, testPolylinetoCloseStroke)
{
    // EMF import with records: BEGINPATH, ARC, ENDPATH, STROKEPATH, EXTCREATEPEN.
    Primitive2DSequence aSequence
        = parseEmf(u"/emfio/qa/cppunit/emf/data/TestPolylinetoCloseStroke.emf");
    CPPUNIT_ASSERT_EQUAL(1, static_cast<int>(aSequence.getLength()));
    drawinglayer::Primitive2dXmlDump dumper;
    xmlDocUniquePtr pDocument = dumper.dumpAndParse(Primitive2DContainer(aSequence));
    CPPUNIT_ASSERT(pDocument);

    assertXPath(pDocument, aXPathPrefix + "polygonhairline", 2);
    assertXPathContent(
        pDocument, aXPathPrefix + "polygonhairline[1]/polygon",
        u"1080,150 1010,170 940,190 870,210 810,230 750,260 690,280 630,310 570,340 520,380 "
        u"470,410 "
        "420,450 370,490 330,530 290,570 260,610 230,660 200,700 170,750 150,790 130,840 120,890 "
        "110,930 100,980 100,1030 100,1080 110,1130 120,1180 130,1220 140,1270 160,1320 190,1360 "
        "210,1410 250,1450 280,1490 320,1540 360,1580 400,1620 450,1650 500,1690");
    assertXPath(pDocument, aXPathPrefix + "polygonhairline[1]", "color", u"#000000");
    assertXPathContent(
        pDocument, aXPathPrefix + "polygonhairline[2]/polygon",
        u"1760,1120 1710,1130 1670,1140 1620,1150 1580,1160 1540,1170 1500,1180 1460,1200 "
        u"1420,1210 "
        "1380,1230 1350,1240 1320,1260 1290,1280 1260,1300 1230,1310 1210,1330 1190,1360 1170,1380 "
        "1150,1400 1140,1420 1120,1440 1110,1460 1110,1490 1100,1510 1100,1530 1100,1550 1100,1580 "
        "1110,1600 1120,1620 1130,1650 1140,1670 1160,1690 1170,1710 1190,1730");
    assertXPath(pDocument, aXPathPrefix + "polygonhairline[2]", "color", u"#000000");
}

CPPUNIT_TEST_FIXTURE(Test, testEmfPolydraw)
{
    // tdf#142249 EMF import with records: POLYDRAW, CREATEPEN.
    Primitive2DSequence aSequence = parseEmf(u"/emfio/qa/cppunit/emf/data/TestEmfPolydraw.emf");
    CPPUNIT_ASSERT_EQUAL(1, static_cast<int>(aSequence.getLength()));
    drawinglayer::Primitive2dXmlDump dumper;
    xmlDocUniquePtr pDocument = dumper.dumpAndParse(Primitive2DContainer(aSequence));
    CPPUNIT_ASSERT(pDocument);

    assertXPath(pDocument, aXPathPrefix + "polygonhairline", 2);
    assertXPath(pDocument, aXPathPrefix + "polygonhairline[1]", "color", u"#000000");
    assertXPathContent(pDocument, aXPathPrefix + "polygonhairline[1]/polygon",
                       u"2000,200 3000,200 3000,1000");
    assertXPath(pDocument, aXPathPrefix + "polygonhairline[2]", "color", u"#000000");
    assertXPathContent(pDocument, aXPathPrefix + "polygonhairline[2]/polygon",
                       u"3000,2000 3000,2000 4000,2000 3000,3000");

    assertXPath(pDocument, aXPathPrefix + "polygonstroke", 1);
    assertXPathContent(pDocument, aXPathPrefix + "polygonstroke[1]/polygon",
                       u"50,50 50,50 1000,1000 1000,1000 2000,2500 2000,1000");
    assertXPath(pDocument, aXPathPrefix + "polygonstroke[1]/line", "color", u"#ff0000");
    assertXPath(pDocument, aXPathPrefix + "polygonstroke[1]/stroke", "dotDashArray", u"90 30 ");
}

CPPUNIT_TEST_FIXTURE(Test, testEmfPlusBrushPathGradientWithBlendColors)
{
    // tdf#131506 EMF+ records: FillRects, Brush with PathGradient and BlendColor, FillRects
    Primitive2DSequence aSequence
        = parseEmf(u"emfio/qa/cppunit/emf/data/TestEmfPlusBrushPathGradientWithBlendColors.emf");
    CPPUNIT_ASSERT_EQUAL(1, static_cast<int>(aSequence.getLength()));
    drawinglayer::Primitive2dXmlDump dumper;
    xmlDocUniquePtr pDocument = dumper.dumpAndParse(Primitive2DContainer(aSequence));
    CPPUNIT_ASSERT(pDocument);

    // Path gradient brushes are rendered as a bitmap fill
    // (polypolygongraphic with embedded bitmap), not an svgradialgradient.
    // The bitmap is anchored to the brush bounds so for a brush whose path
    // covers the fill polygon a single bitmap copy appears.
    assertXPath(pDocument, aXPathPrefix + "transform/polypolygongraphic", 1);
    assertXPath(pDocument, aXPathPrefix + "transform/polypolygongraphic//bitmap", 1);
}

CPPUNIT_TEST_FIXTURE(Test, testEmfPlusBrushPathGradientMultiSurroundColor)
{
    // EMF+ PathGradient brushes can carry one surround colour per boundary
    // vertex; per-triangle Gouraud shading then produces distinct colour
    // at each vertex with smooth blends along the segments and toward the
    // centre. The test EMF (extracted from the libUEMF v0.2.1 test file)
    // contains four 5-point-star path-gradient fills:
    //   - two with BrushDataPath (path-based brush, 10 boundary vertices)
    //   - two boundary-only (no BrushDataPath, 10 raw boundary points)
    // surround colours are blue/green/red/green/blue/green/red/green/
    // magenta/green and the centre is black.
    //
    // Validates two things from the path-gradient rewrite:
    //  - boundary-only brushes parse correctly via GetRawPointsPolygon()
    //    instead of producing a degenerate single-vertex polygon (which
    //    would yield no fill at all)
    //  - all four fills emit a polypolygongraphic with a bitmap that
    //    actually paints the shape (the bitmap is 256 px wide).
    Primitive2DSequence aSequence
        = parseEmf(u"emfio/qa/cppunit/emf/data/TestEmfPlusBrushPathGradientMultiSurroundColor.emf");
    CPPUNIT_ASSERT_EQUAL(1, static_cast<int>(aSequence.getLength()));
    drawinglayer::Primitive2dXmlDump dumper;
    xmlDocUniquePtr pDocument = dumper.dumpAndParse(Primitive2DContainer(aSequence));
    CPPUNIT_ASSERT(pDocument);

    // Each star fill produces a polypolygongraphic with a bitmap.
    assertXPath(pDocument, "//polypolygongraphic", 4);
    assertXPath(pDocument, "//polypolygongraphic//bitmap", 4);
    // Bitmap is 256 px on its longest side (path-gradient renderer's
    // nMaxDim), so the rewrite did emit non-empty pixel content for the
    // boundary-only brushes too (which previously collapsed to a
    // degenerate single-vertex polygon and produced no fill at all).
    assertXPath(pDocument, "(//polypolygongraphic//bitmap)[1]", "width", u"256");
}

CPPUNIT_TEST_FIXTURE(Test, testEmfPlusBrushPathGradientTiled)
{
    // tdf#143031 EMF+ PathGradient brush with WrapMode = Tile must produce
    // a tiled bitmap fill. The test file uses a single FillPath where the
    // brush's gradient path is far away in coordinate space from the fill
    // polygon; without tiling, only a flat boundary colour shows up.
    Primitive2DSequence aSequence
        = parseEmf(u"emfio/qa/cppunit/emf/data/tdf143031_BrushPathGrad.emf");
    CPPUNIT_ASSERT_EQUAL(1, static_cast<int>(aSequence.getLength()));
    drawinglayer::Primitive2dXmlDump dumper;
    xmlDocUniquePtr pDocument = dumper.dumpAndParse(Primitive2DContainer(aSequence));
    CPPUNIT_ASSERT(pDocument);

    // The brush should produce a polypolygongraphic with a tiled bitmap.
    // Without the fix, an empty/flat-coloured fill primitive was emitted.
    assertXPath(pDocument, aXPathPrefix + "transform/polypolygongraphic", 1);
    assertXPath(pDocument, "(" + aXPathPrefix + "transform/polypolygongraphic//bitmap)[1]", "width",
                u"256");
}

CPPUNIT_TEST_FIXTURE(Test, testEmfPlusDrawCurve)
{
    // tdf#143877 EMF+ records: DrawCurve, DrawClosedCurve
    Primitive2DSequence aSequence = parseEmf(u"emfio/qa/cppunit/emf/data/TestEmfPlusDrawCurve.emf");
    CPPUNIT_ASSERT_EQUAL(1, static_cast<int>(aSequence.getLength()));
    drawinglayer::Primitive2dXmlDump dumper;
    xmlDocUniquePtr pDocument = dumper.dumpAndParse(Primitive2DContainer(aSequence));
    CPPUNIT_ASSERT(pDocument);

    assertXPath(pDocument, aXPathPrefix + "mask/polypolygonstroke", 26);

    // Verify DrawCurve with tension=0.5, offset=0, segments=2
    assertXPath(pDocument, aXPathPrefix + "mask/polypolygonstroke[3]/line", "color", u"#ff0000");
    assertXPath(
        pDocument, aXPathPrefix + "mask/polypolygonstroke[3]/polypolygon", "path",
        u"m4121.5678588927 597.698391624308 124.350808427242 119.857180790532 168.799608035277 "
        "163.249184432137 191.024007839294 186.003527805174 191.024007839294 188.120210909643 "
        "168.799608035277 169.599233745543 124.350808427242 130.440596312875 57.677609015188 "
        "70.6442986116379 14.8162665360123 69.7182497534329 10.5830475257226 128.191620514377 "
        "6.34982851543373 166.821087170928 2.11660950514397 185.606649723086-2.11660950514397 "
        "184.548308170852-6.34982851543373 163.646062514225-10.5830475257226 "
        "122.899912753206-14.8162665360123 62.3098588877929");

    // Verify DrawCurve with tension=1.125, offset=0, segments=3
    assertXPath(pDocument, aXPathPrefix + "mask/polypolygonstroke[9]/line", "color", u"#ff0000");
    assertXPath(
        pDocument, aXPathPrefix + "mask/polypolygonstroke[9]/polypolygon", "path",
        u"m6593.23860852523 4960.44685532205 129.113179813817 111.125862984599 154.512493875552 "
        "132.292694029285 167.212150906418 147.109475760564 167.212150906418 155.576208178439 "
        "154.512493875552 157.692891282907 129.113179813817 153.45952507397 91.0142087212153 "
        "142.876109551627 59.2650661440466 139.171914118808 42.3321901028912 144.463621879979 "
        "25.399314061734 146.580304984447 8.46643802057861 145.521963432213-8.46643802057861 "
        "141.288597223276-25.399314061734 133.880206357636-42.3321901028912 "
        "123.296790835293-59.2650661440466 109.538350656248-83.6060754532091 "
        "99.2195205219632-111.121999020089 93.3986419846751-132.288094071533 "
        "85.9902511190348-147.104360607545 76.9943479250442-155.570798628123 "
        "66.4109324027004-157.687408133268 54.2400045520071-153.454189122979 "
        "40.4815643729608-142.871141597256 25.135611865564");

    // Verify DrawCurve with tension=0.125, offset=0, segments=4
    assertXPath(pDocument, aXPathPrefix + "mask/polypolygonstroke[13]/line", "color", u"#ff0000");
    assertXPath(
        pDocument, aXPathPrefix + "mask/polypolygonstroke[13]/polypolygon", "path",
        u"m4121.5678588927 9267.6323875275 124.350808427242 119.857180790532 168.799608035277 "
        "163.249184432138 191.024007839294 186.003527805173 191.024007839294 188.120210909643 "
        "168.799608035277 169.599233745543 124.350808427242 130.440596312876 57.677609015188 "
        "70.6442986116381 14.8162665360123 69.7182497534323 10.5830475257226 128.191620514377 "
        "6.34982851543373 166.821087170927 2.11660950514397 185.606649723086-2.11660950514397 "
        "184.548308170854-6.34982851543373 163.646062514224-10.5830475257226 "
        "122.899912753204-14.8162665360123 62.3098588877929-55.8255756981871 "
        "42.2675157423582-119.853013228809 69.3875180183586-163.243508084272 "
        "86.5855682421661-185.997060264576 93.861666413779-188.113669769721 "
        "91.2158125331916-169.593336599706 78.6480066004096-130.436060754531 "
        "56.1582486154312-70.6418422341994 "
        "23.7465385782562-70.6418422341985-7.93756164175647-130.436060754532-28.046051134208-169."
        "593336599706-41.8044913132544-188.113669769721-49.2128821788938-185.997060264576-50."
        "271223731128-163.243508084272-44.979515969957-119.853013228809-33.3377588953808-55."
        "8255756981871-15.3459525073959");

    // Verify DrawCurve with tension=0.125, offset=1, segments=3
    assertXPath(pDocument, aXPathPrefix + "mask/polypolygonstroke[18]/line", "color", u"#ff0000");
    assertXPath(
        pDocument, aXPathPrefix + "mask/polypolygonstroke[18]/polypolygon", "path",
        u"m5162.41058304753 14700.2318678401 10.5830475257226 128.191620514377 6.34982851543373 "
        "166.821087170927 2.11660950514397 185.606649723086-2.11660950514397 "
        "184.548308170854-6.34982851543373 163.646062514224-10.5830475257226 "
        "122.899912753204-14.8162665360123 62.3098588877929-55.8255756981871 "
        "42.2675157423582-119.853013228809 69.3875180183586-163.243508084272 "
        "86.5855682421661-185.997060264576 93.861666413779-188.113669769721 "
        "91.2158125331916-169.593336599706 78.6480066004096-130.436060754531 "
        "56.1582486154312-70.6418422341994 23.7465385782562");

    // Verify DrawClosedCurve with tension=0.5
    assertXPath(pDocument, aXPathPrefix + "mask/polypolygonstroke[22]/line", "color", u"#ff0000");
    assertXPath(
        pDocument, aXPathPrefix + "mask/polypolygonstroke[22]/polypolygon", "path",
        u"m2709.26016658501 19012.0476443365v122.767620059174 173.568014566423 198.968211820044 "
        "198.968211820044 173.568014566423 122.767620059174 46.5670282983083l-46.5654091131796 "
        "23.283514149156-122.763351298383 61.383810029587-173.561979421852 "
        "86.7840072832114-198.961293483586 99.4841059100218-198.961293483586 "
        "99.4841059100218-173.561979421852 86.7840072832114-122.763351298383 "
        "61.383810029587-46.5654091131796 "
        "23.283514149156-46.5654091131798-11.6417570745798-122.763351298383-30.6919050147917-173."
        "561979421852-43.3920036416057-198.961293483586-49.7420529550109-198.961293483586-49."
        "7420529550109-173.561979421852-43.3920036416057-122.763351298383-30.6919050147953-46."
        "5654091131798-11.6417570745762 46.5654091131798-104.775813671193 "
        "122.763351298383-276.227145133147 173.561979421852-390.528032774448 "
        "198.961293483586-447.678476595098 198.961293483586-447.678476595102 "
        "173.561979421852-390.528032774448 122.763351298383-276.227145133147 "
        "46.5654091131798-104.775813671193 46.5654091131796 46.5670282983083 122.763351298383 "
        "122.767620059178 173.561979421852 173.568014566419 198.961293483586 198.968211820044 "
        "198.961293483586 198.968211820047 173.561979421852 173.568014566419 122.763351298383 "
        "122.767620059178 46.5654091131796 46.5670282983083z");
}

CPPUNIT_TEST_FIXTURE(Test, testEmfPlusGetDC)
{
    // tdf#147818 EMF+ records: GetDC, DrawPath, FillRects
    Primitive2DSequence aSequence = parseEmf(u"emfio/qa/cppunit/emf/data/TestEmfPlusGetDC.emf");
    CPPUNIT_ASSERT_EQUAL(1, static_cast<int>(aSequence.getLength()));
    drawinglayer::Primitive2dXmlDump dumper;
    xmlDocUniquePtr pDocument = dumper.dumpAndParse(Primitive2DContainer(aSequence));
    CPPUNIT_ASSERT(pDocument);

    assertXPath(pDocument, aXPathPrefix + "textsimpleportion", "text", u"sd CCCCCCCCCCCCCCC");
    assertXPath(pDocument, aXPathPrefix + "textsimpleportion", "fontcolor", u"#000000");

    assertXPath(pDocument, aXPathPrefix + "group", 5);
    assertXPath(
        pDocument, aXPathPrefix + "group[4]/textsimpleportion", "text",
        u"Getttttttttttttttttttttttttttttt, uuuu: \"eeeeeeeeeeeeeeeeeeeeeee-7acd04a3953b\")");
    assertXPath(pDocument, aXPathPrefix + "group[5]/textsimpleportion", "text",
                u"TTTTTTTTTTTTTTTTTTTTTTTTTTTTT, trackId: 55)");
    assertXPath(pDocument, aXPathPrefix + "group[5]/textsimpleportion", "fontcolor", u"#000000");

    assertXPath(pDocument, aXPathPrefix + "polypolygoncolor", 6);
    assertXPath(pDocument, aXPathPrefix + "polypolygoncolor[1]/polypolygon", "path",
                u"m105.78125 "
                "776.111111111111h3878.64583333333l458.385416666667-493.888888888889v-176."
                "388888888889h-4337.03125v670.277777777778");
    assertXPath(pDocument, aXPathPrefix + "polypolygoncolor[1]", "color", u"#ffffff");

    assertXPath(pDocument, aXPathPrefix + "polypolygoncolor[3]/polypolygon", "path",
                u"m2291.92708333333 4550.83333333333h317.34375v-317.5h-317.34375z");
    assertXPath(pDocument, aXPathPrefix + "polypolygoncolor[3]", "color", u"#fcf2e3");

    assertXPath(pDocument, aXPathPrefix + "polypolygoncolor[6]/polypolygon", "path",
                u"m19428.4895833333 6632.22222222222h317.34375v-2398.88888888889h-317.34375z");
    assertXPath(pDocument, aXPathPrefix + "polypolygoncolor[6]", "color", u"#fcf2e3");
}

CPPUNIT_TEST_FIXTURE(Test, testEmfPlusGetDC2)
{
    // tdf#160063 GetDC must reset state before drawing EMF records. EMF+ records: GetDC, FillPolygon
    Primitive2DSequence aSequence = parseEmf(u"emfio/qa/cppunit/emf/data/TestEmfPlusGetDC2.emf");
    CPPUNIT_ASSERT_EQUAL(1, static_cast<int>(aSequence.getLength()));
    drawinglayer::Primitive2dXmlDump dumper;
    xmlDocUniquePtr pDocument = dumper.dumpAndParse(Primitive2DContainer(aSequence));
    CPPUNIT_ASSERT(pDocument);

    assertXPath(pDocument, aXPathPrefix + "polypolygonrgba", 2);
    assertXPath(pDocument, aXPathPrefix + "polypolygonrgba[1]", "color", u"#404040");
    assertXPath(pDocument, aXPathPrefix + "polypolygonrgba[1]", "transparence", u"75");
    assertXPath(pDocument, aXPathPrefix + "polypolygonrgba[1]/polypolygon", "width", u"21000");
    assertXPath(pDocument, aXPathPrefix + "polypolygonrgba[2]", "color", u"#404040");
    assertXPath(pDocument, aXPathPrefix + "polypolygonrgba[2]", "transparence", u"75");
    assertXPath(pDocument, aXPathPrefix + "polypolygonrgba[2]/polypolygon", "width", u"21000");

    assertXPath(pDocument, aXPathPrefix + "polypolygoncolor", 2);
    assertXPath(pDocument, aXPathPrefix + "polypolygoncolor[1]", "color", u"#aaffff");
    assertXPath(pDocument, aXPathPrefix + "polypolygoncolor[1]/polypolygon", "path",
                u"m0 0h20992v2619h-20992z");
    assertXPath(pDocument, aXPathPrefix + "polypolygoncolor[2]", "color", u"#aaffff");
    assertXPath(pDocument, aXPathPrefix + "polypolygoncolor[2]/polypolygon", "path",
                u"m0 27237h20992v2451h-20992z");
}

CPPUNIT_TEST_FIXTURE(Test, testEmfPlusSetPageTransform)
{
    // tdf#147818 EMF+ records: GetDC, SetPageTransform, FillRects
    Primitive2DSequence aSequence
        = parseEmf(u"emfio/qa/cppunit/emf/data/TestEmfPlusSetPageTransform.emf");
    CPPUNIT_ASSERT_EQUAL(1, static_cast<int>(aSequence.getLength()));
    drawinglayer::Primitive2dXmlDump dumper;
    xmlDocUniquePtr pDocument = dumper.dumpAndParse(Primitive2DContainer(aSequence));
    CPPUNIT_ASSERT(pDocument);

    assertXPath(pDocument, aXPathPrefix + "/textsimpleportion", 2);
    assertXPath(pDocument, aXPathPrefix + "group[1]/mask/textsimpleportion", "text",
                u"Flow Chart LM_SOP_01.04.04_02_Sonderfreigabe Lieferant_DE.igx");
    assertXPath(pDocument, aXPathPrefix + "group[1]/mask/textsimpleportion", "fontcolor",
                u"#000000");

    assertXPath(pDocument, aXPathPrefix + "group", 4);

    assertXPath(pDocument, aXPathPrefix + "group[2]/mask/polypolygon", 1);
    assertXPath(pDocument, aXPathPrefix + "group[2]/mask/polypolygoncolor", 1);
    assertXPath(pDocument, aXPathPrefix + "group[2]/mask/polypolygoncolor", "color", u"#4080c0");
    assertXPath(pDocument, aXPathPrefix + "group[2]/mask/polypolygoncolor/polypolygon", "height",
                u"1620");
    assertXPath(pDocument, aXPathPrefix + "group[2]/mask/polypolygoncolor/polypolygon", "maxy",
                u"1994");

    assertXPath(pDocument, aXPathPrefix + "group[4]/mask/polypolygon", 1);
    assertXPath(pDocument, aXPathPrefix + "group[4]/mask/polypolygoncolor", 2);
    assertXPath(pDocument, aXPathPrefix + "group[4]/mask/polypolygoncolor[1]", "color", u"#00eeee");
    assertXPath(pDocument, aXPathPrefix + "group[4]/mask/polypolygoncolor[1]/polypolygon", "height",
                u"2457");
    assertXPath(pDocument, aXPathPrefix + "group[4]/mask/polypolygoncolor[2]", "color", u"#ee00ee");
    assertXPath(pDocument, aXPathPrefix + "group[4]/mask/polypolygoncolor[2]/polypolygon", "height",
                u"2457");
}

CPPUNIT_TEST_FIXTURE(Test, testEmfPlusSave)
{
    // tdf#147818 EMF+ records: Save, Restore, SetWorldTransform, FillRects, SetClipRegion
    Primitive2DSequence aSequence = parseEmf(u"/emfio/qa/cppunit/emf/data/TestEmfPlusSave.emf");
    CPPUNIT_ASSERT_EQUAL(1, static_cast<int>(aSequence.getLength()));
    drawinglayer::Primitive2dXmlDump dumper;
    xmlDocUniquePtr pDocument = dumper.dumpAndParse(Primitive2DContainer(aSequence));
    CPPUNIT_ASSERT(pDocument);

    assertXPath(pDocument, aXPathPrefix + "mask/polypolygon", "path", u"m0 0h33544v21311h-33544z");

    assertXPath(pDocument, aXPathPrefix + "mask/group/mask/polypolygoncolor/polypolygon", "path",
                u"m327.458333333333 638.222222222222h437007.1875v295555.555555556h-437007.1875z");
    assertXPath(pDocument, aXPathPrefix + "mask/group/mask/polypolygoncolor", "color", u"#ff0cad");

    assertXPath(pDocument, aXPathPrefix + "mask/polypolygoncolor/polypolygon", "path",
                u"m10853.4145539602 7321.41354709201h41952690v29630720h-41952690z");
    assertXPath(pDocument, aXPathPrefix + "mask/polypolygoncolor", "color", u"#00ffad");

    assertXPath(pDocument, aXPathPrefix + "mask/polygonstrokearrow/line", "color", u"#000000");
    assertXPathContent(pDocument, aXPathPrefix + "mask/polygonstrokearrow/polygon",
                       u"10853.4145539602,7321.41354709201 10853.4145539602,4907.54325697157 "
                       "12832.6557236512,4907.54325697157");
}

CPPUNIT_TEST_FIXTURE(Test, testEmfPlusDrawPathWithCustomCap)
{
    // tdf#142261 EMF+ records: DrawPath, SetWorldTransform, Object (Brush, Pen, Path)
    // Check if CustomEndCap is displayed correctly
    Primitive2DSequence aSequence
        = parseEmf(u"emfio/qa/cppunit/emf/data/TestEmfPlusDrawPathWithCustomCap.emf");
    CPPUNIT_ASSERT_EQUAL(1, static_cast<int>(aSequence.getLength()));
    drawinglayer::Primitive2dXmlDump dumper;
    xmlDocUniquePtr pDocument = dumper.dumpAndParse(Primitive2DContainer(aSequence));
    CPPUNIT_ASSERT(pDocument);

    assertXPathContent(pDocument, aXPathPrefix + "polygonstrokearrow/polygon",
                       u"1423.297394625,1268.98481214025 705.717657763014,1304.88786195939");
    assertXPath(pDocument, aXPathPrefix + "polygonstrokearrow/line", "color", u"#cc0000");
    assertXPathDoubleValue(pDocument, aXPathPrefix + "polygonstrokearrow/line", "width", 96.465,
                           0.001);
    assertXPath(pDocument, aXPathPrefix + "polygonstrokearrow/line", "linecap", u"BUTT");
    assertXPath(pDocument, aXPathPrefix + "polygonstrokearrow/stroke", 0);
    assertXPath(pDocument, aXPathPrefix + "polygonstrokearrow/linestartattribute", 0);

    assertXPath(pDocument, aXPathPrefix + "polygonstrokearrow/lineendattribute", "centered", u"0");
    assertXPath(pDocument, aXPathPrefix + "polygonstrokearrow/lineendattribute/polypolygon", "path",
                u"m-1.5 3 1.5-3 1.5 3z");
}

CPPUNIT_TEST_FIXTURE(Test, testEmfPlusDrawPathWithMiterLimit)
{
    // tdf#142261 EMF+ records: DrawPath, TranslateWorldTransform, Object (Brush, Pen, Path)
    // Check if Miter is correctly set for Lines
    Primitive2DSequence aSequence
        = parseEmf(u"emfio/qa/cppunit/emf/data/TestEmfPlusDrawPathWithMiterLimit.emf");
    CPPUNIT_ASSERT_EQUAL(1, static_cast<int>(aSequence.getLength()));
    drawinglayer::Primitive2dXmlDump dumper;
    xmlDocUniquePtr pDocument = dumper.dumpAndParse(Primitive2DContainer(aSequence));
    CPPUNIT_ASSERT(pDocument);

    assertXPath(pDocument, aXPathPrefix + "polypolygonstroke", 3);
    assertXPath(pDocument, aXPathPrefix + "polypolygonstroke[1]/line", "color", u"#c800c8");
    assertXPathDoubleValue(pDocument, aXPathPrefix + "polypolygonstroke[1]/line", "width", 1057.985,
                           0.001);
    assertXPath(pDocument, aXPathPrefix + "polypolygonstroke[1]/line", "linejoin", u"Miter");
    assertXPath(pDocument, aXPathPrefix + "polypolygonstroke[1]/line", "miterangle", u"5");
    assertXPath(pDocument, aXPathPrefix + "polypolygonstroke[1]/stroke", 0);

    assertXPath(pDocument, aXPathPrefix + "unifiedtransparence", 3);
    assertXPath(pDocument, aXPathPrefix + "unifiedtransparence[1]", "transparence", u"85");
    assertXPath(pDocument, aXPathPrefix + "unifiedtransparence[1]/polypolygonstroke/line", "color",
                u"#6400c8");
    assertXPathDoubleValue(pDocument,
                           aXPathPrefix + "unifiedtransparence[1]/polypolygonstroke/line", "width",
                           1057.985, 0.001);
    assertXPath(pDocument, aXPathPrefix + "unifiedtransparence[1]/polypolygonstroke/line",
                "linejoin", u"Miter");
    assertXPathDoubleValue(pDocument,
                           aXPathPrefix + "unifiedtransparence[1]/polypolygonstroke/line",
                           "miterangle", 19.188, 0.001);
    assertXPath(pDocument, aXPathPrefix + "unifiedtransparence[2]", "transparence", u"69");
    assertXPathDoubleValue(pDocument,
                           aXPathPrefix + "unifiedtransparence[2]/polypolygonstroke/line",
                           "miterangle", 19.188, 0.001);
    assertXPath(pDocument, aXPathPrefix + "unifiedtransparence[3]", "transparence", u"53");
    assertXPathDoubleValue(pDocument,
                           aXPathPrefix + "unifiedtransparence[3]/polypolygonstroke/line",
                           "miterangle", 19.188, 0.001);

    assertXPath(pDocument, aXPathPrefix + "polypolygonstroke[2]/line", "color", u"#0000ff");
    assertXPathDoubleValue(pDocument, aXPathPrefix + "polypolygonstroke[2]/line", "width", 1057.985,
                           0.001);
    assertXPath(pDocument, aXPathPrefix + "polypolygonstroke[2]/line", "linejoin", u"Miter");
    assertXPath(pDocument, aXPathPrefix + "polypolygonstroke[2]/line", "miterangle", u"60");
    assertXPath(pDocument, aXPathPrefix + "polypolygonstroke[2]/stroke", 0);

    assertXPath(pDocument, aXPathPrefix + "polypolygonstroke[3]/line", "color", u"#0000ff");
    assertXPathDoubleValue(pDocument, aXPathPrefix + "polypolygonstroke[3]/line", "width", 1057.985,
                           0.001);
    assertXPath(pDocument, aXPathPrefix + "polypolygonstroke[3]/line", "linejoin", u"Miter");
    assertXPath(pDocument, aXPathPrefix + "polypolygonstroke[3]/line", "miterangle", u"60");
    assertXPath(pDocument, aXPathPrefix + "polypolygonstroke[3]/stroke", 0);
}

CPPUNIT_TEST_FIXTURE(Test, testEmfPlusFillClosedCurve)
{
    // tdf#143876 EMF+ records: SetWorldTransform, FillClosedCurve, DrawClosedCurve
    Primitive2DSequence aSequence
        = parseEmf(u"emfio/qa/cppunit/emf/data/TestEmfPlusFillClosedCurve.emf");
    CPPUNIT_ASSERT_EQUAL(1, static_cast<int>(aSequence.getLength()));
    drawinglayer::Primitive2dXmlDump dumper;
    xmlDocUniquePtr pDocument = dumper.dumpAndParse(Primitive2DContainer(aSequence));
    CPPUNIT_ASSERT(pDocument);

    assertXPath(pDocument, aXPathPrefix + "polypolygoncolor", 2);
    assertXPath(pDocument, aXPathPrefix + "polypolygoncolor[1]", "color", u"#808080");
    assertXPath(pDocument, aXPathPrefix + "polypolygoncolor[2]", "color", u"#808080");

    // Validate curve generated by FillClosedCurve, tension=0.25
    assertXPath(
        pDocument, aXPathPrefix + "polypolygoncolor[2]/polypolygon", "path",
        u"m1305.97700269476 "
        "808.572945906987-50.3314857912787-25.4001972536228-68.1076984321412-40.2169789849024-76."
        "5824044585986-48.6837114027768-75.7556038706516-50.8003945072452-65.6272966683-46."
        "5670282983082-46.1974828515433-35.9836127759654-17.4661624203823-19.050147940217 "
        "18.1896129348361-7.40839086563994 47.9544341009307-5.29170776117132 "
        "67.797648211661-3.17502465670293 77.719255267026-1.0583415522342 77.719255267026 "
        "1.0583415522342 67.7976482116608 3.17502465670293 47.9544341009309 5.29170776117132 "
        "18.1896129348359 7.40839086563994-17.4661624203823 19.050147940217-46.1974828515431 "
        "35.9836127759654-65.6272966683 46.5670282983082-75.7556038706516 "
        "50.8003945072452-76.5824044585986 48.6837114027768-68.1076984321412 "
        "40.2169789849024-50.3314857912787 25.4001972536228-23.2537665360119 4.23336620893701 "
        "2.58375183733483-29.7658561565891 18.0862628613424-64.4265419922616 "
        "29.2480707986281-87.1808853652984 36.0691756491915-98.0288862757 "
        "38.5495774130329-96.9705447234655 36.6892760901519-84.0058607085957 "
        "30.4882716805487-59.1348342310902 19.9465641842235-22.3574652909491 19.9465641842235 "
        "22.3574652909491 30.4882716805487 59.1348342310902 36.6892760901519 84.0058607085957 "
        "38.5495774130327 96.9705447234655 36.0691756491917 98.0288862757 29.2480707986281 "
        "87.1808853652984 18.0862628613424 64.4265419922616 2.5837518373346 29.7658561565891z");

    // Validate curve generated by DrawClosedCurve, tension=0.25
    assertXPath(
        pDocument, aXPathPrefix + "polypolygonstroke[2]/polypolygon", "path",
        u"m1305.97700269476 "
        "808.572945906987-50.3314857912787-25.4001972536228-68.1076984321412-40.2169789849024-76."
        "5824044585986-48.6837114027768-75.7556038706516-50.8003945072452-65.6272966683-46."
        "5670282983082-46.1974828515433-35.9836127759654-17.4661624203823-19.050147940217 "
        "18.1896129348361-7.40839086563994 47.9544341009307-5.29170776117132 "
        "67.797648211661-3.17502465670293 77.719255267026-1.0583415522342 77.719255267026 "
        "1.0583415522342 67.7976482116608 3.17502465670293 47.9544341009309 5.29170776117132 "
        "18.1896129348359 7.40839086563994-17.4661624203823 19.050147940217-46.1974828515431 "
        "35.9836127759654-65.6272966683 46.5670282983082-75.7556038706516 "
        "50.8003945072452-76.5824044585986 48.6837114027768-68.1076984321412 "
        "40.2169789849024-50.3314857912787 25.4001972536228-23.2537665360119 4.23336620893701 "
        "2.58375183733483-29.7658561565891 18.0862628613424-64.4265419922616 "
        "29.2480707986281-87.1808853652984 36.0691756491915-98.0288862757 "
        "38.5495774130329-96.9705447234655 36.6892760901519-84.0058607085957 "
        "30.4882716805487-59.1348342310902 19.9465641842235-22.3574652909491 19.9465641842235 "
        "22.3574652909491 30.4882716805487 59.1348342310902 36.6892760901519 84.0058607085957 "
        "38.5495774130327 96.9705447234655 36.0691756491917 98.0288862757 29.2480707986281 "
        "87.1808853652984 18.0862628613424 64.4265419922616 2.5837518373346 29.7658561565891z");

    assertXPath(pDocument, aXPathPrefix + "polypolygonstroke", 2);
    assertXPath(pDocument, aXPathPrefix + "polypolygonstroke[1]/line", "color", u"#00ff00");
    assertXPathDoubleValue(pDocument, aXPathPrefix + "polypolygonstroke[1]/line", "width", 4.233,
                           0.001);
    assertXPath(pDocument, aXPathPrefix + "polypolygonstroke[1]/line", "linejoin", u"Miter");
    assertXPathDoubleValue(pDocument, aXPathPrefix + "polypolygonstroke[1]/line", "miterangle",
                           3.82, 0.001);
    assertXPath(pDocument, aXPathPrefix + "polypolygonstroke[1]/line", "linecap", u"BUTT");
    assertXPath(pDocument, aXPathPrefix + "polypolygonstroke[2]/line", "color", u"#aaaa00");
    assertXPathDoubleValue(pDocument, aXPathPrefix + "polypolygonstroke[2]/line", "width", 4.233,
                           0.001);
}

CPPUNIT_TEST_FIXTURE(Test, testExtTextOutOpaqueAndClipTransform)
{
    // tdf#142495 EMF records: SETBKCOLOR, SELECTOBJECT, EXTTEXTOUTW, MODIFYWORLDTRANSFORM, CREATEFONTINDIRECT.
    Primitive2DSequence aSequence
        = parseEmf(u"/emfio/qa/cppunit/emf/data/TestExtTextOutOpaqueAndClipTransform.emf");
    CPPUNIT_ASSERT_EQUAL(1, static_cast<int>(aSequence.getLength()));
    drawinglayer::Primitive2dXmlDump dumper;
    xmlDocUniquePtr pDocument = dumper.dumpAndParse(Primitive2DContainer(aSequence));
    CPPUNIT_ASSERT(pDocument);

    assertXPath(pDocument, aXPathPrefix + "textsimpleportion", 2);
    assertXPath(pDocument, aXPathPrefix + "textsimpleportion[1]", "text", u"No_rect- DLP-");
    assertXPath(pDocument, aXPathPrefix + "textsimpleportion[1]", "fontcolor", u"#000000");

    assertXPath(pDocument, aXPathPrefix + "textsimpleportion[2]", "text", u"OpaqueTranspa");
    assertXPath(pDocument, aXPathPrefix + "textsimpleportion[2]", "fontcolor", u"#000000");

    assertXPath(pDocument, aXPathPrefix + "polypolygoncolor", 3);
    assertXPath(pDocument, aXPathPrefix + "polypolygoncolor[1]/polypolygon", "path",
                u"m966 490-477-275-84 147 476 275z");
    assertXPath(pDocument, aXPathPrefix + "polypolygoncolor[1]", "color", u"#ff0000");

    assertXPath(pDocument, aXPathPrefix + "polypolygoncolor[2]/polypolygon", "path",
                u"m251 713 623 361-148 257-623-361z");
    assertXPath(pDocument, aXPathPrefix + "polypolygoncolor[2]", "color", u"#0080ff");

    assertXPath(pDocument, aXPathPrefix + "polypolygoncolor[3]/polypolygon", "path",
                u"m972 1326-476-275-148 257 476 276z");
    assertXPath(pDocument, aXPathPrefix + "polypolygoncolor[3]", "color", u"#800080");

    assertXPath(pDocument, aXPathPrefix + "group", 3);
    assertXPath(pDocument, aXPathPrefix + "group[1]/polypolygoncolor", "color", u"#ff0000");
    assertXPath(pDocument, aXPathPrefix + "group[1]/textsimpleportion", "text", u"Opaque - DLP-");
    assertXPath(pDocument, aXPathPrefix + "group[1]/textsimpleportion", "fontcolor", u"#000000");

    assertXPath(pDocument, aXPathPrefix + "group[2]/mask/group/polypolygoncolor", "color",
                u"#00ff00");
    assertXPath(pDocument, aXPathPrefix + "group[2]/mask/polypolygon", "path",
                u"m320 508 586 340-169 293-586-339z");
    assertXPath(pDocument, aXPathPrefix + "group[2]/mask/group/textsimpleportion", "text",
                u"Clip  -  DLP-");
    assertXPath(pDocument, aXPathPrefix + "group[2]/mask/group/textsimpleportion", "fontcolor",
                u"#000000");

    assertXPath(pDocument, aXPathPrefix + "group[3]/mask/group/polypolygoncolor", "color",
                u"#0080ff");
    assertXPath(pDocument, aXPathPrefix + "group[3]/mask/polypolygon", "path",
                u"m251 713 623 361-148 257-623-361z");
    assertXPath(pDocument, aXPathPrefix + "group[3]/mask/group/textsimpleportion", "text",
                u"Opaque ClipP-");
    assertXPath(pDocument, aXPathPrefix + "group[3]/mask/group/textsimpleportion", "fontcolor",
                u"#000000");
}

CPPUNIT_TEST_FIXTURE(Test, testExtTextOutScaleGM_COMPATIBLE)
{
    // tdf#142495 EMF records: EXTTEXTOUTW with GM_COMPATIBLE.
    Primitive2DSequence aSequence
        = parseEmf(u"/emfio/qa/cppunit/emf/data/TestExtTextOutScaleGM_COMPATIBLE.emf");
    CPPUNIT_ASSERT_EQUAL(1, static_cast<int>(aSequence.getLength()));
    drawinglayer::Primitive2dXmlDump dumper;
    xmlDocUniquePtr pDocument = dumper.dumpAndParse(Primitive2DContainer(aSequence));
    CPPUNIT_ASSERT(pDocument);

    assertXPath(pDocument, aXPathPrefix + "textsimpleportion", 4);
    assertXPath(pDocument, aXPathPrefix + "textsimpleportion[1]", "text", u"Obliquité (ºC)");
    assertXPath(pDocument, aXPathPrefix + "textsimpleportion[1]", "fontcolor", u"#202020");
    assertXPath(pDocument, aXPathPrefix + "textsimpleportion[1]", "width", u"317");
    assertXPath(pDocument, aXPathPrefix + "textsimpleportion[1]", "height", u"317");
    assertXPath(pDocument, aXPathPrefix + "textsimpleportion[1]", "dx0", u"254");
    assertXPath(pDocument, aXPathPrefix + "textsimpleportion[1]", "dx1", u"450");
    assertXPath(pDocument, aXPathPrefix + "textsimpleportion[1]", "dx2", u"544");
    assertXPath(pDocument, aXPathPrefix + "textsimpleportion[1]", "dx3", u"638");

    assertXPath(pDocument, aXPathPrefix + "textsimpleportion[2]", "text", u"23");
    assertXPath(pDocument, aXPathPrefix + "textsimpleportion[2]", "fontcolor", u"#000000");
    assertXPathDoubleValue(pDocument, aXPathPrefix + "textsimpleportion[2]", "width", 160.0, 1.0);
    assertXPath(pDocument, aXPathPrefix + "textsimpleportion[2]", "height", u"317");

    assertXPath(pDocument, aXPathPrefix + "textsimpleportion[3]", "text", u"24");
    assertXPath(pDocument, aXPathPrefix + "textsimpleportion[3]", "fontcolor", u"#000000");
    assertXPathDoubleValue(pDocument, aXPathPrefix + "textsimpleportion[3]", "width", 201.0, 2.0);
    assertXPath(pDocument, aXPathPrefix + "textsimpleportion[3]", "height", u"317");

    assertXPath(pDocument, aXPathPrefix + "textsimpleportion[4]", "text", u"25");
    assertXPath(pDocument, aXPathPrefix + "textsimpleportion[4]", "fontcolor", u"#000000");
    assertXPathDoubleValue(pDocument, aXPathPrefix + "textsimpleportion[4]", "width", 268.0, 2.0);
    assertXPath(pDocument, aXPathPrefix + "textsimpleportion[4]", "height", u"317");

    assertXPath(pDocument, aXPathPrefix + "polygonstroke", 9);
    assertXPath(pDocument, aXPathPrefix + "polypolygoncolor", 3);
    assertXPath(pDocument, aXPathPrefix + "polypolygoncolor[1]/polypolygon", "path",
                u"m0 0v21589h27944v-21589z");
    assertXPath(pDocument, aXPathPrefix + "polypolygoncolor[2]/polypolygon", "path",
                u"m24258 16413v264h383v-264z");
}

CPPUNIT_TEST_FIXTURE(Test, testExtTextOutAlmostEqualScales)
{
    // GM_COMPATIBLE EXTTEXTOUTW, scales 0.1% apart, font width 0, no DX array
    Primitive2DSequence aSequence
        = parseEmf(u"/emfio/qa/cppunit/emf/data/TestExtTextOutAlmostEqualScales.emf");
    CPPUNIT_ASSERT_EQUAL(sal_Int32(1), aSequence.getLength());
    drawinglayer::Primitive2dXmlDump dumper;
    xmlDocUniquePtr pDocument = dumper.dumpAndParse(Primitive2DContainer(aSequence));
    CPPUNIT_ASSERT(pDocument);

    assertXPath(pDocument, aXPathPrefix + "textsimpleportion", "height", u"389");
    // Without the fix in place, this test would have failed with the win VCL plugin:
    // - Expected: 389
    // - Actual  : 672.537777777778
    assertXPathDoubleValue(pDocument, aXPathPrefix + "textsimpleportion", "width", 389.0, 1.0);
}

CPPUNIT_TEST_FIXTURE(Test, testUnderlineTransparentBackground)
{
    // EMF with SETBKMODE=TRANSPARENT, SETBKCOLOR=black, underlined font, and EXTTEXTOUTW "TEST".
    // The font's fill color must be COL_TRANSPARENT when BkMode is TRANSPARENT.
    // Before the fix, the fill color was unconditionally set to maBkColor (black),
    // causing VCL's underline rendering to draw an opaque background.
    OUString aUrl = m_directories.getURLFromSrc(
        u"/emfio/qa/cppunit/emf/data/TestUnderlineTransparentBackground.emf");
    SvFileStream aFileStream(aUrl, StreamMode::READ);
    GDIMetaFile aGDIMetaFile;
    ReadWindowMetafile(aFileStream, aGDIMetaFile);

    xmlDocUniquePtr pDoc = dumpAndParse(aGDIMetaFile);
    CPPUNIT_ASSERT(pDoc);

    // The font must have fillcolor="#ffffff" (COL_TRANSPARENT), not "#000000" (maBkColor).
    assertXPath(pDoc, "/metafile/push[2]/font", "fillcolor", u"#ffffff");
    assertXPathContent(pDoc, "/metafile/push[2]/textarray/text", u"TEST");
}

CPPUNIT_TEST_FIXTURE(Test, testNegativeWinOrg)
{
    Primitive2DSequence aSequence = parseEmf(u"/emfio/qa/cppunit/emf/data/TestNegativeWinOrg.emf");
    CPPUNIT_ASSERT_EQUAL(1, static_cast<int>(aSequence.getLength()));
    drawinglayer::Primitive2dXmlDump dumper;
    xmlDocUniquePtr pDocument = dumper.dumpAndParse(Primitive2DContainer(aSequence));
    CPPUNIT_ASSERT(pDocument);

    // The crop box (EMR_EXTSELECTCLIPRGN) would not factor in WinOrg coordinates
    // and be lower and more to the right than it actually is which would cut the
    // text in the emf above in half.
    assertXPath(pDocument, aXPathPrefix + "mask/group[1]/mask/polypolygon", 1);
    assertXPath(pDocument, aXPathPrefix + "mask/group[1]/mask/polypolygon", "minx", u"0");
    assertXPath(pDocument, aXPathPrefix + "mask/group[1]/mask/polypolygon", "miny", u"272");
    assertXPath(pDocument, aXPathPrefix + "mask/group[1]/mask/polypolygon", "maxx", u"6800");
    assertXPath(pDocument, aXPathPrefix + "mask/group[1]/mask/polypolygon", "maxy", u"644");
}

CPPUNIT_TEST_FIXTURE(Test, testBitBltStretchBltWMF)
{
    // tdf#55058 tdf#142722 WMF records: BITBLT, STRETCHBLT.
    Primitive2DSequence aSequence
        = parseEmf(u"/emfio/qa/cppunit/wmf/data/TestBitBltStretchBlt.wmf");
    CPPUNIT_ASSERT_EQUAL(1, static_cast<int>(aSequence.getLength()));
    drawinglayer::Primitive2dXmlDump dumper;
    xmlDocUniquePtr pDocument = dumper.dumpAndParse(Primitive2DContainer(aSequence));
    CPPUNIT_ASSERT(pDocument);

    assertXPath(pDocument, aXPathPrefix + "mask/bitmap", 2);
    assertXPath(pDocument, aXPathPrefix + "mask/bitmap[1]", "xy11", u"508");
    assertXPath(pDocument, aXPathPrefix + "mask/bitmap[1]", "xy12", u"0");
    assertXPath(pDocument, aXPathPrefix + "mask/bitmap[1]", "xy13", u"0");
    assertXPath(pDocument, aXPathPrefix + "mask/bitmap[1]", "xy21", u"0");
    assertXPath(pDocument, aXPathPrefix + "mask/bitmap[1]", "xy22", u"508");
    assertXPath(pDocument, aXPathPrefix + "mask/bitmap[1]", "xy23", u"406");
    assertXPath(pDocument, aXPathPrefix + "mask/bitmap[1]", "height", u"10");
    assertXPath(pDocument, aXPathPrefix + "mask/bitmap[1]", "width", u"10");
    assertXPath(pDocument, aXPathPrefix + "mask/bitmap[1]/data", 10);
    assertXPath(pDocument, aXPathPrefix + "mask/bitmap[1]/data[1]", "row",
                u"000000,000000,000000,000000,000000,000000,000000,000000,000000,000000");
    assertXPath(pDocument, aXPathPrefix + "mask/bitmap[1]/data[4]", "row",
                u"000000,ffffff,000000,ffffff,000000,ffffff,000000,ffffff,000000,ffffff");
    assertXPath(pDocument, aXPathPrefix + "mask/bitmap[1]/data[5]", "row",
                u"ffffff,000000,ffffff,ffffff,000000,000000,000000,ffffff,ffffff,000000");

    assertXPath(pDocument, aXPathPrefix + "mask/bitmap[2]", "xy11", u"1524");
    assertXPath(pDocument, aXPathPrefix + "mask/bitmap[2]", "xy12", u"0");
    assertXPath(pDocument, aXPathPrefix + "mask/bitmap[2]", "xy13", u"813");
    assertXPath(pDocument, aXPathPrefix + "mask/bitmap[2]", "xy21", u"0");
    assertXPath(pDocument, aXPathPrefix + "mask/bitmap[2]", "xy22", u"1016");
    assertXPath(pDocument, aXPathPrefix + "mask/bitmap[2]", "xy23", u"0");
    assertXPath(pDocument, aXPathPrefix + "mask/bitmap[2]", "height", u"10");
    assertXPath(pDocument, aXPathPrefix + "mask/bitmap[2]", "width", u"10");
    assertXPath(pDocument, aXPathPrefix + "mask/bitmap[2]/data", 10);
    assertXPath(pDocument, aXPathPrefix + "mask/bitmap[2]/data[1]", "row",
                u"000000,00001b,000037,000054,000071,00008d,0000aa,0000c6,0000e2,0000ff");
    assertXPath(pDocument, aXPathPrefix + "mask/bitmap[2]/data[5]", "row",
                u"720000,721d1d,723838,725555,727272,72728d,56728d,39738c,1d728d,00728d");
}

CPPUNIT_TEST_FIXTURE(Test, testExtTextOutOpaqueAndClipWMF)
{
    // tdf#53004 WMF records: SETBKCOLOR, SELECTOBJECT, EXTTEXTOUT, CREATEBRUSHINDIRECT.
    Primitive2DSequence aSequence
        = parseEmf(u"/emfio/qa/cppunit/wmf/data/TestExtTextOutOpaqueAndClip.wmf");
    CPPUNIT_ASSERT_EQUAL(1, static_cast<int>(aSequence.getLength()));
    drawinglayer::Primitive2dXmlDump dumper;
    xmlDocUniquePtr pDocument = dumper.dumpAndParse(Primitive2DContainer(aSequence));
    CPPUNIT_ASSERT(pDocument);

    // On some operating systems (Linux on LO Jenkins CI), the `/mask/` string is not added to XPath
    // As a result tests are failing. On my Ubuntu 20.04 the `/mask/` string was added

    OString aPrefix = aXPathPrefix;
    if (countXPathNodes(pDocument, aXPathPrefix + "mask"))
        aPrefix += "mask/";

    // These values come from the fix for tdf#88163
    assertXPath(pDocument, aPrefix + "polypolygoncolor", 5);
    assertXPath(pDocument, aPrefix + "polypolygoncolor[1]/polypolygon", "path",
                u"m7257 1836h320v3628h-320z");
    assertXPath(pDocument, aPrefix + "polypolygoncolor[1]", "color", u"#ff0000");

    assertXPath(pDocument, aPrefix + "polypolygoncolor[2]/polypolygon", "path",
                u"m7257 5976h320v321h-320z");
    assertXPath(pDocument, aPrefix + "polypolygoncolor[2]", "color", u"#00ff00");

    assertXPath(pDocument, aPrefix + "polypolygoncolor[3]/polypolygon", "path",
                u"m10203 5976h320v321h-320z");
    assertXPath(pDocument, aPrefix + "polypolygoncolor[3]", "color", u"#8080ff");

    assertXPath(pDocument, aPrefix + "group", 5);
    assertXPath(pDocument, aPrefix + "group[1]/polypolygoncolor", "color", u"#00ff00");
    assertXPath(pDocument, aPrefix + "group[1]/textsimpleportion", "text", u"ABCD");
    assertXPath(pDocument, aPrefix + "group[1]/textsimpleportion", "fontcolor", u"#000000");

    assertXPath(pDocument, aPrefix + "group[2]/polypolygoncolor", "color", u"#8080ff");
    assertXPath(pDocument, aPrefix + "group[2]/textsimpleportion", "text", u"MMMM");
    assertXPath(pDocument, aPrefix + "group[2]/textsimpleportion", "fontcolor", u"#000000");

    assertXPath(pDocument, aPrefix + "group[3]/mask/group/polypolygoncolor", "color", u"#ff8000");
    assertXPath(pDocument, aPrefix + "group[3]/mask/group/polypolygoncolor/polypolygon", "path",
                u"m1067 1067h1317.12890625v473h-1317.12890625z");
    assertXPath(pDocument, aPrefix + "group[3]/mask/group/textsimpleportion", "text", u"OOOO");
    assertXPath(pDocument, aPrefix + "group[3]/mask/group/textsimpleportion", "fontcolor",
                u"#000000");
}

CPPUNIT_TEST_FIXTURE(Test, testPaletteWMF)
{
    // WMF import with records: CREATEPALETTE, SELECTOBJECT, CREATEPENINDIRECT, CREATEBRUSHINDIRECT, ELLIPSE.
    Primitive2DSequence aSequence = parseEmf(u"/emfio/qa/cppunit/wmf/data/TestPalette.wmf");
    CPPUNIT_ASSERT_EQUAL(1, static_cast<int>(aSequence.getLength()));
    drawinglayer::Primitive2dXmlDump dumper;
    xmlDocUniquePtr pDocument = dumper.dumpAndParse(Primitive2DContainer(aSequence));
    CPPUNIT_ASSERT(pDocument);

    assertXPath(pDocument, aXPathPrefix + "mask/polypolygoncolor", 2);
    assertXPath(pDocument, aXPathPrefix + "mask/polypolygoncolor[1]/polypolygon", "path",
                u"m0 0h3015v3015h-3015z");
    assertXPath(pDocument, aXPathPrefix + "mask/polypolygoncolor[1]", "color", u"#ffff00");

    assertXPath(pDocument, aXPathPrefix + "mask/polypolygoncolor[2]/polypolygon", "path",
                u"m2222 2222h2698v2698h-2698z");
    assertXPath(pDocument, aXPathPrefix + "mask/polypolygoncolor[2]", "color", u"#0080ff");

    assertXPath(pDocument, aXPathPrefix + "mask/polygonstroke", 2);
    assertXPathContent(pDocument, aXPathPrefix + "mask/polygonstroke[1]/polygon",
                       u"0,0 3015,0 3015,3015 0,3015");
    assertXPath(pDocument, aXPathPrefix + "mask/polygonstroke[1]/line", "color", u"#ff0000");
    assertXPath(pDocument, aXPathPrefix + "mask/polygonstroke[1]/line", "width", u"132");

    assertXPathContent(pDocument, aXPathPrefix + "mask/polygonstroke[2]/polygon",
                       u"2222,2222 4920,2222 4920,4920 2222,4920");
    assertXPath(pDocument, aXPathPrefix + "mask/polygonstroke[2]/line", "color", u"#ff0000");
    assertXPath(pDocument, aXPathPrefix + "mask/polygonstroke[2]/line", "width", u"132");
}

CPPUNIT_TEST_FIXTURE(Test, testRestoreDCWMF)
{
    // WMF records: RESTOREDC, SAVEDC, CREATEBRUSHINDIRECT, RECTANGLE.
    Primitive2DSequence aSequence = parseEmf(u"/emfio/qa/cppunit/wmf/data/TestRestoreDC.wmf");
    CPPUNIT_ASSERT_EQUAL(1, static_cast<int>(aSequence.getLength()));
    drawinglayer::Primitive2dXmlDump dumper;
    xmlDocUniquePtr pDocument = dumper.dumpAndParse(Primitive2DContainer(aSequence));
    CPPUNIT_ASSERT(pDocument);

    assertXPath(pDocument, aXPathPrefix + "polypolygoncolor", 3);
    assertXPath(pDocument, aXPathPrefix + "polypolygoncolor[1]", "color", u"#0000ff");
    assertXPath(pDocument, aXPathPrefix + "polypolygoncolor[1]/polypolygon", "path",
                u"m238 2884h1640v1110h-1640z");
    assertXPath(pDocument, aXPathPrefix + "polygonhairline[1]", "color", u"#000000");
    assertXPathContent(pDocument, aXPathPrefix + "polygonhairline[1]/polygon",
                       u"238,2884 1878,2884 1878,3994 238,3994");

    assertXPath(pDocument, aXPathPrefix + "polypolygoncolor[2]", "color", u"#ff0000");
    assertXPath(pDocument, aXPathPrefix + "polypolygoncolor[2]/polypolygon", "path",
                u"m238 238h1640v1110h-1640z");
    assertXPath(pDocument, aXPathPrefix + "polygonhairline[2]", "color", u"#000000");

    assertXPath(pDocument, aXPathPrefix + "polypolygoncolor[3]", "color", u"#ff0000");
    assertXPath(pDocument, aXPathPrefix + "polypolygoncolor[3]/polypolygon", "path",
                u"m238 5530h1640v1110h-1640z");
    assertXPath(pDocument, aXPathPrefix + "polygonhairline[3]", "color", u"#000000");
}

CPPUNIT_TEST_FIXTURE(Test, testRoundrectWMF)
{
    // WMF records: ROUNDRECT, SETBKCOLOR, CREATEBRUSHINDIRECT
    Primitive2DSequence aSequence = parseEmf(u"/emfio/qa/cppunit/wmf/data/TestRoundRect.wmf");
    CPPUNIT_ASSERT_EQUAL(1, static_cast<int>(aSequence.getLength()));
    drawinglayer::Primitive2dXmlDump dumper;
    xmlDocUniquePtr pDocument = dumper.dumpAndParse(Primitive2DContainer(aSequence));
    CPPUNIT_ASSERT(pDocument);

    assertXPath(pDocument, aXPathPrefix + "polypolygoncolor", "color", u"#ffffff");

    assertXPathContent(pDocument, aXPathPrefix + "polygonstroke/polygon",
                       u"318,659 572,318 2604,318 2858,659 2858,1667 2604,2008 572,2008 318,1667");
    assertXPath(pDocument, aXPathPrefix + "polygonstroke/line", "color", u"#000000");
    assertXPath(pDocument, aXPathPrefix + "polygonstroke/line", "width", u"143");
}

CPPUNIT_TEST_FIXTURE(Test, testStretchDIBWMF)
{
    // WMF records: STRETCHDIB
    Primitive2DSequence aSequence = parseEmf(u"/emfio/qa/cppunit/wmf/data/TestStretchDIB.wmf");
    CPPUNIT_ASSERT_EQUAL(1, static_cast<int>(aSequence.getLength()));
    drawinglayer::Primitive2dXmlDump dumper;
    xmlDocUniquePtr pDocument = dumper.dumpAndParse(Primitive2DContainer(aSequence));
    CPPUNIT_ASSERT(pDocument);

    assertXPath(pDocument, aXPathPrefix + "mask/bitmap", "xy11", u"12065");
    assertXPath(pDocument, aXPathPrefix + "mask/bitmap", "xy12", u"0");
    assertXPath(pDocument, aXPathPrefix + "mask/bitmap", "xy13", u"0");
    assertXPath(pDocument, aXPathPrefix + "mask/bitmap", "xy21", u"0");
    assertXPath(pDocument, aXPathPrefix + "mask/bitmap", "xy22", u"12065");
    assertXPath(pDocument, aXPathPrefix + "mask/bitmap", "xy23", u"0");

    assertXPath(pDocument, aXPathPrefix + "mask/bitmap", "height", u"10");
    assertXPath(pDocument, aXPathPrefix + "mask/bitmap", "width", u"10");
    assertXPath(pDocument, aXPathPrefix + "mask/bitmap/data", 10);
    assertXPath(pDocument, aXPathPrefix + "/mask/bitmap/data[1]", "row",
                u"000000,00001c,000038,000055,000071,00008d,0000aa,0000c6,0000e2,0000ff");
    assertXPath(pDocument, aXPathPrefix + "/mask/bitmap/data[5]", "row",
                u"720000,721c1c,723838,725555,727171,72728d,55728d,39728d,1d728d,00728d");
}

CPPUNIT_TEST_FIXTURE(Test, testMoveToLineToWMF)
{
    // tdf#89331 WMF records: MOTETO, LINETO, CREATEPENINDIRECT.
    Primitive2DSequence aSequence = parseEmf(u"/emfio/qa/cppunit/wmf/data/TestLineTo.wmf");
    CPPUNIT_ASSERT_EQUAL(1, static_cast<int>(aSequence.getLength()));
    drawinglayer::Primitive2dXmlDump dumper;
    xmlDocUniquePtr pDocument = dumper.dumpAndParse(Primitive2DContainer(aSequence));
    CPPUNIT_ASSERT(pDocument);

    assertXPathContent(pDocument, aXPathPrefix + "polygonstroke/polygon",
                       u"5856,3586 7167,621 8625,3586");
    assertXPath(pDocument, aXPathPrefix + "polygonstroke/line", "color", u"#800000");
    assertXPath(pDocument, aXPathPrefix + "polygonstroke/line", "width", u"310");
    assertXPath(pDocument, aXPathPrefix + "polygonstroke/line", "linejoin", u"Bevel");
    assertXPath(pDocument, aXPathPrefix + "polygonstroke/line", "linecap", u"ROUND");
}

CPPUNIT_TEST_FIXTURE(Test, testPolyLineWidth)
{
    // EMF import with records: CREATEPEN, ROUNDRECT.
    Primitive2DSequence aSequence = parseEmf(u"/emfio/qa/cppunit/emf/data/TestPolyLineWidth.emf");
    CPPUNIT_ASSERT_EQUAL(1, static_cast<int>(aSequence.getLength()));
    drawinglayer::Primitive2dXmlDump dumper;
    xmlDocUniquePtr pDocument = dumper.dumpAndParse(Primitive2DContainer(aSequence));
    CPPUNIT_ASSERT(pDocument);

    assertXPath(pDocument, aXPathPrefix + "polypolygoncolor/polypolygon", "path",
                u"m530 529 1236-176-707 352z");
    assertXPath(pDocument, aXPathPrefix + "polypolygoncolor", "color", u"#ffff00");

    assertXPathContent(pDocument, aXPathPrefix + "polygonstroke/polygon",
                       u"530,529 530,529 1766,353 1059,705");
    assertXPath(pDocument, aXPathPrefix + "polygonstroke/line", "color", u"#000000");
    assertXPath(pDocument, aXPathPrefix + "polygonstroke/line", "width", u"71");
}

CPPUNIT_TEST_FIXTURE(Test, testRestoreDC)
{
    // EMF records: SAVEDC, RESTOREDC, POLYGON16, MODIFYWORLDTRANSFORM
    Primitive2DSequence aSequence = parseEmf(u"/emfio/qa/cppunit/emf/data/TestRestoreDC.emf");
    CPPUNIT_ASSERT_EQUAL(1, static_cast<int>(aSequence.getLength()));
    drawinglayer::Primitive2dXmlDump dumper;
    xmlDocUniquePtr pDocument = dumper.dumpAndParse(Primitive2DContainer(aSequence));
    CPPUNIT_ASSERT(pDocument);

    assertXPath(pDocument, aXPathPrefix + "polypolygoncolor", "color", u"#ff0000");
    assertXPath(pDocument, aXPathPrefix + "polypolygoncolor/polypolygon", "path",
                u"m1148 4354v1481h4943v-1481z");
    assertXPath(pDocument, aXPathPrefix + "polygonhairline", "color", u"#000000");
    assertXPathContent(pDocument, aXPathPrefix + "polygonhairline/polygon",
                       u"1148,4354 1148,5835 6091,5835 6091,4354");
}

CPPUNIT_TEST_FIXTURE(Test, testRoundRect)
{
    // EMF import with records: CREATEPEN, ROUNDRECT.
    Primitive2DSequence aSequence = parseEmf(u"/emfio/qa/cppunit/emf/data/TestRoundRect.emf");
    CPPUNIT_ASSERT_EQUAL(1, static_cast<int>(aSequence.getLength()));
    drawinglayer::Primitive2dXmlDump dumper;
    xmlDocUniquePtr pDocument = dumper.dumpAndParse(Primitive2DContainer(aSequence));
    CPPUNIT_ASSERT(pDocument);

    assertXPath(pDocument, aXPathPrefix + "polypolygoncolor", 2);
    assertXPath(pDocument, aXPathPrefix + "polypolygoncolor[1]/polypolygon", "path",
                u"m100 100h4000v2000h-4000z");
    assertXPath(pDocument, aXPathPrefix + "polypolygoncolor[1]", "color", u"#ffffff");

    assertXPath(pDocument, aXPathPrefix + "polygonstroke", 2);
    assertXPathContent(pDocument, aXPathPrefix + "polygonstroke[1]/polygon",
                       u"100,100 4100,100 4100,2100 100,2100");
    assertXPath(pDocument, aXPathPrefix + "polygonstroke[1]/line", "color", u"#ff0000");

    assertXPath(
        pDocument, aXPathPrefix + "polypolygoncolor[2]/polypolygon", "path",
        u"m100 2450c0-120 190-250 350-250h3290c150 0 350 130 350 250v1490c0 110-200 250-350 "
        u"250h-3290c-160 0-350-140-350-250z");
    assertXPath(pDocument, aXPathPrefix + "polypolygoncolor[2]", "color", u"#ffffff");

    assertXPathContent(
        pDocument, aXPathPrefix + "polygonstroke[2]/polygon",
        u"100,2450 450,2200 3740,2200 4090,2450 4090,3940 3740,4190 450,4190 100,3940");
    assertXPath(pDocument, aXPathPrefix + "polygonstroke[2]/line", "color", u"#ff0000");
}

CPPUNIT_TEST_FIXTURE(Test, testExtSelectClipRgnCopy)
{
    // EMR_EXTSELECTCLIPRGN with iMode = RGN_COPY (5) and a non-empty
    // RegionData must replace the clip with the given region. The test
    // file draws a (0,0)-(200,200) rectangle but first sets the clip to
    // (50,50)-(150,150); the imported metafile must therefore wrap the
    // rectangle in a clip-region mask matching the requested rectangle.
    Primitive2DSequence aSequence
        = parseEmf(u"/emfio/qa/cppunit/emf/data/TestExtSelectClipRgnCopy.emf");
    CPPUNIT_ASSERT_EQUAL(1, static_cast<int>(aSequence.getLength()));
    drawinglayer::Primitive2dXmlDump dumper;
    xmlDocUniquePtr pDocument = dumper.dumpAndParse(Primitive2DContainer(aSequence));
    CPPUNIT_ASSERT(pDocument);

    assertXPath(pDocument, aXPathPrefix + "group/mask/polypolygon", 1);
    assertXPath(pDocument, aXPathPrefix + "group/mask/polypolygon", "minx", u"1600");
    assertXPath(pDocument, aXPathPrefix + "group/mask/polypolygon", "miny", u"1600");
    assertXPath(pDocument, aXPathPrefix + "group/mask/polypolygon", "maxx", u"4800");
    assertXPath(pDocument, aXPathPrefix + "group/mask/polypolygon", "maxy", u"4800");
}

CPPUNIT_TEST_FIXTURE(Test, testCreatePen)
{
    // Check import of EMF image with records: RESTOREDC, SAVEDC, MOVETOEX, LINETO, POLYLINE16, EXTTEXTOUTW with DxBuffer
    // The CREATEPEN record is used with PS_COSMETIC line style, which sometimes will be displayed as solid hairline
    Primitive2DSequence aSequence = parseEmf(u"/emfio/qa/cppunit/emf/data/TestCreatePen.emf");
    CPPUNIT_ASSERT_EQUAL(1, static_cast<int>(aSequence.getLength()));
    drawinglayer::Primitive2dXmlDump dumper;
    xmlDocUniquePtr pDocument = dumper.dumpAndParse(Primitive2DContainer(aSequence));
    CPPUNIT_ASSERT(pDocument);

    assertXPath(pDocument, aXPathPrefix + "mask/polypolygon", "path", u"m0 0h31250v18192h-31250z");

    assertXPath(pDocument, aXPathPrefix + "mask//polygonstroke", 748);
    assertXPathContent(pDocument, aXPathPrefix + "mask/polygonstroke[1]/polygon",
                       u"27875,16523 27875,1453");
    assertXPath(pDocument, aXPathPrefix + "mask/polygonstroke[1]/line", "color", u"#ff0000");
    assertXPath(pDocument, aXPathPrefix + "mask/polygonstroke[1]/line", "width", u"6");

    assertXPathContent(pDocument, aXPathPrefix + "mask/polygonstroke[2]/polygon",
                       u"27975,16453 27875,16453");
    assertXPath(pDocument, aXPathPrefix + "mask/polygonstroke[2]/line", "color", u"#ff0000");
    assertXPath(pDocument, aXPathPrefix + "mask/polygonstroke[2]/line", "width", u"6");

    assertXPathContent(pDocument, aXPathPrefix + "mask/polygonstroke[3]/polygon",
                       u"27925,16078 27875,16078");
    assertXPath(pDocument, aXPathPrefix + "mask/polygonstroke[3]/line", "color", u"#ff0000");
    assertXPath(pDocument, aXPathPrefix + "mask/polygonstroke[3]/line", "width", u"6");

    assertXPath(pDocument, aXPathPrefix + "mask//polygonhairline", 10);

    assertXPath(pDocument, aXPathPrefix + "mask//textsimpleportion", 69);
    assertXPath(pDocument, aXPathPrefix + "mask/textsimpleportion[1]", "height", u"374");
    assertXPathDoubleValue(pDocument, aXPathPrefix + "mask/textsimpleportion[1]", "width", 310.0,
                           2.0);
    assertXPath(pDocument, aXPathPrefix + "mask/textsimpleportion[1]", "x", u"28124");
    assertXPath(pDocument, aXPathPrefix + "mask/textsimpleportion[1]", "y", u"16581");
    assertXPath(pDocument, aXPathPrefix + "mask/textsimpleportion[1]", "text", u"0.0");
    assertXPath(pDocument, aXPathPrefix + "mask/textsimpleportion[1]", "fontcolor", u"#000000");

    assertXPath(pDocument, aXPathPrefix + "mask/textsimpleportion[10]", "height", u"266");
    assertXPathDoubleValue(pDocument, aXPathPrefix + "mask/textsimpleportion[10]", "width", 220.0,
                           1.0);
    assertXPath(pDocument, aXPathPrefix + "mask/textsimpleportion[10]", "x", u"28000");
    assertXPath(pDocument, aXPathPrefix + "mask/textsimpleportion[10]", "y", u"428");
    assertXPath(pDocument, aXPathPrefix + "mask/textsimpleportion[10]", "text", u"-6");
    assertXPath(pDocument, aXPathPrefix + "mask/textsimpleportion[10]", "fontcolor", u"#000000");

    assertXPath(pDocument, aXPathPrefix + "mask//pointarray", 8);
    assertXPath(pDocument, aXPathPrefix + "mask//pointarray[1]", "color", u"#008000");
    assertXPath(pDocument, aXPathPrefix + "mask//pointarray[1]/point", "x", u"25844");
    assertXPath(pDocument, aXPathPrefix + "mask//pointarray[1]/point", "y", u"8918");
}

#if !defined(MACOSX)
CPPUNIT_TEST_FIXTURE(Test, testPdfInEmfVersion0)
{
    // tdf#167641 EMF with EMR_COMMENT_MULTIFORMATS carrying a PDF, where the
    // EmrFormat.Version field is 0 (as written by current MS Office) and the
    // OutputRect is empty (0,0,0,0). [MS-EMF] 2.3.3.4.2 says Version must be
    // ignored unless Signature == EPS_SIGNATURE; an empty OutputRect must fall
    // back to the EMF's logical bounds. Without the fix, the embedded PDF was
    // not rendered at all.
    if (!vcl::pdf::PDFiumLibrary::get())
    {
        return;
    }

    Primitive2DSequence aSequence
        = parseEmf(u"/emfio/qa/cppunit/emf/data/TestPdfInEmfVersion0.emf");
    CPPUNIT_ASSERT_EQUAL(1, static_cast<int>(aSequence.getLength()));
    drawinglayer::Primitive2dXmlDump dumper;
    xmlDocUniquePtr pDocument = dumper.dumpAndParse(Primitive2DContainer(aSequence));
    CPPUNIT_ASSERT(pDocument);

    // Without the fix the metafile was empty (no bitmap was drawn).
    assertXPath(pDocument, "//bitmap"_ostr, 1);
}
#endif

CPPUNIT_TEST_FIXTURE(Test, testPdfInEmf)
{
    if (!vcl::pdf::PDFiumLibrary::get())
    {
        return;
    }

    // Load a PPTX file, which has a shape, with a bitmap fill, which is an EMF, containing a PDF.
    loadFromFile(u"pdf-in-emf.pptx");

    // Get the EMF.
    uno::Reference<drawing::XDrawPagesSupplier> xDrawPagesSupplier(mxComponent, uno::UNO_QUERY);
    uno::Reference<drawing::XDrawPage> xDrawPage(xDrawPagesSupplier->getDrawPages()->getByIndex(0),
                                                 uno::UNO_QUERY);
    uno::Reference<beans::XPropertySet> xShape(xDrawPage->getByIndex(0), uno::UNO_QUERY);
    uno::Reference<graphic::XGraphic> xGraphic;
    xShape->getPropertyValue(u"FillBitmap"_ustr) >>= xGraphic;
    Graphic aGraphic(xGraphic);

    // Check the size hint of the EMF, which influences the bitmap generated from the PDF.
    const std::shared_ptr<VectorGraphicData>& pVectorGraphicData = aGraphic.getVectorGraphicData();

    // Without the accompanying fix in place, this test would have failed with:
    // - Expected: 14321
    // - Actual  : 0
    // i.e. there was no size hint, the shape with 14cm height had a bitmap-from-PDF fill, the PDF
    // height was only 5cm, so it looked blurry.
    // Tolerance was added later based on results on different systems.
    CPPUNIT_ASSERT_LESSEQUAL(1.0, abs(14321.0 - pVectorGraphicData->getSizeHint().getY()));

    // Without the accompanying fix in place, this test would have failed with:
    // - Expected: 0
    // - Actual  : 255
    // i.e. the pixel in the center was entirely opaque, while it should be transparent.
    Bitmap aBitmap = aGraphic.GetBitmap();
    Size size = aBitmap.GetSizePixel();
    CPPUNIT_ASSERT_EQUAL(static_cast<sal_uInt8>(0),
                         aBitmap.GetPixelColor(size.Width() / 2, size.Height() / 2).GetAlpha());
}

CPPUNIT_TEST_FIXTURE(Test, testAlignRtlReading)
{
    // EMF file with the TA_RTLREADING alignment flag
    Primitive2DSequence aSequence = parseEmf(u"/emfio/qa/cppunit/emf/data/TestAlignRtlReading.emf");
    CPPUNIT_ASSERT_EQUAL(1, static_cast<int>(aSequence.getLength()));
    drawinglayer::Primitive2dXmlDump dumper;
    xmlDocUniquePtr pDocument = dumper.dumpAndParse(Primitive2DContainer(aSequence));
    CPPUNIT_ASSERT(pDocument);

    assertXPath(pDocument, aXPathPrefix + "mask/textsimpleportion", 4);
    assertXPath(pDocument, aXPathPrefix + "mask/textsimpleportion[1]", "rtl", u"true");
    assertXPathNoAttribute(pDocument, aXPathPrefix + "mask/textsimpleportion[2]", "rtl");
    assertXPath(pDocument, aXPathPrefix + "mask/textsimpleportion[3]", "rtl", u"true");
}

CPPUNIT_TEST_FIXTURE(Test, testSmallTextOut)
{
    // EMR_SMALLTEXTOUT with Unicode text (no ETO_SMALL_CHARS), ETO_NO_RECT.
    // Verifies the text "SmallTextOut" is correctly imported.
    OUString aUrl = m_directories.getURLFromSrc(u"/emfio/qa/cppunit/emf/data/TestSmallTextOut.emf");
    SvFileStream aFileStream(aUrl, StreamMode::READ);
    GDIMetaFile aGDIMetaFile;
    ReadWindowMetafile(aFileStream, aGDIMetaFile);

    xmlDocUniquePtr pDoc = dumpAndParse(aGDIMetaFile);
    CPPUNIT_ASSERT(pDoc);

    assertXPathContent(pDoc, "/metafile/push[2]/textarray/text", u"SmallTextOut");
}

CPPUNIT_TEST_FIXTURE(Test, testSmallTextOutAnsi)
{
    // EMR_SMALLTEXTOUT with ETO_SMALL_CHARS (8-bit text) and bounds rectangle.
    OUString aUrl
        = m_directories.getURLFromSrc(u"/emfio/qa/cppunit/emf/data/TestSmallTextOutAnsi.emf");
    SvFileStream aFileStream(aUrl, StreamMode::READ);
    GDIMetaFile aGDIMetaFile;
    ReadWindowMetafile(aFileStream, aGDIMetaFile);

    xmlDocUniquePtr pDoc = dumpAndParse(aGDIMetaFile);
    CPPUNIT_ASSERT(pDoc);

    assertXPathContent(pDoc, "/metafile/push[2]/textarray/text", u"AnsiSmall");
}

CPPUNIT_TEST_FIXTURE(Test, testExcludeClipRect)
{
    // EMR_EXCLUDECLIPRECT punches a hole in the clip region.
    // The EMF sets clip to (0,0)-(1000,1000), then excludes (200,200)-(800,800),
    // then fills the whole area with red — only the frame outside the hole is visible.
    Primitive2DSequence aSequence = parseEmf(u"/emfio/qa/cppunit/emf/data/TestExcludeClipRect.emf");
    CPPUNIT_ASSERT_EQUAL(1, static_cast<int>(aSequence.getLength()));
    drawinglayer::Primitive2dXmlDump dumper;
    xmlDocUniquePtr pDocument = dumper.dumpAndParse(Primitive2DContainer(aSequence));
    CPPUNIT_ASSERT(pDocument);

    // The clip mask polypolygon has two sub-polygons: the excluded inner rect
    // and the outer clip rect, forming a frame-shaped clip region.
    assertXPath(pDocument, aXPathPrefix + "group/mask/polypolygon", "path",
                u"m1323 1319v2613h2619v-2613zm-1323-1319h5265v5251h-5265z");

    // The red fill covers the whole area, but is clipped by the mask above.
    assertXPath(pDocument, aXPathPrefix + "group/mask/polypolygoncolor", "color", u"#ff0000");
}

CPPUNIT_TEST_FIXTURE(Test, testEmfPlusFillClosedCurveWinding)
{
    // EMF+ EmfPlusFillClosedCurve record with the Winding flag (0x2000) set,
    // tracing a self-intersecting pentagram (5 vertices in every-other-corner
    // order, tension 0). With WINDING the inner pentagon is part of the fill;
    // with ALTERNATE it would be a hole. The geometry is converted at parse
    // time so even-odd rendering of the resulting polypolygon fills the
    // entire star including the centre.
    Primitive2DSequence aSequence
        = parseEmf(u"/emfio/qa/cppunit/emf/data/TestEmfPlusFillClosedCurveWinding.emf");
    CPPUNIT_ASSERT_EQUAL(1, static_cast<int>(aSequence.getLength()));
    drawinglayer::Primitive2dXmlDump dumper;
    xmlDocUniquePtr pDocument = dumper.dumpAndParse(Primitive2DContainer(aSequence));
    CPPUNIT_ASSERT(pDocument);

    // Single fill primitive in red, with the self-intersecting input
    // collapsed to one polygon (the outer boundary of the filled star).
    assertXPath(pDocument, aXPathPrefix + "polypolygoncolor", "color", u"#ff0000");
    assertXPath(pDocument, aXPathPrefix + "polypolygoncolor/polypolygon/polygon", 1);
}

CPPUNIT_TEST_FIXTURE(Test, testPolyFillModeWinding)
{
    // EMR_SETPOLYFILLMODE sets WINDING mode, then draws a self-intersecting
    // pentagram (5-pointed star) filled with red. With WINDING the entire
    // star including the center is filled; with ALTERNATE the center pentagon
    // would be a hole. The geometry is converted by CreateWindingFillPolyPolygon()
    // so that even-odd rendering fills the star completely.
    Primitive2DSequence aSequence
        = parseEmf(u"/emfio/qa/cppunit/emf/data/TestPolyFillModeWinding.emf");
    CPPUNIT_ASSERT_EQUAL(1, static_cast<int>(aSequence.getLength()));
    drawinglayer::Primitive2dXmlDump dumper;
    xmlDocUniquePtr pDocument = dumper.dumpAndParse(Primitive2DContainer(aSequence));
    CPPUNIT_ASSERT(pDocument);

    // The pentagram is filled with red. The self-intersecting polygon is
    // resolved into a non-self-intersecting outer boundary via union of
    // sub-regions, so even-odd fill covers the entire star including the center.
    assertXPath(pDocument, aXPathPrefix + "polypolygoncolor", "color", u"#ff0000");
    assertXPath(pDocument, aXPathPrefix + "polypolygoncolor/polypolygon/polygon", 1);

    // The stroke preserves the original 5-vertex star shape.
    assertXPath(pDocument, aXPathPrefix + "polygonhairline", 1);
    assertXPathContent(pDocument, aXPathPrefix + "polygonhairline/polygon",
                       u"2646,264 4048,4565 370,1900 4921,1900 1244,4565");
}

CPPUNIT_TEST_FIXTURE(Test, testHatchedBrush)
{
    // EMR_CREATEBRUSHINDIRECT with BS_HATCHED (HS_DIAGCROSS, red hatch color)
    // draws a hatched rectangle.  The MetaHatchAction should produce a
    // mask primitive wrapping a FillHatchPrimitive2D in the drawinglayer output.
    Primitive2DSequence aSequence = parseEmf(u"/emfio/qa/cppunit/emf/data/TestHatchedBrush.emf");
    CPPUNIT_ASSERT_EQUAL(1, static_cast<int>(aSequence.getLength()));
    drawinglayer::Primitive2dXmlDump dumper;
    xmlDocUniquePtr pDocument = dumper.dumpAndParse(Primitive2DContainer(aSequence));
    CPPUNIT_ASSERT(pDocument);

    // The polygon is filled (polypolygoncolor from the background fill)
    // and a mask primitive should be present for the hatch pattern.
    assertXPath(pDocument, aXPathPrefix + "mask", 1);
}

CPPUNIT_TEST_FIXTURE(Test, testHatchedPen)
{
    // EMR_EXTCREATEPEN with BS_HATCHED (HS_DIAGCROSS, red, width 300)
    // draws a polyline with a wide hatched pen.  The ImplEmitLineHatch
    // path should produce a mask primitive for the stroke area hatch.
    Primitive2DSequence aSequence = parseEmf(u"/emfio/qa/cppunit/emf/data/TestHatchedPen.emf");
    CPPUNIT_ASSERT_EQUAL(1, static_cast<int>(aSequence.getLength()));
    drawinglayer::Primitive2dXmlDump dumper;
    xmlDocUniquePtr pDocument = dumper.dumpAndParse(Primitive2DContainer(aSequence));
    CPPUNIT_ASSERT(pDocument);

    // The hatched pen stroke area should produce a mask primitive.
    assertXPath(pDocument, aXPathPrefix + "mask", 1);
}

CPPUNIT_PLUGIN_IMPLEMENT();

/* vim:set shiftwidth=4 softtabstop=4 expandtab: */
