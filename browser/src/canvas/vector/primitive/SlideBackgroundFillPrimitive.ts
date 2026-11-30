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
	/// A shape filled with the slide background: what shows under its outline is the background
	/// fill of the page, the one of its master page where the page has none of its own, lying
	/// where it lies on the page. The children are that fill as the engine cut it for the shape
	/// where it stood.
	export interface SlideBackgroundFillPrimitive extends Primitive {
		type: typeof SlideBackgroundFillPrimitive.type;
		/// The outline of the shape, an SVG path in the twips of the part.
		path: string;
	}

	export namespace SlideBackgroundFillPrimitive {
		export const type = 'slideBackgroundFill';
		/// Draws the object itself, not its text.
		export const isObjectDrawing = true;
	}
}
