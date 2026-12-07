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

#include <ChartTypeDialogController.hxx>
#include <ChartTypeManager.hxx>
#include <ChartTypeTemplate.hxx>
#include <ResId.hxx>
#include <strings.hrc>
#include <bitmaps.hlst>
#include <DataSeries.hxx>
#include <DataSeriesHelper.hxx>
#include <Diagram.hxx>
#include <ControllerLockGuard.hxx>
#include <AxisHelper.hxx>
#include <unonames.hxx>
#include <BaseCoordinateSystem.hxx>
#include <ChartModel.hxx>

#include <com/sun/star/chart2/DataPointGeometry3D.hpp>

#include <vcl/image.hxx>
#include <vcl/settings.hxx>
#include <vcl/virdev.hxx>

#include <comphelper/diagnose_ex.hxx>

namespace chart
{
using namespace ::com::sun::star;
using namespace ::com::sun::star::chart2;
using namespace ::cpo;

namespace {
void lcl_appendSubType(weld::IconView& rIV, const OUString& rId, const OUString& rText,
                       Bitmap aBmp)
{
    rIV.append(rId, rText, &aBmp);
}
}

ChartTypeParameter::ChartTypeParameter()
                    : nSubTypeIndex( 1 )
                    , bXAxisWithValues( false )
                    , b3DLook( false )
                    , bSymbols( true )
                    , bLines( true )
                    , eStackMode( GlobalStackMode_NONE )
                    , eCurveStyle( CurveStyle_LINES )
                    , nCurveResolution(20)
                    , nSplineOrder(3)
                    , nGeometry3D(DataPointGeometry3D::CUBOID)
                    , eThreeDLookScheme(ThreeDLookScheme::ThreeDLookScheme_Realistic)
                    , bSortByXValues(false)
                    , mbRoundedEdge(false)
{
}

ChartTypeParameter::ChartTypeParameter( sal_Int32 SubTypeIndex, bool HasXAxisWithValues
                    ,  bool Is3DLook,  GlobalStackMode nStackMode
                    , bool HasSymbols, bool HasLines
                    , CurveStyle nCurveStyle )
                    : nSubTypeIndex( SubTypeIndex )
                    , bXAxisWithValues( HasXAxisWithValues )
                    , b3DLook( Is3DLook )
                    , bSymbols( HasSymbols )
                    , bLines( HasLines )
                    , eStackMode( nStackMode )
                    , eCurveStyle( nCurveStyle )
                    , nCurveResolution(20)
                    , nSplineOrder(3)
                    , nGeometry3D(DataPointGeometry3D::CUBOID)
                    , eThreeDLookScheme(ThreeDLookScheme::ThreeDLookScheme_Realistic)
                    , bSortByXValues(false)
                    , mbRoundedEdge(false)
{
}

bool ChartTypeParameter::mapsToSameService( const ChartTypeParameter& rParameter ) const
{
    return mapsToSimilarService( rParameter, 0 );
}
bool ChartTypeParameter::mapsToSimilarService( const ChartTypeParameter& rParameter, sal_Int32 nTheHigherTheLess ) const
{
    sal_Int32 nMax=7;
    if(nTheHigherTheLess>nMax)
        return true;
    if( bXAxisWithValues!=rParameter.bXAxisWithValues )
        return nTheHigherTheLess>nMax-1;
    if( b3DLook!=rParameter.b3DLook )
        return nTheHigherTheLess>nMax-2;
    if( eStackMode!=rParameter.eStackMode )
        return nTheHigherTheLess>nMax-3;
    if( nSubTypeIndex!=rParameter.nSubTypeIndex )
        return nTheHigherTheLess>nMax-4;
    if( bSymbols!=rParameter.bSymbols )
        return nTheHigherTheLess>nMax-5;
    if( bLines!=rParameter.bLines )
        return nTheHigherTheLess>nMax-6;
    return true;
}

ChartTypeDialogController::ChartTypeDialogController()
    : bSupportsXAxisWithValues(false)
    , bSupports3D(true)
{
}

ChartTypeDialogController::~ChartTypeDialogController()
{
}

bool ChartTypeDialogController::isSubType( const OUString& rServiceName )
{
    const tTemplateServiceChartTypeParameterMap& rTemplateMap = getTemplateMap();
    tTemplateServiceChartTypeParameterMap::const_iterator aIt( rTemplateMap.find( rServiceName ));
    return aIt != rTemplateMap.end();
}
ChartTypeParameter ChartTypeDialogController::getChartTypeParameterForService(
                                                    const OUString& rServiceName
                                                    , const uno::Reference< beans::XPropertySet >& xTemplateProps )
{
    ChartTypeParameter aRet;
    const tTemplateServiceChartTypeParameterMap& rTemplateMap = getTemplateMap();
    tTemplateServiceChartTypeParameterMap::const_iterator aIt( rTemplateMap.find( rServiceName ));
    if( aIt != rTemplateMap.end())
        aRet = (*aIt).second;
    if( xTemplateProps.is() )
    {
        try
        {
            xTemplateProps->getPropertyValue( CHART_UNONAME_CURVE_STYLE ) >>= aRet.eCurveStyle;
            xTemplateProps->getPropertyValue( CHART_UNONAME_CURVE_RESOLUTION ) >>= aRet.nCurveResolution;
            xTemplateProps->getPropertyValue( CHART_UNONAME_SPLINE_ORDER ) >>= aRet.nSplineOrder;
        }
        catch( cpo::uno::Exception & ex )
        {
            //not all templates need to support CurveStyle, CurveResolution or SplineOrder
            ex.Context.is();//to have debug information without compilation warnings
        }

        try
        {
            xTemplateProps->getPropertyValue( u"Geometry3D"_ustr ) >>= aRet.nGeometry3D;
        }
        catch( cpo::uno::Exception& ex )
        {
            //not all templates need to support Geometry3D
            ex.Context.is();//to have debug information without compilation warnings
        }
    }
    return aRet;
}
void ChartTypeDialogController::adjustSubTypeAndEnableControls( ChartTypeParameter& /*rParameter*/ )
{
}
void ChartTypeDialogController::adjustParameterToSubType( ChartTypeParameter& rParameter )
{
    switch( rParameter.nSubTypeIndex )
    {
        case 2:
            rParameter.eStackMode=GlobalStackMode_STACK_Y;
            break;
        case 3:
            rParameter.eStackMode=GlobalStackMode_STACK_Y_PERCENT;
            break;
        case 4:
            rParameter.eStackMode=GlobalStackMode_STACK_Z;
            break;
        default:
            rParameter.eStackMode=GlobalStackMode_NONE;
            break;
    }
}
void ChartTypeDialogController::adjustParameterToMainType( ChartTypeParameter& rParameter )
{
    bool bFoundSomeMatch=false;

    rParameter.bXAxisWithValues = bSupportsXAxisWithValues;
    if( rParameter.b3DLook && !bSupports3D )
        rParameter.b3DLook = false;
    if(!rParameter.b3DLook && rParameter.eStackMode==GlobalStackMode_STACK_Z)
        rParameter.eStackMode = GlobalStackMode_NONE;

    const tTemplateServiceChartTypeParameterMap& rMap = getTemplateMap();
    for( sal_Int32 nMatchPrecision=0; nMatchPrecision<7 && !bFoundSomeMatch; nMatchPrecision++ )
    {
        for (auto const& elem : rMap)
        {
            if( rParameter.mapsToSimilarService( elem.second, nMatchPrecision ) )
            {
                //remind some values
                ThreeDLookScheme aScheme = rParameter.eThreeDLookScheme;
                sal_Int32        nCurveResolution = rParameter.nCurveResolution;
                sal_Int32        nSplineOrder = rParameter.nSplineOrder;
                CurveStyle       eCurveStyle = rParameter.eCurveStyle;
                sal_Int32        nGeometry3D = rParameter.nGeometry3D;
                bool             bSortByXValues = rParameter.bSortByXValues;
                bool bRoundedEdge = rParameter.mbRoundedEdge;

                rParameter = elem.second;

                //some values should not be changed with charttype
                rParameter.eThreeDLookScheme = aScheme;
                rParameter.nCurveResolution = nCurveResolution;
                rParameter.nSplineOrder =nSplineOrder;
                rParameter.eCurveStyle = eCurveStyle;
                rParameter.nGeometry3D = nGeometry3D;
                rParameter.bSortByXValues = bSortByXValues;
                rParameter.mbRoundedEdge = bRoundedEdge;

                bFoundSomeMatch = true;
                break;
            }
        }
    }
    if(!bFoundSomeMatch)
    {
        if(!rMap.empty())
            rParameter = (*rMap.begin()).second;
        else
            rParameter = ChartTypeParameter();
    }
}
OUString ChartTypeDialogController::getServiceNameForParameter( const ChartTypeParameter& rParameter ) const
{
    ChartTypeParameter aParameter(rParameter);
    if( aParameter.bXAxisWithValues )
        aParameter.eStackMode = GlobalStackMode_NONE;
    if(!aParameter.b3DLook && aParameter.eStackMode==GlobalStackMode_STACK_Z)
        aParameter.eStackMode = GlobalStackMode_NONE;
    const tTemplateServiceChartTypeParameterMap& rMap = getTemplateMap();
    for (auto const& elem : rMap)
    {
        if( aParameter.mapsToSameService(elem.second) )
            return elem.first;
    }

    OSL_FAIL( "ChartType not implemented yet - use fallback to similar type" );
    for( sal_Int32 nMatchPrecision=1; nMatchPrecision<8; nMatchPrecision++ )
    {
        for (auto const& elem : rMap)
        {
            if( aParameter.mapsToSimilarService(elem.second, nMatchPrecision) )
                return elem.first;
        }
    }
    return OUString();
}
rtl::Reference< ChartTypeTemplate > ChartTypeDialogController::getCurrentTemplate(
    const ChartTypeParameter& rParameter
    , const rtl::Reference< ChartTypeManager >& xTemplateManager ) const
{
    rtl::Reference< ChartTypeTemplate > xTemplate;

    OUString aServiceName( getServiceNameForParameter( rParameter ) );
    if(!aServiceName.isEmpty() && xTemplateManager.is())
    {
        xTemplate = xTemplateManager->createTemplate( aServiceName );
        if(xTemplate.is())
        {
            uno::Reference< beans::XPropertySet > xTemplateProps( static_cast<cppu::OWeakObject*>(xTemplate.get()), uno::UNO_QUERY );
            if(xTemplateProps.is())
            {
                try
                {
                    xTemplateProps->setPropertyValue( CHART_UNONAME_CURVE_STYLE , cpo::uno::Any(rParameter.eCurveStyle) );
                    xTemplateProps->setPropertyValue( CHART_UNONAME_CURVE_RESOLUTION , cpo::uno::Any(rParameter.nCurveResolution) );
                    xTemplateProps->setPropertyValue( CHART_UNONAME_SPLINE_ORDER , cpo::uno::Any(rParameter.nSplineOrder) );
                }
                catch( cpo::uno::Exception & ex )
                {
                    //not all templates need to support CurveStyle, CurveResolution or SplineOrder
                    ex.Context.is();//to have debug information without compilation warnings
                }
                try
                {
                    xTemplateProps->setPropertyValue( u"Geometry3D"_ustr , cpo::uno::Any(rParameter.nGeometry3D) );
                }
                catch( cpo::uno::Exception & ex )
                {
                    //not all templates need to support Geometry3D
                    ex.Context.is();//to have debug information without compilation warnings
                }

                try
                {
                    setTemplateProperties( xTemplateProps );
                }
                catch( const cpo::uno::Exception & )
                {
                    DBG_UNHANDLED_EXCEPTION("chart2");
                }
            }
        }
    }
    return xTemplate;
}

void ChartTypeDialogController::commitToModel( const ChartTypeParameter& rParameter
                , const rtl::Reference<::chart::ChartModel>& xChartModel
                , const uno::Reference<beans::XPropertySet>& xTemplateProps)
{
    rtl::Reference< ::chart::ChartTypeManager > xTemplateManager = xChartModel->getTypeManager();
    rtl::Reference< ::chart::ChartTypeTemplate > xTemplate( getCurrentTemplate( rParameter, xTemplateManager ) );
    if(!xTemplate.is())
        return;

    // locked controllers
    ControllerLockGuardUNO aCtrlLockGuard( xChartModel );
    rtl::Reference< Diagram > xDiagram = xChartModel->getFirstChartDiagram();
    Diagram::tTemplateWithServiceName aTemplateWithService;
    if (xDiagram)
        aTemplateWithService = xDiagram->getTemplate( xTemplateManager );
    if( aTemplateWithService.xChartTypeTemplate.is())
        aTemplateWithService.xChartTypeTemplate->resetStyles2( xDiagram );
    xTemplate->changeDiagram( xDiagram );
    if( AllSettings::GetMathLayoutRTL() )
        AxisHelper::setRTLAxisLayout( AxisHelper::getCoordinateSystemByIndex( xDiagram, 0 ) );
    if( rParameter.b3DLook )
        xDiagram->setScheme( rParameter.eThreeDLookScheme );

    if (xDiagram.is())
    {
        xDiagram->setPropertyValue(CHART_UNONAME_SORT_BY_XVALUES, cpo::uno::Any(rParameter.bSortByXValues));

        sal_Int32 nSplitPos;
        try {
            if (xTemplateProps.is()) {
                xTemplateProps->getPropertyValue(u"SplitPos"_ustr) >>= nSplitPos;
                xDiagram->setPropertyValue(u"SplitPos"_ustr, cpo::uno::Any(nSplitPos));
            }
        }
        catch( cpo::uno::Exception & ex )
        {
            //not all templates need to support SplitPos
            ex.Context.is();//to have debug information without compilation warnings
        }

    }
}
void ChartTypeDialogController::fillSubTypeList( weld::IconView& rSubTypeList, const ChartTypeParameter& /*rParameter*/ )
{
    rSubTypeList.clear();
}
OUString ChartTypeDialogController::getChartName( sal_Int32 /*nId*/ ) const
{
    return OUString();
}
bool ChartTypeDialogController::shouldShow_3DLookControl() const
{
    return false;
}
bool ChartTypeDialogController::shouldShow_StackingControl() const
{
    return false;
}
bool ChartTypeDialogController::shouldShow_SplineControl() const
{
    return false;
}
bool ChartTypeDialogController::shouldShow_GeometryControl() const
{
    return false;
}
bool ChartTypeDialogController::shouldShow_SortByXValuesResourceGroup() const
{
    return false;
}

void ChartTypeDialogController::showExtraControls(weld::Builder* /*pBuilder*/)
{
}
void ChartTypeDialogController::hideExtraControls() const
{
}
void ChartTypeDialogController::fillExtraControls(  const rtl::Reference<::chart::ChartModel>& /*xChartModel*/
                                                  , const uno::Reference< beans::XPropertySet >& /*xTemplateProps*/ ) const
{
}
void ChartTypeDialogController::setTemplateProperties( const uno::Reference< beans::XPropertySet >& /*xTemplateProps*/ ) const
{
}

Bitmap ChartTypeDialogController::getPreviewBitmap(Image pImage)
{
    Bitmap aPreviewBitmap = pImage.GetBitmap();
    ScopedVclPtr<VirtualDevice> pVDev(VclPtr<VirtualDevice>::Create());
    if (pVDev->GetDPIScaleFactor() > 1)
        aPreviewBitmap.Scale(pVDev->GetDPIScaleFactor(), pVDev->GetDPIScaleFactor());
    return aPreviewBitmap;
}

ColumnOrBarChartDialogController_Base::ColumnOrBarChartDialogController_Base()
{
}
ColumnOrBarChartDialogController_Base::~ColumnOrBarChartDialogController_Base()
{
}
bool ColumnOrBarChartDialogController_Base::shouldShow_3DLookControl() const
{
    return true;
}
bool ColumnOrBarChartDialogController_Base::shouldShow_GeometryControl() const
{
    return true;
}
void ColumnOrBarChartDialogController_Base::adjustSubTypeAndEnableControls( ChartTypeParameter& rParameter )
{
    if(rParameter.nSubTypeIndex>3 && !rParameter.b3DLook)
    {
        rParameter.nSubTypeIndex=1;
    }
}
ColumnChartDialogController::ColumnChartDialogController()
{
}
ColumnChartDialogController::~ColumnChartDialogController()
{
}
OUString ColumnChartDialogController::getName()
{
    return SchResId(STR_TYPE_COLUMN);
}

OUString ColumnChartDialogController::getImage()
{
    return BMP_TYPE_COLUMN;
}

const tTemplateServiceChartTypeParameterMap& ColumnChartDialogController::getTemplateMap() const
{
    static const tTemplateServiceChartTypeParameterMap s_aTemplateMap{
        {u"com.sun.star.chart2.template.Column"_ustr ,                         ChartTypeParameter(1,false,false,GlobalStackMode_NONE)},
        {u"com.sun.star.chart2.template.StackedColumn"_ustr ,                  ChartTypeParameter(2,false,false,GlobalStackMode_STACK_Y)},
        {u"com.sun.star.chart2.template.PercentStackedColumn"_ustr ,           ChartTypeParameter(3,false,false,GlobalStackMode_STACK_Y_PERCENT)},
        {u"com.sun.star.chart2.template.ThreeDColumnFlat"_ustr ,               ChartTypeParameter(1,false,true,GlobalStackMode_NONE)},
        {u"com.sun.star.chart2.template.StackedThreeDColumnFlat"_ustr ,        ChartTypeParameter(2,false,true,GlobalStackMode_STACK_Y)},
        {u"com.sun.star.chart2.template.PercentStackedThreeDColumnFlat"_ustr , ChartTypeParameter(3,false,true,GlobalStackMode_STACK_Y_PERCENT)},
        {u"com.sun.star.chart2.template.ThreeDColumnDeep"_ustr ,               ChartTypeParameter(4,false,true,GlobalStackMode_STACK_Z)}};
    return s_aTemplateMap;
}
void ColumnChartDialogController::fillSubTypeList( weld::IconView& rSubTypeList, const ChartTypeParameter& rParameter )
{
    rSubTypeList.clear();

    OUString normalText = SchResId( STR_NORMAL );
    OUString stackedText = SchResId( STR_STACKED );
    OUString percentText = SchResId( STR_PERCENT );
    OUString deepText = SchResId( STR_DEEP );

    if( rParameter.b3DLook )
    {
        switch(rParameter.nGeometry3D)
        {
            case DataPointGeometry3D::CYLINDER:
                lcl_appendSubType(rSubTypeList,u"1"_ustr, normalText, getPreviewBitmap(Image(StockImage::Yes, BMP_SAEULE_3D_1)));
                lcl_appendSubType(rSubTypeList,u"2"_ustr, stackedText, getPreviewBitmap(Image(StockImage::Yes, BMP_SAEULE_3D_2)));
                lcl_appendSubType(rSubTypeList,u"3"_ustr, percentText, getPreviewBitmap(Image(StockImage::Yes, BMP_SAEULE_3D_3)));
                lcl_appendSubType(rSubTypeList,u"4"_ustr, deepText, getPreviewBitmap(Image(StockImage::Yes, BMP_SAEULE_3D_4)));
            break;
            case DataPointGeometry3D::CONE:
                lcl_appendSubType(rSubTypeList,u"1"_ustr, normalText, getPreviewBitmap(Image(StockImage::Yes, BMP_KEGEL_3D_1)));
                lcl_appendSubType(rSubTypeList,u"2"_ustr, stackedText, getPreviewBitmap(Image(StockImage::Yes, BMP_KEGEL_3D_2)));
                lcl_appendSubType(rSubTypeList,u"3"_ustr, percentText, getPreviewBitmap(Image(StockImage::Yes, BMP_KEGEL_3D_3)));
                lcl_appendSubType(rSubTypeList,u"4"_ustr, deepText, getPreviewBitmap(Image(StockImage::Yes, BMP_KEGEL_3D_4)));
            break;
            case DataPointGeometry3D::PYRAMID:
                lcl_appendSubType(rSubTypeList,u"1"_ustr, normalText, getPreviewBitmap(Image(StockImage::Yes, BMP_PYRAMID_3D_1)));
                lcl_appendSubType(rSubTypeList,u"2"_ustr, stackedText, getPreviewBitmap(Image(StockImage::Yes, BMP_PYRAMID_3D_2)));
                lcl_appendSubType(rSubTypeList,u"3"_ustr, percentText, getPreviewBitmap(Image(StockImage::Yes, BMP_PYRAMID_3D_3)));
                lcl_appendSubType(rSubTypeList,u"4"_ustr, deepText, getPreviewBitmap(Image(StockImage::Yes, BMP_PYRAMID_3D_4)));
            break;
            default: //DataPointGeometry3D::CUBOID:
                lcl_appendSubType(rSubTypeList,u"1"_ustr, normalText, getPreviewBitmap(Image(StockImage::Yes, BMP_COLUMNS_3D_1)));
                lcl_appendSubType(rSubTypeList,u"2"_ustr, stackedText, getPreviewBitmap(Image(StockImage::Yes, BMP_COLUMNS_3D_2)));
                lcl_appendSubType(rSubTypeList,u"3"_ustr, percentText, getPreviewBitmap(Image(StockImage::Yes, BMP_COLUMNS_3D_3)));
                lcl_appendSubType(rSubTypeList,u"4"_ustr, deepText, getPreviewBitmap(Image(StockImage::Yes, BMP_COLUMNS_3D)));
            break;
        }
    }
    else
    {
        lcl_appendSubType(rSubTypeList,u"1"_ustr, normalText, getPreviewBitmap(Image(StockImage::Yes, BMP_COLUMNS_2D_1)));
        lcl_appendSubType(rSubTypeList,u"2"_ustr, stackedText, getPreviewBitmap(Image(StockImage::Yes, BMP_COLUMNS_2D_2)));
        lcl_appendSubType(rSubTypeList,u"3"_ustr, percentText, getPreviewBitmap(Image(StockImage::Yes, BMP_COLUMNS_2D_3)));
    }
}

OUString ColumnChartDialogController::getChartName( sal_Int32 nId ) const
{
    switch (nId)
    {
        case 1:
            return SchResId( STR_NORMAL );
        case 2:
            return SchResId( STR_STACKED );
        case 3:
            return SchResId( STR_PERCENT );
        case 4:
            return SchResId( STR_DEEP );
        default:
            break;
    }
    return OUString();
}

BarChartDialogController::BarChartDialogController()
{
}

BarChartDialogController::~BarChartDialogController()
{
}

OUString BarChartDialogController::getName()
{
    return SchResId(STR_TYPE_BAR);
}

OUString BarChartDialogController::getImage()
{
    return BMP_TYPE_BAR;
}

const tTemplateServiceChartTypeParameterMap& BarChartDialogController::getTemplateMap() const
{
    static const tTemplateServiceChartTypeParameterMap s_aTemplateMap{
        {u"com.sun.star.chart2.template.Bar"_ustr ,                         ChartTypeParameter(1,false,false,GlobalStackMode_NONE)},
        {u"com.sun.star.chart2.template.StackedBar"_ustr ,                  ChartTypeParameter(2,false,false,GlobalStackMode_STACK_Y)},
        {u"com.sun.star.chart2.template.PercentStackedBar"_ustr ,           ChartTypeParameter(3,false,false,GlobalStackMode_STACK_Y_PERCENT)},
        {u"com.sun.star.chart2.template.ThreeDBarFlat"_ustr ,               ChartTypeParameter(1,false,true,GlobalStackMode_NONE)},
        {u"com.sun.star.chart2.template.StackedThreeDBarFlat"_ustr ,        ChartTypeParameter(2,false,true,GlobalStackMode_STACK_Y)},
        {u"com.sun.star.chart2.template.PercentStackedThreeDBarFlat"_ustr , ChartTypeParameter(3,false,true,GlobalStackMode_STACK_Y_PERCENT)},
        {u"com.sun.star.chart2.template.ThreeDBarDeep"_ustr ,               ChartTypeParameter(4,false,true,GlobalStackMode_STACK_Z)}};
    return s_aTemplateMap;
}
void BarChartDialogController::fillSubTypeList( weld::IconView& rSubTypeList, const ChartTypeParameter& rParameter )
{
    rSubTypeList.clear();

    OUString normalText = SchResId( STR_NORMAL );
    OUString stackedText = SchResId( STR_STACKED );
    OUString percentText = SchResId( STR_PERCENT );
    OUString deepText = SchResId( STR_DEEP );

    if( rParameter.b3DLook )
    {
        switch(rParameter.nGeometry3D)
        {
            case DataPointGeometry3D::CYLINDER:
                lcl_appendSubType(rSubTypeList,u"1"_ustr, normalText, getPreviewBitmap(Image(StockImage::Yes, BMP_ROEHRE_3D_1)));
                lcl_appendSubType(rSubTypeList,u"2"_ustr, stackedText, getPreviewBitmap(Image(StockImage::Yes, BMP_ROEHRE_3D_2)));
                lcl_appendSubType(rSubTypeList,u"3"_ustr, percentText, getPreviewBitmap(Image(StockImage::Yes, BMP_ROEHRE_3D_3)));
                lcl_appendSubType(rSubTypeList,u"4"_ustr, deepText, getPreviewBitmap(Image(StockImage::Yes, BMP_ROEHRE_3D_4)));
            break;
            case DataPointGeometry3D::CONE:
                lcl_appendSubType(rSubTypeList,u"1"_ustr, normalText, getPreviewBitmap(Image(StockImage::Yes, BMP_KEGELQ_3D_1)));
                lcl_appendSubType(rSubTypeList,u"2"_ustr, stackedText, getPreviewBitmap(Image(StockImage::Yes, BMP_KEGELQ_3D_2)));
                lcl_appendSubType(rSubTypeList,u"3"_ustr, percentText, getPreviewBitmap(Image(StockImage::Yes, BMP_KEGELQ_3D_3)));
                lcl_appendSubType(rSubTypeList,u"4"_ustr, deepText, getPreviewBitmap(Image(StockImage::Yes, BMP_KEGELQ_3D_4)));
            break;
            case DataPointGeometry3D::PYRAMID:
                lcl_appendSubType(rSubTypeList,u"1"_ustr, normalText, getPreviewBitmap(Image(StockImage::Yes, BMP_PYRAMIDQ_3D_1)));
                lcl_appendSubType(rSubTypeList,u"2"_ustr, stackedText, getPreviewBitmap(Image(StockImage::Yes, BMP_PYRAMIDQ_3D_2)));
                lcl_appendSubType(rSubTypeList,u"3"_ustr, percentText, getPreviewBitmap(Image(StockImage::Yes, BMP_PYRAMIDQ_3D_3)));
                lcl_appendSubType(rSubTypeList,u"4"_ustr, deepText, getPreviewBitmap(Image(StockImage::Yes, BMP_PYRAMIDQ_3D_4)));
            break;
            default: //DataPointGeometry3D::CUBOID:
                lcl_appendSubType(rSubTypeList,u"1"_ustr, normalText, getPreviewBitmap(Image(StockImage::Yes, BMP_BARS_3D_1)));
                lcl_appendSubType(rSubTypeList,u"2"_ustr, stackedText, getPreviewBitmap(Image(StockImage::Yes, BMP_BARS_3D_2)));
                lcl_appendSubType(rSubTypeList,u"3"_ustr, percentText, getPreviewBitmap(Image(StockImage::Yes, BMP_BARS_3D_3)));
                lcl_appendSubType(rSubTypeList,u"4"_ustr, deepText, getPreviewBitmap(Image(StockImage::Yes, BMP_BARS_3D)));
            break;
        }
    }
    else
    {
        lcl_appendSubType(rSubTypeList,u"1"_ustr, normalText, getPreviewBitmap(Image(StockImage::Yes, BMP_BARS_2D_1)));
        lcl_appendSubType(rSubTypeList,u"2"_ustr, stackedText, getPreviewBitmap(Image(StockImage::Yes, BMP_BARS_2D_2)));
        lcl_appendSubType(rSubTypeList,u"3"_ustr, percentText, getPreviewBitmap(Image(StockImage::Yes, BMP_BARS_2D_3)));
    }
}

OUString BarChartDialogController::getChartName( sal_Int32 nId ) const
{
    switch (nId)
    {
        case 1:
            return SchResId( STR_NORMAL );
        case 2:
            return SchResId( STR_STACKED );
        case 3:
            return SchResId( STR_PERCENT );
        case 4:
            return SchResId( STR_DEEP );
        default:
            break;
    }
    return OUString();
}

//=========
// StatisticalChartDialogController
//=========

StatisticalChartDialogController::StatisticalChartDialogController()
{
    bSupports3D = false;
}

StatisticalChartDialogController::~StatisticalChartDialogController()
{
}

OUString StatisticalChartDialogController::getName()
{
    return SchResId(STR_TYPE_STATISTICAL);
}

OUString StatisticalChartDialogController::getImage()
{
    return BMP_TYPE_STATISTICAL;
}

const tTemplateServiceChartTypeParameterMap& StatisticalChartDialogController::getTemplateMap() const
{
    static const tTemplateServiceChartTypeParameterMap s_aTemplateMap{
        {u"com.sun.star.chart2.template.Histogram"_ustr , ChartTypeParameter(1, false, false, GlobalStackMode_NONE)}
    };
    return s_aTemplateMap;
}

void StatisticalChartDialogController::fillSubTypeList(weld::IconView& rSubTypeList,
                                                       const ChartTypeParameter& /*rParameter*/)
{
    rSubTypeList.clear();
    lcl_appendSubType(rSubTypeList, u"1"_ustr, SchResId(STR_HISTOGRAM),
                      getPreviewBitmap(Image(StockImage::Yes, BMP_HISTOGRAM)));
}

OUString StatisticalChartDialogController::getChartName( sal_Int32 nId ) const
{
    switch (nId)
    {
        case 1:
            return SchResId( STR_HISTOGRAM );
        default:
            break;
    }
    return OUString();
}

void StatisticalChartDialogController::adjustParameterToSubType(ChartTypeParameter& rParameter)
{
    rParameter.b3DLook = false;
    rParameter.eStackMode = GlobalStackMode_NONE;
    rParameter.bXAxisWithValues = false;
}

//=========
// FunnelChartDialogController
//=========

FunnelChartDialogController::FunnelChartDialogController()
{
    bSupports3D = false;
}

FunnelChartDialogController::~FunnelChartDialogController()
{
}

OUString FunnelChartDialogController::getName()
{
    return SchResId(STR_TYPE_FUNNEL);
}

OUString FunnelChartDialogController::getImage()
{
    return BMP_TYPE_FUNNEL;
}

const tTemplateServiceChartTypeParameterMap& FunnelChartDialogController::getTemplateMap() const
{
    static const tTemplateServiceChartTypeParameterMap s_aTemplateMap{
        {u"com.sun.star.chart2.template.Funnel"_ustr , ChartTypeParameter(1, false, false, GlobalStackMode_NONE)}
    };
    return s_aTemplateMap;
}

void FunnelChartDialogController::fillSubTypeList(weld::IconView& rSubTypeList,
                                                  const ChartTypeParameter& /*rParameter*/)
{
    rSubTypeList.clear();
    lcl_appendSubType(rSubTypeList, u"1"_ustr, SchResId(STR_FUNNEL),
                      getPreviewBitmap(Image(StockImage::Yes, BMP_FUNNEL)));
}

void FunnelChartDialogController::adjustParameterToSubType(ChartTypeParameter& rParameter)
{
    rParameter.b3DLook = false;
    rParameter.eStackMode = GlobalStackMode_NONE;
    rParameter.bXAxisWithValues = false;
}

//=========
// WaterfallChartDialogController
//=========

WaterfallChartDialogController::WaterfallChartDialogController()
{
    bSupports3D = false;
}

WaterfallChartDialogController::~WaterfallChartDialogController()
{
}

OUString WaterfallChartDialogController::getName()
{
    return SchResId(STR_TYPE_WATERFALL);
}

OUString WaterfallChartDialogController::getImage()
{
    return BMP_TYPE_WATERFALL;
}

const tTemplateServiceChartTypeParameterMap& WaterfallChartDialogController::getTemplateMap() const
{
    static const tTemplateServiceChartTypeParameterMap s_aTemplateMap{
        {u"com.sun.star.chart2.template.Waterfall"_ustr , ChartTypeParameter(1, false, false, GlobalStackMode_NONE)}
    };
    return s_aTemplateMap;
}

void WaterfallChartDialogController::fillSubTypeList(weld::IconView& rSubTypeList,
                                                     const ChartTypeParameter& /*rParameter*/)
{
    rSubTypeList.clear();
    lcl_appendSubType(rSubTypeList, u"1"_ustr, SchResId(STR_WATERFALL),
                      getPreviewBitmap(Image(StockImage::Yes, BMP_WATERFALL)));
}

void WaterfallChartDialogController::adjustParameterToSubType(ChartTypeParameter& rParameter)
{
    rParameter.b3DLook = false;
    rParameter.eStackMode = GlobalStackMode_NONE;
    rParameter.bXAxisWithValues = false;
}

//=========
// PieChartDialogController
//=========

PieChartDialogController::PieChartDialogController()
{
}

PieChartDialogController::~PieChartDialogController()
{
}

OUString PieChartDialogController::getName()
{
    return SchResId(STR_TYPE_PIE);
}

OUString PieChartDialogController::getImage()
{
    return BMP_TYPE_PIE;
}

const tTemplateServiceChartTypeParameterMap& PieChartDialogController::getTemplateMap() const
{
    static const tTemplateServiceChartTypeParameterMap s_aTemplateMap{
    {u"com.sun.star.chart2.template.Pie"_ustr ,                    ChartTypeParameter(1,false,false)},
    {u"com.sun.star.chart2.template.PieAllExploded"_ustr ,         ChartTypeParameter(2,false,false)},
    {u"com.sun.star.chart2.template.Donut"_ustr ,                  ChartTypeParameter(3,false,false)},
    {u"com.sun.star.chart2.template.DonutAllExploded"_ustr ,       ChartTypeParameter(4,false,false)},
    {u"com.sun.star.chart2.template.ThreeDPie"_ustr ,              ChartTypeParameter(1,false,true)},
    {u"com.sun.star.chart2.template.ThreeDPieAllExploded"_ustr ,   ChartTypeParameter(2,false,true)},
    {u"com.sun.star.chart2.template.ThreeDDonut"_ustr ,            ChartTypeParameter(3,false,true)},
    {u"com.sun.star.chart2.template.ThreeDDonutAllExploded"_ustr , ChartTypeParameter(4,false,true)}};
    return s_aTemplateMap;
}
void PieChartDialogController::fillSubTypeList( weld::IconView& rSubTypeList, const ChartTypeParameter& rParameter )
{
    rSubTypeList.clear();

    OUString normalText = SchResId( STR_NORMAL );
    OUString explodedText = SchResId( STR_PIE_EXPLODED );
    OUString donutText = SchResId( STR_DONUT );
    OUString donutExplodedText = SchResId( STR_DONUT_EXPLODED );

    if( rParameter.b3DLook )
    {
        lcl_appendSubType(rSubTypeList,u"1"_ustr, normalText, getPreviewBitmap(Image(StockImage::Yes, BMP_CIRCLES_3D)));
        lcl_appendSubType(rSubTypeList,u"2"_ustr, explodedText, getPreviewBitmap(Image(StockImage::Yes, BMP_CIRCLES_3D_EXPLODED)));
        lcl_appendSubType(rSubTypeList,u"3"_ustr, donutText, getPreviewBitmap(Image(StockImage::Yes, BMP_DONUT_3D)));
        lcl_appendSubType(rSubTypeList,u"4"_ustr, donutExplodedText, getPreviewBitmap(Image(StockImage::Yes, BMP_DONUT_3D_EXPLODED)));
    }
    else
    {
        lcl_appendSubType(rSubTypeList,u"1"_ustr, normalText, getPreviewBitmap(Image(StockImage::Yes, BMP_CIRCLES_2D)));
        lcl_appendSubType(rSubTypeList,u"2"_ustr, explodedText, getPreviewBitmap(Image(StockImage::Yes, BMP_CIRCLES_2D_EXPLODED)));
        lcl_appendSubType(rSubTypeList,u"3"_ustr, donutText, getPreviewBitmap(Image(StockImage::Yes, BMP_DONUT_2D)));
        lcl_appendSubType(rSubTypeList,u"4"_ustr, donutExplodedText, getPreviewBitmap(Image(StockImage::Yes, BMP_DONUT_2D_EXPLODED)));
    }
}

bool PieChartDialogController::shouldShow_3DLookControl() const
{
    return true;
}

OUString PieChartDialogController::getChartName( sal_Int32 nId ) const
{
    switch (nId)
    {
        case 1:
            return SchResId( STR_NORMAL );
        case 2:
            return SchResId( STR_PIE_EXPLODED );
        case 3:
            return SchResId( STR_DONUT );
        case 4:
            return SchResId( STR_DONUT_EXPLODED );
        default:
            break;
    }
    return OUString();
}

void PieChartDialogController::adjustParameterToSubType( ChartTypeParameter& rParameter )
{
    if(rParameter.eStackMode==GlobalStackMode_STACK_Z)
        rParameter.eStackMode = GlobalStackMode_NONE;
}

//=========
// OfPieChartDialogController
//=========

OfPieChartDialogController::OfPieChartDialogController()
{
}

OfPieChartDialogController::~OfPieChartDialogController()
{
}

OUString OfPieChartDialogController::getName()
{
    return SchResId(STR_TYPE_OFPIE);
}

OUString OfPieChartDialogController::getImage()
{
    return BMP_TYPE_OFPIE;
}

const tTemplateServiceChartTypeParameterMap& OfPieChartDialogController::getTemplateMap() const
{
    static const tTemplateServiceChartTypeParameterMap s_aTemplateMap{
    {u"com.sun.star.chart2.template.BarOfPie"_ustr ,               ChartTypeParameter(1,false,false)},
    {u"com.sun.star.chart2.template.PieOfPie"_ustr ,               ChartTypeParameter(2,false,false)}};
    return s_aTemplateMap;
}
void OfPieChartDialogController::fillSubTypeList( weld::IconView& rSubTypeList, const ChartTypeParameter& /*rParameter*/ )
{
    rSubTypeList.clear();

    OUString barOfPieText = SchResId( STR_BAR_OF_PIE );
    OUString pieOfPieText = SchResId( STR_PIE_OF_PIE );

    lcl_appendSubType(rSubTypeList,u"1"_ustr, barOfPieText, getPreviewBitmap(Image(StockImage::Yes, BMP_BAR_OF_PIE)));
    lcl_appendSubType(rSubTypeList,u"2"_ustr, pieOfPieText, getPreviewBitmap(Image(StockImage::Yes, BMP_PIE_OF_PIE)));
}

OUString OfPieChartDialogController::getChartName( sal_Int32 nId ) const
{
    switch (nId)
    {
        case 1:
            return SchResId( STR_BAR_OF_PIE );
        case 2:
            return SchResId( STR_PIE_OF_PIE );
        default:
            break;
    }
    return OUString();
}

bool OfPieChartDialogController::shouldShow_3DLookControl() const
{
    // Maybe a TODO?
    return false;
}

void OfPieChartDialogController::adjustParameterToSubType( ChartTypeParameter& rParameter )
{
    if(rParameter.eStackMode==GlobalStackMode_STACK_Z)
        rParameter.eStackMode = GlobalStackMode_NONE;
}

void OfPieChartDialogController::showExtraControls(weld::Builder* pBuilder)
{
    if (!m_xFT_CompositeSize)
    {
        m_xFT_CompositeSize = pBuilder->weld_label(u"compositesizeft"_ustr);
        assert(m_xFT_CompositeSize);
    }
    if (!m_xMF_CompositeSize)
    {
        m_xMF_CompositeSize = pBuilder->weld_spin_button(u"compositesize"_ustr);
        assert(m_xMF_CompositeSize);

        m_xMF_CompositeSize->set_increments(1, 10);
        m_xMF_CompositeSize->set_range(2, 100);

        m_xMF_CompositeSize->connect_value_changed( LINK( this,
                    OfPieChartDialogController, ChangeCompositeSizeHdl ) );
        m_xMF_CompositeSize->set_sensitive(true);
    }

    m_xFT_CompositeSize->show();
    m_xMF_CompositeSize->show();
}

void OfPieChartDialogController::hideExtraControls() const
{
    if (m_xFT_CompositeSize)
        m_xFT_CompositeSize->hide();
    if (m_xMF_CompositeSize)
        m_xMF_CompositeSize->hide();
}

void OfPieChartDialogController::fillExtraControls(
                  const rtl::Reference<::chart::ChartModel>& xChartModel
                , const uno::Reference< beans::XPropertySet >& xTemplateProps ) const
{
    if (!m_xMF_CompositeSize)
        return;

    rtl::Reference< Diagram > xDiagram = xChartModel->getFirstChartDiagram();
    if(!xDiagram.is())
        return;

    sal_Int32 nCompositeSize = 2;

    if(xTemplateProps.is())
    {
        try
        {
            xTemplateProps->getPropertyValue( u"SplitPos"_ustr ) >>= nCompositeSize;
        }
        catch( const cpo::uno::Exception & )
        {
            DBG_UNHANDLED_EXCEPTION("chart2");
        }
    }
    if( nCompositeSize < 2 )
        nCompositeSize = 2;
    m_xMF_CompositeSize->set_value(nCompositeSize);

    // Limit based on number of entries in the series
    const std::vector< rtl::Reference< DataSeries > > dataSeriesVec = xChartModel->getDataSeries();
    if (!dataSeriesVec.empty()) {
        const rtl::Reference<DataSeries>& ds = dataSeriesVec[0];
        const DataSeries::tDataSequenceContainer data = ds->getDataSequences2();
        const std::vector< uno::Reference< chart2::data::XLabeledDataSequence > > aValuesSeries(
            DataSeriesHelper::getAllDataSequencesByRole( data , u"values"_ustr ) );

        assert(!aValuesSeries.empty());

        if (!aValuesSeries.empty())
        {
            const uno::Reference< chart2::data::XDataSequence > xSeq( aValuesSeries.front()->getValues() );

            // Allow all but one entry to be aggregated in the composite wedge
            sal_Int32 nMaxCompositeSize = xSeq->getData().getLength() - 1;

            if( nMaxCompositeSize < 2 )
                nMaxCompositeSize = 2;
            m_xMF_CompositeSize->set_max(nMaxCompositeSize);
        }
    }
}

void OfPieChartDialogController::setTemplateProperties( const uno::Reference< beans::XPropertySet >& xTemplateProps ) const
{
    if( xTemplateProps.is())
    {
        sal_Int32 nCompositeSize = m_xMF_CompositeSize->get_value();
        xTemplateProps->setPropertyValue( u"SplitPos"_ustr , cpo::uno::Any(nCompositeSize) );
    }
}

IMPL_LINK_NOARG(OfPieChartDialogController, ChangeCompositeSizeHdl, weld::SpinButton&, void)
{
    if( m_pChangeListener )
        m_pChangeListener->stateChanged();
}

//=========
// LineChartDialogController
//=========

LineChartDialogController::LineChartDialogController()
{
}

LineChartDialogController::~LineChartDialogController()
{
}

OUString LineChartDialogController::getName()
{
    return SchResId(STR_TYPE_LINE);
}

OUString LineChartDialogController::getImage()
{
    return BMP_TYPE_LINE;
}

const tTemplateServiceChartTypeParameterMap& LineChartDialogController::getTemplateMap() const
{
    static const tTemplateServiceChartTypeParameterMap s_aTemplateMap{
    {u"com.sun.star.chart2.template.Symbol"_ustr ,                     ChartTypeParameter(1,false,false,GlobalStackMode_NONE,true,false)},
    {u"com.sun.star.chart2.template.StackedSymbol"_ustr ,              ChartTypeParameter(1,false,false,GlobalStackMode_STACK_Y,true,false)},
    {u"com.sun.star.chart2.template.PercentStackedSymbol"_ustr ,       ChartTypeParameter(1,false,false,GlobalStackMode_STACK_Y_PERCENT,true,false)},
    {u"com.sun.star.chart2.template.LineSymbol"_ustr ,                 ChartTypeParameter(2,false,false,GlobalStackMode_NONE,true,true)},
    {u"com.sun.star.chart2.template.StackedLineSymbol"_ustr ,          ChartTypeParameter(2,false,false,GlobalStackMode_STACK_Y,true,true)},
    {u"com.sun.star.chart2.template.PercentStackedLineSymbol"_ustr ,   ChartTypeParameter(2,false,false,GlobalStackMode_STACK_Y_PERCENT,true,true)},
    {u"com.sun.star.chart2.template.Line"_ustr ,                       ChartTypeParameter(3,false,false,GlobalStackMode_NONE,false,true)},
    {u"com.sun.star.chart2.template.StackedLine"_ustr ,                ChartTypeParameter(3,false,false,GlobalStackMode_STACK_Y,false,true)},
    {u"com.sun.star.chart2.template.PercentStackedLine"_ustr ,         ChartTypeParameter(3,false,false,GlobalStackMode_STACK_Y_PERCENT,false,true)},
    {u"com.sun.star.chart2.template.StackedThreeDLine"_ustr ,          ChartTypeParameter(4,false,true,GlobalStackMode_STACK_Y,false,true)},
    {u"com.sun.star.chart2.template.PercentStackedThreeDLine"_ustr ,   ChartTypeParameter(4,false,true,GlobalStackMode_STACK_Y_PERCENT,false,true)},
    {u"com.sun.star.chart2.template.ThreeDLineDeep"_ustr ,             ChartTypeParameter(4,false,true,GlobalStackMode_STACK_Z,false,true)}};
    return s_aTemplateMap;
}
void LineChartDialogController::fillSubTypeList( weld::IconView& rSubTypeList, const ChartTypeParameter& rParameter )
{
    rSubTypeList.clear();

    OUString pointsOnlyText = SchResId( STR_POINTS_ONLY );
    OUString pointsAndLinesText = SchResId( STR_POINTS_AND_LINES );
    OUString linesOnlyText = SchResId( STR_LINES_ONLY );
    OUString lines3DText = SchResId( STR_LINES_3D );

    switch( rParameter.eCurveStyle )
    {
        case CurveStyle_CUBIC_SPLINES:
        case CurveStyle_B_SPLINES:
            if( rParameter.eStackMode == GlobalStackMode_NONE || rParameter.eStackMode == GlobalStackMode_STACK_Z )
            {
                lcl_appendSubType(rSubTypeList,u"1"_ustr, pointsOnlyText, getPreviewBitmap(Image(StockImage::Yes, BMP_POINTS_XCATEGORY)));
                lcl_appendSubType(rSubTypeList,u"2"_ustr, pointsAndLinesText, getPreviewBitmap(Image(StockImage::Yes, BMP_LINE_P_XCATEGORY_SMOOTH)));
                lcl_appendSubType(rSubTypeList,u"3"_ustr, linesOnlyText, getPreviewBitmap(Image(StockImage::Yes, BMP_LINE_O_XCATEGORY_SMOOTH)));
                lcl_appendSubType(rSubTypeList,u"4"_ustr, lines3DText, getPreviewBitmap(Image(StockImage::Yes, BMP_LINE3D_XCATEGORY_SMOOTH)));
            }
            else
            {
                lcl_appendSubType(rSubTypeList,u"1"_ustr, pointsOnlyText, getPreviewBitmap(Image(StockImage::Yes, BMP_POINTS_STACKED)));
                lcl_appendSubType(rSubTypeList,u"2"_ustr, pointsAndLinesText, getPreviewBitmap(Image(StockImage::Yes, BMP_LINE_P_STACKED_SMOOTH)));
                lcl_appendSubType(rSubTypeList,u"3"_ustr, linesOnlyText, getPreviewBitmap(Image(StockImage::Yes, BMP_LINE_O_STACKED_SMOOTH)));
                lcl_appendSubType(rSubTypeList,u"4"_ustr, lines3DText, getPreviewBitmap(Image(StockImage::Yes, BMP_LINE3D_STACKED_SMOOTH)));
            }
            break;
        case CurveStyle_STEP_START:
        case CurveStyle_STEP_END:
        case CurveStyle_STEP_CENTER_X:
        case CurveStyle_STEP_CENTER_Y:
            if( rParameter.eStackMode == GlobalStackMode_NONE || rParameter.eStackMode == GlobalStackMode_STACK_Z )
            {
                lcl_appendSubType(rSubTypeList,u"1"_ustr, pointsOnlyText, getPreviewBitmap(Image(StockImage::Yes, BMP_POINTS_XCATEGORY)));
                lcl_appendSubType(rSubTypeList,u"2"_ustr, pointsAndLinesText, getPreviewBitmap(Image(StockImage::Yes, BMP_LINE_P_XCATEGORY_STEPPED)));
                lcl_appendSubType(rSubTypeList,u"3"_ustr, linesOnlyText, getPreviewBitmap(Image(StockImage::Yes, BMP_LINE_O_XCATEGORY_STEPPED)));
                lcl_appendSubType(rSubTypeList,u"4"_ustr, lines3DText, getPreviewBitmap(Image(StockImage::Yes, BMP_LINE3D_XCATEGORY_STEPPED)));
            }
            else
            {
                lcl_appendSubType(rSubTypeList,u"1"_ustr, pointsOnlyText, getPreviewBitmap(Image(StockImage::Yes, BMP_POINTS_STACKED)));
                lcl_appendSubType(rSubTypeList,u"2"_ustr, pointsAndLinesText, getPreviewBitmap(Image(StockImage::Yes, BMP_LINE_P_STACKED_STEPPED)));
                lcl_appendSubType(rSubTypeList,u"3"_ustr, linesOnlyText, getPreviewBitmap(Image(StockImage::Yes, BMP_LINE_O_STACKED_STEPPED)));
                lcl_appendSubType(rSubTypeList,u"4"_ustr, lines3DText, getPreviewBitmap(Image(StockImage::Yes, BMP_LINE3D_STACKED_STEPPED)));
            }
            break;
        default: // includes CurveStyle_LINES
            //direct lines
            if( rParameter.eStackMode == GlobalStackMode_NONE || rParameter.eStackMode == GlobalStackMode_STACK_Z )
            {
                lcl_appendSubType(rSubTypeList,u"1"_ustr, pointsOnlyText, getPreviewBitmap(Image(StockImage::Yes, BMP_POINTS_XCATEGORY)));
                lcl_appendSubType(rSubTypeList,u"2"_ustr, pointsAndLinesText, getPreviewBitmap(Image(StockImage::Yes, BMP_LINE_P_XCATEGORY)));
                lcl_appendSubType(rSubTypeList,u"3"_ustr, linesOnlyText, getPreviewBitmap(Image(StockImage::Yes, BMP_LINE_O_XCATEGORY)));
                lcl_appendSubType(rSubTypeList,u"4"_ustr, lines3DText, getPreviewBitmap(Image(StockImage::Yes, BMP_LINE3D_XCATEGORY)));
            }
            else
            {
                lcl_appendSubType(rSubTypeList,u"1"_ustr, pointsOnlyText, getPreviewBitmap(Image(StockImage::Yes, BMP_POINTS_STACKED)));
                lcl_appendSubType(rSubTypeList,u"2"_ustr, pointsAndLinesText, getPreviewBitmap(Image(StockImage::Yes, BMP_LINE_P_STACKED)));
                lcl_appendSubType(rSubTypeList,u"3"_ustr, linesOnlyText, getPreviewBitmap(Image(StockImage::Yes, BMP_LINE_O_STACKED)));
                lcl_appendSubType(rSubTypeList,u"4"_ustr, lines3DText, getPreviewBitmap(Image(StockImage::Yes, BMP_LINE3D_STACKED)));
            }
    }
}
OUString LineChartDialogController::getChartName( sal_Int32 nId ) const
{
    switch (nId)
    {
        case 1:
            return SchResId( STR_POINTS_ONLY );
        case 2:
            return SchResId( STR_POINTS_AND_LINES );
        case 3:
            return SchResId( STR_LINES_ONLY );
        case 4:
            return SchResId( STR_LINES_3D );
        default:
            break;
    }
    return OUString();
}
bool LineChartDialogController::shouldShow_StackingControl() const
{
    return true;
}
bool LineChartDialogController::shouldShow_SplineControl() const
{
    return true;
}
void LineChartDialogController::adjustParameterToSubType( ChartTypeParameter& rParameter )
{
    rParameter.b3DLook = false;

    switch( rParameter.nSubTypeIndex )
    {
        case 2:
            rParameter.bSymbols = true;
            rParameter.bLines = true;
            break;
        case 3:
            rParameter.bSymbols = false;
            rParameter.bLines = true;
            break;
        case 4:
            rParameter.bSymbols = false;
            rParameter.bLines = true;
            rParameter.b3DLook = true;
            if( rParameter.eStackMode == GlobalStackMode_NONE )
                rParameter.eStackMode = GlobalStackMode_STACK_Z;
            break;
        default:
            rParameter.bSymbols = true;
            rParameter.bLines = false;
            break;
    }

    if(!rParameter.b3DLook && rParameter.eStackMode == GlobalStackMode_STACK_Z )
        rParameter.eStackMode = GlobalStackMode_NONE;
}
void LineChartDialogController::adjustParameterToMainType( ChartTypeParameter& rParameter )
{
    if( rParameter.b3DLook && rParameter.eStackMode == GlobalStackMode_NONE )
        rParameter.eStackMode = GlobalStackMode_STACK_Z;

    ChartTypeDialogController::adjustParameterToMainType( rParameter );
}

XYChartDialogController::XYChartDialogController()
{
    bSupportsXAxisWithValues = true;
}

XYChartDialogController::~XYChartDialogController()
{
}

OUString XYChartDialogController::getName()
{
    return SchResId(STR_TYPE_XY);
}

OUString XYChartDialogController::getImage()
{
    return BMP_TYPE_XY;
}

const tTemplateServiceChartTypeParameterMap& XYChartDialogController::getTemplateMap() const
{
    static const tTemplateServiceChartTypeParameterMap s_aTemplateMap{
    {u"com.sun.star.chart2.template.ScatterSymbol"_ustr ,              ChartTypeParameter(1,true,false,GlobalStackMode_NONE,true,false)},
    {u"com.sun.star.chart2.template.ScatterLineSymbol"_ustr ,          ChartTypeParameter(2,true,false,GlobalStackMode_NONE,true,true)},
    {u"com.sun.star.chart2.template.ScatterLine"_ustr ,                ChartTypeParameter(3,true,false,GlobalStackMode_NONE,false,true)},
    {u"com.sun.star.chart2.template.ThreeDScatter"_ustr ,              ChartTypeParameter(4,true,true,GlobalStackMode_NONE,false,true)}};
    return s_aTemplateMap;
}

void XYChartDialogController::fillSubTypeList( weld::IconView& rSubTypeList, const ChartTypeParameter& rParameter )
{
    rSubTypeList.clear();

    OUString pointsOnlyText = SchResId( STR_POINTS_ONLY );
    OUString pointsAndLinesText = SchResId( STR_POINTS_AND_LINES );
    OUString linesOnlyText = SchResId( STR_LINES_ONLY );
    OUString lines3DText = SchResId( STR_LINES_3D );

    switch (rParameter.eCurveStyle)
    {
        case CurveStyle_CUBIC_SPLINES:
        case CurveStyle_B_SPLINES:
        {
            lcl_appendSubType(rSubTypeList,u"1"_ustr, pointsOnlyText, getPreviewBitmap(Image(StockImage::Yes, BMP_POINTS_XVALUES)));
            lcl_appendSubType(rSubTypeList,u"2"_ustr, pointsAndLinesText, getPreviewBitmap(Image(StockImage::Yes, BMP_LINE_P_XVALUES_SMOOTH)));
            lcl_appendSubType(rSubTypeList,u"3"_ustr, linesOnlyText, getPreviewBitmap(Image(StockImage::Yes, BMP_LINE_O_XVALUES_SMOOTH)));
            lcl_appendSubType(rSubTypeList,u"4"_ustr, lines3DText, getPreviewBitmap(Image(StockImage::Yes, BMP_LINE3D_XVALUES_SMOOTH)));
            break;
        }
        case CurveStyle_STEP_START:
        case CurveStyle_STEP_END:
        case CurveStyle_STEP_CENTER_X:
        case CurveStyle_STEP_CENTER_Y:
        {
            lcl_appendSubType(rSubTypeList,u"1"_ustr, pointsOnlyText, getPreviewBitmap(Image(StockImage::Yes, BMP_POINTS_XVALUES)));
            lcl_appendSubType(rSubTypeList,u"2"_ustr, pointsAndLinesText, getPreviewBitmap(Image(StockImage::Yes, BMP_LINE_P_XVALUES_STEPPED)));
            lcl_appendSubType(rSubTypeList,u"3"_ustr, linesOnlyText, getPreviewBitmap(Image(StockImage::Yes, BMP_LINE_O_XVALUES_STEPPED)));
            lcl_appendSubType(rSubTypeList,u"4"_ustr, lines3DText, getPreviewBitmap(Image(StockImage::Yes, BMP_LINE3D_XVALUES_STEPPED)));
            break;
        }
        default: // includes CurveStyle_LINES
            lcl_appendSubType(rSubTypeList,u"1"_ustr, pointsOnlyText, getPreviewBitmap(Image(StockImage::Yes, BMP_POINTS_XVALUES)));
            lcl_appendSubType(rSubTypeList,u"2"_ustr, pointsAndLinesText, getPreviewBitmap(Image(StockImage::Yes, BMP_LINE_P_XVALUES)));
            lcl_appendSubType(rSubTypeList,u"3"_ustr, linesOnlyText, getPreviewBitmap(Image(StockImage::Yes, BMP_LINE_O_XVALUES)));
            lcl_appendSubType(rSubTypeList,u"4"_ustr, lines3DText, getPreviewBitmap(Image(StockImage::Yes, BMP_LINE3D_XVALUES)));
    }
}
OUString XYChartDialogController::getChartName( sal_Int32 nId ) const
{
    switch (nId)
    {
        case 1:
            return SchResId( STR_POINTS_ONLY );
        case 2:
            return SchResId( STR_POINTS_AND_LINES );
        case 3:
            return SchResId( STR_LINES_ONLY );
        case 4:
            return SchResId( STR_LINES_3D );
        default:
            break;
    }
    return OUString();
}
bool XYChartDialogController::shouldShow_SplineControl() const
{
    return true;
}
bool XYChartDialogController::shouldShow_SortByXValuesResourceGroup() const
{
    return true;
}
void XYChartDialogController::adjustParameterToSubType( ChartTypeParameter& rParameter )
{
    rParameter.eStackMode=GlobalStackMode_NONE;
    rParameter.b3DLook = false;
    rParameter.bXAxisWithValues = true;

    switch( rParameter.nSubTypeIndex )
    {
        case 2:
            rParameter.bSymbols = true;
            rParameter.bLines = true;
            break;
        case 3:
            rParameter.bSymbols = false;
            rParameter.bLines = true;
            break;
        case 4:
            rParameter.bSymbols = false;
            rParameter.bLines = true;
            rParameter.b3DLook = true;
            rParameter.eStackMode=GlobalStackMode_STACK_Z;
            break;
        default:
            rParameter.bSymbols = true;
            rParameter.bLines = false;
            break;
    }
}

AreaChartDialogController::AreaChartDialogController()
{
}

AreaChartDialogController::~AreaChartDialogController()
{
}

OUString AreaChartDialogController::getName()
{
    return SchResId(STR_TYPE_AREA);
}

OUString AreaChartDialogController::getImage()
{
    return BMP_TYPE_AREA;
}

bool AreaChartDialogController::shouldShow_3DLookControl() const
{
    return true;
}

const tTemplateServiceChartTypeParameterMap& AreaChartDialogController::getTemplateMap() const
{
    static const tTemplateServiceChartTypeParameterMap s_aTemplateMap{
    {u"com.sun.star.chart2.template.Area"_ustr ,                     ChartTypeParameter(1,false,false,GlobalStackMode_NONE)},
    {u"com.sun.star.chart2.template.ThreeDArea"_ustr ,               ChartTypeParameter(1,false,true,GlobalStackMode_STACK_Z)},
    {u"com.sun.star.chart2.template.StackedArea"_ustr ,              ChartTypeParameter(2,false,false,GlobalStackMode_STACK_Y)},
    {u"com.sun.star.chart2.template.StackedThreeDArea"_ustr ,        ChartTypeParameter(2,false,true,GlobalStackMode_STACK_Y)},
    {u"com.sun.star.chart2.template.PercentStackedArea"_ustr ,       ChartTypeParameter(3,false,false,GlobalStackMode_STACK_Y_PERCENT)},
    {u"com.sun.star.chart2.template.PercentStackedThreeDArea"_ustr , ChartTypeParameter(3,false,true,GlobalStackMode_STACK_Y_PERCENT)}};
    return s_aTemplateMap;
}

void AreaChartDialogController::fillSubTypeList( weld::IconView& rSubTypeList, const ChartTypeParameter& rParameter )
{
    rSubTypeList.clear();
    m_b3DLook = rParameter.b3DLook;

    OUString firstText = SchResId( m_b3DLook ? STR_DEEP : STR_NORMAL );
    OUString stackedText = SchResId( STR_STACKED );
    OUString percentText = SchResId( STR_PERCENT );

    if( rParameter.b3DLook )
    {
        lcl_appendSubType(rSubTypeList,u"1"_ustr, firstText, getPreviewBitmap(Image(StockImage::Yes, BMP_AREAS_3D)));
        lcl_appendSubType(rSubTypeList,u"2"_ustr, stackedText, getPreviewBitmap(Image(StockImage::Yes, BMP_AREAS_3D_1)));
        lcl_appendSubType(rSubTypeList,u"3"_ustr, percentText, getPreviewBitmap(Image(StockImage::Yes, BMP_AREAS_3D_2)));
    }
    else
    {
        lcl_appendSubType(rSubTypeList,u"1"_ustr, firstText, getPreviewBitmap(Image(StockImage::Yes, BMP_AREAS_2D_1)));
        lcl_appendSubType(rSubTypeList,u"2"_ustr, stackedText, getPreviewBitmap(Image(StockImage::Yes, BMP_AREAS_2D)));
        lcl_appendSubType(rSubTypeList,u"3"_ustr, percentText, getPreviewBitmap(Image(StockImage::Yes, BMP_AREAS_2D_3)));
    }
}
OUString AreaChartDialogController::getChartName( sal_Int32 nId ) const
{
    switch (nId)
    {
        case 1:
            return SchResId( m_b3DLook ? STR_DEEP : STR_NORMAL );
        case 2:
            return SchResId( STR_STACKED );
        case 3:
            return SchResId( STR_PERCENT );
        default:
            break;
    }
    return OUString();
}
void AreaChartDialogController::adjustParameterToSubType( ChartTypeParameter& rParameter )
{
    rParameter.eCurveStyle = CurveStyle_LINES;

    if( rParameter.nSubTypeIndex>3 )
        rParameter.nSubTypeIndex = 1;
    switch( rParameter.nSubTypeIndex )
    {
        case 2:
            rParameter.eStackMode=GlobalStackMode_STACK_Y;
            break;
        case 3:
            rParameter.eStackMode=GlobalStackMode_STACK_Y_PERCENT;
            break;
        default:
            if( rParameter.b3DLook )
                rParameter.eStackMode=GlobalStackMode_STACK_Z;
            else
                rParameter.eStackMode=GlobalStackMode_NONE;
            break;
    }
}
void AreaChartDialogController::adjustParameterToMainType( ChartTypeParameter& rParameter )
{
    if( rParameter.b3DLook && rParameter.eStackMode == GlobalStackMode_NONE )
        rParameter.eStackMode = GlobalStackMode_STACK_Z;

    ChartTypeDialogController::adjustParameterToMainType( rParameter );
}

NetChartDialogController::NetChartDialogController()
{
    bSupports3D = false;
}

NetChartDialogController::~NetChartDialogController()
{
}

OUString NetChartDialogController::getName()
{
    return SchResId(STR_TYPE_NET);
}

OUString NetChartDialogController::getImage()
{
    return BMP_TYPE_NET;
}

bool NetChartDialogController::shouldShow_StackingControl() const
{
    return true;
}

const tTemplateServiceChartTypeParameterMap& NetChartDialogController::getTemplateMap() const
{
    static const tTemplateServiceChartTypeParameterMap s_aTemplateMap{
    //@todo need templates with symbols only
    {u"com.sun.star.chart2.template.NetSymbol"_ustr ,              ChartTypeParameter(1,false,false,GlobalStackMode_NONE,true,false)},
    {u"com.sun.star.chart2.template.StackedNetSymbol"_ustr ,       ChartTypeParameter(1,false,false,GlobalStackMode_STACK_Y,true,false)},
    {u"com.sun.star.chart2.template.PercentStackedNetSymbol"_ustr ,ChartTypeParameter(1,false,false,GlobalStackMode_STACK_Y_PERCENT,true,false)},

    {u"com.sun.star.chart2.template.Net"_ustr ,                    ChartTypeParameter(2,false,false,GlobalStackMode_NONE,true,true)},
    {u"com.sun.star.chart2.template.StackedNet"_ustr ,             ChartTypeParameter(2,false,false,GlobalStackMode_STACK_Y,true,true)},
    {u"com.sun.star.chart2.template.PercentStackedNet"_ustr ,      ChartTypeParameter(2,false,false,GlobalStackMode_STACK_Y_PERCENT,true,true)},

    {u"com.sun.star.chart2.template.NetLine"_ustr ,                ChartTypeParameter(3,false,false,GlobalStackMode_NONE,false,true)},
    {u"com.sun.star.chart2.template.StackedNetLine"_ustr ,         ChartTypeParameter(3,false,false,GlobalStackMode_STACK_Y,false,true)},
    {u"com.sun.star.chart2.template.PercentStackedNetLine"_ustr ,  ChartTypeParameter(3,false,false,GlobalStackMode_STACK_Y_PERCENT,false,true)},

    {u"com.sun.star.chart2.template.FilledNet"_ustr ,              ChartTypeParameter(4,false,false,GlobalStackMode_NONE,false,false)},
    {u"com.sun.star.chart2.template.StackedFilledNet"_ustr ,       ChartTypeParameter(4,false,false,GlobalStackMode_STACK_Y,false,false)},
    {u"com.sun.star.chart2.template.PercentStackedFilledNet"_ustr ,ChartTypeParameter(4,false,false,GlobalStackMode_STACK_Y_PERCENT,false,false)}};
    return s_aTemplateMap;
}
void NetChartDialogController::fillSubTypeList( weld::IconView& rSubTypeList, const ChartTypeParameter& rParameter )
{
    rSubTypeList.clear();

    OUString pointsOnlyText = SchResId( STR_POINTS_ONLY );
    OUString pointsAndLinesText = SchResId( STR_POINTS_AND_LINES );
    OUString linesOnlyText = SchResId( STR_LINES_ONLY );
    OUString filledText = SchResId( STR_FILLED );

    if( rParameter.eStackMode == GlobalStackMode_NONE )
    {
        lcl_appendSubType(rSubTypeList,u"1"_ustr, pointsOnlyText, getPreviewBitmap(Image(StockImage::Yes, BMP_NET_SYMB)));
        lcl_appendSubType(rSubTypeList,u"2"_ustr, pointsAndLinesText, getPreviewBitmap(Image(StockImage::Yes, BMP_NET_LINESYMB)));
        lcl_appendSubType(rSubTypeList,u"3"_ustr, linesOnlyText, getPreviewBitmap(Image(StockImage::Yes, BMP_NET)));
        lcl_appendSubType(rSubTypeList,u"4"_ustr, filledText, getPreviewBitmap(Image(StockImage::Yes, BMP_NET_FILL)));
    }
    else
    {
        lcl_appendSubType(rSubTypeList,u"1"_ustr, pointsOnlyText, getPreviewBitmap(Image(StockImage::Yes, BMP_NET_SYMB_STACK)));
        lcl_appendSubType(rSubTypeList,u"2"_ustr, pointsAndLinesText, getPreviewBitmap(Image(StockImage::Yes, BMP_NET_LINESYMB_STACK)));
        lcl_appendSubType(rSubTypeList,u"3"_ustr, linesOnlyText, getPreviewBitmap(Image(StockImage::Yes, BMP_NET_STACK)));
        lcl_appendSubType(rSubTypeList,u"4"_ustr, filledText, getPreviewBitmap(Image(StockImage::Yes, BMP_NET_FILL_STACK)));
    }
}
OUString NetChartDialogController::getChartName( sal_Int32 nId ) const
{
    switch (nId)
    {
        case 1:
            return SchResId( STR_POINTS_ONLY );
        case 2:
            return SchResId( STR_POINTS_AND_LINES );
        case 3:
            return SchResId( STR_LINES_ONLY );
        case 4:
            return SchResId( STR_FILLED );
        default:
            break;
    }
    return OUString();
}
void NetChartDialogController::adjustParameterToSubType( ChartTypeParameter& rParameter )
{
    rParameter.b3DLook = false;
    if(rParameter.eStackMode==GlobalStackMode_STACK_Z)
        rParameter.eStackMode = GlobalStackMode_NONE;

    switch( rParameter.nSubTypeIndex )
    {
        case 2:
            rParameter.bSymbols = true;
            rParameter.bLines = true;
            break;
        case 3:
            rParameter.bSymbols = false;
            rParameter.bLines = true;
            break;
        case 4:
            rParameter.bSymbols = false;
            rParameter.bLines = false;
            break;
        default:
            rParameter.bSymbols = true;
            rParameter.bLines = false;
            break;
    }
}
StockChartDialogController::StockChartDialogController()
{
    bSupports3D = false;
}

StockChartDialogController::~StockChartDialogController()
{
}

OUString StockChartDialogController::getName()
{
    return SchResId(STR_TYPE_STOCK);
}

OUString StockChartDialogController::getImage()
{
    return BMP_TYPE_STOCK;
}

const tTemplateServiceChartTypeParameterMap& StockChartDialogController::getTemplateMap() const
{
    static const tTemplateServiceChartTypeParameterMap s_aTemplateMap{
    {u"com.sun.star.chart2.template.StockLowHighClose"_ustr ,          ChartTypeParameter(1)},
    {u"com.sun.star.chart2.template.StockOpenLowHighClose"_ustr ,      ChartTypeParameter(2)},
    {u"com.sun.star.chart2.template.StockVolumeLowHighClose"_ustr ,    ChartTypeParameter(3)},
    {u"com.sun.star.chart2.template.StockVolumeOpenLowHighClose"_ustr ,ChartTypeParameter(4)}};
    return s_aTemplateMap;
}

void StockChartDialogController::fillSubTypeList( weld::IconView& rSubTypeList, const ChartTypeParameter& /*rParameter*/ )
{
    rSubTypeList.clear();

    OUString stock1Text = SchResId(STR_STOCK_1);
    OUString stock2Text = SchResId(STR_STOCK_2);
    OUString stock3Text = SchResId(STR_STOCK_3);
    OUString stock4Text = SchResId(STR_STOCK_4);

    lcl_appendSubType(rSubTypeList,u"1"_ustr, stock1Text, getPreviewBitmap(Image(StockImage::Yes, BMP_STOCK_1)));
    lcl_appendSubType(rSubTypeList,u"2"_ustr, stock2Text, getPreviewBitmap(Image(StockImage::Yes, BMP_STOCK_2)));
    lcl_appendSubType(rSubTypeList,u"3"_ustr, stock3Text, getPreviewBitmap(Image(StockImage::Yes, BMP_STOCK_3)));
    lcl_appendSubType(rSubTypeList,u"4"_ustr, stock4Text, getPreviewBitmap(Image(StockImage::Yes, BMP_STOCK_4)));
}

OUString StockChartDialogController::getChartName( sal_Int32 nId ) const
{
    switch (nId)
    {
        case 1:
            return SchResId( STR_STOCK_1 );
        case 2:
            return SchResId( STR_STOCK_2 );
        case 3:
            return SchResId( STR_STOCK_3 );
        case 4:
            return SchResId( STR_STOCK_4 );
        default:
            break;
    }
    return OUString();
}

void StockChartDialogController::adjustParameterToSubType( ChartTypeParameter& rParameter )
{
    rParameter.b3DLook = false;
    rParameter.eStackMode = GlobalStackMode_NONE;
}

CombiColumnLineChartDialogController::CombiColumnLineChartDialogController()
{
    bSupports3D = false;
}

OUString CombiColumnLineChartDialogController::getName()
{
    return SchResId(STR_TYPE_COMBI_COLUMN_LINE);
}

OUString CombiColumnLineChartDialogController::getImage()
{
    return BMP_TYPE_COLUMN_LINE;
}

const tTemplateServiceChartTypeParameterMap& CombiColumnLineChartDialogController::getTemplateMap() const
{
    static const tTemplateServiceChartTypeParameterMap s_aTemplateMap{
    {u"com.sun.star.chart2.template.ColumnWithLine"_ustr ,             ChartTypeParameter(1)},
    {u"com.sun.star.chart2.template.StackedColumnWithLine"_ustr ,      ChartTypeParameter(2,false,false,GlobalStackMode_STACK_Y)}};
    return s_aTemplateMap;
}

void CombiColumnLineChartDialogController::fillSubTypeList( weld::IconView& rSubTypeList, const ChartTypeParameter& /*rParameter*/ )
{
    rSubTypeList.clear();

    OUString lineColumnText = SchResId(STR_LINE_COLUMN);
    OUString lineStackedColumnText = SchResId(STR_LINE_STACKEDCOLUMN);

    lcl_appendSubType(rSubTypeList,u"1"_ustr, lineColumnText, getPreviewBitmap(Image(StockImage::Yes, BMP_COLUMN_LINE)));
    lcl_appendSubType(rSubTypeList,u"2"_ustr, lineStackedColumnText, getPreviewBitmap(Image(StockImage::Yes, BMP_COLUMN_LINE_STACKED)));
}

OUString CombiColumnLineChartDialogController::getChartName( sal_Int32 nId ) const
{
    switch (nId)
    {
        case 1:
            return SchResId( STR_LINE_COLUMN );
        case 2:
            return SchResId( STR_LINE_STACKEDCOLUMN );
        default:
            break;
    }
    return OUString();
}

void CombiColumnLineChartDialogController::showExtraControls(weld::Builder* pBuilder)
{
    if (!m_xFT_NumberOfLines)
    {
        m_xFT_NumberOfLines = pBuilder->weld_label(u"nolinesft"_ustr);
    }
    if (!m_xMF_NumberOfLines)
    {
        m_xMF_NumberOfLines = pBuilder->weld_spin_button(u"nolines"_ustr);

        m_xMF_NumberOfLines->set_increments(1, 10);
        m_xMF_NumberOfLines->set_range(1, 100);

        m_xMF_NumberOfLines->connect_value_changed( LINK( this, CombiColumnLineChartDialogController, ChangeLineCountHdl ) );
    }

    m_xFT_NumberOfLines->show();
    m_xMF_NumberOfLines->show();
}

void CombiColumnLineChartDialogController::hideExtraControls() const
{
    if (m_xFT_NumberOfLines)
        m_xFT_NumberOfLines->hide();
    if (m_xMF_NumberOfLines)
        m_xMF_NumberOfLines->hide();
}

void CombiColumnLineChartDialogController::fillExtraControls(
                  const rtl::Reference<::chart::ChartModel>& xChartModel
                , const uno::Reference< beans::XPropertySet >& xTemplateProps ) const
{
    if (!m_xMF_NumberOfLines)
        return;

    rtl::Reference< Diagram > xDiagram = xChartModel->getFirstChartDiagram();
    if(!xDiagram.is())
        return;

    sal_Int32 nNumLines = 0;

    if(xTemplateProps.is())
    {
        try
        {
            xTemplateProps->getPropertyValue( u"NumberOfLines"_ustr ) >>= nNumLines;
        }
        catch( const cpo::uno::Exception & )
        {
            DBG_UNHANDLED_EXCEPTION("chart2");
        }
    }
    if( nNumLines < 0 )
        nNumLines = 0;
    m_xMF_NumberOfLines->set_value(nNumLines);

    sal_Int32 nMaxLines = xChartModel->getDataSeries().size() - 1;
    if( nMaxLines < 0 )
        nMaxLines = 0;
    m_xMF_NumberOfLines->set_max(nMaxLines);
}
void CombiColumnLineChartDialogController::setTemplateProperties( const uno::Reference< beans::XPropertySet >& xTemplateProps ) const
{
    if( xTemplateProps.is() )
    {
        sal_Int32 nNumLines = m_xMF_NumberOfLines->get_value();
        xTemplateProps->setPropertyValue( u"NumberOfLines"_ustr , cpo::uno::Any(nNumLines) );
    }
}

IMPL_LINK_NOARG(CombiColumnLineChartDialogController, ChangeLineCountHdl, weld::SpinButton&, void)
{
    if( m_pChangeListener )
        m_pChangeListener->stateChanged();
}
void CombiColumnLineChartDialogController::adjustParameterToSubType( ChartTypeParameter& rParameter )
{
    rParameter.b3DLook = false;
    if(rParameter.eStackMode==GlobalStackMode_STACK_Z)
        rParameter.eStackMode = GlobalStackMode_NONE;

    switch( rParameter.nSubTypeIndex )
    {
        case 2:
            rParameter.eStackMode=GlobalStackMode_STACK_Y;
            break;
        default:
            rParameter.eStackMode=GlobalStackMode_NONE;
            break;
    }
}

//=========
// CorrelationCircleChartDialogController
//=========

CorrelationCircleChartDialogController::CorrelationCircleChartDialogController()
{
    bSupports3D = false;
}

CorrelationCircleChartDialogController::~CorrelationCircleChartDialogController()
{
}

OUString CorrelationCircleChartDialogController::getName()
{
    return SchResId(STR_TYPE_CORRELATION_CIRCLE);
}

OUString CorrelationCircleChartDialogController::getImage()
{
    return BMP_TYPE_CORRELATION_CIRCLE;
}

const tTemplateServiceChartTypeParameterMap&
    CorrelationCircleChartDialogController::getTemplateMap() const
{
    static const tTemplateServiceChartTypeParameterMap s_aTemplateMap{
        {u"com.sun.star.chart2.template.CorrelationCircle"_ustr , ChartTypeParameter(1,true)}};
    return s_aTemplateMap;
}

void CorrelationCircleChartDialogController::fillSubTypeList( weld::IconView& rSubTypeList, const ChartTypeParameter& /*rParameter*/ )
{
    rSubTypeList.clear();

    lcl_appendSubType(rSubTypeList, u"1"_ustr, SchResId(STR_CORRELATION_CIRCLE),
                      getPreviewBitmap(Image(StockImage::Yes, BMP_CORRELATION_CIRCLE)));
}

OUString CorrelationCircleChartDialogController::getChartName( sal_Int32 nId ) const
{
    switch (nId)
    {
        case 1:
            return SchResId( STR_CORRELATION_CIRCLE );
        default:
            break;
    }
    return OUString();
}

void CorrelationCircleChartDialogController::adjustParameterToSubType( ChartTypeParameter& rParameter )
{
    rParameter.b3DLook = false;
    rParameter.eStackMode = GlobalStackMode_NONE;
    rParameter.bXAxisWithValues = true;
}

//=========
// BubbleChartDialogController
//=========

BubbleChartDialogController::BubbleChartDialogController()
{
}

BubbleChartDialogController::~BubbleChartDialogController()
{
}

OUString BubbleChartDialogController::getName()
{
    return SchResId(STR_TYPE_BUBBLE);
}

OUString BubbleChartDialogController::getImage()
{
    return BMP_TYPE_BUBBLE;
}

const tTemplateServiceChartTypeParameterMap& BubbleChartDialogController::getTemplateMap() const
{
    static const tTemplateServiceChartTypeParameterMap s_aTemplateMap{
        {u"com.sun.star.chart2.template.Bubble"_ustr ,          ChartTypeParameter(1,true)}};
    return s_aTemplateMap;
}
void BubbleChartDialogController::fillSubTypeList( weld::IconView& rSubTypeList, const ChartTypeParameter& /*rParameter*/ )
{
    rSubTypeList.clear();

    OUString bubble1Text = SchResId(STR_BUBBLE_1);

    lcl_appendSubType(rSubTypeList,u"1"_ustr, bubble1Text, getPreviewBitmap(Image(StockImage::Yes, BMP_BUBBLE_1)));
}
OUString BubbleChartDialogController::getChartName( sal_Int32 nId ) const
{
    switch (nId)
    {
        case 1:
            return SchResId( STR_BUBBLE_1 );
        default:
            break;
    }
    return OUString();
}
void BubbleChartDialogController::adjustParameterToSubType( ChartTypeParameter& rParameter )
{
    rParameter.b3DLook = false;
    rParameter.eStackMode = GlobalStackMode_NONE;
}
} //namespace chart

/* vim:set shiftwidth=4 softtabstop=4 expandtab: */
