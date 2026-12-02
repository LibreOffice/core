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

#include <svx/VectorObjectContent.hxx>

class E3dObject;

namespace tools
{
class JsonWriter;
}

namespace drawinglayer
{
class Primitive2dJsonProcessor;
}

namespace drawinglayer::primitive2d
{
class ScenePrimitive2D;
}

namespace svx::vector
{
/// Fills in the 3D part of what a 3D object or scene says about itself: the camera, the look and
/// the lights of the outermost scene, the 3D mapping and the 3D primitive of what is inside it.
void describeIn3D(const E3dObject& rObject, ObjectContent& rContent);

/// Writes the 3D part of the content into the open entry, nothing where it has none. The fills of
/// the 3D objects go in the form rProcessor writes the fills of 2D primitives in.
void writeIn3D(tools::JsonWriter& rWriter, drawinglayer::Primitive2dJsonProcessor& rProcessor,
               const ObjectContent& rContent);

/// Writes a 3D scene seen inside another object into the open node of its primitive: the camera,
/// the look and the lights as "scene3D", its placement scaled by fScaleFactor, and its 3D
/// primitives as "primitives3D", each with "toScene", the way into the scene of the 3D objects
/// and scenes it lies in, where that is no identity.
void writeScenePrimitive(tools::JsonWriter& rWriter,
                         drawinglayer::Primitive2dJsonProcessor& rProcessor,
                         const drawinglayer::primitive2d::ScenePrimitive2D& rScene,
                         double fScaleFactor);
}

/* vim:set shiftwidth=4 softtabstop=4 expandtab cinoptions=b1,g0,N-s cinkeys+=0=break: */
