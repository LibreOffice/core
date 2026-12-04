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

/*
 * ScenePictures - pictures of 3D scenes the engine draws at the size the view needs, for scenes
 * the client does not draw itself. A scene is named by the key its node carries, which changes
 * with the scene. Sizes go in steps of a square root of two of the longer side in pixels, the
 * same for every view at one zoom, so a small zoom step asks for nothing new.
 *
 * Up to the pixels the engine draws a 3D picture with, a scene comes as one picture. Deeper in,
 * it comes in tiles on a grid over the scene, and only the tiles over the visible part are asked
 * for, then a ring around them, so a small move finds its tiles there. The sharpest whole picture
 * lies under the tiles until they come.
 *
 * A picture that would take longer to come than a target comes smaller first, by as many steps
 * as it takes, and sharp once it is there and nothing else waits. What a pixel takes is measured
 * on the answers: the engine says how long it drew, the rest is the line, less the time even the
 * smallest answer takes, which no smaller picture saves.
 *
 * The pictures are kept here and not with the images of the content: one view at one zoom
 * needs them, so they go once the bytes of all of them grow over a budget, the one drawn least
 * lately first.
 */

namespace cool {
	/// a picture of a scene and where it lies, as left, top, right and bottom in the unit square
	/// over the area the engine's own picture of the scene covers
	export interface ScenePiece {
		image: HTMLImageElement;
		place: number[];
		/// true for a picture of the whole scene, false for a tile
		whole: boolean;
	}

	/// a piece of a scene as kept, with what it takes and when it was drawn last
	interface KeptPiece extends ScenePiece {
		key: number;
		bytes: number;
		used: number;
	}

	/// the pieces of a scene at one step, and whether all of them are there
	interface PiecesAtAStep {
		pieces: ScenePiece[];
		complete: boolean;
	}

	/// a piece asked for: when, and its pixels
	interface AskedPiece {
		at: number;
		pixels: number;
	}

	/// the mapping of an affine transform, as a canvas gives it
	export interface AffineMapping {
		a: number;
		b: number;
		c: number;
		d: number;
		e: number;
		f: number;
	}

	/// how sharp the engine draws pictures of 3D scenes at most, as a full answer gives it
	export interface ScenePictureLimits {
		/// the pixels of one picture, the engine shrinks a bigger one
		mostPixels?: number;
		/// the zoom in percent beyond which no sharper picture is drawn
		mostZoom?: number;
	}

	/// where the engine's own picture of a scene is drawn
	export interface SceneOnTheDevice {
		/// maps the unit square over the area of the picture onto the device
		toDevice: AffineMapping;
		deviceWidth: number;
		deviceHeight: number;
		/// the pixels of the picture
		fallbackWidth: number;
		fallbackHeight: number;
		/// the size of the area of the picture, in twips
		twipsWidth: number;
		twipsHeight: number;
		/// the device pixels of one CSS pixel
		pixelRatio: number;
	}

	export class ScenePictures {
		/// the bytes the decoded pictures take at most together, four for each pixel
		private static readonly budget = 64 * 1024 * 1024;
		/// the twips of one CSS pixel at a zoom of 100%
		private static readonly twipsPerPixel = 15;
		/// the side of a tile, in pixels, where the engine draws that many
		private static readonly tileSide = 512;
		/// how long a request waits for its answer, in milliseconds; after that it is asked again
		private static readonly requestTimeout = 10000;
		/// the time in milliseconds the pixels of a picture may take to come; a picture that
		/// takes longer comes smaller first
		private static readonly target = 300;
		/// the most steps a picture comes smaller by, a quarter of its sides
		private static readonly mostReduction = 4;
		/// the fewest pixels of an answer that is measured: in a smaller one the time is all
		/// the round trip
		private static readonly fewestMeasured = 16384;

		/// the pieces by name
		private readonly _pieces = new Map<string, KeptPiece>();
		/// the pieces asked for, by name
		private readonly _asked = new Map<string, AskedPiece>();
		/// for each key the names of its pieces asked for, in the order the answers come in
		private readonly _waiting = new Map<number, string[]>();
		/// the keys the engine holds no scene for
		private readonly _unknown = new Set<number>();
		private _uses = 0;
		private _bytes = 0;
		/// the most pixels of one picture, and the zoom in percent beyond which none gets sharper
		private _mostPixels = 562500;
		private _mostZoom = 400;
		/// the milliseconds one pixel of a new picture takes, to draw and on the line, an average
		/// over the answers; 0 until an answer was measured
		private _drawPerPixel = 0;
		private _linePerPixel = 0;
		/// the fewest milliseconds an answer took on the line, which no smaller picture saves
		private _roundTrip = Infinity;
		/// when the last answer came
		private _lastAnswer = 0;

