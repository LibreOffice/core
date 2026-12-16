/* -*- Mode: C++; tab-width: 4; indent-tabs-mode: nil; c-basic-offset: 4; fill-column: 100 -*- */
/*
 * This file is part of the Collabora Office project.
 *
 * This Source Code Form is subject to the terms of the Mozilla Public
 * License, v. 2.0. If a copy of the MPL was not distributed with this
 * file, You can obtain one at http://mozilla.org/MPL/2.0/.
 */

#include "WaterfallChart.hxx"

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
#include <com/sun/star/chart2/XColorScheme.hpp>

#include <cmath>
#include <limits>

namespace chart
{
WaterfallChart::WaterfallChart(const rtl::Reference<ChartType>& xChartTypeModel,
                         sal_Int32 nDimensionCount)
    : BarChart(xChartTypeModel, nDimensionCount)
{
    // We only support 2 dimensional waterfall charts
    assert(nDimensionCount == 2 && "WaterfallChart only supports 2D charts");

    // Runtime check for all builds
    if (nDimensionCount != 2)
    {
        // Log a warning or throw an exception if appropriate
        SAL_WARN("chart2", "WaterfallChart created with invalid dimension count. Forcing 2D.");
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

WaterfallChart::~WaterfallChart() {}

void WaterfallChart::createShapes()
{
    if (m_aZSlots.empty()) //No data series Available
        return;

    OSL_ENSURE(m_xLogicTarget.is() && m_xFinalTarget.is(),
               "WaterfallChart is not properly initialized");
    if (!(m_xLogicTarget.is() && m_xFinalTarget.is()))
        return;

    const size_t nMaxSeries = findMaxSeriesForAccumulation();

    m_aCumulativeSum.resize(nMaxSeries, 0);

    BarChart::createShapes();
}

size_t WaterfallChart::findMaxSeriesForAccumulation() const
{
    size_t nMaxSeries = 0;

    for( auto& rZSlot : m_aZSlots ) {
        for (auto& rXSlot : rZSlot) {
            nMaxSeries = std::max(nMaxSeries, rXSlot.m_aSeriesVector.size());
        }
    }
    return nMaxSeries;
}

std::pair<double, double>
WaterfallChart::getMinimumAndMaximumYInRange([[maybe_unused]] double fMinimumX,
                                             [[maybe_unused]] double fMaximumX,
                                             [[maybe_unused]] sal_Int32 nAxisIndex)
{
    // Track cumulative sums of all series separately, and compute
    // max/min across all points and all series
    double fMinimum = std::numeric_limits<double>::infinity();
    double fMaximum = -std::numeric_limits<double>::infinity();
    std::vector<double> fCumulativeSum(1, 0);

    for (std::vector<VDataSeriesGroup> & rXSlots : m_aZSlots) {
        for (VDataSeriesGroup & rXSlot : rXSlots) {

            //iterate through the given categories
            if (fCumulativeSum.size() < rXSlot.m_aSeriesVector.size()) {
                fCumulativeSum.resize(rXSlot.m_aSeriesVector.size(), 0);
            }

            for (size_t i = 0; i < rXSlot.m_aSeriesVector.size(); ++i) {
                const std::unique_ptr<VDataSeries> & pSeries = rXSlot.m_aSeriesVector[i];
                for (sal_Int32 j = 0; j < pSeries->getTotalPointCount(); ++j) {
                    double fY = pSeries->getYValue( j );

                    if (!std::isnan(fY)) {
                        fCumulativeSum[i] += fY;
                    }

                    fMinimum = std::min(fMinimum, fCumulativeSum[i]);
                    fMaximum = std::max(fMaximum, fCumulativeSum[i]);
                }
            }
        }
    }
    if (std::isinf(fMinimum))
        fMinimum = std::numeric_limits<double>::quiet_NaN();
    if (std::isinf(fMaximum))
        fMaximum = std::numeric_limits<double>::quiet_NaN();
    return { fMinimum, fMaximum };
}

void WaterfallChart::setBarFillColor(SvxShape& rShape, bool bPositive)
{
    if (m_xColorScheme.is())
        rShape.setPropertyValue(u"FillColor"_ustr,
                                cpo::uno::Any(m_xColorScheme->getColorByIndex(bPositive ? 0 : 1)));
}

double WaterfallChart::getBarShift(BarPositionHelper* pPosHelper, sal_Int32 nSeries,
        [[maybe_unused]] double fLowerY, [[maybe_unused]] double fUpperY,
        double fLogicBarHeight)
{
    double fCumulativeValue = m_aCumulativeSum[nSeries];
    pPosHelper->doLogicScaling(nullptr, &fCumulativeValue, nullptr);

    m_aCumulativeSum[nSeries] += fLogicBarHeight;

    return fCumulativeValue;
}

void WaterfallChart::createRegressionCurvesShapes( VDataSeries const & rVDataSeries,
                            const rtl::Reference<SvxShapeGroupAnyD>& xTarget,
                            const rtl::Reference<SvxShapeGroupAnyD>& xEquationTarget,
                            bool bMaySkipPoints )
{
    VSeriesPlotter::createRegressionCurvesShapesImpl(rVDataSeries, xTarget,
            xEquationTarget, bMaySkipPoints, true);
}


} // namespace chart

/* vim:set shiftwidth=4 softtabstop=4 expandtab cinoptions=b1,g0,N-s cinkeys+=0=break: */
