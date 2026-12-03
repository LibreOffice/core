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

import { strict as nodeassert } from 'assert';
import { SocketClient } from './helper/SocketClient';
import { BASE_URL, sampleUrl } from './helper/Environment';
import {
	Key,
	TWIPS_PER_CM,
	centerOf,
	entriesOf,
	entryWithFill,
	findTextPortion,
} from './helper/VectorJson';

/// How long the engine may take to apply the input and say so.
const ANSWER_TIMEOUT_MS = 10000;

describe('Integration: the answer to numbered input', function () {
	this.timeout(60000);

	let client: SocketClient;
	let slideIds: string[];
	/// The number of the last numbered input. The kit takes only rising numbers.
	let sequence = 0;

	before(async function () {
		client = await SocketClient.connectAndLoad(
			BASE_URL,
			sampleUrl('impress-vector-edits.fodp'),
		);
		const status = await client.status();
		slideIds = status.parts.map((part: any) => String(part.part));
	});

	after(function () {
		if (client) client.close();
	});

	function numbered(message: string): number {
		client.send(message + ' sequence=' + String(++sequence));
		return sequence;
	}

	function clickNumbered(x: number, y: number): number {
		const at = ' x=' + String(Math.round(x)) + ' y=' + String(Math.round(y));
		numbered('mouse type=buttondown' + at + ' count=1 buttons=1 modifier=0');
		return numbered(
			'mouse type=buttonup' + at + ' count=1 buttons=1 modifier=0',
		);
	}

	function isAnswer(text: string, number: number): boolean {
		return text === 'inputapplied: inputSequence=' + String(number);
	}

	/// A click on the empty slide changes nothing, so only inputapplied answers it.
	it('answers a click that changed nothing with the number of its release', async function () {
		const partId = slideIds[1];
		client.setClientPart(partId);
		await client.vectorPrimitives(partId);

		const mark = client.mark();
		const release = clickNumbered(20 * TWIPS_PER_CM, 14 * TWIPS_PER_CM);
		await client.waitFor(
			(message) => isAnswer(message.text, release),
			ANSWER_TIMEOUT_MS,
			mark,
		);
	});

	it('answers a change after the delta that carries it', async function () {
		const partId = slideIds[1];
		client.setClientPart(partId);
		const full = await client.vectorPrimitives(partId);
		const moved = entryWithFill(full, '#4472c4');
		nodeassert.ok(moved, 'the blue rectangle should name its fill');

		const mark = client.mark();
		const center = centerOf(moved);
		clickNumbered(center.x, center.y);
		numbered('key type=input char=0 key=' + String(Key.RIGHT));
		const last = numbered('key type=up char=0 key=' + String(Key.RIGHT));

		const answer = await client.waitFor(
			(message) => isAnswer(message.text, last),
			ANSWER_TIMEOUT_MS,
			mark,
		);
		const messages = client.messages.slice(mark);
		const delta = messages.findIndex((message) =>
			message.text.startsWith('zstdvectorprimitivesdelta:'),
		);
		nodeassert.ok(delta >= 0, 'the move sent no delta');
		nodeassert.ok(
			delta < messages.indexOf(answer),
			'the answer came before the delta',
		);
	});

	it('sends no answer to a session that holds no vector part', async function () {
		const other = await SocketClient.connectAndLoad(
			BASE_URL,
			sampleUrl('impress-vector-edits.fodp'),
		);
		try {
			const at = ' x=' + String(Math.round(20 * TWIPS_PER_CM)) + ' y=100';
			other.send(
				'mouse type=buttondown' +
					at +
					' count=1 buttons=1 modifier=0 sequence=1',
			);
			other.send(
				'mouse type=buttonup' + at + ' count=1 buttons=1 modifier=0 sequence=2',
			);
			await other.status();

			const partId = slideIds[1];
			client.setClientPart(partId);
			await client.vectorPrimitives(partId);
			const mark = client.mark();
			const release = clickNumbered(20 * TWIPS_PER_CM, 14 * TWIPS_PER_CM);
			await client.waitFor(
				(message) => isAnswer(message.text, release),
				ANSWER_TIMEOUT_MS,
				mark,
			);

			// The status comes after every earlier message to the other session.
			await other.status();
			nodeassert.ok(
				!other.messages.some((message) =>
					message.text.startsWith('inputapplied:'),
				),
				'a session without vector parts got an answer',
			);
		} finally {
			other.close();
		}
	});

	it('counts a numbered selection of objects as applied input', async function () {
		const partId = slideIds[1];
		client.setClientPart(partId);
		const full = await client.vectorPrimitives(partId);
		const blue = entryWithFill(full, '#4472c4');
		nodeassert.ok(blue, 'the blue rectangle should name its fill');

		const mark = client.mark();
		const selection = numbered('selectobjects ids=' + String(blue.id));
		await client.waitFor(
			(m) => isAnswer(m.text, selection),
			ANSWER_TIMEOUT_MS,
			mark,
		);
		nodeassert.ok(
			!client.messages
				.slice(mark)
				.some((m) => m.text.startsWith('error: cmd=selectobjects')),
			'the kit refused the numbered selection',
		);
	});

	it('numbers the message that shows the caret', async function () {
		const partId = slideIds[2];
		client.setClientPart(partId);
		const full = await client.vectorPrimitives(partId);
		const box = entriesOf(full).find((entry) =>
			findTextPortion(entry, 'Hello'),
		);
		nodeassert.ok(box, 'the slide should hold the text box');

		// Typing on the selected box begins the edit of its text, which shows the caret.
		const mark = client.mark();
		const first = numbered('selectobjects ids=' + String(box.id));
		numbered('key type=input char=120 key=0');
		const last = numbered('key type=up char=120 key=0');
		const shown = await client.waitForPrefix(
			'cursorvisible: true',
			ANSWER_TIMEOUT_MS,
			mark,
		);
		const found = /^cursorvisible: true inputSequence=(\d+)$/.exec(shown.text);
		nodeassert.ok(found, 'the message has no number: ' + shown.text);
		const number = Number(found[1]);
		nodeassert.ok(number > first && number <= last, shown.text);
	});
});