		constructor(
			private readonly _send: (message: string) => void,
			private readonly _loaded: () => void,
		) {}

		/// Take the limits a full answer gives, where it gives them.
		takeLimits(limits: ScenePictureLimits | undefined): void {
			if (limits?.mostPixels && limits.mostPixels > 0)
				this._mostPixels = limits.mostPixels;
			if (limits?.mostZoom && limits.mostZoom > 0)
				this._mostZoom = limits.mostZoom;
		}

		/*
			The pieces of the scene of key to draw over the area of the engine's own picture of
			it, drawn as where says. Nothing where that picture is sharp enough. Pieces not there
			yet are asked for, and the sharpest whole picture there is stands in meanwhile.
		*/
		piecesFor(key: number, where: SceneOnTheDevice): ScenePiece[] {
			const {
				toDevice,
				fallbackWidth,
				fallbackHeight,
				twipsWidth,
				twipsHeight,
			} = where;
			if (this._unknown.has(key) || !(twipsWidth > 0 && twipsHeight > 0))
				return [];
			// the longer side as the view draws it, held to the zoom limit, beyond which the
			// pictures of that zoom are drawn enlarged
			const deviceAtTheLimit =
				((this._mostZoom / 100) * where.pixelRatio) /
				ScenePictures.twipsPerPixel;
			const longest = Math.min(
				Math.max(
					Math.hypot(toDevice.a, toDevice.b),
					Math.hypot(toDevice.c, toDevice.d),
				),
				Math.max(twipsWidth, twipsHeight) * deviceAtTheLimit,
			);
			if (!(longest > 0)) return [];
			// the engine's picture serves from a little more than its pixels down to the next step
			// below them; drawn smaller, its thin lines fade, so a smaller picture is asked for
			const needed = longest / Math.max(fallbackWidth, fallbackHeight);
			if (needed > Math.SQRT1_2 && needed <= 1.1) return [];

			const step = Math.ceil(2 * Math.log2(longest));
			const reduction = this._reduction(step, where);
			const sharp = this._piecesAt(key, where, step, !reduction);
			if (!reduction || sharp.complete) return sharp.pieces;

			// the smaller pictures lie under what came of the sharp ones, which are asked for once
			// the smaller ones are there and nothing else waits
			const reduced = this._piecesAt(key, where, step - reduction, true);
			if (reduced.complete && !this._asked.size)
				this._piecesAt(key, where, step, true);
			return [...reduced.pieces, ...sharp.pieces];
		}

		/*
			The sizes go in steps of a square root of two of the longer side in pixels, and the
			shorter side follows the scene's own proportions, so every view at the same zoom asks
			for the very same pictures, which the engine then draws once for all.
		*/
		private static sizeOf(step: number, where: SceneOnTheDevice): number[] {
			const side = Math.pow(Math.SQRT2, step);
			return where.twipsWidth >= where.twipsHeight ?
					[side, (side * where.twipsHeight) / where.twipsWidth]
				:	[(side * where.twipsWidth) / where.twipsHeight, side];
		}

		/// the step of the whole picture at step: the step itself, or the sharpest one under the
		/// pixels of one picture
		private _wholeStepOf(step: number, where: SceneOnTheDevice): number {
			let wholeStep = step;
			while (wholeStep > 0) {
				const [width, height] = ScenePictures.sizeOf(wholeStep, where);
				if (width * height <= this._mostPixels) break;
				--wholeStep;
			}
			return wholeStep;
		}

		/// the pixels the pictures of step take that the view shows: the whole one, and the tiles
		/// over the visible part where it has tiles
		private _pixelsAt(step: number, where: SceneOnTheDevice): number {
			const wholeStep = this._wholeStepOf(step, where);
			const [wholeWidth, wholeHeight] = ScenePictures.sizeOf(wholeStep, where);
			let pixels = wholeWidth * wholeHeight;
			if (step > wholeStep) {
				const seen = ScenePictures.visiblePart(
					where.toDevice,
					where.deviceWidth,
					where.deviceHeight,
				);
				const [width, height] = ScenePictures.sizeOf(step, where);
				if (seen)
					pixels += width * height * (seen[2] - seen[0]) * (seen[3] - seen[1]);
			}
			return pixels;
		}

		/// How many steps smaller the pictures of step come first: none while they come within the
		/// target, and never as small as the engine's own picture, which is there already.
		private _reduction(step: number, where: SceneOnTheDevice): number {
			const perPixel = this._drawPerPixel + this._linePerPixel;
			if (!(perPixel > 0)) return 0;
			const ownSide = Math.max(where.fallbackWidth, where.fallbackHeight);
			let reduction = 0;
			while (
				reduction < ScenePictures.mostReduction &&
				perPixel * this._pixelsAt(step - reduction, where) >
					ScenePictures.target &&
				Math.max(...ScenePictures.sizeOf(step - reduction - 1, where)) >
					ownSide * 1.1
			)
				++reduction;
			return reduction;
		}

