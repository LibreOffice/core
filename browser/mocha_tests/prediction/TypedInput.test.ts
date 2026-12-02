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

describe('Typed input prediction', function () {
	let savedInstance: any;
	let savedError: any;
	let logged: unknown[][];

	beforeEach(function () {
		savedInstance = (RenderManager as any)._instance;
		savedError = app.console.error;
		logged = [];
		app.console.error = (...args: unknown[]) => {
			logged.push(args);
		};
	});
	afterEach(function () {
		(RenderManager as any)._instance = savedInstance;
		app.console.error = savedError;
	});

	it('reports a failed prediction as a change not predicted, and logs it', function () {
		(RenderManager as any)._instance = {
			predictTextInsert: () => {
				throw new Error('broken tree');
			},
			predictTextDelete: () => {
				throw new Error('broken tree');
			},
		};

		nodeassert.strictEqual(RenderManager.predictTextInsert('a'), false);
		nodeassert.strictEqual(RenderManager.predictTextDelete(1, 0), false);
		nodeassert.strictEqual(logged.length, 2);
	});
});
