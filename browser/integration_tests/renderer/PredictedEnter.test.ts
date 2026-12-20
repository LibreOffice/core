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

/// Predicts Enter on the slide and at the caret that the engine reports, then presses Enter in the
/// engine and compares the paragraphs and the caret.
describe('Integration: predicting Enter against the engine', function () {
	this.timeout(60000);

	/// The UNO key code of Enter.
	const KEY_RETURN = 1280;

	/// The id of an object and the entry that the manager shows for it.
	interface PredictedEntry {
		objectId: number;
		predicted: any;
	}

	/// The entry that the engine sends for an object after a key, and the caret it reports.
	interface EngineAnswer {
		engine: any;
		caret: any;
	}

	let carets: EngineCaret;
	let client: any;
	let partId: string;

	before(async function () {
		carets = await EngineCaret.open();
		client = carets.client;
		partId = carets.partId;
	});

	after(function () {
		carets?.close();
	});

	afterEach(function () {
		// The predicted edits wait for messages that the tests do not send.
		cool.InputSequence.forget();
	});

	/// Each paragraph of an entry and where it starts. Bullets and numbers are left out.
	function paragraphsOf(entry: any): EngineCaret.Place[] {
		const paragraphs: EngineCaret.Place[] = [];
		for (const run of cool.TextRun.collect(entry.primitives)) {
			if (run.paragraph === undefined) continue;
			const paragraph = (paragraphs[run.paragraph] ??= {
				text: '',
				left: Infinity,
				baseline: Infinity,
			});
			paragraph.text += run.visibleText;
			if (run.baseline < paragraph.baseline - 1) {
				paragraph.baseline = run.baseline;
				paragraph.left = run.x;
			} else if (Math.abs(run.baseline - paragraph.baseline) <= 1)
				paragraph.left = Math.min(paragraph.left, run.x);
		}
		return paragraphs;
	}

	/// The object of the newest edit that the manager predicted.
	function predictedEntry(manager: EngineSampleManager): PredictedEntry {
		const objectId: number = (manager as any)._typedEdits.newest().objectId;
		const data = manager.requestPart(
			0,
			cool.VectorMode.Slides,
		) as cool.VectorPrimitivesData;
		return { objectId, predicted: data.objects.get(objectId) };
	}

	/// Presses Enter in the engine and waits for its answer for the object.
	async function enterInTheEngine(objectId: number): Promise<EngineAnswer> {
		const mark = client.mark();
		client.send('key type=input char=13 key=' + KEY_RETURN);
		client.send('key type=up char=0 key=' + KEY_RETURN);
		const caret = await carets.settled(mark);
		const after = await client.vectorPrimitives(partId);
		const engine = after.objects.find((entry: any) => entry.id === objectId);
		nodeassert.ok(engine, 'the engine sent no entry ' + objectId);
		return { engine, caret };
	}

	/// Predicts Enter at the caret that putInto puts with the same arguments, then presses
	/// Enter in the engine, and checks that the paragraphs and the caret match.
	async function checkEnter(
		text: string,
		fromTheStart?: number,
	): Promise<void> {
		const caret = await carets.putInto(text, fromTheStart);
		const manager = new EngineSampleManager();
		await carets.show(manager, caret);
		nodeassert.ok(manager.predictParagraphBreak(), 'Enter was not predicted');
		const { objectId, predicted } = predictedEntry(manager);
		const predictedCaret = app.file.textCursor;

		const { engine, caret: engineCaret } = await enterInTheEngine(objectId);

		EngineCaret.checkPlaces(
			paragraphsOf(predicted),
			paragraphsOf(engine),
			'paragraph',
		);
		EngineCaret.checkCaret(predictedCaret, engineCaret);
	}

	it('puts an empty paragraph where the engine does for Enter at the end of a line', async function () {
		await checkEnter('First line');
	});

	it('moves the text after the caret where the engine does, in a box anchored in the middle', async function () {
		await checkEnter('Centered words here', 'Centered '.length);
	});

	it('starts a new item of a list where the engine puts its text', async function () {
		await checkEnter('Apple');
	});

	it('keeps the space below a paragraph for the paragraph that Enter adds', async function () {
		await checkEnter('Spaced two');
	});

	it('puts the space between paragraphs below the only paragraph of a box', async function () {
		await checkEnter('Lone paragraph here', 'Lone '.length);
	});

	// At the start of the first paragraph the break is left to the engine, so only the deletion
	// of the selection shows here. The test changes "First line", so it runs last.
	it('waits for the engine after Enter over a selection when only the deletion shows', async function () {
		await carets.putInto('First line', 0);
		const mark = client.mark();
		client.pressKey(EngineCaret.KEY_RIGHT + EngineCaret.SHIFT);
		const caret = await carets.settled(mark);
		nodeassert.strictEqual(Number(caret.anchorIndex), 0);
		const manager = new EngineSampleManager();
		await carets.show(manager, caret);
		nodeassert.ok(manager.predictParagraphBreak(), 'the deletion did not show');
		const { objectId, predicted } = predictedEntry(manager);
		const shown = paragraphsOf(predicted).map((paragraph) => paragraph.text);
		nodeassert.strictEqual(shown[0], 'irst line');
		nodeassert.strictEqual(manager.canPredictAtCaret(), false);

		const { engine } = await enterInTheEngine(objectId);
		const answered = paragraphsOf(engine).map((paragraph) => paragraph.text);
		nodeassert.strictEqual(answered.length, shown.length + 1);
		nodeassert.deepStrictEqual(answered.slice(1), shown);
	});
});