		/// The pieces of the scene of key at step that the view shows, asked for where ask is set
		/// and they are not there.
		private _piecesAt(
			key: number,
			where: SceneOnTheDevice,
			step: number,
			ask: boolean,
		): PiecesAtAStep {
			const { toDevice } = where;
			const wholeStep = this._wholeStepOf(step, where);
			const pieces: ScenePiece[] = [];
			const [wholeWidth, wholeHeight] = ScenePictures.sizeOf(wholeStep, where);
			const named = this._piece(
				key,
				'w:' + key + ':' + wholeStep,
				[0, 0, 1, 1],
				wholeWidth,
				wholeHeight,
				ask,
			);
			const whole = named ?? this._sharpestWhole(key);
			if (whole) pieces.push(whole);
			if (step <= wholeStep) return { pieces, complete: !!named };

			// the tiles over the visible part, then a ring around them
			const [sceneWidth, sceneHeight] = ScenePictures.sizeOf(step, where);
			const tileSide = Math.min(
				ScenePictures.tileSide,
				Math.floor(Math.sqrt(this._mostPixels)),
			);
			const columns = Math.ceil(sceneWidth / tileSide);
			const rows = Math.ceil(sceneHeight / tileSide);
			const seen = ScenePictures.visiblePart(
				toDevice,
				where.deviceWidth,
				where.deviceHeight,
			);
			if (!seen) return { pieces, complete: !!named };
			const first = [Math.floor(seen[0] * columns), Math.floor(seen[1] * rows)];
			const last = [
				Math.min(columns, Math.ceil(seen[2] * columns)) - 1,
				Math.min(rows, Math.ceil(seen[3] * rows)) - 1,
			];
			const tile = (column: number, row: number): ScenePiece | undefined => {
				const part = [
					column / columns,
					row / rows,
					Math.min(1, (column + 1) / columns),
					Math.min(1, (row + 1) / rows),
				];
				return this._piece(
					key,
					't:' + key + ':' + step + ':' + column + ':' + row,
					part,
					(part[2] - part[0]) * sceneWidth,
					(part[3] - part[1]) * sceneHeight,
					ask,
				);
			};
			let allThere = true;
			for (let row = first[1]; row <= last[1]; ++row)
				for (let column = first[0]; column <= last[0]; ++column) {
					const piece = tile(column, row);
					if (piece) pieces.push(piece);
					else allThere = false;
				}
			if (allThere && ask)
				for (let row = first[1] - 1; row <= last[1] + 1; ++row)
					for (let column = first[0] - 1; column <= last[0] + 1; ++column) {
						const inside =
							row >= first[1] &&
							row <= last[1] &&
							column >= first[0] &&
							column <= last[0];
						if (
							!inside &&
							row >= 0 &&
							row < rows &&
							column >= 0 &&
							column < columns
						)
							tile(column, row);
					}
			return { pieces, complete: !!named && allThere };
		}

		/// Keep the picture of an answer, or note that the engine holds no scene for its key.
		handle(values: VectorRenderingGraphicsResponse): void {
			const key = values.picture;
			if (key === undefined) return;
			const name = this._waiting.get(key)?.shift();
			if (!name) return;
			const asked = this._asked.get(name);
			this._asked.delete(name);
			if (asked && values.bytes) this._measure(asked, values);

			// a scene the engine does not hold, or cannot draw, keeps the picture it came with
			if (!values.bytes) {
				this._unknown.add(key);
				return;
			}
			const place = values.place?.length === 4 ? values.place : [0, 0, 1, 1];
			// the bytes are read into a data: URL, the kind of URL the editor page takes images from
			const reader = new FileReader();
			reader.onload = () => {
				const image = new Image();
				image.onload = () => {
					this._keep(name, key, image, place);
					this._loaded();
				};
				image.src = reader.result as string;
			};
			reader.readAsDataURL(new Blob([values.bytes], { type: values.mime }));
		}

		/*
			Takes the time of an answer into the averages. Answers come in the order asked, so an
			answer took the time since the one before it came, or since it was asked where that
			is later. The engine says how long it drew; an answer it had drawn before says
			nothing about drawing.
		*/
		private _measure(
			asked: AskedPiece,
			values: VectorRenderingGraphicsResponse,
		): void {
			const now = performance.now();
			const took = now - Math.max(asked.at, this._lastAnswer);
			this._lastAnswer = now;
			const pixels =
				values.width && values.height ?
					values.width * values.height
				:	asked.pixels;
			const drawn = values.ms ?? 0;
			const onTheLine = Math.max(0, took - drawn);
			this._roundTrip = Math.min(this._roundTrip, onTheLine);
			if (pixels < ScenePictures.fewestMeasured) return;
			const average = (old: number, sample: number): number =>
				old > 0 ? (old + sample) / 2 : sample;
			if (drawn > 0)
				this._drawPerPixel = average(this._drawPerPixel, drawn / pixels);
			this._linePerPixel = average(
				this._linePerPixel,
				Math.max(0, onTheLine - this._roundTrip) / pixels,
			);
		}

