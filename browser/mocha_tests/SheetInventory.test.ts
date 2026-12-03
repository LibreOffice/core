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

describe('SheetInventory', function () {
	it('stores the inventory of each sheet', function () {
		const documentInventory = new DocumentInventory();

		// Check that nothing is known before the sheet's inventory arrives.
		nodeassert.strictEqual(documentInventory.hasSheet('{id-1}'), false);
		nodeassert.strictEqual(documentInventory.getSheet('{id-1}'), undefined);

		// Check that a sheet without an id has no inventory.
		nodeassert.strictEqual(documentInventory.hasSheet(undefined), false);
		nodeassert.strictEqual(documentInventory.getSheet(undefined), undefined);

		// Store an inventory for the first sheet.
		const inventory = SheetInventory.fromPlainObject({
			mergedCells: { R2C2: { range: [1, 1, 2, 2] } },
		});
		documentInventory.setSheet('{id-1}', inventory);
		nodeassert.strictEqual(documentInventory.hasSheet('{id-1}'), true);
		nodeassert.strictEqual(documentInventory.getSheet('{id-1}'), inventory);

		// Check that another sheet is still unknown.
		nodeassert.strictEqual(documentInventory.hasSheet('{id-2}'), false);

		// Drop the first sheet, then every sheet.
		documentInventory.setSheet('{id-2}', new SheetInventory());
		documentInventory.clearSheet('{id-1}');
		nodeassert.strictEqual(documentInventory.hasSheet('{id-1}'), false);
		nodeassert.strictEqual(documentInventory.hasSheet('{id-2}'), true);
		documentInventory.clear();
		nodeassert.strictEqual(documentInventory.hasSheet('{id-2}'), false);
	});

	it('keeps the inventories of the sheets that the document still has', function () {
		const documentInventory = new DocumentInventory();
		const inventory1 = new SheetInventory();
		const inventory2 = new SheetInventory();
		documentInventory.setSheet('{id-1}', inventory1);
		documentInventory.setSheet('{id-2}', inventory2);

		// Pass a list that contains both id-1 and id-2. No sheets should get
		// removed.  id-3 should just be ignored.  Ordering of the IDs is not
		// significant.
		documentInventory.updateSheets(['{id-2}', '{id-1}', '{id-3}']);
		nodeassert.strictEqual(documentInventory.getSheet('{id-1}'), inventory1);
		nodeassert.strictEqual(documentInventory.getSheet('{id-2}'), inventory2);
		nodeassert.strictEqual(documentInventory.hasSheet('{id-3}'), false);

		// This should delete the first sheet.
		documentInventory.updateSheets(['{id-2}', '{id-3}']);
		nodeassert.strictEqual(documentInventory.hasSheet('{id-1}'), false);
		nodeassert.strictEqual(documentInventory.getSheet('{id-2}'), inventory2);
	});

	it('finds and covers the merged cells of a sheet', function () {
		// Store B2:C3 as the only merged cell.
		let inventory = SheetInventory.fromPlainObject({
			mergedCells: { R2C2: { range: [1, 1, 2, 2] } },
		});

		// Check the cell it starts in, a cell it covers and a cell outside.
		const mergedCell = cool.Bounds.toBounds([1, 1], [2, 2]);
		nodeassert.deepStrictEqual(inventory.getMergedCellAt(1, 1), mergedCell);
		nodeassert.deepStrictEqual(inventory.getMergedCellAt(2, 2), mergedCell);
		nodeassert.strictEqual(inventory.getMergedCellAt(3, 2), null);

		// Add E3:F4 and C4:D5 as merged cells
		inventory = SheetInventory.fromPlainObject({
			mergedCells: {
				R2C2: { range: [1, 1, 2, 2] },
				R3C5: { range: [4, 2, 5, 3] }, // E3:F4
				R4C3: { range: [2, 3, 3, 4] }, // C4:D5
			},
		});

		// A7:B8 does not overlap with any merged cells - it should stay unchanged
		nodeassert.deepStrictEqual(
			inventory.coverMergedCells([0, 6, 1, 7]), // A7:B8
			[0, 6, 1, 7],
		);

		// A1:B2 should grow over B2:C3 to become A1:C3
		nodeassert.deepStrictEqual(
			inventory.coverMergedCells([0, 0, 1, 1]), // A1:B2
			[0, 0, 2, 2], // A1:C3
		);

		// A1:B4 should grow over B2:C3 and C4:D5 to become A1:D5
		nodeassert.deepStrictEqual(
			inventory.coverMergedCells([0, 0, 1, 3]), // A1:B4
			[0, 0, 3, 4], // A1:D5
		);
	});

	it('finds the dynamic array at a cell', function () {
		// Store an expanded array in A1:A3 and a blocked one that needs D1:D3.
		const inventory = SheetInventory.fromPlainObject({
			dynamicArrays: {
				R1C1: { range: [0, 0, 0, 2], blocked: false },
				R1C4: { range: [3, 0, 3, 2], blocked: true },
			},
		});
		const expanded = {
			range: cool.Bounds.toBounds([0, 0], [0, 2]),
			blocked: false,
		};
		const blocked = {
			range: cool.Bounds.toBounds([3, 0], [3, 2]),
			blocked: true,
		};

		// Check the first, an inner and the last cell of the expanded array.
		nodeassert.deepStrictEqual(inventory.getDynamicArrayAt([0, 0]), expanded);
		nodeassert.deepStrictEqual(inventory.getDynamicArrayAt([0, 1]), expanded);
		nodeassert.deepStrictEqual(inventory.getDynamicArrayAt([0, 2]), expanded);

		// Check the cells next to it and below it.
		nodeassert.strictEqual(inventory.getDynamicArrayAt([1, 1]), undefined);
		nodeassert.strictEqual(inventory.getDynamicArrayAt([0, 3]), undefined);

		// Check that the blocked array is found at its origin only.
		nodeassert.deepStrictEqual(inventory.getDynamicArrayAt([3, 0]), blocked);
		nodeassert.strictEqual(inventory.getDynamicArrayAt([3, 1]), undefined);
		nodeassert.strictEqual(inventory.getDynamicArrayAt([3, 2]), undefined);
	});

	it('merges a delta into the inventory of a sheet', function () {
		// Create an inventory with one entry of each kind.
		const initial = {
			tables: { Table1: { range: [0, 0, 2, 3], editable: true } },
			sparklineGroups: { '{group1}': { ranges: [[7, 0, 7, 1]] } },
			mergedCells: { R1C12: { range: [11, 0, 12, 1] } },
			dynamicArrays: { R10C1: { range: [0, 9, 0, 13], blocked: false } },
		};
		const inventory = SheetInventory.fromPlainObject(initial);

		// Check that each kind is stored as a map, and each range as
		// cool.Bounds.
		nodeassert.ok(inventory.tables instanceof Map);
		nodeassert.deepStrictEqual(inventory.tables.get('Table1'), {
			range: cool.Bounds.toBounds([0, 0], [2, 3]),
			editable: true,
		});
		nodeassert.ok(inventory.sparklineGroups instanceof Map);
		nodeassert.deepStrictEqual(inventory.sparklineGroups.get('{group1}'), {
			ranges: [cool.Bounds.toBounds([7, 0], [7, 1])],
		});

		// Check that an empty change keeps everything.
		nodeassert.strictEqual(inventory.merge({}), true);
		let expected = SheetInventory.fromPlainObject(initial);
		nodeassert.deepStrictEqual(inventory, expected);

		// Make Table1 read-only, add Table2 in E1:F2, remove the merged cell,
		// and grow the array to A10:A20.
		let delta = SheetInventory.deltaFromPlainObject({
			tables: {
				Table1: { editable: false },
				Table2: { range: [4, 0, 5, 1], editable: true },
			},
			mergedCells: { R1C12: null },
			dynamicArrays: { R10C1: { range: [0, 9, 0, 19] } },
		});
		nodeassert.strictEqual(inventory.merge(delta), true);

		// Check that a changed entry keeps the values that did not change, and
		// that the kind with no change is untouched.
		expected = SheetInventory.fromPlainObject({
			tables: {
				Table1: { range: [0, 0, 2, 3], editable: false },
				Table2: { range: [4, 0, 5, 1], editable: true },
			},
			sparklineGroups: { '{group1}': { ranges: [[7, 0, 7, 1]] } },
			mergedCells: {},
			dynamicArrays: { R10C1: { range: [0, 9, 0, 19], blocked: false } },
		});
		nodeassert.deepStrictEqual(inventory, expected);

		// Check that a removed entry that is not stored does not fit.
		delta = SheetInventory.deltaFromPlainObject({
			mergedCells: { R1C12: null },
		});
		nodeassert.strictEqual(inventory.merge(delta), false);

		// Check that a new entry without all its values does not fit.
		delta = SheetInventory.deltaFromPlainObject({
			dynamicArrays: { R1C3: { blocked: true } },
		});
		nodeassert.strictEqual(inventory.merge(delta), false);

		// Check that neither refused change has modified the inventory.
		nodeassert.deepStrictEqual(inventory, expected);
	});

	it('replaces the ranges of a sparkline group as a whole', function () {
		// Create an inventory with a sparkline group in H1:H2 and a table.
		const inventory = SheetInventory.fromPlainObject({
			tables: { Table1: { range: [0, 0, 2, 3], editable: true } },
			sparklineGroups: { '{group1}': { ranges: [[7, 0, 7, 1]] } },
		});

		// Replace the range of the group with another range, H1:H4.
		let delta = SheetInventory.deltaFromPlainObject({
			sparklineGroups: { '{group1}': { ranges: [[7, 0, 7, 3]] } },
		});
		nodeassert.strictEqual(inventory.merge(delta), true);

		// Check that only the sparkline group has changed.
		let expected = SheetInventory.fromPlainObject({
			tables: { Table1: { range: [0, 0, 2, 3], editable: true } },
			sparklineGroups: { '{group1}': { ranges: [[7, 0, 7, 3]] } },
		});
		nodeassert.deepStrictEqual(inventory, expected);

		// Replace the one range of the group with two ranges, H1:H2 and J1:J2.
		delta = SheetInventory.deltaFromPlainObject({
			sparklineGroups: {
				'{group1}': {
					ranges: [
						[7, 0, 7, 1],
						[9, 0, 9, 1],
					],
				},
			},
		});
		nodeassert.strictEqual(inventory.merge(delta), true);

		// Check that the group holds both ranges, and nothing else has changed.
		expected = SheetInventory.fromPlainObject({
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
		nodeassert.deepStrictEqual(inventory, expected);

		// Replace the two ranges of the group with one range, J1:J4.
		delta = SheetInventory.deltaFromPlainObject({
			sparklineGroups: { '{group1}': { ranges: [[9, 0, 9, 3]] } },
		});
		nodeassert.strictEqual(inventory.merge(delta), true);

		// Check that the group holds only that range, and nothing else has
		// changed.
		expected = SheetInventory.fromPlainObject({
			tables: { Table1: { range: [0, 0, 2, 3], editable: true } },
			sparklineGroups: { '{group1}': { ranges: [[9, 0, 9, 3]] } },
		});
		nodeassert.deepStrictEqual(inventory, expected);
	});
});
