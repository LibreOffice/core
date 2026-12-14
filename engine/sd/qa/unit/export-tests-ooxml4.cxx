/* -*- Mode: C++; tab-width: 4; indent-tabs-mode: nil; c-basic-offset: 4 -*- */
/*
 * This file is part of the Collabora Office project.
 *
 * This Source Code Form is subject to the terms of the Mozilla Public
 * License, v. 2.0. If a copy of the MPL was not distributed with this
 * file, You can obtain one at http://mozilla.org/MPL/2.0/.
 */

#include "sdmodeltestbase.hxx"
#include <test/unoapi_test.hxx>
#include <tools/color.hxx>
#include <tools/stream.hxx>
#include <com/sun/star/awt/Gradient2.hpp>
#include <com/sun/star/rendering/RGBColor.hpp>
#include <com/sun/star/document/UpdateDocMode.hpp>
#include <comphelper/propertyvalue.hxx>
#include <comphelper/scopeguard.hxx>
#include <comphelper/sequenceashashmap.hxx>
#include <editeng/eeitem.hxx>
#include <editeng/editobj.hxx>
#include <editeng/numitem.hxx>
#include <docmodel/theme/FormatScheme.hxx>
#include <docmodel/uno/UnoGradientTools.hxx>
#include <officecfg/Office/Common.hxx>
#include <osl/process.h>
#include <test/commontesttools.hxx>

#include <svx/xlineit0.hxx>
#include <svx/xlndsit.hxx>
#include <svx/svdograf.hxx>
#include <svx/svdoole2.hxx>
#include <svx/svdotable.hxx>
#include <svx/unoapi.hxx>
#include <unotools/tempfile.hxx>
#include <vcl/filter/PngImageReader.hxx>
#include <vcl/settings.hxx>
#include <vcl/themecolors.hxx>
#include <xmloff/autolayout.hxx>

#include <com/sun/star/animations/TransitionSubType.hpp>
#include <com/sun/star/animations/TransitionType.hpp>
#include <com/sun/star/awt/FontUnderline.hpp>
#include <com/sun/star/drawing/EnhancedCustomShapeParameterPair.hpp>
#include <com/sun/star/drawing/FillStyle.hpp>
#include <com/sun/star/drawing/GraphicExportFilter.hpp>
#include <com/sun/star/drawing/TextHorizontalAdjust.hpp>
#include <com/sun/star/lang/IndexOutOfBoundsException.hpp>
#include <com/sun/star/lang/Locale.hpp>
#include <com/sun/star/lang/XComponent.hpp>
#include <com/sun/star/style/ParagraphAdjust.hpp>
#include <com/sun/star/text/GraphicCrop.hpp>
#include <com/sun/star/text/WritingMode2.hpp>

#include <sdpage.hxx>
#include <com/sun/star/text/XText.hpp>
#include <com/sun/star/drawing/XShapes.hpp>
#include <svx/diagram/DiagramHelper_svx.hxx>
#include <svx/svdobj.hxx>
#include <SlideSectionManager.hxx>
#include <unomodel.hxx>

using namespace css;
using namespace ::cpo;
using namespace ::cpo::uno;

namespace
{
/// the shape below xShape whose text is rText, empty where there is none
uno::Reference<beans::XPropertySet> findShapeWithText(const uno::Reference<drawing::XShape>& xShape,
                                                      std::u16string_view rText)
{
    uno::Reference<drawing::XShapes> xGroup(xShape, uno::UNO_QUERY);
    if (xGroup.is())
    {
        for (sal_Int32 n = 0; n < xGroup->getCount(); ++n)
            if (uno::Reference<beans::XPropertySet> xFound = findShapeWithText(
                    uno::Reference<drawing::XShape>(xGroup->getByIndex(n), uno::UNO_QUERY_THROW),
                    rText))
                return xFound;
        return {};
    }
    uno::Reference<text::XText> xText(xShape, uno::UNO_QUERY);
    if (xText.is() && xText->getString() == rText)
        return uno::Reference<beans::XPropertySet>(xShape, uno::UNO_QUERY_THROW);
    return {};
}

/// the advanced Diagram features are on while this lives, and as they were before after that
class AdvancedDiagramFeatures
{
public:
    AdvancedDiagramFeatures()
        : mbWasSet(osl_getEnvironment(maName.pData, &maOldValue.pData) == osl_Process_E_None)
    {
        osl_setEnvironment(maName.pData, u"1"_ustr.pData);
    }
    ~AdvancedDiagramFeatures()
    {
        if (mbWasSet)
            osl_setEnvironment(maName.pData, maOldValue.pData);
        else
            osl_clearEnvironment(maName.pData);
    }

private:
    const OUString maName{ u"ACTIVATE_ADVANCED_DIAGRAM_FEATURES"_ustr };
    OUString maOldValue;
    const bool mbWasSet;
};
}

class SdOOXMLExportTest4 : public SdModelTestBase
{
public:
    SdOOXMLExportTest4()
        : SdModelTestBase(u"/sd/qa/unit/data/"_ustr)
    {
    }

    // Add a text shape with given text to the first slide, and return
    // its properties
    uno::Reference<beans::XPropertySet> addTextShape(const OUString& rText)
    {
        uno::Reference<lang::XMultiServiceFactory> xFactory(mxComponent, uno::UNO_QUERY_THROW);
        uno::Reference<drawing::XShape> xShape(
            xFactory->createInstance(u"com.sun.star.drawing.TextShape"_ustr),
            uno::UNO_QUERY_THROW);
        getPage(0)->add(xShape);
        xShape->setSize(awt::Size(10000, 2000));
        xShape->setPosition(awt::Point(1000, 1000));
        uno::Reference<text::XTextRange>(xShape, uno::UNO_QUERY_THROW)->setString(rText);
        return uno::Reference<beans::XPropertySet>(xShape, uno::UNO_QUERY_THROW);
    }
};

CPPUNIT_TEST_FIXTURE(SdOOXMLExportTest4, testTdf160591)
{
    createSdImpressDoc("pptx/tdf160591.pptx");
    save(TestFilter::PPTX);

    // Char scheme color
    xmlDocUniquePtr pXmlDoc1 = parseExport(u"ppt/slides/slide1.xml"_ustr);
    assertXPath(pXmlDoc1,
                "/p:sld/p:cSld/p:spTree/p:sp/p:txBody/a:p/a:r/a:rPr/a:solidFill/a:schemeClr", "val",
                u"lt2");

    // Master slide ColorMap
    xmlDocUniquePtr pXmlDoc2 = parseExport(u"ppt/slideMasters/slideMaster1.xml"_ustr);
    assertXPath(pXmlDoc2, "/p:sldMaster/p:clrMap", "bg1", u"dk1");
    assertXPath(pXmlDoc2, "/p:sldMaster/p:clrMap", "tx1", u"lt1");
    assertXPath(pXmlDoc2, "/p:sldMaster/p:clrMap", "bg2", u"dk2");
    assertXPath(pXmlDoc2, "/p:sldMaster/p:clrMap", "tx2", u"lt2");

    // Master slide background
    assertXPath(pXmlDoc2, "/p:sldMaster/p:cSld/p:bg/p:bgPr/a:solidFill/a:schemeClr", "val", u"dk1");
}

CPPUNIT_TEST_FIXTURE(SdOOXMLExportTest4, testMasterBackgroundColor)
{
    createSdImpressDoc("pptx/master-bg-color.pptx");
    save(TestFilter::PPTX);

    xmlDocUniquePtr pMaster = parseExport(u"ppt/slideMasters/slideMaster1.xml"_ustr);
    assertXPath(pMaster, "/p:sldMaster/p:clrMap", "bg1", u"dk2");
    assertXPath(pMaster, "/p:sldMaster/p:clrMap", "tx1", u"lt2");
    assertXPath(pMaster, "/p:sldMaster/p:clrMap", "bg2", u"lt1");
    assertXPath(pMaster, "/p:sldMaster/p:clrMap", "tx2", u"dk1");

    // Full slide shape uses placeholder scheme color bg1 with the master's clrMap
    // preserved this resolves to theme dk2
    xmlDocUniquePtr pLayout1 = parseExport(u"ppt/slideLayouts/slideLayout1.xml"_ustr);
    assertXPath(pLayout1, "/p:sldLayout/p:cSld/p:spTree/p:sp/p:spPr/a:solidFill/a:schemeClr",
                "val", u"bg1");
}

CPPUNIT_TEST_FIXTURE(SdOOXMLExportTest4, testGraphicPlaceholderHiddenAsMaster)
{
    // A layout's picture placeholder is imported onto a master page, where it is a template for
    // the instances the slides carry themselves. It must not paint on them, or a slide shows two
    // placeholders - the slide's own, movable one, and the layout's immovable one behind it.
    createSdImpressDoc("pptx/picture-placeholder-custom-prompt.pptx");

    SdXImpressDocument* pXImpressDocument = dynamic_cast<SdXImpressDocument*>(mxComponent.get());
    CPPUNIT_ASSERT(pXImpressDocument);
    SdDrawDocument* pDoc = pXImpressDocument->GetDoc();
    CPPUNIT_ASSERT_MESSAGE("no document", pDoc != nullptr);

    // Only title, outline and notes placeholders used to be hidden this way. A layout's
    // <p:ph type="pic"/> became an outline shape once, which is why it behaved before.
    bool bFoundGraphicPresObj = false;
    for (sal_uInt16 nMaster = 0; nMaster < pDoc->GetMasterSdPageCount(PageKind::Standard);
         ++nMaster)
    {
        SdPage* pMasterPage = pDoc->GetMasterSdPage(nMaster, PageKind::Standard);
        for (size_t nObj = 0; nObj < pMasterPage->GetObjCount(); ++nObj)
        {
            // A picture placeholder is an empty SdrGrafObj; a graphic the document actually
            // contains is not an empty presentation object.
            SdrObject* pObj = pMasterPage->GetObj(nObj);
            if (dynamic_cast<SdrGrafObj*>(pObj) == nullptr || !pObj->IsEmptyPresObj())
                continue;

            bFoundGraphicPresObj = true;
            CPPUNIT_ASSERT_MESSAGE("a master's picture placeholder would paint onto the slides",
                                   pObj->IsNotVisibleAsMaster());
        }
    }
    CPPUNIT_ASSERT_MESSAGE("no picture placeholder on any master page", bFoundGraphicPresObj);
}

CPPUNIT_TEST_FIXTURE(SdOOXMLExportTest4, testLayoutClrMapOvr)
{
    // Test that slide layout color map override (clrMapOvr) is preserved on round-trip
    createSdImpressDoc("pptx/layout-clrmap-override.pptx");
    save(TestFilter::PPTX);

    // Verify the slide layout has clrMapOvr with overrideClrMapping
    xmlDocUniquePtr pXmlDoc = parseExport(u"ppt/slideLayouts/slideLayout1.xml"_ustr);
    assertXPath(pXmlDoc, "/p:sldLayout/p:clrMapOvr/a:overrideClrMapping", "bg1", u"dk1");
    assertXPath(pXmlDoc, "/p:sldLayout/p:clrMapOvr/a:overrideClrMapping", "tx1", u"lt1");
    assertXPath(pXmlDoc, "/p:sldLayout/p:clrMapOvr/a:overrideClrMapping", "bg2", u"dk2");
    assertXPath(pXmlDoc, "/p:sldLayout/p:clrMapOvr/a:overrideClrMapping", "tx2", u"lt2");
    assertXPath(pXmlDoc, "/p:sldLayout/p:clrMapOvr/a:overrideClrMapping", "accent1", u"accent1");
    assertXPath(pXmlDoc, "/p:sldLayout/p:clrMapOvr/a:overrideClrMapping", "accent2", u"accent2");
    assertXPath(pXmlDoc, "/p:sldLayout/p:clrMapOvr/a:overrideClrMapping", "accent3", u"accent3");
    assertXPath(pXmlDoc, "/p:sldLayout/p:clrMapOvr/a:overrideClrMapping", "accent4", u"accent4");
    assertXPath(pXmlDoc, "/p:sldLayout/p:clrMapOvr/a:overrideClrMapping", "accent5", u"accent5");
    assertXPath(pXmlDoc, "/p:sldLayout/p:clrMapOvr/a:overrideClrMapping", "accent6", u"accent6");
    assertXPath(pXmlDoc, "/p:sldLayout/p:clrMapOvr/a:overrideClrMapping", "hlink", u"hlink");
    assertXPath(pXmlDoc, "/p:sldLayout/p:clrMapOvr/a:overrideClrMapping", "folHlink", u"folHlink");
}

CPPUNIT_TEST_FIXTURE(SdOOXMLExportTest4, testSmartArtPreserve)
{
    createSdImpressDoc("pptx/smartart-preserve.pptx");
    save(TestFilter::PPTX);

    xmlDocUniquePtr pXmlDoc = parseExport(u"ppt/slides/slide1.xml"_ustr);
    assertXPath(pXmlDoc, "//p:sld/p:cSld/p:spTree/p:graphicFrame/p:nvGraphicFramePr/p:cNvPr");
    assertXPath(pXmlDoc,
                "//p:sld/p:cSld/p:spTree/p:graphicFrame/a:graphic/a:graphicData/dgm:relIds");
    assertXPath(pXmlDoc,
                "//p:sld/p:cSld/p:spTree/p:graphicFrame/p:nvGraphicFramePr/p:nvPr/p:extLst/p:ext",
                "uri", u"{D42A27DB-BD31-4B8C-83A1-F6EECF244321}");
    assertXPath(pXmlDoc, "//p:sld/p:cSld/p:spTree/p:graphicFrame/p:nvGraphicFramePr/p:nvPr/"
                         "p:extLst/p:ext/p14:modId");

    xmlDocUniquePtr pXmlDocRels = parseExport(u"ppt/slides/_rels/slide1.xml.rels"_ustr);
    assertXPath(
        pXmlDocRels,
        "(/rels:Relationships/rels:Relationship[@Target='../diagrams/layout1.xml'])[1]", "Type",
        u"http://schemas.openxmlformats.org/officeDocument/2006/relationships/diagramLayout");
    assertXPath(
        pXmlDocRels, "(/rels:Relationships/rels:Relationship[@Target='../diagrams/data1.xml'])[1]",
        "Type", u"http://schemas.openxmlformats.org/officeDocument/2006/relationships/diagramData");
    assertXPath(
        pXmlDocRels,
        "(/rels:Relationships/rels:Relationship[@Target='../diagrams/colors1.xml'])[1]", "Type",
        u"http://schemas.openxmlformats.org/officeDocument/2006/relationships/diagramColors");
    assertXPath(
        pXmlDocRels,
        "(/rels:Relationships/rels:Relationship[@Target='../diagrams/quickStyle1.xml'])[1]", "Type",
        u"http://schemas.openxmlformats.org/officeDocument/2006/relationships/diagramQuickStyle");

    xmlDocUniquePtr pXmlContentType = parseExport(u"[Content_Types].xml"_ustr);
    assertXPath(pXmlContentType,
                "/ContentType:Types/ContentType:Override[@PartName='/ppt/diagrams/layout1.xml']",
                "ContentType",
                u"application/vnd.openxmlformats-officedocument.drawingml.diagramLayout+xml");
    assertXPath(pXmlContentType,
                "/ContentType:Types/ContentType:Override[@PartName='/ppt/diagrams/data1.xml']",
                "ContentType",
                u"application/vnd.openxmlformats-officedocument.drawingml.diagramData+xml");
    assertXPath(pXmlContentType,
                "/ContentType:Types/ContentType:Override[@PartName='/ppt/diagrams/colors1.xml']",
                "ContentType",
                u"application/vnd.openxmlformats-officedocument.drawingml.diagramColors+xml");
    assertXPath(
        pXmlContentType,
        "/ContentType:Types/ContentType:Override[@PartName='/ppt/diagrams/quickStyle1.xml']",
        "ContentType", u"application/vnd.openxmlformats-officedocument.drawingml.diagramStyle+xml");
}

CPPUNIT_TEST_FIXTURE(SdOOXMLExportTest4, testSmartArtDataKeepsOnlyOwnFills)
{
    // A Radial Cluster whose data is written again from the model: the fills its style label and
    // colour list give the nodes are left to the style, only the one the user changed is written.
    AdvancedDiagramFeatures aFeatures;
    createSdImpressDoc("pptx/smartart-unstated-font-starts-at-36.pptx");
    uno::Reference<drawing::XShape> xDiagram(getShapeFromPage(0, 0), uno::UNO_QUERY_THROW);
    SdrObject* pDiagram(SdrObject::getSdrObjectFromXShape(xDiagram));
    CPPUNIT_ASSERT(pDiagram);
    CPPUNIT_ASSERT(pDiagram->isDiagram());
    // a change of the text drops the data as read, so it is written from the model
    pDiagram->getDiagramHelper()->TextInformationChange();
    xDiagram.set(getShapeFromPage(0, 0), uno::UNO_QUERY_THROW);

    uno::Reference<beans::XPropertySet> xEleven(findShapeWithText(xDiagram, u"Eleven"));
    CPPUNIT_ASSERT(xEleven.is());
    xEleven->setPropertyValue(u"FillStyle"_ustr, uno::Any(drawing::FillStyle_SOLID));
    xEleven->setPropertyValue(u"FillColor"_ustr, uno::Any(sal_Int32(0xFF0000)));

    save(TestFilter::PPTX);
    xmlDocUniquePtr pXmlDoc = parseExport(u"ppt/diagrams/data1.xml"_ustr);
    assertXPath(pXmlDoc, "//dgm:pt/dgm:spPr/a:solidFill", 1);
    assertXPath(pXmlDoc, "//dgm:pt[dgm:t//a:t='Eleven']/dgm:spPr/a:solidFill/a:srgbClr", "val",
                u"FF0000");
}

