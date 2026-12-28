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

// The connection of the page drops without a close frame, as it does behind a proxy.
function loseConnection(page: DocumentPage): any {
	const lostSocket = page.window.app.socket.socket;
	lostSocket.readyState = 3;
	lostSocket.onclose({ code: 1006, reason: '', wasClean: false });
	return lostSocket;
}

// The page opens a new socket in place of the lost one, and the server gives it its old view back.
async function getOldViewBack(
	page: DocumentPage,
	lostSocket: any,
	status: any,
): Promise<void> {
	const app = page.window.app;
	const socket = await page.waitFor(
		() => app.socket.socket !== lostSocket && app.socket.socket,
		'a new socket',
		30000,
	);
	socket.readyState = 1;
	socket.onopen({});
	page.serverSays(
		'coolserver {"Version":"test","Hash":"0","Protocol":"0.1","Id":"test"}',
	);
	page.serverSays(
		'lokitversion {"ProductName":"test","ProductVersion":"0","ProductExtension":"","BuildId":"0"}',
	);
	status.reattached = true;
	page.serverSays('status: ' + JSON.stringify(status));
}

describe('The notice that the connection to the server is lost', function () {
	let page: DocumentPage;

	before(async function () {
		this.timeout(60000);
		page = await openDocumentPage(this, 'text');
	});

	after(function () {
		page?.close();
	});

	function notice(): HTMLElement | null {
		return page.window.document.getElementById('snackbar');
	}

	it('does not show when the connection comes back at once', async function () {
		this.timeout(60000);
		let shown = false;
		const observer = new page.window.MutationObserver(() => {
			shown = shown || !!notice();
		});
		observer.observe(page.window.document.body, {
			childList: true,
			subtree: true,
		});

		const lostSocket = loseConnection(page);
		await getOldViewBack(page, lostSocket, documentPageStatus('text'));

		// The wait is longer than the time a lost connection takes to show the notice.
		await new Promise((resolve) => setTimeout(resolve, 2500));
		observer.disconnect();
		nodeassert.equal(shown, false);
	});

	it('shows while the connection is gone and closes once the old view is back', async function () {
		this.timeout(60000);
		const lostSocket = loseConnection(page);
		await page.waitFor(notice, 'the notice');
		nodeassert.equal(
			notice().textContent.includes('The server has been disconnected.'),
			true,
		);

		await getOldViewBack(page, lostSocket, documentPageStatus('text'));

		await page.waitFor(() => !notice(), 'the notice to close');
		nodeassert.equal(page.window.app.socket.connected(), true);
		nodeassert.deepEqual(page.errors, [], 'the page reported no errors');
	});

	it('waits in the queue no second time when connecting again fails', async function () {
		this.timeout(60000);
		const app = page.window.app;
		const lostSocket = loseConnection(page);
		await page.waitFor(notice, 'the notice');

		const failedSocket = await page.waitFor(
			() => app.socket.socket !== lostSocket && app.socket.socket,
			'a new socket',
			30000,
		);
		loseConnection(page);
		await new Promise((resolve) => setTimeout(resolve, 2500));
		nodeassert.equal(!!notice(), true);
		nodeassert.equal(
			page.window.JSDialog.SnackbarController.snackbarQueue.length,
			0,
		);

		app.idleHandler.notifyActive();
		await getOldViewBack(page, failedSocket, documentPageStatus('text'));
		await page.waitFor(() => !notice(), 'the notice to close');
	});

	// The message of the server is handled before or after the close of the socket.
	for (const messageFirst of [true, false]) {
		const order = messageFirst ? 'before' : 'after';
		it(`does not show for an idle document told of ${order} the close`, async function () {
			this.timeout(60000);
			const app = page.window.app;
			if (messageFirst) app.socket._onMessage({ textMsg: 'close: idle' });
			const lostSocket = loseConnection(page);
			if (!messageFirst) page.serverSays('close: idle');

			await new Promise((resolve) => setTimeout(resolve, 2500));
			nodeassert.equal(app.idleHandler._documentIdle, true);
			nodeassert.equal(notice(), null);

			app.idleHandler.notifyActive();
			await getOldViewBack(page, lostSocket, documentPageStatus('text'));
			await page.waitFor(() => app.socket.connected(), 'the connection');
		});
	}
});
