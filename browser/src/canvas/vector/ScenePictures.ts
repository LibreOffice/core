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
 * A picture that would take longer on the line than a target comes smaller first, by as many
 * steps as it takes, and sharp once it is there and nothing else waits. What a pixel takes on the
 * line is measured on the answers: the time an answer took, less what the engine says it drew,
 * less the time even the smallest answer takes, which no smaller picture saves.
 *
 * How fast the engine draws, the engine knows best: a picture is asked with a quality, and an
 * engine that would take longer than that allows draws it quicker and less good, and says so.
 * Such a picture stands in, and the sharp one is asked for at once after it.
 *
 * The pictures are kept here and not with the images of the content: one view at one zoom
 * needs them, so they go once the bytes of all of them grow over a budget, the one drawn least
 * lately first.
 */

namespace cool {
	/// a picture of a scene and where it lies, as left, top, right and bottom in the unit square
	/// over the area the engine's own picture of the scene covers
	export interface ScenePiece {
		/// the engine's picture, or one the client drew itself
		image: HTMLImageElement | HTMLCanvasElement;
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

	/// a piece asked for: when, its pixels, and what it is asked again with
	interface AskedPiece {
		at: number;
		pixels: number;
		part: number[];
		width: number;
		height: number;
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

	/// a scene the client holds: its key, the size of the area of the engine's own picture of it
	/// in twips, and the pixels of that picture, 0 where it came without one
	export interface HeldScene {
		key: number;
		twipsWidth: number;
		twipsHeight: number;
		pictureWidth: number;
		pictureHeight: number;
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

		/*
			A picture the view waits for is asked with this quality: the engine draws it quicker
			and less good where it would take longer than this part of its time for a quality,
			and the sharp one comes after. The line plays no part, as on a slow line the sharp
			picture comes a whole round trip later.
		*/
		private static readonly quality: number = 0.95;

		/// the pieces by name
		private readonly _pieces = new Map<string, KeptPiece>();
		/// the pieces asked for, by name
		private readonly _asked = new Map<string, AskedPiece>();
		/// for each key the names of its pieces asked for, in the order the answers come in
		private readonly _waiting = new Map<number, string[]>();
		/// the keys the engine holds no scene for
		private readonly _unknown = new Set<number>();
		/// the keys of the scenes a picture was fetched ahead for, which are not fetched ahead
		/// again, also once their pictures went to make room
		private readonly _fetchedAhead = new Set<number>();
		private _uses = 0;
		private _bytes = 0;
		/// the most pixels of one picture, and the zoom in percent beyond which none gets sharper
		private _mostPixels = 562500;
		private _mostZoom = 400;
		/// the milliseconds one pixel of a new picture takes on the line, an average over the
		/// answers; 0 until an answer was measured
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
			const step = this._stepFor(key, where);
			if (step === undefined) return [];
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
			Asks for the whole picture of one of the scenes, or of every one where every is set,
			at the size the view draws it at devicePerTwip pixels to the twip, where the engine's
			own picture is not sharp enough and no picture of the scene was asked for yet. Unless
			every is set, nothing is fetched once the pictures kept take half the budget, so what
			is fetched ahead never pushes out what was drawn. Answers whether it asked.
		*/
		fetchAhead(
			scenes: Iterable<HeldScene>,
			devicePerTwip: number,
			pixelRatio: number,
			every: boolean = false,
		): boolean {
			if (!every && this._bytes > ScenePictures.budget / 2) return false;
			let asked = false;
			for (const scene of scenes) {
				if (this._fetchedAhead.has(scene.key) || this._hasAny(scene.key))
					continue;
				const whole = this.wholeFor(scene, devicePerTwip, pixelRatio);
				if (!whole) continue;
				// fetched while the line is idle, so nothing waits for it to come quick
				this._piece(
					scene.key,
					whole.name,
					[0, 0, 1, 1],
					whole.width,
					whole.height,
					true,
					1,
				);
				this._fetchedAhead.add(scene.key);
				if (!every) return true;
				asked = true;
			}
			return asked;
		}

