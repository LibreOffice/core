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
 * Places block content at the zoom of the view. The engine names each position by the cell it
 * falls in and the print twips into that cell, which depend neither on the zoom nor on the size of
 * other columns and rows. The client rounds each column and row to whole pixels, in tile twips. A
 * position maps to its cell: the cell edges go to the rounded edges, and a position inside keeps
 * its share of the width. So fills, borders and clips end on the grid lines, and a zoom change or
 * a column or a row that changes size only places the content again. Text keeps its glyph
 * advances, and only its origin is mapped.
 */

namespace cool {
	/// A column or a row and the print twips into it, mapped to tile twips on the sheet.
	export type CalcCellMap = (cell: number, offset: number) => number;

	/// The start of a column or a row in print twips on the sheet.
	export type CalcCellStart = (cell: number) => number;

	/// The origin is the first cell of the block in tile twips. The pixel size is in tile twips.
	export interface CalcBlockFrame {
		mapColumn: CalcCellMap;
		mapRow: CalcCellMap;
		printColumn: CalcCellStart;
		printRow: CalcCellStart;
		tileOrigin: Point;
		pixel: number;
		/// Whether the block is shown mirrored left to right, as a right-to-left sheet is.
		mirrored?: boolean;
	}

	/// A rectangle as a primitive writes it.
	type Range = CalcVectorRect;

	/// Maps primitive coordinates to block coordinates: block x = a * x + e, block y = d * y + f.
	interface Axes {
		a: number;
		d: number;
		e: number;
		f: number;
	}

	const identity: Axes = { a: 1, d: 1, e: 0, f: 0 };

	/// The types whose matrix places glyphs, of which only the origin is mapped.
	const textTypes = new Set(['textSimplePortion', 'textDecoratedPortion']);

	/// The types whose matrix maps the unit square onto an image.
	const imageTypes = new Set([
		'bitmap',
		'bitmapAlpha',
		'graphic',
		'fillGraphic',
	]);

	/// The types that stroke a path with a line of a width.
	const strokeTypes = new Set(['polygonStroke', 'polyPolygonStroke']);

	/// The names of the fields of a text that hold its lines, apart from its children.
	const decorationFields = ['decorations', 'decorationsInTextColor'];

	/// The names of the fields that hold a rectangle.
	const rangeFields = [
		'bounds',
		'outputRange',
		'definitionRange',
		'referenceRange',
		'graphicRange',
		'clip',
	];

	/// The commands and the coordinates of a path: "column:offset,row:offset" points.
	const cellPathTokens =
		/[MLCZ]|[-+]?(?:\d+\.?\d*|\.\d+)(?:[eE][-+]?\d+)?:[-+]?(?:\d+\.?\d*|\.\d+)(?:[eE][-+]?\d+)?/g;

	/// The names of the fields that the placer moves. A field of the engine's primitives that
	/// holds a position and is not one of these stays where it was.
	export const calcPlacedFields: ReadonlySet<string> = new Set([
		'matrix',
		'path',
		'startX',
		'startY',
		'endX',
		'endY',
		'areas',
		'children',
		'highlight',
		'aligned',
		...rangeFields,
		...decorationFields,
	]);

	function rounded(value: number): number {
		return Math.round(value * 100) / 100;
	}

	/// Lay the glyphs of a text run from its far end back to its start, over the same stretch.
	/// Drawn mirrored left to right, the run then reads forward at the mirrored place. The
	/// advances give the length of the run. A run without them turns around its start.
	function mirrorTextRun(run: Record<string, unknown>): void {
		const matrix = run.matrix as number[] | undefined;
		if (!Array.isArray(matrix) || matrix.length !== 6) return;
		const [a, b, c, d, e, f] = matrix;
		const along = Math.hypot(a, b);
		if (!(along > 0)) return;
		const advances =
			Array.isArray(run.advances) ? (run.advances as number[]) : [];
		const text = typeof run.text === 'string' ? run.text : undefined;
		const start = typeof run.textPosition === 'number' ? run.textPosition : 0;
		const length =
			typeof run.textLength === 'number' ? run.textLength
			: text !== undefined ? text.length - start
			: advances.length;
		let width = 0;
		if (advances.length >= length)
			for (let k = 0; k < length; k++) width += advances[k];
		// The subtraction from zero keeps an axis of zero as 0 and not -0.
		run.matrix = [
			0 - a,
			0 - b,
			c,
			d,
			e + (width * a) / along,
			f + (width * b) / along,
		];
	}

