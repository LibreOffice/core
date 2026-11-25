/* -*- Mode: C++; tab-width: 4; indent-tabs-mode: nil; c-basic-offset: 4 -*- */
/*
 * This file is part of the Collabora Office project.
 *
 * This Source Code Form is subject to the terms of the Mozilla Public
 * License, v. 2.0. If a copy of the MPL was not distributed with this
 * file, You can obtain one at http://mozilla.org/MPL/2.0/.
 */

#pragma once

#include <set>
#include <svx/svxdllapi.h>
#include <docmodel/theme/ColorSet.hxx>
#include <svx/svdobj.hxx>
#include <svx/svdview.hxx>
#include <svl/undo.hxx>

class SfxViewShell;

namespace svx
{
namespace theme
{
SVXCORE_DLLPUBLIC void updateSdrObject(model::ColorSet const& rColorSet, SdrObject* pObject,
                                       SdrView* pView, SfxUndoManager* pUndoManager = nullptr);

/// Sends to the COKit the color palettes: the theme colors, the document colors, the
/// palettes installed in the palette directories and the names of the Standard colors.
///
/// pView is a view that joins: it gets everything, and the other views of the document get
/// the theme and document colors. Without pView, every view gets everything.
SVXCORE_DLLPUBLIC void notifyKit(std::shared_ptr<model::ColorSet> const& pColorSet,
                                 const std::set<Color>& rDocumentColors,
                                 const SfxViewShell* pView = nullptr);
}

} // end svx namespace

/* vim:set shiftwidth=4 softtabstop=4 expandtab: */
