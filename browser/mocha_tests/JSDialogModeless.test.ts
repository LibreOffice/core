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

describe('A dialog that stays open', function () {
	function dialogOfType(type: string): any {
		return {
			jsontype: 'dialog',
			action: 'create',
			id: 'test-' + type,
			type: type,
			title: 'Test',
			children: [],
		};
	}

	// the title bar is dragged by Hammer, which the tests do without
	let savedHammer: any;
	beforeEach(function () {
		savedHammer = (globalThis as any).Hammer;
		const hammer: any = function () {
			return { add: () => {}, on: () => {} };
		};
		hammer.Pan = function () {};
		(globalThis as any).Hammer = hammer;
	});

	afterEach(function () {
		closeAllDialogs();
		(globalThis as any).Hammer = savedHammer;
	});

	it('lets the commands through, as on the desktop', function () {
		const map = setUpDialogPage();
		map.jsdialog.onJSDialog({
			data: dialogOfType('modelessdialog'),
			callback: () => {},
		});
		drainLayout();

		nodeassert.strictEqual(map.jsdialog.hasDialogOpened(), true, 'it is open');
		nodeassert.strictEqual(
			map.jsdialog.hasBlockingDialogOpened(),
			false,
			'it blocks',
		);
	});

	it('a dialog that does not stay open keeps them back', function () {
		const map = setUpDialogPage();
		map.jsdialog.onJSDialog({
			data: dialogOfType('dialog'),
			callback: () => {},
		});
		drainLayout();

		nodeassert.strictEqual(
			map.jsdialog.hasBlockingDialogOpened(),
			true,
			'it blocks',
		);
	});
});
