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

describe('Reload after the document changed in storage', function () {
	let page: DocumentPage;
	let snackbars: string[];

	before(async function () {
		this.timeout(60000);
		page = await openDocumentPage(this, 'text');
		snackbars = [];
		const uiManager = page.map.uiManager;
		const showSnackbar = uiManager.showSnackbar.bind(uiManager);
		uiManager.showSnackbar = (label: string, ...rest: any[]) => {
			snackbars.push(label);
			return showSnackbar(label, ...rest);
		};
	});

	after(function () {
		page?.close();
	});

	it('the user is told why the document reloaded, once the new version is loaded', async function () {
		page.serverSays('close: documentconflict');
		await page.waitFor(
			() => !page.window.app.socket.connected(),
			'the page to close its socket',
		);
		nodeassert.deepEqual(snackbars, [], 'no notice while the document reloads');

		// The reconnect loads the document again.
		page.map.fire('docloaded', { status: true });
		nodeassert.deepEqual(snackbars, [
			'Document has been changed in storage, so it was reloaded with the new version.',
		]);

		// A later load of the same page is not explained again.
		page.map.fire('docloaded', { status: true });
		nodeassert.equal(snackbars.length, 1);
		nodeassert.deepEqual(page.errors, [], 'the page reported no errors');
	});

	it('the user is told once when the server reports the change twice before the load', function () {
		snackbars.length = 0;
		// The page closed its socket for the reload, so the messages go to its handler.
		const socket = page.window.app.socket;
		socket._onMessage({ textMsg: 'close: documentconflict' });
		socket._onMessage({ textMsg: 'close: documentconflict' });
		page.map.fire('docloaded', { status: true });
		nodeassert.equal(snackbars.length, 1);
	});
});
