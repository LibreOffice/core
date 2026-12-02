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

describe('calcHeldBlocks', function () {
	const blockRows = 64;

	/// The rows of a sheet at 100%, each 256 twips high, up to row 500000 that the client reaches.
	/// hidden is in the form of the sheet geometry data: the runs start shown with "0:" or hidden
	/// with "1:", and each number is the last row of a run.
	function rowsWith(hidden: string): cool.SheetDimension {
		const sgObj = {
			commandName: '.uno:SheetGeometryData',
			maxtiledcolumn: '1023',
			maxtiledrow: '500000',
			columns: {
				sizes: '1280:1023 ',
				hidden: '0:1023 ',
				filtered: '0:1023 ',
				groups: '',
			},
			rows: {
				sizes: '256:1048575 ',
				hidden: hidden,
				filtered: '0:1048575 ',
				groups: '',
			},
		};
		const tileSizePx = 256;
		const tileTwips = 3840;
		const sg = new cool.SheetGeometry(
			sgObj,
			tileTwips,
			tileTwips,
			tileSizePx,
			0,
		);
		return sg.getRowsGeometry();
	}

	it('holds two blocks when every row below the content is hidden', function () {
		// Rows 0 to 14 are shown. The far edge of the pane is past them, at the last row.
		const rows = rowsWith('0:14 1048575 ');
		const end = rows.getMaxIndex();
		const blocks = cool.calcHeldBlocks(rows, 0, end, blockRows);

		nodeassert.strictEqual(blocks.lastShown, 14);
		nodeassert.deepStrictEqual(blocks.view, [0]);
		nodeassert.deepStrictEqual(blocks.held, [0, 1]);
	});

	it('passes over a long run of hidden rows inside the pane', function () {
		// Rows 100 to 399999 are hidden, so the pane shows rows 90 to 99 and 400000 to 400020.
		const rows = rowsWith('0:99 399999 1048575 ');
		const blocks = cool.calcHeldBlocks(rows, 90, 400020, blockRows);

		nodeassert.strictEqual(blocks.lastShown, 400020);
		nodeassert.deepStrictEqual(blocks.view, [1, 6250]);
		nodeassert.deepStrictEqual(blocks.held, [0, 1, 6250, 6251]);
	});

	it('holds the nearest shown block across hidden rows on each side', function () {
		// Rows 10000 to 10049 are shown between hidden runs. Row 9 is the nearest shown row
		// above, row 100000 the nearest below.
		const rows = rowsWith('0:9 9999 10049 99999 1048575 ');
		const blocks = cool.calcHeldBlocks(rows, 10000, 10049, blockRows);

		nodeassert.strictEqual(blocks.lastShown, 10049);
		nodeassert.deepStrictEqual(blocks.view, [156, 157]);
		nodeassert.deepStrictEqual(blocks.held, [0, 155, 156, 157, 158, 1562]);
	});

	it('holds no block when the pane shows no row', function () {
		const rows = rowsWith('1:1048575 ');
		const end = rows.getMaxIndex();
		const blocks = cool.calcHeldBlocks(rows, 0, end, blockRows);

		nodeassert.strictEqual(blocks.lastShown, -1);
		nodeassert.deepStrictEqual(blocks.view, []);
		nodeassert.deepStrictEqual(blocks.held, []);
	});
});
