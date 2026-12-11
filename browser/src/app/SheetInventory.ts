// @ts-strict-ignore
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

/**
 * One styled table of a sheet, and whether its cells can be edited.
 */
interface StyledTableRange {
	range: cool.Bounds;
	editable: boolean;
}

/**
 * One sparkline group of a sheet: the cells it covers.
 */
interface SparklineGroupRanges {
	ranges: cool.Bounds[];
}

/**
 * One merged cell of a sheet: the range it covers.
 */
interface MergedCellRange {
	range: cool.Bounds;
}

/**
 * One dynamic array of a sheet: the range its result fills, or needs when it
 * is blocked.
 */
interface DynamicArrayRange {
	range: cool.Bounds;
	blocked: boolean;
}

/**
 * The changed entries of one kind. A new entry holds all its values, a
 * changed entry only the changed ones, and null removes the entry.
 */
type InventoryEntryChanges<Entry> = Map<string, Partial<Entry> | null>;

/**
 * A change to the inventory of a sheet. A kind with no change is left out.
 */
interface SheetInventoryDelta {
	tables?: InventoryEntryChanges<StyledTableRange>;
	sparklineGroups?: InventoryEntryChanges<SparklineGroupRanges>;
	mergedCells?: InventoryEntryChanges<MergedCellRange>;
	dynamicArrays?: InventoryEntryChanges<DynamicArrayRange>;
}

/**
 * Client-side cache of special cell ranges on a sheet that we may need to
 * highlight when the cursor is on them. Each kind is kept by the key that
 * the engine gives an entry: the name of a table, the UUID of a sparkline
 * group, the origin of a merged cell or of a dynamic array.
 */
class SheetInventory {
	public tables = new Map<string, StyledTableRange>();
	public sparklineGroups = new Map<string, SparklineGroupRanges>();
	public mergedCells = new Map<string, MergedCellRange>();
	public dynamicArrays = new Map<string, DynamicArrayRange>();

	/**
	 * Read a source sheet inventory in plain object form and convert it into
	 * a sheet inventory, with a Map per kind. It also converts range values
	 * into cool.Bounds. A kind that the source does not hold stays empty.
	 */
	public static fromPlainObject(source: any): SheetInventory {
		const converted = SheetInventory.convertKinds(source);

		const inventory = new SheetInventory();
		if (converted.tables) inventory.tables = converted.tables;
		if (converted.sparklineGroups)
			inventory.sparklineGroups = converted.sparklineGroups;
		if (converted.mergedCells) inventory.mergedCells = converted.mergedCells;
		if (converted.dynamicArrays)
			inventory.dynamicArrays = converted.dynamicArrays;
		return inventory;
	}

	/**
	 * Convert a delta of a sheet inventory in plain object form in the same
	 * way. A kind that the source does not hold is left out, and a removed
	 * entry stays null.
	 */
	public static deltaFromPlainObject(source: any): SheetInventoryDelta {
		return SheetInventory.convertKinds(source);
	}

	/**
	 * Convert each kind that the source holds into a Map of its entries.
	 */
	private static convertKinds(source: any): any {
		const kinds = ['tables', 'sparklineGroups', 'mergedCells', 'dynamicArrays'];
		const converted: any = {};
		for (const kind of kinds) {
			if (!source[kind]) continue;

			converted[kind] = new Map();
			for (const [key, entry] of Object.entries(source[kind])) {
				const values = SheetInventory.convertEntry(entry);
				converted[kind].set(key, values);
			}
		}
		return converted;
	}

	/**
	 * Convert the values of an entry. A cell range becomes cool.Bounds, and
	 * any other value is kept. A delta holds null for a removed entry.
	 */
	private static convertEntry(entry: any): any {
		if (entry === null) return null;

		// Convert a cell range sent as [col1, row1, col2, row2].
		const toBounds = function (cellRange: number[]): cool.Bounds {
			const startCell = [cellRange[0], cellRange[1]];
			const endCell = [cellRange[2], cellRange[3]];
			return cool.Bounds.toBounds(startCell, endCell);
		};

		const values: any = {};
		for (const [name, value] of Object.entries(entry)) {
			if (name === 'range') values.range = toBounds(value as number[]);
			else if (name === 'ranges')
				values.ranges = (value as number[][]).map(toBounds);
			else values[name] = value;
		}
		return values;
	}

	/**
	 * Merge a delta into this inventory. Returns false when the delta does
	 * not fit what is stored; the sheet must then be fetched again.
	 */
	public merge(delta: SheetInventoryDelta): boolean {
		const merge = SheetInventory.mergeEntries;
		const merged =
			merge(this.tables, delta.tables, ['range', 'editable']) &&
			merge(this.sparklineGroups, delta.sparklineGroups, ['ranges']) &&
			merge(this.mergedCells, delta.mergedCells, ['range']) &&
			merge(this.dynamicArrays, delta.dynamicArrays, ['range', 'blocked']);

		return merged;
	}