CPPUNIT_TEST_FIXTURE(SdOOXMLExportTest4, testSmartArtDataLeavesStyleGradientsToStyle)
{
    // A Radial Venn whose quick style fills the circles with a gradient of the theme, its data
    // written again from the model: only the gradient the user changed is written.
    AdvancedDiagramFeatures aFeatures;
    createSdImpressDoc("pptx/smartart-gradient-fill-transparency-over-half.pptx");
    uno::Reference<drawing::XShape> xDiagram(getShapeFromPage(0, 0), uno::UNO_QUERY_THROW);
    SdrObject* pDiagram(SdrObject::getSdrObjectFromXShape(xDiagram));
    CPPUNIT_ASSERT(pDiagram);
    CPPUNIT_ASSERT(pDiagram->isDiagram());
    // a change of the text drops the data as read, so it is written from the model
    pDiagram->getDiagramHelper()->TextInformationChange();
    xDiagram.set(getShapeFromPage(0, 0), uno::UNO_QUERY_THROW);

    uno::Reference<beans::XPropertySet> xBelow(findShapeWithText(xDiagram, u"Below"));
    CPPUNIT_ASSERT(xBelow.is());
    awt::Gradient2 aGradient;
    CPPUNIT_ASSERT(xBelow->getPropertyValue(u"FillGradient"_ustr) >>= aGradient);
    CPPUNIT_ASSERT(aGradient.ColorStops.hasElements());
    aGradient.ColorStops.getArray()[0].StopColor = rendering::RGBColor(1.0, 0.0, 0.0);
    xBelow->setPropertyValue(u"FillGradient"_ustr, uno::Any(aGradient));

    save(TestFilter::PPTX);
    xmlDocUniquePtr pXmlDoc = parseExport(u"ppt/diagrams/data1.xml"_ustr);
    assertXPath(pXmlDoc, "//dgm:pt/dgm:spPr/a:gradFill", 1);
    assertXPath(pXmlDoc, "//dgm:pt[dgm:t//a:t='Below']/dgm:spPr/a:gradFill", 1);
}

CPPUNIT_TEST_FIXTURE(SdOOXMLExportTest4, testSmartArtDataKeepsOwnFillThroughOdp)
{
    // The same Radial Cluster with one node coloured by the user, saved as ODP and read again:
    // the colour list keeps the style colours away from the data, the user's colour stays.
    AdvancedDiagramFeatures aFeatures;
    createSdImpressDoc("pptx/smartart-unstated-font-starts-at-36.pptx");
    uno::Reference<beans::XPropertySet> xEleven(findShapeWithText(
        uno::Reference<drawing::XShape>(getShapeFromPage(0, 0), uno::UNO_QUERY_THROW), u"Eleven"));
    CPPUNIT_ASSERT(xEleven.is());
    xEleven->setPropertyValue(u"FillStyle"_ustr, uno::Any(drawing::FillStyle_SOLID));
    xEleven->setPropertyValue(u"FillColor"_ustr, uno::Any(sal_Int32(0xFF0000)));

    saveAndReload(TestFilter::ODP);
    uno::Reference<drawing::XShape> xDiagram(getShapeFromPage(0, 0), uno::UNO_QUERY_THROW);
    SdrObject* pDiagram(SdrObject::getSdrObjectFromXShape(xDiagram));
    CPPUNIT_ASSERT(pDiagram);
    CPPUNIT_ASSERT(pDiagram->isDiagram());
    // a change of the text drops the data as read, so it is written from the model
    pDiagram->getDiagramHelper()->TextInformationChange();

    save(TestFilter::PPTX);
    xmlDocUniquePtr pXmlDoc = parseExport(u"ppt/diagrams/data1.xml"_ustr);
    assertXPath(pXmlDoc, "//dgm:pt/dgm:spPr/a:solidFill", 1);
    assertXPath(pXmlDoc, "//dgm:pt[dgm:t//a:t='Eleven']/dgm:spPr/a:solidFill/a:srgbClr", "val",
                u"FF0000");
    // the lines are the colour list's too
    assertXPath(pXmlDoc, "//dgm:pt/dgm:spPr/a:ln", 0);
}

CPPUNIT_TEST_FIXTURE(SdOOXMLExportTest4, testSmartArtStyleDataInOdf)
{
    // A Radial Cluster saved as ODP: its colour list and quick style keep the two style labels
    // its layout and its data use, and the Diagram is still coloured by them when written to
    // PPTX again; with the configuration off they keep all of them.
    AdvancedDiagramFeatures aFeatures;
    const auto aLabelsIn = [this](const char* pPath) {
        xmlDocUniquePtr pXmlDoc = parseExport(u"content.xml"_ustr);
        const OUString aText(getXPathContent(pXmlDoc, pPath));
        sal_Int32 nLabels(0);
        for (sal_Int32 nAt = aText.indexOf("<dgm:styleLbl "); nAt >= 0;
             nAt = aText.indexOf("<dgm:styleLbl ", nAt + 1))
            ++nLabels;
        return nLabels;
    };
    {
        ScopedConfigValue<officecfg::Office::Common::Save::ODF::ReduceDiagramStyleData> aReduce(
            true);
        createSdImpressDoc("pptx/smartart-unstated-font-starts-at-36.pptx");
        saveAndReload(TestFilter::ODP);
        CPPUNIT_ASSERT_EQUAL(sal_Int32(2), aLabelsIn("//coext:diagram/coext:colors"));
        CPPUNIT_ASSERT_EQUAL(sal_Int32(2), aLabelsIn("//coext:diagram/coext:quickstyle"));

        // read again, its data written from the model: the style colours stay with the style
        uno::Reference<drawing::XShape> xDiagram(getShapeFromPage(0, 0), uno::UNO_QUERY_THROW);
        SdrObject* pDiagram(SdrObject::getSdrObjectFromXShape(xDiagram));
        CPPUNIT_ASSERT(pDiagram);
        CPPUNIT_ASSERT(pDiagram->isDiagram());
        pDiagram->getDiagramHelper()->TextInformationChange();
        save(TestFilter::PPTX);
        xmlDocUniquePtr pXmlDoc = parseExport(u"ppt/diagrams/data1.xml"_ustr);
        assertXPath(pXmlDoc, "//dgm:pt/dgm:spPr/a:solidFill", 0);
    }
    {
        ScopedConfigValue<officecfg::Office::Common::Save::ODF::ReduceDiagramStyleData> aReduce(
            false);
        createSdImpressDoc("pptx/smartart-unstated-font-starts-at-36.pptx");
        save(TestFilter::ODP);
        CPPUNIT_ASSERT_EQUAL(sal_Int32(49), aLabelsIn("//coext:diagram/coext:colors"));
    }
}

CPPUNIT_TEST_FIXTURE(SdOOXMLExportTest4, testSmartArtDataLeavesSpreadFillsToStyle)
{
    // A Horizontal Bullet List whose colour list spreads a tinted, transparent colour over the
    // child texts, its shapes read from the drawing: the spread works out to the colour of each
    // shape within its rounding, so no fill is written.
    AdvancedDiagramFeatures aFeatures;
    createSdImpressDoc("pptx/smartart-spread-fill-drawn.pptx");
    uno::Reference<drawing::XShape> xDiagram(getShapeFromPage(0, 0), uno::UNO_QUERY_THROW);
    SdrObject* pDiagram(SdrObject::getSdrObjectFromXShape(xDiagram));
    CPPUNIT_ASSERT(pDiagram);
    CPPUNIT_ASSERT(pDiagram->isDiagram());
    // a change of the text drops the data as read, so it is written from the model
    pDiagram->getDiagramHelper()->TextInformationChange();

    save(TestFilter::PPTX);
    xmlDocUniquePtr pXmlDoc = parseExport(u"ppt/diagrams/data1.xml"_ustr);
    assertXPath(pXmlDoc, "//dgm:pt/dgm:spPr/a:solidFill", 0);
}

CPPUNIT_TEST_FIXTURE(SdOOXMLExportTest4, testSmartArtDataKeepsSizeSetByHand)
{
    // A Horizontal Bullet List whose texts were set to 24 pt by hand (custT): the data written
    // from the model keeps that size, the layout gives such a text none of its own.
    AdvancedDiagramFeatures aFeatures;
    createSdImpressDoc("pptx/smartart-own-size-margins.pptx");
    uno::Reference<drawing::XShape> xDiagram(getShapeFromPage(0, 0), uno::UNO_QUERY_THROW);
    SdrObject* pDiagram(SdrObject::getSdrObjectFromXShape(xDiagram));
    CPPUNIT_ASSERT(pDiagram);
    CPPUNIT_ASSERT(pDiagram->isDiagram());
    // a change of the text drops the data as read, so it is written from the model
    pDiagram->getDiagramHelper()->TextInformationChange();

    save(TestFilter::PPTX);
    xmlDocUniquePtr pXmlDoc = parseExport(u"ppt/diagrams/data1.xml"_ustr);
    assertXPath(pXmlDoc, "//dgm:pt[dgm:prSet/@custT='1']//a:r/a:rPr[not(@sz)]", 0);
    assertXPath(pXmlDoc, "(//dgm:pt[dgm:prSet/@custT='1']//a:r/a:rPr)[1]", "sz", u"2400");
}

CPPUNIT_TEST_FIXTURE(SdOOXMLExportTest4, testSmartArtDrawingStatesTextFrames)
{
    // A Radial Cluster whose drawing is written from the model: every shape with text states the
    // frame of that text after it, the producer of the format does not read the file without.
    AdvancedDiagramFeatures aFeatures;
    createSdImpressDoc("pptx/smartart-unstated-font-starts-at-36.pptx");
    uno::Reference<drawing::XShape> xDiagram(getShapeFromPage(0, 0), uno::UNO_QUERY_THROW);
    SdrObject* pDiagram(SdrObject::getSdrObjectFromXShape(xDiagram));
    CPPUNIT_ASSERT(pDiagram);
    CPPUNIT_ASSERT(pDiagram->isDiagram());
    // a change of the text drops the drawing as read, so it is written from the model
    pDiagram->getDiagramHelper()->TextInformationChange();
    xDiagram.set(getShapeFromPage(0, 0), uno::UNO_QUERY_THROW);
    uno::Reference<beans::XPropertySet> xEleven(findShapeWithText(xDiagram, u"Eleven"));
    CPPUNIT_ASSERT(xEleven.is());
    const sal_Int32 nLeft(xEleven->getPropertyValue(u"TextLeftDistance"_ustr).get<sal_Int32>());
    const sal_Int32 nUpper(xEleven->getPropertyValue(u"TextUpperDistance"_ustr).get<sal_Int32>());

    saveAndReload(TestFilter::PPTX);
    xmlDocUniquePtr pXmlDoc = parseExport(u"ppt/diagrams/drawing1.xml"_ustr);
    // the drawing namespace of the producer is not one the test knows a prefix for
    const int nWithText(
        countXPathNodes(pXmlDoc, "//*[local-name()='sp'][*[local-name()='txBody']]"));
    CPPUNIT_ASSERT_GREATER(0, nWithText);
    assertXPath(pXmlDoc,
                "//*[local-name()='sp']/*[local-name()='txBody']"
                "/following-sibling::*[1][local-name()='txXfrm']",
                nWithText);
    // the text turns with its shape
    assertXPath(pXmlDoc, "//*[local-name()='txXfrm'][@rot]", 0);

    // read again from that drawing, the text keeps its place in its shape
    xEleven = findShapeWithText(
        uno::Reference<drawing::XShape>(getShapeFromPage(0, 0), uno::UNO_QUERY_THROW), u"Eleven");
    CPPUNIT_ASSERT(xEleven.is());
    CPPUNIT_ASSERT_DOUBLES_EQUAL(
        double(nLeft), double(xEleven->getPropertyValue(u"TextLeftDistance"_ustr).get<sal_Int32>()),
        2.0);
    CPPUNIT_ASSERT_DOUBLES_EQUAL(
        double(nUpper),
        double(xEleven->getPropertyValue(u"TextUpperDistance"_ustr).get<sal_Int32>()), 2.0);
}

CPPUNIT_TEST_FIXTURE(SdOOXMLExportTest4, testTdf168755_anim_on_SmartArt)
{
    createSdImpressDoc("pptx/tdf168755_anim_on_SmartArt.pptx");
    save(TestFilter::PPTX);

    xmlDocUniquePtr pXmlDocContent = parseExport(u"ppt/slides/slide1.xml"_ustr);

    const OUString aDiagramId = getXPath(
        pXmlDocContent, "//p:sld/p:cSld/p:spTree/p:graphicFrame/p:nvGraphicFramePr/p:cNvPr", "id");
    OUString aSpTgtId
        = getXPath(pXmlDocContent,
                   "//p:sld/p:timing/p:tnLst/p:par/p:cTn/p:childTnLst/p:seq/p:cTn/p:childTnLst/"
                   "p:par/p:cTn/p:childTnLst/p:par/p:cTn/p:childTnLst/p:par/p:cTn/"
                   "p:childTnLst/p:set/p:cBhvr/p:tgtEl/p:spTgt",
                   "spid");
    // Before the fix this would fail, as the "spid" attribute of the target was -1
    CPPUNIT_ASSERT_MESSAGE("Shape id in animation target can't be -1", aSpTgtId != "-1");
    CPPUNIT_ASSERT_EQUAL_MESSAGE("Shape id in animation target differs from original", aDiagramId,
                                 aSpTgtId);
    // Repeat the same with a slightly different path (contains "animEffect" instead of "set")
    aSpTgtId
        = getXPath(pXmlDocContent,
                   "//p:sld/p:timing/p:tnLst/p:par/p:cTn/p:childTnLst/p:seq/p:cTn/p:childTnLst/"
                   "p:par/p:cTn/p:childTnLst/p:par/p:cTn/p:childTnLst/p:par/p:cTn/"
                   "p:childTnLst/p:animEffect/p:cBhvr/p:tgtEl/p:spTgt",
                   "spid");
    CPPUNIT_ASSERT_MESSAGE("Shape id in animation target can't be -1", aSpTgtId != "-1");
    CPPUNIT_ASSERT_EQUAL_MESSAGE("Shape id in animation target differs from original", aDiagramId,
                                 aSpTgtId);
}

CPPUNIT_TEST_FIXTURE(SdOOXMLExportTest4, testtdf169675_3d_object_anim)
{
    createSdImpressDoc("odp/tdf169675_3d_object_anim.odp");
    save(TestFilter::PPTX);

    xmlDocUniquePtr pXmlDoc = parseExport(u"ppt/slides/slide1.xml"_ustr);

    OUString aSpTgtId
        = getXPath(pXmlDoc,
                   "//p:sld/p:timing/p:tnLst/p:par/p:cTn/p:childTnLst/p:seq/p:cTn/p:childTnLst/"
                   "p:par[1]/p:cTn/p:childTnLst/p:par/p:cTn/p:childTnLst/p:par/p:cTn/"
                   "p:childTnLst/p:set/p:cBhvr/p:tgtEl/p:spTgt",
                   "spid");
    // Before the fix spid would be -1, because animations for not exported targets (3D objects)
    // would be written, now those are omitted
    CPPUNIT_ASSERT_MESSAGE("Shape id in animation target can't be -1", aSpTgtId != "-1");
}

CPPUNIT_TEST_FIXTURE(SdOOXMLExportTest4, testTdf125346)
{
    // There are two themes in the test document, make sure we use the right theme

    createSdImpressDoc("pptx/tdf125346.pptx");
    saveAndReload(TestFilter::PPTX);

    uno::Reference<beans::XPropertySet> xShape(getShapeFromPage(0, 0));
    uno::Reference<beans::XPropertySet> xPropSet(xShape, uno::UNO_SET_THROW);

    drawing::FillStyle aFillStyle(drawing::FillStyle_NONE);
    xPropSet->getPropertyValue(u"FillStyle"_ustr) >>= aFillStyle;
    CPPUNIT_ASSERT_EQUAL(drawing::FillStyle_SOLID, aFillStyle);

    Color nFillColor;
    xPropSet->getPropertyValue(u"FillColor"_ustr) >>= nFillColor;
    CPPUNIT_ASSERT_EQUAL(Color(0x90C226), nFillColor);
}

CPPUNIT_TEST_FIXTURE(SdOOXMLExportTest4, testTdf125346_2)
{
    // There are two themes in the test document, make sure we use the right theme
    // Test more slides with different themes

    createSdImpressDoc("pptx/tdf125346_2.pptx");
    saveAndReload(TestFilter::PPTX);

    {
        uno::Reference<beans::XPropertySet> xShape(getShapeFromPage(0, 0));
        uno::Reference<beans::XPropertySet> xPropSet(xShape, uno::UNO_SET_THROW);

        drawing::FillStyle aFillStyle(drawing::FillStyle_NONE);
        xPropSet->getPropertyValue(u"FillStyle"_ustr) >>= aFillStyle;
        CPPUNIT_ASSERT_EQUAL(drawing::FillStyle_SOLID, aFillStyle);

        Color nFillColor;
        xPropSet->getPropertyValue(u"FillColor"_ustr) >>= nFillColor;
        CPPUNIT_ASSERT_EQUAL(Color(0x90C226), nFillColor);
    }

    {
        uno::Reference<beans::XPropertySet> xShape(getShapeFromPage(0, 1));
        uno::Reference<beans::XPropertySet> xPropSet(xShape, uno::UNO_SET_THROW);

        drawing::FillStyle aFillStyle(drawing::FillStyle_NONE);
        xPropSet->getPropertyValue(u"FillStyle"_ustr) >>= aFillStyle;
        CPPUNIT_ASSERT_EQUAL(drawing::FillStyle_SOLID, aFillStyle);

        Color nFillColor;
        xPropSet->getPropertyValue(u"FillColor"_ustr) >>= nFillColor;
        CPPUNIT_ASSERT_EQUAL(Color(0x052F61), nFillColor);
    }

    {
        uno::Reference<beans::XPropertySet> xShape(getShapeFromPage(0, 2));
        uno::Reference<beans::XPropertySet> xPropSet(xShape, uno::UNO_SET_THROW);

        drawing::FillStyle aFillStyle(drawing::FillStyle_NONE);
        xPropSet->getPropertyValue(u"FillStyle"_ustr) >>= aFillStyle;
        CPPUNIT_ASSERT_EQUAL(drawing::FillStyle_SOLID, aFillStyle);

        Color nFillColor;
        xPropSet->getPropertyValue(u"FillColor"_ustr) >>= nFillColor;
        CPPUNIT_ASSERT_EQUAL(Color(0x90C226), nFillColor);
    }
}

CPPUNIT_TEST_FIXTURE(SdOOXMLExportTest4, testTdf125360)
{
    // Check whether the changed fill transparency is exported correctly.
    // Color is defined by shape style

    createSdImpressDoc("pptx/tdf125360.pptx");

    uno::Reference<beans::XPropertySet> xShape(getShapeFromPage(0, 0));

    xShape->setPropertyValue(u"FillTransparence"_ustr, cpo::uno::Any(static_cast<sal_Int32>(23)));

    saveAndReload(TestFilter::PPTX);

    xShape.set(getShapeFromPage(0, 0));

    sal_Int32 nTransparence = 0;
    xShape->getPropertyValue(u"FillTransparence"_ustr) >>= nTransparence;
    CPPUNIT_ASSERT_EQUAL(static_cast<sal_Int32>(23), nTransparence);
}