		/// Forget every picture and every request.
		drop(): void {
			this._pieces.clear();
			this._asked.clear();
			this._waiting.clear();
			this._bytes = 0;
		}

		/// The part of the unit square toDevice maps into the device, as left, top, right and
		/// bottom, or null where none of it is on the device.
		static visiblePart(
			toDevice: AffineMapping,
			deviceWidth: number,
			deviceHeight: number,
		): number[] | null {
			const determinant = toDevice.a * toDevice.d - toDevice.b * toDevice.c;
			if (!determinant) return null;
			let left = Infinity;
			let top = Infinity;
			let right = -Infinity;
			let bottom = -Infinity;
			for (const [x, y] of [
				[0, 0],
				[deviceWidth, 0],
				[0, deviceHeight],
				[deviceWidth, deviceHeight],
			]) {
				const dx = x - toDevice.e;
				const dy = y - toDevice.f;
				const u = (toDevice.d * dx - toDevice.c * dy) / determinant;
				const v = (toDevice.a * dy - toDevice.b * dx) / determinant;
				left = Math.min(left, u);
				top = Math.min(top, v);
				right = Math.max(right, u);
				bottom = Math.max(bottom, v);
			}
			left = Math.max(0, left);
			top = Math.max(0, top);
			right = Math.min(1, right);
			bottom = Math.min(1, bottom);
			return left < right && top < bottom ? [left, top, right, bottom] : null;
		}

		/// the piece of that name, marked as drawn now, or nothing; a piece not there is asked for
		/// where ask is set
		private _piece(
			key: number,
			name: string,
			part: number[],
			width: number,
			height: number,
			ask: boolean,
		): ScenePiece | undefined {
			const piece = this._pieces.get(name);
			if (piece) {
				piece.used = ++this._uses;
				return piece;
			}
			if (ask)
				this._ask(key, name, part, Math.round(width), Math.round(height));
			return undefined;
		}

		/// the whole picture of the scene with the most pixels, marked as drawn now, or nothing
		private _sharpestWhole(key: number): ScenePiece | undefined {
			let sharpest: KeptPiece | undefined;
			for (const piece of this._pieces.values())
				if (
					piece.key === key &&
					piece.whole &&
					(!sharpest || piece.bytes > sharpest.bytes)
				)
					sharpest = piece;
			if (sharpest) sharpest.used = ++this._uses;
			return sharpest;
		}

		private _ask(
			key: number,
			name: string,
			part: number[],
			width: number,
			height: number,
		): void {
			if (width < 1 || height < 1) return;
			const since = this._asked.get(name)?.at;
			const now = performance.now();
			if (since !== undefined && now - since < ScenePictures.requestTimeout)
				return;
			if (since !== undefined) {
				// the answer did not come, so its place in the order goes
				const names = this._waiting.get(key);
				const at = names ? names.indexOf(name) : -1;
				if (names && at >= 0) names.splice(at, 1);
			}

			this._asked.set(name, { at: now, pixels: width * height });
			const names = this._waiting.get(key) ?? [];
			names.push(name);
			this._waiting.set(key, names);
			const whole =
				part[0] === 0 && part[1] === 0 && part[2] === 1 && part[3] === 1;
			this._send(
				'commandvalues command=.uno:VectorRenderingGraphics?picture=' +
					key +
					'&width=' +
					width +
					'&height=' +
					height +
					(whole ? '' : (
						'&left=' +
						part[0] +
						'&top=' +
						part[1] +
						'&right=' +
						part[2] +
						'&bottom=' +
						part[3]
					)),
			);
		}

		private _keep(
			name: string,
			key: number,
			image: HTMLImageElement,
			place: number[],
		): void {
			const bytes = image.naturalWidth * image.naturalHeight * 4;
			const old = this._pieces.get(name);
			if (old) this._bytes -= old.bytes;
			this._pieces.set(name, {
				key,
				image,
				place,
				whole: name.startsWith('w:'),
				bytes,
				used: ++this._uses,
			});
			this._bytes += bytes;

			while (this._bytes > ScenePictures.budget && this._pieces.size > 1) {
				let oldest: [string, KeptPiece] | undefined;
				for (const [other, piece] of this._pieces)
					if (other !== name && (!oldest || piece.used < oldest[1].used))
						oldest = [other, piece];
				if (!oldest) break;
				this._bytes -= oldest[1].bytes;
				this._pieces.delete(oldest[0]);
			}
		}
	}
}
