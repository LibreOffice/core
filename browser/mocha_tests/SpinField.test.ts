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

describe('JSDialog spin field', function () {
	// The Left spacing field of the Border tab of the Character dialog, as core sends it, without
	// the layout keys.
	function field(text: string, max: number, step: number): any {
		return {
			id: 'leftmf',
			type: 'formattedfield',
			text: text,
			enabled: true,
			children: [{ id: '', type: 'edit', text: text, enabled: true }],
			min: 0,
			max: max,
			value: 0,
			step: step,
		};
	}
	const englishField = field('0.00\u2033', 1.97, 0.02);
	// Core sends the text with a '.' in every locale.
	const germanField = field('0.00 cm', 5, 0.1);

	let savedHammer: any;

	beforeEach(function () {
		// The title bar is dragged by Hammer, which the tests do without.
		savedHammer = (globalThis as any).Hammer;
		const hammer: any = function () {
			return { add: () => {}, on: () => {} };
		};
		hammer.Pan = function () {};
		(globalThis as any).Hammer = hammer;
	});

	afterEach(function () {
		closeAllDialogs();
		(globalThis as any).Hammer = savedHammer;
		// The spin field keeps the separators of the first locale it sees.
		_decimal = undefined;
		_minusSign = undefined;
	});

	// Opens a dialog with the field in the given locale and returns its input.
	function openField(fieldJson: any, decimal: string): HTMLInputElement {
		setUpDialogPage();
		app.localeService.getDecimalSeparator = () => decimal;
		_decimal = undefined;
		_minusSign = undefined;
		openDialog({
			jsontype: 'dialog',
			action: 'create',
			id: 'spinfield-test',
			type: 'dialog',
			title: 'Character',
			children: [JSON.parse(JSON.stringify(fieldJson))],
		});
		return document.getElementById('leftmf-input') as HTMLInputElement;
	}

	function click(button: string): void {
		(
			document.querySelector(
				'#leftmf .spinfieldbutton-' + button,
			) as HTMLElement
		).click();
	}

	function press(input: HTMLInputElement, key: string, ctrlKey = false): void {
		input.dispatchEvent(
			new (window as any).KeyboardEvent('keydown', {
				key: key,
				ctrlKey: ctrlKey,
			}),
		);
	}

	function toNumber(value: string, decimal: string): number {
		return parseFloat(value.replace(decimal, '.'));
	}

	it('shows a space between the value and the unit cm, also after a step', function () {
		const input = openField(germanField, ',');
		nodeassert.match(input.value, /\d\scm$/);

		click('up');
		nodeassert.match(input.value, /\d\scm$/);
	});

	function checkStepping(
		field: any,
		decimal: string,
		otherDecimal: string,
	): void {
		const input = openField(field, decimal);

		let before = toNumber(input.value, decimal);
		click('up');
		const raised = toNumber(input.value, decimal);
		nodeassert.ok(raised > before, input.value);
		// A fractional value shows the separator of the locale.
		if (raised !== Math.floor(raised)) {
			nodeassert.ok(input.value.includes(decimal), input.value);
			nodeassert.ok(!input.value.includes(otherDecimal), input.value);
		}

		before = raised;
		click('down');
		nodeassert.ok(toNumber(input.value, decimal) < before, input.value);

		before = toNumber(input.value, decimal);
		press(input, 'ArrowUp');
		nodeassert.ok(toNumber(input.value, decimal) > before, input.value);

		before = toNumber(input.value, decimal);
		press(input, 'ArrowDown');
		nodeassert.ok(toNumber(input.value, decimal) < before, input.value);
	}

	it('the buttons and the arrow keys raise and lower the value', function () {
		checkStepping(englishField, '.', ',');
	});

	it('the buttons and the arrow keys raise and lower the value in a German locale', function () {
		checkStepping(germanField, ',', '.');
	});

	it('Ctrl+Home sets the minimum value', function () {
		const input = openField(englishField, '.');
		// The field starts at its minimum, so raise it first.
		click('up');
		click('up');
		nodeassert.strictEqual(parseFloat(input.value), 0.04);
		press(input, 'Home', true);
		nodeassert.strictEqual(parseFloat(input.value), englishField.min);
	});

	it('a field without a value stays empty', function () {
		// the formatter still holds a value, but the text is empty, e.g. for a distance that
		// differs between several selected 3D scenes
		const emptyField = field('', 1.97, 0.02);
		emptyField.value = 0.04;
		const input = openField(emptyField, '.');
		nodeassert.strictEqual(input.value, '');
	});

	// The answer of core to a change of the field.
	function answer(text: string): void {
		app.map.jsdialog.onJSAction({
			data: {
				jsontype: 'dialog',
				action: 'action',
				id: 'spinfield-test',
				data: { control_id: 'leftmf', action_type: 'setText', text: text },
			},
		});
		drainLayout();
	}

	it('keeps the newest value while the answers to earlier steps arrive', function () {
		const input = openField(englishField, '.');
		click('up');
		click('up');
		click('up');

		// Core answers each step more than once.
		for (const text of ['0.02', '0.02', '0.04', '0.04', '0.06', '0.06']) {
			answer(text);
			nodeassert.strictEqual(parseFloat(input.value), 0.06, 'after ' + text);
		}
	});

	it('keeps a step made between two answers to the step before it', function () {
		const input = openField(englishField, '.');
		click('up');
		answer('0.02');
		click('up');
		answer('0.02');
		nodeassert.strictEqual(parseFloat(input.value), 0.04);
	});

	// The input is replaced when core rebuilds the field, so it is looked up each time.
	function shown(): number {
		return parseFloat(
			(document.getElementById('leftmf-input') as HTMLInputElement).value,
		);
	}

	// Core sends the whole field again, as it does a moment after a change.
	function rebuild(value: number): void {
		const control = field(value.toFixed(2) + '\u2033', 1.97, 0.02);
		control.value = value;
		app.map.jsdialog.onJSUpdate({
			data: {
				jsontype: 'dialog',
				action: 'update',
				id: 'spinfield-test',
				control: control,
			},
			callback: () => {},
		});
		drainLayout();
	}

	it('keeps the newest value when core rebuilds the field with an earlier one', function () {
		openField(englishField, '.');
		click('up');
		click('up');
		rebuild(0.02);
		nodeassert.strictEqual(shown(), 0.04);
		rebuild(0.04);
		nodeassert.strictEqual(shown(), 0.04);
		// A value that no step asked for is shown at once.
		rebuild(0.5);
		nodeassert.strictEqual(shown(), 0.5);
	});

	it('keeps a step made after a rebuild while older answers still arrive', function () {
		openField(englishField, '.');
		click('up');
		rebuild(0.02);
		// The rebuilt field starts from the value it shows.
		click('up');
		answer('0.02');
		nodeassert.strictEqual(shown(), 0.04);
		rebuild(0.02);
		nodeassert.strictEqual(shown(), 0.04);
	});

	it('keeps the newest value when an older answer comes after its own', function () {
		openField(englishField, '.');
		click('up');
		click('up');
		answer('0.04');
		answer('0.02');
		nodeassert.strictEqual(shown(), 0.04);
	});

	it('goes back to an earlier value when core stays at it, e.g. after an undo', function () {
		openField(englishField, '.');
		// The registry belongs to this dialog page only.
		let applyHeldAnswer: () => void = undefined;
		app.timerRegistry.setTimeout = (_tag: string, callback: () => void) => {
			applyHeldAnswer = callback;
			return 0 as any;
		};
		click('up');
		click('up');
		answer('0.04');
		answer('0.02');
		applyHeldAnswer();
		drainLayout();
		nodeassert.strictEqual(shown(), 0.02);
	});

	it('shows a value that core chose instead of the one it was sent', function () {
		const input = openField(englishField, '.');
		click('up');
		click('up');
		answer('0.5');
		nodeassert.strictEqual(parseFloat(input.value), 0.5);
		// and a value that comes later without a step, e.g. for another selection
		answer('0.02');
		nodeassert.strictEqual(parseFloat(input.value), 0.02);
	});

	it('Ctrl+End sets the maximum value', function () {
		const input = openField(englishField, '.');
		press(input, 'End', true);
		nodeassert.strictEqual(parseFloat(input.value), englishField.max);
	});
});