CPPUNIT_TEST_FIXTURE(SdOOXMLExportTest4, testTdf125360_1)
{
    // Check whether the changed fill transparency is exported correctly.
    // Color is defined by color scheme

    createSdImpressDoc("pptx/tdf125360_1.pptx");

    uno::Reference<beans::XPropertySet> xShape(getShapeFromPage(0, 0));

    xShape->setPropertyValue(u"FillTransparence"_ustr, cpo::uno::Any(static_cast<sal_Int32>(23)));

    saveAndReload(TestFilter::PPTX);

    xShape.set(getShapeFromPage(0, 0));

    sal_Int32 nTransparence = 0;
    xShape->getPropertyValue(u"FillTransparence"_ustr) >>= nTransparence;
    CPPUNIT_ASSERT_EQUAL(static_cast<sal_Int32>(23), nTransparence);
}

CPPUNIT_TEST_FIXTURE(SdOOXMLExportTest4, testTdf125360_2)
{
    // Check whether the changed fill transparency is exported correctly.
    // Color is defined by color scheme with a transparency

    createSdImpressDoc("pptx/tdf125360_2.pptx");

    uno::Reference<beans::XPropertySet> xShape(getShapeFromPage(0, 0));

    sal_Int32 nTransparence = 0;
    xShape->getPropertyValue(u"FillTransparence"_ustr) >>= nTransparence;
    CPPUNIT_ASSERT_EQUAL(static_cast<sal_Int32>(82), nTransparence);

    xShape->setPropertyValue(u"FillTransparence"_ustr, cpo::uno::Any(static_cast<sal_Int32>(23)));

    saveAndReload(TestFilter::PPTX);

    xShape.set(getShapeFromPage(0, 0));

    nTransparence = 0;
    xShape->getPropertyValue(u"FillTransparence"_ustr) >>= nTransparence;
    CPPUNIT_ASSERT_EQUAL(static_cast<sal_Int32>(23), nTransparence);
}

CPPUNIT_TEST_FIXTURE(SdOOXMLExportTest4, testTdf125551)
{
    createSdImpressDoc("pptx/tdf125551.pptx");
    saveAndReload(TestFilter::PPTX);

    uno::Reference<drawing::XShapes> xGroupShape(getShapeFromPage(0, 0), uno::UNO_QUERY);
    uno::Reference<drawing::XShape> xShapeBg(xGroupShape->getShapeByIndex(0));

    CPPUNIT_ASSERT_EQUAL(static_cast<sal_Int32>(1024), xShapeBg->getPosition().X);
    CPPUNIT_ASSERT_EQUAL(static_cast<sal_Int32>(576), xShapeBg->getPosition().Y);
    // Differences of 1 because of rounding
    CPPUNIT_ASSERT_EQUAL(static_cast<sal_Int32>(10815), xShapeBg->getSize().Width);
    CPPUNIT_ASSERT_EQUAL(static_cast<sal_Int32>(8587), xShapeBg->getSize().Height);
}

CPPUNIT_TEST_FIXTURE(SdOOXMLExportTest4, testTdf136830)
{
    createSdImpressDoc("pptx/tdf136830.pptx");
    saveAndReload(TestFilter::PPTX);

    // Without the fix in place, the X position of the shapes would have been 0
    uno::Reference<drawing::XShapes> xGroupShape(getShapeFromPage(0, 0), uno::UNO_QUERY);

    uno::Reference<drawing::XShape> xShape1(xGroupShape->getShapeByIndex(0));
    CPPUNIT_ASSERT_EQUAL(static_cast<sal_Int32>(14134), xShape1->getPosition().X);
    CPPUNIT_ASSERT_EQUAL(static_cast<sal_Int32>(-5321), xShape1->getPosition().Y);

    uno::Reference<drawing::XShape> xShape2(xGroupShape->getShapeByIndex(1));
    CPPUNIT_ASSERT_EQUAL(static_cast<sal_Int32>(8085), xShape2->getPosition().X);
    CPPUNIT_ASSERT_EQUAL(static_cast<sal_Int32>(8085), xShape2->getPosition().Y);

    uno::Reference<drawing::XShape> xShape3(xGroupShape->getShapeByIndex(2));
    CPPUNIT_ASSERT_EQUAL(static_cast<sal_Int32>(8283), xShape3->getPosition().X);
    CPPUNIT_ASSERT_EQUAL(static_cast<sal_Int32>(4620), xShape3->getPosition().Y);
}

CPPUNIT_TEST_FIXTURE(SdOOXMLExportTest4, testTdf126234)
{
    createSdImpressDoc("pptx/tdf126234.pptx");
    saveAndReload(TestFilter::PPTX);

    // check relative size of the bullet, 400% is a legitimate value for MS Office document
    // Without a fix, it will fail to set the size correctly
    const SdrPage* pPage = GetPage(1);
    SdrTextObj* pTxtObj = DynCastSdrTextObj(pPage->GetObj(0));
    CPPUNIT_ASSERT_MESSAGE("no text object", pTxtObj != nullptr);
    const EditTextObject& aEdit = pTxtObj->GetOutlinerParaObject()->GetTextObject();
    const SvxNumBulletItem* pNumFmt = aEdit.GetParaAttribs(0).GetItem(EE_PARA_NUMBULLET);
    CPPUNIT_ASSERT(pNumFmt);
    CPPUNIT_ASSERT_EQUAL(sal_uInt16(400), pNumFmt->GetNumRule().GetLevel(0).GetBulletRelSize());
}

CPPUNIT_TEST_FIXTURE(SdOOXMLExportTest4, testTdf126741)
{
    createSdImpressDoc("pptx/tdf126741.pptx");
    saveAndReload(TestFilter::PPTX);

    // dash dot dot line style import fix
    // The original fixed values are replaced with the percent values, because
    // with fix for tdf#127166 the MS Office preset styles are correctly detected.
    const SdrPage* pPage = GetPage(1);
    SdrObject* const pObj = pPage->GetObj(0);
    CPPUNIT_ASSERT(pObj);

    const XLineStyleItem& rStyleItem = pObj->GetMergedItem(XATTR_LINESTYLE);
    const XLineDashItem& rDashItem = pObj->GetMergedItem(XATTR_LINEDASH);

    CPPUNIT_ASSERT_EQUAL(drawing::LineStyle_DASH, rStyleItem.GetValue());
    CPPUNIT_ASSERT_EQUAL(sal_uInt16(1), rDashItem.GetDashValue().GetDots());
    CPPUNIT_ASSERT_EQUAL(800.0, rDashItem.GetDashValue().GetDotLen());
    CPPUNIT_ASSERT_EQUAL(sal_uInt16(2), rDashItem.GetDashValue().GetDashes());
    CPPUNIT_ASSERT_EQUAL(100.0, rDashItem.GetDashValue().GetDashLen());
    CPPUNIT_ASSERT_EQUAL(300.0, rDashItem.GetDashValue().GetDistance());
}

CPPUNIT_TEST_FIXTURE(SdOOXMLExportTest4, testTdf127372)
{
    createSdImpressDoc("odp/tdf127372.odp");
    saveAndReload(TestFilter::PPTX);
    uno::Reference<beans::XPropertySet> xShape(getShapeFromPage(0, 0));
    awt::Gradient2 aTransparenceGradient;
    xShape->getPropertyValue(u"FillTransparenceGradient"_ustr) >>= aTransparenceGradient;

    // MCGR: Use the completely imported gradient to check for correctness
    const basegfx::BColorStops aColorStops
        = model::gradient::getColorStopsFromUno(aTransparenceGradient.ColorStops);

    CPPUNIT_ASSERT_EQUAL(size_t(2), aColorStops.size());
    CPPUNIT_ASSERT_EQUAL(0.0, aColorStops.getStopOffset(0));
    CPPUNIT_ASSERT_EQUAL(COL_BLACK, Color(aColorStops.getStopColor(0)));
    CPPUNIT_ASSERT(basegfx::fTools::equal(aColorStops.getStopOffset(1), 1.0));
    CPPUNIT_ASSERT_EQUAL(COL_BLACK, Color(aColorStops.getStopColor(1)));
}

CPPUNIT_TEST_FIXTURE(SdOOXMLExportTest4, testTdf127379)
{
    createSdImpressDoc("odp/tdf127379.odp");
    saveAndReload(TestFilter::PPTX);
    uno::Reference<drawing::XDrawPagesSupplier> xDoc(mxComponent, uno::UNO_QUERY_THROW);
    CPPUNIT_ASSERT_EQUAL(sal_Int32(1), xDoc->getDrawPages()->getCount());

    uno::Reference<drawing::XDrawPage> xPage(getPage(0));
    uno::Reference<beans::XPropertySet> xPropSet(xPage, uno::UNO_QUERY);

    cpo::uno::Any aAny = xPropSet->getPropertyValue(u"Background"_ustr);
    CPPUNIT_ASSERT_MESSAGE("Slide background is missing", aAny.hasValue());
    uno::Reference<beans::XPropertySet> aXBackgroundPropSet;
    aAny >>= aXBackgroundPropSet;

    drawing::FillStyle aFillStyle(drawing::FillStyle_NONE);
    aXBackgroundPropSet->getPropertyValue(u"FillStyle"_ustr) >>= aFillStyle;
    CPPUNIT_ASSERT_EQUAL(drawing::FillStyle_GRADIENT, aFillStyle);

    awt::Gradient2 aGradient;
    CPPUNIT_ASSERT(aXBackgroundPropSet->getPropertyValue(u"FillGradient"_ustr) >>= aGradient);

    // MCGR: Use the completely imported gradient to check for correctness
    const basegfx::BColorStops aColorStops
        = model::gradient::getColorStopsFromUno(aGradient.ColorStops);

    CPPUNIT_ASSERT_EQUAL(size_t(2), aColorStops.size());
    CPPUNIT_ASSERT_EQUAL(0.0, aColorStops.getStopOffset(0));
    CPPUNIT_ASSERT_EQUAL(COL_LIGHTRED, Color(aColorStops.getStopColor(0)));
    CPPUNIT_ASSERT(basegfx::fTools::equal(aColorStops.getStopOffset(1), 1.0));
    CPPUNIT_ASSERT_EQUAL(Color(0x2a6099), Color(aColorStops.getStopColor(1)));
}

CPPUNIT_TEST_FIXTURE(SdOOXMLExportTest4, testShadowedTextKeepsItsShadow)
{
    createSdImpressDoc("pptx/text-with-shadow.pptx");
    save(TestFilter::PPTX);

    xmlDocUniquePtr pXmlDoc = parseExport(u"ppt/slides/slide1.xml"_ustr);
    // Text that is read with a shadow is shadowed text, and shadowed text is written with a
    // shadow. Without the fix the shadow was dropped on the way in and nothing was written.
    assertXPath(pXmlDoc,
                "/p:sld/p:cSld/p:spTree/p:sp/p:txBody/a:p[1]/a:r/a:rPr/a:effectLst/a:outerShdw",
                "dir", u"2700000");
    // The text beside it is read without one and stays without one.
    assertXPath(pXmlDoc,
                "/p:sld/p:cSld/p:spTree/p:sp/p:txBody/a:p[2]/a:r/a:rPr/a:effectLst/a:outerShdw", 0);
}

CPPUNIT_TEST_FIXTURE(SdOOXMLExportTest4, testTdf98603)
{
    createSdImpressDoc("pptx/tdf98603.pptx");
    saveAndReload(TestFilter::PPTX);
    uno::Reference<beans::XPropertySet> xShape(getShapeFromPage(0, 0));
    uno::Reference<text::XTextRange> const xParagraph(getParagraphFromShape(0, xShape));
    uno::Reference<text::XTextRange> xRun(getRunFromParagraph(0, xParagraph));
    uno::Reference<beans::XPropertySet> xPropSet(xRun, uno::UNO_QUERY_THROW);
    css::lang::Locale aLocale;
    xPropSet->getPropertyValue(u"CharLocaleComplex"_ustr) >>= aLocale;
    CPPUNIT_ASSERT_EQUAL(u"he"_ustr, aLocale.Language);
    CPPUNIT_ASSERT_EQUAL(u"IL"_ustr, aLocale.Country);
}

CPPUNIT_TEST_FIXTURE(SdOOXMLExportTest4, testTdf128213)
{
    createSdImpressDoc("pptx/tdf128213.pptx");
    save(TestFilter::PPTX);

    xmlDocUniquePtr pXmlDocContent = parseExport(u"ppt/slides/slide1.xml"_ustr);
    assertXPathNoAttribute(pXmlDocContent, "/p:sld/p:cSld/p:spTree/p:sp/p:spPr/a:xfrm", "rot");
}

CPPUNIT_TEST_FIXTURE(SdOOXMLExportTest4, testTdf79082)
{
    createSdImpressDoc("pptx/tdf79082.pptx");
    save(TestFilter::PPTX);

    xmlDocUniquePtr pXmlDocContent = parseExport(u"ppt/slides/slide1.xml"_ustr);
    assertXPath(pXmlDocContent,
                "/p:sld/p:cSld/p:spTree/p:sp[2]/p:txBody/a:p/a:pPr/a:tabLst/a:tab[1]", "pos",
                u"360000");
    assertXPath(pXmlDocContent,
                "/p:sld/p:cSld/p:spTree/p:sp[2]/p:txBody/a:p/a:pPr/a:tabLst/a:tab[1]", "algn",
                u"l");

    assertXPath(pXmlDocContent,
                "/p:sld/p:cSld/p:spTree/p:sp[2]/p:txBody/a:p/a:pPr/a:tabLst/a:tab[2]", "pos",
                u"756000");
    assertXPath(pXmlDocContent,
                "/p:sld/p:cSld/p:spTree/p:sp[2]/p:txBody/a:p/a:pPr/a:tabLst/a:tab[2]", "algn",
                u"l");

    assertXPath(pXmlDocContent,
                "/p:sld/p:cSld/p:spTree/p:sp[2]/p:txBody/a:p/a:pPr/a:tabLst/a:tab[3]", "pos",
                u"1440000");
    assertXPath(pXmlDocContent,
                "/p:sld/p:cSld/p:spTree/p:sp[2]/p:txBody/a:p/a:pPr/a:tabLst/a:tab[3]", "algn",
                u"ctr");

    assertXPath(pXmlDocContent,
                "/p:sld/p:cSld/p:spTree/p:sp[2]/p:txBody/a:p/a:pPr/a:tabLst/a:tab[4]", "pos",
                u"1800000");
    assertXPath(pXmlDocContent,
                "/p:sld/p:cSld/p:spTree/p:sp[2]/p:txBody/a:p/a:pPr/a:tabLst/a:tab[4]", "algn",
                u"r");

    assertXPath(pXmlDocContent,
                "/p:sld/p:cSld/p:spTree/p:sp[2]/p:txBody/a:p/a:pPr/a:tabLst/a:tab[5]", "pos",
                u"3240000");
    assertXPath(pXmlDocContent,
                "/p:sld/p:cSld/p:spTree/p:sp[2]/p:txBody/a:p/a:pPr/a:tabLst/a:tab[5]", "algn",
                u"dec");
}

CPPUNIT_TEST_FIXTURE(SdOOXMLExportTest4, testTdf129372)
{
    //Without the fix in place, it would crash at import time

    createSdImpressDoc("pptx/tdf129372.pptx");
    saveAndReload(TestFilter::PPTX);
    const SdrPage* pPage = GetPage(1);

    const SdrObject* pObj = pPage->GetObj(0);
    CPPUNIT_ASSERT_MESSAGE("no object", pObj != nullptr);
    CPPUNIT_ASSERT_EQUAL(SdrObjKind::CustomShape, pObj->GetObjIdentifier());
}

CPPUNIT_TEST_FIXTURE(SdOOXMLExportTest4, testShapeGlowEffect)
{
    createSdImpressDoc("pptx/shape-glow-effect.pptx");
    saveAndReload(TestFilter::PPTX);
    uno::Reference<beans::XPropertySet> xShape(getShapeFromPage(0, 0));
    sal_Int32 nRadius = -1;
    xShape->getPropertyValue(u"GlowEffectRadius"_ustr) >>= nRadius;
    CPPUNIT_ASSERT_EQUAL(sal_Int32(388), nRadius); // 139700 EMU = 388.0556 mm/100
    Color nColor;
    xShape->getPropertyValue(u"GlowEffectColor"_ustr) >>= nColor;
    CPPUNIT_ASSERT_EQUAL(Color(0xFFC000), nColor);
    sal_Int16 nTransparency;
    xShape->getPropertyValue(u"GlowEffectTransparency"_ustr) >>= nTransparency;
    CPPUNIT_ASSERT_EQUAL(sal_Int16(60), nTransparency);
}

CPPUNIT_TEST_FIXTURE(SdOOXMLExportTest4, testShapeTextGlowEffect)
{
    createSdImpressDoc("pptx/shape-text-glow-effect.pptx");
    saveAndReload(TestFilter::PPTX);
    uno::Reference<beans::XPropertySet> xShape(getShapeFromPage(0, 0));
    sal_Int32 nRadius = -1;
    xShape->getPropertyValue(u"GlowTextEffectRadius"_ustr) >>= nRadius;
    CPPUNIT_ASSERT_EQUAL(sal_Int32(706), nRadius); // 20 pt = 706 mm/100
    Color nColor;
    xShape->getPropertyValue(u"GlowTextEffectColor"_ustr) >>= nColor;
    CPPUNIT_ASSERT_EQUAL(Color(0x4EA72E), nColor);
    sal_Int16 nTransparency;
    xShape->getPropertyValue(u"GlowTextEffectTransparency"_ustr) >>= nTransparency;
    CPPUNIT_ASSERT_EQUAL(sal_Int16(5), nTransparency);
}

CPPUNIT_TEST_FIXTURE(SdOOXMLExportTest4, testUnderline)
{
    createSdImpressDoc("underline.fodp");

    uno::Reference<beans::XPropertySet> xShape(getShapeFromPage(0, 0));
    uno::Reference<text::XTextRange> xParagraph(getParagraphFromShape(0, xShape));
    uno::Reference<text::XTextRange> xRun(getRunFromParagraph(0, xParagraph));
    uno::Reference<beans::XPropertySet> xPropSet(xRun, uno::UNO_QUERY_THROW);

    Color nColor;
    xPropSet->getPropertyValue(u"CharColor"_ustr) >>= nColor;
    CPPUNIT_ASSERT_EQUAL(COL_LIGHTRED, nColor);

    xPropSet->getPropertyValue(u"CharUnderlineColor"_ustr) >>= nColor;
    CPPUNIT_ASSERT_EQUAL(COL_AUTO, nColor);

    sal_Int16 nUnderline;
    xPropSet->getPropertyValue(u"CharUnderline"_ustr) >>= nUnderline;
    CPPUNIT_ASSERT_EQUAL(awt::FontUnderline::DOUBLE, nUnderline);

    saveAndReload(TestFilter::PPTX);

    xShape.set(getShapeFromPage(0, 0));
    xParagraph.set(getParagraphFromShape(0, xShape));
    xRun.set(getRunFromParagraph(0, xParagraph));
    xPropSet.set(xRun, uno::UNO_QUERY_THROW);

    xPropSet->getPropertyValue(u"CharColor"_ustr) >>= nColor;
    CPPUNIT_ASSERT_EQUAL(COL_LIGHTRED, nColor);

    xPropSet->getPropertyValue(u"CharUnderlineColor"_ustr) >>= nColor;
    CPPUNIT_ASSERT_EQUAL(COL_AUTO, nColor);

    xPropSet->getPropertyValue(u"CharUnderline"_ustr) >>= nUnderline;
    CPPUNIT_ASSERT_EQUAL(awt::FontUnderline::DOUBLE, nUnderline);
}

