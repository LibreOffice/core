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

/// A click on the edited text only moves the caret in the engine. The caret update names the press,
/// or the release after a press in selected text, and no content changes.
describe('Integration: a click on the text of the running edit against the engine', function () {
	this.timeout(60000);

	/// How long the engine may take to apply the click.
	const ANSWER_TIMEOUT_MS = 10000;

	let carets: EngineCaret;
	let client: any;
	let partId: string;
	// The bundle is in the renderer folder of the build, next to the compiled helpers.
	const {
		answersInput,
		jsonOf,
		vectorAnswerOf,
	} = require('../helper/SocketClient');

	/// The numbers of the press and the release of a click, and the messages from the press on.
	interface ClickAnswer {
		press: number;
		release: number;
		messages: any[];
	}

	before(async function () {
		carets = await EngineCaret.open();
		client = carets.client;
		partId = carets.partId;
	});

	after(function () {
		carets?.close();
	});

	/// Clicks that many characters into the line that holds the text, and waits until the
	/// engine has applied the click.
	async function click(
		text: string,
		intoTheText: number,
	): Promise<ClickAnswer> {
		const point = EngineCaret.pressInto(
			await client.vectorPrimitives(partId),
			text,
			intoTheText,
		);
		const mark = client.mark();
		const release = client.clickNumbered(point.x, point.y);
		await client.waitFor(
			(message: any) => answersInput(message, release),
			ANSWER_TIMEOUT_MS,
			mark,
		);
		return {
			press: release - 1,
			release,
			messages: client.messages.slice(mark),
		};
	}

	/// The input numbers of the caret updates among the messages.
	function caretNumbers(messages: any[]): number[] {
		return messages
			.filter((message) => message.text.startsWith('invalidatecursor:'))
			.map((message) => Number(jsonOf(message).inputSequence));
	}

	function changesContent(messages: any[]): boolean {
		return messages.some(
			(message) =>
				vectorAnswerOf(message, partId)?.type === 'vectorprimitivesdelta',
		);
	}

	it('moves the caret on the press and leaves the content as it is', async function () {
		await carets.putInto('First line');
		const answer = await click('First line', 3);
		nodeassert.ok(
			caretNumbers(answer.messages).some((number) => number >= answer.press),
			'no caret update names the press',
		);
		nodeassert.strictEqual(changesContent(answer.messages), false);
	});

	it('moves the caret on the release after a press in selected text', async function () {
		await carets.putInto('First line');
		// Shift+Home selects from the end of the line to its start.
		client.pressKey(EngineCaret.KEY_HOME + EngineCaret.SHIFT);
		await carets.quiet();

		const answer = await click('First line', 3);
		nodeassert.ok(
			caretNumbers(answer.messages).some((number) => number >= answer.release),
			'no caret update names the release',
		);
		nodeassert.strictEqual(changesContent(answer.messages), false);
	});
});
