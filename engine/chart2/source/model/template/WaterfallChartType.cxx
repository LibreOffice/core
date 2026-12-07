/* -*- Mode: C++; tab-width: 4; indent-tabs-mode: nil; c-basic-offset: 4 -*- */
/*
 * This file is part of the Collabora Office project.
 *
 * This Source Code Form is subject to the terms of the Mozilla Public
 * License, v. 2.0. If a copy of the MPL was not distributed with this
 * file, You can obtain one at http://mozilla.org/MPL/2.0/.
 */

#include "WaterfallChartType.hxx"
#include <servicenames_charttypes.hxx>
#include <Axis.hxx>
#include <AxisHelper.hxx>
#include <AxisIndexDefines.hxx>
#include <CartesianCoordinateSystem.hxx>
#include <PropertyHelper.hxx>

#include <com/sun/star/beans/PropertyAttribute.hpp>
#include <com/sun/star/chart2/AxisType.hpp>

#include <cppuhelper/supportsservice.hxx>

namespace cpo::uno { class XComponentContext; }

using namespace ::com::sun::star;
using namespace ::cpo;
using ::cpo::uno::Sequence;
using ::com::sun::star::beans::Property;

namespace
{
enum
{
    PROP_WATERFALLCHARTTYPE_OVERLAP_SEQUENCE,
    PROP_WATERFALLCHARTTYPE_GAPWIDTH_SEQUENCE
};

void lcl_AddPropertiesToVector(std::vector<Property>& rOutProperties)
{
    rOutProperties.emplace_back(u"OverlapSequence"_ustr, PROP_WATERFALLCHARTTYPE_OVERLAP_SEQUENCE,
                                cppu::UnoType<Sequence<sal_Int32>>::get(),
                                beans::PropertyAttribute::BOUND
                                    | beans::PropertyAttribute::MAYBEDEFAULT);

    rOutProperties.emplace_back(u"GapwidthSequence"_ustr, PROP_WATERFALLCHARTTYPE_GAPWIDTH_SEQUENCE,
                                cppu::UnoType<Sequence<sal_Int32>>::get(),
                                beans::PropertyAttribute::BOUND
                                    | beans::PropertyAttribute::MAYBEDEFAULT);
}

::cppu::OPropertyArrayHelper& StaticWaterfallChartTypeInfoHelper()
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
WaterfallChartType::WaterfallChartType() {}

WaterfallChartType::WaterfallChartType(const WaterfallChartType& rOther)
    : ChartType(rOther)
{
}

WaterfallChartType::~WaterfallChartType() {}

// ____ XCloneable ____
uno::Reference<util::XCloneable> WaterfallChartType::createClone()
{
    return uno::Reference<util::XCloneable>(new WaterfallChartType(*this));
}

rtl::Reference<ChartType> WaterfallChartType::cloneChartType() const
{
    return new WaterfallChartType(*this);
}

// ____ XChartType ____
OUString WaterfallChartType::getChartType() { return CHART2_SERVICE_NAME_CHARTTYPE_WATERFALL; }

// ____ OPropertySet ____
void WaterfallChartType::GetDefaultValue(sal_Int32 nHandle, cpo::uno::Any& rAny) const
{
    static const ::chart::tPropertyValueMap aStaticDefaults = []() {
        ::chart::tPropertyValueMap aTmp;
        Sequence<sal_Int32> aSeq{ 0, 0 };
        ::chart::PropertyHelper::setPropertyValueDefault(
            aTmp, PROP_WATERFALLCHARTTYPE_OVERLAP_SEQUENCE, aSeq);
        aSeq = { 100, 100 };
        ::chart::PropertyHelper::setPropertyValueDefault(
            aTmp, PROP_WATERFALLCHARTTYPE_GAPWIDTH_SEQUENCE, aSeq);
        return aTmp;
    }();
    tPropertyValueMap::const_iterator aFound(aStaticDefaults.find(nHandle));
    if (aFound == aStaticDefaults.end())
        rAny.clear();
    else
        rAny = (*aFound).second;
}

::cppu::IPropertyArrayHelper& WaterfallChartType::getInfoHelper()
{
    return StaticWaterfallChartTypeInfoHelper();
}

OUString WaterfallChartType::getImplementationName()
{
    return u"com.sun.star.comp.chart.WaterfallChartType"_ustr;
}

bool WaterfallChartType::supportsService(const OUString& rServiceName)
{
    return cppu::supportsService(this, rServiceName);
}

cpo::uno::Sequence<OUString> WaterfallChartType::getSupportedServiceNames()
{
    return { CHART2_SERVICE_NAME_CHARTTYPE_WATERFALL, u"com.sun.star.chart2.ChartType"_ustr };
}

} //  namespace chart

extern "C" SAL_DLLPUBLIC_EXPORT cpo::uno::XInterface*
com_sun_star_comp_chart_WaterfallChartType_get_implementation(cpo::uno::XComponentContext* /*context*/,
                                                           cpo::uno::Sequence<cpo::uno::Any> const&)
{
    return cppu::acquire(new ::chart::WaterfallChartType);
}

/* vim:set shiftwidth=4 softtabstop=4 expandtab: */
