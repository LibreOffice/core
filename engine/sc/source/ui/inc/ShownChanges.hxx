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

#include <address.hxx>
#include <chgtrack.hxx>
#include <tools/color.hxx>

#include <functional>

class ScDocument;

namespace sc
{
/// A tracked change as the view shows it on one sheet.
struct ShownChange
{
    const ScChangeAction& mrAction;
    /// The cells the mark goes around. A deleted row or column shows as the one row or column at
    /// which the cells were removed.
    ScRange maRange;
    /// The cells are those a move took its content from. A move shows twice: at the cells it moved
    /// the content to, and at the cells it took the content from.
    bool mbMoveSource;
    /// The color of the type of the change, or the color of its author when the type has none.
    Color maColor;
};

/** Call rShow for each tracked change that the change view settings of the document show on the
    sheet nTab and that touches rArea, in the order the changes were made. Nothing is called when
    the settings hide the changes. */
void forEachShownChange(ScDocument& rDocument, SCTAB nTab, const ScRange& rArea,
                        const std::function<void(const ShownChange&)>& rShow);
}

/* vim:set shiftwidth=4 softtabstop=4 expandtab cinoptions=b1,g0,N-s cinkeys+=0=break: */
