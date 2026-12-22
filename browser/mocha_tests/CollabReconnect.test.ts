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
	// The uploads that wait for the timer of their next try. Each one has the function that
	// starts it and the wait in delay.
	waitingUploads: any[] = [];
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
		const waitingListsByTag: any = {
			'collab-reconnect': waitingTries,
			'collab-upload-retry': this.waitingUploads,
		};
		timers.setTimeout = (tag: string, start: () => void, delay: number) => {
			const waitingList = waitingListsByTag[tag];
			if (!waitingList)
				return this.pageSetTimeout.call(timers, tag, start, delay);
			const waitingTry = { start: start, delay: delay, list: waitingList };
			waitingList.push(waitingTry);
			return waitingTry;
		};
		timers.clearTimeout = (waitingTry: any) => {
			if (!waitingTry || !waitingTry.list)
				return this.pageClearTimeout.call(timers, waitingTry);
			const index = waitingTry.list.indexOf(waitingTry);
			if (index >= 0) waitingTry.list.splice(index, 1);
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

	// The timer of the upload that waits for its next try fires.
	startWaitingUpload(): void {
		this.waitingUploads.shift().start();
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

// A remote page of CODA uploads each save of the engine. The bridge gives it the bytes of the
// document.
function openRemotePage(context: Mocha.Context): Promise<DocumentPage> {
	return openDocumentPage(context, 'text', (pageWindow: any) => {
		pageWindow.codaRemotePage = {};
		pageWindow.bridgeReady = true;
		pageWindow.bridge = {
			getRemoteInfo: (reply: (info: string) => void) => reply(''),
			readLocalDocBytes: (reply: (bytes: string) => void) => reply('eA=='),
		};
	});
}

describe('The unanswered /cool/collab requests of a page', function () {
	let page: DocumentPage;
	let rig: CollabReconnectRig;

	before(async function () {
		this.timeout(60000);
		page = await openDocumentPage(this, 'text');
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
		page = await openDocumentPage(this, 'text');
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
		page = await openDocumentPage(this, 'text');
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
		page = await openRemotePage(this);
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

	// The uploads that the page asked the server for on its last connection.
	const uploadRequests = function (): string[] {
		return rig
			.sentMessages(rig.sockets[rig.sockets.length - 1])
			.filter((message: any) => message.requestId === 'wasm-save')
			.map((message: any) => message.type);
	};

	// The server refuses the upload that the page asked for last, which ends that upload.
	const refuseUpload = async function (): Promise<void> {
		rig.receive(rig.sockets[rig.sockets.length - 1], {
			type: 'upload_error',
			requestId: 'wasm-save',
			error: 'refused',
		});
		await rig.wait(0);
	};

	it('signs in once for two saves and then uploads both', async function () {
		await save();
		await save();
		nodeassert.equal(rig.sockets.length, 3);
		rig.authenticate(rig.sockets[2]);
		await rig.wait(0);
		nodeassert.deepEqual(uploadRequests(), ['upload']);

		await refuseUpload();
		nodeassert.deepEqual(uploadRequests(), ['upload', 'upload']);
		await refuseUpload();
	});

	it('plans the next try when its sign-in fails', async function () {
		await save();
		rig.startWaitingTries();
		rig.sockets[2].close();
		await rig.wait(0);
		nodeassert.equal(rig.waitingTries.length, 1);
	});
});

describe('The upload of a remote document that failed', function () {
	let page: DocumentPage;
	let rig: CollabReconnectRig;
	let originalFetch: any;
	let pageConflictPrompt: any;
	let pagePostMobileMessage: any;
	// The status that storage answers to the next uploads.
	let storageStatus: number;
	// The number of uploads that reached storage.
	let storageUploads: number;
	// The number of times the page showed the conflict choices.
	let conflictPrompts: number;

	before(async function () {
		this.timeout(60000);
		page = await openRemotePage(this);
	});

	after(function () {
		page?.close();
	});

	beforeEach(async function () {
		rig = new CollabReconnectRig(page);
		await rig.signIn();

		storageStatus = 200;
		storageUploads = 0;
		originalFetch = page.window.fetch;
		page.window.fetch = () => {
			storageUploads++;
			const status = storageStatus;
			return Promise.resolve({
				ok: status === 200,
				status: status,
				text: () => Promise.resolve('{}'),
			});
		};

		conflictPrompts = 0;
		pageConflictPrompt = page.map._showCollabConflictPrompt;
		page.map._showCollabConflictPrompt = () => {
			conflictPrompts++;
		};

		// The page tells the native host about a save that failed.
		pagePostMobileMessage = page.window.postMobileMessage;
		page.window.postMobileMessage = () => {};
	});

	afterEach(async function () {
		page.map._pendingNativeSave = null;
		// A save that works ends the tries of the page.
		storageStatus = 200;
		await save();
		page.window.fetch = originalFetch;
		page.map._showCollabConflictPrompt = pageConflictPrompt;
		page.window.postMobileMessage = pagePostMobileMessage;
		await rig.remove();
	});

	// The server gives the page the address for the upload that the page asked for last.
	const answerUpload = async function (): Promise<void> {
		rig.receive(rig.sockets[rig.sockets.length - 1], {
			type: 'upload_url',
			requestId: 'wasm-save',
			url: '/put',
		});
		await rig.wait(0);
	};

	// The server saves the document on its own, and the page uploads it.
	const save = async function (): Promise<void> {
		page.map.fire('commandresult', {
			commandName: '.uno:Save',
			success: true,
			isAutosave: true,
		});
		await rig.wait(0);
		await answerUpload();
	};

	// The user saves the document, and the page uploads it.
	const userSave = async function (): Promise<void> {
		page.map.fire('commandresult', { commandName: '.uno:Save', success: true });
		await rig.wait(0);
		await answerUpload();
	};

	// The number of uploads that the page asked the server for on its last connection.
	const uploadRequests = function (): number {
		return rig
			.sentMessages(rig.sockets[rig.sockets.length - 1])
			.filter((message: any) => message.type === 'upload').length;
	};

	// The timer of the next try fires, and the page uploads the document.
	const retry = async function (): Promise<void> {
		rig.startWaitingUpload();
		await rig.wait(0);
		await answerUpload();
	};

	it('is tried again when its timer fires', async function () {
		storageStatus = 502;
		await save();
		nodeassert.equal(rig.waitingUploads.length, 1);

		storageStatus = 200;
		await retry();
		nodeassert.equal(storageUploads, 2);
		nodeassert.equal(rig.waitingUploads.length, 0);
	});

	it('waits twice as long after each failed try, up to a minute', async function () {
		storageStatus = 502;
		await save();
		const delays = [];
		for (let tries = 0; tries < 7; tries++) {
			delays.push(rig.waitingUploads[0].delay);
			await retry();
		}
		nodeassert.deepEqual(
			delays,
			[2000, 4000, 8000, 16000, 32000, 60000, 60000],
		);
	});

	it('is tried again at once after the connection returns', async function () {
		storageStatus = 502;
		await save();

		storageStatus = 200;
		rig.drop(rig.sockets[0]);
		rig.authenticate(rig.sockets[1]);
		await rig.wait(0);
		await answerUpload();
		nodeassert.equal(storageUploads, 2);
		nodeassert.equal(rig.waitingUploads.length, 0);
	});

	it('is tried again on a new connection when the server gives no upload address', async function () {
		const answerTimeLimit = 30 * 1000;
		const pageSetTimeout = page.window.setTimeout;
		let endAnswerWait: any = null;
		page.window.setTimeout = (callback: any, delay?: number) => {
			if (delay !== answerTimeLimit)
				return pageSetTimeout.call(page.window, callback, delay);
			endAnswerWait = callback;
			return 0;
		};

		try {
			page.map.fire('commandresult', {
				commandName: '.uno:Save',
				success: true,
			});
			await rig.wait(0);
		} finally {
			page.window.setTimeout = pageSetTimeout;
		}

		nodeassert.ok(endAnswerWait);
		endAnswerWait();
		await rig.wait(0);
		nodeassert.equal(rig.sockets[0].closed, 1);
		nodeassert.equal(rig.sockets.length, 2);

		rig.authenticate(rig.sockets[1]);
		await rig.wait(0);
		await answerUpload();
		nodeassert.equal(storageUploads, 1);
		nodeassert.equal(rig.waitingUploads.length, 0);
	});

	it('is not tried again once a later save uploaded', async function () {
		storageStatus = 502;
		await save();

		storageStatus = 200;
		await save();
		nodeassert.equal(rig.waitingUploads.length, 0);
	});

	it('is not tried again after storage reports a conflict', async function () {
		storageStatus = 409;
		await save();
		nodeassert.equal(rig.waitingUploads.length, 0);
		nodeassert.equal(conflictPrompts, 1);
	});

	it('shows the conflict choices when a later try finds the file changed in storage', async function () {
		storageStatus = 502;
		await save();
		nodeassert.equal(conflictPrompts, 0);

		storageStatus = 409;
		await retry();
		nodeassert.equal(conflictPrompts, 1);
		nodeassert.equal(rig.waitingUploads.length, 0);
	});

	it('is not tried again after the page left the connection on purpose', async function () {
		storageStatus = 502;
		await save();

		rig.collab.left = true;
		rig.startWaitingUpload();
		await rig.wait(0);
		nodeassert.equal(uploadRequests(), 1);
		nodeassert.equal(rig.waitingUploads.length, 0);
		rig.collab.left = false;
	});

	it('lets a later save upload only after a try that runs has ended', async function () {
		storageStatus = 502;
		await save();

		storageStatus = 200;
		rig.startWaitingUpload();
		await rig.wait(0);
		// The engine saves while the try waits for the address of its upload.
		page.map.fire('commandresult', {
			commandName: '.uno:Save',
			success: true,
			isAutosave: true,
		});
		await rig.wait(0);
		nodeassert.equal(uploadRequests(), 2);

		await answerUpload();
		nodeassert.equal(uploadRequests(), 3);
		await answerUpload();
		nodeassert.equal(storageUploads, 3);
	});

	// The time limit of each POST goes into timeLimits, in place of a timer of the page, so the
	// test ends it. Answers the function that gives the page its timers back.
	const holdPostTimeLimits = function (timeLimits: any[]): () => void {
		const fiveMinutes = 5 * 60 * 1000;
		const pageSetTimeout = page.window.setTimeout;
		page.window.setTimeout = (callback: any, delay?: number) => {
			const isPostTimeLimit = delay !== undefined && delay >= fiveMinutes;
			if (!isPostTimeLimit)
				return pageSetTimeout.call(page.window, callback, delay);
			timeLimits.push({ end: callback, delay: delay });
			return 0;
		};
		return () => {
			page.window.setTimeout = pageSetTimeout;
		};
	};

	it('ends at its time limit when storage gives no answer, and the next save uploads', async function () {
		const answeringFetch = page.window.fetch;
		let postSignal: any = null;
		let endPost: any = null;
		const timeLimits: any[] = [];
		const releaseTimeLimits = holdPostTimeLimits(timeLimits);
		page.window.fetch = (_url: string, options: any) => {
			postSignal = options.signal;
			return new Promise((_resolve, reject) => {
				endPost = reject;
			});
		};

		try {
			await save();
			page.window.fetch = answeringFetch;
			// The user saves while the upload waits for the answer of storage.
			page.map.fire('commandresult', {
				commandName: '.uno:Save',
				success: true,
			});
			await rig.wait(0);
			nodeassert.equal(uploadRequests(), 1);

			nodeassert.equal(timeLimits.length, 1);
			timeLimits[0].end();
			await rig.wait(0);
			nodeassert.equal(postSignal.aborted, true);
			nodeassert.equal(uploadRequests(), 2);

			await answerUpload();
			nodeassert.equal(storageUploads, 1);
			nodeassert.equal(rig.waitingUploads.length, 0);
		} finally {
			releaseTimeLimits();
			page.window.fetch = answeringFetch;
			// The uploads of the next tests start after this one has ended.
			if (endPost) endPost(new Error('The test ended'));
		}
	});

	it('gives the upload of a larger document more time', async function () {
		const bytesInTenSecondsOfASlowLink = 10 * 64 * 1024;
		const readLocalDocBytes = page.window.bridge.readLocalDocBytes;
		const timeLimits: any[] = [];
		const releaseTimeLimits = holdPostTimeLimits(timeLimits);
		page.window.bridge.readLocalDocBytes = (reply: (bytes: string) => void) =>
			reply(btoa('x'.repeat(bytesInTenSecondsOfASlowLink)));

		try {
			await save();
			nodeassert.equal(timeLimits.length, 1);
			nodeassert.equal(timeLimits[0].delay, (5 * 60 + 10) * 1000);
		} finally {
			page.window.bridge.readLocalDocBytes = readLocalDocBytes;
			releaseTimeLimits();
		}
	});

	it('is not tried again after storage refuses it for good', async function () {
		storageStatus = 413;
		await save();
		nodeassert.equal(rig.waitingUploads.length, 0);

		rig.drop(rig.sockets[0]);
		rig.authenticate(rig.sockets[1]);
		await rig.wait(0);
		nodeassert.equal(uploadRequests(), 0);
	});

	// The answers that a later try can change, and what each one means.
	const answersThatPass = [
		{
			status: 401,
			reason: 'the server no longer knew the address of the upload',
		},
		{ status: 408, reason: 'storage took too long' },
		{ status: 410, reason: 'the connection of the upload closed' },
		{ status: 423, reason: 'another editor held the lock' },
		{ status: 429, reason: 'storage asked the page to slow down' },
	];
	for (const answer of answersThatPass) {
		it(`is tried again after ${answer.reason} (${answer.status})`, async function () {
			storageStatus = answer.status;
			await save();
			nodeassert.equal(rig.waitingUploads.length, 1);

			storageStatus = 200;
			await retry();
			nodeassert.equal(storageUploads, 2);
			nodeassert.equal(rig.waitingUploads.length, 0);
		});
	}

	// The server saves the document on its own, and the server gives the page no address for
	// the upload.
	const saveWithoutAddress = async function (
		permanent: boolean,
	): Promise<void> {
		page.map.fire('commandresult', {
			commandName: '.uno:Save',
			success: true,
			isAutosave: true,
		});
		await rig.wait(0);
		rig.receive(rig.sockets[rig.sockets.length - 1], {
			type: 'upload_error',
			requestId: 'wasm-save',
			error: 'no address',
			permanent: permanent,
		});
		await rig.wait(0);
	};

	it('is not tried again after the server refuses it for good', async function () {
		await saveWithoutAddress(true);
		nodeassert.equal(rig.waitingUploads.length, 0);

		rig.drop(rig.sockets[0]);
		rig.authenticate(rig.sockets[1]);
		await rig.wait(0);
		nodeassert.equal(uploadRequests(), 0);
	});

	it('is tried again after the server could not serve it for now', async function () {
		await saveWithoutAddress(false);
		nodeassert.equal(rig.waitingUploads.length, 1);

		await retry();
		nodeassert.equal(storageUploads, 1);
		nodeassert.equal(rig.waitingUploads.length, 0);
	});

	it('is not tried again after the page switched to the server', async function () {
		storageStatus = 502;
		await save();

		rig.collab.switchedToServer = true;
		rig.startWaitingUpload();
		await rig.wait(0);
		nodeassert.equal(uploadRequests(), 1);
		nodeassert.equal(rig.waitingUploads.length, 0);
		rig.collab.switchedToServer = false;
	});

	it('is tried again once the server accepts a new access token', async function () {
		storageStatus = 403;
		await save();
		nodeassert.equal(rig.waitingUploads.length, 0);

		storageStatus = 200;
		rig.receive(rig.sockets[0], { type: 'access_token', accepted: true });
		await rig.wait(0);
		await answerUpload();
		nodeassert.equal(storageUploads, 2);
	});

	it('is not tried again when the server refuses a new access token', async function () {
		storageStatus = 403;
		await save();

		rig.receive(rig.sockets[0], { type: 'access_token', accepted: false });
		await rig.wait(0);
		nodeassert.equal(uploadRequests(), 1);
	});

	it('is tried again after the connection returns when storage refused the access token', async function () {
		storageStatus = 403;
		await save();

		storageStatus = 200;
		rig.drop(rig.sockets[0]);
		rig.authenticate(rig.sockets[1]);
		await rig.wait(0);
		await answerUpload();
		nodeassert.equal(storageUploads, 2);
	});

	it('is not tried again after the user chose to overwrite', async function () {
		rig.collab.lastModifiedTime = 'time of the version that the page saw';
		page.window._codaForceNextUpload = true;
		storageStatus = 502;
		await userSave();
		nodeassert.equal(rig.waitingUploads.length, 0);
		nodeassert.ok(page.map._saveFailedPrompt);

		rig.drop(rig.sockets[0]);
		rig.authenticate(rig.sockets[1]);
		await rig.wait(0);
		nodeassert.equal(uploadRequests(), 0);
	});

	it('is tried again against the version that the page saw', async function () {
		rig.collab.lastModifiedTime = 'time of the version that the page saw';
		storageStatus = 502;
		await save();

		await retry();
		const uploads = rig
			.sentMessages(rig.sockets[0])
			.filter((message: any) => message.type === 'upload');
		nodeassert.equal(uploads.length, 2);
		nodeassert.equal(
			uploads[1].lastModifiedTime,
			'time of the version that the page saw',
		);
		nodeassert.equal(uploads[1].force, undefined);
	});

	it('shows the conflict choices of a later try while a save of the host waits', async function () {
		storageStatus = 502;
		await save();

		page.map._pendingNativeSave = 'quiet';
		storageStatus = 409;
		await retry();
		nodeassert.equal(conflictPrompts, 1);
		nodeassert.equal(page.map._pendingNativeSave, 'quiet');
	});

	it('closes the prompt of the failed upload when a later try uploads', async function () {
		storageStatus = 502;
		await userSave();
		nodeassert.ok(page.map._saveFailedPrompt);

		storageStatus = 200;
		await retry();
		nodeassert.equal(page.map._saveFailedPrompt, null);
	});

	it('returns the keyboard focus to the document when a later try uploads', async function () {
		// The prompt of an earlier test can still have to return the focus.
		await page.waitFor(
			() => !page.window.app.layoutingService.hasTasksPending(),
			'the focus changes of the earlier tests',
		);
		page.map.focus();
		const focusOfDocument = page.window.document.activeElement;

		storageStatus = 502;
		await userSave();
		await page.waitFor(
			() => page.window.document.activeElement !== focusOfDocument,
			'the prompt to take the keyboard focus',
			1000,
		);

		storageStatus = 200;
		await retry();
		await page.waitFor(
			() => page.window.document.activeElement === focusOfDocument,
			'the keyboard focus to return to the document',
			1000,
		);
	});

	it('shows the conflict choices in place of the prompt of the failed upload when a later try finds the file changed in storage', async function () {
		storageStatus = 502;
		await userSave();
		nodeassert.ok(page.map._saveFailedPrompt);

		storageStatus = 409;
		await retry();
		nodeassert.equal(page.map._saveFailedPrompt, null);
		nodeassert.equal(conflictPrompts, 1);
	});

	it('keeps the prompt of a save that could not write the local file when a later try uploads', async function () {
		storageStatus = 502;
		await save();
		page.map.fire('commandresult', {
			commandName: '.uno:Save',
			success: false,
			result: { value: 'cannot write' },
		});
		nodeassert.ok(page.map._saveFailedPrompt);

		storageStatus = 200;
		await retry();
		nodeassert.equal(storageUploads, 2);
		nodeassert.ok(page.map._saveFailedPrompt);

		page.map.uiManager.closeModal(
			page.map.uiManager.generateModalId('savefailed'),
			true,
		);
		page.map._saveFailedPrompt = null;
	});
});

describe('The offline notice of a page whose /cool/collab connection is down', function () {
	let page: DocumentPage;
	let rig: CollabReconnectRig;
	const notice = 'Not connected. Your changes are kept on this computer.';

	before(async function () {
		this.timeout(60000);
		page = await openDocumentPage(this, 'text');
	});

	after(function () {
		page?.close();
	});

	const isShown = function (): boolean {
		return page.map.uiManager.hasSnackbar(notice);
	};

	const lastSocket = function (): any {
		return rig.sockets[rig.sockets.length - 1];
	};

	// The connection drops, and the server accepts the sign-in of the reconnect.
	const dropAndReconnect = async function (): Promise<void> {
		rig.drop(lastSocket());
		rig.authenticate(lastSocket());
		await page.waitFor(() => !isShown(), 'the notice to close');
	};

	// The sign-in that runs fails, so a try waits.
	const failSignIn = async function (): Promise<void> {
		lastSocket().close();
		await rig.wait(0);
	};

	// The connection drops, and the sign-in of the reconnect fails, so a try waits.
	const dropAndFail = async function (): Promise<void> {
		rig.drop(lastSocket());
		await failSignIn();
	};

	const click = async function (buttonId: string): Promise<void> {
		const button = await page.waitFor(
			() => page.window.document.querySelector('#snackbar #' + buttonId),
			'the button ' + buttonId + ' of the notice',
		);
		button.click();
	};

	const tryNow = function (): Promise<void> {
		return click('button-button');
	};

	const dismiss = function (): Promise<void> {
		return click('snackbar-dismiss-button-button');
	};

	beforeEach(async function () {
		rig = new CollabReconnectRig(page);
		await rig.signIn();
		// A good reconnect, so a notice that an earlier case dismissed can show again.
		await dropAndReconnect();
	});

	afterEach(async function () {
		await rig.remove();
	});

	it('shows when a try to open the connection fails', async function () {
		await dropAndFail();
		nodeassert.equal(isShown(), true);
	});

	it('stays away when the first try opens the connection', async function () {
		rig.drop(lastSocket());
		nodeassert.equal(isShown(), false);
		rig.authenticate(lastSocket());
		await rig.wait(0);
		nodeassert.equal(isShown(), false);
	});

	it('closes when the connection is open again', async function () {
		await dropAndFail();
		rig.startWaitingTry();
		rig.authenticate(lastSocket());
		await page.waitFor(() => !isShown(), 'the notice to close');
	});

	it('shows once while one try after another fails', async function () {
		await dropAndFail();
		rig.startWaitingTry();
		await failSignIn();
		nodeassert.equal(isShown(), true);
		await dismiss();
		await page.waitFor(() => !isShown(), 'the notice to close');
	});

	it('opens the connection at once when the user asks to try now', async function () {
		await dropAndFail();
		const socketCount = rig.sockets.length;
		await tryNow();
		nodeassert.equal(rig.sockets.length, socketCount + 1);
		nodeassert.equal(rig.waitingTries.length, 0);
	});

	it('shows again when the try that the user asked for fails', async function () {
		await dropAndFail();
		await tryNow();
		await page.waitFor(() => !isShown(), 'the notice to close');
		await failSignIn();
		nodeassert.equal(isShown(), true);
	});

	it('stays closed after the user dismisses it, while the tries fail', async function () {
		await dropAndFail();
		await dismiss();
		await page.waitFor(() => !isShown(), 'the notice to close');
		rig.startWaitingTry();
		await failSignIn();
		nodeassert.equal(isShown(), false);
	});

	it('shows at the next drop after the user dismissed it', async function () {
		await dropAndFail();
		await dismiss();
		rig.startWaitingTry();
		rig.authenticate(lastSocket());
		await rig.wait(0);
		await dropAndFail();
		nodeassert.equal(isShown(), true);
	});

	it('leaves the keyboard focus where it is', async function () {
		const focused = page.window.document.activeElement;
		await dropAndFail();
		await page.waitFor(
			() => page.window.document.querySelector('#snackbar #button-button'),
			'the notice in the page',
		);
		nodeassert.equal(page.window.document.activeElement, focused);
	});
});
