/* -*- Mode: C++; tab-width: 4; indent-tabs-mode: nil; c-basic-offset: 4 -*- */
/*
 * This file is part of the Collabora Office project.
 *
 * This Source Code Form is subject to the terms of the Mozilla Public
 * License, v. 2.0. If a copy of the MPL was not distributed with this
 * file, You can obtain one at http://mozilla.org/MPL/2.0/.
 */

#include "ParetoLineChartTypeTemplate.hxx"
#include "ParetoLineChartType.hxx"
#include "HistogramChartType.hxx"
#include "LineChartType.hxx"
#include <CommonConverters.hxx>
#include <BaseCoordinateSystem.hxx>
#include <Diagram.hxx>
#include <DiagramHelper.hxx>
#include <DataSeries.hxx>
#include <DataSeriesHelper.hxx>
#include <PropertyHelper.hxx>
#include <com/sun/star/beans/PropertyAttribute.hpp>
#include <com/sun/star/drawing/LineStyle.hpp>
#include <com/sun/star/chart2/DataPointGeometry3D.hpp>
#include <cpo/uno/XComponentContext.hpp>
#include <comphelper/diagnose_ex.hxx>
#include <servicenames_charttypes.hxx>

#include <algorithm>

using namespace ::com::sun::star;
using namespace ::cpo;

using ::cpo::uno::Reference;
using ::cpo::uno::Sequence;
using ::com::sun::star::beans::Property;

namespace
{

// Empty placeholder functions
void lcl_AddPropertiesToVector([[maybe_unused]] std::vector< Property > & rOutProperties )
{
    // None to add, but put it in as a placeholder
}

::chart::tPropertyValueMap& StaticParetoLineChartTypeTemplateDefaults()
{
    static ::chart::tPropertyValueMap aStaticDefaults =
        []()
        {
            ::chart::tPropertyValueMap aOutMap;
            return aOutMap;
        }();
    return aStaticDefaults;
}

::cppu::OPropertyArrayHelper& StaticParetoLineChartTypeTemplateInfoHelper()
{
    static ::cppu::OPropertyArrayHelper aPropHelper = []() {
        std::vector<css::beans::Property> aProperties;
        lcl_AddPropertiesToVector(aProperties);

        std::sort(aProperties.begin(), aProperties.end(), ::chart::PropertyNameLess());

        return comphelper::containerToSequence(aProperties);
    }();
    return aPropHelper;
};

} // anonymous namespace

