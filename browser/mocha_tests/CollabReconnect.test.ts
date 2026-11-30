/* -*- js-indent-level: 8; fill-column: 100 -*- */
/*
 * Copyright the Collabora Online contributors.
 *
 * SPDX-License-Identifier: MPL-2.0
 *
 * This Source Code Form is subject to the terms of the Mozilla Public
 * License, v. 2.0. If a copy of the MPL was not distributed with this
 * file, You can obtain one at http://mozilla.org/MPL/2.0/.
 */

// The /cool/collab connection of a page that opens it again after a drop, with stand-ins for the
// WebSockets that the page opens and for the timer of its next try.
class CollabReconnectRig {
	page: DocumentPage;
	collab: any;
	// Every WebSocket that the page opened, in the order opened. Each one has the address in url,
	// the messages of the page in sent, and the number of times the page closed it in closed.
	sockets: any[] = [];
	// The tries to connect that wait for their timer. Each one has the function that starts it.
	waitingTries: any[] = [];
	private pageWebSocket: any;
	private pageLeft: any;
	private pageRemoteInfo: any;
	private pageSetTimeout: any;
	private pageClearTimeout: any;
	private pageDateNow: any;

	constructor(page: DocumentPage) {
		this.page = page;
		this.collab = page.window.collab;
		this.pageWebSocket = page.window.WebSocket;
		this.pageLeft = this.collab.left;
		this.pageRemoteInfo = page.window._codaRemoteInfo;
		this.pageDateNow = page.window.Date.now;

		const sockets = this.sockets;
		const pageWebSocket = this.pageWebSocket;
		const socket: any = function (this: any, url: string) {
			this.url = url;
			this.sent = [];
			this.closed = 0;
			this.readyState = pageWebSocket.OPEN;
			this.send = (data: string) => this.sent.push(data);
			// A browser reports the close of a socket also when the page closed it.
			this.close = () => {
				this.closed++;
				this.readyState = pageWebSocket.CLOSED;
				setTimeout(() => this.onclose && this.onclose(), 0);
			};
			sockets.push(this);
		};
		socket.CONNECTING = pageWebSocket.CONNECTING;
		socket.OPEN = pageWebSocket.OPEN;
		socket.CLOSING = pageWebSocket.CLOSING;
		socket.CLOSED = pageWebSocket.CLOSED;
		page.window.WebSocket = socket;

		// The document of the page is a remote one, so the page opens its connection again.
		page.window._codaRemoteInfo = {
			wopiSrc: 'https://host/wopi/files/1',
			accessToken: 'token',
			coolServer: 'https://host',
		};

		// The timer of the next try never fires by itself. The test starts the try.
		const timers = page.window.app.timerRegistry;
		const waitingTries = this.waitingTries;
		this.pageSetTimeout = timers.setTimeout;
		this.pageClearTimeout = timers.clearTimeout;
		timers.setTimeout = (tag: string, start: () => void, delay: number) => {
			if (tag !== 'collab-reconnect')
				return this.pageSetTimeout.call(timers, tag, start, delay);
			const waitingTry = { start: start, isWaitingTry: true };
			waitingTries.push(waitingTry);
			return waitingTry;
		};
		timers.clearTimeout = (id: any) => {
			if (!id || !id.isWaitingTry)
				return this.pageClearTimeout.call(timers, id);
			const at = waitingTries.indexOf(id);
			if (at >= 0) waitingTries.splice(at, 1);
		};
	}

	// Ends the connection on purpose and gives the page its own state back.
	async remove(): Promise<void> {
		this.collab.leave();
		// The close of a sign-in that still runs arrives, and the page plans its next try.
		await this.wait(0);
		// The page drops the planned try, because it left on purpose.
		this.collab.onDisconnect();
		this.collab.left = this.pageLeft;
		this.page.window._codaRemoteInfo = this.pageRemoteInfo;
		this.page.window.WebSocket = this.pageWebSocket;
		this.page.window.Date.now = this.pageDateNow;
		const timers = this.page.window.app.timerRegistry;
		timers.setTimeout = this.pageSetTimeout;
		timers.clearTimeout = this.pageClearTimeout;
	}

	// The server accepts the sign-in on socket.
	authenticate(socket: any): void {
		socket.onmessage({
			data: JSON.stringify({
				type: 'authenticated',
				protocol: 1,
				fileInfo: {},
			}),
		});
	}

	// The server sends message on socket.
	receive(socket: any, message: any): void {
		socket.onmessage({ data: JSON.stringify(message) });
	}

	// The page opens a connection.
	connect(): Promise<any> {
		return this.collab.connect(
			'https://host/wopi/files/1',
			'token',
			'https://host',
		);
	}

