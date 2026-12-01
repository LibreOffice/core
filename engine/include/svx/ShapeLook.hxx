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

#include <osl/module.h>
#include <rtl/string.hxx>
#include <rtl/ustring.hxx>
#include <svx/svxdllapi.h>

#include <optional>
#include <string_view>
#include <utility>

class SfxStyleSheet;

/// Helpers for the shape previews that the browser shows while a shape is dragged out.
namespace svx::vector
{
/// The slot and the shape type that a shapes panel command such as
/// FlowChartShapes.flowchart-process names, or none for other commands.
SVXCORE_DLLPUBLIC std::optional<std::pair<sal_uInt16, OUString>>
customShapeOf(std::u16string_view aCommand);

/** The key of the attributes that new shapes take from pStyle, and of the build time of the
    files that create and draw shapes. The browser stores the shape previews under it, so a
    changed style or a new build makes it ask for them again. pMaker can be any function of
    the application's own code, such as Calc's. Only its address is used, to find the file that
    the code is compiled into.
 */
SVXCORE_DLLPUBLIC OString shapeStyleKeyOf(SfxStyleSheet* pStyle, oslGenericFunction pMaker);
}

/* vim:set shiftwidth=4 softtabstop=4 expandtab cinoptions=b1,g0,N-s cinkeys+=0=break: */
