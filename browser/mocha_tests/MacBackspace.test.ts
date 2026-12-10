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

describe('Backspace with a modifier on macOS and on other platforms', function () {
	let page: DocumentPage;
	let pageIsMac: boolean;

	before(async function () {
		this.timeout(60000);
		page = await openDocumentPage(this, 'text');
		page.skipNotebookbarKeyboardHintsScan();
		page.serverSays('perm: edit');
		await page.waitFor(() => page.map.isEditMode(), 'edit mode');
		// The page has no server address, and says so in a dialog. Actions do not run while a
		// dialog is open.
		page.map.uiManager.closeModal(
			page.window.JSDialog.generateModalId('empty-host-url-modal'),
		);
		pageIsMac = page.window.L.Browser.mac;
	});

	after(function () {
		page?.close();
	});

	afterEach(function () {
		page.window.L.Browser.mac = pageIsMac;
		const errors = page.errors.splice(0);
		nodeassert.deepEqual(errors, [], 'the page reported no errors');
	});

	function unoKey(name: string): number {
		return page.window.UNOKey[name];
	}

	function unoModifier(name: string): number {
		return page.window.app.UNOModifier[name];
	}

	// The user presses Backspace with the given modifiers in the document. Checks that the page
	// sends the server exactly one key message for it, an input key, and returns its key code.
	function pressBackspace(modifiers: KeyboardEventInit): number {
		const firstNew = page.sent.length;
		page.map._textInput._textArea.dispatchEvent(
			new page.window.KeyboardEvent('keydown', {
				key: 'Backspace',
				code: 'Backspace',
				keyCode: 8,
				which: 8,
				bubbles: true,
				cancelable: true,
				...modifiers,
			}),
		);
		const keyMessages = page.sent
			.slice(firstNew)
			.filter(
				(message) =>
					message.startsWith('key ') || message.startsWith('windowkey '),
			);
		nodeassert.equal(keyMessages.length, 1, 'one key message: ' + keyMessages);
		nodeassert.ok(
			keyMessages[0].startsWith('key type=input '),
			'an input key: ' + keyMessages[0],
		);
		return Number(/ key=(\d+)/.exec(keyMessages[0])[1]);
	}

	it('Option+Backspace on macOS sends Ctrl+Backspace', function () {
		page.window.L.Browser.mac = true;
		nodeassert.equal(
			pressBackspace({ altKey: true }),
			unoKey('BACKSPACE') + unoModifier('CTRL'),
		);
	});

	it('Cmd+Backspace on macOS sends the delete-to-start-of-paragraph key', function () {
		page.window.L.Browser.mac = true;
		nodeassert.equal(
			pressBackspace({ metaKey: true }),
			unoKey('DELETE_TO_BEGIN_OF_PARAGRAPH'),
		);
	});

	it('Alt+Backspace and Ctrl+Backspace keep their modifier on other platforms', function () {
		page.window.L.Browser.mac = false;
		nodeassert.equal(
			pressBackspace({ altKey: true }),
			unoKey('BACKSPACE') + unoModifier('ALT'),
		);
		nodeassert.equal(
			pressBackspace({ ctrlKey: true }),
			unoKey('BACKSPACE') + unoModifier('CTRL'),
		);
	});
});
