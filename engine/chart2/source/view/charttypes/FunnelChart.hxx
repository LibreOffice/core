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
class FunnelChart : public BarChart
{
public:
    FunnelChart() = delete;

    FunnelChart(const rtl::Reference<ChartType>& xChartTypeModel, sal_Int32 nDimensionCount);
    virtual ~FunnelChart() override;

    virtual void createShapes() override;

private:
    BarPositionHelper m_aMainPosHelper;
    cpo::uno::Sequence<sal_Int32> m_aGapwidthSequence;

    // functions
    virtual bool clipValRange([[maybe_unused]] BarPositionHelper* pPosHelper,
            [[maybe_unused]] double* pLowerY, [[maybe_unused]] double* pUpperY,
            [[maybe_unused]] bool bDrawConnectionLines,
            [[maybe_unused]] bool* pOnlyConnectionLinesForThisPoint) const override
    { return false; }

    virtual double getBarShift(BarPositionHelper* pPosHelper, sal_Int32 nSeries,
            double fLowerYValue, double fUpperYValue, double fLogicBarHeight) override;

    // Funnel bars are not clipped
    virtual std::optional<std::vector<std::vector<css::drawing::Position3D>>>
    createBarClipPolygon([[maybe_unused]] BarPositionHelper* pPosHelper,
            [[maybe_unused]] double fLogicX, [[maybe_unused]] double fLogicBarWidth,
            [[maybe_unused]] double fLowerYValue, [[maybe_unused]] double fUpperYValue,
            [[maybe_unused]] double fLogicZ) const override
    { return std::nullopt; }
};

} // namespace chart

/* vim:set shiftwidth=4 softtabstop=4 expandtab cinoptions=b1,g0,N-s cinkeys+=0=break: */