		/// The name and the pixels of the whole picture of the scene the view draws at
		/// devicePerTwip pixels to the twip, or nothing where the engine's own picture is sharp
		/// enough.
		wholeFor(
			scene: HeldScene,
			devicePerTwip: number,
			pixelRatio: number,
		): { name: string; width: number; height: number } | undefined {
			// drawn at the origin with nothing of it on the device, it gets no tiles
			const where: SceneOnTheDevice = {
				toDevice: {
					a: scene.twipsWidth * devicePerTwip,
					b: 0,
					c: 0,
					d: scene.twipsHeight * devicePerTwip,
					e: 0,
					f: 0,
				},
				deviceWidth: 0,
				deviceHeight: 0,
				fallbackWidth: scene.pictureWidth,
				fallbackHeight: scene.pictureHeight,
				twipsWidth: scene.twipsWidth,
				twipsHeight: scene.twipsHeight,
				pixelRatio: pixelRatio,
			};
			const step = this._stepFor(scene.key, where);
			if (step === undefined) return undefined;
			const wholeStep = this._wholeStepOf(step, where);
			const [width, height] = ScenePictures.sizeOf(wholeStep, where);
			return {
				name: 'w:' + scene.key + ':' + wholeStep,
				width: Math.round(width),
				height: Math.round(height),
			};
		}

		/// Keep a picture the client drew itself as the whole picture of that name of the scene
		/// of key, in place of the engine's.
		keepDrawn(key: number, name: string, image: HTMLCanvasElement): void {
			this._keep(name, key, image, [0, 0, 1, 1]);
		}

		/// Whether no picture is on its way.
		isIdle(): boolean {
			return !this._asked.size;
		}

		/// whether a picture of the scene of key is kept or on its way
		private _hasAny(key: number): boolean {
			if (this._waiting.get(key)?.length) return true;
			for (const piece of this._pieces.values())
				if (piece.key === key) return true;
			return false;
		}

		/// The step of the size the view draws the scene of key at, as where says, or nothing
		/// where the engine's own picture is sharp enough or nothing can be drawn.
		private _stepFor(key: number, where: SceneOnTheDevice): number | undefined {
			const {
				toDevice,
				fallbackWidth,
				fallbackHeight,
				twipsWidth,
				twipsHeight,
			} = where;
			if (this._unknown.has(key) || !(twipsWidth > 0 && twipsHeight > 0))
				return undefined;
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
			if (!(longest > 0)) return undefined;
			// the engine's picture serves from a little more than its pixels down to the next step
			// below them; drawn smaller, its thin lines fade, so a smaller picture is asked for
			const needed = longest / Math.max(fallbackWidth, fallbackHeight);
			if (needed > Math.SQRT1_2 && needed <= 1.1) return undefined;
			return Math.ceil(2 * Math.log2(longest));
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
			const perPixel = this._linePerPixel;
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
			// a picture drawn quicker and less good stands in until the sharp one comes
			if (values.reduced && asked)
				this._ask(key, name, asked.part, asked.width, asked.height, 1);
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
			Takes the time of an answer on the line into the average. Answers come in the order
			asked, so an answer took the time since the one before it came, or since it was asked
			where that is later, and the engine says how long it drew of that.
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
			this._fetchedAhead.clear();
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
		/// where ask is set, with the quality given or the one for the line
		private _piece(
			key: number,
			name: string,
			part: number[],
			width: number,
			height: number,
			ask: boolean,
			quality: number = ScenePictures.quality,
		): ScenePiece | undefined {
			const piece = this._pieces.get(name);
			if (piece) {
				piece.used = ++this._uses;
				return piece;
			}
			if (ask)
				this._ask(
					key,
					name,
					part,
					Math.round(width),
					Math.round(height),
					quality,
				);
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

		/// Asks for the picture of that name, at that quality; 1 is the full one.
		private _ask(
			key: number,
			name: string,
			part: number[],
			width: number,
			height: number,
			quality: number,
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

			this._asked.set(name, {
				at: now,
				pixels: width * height,
				part,
				width,
				height,
			});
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
					)) +
					(quality < 1 ? '&quality=' + quality : ''),
			);
		}

		private _keep(
			name: string,
			key: number,
			image: HTMLImageElement | HTMLCanvasElement,
			place: number[],
		): void {
			const bytes =
				'naturalWidth' in image ?
					image.naturalWidth * image.naturalHeight * 4
				:	image.width * image.height * 4;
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
