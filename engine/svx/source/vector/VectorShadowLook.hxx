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
class SdrShadowAttribute;
}

namespace svx::vector
{
/// writes how a shadow looks as the node aName, the lengths in twips: color, offsetX and offsetY,
/// and where they are set transparence, blur, and the size as sizeX and sizeY (1 for the size of
/// the object) with the point it is scaled around as alignX and alignY, shares of the object's
/// width and height
void writeShadowLook(tools::JsonWriter& rWriter, std::string_view aName,
                     const drawinglayer::attribute::SdrShadowAttribute& rShadow);
}

/* vim:set shiftwidth=4 softtabstop=4 expandtab cinoptions=b1,g0,N-s cinkeys+=0=break: */