// Verify no effects means no effect list
CPPUNIT_TEST_FIXTURE(SdOOXMLExportTest4, testTextEffectListOnlyWithEffects)
{
    createSdImpressDoc();
    addTextShape(u"plain"_ustr);
    addTextShape(u"glowing"_ustr)
        ->setPropertyValue(u"GlowTextEffectRadius"_ustr, uno::Any(sal_Int32(706)));
    addTextShape(u"zero-radius-glow"_ustr)
        ->setPropertyValue(u"GlowTextEffectRadius"_ustr, uno::Any(sal_Int32(0)));
    addTextShape(u"shadow"_ustr)
        ->setPropertyValue(u"CharShadowed"_ustr, uno::Any(true));
    uno::Reference<beans::XPropertySet> rShadowAndGlowShape = addTextShape(u"glow-and-shadow"_ustr);
    rShadowAndGlowShape->setPropertyValue(u"GlowTextEffectRadius"_ustr, uno::Any(sal_Int32(300)));
    rShadowAndGlowShape->setPropertyValue(u"CharShadowed"_ustr, uno::Any(true));

    save(TestFilter::PPTX);

    xmlDocUniquePtr pXmlDoc = parseExport(u"ppt/slides/slide1.xml"_ustr);
    static constexpr OString sPlainRun
        = "/p:sld/p:cSld/p:spTree/p:sp[3]/p:txBody/a:p/a:r/a:rPr"_ostr;
    static constexpr OString sGlowRun
        = "/p:sld/p:cSld/p:spTree/p:sp[4]/p:txBody/a:p/a:r/a:rPr"_ostr;
    static constexpr OString sZeroRadiusGlowRun
        = "/p:sld/p:cSld/p:spTree/p:sp[5]/p:txBody/a:p/a:r/a:rPr"_ostr;
    static constexpr OString sShadowRun
        = "/p:sld/p:cSld/p:spTree/p:sp[6]/p:txBody/a:p/a:r/a:rPr"_ostr;
    static constexpr OString sShadowAndGlowRun
        = "/p:sld/p:cSld/p:spTree/p:sp[7]/p:txBody/a:p/a:r/a:rPr"_ostr;
    assertXPath(pXmlDoc, sPlainRun, 1);
    assertXPath(pXmlDoc, sPlainRun + "/a:effectLst", 0);
    assertXPath(pXmlDoc, sGlowRun + "/a:effectLst/a:glow", 1);
    assertXPath(pXmlDoc, sZeroRadiusGlowRun, 1);
    assertXPath(pXmlDoc, sZeroRadiusGlowRun + "/a:effectLst", 0);
    assertXPath(pXmlDoc, sShadowRun + "/a:effectLst/a:outerShdw", 1);
    assertXPath(pXmlDoc, sShadowAndGlowRun + "/a:effectLst/a:glow", 1);
    assertXPath(pXmlDoc, sShadowAndGlowRun + "/a:effectLst/a:outerShdw", 1);
}

// A shape drawn with the shadow of its effect style keeps taking it from there.
CPPUNIT_TEST_FIXTURE(SdOOXMLExportTest4, testShapeTakesItsShadowFromTheEffectStyle)
{
    // Given a presentation whose shape takes the third effect style of its theme, which states a
    // shadow, and states no effects of its own:
    createSdImpressDoc("pptx/tdf154858.pptx");

    saveAndReload(TestFilter::PPTX);

    // The shape is drawn with a shadow.
    uno::Reference<beans::XPropertySet> xShape(getShapeFromPage(0, 0));
    CPPUNIT_ASSERT(xShape->getPropertyValue(u"Shadow"_ustr).get<bool>());

    xmlDocUniquePtr pXmlDoc = parseExport(u"ppt/slides/slide1.xml"_ustr);
    static constexpr OString sShape = "/p:sld/p:cSld/p:spTree/p:sp"_ostr;
    assertXPath(pXmlDoc, sShape + "/p:style/a:effectRef", "idx", u"3");

    // Without the fix in place, the shadow of the style was written on the shape as well. The
    // shape then carries that shadow itself and keeps it when the theme states another.
    assertXPath(pXmlDoc, sShape + "/p:spPr/a:effectLst", 0);
}

// Fontwork text keeps the shadow that its shape takes from the theme.
CPPUNIT_TEST_FIXTURE(SdOOXMLExportTest4, testFontworkStatesTheShadowOfItsEffectStyle)
{
    // Given a presentation whose Fontwork shape takes the third effect style of its theme,
    // which states a shadow:
    createSdImpressDoc("pptx/fontwork-shadow-from-style.pptx");

    save(TestFilter::PPTX);

    // The effects of Fontwork text travel with the text, where the style a shape takes does not
    // reach. Without the fix in place, the shadow was left to a style that is not written for
    // such a shape, so the text came back with none.
    xmlDocUniquePtr pXmlDoc = parseExport(u"ppt/slides/slide1.xml"_ustr);
    assertXPath(pXmlDoc,
                "/p:sld/p:cSld/p:spTree/p:sp/p:txBody/a:p/a:r/a:rPr/a:effectLst/a:outerShdw", 1);
}

CPPUNIT_TEST_FIXTURE(SdOOXMLExportTest4, testTdf119087)
{
    createSdImpressDoc("pptx/tdf119087.pptx");
    saveAndReload(TestFilter::PPTX);
    // This would fail both on export validation, and reloading the saved pptx file.

    // Get first paragraph of the text
    uno::Reference<beans::XPropertySet> xShape(getShapeFromPage(0, 0));
    uno::Reference<text::XTextRange> const xParagraph(getParagraphFromShape(0, xShape));
    // Get first run of the paragraph
    uno::Reference<text::XTextRange> xRun(getRunFromParagraph(0, xParagraph));
    uno::Reference<beans::XPropertySet> xPropSet(xRun, uno::UNO_QUERY_THROW);

    Color nColor = COL_AUTO;
    xPropSet->getPropertyValue(u"CharColor"_ustr) >>= nColor;
    CPPUNIT_ASSERT_EQUAL(Color(0x00B050), nColor);
}

CPPUNIT_TEST_FIXTURE(SdOOXMLExportTest4, testTdf131554)
{
    createSdImpressDoc("pptx/tdf131554.pptx");
    saveAndReload(TestFilter::PPTX);
    uno::Reference<drawing::XShape> xShape(getShapeFromPage(1, 0), uno::UNO_QUERY);
    CPPUNIT_ASSERT_EQUAL(static_cast<sal_Int32>(5622), xShape->getPosition().X);
    CPPUNIT_ASSERT_EQUAL(static_cast<sal_Int32>(13251), xShape->getPosition().Y);
}

CPPUNIT_TEST_FIXTURE(SdOOXMLExportTest4, testTdf132282)
{
    createSdImpressDoc("pptx/tdf132282.pptx");
    saveAndReload(TestFilter::PPTX);
    uno::Reference<drawing::XShape> xShape(getShapeFromPage(0, 0), uno::UNO_QUERY);
    // Without the fix in place, the position would be 0,0, height = 1 and width = 1
    CPPUNIT_ASSERT_EQUAL(static_cast<sal_Int32>(1736), xShape->getPosition().X);
    CPPUNIT_ASSERT_EQUAL(static_cast<sal_Int32>(763), xShape->getPosition().Y);
    CPPUNIT_ASSERT_EQUAL(static_cast<sal_Int32>(30523), xShape->getSize().Width);
    CPPUNIT_ASSERT_EQUAL(static_cast<sal_Int32>(2604), xShape->getSize().Height);
}

CPPUNIT_TEST_FIXTURE(SdOOXMLExportTest4, testTdf132201EffectOrder)
{
    createSdImpressDoc("pptx/effectOrder.pptx");
    save(TestFilter::PPTX);
    xmlDocUniquePtr pXmlDocContent = parseExport(u"ppt/slides/slide1.xml"_ustr);
    assertXPathChildren(pXmlDocContent, "/p:sld/p:cSld/p:spTree/p:sp[3]/p:spPr/a:effectLst", 2);
    // The relative order of effects is important: glow must be before shadow
    CPPUNIT_ASSERT_EQUAL(0, getXPathPosition(pXmlDocContent,
                                             "/p:sld/p:cSld/p:spTree/p:sp[3]/p:spPr/a:effectLst",
                                             "glow"));
    CPPUNIT_ASSERT_EQUAL(1, getXPathPosition(pXmlDocContent,
                                             "/p:sld/p:cSld/p:spTree/p:sp[3]/p:spPr/a:effectLst",
                                             "outerShdw"));
}

CPPUNIT_TEST_FIXTURE(SdOOXMLExportTest4, testShapeSoftEdgeEffect)
{
    createSdImpressDoc("pptx/shape-soft-edges.pptx");
    saveAndReload(TestFilter::PPTX);
    auto xShapeProps(getShapeFromPage(0, 0));
    sal_Int32 nRadius = -1;
    xShapeProps->getPropertyValue(u"SoftEdgeRadius"_ustr) >>= nRadius;
    CPPUNIT_ASSERT_EQUAL(sal_Int32(635), nRadius); // 18 pt

    xShapeProps.set(getShapeFromPage(1, 0));
    xShapeProps->getPropertyValue(u"SoftEdgeRadius"_ustr) >>= nRadius;
    CPPUNIT_ASSERT_EQUAL(sal_Int32(353), nRadius); // 10 pt
}

CPPUNIT_TEST_FIXTURE(SdOOXMLExportTest4, testShapeShadowBlurEffect)
{
    createSdImpressDoc("pptx/shape-blur-effect.pptx");
    saveAndReload(TestFilter::PPTX);
    uno::Reference<beans::XPropertySet> xShape(getShapeFromPage(0, 0));
    bool bHasShadow = false;
    xShape->getPropertyValue(u"Shadow"_ustr) >>= bHasShadow;
    CPPUNIT_ASSERT(bHasShadow);
    sal_Int32 nRadius = -1;
    xShape->getPropertyValue(u"ShadowBlur"_ustr) >>= nRadius;
    CPPUNIT_ASSERT_EQUAL(sal_Int32(388), nRadius); // 11 pt
}

CPPUNIT_TEST_FIXTURE(SdOOXMLExportTest4, testTdf119223)
{
    createSdImpressDoc("odp/tdf119223.odp");
    save(TestFilter::PPTX);

    xmlDocUniquePtr pXmlDocRels = parseExport(u"ppt/slides/slide1.xml"_ustr);
    assertXPath(pXmlDocRels, "//p:cNvPr[@name='SomeCustomShape']");

    assertXPath(pXmlDocRels, "//p:cNvPr[@name='SomePicture']");

    assertXPath(pXmlDocRels, "//mc:Choice/p:sp/p:nvSpPr/p:cNvPr[@name='SomeFormula']");

    assertXPath(pXmlDocRels, "//p:cNvPr[@name='SomeLine']");

    assertXPath(pXmlDocRels, "//p:cNvPr[@name='SomeTextbox']");

    assertXPath(pXmlDocRels, "//p:cNvPr[@name='SomeTable']");

    assertXPath(pXmlDocRels, "//p:cNvPr[@name='SomeGroup']");
}

CPPUNIT_TEST_FIXTURE(SdOOXMLExportTest4, testTdf128213ShapeRot)
{
    createSdImpressDoc("pptx/tdf128213-shaperot.pptx");
    save(TestFilter::PPTX);

    xmlDocUniquePtr pXmlDocRels = parseExport(u"ppt/slides/slide1.xml"_ustr);

    assertXPath(pXmlDocRels, "/p:sld/p:cSld/p:spTree/p:sp/p:txBody/a:bodyPr/a:scene3d");
    assertXPath(pXmlDocRels,
                "/p:sld/p:cSld/p:spTree/p:sp/p:txBody/a:bodyPr/a:scene3d/a:camera/a:rot", "rev",
                u"5400000");
}

CPPUNIT_TEST_FIXTURE(SdOOXMLExportTest4, testTdf125560_textDeflate)
{
    createSdImpressDoc("pptx/ShapePlusImage.pptx");

    // This problem did not affect the pptx export, only the ODP so assert that
    save(TestFilter::ODP);

    xmlDocUniquePtr pXmlDocRels = parseExport(u"content.xml"_ustr);
    assertXPath(pXmlDocRels,
                "/office:document-content/office:body/office:presentation/draw:page/"
                "draw:custom-shape/draw:enhanced-geometry",
                "type", u"mso-spt161");
}

CPPUNIT_TEST_FIXTURE(SdOOXMLExportTest4, testTdf125560_textInflateTop)
{
    createSdImpressDoc("pptx/ShapeTextInflateTop.pptx");

    // This problem did not affect the pptx export, only the ODP so assert that
    save(TestFilter::ODP);

    xmlDocUniquePtr pXmlDocRels = parseExport(u"content.xml"_ustr);
    assertXPath(pXmlDocRels,
                "/office:document-content/office:body/office:presentation/draw:page/"
                "draw:custom-shape/draw:enhanced-geometry",
                "type", u"mso-spt164");
}

CPPUNIT_TEST_FIXTURE(SdOOXMLExportTest4, testTdf142235_TestPlaceholderTextAlignment)
{
    createSdImpressDoc("odp/placeholder-box-textalignment.odp");

    save(TestFilter::PPTX);

    xmlDocUniquePtr pXml1 = parseExport(u"ppt/slides/slide2.xml"_ustr);
    xmlDocUniquePtr pXml2 = parseExport(u"ppt/slides/slide3.xml"_ustr);

    // Without the fix in place many of these asserts failed, because alignment was bad.

    assertXPath(pXml1, "/p:sld/p:cSld/p:spTree/p:sp[2]/p:txBody/a:bodyPr", "anchor", u"t");
    assertXPath(pXml2, "/p:sld/p:cSld/p:spTree/p:sp[2]/p:txBody/a:bodyPr", "anchor", u"t");
}

CPPUNIT_TEST_FIXTURE(SdOOXMLExportTest4, testTdf96061_textHighlight)
{
    createSdImpressDoc("pptx/tdf96061.pptx");

    uno::Reference<beans::XPropertySet> xShape(getShapeFromPage(0, 0));
    uno::Reference<text::XTextRange> const xParagraph1(getParagraphFromShape(0, xShape));
    uno::Reference<text::XTextRange> xRun1(getRunFromParagraph(0, xParagraph1));
    uno::Reference<beans::XPropertySet> xPropSet1(xRun1, uno::UNO_QUERY_THROW);

    Color aColor;
    xPropSet1->getPropertyValue(u"CharBackColor"_ustr) >>= aColor;
    CPPUNIT_ASSERT_EQUAL(COL_YELLOW, aColor);

    uno::Reference<text::XTextRange> const xParagraph2(getParagraphFromShape(1, xShape));
    uno::Reference<text::XTextRange> xRun2(getRunFromParagraph(0, xParagraph2));
    uno::Reference<beans::XPropertySet> xPropSet2(xRun2, uno::UNO_QUERY_THROW);
    xPropSet2->getPropertyValue(u"CharBackColor"_ustr) >>= aColor;
    CPPUNIT_ASSERT_EQUAL(COL_AUTO, aColor);

    saveAndReload(TestFilter::PPTX);

    uno::Reference<beans::XPropertySet> xShape2(getShapeFromPage(0, 0));
    uno::Reference<text::XTextRange> const xParagraph3(getParagraphFromShape(0, xShape2));
    uno::Reference<text::XTextRange> xRun3(getRunFromParagraph(0, xParagraph3));
    uno::Reference<beans::XPropertySet> xPropSet3(xRun3, uno::UNO_QUERY_THROW);
    xPropSet3->getPropertyValue(u"CharBackColor"_ustr) >>= aColor;
    CPPUNIT_ASSERT_EQUAL(COL_YELLOW, aColor);

    uno::Reference<text::XTextRange> const xParagraph4(getParagraphFromShape(1, xShape2));
    uno::Reference<text::XTextRange> xRun4(getRunFromParagraph(0, xParagraph4));
    uno::Reference<beans::XPropertySet> xPropSet4(xRun4, uno::UNO_QUERY_THROW);
    xPropSet4->getPropertyValue(u"CharBackColor"_ustr) >>= aColor;
    CPPUNIT_ASSERT_EQUAL(COL_AUTO, aColor);
}

CPPUNIT_TEST_FIXTURE(SdOOXMLExportTest4, testTdf143222_embeddedWorksheet)
{
    // Check import of embedded worksheet in slide.

    createSdImpressDoc("pptx/tdf143222.pptx");

    const SdrPage* pPage = GetPage(1);
    const SdrOle2Obj* pOleObj = static_cast<SdrOle2Obj*>(pPage->GetObj(0));
    CPPUNIT_ASSERT_MESSAGE("no object", pOleObj != nullptr);

    // Without the fix we lost the graphic of ole object.
    const Graphic* pGraphic = pOleObj->GetGraphic();
    CPPUNIT_ASSERT_MESSAGE("no graphic", pGraphic != nullptr);
    CPPUNIT_ASSERT_MESSAGE("no graphic", !pGraphic->IsNone());

    // Check export of embedded worksheet in slide.
    saveAndReload(TestFilter::PPTX);

    pPage = GetPage(1);
    pOleObj = static_cast<SdrOle2Obj*>(pPage->GetObj(0));
    CPPUNIT_ASSERT_MESSAGE("no object after the export", pOleObj != nullptr);

    pGraphic = pOleObj->GetGraphic();
    CPPUNIT_ASSERT_MESSAGE("no graphic after the export", pGraphic != nullptr);
    CPPUNIT_ASSERT_MESSAGE("no graphic after the export", !pGraphic->IsNone());
}

