/* -*- js-indent-level: 8 -*- */
/*
 * Copyright the Collabora Online contributors.
 *
 * SPDX-License-Identifier: MPL-2.0
 *
 * This Source Code Form is subject to the terms of the Mozilla Public
 * License, v. 2.0. If a copy of the MPL was not distributed with this
 * file, You can obtain one at http://mozilla.org/MPL/2.0/.
 */

describe('CellRangeMarkerSection', function () {
	before(function () {
		// Values mirror browser/src/canvas/CanvasSectionProps.js, which the
		// mocha bundle does not carry.
		app.CSections.CellRangeMarker = {
			name: 'CellRangeMarker',
			zIndex: 9,
			processingOrder: 10,
			drawingOrder: 10,
		};
	});

	/** Get the stored cell ranges of a sheet. */
	const getRanges = function (
		section: CellRangeMarkerSection,
		part: number,
	): SheetCellRanges {
		return section.sectionProperties.sheetCellRanges.get(part);
	};

	it('finds and covers the merged cells of a sheet', function () {
		const section = new CellRangeMarkerSection();

		// Check that nothing is known before the sheet's cell ranges arrive.
		nodeassert.strictEqual(section.hasSheetCellRanges(0), false);
		nodeassert.strictEqual(section.getMergedCellAt(0, 1, 1), null);

		// Store B2:C3 as the only merged cell of the first sheet.
		const mergedCell = new cool.Bounds(
			new cool.Point(1, 1),
			new cool.Point(2, 2),
		);
		section.setSheetCellRanges(0, {
			tables: new Map(),
			sparklineGroups: new Map(),
			mergedCells: new Map([['R2C2', { range: mergedCell }]]),
			dynamicArrays: new Map(),
		});

		// Check the cell it starts in, a cell it covers and a cell outside.
		nodeassert.strictEqual(section.getMergedCellAt(0, 1, 1), mergedCell);
		nodeassert.strictEqual(section.getMergedCellAt(0, 2, 2), mergedCell);
		nodeassert.strictEqual(section.getMergedCellAt(0, 3, 2), null);

		// Check that another sheet is still unknown.
		nodeassert.strictEqual(section.hasSheetCellRanges(1), false);

		// Add E3:F4 and C4:D5 as merged cells
		const mergedCellE3 = new cool.Bounds(
			new cool.Point(4, 2),
			new cool.Point(5, 3),
		); // E3:F4
		const mergedCellC4 = new cool.Bounds(
			new cool.Point(2, 3),
			new cool.Point(3, 4),
		); // C4:D5
		section.setSheetCellRanges(0, {
			tables: new Map(),
			sparklineGroups: new Map(),
			mergedCells: new Map([
				['R2C2', { range: mergedCell }],
				['R3C5', { range: mergedCellE3 }],
				['R4C3', { range: mergedCellC4 }],
			]),
			dynamicArrays: new Map(),
		});

		// A7:B8 does not overlap with any merged cells - it should stay unchanged
		nodeassert.deepStrictEqual(
			section.coverMergedCells(0, [0, 6, 1, 7]), // A7:B8
			[0, 6, 1, 7],
		);

		// A1:B2 should grow over B2:C3 to become A1:C3
		nodeassert.deepStrictEqual(
			section.coverMergedCells(0, [0, 0, 1, 1]), // A1:B2
			[0, 0, 2, 2], // A1:C3
		);

		// A1:B4 should grow over B2:C3 and C4:D5 to become A1:D5
		nodeassert.deepStrictEqual(
			section.coverMergedCells(0, [0, 0, 1, 3]), // A1:B4
			[0, 0, 3, 4], // A1:D5
		);

		// A range on another sheet should stay unchanged regardless
		nodeassert.deepStrictEqual(
			section.coverMergedCells(1, [0, 0, 1, 1]),
			[0, 0, 1, 1],
		);
	});

	it('merges a change into the cell ranges of a sheet', function () {
		const section = new CellRangeMarkerSection();

		// Check that a change to a sheet that is not stored is refused.
		nodeassert.strictEqual(section.mergeSheetInventoryDelta(0, {}), false);

		// Store one entry of each kind for the first sheet.
		const initial = {
			tables: { Table1: { range: [0, 0, 2, 3], editable: true } },
			sparklineGroups: { '{group1}': { ranges: [[7, 0, 7, 1]] } },
			mergedCells: { R1C12: { range: [11, 0, 12, 1] } },
			dynamicArrays: { R10C1: { range: [0, 9, 0, 13], blocked: false } },
		};
		const ranges = CellRangeMarkerSection.toSheetCellRanges(initial);
		section.setSheetCellRanges(0, ranges);

		// Check that each kind is stored as a map, and each range as
		// cool.Bounds.
		nodeassert.ok(getRanges(section, 0).tables instanceof Map);
		nodeassert.deepStrictEqual(getRanges(section, 0).tables.get('Table1'), {
			range: cool.Bounds.toBounds([0, 0], [2, 3]),
			editable: true,
		});
		nodeassert.ok(getRanges(section, 0).sparklineGroups instanceof Map);
		nodeassert.deepStrictEqual(
			getRanges(section, 0).sparklineGroups.get('{group1}'),
			{
				ranges: [cool.Bounds.toBounds([7, 0], [7, 1])],
			},
		);

		// Check that an empty change keeps everything.
		nodeassert.strictEqual(section.mergeSheetInventoryDelta(0, {}), true);
		let expected = CellRangeMarkerSection.toSheetCellRanges(initial);
		nodeassert.deepStrictEqual(getRanges(section, 0), expected);

		// Make Table1 read-only, add Table2 in E1:F2, remove the merged cell,
		// and grow the array to A10:A20.
		let delta = CellRangeMarkerSection.toSheetInventoryDelta({
			tables: {
				Table1: { editable: false },
				Table2: { range: [4, 0, 5, 1], editable: true },
			},
			mergedCells: { R1C12: null },
			dynamicArrays: { R10C1: { range: [0, 9, 0, 19] } },
		});
		nodeassert.strictEqual(section.mergeSheetInventoryDelta(0, delta), true);

		// Check that a changed entry keeps the values that did not change, and
		// that the kind with no change is untouched.
		expected = CellRangeMarkerSection.toSheetCellRanges({
			tables: {
				Table1: { range: [0, 0, 2, 3], editable: false },
				Table2: { range: [4, 0, 5, 1], editable: true },
			},
			sparklineGroups: { '{group1}': { ranges: [[7, 0, 7, 1]] } },
			mergedCells: {},
			dynamicArrays: { R10C1: { range: [0, 9, 0, 19], blocked: false } },
		});
		nodeassert.deepStrictEqual(getRanges(section, 0), expected);

		// Check that a removed entry that is not stored does not fit.
		delta = CellRangeMarkerSection.toSheetInventoryDelta({
			mergedCells: { R1C12: null },
		});
		nodeassert.strictEqual(section.mergeSheetInventoryDelta(0, delta), false);

		// Check that a new entry without all its values does not fit.
		delta = CellRangeMarkerSection.toSheetInventoryDelta({
			dynamicArrays: { R1C3: { blocked: true } },
		});
		nodeassert.strictEqual(section.mergeSheetInventoryDelta(0, delta), false);

		// Check that neither refused change has modified the sheet.
		nodeassert.deepStrictEqual(getRanges(section, 0), expected);
	});

	it('replaces the ranges of a sparkline group as a whole', function () {
		const section = new CellRangeMarkerSection();

		// Store a sparkline group in H1:H2 and a table for the first sheet.
		const ranges = CellRangeMarkerSection.toSheetCellRanges({
			tables: { Table1: { range: [0, 0, 2, 3], editable: true } },
			sparklineGroups: { '{group1}': { ranges: [[7, 0, 7, 1]] } },
		});
		section.setSheetCellRanges(0, ranges);

		// Replace the range of the group with another range, H1:H4.
		let delta = CellRangeMarkerSection.toSheetInventoryDelta({
			sparklineGroups: { '{group1}': { ranges: [[7, 0, 7, 3]] } },
		});
		nodeassert.strictEqual(section.mergeSheetInventoryDelta(0, delta), true);

		// Check that only the sparkline group has changed.
		let expected = CellRangeMarkerSection.toSheetCellRanges({
			tables: { Table1: { range: [0, 0, 2, 3], editable: true } },
			sparklineGroups: { '{group1}': { ranges: [[7, 0, 7, 3]] } },
		});
		nodeassert.deepStrictEqual(getRanges(section, 0), expected);

		// Replace the one range of the group with two ranges, H1:H2 and J1:J2.
		delta = CellRangeMarkerSection.toSheetInventoryDelta({
			sparklineGroups: {
				'{group1}': {
					ranges: [
						[7, 0, 7, 1],
						[9, 0, 9, 1],
					],
				},
			},
		});
		nodeassert.strictEqual(section.mergeSheetInventoryDelta(0, delta), true);

		// Check that the group holds both ranges, and nothing else has changed.
		expected = CellRangeMarkerSection.toSheetCellRanges({
			tables: { Table1: { range: [0, 0, 2, 3], editable: true } },
			sparklineGroups: {
				'{group1}': {
					ranges: [
						[7, 0, 7, 1],
						[9, 0, 9, 1],
					],
				},
			},
		});
		nodeassert.deepStrictEqual(getRanges(section, 0), expected);

		// Replace the two ranges of the group with one range, J1:J4.
		delta = CellRangeMarkerSection.toSheetInventoryDelta({
			sparklineGroups: { '{group1}': { ranges: [[9, 0, 9, 3]] } },
		});
		nodeassert.strictEqual(section.mergeSheetInventoryDelta(0, delta), true);

		// Check that the group holds only that range, and nothing else has
		// changed.
		expected = CellRangeMarkerSection.toSheetCellRanges({
			tables: { Table1: { range: [0, 0, 2, 3], editable: true } },
			sparklineGroups: { '{group1}': { ranges: [[9, 0, 9, 3]] } },
		});
		nodeassert.deepStrictEqual(getRanges(section, 0), expected);
	});
});
