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

describe('GlidePace', function () {
	// Each test starts long after the one before, so its first key comes after a pause.
	let start = 0;
	beforeEach(function () {
		start += 100000;
	});

	// Presses keys at the times, in milliseconds after the start of the test.
	function type(times: Array<number>): void {
		for (const time of times) GlidePace.keyWentDown(start + time);
	}

	it('glides for the usual time after a pause', function () {
		type([0]);
		nodeassert.strictEqual(GlidePace.durationAt(start + 10), Cursor.glideTime);
	});

	it('glides for half the time between keys while typing quickly', function () {
		type([0, 80, 160, 240]);
		nodeassert.strictEqual(GlidePace.durationAt(start + 245), 40);
	});

	it('follows the typing when it gets faster', function () {
		type([0, 100, 200, 260, 320, 380, 440]);
		const duration = GlidePace.durationAt(start + 445);
		nodeassert.ok(duration < 35, 'glide of ' + duration + 'ms');
	});

	it('still glides for two frames at the speed of key repeat', function () {
		type([0, 33, 66, 99, 132, 165]);
		nodeassert.strictEqual(GlidePace.durationAt(start + 170), 30);
	});

	it('glides for the usual time again when the typing stops', function () {
		type([0, 50, 100, 150]);
		nodeassert.strictEqual(GlidePace.durationAt(start + 800), Cursor.glideTime);
		type([1000]);
		nodeassert.strictEqual(
			GlidePace.durationAt(start + 1005),
			Cursor.glideTime,
		);
	});

	it('never glides for longer than the usual time', function () {
		type([0, 400]);
		nodeassert.strictEqual(GlidePace.durationAt(start + 405), Cursor.glideTime);
	});
});
