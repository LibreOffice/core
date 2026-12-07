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

/*
 * IconViewGridGeometry - the rows of a large icon view, worked out from the size of one row
 * and the scroll position. All values are in CSS pixels.
 */

// How one row of the grid is laid out.
interface IconViewGridMetrics {
	columns: number; // entries in one row, at least 1
	rowHeight: number; // height of one row of entries
	rowGap: number; // space between two rows
	paddingTop: number; // space between the top of the content and the first row
}

// A range of rows, both ends included. An empty range has last below first.
interface IconViewRowRange {
	first: number;
	last: number;
}

class IconViewGridGeometry {
	readonly entryCount: number;
	readonly metrics: IconViewGridMetrics;

	constructor(entryCount: number, metrics: IconViewGridMetrics) {
		this.entryCount = entryCount;
		this.metrics = metrics;
	}

	get rowCount(): number {
		return Math.ceil(this.entryCount / this.metrics.columns);
	}

	// Distance from the top of one row to the top of the next.
	get rowStride(): number {
		return this.metrics.rowHeight + this.metrics.rowGap;
	}

	rowOf(position: number): number {
		return Math.floor(position / this.metrics.columns);
	}

	columnOf(position: number): number {
		return position % this.metrics.columns;
	}

	firstEntryOf(row: number): number {
		return row * this.metrics.columns;
	}

	lastEntryOf(row: number): number {
		return Math.min((row + 1) * this.metrics.columns, this.entryCount) - 1;
	}

	// Distance from the top of the content to the top of a row.
	rowTop(row: number): number {
		return this.metrics.paddingTop + row * this.rowStride;
	}

	// Height of one element that takes the place of the given number of rows in the grid.
	// The grid puts a row gap after that element too, so it is one gap shorter than the rows.
	spacerHeight(rows: number): number {
		return rows > 0 ? rows * this.rowStride - this.metrics.rowGap : 0;
	}

	// The number of rows that a view of this height shows at once, at least 1.
	visibleRowCount(viewHeight: number): number {
		return Math.max(1, Math.ceil(viewHeight / this.rowStride));
	}

	// The rows that show between scrollTop and scrollTop + viewHeight, with extraRows more
	// rows above and below them where the grid has them.
	rowRange(
		scrollTop: number,
		viewHeight: number,
		extraRows: number,
	): IconViewRowRange {
		const rowCount = this.rowCount;
		if (rowCount === 0) return { first: 0, last: -1 };

		const offset = scrollTop - this.metrics.paddingTop;
		const firstShown = Math.floor(offset / this.rowStride);
		const lastShown = Math.floor((offset + viewHeight) / this.rowStride);
		const first = Math.min(Math.max(firstShown - extraRows, 0), rowCount - 1);
		const last = Math.min(Math.max(lastShown + extraRows, first), rowCount - 1);
		return { first, last };
	}

	// The last entry of the row at the top of the view. A row counts as there once more
	// than half of it shows.
	lastEntryOfTopRow(scrollTop: number): number {
		const rowCount = this.rowCount;
		if (rowCount === 0) return -1;

		const halfRowShown =
			scrollTop - this.metrics.paddingTop - this.metrics.rowHeight / 2;
		const row = Math.floor(halfRowShown / this.rowStride) + 1;
		return this.lastEntryOf(Math.min(Math.max(row, 0), rowCount - 1));
	}

	// The scroll position that shows the whole row with the least movement from scrollTop.
	scrollTopToShow(row: number, scrollTop: number, viewHeight: number): number {
		const top = this.rowTop(row);
		const bottom = top + this.metrics.rowHeight;
		if (top < scrollTop) return top;
		if (bottom > scrollTop + viewHeight) return bottom - viewHeight;
		return scrollTop;
	}
}
