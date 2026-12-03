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

describe('MouseControl: a drag from inside the selection', function () {
	let savedEditsTextHere: () => boolean;
	let savedScale: number;

	beforeEach(function () {
		savedEditsTextHere = (MouseControl as any).editsTextHere;
		savedScale = app.dpiScale;
		app.dpiScale = 1;
	});
	afterEach(function () {
		(MouseControl as any).editsTextHere = savedEditsTextHere;
		app.dpiScale = savedScale;
	});

	// A press that has been held for a second before the pointer moves.
	function heldPress(): any {
		const control = Object.create(MouseControl.prototype);
		control.timeOfPress = Date.now() - 1000;
		control.timeOfFirstDragMove = 0;
		return control;
	}

	it('moves the text edited here only once the pointer has moved clearly', function () {
		(MouseControl as any).editsTextHere = () => true;
		const control = heldPress();
		nodeassert.strictEqual(control.isClearSelectionDrag([3, 0]), false);
		nodeassert.ok(control.isClearSelectionDrag([11, 0]));
	});

	it('moves another selection once the button has been held', function () {
		(MouseControl as any).editsTextHere = () => false;
		nodeassert.ok(heldPress().isClearSelectionDrag([3, 0]));
	});
});

describe('MouseControl: a click shown here', function () {
	let savedToDocumentPoint: (point: cool.SimplePoint) => cool.SimplePoint;
	let savedMap: any;
	let savedSequence: number;
	let sent: string[];

	useMouseMessageCodes();

	beforeEach(function () {
		savedToDocumentPoint = (MouseControl as any).toDocumentPoint;
		savedMap = app.map;
		sent = [];
		// Messages are numbered from 10, with no ticket waiting.
		savedSequence = app.file.inputSequence;
		app.file.inputSequence = 10;
		cool.InputSequence.forget();
		app.map = {
			_docLayer: {
				_postMouseEvent: (
					type: string,
					_x: number,
					_y: number,
					_count: number,
					_buttons: number,
					_modifier: number,
					tickets: cool.InputTicket[],
				) => sent.push(cool.InputSequence.stamp('mouse type=' + type, tickets)),
			},
		} as any;
	});
	afterEach(function () {
		(MouseControl as any).toDocumentPoint = savedToDocumentPoint;
		app.map = savedMap;
		app.file.inputSequence = savedSequence;
		cool.InputSequence.forget();
	});

	function clickAt(documentPoint: cool.SimplePoint): void {
		(MouseControl as any).toDocumentPoint = () => documentPoint;
		const control = Object.create(MouseControl.prototype);
		const clickInfo = {
			sendingPosition: new cool.SimplePoint(0, 0),
			buttons: app.LOButtons.left,
			modifier: 0,
		};
		control.sendClick(clickInfo, 1, true);
	}

	// The tickets that hold the number of a message, which must be the one stamped last.
	function ticketsOf(message: string): cool.InputTicket[] {
		return cool.InputSequence.unstamp(message)?.tickets ?? [];
	}

	it('marks the press and the release as shown here', function () {
		clickAt(new cool.SimplePoint(100, 200));
		nodeassert.strictEqual(sent.length, 2);
		nodeassert.strictEqual(ticketsOf(sent[1]).length, 1);
	});

	it('leaves the next message unmarked when the click has no page under it', function () {
		clickAt(new cool.SimplePoint(NaN, NaN));
		nodeassert.strictEqual(sent.length, 0);
		const next = cool.InputSequence.stamp('key type=input char=97 key=0');
		nodeassert.deepStrictEqual(ticketsOf(next), []);
	});
});

describe('MouseControl: a press during a text edit', function () {
	let savedInstance: any;
	let savedAnswersPointer: () => boolean;
	let savedEndTheEdit: () => boolean;
	let savedVisible: boolean;
	let ended: number;

	useMouseMessageCodes();

	beforeEach(function () {
		savedInstance = (RenderManager as any)._instance;
		savedAnswersPointer = RenderGeometrySection.answersPointer;
		savedEndTheEdit = ClassicPageContext.endTheEdit;
		savedVisible = app.file.textCursor.visible;
		ended = 0;
		// The edited text is the strip from y 1000 to 2000.
		(RenderManager as any)._instance = {
			pressIsInEditedText: (_x: number, y: number) => y >= 1000 && y <= 2000,
		};
		RenderGeometrySection.answersPointer = () => true;
		ClassicPageContext.endTheEdit = () => {
			++ended;
			return true;
		};
		app.file.textCursor.visible = true;
	});
	afterEach(function () {
		(RenderManager as any)._instance = savedInstance;
		RenderGeometrySection.answersPointer = savedAnswersPointer;
		ClassicPageContext.endTheEdit = savedEndTheEdit;
		app.file.textCursor.visible = savedVisible;
	});

	function press(y: number, modifier = 0): boolean {
		const control = Object.create(MouseControl.prototype);
		return control.endTextEditByPress({
			sendingPosition: { x: 500, y },
			buttons: app.LOButtons.left,
			modifier,
		});
	}

	it('ends the edit for a press outside the edited text', function () {
		nodeassert.ok(press(3000));
		nodeassert.strictEqual(ended, 1);
	});

	it('keeps the edit for a press on the edited text', function () {
		nodeassert.strictEqual(press(1500), false);
		nodeassert.strictEqual(ended, 0);
	});

	it('leaves a press with a modifier to the engine', function () {
		nodeassert.strictEqual(press(3000, app.UNOModifier.SHIFT), false);
		nodeassert.strictEqual(ended, 0);
	});
});
