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

// The server gives the color of a user in viewinfo, and 0 stands for no color.
describe('Color of a user', function () {
	// Beside the user of the window, Ana without a color, and Bo in blue.
	const state = '"readonly":"0","parked":"false"';
	const users =
		'viewinfo: [' +
		`{"id":1,"userid":"test","username":"Test User",${state},"color":0},` +
		`{"id":2,"userid":"ana","username":"Ana",${state},"color":0},` +
		`{"id":3,"userid":"bo","username":"Bo",${state},"color":255}` +
		']';

	async function openWithUsers(context: Mocha.Context, docType: string) {
		context.timeout(60000);
		const page = await openDocumentPage(context, docType);
		page.serverSays(users);
		await page.waitFor(() => page.map.hasInfoForView(3), 'the users');
		return page;
	}

	describe('in a spreadsheet', function () {
		let page: DocumentPage;

		before(async function () {
			page = await openWithUsers(this, 'spreadsheet');
		});

		after(function () {
			page?.close();
		});

		it('is the color of the view id for a user without a color', function () {
			const ofViewId = page.window.app.LOUtil.getViewIdColor(2);
			nodeassert.notEqual(ofViewId, 0);
			nodeassert.equal(page.map.getViewColor(2), ofViewId);
			nodeassert.deepEqual(page.errors, [], 'the page reported no errors');
		});

		it('is the color that the user comes with', async function () {
			nodeassert.equal(page.map.getViewColor(3), 255);

			// The cell cursor and the selection of the user have the same color.
			page.serverSays(
				'cellviewcursor: {"viewId":"3","part":"0","rectangle":"0, 0, 1280, 256, 0, 0"}',
			);
			const app = page.window.app;
			const cursor = await page.waitFor(
				() =>
					app.sectionContainer.getSectionWithName(
						'OtherViewCellCursorSection 3',
					),
				'the cell cursor of the user',
			);
			nodeassert.equal(cursor.sectionProperties.color, '#0000ff');
			const selection = app.activeDocument.getView(3).selectionSection;
			nodeassert.equal(selection.color, '#0000ff');
			nodeassert.deepEqual(page.errors, [], 'the page reported no errors');
		});
	});

	describe('in a text document', function () {
		let page: DocumentPage;

		before(async function () {
			page = await openWithUsers(this, 'text');
		});

		after(function () {
			page?.close();
		});

		it('stays 0 for a user without a color', function () {
			nodeassert.equal(page.map.getViewColor(2), 0);
			nodeassert.equal(page.map.getViewColor(3), 255);

			// The selection of a user has the color of the view id.
			const app = page.window.app;
			nodeassert.equal(
				app.activeDocument.getView(3).selectionSection.color,
				app.LOUtil.rgbToHex(app.LOUtil.getViewIdColor(3)),
			);
			nodeassert.deepEqual(page.errors, [], 'the page reported no errors');
		});
	});
});