	/// A copy of the primitives with each text run laid from its far end, as for a block shown
	/// mirrored left to right.
	export function calcMirroredTextRuns(primitives: Primitive[]): Primitive[] {
		return primitives.map((primitive) => {
			const copy: Record<string, unknown> = {
				...(primitive as unknown as Record<string, unknown>),
			};
			if (textTypes.has(primitive.type ?? '')) mirrorTextRun(copy);
			if (primitive.children)
				copy.children = calcMirroredTextRuns(primitive.children);
			return copy as unknown as Primitive;
		});
	}

	/// Where the text of a cell is aligned: in print twips on the sheet, and placed on the sheet in
	/// tile twips.
	interface Aligned {
		print: number;
		placed: number;
	}

	/// Where a text run starts, placed on the sheet in tile twips and in print twips.
	interface Glyphs {
		x: number;
		printX: number;
		y: number;
		printY: number;
	}

	class Placer {
		/// Where the text of the cell being placed is aligned, while its children are placed.
		private aligned: Aligned | undefined;
		/// The start of the text run whose lines and highlight are being placed.
		private glyphs: Glyphs | undefined;

		constructor(private readonly frame: CalcBlockFrame) {}

		/// A position is of the content, before the axes, and is given back in the space of the
		/// axes.
		/// The lines and the highlight of a text run keep their size from its start, as its
		/// glyphs do.
		x(axes: Axes, position: CalcPosition): number {
			const frame = this.frame;
			const glyphs = this.glyphs;
			const sheet =
				glyphs ?
					glyphs.x + this.printX(position) - glyphs.printX
				:	frame.mapColumn(position[0], position[1]);
			return (sheet - frame.tileOrigin.x - axes.e) / axes.a;
		}

		y(axes: Axes, position: CalcPosition): number {
			const frame = this.frame;
			const glyphs = this.glyphs;
			const sheet =
				glyphs ?
					glyphs.y + this.printY(position) - glyphs.printY
				:	frame.mapRow(position[0], position[1]);
			return (sheet - frame.tileOrigin.y - axes.f) / axes.d;
		}

		range(axes: Axes, range: CalcCellRect): Range {
			const x = this.x(axes, range.x);
			const y = this.y(axes, range.y);
			return {
				x,
				y,
				width: this.x(axes, range.right) - x,
				height: this.y(axes, range.bottom) - y,
			};
		}

		/// The painted area of a part. Each column and row is rounded down to whole pixels, so it
		/// is at most as large as in print twips, while text keeps the advances of its glyphs in
		/// print twips. A text that reaches over several columns or lines then ends past its
		/// placed ink, or starts before it when it is placed from its right edge, so the ink
		/// keeps at least its size in print twips on both sides.
		ink(range: CalcCellRect): Range {
			const placed = this.range(identity, range);
			const printWidth = this.printX(range.right) - this.printX(range.x);
			const left = Math.min(placed.x, placed.x + placed.width - printWidth);
			return {
				x: left,
				y: placed.y,
				width: Math.max(placed.x + placed.width, placed.x + printWidth) - left,
				height: Math.max(
					placed.height,
					this.printY(range.bottom) - this.printY(range.y),
				),
			};
		}

		/// A position of the block content in print twips on the sheet.
		printX(position: CalcPosition): number {
			return this.frame.printColumn(position[0]) + position[1];
		}

		printY(position: CalcPosition): number {
			return this.frame.printRow(position[0]) + position[1];
		}

