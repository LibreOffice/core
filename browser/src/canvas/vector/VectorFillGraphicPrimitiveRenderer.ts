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
	/// Renders the image fill primitives with Canvas 2D drawing
	/// operations.
	export class VectorFillGraphicPrimitiveRenderer {
		private _bitmapLookup: BitmapLookup | undefined;

		constructor(bitmapLookup?: BitmapLookup) {
			this._bitmapLookup = bitmapLookup;
		}

		renderFillGraphic(
			context: CanvasRenderingContext2D,
			primitive: FillGraphicPrimitive,
		): void {
			const fill = primitive.fillGraphic;
			const matrix = primitive.matrix;
			if (!fill || !matrix || matrix.length < 6) return;

			const image = this._lookupImage(fill.checksum);
			if (!image) return;

			context.save();
			if (primitive.transparency)
				context.globalAlpha = 1 - primitive.transparency;
			context.transform(
				matrix[0],
				matrix[1],
				matrix[2],
				matrix[3],
				matrix[4],
				matrix[5],
			);
			this._drawFillGraphic(context, fill, image);
			context.restore();
		}

		renderPolyPolygonGraphic(
			context: CanvasRenderingContext2D,
			primitive: PolyPolygonGraphicPrimitive,
		): void {
			const fill = primitive.fillGraphic;
			const path = primitive.path;
			const area = primitive.bounds;
			if (!fill || !path || !area || area.length < 4) return;

			const image = this._lookupImage(fill.checksum);
			if (!image) return;

			const width = area[2] - area[0];
			const height = area[3] - area[1];
			if (!(width > 0 && height > 0)) return;

			context.save();
			if (primitive.transparency)
				context.globalAlpha = 1 - primitive.transparency;
			context.clip(new Path2D(path), 'evenodd');
			// The image sits in the unit square of the polygon's bounds.
			context.translate(area[0], area[1]);
			context.scale(width, height);
			this._drawFillGraphic(
				context,
				fill,
				image,
				primitive.definitionRange,
				area,
			);
			context.restore();
		}

		// Draw an image fill inside the unit square. A definition range
		// other than the area being filled moves the image so it keeps
		// the position and spacing it was given there.
		private _drawFillGraphic(
			context: CanvasRenderingContext2D,
			fill: FillGraphicAttribute,
			image: HTMLImageElement,
			definitionRange?: number[],
			area?: number[],
		): void {
			let range = fill.graphicRange ?? [0, 0, 1, 1];
			if (range.length < 4) return;

			if (definitionRange && area && definitionRange.length >= 4) {
				const definitionWidth = definitionRange[2] - definitionRange[0];
				const definitionHeight = definitionRange[3] - definitionRange[1];
				const areaWidth = area[2] - area[0];
				const areaHeight = area[3] - area[1];
				if (
					areaWidth > 0 &&
					areaHeight > 0 &&
					(definitionWidth !== areaWidth ||
						definitionHeight !== areaHeight ||
						definitionRange[0] !== area[0] ||
						definitionRange[1] !== area[1])
				) {
					const toArea = (
						value: number,
						definitionStart: number,
						definitionSize: number,
						areaStart: number,
						areaSize: number,
					): number =>
						(definitionStart + value * definitionSize - areaStart) / areaSize;
					range = [
						toArea(
							range[0],
							definitionRange[0],
							definitionWidth,
							area[0],
							areaWidth,
						),
						toArea(
							range[1],
							definitionRange[1],
							definitionHeight,
							area[1],
							areaHeight,
						),
						toArea(
							range[2],
							definitionRange[0],
							definitionWidth,
							area[0],
							areaWidth,
						),
						toArea(
							range[3],
							definitionRange[1],
							definitionHeight,
							area[1],
							areaHeight,
						),
					];
				}
			}

			const tileWidth = range[2] - range[0];
			const tileHeight = range[3] - range[1];
			if (!(tileWidth > 0 && tileHeight > 0)) return;

			if (!fill.tiling) {
				context.drawImage(image, range[0], range[1], tileWidth, tileHeight);
				return;
			}

			const pixels = VectorScratchCanvases.pixelsPerUnit(context);
			// A tile under a pixel shows nothing and there would be one
			// per pixel.
			if (tileWidth * pixels < 1 || tileHeight * pixels < 1) return;

			// without an offset of rows or columns the tiles are one repeating pattern, which
			// has no seams where tiles meet inside a pixel
			const pattern =
				!fill.offsetX && !fill.offsetY ?
					context.createPattern(image, 'repeat')
				:	null;
			if (pattern && image.naturalWidth > 0 && image.naturalHeight > 0) {
				pattern.setTransform({
					a: tileWidth / image.naturalWidth,
					b: 0,
					c: 0,
					d: tileHeight / image.naturalHeight,
					e: range[0],
					f: range[1],
				});
				context.fillStyle = pattern;
				context.fillRect(0, 0, 1, 1);
				return;
			}

			VectorScratchCanvases.iterateTiles(
				range,
				fill.offsetX ?? 0,
				fill.offsetY ?? 0,
				(x: number, y: number) => {
					context.drawImage(image, x, y, tileWidth, tileHeight);
				},
			);
		}

		/// True for a fill with a picture whose image is at hand, so the picture is drawn.
		drawsPicture(primitive: Primitive): boolean {
			if (
				primitive.type !== FillGraphicPrimitive.type &&
				primitive.type !== PolyPolygonGraphicPrimitive.type
			)
				return false;
			const fill = (primitive as FillGraphicPrimitive).fillGraphic;
			return !!fill && this._lookupImage(fill.checksum) !== null;
		}

		// Null until the image has arrived and decoded.
		private _lookupImage(checksum: number): HTMLImageElement | null {
			if (!this._bitmapLookup) return null;
			const image = this._bitmapLookup(checksum);
			if (!image || !image.complete) return null;
			return image;
		}
	}
}
