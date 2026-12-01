/* -*- Mode: C++; tab-width: 4; indent-tabs-mode: nil; c-basic-offset: 4 -*- */
/*
 * This file is part of the Collabora Office project.
 *
 * This Source Code Form is subject to the terms of the Mozilla Public
 * License, v. 2.0. If a copy of the MPL was not distributed with this
 * file, You can obtain one at http://mozilla.org/MPL/2.0/.
 *
 * This file incorporates work covered by the following license notice:
 *
 *   Licensed to the Apache Software Foundation (ASF) under one or more
 *   contributor license agreements. See the NOTICE file distributed
 *   with this work for additional information regarding copyright
 *   ownership. The ASF licenses this file to you under the Apache
 *   License, Version 2.0 (the "License"); you may not use this file
 *   except in compliance with the License. You may obtain a copy of
 *   the License at http://www.apache.org/licenses/LICENSE-2.0 .
 */

#include "datamodel_oox.hxx"
#include "diagram.hxx"
#include <comphelper/processfactory.hxx>
#include <docmodel/theme/ColorSet.hxx>
#include <docmodel/theme/Theme.hxx>
#include <oox/drawingml/color.hxx>
#include <oox/helper/graphichelper.hxx>
#include <oox/helper/modelobjecthelper.hxx>
#include <oox/drawingml/shapepropertymap.hxx>
#include <com/sun/star/awt/Gradient2.hpp>
#include <svx/svdobj.hxx>
#include <svx/svdpage.hxx>
#include <optional>

#include <rtl/ustrbuf.hxx>
#include <sal/log.hxx>
#include <drawingml/fillproperties.hxx>
#include <drawingml/textbody.hxx>
#include <drawingml/textparagraph.hxx>
#include <drawingml/textrun.hxx>
#include <oox/drawingml/shape.hxx>
#include <com/sun/star/beans/XPropertyState.hpp>
#include <com/sun/star/container/XEnumerationAccess.hpp>
#include <com/sun/star/text/XTextRange.hpp>
#include <basegfx/numeric/ftools.hxx>
#include <com/sun/star/drawing/FillStyle.hpp>
#include <com/sun/star/drawing/LineStyle.hpp>
#include <com/sun/star/drawing/TextFitToSizeType.hpp>
#include <com/sun/star/drawing/XShapes.hpp>
#include <editeng/unoprnms.hxx>
#include <oox/token/namespaces.hxx>
#include <oox/token/properties.hxx>
#include <oox/export/drawingml.hxx>
#include <sax/fastattribs.hxx>
#include <oox/export/shapes.hxx>

#include <unordered_set>

using namespace ::com::sun::star;
using namespace ::cpo;
using namespace ::svx::diagram;