		/// The path data, which is absolute and has only M, L, C and Z, with every point and
		/// control point mapped and written as SVG path data.
		path(axes: Axes, data: string): string {
			let out = '';
			let vertical = false;
			let pointsInCommand = 0;
			for (const token of data.match(cellPathTokens) ?? []) {
				if (/^[MLCZ]$/.test(token)) {
					out += token;
					pointsInCommand = 0;
					continue;
				}
				const colon = token.indexOf(':');
				const position: CalcPosition = [
					parseFloat(token.substring(0, colon)),
					parseFloat(token.substring(colon + 1)),
				];
				if (vertical) {
					out += ' ' + String(rounded(this.y(axes, position)));
					pointsInCommand++;
				} else {
					if (pointsInCommand) out += ' ';
					out += String(rounded(this.x(axes, position)));
				}
				vertical = !vertical;
			}
			return out;
		}

		/// Where the text of a cell is aligned, when it reaches over other columns: the right edge
		/// or the middle of its cell or merged area. ScOutputData places such a text from there in
		/// the columns of whole pixels, so the end of a text aligned to the right meets its edge.
		/// Undefined for a text placed from its start.
		alignedOf(source: Record<string, unknown>): Aligned | undefined {
			const range = source.aligned as
				{ x?: unknown; right?: unknown } | undefined;
			if (
				this.frame.mirrored ||
				!range ||
				!Array.isArray(range.x) ||
				!Array.isArray(range.right)
			)
				return undefined;
			const left = range.x as CalcPosition;
			const right = range.right as CalcPosition;
			const mapX = (position: CalcPosition): number =>
				this.frame.mapColumn(position[0], position[1]);
			if (source.horizontal === 'right')
				return { print: this.printX(right), placed: mapX(right) };
			if (source.horizontal === 'center')
				return {
					print: (this.printX(left) + this.printX(right)) / 2,
					placed: (mapX(left) + mapX(right)) / 2,
				};
			return undefined;
		}

		/// Where a text run starts. The run keeps the advances of its glyphs in print twips, so
		/// only its start is placed: by its cell, or as far from where its text is aligned as in
		/// the document.
		glyphsOf(x: CalcPosition, y: CalcPosition): Glyphs {
			const printX = this.printX(x);
			const aligned = this.aligned;
			return {
				x:
					aligned ?
						aligned.placed + printX - aligned.print
					:	this.frame.mapColumn(x[0], x[1]),
				printX,
				y: this.frame.mapRow(y[0], y[1]),
				printY: this.printY(y),
			};
		}

		primitives(
			primitives: Primitive[] | undefined,
			axes: Axes,
			borders: boolean,
		): Primitive[] | undefined {
			return primitives?.map((primitive) =>
				this.primitive(primitive, axes, borders),
			);
		}