	// The page opens a connection on purpose and the server accepts the sign-in.
	signIn(): Promise<any> {
		this.collab.left = false;
		const signIn = this.connect();
		this.authenticate(this.sockets[this.sockets.length - 1]);
		return signIn;
	}

	// The network ends socket, without a close by the page.
	drop(socket: any): void {
		socket.readyState = this.pageWebSocket.CLOSED;
		socket.onclose();
	}

	// The browser reports that the network went away ('offline') or returned ('online').
	network(event: string): void {
		this.page.window.dispatchEvent(new this.page.window.Event(event));
	}

	// The clock of the page jumps forward by milliseconds, as after a sleep.
	sleep(milliseconds: number): void {
		const pageDateNow = this.pageDateNow;
		const dateClass = this.page.window.Date;
		this.page.window.Date.now = () =>
			pageDateNow.call(dateClass) + milliseconds;
	}

	// A tick of the sleep check runs, as the timer of the page does.
	checkForSleep(): void {
		this.collab.checkForSleep();
	}

	// The timer of the try that waits the longest fires.
	startWaitingTry(): void {
		this.waitingTries.shift().start();
	}

	// The timers of all the tries that wait fire.
	startWaitingTries(): void {
		while (this.waitingTries.length) this.startWaitingTry();
	}

	// The messages that the page sent on socket, without the sign-in line.
	sentMessages(socket: any): any[] {
		return socket.sent
			.filter((data: string) => data.startsWith('{'))
			.map((data: string) => JSON.parse(data));
	}

	wait(milliseconds: number): Promise<void> {
		return new Promise((resolve) => setTimeout(resolve, milliseconds));
	}
}

describe('The unanswered /cool/collab requests of a page', function () {
	let page: DocumentPage;
	let rig: CollabReconnectRig;

	before(async function () {
		this.timeout(60000);
		page = await openDocumentPage('text');
	});

	after(function () {
		page?.close();
	});

	beforeEach(function () {
		rig = new CollabReconnectRig(page);
	});

	afterEach(async function () {
		await rig.remove();
	});

	// The page drops its connection, and the server accepts the sign-in of the reconnect.
	const reconnect = async function (): Promise<any> {
		rig.drop(rig.sockets[rig.sockets.length - 1]);
		const socket = rig.sockets[rig.sockets.length - 1];
		rig.authenticate(socket);
		await rig.wait(0);
		return socket;
	};

	it('go to the server again after the connection returns', async function () {
		await rig.signIn();
		const upload = rig.collab.uploadFile(new Uint8Array(1));
		const socket = await reconnect();
		nodeassert.deepEqual(
			rig.sentMessages(socket).map((message: any) => message.requestId),
			['wasm-save'],
		);
		rig.receive(socket, { type: 'upload_error', requestId: 'wasm-save' });
		await nodeassert.rejects(upload, /Collab upload error/);
	});

	it('keep their order', async function () {
		await rig.signIn();
		const first = rig.collab.fetchStream({ stream: 'userSettings' });
		const second = rig.collab.fetchStream({ stream: 'sharedSettings' });
		const sent = rig
			.sentMessages(rig.sockets[0])
			.map((message: any) => message.requestId);
		const socket = await reconnect();
		nodeassert.equal(sent.length, 2);
		nodeassert.deepEqual(
			rig.sentMessages(socket).map((message: any) => message.requestId),
			sent,
		);
		rig.receive(socket, { type: 'fetch_error', requestId: sent[0] });
		rig.receive(socket, { type: 'fetch_error', requestId: sent[1] });
		await nodeassert.rejects(first, /Collab fetch error/);
		await nodeassert.rejects(second, /Collab fetch error/);
	});

	it('are not sent again once answered', async function () {
		await rig.signIn();
		const fetched = rig.collab.fetchStream({ stream: 'userSettings' });
		const requestId = rig.sentMessages(rig.sockets[0])[0].requestId;
		rig.receive(rig.sockets[0], {
			type: 'fetch_url',
			requestId: requestId,
			url: 'https://host/file',
		});
		nodeassert.equal(await fetched, 'https://host/file');
		const socket = await reconnect();
		nodeassert.deepEqual(rig.sentMessages(socket), []);
	});

	it('are not sent on a connection that the page opens after it left one on purpose', async function () {
		await rig.signIn();
		const upload = rig.collab.uploadFile(new Uint8Array(1));
		rig.collab.leave();
		await rig.wait(0);
		await rig.signIn();
		const socket = await reconnect();
		nodeassert.deepEqual(rig.sentMessages(socket), []);
		rig.receive(socket, { type: 'upload_error', requestId: 'wasm-save' });
		await nodeassert.rejects(upload, /Collab upload error/);
	});

	it('wait for the server to accept the sign-in of the new connection', async function () {
		await rig.signIn();
		rig.drop(rig.sockets[0]);
		const socket = rig.sockets[1];
		const fetched = rig.collab.fetchStream({ stream: 'userSettings' });
		nodeassert.deepEqual(rig.sentMessages(socket), []);
		rig.authenticate(socket);
		await rig.wait(0);
		const sent = rig.sentMessages(socket);
		nodeassert.equal(sent.length, 1);
		rig.receive(socket, { type: 'fetch_error', requestId: sent[0].requestId });
		await nodeassert.rejects(fetched, /Collab fetch error/);
	});

	it('go to the server after a failed sign-in and a later one that works', async function () {
		await rig.signIn();
		const upload = rig.collab.uploadFile(new Uint8Array(1));
		rig.drop(rig.sockets[0]);
		rig.sockets[1].close();
		await rig.wait(0);
		nodeassert.equal(rig.waitingTries.length, 1);
		rig.startWaitingTry();
		const socket = rig.sockets[2];
		rig.authenticate(socket);
		await rig.wait(0);
		nodeassert.deepEqual(
			rig.sentMessages(socket).map((message: any) => message.requestId),
			['wasm-save'],
		);
		rig.receive(socket, { type: 'upload_error', requestId: 'wasm-save' });
		await nodeassert.rejects(upload, /Collab upload error/);
	});
});

