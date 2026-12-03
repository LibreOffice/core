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

describe('Whether a page edits a remote document itself', function () {
	let page: DocumentPage;
	let pageRemoteInfo: any;
	let pageSwitchedToServer: any;

	before(async function () {
		this.timeout(60000);
		page = await openDocumentPage(this, 'text');
	});

	after(function () {
		page?.close();
	});

	beforeEach(function () {
		pageRemoteInfo = page.window._codaRemoteInfo;
		pageSwitchedToServer = page.window.collab.switchedToServer;
	});

	afterEach(function () {
		page.window._codaRemoteInfo = pageRemoteInfo;
		page.window.collab.switchedToServer = pageSwitchedToServer;
	});

	it('is false for a page with no remote document', function () {
		delete page.window._codaRemoteInfo;
		nodeassert.strictEqual(page.window.collab.isLocalEdit(), false);
	});

	it('is true for a page with a remote document', function () {
		page.window._codaRemoteInfo = { wopiSrc: 'https://host/wopi/files/1' };
		nodeassert.strictEqual(page.window.collab.isLocalEdit(), true);
	});

	it('is false after the server took over the editing', function () {
		page.window._codaRemoteInfo = { wopiSrc: 'https://host/wopi/files/1' };
		page.window.collab.switchedToServer = true;
		nodeassert.strictEqual(page.window.collab.isLocalEdit(), false);
	});
});
