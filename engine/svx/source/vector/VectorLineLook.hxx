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

#include <string_view>

namespace tools
{
class JsonWriter;
}

namespace drawinglayer::attribute
{
class SdrLineAttribute;
class SdrLineStartEndAttribute;
}

namespace svx::vector
{
/// the line an object has that sets nothing of its own: the defaults of the drawing layer's
/// item pool
const drawinglayer::attribute::SdrLineAttribute& defaultLineLook();

/// writes how a line looks as the node aName, only what differs from defaultLineLook(), the
/// lengths in twips: color, width, transparence, linejoin, linecap and the dashes as stroke.
/// Where pLineStartEnd is given, an active line start or end is written as lineStart or lineEnd:
/// its polygons scaled and docked at the origin as path, its width, and the length of the line
/// it consumes
void writeLineLook(tools::JsonWriter& rWriter, std::string_view aName,
                   const drawinglayer::attribute::SdrLineAttribute& rLine,
                   const drawinglayer::attribute::SdrLineStartEndAttribute* pLineStartEnd
                   = nullptr);

/// writes defaultLineLook() whole as the node "lineLookDefaults", the same way
void writeLineLookDefaults(tools::JsonWriter& rWriter);
}

/* vim:set shiftwidth=4 softtabstop=4 expandtab cinoptions=b1,g0,N-s cinkeys+=0=break: */
