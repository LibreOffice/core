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

describe('Snackbar with the avatar of a user', function () {
	let page: DocumentPage;

	before(async function () {
		this.timeout(60000);
		page = await openDocumentPage(this, 'presentation');
		// Beside the user of this window, Ana with an avatar in red, and Bo without one.
		page.serverSays(
			'viewinfo: [' +
				'{"id":1,"userid":"test","username":"Test User","readonly":"0","parked":"false","color":0},' +
				'{"id":2,"userid":"ana","username":"Ana","readonly":"0","parked":"false",' +
				'"color":16711680,"userextrainfo":{"avatar":"http://127.0.0.1/ana.png"}},' +
				'{"id":3,"userid":"bo","username":"Bo","readonly":"0","parked":"false","color":255}' +
				']',
		);
	});

	after(function () {
		page?.close();
	});

	afterEach(async function () {
		page.window.JSDialog.SnackbarController.closeSnackbar(true);
		await page.waitFor(
			() => !page.window.document.getElementById('snackbar'),
			'the snackbar to close',
		);
		nodeassert.deepEqual(page.errors, [], 'the page reported no errors');
	});

	function showSnackbar(avatarViewId?: number) {
		page.map.uiManager.showSnackbar(
			'Someone is presenting',
			'Follow Presentation',
			() => {},
			-1,
			false,
			true,
			false,
			undefined,
			avatarViewId,
		);
	}

	async function snackbarShown() {
		const document = page.window.document;
		await page.waitFor(
			() => document.querySelector('#snackbar-container #label'),
			'the snackbar',
		);
		return document.getElementById('snackbar-container');
	}

	// The avatar in the snackbar on screen, once it shows an image.
	async function avatarShown() {
		const container = await snackbarShown();
		const avatar = container.querySelector('#snackbar-avatar');
		nodeassert.ok(avatar, 'the snackbar has an avatar');
		await page.waitFor(() => avatar.getAttribute('src'), 'the avatar image');
		return avatar;
	}

	it('the avatar of the user shows before the label, ringed in the colour of the user', async function () {
		showSnackbar(2);

		const avatar = await avatarShown();
		nodeassert.equal(avatar.getAttribute('src'), 'http://127.0.0.1/ana.png');
		nodeassert.equal(avatar.style.borderColor, '#ff0000');
		const order = Array.from(
			avatar.parentElement.querySelectorAll('#snackbar-avatar, #label'),
		).map((element: any) => element.id);
		nodeassert.deepEqual(order, ['snackbar-avatar', 'label']);
	});

	it('a user without an avatar shows the generic user image', async function () {
		showSnackbar(3);

		const avatar = await avatarShown();
		nodeassert.ok(
			avatar.getAttribute('src').endsWith('user.svg'),
			'the image is ' + avatar.getAttribute('src'),
		);
	});

	it('a user who has left shows the generic user image', async function () {
		showSnackbar(99);

		const avatar = await avatarShown();
		nodeassert.ok(
			avatar.getAttribute('src').endsWith('user.svg'),
			'the image is ' + avatar.getAttribute('src'),
		);
	});

	it('a snackbar without a user shows no avatar', async function () {
		showSnackbar();

		const container = await snackbarShown();
		nodeassert.equal(container.querySelector('#snackbar-avatar'), null);
	});
});