CPPUNIT_TEST_FIXTURE(SdOOXMLExportTest4, testTdf143315)
{
    createSdImpressDoc("ppt/tdf143315-WordartWithoutBullet.ppt");

    save(TestFilter::PPTX);

    xmlDocUniquePtr pXml = parseExport(u"ppt/slides/slide1.xml"_ustr);

    // Without the fix in place, this would have failed with
    // - Expected:
    // - Actual  : 216000
    // - In <file:///tmp/lu161922zcvd.tmp>, XPath '/p:sld/p:cSld/p:spTree/p:sp/p:txBody/a:p/a:pPr' unexpected 'marL' attribute

    assertXPathNoAttribute(pXml, "/p:sld/p:cSld/p:spTree/p:sp/p:txBody/a:p/a:pPr", "marL");
    assertXPathNoAttribute(pXml, "/p:sld/p:cSld/p:spTree/p:sp/p:txBody/a:p/a:pPr", "indent");
    assertXPath(pXml, "/p:sld/p:cSld/p:spTree/p:sp/p:txBody/a:p/a:pPr/a:buClr", 0);
    assertXPath(pXml, "/p:sld/p:cSld/p:spTree/p:sp/p:txBody/a:p/a:pPr/a:buSzPct", 0);
    assertXPath(pXml, "/p:sld/p:cSld/p:spTree/p:sp/p:txBody/a:p/a:pPr/a:buFont", 0);
    assertXPath(pXml, "/p:sld/p:cSld/p:spTree/p:sp/p:txBody/a:p/a:pPr/a:buChar", 0);
}

CPPUNIT_TEST_FIXTURE(SdOOXMLExportTest4, testTdf147121)
{
    // Get the bugdoc
    createSdImpressDoc("pptx/tdf147121.pptx");

    // Get the second line props of the placeholder
    uno::Reference<drawing::XDrawPage> xPage(getPage(0));
    uno::Reference<beans::XPropertySet> xShape(xPage->getShapeByIndex(0), uno::UNO_QUERY_THROW);
    uno::Reference<beans::XPropertySet> xRun(
        getRunFromParagraph(2, getParagraphFromShape(0, xShape)), uno::UNO_QUERY_THROW);

    // Save the font size
    const auto nFontSizeBefore = xRun->getPropertyValue(u"CharHeight"_ustr).get<float>() * 100;

    save(TestFilter::PPTX);

    // Parse the export
    xmlDocUniquePtr pXml = parseExport(u"ppt/slides/slide1.xml"_ustr);
    const auto nFontSizeAfter
        = getXPath(pXml, "/p:sld/p:cSld/p:spTree/p:sp/p:txBody/a:p/a:br[1]/a:rPr", "sz").toFloat();

    // The font size was not saved before now it must be equal with the saved one.
    CPPUNIT_ASSERT_EQUAL_MESSAGE("Unexpected font size", nFontSizeBefore, nFontSizeAfter);
}

CPPUNIT_TEST_FIXTURE(SdOOXMLExportTest4, testTdf140912_PicturePlaceholder)
{
    // Given a graphic placeholder with a custom prompt:
    createSdImpressDoc("pptx/tdfpictureplaceholder.pptx");

    awt::Size aSizeBefore;
    awt::Point aPosBefore;
    {
        uno::Reference<beans::XPropertySet> xShapeProps(getShapeFromPage(0, 0));
        bool isEmptyPresentationObject = false;
        // Without the fix, it would not be imported as empty presentation object;
        // the text would be treated as its content.
        xShapeProps->getPropertyValue(u"IsEmptyPresentationObject"_ustr)
            >>= isEmptyPresentationObject;
        CPPUNIT_ASSERT(isEmptyPresentationObject);

        // The slide-side shape does not carry the layout's prompt; only the layout placeholder
        // does. See testPicturePlaceholderCustomPromptText for the prompt itself.

        auto xShape = xShapeProps.queryThrow<drawing::XShape>();
        aSizeBefore = xShape->getSize();
        aPosBefore = xShape->getPosition();
    }

    // The picture placeholder must round-trip with its size and position, and must remain visible.
    saveAndReload(TestFilter::PPTX);

    {
        // After reload, the saved markup should be <p:sp> with <p:ph type="pic"/> and its own
        // geometry. Relying on the layout to supply the geometry instead left the placeholder
        // 0x0 whenever the slide's layout placeholder could not be resolved on reimport.
        xmlDocUniquePtr pXmlDoc = parseExport(u"ppt/slides/slide1.xml"_ustr);
        assertXPath(pXmlDoc, "/p:sld/p:cSld/p:spTree/p:sp/p:nvSpPr/p:nvPr/p:ph", "type", u"pic");
        assertXPath(pXmlDoc, "/p:sld/p:cSld/p:spTree/p:sp/p:spPr/a:xfrm/a:ext", "cx", u"6635520");

        uno::Reference<beans::XPropertySet> xShapeProps(getShapeFromPage(0, 0));
        bool bEmpty = false;
        xShapeProps->getPropertyValue(u"IsEmptyPresentationObject"_ustr) >>= bEmpty;
        CPPUNIT_ASSERT(bEmpty);

        auto xShape = xShapeProps.queryThrow<drawing::XShape>();
        const awt::Size aSizeAfter(xShape->getSize());
        const awt::Point aPosAfter(xShape->getPosition());

        // Size and position must survive the round-trip. Without proper layout inheritance in the
        // reimport path the shape would be 0x0 at (0, 0) and visually disappear.
        CPPUNIT_ASSERT_DOUBLES_EQUAL(aSizeBefore.Width, aSizeAfter.Width, 1);
        CPPUNIT_ASSERT_DOUBLES_EQUAL(aSizeBefore.Height, aSizeAfter.Height, 1);
        CPPUNIT_ASSERT_DOUBLES_EQUAL(aPosBefore.X, aPosAfter.X, 1);
        CPPUNIT_ASSERT_DOUBLES_EQUAL(aPosBefore.Y, aPosAfter.Y, 1);
    }
}

CPPUNIT_TEST_FIXTURE(SdOOXMLExportTest4, testNoPicPlaceholderOnSlideMaster)
{
    // Given a deck whose only layout carries a picture placeholder, so on import the placeholder
    // lands on the Impress master page:
    createSdImpressDoc("pptx/tdfpictureplaceholder.pptx");
    save(TestFilter::PPTX);

    // A slide master takes only title, body, dt, ftr and sldNum placeholders. Without the
    // accompanying fix the master carried <p:ph type="pic"/> and PowerPoint refused to open the
    // saved file at all, reporting it as corrupted and unreadable.
    xmlDocUniquePtr pMaster = parseExport(u"ppt/slideMasters/slideMaster1.xml"_ustr);
    assertXPath(pMaster, "/p:sldMaster/p:cSld/p:spTree/p:sp/p:nvSpPr/p:nvPr/p:ph[@type='pic']", 0);
}

CPPUNIT_TEST_FIXTURE(SdOOXMLExportTest4, testPicPlaceholderMovedToLayout)
{
    // Given a deck of one master and one layout, so the master page's own shapes go into the
    // p:sldMaster part and the layout gets none of them:
    createSdImpressDoc("pptx/picture-placeholder-one-layout.pptx");
    save(TestFilter::PPTX);

    // The picture placeholder still goes on the layout, which is where a slide resolves what it
    // inherits. Without the accompanying fix it had nowhere to go but the slide master, which may
    // not carry one, and PowerPoint refused to open the file.
    xmlDocUniquePtr pLayout = parseExportedLayoutNamed(u"Picture placeholder");
    assertXPath(pLayout, "/p:sldLayout/p:cSld/p:spTree/p:sp/p:nvSpPr/p:nvPr/p:ph[@type='pic']", 1);

    xmlDocUniquePtr pMaster2 = parseExport(u"ppt/slideMasters/slideMaster1.xml"_ustr);
    assertXPath(pMaster2, "/p:sldMaster/p:cSld/p:spTree/p:sp/p:nvSpPr/p:nvPr/p:ph[@type='pic']", 0);

    xmlDocUniquePtr pSlide = parseExport(u"ppt/slides/slide1.xml"_ustr);
    assertXPath(pSlide, "/p:sld/p:cSld/p:spTree/p:sp/p:nvSpPr/p:nvPr/p:ph[@type='pic']", 1);
}

CPPUNIT_TEST_FIXTURE(SdOOXMLExportTest4, testSlideShowsMasterCustomPrompt)
{
    // Given a layout whose picture placeholder authored a prompt:
    createSdImpressDoc("pptx/picture-placeholder-custom-prompt.pptx");

    // The slide's own placeholder shows it too. PlaceholderText is what the user reads on the
    // slide; without the accompanying fix the slide ignored the layout and showed Impress's own
    // resource string instead, so the layout and the slide disagreed about the same placeholder.
    // The placeholder is looked up by what it is, not by where it sits: which shape comes first on
    // the slide is not what this test is about.
    SdPage* pPage = getSdDocShell()->GetDoc()->GetSdPage(0, PageKind::Standard);
    SdrObject* pPlaceholder = pPage->GetPresObj(PresObjKind::Graphic);
    CPPUNIT_ASSERT_MESSAGE("no picture placeholder on the slide", pPlaceholder);
    auto xShapeProps = GetXShapeForSdrObject(pPlaceholder).queryThrow<beans::XPropertySet>();

    OUString aPlaceholderText;
    CPPUNIT_ASSERT(xShapeProps->getPropertyValue(u"PlaceholderText"_ustr) >>= aPlaceholderText);
    CPPUNIT_ASSERT_EQUAL(u"Custom prompt to insert an image"_ustr, aPlaceholderText);
}

CPPUNIT_TEST_FIXTURE(SdOOXMLExportTest4, testMediaPlaceholder)
{
    // Given a deck with an empty media placeholder on a slide, inheriting from its layout:
    createSdImpressDoc("pptx/media-placeholder.pptx");
    save(TestFilter::PPTX);

    // It keeps its placeholder identity on both levels. Without the accompanying fix the layout
    // one degraded to <p:ph type="body"/>, and the slide one was written as a real media object,
    // a <p:pic> with the internal placeholder icon embedded as its <a:blipFill>. The layout
    // carries the header and footer placeholders too, so select the media one.
    xmlDocUniquePtr pLayout = parseExportedLayoutNamed(u"Media placeholder");
    assertXPath(pLayout, "/p:sldLayout/p:cSld/p:spTree/p:sp[p:nvSpPr/p:nvPr/p:ph/@type='media']",
                1);

    xmlDocUniquePtr pSlide = parseExport(u"ppt/slides/slide1.xml"_ustr);
    assertXPath(pSlide, "/p:sld/p:cSld/p:spTree/p:sp[p:nvSpPr/p:nvPr/p:ph/@type='media']", 1);
    assertXPath(pSlide, "/p:sld/p:cSld/p:spTree/p:pic", 0);
}

CPPUNIT_TEST_FIXTURE(SdOOXMLExportTest4, testPicturePlaceholderCustomPromptText)
{
    // Given one layout whose picture placeholder authored a prompt, and another whose
    // picture placeholder authored none:
    createSdImpressDoc("pptx/picture-placeholder-custom-prompt.pptx");
    save(TestFilter::PPTX);

    static constexpr OString aPicPlaceholder(
        "/p:sldLayout/p:cSld/p:spTree/p:sp[p:nvSpPr/p:nvPr/p:ph/@type='pic']"_ostr);

    // The authored prompt survives. Without the accompanying fix it was replaced by Impress's
    // own localized resource, since a slide layout arrives as a master page and the shown text
    // was only ever set off a master.
    xmlDocUniquePtr pAuthored = parseExportedLayoutNamed(u"Picture placeholder, custom prompt");
    assertXPath(pAuthored, aPicPlaceholder + "/p:nvSpPr/p:nvPr/p:ph", "hasCustomPrompt", u"1");
    assertXPathContent(pAuthored, aPicPlaceholder + "/p:txBody/a:p/a:r/a:t",
                       u"Custom prompt to insert an image");

    // The one with no authored prompt writes no text, rather than that same resource string
    // written out as if the document had contained it. Its body properties stay: a reader needs
    // the insets and the anchor whether or not there is anything in the box yet.
    xmlDocUniquePtr pDefault = parseExportedLayoutNamed(u"Picture with Caption");
    assertXPath(pDefault, aPicPlaceholder, 1);
    assertXPath(pDefault, aPicPlaceholder + "/p:txBody/a:bodyPr", 1);
    assertXPath(pDefault, aPicPlaceholder + "/p:txBody/a:p", 1);
    assertXPath(pDefault, aPicPlaceholder + "/p:txBody/a:p/a:r", 0);
    // The paragraph still states what text put there would look like
    assertXPath(pDefault, aPicPlaceholder + "/p:txBody/a:p/a:endParaRPr", 1);
}

CPPUNIT_TEST_FIXTURE(SdOOXMLExportTest4, testEmptyTitlePlaceholderFormatting)
{
    // Given a slide holding a title placeholder nothing was typed into, which its layout formats
    // 22pt in the light scheme colour, not bold, indented:
    createSdImpressDoc("pptx/empty-title-placeholder.pptx");
    save(TestFilter::PPTX);

    static constexpr OString aTitle(
        "/p:sld/p:cSld/p:spTree/p:sp[p:nvSpPr/p:nvPr/p:ph/@type='title']/p:txBody/a:p"_ostr);
    xmlDocUniquePtr pSlide = parseExport(u"ppt/slides/slide1.xml"_ustr);

    // Without the fix the paragraph was written bare, and PowerPoint showed the title
    // bold black at 17pt, not white at 22pt
    assertXPath(pSlide, aTitle + "/a:pPr", "marL", u"717480");
    assertXPath(pSlide, aTitle + "/a:endParaRPr", "sz", u"2200");
    assertXPath(pSlide, aTitle + "/a:endParaRPr", "b", u"0");
    assertXPath(pSlide, aTitle + "/a:endParaRPr/a:solidFill/a:schemeClr", "val", u"lt1");

    // The prompt shown in it is Impress's own, and stays out of the file
    assertXPath(pSlide, aTitle + "/a:r", 0);
}

CPPUNIT_TEST_FIXTURE(SdOOXMLExportTest4, testEnhancedPathViewBox)
{
    createSdImpressDoc("odp/tdf147978_enhancedPath_viewBox.odp");
    saveAndReload(TestFilter::PPTX);
    auto xShapeProps(getShapeFromPage(0, 0));
    awt::Rectangle aBoundRectangle;
    xShapeProps->getPropertyValue(u"BoundRect"_ustr) >>= aBoundRectangle;
    // The shape has a Bézier curve which does not touch the right edge. Prior to the fix the curve
    // was stretched to touch the edge, resulting in 5098 curve width instead of 2045.
    CPPUNIT_ASSERT_EQUAL(sal_Int32(2045), aBoundRectangle.Width);
}

CPPUNIT_TEST_FIXTURE(SdOOXMLExportTest4, testTdf74670)
{
    createSdImpressDoc("odp/tdf74670.odp");
    save(TestFilter::PPTX);

    uno::Reference<packages::zip::XZipFileAccess> xNameAccess
        = packages::zip::ZipFileAccess::createWithURL(comphelper::getComponentContext(m_xSFactory),
                                                      maTempFile.GetURL());
    const cpo::uno::Sequence<OUString> aNames(xNameAccess->getElementNames());
    int nImageFiles = 0;
    for (const auto& rElementName : aNames)
        if (rElementName.startsWith("ppt/media/image"))
            nImageFiles++;

    // Without the accompanying fix in place, this test would have failed with:
    // - Expected: 1
    // - Actual  : 2
    // i.e. the embedded picture would have been saved twice.
    CPPUNIT_ASSERT_EQUAL(1, nImageFiles);
}

CPPUNIT_TEST_FIXTURE(SdOOXMLExportTest4, testTdf109169_OctagonBevel)
{
    // The document has a shape 'Octagon Bevel'. It consists of an octagon with 8 points and eight
    // facets with 4 points each, total 8+8*4=40 points. Without the patch it was exported as
    // rectangle and thus had 4 points.

    createSdImpressDoc("odp/tdf109169_Octagon.odp");
    saveAndReload(TestFilter::PPTX);

    auto xPropSet(getShapeFromPage(0, 0));
    auto aGeomPropSeq = xPropSet->getPropertyValue(u"CustomShapeGeometry"_ustr)
                            .get<cpo::uno::Sequence<beans::PropertyValue>>();
    comphelper::SequenceAsHashMap aCustomShapeGeometry(aGeomPropSeq);
    auto aPathSeq((aCustomShapeGeometry[u"Path"_ustr]).get<cpo::uno::Sequence<beans::PropertyValue>>());
    comphelper::SequenceAsHashMap aPath(aPathSeq);
    auto aCoordinates((aPath[u"Coordinates"_ustr])
                          .get<cpo::uno::Sequence<drawing::EnhancedCustomShapeParameterPair>>());
    CPPUNIT_ASSERT_EQUAL(sal_Int32(40), aCoordinates.getLength());
}

CPPUNIT_TEST_FIXTURE(SdOOXMLExportTest4, testTdf109169_DiamondBevel)
{
    // The document has a shape 'Diamond Bevel'. It consists of a diamond with 4 points and four
    // facets with 4 points each, total 4+4*4=20 points. Without the patch it was exported as
    // rectangle and thus had 4 points.

    createSdImpressDoc("odp/tdf109169_Diamond.odp");
    saveAndReload(TestFilter::PPTX);

    auto xPropSet(getShapeFromPage(0, 0));
    auto aGeomPropSeq = xPropSet->getPropertyValue(u"CustomShapeGeometry"_ustr)
                            .get<cpo::uno::Sequence<beans::PropertyValue>>();
    comphelper::SequenceAsHashMap aCustomShapeGeometry(aGeomPropSeq);
    auto aPathSeq((aCustomShapeGeometry[u"Path"_ustr]).get<cpo::uno::Sequence<beans::PropertyValue>>());
    comphelper::SequenceAsHashMap aPath(aPathSeq);
    auto aCoordinates((aPath[u"Coordinates"_ustr])
                          .get<cpo::uno::Sequence<drawing::EnhancedCustomShapeParameterPair>>());
    CPPUNIT_ASSERT_EQUAL(sal_Int32(20), aCoordinates.getLength());
}