namespace chart
{
ParetoLineChartTypeTemplate::ParetoLineChartTypeTemplate(
    Reference<cpo::uno::XComponentContext> const& xContext, const OUString& rServiceName)
    : ChartTypeTemplate(xContext, rServiceName)
{
}

ParetoLineChartTypeTemplate::~ParetoLineChartTypeTemplate() {}

// ____ ChartTypeTemplate ____
bool ParetoLineChartTypeTemplate::matchesTemplate2(
        const rtl::Reference<::chart::Diagram>& xDiagram,
        [[maybe_unused]] bool bAdaptProperties)
{
    bool bResult = false;

    if( ! xDiagram.is())
        return bResult;

    try
    {
        rtl::Reference< ChartType > xHistogramChartType;
        rtl::Reference< BaseCoordinateSystem > xHistogramChartCooSys;
        rtl::Reference< ChartType > xLineChartType;
        sal_Int32 nNumberOfChartTypes = 0;

        for( rtl::Reference< BaseCoordinateSystem > const & coords : xDiagram->getBaseCoordinateSystems() )
        {
            const std::vector< rtl::Reference< ChartType > > aChartTypeSeq( coords->getChartTypes2());
            for( rtl::Reference< ChartType > const & chartType : aChartTypeSeq )
            {
                ++nNumberOfChartTypes;
                if( nNumberOfChartTypes > 2 )
                    break;
                OUString aCTService = chartType->getChartType();
                if( aCTService == CHART2_SERVICE_NAME_CHARTTYPE_HISTOGRAM )
                {
                    xHistogramChartType = chartType;
                    xHistogramChartCooSys = coords;
                }
                else if( aCTService == CHART2_SERVICE_NAME_CHARTTYPE_LINE )
                    xLineChartType = chartType;
            }
            if( nNumberOfChartTypes > 2 )
                break;
        }

        if (nNumberOfChartTypes == 2 && xHistogramChartType.is() && xLineChartType.is())
        {
            OSL_ASSERT( xHistogramChartCooSys.is());

            bResult = true;
        }
    }
    catch( const cpo::uno::Exception & )
    {
        DBG_UNHANDLED_EXCEPTION("chart2");
    }

    return bResult;
}

std::vector<rtl::Reference<ChartType>> ParetoLineChartTypeTemplate::createBareChartTypes()
{
    return { new ParetoLineChartType() };
}

// ____ OPropertySet ____
void ParetoLineChartTypeTemplate::GetDefaultValue(sal_Int32 nHandle, cpo::uno::Any& rAny) const
{
    const tPropertyValueMap& rStaticDefaults = StaticParetoLineChartTypeTemplateDefaults();
    tPropertyValueMap::const_iterator aFound(rStaticDefaults.find(nHandle));
    if (aFound == rStaticDefaults.end())
        rAny.clear();
    else
        rAny = (*aFound).second;
}

::cppu::IPropertyArrayHelper& ParetoLineChartTypeTemplate::getInfoHelper()
{
    return StaticParetoLineChartTypeTemplateInfoHelper();
}

// ____ XPropertySet ____
Reference<beans::XPropertySetInfo> ParetoLineChartTypeTemplate::getPropertySetInfo()
{
    static uno::Reference<beans::XPropertySetInfo> xPropertySetInfo(
        ::cppu::OPropertySetHelper::createPropertySetInfo(
            StaticParetoLineChartTypeTemplateInfoHelper()));
    return xPropertySetInfo;
}

void ParetoLineChartTypeTemplate::createChartTypes(
    const std::vector< std::vector< rtl::Reference< DataSeries > > > & aSeriesSeq,
    const std::vector< rtl::Reference< BaseCoordinateSystem > > & rCoordSys,
    const std::vector< rtl::Reference< ChartType > >& aOldChartTypesSeq )
{
    if( rCoordSys.empty() )
        return;

    try
    {
        const std::vector< rtl::Reference< DataSeries > > aFlatSeriesSeq( FlattenSequence( aSeriesSeq ));
        sal_Int32 nNumberOfSeries = aFlatSeriesSeq.size();
        sal_Int32 nNumberOfLines = nNumberOfSeries >= 1 ? 1 : 0;
        sal_Int32 nNumberOfParetos = nNumberOfSeries >= 1 ? 1 : 0;

        // Histogram

        rtl::Reference< ChartType > xHistCT = new HistogramChartType();

        ChartTypeTemplate::copyPropertiesFromOldToNewCoordinateSystem(
                aOldChartTypesSeq, xHistCT );

        rCoordSys[ 0 ]->setChartTypes( std::vector{xHistCT} );

        if (nNumberOfParetos > 0) {
            std::vector< rtl::Reference< DataSeries > > aHistogramSeq( 1 );
            std::copy( aFlatSeriesSeq.begin(),
                         aFlatSeriesSeq.begin() + 1,
                         aHistogramSeq.begin());
            xHistCT->setDataSeries( aHistogramSeq );
        }

        // Lines

        // createCalculatedDataSeries() has been called on the data, so the
        // pareto should have the final data. Grab that and give it to the line
        // chart (which will still need to do incremental summation)

        rtl::Reference< ChartType > xLineCT = new LineChartType();
        rCoordSys[ 0 ]->addChartType( xLineCT );

        if (nNumberOfLines > 0) {
            // re-use the same data for the line chart
            cpo::uno::Sequence<cpo::uno::Reference<com::sun::star::chart2::XDataSeries> > aLineSeq( 1 );
            aLineSeq = xHistCT->getDataSeries();
            xLineCT->setDataSeries( aLineSeq );
        }
    }
    catch( const cpo::uno::Exception & )
    {
        DBG_UNHANDLED_EXCEPTION("chart2");
    }
}

void ParetoLineChartTypeTemplate::applyStyle2(const rtl::Reference<DataSeries>& xSeries,
                                              ::sal_Int32 nChartTypeIndex, ::sal_Int32 nSeriesIndex,
                                              ::sal_Int32 nSeriesCount)
{
    ChartTypeTemplate::applyStyle2(xSeries, nChartTypeIndex, nSeriesIndex, nSeriesCount);

    if( nChartTypeIndex==0 ) // histogram/pareto
    {
        xSeries->setPropertyAlsoToAllAttributedDataPoints( u"BorderStyle"_ustr,
                cpo::uno::Any( drawing::LineStyle_NONE ) );
    }
    else if( nChartTypeIndex==1 ) // line
    {
        xSeries->switchLinesOnOrOff( true );
        xSeries->switchSymbolsOnOrOff( false, nSeriesIndex );
        xSeries->makeLinesThickOrThin( true );
    }
}

void ParetoLineChartTypeTemplate::resetStyles2(const rtl::Reference<::chart::Diagram>& xDiagram)
{
    ChartTypeTemplate::resetStyles2(xDiagram);
    std::vector<rtl::Reference<DataSeries>> aSeriesVec(xDiagram->getDataSeries());
    cpo::uno::Any aLineStyleAny(drawing::LineStyle_NONE);
    for (auto const& series : aSeriesVec)
    {
        if (series->getPropertyValue(u"BorderStyle"_ustr) == aLineStyleAny)
        {
            series->setPropertyToDefault(u"BorderStyle"_ustr);
        }
    }

    xDiagram->setVertical(false);
}

IMPLEMENT_FORWARD_XINTERFACE2(ParetoLineChartTypeTemplate, ChartTypeTemplate, OPropertySet)
IMPLEMENT_FORWARD_XTYPEPROVIDER2(ParetoLineChartTypeTemplate, ChartTypeTemplate, OPropertySet)

} //  namespace chart

/* vim:set shiftwidth=4 softtabstop=4 expandtab: */
