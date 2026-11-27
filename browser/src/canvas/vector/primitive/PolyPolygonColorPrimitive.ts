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
	/// Filled polygon (or compound polygon) in a single solid color.
	export interface PolyPolygonColorPrimitive extends Primitive {
		type: typeof PolyPolygonColorPrimitive.type;
		color: string;
		path: string;
		/// The rule that decides what is inside the path; absent means 'evenodd'.
		fillRule?: CanvasFillRule;
		bounds?: [number, number, number, number]; // [minX, minY, maxX, maxY] in twips
	}

	export namespace PolyPolygonColorPrimitive {
		export const type = 'polyPolygonColor';
		/// Draws the object itself, not its text.
		export const isObjectDrawing = true;
	}
}
