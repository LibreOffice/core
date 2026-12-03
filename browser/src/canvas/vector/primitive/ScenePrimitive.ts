/* -*- js-indent-level: 8 -*- */
/*
 * Copyright the Collabora Office contributors.
 *
 * SPDX-License-Identifier: MPL-2.0
 *
 * This Source Code Form is subject to the terms of the Mozilla Public
 * License, v. 2.0. If a copy of the MPL was not distributed with this
 * file, You can obtain one at http://mozilla.org/MPL/2.0/.
 */

namespace cool {
	/// A 3D scene inside the drawing of an object, as a custom shape with an extrusion or a
	/// chart has it. The children are the 2D shadow of its 3D objects, then the picture the
	/// engine rendered of it. Where the scene is no 3D scene object of its own, it also carries
	/// what it is seen through and its 3D objects, each with its mapping into the scene.
	export interface ScenePrimitive extends Primitive {
		type: typeof ScenePrimitive.type;
		/// The key a picture of the scene at another size is asked for by. It changes with the
		/// scene.
		picture?: number;
		/// Where the scene comes without a picture, where one would lie: the unit square goes
		/// there, in twips, as a, b, c, d, e and f of an affine transform.
		pictureArea?: number[];
		scene3D?: Scene3DView;
		primitives3D?: Primitive3D[];
	}

	export namespace ScenePrimitive {
		export const type = 'drawinglayer:30';
	}
}
