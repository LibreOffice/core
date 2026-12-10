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

#include <config_wasm_strip.h>

#include <algorithm>
#include <cmath>

#include <oox/drawingml/shape.hxx>
#include <drawingml/customshapeproperties.hxx>
#include <oox/drawingml/theme.hxx>
#include <drawingml/fillproperties.hxx>
#include <drawingml/fontworkhelpers.hxx>
#include <drawingml/graphicproperties.hxx>
#include <drawingml/lineproperties.hxx>
#include <drawingml/presetgeometrynames.hxx>
#include <drawingml/shape3dproperties.hxx>
#include <drawingml/scene3dhelper.hxx>
#include <oox/drawingml/effectproperties.hxx>
#include <oox/drawingml/shapepropertymap.hxx>
#include <drawingml/textbody.hxx>
#include <drawingml/textparagraph.hxx>
#include <drawingml/ThemeOverrideFragmentHandler.hxx>
#include <drawingml/table/tableproperties.hxx>
#include <oox/drawingml/chart/chartconverter.hxx>
#include <oox/drawingml/drawingmltypes.hxx>
#include <drawingml/chart/chartspacefragment.hxx>
#include <drawingml/chart/stylefragment.hxx>
#include <drawingml/chart/stylemodel.hxx>
#include <drawingml/chart/colorsmodel.hxx>
#include <drawingml/chart/chartspacemodel.hxx>
#include <o3tl/safeint.hxx>
#include <o3tl/unit_conversion.hxx>
#include <oox/ppt/pptimport.hxx>
#include <oox/vml/vmldrawing.hxx>
#include <oox/vml/vmlshape.hxx>
#include <oox/vml/vmlshapecontainer.hxx>
#include <oox/core/xmlfilterbase.hxx>
#include <oox/helper/attributelist.hxx>
#include <oox/helper/graphichelper.hxx>
#include <oox/helper/propertyset.hxx>
#include <oox/helper/modelobjecthelper.hxx>
#include <oox/mathml/imexport.hxx>
#include <oox/mathml/importutils.hxx>
#include <oox/token/properties.hxx>
#include <oox/token/tokenmap.hxx>
#include "diagram/datamodel_oox.hxx"
#include <oox/drawingml/diagram/diagramhelper_oox.hxx>

#include <comphelper/classids.hxx>
#include <comphelper/propertysequence.hxx>
#include <comphelper/propertyvalue.hxx>
#include <comphelper/sequence.hxx>
#include <comphelper/diagnose_ex.hxx>
#include <comphelper/sequenceashashmap.hxx>
#include <tools/gen.hxx>
#include <tools/globname.hxx>
#include <tools/mapunit.hxx>
#include <editeng/unoprnms.hxx>
#include <com/sun/star/awt/FontSlant.hpp>
#include <com/sun/star/awt/Size.hpp>
#include <com/sun/star/awt/XBitmap.hpp>
#include <com/sun/star/awt/FontWeight.hpp>
#include <com/sun/star/graphic/XGraphic.hpp>
#include <com/sun/star/container/XNamed.hpp>
#include <com/sun/star/container/XEnumerationAccess.hpp>
#include <com/sun/star/lang/XMultiServiceFactory.hpp>
#include <com/sun/star/xml/dom/XDocument.hpp>
#include <com/sun/star/xml/sax/XFastSAXSerializable.hpp>
#include <com/sun/star/drawing/FillStyle.hpp>
#include <com/sun/star/drawing/HomogenMatrix3.hpp>
#include <com/sun/star/drawing/TextVerticalAdjust.hpp>
#include <com/sun/star/drawing/TextFitToSizeType.hpp>
#include <com/sun/star/drawing/TextHorizontalAdjust.hpp>
#include <com/sun/star/drawing/GraphicExportFilter.hpp>
#include <com/sun/star/drawing/XShapes.hpp>
#include <com/sun/star/drawing/EnhancedCustomShapeAdjustmentValue.hpp>
#include <com/sun/star/drawing/EnhancedCustomShapeParameterType.hpp>
#include <com/sun/star/drawing/EnhancedCustomShapeSegmentCommand.hpp>
#include <com/sun/star/drawing/PolygonFlags.hpp>
#include <com/sun/star/drawing/PolyPolygonBezierCoords.hpp>
#include <com/sun/star/drawing/XEnhancedCustomShapeDefaulter.hpp>
#include <com/sun/star/drawing/EnhancedCustomShapeTextPathMode.hpp>
#include <com/sun/star/drawing/ConnectorType.hpp>
#include <com/sun/star/embed/XEmbeddedObject.hpp>
#include <com/sun/star/text/XText.hpp>
#include <com/sun/star/table/BorderLine2.hpp>
#include <com/sun/star/table/ShadowFormat.hpp>
#include <com/sun/star/chart2/XChartDocument.hpp>
#include <com/sun/star/chart2/XChartStyle.hpp>
#include <com/sun/star/chart2/XChartColorStyle.hpp>
#include <com/sun/star/style/ParagraphAdjust.hpp>
#include <com/sun/star/io/XOutputStream.hpp>
#include <com/sun/star/lang/Locale.hpp>
#include <com/sun/star/i18n/ScriptType.hpp>
#include <com/sun/star/text/WritingMode2.hpp>

#include <basegfx/point/b2dpoint.hxx>
#include <basegfx/polygon/b2dpolygon.hxx>
#include <basegfx/polygon/b2dpolypolygon.hxx>
#include <basegfx/polygon/b2dpolypolygoncutter.hxx>
#include <basegfx/polygon/b2dpolypolygontools.hxx>
#include <basegfx/matrix/b2dhommatrix.hxx>
#include <basegfx/matrix/b2dhommatrixtools.hxx>
#include <basegfx/range/b2drange.hxx>
#include <com/sun/star/document/XActionLockable.hpp>
#include <com/sun/star/chart2/data/XDataReceiver.hpp>
#include <officecfg/Office/Common.hxx>
#include <docmodel/theme/ThemeStyleRef.hxx>
#include <svx/svdobj.hxx>
#include <svx/svdotable.hxx>
#include <svx/svdtrans.hxx>
#include <tools/stream.hxx>
#include <unotools/streamwrap.hxx>
#include <unotools/mediadescriptor.hxx>
#include <vcl/graph.hxx>
#include <vcl/graphicfilter.hxx>
#include <vcl/svapp.hxx>
#include <vcl/wmfexternal.hxx>
#include <sal/log.hxx>
#include <svx/sdtaitm.hxx>
#include <svx/sdtfsitm.hxx>
#include <oox/drawingml/diagram/diagram.hxx>
#include <docmodel/theme/Theme.hxx>
#include <docmodel/uno/UnoTheme.hxx>
#include <docmodel/uno/UnoBlurEffect.hxx>
#include <docmodel/uno/UnoGlowEffect.hxx>
#include <docmodel/uno/UnoInnerShadowEffect.hxx>
#include <docmodel/uno/UnoReflectionEffect.hxx>
#include <docmodel/uno/UnoSoftEdgeEffect.hxx>
#include <i18nlangtag/languagetag.hxx>
#include <i18nlangtag/mslangid.hxx>

using namespace ::oox::core;
using namespace ::com::sun::star;
using namespace ::cpo;
using namespace ::cpo::uno;
using namespace ::com::sun::star::beans;
using namespace ::com::sun::star::frame;
using namespace ::com::sun::star::text;
using namespace ::com::sun::star::drawing;
using namespace ::com::sun::star::style;