describe('The /cool/collab connection of a page when its network goes away', function () {
	let page: DocumentPage;
	let rig: CollabReconnectRig;

	before(async function () {
		this.timeout(60000);
		page = await openDocumentPage('text');
	});

	after(function () {
		page?.close();
	});

	beforeEach(function () {
		rig = new CollabReconnectRig(page);
	});

	afterEach(async function () {
		await rig.remove();
	});

	it('is closed without a bye and opened again', async function () {
		await rig.signIn();
		rig.network('offline');
		nodeassert.equal(rig.sockets[0].closed, 1);
		nodeassert.deepEqual(rig.sentMessages(rig.sockets[0]), []);
		nodeassert.equal(rig.sockets.length, 2);
	});

	it('stays open on a page that does not open it again', async function () {
		delete page.window._codaRemoteInfo;
		await rig.signIn();
		rig.network('offline');
		nodeassert.equal(rig.sockets[0].closed, 0);
		nodeassert.equal(rig.collab.ws, rig.sockets[0]);
		nodeassert.equal(rig.collab.signedIn, true);
	});

	it('keeps the new socket when the close of the old socket arrives late', async function () {
		await rig.signIn();
		rig.network('offline');
		rig.authenticate(rig.sockets[1]);
		await rig.wait(5);
		nodeassert.equal(rig.sockets.length, 2);
		nodeassert.equal(rig.collab.ws, rig.sockets[1]);
		nodeassert.equal(rig.collab.signedIn, true);
	});

	it('is left alone while its sign-in runs', async function () {
		const signIn = rig.connect();
		rig.network('offline');
		nodeassert.equal(rig.sockets[0].closed, 0);
		nodeassert.equal(rig.sockets.length, 1);
		rig.sockets[0].close();
		await nodeassert.rejects(signIn, /closed before authentication/);
	});

	it('still sends the unanswered requests after the sign-in', async function () {
		await rig.signIn();
		const upload = rig.collab.uploadFile(new Uint8Array(1));
		rig.network('offline');
		rig.authenticate(rig.sockets[1]);
		await rig.wait(0);
		nodeassert.deepEqual(
			rig.sentMessages(rig.sockets[1]).map((message: any) => message.requestId),
			['wasm-save'],
		);
		rig.receive(rig.sockets[1], {
			type: 'upload_error',
			requestId: 'wasm-save',
		});
		await nodeassert.rejects(upload, /Collab upload error/);
	});

	it('is opened at once when the network returns while a try waits', async function () {
		await rig.signIn();
		rig.network('offline');
		rig.sockets[1].close();
		await rig.wait(0);
		nodeassert.equal(rig.waitingTries.length, 1);
		rig.network('online');
		nodeassert.equal(rig.sockets.length, 3);
		nodeassert.equal(rig.waitingTries.length, 0);
	});

	it('is kept when the network returns', async function () {
		await rig.signIn();
		rig.network('online');
		nodeassert.equal(rig.sockets[0].closed, 0);
		nodeassert.equal(rig.sockets.length, 1);
	});
});