CPPUNIT_TEST_FIXTURE(SdOOXMLExportTest4, testTdf144092_emptyShapeTextProps)
{
    // Document contains one shape and one table. Both without any text but with
    // text properties contained inside endParaRPr - The import and export
    // of endParaRPr for empty cells and shapes are tested here
    createSdImpressDoc("pptx/tdf144092-emptyShapeTextProps.pptx");
    saveAndReload(TestFilter::PPTX);

    Color aColor;
    // check text properties of empty shape
    uno::Reference<beans::XPropertySet> xRectShapeProps(getShapeFromPage(1, 0));
    CPPUNIT_ASSERT_EQUAL(u"Calibri"_ustr,
                         xRectShapeProps->getPropertyValue(u"CharFontName"_ustr).get<OUString>());
    CPPUNIT_ASSERT_EQUAL(float(196),
                         xRectShapeProps->getPropertyValue(u"CharHeight"_ustr).get<float>());
    xRectShapeProps->getPropertyValue(u"CharColor"_ustr) >>= aColor;
    CPPUNIT_ASSERT_EQUAL(Color(0x70AD47), aColor);

    const SdrPage* pPage = GetPage(1);
    sdr::table::SdrTableObj* pTableObj = dynamic_cast<sdr::table::SdrTableObj*>(pPage->GetObj(0));
    CPPUNIT_ASSERT(pTableObj);
    uno::Reference<table::XCellRange> xTable(pTableObj->getTable(), uno::UNO_QUERY_THROW);
    uno::Reference<beans::XPropertySet> xCell;

    // check text properties of empty cells
    xCell.set(xTable->getCellByPosition(0, 0), uno::UNO_QUERY_THROW);
    xCell->getPropertyValue(u"CharColor"_ustr) >>= aColor;
    CPPUNIT_ASSERT_EQUAL(COL_WHITE, aColor);

    xCell.set(xTable->getCellByPosition(0, 1), uno::UNO_QUERY_THROW);
    xCell->getPropertyValue(u"CharColor"_ustr) >>= aColor;
    CPPUNIT_ASSERT_EQUAL(Color(0x70AD47), aColor);
    CPPUNIT_ASSERT_EQUAL(float(96), xCell->getPropertyValue(u"CharHeight"_ustr).get<float>());
}

CPPUNIT_TEST_FIXTURE(SdOOXMLExportTest4, testTdf149551_tbrl90)
{
    // The document contains a shape with writing mode TB_RL90. That is the same as vert="vert" in
    // OOXML. Without the patch it was not possible to use this writing mode at all.

    createSdImpressDoc("odp/tdf149551_tbrl90.odp");

    // Test, that the shape has writing mode TB_RL90.
    uno::Reference<beans::XPropertySet> xShapeProps(getShapeFromPage(0, 0));
    sal_Int16 eWritingMode;
    xShapeProps->getPropertyValue(u"WritingMode"_ustr) >>= eWritingMode;
    CPPUNIT_ASSERT_EQUAL(text::WritingMode2::TB_RL90, eWritingMode);

    // Test, that it is exported to vert="vert"
    save(TestFilter::PPTX);
    xmlDocUniquePtr pXmlDoc = parseExport(u"ppt/slides/slide1.xml"_ustr);
    assertXPath(pXmlDoc, "//a:bodyPr", "vert", u"vert");

    // Test, that the shape has writing mode TB_RL90 after read from pptx
    uno::Reference<beans::XPropertySet> xShapeProps2(getShapeFromPage(0, 0));
    sal_Int16 eWritingMode2;
    xShapeProps2->getPropertyValue(u"WritingMode"_ustr) >>= eWritingMode2;
    CPPUNIT_ASSERT_EQUAL(text::WritingMode2::TB_RL90, eWritingMode2);

    // Test, that it is written to odp with loext:writing-mode="tb-rl90"
    save(TestFilter::ODP);
    pXmlDoc = parseExport(u"content.xml"_ustr);
    assertXPath(
        pXmlDoc,
        "//style:style[@style:name='gr1']/style:graphic-properties[@loext:writing-mode='tb-rl90']");
}

CPPUNIT_TEST_FIXTURE(SdOOXMLExportTest4, testTdf149551_btlr)
{
    // The document contains a shape with writing mode BT_LR. That is the same as vert="vert270" in
    // OOXML. Without the patch it was not possible to use this writing mode at all for shapes.

    createSdImpressDoc("odp/tdf149551_btlr.odp");

    // Test, that the shape has writing mode BT_LR.
    uno::Reference<beans::XPropertySet> xShapeProps(getShapeFromPage(0, 0));
    sal_Int16 eWritingMode;
    xShapeProps->getPropertyValue(u"WritingMode"_ustr) >>= eWritingMode;
    CPPUNIT_ASSERT_EQUAL(text::WritingMode2::BT_LR, eWritingMode);

    // Test, that it is exported to vert="vert270"
    save(TestFilter::PPTX);
    xmlDocUniquePtr pXmlDoc = parseExport(u"ppt/slides/slide1.xml"_ustr);
    assertXPath(pXmlDoc, "//a:bodyPr", "vert", u"vert270");

    // Test, that the shape has writing mode BT_LR after read from pptx
    uno::Reference<beans::XPropertySet> xShapeProps2(getShapeFromPage(0, 0));
    sal_Int16 eWritingMode2;
    xShapeProps2->getPropertyValue(u"WritingMode"_ustr) >>= eWritingMode2;
    CPPUNIT_ASSERT_EQUAL(text::WritingMode2::BT_LR, eWritingMode2);

    // Test, that it is written to odp with loext:writing-mode="bt-lr"
    save(TestFilter::ODP);
    pXmlDoc = parseExport(u"content.xml"_ustr);
    assertXPath(
        pXmlDoc,
        "//style:style[@style:name='gr1']/style:graphic-properties[@loext:writing-mode='bt-lr']");
}

CPPUNIT_TEST_FIXTURE(SdOOXMLExportTest4, testTdf94122_autoColor)
{
    // Document contains three pages, with different scenarios for automatic
    // color export to pptx.
    // - First page: Page background light, automatic colored text on a FillType_NONE shape
    // - Second page: Page background dark, automatic colored text on a FillType_NONE shape
    // - Third page: Page background light, automatic colored text on a dark colored fill
    //   and another automatic colored text on a light colored fill

    createSdImpressDoc("odp/tdf94122_autocolor.odp");

    save(TestFilter::PPTX);

    // Without the accompanying fix in place, these tests would have failed with:
    // - Expected: 1
    // - Actual  : 0
    // - In ..., XPath '/p:sld/p:cSld/p:spTree/p:sp/p:txBody/a:p/a:r/a:rPr/a:solidFill/a:srgbClr' number of nodes is incorrect
    // i.e. automatic color wasn't resolved & exported

    xmlDocUniquePtr pXmlDocContent1 = parseExport(u"ppt/slides/slide1.xml"_ustr);
    assertXPath(pXmlDocContent1,
                "/p:sld/p:cSld/p:spTree/p:sp/p:txBody/a:p/a:r/a:rPr/a:solidFill/a:srgbClr", "val",
                u"000000");

    xmlDocUniquePtr pXmlDocContent2 = parseExport(u"ppt/slides/slide2.xml"_ustr);
    assertXPathInsensitive(
        pXmlDocContent2, "/p:sld/p:cSld/p:spTree/p:sp/p:txBody/a:p/a:r/a:rPr/a:solidFill/a:srgbClr",
        "val", u"ffffff");

    xmlDocUniquePtr pXmlDocContent3 = parseExport(u"ppt/slides/slide3.xml"_ustr);
    assertXPathInsensitive(
        pXmlDocContent3,
        "/p:sld/p:cSld/p:spTree/p:sp[1]/p:txBody/a:p/a:r/a:rPr/a:solidFill/a:srgbClr", "val",
        u"ffffff");
    assertXPath(pXmlDocContent3,
                "/p:sld/p:cSld/p:spTree/p:sp[2]/p:txBody/a:p/a:r/a:rPr/a:solidFill/a:srgbClr",
                "val", u"000000");
}

CPPUNIT_TEST_FIXTURE(SdOOXMLExportTest4, testTdf124333)
{
    // Document contains one rectangle and one embedded OLE object.

    createSdImpressDoc("pptx/ole.pptx");

    // Without the fix in place, the number of shapes was 3.
    CPPUNIT_ASSERT_EQUAL_MESSAGE("number of shapes is incorrect", sal_Int32(2),
                                 getPage(0)->getCount());

    saveAndReload(TestFilter::PPTX);

    // Check number of shapes after export.
    CPPUNIT_ASSERT_EQUAL_MESSAGE("number of shapes is incorrect after export", sal_Int32(2),
                                 getPage(0)->getCount());
}

CPPUNIT_TEST_FIXTURE(SdOOXMLExportTest4, testAutofittedTextboxIndent)
{
    createSdImpressDoc("odp/autofitted-textbox-indent.odp");

    save(TestFilter::PPTX);

    // Check that the indent hasn't changed and wasn't scaled when exporting
    // (the behaviour changed).

    xmlDocUniquePtr pXmlDocContent1 = parseExport(u"ppt/slides/slide1.xml"_ustr);
    assertXPath(pXmlDocContent1, "/p:sld/p:cSld/p:spTree/p:sp/p:txBody/a:p[1]/a:pPr", "marL",
                u"1080000");
}

CPPUNIT_TEST_FIXTURE(SdOOXMLExportTest4, testTdf151622_oleIcon)
{
    createSdImpressDoc("odp/ole_icon.odp");

    save(TestFilter::PPTX);

    xmlDocUniquePtr pXml = parseExport(u"ppt/slides/slide1.xml"_ustr);

    // Without the accompanying fix in place, this test would have failed with:
    // - Expression: prop
    // - In ..., XPath '//p:oleObj' no attribute 'showAsIcon' exist
    // i.e. show as icon option wasn't exported.
    assertXPath(pXml, "//p:oleObj", "showAsIcon", u"1");
}

CPPUNIT_TEST_FIXTURE(SdOOXMLExportTest4, testTdf152436)
{
    createSdImpressDoc("pptx/ole-emf_min.pptx");
    saveAndReload(TestFilter::PPTX);

    // Check number of shapes after export.
    CPPUNIT_ASSERT_EQUAL(sal_Int32(1), getPage(0)->getCount());
}

CPPUNIT_TEST_FIXTURE(SdOOXMLExportTest4, testLinkedOLE)
{
    // The linked OLE object needs its link completed during load so it can
    // be exported. Use FULL_UPDATE since the default test mode defers links.
    cpo::uno::Sequence<beans::PropertyValue> aParams = {
        comphelper::makePropertyValue(u"UpdateDocMode"_ustr,
                                      sal_Int16(css::document::UpdateDocMode::FULL_UPDATE)),
    };
    loadWithParams(createFileURL(u"odp/linked_ole.odp"), aParams);

    save(TestFilter::PPTX);

    xmlDocUniquePtr pXml = parseExport(u"ppt/slides/slide1.xml"_ustr);

    // Without the accompanying fix in place, this test would have failed with:
    // - Expected: 1
    // - Actual  : 0
    // - In<>, XPath '//p:oleObj' number of nodes is incorrect
    // i.e. the linked ole object wasn't exported.
    assertXPath(pXml, "//p:oleObj", 1);
}

CPPUNIT_TEST_FIXTURE(SdOOXMLExportTest4, testTdf102261_testParaTabStopDefaultDistance)
{
    createSdImpressDoc("pptx/tdf102261_testParaTabStopDefaultDistance.pptx");
    saveAndReload(TestFilter::PPTX);

    uno::Reference<beans::XPropertySet> xShape(getShapeFromPage(0, 0));
    {
        uno::Reference<beans::XPropertySet> xPropSet(getParagraphFromShape(0, xShape),
                                                     uno::UNO_QUERY_THROW);
        CPPUNIT_ASSERT_EQUAL(
            sal_Int32{ 1270 },
            xPropSet->getPropertyValue(u"ParaTabStopDefaultDistance"_ustr).get<sal_Int32>());
    }
    {
        uno::Reference<beans::XPropertySet> xPropSet(getParagraphFromShape(1, xShape),
                                                     uno::UNO_QUERY_THROW);
        CPPUNIT_ASSERT_EQUAL(
            sal_Int32{ 2540 },
            xPropSet->getPropertyValue(u"ParaTabStopDefaultDistance"_ustr).get<sal_Int32>());
    }
}

CPPUNIT_TEST_FIXTURE(SdOOXMLExportTest4, testNotesAuthorDate)
{
    createSdImpressDoc("pptx/pres-with-notes.pptx");

    using ScriptingCfg = officecfg::Office::Common::Security::Scripting;
    ScopedConfigValue<ScriptingCfg::RemovePersonalInfoOnSaving> aCfg1(true);
    {
        // 1. Remove all personal info, but keep note info
        ScopedConfigValue<ScriptingCfg::KeepNoteAuthorDateInfoOnSaving> aCfg2(true);

        saveAndReload(TestFilter::PPTX);

        xmlDocUniquePtr pXml = parseExport(u"ppt/commentAuthors.xml"_ustr);
        assertXPath(pXml, "/p:cmAuthorLst/p:cmAuthor[@id=0]", "name", u"Hans Wurst");
        assertXPath(pXml, "/p:cmAuthorLst/p:cmAuthor[@id=1]", "name", u"Max Muster");

        pXml = parseExport(u"ppt/comments/comment1.xml"_ustr);
        assertXPath(pXml, "/p:cmLst/p:cm", "dt", u"2024-06-13T12:03:08.000000000");
    }

    {
        // 2. Remove all personal info
        ScopedConfigValue<ScriptingCfg::KeepNoteAuthorDateInfoOnSaving> aCfg2(false);
        saveAndReload(TestFilter::PPTX);

        xmlDocUniquePtr pXml = parseExport(u"ppt/commentAuthors.xml"_ustr);
        assertXPath(pXml, "/p:cmAuthorLst/p:cmAuthor[@id=0]", "name", u"Author1");
        assertXPath(pXml, "/p:cmAuthorLst/p:cmAuthor[@id=1]", "name", u"Author2");

        pXml = parseExport(u"ppt/comments/comment1.xml"_ustr);
        assertXPathNoAttribute(pXml, "/p:cmLst/p:cm", "dt");
    }
}

CPPUNIT_TEST_FIXTURE(SdOOXMLExportTest4, testNotesAuthorDateModern)
{
    // The newer comment part leaves out the same personal information as the older one: the
    // moment each comment was written, and the names and initials that would name the authors.
    createSdImpressDoc("pptx/pres-with-notes.pptx");
    // Saved as ODF, the presentation no longer records that its comments were in the older
    // part, so they go into the newer one. Comments in ODF are written in the officeooo
    // namespace, which does not pass export validation.
    skipValidation();
    saveAndReload(TestFilter::ODP);

    using ScriptingCfg = officecfg::Office::Common::Security::Scripting;
    ScopedConfigValue<ScriptingCfg::RemovePersonalInfoOnSaving> aCfg1(true);
    ScopedConfigValue<ScriptingCfg::KeepNoteAuthorDateInfoOnSaving> aCfg2(false);
    save(TestFilter::PPTX);

    xmlDocUniquePtr pXml = parseExport(u"ppt/comments/modernComment_1.xml"_ustr);
    assertXPathNoAttribute(pXml, "/p188:cmLst/p188:cm", "created");
    pXml = parseExport(u"ppt/authors.xml"_ustr);
    assertXPath(pXml, "/p188:authorLst/p188:author[@name='Author1']", "initials", u"A1");
    assertXPath(pXml, "/p188:authorLst/p188:author[@name='Author2']", "initials", u"A2");
}

CPPUNIT_TEST_FIXTURE(SdOOXMLExportTest4, testModernCommentAnchor)
{
    // Each comment names the slide it is on, the slide refers to its comment part, and each
    // author has an account. A PPTX reader rejects the comment part without these and asks to
    // repair the file.
    createSdImpressDoc("pptx/pres-with-notes.pptx");
    // Saved as ODF, the presentation no longer records that its comments were in the older
    // part, so they go into the newer one. Comments in ODF are written in the officeooo
    // namespace, which does not pass export validation.
    skipValidation();
    saveAndReload(TestFilter::ODP);
    save(TestFilter::PPTX);

    xmlDocUniquePtr pPresentation = parseExport(u"ppt/presentation.xml"_ustr);
    for (int nSlide : { 1, 2 })
    {
        const OUString aSlide = OUString::number(nSlide);
        const OUString aSlideId = getXPath(
            pPresentation, "/p:presentation/p:sldIdLst/p:sldId[" + OString::number(nSlide) + "]",
            "id");

        xmlDocUniquePtr pSlide = parseExport("ppt/slides/slide" + aSlide + ".xml");
        const OUString aCreationId
            = getXPath(pSlide, "/p:sld/p:extLst/p:ext/p14:creationId", "val");
        const OUString aRelationId
            = getXPath(pSlide, "/p:sld/p:extLst/p:ext/p188:commentRel", "id");

        xmlDocUniquePtr pRelations = parseExport("ppt/slides/_rels/slide" + aSlide + ".xml.rels");
        assertXPath(pRelations,
                    "/rels:Relationships/rels:Relationship[@Id='" + aRelationId.toUtf8() + "']",
                    "Target", Concat2View("../comments/modernComment_" + aSlide + ".xml"));
        // Without the accompanying fix in place, this test would have failed with an expected 0
        // and an actual 1: the older comment part was written beside the newer one, and a reader
        // that knows both showed every comment twice.
        assertXPath(pRelations,
                    "/rels:Relationships/rels:Relationship[@Type='http://schemas.openxmlformats.org/"
                    "officeDocument/2006/relationships/comments']",
                    0);

        // Without the accompanying fix in place, this test would have failed: the entry had no
        // anchor at all.
        xmlDocUniquePtr pComments = parseExport("ppt/comments/modernComment_" + aSlide + ".xml");
        assertXPath(pComments, "/p188:cmLst/p188:cm/pc:sldMkLst/pc:docMk", 1);
        assertXPath(pComments, "/p188:cmLst/p188:cm/pc:sldMkLst/pc:sldMk", "cId", aCreationId);
        assertXPath(pComments, "/p188:cmLst/p188:cm/pc:sldMkLst/pc:sldMk", "sldId", aSlideId);
    }

    xmlDocUniquePtr pAuthors = parseExport(u"ppt/authors.xml"_ustr);
    assertXPath(pAuthors, "/p188:authorLst/p188:author[@name='Hans Wurst']", "userId",
                u"Hans Wurst");
    assertXPath(pAuthors, "/p188:authorLst/p188:author[@name='Hans Wurst']", "providerId",
                u"None");
}

CPPUNIT_TEST_FIXTURE(SdOOXMLExportTest4, testTableCellVerticalPropertyRoundtrip)
{
    createSdImpressDoc("pptx/tcPr-vert-roundtrip.pptx");
    saveAndReload(TestFilter::PPTX);

    xmlDocUniquePtr pXml = parseExport(u"ppt/slides/slide1.xml"_ustr);

    assertXPath(pXml, "(//a:tcPr)[1]", "vert", u"vert");
    assertXPath(pXml, "(//a:tcPr)[2]", "vert", u"vert270");
    assertXPath(pXml, "(//a:tcPr)[3]", "vert", u"wordArtVert");
}

