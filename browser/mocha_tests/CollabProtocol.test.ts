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

describe('The /cool/collab protocol number of a page', function () {
	let page: DocumentPage;

	before(async function () {
		this.timeout(60000);
		page = await openDocumentPage(this, 'text');
	});

	after(function () {
		page?.close();
	});

	it('signs in with a server that speaks its protocol', async function () {
		const pageWebSocket = page.window.WebSocket;
		let socket: any;
		page.window.WebSocket = function (this: any, url: string) {
			this.url = url;
			this.send = () => {};
			this.close = () => {};
			socket = this;
		};
		const signIn = page.window.collab.connect(
			'https://host/wopi/files/1',
			'token',
			'https://host',
		);
		page.window.WebSocket = pageWebSocket;
		const params = new URL(socket.url).searchParams;
		nodeassert.strictEqual(params.get('protocol'), '1');
		socket.onmessage({
			data: JSON.stringify({
				type: 'authenticated',
				protocol: 1,
				fileInfo: { UserCanWrite: true },
			}),
		});
		nodeassert.equal((await signIn).UserCanWrite, true);
	});

	it('gives up on a server that speaks an older protocol, as one that is too old', async function () {
		const pageWebSocket = page.window.WebSocket;
		let socket: any;
		page.window.WebSocket = function (this: any, url: string) {
			this.url = url;
			this.send = () => {};
			this.close = () => {};
			socket = this;
		};
		const signIn = page.window.collab.connect(
			'https://host/wopi/files/1',
			'token',
			'https://host',
		);
		page.window.WebSocket = pageWebSocket;
		socket.onmessage({
			data: JSON.stringify({
				type: 'authenticated',
				protocol: 0,
				fileInfo: {},
			}),
		});
		await nodeassert.rejects(signIn, (error: any) => error.tooOld === 'server');
	});

	it('gives up on a server without protocol numbers, as one that is too old', async function () {
		const pageWebSocket = page.window.WebSocket;
		let socket: any;
		page.window.WebSocket = function (this: any, url: string) {
			this.url = url;
			this.send = () => {};
			this.close = () => {};
			socket = this;
		};
		const signIn = page.window.collab.connect(
			'https://host/wopi/files/1',
			'token',
			'https://host',
		);
		page.window.WebSocket = pageWebSocket;
		socket.onmessage({
			data: JSON.stringify({ type: 'authenticated', fileInfo: {} }),
		});
		await nodeassert.rejects(signIn, (error: any) => error.tooOld === 'server');
	});

	it('reports a server that refuses its protocol as the client being too old', async function () {
		const pageWebSocket = page.window.WebSocket;
		let socket: any;
		page.window.WebSocket = function (this: any, url: string) {
			this.url = url;
			this.send = () => {};
			this.close = () => {};
			socket = this;
		};
		const signIn = page.window.collab.connect(
			'https://host/wopi/files/1',
			'token',
			'https://host',
		);
		page.window.WebSocket = pageWebSocket;
		socket.onmessage({ data: 'error: cmd=collab kind=badprotocolversion' });
		await nodeassert.rejects(signIn, (error: any) => error.tooOld === 'client');
	});

	it('reports a refusal with further fields as the client being too old', async function () {
		const pageWebSocket = page.window.WebSocket;
		let socket: any;
		page.window.WebSocket = function (this: any, url: string) {
			this.url = url;
			this.send = () => {};
			this.close = () => {};
			socket = this;
		};
		const signIn = page.window.collab.connect(
			'https://host/wopi/files/1',
			'token',
			'https://host',
		);
		page.window.WebSocket = pageWebSocket;
		socket.onmessage({
			data: 'error: cmd=collab kind=badprotocolversion lowest=2',
		});
		await nodeassert.rejects(signIn, (error: any) => error.tooOld === 'client');
	});
});
