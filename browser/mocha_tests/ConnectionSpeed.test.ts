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

describe('ConnectionSpeed', function () {
	const assert = require('assert');

	beforeEach(function () {
		ConnectionSpeed.forget();
	});

	it('counts as fast enough before anything was measured', function () {
		assert.strictEqual(ConnectionSpeed.roundTrip(0), null);
		assert.strictEqual(ConnectionSpeed.isSlowerThan(250, 0), false);
	});

	it('measures a change from going out to its answer', function () {
		ConnectionSpeed.changeSent(1, 1000);
		ConnectionSpeed.changesAnswered(1, 1300);
		assert.strictEqual(ConnectionSpeed.roundTrip(1300), 300);
		assert.strictEqual(ConnectionSpeed.isSlowerThan(250, 1300), true);
		assert.strictEqual(ConnectionSpeed.isSlowerThan(400, 1300), false);
	});

	it('takes one answer for several changes as the round trip of the newest', function () {
		ConnectionSpeed.changeSent(1, 1000);
		ConnectionSpeed.changeSent(2, 1100);
		ConnectionSpeed.changesAnswered(2, 1200);
		assert.strictEqual(ConnectionSpeed.roundTrip(1200), 100);
	});

	it('lets one late answer among quick ones count for little', function () {
		const roundTrips = [100, 120, 2000, 110, 90];
		roundTrips.forEach((roundTrip, at) => {
			ConnectionSpeed.changeSent(at + 1, at * 10000);
			ConnectionSpeed.changesAnswered(at + 1, at * 10000 + roundTrip);
		});
		assert.strictEqual(ConnectionSpeed.roundTrip(50000), 110);
	});

	it('stays fast while a change waits for an answer that may never come', function () {
		ConnectionSpeed.changeSent(1, 0);
		ConnectionSpeed.changesAnswered(1, 100);
		ConnectionSpeed.changeSent(2, 1000);
		assert.strictEqual(ConnectionSpeed.isSlowerThan(250, 5000), false);
	});

	it('stops waiting for a change that never got an answer', function () {
		ConnectionSpeed.changeSent(1, 0);
		assert.strictEqual(ConnectionSpeed.roundTrip(40000), null);
	});
});
