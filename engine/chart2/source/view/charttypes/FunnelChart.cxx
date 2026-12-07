/* -*- Mode: C++; tab-width: 4; indent-tabs-mode: nil; c-basic-offset: 4; fill-column: 100 -*- */
/*
 * This file is part of the Collabora Office project.
 *
 * This Source Code Form is subject to the terms of the Mozilla Public
 * License, v. 2.0. If a copy of the MPL was not distributed with this
 * file, You can obtain one at http://mozilla.org/MPL/2.0/.
 */

#include "FunnelChart.hxx"

#include <ChartType.hxx>
#include <ChartModel.hxx>

#include <AxisIndexDefines.hxx>
#include <Clipping.hxx>
#include <CommonConverters.hxx>
#include <DateHelper.hxx>
#include <ObjectIdentifier.hxx>
#include <LabelPositionHelper.hxx>
#include <ShapeFactory.hxx>

#include <comphelper/diagnose_ex.hxx>
#include <comphelper/scopeguard.hxx>
#include <rtl/math.hxx>
#include <svx/scene3d.hxx>

#include <com/sun/star/chart/DataLabelPlacement.hpp>
#include <com/sun/star/chart2/DataPointGeometry3D.hpp>

namespace chart
{
FunnelChart::FunnelChart(const rtl::Reference<ChartType>& xChartTypeModel,
                         sal_Int32 nDimensionCount)
    : BarChart(xChartTypeModel, nDimensionCount)
{
    // We only support 2 dimensional funnel charts
    assert(nDimensionCount == 2 && "FunnelChart only supports 2D charts");

    // Runtime check for all builds
    if (nDimensionCount != 2)
    {
        // Log a warning or throw an exception if appropriate
        SAL_WARN("chart2", "FunnelChart created with invalid dimension count. Forcing 2D.");
    }

    PlotterBase::m_pPosHelper = &m_aMainPosHelper;
    VSeriesPlotter::m_pMainPosHelper = &m_aMainPosHelper;

    try
    {
        if (m_xChartTypeModel.is())
            m_xChartTypeModel->getPropertyValue(u"GapwidthSequence"_ustr) >>= m_aGapwidthSequence;
    }
    catch (const cpo::uno::Exception&)
    {
        TOOLS_WARN_EXCEPTION("chart2", "");
    }
}

FunnelChart::~FunnelChart() {}

void FunnelChart::createShapes()
{
    if (m_aZSlots.empty()) //No data series Available
        return;

    OSL_ENSURE(m_xLogicTarget.is() && m_xFinalTarget.is(),
               "FunnelChart is not properly initialized"); // Ensuring chart is properly initialized
    if (!(m_xLogicTarget.is() && m_xFinalTarget.is()))
        return;

    if (!m_pMainPosHelper)
        m_pMainPosHelper = new BarPositionHelper();

    BarChart::createShapes();
}

double FunnelChart::getBarShift(BarPositionHelper* pPosHelper, [[maybe_unused]] sal_Int32 nSeries,
        double fLowerY, double fUpperY,
        [[maybe_unused]] double fLogicBarHeight)
{
    // Center the bar around the middle of the value axis range
    double fScaledMinY = pPosHelper->getLogicMinY();
    double fScaledMaxY = pPosHelper->getLogicMaxY();
    pPosHelper->doLogicScaling(nullptr, &fScaledMinY, nullptr);
    pPosHelper->doLogicScaling(nullptr, &fScaledMaxY, nullptr);
    double fShift = (fScaledMinY + fScaledMaxY - fLowerY - fUpperY) / 2.0;

    return fShift;
}

} // namespace chart

/* vim:set shiftwidth=4 softtabstop=4 expandtab cinoptions=b1,g0,N-s cinkeys+=0=break: */
