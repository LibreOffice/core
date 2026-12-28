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

describe('Screen reader announcement of users who join and leave', function () {
	const me =
		'{"id":1,"userid":"test","username":"Test User","readonly":"0","parked":"false","color":0}';
	const ana =
		'{"id":2,"userid":"ana","username":"Ana <b>","readonly":"0","parked":"false","color":255}';

	let page: DocumentPage;

	before(async function () {
		this.timeout(60000);
		page = await openDocumentPage(this, 'text');
	});

	after(function () {
		page?.close();
	});

	afterEach(function () {
		nodeassert.deepEqual(page.errors, [], 'the page reported no errors');
	});

	// The texts that the live regions of the page hold for a screen reader.
	function announcements(): string[] {
		return Array.from(page.window.document.querySelectorAll('[aria-live]'))
			.map((region: any) => region.textContent)
			.filter((text: string) => text.includes('Ana'));
	}

	it('the region for the messages is there, and empty, before anyone joins', function () {
		const region = page.window.document.getElementById('user-list-live-region');
		nodeassert.ok(region, 'the page has the region');
		nodeassert.equal(region.getAttribute('role'), 'status');
		nodeassert.equal(region.getAttribute('aria-live'), 'polite');
		nodeassert.equal(region.textContent, '');
	});

	it('a user who joins and leaves is announced once each time', async function () {
		page.serverSays('viewinfo: [' + me + ',' + ana + ']');
		await page.waitFor(() => announcements().length, 'the user to join');
		nodeassert.deepEqual(announcements(), ['Ana <b> has joined']);

		page.serverSays('viewinfo: [' + me + ']');
		await page.waitFor(
			() => announcements().some((text) => text.includes('left')),
			'the user to leave',
		);
		nodeassert.deepEqual(announcements(), ['Ana <b> has left']);
	});

	it('the announcement goes away after a few seconds', async function () {
		page.serverSays('viewinfo: [' + me + ',' + ana + ']');
		await page.waitFor(
			() => announcements().some((text) => text.includes('joined')),
			'the user to join',
		);

		await page.waitFor(
			() => announcements().length === 0,
			'the announcement to go away',
		);
	});
});