describe('The /cool/collab connection of a page after the computer sleeps', function () {
	let page: DocumentPage;
	let rig: CollabReconnectRig;

	before(async function () {
		this.timeout(60000);
		page = await openDocumentPage('text');
	});

	after(function () {
		page?.close();
	});

	beforeEach(function () {
		rig = new CollabReconnectRig(page);
		// Each test starts right after a check.
		rig.collab.sleptSinceLastCheck();
	});

	afterEach(async function () {
		await rig.remove();
	});

	it('is checked by a timer of the page', function () {
		nodeassert.equal(
			page.window.app.timerRegistry.hasActive('collab-sleep-check'),
			true,
		);
	});

	it('is closed without a bye and opened again after a long sleep', async function () {
		await rig.signIn();
		rig.sleep(91 * 1000);
		rig.checkForSleep();
		nodeassert.equal(rig.sockets[0].closed, 1);
		nodeassert.deepEqual(rig.sentMessages(rig.sockets[0]), []);
		nodeassert.equal(rig.sockets.length, 2);
	});

	it('is kept after a gap of one minute', async function () {
		await rig.signIn();
		rig.sleep(60 * 1000);
		rig.checkForSleep();
		nodeassert.equal(rig.sockets[0].closed, 0);
		nodeassert.equal(rig.sockets.length, 1);
	});

	it('is kept between two ticks of the timer', async function () {
		await rig.signIn();
		rig.sleep(10 * 1000);
		rig.checkForSleep();
		nodeassert.equal(rig.sockets[0].closed, 0);
	});

	it('is opened again only once after one sleep', async function () {
		await rig.signIn();
		rig.sleep(91 * 1000);
		rig.checkForSleep();
		rig.checkForSleep();
		nodeassert.equal(rig.sockets.length, 2);
	});

	it('is kept when the page gets its remote document long after its last sleep', async function () {
		const remoteInfo = page.window._codaRemoteInfo;
		delete page.window._codaRemoteInfo;
		await rig.signIn();
		rig.sleep(91 * 1000);
		rig.checkForSleep();
		page.window._codaRemoteInfo = remoteInfo;
		rig.checkForSleep();
		nodeassert.equal(rig.sockets[0].closed, 0);
		nodeassert.equal(rig.sockets.length, 1);
	});

	it('is left alone while its sign-in runs', async function () {
		const signIn = rig.connect();
		rig.sleep(91 * 1000);
		rig.checkForSleep();
		nodeassert.equal(rig.sockets[0].closed, 0);
		nodeassert.equal(rig.sockets.length, 1);
		rig.sockets[0].close();
		await nodeassert.rejects(signIn, /closed before authentication/);
	});
});

describe('The save of a remote document while its /cool/collab connection is down', function () {
	let page: DocumentPage;
	let rig: CollabReconnectRig;

	before(async function () {
		this.timeout(60000);
		// A remote page of CODA uploads each save of the engine. The bridge gives it the bytes
		// of the document.
		page = await openDocumentPage('text', (pageWindow: any) => {
			pageWindow.codaRemotePage = {};
			pageWindow.bridgeReady = true;
			pageWindow.bridge = {
				getRemoteInfo: (reply: (info: string) => void) => reply(''),
				readLocalDocBytes: (reply: (bytes: string) => void) => reply('eA=='),
			};
		});
	});

	after(function () {
		page?.close();
	});

	beforeEach(async function () {
		rig = new CollabReconnectRig(page);
		// The connection drops, and the sign-in of the reconnect fails, so a try waits.
		await rig.signIn();
		rig.drop(rig.sockets[0]);
		rig.sockets[1].close();
		await rig.wait(0);
	});

	afterEach(async function () {
		await rig.remove();
	});

	// The engine reports a save, and the page uploads the document.
	const save = async function (): Promise<void> {
		page.map.fire('commandresult', { commandName: '.uno:Save', success: true });
		await rig.wait(0);
	};

	it('signs in once for two saves and then uploads both', async function () {
		await save();
		await save();
		nodeassert.equal(rig.sockets.length, 3);
		rig.authenticate(rig.sockets[2]);
		await rig.wait(0);
		nodeassert.deepEqual(
			rig
				.sentMessages(rig.sockets[2])
				.filter((message: any) => message.requestId === 'wasm-save')
				.map((message: any) => message.type),
			['upload', 'upload'],
		);
	});

	it('plans the next try when its sign-in fails', async function () {
		await save();
		rig.startWaitingTries();
		rig.sockets[2].close();
		await rig.wait(0);
		nodeassert.equal(rig.waitingTries.length, 1);
	});
});