namespace oox::drawingml {

Shape* DiagramData_oox::getOrCreateAssociatedShape(const svx::diagram::Point& rPoint, bool bCreateOnDemand) const
{
    if(maPointShapeMap.end() == maPointShapeMap.find(rPoint.msModelId))
    {
        const_cast<DiagramData_oox*>(this)->maPointShapeMap[rPoint.msModelId] = ShapePtr();
    }

    const ShapePtr& rShapePtr = maPointShapeMap.find(rPoint.msModelId)->second;

    if(!rShapePtr && bCreateOnDemand)
    {
        const_cast<ShapePtr&>(rShapePtr) = std::make_shared<Shape>();
    }

    return rShapePtr.get();
}

void DiagramData_oox::fillTextBodiesFromXShapes()
{
    for (const rtl::Reference<svx::diagram::Point>& rPoint : getPoints())
    {
        // an assistant is a node of a type of its own, and a transition can show a text too, a
        // connector does with presOf axis self
        if (!rPoint.is()
            || (svx::diagram::TypeConstant::XML_node != rPoint->mnXMLType
                && svx::diagram::TypeConstant::XML_asst != rPoint->mnXMLType
                && svx::diagram::TypeConstant::XML_sibTrans != rPoint->mnXMLType
                && svx::diagram::TypeConstant::XML_parTrans != rPoint->mnXMLType))
            continue;

        // a shape that shows several Points holds the text of this one in its paragraphs from
        // nParagraph on
        sal_Int32 nParagraph(-1);
        uno::Reference<container::XEnumerationAccess> xAccess(
            getMasterXShapeForPoint(*rPoint, nParagraph), uno::UNO_QUERY);
        if (!xAccess)
            continue;

        // the text properties an empty bodyPr gives on import
        TextBodyPtr pTextBody(std::make_shared<TextBody>());
        PropertyMap& rTextProperties(pTextBody->getTextProperties().maPropertyMap);
        rTextProperties.setProperty(PROP_TextWordWrap, true);
        rTextProperties.setProperty(PROP_FromWordArt, false);
        rTextProperties.setProperty(PROP_TextAutoGrowHeight, false);
        rTextProperties.setProperty(PROP_TextFitToSize, drawing::TextFitToSizeType_NONE);
        bool bHasText(false);
        uno::Reference<container::XEnumeration> xParagraphs(xAccess->createEnumeration());
        for (sal_Int32 nIndex(0); xParagraphs.is() && xParagraphs->hasMoreElements(); nIndex++)
        {
            uno::Reference<text::XTextRange> xParagraph(xParagraphs->nextElement(),
                                                        uno::UNO_QUERY);
            if (!xParagraph
                || (nParagraph >= 0
                    && (nIndex < nParagraph || nIndex >= nParagraph + rPoint->mnParagraphCount)))
                continue;

            TextParagraph& rParagraph(pTextBody->addParagraph());
            const OUString aText(xParagraph->getString());
            if (aText.isEmpty())
                continue;

            // only a text set by hand keeps its size, the others take the Diagram's font
            TextRunPtr pRun(std::make_shared<TextRun>());
            pRun->getText() = aText;
            // the size where the paragraph starts, the paragraph itself answers with a default
            uno::Reference<beans::XPropertySet> xProperties(xParagraph->getStart(),
                                                            uno::UNO_QUERY);
            float fHeight(0.0);
            if (rPoint->mbCustomText && xProperties
                && (xProperties->getPropertyValue(u"CharHeight"_ustr) >>= fHeight)
                && fHeight > 0.0)
                pRun->getTextCharacterProperties().moHeight = basegfx::fround(fHeight * 100.0);
            // and the font it shows, so that the layout measures with it
            OUString aFontName;
            if (xProperties && (xProperties->getPropertyValue(u"CharFontName"_ustr) >>= aFontName)
                && !aFontName.isEmpty())
                pRun->getTextCharacterProperties().maLatinFont.setAttributes(aFontName);
            rParagraph.addRun(pRun);
            bHasText = true;
        }

        if (bHasText)
            getOrCreateAssociatedShape(*rPoint, true)->setTextBody(pTextBody);
    }
}

void DiagramData_oox::writeDiagramReplacement(DrawingML& rOriginalDrawingML, sax_fastparser::FSHelperPtr& rTarget)
{
    if (!rTarget)
        return;

    uno::Reference<drawing::XShapes> xShapes(accessRootShape(), uno::UNO_QUERY);
    if (!xShapes.is())
        return;

    // create an own ShapeExport with the needed target and namespace, mark as DiagramExport
    ::oox::core::XmlFilterBase* pOriginalFB(rOriginalDrawingML.GetFB());
    ShapeExport aShapeExport(XML_dsp, rTarget, nullptr, pOriginalFB, rOriginalDrawingML.GetDocumentType(), rOriginalDrawingML.GetTextExport(), true);
    aShapeExport.setDiagaramExport(true);
    aShapeExport.setDiagaramReplacementExport(true);
    const sal_Int32 nCount(xShapes->getCount());

    // write header infos
    const OUString aNsDmlDiagram(pOriginalFB->getNamespaceURL(OOX_NS(dmlDiagram)));
    const OUString aNsDsp(pOriginalFB->getNamespaceURL(OOX_NS(dsp)));
    const OUString aNsDml(pOriginalFB->getNamespaceURL(OOX_NS(dml)));
    rTarget->startElementNS(XML_dsp, XML_drawing,
        FSNS(XML_xmlns, XML_dgm), aNsDmlDiagram,
        FSNS(XML_xmlns, XML_dsp), aNsDsp,
        FSNS(XML_xmlns, XML_a), aNsDml);
    rTarget->startElementNS(XML_dsp, XML_spTree);

    // nvGrpSpPr and grpSpPr elements are mandatory even if empty.
    rTarget->startElementNS(XML_dsp, XML_nvGrpSpPr);
    rTarget->singleElementNS(XML_dsp, XML_cNvPr, XML_id, "0", XML_name, "");
    rTarget->singleElementNS(XML_dsp, XML_cNvGrpSpPr);
    rTarget->endElementNS(XML_dsp, XML_nvGrpSpPr);
    rTarget->singleElementNS(XML_dsp, XML_grpSpPr);

    for ( sal_Int32 i = 0; i < nCount; ++i )
    {
        uno::Reference< drawing::XShape > xShape = xShapes->getShapeByIndex( i );
        if (xShape)
        {
            // do *not* write BackgroundShape. MSO has BG infos just as fill properties
            // as part of the OOXData DomTree
            SdrObject* pTarget(SdrObject::getSdrObjectFromXShape(xShape));
            if (nullptr == pTarget || pTarget->isDiagramBackgroundShape())
                continue;

            // write Shape & sub-shapes
            aShapeExport.WriteShape(xShape);
        }
    }

    rTarget->endElementNS(XML_dsp, XML_spTree);
    rTarget->endElementNS(XML_dsp, XML_drawing);
    rTarget->endDocument();
}

namespace
{
// scheme colours from the colours of the document's theme, the one of the page the shape is on
class ThemeColorHelper final : public GraphicHelper
{
public:
    explicit ThemeColorHelper(const model::ColorSet& rColors)
        : GraphicHelper(comphelper::getProcessComponentContext(), nullptr, StorageRef())
        , mrColors(rColors)
    {
    }