		primitive(primitive: Primitive, axes: Axes, borders: boolean): Primitive {
			const type = primitive.type ?? '';
			const source = primitive as unknown as Record<string, unknown>;
			const placed: Record<string, unknown> = { ...source };
			const matrix = source.matrix as number[] | undefined;
			const hasMatrix = Array.isArray(matrix) && matrix.length === 6;

			if (type === TransformPrimitive.type && hasMatrix) {
				const [a, b, c, d, e, f] = matrix;
				if (b === 0 && c === 0 && a !== 0 && d !== 0) {
					// The transform keeps its matrix, and its children are positions of the
					// content mapped through it.
					const inner: Axes = {
						a: axes.a * a,
						d: axes.d * d,
						e: axes.a * e + axes.e,
						f: axes.d * f + axes.f,
					};
					placed.children = this.primitives(primitive.children, inner, borders);
				} else {
					// A rotated or sheared content moves with its origin and keeps its shape.
					const origin = matrix as unknown as CalcPosition[];
					placed.matrix = [
						a,
						b,
						c,
						d,
						this.x(axes, origin[4]),
						this.y(axes, origin[5]),
					];
					if (this.frame.mirrored && primitive.children)
						placed.children = calcMirroredTextRuns(primitive.children);
				}
				return placed as unknown as Primitive;
			}

			// The start of an upright text run, from which its lines and highlight are placed.
			let glyphs: Glyphs | undefined;
			if (hasMatrix) {
				// The origin is a position. An upright image has its far corner as a position
				// too, in the places of the scale, so it stretches with its cells.
				const positions = matrix as unknown as CalcPosition[];
				const [a, b, c, d] = matrix;
				const x = this.x(axes, positions[4]);
				const y = this.y(axes, positions[5]);
				if (imageTypes.has(type) && Array.isArray(positions[0]))
					placed.matrix = [
						this.x(axes, positions[0]) - x,
						0,
						0,
						this.y(axes, positions[3]) - y,
						x,
						y,
					];
				else if (
					textTypes.has(type) &&
					b === 0 &&
					c === 0 &&
					!this.frame.mirrored &&
					!this.glyphs
				) {
					glyphs = this.glyphsOf(positions[4], positions[5]);
					const frame = this.frame;
					placed.matrix = [
						a,
						b,
						c,
						d,
						(glyphs.x - frame.tileOrigin.x - axes.e) / axes.a,
						(glyphs.y - frame.tileOrigin.y - axes.f) / axes.d,
					];
				} else if (textTypes.has(type) || imageTypes.has(type))
					placed.matrix = [a, b, c, d, x, y];
				if (this.frame.mirrored && textTypes.has(type)) mirrorTextRun(placed);
			}

			this.shapes(source, placed, axes);

			// A border line with a slanted end, as in a leaning cell, comes as a filled shape.
			if (
				borders &&
				type === 'polyPolygonColor' &&
				typeof placed.path === 'string'
			) {
				const line = this.thinBorderLine(placed.path, source.color, axes);
				if (line) return line as unknown as Primitive;
			}

			// A border line is drawn whole pixels wide, at least one, as the tiles draw it.
			const line = source.line as { width?: number } | undefined;
			if (borders && strokeTypes.has(type) && line && line.width) {
				const pixel = this.frame.pixel;
				const pixels = Math.max(
					1,
					Math.round((line.width * Math.abs(axes.a)) / pixel),
				);
				placed.line = { ...line, width: (pixels * pixel) / Math.abs(axes.a) };
			}

			if (primitive.children) {
				const outer = this.aligned;
				if (type === 'calcCellText') this.aligned = this.alignedOf(source);
				placed.children = this.primitives(primitive.children, axes, borders);
				this.aligned = outer;
			}
			delete placed.aligned;

			// The lines and the highlight of a text are in the space of its glyphs, apart from
			// its children, and move with the text.
			const outerGlyphs = this.glyphs;
			if (glyphs) this.glyphs = glyphs;
			for (const field of decorationFields) {
				const decorations = source[field];
				if (Array.isArray(decorations))
					placed[field] = this.primitives(decorations, axes, false);
			}
			const highlight = source.highlight;
			if (highlight && typeof highlight === 'object') {
				const placedHighlight: Record<string, unknown> = { ...highlight };
				this.shapes(
					highlight as Record<string, unknown>,
					placedHighlight,
					axes,
				);
				placed.highlight = placedHighlight;
			}
			this.glyphs = outerGlyphs;
			return placed as unknown as Primitive;
		}

		/// A placed border shape of four corners as a line along its middle, one pixel wide, when it
		/// is thinner than a pixel. Its thickness is its area divided by its longest side, which is
		/// exact for the parallelogram of a sheared line. Null for another shape or a thicker one.
		thinBorderLine(
			path: string,
			color: unknown,
			axes: Axes,
		): Record<string, unknown> | null {
			// The path comes from path(): one M, then L and Z, as a shape of straight sides.
			if (path.lastIndexOf('M') !== 0 || path.includes('C')) return null;
			const numbers = (path.match(/-?[\d.]+(?:e[-+]?\d+)?/g) ?? []).map(Number);
			const points: number[][] = [];
			for (let k = 0; k + 1 < numbers.length; k += 2)
				points.push([numbers[k], numbers[k + 1]]);
			if (points.length !== 4) return null;

			// The thickness is measured in tile twips, where the pixel is.
			const scaleX = Math.abs(axes.a);
			const scaleY = Math.abs(axes.d);
			let area = 0;
			let longest = 0;
			let side = 0;
			for (let k = 0; k < 4; k++) {
				const [x1, y1] = points[k];
				const [x2, y2] = points[(k + 1) % 4];
				area += x1 * y2 - x2 * y1;
				const length = Math.hypot((x2 - x1) * scaleX, (y2 - y1) * scaleY);
				if (length > longest) {
					longest = length;
					side = k;
				}
			}
			const thickness = (Math.abs(area) * scaleX * scaleY) / 2 / longest;
			if (!(longest > 0) || thickness >= this.frame.pixel) return null;

			// The line runs between the middles of the two sides next to the longest one.
			const middle = (k: number): number[] => {
				const [x1, y1] = points[k % 4];
				const [x2, y2] = points[(k + 1) % 4];
				return [(x1 + x2) / 2, (y1 + y2) / 2];
			};
			const [startX, startY] = middle(side + 3);
			const [endX, endY] = middle(side + 1);
			return {
				type: 'polygonStroke',
				path: `M${rounded(startX)} ${rounded(startY)}L${rounded(endX)} ${rounded(endY)}`,
				line: { color, width: this.frame.pixel / scaleX },
			};
		}

