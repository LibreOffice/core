/* -*- js-indent-level: 8; fill-column: 100 -*- */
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
	/*
		How a shadow looks as the engine sends it, lengths in twips. The size is 1 for the size
		of the object, and the point a smaller or larger shadow is scaled around is given as
		shares of the object's width and height; both are absent for a shadow of the object's
		size.
	*/
	export interface ShadowLookValues {
		color?: string;
		offsetX?: number;
		offsetY?: number;
		/// 0 opaque to 1 clear
		transparence?: number;
		blur?: number;
		sizeX?: number;
		sizeY?: number;
		alignX?: number;
		alignY?: number;
	}

	/// The look of a shadow with every value set.
	export class ShadowLook {
		readonly color: string;
		readonly offsetX: number;
		readonly offsetY: number;
		readonly transparence: number;
		readonly blur: number;
		readonly sizeX: number;
		readonly sizeY: number;
		readonly alignX: number;
		readonly alignY: number;

		constructor(values: ShadowLookValues) {
			this.color = values.color ?? '#808080';
			this.offsetX = values.offsetX ?? 0;
			this.offsetY = values.offsetY ?? 0;
			this.transparence = values.transparence ?? 0;
			this.blur = values.blur ?? 0;
			this.sizeX = values.sizeX ?? 1;
			this.sizeY = values.sizeY ?? 1;
			this.alignX = values.alignX ?? 0;
			this.alignY = values.alignY ?? 0;
		}

		/*
			The mapping from the object to its shadow, as createEmbeddedShadowPrimitive makes it
			from the object's size and position: scaled by the size around the aligned point of
			the object, then moved by the offset.
		*/
		matrixFor(width: number, height: number, x: number, y: number): Matrix2D {
			let matrix = Matrix2D.IDENTITY;
			if (this.sizeX !== 1 || this.sizeY !== 1) {
				const aroundX = x + this.alignX * width;
				const aroundY = y + this.alignY * height;
				matrix = new Matrix2D(1, 0, 0, 1, -aroundX, -aroundY)
					.scale(this.sizeX, this.sizeY)
					.translate(aroundX, aroundY);
			}
			return matrix.translate(this.offsetX, this.offsetY);
		}
	}
}
