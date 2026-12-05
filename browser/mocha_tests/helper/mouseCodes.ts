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

// The button and modifier codes of mouse messages come from the document state, which the tests
// leave out. Called in a describe, this gives app the codes of docstate.ts for each test of that
// suite and puts the earlier values back after it.
function useMouseMessageCodes(): void {
	let savedButtons: any;
	let savedModifiers: any;
	beforeEach(function () {
		savedButtons = (app as any).LOButtons;
		savedModifiers = (app as any).UNOModifier;
		(app as any).LOButtons = { left: 1, middle: 2, right: 4 };
		(app as any).UNOModifier = {
			SHIFT: 4096,
			CTRL: 8192,
			ALT: 16384,
			CTRLMAC: 32768,
		};
	});
	afterEach(function () {
		(app as any).LOButtons = savedButtons;
		(app as any).UNOModifier = savedModifiers;
	});
}

// A left click message of the type at (x, y) with the modifier, numbered as the client numbers
// its input.
function numberedLeftClick(
	type: string,
	x: number,
	y: number,
	modifier = 0,
): string {
	return cool.InputSequence.stamp(
		'mouse type=' +
			type +
			' x=' +
			String(x) +
			' y=' +
			String(y) +
			' count=1 buttons=1 modifier=' +
			String(modifier),
	);
}