CPPUNIT_TEST_FIXTURE(SdOOXMLExportTest4, testTdf157740_slideMasters)
{
    createSdImpressDoc("pptx/tdf157740.pptx");
    saveAndReload(TestFilter::PPTX);

    // The original file has 1 slide master and 7 slide layouts in that master
    xmlDocUniquePtr pXmlDocContent = parseExport(u"ppt/presentation.xml"_ustr);
    assertXPath(pXmlDocContent, "/p:presentation/p:sldMasterIdLst/p:sldMasterId", 1);

    pXmlDocContent = parseExport(u"ppt/slideMasters/slideMaster1.xml"_ustr);
    assertXPath(pXmlDocContent, "/p:sldMaster/p:sldLayoutIdLst/p:sldLayoutId", 7);
}

CPPUNIT_TEST_FIXTURE(SdOOXMLExportTest4, testNotesMasterThemeNoAfterDeduplicatedMasters)
{
    createSdImpressDoc("n759180.pptx");
    save(TestFilter::PPTX);

    xmlDocUniquePtr pXmlDocContent = parseExport(u"ppt/presentation.xml"_ustr);
    assertXPath(pXmlDocContent, "/p:presentation/p:sldMasterIdLst/p:sldMasterId", 1);

    xmlDocUniquePtr pXmlDocRels = parseExport(u"ppt/slideMasters/_rels/slideMaster1.xml.rels"_ustr);
    assertXPath(pXmlDocRels,
                "/rels:Relationships/rels:Relationship[@Type='http://schemas.openxmlformats.org/"
                "officeDocument/2006/relationships/theme']",
                "Target", u"../theme/theme1.xml");

    // The one slide master of this document has 12 layouts, which are imported as 12 master pages
    // and written back as one slide master. The notes master theme takes the number after the slide
    // master theme, as in the original file, without a gap for the master pages that were merged.
    // Without the change in place, this test would have failed with:
    // - Expected: ../theme/theme2.xml
    // - Actual  : ../theme/theme13.xml
    pXmlDocRels = parseExport(u"ppt/notesMasters/_rels/notesMaster1.xml.rels"_ustr);
    assertXPath(pXmlDocRels,
                "/rels:Relationships/rels:Relationship[@Type='http://schemas.openxmlformats.org/"
                "officeDocument/2006/relationships/theme']",
                "Target", u"../theme/theme2.xml");

    uno::Reference<packages::zip::XZipFileAccess> xNameAccess
        = packages::zip::ZipFileAccess::createWithURL(comphelper::getComponentContext(m_xSFactory),
                                                      maTempFile.GetURL());
    CPPUNIT_ASSERT_EQUAL(true, xNameAccess->hasByName(u"ppt/theme/theme2.xml"_ustr));
}

CPPUNIT_TEST_FIXTURE(SdOOXMLExportTest4, testTdf159931_slideLayouts)
{
    createSdImpressDoc("odp/repeatBitmapMode.odp");
    save(TestFilter::PPTX);

    xmlDocUniquePtr pXmlDocRels1 = parseExport(u"ppt/slides/_rels/slide1.xml.rels"_ustr);
    xmlDocUniquePtr pXmlDocRels2 = parseExport(u"ppt/slides/_rels/slide2.xml.rels"_ustr);

    assertXPath(pXmlDocRels1, "(/rels:Relationships/rels:Relationship[@Type='http://"
                              "schemas.openxmlformats.org/officeDocument/2006/relationships/"
                              "slideLayout'])");

    // the relative target e.g. "../slideLayouts/slideLayout2.xml"
    OUString sRelativeLayoutPath1
        = getXPathContent(pXmlDocRels1, "(/rels:Relationships/rels:Relationship[@Type='http://"
                                        "schemas.openxmlformats.org/officeDocument/2006/"
                                        "relationships/slideLayout'])/@Target");

    assertXPath(pXmlDocRels2, "(/rels:Relationships/rels:Relationship[@Type='http://"
                              "schemas.openxmlformats.org/officeDocument/2006/relationships/"
                              "slideLayout'])");

    // the relative target e.g. "../slideLayouts/slideLayout1.xml"
    OUString sRelativeLayoutPath2
        = getXPathContent(pXmlDocRels2, "(/rels:Relationships/rels:Relationship[@Type='http://"
                                        "schemas.openxmlformats.org/officeDocument/2006/"
                                        "relationships/slideLayout'])/@Target");

    uno::Reference<packages::zip::XZipFileAccess> xNameAccess
        = packages::zip::ZipFileAccess::createWithURL(comphelper::getComponentContext(m_xSFactory),
                                                      maTempFile.GetURL());

    // Check that the referenced slideLayout files exist
    // Without the accompanying fix in place, this test would have failed with:
    // equality assertion failed
    // - Expected: 1
    // - Actual  : 0
    // i.e. the referenced slideLayout file was missing on export.
    OUString sSlideLayoutName1 = sRelativeLayoutPath1.getToken(2, '/');
    OUString sSlideLayoutName2 = sRelativeLayoutPath2.getToken(2, '/');

    CPPUNIT_ASSERT_EQUAL(true,
                         xNameAccess->hasByName("ppt/slideLayouts/" + sSlideLayoutName1));
    CPPUNIT_ASSERT_EQUAL(true,
                         xNameAccess->hasByName("ppt/slideLayouts/" + sSlideLayoutName2));
}

CPPUNIT_TEST_FIXTURE(SdOOXMLExportTest4, testTdf163483_export_math_fallback)
{
    createSdImpressDoc("odp/formula.fodp");

    // Before export-and-reload, there is a formula on page.
    {
        auto xProps = getShapeFromPage(0, 0);
        auto xInfo = xProps->getPropertyValue(u"Model"_ustr).queryThrow<css::lang::XServiceInfo>();
        CPPUNIT_ASSERT(xInfo->supportsService(u"com.sun.star.formula.FormulaProperties"_ustr));

        // tdf#164101: check that the size is imported correctly
        css::awt::Size formulaSize = xProps.queryThrow<css::drawing::XShape>()->getSize();
        CPPUNIT_ASSERT_EQUAL(sal_Int32(1553), formulaSize.Width);
        CPPUNIT_ASSERT_EQUAL(sal_Int32(528), formulaSize.Height);

        CPPUNIT_ASSERT_THROW(getShapeFromPage(0, 1),
                             css::lang::IndexOutOfBoundsException); // Only one shape on page
    }

    saveAndReload(TestFilter::PPTX);

    // After save-and-reload, there must still be a single shape; now it's a fallback image.
    // When we start to import formulas from PPTX, that will be formula.
    {
        // Without the fix, this threw IndexOutOfBoundsException, because there was no fallback,
        // and no shape got imported.
        auto xInfo = getShapeFromPage(0, 0).queryThrow<css::lang::XServiceInfo>();
        CPPUNIT_ASSERT(xInfo->supportsService(u"com.sun.star.drawing.CustomShape"_ustr));

        css::awt::Size formulaSize = xInfo.queryThrow<css::drawing::XShape>()->getSize();
        // The fallback image size after the roundtrip may be a bit different - allow some tolerance
        CPPUNIT_ASSERT_DOUBLES_EQUAL(sal_Int32(1553), formulaSize.Width, 1);
        CPPUNIT_ASSERT_DOUBLES_EQUAL(sal_Int32(528), formulaSize.Height, 1);

        CPPUNIT_ASSERT_THROW(getShapeFromPage(0, 1),
                             css::lang::IndexOutOfBoundsException); // Only one shape on page
    }

    xmlDocUniquePtr pXmlDoc = parseExport(u"ppt/slides/slide1.xml"_ustr);

    const OUString cNvPr_id = getXPath(
        pXmlDoc, "/p:sld/p:cSld/p:spTree/mc:AlternateContent/mc:Choice/p:sp/p:nvSpPr/p:cNvPr",
        "id");

    // Check that the alternate content is exported
    assertXPath(
        pXmlDoc,
        "/p:sld/p:cSld/p:spTree/mc:AlternateContent/mc:Fallback/p:sp/p:spPr/a:blipFill/a:blip",
        "embed", u"rId1");

    // Its cNvPr_id must be the same
    assertXPath(pXmlDoc,
                "/p:sld/p:cSld/p:spTree/mc:AlternateContent/mc:Fallback/p:sp/p:nvSpPr/p:cNvPr",
                "id", cNvPr_id);
}

CPPUNIT_TEST_FIXTURE(SdOOXMLExportTest4, testEmptyChildTnLstElement)
{
    createSdImpressDoc("odp/emptyChildTnLstElement.odp");

    // Without the fix in place, this test would have failed with
    // - Expected: 0
    // - Actual  : 4
    // - validation error in OOXML export: Errors: 4
    saveAndReload(TestFilter::PPTX);
}

CPPUNIT_TEST_FIXTURE(SdOOXMLExportTest4, testPlaceHolderFitHeightToText)
{
    createSdImpressDoc("pptx/tdf160487.pptx");
    saveAndReload(TestFilter::PPTX);
    uno::Reference<beans::XPropertySet> xShape(getShapeFromPage(1, 0));
    bool bTextAutoGrowHeight = false;
    xShape->getPropertyValue(u"TextAutoGrowHeight"_ustr) >>= bTextAutoGrowHeight;
    CPPUNIT_ASSERT_MESSAGE("PlaceHolder Fit height to text should be true.", bTextAutoGrowHeight);
}

CPPUNIT_TEST_FIXTURE(SdOOXMLExportTest4, testCustomShapeKeepsItsGluePoints)
{
    // A shape whose glue points sit at a share of its width or of its height.
    createSdImpressDoc("pptx/cshapes.pptx");

    save(TestFilter::PPTX);

    xmlDocUniquePtr pXmlDoc = parseExport(u"ppt/slides/slide1.xml"_ustr);
    // Without the fix the share was written the one way round only, so a shape that states it
    // the other way lost every glue point that reads that way.
    assertXPath(pXmlDoc,
                "//p:sp[p:nvSpPr/p:cNvPr[@name='dodecagon']]//a:gd[starts-with(@name,'GluePoint')]",
                24);
    assertXPath(pXmlDoc,
                "//p:sp[p:nvSpPr/p:cNvPr[@name='irregularSeal2']]//a:gd[@name='GluePoint1X']",
                "fmla", u"*/ w 9722 21600");
}

CPPUNIT_TEST_FIXTURE(SdOOXMLExportTest4, testCustomShapeKeepsGluePointsPlacedByEquations)
{
    // A shape whose glue points are placed by equations that rest on other equations of it.
    createSdImpressDoc("pptx/cshapes.pptx");

    save(TestFilter::PPTX);

    xmlDocUniquePtr pXmlDoc = parseExport(u"ppt/slides/slide1.xml"_ustr);
    // Without the fix one equation could not name another, so every glue point placed that way
    // was left out and the shape reached the file with none at all.
    assertXPath(pXmlDoc,
                "//p:sp[p:nvSpPr/p:cNvPr[@name='mathPlus']]//a:gd[starts-with(@name,'GluePoint')]",
                8);
    assertXPath(pXmlDoc, "//p:sp[p:nvSpPr/p:cNvPr[@name='mathPlus']]//a:gd[@name='GluePoint1X']",
                "fmla", u"+- gdEquation5 gdEquation1 0");
    // The equations it names stand as guides of their own.
    assertXPath(pXmlDoc, "//p:sp[p:nvSpPr/p:cNvPr[@name='mathPlus']]//a:gd[@name='gdEquation5']",
                1);
    assertXPath(pXmlDoc, "//p:sp[p:nvSpPr/p:cNvPr[@name='mathPlus']]//a:gd[@name='gdEquation1']",
                1);
}

CPPUNIT_TEST_FIXTURE(SdOOXMLExportTest4, testShapeReflectionEffect)
{
    createSdImpressDoc("pptx/shape-reflection-effect.pptx");
    save(TestFilter::PPTX);
    xmlDocUniquePtr pXmlDoc = parseExport(u"ppt/slides/slide1.xml"_ustr);

    // An unchanged reflection is written back with the values it was read with, including the
    // ones that have no shape property.
    static constexpr OString sTight
        = "/p:sld/p:cSld/p:spTree/p:sp[1]/p:spPr/a:effectLst/a:reflection"_ostr;
    assertXPath(pXmlDoc, sTight, "blurRad", u"6350");
    assertXPath(pXmlDoc, sTight, "stA", u"50000");
    assertXPath(pXmlDoc, sTight, "endA", u"300");
    assertXPath(pXmlDoc, sTight, "endPos", u"35000");
    assertXPath(pXmlDoc, sTight, "dir", u"5400000");
    assertXPath(pXmlDoc, sTight, "sy", u"-100000");
    assertXPath(pXmlDoc, sTight, "algn", u"bl");
    assertXPathNoAttribute(pXmlDoc, sTight, "dist");
    assertXPath(pXmlDoc, "/p:sld/p:cSld/p:spTree/p:sp[2]/p:spPr/a:effectLst/a:reflection", "dist",
                u"50800");
    assertXPath(pXmlDoc, "/p:sld/p:cSld/p:spTree/p:sp[4]/p:spPr/a:effectLst/a:reflection", 0);

    // Edit the reflections: turn off the first, fade the second out further down, and give the
    // shape without a reflection one that stands off from it.
    getShapeFromPage(0, 0)->setPropertyValue(u"ReflectionEffectEnabled"_ustr, cpo::uno::Any(false));
    getShapeFromPage(1, 0)->setPropertyValue(u"ReflectionEffectEndPosition"_ustr,
                                             cpo::uno::Any(sal_Int16(70)));
    uno::Reference<beans::XPropertySet> xNew(getShapeFromPage(3, 0));
    xNew->setPropertyValue(u"ReflectionEffectEnabled"_ustr, cpo::uno::Any(true));
    xNew->setPropertyValue(u"ReflectionEffectDistance"_ustr, cpo::uno::Any(sal_Int32(500)));
    xNew->setPropertyValue(u"ReflectionEffectStartTransparency"_ustr, cpo::uno::Any(sal_Int16(40)));
    save(TestFilter::PPTX);
    pXmlDoc = parseExport(u"ppt/slides/slide1.xml"_ustr);

    assertXPath(pXmlDoc, sTight, 0);

    // The changed value is written, and the stored scale stays.
    static constexpr OString sHalf
        = "/p:sld/p:cSld/p:spTree/p:sp[2]/p:spPr/a:effectLst/a:reflection"_ostr;
    assertXPath(pXmlDoc, sHalf, "endPos", u"70000");
    assertXPath(pXmlDoc, sHalf, "sy", u"-100000");

    // A new reflection is mirrored straight down, and values that equal the schema defaults are
    // left out.
    static constexpr OString sNew
        = "/p:sld/p:cSld/p:spTree/p:sp[4]/p:spPr/a:effectLst/a:reflection"_ostr;
    assertXPath(pXmlDoc, sNew, "dist", u"180000");
    assertXPath(pXmlDoc, sNew, "stA", u"60000");
    assertXPath(pXmlDoc, sNew, "dir", u"5400000");
    assertXPath(pXmlDoc, sNew, "sy", u"-100000");
    assertXPath(pXmlDoc, sNew, "algn", u"bl");
    assertXPath(pXmlDoc, sNew, "rotWithShape", u"0");
    assertXPathNoAttribute(pXmlDoc, sNew, "endA");
    assertXPathNoAttribute(pXmlDoc, sNew, "endPos");
    assertXPathNoAttribute(pXmlDoc, sNew, "blurRad");
}

CPPUNIT_TEST_FIXTURE(SdOOXMLExportTest4, testTdf142858ShadowNextToImportedReflection)
{
    // The second shape has a reflection from the imported document and no shadow.
    createSdImpressDoc("pptx/shape-reflection-effect.pptx");
    uno::Reference<beans::XPropertySet> xShape(getShapeFromPage(1, 0));
    xShape->setPropertyValue(u"Shadow"_ustr, cpo::uno::Any(true));
    xShape->setPropertyValue(u"ShadowXDistance"_ustr, cpo::uno::Any(sal_Int32(-500)));
    xShape->setPropertyValue(u"ShadowYDistance"_ustr, cpo::uno::Any(sal_Int32(-500)));
    save(TestFilter::PPTX);
    xmlDocUniquePtr pXmlDoc = parseExport(u"ppt/slides/slide1.xml"_ustr);

    // The shadow set in the office is written next to the reflection, in the effect order.
    static constexpr OString sEffects = "/p:sld/p:cSld/p:spTree/p:sp[2]/p:spPr/a:effectLst"_ostr;
    assertXPathChildren(pXmlDoc, sEffects, 2);
    assertXPath(pXmlDoc, sEffects + "/*[1]", "dist", u"254558");
    assertXPath(pXmlDoc, sEffects + "/a:outerShdw", 1);
    assertXPath(pXmlDoc, sEffects + "/*[2]", "endPos", u"55000");
    assertXPath(pXmlDoc, sEffects + "/a:reflection", 1);
}

CPPUNIT_TEST_FIXTURE(SdOOXMLExportTest4, testShapeShadowTurnedOffIsNotWritten)
{
    // The third shape has a glow and a shadow from the imported document.
    createSdImpressDoc("pptx/effectOrder.pptx");
    getShapeFromPage(2, 0)->setPropertyValue(u"Shadow"_ustr, cpo::uno::Any(false));
    save(TestFilter::PPTX);
    xmlDocUniquePtr pXmlDoc = parseExport(u"ppt/slides/slide1.xml"_ustr);

    static constexpr OString sEffects = "/p:sld/p:cSld/p:spTree/p:sp[3]/p:spPr/a:effectLst"_ostr;
    assertXPathChildren(pXmlDoc, sEffects, 1);
    assertXPath(pXmlDoc, sEffects + "/a:glow", 1);
}