namespace oox::drawingml {

Shape::Shape()
: mpLinePropertiesPtr( std::make_shared<LineProperties>() )
, mpShapeRefLinePropPtr( std::make_shared<LineProperties>() )
, mpFillPropertiesPtr( std::make_shared<FillProperties>() )
, mpShapeRefFillPropPtr( std::make_shared<FillProperties>() )
, mpGraphicPropertiesPtr( std::make_shared<GraphicProperties>() )
, mpCustomShapePropertiesPtr( std::make_shared<CustomShapeProperties>() )
, mp3DPropertiesPtr( std::make_shared<Shape3DProperties>() )
, mpEffectPropertiesPtr( std::make_shared<EffectProperties>() )
, mpShapeRefEffectPropPtr( std::make_shared<EffectProperties>() )
, mpMasterTextListStyle( std::make_shared<TextListStyle>() )
, mnSubType( 0 )
, meFrameType( FRAMETYPE_GENERIC )
, mnRotation( 0 )
, mnDiagramRotation( 0 )
, mbFlipH( false )
, mbFlipV( false )
, mbHidden( false )
, mbHiddenMasterShape( false )
, mbLocked( false )
, mbWPGChild(false)
, mbLockedCanvas( false )
, mbWordprocessingCanvas(false)
, mbWps( false )
, mbTextBox( false )
, mbHasLinkedTxbx( false )
, mbHasCustomPrompt( false )
, mpDiagramHelper( nullptr )
{
    setDefaults(/*bDefaultHeight*/true);
}


Shape::Shape( const OUString& rServiceName, bool bDefaultHeight )
: mpLinePropertiesPtr( std::make_shared<LineProperties>() )
, mpShapeRefLinePropPtr( std::make_shared<LineProperties>() )
, mpFillPropertiesPtr( std::make_shared<FillProperties>() )
, mpShapeRefFillPropPtr( std::make_shared<FillProperties>() )
, mpGraphicPropertiesPtr( std::make_shared<GraphicProperties>() )
, mpCustomShapePropertiesPtr( std::make_shared<CustomShapeProperties>() )
, mp3DPropertiesPtr( std::make_shared<Shape3DProperties>() )
, mpEffectPropertiesPtr( std::make_shared<EffectProperties>() )
, mpShapeRefEffectPropPtr( std::make_shared<EffectProperties>() )
, mpMasterTextListStyle( std::make_shared<TextListStyle>() )
, mnSubType( 0 )
, meFrameType( FRAMETYPE_GENERIC )
, mnRotation( 0 )
, mnDiagramRotation( 0 )
, mbFlipH( false )
, mbFlipV( false )
, mbHidden( false )
, mbHiddenMasterShape( false )
, mbLocked( false )
, mbWPGChild(false)
, mbLockedCanvas( false )
, mbWordprocessingCanvas(false)
, mbWps( false )
, mbTextBox( false )
, mbHasLinkedTxbx( false )
, mbHasCustomPrompt( false )
, mpDiagramHelper( nullptr )
{
    msServiceName = rServiceName;
    setDefaults(bDefaultHeight);
}

Shape::Shape( const ShapePtr& pSourceShape )
: mpTextBody(pSourceShape->mpTextBody)
, mpLinePropertiesPtr( pSourceShape->mpLinePropertiesPtr )
, mpShapeRefLinePropPtr( pSourceShape->mpShapeRefLinePropPtr )
, mpFillPropertiesPtr( pSourceShape->mpFillPropertiesPtr )
, mpShapeRefFillPropPtr( pSourceShape->mpShapeRefFillPropPtr )
, mpGraphicPropertiesPtr( pSourceShape->mpGraphicPropertiesPtr )
, mpCustomShapePropertiesPtr( pSourceShape->mpCustomShapePropertiesPtr )
, mpTablePropertiesPtr( pSourceShape->mpTablePropertiesPtr )
, mp3DPropertiesPtr( pSourceShape->mp3DPropertiesPtr )
, mpEffectPropertiesPtr (pSourceShape->mpEffectPropertiesPtr)
, mpShapeRefEffectPropPtr(pSourceShape->mpShapeRefEffectPropPtr)
, maShapeProperties( pSourceShape->maShapeProperties )
, mpMasterTextListStyle( pSourceShape->mpMasterTextListStyle )
, msServiceName( pSourceShape->msServiceName )
, msName( pSourceShape->msName )
, msInternalName( pSourceShape->msInternalName )
, msId( pSourceShape->msId )
, mnSubType( pSourceShape->mnSubType )
, moSubTypeIndex( pSourceShape->moSubTypeIndex )
, mbUnlinkedPlaceholder( pSourceShape->mbUnlinkedPlaceholder )
, mnTablePlaceholderType( pSourceShape->mnTablePlaceholderType )
, maShapeStyleRefs( pSourceShape->maShapeStyleRefs )
, maSize( pSourceShape->maSize )
, maPosition( pSourceShape->maPosition )
, meFrameType( pSourceShape->meFrameType )
, mnRotation( pSourceShape->mnRotation )
, mnDiagramRotation( pSourceShape->mnDiagramRotation )
, mbFlipH( pSourceShape->mbFlipH )
, mbFlipV( pSourceShape->mbFlipV )
, mbHidden( pSourceShape->mbHidden )
, mbHiddenMasterShape( pSourceShape->mbHiddenMasterShape )
, mbLocked( pSourceShape->mbLocked )
, mbWPGChild( pSourceShape->mbWPGChild )
, mbLockedCanvas( pSourceShape->mbLockedCanvas )
, mbWordprocessingCanvas(pSourceShape->mbWordprocessingCanvas)
, mbWps( pSourceShape->mbWps )
, mbTextBox( pSourceShape->mbTextBox )
, mbHasLinkedTxbx(false)
, mbHasCustomPrompt( pSourceShape->mbHasCustomPrompt )
, mnZOrder(pSourceShape->mnZOrder)
, mnZOrderOff(pSourceShape->mnZOrderOff)
, mnDataNodeType(pSourceShape->mnDataNodeType)
, mfAspectRatio(pSourceShape->mfAspectRatio)
, mpDiagramHelper( nullptr )
, msDiagramDataModelID(pSourceShape->msDiagramDataModelID)
{}

Shape::~Shape()
{
    // DiagramHelper should not be set here anymore, see
    // propagateDiagramHelper below (maybe assert..?)
    delete mpDiagramHelper;
}

void Shape::prepareDiagramHelper(
    const std::shared_ptr< SmartArtDiagram >& rDiagramPtr,
    const std::shared_ptr<::oox::drawingml::Theme>& rTheme)
{
    // Prepare Diagram data collecting for this Shape
    if( nullptr == mpDiagramHelper && FRAMETYPE_DIAGRAM == meFrameType )
    {
        mpDiagramHelper = new DiagramHelper_oox(
            rDiagramPtr,
            rTheme);
    }
}

void Shape::propagateDiagramHelper()
{
    // Propagate collected Diagram data to data holder
    if (FRAMETYPE_DIAGRAM == meFrameType && nullptr != mpDiagramHelper)
    {
        if (mxShape)
        {
            mpDiagramHelper->doAnchor(mxShape, maPosition, maSize);
            mpDiagramHelper = nullptr;
        }
    }

    // If propagation failed, delete/cleanup here. Since the DiagramHelper
    // holds a Diagram and that this Shape it is necessary - the destructor
    // will not be called and will be too late
    if (nullptr != mpDiagramHelper)
    {
        delete mpDiagramHelper;
        mpDiagramHelper = nullptr;
    }

    // evtl. make DiagramNodes use FitSize in edit mode
    if (FRAMETYPE_DIAGRAM == meFrameType && mxShape)
    {
        SdrObject* pRootObject(SdrObject::getSdrObjectFromXShape(mxShape));

        if (nullptr != pRootObject)
        {
            DiagramHelper_oox* pHelper(
                dynamic_cast<DiagramHelper_oox*>(pRootObject->getDiagramHelper().get()));

            if (nullptr != pHelper)
                pHelper->applyTextFitToSizeToDiagramNodes(mxShape, /*bKeepFontScale*/true);
        }
    }
}

void Shape::migrateDiagramHelperToNewShape(const ShapePtr& pTarget)
{
    if(!mpDiagramHelper)
    {
        return;
    }

    if(!pTarget)
    {
        // no migrate target, but cleanup helper
        delete mpDiagramHelper;
        mpDiagramHelper = nullptr;
        return;
    }

    if(pTarget->mpDiagramHelper)
    {
        // this should no happen, but if there is already a helper, clean it up
        delete pTarget->mpDiagramHelper;
        pTarget->mpDiagramHelper = nullptr;
    }

    // exchange and reset to nullptr
    pTarget->mpDiagramHelper = mpDiagramHelper;
    mpDiagramHelper = nullptr;
}

table::TablePropertiesPtr const & Shape::getTableProperties()
{
    if ( !mpTablePropertiesPtr )
        mpTablePropertiesPtr = std::make_shared<table::TableProperties>();
    return mpTablePropertiesPtr;
}

void Shape::setNonVisualProperties( const AttributeList& rAttribs )
{
    // A shape that already carries an identifier keeps the one it has.
    if (msId.isEmpty())
        msId = rAttribs.getStringDefaulted(XML_id);

    mbHidden = rAttribs.getBool(XML_hidden, false);
    msName = rAttribs.getStringDefaulted(XML_name);
    msDescription = rAttribs.getStringDefaulted(XML_descr);
    msTitle = rAttribs.getStringDefaulted(XML_title);
}

void Shape::setDefaults(bool bHeight)
{
    maDefaultShapeProperties.setProperty(PROP_TextAutoGrowHeight, false);
    maDefaultShapeProperties.setProperty(PROP_TextWordWrap, true);
    maDefaultShapeProperties.setProperty(PROP_TextLeftDistance, static_cast< sal_Int32 >( 250 ));
    maDefaultShapeProperties.setProperty(PROP_TextUpperDistance, static_cast< sal_Int32 >( 125 ));
    maDefaultShapeProperties.setProperty(PROP_TextRightDistance, static_cast< sal_Int32 >( 250 ));
    maDefaultShapeProperties.setProperty(PROP_TextLowerDistance, static_cast< sal_Int32 >( 125 ));
    if (bHeight)
        maDefaultShapeProperties.setProperty(PROP_CharHeight, static_cast< float >( 18.0 ));
    maDefaultShapeProperties.setProperty(PROP_TextVerticalAdjust, TextVerticalAdjust_TOP);
    maDefaultShapeProperties.setProperty(PROP_ParaAdjust,
                                         static_cast<sal_Int16>(ParagraphAdjust_LEFT));
}

::oox::vml::OleObjectInfo& Shape::setOleObjectType()
{
    OSL_ENSURE( meFrameType == FRAMETYPE_GENERIC, "Shape::setOleObjectType - multiple frame types" );
    meFrameType = FRAMETYPE_OLEOBJECT;
    mxOleObjectInfo = std::make_shared<::oox::vml::OleObjectInfo>( true );
    return *mxOleObjectInfo;
}

ChartShapeInfo& Shape::setChartType( bool bEmbedShapes )
{
    OSL_ENSURE( meFrameType == FRAMETYPE_GENERIC, "Shape::setChartType - multiple frame types" );
    meFrameType = FRAMETYPE_CHART;
    if (mbWps)
        msServiceName = u"com.sun.star.drawing.temporaryForXMLImportOLE2Shape"_ustr;
    else
        msServiceName = u"com.sun.star.drawing.OLE2Shape"_ustr;
    mxChartShapeInfo = std::make_shared<ChartShapeInfo>( bEmbedShapes );
    return *mxChartShapeInfo;
}

void Shape::setDiagramType()
{
    OSL_ENSURE( meFrameType == FRAMETYPE_GENERIC, "Shape::setDiagramType - multiple frame types" );
    meFrameType = FRAMETYPE_DIAGRAM;
    msServiceName = u"com.sun.star.drawing.GroupShape"_ustr;
    mnSubType = 0;
}

void Shape::setTableType()
{
    OSL_ENSURE( meFrameType == FRAMETYPE_GENERIC, "Shape::setTableType - multiple frame types" );
    meFrameType = FRAMETYPE_TABLE;
    msServiceName = u"com.sun.star.drawing.TableShape"_ustr;
    // The kind of placeholder the frame states moves to a field of its own, and the shape goes
    // on as an ordinary table.
    mnTablePlaceholderType = mnSubType;
    mnSubType = 0;
}

const ShapeStyleRef* Shape::getShapeStyleRef( sal_Int32 nRefType ) const
{
    ShapeStyleRefMap::const_iterator aIt = maShapeStyleRefs.find( nRefType );
    return (aIt == maShapeStyleRefs.end()) ? nullptr : &aIt->second;
}

void Shape::addShape(
        ::oox::core::XmlFilterBase& rFilterBase,
        const Theme* pTheme,
        const Reference< XShapes >& rxShapes,
        const basegfx::B2DHomMatrix& aTransformation,
        const FillProperties& rShapeOrParentShapeFillProps,
        ShapeIdMap* pShapeMap,
        const oox::drawingml::ShapePtr& pParentGroupShape)
{
    SAL_INFO("oox.drawingml", "Shape::addShape: id='" << msId << "'");

    try
    {
        OUString sServiceName( msServiceName );
        if( !sServiceName.isEmpty() )
        {
            basegfx::B2DHomMatrix aMatrix( aTransformation );
            Reference< XShape > xShape( createAndInsert( rFilterBase, sServiceName, pTheme, rxShapes, false, nullptr, aMatrix, rShapeOrParentShapeFillProps, pParentGroupShape) );

            if( pShapeMap && !msId.isEmpty() )
            {
                (*pShapeMap)[ msId ] = shared_from_this();
            }

            // if this is a group shape, we have to add also each child shape
            Reference< XShapes > xShapes( xShape, UNO_QUERY );
            if ( xShapes.is() )
                addChildren( rFilterBase, *this, pTheme, xShapes, pShapeMap, aMatrix );
            // A Diagram layout node that draws a shape of its own may hold layout nodes below
            // it, the text of a callout below the callout's hidden frame; the children hang off
            // a shape that is no group, and are made beside it, in the group it stands in, with
            // that group's transformation and each moved by this shape's place, which their
            // places are relative to. The shape's own transformation would scale them to its
            // size and turn them as it is turned. A child the layout gave no size, the text of
            // a connector whose text the connector itself carries, makes no shape.
            else if (!maChildren.empty() && !msInternalName.isEmpty())
            {
                for (auto const& child : maChildren)
                {
                    if (child->getSize().Width <= 0 || child->getSize().Height <= 0)
                        continue;
                    const awt::Point aHeld(child->getPosition());
                    child->setPosition(awt::Point(aHeld.X + maPosition.X, aHeld.Y + maPosition.Y));
                    child->setMasterTextListStyle( mpMasterTextListStyle );
                    child->addShape( rFilterBase, pTheme, rxShapes, aTransformation, rShapeOrParentShapeFillProps, pShapeMap, pParentGroupShape );
                    child->setPosition(aHeld);
                }
            }

            if (mbWordprocessingCanvas && !mbWPGChild && !getChildren().empty())
            {
                // This is a drawing canvas. In case the canvas has no fill and no stroke, Word does
                // not render shadow or glow, even if it is set for the canvas. Thus we disable shadow
                // and glow in this case for the ersatz background shape of the drawing canvas.
                try
                {
                    oox::drawingml::ShapePtr pBgShape = getChildren().front();
                    const Reference<css::drawing::XShape>& xBgShape = pBgShape->getXShape();
                    drawing::FillStyle eFillStyle = drawing::FillStyle_NONE;
                    xBgShape->getPropertyValue(u"FillStyle"_ustr) >>= eFillStyle;
                    drawing::LineStyle eLineStyle = drawing::LineStyle_NONE;
                    xBgShape->getPropertyValue(u"LineStyle"_ustr) >>= eLineStyle;
                    if (eFillStyle == drawing::FillStyle_NONE
                        && eLineStyle == drawing::LineStyle_NONE)
                    {
                        xBgShape->setPropertyValue(UNO_NAME_SHADOW, cpo::uno::Any(false));
                        xBgShape->setPropertyValue(u"GlowEffectRadius"_ustr, cpo::uno::Any(sal_Int32(0)));
                    }
                }
                catch (const cpo::uno::Exception&)
                {
                    TOOLS_WARN_EXCEPTION("oox.drawingml", "Shape::addShape mbWordprocessingCanvas");
                }
            }

            if (isWPGChild() && xShape)
            {
                // This is a wps shape and it is the child of the WPG, now copy the
                // the text body properties to the xshape.

                if (getTextBody())
                {
                    xShape->setPropertyValue(
                        UNO_NAME_TEXT_VERTADJUST,
                        cpo::uno::Any(getTextBody()->getTextProperties().meVA));

                    xShape->setPropertyValue(
                        UNO_NAME_TEXT_LEFTDIST,
                        cpo::uno::Any(getTextBody()->getTextProperties().moInsets[0].has_value()
                                     ? *getTextBody()->getTextProperties().moInsets[0]
                                     : 0));
                    xShape->setPropertyValue(
                        UNO_NAME_TEXT_UPPERDIST,
                        cpo::uno::Any(getTextBody()->getTextProperties().moInsets[1].has_value()
                                     ? *getTextBody()->getTextProperties().moInsets[1]
                                     : 0));
                    xShape->setPropertyValue(
                        UNO_NAME_TEXT_RIGHTDIST,
                        cpo::uno::Any(getTextBody()->getTextProperties().moInsets[2].has_value()
                                     ? *getTextBody()->getTextProperties().moInsets[2]
                                     : 0));
                    xShape->setPropertyValue(
                        UNO_NAME_TEXT_LOWERDIST,
                        cpo::uno::Any(getTextBody()->getTextProperties().moInsets[3].has_value()
                                     ? *getTextBody()->getTextProperties().moInsets[3]
                                     : 0));
                }

                // tdf#145147 Set the Hyperlink property to the child wps shape.
                if (getShapeProperties().hasProperty(PROP_URL)) try
                {
                    cpo::uno::Any aAny = getShapeProperties().getProperty(PROP_URL);
                    OUString sUrl = aAny.get<OUString>();
                    if (!sUrl.isEmpty())
                        xShape->setPropertyValue(UNO_NAME_HYPERLINK, aAny);
                }
                catch (const cpo::uno::Exception&)
                {
                }
            }

            if( meFrameType == FRAMETYPE_DIAGRAM )
            {
                // set DiagramHelper at SdrObjGroup
                propagateDiagramHelper();

                // SmartArtToShapes == true means to get the Group while false did
                // convert that content to a GraphicObject containing a metafile,
                // and false is the default.
                // When we have AdvancedDiagramFeatures this destroys part of the model
                // that is in that group hosting the diagram and it's hierarchy.
                // At the same time there are UnitTests that use false, but still do want
                // to export the unchanged diagram, so it is not possible to just
                // delete the DiagramHelper_svx again, that would also make the
                // original data DomTrees vanish.
                // I think best solution is to not convert to graphic object at
                // all when AdvancedDiagramFeatures are active, that just makes
                // no longer sense when we want to be able to do more with the
                // diagram - and is also already deactivated for Draw/Ipress
                if (!SdrObject::useAdvancedDiagramFeatures())
                {
                    // Check if this is the PPTX import, so far converting SmartArt to a non-editable
                    // metafile is only implemented for DOCX.
                    bool bPowerPoint = dynamic_cast<oox::ppt::PowerPointImport*>(&rFilterBase) != nullptr;

                    if (!officecfg::Office::Common::Filter::Microsoft::Import::SmartArtToShapes::get() && !bPowerPoint)
                        convertSmartArtToMetafile( rFilterBase );
                }

                rFilterBase.setDiagramFontHeights(nullptr);
            }

            std::shared_ptr<NamedShapePairs> pNamedShapePairs = rFilterBase.getDiagramFontHeights();
            if (xShape.is() && pNamedShapePairs)
            {
                auto itPairs = pNamedShapePairs->find(getInternalName());
                if (itPairs != pNamedShapePairs->end())
                {
                    auto it = itPairs->second.find(shared_from_this());
                    if (it != itPairs->second.end())
                    {
                        // Our drawingml::Shape is in the list of an internal name, remember the now
                        // inserted XShape.
                        it->second = std::move(xShape);
                    }
                }
            }
        }
    }
    catch( const Exception& )
    {
        TOOLS_WARN_EXCEPTION( "oox.drawingml", "Shape::addShape" );
    }
}

void Shape::setLockedCanvas(bool bLockedCanvas)
{
    mbLockedCanvas = bLockedCanvas;
}

void Shape::setWordprocessingCanvas(bool bWordprocessingCanvas)
{
    mbWordprocessingCanvas = bWordprocessingCanvas;
}

void Shape::setWPGChild(bool bWPG)
{
    mbWPGChild = bWPG;
}

void Shape::setWps(bool bWps)
{
    mbWps = bWps;
}

void Shape::setTextBox(bool bTextBox)
{
    mbTextBox = bTextBox;
}

void Shape::applyShapeReference(const Shape& rReferencedShape, ReferencedShapeText eText)
{
    SAL_INFO("oox.drawingml", "Shape::applyShapeReference: apply '" << rReferencedShape.msId << "' to '" << msId << "'");

    if ( !rReferencedShape.mpTextBody || eText == ReferencedShapeText::Nothing )
        mpTextBody.reset();
    else if ( eText == ReferencedShapeText::All )
        mpTextBody = std::make_shared<TextBody>( *rReferencedShape.mpTextBody );
    else
        // This constructor takes the text properties and the list style, and leaves the paragraphs
        // behind. Sharing the pointer instead would hand those over as well, and dropping the body
        // altogether costs the inherited properties, which a placeholder needs to be laid out.
        mpTextBody = std::make_shared<TextBody>( rReferencedShape.mpTextBody );
    maShapeProperties = rReferencedShape.maShapeProperties;
    mpShapeRefLinePropPtr = std::make_shared<LineProperties>( rReferencedShape.getActualLineProperties(nullptr) );
    mpShapeRefFillPropPtr = std::make_shared<FillProperties>( rReferencedShape.getActualFillProperties(nullptr, nullptr) );
    mpCustomShapePropertiesPtr = std::make_shared<CustomShapeProperties>( *rReferencedShape.mpCustomShapePropertiesPtr );
    mpTablePropertiesPtr = rReferencedShape.mpTablePropertiesPtr ? std::make_shared<table::TableProperties>( *rReferencedShape.mpTablePropertiesPtr ) : nullptr;
    mpShapeRefEffectPropPtr = std::make_shared<EffectProperties>( rReferencedShape.getActualEffectProperties(nullptr) );
    mpMasterTextListStyle = std::make_shared<TextListStyle>( *rReferencedShape.mpMasterTextListStyle );
    maSize = rReferencedShape.maSize;
    maPosition = rReferencedShape.maPosition;
    mnRotation = rReferencedShape.mnRotation;
    mbFlipH = rReferencedShape.mbFlipH;
    mbFlipV = rReferencedShape.mbFlipV;
    mbHidden = rReferencedShape.mbHidden;
    mbLocked = rReferencedShape.mbLocked;
}

namespace {

/** The name a chart gives a colour, paired with the slot of the theme the name stands for while
    the chart says nothing else about it. */
constexpr std::pair<sal_Int32, sal_Int32> constColorMapNames[] = {
    { XML_bg1, XML_lt1 },         { XML_tx1, XML_dk1 },         { XML_bg2, XML_lt2 },
    { XML_tx2, XML_dk2 },         { XML_accent1, XML_accent1 }, { XML_accent2, XML_accent2 },
    { XML_accent3, XML_accent3 }, { XML_accent4, XML_accent4 }, { XML_accent5, XML_accent5 },
    { XML_accent6, XML_accent6 }, { XML_hlink, XML_hlink },     { XML_folHlink, XML_folHlink }
};

/** Writes a colour map down as the name of each colour beside the name of the slot it stands
    for. */
Sequence<PropertyValue> lcl_colorMapToProperties(ClrMap& rColorMap)
{
    Sequence<PropertyValue> aProperties(std::size(constColorMapNames));
    PropertyValue* pProperty = aProperties.getArray();
    for (const auto& rName : constColorMapNames)
    {
        sal_Int32 nSlot = rName.first;
        if (!rColorMap.getColorMap(nSlot))
            nSlot = rName.second;
        pProperty->Name = TokenMap::getUnicodeTokenName(rName.first);
        pProperty->Value <<= TokenMap::getUnicodeTokenName(nSlot);
        ++pProperty;
    }
    return aProperties;
}

struct ActionLockGuard
{
    explicit ActionLockGuard(Reference<drawing::XShape> const& xShape)
        : m_xLockable(xShape, UNO_QUERY)
    {
        if (m_xLockable.is()) {
            m_xLockable->addActionLock();
        }
    }
    ~ActionLockGuard()
    {
        if (m_xLockable.is()) {
            m_xLockable->removeActionLock();
        }
    }
private:
    Reference<document::XActionLockable> m_xLockable;
};

/// The outer shadow among the effects, or null when they have none.
EffectPropertiesPtr lcl_getOuterShadow(const EffectProperties& rEffects)
{
    for (auto const& pEffect : rEffects.m_Effects)
    {
        if (pEffect->msName == "outerShdw")
        {
            auto pShadow = std::make_shared<EffectProperties>();
            pShadow->maShadow.assignUsed(rEffects.maShadow);
            pShadow->maEffects.moOuterShadow = rEffects.maEffects.moOuterShadow;
            pShadow->m_Effects.push_back(std::make_unique<Effect>(*pEffect));
            return pShadow;
        }
    }
    return nullptr;
}

/// Whether the shadow is scaled or skewed, so its size differs from the shape that casts it.
bool lcl_isScaledOrSkewed(const Effect& rShadow)
{
    auto differs = [&rShadow](const OUString& rName, sal_Int32 nDefault) {
        auto it = rShadow.maAttribs.find(rName);
        sal_Int32 nValue = nDefault;
        return it != rShadow.maAttribs.end() && (it->second >>= nValue) && nValue != nDefault;
    };
    return differs(u"sx"_ustr, 100000) || differs(u"sy"_ustr, 100000) || differs(u"kx"_ustr, 0)
           || differs(u"ky"_ustr, 0);
}

}

// for group shapes, the following method is also adding each child
void Shape::addChildren(
        XmlFilterBase& rFilterBase,
        Shape& rMaster,
        const Theme* pTheme,
        const Reference< XShapes >& rxShapes,
        ShapeIdMap* pShapeMap,
        const basegfx::B2DHomMatrix& aTransformation )
{
    // A group shape takes no properties, so the shadow set on a group goes to each shape in it.
    // A group inside the group passes the shadow on to its own shapes, unless it has a shadow of
    // its own, which then replaces the outer one. A scaled or skewed shadow takes its size and
    // position from the bounds of the whole group, so a copy on each shape would be wrong.
    EffectPropertiesPtr pGroupShadow
        = lcl_getOuterShadow(rMaster.getActualEffectProperties(pTheme));
    if (pGroupShadow && lcl_isScaledOrSkewed(*pGroupShadow->m_Effects.front()))
        pGroupShadow = nullptr;
    // The shadow of a group follows the outline of the whole group. A shape that lies within an
    // opaque rectangle drawn before it in the group adds nothing to that outline, so it casts no
    // shadow, and neither do the shapes of a group that lies within one.
    std::vector<basegfx::B2DRange> aOpaqueRectangles;
    for (auto const& child : rMaster.maChildren)
    {
        if (!pGroupShadow)
        {
            child->mpGroupShadowPtr = nullptr;
        }
        else
        {
            basegfx::B2DRange aBounds(child->maPosition.X, child->maPosition.Y,
                                      child->maPosition.X + child->maSize.Width,
                                      child->maPosition.Y + child->maSize.Height);
            if (child->mnRotation != 0)
                aBounds.transform(basegfx::utils::createRotateAroundPoint(
                    aBounds.getCenter(), basegfx::deg2rad<60000>(child->mnRotation)));

            const bool bCovered = std::any_of(
                aOpaqueRectangles.begin(), aOpaqueRectangles.end(),
                [&aBounds](const basegfx::B2DRange& rOpaque) { return rOpaque.isInside(aBounds); });
            child->mpGroupShadowPtr = bCovered ? nullptr : pGroupShadow;

            // A rectangle turned by a multiple of 90 degrees covers exactly its bounds. A fill
            // color from the theme takes its transparency from the color of the fill reference.
            const FillProperties aFill
                = child->getActualFillProperties(pTheme, &getFillProperties());
            const ShapeStyleRef* pFillRef = child->getShapeStyleRef(XML_fillRef);
            const bool bOpaqueColor
                = aFill.maFillColor.isUsed() && !aFill.maFillColor.hasTransparency()
                  && (!aFill.maFillColor.isPlaceHolder() || !pFillRef
                      || !pFillRef->maPhClr.hasTransparency());
            if (!child->mbHidden && child->mnRotation % (90 * 60000) == 0
                && child->mpCustomShapePropertiesPtr
                && child->mpCustomShapePropertiesPtr->getShapePresetType() == XML_rect
                && aFill.moFillType.value_or(XML_noFill) == XML_solidFill && bOpaqueColor)
                aOpaqueRectangles.push_back(aBounds);
        }
        child->setMasterTextListStyle( mpMasterTextListStyle );
        child->addShape( rFilterBase, pTheme, rxShapes, aTransformation, getFillProperties(), pShapeMap, rMaster.shared_from_this());
    }
}

static SdrTextHorzAdjust lcl_convertAdjust( ParagraphAdjust eAdjust )
{
    if (eAdjust == ParagraphAdjust_LEFT)
        return SDRTEXTHORZADJUST_LEFT;
    else if (eAdjust == ParagraphAdjust_RIGHT)
        return SDRTEXTHORZADJUST_RIGHT;
    else if (eAdjust == ParagraphAdjust_CENTER)
        return SDRTEXTHORZADJUST_CENTER;
    else if (eAdjust == ParagraphAdjust_BLOCK || eAdjust == ParagraphAdjust_STRETCH)
        return SDRTEXTHORZADJUST_BLOCK;
    return SDRTEXTHORZADJUST_LEFT;
}

static TextHorizontalAdjust lcl_convertTextAdjust(ParagraphAdjust eAdjust)
{
    if (eAdjust == ParagraphAdjust_LEFT)
        return drawing::TextHorizontalAdjust_LEFT;
    else if (eAdjust == ParagraphAdjust_RIGHT)
        return drawing::TextHorizontalAdjust_RIGHT;
    else
        return drawing::TextHorizontalAdjust_BLOCK;
}

// LO does not interpret properties in styles belonging to the text content of a FontWork shape,
// but only those in the shape style. This method copies properties from the text content styles to
// the shape style.
static void lcl_copyCharPropsToShape(const uno::Reference<drawing::XShape>& xShape,
                                     const TextBodyPtr& pTextBody,
                                     const ::oox::core::XmlFilterBase& rFilter)
{
    if (!xShape.is() || !pTextBody)
        return;

    // Content stretches or scales to given width and height, thus disable autogrow.
    xShape->setPropertyValue(UNO_NAME_TEXT_AUTOGROWHEIGHT, cpo::uno::Any(false));
    xShape->setPropertyValue(UNO_NAME_TEXT_AUTOGROWWIDTH, cpo::uno::Any(false));

    // LibreOffice is not able (as of Nov 2022) to use different styles for the paragraphs or
    // characters in FontWork, since that was not allowed in old binary WordArt. We use the
    // properties of the first non empty paragraph for now.
    const TextParagraphVector& rParagraphs = pTextBody->getParagraphs();
    auto aParaIt = std::find_if_not(rParagraphs.cbegin(), rParagraphs.cend(),
                                    [](const std::shared_ptr<TextParagraph> pParagraph) {
                                        return pParagraph->getRuns().empty();
                                    });
    if (aParaIt != rParagraphs.cend())
    {
        const std::shared_ptr<TextParagraph>& pParagraph = *aParaIt;
        const TextRunVector& rRuns = pParagraph->getRuns();
        auto aRunIt = std::find_if_not(rRuns.cbegin(), rRuns.cend(),
                                       [](const std::shared_ptr<TextRun> pRun)
                                       {
                                           return pRun->getText().isEmpty()
                                                  || pRun->getText() == " "
                                                  || pRun->getText().toChar() == 0xA0; // NBSP
                                       });
        if (aRunIt != rRuns.cend())
        {
            const std::shared_ptr<TextRun>& pRun = *aRunIt;
            TextCharacterProperties& rCharProps = pRun->getTextCharacterProperties();

            // set language
            if (rCharProps.moLang.has_value() && !rCharProps.moLang.value().isEmpty())
            {
                LanguageTag aTag(rCharProps.moLang.value());
                const css::lang::Locale& aLocale(aTag.getLocale(false));
                switch (MsLangId::getScriptType(aTag.getLanguageType()))
                {
                    case css::i18n::ScriptType::LATIN:
                        xShape->setPropertyValue(u"CharLocale"_ustr, cpo::uno::Any(aLocale));
                        break;
                    case css::i18n::ScriptType::ASIAN:
                        xShape->setPropertyValue(u"CharLocaleAsian"_ustr, cpo::uno::Any(aLocale));
                        break;
                    case css::i18n::ScriptType::COMPLEX:
                        xShape->setPropertyValue(u"CharLocaleComplex"_ustr, cpo::uno::Any(aLocale));
                        break;
                    default:;
                }
            }

            // Font Weight, Posture, Height
            if (rCharProps.moBold.has_value() && rCharProps.moBold.value())
            {
                xShape->setPropertyValue(UNO_NAME_CHAR_WEIGHT, cpo::uno::Any(css::awt::FontWeight::BOLD));
            }
            if (rCharProps.moItalic.has_value() && rCharProps.moItalic.value())
            {
                xShape->setPropertyValue(UNO_NAME_CHAR_POSTURE,
                                       cpo::uno::Any(css::awt::FontSlant::FontSlant_ITALIC));
            }
            if (rCharProps.moHeight.has_value())
            {
                sal_Int32 nHeight = rCharProps.moHeight.value() / 100;
                xShape->setPropertyValue(UNO_NAME_CHAR_HEIGHT, cpo::uno::Any(nHeight));
            }
            if (rCharProps.moSpacing.has_value())
            {
                sal_Int16 nKerning
                    = static_cast<sal_Int16>(GetTextSpacingPoint(rCharProps.moSpacing.value()));
                xShape->setPropertyValue(u"CharKerning"_ustr, cpo::uno::Any(nKerning));
            }

            // Put theme fonts into shape properties
            OUString sFontName;
            sal_Int16 nFontPitch = 0;
            sal_Int16 nFontFamily = 0;
            bool bRet(false);
            if (const Theme* pTheme = rFilter.getCurrentTheme())
            {
                // minor Latin
                if (const TextFont* pFont = pTheme->resolveFont(u"+mn-lt"))
                {
                    bRet = pFont->getFontData(sFontName, nFontPitch, nFontFamily, nullptr, rFilter);
                    if (bRet)
                    {
                        xShape->setPropertyValue(u"CharFontName"_ustr, cpo::uno::Any(sFontName));
                        xShape->setPropertyValue(u"CharFontPitch"_ustr, cpo::uno::Any(nFontPitch));
                        xShape->setPropertyValue(u"CharFontFamily"_ustr, cpo::uno::Any(nFontFamily));
                    }
                }
                // minor Asian
                if (const TextFont* pFont = pTheme->resolveFont(u"+mn-ea"))
                {
                    bRet = pFont->getFontData(sFontName, nFontPitch, nFontFamily, nullptr, rFilter);
                    if (bRet)
                    {
                        xShape->setPropertyValue(u"CharFontNameAsian"_ustr, cpo::uno::Any(sFontName));
                        xShape->setPropertyValue(u"CharFontPitchAsian"_ustr, cpo::uno::Any(nFontPitch));
                        xShape->setPropertyValue(u"CharFontFamilyAsian"_ustr, cpo::uno::Any(nFontFamily));
                    }
                }
                // minor Complex
                if (const TextFont* pFont = pTheme->resolveFont(u"+mn-cs"))
                {
                    bRet = pFont->getFontData(sFontName, nFontPitch, nFontFamily, nullptr, rFilter);
                    if (bRet)
                    {
                        xShape->setPropertyValue(u"CharFontNameComplex"_ustr, cpo::uno::Any(sFontName));
                        xShape->setPropertyValue(u"CharFontPitchComplex"_ustr, cpo::uno::Any(nFontPitch));
                        xShape->setPropertyValue(u"CharFontFamilyComplex"_ustr, cpo::uno::Any(nFontFamily));
                    }
                }
            }

            // Replace theme fonts with formatting at run if any. ToDo: Inspect paragraph too?
            // Latin
            bRet = rCharProps.maLatinFont.getFontData(sFontName, nFontPitch, nFontFamily, nullptr, rFilter);
            if (!bRet)
                // In case there is no direct font, try to look it up as a theme reference.
                bRet = rCharProps.maLatinThemeFont.getFontData(sFontName, nFontPitch, nFontFamily, nullptr,
                                                               rFilter);

            if (bRet)
            {
                xShape->setPropertyValue(u"CharFontName"_ustr, cpo::uno::Any(sFontName));
                xShape->setPropertyValue(u"CharFontPitch"_ustr, cpo::uno::Any(nFontPitch));
                xShape->setPropertyValue(u"CharFontFamily"_ustr, cpo::uno::Any(nFontFamily));
            }
            // Asian
            bRet = rCharProps.maAsianFont.getFontData(sFontName, nFontPitch, nFontFamily, nullptr, rFilter);
            if (!bRet)
                // In case there is no direct font, try to look it up as a theme reference.
                bRet = rCharProps.maAsianThemeFont.getFontData(sFontName, nFontPitch, nFontFamily, nullptr,
                                                               rFilter);
            if (bRet)
            {
                xShape->setPropertyValue(u"CharFontNameAsian"_ustr, cpo::uno::Any(sFontName));
                xShape->setPropertyValue(u"CharFontPitchAsian"_ustr, cpo::uno::Any(nFontPitch));
                xShape->setPropertyValue(u"CharFontFamilyAsian"_ustr, cpo::uno::Any(nFontFamily));
            }
            // Complex
            bRet
                = rCharProps.maComplexFont.getFontData(sFontName, nFontPitch, nFontFamily, nullptr, rFilter);
            if (!bRet)
                // In case there is no direct font, try to look it up as a theme reference.
                bRet = rCharProps.maComplexThemeFont.getFontData(sFontName, nFontPitch, nFontFamily, nullptr,
                                                                 rFilter);
            if (bRet)
            {
                xShape->setPropertyValue(u"CharFontNameComplex"_ustr, cpo::uno::Any(sFontName));
                xShape->setPropertyValue(u"CharFontPitchComplex"_ustr, cpo::uno::Any(nFontPitch));
                xShape->setPropertyValue(u"CharFontFamilyComplex"_ustr, cpo::uno::Any(nFontFamily));
            }

            // LO uses shape properties, MS Office character properties. Copy them from char to shape.
            // Outline
            if (rCharProps.moTextOutlineProperties.has_value())
            {
                oox::drawingml::ShapePropertyMap aStrokeShapeProps(rFilter.getModelObjectHelper());
                rCharProps.moTextOutlineProperties.value().pushToPropMap(
                    aStrokeShapeProps, rFilter.getGraphicHelper());
                for (const auto& rProp : aStrokeShapeProps.makePropertyValueSequence())
                {
                    xShape->setPropertyValue(rProp.Name, rProp.Value);
                }
            }
            else
            {
                xShape->setPropertyValue(UNO_NAME_LINESTYLE, cpo::uno::Any(drawing::LineStyle_NONE));
            }

            // Fill
            // ToDo: Replace flip and rotate constants in parameters with actual values.
            // tdf#155327 If color is not explicitly set, MS Office uses scheme color 'tx1'.
            oox::drawingml::ShapePropertyMap aFillShapeProps(rFilter.getModelObjectHelper());
            if (!rCharProps.maFillProperties.moFillType.has_value())
                rCharProps.maFillProperties.moFillType = XML_solidFill;
            if (!rCharProps.maFillProperties.maFillColor.isUsed())
                rCharProps.maFillProperties.maFillColor.setSchemeClr(XML_tx1);
            rCharProps.maFillProperties.pushToPropMap(aFillShapeProps, rFilter.getGraphicHelper(),
                                                      /*nShapeRotation*/ 0,
                                                      /*nPhClr*/ API_RGB_TRANSPARENT,
                                                      /*aShapeSize*/ css::awt::Size(0, 0),
                                                      /*nPhClrTheme*/ -1,
                                                      /*bFlipH*/ false, /*bFlipV*/ false,
                                                      /*bIsCustomShape*/ true);
            for (const auto& rProp : aFillShapeProps.makePropertyValueSequence())
            {
                xShape->setPropertyValue(rProp.Name, rProp.Value);
            }

            // The glow and the shadow of the run, which the export puts on every run of a Fontwork,
            // are effects of the shape in the engine.
            const EffectProperties& rRunEffects = rCharProps.getEffectProperties();
            if (rRunEffects.maGlow.moGlowRad.has_value())
            {
                xShape->setPropertyValue(u"GlowEffectRadius"_ustr,
                                       Any(convertEmuToHmm(rRunEffects.maGlow.moGlowRad.value())));
                xShape->setPropertyValue(u"GlowEffectColor"_ustr,
                                       Any(rRunEffects.maGlow.moGlowColor.getColor(rFilter.getGraphicHelper())));
                xShape->setPropertyValue(u"GlowEffectTransparency"_ustr,
                                       Any(rRunEffects.maGlow.moGlowColor.getTransparency()));
            }
            if (rRunEffects.maShadow.moShadowDist.has_value())
            {
                oox::drawingml::ShapePropertyMap aShadowProps(rFilter.getModelObjectHelper());
                rRunEffects.pushToPropMap(aShadowProps, rFilter.getGraphicHelper());
                for (const beans::PropertyValue& rProp : aShadowProps.makePropertyValueSequence())
                    xShape->setPropertyValue(rProp.Name, rProp.Value);
            }
        }

        // LO does not evaluate paragraph alignment in text path mode. Use text area anchor instead.
        {
            ParagraphAdjust eAdjust = ParagraphAdjust_LEFT;
            if (pParagraph->getProperties().getParaAdjust())
                eAdjust = *pParagraph->getProperties().getParaAdjust();
            xShape->setPropertyValue(u"ParaAdjust"_ustr, cpo::uno::Any(eAdjust));
            SdrObject* pShape = SdrObject::getSdrObjectFromXShape(xShape);
            assert(pShape);
            SdrTextHorzAdjust eHorzAdjust = lcl_convertAdjust(eAdjust);
            pShape->SetMergedItem(SdrTextHorzAdjustItem(eHorzAdjust));
            // distributed text is the stretched Fontwork alignment: justified and fitted
            if (eAdjust == ParagraphAdjust_STRETCH)
                pShape->SetMergedItem(SdrTextFitToSizeTypeItem(drawing::TextFitToSizeType_ALLLINES));
        }
    }

    // Vertical adjustment is only meaningful for OOXML WordArt shapes of 'Follow Path' kinds. We set
    // it so, that text position is approximately same as in MS Office.
    const OUString sMSPresetType = pTextBody->getTextProperties().msPrst;
    const OUString sFontworkType = PresetGeometryTypeNames::GetFontworkType(sMSPresetType);
    SdrObject* pShape = SdrObject::getSdrObjectFromXShape(xShape);
    assert(pShape);
    if (sFontworkType == "fontwork-arch-up-curve" || sFontworkType == "fontwork-circle-curve")
        pShape->SetMergedItem(SdrTextVertAdjustItem(SdrTextVertAdjust::SDRTEXTVERTADJUST_BOTTOM));
    else if (sFontworkType == "fontwork-arch-down-curve")
        pShape->SetMergedItem(SdrTextVertAdjustItem(SdrTextVertAdjust::SDRTEXTVERTADJUST_TOP));
    else
        pShape->SetMergedItem(SdrTextVertAdjustItem(SdrTextVertAdjust::SDRTEXTVERTADJUST_CENTER));
}

// Some helper methods for createAndInsert
namespace
{
// mirrors aTransformation at its center axis
// only valid if neither rotation or shear included
void lcl_mirrorAtCenter(basegfx::B2DHomMatrix& aTransformation, bool bFlipH, bool bFlipV)
{
    if (!bFlipH && !bFlipV)
        return;
    basegfx::B2DPoint aCenter(0.5, 0.5);
    aCenter *= aTransformation;
    aTransformation.translate(-aCenter);
    aTransformation.scale(bFlipH ? -1.0 : 1.0, bFlipV ? -1.0 : 1.0);
    aTransformation.translate(aCenter);
    return;
}

// only valid if neither rotation or shear included
void lcl_doSpecialMSOWidthHeightToggle(basegfx::B2DHomMatrix& aTransformation)
{
    // The values are directly set at the matrix without any matrix multiplication.
    // That way it is valid for lines too. Those have zero width or height.
    const double fSx(aTransformation.get(0, 0));
    const double fSy(aTransformation.get(1, 1));
    const double fTx(aTransformation.get(0, 2));
    const double fTy(aTransformation.get(1, 2));
    aTransformation.set(0, 0, fSy);
    aTransformation.set(1, 1, fSx);
    aTransformation.set(0, 2, fTx + 0.5 * (fSx - fSy));
    aTransformation.set(1, 2, fTy + 0.5 * (fSy - fSx));
    return;
}

void lcl_RotateAtCenter(basegfx::B2DHomMatrix& aTransformation, sal_Int32 nMSORotationAngle)
{
    if (nMSORotationAngle == 0)
        return;
    double fRad = basegfx::deg2rad<60000>(nMSORotationAngle);
    basegfx::B2DPoint aCenter(0.5, 0.5);
    aCenter *= aTransformation;
    aTransformation.translate(-aCenter);
    aTransformation.rotate(fRad);
    aTransformation.translate(aCenter);
    return;
}

/** Reads a <a:custGeom> as a clip polygon, in the shape's own coordinates and 1/100 mm.

    A placeholder that is clipped to an outline carries that outline as custom geometry, which an
    image shape has nowhere to keep - GraphicClipPolyPolygon is where it goes. Only literal
    coordinates are read: a path driven by guides or formulas needs the whole custom-shape
    machinery, and returning nothing then leaves the shape rectangular, as it was before.
 */
std::optional<drawing::PolyPolygonBezierCoords>
lcl_getClipPolygon(CustomShapeProperties& rProperties, const awt::Rectangle& rShapeRect)
{
    const std::vector<Path2D>& rPaths = rProperties.getPath2DList();
    if (rPaths.empty())
        return {};

    auto readValue = [](const drawing::EnhancedCustomShapeParameter& rParameter, double& rfValue)
    {
        if (rParameter.Type != drawing::EnhancedCustomShapeParameterType::NORMAL)
            return false;
        if (double fValue; rParameter.Value >>= fValue)
            rfValue = fValue;
        else if (sal_Int32 nValue; rParameter.Value >>= nValue)
            rfValue = nValue;
        else
            return false;
        return true;
    };

    // The segments of every path arrive in one list, each path's ended by an ENDSUBPATH, while the
    // points belong to the path they were read with - so the two are walked in step.
    std::vector<basegfx::B2DPolyPolygon> aPaths;
    basegfx::B2DPolyPolygon aPath;
    basegfx::B2DPolygon aContour;
    size_t nPath = 0;
    size_t nPoint = 0;

    auto takePoint = [&](basegfx::B2DPoint& rPoint)
    {
        if (nPath >= rPaths.size() || nPoint >= rPaths[nPath].parameter.size())
            return false;
        const Path2D& rCurrent = rPaths[nPath];
        double fX = 0.0;
        double fY = 0.0;
        if (rCurrent.w <= 0 || rCurrent.h <= 0
            || !readValue(rCurrent.parameter[nPoint].First, fX)
            || !readValue(rCurrent.parameter[nPoint].Second, fY))
            return false;
        ++nPoint;
        rPoint = basegfx::B2DPoint(fX * rShapeRect.Width / rCurrent.w,
                                   fY * rShapeRect.Height / rCurrent.h);
        return true;
    };

    auto endContour = [&]()
    {
        if (aContour.count())
        {
            aContour.setClosed(true);
            aPath.append(aContour);
        }
        aContour.clear();
    };

    bool bPathIsFilled = true;

    auto endPath = [&]()
    {
        endContour();
        // A path that paints nothing covers nothing: PowerPoint leaves it out of the clip, which
        // three renders differing only in this attribute confirm. How the outline is stroked says
        // nothing about the area, so nostroke is not this.
        if (aPath.count() && bPathIsFilled)
            aPaths.push_back(aPath);
        aPath.clear();
        bPathIsFilled = true;
        ++nPath;
        nPoint = 0;
    };

    for (const drawing::EnhancedCustomShapeSegment& rSegment : rProperties.getSegments())
    {
        basegfx::B2DPoint aPoint;
        switch (rSegment.Command)
        {
            case drawing::EnhancedCustomShapeSegmentCommand::MOVETO:
                endContour();
                if (!takePoint(aPoint))
                    return {};
                aContour.append(aPoint);
                break;
            case drawing::EnhancedCustomShapeSegmentCommand::LINETO:
                for (sal_Int32 i = 0; i < rSegment.Count; ++i)
                {
                    if (!aContour.count() || !takePoint(aPoint))
                        return {};
                    aContour.append(aPoint);
                }
                break;
            case drawing::EnhancedCustomShapeSegmentCommand::CURVETO:
                for (sal_Int32 i = 0; i < rSegment.Count; ++i)
                {
                    basegfx::B2DPoint aFirst;
                    basegfx::B2DPoint aSecond;
                    if (!aContour.count() || !takePoint(aFirst) || !takePoint(aSecond)
                        || !takePoint(aPoint))
                        return {};
                    aContour.appendBezierSegment(aFirst, aSecond, aPoint);
                }
                break;
            case drawing::EnhancedCustomShapeSegmentCommand::QUADRATICCURVETO:
                // A quadratic curve is exactly the cubic one whose two controls sit two thirds of
                // the way from each end towards the single control the file gives.
                for (sal_Int32 i = 0; i < rSegment.Count; ++i)
                {
                    basegfx::B2DPoint aControl;
                    if (!aContour.count() || !takePoint(aControl) || !takePoint(aPoint))
                        return {};
                    const basegfx::B2DPoint aFrom(aContour.getB2DPoint(aContour.count() - 1));
                    aContour.appendBezierSegment(aFrom + (aControl - aFrom) * (2.0 / 3.0),
                                                 aPoint + (aControl - aPoint) * (2.0 / 3.0),
                                                 aPoint);
                }
                break;
            case drawing::EnhancedCustomShapeSegmentCommand::ENDSUBPATH:
                endPath();
                break;
            case drawing::EnhancedCustomShapeSegmentCommand::NOFILL:
                bPathIsFilled = false;
                break;
            case drawing::EnhancedCustomShapeSegmentCommand::CLOSESUBPATH:
            // Shading and stroking say nothing about the area a path covers.
            case drawing::EnhancedCustomShapeSegmentCommand::NOSTROKE:
            case drawing::EnhancedCustomShapeSegmentCommand::DARKEN:
            case drawing::EnhancedCustomShapeSegmentCommand::DARKENLESS:
            case drawing::EnhancedCustomShapeSegmentCommand::LIGHTEN:
            case drawing::EnhancedCustomShapeSegmentCommand::LIGHTENLESS:
                break;
            default:
                return {};
        }
    }
    endPath();

    if (aPaths.empty())
        return {};

    // The contours of one path are filled by the even-odd rule - two that overlap leave a hole,
    // which is what PowerPoint draws - and that is the rule a clip is applied with, so one path is
    // kept exactly as it was read.
    basegfx::B2DPolyPolygon aClip(aPaths.front());
    if (aPaths.size() > 1)
    {
        // Paths, in contrast, are filled one by one, so the shape covers what they cover together.
        // Combining them needs each path's own area first, which is that even-odd rule spelled out
        // as a boolean expression over its contours.
        auto contour = [](const basegfx::B2DPolyPolygon& rPath, sal_uInt32 nIndex)
        { return basegfx::B2DPolyPolygon(rPath.getB2DPolygon(nIndex)); };

        auto areaOf = [&contour](const basegfx::B2DPolyPolygon& rPath)
        {
            basegfx::B2DPolyPolygon aArea(contour(rPath, 0));
            for (sal_uInt32 i = 1; i < rPath.count(); ++i)
                aArea = basegfx::utils::solvePolygonOperationXor(aArea, contour(rPath, i));
            return aArea;
        };

        aClip = areaOf(aPaths.front());
        for (size_t i = 1; i < aPaths.size(); ++i)
            aClip = basegfx::utils::solvePolygonOperationOr(aClip, areaOf(aPaths[i]));
    }

    drawing::PolyPolygonBezierCoords aCoords;
    basegfx::utils::B2DPolyPolygonToUnoPolyPolygonBezierCoords(aClip, aCoords);
    return aCoords;
}

void PushMasterTextListStyleToMasterShapeParagraphs(TextListStyle& rMasterTextListStyle, const uno::Reference<drawing::XShape>& xShape)
{
    uno::Reference<text::XTextRange> xShapeText(xShape, UNO_QUERY);
    if (!xShapeText.is())
    {
        return;
    }

    uno::Reference<container::XEnumerationAccess> xText(xShapeText->getText(), uno::UNO_QUERY);
    if (!xText.is())
    {
        return;
    }

    uno::Reference<container::XEnumeration> xParagraphs = xText->createEnumeration();
    if (!xParagraphs.is())
    {
        return;
    }

    while (xParagraphs->hasMoreElements())
    {
        uno::Reference<beans::XPropertySet> xParagraph(xParagraphs->nextElement(), uno::UNO_QUERY);
        if (!xParagraph.is())
        {
            continue;
        }

        uno::Reference<container::XIndexReplace> xNumberingRules;
        if (!(xParagraph->getPropertyValue(u"NumberingRules"_ustr) >>= xNumberingRules))
        {
            continue;
        }

        rMasterTextListStyle.pushToNumberingRules(xNumberingRules, std::nullopt);
        xParagraph->setPropertyValue(u"NumberingRules"_ustr, cpo::uno::Any(xNumberingRules));
    }
}

/// The oox color that an effect element was read with, which knows how to resolve its theme color.
const Color* lcl_getEffectColor(const EffectProperties& rEffects, std::u16string_view rName)
{
    for (auto const& pEffect : rEffects.m_Effects)
    {
        if (pEffect->msName == rName)
            return &pEffect->moColor;
    }
    return nullptr;
}

/** Sets the effects of the effect list on the shape. An effect color keeps the color of the file,
    with the drawn color as its final color. A group gets only the soft edge, and a shape without
    the property of an effect, like a table, does not get that effect. */
void lcl_setShapeEffects(const uno::Reference<beans::XPropertySet>& xShape,
                         const EffectProperties& rEffects, const GraphicHelper& rGraphicHelper,
                         ::Color nPhClr, bool bGroup)
{
    const uno::Reference<beans::XPropertySetInfo> xInfo = xShape->getPropertySetInfo();
    auto setProperty = [&xShape, &xInfo](const OUString& rName, const Any& rValue) {
        if (xInfo->hasPropertyByName(rName))
            xShape->setPropertyValue(rName, rValue);
    };

    const model::EffectStyle& rModel = rEffects.maEffects;
    if (rModel.moSoftEdge)
    {
        setProperty(u"SoftEdgeEffect"_ustr,
                    Any(model::effect::createXSoftEdgeEffect(*rModel.moSoftEdge)));
    }

    if (bGroup)
        return;

    if (rModel.moBlur)
    {
        setProperty(u"BlurEffect"_ustr, Any(model::effect::createXBlurEffect(*rModel.moBlur)));
        setProperty(u"BlurEffectEnabled"_ustr, Any(true));
    }
    if (rModel.moGlow)
    {
        model::GlowEffect aGlow(*rModel.moGlow);
        aGlow.maColor.setFinalColor(rEffects.maGlow.moGlowColor.getColor(rGraphicHelper, nPhClr));
        setProperty(u"GlowEffect"_ustr, Any(model::effect::createXGlowEffect(aGlow)));
    }
    if (rModel.moInnerShadow)
    {
        model::InnerShadowEffect aInnerShadow(*rModel.moInnerShadow);
        if (const Color* pColor = lcl_getEffectColor(rEffects, u"innerShdw"))
            aInnerShadow.maColor.setFinalColor(pColor->getColor(rGraphicHelper, nPhClr));
        setProperty(u"InnerShadowEffect"_ustr,
                    Any(model::effect::createXInnerShadowEffect(aInnerShadow)));
        setProperty(u"InnerShadowEffectEnabled"_ustr, Any(true));
    }
    if (rModel.moReflection)
    {
        setProperty(u"ReflectionEffect"_ustr,
                    Any(model::effect::createXReflectionEffect(*rModel.moReflection)));
        setProperty(u"ReflectionEffectEnabled"_ustr, Any(true));
    }
}
}

Reference< XShape > const & Shape::createAndInsert(
        ::oox::core::XmlFilterBase& rFilterBase,
        const OUString& rServiceName,
        const Theme* pTheme,
        const cpo::uno::Reference< css::drawing::XShapes >& rxShapes,
        bool bClearText,
        const oox::drawingml::ShapePtr& pPlaceholder,
        basegfx::B2DHomMatrix& aParentTransformation,
        const FillProperties& rShapeOrParentShapeFillProps,
        const oox::drawingml::ShapePtr& pParentGroupShape)
{
    bool bIsEmbMedia = false;
    SAL_INFO("oox.drawingml", "Shape::createAndInsert: id='" << msId << "' service='" << rServiceName << "'");

    formulaimport::XmlStreamBuilder * pMathXml(nullptr);
    if (mpTextBody)
    {
        for (auto const& it : mpTextBody->getParagraphs())
        {
            if (it->HasMathXml())
            {
                if (!mpTextBody->isEmpty() || pMathXml != nullptr)
                {
                    SAL_WARN("oox.drawingml", "losing a Math object...");
                }
                else
                {
                    pMathXml = &it->GetMathXml();
                }
            }
        }
    }

    // tdf#90403 PowerPoint ignores a:ext cx and cy values of p:xfrm, and uses real table width and height
    if ( mpTablePropertiesPtr && rServiceName == "com.sun.star.drawing.TableShape" )
    {
        maSize.Width = 0;
        for (auto const& elem : mpTablePropertiesPtr->getTableGrid())
        {
            maSize.Width = o3tl::saturating_add(maSize.Width, static_cast<sal_Int32>(elem));
        }
        maSize.Height = 0;
        for (auto const& elem : mpTablePropertiesPtr->getTableRows())
        {
            // WARN: If some rows can't fit the content, this is not the final height
            maSize.Height = o3tl::saturating_add(maSize.Height, elem.getHeight());
        }
    }

    awt::Rectangle aShapeRectHmm(
        o3tl::convert(maPosition.X, o3tl::Length::emu, o3tl::Length::mm100),
        o3tl::convert(maPosition.Y, o3tl::Length::emu, o3tl::Length::mm100),
        o3tl::convert(maSize.Width, o3tl::Length::emu, o3tl::Length::mm100),
        o3tl::convert(maSize.Height, o3tl::Length::emu, o3tl::Length::mm100));

    OUString aServiceName;
    if (pMathXml)
    {
        // convert this shape to OLE
        aServiceName = u"com.sun.star.drawing.OLE2Shape"_ustr;
        msServiceName = aServiceName;
        meFrameType = FRAMETYPE_GENERIC; // not OLEOBJECT, no stream in package
        mnSubType = 0;
    }
    else if (rServiceName == "com.sun.star.drawing.GraphicObjectShape" &&
        mpGraphicPropertiesPtr && !mpGraphicPropertiesPtr->m_sMediaPackageURL.isEmpty())
    {
        aServiceName = finalizeServiceName( rFilterBase, u"com.sun.star.presentation.MediaShape"_ustr, aShapeRectHmm );
        bIsEmbMedia = true;
    }
    else
    {
        aServiceName = finalizeServiceName( rFilterBase, rServiceName, aShapeRectHmm );
    }
    // Use custom shape instead of GraphicObjectShape if the image is cropped to
    // shape. Except rectangle, which does not require further cropping
    bool bIsCroppedGraphic = (aServiceName == "com.sun.star.drawing.GraphicObjectShape" &&
                              !mpCustomShapePropertiesPtr->representsDefaultShape());

    bool bIsCustomShape = (aServiceName == "com.sun.star.drawing.CustomShape" || bIsCroppedGraphic);
    bool bIsConnectorShape = (aServiceName == "com.sun.star.drawing.ConnectorShape");

    // Look for 3D. Its z-rotation and extrusion color become shape properties. We consider a
    // z-rotation of an image even we currently do not extrude an image to 3D-scene.
    bool bBlockExtrusion = !bIsCustomShape && mp3DPropertiesPtr->mnPreset.has_value();
    double fShapeRotateInclCamera = 0.0; // unit rad; same orientation as shape property RotateAngle
    Color aExtrusionColor;
    Scene3DHelper aScene3DHelper;
    // A WordArt carries its 3D on its text. The Fontwork it becomes is extruded with that 3D when
    // the shape has none of its own.
    const Generic3DProperties* p3DProperties = mp3DPropertiesPtr.get();
    bool bTextExtrusion = bIsCustomShape && !mp3DPropertiesPtr->mnPreset.has_value() && mpTextBody
                          && !mpTextBody->getTextProperties().msPrst.isEmpty()
                          && mpTextBody->getTextProperties().msPrst != u"textNoShape"
                          && mpTextBody->get3DProperties().mnPreset.has_value();
    if (bTextExtrusion)
        p3DProperties = &mpTextBody->get3DProperties();
    bool bHas3DEffect = aScene3DHelper.setExtrusionProperties(
        *p3DProperties, mnRotation, getCustomShapeProperties()->getExtrusionPropertyMap(),
        fShapeRotateInclCamera, aExtrusionColor, bBlockExtrusion);
    bTextExtrusion = bTextExtrusion && bHas3DEffect;
    // Currently the other places use unit 1/60000deg and MSO shape rotate orientation.
    sal_Int32 nShapeRotateInclCamera
        = -basegfx::fround(basegfx::rad2deg<60000>(fShapeRotateInclCamera));
    bool bIs3DGraphic = aServiceName == "com.sun.star.drawing.GraphicObjectShape" && bHas3DEffect;
    bIsCustomShape |= bIs3DGraphic;

    // The extrusion color does not belong to the extrusion properties but is secondary color in
    // the style of the shape, FillColor2 in API. The case that no extrusion color was set is handled
    // further down when FillProperties and LineProperties are handled.
    if (aExtrusionColor.isUsed())
    {
        // FillColor2 is not yet transformed to ComplexColor.
        ::Color aColor = aExtrusionColor.getColor(rFilterBase.getGraphicHelper());
        maShapeProperties.setProperty(PROP_FillColor2, aColor);
    }

    if (bHas3DEffect)
    {
        aScene3DHelper.setLightingProperties(*p3DProperties, fShapeRotateInclCamera,
                                             getCustomShapeProperties()->getExtrusionPropertyMap());
        oox::Scene3DHelper::setMaterialProperties(
            *p3DProperties, getCustomShapeProperties()->getExtrusionPropertyMap());
    }

    if (bIsCroppedGraphic || bIs3DGraphic)
    {
        aServiceName = u"com.sun.star.drawing.CustomShape"_ustr;
        mpGraphicPropertiesPtr->mbIsCustomShape = true;
        mpGraphicPropertiesPtr->mbIsExtruded = bIs3DGraphic;
    }
    bool bUseRotationTransform = ( !mbWps ||
            aServiceName == "com.sun.star.drawing.LineShape" ||
            aServiceName == "com.sun.star.drawing.GroupShape" ||
            mbFlipH ||
            mbFlipV );

    basegfx::B2DHomMatrix aTransformation; // will be cumulative transformation of this object

    // Special for SmartArt import. Rotate diagram's shape around object's center before sizing.
    if (bUseRotationTransform && mnDiagramRotation != 0)
    {
        aTransformation.translate(-0.5, -0.5);
        aTransformation.rotate(basegfx::deg2rad<60000>(mnDiagramRotation));
        aTransformation.translate(0.5, 0.5);
    }

    bool bLineShape = aServiceName == "com.sun.star.drawing.LineShape";
    bool bTopWriterLine = !pParentGroupShape && mbWps && bLineShape;
    // Build object matrix from shape size and position; corresponds to MSO ext and off
    // Only LineShape and ConnectorShape may have zero width or height.
    if (bLineShape || aServiceName == "com.sun.star.drawing.ConnectorShape")
    {
        // For toplevel Writer lines, size is included in the point coordinates.
        if (!bTopWriterLine)
        {
            aTransformation.scale(maSize.Width, maSize.Height);
        }
    }
    else
    {
        aTransformation.scale(maSize.Width ? maSize.Width : 1.0,
                              maSize.Height ? maSize.Height : 1.0);
    }

    // Evaluate object flip. Other shapes than custom shapes have no attribute for flip but use
    // negative scale. Flip in MSO is at object center.
    if (!bIsCustomShape && (mbFlipH || mbFlipV))
        lcl_mirrorAtCenter(aTransformation, mbFlipH, mbFlipV);

    // Evaluate parent flip.
    // A CustomShape has mirror not as negative scale, but as attributes.
    basegfx::B2DVector aParentScale(1.0, 1.0);
    basegfx::B2DVector aParentTranslate(0.0, 0.0);
    double fParentRotate(0.0);
    double fParentShearX(0.0);
    if (pParentGroupShape)
    {
        aParentTransformation.decompose(aParentScale, aParentTranslate, fParentRotate, fParentShearX);
        if (bIsCustomShape)
        {
            lcl_mirrorAtCenter(aTransformation, aParentScale.getX() < 0, aParentScale.getY() < 0);
            if(aParentScale.getX() < 0)
                mbFlipH = !mbFlipH;
            if(aParentScale.getY() < 0)
                mbFlipV = !mbFlipV;
        }
    }

    if (maPosition.X != 0 || maPosition.Y != 0)
    {
        // if global position is used, add it to transformation
        if (mbWps && pParentGroupShape == nullptr)
            aTransformation.translate(
                o3tl::convert(maPosition.X, o3tl::Length::mm100, o3tl::Length::emu),
                o3tl::convert(maPosition.Y, o3tl::Length::mm100, o3tl::Length::emu));
        else
            aTransformation.translate(maPosition.X, maPosition.Y);
    }

    // Apply further parent transformations. First scale object then rotate. Other way round would
    // introduce shearing.

    // How much a group scales what it holds, on the way to the coordinate space of the page.
    double fFactorX = 1.0;
    double fFactorY = 1.0;

    // The same two factors, each paired with the side of the shape it makes longer or shorter.
    // A shape that stands on its side takes the factor of the other axis on each side.
    double fWidthFactor = 1.0;
    double fHeightFactor = 1.0;

    // The attributes chExt and chOff of the group in oox file contain the values on which the size
    // and position of the child is based on. If they differ from the actual size of the group as
    // given in its ext and off attributes, the child has to be transformed according the new values.
    if (pParentGroupShape)
    {
        // ToDo: A diagram in a group might need special handling because it cannot flip and only
        // resize uniformly. But currently it is imported with zero size, see tdf#139575. That needs
        // to be fixed beforehand.

        // Scaling is done from left/top edges of the group. So these need to become coordinate axes.
        aTransformation.translate(-pParentGroupShape->maChPosition.X,
                                  -pParentGroupShape->maChPosition.Y);

        // oox allows zero or missing attribute chExt. In that case the scaling factor is 1.
        // Transform2DContext::onCreateContext has set maChSize to maSize for groups in oox file in
        // such cases. For own made groups (e.g. diagrams) that is missing.
        // The factors cumulate on the way through the parent groups, so we do not use maSize of the
        // direct parent group but the cumulated value from aParentScale.
        if (pParentGroupShape->maChSize.Width != 0)
            fFactorX = aParentScale.getX() / pParentGroupShape->maChSize.Width;
        if (pParentGroupShape->maChSize.Height != 0)
            fFactorY = aParentScale.getY() / pParentGroupShape->maChSize.Height;
        if (fFactorX != 1 || fFactorY != 1)
        {
            // It depends on the object rotation angle whether scaling is applied to switched
            // width and height. MSO acts strange in that case (as of May 2021).
            const sal_Int32 nDeg(mnRotation / 60000);
            const bool bNeedsMSOWidthHeightToggle
                = (nDeg >= 45 && nDeg < 135) || (nDeg >= 225 && nDeg < 315);
            fWidthFactor = bNeedsMSOWidthHeightToggle ? fFactorY : fFactorX;
            fHeightFactor = bNeedsMSOWidthHeightToggle ? fFactorX : fFactorY;
            if (bNeedsMSOWidthHeightToggle)
                lcl_doSpecialMSOWidthHeightToggle(aTransformation);

            aTransformation.scale(fFactorX, fFactorY);

            if (bNeedsMSOWidthHeightToggle)
            {
                lcl_doSpecialMSOWidthHeightToggle(aTransformation);
                // In case of flip the special case needs an additional 180deg rotation.
                if ((aParentScale.getX() < 0) != (aParentScale.getY() < 0))
                    lcl_RotateAtCenter(aTransformation, 10800000);
            }
        }
    }

    // Apply object rotation at current object center
    // The flip contained in aParentScale will affect orientation of object rotation angle.
    sal_Int16 nOrientation = ((aParentScale.getX() < 0) != (aParentScale.getY() < 0)) ? -1 : 1;
    // ToDo: Not sure about the restrictions given by bUseRotationTransform.
    if (bUseRotationTransform && nShapeRotateInclCamera != 0)
    {
        lcl_RotateAtCenter(aTransformation, nOrientation * nShapeRotateInclCamera);
    }

    if (fParentRotate != 0.0)
        aTransformation.rotate(fParentRotate);
    if (!aParentTranslate.equalZero())
        aTransformation.translate(aParentTranslate);

    aParentTransformation = aTransformation;

    constexpr double fEmuToMm100 = o3tl::convert(1.0, o3tl::Length::emu, o3tl::Length::mm100);
    if (!bTopWriterLine)
    {
        aTransformation.scale(fEmuToMm100, fEmuToMm100);
    }

    // OOXML flips shapes before rotating them, so the rotation needs to be inverted
    if( bIsCustomShape && mbFlipH != mbFlipV )
    {
        basegfx::B2DVector aScale, aTranslate;
        double fRotate, fShearX;
        aTransformation.decompose(aScale, aTranslate, fRotate, fShearX);

        if(fRotate != 0)
        {
            basegfx::B2DPoint aCenter(0.5, 0.5);
            aCenter *= aTransformation;
            aTransformation.translate( -aCenter.getX(), -aCenter.getY() );
            aTransformation.rotate( fRotate * -2.0 );
            aTransformation.translate( aCenter.getX(), aCenter.getY() );
        }
    }

    // special for lineshape
    cpo::uno::Sequence< cpo::uno::Sequence< awt::Point > > aPolyPolySequence( 1 );
    if (bLineShape)
    {
        ::basegfx::B2DPolygon aPoly;
        aPoly.insert( 0, ::basegfx::B2DPoint( 0, 0 ) );
        if (bTopWriterLine)
        {
            // No transform of individual points, everything apart from size is part of the
            // transform matrix.
            sal_Int32 nMM100Width = o3tl::convert(maSize.Width, o3tl::Length::emu, o3tl::Length::mm100);
            sal_Int32 nMM100Height = o3tl::convert(maSize.Height, o3tl::Length::emu, o3tl::Length::mm100);
            aPoly.insert(1, ::basegfx::B2DPoint(nMM100Width, nMM100Height));
        }
        else
        {
            aPoly.insert( 1, ::basegfx::B2DPoint( maSize.Width ? 1 : 0, maSize.Height ? 1 : 0 ) );
            aPoly.transform( aTransformation );
        }

        // now creating the corresponding PolyPolygon
        sal_Int32 i, nNumPoints = aPoly.count();
        cpo::uno::Sequence< awt::Point > aPointSequence( nNumPoints );
        awt::Point* pPoints = aPointSequence.getArray();
        for( i = 0; i < nNumPoints; ++i )
        {
            basegfx::B2DPoint aPoint( aPoly.getB2DPoint( i ) );

            // Guard against zero width or height.
            if (i)
            {
                const basegfx::B2DPoint& rPreviousPoint = aPoly.getB2DPoint(i - 1);
                if (aPoint.getX() - rPreviousPoint.getX() == 0)
                    aPoint.setX(aPoint.getX() + 1);
                if (aPoint.getY() - rPreviousPoint.getY() == 0)
                    aPoint.setY(aPoint.getY() + 1);
            }

            pPoints[i] = awt::Point(static_cast<sal_Int32>(aPoint.getX()), static_cast<sal_Int32>(aPoint.getY()));
        }
        aPolyPolySequence.getArray()[ 0 ] = std::move(aPointSequence);

        if (!(bTopWriterLine && !maSize.Width))
        {
            maShapeProperties.setProperty(PROP_PolyPolygon, aPolyPolySequence);
        }
    }
    HomogenMatrix3 aMatrix;
    tools::Rectangle aOrigSize;
    if ( aServiceName == "com.sun.star.drawing.ConnectorShape" )
    {
        ::basegfx::B2DPolygon aPoly;
        aPoly.insert( 0, ::basegfx::B2DPoint( 0, 0 ) );
        aPoly.insert( 1, ::basegfx::B2DPoint( maSize.Width ? 1 : 0, maSize.Height ? 1 : 0 ) );
        aPoly.transform( aTransformation );

        basegfx::B2DPoint aStartPosition( aPoly.getB2DPoint( 0 ) );
        basegfx::B2DPoint aEndPosition( aPoly.getB2DPoint( 1 ) );
        awt::Point aAWTStartPosition( static_cast< sal_Int32 >( aStartPosition.getX() ), static_cast< sal_Int32 >( aStartPosition.getY() ) );
        awt::Point aAWTEndPosition( static_cast< sal_Int32 >( aEndPosition.getX() ), static_cast< sal_Int32 >( aEndPosition.getY() ) );

        maShapeProperties.setProperty(PROP_StartPosition, aAWTStartPosition);
        maShapeProperties.setProperty(PROP_EndPosition, aAWTEndPosition);
    }
    else if (!bLineShape || bTopWriterLine)
    {
        // now set transformation for this object

        aMatrix.Line1.Column1 = aTransformation.get(0,0);
        aMatrix.Line1.Column2 = aTransformation.get(0,1);
        aMatrix.Line1.Column3 = aTransformation.get(0,2);

        aMatrix.Line2.Column1 = aTransformation.get(1,0);
        aMatrix.Line2.Column2 = aTransformation.get(1,1);
        aMatrix.Line2.Column3 = aTransformation.get(1,2);

        aMatrix.Line3.Column1 = 0;
        aMatrix.Line3.Column2 = 0;
        aMatrix.Line3.Column3 = 1;

        if (!(bTopWriterLine && !maSize.Width))
        {
            maShapeProperties.setProperty(PROP_Transformation, aMatrix);
        }
    }

    Reference< lang::XMultiServiceFactory > xServiceFact( rFilterBase.getModel(), UNO_QUERY_THROW );
    if ( !mxShape.is() )
    {
        mxShape.set( xServiceFact->createInstance( aServiceName ), UNO_QUERY_THROW );
    }

    bool bPlaceholderWithCustomPrompt = pPlaceholder && pPlaceholder->getCustomPrompt();
    if (mxShape.is())
    {
        if (bTopWriterLine && !maSize.Width)
        {
            // Entirely vertical line, set the points and the transform separately to match the ODF
            // import.
            mxShape->setPropertyValue(u"PolyPolygon"_ustr, Any(aPolyPolySequence));
            mxShape->setPropertyValue(u"Transformation"_ustr, Any(aMatrix));
        }

        if( !msName.isEmpty() )
        {
            Reference< container::XNamed > xNamed( mxShape, UNO_QUERY );
            if( xNamed.is() )
                xNamed->setName( msName );
        }
        if( !msDescription.isEmpty() )
        {
            mxShape->setPropertyValue( u"Description"_ustr, Any( msDescription ) );
        }
        if (m_isDecorative)
        {
            mxShape->setPropertyValue(u"Decorative"_ustr, Any(m_isDecorative));
        }
        if (!msMacro.isEmpty())
        {
            putPropertyToGrabBag(u"mso-sp-macro"_ustr, Any(msMacro));
        }
        if (!msMacroExtUrl.isEmpty())
        {
            putPropertyToGrabBag(u"mso-sp-macro-url"_ustr, Any(msMacroExtUrl));
        }
        if (!msTextLink.isEmpty())
        {
            putPropertyToGrabBag(u"mso-sp-textlink"_ustr, Any(msTextLink));
        }
        if (!mbFLocksText) // set only if "false", otherwise it will use "true" by default
        {
            putPropertyToGrabBag(u"mso-sp-fLocksText"_ustr, Any(mbFLocksText));
        }
        if (mbFPublished)
        {
            putPropertyToGrabBag(u"mso-sp-fPublished"_ustr, Any(mbFPublished));
        }
        if (mbNoChangeAspect)
        {
            putPropertyToGrabBag(u"mso-pic-noChangeAspect"_ustr, Any(mbNoChangeAspect));
        }
        if (mbMarkedAsTextBox)
        {
            putPropertyToGrabBag(u"mso-sp-txBox"_ustr, Any(mbMarkedAsTextBox));
        }
        if (!msTitle.isEmpty())
        {
            mxShape->setPropertyValue(u"Title"_ustr, Any(msTitle));
        }

        // get tooltip attribute of <hlinkClick>
        OUString sTooltip;
        getShapeProperties().getProperty(PROP_Representation) >>= sTooltip;
        if (!sTooltip.isEmpty())
            putPropertyToGrabBag(u"mso-hlinkClick-tooltip"_ustr, Any(sTooltip));

        // Placeholder uses the height set on the slide instead of the height from the master slide,
        // if it has the "TextAutoGrowHeight" property
        if (getTextBody() && mxShape->getShapeType().startsWith("com.sun.star.presentation."))
        {
            bool bAutoGrowHeight = getTextBody()
                                       ->getTextProperties()
                                       .maPropertyMap.getProperty(PROP_TextAutoGrowHeight)
                                       .get<bool>();
            if (bAutoGrowHeight)
            {
                ppt::PowerPointImport* pPPT = dynamic_cast<ppt::PowerPointImport*>(&rFilterBase);
                if (!pPPT->getActualSlidePersist()->isMasterPage())
                {
                    sal_Int32 nUpper = 0;
                    sal_Int32 nLower = 0;
                    sal_Int32 nHeight = maSize.Height / 360;
                    if (getTextBody()->getTextProperties().moInsets[1].has_value()
                        && getTextBody()->getTextProperties().moInsets[3].has_value())
                    {
                        nUpper = *getTextBody()->getTextProperties().moInsets[1];
                        nLower = *getTextBody()->getTextProperties().moInsets[3];
                    }
                    else
                    {
                        maDefaultShapeProperties.getProperty(PROP_TextUpperDistance) >>= nUpper;
                        maDefaultShapeProperties.getProperty(PROP_TextLowerDistance) >>= nLower;
                    }
                    nHeight -= (nUpper + nLower);
                    mxShape->setSize(awt::Size(0, nHeight));
                }
            }
            else // the placeholder uses the height set on the master slide
                mxShape->setSize(awt::Size(0, 0));
        }

        if (aServiceName != "com.sun.star.text.TextFrame")
            rxShapes->add( mxShape );

        if ( mbHidden || mbHiddenMasterShape )
        {
            SAL_INFO("oox.drawingml", "Shape::createAndInsert: invisible shape with id='" << msId << "'");
            mxShape->setPropertyValue( u"Visible"_ustr, Any( false ) );
            // In Excel hidden means not printed, let's use visibility for now until that's handled separately
            mxShape->setPropertyValue( u"Printable"_ustr, Any( false ) );
        }

        if (mbLocked)
        {
            mxShape->setPropertyValue(u"MoveProtect"_ustr, Any(true));
            mxShape->setPropertyValue(u"SizeProtect"_ustr, Any(true));
        }

        ActionLockGuard const alg(mxShape);

        if (!getDiagramDataModelID().isEmpty())
        {
            SdrObject* pSdrObject(SdrObject::getSdrObjectFromXShape(mxShape));

            if (nullptr != pSdrObject)
            {
                // I checked if pSdrObject has a DiagramHelper here once, but this is
                // highly dependent on when propagateDiagramHelper() will be called
                // and not needed since when a DiagramDataModelID is set locally
                // is sufficient to know that we are in a Diagram context.
                pSdrObject->setDiagramDataModelID(getDiagramDataModelID());
            }
        }

        // sj: removing default text of placeholder objects such as SlideNumberShape or HeaderShape
        if ( bClearText )
        {
            uno::Reference< text::XText > xText( mxShape, uno::UNO_QUERY );
            if ( xText.is() )
            {
                xText->setString( u""_ustr );
            }
        }

        if (pMathXml)
        {
            // the "EmbeddedObject" property is read-only, so we have to create
            // the shape first, and it can be read only after the shape is
            // inserted into the document, so delay the actual import until here
            SvGlobalName name(SO3_SM_CLASSID);
            mxShape->setPropertyValue(u"CLSID"_ustr, cpo::uno::Any(name.GetHexName()));
            uno::Reference<embed::XEmbeddedObject> const xObj(
                mxShape->getPropertyValue(u"EmbeddedObject"_ustr), uno::UNO_QUERY);
            if (xObj.is())
            {
                uno::Reference<cpo::uno::XInterface> const xMathModel(xObj->getComponent());
                oox::FormulaImExportBase *const pMagic(
                        dynamic_cast<oox::FormulaImExportBase*>(xMathModel.get()));
                assert(pMagic);
                pMagic->readFormulaOoxml(*pMathXml);
            }
        }

        const GraphicHelper& rGraphicHelper = rFilterBase.getGraphicHelper();

        ::Color nLinePhClr(ColorTransparency, 0xffffffff);
        ::Color nFillPhClr(ColorTransparency, 0xffffffff);
        sal_Int16 nFillPhClrTheme = -1;
        sal_Int16 nLinePhClrTheme = -1;
        model::ComplexColor aLinePhClrComplex;
        // TODO: use ph color when applying effect properties
        //sal_Int32 nEffectPhClr = -1;

        // dmapper needs the original rotation angle for calculating square wrap. This angle is not
        // available as property there, so store it in InteropGrabBag.
        putPropertyToGrabBag(u"mso-rotation-angle"_ustr, Any(mnRotation));

        // What the shape takes from the styles of the theme behind it. A shape that is drawn
        // with one of them points at it rather than stating what it looks like, so that the
        // theme is what decides and a change of theme reaches the shape.
        model::ThemeStyleRefs aThemeStyleRefs;

        if( pTheme )
        {
            if( const ShapeStyleRef* pLineRef = getShapeStyleRef( XML_lnRef ) )
            {
                LineProperties aLineProperties;
                aLineProperties.maLineFill.moFillType = XML_noFill;
                if( const LineProperties* pLineProps = pTheme->getLineStyle( pLineRef->mnThemedIdx ) )
                    aLineProperties.assignUsed( *pLineProps );
                nLinePhClr = pLineRef->maPhClr.getColor( rGraphicHelper );
                nLinePhClrTheme = pLineRef->maPhClr.getSchemeColorIndex();
                // What the reference asks for, with the transformations that reach its colour
                aLinePhClrComplex
                    = pLineRef->maPhClr.createComplexColor( rGraphicHelper, nLinePhClrTheme );

                // Store style-related properties to InteropGrabBag to be able to export them back
                cpo::uno::Sequence<beans::PropertyValue> aProperties = comphelper::InitPropertySequence(
                {
                    {u"SchemeClr"_ustr, cpo::uno::Any(pLineRef->maPhClr.getSchemeColorName())},
                    {u"Idx"_ustr, cpo::uno::Any(pLineRef->mnThemedIdx)},
                    {u"Color"_ustr, cpo::uno::Any(nLinePhClr)},
                    {u"LineStyle"_ustr, cpo::uno::Any(aLineProperties.getLineStyle())},
                    {u"LineCap"_ustr, cpo::uno::Any(aLineProperties.getLineCap())},
                    {u"LineJoint"_ustr, cpo::uno::Any(aLineProperties.getLineJoint())},
                    {u"LineWidth"_ustr, cpo::uno::Any(aLineProperties.getLineWidth())},
                    {u"Transformations"_ustr, cpo::uno::Any(pLineRef->maPhClr.getTransformations())}
                });
                putPropertyToGrabBag( u"StyleLnRef"_ustr, Any( aProperties ) );

                aThemeStyleRefs.maLine.mnIndex = pLineRef->mnThemedIdx;
                aThemeStyleRefs.maLine.maColor = aLinePhClrComplex;
            }
            if( const ShapeStyleRef* pFillRef = getShapeStyleRef( XML_fillRef ) )
            {
                if (!getFillProperties().moUseBgFill.value_or(false))
                {
                    nFillPhClr = pFillRef->maPhClr.getColor(rGraphicHelper);
                    nFillPhClrTheme = pFillRef->maPhClr.getSchemeColorIndex();
                }

                OUString sColorScheme = pFillRef->maPhClr.getSchemeColorName();
                if( !sColorScheme.isEmpty() )
                {
                    cpo::uno::Sequence<beans::PropertyValue> aProperties = comphelper::InitPropertySequence(
                    {
                        {u"SchemeClr"_ustr, cpo::uno::Any(sColorScheme)},
                        {u"Idx"_ustr, cpo::uno::Any(pFillRef->mnThemedIdx)},
                        {u"Color"_ustr, cpo::uno::Any(nFillPhClr)},
                        {u"Transformations"_ustr, cpo::uno::Any(pFillRef->maPhClr.getTransformations())}
                    });

                    putPropertyToGrabBag( u"StyleFillRef"_ustr, Any( aProperties ) );
                }

                aThemeStyleRefs.maFill.mnIndex = pFillRef->mnThemedIdx;
                aThemeStyleRefs.maFill.maColor
                    = pFillRef->maPhClr.createComplexColor(rGraphicHelper, nFillPhClrTheme);
            }
            if( const ShapeStyleRef* pEffectRef = getShapeStyleRef( XML_effectRef ) )
            {
                // TODO: use ph color when applying effect properties
                // nEffectPhClr = pEffectRef->maPhClr.getColor( rGraphicHelper );

                // Store style-related properties to InteropGrabBag to be able to export them back
                cpo::uno::Sequence<beans::PropertyValue> aProperties = comphelper::InitPropertySequence(
                {
                    {u"SchemeClr"_ustr, cpo::uno::Any(pEffectRef->maPhClr.getSchemeColorName())},
                    {u"Idx"_ustr, cpo::uno::Any(pEffectRef->mnThemedIdx)},
                    {u"Transformations"_ustr, cpo::uno::Any(pEffectRef->maPhClr.getTransformations())}
                });
                putPropertyToGrabBag( u"StyleEffectRef"_ustr, Any( aProperties ) );

                aThemeStyleRefs.maEffect.mnIndex = pEffectRef->mnThemedIdx;
                aThemeStyleRefs.maEffect.maColor = pEffectRef->maPhClr.createComplexColor(
                    rGraphicHelper, pEffectRef->maPhClr.getSchemeColorIndex());
            }
            if( const ShapeStyleRef* pFontRef = getShapeStyleRef( XML_fontRef ) )
            {
                // The font reference names one of the two fonts of the theme, major or minor,
                // and the theme color the text of the shape takes.
                cpo::uno::Sequence<beans::PropertyValue> aProperties = comphelper::InitPropertySequence(
                {
                    {u"SchemeClr"_ustr, cpo::uno::Any(pFontRef->maPhClr.getSchemeColorName())},
                    {u"Idx"_ustr, cpo::uno::Any(pFontRef->mnThemedIdx == XML_major
                                                    ? u"major"_ustr : u"minor"_ustr)},
                    {u"Transformations"_ustr, cpo::uno::Any(pFontRef->maPhClr.getTransformations())}
                });
                putPropertyToGrabBag( u"StyleFontRef"_ustr, Any( aProperties ) );

                aThemeStyleRefs.maFont.meType = pFontRef->mnThemedIdx == XML_major
                                                    ? model::ThemeFontRefType::Major
                                                    : model::ThemeFontRefType::Minor;
                aThemeStyleRefs.maFont.maColor = pFontRef->maPhClr.createComplexColor(
                    rGraphicHelper, pFontRef->maPhClr.getSchemeColorIndex());
            }

            if (aThemeStyleRefs.isStated())
            {
                if (SdrObject* pObject = SdrObject::getSdrObjectFromXShape(mxShape))
                    pObject->SetThemeStyleRefs(aThemeStyleRefs);
            }
        }
        ShapePropertyMap aShapeProps( rFilterBase.getModelObjectHelper() );

        // add properties from textbody to shape properties
        if( mpTextBody )
        {
            // tdf#67347: In case of Stacked, PP calculates in the vertical direction with the
            // horizontal alignment.
            // In LO, we simulate it by setting TextVerticalAdjust based on the ParagraphAdjust
            // of the 1. paragraph
            // It is not perfect, because we have 1 TextVerticalAdjust / 1 shape, and it
            // does not support justified, while we can have many ParagraphAdjust / 1 shape
            // (if the shape have more paragraphs)
            if (mpTextBody->getTextProperties().maPropertyMap.hasProperty(PROP_WritingMode)
                && mpTextBody->getTextProperties().maPropertyMap.getProperty(PROP_WritingMode)
                       == cpo::uno::Any(text::WritingMode2::STACKED)
                && mpTextBody->getParagraphs().size() > 0
                && aServiceName != "com.sun.star.drawing.GroupShape")
            {
                std::optional<css::style::ParagraphAdjust>& oParaAdjust
                    = mpTextBody->getParagraphs()[0]->getProperties().getParaAdjust();

                if (oParaAdjust)
                {
                    switch (*oParaAdjust)
                    {
                        case ParagraphAdjust::ParagraphAdjust_LEFT:
                            mpTextBody->getTextProperties().meVA
                                = TextVerticalAdjust::TextVerticalAdjust_TOP;
                            break;
                        case ParagraphAdjust::ParagraphAdjust_CENTER:
                            mpTextBody->getTextProperties().meVA
                                = TextVerticalAdjust::TextVerticalAdjust_CENTER;
                            break;
                        case ParagraphAdjust::ParagraphAdjust_RIGHT:
                            mpTextBody->getTextProperties().meVA
                                = TextVerticalAdjust::TextVerticalAdjust_BOTTOM;
                            break;
                        default:
                            break;
                    }
                    mpTextBody->getTextProperties().maPropertyMap.setProperty(
                        PROP_TextVerticalAdjust, mpTextBody->getTextProperties().meVA);
                }
            }

            // tdf#162571: In case of shapes with TextAutoGrowHeight, PP calculates/grow the
            // shapes size in edit mode (typing) based on the text horizontal alignment.
            // In LO, we simulate it by setting TextHorizontalAdjust based on the ParagraphAdjust
            // of the 1. paragraph
            // It is not perfect, because we have 1 TextHorizontalAdjust / 1 shape,
            // while we can have many ParagraphAdjust / 1 shape
            // A file may state that its text runs left to right, or leave that out and mean the
            // same. Either way the text stands upright, which is what this is about.
            const PropertyMap& rTextProperties = mpTextBody->getTextProperties().maPropertyMap;
            const bool bTextStandsUpright
                = !rTextProperties.hasProperty(PROP_WritingMode)
                  || rTextProperties.getProperty(PROP_WritingMode)
                         == cpo::uno::Any(text::WritingMode2::LR_TB)
                  || rTextProperties.getProperty(PROP_WritingMode)
                         == cpo::uno::Any(text::WritingMode2::RL_TB);
            if (bTextStandsUpright && mpTextBody->getParagraphs().size() > 0)
            {
                std::optional<css::style::ParagraphAdjust>& oParaAdjust
                    = mpTextBody->getParagraphs()[0]->getProperties().getParaAdjust();

                bool bAutoGrowHeight = getTextBody()
                    ->getTextProperties()
                    .maPropertyMap.getProperty(PROP_TextAutoGrowHeight)
                    .get<bool>();

                bool bWrap = getTextBody()
                    ->getTextProperties()
                    .maPropertyMap.getProperty(PROP_TextWordWrap)
                    .get<bool>();

                // The text of such a shape is centred where the file says so with anchorCtr.
                if (bAutoGrowHeight && !bWrap && nShapeRotateInclCamera == 0)
                {
                    mpTextBody->getTextProperties().maPropertyMap.setProperty(
                        PROP_TextHorizontalAdjust,
                        mpTextBody->getTextProperties().mbAnchorCtr
                            ? TextHorizontalAdjust_CENTER
                            : lcl_convertTextAdjust(oParaAdjust ? *oParaAdjust
                                                                : ParagraphAdjust_LEFT));
                }
            }

            // A group states the size of what it holds in a coordinate space of its own, and the
            // page shows that space scaled. The size a shape has on the page is the one its text
            // has to fit in.
            mpTextBody->getTextProperties().pushTextDistances(
                Size(std::round(o3tl::convert(maSize.Width * std::abs(fWidthFactor),
                                              o3tl::Length::emu, o3tl::Length::mm100)),
                     std::round(o3tl::convert(maSize.Height * std::abs(fHeightFactor),
                                              o3tl::Length::emu, o3tl::Length::mm100))));
            aShapeProps.assignUsed( mpTextBody->getTextProperties().maPropertyMap );
            // Push char properties as well - specifically useful when this is a placeholder
            if( mpMasterTextListStyle &&  mpMasterTextListStyle->getListStyle()[0].getTextCharacterProperties().moHeight.has_value() )
                aShapeProps.setProperty(PROP_CharHeight, GetFontHeight( mpMasterTextListStyle->getListStyle()[0].getTextCharacterProperties().moHeight.value() ));
        }

        Sequence<PropertyValue> aCamera3DEffects = get3DProperties().getCameraAttributes();
        Sequence<PropertyValue> aLightRig3DEffects = get3DProperties().getLightRigAttributes();
        Sequence<PropertyValue> aShape3DEffects
            = get3DProperties().getShape3DAttributes(rGraphicHelper, nFillPhClr);
        bool bHas3DProps = aCamera3DEffects.hasElements() || aLightRig3DEffects.hasElements()
                           || aShape3DEffects.hasElements();
        if (bHas3DProps && getEffectProperties().maEffects.moSoftEdge)
        {
            // 3D properties override softeEdge
            getEffectProperties().maEffects.moSoftEdge.reset();
        }

        // applying properties
        aShapeProps.assignUsed( getShapeProperties() );
        aShapeProps.assignUsed( maDefaultShapeProperties );
        if(nShapeRotateInclCamera != 0 && bIsCustomShape)
            aShapeProps.setProperty(PROP_RotateAngle,
                                    sal_Int32(MSORotateAngleToAPIAngle(nShapeRotateInclCamera)));
        if( bIsEmbMedia ||
            bIsCustomShape ||
            aServiceName == "com.sun.star.drawing.GraphicObjectShape" ||
            aServiceName == "com.sun.star.drawing.OLE2Shape")
        {
            mpGraphicPropertiesPtr->pushToPropMap( aShapeProps, rGraphicHelper, mbFlipH, mbFlipV );
        }
        if ( mpTablePropertiesPtr && aServiceName == "com.sun.star.drawing.TableShape" )
        {
            mpTablePropertiesPtr->pushToPropSet( rFilterBase, mxShape, mpMasterTextListStyle );
            if ( auto* pTableShape = dynamic_cast<sdr::table::SdrTableObj*>(SdrObject::getSdrObjectFromXShape(mxShape)) )
            {
                // Disable layouting until table height is expanded to fit the content
                pTableShape->SetSkipChangeLayout(true);
            }
        }

        FillProperties aFillProperties = getActualFillProperties(pTheme, &rShapeOrParentShapeFillProps);
        if ((getFillProperties().moFillType.has_value() && getFillProperties().moFillType.value() == XML_grpFill) ||
            aFillProperties.maFillColor.isPlaceHolder() )
            getFillProperties().assignUsed(aFillProperties);
        if(!bIsCroppedGraphic && !bIs3DGraphic)
            aFillProperties.pushToPropMap(aShapeProps, rGraphicHelper, mnRotation, nFillPhClr,
                                          css::awt::Size(aShapeRectHmm.Width, aShapeRectHmm.Height),
                                          nFillPhClrTheme, mbFlipH, mbFlipV, bIsCustomShape);

        LineProperties aLineProperties = getActualLineProperties(pTheme);
        aLineProperties.pushToPropMap( aShapeProps, rGraphicHelper, nLinePhClr, nLinePhClrTheme,
                                       &aLinePhClrComplex );
        EffectProperties aEffectProperties = getActualEffectProperties(pTheme);
        // TODO: use ph color when applying effect properties
        aEffectProperties.pushToPropMap( aShapeProps, rGraphicHelper );

        // applying autogrowheight property before setting shape size, because
        // the shape size might be changed if currently autogrowheight is true
        // we must also check that the PropertySet supports the property.
        Reference< XPropertySetInfo > xSetInfo( mxShape->getPropertySetInfo() );
        const OUString& rPropName = PropertyMap::getPropertyName( PROP_TextAutoGrowHeight );
        if( xSetInfo.is() && xSetInfo->hasPropertyByName( rPropName ) )
            if( aShapeProps.hasProperty( PROP_TextAutoGrowHeight ) )
                mxShape->setPropertyValue( rPropName, Any( false ) );

        // For extruded shapes, MSO uses the line color if no extrusion color is specified. LO uses
        // fill color in 'automatic' case. Thus we set extrusion color explicitly.
        if (bHas3DEffect && !aExtrusionColor.isUsed())
        {
            const OUString& rFillColor2PropName = PropertyMap::getPropertyName(PROP_FillColor2);
            if (xSetInfo.is() && xSetInfo->hasPropertyByName(rFillColor2PropName))
            {
                Color aComplexColor;
                if (aLineProperties.maLineFill.moFillType.has_value()
                    && aLineProperties.maLineFill.moFillType.value() != XML_noFill)
                    aComplexColor = aLineProperties.maLineFill.getBestSolidColor();
                else if (aFillProperties.moFillType.has_value()
                    && aFillProperties.moFillType.value() != XML_noFill)
                    aComplexColor = aFillProperties.getBestSolidColor();
                if (aComplexColor.isUsed())
                {
                    const ::Color aSimpleColor = aComplexColor.getColor(rFilterBase.getGraphicHelper());
                    mxShape->setPropertyValue(rFillColor2PropName, Any(aSimpleColor));
                }
            }
        }

        // do not set properties at a group shape (this causes
        // assertions from svx) ...
        if( aServiceName != "com.sun.star.drawing.GroupShape" )
        {
            if (aServiceName == "com.sun.star.text.TextFrame")
            {
                if (mpCustomShapePropertiesPtr && mpCustomShapePropertiesPtr->getShapeTypeOverride())
                {
                    cpo::uno::Sequence<beans::PropertyValue> aGrabBag;
                    mxShape->getPropertyValue(u"FrameInteropGrabBag"_ustr) >>= aGrabBag;
                    sal_Int32 length = aGrabBag.getLength();
                    aGrabBag.realloc( length+1);
                    auto pGrabBag = aGrabBag.getArray();
                    pGrabBag[length].Name = u"mso-orig-shape-type"_ustr;
                    pGrabBag[length].Value <<= mpCustomShapePropertiesPtr->getShapePresetTypeName();
                    mxShape->setPropertyValue(u"FrameInteropGrabBag"_ustr,cpo::uno::Any(aGrabBag));
                }
                //If the text box has links then save the link information so that
                //it can be accessed in DomainMapper_Impl.cxx while chaining the text frames.
                if (isLinkedTxbx())
                {
                    cpo::uno::Sequence<beans::PropertyValue> aGrabBag;
                    mxShape->getPropertyValue(u"FrameInteropGrabBag"_ustr) >>= aGrabBag;
                    sal_Int32 length = aGrabBag.getLength();
                    aGrabBag.realloc( length + 3 );
                    auto pGrabBag = aGrabBag.getArray();
                    pGrabBag[length].Name = u"TxbxHasLink"_ustr;
                    pGrabBag[length].Value <<= isLinkedTxbx();
                    pGrabBag[length + 1 ].Name = u"Txbx-Id"_ustr;
                    pGrabBag[length + 1 ].Value <<= getLinkedTxbxAttributes().id;
                    pGrabBag[length + 2 ].Name = u"Txbx-Seq"_ustr;
                    pGrabBag[length + 2 ].Value <<= getLinkedTxbxAttributes().seq;
                    mxShape->setPropertyValue(u"FrameInteropGrabBag"_ustr,cpo::uno::Any(aGrabBag));
                }

                // TextFrames have BackColor, not FillColor
                if (aShapeProps.hasProperty(PROP_FillColor))
                {
                    aShapeProps.setAnyProperty(PROP_BackColor, aShapeProps.getProperty(PROP_FillColor));
                    aShapeProps.erase(PROP_FillColor);
                }
                // TextFrames have BackColorTransparency, not FillTransparence
                if (aShapeProps.hasProperty(PROP_FillTransparence))
                {
                    aShapeProps.setAnyProperty(PROP_BackColorTransparency, aShapeProps.getProperty(PROP_FillTransparence));
                    aShapeProps.erase(PROP_FillTransparence);
                }
                // TextFrames have BackGraphic, not FillBitmap
                if (aShapeProps.hasProperty(PROP_FillBitmap))
                {
                    aShapeProps.setAnyProperty(PROP_BackGraphic, aShapeProps.getProperty(PROP_FillBitmap));
                    aShapeProps.erase(PROP_FillBitmap);
                }
                if (aShapeProps.hasProperty(PROP_FillBitmapName))
                {
                    cpo::uno::Any aAny = aShapeProps.getProperty(PROP_FillBitmapName);
                    OUString aFillBitmapName = aAny.get<OUString>();
                    uno::Reference<awt::XBitmap> xBitmap = rFilterBase.getModelObjectHelper().getFillBitmap(aFillBitmapName);
                    uno::Reference<graphic::XGraphic> xGraphic(xBitmap, uno::UNO_QUERY);
                    aShapeProps.setProperty(PROP_BackGraphic, xGraphic);
                    // aShapeProps.erase(PROP_FillBitmapName);  // Maybe, leave the name as well
                }
                // And no LineColor property; individual borders can have colors
                if (aShapeProps.hasProperty(PROP_LineColor))
                {
                    static const sal_Int32 aBorders[] =
                    {
                        PROP_TopBorder, PROP_LeftBorder, PROP_BottomBorder, PROP_RightBorder
                    };
                    for (sal_Int32 nBorder : aBorders)
                    {
                        css::table::BorderLine2 aBorderLine = mxShape->getPropertyValue(PropertyMap::getPropertyName(nBorder)).get<css::table::BorderLine2>();
                        aBorderLine.Color = aShapeProps.getProperty(PROP_LineColor).get<sal_Int32>();
                        if (aLineProperties.moLineWidth.has_value())
                            aBorderLine.LineWidth = convertEmuToHmm(aLineProperties.moLineWidth.value());
                        aShapeProps.setProperty(nBorder, aBorderLine);
                    }
                    aShapeProps.erase(PROP_LineColor);
                }
                if(mnRotation)
                {
                    static constexpr OUString aGrabBagPropName = u"FrameInteropGrabBag"_ustr;
                    cpo::uno::Sequence<beans::PropertyValue> aGrabBag;
                    mxShape->getPropertyValue(aGrabBagPropName) >>= aGrabBag;
                    beans::PropertyValue aPair(comphelper::makePropertyValue(u"mso-rotation-angle"_ustr,
                                                                             mnRotation));
                    if (aGrabBag.hasElements())
                    {
                        sal_Int32 nLength = aGrabBag.getLength();
                        aGrabBag.realloc(nLength + 1);
                        aGrabBag.getArray()[nLength] = std::move(aPair);
                    }
                    else
                    {
                        aGrabBag = { std::move(aPair) };
                    }
                    mxShape->setPropertyValue(aGrabBagPropName, cpo::uno::Any(aGrabBag));
                }
                // TextFrames have ShadowFormat, not individual shadow properties.
                std::optional<sal_Int32> oShadowDistance;
                if (aShapeProps.hasProperty(PROP_ShadowXDistance))
                {
                    oShadowDistance = aShapeProps.getProperty(PROP_ShadowXDistance).get<sal_Int32>();
                    aShapeProps.erase(PROP_ShadowXDistance);
                }
                if (aShapeProps.hasProperty(PROP_ShadowYDistance))
                {
                    // There is a single 'dist' attribute, so no need to count the avg of x and y.
                    aShapeProps.erase(PROP_ShadowYDistance);
                }
                std::optional<sal_Int32> oShadowColor;
                if (aShapeProps.hasProperty(PROP_ShadowColor))
                {
                    oShadowColor = aShapeProps.getProperty(PROP_ShadowColor).get<sal_Int32>();
                    aShapeProps.erase(PROP_ShadowColor);
                }
                if (aShapeProps.hasProperty(PROP_Shadow))
                    aShapeProps.erase(PROP_Shadow);

                if (oShadowDistance || oShadowColor || aEffectProperties.maShadow.moShadowDir.has_value())
                {
                    css::table::ShadowFormat aFormat;
                    if (oShadowColor)
                        aFormat.Color = *oShadowColor;
                    if (aEffectProperties.maShadow.moShadowDir.has_value())
                    {
                        css::table::ShadowLocation nLocation = css::table::ShadowLocation_NONE;
                        switch (aEffectProperties.maShadow.moShadowDir.value())
                        {
                        case 13500000:
                            nLocation = css::table::ShadowLocation_TOP_LEFT;
                            break;
                        case 18900000:
                            nLocation = css::table::ShadowLocation_TOP_RIGHT;
                            break;
                        case 8100000:
                            nLocation = css::table::ShadowLocation_BOTTOM_LEFT;
                            break;
                        case 2700000:
                            nLocation = css::table::ShadowLocation_BOTTOM_RIGHT;
                            break;
                        }
                        aFormat.Location = nLocation;
                    }
                    aFormat.ShadowWidth = *oShadowDistance;
                    aShapeProps.setProperty(PROP_ShadowFormat, aFormat);
                }

            }
            else if (mbTextBox)
            {
                // This introduces a TextBox in a shape in Writer. ToDo: Can we restrict it to cases
                // where the TextBox edit engine is really needed? tdf#82627
                aShapeProps.setProperty(PROP_TextBox, true);
            }

            if (aServiceName != "com.sun.star.text.TextFrame" && isLinkedTxbx())
            {
                cpo::uno::Sequence<beans::PropertyValue> aGrabBag;
                mxShape->getPropertyValue(u"InteropGrabBag"_ustr) >>= aGrabBag;
                sal_Int32 length = aGrabBag.getLength();
                aGrabBag.realloc( length + 3 );
                auto pGrabBag = aGrabBag.getArray();
                pGrabBag[length].Name = u"TxbxHasLink"_ustr;
                pGrabBag[length].Value <<= isLinkedTxbx();
                pGrabBag[length + 1 ].Name = u"Txbx-Id"_ustr;
                pGrabBag[length + 1 ].Value <<= getLinkedTxbxAttributes().id;
                pGrabBag[length + 2 ].Name = u"Txbx-Seq"_ustr;
                pGrabBag[length + 2 ].Value <<= getLinkedTxbxAttributes().seq;
                mxShape->setPropertyValue(u"InteropGrabBag"_ustr,cpo::uno::Any(aGrabBag));
            }

            // set custom prompt text if available
            if (getCustomPrompt() && getTextBody() && !getTextBody()->isEmpty())
            {
                aShapeProps.setProperty(PROP_CustomPromptText, getTextBody()->firstParatoString());
            }
            else if (pPlaceholder && pPlaceholder->getCustomPrompt() && pPlaceholder->getTextBody() && !pPlaceholder->getTextBody()->isEmpty())
            {
                aShapeProps.setProperty(PROP_CustomPromptText, pPlaceholder->getTextBody()->firstParatoString());
            }

            PropertySet( mxShape ).setProperties( aShapeProps );

            if (mpTablePropertiesPtr && aServiceName == "com.sun.star.drawing.TableShape")
            {
                // Powerpoint exports desired row heights (i.e. what user attempted to set it as, not how it appears visually)
                // Expand table height if there are rows that can't fit the content
                if (auto* pTableShape = dynamic_cast<sdr::table::SdrTableObj*>(SdrObject::getSdrObjectFromXShape(mxShape)))
                {
                    tools::Rectangle aArea{};
                    pTableShape->LayoutTableHeight(aArea);
                    sal_Int32 nCorrectedHeight = aArea.GetHeight();
                    const auto aShapeSize = mxShape->getSize();
                    if( nCorrectedHeight > aShapeSize.Height )
                        mxShape->setSize( {aShapeSize.Width, nCorrectedHeight} );
                    pTableShape->SetSkipChangeLayout(false);
                }
            }

            if (mbLockedCanvas)
            {
                putPropertyToGrabBag( u"LockedCanvas"_ustr, Any( true ) );
                if (aServiceName == "com.sun.star.drawing.LineShape")
                {
                    // It seems the position and size for lines inside a locked canvas is absolute.
                    mxShape->setPosition(awt::Point(aShapeRectHmm.X, aShapeRectHmm.Y));
                    mxShape->setSize(awt::Size(aShapeRectHmm.Width, aShapeRectHmm.Height));
                }
            }

            if (mbWordprocessingCanvas)
            {
                putPropertyToGrabBag(u"WordprocessingCanvas"_ustr, Any(true));
            }

            // Store original fill and line colors of the shape and the theme color name to InteropGrabBag
            std::vector<beans::PropertyValue> aProperties
            {
                comphelper::makePropertyValue(u"EmuLineWidth"_ustr, aLineProperties.moLineWidth.value_or(0)),
                comphelper::makePropertyValue(u"OriginalSolidFillClr"_ustr, aShapeProps.getProperty(PROP_FillColor)),
                comphelper::makePropertyValue(u"OriginalLnSolidFillClr"_ustr, aShapeProps.getProperty(PROP_LineColor))
            };
            OUString sColorFillScheme = aFillProperties.maFillColor.getSchemeColorName();
            if( !aFillProperties.maFillColor.isPlaceHolder() && !sColorFillScheme.isEmpty() )
            {
                aProperties.push_back(comphelper::makePropertyValue(u"SpPrSolidFillSchemeClr"_ustr, sColorFillScheme));
                aProperties.push_back(comphelper::makePropertyValue(u"SpPrSolidFillSchemeClrTransformations"_ustr, aFillProperties.maFillColor.getTransformations()));
            }
            OUString sLnColorFillScheme = aLineProperties.maLineFill.maFillColor.getSchemeColorName();
            if( !aLineProperties.maLineFill.maFillColor.isPlaceHolder() && !sLnColorFillScheme.isEmpty() )
            {
                aProperties.push_back(comphelper::makePropertyValue(u"SpPrLnSolidFillSchemeClr"_ustr, sLnColorFillScheme));
                auto aResolvedSchemeClr = aLineProperties.maLineFill.maFillColor;
                aResolvedSchemeClr.clearTransformations();
                aProperties.push_back(comphelper::makePropertyValue(u"SpPrLnSolidFillResolvedSchemeClr"_ustr, aResolvedSchemeClr.getColor(rGraphicHelper, nFillPhClr)));
                aProperties.push_back(comphelper::makePropertyValue(u"SpPrLnSolidFillSchemeClrTransformations"_ustr, aLineProperties.maLineFill.maFillColor.getTransformations()));
            }
            putPropertiesToGrabBag(comphelper::containerToSequence(aProperties));

            // Store original gradient fill of the shape to InteropGrabBag
            // LibreOffice doesn't support all the kinds of gradient so we save its complete definition
            if( aShapeProps.hasProperty( PROP_FillGradient ) )
            {
                std::vector<beans::PropertyValue> aGradientStops;
                size_t i = 0;
                for( const auto& [rPos, rColor] : aFillProperties.maGradientProps.maGradientStops )
                { // for each stop in the gradient definition:

                    // save position
                    std::vector<beans::PropertyValue> aGradientStop
                    {
                        comphelper::makePropertyValue(u"Pos"_ustr, rPos)
                    };

                    OUString sStopColorScheme = rColor.getSchemeColorName();
                    if( sStopColorScheme.isEmpty() )
                    {
                        // save RGB color
                        aGradientStop.push_back(comphelper::makePropertyValue(u"RgbClr"_ustr, rColor.getColor(rGraphicHelper, nFillPhClr)));
                        // in the case of a RGB color, transformations are already applied to
                        // the color with the exception of alpha transformations. We only need
                        // to keep the transparency value to calculate the alpha value later.
                        if( rColor.hasTransparency() )
                            aGradientStop.push_back(comphelper::makePropertyValue(u"Transparency"_ustr, rColor.getTransparency()));
                    }
                    else
                    {
                        // save color with scheme name
                        aGradientStop.push_back(comphelper::makePropertyValue(u"SchemeClr"_ustr, sStopColorScheme));
                        // save all color transformations
                        aGradientStop.push_back(comphelper::makePropertyValue(u"Transformations"_ustr, rColor.getTransformations()));
                    }

                    aGradientStops.push_back(comphelper::makePropertyValue(OUString::number(i), comphelper::containerToSequence(aGradientStop)));
                    ++i;
                }
                // If getFillProperties.moFillType is unused that means gradient is defined by a theme
                // which is already saved into StyleFillRef property, so no need to save the explicit values too
                if( getFillProperties().moFillType.has_value() )
                    putPropertyToGrabBag( u"GradFillDefinition"_ustr, cpo::uno::Any(comphelper::containerToSequence(aGradientStops)));
                putPropertyToGrabBag( u"OriginalGradFill"_ustr, aShapeProps.getProperty(PROP_FillGradient) );
            }

            // add 3D effects if any to GrabBag. They are still used in export.
            if (bHas3DProps)
            {
                cpo::uno::Sequence<beans::PropertyValue> a3DEffectsGrabBag = comphelper::InitPropertySequence(
                {
                    {u"Camera"_ustr, cpo::uno::Any(aCamera3DEffects)},
                    {u"LightRig"_ustr, cpo::uno::Any(aLightRig3DEffects)},
                    {u"Shape3D"_ustr, cpo::uno::Any(aShape3DEffects)}
                });
                putPropertyToGrabBag( u"3DEffectProperties"_ustr, Any( a3DEffectsGrabBag ) );
            }

            if( bIsCustomShape && getTextBody())
            {

                Sequence< PropertyValue > aTextCamera3DEffects = getTextBody()->get3DProperties().getCameraAttributes();
                Sequence< PropertyValue > aTextLightRig3DEffects = getTextBody()->get3DProperties().getLightRigAttributes();
                Sequence< PropertyValue > aTextShape3DEffects = getTextBody()->get3DProperties().getShape3DAttributes( rGraphicHelper, nFillPhClr );
                if( aTextCamera3DEffects.hasElements() || aTextLightRig3DEffects.hasElements() || aTextShape3DEffects.hasElements() )
                {
                    cpo::uno::Sequence<beans::PropertyValue> aText3DEffectsGrabBag = comphelper::InitPropertySequence(
                    {
                        {u"Camera"_ustr, cpo::uno::Any(aTextCamera3DEffects)},
                        {u"LightRig"_ustr, cpo::uno::Any(aTextLightRig3DEffects)},
                        {u"Shape3D"_ustr, cpo::uno::Any(aTextShape3DEffects)}
                    });
                    putPropertyToGrabBag( u"Text3DEffectProperties"_ustr, Any( aText3DEffectsGrabBag ) );
                }
            }

            // store bitmap artistic effects in the grab bag
            if( !mpGraphicPropertiesPtr->maBlipProps.maEffect.isEmpty() )
                putPropertyToGrabBag( u"ArtisticEffectProperties"_ustr,
                                      Any( mpGraphicPropertiesPtr->maBlipProps.maEffect.getEffect() ) );
        }

        else if( mbLockedCanvas )
        {
            //If we have aServiceName as "com.sun.star.drawing.GroupShape" and lockedCanvas
            putPropertyToGrabBag( u"LockedCanvas"_ustr, Any( true ) );
        }
        else if (mbWordprocessingCanvas)
        {
            putPropertyToGrabBag(u"WordprocessingCanvas"_ustr, Any(true));
            putPropertyToGrabBag(u"mso-edit-as"_ustr, Any(u"canvas"_ustr)); // for export VML Fallback
        }

        // These can have a custom geometry, so position should be set here,
        // after creation but before custom shape handling, using the position
        // we got from the caller.
        if (mbWps && aServiceName == "com.sun.star.drawing.LineShape" && !pParentGroupShape)
            mxShape->setPosition(maPosition);

        if (bIsConnectorShape)
        {
            msConnectorName = mpCustomShapePropertiesPtr->getShapePresetTypeName();

            const auto& aAdjustmentList = mpCustomShapePropertiesPtr->getAdjustmentGuideList();
            for (size_t i = 0; i < aAdjustmentList.size(); i++)
                maConnectorAdjustmentList.push_back(aAdjustmentList[i].maFormula);

            sal_Int32 nType = mpCustomShapePropertiesPtr->getShapePresetType();
            switch (nType)
            {
            case XML_line:
            case XML_straightConnector1:
                mxShape->setPropertyValue(u"EdgeKind"_ustr, Any(ConnectorType_LINE));
                break;
            case XML_bentConnector2:
            case XML_bentConnector3:
            case XML_bentConnector4:
            case XML_bentConnector5:
                mxShape->setPropertyValue(u"EdgeKind"_ustr, Any(ConnectorType_STANDARD));
                break;
            case XML_curvedConnector2:
            case XML_curvedConnector3:
            case XML_curvedConnector4:
            case XML_curvedConnector5:
                mxShape->setPropertyValue(u"EdgeKind"_ustr, Any(ConnectorType_CURVE));
                break;
            default:
                break;
            }
        }

        if( bIsCustomShape )
        {
            if ( mbFlipH )
                mpCustomShapePropertiesPtr->setMirroredX( true );
            if ( mbFlipV )
                mpCustomShapePropertiesPtr->setMirroredY( true );
            if( getTextBody() )
            {
                // the z-rotation of a camera that extrudes the shape is in the shape's rotation already
                sal_Int32 nTextCameraZRotation = bTextExtrusion ? 0 : getTextBody()->get3DProperties().maCameraRotation.mnRevolution.value_or(0);
                mpCustomShapePropertiesPtr->setTextCameraZRotateAngle( nTextCameraZRotation / 60000 );

                // TextPreRotateAngle. Text rotates inside the text area. Might be used for diagram layout 'upr' and 'grav'.
                // A Diagram laid out again has the turn on the shape, its text comes back from the shape it replaces.
                // The turn of a Diagram's text already counts the turn of its layout node.
                sal_Int32 nTextPreRotateAngle = static_cast< sal_Int32 >( getTextBody()->getTextProperties().moTextPreRotation.value_or(
                    moDiagramTextPreRotation.value_or( 0 ) ) );

                // TextRotateAngle. The text area rotates.
                sal_Int32 nTextAreaRotateAngle = getTextBody()->getTextProperties().moTextAreaRotation.value_or(0);
                if (getTextBody()->getTextProperties().moUpright)
                {
                    // When upright is set, any text area transformation and shape rotation is ignored
                    // in MS Office. To simulate this behaviour, we rotate the text area into the
                    // opposite direction of the shape rotation by as much as the shape was rotated
                    // and so compensate the shape rotation, which is added in rendering.
                    nTextAreaRotateAngle = -mnRotation;
                    // If 45° <= shape rotation < 135° or 225° <= shape rotation < 315°,
                    // then MS Office adds an additional 90° rotation to the text area.
                    const sal_Int32 nDeg(mnRotation / 60000);
                    if ((nDeg >= 45 && nDeg < 135) || (nDeg >= 225 && nDeg < 315))
                    {
                        nTextAreaRotateAngle += 5400000;
                        nTextPreRotateAngle -= 5400000; // compensate the additional text area rotation
                    }
                    putPropertyToGrabBag(u"Upright"_ustr, Any(true));
                }
                /* OOX measures text rotation clockwise in 1/60000th degrees,
                   relative to the containing shape. set*Angle wants degrees counter-clockwise. */
                mpCustomShapePropertiesPtr->setTextPreRotateAngle(-nTextPreRotateAngle / 60000);
                if (nTextAreaRotateAngle != 0)
                    mpCustomShapePropertiesPtr->setTextAreaRotateAngle(-nTextAreaRotateAngle / 60000);

                auto sHorzOverflow = getTextBody()->getTextProperties().msHorzOverflow;
                if (!sHorzOverflow.isEmpty())
                    putPropertyToGrabBag(u"horzOverflow"_ustr, cpo::uno::Any(getTextBody()->getTextProperties().msHorzOverflow));
                if (XML_ellipsis == getTextBody()->getTextProperties().moVertOverflow)
                    putPropertyToGrabBag(u"vertOverflow"_ustr, cpo::uno::Any(u"ellipsis"_ustr));
            }
            else if (moDiagramTextPreRotation)
            {
                // A shape laid out again has no text body yet, use the turn the layout decided.
                mpCustomShapePropertiesPtr->setTextPreRotateAngle(-*moDiagramTextPreRotation
                                                                  / 60000);
            }

            // Note that the script oox/source/drawingml/customshapes/generatePresetsData.pl looks
            // for these ==cscode== and ==csdata== markers, so don't "clean up" these SAL_INFOs
            SAL_INFO("oox.cscode", "==cscode== shape name: '" << msName << "'");
            SAL_INFO("oox.csdata", "==csdata== shape name: '" << msName << "'");

            mpCustomShapePropertiesPtr->pushToPropSet(mxShape, maSize);

            // Consider WordArt
            if (mpTextBody && !mpTextBody->getTextProperties().msPrst.isEmpty()
                && mpTextBody->getTextProperties().msPrst != u"textNoShape")
            {
                bool bFromWordArt(aShapeProps.hasProperty(PROP_FromWordArt)
                                      ? aShapeProps.getProperty(PROP_FromWordArt).get<bool>()
                                      : false);
                FontworkHelpers::putCustomShapeIntoTextPathMode(
                    mxShape, mpCustomShapePropertiesPtr, mpTextBody->getTextProperties().msPrst,
                    bFromWordArt);
            }
        }
        else if( getTextBody() )
            getTextBody()->getTextProperties().pushVertSimulation();

        // tdf#133037: a bit hackish: force Shape to rotate in the opposite direction the camera would rotate
        PropertySet aPropertySet(mxShape);
        if ( !bUseRotationTransform && (nShapeRotateInclCamera !=0) )
        {
            Degree100 nAngle(MSORotateAngleToAPIAngle(nShapeRotateInclCamera));
            aPropertySet.setAnyProperty(PROP_RotateAngle, Any( sal_Int32(nAngle)));
            aPropertySet.setAnyProperty( PROP_HoriOrientPosition, Any( maPosition.X ) );
            aPropertySet.setAnyProperty( PROP_VertOrientPosition, Any( maPosition.Y ) );
        }

        if (rServiceName == "com.sun.star.presentation.GraphicObjectShape")
        {
            // A prompt reaches the object through the CustomPromptText property, not as text; what
            // a slide's placeholder holds is content.
            if (holdsPromptText())
                mpTextBody.reset();

            // The custom geometry of a picture placeholder is the outline it is clipped to. An
            // image shape has no geometry of its own to put it in, so it becomes a clip polygon;
            // making the shape a custom shape instead, as a cropped image does, would cost the
            // placeholder its identity.
            if (auto oClip = lcl_getClipPolygon(*mpCustomShapePropertiesPtr, aShapeRectHmm))
                aPropertySet.setAnyProperty(PROP_GraphicClipPolyPolygon, Any(*oClip));
        }

        // The frame the shape states, kept for the text to be measured against below. It is taken
        // here, once the geometry of the shape is in place, because a shape that is flipped is
        // held as a turn and a mirror, and the frame of a turned shape starts at another corner.
        // A frame taken before the turn names a different place on the page than the same frame
        // taken after it.
        if (SdrObject* pStatedShape = SdrObject::getSdrObjectFromXShape(mxShape))
            aOrigSize = pStatedShape->GetLogicRect();

        // in some cases, we don't have any text body.
        if( mpTextBody && ( !pPlaceholder || !mpTextBody->isEmpty() ) )
        {
            Reference < XText > xText( mxShape, UNO_QUERY );
            if ( xText.is() )   // not every shape is supporting an XText interface (e.g. GroupShape)
            {
                TextCharacterProperties aCharStyleProperties;
                if( const ShapeStyleRef* pFontRef = getShapeStyleRef( XML_fontRef ) )
                {
                    if( pFontRef->mnThemedIdx != 0 )
                    {
                        if( pTheme )
                            if( const TextCharacterProperties* pCharProps = pTheme->getFontStyle( pFontRef->mnThemedIdx ) )
                                aCharStyleProperties.assignUsed( *pCharProps );
                        SAL_INFO("oox.drawingml", "Shape::createAndInsert: use font color");
                        if ( pFontRef->maPhClr.isUsed() )
                        {
                            aCharStyleProperties.maFillProperties.maFillColor = pFontRef->maPhClr;
                            aCharStyleProperties.maFillProperties.moFillType = XML_solidFill;
                        }
                    }
                }
                xText->setString(u""_ustr);
                Reference < XTextCursor > xAt = xText->createTextCursor();
                getTextBody()->insertAt( rFilterBase, xText, xAt, aCharStyleProperties, mpMasterTextListStyle );

                const TextParagraphVector& rParagraphs = getTextBody()->getParagraphs();
                if (!rParagraphs.empty())
                {
                    const std::shared_ptr<TextParagraph>& pParagraph = rParagraphs[0];
                    if (pParagraph->getProperties().getParaAdjust())
                    {
                        style::ParagraphAdjust eAdjust = *pParagraph->getProperties().getParaAdjust();
                        if (eAdjust == style::ParagraphAdjust_CENTER)
                        {
                            // If the first paragraph is centered, then set the para adjustment of
                            // the shape itself to centered as well.
                            aPropertySet.setAnyProperty(PROP_ParaAdjust, cpo::uno::Any(eAdjust));
                        }
                    }

                    // tdf#144092 For empty textboxes push character styles &
                    // endParaRPr into the Shape's properties
                    if (rParagraphs.size() == 1 && pParagraph->getRuns().empty())
                    {
                        TextCharacterProperties aTextCharacterProps{ pParagraph->getCharacterStyle(
                            aCharStyleProperties, *mpMasterTextListStyle,
                            getTextBody()->getTextListStyle()) };
                        aTextCharacterProps.assignUsed(pParagraph->getEndProperties());
                        aTextCharacterProps.pushToPropSet(aPropertySet, rFilterBase);
                    }
                }

                // MS Office has e.g. fill and stroke of WordArt in the character properties,
                // LibreOffice uses shape properties.
                if (!mpTextBody->getTextProperties().msPrst.isEmpty()
                    && mpTextBody->getTextProperties().msPrst != u"textNoShape")
                {
                    lcl_copyCharPropsToShape(mxShape, mpTextBody, rFilterBase);
                }
            }
        }
        else if (mpTextBody && aServiceName == "com.sun.star.presentation.OutlinerShape"
                 && mpMasterTextListStyle && !bPlaceholderWithCustomPrompt)
        {
            // If mpTextBody is not empty, then the insertAt() above inserts formatted text. If it's
            // empty, then we format the existing text of the outliner shape here.
            PushMasterTextListStyleToMasterShapeParagraphs(*mpMasterTextListStyle, mxShape);
        }
        else if (mbTextBox)
        {
            // No drawingML text, but WPS text is expected: save the theme
            // character color on the shape, then.
            if(const ShapeStyleRef* pFontRef = getShapeStyleRef(XML_fontRef))
            {
                ::Color nCharColor = pFontRef->maPhClr.getColor(rGraphicHelper);
                aPropertySet.setAnyProperty(PROP_CharColor, cpo::uno::Any(nCharColor));
            }
        }

        // Set the effects of the shape
        lcl_setShapeEffects(mxShape,
                            aEffectProperties, rGraphicHelper, nFillPhClr,
                            aServiceName == "com.sun.star.drawing.GroupShape");

        // Set text glow effect for shapes
        if (mpTextBody && (!pPlaceholder || !mpTextBody->isEmpty()))
        {
            const TextParagraphVector& rParagraphs = mpTextBody->getParagraphs();
            if (!rParagraphs.empty())
            {
                EffectProperties aTextEffectProperties;
                for (TextParagraphVector::const_iterator aPIt = rParagraphs.begin(), aPEnd = rParagraphs.end(); aPIt != aPEnd; ++aPIt)
                {
                    const TextParagraph& rTextPara = **aPIt;
                    const TextCharacterProperties & rParaProps = rTextPara.getProperties().getTextCharacterProperties();
                    if (rParaProps.getEffectProperties().maGlow.moGlowRad.has_value())
                    {
                        aTextEffectProperties.assignUsed(rParaProps.getEffectProperties());
                        goto found;
                    }
                    else
                    {
                        for (TextRunVector::const_iterator aRIt = rTextPara.getRuns().begin(), aREnd = rTextPara.getRuns().end(); aRIt != aREnd; ++aRIt)
                        {
                            const TextRun& rTextRun = **aRIt;
                            const TextCharacterProperties& rRunrops = rTextRun.getTextCharacterProperties();
                            if (rRunrops.getEffectProperties().maGlow.moGlowRad.has_value())
                            {
                                aTextEffectProperties.assignUsed(rRunrops.getEffectProperties());
                                goto found;
                            }
                        }
                    }
                }

            found:
                if (aTextEffectProperties.maGlow.moGlowRad.has_value())
                {
                    mxShape->setPropertyValue(u"GlowTextEffectRadius"_ustr,
                        cpo::uno::Any(convertEmuToHmm(aTextEffectProperties.maGlow.moGlowRad.value())));
                    mxShape->setPropertyValue(u"GlowTextEffectColor"_ustr,
                        cpo::uno::Any(aTextEffectProperties.maGlow.moGlowColor.getColor(rGraphicHelper)));
                    mxShape->setPropertyValue(u"GlowTextEffectTransparency"_ustr,
                        cpo::uno::Any(aTextEffectProperties.maGlow.moGlowColor.getTransparency()));
                }
            }
        }

        // Set the stroke and fill-color properties of the OLE shape
        if (aServiceName == "com.sun.star.drawing.OLE2Shape" && mxOleObjectInfo
            && !mxOleObjectInfo->maShapeId.isEmpty())
            if (::oox::vml::Drawing* pVmlDrawing = rFilterBase.getVmlDrawing())
                if (const ::oox::vml::ShapeBase* pVmlShape
                    = pVmlDrawing->getShapes().getShapeById(mxOleObjectInfo->maShapeId))
                {
                    // Apply stroke props from the type model of the related VML shape.
                    ShapePropertyMap aPropMap(rFilterBase.getModelObjectHelper());
                    pVmlShape->getTypeModel().maStrokeModel.pushToPropMap(
                        aPropMap, rFilterBase.getGraphicHelper());
                    // And, fill-color properties as well...
                    pVmlShape->getTypeModel().maFillModel.pushToPropMap(
                        aPropMap, rFilterBase.getGraphicHelper());
                    PropertySet(mxShape).setProperties(aPropMap);
                }
    }

    if (mxShape.is())
    {
        finalizeXShape( rFilterBase, rxShapes );

        if (mpTextBody)
        {
            // tdf#151518. The method readjustTextDistances is fix for tdf#148321, but conflicts with
            // text position in some of the SmartArt types in Writer. So exclude Writer here.
            OUString sDocumentService;
            rFilterBase.getMediaDescriptor()[utl::MediaDescriptor::PROP_DOCUMENTSERVICE] >>= sDocumentService;
            if (sDocumentService != u"com.sun.star.text.TextDocument")
                mpTextBody->getTextProperties().readjustTextDistances(mxShape);

            // tdf#156857: ooxml files can have shape size with spAutoFit=true and the first priority of
            // shape size is the fix size even if TextAutoGrowHeight is true.
            bool bAutoHeight = false;
            Reference< XPropertySetInfo > xSetInfo(mxShape->getPropertySetInfo());
            const OUString& rPropName = PropertyMap::getPropertyName(PROP_TextAutoGrowHeight);
            if (xSetInfo.is() && xSetInfo->hasPropertyByName(rPropName))
            {
                cpo::uno::Any aTextAutoGrowHeight = mxShape->getPropertyValue(u"TextAutoGrowHeight"_ustr);
                aTextAutoGrowHeight >>= bAutoHeight;
            }

            SdrObject* pShape = SdrObject::getSdrObjectFromXShape(mxShape);
            if (pShape && bAutoHeight)
            {
                tools::Rectangle aAutoSize = pShape->GetLogicRect();
                // little tolerance same as in \svx\source\svdraw\svdoashp.cxx:AdjustTextFrameWidthAndHeight
                if (!aOrigSize.IsEmpty() && (std::abs(aOrigSize.GetHeight() - aAutoSize.GetHeight()) > 1 ||
                    std::abs(aOrigSize.GetWidth() - aAutoSize.GetWidth()) > 1))
                {
                    pShape->NbcSetLogicRect(aOrigSize, false);
                }
            }
        }
        if (bTextExtrusion)
        {
            // Keep the final model angle so export can apply later rotation changes
            // without changing the imported text camera, including after undo.
            putPropertyToGrabBag(u"OriginalText3DRotateAngle"_ustr,
                                 mxShape->getPropertyValue(u"RotateAngle"_ustr));
        }
    }
    return mxShape;
}

void Shape::keepDiagramDrawing(XmlFilterBase& rFilterBase, const OUString& rFragmentPath)
{
    DiagramHelper_oox* pAdvancedDiagramHelper(getDiagramHelper());
    if (nullptr == pAdvancedDiagramHelper)
        return;

    pAdvancedDiagramHelper->setOOXDomValue(
        svx::diagram::DomMapFlag::OOXDrawing,
        cpo::uno::Any(rFilterBase.importFragment(rFragmentPath)));
    pAdvancedDiagramHelper->setOOXDomValue(
        svx::diagram::DomMapFlag::OOXDrawingImageRels,
        cpo::uno::Any(resolveRelationshipsOfTypeFromOfficeDoc(rFilterBase, rFragmentPath, u"image")));
    pAdvancedDiagramHelper->setOOXDomValue(
        svx::diagram::DomMapFlag::OOXDrawingHlinkRels,
        cpo::uno::Any(resolveRelationshipsOfTypeFromOfficeDoc(rFilterBase, rFragmentPath, u"hlink")));
}

void Shape::convertSmartArtToMetafile(XmlFilterBase const & rFilterBase)
{
    try
    {
        Reference<XPropertySet> xSet(mxShape, UNO_QUERY_THROW);

        xSet->setPropertyValue(u"MoveProtect"_ustr, Any(true));
        xSet->setPropertyValue(u"SizeProtect"_ustr, Any(true));

        // Replace existing shapes with a new Graphic Object rendered
        // from them
        Reference<XShape> xShape(renderDiagramToGraphic(rFilterBase));
        Reference<XShapes> xShapes(mxShape, UNO_QUERY_THROW);
        tools::Rectangle aBackgroundRect
            = SdrObject::getSdrObjectFromXShape(
                  Reference<XShape>(xShapes->getShapeByIndex(0), UNO_SET_THROW))
                  ->GetLogicRect();
        while (xShapes->hasElements())
            xShapes->remove(Reference<XShape>(xShapes->getShapeByIndex(0), UNO_SET_THROW));
        xShapes->add(xShape);
        SdrObject::getSdrObjectFromXShape(
            Reference<XShape>(xShapes->getShapeByIndex(0), UNO_SET_THROW))
            ->NbcSetLogicRect(aBackgroundRect);
    }
    catch (const cpo::uno::Exception&)
    {
        TOOLS_WARN_EXCEPTION("oox.drawingml", "Shape::convertSmartArtToMetafile");
    }
}

Reference < XShape > Shape::renderDiagramToGraphic( XmlFilterBase const & rFilterBase )
{
    Reference< XShape > xShape;

    try
    {
        if( nullptr != getDiagramHelper() )
        // if( !maDiagramDoms.hasElements() )
            return xShape;

        // Stream in which to place the rendered shape
        SvMemoryStream aTempStream;
        Reference < io::XStream > xStream( new utl::OStreamWrapper( aTempStream ) );
        Reference < io::XOutputStream > xOutputStream( xStream->getOutputStream() );

        // Size of the rendering
        awt::Size aActualSize = mxShape->getSize();
        Size aResolution(Application::GetDefaultDevice()->LogicToPixel(Size(100, 100), MapMode(MapUnit::MapCM)));
        double fPixelsPer100thmm = static_cast < double > ( aResolution.Width() ) / 100000.0;
        awt::Size aSize( static_cast < sal_Int32 > ( ( fPixelsPer100thmm * aActualSize.Width ) + 0.5 ),
                         static_cast < sal_Int32 > ( ( fPixelsPer100thmm * aActualSize.Height ) + 0.5 ) );

        Sequence< PropertyValue > aFilterData{
            comphelper::makePropertyValue(u"PixelWidth"_ustr, aSize.Width),
            comphelper::makePropertyValue(u"PixelHeight"_ustr, aSize.Height),
            comphelper::makePropertyValue(u"LogicalWidth"_ustr, aActualSize.Width),
            comphelper::makePropertyValue(u"LogicalHeight"_ustr, aActualSize.Height)
        };

        Sequence < PropertyValue > aDescriptor{
            comphelper::makePropertyValue(u"OutputStream"_ustr, xOutputStream),
            comphelper::makePropertyValue(u"FilterName"_ustr, u"SVM"_ustr), // Rendering format
            comphelper::makePropertyValue(u"FilterData"_ustr, aFilterData)
        };

        Reference < lang::XComponent > xSourceDoc( mxShape, UNO_QUERY_THROW );
        Reference < XGraphicExportFilter > xGraphicExporter = GraphicExportFilter::create( rFilterBase.getComponentContext() );
        xGraphicExporter->setSourceDocument( xSourceDoc );
        xGraphicExporter->filter( aDescriptor );

        aTempStream.Seek( STREAM_SEEK_TO_BEGIN );

        Graphic aGraphic;
        GraphicFilter aFilter;
        if ( aFilter.ImportGraphic( aGraphic, u"", aTempStream, GRFILTER_FORMAT_NOTFOUND, nullptr, GraphicFilterImportFlags::NONE ) != ERRCODE_NONE )
        {
            SAL_WARN( "oox.drawingml", "Shape::renderDiagramToGraphic: Unable to import rendered stream into graphic object" );
            return xShape;
        }

        Reference < graphic::XGraphic > xGraphic( aGraphic.GetXGraphic() );
        Reference < lang::XMultiServiceFactory > xServiceFact( rFilterBase.getModel(), UNO_QUERY_THROW );
        xShape.set( xServiceFact->createInstance( u"com.sun.star.drawing.GraphicObjectShape"_ustr ), UNO_QUERY_THROW );
        Reference < XPropertySet > xPropSet( xShape, UNO_QUERY_THROW );
        xPropSet->setPropertyValue(  u"Graphic"_ustr, Any( xGraphic ) );
        xPropSet->setPropertyValue(  u"MoveProtect"_ustr, Any( true ) );
        xPropSet->setPropertyValue(  u"SizeProtect"_ustr, Any( true ) );
        xPropSet->setPropertyValue(  u"Name"_ustr, Any( u"RenderedShapes"_ustr ) );
    }
    catch( const Exception& )
    {
        TOOLS_WARN_EXCEPTION( "oox.drawingml", "Shape::renderDiagramToGraphic" );
    }

    return xShape;
}

void Shape::setTextBody(const TextBodyPtr & pTextBody)
{
    mpTextBody = pTextBody;
}

void Shape::setMasterTextListStyle( const TextListStylePtr& pMasterTextListStyle )
{
    SAL_INFO("oox.drawingml", "Shape::setMasterTextListStyle: Set master text list style to shape id='" << msId << "'");

    mpMasterTextListStyle = pMasterTextListStyle;
}

OUString Shape::finalizeServiceName( XmlFilterBase& rFilter, const OUString& rServiceName, const awt::Rectangle& rShapeRect )
{
    OUString aServiceName = rServiceName;
    switch( meFrameType )
    {
        case FRAMETYPE_OLEOBJECT:
        {
            awt::Size aOleSize( rShapeRect.Width, rShapeRect.Height );
            if( rFilter.getOleObjectHelper().importOleObject( maShapeProperties, *mxOleObjectInfo, aOleSize ) )
                aServiceName = u"com.sun.star.drawing.OLE2Shape"_ustr;

            // get the path to the representation graphic
            OUString aGraphicPath;
            if( !mxOleObjectInfo->maShapeId.isEmpty() )
                if( ::oox::vml::Drawing* pVmlDrawing = rFilter.getVmlDrawing() )
                    if( const ::oox::vml::ShapeBase* pVmlShape = pVmlDrawing->getShapes().getShapeById( mxOleObjectInfo->maShapeId ) )
                        aGraphicPath = pVmlShape->getGraphicPath();

            // import and store the graphic
            if( !aGraphicPath.isEmpty() )
            {
                // Transfer shape's width and height to graphicsfilter (can be used by WMF/EMF)
                WmfExternal aExtHeader;
                aExtHeader.mapMode = 8; // MM_ANISOTROPIC
                aExtHeader.xExt = rShapeRect.Width;
                aExtHeader.yExt = rShapeRect.Height;

                Reference< graphic::XGraphic > xGraphic = rFilter.getGraphicHelper().importEmbeddedGraphic( aGraphicPath, &aExtHeader );
                if( xGraphic.is() )
                    maShapeProperties.setProperty(PROP_Graphic, xGraphic);
            }
        }
        break;

        default:;
    }
    return aServiceName;
}

void Shape::finalizeXShape( XmlFilterBase& rFilter, const Reference< XShapes >& rxShapes )
{
    switch( meFrameType )
    {
        case FRAMETYPE_CHART:
        {
            OSL_ENSURE( !mxChartShapeInfo->maFragmentPath.isEmpty(), "Shape::finalizeXShape - missing chart fragment" );
            if( mxShape.is() && !mxChartShapeInfo->maFragmentPath.isEmpty() ) try
            {
                // set the chart2 OLE class ID at the OLE shape
                PropertySet aShapeProp( mxShape );
                aShapeProp.setProperty( PROP_CLSID, u"12dcae26-281f-416f-a234-c3086127382e"_ustr );

                // get the XModel interface of the embedded object from the OLE shape
                Reference< frame::XModel > xDocModel;
                aShapeProp.getProperty( xDocModel, PROP_Model );
                Reference< chart2::XChartDocument > xChartDoc( xDocModel, UNO_QUERY_THROW );

                // load the chart data from the XML fragment
#if ENABLE_WASM_STRIP_CHART
                (void) rFilter;
                (void) rxShapes;
#else
                // WASM_CHART change
                // TODO: Instead of using convertFromModel an alternative may be
                // added to convert not to Chart/OLE SdrObejct, but to GraphicObject
                // with the Chart visualization. There should be a preview available
                // in the imported chart data
                bool bMSO2007Doc = rFilter.isMSO2007Document();
                chart::ChartSpaceModel aModel(bMSO2007Doc);
                oox::ppt::PowerPointImport* pPowerPointImport
                    = dynamic_cast<oox::ppt::PowerPointImport*>(&rFilter);

                ClrMapPtr pClrMap; // The original color map
                if (pPowerPointImport)
                {
                    // Use a copy of current color map, which the fragment may override locally
                    pClrMap = pPowerPointImport->getActualSlidePersist()->getClrMap();
                    aModel.mpClrMap = pClrMap ? std::make_shared<ClrMap>(*pClrMap)
                                              : std::make_shared<ClrMap>();
                    pPowerPointImport->getActualSlidePersist()->setClrMap(aModel.mpClrMap);
                }

                rtl::Reference<chart::ChartSpaceFragment> pChartSpaceFragment = new chart::ChartSpaceFragment(
                        rFilter, mxChartShapeInfo->maFragmentPath, aModel );
                rFilter.importFragment( pChartSpaceFragment );

                // The DOCX import keeps the chart data parts in its own way, and a spreadsheet's
                // chart data is in its sheets.
                if (pPowerPointImport && !aModel.maSheetPath.isEmpty())
                    rFilter.importChartEmbedding(aModel.maSheetPath);

                // Import styles file.
                // Create the styles path from the path to the chart*.xml file
                sal_Int32 nLastSlash = mxChartShapeInfo->maFragmentPath.lastIndexOf('/');
                const sal_Unicode *pFPath = mxChartShapeInfo->maFragmentPath.getStr();
                OUString sStylePath(pFPath, nLastSlash + 1);
                OUString sFullPath(pFPath);
                sStylePath += u"style"_ustr;
                OUString sChartFName(sFullPath.copy(nLastSlash + 1, sFullPath.getLength() - nLastSlash - 1));
                OUString sTail;
                // Verify that the path is the way we expect it, and extract the
                // end bit. Don't put the startsWith() call inside an assert,
                // because we don't want it optimized away.
                const bool bWellFormed = sChartFName.startsWith(std::u16string_view(u"chart"), &sTail);
                if (!bWellFormed) {
                    assert(false);
                }
                // We should have something of the form 'chart1234.xml'. We
                // want to get the numeric ('1234') part, since it should be
                // the same for the style file.
                sal_Int32 nPeriod = sTail.indexOf('.');
                OUString sNumber(sTail.copy(0, nPeriod));

                sStylePath += sNumber;
                sStylePath += u".xml"_ustr;

                chart::StyleModel aStyleModel;
                rtl::Reference<chart::StyleFragment> pStyleFragment = new chart::StyleFragment(
                        rFilter, sStylePath, aStyleModel );
                rFilter.importFragment( pStyleFragment );

                // Import colors file.
                OUString sColorPath(pFPath, nLastSlash + 1);
                sColorPath += u"colors"_ustr;
                sChartFName = sFullPath.copy(nLastSlash + 1, sFullPath.getLength() - nLastSlash - 1);
                sColorPath += sNumber;
                sColorPath += u".xml"_ustr;

                chart::ColorStyleModel aColorsModel;
                rtl::Reference<chart::ColorsFragment> pColorsFragment =
                    new chart::ColorsFragment( rFilter, sColorPath, aColorsModel );
                rFilter.importFragment( pColorsFragment );


                // The original theme.
                ThemePtr pTheme;
                const OUString aThemeOverrideFragmentPath( pChartSpaceFragment->
                        getFragmentPathFromFirstTypeFromOfficeDoc(u"themeOverride") );

                if (!aThemeOverrideFragmentPath.isEmpty() && pPowerPointImport)
                {
                    // Handle theme override.
                    uno::Reference< xml::sax::XFastSAXSerializable > xDoc(
                            rFilter.importFragment(aThemeOverrideFragmentPath), uno::UNO_QUERY_THROW);
                    pTheme = pPowerPointImport->getActualSlidePersist()->getTheme();
                    auto pThemeOverride = std::make_shared<Theme>(*pTheme);

                    // A copy of a theme keeps pointing at the one set of colours it was made
                    // from, so the chart is given a set of its own to override. The page and the
                    // master it belongs to keep the colours they had.
                    if (pTheme->getTheme())
                        pThemeOverride->setTheme(
                            std::make_shared<model::Theme>(*pTheme->getTheme()));

                    rFilter.importFragment(
                        new ThemeOverrideFragmentHandler(rFilter, aThemeOverrideFragmentPath, *pThemeOverride, *pThemeOverride->getTheme()),
                        xDoc);
                    pPowerPointImport->getActualSlidePersist()->setTheme(pThemeOverride);

                    // The colour scheme a chart carries of its own is kept beside the chart, so
                    // that a colour the chart states by name resolves against the same scheme
                    // after the document is written out again.
                    putPropertyToGrabBag(
                        u"ChartThemeOverride"_ustr,
                        Any(model::theme::createXTheme(pThemeOverride->getTheme())));
                }

                // convert imported chart model to chart document
                Reference< drawing::XShapes > xExternalPage;
                if( !mxChartShapeInfo->mbEmbedShapes )
                    xExternalPage = rxShapes;

                // There are several calls to rFilter.getChartConverter() here.
                // Doing just one call and storing the result, as in
                //     chart::ChartConverter *pChartConv = rFilter.getChartConverter();
                // *doesn't work* (tests crash).
                if( rFilter.getChartConverter() )
                {
                    rFilter.getChartConverter()->convertFromModel( rFilter, aModel, xChartDoc, xExternalPage, mxShape->getPosition(), mxShape->getSize() );
                    if( !xChartDoc->hasInternalDataProvider() )
                    {
                        Reference< chart2::data::XDataReceiver > xDataRec( xChartDoc, UNO_QUERY );
                        Reference< chart2::data::XDataSource > xData = xDataRec->getUsedData();
                        if( !xData->getDataSequences().hasElements() || !xData->getDataSequences()[0]->getValues().is() ||
                                !xData->getDataSequences()[0]->getValues()->getData().hasElements() )
                        {
                            rFilter.useInternalChartDataTable( true );
                            rFilter.getChartConverter()->convertFromModel( rFilter, aModel, xChartDoc, xExternalPage, mxShape->getPosition(), mxShape->getSize() );
                            rFilter.useInternalChartDataTable( false );
                        }
                    }

                }

                // convert chart style model to docmodel style data
                Reference<com::sun::star::chart2::XChartStyle> xStyle = xChartDoc->getStyles();
                oox::drawingml::chart::ChartStyleConverter::convertFromModel(rFilter, aStyleModel, xStyle);
                // convert color style model to docmodel colors data
                Reference<com::sun::star::chart2::XChartColorStyle> xCStyle = xChartDoc->getColorStyles();
                oox::drawingml::chart::ChartColorStyleConverter::convertFromModel(rFilter, aColorsModel, xCStyle);

                if (pPowerPointImport)
                {
                    if (!aThemeOverrideFragmentPath.isEmpty())
                    {
                        // Restore the original theme.
                        pPowerPointImport->getActualSlidePersist()->setTheme(pTheme);
                    }

                    // The chart states the colours it uses by name, and maps each name to a slot
                    // of the theme its own way. The map is kept beside the chart, so that the
                    // same names stand for the same slots once the document has been written out
                    // again.
                    if (aModel.mpClrMap)
                        putPropertyToGrabBag(u"ChartColorMapOverride"_ustr,
                                             Any(lcl_colorMapToProperties(*aModel.mpClrMap)));

                    // Restore the original color map
                    pPowerPointImport->getActualSlidePersist()->setClrMap(std::move(pClrMap));
                }
#endif
            }
            catch( cpo::uno::Exception& )
            {
            }
        }
        break;

        default:;
    }
}

void Shape::putPropertyToGrabBag( const OUString& sPropertyName, const Any& aPropertyValue )
{
    PropertyValue aNewProperty;
    aNewProperty.Name = sPropertyName;
    aNewProperty.Value = aPropertyValue;
    putPropertyToGrabBag( aNewProperty );
}

void Shape::putPropertyToGrabBag( const PropertyValue& pProperty )
{
    Reference< XPropertySetInfo > xSetInfo( mxShape->getPropertySetInfo() );
    const OUString aGrabBagPropName = UNO_NAME_MISC_OBJ_INTEROPGRABBAG;
    if( mxShape.is() && xSetInfo.is() && xSetInfo->hasPropertyByName( aGrabBagPropName ) )
    {
        Sequence< PropertyValue > aGrabBag;
        mxShape->getPropertyValue( aGrabBagPropName ) >>= aGrabBag;

        sal_Int32 length = aGrabBag.getLength();
        aGrabBag.realloc( length + 1 );
        aGrabBag.getArray()[length] = pProperty;

        mxShape->setPropertyValue( aGrabBagPropName, Any( aGrabBag ) );
    }
}

void Shape::putPropertiesToGrabBag( const Sequence< PropertyValue >& aProperties )
{
    Reference< XPropertySetInfo > xSetInfo( mxShape->getPropertySetInfo() );
    const OUString aGrabBagPropName = UNO_NAME_MISC_OBJ_INTEROPGRABBAG;
    if( !(mxShape.is() && xSetInfo.is() && xSetInfo->hasPropertyByName( aGrabBagPropName )) )
        return;

    // get existing grab bag
    Sequence< PropertyValue > aGrabBag;
    mxShape->getPropertyValue( aGrabBagPropName ) >>= aGrabBag;

    std::vector<PropertyValue> aVec;
    aVec.reserve(aProperties.getLength());

    // put the new items
    std::transform(aProperties.begin(), aProperties.end(), std::back_inserter(aVec),
        [](const PropertyValue& rProp) {
            PropertyValue aProp;
            aProp.Name = rProp.Name;
            aProp.Value = rProp.Value;
            return aProp;
        });

    // put it back to the shape
    mxShape->setPropertyValue( aGrabBagPropName, Any( comphelper::concatSequences(aGrabBag, aVec) ) );
}

FillProperties Shape::getActualFillProperties(const Theme* pTheme, const FillProperties* pParentShapeFillProps) const
{
    FillProperties aFillProperties;
    aFillProperties.moFillType = XML_noFill;

    // Reference shape properties
    aFillProperties.assignUsed( *mpShapeRefFillPropPtr );

    // Theme
    if( pTheme != nullptr )
    {
        if( const ShapeStyleRef* pFillRef = getShapeStyleRef( XML_fillRef ) )
        {
            if( const FillProperties* pFillProps = pTheme->getFillStyle( pFillRef->mnThemedIdx ) )
                aFillProperties.assignUsed( *pFillProps );
        }
    }

    // Properties specified directly for this shape
    aFillProperties.assignUsed(getFillProperties());

    // Parent shape's properties
    if ( pParentShapeFillProps != nullptr)
        if( getFillProperties().moFillType.has_value() && getFillProperties().moFillType.value() == XML_grpFill )
            aFillProperties.assignUsed( *pParentShapeFillProps );

    return aFillProperties;
}

LineProperties Shape::getActualLineProperties(const Theme* pTheme) const
{
    LineProperties aLineProperties;
    aLineProperties.maLineFill.moFillType = XML_noFill;

    // Reference shape properties
    aLineProperties.assignUsed( *mpShapeRefLinePropPtr );

    // Theme
    if( pTheme != nullptr )
    {
        if( const ShapeStyleRef* pLineRef = getShapeStyleRef( XML_lnRef ) )
        {
            if( const LineProperties* pLineProps = pTheme->getLineStyle( pLineRef->mnThemedIdx ) )
                aLineProperties.assignUsed( *pLineProps );
        }
    }

    // Properties specified directly for this shape
    aLineProperties.assignUsed( getLineProperties() );

    return aLineProperties;
}

EffectProperties Shape::getActualEffectProperties(const Theme* pTheme) const
{
    EffectProperties aEffectProperties;

    // Reference shape properties
    aEffectProperties.assignUsed( *mpShapeRefEffectPropPtr );

    // Theme
    if( pTheme != nullptr )
    {
        if( const ShapeStyleRef* pEffectRef = getShapeStyleRef( XML_effectRef ) )
        {
            if( const EffectProperties* pEffectProps = pTheme->getEffectStyle( pEffectRef->mnThemedIdx ) )
                aEffectProperties.assignUsed( *pEffectProps );
        }
    }

    // Properties specified directly for this shape
    aEffectProperties.assignUsed ( getEffectProperties() );

    // The shadow of the group the shape is in, when the shape casts none of its own. CT_EffectList
    // orders its effects, and an outer shadow comes before a preset shadow, a reflection and a soft
    // edge, so the stored effects keep that order.
    if (mpGroupShadowPtr && !lcl_getOuterShadow(aEffectProperties))
    {
        aEffectProperties.maShadow.assignUsed(mpGroupShadowPtr->maShadow);
        aEffectProperties.maEffects.moOuterShadow = mpGroupShadowPtr->maEffects.moOuterShadow;
        auto& rEffects = aEffectProperties.m_Effects;
        auto itLater = std::find_if(rEffects.begin(), rEffects.end(), [](auto const& pEffect) {
            return pEffect->msName == "prstShdw" || pEffect->msName == "reflection"
                   || pEffect->msName == "softEdge";
        });
        for (auto const& pEffect : mpGroupShadowPtr->m_Effects)
            itLater = std::next(rEffects.insert(itLater, std::make_unique<Effect>(*pEffect)));
    }

    return aEffectProperties;
}

cpo::uno::Sequence< cpo::uno::Sequence< cpo::uno::Any > >  Shape::resolveRelationshipsOfTypeFromOfficeDoc(core::XmlFilterBase& rFilter, const OUString& sFragment, std::u16string_view sType )
{
    cpo::uno::Sequence< cpo::uno::Sequence< cpo::uno::Any > > xRelListTemp;
    sal_Int32 counter = 0;

    core::RelationsRef xRels = rFilter.importRelations( sFragment );
    if ( xRels )
    {
        if (sType == u"image")
        {
            core::RelationsRef xImageRels = xRels->getRelationsFromTypeFromOfficeDoc(sType);
            if (xImageRels)
            {
                xRelListTemp.realloc(xImageRels->size());
                auto pxRelListTemp = xRelListTemp.getArray();
                for (auto const& imageRel : *xImageRels)
                {
                    cpo::uno::Sequence<cpo::uno::Any> diagramRelTuple(2);
                    auto pdiagramRelTuple = diagramRelTuple.getArray();
                    // diagramDataRelTuple[0] => RID,
                    // diagramDataRelTuple[1] => XGraphic
                    OUString sRelId = imageRel.second.maId;

                    pdiagramRelTuple[0] <<= sRelId;
                    OUString sTarget = xImageRels->getFragmentPathFromRelId(sRelId);

                    // changed to no longer hold binary data of graphic, but XGraphic directly
                    uno::Reference<graphic::XGraphic> xGraphic = rFilter.getGraphicHelper().importEmbeddedGraphic(sTarget);
                    if (xGraphic)
                        pdiagramRelTuple[1] <<= xGraphic;

                    pxRelListTemp[counter] = std::move(diagramRelTuple);
                    ++counter;
                }
            }
        }
        else if (sType == u"hlink")
        {
            // Hyperlink can be internal or external
            core::RelationsRef xSlideRels = xRels->getRelationsFromTypeFromOfficeDoc(u"slide");
            core::RelationsRef xHlinkRels = xRels->getRelationsFromTypeFromOfficeDoc(u"hyperlink");

            sal_Int32 totalSize
                = (xSlideRels ? xSlideRels->size() : 0) + (xHlinkRels ? xHlinkRels->size() : 0);
            xRelListTemp.realloc(totalSize);
            auto pxRelListTemp = xRelListTemp.getArray();

            // Helper to create relation tuple
            auto addRelation = [&](const auto& rel, const OUString& relType)
            {
                cpo::uno::Sequence<cpo::uno::Any> tuple(3);
                auto pTuple = tuple.getArray();
                pTuple[0] <<= rel.second.maId;
                pTuple[1] <<= rel.second.maTarget;
                pTuple[2] <<= relType;
                pxRelListTemp[counter++] = std::move(tuple);
            };

            if (xSlideRels)
            {
                for (auto const& slideRel : *xSlideRels)
                    addRelation(slideRel, u"slide"_ustr);
            }
            if (xHlinkRels)
            {
                for (auto const& hlinkRel : *xHlinkRels)
                    addRelation(hlinkRel, u"hyperlink"_ustr);
            }
        }
        xRelListTemp.realloc(counter);
    }
    return xRelListTemp;
}

void Shape::cloneFillProperties()
{
    auto pFillProperties = std::make_shared<FillProperties>();
    pFillProperties->assignUsed(*mpFillPropertiesPtr);
    mpFillPropertiesPtr = std::move(pFillProperties);
}

void Shape::cloneLineProperties()
{
    auto pLineProperties = std::make_shared<LineProperties>();
    pLineProperties->assignUsed(*mpLinePropertiesPtr);
    mpLinePropertiesPtr = std::move(pLineProperties);
}
}

/* vim:set shiftwidth=4 softtabstop=4 expandtab: */
