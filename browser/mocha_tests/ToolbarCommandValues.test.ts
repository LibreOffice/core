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

describe('The values of the toolbar commands in a document window', function () {
	let page: DocumentPage;

	beforeEach(async function () {
		this.timeout(60000);
		page = await openDocumentPage(this, 'text');
		// The server tells the permission right after the load.
		page.serverSays('perm: edit');
		await page.waitFor(() => page.map.isEditMode(), 'edit mode');
	});

	afterEach(function () {
		if (!page) return;
		nodeassert.deepEqual(page.errors, [], 'the page reported no errors');
		page.close();
	});

	function fontListRequests(): number {
		return page.sent.filter(
			(message) => message === 'commandvalues command=.uno:CharFontName',
		).length;
	}

	it('a document load asks for the font list once', function () {
		nodeassert.equal(fontListRequests(), 1);
	});

	it('going back to edit asks for the font list again once it has arrived', async function () {
		this.timeout(10000);
		page.serverSays(
			'commandvalues: {"commandName":".uno:CharFontName","commandValues":{"Liberation Serif":[]}}',
		);
		await page.waitFor(
			() => page.map._docLayer._toolbarCommandValues['.uno:CharFontName'],
			'the font list',
		);

		// The user switches to viewing, and then back to editing.
		page.map.setPermission('readonly');
		await page.waitFor(() => !page.map.isEditMode(), 'read-only mode');
		page.map.setPermission('edit');
		await page.waitFor(() => page.map.isEditMode(), 'edit mode');

		nodeassert.equal(fontListRequests(), 2);
	});
});
