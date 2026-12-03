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
	/// Walk a JSON primitive tree and collect the checksum of every
	/// image-bearing primitive and the font id of every text portion, including
	/// those in the mask of a transparence.
	export class VectorResourceWalker {
		private _checksums: Set<number>;
		private _fontIds: Set<string>;

		constructor(checksums: Set<number>, fontIds: Set<string>) {
			this._checksums = checksums;
			this._fontIds = fontIds;
		}

		walkObjects(objects: SlideObject[]): void {
			for (const obj of objects) {
				if (obj.primitives) this.walkPrimitives(obj.primitives);
				if (obj.aids) this.walkPrimitives(obj.aids);
				if (obj.emptyEdit?.primitives)
					this.walkPrimitives(obj.emptyEdit.primitives);
				// a picture over a 3D object
				for (const primitive of obj.primitives3D ?? []) {
					const checksum = primitive.fill?.fillGraphic?.checksum;
					if (typeof checksum === 'number') this._checksums.add(checksum);
				}
			}
		}

		walkPrimitives(primitives: Primitive[]): void {
			for (const p of primitives) this._walkPrimitive(p);
		}

		private _walkPrimitive(primitive: Primitive): void {
			if (GraphicResource.is(primitive))
				this._checksums.add(primitive.checksum);
			// An image fill names its image a level down.
			const fillGraphic = (primitive as FillGraphicPrimitive).fillGraphic;
			if (fillGraphic && typeof fillGraphic.checksum === 'number')
				this._checksums.add(fillGraphic.checksum);
			const fontId = (primitive as TextSimplePortionPrimitive).fontId;
			if (typeof fontId === 'string') this._fontIds.add(fontId);
			// A mask is a subtree, a uniform transparency a number.
			const transparence = (primitive as TransparencePrimitive).transparence;
			if (Array.isArray(transparence)) this.walkPrimitives(transparence);
			if (primitive.children) this.walkPrimitives(primitive.children);
			// A strikeout with a character is text, among the decorations.
			const decorated = primitive as TextDecoratedPortionPrimitive;
			if (decorated.decorations) this.walkPrimitives(decorated.decorations);
			if (decorated.decorationsInTextColor)
				this.walkPrimitives(decorated.decorationsInTextColor);
		}
	}
}
