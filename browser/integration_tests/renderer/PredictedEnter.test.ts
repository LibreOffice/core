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

	/// The UNO key codes of the keys that the tests press.
	const KEY_RIGHT = 1027;
	const KEY_HOME = 1028;
	const KEY_END = 1029;
	const KEY_RETURN = 1280;
	/// The modifier that a key code carries for Shift.
	const SHIFT = 4096;

	/// How far a predicted line or caret may lie from the engine's, in twips. The engine rounds
	/// its layout to whole units.
	const TOLERANCE = 20;

	/// A manager of the slides, with a measure for the text that the tests do not type. The
	/// text of the engine comes with the advances of its glyphs.
	class EnterTestManager extends ImpressVectorManager {
		protected _textMeasure(): cool.TextRunMeasure {
			return (run, text) => text.length * (run.fontSize ?? 0) * 0.5;
		}
	}

	/// A point on the slide, in twips.
	interface SlidePoint {
		x: number;
		y: number;
	}

	/// A paragraph of an entry: its text, and the left end and the baseline of its first line,
	/// in twips.
	interface EntryParagraph {
		text: string;
		left: number;
		baseline: number;
	}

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

	let client: any;
	let partId: string;
	let saved: any;

	before(async function () {
		// The bundle is in the renderer folder of the build, next to the compiled helpers.
		const { SocketClient } = require('../helper/SocketClient');
		const { BASE_URL, sampleUrl } = require('../helper/Environment');
		client = await SocketClient.connectAndLoad(
			BASE_URL,
			sampleUrl('impress-vector-typing.fodp'),
		);
		const status = await client.status();
		partId = String(status.parts[0].part);
		client.setClientPart(partId);

		const anyApp = app as any;
		saved = {
			map: anyApp.map,
			impress: anyApp.impress,
			cursor: app.file.textCursor,
			selections: (window as any).TextSelections,
			sendMessage: anyApp.socket.sendMessage,
		};
		anyApp.map = { _docLayer: { _selectedPart: 0, _onUpdateCursor() {} } };
		anyApp.impress = {
			...anyApp.impress,
			partList: [{ part: partId, mode: 0 }],
		};
		(window as any).TextSelections = { isActive: () => false };
		// The tests leave out what the client code asks the engine for, such as fonts.
		anyApp.socket.sendMessage = () => {};
	});

	after(function () {
		const anyApp = app as any;
		if (saved) {
			anyApp.map = saved.map;
			anyApp.impress = saved.impress;
			anyApp.file.textCursor = saved.cursor;
			(window as any).TextSelections = saved.selections;
			anyApp.socket.sendMessage = saved.sendMessage;
		}
		if (client) client.close();
	});

	afterEach(function () {
		// The predicted edits wait for messages that the tests do not send.
		cool.InputSequence.forget();
	});

	function near(actual: number, expected: number, what: string): void {
		nodeassert.ok(
			Math.abs(actual - expected) <= TOLERANCE,
			what + ' is ' + actual + ', the engine has ' + expected,
		);
	}

	/// The newest caret of this view after the mark, once the engine has sent nothing for a
	/// while.
	async function settledCaret(mark: number): Promise<any> {
		let seen = client.messages.length;
		for (let round = 0; round < 25; round++) {
			await new Promise((resolve) => setTimeout(resolve, 400));
			if (client.messages.length === seen) break;
			seen = client.messages.length;
		}
		const carets = client.messages
			.slice(mark)
			.filter((message: any) => message.text.startsWith('invalidatecursor:'));
		nodeassert.ok(carets.length, 'the engine reported no caret');
		const text: string = carets[carets.length - 1].text;
		return JSON.parse(text.substring(text.indexOf('{')));
	}

	/// The rectangle of a caret that the engine reported, in twips.
	function rectangleOf(caret: any): cool.SimpleRectangle {
		const [x, y, width, height] = String(caret.rectangle)
			.split(',')
			.map(Number);
		return new cool.SimpleRectangle(x, y, width, height);
	}

	/// Puts the caret into the line of the sample that holds the text: at its end, or that many
	/// characters from its start. Returns the caret that the engine reports.
	async function putTheCaret(
		text: string,
		fromTheStart?: number,
	): Promise<any> {
		const full = await client.vectorPrimitives(partId);
		let line: SlidePoint | undefined;
		for (const entry of full.objects) {
			const origin = VectorPartManagerBase.entryOrigin(full, entry) ?? {
				x: 0,
				y: 0,
			};
			for (const run of cool.TextRun.collect(entry.primitives))
				if (run.visibleText.includes(text))
					line = {
						x: origin.x + run.x + 50,
						y: origin.y + run.baseline - (run.lineAscent * run.scaleY) / 2,
					};
		}
		nodeassert.ok(line, 'no line of the sample holds "' + text + '"');

		const mark = client.mark();
		client.click(line.x, line.y);
		if (fromTheStart === undefined) client.pressKey(KEY_END);
		else {
			client.pressKey(KEY_HOME);
			for (let step = 0; step < fromTheStart; step++)
				client.pressKey(KEY_RIGHT);
		}
		return settledCaret(mark);
	}

	/// The paragraphs of an entry. Bullets and numbers are left out.
	function paragraphsOf(entry: any): EntryParagraph[] {
		const paragraphs: EntryParagraph[] = [];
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
	function predictedEntry(manager: EnterTestManager): PredictedEntry {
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
		const caret = await settledCaret(mark);
		const after = await client.vectorPrimitives(partId);
		const engine = after.objects.find((entry: any) => entry.id === objectId);
		nodeassert.ok(engine, 'the engine sent no entry ' + objectId);
		return { engine, caret };
	}

	/// Predicts Enter at the caret that putTheCaret puts with the same arguments, then presses
	/// Enter in the engine, and checks that the paragraphs and the caret match.
	async function checkEnter(
		text: string,
		fromTheStart?: number,
	): Promise<void> {
		const caret = await putTheCaret(text, fromTheStart);
		const manager = new EnterTestManager();
		manager.handleVectorPrimitivesResponse(
			await client.vectorPrimitives(partId),
		);
		(app.file as any).textCursor = {
			visible: true,
			rectangle: rectangleOf(caret),
			logical: {
				paragraph: Number(caret.paragraph),
				index: Number(caret.index),
			},
		};
		nodeassert.ok(manager.predictParagraphBreak(), 'Enter was not predicted');
		const { objectId, predicted } = predictedEntry(manager);
		const predictedCaret = app.file.textCursor;

		const { engine, caret: engineCaret } = await enterInTheEngine(objectId);

		const expected = paragraphsOf(engine);
		const actual = paragraphsOf(predicted);
		nodeassert.deepStrictEqual(
			actual.map((paragraph) => paragraph.text),
			expected.map((paragraph) => paragraph.text),
		);
		expected.forEach((paragraph, index) => {
			near(
				actual[index].baseline,
				paragraph.baseline,
				'the baseline of paragraph ' + index,
			);
			near(
				actual[index].left,
				paragraph.left,
				'the left end of paragraph ' + index,
			);
		});

		nodeassert.deepStrictEqual(predictedCaret.logical, {
			paragraph: Number(engineCaret.paragraph),
			index: Number(engineCaret.index),
		});
		const rectangle = rectangleOf(engineCaret);
		near(predictedCaret.rectangle.x1, rectangle.x1, 'the caret x');
		near(predictedCaret.rectangle.y1, rectangle.y1, 'the caret top');
		near(predictedCaret.rectangle.height, rectangle.height, 'the caret height');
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

	// At the start of the first paragraph the break is left to the engine, so only the deletion
	// of the selection shows here. The test changes "First line", so it runs last.
	it('waits for the engine after Enter over a selection when only the deletion shows', async function () {
		await putTheCaret('First line', 0);
		const mark = client.mark();
		client.pressKey(KEY_RIGHT + SHIFT);
		const caret = await settledCaret(mark);
		nodeassert.strictEqual(Number(caret.anchorIndex), 0);
		const manager = new EnterTestManager();
		manager.handleVectorPrimitivesResponse(
			await client.vectorPrimitives(partId),
		);
		(app.file as any).textCursor = {
			visible: true,
			rectangle: rectangleOf(caret),
			logical: {
				paragraph: Number(caret.paragraph),
				index: Number(caret.index),
			},
			anchor: {
				paragraph: Number(caret.anchorParagraph),
				index: Number(caret.anchorIndex),
			},
		};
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
