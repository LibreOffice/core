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

// The server stores an uploaded file to insert as it receives it, and the engine keeps an image
// inserted from a file with that file. So the bytes of the upload are the bytes the document
// gets, and these tests check the upload and the insert command that follows it.
describe('Inserting an AI generated image in a document window', function () {
	let page: DocumentPage;
	// Each upload of a file to insert, in order: the file it carries and the name the server
	// gave the staged file.
	let uploads: { file: any; stagedName: string }[];

	before(async function () {
		this.timeout(60000);
		page = await openDocumentPage(this, 'text');
		page.serverSays('perm: edit');
		await page.waitFor(() => page.map.isEditMode(), 'edit mode');
		page.skipNotebookbarKeyboardHintsScan();
		answerUploads();
		// The user has read the first use notice already, so a request goes out when it is
		// sent.
		page.window.prefs.set('aichat.firstUseNotice', '1');
		page.map.isAIConfigured = true;
		page.window.JSDialog.getAIChatSidebar().show();
		await page.waitFor(
			() => page.window.document.querySelector('#aichat-input.ui-textarea'),
			'the AI chat input',
		);
	});

	after(function () {
		page?.close();
	});

	beforeEach(function () {
		uploads = [];
	});

	afterEach(function () {
		nodeassert.deepEqual(page.errors, [], 'the page reported no errors');
	});

	// The server's side of an upload to the insertfile endpoint: the upload is recorded, and
	// the reply names the staged file the way the server names it. Other requests go on as
	// before.
	function answerUploads(): void {
		const request = page.window.XMLHttpRequest.prototype;
		const open = request.open;
		const send = request.send;
		request.open = function (method: string, address: string, async?: boolean) {
			this.isInsertFileUpload =
				method === 'POST' && address.includes('/insertfile');
			if (!this.isInsertFileUpload) open.call(this, method, address, async);
		};
		request.send = function (body: any) {
			if (!this.isInsertFileUpload) return send.call(this, body);
			const file = body.get('file');
			const stagedName = '0123456789abcdef-' + file.name;
			uploads.push({ file: file, stagedName: stagedName });
			page.window.setTimeout(() => {
				this.status = 200;
				this.responseText = stagedName;
				this.readyState = 4;
				this.onreadystatechange();
			}, 0);
		};
	}

	function bytesOf(blob: any): Promise<number[]> {
		return new Promise((resolve, reject) => {
			const reader = new page.window.FileReader();
			reader.onload = () => resolve(Array.from(new Uint8Array(reader.result)));
			reader.onerror = () => reject(reader.error);
			reader.readAsArrayBuffer(blob);
		});
	}

	function base64Of(bytes: number[]): string {
		return Buffer.from(bytes).toString('base64');
	}

	// Asks for an image, answers with the given bytes as the image provider's base64, and
	// clicks Insert under the answer. Resolves with what the page sent from the click on.
	async function insertGeneratedImage(bytes: number[]): Promise<string[]> {
		const document = page.window.document;
		const input = document.querySelector('#aichat-input.ui-textarea');
		input.value = 'Draw a lighthouse';
		for (const type of ['input', 'keyup', 'change'])
			input.dispatchEvent(new page.window.Event(type, { bubbles: true }));
		const sentBeforeRequest = page.sent.length;
		const sendButton = await page.waitFor(
			() => document.querySelector('#aichat-send-btn button:not([disabled])'),
			'send to be enabled',
		);
		sendButton.click();

		const request = await page.waitFor(
			() =>
				page.sent
					.slice(sentBeforeRequest)
					.find((message) => message.startsWith('aichat: ')),
			'the AI request',
		);
		const requestId = JSON.parse(
			request.substring('aichat: '.length),
		).requestId;
		const insertButtons = '[id^="aichat-insert-img-"][id$="-button"]';
		const insertButtonsBefore = document.querySelectorAll(insertButtons).length;
		page.serverSays(
			'aichatresult: ' +
				JSON.stringify({
					requestId: requestId,
					success: true,
					imageData: base64Of(bytes),
				}),
		);
		const insertButton = await page.waitFor(() => {
			const buttons = document.querySelectorAll(insertButtons);
			return buttons.length > insertButtonsBefore ?
					buttons[buttons.length - 1]
				:	null;
		}, 'the Insert button under the image');

		const sentBeforeInsert = page.sent.length;
		const uploadsBefore = uploads.length;
		insertButton.click();
		await page.waitFor(
			() => page.sent.slice(sentBeforeInsert).includes('getchildid'),
			'the page to ask for its child id',
		);
		page.serverSays('getchildid: id=0123456789abcdef');
		await page.waitFor(
			() =>
				page.sent
					.slice(sentBeforeInsert)
					.some((message) => message.startsWith('insertfile ')),
			'the insert command',
		);
		nodeassert.equal(
			uploads.length,
			uploadsBefore + 1,
			'one upload per Insert',
		);
		return page.sent.slice(sentBeforeInsert);
	}

	// The start of a JPEG file with a comment segment, which stands for the metadata a provider
	// writes into the file.
	const jpegWithComment = [
		0xff, 0xd8, 0xff, 0xfe, 0x00, 0x0c, 0x41, 0x49, 0x20, 0x6d, 0x61, 0x72,
		0x6b, 0x69, 0x6e, 0x67, 0xff, 0xd9,
	];

	it('the uploaded file has exactly the bytes the provider sent, and goes in as a graphic', async function () {
		const sent = await insertGeneratedImage(jpegWithComment);

		const upload = uploads[uploads.length - 1];
		nodeassert.deepEqual(await bytesOf(upload.file), jpegWithComment);
		nodeassert.deepEqual(
			sent.filter((message) => message.startsWith('insertfile ')),
			['insertfile name=' + upload.stagedName + ' type=graphic'],
		);
	});

	it('no clipboard paste reaches the server', async function () {
		const sent = await insertGeneratedImage(jpegWithComment);

		// A paste goes out as binary in a document window.
		nodeassert.deepEqual(
			sent.filter(
				(message) => message.startsWith('paste') || message === '<binary>',
			),
			[],
		);
	});

	it('the document selection is cleared before the image goes in', async function () {
		const sent = await insertGeneratedImage(jpegWithComment);

		const reset = sent.indexOf('resetselection');
		const insert = sent.findIndex((message) =>
			message.startsWith('insertfile '),
		);
		nodeassert.ok(reset >= 0, 'the selection is cleared');
		nodeassert.ok(reset < insert, 'the selection is cleared first');
	});

	const formats = [
		{
			format: 'a JPEG',
			bytes: jpegWithComment,
			name: 'ai-image.jpg',
			type: 'image/jpeg',
		},
		{
			format: 'a PNG',
			bytes: [0x89, 0x50, 0x4e, 0x47, 0x0d, 0x0a, 0x1a, 0x0a, 0, 0, 0, 0],
			name: 'ai-image.png',
			type: 'image/png',
		},
		{
			format: 'a GIF',
			bytes: [0x47, 0x49, 0x46, 0x38, 0x39, 0x61, 1, 0, 1, 0],
			name: 'ai-image.gif',
			type: 'image/gif',
		},
		{
			format: 'a WebP',
			bytes: [0x52, 0x49, 0x46, 0x46, 4, 0, 0, 0, 0x57, 0x45, 0x42, 0x50],
			name: 'ai-image.webp',
			type: 'image/webp',
		},
		{
			format: 'an unknown',
			bytes: [1, 2, 3, 4],
			name: 'ai-image.png',
			type: 'image/png',
		},
	];

	for (const format of formats) {
		it(
			format.format +
				' image is uploaded as ' +
				format.name +
				' of type ' +
				format.type,
			async function () {
				await insertGeneratedImage(format.bytes);

				const file = uploads[uploads.length - 1].file;
				nodeassert.deepEqual(
					{ name: file.name, type: file.type },
					{ name: format.name, type: format.type },
				);
			},
		);
	}
});
