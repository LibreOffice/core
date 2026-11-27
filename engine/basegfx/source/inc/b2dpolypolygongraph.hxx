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

#include <basegfx/polygon/b2dfillrule.hxx>
#include <basegfx/polygon/b2dpolypolygon.hxx>

namespace basegfx::utils
{
// Fill: the area of the first operand alone, the others combine both operands
enum class PolygonOperation
{
    Fill,
    Or,
    And,
    Xor,
    Diff
};

/** the area of eOperation on rFirst and rSecond, each filled by its own rule, as polygons that
    cross neither themselves nor each other, so even-odd and nonzero give the same area. Outer
    polygons and holes have opposite orientation, curves stay curves and a segment that is not
    cut keeps its control points

    @param pCrossingLimit
    the most crossings the edges may have, set to 0 when there are more or the coordinates do
    not fit the grid (not finite, or an extent too small for its cells); the result then ignores
    the crossings
*/
B2DPolyPolygon solvePolygonsByGraph(const B2DPolyPolygon& rFirst, FillRule eFirstRule,
                                    const B2DPolyPolygon& rSecond, FillRule eSecondRule,
                                    PolygonOperation eOperation, size_t* pCrossingLimit = nullptr);

/** the parts of the lines rStroke inside the area rClip, filled by eClipRule, or with bInside
    false the parts outside of it. A part on the border of rClip counts as inside when rClip is on
    one side of it. A closed line stays closed when all of it is kept, else it gives open lines,
    one per run, and a run over its start is one line. Curves stay curves

    @param pCrossingLimit
    the most crossings of the lines with rClip, set to 0 when there are more or the coordinates
    do not fit the grid; the result is then empty for inside and rStroke for outside
*/
B2DPolyPolygon clipStrokeByGraph(const B2DPolyPolygon& rStroke, const B2DPolyPolygon& rClip,
                                 FillRule eClipRule, bool bInside,
                                 size_t* pCrossingLimit = nullptr);
}

/* vim:set shiftwidth=4 softtabstop=4 expandtab cinoptions=b1,g0,N-s cinkeys+=0=break: */