	/**
	 * Merge the changed entries of one kind into the stored ones. Returns
	 * false for a new entry that lacks one of its values, and for a removed
	 * entry that is not stored.
	 */
	private static mergeEntries<Entry>(
		entries: Map<string, Entry>,
		changes: InventoryEntryChanges<Entry> | undefined,
		valueNames: (keyof Entry)[],
	): boolean {
		// Skip a kind that has no change.
		if (!changes) return true;

		for (const [key, change] of changes) {
			if (change === null) {
				// Remove the entry. It must be one that is stored.
				if (!entries.delete(key)) return false;
				continue;
			}

			const entry = entries.get(key);
			if (entry) {
				// Copy each changed value to the stored entry, and keep
				// its other values.
				for (const name of valueNames) {
					if (change[name] !== undefined) entry[name] = change[name];
				}
				continue;
			}

			// Add a new entry. It must hold every value.
			const isWhole = valueNames.every((name) => change[name] !== undefined);
			if (!isWhole) return false;
			entries.set(key, change as Entry);
		}

		return true;
	}

	/**
	 * Get the merged cell that contains a cell, or null when there is none.
	 */
	public getMergedCellAt(col: number, row: number): cool.Bounds | null {
		for (const mergedCell of this.mergedCells.values()) {
			if (mergedCell.range.contains([col, row])) return mergedCell.range;
		}
		return null;
	}

	/**
	 * Extend a cell range, as [startCol, startRow, endCol, endRow], to
	 * account for every merged cell that it touches.
	 */
	public coverMergedCells(cellRange: number[]): number[] {
		// Growing over one merged cell may reach another one.
		const covered = new cool.Bounds(
			new cool.Point(cellRange[0], cellRange[1]),
			new cool.Point(cellRange[2], cellRange[3]),
		);

		// NB: This can potentially become a bottleneck when the number of
		// merged cell areas grows.
		for (let extended = true; extended;) {
			extended = false;
			for (const mergedCell of this.mergedCells.values()) {
				const range = mergedCell.range;
				if (!covered.intersects(range)) continue;
				if (covered.contains(range)) continue;

				covered.extend(range.min);
				covered.extend(range.max);
				extended = true;
			}
		}
		return [covered.min.x, covered.min.y, covered.max.x, covered.max.y];
	}

	/**
	 * Get the ranges of the sparkline group that contains a cell, given as
	 * [col, row], or undefined when there is none.
	 */
	public getSparklineGroupAt(cell: number[]): cool.Bounds[] | undefined {
		for (const group of this.sparklineGroups.values()) {
			if (group.ranges.some((range) => range.contains(cell)))
				return group.ranges;
		}
		return undefined;
	}

	/**
	 * Get the dynamic array at a cell, given as [col, row], or undefined when
	 * there is none. A blocked array is found at its origin only, because its
	 * other cells belong to what blocks it.
	 */
	public getDynamicArrayAt(cell: number[]): DynamicArrayRange | undefined {
		for (const dynamicArray of this.dynamicArrays.values()) {
			if (dynamicArray.blocked) {
				const origin = dynamicArray.range.min;
				if (origin.x === cell[0] && origin.y === cell[1]) return dynamicArray;
				continue;
			}

			if (dynamicArray.range.contains(cell)) return dynamicArray;
		}
		return undefined;
	}
}

/**
 * The sheet inventories that the client holds, by the id of the sheet. The
 * id is the UUID that the engine generates for a sheet, and it stays with
 * the sheet when the sheet moves to another index.
 */
class DocumentInventory {
	private sheets = new Map<string, SheetInventory>();

	/** Store the inventory of a sheet, replacing the one stored before. */
	public setSheet(partId: string, inventory: SheetInventory) {
		this.sheets.set(partId, inventory);
	}

	/** Get the stored inventory of a sheet, or undefined when it has none. */
	public getSheet(partId: string | undefined): SheetInventory | undefined {
		if (partId === undefined) return undefined;
		return this.sheets.get(partId);
	}

	/** Test whether the inventory of a sheet is stored. */
	public hasSheet(partId: string | undefined): boolean {
		if (partId === undefined) return false;
		return this.sheets.has(partId);
	}

	/** Drop the stored inventory of a sheet. */
	public clearSheet(partId: string) {
		this.sheets.delete(partId);
	}

	/** Drop the stored inventory of every sheet. */
	public clear() {
		this.sheets.clear();
	}

	/**
	 * Update the stored sheet inventories to only those listed in partIds.
	 * Any sheet inventories whose IDs are not listed get dropped.
	 */
	public updateSheets(partIds: string[]) {
		const kept = new Set<string>(partIds);
		const stored = Array.from(this.sheets.keys());
		for (const partId of stored) {
			if (!kept.has(partId)) this.sheets.delete(partId);
		}
	}
}