    ::Color getSchemeColor(sal_Int32 nToken) const override
    {
        const model::ThemeColorType eType(schemeTokenToThemeColorType(nToken));
        return eType == model::ThemeColorType::Unknown ? API_RGB_TRANSPARENT
                                                       : mrColors.getColor(eType);
    }

private:
    const model::ColorSet& mrColors;
};

// the theme of the master page of the page the shape is on, or of that page itself
std::shared_ptr<model::Theme> themeOf(const uno::Reference<drawing::XShape>& rShape)
{
    const SdrObject* pObject(SdrObject::getSdrObjectFromXShape(rShape));
    const SdrPage* pPage(pObject ? pObject->getSdrPageFromSdrObject() : nullptr);
    if (!pPage)
        return {};
    if (!pPage->IsMasterPage() && pPage->TRG_HasMasterPage())
        if (const std::shared_ptr<model::Theme>& pTheme
            = pPage->TRG_GetMasterPage().getSdrPageProperties().getTheme())
            return pTheme;
    return pPage->getSdrPageProperties().getTheme();
}

// the colour a list of the Diagram's colour list gives the shape at its place in its run, the
// spread worked out from the colours of the document's theme
std::optional<::Color> listColorOf(const DiagramColorList& rList, sal_Int32 nIndex,
                                   sal_Int32 nCount, const GraphicHelper& rHelper)
{
    if (rList.maColors.empty())
        return std::nullopt;
    DiagramColorList aList(rList);
    aList.maResolvedColors.clear();
    if ((aList.mnMethod == XML_span || aList.mnMethod == XML_cycle) && aList.maColors.size() >= 2)
        for (const Color& rColor : aList.maColors)
            aList.maResolvedColors.push_back(rColor.getColor(rHelper));
    return DiagramColor::getColorByIndex(aList, nIndex, nCount).getColor(rHelper);
}

// Whether the colour of a shape's property is the colour worked out for it. The import worked out
// a spread colour once with its own theme colours, so a channel may differ by the rounding of the
// spread.
bool isColorOf(const uno::Reference<beans::XPropertySet>& rProps, const OUString& rProperty,
               ::Color aWorkedOut)
{
    const ::Color aOwn(ColorTransparency, rProps->getPropertyValue(rProperty).get<sal_Int32>());
    return std::abs(aOwn.GetRed() - aWorkedOut.GetRed()) <= 2
           && std::abs(aOwn.GetGreen() - aWorkedOut.GetGreen()) <= 2
           && std::abs(aOwn.GetBlue() - aWorkedOut.GetBlue()) <= 2;
}

// the token of the colour transformation eType of the theme model, 0 for none
sal_Int32 tokenOfTransformation(model::TransformationType eType)
{
    for (const sal_Int32 nToken :
         { XML_red, XML_redMod, XML_redOff, XML_green, XML_greenMod, XML_greenOff, XML_blue,
           XML_blueMod, XML_blueOff, XML_alpha, XML_alphaMod, XML_alphaOff, XML_hue, XML_hueMod,
           XML_hueOff, XML_sat, XML_satMod, XML_satOff, XML_lum, XML_lumMod, XML_lumOff, XML_shade,
           XML_tint, XML_gray, XML_comp, XML_inv, XML_gamma, XML_invGamma })
        if (Color::getTransformationType(nToken) == eType)
            return nToken;
    return 0;
}

// the scheme token of the theme colour eType, 0 for none
sal_Int32 tokenOfThemeColor(model::ThemeColorType eType)
{
    for (const sal_Int32 nToken :
         { XML_dk1, XML_lt1, XML_dk2, XML_lt2, XML_accent1, XML_accent2, XML_accent3, XML_accent4,
           XML_accent5, XML_accent6, XML_hlink, XML_folHlink })
        if (schemeTokenToThemeColorType(nToken) == eType)
            return nToken;
    return 0;
}

// a colour of the theme model as the import reads it from the theme
Color colorOf(const model::ComplexColor& rComplex)
{
    Color aColor;
    switch (rComplex.getType())
    {
        case model::ColorType::Placeholder:
            aColor.setSchemeClr(XML_phClr);
            break;
        case model::ColorType::Theme:
            if (const sal_Int32 nToken = tokenOfThemeColor(rComplex.getThemeColorType()))
                aColor.setSchemeClr(nToken);
            else
                return aColor;
            break;
        case model::ColorType::RGB:
            aColor.setSrgbClr(rComplex.getRGBColor());
            break;
        default:
            return aColor;
    }
    // the theme model keeps a value in a tenth of what the file states
    for (const model::Transformation& rTransformation : rComplex.getTransformations())
        if (const sal_Int32 nToken = tokenOfTransformation(rTransformation.meType))
            aColor.addTransformation(nToken, rTransformation.mnValue * 10);
    return aColor;
}

// the gradient that the theme's fill style nThemedIdx gives a shape with the colour aPhClr, as
// the import makes it; nothing where that style is no gradient
std::optional<awt::Gradient2> styleGradientOf(const model::Theme& rTheme, sal_Int32 nThemedIdx,
                                              ::Color aPhClr, const GraphicHelper& rHelper)
{
    // 1 to 3 are the fill styles, from 1001 on the background fill styles
    const bool bBackground(nThemedIdx > 1000);
    const std::vector<model::FillStyle>& rStyles(
        bBackground ? rTheme.getFormatScheme().getBackgroundFillStyleList()
                    : rTheme.getFormatScheme().getFillStyleList());
    const sal_Int32 nIndex(nThemedIdx - (bBackground ? 1001 : 1));
    if (nThemedIdx < 1 || nIndex < 0 || o3tl::make_unsigned(nIndex) >= rStyles.size()
        || !rStyles[nIndex].mpFill || rStyles[nIndex].mpFill->meType != model::FillType::Gradient)
        return std::nullopt;
    const model::GradientFill& rTheirs(
        static_cast<const model::GradientFill&>(*rStyles[nIndex].mpFill));

    FillProperties aFill;
    aFill.moFillType = XML_gradFill;
    for (const model::GradientStop& rStop : rTheirs.maGradientStops)
        aFill.maGradientProps.maGradientStops.emplace(rStop.mfPosition, colorOf(rStop.maColor));
    aFill.maGradientProps.moRotateWithShape = rTheirs.mbRotateWithShape;
    const auto aRectangle = [](const model::RelativeRectangle& rRectangle) {
        return geometry::IntegerRectangle2D(rRectangle.mnLeft, rRectangle.mnTop,
                                            rRectangle.mnRight, rRectangle.mnBottom);
    };
    switch (rTheirs.meGradientType)
    {
        case model::GradientType::Linear:
            aFill.maGradientProps.moShadeAngle = rTheirs.maLinearGradient.mnAngle;
            aFill.maGradientProps.moShadeScaled = rTheirs.maLinearGradient.mbScaled;
            break;
        case model::GradientType::Circle:
            aFill.maGradientProps.moGradientPath = XML_circle;
            break;
        case model::GradientType::Rectangle:
            aFill.maGradientProps.moGradientPath = XML_rect;
            break;
        case model::GradientType::Shape:
            aFill.maGradientProps.moGradientPath = XML_shape;
            break;
        default:
            break;
    }
    if (aFill.maGradientProps.moGradientPath)
        aFill.maGradientProps.moFillToRect = aRectangle(rTheirs.maFillToRectangle);
    if (!rTheirs.maTileRectangle.isZero())
        aFill.maGradientProps.moTileRect = aRectangle(rTheirs.maTileRectangle);

    // the transparency of the gradient is left out, it would go into a table of the document
    static const ShapePropertyIds aIds([] {
        ShapePropertyIds aOut(ShapePropertyInfo::DEFAULT.mrPropertyIds);
        aOut[ShapeProperty::GradientTransparency] = -1;
        return aOut;
    }());
    static const ShapePropertyInfo aInfo(aIds, true, false, false, false, false);
    ModelObjectHelper aNoTables{ uno::Reference<lang::XMultiServiceFactory>() };
    ShapePropertyMap aMap(aNoTables, aInfo);
    aFill.pushToPropMap(aMap, rHelper, 0, aPhClr);
    awt::Gradient2 aGradient;
    if (!(aMap.getProperty(PROP_FillGradient) >>= aGradient))
        return std::nullopt;
    return aGradient;
}

// Whether the gradient of a shape is the one worked out for it: the same form and the same
// colours where they change, each within the rounding of the spread as for a solid fill.
bool isGradientOf(const uno::Reference<beans::XPropertySet>& rProps,
                  const awt::Gradient2& rWorkedOut)
{
    awt::Gradient2 aOwn;
    if (!(rProps->getPropertyValue(u"FillGradient"_ustr) >>= aOwn))
        return false;
    if (aOwn.Style != rWorkedOut.Style || aOwn.Angle != rWorkedOut.Angle
        || aOwn.Border != rWorkedOut.Border || aOwn.XOffset != rWorkedOut.XOffset
        || aOwn.YOffset != rWorkedOut.YOffset
        || aOwn.ColorStops.getLength() != rWorkedOut.ColorStops.getLength())
        return false;
    for (sal_Int32 n = 0; n < aOwn.ColorStops.getLength(); ++n)
    {
        const awt::ColorStop& rOwn(aOwn.ColorStops[n]);
        const awt::ColorStop& rTheirs(rWorkedOut.ColorStops[n]);
        if (std::abs(rOwn.StopOffset - rTheirs.StopOffset) > 0.001
            || std::abs(rOwn.StopColor.Red - rTheirs.StopColor.Red) > 2.5 / 255.0
            || std::abs(rOwn.StopColor.Green - rTheirs.StopColor.Green) > 2.5 / 255.0
            || std::abs(rOwn.StopColor.Blue - rTheirs.StopColor.Blue) > 2.5 / 255.0)
            return false;
    }
    return true;
}

// What the style label of the shape's presentation point gives it, as the import does: the fill
// colour and the line colour of its place in the colour list, and the gradient of the style
// where its fill is one. Nothing where the shape or the label is unknown.
struct StyleLook
{
    std::optional<::Color> moFill;
    std::optional<::Color> moLine;
    std::optional<awt::Gradient2> moGradient;
};

// The looks the style labels give the shapes of one Diagram. Its shapes are on one page, so the
// theme and the helper for its colours are made once, with the first shape that has a theme.
class StyleLooks
{
public:
    StyleLooks(const DiagramData_oox& rData, const std::map<OUString, DiagramColor>* pColors,
               const std::map<OUString, DiagramStyle>* pStyles)
        : mrData(rData)
        , mpColors(pColors)
        , mpStyles(pStyles)
    {
    }

