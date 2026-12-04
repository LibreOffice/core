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

describe('Caret keys in a document drawn from vector primitives', function () {
	let page: DocumentPage;
	// The caret moves that the keys asked for, and the keys that went to the server.
	let moves: string[];
	let sentKeys: number[];
	// What a caret move answers: true when the caret moved here.
	let movesHere: boolean;

	const SHIFT = 4096;
	const CTRL = 8192;
	const UNO_HOME = 1028;

	before(async function () {
		this.timeout(60000);
		page = await openDocumentPage(this, 'text');
		page.serverSays('perm: edit');
		await page.waitFor(() => page.map.isEditMode(), 'edit mode');

		// The text and its caret are covered by the tests of the managers. Here the page
		// records which move a key asks for.
		const renderManager = page.window.eval('RenderManager');
		renderManager.drawsFromPrimitives = () => true;
		for (const move of [
			'moveCaretByCharacter',
			'moveCaretByWord',
			'moveCaretByLine',
			'moveCaretToLineEdge',
			'moveCaretToTextEdge',
		])
			renderManager[move] = (step: number, extend: boolean) => {
				moves.push(move + ' ' + step + (extend ? ' extend' : ''));
				return movesHere;
			};
	});

	after(function () {
		page?.close();
	});

	beforeEach(function () {
		moves = [];
		sentKeys = [];
		movesHere = true;
	});

	afterEach(function () {
		nodeassert.deepEqual(page.errors, [], 'the page reported no errors');
	});

	// The modifier keys held during a key press. A key that is not named is up.
	interface KeyModifiers {
		shift?: boolean;
		ctrl?: boolean;
	}

	// Presses the key with those modifiers in the document.
	function press(
		keyCode: number,
		code: string,
		modifiers: KeyModifiers = {},
	): void {
		page.map.keyboard._handleKeyEvent(
			{
				type: 'keydown',
				keyCode,
				code,
				key: code,
				charCode: 0,
				location: 0,
				isComposing: false,
				shiftKey: modifiers.shift === true,
				ctrlKey: modifiers.ctrl === true,
				altKey: false,
				metaKey: false,
				preventDefault: () => {},
				stopPropagation: () => {},
			},
			(_type: string, _charCode: number, unoKeyCode: number) => {
				sentKeys.push(unoKeyCode);
			},
		);
	}

	it('moves the caret to the start and the end of its line for Home and End', function () {
		press(36, 'Home');
		press(35, 'End');
		nodeassert.deepStrictEqual(moves, [
			'moveCaretToLineEdge -1',
			'moveCaretToLineEdge 1',
		]);
		nodeassert.deepStrictEqual(sentKeys, []);
	});

	it('selects to the start and the end of the line for Shift with Home and End', function () {
		press(36, 'Home', { shift: true });
		press(35, 'End', { shift: true });
		nodeassert.deepStrictEqual(moves, [
			'moveCaretToLineEdge -1 extend',
			'moveCaretToLineEdge 1 extend',
		]);
		nodeassert.deepStrictEqual(sentKeys, []);
	});

	it('moves the caret to the start and the end of the text for Control with Home and End', function () {
		press(36, 'Home', { ctrl: true });
		press(35, 'End', { ctrl: true });
		press(35, 'End', { ctrl: true, shift: true });
		nodeassert.deepStrictEqual(moves, [
			'moveCaretToTextEdge -1',
			'moveCaretToTextEdge 1',
			'moveCaretToTextEdge 1 extend',
		]);
		nodeassert.deepStrictEqual(sentKeys, []);
	});

	it('moves the caret by character, by line and by word for the arrow keys', function () {
		press(37, 'ArrowLeft');
		press(39, 'ArrowRight', { shift: true });
		press(38, 'ArrowUp');
		press(40, 'ArrowDown', { shift: true });
		press(37, 'ArrowLeft', { ctrl: true });
		press(39, 'ArrowRight', { ctrl: true, shift: true });
		nodeassert.deepStrictEqual(moves, [
			'moveCaretByCharacter -1',
			'moveCaretByCharacter 1 extend',
			'moveCaretByLine -1',
			'moveCaretByLine 1 extend',
			'moveCaretByWord -1',
			'moveCaretByWord 1 extend',
		]);
		nodeassert.deepStrictEqual(sentKeys, []);
	});

	it('sends the key to the server when the caret does not move here', function () {
		movesHere = false;
		press(36, 'Home');
		press(36, 'Home', { ctrl: true, shift: true });
		nodeassert.deepStrictEqual(sentKeys, [UNO_HOME, UNO_HOME | SHIFT | CTRL]);
	});
});
