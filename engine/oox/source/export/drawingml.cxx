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

#include <config_features.h>

#include <oox/drawingml/diagram/diagramhelper_oox.hxx>
#include <config_folders.h>
#include <rtl/bootstrap.hxx>
#include <rtl/character.hxx>
#include <sal/log.hxx>
#include <oox/core/xmlfilterbase.hxx>
#include <oox/export/drawingml.hxx>
#include <oox/export/ThemeExport.hxx>
#include <oox/export/utils.hxx>
#include <oox/helper/propertyset.hxx>
#include <oox/drawingml/color.hxx>
#include <drawingml/fillproperties.hxx>
#include <drawingml/fontworkhelpers.hxx>
#include <drawingml/textparagraph.hxx>
#include <drawingml/textfont.hxx>
#include <oox/token/namespaces.hxx>
#include <oox/token/properties.hxx>
#include <oox/token/relationship.hxx>
#include <oox/token/tokens.hxx>
#include <oox/drawingml/drawingmltypes.hxx>
#include <svtools/unitconv.hxx>
#include <sax/fastattribs.hxx>
#include <comphelper/diagnose_ex.hxx>
#include <comphelper/processfactory.hxx>
#include <comphelper/string.hxx>
#include <i18nlangtag/languagetag.hxx>
#include <i18nlangtag/mslangid.hxx>
#include <basegfx/matrix/b2dhommatrixtools.hxx>
#include <basegfx/range/b2drange.hxx>
#include <basegfx/utils/gradienttools.hxx>

#include <numeric>
#include <functional>
#include <map>
#include <optional>
#include <comphelper/scopeguard.hxx>
#include <string_view>
#include <array>
#include <set>

#include <com/sun/star/awt/CharSet.hpp>
#include <com/sun/star/awt/FontDescriptor.hpp>
#include <com/sun/star/awt/FontFamily.hpp>
#include <com/sun/star/awt/FontPitch.hpp>
#include <com/sun/star/awt/FontSlant.hpp>
#include <com/sun/star/awt/FontStrikeout.hpp>
#include <com/sun/star/awt/FontWeight.hpp>
#include <com/sun/star/awt/FontUnderline.hpp>
#include <com/sun/star/awt/Gradient.hpp>
#include <com/sun/star/awt/Gradient2.hpp>
#include <com/sun/star/beans/XPropertySet.hpp>
#include <com/sun/star/beans/XPropertyState.hpp>
#include <com/sun/star/beans/XPropertySetInfo.hpp>
#include <com/sun/star/container/XEnumerationAccess.hpp>
#include <com/sun/star/container/XIndexAccess.hpp>
#include <com/sun/star/container/XNameAccess.hpp>
#include <com/sun/star/drawing/BitmapMode.hpp>
#include <com/sun/star/drawing/ColorMode.hpp>
#include <com/sun/star/drawing/EnhancedCustomShapeAdjustmentValue.hpp>
#include <com/sun/star/drawing/EnhancedCustomShapeParameterPair.hpp>
#include <com/sun/star/drawing/PolyPolygonBezierCoords.hpp>
#include <com/sun/star/drawing/EnhancedCustomShapeParameterType.hpp>
#include <com/sun/star/drawing/EnhancedCustomShapeSegment.hpp>
#include <com/sun/star/drawing/EnhancedCustomShapeSegmentCommand.hpp>
#include <com/sun/star/drawing/FillStyle.hpp>
#include <com/sun/star/drawing/Hatch.hpp>
#include <com/sun/star/drawing/LineDash.hpp>
#include <com/sun/star/drawing/LineJoint.hpp>
#include <com/sun/star/drawing/LineStyle.hpp>
#include <com/sun/star/drawing/TextFitToSizeType.hpp>
#include <com/sun/star/drawing/TextHorizontalAdjust.hpp>
#include <com/sun/star/drawing/TextVerticalAdjust.hpp>
#include <com/sun/star/drawing/XShape.hpp>
#include <com/sun/star/drawing/XShapes.hpp>
#include <com/sun/star/frame/XModel.hpp>
#include <com/sun/star/graphic/XGraphic.hpp>
#include <com/sun/star/i18n/ScriptType.hpp>
#include <com/sun/star/i18n/BreakIterator.hpp>
#include <com/sun/star/i18n/XBreakIterator.hpp>
#include <com/sun/star/io/XOutputStream.hpp>
#include <com/sun/star/lang/XMultiServiceFactory.hpp>
#include <com/sun/star/style/LineSpacing.hpp>
#include <com/sun/star/style/LineSpacingMode.hpp>
#include <com/sun/star/text/WritingMode.hpp>
#include <com/sun/star/text/WritingMode2.hpp>
#include <com/sun/star/text/GraphicCrop.hpp>
#include <com/sun/star/text/XText.hpp>
#include <com/sun/star/text/XTextColumns.hpp>
#include <com/sun/star/text/XTextContent.hpp>
#include <com/sun/star/text/XTextField.hpp>
#include <com/sun/star/text/XTextRange.hpp>
#include <com/sun/star/text/XTextFrame.hpp>
#include <com/sun/star/style/CaseMap.hpp>
#include <cpo/xml/dom/XNodeList.hpp>
#include <com/sun/star/xml/sax/Writer.hpp>
#include <com/sun/star/xml/sax/XSAXSerializable.hpp>
#include <com/sun/star/container/XNamed.hpp>
#include <com/sun/star/drawing/XDrawPages.hpp>
#include <com/sun/star/drawing/XDrawPagesSupplier.hpp>
#include <com/sun/star/drawing/RectanglePoint.hpp>

#include <comphelper/propertyvalue.hxx>
#include <comphelper/sequenceashashmap.hxx>
#include <basegfx/units/Length.hxx>
#include <comphelper/random.hxx>
#include <comphelper/seqstream.hxx>
#include <comphelper/storagehelper.hxx>
#include <comphelper/xmltools.hxx>
#include <o3tl/any.hxx>
#include <o3tl/safeint.hxx>
#include <o3tl/string_view.hxx>
#include <tools/stream.hxx>
#include <tools/UnitConversion.hxx>
#include <unotools/fontdefs.hxx>
#include <vcl/alpha.hxx>
#include <vcl/cvtgrf.hxx>
#include <vcl/svapp.hxx>
#include <vcl/embeddedfontsmanager.hxx>
#include <rtl/strbuf.hxx>
#include <filter/msfilter/escherex.hxx>
#include <filter/msfilter/util.hxx>
#include <editeng/outlobj.hxx>
#include <editeng/svxenum.hxx>
#include <editeng/unonames.hxx>
#include <editeng/unoprnms.hxx>
#include <editeng/flditem.hxx>
#include <editeng/escapementitem.hxx>
#include <editeng/unonrule.hxx>
#include <docmodel/theme/ThemeStyleRef.hxx>
#include <docmodel/theme/Theme.hxx>
#include <docmodel/uno/UnoComplexColor.hxx>
#include <svx/svdobj.hxx>
#include <docmodel/uno/UnoBlurEffect.hxx>
#include <docmodel/uno/UnoGlowEffect.hxx>
#include <docmodel/uno/UnoInnerShadowEffect.hxx>
#include <docmodel/uno/UnoReflectionEffect.hxx>
#include <docmodel/uno/UnoSoftEdgeEffect.hxx>
#include <svx/svdmodel.hxx>
#include <svx/svdoashp.hxx>
#include <svx/svdomedia.hxx>
#include <svx/svdtrans.hxx>
#include <svx/unoshape.hxx>
#include <svx/EnhancedCustomShape2d.hxx>
#include <svx/EnhancedCustomShapeFunctionParser.hxx>
#include <drawingml/presetgeometrynames.hxx>
#include <docmodel/uno/UnoGradientTools.hxx>
#include <svx/svdpage.hxx>
#include <svx/diagram/DiagramHelper_svx.hxx>

using namespace ::css;
using namespace ::css::beans;
using namespace ::css::drawing;
using namespace ::css::i18n;
using namespace ::css::style;
using namespace ::css::text;
using namespace ::cpo;
using namespace ::cpo::uno;
using namespace ::css::container;
using namespace ::com::sun::star::drawing::EnhancedCustomShapeSegmentCommand;

using ::css::io::XOutputStream;
using ::sax_fastparser::FSHelperPtr;
using ::sax_fastparser::FastSerializerHelper;

namespace
{
constexpr std::array<OString, 12> g_aSchemeColorNames {
    "dk1"_ostr, "lt1"_ostr, "dk2"_ostr, "lt2"_ostr,
    "accent1"_ostr, "accent2"_ostr, "accent3"_ostr,
    "accent4"_ostr, "accent5"_ostr, "accent6"_ostr,
    "hlink"_ostr, "folHlink"_ostr,
};

constexpr std::array<OString, 12> g_aSchemeColorNamesText {
    "tx1"_ostr, "bg1"_ostr, "tx2"_ostr, "bg2"_ostr,
    "accent1"_ostr, "accent2"_ostr, "accent3"_ostr,
    "accent4"_ostr, "accent5"_ostr, "accent6"_ostr,
    "hlink"_ostr, "folHlink"_ostr,
};

/** converts 1/100mm to the ST_TextSpacingPoint (1/100pt) */
sal_Int64 toTextSpacingPoint(sal_Int64 mm100)
{
    constexpr auto mdToPt = o3tl::getConversionMulDiv(o3tl::Length::mm100, o3tl::Length::pt);
    constexpr o3tl::detail::m_and_d md(mdToPt.first * 100, mdToPt.second);
    return o3tl::convert(mm100, md.m, md.d);
}

const sal_Int32 Tag_TextEffects = 1;
}

namespace oox::drawingml {

URLTransformer::~URLTransformer()
{
}

OUString URLTransformer::getTransformedString(const OUString& rString) const
{
    return rString;
}

bool URLTransformer::isExternalURL(const OUString& rURL) const
{
    bool bExternal = true;
    if (rURL.startsWith("#"))
        bExternal = false;
    return bExternal;
}

sal_Int32 URLTransformer::getExternalLinkIndex(const OUString& /*rUrl*/) const
{
    return 0;
}

GraphicExportCache& GraphicExportCache::get()
{
    static GraphicExportCache staticGraphicExportCache;
    return staticGraphicExportCache;
}

static cpo::uno::Any getLineDash( const cpo::uno::Reference<css::frame::XModel>& xModel, const OUString& rDashName )
    {
        cpo::uno::Reference<css::lang::XMultiServiceFactory> xFact(xModel, cpo::uno::UNO_QUERY);
        cpo::uno::Reference<css::container::XNameAccess> xNameAccess(
            xFact->createInstance(u"com.sun.star.drawing.DashTable"_ustr),
            cpo::uno::UNO_QUERY );
        if(xNameAccess.is())
        {
            if (!xNameAccess->hasByName(rDashName))
                return cpo::uno::Any();

            return xNameAccess->getByName(rDashName);
        }

        return cpo::uno::Any();
    }

namespace
{
void WriteGradientPath(const basegfx::BGradient& rBGradient, const FSHelperPtr& pFS, const bool bCircle)
{
    pFS->startElementNS(XML_a, XML_path, XML_path, bCircle ? "circle" : "rect");

    // Write the focus rectangle. Work with the focus point, and assume
    // that it extends 50% in all directions.  The below
    // left/top/right/bottom values are percentages, where 0 means the
    // edge of the tile rectangle and 100% means the center of it.
    rtl::Reference<sax_fastparser::FastAttributeList> pAttributeList(
        sax_fastparser::FastSerializerHelper::createAttrList());
    sal_Int32 nLeftPercent = rBGradient.GetXOffset();
    pAttributeList->add(XML_l, OString::number(nLeftPercent * PER_PERCENT));
    sal_Int32 nTopPercent = rBGradient.GetYOffset();
    pAttributeList->add(XML_t, OString::number(nTopPercent * PER_PERCENT));
    sal_Int32 nRightPercent = 100 - rBGradient.GetXOffset();
    pAttributeList->add(XML_r, OString::number(nRightPercent * PER_PERCENT));
    sal_Int32 nBottomPercent = 100 - rBGradient.GetYOffset();
    pAttributeList->add(XML_b, OString::number(nBottomPercent * PER_PERCENT));
    pFS->singleElementNS(XML_a, XML_fillToRect, pAttributeList);

    pFS->endElementNS(XML_a, XML_path);
}
}

DrawingML::DrawingML(::sax_fastparser::FSHelperPtr pFS, ::oox::core::XmlFilterBase* pFB, DocumentType eDocumentType, DMLTextExport* pTextExport)
    : meDocumentType(eDocumentType)
    , mpTextExport(pTextExport)
    , mpFS(std::move(pFS))
    , mpFB(pFB)
    , mbIsBackgroundDark(false)
    , mbPlaceholder(false)
    , mbDiagaramExport(false)
    , mbDiagaramReplacementExport(false)
    , mbDiagramModelTextExport(false)
    , mnDiagramModelTextParagraph(-1)
    , mnDiagramModelTextParagraphCount(1)
{
    uno::Reference<beans::XPropertySet> xSettings(pFB->getModelFactory()->createInstance(u"com.sun.star.document.Settings"_ustr), uno::UNO_QUERY);
    if (xSettings.is())
    {
        try
        {
            xSettings->getPropertyValue(u"EmbedFonts"_ustr) >>= mbEmbedFonts;
        }
        catch (Exception& )
        {
        }
    }
}

sal_Int16 DrawingML::GetScriptType(const OUString& rStr)
{
    if (rStr.getLength() > 0)
    {
        static Reference<css::i18n::XBreakIterator> xBreakIterator =
            css::i18n::BreakIterator::create(comphelper::getProcessComponentContext());

        sal_Int16 nScriptType = xBreakIterator->getScriptType(rStr, 0);

        if (nScriptType == css::i18n::ScriptType::WEAK)
        {
            sal_Int32 nPos = xBreakIterator->nextScript(rStr, 0, nScriptType);
            if (nPos < rStr.getLength())
                nScriptType = xBreakIterator->getScriptType(rStr, nPos);

        }

        if (nScriptType != css::i18n::ScriptType::WEAK)
            return nScriptType;
    }

    return css::i18n::ScriptType::LATIN;
}

bool DrawingML::GetProperty( const Reference< XPropertySet >& rXPropertySet, const OUString& aName )
{
    try
    {
        mAny = rXPropertySet->getPropertyValue(aName);
        if (mAny.hasValue())
            return true;
    }
    catch( const Exception& )
    {
        /* printf ("exception when trying to get value of property: %s\n", aName.toUtf8()); */
    }
    return false;
}

bool DrawingML::GetPropertyAndState( const Reference< XPropertySet >& rXPropertySet, const Reference< XPropertyState >& rXPropertyState, const OUString& aName, PropertyState& eState )
{
    try
    {
        mAny = rXPropertySet->getPropertyValue(aName);
        if (mAny.hasValue())
        {
            eState = rXPropertyState->getPropertyState(aName);
            return true;
        }
    }
    catch( const Exception& )
    {
        /* printf ("exception when trying to get value of property: %s\n", aName.toUtf8()); */
    }
    return false;
}

bool DrawingML::GetDirectProperty(
    const cpo::uno::Reference<css::beans::XPropertySet>& rXPropSet,
    const cpo::uno::Reference<css::beans::XPropertyState>& rXPropState, const OUString& aName)
{
    PropertyState state;
    return GetPropertyAndState(rXPropSet, rXPropState, aName, state)
           && state == beans::PropertyState_DIRECT_VALUE;
}

sal_Int32 DrawingML::GetFontPitchFamily(const cpo::uno::Reference<beans::XPropertySet>& rXPropSet,
                                        const OUString& rPitchName, const OUString& rFamilyName)
{
    sal_Int16 nFontPitch = awt::FontPitch::DONTKNOW;
    if (GetProperty(rXPropSet, rPitchName))
        mAny >>= nFontPitch;
    sal_Int16 nFontFamily = awt::FontFamily::DONTKNOW;
    if (GetProperty(rXPropSet, rFamilyName))
        mAny >>= nFontFamily;
    return TextFont::makePitchFamily(nFontPitch, nFontFamily);
}

void DrawingML::WriteFontElement(sal_Int32 nElement, const OUString& rTypeface,
                                 const cpo::uno::Reference<beans::XPropertySet>& rXPropSet,
                                 const OUString& rPitchName, const OUString& rFamilyName)
{
    OUString aTypeface(rTypeface);
    if (!mbEmbedFonts || EmbeddedFontsManager::isCommonFont(aTypeface))
    {
        OUString aSubstName(GetSubsFontName(aTypeface, SubsFontFlags::ONLYONE | SubsFontFlags::MS));
        if (!aSubstName.isEmpty())
            aTypeface = aSubstName;
    }

    sal_Int32 nPitchFamily = GetFontPitchFamily(rXPropSet, rPitchName, rFamilyName);
    mpFS->singleElementNS(XML_a, nElement, XML_typeface, aTypeface, XML_pitchFamily,
                          sax_fastparser::UseIf(OString::number(nPitchFamily), nPitchFamily != 0));
}

namespace
{
/// Gets hexa value of color on string format.
OString getColorStr(const ::Color nColor)
{
    // Transparency is a separate element.
    return I32SHEX(sal_uInt32(nColor) & 0x00FFFFFF);
}
}

void DrawingML::WriteColor( ::Color nColor, sal_Int32 nAlpha )
{
    const auto sColor = getColorStr(nColor);
    if( nAlpha < MAX_PERCENT )
    {
        mpFS->startElementNS(XML_a, XML_srgbClr, XML_val, sColor);
        assert(nAlpha >= 0);
        mpFS->singleElementNS(XML_a, XML_alpha, XML_val, OString::number(nAlpha));
        mpFS->endElementNS( XML_a, XML_srgbClr );

    }
    else
    {
        mpFS->singleElementNS(XML_a, XML_srgbClr, XML_val, sColor);
    }
}

void DrawingML::WriteColor( const OUString& sColorSchemeName, const Sequence< PropertyValue >& aTransformations, sal_Int32 nAlpha )
{
    // prevent writing a tag with empty val attribute
    if( sColorSchemeName.isEmpty() )
        return;

    if( aTransformations.hasElements() )
    {
        mpFS->startElementNS(XML_a, XML_schemeClr, XML_val, sColorSchemeName);
        WriteColorTransformations( aTransformations, nAlpha );
        mpFS->endElementNS( XML_a, XML_schemeClr );
    }
    else if(nAlpha < MAX_PERCENT)
    {
        mpFS->startElementNS(XML_a, XML_schemeClr, XML_val, sColorSchemeName);
        mpFS->singleElementNS(XML_a, XML_alpha, XML_val, OString::number(nAlpha));
        mpFS->endElementNS( XML_a, XML_schemeClr );
    }
    else
    {
        mpFS->singleElementNS(XML_a, XML_schemeClr, XML_val, sColorSchemeName);
    }
}

void DrawingML::WriteColor( const ::Color nColor, const Sequence< PropertyValue >& aTransformations, sal_Int32 nAlpha )
{
    const auto sColor = getColorStr(nColor);
    if( aTransformations.hasElements() )
    {
        mpFS->startElementNS(XML_a, XML_srgbClr, XML_val, sColor);
        WriteColorTransformations(aTransformations, nAlpha);
        mpFS->endElementNS(XML_a, XML_srgbClr);
    }
    else if(nAlpha < MAX_PERCENT)
    {
        mpFS->startElementNS(XML_a, XML_srgbClr, XML_val, sColor);
        assert(nAlpha >= 0);
        mpFS->singleElementNS(XML_a, XML_alpha, XML_val, OString::number(nAlpha));
        mpFS->endElementNS(XML_a, XML_srgbClr);
    }
    else
    {
        mpFS->singleElementNS(XML_a, XML_srgbClr, XML_val, sColor);
    }
}

void DrawingML::WriteColorTransformations( const Sequence< PropertyValue >& aTransformations, sal_Int32 nAlpha )
{
    for( const auto& rTransformation : aTransformations )
    {
        sal_Int32 nToken = Color::getColorTransformationToken( rTransformation.Name );
        if( nToken != XML_TOKEN_INVALID && rTransformation.Value.hasValue() )
        {
            if(nToken == XML_alpha && nAlpha < MAX_PERCENT)
            {
                assert(nAlpha >= 0);
                mpFS->singleElementNS(XML_a, nToken, XML_val, OString::number(nAlpha));
            }
            else
            {
                sal_Int32 nValue = rTransformation.Value.get<sal_Int32>();
                mpFS->singleElementNS(XML_a, nToken, XML_val, OString::number(nValue));
            }
        }
    }
}

void DrawingML::WriteSolidFill( ::Color nColor, sal_Int32 nAlpha )
{
    mpFS->startElementNS(XML_a, XML_solidFill);
    WriteColor( nColor, nAlpha );
    mpFS->endElementNS( XML_a, XML_solidFill );
}

void DrawingML::WriteSolidFill( const OUString& sSchemeName, const Sequence< PropertyValue >& aTransformations, sal_Int32 nAlpha )
{
    mpFS->startElementNS(XML_a, XML_solidFill);
    WriteColor( sSchemeName, aTransformations, nAlpha );
    mpFS->endElementNS( XML_a, XML_solidFill );
}

void DrawingML::WriteSolidFill( const ::Color nColor, const Sequence< PropertyValue >& aTransformations, sal_Int32 nAlpha )
{
    mpFS->startElementNS(XML_a, XML_solidFill);
    WriteColor(nColor, aTransformations, nAlpha);
    mpFS->endElementNS(XML_a, XML_solidFill);
}

void DrawingML::WriteSolidFill( const Reference< XPropertySet >& rXPropSet )
{
    // get fill color
    if ( !GetProperty( rXPropSet, u"FillColor"_ustr ) )
        return;
    sal_uInt32 nFillColor = mAny.get<sal_uInt32>();

    // get InteropGrabBag and search the relevant attributes
    OUString sColorFillScheme;
    sal_uInt32 nOriginalColor = 0;
    Sequence< PropertyValue > aStyleProperties, aTransformations;
    if ( GetProperty( rXPropSet, u"InteropGrabBag"_ustr ) )
    {
        Sequence< PropertyValue > aGrabBag;
        mAny >>= aGrabBag;
        for (const auto& rProp : aGrabBag)
        {
            if( rProp.Name == "SpPrSolidFillSchemeClr" )
                rProp.Value >>= sColorFillScheme;
            else if( rProp.Name == "OriginalSolidFillClr" )
                rProp.Value >>= nOriginalColor;
            else if( rProp.Name == "StyleFillRef" )
                rProp.Value >>= aStyleProperties;
            else if( rProp.Name == "SpPrSolidFillSchemeClrTransformations" )
                rProp.Value >>= aTransformations;
        }
    }

    sal_Int32 nAlpha = MAX_PERCENT;
    if( GetProperty( rXPropSet, u"FillTransparence"_ustr ) )
    {
        sal_Int32 nTransparency = 0;
        mAny >>= nTransparency;
        // Calculate alpha value (see oox/source/drawingml/color.cxx : getTransparency())
        nAlpha = (MAX_PERCENT - ( PER_PERCENT * nTransparency ) );
    }

    // OOXML has no separate transparence gradient but uses transparency in the gradient stops.
    // So we merge transparency and color and use gradient fill in such case.
    basegfx::BGradient aTransparenceGradient;
    OUString sFillTransparenceGradientName;
    bool bNeedGradientFill(false);

    if (GetProperty(rXPropSet, u"FillTransparenceGradientName"_ustr)
        && (mAny >>= sFillTransparenceGradientName)
        && !sFillTransparenceGradientName.isEmpty()
        && GetProperty(rXPropSet, u"FillTransparenceGradient"_ustr))
    {
        aTransparenceGradient = model::gradient::getFromAny(mAny);
        basegfx::BColor aSingleColor;
        bNeedGradientFill = !aTransparenceGradient.GetColorStops().isSingleColor(aSingleColor);

        // we no longer need to 'guess' if FillTransparenceGradient is used by
        // comparing it's 1st color to COL_BLACK after having tested that the
        // FillTransparenceGradientName is set
        if (!bNeedGradientFill)
        {
            // Our alpha is a gray color value.
            const sal_uInt8 nRed(aSingleColor.getRed() * 255.0);

            // drawingML alpha is a percentage on a 0..100000 scale.
            nAlpha = (255 - nRed) * oox::drawingml::MAX_PERCENT / 255;
        }
    }

    // write XML
    if (bNeedGradientFill)
    {
        // no longer create copy/PseudoColorGradient, use new API of
        // WriteGradientFill to express fix fill color
        mpFS->startElementNS(XML_a, XML_gradFill, XML_rotWithShape, "0");
        WriteGradientFill(nullptr, nFillColor, &aTransparenceGradient);
        mpFS->endElementNS( XML_a, XML_gradFill );
    }
    else if ( nFillColor != nOriginalColor )
    {
        // the user has set a different color for the shape
        if (!WriteSchemeColor(u"FillComplexColor"_ustr, rXPropSet))
        {
            WriteSolidFill(::Color(ColorTransparency, nFillColor & 0xffffff), nAlpha);
        }
    }
    // tdf#91332 LO doesn't export the actual theme.xml in XLSX.
    else if ( !sColorFillScheme.isEmpty() && GetDocumentType() != DOCUMENT_XLSX )
    {
        // the shape had a scheme color and the user didn't change it
        WriteSolidFill( sColorFillScheme, aTransformations, nAlpha );
    }
    else
    {
        // The shape kept the color it was read with. That color may name a theme color, and
        // saying so keeps the shape following the theme.
        // tdf#124013
        if (!WriteSchemeColor(u"FillComplexColor"_ustr, rXPropSet))
            WriteSolidFill( ::Color(ColorTransparency, nFillColor & 0xffffff), nAlpha );
    }
}

namespace
{
/** Whether a link is drawn in the colour its run states rather than the colour of links.

    A reader draws every link in the colour the theme gives links, unless the link says to
    keep the colour of its text. A run that states a colour of its own is one that was
    coloured by hand, and it has to say so, or that colour is gone on the next reading. A run
    that states none is left as it is, so that a reader still draws it in the colour of links. */
bool linkKeepsTheColourOfItsText(const uno::Reference<beans::XPropertySet>& rRun)
{
    if (!rRun.is() || !rRun->getPropertySetInfo()->hasPropertyByName(u"CharComplexColor"_ustr))
        return false;

    uno::Reference<util::XComplexColor> xComplexColor;
    rRun->getPropertyValue(u"CharComplexColor"_ustr) >>= xComplexColor;
    if (!xComplexColor.is())
        return false;

    const model::ComplexColor aComplexColor = model::color::getFromXComplexColor(xComplexColor);
    if (!aComplexColor.isUsed())
        return false;

    const model::ThemeColorType eType = aComplexColor.getThemeColorType();
    return eType != model::ThemeColorType::Hyperlink
           && eType != model::ThemeColorType::FollowedHyperlink;
}

/** Writes the one extension that says a link keeps the colour of its text. */
void writeLinkColourExtension(const sax_fastparser::FSHelperPtr& pFS)
{
    pFS->startElementNS(XML_a, XML_extLst);
    pFS->startElementNS(XML_a, XML_ext, XML_uri, "{A12FA001-AC4F-418D-AE19-62706E023703}");
    pFS->singleElementNS(XML_ahyp, XML_hlinkClr, FSNS(XML_xmlns, XML_ahyp),
                         "http://schemas.microsoft.com/office/drawing/2018/hyperlinkcolor",
                         XML_val, "tx");
    pFS->endElementNS(XML_a, XML_ext);
    pFS->endElementNS(XML_a, XML_extLst);
}
}

bool DrawingML::WriteSchemeColor(OUString const& rPropertyName, const uno::Reference<beans::XPropertySet>& xPropertySet, bool bUseTextSchemeColors)
{
    if (!xPropertySet->getPropertySetInfo()->hasPropertyByName(rPropertyName))
        return false;

    uno::Reference<util::XComplexColor> xComplexColor;
    xPropertySet->getPropertyValue(rPropertyName) >>= xComplexColor;
    if (!xComplexColor.is())
        return false;

    auto aComplexColor = model::color::getFromXComplexColor(xComplexColor);
    if (aComplexColor.getThemeColorType() == model::ThemeColorType::Unknown)
        return false;

    auto nThemeColorIndex = sal_Int16(aComplexColor.getThemeColorType());
    OString aColorName;
    if (bUseTextSchemeColors)
        aColorName = g_aSchemeColorNamesText[nThemeColorIndex];
    else
        aColorName = g_aSchemeColorNames[nThemeColorIndex];

    mpFS->startElementNS(XML_a, XML_solidFill);
    mpFS->startElementNS(XML_a, XML_schemeClr, XML_val, aColorName);

    for (auto const& rTransform : aComplexColor.getTransformations())
    {
        sal_Int32 nElement = XML_none;
        // Most of them state an amount. The few that do not are written as the bare element.
        bool bStatesAnAmount = true;
        switch (rTransform.meType)
        {
            case model::TransformationType::Red: nElement = XML_red; break;
            case model::TransformationType::RedMod: nElement = XML_redMod; break;
            case model::TransformationType::RedOff: nElement = XML_redOff; break;
            case model::TransformationType::Green: nElement = XML_green; break;
            case model::TransformationType::GreenMod: nElement = XML_greenMod; break;
            case model::TransformationType::GreenOff: nElement = XML_greenOff; break;
            case model::TransformationType::Blue: nElement = XML_blue; break;
            case model::TransformationType::BlueMod: nElement = XML_blueMod; break;
            case model::TransformationType::BlueOff: nElement = XML_blueOff; break;
            case model::TransformationType::Hue: nElement = XML_hue; break;
            case model::TransformationType::HueMod: nElement = XML_hueMod; break;
            case model::TransformationType::HueOff: nElement = XML_hueOff; break;
            case model::TransformationType::Sat: nElement = XML_sat; break;
            case model::TransformationType::SatMod: nElement = XML_satMod; break;
            case model::TransformationType::SatOff: nElement = XML_satOff; break;
            case model::TransformationType::Lum: nElement = XML_lum; break;
            case model::TransformationType::LumMod: nElement = XML_lumMod; break;
            case model::TransformationType::LumOff: nElement = XML_lumOff; break;
            case model::TransformationType::Shade: nElement = XML_shade; break;
            case model::TransformationType::Tint: nElement = XML_tint; break;
            case model::TransformationType::Gamma:
                nElement = XML_gamma;
                bStatesAnAmount = false;
                break;
            case model::TransformationType::InvGamma:
                nElement = XML_invGamma;
                bStatesAnAmount = false;
                break;
            case model::TransformationType::Gray:
                nElement = XML_gray;
                bStatesAnAmount = false;
                break;
            case model::TransformationType::Comp:
                nElement = XML_comp;
                bStatesAnAmount = false;
                break;
            case model::TransformationType::Inv:
                nElement = XML_inv;
                bStatesAnAmount = false;
                break;
            // How far a colour is seen through is written below, from the property that
            // holds it, so it is not written here as well.
            case model::TransformationType::Alpha:
            case model::TransformationType::AlphaMod:
            case model::TransformationType::AlphaOff:
            case model::TransformationType::Undefined:
                break;
        }

        if (nElement == XML_none)
            continue;

        if (bStatesAnAmount)
            mpFS->singleElementNS(XML_a, nElement, XML_val, OString::number(rTransform.mnValue * 10));
        else
            mpFS->singleElementNS(XML_a, nElement);
    }
    // Alpha is actually not contained in maTransformations although possible (as of Mar 2023).
    sal_Int16 nAPITransparency(0);
    if ((rPropertyName == u"FillComplexColor" && GetProperty(xPropertySet, u"FillTransparence"_ustr))
        || (rPropertyName == u"LineComplexColor" && GetProperty(xPropertySet, u"LineTransparence"_ustr))
        || (rPropertyName == u"CharComplexColor" && GetProperty(xPropertySet, u"CharTransparence"_ustr)))
    {
        mAny >>= nAPITransparency;
    }
    if (nAPITransparency != 0)
        mpFS->singleElementNS(XML_a, XML_alpha, XML_val,
                              OString::number(MAX_PERCENT - (PER_PERCENT * nAPITransparency)));

    mpFS->endElementNS(XML_a, XML_schemeClr);
    mpFS->endElementNS(XML_a, XML_solidFill);

    return true;
}

void DrawingML::WriteGradientStop(double fOffset, const basegfx::BColor& rColor, const basegfx::BColor& rAlpha)
{
    mpFS->startElementNS(XML_a, XML_gs, XML_pos, OString::number(basegfx::fround64(fOffset * 100000)));
    WriteColor(
        ::Color(rColor),
        basegfx::fround((1.0 - rAlpha.luminance()) * oox::drawingml::MAX_PERCENT));
    mpFS->endElementNS( XML_a, XML_gs );
}

::Color DrawingML::ColorWithIntensity( sal_uInt32 nColor, sal_uInt32 nIntensity )
{
    return ::Color(ColorTransparency, ( ( ( nColor & 0xff ) * nIntensity ) / 100 )
        | ( ( ( ( ( nColor & 0xff00 ) >> 8 ) * nIntensity ) / 100 ) << 8 )
        | ( ( ( ( ( nColor & 0xff0000 ) >> 8 ) * nIntensity ) / 100 ) << 8 ));
}

void DrawingML::WriteGradientFill( const Reference< XPropertySet >& rXPropSet )
{
    if (!GetProperty(rXPropSet, u"FillGradient"_ustr))
        return;

    // use BGradient constructor directly, it will take care of Gradient/Gradient2
    basegfx::BGradient aGradient = model::gradient::getFromAny(mAny);

    // get InteropGrabBag and search the relevant attributes
    basegfx::BGradient aOriginalGradient;
    Sequence< PropertyValue > aGradientStops;
    if ( GetProperty( rXPropSet, u"InteropGrabBag"_ustr ) )
    {
        Sequence< PropertyValue > aGrabBag;
        mAny >>= aGrabBag;
        for (const auto& rProp : aGrabBag)
            if( rProp.Name == "GradFillDefinition" )
                rProp.Value >>= aGradientStops;
            else if( rProp.Name == "OriginalGradFill" )
                aOriginalGradient = model::gradient::getFromAny(rProp.Value);
    }

    // check if an ooxml gradient had been imported and if the user has modified it
    // Gradient grab-bag depends on theme grab-bag, which is implemented
    // only for DOCX.
    if (aOriginalGradient == aGradient && GetDocumentType() == DOCUMENT_DOCX)
    {
        // If we have no gradient stops that means original gradient were defined by a theme.
        if( aGradientStops.hasElements() )
        {
            mpFS->startElementNS(XML_a, XML_gradFill, XML_rotWithShape, "0");
            WriteGrabBagGradientFill(aGradientStops, aGradient);
            mpFS->endElementNS( XML_a, XML_gradFill );
        }
    }
    else
    {
        mpFS->startElementNS(XML_a, XML_gradFill, XML_rotWithShape, "0");

        basegfx::BGradient aTransparenceGradient;
        basegfx::BGradient* pTransparenceGradient(nullptr);
        double fTransparency(0.0);
        OUString sFillTransparenceGradientName;

        if (GetProperty(rXPropSet, u"FillTransparenceGradientName"_ustr)
            && (mAny >>= sFillTransparenceGradientName)
            && !sFillTransparenceGradientName.isEmpty()
            && GetProperty(rXPropSet, u"FillTransparenceGradient"_ustr))
        {
            // TransparenceGradient is only used when name is not empty
            aTransparenceGradient = model::gradient::getFromAny(mAny);
            pTransparenceGradient = &aTransparenceGradient;
        }
        else if (GetProperty(rXPropSet, u"FillTransparence"_ustr))
        {
            // no longer create PseudoTransparencyGradient, use new API of
            // WriteGradientFill to express fix transparency
            sal_Int32 nTransparency(0);
            mAny >>= nTransparency;
            // nTransparency is [0..100]%
            fTransparency = nTransparency * 0.01;
        }

        // tdf#155852 The gradient might wrongly have StepCount==0, as the draw:gradient-step-count
        // attribute in ODF does not belong to the gradient definition but is an attribute in
        // the graphic style of the shape.
        if (GetProperty(rXPropSet, u"FillGradientStepCount"_ustr))
        {
            sal_Int16 nStepCount = 0;
            mAny >>= nStepCount;
            aGradient.SetSteps(nStepCount);
        }

        WriteGradientFill(&aGradient, 0, pTransparenceGradient, fTransparency);

        mpFS->endElementNS(XML_a, XML_gradFill);
    }
}

void DrawingML::WriteGrabBagGradientFill( const Sequence< PropertyValue >& aGradientStops, const basegfx::BGradient& rBGradient )
{
    // write back the original gradient
    mpFS->startElementNS(XML_a, XML_gsLst);

    // get original stops and write them
    for( const auto& rGradientStop : aGradientStops )
    {
        Sequence< PropertyValue > aGradientStop;
        rGradientStop.Value >>= aGradientStop;

        // get values
        OUString sSchemeClr;
        double nPos = 0;
        sal_Int16 nTransparency = 0;
        ::Color nRgbClr;
        Sequence< PropertyValue > aTransformations;
        for (const auto& rProp : aGradientStop)
        {
            if( rProp.Name == "SchemeClr" )
                rProp.Value >>= sSchemeClr;
            else if( rProp.Name == "RgbClr" )
                rProp.Value >>= nRgbClr;
            else if( rProp.Name == "Pos" )
                rProp.Value >>= nPos;
            else if( rProp.Name == "Transparency" )
                rProp.Value >>= nTransparency;
            else if( rProp.Name == "Transformations" )
                rProp.Value >>= aTransformations;
        }
        // write stop
        mpFS->startElementNS(XML_a, XML_gs, XML_pos, OString::number(nPos * 100000.0));
        if( sSchemeClr.isEmpty() )
        {
            // Calculate alpha value (see oox/source/drawingml/color.cxx : getTransparency())
            sal_Int32 nAlpha = MAX_PERCENT - ( PER_PERCENT * nTransparency );
            WriteColor( nRgbClr, nAlpha );
        }
        else
        {
            WriteColor( sSchemeClr, aTransformations );
        }
        mpFS->endElementNS( XML_a, XML_gs );
    }
    mpFS->endElementNS( XML_a, XML_gsLst );

    switch (rBGradient.GetGradientStyle())
    {
        default:
        {
            const sal_Int16 nAngle(rBGradient.GetAngle());
            mpFS->singleElementNS(
                XML_a, XML_lin, XML_ang,
                OString::number(((3600 - static_cast<sal_Int32>(nAngle) + 900) * 6000) % 21600000));
            break;
        }
        case awt::GradientStyle_RADIAL:
        {
            WriteGradientPath(rBGradient, mpFS, true);
            break;
        }
    }
}

void DrawingML::WriteGradientFill(
    const basegfx::BGradient* pColorGradient, sal_Int32 nFixColor,
    const basegfx::BGradient* pTransparenceGradient, double fFixTransparence)
{
    basegfx::BColorStops aColorStops;
    basegfx::BColorStops aAlphaStops;
    basegfx::BColor aSingleColor(::Color(ColorTransparency, nFixColor).getBColor());
    basegfx::BColor aSingleAlpha(fFixTransparence);
    const basegfx::BGradient* pGradient(pColorGradient);

    if (nullptr != pColorGradient)
    {
        // extract and correct/process ColorStops
        basegfx::utils::prepareColorStops(*pColorGradient, aColorStops, aSingleColor);

        // tdf#155827 Convert 'axial' to 'linear' before synchronize and for each gradient separate.
        if (aColorStops.size() > 0 && awt::GradientStyle_AXIAL == pColorGradient->GetGradientStyle())
            aColorStops.doApplyAxial();
    }
    if (nullptr != pTransparenceGradient)
    {
        // remember basic Gradient definition to use
        // So we can get the gradient geometry in any case from pGradient.
        if (nullptr == pGradient)
        {
            pGradient = pTransparenceGradient;
        }

        // extract and correct/process AlphaStops
        basegfx::utils::prepareColorStops(*pTransparenceGradient, aAlphaStops, aSingleAlpha);
        if (aAlphaStops.size() > 0
            && awt::GradientStyle_AXIAL == pTransparenceGradient->GetGradientStyle())
        {
            aAlphaStops.doApplyAxial();
        }
    }

    if (nullptr == pGradient)
    {
        // an error - see comment in header - is to give neither pColorGradient
        // nor pTransparenceGradient
        assert(false && "pColorGradient or pTransparenceGradient should be set");
        return;
    }

    // Apply steps if used. That increases the number of stops and thus needs to be done before
    // synchronize.
    if (pGradient->GetSteps())
    {
        aColorStops.doApplySteps(pGradient->GetSteps());
        // transparency gradients are always automatic, so do not have steps.
    }

    // synchronize ColorStops and AlphaStops as preparation to export
    // so also gradients 'coupled' indirectly using the 'FillTransparenceGradient'
    // method (at import time) will be exported again.
    basegfx::utils::synchronizeColorStops(aColorStops, aAlphaStops, aSingleColor, aSingleAlpha);

    if (aColorStops.size() != aAlphaStops.size())
    {
        // this is an error - synchronizeColorStops above *has* to create that
        // state, see description there (!)
        assert(false && "oox::WriteGradientFill: non-synchronized gradients (!)");
        return;
    }

    bool bLinearOrAxial(awt::GradientStyle_LINEAR == pGradient->GetGradientStyle()
                        || awt::GradientStyle_AXIAL == pGradient->GetGradientStyle());
    if (!bLinearOrAxial)
    {
        // case awt::GradientStyle_RADIAL:
        // case awt::GradientStyle_ELLIPTICAL:
        // case awt::GradientStyle_RECT:
        // case awt::GradientStyle_SQUARE:
        // all these types need the gradients to be mirrored
        aColorStops.reverseColorStops();
        aAlphaStops.reverseColorStops();
    }

    // If there were one stop, prepareColorStops() method would have cleared aColorStops, same for
    // aAlphaStops. In case of empty stops vectors synchronizeColorStops() method creates two stops
    // for each. So at this point we have at least two stops and can fulfill the requirement of
    // <gsLst> element to have at least two child elements.

    // export GradientStops (with alpha)
    mpFS->startElementNS(XML_a, XML_gsLst);

    basegfx::BColorStops::const_iterator aCurrColor(aColorStops.begin());
    basegfx::BColorStops::const_iterator aCurrAlpha(aAlphaStops.begin());

    while (aCurrColor != aColorStops.end() && aCurrAlpha != aAlphaStops.end())
    {
        WriteGradientStop(
            aCurrColor->getStopOffset(),
            aCurrColor->getStopColor(),
            aCurrAlpha->getStopColor());
        aCurrColor++;
        aCurrAlpha++;
    }

    mpFS->endElementNS( XML_a, XML_gsLst );

    if (bLinearOrAxial)
    {
        // CT_LinearShadeProperties, cases where gradient rotation has to be exported
        // 'scaled' does not exist in LO, so only 'ang'.
        const sal_Int16 nAngle(pGradient->GetAngle());
        mpFS->singleElementNS(
            XML_a, XML_lin, XML_ang,
            OString::number(((3600 - static_cast<sal_Int32>(nAngle) + 900) * 6000) % 21600000));
    }
    else
    {
        // CT_PathShadeProperties, cases where gradient path has to be exported
        // Concentric fill is not yet implemented, therefore no type 'shape', only 'circle' or 'rect'
        const bool bCircle(pGradient->GetGradientStyle() == awt::GradientStyle_RADIAL ||
            pGradient->GetGradientStyle() == awt::GradientStyle_ELLIPTICAL);
        WriteGradientPath(*pGradient, mpFS, bCircle);
    }
}

void DrawingML::WriteLineArrow( const Reference< XPropertySet >& rXPropSet, bool bLineStart )
{
    ESCHER_LineEnd eLineEnd;
    sal_Int32 nArrowLength;
    sal_Int32 nArrowWidth;

    if ( !EscherPropertyContainer::GetLineArrow( bLineStart, rXPropSet, eLineEnd, nArrowLength, nArrowWidth ) )
        return;

    const char* len;
    const char* type;
    const char* width;

    switch( nArrowLength )
    {
        case ESCHER_LineShortArrow:
            len = "sm";
            break;
        default:
        case ESCHER_LineMediumLenArrow:
            len = "med";
            break;
        case ESCHER_LineLongArrow:
            len = "lg";
            break;
    }

    switch( eLineEnd )
    {
        default:
        case ESCHER_LineNoEnd:
            type = "none";
            break;
        case ESCHER_LineArrowEnd:
            type = "triangle";
            break;
        case ESCHER_LineArrowStealthEnd:
            type = "stealth";
            break;
        case ESCHER_LineArrowDiamondEnd:
            type = "diamond";
            break;
        case ESCHER_LineArrowOvalEnd:
            type = "oval";
            break;
        case ESCHER_LineArrowOpenEnd:
            type = "arrow";
            break;
    }

    switch( nArrowWidth )
    {
        case ESCHER_LineNarrowArrow:
            width = "sm";
            break;
        default:
        case ESCHER_LineMediumWidthArrow:
            width = "med";
            break;
        case ESCHER_LineWideArrow:
            width = "lg";
            break;
    }

    mpFS->singleElementNS( XML_a, bLineStart ? XML_headEnd : XML_tailEnd,
                           XML_type, type,
                           XML_w, width,
                           XML_len, len );
}

void DrawingML::WriteOutline( const Reference<XPropertySet>& rXPropSet, Reference< frame::XModel > const & xModel )
{
    drawing::LineStyle aLineStyle( drawing::LineStyle_NONE );
    if (GetProperty(rXPropSet, u"LineStyle"_ustr))
        mAny >>= aLineStyle;

    const LineCap aLineCap = GetProperty(rXPropSet, u"LineCap"_ustr) ? mAny.get<drawing::LineCap>() : LineCap_BUTT;

    sal_uInt32 nLineWidth = 0;
    sal_uInt32 nEmuLineWidth = 0;
    ::Color nColor;
    sal_Int32 nColorAlpha = MAX_PERCENT;
    bool bColorSet = false;
    const char* cap = nullptr;
    drawing::LineDash aLineDash;
    bool bDashSet = false;
    bool bNoFill = false;


    // get InteropGrabBag and search the relevant attributes
    OUString sColorFillScheme;

    ::Color nOriginalColor;
    ::Color nStyleColor;
    sal_uInt32 nStyleLineWidth = 0;

    Sequence<PropertyValue> aStyleProperties;
    Sequence<PropertyValue> aTransformations;

    drawing::LineStyle aStyleLineStyle(drawing::LineStyle_NONE);
    drawing::LineJoint aStyleLineJoint(drawing::LineJoint_NONE);

    if (GetProperty(rXPropSet, u"InteropGrabBag"_ustr))
    {
        Sequence<PropertyValue> aGrabBag;
        mAny >>= aGrabBag;

        for (const auto& rProp : aGrabBag)
        {
            if( rProp.Name == "SpPrLnSolidFillSchemeClr" )
                rProp.Value >>= sColorFillScheme;
            else if( rProp.Name == "OriginalLnSolidFillClr" )
                rProp.Value >>= nOriginalColor;
            else if( rProp.Name == "StyleLnRef" )
                rProp.Value >>= aStyleProperties;
            else if( rProp.Name == "SpPrLnSolidFillSchemeClrTransformations" )
                rProp.Value >>= aTransformations;
            else if( rProp.Name == "EmuLineWidth" )
                rProp.Value >>= nEmuLineWidth;
        }
        for (const auto& rStyleProp : aStyleProperties)
        {
            if( rStyleProp.Name == "Color" )
                rStyleProp.Value >>= nStyleColor;
            else if( rStyleProp.Name == "LineStyle" )
                rStyleProp.Value >>= aStyleLineStyle;
            else if( rStyleProp.Name == "LineJoint" )
                rStyleProp.Value >>= aStyleLineJoint;
            else if( rStyleProp.Name == "LineWidth" )
                rStyleProp.Value >>= nStyleLineWidth;
        }
    }

    if (GetProperty(rXPropSet, u"LineWidth"_ustr))
        mAny >>= nLineWidth;

    switch (aLineStyle)
    {
        case drawing::LineStyle_NONE:
            bNoFill = true;
            break;
        case drawing::LineStyle_DASH:
            if (GetProperty(rXPropSet, u"LineDash"_ustr))
            {
                aLineDash = mAny.get<drawing::LineDash>();
                //this query is good for shapes, but in the case of charts it returns 0 values
                if (aLineDash.Dots == 0 && aLineDash.DotLen == 0 && aLineDash.Dashes == 0 && aLineDash.DashLen == 0 && aLineDash.Distance == 0) {
                    OUString aLineDashName;
                    if (GetProperty(rXPropSet, u"LineDashName"_ustr))
                        mAny >>= aLineDashName;
                    if (!aLineDashName.isEmpty() && xModel) {
                        cpo::uno::Any aAny = getLineDash(xModel, aLineDashName);
                        aAny >>= aLineDash;
                    }
                }
            }
            else
            {
                //export the linestyle of chart wall (plot area) and chart page
                OUString aLineDashName;
                if (GetProperty(rXPropSet, u"LineDashName"_ustr))
                    mAny >>= aLineDashName;
                if (!aLineDashName.isEmpty() && xModel) {
                    cpo::uno::Any aAny = getLineDash(xModel, aLineDashName);
                    aAny >>= aLineDash;
                }
            }
            bDashSet = true;
            if (aLineDash.Style == DashStyle_ROUND || aLineDash.Style == DashStyle_ROUNDRELATIVE)
            {
                cap = "rnd";
            }

            SAL_INFO("oox.shape", "dash dots: " << aLineDash.Dots << " dashes: " << aLineDash.Dashes
                    << " dotlen: " << aLineDash.DotLen << " dashlen: " << aLineDash.DashLen << " distance: " <<  aLineDash.Distance);

            [[fallthrough]];
        case drawing::LineStyle_SOLID:
        default:
            if (GetProperty(rXPropSet, u"LineColor"_ustr))
            {
                nColor = ::Color(ColorTransparency, mAny.get<sal_uInt32>() & 0xffffff);
                bColorSet = true;
            }
            if (GetProperty(rXPropSet, u"LineTransparence"_ustr))
            {
                nColorAlpha = MAX_PERCENT - (mAny.get<sal_Int16>() * PER_PERCENT);
            }
            if (aLineCap == LineCap_ROUND)
                cap = "rnd";
            else if (aLineCap == LineCap_SQUARE)
                 cap = "sq";
            break;
    }

    // if the line-width was not modified after importing then the original EMU value will be exported to avoid unexpected conversion (rounding) error
    if (nEmuLineWidth == 0 || static_cast<sal_uInt32>(oox::drawingml::convertEmuToHmm(nEmuLineWidth)) != nLineWidth)
        nEmuLineWidth = oox::drawingml::convertHmmToEmu(nLineWidth);
    mpFS->startElementNS( XML_a, XML_ln,
                          XML_w, sax_fastparser::UseIf(OString::number(nEmuLineWidth),
                              nLineWidth == 0 || GetDocumentType() == DOCUMENT_XLSX    // tdf#119565 LO doesn't export the actual theme.xml in XLSX.
                                  || (nLineWidth > 1 && nStyleLineWidth != nLineWidth)),
                          XML_cap, cap);

    if( bColorSet )
    {
        if( nColor != nOriginalColor )
        {
            // the user has set a different color for the line
            if (!WriteSchemeColor(u"LineComplexColor"_ustr, rXPropSet))
                WriteSolidFill(nColor, nColorAlpha);
        }
        else if( !sColorFillScheme.isEmpty() )
        {
            // The line had a theme color and the user didn't change it, so name the theme
            // color again. Writing the color it resolves to would keep the line the shade it
            // is now but cut it off from the theme, so a later theme change would miss it.
            WriteSolidFill( sColorFillScheme, aTransformations, nColorAlpha );
        }
        else
        {
            // The line kept the color it was read with, which may name a theme color.
            if (!WriteSchemeColor(u"LineComplexColor"_ustr, rXPropSet))
                WriteSolidFill( nColor, nColorAlpha );
        }
    }

    if( bDashSet && aStyleLineStyle != drawing::LineStyle_DASH )
    {
        // Try to detect if it might come from ms preset line style import.
        // MS Office styles are always relative, both binary and OOXML.
        // "dot" is always the first dash and "dash" the second one. All OOXML presets linestyles
        // start with the longer one. Definitions are in OOXML part 1, 20.1.10.49
        // The tests are strict, for to not catch styles from standard.sod (as of Aug 2019).
        bool bIsConverted = false;

        bool bIsRelative(aLineDash.Style == DashStyle_RECTRELATIVE || aLineDash.Style == DashStyle_ROUNDRELATIVE);
        if ( bIsRelative && aLineDash.Dots == 1)
        {   // The length were tweaked on import in case of prstDash. Revert it here.
            sal_uInt32 nDotLen = aLineDash.DotLen;
            sal_uInt32 nDashLen = aLineDash.DashLen;
            sal_uInt32 nDistance = aLineDash.Distance;
            if (aLineCap != LineCap_BUTT && nDistance >= 99)
            {
                nDistance -= 99;
                nDotLen += 99;
                if (nDashLen > 0)
                    nDashLen += 99;
            }
            // LO uses length 0 for 100%, if the attribute is missing in ODF.
            // Other applications might write 100%. Make is unique for the conditions.
            if (nDotLen == 0)
                nDotLen = 100;
            if (nDashLen == 0 && aLineDash.Dashes > 0)
                nDashLen = 100;
            bIsConverted = true;
            if (nDotLen == 100 && aLineDash.Dashes == 0 && nDashLen == 0 && nDistance == 300)
            {
                mpFS->singleElementNS(XML_a, XML_prstDash, XML_val, "dot");
            }
            else if (nDotLen == 400 && aLineDash.Dashes == 0 && nDashLen == 0 && nDistance == 300)
            {
                mpFS->singleElementNS(XML_a, XML_prstDash, XML_val, "dash");
            }
            else if (nDotLen == 400 && aLineDash.Dashes == 1 && nDashLen == 100 && nDistance == 300)
            {
                mpFS->singleElementNS(XML_a, XML_prstDash, XML_val, "dashDot");
            }
            else if (nDotLen == 800 && aLineDash.Dashes == 0 && nDashLen == 0 && nDistance == 300)
            {
                mpFS->singleElementNS(XML_a, XML_prstDash, XML_val, "lgDash");
            }
            else if (nDotLen == 800 && aLineDash.Dashes == 1 && nDashLen == 100 && nDistance == 300)
            {
                mpFS->singleElementNS(XML_a, XML_prstDash, XML_val, "lgDashDot");
            }
            else if (nDotLen == 800 && aLineDash.Dashes == 2 && nDashLen == 100 && nDistance == 300)
            {
                mpFS->singleElementNS(XML_a, XML_prstDash, XML_val, "lgDashDotDot");
            }
            else if (nDotLen == 100 && aLineDash.Dashes == 0 && nDashLen == 0 && nDistance == 100)
            {
                mpFS->singleElementNS(XML_a, XML_prstDash, XML_val, "sysDot");
            }
            else if (nDotLen == 300 && aLineDash.Dashes == 0 && nDashLen == 0 && nDistance == 100)
            {
                mpFS->singleElementNS(XML_a, XML_prstDash, XML_val, "sysDash");
            }
            else if (nDotLen == 300 && aLineDash.Dashes == 1 && nDashLen == 100 && nDistance == 100)
            {
                mpFS->singleElementNS(XML_a, XML_prstDash, XML_val, "sysDashDot");
            }
            else if (nDotLen == 300 && aLineDash.Dashes == 2 && nDashLen == 100 && nDistance == 100)
            {
                mpFS->singleElementNS(XML_a, XML_prstDash, XML_val, "sysDashDotDot");
            }
            else
                bIsConverted = false;
        }
        // Do not map our own line styles to OOXML prstDash values, because custDash gives better results.
        if (!bIsConverted)
        {
            mpFS->startElementNS(XML_a, XML_custDash);
            // In case of hairline we would need the current pixel size. Instead use a reasonable
            // ersatz for it. The value is the same as SMALLEST_DASH_WIDTH in xattr.cxx.
            // (And it makes sure fLineWidth is not zero in below division.)
            double fLineWidth = nLineWidth > 0 ? nLineWidth : 26.95;
            int i;
            double fSp = bIsRelative ? aLineDash.Distance : aLineDash.Distance * 100.0 / fLineWidth;
            // LO uses line width, in case Distance is zero. MS Office would use a space of zero length.
            // So set 100% explicitly.
            if (aLineDash.Distance <= 0)
                    fSp = 100.0;
            // In case of custDash, round caps are included in dash length in MS Office. Square caps are added
            // to dash length, same as in ODF. Change the length values accordingly.
            if (aLineCap == LineCap_ROUND && fSp > 99.0)
                fSp -= 99.0;

            if (aLineDash.Dots > 0)
            {
                double fD = bIsRelative ? aLineDash.DotLen : aLineDash.DotLen * 100.0 / fLineWidth;
                // LO sets length to 0, if attribute is missing in ODF. Then a relative length of 100% is intended.
                if (aLineDash.DotLen == 0)
                    fD = 100.0;
                // Tweak dash length, see above.
                if (aLineCap == LineCap_ROUND && fSp > 99.0)
                    fD += 99.0;

                for( i = 0; i < aLineDash.Dots; i ++ )
                {
                    mpFS->singleElementNS( XML_a, XML_ds,
                                           XML_d , write1000thOfAPercent(fD),
                                           XML_sp, write1000thOfAPercent(fSp) );
                }
            }
            if ( aLineDash.Dashes > 0 )
            {
                double fD = bIsRelative ? aLineDash.DashLen : aLineDash.DashLen * 100.0 / fLineWidth;
                // LO sets length to 0, if attribute is missing in ODF. Then a relative length of 100% is intended.
                if (aLineDash.DashLen == 0)
                    fD = 100.0;
                // Tweak dash length, see above.
                if (aLineCap == LineCap_ROUND && fSp > 99.0)
                    fD += 99.0;

                for( i = 0; i < aLineDash.Dashes; i ++ )
                {
                    mpFS->singleElementNS( XML_a , XML_ds,
                                           XML_d , write1000thOfAPercent(fD),
                                           XML_sp, write1000thOfAPercent(fSp) );
                }
            }

            SAL_WARN_IF(aLineDash.Dashes < 0,
                        "oox.shape", "while writing outline - custom dash - number of dashes was < 0  : " << aLineDash.Dashes);
            SAL_WARN_IF(aLineDash.Dashes > 0 && aLineDash.DashLen < 0,
                        "oox.shape", "while writing outline - custom dash - dash length was < 0  : " << aLineDash.DashLen);
            SAL_WARN_IF(aLineDash.Dots < 0,
                        "oox.shape", "while writing outline - custom dash - number of dots was < 0  : " << aLineDash.Dots);
            SAL_WARN_IF(aLineDash.Dots > 0 && aLineDash.DotLen < 0,
                        "oox.shape", "while writing outline - custom dash - dot length was < 0  : " << aLineDash.DotLen);
            SAL_WARN_IF(aLineDash.Distance < 0,
                        "oox.shape", "while writing outline - custom dash - distance was < 0  : " << aLineDash.Distance);

            mpFS->endElementNS( XML_a, XML_custDash );
        }
    }

    if (!bNoFill && GetProperty(rXPropSet, u"LineJoint"_ustr))
    {
        LineJoint eLineJoint = mAny.get<LineJoint>();

        // tdf#119565 LO doesn't export the actual theme.xml in XLSX.
        if (aStyleLineJoint == LineJoint_NONE || GetDocumentType() == DOCUMENT_XLSX
            || aStyleLineJoint != eLineJoint)
        {
            // style-defined line joint does not exist, or is different from the shape's joint
            switch( eLineJoint )
            {
                case LineJoint_NONE:
                case LineJoint_BEVEL:
                    mpFS->singleElementNS(XML_a, XML_bevel);
                    break;
                default:
                case LineJoint_MIDDLE:
                case LineJoint_MITER:
                    mpFS->singleElementNS(XML_a, XML_miter);
                    break;
                case LineJoint_ROUND:
                    mpFS->singleElementNS(XML_a, XML_round);
                    break;
            }
        }
    }

    if( !bNoFill )
    {
        WriteLineArrow( rXPropSet, true );
        WriteLineArrow( rXPropSet, false );
    }
    else
    {
        mpFS->singleElementNS(XML_a, XML_noFill);
    }

    mpFS->endElementNS( XML_a, XML_ln );
}

OUString DrawingML::GetComponentDir() const
{
    return OUString(getComponentDir(meDocumentType));
}

OUString DrawingML::GetRelationCompPrefix() const
{
    return OUString(getRelationCompPrefix(meDocumentType));
}

void GraphicExport::writeSvgExtension(OUString const& rSvgRelId)
{
    if (rSvgRelId.isEmpty())
        return;

    mpFS->startElementNS(XML_a, XML_extLst);
    mpFS->startElementNS(XML_a, XML_ext, XML_uri, "{96DAC541-7B7A-43D3-8B79-37D633B846F1}");
    mpFS->singleElementNS(XML_asvg, XML_svgBlip,
            FSNS(XML_xmlns, XML_asvg), mpFilterBase->getNamespaceURL(OOX_NS(asvg)),
            FSNS(XML_r, XML_embed), rSvgRelId);
    mpFS->endElementNS(XML_a, XML_ext);
    mpFS->endElementNS( XML_a, XML_extLst);
}

void GraphicExport::writeBlip(Graphic const& rGraphic, std::vector<model::BlipEffect> const& rEffects)
{
    OUString sRelId = writeToStorage(rGraphic, /*bRelPathToMedia*/false);

    mpFS->startElementNS(XML_a, XML_blip, FSNS(XML_r, XML_embed), sRelId);

    auto const& rVectorGraphicDataPtr = rGraphic.getVectorGraphicData();

    if (rVectorGraphicDataPtr && rVectorGraphicDataPtr->getType() == VectorGraphicDataType::Svg)
    {
        OUString sSvgRelId = writeToStorage(rGraphic, /*bRelPathToMedia*/false, TypeHint::SVG);
        writeSvgExtension(sSvgRelId);
    }

    for (auto const& rEffect : rEffects)
    {
        switch (rEffect.meType)
        {
            case model::BlipEffectType::AlphaBiLevel:
            {
                mpFS->singleElementNS(XML_a, XML_alphaBiLevel, XML_thresh, OString::number(rEffect.mnThreshold));
            }
            break;
            case model::BlipEffectType::AlphaCeiling:
            {
                mpFS->singleElementNS(XML_a, XML_alphaCeiling);
            }
            break;
            case model::BlipEffectType::AlphaFloor:
            {
                mpFS->singleElementNS(XML_a, XML_alphaFloor);
            }
            break;
            case model::BlipEffectType::AlphaInverse:
            {
                mpFS->singleElementNS(XML_a, XML_alphaInv);
                // TODO: export rEffect.maColor1
            }
            break;
            case model::BlipEffectType::AlphaModulate:
            {
                mpFS->singleElementNS(XML_a, XML_alphaMod);
                // TODO
            }
            break;
            case model::BlipEffectType::AlphaModulateFixed:
            {
                mpFS->singleElementNS(XML_a, XML_alphaModFix, XML_amt, OString::number(rEffect.mnAmount));
            }
            break;
            case model::BlipEffectType::AlphaReplace:
            {
                mpFS->singleElementNS(XML_a, XML_alphaRepl, XML_a, OString::number(rEffect.mnAlpha));
            }
            break;
            case model::BlipEffectType::BiLevel:
            {
                mpFS->singleElementNS(XML_a, XML_biLevel, XML_thresh, OString::number(rEffect.mnThreshold));
            }
            break;
            case model::BlipEffectType::Blur:
            {
                mpFS->singleElementNS(XML_a, XML_blur,
                    XML_rad, OString::number(rEffect.mnRadius),
                    XML_grow, rEffect.mbGrow ? "1" : "0");
            }
            break;
            case model::BlipEffectType::ColorChange:
            {
                mpFS->startElementNS(XML_a, XML_clrChange, XML_useA, rEffect.mbUseAlpha ? "1" : "0");
                mpFS->endElementNS(XML_a, XML_clrChange);
            }
            break;
            case model::BlipEffectType::ColorReplace:
            {
                mpFS->startElementNS(XML_a, XML_clrRepl);
                mpFS->endElementNS(XML_a, XML_clrRepl);
            }
            break;
            case model::BlipEffectType::DuoTone:
            {
                mpFS->startElementNS(XML_a, XML_duotone);
                mpFS->endElementNS(XML_a, XML_duotone);
            }
            break;
            case model::BlipEffectType::FillOverlay:
            {
                mpFS->singleElementNS(XML_a, XML_fillOverlay);
            }
            break;
            case model::BlipEffectType::Grayscale:
            {
                mpFS->singleElementNS(XML_a, XML_grayscl);
            }
            break;
            case model::BlipEffectType::HSL:
            {
                mpFS->singleElementNS(XML_a, XML_hsl,
                    XML_hue, OString::number(rEffect.mnHue),
                    XML_sat, OString::number(rEffect.mnSaturation),
                    XML_lum, OString::number(rEffect.mnLuminance));
            }
            break;
            case model::BlipEffectType::Luminance:
            {
                mpFS->singleElementNS(XML_a, XML_lum,
                    XML_bright, OString::number(rEffect.mnBrightness),
                    XML_contrast, OString::number(rEffect.mnContrast));
            }
            break;
            case model::BlipEffectType::Tint:
            {
                mpFS->singleElementNS(XML_a, XML_tint,
                    XML_hue, OString::number(rEffect.mnHue),
                    XML_amt, OString::number(rEffect.mnAmount));
            }
            break;

            default:
                break;
        }
    }

    mpFS->endElementNS(XML_a, XML_blip);
}

OUString GraphicExport::writeNewEntryToStorage(const Graphic& rGraphic, bool bRelPathToMedia)
{
    GfxLink const aLink = rGraphic.GetGfxLink();

    OUString sMediaType;
    OUString aExtension;

    SvMemoryStream aStream;
    const void* aData = aLink.GetData();
    std::size_t nDataSize = aLink.GetDataSize();

    switch (aLink.GetType())
    {
        case GfxLinkType::NativeGif:
            sMediaType = u"image/gif"_ustr;
            aExtension = u"gif"_ustr;
            break;

        // #i15508# added BMP type for better exports
        // export not yet active, so adding for reference (not checked)
        case GfxLinkType::NativeBmp:
            sMediaType = u"image/bmp"_ustr;
            aExtension = u"bmp"_ustr;
            break;

        case GfxLinkType::NativeJpg:
            sMediaType = u"image/jpeg"_ustr;
            aExtension = u"jpeg"_ustr;
            break;
        case GfxLinkType::NativePng:
            sMediaType = u"image/png"_ustr;
            aExtension = u"png"_ustr;
            break;
        case GfxLinkType::NativeTif:
            sMediaType = u"image/tiff"_ustr;
            aExtension = u"tif"_ustr;
            break;
        case GfxLinkType::NativeWmf:
            if (aLink.IsEMF())
            {
                sMediaType = u"image/x-emf"_ustr;
                aExtension = u"emf"_ustr;
            }
            else
            {
                sMediaType = u"image/x-wmf"_ustr;
                aExtension = u"wmf"_ustr;
            }
            break;
        case GfxLinkType::NativeMet:
            sMediaType = u"image/x-met"_ustr;
            aExtension = u"met"_ustr;
            break;
        case GfxLinkType::NativePct:
            sMediaType = u"image/x-pict"_ustr;
            aExtension = u"pct"_ustr;
            break;
        case GfxLinkType::NativeMov:
            sMediaType = u"application/movie"_ustr;
            aExtension = u"MOV"_ustr;
            break;
        default:
        {
            GraphicType aType = rGraphic.GetType();
            if (aType == GraphicType::Bitmap || aType == GraphicType::GdiMetafile)
            {
                if (aType == GraphicType::Bitmap)
                {
                    (void)GraphicConverter::Export(aStream, rGraphic, ConvertDataFormat::PNG);
                    sMediaType = u"image/png"_ustr;
                    aExtension = u"png"_ustr;
                }
                else
                {
                    (void)GraphicConverter::Export(aStream, rGraphic, ConvertDataFormat::EMF);
                    sMediaType = u"image/x-emf"_ustr;
                    aExtension = u"emf"_ustr;
                }
            }
            else
            {
                SAL_WARN("oox.shape", "unhandled graphic type " << static_cast<int>(aType));

                /*Earlier, even in case of unhandled graphic types we were
                  proceeding to write the image, which would eventually
                  write an empty image with a zero size, and return a valid
                  relationID, which is incorrect.
                  */
                return OUString();
            }

            aData = aStream.GetData();
            nDataSize = aStream.GetEndOfData();
        }
        break;
    }

    GraphicExportCache& rGraphicExportCache = GraphicExportCache::get();
    auto sImageCountString = OUString::number(rGraphicExportCache.nextImageCount());

    OUString sComponentDir(getComponentDir(meDocumentType));

    OUString sImagePath = sComponentDir + u"/media/image"_ustr + sImageCountString + u"."_ustr + aExtension;

    Reference<XOutputStream> xOutStream = mpFilterBase->openFragmentStream(sImagePath, sMediaType);
    xOutStream->writeBytes(Sequence<sal_Int8>(static_cast<const sal_Int8*>(aData), nDataSize));
    xOutStream->closeOutput();

    OUString sRelationCompPrefix;
    if (bRelPathToMedia)
        sRelationCompPrefix = u"../"_ustr;
    else
        sRelationCompPrefix = getRelationCompPrefix(meDocumentType);

    OUString sPath = sRelationCompPrefix + u"media/image"_ustr + sImageCountString + u"."_ustr + aExtension;

    rGraphicExportCache.addExportGraphics(rGraphic.GetChecksum(), sPath);

    return sPath;
}

namespace
{
BitmapChecksum makeChecksumUniqueForSVG(BitmapChecksum aChecksum)
{
    // need to modify the checksum so we know it's for SVG - just invert it
    return ~aChecksum;
}

} // end anonymous namespace

OUString GraphicExport::writeNewSvgEntryToStorage(const Graphic& rGraphic, bool bRelPathToMedia)
{
    OUString sMediaType = u"image/svg"_ustr;
    OUString aExtension = u"svg"_ustr;

    GfxLink const aLink = rGraphic.GetGfxLink();
    if (aLink.GetType() != GfxLinkType::NativeSvg)
        return OUString();

    const void* aData = aLink.GetData();
    std::size_t nDataSize = aLink.GetDataSize();

    GraphicExportCache& rGraphicExportCache = GraphicExportCache::get();
    auto sImageCountString = OUString::number(rGraphicExportCache.nextImageCount());

    OUString sComponentDir(getComponentDir(meDocumentType));

    OUString sImagePath = sComponentDir + u"/media/image"_ustr + sImageCountString + u"."_ustr + aExtension;

    Reference<XOutputStream> xOutStream = mpFilterBase->openFragmentStream(sImagePath, sMediaType);
    xOutStream->writeBytes(Sequence<sal_Int8>(static_cast<const sal_Int8*>(aData), nDataSize));
    xOutStream->closeOutput();

    OUString sRelationCompPrefix;
    if (bRelPathToMedia)
        sRelationCompPrefix = u"../"_ustr;
    else
        sRelationCompPrefix = getRelationCompPrefix(meDocumentType);

    OUString sPath = sRelationCompPrefix + u"media/image"_ustr + sImageCountString + u"."_ustr + aExtension;

    rGraphicExportCache.addExportGraphics(makeChecksumUniqueForSVG(rGraphic.GetChecksum()), sPath);

    return sPath;
}

OUString GraphicExport::writeToStorage(const Graphic& rGraphic, bool bRelPathToMedia, TypeHint eHint, bool bReturnPath)
{
    OUString sPath;

    auto aChecksum = rGraphic.GetChecksum();
    if (eHint == TypeHint::SVG)
        aChecksum = makeChecksumUniqueForSVG(aChecksum);

    GraphicExportCache& rGraphicExportCache = GraphicExportCache::get();
    sPath = rGraphicExportCache.findExportGraphics(aChecksum);

    if (sPath.isEmpty())
    {
        if (eHint == TypeHint::SVG)
            sPath = writeNewSvgEntryToStorage(rGraphic, bRelPathToMedia);
        else
            sPath = writeNewEntryToStorage(rGraphic, bRelPathToMedia);

        if (sPath.isEmpty())
            return OUString(); // couldn't store
    }

    if (bReturnPath)
        return sPath;

    OUString sRelId = mpFilterBase->addRelation(mpFS->getOutputStream(), oox::getRelationship(Relationship::IMAGE), sPath);
    return sRelId;
}

std::shared_ptr<GraphicExport> DrawingML::createGraphicExport()
{
    return std::make_shared<GraphicExport>(mpFS, mpFB, meDocumentType);
}

OUString DrawingML::writeImageRelToStorage(const Graphic &rGraphic)
{
    const auto& pVectorGraphicDataPtr = rGraphic.getVectorGraphicData();
    const bool bIsSVG(pVectorGraphicDataPtr && pVectorGraphicDataPtr->getType() == VectorGraphicDataType::Svg);
    GraphicExport aExporter(mpFS, mpFB, meDocumentType);

    return aExporter.writeToStorage(rGraphic, isDiagaramExport(), bIsSVG ? GraphicExport::TypeHint::SVG : GraphicExport::TypeHint::Detect, true);
}

OUString DrawingML::writeGraphicToStorage(const Graphic& rGraphic , bool bRelPathToMedia, GraphicExport::TypeHint eHint)
{
    GraphicExport aExporter(mpFS, mpFB, meDocumentType);
    return aExporter.writeToStorage(rGraphic, bRelPathToMedia, eHint);
}

void DrawingML::WriteMediaNonVisualProperties(const cpo::uno::Reference<css::drawing::XShape>& xShape)
{
    SdrMediaObj* pMediaObj = dynamic_cast<SdrMediaObj*>(SdrObject::getSdrObjectFromXShape(xShape));
    if (!pMediaObj)
        return;

    // extension
    OUString aExtension;
    const OUString& rURL(pMediaObj->getURL());
    int nLastDot = rURL.lastIndexOf('.');
    if (nLastDot >= 0)
        aExtension = rURL.copy(nLastDot).replace(':', '_'); // Colons are not allowed in Zip entry file names, see OStorageHelper::IsValidZipEntryFileName

    bool bEmbed = rURL.startsWith("vnd.sun.star.Package:");
    Relationship eMediaType = Relationship::VIDEO;

    // mime type
#if HAVE_FEATURE_AVMEDIA
    OUString aMimeType(pMediaObj->getMediaProperties().getMimeType());
#else
    OUString aMimeType("none");
#endif
    if (aMimeType.startsWith("audio/"))
    {
        eMediaType = Relationship::AUDIO;
    }

    OUString aVideoFileRelId;
    OUString aMediaRelId;

    if (bEmbed)
    {
        sal_Int32  nImageCount = GraphicExportCache::get().nextImageCount();

        OUString sFileName = GetComponentDir() + u"/media/media"_ustr + OUString::number(nImageCount) + aExtension;

        // copy the video stream
        Reference<XOutputStream> xOutStream = mpFB->openFragmentStream(sFileName, aMimeType);

        uno::Reference<io::XInputStream> xInputStream(pMediaObj->GetInputStream());
        comphelper::OStorageHelper::CopyInputToOutput(xInputStream, xOutStream);

        xOutStream->closeOutput();

        // create the relation
        OUString aPath = GetRelationCompPrefix() + u"media/media"_ustr + OUString::number(nImageCount) + aExtension;

        aVideoFileRelId = mpFB->addRelation(mpFS->getOutputStream(), oox::getRelationship(eMediaType), aPath);
        aMediaRelId = mpFB->addRelation(mpFS->getOutputStream(), oox::getRelationship(Relationship::MEDIA), aPath);
    }
    else
    {
        aVideoFileRelId = mpFB->addRelation(mpFS->getOutputStream(), oox::getRelationship(eMediaType), rURL, true);
        aMediaRelId = mpFB->addRelation(mpFS->getOutputStream(), oox::getRelationship(Relationship::MEDIA), rURL, true);
    }

    GetFS()->startElementNS(XML_p, XML_nvPr);

    GetFS()->singleElementNS(XML_a, eMediaType == Relationship::VIDEO ? XML_videoFile : XML_audioFile,
                    FSNS(XML_r, XML_link), aVideoFileRelId);

    GetFS()->startElementNS(XML_p, XML_extLst);
    // media extensions; google this ID for details
    GetFS()->startElementNS(XML_p, XML_ext, XML_uri, "{DAA4B4D4-6D71-4841-9C94-3DE7FCFB9230}");

    GetFS()->singleElementNS(XML_p14, XML_media,
            bEmbed? FSNS(XML_r, XML_embed): FSNS(XML_r, XML_link), aMediaRelId);

    GetFS()->endElementNS(XML_p, XML_ext);
    GetFS()->endElementNS(XML_p, XML_extLst);

    GetFS()->endElementNS(XML_p, XML_nvPr);
}

void DrawingML::WriteImageBrightnessContrastTransparence(uno::Reference<beans::XPropertySet> const & rXPropSet)
{
    sal_Int16 nBright = 0;
    sal_Int32 nContrast = 0;
    sal_Int32 nTransparence = 0;

    if (GetProperty(rXPropSet, u"AdjustLuminance"_ustr))
        nBright = mAny.get<sal_Int16>();
    if (GetProperty(rXPropSet, u"AdjustContrast"_ustr))
        nContrast = mAny.get<sal_Int32>();
    // A shape that fills itself with a picture states how far that picture is seen through as
    // the transparency of its fill. A picture that is a shape of its own states that on itself,
    // and the transparency of its fill belongs to the colour it stands on.
    bool bFilledWithAPicture = false;
    if (GetProperty(rXPropSet, u"FillStyle"_ustr))
        bFilledWithAPicture = mAny.get<drawing::FillStyle>() == drawing::FillStyle_BITMAP;

    if (bFilledWithAPicture && GetProperty(rXPropSet, u"FillTransparence"_ustr))
        nTransparence = mAny.get<sal_Int32>();
    if (nTransparence == 0 && GetProperty(rXPropSet, u"Transparency"_ustr))
        nTransparence = static_cast<sal_Int32>(mAny.get<sal_Int16>());

    if (GetProperty(rXPropSet, u"GraphicColorMode"_ustr))
    {
        drawing::ColorMode aColorMode;
        mAny >>= aColorMode;
        if (aColorMode == drawing::ColorMode_GREYS)
            mpFS->singleElementNS(XML_a, XML_grayscl);
        else if (aColorMode == drawing::ColorMode_MONO)
            //black/white has a 0,5 threshold in LibreOffice
            mpFS->singleElementNS(XML_a, XML_biLevel, XML_thresh, OString::number(50000));
        else if (aColorMode == drawing::ColorMode_WATERMARK)
        {
            //map watermark with mso washout
            nBright = 70;
            nContrast = -70;
        }
    }


    if (nBright || nContrast)
    {
        mpFS->singleElementNS(XML_a, XML_lum,
                   XML_bright, sax_fastparser::UseIf(OString::number(nBright * 1000), nBright != 0),
                   XML_contrast, sax_fastparser::UseIf(OString::number(nContrast * 1000), nContrast != 0));
    }

    if (nTransparence)
    {
        sal_Int32 nAlphaMod = (100 - nTransparence ) * PER_PERCENT;
        mpFS->singleElementNS(XML_a, XML_alphaModFix, XML_amt, OString::number(nAlphaMod));
    }
}

void DrawingML::WriteXGraphicBlip(uno::Reference<beans::XPropertySet> const & rXPropSet,
                                      uno::Reference<graphic::XGraphic> const & rxGraphic,
                                      bool bRelPathToMedia)
{
    OUString sRelId;

    if (!rxGraphic.is())
        return;

    Graphic aGraphic(rxGraphic);

    sRelId = writeGraphicToStorage(aGraphic, bRelPathToMedia);

    // A picture the document only points at holds nothing to store, so the file points at it in
    // the same way. One that holds nothing and names nowhere is left out: a picture that names
    // no file of its own is a picture a reader cannot find.
    OUString sLinkId;
    if (sRelId.isEmpty())
    {
        const OUString aOriginUrl = aGraphic.getOriginURL();
        if (aOriginUrl.isEmpty())
            return;

        sLinkId = mpFB->addRelation(mpFS->getOutputStream(),
                                    oox::getRelationship(Relationship::IMAGE), aOriginUrl,
                                    /*bExternal=*/true);
    }
    const sal_Int32 nIdAttribute = sLinkId.isEmpty() ? XML_embed : XML_link;
    const OUString& rId = sLinkId.isEmpty() ? sRelId : sLinkId;

    if (isDiagaramExport())
        mpFS->startElementNS(XML_a, XML_blip, FSNS(XML_xmlns, XML_r), mpFB->getNamespaceURL(OOX_NS(officeRel)), FSNS(XML_r, nIdAttribute), rId);
    else
        mpFS->startElementNS(XML_a, XML_blip, FSNS(XML_r, nIdAttribute), rId);

    const auto& pVectorGraphicDataPtr = aGraphic.getVectorGraphicData();

    if (pVectorGraphicDataPtr && pVectorGraphicDataPtr->getType() == VectorGraphicDataType::Svg)
    {
        GraphicExport aExporter(mpFS, mpFB, meDocumentType);
        OUString sSvgRelId =  aExporter.writeToStorage(aGraphic, bRelPathToMedia, GraphicExport::TypeHint::SVG);
        if (!sSvgRelId.isEmpty())
            aExporter.writeSvgExtension(sSvgRelId);
    }

    WriteImageBrightnessContrastTransparence(rXPropSet);

    WriteArtisticEffect(rXPropSet);

    mpFS->endElementNS(XML_a, XML_blip);
}

void DrawingML::WriteXGraphicBlipMode(uno::Reference<beans::XPropertySet> const & rXPropSet,
                                      uno::Reference<graphic::XGraphic> const & rxGraphic,
                                      css::awt::Size const& rSize)
{
    BitmapMode eBitmapMode(BitmapMode_NO_REPEAT);
    if (GetProperty(rXPropSet, u"FillBitmapMode"_ustr))
        mAny >>= eBitmapMode;

    SAL_INFO("oox.shape", "fill bitmap mode: " << int(eBitmapMode));

    switch (eBitmapMode)
    {
    case BitmapMode_REPEAT:
        WriteXGraphicTile(rXPropSet, rxGraphic, rSize);
        break;
    case BitmapMode_STRETCH:
        WriteXGraphicStretch(rXPropSet, rxGraphic);
        break;
    case BitmapMode_NO_REPEAT:
        WriteXGraphicCustomPosition(rXPropSet, rxGraphic, rSize);
        break;
    default:
        break;
    }
}

void DrawingML::WriteBlipOrNormalFill(const Reference<XPropertySet>& xPropSet,
                                      const OUString& rURLPropName, const awt::Size& rSize)
{
    // check for blip and otherwise fall back to normal fill
    // we always store normal fill properties but OOXML
    // uses a choice between our fill props and BlipFill
    if (GetProperty ( xPropSet, rURLPropName ))
        WriteBlipFill( xPropSet, rURLPropName );
    else
        WriteFill(xPropSet, rSize);
}

void DrawingML::WriteBlipFill(const Reference<XPropertySet>& rXPropSet,
                              const OUString& sURLPropName, const awt::Size& rSize)
{
    WriteBlipFill( rXPropSet, rSize, sURLPropName, XML_a );
}

void DrawingML::WriteBlipFill(const Reference<XPropertySet>& rXPropSet, const awt::Size& rSize,
                              const OUString& sURLPropName, sal_Int32 nXmlNamespace)
{
    if ( !GetProperty( rXPropSet, sURLPropName ) )
        return;

    uno::Reference<graphic::XGraphic> xGraphic;
    if (mAny.has<uno::Reference<awt::XBitmap>>())
    {
        uno::Reference<awt::XBitmap> xBitmap = mAny.get<uno::Reference<awt::XBitmap>>();
        if (xBitmap.is())
            xGraphic.set(xBitmap, uno::UNO_QUERY);
    }
    else if (mAny.has<uno::Reference<graphic::XGraphic>>())
    {
        xGraphic = mAny.get<uno::Reference<graphic::XGraphic>>();
    }

    if (xGraphic.is())
    {
        bool bWriteMode = false;
        if (sURLPropName == "FillBitmap" || sURLPropName == "BackGraphic")
            bWriteMode = true;

        // we need to use bRelPathToMedia when DiagramExport and it contains media data
        // or links
        WriteXGraphicBlipFill(rXPropSet, xGraphic, nXmlNamespace, bWriteMode, isDiagaramExport(), rSize);
    }
}

void DrawingML::WriteXGraphicBlipFill(uno::Reference<beans::XPropertySet> const & rXPropSet,
                                      uno::Reference<graphic::XGraphic> const & rxGraphic,
                                      sal_Int32 nXmlNamespace, bool bWriteMode,
                                      bool bRelPathToMedia, css::awt::Size const& rSize)
{
    if (!rxGraphic.is() )
        return;

    mpFS->startElementNS(nXmlNamespace , XML_blipFill, XML_rotWithShape, "0");

    WriteXGraphicBlip(rXPropSet, rxGraphic, bRelPathToMedia);

    if (GetDocumentType() != DOCUMENT_DOCX)
    {
        // Write the crop rectangle of Impress as a source rectangle.
        WriteSrcRectXGraphic(rXPropSet, rxGraphic);
    }

    if (bWriteMode)
    {
        WriteXGraphicBlipMode(rXPropSet, rxGraphic, rSize);
    }
    else if(GetProperty(rXPropSet, u"FillBitmapStretch"_ustr))
    {
            bool bStretch = mAny.get<bool>();

            if (bStretch)
            {
                WriteXGraphicStretch(rXPropSet, rxGraphic);
            }
    }
    mpFS->endElementNS(nXmlNamespace, XML_blipFill);
}

void DrawingML::WritePattFill( const Reference< XPropertySet >& rXPropSet )
{
    if ( GetProperty( rXPropSet, u"FillHatch"_ustr ) )
    {
        drawing::Hatch aHatch;
        mAny >>= aHatch;
        WritePattFill(rXPropSet, aHatch);
    }
}

void DrawingML::WritePattFill(const Reference<XPropertySet>& rXPropSet, const css::drawing::Hatch& rHatch)
{
        mpFS->startElementNS(XML_a, XML_pattFill, XML_prst, GetHatchPattern(rHatch));

        sal_Int32 nAlpha = MAX_PERCENT;
        if (GetProperty(rXPropSet, u"FillTransparence"_ustr))
        {
            sal_Int32 nTransparency = 0;
            mAny >>= nTransparency;
            nAlpha = (MAX_PERCENT - (PER_PERCENT * nTransparency));
        }

        mpFS->startElementNS(XML_a, XML_fgClr);
        WriteColor(::Color(ColorTransparency, rHatch.Color), nAlpha);
        mpFS->endElementNS( XML_a , XML_fgClr );

        ::Color nColor = COL_WHITE;

        if ( GetProperty( rXPropSet, u"FillBackground"_ustr ) )
        {
            bool isBackgroundFilled = false;
            mAny >>= isBackgroundFilled;
            if( isBackgroundFilled )
            {
                if( GetProperty( rXPropSet, u"FillColor"_ustr ) )
                {
                    mAny >>= nColor;
                }
            }
            else
                nAlpha = 0;
        }

        mpFS->startElementNS(XML_a, XML_bgClr);
        WriteColor(nColor, nAlpha);
        mpFS->endElementNS( XML_a , XML_bgClr );

        mpFS->endElementNS( XML_a , XML_pattFill );
}

void DrawingML::WriteGraphicCropProperties(uno::Reference<beans::XPropertySet> const & rXPropSet,
                                           Size const & rOriginalSize,
                                           MapMode const & rMapMode)
{
    if (!GetProperty(rXPropSet, u"GraphicCrop"_ustr))
        return;

    css::text::GraphicCrop aGraphicCropStruct;
    mAny >>= aGraphicCropStruct;

    if(GetProperty(rXPropSet, u"CustomShapeGeometry"_ustr))
    {
    // tdf#134210 GraphicCrop property is handled in import filter because of LibreOffice has not core
    // feature. We cropped the bitmap physically and MSO shouldn't crop bitmap one more time. When we
    // have core feature for graphic cropping in custom shapes, we should uncomment the code anymore.

        mpFS->singleElementNS( XML_a, XML_srcRect);
    }
    else
    {
        Size aOriginalSize(rOriginalSize);

        // GraphicCrop is in mm100, so in case the original size is in pixels, convert it over.
        if (rMapMode.GetMapUnit() == MapUnit::MapPixel)
            aOriginalSize = Application::GetDefaultDevice()->PixelToLogic(aOriginalSize, MapMode(MapUnit::Map100thMM));

        if (aOriginalSize.Width() != 0 && aOriginalSize.Height() != 0)
            if ( (0 != aGraphicCropStruct.Left) || (0 != aGraphicCropStruct.Top) || (0 != aGraphicCropStruct.Right) || (0 != aGraphicCropStruct.Bottom) )
            {
                mpFS->singleElementNS( XML_a, XML_srcRect,
                    XML_l, OString::number(rtl::math::round(aGraphicCropStruct.Left * 100000.0 / aOriginalSize.Width())),
                    XML_t, OString::number(rtl::math::round(aGraphicCropStruct.Top * 100000.0 / aOriginalSize.Height())),
                    XML_r, OString::number(rtl::math::round(aGraphicCropStruct.Right * 100000.0 / aOriginalSize.Width())),
                    XML_b, OString::number(rtl::math::round(aGraphicCropStruct.Bottom * 100000.0 / aOriginalSize.Height())) );
            }
    }
}

void DrawingML::WriteSrcRectXGraphic(uno::Reference<beans::XPropertySet> const & rxPropertySet,
                                     uno::Reference<graphic::XGraphic> const & rxGraphic)
{
    Graphic aGraphic(rxGraphic);
    Size aOriginalSize = aGraphic.GetPrefSize();
    const MapMode aMapMode = aGraphic.GetPrefMapMode();
    WriteGraphicCropProperties(rxPropertySet, aOriginalSize, aMapMode);
}

void DrawingML::WriteXGraphicStretch(uno::Reference<beans::XPropertySet> const & rXPropSet,
                                     uno::Reference<graphic::XGraphic> const & rxGraphic)
{
    if (GetDocumentType() != DOCUMENT_DOCX)
    {
        // Limiting the area used for stretching is not supported in Impress.
        mpFS->singleElementNS(XML_a, XML_stretch);
        return;
    }

    mpFS->startElementNS(XML_a, XML_stretch);

    bool bCrop = false;
    if (GetProperty(rXPropSet, u"GraphicCrop"_ustr))
    {
        css::text::GraphicCrop aGraphicCropStruct;
        mAny >>= aGraphicCropStruct;

        if ((0 != aGraphicCropStruct.Left)
         || (0 != aGraphicCropStruct.Top)
         || (0 != aGraphicCropStruct.Right)
         || (0 != aGraphicCropStruct.Bottom))
        {
            Graphic aGraphic(rxGraphic);
            Size aOriginalSize(aGraphic.GetPrefSize());
            if (aOriginalSize.Width() != 0 && aOriginalSize.Height() != 0)
            {
                mpFS->singleElementNS(XML_a, XML_fillRect,
                    XML_l, OString::number(static_cast<sal_Int64>(aGraphicCropStruct.Left)   * 100000 / aOriginalSize.Width()),
                    XML_t, OString::number(static_cast<sal_Int64>(aGraphicCropStruct.Top)    * 100000 / aOriginalSize.Height()),
                    XML_r, OString::number(static_cast<sal_Int64>(aGraphicCropStruct.Right)  * 100000 / aOriginalSize.Width()),
                    XML_b, OString::number(static_cast<sal_Int64>(aGraphicCropStruct.Bottom) * 100000 / aOriginalSize.Height()));
                bCrop = true;
            }
        }
    }

    if (!bCrop)
    {
        mpFS->singleElementNS(XML_a, XML_fillRect);
    }

    mpFS->endElementNS(XML_a, XML_stretch);
}

static OUString lclConvertRectanglePointToToken(RectanglePoint eRectanglePoint)
{
    OUString sAlignment;
    switch (eRectanglePoint)
    {
        case RectanglePoint_LEFT_TOP:
            sAlignment = u"tl"_ustr;
            break;
        case RectanglePoint_MIDDLE_TOP:
            sAlignment = u"t"_ustr;
            break;
        case RectanglePoint_RIGHT_TOP:
            sAlignment = u"tr"_ustr;
            break;
        case RectanglePoint_LEFT_MIDDLE:
            sAlignment = u"l"_ustr;
            break;
        case RectanglePoint_MIDDLE_MIDDLE:
            sAlignment = u"ctr"_ustr;
            break;
        case RectanglePoint_RIGHT_MIDDLE:
            sAlignment = u"r"_ustr;
            break;
        case RectanglePoint_LEFT_BOTTOM:
            sAlignment = u"bl"_ustr;
            break;
        case RectanglePoint_MIDDLE_BOTTOM:
            sAlignment = u"b"_ustr;
            break;
        case RectanglePoint_RIGHT_BOTTOM:
            sAlignment = u"br"_ustr;
            break;
        default:
            break;
    }
    return sAlignment;
}

void DrawingML::WriteXGraphicTile(uno::Reference<beans::XPropertySet> const& rXPropSet,
                                  uno::Reference<graphic::XGraphic> const& rxGraphic,
                                  css::awt::Size const& rSize)
{
    Graphic aGraphic(rxGraphic);
    Size aOriginalSize(aGraphic.GetPrefSize());
    const MapMode aMapMode = aGraphic.GetPrefMapMode();
    // if the original size is in pixel, convert it to mm100
    if (aMapMode.GetMapUnit() == MapUnit::MapPixel)
        aOriginalSize = Application::GetDefaultDevice()->PixelToLogic(aOriginalSize,
                                                                      MapMode(MapUnit::Map100thMM));
    sal_Int32 nSizeX = 0;
    sal_Int32 nOffsetX = 0;
    if (GetProperty(rXPropSet, u"FillBitmapSizeX"_ustr))
    {
        mAny >>= nSizeX;
        if (GetProperty(rXPropSet, u"FillBitmapPositionOffsetX"_ustr))
        {
            sal_Int32 nX = (nSizeX != 0) ? nSizeX : aOriginalSize.Width();
            if (nX < 0 && rSize.Width > 0)
                nX = rSize.Width * std::abs(nX) / 100;
            nOffsetX = (*o3tl::doAccess<sal_Int32>(mAny)) * nX * 3.6;
        }

        // convert the X size of bitmap to a percentage
        if (nSizeX > 0)
            nSizeX = double(nSizeX) / aOriginalSize.Width() * 100000;
        else if (nSizeX < 0)
            nSizeX *= 1000;
        else
            nSizeX = 100000;
    }

    sal_Int32 nSizeY = 0;
    sal_Int32 nOffsetY = 0;
    if (GetProperty(rXPropSet, u"FillBitmapSizeY"_ustr))
    {
        mAny >>= nSizeY;
        if (GetProperty(rXPropSet, u"FillBitmapPositionOffsetY"_ustr))
        {
            sal_Int32 nY = (nSizeY != 0) ? nSizeY : aOriginalSize.Height();
            if (nY < 0 && rSize.Height > 0)
                nY = rSize.Height * std::abs(nY) / 100;
            nOffsetY = (*o3tl::doAccess<sal_Int32>(mAny)) * nY * 3.6;
        }

        // convert the Y size of bitmap to a percentage
        if (nSizeY > 0)
            nSizeY = double(nSizeY) / aOriginalSize.Height() * 100000;
        else if (nSizeY < 0)
            nSizeY *= 1000;
        else
            nSizeY = 100000;
    }

    // if the "Scale" setting is checked in the images settings dialog.
    if (nSizeX < 0 && nSizeY < 0)
    {
        if (rSize.Width != 0 && rSize.Height != 0)
        {
            nSizeX = rSize.Width / double(aOriginalSize.Width()) * std::abs(nSizeX);
            nSizeY = rSize.Height / double(aOriginalSize.Height()) * std::abs(nSizeY);
        }
        else
        {
            nSizeX = std::abs(nSizeX);
            nSizeY = std::abs(nSizeY);
        }
    }

    OUString sRectanglePoint;
    if (GetProperty(rXPropSet, u"FillBitmapRectanglePoint"_ustr))
        sRectanglePoint = lclConvertRectanglePointToToken(*o3tl::doAccess<RectanglePoint>(mAny));

    mpFS->singleElementNS(XML_a, XML_tile, XML_tx, OUString::number(nOffsetX), XML_ty,
                          OUString::number(nOffsetY), XML_sx, OUString::number(nSizeX), XML_sy,
                          OUString::number(nSizeY), XML_algn, sRectanglePoint);
}

void DrawingML::WriteXGraphicCustomPosition(uno::Reference<beans::XPropertySet> const& rXPropSet,
                                            uno::Reference<graphic::XGraphic> const& rxGraphic,
                                            css::awt::Size const& rSize)
{
    Graphic aGraphic(rxGraphic);
    Size aOriginalSize(aGraphic.GetPrefSize());
    const MapMode aMapMode = aGraphic.GetPrefMapMode();
    // if the original size is in pixel, convert it to mm100
    if (aMapMode.GetMapUnit() == MapUnit::MapPixel)
        aOriginalSize = Application::GetDefaultDevice()->PixelToLogic(aOriginalSize,
                                                                      MapMode(MapUnit::Map100thMM));
    double nSizeX = 0;
    if (GetProperty(rXPropSet, u"FillBitmapSizeX"_ustr))
    {
        mAny >>= nSizeX;
        if (nSizeX <= 0)
        {
            if (nSizeX == 0)
                nSizeX = aOriginalSize.Width();
            else
                nSizeX /= 100; // percentage
        }
    }

    double nSizeY = 0;
    if (GetProperty(rXPropSet, u"FillBitmapSizeY"_ustr))
    {
        mAny >>= nSizeY;
        if (nSizeY <= 0)
        {
            if (nSizeY == 0)
                nSizeY = aOriginalSize.Height();
            else
                nSizeY /= 100; // percentage
        }
    }

    if (nSizeX < 0 && nSizeY < 0 && rSize.Width != 0 && rSize.Height != 0)
    {
        nSizeX = rSize.Width * std::abs(nSizeX);
        nSizeY = rSize.Height * std::abs(nSizeY);
    }

    sal_Int32 nL = 0, nT = 0, nR = 0, nB = 0;
    if (GetProperty(rXPropSet, u"FillBitmapRectanglePoint"_ustr) && rSize.Width != 0 && rSize.Height != 0)
    {
        sal_Int32 nWidth = (1 - (nSizeX / rSize.Width)) * 100000;
        sal_Int32 nHeight = (1 - (nSizeY / rSize.Height)) * 100000;

        switch (*o3tl::doAccess<RectanglePoint>(mAny))
        {
            case RectanglePoint_LEFT_TOP:      nR = nWidth;          nB = nHeight;          break;
            case RectanglePoint_RIGHT_TOP:     nL = nWidth;          nB = nHeight;          break;
            case RectanglePoint_LEFT_BOTTOM:   nR = nWidth;          nT = nHeight;          break;
            case RectanglePoint_RIGHT_BOTTOM:  nL = nWidth;          nT = nHeight;          break;
            case RectanglePoint_LEFT_MIDDLE:   nR = nWidth;          nT = nB = nHeight / 2; break;
            case RectanglePoint_RIGHT_MIDDLE:  nL = nWidth;          nT = nB = nHeight / 2; break;
            case RectanglePoint_MIDDLE_TOP:    nB = nHeight;         nL = nR = nWidth / 2;  break;
            case RectanglePoint_MIDDLE_BOTTOM: nT = nHeight;         nL = nR = nWidth / 2;  break;
            case RectanglePoint_MIDDLE_MIDDLE: nL = nR = nWidth / 2; nT = nB = nHeight / 2; break;
            default: break;
        }
    }

    mpFS->startElementNS(XML_a, XML_stretch);

    mpFS->singleElementNS(XML_a, XML_fillRect, XML_l,
                          sax_fastparser::UseIf(OString::number(nL), nL != 0), XML_t,
                          sax_fastparser::UseIf(OString::number(nT), nT != 0), XML_r,
                          sax_fastparser::UseIf(OString::number(nR), nR != 0), XML_b,
                          sax_fastparser::UseIf(OString::number(nB), nB != 0));

    mpFS->endElementNS(XML_a, XML_stretch);
}

namespace
{
bool IsTopGroupObj(const uno::Reference<drawing::XShape>& xShape)
{
    SdrObject* pObject = SdrObject::getSdrObjectFromXShape(xShape);
    if (!pObject)
        return false;

    if (pObject->getParentSdrObjectFromSdrObject())
        return false;

    return pObject->IsGroupObject();
}
}

void DrawingML::WriteTransformation(const Reference< XShape >& xShape, const tools::Rectangle& rRect,
        sal_Int32 nXmlNamespace, bool bFlipH, bool bFlipV, sal_Int32 nRotation, bool bIsGroupShape)
{

    mpFS->startElementNS( nXmlNamespace, XML_xfrm,
                          XML_rot, sax_fastparser::UseIf(OString::number(nRotation), nRotation % 21600000 != 0),
                          XML_flipH, sax_fastparser::UseIf("1", bFlipH),
                          XML_flipV, sax_fastparser::UseIf("1", bFlipV));

    sal_Int32 nLeft = rRect.Left();
    sal_Int32 nTop = rRect.Top();

    // do *not* fallback to (0, 0) again when in DiagaramReplacementExport, that
    // works more like a GraphicReplacement ObjectHierarchy snippet
    if (GetDocumentType() == DOCUMENT_DOCX && !m_xParent.is() && !isDiagaramReplacementExport())
    {
        nLeft = 0;
        nTop = 0;
    }
    sal_Int32 nChildLeft = nLeft;
    sal_Int32 nChildTop = nTop;

    const sal_Int64 MAX_SIZE = std::numeric_limits<sal_Int32>::max();
    sal_Int32 nCx = std::min(oox::drawingml::convertHmmToEmu(rRect.GetWidth()), MAX_SIZE);
    sal_Int32 nCy = std::min(oox::drawingml::convertHmmToEmu(rRect.GetHeight()), MAX_SIZE);
    sal_Int32 nX = std::min(oox::drawingml::convertHmmToEmu(nLeft), MAX_SIZE);
    sal_Int32 nY = std::min(oox::drawingml::convertHmmToEmu(nTop), MAX_SIZE);

    mpFS->singleElementNS(XML_a, XML_off, XML_x, OString::number(nX), XML_y, OString::number(nY));
    mpFS->singleElementNS(XML_a, XML_ext, XML_cx, OString::number(nCx), XML_cy,
                          OString::number(nCy));
    if (isDiagaramReplacementExport())
    {
        mnDiagramShapeX = nX;
        mnDiagramShapeY = nY;
        mnDiagramShapeCx = nCx;
        mnDiagramShapeCy = nCy;
        mnDiagramShapeRotation = nRotation;
        mbDiagramShapeTransformationWritten = true;
    }

    if (bIsGroupShape && (GetDocumentType() != DOCUMENT_DOCX || IsTopGroupObj(xShape)))
    {
        nX = std::min(oox::drawingml::convertHmmToEmu(nChildLeft), MAX_SIZE);
        nY = std::min(oox::drawingml::convertHmmToEmu(nChildTop), MAX_SIZE);
        mpFS->singleElementNS(
            XML_a, XML_chOff, XML_x, OString::number(nX), XML_y, OString::number(nY));
        mpFS->singleElementNS(
            XML_a, XML_chExt, XML_cx, OString::number(nCx), XML_cy, OString::number(nCy));
    }

    mpFS->endElementNS( nXmlNamespace, XML_xfrm );
}

void DrawingML::WriteShapeTransformation( const Reference< XShape >& rXShape, sal_Int32 nXmlNamespace, bool bFlipH, bool bFlipV, bool bSuppressRotation, bool bSuppressFlipping, bool bFlippedBeforeRotation )
{
    SAL_INFO("oox.shape",  "write shape transformation");

    Degree100 nRotation;
    Degree100 nCameraRotation;
    // The rotation from the imported file in 1/60000 deg (more precise than RotateAngle)
    std::optional<sal_Int32> oMSORotation;
    awt::Point aPos = rXShape->getPosition();
    awt::Size aSize = rXShape->getSize();

    bool bFlipHWrite = bFlipH && !bSuppressFlipping;
    bool bFlipVWrite = bFlipV && !bSuppressFlipping;
    bFlipH = bFlipH && !bFlippedBeforeRotation;
    bFlipV = bFlipV && !bFlippedBeforeRotation;

    if (isDiagaramExport())
    {
        // need to offset from top-left of Diagram's GroupObject
        SdrObject* pShape(SdrObject::getSdrObjectFromXShape(rXShape));

        if (nullptr != pShape)
        {
            std::shared_ptr< svx::diagram::DiagramHelper_svx > pDiagramHelper(pShape->getDiagramHelper());

            if (pDiagramHelper)
            {
                const Reference< XShape >& rRootShape(pDiagramHelper->getRootShape());
                awt::Point aRootPos = rRootShape->getPosition();
                aPos.X -= aRootPos.X;
                aPos.Y -= aRootPos.Y;
            }
        }
    }

    if (GetDocumentType() == DOCUMENT_DOCX && m_xParent.is())
    {
        awt::Point aParentPos = m_xParent->getPosition();
        aPos.X -= aParentPos.X;
        aPos.Y -= aParentPos.Y;
    }

    if ( aSize.Width < 0 )
        aSize.Width = 1000;
    if ( aSize.Height < 0 )
        aSize.Height = 1000;
    if (!bSuppressRotation)
    {
        SdrObject* pShape = SdrObject::getSdrObjectFromXShape(rXShape);
        nRotation = pShape ? pShape->GetRotateAngle() : 0_deg100;
        if ( GetDocumentType() != DOCUMENT_DOCX )
        {
            int faccos=bFlipV ? -1 : 1;
            int facsin=bFlipH ? -1 : 1;
            aPos.X-=(1-faccos*cos(toRadians(nRotation)))*aSize.Width/2-facsin*sin(toRadians(nRotation))*aSize.Height/2;
            aPos.Y-=(1-faccos*cos(toRadians(nRotation)))*aSize.Height/2+facsin*sin(toRadians(nRotation))*aSize.Width/2;
        }
        else  if (m_xParent.is() && nRotation != 0_deg100)
        {
            // Position for rotated shapes inside group is not set by DocxSdrExport.
            basegfx::B2DRange aRect(-aSize.Width / 2.0, -aSize.Height / 2.0, aSize.Width / 2.0,
                                    aSize.Height / 2.0);
            basegfx::B2DHomMatrix aRotateMatrix =
                basegfx::utils::createRotateB2DHomMatrix(toRadians(nRotation));
            aRect.transform(aRotateMatrix);
            aPos.X += -aSize.Width / 2.0 - aRect.getMinX();
            aPos.Y += -aSize.Height / 2.0 - aRect.getMinY();
        }

        // The RotateAngle property's value is independent from any flipping, and that's exactly what we need here.
        uno::Reference<beans::XPropertySetInfo> xPropertySetInfo = rXShape->getPropertySetInfo();
        if (xPropertySetInfo->hasPropertyByName(u"RotateAngle"_ustr))
        {
            sal_Int32 nTmp;
            if (rXShape->getPropertyValue(u"RotateAngle"_ustr) >>= nTmp)
                nRotation = Degree100(nTmp);
        }

        // As long as the support of MS Office 3D-features is rudimentary, we restore the original
        // values from InteropGrabBag. This affects images and custom shapes.
        if (xPropertySetInfo->hasPropertyByName(UNO_NAME_MISC_OBJ_INTEROPGRABBAG))
        {
            cpo::uno::Sequence<beans::PropertyValue> aGrabBagProps;
            rXShape->getPropertyValue(UNO_NAME_MISC_OBJ_INTEROPGRABBAG) >>= aGrabBagProps;
            auto pMSORotation = std::find_if(
                std::cbegin(aGrabBagProps), std::cend(aGrabBagProps),
                [](const PropertyValue& rProp) { return rProp.Name == "mso-rotation-angle"; });
            sal_Int32 nMSORotation = 0;
            if (pMSORotation != std::cend(aGrabBagProps) && (pMSORotation->Value >>= nMSORotation))
                oMSORotation = nMSORotation;
            auto p3DEffectProps = std::find_if(
                std::cbegin(aGrabBagProps), std::cend(aGrabBagProps),
                [](const PropertyValue& rProp) { return rProp.Name == "3DEffectProperties"; });
            // Text 3D also contributes its camera turn to the model rotation.
            // Keep its camera and apply only later model rotation changes to xfrm.
            if (p3DEffectProps == std::cend(aGrabBagProps) && IsFontworkShape(rXShape))
            {
                auto pText3DEffectProps = std::find_if(
                    std::cbegin(aGrabBagProps), std::cend(aGrabBagProps),
                    [](const PropertyValue& rProp) { return rProp.Name == "Text3DEffectProperties"; });
                if (pText3DEffectProps != std::cend(aGrabBagProps))
                {
                    auto pImportedRotation = std::find_if(
                        std::cbegin(aGrabBagProps), std::cend(aGrabBagProps),
                        [](const PropertyValue& rProp) {
                            return rProp.Name == "OriginalText3DRotateAngle";
                        });
                    sal_Int32 nImportedRotation = 0;
                    if (pImportedRotation != std::cend(aGrabBagProps)
                        && (pImportedRotation->Value >>= nImportedRotation))
                    {
                        constexpr sal_Int32 nFullTurn = 21600000;
                        sal_Int64 nAdjustedRotation
                            = sal_Int64(oMSORotation.value_or(0))
                              + ExportRotateClockwisify(nRotation - Degree100(nImportedRotation));
                        nAdjustedRotation %= nFullTurn;
                        if (nAdjustedRotation < 0)
                            nAdjustedRotation += nFullTurn;
                        oMSORotation = static_cast<sal_Int32>(nAdjustedRotation);
                        // Only replay the text camera when the imported model angle is known.
                        // Without it the branch below would write the imported rotation and
                        // drop a later rotation of the shape.
                        p3DEffectProps = pText3DEffectProps;
                    }
                }
            }
            if (p3DEffectProps != std::cend(aGrabBagProps))
            {
                cpo::uno::Sequence<beans::PropertyValue> a3DEffectProps;
                p3DEffectProps->Value >>= a3DEffectProps;
                // We have imported a scene3d.
                if (rXShape->getShapeType() == "com.sun.star.drawing.CustomShape")
                {
                    WriteTransformation(
                        rXShape,
                        tools::Rectangle(Point(aPos.X, aPos.Y), Size(aSize.Width, aSize.Height)),
                        nXmlNamespace, bFlipHWrite, bFlipVWrite, oMSORotation.value_or(0));
                    return;
                }
                if (rXShape->getShapeType() == "com.sun.star.drawing.GraphicObjectShape")
                {
                    // tdf#133037: restore original rotate angle of image before output
                    auto pCameraProps = std::find_if(
                        std::cbegin(a3DEffectProps), std::cend(a3DEffectProps),
                        [](const PropertyValue& rProp) { return rProp.Name == "Camera"; });
                    if (pCameraProps != std::cend(a3DEffectProps))
                    {
                        cpo::uno::Sequence<beans::PropertyValue> aCameraProps;
                        pCameraProps->Value >>= aCameraProps;
                        auto pZRotationProp = std::find_if(
                            std::cbegin(aCameraProps), std::cend(aCameraProps),
                            [](const PropertyValue& rProp) { return rProp.Name == "rotRev"; });
                        if (pZRotationProp != std::cend(aCameraProps))
                        {
                            sal_Int32 nTmp = 0;
                            pZRotationProp->Value >>= nTmp;
                            nCameraRotation = MSORotateAngleToAPIAngle(nTmp);
                            // FixMe tdf#160327. Vertical flip will be false.
                        }
                    }
                }
            }
        }
    } // end if (!bSuppressRotation)

    // OOXML flips shapes before rotating them.
    if(bFlipH != bFlipV)
        nRotation = 36000_deg100 - nRotation;

    sal_Int32 nOOXRotation = ExportRotateClockwisify(nRotation + nCameraRotation);
    // When the imported angle rounds to the angle that is about to be written, write
    // the imported angle, so an unchanged shape keeps the full precision of the file
    if (oMSORotation && nCameraRotation == 0_deg100
        && NormAngle36000(nRotation) == MSORotateAngleToAPIAngle(*oMSORotation))
        nOOXRotation = *oMSORotation;

    WriteTransformation(rXShape, tools::Rectangle(Point(aPos.X, aPos.Y), Size(aSize.Width, aSize.Height)), nXmlNamespace,
            bFlipHWrite, bFlipVWrite, nOOXRotation, IsGroupShape( rXShape ));
}

static OUString lcl_GetTarget(const cpo::uno::Reference<css::frame::XModel>& xModel, std::u16string_view rURL)
{
    Reference<drawing::XDrawPagesSupplier> xDPS(xModel, uno::UNO_QUERY_THROW);
    Reference<drawing::XDrawPages> xDrawPages(xDPS->getDrawPages(), uno::UNO_SET_THROW);
    sal_uInt32 nPageCount = xDrawPages->getCount();
    OUString sTarget;

    for (sal_uInt32 i = 0; i < nPageCount; ++i)
    {
        Reference<XDrawPage> xDrawPage = xDrawPages->getDrawPageByIndex(i);
        Reference<container::XNamed> xNamed(xDrawPage, UNO_QUERY);
        if (!xNamed)
            continue;
        OUString sSlideName = "#" + xNamed->getName();
        if (rURL == sSlideName)
        {
            sTarget = "slide" + OUString::number(i + 1) + ".xml";
            break;
        }
        else // If URL is linked to a shape, assign it's slide as target
        {
            Reference<XShapes> xShapes = xDrawPage;
            sal_uInt32 nShapes = xShapes->getCount();
            for (sal_uInt32 j = 0; j < nShapes; j++)
            {
                Reference<XShape> xShape = xShapes->getShapeByIndex(j);
                Reference<container::XNamed> xName(xShape, UNO_QUERY);
                if (!xName)
                    continue;
                OUString sShapeName = "#" + xName->getName();
                if (rURL == sShapeName)
                {
                    sTarget = "slide" + OUString::number(i + 1) + ".xml";
                    break;
                }
            }
        }
    }
    if (sTarget.isEmpty())
    {
        size_t nSplit = rURL.rfind(' ');
        if (nSplit != std::u16string_view::npos)
            sTarget = OUString::Concat("slide") + rURL.substr(nSplit + 1) + ".xml";
    }

    return sTarget;
}

namespace
{
/** Whether a shape stands in an area a page keeps for it, which is where a value the shape
    states none of its own is taken from the page behind it. */
bool isAreaOfAPage(const uno::Reference<beans::XPropertySet>& rxShapeProperties)
{
    uno::Reference<drawing::XShape> xShape(rxShapeProperties, uno::UNO_QUERY);
    return xShape.is() && xShape->getShapeType().startsWith("com.sun.star.presentation.");
}
}

void DrawingML::WriteRunProperties(const Reference<XPropertySet>& rRun, sal_Int32 nElement, WriteRunInput& rRunInput)
{
    Reference< XPropertySet > rXPropSet = rRun;
    Reference< XPropertyState > rXPropState( rRun, UNO_QUERY );
    // The Fontwork renderer draws every run with the character attributes of the shape; the
    // runs are written with them, so that Office shows what the engine draws.
    const bool bFontwork = IsFontworkShape(rRunInput.xShapePropSet);
    Reference<XPropertySet> xCharAttrSource = rRun;
    if (bFontwork)
        xCharAttrSource = rRunInput.xShapePropSet;
    OUString usLanguage;
    bool bComplex = (rRunInput.nScriptType ==  css::i18n::ScriptType::COMPLEX);
    const char* bold = "0";
    const char* italic = "0";
    const char* underline = nullptr;
    const char* strikeout = nullptr;
    const char* cap = nullptr;
    sal_Int32 nSize = 1800;
    sal_Int32 nCharEscapement = 0;
    sal_Int32 nCharKerning = 0;
    sal_Int32 nCharEscapementHeight = 0;

    if (nElement == XML_endParaRPr && rRunInput.bOverridingCharHeight)
    {
        nSize = rRunInput.nCharHeight;
    }
    else if (GetProperty(xCharAttrSource, u"CharHeight"_ustr))
    {
        nSize = basegfx::fround(100 * *o3tl::doAccess<float>(mAny));
        if ( nElement == XML_rPr || nElement == XML_defRPr )
        {
            rRunInput.bOverridingCharHeight = true;
            rRunInput.nCharHeight = nSize;
        }
    }

    if (GetProperty(xCharAttrSource, u"CharKerning"_ustr))
        nCharKerning = static_cast<sal_Int32>(*o3tl::doAccess<sal_Int16>(mAny));
    /**  While setting values in propertymap,
    *    CharKerning converted using GetTextSpacingPoint
    *    i.e set @ https://opengrok.libreoffice.org/xref/core/oox/source/drawingml/textcharacterproperties.cxx#129
    *    therefore to get original value CharKerning need to be convert.
    *    https://opengrok.libreoffice.org/xref/core/oox/source/drawingml/drawingmltypes.cxx#95
    **/
    nCharKerning = toTextSpacingPoint(nCharKerning);

    // the Fontwork renderer uses the Western weight and posture for every script
    if ((bComplex && !bFontwork && GetProperty(xCharAttrSource, u"CharWeightComplex"_ustr))
        || GetProperty(xCharAttrSource, u"CharWeight"_ustr))
    {
        if ( *o3tl::doAccess<float>(mAny) >= awt::FontWeight::SEMIBOLD )
            bold = "1";
    }

    if ((bComplex && !bFontwork && GetProperty(xCharAttrSource, u"CharPostureComplex"_ustr))
        || GetProperty(xCharAttrSource, u"CharPosture"_ustr))
        switch ( *o3tl::doAccess<awt::FontSlant>(mAny) )
        {
            case awt::FontSlant_OBLIQUE :
            case awt::FontSlant_ITALIC :
                italic = "1";
                break;
            default:
                break;
        }

    if (GetProperty(rXPropSet, u"CharUnderline"_ustr))
    {
        switch ( *o3tl::doAccess<sal_Int16>(mAny) )
        {
            case awt::FontUnderline::NONE :
                underline = "none";
                break;
            case awt::FontUnderline::SINGLE :
                underline = "sng";
                break;
            case awt::FontUnderline::DOUBLE :
                underline = "dbl";
                break;
            case awt::FontUnderline::DOTTED :
                underline = "dotted";
                break;
            case awt::FontUnderline::DASH :
                underline = "dash";
                break;
            case awt::FontUnderline::LONGDASH :
                underline = "dashLong";
                break;
            case awt::FontUnderline::DASHDOT :
                underline = "dotDash";
                break;
            case awt::FontUnderline::DASHDOTDOT :
                underline = "dotDotDash";
                break;
            case awt::FontUnderline::WAVE :
                underline = "wavy";
                break;
            case awt::FontUnderline::DOUBLEWAVE :
                underline = "wavyDbl";
                break;
            case awt::FontUnderline::BOLD :
                underline = "heavy";
                break;
            case awt::FontUnderline::BOLDDOTTED :
                underline = "dottedHeavy";
                break;
            case awt::FontUnderline::BOLDDASH :
                underline = "dashHeavy";
                break;
            case awt::FontUnderline::BOLDLONGDASH :
                underline = "dashLongHeavy";
                break;
            case awt::FontUnderline::BOLDDASHDOT :
                underline = "dotDashHeavy";
                break;
            case awt::FontUnderline::BOLDDASHDOTDOT :
                underline = "dotDotDashHeavy";
                break;
            case awt::FontUnderline::BOLDWAVE :
                underline = "wavyHeavy";
                break;
        }
    }

    if (GetProperty(rXPropSet, u"CharStrikeout"_ustr))
    {
        switch ( *o3tl::doAccess<sal_Int16>(mAny) )
        {
            case awt::FontStrikeout::NONE :
               strikeout = "noStrike";
               break;
            case awt::FontStrikeout::SINGLE :
            // LibO supports further values of character
            // strikeout, OOXML standard (20.1.10.78,
            // ST_TextStrikeType) however specifies only
            // 3 - single, double and none. Approximate
            // the remaining ones by single strike (better
            // some strike than none at all).
            // TODO: figure out how to do this better
            case awt::FontStrikeout::BOLD :
            case awt::FontStrikeout::SLASH :
            case awt::FontStrikeout::X :
               strikeout = "sngStrike";
               break;
            case awt::FontStrikeout::DOUBLE :
               strikeout = "dblStrike";
               break;
        }
    }

    // A run names the language of the script its own text is written in, and beside it one of
    // the two languages left. A language the program falls back to for a script of its own is
    // not one the document states, so the second name passes over such a language.
    OUString usAltLanguage;
    {
        const struct
        {
            sal_Int16 nScript;
            OUString aProperty;
        } aLanguages[]
            = { { css::i18n::ScriptType::LATIN, u"CharLocale"_ustr },
                { css::i18n::ScriptType::ASIAN, u"CharLocaleAsian"_ustr },
                { css::i18n::ScriptType::COMPLEX, u"CharLocaleComplex"_ustr } };
        const sal_Int16 nOwnScript
            = (rRunInput.nScriptType == css::i18n::ScriptType::ASIAN
               || rRunInput.nScriptType == css::i18n::ScriptType::COMPLEX)
                  ? rRunInput.nScriptType
                  : sal_Int16(css::i18n::ScriptType::LATIN);
        for (auto const& rLanguage : aLanguages)
        {
            if (!GetProperty(rXPropSet, rLanguage.aProperty))
                continue;
            css::lang::Locale aLocale;
            mAny >>= aLocale;
            const LanguageTag aLanguageTag(aLocale);
            if (aLanguageTag.isSystemLocale())
                continue;
            if (rLanguage.nScript == nOwnScript)
            {
                usLanguage = aLanguageTag.getBcp47MS();
                continue;
            }
            if (!usAltLanguage.isEmpty())
                continue;
            if (rLanguage.nScript != css::i18n::ScriptType::LATIN
                && aLanguageTag.getLanguageType()
                       == MsLangId::resolveSystemLanguageByScriptType(LANGUAGE_SYSTEM,
                                                                      rLanguage.nScript))
                continue;
            usAltLanguage = aLanguageTag.getBcp47MS();
        }
    }

    if (rRunInput.bCheckDirect && GetDirectProperty(rXPropSet, rXPropState, u"CharEscapement"_ustr))
        mAny >>= nCharEscapement;

    if (rRunInput.bCheckDirect && GetDirectProperty(rXPropSet, rXPropState, u"CharEscapementHeight"_ustr))
        mAny >>= nCharEscapementHeight;

    if (DFLT_ESC_AUTO_SUPER == nCharEscapement)
    {
        // Raised by the differences between the ascenders (ascent = baseline to top of highest letter).
        // The ascent is generally about 80% of the total font height.
        // That is why DFLT_ESC_PROP (58) leads to 33% (DFLT_ESC_SUPER)
        nCharEscapement = .8 * (100 - nCharEscapementHeight);
    }
    else if (DFLT_ESC_AUTO_SUB == nCharEscapement)
    {
        // Lowered by the differences between the descenders (descent = baseline to bottom of lowest letter).
        // The descent is generally about 20% of the total font height.
        // That is why DFLT_ESC_PROP (58) leads to 8% (DFLT_ESC_SUB)
        nCharEscapement = .2 * -(100 - nCharEscapementHeight);
    }

    if (nCharEscapement && nCharEscapementHeight)
    {
        // MSO uses default ~58% size
        nSize = basegfx::fround(nSize * nCharEscapementHeight / 100.0 / 0.58);
    }

    if (GetProperty(rXPropSet, u"CharCaseMap"_ustr))
    {
        switch ( *o3tl::doAccess<sal_Int16>(mAny) )
        {
            case CaseMap::UPPERCASE :
                cap = "all";
                break;
            case CaseMap::SMALLCAPS :
                cap = "small";
                break;
        }
    }

    assert(nSize >= 100 && "Minimum accepted value for fontsize(ST_TextFontSize) is 100");

    // The data model of a Diagram defines the language, also holds no paragraph properties; a
    // run of a text set by hand (custT) keeps the size given to it, the layout gives such a text
    // none
    if (isDiagramModelTextExport())
    {
        const bool bOwnSize(mbDiagramModelCustomText
                            && GetDirectProperty(rXPropSet, rXPropState, u"CharHeight"_ustr));
        mpFS->singleElementNS(
            XML_a, nElement, XML_lang,
            sax_fastparser::UseIf(usLanguage, !usLanguage.isEmpty()), XML_altLang,
            sax_fastparser::UseIf(usAltLanguage, !usAltLanguage.isEmpty()), XML_sz,
            sax_fastparser::UseIf(OString::number(nSize), bOwnSize));
        return;
    }

    mpFS->startElementNS( XML_a, nElement,
                          XML_lang, sax_fastparser::UseIf(usLanguage, !usLanguage.isEmpty()
                                                                         && !rRunInput.bIsLevelDefault),
                          XML_altLang, sax_fastparser::UseIf(usAltLanguage,
                                                             !usAltLanguage.isEmpty()
                                                                 && !rRunInput.bIsLevelDefault),
                          XML_sz, OString::number(nSize),
                          XML_b, bold,
                          XML_i, italic,
                          XML_u, underline,
                          XML_strike, strikeout,
                          XML_cap, cap,
                          // For Condensed character spacing spc value is negative.
                          XML_spc, sax_fastparser::UseIf(OString::number(nCharKerning), nCharKerning != 0),
                          XML_baseline, sax_fastparser::UseIf(OString::number(nCharEscapement*1000), nCharEscapement != 0) );

    // Fontwork-shapes in LO have text outline and fill from shape stroke and shape fill
    // PowerPoint has this as run properties
    if (bFontwork)
    {
        WriteOutline(rRunInput.xShapePropSet);
        // A run with a colour of its own, a directly set colour that differs from the solid fill
        // of the shape, keeps that colour, so that a WordArt coloured run by run in Office comes
        // back as it went.
        std::optional<sal_Int32> oOwnColor;
        if (mbFontworkRunColorsFollowShape)
            oOwnColor = FontworkHelpers::ownColorOfRun(rXPropSet, rRunInput.xShapePropSet);
        if (oOwnColor)
        {
            // WriteSolidFill() handles MAX_PERCENT as "no transparency".
            sal_Int32 nAlpha = MAX_PERCENT;
            if (rXPropSet->getPropertySetInfo()->hasPropertyByName(u"CharTransparence"_ustr))
            {
                sal_Int32 nTransparency = 0;
                rXPropSet->getPropertyValue(u"CharTransparence"_ustr) >>= nTransparency;
                nAlpha = MAX_PERCENT - (nTransparency * PER_PERCENT);
            }
            WriteSolidFill(::Color(ColorTransparency, *oOwnColor), nAlpha);
        }
        else
            WriteBlipOrNormalFill(rRunInput.xShapePropSet, u"Graphic"_ustr);
        WriteShapeEffects(rRunInput.xShapePropSet);
    }
    else
    {
        // mso doesn't like text color to be placed after typeface
        if (GetProperty(rXPropSet, u"CharColor"_ustr))
        {
            ::Color color( ColorTransparency, *o3tl::doAccess<sal_uInt32>(mAny) );
            SAL_INFO("oox.shape", "run color: " << sal_uInt32(color) << " auto: " << sal_uInt32(COL_AUTO));

            // WriteSolidFill() handles MAX_PERCENT as "no transparency".
            sal_Int32 nTransparency = MAX_PERCENT;
            if (rXPropSet->getPropertySetInfo()->hasPropertyByName(u"CharTransparence"_ustr))
            {
                rXPropSet->getPropertyValue(u"CharTransparence"_ustr) >>= nTransparency;
                // UNO scale is 0..100, OOXML scale is 0..100000; also UNO tracks transparency, OOXML
                // tracks opacity.
                nTransparency = MAX_PERCENT - (nTransparency * PER_PERCENT);
            }

            bool bContoured = false;
            if (GetProperty(rXPropSet, u"CharContoured"_ustr))
                bContoured = *o3tl::doAccess<bool>(mAny);

            // tdf#127696 If the CharContoured is true, then the text color is white and the outline color is the CharColor.
            if (bContoured)
            {
                mpFS->startElementNS(XML_a, XML_ln);
                if (color == COL_AUTO)
                {
                    mbIsBackgroundDark ? WriteSolidFill(COL_WHITE) : WriteSolidFill(COL_BLACK);
                }
                else
                {
                    color.SetAlpha(255);
                    if (!WriteSchemeColor(u"CharComplexColor"_ustr, rXPropSet, rRunInput.bUseTextSchemeColors))
                        WriteSolidFill(color, nTransparency);
                }
                mpFS->endElementNS(XML_a, XML_ln);

                WriteSolidFill(COL_WHITE);
            }
            // tdf#104219 In LibreOffice and MS Office, there are two types of colors:
            // Automatic and Fixed. OOXML is setting automatic color, by not providing color.
            else if( color != COL_AUTO )
            {
                color.SetAlpha(255);
                // TODO: special handle embossed/engraved
                if (!WriteSchemeColor(u"CharComplexColor"_ustr, rXPropSet, rRunInput.bUseTextSchemeColors))
                {
                    WriteSolidFill(color, nTransparency);
                }
            }
            // An automatic colour is the colour the shape holding the text asks for. The
            // shapes that take a level of a list style each ask for their own, and a line
            // break shows no text at all, so both of those leave the colour for the reader.
            // An area of a layout takes its colour from the master behind it, and giving it one
            // of its own cuts the slides in front of it off from that master. A master has
            // nothing behind it and a slide nothing in front of it, so both state the colour
            // they resolved, which is the only one a reader of this format can show.
            else if (GetDocumentType() == DOCUMENT_PPTX && !rRunInput.bIsLevelDefault
                     && !rRunInput.bIsLineBreak
                     && !(mbWritingALayoutPart && isAreaOfAPage(rRunInput.xShapePropSet)))
            {
                // Resolve COL_AUTO for PPTX since MS Powerpoint doesn't have automatic colors.
                bool bIsTextBackgroundDark = mbIsBackgroundDark;
                if (rRunInput.xShapePropSet.is() && GetProperty(rRunInput.xShapePropSet, u"FillStyle"_ustr)
                    && mAny.get<FillStyle>() != FillStyle_NONE
                    && GetProperty(rRunInput.xShapePropSet, u"FillColor"_ustr))
                {
                    ::Color aShapeFillColor(ColorTransparency, mAny.get<sal_uInt32>());
                    bIsTextBackgroundDark = aShapeFillColor.IsDark();
                }

                if (bIsTextBackgroundDark)
                    WriteSolidFill(COL_WHITE);
                else
                    WriteSolidFill(COL_BLACK);
            }

            if (rRunInput.xShapePropSet.is() && GetDocumentType() != DOCUMENT_DOCX)
            {
                mpFS->mark(Tag_TextEffects);
                bool bTextGlowWritten = WriteTextGlowEffect(rRunInput.xShapePropSet);
                bool bTextShadowWritten = WriteTextShadowEffect(rXPropSet);
                if (bTextGlowWritten || bTextShadowWritten)
                {
                    mpFS->mark(Tag_TextEffects);
                    mpFS->startElementNS(XML_a, XML_effectLst);
                    mpFS->mergeTopMarks(Tag_TextEffects, sax_fastparser::MergeMarks::PREPEND);
                    mpFS->endElementNS(XML_a, XML_effectLst);
                }
                mpFS->mergeTopMarks(Tag_TextEffects, sax_fastparser::MergeMarks::APPEND);
            }
        }
    }

    // tdf#128096, exporting XML_highlight to docx already works fine,
    // so make sure this code is only run when exporting to pptx, just in case
    if (GetDocumentType() == DOCUMENT_PPTX)
    {
        if (GetProperty(rXPropSet, u"CharBackColor"_ustr))
        {
            ::Color color(ColorTransparency, *o3tl::doAccess<sal_uInt32>(mAny));
            if( color != COL_AUTO )
            {
                mpFS->startElementNS(XML_a, XML_highlight);
                WriteColor( color );
                mpFS->endElementNS( XML_a, XML_highlight );
            }
        }
    }

    if (underline
        && (GetProperty(rXPropSet, u"CharUnderlineColor"_ustr)))
    {
        ::Color color(ColorTransparency, *o3tl::doAccess<sal_uInt32>(mAny));
        // if color is automatic, then we shouldn't write information about color but to take color from character
        if( color != COL_AUTO )
        {
            mpFS->startElementNS(XML_a, XML_uFill);
            if (!WriteSchemeColor(u"CharUnderlineComplexColor"_ustr, rXPropSet,
                                  rRunInput.bUseTextSchemeColors))
                WriteSolidFill( color );
            mpFS->endElementNS( XML_a, XML_uFill );
        }
        else
        {
            mpFS->singleElementNS(XML_a, XML_uFillTx);
        }
    }

    if (GetProperty(xCharAttrSource, u"CharFontName"_ustr))
    {
        OUString usTypeface;
        mAny >>= usTypeface;
        WriteFontElement(XML_latin, usTypeface, rXPropSet, u"CharFontPitch"_ustr,
                         u"CharFontFamily"_ustr);
    }

    // A text holds an eastern and a complex font of its own beside the western one, and the
    // format states each of the three in its own element. The eastern and the complex font of
    // a Fontwork are the shape's as well.
    if (bFontwork ? GetProperty(xCharAttrSource, u"CharFontNameAsian"_ustr)
                  : (rRunInput.bCheckDirect
                     && GetDirectProperty(rXPropSet, rXPropState, u"CharFontNameAsian"_ustr)))
    {
        OUString usTypeface;
        mAny >>= usTypeface;
        WriteFontElement(XML_ea, usTypeface, rXPropSet, u"CharFontPitchAsian"_ustr,
                         u"CharFontFamilyAsian"_ustr);
    }

    if (bFontwork ? GetProperty(xCharAttrSource, u"CharFontNameComplex"_ustr)
                  : (rRunInput.bCheckDirect
                     && GetDirectProperty(rXPropSet, rXPropState, u"CharFontNameComplex"_ustr)))
    {
        OUString usTypeface;
        mAny >>= usTypeface;
        WriteFontElement(XML_cs, usTypeface, rXPropSet, u"CharFontPitchComplex"_ustr,
                         u"CharFontFamilyComplex"_ustr);
    }

    if (rRunInput.bIsField)
    {
        Reference< XTextField > rXTextField;
        if (GetProperty(rXPropSet, u"TextField"_ustr))
            mAny >>= rXTextField;
        if( rXTextField.is() )
            rXPropSet.set( rXTextField, UNO_QUERY );
    }

    // field properties starts here
    if (GetProperty(rXPropSet, u"URL"_ustr))
    {
        OUString sURL;

        mAny >>= sURL;
        if (!sURL.isEmpty())
        {
            // The tooltip is the Title; the Name serves older documents
            OUString sTooltip;
            if (GetProperty(rXPropSet, u"Title"_ustr))
                mAny >>= sTooltip;
            if (sTooltip.isEmpty() && GetProperty(rXPropSet, u"Name"_ustr))
                mAny >>= sTooltip;
            const auto oTooltip = sax_fastparser::UseIf(sTooltip, !sTooltip.isEmpty());

            if (!sURL.match("#action?jump="))
            {
                bool bExtURL = URLTransformer().isExternalURL(sURL);
                sURL = bExtURL ? sURL : lcl_GetTarget(GetFB()->getModel(), sURL);

                OUString sRelId;
                if (!sURL.isEmpty())
                {
                    sRelId
                        = mpFB->addRelation(mpFS->getOutputStream(),
                                            bExtURL ? oox::getRelationship(Relationship::HYPERLINK)
                                                    : oox::getRelationship(Relationship::SLIDE),
                                            sURL, bExtURL);
                }
                if (bExtURL)
                {
                    if (isDiagaramExport())
                        mpFS->startElementNS(XML_a, XML_hlinkClick, FSNS(XML_xmlns, XML_r), mpFB->getNamespaceURL(OOX_NS(officeRel)), FSNS(XML_r, XML_id), sRelId, XML_tooltip, oTooltip);
                    else
                        mpFS->startElementNS(XML_a, XML_hlinkClick, FSNS(XML_r, XML_id), sRelId, XML_tooltip, oTooltip);
                }
                else
                {
                    mpFS->startElementNS(
                        XML_a, XML_hlinkClick, FSNS(XML_r, XML_id), sRelId, XML_action,
                        sURL.isEmpty() ? "ppaction://noaction" : "ppaction://hlinksldjump",
                        XML_tooltip, oTooltip);
                }
            }
            else
            {
                sal_Int32 nIndex = sURL.indexOf('=');
                std::u16string_view aDestination(sURL.subView(nIndex + 1));
                mpFS->startElementNS(XML_a, XML_hlinkClick, FSNS(XML_r, XML_id), "", XML_action,
                                     OUString::Concat("ppaction://hlinkshowjump?jump=") + aDestination,
                                     XML_tooltip, oTooltip);
            }
            if (linkKeepsTheColourOfItsText(rRun))
                writeLinkColourExtension(mpFS);
            mpFS->endElementNS(XML_a, XML_hlinkClick);
        }
    }
    mpFS->endElementNS( XML_a, nElement );
}

OUString DrawingML::GetFieldType( const cpo::uno::Reference< css::text::XTextRange >& rRun, bool& bIsURLField )
{
    Reference< XPropertySet > rXPropSet( rRun, UNO_QUERY );
    OUString aPortionType, aFieldType;

    if (GetProperty(rXPropSet, u"TextPortionType"_ustr))
    {
        aPortionType = *o3tl::doAccess<OUString>(mAny);
        SAL_INFO("oox.shape", "portion type: " << aPortionType);
    }

    if( aPortionType == "TextField" )
    {
        Reference< XTextField > rXTextField;
        if (GetProperty(rXPropSet, u"TextField"_ustr))
            mAny >>= rXTextField;
        if( rXTextField.is() )
        {
            rXPropSet.set( rXTextField, UNO_QUERY );
            if( rXPropSet.is() )
            {
                OUString aFieldKind( rXTextField->getPresentation( true ) );
                SAL_INFO("oox.shape", "field kind: " << aFieldKind);
                if( aFieldKind == "Page" )
                {
                    aFieldType = u"slidenum"_ustr;
                }
                else if( aFieldKind == "Pages" )
                {
                    aFieldType = u"slidecount"_ustr;
                }
                else if( aFieldKind == "PageName" )
                {
                    aFieldType = u"slidename"_ustr;
                }
                else if( aFieldKind == "URL" )
                {
                    bIsURLField = true;
                    if (GetProperty(rXPropSet, u"Representation"_ustr))
                        mAny >>= aFieldType;

                }
                else if(aFieldKind == "Date")
                {
                    sal_Int32 nNumFmt = -1;
                    rXPropSet->getPropertyValue(UNO_TC_PROP_NUMFORMAT) >>= nNumFmt;
                    aFieldType = GetDatetimeTypeFromDate(static_cast<SvxDateFormat>(nNumFmt));
                }
                else if(aFieldKind == "DateTime")
                {
                    // The date/time field of a header/footer area carries no format of its own -
                    // the page holds it - and "datetime" seems a perfect fit (see MS-OI29500).
                    aFieldType = u"datetime"_ustr;
                }
                else if(aFieldKind == "ExtTime")
                {
                    sal_Int32 nNumFmt = -1;
                    rXPropSet->getPropertyValue(UNO_TC_PROP_NUMFORMAT) >>= nNumFmt;
                    aFieldType = GetDatetimeTypeFromTime(static_cast<SvxTimeFormat>(nNumFmt));
                }
                else if(aFieldKind == "ExtFile")
                {
                    sal_Int32 nNumFmt = -1;
                    rXPropSet->getPropertyValue(UNO_TC_PROP_FILE_FORMAT) >>= nNumFmt;
                    switch(nNumFmt)
                    {
                        case 0: aFieldType = u"file"_ustr; // Path/File name
                                break;
                        case 1: aFieldType = u"file1"_ustr; // Path
                                break;
                        case 2: aFieldType = u"file2"_ustr; // File name without extension
                                break;
                        case 3: aFieldType = u"file3"_ustr; // File name with extension
                    }
                }
                else if(aFieldKind == "Author")
                {
                    aFieldType = u"author"_ustr;
                }
            }
        }
    }
    return aFieldType;
}

OUString DrawingML::GetDatetimeTypeFromDate(SvxDateFormat eDate)
{
    return GetDatetimeTypeFromDateTime(eDate, SvxTimeFormat::AppDefault);
}

OUString DrawingML::GetDatetimeTypeFromTime(SvxTimeFormat eTime)
{
    return GetDatetimeTypeFromDateTime(SvxDateFormat::AppDefault, eTime);
}

OUString DrawingML::GetDatetimeTypeFromDateTime(SvxDateFormat eDate, SvxTimeFormat eTime)
{
    OUString aDateField;
    switch (eDate)
    {
        case SvxDateFormat::StdSmall:
        case SvxDateFormat::A:
            aDateField = u"datetime"_ustr;
            break;
        case SvxDateFormat::B:
            aDateField = u"datetime1"_ustr; // 13/02/1996
            break;
        case SvxDateFormat::C:
            aDateField = u"datetime5"_ustr;
            break;
        case SvxDateFormat::D:
            aDateField = u"datetime3"_ustr; // 13 February 1996
            break;
        case SvxDateFormat::StdBig:
        case SvxDateFormat::E:
        case SvxDateFormat::F:
            aDateField = u"datetime2"_ustr;
            break;
        default:
            break;
    }

    OUString aTimeField;
    switch (eTime)
    {
        case SvxTimeFormat::Standard:
        case SvxTimeFormat::HH24_MM_SS:
        case SvxTimeFormat::HH24_MM_SS_00:
            aTimeField = u"datetime11"_ustr; // 13:49:38
            break;
        case SvxTimeFormat::HH24_MM:
            aTimeField = u"datetime10"_ustr; // 13:49
            break;
        case SvxTimeFormat::HH12_MM:
        case SvxTimeFormat::HH12_MM_AMPM:
            aTimeField = u"datetime12"_ustr; // 01:49 PM
            break;
        case SvxTimeFormat::HH12_MM_SS:
        case SvxTimeFormat::HH12_MM_SS_AMPM:
        case SvxTimeFormat::HH12_MM_SS_00:
        case SvxTimeFormat::HH12_MM_SS_00_AMPM:
            aTimeField = u"datetime13"_ustr; // 01:49:38 PM
            break;
        default:
            break;
    }

    if (!aDateField.isEmpty() && aTimeField.isEmpty())
        return aDateField;
    else if (!aTimeField.isEmpty() && aDateField.isEmpty())
        return aTimeField;
    else if (!aDateField.isEmpty() && !aTimeField.isEmpty())
    {
        if (aTimeField == "datetime11" || aTimeField == "datetime13")
            // only datetime format that has Date and HH:MM:SS
            return u"datetime9"_ustr; // dd/mm/yyyy H:MM:SS
        else
            // only datetime format that has Date and HH:MM
            return u"datetime8"_ustr; // dd/mm/yyyy H:MM
    }
    else
        return u""_ustr;
}

void DrawingML::WriteRun( const Reference< XTextRange >& rRun,
                          bool& rbOverridingCharHeight, sal_Int32& rnCharHeight,
                          const cpo::uno::Reference< css::beans::XPropertySet >& rXShapePropSet,
                          bool bParagraphHasNoText)
{
    Reference< XPropertySet > rXPropSet( rRun, UNO_QUERY );
    sal_Int16 nLevel = -1;
    if (GetProperty(rXPropSet, u"NumberingLevel"_ustr))
        mAny >>= nLevel;

    bool bNumberingIsNumber = true;
    if (GetProperty(rXPropSet, u"NumberingIsNumber"_ustr))
        mAny >>= bNumberingIsNumber;

    float nFontSize = -1;
    if (GetProperty(rXPropSet, u"CharHeight"_ustr))
        mAny >>= nFontSize;

    bool bIsURLField = false;
    OUString sFieldType = GetFieldType( rRun, bIsURLField );
    bool bWriteField  = !( sFieldType.isEmpty() || bIsURLField );

    OUString sText = rRun->getString();

    // A bullet is shown beside a paragraph that has text. A bulleted paragraph that has none
    // states a space, so that the bullet is shown and the line keeps its place in the list.
    if (nLevel != -1 && bNumberingIsNumber && bParagraphHasNoText && sText.isEmpty())
        sText = u" "_ustr;

    // A run that stands for a hyperlink shows the words it was given, and the text of the run
    // is those words, so the two agree wherever the run shows anything at all.
    if (bIsURLField && !sText.isEmpty())
        sText = sFieldType;

    // A field is written for the kind of field it is, and what it says is worked out again on
    // every load. A field that says nothing at the moment is still a field, so it is written.
    if (sText.isEmpty() && !bWriteField)
    {
        Reference< XPropertySet > xPropSet( rRun, UNO_QUERY );

        try
        {
            if( !xPropSet.is() || !( xPropSet->getPropertyValue( u"PlaceholderText"_ustr ) >>= sText ) )
                return;
            if( sText.isEmpty() )
                return;
        }
        catch (const cpo::uno::Exception &)
        {
            return;
        }
    }

    if (sText == "\n")
    {
        // A line break carries the look of the text it breaks, down to how tall the blank line
        // it makes is, so it is written with the same properties as any other run.
        if ((GetDocumentType() == DOCUMENT_PPTX) && (nFontSize != -1))
        {
            mpFS->startElementNS(XML_a, XML_br);

            WriteRunInput aInput;
            aInput.bCheckDirect = true;
            aInput.bIsLineBreak = true;
            aInput.nScriptType = GetScriptType(sText);
            aInput.xShapePropSet = rXShapePropSet;
            aInput.bOverridingCharHeight = rbOverridingCharHeight;
            aInput.nCharHeight = rnCharHeight;
            WriteRunProperties(rXPropSet, XML_rPr, aInput);
            rbOverridingCharHeight = aInput.bOverridingCharHeight;
            rnCharHeight = aInput.nCharHeight;

            mpFS->endElementNS(XML_a, XML_br);
        }
        else
            mpFS->singleElementNS(XML_a, XML_br);
    }
    else
    {
        if( bWriteField )
        {
            OString sUUID(comphelper::xml::generateGUIDString());
            mpFS->startElementNS( XML_a, XML_fld,
                                  XML_id, sUUID.getStr(),
                                  XML_type, sFieldType );
        }
        else
        {
            mpFS->startElementNS(XML_a, XML_r);
        }

        Reference< XPropertySet > xPropSet( rRun, uno::UNO_QUERY );

        WriteRunInput aInput;
        aInput.bIsField = bIsURLField;
        aInput.bCheckDirect = true;
        aInput.nScriptType = GetScriptType(sText);
        aInput.xShapePropSet = rXShapePropSet;
        aInput.bOverridingCharHeight = rbOverridingCharHeight;
        aInput.nCharHeight = rnCharHeight;
        WriteRunProperties(xPropSet, XML_rPr, aInput);
        rbOverridingCharHeight = aInput.bOverridingCharHeight;
        rnCharHeight = aInput.nCharHeight;

        mpFS->startElementNS(XML_a, XML_t);
        mpFS->writeEscaped( sText );
        mpFS->endElementNS( XML_a, XML_t );

        if( bWriteField )
            mpFS->endElementNS( XML_a, XML_fld );
        else
            mpFS->endElementNS( XML_a, XML_r );
    }
}

static OUString GetAutoNumType(SvxNumType nNumberingType, bool bSDot, bool bPBehind, bool bPBoth)
{
    OUString sPrefixSuffix;

    if (bPBoth)
        sPrefixSuffix = u"ParenBoth"_ustr;
    else if (bPBehind)
        sPrefixSuffix = u"ParenR"_ustr;
    else if (bSDot)
        sPrefixSuffix = u"Period"_ustr;

    // For some of these, there is no corresponding valid value, so we use val+"Period"
    switch( nNumberingType )
    {
        case SVX_NUM_CHARS_UPPER_LETTER_N :
        case SVX_NUM_CHARS_UPPER_LETTER :
            if (sPrefixSuffix.isEmpty())
                return u"alphaUcPeriod"_ustr;
            else
                return "alphaUc" + sPrefixSuffix;

        case SVX_NUM_CHARS_LOWER_LETTER_N :
        case SVX_NUM_CHARS_LOWER_LETTER :
            if (sPrefixSuffix.isEmpty())
                return u"alphaLcPeriod"_ustr;
            else
                return "alphaLc" + sPrefixSuffix;

        case SVX_NUM_ROMAN_UPPER :
            if (sPrefixSuffix.isEmpty())
                return u"romanUcPeriod"_ustr;
            else
                return "romanUc" + sPrefixSuffix;

        case SVX_NUM_ROMAN_LOWER :
            if (sPrefixSuffix.isEmpty())
                return u"romanLcPeriod"_ustr;
            else
                return "romanLc" + sPrefixSuffix;

        case SVX_NUM_ARABIC :
        {
            if (sPrefixSuffix.isEmpty())
                return u"arabicPlain"_ustr;
            else
                return "arabic" + sPrefixSuffix;
        }
        default:
            break;
    }

    return OUString();
}

bool DrawingML::WriteParagraphNumbering(const Reference< XPropertySet >& rXPropSet, float fFirstCharHeight, sal_Int16 nLevel,
                                       bool bAutoColorIsTextColor )
{
    if (nLevel < 0 || !GetProperty(rXPropSet, u"NumberingRules"_ustr))
        return false;

    Reference< XIndexAccess > rXIndexAccess;

    if (!(mAny >>= rXIndexAccess) || nLevel >= rXIndexAccess->getCount())
        return false;

    SAL_INFO("oox.shape", "numbering rules");

    Sequence<PropertyValue> aPropertySequence;
    rXIndexAccess->getByIndex(nLevel) >>= aPropertySequence;

    if (!aPropertySequence.hasElements())
        return false;

    SvxNumType nNumberingType = SVX_NUM_NUMBER_NONE;
    bool bSDot = false;
    bool bPBehind = false;
    bool bPBoth = false;
    sal_Unicode aBulletChar = 0x2022; // a bullet
    awt::FontDescriptor aFontDesc;
    bool bHasFontDesc = false;
    uno::Reference<graphic::XGraphic> xGraphic;
    sal_Int16 nBulletRelSize = 0;
    sal_Int16 nStartWith = 1;
    ::Color nBulletColor;
    bool bHasBulletColor = false;
    awt::Size aGraphicSize;

    for (const PropertyValue& rPropValue : aPropertySequence)
    {
        OUString aPropName( rPropValue.Name );
        SAL_INFO("oox.shape", "pro name: " << aPropName);
        if ( aPropName == "NumberingType" )
        {
            nNumberingType = static_cast<SvxNumType>(*o3tl::doAccess<sal_Int16>(rPropValue.Value));
        }
        else if ( aPropName == "Prefix" )
        {
            // A number that opens with a parenthesis closes with one as well, which the suffix
            // states again.
            if( *o3tl::doAccess<OUString>(rPropValue.Value) == "(")
                bPBoth = true;
        }
        else if ( aPropName == "Suffix" )
        {
            auto s = o3tl::doAccess<OUString>(rPropValue.Value);
            if( *s == ".")
                bSDot = true;
            else if( *s == ")")
                bPBehind = true;
        }
        else if(aPropName == "BulletColor")
        {
            nBulletColor = ::Color(ColorTransparency, *o3tl::doAccess<sal_uInt32>(rPropValue.Value));
            bHasBulletColor = true;
        }
        else if ( aPropName == "BulletChar" )
        {
            aBulletChar = (*o3tl::doAccess<OUString>(rPropValue.Value))[ 0 ];
        }
        else if ( aPropName == "BulletFont" )
        {
            aFontDesc = *o3tl::doAccess<awt::FontDescriptor>(rPropValue.Value);
            bHasFontDesc = true;

            // Our numbullet dialog has set the wrong textencoding for our "StarSymbol" font,
            // instead of a Unicode encoding the encoding RTL_TEXTENCODING_SYMBOL was used.
            // Because there might exist a lot of damaged documents I added this two lines
            // which fixes the bullet problem for the export.
            if ( aFontDesc.Name.equalsIgnoreAsciiCase("StarSymbol") )
                aFontDesc.CharSet = RTL_TEXTENCODING_MS_1252;

        }
        else if ( aPropName == "BulletRelSize" )
        {
            nBulletRelSize = *o3tl::doAccess<sal_Int16>(rPropValue.Value);
        }
        else if ( aPropName == "StartWith" )
        {
            nStartWith = *o3tl::doAccess<sal_Int16>(rPropValue.Value);
        }
        else if (aPropName == "GraphicBitmap")
        {
            auto xBitmap = rPropValue.Value.get<uno::Reference<awt::XBitmap>>();
            xGraphic.set(xBitmap, uno::UNO_QUERY);
        }
        else if ( aPropName == "GraphicSize" )
        {
            aGraphicSize = *o3tl::doAccess<awt::Size>(rPropValue.Value);
            SAL_INFO("oox.shape", "graphic size: " << aGraphicSize.Width << "x" << aGraphicSize.Height);
        }
    }

    if (nNumberingType == SVX_NUM_NUMBER_NONE)
        return false;

    // A level states what its bullet is, and carries a picture beside that. The picture is the
    // bullet only where the level says so, because a level that counts its lines keeps a picture
    // of the level it was made from.
    Graphic aGraphic(xGraphic);
    if (nNumberingType == SVX_NUM_BITMAP && xGraphic.is() && aGraphic.GetType() != GraphicType::NONE
        // A picture without a size gives no size to the bullet, which then becomes a character:
        && aGraphicSize.Width > 0 && aGraphicSize.Height > 0)
    {
        tools::Long nFirstCharHeightMm = TransformMetric(fFirstCharHeight * 100.f, FieldUnit::POINT, FieldUnit::MM);
        float fBulletSizeRel = aGraphicSize.Height / static_cast<float>(nFirstCharHeightMm) / OOX_BULLET_LIST_SCALE_FACTOR;

        OUString sRelationId;

        if (fBulletSizeRel < 1.0f)
        {
            // Add padding to get the bullet point centered in PPT
            Size aDestSize(64, 64);
            float fBulletSizeRelX = fBulletSizeRel / aGraphicSize.Height * aGraphicSize.Width;
            tools::Long nPaddingX = std::max<tools::Long>(0, std::lround((aDestSize.Width() - fBulletSizeRelX * aDestSize.Width()) / 2.f));
            tools::Long nPaddingY = std::lround((aDestSize.Height() - fBulletSizeRel * aDestSize.Height()) / 2.f);
            tools::Rectangle aDestRect(nPaddingX, nPaddingY, aDestSize.Width() - nPaddingX, aDestSize.Height() - nPaddingY);

            Bitmap aSourceBitmap(aGraphic.GetBitmap());
            aSourceBitmap.Scale(aDestRect.GetSize());
            tools::Rectangle aSourceRect(Point(0, 0), aDestRect.GetSize());
            Bitmap aDestBitmap(aDestSize, vcl::PixelFormat::N32_BPP);
            aDestBitmap.CopyPixel(aDestRect, aSourceRect, aSourceBitmap);
            Graphic aDestGraphic(aDestBitmap);
            sRelationId = writeGraphicToStorage(aDestGraphic);
            fBulletSizeRel = 1.0f;
        }
        else
        {
            sRelationId = writeGraphicToStorage(aGraphic);
        }

        mpFS->singleElementNS( XML_a, XML_buSzPct,
                               XML_val, OString::number(std::min<sal_Int32>(std::lround(100000.f * fBulletSizeRel), 400000)));
        mpFS->startElementNS(XML_a, XML_buBlip);
        mpFS->singleElementNS(XML_a, XML_blip, FSNS(XML_r, XML_embed), sRelationId);
        mpFS->endElementNS( XML_a, XML_buBlip );
    }
    else
    {
        if (bAutoColorIsTextColor && (!bHasBulletColor || nBulletColor == COL_AUTO))
            mpFS->singleElementNS(XML_a, XML_buClrTx);
        else if(bHasBulletColor)
        {
               if (nBulletColor == COL_AUTO )
               {
                   nBulletColor = ::Color(ColorTransparency, mbIsBackgroundDark ? 0xffffff : 0x000000);
               }
               mpFS->startElementNS(XML_a, XML_buClr);
               WriteColor( nBulletColor );
               mpFS->endElementNS( XML_a, XML_buClr );
        }

        if( nBulletRelSize && nBulletRelSize != 100 )
            mpFS->singleElementNS( XML_a, XML_buSzPct,
                                   XML_val, OString::number(std::clamp<sal_Int32>(1000*nBulletRelSize, 25000, 400000)));
        if( bHasFontDesc )
        {
            if ( SVX_NUM_CHAR_SPECIAL == nNumberingType )
                aBulletChar = SubstituteBullet( aBulletChar, aFontDesc );
            mpFS->singleElementNS( XML_a, XML_buFont,
                                   XML_typeface, aFontDesc.Name,
                                   XML_charset, sax_fastparser::UseIf("2", aFontDesc.CharSet == awt::CharSet::SYMBOL));
        }

        OUString aAutoNumType = GetAutoNumType( nNumberingType, bSDot, bPBehind, bPBoth );

        if (!aAutoNumType.isEmpty())
        {
            mpFS->singleElementNS(XML_a, XML_buAutoNum,
                                  XML_type, aAutoNumType,
                                  XML_startAt, sax_fastparser::UseIf(OString::number(nStartWith), nStartWith > 1));
        }
        else
        {
            mpFS->singleElementNS(XML_a, XML_buChar, XML_char, OUString(aBulletChar));
        }
    }
    return true;
}

void DrawingML::WriteParagraphNumberingExtension(const Reference<XPropertySet>& rXPropSet,
                                                 sal_Int16 nLevel, bool bIsMasterLevel)
{
    // The first level shows one number and nothing else, because it has no parent level, so
    // there is nothing for the extension to say about it.
    if (nLevel <= 0)
        return;

    // The count belongs with a number, so only a level whose number shows writes it.
    bool bIsNumber = true;
    if (GetProperty(rXPropSet, u"NumberingIsNumber"_ustr))
        mAny >>= bIsNumber;
    if (!bIsNumber)
        return;

    if (!GetProperty(rXPropSet, u"NumberingRules"_ustr))
        return;

    Reference<XIndexAccess> xRules;
    if (!(mAny >>= xRules) || nLevel >= xRules->getCount())
        return;

    Sequence<PropertyValue> aLevel;
    if (!(xRules->getByIndex(nLevel) >>= aLevel))
        return;

    sal_Int16 nParentNumbering = 1;
    SvxNumType nNumberingType = SVX_NUM_NUMBER_NONE;
    for (const PropertyValue& rProperty : aLevel)
    {
        if (rProperty.Name == "ParentNumbering")
            rProperty.Value >>= nParentNumbering;
        else if (rProperty.Name == "NumberingType")
        {
            sal_Int16 nType = 0;
            if (rProperty.Value >>= nType)
                nNumberingType = static_cast<SvxNumType>(nType);
        }
    }

    // A character bullet or a picture bullet writes no number, so there is nothing to count.
    // A master level that shows one number is left out too, because that is how a reader takes
    // a level with no extension. Everywhere else the count is written even when it is one, so
    // that it overrides the count of the level it stands on.
    if (nParentNumbering < 1 || (bIsMasterLevel && nParentNumbering == 1)
        || GetAutoNumType(nNumberingType, false, false, false).isEmpty())
        return;

    const OUString sCoextNamespace = mpFB->getNamespaceURL(OOX_NS(coext));
    mpFS->startElementNS(XML_a, XML_extLst);
    mpFS->startElementNS(XML_a, XML_ext, XML_uri, sCoextNamespace);
    mpFS->singleElement(FSNS(XML_coext, XML_displayLevels), FSNS(XML_xmlns, XML_coext),
                        sCoextNamespace, XML_val, OString::number(nParentNumbering));
    mpFS->endElementNS(XML_a, XML_ext);
    mpFS->endElementNS(XML_a, XML_extLst);
}

void DrawingML::WriteParagraphTabStops(const Reference<XPropertySet>& rXPropSet)
{
    cpo::uno::Sequence<css::style::TabStop> aTabStops;
    if (GetProperty(rXPropSet, u"ParaTabStops"_ustr))
        aTabStops = *o3tl::doAccess<cpo::uno::Sequence<css::style::TabStop>>(mAny);

    if (aTabStops.getLength() > 0)
        mpFS->startElementNS(XML_a, XML_tabLst);

    const sal_uInt8 MAX_TAB_STOPS = 32;
    for (sal_uInt8 i = 0; i < aTabStops.getLength() && i < MAX_TAB_STOPS; i++)
    {
        const css::style::TabStop& rTabStop = aTabStops[i];
        OString sPosition = OString::number(GetPointFromCoordinate(rTabStop.Position));
        OString sAlignment;
        switch (rTabStop.Alignment)
        {
            case css::style::TabAlign_DECIMAL:
                sAlignment = "dec"_ostr;
                break;
            case css::style::TabAlign_RIGHT:
                sAlignment = "r"_ostr;
                break;
            case css::style::TabAlign_CENTER:
                sAlignment = "ctr"_ostr;
                break;
            case css::style::TabAlign_LEFT:
            default:
                sAlignment = "l"_ostr;
        }
        mpFS->singleElementNS(XML_a, XML_tab, XML_pos, sPosition, XML_algn, sAlignment);
    }
    if (aTabStops.getLength() > 0)
        mpFS->endElementNS(XML_a, XML_tabLst);
}

bool DrawingML::IsGroupShape( const Reference< XShape >& rXShape )
{
    bool bRet = false;
    if ( rXShape.is() )
    {
        uno::Reference<lang::XServiceInfo> xServiceInfo(rXShape, uno::UNO_QUERY_THROW);
        bRet = xServiceInfo->supportsService(u"com.sun.star.drawing.GroupShape"_ustr);
    }
    return bRet;
}

sal_Int32 DrawingML::getBulletMarginIndentation (const Reference< XPropertySet >& rXPropSet,sal_Int16 nLevel, std::u16string_view propName)
{
    if (nLevel < 0 || !GetProperty(rXPropSet, u"NumberingRules"_ustr))
        return 0;

    Reference< XIndexAccess > rXIndexAccess;

    if (!(mAny >>= rXIndexAccess) || nLevel >= rXIndexAccess->getCount())
        return 0;

    SAL_INFO("oox.shape", "numbering rules");

    Sequence<PropertyValue> aPropertySequence;
    rXIndexAccess->getByIndex(nLevel) >>= aPropertySequence;

    if (!aPropertySequence.hasElements())
        return 0;

    for (const PropertyValue& rPropValue : aPropertySequence)
    {
        OUString aPropName( rPropValue.Name );
        SAL_INFO("oox.shape", "pro name: " << aPropName);
        if ( aPropName == propName )
            return *o3tl::doAccess<sal_Int32>(rPropValue.Value);
    }

    return 0;
}

const char* DrawingML::GetAlignment( style::ParagraphAdjust nAlignment, bool bPlaceHolder )
{
    const char* sAlignment = nullptr;

    switch( nAlignment )
    {
        case style::ParagraphAdjust_CENTER:
            sAlignment = "ctr";
            break;
        case style::ParagraphAdjust_RIGHT:
        case style::ParagraphAdjust_END:
            sAlignment = "r";
            break;
        case style::ParagraphAdjust_BLOCK:
            sAlignment = "just";
            break;
        case style::ParagraphAdjust_STRETCH:
            sAlignment = "dist";
            break;
        case style::ParagraphAdjust_LEFT:
        case style::ParagraphAdjust_START:
            if (bPlaceHolder) // in case of PPTX placeholder objects, "l" is necessary for MSO
                sAlignment = "l";
            break;
        default:
            ;
    }

    return sAlignment;
}

void DrawingML::WriteLinespacing(const LineSpacing& rSpacing, float fFirstCharHeight)
{
    if( rSpacing.Mode == LineSpacingMode::PROP )
    {
        mpFS->singleElementNS( XML_a, XML_spcPct,
                               XML_val, OString::number(static_cast<sal_Int32>(rSpacing.Height)*1000));
    }
    else if (rSpacing.Mode == LineSpacingMode::MINIMUM
             && fFirstCharHeight > o3tl::convert(rSpacing.Height, o3tl::Length::mm100, o3tl::Length::pt))
    {
        // 100% proportional line spacing = single line spacing
        mpFS->singleElementNS(XML_a, XML_spcPct, XML_val,
                              OString::number(static_cast<sal_Int32>(100000)));
    }
    else
    {
        mpFS->singleElementNS( XML_a, XML_spcPts,
                               XML_val, OString::number(toTextSpacingPoint(rSpacing.Height)));
    }
}

bool DrawingML::WriteParagraphProperties(const Reference<XTextContent>& rParagraph, float fFirstCharHeight, sal_Int32 nElement)
{
    // The data model of a Diagram holds the text only. Attributes come from the layout,
    // the style and the colours that the Diagram, so do not write here
    if (isDiagramModelTextExport())
        return false;

    Reference< XPropertySet > rXPropSet( rParagraph, UNO_QUERY );
    Reference< XPropertyState > rXPropState( rParagraph, UNO_QUERY );
    PropertyState eState;

    if( !rXPropSet.is() || !rXPropState.is() )
        return false;

    sal_Int16 nLevel = -1;
    if (GetProperty(rXPropSet, u"NumberingLevel"_ustr))
        mAny >>= nLevel;

    bool bWriteNumbering = true;
    bool bForceZeroIndent = false;
    if (mbPlaceholder)
    {
        Reference< text::XTextRange > xParaText(rParagraph, UNO_QUERY);
        if (xParaText)
        {
            bool bNumberingOnThisLevel = false;
            if (nLevel > -1)
            {
                Reference< XIndexAccess > xNumberingRules(rXPropSet->getPropertyValue(u"NumberingRules"_ustr), UNO_QUERY);
                const PropertyValues aNumRuleOfLevel = xNumberingRules->getByIndex(nLevel).get<PropertyValues>();
                for (const PropertyValue& rRule : aNumRuleOfLevel)
                    if (rRule.Name == "NumberingType" && rRule.Value.hasValue())
                        bNumberingOnThisLevel = rRule.Value.get<sal_uInt16>() != style::NumberingType::NUMBER_NONE;
            }

            const bool bIsNumberingVisible = rXPropSet->getPropertyValue(u"NumberingIsNumber"_ustr).get<bool>();
            const bool bIsLineEmpty = !xParaText->getString().getLength();

            bWriteNumbering = !bIsLineEmpty && bIsNumberingVisible && (nLevel != -1);
            bForceZeroIndent = (!bIsNumberingVisible || bIsLineEmpty || !bNumberingOnThisLevel);
        }

    }

    sal_Int16 nTmp = sal_Int16(style::ParagraphAdjust_LEFT);
    if (GetProperty(rXPropSet, u"ParaAdjust"_ustr))
        mAny >>= nTmp;
    style::ParagraphAdjust nAlignment = static_cast<style::ParagraphAdjust>(nTmp);
    if (moFontworkParaAdjust)
        nAlignment = *moFontworkParaAdjust;

    bool bHasLinespacing = false;
    LineSpacing aLineSpacing;
    if (GetPropertyAndState(rXPropSet, rXPropState, u"ParaLineSpacing"_ustr, eState)
        && (mAny >>= aLineSpacing)
        && (eState == beans::PropertyState_DIRECT_VALUE ||
            // only export if it differs from the default 100% line spacing
            aLineSpacing.Mode != LineSpacingMode::PROP || aLineSpacing.Height != 100))
        bHasLinespacing = true;

    bool bRtl = false;
    if (GetProperty(rXPropSet, u"WritingMode"_ustr))
    {
        sal_Int16 nWritingMode;
        if( ( mAny >>= nWritingMode ) && nWritingMode == text::WritingMode2::RL_TB )
        {
            bRtl = true;
        }
    }

    sal_Int32 nParaLeftMargin = 0;
    sal_Int32 nParaRightMargin = 0;
    sal_Int32 nParaFirstLineIndent = 0;

    if (GetProperty(rXPropSet, u"ParaLeftMargin"_ustr))
        mAny >>= nParaLeftMargin;
    if (GetProperty(rXPropSet, u"ParaRightMargin"_ustr))
        mAny >>= nParaRightMargin;
    if (GetProperty(rXPropSet, u"ParaFirstLineIndent"_ustr))
        mAny >>= nParaFirstLineIndent;

    sal_Int32 nParaTopMargin = 0;
    sal_Int32 nParaBottomMargin = 0;

    if (GetProperty(rXPropSet, u"ParaTopMargin"_ustr))
        mAny >>= nParaTopMargin;
    if (GetProperty(rXPropSet, u"ParaBottomMargin"_ustr))
        mAny >>= nParaBottomMargin;

    sal_Int32 nLeftMargin =  getBulletMarginIndentation ( rXPropSet, nLevel,u"LeftMargin");
    sal_Int32 nLineIndentation = getBulletMarginIndentation ( rXPropSet, nLevel,u"FirstLineOffset");

    // A paragraph outside a list, aligned left, with the default line spacing and no first-line
    // indent of its own has no properties to write.
    if (bWriteNumbering && !bForceZeroIndent)
    {
        if (!(nLevel != -1
            || nAlignment != style::ParagraphAdjust_LEFT
            || bHasLinespacing
            || nParaFirstLineIndent))
            return false;
    }

    sal_Int32 nParaDefaultTabSize = 0;
    if (GetProperty(rXPropSet, u"ParaTabStopDefaultDistance"_ustr))
        mAny >>= nParaDefaultTabSize;

    // A paragraph states whether it hangs its punctuation either way round, because a paragraph
    // that leaves the attribute out hangs it.
    bool bHangingPunctuation = false;
    if (GetProperty(rXPropSet, u"ParaIsHangingPunctuation"_ustr))
        mAny >>= bHangingPunctuation;

    // A paragraph states whether its Latin text may break between lines either way round,
    // because a paragraph that leaves the attribute out may break it.
    bool bLatinLineBreak = false;
    if (GetProperty(rXPropSet, u"ParaIsHyphenation"_ustr))
        mAny >>= bLatinLineBreak;

    // ST_TextIndentLevelType
    const sal_Int16 nOutLevel = std::min(nLevel, sal_Int16(8));

    // ST_TextMargin: The margin value can't be greater than 51206400 Emu, which is 142240 MM100 ([ISO/IEC 29500-1] 20.1.10.72)
    sal_Int32 nMaxMarginVal = 142240;
    if (nParaLeftMargin > nMaxMarginVal)
        nParaLeftMargin = 0;
    if (nLeftMargin > nMaxMarginVal)
        nLeftMargin = 0;
    if (nParaRightMargin > nMaxMarginVal)
        nParaRightMargin = 0;

    // The numbering rule of a level reserves room to the left of the text and hangs the bullet
    // into that room, so the bullet stands at the margin plus the offset, never left of the text
    // area. A level that reserves no room draws its bullet right in front of the text, which the
    // pair of two zeros states.
    if (nLineIndentation < -nLeftMargin)
        nLineIndentation = -nLeftMargin;

    // A paragraph with a left margin of its own writes that margin, otherwise marL and indent
    // come from the numbering rule of its level, which is where the indent of a bulleted level
    // is kept. Levels of a list style are written the same way. A paragraph whose first line
    // alone is indented, under a rule that indents nothing, writes its own pair too.
    if (nParaLeftMargin || (nParaFirstLineIndent && !nLeftMargin && !nLineIndentation))
        mpFS->startElementNS( XML_a, nElement,
                           XML_marL, sax_fastparser::UseIf(OString::number(oox::drawingml::convertHmmToEmu(nParaLeftMargin)), nParaLeftMargin >= 0),
                           XML_marR, sax_fastparser::UseIf(OString::number(oox::drawingml::convertHmmToEmu(nParaRightMargin)), nParaRightMargin > 0),
                           XML_lvl, sax_fastparser::UseIf(OString::number(nOutLevel), nOutLevel > 0),
                           XML_indent, sax_fastparser::UseIf(OString::number((bForceZeroIndent && nParaFirstLineIndent == 0) ? 0 : oox::drawingml::convertHmmToEmu(nParaFirstLineIndent)), (bForceZeroIndent || nParaFirstLineIndent != 0)),
                           XML_algn, GetAlignment( nAlignment, mbPlaceholder ),
                           XML_defTabSz, sax_fastparser::UseIf(OString::number(oox::drawingml::convertHmmToEmu(nParaDefaultTabSize)), nParaDefaultTabSize > 0),
                           XML_rtl, sax_fastparser::UseIf(ToPsz10(bRtl), bRtl),
                           XML_latinLnBrk, ToPsz10(bLatinLineBreak),
                           XML_hangingPunct, ToPsz10(bHangingPunctuation));
    else
        // A placeholder paragraph with no visible bullet, an empty line, or a level without
        // numbering writes marL even when it is 0. (same as with indent) A reader takes an omitted
        // marL from the level in the list styles, and this paragraph is not indented by its level.
        mpFS->startElementNS( XML_a, nElement,
                           XML_marL, sax_fastparser::UseIf(OString::number(nLeftMargin > 0 ? oox::drawingml::convertHmmToEmu(nLeftMargin) : 0), nLeftMargin > 0 || bForceZeroIndent),
                           XML_marR, sax_fastparser::UseIf(OString::number(oox::drawingml::convertHmmToEmu(nParaRightMargin)), nParaRightMargin > 0),
                           XML_lvl, sax_fastparser::UseIf(OString::number(nOutLevel), nOutLevel > 0),
                           XML_indent, sax_fastparser::UseIf(OString::number(!bForceZeroIndent ? oox::drawingml::convertHmmToEmu(nLineIndentation) : 0), (bForceZeroIndent || ( nLineIndentation != 0))),
                           XML_algn, GetAlignment( nAlignment, mbPlaceholder ),
                           XML_defTabSz, sax_fastparser::UseIf(OString::number(oox::drawingml::convertHmmToEmu(nParaDefaultTabSize)), nParaDefaultTabSize > 0),
                           XML_rtl, sax_fastparser::UseIf(ToPsz10(bRtl), bRtl),
                           XML_latinLnBrk, ToPsz10(bLatinLineBreak),
                           XML_hangingPunct, ToPsz10(bHangingPunctuation));


    if( bHasLinespacing )
    {
        mpFS->startElementNS(XML_a, XML_lnSpc);
        WriteLinespacing(aLineSpacing, fFirstCharHeight);
        mpFS->endElementNS( XML_a, XML_lnSpc );
    }

    // The space a paragraph keeps above and below itself is written also where it keeps none,
    // so that a reader takes the space from the paragraph and not from the level it stands on.
    const bool bWriteEverySpacing = GetDocumentType() == DOCUMENT_PPTX;

    if (bWriteEverySpacing || nParaTopMargin != 0)
        WriteParagraphSpacing(XML_spcBef, nParaTopMargin);

    if (bWriteEverySpacing || nParaBottomMargin != 0)
        WriteParagraphSpacing(XML_spcAft, nParaBottomMargin);

    if (!bWriteNumbering)
        mpFS->singleElementNS(XML_a, XML_buNone);
    else
        WriteParagraphNumbering( rXPropSet, fFirstCharHeight, nLevel );

    WriteParagraphTabStops( rXPropSet );

    // do not end element for lstStyles since, defRPr should be stacked inside it
    bool bLstStyle = false;
    switch (nElement)
    {
        case XML_lvl1pPr:
        case XML_lvl2pPr:
        case XML_lvl3pPr:
        case XML_lvl4pPr:
        case XML_lvl5pPr:
        case XML_lvl6pPr:
        case XML_lvl7pPr:
        case XML_lvl8pPr:
        case XML_lvl9pPr:
            bLstStyle = true;
            break;
    }
    // The extension is the last child of the element. A level of a list style stays open for its
    // default run properties, so the extension of a level is written after those.
    if( !bLstStyle )
    {
        if (bWriteNumbering)
            WriteParagraphNumberingExtension(rXPropSet, nLevel, false);
        mpFS->endElementNS( XML_a, nElement );
    }

    return true;
}

void DrawingML::WriteParagraphSpacing(sal_Int32 nElement, sal_Int32 nMargin)
{
    mpFS->startElementNS(XML_a, nElement);
    mpFS->singleElementNS(XML_a, XML_spcPts, XML_val, OString::number(toTextSpacingPoint(nMargin)));
    mpFS->endElementNS(XML_a, nElement);
}

void DrawingML::WriteListStyleLevelProperties(const Reference<XPropertySet>& rXStyle,
                                              sal_Int32 nElement, sal_Int16 nLevel)
{
    // Every value is written, also where it equals the default of the format, so that a reader
    // gets the values of this level and not ones of its own.
    // A level with numbering is indented by its entry in the numbering rules, one without by the
    // paragraph margins of the style.
    sal_Int32 nLeftMargin = 0;
    sal_Int32 nFirstLineOffset = 0;
    if (nLevel >= 0)
    {
        nLeftMargin = getBulletMarginIndentation(rXStyle, nLevel, u"LeftMargin");
        nFirstLineOffset = getBulletMarginIndentation(rXStyle, nLevel, u"FirstLineOffset");
    }
    else
    {
        if (GetProperty(rXStyle, u"ParaLeftMargin"_ustr))
            mAny >>= nLeftMargin;
        if (GetProperty(rXStyle, u"ParaFirstLineIndent"_ustr))
            mAny >>= nFirstLineOffset;
    }
    nLeftMargin = std::max<sal_Int32>(nLeftMargin, 0);
    if (nLevel >= 0 && nFirstLineOffset < -nLeftMargin)
        nFirstLineOffset = -nLeftMargin;

    sal_Int16 nAdjust = sal_Int16(style::ParagraphAdjust_LEFT);
    if (GetProperty(rXStyle, u"ParaAdjust"_ustr))
        mAny >>= nAdjust;

    mpFS->startElementNS(XML_a, nElement,
                         XML_marL, OString::number(oox::drawingml::convertHmmToEmu(nLeftMargin)),
                         XML_indent, OString::number(oox::drawingml::convertHmmToEmu(nFirstLineOffset)),
                         XML_algn, GetAlignment(static_cast<style::ParagraphAdjust>(nAdjust), true));

    float fCharHeight = 18;
    if (GetProperty(rXStyle, u"CharHeight"_ustr))
        mAny >>= fCharHeight;

    LineSpacing aLineSpacing(LineSpacingMode::PROP, 100);
    if (GetProperty(rXStyle, u"ParaLineSpacing"_ustr))
        mAny >>= aLineSpacing;
    mpFS->startElementNS(XML_a, XML_lnSpc);
    WriteLinespacing(aLineSpacing, fCharHeight);
    mpFS->endElementNS(XML_a, XML_lnSpc);

    sal_Int32 nTopMargin = 0;
    if (GetProperty(rXStyle, u"ParaTopMargin"_ustr))
        mAny >>= nTopMargin;
    WriteParagraphSpacing(XML_spcBef, nTopMargin);

    sal_Int32 nBottomMargin = 0;
    if (GetProperty(rXStyle, u"ParaBottomMargin"_ustr))
        mAny >>= nBottomMargin;
    WriteParagraphSpacing(XML_spcAft, nBottomMargin);

    if (!WriteParagraphNumbering(rXStyle, fCharHeight, nLevel, true))
        mpFS->singleElementNS(XML_a, XML_buNone);
}

void DrawingML::WriteListStyleLevel(const Reference<XPropertySet>& rXStyle, sal_Int32 nElement,
                                    sal_Int16 nLevel)
{
    WriteListStyleLevelProperties(rXStyle, nElement, nLevel);
    WriteRunInput aInput;
    WriteRunProperties(rXStyle, XML_defRPr, aInput);
    WriteParagraphNumberingExtension(rXStyle, nLevel, true);
    mpFS->endElementNS(XML_a, nElement);
}

void DrawingML::WriteLstStyle(const cpo::uno::Reference<css::text::XTextContent>& rParagraph,
                               bool& rbOverridingCharHeight, sal_Int32& rnCharHeight,
                               const cpo::uno::Reference<css::beans::XPropertySet>& rXShapePropSet,
                               sal_Int32 nElement)
{
    Reference<XEnumerationAccess> xAccess(rParagraph, UNO_QUERY);
    if (!xAccess.is())
        return;

    Reference<XEnumeration> xEnumeration(xAccess->createEnumeration());
    if (!xEnumeration.is())
        return;


    Reference<XTextRange> rRun;

    if (!xEnumeration->hasMoreElements())
        return;

    Any aAny(xEnumeration->nextElement());
    if (aAny >>= rRun)
    {
        float fFirstCharHeight = rnCharHeight / 1000.;
        Reference<XPropertySet> xFirstRunPropSet(rRun, UNO_QUERY);
        Reference<XPropertySetInfo> xFirstRunPropSetInfo
            = xFirstRunPropSet->getPropertySetInfo();

        if (xFirstRunPropSetInfo->hasPropertyByName(u"CharHeight"_ustr))
            fFirstCharHeight = xFirstRunPropSet->getPropertyValue(u"CharHeight"_ustr).get<float>();

        if( !WriteParagraphProperties(rParagraph, fFirstCharHeight, nElement) )
            mpFS->startElementNS(XML_a, nElement);

        WriteRunInput aInput;
        aInput.bCheckDirect = true;
        aInput.nScriptType = GetScriptType(rRun->getString());
        aInput.xShapePropSet = rXShapePropSet;
        aInput.bOverridingCharHeight = rbOverridingCharHeight;
        aInput.nCharHeight = rnCharHeight;
        // Everything else of this level is taken from the first run of the paragraph, but its
        // language and an automatic colour belong to that run alone. Stating either here would
        // hand it to every paragraph of the level.
        aInput.bIsLevelDefault = true;
        WriteRunProperties(xFirstRunPropSet, XML_defRPr, aInput);
        rbOverridingCharHeight = aInput.bOverridingCharHeight;
        rnCharHeight = aInput.nCharHeight;

        Reference<XPropertySet> xParagraphPropSet(rParagraph, UNO_QUERY);
        if (xParagraphPropSet.is() && GetProperty(xParagraphPropSet, u"NumberingLevel"_ustr))
        {
            sal_Int16 nLevel = -1;
            mAny >>= nLevel;
            WriteParagraphNumberingExtension(xParagraphPropSet, nLevel, false);
        }

        mpFS->endElementNS(XML_a, nElement);
    }
}

namespace
{
/// In case xShapeProps is an outliner shape, return a paragraph enumeration describing the outline
/// text format.
uno::Reference<container::XEnumeration> GetOutlinerTextFormatParaEnum(const uno::Reference<beans::XPropertySet>& xShapeProps)
{
    SdrObject* pShape = SdrObject::getSdrObjectFromXShape(xShapeProps);
    if (pShape->GetObjIdentifier() != SdrObjKind::OutlineText)
    {
        // Not an outliner shape.
        return {};
    }

    SdrPage* pPage = pShape->getSdrPageFromSdrObject();
    if (pPage->TRG_HasMasterPage())
    {
        // Not a master page, the matching master page contains the shape that provides the outline
        // text format.
        SdrPage& rMasterPage = pPage->TRG_GetMasterPage();
        for (const rtl::Reference<SdrObject>& pObject : rMasterPage)
        {
            if (pObject->GetObjIdentifier() == SdrObjKind::OutlineText)
            {
                pShape = pObject.get();
                break;
            }
        }
    }

    uno::Reference<text::XTextRange> xOutliner(pShape->getUnoShape(), uno::UNO_QUERY);
    uno::Reference<container::XEnumerationAccess> xText(xOutliner->getText(), uno::UNO_QUERY);
    return xText->createEnumeration();
}
}

void DrawingML::WriteLstStyles(const cpo::uno::Reference<css::text::XTextContent>& rParagraph,
                               bool& rbOverridingCharHeight, sal_Int32& rnCharHeight,
                               const cpo::uno::Reference<css::beans::XPropertySet>& rXShapePropSet)
{
    mpFS->startElementNS(XML_a, XML_lstStyle);

    uno::Reference<container::XEnumeration> xMasterParagraphEnum = GetOutlinerTextFormatParaEnum(rXShapePropSet);
    if (xMasterParagraphEnum.is())
    {
        // Outliner shape, write the outline text format as multiple list levels, each with its
        // paragraph properties.
        sal_Int32 nLevel = 0;
        while (xMasterParagraphEnum->hasMoreElements())
        {
            uno::Reference<css::text::XTextContent> xParagraph(xMasterParagraphEnum->nextElement(), uno::UNO_QUERY);
            sal_Int32 nElement = 0;
            switch (nLevel)
            {
                case 0:
                    nElement = XML_lvl1pPr;
                    break;
                case 1:
                    nElement = XML_lvl2pPr;
                    break;
                case 2:
                    nElement = XML_lvl3pPr;
                    break;
                case 3:
                    nElement = XML_lvl4pPr;
                    break;
                case 4:
                    nElement = XML_lvl5pPr;
                    break;
                case 5:
                    nElement = XML_lvl6pPr;
                    break;
                case 6:
                    nElement = XML_lvl7pPr;
                    break;
                case 7:
                    nElement = XML_lvl8pPr;
                    break;
                case 8:
                    nElement = XML_lvl9pPr;
                    break;
            }
            if (!nElement)
            {
                break;
            }

            WriteLstStyle(xParagraph, rbOverridingCharHeight, rnCharHeight, rXShapePropSet, nElement);
            ++nLevel;
        }
    }
    else
    {
        WriteLstStyle(rParagraph, rbOverridingCharHeight, rnCharHeight, rXShapePropSet, XML_lvl1pPr);
    }

    mpFS->endElementNS(XML_a, XML_lstStyle);
}

void DrawingML::WriteParagraph( const Reference< XTextContent >& rParagraph,
                                bool& rbOverridingCharHeight, sal_Int32& rnCharHeight,
                                const cpo::uno::Reference< css::beans::XPropertySet >& rXShapePropSet)
{
    Reference< XEnumerationAccess > access( rParagraph, UNO_QUERY );
    if( !access.is() )
        return;

    Reference< XEnumeration > enumeration( access->createEnumeration() );
    if( !enumeration.is() )
        return;

    mpFS->startElementNS(XML_a, XML_p);

    Reference<XTextRange> xParagraphText(rParagraph, UNO_QUERY);
    const bool bParagraphHasNoText = xParagraphText.is() && xParagraphText->getString().isEmpty();

    bool bPropertiesWritten = false;
    Reference<XPropertySet> xLastRunPropSet;
    while( enumeration->hasMoreElements() )
    {
        Reference< XTextRange > run;
        Any any ( enumeration->nextElement() );

        if (any >>= run)
        {
            if (!xLastRunPropSet.is() || !run->getString().isEmpty())
                xLastRunPropSet.set(run, UNO_QUERY);
            if( !bPropertiesWritten )
            {
                float fFirstCharHeight = rnCharHeight / 1000.;
                Reference< XPropertySet > xFirstRunPropSet (run, UNO_QUERY);
                Reference< XPropertySetInfo > xFirstRunPropSetInfo = xFirstRunPropSet->getPropertySetInfo();
                if( xFirstRunPropSetInfo->hasPropertyByName(u"CharHeight"_ustr) )
                {
                    fFirstCharHeight = xFirstRunPropSet->getPropertyValue(u"CharHeight"_ustr).get<float>();
                    rnCharHeight = basegfx::fround(100 * fFirstCharHeight);
                    rbOverridingCharHeight = true;
                }
                WriteParagraphProperties(rParagraph, fFirstCharHeight, XML_pPr);
                bPropertiesWritten = true;
            }
            WriteRun(run, rbOverridingCharHeight, rnCharHeight, rXShapePropSet,
                     bParagraphHasNoText);
        }
    }
    // endParaRPr is the formatting for text typed after the last run, so a paragraph with text
    // takes it from its last run with text. A paragraph without text takes it from its first run,
    // which is empty and has the character formatting of the empty line.
    Reference<XPropertySet> rXPropSet = xLastRunPropSet;
    if (!rXPropSet.is())
        rXPropSet.set(rParagraph, UNO_QUERY);

    WriteRunInput aInput;
    aInput.xShapePropSet = rXShapePropSet;
    aInput.bOverridingCharHeight = rbOverridingCharHeight;
    aInput.nCharHeight = rnCharHeight;
    WriteRunProperties(rXPropSet, XML_endParaRPr, aInput);
    rbOverridingCharHeight = aInput.bOverridingCharHeight;
    rnCharHeight = aInput.nCharHeight;

    mpFS->endElementNS( XML_a, XML_p );
}

bool DrawingML::IsFontworkShape(const cpo::uno::Reference<css::beans::XPropertySet>& rXShapePropSet)
{
    bool bResult(false);
    if (rXShapePropSet.is())
    {
        Sequence<PropertyValue> aCustomShapeGeometryProps;
        if (GetProperty(rXShapePropSet, u"CustomShapeGeometry"_ustr))
        {
            mAny >>= aCustomShapeGeometryProps;
            cpo::uno::Sequence<beans::PropertyValue> aTextPathSeq;
            for (const auto& rProp : aCustomShapeGeometryProps)
            {
                if (rProp.Name == "TextPath")
                {
                    rProp.Value >>= aTextPathSeq;
                    for (const auto& rTextPathItem : aTextPathSeq)
                    {
                        if (rTextPathItem.Name == "TextPath")
                        {
                            rTextPathItem.Value >>= bResult;
                            break;
                        }
                    }
                    break;
                }
            }
        }
    }
    return bResult;
}

// Output text body properties
void DrawingML::WriteBodyProps(const cpo::uno::Reference< cpo::uno::XInterface >& rXIface,
        sal_Int32 nXmlNamespace, bool bIsFontworkShape,
        sal_Int32 nTop, sal_Int32 nBottom, sal_Int32 nLeft, sal_Int32 nRight)
{
    uno::Reference<drawing::XShape> xShape(rXIface, UNO_QUERY);
    uno::Reference<XPropertySet> rXPropSet(rXIface, UNO_QUERY);

    std::optional<OString> sWritingMode;
    if (GetProperty(rXPropSet, u"TextWritingMode"_ustr))
    {
        WritingMode eMode;
        if( ( mAny >>= eMode ) && eMode == WritingMode_TB_RL )
            sWritingMode = "eaVert"_ostr;
    }
    if (GetProperty(rXPropSet, u"WritingMode"_ustr))
    {
        sal_Int16 nWritingMode;
        if (mAny >>= nWritingMode)
        {
            if (nWritingMode == text::WritingMode2::TB_RL)
                sWritingMode = "eaVert"_ostr;
            else if (nWritingMode == text::WritingMode2::BT_LR)
                sWritingMode = "vert270"_ostr;
            else if (nWritingMode == text::WritingMode2::TB_RL90)
                sWritingMode = "vert"_ostr;
            else if (nWritingMode == text::WritingMode2::TB_LR)
                sWritingMode = "mongolianVert"_ostr;
            else if (nWritingMode == text::WritingMode2::STACKED)
                sWritingMode = "wordArtVert"_ostr;
        }
    }

    // read values from CustomShapeGeometry
    Sequence<drawing::EnhancedCustomShapeAdjustmentValue> aAdjustmentSeq;
    cpo::uno::Sequence<beans::PropertyValue> aTextPathSeq;
    bool bScaleX(false);
    OUString sShapeType(u"non-primitive"_ustr);
    OUString sMSWordPresetTextWarp;
    sal_Int32 nTextPreRotateAngle = 0; // degree
    std::optional<Degree100> nTextRotateAngleDeg100; // text area rotation

    if (GetProperty(rXPropSet, u"CustomShapeGeometry"_ustr))
    {
        Sequence< PropertyValue > aProps;
        if ( mAny >>= aProps )
        {
            for (const auto& rProp : aProps)
            {
                if (rProp.Name == "TextPreRotateAngle")
                    rProp.Value >>= nTextPreRotateAngle;
                else if (rProp.Name == "AdjustmentValues")
                    rProp.Value >>= aAdjustmentSeq;
                else if (rProp.Name == "TextRotateAngle")
                {
                    double fTextRotateAngle = 0; // degree
                    rProp.Value >>= fTextRotateAngle;
                    nTextRotateAngleDeg100 = Degree100(std::lround(fTextRotateAngle * 100.0));
                }
                else if (rProp.Name == "Type")
                    rProp.Value >>= sShapeType;
                else if (rProp.Name == "TextPath")
                {
                    rProp.Value >>= aTextPathSeq;
                    for (const auto& rTextPathItem : aTextPathSeq)
                    {
                        if (rTextPathItem.Name == "ScaleX")
                            rTextPathItem.Value >>= bScaleX;
                    }
                }
                else if (rProp.Name == "PresetTextWarp")
                    rProp.Value >>= sMSWordPresetTextWarp;
            }
        }
    }
    else
    {
        if (mpTextExport)
        {
            if (xShape)
            {
                auto xTextFrame = mpTextExport->GetUnoTextFrame(xShape);
                if (xTextFrame)
                {
                    uno::Reference<beans::XPropertySet> xPropSet(xTextFrame, uno::UNO_QUERY);
                    auto aAny = xPropSet->getPropertyValue(u"WritingMode"_ustr);
                    sal_Int16 nWritingMode;
                    if (aAny >>= nWritingMode)
                    {
                        switch (nWritingMode)
                        {
                        case WritingMode2::TB_RL:
                            sWritingMode = "eaVert"_ostr;
                            break;
                        case WritingMode2::BT_LR:
                            sWritingMode = "vert270"_ostr;
                            break;
                        case WritingMode2::TB_RL90:
                            sWritingMode = "vert"_ostr;
                            break;
                        case WritingMode2::TB_LR:
                            sWritingMode = "mongolianVert"_ostr;
                            break;
                        default:
                            break;
                        }
                    }
                }
            }
        }
    }

    // read InteropGrabBag if any
    std::optional<OUString> sHorzOverflow;
    std::optional<OUString> sVertOverflow;
    bool bUpright = false;
    std::optional<OString> isUpright;
    if (rXPropSet->getPropertySetInfo()->hasPropertyByName(u"InteropGrabBag"_ustr))
    {
        cpo::uno::Sequence<beans::PropertyValue> aGrabBag;
        rXPropSet->getPropertyValue(u"InteropGrabBag"_ustr) >>= aGrabBag;
        for (const auto& aProp : aGrabBag)
        {
            if (aProp.Name == "Upright")
            {
                aProp.Value >>= bUpright;
                isUpright = OString(bUpright ? "1" : "0");
            }
            else if (aProp.Name == "horzOverflow")
            {
                OUString sValue;
                aProp.Value >>= sValue;
                sHorzOverflow = sValue;
            }
            else if (aProp.Name == "vertOverflow")
            {
                OUString sValue;
                aProp.Value >>= sValue;
                sVertOverflow = sValue;
            }
        }
    }

    OUString sPresetWarp(PresetGeometryTypeNames::GetMsoName(sShapeType));
    // ODF may have user defined TextPath, use "textPlain" as ersatz.
    if (sPresetWarp.isEmpty())
        sPresetWarp = bIsFontworkShape ? std::u16string_view(u"textPlain") : std::u16string_view(u"textNoShape");

    bool bFromWordArt = !bScaleX
                        && ( sPresetWarp == "textArchDown" || sPresetWarp == "textArchUp"
                            || sPresetWarp == "textButton" || sPresetWarp == "textCircle");

    if (bUpright)
    {
        Degree100 nShapeRotateAngleDeg100(0_deg100);
        if (GetProperty(rXPropSet, u"RotateAngle"_ustr))
            nShapeRotateAngleDeg100 = Degree100(mAny.get<sal_Int32>());
        // Depending on shape rotation, the import has made 90deg changes to properties
        // "TextPreRotateAngle" and "TextRotateAngle". Revert it.
        bool bWasAngleChanged
            = (nShapeRotateAngleDeg100 > 4500_deg100 && nShapeRotateAngleDeg100 <= 13500_deg100)
              || (nShapeRotateAngleDeg100 > 22500_deg100
                  && nShapeRotateAngleDeg100 <= 31500_deg100);
        if (bWasAngleChanged)
        {
            nTextRotateAngleDeg100 = nTextRotateAngleDeg100.value_or(0_deg100) + 9000_deg100;
            nTextPreRotateAngle -= 90;
        }
        // If text is no longer upright, user has changed something. Do not write 'upright' then.
        // This try to detect the case assumes, that the text area rotation was 0 in the original
        // MS Office document. That is likely because MS Office has no UI to set it and the
        // predefined SmartArt shapes, which use it, do not use 'upright'.
        Degree100 nAngleSum = nShapeRotateAngleDeg100 + nTextRotateAngleDeg100.value_or(0_deg100);
        if (abs(NormAngle18000(nAngleSum)) < 100_deg100) // consider inaccuracy from rounding
        {
            nTextRotateAngleDeg100.reset(); // 'upright' does not overrule text area rotation.
        }
        else
        {
            // User changes. Keep current angles.
            isUpright.reset();
            if (bWasAngleChanged)
            {
                nTextPreRotateAngle += 90;
                nTextRotateAngleDeg100 = nTextRotateAngleDeg100.value_or(0_deg100) - 9000_deg100;
            }
        }
    }

    // ToDo: Unsure about this. Need to investigate shapes from diagram import, especially diagrams
    // with vertical text directions.
    if (nTextPreRotateAngle != 0 && !sWritingMode)
    {
        if (nTextPreRotateAngle == -90 || nTextPreRotateAngle == 270)
            sWritingMode = "vert"_ostr;
        else if (nTextPreRotateAngle == -270 || nTextPreRotateAngle == 90)
            sWritingMode = "vert270"_ostr;
        else if (nTextPreRotateAngle == -180 || nTextPreRotateAngle == 180)
        {
#if defined __GNUC__ && !defined __clang__ && __GNUC__ == 12
#pragma GCC diagnostic push
#pragma GCC diagnostic ignored "-Wmaybe-uninitialized"
#endif
            nTextRotateAngleDeg100
                = NormAngle18000(nTextRotateAngleDeg100.value_or(0_deg100) + 18000_deg100);
#if defined __GNUC__ && !defined __clang__ && __GNUC__ == 12
#pragma GCC diagnostic pop
#endif
            // ToDo: Examine insets. They might need rotation too. Check diagrams (SmartArt).
        }
        else
            SAL_WARN("oox", "unsuitable value for TextPreRotateAngle:" << nTextPreRotateAngle);
    }
    else if (nTextPreRotateAngle != 0 && sWritingMode && sWritingMode.value() == "eaVert")
    {
        // ToDo: eaVert plus 270deg clockwise rotation has to be written with vert="horz"
        // plus attribute 'normalEastAsianFlow="1"' on the <wps:wsp> element.
    }
    // else nothing to do

    // Our WritingMode introduces text pre rotation which includes padding, MSO vert does not include
    // padding. Therefore set padding so, that is looks the same in MSO as in LO.
    if (sWritingMode)
    {
        if (sWritingMode.value() == "vert" || sWritingMode.value() == "eaVert")
        {
            sal_Int32 nHelp = nLeft;
            nLeft = nBottom;
            nBottom = nRight;
            nRight = nTop;
            nTop = nHelp;
        }
        else if (sWritingMode.value() == "vert270")
        {
            sal_Int32 nHelp = nLeft;
            nLeft = nTop;
            nTop = nRight;
            nRight = nBottom;
            nBottom = nHelp;
        }
        else if (sWritingMode.value() == "mongolianVert")
        {
            // ToDo: Examine padding
        }
    }

    // Reverse the margin compensation applied during import for text area rotation.
    if (nTextRotateAngleDeg100.has_value())
    {
        // Convert LO CCW Degree100 to CW degrees
        sal_Int32 nCWDeg = (-nTextRotateAngleDeg100->get() / 100) % 360;
        if (nCWDeg < 0)
            nCWDeg += 360;

        if (nCWDeg >= 45 && nCWDeg < 135)        // ~90° CW
        {
            sal_Int32 nHelp = nLeft;
            nLeft = nTop;
            nTop = nRight;
            nRight = nBottom;
            nBottom = nHelp;
        }
        else if (nCWDeg >= 135 && nCWDeg < 225)   // ~180°
        {
            std::swap(nLeft, nRight);
            std::swap(nTop, nBottom);
        }
        else if (nCWDeg >= 225 && nCWDeg < 315)   // ~270° CW
        {
            sal_Int32 nHelp = nLeft;
            nLeft = nBottom;
            nBottom = nRight;
            nRight = nTop;
            nTop = nHelp;
        }
    }

    std::optional<OString> sTextRotateAngleMSUnit;
    if (nTextRotateAngleDeg100.has_value())
#if defined __GNUC__ && !defined __clang__ && __GNUC__ == 12
#pragma GCC diagnostic push
#pragma GCC diagnostic ignored "-Wmaybe-uninitialized"
#endif
        sTextRotateAngleMSUnit
            = oox::drawingml::calcRotationValue(nTextRotateAngleDeg100.value().get());
#if defined __GNUC__ && !defined __clang__ && __GNUC__ == 12
#pragma GCC diagnostic pop
#endif

    // Prepare attributes 'anchor' and 'anchorCtr'
    // LibreOffice has 12 value sets, MS Office only 6. We map them so, that it reverses the
    // 6 mappings from import, and we assign the others approximately.
    TextVerticalAdjust eVerticalAlignment(TextVerticalAdjust_TOP);
    if (GetProperty(rXPropSet, u"TextVerticalAdjust"_ustr))
        mAny >>= eVerticalAlignment;
    TextHorizontalAdjust eHorizontalAlignment(TextHorizontalAdjust_CENTER);
    if (GetProperty(rXPropSet, u"TextHorizontalAdjust"_ustr))
        mAny >>= eHorizontalAlignment;

    const char* sAnchor = nullptr;
    bool bAnchorCtr = false;
    if (sWritingMode.has_value()
        && (sWritingMode.value() == "eaVert" || sWritingMode.value() == "mongolianVert"))
    {
        bAnchorCtr = eVerticalAlignment == TextVerticalAdjust_CENTER
                     || eVerticalAlignment == TextVerticalAdjust_BOTTOM
                     || eVerticalAlignment == TextVerticalAdjust_BLOCK;
        switch (eHorizontalAlignment)
        {
            case TextHorizontalAdjust_CENTER:
                sAnchor = "ctr";
                break;
            case TextHorizontalAdjust_LEFT:
                sAnchor = sWritingMode.value() == "eaVert" ? "b" : "t";
                break;
            case TextHorizontalAdjust_RIGHT:
            default: // TextHorizontalAdjust_BLOCK, should not happen
                sAnchor = sWritingMode.value() == "eaVert" ? "t" : "b";
                break;
        }
    }
    else
    {
        bAnchorCtr = eHorizontalAlignment == TextHorizontalAdjust_CENTER
                     || eHorizontalAlignment == TextHorizontalAdjust_RIGHT;
        sAnchor = GetTextVerticalAdjust(eVerticalAlignment);
    }

    bool bHasWrap = false;
    bool bWrap = false;
    const char* pWrap = nullptr;

    // A placeholder states whether the text that fills it wraps, and keeps that answer where the
    // document gives it one.
    const bool bIsPlaceholder
        = GetProperty(rXPropSet, u"IsPresentationObject"_ustr) && mAny.get<bool>();

    if (xShape) {
        // A custom shape states whether its text wraps, and so does a placeholder for which the
        // document gives an answer of its own. The text of an ordinary text box always wraps.
        bool bShapeStatesWrapping = dynamic_cast<SvxCustomShape*>(rXIface.get()) != nullptr;
        if (!bShapeStatesWrapping && bIsPlaceholder)
        {
            uno::Reference<XPropertyState> xWrapState(rXIface, UNO_QUERY);
            PropertyState eWrapState;
            bShapeStatesWrapping
                = xWrapState.is()
                  && GetPropertyAndState(rXPropSet, xWrapState, u"TextWordWrap"_ustr, eWrapState)
                  && eWrapState == beans::PropertyState_DIRECT_VALUE;
        }

        if (bShapeStatesWrapping && GetProperty(rXPropSet, u"TextWordWrap"_ustr))
        {
            mAny >>= bWrap;
            bHasWrap = true;
        }

        // tdf#134400: If AUTOGROWWIDTH and AUTOGROWHEIGHT are set, then export it as TextWordWrap
        if (SvxShapeText* pShpTxt = dynamic_cast<SvxShapeText*>(rXIface.get()))
        {
            const sdr::properties::BaseProperties& rProperties
                = pShpTxt->GetSdrObject()->GetProperties();

            const SdrOnOffItem& rSdrTextFitWidth = rProperties.GetItem(SDRATTR_TEXT_AUTOGROWWIDTH);
            const SdrOnOffItem& rSdrTextFitHeight = rProperties.GetItem(SDRATTR_TEXT_AUTOGROWHEIGHT);

            if (rSdrTextFitWidth.GetValue() == true && rSdrTextFitHeight.GetValue() == true)
            {
                bHasWrap = true;
                bWrap = false;
            }
        }

        pWrap = (bHasWrap && !bWrap) || bIsFontworkShape ? "none" : nullptr;

        // Upright text in a shape that grows with it, does not wrap and is not rotated sits on
        // the side its first paragraph is aligned to, and anchorCtr centres it. So only a centre
        // is written for such a shape.
        if (bHasWrap && !bWrap && !sWritingMode)
        {
            bool bAutoGrowHeight = false;
            if (GetProperty(rXPropSet, u"TextAutoGrowHeight"_ustr))
                mAny >>= bAutoGrowHeight;
            sal_Int32 nRotateAngle = 0;
            if (GetProperty(rXPropSet, u"RotateAngle"_ustr))
                mAny >>= nRotateAngle;
            if (bAutoGrowHeight && nRotateAngle == 0)
                bAnchorCtr = eHorizontalAlignment == TextHorizontalAdjust_CENTER;
        }
        if (GetDocumentType() == DOCUMENT_DOCX)
        {
            // In case of DOCX, if we want to have the same effect as
            // TextShape's automatic word wrapping, then we need to set
            // wrapping to square.
            uno::Reference<lang::XServiceInfo> xServiceInfo(rXIface, uno::UNO_QUERY);
            if ((xServiceInfo.is() && xServiceInfo->supportsService(u"com.sun.star.drawing.TextShape"_ustr))
                || bIsFontworkShape)
                pWrap = "square";
        }
    }

    sal_Int16 nCols = 0;
    sal_Int32 nColSpacing = -1;
    if (GetProperty(rXPropSet, u"TextColumns"_ustr))
    {
        if (cpo::uno::Reference<css::text::XTextColumns> xCols{ mAny, cpo::uno::UNO_QUERY })
        {
            nCols = xCols->getColumnCount();
            if (cpo::uno::Reference<css::beans::XPropertySet> xProps{ mAny,
                                                                      cpo::uno::UNO_QUERY })
            {
                if (GetProperty(xProps, u"AutomaticDistance"_ustr))
                    mAny >>= nColSpacing;
            }
        }
    }

    if (!sVertOverflow && GetProperty(rXPropSet, u"TextClipVerticalOverflow"_ustr) && mAny.get<bool>())
    {
        sVertOverflow = u"clip"_ustr;
    }

    // tdf#151134 A placeholder states each distance, since one it leaves out is taken from the
    // layout it follows rather than from any default.
    const bool bRequireInset = bIsPlaceholder;

    // A shape of a presentation is read with distances of its own where a file states none. A
    // shape of another kind of document, a text area that is turned, and text that stands on
    // its side are all read with the distances the format states. A distance is left out only
    // where it is the one the shape will be read with anyway.
    const bool bReadWithItsOwnInsets
        = GetDocumentType() == DOCUMENT_PPTX && !sTextRotateAngleMSUnit.has_value()
          && !(sWritingMode.has_value()
               && (sWritingMode.value() == "eaVert" || sWritingMode.value() == "vert"
                   || sWritingMode.value() == "vert270"));
    const sal_Int32 nReadLeftRightInset
        = bReadWithItsOwnInsets ? mconstReadLeftRightInset : mconstDefaultLeftRightInset;
    const sal_Int32 nReadTopBottomInset
        = bReadWithItsOwnInsets ? mconstReadTopBottomInset : mconstDefaultTopBottomInset;

    // What the file states is decided on the distances the shape keeps, before the drawing takes
    // any excess off them below. A shape keeping the distances a file is read with states none of
    // its own, and the reading of a presentation takes the same excess off again.
    const bool bStatesLeftInset = bRequireInset || nLeft != nReadLeftRightInset;
    const bool bStatesRightInset = bRequireInset || nRight != nReadLeftRightInset;
    const bool bStatesTopInset = bRequireInset || nTop != nReadTopBottomInset;
    const bool bStatesBottomInset = bRequireInset || nBottom != nReadTopBottomInset;

    // Transform the text distance values so they are compatible with OOXML insets
    if (xShape.is())
    {
        sal_Int32 nTextHeight = xShape->getSize().Height; // Hmm, default

        // CustomShape can have text area different from shape rectangle
        auto* pCustomShape
            = dynamic_cast<SdrObjCustomShape*>(SdrObject::getSdrObjectFromXShape(xShape));
        if (pCustomShape)
        {
            const EnhancedCustomShape2d aCustomShape2d(*pCustomShape);
            nTextHeight = aCustomShape2d.GetTextRect().getOpenHeight();
            if (DOCUMENT_DOCX == meDocumentType)
                nTextHeight = convertTwipToMm100(nTextHeight);
        }

        // A shape that states no height of its own has no text area to measure against.
        if (nTextHeight > 0 && nTop + nBottom >= nTextHeight)
        {
            // Where the two distances together reach further than the text area, the slide is
            // drawn by taking half of what they reach past it off each of them. The reading of a
            // presentation does the same, so a document written this way comes back as it went.
            // One of them can go below nothing that way, and is written so, because reading a
            // PPTX file gives such a distance wherever the insets in the file reach past the
            // shape. Half of an odd excess is rounded to the nearest, as the drawing takes the
            // exact half.
            const sal_Int32 nExcess = (nTop + nBottom - nTextHeight + 1) / 2;
            nTop -= nExcess;
            nBottom -= nExcess;
        }
    }

    mpFS->startElementNS( (nXmlNamespace ? nXmlNamespace : XML_a), XML_bodyPr,
                           XML_rot, sTextRotateAngleMSUnit,
                           XML_vertOverflow, sVertOverflow,
                           XML_horzOverflow, sHorzOverflow,
                           XML_vert, sWritingMode,
                           XML_wrap, pWrap,
                           XML_lIns, sax_fastparser::UseIf(OString::number(oox::drawingml::convertHmmToEmu(nLeft)),
                                                           bStatesLeftInset),
                           XML_tIns, sax_fastparser::UseIf(OString::number(oox::drawingml::convertHmmToEmu(nTop)),
                                                           bStatesTopInset),
                           XML_rIns, sax_fastparser::UseIf(OString::number(oox::drawingml::convertHmmToEmu(nRight)),
                                                           bStatesRightInset),
                           XML_bIns, sax_fastparser::UseIf(OString::number(oox::drawingml::convertHmmToEmu(nBottom)),
                                                           bStatesBottomInset),
                           XML_numCol, sax_fastparser::UseIf(OString::number(nCols), nCols > 0),
                           XML_spcCol, sax_fastparser::UseIf(OString::number(oox::drawingml::convertHmmToEmu(nColSpacing)), nCols > 0 && nColSpacing >= 0),
                           XML_fromWordArt, sax_fastparser::UseIf("1", bFromWordArt),
                           XML_anchor, sAnchor,
                           XML_anchorCtr, sax_fastparser::UseIf("1", bAnchorCtr),
                           XML_upright, isUpright);

    if (bIsFontworkShape)
    {
        if (aAdjustmentSeq.hasElements())
        {
            mpFS->startElementNS(XML_a, XML_prstTxWarp, XML_prst, sPresetWarp);
            mpFS->startElementNS(XML_a, XML_avLst);
            bool bHasTwoHandles(
                sPresetWarp == "textArchDownPour" || sPresetWarp == "textArchUpPour"
                || sPresetWarp == "textButtonPour" || sPresetWarp == "textCirclePour"
                || sPresetWarp == "textDoubleWave1" || sPresetWarp == "textWave1"
                || sPresetWarp == "textWave2" || sPresetWarp == "textWave4");
            for (sal_Int32 i = 0, nElems = aAdjustmentSeq.getLength(); i < nElems; ++i )
            {
                OString sName = "adj" + (bHasTwoHandles ? OString::number(i + 1) : OString());
                double fValue(0.0);
                if (aAdjustmentSeq[i].Value.getValueTypeClass() == TypeClass_DOUBLE)
                    aAdjustmentSeq[i].Value >>= fValue;
                else
                {
                    sal_Int32 nNumber(0);
                    aAdjustmentSeq[i].Value >>= nNumber;
                    fValue = static_cast<double>(nNumber);
                }
                // Convert from binary coordinate system with viewBox "0 0 21600 21600" and simple degree
                // to DrawingML with coordinate range 0..100000 and angle in 1/60000 degree.
                // Reverse to conversion in lcl_createPresetShape in drawingml/shape.cxx on import.
                if (sPresetWarp == "textArchDown" || sPresetWarp == "textArchUp"
                    || sPresetWarp == "textButton" || sPresetWarp == "textCircle"
                    || ((i == 0)
                        && (sPresetWarp == "textArchDownPour" || sPresetWarp == "textArchUpPour"
                            || sPresetWarp == "textButtonPour" || sPresetWarp == "textCirclePour")))
                {
                    fValue *= 60000.0;
                    if (fValue < 0)
                        fValue += 21600000;
                }
                else if ((i == 1)
                         && (sPresetWarp == "textDoubleWave1" || sPresetWarp == "textWave1"
                        || sPresetWarp == "textWave2" || sPresetWarp == "textWave4"))
                {
                    fValue = fValue / 0.216 - 50000.0;
                }
                else if ((i == 1)
                         && (sPresetWarp == "textArchDownPour"
                             || sPresetWarp == "textArchUpPour"
                             || sPresetWarp == "textButtonPour"
                             || sPresetWarp == "textCirclePour"))
                {
                    fValue /= 0.108;
                }
                else
                {
                    fValue /= 0.216;
                }
                OString sFmla = "val " + OString::number(std::lround(fValue));
                mpFS->singleElementNS(XML_a, XML_gd, XML_name, sName, XML_fmla, sFmla);
                // There exists faulty Favorite shapes with one handle but two adjustment values,
                // and a shape from a binary file may carry more values than its preset has.
                if (!bHasTwoHandles || i == 1)
                    break;
            }
            mpFS->endElementNS(XML_a, XML_avLst);
            mpFS->endElementNS(XML_a, XML_prstTxWarp);
        }
        else
        {
            mpFS->singleElementNS(XML_a, XML_prstTxWarp, XML_prst, sPresetWarp);
        }
    }
    else if (GetDocumentType() == DOCUMENT_DOCX)
    {
        // interim solution for fdo#80897, roundtrip DOCX > LO > DOCX
        if (!sMSWordPresetTextWarp.isEmpty())
            mpFS->singleElementNS(XML_a, XML_prstTxWarp, XML_prst, sMSWordPresetTextWarp);
    }

    if (GetDocumentType() == DOCUMENT_DOCX || GetDocumentType() == DOCUMENT_XLSX)
    {
        // tdf#112312: only custom shapes obey the TextAutoGrowHeight option; the box of a Fontwork
        // is never sized to its text, the text is fitted to the box
        bool bTextAutoGrowHeight = false;
        auto pSdrObjCustomShape = xShape.is() ? dynamic_cast<SdrObjCustomShape*>(SdrObject::getSdrObjectFromXShape(xShape)) : nullptr;
        if (pSdrObjCustomShape && !bIsFontworkShape && GetProperty(rXPropSet, u"TextAutoGrowHeight"_ustr))
        {
            mAny >>= bTextAutoGrowHeight;
        }
        mpFS->singleElementNS(XML_a, (bTextAutoGrowHeight ? XML_spAutoFit : XML_noAutofit));
    }
    if (GetDocumentType() == DOCUMENT_PPTX)
    {
        TextFitToSizeType eFit = TextFitToSizeType_NONE;
        if (GetProperty(rXPropSet, u"TextFitToSize"_ustr))
            mAny >>= eFit;

        if (eFit == TextFitToSizeType_AUTOFIT)
        {
            const sal_Int32 MAX_SCALE_VAL = 100000;
            sal_Int32 nFontScale = MAX_SCALE_VAL;
            sal_Int32 nSpacingReduction = 0;
            SvxShapeText* pTextShape = dynamic_cast<SvxShapeText*>(rXIface.get());
            if (pTextShape)
            {
                SdrTextObj* pTextObject = DynCastSdrTextObj(pTextShape->GetSdrObject());
                if (pTextObject)
                {
                    nFontScale = basegfx::fround(pTextObject->GetFontScale() * 100000.0);
                    nSpacingReduction
                        = basegfx::fround((1.0 - pTextObject->GetSpacingScale()) * 100000.0);
                }
            }

            bool bExportFontScale = false;
            if (nFontScale < MAX_SCALE_VAL && nFontScale > 0)
                bExportFontScale = true;

            bool bExportSpaceReduction = false;
            if (nSpacingReduction < MAX_SCALE_VAL && nSpacingReduction > 0)
                bExportSpaceReduction = true;

            mpFS->singleElementNS(XML_a, XML_normAutofit,
                XML_fontScale, sax_fastparser::UseIf(OString::number(nFontScale), bExportFontScale),
                XML_lnSpcReduction, sax_fastparser::UseIf(OString::number(nSpacingReduction), bExportSpaceReduction));
        }
        else
        {
            bool bAutoGrowHeightEnabled = false;
            const SdrObject* pObj = xShape.is() ? SdrObject::getSdrObjectFromXShape(xShape) : nullptr;
            if (pObj)
            {
                switch (pObj->GetObjIdentifier())
                {
                    case SdrObjKind::NONE:
                    case SdrObjKind::Text:
                    case SdrObjKind::TitleText:
                    case SdrObjKind::OutlineText:
                    case SdrObjKind::Caption:
                    case SdrObjKind::CustomShape:
                        bAutoGrowHeightEnabled = true;
                        break;
                    default:
                        bAutoGrowHeightEnabled = false;
                }
            }

            bool bTextAutoGrowHeight = false;
            if (bAutoGrowHeightEnabled && GetProperty(rXPropSet, u"TextAutoGrowHeight"_ustr))
                mAny >>= bTextAutoGrowHeight;
            mpFS->singleElementNS(XML_a, (bTextAutoGrowHeight ? XML_spAutoFit : XML_noAutofit));
        }
    }

    // a Fontwork extruded in the engine is written with its extrusion; the 3D a file brought along
    // is replayed as it was, so that Office gets its own presets back
    if (!(bIsFontworkShape && WriteExtrusion3D(rXPropSet, true)))
        Write3DEffects( rXPropSet, /*bIsText=*/true );

    mpFS->endElementNS((nXmlNamespace ? nXmlNamespace : XML_a), XML_bodyPr);
}

void DrawingML::WriteTextLines(std::u16string_view aText)
{
    for (std::size_t nPosition = 0; nPosition != std::u16string_view::npos;)
    {
        const std::u16string_view aLine = o3tl::getToken(aText, u'\n', nPosition);
        mpFS->startElementNS(XML_a, XML_p);
        mpFS->startElementNS(XML_a, XML_r);
        mpFS->startElementNS(XML_a, XML_t);
        mpFS->writeEscaped(aLine);
        mpFS->endElementNS(XML_a, XML_t);
        mpFS->endElementNS(XML_a, XML_r);
        mpFS->endElementNS(XML_a, XML_p);
    }
}

void DrawingML::WriteTextlessParagraph(const Reference<XInterface>& rXIface)
{
    Reference<XTextContent> xParagraph;
    if (auto xAccess = rXIface.query<XEnumerationAccess>())
    {
        if (auto xParagraphs = xAccess->createEnumeration();
            xParagraphs && xParagraphs->hasMoreElements())
            xParagraph = xParagraphs->nextElement().query<XTextContent>();
    }

    if (!xParagraph)
    {
        mpFS->singleElementNS(XML_a, XML_p);
        return;
    }

    // tdf#144092: with no run to ask, the run properties come from the shape's propset
    auto xShapeProps = rXIface.query<XPropertySet>();
    assert(xShapeProps);

    mpFS->startElementNS(XML_a, XML_p);
    WriteParagraphProperties(xParagraph, -1, XML_pPr);
    WriteRunInput aInput{ .xShapePropSet = xShapeProps };
    WriteRunProperties(xShapeProps, XML_endParaRPr, aInput);
    mpFS->endElementNS(XML_a, XML_p);
}

// The alignment of a Fontwork text as the engine draws it: the shape's horizontal text anchor,
// and the stretch of its fit-to-size setting, which the paragraphs do not carry.
static std::optional<style::ParagraphAdjust>
lcl_FontworkParagraphAdjust(const Reference<XPropertySet>& rXPropSet)
{
    drawing::TextHorizontalAdjust eAdjust = drawing::TextHorizontalAdjust_CENTER;
    if (!(rXPropSet->getPropertyValue(u"TextHorizontalAdjust"_ustr) >>= eAdjust))
        return std::nullopt;
    switch (eAdjust)
    {
        case drawing::TextHorizontalAdjust_LEFT:
            return style::ParagraphAdjust_LEFT;
        case drawing::TextHorizontalAdjust_RIGHT:
            return style::ParagraphAdjust_RIGHT;
        case drawing::TextHorizontalAdjust_BLOCK:
        {
            drawing::TextFitToSizeType eFit = drawing::TextFitToSizeType_NONE;
            rXPropSet->getPropertyValue(u"TextFitToSize"_ustr) >>= eFit;
            if (eFit == drawing::TextFitToSizeType_ALLLINES
                || eFit == drawing::TextFitToSizeType_PROPORTIONAL)
                return style::ParagraphAdjust_STRETCH;
            return style::ParagraphAdjust_BLOCK;
        }
        default:
            return style::ParagraphAdjust_CENTER;
    }
}

// The alignment of a paragraph of a Writer text: ParaAdjust, and ParaLastLineAdjust, which
// makes a justified paragraph a distributed one.
namespace
{
struct ParaAdjustPair
{
    sal_Int16 nAdjust = sal_Int16(style::ParagraphAdjust_LEFT);
    sal_Int16 nLastLine = sal_Int16(style::ParagraphAdjust_LEFT);
};
}

// The alignment of every paragraph of a text, in order.
static std::vector<ParaAdjustPair> lcl_CollectParaAdjust(const Reference<text::XText>& rXText)
{
    std::vector<ParaAdjustPair> aOut;
    Reference<container::XEnumerationAccess> xParaAccess(rXText, UNO_QUERY);
    if (!xParaAccess.is())
        return aOut;
    Reference<container::XEnumeration> xParaEnum(xParaAccess->createEnumeration());
    while (xParaEnum->hasMoreElements())
    {
        Reference<XPropertySet> xPara(xParaEnum->nextElement(), UNO_QUERY);
        ParaAdjustPair aPair;
        if (xPara.is())
        {
            xPara->getPropertyValue(u"ParaAdjust"_ustr) >>= aPair.nAdjust;
            xPara->getPropertyValue(u"ParaLastLineAdjust"_ustr) >>= aPair.nLastLine;
        }
        aOut.push_back(aPair);
    }
    return aOut;
}

// Sets the alignment of every paragraph of a text from the collected values.
static void lcl_ApplyParaAdjust(const Reference<text::XText>& rXText,
                                const std::vector<ParaAdjustPair>& rValues)
{
    Reference<container::XEnumerationAccess> xParaAccess(rXText, UNO_QUERY);
    if (!xParaAccess.is())
        return;
    Reference<container::XEnumeration> xParaEnum(xParaAccess->createEnumeration());
    size_t nIndex = 0;
    while (xParaEnum->hasMoreElements() && nIndex < rValues.size())
    {
        Reference<XPropertySet> xPara(xParaEnum->nextElement(), UNO_QUERY);
        if (xPara.is())
        {
            xPara->setPropertyValue(u"ParaAdjust"_ustr, Any(rValues[nIndex].nAdjust));
            xPara->setPropertyValue(u"ParaLastLineAdjust"_ustr, Any(rValues[nIndex].nLastLine));
        }
        ++nIndex;
    }
}

// The paragraph alignment a Writer text box gets for the alignment of a Fontwork: the stretched
// alignment is a justified paragraph with a justified last line, which Word distributes.
static ParaAdjustPair lcl_WriterParaAdjustOfFontwork(style::ParagraphAdjust eAdjust)
{
    ParaAdjustPair aPair;
    if (eAdjust == style::ParagraphAdjust_STRETCH)
    {
        aPair.nAdjust = sal_Int16(style::ParagraphAdjust_BLOCK);
        aPair.nLastLine = sal_Int16(style::ParagraphAdjust_BLOCK);
    }
    else
        aPair.nAdjust = sal_Int16(eAdjust);
    return aPair;
}

namespace
{
// Whether any run of the text stands for a field. A field shows what the document works out for
// it, which can be nothing at all, so a text that reads as empty can still hold one.
bool lcl_HasTextField(const Reference<XText>& rXText)
{
    Reference<XEnumerationAccess> xParagraphs(rXText, UNO_QUERY);
    if (!xParagraphs.is())
        return false;

    try
    {
        Reference<XEnumeration> xParagraphEnum(xParagraphs->createEnumeration());
        while (xParagraphEnum.is() && xParagraphEnum->hasMoreElements())
        {
            Reference<XEnumerationAccess> xRuns(xParagraphEnum->nextElement(), UNO_QUERY);
            if (!xRuns.is())
                continue;
            Reference<XEnumeration> xRunEnum(xRuns->createEnumeration());
            while (xRunEnum.is() && xRunEnum->hasMoreElements())
            {
                Reference<XPropertySet> xRun(xRunEnum->nextElement(), UNO_QUERY);
                OUString aPortionType;
                if (xRun.is() && (xRun->getPropertyValue(u"TextPortionType"_ustr) >>= aPortionType)
                    && aPortionType == "TextField")
                    return true;
            }
        }
    }
    catch (const cpo::uno::Exception&)
    {
        TOOLS_WARN_EXCEPTION("oox", "looking for a field in the text of a shape");
    }

    return false;
}
}

void DrawingML::WriteText(const Reference<XInterface>& rXIface, bool bBodyPr, bool bText,
                          sal_Int32 nXmlNamespace, bool bWritePropertiesAsLstStyles,
                          const Reference<XPropertySet>& rXListStyle)
{
    // ToDo: Fontwork in DOCX
    uno::Reference<XText> xXText(rXIface, UNO_QUERY);
    if( !xXText.is() )
        return;

    uno::Reference<drawing::XShape> xShape(rXIface, UNO_QUERY);
    uno::Reference<XPropertySet> rXPropSet(rXIface, UNO_QUERY);

    bool bIsFontworkShape(IsFontworkShape(rXPropSet));
    if (bIsFontworkShape)
    {
        moFontworkParaAdjust = lcl_FontworkParagraphAdjust(rXPropSet);
        mbFontworkRunColorsFollowShape = FontworkHelpers::runColorsFollowShape(xXText, rXPropSet);
    }
    comphelper::ScopeGuard aParaAdjustGuard([this]() {
        moFontworkParaAdjust.reset();
        mbFontworkRunColorsFollowShape = false;
    });

    sal_Int32 nLeft = mconstDefaultLeftRightInset;
    sal_Int32 nRight = mconstDefaultLeftRightInset;
    sal_Int32 nTop = mconstDefaultTopBottomInset;
    sal_Int32 nBottom = mconstDefaultTopBottomInset;

    // top inset looks a bit different compared to ppt export
    // check if something related doesn't work as expected
    if (GetProperty(rXPropSet, u"TextLeftDistance"_ustr))
        mAny >>= nLeft;
    if (GetProperty(rXPropSet, u"TextRightDistance"_ustr))
        mAny >>= nRight;
    if (GetProperty(rXPropSet, u"TextUpperDistance"_ustr))
        mAny >>= nTop;
    if (GetProperty(rXPropSet, u"TextLowerDistance"_ustr))
        mAny >>= nBottom;

    // Fontwork shapes in LO ignore insets in rendering, Word interprets them.
    if (GetDocumentType() == DOCUMENT_DOCX && bIsFontworkShape)
    {
        nLeft = 0;
        nRight = 0;
        nTop = 0;
        nBottom = 0;
    }

    if (bBodyPr)
    {
        WriteBodyProps(rXIface, nXmlNamespace, bIsFontworkShape, nTop, nBottom, nLeft, nRight);
    }
    else
    {
        mpFS->singleElementNS(XML_a, XML_bodyPr);
    } // end of bodyPr

    if (rXListStyle.is())
    {
        mpFS->startElementNS(XML_a, XML_lstStyle);
        WriteListStyleLevel(rXListStyle, XML_lvl1pPr, -1);
        mpFS->endElementNS(XML_a, XML_lstStyle);
    }

    Reference< XEnumerationAccess > access( xXText, UNO_QUERY );
    // The list styles of a master live on its first paragraph, so they are read from the text
    // even where the text itself stays out of the file.
    if( !access.is() || (!bText && !bWritePropertiesAsLstStyles) )
        return;

    Reference< XEnumeration > enumeration( access->createEnumeration() );
    if( !enumeration.is() )
        return;

    SdrObject* pSdrObject = xShape.is() ? SdrObject::getSdrObjectFromXShape(xShape) : nullptr;
    const SdrTextObj* pTxtObj = DynCastSdrTextObj( pSdrObject );
    if (pTxtObj && mpTextExport)
    {
        std::vector<FontworkHelpers::RunProps> aOldRunColors;
        std::vector<FontworkHelpers::RunProps> aOldRunAttrs;
        std::vector<ParaAdjustPair> aOldParaAdjust;
        std::vector<FontworkHelpers::FontworkRun> aFontworkRuns;
        // Install cleanup before the first temporary change, including changes made while
        // preparing the export. Keep the groups independent if restoring one of them fails.
        comphelper::ScopeGuard aRestoreParaAdjust([&] {
            if (aOldParaAdjust.empty())
                return;
            try
            {
                lcl_ApplyParaAdjust(xXText, aOldParaAdjust);
            }
            catch (...)
            {
                TOOLS_WARN_EXCEPTION("oox", "restoring Fontwork paragraph alignment");
            }
        });
        comphelper::ScopeGuard aRestoreRunColors([&] {
            try
            {
                FontworkHelpers::applyRunProps(aOldRunColors);
            }
            catch (...)
            {
                TOOLS_WARN_EXCEPTION("oox", "restoring Fontwork run colours");
            }
        });
        comphelper::ScopeGuard aRestoreRunAttrs([&] {
            try
            {
                FontworkHelpers::applyRunProps(aOldRunAttrs);
            }
            catch (...)
            {
                TOOLS_WARN_EXCEPTION("oox", "restoring Fontwork run attributes");
            }
        });
        if (bIsFontworkShape)
        {
            // Word aligns the text of a WordArt by its paragraphs; the engine aligns a Fontwork
            // by the shape. The paragraphs take the shape's alignment while they are written.
            if (moFontworkParaAdjust)
            {
                aOldParaAdjust = lcl_CollectParaAdjust(xXText);
                lcl_ApplyParaAdjust(xXText, std::vector<ParaAdjustPair>(
                                                aOldParaAdjust.size(),
                                                lcl_WriterParaAdjustOfFontwork(*moFontworkParaAdjust)));
            }
            // Users may have set the character fill properties for more convenient editing.
            // Save the properties of every run before changing them for Fontwork export.
            FontworkHelpers::collectRunProps(xXText, FontworkHelpers::aFontworkCharColorNames,
                                             aOldRunColors);
            // Word has properties for abc-transform in the run properties of the text of the shape.
            // Writer has the Fontwork properties as shape properties. Create the character fill
            // properties needed for export from the shape fill properties and apply them to all
            // runs, except a run with a colour of its own, which keeps it. The runs are taken
            // once, before anything changes them, since equal runs merge.
            FontworkHelpers::collectFontworkRuns(xXText, rXPropSet, aFontworkRuns);
            std::vector<beans::PropertyValue> aExportCharFillPropVec;
            FontworkHelpers::createCharFillPropsFromShape(rXPropSet, aExportCharFillPropVec);
            FontworkHelpers::applyPropsToFontworkRuns(aExportCharFillPropVec, aFontworkRuns,
                                                      /*bSkipOwnColor*/ true);
            // Import has converted some items from CharInteropGrabBag to fill and line
            // properties of the shape. For export we convert them back because users might have
            // changed them. And we create them in case we come from an odt document. A run with
            // a colour of its own keeps the outline and does without the text fill.
            std::vector<beans::PropertyValue> aUpdatePropVec;
            FontworkHelpers::createCharInteropGrabBagUpdatesFromShapeProps(rXPropSet, aUpdatePropVec);
            FontworkHelpers::applyUpdatesToFontworkRunGrabBags(aUpdatePropVec, aFontworkRuns);
            // The Fontwork renderer draws every run with the character attributes of the shape;
            // the runs take them while they are written, and get their own back afterwards.
            FontworkHelpers::collectRunProps(xXText, FontworkHelpers::aFontworkCharAttrNames,
                                             aOldRunAttrs);
            std::vector<beans::PropertyValue> aShapeCharAttrVec;
            FontworkHelpers::createCharAttrPropsFromShape(rXPropSet, aShapeCharAttrVec);
            // Word lays the text out at its font size and wraps it at the box, the engine fits
            // it to the box: the runs get the height at which the longest line fits the width
            if (GetDocumentType() == DOCUMENT_DOCX)
            {
                const float fFittedHeight = FontworkHelpers::fittedCharHeight(rXPropSet);
                for (beans::PropertyValue& rProp : aShapeCharAttrVec)
                {
                    if (rProp.Name == "CharHeight")
                        rProp.Value <<= fFittedHeight;
                }
            }
            FontworkHelpers::applyPropsToFontworkRuns(aShapeCharAttrVec, aFontworkRuns,
                                                      /*bSkipOwnColor*/ false);
        }

        std::optional<OutlinerParaObject> pParaObj;

        /*
        #i13885#
        When the object is actively being edited, that text is not set into
        the objects normal text object, but lives in a separate object.
        */
        if (pTxtObj->IsTextEditActive())
        {
            pParaObj = pTxtObj->CreateEditOutlinerParaObject();
        }
        else if (pTxtObj->GetOutlinerParaObject())
            pParaObj = *pTxtObj->GetOutlinerParaObject();

        if (pParaObj)
        {
            // this is reached only in case some text is attached to the shape
            mpTextExport->WriteOutliner(*pParaObj);
        }

        if (bIsFontworkShape)
        {
            FontworkHelpers::applyRunProps(aOldRunAttrs);
            aRestoreRunAttrs.dismiss();
            FontworkHelpers::applyRunProps(aOldRunColors);
            aRestoreRunColors.dismiss();
            lcl_ApplyParaAdjust(xXText, aOldParaAdjust);
            aRestoreParaAdjust.dismiss();
        }
        return;
    }

    bool bOverridingCharHeight = false;
    sal_Int32 nCharHeight = -1;
    bool bFirstParagraph = true;

    // A shape whose text is one field reads as having no text while the field shows nothing, and
    // the field is part of the shape all the same, so its paragraphs are written.
    if (xXText->getString().isEmpty() && !lcl_HasTextField(xXText))
    {
        if (bText)
            WriteTextlessParagraph(rXIface);
        return;
    }

    sal_Int32 nParagraphIndex(0);

    while( enumeration->hasMoreElements() )
    {
        Reference< XTextContent > paragraph;
        Any any ( enumeration->nextElement() );

        if( any >>= paragraph)
        {
            // A shape of a Diagram can represent several Points, their paragraphs one after the
            // other. Only the paragraphs that represent the Point being written belong in it.
            const bool bOtherPoint(
                isDiagramModelTextExport() && mnDiagramModelTextParagraph >= 0
                && (nParagraphIndex < mnDiagramModelTextParagraph
                    || nParagraphIndex
                           >= mnDiagramModelTextParagraph + mnDiagramModelTextParagraphCount));
            nParagraphIndex++;

            if (bOtherPoint)
                continue;

            if (bFirstParagraph && bWritePropertiesAsLstStyles && !rXListStyle.is())
                WriteLstStyles(paragraph, bOverridingCharHeight, nCharHeight, rXPropSet);

            if (!bText)
                return;

            WriteParagraph(paragraph, bOverridingCharHeight, nCharHeight, rXPropSet);
            bFirstParagraph = false;
        }
    }
}

void DrawingML::WritePresetShape( const OString& pShape , std::vector< std::pair<sal_Int32,sal_Int32>> & rAvList )
{
    mpFS->startElementNS(XML_a, XML_prstGeom, XML_prst, pShape);
    if ( !rAvList.empty() )
    {

        mpFS->startElementNS(XML_a, XML_avLst);
        for (auto const& elem : rAvList)
        {
            OString sName = "adj" + ( ( elem.first > 0 ) ? OString::number(elem.first) : OString() );
            OString sFmla = "val " + OString::number( elem.second );

            mpFS->singleElementNS(XML_a, XML_gd, XML_name, sName, XML_fmla, sFmla);
        }
        mpFS->endElementNS( XML_a, XML_avLst );
    }
    else
        mpFS->singleElementNS(XML_a, XML_avLst);

    mpFS->endElementNS(  XML_a, XML_prstGeom );
}

void DrawingML::WritePresetShape( const OString& pShape )
{
    mpFS->startElementNS(XML_a, XML_prstGeom, XML_prst, pShape);
    mpFS->singleElementNS(XML_a, XML_avLst);
    mpFS->endElementNS(  XML_a, XML_prstGeom );
}

static std::map< OString, std::vector<OString> > lcl_getAdjNames()
{
    std::map< OString, std::vector<OString> > aRet;

    OUString aPath(u"$BRAND_BASE_DIR/" LIBO_SHARE_FOLDER "/filter/oox-drawingml-adj-names"_ustr);
    rtl::Bootstrap::expandMacros(aPath);
    SvFileStream aStream(aPath, StreamMode::READ);
    if (aStream.GetError() != ERRCODE_NONE)
        SAL_WARN("oox.shape", "failed to open oox-drawingml-adj-names");
    OStringBuffer aLine;
    while (aStream.ReadLine(aLine))
    {
        sal_Int32 nIndex = 0;
        // Each line is in a "key\tvalue" format: read the key, the rest is the value.
        OString aKey( o3tl::getToken(aLine, 0, '\t', nIndex) );
        if (nIndex >= 0)
        {
            OString aValue( std::string_view(aLine).substr(nIndex) );
            aRet[aKey].push_back(aValue);
        }
        else
        {
            SAL_WARN("oox.shape", "skipping invalid line: " << std::string_view(aLine));
        }
    }
    return aRet;
}

void DrawingML::WritePresetShape( const OString& pShape, MSO_SPT eShapeType, bool bPredefinedHandlesUsed, const PropertyValue& rProp )
{
    static std::map< OString, std::vector<OString> > aAdjMap = lcl_getAdjNames();
    // If there are predefined adj names for this shape type, look them up now.
    std::vector<OString> aAdjustments;
    auto it = aAdjMap.find(pShape);
    if (it != aAdjMap.end())
        aAdjustments = it->second;

    mpFS->startElementNS(XML_a, XML_prstGeom, XML_prst, pShape);
    mpFS->startElementNS(XML_a, XML_avLst);

    Sequence< drawing::EnhancedCustomShapeAdjustmentValue > aAdjustmentSeq;
    if ( ( rProp.Value >>= aAdjustmentSeq )
         && eShapeType != mso_sptActionButtonForwardNext  // we have adjustments values for these type of shape, but MSO doesn't like them
         && eShapeType != mso_sptActionButtonBackPrevious // so they are now disabled
         && pShape != "rect" //some shape types are commented out in pCustomShapeTypeTranslationTable[] & are being defaulted to rect & rect does not have adjustment values/name.
        )
    {
        SAL_INFO("oox.shape", "adj seq len: " << aAdjustmentSeq.getLength());
        sal_Int32 nAdjustmentsWhichNeedsToBeConverted = 0;
        if ( bPredefinedHandlesUsed )
            EscherPropertyContainer::LookForPolarHandles( eShapeType, nAdjustmentsWhichNeedsToBeConverted );

        sal_Int32 nValue, nLength = aAdjustmentSeq.getLength();
        // aAdjustments will give info about the number of adj values for a particular geometry. For example for hexagon aAdjustments.size() will be 2 and for circular arrow it will be 5 as per lcl_getAdjNames.
        // Sometimes there are more values than needed, so we ignore the excessive ones.
        if (aAdjustments.size() <= o3tl::make_unsigned(nLength))
        {
            for (sal_Int32 i = 0; i < static_cast<sal_Int32>(aAdjustments.size()); i++)
            {
                if( EscherPropertyContainer::GetAdjustmentValue( aAdjustmentSeq[ i ], i, nAdjustmentsWhichNeedsToBeConverted, nValue ) )
                {
                    // If the document model doesn't have an adjustment name (e.g. shape was created from VML), then take it from the predefined list.
                    OString aAdjName = aAdjustmentSeq[i].Name.isEmpty()
                                           ? aAdjustments[i]
                                           : aAdjustmentSeq[i].Name.toUtf8();

                    mpFS->singleElementNS( XML_a, XML_gd,
                                       XML_name, aAdjName,
                                       XML_fmla, "val " + OString::number(nValue));
                }
            }
        }
    }

    mpFS->endElementNS( XML_a, XML_avLst );
    mpFS->endElementNS(  XML_a, XML_prstGeom );
}

namespace // helpers for DrawingML::WriteCustomGeometry
{
sal_Int32
FindNextCommandEndSubpath(const sal_Int32 nStart,
                          const cpo::uno::Sequence<drawing::EnhancedCustomShapeSegment>& rSegments)
{
    sal_Int32 i = nStart < 0 ? 0 : nStart;
    while (i < rSegments.getLength() && rSegments[i].Command != ENDSUBPATH)
        i++;
    return i;
}

bool HasCommandInSubPath(const sal_Int16 nCommand, const sal_Int32 nFirst, const sal_Int32 nLast,
                         const cpo::uno::Sequence<drawing::EnhancedCustomShapeSegment>& rSegments)
{
    for (sal_Int32 i = nFirst < 0 ? 0 : nFirst; i <= nLast && i < rSegments.getLength(); i++)
    {
        if (rSegments[i].Command == nCommand)
            return true;
    }
    return false;
}

// Ellipse is given by radii fwR and fhR and center (fCx|fCy). The ray from center through point RayP
// intersects the ellipse in point S and this point S has angle fAngleDeg in degrees.
void getEllipsePointAndAngleFromRayPoint(double& rfAngleDeg, double& rfSx, double& rfSy,
                                         const double fWR, const double fHR, const double fCx,
                                         const double fCy, const double fRayPx, const double fRayPy)
{
    if (basegfx::fTools::equalZero(fWR) || basegfx::fTools::equalZero(fHR))
    {
        rfSx = fCx; // needed for getting new 'current point'
        rfSy = fCy;
    }
    else
    {
        // center ellipse at origin, stretch in y-direction to circle, flip to Math orientation
        // and get angle
        double fCircleMathAngle = atan2(-fWR / fHR * (fRayPy - fCy), fRayPx - fCx);
        // use angle for intersection point on circle and stretch back to ellipse
        double fPointMathEllipse_x = fWR * cos(fCircleMathAngle);
        double fPointMathEllipse_y = fHR * sin(fCircleMathAngle);
        // get angle of intersection point on ellipse
        double fEllipseMathAngle = atan2(fPointMathEllipse_y, fPointMathEllipse_x);
        // convert from Math to View orientation and shift ellipse back from origin
        rfAngleDeg = -basegfx::rad2deg(fEllipseMathAngle);
        rfSx = fPointMathEllipse_x + fCx;
        rfSy = -fPointMathEllipse_y + fCy;
    }
}

void getEllipsePointFromViewAngle(double& rfSx, double& rfSy, const double fWR, const double fHR,
                                  const double fCx, const double fCy, const double fViewAngleDeg)
{
    if (basegfx::fTools::equalZero(fWR) || basegfx::fTools::equalZero(fHR))
    {
        rfSx = fCx; // needed for getting new 'current point'
        rfSy = fCy;
    }
    else
    {
        double fX = cos(basegfx::deg2rad(fViewAngleDeg)) / fWR;
        double fY = sin(basegfx::deg2rad(fViewAngleDeg)) / fHR;
        double fRadius = 1.0 / std::hypot(fX, fY);
        rfSx = fCx + fRadius * cos(basegfx::deg2rad(fViewAngleDeg));
        rfSy = fCy + fRadius * sin(basegfx::deg2rad(fViewAngleDeg));
    }
}

sal_Int32 GetCustomGeometryPointValue(const css::drawing::EnhancedCustomShapeParameter& rParam,
                                      const EnhancedCustomShape2d& rCustomShape2d,
                                      const bool bReplaceGeoWidth, const bool bReplaceGeoHeight)
{
    double fValue = 0.0;
    rCustomShape2d.GetParameter(fValue, rParam, bReplaceGeoWidth, bReplaceGeoHeight);
    sal_Int32 nValue(std::lround(fValue));

    return nValue;
}

struct TextAreaRect
{
    OString left;
    OString top;
    OString right;
    OString bottom;
};

struct Guide
{
    OString sName;
    OString sFormula;
};

// An <a:ahXY> handle: the adjustments it moves, their allowed range in adjustment units, and
// the guides that hold its position in the shape's EMU extent.
struct XYHandleOut
{
    OString aGdRefX;
    OString aMinX;
    OString aMaxX;
    OString aGdRefY;
    OString aMinY;
    OString aMaxY;
    OString aPosX;
    OString aPosY;
};

// An <a:ahPolar> handle: the radius and angle adjustments it moves, their ranges, and the
// guides that hold its position in the shape's EMU extent.
struct PolarHandleOut
{
    OString aGdRefR;
    OString aMinR;
    OString aMaxR;
    OString aGdRefAng;
    OString aMinAng;
    OString aMaxAng;
    OString aPosX;
    OString aPosY;
};

// Everything the custGeom writer needs, collected before the first element is written, so that
// a shape whose conversion fails halfway can still take the plain path with resolved
// coordinates.
struct CustomGeometryPlan
{
    std::vector<Guide> aAdjustments; // <a:avLst>
    std::vector<Guide> aGuides; // <a:gdLst>, in dependency order
    std::vector<XYHandleOut> aXYHandles; // <a:ahLst>
    std::vector<PolarHandleOut> aPolarHandles;
    // Two entries (x, y) per pair of the path "Coordinates"; an empty entry means the resolved
    // number is written.
    std::vector<OString> aCoordTokens;
    TextAreaRect aTextAreaRect;
    // The arc of each elliptical quadrant, by the index of its pair: the guides of its radii
    // and of its start and swing angles.
    std::map<sal_Int32, std::array<OString, 4>> aQuadrantArcs;
    // The path is in the extent of the shape (no w and h on <a:path>): every coordinate is a
    // guide in EMU, as a shape with stretch points needs.
    bool bPathInExtent = false;
};

// The token of the x (bX) or y coordinate of pair nPairIndex, or null when the resolved
// number is written.
const OString* lcl_CoordToken(const std::vector<OString>* pCoordTokens, sal_Int32 nPairIndex,
                              bool bX)
{
    if (!pCoordTokens)
        return nullptr;
    size_t nIndex = 2 * static_cast<size_t>(nPairIndex) + (bX ? 0 : 1);
    if (nIndex >= pCoordTokens->size() || (*pCoordTokens)[nIndex].isEmpty())
        return nullptr;
    return &(*pCoordTokens)[nIndex];
}

void prepareTextArea(const EnhancedCustomShape2d& rEnhancedCustomShape2d,
                     std::vector<Guide>& rGuideList, TextAreaRect& rTextAreaRect)
{
    tools::Rectangle aTextAreaLO(rEnhancedCustomShape2d.GetTextRect());
    tools::Rectangle aLogicRectLO(rEnhancedCustomShape2d.GetLogicRect());
    if (aTextAreaLO == aLogicRectLO)
    {
        rTextAreaRect.left = "l"_ostr;
        rTextAreaRect.top = "t"_ostr;
        rTextAreaRect.right = "r"_ostr;
        rTextAreaRect.bottom = "b"_ostr;
        return;
    }
    // Flip aTextAreaLO if shape is flipped
    if (rEnhancedCustomShape2d.IsFlipHorz())
        aTextAreaLO.Move((aLogicRectLO.Center().X() - aTextAreaLO.Center().X()) * 2, 0);
    if (rEnhancedCustomShape2d.IsFlipVert())
        aTextAreaLO.Move(0, (aLogicRectLO.Center().Y() - aTextAreaLO.Center().Y()) * 2);

    Guide aGuide;
    // horizontal
    const sal_Int32 nWidth = aLogicRectLO.Right() - aLogicRectLO.Left();
    const OString sWidth = OString::number(oox::drawingml::convertHmmToEmu(nWidth));

    // left
    aGuide.sName = "textAreaLeft"_ostr;
    sal_Int32 nHelp = aTextAreaLO.Left() - aLogicRectLO.Left();
    const OString sLeft = OString::number(oox::drawingml::convertHmmToEmu(nHelp));
    aGuide.sFormula = "*/ " + sLeft + " w " + sWidth;
    rTextAreaRect.left = aGuide.sName;
    rGuideList.push_back(aGuide);

    // right
    aGuide.sName = "textAreaRight"_ostr;
    nHelp = aTextAreaLO.Right() - aLogicRectLO.Left();
    const OString sRight = OString::number(oox::drawingml::convertHmmToEmu(nHelp));
    aGuide.sFormula = "*/ " + sRight + " w " + sWidth;
    rTextAreaRect.right = aGuide.sName;
    rGuideList.push_back(aGuide);

    // vertical
    const sal_Int32 nHeight = aLogicRectLO.Bottom() - aLogicRectLO.Top();
    const OString sHeight = OString::number(oox::drawingml::convertHmmToEmu(nHeight));

    // top
    aGuide.sName = "textAreaTop"_ostr;
    nHelp = aTextAreaLO.Top() - aLogicRectLO.Top();
    const OString sTop = OString::number(oox::drawingml::convertHmmToEmu(nHelp));
    aGuide.sFormula = "*/ " + sTop + " h " + sHeight;
    rTextAreaRect.top = aGuide.sName;
    rGuideList.push_back(aGuide);

    // bottom
    aGuide.sName = "textAreaBottom"_ostr;
    nHelp = aTextAreaLO.Bottom() - aLogicRectLO.Top();
    const OString sBottom = OString::number(oox::drawingml::convertHmmToEmu(nHelp));
    aGuide.sFormula = "*/ " + sBottom + " h " + sHeight;
    rTextAreaRect.bottom = aGuide.sName;
    rGuideList.push_back(aGuide);

    return;
}

// A guide formula as ECMA-376 21.1.2.2.2 defines it: an operator followed by its operands, where
// an operand is an integer, a built-in variable, an already defined guide, or an adjustment
// declared in <a:avLst>.
bool IsValidOOXMLFormula(std::u16string_view sFormula, const std::set<OUString>& rGuideNames,
                         const std::set<OUString>& rAdjustmentNames)
{
    // Accepted Formulas
    // "val n1"
    // "abs n1"
    // "sqrt n1"
    // "min n1 n2"
    // "max n1 n2"
    // "sin n1 n2"
    // "cos n1 n2"
    // "tan n1 n2"
    // "at2 n1 n2"
    // "*/ n1 n2 n3"
    // "+- n1 n2 n3"
    // "+/ n1 n2 n3"
    // "?: n1 n2 n3"
    // "cat2 n1 n2 n3"
    // "sat2 n1 n2 n3"
    // "pin n1 n2 n3"
    // "mod n1 n2 n3"

    // Below vector contains validTokens for the 1st token based on the number of tokens in the formula. The order is: 2, 3, 4
    static const std::vector<std::set<OUString>> validTokens
        = { { u"val"_ustr, u"abs"_ustr, u"sqrt"_ustr },
            { u"min"_ustr, u"max"_ustr, u"sin"_ustr, u"cos"_ustr, u"tan"_ustr, u"at2"_ustr },
            { u"*/"_ustr, u"+-"_ustr, u"+/"_ustr, u"?:"_ustr, u"cat2"_ustr, u"sat2"_ustr,
              u"pin"_ustr, u"mod"_ustr } };
    static const std::set<OUString> builtInVariables
        = { u"w"_ustr, u"h"_ustr, u"t"_ustr, u"b"_ustr, u"l"_ustr, u"r"_ustr, u"ss"_ustr };
    const std::vector<OUString> strTokens = comphelper::string::split(sFormula, ' ');
    sal_uInt16 nSize = strTokens.size();

    if (nSize > 1 && nSize < 5)
    {
        const std::set<OUString>& rTokens = validTokens[nSize - 2];

        // Check whether the 1st token is valid
        if (rTokens.find(strTokens[0]) == rTokens.end())
            return false;

        // Check that the remaining tokens are numbers, built-in variables, guides or adjustments
        for (sal_Int16 i = 1; i < nSize; i++)
        {
            OUString sVal = strTokens[i];
            sal_Int64 nVal = sVal.toInt64();
            if (builtInVariables.find(sVal) == builtInVariables.end()
                && rGuideNames.find(sVal) == rGuideNames.end()
                && rAdjustmentNames.find(sVal) == rAdjustmentNames.end()
                && OUString::number(nVal) != sVal)
                return false;
        }
        return true;
    }
    return false;
}

bool IsValidOOXMLFormula(std::u16string_view sFormula, const std::set<OUString>& rGuideNames)
{
    static const std::set<OUString> aNoAdjustments;
    return IsValidOOXMLFormula(sFormula, rGuideNames, aNoAdjustments);
}

// Converts a custom shape's ODF "Equations" to OOXML guide formulas from the parsed expression
// tree (FunctionParser). At that level the structure of an equation is still intact, so the
// angle-conversion idiom X*(pi/c) can be recognised and reconciled to the 60000ths of a degree
// OOXML uses, and width/height/left/top/right/bottom can be written in the coordinate space of
// the path.
using EnhancedCustomShape::ExpressionNode;
using ExpressionFunct = EnhancedCustomShape::ExpressionFunct;

// How an adjustment value is stored in <a:avLst>. The presets store a value that a handle moves
// along x as a fraction of the width in 1/100000, along y as a fraction of the height, and a
// radius as a fraction of the smaller side; PowerPoint writes back a dragged handle in these
// units. A value that only equations use is stored like an x value, so that a fractional ODF
// modifier keeps its precision. An angle stays a plain value until it is stored in 60000ths of a
// degree for a polar handle.
enum class AdjustmentKind
{
    Free,
    BoundX,
    BoundY,
    Radius,
    Angle
};

struct AdjustmentInfo
{
    AdjustmentKind eKind = AdjustmentKind::Free;
    bool bConflict = false; // bound in two different ways, so no handle may drive it
    // For an angle: the c of the X*(pi/c) idiom every use of it has, which makes it storable
    // in 60000ths of a degree; 0 when it stays a plain value.
    double fAngleConst = 0.0;
};

// The divisor that turns the stored 1/100000 fraction back into path units, or 0 for a plain
// value.
sal_Int32 lcl_AdjustmentScale(AdjustmentKind eKind, sal_Int32 nViewBoxWidth,
                              sal_Int32 nViewBoxHeight)
{
    switch (eKind)
    {
        case AdjustmentKind::BoundY:
            return nViewBoxHeight;
        case AdjustmentKind::Radius:
            return std::min(nViewBoxWidth, nViewBoxHeight);
        case AdjustmentKind::Angle:
            return 0;
        default:
            return nViewBoxWidth;
    }
}

// OOXML angles use 60000 units per degree. 34377468 / 10 approximates
// 180 * 60000 / pi, keeping the operands integral; its reciprocal converts to radians.
constexpr std::string_view sRadiansToOoxmlAngle = "34377468 10";
constexpr std::string_view sOoxmlAngleToRadians = "10 34377468";

enum class EqState : sal_Int8
{
    NotEmitted,
    Emitting,
    Done
};

// Carries the guides built so far while one expression tree is walked.
struct OoxmlEqContext
{
    std::vector<Guide>& rGuides; // <a:gdLst> guides, in dependency order
    std::set<sal_Int32>& rUsedAdjustments; // adjustment indices referenced
    std::vector<OString>& rEqNames; // source equation index -> its OOXML token
    std::vector<bool>& rEqIsAngle; // source equation index -> token is an angle (60000ths)
    // Adjustments that a polar handle drives as an angle. These are stored in OOXML 60000ths of
    // a degree, not in ODF degrees, so the degree idiom that consumes them emits the bare
    // adjustment instead of a conversion (see lcl_TryEmitAngle60000).
    const std::set<sal_Int32>& rAngleAdjustments60000;
    std::map<OString, OString>& rGuideByFormula; // formula -> guide name, to reuse equal guides
    // The path coordinate space (<a:path w h>). ODF left/top/right/bottom/width/height are
    // emitted as literals in this space, because the OOXML built-in guides l/t/r/b/w/h resolve
    // to the shape's EMU extent, which is not the space the path coordinates are in.
    sal_Int32 nViewBoxWidth = 0;
    sal_Int32 nViewBoxHeight = 0;
    bool bFailed = false;
    // why, for the log
    OString aFailure{};
    void fail(const char* pWhy)
    {
        bFailed = true;
        if (aFailure.isEmpty())
            aFailure = OString(pWhy);
    }
    // How each adjustment is stored in <a:avLst> (see AdjustmentKind); null for plain values.
    const std::vector<AdjustmentInfo>* pAdjustmentInfo = nullptr;
    // A shape that came from OOXML keeps what Office gave it: its adjustment values are
    // written as they are, logwidth and logheight are the built-in w and h they were read
    // from, and the positions of its handles and glue points are in the extent of the shape
    // already.
    bool bRawAdjustments = false;
    // The parsed equations, so that an arc can look at the shape of an angle equation.
    const std::vector<std::shared_ptr<ExpressionNode>>* pNodes = nullptr;
    // The EMU of one unit of the shape's logical size (logwidth, logheight): 360 for 1/100 mm,
    // 635 for the twips of a text document.
    sal_Int32 nEmuPerLogicUnit = 360;
    // Track equation emission so that a reference to a later equation emits it first,
    // and a reference to an equation being emitted detects a cycle.
    std::vector<EqState>* pEqState = nullptr;
    // A shape with a stretch point on an axis is scaled on that axis by its shorter side (the
    // built-in ss) instead of by w or h, and a coordinate at the far edge of the view box moves
    // to the far edge of the shape; the path is then written in the extent of the shape.
    bool bStretched = false;
    OString aScaleX = "w"_ostr;
    OString aScaleY = "h"_ostr;
    // The formula of a length in the path's space as EMU of the shape.
    OString extentFormula(std::string_view rToken, bool bX) const
    {
        return OString::Concat("*/ ") + rToken + " " + (bX ? aScaleX : aScaleY) + " "
               + OString::number(bX ? nViewBoxWidth : nViewBoxHeight);
    }
    OString extentToken(std::string_view rToken, bool bX)
    {
        return addGuide(extentFormula(rToken, bX));
    }
    // The far edge of the view box, in the path's space, for a stretched axis: w scaled back
    // by the shorter side, as the engine evaluates right and bottom.
    OString edgeFormula(bool bX) const
    {
        return OString::Concat("*/ ") + std::string_view(bX ? "w " : "h ")
               + OString::number(bX ? nViewBoxWidth : nViewBoxHeight) + " ss";
    }
    OString edgeToken(bool bX)
    {
        if ((bX ? aScaleX : aScaleY) != "ss")
            return OString::number(bX ? nViewBoxWidth : nViewBoxHeight);
        return addGuide(edgeFormula(bX));
    }
    // Whether a token is the guide of the far edge of a stretched axis.
    bool isEdgeToken(std::string_view rToken, bool bX) const
    {
        if ((bX ? aScaleX : aScaleY) != "ss")
            return false;
        std::map<OString, OString>::const_iterator it = rGuideByFormula.find(edgeFormula(bX));
        return it != rGuideByFormula.end() && it->second == rToken;
    }

    // The path-space token of an adjustment: the guide that scales the stored 1/100000 fraction
    // back to path units, or the bare adjustment for a plain value.
    OString adjustmentToken(sal_Int32 nIndex)
    {
        if (nIndex < 0)
        {
            fail("adjustment without index");
            return "0"_ostr;
        }
        rUsedAdjustments.insert(nIndex);
        const OString aName = "adj" + OString::number(nIndex + 1);
        if (bRawAdjustments || !pAdjustmentInfo
            || o3tl::make_unsigned(nIndex) >= pAdjustmentInfo->size())
            return aName;
        const sal_Int32 nScale
            = lcl_AdjustmentScale((*pAdjustmentInfo)[nIndex].eKind, nViewBoxWidth, nViewBoxHeight);
        if (nScale == 0)
        {
            // An angle stored in 60000ths of a degree, used as a plain number: its value in
            // the unit the idiom X*(pi/c) gives it. A half turn is pi radians, or
            // 180 * 60000 = 10800000 OOXML angle units.
            if (rAngleAdjustments60000.count(nIndex) > 0)
                return addGuide("*/ " + aName + " "
                                + OString::number(static_cast<sal_Int32>(
                                      std::lround((*pAdjustmentInfo)[nIndex].fAngleConst)))
                                + " 10800000");
            return aName;
        }
        // OOXML length adjustments are fractions with 100000 representing the full size.
        return addGuide("*/ " + aName + " " + OString::number(nScale) + " 100000");
    }

    // Appends a guide for the formula and returns its name ("f<n>"). Guides are functional, so
    // an equal formula reuses the existing guide; as guides are built bottom-up this
    // deduplicates whole sub-expressions.
    OString addGuide(const OString& rFormula)
    {
        std::map<OString, OString>::const_iterator it = rGuideByFormula.find(rFormula);
        if (it != rGuideByFormula.end())
            return it->second;
        OString aName = "f" + OString::number(rGuides.size());
        rGuides.push_back({ aName, rFormula });
        rGuideByFormula.emplace(rFormula, aName);
        return aName;
    }
};

OString lcl_EmitOoxmlNode(const ExpressionNode* pNode, OoxmlEqContext& rCtx);
OString lcl_PlainTokenOfEquation(sal_Int32 nEquation, OoxmlEqContext& rCtx);
void lcl_EmitEquation(sal_Int32 nEquation, OoxmlEqContext& rCtx);
OString lcl_HandleParameterToken(const drawing::EnhancedCustomShapeParameter& rParam,
                                 OoxmlEqContext& rCtx);
bool lcl_IsNumberToken(std::string_view rToken);
OString lcl_PathUnitToken(const drawing::EnhancedCustomShapeParameter& rParam, bool bX,
                          OoxmlEqContext& rCtx);

// Writes fValue as the fraction rNumerator / rDenominator with integer parts, using the smallest
// power of ten (up to 100000) as the denominator that represents the value exactly enough, or
// the closest fraction with a denominator of at most a million for a value that is no decimal
// fraction. Returns false when the numerator does not fit a 32-bit integer.
bool lcl_ConstantAsFraction(double fValue, sal_Int32& rNumerator, sal_Int32& rDenominator);

// A guide operand has to be an integer. A whole number is written as it is; any other value
// becomes a guide that divides a whole number by a power of ten.
OString lcl_EmitConstant(double fValue, OoxmlEqContext& rCtx)
{
    const double fRounded = std::round(fValue);
    if (std::fabs(fRounded) > 2147483647.0)
    {
        rCtx.fail("constant too large");
        return "0"_ostr;
    }
    if (std::fabs(fValue - fRounded) <= 1e-7)
        return OString::number(static_cast<sal_Int32>(fRounded));
    sal_Int32 nNumerator = 0;
    sal_Int32 nDenominator = 1;
    if (!lcl_ConstantAsFraction(fValue, nNumerator, nDenominator))
    {
        rCtx.fail("constant is not a fraction of whole numbers");
        return "0"_ostr;
    }
    return rCtx.addGuide("*/ " + OString::number(nNumerator) + " 1 "
                         + OString::number(nDenominator));
}

bool lcl_ConstantAsFraction(double fValue, sal_Int32& rNumerator, sal_Int32& rDenominator)
{
    sal_Int32 nDenominator = 1;
    for (int i = 0; i < 5; ++i)
    {
        const double fScaled = fValue * nDenominator;
        if (std::fabs(fScaled - std::round(fScaled)) < 1e-7)
            break;
        nDenominator *= 10;
    }
    double fNumerator = std::round(fValue * nDenominator);
    if (std::fabs(fNumerator / nDenominator - fValue) > 1e-9 * std::max(1.0, std::fabs(fValue)))
    {
        // Not a decimal fraction, pi for one: the continued fraction of the value gives the
        // closest fraction with a denominator of at most a million.
        double fRest = std::fabs(fValue);
        sal_Int64 nP0 = 0, nQ0 = 1, nP1 = 1, nQ1 = 0;
        for (int i = 0; i < 40; ++i)
        {
            const double fTerm = std::floor(fRest);
            if (fTerm > 2147483647.0 || (nQ1 > 0 && fTerm > 1000000.0))
                break;
            const sal_Int64 nP2 = static_cast<sal_Int64>(fTerm) * nP1 + nP0;
            const sal_Int64 nQ2 = static_cast<sal_Int64>(fTerm) * nQ1 + nQ0;
            if (nQ2 > 1000000 || nP2 > 2147483647)
                break;
            nP0 = nP1; nQ0 = nQ1; nP1 = nP2; nQ1 = nQ2;
            const double fFraction = fRest - fTerm;
            if (fFraction < 1e-12
                || std::fabs(static_cast<double>(nP1) / nQ1 - std::fabs(fValue)) < 1e-9)
                break;
            fRest = 1.0 / fFraction;
        }
        if (nQ1 == 0)
            return false;
        fNumerator = fValue < 0 ? -static_cast<double>(nP1) : static_cast<double>(nP1);
        nDenominator = static_cast<sal_Int32>(nQ1);
    }
    if (std::fabs(fNumerator) > 2147483647.0)
        return false;
    rNumerator = static_cast<sal_Int32>(fNumerator);
    rDenominator = nDenominator;
    return true;
}

// Is p the sub-expression "pi / <const>"? Returns the constant in rConst.
bool lcl_IsPiOverConst(const ExpressionNode* p, double& rConst)
{
    if (p && p->getType() == ExpressionFunct::BinaryDiv)
    {
        const ExpressionNode* pNum = p->getChild(0);
        const ExpressionNode* pDen = p->getChild(1);
        if (pNum && pDen && pNum->getType() == ExpressionFunct::EnumPi && pDen->isConstant())
        {
            rConst = (*pDen)();
            return true;
        }
    }
    return false;
}

// If pArg is a radians angle of the form X*(pi/c) or (pi*X)/c, returns the angle argument X and
// sets rConst = c; otherwise returns nullptr. This is the ODF idiom for an angle, the only form
// OOXML can re-express.
const ExpressionNode* lcl_GetAngleIdiomArg(const ExpressionNode* pArg, double& rConst)
{
    rConst = 0.0;
    if (pArg && pArg->getType() == ExpressionFunct::BinaryMul)
    {
        if (lcl_IsPiOverConst(pArg->getChild(0), rConst))
            return pArg->getChild(1);
        if (lcl_IsPiOverConst(pArg->getChild(1), rConst))
            return pArg->getChild(0);
    }
    else if (pArg && pArg->getType() == ExpressionFunct::BinaryDiv)
    {
        const ExpressionNode* pNum = pArg->getChild(0);
        const ExpressionNode* pDen = pArg->getChild(1);
        if (pNum && pDen && pDen->isConstant() && pNum->getType() == ExpressionFunct::BinaryMul)
        {
            const ExpressionNode* pA = pNum->getChild(0);
            const ExpressionNode* pB = pNum->getChild(1);
            const ExpressionNode* pX = nullptr;
            if (pA && pA->getType() == ExpressionFunct::EnumPi)
                pX = pB;
            else if (pB && pB->getType() == ExpressionFunct::EnumPi)
                pX = pA;
            if (pX)
            {
                rConst = (*pDen)();
                return pX;
            }
        }
    }
    return nullptr;
}

// Emits the X of the angle idiom X*(pi/c) in 60000ths of a degree. A sum or difference is
// converted term by term, so that an adjustment stored in 60000ths stays the bare adjustment
// (the token its polar handle writes back to) next to a constant that is scaled; anything else
// is X*10800000/c.
OString lcl_EmitAngleArgument(const ExpressionNode* pX, double fConst, OoxmlEqContext& rCtx)
{
    if (!pX)
    {
        rCtx.fail("trigonometric function without argument");
        return "0"_ostr;
    }
    if (pX->isConstant())
        return lcl_EmitConstant((*pX)() * 10800000.0 / fConst, rCtx);
    switch (pX->getType())
    {
        case ExpressionFunct::EnumAdjustment:
            if (rCtx.rAngleAdjustments60000.count(pX->getIndex()) > 0)
            {
                rCtx.rUsedAdjustments.insert(pX->getIndex());
                return "adj" + OString::number(pX->getIndex() + 1);
            }
            break;
        case ExpressionFunct::EnumEquation:
        {
            // an alias equation ($n) of such an adjustment holds 60000ths as well
            const sal_Int32 nEquation = pX->getIndex();
            lcl_EmitEquation(nEquation, rCtx);
            const ExpressionNode* pAlias
                = rCtx.pNodes && nEquation >= 0 && o3tl::make_unsigned(nEquation) < rCtx.pNodes->size()
                      ? (*rCtx.pNodes)[nEquation].get()
                      : nullptr;
            if (pAlias && pAlias->getType() == ExpressionFunct::EnumAdjustment
                && o3tl::make_unsigned(nEquation) < rCtx.rEqIsAngle.size()
                && rCtx.rEqIsAngle[nEquation] && !rCtx.rEqNames[nEquation].isEmpty())
                return rCtx.rEqNames[nEquation];
            break;
        }
        case ExpressionFunct::BinaryPlus:
        {
            const OString aLeft = lcl_EmitAngleArgument(pX->getChild(0), fConst, rCtx);
            const OString aRight = lcl_EmitAngleArgument(pX->getChild(1), fConst, rCtx);
            return rCtx.addGuide("+- " + aLeft + " " + aRight + " 0");
        }
        case ExpressionFunct::BinaryMinus:
        {
            const OString aLeft = lcl_EmitAngleArgument(pX->getChild(0), fConst, rCtx);
            const OString aRight = lcl_EmitAngleArgument(pX->getChild(1), fConst, rCtx);
            return rCtx.addGuide("+- " + aLeft + " 0 " + aRight);
        }
        case ExpressionFunct::UnaryNeg:
            return rCtx.addGuide("*/ " + lcl_EmitAngleArgument(pX->getChild(0), fConst, rCtx)
                                 + " -1 1");
        default:
            break;
    }
    const OString aX = lcl_EmitOoxmlNode(pX, rCtx);
    return rCtx.addGuide("*/ " + aX + " 10800000 "
                         + OString::number(static_cast<sal_Int32>(std::lround(fConst))));
}

// If pArg is a radians angle of the form X*(pi/c) or (pi*X)/c, emits it converted to OOXML
// 60000ths of a degree (X*10800000/c) and returns true; else returns false and leaves rCtx
// untouched. OOXML guide formulas have no pi, so this is the only way to express an angle. Used
// for standalone angle values and for trigonometric arguments alike.
bool lcl_TryEmitAngle60000(const ExpressionNode* pArg, OoxmlEqContext& rCtx, OString& rResult)
{
    // A reference to an equation that is itself an angle is already in 60000ths.
    if (pArg && pArg->getType() == ExpressionFunct::EnumEquation)
    {
        const sal_Int32 nEquation = pArg->getIndex();
        lcl_EmitEquation(nEquation, rCtx);
        if (nEquation >= 0 && o3tl::make_unsigned(nEquation) < rCtx.rEqIsAngle.size()
            && rCtx.rEqIsAngle[nEquation] && !rCtx.rEqNames[nEquation].isEmpty())
        {
            rResult = rCtx.rEqNames[nEquation];
            return true;
        }
        return false;
    }
    double fConst = 0.0;
    const ExpressionNode* pX = lcl_GetAngleIdiomArg(pArg, fConst);
    if (!pX || fConst == 0.0 || std::fabs(fConst - std::round(fConst)) > 1e-7
        || std::fabs(fConst) > 2147483647.0)
        return false;
    rResult = lcl_EmitAngleArgument(pX, fConst, rCtx);
    return true;
}

bool lcl_IsTrig(const ExpressionNode* p)
{
    const ExpressionFunct e = p->getType();
    return e == ExpressionFunct::UnarySin || e == ExpressionFunct::UnaryCos
           || e == ExpressionFunct::UnaryTan;
}

// Emits "sin|cos|tan <mul> <angle>"; pMul is the multiplier in "mul*sin(x)", or null for 1.
OString lcl_EmitTrig(const ExpressionNode* pTrig, const ExpressionNode* pMul, OoxmlEqContext& rCtx)
{
    OString aAngle;
    if (!lcl_TryEmitAngle60000(pTrig->getChild(0), rCtx, aAngle))
    {
        // The angle is not in the pi/c idiom: it is a value in radians, which Office reads
        // in 60000ths of a degree, so a guide scales it by 10800000/pi.
        const OString aRadians = lcl_EmitOoxmlNode(pTrig->getChild(0), rCtx);
        aAngle = rCtx.addGuide("*/ " + aRadians + " " + sRadiansToOoxmlAngle);
    }
    const char* pOp = pTrig->getType() == ExpressionFunct::UnarySin
                          ? "sin"
                          : (pTrig->getType() == ExpressionFunct::UnaryCos ? "cos" : "tan");
    OString aMul = pMul ? lcl_EmitOoxmlNode(pMul, rCtx) : "1"_ostr;
    return rCtx.addGuide(OString::Concat(pOp) + " " + aMul + " " + aAngle);
}

// Emits "a * c" or "a / c" for a constant c that may be fractional, as "*/ a p q".
OString lcl_EmitMulDivByConstant(const ExpressionNode* pA, double fConst, bool bDivide,
                                 OoxmlEqContext& rCtx)
{
    sal_Int32 nNumerator = 0;
    sal_Int32 nDenominator = 1;
    if (!lcl_ConstantAsFraction(fConst, nNumerator, nDenominator))
    {
        rCtx.fail("angle constant is not a fraction of whole numbers");
        return "0"_ostr;
    }
    if (bDivide)
    {
        if (nNumerator == 0)
        {
            rCtx.fail("angle constant is zero");
            return "0"_ostr;
        }
        std::swap(nNumerator, nDenominator);
        if (nDenominator < 0)
        {
            nNumerator = -nNumerator;
            nDenominator = -nDenominator;
        }
    }
    return rCtx.addGuide("*/ " + lcl_EmitOoxmlNode(pA, rCtx) + " " + OString::number(nNumerator)
                         + " " + OString::number(nDenominator));
}

// The token of an equation used as a plain value. An equation that is an angle holds 60000ths
// of a degree here: an alias of an adjustment stored that way gives the value the adjustment
// has in the shape, any other angle equation gives its radians back. Empty for a circular
// reference.
OString lcl_PlainTokenOfEquation(sal_Int32 nEquation, OoxmlEqContext& rCtx)
{
    lcl_EmitEquation(nEquation, rCtx);
    if (nEquation < 0 || o3tl::make_unsigned(nEquation) >= rCtx.rEqNames.size()
        || rCtx.rEqNames[nEquation].isEmpty())
        return OString();
    if (!rCtx.rEqIsAngle[nEquation])
        return rCtx.rEqNames[nEquation];
    // without the parsed equations an alias cannot be told from an angle in radians
    if (!rCtx.pNodes || o3tl::make_unsigned(nEquation) >= rCtx.pNodes->size())
        return OString();
    const ExpressionNode* pNode = (*rCtx.pNodes)[nEquation].get();
    if (pNode && pNode->getType() == ExpressionFunct::EnumAdjustment
        && rCtx.rAngleAdjustments60000.count(pNode->getIndex()) > 0)
        return rCtx.adjustmentToken(pNode->getIndex());
    return rCtx.addGuide("*/ " + rCtx.rEqNames[nEquation] + " " + sOoxmlAngleToRadians);
}

OString lcl_EmitOoxmlNode(const ExpressionNode* pNode, OoxmlEqContext& rCtx)
{
    if (!pNode)
    {
        rCtx.fail("missing node");
        return "0"_ostr;
    }
    // A constant sub-expression collapses to its value, which has to be a whole number.
    if (pNode->isConstant())
        return lcl_EmitConstant((*pNode)(), rCtx);

    switch (pNode->getType())
    {
        case ExpressionFunct::EnumAdjustment:
            return rCtx.adjustmentToken(pNode->getIndex());
        case ExpressionFunct::EnumEquation:
        {
            // the uses of an angle equation as a trigonometric argument or as an angle by
            // itself are served by lcl_TryEmitAngle60000 before this point
            const OString aToken = lcl_PlainTokenOfEquation(pNode->getIndex(), rCtx);
            if (aToken.isEmpty())
            {
                rCtx.fail("reference to an equation that cannot be emitted");
                return "0"_ostr;
            }
            return aToken;
        }
        case ExpressionFunct::EnumWidth:
            return OString::number(rCtx.nViewBoxWidth);
        case ExpressionFunct::EnumRight:
            return rCtx.edgeToken(true);
        case ExpressionFunct::EnumHeight:
            return OString::number(rCtx.nViewBoxHeight);
        case ExpressionFunct::EnumBottom:
            return rCtx.edgeToken(false);
        case ExpressionFunct::EnumLeft:
        case ExpressionFunct::EnumTop:
            return "0"_ostr;
        case ExpressionFunct::EnumPi:
            return lcl_EmitConstant(M_PI, rCtx);
        case ExpressionFunct::EnumLogWidth:
            // a shape that came from OOXML read it from w; otherwise it is the width of the
            // shape in its logical unit, from the EMU of w
            if (rCtx.bRawAdjustments)
                return "w"_ostr;
            return rCtx.addGuide("*/ w 1 " + OString::number(rCtx.nEmuPerLogicUnit));
        case ExpressionFunct::EnumLogHeight:
            if (rCtx.bRawAdjustments)
                return "h"_ostr;
            return rCtx.addGuide("*/ h 1 " + OString::number(rCtx.nEmuPerLogicUnit));
        case ExpressionFunct::BinaryPlus:
        {
            const OString aLeft = lcl_EmitOoxmlNode(pNode->getChild(0), rCtx);
            const OString aRight = lcl_EmitOoxmlNode(pNode->getChild(1), rCtx);
            return rCtx.addGuide("+- " + aLeft + " " + aRight + " 0");
        }
        case ExpressionFunct::BinaryMinus:
        {
            const OString aLeft = lcl_EmitOoxmlNode(pNode->getChild(0), rCtx);
            const OString aRight = lcl_EmitOoxmlNode(pNode->getChild(1), rCtx);
            return rCtx.addGuide("+- " + aLeft + " 0 " + aRight);
        }
        case ExpressionFunct::BinaryMul:
        {
            OString aAngle;
            if (lcl_TryEmitAngle60000(pNode, rCtx, aAngle))
                return aAngle; // X*(pi/c) used as a standalone angle value
            const ExpressionNode* pA = pNode->getChild(0);
            const ExpressionNode* pB = pNode->getChild(1);
            if (!pA || !pB)
            {
                rCtx.fail("missing operand");
                return "0"_ostr;
            }
            if (lcl_IsTrig(pA))
                return lcl_EmitTrig(pA, pB, rCtx);
            if (lcl_IsTrig(pB))
                return lcl_EmitTrig(pB, pA, rCtx);
            if (pA->isConstant())
                return lcl_EmitMulDivByConstant(pB, (*pA)(), false, rCtx);
            if (pB->isConstant())
                return lcl_EmitMulDivByConstant(pA, (*pB)(), false, rCtx);
            const OString aLeft = lcl_EmitOoxmlNode(pA, rCtx);
            const OString aRight = lcl_EmitOoxmlNode(pB, rCtx);
            return rCtx.addGuide("*/ " + aLeft + " " + aRight + " 1");
        }
        case ExpressionFunct::BinaryDiv:
        {
            OString aAngle;
            if (lcl_TryEmitAngle60000(pNode, rCtx, aAngle))
                return aAngle; // (pi*X)/c used as a standalone angle value
            const ExpressionNode* pA = pNode->getChild(0);
            const ExpressionNode* pB = pNode->getChild(1);
            if (!pA || !pB)
            {
                rCtx.fail("missing operand");
                return "0"_ostr;
            }
            // a*b/c is one guide, as the presets write it
            if (pA->getType() == ExpressionFunct::BinaryMul && !pA->isConstant() && pA->getChild(0)
                && pA->getChild(1) && !lcl_IsTrig(pA->getChild(0)) && !lcl_IsTrig(pA->getChild(1))
                && (!pB->isConstant()
                    || (std::fabs((*pB)() - std::round((*pB)())) <= 1e-7
                        && std::fabs((*pB)()) >= 1.0)))
            {
                double fConst = 0.0;
                if (!lcl_GetAngleIdiomArg(pA, fConst))
                {
                    const OString aFirst = lcl_EmitOoxmlNode(pA->getChild(0), rCtx);
                    const OString aSecond = lcl_EmitOoxmlNode(pA->getChild(1), rCtx);
                    const OString aDivisor = lcl_EmitOoxmlNode(pB, rCtx);
                    return rCtx.addGuide("*/ " + aFirst + " " + aSecond + " " + aDivisor);
                }
            }
            if (pB->isConstant())
                return lcl_EmitMulDivByConstant(pA, (*pB)(), true, rCtx);
            const OString aLeft = lcl_EmitOoxmlNode(pA, rCtx);
            const OString aRight = lcl_EmitOoxmlNode(pB, rCtx);
            return rCtx.addGuide("*/ " + aLeft + " 1 " + aRight);
        }
        case ExpressionFunct::BinaryMin:
        {
            const OString aLeft = lcl_EmitOoxmlNode(pNode->getChild(0), rCtx);
            const OString aRight = lcl_EmitOoxmlNode(pNode->getChild(1), rCtx);
            return rCtx.addGuide("min " + aLeft + " " + aRight);
        }
        case ExpressionFunct::BinaryMax:
        {
            const OString aLeft = lcl_EmitOoxmlNode(pNode->getChild(0), rCtx);
            const OString aRight = lcl_EmitOoxmlNode(pNode->getChild(1), rCtx);
            return rCtx.addGuide("max " + aLeft + " " + aRight);
        }
        case ExpressionFunct::UnaryNeg:
            return rCtx.addGuide("*/ " + lcl_EmitOoxmlNode(pNode->getChild(0), rCtx) + " -1 1");
        case ExpressionFunct::UnaryAbs:
            return rCtx.addGuide("abs " + lcl_EmitOoxmlNode(pNode->getChild(0), rCtx));
        case ExpressionFunct::UnarySqrt:
            return rCtx.addGuide("sqrt " + lcl_EmitOoxmlNode(pNode->getChild(0), rCtx));
        case ExpressionFunct::UnaryAtan:
            // at2 gives 60000ths of a degree of y/x; the shape reads radians
            return rCtx.addGuide(
                "*/ " + rCtx.addGuide("at2 1 " + lcl_EmitOoxmlNode(pNode->getChild(0), rCtx))
                + " " + sOoxmlAngleToRadians);
        case ExpressionFunct::BinaryAtan2:
        {
            // atan2(a, b) of the shape is the angle of a/b, at2 b a
            const OString aX = lcl_EmitOoxmlNode(pNode->getChild(1), rCtx);
            const OString aY = lcl_EmitOoxmlNode(pNode->getChild(0), rCtx);
            return rCtx.addGuide("*/ " + rCtx.addGuide("at2 " + aX + " " + aY) + " "
                                 + sOoxmlAngleToRadians);
        }
        case ExpressionFunct::TernaryIf:
        {
            const OString aCondition = lcl_EmitOoxmlNode(pNode->getChild(0), rCtx);
            const OString aThen = lcl_EmitOoxmlNode(pNode->getChild(1), rCtx);
            const OString aElse = lcl_EmitOoxmlNode(pNode->getChild(2), rCtx);
            return rCtx.addGuide("?: " + aCondition + " " + aThen + " " + aElse);
        }
        case ExpressionFunct::UnarySin:
        case ExpressionFunct::UnaryCos:
        case ExpressionFunct::UnaryTan:
            return lcl_EmitTrig(pNode, nullptr, rCtx);
        default:
            // the stretch and has-fill/has-stroke flags: not expressible
            rCtx.fail("function without a counterpart");
            return "0"_ostr;
    }
}

// The equation guides of one shape: the <a:gdLst> entries the equations became, the adjustments
// they reference, and per source equation the token (guide name or literal) that holds its value
// and whether that value is an angle in 60000ths of a degree.
struct EquationGuideSet
{
    std::vector<Guide> aGuides;
    std::set<sal_Int32> aUsedAdjustments;
    std::vector<OString> aEqNames;
    std::vector<bool> aEqIsAngle;
    std::map<OString, OString> aGuideByFormula;
    std::vector<std::shared_ptr<ExpressionNode>> aNodes; // the parsed equations
};

// Parses the ODF "Equations" of a shape. An equation that does not parse is a null node, which
// is emitted as 0, as the engine evaluates it. Returns false when the parser fails in another way.
bool lcl_ParseEquations(const EnhancedCustomShape2d& rCustomShape2d,
                        const cpo::uno::Sequence<OUString>& rEquationStrings,
                        std::vector<std::shared_ptr<ExpressionNode>>& rNodes)
{
    rNodes.clear();
    for (const OUString& rEquation : rEquationStrings)
    {
        try
        {
            rNodes.push_back(
                EnhancedCustomShape::FunctionParser::parseFunction(rEquation, rCustomShape2d));
        }
        catch (const EnhancedCustomShape::ParseError&)
        {
            // the engine evaluates such an equation as 0
            SAL_INFO("oox.shape.custgeom",
                     "equation " << rNodes.size() << " does not parse, taken as 0: " << rEquation);
            rNodes.push_back(nullptr);
        }
        catch (...)
        {
            rNodes.clear();
            return false;
        }
    }
    return true;
}

// Emits the guides of equation nEquation and records its token, unless that is done already.
// An equation that is itself an angle (X*pi/c) is converted to 60000ths of a degree and
// remembered, so that trigonometric functions referencing it work; so is an equation that is
// nothing but an adjustment stored in 60000ths.
void lcl_EmitEquation(sal_Int32 nEquation, OoxmlEqContext& rCtx)
{
    if (!rCtx.pEqState || !rCtx.pNodes || nEquation < 0
        || o3tl::make_unsigned(nEquation) >= rCtx.pEqState->size())
        return;
    EqState& rState = (*rCtx.pEqState)[nEquation];
    if (rState == EqState::Done)
        return;
    if (rState == EqState::Emitting)
    {
        rCtx.fail("circular reference between equations");
        return;
    }
    rState = EqState::Emitting;
    const ExpressionNode* pNode = (*rCtx.pNodes)[nEquation].get();
    OString aToken;
    if (!pNode)
        aToken = "0"_ostr; // an equation that did not parse
    else if (pNode->getType() == ExpressionFunct::EnumAdjustment
             && rCtx.rAngleAdjustments60000.count(pNode->getIndex()) > 0)
    {
        rCtx.rUsedAdjustments.insert(pNode->getIndex());
        aToken = "adj" + OString::number(pNode->getIndex() + 1);
        rCtx.rEqIsAngle[nEquation] = true;
    }
    else if (lcl_TryEmitAngle60000(pNode, rCtx, aToken))
        rCtx.rEqIsAngle[nEquation] = true;
    else
        aToken = lcl_EmitOoxmlNode(pNode, rCtx);
    rCtx.rEqNames[nEquation] = aToken;
    rState = EqState::Done;
}

// Converts all of a shape's ODF "Equations" to OOXML guides. Returns false, leaving rSet empty,
// if any equation uses a construct that cannot be expressed, so that the caller writes resolved
// coordinates instead; a half-converted set would reference adjustments and guides that never
// make it into the file, and Word refuses such a file.
bool lcl_CreateOoxmlGuides(const std::vector<std::shared_ptr<ExpressionNode>>& rNodes,
                           const std::set<sal_Int32>& rAngleAdjustments60000,
                           const std::vector<AdjustmentInfo>& rAdjustmentInfo,
                           sal_Int32 nViewBoxWidth, sal_Int32 nViewBoxHeight, bool bRawAdjustments,
                           bool bStretchX, bool bStretchY, sal_Int32 nEmuPerLogicUnit,
                           EquationGuideSet& rSet)
{
    rSet = EquationGuideSet();
    rSet.aEqNames.assign(rNodes.size(), OString());
    rSet.aEqIsAngle.assign(rNodes.size(), false);
    rSet.aNodes = rNodes;
    OoxmlEqContext aContext{ rSet.aGuides,    rSet.aUsedAdjustments,  rSet.aEqNames,
                             rSet.aEqIsAngle, rAngleAdjustments60000, rSet.aGuideByFormula };
    aContext.nViewBoxWidth = nViewBoxWidth;
    aContext.nViewBoxHeight = nViewBoxHeight;
    aContext.pAdjustmentInfo = &rAdjustmentInfo;
    aContext.bRawAdjustments = bRawAdjustments;
    aContext.nEmuPerLogicUnit = nEmuPerLogicUnit;
    // right and bottom in the equations are the far edges of a stretched shape
    aContext.bStretched = bStretchX || bStretchY;
    if (bStretchX)
        aContext.aScaleX = "ss"_ostr;
    if (bStretchY)
        aContext.aScaleY = "ss"_ostr;
    aContext.pNodes = &rSet.aNodes;
    std::vector<EqState> aState(rNodes.size(), EqState::NotEmitted);
    aContext.pEqState = &aState;
    for (size_t i = 0; i < rNodes.size(); ++i)
    {
        lcl_EmitEquation(static_cast<sal_Int32>(i), aContext);
        if (aContext.bFailed)
        {
            SAL_INFO("oox.shape.custgeom",
                     "not parametric: equation " << i << ": " << aContext.aFailure);
            rSet = EquationGuideSet();
            return false;
        }
    }
    return true;
}

// A path coordinate in the path's space: a number of the view box that the engine replaces by
// the far edge of a stretched axis gets the edge token.
OString lcl_PathUnitToken(const drawing::EnhancedCustomShapeParameter& rParam, bool bX,
                          OoxmlEqContext& rCtx)
{
    sal_Int32 nValue = 0;
    if (rCtx.bStretched && rParam.Type == drawing::EnhancedCustomShapeParameterType::NORMAL
        && (rParam.Value >>= nValue) && nValue == (bX ? rCtx.nViewBoxWidth : rCtx.nViewBoxHeight))
        return rCtx.edgeToken(bX);
    return lcl_HandleParameterToken(rParam, rCtx);
}

// The token for a path coordinate: the guide of an equation, or the adjustment itself. Returns
// an empty string when the coordinate stays a resolved number. Every coordinate is a guide in
// the extent of a stretched shape, and the far edge of a stretched axis is w or h itself.
OString lcl_CoordinateToken(const drawing::EnhancedCustomShapeParameter& rParam, bool bX,
                            OoxmlEqContext& rCtx)
{
    if (rCtx.bStretched)
    {
        const OString aUnit = lcl_PathUnitToken(rParam, bX, rCtx);
        if (aUnit.isEmpty())
        {
            rCtx.fail("coordinate not expressible");
            return OString();
        }
        if (rCtx.isEdgeToken(aUnit, bX))
            return bX ? "w"_ostr : "h"_ostr;
        return rCtx.extentToken(aUnit, bX);
    }
    sal_Int32 nIndex = -1;
    if (rParam.Type == drawing::EnhancedCustomShapeParameterType::EQUATION
        && (rParam.Value >>= nIndex))
        return lcl_PlainTokenOfEquation(nIndex, rCtx);
    if (rParam.Type == drawing::EnhancedCustomShapeParameterType::ADJUSTMENT
        && (rParam.Value >>= nIndex) && nIndex >= 0)
        return rCtx.adjustmentToken(nIndex);
    return OString();
}

// Fills rPlan.aCoordTokens for the pairs that the moveTo, lnTo, cubicBezTo and quadBezTo
// commands write as points. The other commands derive radii and angles from their pairs and
// keep resolved numbers.
void lcl_CollectCoordinateTokens(
    const cpo::uno::Sequence<drawing::EnhancedCustomShapeSegment>& rSegments,
    const cpo::uno::Sequence<drawing::EnhancedCustomShapeParameterPair>& rPairs,
    OoxmlEqContext& rCtx, CustomGeometryPlan& rPlan)
{
    rPlan.aCoordTokens.assign(2 * rPairs.getLength(), OString());
    sal_Int32 nPairIndex = 0;
    // The current point, as the elliptical quadrants need it: a number or a guide for each
    // coordinate, known after a point command, unknown after an arc.
    OString aCurrentX;
    OString aCurrentY;
    for (const drawing::EnhancedCustomShapeSegment& rSegment : rSegments)
    {
        sal_Int32 nPairsPerCommand = 0;
        bool bPoints = false;
        bool bQuadrant = false;
        switch (rSegment.Command)
        {
            case drawing::EnhancedCustomShapeSegmentCommand::MOVETO:
            case drawing::EnhancedCustomShapeSegmentCommand::LINETO:
                nPairsPerCommand = 1;
                bPoints = true;
                break;
            case drawing::EnhancedCustomShapeSegmentCommand::CURVETO:
                nPairsPerCommand = 3;
                bPoints = true;
                break;
            case drawing::EnhancedCustomShapeSegmentCommand::QUADRATICCURVETO:
                nPairsPerCommand = 2;
                bPoints = true;
                break;
            case drawing::EnhancedCustomShapeSegmentCommand::ANGLEELLIPSETO:
            case drawing::EnhancedCustomShapeSegmentCommand::ANGLEELLIPSE:
                nPairsPerCommand = 3;
                break;
            case drawing::EnhancedCustomShapeSegmentCommand::ARCTO:
            case drawing::EnhancedCustomShapeSegmentCommand::ARC:
            case drawing::EnhancedCustomShapeSegmentCommand::CLOCKWISEARCTO:
            case drawing::EnhancedCustomShapeSegmentCommand::CLOCKWISEARC:
                nPairsPerCommand = 4;
                break;
            case drawing::EnhancedCustomShapeSegmentCommand::ELLIPTICALQUADRANTX:
            case drawing::EnhancedCustomShapeSegmentCommand::ELLIPTICALQUADRANTY:
                nPairsPerCommand = 1;
                bQuadrant = true;
                break;
            case drawing::EnhancedCustomShapeSegmentCommand::ARCANGLETO:
                nPairsPerCommand = 2;
                break;
            default:
                nPairsPerCommand = 0;
                break;
        }
        // an arc moves the current point to where the numbers say, a new subpath starts without
        // one; the fill and stroke commands and the closing of the subpath leave it alone
        if (nPairsPerCommand > 0
                ? !bPoints && !bQuadrant
                : rSegment.Command == drawing::EnhancedCustomShapeSegmentCommand::ENDSUBPATH)
        {
            aCurrentX.clear();
            aCurrentY.clear();
        }
        for (sal_Int32 k = 0; k < rSegment.Count; ++k)
        {
            for (sal_Int32 i = 0; i < nPairsPerCommand; ++i, ++nPairIndex)
            {
                if ((!bPoints && !bQuadrant) || nPairIndex >= rPairs.getLength())
                    continue;
                const drawing::EnhancedCustomShapeParameterPair& rPair = rPairs[nPairIndex];
                if (bQuadrant)
                {
                    // The quadrant is an arc from the current point to its target: its radii
                    // are the distances between the two, and its direction follows their
                    // order; all of them are guides when either point is one. The arc starts
                    // along x or along y by turns, from the command.
                    // a target the guides cannot express is an empty token, which leaves the
                    // arc to the numbers; a path in the extent of the shape cannot have them
                    const OString aX = lcl_PathUnitToken(rPair.First, true, rCtx);
                    const OString aY = lcl_PathUnitToken(rPair.Second, false, rCtx);
                    if (rCtx.bStretched && (aX.isEmpty() || aY.isEmpty()))
                    {
                        rCtx.fail("quadrant not expressible");
                        return;
                    }
                    if (!aX.isEmpty() && !aY.isEmpty() && !aCurrentX.isEmpty()
                        && !aCurrentY.isEmpty()
                        && (rCtx.bStretched
                            || !(lcl_IsNumberToken(aX) && lcl_IsNumberToken(aY)
                                 && lcl_IsNumberToken(aCurrentX) && lcl_IsNumberToken(aCurrentY))))
                    {
                        rPlan.aCoordTokens[2 * nPairIndex]
                            = lcl_CoordinateToken(rPair.First, true, rCtx);
                        rPlan.aCoordTokens[2 * nPairIndex + 1]
                            = lcl_CoordinateToken(rPair.Second, false, rCtx);
                        const OString aDX = rCtx.addGuide("+- " + aX + " 0 " + aCurrentX);
                        const OString aDY = rCtx.addGuide("+- " + aY + " 0 " + aCurrentY);
                        const OString aProduct = rCtx.addGuide("*/ " + aDX + " " + aDY + " 1");
                        const bool bHorizontal
                            = (rSegment.Command
                               == drawing::EnhancedCustomShapeSegmentCommand::ELLIPTICALQUADRANTX)
                              == (k % 2 == 0);
                        // Along x the arc starts at 90 degrees when the target is above the
                        // current point, else at 270, and turns clockwise when the target is
                        // below to the right or above to the left; along y it starts at 0 when
                        // the target is to the left, else at 180, and turns clockwise when the
                        // target is below to the left or above to the right.
                        // OOXML angles use 60000 units per degree.
                        constexpr sal_Int32 nQuarterTurn = 90 * 60000;
                        constexpr sal_Int32 nHalfTurn = 180 * 60000;
                        constexpr sal_Int32 nThreeQuarterTurn = 270 * 60000;
                        const OString aStart
                            = bHorizontal
                                  ? rCtx.addGuide("?: "
                                                  + rCtx.addGuide("+- " + aCurrentY + " 0 " + aY)
                                                  + " " + OString::number(nQuarterTurn) + " "
                                                  + OString::number(nThreeQuarterTurn))
                                  : rCtx.addGuide("?: "
                                                  + rCtx.addGuide("+- " + aCurrentX + " 0 " + aX)
                                                  + " 0 " + OString::number(nHalfTurn));
                        const OString aSwing
                            = bHorizontal
                                  ? rCtx.addGuide("?: " + aProduct + " "
                                                  + OString::number(nQuarterTurn) + " "
                                                  + OString::number(-nQuarterTurn))
                                  : rCtx.addGuide("?: " + rCtx.addGuide("*/ " + aProduct + " -1 1")
                                                  + " " + OString::number(nQuarterTurn) + " "
                                                  + OString::number(-nQuarterTurn));
                        OString aWR = rCtx.addGuide("abs " + aDX);
                        OString aHR = rCtx.addGuide("abs " + aDY);
                        if (rCtx.bStretched)
                        {
                            aWR = rCtx.extentToken(aWR, true);
                            aHR = rCtx.extentToken(aHR, false);
                        }
                        rPlan.aQuadrantArcs[nPairIndex] = { aWR, aHR, aStart, aSwing };
                    }
                    else if (rCtx.bStretched)
                    {
                        rCtx.fail("quadrant without a current point");
                        return;
                    }
                    aCurrentX = aX;
                    aCurrentY = aY;
                    continue;
                }
                rPlan.aCoordTokens[2 * nPairIndex] = lcl_CoordinateToken(rPair.First, true, rCtx);
                rPlan.aCoordTokens[2 * nPairIndex + 1]
                    = lcl_CoordinateToken(rPair.Second, false, rCtx);
                // the current point in the path's space
                aCurrentX = lcl_PathUnitToken(rPair.First, true, rCtx);
                aCurrentY = lcl_PathUnitToken(rPair.Second, false, rCtx);
            }
        }
    }
}

// Adds every adjustment named "adj<n>" inside a formula to rAdjustments (as 0-based index).
void lcl_CollectAdjustmentsOfFormula(const OString& rFormula, std::set<sal_Int32>& rAdjustments)
{
    for (sal_Int32 nPos = rFormula.indexOf("adj"); nPos >= 0; nPos = rFormula.indexOf("adj", nPos))
    {
        nPos += 3;
        sal_Int32 nNumber = 0;
        bool bDigit = false;
        while (nPos < rFormula.getLength() && rFormula[nPos] >= '0' && rFormula[nPos] <= '9')
        {
            nNumber = nNumber * 10 + (rFormula[nPos] - '0');
            bDigit = true;
            ++nPos;
        }
        if (bDigit && nNumber >= 1)
            rAdjustments.insert(nNumber - 1);
    }
}

// An ODF handle that moves along x and/or y, with a switched handle already resolved for the
// current extent of the shape.
struct XYHandleRaw
{
    drawing::EnhancedCustomShapeParameterPair aPosition;
    sal_Int32 nRefX = -1; // the adjustment the handle moves along x, or -1
    sal_Int32 nRefY = -1;
    std::optional<drawing::EnhancedCustomShapeParameter> aMinX;
    std::optional<drawing::EnhancedCustomShapeParameter> aMaxX;
    std::optional<drawing::EnhancedCustomShapeParameter> aMinY;
    std::optional<drawing::EnhancedCustomShapeParameter> aMaxY;
};

// An ODF polar handle: its centre, the radius parameter, the angle adjustment it drives and
// the radius range.
struct PolarHandleRaw
{
    drawing::EnhancedCustomShapeParameterPair aPolar;
    drawing::EnhancedCustomShapeParameter aRadius;
    sal_Int32 nAngleAdjust = -1;
    sal_Int32 nRadiusAdjust = -1;
    // A handle that came from OOXML has a planar position and names its adjustments with
    // RefAngle and RefR; the engine's own polar handle has a centre, a radius and an angle.
    bool bPlanar = false;
    drawing::EnhancedCustomShapeParameterPair aPosition;
    std::optional<drawing::EnhancedCustomShapeParameter> aMinR;
    std::optional<drawing::EnhancedCustomShapeParameter> aMaxR;
};

void lcl_ClassifyAdjustment(std::vector<AdjustmentInfo>& rInfo, sal_Int32 nIndex,
                            AdjustmentKind eKind)
{
    if (nIndex < 0 || o3tl::make_unsigned(nIndex) >= rInfo.size())
        return;
    AdjustmentInfo& rEntry = rInfo[nIndex];
    if (rEntry.eKind == AdjustmentKind::Free)
        rEntry.eKind = eKind;
    else if (rEntry.eKind != eKind)
        rEntry.bConflict = true;
}

sal_Int32 lcl_AdjustmentIndexOf(const drawing::EnhancedCustomShapeParameter& rParam)
{
    sal_Int32 nIndex = -1;
    if (rParam.Type == drawing::EnhancedCustomShapeParameterType::ADJUSTMENT
        && (rParam.Value >>= nIndex))
        return nIndex;
    return -1;
}

// Reads the "Handles" of the shape: the xy handles go to rHandles, the polar ones to
// rPolarHandles, and every adjustment that a handle drives is classified by the way it is
// driven. A switched handle swaps its axes when the shape is taller than wide, as the shape
// does when it positions the handle.
void lcl_CollectHandles(const cpo::uno::Sequence<beans::PropertyValues>& rHandleSeq,
                        bool bTallerThanWide, std::vector<XYHandleRaw>& rHandles,
                        std::vector<PolarHandleRaw>& rPolarHandles,
                        std::vector<AdjustmentInfo>& rInfo)
{
    for (const beans::PropertyValues& rProperties : rHandleSeq)
    {
        comphelper::SequenceAsHashMap aMap(rProperties);
        drawing::EnhancedCustomShapeParameterPair aPosition;
        if (!(aMap.getValue(u"Position"_ustr) >>= aPosition))
            continue;
        drawing::EnhancedCustomShapeParameter aRange;
        sal_Int32 nRef = -1;
        const bool bPlanarPolar
            = aMap.find(u"RefAngle"_ustr) != aMap.end() || aMap.find(u"RefR"_ustr) != aMap.end();
        if (aMap.find(u"Polar"_ustr) != aMap.end() || bPlanarPolar)
        {
            PolarHandleRaw aPolar;
            aPolar.aPosition = aPosition;
            if (bPlanarPolar)
            {
                aPolar.bPlanar = true;
                if (aMap.getValue(u"RefAngle"_ustr) >>= nRef)
                    aPolar.nAngleAdjust = nRef;
                if (aMap.getValue(u"RefR"_ustr) >>= nRef)
                    aPolar.nRadiusAdjust = nRef;
            }
            else
            {
                aMap.getValue(u"Polar"_ustr) >>= aPolar.aPolar;
                aPolar.aRadius = aPosition.First;
                aPolar.nAngleAdjust = lcl_AdjustmentIndexOf(aPosition.Second);
                aPolar.nRadiusAdjust = lcl_AdjustmentIndexOf(aPosition.First);
            }
            if (aMap.getValue(u"RadiusRangeMinimum"_ustr) >>= aRange)
                aPolar.aMinR = aRange;
            if (aMap.getValue(u"RadiusRangeMaximum"_ustr) >>= aRange)
                aPolar.aMaxR = aRange;
            lcl_ClassifyAdjustment(rInfo, aPolar.nRadiusAdjust, AdjustmentKind::Radius);
            lcl_ClassifyAdjustment(rInfo, aPolar.nAngleAdjust, AdjustmentKind::Angle);
            rPolarHandles.push_back(aPolar);
            continue;
        }
        XYHandleRaw aHandle;
        aHandle.aPosition = aPosition;
        if (aMap.getValue(u"RefX"_ustr) >>= nRef)
            aHandle.nRefX = nRef;
        if (aMap.getValue(u"RefY"_ustr) >>= nRef)
            aHandle.nRefY = nRef;
        if (aMap.getValue(u"RangeXMinimum"_ustr) >>= aRange)
            aHandle.aMinX = aRange;
        if (aMap.getValue(u"RangeXMaximum"_ustr) >>= aRange)
            aHandle.aMaxX = aRange;
        if (aMap.getValue(u"RangeYMinimum"_ustr) >>= aRange)
            aHandle.aMinY = aRange;
        if (aMap.getValue(u"RangeYMaximum"_ustr) >>= aRange)
            aHandle.aMaxY = aRange;
        bool bSwitched = false;
        aMap.getValue(u"Switched"_ustr) >>= bSwitched;
        if (bSwitched && bTallerThanWide)
        {
            std::swap(aHandle.aPosition.First, aHandle.aPosition.Second);
            std::swap(aHandle.aMinX, aHandle.aMinY);
            std::swap(aHandle.aMaxX, aHandle.aMaxY);
        }
        // The engine's own handle names its adjustments through its position; one that came
        // from OOXML names them with RefX and RefY only.
        if (aHandle.nRefX < 0 && aHandle.nRefY < 0)
        {
            aHandle.nRefX = lcl_AdjustmentIndexOf(aHandle.aPosition.First);
            aHandle.nRefY = lcl_AdjustmentIndexOf(aHandle.aPosition.Second);
        }
        lcl_ClassifyAdjustment(rInfo, aHandle.nRefX, AdjustmentKind::BoundX);
        lcl_ClassifyAdjustment(rInfo, aHandle.nRefY, AdjustmentKind::BoundY);
        rHandles.push_back(aHandle);
    }
}

// Collects the adjustments an expression depends on, following references to other equations.
void lcl_CollectAdjustmentsOfNode(const ExpressionNode* pNode, const EquationGuideSet& rSet,
                                  std::set<sal_Int32>& rVisitedEquations,
                                  std::set<sal_Int32>& rAdjustments)
{
    if (!pNode)
        return;
    if (pNode->getType() == ExpressionFunct::EnumAdjustment)
    {
        rAdjustments.insert(pNode->getIndex());
        return;
    }
    if (pNode->getType() == ExpressionFunct::EnumEquation)
    {
        const sal_Int32 nEquation = pNode->getIndex();
        if (nEquation >= 0 && o3tl::make_unsigned(nEquation) < rSet.aNodes.size()
            && rVisitedEquations.insert(nEquation).second)
            lcl_CollectAdjustmentsOfNode(rSet.aNodes[nEquation].get(), rSet, rVisitedEquations,
                                         rAdjustments);
        return;
    }
    for (sal_Int32 i = 0; const ExpressionNode* pChild = pNode->getChild(i); ++i)
        lcl_CollectAdjustmentsOfNode(pChild, rSet, rVisitedEquations, rAdjustments);
}

// The adjustments that a path parameter written as a resolved number depends on. A handle that
// drives one of them would move only part of the geometry, so no handle is written for them.
void lcl_CollectFrozenAdjustments(
    const cpo::uno::Sequence<drawing::EnhancedCustomShapeParameterPair>& rPairs,
    const std::vector<OString>& rCoordTokens, const EquationGuideSet& rSet,
    std::set<sal_Int32>& rFrozen)
{
    for (sal_Int32 i = 0; i < rPairs.getLength(); ++i)
    {
        for (sal_Int32 j = 0; j < 2; ++j)
        {
            const size_t nToken = 2 * static_cast<size_t>(i) + j;
            if (nToken < rCoordTokens.size() && !rCoordTokens[nToken].isEmpty())
                continue;
            const drawing::EnhancedCustomShapeParameter& rParam
                = j == 0 ? rPairs[i].First : rPairs[i].Second;
            sal_Int32 nIndex = -1;
            if (rParam.Type == drawing::EnhancedCustomShapeParameterType::ADJUSTMENT
                && (rParam.Value >>= nIndex))
                rFrozen.insert(nIndex);
            else if (rParam.Type == drawing::EnhancedCustomShapeParameterType::EQUATION
                     && (rParam.Value >>= nIndex) && nIndex >= 0
                     && o3tl::make_unsigned(nIndex) < rSet.aNodes.size())
            {
                std::set<sal_Int32> aVisited;
                lcl_CollectAdjustmentsOfNode(rSet.aNodes[nIndex].get(), rSet, aVisited, rFrozen);
            }
        }
    }
}

// The path-space token of a handle parameter: a number, an adjustment (through its path-space
// guide), the guide of an equation, or an edge of the box. Empty when it cannot be expressed.
OString lcl_HandleParameterToken(const drawing::EnhancedCustomShapeParameter& rParam,
                                 OoxmlEqContext& rCtx)
{
    sal_Int32 nIndex = -1;
    double fValue = 0.0;
    switch (rParam.Type)
    {
        case drawing::EnhancedCustomShapeParameterType::NORMAL:
            if (rParam.Value >>= nIndex)
                return OString::number(nIndex);
            if (rParam.Value >>= fValue)
                return OString::number(std::lround(fValue));
            return OString();
        case drawing::EnhancedCustomShapeParameterType::ADJUSTMENT:
            if ((rParam.Value >>= nIndex) && nIndex >= 0)
                return rCtx.adjustmentToken(nIndex);
            return OString();
        case drawing::EnhancedCustomShapeParameterType::EQUATION:
            if (rParam.Value >>= nIndex)
                return lcl_PlainTokenOfEquation(nIndex, rCtx);
            return OString();
        case drawing::EnhancedCustomShapeParameterType::LEFT:
        case drawing::EnhancedCustomShapeParameterType::TOP:
            return "0"_ostr;
        case drawing::EnhancedCustomShapeParameterType::RIGHT:
        case drawing::EnhancedCustomShapeParameterType::WIDTH:
            return OString::number(rCtx.nViewBoxWidth);
        case drawing::EnhancedCustomShapeParameterType::BOTTOM:
        case drawing::EnhancedCustomShapeParameterType::HEIGHT:
            return OString::number(rCtx.nViewBoxHeight);
        default:
            return OString();
    }
}

// A token that is a number rather than the name of a guide or an adjustment.
bool lcl_IsNumberToken(std::string_view rToken)
{
    return !rToken.empty()
           && (rtl::isAsciiDigit(static_cast<unsigned char>(rToken[0])) || rToken[0] == '-');
}

// A handle range in the units of the adjustment it limits: a number, a side of the box or a
// constant equation is scaled directly, anything else through a guide.
OString lcl_HandleRangeToken(const drawing::EnhancedCustomShapeParameter& rParam, sal_Int32 nScale,
                             OoxmlEqContext& rCtx)
{
    if (rParam.Type == drawing::EnhancedCustomShapeParameterType::NORMAL)
    {
        sal_Int32 nValue = 0;
        double fValue = 0.0;
        if (rParam.Value >>= nValue)
            fValue = nValue;
        else if (!(rParam.Value >>= fValue))
            return OString();
        if (rCtx.bRawAdjustments)
            return OString::number(std::lround(fValue));
        return OString::number(std::lround(fValue * 100000.0 / nScale));
    }
    const OString aToken = lcl_HandleParameterToken(rParam, rCtx);
    if (aToken.isEmpty() || rCtx.bRawAdjustments)
        return aToken;
    // a side of the box, or an equation that is a constant, is a number in the path's space
    if (lcl_IsNumberToken(aToken))
        return OString::number(std::lround(aToken.toDouble() * 100000.0 / nScale));
    return rCtx.addGuide("*/ " + aToken + " 100000 " + OString::number(nScale));
}

// Turns the xy handles into <a:ahXY> records: the adjustment a handle moves is named by gdRefX
// and gdRefY, the ranges are given in the units of that adjustment (an axis without a range in
// ODF is unlimited, which the presets spell as the extreme 32-bit values), and the position is
// the handle's path-space position converted to the shape's EMU extent with the w and h
// built-ins.
void lcl_BuildXYHandles(const std::vector<XYHandleRaw>& rHandles,
                        const std::vector<AdjustmentInfo>& rInfo,
                        const std::set<sal_Int32>& rFrozen, OoxmlEqContext& rCtx,
                        std::vector<XYHandleOut>& rOut)
{
    for (const XYHandleRaw& rHandle : rHandles)
    {
        XYHandleOut aOut;
        const sal_Int32 nX = rHandle.nRefX;
        const sal_Int32 nY = rHandle.nRefY;
        const bool bX = nX >= 0 && o3tl::make_unsigned(nX) < rInfo.size()
                        && rInfo[nX].eKind == AdjustmentKind::BoundX && !rInfo[nX].bConflict
                        && rFrozen.count(nX) == 0;
        const bool bY = nY >= 0 && o3tl::make_unsigned(nY) < rInfo.size()
                        && rInfo[nY].eKind == AdjustmentKind::BoundY && !rInfo[nY].bConflict
                        && rFrozen.count(nY) == 0;
        if (!bX && !bY)
        {
            SAL_INFO("oox.shape.custgeom", "xy handle dropped: adjustments "
                                               << nX << " and " << nY
                                               << " are not bound to one axis each, or are frozen");
            continue;
        }
        if (bX)
        {
            const sal_Int32 nScale = lcl_AdjustmentScale(AdjustmentKind::BoundX, rCtx.nViewBoxWidth,
                                                         rCtx.nViewBoxHeight);
            if (nScale <= 0)
            {
                SAL_INFO("oox.shape.custgeom", "xy handle dropped: the box has no width");
                continue;
            }
            aOut.aGdRefX = "adj" + OString::number(nX + 1);
            rCtx.rUsedAdjustments.insert(nX);
            // an axis the engine's handle does not limit is unlimited; a handle that came from
            // OOXML gets back the limits it had and none it did not have
            if (rHandle.aMinX)
                aOut.aMinX = lcl_HandleRangeToken(*rHandle.aMinX, nScale, rCtx);
            else if (!rCtx.bRawAdjustments)
                aOut.aMinX = "-2147483647"_ostr;
            if (rHandle.aMaxX)
                aOut.aMaxX = lcl_HandleRangeToken(*rHandle.aMaxX, nScale, rCtx);
            else if (!rCtx.bRawAdjustments)
                aOut.aMaxX = "2147483647"_ostr;
            if ((rHandle.aMinX && aOut.aMinX.isEmpty()) || (rHandle.aMaxX && aOut.aMaxX.isEmpty()))
            {
                SAL_INFO("oox.shape.custgeom", "xy handle dropped: x range not expressible");
                continue;
            }
        }
        if (bY)
        {
            const sal_Int32 nScale = lcl_AdjustmentScale(AdjustmentKind::BoundY, rCtx.nViewBoxWidth,
                                                         rCtx.nViewBoxHeight);
            if (nScale <= 0)
            {
                SAL_INFO("oox.shape.custgeom", "xy handle dropped: the box has no height");
                continue;
            }
            aOut.aGdRefY = "adj" + OString::number(nY + 1);
            rCtx.rUsedAdjustments.insert(nY);
            if (rHandle.aMinY)
                aOut.aMinY = lcl_HandleRangeToken(*rHandle.aMinY, nScale, rCtx);
            else if (!rCtx.bRawAdjustments)
                aOut.aMinY = "-2147483647"_ostr;
            if (rHandle.aMaxY)
                aOut.aMaxY = lcl_HandleRangeToken(*rHandle.aMaxY, nScale, rCtx);
            else if (!rCtx.bRawAdjustments)
                aOut.aMaxY = "2147483647"_ostr;
            if ((rHandle.aMinY && aOut.aMinY.isEmpty()) || (rHandle.aMaxY && aOut.aMaxY.isEmpty()))
            {
                SAL_INFO("oox.shape.custgeom", "xy handle dropped: y range not expressible");
                continue;
            }
        }
        const OString aPosX = lcl_HandleParameterToken(rHandle.aPosition.First, rCtx);
        const OString aPosY = lcl_HandleParameterToken(rHandle.aPosition.Second, rCtx);
        if (aPosX.isEmpty() || aPosY.isEmpty())
        {
            SAL_INFO("oox.shape.custgeom", "xy handle dropped: position not expressible");
            continue;
        }
        if (rCtx.bRawAdjustments)
        {
            aOut.aPosX = aPosX;
            aOut.aPosY = aPosY;
        }
        else
        {
            aOut.aPosX = rCtx.extentToken(aPosX, true);
            aOut.aPosY = rCtx.extentToken(aPosY, false);
        }
        rOut.push_back(aOut);
    }
}

// How an adjustment is used across the equations when it should be an angle: as the X of the
// idiom X*(pi/c) everywhere, with one and the same c.
struct AdjustmentAngleUse
{
    bool bSeen = false;
    bool bOneConst = true; // every use in the idiom has the same c
    double fConst = 0.0;
};

// Is pNode the adjustment nIndex, or an equation that is nothing but that adjustment?
bool lcl_IsAdjustmentOrAlias(const ExpressionNode* pNode, sal_Int32 nIndex,
                             const std::set<sal_Int32>& rAliases)
{
    if (!pNode)
        return false;
    if (pNode->getType() == ExpressionFunct::EnumAdjustment)
        return pNode->getIndex() == nIndex;
    return pNode->getType() == ExpressionFunct::EnumEquation
           && rAliases.count(pNode->getIndex()) > 0;
}

// Walks the X of an idiom X*(pi/c): the adjustment may appear as a term of a sum or a
// difference, which lcl_EmitAngleArgument converts term by term.
void lcl_ScanAngleArgument(const ExpressionNode* pNode, sal_Int32 nIndex,
                           const std::set<sal_Int32>& rAliases, double fConst,
                           AdjustmentAngleUse& rUse);

void lcl_ScanAdjustmentAngleUse(const ExpressionNode* pNode, sal_Int32 nIndex,
                                const std::set<sal_Int32>& rAliases, AdjustmentAngleUse& rUse)
{
    if (!pNode)
        return;
    double fConst = 0.0;
    const ExpressionNode* pAngleArg = lcl_GetAngleIdiomArg(pNode, fConst);
    if (pAngleArg)
    {
        lcl_ScanAngleArgument(pAngleArg, nIndex, rAliases, fConst, rUse);
        return;
    }
    // a plain use of the adjustment gets the value scaled back from 60000ths
    if (lcl_IsAdjustmentOrAlias(pNode, nIndex, rAliases))
        return;
    for (sal_Int32 i = 0; const ExpressionNode* pChild = pNode->getChild(i); ++i)
        lcl_ScanAdjustmentAngleUse(pChild, nIndex, rAliases, rUse);
}

void lcl_ScanAngleArgument(const ExpressionNode* pNode, sal_Int32 nIndex,
                           const std::set<sal_Int32>& rAliases, double fConst,
                           AdjustmentAngleUse& rUse)
{
    if (!pNode)
        return;
    if (lcl_IsAdjustmentOrAlias(pNode, nIndex, rAliases))
    {
        if (!rUse.bSeen)
        {
            rUse.fConst = fConst;
            rUse.bSeen = true;
        }
        else if (rUse.fConst != fConst)
            rUse.bOneConst = false;
        return;
    }
    if (pNode->getType() == ExpressionFunct::BinaryPlus
        || pNode->getType() == ExpressionFunct::BinaryMinus
        || pNode->getType() == ExpressionFunct::UnaryNeg)
    {
        for (sal_Int32 i = 0; const ExpressionNode* pChild = pNode->getChild(i); ++i)
            lcl_ScanAngleArgument(pChild, nIndex, rAliases, fConst, rUse);
        return;
    }
    // any other use inside the argument is a plain use
    lcl_ScanAdjustmentAngleUse(pNode, nIndex, rAliases, rUse);
}

// Decides, from the parsed equations, which angle adjustments can be stored in 60000ths of a
// degree: those the equations use as the X of X*(pi/c) with one and the same c; a plain use
// elsewhere gets the value scaled back. Their c is recorded in rInfo and they are added to
// rAngleAdjustments60000.
void lcl_ResolveAngleAdjustments(const std::vector<std::shared_ptr<ExpressionNode>>& rNodes,
                                 std::vector<AdjustmentInfo>& rInfo,
                                 std::set<sal_Int32>& rAngleAdjustments60000)
{
    for (size_t nIndex = 0; nIndex < rInfo.size(); ++nIndex)
    {
        if (rInfo[nIndex].eKind != AdjustmentKind::Angle || rInfo[nIndex].bConflict)
            continue;
        // the equations that are nothing but this adjustment
        std::set<sal_Int32> aAliases;
        for (size_t nEquation = 0; nEquation < rNodes.size(); ++nEquation)
        {
            const ExpressionNode* pNode = rNodes[nEquation].get();
            if (pNode && pNode->getType() == ExpressionFunct::EnumAdjustment
                && pNode->getIndex() == static_cast<sal_Int32>(nIndex))
                aAliases.insert(static_cast<sal_Int32>(nEquation));
        }
        AdjustmentAngleUse aUse;
        for (size_t nEquation = 0; nEquation < rNodes.size(); ++nEquation)
        {
            if (aAliases.count(static_cast<sal_Int32>(nEquation)) > 0)
                continue;
            lcl_ScanAdjustmentAngleUse(rNodes[nEquation].get(), static_cast<sal_Int32>(nIndex),
                                       aAliases, aUse);
        }
        if (!aUse.bSeen || !aUse.bOneConst || aUse.fConst == 0.0
            || std::fabs(aUse.fConst - std::round(aUse.fConst)) > 1e-7)
            continue;
        rInfo[nIndex].fAngleConst = aUse.fConst;
        rAngleAdjustments60000.insert(static_cast<sal_Int32>(nIndex));
    }
}

// Turns the polar handles into <a:ahPolar> records. Office measures the handle from the centre
// of the shape, so only a handle whose centre is the centre of the viewBox is written; the
// position is centre + radius * (cos, sin) of the angle, converted to the EMU extent.
void lcl_BuildPolarHandles(const std::vector<PolarHandleRaw>& rHandles,
                           const std::vector<AdjustmentInfo>& rInfo,
                           const std::set<sal_Int32>& rFrozen, OoxmlEqContext& rCtx,
                           std::vector<PolarHandleOut>& rOut)
{
    for (const PolarHandleRaw& rHandle : rHandles)
    {
        const sal_Int32 nAngle = rHandle.nAngleAdjust;
        // An angle that came from OOXML is in 60000ths already; the engine's own angle has to
        // be stored that way first.
        if (nAngle < 0 || o3tl::make_unsigned(nAngle) >= rInfo.size()
            || rInfo[nAngle].eKind != AdjustmentKind::Angle || rInfo[nAngle].bConflict
            || (rInfo[nAngle].fAngleConst == 0.0 && !rCtx.bRawAdjustments)
            || rFrozen.count(nAngle) > 0)
        {
            SAL_INFO("oox.shape.custgeom", "polar handle dropped: adjustment "
                                               << nAngle << " is not an angle, or is frozen");
            continue;
        }
        const sal_Int32 nRadius = rHandle.nRadiusAdjust;
        if (nRadius >= 0
            && (o3tl::make_unsigned(nRadius) >= rInfo.size() || rFrozen.count(nRadius) > 0
                || rInfo[nRadius].bConflict))
        {
            SAL_INFO("oox.shape.custgeom", "polar handle dropped: radius adjustment "
                                               << nRadius << " is frozen or in conflict");
            continue;
        }
        OString aCx;
        OString aCy;
        OString aRadius;
        if (rHandle.bPlanar)
        {
            aCx = lcl_HandleParameterToken(rHandle.aPosition.First, rCtx);
            aCy = lcl_HandleParameterToken(rHandle.aPosition.Second, rCtx);
            if (aCx.isEmpty() || aCy.isEmpty())
                continue;
        }
        else
        {
            // a centre given by an equation is not compared and the handle is dropped
            aCx = lcl_HandleParameterToken(rHandle.aPolar.First, rCtx);
            aCy = lcl_HandleParameterToken(rHandle.aPolar.Second, rCtx);
            if (aCx.isEmpty() || aCy.isEmpty() || aCx.toInt64() * 2 != rCtx.nViewBoxWidth
                || aCy.toInt64() * 2 != rCtx.nViewBoxHeight)
            {
                SAL_INFO("oox.shape.custgeom",
                         "polar handle dropped: centre is not the centre of the view box");
                continue;
            }
            aRadius = lcl_HandleParameterToken(rHandle.aRadius, rCtx);
            if (aRadius.isEmpty())
            {
                SAL_INFO("oox.shape.custgeom", "polar handle dropped: radius not expressible");
                continue;
            }
        }
        PolarHandleOut aOut;
        aOut.aGdRefAng = "adj" + OString::number(nAngle + 1);
        rCtx.rUsedAdjustments.insert(nAngle);
        aOut.aMinAng = "0"_ostr;
        aOut.aMaxAng = "21599999"_ostr;
        if (nRadius >= 0)
        {
            const sal_Int32 nScale = lcl_AdjustmentScale(AdjustmentKind::Radius, rCtx.nViewBoxWidth,
                                                         rCtx.nViewBoxHeight);
            aOut.aGdRefR = "adj" + OString::number(nRadius + 1);
            rCtx.rUsedAdjustments.insert(nRadius);
            if (rHandle.aMinR)
                aOut.aMinR = lcl_HandleRangeToken(*rHandle.aMinR, nScale, rCtx);
            else if (!rCtx.bRawAdjustments)
                aOut.aMinR = "0"_ostr;
            if (rHandle.aMaxR)
                aOut.aMaxR = lcl_HandleRangeToken(*rHandle.aMaxR, nScale, rCtx);
            else if (!rCtx.bRawAdjustments)
                aOut.aMaxR = "2147483647"_ostr;
            if ((rHandle.aMinR && aOut.aMinR.isEmpty()) || (rHandle.aMaxR && aOut.aMaxR.isEmpty()))
            {
                SAL_INFO("oox.shape.custgeom", "polar handle dropped: radius range not expressible");
                continue;
            }
        }
        OString aPx = aCx;
        OString aPy = aCy;
        if (!rHandle.bPlanar)
        {
            const OString aCos = rCtx.addGuide("cos " + aRadius + " " + aOut.aGdRefAng);
            const OString aSin = rCtx.addGuide("sin " + aRadius + " " + aOut.aGdRefAng);
            aPx = rCtx.addGuide("+- " + aCx + " " + aCos + " 0");
            aPy = rCtx.addGuide("+- " + aCy + " " + aSin + " 0");
        }
        if (rCtx.bRawAdjustments)
        {
            aOut.aPosX = aPx;
            aOut.aPosY = aPy;
        }
        else
        {
            aOut.aPosX = rCtx.extentToken(aPx, true);
            aOut.aPosY = rCtx.extentToken(aPy, false);
        }
        rOut.push_back(aOut);
    }
}

// An angle parameter of an arc command as a token in 60000ths of a degree: an equation that is
// an angle holds that already, a number is in degrees, anything else is a value in degrees that
// a guide scales. Empty when it cannot be expressed.
OString lcl_ArcAngleToken(const drawing::EnhancedCustomShapeParameter& rParam, OoxmlEqContext& rCtx)
{
    sal_Int32 nIndex = -1;
    // An equation that is an angle gives radians, which the shape reads as degrees here: the
    // arc keeps its number in that case. An alias of an adjustment stored in 60000ths holds
    // the degrees the shape reads, and its token is the bare adjustment.
    if (rParam.Type == drawing::EnhancedCustomShapeParameterType::EQUATION
        && (rParam.Value >>= nIndex) && nIndex >= 0
        && o3tl::make_unsigned(nIndex) < rCtx.rEqNames.size() && rCtx.rEqIsAngle[nIndex])
    {
        const ExpressionNode* pNode
            = rCtx.pNodes && o3tl::make_unsigned(nIndex) < rCtx.pNodes->size()
                  ? (*rCtx.pNodes)[nIndex].get()
                  : nullptr;
        if (pNode && pNode->getType() == ExpressionFunct::EnumAdjustment && rCtx.pAdjustmentInfo
            && pNode->getIndex() >= 0
            && o3tl::make_unsigned(pNode->getIndex()) < rCtx.pAdjustmentInfo->size()
            && rCtx.rAngleAdjustments60000.count(pNode->getIndex()) > 0
            && (*rCtx.pAdjustmentInfo)[pNode->getIndex()].fAngleConst == 180.0)
        {
            rCtx.rUsedAdjustments.insert(pNode->getIndex());
            return rCtx.rEqNames[nIndex];
        }
        return OString();
    }
    // An equation that is a number of degrees, or the X/60000 the importer writes for an
    // angle it read in 60000ths, gives the 60000ths directly.
    if (rParam.Type == drawing::EnhancedCustomShapeParameterType::EQUATION && rCtx.pNodes
        && nIndex >= 0 && o3tl::make_unsigned(nIndex) < rCtx.pNodes->size()
        && (*rCtx.pNodes)[nIndex])
    {
        const ExpressionNode* pNode = (*rCtx.pNodes)[nIndex].get();
        if (pNode->isConstant())
            return lcl_EmitConstant((*pNode)() * 60000.0, rCtx);
        if (pNode->getType() == ExpressionFunct::BinaryDiv && pNode->getChild(1)
            && pNode->getChild(1)->isConstant()
            && std::fabs((*pNode->getChild(1))() - 60000.0) < 1e-7)
            return lcl_EmitOoxmlNode(pNode->getChild(0), rCtx);
    }
    // An adjustment stored in 60000ths of a degree is the arc angle as it is when the
    // equations use it in degrees.
    if (rParam.Type == drawing::EnhancedCustomShapeParameterType::ADJUSTMENT
        && (rParam.Value >>= nIndex) && rCtx.rAngleAdjustments60000.count(nIndex) > 0
        && rCtx.pAdjustmentInfo && o3tl::make_unsigned(nIndex) < rCtx.pAdjustmentInfo->size()
        && (*rCtx.pAdjustmentInfo)[nIndex].fAngleConst == 180.0)
    {
        rCtx.rUsedAdjustments.insert(nIndex);
        return "adj" + OString::number(nIndex + 1);
    }
    if (rParam.Type == drawing::EnhancedCustomShapeParameterType::NORMAL)
    {
        double fValue = 0.0;
        if (rParam.Value >>= nIndex)
            fValue = nIndex;
        else if (!(rParam.Value >>= fValue))
            return OString();
        return lcl_EmitConstant(fValue * 60000.0, rCtx);
    }
    const OString aDegrees = lcl_HandleParameterToken(rParam, rCtx);
    if (aDegrees.isEmpty())
        return OString();
    return rCtx.addGuide("*/ " + aDegrees + " 60000 1");
}

// The point where the ray at an angle (60000ths) from the centre meets the ellipse, as guides:
// the presets build it the same way (blockArc).
void lcl_ArcRayPoint(std::string_view rCx, std::string_view rCy, std::string_view rWR,
                     std::string_view rHR, std::string_view rAngle, OoxmlEqContext& rCtx,
                     OString& rX, OString& rY)
{
    const OString aWt = rCtx.addGuide(OString::Concat("sin ") + rWR + " " + rAngle);
    const OString aHt = rCtx.addGuide(OString::Concat("cos ") + rHR + " " + rAngle);
    const OString aDx = rCtx.addGuide(OString::Concat("cat2 ") + rWR + " " + aHt + " " + aWt);
    const OString aDy = rCtx.addGuide(OString::Concat("sat2 ") + rHR + " " + aHt + " " + aWt);
    rX = rCtx.addGuide(OString::Concat("+- ") + rCx + " " + aDx + " 0");
    rY = rCtx.addGuide(OString::Concat("+- ") + rCy + " " + aDy + " 0");
}

// The swing from rStart to rEnd (60000ths) in the turning direction of the command: a clockwise
// arc swings by a positive angle, a counter-clockwise one by a negative angle.
OString lcl_ArcSwing(std::string_view rStart, std::string_view rEnd, bool bClockwise,
                     OoxmlEqContext& rCtx)
{
    const OString aSwing = rCtx.addGuide(OString::Concat("+- ") + rEnd + " 0 " + rStart);
    if (bClockwise)
    {
        // swing < 0: add a full turn
        const OString aNegative = rCtx.addGuide("*/ " + aSwing + " -1 1");
        const OString aPlusTurn = rCtx.addGuide("+- " + aSwing + " 21600000 0");
        return rCtx.addGuide("?: " + aNegative + " " + aPlusTurn + " " + aSwing);
    }
    // swing > 0: take a full turn off
    const OString aMinusTurn = rCtx.addGuide("+- " + aSwing + " 0 21600000");
    return rCtx.addGuide("?: " + aSwing + " " + aMinusTurn + " " + aSwing);
}

// A length of an arc in the space the arc is written in: the path's, or the extent of a
// stretched shape.
OString lcl_ArcLength(const OString& rToken, bool bX, OoxmlEqContext& rCtx)
{
    return rCtx.bStretched ? rCtx.extentToken(rToken, bX) : rToken;
}

// An angle of an arc, in 60000ths of a degree, in the space the arc is written in. The engine
// takes the angle on the unscaled ellipse and scales the point; when the two axes of a stretched
// shape are scaled differently, the ray through that point has another angle in the extent:
// its tangent grows by the ratio of the two scales, each the extent of its axis over the size
// of the view box on that axis. The legs are the extent of y and the extent of x brought to
// the view box of y, so that they stay in the magnitude of the extent.
OString lcl_ArcAngle(const OString& rToken, OoxmlEqContext& rCtx)
{
    if (!rCtx.bStretched)
        return rToken;
    OString aLegX = rCtx.aScaleX;
    if (rCtx.nViewBoxWidth != rCtx.nViewBoxHeight)
        aLegX = rCtx.addGuide("*/ " + rCtx.aScaleX + " " + OString::number(rCtx.nViewBoxHeight)
                              + " " + OString::number(rCtx.nViewBoxWidth));
    const OString aCos = rCtx.addGuide("cos " + aLegX + " " + rToken);
    const OString aSin = rCtx.addGuide("sin " + rCtx.aScaleY + " " + rToken);
    return rCtx.addGuide("at2 " + aCos + " " + aSin);
}

// The swing from one transformed angle to another, in the direction of the original swing. The
// transformed angles of a full turn are the same angle, so a turn is decided from the original
// swing, which the path gives exactly: a swing of a full turn stays one, in its direction.
OString lcl_ArcSwingLike(std::string_view rStart, std::string_view rEnd, std::string_view rSwing,
                         OoxmlEqContext& rCtx)
{
    const OString aDelta = rCtx.addGuide(OString::Concat("+- ") + rEnd + " 0 " + rStart);
    const OString aForward = rCtx.addGuide("?: " + aDelta + " " + aDelta + " "
                                           + rCtx.addGuide("+- " + aDelta + " 21600000 0"));
    const OString aNegative = rCtx.addGuide("*/ " + aDelta + " -1 1");
    const OString aMinusTurn = rCtx.addGuide("+- " + aDelta + " 0 21600000");
    const OString aBackward
        = rCtx.addGuide("?: " + aNegative + " " + aDelta + " " + aMinusTurn);
    const OString aSigned
        = rCtx.addGuide(OString::Concat("?: ") + rSwing + " " + aForward + " " + aBackward);
    const OString aSize = rCtx.addGuide(OString::Concat("abs ") + rSwing);
    const OString aOffTurn = rCtx.addGuide("+- 21600000 0 " + aSize);
    const OString aTurn
        = rCtx.addGuide(OString::Concat("?: ") + rSwing + " 21600000 -21600000");
    const OString aNonZero
        = rCtx.addGuide("?: " + aOffTurn + " " + aSigned + " " + aTurn);
    return rCtx.addGuide("?: " + aSize + " " + aNonZero + " 0");
}

// Fills the coordinate tokens of the arc commands whose parameters can all be expressed, so that
// the segment writer emits arcTo with guides and the adjustments behind them stay live. The
// slots of a command's pairs hold, in order: the start point of the arc, the radii, and the
// start and swing angle (60000ths); a slot the writer does not read repeats a token, so that the
// frozen-adjustment scan sees the pair as symbolic.
void lcl_CollectArcTokens(
    const cpo::uno::Sequence<drawing::EnhancedCustomShapeSegment>& rSegments,
    const cpo::uno::Sequence<drawing::EnhancedCustomShapeParameterPair>& rPairs,
    OoxmlEqContext& rCtx, CustomGeometryPlan& rPlan)
{
    sal_Int32 nPairIndex = 0;
    for (const drawing::EnhancedCustomShapeSegment& rSegment : rSegments)
    {
        sal_Int32 nPairsPerCommand = 0;
        switch (rSegment.Command)
        {
            case drawing::EnhancedCustomShapeSegmentCommand::MOVETO:
            case drawing::EnhancedCustomShapeSegmentCommand::LINETO:
            case drawing::EnhancedCustomShapeSegmentCommand::ELLIPTICALQUADRANTX:
            case drawing::EnhancedCustomShapeSegmentCommand::ELLIPTICALQUADRANTY:
                nPairsPerCommand = 1;
                break;
            case drawing::EnhancedCustomShapeSegmentCommand::CURVETO:
            case drawing::EnhancedCustomShapeSegmentCommand::ANGLEELLIPSETO:
            case drawing::EnhancedCustomShapeSegmentCommand::ANGLEELLIPSE:
                nPairsPerCommand = 3;
                break;
            case drawing::EnhancedCustomShapeSegmentCommand::QUADRATICCURVETO:
            case drawing::EnhancedCustomShapeSegmentCommand::ARCANGLETO:
                nPairsPerCommand = 2;
                break;
            case drawing::EnhancedCustomShapeSegmentCommand::ARCTO:
            case drawing::EnhancedCustomShapeSegmentCommand::ARC:
            case drawing::EnhancedCustomShapeSegmentCommand::CLOCKWISEARCTO:
            case drawing::EnhancedCustomShapeSegmentCommand::CLOCKWISEARC:
                nPairsPerCommand = 4;
                break;
            default:
                break;
        }
        const bool bArc
            = rSegment.Command == drawing::EnhancedCustomShapeSegmentCommand::ARCANGLETO
              || rSegment.Command == drawing::EnhancedCustomShapeSegmentCommand::ANGLEELLIPSETO
              || rSegment.Command == drawing::EnhancedCustomShapeSegmentCommand::ANGLEELLIPSE
              || rSegment.Command == drawing::EnhancedCustomShapeSegmentCommand::ARCTO
              || rSegment.Command == drawing::EnhancedCustomShapeSegmentCommand::ARC
              || rSegment.Command == drawing::EnhancedCustomShapeSegmentCommand::CLOCKWISEARCTO
              || rSegment.Command == drawing::EnhancedCustomShapeSegmentCommand::CLOCKWISEARC;
        for (sal_Int32 k = 0; k < rSegment.Count; ++k, nPairIndex += nPairsPerCommand)
        {
            if (nPairIndex + nPairsPerCommand > rPairs.getLength())
                break;
            const drawing::EnhancedCustomShapeParameterPair* pPair = &rPairs[nPairIndex];
            if (!bArc)
                continue;
            // an arc of plain numbers stays as it is, unless the path is in the extent
            bool bDepends = rCtx.bStretched;
            for (sal_Int32 i = 0; i < nPairsPerCommand; ++i)
            {
                for (const drawing::EnhancedCustomShapeParameter* pParam :
                     { &pPair[i].First, &pPair[i].Second })
                {
                    if (pParam->Type == drawing::EnhancedCustomShapeParameterType::EQUATION
                        || pParam->Type == drawing::EnhancedCustomShapeParameterType::ADJUSTMENT)
                        bDepends = true;
                }
            }
            if (!bDepends)
                continue;
            std::vector<OString> aTokens;
            switch (rSegment.Command)
            {
                case drawing::EnhancedCustomShapeSegmentCommand::ARCANGLETO:
                {
                    const OString aWR = lcl_HandleParameterToken(pPair[0].First, rCtx);
                    const OString aHR = lcl_HandleParameterToken(pPair[0].Second, rCtx);
                    const OString aStart = lcl_ArcAngleToken(pPair[1].First, rCtx);
                    const OString aSwing = lcl_ArcAngleToken(pPair[1].Second, rCtx);
                    if (aWR.isEmpty() || aHR.isEmpty() || aStart.isEmpty() || aSwing.isEmpty())
                        break;
                    if (rCtx.bStretched)
                    {
                        const OString aStart2 = lcl_ArcAngle(aStart, rCtx);
                        const OString aEnd2 = lcl_ArcAngle(
                            rCtx.addGuide("+- " + aStart + " " + aSwing + " 0"), rCtx);
                        aTokens = { lcl_ArcLength(aWR, true, rCtx), lcl_ArcLength(aHR, false, rCtx),
                                    aStart2, lcl_ArcSwingLike(aStart2, aEnd2, aSwing, rCtx) };
                        break;
                    }
                    aTokens = { aWR, aHR, aStart, aSwing };
                    break;
                }
                case drawing::EnhancedCustomShapeSegmentCommand::ANGLEELLIPSETO:
                case drawing::EnhancedCustomShapeSegmentCommand::ANGLEELLIPSE:
                {
                    const OString aCxPath = lcl_PathUnitToken(pPair[0].First, true, rCtx);
                    const OString aCyPath = lcl_PathUnitToken(pPair[0].Second, false, rCtx);
                    const OString aWRPath = lcl_PathUnitToken(pPair[1].First, true, rCtx);
                    const OString aHRPath = lcl_PathUnitToken(pPair[1].Second, false, rCtx);
                    const OString aStartPath = lcl_ArcAngleToken(pPair[2].First, rCtx);
                    const OString aEndPath = lcl_ArcAngleToken(pPair[2].Second, rCtx);
                    if (aCxPath.isEmpty() || aCyPath.isEmpty() || aWRPath.isEmpty()
                        || aHRPath.isEmpty() || aStartPath.isEmpty() || aEndPath.isEmpty())
                        break;
                    const OString aCx = lcl_ArcLength(aCxPath, true, rCtx);
                    const OString aCy = lcl_ArcLength(aCyPath, false, rCtx);
                    const OString aWR = lcl_ArcLength(aWRPath, true, rCtx);
                    const OString aHR = lcl_ArcLength(aHRPath, false, rCtx);
                    const OString aStart = lcl_ArcAngle(aStartPath, rCtx);
                    const OString aEnd = lcl_ArcAngle(aEndPath, rCtx);
                    OString aSx;
                    OString aSy;
                    lcl_ArcRayPoint(aCx, aCy, aWR, aHR, aStart, rCtx, aSx, aSy);
                    OString aSwing = lcl_ArcSwing(aStart, aEnd, true, rCtx);
                    if (rCtx.bStretched)
                    {
                        // a full turn, which the transformed angles cannot tell from none,
                        // stays a full turn: the angles of the path are a turn apart
                        const OString aPathDelta = rCtx.addGuide(
                            "abs " + rCtx.addGuide("+- " + aEndPath + " 0 " + aStartPath));
                        const OString aOffTurn = rCtx.addGuide(
                            "abs " + rCtx.addGuide("+- " + aPathDelta + " 0 21600000"));
                        aSwing = rCtx.addGuide("?: " + aOffTurn + " " + aSwing + " 21600000");
                    }
                    aTokens = { aSx, aSy, aWR, aHR, aStart, aSwing };
                    break;
                }
                case drawing::EnhancedCustomShapeSegmentCommand::ARCTO:
                case drawing::EnhancedCustomShapeSegmentCommand::ARC:
                case drawing::EnhancedCustomShapeSegmentCommand::CLOCKWISEARCTO:
                case drawing::EnhancedCustomShapeSegmentCommand::CLOCKWISEARC:
                {
                    // in the space the arc is written in, so that the rays keep their angles
                    std::array<OString, 4> aXPath;
                    std::array<OString, 4> aYPath;
                    bool bExpressible = true;
                    for (size_t i = 0; i < 4; ++i)
                    {
                        aXPath[i] = lcl_PathUnitToken(pPair[i].First, true, rCtx);
                        aYPath[i] = lcl_PathUnitToken(pPair[i].Second, false, rCtx);
                        if (aXPath[i].isEmpty() || aYPath[i].isEmpty())
                            bExpressible = false;
                    }
                    if (!bExpressible)
                        break;
                    const OString aX1 = lcl_ArcLength(aXPath[0], true, rCtx);
                    const OString aY1 = lcl_ArcLength(aYPath[0], false, rCtx);
                    const OString aX2 = lcl_ArcLength(aXPath[1], true, rCtx);
                    const OString aY2 = lcl_ArcLength(aYPath[1], false, rCtx);
                    const OString aX3 = lcl_ArcLength(aXPath[2], true, rCtx);
                    const OString aY3 = lcl_ArcLength(aYPath[2], false, rCtx);
                    const OString aX4 = lcl_ArcLength(aXPath[3], true, rCtx);
                    const OString aY4 = lcl_ArcLength(aYPath[3], false, rCtx);
                    // the ellipse of the bounding box
                    const OString aWR = rCtx.addGuide(
                        "*/ " + rCtx.addGuide("abs " + rCtx.addGuide("+- " + aX2 + " 0 " + aX1))
                        + " 1 2");
                    const OString aHR = rCtx.addGuide(
                        "*/ " + rCtx.addGuide("abs " + rCtx.addGuide("+- " + aY2 + " 0 " + aY1))
                        + " 1 2");
                    const OString aCx = rCtx.addGuide("+/ " + aX1 + " " + aX2 + " 2");
                    const OString aCy = rCtx.addGuide("+/ " + aY1 + " " + aY2 + " 2");
                    // the angles of the rays from the centre through the two points
                    const OString aStartDX = rCtx.addGuide("+- " + aX3 + " 0 " + aCx);
                    const OString aStartDY = rCtx.addGuide("+- " + aY3 + " 0 " + aCy);
                    const OString aStart = rCtx.addGuide("at2 " + aStartDX + " " + aStartDY);
                    const OString aEndDX = rCtx.addGuide("+- " + aX4 + " 0 " + aCx);
                    const OString aEndDY = rCtx.addGuide("+- " + aY4 + " 0 " + aCy);
                    const OString aEnd = rCtx.addGuide("at2 " + aEndDX + " " + aEndDY);
                    const bool bClockwise
                        = rSegment.Command
                              == drawing::EnhancedCustomShapeSegmentCommand::CLOCKWISEARCTO
                          || rSegment.Command
                                 == drawing::EnhancedCustomShapeSegmentCommand::CLOCKWISEARC;
                    OString aSx;
                    OString aSy;
                    lcl_ArcRayPoint(aCx, aCy, aWR, aHR, aStart, rCtx, aSx, aSy);
                    const OString aSwing = lcl_ArcSwing(aStart, aEnd, bClockwise, rCtx);
                    aTokens = { aSx, aSy, aWR, aHR, aStart, aSwing, aEnd, aEnd };
                    break;
                }
                default:
                    break;
            }
            if (aTokens.empty() || rCtx.bFailed)
            {
                if (rCtx.bStretched)
                {
                    rCtx.fail("arc not expressible");
                    return;
                }
                rCtx.bFailed = false;
                rCtx.aFailure.clear();
                continue;
            }
            for (size_t i = 0; i < aTokens.size(); ++i)
                rPlan.aCoordTokens[2 * nPairIndex + i] = aTokens[i];
        }
    }
}

// The formula a guide token stands for, or "val token" when it is not a guide of the context.
OString lcl_FormulaOfToken(std::string_view rToken, const OoxmlEqContext& rCtx)
{
    for (const Guide& rGuide : rCtx.rGuides)
        if (rGuide.sName == rToken)
            return rGuide.sFormula;
    return OString::Concat("val ") + rToken;
}

// The glue points of a parametric shape: each coordinate, a number or an equation, is converted
// to the EMU extent of the shape through the w and h built-ins, so that a connector attached in
// Office follows the adjustment values like the rest of the geometry. Returns false when a glue
// point cannot be expressed.
bool lcl_BuildGluePointGuides(
    const cpo::uno::Sequence<drawing::EnhancedCustomShapeParameterPair>& rGluePoints,
    OoxmlEqContext& rCtx, std::vector<Guide>& rGuides)
{
    sal_Int32 nIndex = 0;
    for (const drawing::EnhancedCustomShapeParameterPair& rGluePoint : rGluePoints)
    {
        ++nIndex;
        const OString aX = lcl_PathUnitToken(rGluePoint.First, true, rCtx);
        const OString aY = lcl_PathUnitToken(rGluePoint.Second, false, rCtx);
        if (aX.isEmpty() || aY.isEmpty())
            return false;
        // A glue point of a shape that came from OOXML is in the extent of the shape unless it
        // is a number, which is in the path's space; the guide of an equation is repeated so
        // that the connection site reads like the one the file had.
        const bool bXInExtent = rCtx.bRawAdjustments && aX.toInt64() == 0 && aX != "0";
        const bool bYInExtent = rCtx.bRawAdjustments && aY.toInt64() == 0 && aY != "0";
        const OString aFormulaX
            = bXInExtent ? lcl_FormulaOfToken(aX, rCtx) : rCtx.extentFormula(aX, true);
        const OString aFormulaY
            = bYInExtent ? lcl_FormulaOfToken(aY, rCtx) : rCtx.extentFormula(aY, false);
        rGuides.push_back({ "GluePoint" + OString::number(nIndex) + "X", aFormulaX });
        rGuides.push_back({ "GluePoint" + OString::number(nIndex) + "Y", aFormulaY });
    }
    return true;
}

// Adds the operands of a formula that are names to rNames.
void lcl_CollectNamesOfFormula(std::string_view rFormula, std::set<OString>& rNames)
{
    std::size_t nPos = 0;
    while (nPos != std::string_view::npos)
    {
        const std::string_view aToken = o3tl::getToken(rFormula, ' ', nPos);
        if (!aToken.empty() && !rtl::isAsciiDigit(static_cast<unsigned char>(aToken[0]))
            && aToken[0] != '-')
            rNames.insert(OString(aToken));
    }
}

// Drops the guides that nothing refers to: not a coordinate, a handle, the text rectangle, a
// connection site or a guide that is kept. A shape that came from OOXML with its points as
// numbers has such guides, as its equations serve only the connection sites, which repeat
// them.
void lcl_PruneUnreferencedGuides(CustomGeometryPlan& rPlan)
{
    std::set<OString> aReferenced;
    for (const OString& rToken : rPlan.aCoordTokens)
        if (!rToken.isEmpty())
            aReferenced.insert(rToken);
    for (const std::pair<const sal_Int32, std::array<OString, 4>>& rArc : rPlan.aQuadrantArcs)
        for (const OString& rToken : rArc.second)
            aReferenced.insert(rToken);
    for (const XYHandleOut& rHandle : rPlan.aXYHandles)
        for (const OString* pField :
             { &rHandle.aGdRefX, &rHandle.aMinX, &rHandle.aMaxX, &rHandle.aGdRefY, &rHandle.aMinY,
               &rHandle.aMaxY, &rHandle.aPosX, &rHandle.aPosY })
            aReferenced.insert(*pField);
    for (const PolarHandleOut& rHandle : rPlan.aPolarHandles)
        for (const OString* pField :
             { &rHandle.aGdRefR, &rHandle.aMinR, &rHandle.aMaxR, &rHandle.aGdRefAng,
               &rHandle.aMinAng, &rHandle.aMaxAng, &rHandle.aPosX, &rHandle.aPosY })
            aReferenced.insert(*pField);
    for (const OString* pField : { &rPlan.aTextAreaRect.left, &rPlan.aTextAreaRect.top,
                                   &rPlan.aTextAreaRect.right, &rPlan.aTextAreaRect.bottom })
        aReferenced.insert(*pField);
    // A guide is defined before its use, so one pass from the end finds every dependency.
    for (std::vector<Guide>::reverse_iterator it = rPlan.aGuides.rbegin();
         it != rPlan.aGuides.rend(); ++it)
    {
        if (it->sName.startsWith("GluePoint"))
            aReferenced.insert(it->sName);
        if (aReferenced.count(it->sName) > 0)
            lcl_CollectNamesOfFormula(it->sFormula, aReferenced);
    }
    std::erase_if(rPlan.aGuides, [&aReferenced](const Guide& rGuide) {
        return aReferenced.count(rGuide.sName) == 0;
    });
}

// Builds the parametric part of the plan: equation guides, symbolic path coordinates and the
// adjustment values they reference. Returns false, leaving rPlan as it was, when the shape
// cannot be expressed that way; the caller then writes resolved coordinates as before.
bool lcl_BuildParametricPlan(
    const EnhancedCustomShape2d& rCustomShape2d,
    const cpo::uno::Sequence<OUString>& rEquationStrings,
    const cpo::uno::Sequence<drawing::EnhancedCustomShapeSegment>& rSegments,
    const cpo::uno::Sequence<drawing::EnhancedCustomShapeParameterPair>& rPairs,
    const cpo::uno::Sequence<beans::PropertyValues>& rHandles, sal_Int32 nAdjustmentCount,
    const cpo::uno::Sequence<drawing::EnhancedCustomShapeParameterPair>& rGluePoints,
    sal_Int32 nViewBoxWidth, sal_Int32 nViewBoxHeight, bool bFromOOXML, bool bStretchX,
    bool bStretchY, sal_Int32 nEmuPerLogicUnit, CustomGeometryPlan& rPlan)
{
    // The handles decide how each adjustment is stored.
    std::vector<AdjustmentInfo> aAdjustmentInfo(nAdjustmentCount);
    std::vector<XYHandleRaw> aXYHandlesRaw;
    std::vector<PolarHandleRaw> aPolarHandlesRaw;
    const tools::Rectangle& rLogicRect = rCustomShape2d.GetLogicRect();
    lcl_CollectHandles(rHandles, rLogicRect.GetHeight() > rLogicRect.GetWidth(), aXYHandlesRaw,
                       aPolarHandlesRaw, aAdjustmentInfo);

    std::vector<std::shared_ptr<ExpressionNode>> aNodes;
    if (!lcl_ParseEquations(rCustomShape2d, rEquationStrings, aNodes))
    {
        SAL_INFO("oox.shape.custgeom", "not parametric: the equations cannot be parsed");
        return false;
    }
    std::set<sal_Int32> aAngleAdjustments60000;
    lcl_ResolveAngleAdjustments(aNodes, aAdjustmentInfo, aAngleAdjustments60000);

    EquationGuideSet aEquations;
    if (!lcl_CreateOoxmlGuides(aNodes, aAngleAdjustments60000, aAdjustmentInfo, nViewBoxWidth,
                               nViewBoxHeight, bFromOOXML, bStretchX, bStretchY, nEmuPerLogicUnit,
                               aEquations))
        return false;
    OoxmlEqContext aContext{ aEquations.aGuides,     aEquations.aUsedAdjustments,
                             aEquations.aEqNames,    aEquations.aEqIsAngle,
                             aAngleAdjustments60000, aEquations.aGuideByFormula };
    aContext.nViewBoxWidth = nViewBoxWidth;
    aContext.nViewBoxHeight = nViewBoxHeight;
    aContext.pAdjustmentInfo = &aAdjustmentInfo;
    aContext.bRawAdjustments = bFromOOXML;
    aContext.nEmuPerLogicUnit = nEmuPerLogicUnit;
    aContext.bStretched = bStretchX || bStretchY;
    if (bStretchX)
        aContext.aScaleX = "ss"_ostr;
    if (bStretchY)
        aContext.aScaleY = "ss"_ostr;
    aContext.pNodes = &aEquations.aNodes;

    CustomGeometryPlan aPlan = rPlan;
    aPlan.bPathInExtent = aContext.bStretched;
    lcl_CollectCoordinateTokens(rSegments, rPairs, aContext, aPlan);
    if (aContext.bFailed)
    {
        SAL_INFO("oox.shape.custgeom", "not parametric: coordinates: " << aContext.aFailure);
        return false;
    }
    lcl_CollectArcTokens(rSegments, rPairs, aContext, aPlan);
    if (aContext.bFailed)
    {
        SAL_INFO("oox.shape.custgeom", "not parametric: arcs: " << aContext.aFailure);
        return false;
    }

    // A handle whose adjustment also feeds a coordinate that stays a number would move only
    // part of the geometry.
    std::set<sal_Int32> aFrozen;
    lcl_CollectFrozenAdjustments(rPairs, aPlan.aCoordTokens, aEquations, aFrozen);
    lcl_BuildXYHandles(aXYHandlesRaw, aAdjustmentInfo, aFrozen, aContext, aPlan.aXYHandles);
    lcl_BuildPolarHandles(aPolarHandlesRaw, aAdjustmentInfo, aFrozen, aContext,
                          aPlan.aPolarHandles);
    if (aContext.bFailed)
    {
        SAL_INFO("oox.shape.custgeom", "not parametric: handles: " << aContext.aFailure);
        return false;
    }

    // The glue points follow the equation guides they refer to.
    std::vector<Guide> aGluePointGuides;
    if (!lcl_BuildGluePointGuides(rGluePoints, aContext, aGluePointGuides) || aContext.bFailed)
    {
        SAL_INFO("oox.shape.custgeom", "not parametric: glue points: " << aContext.aFailure);
        return false;
    }

    std::set<sal_Int32> aDeclaredAdjustments = aEquations.aUsedAdjustments;
    for (const Guide& rGuide : aPlan.aGuides)
        lcl_CollectAdjustmentsOfFormula(rGuide.sFormula, aDeclaredAdjustments);
    for (const Guide& rGuide : aEquations.aGuides)
        lcl_CollectAdjustmentsOfFormula(rGuide.sFormula, aDeclaredAdjustments);

    // <a:avLst>: the current value of every referenced adjustment in its storage units; a plain
    // value has to be a whole number.
    for (const sal_Int32 nAdjustment : aDeclaredAdjustments)
    {
        drawing::EnhancedCustomShapeParameter aParameter;
        aParameter.Type = drawing::EnhancedCustomShapeParameterType::ADJUSTMENT;
        aParameter.Value <<= nAdjustment;
        double fValue = 0.0;
        rCustomShape2d.GetParameter(fValue, aParameter, false, false);
        const AdjustmentKind eKind
            = nAdjustment >= 0 && o3tl::make_unsigned(nAdjustment) < aAdjustmentInfo.size()
                  ? aAdjustmentInfo[nAdjustment].eKind
                  : AdjustmentKind::Free;
        const sal_Int32 nScale = lcl_AdjustmentScale(eKind, nViewBoxWidth, nViewBoxHeight);
        if (bFromOOXML)
        {
            // The value is in the units Office gave it; a dragged handle leaves a fraction of
            // them, which is below any visible precision.
            fValue = std::round(fValue);
        }
        else if (nScale != 0)
            fValue = fValue * 100000.0 / nScale;
        else if (eKind == AdjustmentKind::Angle && aAngleAdjustments60000.count(nAdjustment) > 0)
        {
            // The angle in the unit the idiom's c gives becomes 60000ths of a degree, as it
            // is: a plain use of it reads the number the shape has, negative or beyond a turn
            // included.
            const double f60000ths = fValue * 10800000.0 / aAdjustmentInfo[nAdjustment].fAngleConst;
            if (std::fabs(f60000ths) > 2147483647.0)
            {
                SAL_INFO("oox.shape.custgeom", "not parametric: angle value too large");
                return false;
            }
            fValue = std::lround(f60000ths);
        }
        else if (std::fabs(fValue - std::round(fValue)) > 1e-7)
        {
            SAL_INFO("oox.shape.custgeom", "not parametric: adjustment " << nAdjustment
                                               << " is a plain value that is not whole");
            return false;
        }
        if (std::fabs(fValue) > 2147483647.0)
        {
            SAL_INFO("oox.shape.custgeom", "not parametric: adjustment value too large");
            return false;
        }
        aPlan.aAdjustments.push_back({ "adj" + OString::number(nAdjustment + 1),
                                       "val " + OString::number(std::lround(fValue)) });
    }

    // A shape that neither equations nor adjustments drive stays as it is.
    if (aPlan.aAdjustments.empty() && aEquations.aGuides.empty())
    {
        SAL_INFO("oox.shape.custgeom", "not parametric: no equations and no adjustments");
        return false;
    }

    // The equation guides follow the text-area guides, so that the latter keep their position
    // in the list, and the glue points come last.
    aPlan.aGuides.insert(aPlan.aGuides.end(), aEquations.aGuides.begin(), aEquations.aGuides.end());
    aPlan.aGuides.insert(aPlan.aGuides.end(), aGluePointGuides.begin(), aGluePointGuides.end());
    lcl_PruneUnreferencedGuides(aPlan);

    std::set<OUString> aGuideNames;
    std::set<OUString> aAdjustmentNames;
    for (const Guide& rGuide : aPlan.aAdjustments)
        aAdjustmentNames.insert(OUString::fromUtf8(rGuide.sName));
    for (const Guide& rGuide : aPlan.aGuides)
    {
        if (!IsValidOOXMLFormula(OUString::fromUtf8(rGuide.sFormula), aGuideNames,
                                 aAdjustmentNames))
        {
            SAL_WARN("oox.shape", "custGeom guide not expressible: " << rGuide.sFormula);
            return false;
        }
        aGuideNames.insert(OUString::fromUtf8(rGuide.sName));
    }
    std::vector<OString> aPlanTokens = aPlan.aCoordTokens;
    for (const std::pair<const sal_Int32, std::array<OString, 4>>& rArc : aPlan.aQuadrantArcs)
        aPlanTokens.insert(aPlanTokens.end(), rArc.second.begin(), rArc.second.end());
    for (const OString& rToken : aPlanTokens)
    {
        if (rToken.isEmpty() || rToken.toInt64() != 0 || rToken == "0")
            continue;
        const OUString aToken = OUString::fromUtf8(rToken);
        if (aGuideNames.find(aToken) == aGuideNames.end()
            && aAdjustmentNames.find(aToken) == aAdjustmentNames.end() && aToken != u"w"
            && aToken != u"h")
        {
            SAL_INFO("oox.shape.custgeom", "not parametric: token not declared: " << rToken);
            return false;
        }
    }
    std::vector<OString> aHandleTokens;
    for (const XYHandleOut& rHandle : aPlan.aXYHandles)
        aHandleTokens.insert(aHandleTokens.end(),
                             { rHandle.aGdRefX, rHandle.aMinX, rHandle.aMaxX, rHandle.aGdRefY,
                               rHandle.aMinY, rHandle.aMaxY, rHandle.aPosX, rHandle.aPosY });
    for (const PolarHandleOut& rHandle : aPlan.aPolarHandles)
        aHandleTokens.insert(aHandleTokens.end(),
                             { rHandle.aGdRefR, rHandle.aMinR, rHandle.aMaxR, rHandle.aGdRefAng,
                               rHandle.aMinAng, rHandle.aMaxAng, rHandle.aPosX, rHandle.aPosY });
    for (const OString& rToken : aHandleTokens)
    {
        if (rToken.isEmpty() || rToken.toInt64() != 0 || rToken == "0")
            continue;
        const OUString aToken = OUString::fromUtf8(rToken);
        if (aGuideNames.find(aToken) == aGuideNames.end()
            && aAdjustmentNames.find(aToken) == aAdjustmentNames.end() && aToken != u"w"
            && aToken != u"h")
        {
            SAL_INFO("oox.shape.custgeom", "not parametric: token not declared: " << rToken);
            return false;
        }
    }

    rPlan = aPlan;
    return true;
}

// A shape states its geometry as a list of equations, and one equation reaches the ones before
// it by number. The OOXML grammar names a guide instead, so every equation a formula rests on
// is written as a guide of its own and named from there.
typedef std::function<OString(sal_Int32)> EquationNamer;
// Takes a formula, writes a guide holding it and hands back the name of that guide.
typedef std::function<OString(const OString&)> HelperGuideWriter;

// Reads one piece of a formula: a whole number, the width or the height of the shape, or one
// of the equations. A piece the writer cannot express reads as an empty string.
OString lclReadAtom(const OUString& rAtom, const EquationNamer& rNameEquation)
{
    if (rAtom.isEmpty())
        return {};
    if (rAtom == "logwidth")
        return "w"_ostr;
    if (rAtom == "logheight")
        return "h"_ostr;
    if (rAtom[0] == '?')
    {
        const OUString aIndex = rAtom.copy(1);
        const sal_Int32 nIndex = aIndex.toInt32();
        if (aIndex.isEmpty() || OUString::number(nIndex) != aIndex)
            return {};
        return rNameEquation(nIndex);
    }
    const sal_Int64 nValue = rAtom.toInt64();
    if (OUString::number(nValue) != rAtom)
        return {};
    return OString::number(nValue);
}

// Hands back where the given character joins the two halves of an expression, outside any pair
// of brackets, or -1. The rightmost such place is taken, so that a row of them is read from the
// left, and the first character is never one, because a sign there belongs to the number after
// it.
sal_Int32 lclFindOperator(const OUString& rText, sal_Unicode cOperator)
{
    static constexpr std::u16string_view aSigned = u"+-*/(,";
    sal_Int32 nDepth = 0;
    sal_Int32 nFound = -1;
    for (sal_Int32 nPos = 0; nPos < rText.getLength(); ++nPos)
    {
        const sal_Unicode cChar = rText[nPos];
        if (cChar == '(')
            ++nDepth;
        else if (cChar == ')')
            --nDepth;
        else if (cChar == cOperator && nDepth == 0 && nPos > 0
                 && aSigned.find(rText[nPos - 1]) == std::u16string_view::npos)
        {
            // A character that follows another operator is the sign of the number after it.
            nFound = nPos;
        }
    }
    return nFound;
}

// True when the brackets around the whole expression are one pair, so that dropping them
// leaves the expression whole.
bool lclIsWrappedInBrackets(const OUString& rText)
{
    if (rText.getLength() < 2 || rText[0] != '(' || rText[rText.getLength() - 1] != ')')
        return false;
    sal_Int32 nDepth = 0;
    for (sal_Int32 nPos = 0; nPos < rText.getLength() - 1; ++nPos)
    {
        if (rText[nPos] == '(')
            ++nDepth;
        else if (rText[nPos] == ')' && --nDepth == 0)
            return false;
    }
    return true;
}

// Splits the arguments of a call on the commas that lie outside any pair of brackets.
std::vector<OUString> lclSplitArguments(const OUString& rText)
{
    std::vector<OUString> aParts;
    sal_Int32 nDepth = 0;
    sal_Int32 nStart = 0;
    for (sal_Int32 nPos = 0; nPos < rText.getLength(); ++nPos)
    {
        const sal_Unicode cChar = rText[nPos];
        if (cChar == '(')
            ++nDepth;
        else if (cChar == ')')
            --nDepth;
        else if (cChar == ',' && nDepth == 0)
        {
            aParts.push_back(rText.copy(nStart, nPos - nStart));
            nStart = nPos + 1;
        }
    }
    aParts.push_back(rText.copy(nStart));
    return aParts;
}

OString lclConvertEquation(const OUString& rEquation, const EquationNamer& rNameEquation,
                           const HelperGuideWriter& rWriteHelper, sal_Int32 nDepth);

// Hands back the name of a piece a formula can carry: a number, the width or the height, or
// the name of a guide that holds the rest of the expression.
OString lclConvertOperand(const OUString& rText, const EquationNamer& rNameEquation,
                          const HelperGuideWriter& rWriteHelper, sal_Int32 nDepth)
{
    const OString aAtom = lclReadAtom(rText, rNameEquation);
    if (!aAtom.isEmpty())
        return aAtom;
    const OString aFormula = lclConvertEquation(rText, rNameEquation, rWriteHelper, nDepth + 1);
    if (aFormula.isEmpty())
        return {};
    return rWriteHelper(aFormula);
}

// Turns one equation of a shape into a formula of the OOXML grammar, which states one
// operation over three pieces at a time. An expression that holds more than that is broken up
// over guides of its own. An equation the writer cannot express yields an empty formula.
OString lclConvertEquation(const OUString& rEquation, const EquationNamer& rNameEquation,
                           const HelperGuideWriter& rWriteHelper, sal_Int32 nDepth)
{
    // A shape whose equations run deeper than this is beyond what the writer unpicks.
    if (nDepth > 16)
        return {};

    OUString aText = rEquation.replaceAll(" ", "");
    while (lclIsWrappedInBrackets(aText))
        aText = aText.copy(1, aText.getLength() - 2);
    if (aText.isEmpty())
        return {};

    static constexpr struct
    {
        std::u16string_view aCall;
        std::string_view aToken;
        int nArguments;
    } aCalls[] = {
        { u"if(", "?:", 3 }, { u"min(", "min", 2 }, { u"max(", "max", 2 },
        { u"abs(", "abs", 1 }, { u"sqrt(", "sqrt", 1 },
    };
    for (const auto& rCall : aCalls)
    {
        if (!aText.startsWith(rCall.aCall) || !aText.endsWith(u")"))
            continue;
        const sal_Int32 nInside = rCall.aCall.size();
        const OUString aArguments = aText.copy(nInside, aText.getLength() - nInside - 1);
        const std::vector<OUString> aParts = lclSplitArguments(aArguments);
        if (static_cast<int>(aParts.size()) != rCall.nArguments)
            return {};
        OString aFormula(rCall.aToken);
        for (const OUString& rPart : aParts)
        {
            const OString aOperand = lclConvertOperand(rPart, rNameEquation, rWriteHelper, nDepth);
            if (aOperand.isEmpty())
                return {};
            aFormula += " " + aOperand;
        }
        return aFormula;
    }

    // The sum and the difference share one operation, which takes the first piece, adds the
    // second and takes the third away.
    sal_Int32 nPlus = lclFindOperator(aText, '+');
    if (nPlus >= 0)
    {
        const OUString aRest = aText.copy(nPlus + 1);
        const sal_Int32 nMinus = lclFindOperator(aRest, '-');
        const OUString aFirst = aText.copy(0, nPlus);
        const OUString aSecond = nMinus >= 0 ? aRest.copy(0, nMinus) : aRest;
        const OUString aThird = nMinus >= 0 ? aRest.copy(nMinus + 1) : u"0"_ustr;
        const OString aOne = lclConvertOperand(aFirst, rNameEquation, rWriteHelper, nDepth);
        const OString aTwo = lclConvertOperand(aSecond, rNameEquation, rWriteHelper, nDepth);
        const OString aThree = lclConvertOperand(aThird, rNameEquation, rWriteHelper, nDepth);
        if (aOne.isEmpty() || aTwo.isEmpty() || aThree.isEmpty())
            return {};
        return "+- " + aOne + " " + aTwo + " " + aThree;
    }
    const sal_Int32 nMinus = lclFindOperator(aText, '-');
    if (nMinus >= 0)
    {
        const OString aOne
            = lclConvertOperand(aText.copy(0, nMinus), rNameEquation, rWriteHelper, nDepth);
        const OString aTwo
            = lclConvertOperand(aText.copy(nMinus + 1), rNameEquation, rWriteHelper, nDepth);
        if (aOne.isEmpty() || aTwo.isEmpty())
            return {};
        return "+- " + aOne + " 0 " + aTwo;
    }

    // The product and the quotient share one operation, which takes the first piece, multiplies
    // by the second and divides by the third.
    const sal_Int32 nTimes = lclFindOperator(aText, '*');
    if (nTimes >= 0)
    {
        const OUString aRest = aText.copy(nTimes + 1);
        const sal_Int32 nOver = lclFindOperator(aRest, '/');
        const OString aOne
            = lclConvertOperand(aText.copy(0, nTimes), rNameEquation, rWriteHelper, nDepth);
        const OString aTwo = lclConvertOperand(nOver >= 0 ? aRest.copy(0, nOver) : aRest,
                                               rNameEquation, rWriteHelper, nDepth);
        const OString aThree = nOver >= 0 ? lclConvertOperand(aRest.copy(nOver + 1), rNameEquation,
                                                              rWriteHelper, nDepth)
                                          : "1"_ostr;
        if (aOne.isEmpty() || aTwo.isEmpty() || aThree.isEmpty())
            return {};
        return "*/ " + aOne + " " + aTwo + " " + aThree;
    }
    const sal_Int32 nOver = lclFindOperator(aText, '/');
    if (nOver >= 0)
    {
        const OString aOne
            = lclConvertOperand(aText.copy(0, nOver), rNameEquation, rWriteHelper, nDepth);
        const OString aTwo
            = lclConvertOperand(aText.copy(nOver + 1), rNameEquation, rWriteHelper, nDepth);
        if (aOne.isEmpty() || aTwo.isEmpty())
            return {};
        return "*/ " + aOne + " 1 " + aTwo;
    }

    const OString aAtom = lclReadAtom(aText, rNameEquation);
    if (aAtom.isEmpty())
        return {};
    return "val " + aAtom;
}

// Writes the equations a shape carries as guides, one guide to an equation, so that a formula
// can name the equations it rests on. An equation is written the first time it is asked for,
// after the ones it rests on, and a formula the writer cannot express is left out entirely.
class EquationGuides
{
    const cpo::uno::Sequence<OUString>& mrEquations;
    std::vector<Guide>& mrGuideList;
    std::set<OUString> maNames;
    std::map<sal_Int32, OString> maWritten;
    std::set<sal_Int32> maUnderway;
    sal_Int32 mnHelperCount = 0;

    OString Write(const OString& rName, const OString& rFormula)
    {
        if (!IsValidOOXMLFormula(OUString::fromUtf8(rFormula), maNames))
            return {};
        mrGuideList.push_back({ rName, rFormula });
        maNames.insert(OUString::fromUtf8(rName));
        return rName;
    }

    OString WriteHelper(const OString& rFormula)
    {
        return Write("gdHelper" + OString::number(mnHelperCount++), rFormula);
    }

    // Drops the guides written since the list held nSize of them, so that an equation the writer
    // gives up on leaves nothing of its own behind.
    void RollBackTo(size_t nSize)
    {
        while (mrGuideList.size() > nSize)
        {
            maNames.erase(OUString::fromUtf8(mrGuideList.back().sName));
            mrGuideList.pop_back();
        }
    }

    OString Name(sal_Int32 nIndex)
    {
        if (nIndex < 0 || nIndex >= mrEquations.getLength())
            return {};
        // The answer for an equation is kept, whether it was written or given up on, so that an
        // equation many others rest on is walked once.
        const auto aFound = maWritten.find(nIndex);
        if (aFound != maWritten.end())
            return aFound->second;
        // An equation that reaches itself, around however many others, has no value to write.
        if (!maUnderway.insert(nIndex).second)
            return {};
        const size_t nWritten = mrGuideList.size();
        const OString aFormula = Convert(mrEquations[nIndex]);
        maUnderway.erase(nIndex);
        OString aName;
        if (!aFormula.isEmpty())
            aName = Write("gdEquation" + OString::number(nIndex), aFormula);
        if (aName.isEmpty())
            RollBackTo(nWritten);
        maWritten.emplace(nIndex, aName);
        return aName;
    }

public:
    EquationGuides(const cpo::uno::Sequence<OUString>& rEquations, std::vector<Guide>& rGuideList)
        : mrEquations(rEquations)
        , mrGuideList(rGuideList)
    {
        for (const Guide& rGuide : rGuideList)
            maNames.insert(OUString::fromUtf8(rGuide.sName));
    }

    OString Convert(const OUString& rEquation)
    {
        const size_t nWritten = mrGuideList.size();
        OString aFormula = lclConvertEquation(
            rEquation, [this](sal_Int32 nIndex) { return Name(nIndex); },
            [this](const OString& rFormula) { return WriteHelper(rFormula); }, 0);
        if (!IsValidOOXMLFormula(OUString::fromUtf8(aFormula), maNames))
            aFormula.clear();
        if (aFormula.isEmpty())
            RollBackTo(nWritten);
        return aFormula;
    }
};

void prepareGluePoints(std::vector<Guide>& rGuideList,
                       const cpo::uno::Sequence<OUString>& aEquations,
                       const cpo::uno::Sequence<drawing::EnhancedCustomShapeParameterPair>& rGluePoints,
                       const bool /*bIsOOXML*/, const sal_Int32 nWidth, const sal_Int32 nHeight)
{
    if (rGluePoints.hasElements())
    {
        EquationGuides aGuides(aEquations, rGuideList);
        sal_Int32 nIndex = 0;
        for (auto const& rGluePoint : rGluePoints)
        {
            ++nIndex;
            sal_Int32 nIdx1 = -1;
            sal_Int32 nIdx2 = -1;
            bool bValidIdx1 = false;
            bool bValidIdx2 = false;
            if (rGluePoint.First.Value >>= nIdx1)
            {
                bValidIdx1 = rGluePoint.First.Type == EnhancedCustomShapeParameterType::EQUATION;
                assert(!bValidIdx1 || nIdx1 >= 0); // It is always an index at least
                // tdf#166335
                // Sadly, these equation indexes  point to a (changed/enlarged) parsed collection,
                // but aEquations is the un-parsed collection.
                // For larger values, there is a good chance that the wrong equation is used.
                // However, this is so complicated that we ignore that,
                // and simply make sure we don't export corruption. Inaccuracy is fine...
                bValidIdx1 = bValidIdx1 && nIdx1 < aEquations.getLength();
            }
            else
                continue;

            if (rGluePoint.Second.Value >>= nIdx2)
            {
                bValidIdx2 = rGluePoint.Second.Type == EnhancedCustomShapeParameterType::EQUATION;
                assert(!bValidIdx2 || nIdx2 >= 0);
                bValidIdx2 = bValidIdx2 && nIdx2 < aEquations.getLength();
            }
            else
                continue;

            Guide aGuideX;
            Guide aGuideY;
            if (bValidIdx1)
            {
                aGuideX.sFormula = aGuides.Convert(aEquations[nIdx1]);
                if (aGuideX.sFormula.isEmpty())
                    continue;
            }
            else
                aGuideX.sFormula = "*/ " + OString::number(nIdx1) + " w " + OString::number(nWidth);
            if (bValidIdx2)
            {
                aGuideY.sFormula = aGuides.Convert(aEquations[nIdx2]);
                if (aGuideY.sFormula.isEmpty())
                    continue;
            }
            else
                aGuideY.sFormula
                    = "*/ " + OString::number(nIdx2) + " h " + OString::number(nHeight);

            aGuideX.sName = "GluePoint"_ostr + OString::number(nIndex) + "X";
            rGuideList.push_back(aGuideX);

            aGuideY.sName = "GluePoint"_ostr + OString::number(nIndex) + "Y";
            rGuideList.push_back(aGuideY);
        }
    }
}

// Writes <a:avLst>, <a:gdLst>, <a:ahLst>, <a:cxnLst> and <a:rect> of a <a:custGeom>.
void lcl_WriteCustomGeometryLists(const FSHelperPtr& rFS, const CustomGeometryPlan& rPlan)
{
    if (rPlan.aAdjustments.empty())
    {
        rFS->singleElementNS(XML_a, XML_avLst);
    }
    else
    {
        rFS->startElementNS(XML_a, XML_avLst);
        for (const Guide& rGuide : rPlan.aAdjustments)
            rFS->singleElementNS(XML_a, XML_gd, XML_name, rGuide.sName, XML_fmla, rGuide.sFormula);
        rFS->endElementNS(XML_a, XML_avLst);
    }
    if (rPlan.aGuides.empty())
    {
        rFS->singleElementNS(XML_a, XML_gdLst);
    }
    else
    {
        rFS->startElementNS(XML_a, XML_gdLst);
        std::set<OUString> aGuideNames;
        std::set<OUString> aAdjustmentNames;
        for (const Guide& rGuide : rPlan.aAdjustments)
            aAdjustmentNames.insert(OUString::fromUtf8(rGuide.sName));
        for (const Guide& rGuide : rPlan.aGuides)
        {
            assert(IsValidOOXMLFormula(OUString::fromUtf8(rGuide.sFormula), aGuideNames,
                                       aAdjustmentNames));
            aGuideNames.insert(OUString::fromUtf8(rGuide.sName));
            rFS->singleElementNS(XML_a, XML_gd, XML_name, rGuide.sName, XML_fmla, rGuide.sFormula);
        }
        rFS->endElementNS(XML_a, XML_gdLst);
    }
    if (rPlan.aXYHandles.empty() && rPlan.aPolarHandles.empty())
    {
        rFS->singleElementNS(XML_a, XML_ahLst);
    }
    else
    {
        rFS->startElementNS(XML_a, XML_ahLst);
        for (const XYHandleOut& rHandle : rPlan.aXYHandles)
        {
            rtl::Reference<sax_fastparser::FastAttributeList> xAttrs
                = sax_fastparser::FastSerializerHelper::createAttrList();
            if (!rHandle.aGdRefX.isEmpty())
            {
                xAttrs->add(XML_gdRefX, rHandle.aGdRefX);
                if (!rHandle.aMinX.isEmpty())
                    xAttrs->add(XML_minX, rHandle.aMinX);
                if (!rHandle.aMaxX.isEmpty())
                    xAttrs->add(XML_maxX, rHandle.aMaxX);
            }
            if (!rHandle.aGdRefY.isEmpty())
            {
                xAttrs->add(XML_gdRefY, rHandle.aGdRefY);
                if (!rHandle.aMinY.isEmpty())
                    xAttrs->add(XML_minY, rHandle.aMinY);
                if (!rHandle.aMaxY.isEmpty())
                    xAttrs->add(XML_maxY, rHandle.aMaxY);
            }
            rFS->startElementNS(XML_a, XML_ahXY, xAttrs);
            rFS->singleElementNS(XML_a, XML_pos, XML_x, rHandle.aPosX, XML_y, rHandle.aPosY);
            rFS->endElementNS(XML_a, XML_ahXY);
        }
        for (const PolarHandleOut& rHandle : rPlan.aPolarHandles)
        {
            rtl::Reference<sax_fastparser::FastAttributeList> xAttrs
                = sax_fastparser::FastSerializerHelper::createAttrList();
            if (!rHandle.aGdRefR.isEmpty())
            {
                xAttrs->add(XML_gdRefR, rHandle.aGdRefR);
                if (!rHandle.aMinR.isEmpty())
                    xAttrs->add(XML_minR, rHandle.aMinR);
                if (!rHandle.aMaxR.isEmpty())
                    xAttrs->add(XML_maxR, rHandle.aMaxR);
            }
            xAttrs->add(XML_gdRefAng, rHandle.aGdRefAng);
            xAttrs->add(XML_minAng, rHandle.aMinAng);
            xAttrs->add(XML_maxAng, rHandle.aMaxAng);
            rFS->startElementNS(XML_a, XML_ahPolar, xAttrs);
            rFS->singleElementNS(XML_a, XML_pos, XML_x, rHandle.aPosX, XML_y, rHandle.aPosY);
            rFS->endElementNS(XML_a, XML_ahPolar);
        }
        rFS->endElementNS(XML_a, XML_ahLst);
    }

    if (!rPlan.aGuides.empty())
    {
        rFS->startElementNS(XML_a, XML_cxnLst);
        for (std::vector<Guide>::const_iterator it = rPlan.aGuides.begin();
             it != rPlan.aGuides.end(); ++it)
        {
            std::vector<Guide>::const_iterator aNextIt = std::next(it);
            if (aNextIt != rPlan.aGuides.end() && it->sName.startsWith("GluePoint")
                && aNextIt->sName.startsWith("GluePoint"))
            {
                rFS->startElementNS(XML_a, XML_cxn, XML_ang, "0");
                rFS->singleElementNS(XML_a, XML_pos, XML_x, it->sName, XML_y, aNextIt->sName);
                rFS->endElementNS(XML_a, XML_cxn);

                ++it;
            }
        }
        rFS->endElementNS(XML_a, XML_cxnLst);
    }

    rFS->singleElementNS(XML_a, XML_rect, XML_l, rPlan.aTextAreaRect.left, XML_t,
                         rPlan.aTextAreaRect.top, XML_r, rPlan.aTextAreaRect.right, XML_b,
                         rPlan.aTextAreaRect.bottom);
}
}

bool DrawingML::WriteCustomGeometry(
    const Reference< XShape >& rXShape,
    const SdrObjCustomShape& rSdrObjCustomShape)
{
    if ( !rXShape )
        return false;

    cpo::uno::Any aAny;
    try
    {
        aAny = rXShape->getPropertyValue( u"CustomShapeGeometry"_ustr );
        if ( !aAny.hasValue() )
            return false;
    }
    catch( const cpo::uno::Exception& )
    {
        return false;
    }

    auto pGeometrySeq = o3tl::tryAccess<cpo::uno::Sequence<beans::PropertyValue>>(aAny);
    if (!pGeometrySeq)
        return false;

    auto pPathProp = std::find_if(std::cbegin(*pGeometrySeq), std::cend(*pGeometrySeq),
                                  [](const PropertyValue& rProp) { return rProp.Name == "Path"; });
    if (pPathProp == std::cend(*pGeometrySeq))
        return false;

    cpo::uno::Sequence<beans::PropertyValue> aPathProp;
    pPathProp->Value >>= aPathProp;

    auto pShapeType = std::find_if(std::cbegin(*pGeometrySeq), std::cend(*pGeometrySeq),
                                   [](const PropertyValue& rProp) { return rProp.Name == "Type"; });
    bool bOOXML = false;
    if (pShapeType != std::cend(*pGeometrySeq))
    {
        OUString sShapeType;
        pShapeType->Value >>= sShapeType;
        if (sShapeType.startsWith("ooxml"))
            bOOXML = true;
    }

    auto pEquationsProp
        = std::find_if(std::cbegin(*pGeometrySeq), std::cend(*pGeometrySeq),
                       [](const PropertyValue& rProp) { return rProp.Name == "Equations"; });

    cpo::uno::Sequence<OUString> aEquationSeq;
    if (pEquationsProp != std::cend(*pGeometrySeq))
    {
        pEquationsProp->Value >>= aEquationSeq;
    }

    cpo::uno::Sequence<drawing::EnhancedCustomShapeParameterPair> aGluePoints;
    cpo::uno::Sequence<drawing::EnhancedCustomShapeParameterPair> aPairs;
    cpo::uno::Sequence<drawing::EnhancedCustomShapeSegment> aSegments;
    cpo::uno::Sequence<awt::Size> aPathSize;
    bool bReplaceGeoWidth = false;
    bool bReplaceGeoHeight = false;
    for (const beans::PropertyValue& rPathProp : aPathProp)
    {
        if (rPathProp.Name == "Coordinates")
            rPathProp.Value >>= aPairs;
        else if (rPathProp.Name == "Segments")
            rPathProp.Value >>= aSegments;
        else if (rPathProp.Name == "GluePoints")
            rPathProp.Value >>= aGluePoints;
        else if (rPathProp.Name == "SubViewSize")
            rPathProp.Value >>= aPathSize;
        else if (rPathProp.Name == "StretchX")
            bReplaceGeoWidth = true;
        else if (rPathProp.Name == "StretchY")
            bReplaceGeoHeight = true;
    }

    if ( !aPairs.hasElements() )
        return false;

    if ( !aSegments.hasElements() )
    {
        aSegments = cpo::uno::Sequence<drawing::EnhancedCustomShapeSegment>
            {
                { MOVETO, 1 },
                { LINETO,
                  static_cast<sal_Int16>(std::min( aPairs.getLength() - 1, sal_Int32(32767) )) },
                { CLOSESUBPATH, 0 },
                { ENDSUBPATH, 0 }
            };
    };

    int nExpectedPairCount = std::accumulate(std::cbegin(aSegments), std::cend(aSegments), 0,
        [](const int nSum, const drawing::EnhancedCustomShapeSegment& rSegment) { return nSum + rSegment.Count; });

    if ( nExpectedPairCount > aPairs.getLength() )
    {
        SAL_WARN("oox.shape", "Segments need " << nExpectedPairCount << " coordinates, but Coordinates have only " << aPairs.getLength() << " pairs.");
        return false;
    }

    // A EnhancedCustomShape2d caches the equation results. Therefore we use only one of it for the
    // entire method.
    const EnhancedCustomShape2d aCustomShape2d(const_cast<SdrObjCustomShape&>(rSdrObjCustomShape));

    // Prepare width and height for <a:path>
    bool bUseGlobalViewBox(false);

    // nViewBoxWidth must be integer otherwise ReplaceGeoWidth in aCustomShape2d.GetParameter() is not
    // triggered; same for height.
    sal_Int32 nViewBoxWidth(0);
    sal_Int32 nViewBoxHeight(0);
    // The nominal viewBox starts at 0,0 and has a size, as the paths of a shape drawn by its
    // equations expect; a substitute or a stretched one does not qualify.
    bool bNominalViewBox = false;
    bool bViewBoxAtOrigin = false;
    // the size of the view box before the stretch ratio is applied to it
    sal_Int32 nPlainViewBoxWidth(0);
    sal_Int32 nPlainViewBoxHeight(0);
    if (!aPathSize.hasElements())
    {
        bUseGlobalViewBox = true;
        // A shape without svg:viewBox in its draw:enhanced-geometry has no ViewBox property; the
        // shape is rendered in 0 0 21600 21600 then, and is exported the same way.
        auto pProp = std::find_if(
            std::cbegin(*pGeometrySeq), std::cend(*pGeometrySeq),
            [](const beans::PropertyValue& rGeomProp) { return rGeomProp.Name == "ViewBox"; });
        css::awt::Rectangle aViewBox(0, 0, 21600, 21600);
        if (pProp == std::cend(*pGeometrySeq) || (pProp->Value >>= aViewBox))
        {
            nViewBoxWidth = aViewBox.Width;
            nViewBoxHeight = aViewBox.Height;
            nPlainViewBoxWidth = aViewBox.Width;
            nPlainViewBoxHeight = aViewBox.Height;
            bViewBoxAtOrigin = aViewBox.X == 0 && aViewBox.Y == 0;
            bNominalViewBox = bViewBoxAtOrigin && aViewBox.Width > 0 && aViewBox.Height > 0
                              && !bReplaceGeoWidth && !bReplaceGeoHeight;
            css::drawing::EnhancedCustomShapeParameter aECSP;
            aECSP.Type = css::drawing::EnhancedCustomShapeParameterType::NORMAL;
            aECSP.Value <<= nViewBoxWidth;
            double fRetValue;
            aCustomShape2d.GetParameter(fRetValue, aECSP, true, false);
            nViewBoxWidth = basegfx::fround(fRetValue);
            aECSP.Value <<= nViewBoxHeight;
            aCustomShape2d.GetParameter(fRetValue, aECSP, false, true);
            nViewBoxHeight = basegfx::fround(fRetValue);
        }
        // Import from oox or documents, which are imported from oox and saved to strict ODF, might
        // have no subViewSize but viewBox="0 0 0 0". We need to generate width and height in those
        // cases. Even if that is fixed, we need the substitute for old documents.
        if (nViewBoxWidth == 0 && nViewBoxHeight == 0)
        {
            // Generate a substitute based on point coordinates
            sal_Int32 nXMin(0);
            aPairs[0].First.Value >>= nXMin;
            sal_Int32 nXMax = nXMin;
            sal_Int32 nYMin(0);
            aPairs[0].Second.Value >>= nYMin;
            sal_Int32 nYMax = nYMin;

            for (const auto& rPair : aPairs)
            {
                sal_Int32 nX = GetCustomGeometryPointValue(rPair.First, aCustomShape2d,
                                                           bReplaceGeoWidth, false);
                sal_Int32 nY = GetCustomGeometryPointValue(rPair.Second, aCustomShape2d, false,
                                                           bReplaceGeoHeight);
                if (nX < nXMin)
                    nXMin = nX;
                if (nY < nYMin)
                    nYMin = nY;
                if (nX > nXMax)
                    nXMax = nX;
                if (nY > nYMax)
                    nYMax = nY;
            }
            nViewBoxWidth = std::max(nXMax, nXMax - nXMin);
            nViewBoxHeight = std::max(nYMax, nYMax - nYMin);
        }
        // ToDo: Other values of left,top than 0,0 are not considered yet. Such would require a
        // shift of the resulting path coordinates.
    }

    CustomGeometryPlan aPlan;
    prepareTextArea(aCustomShape2d, aPlan.aGuides, aPlan.aTextAreaRect);
    bool bParametric = false;
    SAL_INFO("oox.shape.custgeom", "custom shape '" << rSdrObjCustomShape.GetName() << "'");
    // A shape that came from OOXML carries the size of its path and its guides are in that
    // space; one without that size, or a stretched one, keeps resolved coordinates.
    const bool bFromOOXML = bOOXML && !bUseGlobalViewBox && aPathSize.hasElements()
                            && aPathSize[0].Width > 0 && aPathSize[0].Height > 0
                            && !bReplaceGeoWidth && !bReplaceGeoHeight;
    // A shape with stretch points is scaled by its shorter side on the stretched axes; it is
    // written in its extent, with the built-in ss.
    const bool bStretchedBox = !bOOXML && bUseGlobalViewBox && !bNominalViewBox
                               && nPlainViewBoxWidth > 0 && nPlainViewBoxHeight > 0
                               && bViewBoxAtOrigin && (bReplaceGeoWidth || bReplaceGeoHeight);
    if ((bNominalViewBox && !bOOXML) || bFromOOXML || bStretchedBox)
    {
        cpo::uno::Sequence<beans::PropertyValues> aHandles;
        cpo::uno::Sequence<drawing::EnhancedCustomShapeAdjustmentValue> aAdjustmentValues;
        for (const beans::PropertyValue& rProp : *pGeometrySeq)
        {
            if (rProp.Name == "Handles")
                rProp.Value >>= aHandles;
            else if (rProp.Name == "AdjustmentValues")
                rProp.Value >>= aAdjustmentValues;
        }
        bParametric = lcl_BuildParametricPlan(
            aCustomShape2d, aEquationSeq, aSegments, aPairs, aHandles,
            aAdjustmentValues.getLength(), aGluePoints,
            bFromOOXML ? aPathSize[0].Width : (bStretchedBox ? nPlainViewBoxWidth : nViewBoxWidth),
            bFromOOXML ? aPathSize[0].Height
                       : (bStretchedBox ? nPlainViewBoxHeight : nViewBoxHeight),
            bFromOOXML, bStretchedBox && bReplaceGeoWidth, bStretchedBox && bReplaceGeoHeight,
            rSdrObjCustomShape.getSdrModelFromSdrObject().GetScaleUnit() == MapUnit::MapTwip ? 635
                                                                                             : 360,
            aPlan);
    }
    if (!bParametric)
    {
        SAL_INFO("oox.shape.custgeom",
                 "resolved coordinates"
                     << (bOOXML && !bFromOOXML ? ": shape from OOXML without a path size" : "")
                     << (!bOOXML && !bNominalViewBox ? ": no nominal view box" : "")
                     << (bReplaceGeoWidth || bReplaceGeoHeight ? ": stretched" : "")
                     << (!bUseGlobalViewBox && !bFromOOXML ? ": subpaths have their own size"
                                                             : ""));
        prepareGluePoints(aPlan.aGuides, aEquationSeq, aGluePoints, bOOXML,
                          bUseGlobalViewBox ? nViewBoxWidth : aPathSize[0].Width,
                          bUseGlobalViewBox ? nViewBoxHeight : aPathSize[0].Height);
    }
    const std::vector<OString>* pCoordTokens
        = aPlan.aCoordTokens.empty() ? nullptr : &aPlan.aCoordTokens;
    mpFS->startElementNS(XML_a, XML_custGeom);
    lcl_WriteCustomGeometryLists(mpFS, aPlan);
    mpFS->startElementNS(XML_a, XML_pathLst);

    // Iterate over subpaths
    sal_Int32 nPairIndex = 0; // index over "Coordinates"
    sal_Int32 nPathSizeIndex = 0; // index over "SubViewSize"
    sal_Int32 nSubpathStartIndex(0); // index over "Segments"
    sal_Int32 nSubPathIndex(0); // serial number of current subpath
    do
    {
        bool bOK(true); // catch faulty paths were commands do not correspond to points
        // get index of next command ENDSUBPATH; if such doesn't exist use index behind last segment
        sal_Int32 nNextNcommandIndex = FindNextCommandEndSubpath(nSubpathStartIndex, aSegments);

        // Prepare attributes for a:path start element
        // NOFILL or one of the LIGHTEN commands
        std::optional<OString> sFill;
        if (HasCommandInSubPath(NOFILL, nSubpathStartIndex, nNextNcommandIndex - 1, aSegments))
            sFill = "none"_ostr;
        else if (HasCommandInSubPath(DARKEN, nSubpathStartIndex, nNextNcommandIndex - 1, aSegments))
            sFill = "darken"_ostr;
        else if (HasCommandInSubPath(DARKENLESS, nSubpathStartIndex, nNextNcommandIndex - 1,
                                     aSegments))
            sFill = "darkenLess"_ostr;
        else if (HasCommandInSubPath(LIGHTEN, nSubpathStartIndex, nNextNcommandIndex - 1,
                                     aSegments))
            sFill = "lighten"_ostr;
        else if (HasCommandInSubPath(LIGHTENLESS, nSubpathStartIndex, nNextNcommandIndex - 1,
                                     aSegments))
            sFill = "lightenLess"_ostr;
        else
        {
            // shading info might be in object type, e.g. "Octagon Bevel".
            sal_Int32 nLuminanceChange(aCustomShape2d.GetLuminanceChange(nSubPathIndex));
            if (nLuminanceChange <= -40)
                sFill = "darken"_ostr;
            else if (nLuminanceChange <= -10)
                sFill = "darkenLess"_ostr;
            else if (nLuminanceChange >= 40)
                sFill = "lighten"_ostr;
            else if (nLuminanceChange >= 10)
                sFill = "lightenLess"_ostr;
        }
        // NOSTROKE
        std::optional<OString> sStroke;
        if (HasCommandInSubPath(NOSTROKE, nSubpathStartIndex, nNextNcommandIndex - 1, aSegments))
            sStroke = "0"_ostr;

        // Write a:path start element
        if (aPlan.bPathInExtent)
            mpFS->startElementNS(XML_a, XML_path, XML_fill, sFill, XML_stroke, sStroke);
        else
        {
            const awt::Size aSubpathSize
                = bUseGlobalViewBox
                      ? awt::Size(nViewBoxWidth, nViewBoxHeight)
                      : aPathSize[std::min(nPathSizeIndex, aPathSize.getLength() - 1)];
            mpFS->startElementNS(XML_a, XML_path, XML_fill, sFill, XML_stroke, sStroke, XML_w,
                                 OString::number(aSubpathSize.Width), XML_h,
                                 OString::number(aSubpathSize.Height));
        }

        // Arcs drawn by commands ELLIPTICALQUADRANTX and ELLIPTICALQUADRANTY depend on the position
        // of the target point in regard to the current point. Therefore we need to track the
        // current point. A current point is not defined in the beginning.
        double fCurrentX(0.0);
        double fCurrentY(0.0);
        bool bCurrentValid(false);
        // Actually write the subpath
        for (sal_Int32 nSegmentIndex = nSubpathStartIndex; nSegmentIndex < nNextNcommandIndex;
             ++nSegmentIndex)
        {
            const auto& rSegment(aSegments[nSegmentIndex]);
            if (rSegment.Command == CLOSESUBPATH)
            {
                mpFS->singleElementNS(XML_a, XML_close); // command Z has no parameter
                // ODF 1.4 specifies, that the start of the subpath becomes the current point.
                // But that is not implemented yet. Currently LO keeps the last current point.
            }
            for (sal_Int32 k = 0; k < rSegment.Count && bOK; ++k)
            {
                bOK = WriteCustomGeometrySegment(
                    rSegment.Command, k, aPairs, nPairIndex, fCurrentX, fCurrentY, bCurrentValid,
                    aCustomShape2d, bReplaceGeoWidth, bReplaceGeoHeight, pCoordTokens,
                    aPlan.aQuadrantArcs.empty() ? nullptr : &aPlan.aQuadrantArcs);
            }
        } // end loop over all commands of subpath
        // finish this subpath in any case
        mpFS->endElementNS(XML_a, XML_path);

        if (!bOK)
            break; // exit loop if not enough values in aPairs

        // step forward to next subpath
        nSubpathStartIndex = nNextNcommandIndex + 1;
        nPathSizeIndex++;
        nSubPathIndex++;
    } while (nSubpathStartIndex < aSegments.getLength());

    mpFS->endElementNS(XML_a, XML_pathLst);
    mpFS->endElementNS(XML_a, XML_custGeom);
    return true; // We have written custGeom even if path is poorly structured.
}

bool DrawingML::WriteCustomGeometrySegment(
    const sal_Int16 eCommand, const sal_Int32 nCount,
    const cpo::uno::Sequence<css::drawing::EnhancedCustomShapeParameterPair>& rPairs,
    sal_Int32& rnPairIndex, double& rfCurrentX, double& rfCurrentY, bool& rbCurrentValid,
    const EnhancedCustomShape2d& rCustomShape2d, const bool bReplaceGeoWidth,
    const bool bReplaceGeoHeight, const std::vector<OString>* pCoordTokens,
    const std::map<sal_Int32, std::array<OString, 4>>* pQuadrantArcs)
{
    switch (eCommand)
    {
        case MOVETO:
        {
            if (rnPairIndex >= rPairs.getLength())
                return false;

            mpFS->startElementNS(XML_a, XML_moveTo);
            WriteCustomGeometryPoint(rPairs[rnPairIndex], rCustomShape2d, bReplaceGeoWidth,
                                     bReplaceGeoHeight,
                                     lcl_CoordToken(pCoordTokens, rnPairIndex, true),
                                     lcl_CoordToken(pCoordTokens, rnPairIndex, false));
            mpFS->endElementNS(XML_a, XML_moveTo);
            rCustomShape2d.GetParameter(rfCurrentX, rPairs[rnPairIndex].First, bReplaceGeoWidth,
                                        false);
            rCustomShape2d.GetParameter(rfCurrentY, rPairs[rnPairIndex].Second, false,
                                        bReplaceGeoHeight);
            rbCurrentValid = true;
            rnPairIndex++;
            break;
        }
        case LINETO:
        {
            if (rnPairIndex >= rPairs.getLength())
                return false;
            // LINETO without valid current point is a faulty path. LO is tolerant and makes a
            // moveTo instead. Do the same on export. MS OFFICE requires a current point for lnTo,
            // otherwise it shows nothing of the shape.
            if (rbCurrentValid)
            {
                mpFS->startElementNS(XML_a, XML_lnTo);
                WriteCustomGeometryPoint(rPairs[rnPairIndex], rCustomShape2d, bReplaceGeoWidth,
                                         bReplaceGeoHeight,
                                         lcl_CoordToken(pCoordTokens, rnPairIndex, true),
                                         lcl_CoordToken(pCoordTokens, rnPairIndex, false));
                mpFS->endElementNS(XML_a, XML_lnTo);
            }
            else
            {
                mpFS->startElementNS(XML_a, XML_moveTo);
                WriteCustomGeometryPoint(rPairs[rnPairIndex], rCustomShape2d, bReplaceGeoWidth,
                                         bReplaceGeoHeight,
                                         lcl_CoordToken(pCoordTokens, rnPairIndex, true),
                                         lcl_CoordToken(pCoordTokens, rnPairIndex, false));
                mpFS->endElementNS(XML_a, XML_moveTo);
            }
            rCustomShape2d.GetParameter(rfCurrentX, rPairs[rnPairIndex].First, bReplaceGeoWidth,
                                        false);
            rCustomShape2d.GetParameter(rfCurrentY, rPairs[rnPairIndex].Second, false,
                                        bReplaceGeoHeight);
            rbCurrentValid = true;
            rnPairIndex++;
            break;
        }
        case CURVETO:
        {
            if (rnPairIndex + 2 >= rPairs.getLength())
                return false;

            mpFS->startElementNS(XML_a, XML_cubicBezTo);
            for (sal_uInt8 i = 0; i <= 2; ++i)
            {
                WriteCustomGeometryPoint(rPairs[rnPairIndex + i], rCustomShape2d, bReplaceGeoWidth,
                                         bReplaceGeoHeight,
                                         lcl_CoordToken(pCoordTokens, rnPairIndex + i, true),
                                         lcl_CoordToken(pCoordTokens, rnPairIndex + i, false));
            }
            mpFS->endElementNS(XML_a, XML_cubicBezTo);
            rCustomShape2d.GetParameter(rfCurrentX, rPairs[rnPairIndex + 2].First, bReplaceGeoWidth,
                                        false);
            rCustomShape2d.GetParameter(rfCurrentY, rPairs[rnPairIndex + 2].Second, false,
                                        bReplaceGeoHeight);
            rbCurrentValid = true;
            rnPairIndex += 3;
            break;
        }
        case ANGLEELLIPSETO:
        case ANGLEELLIPSE:
        {
            if (rnPairIndex + 2 >= rPairs.getLength())
                return false;

            // Read parameters
            double fCx = 0.0;
            rCustomShape2d.GetParameter(fCx, rPairs[rnPairIndex].First, bReplaceGeoWidth, false);
            double fCy = 0.0;
            rCustomShape2d.GetParameter(fCy, rPairs[rnPairIndex].Second, false, bReplaceGeoHeight);
            double fWR = 0.0;
            rCustomShape2d.GetParameter(fWR, rPairs[rnPairIndex + 1].First, false, false);
            double fHR = 0.0;
            rCustomShape2d.GetParameter(fHR, rPairs[rnPairIndex + 1].Second, false, false);
            double fStartAngle = 0.0;
            rCustomShape2d.GetParameter(fStartAngle, rPairs[rnPairIndex + 2].First, false, false);
            double fEndAngle = 0.0;
            rCustomShape2d.GetParameter(fEndAngle, rPairs[rnPairIndex + 2].Second, false, false);

            // Prepare start and swing angle
            sal_Int32 nStartAng(std::lround(fStartAngle * 60000));
            sal_Int32 nSwingAng = 0;
            if (basegfx::fTools::equalZero(fStartAngle)
                && basegfx::fTools::equalZero(fEndAngle - 360.0))
                nSwingAng = 360 * 60000; // special case full circle
            else
            {
                nSwingAng = std::lround((fEndAngle - fStartAngle) * 60000);
                if (nSwingAng < 0)
                    nSwingAng += 360 * 60000;
            }

            // calculate start point on ellipse
            double fSx = 0.0;
            double fSy = 0.0;
            getEllipsePointFromViewAngle(fSx, fSy, fWR, fHR, fCx, fCy, fStartAngle);

            // the tokens of the start point, the radii and the angles when the arc is symbolic
            const OString* pSx = lcl_CoordToken(pCoordTokens, rnPairIndex, true);
            const OString* pSy = lcl_CoordToken(pCoordTokens, rnPairIndex, false);
            const OString* pWR = lcl_CoordToken(pCoordTokens, rnPairIndex + 1, true);
            const OString* pHR = lcl_CoordToken(pCoordTokens, rnPairIndex + 1, false);
            const OString* pStart = lcl_CoordToken(pCoordTokens, rnPairIndex + 2, true);
            const OString* pSwing = lcl_CoordToken(pCoordTokens, rnPairIndex + 2, false);
            const bool bSymbolic = pSx && pSy && pWR && pHR && pStart && pSwing;
            const OString sSx = bSymbolic ? *pSx : OString::number(std::lround(fSx));
            const OString sSy = bSymbolic ? *pSy : OString::number(std::lround(fSy));

            // write markup for going to start point
            // lnTo requires a valid current point
            if (eCommand == ANGLEELLIPSETO && rbCurrentValid)
            {
                mpFS->startElementNS(XML_a, XML_lnTo);
                mpFS->singleElementNS(XML_a, XML_pt, XML_x, sSx, XML_y, sSy);
                mpFS->endElementNS(XML_a, XML_lnTo);
            }
            else
            {
                mpFS->startElementNS(XML_a, XML_moveTo);
                mpFS->singleElementNS(XML_a, XML_pt, XML_x, sSx, XML_y, sSy);
                mpFS->endElementNS(XML_a, XML_moveTo);
            }
            // write markup for arcTo
            if (bSymbolic)
                mpFS->singleElement(FSNS(XML_a, XML_arcTo), XML_wR, *pWR, XML_hR, *pHR, XML_stAng,
                                    *pStart, XML_swAng, *pSwing);
            else if (!basegfx::fTools::equalZero(fWR) && !basegfx::fTools::equalZero(fHR))
                mpFS->singleElement(
                    FSNS(XML_a, XML_arcTo), XML_wR, OString::number(std::lround(fWR)), XML_hR,
                    OString::number(std::lround(fHR)), XML_stAng, OString::number(nStartAng),
                    XML_swAng, OString::number(nSwingAng));

            getEllipsePointFromViewAngle(rfCurrentX, rfCurrentY, fWR, fHR, fCx, fCy, fEndAngle);
            rbCurrentValid = true;
            rnPairIndex += 3;
            break;
        }
        case ARCTO:
        case ARC:
        case CLOCKWISEARCTO:
        case CLOCKWISEARC:
        {
            if (rnPairIndex + 3 >= rPairs.getLength())
                return false;

            // read parameters
            double fX1 = 0.0;
            rCustomShape2d.GetParameter(fX1, rPairs[rnPairIndex].First, bReplaceGeoWidth, false);
            double fY1 = 0.0;
            rCustomShape2d.GetParameter(fY1, rPairs[rnPairIndex].Second, false, bReplaceGeoHeight);
            double fX2 = 0.0;
            rCustomShape2d.GetParameter(fX2, rPairs[rnPairIndex + 1].First, bReplaceGeoWidth,
                                        false);
            double fY2 = 0.0;
            rCustomShape2d.GetParameter(fY2, rPairs[rnPairIndex + 1].Second, false,
                                        bReplaceGeoHeight);
            double fX3 = 0.0;
            rCustomShape2d.GetParameter(fX3, rPairs[rnPairIndex + 2].First, bReplaceGeoWidth,
                                        false);
            double fY3 = 0.0;
            rCustomShape2d.GetParameter(fY3, rPairs[rnPairIndex + 2].Second, false,
                                        bReplaceGeoHeight);
            double fX4 = 0.0;
            rCustomShape2d.GetParameter(fX4, rPairs[rnPairIndex + 3].First, bReplaceGeoWidth,
                                        false);
            double fY4 = 0.0;
            rCustomShape2d.GetParameter(fY4, rPairs[rnPairIndex + 3].Second, false,
                                        bReplaceGeoHeight);
            // calculate ellipse parameter
            const double fWR = (std::max(fX1, fX2) - std::min(fX1, fX2)) / 2.0;
            const double fHR = (std::max(fY1, fY2) - std::min(fY1, fY2)) / 2.0;
            const double fCx = (fX1 + fX2) / 2.0;
            const double fCy = (fY1 + fY2) / 2.0;
            // calculate start angle
            double fStartAngle = 0.0;
            double fPx = 0.0;
            double fPy = 0.0;
            getEllipsePointAndAngleFromRayPoint(fStartAngle, fPx, fPy, fWR, fHR, fCx, fCy, fX3,
                                                fY3);
            // the tokens of the start point, the radii and the angles when the arc is symbolic
            const OString* pSx = lcl_CoordToken(pCoordTokens, rnPairIndex, true);
            const OString* pSy = lcl_CoordToken(pCoordTokens, rnPairIndex, false);
            const OString* pWR = lcl_CoordToken(pCoordTokens, rnPairIndex + 1, true);
            const OString* pHR = lcl_CoordToken(pCoordTokens, rnPairIndex + 1, false);
            const OString* pStart = lcl_CoordToken(pCoordTokens, rnPairIndex + 2, true);
            const OString* pSwing = lcl_CoordToken(pCoordTokens, rnPairIndex + 2, false);
            const bool bSymbolic = pSx && pSy && pWR && pHR && pStart && pSwing;
            const OString sPx = bSymbolic ? *pSx : OString::number(std::lround(fPx));
            const OString sPy = bSymbolic ? *pSy : OString::number(std::lround(fPy));
            // markup for going to start point
            // lnTo requires a valid current point.
            if ((eCommand == ARCTO || eCommand == CLOCKWISEARCTO) && rbCurrentValid)
            {
                mpFS->startElementNS(XML_a, XML_lnTo);
                mpFS->singleElementNS(XML_a, XML_pt, XML_x, sPx, XML_y, sPy);
                mpFS->endElementNS(XML_a, XML_lnTo);
            }
            else
            {
                mpFS->startElementNS(XML_a, XML_moveTo);
                mpFS->singleElementNS(XML_a, XML_pt, XML_x, sPx, XML_y, sPy);
                mpFS->endElementNS(XML_a, XML_moveTo);
            }
            // calculate swing angle
            double fEndAngle = 0.0;
            getEllipsePointAndAngleFromRayPoint(fEndAngle, fPx, fPy, fWR, fHR, fCx, fCy, fX4, fY4);
            double fSwingAngle(fEndAngle - fStartAngle);
            const bool bIsClockwise(eCommand == CLOCKWISEARCTO || eCommand == CLOCKWISEARC);
            if (bIsClockwise && fSwingAngle < 0)
                fSwingAngle += 360.0;
            else if (!bIsClockwise && fSwingAngle > 0)
                fSwingAngle -= 360.0;
            // markup for arcTo
            // ToDo: write markup for case zero width or height of ellipse
            const sal_Int32 nStartAng(std::lround(fStartAngle * 60000));
            const sal_Int32 nSwingAng(std::lround(fSwingAngle * 60000));
            if (bSymbolic)
                mpFS->singleElement(FSNS(XML_a, XML_arcTo), XML_wR, *pWR, XML_hR, *pHR, XML_stAng,
                                    *pStart, XML_swAng, *pSwing);
            else
                mpFS->singleElement(
                    FSNS(XML_a, XML_arcTo), XML_wR, OString::number(std::lround(fWR)), XML_hR,
                    OString::number(std::lround(fHR)), XML_stAng, OString::number(nStartAng),
                    XML_swAng, OString::number(nSwingAng));
            rfCurrentX = fPx;
            rfCurrentY = fPy;
            rbCurrentValid = true;
            rnPairIndex += 4;
            break;
        }
        case ELLIPTICALQUADRANTX:
        case ELLIPTICALQUADRANTY:
        {
            if (rnPairIndex >= rPairs.getLength())
                return false;

            // read parameters
            double fX = 0.0;
            rCustomShape2d.GetParameter(fX, rPairs[rnPairIndex].First, bReplaceGeoWidth, false);
            double fY = 0.0;
            rCustomShape2d.GetParameter(fY, rPairs[rnPairIndex].Second, false, bReplaceGeoHeight);

            // Prepare parameters for arcTo
            if (rbCurrentValid)
            {
                double fWR = std::abs(rfCurrentX - fX);
                double fHR = std::abs(rfCurrentY - fY);
                double fStartAngle(0.0);
                double fSwingAngle(0.0);
                // The starting direction of the arc toggles between X and Y
                if ((eCommand == ELLIPTICALQUADRANTX && !(nCount % 2))
                    || (eCommand == ELLIPTICALQUADRANTY && (nCount % 2)))
                {
                    // arc starts horizontal
                    fStartAngle = fY < rfCurrentY ? 90.0 : 270.0;
                    const bool bClockwise = (fX < rfCurrentX && fY < rfCurrentY)
                                            || (fX > rfCurrentX && fY > rfCurrentY);
                    fSwingAngle = bClockwise ? 90.0 : -90.0;
                }
                else
                {
                    // arc starts vertical
                    fStartAngle = fX < rfCurrentX ? 0.0 : 180.0;
                    const bool bClockwise = (fX < rfCurrentX && fY > rfCurrentY)
                                            || (fX > rfCurrentX && fY < rfCurrentY);
                    fSwingAngle = bClockwise ? 90.0 : -90.0;
                }
                sal_Int32 nStartAng(std::lround(fStartAngle * 60000));
                sal_Int32 nSwingAng(std::lround(fSwingAngle * 60000));
                const std::array<OString, 4>* pArc = nullptr;
                if (pQuadrantArcs)
                {
                    std::map<sal_Int32, std::array<OString, 4>>::const_iterator aArc
                        = pQuadrantArcs->find(rnPairIndex);
                    if (aArc != pQuadrantArcs->end())
                        pArc = &aArc->second;
                }
                if (pArc)
                    mpFS->singleElement(FSNS(XML_a, XML_arcTo), XML_wR, (*pArc)[0], XML_hR,
                                        (*pArc)[1], XML_stAng, (*pArc)[2], XML_swAng, (*pArc)[3]);
                else
                    mpFS->singleElement(
                        FSNS(XML_a, XML_arcTo), XML_wR, OString::number(std::lround(fWR)), XML_hR,
                        OString::number(std::lround(fHR)), XML_stAng, OString::number(nStartAng),
                        XML_swAng, OString::number(nSwingAng));
            }
            else
            {
                // faulty path, but we continue with the target point
                mpFS->startElementNS(XML_a, XML_moveTo);
                WriteCustomGeometryPoint(rPairs[rnPairIndex], rCustomShape2d, bReplaceGeoWidth,
                                         bReplaceGeoHeight,
                                         lcl_CoordToken(pCoordTokens, rnPairIndex, true),
                                         lcl_CoordToken(pCoordTokens, rnPairIndex, false));
                mpFS->endElementNS(XML_a, XML_moveTo);
            }
            rfCurrentX = fX;
            rfCurrentY = fY;
            rbCurrentValid = true;
            rnPairIndex++;
            break;
        }
        case QUADRATICCURVETO:
        {
            if (rnPairIndex + 1 >= rPairs.getLength())
                return false;

            mpFS->startElementNS(XML_a, XML_quadBezTo);
            for (sal_uInt8 i = 0; i < 2; ++i)
            {
                WriteCustomGeometryPoint(rPairs[rnPairIndex + i], rCustomShape2d, bReplaceGeoWidth,
                                         bReplaceGeoHeight,
                                         lcl_CoordToken(pCoordTokens, rnPairIndex + i, true),
                                         lcl_CoordToken(pCoordTokens, rnPairIndex + i, false));
            }
            mpFS->endElementNS(XML_a, XML_quadBezTo);
            rCustomShape2d.GetParameter(rfCurrentX, rPairs[rnPairIndex + 1].First, bReplaceGeoWidth,
                                        false);
            rCustomShape2d.GetParameter(rfCurrentY, rPairs[rnPairIndex + 1].Second, false,
                                        bReplaceGeoHeight);
            rbCurrentValid = true;
            rnPairIndex += 2;
            break;
        }
        case ARCANGLETO:
        {
            if (rnPairIndex + 1 >= rPairs.getLength())
                return false;

            double fWR = 0.0;
            rCustomShape2d.GetParameter(fWR, rPairs[rnPairIndex].First, false, false);
            double fHR = 0.0;
            rCustomShape2d.GetParameter(fHR, rPairs[rnPairIndex].Second, false, false);
            double fStartAngle = 0.0;
            rCustomShape2d.GetParameter(fStartAngle, rPairs[rnPairIndex + 1].First, false, false);
            sal_Int32 nStartAng(std::lround(fStartAngle * 60000));
            double fSwingAng = 0.0;
            rCustomShape2d.GetParameter(fSwingAng, rPairs[rnPairIndex + 1].Second, false, false);
            sal_Int32 nSwingAng(std::lround(fSwingAng * 60000));
            const OString* pWR = lcl_CoordToken(pCoordTokens, rnPairIndex, true);
            const OString* pHR = lcl_CoordToken(pCoordTokens, rnPairIndex, false);
            const OString* pStart = lcl_CoordToken(pCoordTokens, rnPairIndex + 1, true);
            const OString* pSwing = lcl_CoordToken(pCoordTokens, rnPairIndex + 1, false);
            if (pWR && pHR && pStart && pSwing)
                mpFS->singleElement(FSNS(XML_a, XML_arcTo), XML_wR, *pWR, XML_hR, *pHR, XML_stAng,
                                    *pStart, XML_swAng, *pSwing);
            else
                mpFS->singleElement(
                    FSNS(XML_a, XML_arcTo), XML_wR, OString::number(std::lround(fWR)), XML_hR,
                    OString::number(std::lround(fHR)), XML_stAng, OString::number(nStartAng),
                    XML_swAng, OString::number(nSwingAng));
            double fPx = 0.0;
            double fPy = 0.0;
            getEllipsePointFromViewAngle(fPx, fPy, fWR, fHR, 0.0, 0.0, fStartAngle);
            double fCx = rfCurrentX - fPx;
            double fCy = rfCurrentY - fPy;
            getEllipsePointFromViewAngle(rfCurrentX, rfCurrentY, fWR, fHR, fCx, fCy,
                                         fStartAngle + fSwingAng);
            rbCurrentValid = true;
            rnPairIndex += 2;
            break;
        }
        default:
            // do nothing
            break;
    }
    return true;
}

void DrawingML::WriteCustomGeometryPoint(
    const drawing::EnhancedCustomShapeParameterPair& rParamPair,
    const EnhancedCustomShape2d& rCustomShape2d, const bool bReplaceGeoWidth,
    const bool bReplaceGeoHeight, const OString* pTokenX, const OString* pTokenY)
{
    OString sX = pTokenX ? *pTokenX
                         : OString::number(GetCustomGeometryPointValue(
                               rParamPair.First, rCustomShape2d, bReplaceGeoWidth, false));
    OString sY = pTokenY ? *pTokenY
                         : OString::number(GetCustomGeometryPointValue(
                               rParamPair.Second, rCustomShape2d, false, bReplaceGeoHeight));

    mpFS->singleElementNS(XML_a, XML_pt, XML_x, sX, XML_y, sY);
}

void DrawingML::WriteEmptyCustomGeometry()
{
    // This method is used for export to docx in case WriteCustomGeometry fails.
    mpFS->startElementNS(XML_a, XML_custGeom);
    mpFS->singleElementNS(XML_a, XML_avLst);
    mpFS->singleElementNS(XML_a, XML_gdLst);
    mpFS->singleElementNS(XML_a, XML_ahLst);
    mpFS->singleElementNS(XML_a, XML_rect, XML_l, "0", XML_t, "0", XML_r, "r", XML_b, "b");
    mpFS->singleElementNS(XML_a, XML_pathLst);
    mpFS->endElementNS(XML_a, XML_custGeom);
}

bool DrawingML::WriteGraphicClipCustomGeometry(const Reference<XPropertySet>& rXPropSet,
                                               const awt::Size& rSize)
{
    if (!rXPropSet.is()
        || !rXPropSet->getPropertySetInfo()->hasPropertyByName(
               u"GraphicClipPolyPolygon"_ustr))
        return false;

    drawing::PolyPolygonBezierCoords aClip;
    if (!(rXPropSet->getPropertyValue(u"GraphicClipPolyPolygon"_ustr) >>= aClip)
        || !aClip.Coordinates.hasElements())
        return false;

    mpFS->startElementNS(XML_a, XML_custGeom);
    mpFS->singleElementNS(XML_a, XML_avLst);
    mpFS->singleElementNS(XML_a, XML_gdLst);
    mpFS->singleElementNS(XML_a, XML_ahLst);
    mpFS->singleElementNS(XML_a, XML_rect, XML_l, "0", XML_t, "0", XML_r, "r", XML_b, "b");
    mpFS->startElementNS(XML_a, XML_pathLst);

    // The polygon is in the shape's own coordinates, so the path spans the shape and a point needs
    // no conversion. All the contours share one path, which is what subtracts the areas they
    // overlap - that is how a frame with a hole in it is described.
    mpFS->startElementNS(XML_a, XML_path, XML_w, OString::number(rSize.Width), XML_h,
                         OString::number(rSize.Height));

    auto writePoint = [this](const awt::Point& rPoint) {
        mpFS->singleElementNS(XML_a, XML_pt, XML_x, OString::number(rPoint.X), XML_y,
                              OString::number(rPoint.Y));
    };

    for (sal_Int32 nContour = 0; nContour < aClip.Coordinates.getLength(); ++nContour)
    {
        const Sequence<awt::Point>& rPoints = aClip.Coordinates[nContour];
        // A contour may carry no flags at all; every point is then an ordinary one.
        const Sequence<drawing::PolygonFlags> aNoFlags;
        const Sequence<drawing::PolygonFlags>& rFlags
            = nContour < aClip.Flags.getLength() ? aClip.Flags[nContour] : aNoFlags;
        if (!rPoints.hasElements())
            continue;

        mpFS->startElementNS(XML_a, XML_moveTo);
        writePoint(rPoints[0]);
        mpFS->endElementNS(XML_a, XML_moveTo);

        for (sal_Int32 nPoint = 1; nPoint < rPoints.getLength(); ++nPoint)
        {
            const bool bControl = nPoint < rFlags.getLength()
                                  && rFlags[nPoint] == drawing::PolygonFlags_CONTROL;
            if (!bControl)
            {
                mpFS->startElementNS(XML_a, XML_lnTo);
                writePoint(rPoints[nPoint]);
                mpFS->endElementNS(XML_a, XML_lnTo);
                continue;
            }

            // A curve is two control points and the point they lead to. The one that closes a
            // contour leads back to the point the contour started from and states no end point of
            // its own, so the start point answers for it.
            if (nPoint + 1 >= rPoints.getLength())
                break;
            const bool bClosing = nPoint + 2 >= rPoints.getLength();
            mpFS->startElementNS(XML_a, XML_cubicBezTo);
            writePoint(rPoints[nPoint]);
            writePoint(rPoints[nPoint + 1]);
            writePoint(bClosing ? rPoints[0] : rPoints[nPoint + 2]);
            mpFS->endElementNS(XML_a, XML_cubicBezTo);
            nPoint += 2;
        }

        mpFS->singleElementNS(XML_a, XML_close);
    }

    mpFS->endElementNS(XML_a, XML_path);
    mpFS->endElementNS(XML_a, XML_pathLst);
    mpFS->endElementNS(XML_a, XML_custGeom);
    return true;
}

// version for SdrPathObj
void DrawingML::WritePolyPolygon(const cpo::uno::Reference<css::drawing::XShape>& rXShape,
                                 const bool bClosed)
{
    tools::PolyPolygon aPolyPolygon = EscherPropertyContainer::GetPolyPolygon(rXShape);
    // In case of Writer, the parent element is <wps:spPr>, and there the
    // <a:custGeom> element is not optional.
    if (aPolyPolygon.Count() < 1 && GetDocumentType() != DOCUMENT_DOCX)
        return;

    mpFS->startElementNS(XML_a, XML_custGeom);
    mpFS->singleElementNS(XML_a, XML_avLst);
    mpFS->singleElementNS(XML_a, XML_gdLst);
    mpFS->singleElementNS(XML_a, XML_ahLst);
    mpFS->singleElementNS(XML_a, XML_rect, XML_l, "0", XML_t, "0", XML_r, "r", XML_b, "b");

    mpFS->startElementNS(XML_a, XML_pathLst);

    awt::Size aSize = rXShape->getSize();
    awt::Point aPos = rXShape->getPosition();
    uno::Reference<XPropertySetInfo> xPropertySetInfo = rXShape->getPropertySetInfo();
    if (xPropertySetInfo->hasPropertyByName(u"AnchorPosition"_ustr))
    {
        awt::Point aAnchorPosition;
        rXShape->getPropertyValue(u"AnchorPosition"_ustr) >>= aAnchorPosition;
        aPos.X += aAnchorPosition.X;
        aPos.Y += aAnchorPosition.Y;
    }

    // Only closed SdrPathObj can be filled
    std::optional<OString> sFill;
    if (!bClosed)
        sFill = "none"_ostr; // for possible values see ST_PathFillMode in OOXML standard

    // Put all polygons of rPolyPolygon in the same path element
    // to subtract the overlapped areas.
    mpFS->startElementNS(XML_a, XML_path, XML_fill, sFill, XML_w, OString::number(aSize.Width),
                         XML_h, OString::number(aSize.Height));

    for (sal_uInt16 i = 0; i < aPolyPolygon.Count(); i++)
    {
        const tools::Polygon& aPoly = aPolyPolygon[i];

        if (aPoly.GetSize() > 0)
        {
            mpFS->startElementNS(XML_a, XML_moveTo);

            mpFS->singleElementNS(XML_a, XML_pt, XML_x, OString::number(aPoly[0].X() - aPos.X),
                                  XML_y, OString::number(aPoly[0].Y() - aPos.Y));

            mpFS->endElementNS(XML_a, XML_moveTo);
        }

        for (sal_uInt16 j = 1; j < aPoly.GetSize(); j++)
        {
            PolyFlags flags = aPoly.GetFlags(j);
            if (flags == PolyFlags::Control)
            {
                // a:cubicBezTo can only contain 3 a:pt elements, so we need to make sure of this
                if (j + 2 < aPoly.GetSize() && aPoly.GetFlags(j + 1) == PolyFlags::Control
                    && aPoly.GetFlags(j + 2) != PolyFlags::Control)
                {
                    mpFS->startElementNS(XML_a, XML_cubicBezTo);
                    for (sal_uInt32 k = 0; k <= 2; ++k)
                    {
                        mpFS->singleElementNS(XML_a, XML_pt, XML_x,
                                              OString::number(aPoly[j + k].X() - aPos.X), XML_y,
                                              OString::number(aPoly[j + k].Y() - aPos.Y));
                    }
                    mpFS->endElementNS(XML_a, XML_cubicBezTo);
                    j += 2;
                }
            }
            else if (flags == PolyFlags::Normal)
            {
                mpFS->startElementNS(XML_a, XML_lnTo);
                mpFS->singleElementNS(XML_a, XML_pt, XML_x, OString::number(aPoly[j].X() - aPos.X),
                                      XML_y, OString::number(aPoly[j].Y() - aPos.Y));
                mpFS->endElementNS(XML_a, XML_lnTo);
            }
        }
    }
    if (bClosed)
        mpFS->singleElementNS(XML_a, XML_close);
    mpFS->endElementNS(XML_a, XML_path);

    mpFS->endElementNS(XML_a, XML_pathLst);

    mpFS->endElementNS(XML_a, XML_custGeom);
}

void DrawingML::WriteConnectorConnections( sal_Int32 nStartGlueId, sal_Int32 nEndGlueId, sal_Int32 nStartID, sal_Int32 nEndID )
{
    if( nStartID != -1 )
    {
        mpFS->singleElementNS( XML_a, XML_stCxn,
                               XML_id, OString::number(nStartID),
                               XML_idx, OString::number(nStartGlueId) );
    }
    if( nEndID != -1 )
    {
        mpFS->singleElementNS( XML_a, XML_endCxn,
                               XML_id, OString::number(nEndID),
                               XML_idx, OString::number(nEndGlueId) );
    }
}

sal_Unicode DrawingML::SubstituteBullet( sal_Unicode cBulletId, css::awt::FontDescriptor& rFontDesc )
{
    // A bullet of the private use area is a glyph of OpenSymbol alone, so it is written as the
    // character of a font that the format knows. A character that Unicode itself names, such as
    // a bullet, a dash or a guillemet, stands on its own and is written as it is, so that it is
    // drawn also where OpenSymbol and the fonts it is mapped to are absent.
    const bool bPrivateUse = cBulletId >= 0xE000 && cBulletId <= 0xF8FF;
    if ( bPrivateUse && IsOpenSymbol(rFontDesc.Name) )
    {
        rtl_TextEncoding eCharSet = rFontDesc.CharSet;
        cBulletId = msfilter::util::bestFitOpenSymbolToMSFont(cBulletId, eCharSet, rFontDesc.Name);
        rFontDesc.CharSet = static_cast<sal_Int16>(eCharSet);
    }

    return cBulletId;
}

sax_fastparser::FSHelperPtr DrawingML::CreateOutputStream (
    const OUString& sFullStream,
    std::u16string_view sRelativeStream,
    const Reference< XOutputStream >& xParentRelation,
    const OUString& sContentType,
    const OUString& sRelationshipType,
    OUString* pRelationshipId,
    // if bNoHeader is true, don't create a header (<?xml... ) line
    bool bNoHeader /* = false */     )
{
    OUString sRelationshipId;
    if (xParentRelation.is())
        sRelationshipId = GetFB()->addRelation( xParentRelation, sRelationshipType, sRelativeStream );
    else
        sRelationshipId = GetFB()->addRelation( sRelationshipType, sRelativeStream );

    if( pRelationshipId )
        *pRelationshipId = sRelationshipId;

    sax_fastparser::FSHelperPtr p = GetFB()->openFragmentStreamWithSerializer(
            sFullStream, sContentType, bNoHeader );

    return p;
}

void DrawingML::WriteFill(const Reference<XPropertySet>& xPropSet, const awt::Size& rSize)
{
    if ( !GetProperty( xPropSet, u"FillStyle"_ustr ) )
        return;
    FillStyle aFillStyle( FillStyle_NONE );
    xPropSet->getPropertyValue( u"FillStyle"_ustr ) >>= aFillStyle;

    bool bUseBackground(false);
    if (GetProperty(xPropSet, u"FillUseSlideBackground"_ustr))
        xPropSet->getPropertyValue(u"FillUseSlideBackground"_ustr) >>= bUseBackground;

    switch( aFillStyle )
    {
    case FillStyle_SOLID :
        WriteSolidFill( xPropSet );
        break;
    case FillStyle_GRADIENT :
        WriteGradientFill( xPropSet );
        break;
    case FillStyle_BITMAP :
        WriteBlipFill( xPropSet, u"FillBitmap"_ustr, rSize );
        break;
    case FillStyle_HATCH :
        WritePattFill( xPropSet );
        break;
    case FillStyle_NONE:
        if (!bUseBackground) // attribute `useBgFill` will be written at parent p:sp shape
            mpFS->singleElementNS(XML_a, XML_noFill);
        break;
    default:
        ;
    }
}

namespace
{
/** What a shape takes from the styles of the theme behind it, or nothing where there is no shape
    of the model behind the properties. */
const model::ThemeStyleRefs* themeStyleRefsOf(const Reference<XPropertySet>& rxShapeProperties)
{
    Reference<drawing::XShape> xShape(rxShapeProperties, UNO_QUERY);
    if (!xShape.is())
        return nullptr;
    const SdrObject* pObject = SdrObject::getSdrObjectFromXShape(xShape);
    return pObject ? &pObject->GetThemeStyleRefs() : nullptr;
}
}

bool DrawingML::HasShapeStyle( const Reference< XPropertySet >& xPropSet )
{
    const model::ThemeStyleRefs* pStyleRefs = themeStyleRefsOf(xPropSet);
    return pStyleRefs && pStyleRefs->isStated();
}

void DrawingML::WriteStyleReference(sal_Int32 nTokenId, model::ThemeStyleRef const& rStyleRef)
{
    if (!rStyleRef.maColor.isValidThemeType() && rStyleRef.maColor.getType() == model::ColorType::Unused)
    {
        mpFS->singleElementNS(XML_a, nTokenId, XML_idx, OString::number(rStyleRef.mnIndex));
        return;
    }

    mpFS->startElementNS(XML_a, nTokenId, XML_idx, OString::number(rStyleRef.mnIndex));
    WriteEffectColor(rStyleRef.maColor);
    mpFS->endElementNS(XML_a, nTokenId);
}

void DrawingML::WriteFontReference(model::ThemeFontRef const& rFontRef)
{
    const OString aIndex
        = rFontRef.meType == model::ThemeFontRefType::Major ? "major"_ostr : "minor"_ostr;
    if (!rFontRef.maColor.isValidThemeType() && rFontRef.maColor.getType() == model::ColorType::Unused)
    {
        mpFS->singleElementNS(XML_a, XML_fontRef, XML_idx, aIndex);
        return;
    }

    mpFS->startElementNS(XML_a, XML_fontRef, XML_idx, aIndex);
    WriteEffectColor(rFontRef.maColor);
    mpFS->endElementNS(XML_a, XML_fontRef);
}

void DrawingML::WriteShapeStyle( const Reference< XPropertySet >& xPropSet )
{
    const model::ThemeStyleRefs* pStyleRefs = themeStyleRefsOf(xPropSet);
    if (!pStyleRefs)
        return;

    WriteStyleReference(XML_lnRef, pStyleRefs->maLine);
    WriteStyleReference(XML_fillRef, pStyleRefs->maFill);
    WriteStyleReference(XML_effectRef, pStyleRefs->maEffect);
    WriteFontReference(pStyleRefs->maFont);
}

void DrawingML::WriteShapeEffect( std::u16string_view sName, const Sequence< PropertyValue >& aEffectProps )
{
    if( !aEffectProps.hasElements() )
        return;

    // assign the proper tag and enable bContainsColor if necessary
    sal_Int32 nEffectToken = 0;
    bool bContainsColor = false;
    if( sName == u"outerShdw" )
    {
        nEffectToken = FSNS( XML_a, XML_outerShdw );
        bContainsColor = true;
    }
    else if( sName == u"innerShdw" )
    {
        nEffectToken = FSNS( XML_a, XML_innerShdw );
        bContainsColor = true;
    }
    else if( sName == u"glow" || sName == u"glowtext" )
    {
        nEffectToken = FSNS( XML_a, XML_glow );
        bContainsColor = true;
    }
    else if( sName == u"softEdge" )
        nEffectToken = FSNS( XML_a, XML_softEdge );
    else if( sName == u"reflection" )
        nEffectToken = FSNS( XML_a, XML_reflection );
    else if( sName == u"blur" )
        nEffectToken = FSNS( XML_a, XML_blur );

    OUString sSchemeClr;
    ::Color nRgbClr;
    sal_Int32 nAlpha = MAX_PERCENT;
    Sequence< PropertyValue > aTransformations;
    rtl::Reference<sax_fastparser::FastAttributeList> aOuterShdwAttrList = FastSerializerHelper::createAttrList();
    for( const auto& rEffectProp : aEffectProps )
    {
        if( rEffectProp.Name == "Attribs" )
        {
            // read tag attributes
            cpo::uno::Sequence< beans::PropertyValue > aOuterShdwProps;
            rEffectProp.Value >>= aOuterShdwProps;
            for (const auto& rOuterShdwProp : aOuterShdwProps)
            {
                if( rOuterShdwProp.Name == "algn" )
                {
                    OUString sVal;
                    rOuterShdwProp.Value >>= sVal;
                    aOuterShdwAttrList->add( XML_algn, sVal );
                }
                else if( rOuterShdwProp.Name == "blurRad" )
                {
                    sal_Int64 nVal = 0;
                    rOuterShdwProp.Value >>= nVal;
                    if (nVal != 0)
                        aOuterShdwAttrList->add( XML_blurRad, OString::number( nVal ) );
                }
                else if( rOuterShdwProp.Name == "dir" )
                {
                    sal_Int32 nVal = 0;
                    rOuterShdwProp.Value >>= nVal;
                    aOuterShdwAttrList->add( XML_dir, OString::number( nVal ) );
                }
                else if( rOuterShdwProp.Name == "dist" )
                {
                    sal_Int32 nVal = 0;
                    rOuterShdwProp.Value >>= nVal;
                    aOuterShdwAttrList->add( XML_dist, OString::number( nVal ) );
                }
                else if( rOuterShdwProp.Name == "kx" )
                {
                    sal_Int32 nVal = 0;
                    rOuterShdwProp.Value >>= nVal;
                    aOuterShdwAttrList->add( XML_kx, OString::number( nVal ) );
                }
                else if( rOuterShdwProp.Name == "ky" )
                {
                    sal_Int32 nVal = 0;
                    rOuterShdwProp.Value >>= nVal;
                    aOuterShdwAttrList->add( XML_ky, OString::number( nVal ) );
                }
                else if( rOuterShdwProp.Name == "rotWithShape" )
                {
                    sal_Int32 nVal = 0;
                    rOuterShdwProp.Value >>= nVal;
                    aOuterShdwAttrList->add( XML_rotWithShape, OString::number( nVal ) );
                }
                else if( rOuterShdwProp.Name == "sx" )
                {
                    sal_Int32 nVal = 0;
                    rOuterShdwProp.Value >>= nVal;
                    aOuterShdwAttrList->add( XML_sx, OString::number( nVal ) );
                }
                else if( rOuterShdwProp.Name == "sy" )
                {
                    sal_Int32 nVal = 0;
                    rOuterShdwProp.Value >>= nVal;
                    aOuterShdwAttrList->add( XML_sy, OString::number( nVal ) );
                }
                else if( rOuterShdwProp.Name == "rad" )
                {
                    sal_Int64 nVal = 0;
                    rOuterShdwProp.Value >>= nVal;
                    aOuterShdwAttrList->add( XML_rad, OString::number( nVal ) );
                }
                else if( rOuterShdwProp.Name == "endA" )
                {
                    sal_Int32 nVal = 0;
                    rOuterShdwProp.Value >>= nVal;
                    aOuterShdwAttrList->add( XML_endA, OString::number( nVal ) );
                }
                else if( rOuterShdwProp.Name == "endPos" )
                {
                    sal_Int32 nVal = 0;
                    rOuterShdwProp.Value >>= nVal;
                    aOuterShdwAttrList->add( XML_endPos, OString::number( nVal ) );
                }
                else if( rOuterShdwProp.Name == "fadeDir" )
                {
                    sal_Int32 nVal = 0;
                    rOuterShdwProp.Value >>= nVal;
                    aOuterShdwAttrList->add( XML_fadeDir, OString::number( nVal ) );
                }
                else if( rOuterShdwProp.Name == "stA" )
                {
                    sal_Int32 nVal = 0;
                    rOuterShdwProp.Value >>= nVal;
                    aOuterShdwAttrList->add( XML_stA, OString::number( nVal ) );
                }
                else if( rOuterShdwProp.Name == "stPos" )
                {
                    sal_Int32 nVal = 0;
                    rOuterShdwProp.Value >>= nVal;
                    aOuterShdwAttrList->add( XML_stPos, OString::number( nVal ) );
                }
                else if( rOuterShdwProp.Name == "grow" )
                {
                    sal_Int32 nVal = 0;
                    rOuterShdwProp.Value >>= nVal;
                    aOuterShdwAttrList->add( XML_grow, OString::number( nVal ) );
                }
            }
        }
        else if(rEffectProp.Name == "RgbClr")
        {
            rEffectProp.Value >>= nRgbClr;
        }
        else if(rEffectProp.Name == "RgbClrTransparency")
        {
            sal_Int32 nTransparency;
            if (rEffectProp.Value >>= nTransparency)
                // Calculate alpha value (see oox/source/drawingml/color.cxx : getTransparency())
                nAlpha = MAX_PERCENT - ( PER_PERCENT * nTransparency );
        }
        else if(rEffectProp.Name == "SchemeClr")
        {
            rEffectProp.Value >>= sSchemeClr;
        }
        else if(rEffectProp.Name == "SchemeClrTransformations")
        {
            rEffectProp.Value >>= aTransformations;
        }
    }

    if( nEffectToken <= 0 )
        return;

    mpFS->startElement( nEffectToken, aOuterShdwAttrList );

    if( bContainsColor )
    {
        if( sSchemeClr.isEmpty() )
            WriteColor( nRgbClr, nAlpha );
        else
            WriteColor( sSchemeClr, aTransformations );
    }

    mpFS->endElement( nEffectToken );
}

static sal_Int32 lcl_CalculateDist(const double dX, const double dY)
{
    return static_cast< sal_Int32 >(std::hypot(dX, dY) * 360);
}

static sal_Int32 lcl_CalculateDir(const double dX, const double dY)
{
    return (static_cast< sal_Int32 >(basegfx::rad2deg<60000>(atan2(dY,dX))) + 21600000) % 21600000;
}

namespace
{
/** The effects that the effect style of a shape gives it, or none where it takes a style that
    the theme does not state. */
const model::EffectStyle* styleEffectsOf(const Reference<XPropertySet>& rxShapeProperties)
{
    const model::ThemeStyleRefs* pStyleRefs = themeStyleRefsOf(rxShapeProperties);
    if (!pStyleRefs || pStyleRefs->maEffect.mnIndex <= 0)
        return nullptr;

    Reference<drawing::XShape> xShape(rxShapeProperties, UNO_QUERY);
    const SdrObject* pObject = SdrObject::getSdrObjectFromXShape(xShape);
    const SdrPage* pPage = pObject ? pObject->getSdrPageFromSdrObject() : nullptr;
    if (!pPage)
        return nullptr;

    const std::shared_ptr<model::Theme>& pTheme = pPage->getSdrPageProperties().getTheme();
    if (!pTheme)
        return nullptr;

    // The format counts the styles of a list from one.
    const std::vector<model::EffectStyle>& rStyles = pTheme->getFormatScheme().getEffectStyleList();
    const size_t nStyle = pStyleRefs->maEffect.mnIndex - 1;
    return nStyle < rStyles.size() ? &rStyles[nStyle] : nullptr;
}

/** A shadow as the model is able to hold it.

    The model keeps an offset in hundredths of a millimetre where the format states a distance
    and a direction, so a shadow that has been through the model comes back as this. */
model::OuterShadowEffect asTheModelHoldsIt(model::OuterShadowEffect const& rShadow)
{
    model::OuterShadowEffect aShadow(rShadow);
    const double fAngle = toRadians(aShadow.mnDirection);
    const double fDistance = aShadow.maDistance.as_hmm();
    const double fX = std::round(std::cos(fAngle) * fDistance);
    const double fY = std::round(std::sin(fAngle) * fDistance);

    aShadow.maDistance = gfx::Length::emu(lcl_CalculateDist(fX, fY));
    aShadow.mnDirection = Degree60000(lcl_CalculateDir(fX, fY));
    aShadow.maBlurRadius = gfx::Length::hmm(aShadow.maBlurRadius.as_hmm<sal_Int64>());
    return aShadow;
}

/// The effect of the shape from its UNO object, or none when the shape has no such property.
template <class Interface, class Effect>
std::optional<Effect> getShapeEffect(const Reference<XPropertySet>& rXPropSet,
                                     const OUString& rName,
                                     std::optional<Effect> (*pGetFromUnoEffect)(
                                         Reference<Interface> const&))
{
    if (!rXPropSet->getPropertySetInfo()->hasPropertyByName(rName))
        return std::nullopt;
    Reference<Interface> xEffect;
    if (!(rXPropSet->getPropertyValue(rName) >>= xEffect))
        return std::nullopt;
    return pGetFromUnoEffect(xEffect);
}

/// The effect of the shape, when the property that turns it on is set.
template <class Interface, class Effect>
std::optional<Effect> getEnabledShapeEffect(const Reference<XPropertySet>& rXPropSet,
                                            const OUString& rName, const OUString& rEnabledName,
                                            std::optional<Effect> (*pGetFromUnoEffect)(
                                                Reference<Interface> const&))
{
    bool bEnabled = false;
    if (!rXPropSet->getPropertySetInfo()->hasPropertyByName(rEnabledName)
        || !(rXPropSet->getPropertyValue(rEnabledName) >>= bEnabled) || !bEnabled)
        return std::nullopt;
    return getShapeEffect(rXPropSet, rName, pGetFromUnoEffect);
}

/// Whether the shape style of the shape refers to an effect style of the theme.
bool hasStyleEffects(const Reference<XPropertySet>& rXPropSet)
{
    if (!rXPropSet->getPropertySetInfo()->hasPropertyByName(u"InteropGrabBag"_ustr))
        return false;
    comphelper::SequenceAsHashMap aGrabBag(rXPropSet->getPropertyValue(u"InteropGrabBag"_ustr));
    comphelper::SequenceAsHashMap aEffectRef(aGrabBag.getValue(u"StyleEffectRef"_ustr));
    sal_Int32 nIdx = 0;
    aEffectRef.getValue(u"Idx"_ustr) >>= nIdx;
    return nIdx > 0;
}

/// Adds an attribute that differs from the default of the schema.
void addAttribute(rtl::Reference<sax_fastparser::FastAttributeList> const& rAttributes,
                  sal_Int32 nToken, sal_Int64 nValue, sal_Int64 nDefault)
{
    if (nValue != nDefault)
        rAttributes->add(nToken, OString::number(nValue));
}

void addLengthAttribute(rtl::Reference<sax_fastparser::FastAttributeList> const& rAttributes,
                        sal_Int32 nToken, gfx::Length aLength)
{
    addAttribute(rAttributes, nToken, aLength.as_emu<sal_Int64>(), 0);
}

void addAngleAttribute(rtl::Reference<sax_fastparser::FastAttributeList> const& rAttributes,
                       sal_Int32 nToken, Degree60000 aAngle, Degree60000 aDefault)
{
    addAttribute(rAttributes, nToken, aAngle.get(), aDefault.get());
}

/// Adds the scale, the skew, the alignment and the rotation of an outer shadow or a reflection.
template <class Effect>
void addTransformAttributes(rtl::Reference<sax_fastparser::FastAttributeList> const& rAttributes,
                            Effect const& rEffect)
{
    addAttribute(rAttributes, XML_sx, rEffect.mnScaleX, 100000);
    addAttribute(rAttributes, XML_sy, rEffect.mnScaleY, 100000);
    addAngleAttribute(rAttributes, XML_kx, rEffect.mnSkewX, 0_deg60000);
    addAngleAttribute(rAttributes, XML_ky, rEffect.mnSkewY, 0_deg60000);
    if (rEffect.meAlignment != model::RectangleAlignment::Unset
        && rEffect.meAlignment != model::RectangleAlignment::Bottom)
        rAttributes->add(XML_algn, convertRectangleAlignment(rEffect.meAlignment));
    // The schema default of rotWithShape is "1", so the attribute is always written.
    rAttributes->add(XML_rotWithShape, rEffect.mbRotateWithShape ? "1" : "0");
}
}

void DrawingML::WriteShapeEffects( const Reference< XPropertySet >& rXPropSet,
                                   bool bStatesItsStyle )
{
    bool bHasShadow = false;
    if (GetProperty(rXPropSet, u"Shadow"_ustr))
        mAny >>= bHasShadow;
    std::optional<model::BlurEffect> oBlur = getEnabledShapeEffect(
        rXPropSet, u"BlurEffect"_ustr, u"BlurEffectEnabled"_ustr, &model::effect::getFromXBlurEffect);
    std::optional<model::GlowEffect> oGlow
        = getShapeEffect(rXPropSet, u"GlowEffect"_ustr, &model::effect::getFromXGlowEffect);
    if (oGlow && oGlow->maRadius <= 0_emu)
        oGlow.reset();
    std::optional<model::InnerShadowEffect> oInnerShadow
        = getEnabledShapeEffect(rXPropSet, u"InnerShadowEffect"_ustr,
                                u"InnerShadowEffectEnabled"_ustr,
                                &model::effect::getFromXInnerShadowEffect);
    std::optional<model::ReflectionEffect> oReflection
        = getEnabledShapeEffect(rXPropSet, u"ReflectionEffect"_ustr,
                                u"ReflectionEffectEnabled"_ustr,
                                &model::effect::getFromXReflectionEffect);
    std::optional<model::SoftEdgeEffect> oSoftEdge
        = getShapeEffect(rXPropSet, u"SoftEdgeEffect"_ustr, &model::effect::getFromXSoftEdgeEffect);
    if (oSoftEdge && oSoftEdge->maRadius <= 0_emu)
        oSoftEdge.reset();

    if (!bHasShadow && !oBlur && !oGlow && !oInnerShadow && !oReflection && !oSoftEdge)
    {
        // A shape without an effect list has the effects of its effect style, so an empty list
        // keeps a shape without effects from getting them.
        if (hasStyleEffects(rXPropSet))
            mpFS->singleElementNS(XML_a, XML_effectLst);
        return;
    }

    // A shape whose only effect is the shadow of its effect style states no effects of its own,
    // so that the shadow stays the one the theme gives and follows a change of theme. This is
    // open only to a shape that is written with the style it takes, since the style is where
    // the shadow then comes from.
    if (bStatesItsStyle && bHasShadow && !oBlur && !oGlow && !oInnerShadow && !oReflection
        && !oSoftEdge)
    {
        const model::EffectStyle* pStyle = styleEffectsOf(rXPropSet);
        if (pStyle && pStyle->moOuterShadow && !pStyle->moBlur && !pStyle->moGlow
            && !pStyle->moInnerShadow && !pStyle->moReflection && !pStyle->moSoftEdge
            && asTheModelHoldsIt(*pStyle->moOuterShadow) == GetShadowEffect(rXPropSet))
            return;
    }

    // tdf#132201: the order of effects is important. Effects order (CT_EffectList in ECMA-376):
    // blur -> fillOverlay -> glow -> innerShdw -> outerShdw -> prstShdw -> reflection -> softEdge
    mpFS->startElementNS(XML_a, XML_effectLst);
    if (oBlur)
        WriteBlurEffect(*oBlur);
    if (oGlow)
        WriteGlowEffect(*oGlow);
    if (oInnerShadow)
        WriteInnerShadowEffect(*oInnerShadow);
    if (bHasShadow)
        WriteShadowEffect(rXPropSet);
    if (oReflection)
        WriteReflectionEffect(*oReflection);
    if (oSoftEdge)
        WriteSoftEdgeEffect(*oSoftEdge);
    mpFS->endElementNS(XML_a, XML_effectLst);
}

void DrawingML::WriteEffectColor(model::ComplexColor const& rColor)
{
    // A color that only a theme style can resolve, like phClr, is written as the color that it
    // resolved to, with its alpha.
    const model::ColorType eType = rColor.getType();
    const bool bWritable
        = eType == model::ColorType::RGB || eType == model::ColorType::CRGB
          || eType == model::ColorType::HSL || eType == model::ColorType::System
          || rColor.isValidThemeType();
    if (bWritable)
    {
        ThemeExport(mpFB, meDocumentType, mpFS).writeComplexColor(rColor);
        return;
    }

    model::ComplexColor aColor = model::ComplexColor::createRGB(rColor.getFinalColor());
    for (auto const& rTransformation : rColor.getTransformations())
    {
        if (rTransformation.meType == model::TransformationType::Alpha)
            aColor.addTransformation(rTransformation);
    }
    ThemeExport(mpFB, meDocumentType, mpFS).writeComplexColor(aColor);
}

void DrawingML::WriteBlurEffect(model::BlurEffect const& rBlur)
{
    rtl::Reference<sax_fastparser::FastAttributeList> pAttributes
        = FastSerializerHelper::createAttrList();
    addLengthAttribute(pAttributes, XML_rad, rBlur.maRadius);
    if (!rBlur.mbGrow)
        pAttributes->add(XML_grow, "0");
    mpFS->singleElementNS(XML_a, XML_blur, pAttributes);
}

void DrawingML::WriteGlowEffect(model::GlowEffect const& rGlow)
{
    mpFS->startElementNS(XML_a, XML_glow, XML_rad,
                         OString::number(rGlow.maRadius.as_emu<sal_Int64>()));
    WriteEffectColor(rGlow.maColor);
    mpFS->endElementNS(XML_a, XML_glow);
}

void DrawingML::WriteInnerShadowEffect(model::InnerShadowEffect const& rInnerShadow)
{
    rtl::Reference<sax_fastparser::FastAttributeList> pAttributes
        = FastSerializerHelper::createAttrList();
    addLengthAttribute(pAttributes, XML_blurRad, rInnerShadow.maBlurRadius);
    addLengthAttribute(pAttributes, XML_dist, rInnerShadow.maDistance);
    addAngleAttribute(pAttributes, XML_dir, rInnerShadow.mnDirection, 0_deg60000);
    mpFS->startElementNS(XML_a, XML_innerShdw, pAttributes);
    WriteEffectColor(rInnerShadow.maColor);
    mpFS->endElementNS(XML_a, XML_innerShdw);
}

/// Writes an outer shadow. Its distance and its direction are stated whatever they are.
void DrawingML::WriteOuterShadowEffect(model::OuterShadowEffect const& rShadow)
{
    rtl::Reference<sax_fastparser::FastAttributeList> pAttributes
        = FastSerializerHelper::createAttrList();
    addLengthAttribute(pAttributes, XML_blurRad, rShadow.maBlurRadius);
    pAttributes->add(XML_dist, OString::number(rShadow.maDistance.as_emu<sal_Int64>()));
    pAttributes->add(XML_dir, OString::number(rShadow.mnDirection.get()));
    addTransformAttributes(pAttributes, rShadow);
    mpFS->startElementNS(XML_a, XML_outerShdw, pAttributes);
    WriteEffectColor(rShadow.maColor);
    mpFS->endElementNS(XML_a, XML_outerShdw);
}

void DrawingML::WriteShadowEffect(const Reference<XPropertySet>& rXPropSet)
{
    WriteOuterShadowEffect(GetShadowEffect(rXPropSet));
}

model::OuterShadowEffect DrawingML::GetShadowEffect(const Reference<XPropertySet>& rXPropSet)
{
    // The shadow distances are an offset, which DrawingML has as a distance and a direction.
    double dX = +0.0, dY = +0.0;
    sal_Int32 nBlur = 0;
    rXPropSet->getPropertyValue(u"ShadowXDistance"_ustr) >>= dX;
    rXPropSet->getPropertyValue(u"ShadowYDistance"_ustr) >>= dY;
    rXPropSet->getPropertyValue(u"ShadowBlur"_ustr) >>= nBlur;

    model::OuterShadowEffect aShadow;
    aShadow.maBlurRadius = gfx::Length::hmm(nBlur);
    aShadow.maDistance = gfx::Length::emu(lcl_CalculateDist(dX, dY));
    aShadow.mnDirection = Degree60000(lcl_CalculateDir(dX, dY));
    aShadow.mbRotateWithShape = false;
    aShadow.meAlignment = model::RectangleAlignment::Unset;
    if (GetProperty(rXPropSet, u"ShadowSizeX"_ustr))
        mAny >>= aShadow.mnScaleX;
    if (GetProperty(rXPropSet, u"ShadowSizeY"_ustr))
        mAny >>= aShadow.mnScaleY;
    sal_Int32 nSkew = 0;
    if (GetProperty(rXPropSet, u"ShadowSkewX"_ustr) && (mAny >>= nSkew))
        aShadow.mnSkewX = Degree60000(nSkew);
    if (GetProperty(rXPropSet, u"ShadowSkewY"_ustr) && (mAny >>= nSkew))
        aShadow.mnSkewY = Degree60000(nSkew);
    if (GetProperty(rXPropSet, u"ShadowRotateWithShape"_ustr))
        mAny >>= aShadow.mbRotateWithShape;
    sal_Int32 nAlignment = 0;
    if (GetProperty(rXPropSet, u"ShadowAlignment"_ustr) && (mAny >>= nAlignment))
        aShadow.meAlignment = static_cast<model::RectangleAlignment>(nAlignment);

    // A theme color keeps its reference, and the transparency is the alpha of the color.
    sal_Int16 nTransparency = 0;
    rXPropSet->getPropertyValue(u"ShadowTransparence"_ustr) >>= nTransparency;
    Reference<util::XComplexColor> xComplexColor;
    if (GetProperty(rXPropSet, u"ShadowComplexColor"_ustr))
        mAny >>= xComplexColor;
    aShadow.maColor = model::color::getFromXComplexColor(xComplexColor);
    if (!aShadow.maColor.isValidThemeType())
    {
        ::Color nColor;
        rXPropSet->getPropertyValue(u"ShadowColor"_ustr) >>= nColor;
        aShadow.maColor = model::ComplexColor::createRGB(nColor);
    }
    aShadow.maColor.removeTransformations(model::TransformationType::Alpha);
    if (nTransparency)
        aShadow.maColor.addTransformation(
            { model::TransformationType::Alpha, (100 - nTransparency) * 100 });

    return aShadow;
}

bool DrawingML::WriteTextGlowEffect(const Reference< XPropertySet >& rXPropSet)
{
    if (!rXPropSet->getPropertySetInfo()->hasPropertyByName(u"GlowTextEffectRadius"_ustr))
    {
        return false;
    }

    sal_Int32 nRad = 0;
    rXPropSet->getPropertyValue(u"GlowTextEffectRadius"_ustr) >>= nRad;
    if (!nRad)
        return false;

    Sequence< PropertyValue > aGlowAttribs{ comphelper::makePropertyValue(
        u"rad"_ustr, oox::drawingml::convertHmmToEmu(nRad)) };
    Sequence< PropertyValue > aGlowProps{
        comphelper::makePropertyValue(u"Attribs"_ustr, aGlowAttribs),
        comphelper::makePropertyValue(u"RgbClr"_ustr, rXPropSet->getPropertyValue(u"GlowTextEffectColor"_ustr)),
        comphelper::makePropertyValue(u"RgbClrTransparency"_ustr, rXPropSet->getPropertyValue(u"GlowTextEffectTransparency"_ustr))
    };
    // TODO other stuff like saturation or luminance

    WriteShapeEffect(u"glowtext", aGlowProps);

    return true;
}

bool DrawingML::WriteTextShadowEffect(const Reference<XPropertySet>& rXPropSet)
{
    if (!GetProperty(rXPropSet, u"CharShadowed"_ustr) || !mAny.get<bool>())
        return false;

    // The shadow sits one twenty fourth of the height of the text below it and to its right, in
    // black. A direction of 45 degrees is stated in sixtieths of a thousandth of a degree.
    // A point is a seventy second of an inch, and an inch holds 914400 of the units a file
    // measures a length in.
    constexpr double fEmuPerPoint = 12700.0;
    float fCharHeight = 0;
    if (GetProperty(rXPropSet, u"CharHeight"_ustr))
        mAny >>= fCharHeight;
    const sal_Int64 nDistance = std::lround(fCharHeight * fEmuPerPoint / 24.0);

    mpFS->startElementNS(XML_a, XML_outerShdw, XML_blurRad, OString::number(0), XML_dist,
                         OString::number(nDistance), XML_dir, OString::number(2700000));
    WriteColor(COL_BLACK);
    mpFS->endElementNS(XML_a, XML_outerShdw);

    return true;
}

void DrawingML::WriteReflectionEffect(model::ReflectionEffect const& rReflection)
{
    rtl::Reference<sax_fastparser::FastAttributeList> pAttributes
        = FastSerializerHelper::createAttrList();
    addLengthAttribute(pAttributes, XML_blurRad, rReflection.maBlurRadius);
    addAttribute(pAttributes, XML_stA, rReflection.mnStartAlpha, 100000);
    addAttribute(pAttributes, XML_stPos, rReflection.mnStartPosition, 0);
    addAttribute(pAttributes, XML_endA, rReflection.mnEndAlpha, 0);
    addAttribute(pAttributes, XML_endPos, rReflection.mnEndPosition, 100000);
    addLengthAttribute(pAttributes, XML_dist, rReflection.maDistance);
    addAngleAttribute(pAttributes, XML_dir, rReflection.mnDirection, 0_deg60000);
    addAngleAttribute(pAttributes, XML_fadeDir, rReflection.mnFadeDirection, 5400000_deg60000);
    addTransformAttributes(pAttributes, rReflection);
    mpFS->singleElementNS(XML_a, XML_reflection, pAttributes);
}

void DrawingML::WriteSoftEdgeEffect(model::SoftEdgeEffect const& rSoftEdge)
{
    mpFS->singleElementNS(XML_a, XML_softEdge, XML_rad,
                          OString::number(rSoftEdge.maRadius.as_emu<sal_Int64>()));
}

void DrawingML::Write3DEffects( const Reference< XPropertySet >& xPropSet, bool bIsText )
{
    // check existence of the grab bag
    if( !GetProperty( xPropSet, u"InteropGrabBag"_ustr ) )
        return;

    // extract the relevant properties from the grab bag
    Sequence< PropertyValue > aGrabBag, aEffectProps, aLightRigProps, aShape3DProps;
    mAny >>= aGrabBag;

    auto pShapeProp = std::find_if( std::cbegin(aGrabBag), std::cend(aGrabBag),
        [bIsText](const PropertyValue& rProp)
        { return rProp.Name == (bIsText ? u"Text3DEffectProperties" : u"3DEffectProperties"); });
    if (pShapeProp != std::cend(aGrabBag))
    {
        Sequence< PropertyValue > a3DEffectProps;
        pShapeProp->Value >>= a3DEffectProps;
        for (const auto& r3DEffectProp : a3DEffectProps)
        {
            if( r3DEffectProp.Name == "Camera" )
                r3DEffectProp.Value >>= aEffectProps;
            else if( r3DEffectProp.Name == "LightRig" )
                r3DEffectProp.Value >>= aLightRigProps;
            else if( r3DEffectProp.Name == "Shape3D" )
                r3DEffectProp.Value >>= aShape3DProps;
        }
    }

    if( !aEffectProps.hasElements() && !aLightRigProps.hasElements() && !aShape3DProps.hasElements() )
        return;

    bool bCameraRotationPresent = false;
    rtl::Reference<sax_fastparser::FastAttributeList> aCameraAttrList = FastSerializerHelper::createAttrList();
    rtl::Reference<sax_fastparser::FastAttributeList> aCameraRotationAttrList = FastSerializerHelper::createAttrList();
    for (const auto& rEffectProp : aEffectProps)
    {
        if( rEffectProp.Name == "prst" )
        {
            OUString sVal;
            rEffectProp.Value >>= sVal;
            aCameraAttrList->add(XML_prst, sVal);
        }
        else if( rEffectProp.Name == "fov" )
        {
            float fVal = 0;
            rEffectProp.Value >>= fVal;
            aCameraAttrList->add( XML_fov, OString::number( fVal * 60000 ) );
        }
        else if( rEffectProp.Name == "zoom" )
        {
            float fVal = 1;
            rEffectProp.Value >>= fVal;
            aCameraAttrList->add( XML_zoom, OString::number( fVal * 100000 ) );
        }
        else if( rEffectProp.Name == "rotLat" ||
                rEffectProp.Name == "rotLon" ||
                rEffectProp.Name == "rotRev" )
        {
            sal_Int32 nVal = 0, nToken = XML_none;
            rEffectProp.Value >>= nVal;
            if( rEffectProp.Name == "rotLat" )
                nToken = XML_lat;
            else if( rEffectProp.Name == "rotLon" )
                nToken = XML_lon;
            else if( rEffectProp.Name == "rotRev" )
                nToken = XML_rev;
            aCameraRotationAttrList->add( nToken, OString::number( nVal ) );
            bCameraRotationPresent = true;
        }
    }

    bool bLightRigRotationPresent = false;
    rtl::Reference<sax_fastparser::FastAttributeList> aLightRigAttrList = FastSerializerHelper::createAttrList();
    rtl::Reference<sax_fastparser::FastAttributeList> aLightRigRotationAttrList = FastSerializerHelper::createAttrList();
    for (const auto& rLightRigProp : aLightRigProps)
    {
        if( rLightRigProp.Name == "rig" || rLightRigProp.Name == "dir" )
        {
            OUString sVal;
            sal_Int32 nToken = XML_none;
            rLightRigProp.Value >>= sVal;
            if( rLightRigProp.Name == "rig" )
                nToken = XML_rig;
            else if( rLightRigProp.Name == "dir" )
                nToken = XML_dir;
            aLightRigAttrList->add(nToken, sVal);
        }
        else if( rLightRigProp.Name == "rotLat" ||
                rLightRigProp.Name == "rotLon" ||
                rLightRigProp.Name == "rotRev" )
        {
            sal_Int32 nVal = 0, nToken = XML_none;
            rLightRigProp.Value >>= nVal;
            if( rLightRigProp.Name == "rotLat" )
                nToken = XML_lat;
            else if( rLightRigProp.Name == "rotLon" )
                nToken = XML_lon;
            else if( rLightRigProp.Name == "rotRev" )
                nToken = XML_rev;
            aLightRigRotationAttrList->add( nToken, OString::number( nVal ) );
            bLightRigRotationPresent = true;
        }
    }

    mpFS->startElementNS(XML_a, XML_scene3d);

    if( aEffectProps.hasElements() )
    {
        mpFS->startElementNS( XML_a, XML_camera, aCameraAttrList );
        if( bCameraRotationPresent )
        {
            mpFS->singleElementNS( XML_a, XML_rot, aCameraRotationAttrList );
        }
        mpFS->endElementNS( XML_a, XML_camera );
    }
    else
    {
        // a:camera with Word default values - Word won't open the document if this is not present
        mpFS->singleElementNS(XML_a, XML_camera, XML_prst, "orthographicFront");
    }

    if( aEffectProps.hasElements() )
    {
        mpFS->startElementNS( XML_a, XML_lightRig, aLightRigAttrList );
        if( bLightRigRotationPresent )
        {
            mpFS->singleElementNS( XML_a, XML_rot, aLightRigRotationAttrList );
        }
        mpFS->endElementNS( XML_a, XML_lightRig );
    }
    else
    {
        // a:lightRig with Word default values - Word won't open the document if this is not present
        mpFS->singleElementNS(XML_a, XML_lightRig, XML_rig, "threePt", XML_dir, "t");
    }

    mpFS->endElementNS( XML_a, XML_scene3d );

    if( !aShape3DProps.hasElements() )
        return;

    bool bBevelTPresent = false, bBevelBPresent = false;
    Sequence< PropertyValue > aExtrusionColorProps, aContourColorProps;
    rtl::Reference<sax_fastparser::FastAttributeList> aBevelTAttrList = FastSerializerHelper::createAttrList();
    rtl::Reference<sax_fastparser::FastAttributeList> aBevelBAttrList = FastSerializerHelper::createAttrList();
    rtl::Reference<sax_fastparser::FastAttributeList> aShape3DAttrList = FastSerializerHelper::createAttrList();
    for (const auto& rShape3DProp : aShape3DProps)
    {
        if( rShape3DProp.Name == "extrusionH" || rShape3DProp.Name == "contourW" || rShape3DProp.Name == "z" )
        {
            sal_Int32 nVal = 0, nToken = XML_none;
            rShape3DProp.Value >>= nVal;
            if( rShape3DProp.Name == "extrusionH" )
                nToken = XML_extrusionH;
            else if( rShape3DProp.Name == "contourW" )
                nToken = XML_contourW;
            else if( rShape3DProp.Name == "z" )
                nToken = XML_z;
            aShape3DAttrList->add( nToken, OString::number( nVal ) );
        }
        else if( rShape3DProp.Name == "prstMaterial" )
        {
            OUString sVal;
            rShape3DProp.Value >>= sVal;
            aShape3DAttrList->add(XML_prstMaterial, sVal);
        }
        else if( rShape3DProp.Name == "extrusionClr" )
        {
            rShape3DProp.Value >>= aExtrusionColorProps;
        }
        else if( rShape3DProp.Name == "contourClr" )
        {
            rShape3DProp.Value >>= aContourColorProps;
        }
        else if( rShape3DProp.Name == "bevelT" || rShape3DProp.Name == "bevelB" )
        {
            Sequence< PropertyValue > aBevelProps;
            rShape3DProp.Value >>= aBevelProps;
            if ( !aBevelProps.hasElements() )
                continue;

            rtl::Reference<sax_fastparser::FastAttributeList> aBevelAttrList;
            if( rShape3DProp.Name == "bevelT" )
            {
                bBevelTPresent = true;
                aBevelAttrList = aBevelTAttrList;
            }
            else
            {
                bBevelBPresent = true;
                aBevelAttrList = aBevelBAttrList;
            }
            for (const auto& rBevelProp : aBevelProps)
            {
                if( rBevelProp.Name == "w" || rBevelProp.Name == "h" )
                {
                    sal_Int32 nVal = 0, nToken = XML_none;
                    rBevelProp.Value >>= nVal;
                    if( rBevelProp.Name == "w" )
                        nToken = XML_w;
                    else if( rBevelProp.Name == "h" )
                        nToken = XML_h;
                    aBevelAttrList->add( nToken, OString::number( nVal ) );
                }
                else  if( rBevelProp.Name == "prst" )
                {
                    OUString sVal;
                    rBevelProp.Value >>= sVal;
                    aBevelAttrList->add(XML_prst, sVal);
                }
            }

        }
    }

    mpFS->startElementNS( XML_a, XML_sp3d, aShape3DAttrList );
    if( bBevelTPresent )
    {
        mpFS->singleElementNS( XML_a, XML_bevelT, aBevelTAttrList );
    }
    if( bBevelBPresent )
    {
        mpFS->singleElementNS( XML_a, XML_bevelB, aBevelBAttrList );
    }
    if( aExtrusionColorProps.hasElements() )
    {
        OUString sSchemeClr;
        ::Color nColor;
        sal_Int32 nTransparency(0);
        Sequence< PropertyValue > aColorTransformations;
        for (const auto& rExtrusionColorProp : aExtrusionColorProps)
        {
            if( rExtrusionColorProp.Name == "schemeClr" )
                rExtrusionColorProp.Value >>= sSchemeClr;
            else if( rExtrusionColorProp.Name == "schemeClrTransformations" )
                rExtrusionColorProp.Value >>= aColorTransformations;
            else if( rExtrusionColorProp.Name == "rgbClr" )
                rExtrusionColorProp.Value >>= nColor;
            else if( rExtrusionColorProp.Name == "rgbClrTransparency" )
                rExtrusionColorProp.Value >>= nTransparency;
        }
        mpFS->startElementNS(XML_a, XML_extrusionClr);

        if( sSchemeClr.isEmpty() )
            WriteColor( nColor, MAX_PERCENT - ( PER_PERCENT * nTransparency ) );
        else
            WriteColor( sSchemeClr, aColorTransformations );

        mpFS->endElementNS( XML_a, XML_extrusionClr );
    }
    if( aContourColorProps.hasElements() )
    {
        OUString sSchemeClr;
        ::Color nColor;
        sal_Int32 nTransparency(0);
        Sequence< PropertyValue > aColorTransformations;
        for (const auto& rContourColorProp : aContourColorProps)
        {
            if( rContourColorProp.Name == "schemeClr" )
                rContourColorProp.Value >>= sSchemeClr;
            else if( rContourColorProp.Name == "schemeClrTransformations" )
                rContourColorProp.Value >>= aColorTransformations;
            else if( rContourColorProp.Name == "rgbClr" )
                rContourColorProp.Value >>= nColor;
            else if( rContourColorProp.Name == "rgbClrTransparency" )
                rContourColorProp.Value >>= nTransparency;
        }
        mpFS->startElementNS(XML_a, XML_contourClr);

        if( sSchemeClr.isEmpty() )
            WriteColor( nColor, MAX_PERCENT - ( PER_PERCENT * nTransparency ) );
        else
            WriteColor( sSchemeClr, aContourColorProps );

        mpFS->endElementNS( XML_a, XML_contourClr );
    }
    mpFS->endElementNS( XML_a, XML_sp3d );
}

void DrawingML::WriteArtisticEffect( const Reference< XPropertySet >& rXPropSet )
{
    if( !GetProperty( rXPropSet, u"InteropGrabBag"_ustr ) )
        return;

    PropertyValue aEffect;
    Sequence< PropertyValue > aGrabBag;
    mAny >>= aGrabBag;
    auto pProp = std::find_if(std::cbegin(aGrabBag), std::cend(aGrabBag),
        [](const PropertyValue& rProp) { return rProp.Name == "ArtisticEffectProperties"; });
    if (pProp == std::cend(aGrabBag))
        // The shape carries a grab bag, but no artistic effect in it.
        return;
    pProp->Value >>= aEffect;
    sal_Int32 nEffectToken = ArtisticEffectProperties::getEffectToken( aEffect.Name );
    if( nEffectToken == XML_none )
        return;

    Sequence< PropertyValue > aAttrs;
    aEffect.Value >>= aAttrs;
    rtl::Reference<sax_fastparser::FastAttributeList> aAttrList = FastSerializerHelper::createAttrList();
    OString sRelId;
    for (const auto& rAttr : aAttrs)
    {
        if( rAttr.Name == "OriginalGraphic" )
        {
            Sequence< PropertyValue > aGraphic;
            rAttr.Value >>= aGraphic;
            Sequence< sal_Int8 > aGraphicData;
            OUString sGraphicId;
            for (const auto& rProp : aGraphic)
            {
                if( rProp.Name == "Id" )
                    rProp.Value >>= sGraphicId;
                else if( rProp.Name == "Data" )
                    rProp.Value >>= aGraphicData;
            }
            sRelId = WriteWdpPicture( sGraphicId, aGraphicData );
            continue;
        }

        sal_Int32 nToken = ArtisticEffectProperties::getEffectToken( rAttr.Name );
        if( nToken != XML_none )
        {
            sal_Int32 nVal = 0;
            rAttr.Value >>= nVal;
            aAttrList->add( nToken, OString::number( nVal ) );
        }
    }

    mpFS->startElementNS(XML_a, XML_extLst);
    mpFS->startElementNS(XML_a, XML_ext, XML_uri, "{BEBA8EAE-BF5A-486C-A8C5-ECC9F3942E4B}");
    mpFS->startElementNS( XML_a14, XML_imgProps,
                          FSNS(XML_xmlns, XML_a14), mpFB->getNamespaceURL(OOX_NS(a14)) );
    mpFS->startElementNS(XML_a14, XML_imgLayer, FSNS(XML_r, XML_embed), sRelId);
    mpFS->startElementNS(XML_a14, XML_imgEffect);

    mpFS->singleElementNS( XML_a14, nEffectToken, aAttrList );

    mpFS->endElementNS( XML_a14, XML_imgEffect );
    mpFS->endElementNS( XML_a14, XML_imgLayer );
    mpFS->endElementNS( XML_a14, XML_imgProps );
    mpFS->endElementNS( XML_a, XML_ext );
    mpFS->endElementNS( XML_a, XML_extLst );
}

OString DrawingML::WriteWdpPicture( const OUString& rFileId, const Sequence< sal_Int8 >& rPictureData )
{
    auto& rGraphicExportCache = GraphicExportCache::get();

    OUString aId = rGraphicExportCache.findWdpID(rFileId);
    if (!aId.isEmpty())
        return OUStringToOString(aId, RTL_TEXTENCODING_UTF8);

    sal_Int32 nWdpImageCount = rGraphicExportCache.nextWdpImageCount();
    OUString sFileName = u"media/hdphoto"_ustr + OUString::number(nWdpImageCount) + u".wdp"_ustr;
    OUString sFragment = GetComponentDir() + u"/"_ustr + sFileName;
    Reference< XOutputStream > xOutStream = mpFB->openFragmentStream(sFragment, u"image/vnd.ms-photo"_ustr);
    xOutStream->writeBytes( rPictureData );
    xOutStream->closeOutput();

    aId = mpFB->addRelation(mpFS->getOutputStream(),
                            oox::getRelationship(Relationship::HDPHOTO),
                            Concat2View(GetRelationCompPrefix() + sFileName));

    rGraphicExportCache.addToWdpCache(rFileId, aId);

    return OUStringToOString(aId, RTL_TEXTENCODING_UTF8);
}

void DrawingML::WriteDiagram(const cpo::uno::Reference<css::drawing::XShape>& rXShape, sal_Int32 nDiagramId, sal_Int32 nShapeId)
{
    SdrObject* pObj = SdrObject::getSdrObjectFromXShape(rXShape);
    if (nullptr == pObj)
        return;

    const std::shared_ptr< svx::diagram::DiagramHelper_svx >& rIDiagramHelper(pObj->getDiagramHelper());
    if (!rIDiagramHelper)
        return;

    const DiagramHelper_oox* pAdvancedDiagramHelper = static_cast<DiagramHelper_oox*>(rIDiagramHelper.get());
    if (nullptr == pAdvancedDiagramHelper)
        return;

    // check mandatory and originally imported DataDom OOXLayout
    uno::Reference<cpo::xml::dom::XDocument> layoutDom;
    rIDiagramHelper->getOOXDomValue(svx::diagram::DomMapFlag::OOXLayout) >>= layoutDom;
    if (!layoutDom)
        return;

    // check mandatory and originally imported DataDom OOXStyle
    uno::Reference<cpo::xml::dom::XDocument> styleDom;
    rIDiagramHelper->getOOXDomValue(svx::diagram::DomMapFlag::OOXStyle) >>= styleDom;
    if (!styleDom)
        return;

    // check mandatory and originally imported DataDom OOXColor
    uno::Reference<cpo::xml::dom::XDocument> colorDom;
    rIDiagramHelper->getOOXDomValue(svx::diagram::DomMapFlag::OOXColor) >>= colorDom;
    if (!colorDom)
        return;

    // handle drawingDom OOXDrawing before OOXData. It may exist if Diagram is untouched
    // from original import. it needs a drawingRelId that is referenced inside dataDom
    uno::Reference<cpo::xml::dom::XDocument> drawingDom;
    rIDiagramHelper->getOOXDomValue(svx::diagram::DomMapFlag::OOXDrawing) >>= drawingDom;
    static bool bForceAlwaysReCreate(nullptr != std::getenv("FORCE_RECREATE_DIAGRAM_DATADOMS"));

    // check if re-creation is forced (for test purposes)
    if (drawingDom && bForceAlwaysReCreate)
        drawingDom.clear();

    // add relation in any case. If we have a drawingDom the dataDom will be adapted,
    // if drawingDom gets written it's needed to embed it there
    OUString drawingRelId;

    // CAUTION! We have stuff like testfdo79822 with file "fdo79822.docx"
    // that do not originally have a drawingDom at all. The test mentions
    // that this file was created in ms word 2007. In those cases we might
    // try in the future to 'repair' stuff by writing a DrawingDom, but for
    // now just do as version before did - write no DrawingDom at all if new
    // features are not activated
    const OUString drawingFileName("diagrams/drawing" + OUString::number(nDiagramId) + ".xml");
    const OUString sRelationCompPrefix(GetRelationCompPrefix());
    const OUString sDir(GetComponentDir());

    if (SdrObject::useAdvancedDiagramFeatures() || drawingDom.is())
    {
        // only add Relation if we write a DrawingDom
        drawingRelId = mpFB->addRelation(
            mpFS->getOutputStream(), oox::getRelationship(Relationship::DIAGRAMDRAWING),
            Concat2View(sRelationCompPrefix + drawingFileName));
    }

    if (!drawingDom && SdrObject::useAdvancedDiagramFeatures())
    {
        // no drawingDom exists, so it was either not originally imported or the
        // Diagram was changed, so it got deleted. write drawingDom directly as
        // sub-content
        uno::Reference<io::XOutputStream> xOutputStream = mpFB->openFragmentStream(
            sDir + "/" + drawingFileName,
            u"application/vnd.ms-office.drawingml.diagramDrawing+xml"_ustr);

        if (xOutputStream)
            pAdvancedDiagramHelper->writeDiagramOOXDrawing(*this, xOutputStream);
    }

    // check DataDom OOXData
    uno::Reference<cpo::xml::dom::XDocument> dataDom;
    rIDiagramHelper->getOOXDomValue(svx::diagram::DomMapFlag::OOXData) >>= dataDom;

    // check if re-creation is forced (for test purposes)
    if (dataDom && bForceAlwaysReCreate)
        dataDom.clear();

    // add data relation
    const OUString dataFileName = "diagrams/data" + OUString::number(nDiagramId) + ".xml";
    const OUString dataRelId =
        mpFB->addRelation(mpFS->getOutputStream(), oox::getRelationship(Relationship::DIAGRAMDATA),
                          Concat2View(sRelationCompPrefix + dataFileName));

    if (!dataDom)
    {
        // no dataDom exists, so  the  Diagram was changed, so it got deleted.
        // write dataDom directly as sub-content
        // OUString dataFileName = u"diagrams/data"_ustr + OUString::number(nDiagramId) + u".xml"_ustr;
        uno::Reference<io::XOutputStream> xOutputStream = mpFB->openFragmentStream(
            sDir + u"/"_ustr + dataFileName,
            u"application/vnd.openxmlformats-officedocument.drawingml.diagramData+xml"_ustr);

        if (xOutputStream)
            pAdvancedDiagramHelper->writeDiagramOOXData(*this, xOutputStream, drawingRelId);
    }

    // prepare AttributeList for export of this GroupObject representing the Diagram
    // as reference to Diagram
    rtl::Reference<sax_fastparser::FastAttributeList> pDocPrAttrList
        = sax_fastparser::FastSerializerHelper::createAttrList();

    // id in cNvPr under cNvGraphicFramePr must be unique among shapes,
    // but can be different from diagram's own id
    const sal_Int32 nExpShapeId = nShapeId != -1 ? nShapeId : nDiagramId;
    pDocPrAttrList->add(XML_id, OString::number(nExpShapeId));
    // A diagram that was given a name keeps it. One that has none is named after its number,
    // which is what a reader shows for it.
    OString sName = "Diagram" + OString::number(nDiagramId);
    if (cpo::uno::Reference<css::container::XNamed> xNamed{ rXShape, cpo::uno::UNO_QUERY })
    {
        const OUString aShapeName = xNamed->getName();
        if (!aShapeName.isEmpty())
            sName = OUStringToOString(aShapeName, RTL_TEXTENCODING_UTF8);
    }
    pDocPrAttrList->add(XML_name, sName);

    if (GetDocumentType() == DOCUMENT_DOCX)
    {
        mpFS->singleElementNS(XML_wp, XML_docPr, pDocPrAttrList);
        mpFS->singleElementNS(XML_wp, XML_cNvGraphicFramePr);

        mpFS->startElementNS(XML_a, XML_graphic, FSNS(XML_xmlns, XML_a),
                             mpFB->getNamespaceURL(OOX_NS(dml)));
    }
    else
    {
        // use correct XmlNamespace, other DocumentType is DOCUMENT_XLSX
        const bool isPPTX(DOCUMENT_PPTX == GetDocumentType());
        const sal_Int32 nXmlNamespace(isPPTX ? XML_p : XML_xdr);
        mpFS->startElementNS(nXmlNamespace, XML_nvGraphicFramePr);

        mpFS->singleElementNS(nXmlNamespace, XML_cNvPr, pDocPrAttrList);
        mpFS->singleElementNS(nXmlNamespace, XML_cNvGraphicFramePr);

        if (isPPTX)
        {
            mpFS->startElementNS(nXmlNamespace, XML_nvPr);
            mpFS->startElementNS(nXmlNamespace, XML_extLst);
            // change tracking extension - required in PPTX
            mpFS->startElementNS(nXmlNamespace, XML_ext, XML_uri, "{D42A27DB-BD31-4B8C-83A1-F6EECF244321}");
            mpFS->singleElementNS(XML_p14, XML_modId,
                FSNS(XML_xmlns, XML_p14), mpFB->getNamespaceURL(OOX_NS(p14)),
                XML_val,
                OString::number(comphelper::rng::uniform_uint_distribution(1, SAL_MAX_UINT32)));
            mpFS->endElementNS(nXmlNamespace, XML_ext);
            mpFS->endElementNS(nXmlNamespace, XML_extLst);
            mpFS->endElementNS(nXmlNamespace, XML_nvPr);
        }

        mpFS->endElementNS(nXmlNamespace, XML_nvGraphicFramePr);

        // store size and position of background shape instead of group shape
        // as some shapes may be outside
        cpo::uno::Reference<css::drawing::XShapes> xShapes(rXShape, uno::UNO_QUERY);
        if (xShapes.is() && xShapes->hasElements())
        {
            cpo::uno::Reference<css::drawing::XShape> xShapeBg(xShapes->getShapeByIndex(0));
            awt::Point aPos = xShapeBg->getPosition();
            awt::Size aSize = xShapeBg->getSize();
            WriteTransformation(
                xShapeBg, tools::Rectangle(Point(aPos.X, aPos.Y), Size(aSize.Width, aSize.Height)),
                nXmlNamespace, false, false, 0, false);
        }

        mpFS->startElementNS(XML_a, XML_graphic);
    }

    mpFS->startElementNS(XML_a, XML_graphicData, XML_uri,
                         "http://schemas.openxmlformats.org/drawingml/2006/diagram");

    // add layout relation
    OUString layoutFileName = "diagrams/layout" + OUString::number(nDiagramId) + ".xml";
    OUString layoutRelId = mpFB->addRelation(mpFS->getOutputStream(),
                                              oox::getRelationship(Relationship::DIAGRAMLAYOUT),
                                              Concat2View(sRelationCompPrefix + layoutFileName));

    // add style relation
    OUString styleFileName = "diagrams/quickStyle" + OUString::number(nDiagramId) + ".xml";
    OUString styleRelId = mpFB->addRelation(mpFS->getOutputStream(),
                                              oox::getRelationship(Relationship::DIAGRAMQUICKSTYLE),
                                              Concat2View(sRelationCompPrefix + styleFileName));

    // add color relation
    OUString colorFileName = "diagrams/colors" + OUString::number(nDiagramId) + ".xml";
    OUString colorRelId = mpFB->addRelation(mpFS->getOutputStream(),
                                              oox::getRelationship(Relationship::DIAGRAMCOLORS),
                                              Concat2View(sRelationCompPrefix + colorFileName));

    mpFS->singleElementNS(XML_dgm, XML_relIds,
        FSNS(XML_xmlns, XML_dgm), mpFB->getNamespaceURL(OOX_NS(dmlDiagram)),
        FSNS(XML_xmlns, XML_r), mpFB->getNamespaceURL(OOX_NS(officeRel)),
        FSNS(XML_r, XML_dm), dataRelId, FSNS(XML_r, XML_lo), layoutRelId,
        FSNS(XML_r, XML_qs), styleRelId, FSNS(XML_r, XML_cs), colorRelId);

    mpFS->endElementNS(XML_a, XML_graphicData);
    mpFS->endElementNS(XML_a, XML_graphic);

    uno::Reference<css::xml::sax::XSAXSerializable> serializer;
    uno::Reference<css::xml::sax::XWriter> writer
        = css::xml::sax::Writer::create(comphelper::getProcessComponentContext());

    if (dataDom)
    {
        if (!drawingRelId.isEmpty())
        {
            // NOTE: drawingRelId may be empty if SdrObject::useAdvancedDiagramFeatures()
            // is set, see comments above
            // the original and unchanged dataDom contains a reference to the drawing
            // relation. We need to update it with the new generated relation value
            // before writing the dom to the file

            // Get the dsp:damaModelExt node from the dom
            uno::Reference<cpo::xml::dom::XNodeList> nodeList = dataDom->getElementsByTagNameNS(
                u"http://schemas.microsoft.com/office/drawing/2008/diagram"_ustr, u"dataModelExt"_ustr);

            // there is one element at most, a data part without it has no reference to update
            const uno::Reference<cpo::xml::dom::XNode> node(
                nodeList->getLength() > 0 ? nodeList->item(0) : uno::Reference<cpo::xml::dom::XNode>());
            if (node.is())
            {
                // Get the list of attributes of the node
                uno::Reference<cpo::xml::dom::XNamedNodeMap> nodeMap = node->getAttributes();

                // Get the node with the relId attribute and set its new value
                uno::Reference<cpo::xml::dom::XNode> relIdNode = nodeMap->getNamedItem(u"relId"_ustr);
                if (relIdNode.is())
                    relIdNode->setNodeValue(drawingRelId);
            }
        }

        // write originally imported & untouched data file
        serializer.set(dataDom, uno::UNO_QUERY);
        uno::Reference<io::XOutputStream> xDataOutputStream = mpFB->openFragmentStream(
            sDir + "/" + dataFileName,
            u"application/vnd.openxmlformats-officedocument.drawingml.diagramData+xml"_ustr);
        writer->setOutputStream(xDataOutputStream);
        serializer->serialize(uno::Reference<css::xml::sax::XDocumentHandler>(writer, uno::UNO_QUERY_THROW),
                            cpo::uno::Sequence<beans::StringPair>());

        // get originally imported OOXDataImageRels
        cpo::uno::Sequence<cpo::uno::Sequence<cpo::uno::Any>> xDataImageRelSeq;
        rIDiagramHelper->getOOXDomValue(svx::diagram::DomMapFlag::OOXDataImageRels)
            >>= xDataImageRelSeq;

        // get originally imported OOXDataHlinkRels
        cpo::uno::Sequence<cpo::uno::Sequence<cpo::uno::Any>> xDataHlinkRelSeq;
        rIDiagramHelper->getOOXDomValue(svx::diagram::DomMapFlag::OOXDataHlinkRels)
            >>= xDataHlinkRelSeq;

        // write the associated Images and rels for data file
        writeDiagramImageRels(xDataImageRelSeq, xDataOutputStream);
        writeDiagramHlinkRels(xDataHlinkRelSeq, xDataOutputStream);
    }

    // write layout file
    serializer.set(layoutDom, uno::UNO_QUERY);
    writer->setOutputStream(mpFB->openFragmentStream(
        sDir + "/" + layoutFileName,
        u"application/vnd.openxmlformats-officedocument.drawingml.diagramLayout+xml"_ustr));
    serializer->serialize(uno::Reference<css::xml::sax::XDocumentHandler>(writer, uno::UNO_QUERY_THROW),
                          cpo::uno::Sequence<beans::StringPair>());

    // write style file
    serializer.set(styleDom, uno::UNO_QUERY);
    writer->setOutputStream(mpFB->openFragmentStream(
        sDir + "/" + styleFileName,
        u"application/vnd.openxmlformats-officedocument.drawingml.diagramStyle+xml"_ustr));
    serializer->serialize(uno::Reference<css::xml::sax::XDocumentHandler>(writer, uno::UNO_QUERY_THROW),
                          cpo::uno::Sequence<beans::StringPair>());

    // write color file
    serializer.set(colorDom, uno::UNO_QUERY);
    writer->setOutputStream(mpFB->openFragmentStream(
        sDir + "/" + colorFileName,
        u"application/vnd.openxmlformats-officedocument.drawingml.diagramColors+xml"_ustr));
    serializer->serialize(uno::Reference<css::xml::sax::XDocumentHandler>(writer, uno::UNO_QUERY_THROW),
                          cpo::uno::Sequence<beans::StringPair>());

    if (drawingDom.is())
    {
        // write original and untouched drawingDom
        serializer.set(drawingDom, uno::UNO_QUERY);
        uno::Reference<io::XOutputStream> xDrawingOutputStream = mpFB->openFragmentStream(
            sDir + "/" + drawingFileName, u"application/vnd.ms-office.drawingml.diagramDrawing+xml"_ustr);
        writer->setOutputStream(xDrawingOutputStream);
        serializer->serialize(
            uno::Reference<css::xml::sax::XDocumentHandler>(writer, uno::UNO_QUERY_THROW),
            cpo::uno::Sequence<beans::StringPair>());

        // get originally imported OOXDrawingImageRels
        cpo::uno::Sequence<cpo::uno::Sequence<cpo::uno::Any>> xDrawingImageRelSeq;
        rIDiagramHelper->getOOXDomValue(svx::diagram::DomMapFlag::OOXDrawingImageRels)
            >>= xDrawingImageRelSeq;

                // get originally imported OOXDataHlinkRels
        cpo::uno::Sequence<cpo::uno::Sequence<cpo::uno::Any>> xDrawingHlinkRelSeq;
        rIDiagramHelper->getOOXDomValue(svx::diagram::DomMapFlag::OOXDrawingHlinkRels)
            >>= xDrawingHlinkRelSeq;

        // write the associated Images and rels for data file
        writeDiagramImageRels(xDrawingImageRelSeq, xDrawingOutputStream);
        writeDiagramHlinkRels(xDrawingHlinkRelSeq, xDrawingOutputStream);
    }
}

void DrawingML::writeDiagramImageRels(const cpo::uno::Sequence<cpo::uno::Sequence<cpo::uno::Any>>& xRelSeq,
                                      const uno::Reference<io::XOutputStream>& xOutStream)
{
    // add image relationships of OOXData, SmartArtDiagram
    OUString sType(oox::getRelationship(Relationship::IMAGE));
    uno::Reference<css::xml::sax::XWriter> xWriter
        = css::xml::sax::Writer::create(comphelper::getProcessComponentContext());
    xWriter->setOutputStream(xOutStream);

    // retrieve the relationships from Sequence
    for (sal_Int32 j = 0; j < xRelSeq.getLength(); j++)
    {
        // diagramDataRelTuple[0] => RID,
        // diagramDataRelTuple[1] => XGraphic
        const cpo::uno::Sequence<cpo::uno::Any>& diagramDataRelTuple = xRelSeq[j];

        OUString sRelId;
        diagramDataRelTuple[0] >>= sRelId;
        sRelId = sRelId.copy(3);

        // get XGraphic
        uno::Reference<graphic::XGraphic> xGraphic;
        diagramDataRelTuple[1] >>= xGraphic;

        if (xGraphic)
        {
            // write to Storage and get relative path back
            ::Graphic aGraphic(xGraphic);
            const OUString sFragment = writeImageRelToStorage(aGraphic);

            PropertySet aProps(xOutStream);
            aProps.setAnyProperty(PROP_RelId, cpo::uno::Any(sRelId.toInt32()));

            if (GetDocumentType() == DOCUMENT_DOCX)
                mpFB->addRelation(xOutStream, sType, Concat2View("../" + sFragment));
            else
                mpFB->addRelation(xOutStream, sType, sFragment);
        }
    }
}

void DrawingML::writeDiagramHlinkRels(const cpo::uno::Sequence<cpo::uno::Sequence<cpo::uno::Any>>& xRelSeq,
                                      const uno::Reference<io::XOutputStream>& xOutStream)
{
    uno::Reference<css::xml::sax::XWriter> xWriter
        = css::xml::sax::Writer::create(comphelper::getProcessComponentContext());
    xWriter->setOutputStream(xOutStream);

    // retrieve the relationships from Sequence
    for (sal_Int32 j = 0; j < xRelSeq.getLength(); j++)
    {
        // diagramDataRelTuple[0] => RID,
        // diagramDataRelTuple[1] => Target
        // diagramDataRelTuple[2] => Type
        const cpo::uno::Sequence<cpo::uno::Any>& diagramDataRelTuple = xRelSeq[j];

        OUString sRelId;
        OUString sTarget;
        OUString sType;
        diagramDataRelTuple[0] >>= sRelId;
        sRelId = sRelId.copy(3);
        diagramDataRelTuple[1] >>= sTarget;
        diagramDataRelTuple[2] >>= sType;

        OUString sRelType;
        bool bExtURL = true;
        if (sType == u"slide")
        {
            sRelType = oox::getRelationship(Relationship::SLIDE);
            bExtURL = false;
        }
        else
            sRelType = oox::getRelationship(Relationship::HYPERLINK);

        PropertySet aProps(xOutStream);
        aProps.setAnyProperty(PROP_RelId, cpo::uno::Any(sRelId.toInt32()));
        mpFB->addRelation(xOutStream, sRelType, sTarget, bExtURL);
    }
}

void DrawingML::WriteFromTo(const uno::Reference<css::drawing::XShape>& rXShape, const awt::Size& aPageSize,
                            const FSHelperPtr& pDrawing)
{
    awt::Point aTopLeft = rXShape->getPosition();
    awt::Size aSize = rXShape->getSize();

    SdrObject* pObj = SdrObject::getSdrObjectFromXShape(rXShape);
    if (pObj)
    {
        Degree100 nRotation = pObj->GetRotateAngle();
        if (nRotation)
        {
            sal_Int16 nHalfWidth = aSize.Width / 2;
            sal_Int16 nHalfHeight = aSize.Height / 2;
            // aTopLeft needs correction for rotated customshapes
            if (pObj->GetObjIdentifier() == SdrObjKind::CustomShape)
            {
                // Center of bounding box of the rotated shape
                const auto aSnapRectCenter(pObj->GetSnapRect().Center());
                aTopLeft.X = aSnapRectCenter.X() - nHalfWidth;
                aTopLeft.Y = aSnapRectCenter.Y() - nHalfHeight;
            }

            // MSO changes the anchor positions at these angles and that does an extra 90 degrees
            // rotation on our shapes, so we output it in such position that MSO
            // can draw this shape correctly.
            if ((nRotation >= 4500_deg100 && nRotation < 13500_deg100) || (nRotation >= 22500_deg100 && nRotation < 31500_deg100))
            {
                aTopLeft.X = aTopLeft.X - nHalfHeight + nHalfWidth;
                aTopLeft.Y = aTopLeft.Y - nHalfWidth + nHalfHeight;

                std::swap(aSize.Width, aSize.Height);
            }
        }
    }

    tools::Rectangle aLocation(aTopLeft.X, aTopLeft.Y, aTopLeft.X + aSize.Width, aTopLeft.Y + aSize.Height);
    double nXpos = static_cast<double>(aLocation.TopLeft().getX()) / static_cast<double>(aPageSize.Width);
    double nYpos = static_cast<double>(aLocation.TopLeft().getY()) / static_cast<double>(aPageSize.Height);

    pDrawing->startElement(FSNS(XML_cdr, XML_from));
    pDrawing->startElement(FSNS(XML_cdr, XML_x));
    pDrawing->write(nXpos);
    pDrawing->endElement(FSNS(XML_cdr, XML_x));
    pDrawing->startElement(FSNS(XML_cdr, XML_y));
    pDrawing->write(nYpos);
    pDrawing->endElement(FSNS(XML_cdr, XML_y));
    pDrawing->endElement(FSNS(XML_cdr, XML_from));

    nXpos = static_cast<double>(aLocation.BottomRight().getX()) / static_cast<double>(aPageSize.Width);
    nYpos = static_cast<double>(aLocation.BottomRight().getY()) / static_cast<double>(aPageSize.Height);

    pDrawing->startElement(FSNS(XML_cdr, XML_to));
    pDrawing->startElement(FSNS(XML_cdr, XML_x));
    pDrawing->write(nXpos);
    pDrawing->endElement(FSNS(XML_cdr, XML_x));
    pDrawing->startElement(FSNS(XML_cdr, XML_y));
    pDrawing->write(nYpos);
    pDrawing->endElement(FSNS(XML_cdr, XML_y));
    pDrawing->endElement(FSNS(XML_cdr, XML_to));
}

}

/* vim:set shiftwidth=4 softtabstop=4 expandtab: */
