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

/// A line of text and where it starts: its left end and its baseline, in twips.
interface LinePlace {
	text: string;
	left: number;
	baseline: number;
}

/// Where a press is, in twips, and the id of the text box that it lands in.
interface PressOnTextBox {
	x: number;
	y: number;
	id: number;
}

/// Starts a text edit by a press here and in the engine, and compares the text of the edit and the
/// caret. Escape ends the edit before the next test.
describe('Integration: starting a text edit against the engine', function () {
	this.timeout(60000);

	const KEY_ESCAPE = 1281;

	/// How far a text line or caret shown here may lie from the engine's, in twips.
	const TOLERANCE = 20;

	/// A manager of the slides, with a measure for the text that the tests do not type.
	/// The text of the engine comes with the advances of its glyphs.
	class EditStartTestManager extends ImpressVectorManager {
		protected _textMeasure(): cool.TextRunMeasure {
			return (run, text) => text.length * (run.fontSize ?? 0) * 0.5;
		}
	}

	let client: any;
	let partId: string;
	let viewId: number;
	let saved: any;

	before(async function () {
		const { SocketClient } = require('../helper/SocketClient');
		const { BASE_URL, sampleUrl } = require('../helper/Environment');
		client = await SocketClient.connectAndLoad(
			BASE_URL,
			sampleUrl('impress-vector-typing.fodp'),
		);
		const status = await client.status();
		partId = String(status.parts[0].part);
		viewId = Number(status.viewid);
		client.setClientPart(partId);

		const anyApp = app as any;
		saved = {
			map: anyApp.map,
			impress: anyApp.impress,
			cursor: app.file.textCursor,
			selections: (window as any).TextSelections,
			sendMessage: anyApp.socket.sendMessage,
		};
		anyApp.map = {
			_docLayer: {
				_selectedPart: 0,
				_viewId: viewId,
				_onUpdateCursor() {},
				_onCursorVisibleMsg(message: string) {
					app.file.textCursor.visible = message === 'cursorvisible: true';
				},
			},
		};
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

	afterEach(async function () {
		cool.InputSequence.forget();
		// Escape ends the edit, and a second one drops the selection.
		const mark = client.mark();
		client.pressKey(KEY_ESCAPE);
		client.pressKey(KEY_ESCAPE);
		await settled(mark);
	});

	function near(actual: number, expected: number, what: string): void {
		nodeassert.ok(
			Math.abs(actual - expected) <= TOLERANCE,
			what + ' is ' + actual + ', the engine has ' + expected,
		);
	}

	/// Returns the messages after the mark, once the engine has sent nothing for a while.
	async function settled(mark: number): Promise<any[]> {
		let seen = client.messages.length;
		for (let round = 0; round < 25; round++) {
			await new Promise((resolve) => setTimeout(resolve, 400));
			if (client.messages.length === seen) break;
			seen = client.messages.length;
		}
		return client.messages.slice(mark);
	}

	/// The entry of the text edit of this view in the part, which the engine has to have sent.
	function engineEditOf(data: any): any {
		const edit = data.objects.find(
			(entry: any) =>
				entry.kind === 'texteditoverlay' && entry.viewId === viewId,
		);
		nodeassert.ok(edit, 'the engine started no edit');
		return edit;
	}

	/// The newest caret of this view among the messages.
	function caretIn(messages: any[]): any {
		const carets = messages.filter((message: any) =>
			message.text.startsWith('invalidatecursor:'),
		);
		nodeassert.ok(carets.length, 'the engine reported no caret');
		const text: string = carets[carets.length - 1].text;
		return JSON.parse(text.substring(text.indexOf('{')));
	}

	/// Each line of the text of an entry: its text, its left end and its baseline, in twips.
	/// Bullets and numbers are left out.
	function linesOf(data: any, entry: any): LinePlace[] {
		const origin = VectorPartManagerBase.entryOrigin(data, entry) ?? {
			x: 0,
			y: 0,
		};
		const lines = new Map<number, LinePlace>();
		for (const run of cool.TextRun.collect(entry.primitives)) {
			const key = Math.round(run.baseline / 10);
			const line = lines.get(key) ?? {
				text: '',
				left: Infinity,
				baseline: origin.y + run.baseline,
			};
			line.text += run.visibleText;
			line.left = Math.min(line.left, origin.x + run.x);
			lines.set(key, line);
		}
		return [...lines.values()].sort((a, b) => a.baseline - b.baseline);
	}

	/// Where a press that many characters into the text is, in twips, and the id of its text
	/// box.
	function pressInto(
		data: any,
		text: string,
		intoTheText: number,
	): PressOnTextBox {
		let press: PressOnTextBox | undefined;
		for (const entry of data.objects) {
			const origin = VectorPartManagerBase.entryOrigin(data, entry) ?? {
				x: 0,
				y: 0,
			};
			for (const run of cool.TextRun.collect(entry.primitives))
				if (run.visibleText.includes(text)) {
					// The engine sends the advances of its glyphs, so the press
					// lands on a character boundary.
					const positions = run.characterPositions(
						new cool.TextMeasurer(() => 0),
					);
					const boundary = run.visibleText.indexOf(text) + intoTheText;
					press = {
						x: origin.x + run.slideX(positions[boundary]),
						y: origin.y + run.baseline - (run.lineAscent * run.scaleY) / 2,
						id: entry.id,
					};
				}
		}
		nodeassert.ok(press, 'no line of the sample holds "' + text + '"');
		return press;
	}

	/// Checks that the lines of an entry lie where the engine has those of another one.
	function checkLines(
		data: any,
		entry: any,
		engineData: any,
		engineEntry: any,
	): void {
		const expected = linesOf(engineData, engineEntry);
		const actual = linesOf(data, entry);
		nodeassert.deepStrictEqual(
			actual.map((line) => line.text),
			expected.map((line) => line.text),
		);
		expected.forEach((line, index) => {
			near(
				actual[index].baseline,
				line.baseline,
				'the baseline of line ' + index,
			);
			near(actual[index].left, line.left, 'the left end of line ' + index);
		});
	}

	/// Starts the edit with a press that many characters into the text, here and then in the
	/// engine, and checks that the text and the caret match.
	async function checkEditStart(
		text: string,
		intoTheText: number,
	): Promise<void> {
		const press = pressInto(
			await client.vectorPrimitives(partId),
			text,
			intoTheText,
		);

		app.file.textCursor = { visible: false } as any;
		const manager = new EditStartTestManager();
		manager.handleVectorPrimitivesResponse(
			await client.vectorPrimitives(partId),
		);
		nodeassert.ok(
			manager.pressEditsTextAt(press.x, press.y, press.id),
			'the press is not on the text',
		);
		nodeassert.ok(
			manager.beginTextEditAt(press.x, press.y, press.id),
			'the edit did not start here',
		);
		const shown = manager.requestPart(0, cool.VectorMode.Slides) as any;
		const shownEdit = shown.objects.get(-2 - viewId);
		const shownCaret = app.file.textCursor;

		const mark = client.mark();
		client.click(press.x, press.y);
		const engineCaret = caretIn(await settled(mark));
		const after = await client.vectorPrimitives(partId);
		const engineEdit = engineEditOf(after);
		nodeassert.strictEqual(engineEdit.id, -2 - viewId);
		nodeassert.strictEqual(engineEdit.parent, press.id);

		checkLines(shown, shownEdit, after, engineEdit);

		nodeassert.deepStrictEqual(shownCaret.logical, {
			paragraph: Number(engineCaret.paragraph),
			index: Number(engineCaret.index),
		});
		const [x, y, , height] = String(engineCaret.rectangle)
			.split(',')
			.map(Number);
		near(shownCaret.rectangle.x1, x, 'the caret x');
		near(shownCaret.rectangle.y1, y, 'the caret top');
		near(shownCaret.rectangle.height, height, 'the caret height');
	}

	it('puts the caret where the engine does for a press in a line', async function () {
		await checkEditStart('First line', 3);
	});

	it('puts the caret where the engine does in a box anchored in the middle', async function () {
		await checkEditStart('Centered words here', 9);
	});

	it('shows the items of a list where the engine does when their edit starts', async function () {
		await checkEditStart('Banana', 2);
	});

	// A press on the box of an edit that ended here starts a new edit before the engine
	// answers, with the text from the entry of the ended edit. The engine places that entry at
	// the box of the text, inside the box of the object.
	it('shows the text of an edit that ended here where the object draws it', async function () {
		const before = await client.vectorPrimitives(partId);
		const press = pressInto(before, 'First line', 3);
		const mark = client.mark();
		client.click(press.x, press.y);
		await settled(mark);
		const during = await client.vectorPrimitives(partId);
		const engineEdit = engineEditOf(during);

		app.file.textCursor = { visible: true } as any;
		const manager = new EditStartTestManager();
		manager.handleVectorPrimitivesResponse(during);
		nodeassert.strictEqual(manager.endTextEditHere(), press.id);
		nodeassert.ok(
			manager.beginTextEditAt(press.x, press.y, press.id),
			'the edit did not start here again',
		);
		const shown = manager.requestPart(0, cool.VectorMode.Slides) as any;
		checkLines(
			shown,
			shown.objects.get(-2 - viewId),
			before,
			before.objects.find((entry: any) => entry.id === press.id),
		);
	});
});
