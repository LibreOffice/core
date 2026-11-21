/* -*- Mode: C++; tab-width: 4; indent-tabs-mode: nil; c-basic-offset: 4; fill-column: 100 -*- */
/*
 * Copyright the Collabora Office contributors.
 *
 * SPDX-License-Identifier: MPL-2.0
 *
 * This Source Code Form is subject to the terms of the Mozilla Public
 * License, v. 2.0. If a copy of the MPL was not distributed with this
 * file, You can obtain one at http://mozilla.org/MPL/2.0/.
 */

#include <drawinglayer/primitive2d/FilledPolyPolygon.hxx>

#include <basegfx/polygon/b2dpolypolygoncutter.hxx>

#include <utility>

namespace drawinglayer::primitive2d
{
FilledPolyPolygon::FilledPolyPolygon(basegfx::B2DPolyPolygon aPolyPolygon,
                                     basegfx::FillRule eFillRule)
    : maPolyPolygon(std::move(aPolyPolygon))
    , meFillRule(eFillRule)
{
}

void FilledPolyPolygon::createEvenOddPolyPolygon() const
{
    maEvenOddPolyPolygon = basegfx::utils::createNonzeroConform(maPolyPolygon);
}

const basegfx::B2DPolyPolygon& FilledPolyPolygon::getEvenOdd() const
{
    if (meFillRule == basegfx::FillRule::EvenOdd)
        return maPolyPolygon;

    std::call_once(maEvenOddOnce, &FilledPolyPolygon::createEvenOddPolyPolygon, this);
    return maEvenOddPolyPolygon;
}
}

/* vim:set shiftwidth=4 softtabstop=4 expandtab cinoptions=b1,g0,N-s cinkeys+=0=break: */