CPPUNIT_TEST_FIXTURE(SdOOXMLExportTest4, testShapeShadowScaleAndAlignment)
{
    // The fourth shape has no effects in the imported document.
    createSdImpressDoc("pptx/shape-reflection-effect.pptx");
    uno::Reference<beans::XPropertySet> xShape(getShapeFromPage(3, 0));
    xShape->setPropertyValue(u"Shadow"_ustr, cpo::uno::Any(true));
    xShape->setPropertyValue(u"ShadowXDistance"_ustr, cpo::uno::Any(sal_Int32(200)));
    xShape->setPropertyValue(u"ShadowYDistance"_ustr, cpo::uno::Any(sal_Int32(200)));
    xShape->setPropertyValue(u"ShadowSizeX"_ustr, cpo::uno::Any(sal_Int32(50000)));
    xShape->setPropertyValue(u"ShadowAlignment"_ustr, cpo::uno::Any(static_cast<sal_Int32>(
                                                          model::RectangleAlignment::TopLeft)));
    save(TestFilter::PPTX);
    xmlDocUniquePtr pXmlDoc = parseExport(u"ppt/slides/slide1.xml"_ustr);

    // The scale and the alignment of the shadow are written, and the vertical scale, which
    // equals the schema default, is left out.
    static constexpr OString sShadow
        = "/p:sld/p:cSld/p:spTree/p:sp[4]/p:spPr/a:effectLst/a:outerShdw"_ostr;
    assertXPath(pXmlDoc, sShadow, "sx", u"50000");
    assertXPathNoAttribute(pXmlDoc, sShadow, "sy");
    assertXPath(pXmlDoc, sShadow, "algn", u"tl");
    assertXPath(pXmlDoc, sShadow, "rotWithShape", u"0");
}

CPPUNIT_TEST_FIXTURE(SdOOXMLExportTest4, testZoomTransitionIsKept)
{
    // The slide of this document is brought in by a zoom that does not turn as it grows.
    createSdImpressDoc("pptx/zoom-transition.pptx");

    uno::Reference<beans::XPropertySet> xPage(getPage(0), uno::UNO_QUERY);
    CPPUNIT_ASSERT_EQUAL(animations::TransitionType::ZOOM,
                         xPage->getPropertyValue(u"TransitionType"_ustr).get<sal_Int16>());

    // Saving states the zoom again. Only a zoom that turns as it grows used to be stated, so a
    // plain one left the slide with no transition at all.
    save(TestFilter::PPTX);
    xmlDocUniquePtr pXmlDoc = parseExport(u"ppt/slides/slide1.xml"_ustr);
    assertXPath(pXmlDoc, "/p:sld/p:transition/p:zoom", 1);
}

CPPUNIT_TEST_FIXTURE(SdOOXMLExportTest4, testAirplaneTransition)
{
    // Given a document with an airplane slide transition:
    createSdImpressDoc("pptx/airplane-transition.pptx");

    // When importing that document:
    uno::Reference<beans::XPropertySet> xPage(getPage(0), uno::UNO_QUERY);

    // Then make sure the transition is not lost:
    // Without the accompanying fix in place, this test would have failed with:
    // - Expected: 21 (MISCSHAPEWIPE)
    // - Actual  : 0
    // i.e. only the fallOver preset transition was imported.
    CPPUNIT_ASSERT_EQUAL(animations::TransitionType::MISCSHAPEWIPE,
                         xPage->getPropertyValue(u"TransitionType"_ustr).get<sal_Int16>());
    CPPUNIT_ASSERT_EQUAL(animations::TransitionSubType::AIRPLANE,
                         xPage->getPropertyValue(u"TransitionSubtype"_ustr).get<sal_Int16>());

    // And when exporting that document back to PPTX:
    save(TestFilter::PPTX);

    // Then make sure the transition is written back:
    xmlDocUniquePtr pXmlDoc = parseExport(u"ppt/slides/slide1.xml"_ustr);
    assertXPath(pXmlDoc, "//mc:AlternateContent/mc:Choice/p:transition/p15:prstTrans", "prst",
                u"airplane");
    // Also make sure that the choice requires p15, even if p14:dur is written, too:
    assertXPath(pXmlDoc, "//mc:AlternateContent/mc:Choice", "Requires", u"p15");
}

CPPUNIT_TEST_FIXTURE(SdOOXMLExportTest4, testMorphTransition)
{
    // Given a document where slides 2, 3 and 4 have a morph slide transition, which matches
    // objects, words and characters, in this order:
    createSdImpressDoc("pptx/MorphTransition.pptx");

    // When importing that document:
    // Then make sure the transitions are not lost:
    static constexpr sal_Int16 constExpectedSubtypes[]
        = { animations::TransitionSubType::MORPH, animations::TransitionSubType::MORPHBYWORD,
            animations::TransitionSubType::MORPHBYCHARACTER };
    for (size_t i = 0; i < std::size(constExpectedSubtypes); ++i)
    {
        uno::Reference<beans::XPropertySet> xPage(getPage(i + 1), uno::UNO_QUERY);
        CPPUNIT_ASSERT_EQUAL(animations::TransitionType::FADE,
                             xPage->getPropertyValue(u"TransitionType"_ustr).get<sal_Int16>());
        // Without the accompanying fix in place, this test would have failed with:
        // - Expected: 121 (MORPH)
        // - Actual  : 101 (CROSSFADE)
        // i.e. the fade from the fallback was imported.
        CPPUNIT_ASSERT_EQUAL(constExpectedSubtypes[i],
                             xPage->getPropertyValue(u"TransitionSubtype"_ustr).get<sal_Int16>());
    }

    // And when exporting that document back to PPTX:
    save(TestFilter::PPTX);

    // Then make sure the transitions are written back, with a fade as the fallback:
    static constexpr std::u16string_view constExpectedOptions[]
        = { u"byObject", u"byWord", u"byChar" };
    for (size_t i = 0; i < std::size(constExpectedOptions); ++i)
    {
        xmlDocUniquePtr pXmlDoc
            = parseExport("ppt/slides/slide" + OUString::number(i + 2) + ".xml");
        assertXPath(pXmlDoc, "//mc:AlternateContent/mc:Choice/p:transition/p159:morph", "option",
                    constExpectedOptions[i]);
        assertXPath(pXmlDoc, "//mc:AlternateContent/mc:Choice", "Requires", u"p159");
        assertXPath(pXmlDoc, "//mc:AlternateContent/mc:Fallback/p:transition/p:fade", 1);
    }
}

CPPUNIT_TEST_FIXTURE(SdOOXMLExportTest4, testTdf173682_tableStyleFlags)
{
    // Two tables. The first one has the opposite of the svx defaults: no firstRow and no bandRow,
    // the other four set. The second one has the other half. The first row was still taken as a
    // header, so tagged PDF made its cells TH.
    createSdImpressDoc("pptx/tdf173682.pptx");
    struct Flag
    {
        OUString aProperty;
        const char* pAttribute;
        bool bFirstTable;
    };
    const Flag aFlags[] = {
        { u"UseFirstRowStyle"_ustr, "firstRow", false },
        { u"UseLastRowStyle"_ustr, "lastRow", true },
        { u"UseFirstColumnStyle"_ustr, "firstCol", true },
        { u"UseLastColumnStyle"_ustr, "lastCol", true },
        { u"UseBandingRowStyle"_ustr, "bandRow", false },
        { u"UseBandingColumnStyle"_ustr, "bandCol", true },
    };
    auto checkFlags = [this, &aFlags]() {
        for (int nTable = 0; nTable < 2; ++nTable)
        {
            uno::Reference<beans::XPropertySet> xTable(getShapeFromPage(nTable, 0));
            for (const Flag& rFlag : aFlags)
                CPPUNIT_ASSERT_EQUAL_MESSAGE(rFlag.pAttribute, rFlag.bFirstTable == (nTable == 0),
                                             xTable->getPropertyValue(rFlag.aProperty).get<bool>());
        }
    };
    checkFlags();

    // The flags were not written, so they were gone on reload.
    saveAndReload(TestFilter::PPTX);
    xmlDocUniquePtr pSlide = parseExport(u"ppt/slides/slide1.xml"_ustr);
    for (int nTable = 0; nTable < 2; ++nTable)
    {
        OString aTblPr = "(//a:tbl)[" + OString::number(nTable + 1) + "]/a:tblPr";
        for (const Flag& rFlag : aFlags)
        {
            if (rFlag.bFirstTable == (nTable == 0))
                assertXPath(pSlide, aTblPr, rFlag.pAttribute, u"1");
            else
                assertXPathNoAttribute(pSlide, aTblPr, rFlag.pAttribute);
        }
    }
    checkFlags();
}

CPPUNIT_TEST_FIXTURE(SdOOXMLExportTest4, testNewShapeTakesFileThemeColor)
{
    // The theme of the file gives accent1 the color 05326E. A new shape takes accent1 of that theme
    // for its fill and a darker accent1 for its line, and keeps both colors after a round trip. The
    // darker shade is computed again on reload, and that can round a channel by one step.
    createSdImpressDoc("pptx/master-bg-color.pptx");
    uno::Reference<drawing::XDrawPage> xPage(getPage(0));
    uno::Reference<lang::XMultiServiceFactory> xFactory(mxComponent, uno::UNO_QUERY);
    uno::Reference<drawing::XShape> xShape(
        xFactory->createInstance(u"com.sun.star.drawing.RectangleShape"_ustr), uno::UNO_QUERY);
    xPage->add(xShape);
    xShape->setSize(awt::Size(5000, 3000));
    xShape->setPosition(awt::Point(1000, 1000));
    uno::Reference<beans::XPropertySet> xShapeProps(xShape);
    Color nFillColor;
    xShapeProps->getPropertyValue(u"FillColor"_ustr) >>= nFillColor;
    CPPUNIT_ASSERT_EQUAL(Color(0x05326E), nFillColor);
    Color nLineColor;
    xShapeProps->getPropertyValue(u"LineColor"_ustr) >>= nLineColor;
    CPPUNIT_ASSERT(nLineColor != Color(0x05326E));

    saveAndReload(TestFilter::PPTX);

    xPage = getPage(0);
    xShapeProps.set(xPage->getShapeByIndex(xPage->getCount() - 1), uno::UNO_QUERY_THROW);
    xShapeProps->getPropertyValue(u"FillColor"_ustr) >>= nFillColor;
    CPPUNIT_ASSERT_EQUAL(Color(0x05326E), nFillColor);
    Color nReloadedLineColor;
    xShapeProps->getPropertyValue(u"LineColor"_ustr) >>= nReloadedLineColor;
    CPPUNIT_ASSERT_LESSEQUAL(1, std::abs(nLineColor.GetRed() - nReloadedLineColor.GetRed()));
    CPPUNIT_ASSERT_LESSEQUAL(1, std::abs(nLineColor.GetGreen() - nReloadedLineColor.GetGreen()));
    CPPUNIT_ASSERT_LESSEQUAL(1, std::abs(nLineColor.GetBlue() - nReloadedLineColor.GetBlue()));
}

CPPUNIT_TEST_FIXTURE(SdOOXMLExportTest4, testGroupConnectorDescription)
{
    // Given a slide with a group, a line and a rectangle, each with alt text and a title in its
    // cNvPr:
    createSdImpressDoc("pptx/group-connector-descr.pptx");

    auto verify = [this]() {
        // Without the fix the group and the line had neither, only the rectangle had them
        CPPUNIT_ASSERT_EQUAL(
            u"Alt text on the group"_ustr,
            getShapeFromPage(0, 0)->getPropertyValue(u"Description"_ustr).get<OUString>());
        CPPUNIT_ASSERT_EQUAL(
            u"Title on the group"_ustr,
            getShapeFromPage(0, 0)->getPropertyValue(u"Title"_ustr).get<OUString>());
        CPPUNIT_ASSERT_EQUAL(
            u"Alt text on the line"_ustr,
            getShapeFromPage(1, 0)->getPropertyValue(u"Description"_ustr).get<OUString>());
        CPPUNIT_ASSERT_EQUAL(
            u"Title on the line"_ustr,
            getShapeFromPage(1, 0)->getPropertyValue(u"Title"_ustr).get<OUString>());
    };
    verify();

    // and they are written back to the group's and the line's cNvPr
    saveAndReload(TestFilter::PPTX);
    verify();
    xmlDocUniquePtr pSlide = parseExport(u"ppt/slides/slide1.xml"_ustr);
    assertXPath(pSlide, "//p:grpSp/p:nvGrpSpPr/p:cNvPr", "descr", u"Alt text on the group");
    assertXPath(pSlide, "//p:grpSp/p:nvGrpSpPr/p:cNvPr", "title", u"Title on the group");
    assertXPath(pSlide, "//p:cxnSp/p:nvCxnSpPr/p:cNvPr", "descr", u"Alt text on the line");
    assertXPath(pSlide, "//p:cxnSp/p:nvCxnSpPr/p:cNvPr", "title", u"Title on the line");
}

CPPUNIT_TEST_FIXTURE(SdOOXMLExportTest4, testViewSettingsAreKept)
{
    // The view settings of a presentation are kept intact, except the slide list of the
    // outline view, which names slides by relationships of the part, and is skipped
    createSdImpressDoc("pptx/viewprops-slide-list.pptx");

    save(TestFilter::PPTX);

    xmlDocUniquePtr pView = parseExport(u"ppt/viewProps.xml"_ustr);
    assertXPath(pView, "/p:viewPr/p:normalViewPr/p:restoredLeft", "sz", u"15620");
    assertXPath(pView, "/p:viewPr/p:outlineViewPr/p:cViewPr", 1);
    assertXPath(pView, "/p:viewPr/p:outlineViewPr/p:sldLst", 0);
    xmlDocUniquePtr pContentTypes = parseExport(u"[Content_Types].xml"_ustr);
    assertXPath(pContentTypes,
                "/ContentType:Types/ContentType:Override[@PartName='/ppt/viewProps.xml']", 1);
    xmlDocUniquePtr pRels = parseExport(u"ppt/_rels/presentation.xml.rels"_ustr);
    assertXPath(pRels, "/rels:Relationships/rels:Relationship[@Target='viewProps.xml']", 1);
}

CPPUNIT_TEST_FIXTURE(SdOOXMLExportTest4, testViewSettingsAreDiscardedInStrict)
{
    // A strict OOXML presentation saves no view settings, because the saved package is transitional
    createSdImpressDoc("pptx/table_strict.pptx");

    save(TestFilter::PPTX);

    xmlDocUniquePtr pContentTypes = parseExport(u"[Content_Types].xml"_ustr);
    assertXPath(pContentTypes,
                "/ContentType:Types/ContentType:Override[@PartName='/ppt/viewProps.xml']", 0);
    xmlDocUniquePtr pRels = parseExport(u"ppt/_rels/presentation.xml.rels"_ustr);
    assertXPath(pRels, "/rels:Relationships/rels:Relationship[@Target='viewProps.xml']", 0);
}

CPPUNIT_TEST_FIXTURE(SdOOXMLExportTest4, testTextBoxAttributeRoundtrip)
{
    // The slide has three rectangles: "Rectangle 3" is a plain shape (<p:cNvSpPr/>), while
    // "TextBox 4" and the vertical "TextBox 5" are text boxes (<p:cNvSpPr txBox="1"/>)
    createSdImpressDoc("pptx/textboxes.pptx");
    save(TestFilter::PPTX);

    xmlDocUniquePtr pXmlDoc = parseExport(u"ppt/slides/slide1.xml"_ustr);
    assertXPath(pXmlDoc, "/p:sld/p:cSld/p:spTree/p:sp", 3);

    assertXPathNoAttribute(pXmlDoc,
                           "/p:sld/p:cSld/p:spTree/p:sp[p:nvSpPr/p:cNvPr/@name='Rectangle 3']"
                           "/p:nvSpPr/p:cNvSpPr",
                           "txBox");

    assertXPath(pXmlDoc,
                "/p:sld/p:cSld/p:spTree/p:sp[p:nvSpPr/p:cNvPr/@name='TextBox 4']"
                "/p:nvSpPr/p:cNvSpPr",
                "txBox", u"1");
    assertXPath(pXmlDoc,
                "/p:sld/p:cSld/p:spTree/p:sp[p:nvSpPr/p:cNvPr/@name='TextBox 5']"
                "/p:nvSpPr/p:cNvSpPr",
                "txBox", u"1");
}

CPPUNIT_TEST_FIXTURE(SdOOXMLExportTest4, testDrapeTransition)
{
    // Given a document with a drape slide transition on its second slide:
    createSdImpressDoc("pptx/drape-transition.pptx");

    // When importing that document:
    uno::Reference<beans::XPropertySet> xPage(getPage(1), uno::UNO_QUERY);

    // Then make sure the transition is not lost:
    // Without the accompanying fix in place, this test would have failed with:
    // - Expected: 21 (MISCSHAPEWIPE)
    // - Actual  : 0
    // i.e. the drape preset transition was not imported.
    CPPUNIT_ASSERT_EQUAL(animations::TransitionType::MISCSHAPEWIPE,
                         xPage->getPropertyValue(u"TransitionType"_ustr).get<sal_Int16>());
    CPPUNIT_ASSERT_EQUAL(animations::TransitionSubType::DRAPE,
                         xPage->getPropertyValue(u"TransitionSubtype"_ustr).get<sal_Int16>());

    // And when exporting that document back to PPTX:
    save(TestFilter::PPTX);

    // Then make sure the transition is written back:
    xmlDocUniquePtr pXmlDoc = parseExport(u"ppt/slides/slide2.xml"_ustr);
    assertXPath(pXmlDoc, "//mc:AlternateContent/mc:Choice/p:transition/p15:prstTrans", "prst",
                u"drape");
    assertXPath(pXmlDoc, "//mc:AlternateContent/mc:Choice", "Requires", u"p15");
}

CPPUNIT_TEST_FIXTURE(SdOOXMLExportTest4, testCurtainsTransition)
{
    // Given a document with a curtains slide transition on its second slide:
    createSdImpressDoc("pptx/curtains-transition.pptx");

    // When importing that document:
    uno::Reference<beans::XPropertySet> xPage(getPage(1), uno::UNO_QUERY);

    // Then make sure the transition is not lost:
    // Without the accompanying fix in place, this test would have failed with:
    // - Expected: 21 (MISCSHAPEWIPE)
    // - Actual  : 0
    // i.e. the curtains preset transition was not imported.
    CPPUNIT_ASSERT_EQUAL(animations::TransitionType::MISCSHAPEWIPE,
                         xPage->getPropertyValue(u"TransitionType"_ustr).get<sal_Int16>());
    CPPUNIT_ASSERT_EQUAL(animations::TransitionSubType::CURTAINS,
                         xPage->getPropertyValue(u"TransitionSubtype"_ustr).get<sal_Int16>());

    // And when exporting that document back to PPTX:
    save(TestFilter::PPTX);

    // Then make sure the transition is written back:
    xmlDocUniquePtr pXmlDoc = parseExport(u"ppt/slides/slide2.xml"_ustr);
    assertXPath(pXmlDoc, "//mc:AlternateContent/mc:Choice/p:transition/p15:prstTrans", "prst",
                u"curtains");
    assertXPath(pXmlDoc, "//mc:AlternateContent/mc:Choice", "Requires", u"p15");
}

CPPUNIT_PLUGIN_IMPLEMENT();

/* vim:set shiftwidth=4 softtabstop=4 expandtab: */
