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

// A tracked change of the given cells.
function calcTrackedChange(
	id: number,
	version: number,
	type: string,
	range: cool.CalcCellRange,
): cool.CalcChangeEntry {
	return {
		id,
		version,
		content: { type, color: '#ff0000', range },
	};
}

// The tracked changes of a block update.
function calcTrackedChanges(
	changed: cool.CalcChangeEntry[],
	removed: number[] = [],
	allChanges = false,
): cool.CalcBlockTrackedChanges {
	return { allChanges, changed, removed };
}
