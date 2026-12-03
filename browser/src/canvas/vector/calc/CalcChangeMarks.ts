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
 * The marks of the tracked changes of a sheet: a frame of one pixel in the color of the change
 * around its cells, on the grid lines, with a small square in the first cell. A deleted row or
 * column is a double line where the cells were removed.
 */

namespace cool {
	/// An area of the canvas in pixels.
	export interface CalcCanvasArea {
		left: number;
		top: number;
		right: number;
		bottom: number;
	}

	export class CalcChangeMarks {
		/// The side of the square in the first cell of a frame, in pixels.
		private static readonly cornerSize = 3;

		/// The tracked changes held from the blocks of the sheet, in the order they were made. A
		/// change is held once, in its newest version, also while it moves from one block to
		/// another. With cells given, only the blocks whose marks reach them count.
		static changesOf(
			sheet: CalcSheetData,
			cells?: CalcCellRange,
		): CalcChangeEntry[] {
			// The cells that the sheet names for a block are current even while the block is
			// stale. A held change counts only while its cells lie inside those cells.
			const changes = new Map<number, CalcChangeEntry>();
			const reaching =
				cells ?
					CalcChangeMarks.blocksReaching(sheet, cells)
				:	sheet.changeBlocks;
			for (const reach of reaching) {
				const block = sheet.blocks.get(
					calcBlockKey(reach.blockRow, reach.blockColumn),
				);
				if (!block) continue;
				for (const change of block.changes.values()) {
					const content = change.content;
					if (
						(content.range && !CalcChangeMarks._holds(reach, content.range)) ||
						(content.from && !CalcChangeMarks._holds(reach, content.from))
					)
						continue;
					const held = changes.get(change.id);
					if (!held || held.version < change.version)
						changes.set(change.id, change);
				}
			}
			return Array.from(changes.values()).sort((a, b) => a.id - b.id);
		}

		/// The blocks of the sheet whose marks reach the cells.
		static blocksReaching(
			sheet: CalcSheetData,
			cells: CalcCellRange,
		): CalcObjectBlock[] {
			return sheet.changeBlocks.filter((reach) =>
				CalcChangeMarks._touches(reach, cells),
			);
		}

		/// Draw the marks of the tracked changes of the sheet that reach into the view, which shows
		/// the given cells. The geometry places the cells in core pixels, and offset is where the
		/// canvas starts in them.
		static draw(
			context: CanvasRenderingContext2D,
			sheet: CalcSheetData,
			geometry: SheetGeometry,
			offset: Point,
			view: CalcCanvasArea,
			cells: CalcCellRange,
		): void {
			const changes = CalcChangeMarks.changesOf(sheet, cells);
			if (changes.length === 0) return;
			const drawRange = (
				range: CalcCellRange | undefined,
				content: CalcChangeContent,
			): void => {
				if (!range || !CalcChangeMarks._touches(range, cells)) return;
				const area = CalcChangeMarks.markArea(geometry, offset, range);
				if (!area || !CalcChangeMarks._reaches(area, view)) return;
				CalcChangeMarks._drawMark(context, area, content);
			};
			context.save();
			context.lineWidth = 1;
			for (const change of changes) {
				drawRange(change.content.range, change.content);
				drawRange(change.content.from, change.content);
			}
			context.restore();
		}

		/// Where the mark of the cells goes on the canvas: the grid line before the first cell to
		/// the last pixel of the last cell, which is the grid line before the next one. Undefined
		/// when the geometry does not know the cells.
		static markArea(
			geometry: SheetGeometry,
			offset: Point,
			range: CalcCellRange,
		): CalcCanvasArea | undefined {
			const columns = geometry.getColumnsGeometry();
			const rows = geometry.getRowsGeometry();
			const first = columns.getElementData(range.startColumn);
			const last = columns.getElementData(
				Math.min(range.endColumn, columns.getMaxIndex()),
			);
			const top = rows.getElementData(range.startRow);
			const bottom = rows.getElementData(
				Math.min(range.endRow, rows.getMaxIndex()),
			);
			if (!first || !last || !top || !bottom) return undefined;
			return {
				left: first.startpos - 1 - offset.x,
				top: top.startpos - 1 - offset.y,
				right: last.startpos + last.size - 1 - offset.x,
				bottom: bottom.startpos + bottom.size - 1 - offset.y,
			};
		}

		private static _holds(cells: CalcCellRange, range: CalcCellRange): boolean {
			return (
				range.startColumn >= cells.startColumn &&
				range.endColumn <= cells.endColumn &&
				range.startRow >= cells.startRow &&
				range.endRow <= cells.endRow
			);
		}

		/// A range touches the cells when it overlaps them or starts right after them, because
		/// its mark runs on the last pixel of the cell before it.
		private static _touches(
			range: CalcCellRange,
			cells: CalcCellRange,
		): boolean {
			return (
				range.endColumn >= cells.startColumn &&
				range.startColumn <= cells.endColumn + 1 &&
				range.endRow >= cells.startRow &&
				range.startRow <= cells.endRow + 1
			);
		}

		private static _reaches(
			area: CalcCanvasArea,
			view: CalcCanvasArea,
		): boolean {
			return (
				area.right + CalcChangeMarks.cornerSize >= view.left &&
				area.left <= view.right &&
				area.bottom + CalcChangeMarks.cornerSize >= view.top &&
				area.top <= view.bottom
			);
		}

		/// The lines run through the middle of their pixels, so each covers one pixel.
		private static _drawMark(
			context: CanvasRenderingContext2D,
			area: CalcCanvasArea,
			content: CalcChangeContent,
		): void {
			context.strokeStyle = content.color;
			context.beginPath();
			if (content.type === 'deleteRows') {
				for (const y of [area.top, area.top + 1]) {
					context.moveTo(area.left, y + 0.5);
					context.lineTo(area.right + 1, y + 0.5);
				}
				context.stroke();
				return;
			}
			if (content.type === 'deleteColumns') {
				for (const x of [area.left, area.left + 1]) {
					context.moveTo(x + 0.5, area.top);
					context.lineTo(x + 0.5, area.bottom + 1);
				}
				context.stroke();
				return;
			}
			context.rect(
				area.left + 0.5,
				area.top + 0.5,
				area.right - area.left,
				area.bottom - area.top,
			);
			context.stroke();
			context.fillStyle = content.color;
			context.fillRect(
				area.left + 1,
				area.top + 1,
				CalcChangeMarks.cornerSize,
				CalcChangeMarks.cornerSize,
			);
		}
	}
}
