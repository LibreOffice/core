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
#include "rangelst.hxx"
#include "scdllapi.h"

#include <formula/grammar.hxx>
#include <rtl/ustring.hxx>

#include <unordered_set>
#include <utility>
#include <vector>

class ScDocument;
class ScMarkData;
class ScTokenArray;

namespace sc
{
/**
 * Enters and resizes the array formulas of a document, and tracks the ones
 * that fill more than one cell, are blocked, or wait for a resize.
 *
 * Document-level: it must not depend on the doc shell or a view.
 */
class MatrixFormulas
{
    ScDocument& mrDoc;

    // Addresses of array formula origins currently in #SPILL! state.
    // Used to efficiently re-check those formulas after cell content changes.
    std::unordered_set<ScAddress> maSpilledFormulaCells;

    // Origins of dynamic array formulas that have auto expanded past 1x1.
    // A blocker placed inside one of these matrix ranges via undo/redo or
    // any other path that bypasses ResolveSpilledOutputs must re-collapse
    // the matrix. The additional fix-up pass walks this set looking for
    // foreign data sitting in the declared range.
    std::unordered_set<ScAddress> maExpandedDynamicArrays;

    // Origins of matrix formulas queued for a deferred resize (expand,
    // contract, or collapse-on-#SPILL!).
    std::unordered_set<ScAddress> maPendingMatrixResizes;

    // Ranges that a resize changed and that are not repainted yet.
    ScRangeList maResizedRanges;

    // Whether a matrix formula was resized, or became blocked or unblocked,
    // since the last call to popStateChanged().
    bool mbStateChanged = false;

    // Non-zero while a caller is iterating the cell store in a way that
    // cannot tolerate insertions/removals; guards processPendingMatrixResizes.
    // Set by ResizeGuard.
    int mnMatrixResizeGuard = 0;

public:
    explicit MatrixFormulas(ScDocument& rDoc);

    MatrixFormulas(const MatrixFormulas&) = delete;
    MatrixFormulas& operator=(const MatrixFormulas&) = delete;

    void markFormulaSpilled(const ScAddress& rPos)
    {
        if (maSpilledFormulaCells.insert(rPos).second)
            mbStateChanged = true;
    }

    void unmarkFormulaSpilled(const ScAddress& rPos)
    {
        if (maSpilledFormulaCells.erase(rPos))
            mbStateChanged = true;
    }

    bool isFormulaSpilled(const ScAddress& rPos) const
    {
        return maSpilledFormulaCells.contains(rPos);
    }

    const std::unordered_set<ScAddress>& getSpilledFormulaCells() const
    {
        return maSpilledFormulaCells;
    }

    // Expanded dynamic array tracking.
    void markExpandedDynamicArray(const ScAddress& rPosition)
    {
        maExpandedDynamicArrays.insert(rPosition);
    }

    void unmarkExpandedDynamicArray(const ScAddress& rPosition)
    {
        maExpandedDynamicArrays.erase(rPosition);
    }

    const std::unordered_set<ScAddress>& getExpandedDynamicArrays() const
    {
        return maExpandedDynamicArrays;
    }

    /// Collect every tracked expanded matrix master position that falls
    /// inside rRange on any selected tab.
    SC_DLLPUBLIC std::vector<ScAddress>
    collectExpandedDynamicArraysInRange(const ScMarkData& rMark, const ScRange& rRange) const;

    /// The output range of the dynamic array master at rOrigin. For a #SPILL! master this is
    /// the wanted range and rBlocked is set. False if there is no multi-cell master there.
    SC_DLLPUBLIC bool getDynamicArrayOutputRange(const ScAddress& rOrigin, ScRange& rRange,
                                                 bool& rBlocked) const;

    /// Like getDynamicArrayOutputRange, for the array that contains rCell. A #SPILL! master
    /// matches only at its origin cell.
    SC_DLLPUBLIC bool findDynamicArrayRangeAt(const ScAddress& rCell, ScRange& rRange,
                                              bool& rBlocked) const;

    /// Returns true if any non-origin cell in rRange holds data that isn't
    /// one of its reference cells.
    SC_DLLPUBLIC bool hasMatrixBlocker(const ScRange& rRange) const;

    SC_DLLPUBLIC void insertMatrixFormula(SCCOL nCol1, SCROW nRow1, SCCOL nCol2, SCROW nRow2,
                                          const ScMarkData& rMark, const OUString& rFormula,
                                          const ScTokenArray* p = nullptr,
                                          const formula::FormulaGrammar::Grammar
                                          = formula::FormulaGrammar::GRAM_DEFAULT,
                                          bool bDynamicArrayMaster = false);

    /** Returns true if any cell inside input range (rRange) other than the cells
        already covered by the declared nDeclCols x nDeclRows sub-range holds any
        data. */
    SC_DLLPUBLIC bool isMatrixSpillBlocked(const ScRange& rRange, SCCOL nDeclCols = 1,
                                           SCROW nDeclRows = 1) const;

    /** Resize an existing matrix formula at input position to the given dimensions.
        Updates the matrix cell token, creates reference cells in newly covered
        positions, and clears cells that fall outside the new range. */
    SC_DLLPUBLIC void resizeMatrixFormula(const ScAddress& rOrigin, SCCOL nNewCols, SCROW nNewRows);

    /** Return the ranges that resizes changed since the last call, and forget them. */
    ScRangeList popResizedRanges();

    /**
     * Return whether the state of at least one matrix formula has changed since
     * the last call, and reset it.
     */
    bool popStateChanged() { return std::exchange(mbStateChanged, false); }

    // Pending matrix resize tracking (expand, contract, or collapse-on-spill).
    void markPendingMatrixResize(const ScAddress& rPos) { maPendingMatrixResizes.insert(rPos); }
    bool hasPendingMatrixResizes() const { return !maPendingMatrixResizes.empty(); }
    void processPendingMatrixResizes();

    /**
     * Holds back the pending resizes for the lifetime of this object, then
     * drains the ones queued in the meantime when it goes out of scope.
     *
     * Use at every scope that iterates the cell store while Interpret() may
     * run on visited cells. Get one from makeResizeGuard().
     */
    class ResizeGuard
    {
        friend class MatrixFormulas;

        MatrixFormulas& mrMatrixFormulas;

        explicit ResizeGuard(MatrixFormulas& rMatrixFormulas)
            : mrMatrixFormulas(rMatrixFormulas)
        {
            ++mrMatrixFormulas.mnMatrixResizeGuard;
        }

    public:
        ~ResizeGuard()
        {
            --mrMatrixFormulas.mnMatrixResizeGuard;
            if (mrMatrixFormulas.hasPendingMatrixResizes()
                && !mrMatrixFormulas.isMatrixResizeGuarded())
                mrMatrixFormulas.processPendingMatrixResizes();
        }

        ResizeGuard(const ResizeGuard&) = delete;
        ResizeGuard& operator=(const ResizeGuard&) = delete;
    };

    /** Hold back the pending resizes until the returned guard is destroyed. */
    [[nodiscard]] ResizeGuard makeResizeGuard() { return ResizeGuard(*this); }

private:
    bool isMatrixResizeGuarded() const { return mnMatrixResizeGuard > 0; }
};

} // namespace sc

/* vim:set shiftwidth=4 softtabstop=4 expandtab: */