    StyleLook of(const uno::Reference<drawing::XShape>& rShape)
    {
        StyleLook aLook;
        const SdrObject* pObject(SdrObject::getSdrObjectFromXShape(rShape));
        if (!mpColors || !pObject)
            return aLook;
        const rtl::Reference<svx::diagram::Point> xPoint(
            mrData.getPointByModelID(pObject->getDiagramDataModelID()));
        if (!xPoint.is())
            return aLook;
        if (!mpTheme)
        {
            mpTheme = themeOf(rShape);
            if (mpTheme && mpTheme->getColorSet())
                mpHelper = std::make_unique<ThemeColorHelper>(*mpTheme->getColorSet());
        }
        if (!mpHelper)
            return aLook;
        const svx::diagram::PresentationValues& rPresentation(xPoint->getPresentation());
        const auto aColor = mpColors->find(rPresentation.msPresentationLayoutStyleLabel);
        if (aColor == mpColors->end())
            return aLook;
        const sal_Int32 nIndex(rPresentation.mnLayoutStyleIndex);
        const sal_Int32 nCount(rPresentation.mnLayoutStyleCount);
        aLook.moFill = listColorOf(aColor->second.maFillColors, nIndex, nCount, *mpHelper);
        aLook.moLine = listColorOf(aColor->second.maLineColors, nIndex, nCount, *mpHelper);
        if (mpStyles && aLook.moFill)
            if (const auto aStyle = mpStyles->find(rPresentation.msPresentationLayoutStyleLabel);
                aStyle != mpStyles->end())
                aLook.moGradient = styleGradientOf(
                    *mpTheme, aStyle->second.maFillStyle.mnThemedIdx, *aLook.moFill, *mpHelper);
        return aLook;
    }

private:
    const DiagramData_oox& mrData;
    const std::map<OUString, DiagramColor>* mpColors;
    const std::map<OUString, DiagramStyle>* mpStyles;
    std::shared_ptr<model::Theme> mpTheme;
    std::unique_ptr<ThemeColorHelper> mpHelper;
};
}

void DiagramData_oox::writeDiagramData(DrawingML& rOriginalDrawingML,
                                       sax_fastparser::FSHelperPtr& rTarget,
                                       std::u16string_view rDrawingRelId, bool bReducedData,
                                       const std::map<OUString, DiagramColor>* pColors,
                                       const std::map<OUString, DiagramStyle>* pStyles)
{
    if (!rTarget)
        return;

    // write header infos
    ::oox::core::XmlFilterBase* pOriginalFB(rOriginalDrawingML.GetFB());
    const OUString aNsDmlDiagram(pOriginalFB->getNamespaceURL(OOX_NS(dmlDiagram)));
    const OUString aNsDml(pOriginalFB->getNamespaceURL(OOX_NS(dml)));
    rTarget->startElementNS(XML_dgm, XML_dataModel,
        FSNS(XML_xmlns, XML_dgm), aNsDmlDiagram,
        FSNS(XML_xmlns, XML_a), aNsDml);

    // need to use a full ShapeExport to get the correct DocumentType suppport if SW export
    std::unique_ptr<ShapeExport> aShapeExport;

    if (!bReducedData)
    {
        aShapeExport.reset(new ShapeExport(XML_dsp, rTarget, nullptr, pOriginalFB, rOriginalDrawingML.GetDocumentType(), rOriginalDrawingML.GetTextExport(), true));
        aShapeExport->setDiagaramExport(true);
    }

    StyleLooks aStyleLooks(*this, pColors, pStyles);

    // write PointList
    rTarget->startElementNS(XML_dgm, XML_ptLst);
    for (const rtl::Reference<svx::diagram::Point>& rPoint : getPoints())
    {
        rtl::Reference<sax_fastparser::FastAttributeList> pAttributeList(sax_fastparser::FastSerializerHelper::createAttrList());

        pAttributeList->add(XML_modelId, rPoint->msModelId);
        addTypeConstantToFastAttributeList(rPoint->mnXMLType, pAttributeList, true);
        if (!rPoint->msCnxId.isEmpty())
            pAttributeList->add(XML_cxnId, rPoint->msCnxId);
        rTarget->startElementNS(XML_dgm, XML_pt, pAttributeList);

        // write basic Point infos
        rPoint->writeDiagramData_data(rTarget);

        if (!bReducedData)
        {
            // we need to find a XShape related to this Node (rPoint). Not
            // all Nodes have an associated XShape. First try direct find,
            // that will work e.g. for Objects in the Background (NOT our
            // own BGShape) that have no text, but might have a fill
            uno::Reference<drawing::XShape> xAssociatedShape(getXShapeByModelID(rPoint->msModelId));
            uno::Reference<beans::XPropertySet> xProps;
            bool bWriteFill(false);
            bool bWriteLine(false);
            bool bWriteText(false);

            // which paragraph of the shape represents this Point, -1 for all of them
            sal_Int32 nTextParagraph(-1);

            if (rPoint->mnXMLType == TypeConstant::XML_doc)
            {
                // this is the root point (see DiagramData_svx::getRootPoint())
                // for this MSO does not write fill or text at all, so suppress it.
                // Only an empty <dgm:spPr/> will be written (see else in
                // bWriteFill below)
            }
            else if (xAssociatedShape)
            {
                // only for those mentioned BgShapes because for TextNodes
                // (presName="textNode") the fill is written to the associated
                // text node (phldrT="[Text]")
                if (u"bgShp"_ustr == rPoint->getPresentation().msPresentationLayoutStyleLabel)
                {
                    // check for fill
                    xProps = xAssociatedShape;
                    bWriteFill = xProps->getPropertyValue(u"FillStyle"_ustr) != drawing::FillStyle_NONE;

                    // check for line, BGShapes can have that
                    bWriteLine = xProps->getPropertyValue(u"LineStyle"_ustr) != drawing::LineStyle_NONE;
                }
            }
            else
            {
                // for TextShapes it's more complex: this Node (rPoint) may be the
                // Node holdig the text, but the XShape referencing it is associated
                // with a Node that references this by using presAssocID. Use
                // getMasterXShapeForPoint that uses that association and try
                // to access the XShape containing the Text ModelData
                xAssociatedShape = getMasterXShapeForPoint(*rPoint, nTextParagraph);

                if (xAssociatedShape)
                {
                    // check for text
                    uno::Reference<text::XText> xText(xAssociatedShape, uno::UNO_QUERY);
                    bWriteText= xText && !xText->getString().isEmpty();

                    // check for fill. This is the associated TextNode (phldrT="[Text]")
                    // and the fill is added here, *not* at the XShape/Model node
                    xProps = xAssociatedShape;
                    bWriteFill = xProps->getPropertyValue(u"FillStyle"_ustr) != drawing::FillStyle_NONE;

                    // check for line.
                    bWriteLine = xProps->getPropertyValue(u"LineStyle"_ustr) != drawing::LineStyle_NONE;
                }
            }

            // a solid fill, a gradient and a solid line that are still what the style label gives
            // the shape are left to it, the reference program colours the node by its place in
            // the colour list then; what the user changed is written
            if ((bWriteFill || bWriteLine) && xAssociatedShape)
            {
                const StyleLook aLook(aStyleLooks.of(xAssociatedShape));
                if (bWriteFill && aLook.moFill
                    && xProps->getPropertyValue(u"FillStyle"_ustr).get<drawing::FillStyle>()
                           == drawing::FillStyle_SOLID
                    && isColorOf(xProps, u"FillColor"_ustr, *aLook.moFill))
                    bWriteFill = false;
                if (bWriteFill && aLook.moGradient
                    && xProps->getPropertyValue(u"FillStyle"_ustr).get<drawing::FillStyle>()
                           == drawing::FillStyle_GRADIENT
                    && isGradientOf(xProps, *aLook.moGradient))
                    bWriteFill = false;
                // the width of the theme's line is not compared, ODF keeps no line styles of
                // the theme and a document read from it has the default ones
                if (bWriteLine && aLook.moLine
                    && xProps->getPropertyValue(u"LineStyle"_ustr).get<drawing::LineStyle>()
                           == drawing::LineStyle_SOLID
                    && isColorOf(xProps, u"LineColor"_ustr, *aLook.moLine))
                    bWriteLine = false;
            }

            // write <spPr> element if bWriteFill or bWriteLine, it's before <t> element
            if (bWriteFill || bWriteLine)
            {
                rTarget->startElementNS(XML_dgm, XML_spPr);

                if (bWriteFill)
                    aShapeExport->WriteFill( xProps, xAssociatedShape->getSize());

                if (bWriteLine)
                    aShapeExport->WriteOutline( xProps );

                rTarget->endElementNS(XML_dgm, XML_spPr);
            }
            else
            {
                // write empty fill
                rTarget->singleElementNS(XML_dgm, XML_spPr);
            }

            if (bWriteText)
            {
                rTarget->startElementNS(XML_dgm, XML_t);
                aShapeExport->setDiagramModelTextExport(true, nTextParagraph,
                                                        rPoint->mnParagraphCount,
                                                        rPoint->mbCustomText);
                aShapeExport->WriteText(xAssociatedShape, false, true, XML_a);
                aShapeExport->setDiagramModelTextExport(false);
                rTarget->endElementNS(XML_dgm, XML_t);
            }
            else
            {
                const bool bWriteEmptyText(
                    TypeConstant::XML_parTrans == rPoint->mnXMLType ||
                    TypeConstant::XML_sibTrans == rPoint->mnXMLType ||
                    "textNode" == rPoint->getPresentation().msPresentationLayoutName);

                // empty text is written by MSO, but may not be needed. For now, just do it
                static bool bSuppressEmptyText(false);

                if (bWriteEmptyText && !bSuppressEmptyText)
                {
                    rTarget->startElementNS(XML_dgm, XML_t);
                    rTarget->singleElementNS(XML_a, XML_bodyPr);
                    rTarget->singleElementNS(XML_a, XML_lstStyle);
                    rTarget->startElementNS(XML_a, XML_p);
                    rTarget->singleElementNS(XML_a, XML_endParaRPr, XML_lang, "en-US");
                    rTarget->endElementNS(XML_a, XML_p);
                    rTarget->endElementNS(XML_dgm, XML_t);
                }
            }
        }

        rTarget->endElementNS(XML_dgm, XML_pt);
    }

    rTarget->endElementNS(XML_dgm, XML_ptLst);

    // write ConnectorList
    rTarget->startElementNS(XML_dgm, XML_cxnLst);
    for (const rtl::Reference<svx::diagram::Connection>& rConnection : getConnections())
        rConnection->writeDiagramData_connection(rTarget);
    rTarget->endElementNS(XML_dgm, XML_cxnLst);

    if (!bReducedData)
    {
        // write BGFill
        rTarget->startElementNS(XML_dgm, XML_bg);

        // there is *no* export for oox::drawingml::FillProperties which we have in mpBackgroundShapeFillProperties.
        // searching for 'XML_.*XML_noFill' shows that there is also a pretty direct export for FillStyle in Chart2,
        // maybe that could be adapted for general use.
        // But there is DrawingML::WriteFill, that needs the XShape, sax_fastparser::FSHelper and a XmlFilterBase. We
        // can organize all that and then export from XShape model data.
        // For The BGShape is is okay since in MSO Diagram data no shape for that exists anyways, it's just
        // FillAttributes and a XShape for BG needs to exist in DrawObject model anytime anyways, see
        // Diagram::createShapeHierarchyFromModel. This will also allow to use existing stuff like standard dialogs
        // and more for later offering changing the Background of a Diagram.
        // Note that an incarnation of BG as XShape is also needed to 'carry' the correct Size for that Diagram.
        uno::Reference<drawing::XShape> xBgShape(getXShapeByModelID(EMPTY_OUSTRING));

        if (xBgShape.is())
        {
            // use created temporary ShapeExport with correct DocumentType
            aShapeExport->WriteFill( xBgShape, xBgShape->getSize());
        }

        rTarget->endElementNS(XML_dgm, XML_bg);

        bool bBGLineStyleWritten(false);
        if (xBgShape.is())
        {
            bBGLineStyleWritten = xBgShape->getPropertyValue(u"LineStyle"_ustr) != drawing::LineStyle_NONE;

            if (bBGLineStyleWritten)
            {
                rTarget->startElementNS(XML_dgm, XML_whole);
                aShapeExport->WriteOutline( xBgShape );
                rTarget->endElementNS(XML_dgm, XML_whole);
            }
        }

        if (!bBGLineStyleWritten)
            rTarget->singleElementNS(XML_dgm, XML_whole);

        // write ExtList & it's contents
        // Note: I *tried* to use XML_dsp and xmlns:dsp, but these are not defined, thus
        // for this case where the only relevant data is the 'relId' entry I will allow
        // to construct the XML statement by own string concatenation
        rTarget->startElementNS(XML_dgm, XML_extLst);
        const OUString rNsDsp(pOriginalFB->getNamespaceURL(OOX_NS(dsp)));
        rTarget->startElementNS(XML_a, XML_ext, XML_uri, rNsDsp);
        OUString aDspLine(u"<dsp:dataModelExt xmlns:dsp=\""_ustr + rNsDsp + u"\" "_ustr);
        if (!rDrawingRelId.empty())
        {
            aDspLine += u"relId=\""_ustr + rDrawingRelId + u"\" "_ustr;
        }
        aDspLine += u"minVer=\""_ustr + aNsDmlDiagram + u"\"/>"_ustr;
        rTarget->write(aDspLine);
        rTarget->endElementNS(XML_a, XML_ext);
        rTarget->endElementNS(XML_dgm, XML_extLst);
    }

    rTarget->endElementNS(XML_dgm, XML_dataModel);
    rTarget->endDocument();
}

DiagramData_oox::DiagramData_oox()
: svx::diagram::DiagramData_svx()
, mpBackgroundShapeFillProperties( std::make_shared<FillProperties>() )
, mpBackgroundShapeLineProperties( std::make_shared<LineProperties>() )
{
}

DiagramData_oox::DiagramData_oox(DiagramData_oox const& rSource)
: svx::diagram::DiagramData_svx(rSource)
, mpBackgroundShapeFillProperties(rSource.mpBackgroundShapeFillProperties)
, mpBackgroundShapeLineProperties(rSource.mpBackgroundShapeLineProperties)
, maPointShapeMap()
{
}

DiagramData_oox::~DiagramData_oox()
{
}

#ifdef DBG_UTIL
static void Connection_dump(const svx::diagram::Connection& rConnection)
{
    SAL_INFO(
        "oox.drawingml",
        "  CNX: modelId " << rConnection.msModelId << ", srcId " << rConnection.msSourceId << ", dstId "
            << rConnection.msDestId << ", parTransId " << rConnection.msParTransId << ", presId "
            << rConnection.msPresId << ", sibTransId " << rConnection.msSibTransId << ", srcOrd "
            << rConnection.mnSourceOrder << ", dstOrd " << rConnection.mnDestOrder);
}

static void Point_dump(const svx::diagram::Point& rPoint, const uno::Reference<drawing::XShape>& rXShape)
{
    SAL_INFO("oox.drawingml", "PT: " << rXShape.is() << ", cnxId " << rPoint.msCnxId << ", modelId " << rPoint.msModelId << ", type " << rPoint.mnXMLType);

    const svx::diagram::RootValues& rRootVals(rPoint.getRoot());
    const svx::diagram::PreservedValues& rPres(rPoint.getPreserved());
    SAL_INFO("oox.drawingml", "  PRS_0: " << rRootVals.msColorTransformCategoryId << "," << rRootVals.msColorTransformTypeId << "," << rRootVals.msLayoutCategoryId << "," << rRootVals.msLayoutTypeId << "," << rPoint.msPlaceholderText);
    SAL_INFO("oox.drawingml", "  PRS_1: " << rPoint.getPresentation().msPresentationAssociationId << "," << rPoint.getPresentation().msPresentationLayoutName << "," << rPoint.getPresentation().msPresentationLayoutStyleLabel << "," << rRootVals.msQuickStyleCategoryId << "," << rRootVals.msQuickStyleTypeId);
    SAL_INFO("oox.drawingml", "  PRS_2: " << rPres.mnCustomAngle << "," << rPres.mnPercentageNeighbourWidth << "," << rPres.mnPercentageNeighbourHeight << "," << rPres.mnPercentageOwnWidth << "," << rPres.mnPercentageOwnHeight);
    SAL_INFO("oox.drawingml", "  PRS_3: " << rPres.mnIncludeAngleScale<< rPres.mnRadiusScale << "," << rPres.mnWidthScale << "," << rPres.mnHeightScale << "," << rPres.mnWidthOverride << "," << rPres.mnHeightOverride << "," <<  rPoint.getPresentation().mnLayoutStyleCount << "," << rPoint.getPresentation().mnLayoutStyleIndex);
    SAL_INFO("oox.drawingml", "  PRS_4: " << rPres.mbCoherent3DOffset << "," << rPres.mbCustomHorizontalFlip << "," << rPres.mbCustomVerticalFlip << "," << rPoint.mbCustomText << "," << rPres.mbIsPlaceholder << "," << rPoint.mnParagraphCount);

    const svx::diagram::PresentationLayoutVariables& rVars(rPoint.getLayoutVariables());
    SAL_INFO("oox.drawingml", "  PLV_0: " << rVars.msResizeHandles << ","
             << rVars.mnMaxChildren << "," << rVars.mnPreferredChildren << ","
             << rVars.mnDirection << "," << rVars.mbOrgChartEnabled << ","
             << rVars.mbBulletEnabled);
    SAL_INFO("oox.drawingml", "  PLV_1: "
             << (rVars.moHierarchyBranch.has_value() ? rVars.moHierarchyBranch.value() : 0));

}

void DiagramData_oox::dump() const
{
    size_t a = maConnections.size();
    SAL_INFO("oox.drawingml", "Dgm: DiagramData_oox # of cnx: " << a );
    a = 0;
    for (const rtl::Reference<svx::diagram::Connection>& rConnection : maConnections)
    {
        SAL_INFO("oox.drawingml", "cnx #" << a++ << ":");
        Connection_dump(*rConnection);
    }

    a = maPoints.size();
    SAL_INFO("oox.drawingml", "Dgm: DiagramData_oox # of pt: " << a );
    a = 0;
    for (const rtl::Reference<svx::diagram::Point>& rPoint : maPoints)
    {
        SAL_INFO("oox.drawingml", "pt #" << a++ << ":");
        Point_dump(*rPoint, getXShapeByModelID(rPoint->msModelId));
    }
}
#endif

void DiagramData_oox::buildDiagramDataModel(bool bClearOoxShapes)
{
    if(bClearOoxShapes)
    {
        // Delete/remove all existing oox::drawingml::Shape
        maPointShapeMap.clear();
    }

    // the paragraphs of each Point's text, as the file gives them
    if (!bClearOoxShapes)
        for (const rtl::Reference<svx::diagram::Point>& rPoint : getPoints())
            if (const Shape* pShape = getOrCreateAssociatedShape(*rPoint);
                pShape && pShape->getTextBody())
                rPoint->mnParagraphCount = std::max<sal_Int32>(
                    1, pShape->getTextBody()->getParagraphs().size());

    // call parent
    svx::diagram::DiagramData_svx::buildDiagramDataModel(bClearOoxShapes);

    if(bClearOoxShapes)
    {
        // re-create all existing oox::drawingml::Shape
        svx::diagram::Points& rPoints = getPoints();

        for (const rtl::Reference<svx::diagram::Point>& point : rPoints)
        {
            // Create/get shape. Re-create here, that may also set needed
            // and available data from the Diagram ModelData at the Shape
            getOrCreateAssociatedShape(*point, true);
        }
    }
}

}

/* vim:set shiftwidth=4 softtabstop=4 expandtab: */
