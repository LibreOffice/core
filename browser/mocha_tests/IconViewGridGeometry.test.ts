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

describe('IconViewGridGeometry', function () {
	// 16 columns of 48 px rows with 4 px between them and 4 px above the first row: one
	// row starts every 52 px.
	const metrics: IconViewGridMetrics = {
		columns: 16,
		rowHeight: 48,
		rowGap: 4,
		paddingTop: 4,
	};

	it('counts a partly filled last row', function () {
		nodeassert.equal(new IconViewGridGeometry(33, metrics).rowCount, 3);
		nodeassert.equal(new IconViewGridGeometry(32, metrics).rowCount, 2);
		nodeassert.equal(new IconViewGridGeometry(0, metrics).rowCount, 0);
	});

	it('gives the row and the column of an entry', function () {
		const geometry = new IconViewGridGeometry(100, metrics);
		nodeassert.equal(geometry.rowOf(0), 0);
		nodeassert.equal(geometry.rowOf(15), 0);
		nodeassert.equal(geometry.rowOf(16), 1);
		nodeassert.equal(geometry.columnOf(17), 1);
	});

	it('ends the last row at the last entry', function () {
		const geometry = new IconViewGridGeometry(33, metrics);
		nodeassert.equal(geometry.lastEntryOf(0), 15);
		nodeassert.equal(geometry.lastEntryOf(2), 32);
	});

	it('makes a spacer and its gap as tall as the rows it stands for', function () {
		const geometry = new IconViewGridGeometry(1000, metrics);
		nodeassert.equal(geometry.spacerHeight(0), 0);
		nodeassert.equal(geometry.spacerHeight(1) + metrics.rowGap, 52);
		nodeassert.equal(geometry.spacerHeight(10) + metrics.rowGap, 520);
		nodeassert.equal(geometry.rowTop(10), 4 + 520);
	});

	it('covers the visible rows and the extra rows around them', function () {
		const geometry = new IconViewGridGeometry(16 * 100, metrics);
		// A view of 300 px scrolled to row 20 shows rows 20 to 25.
		const rows = geometry.rowRange(geometry.rowTop(20), 300, 6);
		nodeassert.deepEqual(rows, { first: 14, last: 31 });
	});

	it('stays within the rows of the grid', function () {
		const geometry = new IconViewGridGeometry(16 * 10, metrics);
		nodeassert.deepEqual(geometry.rowRange(0, 300, 6), { first: 0, last: 9 });
		nodeassert.deepEqual(geometry.rowRange(100000, 300, 6), {
			first: 9,
			last: 9,
		});
		nodeassert.deepEqual(
			new IconViewGridGeometry(0, metrics).rowRange(0, 300, 6),
			{
				first: 0,
				last: -1,
			},
		);
	});

	it('takes the top row as the first one that shows more than half', function () {
		const geometry = new IconViewGridGeometry(16 * 100, metrics);
		nodeassert.equal(geometry.lastEntryOfTopRow(0), 15);
		// Row 3 starts at 160 and is 48 px tall: with 20 px of it hidden it still counts.
		nodeassert.equal(geometry.lastEntryOfTopRow(180), 16 * 4 - 1);
		// With 30 px of it hidden the next row is the top row.
		nodeassert.equal(geometry.lastEntryOfTopRow(190), 16 * 5 - 1);
	});

	it('scrolls as little as needed to show a row', function () {
		const geometry = new IconViewGridGeometry(16 * 100, metrics);
		const scrollTop = geometry.rowTop(20);
		// A row in the view needs no scroll.
		nodeassert.equal(geometry.scrollTopToShow(22, scrollTop, 300), scrollTop);
		// A row above the view comes to its top edge.
		nodeassert.equal(
			geometry.scrollTopToShow(5, scrollTop, 300),
			geometry.rowTop(5),
		);
		// A row below the view comes to its bottom edge.
		nodeassert.equal(
			geometry.scrollTopToShow(40, scrollTop, 300),
			geometry.rowTop(40) + 48 - 300,
		);
	});
});
