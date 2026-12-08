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
	/// One bitmap delivered by the engine. The checksum matches the
	/// value carried by bitmap primitives in the primitive tree. The image
	/// comes either as data, a base64 data URL, or as bytes, the image file
	/// itself, of the type mime. The type is a native MIME type (image/png,
	/// image/jpeg, image/svg+xml, image/gif or image/webp). When there is
	/// no image, error carries a token naming why: 'notfound' when the
	/// engine has no graphic for the checksum, 'conversionfailed' when the
	/// graphic could not be encoded to an image format.
	export interface VectorRenderingGraphicsResponse {
		checksum: number;
		/// The key of the scene of a picture of a 3D scene, which comes without a checksum.
		picture?: number;
		/// The size of the picture of a scene, in pixels.
		width?: number;
		height?: number;
		/// Where the picture of a scene lies, as left, top, right and bottom in the unit square
		/// over the area the scene's own picture covers.
		place?: number[];
		/// The milliseconds the engine took to draw the picture of a scene, 0 for one it had
		/// drawn before or scaled from one drawn before.
		ms?: number;
		/// Whether the picture of a scene was drawn below the full quality, without antialiasing
		/// or smaller, to come within the time its quality gave.
		reduced?: boolean;
		data?: string;
		mime?: string;
		bytes?: Uint8Array;
		error?: string;
	}
}
