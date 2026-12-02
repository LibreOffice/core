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
		A gradient over a 3D object as the shader takes it: the way from a point of the texture
		back into the unit space of the gradient, where its style gives the place t from 0 to 1
		along the colours, and the colour stops. As the engine's GeoTexSvxGradient* textures
		work it out (basegfx gradienttools).
	*/
	export interface Scene3DGradientLook {
		/// 0 linear, 1 axial, 2 radial, 3 elliptical, 4 square, 5 rectangular
		style: number;
		/// a point of the texture into the unit space of the gradient
		back: Matrix2D;
		/// the width of the gradient's area against its height
		aspect: number;
		/// the flat bands asked for, 0 for a smooth gradient
		steps: number;
		offsets: number[];
		/// red, green and blue from 0 to 1 per stop
		colors: number[];
	}

	/*
		A hatch over a 3D object as the shader takes it: per set of lines the row that gives a
		point of the texture a value whose whole numbers are the lines, as the engine's
		GeoTexSvxMultiHatch lays them.
	*/
	export interface Scene3DHatchLook {
		/// three numbers per set: the value is rows[0] * x + rows[1] * y + rows[2]
		rows: number[];
		color: number[];
		fillBackground: boolean;
	}

	/// A picture over a 3D object as the shader takes it, as the engine's GeoTexSvxBitmapEx and
	/// GeoTexSvxBitmapExTiled lay it.
	export interface Scene3DPictureLook {
		checksum: number;
		/// left, top, width and height of one image in the space of the texture
		range: number[];
		tiled: boolean;
		/// the share of an image every other row moves across, or every other column down;
		/// at most one of them is not 0
		offsetX: number;
		offsetY: number;
	}

	export class Scene3DTexture {
		private static readonly styles = [
			'linear',
			'axial',
			'radial',
			'elliptical',
			'square',
			'rect',
		];

		/// The colour of the document, "#rrggbb", as red, green and blue from 0 to 1.
		static rgb(color: string | undefined): number[] {
			const value = parseInt((color ?? '#000000').slice(1), 16);
			return [
				((value >> 16) & 255) / 255,
				((value >> 8) & 255) / 255,
				(value & 255) / 255,
			];
		}

		/*
			The gradient laid over a texture of that size, from 0, 0 to the size, as the
			engine's create*ODFGradientInfo make it: the area widened so the turned gradient
			covers it, the border, the turn about the middle and the offsets of the round
			styles. A gradient of one colour has a single stop.
		*/
		static gradientOf(
			gradient: GradientAttribute,
			size: number[],
		): Scene3DGradientLook | null {
			const style = Scene3DTexture.styles.indexOf(gradient.style ?? 'linear');
			const stops = gradient.colorStops ?? [];
			if (!stops.length) return null;
			const offsets = stops.map((stop: GradientColorStop) => stop.offset);
			const colors = stops.flatMap((stop: GradientColorStop) =>
				Scene3DTexture.rgb(stop.color),
			);
			const single = stops.every(
				(stop: GradientColorStop) => stop.color === stops[0].color,
			);
			const look = (back: Matrix2D, aspect: number): Scene3DGradientLook => ({
				style: Math.max(0, style),
				back: back,
				aspect: aspect,
				steps: gradient.steps ?? 0,
				offsets: single ? [0] : offsets,
				colors: single ? colors.slice(0, 3) : colors,
			});

			const width = size[0];
			const height = size[1];
			const border = gradient.border ?? 0;
			const angle = -(((gradient.angle ?? 0) * Math.PI) / 180);
			const offsetX = gradient.offsetX ?? 0.5;
			const offsetY = gradient.offsetY ?? 0.5;
			const nearZero = (value: number): boolean => Math.abs(value) <= 1e-9;
			const widened = (
				targetX: number,
				targetY: number,
				targetWidth: number,
				targetHeight: number,
			): number[] => {
				if (nearZero(angle))
					return [targetX, targetY, targetWidth, targetHeight];
				const cos = Math.abs(Math.cos(angle));
				const sin = Math.abs(Math.sin(angle));
				const newWidth = targetWidth * cos + targetHeight * sin;
				const newHeight = targetHeight * cos + targetWidth * sin;
				return [
					targetX - (newWidth - targetWidth) / 2,
					targetY - (newHeight - targetHeight) / 2,
					newWidth,
					newHeight,
				];
			};
			const finish = (
				inner: Matrix2D,
				area: number[],
				turn: boolean,
				shift: boolean,
			): Scene3DGradientLook | null => {
				let [x, y] = area;
				const [, , areaWidth, areaHeight] = area;
				let transform = inner.scale(areaWidth, areaHeight);
				if (turn && !nearZero(angle))
					transform = transform.rotateAround(
						areaWidth / 2,
						areaHeight / 2,
						angle,
					);
				if (shift) {
					x += (offsetX - 0.5) * width;
					y += (offsetY - 0.5) * height;
				}
				transform = transform.translate(x, y);
				const back = transform.invert();
				if (!back) return null;
				return look(back, areaHeight === 0 ? 1 : areaWidth / areaHeight);
			};

			if (style <= 1) {
				// linear and axial: the colours run down the y axis of the unit square
				const area = widened(0, 0, width, height);
				let inner = Matrix2D.IDENTITY;
				if (style === 1)
					inner = inner.scale(1, (1 - border) * 0.5).translate(0, 0.5);
				else if (Math.abs(border) > 1e-12)
					inner = inner.scale(1, 1 - border).translate(0, border);
				const result = finish(inner, area, true, false);
				if (result && nearZero(area[3])) result.aspect = 1;
				return result;
			}

			const half = (1 - border) * 0.5;
			const inner = Matrix2D.IDENTITY.scale(half, half).translate(0.5, 0.5);
			if (style <= 3) {
				// radial and elliptical round the middle, from -1 to 1
				let area: number[];
				if (style === 2) {
					const diagonal = Math.hypot(width, height);
					area = [
						-(diagonal - width) / 2,
						-(diagonal - height) / 2,
						diagonal,
						diagonal,
					];
				} else
					area = [
						-((Math.SQRT2 - 1) / 2) * width,
						-((Math.SQRT2 - 1) / 2) * height,
						Math.SQRT2 * width,
						Math.SQRT2 * height,
					];
				return finish(inner, area, style === 3, true);
			}

			// square and rectangular
			let area = [0, 0, width, height];
			if (style === 4) {
				const side = Math.max(width, height);
				area = [-(side - width) / 2, -(side - height) / 2, side, side];
			}
			area = widened(area[0], area[1], area[2], area[3]);
			return finish(inner, area, true, true);
		}

		/// The hatch laid over a texture of that size, as GeoTexSvxHatch lays each set of lines:
		/// the second set at a right angle to the first, the third at half of it.
		static hatchOf(hatch: HatchAttribute, size: number[]): Scene3DHatchLook {
			// the hatch comes with its distance in twips, the texture is in hundredths of a
			// millimetre
			const distance = (hatch.distance ?? 0) / Scene3D.twipsPerUnit;
			const angles = [hatch.angle ?? 0];
			if (hatch.style === 'double' || hatch.style === 'triple')
				angles.push(angles[0] + Math.PI / 2);
			if (hatch.style === 'triple') angles.push(angles[0] + Math.PI / 4);

			const rows: number[] = [];
			for (const angleOfTheSet of angles) {
				const angle = -angleOfTheSet;
				let x = 0;
				let y = 0;
				let width = size[0];
				let height = size[1];
				if (angle !== 0) {
					const cos = Math.abs(Math.cos(angle));
					const sin = Math.abs(Math.sin(angle));
					const newWidth = width * cos + height * sin;
					const newHeight = height * cos + width * sin;
					x -= (newWidth - width) / 2;
					y -= (newHeight - height) / 2;
					width = newWidth;
					height = newHeight;
				}
				let transform = Matrix2D.IDENTITY.scale(width, height);
				if (angle !== 0)
					transform = transform.rotateAround(width / 2, height / 2, angle);
				transform = transform.translate(x, y);
				const back = transform.invert();
				// lines lie a distance apart down the unit square, so many of them over it
				const lines = distance ? height / distance : 10;
				if (!back) continue;
				rows.push(back.b * lines, back.d * lines, back.f * lines);
			}
			return {
				rows: rows,
				color: Scene3DTexture.rgb(hatch.color),
				fillBackground: hatch.fillBackground === true,
			};
		}

		/// The picture laid over a texture of that size: its range, given over the unit square,
		/// in the space of the texture.
		static pictureOf(
			fill: FillGraphicAttribute,
			size: number[],
		): Scene3DPictureLook {
			const range = fill.graphicRange ?? [0, 0, 1, 1];
			const offsetX = Math.min(1, Math.max(0, fill.offsetX ?? 0));
			const offsetY = Math.min(1, Math.max(0, fill.offsetY ?? 0));
			const useOffsetX = Math.abs(offsetX) > 1e-9;
			return {
				checksum: fill.checksum,
				range: [
					range[0] * size[0],
					range[1] * size[1],
					Math.max(1, (range[2] - range[0]) * size[0]),
					Math.max(1, (range[3] - range[1]) * size[1]),
				],
				tiled: fill.tiling === true,
				offsetX: useOffsetX ? offsetX : 0,
				offsetY: useOffsetX ? 0 : offsetY,
			};
		}
	}
}
