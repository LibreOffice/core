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

describe('The modes of a handle', function () {
	// a handle with the given number of modes, the first in use
	function handleWith(count: number): HandleModes & { inUse: number } {
		const entries: HandleMode[] = [];
		for (let index = 0; index < count; ++index)
			entries.push({ id: String(index), text: String(index), draw: () => '' });
		const handle = {
			inUse: 0,
			entries: () => entries,
			current: () => handle.inUse,
			choose: (index: number) => {
				handle.inUse = index;
			},
		};
		return handle;
	}

	it('a click goes on to the next mode, after the last back to the first', function () {
		const handle = handleWith(3);
		const seen: number[] = [];
		for (let click = 0; click < 4; ++click) {
			ModeChooser.next(handle);
			seen.push(handle.inUse);
		}
		nodeassert.deepStrictEqual(seen, [1, 2, 0, 1]);
	});

	it('a handle with one mode stays in it', function () {
		const handle = handleWith(1);
		ModeChooser.next(handle);
		nodeassert.strictEqual(handle.inUse, 0);
	});

	it('the handle that turns in 3D has a mode for each pair of axes, the pair in use current', function () {
		const saved = Turn3DInteraction.pairInUse;
		try {
			const ids = Turn3DInteraction.modes
				.entries()
				.map((mode: HandleMode) => mode.id);
			nodeassert.deepStrictEqual(ids, ['yx', 'zx', 'yz']);
			Turn3DInteraction.pairInUse = 0;
			Turn3DInteraction.switchThePair();
			nodeassert.strictEqual(Turn3DInteraction.modes.current(), 1);
		} finally {
			Turn3DInteraction.pairInUse = saved;
		}
	});
});
