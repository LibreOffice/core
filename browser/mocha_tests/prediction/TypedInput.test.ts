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

describe('Typed input prediction', function () {
	let savedInstance: any;
	let savedError: any;
	let logged: unknown[][];

	beforeEach(function () {
		savedInstance = (RenderManager as any)._instance;
		savedError = app.console.error;
		logged = [];
		app.console.error = (...args: unknown[]) => {
			logged.push(args);
		};
	});
	afterEach(function () {
		(RenderManager as any)._instance = savedInstance;
		app.console.error = savedError;
	});

	it('reports a failed prediction as a change not predicted, and logs it', function () {
		(RenderManager as any)._instance = {
			predictTextInsert: () => {
				throw new Error('broken tree');
			},
			predictTextDelete: () => {
				throw new Error('broken tree');
			},
		};

		nodeassert.strictEqual(RenderManager.predictTextInsert('a'), false);
		nodeassert.strictEqual(RenderManager.predictTextDelete(1, 0), false);
		nodeassert.strictEqual(logged.length, 2);
	});
});

describe('Input that did not show here', function () {
	let savedSequence: number;
	let input: cool.UnpredictedInput;

	useMouseMessageCodes();

	beforeEach(function () {
		savedSequence = app.file.inputSequence;
		app.file.inputSequence = 10;
		cool.InputSequence.forget();
		input = new cool.UnpredictedInput();
	});
	afterEach(function () {
		app.file.inputSequence = savedSequence;
		cool.InputSequence.forget();
	});

	it('waits for a key until the caret and the content of the engine both include it', function () {
		input.noteMessage(
			cool.InputSequence.stamp('key type=input char=13 key=1280'),
		);
		nodeassert.ok(input.waits());

		input.caretAnsweredUpTo(11);
		nodeassert.ok(input.waits());
		input.contentAnsweredUpTo(10);
		nodeassert.ok(input.waits());
		input.contentAnsweredUpTo(11);
		nodeassert.strictEqual(input.waits(), false);
	});

	it('waits for a click that goes to the engine', function () {
		input.noteMessage(
			cool.InputSequence.stamp(
				'mouse type=buttondown x=1 y=2 count=1 buttons=1 modifier=0',
			),
		);
		nodeassert.ok(input.waits());
	});

	it('does not wait for a change that shows here', function () {
		cool.InputSequence.ticketForTheNextMessage();
		input.noteMessage(cool.InputSequence.stamp('textinput id=0 text=a'));
		nodeassert.strictEqual(input.waits(), false);
	});

	it('does not wait for messages that leave the text and the caret as they are', function () {
		input.noteMessage(cool.InputSequence.stamp('key type=up char=0 key=1280'));
		input.noteMessage(
			cool.InputSequence.stamp('windowkey id=3 type=input char=97 key=0'),
		);
		input.noteMessage(cool.InputSequence.stamp('textinput id=3 text=a'));
		input.noteMessage('textcursor object=5 paragraph=0 index=1 sequence=15');
		input.noteMessage('mouse type=move x=1 y=2 count=1 buttons=0 modifier=0');
		nodeassert.strictEqual(input.waits(), false);
	});

	it('does not wait for a press of a modifier key or CapsLock on its own', function () {
		// Shift, Control, Alt, CapsLock, both Windows keys, Meta and AltGr.
		for (const key of [16, 17, 18, 20, 91, 92, 224, 225])
			input.noteMessage(
				cool.InputSequence.stamp('key type=input char=0 key=' + String(key)),
			);
		nodeassert.strictEqual(input.waits(), false);
	});

	it('waits for a press of the context menu key', function () {
		// The key code of the context menu key in the engine.
		const contextMenu = 1305;
		input.noteMessage(
			cool.InputSequence.stamp(
				'key type=input char=0 key=' + String(contextMenu),
			),
		);
		nodeassert.ok(input.waits());
	});

	// The engine applies the next numbered message after the command, so its answer covers the
	// command.
	for (const message of [
		'uno .uno:Undo',
		'uno .uno:Bold',
		'paste mimetype=text/plain;charset=utf-8\nHi',
		'paste',
		'selecttext type=end x=100 y=200',
	])
		it(
			'waits after "' +
				message.split('\n')[0] +
				'" until the next numbered input is answered',
			function () {
				input.noteUnnumbered(message);
				nodeassert.ok(input.waits());

				const next = cool.InputSequence.stamp('key type=input char=97 key=0');
				input.noteMessage(next);
				input.caretAnsweredUpTo(10);
				input.contentAnsweredUpTo(10);
				nodeassert.ok(input.waits());
				input.appliedUpTo(11);
				nodeassert.strictEqual(input.waits(), false);
			},
		);

	it('does not wait after messages without a number that leave the text as it is', function () {
		input.noteUnnumbered('clientvisiblearea x=0 y=0 width=100 height=100');
		input.noteUnnumbered('useractive');
		input.noteUnnumbered('commandvalues command=.uno:Undo');
		input.noteUnnumbered(
			'uno .uno:ReportWhenIdle {"idleID":{"type":"string","value":"20"}}',
		);
		nodeassert.strictEqual(input.waits(), false);
	});

	it('waits for a change that did not show here until the message that carries it is answered', function () {
		input.noteTheNextMessage();
		// The change waits to go out while the engine answers older input.
		input.caretAnsweredUpTo(10);
		input.contentAnsweredUpTo(10);
		nodeassert.ok(input.waits());

		cool.InputSequence.stamp('textinput id=0 text=a');
		input.caretAnsweredUpTo(11);
		input.contentAnsweredUpTo(11);
		nodeassert.strictEqual(input.waits(), false);
	});

	it('stops waiting for a click that changed nothing once the engine has applied it', function () {
		input.noteMessage(
			cool.InputSequence.stamp(
				'mouse type=buttondown x=1 y=2 count=1 buttons=1 modifier=0',
			),
		);
		input.noteMessage(
			cool.InputSequence.stamp(
				'mouse type=buttonup x=1 y=2 count=1 buttons=1 modifier=0',
			),
		);
		// The caret moved with the press, and the release changed nothing, so no caret
		// update or content answers the release.
		input.caretAnsweredUpTo(11);
		input.contentAnsweredUpTo(11);
		nodeassert.ok(input.waits());

		input.appliedUpTo(12);
		nodeassert.strictEqual(input.waits(), false);
	});

	describe('a click on the text of the running edit', function () {
		// The edited text spans x below 1000.
		let selected: boolean;
		let onText: cool.UnpredictedInput;

		beforeEach(function () {
			selected = false;
			onText = new cool.UnpredictedInput({
				holdsPressAt: (x) => x < 1000,
				hasSelection: () => selected,
			});
		});

		function mouse(type: string, x: number, modifier = 0): number {
			onText.noteMessage(numberedLeftClick(type, x, 200, modifier));
			return app.file.inputSequence;
		}

		it('stops waiting once the caret answers the press', function () {
			const press = mouse('buttondown', 100);
			mouse('buttonup', 100);
			nodeassert.ok(onText.waits());

			onText.caretAnsweredUpTo(press);
			nodeassert.strictEqual(onText.waits(), false);
		});

		it('takes a click with Shift held as one on the text', function () {
			const shift = 4096;
			const press = mouse('buttondown', 100, shift);
			mouse('buttonup', 100, shift);
			onText.caretAnsweredUpTo(press);
			nodeassert.strictEqual(onText.waits(), false);
		});

		// A drag of the selected text could follow the press.
		it('waits for the caret to answer the release after a press in selected text', function () {
			selected = true;
			const press = mouse('buttondown', 100);
			const release = mouse('buttonup', 100);
			onText.caretAnsweredUpTo(press);
			nodeassert.ok(onText.waits());

			onText.caretAnsweredUpTo(release);
			nodeassert.strictEqual(onText.waits(), false);
		});

		it('waits for the content too after a press off the edited text', function () {
			mouse('buttondown', 2000);
			const release = mouse('buttonup', 2000);
			onText.caretAnsweredUpTo(release);
			nodeassert.ok(onText.waits());

			onText.contentAnsweredUpTo(release);
			nodeassert.strictEqual(onText.waits(), false);
		});

		// A drag of selected text moves the text.
		it('waits for the content too after a drag', function () {
			mouse('buttondown', 100);
			mouse('move', 300);
			const release = mouse('buttonup', 300);
			onText.caretAnsweredUpTo(release);
			nodeassert.ok(onText.waits());

			onText.contentAnsweredUpTo(release);
			nodeassert.strictEqual(onText.waits(), false);
		});

		// The cached text may be behind the engine's then.
		it('waits for the content too after a press while other input waits', function () {
			onText.noteMessage(
				cool.InputSequence.stamp('key type=input char=13 key=1280'),
			);
			mouse('buttondown', 100);
			const release = mouse('buttonup', 100);
			onText.caretAnsweredUpTo(release);
			nodeassert.ok(onText.waits());

			onText.appliedUpTo(release);
			nodeassert.strictEqual(onText.waits(), false);
		});
	});
});
