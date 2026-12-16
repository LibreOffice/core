/* -*- Mode: C++; tab-width: 4; indent-tabs-mode: nil; c-basic-offset: 4; fill-column: 100 -*- */
/*
 * This file is part of the Collabora Office project.
 *
 * This Source Code Form is subject to the terms of the Mozilla Public
 * License, v. 2.0. If a copy of the MPL was not distributed with this
 * file, You can obtain one at http://mozilla.org/MPL/2.0/.
 */

#pragma once

#include "BarChart.hxx"
#include "BarPositionHelper.hxx"

#include <memory>

namespace chart
{
class WaterfallChart : public BarChart
{
public:
    WaterfallChart() = delete;

    WaterfallChart(const rtl::Reference<ChartType>& xChartTypeModel, sal_Int32 nDimensionCount);
    virtual ~WaterfallChart() override;

    virtual void createShapes() override;

    // The range of the running totals of all series
    virtual std::pair<double, double> getMinimumAndMaximumYInRange(
            double fMinimumX, double fMaximumX, sal_Int32 nAxisIndex) override;

protected:
    virtual void createRegressionCurvesShapes( VDataSeries const & rVDataSeries,
                            const rtl::Reference<SvxShapeGroupAnyD>& xTarget,
                            const rtl::Reference<SvxShapeGroupAnyD>& xEquationTarget,
                            bool bMaySkipPoints ) override;

private:
    std::vector<double> m_aCumulativeSum;

    // functions
    size_t findMaxSeriesForAccumulation() const;

    // Clip to max value range
    virtual bool clipValRange([[maybe_unused]] BarPositionHelper* pPosHelper,
            [[maybe_unused]] double* pLowerY, [[maybe_unused]] double* pUpperY,
            [[maybe_unused]] bool bDrawConnectionLines,
            [[maybe_unused]] bool* pOnlyConnectionLinesForThisPoint) const override
    { return false; }

    virtual double getBarShift(BarPositionHelper* pPosHelper, sal_Int32 nSeries,
            double fLowerYValue, double fUpperYValue, double fLogicBarHeight) override;

    // Rises are filled with the first color of the color scheme, and falls with the second
    virtual void setBarFillColor(SvxShape& rShape, bool bPositive) override;
};

} // namespace chart

/* vim:set shiftwidth=4 softtabstop=4 expandtab cinoptions=b1,g0,N-s cinkeys+=0=break: */
