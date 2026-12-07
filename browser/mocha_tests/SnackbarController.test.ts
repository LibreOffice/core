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

describe('The snackbars of a page', function () {
	afterEach(function () {
		closeAllDialogs();
	});

	it('a snackbar asked for before the page has its dialog control leaves later snackbars free to show', function () {
		const map = setUpDialogPage();
		const control = map.jsdialog;

		// The page before its UI starts: no dialog control listens for jsdialog messages.
		map.off('jsdialog', control.onJSDialog, control);
		map.jsdialog = undefined;
		JSDialog.SnackbarController.showSnackbar('first', null, null, -1);
		drainLayout();
		nodeassert.equal(JSDialog.SnackbarController.hasSnackbar('first'), false);

		map.on('jsdialog', control.onJSDialog, control);
		map.jsdialog = control;
		JSDialog.SnackbarController.showSnackbar('second', null, null, -1);
		drainLayout();
		const snackbar = document.getElementById('snackbar');
		nodeassert.notEqual(snackbar, null);
		nodeassert.equal(snackbar.textContent.includes('second'), true);
	});
});