		/// Move the paths, rectangles, line ends and areas of the source into placed.
		shapes(
			source: Record<string, unknown>,
			placed: Record<string, unknown>,
			axes: Axes,
		): void {
			if (typeof source.path === 'string')
				placed.path = this.path(axes, source.path);
			if (typeof source.clip === 'string')
				placed.clip = this.path(axes, source.clip);
			for (const field of rangeFields) {
				const value = source[field];
				if (Array.isArray(value) && value.length === 4) {
					placed[field] = [
						this.x(axes, value[0]),
						this.y(axes, value[1]),
						this.x(axes, value[2]),
						this.y(axes, value[3]),
					];
				} else if (value && typeof value === 'object' && 'right' in value)
					placed[field] = this.range(axes, value as CalcCellRect);
			}
			if (source.startX !== undefined) {
				placed.startX = this.x(axes, source.startX as CalcPosition);
				placed.startY = this.y(axes, source.startY as CalcPosition);
				placed.endX = this.x(axes, source.endX as CalcPosition);
				placed.endY = this.y(axes, source.endY as CalcPosition);
			}
			if (Array.isArray(source.areas))
				placed.areas = (source.areas as Array<{ rect?: CalcCellRect }>).map(
					(area) =>
						area.rect ? { ...area, rect: this.range(axes, area.rect) } : area,
				);
		}
	}

	function placeLayers(
		placer: Placer,
		layers: CalcBlockLayers,
	): CalcBlockLayers {
		const placed: CalcBlockLayers = {};
		for (const name of Object.keys(layers) as Array<keyof CalcBlockLayers>)
			placed[name] = placer.primitives(
				layers[name],
				identity,
				name === 'borders',
			);
		return placed;
	}

	/// The layers of a block placed by the frame.
	export function calcPlacedLayers(
		layers: CalcBlockLayers,
		frame: CalcBlockFrame,
	): CalcBlockLayers {
		return placeLayers(new Placer(frame), layers);
	}

	/// Maps a cell and the print twips into it to tile twips, with the start of the cell on its
	/// whole pixel, where the grid lines are: fills of cells next to each other then meet on one
	/// pixel and leave no seam, which they do where an edge falls between two pixels. The share
	/// of the cell is kept, and a hidden cell draws nothing beyond its edge. pixel is the twips in
	/// a pixel. A cell is looked up once.
	export function calcCellMap(
		dimension: SheetDimension,
		pixel: number,
	): CalcCellMap {
		const known = new Map<number, { start: number; scale: number }>();
		return (cell: number, offset: number): number => {
			let mapping = known.get(cell);
			if (mapping === undefined) {
				const pixels = dimension.getElementDataAny(cell, 'corepixels');
				const print = dimension.getElementDataAny(cell, 'printtwips');
				mapping = {
					start: pixels ? pixels.startpos * pixel : NaN,
					scale:
						pixels && print && print.size > 0 ?
							(pixels.size * pixel) / print.size
						:	0,
				};
				known.set(cell, mapping);
			}
			return mapping.start + Math.round(offset * mapping.scale);
		};
	}

