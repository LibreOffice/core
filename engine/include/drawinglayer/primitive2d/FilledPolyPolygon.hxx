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

#pragma once

#include <drawinglayer/drawinglayerdllapi.h>

#include <basegfx/polygon/b2dfillrule.hxx>
#include <basegfx/polygon/b2dpolypolygon.hxx>

#include <mutex>

namespace drawinglayer::primitive2d
{
/// A polypolygon and the rule to fill it with
class DRAWINGLAYER_DLLPUBLIC FilledPolyPolygon
{
    basegfx::B2DPolyPolygon maPolyPolygon;
    basegfx::FillRule meFillRule;

    /// maPolyPolygon reshaped so that the even-odd rule fills the same area, made on first use
    mutable std::once_flag maEvenOddOnce;
    mutable basegfx::B2DPolyPolygon maEvenOddPolyPolygon;

    void createEvenOddPolyPolygon() const;

public:
    FilledPolyPolygon(basegfx::B2DPolyPolygon aPolyPolygon, basegfx::FillRule eFillRule);

    /// The geometry to fill with the even-odd rule
    const basegfx::B2DPolyPolygon& getEvenOdd() const;
    /// The geometry as given, to fill with getFillRule
    const basegfx::B2DPolyPolygon& getForFillRule() const { return maPolyPolygon; }
    basegfx::FillRule getFillRule() const { return meFillRule; }

    bool operator==(const FilledPolyPolygon& rOther) const
    {
        return maPolyPolygon == rOther.maPolyPolygon && meFillRule == rOther.meFillRule;
    }
};
}

/* vim:set shiftwidth=4 softtabstop=4 expandtab cinoptions=b1,g0,N-s cinkeys+=0=break: */
