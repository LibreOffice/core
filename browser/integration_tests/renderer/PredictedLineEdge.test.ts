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

/// Predicts Home and End in a paragraph that wraps, at the caret that the engine reports, then
/// presses the key in the engine and compares the caret.
describe('Integration: predicting Home and End against the engine', function () {
	this.timeout(60000);

	let carets: EngineCaret;

	before(async function () {
		carets = await EngineCaret.open();
	});

	after(function () {
		carets?.close();
	});

	afterEach(function () {
		// The caret moved here waits to be told to the engine, which the tests leave out.
		LocalCaret.forget();
		cool.InputSequence.forget();
	});

	/// Puts the caret three characters into the first line of the wrapped paragraph and then
	/// that many lines down. Predicts Home (step -1) or End (step 1) there, presses the key in
	/// the engine, and checks that the two carets match.
	async function checkLineEdge(
		step: cool.CaretStep,
		linesDown: number,
	): Promise<void> {
		const caret = await carets.putInto('Wrapped words', 3, linesDown);
		const manager = new ImpressVectorManager();
		await carets.show(manager, caret);
		nodeassert.ok(
			manager.moveCaretToLineEdge(step),
			'the move was not predicted',
		);
		const predicted = app.file.textCursor;

		const mark = carets.client.mark();
		carets.client.pressKey(
			step < 0 ? EngineCaret.KEY_HOME : EngineCaret.KEY_END,
		);
		const engine = await carets.settled(mark);

		EngineCaret.checkCaret(predicted, engine, false);
	}

	it('puts the caret where the engine does for End on a line that wraps', async function () {
		await checkLineEdge(1, 0);
	});

	it('puts the caret where the engine does for Home on the first line', async function () {
		await checkLineEdge(-1, 0);
	});

	it('puts the caret where the engine does for Home on a line after a wrap', async function () {
		await checkLineEdge(-1, 1);
	});

	it('puts the caret where the engine does for End on a line between two wraps', async function () {
		await checkLineEdge(1, 1);
	});
});