	/// The start of each column or row in print twips, looked up once.
	export function calcCellStart(dimension: SheetDimension): CalcCellStart {
		const known = new Map<number, number>();
		return (cell: number): number => {
			let start = known.get(cell);
			if (start === undefined) {
				const data = dimension.getElementDataAny(cell, 'printtwips');
				start = data ? data.startpos : NaN;
				known.set(cell, start);
			}
			return start;
		};
	}

	/// Where a row or column of content from before the given shifts is now. A removed one lies
	/// on the first that moved.
	export interface CalcShiftedIndex {
		index: number;
		removed: boolean;
	}

	/// Maps the rows, or the columns, of content from before the shifts to where their cells are
	/// now, the shifts taken in their order.
	export function calcIndexShift(
		shifts: CalcShift[],
		axis: 'rows' | 'columns',
	): (index: number) => CalcShiftedIndex {
		const applied = shifts.filter((shift) => shift.axis === axis);
		return (index: number): CalcShiftedIndex => {
			let removed = false;
			for (const shift of applied) {
				if (shift.by < 0 && index >= shift.at + shift.by && index < shift.at) {
					index = shift.at + shift.by;
					removed = true;
				} else if (index >= shift.at) index += shift.by;
			}
			return { index, removed };
		};
	}

	/// The block with its parts placed at the sheet zoom and its joined layers left empty. The
	/// shifts are those the block predates: its content is placed where its cells moved, and the
	/// rows that were removed are left out. A mirrored block has its text runs laid from their
	/// far ends.
	export function calcPlacedBlock(
		block: CalcBlockEntry<CalcCellRect>,
		geometry: SheetGeometry,
		pixel: number,
		shifts: CalcShift[] = [],
		mirrored = false,
	): CalcBlockEntry | undefined {
		const columns = geometry.getColumnsGeometry();
		const rows = geometry.getRowsGeometry();
		const pixelColumn = columns.getElementDataAny(
			block.startColumn,
			'corepixels',
		);
		const pixelRow = rows.getElementDataAny(block.startRow, 'corepixels');
		if (!pixelColumn || !pixelRow) return undefined;
		// The origin lies on the pixel of the first cell, as every cell start does.
		const tileOrigin = new Point(
			pixelColumn.startpos * pixel,
			pixelRow.startpos * pixel,
		);

		const mapColumn = calcCellMap(columns, pixel);
		const mapRow = calcCellMap(rows, pixel);
		const printColumn = calcCellStart(columns);
		const printRow = calcCellStart(rows);
		const shiftColumn = calcIndexShift(shifts, 'columns');
		const shiftRow = calcIndexShift(shifts, 'rows');
		const frame: CalcBlockFrame =
			shifts.length ?
				{
					mapColumn: (cell, offset) =>
						mapColumn(shiftColumn(cell).index, offset),
					mapRow: (cell, offset) => mapRow(shiftRow(cell).index, offset),
					printColumn: (cell) => printColumn(shiftColumn(cell).index),
					printRow: (cell) => printRow(shiftRow(cell).index),
					tileOrigin,
					pixel,
					mirrored,
				}
			:	{
					mapColumn,
					mapRow,
					printColumn,
					printRow,
					tileOrigin,
					pixel,
					mirrored,
				};
		const placer = new Placer(frame);
		const placePart = (part: CalcBlockPart<CalcCellRect>): CalcBlockPart => ({
			version: part.version,
			content: {
				ink: part.content.ink ? placer.ink(part.content.ink) : undefined,
				layers:
					part.content.layers ?
						placeLayers(placer, part.content.layers)
					:	undefined,
			},
		});
		const rowsInOrder = Array.from(block.rows.keys())
			.filter((row) => !shiftRow(row).removed)
			.sort((a, b) => a - b);
		const content = block.content;
		return {
			...block,
			borders: block.borders ? placePart(block.borders) : undefined,
			rows: new Map(
				rowsInOrder.map((row) => [
					row,
					placePart(block.rows.get(row) as CalcBlockPart<CalcCellRect>),
				]),
			),
			content: {
				bounds: placer.range(identity, content.bounds),
				ink: content.ink ? placer.ink(content.ink) : undefined,
				layers: {},
			},
		};
	}
}
