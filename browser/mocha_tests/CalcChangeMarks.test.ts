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

describe('CalcChangeMarks', function () {
	// Columns are 66 pixels wide and rows 16 high.
	function dimension(pixels: number): cool.SheetDimension {
		return {
			getElementData: (index: number) => ({
				startpos: index * pixels,
				size: pixels,
			}),
			getMaxIndex: () => 1000,
			getIndexFromPos: (position: number) => Math.floor(position / pixels),
		} as unknown as cool.SheetDimension;
	}
	const geometry = {
		getColumnsGeometry: () => dimension(66),
		getRowsGeometry: () => dimension(16),
	} as unknown as cool.SheetGeometry;
	const offset = new cool.Point(10, 20);
	const view = { left: 0, top: 0, right: 1000, bottom: 1000 };

	// The cells that an area of the canvas shows.
	function cellsIn(area: cool.CalcCanvasArea): cool.CalcCellRange {
		return {
			startColumn: Math.floor((area.left + offset.x) / 66),
			startRow: Math.floor((area.top + offset.y) / 16),
			endColumn: Math.floor((area.right + offset.x) / 66),
			endRow: Math.floor((area.bottom + offset.y) / 16),
		};
	}
	const change = calcTrackedChange;

	// The cells that the sheet names for the marks of a block.
	function reach(
		blockRow: number,
		cells: cool.CalcCellRange,
	): cool.CalcObjectBlock {
		return { blockRow, blockColumn: 0, ...cells };
	}

	const wholeSheet = {
		startColumn: 0,
		startRow: 0,
		endColumn: 16383,
		endRow: 1048575,
	};

	// A sheet that holds one block for each list of changes, from block row 0 on. The marks of
	// each block reach the whole sheet, unless the cells they reach are given by block row.
	function sheetWith(
		blocks: cool.CalcChangeEntry[][],
		changeBlocks?: cool.CalcObjectBlock[],
	): cool.CalcSheetData {
		const held = new Map<string, cool.CalcBlockEntry<cool.CalcCellRect>>();
		blocks.forEach((changes, index) =>
			held.set(cool.calcBlockKey(index, 0), {
				blockRow: index,
				blockColumn: 0,
				changes: new Map(changes.map((entry) => [entry.id, entry])),
			} as unknown as cool.CalcBlockEntry<cool.CalcCellRect>),
		);
		return {
			blocks: held,
			changeBlocks:
				changeBlocks ??
				Array.from(blocks.keys(), (index) => reach(index, wholeSheet)),
		} as unknown as cool.CalcSheetData;
	}

	// A context that records the calls that draw.
	function recordingContext() {
		const calls: Array<{ name: string; args: number[] }> = [];
		const record =
			(name: string) =>
			(...args: number[]) =>
				calls.push({ name, args });
		const context = {
			save: () => {},
			restore: () => {},
			beginPath: () => {},
			stroke: () => {},
			moveTo: record('moveTo'),
			lineTo: record('lineTo'),
			rect: record('rect'),
			fillRect: record('fillRect'),
		} as unknown as CanvasRenderingContext2D;
		return {
			context,
			named: (name: string) =>
				calls.filter((call) => call.name === name).map((call) => call.args),
		};
	}

	const cell = { startColumn: 1, startRow: 3, endColumn: 2, endRow: 3 };

	it('holds a change once, in its newest version, in the order the changes were made', function () {
		const sheet = sheetWith([
			[change(5, 2, 'content', cell)],
			[change(5, 4, 'content', cell), change(2, 1, 'content', cell)],
		]);

		const changes = cool.CalcChangeMarks.changesOf(sheet);

		nodeassert.deepStrictEqual(
			changes.map((entry) => [entry.id, entry.version]),
			[
				[2, 1],
				[5, 4],
			],
		);
	});

	it('gives the changes of the new block after a block is replaced', function () {
		const sheet = sheetWith([[change(1, 1, 'content', cell)]]);
		nodeassert.deepStrictEqual(
			cool.CalcChangeMarks.changesOf(sheet).map((entry) => entry.id),
			[1],
		);

		sheet.blocks.set(cool.calcBlockKey(0, 0), {
			blockRow: 0,
			blockColumn: 0,
			changes: new Map([[3, change(3, 2, 'content', cell)]]),
		} as unknown as cool.CalcBlockEntry<cool.CalcCellRect>);

		nodeassert.deepStrictEqual(
			cool.CalcChangeMarks.changesOf(sheet).map((entry) => entry.id),
			[3],
		);
	});

	it('holds only the changes inside the cells that the sheet names for their block', function () {
		// The sheet names the cells of the first change only: the block is stale, and the second
		// change was accepted since.
		const column = {
			startColumn: 5,
			startRow: 0,
			endColumn: 5,
			endRow: 1048575,
		};
		const sheet = sheetWith(
			[[change(1, 1, 'content', cell), change(2, 1, 'insertColumns', column)]],
			[reach(0, cell)],
		);

		nodeassert.deepStrictEqual(
			cool.CalcChangeMarks.changesOf(sheet).map((entry) => entry.id),
			[1],
		);
	});

	it('holds no change of a block that the sheet names no marks for', function () {
		const sheet = sheetWith(
			[[change(1, 1, 'content', cell)], [change(2, 1, 'content', cell)]],
			[reach(1, cell)],
		);

		nodeassert.deepStrictEqual(
			cool.CalcChangeMarks.changesOf(sheet).map((entry) => entry.id),
			[2],
		);
	});

	it('holds a move while the sheet names both its cells for its block', function () {
		const move = change(1, 1, 'move', cell);
		move.content.from = {
			startColumn: 4,
			startRow: 6,
			endColumn: 4,
			endRow: 6,
		};
		const both = { startColumn: 1, startRow: 3, endColumn: 4, endRow: 6 };

		nodeassert.strictEqual(
			cool.CalcChangeMarks.changesOf(sheetWith([[move]], [reach(0, both)]))
				.length,
			1,
		);
		nodeassert.strictEqual(
			cool.CalcChangeMarks.changesOf(sheetWith([[move]], [reach(0, cell)]))
				.length,
			0,
		);
	});

	it('gives the changes again after the sheet names other cells for the marks', function () {
		const sheet = sheetWith([[change(1, 1, 'content', cell)]]);
		nodeassert.strictEqual(cool.CalcChangeMarks.changesOf(sheet).length, 1);

		sheet.changeBlocks = [];

		nodeassert.strictEqual(cool.CalcChangeMarks.changesOf(sheet).length, 0);
	});

	it('runs the mark along the grid lines around the cells', function () {
		nodeassert.deepStrictEqual(
			cool.CalcChangeMarks.markArea(geometry, offset, cell),
			{
				left: 66 - 1 - 10,
				top: 48 - 1 - 20,
				right: 198 - 1 - 10,
				bottom: 64 - 1 - 20,
			},
		);
	});

	it('frames the changed cells, with a square in the first cell', function () {
		const recorder = recordingContext();

		cool.CalcChangeMarks.draw(
			recorder.context,
			sheetWith([[change(1, 1, 'content', cell)]]),
			geometry,
			offset,
			view,
			cellsIn(view),
		);

		nodeassert.deepStrictEqual(recorder.named('rect'), [[55.5, 27.5, 132, 16]]);
		nodeassert.deepStrictEqual(recorder.named('fillRect'), [[56, 28, 3, 3]]);
	});

	it('shows a deleted row as a double line where the cells were removed', function () {
		const recorder = recordingContext();

		cool.CalcChangeMarks.draw(
			recorder.context,
			sheetWith([[change(1, 1, 'deleteRows', cell)]]),
			geometry,
			offset,
			view,
			cellsIn(view),
		);

		nodeassert.deepStrictEqual(recorder.named('moveTo'), [
			[55, 27.5],
			[55, 28.5],
		]);
		nodeassert.deepStrictEqual(recorder.named('rect'), []);
		nodeassert.deepStrictEqual(recorder.named('fillRect'), []);
	});

	it('shows both the cells a move took its content from and the cells it moved it to', function () {
		const recorder = recordingContext();
		const move = change(1, 1, 'move', cell);
		move.content.from = {
			startColumn: 4,
			startRow: 6,
			endColumn: 4,
			endRow: 6,
		};

		cool.CalcChangeMarks.draw(
			recorder.context,
			sheetWith([[move]]),
			geometry,
			offset,
			view,
			cellsIn(view),
		);

		nodeassert.strictEqual(recorder.named('rect').length, 2);
	});

	it('draws the left line of a mark that starts just after the view', function () {
		const recorder = recordingContext();
		// The view ends inside column 0, and the mark of column 1 runs on its last pixel.
		const narrow = { left: 0, top: 0, right: 55, bottom: 1000 };
		cool.CalcChangeMarks.draw(
			recorder.context,
			sheetWith([[change(1, 1, 'content', cell)]]),
			geometry,
			offset,
			narrow,
			cellsIn(narrow),
		);

		nodeassert.deepStrictEqual(recorder.named('rect'), [[55.5, 27.5, 132, 16]]);
	});

	it('reads only the held blocks whose marks reach into the view', function () {
		// Block 0 holds a change in the view, and block 1 holds one far below it.
		const below = { startColumn: 1, startRow: 200, endColumn: 1, endRow: 200 };
		const sheet = sheetWith(
			[[change(1, 1, 'content', cell)], [change(2, 1, 'content', below)]],
			[reach(0, cell), reach(1, below)],
		);
		// Record which held blocks are read.
		const read: string[] = [];
		const blocks = sheet.blocks;
		sheet.blocks = {
			get: (key: string) => {
				read.push(key);
				return blocks.get(key);
			},
			values: () => {
				read.push('all');
				return blocks.values();
			},
		} as unknown as Map<string, cool.CalcBlockEntry<cool.CalcCellRect>>;
		const recorder = recordingContext();

		cool.CalcChangeMarks.draw(
			recorder.context,
			sheet,
			geometry,
			offset,
			view,
			cellsIn(view),
		);

		nodeassert.deepStrictEqual(read, [cool.calcBlockKey(0, 0)]);
		nodeassert.strictEqual(recorder.named('rect').length, 1);
	});

	it('names the blocks whose marks reach the cells, also from the cell right after them', function () {
		const cells = { startColumn: 0, startRow: 0, endColumn: 4, endRow: 9 };
		const row = (index: number): cool.CalcCellRange => ({
			startColumn: 0,
			startRow: index,
			endColumn: 0,
			endRow: index,
		});
		// The mark of row 10 runs on the last pixel of row 9.
		const sheet = sheetWith(
			[[], [], []],
			[reach(0, row(3)), reach(1, row(10)), reach(2, row(11))],
		);

		nodeassert.deepStrictEqual(
			cool.CalcChangeMarks.blocksReaching(sheet, cells).map(
				(block) => block.blockRow,
			),
			[0, 1],
		);
	});

	it('leaves out a mark that does not reach into the view', function () {
		const recorder = recordingContext();
		const beside = { left: 500, top: 0, right: 1000, bottom: 1000 };

		cool.CalcChangeMarks.draw(
			recorder.context,
			sheetWith([[change(1, 1, 'content', cell)]]),
			geometry,
			offset,
			beside,
			cellsIn(beside),
		);

		nodeassert.deepStrictEqual(recorder.named('rect'), []);
	});
});
