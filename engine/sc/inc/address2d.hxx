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

#include "address.hxx"

#include <compare>

namespace sc
{
/**
 * The address of a cell within a sheet: a column and a row, with no sheet.
 */
struct Address2D
{
    SCCOL nCol = 0;
    SCROW nRow = 0;

    Address2D() = default;

    Address2D(SCCOL nColP, SCROW nRowP)
        : nCol(nColP)
        , nRow(nRowP)
    {
    }

    /** Take the column and the row of rPos, and drop its sheet. */
    explicit Address2D(const ScAddress& rPos)
        : nCol(rPos.Col())
        , nRow(rPos.Row())
    {
    }

    bool operator==(const Address2D&) const = default;
    auto operator<=>(const Address2D&) const = default;
};

/**
 * A cell range within a sheet, from its first cell to its last cell.
 */
struct Range2D
{
    Address2D aStart;
    Address2D aEnd;

    Range2D() = default;

    Range2D(const Address2D& rStart, const Address2D& rEnd)
        : aStart(rStart)
        , aEnd(rEnd)
    {
    }

    /** Make the range of one cell. */
    Range2D(SCCOL nCol, SCROW nRow)
        : aStart(nCol, nRow)
        , aEnd(nCol, nRow)
    {
    }

    Range2D(SCCOL nCol1, SCROW nRow1, SCCOL nCol2, SCROW nRow2)
        : aStart(nCol1, nRow1)
        , aEnd(nCol2, nRow2)
    {
    }

    /** Take the columns and the rows of rRange, and drop its sheets. */
    explicit Range2D(const ScRange& rRange)
        : aStart(rRange.aStart)
        , aEnd(rRange.aEnd)
    {
    }

    bool operator==(const Range2D&) const = default;
    auto operator<=>(const Range2D&) const = default;
};

} // namespace sc

/* vim:set shiftwidth=4 softtabstop=4 expandtab cinoptions=b1,g0,N-s cinkeys+=0=break: */
